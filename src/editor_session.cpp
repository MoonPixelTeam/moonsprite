#include "editor_device_tools.h"
#include "editor_touch.h"
#include "editor.h"
#include "native_pointer_frame.h"
#include "modifier_brush_preview.h"
#include "native_window_state.h"
#include "native_progress_motion.h"
#include "native_extension_bridge.h"
#include "editor_canvas_references.h"
#include "native_canvas_color_sampling.h"
#include "selection_pattern_brush.h"
#include "recovery_store.h"
#include "recovery_retention.h"
#include "project_import.h"
#include "project_zip_writer.h"
#include "project_file.h"
#include "webp_export.h"
#include "new_document_dialog.h"
#include <winrt/Windows.Data.Json.h>
#include "recovery_commit.h"
#include "image_sequence_dialog.h"
#include "aseprite_save_policy.h"
#include "aseprite_io.h"
#include "psd_import.h"
#include "psd_export.h"
#include "preview_panel.h"
#include "ui_frame_capture.h"
#include "free_tile_instances_panel.h"
#include "extension_install_dialog.h"
#include "native_preferences_language.h"
#include "lua_script_service.h"
#include "image_save.h"
#include "document_save_policy.h"
#include "save_decision.h"
#include "captured_save.h"
#include "image_file_signature.h"
#include "save_format_dialog.h"
#include "save_as_dialog.h"
#include "ui/fit_bounds.h"
#include "timelapse_session.h"
#include "project_restore_report.h"
#include "runtime_diagnostics.h"
#include <utility>
#include "ui/property.h"
#include "floating_panel_geometry.h"
#include "floating_column_surface.h"
#include "native_ui_motion_widgets.h"
#include "native_ui_motion_layers.h"
#include "native_column_clip.h"
#include "native_repaint_profile.h"

namespace moon::editor {
void closeTemporaryColumn(Editor&);
namespace {
// Latest pointer only, using the same native frame boundary as canvas pan.
struct PanePointerDispatch final:ui::Property {
 bool applying=false;
 PanePointerDispatch():ui::Property("moonsprite.pane-pointer-dispatch"){}
};
bool queuePanePointer(ui::Widget& owner,ui::Message* message,const std::function<void(ui::Message*)>& route){
 auto mouse=dynamic_cast<ui::MouseMessage*>(message);if(!mouse)return false;
 auto state=std::dynamic_pointer_cast<PanePointerDispatch>(owner.getProperty("moonsprite.pane-pointer-dispatch"));
 if(!state){state=std::make_shared<PanePointerDispatch>();owner.setProperty(state);}
 if(state->applying)return false;
 auto apply=[state,route](std::shared_ptr<ui::MouseMessage> event){
  struct Restore{bool& flag;~Restore(){flag=false;}} restore{state->applying};state->applying=true;route(event.get());
 };
 if(message->type()==ui::kMouseMoveMessage&&mouse->display()){
  auto event=std::make_shared<ui::MouseMessage>(ui::kMouseMoveMessage,*mouse,mouse->position());
  NativePointerFrame::queue(owner,[apply,event]{apply(event);});return true;
 }
 if(message->type()==ui::kMouseUpMessage){
  NativePointerFrame::flush(owner);
  apply(std::make_shared<ui::MouseMessage>(ui::kMouseMoveMessage,*mouse,mouse->position()));
  NativePointerFrame::flush(owner);
 }
 return false;
}
struct PaneHeaderDrag final:ui::Property {
 std::string document;gfx::Point start,last;bool moved=false;int direction=0;
 bool floating=false;int resizeEdges=0;gfx::Rect initialFrame;
 int action=0;gfx::Rect actionBounds,feedbackBounds;
 std::optional<workspace::panes::Placement> placement;
 std::optional<workspace::panes::DockTarget> dockTarget;
 std::optional<int> returnIndex;
 std::optional<std::vector<workspace::panes::DockTarget>> captured;
 explicit PaneHeaderDrag(const char* name="moonsprite.pane-header-drag"):ui::Property(name){}
};
// document-pane-dock-preview.ts keeps the pane footprint fixed. CSS grows an
// inner content grid and separately scales the fixed overlay about its center.
// Publish both rectangles once per UI tick; paint/hit/scrollbar queries only read.
struct PaneDockMotion final:ui::Property {
 static constexpr const char* key="moonsprite.pane-dock-motion";
 std::string target;workspace::panes::Direction direction=workspace::panes::Direction::Left;
 gfx::Rect source,content,gridBand,band,fullBand;bool readingRaw=false;
 PaneDockMotion():ui::Property(key){}
 gfx::Rect apply(const std::string& id,gfx::Rect raw)const{return !readingRaw&&id==target&&raw==source?content:raw;}
 void publish(double grid,double overlay){
  using workspace::panes::Direction;
  content=source;
  const bool horizontal=direction==Direction::Left||direction==Direction::Right;
  const int span=horizontal?source.w:source.h;
  const int full=int(std::round(workspace::panes::previewBand(double(span)/uiScale)*uiScale));
  const int inset=std::clamp(int(std::round(full*grid)),0,std::max(0,span-1));
  const int shown=std::clamp(int(std::round(full*overlay)),0,full);
  band=source;gridBand=source;
  if(horizontal){
   content.w-=inset;if(direction==Direction::Left)content.x+=inset;
   gridBand.w=inset;if(direction==Direction::Right)gridBand.x=content.x2();
   fullBand=source;fullBand.w=full;if(direction==Direction::Right)fullBand.x=source.x2()-full;
   band.x=(direction==Direction::Left?source.x:source.x2()-full)+(full-shown)/2;band.w=shown;
  }else{
   content.h-=inset;if(direction==Direction::Top)content.y+=inset;
   gridBand.h=inset;if(direction==Direction::Bottom)gridBand.y=content.y2();
   fullBand=source;fullBand.h=full;if(direction==Direction::Bottom)fullBand.y=source.y2()-full;
   band.y=(direction==Direction::Top?source.y:source.y2()-full)+(full-shown)/2;band.h=shown;
  }
 }
};
void paintDockBand(ui::Graphics& g,const Skin& skin,gfx::Rect band){
 if(band.isEmpty())return;
 const auto color=skin["accent"];g.fillRect(gfx::rgba(gfx::getr(color),gfx::getg(color),gfx::getb(color),88),band);
}
struct DockedDocumentChrome {
 gfx::Rect frame,content,close;bool titled;
 DockedDocumentChrome(gfx::Rect region,bool title):frame(region),titled(title){
  const gfx::Rect local(0,0,frame.w/uiScale,frame.h/uiScale);
  auto body=titled?ColumnChrome::workspaceBounds(local,false):gfx::Rect(Editor::Layout::inset+1,Editor::Layout::inset+1,std::max(0,local.w-2*Editor::Layout::inset-1),std::max(0,local.h-2*Editor::Layout::inset-2));
  if(titled)body.shrink(1);content=uiPhysical(body).offset(frame.origin());close=uiPhysical(ColumnChrome::closeBounds(local,false)).offset(frame.origin());
 }
};
gfx::Rect floatingPaneFrame(const workspace::panes::Floating& f){
 return {int(std::round(f.initial.left)),int(std::round(f.initial.top)),int(std::round(f.initial.width)),int(std::round(f.initial.height))};
}
gfx::Rect floatingPaneContent(gfx::Rect frame){
 auto content=ColumnChrome::workspaceBounds({0,0,frame.w/uiScale,frame.h/uiScale});
 content.shrink(1);
 return uiPhysical(content).offset(frame.origin());
}
std::array<gfx::Rect,3> floatingPaneActions(gfx::Rect local){
 const auto close=ColumnChrome::closeBounds(local);
 const auto stride=ColumnChrome::actionSize-1;
 return {gfx::Rect(close).offset(-2*stride,0),gfx::Rect(close).offset(-stride,0),close};
}
struct PaneHeaderHover final:ui::Property {
 static constexpr const char* key="moonsprite.pane-header-hover";
 gfx::Rect action;
 PaneHeaderHover():ui::Property(key){}
};
workspace::panes::Rect paneRect(gfx::Rect r){return workspace::panes::rectangle(r.x,r.y,r.w,r.h);}
struct PaneViewport final:ui::Property {
 gfx::Rect bounds;
 explicit PaneViewport(gfx::Rect value):ui::Property("moonsprite.pane-viewport"),bounds(value){}
};
inline constexpr const char* paneEntrancePrefix="moonsprite.ui-pane-entrance.";
struct PaneEntrances final:ui::Property {static constexpr const char* key="moonsprite.ui-pane-entrances";std::set<std::string> names;PaneEntrances():ui::Property(key){}};
int panePaintRank(const workspace::panes::Workspace& workspace,const std::string& id){int n=0;for(const auto& f:workspace.floating){++n;if(f.document==id)return n+(f.pinned?1000:0);}return 0;}
std::string paneMountPath(const workspace::panes::Layout& node,const std::string& id,const std::string& parent={}){if(!node)return {};const auto path=parent+"/"+node->id;if(node->leaf)return node->document==id?path:std::string{};auto first=paneMountPath(node->first,id,path+"/0");return first.empty()?paneMountPath(node->second,id,path+"/1"):first;}
struct PaneSurfacePaint final:ui::Property {
 std::string document;
 explicit PaneSurfacePaint(std::string id):ui::Property("moonsprite.pane-surface-paint"),document(std::move(id)){}
};
struct PaneCloseRange final:ui::Property {
 std::vector<std::string> documents;std::string waiting;ui::Timer timer;
 explicit PaneCloseRange(ui::Widget* owner):ui::Property("moonsprite.pane-close-range"),timer(16,owner){}
};
struct PaneResizeDamage final:ui::Property {
 gfx::Rect area;
 explicit PaneResizeDamage(gfx::Rect value):ui::Property("moonsprite.pane-resize-damage"),area(value){}
};
struct PaneMiddlePan final:ui::Property {
 std::weak_ptr<Document> document;CanvasPan motion;gfx::Rect viewport;
 PaneMiddlePan():ui::Property("moonsprite.pane-middle-pan"){}
};
// Observe settled selection state only; this helper never mutates Document.
template<class View> void projectOrdinarySelectionPivot(View& view,const Document& source){
 const bool transient=source.floating()||source.paintCellMoving()||source.layerMoveActive();
 if(view.pivotIdentity!=source.identity()||(!transient&&view.pivotObservedRevision!=source.selectionRevision()&&!selectionEqual(view.pivotMask,source.selection()))){view.pivot.reset();view.pivotIdentity=source.identity();view.pivotMask=source.selection();}
 if(!transient)view.pivotObservedRevision=source.selectionRevision();
}
template<class Windows,class Sessions>
void releaseProjectReferenceViews(std::uint64_t identity,Windows& windows,Sessions& sessions){
 for(auto& entry:windows)if(entry.identity==identity){entry.window->panel().releaseDisplayCaches();entry.window->closeWindow(nullptr);}
 windows.erase(std::remove_if(windows.begin(),windows.end(),[identity](const auto& entry){return entry.identity==identity;}),windows.end());
 sessions.erase(identity);
}
std::u32string timelapseRestoreWarning(const project::TimelapseRestoreReport& report){
 std::string reasons;for(const auto& reason:report.dropReasons){if(!reasons.empty())reasons+=",";reasons+=reason;}
 diagnostics::recordGlobal("error","project.timelapse.restore",{{"declaredFrames",std::int64_t(report.droppedTimelapseFrames+report.timelapseFrames)},{"droppedFrames",std::int64_t(report.droppedTimelapseFrames)},{"restoredFrames",std::int64_t(report.timelapseFrames)},{"reasons",reasons}});
 return U"该工程的缩时记录有 "+unicodeText(std::to_string(report.droppedTimelapseFrames))+U" 帧无法恢复，已保留 "+unicodeText(std::to_string(report.timelapseFrames))+U" 帧。";
}
}


void Editor::bindProjectDocument(std::shared_ptr<Document> value){
 if(!value)throw std::logic_error("Missing session document");
 if(pending_==Pending::LayerOpacity && value!=activeDocument_)resolve(false);
 CanvasReferenceController::close(*this);
 endNativeCanvasColorSampling(*this);syncNativeCanvasColorIntent(*this,false,{});
 if(eyedropperGesture_.active()){eyedropperGesture_.finish();eyedropperLensSurface_.reset();if(hasCapture())releaseMouse();}
 // Keep the old owner alive until all persistent active-document views detach.
 const auto previous=activeDocument_;activeDocument_=std::move(value);activeSession_->value=activeDocument_;
 // Bind display policy before a gesture can start, independently of refresh/paint.
 auto& view=currentView();
 if(view.displayIdentity!=currentDocument().identity()){
  view.relativeLuminance=false;view.showSelectionOutline=true;view.isoViewEnabled=false;view.displayIdentity=currentDocument().identity();
 }
 auto& playback=currentPlayback();
 if(playback.modeIdentity!=currentDocument().identity()){
  playback={};playback.rate=savedPlaybackRate_;playback.returnToStart=savedPlaybackReturnToStart_;
  workspace::initializePlaybackMode(playback,currentDocument(),savedPlaybackMode_);
 }else if(previous!=activeDocument_ && playback.playing){
  // The native UI timer drives only the active document. Do not catch up time
  // spent in another tab; keep its loop stack and playhead exactly as paused.
  playback.due=std::chrono::steady_clock::now()+playbackFrameDelay();
 }
 bindSessionAnimationObservation();bindTimelineSelection();
 setRelativeLuminance(view.relativeLuminance);
 if(!view.showSelectionOutline)antsTimer_.stop();
 if(previewPanel_)previewPanel_->bindDocument(*activeDocument_);
 if(referencePanel_)referencePanel_->bindDocument(*activeDocument_);
 if(freeTileInstancesPanel_)freeTileInstancesPanel_->bindDocument(*activeDocument_);
 if(tilesetPanel_)tilesetPanel_->bindDocument(*activeDocument_);
}
void Editor::projectMaskSelectionHistory(ProjectViewState& view,const Document& document){
 if(view.maskIdentity!=document.identity())return;
 const auto& history=document.maskSelectionHistory();
 if(view.maskSerial==history.serial)return;
 view.maskSerial=history.serial;view.maskSlots=history.slots;
 view.maskAnchor=history.anchor?*history.anchor:(view.maskSlots.empty()?std::nullopt:std::optional<Document::MaskSlotKey>(view.maskSlots.back()));
}
void Editor::projectSelectionPivotHistory(ProjectViewState& view,const Document& document){
 if(view.pivotHistoryIdentity!=document.identity())return;
 const auto& history=document.selectionPivotHistory();
 if(view.pivotHistorySerial==history.serial)return;
 view.pivotHistorySerial=history.serial;view.pivot=history.pivot;
 view.pivotMask=document.selection();view.pivotIdentity=document.identity();
}
void Editor::bindTimelineSelection(){
 auto& view=currentView();
 if(view.maskIdentity!=currentDocument().identity()){
  view.maskSlots.clear();view.maskAnchor.reset();
  view.virtualSlots.clear();view.virtualAnchor.reset();
  recentDrag_.reset();
  view.maskIdentity=currentDocument().identity();
  view.maskSerial=currentDocument().maskSelectionHistory().serial;
 }
 projectMaskSelectionHistory(view,currentDocument());
 if(view.pivotHistoryIdentity!=currentDocument().identity()){
  view.freeTransform=false;
  view.pivotHistoryIdentity=currentDocument().identity();view.pivotHistorySerial=0;
  view.pivot.reset();view.pivotMask=currentDocument().selection();
  view.pivotIdentity=currentDocument().identity();view.pivotObservedRevision=0;
 }
 projectSelectionPivotHistory(view,currentDocument());
 projectOrdinarySelectionPivot(view,currentDocument());
 if(!currentDocument().floating())view.freeTransform=false;
}
void Editor::bindSessionAnimationObservation(){
 if(currentPlayback().modeIdentity!=currentDocument().identity())
  workspace::initializePlaybackMode(currentPlayback(),currentDocument(),savedPlaybackMode_);
 workspace::observePlaybackChange(currentPlayback(),currentDocument(),{AnimationChange::Kind::LoopChanged});
 currentDocument().setAnimationSelectionAccess({
  [owner=std::weak_ptr<ProjectSession>(activeSession_)](const Document& source)->std::optional<AnimationSessionSelection>{
   const auto session=owner.lock();if(!session||session->value.get()!=&source||session->view.maskIdentity!=source.identity())return {};
   const auto& view=session->view;AnimationSessionSelection value{view.maskSlots,view.maskAnchor,view.virtualSlots,view.virtualAnchor,view.frameSelection};
   const auto& journal=source.maskSelectionHistory();if(view.maskSerial!=journal.serial){value.masks=journal.slots;value.maskAnchor=journal.anchor?*journal.anchor:(value.masks.empty()?std::nullopt:std::optional<Document::MaskSlotKey>(value.masks.back()));}
   return value;
  },
  [owner=std::weak_ptr<ProjectSession>(activeSession_)](const Document& source,AnimationSessionSelection value){
   const auto session=owner.lock();if(!session||session->value.get()!=&source||session->view.maskIdentity!=source.identity())return;
   auto& view=session->view;view.maskSlots.swap(value.masks);view.maskAnchor.swap(value.maskAnchor);view.virtualSlots.swap(value.groups);view.virtualAnchor.swap(value.groupAnchor);view.frameSelection=value.frameSelection;
   // A complete selection history snapshot supersedes the narrower mask
   // journal for this replay; the final observer must not overwrite it again.
   view.maskSerial=source.maskSelectionHistory().serial;
  }
 });
 currentDocument().setAnimationChangeListener([owner=std::weak_ptr<ProjectSession>(activeSession_)](const Document& source,const AnimationChange& change){
  if(auto session=owner.lock();session&&session->value.get()==&source){
   if(!change.requiresAnimationSync){session->playback.revision=source.revision();return;}
   // Script adapters can temporarily detach floating content while publishing
   // ordinary history pushes. Only completed operations describe final state.
   const bool finalFloating=change.kind==AnimationChange::Kind::FloatingSettled ||change.kind==AnimationChange::Kind::SelectionPreviewChanged ||
    (change.kind==AnimationChange::Kind::HistoryChanged &&
     (change.historyKind==HistoryStackChange::Kind::Undo||change.historyKind==HistoryStackChange::Kind::Redo));
   if(finalFloating&&!change.selectionProjectionDeferred&&!source.floating())session->view.freeTransform=false;
   workspace::observePlaybackChange(session->playback,source,change);
   projectMaskSelectionHistory(session->view,source);
   if(!change.selectionProjectionDeferred)projectSelectionPivotHistory(session->view,source);
   if(!change.selectionProjectionDeferred&&
      (change.kind==AnimationChange::Kind::SelectionPreviewChanged||finalFloating||
       (change.kind==AnimationChange::Kind::HistoryChanged&&change.historyKind==HistoryStackChange::Kind::Push)))projectOrdinarySelectionPivot(session->view,source);
  }
 });
}
void Editor::replaceDocumentForSmoke(Document&& next){
 // Preserve stable addresses and the existing heap allocation of large fixtures.
 currentDocument()=std::move(next);bindSessionAnimationObservation();bindTimelineSelection();
}
void Editor::replaceDocumentForSmoke(const Document& next){
 currentDocument()=next;bindSessionAnimationObservation();bindTimelineSelection();
}
void Editor::ensureProjects(){if(documentOpen_ && projects_.empty()){
 activeSession_->value=activeDocument_;projects_.push_back(activeSession_);activeProject_=0;
}}

void Editor::initializeEmptyWorkspace(){
 // The constructor's document is a backing object for controls, not a legacy
 // user session. Only desktop startup may retire that pristine seed.
 if(!documentOpen_){showHome(true);return;}
 if(projects_.size()>1||(!projects_.empty()&&projects_.front()!=activeSession_)||
    !currentPath().empty()||!currentDocument().sourceFilePath().empty()||
    currentDocument().dirty()||currentDocument().canUndo()||currentDocument().active())
  throw std::logic_error("Cannot initialize an occupied workspace");
 closeDocumentTab();
}

const Document& Editor::projectDocument(std::size_t index)const{return *projects_.at(index)->value;}
Document& Editor::projectDocument(std::size_t index){return const_cast<Document&>(std::as_const(*this).projectDocument(index));}
std::filesystem::path& Editor::projectPath(std::size_t index){return projects_.at(index)->path;}
RecoverySession& Editor::projectRecovery(std::size_t index){return projects_.at(index)->recovery;}
std::optional<Editor::ResolvedSession> Editor::resolveSession(std::uint64_t identity){
 ensureProjects();const auto index=saveProjectIndex(identity);if(!index)return {};
 return ResolvedSession{*index,projectDocument(*index),projectPath(*index),projectRecovery(*index)};
}


int Editor::projectWidth(const Document& value)const{return std::min(180,font_.inkBounds(value.name()).w+2*Layout::inset+11+uiGap+(value.dirty()?3+uiGap:0));}

int Editor::documentTabWidth(const Layout&)const{return projectWidth(currentDocument());}

void Editor::settleProjectGesture(){
    // Programmatic target invalidation drops a still-local preview. Ordinary
    // tab clicks have already committed it at the preceding input boundary.
    if(auto preview=modifierBrushPreview(*this);preview&&preview->rollback){preview->discard();brushFeedback_.brushPreferencesPending_=false;}
    finishModifierBrushSize();flushBrushSizePreferences();
    closeTemporaryColumn(*this);
    finishTouchInput(*this);
    finishDeviceTool(*this);
    CanvasReferenceController::finish(*this,true);

    const bool resumePlayback=currentPlayback().playing;
    const auto playbackDocument=currentDocument().identity(),playbackRevision=currentDocument().revision();

    for(auto& picker:pickerColumns_)if(picker.picker)picker.picker->finishInteraction();

    if(timelineGesture_.kind)finishTimelineGesture(true);

    finishAutoLinkGesture();finishVisibilityGesture();finishLockGesture();

    if(selectionDragging_ || floatingDragging_)endSelectionGesture(true);

    if(drawingAnchorDragging_){currentView().drawingAnchor=drawingAnchorDragBefore_;drawingAnchorDragging_=false;if(hasCapture())releaseMouse();}
    auto capture=currentTools().temporaryBrushCapture;currentTools().temporaryBrushCapture.reset();
    currentDocument().cancelFilterPreview();currentDocument().cancelGradient();currentDocument().commitFloatingPaste();cancelStroke();wand_.cancel();
    currentTools().temporaryBrushCapture=capture;
    // Legacy setActive settles transactions without pausing a valid session.
    // cancelStroke is also used by edit commands and normally stops playback.
    // Restore only an unchanged document; committing a floating edit must keep
    // the existing revision stop guard rather than revive stale playback.
    if(resumePlayback&&currentDocument().identity()==playbackDocument&&currentDocument().revision()==playbackRevision)currentPlayback().playing=true;

    heldCelNavigation_.clear();spaceHeld_=false;

  }

void Editor::storeActiveProject(){

    saveLayerPanelState();saveDocumentView();


  }

void Editor::restoreProject(std::size_t index,bool reveal){

    activeProject_=index;activeSession_=projects_.at(index);auto& slot=*activeSession_;bindProjectDocument(slot.value);applyDocumentPreferences(currentDocument());
    if(!currentTools().temporaryBrushCapture&&!currentTools().temporaryBrushActive)remapSelectionPatternBrush(currentTools().pencilImageBrush,currentDocument().palette().primary,currentDocument().palette().secondary);

    bindTileRepeat(slot.view.tileRepeat);

    timelineSelectionIdentity_=currentDocument().identity();timelineLastActiveFrame_=currentDocument().frame().id;


    symmetryIdentity_=currentDocument().identity();ink_=currentDocument().palette().primary;paletteFocused_=false;

    documentOpen_=true;if(reveal)homeOpen_=false;revealProjectTab_=true;reconcileDocumentPanes();layoutDocumentPanes();constrainCanvas();refresh();

  }

void Editor::activateProject(std::size_t index,bool reveal){

    if(scriptSaving_||pending_!=Pending::None || index>=projects_.size())return;
    if(index==activeProject_&&!reveal)return;

    if(colorEditorPopup_&&colorEditorPopup_->isVisible())colorEditorPopup_->closeWindow(nullptr);

    if(index==activeProject_){showHome(false);return;}

    settleProjectGesture();storeActiveProject();restoreProject(index,reveal);if(reveal)requestFocus();

  }

void Editor::showAbout(){
    if(pending_!=Pending::None)return;
    if(!aboutGeometryLoaded_){aboutGeometryLoaded_=true;if(!smoke_)try{const auto path=palettePreferencePath().parent_path()/"about-v2-layout.txt";if(std::filesystem::exists(path)){std::ifstream in(path);int x,y,w,h;if(!(in>>x>>y>>w>>h)||w<1||h<1||w>32768||h>32768)throw std::runtime_error("Invalid About geometry");aboutDialogGeometry_={x,y,w,h};}}catch(const std::exception& e){aboutGeometryReadable_=false;status_=U"关于窗口布局读取失败："+unicodeText(e.what());}}
    configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));
    AboutDialog popup(font_,skin_,toolIcons_,homeLogo_,[this]{try{aboutRepositoryLauncher_();}catch(const std::exception& error){status_=unicodeText(error.what());invalidate();}catch(...){status_=preferenceMessage(*this,U"home.openLinkFailed");invalidate();}},preferencesLanguage(*this));
    struct AboutFocusScope {AboutDialog*& slot;AboutFocusScope(AboutDialog*& value,AboutDialog* popup):slot(value){slot=popup;}~AboutFocusScope(){slot=nullptr;}} focusScope(aboutDialogForFocus_,&popup);
    popup.setDisplay(display(),false);auto geometry=aboutDialogGeometry_;
    if(geometry.isEmpty()){const int w=std::max(460*uiScale,popup.minimumDialogSize(460*uiScale).w);const int h=std::max(360*uiScale,popup.minimumDialogSize(w).h);geometry={bounds().center().x-w/2,bounds().center().y-h/2,w,h};}
    const auto floor=popup.minimumDialogSize(geometry.w);geometry.w=std::max(geometry.w,floor.w);geometry.h=std::max(geometry.h,floor.h);
    geometry.x=std::clamp(geometry.x,bounds().x,std::max(bounds().x,bounds().x2()-geometry.w));geometry.y=std::clamp(geometry.y,bounds().y,std::max(bounds().y,bounds().y2()-geometry.h));popup.setBounds(geometry);
    ui::Timer check(40,&popup);if(smoke_&&aboutDialogCheckForSmoke_){check.Tick.connect([&]{check.stop();aboutDialogCheckForSmoke_(popup);});check.start();}
    popup.openWindowInForeground();aboutDialogGeometry_=popup.bounds();
    if(!smoke_&&aboutGeometryReadable_)try{auto path=palettePreferencePath().parent_path()/"about-v2-layout.txt";std::ofstream out(path);out.exceptions(std::ios::failbit|std::ios::badbit);const auto r=aboutDialogGeometry_;out<<r.x<<' '<<r.y<<' '<<r.w<<' '<<r.h<<'\n';}catch(const std::exception& e){status_=U"关于窗口布局保存失败："+unicodeText(e.what());}
    requestFocus();refresh();
  }

bool Editor::pasteAsNewDocument(){
    if(pending_!=Pending::None)return false;
    try{
      const auto payload=smoke_&&newDocumentClipboardReaderForSmoke_?newDocumentClipboardReaderForSmoke_():pixelClipboard_.readForNewDocument();
      if(!payload){status_=U"剪贴板中没有可粘贴的图片。";refresh();return false;}
      auto candidate=Document::fromClipboardRaster(*payload);
      addProject(std::move(candidate));status_=U"已将剪贴板图片粘贴为新项目。";refresh();return true;
    }catch(const std::exception& error){status_=U"粘贴为新项目失败："+unicodeText(error.what());refresh();return false;}
  }

void Editor::addProject(Document next,std::filesystem::path path){

    if(colorEditorPopup_&&colorEditorPopup_->isVisible())colorEditorPopup_->closeWindow(nullptr);

    ensureProjects();settleProjectGesture();if(documentOpen_)storeActiveProject();

    projects_.push_back(std::make_shared<ProjectSession>());activeProject_=projects_.size()-1;activeSession_=projects_.back();

    currentView().drawingAnchor=drawingAnchorDefaults_;currentView().drawingAnchorVisible=drawingAnchorDefaultVisible_;currentView().drawFromCanvasCenter=drawingAnchorDefaultEnabled_;bindProjectDocument(std::make_shared<Document>(std::move(next)));if(colorRolesReady_){currentDocument().setPaletteRole(sharedPrimary_,false,true);currentDocument().setPaletteRole(sharedSecondary_,true,true);}applyDocumentPreferences(currentDocument(),true);currentPath()=std::move(path);documentOpen_=true;homeOpen_=false;closingWorkspace_=false;
    // createSession starts at pencil; switching an existing tab restores its
    // own tool instead of inheriting the previously active document's flags.
    currentTools().selectionTool=currentTools().shapeTool=currentTools().eyedropperTool=currentTools().zoomTool=currentTools().gradientTool=currentTools().fillTool=currentTools().handTool=currentTools().eraser=currentTools().moveTool=currentTools().textTool=currentTools().rotateTool=currentTools().smoothTool=currentTools().airbrushTool=currentTools().liquifyTool=currentTools().magicEraserTool=currentTools().sliceMode=false;
    loadSessionToolPreferences(true);

    currentView().layers=currentView().frames=currentView().layerRemainder=currentView().frameRemainder=currentView().paletteScroll=0;

    currentView().frameSelection=false;currentView().guides=true;ink_=currentDocument().palette().primary;

    currentRecovery().queue.setIntervalMinutes(recoveryPreferences_.minutes);revealProjectTab_=true;bindTileRepeat(repeat::Mode::Off);currentView().rotation={};fitCanvas();loadDocumentView();loadLayerPanelState();refresh();

  }

void Editor::reconcileDocumentPanes(){
 std::vector<std::string> open;for(const auto& session:projects_)if(session->value)open.push_back(std::to_string(session->value->identity()));
 documentPanes_.reconcile(open,documentOpen_?std::to_string(currentDocument().identity()):std::string{});
 for(auto it=documentPaneViews_.begin();it!=documentPaneViews_.end();)if(!workspace::panes::has(open,std::to_string(it->first)))it=documentPaneViews_.erase(it);else ++it;
}
workspace::panes::Regions Editor::documentPaneRegions()const{
 const auto area=documentPanes_.visible()?toDisplay(workspaceLayout(uiLogical(clientBounds())).workspacePanel()):documentWorkspaceViewport();return workspace::panes::regions(documentPaneResize_?workspace::panes::resize(documentPanes_.visible(),documentPaneResizeId_,documentPaneResize_->ratio):documentPanes_.visible(),workspace::panes::rectangle(area.x,area.y,area.w,area.h),3*uiScale);
}
gfx::Rect Editor::documentPaneBounds(const std::string& id)const{
 if(advancedActive())return {};
 const auto motion=std::dynamic_pointer_cast<PaneDockMotion>(getProperty(PaneDockMotion::key));
 auto preview=[&](gfx::Rect raw){return motion?motion->apply(id,raw):raw;};
 for(const auto& floating:documentPanes_.floating)if(floating.document==id){const auto frame=floatingPaneFrame(floating);return floatingPaneContent(frame);}
 const auto regions=documentPaneRegions();for(const auto& pane:regions.leaves)if(pane.node->document==id){const auto& r=pane.bounds;const int x=int(std::round(r.left)),y=int(std::round(r.top)),right=int(std::round(r.right)),bottom=int(std::round(r.bottom));return preview(documentPanes_.visible()?DockedDocumentChrome({x,y,right-x,bottom-y},id!=documentPanes_.main).content:gfx::Rect(x,y,right-x,bottom-y));}
 return id==documentPanes_.main?preview(documentWorkspaceViewport()):gfx::Rect{};
}
void Editor::floatDocumentPane(const std::string& id,gfx::Point anchor){
 if(pending_!=Pending::None||!workspace::panes::has(documentPanes_.open,id))return;
 auto source=documentPaneBounds(id);if(source.isEmpty())source=documentWorkspaceViewport();
 const auto viewport=uiLogical(bounds()),logicalSource=uiLogical(source),point=uiLogical(gfx::Rect(anchor.x,anchor.y,1,1));
 auto position=workspace::panes::floatingPosition({double(point.x-viewport.x),double(point.y-viewport.y)},workspace::panes::rectangle(0,0,viewport.w,viewport.h),paneRect(logicalSource));
 const auto physical=uiPhysical(gfx::Rect(viewport.x+int(position.left),viewport.y+int(position.top),int(position.width),int(position.height)));
 documentPanes_.floatDocument(id,paneRect(physical));
 for(std::size_t i=0;i<projects_.size();++i)if(std::to_string(projectDocument(i).identity())==id){activateProject(i);break;}
 refresh();layoutCanvasScrollBars();raiseDockWidgets();
}
std::string Editor::documentPaneAt(gfx::Point point)const{
 for(bool pinned:{true,false})for(auto it=documentPanes_.floating.rbegin();it!=documentPanes_.floating.rend();++it)if(it->pinned==pinned&&floatingPaneFrame(*it).contains(point))return documentPaneBounds(it->document).contains(point)?it->document:std::string{};
 const auto regions=documentPaneRegions();for(const auto& pane:regions.leaves)if(documentPaneBounds(pane.node->document).contains(point))return pane.node->document;
 return documentPaneBounds(documentPanes_.main).contains(point)?documentPanes_.main:std::string{};
}
void Editor::updateDocumentPaneHeaderHover(){
 if(documentPanes_.floating.empty()&&!documentPanes_.visible()&&!getProperty(PaneHeaderHover::key))return;
 auto state=std::dynamic_pointer_cast<PaneHeaderHover>(getProperty(PaneHeaderHover::key));
 gfx::Rect next;
 const auto press=std::dynamic_pointer_cast<PaneHeaderDrag>(getProperty("moonsprite.pane-header-drag"));
 const auto damage=[this](gfx::Rect r){
  if(r.isEmpty())return;
  for(auto child:children())if(child->isVisible()&&child->getProperty("moonsprite.document-pane-surface")&&child->bounds().contains(r))child->invalidateRect(r);
  invalidateRect(r);
 };
 if(paletteMousePosition_&&!homeOpen_&&!advancedActive()&&pending_==Pending::None){
  const auto point=*paletteMousePosition_;
  if(press&&press->action){if(press->actionBounds.contains(point))next=press->actionBounds;}
  else if(!hasCapture()){
   bool covered=false;
   for(bool pinned:{true,false}){
    for(auto it=documentPanes_.floating.rbegin();it!=documentPanes_.floating.rend();++it){
     const auto frame=floatingPaneFrame(*it);
     if(it->pinned!=pinned||!frame.contains(point))continue;
     covered=true;
     const auto actions=floatingPaneActions({0,0,frame.w/uiScale,frame.h/uiScale});
     for(auto action=actions.rbegin();action!=actions.rend();++action){
      const auto hit=uiPhysical(*action).offset(frame.origin());
      if(hit.contains(point)){next=hit;break;}
     }
     break;
    }
    if(covered)break;
   }
   if(!covered)for(const auto& region:documentPaneRegions().leaves){
    const auto& r=region.bounds;
    if(region.node->document==documentPanes_.main||!workspace::panes::inside({double(point.x),double(point.y)},r))continue;
    const DockedDocumentChrome chrome({int(std::round(r.left)),int(std::round(r.top)),int(std::round(r.right))-int(std::round(r.left)),int(std::round(r.bottom))-int(std::round(r.top))},true);
    if(chrome.close.contains(point))next=chrome.close;
    break;
   }
  }
 }
 if(!next.isEmpty()&&!press&&frontWidgetAt(*paletteMousePosition_,false)!=this)next={};
 const auto previous=state?state->action:gfx::Rect{};
 if(next==previous)return;
 if(!state){state=std::make_shared<PaneHeaderHover>();setProperty(state);}
 state->action=next;
 damage(previous);damage(next);
}

void Editor::returnFloatingDocumentPane(const std::string& id,std::optional<int> index){
 documentPanes_.returnFloating(id,index);
 if(index)std::stable_sort(projects_.begin(),projects_.end(),[&](const auto& a,const auto& b){const auto rank=[&](const auto& s){return std::find(documentPanes_.open.begin(),documentPanes_.open.end(),std::to_string(s->value->identity()))-documentPanes_.open.begin();};return rank(a)<rank(b);});
 for(std::size_t i=0;i<projects_.size();++i)if(projects_[i]==activeSession_)activeProject_=i;
 for(std::size_t i=0;i<projects_.size();++i)if(std::to_string(projectDocument(i).identity())==documentPanes_.active){activateProject(i);break;}
 refresh();layoutCanvasScrollBars();raiseDockWidgets();
}
void Editor::showDocumentPaneMenu(const std::string& id,gfx::Point point,bool floating){
 PixelMenu menu(skin_);
 auto add=[&](const std::u32string& caption,const char* icon,std::function<void()> action){auto item=new PixelMenuItem(font_,skin_,caption);item->iconSkin=&toolIcons_;item->icon=icon;item->Click.connect(std::move(action));menu.addChild(item);return item;};
 if(floating){
  const auto it=std::find_if(documentPanes_.floating.begin(),documentPanes_.floating.end(),[&](const auto& f){return f.document==id;});if(it==documentPanes_.floating.end())return;const bool pinned=it->pinned;
  auto pin=add(pinned?U"取消置顶":U"置顶","pin",[this,id,pinned]{documentPanes_.pin(id,!pinned);raiseDockWidgets();invalidate();});pin->checked=[pinned]{return pinned;};
  menu.addChild(new PixelMenuSeparator(skin_));add(U"返回标签栏","move",[this,id]{returnFloatingDocumentPane(id);});
  add(U"关闭","close",[this,id]{for(std::size_t i=0;i<projects_.size();++i)if(std::to_string(projectDocument(i).identity())==id){activateProject(i);ask(Pending::CloseDocument);break;}});
 }else if(workspace::panes::has(documentPanes_.paneOnly,id)){
  add(U"浮动文档","move",[this,id,point]{floatDocumentPane(id,point);});
 }else{
  auto activate=[this,id]{for(std::size_t i=0;i<projects_.size();++i)if(std::to_string(projectDocument(i).identity())==id){activateProject(i);return currentDocument().identity()==projectDocument(i).identity();}return false;};
  add(U"关闭","close",[this,activate]{if(activate())ask(Pending::CloseDocument);});
  menu.addChild(new PixelMenuSeparator(skin_));
  auto closeRange=[this,id](int scope){
   auto range=std::dynamic_pointer_cast<PaneCloseRange>(getProperty("moonsprite.pane-close-range"));
   if(!range){range=std::make_shared<PaneCloseRange>(this);setProperty(range);
    range->timer.Tick.connect([this,weak=std::weak_ptr<PaneCloseRange>(range)]{
     const auto state=weak.lock();if(!state)return;
     if(pending_!=Pending::None||scriptSaving_)return;
     if(!state->waiting.empty()){
      const auto waiting=std::find_if(projects_.begin(),projects_.end(),[&](const auto& owner){return std::to_string(owner->value->identity())==state->waiting;});
      if(waiting!=projects_.end()){
       const auto identity=(*waiting)->value->identity();
       if(backgroundSaveBusy(identity)||std::any_of(deferredSaveCloses_.begin(),deferredSaveCloses_.end(),[&](const auto& close){return close.identity==identity;})||std::any_of(queuedSaves_.begin(),queuedSaves_.end(),[&](const auto& save){return save.identity==identity;}))return;
       state->documents.clear();state->timer.stop();state->waiting.clear();return;
      }state->waiting.clear();
     }
     while(!state->documents.empty()){
      const auto target=state->documents.front();state->documents.erase(state->documents.begin());
      for(std::size_t i=0;i<projects_.size();++i)if(std::to_string(projectDocument(i).identity())==target){
       state->waiting=target;activateProject(i);ask(Pending::CloseDocument);return;
      }
     }state->timer.stop();
    });
   }
   range->documents.clear();range->waiting.clear();
   std::vector<std::string> visible;for(const auto& owner:projects_){const auto target=std::to_string(owner->value->identity());if(!documentPanes_.hidden(target))visible.push_back(target);}
   const auto at=std::find(visible.begin(),visible.end(),id);if(at==visible.end())return;
   for(auto it=visible.begin();it!=visible.end();++it)if((scope==0&&it<at)||(scope==1&&it>at)||(scope==2&&it!=at))range->documents.push_back(*it);
   if(!range->documents.empty())range->timer.start();
  };
  add(U"关闭左侧标签","close",[closeRange]{closeRange(0);});
  add(U"关闭右侧标签","close",[closeRange]{closeRange(1);})->setProperty(std::make_shared<ui::Property>("moonsprite.pane-menu.close-right"));
  add(U"关闭其他标签","close",[closeRange]{closeRange(2);});
  menu.addChild(new PixelMenuSeparator(skin_));
  add(U"重复视图","copy",[this,activate]{
   if(!activate())return;const auto source=projectFolderSource();if(source.empty()){status_=U"此工程没有可重新打开的文件路径。";invalidate();return;}
   setProperty(std::make_shared<ui::Property>("moonsprite.duplicate-document-open"));
   struct Reset{Editor& editor;~Reset(){editor.removeProperty("moonsprite.duplicate-document-open");}} reset{*this};openPath(source);
  });
  add(U"浮动文档","move",[this,id,point]{floatDocumentPane(id,point);});
  add(U"在文件夹中打开","folderOpen",[this,activate]{if(activate())openProjectFolder();});
 }
 menu.showPopup(point,display());requestFocus();
}
void Editor::layoutDocumentPanes(){
 if(documentPanePainting_)return;
 auto syncEntrances=[this]{
  if(bounds().isEmpty())return;
  auto state=std::dynamic_pointer_cast<PaneEntrances>(getProperty(PaneEntrances::key));const bool enabled=ui_motion::level==ui_motion::Level::Normal||ui_motion::level==ui_motion::Level::Full;if(!enabled&&!state)return;if(!state){state=std::make_shared<PaneEntrances>();setProperty(state);}std::set<std::string> live;
  const auto layout=documentPanes_.visible();const auto preview=std::dynamic_pointer_cast<PaneDockMotion>(getProperty(PaneDockMotion::key));
  for(const auto& session:projects_)if(session->value){const auto id=std::to_string(session->value->identity()),name=std::string(paneEntrancePrefix)+id;const bool floating=panePaintRank(documentPanes_,id)>0;
   const auto path=floating?std::string("floating"):paneMountPath(layout,id);const bool show=enabled&&documentOpen_&&!homeOpen_&&!advancedActive()&&!path.empty()&&!getProperty("moonsprite.pane-return-preview."+id)&&(!preview||preview->target!=id);
   if(!show&&!ui_motion::EmbeddedEntranceLayer::find(*this,name.c_str()))continue;live.insert(name);const auto token=std::max<std::uint64_t>(1,std::hash<std::string>{}(path));
   ui_motion::EmbeddedEntranceLayer::sync(*this,show?token:0,show?documentPaneBounds(id):gfx::Rect{},[this,id](ui::Widget& widget){for(auto current=&widget;current&&current!=this;current=current->parent())if(current->getProperty("moonsprite.document-controls."+id))return true;return id==std::to_string(currentDocument().identity())&&(&widget==canvasHorizontal_||&widget==canvasVertical_);},name.c_str(),false,[this,id]{
    const auto body=documentPaneBounds(id);gfx::Region region(body);const int ownRank=panePaintRank(documentPanes_,id);const bool pinned=std::any_of(documentPanes_.floating.begin(),documentPanes_.floating.end(),[&](const auto& value){return value.document==id&&value.pinned;});
    if(!pinned&&docking_.custom){const auto local=gfx::Rect(body).offset(-bounds().origin());auto clipped=nativeColumnClip(docking_,columnGeometry(uiLogical(bounds())),-1,local,uiScale,[](int){return std::uint64_t(0);},[this](int column){return ui_motion::enteringColumn(*this,column);});clipped.region.offset(bounds().origin());region&=clipped.region;}
    for(const auto& other:documentPanes_.floating)if(other.document!=id&&panePaintRank(documentPanes_,other.document)>ownRank&&!getProperty("moonsprite.pane-return-preview."+other.document))region-=gfx::Region(floatingPaneFrame(other));
    if(pending_!=Pending::None&&!ui_motion::EmbeddedEntranceLayer::active(*this))region-=gfx::Region(dialogDisplayBounds());if(display())for(auto window:display()->getWindows())if(window!=this->window()&&window->isVisible()&&!ui_motion::paintsToGroup(*window))region-=gfx::Region(window->bounds());return region;
   },floating?nullptr:ui_motion::workspaceEntranceKey,[this,id]{return documentPaneBounds(id);});
  }
  for(const auto& name:state->names)if(!live.count(name)){ui_motion::EmbeddedEntranceLayer::sync(*this,0,{},[](ui::Widget&){return false;},name.c_str());removeProperty(name);ui_motion::WidgetState::get(*this)->policyUpdates.erase(name);}
  state->names=std::move(live);if(auto registry=std::dynamic_pointer_cast<ui_motion::EmbeddedGroups>(getProperty(ui_motion::EmbeddedGroups::key)))registry->groups.erase(std::remove_if(registry->groups.begin(),registry->groups.end(),[](const auto& weak){return weak.expired();}),registry->groups.end());
 };
 const auto viewport=bounds();
 constexpr auto clipKey="moonsprite.floating-document-paint-clip";
 if(!documentPanes_.floating.empty()&&!advancedActive()&&!homeOpen_){
  if(!getProperty(clipKey))setProperty(std::make_shared<ui::Property>(clipKey));
 }else removeProperty(clipKey);
 auto previousViewport=std::dynamic_pointer_cast<PaneViewport>(getProperty("moonsprite.pane-viewport"));
 if(previousViewport&&previousViewport->bounds!=viewport){
  for(auto& floating:documentPanes_.floating){auto frame=floatingPaneFrame(floating);
   frame.x=std::clamp(frame.x,viewport.x,std::max(viewport.x,viewport.x2()-frame.w));
   frame.y=std::clamp(frame.y,viewport.y,std::max(viewport.y,viewport.y2()-frame.h));
   floating.initial=paneRect(frame);
  }
 }
 if(!previousViewport)setProperty(std::make_shared<PaneViewport>(viewport));else previousViewport->bounds=viewport;

 // A real sibling surface provides native occlusion over docked controls.
 const auto existing=children();
 for(auto child:existing)if(child->getProperty("moonsprite.document-pane-surface")){
  bool live=false;for(const auto& f:documentPanes_.floating)if(child->getProperty("moonsprite.document-pane."+f.document)){live=true;break;}
  if(!live){removeChild(child);delete child;}
 }
 for(const auto& f:documentPanes_.floating){
  FloatingColumnSurface* surface=nullptr;
  for(auto child:children())if(child->getProperty("moonsprite.document-pane."+f.document)){surface=dynamic_cast<FloatingColumnSurface*>(child);break;}
  if(!surface){surface=new FloatingColumnSurface;surface->setProperty(std::make_shared<ui::Property>("moonsprite.document-pane-surface"));surface->setProperty(std::make_shared<ui::Property>("moonsprite.document-pane."+f.document));addChild(surface);
   const auto paintOwner=std::make_shared<PaneSurfacePaint>(f.document);
   surface->paint=[this,surface,paintOwner](ui::Graphics& child){
    ui::Graphics g(child.display(),base::AddRef(child.getInternalSurface()),bounds().x,bounds().y);
    g.saveClip();g.clipRect(child.getClipBounds().offset(surface->bounds().origin()-bounds().origin()));
    setProperty(paintOwner);
    struct Restore{Editor& editor;~Restore(){editor.removeProperty("moonsprite.pane-surface-paint");}} restore{*this};
    paintDocumentPanes(g);g.restoreClip();
   };
  }
  // The occluding surface is the document input host, not a dead overlay.
  surface->pointer=[this](ui::Message* message){if(dynamic_cast<ui::MouseMessage*>(message)){onProcessMessage(message);return true;}return false;};
  surface->setVisible(!advancedActive()&&!homeOpen_&&!getProperty("moonsprite.pane-return-preview."+f.document));const auto frame=floatingPaneFrame(f);if(surface->bounds()!=frame)surface->setBounds(frame);
 }
 if(advancedActive()){syncEntrances();return;}
 if(!documentPanes_.visible()&&documentPanes_.floating.empty()){
  if(documentOpen_){auto& previous=documentPaneViews_[currentDocument().identity()].bounds;const auto full=documentPaneBounds(documentPanes_.main);if(!previous.isEmpty()&&previous!=full)currentView().canvas.offset(full.center()-previous.center());previous=full;}syncEntrances();return;
 }
 for(const auto& session:projects_){if(!session->value)continue;const auto id=session->value->identity();const auto area=documentPaneBounds(std::to_string(id));if(area.isEmpty())continue;
  auto& display=documentPaneViews_[id];if(!display.bounds.isEmpty()&&display.bounds!=area){
    const bool resizingColumn=bool(documentPaneResize_)||(panelGesture_.id>=0&&panelGesture_.edges)||sizeDrag_==SizeDrag::DockWidth||sizeDrag_==SizeDrag::Timeline||sizeDrag_==SizeDrag::ColorSplit;
    if(resizingColumn){
      if(runtimePreferences_.index("editing.rotationIndicatorPosition.Select")!=1){const auto old=display.bounds.center(),next=area.center();const auto delta=session->view.rotation.inverse({double(next.x-old.x),double(next.y-old.y)},{0,0});session->view.canvas.offset(delta.x-(next.x-old.x),delta.y-(next.y-old.y));}
    }else session->view.canvas.offset(area.center()-display.bounds.center());
  }else if(display.bounds.isEmpty())session->view.canvas.offset(area.center()-documentWorkspaceViewport().center());display.bounds=area;
 }
 syncEntrances();
}

// EditorCanvasHost: render secondary sessions without rebinding global panels,
// listeners or gesture owners. Restore the active context before returning.
void Editor::paintDocumentPanes(ui::Graphics& g){
 auto surfacePaint=std::dynamic_pointer_cast<PaneSurfacePaint>(getProperty("moonsprite.pane-surface-paint"));
 if(!surfacePaint&&!documentPanes_.floating.empty()){
  const auto damage=gfx::Rect(g.getClipBounds()).offset(bounds().origin());
  for(bool pinned:{true,false}){
   for(auto it=documentPanes_.floating.rbegin();it!=documentPanes_.floating.rend();++it)
    if(it->pinned==pinned&&floatingPaneFrame(*it).contains(damage)){surfacePaint=std::make_shared<PaneSurfacePaint>(it->document);break;}
   if(surfacePaint)break;
  }
 }
 if(advancedActive()){paintCanvas(g);return;}
 const bool split=bool(documentPanes_.visible())||!documentPanes_.floating.empty();
 if(!split){
  if(canvasViewport().intersects(gfx::Rect(g.getClipBounds()).offset(bounds().origin())))paintCanvas(g);
  return;
 }
 const auto selected=activeSession_;const auto document=activeDocument_;
 const auto repeated=tileRepeatIdentity_;const auto viewport=documentPaneViewport_;documentPanePainting_=true;
 struct Restore {Editor& e;std::shared_ptr<ProjectSession> session;std::shared_ptr<Document> document;std::uint64_t repeat;std::optional<gfx::Rect> viewport;~Restore(){e.activeSession_=session;e.activeDocument_=document;e.tileRepeatIdentity_=repeat;e.documentPaneViewport_=viewport;e.documentPanePainting_=false;}} restore{*this,selected,document,repeated,viewport};
 const auto hoverAction=std::dynamic_pointer_cast<PaneHeaderHover>(getProperty(PaneHeaderHover::key));
 if(split){
  auto paintPane=[&](const auto& session){
  if(!session->value)return;
  const auto id=session->value->identity();const auto key=std::to_string(id);
  const auto floating=std::find_if(documentPanes_.floating.begin(),documentPanes_.floating.end(),[&](const auto& f){return f.document==key;});
  if(!surfacePaint&&floating!=documentPanes_.floating.end())return;
  const auto pane=documentPaneBounds(key);if(pane.isEmpty())return;
  const auto damage=gfx::Rect(g.getClipBounds()).offset(bounds().origin());
  if(floating!=documentPanes_.floating.end()){
   const auto physicalFrame=floatingPaneFrame(*floating);
   if(!physicalFrame.intersects(damage))return;
   if(!pane.contains(damage)){
    const auto frame=gfx::Rect(physicalFrame).offset(-bounds().origin());
    g.saveClip();gfx::Region shell(frame);shell-=gfx::Region(gfx::Rect(pane).offset(-bounds().origin()));g.clipRegion(shell);
    // FloatingColumnSurface is an opaque host. Start its translucent skin
    // corners from a defined base instead of accumulating the previous frame.
    g.fillRect(skin_["background"],frame);
    {
     UiPaintScale scale(g,frame.origin());const gfx::Rect local(0,0,frame.w/uiScale,frame.h/uiScale);
     ColumnChrome::paint(skin_,g,local);
     skin_.draw(g,"panel_content",ColumnChrome::workspaceBounds(local));
     const auto actions=floatingPaneActions(local);
     g.saveClip();g.clipRect({0,0,std::max(0,actions.front().x-UiSpacing::related),ColumnChrome::headerHeight});
     ColumnChrome::drawTitle(skin_,font_,g,local,session->value->name());g.restoreClip();
     const auto press=std::dynamic_pointer_cast<PaneHeaderDrag>(getProperty("moonsprite.pane-header-drag"));
     constexpr std::array icons{"pin","move","close"};
     for(std::size_t i=0;i<actions.size();++i){
      const auto& action=actions[i];const auto hit=uiPhysical(action).offset(physicalFrame.origin());
      const bool hover=hoverAction&&hoverAction->action==hit;
      const bool held=press&&press->document==key&&press->actionBounds==hit;
      skin_.draw(g,held&&hover?"icon_button.pressed":hover?"icon_button.hover":floating->pinned&&i==0?"icon_button.selected":"icon_button.normal",action);
      toolIcons_.draw(g,icons[i],{action.x+2,action.y+2,11,11},true);
     }
    }
    g.restoreClip();
   }
  }
  if(!pane.intersects(damage))return;
  activeSession_=session;activeDocument_=session->value;tileRepeatIdentity_=id;documentPaneViewport_=pane;
  auto paint=[&]{if(ui_motion::entranceLayers.empty()){paintCanvas(g);return;}ui_motion::EmbeddedEntranceLayer::paintContent(*this,(std::string(paneEntrancePrefix)+std::to_string(id)).c_str(),g,gfx::Rect(pane).offset(-bounds().origin()),[&](ui::Graphics& target){paintCanvas(target);if(const auto owner=ui_motion::EmbeddedEntranceLayer::find(*this,(std::string(paneEntrancePrefix)+std::to_string(id)).c_str());owner&&owner->uiLayer()&&target.getInternalSurface()==owner->surface().get()&&session==selected&&canvasHorizontal_&&canvasHorizontal_->isVisible()&&canvasVertical_->isVisible()){UiPaintScale scale(target);paintScrollbarCorner(target,canvasViewport());}});};
  if(session==selected)paint();
  else{auto& cache=documentPaneViews_[id].renderer;std::swap(renderer_,cache);
   struct RestoreRenderer {CanvasRenderer& a;CanvasRenderer& b;~RestoreRenderer(){std::swap(a,b);}} restoreRenderer{renderer_,cache};
   renderer_.setRelativeLuminance(session->view.relativeLuminance);paint();
  }
  };
  if(surfacePaint){
   const auto owner=std::find_if(projects_.begin(),projects_.end(),[&](const auto& session){return session->value&&std::to_string(session->value->identity())==surfacePaint->document;});
   if(owner!=projects_.end())paintPane(*owner);
  }else for(const auto& session:projects_)paintPane(session);
 }
 activeSession_=selected;activeDocument_=document;tileRepeatIdentity_=repeated;documentPaneViewport_=viewport;
 if(surfacePaint)return;
 const auto paintedRegions=documentPaneRegions();
 g.saveClip();
 gfx::Region dockChrome(g.getClipBounds());
 for(const auto& f:documentPanes_.floating)dockChrome-=gfx::Region(floatingPaneFrame(f).offset(-bounds().origin()));
 g.clipRegion(dockChrome);
 for(const auto& region:paintedRegions.leaves){
  const auto& r=region.bounds;const DockedDocumentChrome chrome({int(std::round(r.left)),int(std::round(r.top)),int(std::round(r.right))-int(std::round(r.left)),int(std::round(r.bottom))-int(std::round(r.top))},region.node->document!=documentPanes_.main);
  if(!split)continue;
  const auto frame=gfx::Rect(chrome.frame).offset(-bounds().origin()),body=gfx::Rect(chrome.content).offset(-bounds().origin());
  gfx::Region shell(frame);shell-=gfx::Region(body);g.saveClip();g.clipRegion(shell);
  {UiPaintScale scale(g,frame.origin());const gfx::Rect local(0,0,frame.w/uiScale,frame.h/uiScale);
   ColumnChrome::paint(skin_,g,local,false);
   const auto content=chrome.titled?ColumnChrome::workspaceBounds(local,false):gfx::Rect(Layout::inset,Layout::inset,std::max(0,local.w-2*Layout::inset),std::max(0,local.h-2*Layout::inset));
   skin_.draw(g,"panel_content",content);
   if(chrome.titled){const auto it=std::find_if(projects_.begin(),projects_.end(),[&](const auto& session){return std::to_string(session->value->identity())==region.node->document;});if(it!=projects_.end()){
    const auto close=ColumnChrome::closeBounds(local,false);g.saveClip();g.clipRect({0,0,std::max(0,close.x-UiSpacing::related),ColumnChrome::headerHeight});ColumnChrome::drawTitle(skin_,font_,g,local,(*it)->value->name(),false);g.restoreClip();
    const auto drag=std::dynamic_pointer_cast<PaneHeaderDrag>(getProperty("moonsprite.pane-header-drag"));const bool hover=hoverAction&&hoverAction->action==chrome.close,held=drag&&drag->action==3&&drag->document==region.node->document;
    skin_.draw(g,held&&hover?"icon_button.pressed":hover?"icon_button.hover":"icon_button.normal",close);toolIcons_.draw(g,"close",{close.x+2,close.y+2,11,11},true);
   }}
  }g.restoreClip();
 }
 for(const auto& divider:paintedRegions.dividers){const auto& r=divider.bounds;gfx::Rect bar(int(std::round(r.left)),int(std::round(r.top)),int(std::round(r.width)),int(std::round(r.height)));bar.offset(-bounds().origin());g.fillRect(skin_["panel"],bar);}
 g.restoreClip();
}

void Editor::syncDocumentPaneDrag(){
 auto drag=std::dynamic_pointer_cast<PaneHeaderDrag>(getProperty("moonsprite.pane-header-drag"));
 if(!drag)drag=std::dynamic_pointer_cast<PaneHeaderDrag>(getProperty("moonsprite.tab-dock-drag"));
 DockFeedback* overlay=nullptr;
 for(auto child:children())if(child->getProperty("moonsprite.document-pane-drag-overlay")){overlay=static_cast<DockFeedback*>(child);break;}
 const bool visible=drag&&drag->moved&&!drag->resizeEdges&&!drag->floating&&!homeOpen_&&!advancedActive()&&pending_==Pending::None;
 if(!overlay&&visible){overlay=new DockFeedback;overlay->setProperty(std::make_shared<ui::Property>("moonsprite.document-pane-drag-overlay"));overlay->paint=[this](ui::Graphics& g){paintDocumentPaneDrag(g);};addChild(overlay);}
 auto motion=std::dynamic_pointer_cast<PaneDockMotion>(getProperty(PaneDockMotion::key));
 const auto placement=visible?drag->placement:std::optional<workspace::panes::Placement>{};
 if(!placement){
  if(motion){const auto damage=motion->source;removeProperty(PaneDockMotion::key);layoutDocumentPanes();layoutCanvasScrollBars();syncQuickCommands();invalidateRect(damage);}
 }else{
  const auto target=placement->preview.empty()?placement->target:placement->preview;
  if(motion)motion->readingRaw=true;
  const auto source=documentPaneBounds(target);
  if(motion)motion->readingRaw=false;
  if(!motion||motion->target!=target||motion->direction!=placement->direction||motion->source!=source){
   const auto previous=motion?motion->source:gfx::Rect{};
   if(!motion){motion=std::make_shared<PaneDockMotion>();setProperty(motion);}
   motion->target=target;motion->direction=placement->direction;motion->source=source;motion->publish(1,1);
   layoutDocumentPanes();layoutCanvasScrollBars();syncQuickCommands();invalidateRect(previous);invalidateRect(source);
  }
 }
 if(overlay){
  if(overlay->bounds()!=bounds())overlay->setBounds(bounds());
  overlay->setVisible(visible);
  if(visible){
   if(children().back()!=overlay)moveChildTo(overlay,children().back());
   const int width=std::clamp(drag->initialFrame.w,120*uiScale,240*uiScale);
   const double ratio=std::clamp(double(drag->start.x-drag->initialFrame.x)/std::max(1,drag->initialFrame.w),0.,1.);
   const gfx::Rect ghost(drag->last.x-int(ratio*width),drag->last.y-std::clamp(drag->start.y-drag->initialFrame.y,0,drag->initialFrame.h),width,std::max(uiScale,drag->initialFrame.h));
   auto damage=ghost; // The stationary band is damaged only when its target changes.
   if(drag->returnIndex)damage|=uiPhysical(gfx::Rect(0,Layout::documentY,uiLogical(bounds()).w,Layout::projectTabHeight)).offset(bounds().origin());
   overlay->invalidateRect(drag->feedbackBounds);overlay->invalidateRect(damage);drag->feedbackBounds=damage;
  }
 }
}

void Editor::paintDocumentPaneDrag(ui::Graphics& g){
 auto drag=std::dynamic_pointer_cast<PaneHeaderDrag>(getProperty("moonsprite.pane-header-drag"));
 if(!drag)drag=std::dynamic_pointer_cast<PaneHeaderDrag>(getProperty("moonsprite.tab-dock-drag"));
 if(drag&&drag->moved){
  if(const auto motion=std::dynamic_pointer_cast<PaneDockMotion>(getProperty(PaneDockMotion::key));motion&&!motion->band.isEmpty()){
   // Same translucent accent preview as dockable columns.
   const auto full=motion->fullBand.offset(-bounds().origin());
   const double sx=double(motion->band.w)/std::max(1,full.w),sy=double(motion->band.h)/std::max(1,full.h);
   g.save();g.concat(gfx::Matrix::MakeAll(sx,0,(1-sx)*(full.x+full.w*.5+g.getInternalDeltaX()),0,sy,(1-sy)*(full.y+full.h*.5+g.getInternalDeltaY()),0,0,1));
   paintDockBand(g,skin_,full);g.restore();
  }
  if(drag->returnIndex&&!drag->resizeEdges){int index=0,x=uiPhysical(gfx::Rect(4,Layout::documentY,1,1)).x;
   for(const auto& tab:projectTabRects_)if(!tab.isEmpty()){x=tab.x;if(index++==*drag->returnIndex)break;x=tab.x2();}
   const int y=uiPhysical(gfx::Rect(0,Layout::documentY+3,1,1)).y;g.fillRect(gfx::rgba(41,121,255),{x-bounds().x,y-bounds().y,2*uiScale,(Layout::projectTabHeight-6)*uiScale});
   if(drag->floating){
    const auto owner=std::find_if(projects_.begin(),projects_.end(),[&](const auto& session){return std::to_string(session->value->identity())==drag->document;});
    if(owner!=projects_.end()){
     const int width=std::min(240*uiScale,std::max(120*uiScale,drag->initialFrame.w));
     const double ratio=std::clamp(double(drag->start.x-drag->initialFrame.x)/std::max(1,drag->initialFrame.w),0.,1.);
     const int left=std::clamp(drag->last.x-int(ratio*width),bounds().x,std::max(bounds().x,bounds().x2()-width));
     const gfx::Rect ghost(left-bounds().x,Layout::documentY*uiScale,width,Layout::projectTabHeight*uiScale);
     UiPaintScale scale(g,ghost.origin());const gfx::Rect local(0,0,width/uiScale,Layout::projectTabHeight);skin_.draw(g,"panel_tab_active",local);
     g.saveClip();g.clipRect(local);toolIcons_.draw(g,"image",{3,2,11,11},true);font_.draw(g,(*owner)->value->name(),17,3,skin_["text"]);g.restoreClip();
    }
   }
  }
  if(!drag->floating&&!drag->resizeEdges){
   const auto owner=std::find_if(projects_.begin(),projects_.end(),[&](const auto& session){return std::to_string(session->value->identity())==drag->document;});
   if(owner!=projects_.end()){
    const int width=std::clamp(drag->initialFrame.w,120*uiScale,240*uiScale);
    const double ratio=std::clamp(double(drag->start.x-drag->initialFrame.x)/std::max(1,drag->initialFrame.w),0.,1.);
    const gfx::Point origin(drag->last.x-int(ratio*width)-bounds().x,drag->last.y-std::clamp(drag->start.y-drag->initialFrame.y,0,drag->initialFrame.h)-bounds().y);
    UiPaintScale scale(g,origin);const gfx::Rect local(0,0,width/uiScale,std::max(1,drag->initialFrame.h/uiScale));skin_.draw(g,"panel_tab_active",local);
    g.saveClip();g.clipRect(local);toolIcons_.draw(g,"image",{3,2,11,11},true);font_.draw(g,(*owner)->value->name(),17,3,skin_["text"]);g.restoreClip();
   }
  }
 }

}

bool Editor::processDocumentPanes(ui::Message* msg){
 if((documentPaneResize_||getProperty("moonsprite.pane-header-drag"))&&queuePanePointer(*this,msg,[this](ui::Message* event){processDocumentPanes(event);}))return true;
 struct SyncDrag{Editor& e;bool dragging;~SyncDrag(){if(dragging)e.syncDocumentPaneDrag();}} syncDrag{*this,(msg->type()==ui::kMouseMoveMessage||msg->type()==ui::kMouseUpMessage||msg->type()==ui::kKeyDownMessage||msg->type()==ui::kFocusLeaveMessage)&&(projectTabDragging_||bool(getProperty("moonsprite.pane-header-drag"))||bool(getProperty("moonsprite.tab-dock-drag")))};
 if(advancedActive()||homeOpen_||pending_!=Pending::None){
  const bool captured=documentPaneResize_.has_value()||bool(getProperty("moonsprite.pane-header-drag"))||bool(getProperty("moonsprite.pane-middle-pan"));
  if(const auto drag=std::dynamic_pointer_cast<PaneHeaderDrag>(getProperty("moonsprite.pane-header-drag")))removeProperty("moonsprite.pane-return-preview."+drag->document);
  documentPaneResize_.reset();documentPaneResizeId_.clear();removeProperty("moonsprite.pane-header-drag");removeProperty("moonsprite.pane-middle-pan");
  if(captured){if(hasCapture())releaseMouse();layoutDocumentPanes();layoutCanvasScrollBars();syncQuickCommands();invalidate();}return false;
 }
 const auto mouse=dynamic_cast<ui::MouseMessage*>(msg);
 if(const auto pan=std::dynamic_pointer_cast<PaneMiddlePan>(getProperty("moonsprite.pane-middle-pan"))){
  const auto owner=pan->document.lock();
  const bool lostFocus=msg->type()==ui::kFocusLeaveMessage&&!manager()->getFocus();
  if(!owner||!hasCapture()||lostFocus){
   NativePointerFrame::cancel(*this);removeProperty("moonsprite.pane-middle-pan");
   if(hasCapture())releaseMouse();updateDocumentPaneHeaderHover();updateNavigationCursor();return true;
  }
  auto apply=[this,pan](gfx::Point point,bool finish){
   if(!hasCapture()||getProperty("moonsprite.pane-middle-pan")!=pan)return;
   const auto document=pan->document.lock();
   const auto owner=std::find_if(projects_.begin(),projects_.end(),[&](const auto& session){return session->value==document;});
   if(!document||owner==projects_.end())return;
   const auto previous=(*owner)->view.canvas;
   {
    struct RestorePan{
     Editor& editor;std::shared_ptr<ProjectSession> session;std::shared_ptr<Document> document;
     ~RestorePan(){editor.activeSession_=session;editor.activeDocument_=document;editor.documentPaneViewport_.reset();}
    } restore{*this,activeSession_,activeDocument_};
    activeSession_=*owner;activeDocument_=document;documentPaneViewport_=pan->viewport;
    const auto target=pan->motion.move({point.x,point.y});
    currentView().canvas.x=pan->motion.origin.x;currentView().canvas.y=pan->motion.origin.y;
    panCanvasDisplay(target.x-pan->motion.origin.x,target.y-pan->motion.origin.y);
    constrainCanvas(false);
    if(finish)saveDocumentView();
   }
   if(previous!=(*owner)->view.canvas){layoutCanvasScrollBars();invalidateRect(pan->viewport);}
  };
  if(mouse&&msg->type()==ui::kMouseMoveMessage){
   const auto point=mouse->position();
   if(mouse->display())NativePointerFrame::queue(*this,[apply,point]{apply(point,false);});
   else apply(point,false);
   return true;
  }
  if(mouse&&msg->type()==ui::kMouseUpMessage){
   if(mouse->button()!=ui::kButtonMiddle&&mouse->button()!=ui::kButtonNone)return true;
   NativePointerFrame::cancel(*this);apply(mouse->position(),true);
   removeProperty("moonsprite.pane-middle-pan");releaseMouse();updateDocumentPaneHeaderHover();updateNavigationCursor();return true;
  }
  return false;
 }
 if(const auto drag=std::dynamic_pointer_cast<PaneHeaderDrag>(getProperty("moonsprite.pane-header-drag"))){
  const bool cancel=!hasCapture()||msg->type()==ui::kFocusLeaveMessage||(msg->type()==ui::kKeyDownMessage&&static_cast<ui::KeyMessage*>(msg)->scancode()==ui::kKeyEsc);
  if(cancel){NativePointerFrame::cancel(*this);removeProperty("moonsprite.pane-return-preview."+drag->document);removeProperty("moonsprite.pane-header-drag");if(hasCapture())releaseMouse();layoutDocumentPanes();layoutCanvasScrollBars();syncQuickCommands();invalidate();return true;}
  if(mouse&&msg->type()==ui::kMouseMoveMessage){
   const auto p=mouse->position();const auto previous=drag->last;drag->last=p;paletteMousePosition_=p;
   if(drag->action){updateDocumentPaneHeaderHover();return true;}
   drag->moved=drag->moved||std::hypot(double(p.x-drag->start.x),double(p.y-drag->start.y))>=5*uiScale;
   if(!drag->moved)return true;
   drag->placement.reset();drag->returnIndex.reset();
   const auto rc=uiLogical(bounds());const auto strip=uiPhysical(gfx::Rect(rc.x,rc.y+Layout::documentY,rc.w,Layout::projectTabHeight));
   if(!drag->floating&&strip.contains(p)){int index=0;for(const auto& tab:projectTabRects_)if(!tab.isEmpty()){if(p.x<tab.center().x)break;++index;}drag->returnIndex=index;drag->dockTarget.reset();}
   else if(!drag->floating){std::vector<workspace::panes::DockTarget> targets;const auto dockRegions=documentPaneRegions();for(const auto& leaf:dockRegions.leaves)targets.push_back({leaf.node->document,leaf.bounds});
    workspace::panes::DockOptions options;options.exclude=drag->document;options.current=drag->dockTarget;options.outerSlop=18*uiScale;options.previous=workspace::panes::Point{double(previous.x),double(previous.y)};
    const auto hit=workspace::panes::dockTargetAt(targets,{double(p.x),double(p.y)},options);
    drag->dockTarget=hit.target;
    if(hit.target&&hit.direction)drag->placement=workspace::panes::Placement{drag->document,hit.target->pane,*hit.direction,{}};
   }
   if(drag->floating){
    const auto previewKey="moonsprite.pane-return-preview."+drag->document;
    removeProperty(previewKey); // The return cue must not hide/reflow a captured floating frame.
    auto it=std::find_if(documentPanes_.floating.begin(),documentPanes_.floating.end(),[&](const auto& f){return f.document==drag->document;});
    if(it!=documentPanes_.floating.end()){
     const auto viewport=bounds();const auto delta=p-drag->start;auto next=drag->initialFrame;
     if(drag->resizeEdges)next=resizedPanel(next,delta,drag->resizeEdges,viewport,{96*uiScale,64*uiScale});
     else {next.x=std::clamp(next.x+delta.x,viewport.x-next.w+160*uiScale,std::max(viewport.x-next.w+160*uiScale,viewport.x2()-120*uiScale));next.y=std::clamp(next.y+delta.y,viewport.y,std::max(viewport.y,viewport.y2()-ColumnChrome::headerHeight*uiScale));}
     const auto applyFloating=[this,drag,next]{
      if(!hasCapture()||getProperty("moonsprite.pane-header-drag")!=drag)return;
      auto floating=std::find_if(documentPanes_.floating.begin(),documentPanes_.floating.end(),[&](const auto& f){return f.document==drag->document;});
      if(floating==documentPanes_.floating.end())return;
      const auto previous=floatingPaneFrame(*floating);if(previous==next)return;
      const bool translate=previous.size()==next.size()&&!std::getenv("MOONSPRITE_PANE_GEOMETRY_REFERENCE");
      if(!translate){floating->initial=paneRect(next);layoutDocumentPanes();layoutCanvasScrollBars();syncQuickCommands();invalidateRect(previous);invalidateRect(next);return;}
      const auto delta=next.origin()-previous.origin();
      std::vector<ui::Widget*> moving;
      const auto surfaceKey="moonsprite.document-pane."+drag->document,controlsKey="moonsprite.document-controls."+drag->document;
      for(auto child:children())if(child->isVisible()&&(child->hasProperty(surfaceKey)||child->hasProperty(controlsKey)||
          (drag->document==std::to_string(currentDocument().identity())&&(child==canvasHorizontal_||child==canvasVertical_))))moving.push_back(child);
      auto visible=[&]{
       gfx::Region result;for(auto child:moving){gfx::Region part;child->getDrawableRegion(part,ui::Widget::kCutTopWindowsAndUseChildArea);result|=part;}
       // LAF cuts native windows, not sibling floating documents/inspectors.
       // Respect the actual sibling order at both ends of the pixel move.
       bool above=false;for(auto child:children()){
        if(std::find(moving.begin(),moving.end(),child)!=moving.end()){above=true;continue;}
        if(above&&child->isVisible()&&!child->hasProperty("moonsprite.document-pane-drag-overlay"))result-=gfx::Region(child->bounds());
       }
       return result;
      };
      const auto before=visible();
      // The translucent frame rim includes the stationary backdrop.
      auto opaqueInterior=previous;
      opaqueInterior.shrink(2*uiScale);
      auto reusable=before;
      reusable&=gfx::Region(opaqueInterior);
      SurfaceTranslation translation(display(),std::move(reusable));
      translation.exclude(getUpdateRegion());
      for(auto child:moving)translation.excludeDirty(*child);
      const auto coverage=previous|next;const ScopedGeometryDamage geometryDamage(coverage);
      floating->initial=paneRect(next);
      for(const auto& owner:projects_)if(std::to_string(owner->value->identity())==drag->document){owner->view.canvas.offset(delta);documentPaneViews_[owner->value->identity()].bounds.offset(delta);break;}
      // Toolbar sync receives the translated viewport but retains its controls.
      setProperty(std::make_shared<ui::Property>("moonsprite.document-translation"));
      struct ClearTranslation{Editor& editor;~ClearTranslation(){editor.removeProperty("moonsprite.document-translation");}} clear{*this};
      for(auto child:moving)if(!dynamic_cast<QuickCommandBar*>(child))child->offsetWidgets(delta.x,delta.y);
      syncQuickCommands();
      const auto after=visible();
      bool copied=false;
      auto damage=translation.repaint(after,delta,&copied);
      if(copied)++panelBlitMoves_;
      gfx::Region exposed;exposed.createSubtraction(before,after);damage|=exposed;
      invalidateRegion(damage);
      // Translucent toolbars above this window have a composited edge. Their
      // tiny fringe must be repaired after the backing pixels underneath move.
      bool above=false;for(auto child:children()){
       if(std::find(moving.begin(),moving.end(),child)!=moving.end()){above=true;continue;}
       if(above&&child->isVisible()&&dynamic_cast<QuickCommandBar*>(child)&&child->bounds().intersects(coverage))child->invalidate();
      }
     };
     // The outer pane pointer batch has already selected the latest sample.
     // Applying it here avoids a second frame of latency during window moves.
     applyFloating();
     return true;
    }
   }
   return true;
  }
  if(mouse&&msg->type()==ui::kMouseUpMessage){
   if(drag->floating&&!drag->action)NativePointerFrame::flush(*this);
   removeProperty("moonsprite.pane-return-preview."+drag->document);removeProperty("moonsprite.pane-header-drag");releaseMouse();updateDocumentPaneHeaderHover();
   if(drag->action){if(drag->actionBounds.contains(mouse->position())){
    if(drag->action==3){for(std::size_t i=0;i<projects_.size();++i)if(std::to_string(projectDocument(i).identity())==drag->document){activateProject(i);ask(Pending::CloseDocument);break;}}
    else if(drag->action==2)returnFloatingDocumentPane(drag->document);
    else{for(const auto& f:documentPanes_.floating)if(f.document==drag->document){documentPanes_.pin(drag->document,!f.pinned);break;}raiseDockWidgets();}
   }invalidate();return true;}
   if(drag->floating){layoutDocumentTab();layoutCanvasScrollBars();invalidate();return true;}
   if(drag->moved){if(drag->returnIndex){documentPanes_.returnPane(drag->document,*drag->returnIndex);
     std::stable_sort(projects_.begin(),projects_.end(),[&](const auto& a,const auto& b){const auto rank=[&](const auto& session){return std::find(documentPanes_.open.begin(),documentPanes_.open.end(),std::to_string(session->value->identity()))-documentPanes_.open.begin();};return rank(a)<rank(b);});
     for(std::size_t i=0;i<projects_.size();++i)if(projects_[i]==activeSession_)activeProject_=i;
     for(std::size_t i=0;i<projects_.size();++i)if(std::to_string(projectDocument(i).identity())==documentPanes_.active){activateProject(i);break;}
    }else if(drag->placement){const auto& p=*drag->placement;documentPanes_.movePane(p.document,p.target,p.direction,[this]{return std::to_string(++documentPaneSequence_);});}
   }
   layoutDocumentTab();layoutCanvasScrollBars();invalidate();return true;
  }
  return false;
 }
 if(documentPaneResize_){
  const bool cancel=!hasCapture()||msg->type()==ui::kFocusLeaveMessage||(msg->type()==ui::kKeyDownMessage&&static_cast<ui::KeyMessage*>(msg)->scancode()==ui::kKeyEsc);
  if(cancel){NativePointerFrame::cancel(*this);documentPaneResize_->ratio=documentPaneResize_->startRatio;layoutDocumentPanes();documentPaneResize_.reset();documentPaneResizeId_.clear();if(hasCapture())releaseMouse();layoutCanvasScrollBars();syncQuickCommands();invalidate();return true;}
  if(mouse&&(msg->type()==ui::kMouseMoveMessage||msg->type()==ui::kMouseUpMessage)){
   const auto previous=documentPaneResize_->ratio;
   documentPaneResize_->move({double(mouse->position().x),double(mouse->position().y)});
   if(documentPaneResize_->ratio!=previous){layoutDocumentPanes();layoutCanvasScrollBars();syncQuickCommands();}
   if(msg->type()==ui::kMouseUpMessage){if(const auto ratio=documentPaneResize_->finish(false))documentPanes_.layout=workspace::panes::resize(documentPanes_.layout,documentPaneResizeId_,*ratio);documentPaneResize_.reset();documentPaneResizeId_.clear();releaseMouse();layoutDocumentPanes();layoutCanvasScrollBars();}
   if(!std::getenv("MOONSPRITE_PANE_GEOMETRY_REFERENCE")){
    if(auto damage=std::dynamic_pointer_cast<PaneResizeDamage>(getProperty("moonsprite.pane-resize-damage")))invalidateRect(damage->area);else invalidate();
   }else invalidate();
   if(msg->type()==ui::kMouseUpMessage)removeProperty("moonsprite.pane-resize-damage");
   return true;
  }
  return false;
 }
 if(!mouse||hasCapture()||projectTabDragging_)return false;
 if(msg->type()!=ui::kMouseDownMessage&&msg->type()!=ui::kMouseWheelMessage)return false;
 if(frontWidgetAt(mouse->position(),false)!=this)return false;
 const auto startMiddlePan=[this,mouse](const std::string& id){
  if(!mouse->middle()||mouse->type()!=ui::kMouseDownMessage)return false;
  const auto at=mouse->position();const auto viewport=documentPaneBounds(id);
  if(!viewport.contains(at))return false;
  for(std::size_t index=0;index<projects_.size();++index)if(projects_[index]!=activeSession_&&std::to_string(projects_[index]->value->identity())==id){
   const auto session=projects_[index];
   activateProject(index);requestFocus();
   auto pan=std::make_shared<PaneMiddlePan>();pan->document=session->value;pan->viewport=viewport;
   pan->motion.begin({at.x,at.y},{session->view.canvas.x,session->view.canvas.y});
   setProperty(pan);captureMouse();updateDocumentPaneHeaderHover();updateNavigationCursor();return true;
  }
  return false;
 };
 // User: middle-button navigation activates its target document too.
 // Pin groups precede unpinned groups; each group's last activation is on top.
 const auto floatingSnapshot=documentPanes_.floating;
 for(bool pinned:{true,false})for(auto it=floatingSnapshot.rbegin();it!=floatingSnapshot.rend();++it){
  if(it->pinned!=pinned)continue;const auto frame=floatingPaneFrame(*it);if(!frame.contains(mouse->position()))continue;
  const auto id=it->document;const auto at=mouse->position();const int edges=panelResizeEdges(frame,at);
  const bool header=at.y<frame.y+ColumnChrome::headerHeight*uiScale;
  if(nativeCanvasColorCursor(*this))return false;
  if(msg->type()==ui::kMouseDownMessage&&!mouse->middle()){
   documentPanes_.activateFloating(id);if(id!=std::to_string(currentDocument().identity()))for(std::size_t i=0;i<projects_.size();++i)if(std::to_string(projectDocument(i).identity())==id){activateProject(i);break;}
   if(mouse->right()&&header){showDocumentPaneMenu(id,at,true);return true;}
   if(mouse->left()&&(header||edges)){
    const auto slots=floatingPaneActions({0,0,frame.w/uiScale,frame.h/uiScale});
    const auto pin=uiPhysical(slots[0]).offset(frame.origin()),back=uiPhysical(slots[1]).offset(frame.origin()),close=uiPhysical(slots[2]).offset(frame.origin());
    if(!edges&&(close.contains(at)||back.contains(at)||pin.contains(at))){
     auto press=std::make_shared<PaneHeaderDrag>();press->document=id;press->floating=true;press->action=close.contains(at)?3:back.contains(at)?2:1;press->actionBounds=close.contains(at)?close:back.contains(at)?back:pin;press->initialFrame=frame;press->start=press->last=at;setProperty(press);captureMouse();invalidateRect(frame);return true;
    }
    auto drag=std::make_shared<PaneHeaderDrag>();drag->document=id;drag->start=drag->last=at;drag->floating=true;drag->resizeEdges=edges;drag->initialFrame=frame;setProperty(drag);captureMouse();return true;
   }
  }
  if(!header&&!edges&&startMiddlePan(id))return true;
  return header||edges;
 }
 if(!documentPanes_.visible()){
  const auto id=documentPaneAt(mouse->position());
  if(!id.empty()&&id!=std::to_string(currentDocument().identity())&&!nativeCanvasColorCursor(*this)){
   if(startMiddlePan(id))return true;
   if(!mouse->middle()&&msg->type()==ui::kMouseDownMessage)for(std::size_t i=0;i<projects_.size();++i)if(std::to_string(projectDocument(i).identity())==id){activateProject(i);break;}
  }
  return false;
 }
 const auto point=mouse->position();const workspace::panes::Point hit{double(point.x),double(point.y)};const auto regions=documentPaneRegions();
 if(msg->type()==ui::kMouseDownMessage&&mouse->left())for(const auto& bar:regions.dividers)if(workspace::panes::inside(hit,bar.bounds)){
  // Recover the split container span from the captured divider and ratio.
  const bool horizontal=bar.node->orientation==workspace::panes::Orientation::Horizontal;
  const auto subtree=workspace::panes::leafIds(bar.node);double low=std::numeric_limits<double>::infinity(),high=-low;
  for(const auto& leaf:regions.leaves)if(workspace::panes::has(subtree,leaf.node->document)){low=std::min(low,horizontal?leaf.bounds.left:leaf.bounds.top);high=std::max(high,horizontal?leaf.bounds.right:leaf.bounds.bottom);}
  gfx::Rect damage;
  for(const auto& leaf:regions.leaves)if(workspace::panes::has(subtree,leaf.node->document)){const auto& r=leaf.bounds;damage|=gfx::Rect(int(std::floor(r.left)),int(std::floor(r.top)),int(std::ceil(r.right-r.left)),int(std::ceil(r.bottom-r.top)));}
  setProperty(std::make_shared<PaneResizeDamage>(damage));
  documentPaneResize_.emplace(bar.node->orientation,bar.node->ratio,hit,std::max(0.,high-low-3*uiScale));documentPaneResizeId_=bar.node->id;captureMouse();return true;
 }
 const auto leaf=workspace::panes::regionAt(regions.leaves,hit);if(!leaf)return false;
 const auto& leafRect=leaf->bounds;const DockedDocumentChrome paneChrome({int(std::round(leafRect.left)),int(std::round(leafRect.top)),int(std::round(leafRect.right))-int(std::round(leafRect.left)),int(std::round(leafRect.bottom))-int(std::round(leafRect.top))},leaf->node->document!=documentPanes_.main);

 if(mouse->middle())return startMiddlePan(leaf->node->document)||!paneChrome.content.contains(point);
 if(nativeCanvasColorCursor(*this))return false;
 for(std::size_t i=0;i<projects_.size();++i)if(std::to_string(projectDocument(i).identity())==leaf->node->document){
  if(i!=activeProject_)activateProject(i);
  if(msg->type()==ui::kMouseDownMessage&&mouse->right()&&paneChrome.titled&&point.y>=paneChrome.frame.y&&point.y<paneChrome.content.y){showDocumentPaneMenu(leaf->node->document,point,false);return true;}
  if(msg->type()==ui::kMouseDownMessage&&paneChrome.titled&&point.y>=paneChrome.frame.y&&point.y<paneChrome.content.y){if(mouse->left()){
    const auto frame=paneChrome.frame;
    auto close=ColumnChrome::closeBounds({0,0,frame.w/uiScale,ColumnChrome::headerHeight});close=uiPhysical(close);close.offset(frame.origin());
    if(close.contains(point)){auto press=std::make_shared<PaneHeaderDrag>();press->document=leaf->node->document;press->action=3;press->actionBounds=close;press->initialFrame=frame;press->start=press->last=point;setProperty(press);captureMouse();}
    else{auto drag=std::make_shared<PaneHeaderDrag>();drag->document=leaf->node->document;drag->start=drag->last=point;drag->initialFrame=frame;setProperty(drag);captureMouse();}
   }return true;}
  break;
 }
 return false;
}

void Editor::layoutDocumentTab() {
    struct AdvancedVisibility{Editor& e;~AdvancedVisibility(){e.applyAdvancedVisibility();}} advancedVisibility{*this};

    if(!documentTabNew_)return;ensureProjects();reconcileDocumentPanes();layoutDocumentPanes();

    const auto rc=uiLogical(bounds());const int available=std::max(1,rc.w-17);int total=0;

    for(std::size_t i=0;i<projects_.size();++i){if(documentPanes_.hidden(std::to_string(projectDocument(i).identity())))continue;const int w=projectWidth(projectDocument(i));if(i==activeProject_ && revealProjectTab_){if(total<projectTabScroll_)projectTabScroll_=total;else if(total+w>projectTabScroll_+available)projectTabScroll_=total+w-available;}total+=w-1;}

    revealProjectTab_=false;projectTabScroll_=std::clamp(projectTabScroll_,0,std::max(0,total-available));

    while(projectCloseButtons_.size()<projects_.size()){

      const auto index=projectCloseButtons_.size();auto close=index==0?documentTabClose_:button(U"",[this,index]{activateProject(index);ask(Pending::CloseDocument);});

      close->iconSkin=&toolIcons_;close->icon="close";close->bareTabIcon=true;close->setTransparent(true);projectCloseButtons_.push_back(close);

    }

    projectTabRects_.clear();int x=rc.x-projectTabScroll_;

    for(std::size_t i=0;i<projects_.size();++i){if(documentPanes_.hidden(std::to_string(projectDocument(i).identity()))){projectTabRects_.push_back({});projectCloseButtons_[i]->setVisible(false);continue;}const int w=projectWidth(projectDocument(i));const gfx::Rect tab(x,rc.y+Layout::documentY,w,Layout::projectTabHeight);projectTabRects_.push_back(uiPhysical(tab));auto close=projectCloseButtons_[i];close->setBounds(uiPhysical(gfx::Rect(tab.x2()-Layout::inset-11+uiGap,tab.y+1,11,tab.h-2)));close->setVisible(tab.x>=rc.x && tab.x2()<=rc.x+available);close->setEnabled(pending_==Pending::None);x+=w-1;}

    for(std::size_t i=projects_.size();i<projectCloseButtons_.size();++i)projectCloseButtons_[i]->setVisible(false);

    documentTabNew_->setBounds(uiPhysical(gfx::Rect(std::min(rc.x+available,x),rc.y+Layout::documentY,17,Layout::projectTabHeight)));documentTabNew_->setEnabled(pending_==Pending::None);documentTabNew_->setVisible(total>0);

  }

void Editor::continueWorkspaceClose(bool discard) {
  if(!closingWorkspace_)return;
  try{
    if(discard&&currentDocument().dirty()&&currentRecovery().originId.empty()){
      auto& recovery=currentRecovery();
      // Retain document/history/view and recovered-origin ownership on cancel.
      recovery.suppressed=true;recovery.discardedRevision=std::make_pair(currentDocument().identity(),currentDocument().revision());recovery.snapshot.reset();
      if(recovery.ticket)recovery.queue.complete(*recovery.ticket,false);recovery.ticket.reset();
      // RecoveryService queues discard after either predecessor outcome.
      if(recovery.worker.valid())try{recovery.worker.get();}catch(...){}
      try{
        if(!recovery.ownedId.empty())project::removeOwnedRecovery(recoveryDirectory(),recovery.ownedId);
        recovery.ownedId.clear();recovery.cleanup.reset();recovery.cleanupError.reset();recovery.cleanupOutcome.reset();
      }catch(const std::exception&){
        // Actual legacy discardRecovery reports failure without rejecting exit.
        configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));
        status_=preferenceMessage(*this,U"workspace.recovery.discardError");invalidate();
      }
    }
    workspaceCloseConfirmed_.push_back(currentDocument().identity());
    ask(Pending::Close);
  }catch(const std::exception& error){closingWorkspace_=false;showSaveError(error);}
}

void Editor::closeDocumentTab() {

    if(pending_==Pending::LayerOpacity)resolve(false);

    ensureProjects();if(!documentOpen_)return;

    // Complete only this session's recovery before removing its owned record.

    try{if(currentRecovery().worker.valid())currentRecovery().worker.get();if(currentRecovery().originId.empty()&&!currentRecovery().ownedId.empty())project::removeOwnedRecovery(recoveryDirectory(),currentRecovery().ownedId);}catch(const std::exception& e){closingWorkspace_=false;showSaveError(e);return;}

    currentRecovery().snapshot.reset();currentRecovery().ticket.reset();currentRecovery().cleanup.reset();currentRecovery().cleanupError.reset();currentRecovery().queue=recovery::Scheduler(recoveryPreferences_.minutes);currentRecovery().ownedId.clear();currentRecovery().originId.clear();currentRecovery().suppressed=false;currentRecovery().ownedIdentity=currentRecovery().identity=0;

    releaseProjectReferenceViews(currentDocument().identity(),referenceWindows_,referenceSessions_);
    projects_.erase(projects_.begin()+activeProject_);

    if(!projects_.empty()){
      // Reconcile against the remaining sessions before binding a fallback.
      // Closing the main pane may promote an embedded view or substitute a
      // visible tab; closing a secondary pane retains the main document.
      std::vector<std::string> remaining;for(const auto& session:projects_)remaining.push_back(std::to_string(session->value->identity()));
      const bool hadSplit=bool(documentPanes_.visible());
      const auto fallback=hadSplit&&workspace::panes::has(remaining,documentPanes_.main)?documentPanes_.main:remaining.back();
      documentPanes_.reconcile(remaining,fallback);
      auto target=projects_.size()-1;
      for(std::size_t i=0;i<projects_.size();++i)if(std::to_string(projects_[i]->value->identity())==documentPanes_.active){target=i;break;}
      restoreProject(target);
    }

    else{closedControlStates_.clear();for(auto child:children())closedControlStates_.push_back({child,child->isEnabled()});activeSession_=std::make_shared<ProjectSession>();bindProjectDocument(std::make_shared<Document>(Document::withBuiltinPalette()));currentPath().clear();documentOpen_=false;showHome(true);layoutDocumentTab();}

  }

bool Editor::processProjectTabs(ui::Message* msg){
 if(projectTabDragging_&&queuePanePointer(*this,msg,[this](ui::Message* event){processProjectTabs(event);}))return true;
 struct SyncDrag{Editor& e;bool dragging;~SyncDrag(){if(dragging)e.syncDocumentPaneDrag();}} syncDrag{*this,(msg->type()==ui::kMouseMoveMessage||msg->type()==ui::kMouseUpMessage||msg->type()==ui::kKeyDownMessage||msg->type()==ui::kFocusLeaveMessage)&&(projectTabDragging_||bool(getProperty("moonsprite.pane-header-drag"))||bool(getProperty("moonsprite.tab-dock-drag")))};

    if(pending_!=Pending::None)return false;

    if(projectTabDragging_){

      if(!hasCapture() || msg->type()==ui::kFocusLeaveMessage || (msg->type()==ui::kKeyDownMessage&&static_cast<ui::KeyMessage*>(msg)->scancode()==ui::kKeyEsc)){
        NativePointerFrame::cancel(*this);projectTabDragging_=false;removeProperty("moonsprite.tab-dock-drag");if(hasCapture())releaseMouse();invalidate();return true;
      }

      if(msg->type()==ui::kMouseUpMessage){
        const auto point=static_cast<ui::MouseMessage*>(msg)->position();projectTabDragging_=false;releaseMouse();
        const auto drag=std::dynamic_pointer_cast<PaneHeaderDrag>(getProperty("moonsprite.tab-dock-drag"));removeProperty("moonsprite.tab-dock-drag");
        if(drag&&drag->moved&&drag->placement){
          documentPanes_.split(*drag->placement,[this]{return std::to_string(++documentPaneSequence_);});
          const auto selected=documentPanes_.active;
          for(std::size_t i=0;i<projects_.size();++i)if(std::to_string(projectDocument(i).identity())==selected){activateProject(i);break;}
          layoutDocumentPanes();layoutDocumentTab();layoutCanvasScrollBars();invalidate();
        }
        return true;
      }

      if(msg->type()==ui::kMouseMoveMessage){const auto point=static_cast<ui::MouseMessage*>(msg)->position();
        auto drag=std::dynamic_pointer_cast<PaneHeaderDrag>(getProperty("moonsprite.tab-dock-drag"));
        if(!drag){drag=std::make_shared<PaneHeaderDrag>("moonsprite.tab-dock-drag");drag->document=std::to_string(currentDocument().identity());drag->start=drag->last=projectTabPress_;drag->initialFrame=projectTabRects_[activeProject_];setProperty(drag);}
        drag->moved=drag->moved||std::hypot(double(point.x-drag->start.x),double(point.y-drag->start.y))>=5*uiScale;
        if(!drag->moved)return true;drag->placement.reset();
        if(point.x>drag->last.x+.5*uiScale)drag->direction=1;else if(point.x<drag->last.x-.5*uiScale)drag->direction=-1;drag->last=point;
        const auto rc=uiLogical(bounds());const auto strip=uiPhysical(gfx::Rect(rc.x,rc.y+Layout::documentY,rc.w,Layout::projectTabHeight));
        if(!strip.contains(point)){
          auto regions=documentPaneRegions();if(regions.leaves.empty())regions=workspace::panes::regions(workspace::panes::create(documentPanes_.main),workspace::panes::rectangle(documentWorkspaceViewport().x,documentWorkspaceViewport().y,documentWorkspaceViewport().w,documentWorkspaceViewport().h),3*uiScale);
          if(!drag->captured){drag->captured.emplace();for(const auto& leaf:regions.leaves)drag->captured->push_back({leaf.node->document,leaf.bounds});}
          workspace::panes::DockOptions options;options.strict=true;options.current=drag->dockTarget;options.captured=drag->captured;
          const auto hit=workspace::panes::dockTargetAt(*drag->captured,{double(point.x),double(point.y)},options);
          drag->dockTarget=hit.target;
          if(hit.target&&hit.direction){
            auto target=hit.target->pane;
            if(target==drag->document)for(const auto& session:projects_){const auto id=std::to_string(session->value->identity());if(id!=drag->document&&!documentPanes_.hidden(id)){target=id;break;}}
            if(target!=drag->document)drag->placement=workspace::panes::Placement{drag->document,target,*hit.direction,hit.target->pane};
          }
          return true;
        }

        drag->captured.reset();drag->dockTarget.reset();
        // DocumentTabs.tsx: directional insertion among visible tabs, with
        // detached documents retained after the visible sequence.
        std::vector<std::shared_ptr<ProjectSession>> visible,hidden;
        std::size_t insertion=0;bool located=false;const double threshold=drag->direction>0?.3:.7;
        for(std::size_t i=0;i<projects_.size();++i){
          const auto& session=projects_[i];const auto id=std::to_string(session->value->identity());
          if(documentPanes_.hidden(id)){hidden.push_back(session);continue;}
          if(session==activeSession_)continue;
          const auto& tab=projectTabRects_[i];if(!located&&point.x<tab.x+tab.w*threshold){insertion=visible.size();located=true;}visible.push_back(session);
        }
        if(!located)insertion=visible.size();visible.insert(visible.begin()+insertion,activeSession_);visible.insert(visible.end(),hidden.begin(),hidden.end());
        if(visible!=projects_){projects_=std::move(visible);activeProject_=insertion;layoutDocumentTab();invalidate();}return true;}

    }

    if(msg->type()==ui::kKeyDownMessage){const auto key=static_cast<ui::KeyMessage*>(msg);if(key->ctrlPressed() && key->scancode()==ui::kKeyTab && projects_.size()>1){activateProject((activeProject_+projects_.size()+(key->shiftPressed()?-1:1))%projects_.size());return true;}}

    if(msg->type()!=ui::kMouseDownMessage && msg->type()!=ui::kMouseWheelMessage)return false;

    const auto mouse=static_cast<ui::MouseMessage*>(msg);const auto rc=uiLogical(bounds());if(!uiPhysical(gfx::Rect(rc.x,rc.y+Layout::documentY,std::max(1,rc.w-17),Layout::projectTabHeight)).contains(mouse->position()))return false;

    if(msg->type()==ui::kMouseWheelMessage){projectTabScroll_+=mouse->wheelDelta().y*30;layoutDocumentTab();invalidate();return true;}

    for(std::size_t i=0;i<projectTabRects_.size();++i)if(projectTabRects_[i].contains(mouse->position())){if(mouse->right()){showDocumentPaneMenu(std::to_string(projectDocument(i).identity()),mouse->position(),false);return true;}if(mouse->left() || mouse->middle()){activateProject(i);if(mouse->middle())ask(Pending::CloseDocument);else{projectTabDragging_=true;projectTabPress_=mouse->position();captureMouse();}return true;}}return false;

  }

std::filesystem::path Editor::projectFolderSource()const{return currentPath().empty()?currentDocument().sourceFilePath():currentPath();}

bool Editor::fullscreen()const{return display() && display()->nativeWindow() && display()->nativeWindow()->isFullscreen();}

void Editor::toggleFullscreen(){

    if(fullscreenTransition_ || !display() || !display()->nativeWindow())return;

    fullscreenTransition_=true;struct Reset {bool& flag;~Reset(){flag=false;}} reset{fullscreenTransition_};

    auto window=display()->nativeWindow();bool entering=!window->isFullscreen(),maximized=window->isMaximized();

    try{

      if(entering){if(maximized)window->maximize();try{setNativeFullscreen_(window,true);}catch(...){if(maximized && !window->isMaximized())window->maximize();throw;}restoreMaximizedAfterFullscreen_=maximized;}

      else{setNativeFullscreen_(window,false);if(restoreMaximizedAfterFullscreen_ && !window->isMaximized())window->maximize();restoreMaximizedAfterFullscreen_=false;}

      invalidate();

    }catch(const std::exception& error){status_=unicodeText(error.what());invalidate();}

  }

bool Editor::fullscreenShortcut(ui::Message* msg){

    if(msg->type()!=ui::kKeyDownMessage || pending_!=Pending::None)return false;

    auto key=static_cast<ui::KeyMessage*>(msg);

    if(key->scancode()!=ui::kKeyF11 || key->ctrlPressed() || key->cmdPressed() || key->altPressed() || key->shiftPressed() || dynamic_cast<ui::Entry*>(ui::Manager::getDefault()->getFocus()))return false;

    if(!key->repeat())toggleFullscreen();return true;

  }

void Editor::openProjectFolder(){

    const auto source=projectFolderSource();if(source.empty()){status_=U"工程尚未保存";return;}

    try{

      std::error_code error;if(!std::filesystem::is_regular_file(source,error))throw std::runtime_error("工程文件不存在，无法打开所在文件夹。");

      const auto directory=source.parent_path();if(directory.empty())throw std::runtime_error("无法确定工程文件所在文件夹。");

      projectFolderLauncher_(directory);status_=U"已打开工程所在文件夹";

    }catch(const std::exception& e){status_=unicodeText(e.what());}invalidate();

  }

void Editor::acceptOpen() {

    if(!openCandidate_) return;

    auto next=std::make_unique<Document>(std::move(*openCandidate_));const bool recovered=candidateRecovery_;const auto recoveryName=next->name();if(recovered){configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));auto displayName=preferenceMessage(*this,U"core.recovery.restoredName");const auto marker=displayName.find(U"{name}");if(marker!=std::u32string::npos)displayName.replace(marker,6,recoveryName);next->markRecovered(displayName);}const auto origin=candidateRecovery_?candidateRecoveryId_:std::string{};const auto path=candidateRecovery_?std::filesystem::path():candidatePath_;candidateRecovery_=false;candidateRecoveryId_.clear();openCandidate_.reset();addProject(std::move(*next),path);
    if(!origin.empty()){currentRecovery().originId=origin;currentRecovery().ownedId=origin;currentRecovery().ownedIdentity=currentDocument().identity();}

    recordHomeRecent(currentPath().empty()?currentDocument().sourceFilePath():currentPath());

    currentView().paletteScroll=0;paletteFocused_=false;ink_=currentDocument().palette().primary;

    status_=recovered?preferenceMessage(*this,U"workspace.recovery.restored"):U"工程已打开";if(recovered){const auto marker=status_.find(U"{name}");if(marker!=std::u32string::npos)status_.replace(marker,6,recoveryName);}fitCanvas();if(recentKeepHome_){recentKeepHome_=false;showHome(true);}refresh();if(importAfterOpen_){importAfterOpen_=false;openSheetImport(false);}

  }

bool Editor::sameProjectPath(const std::filesystem::path& a,const std::filesystem::path& b){return !a.empty() && !b.empty() && _wcsicmp(std::filesystem::absolute(a).lexically_normal().c_str(),std::filesystem::absolute(b).lexically_normal().c_str())==0;}

void Editor::openPath(const std::filesystem::path& path) {
    if(scriptSaving_)return;
    // Retire the former diagnostic/tab-menu opt-in: every file open now has
    // legacy's independent-session semantics.
    removeProperty("moonsprite.duplicate-document-open");

    try {
      const auto packageExtension=imageFileExtension(path);
      if(packageExtension==L".msext"){configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));installExtensionPackage(font_,skin_,toolIcons_,display(),bounds(),path,script::executableDirectory()/"extensions",[this](std::u32string name){updateScriptsMenu();status_=preferenceMessage(*this,U"preferences.extensions.installSuccess");if(const auto at=status_.find(U"{name}");at!=std::u32string::npos)status_.replace(at,6,name);},runtimePreferences_.index("general.language.Select"));requestFocus();refresh();return;}
      // Read the committed file even when another session owns the same path.
      // Atomic saves expose the prior or next complete file; a new target that
      // has not committed yet reports the normal read error, never activation.
      ensureProjects();

      const auto ext=imageFileExtension(path);

      const bool backup=isMoonSpriteBackupPath(path);
      const bool ase=ext==L".ase"||ext==L".aseprite";
      const bool raster=ext==L".gif"||ext==L".png"||ext==L".jpg"||ext==L".jpeg"||ext==L".bmp"||ext==L".webp";
      auto restoreReport=std::make_shared<project::TimelapseRestoreReport>();
      auto detectedGif=std::make_shared<bool>(false);
      DocumentLoadingDialog loading(font_,skin_,[path,ext,backup,ase,raster,restoreReport,detectedGif]() -> Document {
        if(!raster&&hasGifFileSignature(path)){*detectedGif=true;auto candidate=openGifAnimation(path,backup?path.stem().u32string():path.filename().u32string());if(backup)candidate.setSourceFilePath({});return candidate;}
        if(ext==L".psd")return openPsd(path);
        if(ase){auto candidate=openAseprite(path);candidate.setSourceFilePath(path);return candidate;}
        if(raster){auto candidate=ext==L".gif"?openGifAnimation(path):openRasterImage(path);candidate.setSourceFilePath(path);return candidate;}
        project::Limits limits;
        limits.expandedBytes=raster_memory::byteLimit();

        std::ifstream file(path,std::ios::binary|std::ios::ate);

        if(!file) throw std::runtime_error("Cannot read project file");

        const auto size=file.tellg();

        if(size<0 || std::uint64_t(size)>limits.archiveBytes) throw project::Error(project::ErrorKind::Limit,"Project exceeds read budget");

        auto bytes=std::make_shared<project::Bytes>(std::size_t(size));file.seekg(0);

        if(!file.read(reinterpret_cast<char*>(bytes->data()),std::streamsize(bytes->size()))) throw std::runtime_error("Incomplete project read");

        auto imported=project::prepareEditableImport(project::readProjectManifest(bytes,limits,restoreReport.get()));

        imported.name=backup?path.stem().u32string():path.filename().u32string();
        auto candidate=project::createIndependentDocument(std::move(imported));

        if(!backup)candidate.setSourceFilePath(path);return candidate;
      },U"打开文件",&toolIcons_);
      configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));loading.setLanguage(preferencesLanguage(*this));loading.setDisplay(display(),false);const auto size=loading.minimumDialogSize(bounds().w);
      loading.setBounds({bounds().center().x-size.w/2,bounds().center().y-size.h/2,size.w,size.h});
      auto loaded=loading.run([this]{return pending_==Pending::None&&!currentDocument().strokeActive()&&!ui::Manager::getDefault()->getCapture();});
      openCandidate_=std::move(loaded);candidatePath_=backup||ase||raster||ext==L".psd"||(*detectedGif&&ext!=L".moonsprite"&&ext!=L".bak")?std::filesystem::path{}:path;
      candidateRecovery_=false;ask(Pending::Open);
      if(backup&&pending_==Pending::None)recordHomeRecent(path);
      if(ase&&!*detectedGif)status_=U"已打开 ASE；沿用原格式保存时将保存回源文件。";
      if(restoreReport->droppedTimelapseFrames){status_=timelapseRestoreWarning(*restoreReport);refresh();}

    } catch(const std::exception& e) {

      recentErrors_[path.u8string()]=e.what();recentKeepHome_=false;configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));errorTitle_=preferenceMessage(*this,U"workspace.open.error");openCandidate_.reset();openError_=unicodeText(e.what());

      pending_=Pending::OpenError;menuBar_->setEnabled(false);

      for(auto b:commands_) b->setEnabled(false);for(auto b:swatches_) b->setEnabled(false);for(auto b:panelTabs_) b->setEnabled(false);

      refresh();

      dialogClose_->setVisible(true);discard_->setVisible(false);keep_->caption=preferenceMessage(*this,U"common.ok");keep_->setVisible(true);keep_->requestFocus();invalidate();

    }

  }

void Editor::showSaveError(const std::exception& error) {

    // Legacy close coordinator releases its re-entry guard on every failure.
    // Synchronous chooser/validation errors must allow another exit attempt.
    closingWorkspace_=false;closeAfterBackgroundSaves_=false;closeAfterSave_=false;queuedSaveClose_=false;
    if(queuedSaveResume_==Pending::Close)queuedSaveResume_=Pending::None;
    deferredSaveCloses_.erase(std::remove_if(deferredSaveCloses_.begin(),deferredSaveCloses_.end(),[](const auto& intent){return intent.action==Pending::Close;}),deferredSaveCloses_.end());
    for(auto& job:backgroundSaves_){job.close=false;if(job.resume==Pending::Close)job.resume=Pending::None;}

    configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));errorTitle_=preferenceMessage(*this,U"workspace.save.error");openError_=unicodeText(error.what());pending_=Pending::OpenError;

    saveBeforeClose_->setVisible(false);discard_->setVisible(false);keep_->caption=preferenceMessage(*this,U"common.ok");keep_->setVisible(true);dialogClose_->setVisible(true);

    menuBar_->setEnabled(false);for(auto b:commands_)b->setEnabled(false);for(auto b:swatches_)b->setEnabled(false);for(auto b:panelTabs_)b->setEnabled(false);

    refresh();keep_->requestFocus();

  }

std::optional<std::size_t> Editor::saveProjectIndex(std::uint64_t identity)const{
 for(std::size_t i=0;i<projects_.size();++i)if(projectDocument(i).identity()==identity)return i;
 return {};
}

bool Editor::backgroundSaveBusy(std::uint64_t identity)const{
 return std::any_of(backgroundSaves_.begin(),backgroundSaves_.end(),[&](const auto& job){return job.save.version.identity==identity;});
}

void Editor::dismissSaveProgress(){
 if(scriptSaving_)return;
 if(pending_!=Pending::Saving)return;
 saveDismissRequested_=true;dismissNativeSaveFeedback(*this);
 // Snapshot capture reads live storage in bounded ticks. Release editing only
 // after ownership has moved to the encoder; never race capture with a stroke.
 if(!saveJob_.worker.valid())return;
 backgroundSaves_.reserve(backgroundSaves_.size()+1);
 BackgroundSave job;job.save=std::move(saveJob_);job.resume=saveResume_;job.close=closeAfterSave_;backgroundSaves_.push_back(std::move(job));
 closeAfterSave_=false;saveResume_=Pending::None;pending_=Pending::None;restoreSaveControls();
 // A save started from the unsaved-changes prompt captured disabled controls.
 menuBar_->setEnabled(true);paletteActions_->setEnabled(true);for(auto b:commands_)b->setEnabled(true);for(auto b:swatches_)b->setEnabled(true);for(auto b:panelTabs_)b->setEnabled(true);
 discard_->setEnabled(true);keep_->setEnabled(true);dialogClose_->setEnabled(true);dialogClose_->setVisible(false);saveBeforeClose_->setVisible(false);discard_->setVisible(false);keep_->setVisible(false);requestFocus();refresh();
}

bool Editor::completeSaveJob(const SaveJob& job,project::EncodedProject result,bool background){
 const auto owner=resolveSession(job.version.identity);
 if(!owner)throw std::runtime_error("Saving project no longer exists");
 configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));
 auto savedStatus=background?job.path.filename().u32string()+U"：":std::u32string{};
 savedStatus.reserve(savedStatus.size()+32);
 const bool exact=workspace::acceptSaveResult(owner->value,owner->path,job,std::move(result),acceptAsepriteSaved);
 savedStatus+=preferenceMessage(*this,exact?U"workspace.save.done":U"workspace.save.newerChanges");status_.swap(savedStatus);
 if(exact){
  queuedSaves_.erase(std::remove_if(queuedSaves_.begin(),queuedSaves_.end(),[&](const auto& q){return q.identity==job.version.identity&&!q.saveAs&&!q.optionsJson;}),queuedSaves_.end());
  const auto cleanup=owner->recovery.scheduleSavedCleanup(recoveryDirectory(),job.version.identity);
  if(cleanup.cleanupFailure)status_+=U"；恢复清理失败："+unicodeText(cleanup.error);
 }
 // The file and its save point are already accepted. Ancillary persistence
 // must not skip recovery cleanup or masquerade as an encoding/write failure.
 try{recordHomeRecent(job.path);usageStatistics_.recordEvent("save");}catch(const std::exception& error){status_+=U"；保存后记录失败："+unicodeText(error.what());}
 if(!smoke_)try{auto bytes=job.path.parent_path().u8string();if(!bytes.empty())writeExportBytesAtomic(palettePreferencePath().parent_path()/"last-save-directory.txt",{bytes.begin(),bytes.end()});}catch(const std::exception& e){status_+=U"；保存位置偏好记录失败："+unicodeText(e.what());}
 if(!smoke_||!recentSavePathsPathOverride_.empty())recent_export_paths::record(recentSavePathsPath(),job.path.u8string());
 publishNativeOperation(*this,"document.saved",job.version.identity,{{"fullySaved",exact}});
 return exact;
}

void Editor::backgroundSaveTick(){
 // Modal previews and gestures may own live state. Publish at a safe UI boundary.
 if(pending_!=Pending::None||currentDocument().active()||currentDocument().strokeActive()||ui::Manager::getDefault()->getCapture())return;
 for(std::size_t i=0;i<backgroundSaves_.size();){
  if(!backgroundSaves_[i].save.ready()){++i;continue;}
  auto job=std::move(backgroundSaves_[i]);backgroundSaves_.erase(backgroundSaves_.begin()+i);
  try{
   completeSaveJob(job.save,job.save.worker.get(),true);
   if(job.resume!=Pending::None)deferredSaveCloses_.push_back({job.save.version.identity,job.resume,true});
   if(job.close)closeAfterBackgroundSaves_=true;
   refresh();
  }catch(const std::exception& error){
   closeAfterBackgroundSaves_=false;closingWorkspace_=false;deferredSaveCloses_.erase(std::remove_if(deferredSaveCloses_.begin(),deferredSaveCloses_.end(),[&](const auto& c){return c.identity==job.save.version.identity;}),deferredSaveCloses_.end());
   const auto context=job.save.path.u8string()+": "+error.what();showSaveError(std::runtime_error(context));return;
  }
 }
 for(auto it=deferredSaveCloses_.begin();it!=deferredSaveCloses_.end();){
  const auto owner=saveProjectIndex(it->identity);if(!owner){it=deferredSaveCloses_.erase(it);continue;}
  if(backgroundSaveBusy(it->identity)||std::any_of(queuedSaves_.begin(),queuedSaves_.end(),[&](const auto& q){return q.identity==it->identity;})){++it;continue;}
  auto& recovery=projectRecovery(*owner);
  if(recovery.cleanup&&recovery.worker.valid()){
   if(recovery.worker.wait_for(std::chrono::milliseconds(0))!=std::future_status::ready){++it;continue;}
   auto preferences=recoveryPreferences_;preferences.enabled=false;
   recovery.tick(projectDocument(*owner),preferences,recoveryDirectory(),false);
   if(recovery.cleanup){++it;continue;} // Recording polling may defer acknowledgement.
  }
  if(recovery.cleanupError&&recovery.cleanupError->first==it->identity){
   const auto identity=it->identity;const auto error=recovery.cleanupError->second;
   deferredSaveCloses_.erase(std::remove_if(deferredSaveCloses_.begin(),deferredSaveCloses_.end(),[&](const auto& c){return c.identity==identity;}),deferredSaveCloses_.end());
   closeAfterBackgroundSaves_=false;closingWorkspace_=false;
   showSaveError(std::runtime_error(error));errorTitle_=U"工程已保存；恢复清理失败";return;
  }
  if(recovery.worker.valid()&&recovery.worker.wait_for(std::chrono::milliseconds(0))!=std::future_status::ready){++it;continue;}
  const auto intent=*it;deferredSaveCloses_.erase(it);
  if(*owner!=activeProject_&&!projectDocument(*owner).dirty()&&intent.action==Pending::CloseDocument){
   try{if(recovery.worker.valid())recovery.worker.get();if(recovery.originId.empty()&&!recovery.ownedId.empty())project::removeOwnedRecovery(recoveryDirectory(),recovery.ownedId);}catch(const std::exception& e){showSaveError(e);return;}
   releaseProjectReferenceViews(intent.identity,referenceWindows_,referenceSessions_);
   projects_.erase(projects_.begin()+*owner);if(*owner<activeProject_)--activeProject_;refresh();return;
  }
  activateProject(*owner);
  if(intent.saveChanges&&currentDocument().dirty()){pending_=intent.action;saveBeforeClose_->Click();}
  else ask(intent.action);
  return;
 }
 if(closeAfterBackgroundSaves_&&backgroundSaves_.empty()&&queuedSaves_.empty()&&deferredSaveCloses_.empty()){
  for(std::size_t i=0;i<projects_.size();++i){
   auto& recovery=projectRecovery(i);
   if(recovery.cleanup&&recovery.worker.valid()){
    if(recovery.worker.wait_for(std::chrono::milliseconds(0))!=std::future_status::ready)return;
    auto preferences=recoveryPreferences_;preferences.enabled=false;
    recovery.tick(projectDocument(i),preferences,recoveryDirectory(),false);
    if(recovery.cleanup)return; // Do not approve before acknowledgement is consumed.
   }
   if(recovery.cleanupError&&recovery.cleanupError->first==projectDocument(i).identity()){
    const auto error=recovery.cleanupError->second;closeAfterBackgroundSaves_=false;closingWorkspace_=false;
    showSaveError(std::runtime_error(error));errorTitle_=U"工程已保存；恢复清理失败";return;
   }
   if(recovery.worker.valid()&&recovery.worker.wait_for(std::chrono::milliseconds(0))!=std::future_status::ready)return;
  }
  closeAfterBackgroundSaves_=false;if(closingWorkspace_)ask(Pending::Close);else requestClose();
 }
}

void Editor::saveTick(){
 if(gradientIoDialogOpen_)return;
 backgroundSaveTick();
 if(pending_!=Pending::Saving){
  if(pending_!=Pending::None)return;
  if(currentDocument().active()||currentDocument().strokeActive()||ui::Manager::getDefault()->getCapture())return;
  // One bounded pass: a deferred owner must not spin by re-enqueuing itself.
  const auto count=queuedSaves_.size();
  for(std::size_t n=0;n<count&&!queuedSaves_.empty();++n){auto next=queuedSaves_.front();queuedSaves_.erase(queuedSaves_.begin());const auto owner=saveProjectIndex(next.identity);if(!owner)continue;if(backgroundSaveBusy(next.identity)||projectDocument(*owner).active()||projectDocument(*owner).strokeActive()){queuedSaves_.push_back(next);continue;}if(*owner!=activeProject_){if(auto recording=projectDocument(*owner).recordingSession()){try{recording->beginFlush(projectDocument(*owner));if(!recording->flushReady(projectDocument(*owner))){queuedSaves_.push_back(next);continue;}}catch(const std::exception& error){queuedSaves_.insert(queuedSaves_.begin(),next);closeAfterBackgroundSaves_=false;showSaveError(error);return;}}}saveProject(next.saveAs,next.identity,next.optionsJson);if(pending_!=Pending::None)return;}
  if(!queuedSaves_.empty()||!backgroundSaves_.empty())return;
  if(queuedSaveResume_!=Pending::None||queuedSaveClose_){auto resume=queuedSaveResume_;bool close=queuedSaveClose_;queuedSaveResume_=Pending::None;queuedSaveClose_=false;pending_=resume;if(pending_!=Pending::None)resolve(true);if(close)requestClose();}
  return;
 }
 try{
  const auto owner=saveProjectIndex(saveJob_.version.identity);if(!owner)throw std::runtime_error("Saving project no longer exists");
  auto& value=projectDocument(*owner);
  if(saveJob_.snapshot){
   if(!saveJob_.snapshot->advance(value,std::chrono::steady_clock::now()+std::chrono::milliseconds(2)))return;
   auto snapshot=std::move(*saveJob_.snapshot);saveJob_.snapshot.reset();
   const workspace::CapturedSaveRequest request{saveJob_.path,saveJob_.image?saveImageFormat(saveJob_.path):SaveImageFormat::Native,saveJob_.portableTimelapse,saveJob_.scale,projectBackupPolicy(),saveJob_.pngRgba};
   const auto recordingReader=value.recordingSession()?value.recordingSession()->reader():timelapse::Reader{};
   saveJob_.worker=std::async(std::launch::async,[snapshot=std::move(snapshot),request,recordingReader]()mutable{return workspace::runCapturedSave(std::move(snapshot),request,recordingReader);});if(saveDismissRequested_)dismissSaveProgress();return;
  }
  if(!saveJob_.worker.valid()||saveJob_.worker.wait_for(std::chrono::milliseconds(0))!=std::future_status::ready)return;
  // Accept completed files immediately; the feedback overlay owns its100ms lifetime.
  const bool exact=completeSaveJob(saveJob_,saveJob_.worker.get(),false);finishNativeSaveFeedback(*this,true);
  const auto resume=saveResume_;const bool close=closeAfterSave_;saveResume_=Pending::None;closeAfterSave_=false;
  pending_=Pending::None;restoreSaveControls();discard_->setEnabled(true);keep_->setEnabled(true);dialogClose_->setEnabled(true);dialogClose_->setVisible(false);
  if(resume!=Pending::None){menuBar_->setEnabled(true);paletteActions_->setEnabled(true);for(auto b:commands_)b->setEnabled(true);for(auto b:swatches_)b->setEnabled(true);for(auto b:panelTabs_)b->setEnabled(true);deferredSaveCloses_.push_back({value.identity(),resume,true});}
  if(!exact&&(resume!=Pending::None||close))queuedSaves_.push_back({value.identity(),false});
  if(close)closeAfterBackgroundSaves_=true;
  refresh();
 }catch(const std::exception& e){finishNativeSaveFeedback(*this,false);saveJob_.snapshot.reset();closeAfterSave_=false;closeAfterBackgroundSaves_=false;closingWorkspace_=false;deferredSaveCloses_.erase(std::remove_if(deferredSaveCloses_.begin(),deferredSaveCloses_.end(),[&](const auto& c){return c.identity==saveJob_.version.identity;}),deferredSaveCloses_.end());restoreSaveControls();discard_->setEnabled(true);keep_->setEnabled(true);dialogClose_->setEnabled(true);showSaveError(e);}
}

bool Editor::savePath(const std::filesystem::path& path,bool background,bool sourceOnly,std::uint64_t identity) {
 const bool saveAsFeedback=bool(getProperty("moonsprite.save-as-request"));removeProperty("moonsprite.save-as-request");
 ensureProjects();const auto owner=saveProjectIndex(identity?identity:currentDocument().identity());if(!owner)return false;
 auto& value=projectDocument(*owner);
 auto& saveOwnerPath=projectPath(*owner);
 auto& saveOwnerRecovery=projectRecovery(*owner);
 if(value.gradientActive()&&(*owner!=activeProject_||!resolveGradientForIo()))return false;
 const bool ase=saveImageFormat(path)!=SaveImageFormat::Native;

    // Legacy duplicate views retain their original saved/source path and may
    // save back to it. Keep Save As ownership checks for unrelated targets.
    const bool ownTarget=sameProjectPath(path,saveOwnerPath)||sameProjectPath(path,value.sourceFilePath());
    for(std::size_t i=0;i<projects_.size();++i)if(!ownTarget && i!=*owner && (sameProjectPath(path,projectPath(i))||sameProjectPath(path,projectDocument(i).sourceFilePath()))){showSaveError(std::runtime_error("该路径已由另一个打开的工程使用，请选择其它名称"));return false;}

    for(const auto& job:backgroundSaves_)if(job.save.version.identity!=value.identity()&&sameProjectPath(path,job.save.path)){showSaveError(std::runtime_error("该路径正在由另一个工程保存，请选择其它名称"));return false;}

    if(!smoke_ || background || ase || portableTimelapseSave_ || asyncSaveForSmoke_){

      if(pending_==Pending::Saving)return false;

      try{

        value.commitFloatingPaste();if(*owner==activeProject_){if(!flushTimelapse())return false;}else if(auto session=value.recordingSession())session->flush(value);saveJob_.begin(value,path,ase,sourceOnly,portableTimelapseSave_,requestedSaveScale_);saveJob_.pngRgba=requestedSavePngRgba_;portableTimelapseSave_=false;saveResume_=pending_;
        configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));if(saveAsFeedback)setProperty(std::make_shared<ui::Property>("moonsprite.save-as-feedback"));else removeProperty("moonsprite.save-as-feedback");saveDismissRequested_=*owner!=activeProject_;savingControlStates_.clear();for(auto child:children())savingControlStates_.push_back({child,child->isEnabled()});pending_=Pending::Saving;beginNativeSaveFeedback(*this,modalBounds(uiLogical(clientBounds())),[this]{refresh();});if(saveDismissRequested_)dismissNativeSaveFeedback(*this);refresh();

        for(auto child:children())child->setEnabled(false);

        for(auto child:{discard_,keep_,saveBeforeClose_})child->setVisible(false);dialogClose_->setEnabled(true);dialogClose_->setVisible(true);

        invalidate();saveTick();

      }catch(const std::exception& e){finishNativeSaveFeedback(*this,false);saveJob_.snapshot.reset();restoreSaveControls();showSaveError(e);}

      return false; // Completion owns the pending close/new/open continuation.

    }

    try {value.commitFloatingPaste();if(!flushTimelapse())return false;project::saveDocumentAtomic(value,path);saveOwnerPath=path;configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));status_=preferenceMessage(*this,U"workspace.save.done");recordHomeRecent(path);

      if(saveOwnerRecovery.ownedIdentity==value.identity() && !saveOwnerRecovery.ownedId.empty()) {

        try {if(saveOwnerRecovery.worker.valid()){saveOwnerRecovery.worker.get();if(saveOwnerRecovery.ticket)saveOwnerRecovery.queue.complete(*saveOwnerRecovery.ticket,true);saveOwnerRecovery.ticket.reset();}

          project::removeOwnedRecovery(recoveryDirectory(),saveOwnerRecovery.ownedId);if(saveOwnerRecovery.originId==saveOwnerRecovery.ownedId)saveOwnerRecovery.originId.clear();saveOwnerRecovery.ownedId.clear();

        } catch(const std::exception&e){status_=U"工程已保存；恢复清理失败："+unicodeText(e.what());}

      }

      refresh();return true;}

    catch(const std::exception& e) {showSaveError(e);return false;}

  }

void Editor::showSaveAs(){
 if(!documentOpen_||homeOpen_||pending_!=Pending::None||gradientIoDialogOpen_||backgroundSaveBusy(currentDocument().identity()))return;
 ensureProjects();const auto owner=activeSession_;const auto document=owner->value;const auto identity=document->identity();const auto originalPath=currentPath();
 auto initialName=document->name();const auto suffixText=imageFileExtension(std::filesystem::path(initialName));const std::u32string ext(suffixText.begin(),suffixText.end());
 for(const auto suffix:{U".moonsprite",U".aseprite",U".ase",U".png",U".jpg",U".jpeg",U".webp",U".ico",U".psd"})if(ext==suffix){initialName.resize(initialName.size()-ext.size());break;}if(initialName.empty())initialName=U"MoonSprite-project";
 const auto target=documentSaveTarget(originalPath,document->sourceFilePath());auto format=SaveImageFormat::Native;if(runtimePreferences_.flag("files.saveOriginalFormat"))format=target?target->format:preferredSaveImageFormat(runtimePreferences_.index("files.saveFormat.Select"));
 const char* formats[]={"moonsprite","png-auto","jpeg","webp","svg","ico","bmp","gif","psd","ase","aseprite"};
 auto directory=std::filesystem::u8path(runtimePreferences_.get("files.saveDirectory.Text"));if(runtimePreferences_.index("files.saveLocationMode.Select")!=1){std::ifstream in(palettePreferencePath().parent_path()/"last-save-directory.txt",std::ios::binary);std::string path((std::istreambuf_iterator<char>(in)),{});if(!path.empty())directory=std::filesystem::u8path(path);}
 if(directory.empty())directory=galleryDirectory();
 auto validOwner=[&]{return currentDocument().identity()==identity&&std::find(projects_.begin(),projects_.end(),owner)!=projects_.end()&&owner->value==document&&owner->path==originalPath;};
 configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));
 SaveAsDialog popup(font_,skin_,toolIcons_,utf8Text(initialName),formats[int(format)],directory,galleryDirectory(),(originalPath.empty()?document->sourceFilePath():originalPath).parent_path(),runtimePreferences_.exportScales,[this]{return recent_export_paths::load(recentSavePathsPath());},
 [this,&validOwner](const std::filesystem::path& candidate,const std::string& selected)->std::optional<std::filesystem::path>{
  if(!validOwner())throw std::runtime_error("另存为所属工程已改变，请重新打开。");
  const auto f=selected=="moonsprite"?SaveImageFormat::Native:(selected=="png-auto"||selected=="png-rgba")?SaveImageFormat::Png:saveImageFormat(std::filesystem::u8path("file."+selected));
  const auto initial=candidate.parent_path()/std::filesystem::path(framePngExportStem(candidate.filename().u32string(),U"MoonSprite-export")+std::filesystem::path(saveImageExtension(f)).u32string());
  wchar_t filename[32768]{};wcsncpy_s(filename,initial.c_str(),_TRUNCATE);OPENFILENAMEW chooser{};chooser.lStructSize=sizeof(chooser);chooser.hwndOwner=GetActiveWindow();chooser.lpstrFile=filename;chooser.nMaxFile=32768;chooser.lpstrFilter=L"保存文件\0*.*\0\0";chooser.lpstrDefExt=saveImageExtension(f)+1;chooser.Flags=OFN_EXPLORER|OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|OFN_OVERWRITEPROMPT;
  if(!chooseSaveFile_(&chooser)){if(CommDlgExtendedError())throw std::runtime_error("Cannot open save dialog");return {};}
  if(!validOwner())throw std::runtime_error("另存为所属工程已改变，请重新打开。");std::filesystem::path path=filename;const auto ext=imageFileExtension(path);const auto expected=saveImageExtension(f);if(ext!=expected&&!(f==SaveImageFormat::Jpeg&&ext==L".jpeg"))path+=expected;return path;
 },[this,&validOwner,identity](const SaveAsFormOptions& options){
  if(!validOwner())throw std::runtime_error("另存为所属工程已改变，请重新打开。");
  const bool previousGradient=gradientIoDialogOpen_;gradientIoDialogOpen_=false;struct RestoreGradientFlag{bool& flag;bool previous;~RestoreGradientFlag(){flag=previous;}} restoreGradientFlag{gradientIoDialogOpen_,previousGradient};
  using namespace winrt::Windows::Data::Json;JsonObject request;request.Insert(L"name",JsonValue::CreateStringValue(winrt::to_hstring(options.name)));request.Insert(L"format",JsonValue::CreateStringValue(winrt::to_hstring(options.format)));request.Insert(L"scalePercent",JsonValue::CreateNumberValue(options.scalePercent));request.Insert(L"directory",JsonValue::CreateStringValue(winrt::to_hstring(options.directory.u8string())));request.Insert(L"includeTimelapse",JsonValue::CreateBooleanValue(options.includeTimelapse));
  const auto previous=scriptSaving_;struct RestoreSaving{bool& value;bool previous;~RestoreSaving(){value=previous;}} restore{scriptSaving_,previous};scriptSaving_=true;
  const bool immediate=saveProject(true,identity,winrt::to_string(request.Stringify()));const bool started=pending_==Pending::Saving&&saveJob_.version.identity==identity;if(!started&&pending_!=Pending::OpenError)return immediate;
  ui::MessageLoop loop(manager());while(pending_==Pending::Saving){saveTick();loop.pumpMessages();}
  if(pending_==Pending::OpenError){auto error=utf8Text(openError_);resolve(false);throw std::runtime_error(error);}
  return started&&pending_==Pending::None;
 },preferencesLanguage(*this));
 // Opening the form does not settle floating pixels or a pending gradient.
 const bool previousGradientDialog=gradientIoDialogOpen_;gradientIoDialogOpen_=true;struct RestoreGradientDialog{bool& flag;bool previous;~RestoreGradientDialog(){flag=previous;}}restoreGradientDialog{gradientIoDialogOpen_,previousGradientDialog};
 popup.setDisplay(display(),false);const auto size=popup.minimumDialogSize(0);const auto center=bounds().center();const int width=size.w;ui::fit_bounds(display(),&popup,{center.x-width/2,center.y-size.h/2,width,size.h});popup.openWindowInForeground();requestFocus();refresh();if(scriptSaveClose_){scriptSaveClose_=false;auto close=new ui::CallbackMessage([this]{requestClose();});close->setRecipient(manager());manager()->enqueueMessage(close);}
}

bool Editor::saveProject(bool saveAs,std::uint64_t identity,std::optional<std::string> optionsJson) {
 if(!documentOpen_)return false;ensureProjects();const auto owner=saveProjectIndex(identity?identity:currentDocument().identity());if(!owner)return false;
 // Nested native dialogs can dispatch tab close/replacement. Keep both owners
 // alive, then re-resolve membership before using their results.
 const auto saveSession=projects_.at(*owner);const auto saveDocument=saveSession->value;
 auto& value=*saveDocument;
 auto& saveOwnerPath=saveSession->path;
 if(*owner==activeProject_&&!resolveGradientForIo())return false;
 if(pending_==Pending::Saving||backgroundSaveBusy(value.identity())){queuedSaves_.push_back({value.identity(),saveAs,optionsJson});return false;}
 if(value.active()||value.strokeActive()){if(*owner!=activeProject_){queuedSaves_.push_back({value.identity(),saveAs,optionsJson});return false;}}
 if(*owner==activeProject_){for(auto& picker:pickerColumns_)if(picker.picker)picker.picker->finishInteraction();cancelStroke();}
 value.commitFloatingPaste();if(*owner==activeProject_){if(!flushTimelapse())return false;}else if(auto session=value.recordingSession())session->flush(value);portableTimelapseSave_=false;
 using namespace winrt::Windows::Data::Json;
 JsonObject scriptOptions;if(optionsJson)scriptOptions=JsonObject::Parse(winrt::to_hstring(*optionsJson));
 const auto priorRgba=requestedSavePngRgba_;struct RestoreRgba{bool& target;bool prior;~RestoreRgba(){target=prior;}}restoreRgba{requestedSavePngRgba_,priorRgba};requestedSavePngRgba_=optionsJson&&scriptOptions.HasKey(L"format")&&scriptOptions.GetNamedValue(L"format").ValueType()==JsonValueType::String&&scriptOptions.GetNamedString(L"format")==L"png-rgba";
 const auto oldScale=requestedSaveScale_;struct RestoreScale{int& value;int old;~RestoreScale(){value=old;}} restoreScale{requestedSaveScale_,oldScale};requestedSaveScale_=100;
 if(scriptOptions.HasKey(L"scalePercent")){const auto value=scriptOptions.GetNamedValue(L"scalePercent");if(value.ValueType()==JsonValueType::Number&&std::isfinite(value.GetNumber()))requestedSaveScale_=int(std::clamp(std::floor(value.GetNumber()+.5),1.,6400.));}
 const auto targetPolicy=documentSaveTarget(saveOwnerPath,value.sourceFilePath());
 auto target=targetPolicy?targetPolicy->path:std::filesystem::path{};
 auto format=targetPolicy?targetPolicy->format:SaveImageFormat::Native;const bool sourceImage=format!=SaveImageFormat::Native;
 const bool original=runtimePreferences_.flag("files.saveOriginalFormat");
 if(!optionsJson&&!saveAs&&!value.dirty()&&!target.empty()&&(sourceImage?original:!saveOwnerPath.empty())){configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));status_=preferenceMessage(*this,U"workspace.save.done");refresh();return true;}
 const auto requestContext=workspace::SaveDecisionContext::capture(value,saveOwnerPath,format);
 auto validateOwner=[&]{
  const auto present=std::find(projects_.begin(),projects_.end(),saveSession);
  if(present==projects_.end()||saveSession->value!=saveDocument||!requestContext.matchesOwnerTarget(value,saveOwnerPath))
   throw std::runtime_error("保存所属工程或目标在确认期间发生变化，请重试。");
 };
 auto persist=[&](const std::filesystem::path& destination,bool sourceOnly){validateOwner();if(saveAs)setProperty(std::make_shared<ui::Property>("moonsprite.save-as-request"));else removeProperty("moonsprite.save-as-request");return savePath(destination,false,sourceOnly,requestContext.identity);};
 auto decide=[&](bool preferred,const std::vector<std::string>& issues){
  if(format==SaveImageFormat::Psd||format==SaveImageFormat::Ase||format==SaveImageFormat::Aseprite){const int choice=confirmAsepriteSave(preferred,issues,format==SaveImageFormat::Psd);if(choice)validateOwner();return choice;}
  configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));SaveFormatDecisionDialog popup(font_,skin_,toolIcons_,preferred,issues,saveImageLabel(format),preferencesLanguage(*this));popup.setDisplay(display(),false);auto size=popup.initialSize();auto center=bounds().center();popup.setBounds({center.x-size.w/2,center.y-size.h/2,size.w,size.h});ui::Timer check(40,&popup);
  if(smoke_&&asepriteSaveDecisionForSmoke_){check.Tick.connect([&]{check.stop();popup.smokeChoose(asepriteSaveDecisionForSmoke_(preferred,issues));});check.start();}
  popup.openWindowInForeground();requestFocus();refresh();const int choice=popup.result();if(choice)validateOwner();return choice;
 };
 bool forceProject=!optionsJson&&!original&&(sourceImage||target.empty());
 std::optional<workspace::SaveDecisionContext> approval;
 auto confirm=[&]()->int{
  validateOwner();const auto context=workspace::SaveDecisionContext::capture(value,saveOwnerPath,format,imageSaveIssues(value,format));approval=context;
  if(context.approvedIssues.empty())return 2;
  const int choice=decide(false,context.approvedIssues);if(!choice)return 0;
  if(!context.covers(format,imageSaveIssues(value,format)))throw std::runtime_error("工程在格式确认期间发生变化，请重新保存。");return choice;
 };
 try{
  if(forceProject&&targetPolicy&&!saveAs){if(decide(true,{})!=1)return false;}
  if(!optionsJson&&!saveAs&&sourceImage&&!forceProject){int choice=confirm();if(!choice)return false;if(choice==2){if(const auto current=documentSaveTarget(saveOwnerPath,value.sourceFilePath());!current||current->path!=target||current->format!=format)throw std::runtime_error("保存目标在确认期间发生变化，请重试。");return persist(target,saveOwnerPath.empty());}forceProject=true;}
  if(!optionsJson&&!saveAs&&!forceProject&&targetPolicy&&!saveOwnerPath.empty())return persist(target,false);
  if(forceProject)format=SaveImageFormat::Native;
  else if(target.empty())format=preferredSaveImageFormat(runtimePreferences_.index("files.saveFormat.Select"));
  if(optionsJson&&!forceProject&&scriptOptions.HasKey(L"format")&&scriptOptions.GetNamedValue(L"format").ValueType()==JsonValueType::String){auto name=winrt::to_string(scriptOptions.GetNamedString(L"format"));if(name=="moonsprite")format=SaveImageFormat::Native;else if(name=="png-auto"||name=="png-rgba")format=SaveImageFormat::Png;else{auto selected=saveImageFormat(std::filesystem::u8path("file."+name));if(selected!=SaveImageFormat::Native)format=selected;}}
  std::filesystem::path initial=target.empty()?std::filesystem::path(value.name()):target;
  if(optionsJson&&scriptOptions.HasKey(L"name")&&scriptOptions.GetNamedValue(L"name").ValueType()==JsonValueType::String)initial=std::filesystem::path(framePngExportStem(unicodeText(winrt::to_string(scriptOptions.GetNamedString(L"name"))),U"MoonSprite-project"));
  if(initial.filename().empty())initial=L"未命名";
  initial=normalizedImageSavePath(initial,format);
  if(format!=SaveImageFormat::Native){int choice=confirm();if(!choice)return false;if(choice==1){format=SaveImageFormat::Native;initial=normalizedImageSavePath(initial,format);}}
  const bool portable=optionsJson&&scriptOptions.HasKey(L"includeTimelapse")&&scriptOptions.GetNamedValue(L"includeTimelapse").ValueType()==JsonValueType::Boolean&&scriptOptions.GetNamedBoolean(L"includeTimelapse");
  if(optionsJson&&(!target.empty()&&!saveAs&&!forceProject)){portableTimelapseSave_=portable;return persist(target,false);}
  if(optionsJson&&scriptOptions.HasKey(L"directory")&&scriptOptions.GetNamedValue(L"directory").ValueType()==JsonValueType::String){auto directory=recent_export_paths::trim(winrt::to_string(scriptOptions.GetNamedString(L"directory")));if(!directory.empty()){portableTimelapseSave_=portable;return persist(std::filesystem::u8path(directory)/initial.filename(),false);}}
  static constexpr SaveImageFormat filterFormats[]={SaveImageFormat::Native,SaveImageFormat::Aseprite,SaveImageFormat::Psd,SaveImageFormat::Png,SaveImageFormat::Jpeg,SaveImageFormat::Webp,SaveImageFormat::Svg,SaveImageFormat::Ico,SaveImageFormat::Bmp,SaveImageFormat::Gif};
  for(;;){
   wchar_t filename[32768]{};wcsncpy_s(filename,initial.c_str(),_TRUNCATE);
   OPENFILENAMEW dialog{};dialog.lStructSize=sizeof(dialog);dialog.hwndOwner=GetActiveWindow();dialog.lpstrFile=filename;dialog.nMaxFile=32768;
   dialog.lpstrFilter=L"MoonSprite 工程\0*.moonsprite\0ASE / ASEPRITE 工程\0*.ase;*.aseprite\0PSD 工程\0*.psd\0PNG 图片\0*.png\0JPEG 图片\0*.jpg;*.jpeg\0WebP 图片\0*.webp\0SVG 图片\0*.svg\0ICO 图标\0*.ico\0BMP 图片\0*.bmp\0GIF 动画\0*.gif\0\0";
   dialog.nFilterIndex=1;for(unsigned i=0;i<10;++i)if(filterFormats[i]==format)dialog.nFilterIndex=i+1;if(format==SaveImageFormat::Ase)dialog.nFilterIndex=2;
   dialog.lpstrDefExt=saveImageExtension(format)+1;
   auto preferred=std::filesystem::u8path(runtimePreferences_.get("files.saveDirectory.Text"));
   if(runtimePreferences_.index("files.saveLocationMode.Select")!=1){std::ifstream in(palettePreferencePath().parent_path()/"last-save-directory.txt",std::ios::binary);std::string value((std::istreambuf_iterator<char>(in)),{});if(!value.empty())preferred=std::filesystem::u8path(value);else preferred=target.parent_path();}
   if(optionsJson&&scriptOptions.HasKey(L"directory")&&scriptOptions.GetNamedValue(L"directory").ValueType()==JsonValueType::String){auto value=winrt::to_string(scriptOptions.GetNamedString(L"directory"));if(!value.empty())preferred=std::filesystem::u8path(value);}
   if(!preferred.empty())dialog.lpstrInitialDir=preferred.c_str();dialog.Flags=OFN_EXPLORER|OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|OFN_OVERWRITEPROMPT;
   validateOwner();
   if(!chooseSaveFile_(&dialog)){if(CommDlgExtendedError())showSaveError(std::runtime_error("Cannot open save dialog"));return false;}
   validateOwner();
   if(dialog.nFilterIndex<1||dialog.nFilterIndex>10)throw std::runtime_error("保存格式无效。");
   auto selected=filterFormats[dialog.nFilterIndex-1];
   if(dialog.nFilterIndex==2&&format==SaveImageFormat::Ase)selected=SaveImageFormat::Ase;
   std::filesystem::path path=filename;const auto requested=path;
   if(selected!=SaveImageFormat::Native)path=normalizedImageSavePath(path,selected);
   else {const auto lower=imageFileExtension(path);if(lower!=L".moonsprite")path=replaceImageFileExtension(path,L".moonsprite");}
   if(path!=requested&&std::filesystem::exists(path)){showSaveError(std::runtime_error("请选择完整文件名以确认覆盖目标。"));return false;}
   if(selected!=SaveImageFormat::Native){bool changedFormat=format!=selected;format=selected;if(changedFormat||(!approval||!approval->covers(format,imageSaveIssues(value,format)))){int choice=confirm();if(!choice)return false;if(choice==1){format=SaveImageFormat::Native;initial=path;initial=replaceImageFileExtension(initial,L".moonsprite");continue;}}return persist(path,false);}
   if(optionsJson)portableTimelapseSave_=portable;
   if(!optionsJson&&saveAs&&!value.timelapseSettings().snapshots.empty()){const int choice=chooseTimelapsePortability();if(!choice)return false;validateOwner();portableTimelapseSave_=choice==2;}
   return persist(path,false);
  }
 }catch(const std::exception& e){showSaveError(e);return false;}
}

// legacy workspace-commands-document-io.ts exportActive / document-file-service.ts.
// UI owns location/conflicts and bounded capture; existing encoders run on a worker.
void Editor::runScriptExport(const std::string& optionsJson){
 using namespace winrt::Windows::Data::Json;
 if(pending_!=Pending::None||framePngBusy()||!resolveGradientForIo())return;
 scriptSaving_=true;
 struct Guard{std::function<void()> done;~Guard(){done();}} guard{[&]{scriptExporting_=false;scriptSaving_=false;framePngProgress_=workspace::ExportProgress{};if(pending_==Pending::StaticExport||pending_==Pending::GifExport)resolve(false);if(scriptSaveClose_){scriptSaveClose_=false;auto message=new ui::CallbackMessage([this]{requestClose();});message->setRecipient(ui::Manager::getDefault());ui::Manager::getDefault()->enqueueMessage(message);}}};
 try{
  // legacy workspace.exportActive resolves the gradient, then commits paste
  // before validating targets or capturing an export snapshot.
  currentDocument().commitFloatingPaste();
  const auto spec=JsonObject::Parse(winrt::to_hstring(optionsJson));
  auto string=[&](const wchar_t* key,const std::string& fallback=std::string{}){auto v=spec.GetNamedValue(key,JsonValue::CreateNullValue());return v.ValueType()==JsonValueType::String?winrt::to_string(v.GetString()):fallback;};
  auto number=[&](const wchar_t* key,int fallback){auto v=spec.GetNamedValue(key,JsonValue::CreateNullValue());return v.ValueType()==JsonValueType::Number&&std::isfinite(v.GetNumber())?int(std::clamp(std::floor(v.GetNumber()+.5),-2147483647.,2147483647.)):fallback;};
  auto format=string(L"format","png-auto"),target=string(L"target","document");if(format=="webp"&&target=="frames")target="document";
  const bool native=format=="moonsprite",project=native||format=="psd"||format=="ase"||format=="aseprite";
  const bool animated=format=="gif"||format=="webp";
  const int staticFormat=format=="png-rgba"?0:format=="png-auto"?4:format=="bmp"?1:format=="ico"?2:format=="svg"?3:format=="jpeg"?5:-1;
  if(!project&&!animated&&staticFormat<0)throw std::invalid_argument("Unsupported export format");
  if(target!="document"&&target!="selection"&&target!="layer"&&target!="slices"&&target!="frames")target="document";
  if(project&&target!="document")throw std::invalid_argument("Project export requires the document target");
  if(target=="frames"&&animated)throw std::invalid_argument("GIF frame sequence export is unsupported");
  if(target=="selection"&&!currentDocument().selection())throw std::invalid_argument("No pixel selection to export");
  const int scale=native?100:std::clamp(number(L"scalePercent",100),1,6400);
  const auto trimMode=string(L"trimMode");const auto trimValue=spec.GetNamedValue(L"trim",JsonValue::CreateNullValue());
  const bool trim=(trimMode.empty()&&trimValue.ValueType()==JsonValueType::Boolean&&trimValue.GetBoolean())||trimMode=="individual",common=trimMode=="common";
  const auto protection=ExportProtection(runtimePreferences_.index("files.exportProtection.Select"));
  StaticImageExportOptions image;image.scalePercent=scale;image.trim=trim;image.trimCommon=common;image.automatic=format=="png-auto";image.selection=target=="selection";image.protection=protection;
  GifExportOptions animation;animation.scalePercent=scale;animation.trim=trim;animation.trimCommon=common;animation.selection=image.selection;animation.protection=protection;animation.frameEnd=int(currentDocument().timeline().state().frames.size());
  const auto range=string(L"gifFrameRange");if(range=="range"){animation.frameStart=std::clamp(number(L"gifFrameStart",1),1,animation.frameEnd);animation.frameEnd=std::clamp(number(L"gifFrameEnd",animation.frameEnd),animation.frameStart,animation.frameEnd);}else if(range=="loop-section")animation.loopSectionId=string(L"gifLoopSectionId");
  const auto direction=string(L"gifDirection");animation.direction=direction=="reverse"?GifDirection::Reverse:direction=="forward-ping-pong"?GifDirection::ForwardPingPong:direction=="reverse-ping-pong"?GifDirection::ReversePingPong:GifDirection::Forward;
  // Reuse the existing modal's layout/cancel controls and export memory fields.
  if(animated||target=="frames")openGifExport();else openStaticExport();
  if(pending_!=Pending::StaticExport&&pending_!=Pending::GifExport)return;
  animationLayerJob_=target=="layer"||target=="slices";gifWebp_=format=="webp";framePngMode_=target=="frames";framePngAutomatic_=image.automatic;frameBmp_=staticBmp_=format=="bmp";frameIco_=staticIco_=format=="ico";frameSvg_=staticSvg_=format=="svg";frameJpeg_=staticJpeg_=format=="jpeg";
  exportProjectFormat_=native?10:format=="psd"?7:format=="ase"?8:format=="aseprite"?9:0;exportPresets_.name->setText(string(L"presetName"));exportOptions_=image;gifOptions_=animation;gifExplicitRange_=range=="range";exportAllLayers_=target=="layer"&&(!currentDocument().timeline().hasLayer(string(L"layerId")));exportSlices_=target=="slices";exportSliceId_=string(L"sliceId");
  if(target=="layer"&&!exportAllLayers_)exportOptions_.layerId=gifOptions_.layerId=string(L"layerId");
  exportScaleInput_->setText(std::to_string(scale));gifInputs_[0]->setText(std::to_string(scale));gifInputs_[1]->setText(std::to_string(animation.frameStart));gifInputs_[2]->setText(std::to_string(animation.frameEnd));
  const auto fallback=framePngExportStem(currentDocument().name());auto stem=framePngExportStem(unicodeText(string(L"name",utf8Text(fallback))),fallback);
  const auto extension=native?L".moonsprite":format=="psd"?L".psd":format=="ase"?L".ase":format=="aseprite"?L".aseprite":animated?(format=="webp"?L".webp":L".gif"):format=="jpeg"?L".jpg":format=="bmp"?L".bmp":format=="ico"?L".ico":format=="svg"?L".svg":L".png";
  std::filesystem::path directory;
  // Trim directory whitespace without altering separators or dots.
  auto rawDirectory=string(L"directory");auto first=rawDirectory.find_first_not_of(" \t\r\n"),last=rawDirectory.find_last_not_of(" \t\r\n");directory=first==std::string::npos?std::filesystem::path{}:std::filesystem::u8path(rawDirectory.substr(first,last-first+1));
  auto requested=directory/std::filesystem::path(stem+std::filesystem::path(extension).u32string());
  if(directory.empty()){
   wchar_t filename[32768]{};auto initial=(preferredExportDirectory()/requested).wstring();if(initial.size()>=32768)throw std::length_error("Export path too long");std::copy(initial.begin(),initial.end(),filename);
   OPENFILENAMEW chooser{};chooser.lStructSize=sizeof(chooser);chooser.hwndOwner=GetActiveWindow();chooser.lpstrFile=filename;chooser.nMaxFile=32768;chooser.lpstrFilter=L"导出文件\0*.*\0\0";chooser.lpstrDefExt=extension+1;chooser.Flags=OFN_EXPLORER|OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST;
   if(!chooseExportFile_(&chooser)){status_=U"已取消导出";return;}requested=filename;const auto ext=imageFileExtension(requested);if(ext!=extension)requested+=extension;directory=requested.parent_path();
  }
  if(!std::filesystem::is_directory(directory))throw std::invalid_argument("Export directory does not exist");
  exportDirectory_=directory;exportFilename_->setText(requested.filename().u8string());
  auto conflict=[this](const auto& path,const auto& suggested){return framePngConflict(path,suggested);};
  std::optional<AnimationLayerExportPlan> layers;std::optional<std::vector<std::filesystem::path>> paths;
  FramePngExportOptions frames{animation,image.automatic,format=="bmp",format=="ico",format=="svg",format=="jpeg"};
  if(target=="layer")layers=animated?planAnimationLayerExport(currentDocument(),string(L"layerId"),directory,requested.filename().u32string(),format=="webp",conflict):planStaticLayerExport(currentDocument(),string(L"layerId"),directory,requested.filename().u32string(),staticFormat,conflict);
  else if(target=="slices")layers=planSliceExport(currentDocument(),string(L"sliceId"),directory,std::filesystem::path(extension).u32string(),conflict);
  else if(target=="frames")paths=planFrameSequencePaths(directory,requested.filename().u32string(),framePngExportFrameIds(currentDocument().timeline().state(),frames).size(),conflict,format=="jpeg"?FrameSequenceFormat::Jpeg:format=="bmp"?FrameSequenceFormat::Bmp:format=="ico"?FrameSequenceFormat::Ico:format=="svg"?FrameSequenceFormat::Svg:FrameSequenceFormat::Png);
  else paths=resolveExportDestinations({requested},conflict);
  if((target=="layer"||target=="slices")?!layers:!paths){status_=U"已取消导出";return;}
  if(native&&!flushTimelapse())return;
  framePngProgress_=workspace::ExportProgress(layers?layers->paths.size():paths->size());auto job=framePngProgress_;
  const auto exportIdentity=currentDocument().identity();const auto selection=currentDocument().selection();const auto reader=currentDocument().recordingSession()?currentDocument().recordingSession()->reader():timelapse::Reader{};
  DocumentSnapshot snapshot(currentDocument());scriptExporting_=true;refresh();ui::MessageLoop loop(ui::Manager::getDefault());
  while(!snapshot.advance(currentDocument(),std::chrono::steady_clock::now()+std::chrono::milliseconds(2))){loop.pumpMessages();if(job.cancelled()){status_=U"已取消导出";return;}}
  auto work=std::async(std::launch::async,[snapshot=std::move(snapshot),selection,reader,job,native,project,animated,format,scale,image,animation,frames,layers,paths,target]()mutable{
   auto copy=snapshot.finish();copy.previewSelection(selection);auto cancelled=[job]{return job.cancelled();};auto progress=[job](std::size_t n,std::size_t){job.report(n);};
   if(cancelled())return std::size_t(0);
   if(layers){AnimationLayerExportOptions options;options.animation=animation;options.webp=format=="webp";options.staticImage=!animated;options.image=image;options.format=format=="jpeg"?5:format=="svg"?3:format=="ico"?2:format=="bmp"?1:format=="png-auto"?4:0;return writeAnimationLayerExport(copy,options,*layers,cancelled,progress);}
   if(target=="frames")return writeFramePngSequence(copy,frames,*paths,cancelled,progress);
   std::vector<std::uint8_t> bytes;
   if(native){auto settings=copy.timelapseSettings();for(auto& frame:settings.snapshots){if(reader){frame.data=reader(frame);frame.historyDataBacking.reset();}else if(frame.data.empty())throw std::runtime_error("Cannot carry unavailable recording frames");frame.local.reset();}copy.setImportedTimelapse(std::move(settings));bytes=*project::encodeEditableProject(copy).bytes;}
   else if(project)bytes=encodeSaveImage(copy,format=="psd"?SaveImageFormat::Psd:format=="ase"?SaveImageFormat::Ase:SaveImageFormat::Aseprite,scale);
   else if(animated)bytes=(format=="webp"?encodeAnimationWebp(copy,animation):encodeAnimationGif(copy,animation)).bytes;
   else if(format=="jpeg")bytes=encodeStaticImageJpeg(copy,image).bytes;
   else if(format=="svg")bytes=encodeStaticImageSvg(copy,image).bytes;
   else if(format=="ico")bytes=encodeStaticImageIco(copy,image).bytes;
   else if(format=="bmp")bytes=encodeStaticImageBmp(copy,image).bytes;
   else {
    if(!writeStaticImagePngAtomic(paths->front(),copy,image,cancelled))return std::size_t(0);
    job.report(1);
    return std::size_t(1);
   }
   if(cancelled())return std::size_t(0);writeExportBytesAtomic(paths->front(),bytes);job.report(1);return std::size_t(1);
  });
  // Await encoding without consuming a UI core. Keep pumping between bounded
  // waits so progress, cancellation and deferred close remain responsive.
  while(work.wait_for(std::chrono::milliseconds(0))!=std::future_status::ready){loop.pumpMessages();work.wait_for(std::chrono::milliseconds(4));}
  const auto written=work.get();if(job.cancelled()){status_=U"已取消导出，保留已写入的文件";return;}
  if(written){const auto lastPath=layers?layers->paths.back():paths->back();rememberSuccessfulExport(requested);recordRecentExportPath(lastPath);usageStatistics_.recordExport(format);publishNativeExport(*this,exportIdentity,format);playExportSuccessSound();status_=U"导出完成";}
 }catch(const std::exception& e){status_=U"导出失败："+unicodeText(e.what());}catch(const winrt::hresult_error& e){status_=U"导出失败："+unicodeText(winrt::to_string(e.message()));}
}

std::filesystem::path Editor::recoveryDirectory() {

    if(!recoveryDirectory_.empty())return recoveryDirectory_;

    wchar_t local[32768]{};GetEnvironmentVariableW(L"LOCALAPPDATA",local,32768);

    return std::filesystem::path(local)/L"MoonSprite"/L"Native"/L"recovery";

  }

void Editor::recoveryTick(bool force) {
    if(projects_.size()<2||pending_==Pending::Saving||(smoke_&&!force)){activeRecoveryTick(force);return;}
    auto pollBackground=[&](std::size_t index){
      if(index==activeProject_)return;
      auto& slot=*projects_[index];
      const auto result=slot.recovery.tick(projectDocument(index),recoveryPreferences_,recoveryDirectory(),force);
      if(!result.error.empty()){status_=(result.cleanupFailure?U"工程已保存；恢复清理失败：":U"自动恢复保存失败：")+unicodeText(result.error);invalidate();}
    };
    if(force){
      activeRecoveryTick(true);
      for(std::size_t index=0;index<projects_.size();++index)pollBackground(index);
      return;
    }
    // A foreground and background snapshot can each consume a full slice.
    // Alternate which gets first admission so sustained edits in one tab
    // leave a chance to persist the others. Explicit flushes still visit all.
    const auto turn=recoveryProject_++;
    const auto index=(turn/2)%projects_.size();
    if(index==activeProject_){activeRecoveryTick(false);return;}
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::milliseconds(2);
    if(turn%2){
      pollBackground(index);
      if(std::chrono::steady_clock::now()<deadline)activeRecoveryTick(false);
    }else{
      activeRecoveryTick(false);
      if(std::chrono::steady_clock::now()<deadline)pollBackground(index);
    }
}
void Editor::activeRecoveryTick(bool force) {
    if((pending_==Pending::Saving || smoke_) && !force)return;
    const auto result=currentRecovery().tick(currentDocument(),recoveryPreferences_,recoveryDirectory(),force);
    if(!result.error.empty()){status_=(result.cleanupFailure?U"工程已保存；恢复清理失败：":U"自动恢复保存失败：")+unicodeText(result.error);invalidate();}
}

void Editor::restoreRecovery(const std::filesystem::path& archive,const std::string& id,const std::u32string& name) {

    if(!project::isSafeRecoveryId(id)||recoveryDiscardId_==id)return;
    try {
      auto report=std::make_shared<project::TimelapseRestoreReport>();
      DocumentLoadingDialog loading(font_,skin_,[archive,id,name,report]{
        const auto source=archive.filename()==std::filesystem::u8path(id+".moonsprite")?project::resolveRecoveryPayload(archive.parent_path(),id):archive;
        auto file=std::ifstream(source,std::ios::binary|std::ios::ate);if(!file)throw std::runtime_error("Cannot read recovery");const auto length=file.tellg();if(length<0||std::uint64_t(length)>project::Limits{}.archiveBytes)throw std::runtime_error("Recovery size exceeds budget");
        auto bytes=std::make_shared<project::Bytes>(std::size_t(length));file.seekg(0);if(!file.read(reinterpret_cast<char*>(bytes->data()),std::streamsize(bytes->size())))throw std::runtime_error("Incomplete recovery read");
        auto imported=project::prepareEditableImport(project::readProjectManifest(bytes,{},report.get()));
        // Payload-only discovery uses its safe filename as a display fallback.
        // Keep the archive name when metadata is unavailable, without decoding
        // every archive during startup. A valid name equal to its ID still wins.
        bool fallback=name==std::u32string(id.begin(),id.end());
        if(fallback){try{if(const auto pending=project::readPendingRecoveryRecord(source,id))fallback=pending->name!=id;}catch(const std::exception&) {}}
        if(fallback){try{auto sidecar=archive;sidecar.replace_extension(L".json");std::ifstream meta(sidecar,std::ios::binary|std::ios::ate);if(meta&&meta.tellg()>=0&&meta.tellg()<=1024*1024){std::string text(std::size_t(meta.tellg()),'\0');meta.seekg(0);if(meta.read(text.data(),std::streamsize(text.size()))){const auto record=project::decodeRecoveryRecord(text);fallback=record.id!=id||record.name!=id;}}}catch(const std::exception&) {}}
        if(!fallback||imported.name.empty())imported.name=name;return project::createEditableDocument(std::move(imported));
      },U"恢复工程",&toolIcons_);
      configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));loading.setLanguage(preferencesLanguage(*this));loading.setDisplay(display(),false);const auto size=loading.minimumDialogSize(bounds().w);loading.setBounds({bounds().center().x-size.w/2,bounds().center().y-size.h/2,size.w,size.h});
      openCandidate_=loading.run([this]{return pending_==Pending::None&&!currentDocument().strokeActive()&&!ui::Manager::getDefault()->getCapture();});candidateRecovery_=true;candidateRecoveryId_=id;ask(Pending::Open);
      if(report->droppedTimelapseFrames){status_=timelapseRestoreWarning(*report);refresh();}
    }catch(const std::exception& e){showSaveError(e);configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));auto message=preferenceMessage(*this,U"workspace.recovery.restoreError");const auto marker=message.find(U"{name}");if(marker!=std::u32string::npos)message.replace(marker,6,name);status_=message;errorTitle_=message;}
}

void Editor::setRecoveryPreferences(recovery::Preferences preferences) {

    try {preferences=recovery::normalizePreferences(preferences);if(!smoke_)recovery::savePreferencesAtomic(recoveryDirectory().parent_path()/"recovery-preferences.txt",preferences);recoveryPreferences_=preferences;for(auto& slot:projects_)if(slot!=activeSession_){slot->recovery.queue.setIntervalMinutes(preferences.minutes);slot->recovery.due=std::chrono::steady_clock::now()+std::chrono::milliseconds(static_cast<long long>(preferences.minutes*60000));}currentRecovery().queue.setIntervalMinutes(preferences.minutes);currentRecovery().due=std::chrono::steady_clock::now()+std::chrono::milliseconds(static_cast<long long>(preferences.minutes*60000));status_=U"恢复设置已保存";refresh();}

    catch(const std::exception&e){showSaveError(e);errorTitle_=U"恢复设置保存失败";}

  }

void Editor::loadRecoveries(bool startup) {

    if(recoveryDiscardWorker_.valid())return;
    if(smoke_&&recoveryCatalogWorker_.valid()){recoveryCatalogWorker_.wait();homeRecoveryTick();}
    if(!recoveryCatalog_.dispatchLoad(startup,[this]{
      const auto directory=recoveryDirectory();
      const auto days=recoveryPreferences_.retentionDays;
      recoveryCatalogWorker_=std::async(std::launch::async,[directory,days]{return project::listRetainedRecoveryRecords(directory,days);});
    })){
      if(recoveryCatalog_.status()==recovery::CatalogStatus::Failed){
        configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));
        status_=preferenceMessage(*this,U"workspace.recovery.readError");refresh();
      }
      return;
    }
    if(smoke_){recoveryCatalogWorker_.wait();homeRecoveryTick();}

    refresh();

  }

void Editor::chooseRecovery() {

    homeRecoveryTick();if(recoveryCatalog_.status()==recovery::CatalogStatus::Unloaded)loadRecoveries();const auto dir=recoveryDirectory();auto records=recoveryCatalog_.rows();if(records.empty()){status_=recoveryCatalog_.status()==recovery::CatalogStatus::Loading?U"正在读取恢复工程":U"没有可恢复工程";refresh();return;}PixelMenu popup(skin_);for(const auto& r:records){bool stale=false;try{const auto now=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();stale=recovery::retentionStale(std::stoll(r.updatedAt),now,recoveryPreferences_.retentionDays);}catch(const std::exception&){}auto item=new PixelMenuItem(font_,skin_,unicodeText(r.name)+(stale?U" · 超过保留期":U""));item->Click.connect([this,dir,r]{restoreRecovery(dir/std::filesystem::u8path(r.id+".moonsprite"),r.id,unicodeText(r.name));});popup.addChild(item);}popup.showPopup(gfx::Point(bounds().x+8,bounds().y+36),display());

  }

void Editor::runScriptWorkspace(const std::string& path,const std::string& options){
 using namespace winrt::Windows::Data::Json;
 const auto spec=JsonObject::Parse(winrt::to_hstring(options));
 auto text=[&](const wchar_t* key,const std::string& fallback=std::string{}){const auto v=spec.GetNamedValue(key,JsonValue::CreateNullValue());return v.ValueType()==JsonValueType::String?winrt::to_string(v.GetString()):fallback;};
 if(path=="document.create"){
  try{
   auto size=[&](const wchar_t* key){const auto v=spec.GetNamedValue(key,JsonValue::CreateNullValue());const auto n=v.ValueType()==JsonValueType::Number&&std::isfinite(v.GetNumber())?std::max(1.,std::trunc(v.GetNumber())):64.;if(n>32768)throw std::length_error("Canvas dimension exceeds native limit");return int(n);};
   auto mode=text(L"colorMode","rgba");
   auto name=text(L"name","Sprite");auto created=std::make_unique<Document>(Document::withBuiltinPalette(size(L"width"),size(L"height"),unicodeText(name),mode=="indexed"?color_mode::Mode::Indexed:mode=="grayscale"?color_mode::Mode::Grayscale:color_mode::Mode::Rgba));created->setImportedPixelFormat(color_mode::PixelFormat(runtimePreferences_.index("colorLayers.pixelFormat.Select")));addProject(std::move(*created));usageStatistics_.recordEvent("newProject");refresh();
  }catch(const std::exception& e){status_=U"创建工程失败："+unicodeText(e.what());invalidate();}
 }else{
  const auto value=spec.GetNamedValue(L"path",JsonValue::CreateNullValue());const auto filename=value.ValueType()==JsonValueType::Null?text(L"value"):text(L"path");
  if(filename.empty())chooseProject();else openPath(std::filesystem::u8path(filename));
  // Legacy openPath reports errors in workspace status and returns to MSE.
  if(pending_==Pending::OpenError){auto failure=openError_;resolve(false);status_=std::move(failure);invalidate();}
 }
}

void Editor::chooseProject() {

    std::vector<wchar_t> filename(32768);OPENFILENAMEW dialog{};dialog.lStructSize=sizeof(dialog);

    dialog.hwndOwner=GetActiveWindow();dialog.lpstrFile=filename.data();dialog.nMaxFile=32768;

    // Legacy platform_dialogs.rs::open_files exposes the existing readers,
    // instead of restricting the chooser to the native project suffix.
    // PSD follows the same candidate-document loading and error protection.
    dialog.lpstrTitle=L"打开文件";
    dialog.lpstrFilter=L"当前支持的文件\0*.moonsprite;*.moonsprite.bak;*.ase;*.aseprite;*.psd;*.png;*.jpg;*.jpeg;*.webp;*.bmp;*.gif\0Aseprite / PSD 工程\0*.ase;*.aseprite;*.psd\0MoonSprite 工程与备份\0*.moonsprite;*.moonsprite.bak\0图片\0*.png;*.jpg;*.jpeg;*.webp;*.bmp;*.gif\0\0";
    dialog.nFilterIndex=1;

    dialog.Flags=OFN_EXPLORER|OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|OFN_FILEMUSTEXIST|OFN_ALLOWMULTISELECT;

    if(chooseOpenFile_(&dialog)){
      const std::filesystem::path first(filename.data());const wchar_t* next=filename.data()+wcslen(filename.data())+1;
      std::vector<std::filesystem::path> paths;if(!*next)paths.push_back(first);else for(;*next;next+=wcslen(next)+1)paths.push_back(first/next);
      // The same batch failure policy as desktop drop: successful siblings
      // remain open, and a corrupt file does not discard later selections.
      std::u32string failures;
      image_sequence::Host host;
      host.open=[this,&failures](const std::string& path){openPath(std::filesystem::u8path(path));if(pending_!=Pending::OpenError)return pending_==Pending::None;if(!failures.empty())failures+=U"\n";failures+=unicodeText(path)+U"："+openError_;resolve(false);return false;};
      host.add=[this](Document value){addProject(std::move(value));};
      host.error=[&failures](const std::string& error){if(!failures.empty())failures+=U"\n";failures+=unicodeText(error);};
      std::vector<std::string> sequencePaths;for(const auto& path:paths)sequencePaths.push_back(path.u8string());
      // A single file never asks for sequence import in legacy. Avoid entering
      // the large assembly stack when called from an in-flight Lua result.
      if(sequencePaths.size()==1)host.open(sequencePaths.front());
      else openImageSequenceDocuments(font_,skin_,toolIcons_,display(),bounds(),palettePreferencePath().parent_path()/"image-sequence-v1.txt",sequencePaths,std::move(host),{},[this]{return pending_==Pending::None&&!currentDocument().strokeActive()&&!ui::Manager::getDefault()->getCapture();},preferencesLanguage(*this));
      if(!failures.empty()){showSaveError(std::runtime_error(utf8Text(failures)));errorTitle_=U"无法打开选择的文件";refresh();}
    }

    else if(CommDlgExtendedError()) {

      openError_=U"无法打开文件选择器";pending_=Pending::OpenError;layoutModal();layoutPalette();

      dialogClose_->setVisible(true);discard_->setVisible(false);keep_->caption=preferenceMessage(*this,U"common.ok");keep_->setVisible(true);invalidate();

    }

  }

void openShadedDialog(Editor& owner, ui::Window& dialog);

void Editor::showNewDocument(bool verify) {

    // The project changes only after the foreground window has finished dispatching.
    if(getProperty("moonsprite.new-document-open"))return;
    struct ModalGuard {
      Editor& editor;
      explicit ModalGuard(Editor& owner):editor(owner){editor.setProperty(std::make_shared<ui::Property>("moonsprite.new-document-open"));}
      ~ModalGuard(){editor.removeProperty("moonsprite.new-document-open");}
    } guard(*this);
    ++newDocumentDialogCount_;
    std::optional<Document> created;
    const int locale=runtimePreferences_.index("general.language.Select");
    if(!verify)configurePreferencesLanguage(*this,assets_,locale);
    NewDocumentDialog popup(font_,skin_,toolIcons_,verify?assets_.parent_path()/"new-document-test-owned"/"presets-v1.txt":palettePreferencePath().parent_path()/"new-document-presets-v1.txt",{},verify?nullptr:preferencesLanguage(*this));
    popup.setSizePresets(verify?preferences::RuntimeSettings::defaultDocumentSizes():runtimePreferences_.documentSizes);
    popup.setRecordingDefault(verify?false:runtimePreferences_.flag("general.timelapseRecordingEnabled"));
    popup.createWithMode=[this,&created](std::u32string name,int width,int height,bool record,color_mode::Mode mode){
      try{
        auto next=Document::withBuiltinPalette(width,height,std::move(name),mode);
        next.setImportedPixelFormat(color_mode::PixelFormat(runtimePreferences_.index("colorLayers.pixelFormat.Select")));
        next.mutableTimelapseSettings().enabled=record;
        created.emplace(std::move(next));
        return true;
      }catch(const std::exception& e){status_=unicodeText(e.what());return false;}
    };
    popup.setDisplay(display(),false);const auto area=bounds();const int width=std::max(210*uiScale,popup.minimumDialogSize(210*uiScale).w);popup.setBounds({area.center().x-width/2,area.center().y-125*uiScale,width,popup.preferredHeight(width/uiScale)*uiScale});
    popup.probeClipboard(verify?new_document::SizeReader([]{return std::optional<new_document::Size>{{23,17}};}):smoke_?new_document::SizeReader([]{return std::optional<new_document::Size>{};}):pixelClipboard_.newDocumentSizeReader(layerClipboardSnapshot_.has_value()));

    int geometryPhase=0;std::vector<gfx::Color> incremental;

    std::unique_ptr<ui::Timer> timer;if(verify||smoke_){timer=std::make_unique<ui::Timer>(80,&popup);timer->Tick.connect([&]{

      if(!verify){timer->stop();popup.closeWindow(nullptr);return;}

      auto surface=popup.display()->nativeSurface();const int pixels=surface->width()*surface->height();

      if(geometryPhase<18){const int phase=geometryPhase++%3;

        if(phase==0){
          const int step=(geometryPhase-1)/3;
          popup.smokeGeometryStep(step);
          // Present the actual damage before returning to the nested event loop.
          const auto paintStart=std::chrono::steady_clock::now();
          popup.manager()->flushRedraw();popup.manager()->dispatchMessages();popup.manager()->flipAllDisplays();
          std::ofstream report("popup-geometry-paint.txt",step==0?std::ios::trunc:std::ios::app);
          report<<"step="<<step<<" draw_and_present_ms="
            <<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-paintStart).count()<<'\n';
          return;
        }

        if(phase==1){
          // Geometry equivalence compares one settled visual state. focusName /
          // focusCancel transitions otherwise sample different colors 80ms
          // apart, even with a complete repaint at both positions.
          ui_motion::finishStyles();popup.manager()->flushRedraw();popup.manager()->dispatchMessages();popup.manager()->flipAllDisplays();
          incremental.resize(pixels);{os::SurfaceLock lock(surface.get());for(int y=0;y<surface->height();++y)for(int x=0;x<surface->width();++x)incremental[y*surface->width()+x]=surface->getPixel(x,y);}popup.manager()->invalidate();return;
        }

        {os::SurfaceLock lock(surface.get());for(int y=0;y<surface->height();++y)for(int x=0;x<surface->width();++x)if(incremental[y*surface->width()+x]!=surface->getPixel(x,y)){
          const auto folder=assets_.parent_path()/"build/test-tmp";std::filesystem::create_directories(folder);
          auto partial=os::instance()->makeRgbaSurface(surface->width(),surface->height());{os::SurfaceLock partialLock(partial.get());for(int py=0;py<surface->height();++py)for(int px=0;px<surface->width();++px)partial->putPixel(incremental[py*surface->width()+px],px,py);}
          writeSmokeFrame(partial.get(),folder/"new-document-move-partial.bmp");writeSmokeFrame(surface.get(),folder/"new-document-move-full.bmp");
          throw std::runtime_error("Popup incremental/full redraw mismatch phase="+std::to_string(geometryPhase/3)+" at "+std::to_string(x)+","+std::to_string(y)+" partial="+std::to_string(incremental[y*surface->width()+x])+" full="+std::to_string(surface->getPixel(x,y)));
        }}return;

      }

      if(geometryPhase==18&&std::wstring(GetCommandLineW()).find(L"--footer-layout-only")!=std::wstring::npos){popup.smokeLanguages([&](int locale){popup.manager()->invalidate();popup.manager()->flushRedraw();popup.manager()->dispatchMessages();popup.manager()->flipAllDisplays();if(locale==0||locale==1||locale==4)writeSmokeFrame(surface.get(),assets_.parent_path()/("new-document-footer-language-"+std::to_string(locale)+".bmp"));});timer->stop();popup.closeWindow(nullptr);return;}
      if(geometryPhase==18){writeSmokeFrame(surface.get(),assets_.parent_path()/"new-document-dialog.bmp");popup.smokeClipboard();popup.smoke(false);popup.smokeLanguages([&](int locale){if(locale==1||locale==4){popup.manager()->invalidate();popup.manager()->flushRedraw();popup.manager()->dispatchMessages();popup.manager()->flipAllDisplays();writeSmokeFrame(surface.get(),assets_.parent_path()/("new-document-language-"+std::to_string(locale)+".bmp"));}});popup.smokeLarge(0);++geometryPhase;return;}
      if(geometryPhase==19){writeSmokeFrame(surface.get(),assets_.parent_path()/"new-document-large-invalid.bmp");popup.smokeLarge(1);++geometryPhase;return;}
      if(geometryPhase==20){writeSmokeFrame(surface.get(),assets_.parent_path()/"new-document-large.bmp");popup.smokeLarge(2);++geometryPhase;timer->stop();}

    });timer->start();}

    openShadedDialog(*this, popup);
    popup.stopClipboardProbe();
    requestFocus();
    if(created){
      try{addProject(std::move(*created));usageStatistics_.recordEvent("newProject");}
      catch(const std::exception& e){status_=unicodeText(e.what());refresh();}
    }

  }

void Editor::smokeDocumentSizePresets(){
 smoke_=true;homeOpen_=false;documentOpen_=true;replaceDocumentForSmoke(Document(8,8));refresh();const auto saved=runtimePreferences_;const auto pixels=currentDocument().canvasPixels();const auto revision=currentDocument().revision(),history=currentDocument().historyPosition();
 struct Restore{std::function<void()> fn;~Restore(){fn();}}restore{[&]{if(pending_==Pending::Preferences)resolve(false);runtimePreferences_=saved;}};
 auto require=[](bool value,const char* why){if(!value)throw std::runtime_error(why);};
 auto add=[&]{for(std::size_t i=0;i<preferences::catalog().size();++i)if(std::string(preferences::catalog()[i].id)=="presets.addSize"){auto button=dynamic_cast<PixelButton*>(preferenceRows_[i]);require(button&&button->isEnabled(),"Add dimension action unavailable");button->Click();return;}throw std::runtime_error("Missing add dimension action");};
 runtimePreferences_.documentSizes=preferences::RuntimeSettings::defaultDocumentSizes();showPreferences();preferenceTabs_[10]->Click();require(modalControl(preferenceSizeRows_[0].width)&&modalControl(preferenceSizeRows_[0].height)&&modalControl(preferenceSizeRows_[0].remove),"Dimension modal input blocked");
 preferenceSizeRows_[0].width->setText("73");preferenceSizeRows_[0].height->setText("41");add();require(runtimePreferenceDraft_.documentSizes.front()==std::array<int,2>{73,41}&&runtimePreferenceDraft_.documentSizes.back()==std::array<int,2>{64,64}&&runtimePreferenceDraft_.documentSizes.size()==7,"Dimension add lost draft edits");preferenceSizeRows_[6].remove->Click();require(runtimePreferenceDraft_.documentSizes.size()==6,"Dimension delete failed");resolve(false);require(runtimePreferences_.documentSizes==preferences::RuntimeSettings::defaultDocumentSizes(),"Dimension Cancel leaked");
 showPreferences();preferenceTabs_[10]->Click();const std::array<std::array<const char*,2>,6> values{{{"73","41"},{"73","41"},{"9.5","10.5"},{"0","17000"},{"256","256"},{"320","180"}}};for(std::size_t i=0;i<values.size();++i){preferenceSizeRows_[i].width->setText(values[i][0]);preferenceSizeRows_[i].height->setText(values[i][1]);}require(applyPreferences(),"Dimension Apply failed");resolve(false);
 const std::vector<std::array<int,2>> expected{{73,41},{10,11},{1,16384},{256,256},{320,180}};require(runtimePreferences_.documentSizes==expected,"Dimension normalize/order/dedup mismatch");
 const auto output=assets_.parent_path()/"document-size-presets-owned";std::filesystem::create_directories(output);const auto encoded=runtimePreferences_.encode();writeExportBytesAtomic(output/"preferences.txt",std::vector<std::uint8_t>(encoded.begin(),encoded.end()));{std::ifstream in(output/"preferences.txt");runtimePreferences_=preferences::RuntimeSettings::decode(in);}require(runtimePreferences_.documentSizes==expected,"Dimension storage reload mismatch");
 showPreferences();preferenceTabs_[10]->Click();while(runtimePreferenceDraft_.documentSizes.size()>1)preferenceSizeRows_[0].remove->Click();require(!preferenceSizeRows_[0].remove->isEnabled(),"Final dimension row deletable");resolve(false);
 showPreferences();preferenceTabs_[10]->Click();for(int i=0;i<25;++i)add();preferenceContentPixels_=(preferenceSizeRowsY_+int(runtimePreferenceDraft_.documentSizes.size()-1)*(textControlHeight+preferenceOptionGap))*uiScale;layoutModal();require(preferenceSizeRows_[runtimePreferenceDraft_.documentSizes.size()-1].width->isVisible(),"Long dimension list unreachable");resolve(false);
 NewDocumentDialog popup(font_,skin_,toolIcons_,output/"named-presets.txt",[](std::u32string,int,int){return false;});popup.setDisplay(display(),false);popup.setBounds({20,20,320*uiScale,popup.preferredHeight(320)*uiScale});popup.openWindow();popup.smokeSizePresets(runtimePreferences_.documentSizes);
 std::vector<std::array<int,2>> many;for(int i=0;i<30;++i)many.push_back({50+i,70+i});popup.smokeSizePresets(many);
 auto capture=[&](ui::Widget& root,const auto& path){auto surface=os::instance()->makeRgbaSurface(bounds().x2(),bounds().y2());surface->clear();auto layer=display()->backLayer();auto prior=layer->surface();layer->setSurface(surface);try{std::vector<ui::Widget*> widgets{&root};for(std::size_t i=0;i<widgets.size();++i){auto widget=widgets[i];if(!widget->isVisible())continue;for(auto child:widget->children())widgets.push_back(child);auto rect=widget->bounds()&bounds();if(rect.isEmpty())continue;ui::PaintMessage message(0,rect);widget->sendMessage(&message);}}catch(...){layer->setSurface(prior);throw;}layer->setSurface(prior);writeSmokeFrame(surface.get(),path);};
 popup.setVisible(true);capture(popup,output/"new-dialog.bmp");popup.closeWindow(nullptr);showPreferences();preferenceTabs_[10]->Click();capture(*this,output/"preferences.bmp");resolve(false);
 require(currentDocument().canvasPixels()==pixels&&currentDocument().revision()==revision&&currentDocument().historyPosition()==history,"Dimensions changed artwork/history");std::ofstream(output/"passed.txt")<<"Actual add/edit/delete/Cancel/Apply/normalization/storage reload, modal and long list scroll; new dialog dynamic dimensions/overflow/clipboard protection; artwork isolation passed";
}

void Editor::requestClose() {if(closingWorkspace_)return;if(scriptSaving_){scriptSaveClose_=true;return;}if(importSheetTask_)return;if(gradientIoDialogOpen_)return;if(DocumentLoadingDialog::deferClose([this]{requestClose();}))return;
// Legacy hasDialog rejects exit before preparation; saves retain their existing
// deferred-close path and inline layer-opacity edits settle at the IO boundary.
if(pending_!=Pending::None&&pending_!=Pending::Saving&&pending_!=Pending::LayerOpacity)return;
// Legacy useAppWindowLifecycle.prepare publishes software preferences before
// a pending-gradient or unsaved-document choice, even if exit is cancelled.
flushColorRoles();if(!smoke_)if(auto state=NativeWindowState::current())state->persist(false);
if(!resolveGradientForIo())return;flushBrushSizePreferences();if(!backgroundSaves_.empty()||!queuedSaves_.empty()){closeAfterBackgroundSaves_=true;return;}if(pending_==Pending::Saving){closeAfterSave_=true;return;}ask(Pending::Close);}

}
