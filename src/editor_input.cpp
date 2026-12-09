#include "editor_device_tools.h"
#include "raster_memory.h"
#include "editor_touch.h"
#include "editor.h"
#include "recent_projects_pane.h"
#include "modifier_brush_preview.h"
#include "native_pointer_frame.h"
#include "modifier_brush_preview.h"
#include "symmetry_axis_hit.h"
#include "editor_canvas_references.h"
#include "native_canvas_color_sampling.h"
#include "native_extension_bridge.h"
#include "native_document_open.h"
#include "image_resize_task.h"
#include "image_sequence_dialog.h"
#include "free_tile_selection_target.h"
#include "preview_panel.h"
#include "free_tile_instances_panel.h"
#include "ui/property.h"

namespace moon::editor {

void Editor::finishBrushStrokeUi(bool changed,bool wasDirty){
  if(hasCapture())releaseMouse();
  layoutCanvasScrollBars();

  if(changed){syncHistoryPanel();layoutLayers();invalidateTimelineGrid();}
  if(currentDocument().layer().kind=="free-tile")syncTilesetPanel();

  commands_[3]->setEnabled(currentDocument().canUndo());commands_[4]->setEnabled(currentDocument().canRedo());

  if(previewPanel_&&previewPanel_->isVisible())previewPanel_->invalidate();

  if(wasDirty!=currentDocument().dirty()){
    layoutDocumentTab();
    invalidateRect(toDisplay({0,Layout::documentY,uiLogical(clientBounds()).w,Layout::projectTabHeight+Layout::frame}));
  }
  const auto damage=brushPreviewDamage(paletteMousePosition_);
  if(!damage.isEmpty())invalidateRect(damage);
}
void observeToolStatusGesture(ui::Widget&,ui::Message*,TransformPoint,bool);
namespace {
// Scale values and nearest-index semantics from Aseprite render/zoom.cpp
// (MIT, Igara Studio S.A. / David Capello). Wheel event routing is native.
double wheelStepScale(double current,int steps){
 constexpr double values[]{1./64,1./48,1./32,1./24,1./16,1./12,1./8,1./6,1./5,1./4,1./3,1./2,1,2,3,4,5,6,8,12,16,24,32,48,64};
 int index=0;double distance=std::abs(current-values[0]);
 for(int i=1;i<25;++i)if(const double d=std::abs(current-values[i]);d<distance){index=i;distance=d;}
 return values[std::clamp(index+steps,0,24)];
}
}
namespace {void cacheLineConstraint(ui::Widget& owner,bool active){constexpr auto key="moonsprite.line-direction-constraint";if(active){if(!owner.getProperty(key))owner.setProperty(std::make_shared<ui::Property>(key));}else owner.removeProperty(key);}}

void Editor::registerScrollDrag(std::function<gfx::Rect()> bounds,SpaceDragScroll::Target target){scrollDragRegions_.push_back({std::move(bounds),std::move(target)});}

void Editor::observeScrollDragKey(ui::Message* msg){

    if(msg->type()!=ui::kKeyDownMessage && msg->type()!=ui::kKeyUpMessage)return;

    auto key=static_cast<ui::KeyMessage*>(msg);if(key->scancode()!=ui::kKeySpace)return;

    panelScrollSpace_=msg->type()==ui::kKeyDownMessage && !dynamic_cast<ui::Entry*>(ui::Manager::getDefault()->getFocus());updateNavigationCursor();

  }

bool Editor::processScrollDrag(ui::Message* msg){
    if(advancedActive()&&!panelScrollDrag_.active())return false;

    if(panelScrollDrag_.active()){

      if(msg->type()==ui::kFocusLeaveMessage || !hasCapture() || pending_!=Pending::None || homeOpen_){NativePointerFrame::cancel(*this);panelScrollDrag_.finish();panelScrollSpace_=false;if(hasCapture())releaseMouse();updateNavigationCursor();return false;}

      if(msg->type()==ui::kMouseMoveMessage){const auto p=static_cast<ui::MouseMessage*>(msg)->position();
        auto apply=[this,p]{if(panelScrollDrag_.active()&&hasCapture())panelScrollDrag_.move({p.x,p.y});};
        if(std::getenv("MOONSPRITE_SCROLL_DRAG_REFERENCE"))apply();else NativePointerFrame::queue(*this,std::move(apply));return true;}

      if(msg->type()==ui::kMouseUpMessage){NativePointerFrame::flush(*this);const auto p=static_cast<ui::MouseMessage*>(msg)->position();panelScrollDrag_.move({p.x,p.y});panelScrollDrag_.finish();releaseMouse();updateNavigationCursor();return true;}

    }

    if(msg->type()!=ui::kMouseDownMessage || pending_!=Pending::None || homeOpen_ || hasCapture())return false;

    auto mouse=static_cast<ui::MouseMessage*>(msg);auto p=mouse->position();

    const int floating=topFloatingColumnAt(p);

    for(const auto& region:scrollDragRegions_){if(!region.bounds().contains(p))continue;

      if(floating>=0){const auto r=columnGeometry(uiLogical(bounds())).panel[floating];if(!toDisplay(gfx::Rect(r.x,r.y,r.w,r.h)).contains(region.bounds().center()))continue;}

      if(panelScrollDrag_.begin({p.x,p.y},mouse->middle(),mouse->left(),panelScrollSpace_,region.target)){captureMouse();updateNavigationCursor();return true;}

    }return false;

  }

void Editor::observeModifierRelease(ui::Message* msg){

    if(msg->type()!=ui::kKeyUpMessage)return;
    if(brushFeedback_.modifierBrushSize_)flushBrushSizePreferences();
    observeTabletInput(msg);observeDynamicsInput(msg);
    observeShortcutInputs(msg);syncShortcutTools(*msg);
    processQuickEyedropper(msg);

    brushFeedback_.brushPreviewShift_=ordinaryBrushTool()?moveModifierHeld("lineConnectionMode",*msg):msg->shiftPressed();cacheLineConstraint(*this,moveModifierHeld("constrainLineDirections",*msg));if(currentTools().liquifyTool)layoutToolOptions();invalidateRect(canvasViewport());

    if(brushFeedback_.modifierBrushSize_ && !moveModifierHeld("brushSizeAdjust",*msg))finishModifierBrushSize();

    selectionShift_=moveModifierHeld("addToSelection",*msg);selectionCtrl_=moveModifierHeld("copySelectionContent",*msg);updateNavigationCursor();

  }

bool Editor::onProcessMessage(ui::Message* msg) {
  raster_memory::Scope memoryBudget;
  try {
    auto applyPan=[this](gfx::Point point){
      if(!navigation_.pan_.active || !hasCapture())return;
      if(documentOpen_&&!homeOpen_)invalidateRect(statusBounds());
      const auto origin=navigation_.pan_.move({point.x,point.y});const auto previous=currentView().canvas;
      if(runtimePreferences_.index("editing.rotationIndicatorPosition.Select")!=1){const auto d=currentView().rotation.inverse({double(origin.x-navigation_.pan_.origin.x),double(origin.y-navigation_.pan_.origin.y)},{0,0});currentView().canvas.x=navigation_.pan_.origin.x+int(std::lround(d.x));currentView().canvas.y=navigation_.pan_.origin.y+int(std::lround(d.y));}
      else{currentView().canvas.x=origin.x;currentView().canvas.y=origin.y;}
      // Duplicate samples (and movement beyond a clamped edge) have no layout work.
      if(currentView().canvas==previous)return;
      constrainCanvas(false);
      if(currentView().canvas!=previous){layoutCanvasScrollBars();invalidatePanMovement(gfx::Point(currentView().canvas.origin()-previous.origin()));}
    };
    // A captured pan has no brush/selection/shortcut pointer work. Keep every
    // press/release/key event on its existing route, but paint the latest move
    // once after the OS batch, like legacy schedulePanPreview.
    if(msg->type()==ui::kMouseMoveMessage && navigation_.pan_.active && hasCapture()){
      const auto mouse=static_cast<ui::MouseMessage*>(msg);
      if(!mouse->display() || mouse->display()==display()){
        const auto point=mouse->position();NativePointerFrame::queue(*this,[applyPan,point]{applyPan(point);});return true;
      }
    }
    if(msg->type()==ui::kSetCursorMessage && navigation_.pan_.active && hasCapture()){
      NativePointerFrame::flush(*this);flushPanelGeometry();updateNavigationCursor();return true;
    }
    if(msg->type()==ui::kMouseMoveMessage&&projectTabDragging_)return processProjectTabs(msg);
    if(msg->type()==ui::kMouseMoveMessage&&(documentPaneResize_||getProperty("moonsprite.pane-header-drag")))return processDocumentPanes(msg);
    if(msg->type()==ui::kMouseMoveMessage&&
       getProperty("moonsprite.pane-middle-pan")&&processDocumentPanes(msg))return true;
    if(auto mouse=dynamic_cast<ui::MouseMessage*>(msg);mouse&&documentOpen_&&!homeOpen_&&(msg->type()==ui::kMouseDownMessage||msg->type()==ui::kMouseUpMessage))observeToolStatusGesture(*this,msg,canvasDocumentPoint(mouse->position()),canvasOwnsPointer(mouse->position()));
    // Focus transitions are queued. A newer press may already have reclaimed focus and capture.
    if(msg->type()==ui::kFocusLeaveMessage && hasCapture() && manager()->getFocus()==this && currentDocument().strokeActive())return false;
    if(msg->type()==ui::kFocusLeaveMessage)observeToolStatusGesture(*this,msg,{},false);
    if(brushFeedback_.modifierBrushSize_&&!brushFeedback_.modifierBrushSize_->pressed&&!hasCapture()){if(msg->type()==ui::kMouseLeaveMessage)finishModifierBrushSize();else if(msg->type()==ui::kMouseMoveMessage){auto mouse=static_cast<ui::MouseMessage*>(msg);if(!canvasViewport().contains(mouse->positionForDisplay(display())))finishModifierBrushSize();}}
    // Legacy capture listeners flush before input handlers mutate the tool,
    // gesture or active document; hover movement remains a local preview.
    if(brushFeedback_.modifierBrushSize_&&(msg->type()==ui::kKeyDownMessage||msg->type()==ui::kKeyUpMessage||msg->type()==ui::kMouseDownMessage||msg->type()==ui::kMouseUpMessage||msg->type()==ui::kFocusLeaveMessage)){NativePointerFrame::flush(*this);flushBrushSizePreferences();}
    // Captured panel scrolling needs only the final pointer, without tool hit tests.
    if(panelScrollDrag_.active()&&(msg->type()==ui::kMouseMoveMessage||msg->type()==ui::kMouseUpMessage))return processScrollDrag(msg);
    if(routeTouchInput(*this,msg))return true;
    if(routeDeviceTool(*this,msg))return true;
    // Transform previews depend on the latest pointer/modifiers, unlike lasso
    // and brush paths which must retain every sample. Reuse the native frame
    // boundary already used by pan and popup geometry.
    const auto endpointSelection=[&]{return !smoke_&&selectionDragging_&&!selectionBoxDragging_&&(quickSelection_||currentTools().selectionKind<=1||currentTools().selectionKind==3);};
    if(!selectionSyntheticMove_ && (floatingDragging_ || selectionBoxDragging_ || endpointSelection()) && hasCapture() && currentDocument().layer().kind!="free-tile"){
      if(msg->type()==ui::kMouseMoveMessage){
        auto mouse=static_cast<ui::MouseMessage*>(msg);
        if(!mouse->display() || mouse->display()==display()){
          // Preserve the gesture's drag threshold even if this sample is
          // superseded before paint (e.g. drag out and return to the press).
          selectionMoved_|=std::abs(mouse->position().x-selectionPress_.x)>3 || std::abs(mouse->position().y-selectionPress_.y)>3;
          auto move=std::make_shared<ui::MouseMessage>(ui::kMouseMoveMessage,*mouse,mouse->position());
          NativePointerFrame::queue(*this,[this,move]{
            if(!hasCapture() || !(floatingDragging_ || selectionDragging_))return;
            // Run the original handler once with the complete last event.
            struct Restore{bool& value;bool previous;~Restore(){value=previous;}} restore{selectionSyntheticMove_,selectionSyntheticMove_};
            selectionSyntheticMove_=true;selectionAutoPan(move->position());onProcessMessage(move.get());
          });return true;
        }
      }else if(msg->type()==ui::kMouseUpMessage || dynamic_cast<ui::KeyMessage*>(msg)){
        NativePointerFrame::flush(*this);
        if(msg->type()==ui::kMouseUpMessage){
          auto mouse=static_cast<ui::MouseMessage*>(msg);
          if(mouse->button()!=ui::kButtonNone && mouse->position()!=selectionPointerPosition_){
            ui::MouseMessage move(ui::kMouseMoveMessage,*mouse,mouse->position());
            struct Restore{bool& value;bool previous;~Restore(){value=previous;}} restore{selectionSyntheticMove_,selectionSyntheticMove_};
            selectionSyntheticMove_=true;onProcessMessage(&move);
          }
        }
      }
    }
    if(navigation_.pan_.active && dynamic_cast<ui::KeyMessage*>(msg))NativePointerFrame::flush(*this);
    if(msg->type()==ui::kKeyDownMessage&&static_cast<ui::KeyMessage*>(msg)->scancode()==ui::kKeyEsc&&escapeScript())return true;
    if(quickResize_&&imageResizeTask_&&msg->type()==ui::kKeyDownMessage&&static_cast<ui::KeyMessage*>(msg)->scancode()==ui::kKeyEsc){imageResizeTask_->cancel();imageResizeTask_.reset();imageResizeTimer_.stop();quickResize_=resizeDetecting_=false;status_=U"倍率识别／缩放已取消";refresh();return true;}

    // Deliver every dirty rectangle through the UI library's balanced paint scope.
    // Deferring rectangles and restoring the manager's surface clip here can
    // strand child redraws when input/animation interrupts a paint batch.
    if(msg->type()==ui::kPaintMessage && !msg->fromFilter() && msg->recipient()==this)
      return ui::Widget::onProcessMessage(msg);
    if(msg->type()==ui::kMouseDownMessage)selectionCommandOverride_=false;
    if(msg->fromFilter()&&parameterRangeFilters_)return processParameterRangeMessage(msg);
    if(hasProperty("moonsprite.brush-hover-pending")&&(msg->type()==ui::kMouseDownMessage||msg->type()==ui::kMouseUpMessage||
       msg->type()==ui::kKeyDownMessage||msg->type()==ui::kKeyUpMessage))NativePointerFrame::flush(*this);
    observeDynamicsInput(msg);

    // Aseprite menus are separate UI windows, often sharing the native display.

    // Desktop broadcasts must not start a background panel/timeline gesture.

    if(auto mouse=dynamic_cast<ui::MouseMessage*>(msg);mouse && msg->display() && !hasCapture()){

      const auto picked=ui::Manager::getDefault()->pickFromScreenPos(mouse->screenPosition());

      if(picked && picked->window()!=window())return false;

    }

    // Shortcut state only depends on input/focus messages.  Re-running the
    // catalog-wide matcher for paint, timer, and layout messages caused a
    // significant amount of work on the UI thread.
    const bool shortcutEvent=dynamic_cast<ui::KeyMessage*>(msg)||dynamic_cast<ui::MouseMessage*>(msg)||msg->type()==ui::kFocusLeaveMessage||msg->type()==ui::kFocusEnterMessage||
      (msg->type()==ui::kTimerMessage&&(shortcutTemporaryRestore_||spaceHeld_||eyedropperHeld_||paletteSamplingHeld_||!moveHeldKeys_.empty()||brushFeedback_.modifierBrushSize_));
    if(shortcutEvent){
      observeShortcutInputs(msg);syncShortcutTools(*msg);
    }
    struct ShortcutAfterMessage {std::function<void()> action;~ShortcutAfterMessage(){action();}} shortcutAfter{[this,msg,shortcutEvent]{if(shortcutEvent)syncShortcutTools(*msg);}};
    if(projectTabDragging_&&processProjectTabs(msg))return true;
    if(processDocumentPanes(msg))return true;
    if(CanvasReferenceController::process(*this,msg))return true;
    if(processQuickEyedropper(msg))return true;
    // The source toolbar is a sibling for column chrome layout, but belongs
    // to the legacy tileset command scope. Delete must never reach layer delete.
    if(tilesetPanel_&&msg->type()==ui::kKeyDownMessage&&currentDocument().layer().kind=="free-tile"){
      auto key=static_cast<ui::KeyMessage*>(msg);auto focus=ui::Manager::getDefault()->getFocus();
      if((focus==tilesetAdd_||focus==tilesetDelete_)&&(key->scancode()==ui::kKeyDel||key->scancode()==ui::kKeyBackspace)){if(pending_==Pending::None)tilesetPanel_->deleteSelection();return true;}
    }
    if(tilesetPanel_&&tilesetPanel_->handleCommand(msg))return true;
    if(brushLibraryPanel_&&brushLibraryPanel_->handleCommand(msg))return true;
    if(freeTileInstancesPanel_&&freeTileInstancesPanel_->handleCommand(msg))return true;
    if(routePointerShortcut(msg))return true;
    if(currentDocument().freeTilePlacementActive()&&processFreeTileInput(msg))return true;
    if(processViewRotation(msg))return true;
    if(currentDocument().hasSelectedGroups()&&msg->type()==ui::kMouseDownMessage){
      auto mouse=static_cast<ui::MouseMessage*>(msg);
      if(!mouse->middle()&&!spaceHeld_&&!currentTools().handTool&&!currentTools().zoomTool&&!currentTools().rotateTool&&canvasViewport().contains(mouse->position())&&canvasOwnsPointer(mouse->position()))return true;
    }
    if(processTextInput(msg))return true;
    if(processSliceInput(msg))return true;
    if(processMoveInput(msg))return true;
    const int shortcutResult=routeShortcutMessage(msg);
    if(shortcutResult==1)return true;
    if(shortcutResult==2)return ui::Widget::onProcessMessage(msg);
    if(msg->type()==ui::kKeyDownMessage){
      const auto key=static_cast<ui::KeyMessage*>(msg);
      if((key->ctrlPressed()||key->cmdPressed())&&!key->shiftPressed()&&!key->altPressed()&&key->scancode()==ui::kKeyF){
        if(!dynamic_cast<ui::Entry*>(ui::Manager::getDefault()->getFocus())&&!key->repeat()&&documentOpen_&&!homeOpen_&&pending_==Pending::None)menuCommands_.invoke("advancedMode");
        return true;
      }
    }
    if((!advancedActive()||!dynamic_cast<ui::MouseMessage*>(msg))&&processProjectTabs(msg))return true;

    if(processTimelineSelectionKeyboard(msg))return true;

    if(processAutoLinkKeyboard(msg))return true;

    observeScrollDragKey(msg);if(processScrollDrag(msg))return true;

    if(fullscreenShortcut(msg))return true;

    if(msg->type()==ui::kDragLeaveMessage){clearTimelineGifDrop();if(brushLibraryPanel_)brushLibraryPanel_->setExternalDrop(false);return true;}

    const auto delivery=std::dynamic_pointer_cast<NativeDocumentDelivery>(getProperty(NativeDocumentDelivery::name));
    const bool nativeDelivery=delivery&&delivery->message==msg;
    // Do not consume/dedupe an OS launch before the existing publication guard
    // allows it; a stroke/capture/modal must finish in its owning UI first.
    if(nativeDelivery&&(pending_!=Pending::None||scriptSaving_||currentDocument().strokeActive()||ui::Manager::getDefault()->getCapture()))return true;
    bool extensionDnd=false;if(!(nativeDelivery&&delivery->startup)&&(msg->type()==ui::kDragEnterMessage||msg->type()==ui::kDragMessage||msg->type()==ui::kDropMessage))if(auto bridge=nativeExtensionBridge(*this);bridge&&bridge->replaying!=msg&&bridge->accepts){auto data=static_cast<ui::DndMessage*>(msg)->event().dataProvider();if(data&&data->contains(os::DragDataItemType::Paths))for(const auto& path:data->getPaths())if(bridge->accepts(PatternBrushDropPaths::normalize(path))){extensionDnd=true;break;}}
    if(pending_==Pending::Saving&&!extensionDnd){if(msg->type()==ui::kMouseDownMessage&&static_cast<ui::MouseMessage*>(msg)->left()&&dialogClose_->isVisible()&&dialogClose_->bounds().contains(static_cast<ui::MouseMessage*>(msg)->position())){dismissSaveProgress();return true;}if(dynamic_cast<ui::MouseMessage*>(msg)||dynamic_cast<ui::KeyMessage*>(msg)||dynamic_cast<ui::DndMessage*>(msg))return true;}

    if(msg->type()==ui::kDragEnterMessage || msg->type()==ui::kDragMessage || msg->type()==ui::kDropMessage){
      auto& original=static_cast<ui::DndMessage*>(msg)->event();const bool drop=msg->type()==ui::kDropMessage;
      // Actual useAppDocumentIO installs packages before openPaths. Startup
      // is independent of extension custom-drop routing and drag destination.
      const auto openDocuments=[this,nativeDelivery](const std::vector<std::string>& paths){
        std::u32string failures;
        const auto openOne=[this,&failures](const std::string& path){
          openPath(std::filesystem::u8path(path));if(pending_!=Pending::OpenError)return pending_==Pending::None;
          if(!failures.empty())failures+=U"\n";failures+=unicodeText(path)+U"："+openError_;resolve(false);return false;
        };
        std::vector<std::string> documents;
        for(const auto& path:paths){auto ext=std::filesystem::u8path(path).extension().wstring();std::transform(ext.begin(),ext.end(),ext.begin(),[](wchar_t c){return std::towlower(c);});if(ext==L".msext")openOne(path);else documents.push_back(path);}
        image_sequence::Host host;host.open=openOne;host.add=[this](Document value){addProject(std::move(value));};
        host.error=[&failures](const std::string& error){if(!failures.empty())failures+=U"\n";failures+=unicodeText(error);};
        if(!documents.empty())openImageSequenceDocuments(font_,skin_,toolIcons_,display(),bounds(),palettePreferencePath().parent_path()/"image-sequence-v1.txt",documents,std::move(host),{},[this]{return pending_==Pending::None&&!currentDocument().strokeActive()&&!ui::Manager::getDefault()->getCapture();},preferencesLanguage(*this));
        if(!failures.empty()){showSaveError(std::runtime_error(utf8Text(failures)));errorTitle_=nativeDelivery?U"无法打开外部文件":U"无法打开拖入的文件";refresh();}
      };
      if(nativeDelivery&&delivery->startup){
        auto data=original.dataProvider();if(!data||!data->contains(os::DragDataItemType::Paths))return true;
        original.dropResult(os::DropOperation::Copy);original.acceptDrop(true);openDocuments(data->getPaths());return true;
      }
      // Legacy document-drop-service filters before useAppDocumentIO chooses
      // a destination. One cache and one clock serve every drop destination.
      class Paths final:public os::DragDataProvider{base::paths paths_;public:explicit Paths(base::paths paths):paths_(std::move(paths)){}base::paths getPaths()override{return paths_;}os::SurfaceRef getImage()override{return {};}std::string getUrl()override{return {};}bool contains(os::DragDataItemType type)override{return type==os::DragDataItemType::Paths;}};
      const auto extensions=nativeExtensionBridge(*this);const bool replay=extensions&&extensions->replaying==msg;
      std::unique_ptr<os::DragEvent> routed;
      if(auto data=original.dataProvider();data&&data->contains(os::DragDataItemType::Paths)){
        auto paths=replay?data->getPaths():extensions?extensions->fresh(data->getPaths(),static_cast<std::int64_t>(GetTickCount64()),false):PatternBrushDropPaths{}.fresh(data->getPaths(),0);
        if(drop&&!replay&&(pending_==Pending::None||extensionDnd)&&original.sourceSupports(os::DropOperation::Copy)&&!paths.empty()){
          paths=extensions?extensions->fresh(paths,static_cast<std::int64_t>(GetTickCount64()),true):brushLibraryDropPaths_.fresh(paths,static_cast<std::int64_t>(GetTickCount64()));
          if(paths.empty()){clearTimelineGifDrop();if(brushLibraryPanel_)brushLibraryPanel_->setExternalDrop(false);original.dropResult(os::DropOperation::Copy);original.acceptDrop(true);return true;}
        }
        routed=std::make_unique<os::DragEvent>(original.target(),original.supportedOperations(),original.position(),std::make_unique<Paths>(std::move(paths)));
      }
      auto& event=routed?*routed:original;
      struct DropResult{os::DragEvent& original;os::DragEvent& routed;~DropResult(){original.dropResult(routed.dropResult());original.acceptDrop(routed.acceptDrop());}} result{original,event};
      const auto claim=[&]{if(msg->type()==ui::kDragEnterMessage)static_cast<ui::DragEnterMessage*>(msg)->widget(this);if(msg->type()==ui::kDragMessage)static_cast<ui::DragMessage*>(msg)->widget(this);};
      if(!replay&&extensions&&extensions->route&&event.sourceSupports(os::DropOperation::Copy))if(auto data=event.dataProvider();data&&data->contains(os::DragDataItemType::Paths)){auto paths=data->getPaths();if(std::any_of(paths.begin(),paths.end(),[&](const auto& path){return extensions->accepts&&extensions->accepts(path);})){
       event.dropResult(os::DropOperation::Copy);claim();if(drop){clearTimelineGifDrop();if(brushLibraryPanel_)brushLibraryPanel_->setExternalDrop(false);event.acceptDrop(true);const auto position=event.position();extensions->route(std::move(paths),[this,weak=std::weak_ptr<NativeExtensionBridge>(extensions),position](auto remaining){if(auto live=weak.lock();live&&live->active&&nativeExtensionBridge(*this)==live)replayNativeExtensionDrop(*this,display()->nativeWindow(),position,std::move(remaining),live);});}return true;
      }}
      if(handleBrushLibraryDrop(event,drop)||handleTimelineGifDrag(event,drop)){claim();return true;}
      // Legacy useAppDocumentIO: paths not claimed by a resource panel or a
      // single-GIF timeline drop use legacy sequence detection or separate documents. Reuse openPath so
      // existing dirty sessions, duplicate project tabs and read errors retain
      // their normal lifecycle. Never replace the current document in-place.
      auto data=event.dataProvider();if(pending_==Pending::None&&data&&data->contains(os::DragDataItemType::Paths)){
        const auto paths=data->getPaths();
        if(!paths.empty()){
          if(!event.sourceSupports(os::DropOperation::Copy)){event.dropResult(os::DropOperation::None);claim();return true;}
          event.dropResult(os::DropOperation::Copy);claim();if(!drop)return true;
          clearTimelineGifDrop();event.acceptDrop(true);
          openDocuments(paths);
          return true;
        }
      }
    }

    if(msg->type()==ui::kKeyDownMessage || msg->type()==ui::kKeyUpMessage){

      brushFeedback_.brushPreviewShift_=ordinaryBrushTool()?moveModifierHeld("lineConnectionMode",*msg):msg->shiftPressed();cacheLineConstraint(*this,moveModifierHeld("constrainLineDirections",*msg));if(currentTools().liquifyTool)layoutToolOptions();if(!homeOpen_ && documentOpen_)invalidateRect(canvasViewport());

      brushFeedback_.modifierCtrl_=msg->ctrlPressed() || msg->cmdPressed();brushFeedback_.modifierAlt_=msg->altPressed();

      if(!moveModifierHeld("brushSizeAdjust",*msg)){if(brushFeedback_.modifierBrushSize_)finishModifierBrushSize();}

      syncShortcutTools(*msg);
      if(msg->type()==ui::kKeyDownMessage&&!brushFeedback_.modifierBrushSize_&&paletteMousePosition_&&pending_==Pending::None&&!homeOpen_&&documentOpen_&&!hasCapture()&&!currentDocument().active()&&!shapeDragging_&&!selectionDragging_&&!floatingDragging_&&!gradientDragging_&&!smoothDragging_&&!spaceHeld_&&modifierBrushSupported()&&moveModifierHeld("brushSizeAdjust",*msg)&&canvasOwnsPointer(*paletteMousePosition_)&&(currentDocument().layer().kind!="tilemap"||currentDocument().tilemapMode()!=tiles::Mode::Paint)&&(currentDocument().layer().kind!="free-tile"||!currentDocument().freeTilePaintMode())){brushFeedback_.modifierBrushSize_=ModifierBrushSize{*paletteMousePosition_,modifierBrushSize()};captureMouse();eyedropperHeld_=false;}
      updateNavigationCursor();

    }

    if(msg->type()==ui::kFocusLeaveMessage){if(drawingAnchorDragging_&&!static_cast<ui::FocusMessage*>(msg)->newFocus()){currentView().drawingAnchor=drawingAnchorDragBefore_;drawingAnchorDragging_=false;if(hasCapture())releaseMouse();}if((magicEraserDragging_||airbrushDragging_||smoothDragging_)&&!static_cast<ui::FocusMessage*>(msg)->newFocus())cancelStroke();if(!static_cast<ui::FocusMessage*>(msg)->newFocus()){usageStatistics_.flush();persistUsageStatistics();}panelScrollSpace_=false;finishModifierBrushSize();flushBrushSizePreferences();brushFeedback_.brushPreviewShift_=false;cacheLineConstraint(*this,false);brushFeedback_.modifierCtrl_=brushFeedback_.modifierAlt_=selectionShift_=selectionCtrl_=false;eyedropperHeld_=paletteSamplingHeld_=spaceHeld_=false;}

    const bool canvasPress=msg->type()==ui::kMouseDownMessage&&!hasCapture()&&canvasOwnsPointer(static_cast<ui::MouseMessage*>(msg)->position());
    if(!canvasPress&&processPaletteInput(msg))return true;

    if(pending_==Pending::PaletteLibrary&&msg->type()==ui::kMouseWheelMessage){auto mouse=static_cast<ui::MouseMessage*>(msg);if(dialogDisplayBounds().contains(mouse->position())){storedPaletteScrollPixels_+=mouse->wheelDelta().y*40*uiScale;layoutModal();invalidateRect(dialogDisplayBounds());return true;}}



    if(!canvasPress&&processTimelineInput(msg))return true;
    if(processLiquifyInput(msg))return true;

    if(replaceSampling_>=0){

      if(eyedropperGesture_.active() && !hasCapture()){finishReplaceSampling();}

      if(msg->type()==ui::kKeyDownMessage && static_cast<ui::KeyMessage*>(msg)->scancode()==ui::kKeyEsc){finishReplaceSampling();return true;}

      if(msg->type()==ui::kFocusLeaveMessage){finishReplaceSampling();return true;}

      if(msg->type()==ui::kMouseDownMessage || msg->type()==ui::kMouseMoveMessage || msg->type()==ui::kMouseUpMessage){auto mouse=static_cast<ui::MouseMessage*>(msg);const bool canvas=canvasViewport().contains(mouse->position()) && !dialogDisplayBounds().contains(mouse->position());

        if(eyedropperGesture_.active()){if(msg->type()==ui::kMouseMoveMessage && !(mouse->display()&&routeNativeCanvasColorSampling(mouse->screenPosition())) && canvas)sampleEyedropperAt(canvasPoint(mouse->position()),mouse->position());if(msg->type()==ui::kMouseUpMessage && (mouse->button()==strokeButton_ || mouse->button()==ui::kButtonNone)){publishNativeOperation(*this,"color.sampled",currentDocument().identity());finishEyedropper();}return true;}

        if(msg->type()==ui::kMouseDownMessage && canvas && (mouse->left() || mouse->right())){cancelReplacePreview();strokeButton_=mouse->button();eyedropperGesture_.begin(mouse->right(),false);captureMouse();beginCrossCanvasSampling();sampleEyedropperAt(canvasPoint(mouse->position()),mouse->position());updateNavigationCursor();return true;}

      }

    }

    if(processModalInput(msg))return true;

    if((homeOpen_ || !documentOpen_) && pending_==Pending::None){

      if(homeOpen_ && documentOpen_ && msg->type()==ui::kMouseDownMessage){const auto mouse=static_cast<ui::MouseMessage*>(msg);const auto rc=uiLogical(bounds());const auto l=workspaceLayout(rc);

        if(mouse->left() && uiPhysical(gfx::Rect(rc.x+Layout::edge,rc.y+Layout::documentY,documentTabWidth(l)-Layout::inset-11,Layout::projectTabHeight)).contains(mouse->position())){showHome(false);return true;}}

      if(homeOpen_ && msg->type()==ui::kMouseWheelMessage && homeAnnouncements_ && homeAnnouncements_->bounds().contains(static_cast<ui::MouseMessage*>(msg)->position())){homeAnnouncements_->scrollWheel(static_cast<ui::MouseMessage*>(msg)->wheelDelta().y);return true;}
      if(homeOpen_&&msg->type()==ui::kMouseWheelMessage&&recentPane_&&recentPane_->bounds().contains(static_cast<ui::MouseMessage*>(msg)->position()))return recentPane_->onProcessMessage(msg);
      if(homeOpen_ && msg->type()==ui::kMouseWheelMessage){homeScrollPixels_+=static_cast<ui::MouseMessage*>(msg)->wheelDelta().y*28*uiScale;layoutHome();invalidate();return true;}

      if(homeOpen_ && msg->type()==ui::kKeyDownMessage && static_cast<ui::KeyMessage*>(msg)->scancode()==ui::kKeyEsc && documentOpen_){showHome(false);return true;}

      if(msg->type()==ui::kKeyDownMessage){const auto key=static_cast<ui::KeyMessage*>(msg);if(key->ctrlPressed() && key->scancode()==ui::kKeyN){ask(Pending::New);return true;}if(key->ctrlPressed() && key->scancode()==ui::kKeyO){chooseProject();return true;}}

      return ui::Widget::onProcessMessage(msg);

    }

    if(previewPanel_ && previewPanel_->hasCapture() && (msg->type()==ui::kFocusLeaveMessage ||

       (msg->type()==ui::kKeyDownMessage && static_cast<ui::KeyMessage*>(msg)->scancode()==ui::kKeyEsc))) {

      previewPanel_->finishPointer();if(msg->type()==ui::kKeyDownMessage)return true;

    }

    if(msg->type()==ui::kKeyUpMessage)syncShortcutTools(*msg);

    

    if(navigation_.zoomDragging_ && !hasCapture())navigation_.zoomDragging_=false;

    if(navigation_.zoomDragging_ && (msg->type()==ui::kFocusLeaveMessage || (msg->type()==ui::kKeyDownMessage && static_cast<ui::KeyMessage*>(msg)->scancode()==ui::kKeyEsc))){finishZoomTool();if(msg->type()==ui::kKeyDownMessage)return true;}

    if((navigation_.zoomDragging_ || gradientDragging_) && (msg->type()==ui::kKeyDownMessage || msg->type()==ui::kKeyUpMessage)){

      const auto key=static_cast<ui::KeyMessage*>(msg);const auto code=key->scancode();

      if(code>=ui::kKeyLShift && code<=ui::kKeyCommand){ui::MouseMessage move(ui::kMouseMoveMessage,os::PointerType::Mouse,navigation_.zoomDragging_?navigation_.zoomButton_:strokeButton_,key->modifiers(),selectionPointerPosition_);onProcessMessage(&move);return true;}

    }

    if(navigation_.zoomDragging_ && msg->type()==ui::kKeyDownMessage)return true;

    if(symmetryDragging_ && !hasCapture())finishSymmetryDrag(true);

    if(eyedropperGesture_.active() && !hasCapture()){endNativeCanvasColorSampling(*this);eyedropperGesture_.finish();eyedropperLensSurface_.reset();invalidateRect(canvasViewport());}

    if(currentTools().selectionTool && (msg->type()==ui::kKeyDownMessage || msg->type()==ui::kKeyUpMessage)){selectionShift_=moveModifierHeld("addToSelection",*msg);selectionCtrl_=moveModifierHeld("copySelectionContent",*msg);layoutToolOptions();invalidateRect(canvasViewport());updateNavigationCursor();}

    if((selectionDragging_ || floatingDragging_) && (msg->type()==ui::kKeyDownMessage || msg->type()==ui::kKeyUpMessage)){const auto key=static_cast<ui::KeyMessage*>(msg);if(key->scancode()>=ui::kKeyLShift && key->scancode()<=ui::kKeyCommand){ui::MouseMessage move(ui::kMouseMoveMessage,os::PointerType::Mouse,selectionRight_?ui::kButtonRight:ui::kButtonLeft,key->modifiers(),selectionPointerPosition_);selectionSyntheticMove_=true;onProcessMessage(&move);selectionSyntheticMove_=false;return true;}}

    if(msg->type()==ui::kMouseLeaveMessage){selectionBrushPointer_.reset();invalidateRect(canvasViewport());}

    if(!canvasPress&&processSizeDrag(msg))return true;

    if(brushFeedback_.modifierBrushSize_ && !hasCapture())finishModifierBrushSize();

    // Legacy cancelPendingGradientEdit restores the edit snapshot, retaining confirmation.
    const auto restorePendingGradientPointer=[&]{
      if(!gradientPending_ || !currentDocument().gradientActive())return false;
      if(gradientDragging_){
        if(gradientHandle_<0)return false;
        gradientSpec_=gradientHandleBefore_;gradientDragging_=false;gradientHandle_=-1;
        gradientRequest_=true;if(hasCapture())releaseMouse();gradientTick();refresh();
      }
      return true;
    };

    auto aboutFocusTarget=msg->type()==ui::kFocusLeaveMessage?static_cast<ui::FocusMessage*>(msg)->newFocus():nullptr;
    // LAF queues editor -> null before focusing the new popup; real loss leaves current focus null.
    if(msg->type()==ui::kFocusLeaveMessage && !aboutFocusTarget && aboutDialogForFocus_)aboutFocusTarget=ui::Manager::getDefault()->getFocus();
    const bool enteringAbout=aboutDialogForFocus_ && aboutFocusTarget && (aboutFocusTarget==aboutDialogForFocus_ || aboutFocusTarget->hasAncestor(aboutDialogForFocus_));
    auto stopsFocus=msg->type()==ui::kFocusLeaveMessage?static_cast<ui::FocusMessage*>(msg)->newFocus():nullptr;
    if(msg->type()==ui::kFocusLeaveMessage && !stopsFocus && gradientStopsFocusOwner_)stopsFocus=ui::Manager::getDefault()->getFocus();
    const auto inOwner=[&](ui::Widget* owner){return owner&&stopsFocus&&(stopsFocus==owner||stopsFocus->hasAncestor(owner));};
    // Owned native color windows preserve the pending gradient during focus transfer.
    const bool enteringGradientStops=gradientStopsFocusOwner_&&(inOwner(gradientStopsFocusOwner_)||inOwner(gradientStopsColorFocusOwner_)||inOwner(this));
    if(msg->type()==ui::kFocusLeaveMessage && !enteringAbout && !enteringGradientStops && !gradientIoDialogOpen_) {

      if(symmetryDragging_)finishSymmetryDrag(true);eyedropperHeld_=false;paletteSamplingHeld_=false;if(eyedropperGesture_.active())finishEyedropper();spaceHeld_=false;if(drawingAnchorDragging_){currentView().drawingAnchor=drawingAnchorDragBefore_;drawingAnchorDragging_=false;if(hasCapture())releaseMouse();}if(selectionPivotDragging_){currentView().pivot=selectionPivotStart_;selectionPivotDragging_=false;if(hasCapture())releaseMouse();}if(selectionDragging_ || floatingDragging_)endSelectionGesture(true);// Owned free-tile property dialogs keep previews until their normal close.
      // A released confirmation gradient is not an in-progress pointer stroke.
      // Legacy keeps it registered through menu/window focus changes until a choice/context invalidates it.
      // Playback is not a pointer gesture. A queued focus transfer from the
      // canvas to its Play button must not cancel the playback just started.
      // The dialog owns its draft across focus changes and canvas navigation.
      const bool dialogTextDraft=hasProperty("moonsprite.text-dialog-open")&&currentDocument().textDraftActive();
      const bool hasGesture=hasCapture()||(currentDocument().active()&&!dialogTextDraft)||
        currentTools().temporaryBrushCapture||navigation_.pan_.active||sliceDrag_||moveDragging_||
        liquifyDragging_||smoothDragging_||airbrushDragging_||magicEraserDragging_||
        shapeDragging_||shapeRequest_||gradientDragging_||gradientPending_||gradientRequest_||fillDragging_||
        !curveControls_.empty()||!shapeSpec_.polygonPath.empty();
      if(hasGesture&&!restorePendingGradientPointer()&&!currentDocument().freeTileInstancePropertiesActive()&&!currentDocument().freeTileSourcePropertiesActive()&&!currentDocument().colorAdjustmentActive())cancelStroke();
      updateNavigationCursor();

    }

    if(drawingAnchorDragging_&&!hasCapture()){currentView().drawingAnchor=drawingAnchorDragBefore_;drawingAnchorDragging_=false;invalidateRect(canvasViewport());}
    if(gradientDragging_ && !hasCapture() && !restorePendingGradientPointer())cancelStroke();if((magicEraserDragging_ || fillDragging_ || (shapeDragging_&&currentTools().shapeKind!=ShapeKind::Polygon&&!(currentTools().shapeKind==ShapeKind::Curve&&!curveEndpoint_))) && !hasCapture())cancelStroke();

    if(navigation_.pan_.active && !hasCapture()) finishPan(true);

    if(msg->type()==ui::kSetCursorMessage) {
      // This widget consumes the end-of-OS-batch message before Manager sees
      // it. Present captured pan/rotation in this frame, not the timer's next.
      NativePointerFrame::flush(*this);flushPanelGeometry();
      updateNavigationCursor();return true;
    }

    if(msg->type()==ui::kKeyUpMessage && !spaceHeld_ && marqueeSpaceTarget_) {

      if(marqueeSpaceTarget_){const auto last=*marqueeTarget_,first=*marqueeSpaceTarget_;selectionStart_.x+=int(std::round(last.x-first.x));selectionStart_.y+=int(std::round(last.y-first.y));if(marqueeSpaceHadResize_){marqueeResizeStart_=last;marqueePointerStart_={double(selectionLast_.x),double(selectionLast_.y)};}marqueeSpaceTarget_.reset();invalidateRect(canvasViewport());}spaceHeld_=false;updateNavigationCursor();return true;

    }

    if(drawingAnchorDragging_&&msg->type()==ui::kKeyDownMessage&&static_cast<ui::KeyMessage*>(msg)->scancode()==ui::kKeyEsc){currentView().drawingAnchor=drawingAnchorDragBefore_;drawingAnchorDragging_=false;if(hasCapture())releaseMouse();invalidateRect(canvasViewport());return true;}
    if(selectionPivotDragging_ && msg->type()==ui::kKeyDownMessage && static_cast<ui::KeyMessage*>(msg)->scancode()==ui::kKeyEsc){currentView().pivot=selectionPivotStart_;selectionPivotDragging_=false;if(hasCapture())releaseMouse();invalidateRect(canvasViewport());return true;}

    if(shapeDragging_ && currentTools().shapeKind!=ShapeKind::Polygon && currentTools().shapeKind!=ShapeKind::Freeform && currentTools().shapeKind!=ShapeKind::Curve && (msg->type()==ui::kKeyDownMessage || msg->type()==ui::kKeyUpMessage)){const auto key=static_cast<ui::KeyMessage*>(msg);const auto code=key->scancode();if(code>=ui::kKeyLShift && code<=ui::kKeyCommand){if(currentTools().shapeKind==ShapeKind::Line){const auto line=resolveBrushLine(isoShapeVertex_,{int(shapePointer_.x),int(shapePointer_.y)},key->shiftPressed());shapeSpec_.start={double(line.first.x),double(line.first.y)};shapeSpec_.end={double(line.second.x),double(line.second.y)};}else shapeGeometry_.update(shapeSpec_,shapePointer_,key->shiftPressed(),bool(shapeDrawingAnchor_)||key->ctrlPressed() || key->cmdPressed(),key->altPressed(),currentTools().shapeRatio?currentTools().shapeRatioWidth/currentTools().shapeRatioHeight:0);shapeRequest_=true;shapeTick();return true;}}

    if(msg->type()==ui::kKeyDownMessage) {

      auto key=static_cast<ui::KeyMessage*>(msg);

      if(brushFeedback_.modifierBrushSize_ && key->scancode()==ui::kKeyEsc){finishModifierBrushSize();return true;}

      if(symmetryDragging_){if(key->scancode()==ui::kKeyEsc)finishSymmetryDrag(true);return true;}

      if(pending_!=Pending::None) { if(key->scancode()==ui::kKeyEsc) resolve(false); return false; }

      if(paletteSamplingHeld_)return true;

      if(eyedropperGesture_.active()){if(key->scancode()==ui::kKeyEsc)finishEyedropper();return true;}

      if(eyedropperHeld_)return true;

      if(moveModifierHeld("tool.hand.quick",*key) && !marqueeDrawingAnchor_ && selectionDragging_ && !selectionBoxDragging_ && currentTools().selectionKind<=1 && marqueeTarget_){if(!marqueeSpaceTarget_){marqueeSpaceTarget_=marqueeTarget_;marqueeSpacePointer_={double(selectionLast_.x),double(selectionLast_.y)};marqueeSpaceHadResize_=bool(marqueeResizeStart_);}return true;}

      if(spaceHeld_ && !dynamic_cast<ui::Entry*>(ui::Manager::getDefault()->getFocus())) {updateNavigationCursor();return true;}

      if(navigation_.pan_.active) {

        if(key->scancode()==ui::kKeyEsc) finishPan(true);

        return true;

      }

      if((key->ctrlPressed() || key->cmdPressed()) && !key->shiftPressed() && !key->altPressed() && key->scancode()==ui::kKeyH && !dynamic_cast<PixelEntry*>(ui::Manager::getDefault()->getFocus())){if(!key->repeat()){toggleSelectionOutline();refresh();}return true;}

      if(!key->ctrlPressed() && !key->cmdPressed() && !key->altPressed() && !dynamic_cast<ui::Entry*>(ui::Manager::getDefault()->getFocus()) && columnShown(2) && currentDocument().timeline().state().frames.size()>1){const auto code=key->scancode();if(code==ui::kKeyComma || code==ui::kKeyStop){keyboardStepFrame(code==ui::kKeyComma?-1:1);return true;}}

      if(paletteFocused_ && !dynamic_cast<ui::Entry*>(ui::Manager::getDefault()->getFocus()) && (key->scancode()==ui::kKeyDel || key->scancode()==ui::kKeyBackspace)) {

        const auto ids=currentDocument().palette().selected;currentDocument().deletePaletteColors(ids);refresh();return true;

      }

      // Legacy useCanvasInteractionCancel runs in capture phase before App's
      // shouldExitPatternBrushOnEscape/exitPatternBrush. Roll back the gesture
      // before clearing its selected brush; inactive pencil profiles survive.
      const bool pencilPattern=(ordinaryBrushTool()&&!currentTools().eraser&&!currentTools().rotateTool&&!currentTools().magicEraserTool);
      const bool bucketPattern=currentTools().fillTool&&!currentTools().gradientTool;
      if(key->scancode()==ui::kKeyEsc && (currentTools().temporaryBrushCapture || (currentTools().pencilImageBrush&&(pencilPattern||bucketPattern)))){
        if(selectionDragging_||floatingDragging_)endSelectionGesture(true);
        cancelStroke();exitTemporaryBrushCapture();saveBrushPreferences();refresh();return true;
      }

      if(shapeDragging_){if(key->scancode()==ui::kKeyEsc)cancelStroke();else if(currentTools().shapeKind==ShapeKind::Polygon&&key->scancode()==ui::kKeyEnter)finishPolygonShape();else if(currentTools().shapeKind==ShapeKind::Curve&&key->scancode()==ui::kKeyEnter)finishCurveShape();return true;}

      if(gradientDragging_ || gradientPending_){if(key->scancode()==ui::kKeyEsc){if(gradientDragging_ && gradientPending_ && gradientHandle_>=0){gradientSpec_=gradientHandleBefore_;gradientDragging_=false;gradientHandle_=-1;gradientRequest_=true;if(hasCapture())releaseMouse();gradientTick();refresh();}else cancelGradientGesture();}else if(key->scancode()==ui::kKeyEnter)applyGradientGesture();return true;}

      if(magicEraserDragging_){if(key->scancode()==ui::kKeyEsc)cancelStroke();return true;}
      if(fillDragging_){if(key->scancode()==ui::kKeyEsc)cancelStroke();return true;}

      if(selectionDragging_ || floatingDragging_){if(key->scancode()==ui::kKeyEsc || ((key->ctrlPressed() || key->cmdPressed()) && key->scancode()==ui::kKeyD))endSelectionGesture(true);else if(polygonPending_ && (key->ctrlPressed() || key->cmdPressed()) && (key->scancode()==ui::kKeyZ || key->scancode()==ui::kKeyY))polygonStep(key->scancode()==ui::kKeyY || key->shiftPressed());else if(key->scancode()==ui::kKeyEnter && polygonPending_)endSelectionGesture(false);else if(key->scancode()==ui::kKeyEnter && currentTools().selectionKind==4){if(hasCapture())releaseMouse();if(wand_.release())endSelectionGesture(false);else wandTick();}return true;}

      if((ordinaryBrushTool() || (currentTools().selectionTool && currentTools().selectionKind==5) || currentTools().shapeTool) && !paletteFocused_ && !key->altPressed() && !key->shiftPressed() && !dynamic_cast<ui::Entry*>(ui::Manager::getDefault()->getFocus())){

        if((key->ctrlPressed() || key->cmdPressed()) && key->scancode()>=ui::kKey1 && key->scancode()<=ui::kKey3){if(!key->repeat()){currentTools().brushProfiles[currentTools().eraser?1:0].shape=BrushShape(key->scancode()-ui::kKey1);if(currentTools().pencilImageBrush){currentTools().pencilImageBrushId.clear();currentTools().pencilImageBrush.reset();}saveBrushPreferences();refresh();}return true;}

        if(!key->ctrlPressed() && !key->cmdPressed() && (key->scancode()==ui::kKeyOpenbrace || key->scancode()==ui::kKeyClosebrace)){if(modifierBrushSupported()||currentTools().shapeTool)setModifierBrushSize(modifierBrushSize()+(key->scancode()==ui::kKeyClosebrace?1:-1));return true;}

      }

      // Legacy text-tool arrows take priority even when the layer list has focus.
      if(currentTools().textTool && currentDocument().layer().kind=="text" && !currentDocument().hasSelectedGroups() && !shortcutInputBlocked() && !hasCapture() && !historyGestureBusy() && !key->ctrlPressed() && !key->cmdPressed() && !key->altPressed()){
        int dx=0,dy=0;if(key->scancode()==ui::kKeyLeft)dx=-1;else if(key->scancode()==ui::kKeyRight)dx=1;else if(key->scancode()==ui::kKeyUp)dy=-1;else if(key->scancode()==ui::kKeyDown)dy=1;
        if(dx||dy){if(currentDocument().nudgeTextLayer(dx,dy)){currentPlayback().playing=false;refresh();}return true;}
      }

      if(currentDocument().selection() && !paletteFocused_ && !key->ctrlPressed() && !key->cmdPressed() && !key->altPressed()){

        int dx=0,dy=0;if(key->scancode()==ui::kKeyLeft)dx=-1;else if(key->scancode()==ui::kKeyRight)dx=1;else if(key->scancode()==ui::kKeyUp)dy=-1;else if(key->scancode()==ui::kKeyDown)dy=1;

        if(dx || dy){
          const bool paintCells=currentDocument().layer().kind=="tilemap"&&currentDocument().activeMaskId().empty()&&currentDocument().tilemapMode()==tiles::Mode::Paint&&!currentView().freeTransform&&!currentDocument().floating();
          if(currentView().freeTransform&&currentDocument().activeMaskId().empty()&&!currentDocument().floating()&&currentDocument().layer().kind=="tilemap"&&currentDocument().tilemapMode()==tiles::Mode::Paint&&!currentDocument().beginSelectionContentMove(false,currentView().frameSelection))return true;
          if(paintCells){const auto resolved=currentDocument().timeline().resolveSurface(currentDocument().cel().id);if(!resolved.source||!resolved.source->tilemap)return true;dx*=resolved.source->tilemap->tileWidth;dy*=resolved.source->tilemap->tileHeight;}
          if(currentDocument().nudgeSelectionContent(dx,dy,currentView().frameSelection)){currentPlayback().playing=false;hideTimelineSelectionGuides();refresh();}return true;}

      }

      if(celNavigationKey(key->scancode()) && !key->ctrlPressed() && !key->cmdPressed() && !key->shiftPressed() && !key->altPressed() && !celNavigationBlocked()){pressCelNavigation(key->scancode(),std::chrono::steady_clock::now());return true;}

      if(key->scancode()==ui::kKeyEnter && !dynamic_cast<ui::Entry*>(ui::Manager::getDefault()->getFocus())){

        if(currentDocument().selection()){currentDocument().commitFloatingPaste();if(currentDocument().selection())currentDocument().commitSelection(currentDocument().selection(),{});refresh();return true;}

        auto focus=ui::Manager::getDefault()->getFocus();if(!key->repeat() && !key->ctrlPressed() && !key->cmdPressed() && !key->shiftPressed() && !key->altPressed() && columnShown(2) && currentDocument().timeline().state().frames.size()>1 && !dynamic_cast<ui::Button*>(focus) && !celNavigationBlocked()){togglePlayback();return true;}

      }

      if((key->ctrlPressed() || key->cmdPressed()) && !key->shiftPressed() && !key->altPressed() && key->scancode()==ui::kKeyI){chooseSheetSource();return true;}

      if((key->ctrlPressed() || key->cmdPressed()) && !key->shiftPressed() && !key->altPressed() && key->scancode()==ui::kKeyQuote && !dynamic_cast<ui::Entry*>(ui::Manager::getDefault()->getFocus())){if(!key->repeat())menuCommands_.invoke("toggleCustomGrid");return true;}

      if((key->ctrlPressed() || key->cmdPressed()) && !key->shiftPressed() && !key->altPressed() && key->scancode()==ui::kKeyE){openDocumentExport();return true;}

      if(key->shiftPressed() && !key->ctrlPressed() && !key->cmdPressed() && !key->altPressed() && key->scancode()==ui::kKeyR && !paletteFocused_){openReplaceColor();return true;}

      if((key->ctrlPressed() || key->cmdPressed()) && !key->shiftPressed() && !key->altPressed() && key->scancode()==ui::kKeyM && !paletteFocused_){openColorAdjustment(ColorAdjustmentKind::Curves);return true;}

      if((key->ctrlPressed() || key->cmdPressed()) && !key->shiftPressed() && !key->altPressed() && key->scancode()==ui::kKeyU && !paletteFocused_){openColorAdjustment(ColorAdjustmentKind::HueSaturation);return true;}

      if((key->ctrlPressed() || key->cmdPressed()) && !key->shiftPressed() && !key->altPressed() && key->scancode()==ui::kKeyT && !paletteFocused_){beginLayerTransform();return true;}

      if(key->shiftPressed() && !key->ctrlPressed() && !key->cmdPressed() && !key->altPressed() && (key->scancode()==ui::kKeyH || key->scancode()==ui::kKeyV) && !dynamic_cast<PixelEntry*>(ui::Manager::getDefault()->getFocus())){if(!key->repeat())menuCommands_.invoke(key->scancode()==ui::kKeyH?"flipHorizontal":"flipVertical");return true;}

      // Legacy Ctrl+D resolves pixel deselect first, then explicit Cel copy.

      if((key->ctrlPressed() || key->cmdPressed()) && !key->shiftPressed() && !key->altPressed() && key->scancode()==ui::kKeyD && !paletteFocused_ && !dynamic_cast<ui::Entry*>(ui::Manager::getDefault()->getFocus())){if(currentDocument().selection()){if(!key->repeat()){currentDocument().deselectPixels();selectionPropertiesActive_=false;currentView().freeTransform=false;currentView().pivot.reset();currentView().pivotMask.reset();refresh();}return true;}if(!currentDocument().timelineSelection().cels.empty()){if(!key->repeat())copyTimelineCels();return true;}}

      if((key->ctrlPressed()||key->cmdPressed())&&!key->altPressed()&&!dynamic_cast<ui::Entry*>(ui::Manager::getDefault()->getFocus())){if(key->scancode()==ui::kKeyC){if(key->shiftPressed())copyMergedPixels();else copyEditorClipboard();return true;}if(key->scancode()==ui::kKeyX&&!key->shiftPressed()){copyEditorClipboard(true);return true;}if(key->scancode()==ui::kKeyV&&!key->shiftPressed()){pasteEditorClipboard();return true;}if(!paletteFocused_&&!currentView().frameSelection){if(key->scancode()==ui::kKeyA&&!key->shiftPressed()){selectAllPixels();return true;}if(key->shiftPressed()&&key->scancode()==ui::kKeyI){currentDocument().invertPixels();refresh();return true;}}}

      if(!key->altPressed() && !key->ctrlPressed() && !key->cmdPressed() && !paletteFocused_ && !dynamic_cast<ui::Entry*>(ui::Manager::getDefault()->getFocus())){if(key->scancode()==ui::kKeyZ && !key->shiftPressed() && !dynamic_cast<PixelEntry*>(ui::Manager::getDefault()->getFocus())){useZoomTool();return true;}if(key->scancode()==ui::kKeyI && !key->shiftPressed() && !dynamic_cast<PixelEntry*>(ui::Manager::getDefault()->getFocus())){useEyedropperTool();return true;}if(key->scancode()==ui::kKeyU && !key->shiftPressed()){useShapeTool(currentTools().shapeToolKind);return true;}if(key->scancode()==ui::kKeyG){if(key->shiftPressed())useGradientTool();else useFillTool();return true;}if(key->scancode()==ui::kKeyM){useSelectionTool(key->shiftPressed()?1:0);return true;}if(key->scancode()==ui::kKeyQ){useSelectionTool(key->shiftPressed()?3:2);return true;}if(key->scancode()==ui::kKeyW && !key->shiftPressed()){useSelectionTool(4);return true;}}

      if(key->altPressed() && !key->ctrlPressed() && !key->cmdPressed() && !key->shiftPressed() && key->scancode()==ui::kKeyC && !dynamic_cast<ui::Entry*>(ui::Manager::getDefault()->getFocus())){if(!key->repeat() && columnShown(2))deleteTimelineItems();return true;}

      if(key->altPressed() && !key->ctrlPressed() && !key->cmdPressed() && !key->shiftPressed() && !dynamic_cast<ui::Entry*>(ui::Manager::getDefault()->getFocus())){const auto code=key->scancode();if(code==ui::kKeyM || code==ui::kKeyN || code==ui::kKeyB){if(!key->repeat() && columnShown(2)){if(code==ui::kKeyM){currentPlayback().playing=false;currentDocument().addLinkedFrame(currentView().frameSelection);refresh();}else frameAction(code==ui::kKeyN?1:0);}return true;}}

      if((key->ctrlPressed() || key->cmdPressed()) && !key->shiftPressed() && !dynamic_cast<ui::Entry*>(ui::Manager::getDefault()->getFocus())){

        if(key->scancode()==ui::kKeyI && key->altPressed()){if(!key->repeat())openImageResize();return true;}

        if(!key->altPressed() && key->scancode()==ui::kKeyB){if(!key->repeat()){if(currentDocument().selection())menuCommands_.invoke("createBrushFromSelection");else beginTemporaryBrushCapture();}return true;}

        if(!key->altPressed() && key->scancode()==ui::kKeyW){if(!key->repeat())ask(Pending::CloseDocument);return true;}

      }

      switch(key->scancode()) {

        case ui::kKeyC: if(!key->ctrlPressed()&&!key->cmdPressed()&&!key->altPressed()&&!key->shiftPressed()&&!dynamic_cast<ui::Entry*>(ui::Manager::getDefault()->getFocus())){if(!key->repeat())menuCommands_.invoke("canvasResize");return true;}break;

        case ui::kKeyH: if(key->ctrlPressed() || key->cmdPressed() || key->altPressed() || key->shiftPressed() || dynamic_cast<ui::Entry*>(ui::Manager::getDefault()->getFocus()))break;cancelStroke();currentTools().textTool=false;currentTools().moveTool=false;currentTools().shapeTool=false;currentTools().eyedropperTool=false;currentTools().zoomTool=false;currentTools().gradientTool=false;currentTools().fillTool=false;currentTools().handTool=true;updateNavigationCursor();refresh();return true;

        case ui::kKeyTab: if(!key->ctrlPressed()){layersPanelOpen_=!layersPanelOpen_;if(layersPanelOpen_)docking_.select(2);refresh();saveWorkspaceSizes();return true;}break;

        case ui::kKeyF: if(!key->ctrlPressed() && !key->cmdPressed() && !key->shiftPressed() && !key->altPressed() && !dynamic_cast<PixelEntry*>(ui::Manager::getDefault()->getFocus())){if(!key->repeat())menuCommands_.invoke("fillForeground");return true;}break;

        case ui::kKeyEsc: currentPlayback().playing=false;if(currentDocument().floating())currentDocument().cancelFloatingPaste();cancelStroke();refresh();return true;

        case ui::kKeyB: if(key->ctrlPressed() || key->cmdPressed() || key->altPressed() || key->shiftPressed() || dynamic_cast<ui::Entry*>(ui::Manager::getDefault()->getFocus()))break;currentDocument().commitFloatingPaste();cancelStroke();currentTools().textTool=false;currentTools().moveTool=false; currentTools().selectionTool=false;currentTools().shapeTool=false;currentTools().eyedropperTool=false;currentTools().zoomTool=false;currentTools().gradientTool=false;currentTools().fillTool=false;currentTools().handTool=false; currentTools().eraser=false; updateNavigationCursor();refresh(); return true;

        case ui::kKeyE: if(key->ctrlPressed() || key->cmdPressed() || key->altPressed() || key->shiftPressed() || dynamic_cast<ui::Entry*>(ui::Manager::getDefault()->getFocus()))break;currentDocument().commitFloatingPaste();cancelStroke();currentTools().textTool=false;currentTools().moveTool=false; currentTools().selectionTool=false;currentTools().shapeTool=false;currentTools().eyedropperTool=false;currentTools().zoomTool=false;currentTools().gradientTool=false;currentTools().fillTool=false;currentTools().handTool=false; currentTools().eraser=true; updateNavigationCursor();refresh(); return true;

        case ui::kKeyZ: if((key->ctrlPressed() || key->cmdPressed()) && !key->altPressed()) { runShortcutCommand(key->shiftPressed()?"redo":"undo"); return true; } break;

        case ui::kKeyY: if((key->ctrlPressed() || key->cmdPressed()) && !key->altPressed() && !key->shiftPressed()) {runShortcutCommand("redo");return true;} break;

        case ui::kKeyS: if((key->ctrlPressed() || key->cmdPressed()) && !key->altPressed()) {saveProject(key->shiftPressed());return true;} break;

        case ui::kKeyO: if((key->ctrlPressed() || key->cmdPressed()) && !key->altPressed() && !key->shiftPressed()) {cancelStroke();chooseProject();return true;} break;

        case ui::kKeyDel: case ui::kKeyBackspace:

          if(!dynamic_cast<ui::Entry*>(ui::Manager::getDefault()->getFocus())){deleteWorkspaceContent(true);return true;}break;

        case ui::kKeyN: if(!key->altPressed() && !key->cmdPressed() && !dynamic_cast<ui::Entry*>(ui::Manager::getDefault()->getFocus())){if(key->shiftPressed() && !key->ctrlPressed()){cancelStroke();createLayer();return true;}if(key->ctrlPressed() && !key->shiftPressed()){ask(Pending::New);return true;}}break;

        default: break;

      }

    }

    if(shapeDragging_&&currentTools().shapeKind==ShapeKind::Polygon&&msg->type()==ui::kDoubleClickMessage&&static_cast<ui::MouseMessage*>(msg)->left()&&shapeSpec_.polygonPath.size()>=3){finishPolygonShape();return true;}
    if(polygonPending_ && msg->type()==ui::kDoubleClickMessage){if(static_cast<ui::MouseMessage*>(msg)->left() && selectionPath_.size()>=3)endSelectionGesture(false);return true;}

    if(pending_==Pending::None && msg->type()==ui::kDoubleClickMessage &&

      columnShown(0) && paletteViewportBounds().contains(static_cast<ui::MouseMessage*>(msg)->position())&&(!paletteManual_||static_cast<ui::MouseMessage*>(msg)->left())) {

      cancelStroke();if(paletteManual_)addManualPaletteColor(paletteSlotAt(static_cast<ui::MouseMessage*>(msg)->position()));else try{currentDocument().addPaletteColor(ink_,paletteLocked_);}catch(const std::length_error&){status_=U"颜色编号超出当前支持范围";}paletteFocused_=true;refresh();return true;

    }

    if(pending_==Pending::None && msg->type()==ui::kMouseDownMessage && static_cast<ui::MouseMessage*>(msg)->right()) {

      const auto point=static_cast<ui::MouseMessage*>(msg)->position();const auto rc=uiLogical(bounds());const auto l=workspaceLayout(rc);

      if(columnShown(0) && uiPhysical(gfx::Rect(rc.x+l.rightX,rc.y+l.tabY,l.right,Layout::tabHeight)).contains(point)){showColumnContextMenu(Column::Palette);return true;}

      if(columnShown(1) && uiPhysical(gfx::Rect(rc.x+l.rightX,rc.y+l.split,l.right,Layout::tabHeight)).contains(point)){showColumnContextMenu(Column::Color);return true;}

      if(columnShown(2) && toDisplay(gfx::Rect(rc.x+l.workX,rc.y+l.layerTop,l.workW,16)).contains(point)){showColumnContextMenu(Column::Layers);return true;}

    }

    if(pending_==Pending::None && msg->type()==ui::kMouseDownMessage && !currentDocument().active()) {

      const auto mouse=static_cast<ui::MouseMessage*>(msg);

      if(brushRange_) brushRange_->setVisible(false);

      if(columnShown(0) && paletteViewportBounds().contains(mouse->position())) {currentDocument().clearPaletteSelection();paletteFocused_=true;paletteFocusedSlot_=paletteSlotAt(mouse->position());refresh();}

      else {
        const bool hadFocus=paletteFocused_||paletteFocusedSlot_.has_value();
        paletteFocused_=false;paletteFocusedSlot_.reset();
        bool cleared=false;
        if(!currentDocument().palette().selected.empty()){const int column=widgetColumn(frontWidgetAt(mouse->position()));if(column!=1&&(column<4||column>7)){currentDocument().clearPaletteSelection();cleared=true;}}
        if(hadFocus||cleared)refresh();
      }

    }

    if(pending_==Pending::None && columnShown(2) && msg->type()==ui::kMouseDownMessage && static_cast<ui::MouseMessage*>(msg)->right()) {

      const auto mouse=static_cast<ui::MouseMessage*>(msg);const auto rc=uiLogical(bounds());const auto l=columnLayout(rc,2);

      if(uiPhysical(gfx::Rect(rc.x+l.workX,rc.y+l.layerTop,l.workW,l.bottom-l.layerTop)).contains(mouse->position())){

        const auto point=mouse->position();const int row=(point.y/uiScale-rc.y-l.layerTop-timelineRowsOffset())/timelineRowHeight()+currentView().layers;

        if(point.y/uiScale>=rc.y+l.layerTop+timelineRowsOffset() && point.x/uiScale>=rc.x+l.workX+5 && point.x/uiScale<rc.x+l.workX+5+timelineLabelWidth() && row>=0 && row<int(currentDocument().timeline().state().layers.size())){prepareLayerContext(currentDocument().timeline().state().layers[row].id);showLayerContextMenu(1);}else showLayerContextMenu(0);

        return true;

      }

    }

    if(pending_==Pending::None&&msg->type()==ui::kDoubleClickMessage&&currentTools().selectionTool&&currentTools().selectionKind==0&&!currentView().freeTransform&&!spaceHeld_&&!currentTools().handTool&&!currentTools().eyedropperTool&&!eyedropperHeld_){auto mouse=static_cast<ui::MouseMessage*>(msg);if(mouse->left()&&canvasOwnsPointer(mouse->position())&&canvasViewport().contains(mouse->position())){if(selectionDragging_||floatingDragging_)return true;ui::MouseMessage down(ui::kMouseDownMessage,mouse->pointerType(),mouse->button(),mouse->modifiers(),mouse->position());quickSelectionExplicitDouble_=true;const bool handled=onProcessMessage(&down);quickSelectionExplicitDouble_=false;return handled;}}

    if(msg->type()==ui::kMouseWheelMessage && columnShown(2) && (pending_==Pending::None || (pending_==Pending::LayerOpacity && !dialogDisplayBounds().contains(static_cast<ui::MouseMessage*>(msg)->position())))) {

      const auto mouse=static_cast<ui::MouseMessage*>(msg);const auto rc=uiLogical(bounds());const auto l=columnLayout(rc,2);

      const auto delta=mouse->wheelDelta();

      if((mouse->ctrlPressed() || mouse->cmdPressed()) && toDisplay(gfx::Rect(l.workX,l.layerTop,l.workW,l.bottom-l.layerTop)).contains(mouse->position())){const int primary=std::abs(delta.x)>std::abs(delta.y)?delta.x:delta.y;if(primary)setTimelineDensity(timelineDensity_+(primary<0?1:-1)*(mouse->altPressed()?3:1));return true;}

      if(toDisplay(gfx::Rect(l.workX,l.layerTop+timelineHeaderOffset(),l.workW,l.bottom-l.layerTop-timelineHeaderOffset())).contains(mouse->position())){

        const auto m=timelineScrollMetrics(l);const int step=(mouse->shiftPressed() || delta.x?timelineFrameWidth():timelineRowHeight())*uiScale;

        if(mouse->shiftPressed() || delta.x){const int direction=delta.x?delta.x:delta.y;const int offset=std::clamp(currentView().frames*step+currentView().frameRemainder+(direction>0?-step:direction<0?step:0)*(mouse->altPressed()?5:1),0,std::max(0,m.contentWidth-m.width));currentView().frames=offset/step;currentView().frameRemainder=offset%step;}

        else {const int offset=std::clamp(currentView().layers*step+currentView().layerRemainder+(delta.y>0?step:delta.y<0?-step:0)*(mouse->altPressed()?5:1),0,std::max(0,m.contentHeight-m.height));currentView().layers=offset/step;currentView().layerRemainder=offset%step;}

        layoutLayers();invalidateTimelineGrid();return true;

      }

    }

    if(pending_==Pending::None && msg->type()==ui::kMouseWheelMessage) {

      const auto mouse=static_cast<ui::MouseMessage*>(msg);

      // A number field owns the wheel gesture even inside the tool row. This
      // keeps focus/selection visible while changing the value.
      if(!mouse->ctrlPressed()&&!mouse->cmdPressed()&&mouse->wheelDelta().y){
        for(auto child:children()){
          if(!child->bounds().contains(mouse->position())||!child->isVisible()||!child->isEnabled())continue;
          auto entry=dynamic_cast<PixelEntry*>(child);
          if(!entry||entry->isReadOnly()||(!entry->numeric&&!entry->wheel))continue;
          const auto viewport=scrollViewports_.find(entry);
          if((viewport==scrollViewports_.end()||viewport->second.contains(mouse->position()))&&entry->onProcessMessage(msg))return true;
        }
      }

      if(advancedMode_!=2 && mouse->position().x>=bounds().x+workspaceLayout(uiLogical(bounds())).workX*uiScale && mouse->position().y>=bounds().y+optionsTop()*uiScale && mouse->position().y<bounds().y+(optionsTop()+Layout::optionsHeight)*uiScale && !mouse->ctrlPressed() && !mouse->cmdPressed()) {

        const auto delta=mouse->wheelDelta();toolRowScroll_+=(delta.x?delta.x:delta.y)*24*uiScale;layoutToolOptions();invalidate();return true;

      }

      if(columnShown(0) && paletteViewportBounds().contains(mouse->position())) {

        paletteWheel(*mouse);

        return true;

      }

      if(canvasViewport().contains(mouse->position())) {

        const auto wheelHeld=shortcutHeldParts(*mouse);
        const auto& wheelBindings=shortcuts::forId(shortcutBindings_,"brushSizeWheelAdjust");
        const bool brushWheel=std::any_of(wheelBindings.begin(),wheelBindings.end(),[&](const auto& binding){return shortcuts::heldPartsMatch(binding,wheelHeld);});
        if(brushWheel && mouse->wheelDelta().y){
          // Wheel sizing operates on the stored tool, before the Ctrl quick Move overlay.
          const bool restoreQuick=bool(shortcutTemporaryRestore_);
          if(restoreQuick){shortcutTemporaryRestore_();shortcutTemporaryRestore_={};shortcutTemporaryId_.clear();}
          if((currentDocument().layer().kind!="tilemap"||currentDocument().tilemapMode()!=tiles::Mode::Paint) &&
             modifierBrushSupported()&&!currentDocument().active()&&!smoothDragging_&&!selectionDragging_&&!floatingDragging_&&!shapeDragging_){
            if(!hasProperty("moonsprite.brush-wheel-sizing"))
              setProperty(std::make_shared<ui::Property>("moonsprite.brush-wheel-sizing"));
            const int step=(mouse->wheelDelta().y<0?1:-1)*(runtimePreferences_.flag("editing.brushSizeWheelReversed")?-1:1);
            updatePaletteMouse(mouse->position());
            NativePointerFrame::flush(*this);
            setModifierBrushSize(modifierBrushSize()+step);
          }
          if(restoreQuick){syncShortcutTools(*mouse);refresh(RefreshScope(unsigned(RefreshScope::Tools)|unsigned(RefreshScope::Commands)));}
          updateNavigationCursor();
          return true;
        }

        // Keep the coordinate mapping stable until the current stroke ends.

        if(!smoothDragging_ && (!currentDocument().active() || currentDocument().textDraftActive() || (currentDocument().floating() && !floatingDragging_ && !selectionDragging_)) && !navigation_.pan_.active && !navigation_.zoomDragging_ && runtimePreferences_.flag("editing.wheelZoomEnabled") && mouse->wheelDelta().y!=0)

        {
          auto anchor=mouse->position();
          // Keep the zoom anchor on visible artwork, including when the mouse
          // is over the surrounding empty workspace. Rotated views retain the
          // established inverse projection used by setCanvasZoom.
          if(!currentView().rotation.active()){
            const auto visible=canvasDisplayBounds().createIntersection(gfx::RectT<double>(canvasViewport()));
            if(!visible.isEmpty())anchor={int(std::clamp(double(anchor.x),visible.x,std::max(visible.x,visible.x2()-1))),int(std::clamp(double(anchor.y),visible.y,std::max(visible.y,visible.y2()-1)))};
          }
          if(mouse->preciseWheel())zoomCanvas(anchor,-mouse->wheelDelta().y);
          else setCanvasZoom(anchor,wheelStepScale(currentView().zoom,-mouse->wheelDelta().y));
        }

        return true;

      }

    }

    // Foreground canvas ownership, not overlap with a background column,
    // decides whether a floating document can start drawing.


    if(pending_==Pending::None && (msg->type()==ui::kMouseDownMessage || msg->type()==ui::kMouseMoveMessage || msg->type()==ui::kMouseUpMessage)) {

      auto mouse=static_cast<ui::MouseMessage*>(msg);

      const bool canvasGesture=drawingAnchorDragging_||selectionDragging_||floatingDragging_||selectionPivotDragging_||navigation_.pan_.active||navigation_.zoomDragging_||symmetryDragging_||eyedropperGesture_.active()||shapeDragging_||gradientDragging_||fillDragging_||brushFeedback_.modifierBrushSize_||currentDocument().active();

      if(!canvasOwnsPointer(mouse->position()) && !(canvasGesture && hasCapture()))return ui::Widget::onProcessMessage(msg);

      if(msg->type()==ui::kMouseMoveMessage && !selectionSyntheticMove_)selectionAutoPan(mouse->position());selectionPointerPosition_=mouse->position();brushFeedback_.brushPreviewShift_=ordinaryBrushTool()?moveModifierHeld("lineConnectionMode",*mouse):mouse->shiftPressed();cacheLineConstraint(*this,moveModifierHeld("constrainLineDirections",*mouse));brushFeedback_.modifierCtrl_=mouse->ctrlPressed() || mouse->cmdPressed(); auto p=canvasPoint(mouse->position());
      if(currentDocument().hasSelectedGroups()&&!currentTools().handTool&&!currentTools().zoomTool&&!currentTools().rotateTool&&!spaceHeld_&&!mouse->middle()&&canvasViewport().contains(mouse->position()))return true;
      if(currentTools().selectionTool&&currentTools().selectionKind==4&&!floatingDragging_&&tileRepeatIdentity_==currentDocument().identity()&&currentView().tileRepeat!=repeat::Mode::Off){const auto mapped=repeat::map({double(p.x),double(p.y)},currentDocument().width(),currentDocument().height(),currentView().tileRepeat);if(mapped)p={int(mapped->local.x),int(mapped->local.y)};else if(msg->type()==ui::kMouseDownMessage||msg->type()==ui::kMouseMoveMessage)return true;}

      if(brushFeedback_.modifierBrushSize_ && hasCapture()){

        if(msg->type()==ui::kMouseMoveMessage){if(canvasViewport().contains(mouse->position())&&currentTools().selectionTool&&currentTools().selectionKind==5)selectionBrushPointer_=mouse->position();const int value=modifierBrushDragSize(*brushFeedback_.modifierBrushSize_,mouse->position().x);if(mouse->display()){const auto identity=currentDocument().identity();NativePointerFrame::queue(*this,[this,value,identity]{if(brushFeedback_.modifierBrushSize_&&hasCapture()&&currentDocument().identity()==identity)setModifierBrushSize(value);});}else setModifierBrushSize(value);}

        if(msg->type()==ui::kMouseUpMessage && (mouse->left() || mouse->button()==ui::kButtonNone))finishModifierBrushSize();return true;

      }

      if(!currentDocument().active() && !shapeDragging_ && !selectionDragging_ && !floatingDragging_ && !gradientDragging_ && !smoothDragging_ && !spaceHeld_ && (currentDocument().layer().kind!="tilemap"||currentDocument().tilemapMode()!=tiles::Mode::Paint) && (currentDocument().layer().kind!="free-tile"||!currentDocument().freeTilePaintMode()) && modifierBrushSupported() && moveModifierHeld("brushSizeAdjust",*mouse) && canvasViewport().contains(mouse->position())){

        if(msg->type()==ui::kMouseMoveMessage || (msg->type()==ui::kMouseDownMessage && mouse->left())){

          if(!brushFeedback_.modifierBrushSize_)brushFeedback_.modifierBrushSize_=ModifierBrushSize{mouse->position(),modifierBrushSize()};

          if(msg->type()==ui::kMouseDownMessage){brushFeedback_.modifierBrushSize_->start=mouse->position();brushFeedback_.modifierBrushSize_->size=modifierBrushSize();brushFeedback_.modifierBrushSize_->pressed=true;requestFocus();captureMouse();}

          else {if(!hasCapture())captureMouse();setModifierBrushSize(modifierBrushDragSize(*brushFeedback_.modifierBrushSize_,mouse->position().x));}

          eyedropperHeld_=false;updateNavigationCursor();return true;

        }

      }else if(brushFeedback_.modifierBrushSize_)finishModifierBrushSize();

      if(navigation_.zoomDragging_){

        if(msg->type()==ui::kMouseMoveMessage)setCanvasZoom(navigation_.zoomStartPointer_,canvasZoomDragTarget(navigation_.zoomStartScale_,double(mouse->position().x-navigation_.zoomStartPointer_.x)/uiScale,navigation_.zoomSmooth_,mouse->shiftPressed()));

        if(msg->type()==ui::kMouseUpMessage && (mouse->button()==navigation_.zoomButton_ || mouse->button()==ui::kButtonNone)){

          if(mouse->button()!=ui::kButtonNone && std::abs(mouse->position().x-navigation_.zoomStartPointer_.x)<=3*uiScale && std::abs(mouse->position().y-navigation_.zoomStartPointer_.y)<=3*uiScale)zoomCanvas(mouse->position(),navigation_.zoomButton_==ui::kButtonRight?-1:1);

          finishZoomTool();

        }

        return true;

      }

      if(currentTools().zoomTool && msg->type()==ui::kMouseDownMessage && (mouse->left() || mouse->right()) && !mouse->altPressed() && !spaceHeld_ && canvasViewport().contains(mouse->position()) && (!currentDocument().active() || currentDocument().floating()) && !selectionDragging_ && !floatingDragging_){requestFocus();navigation_.zoomDragging_=true;navigation_.zoomStartPointer_=mouse->position();navigation_.zoomStartScale_=currentView().zoom;navigation_.zoomButton_=mouse->button();captureMouse();updateNavigationCursor();return true;}

      if(symmetryDragging_){if(msg->type()==ui::kMouseMoveMessage){if(!symmetryAxisDragAllowed(symmetryLocked_,mouse->ctrlPressed())){finishSymmetryDrag(true);return true;}const auto pointer=canvasDocumentPoint(mouse->position());const auto mode=tileRepeatIdentity_==currentDocument().identity()?currentView().tileRepeat:repeat::Mode::Off;if(const auto center=symmetryDragCenter(currentDocument().symmetryCenter(),symmetryDragAxis_,{pointer.x,pointer.y},currentDocument().width(),currentDocument().height(),mode)){currentDocument().previewSymmetryCenter(*center);invalidateRect(canvasViewport());}}if(msg->type()==ui::kMouseUpMessage)finishSymmetryDrag();return true;}

      if(msg->type()==ui::kMouseDownMessage && mouse->left() && !currentDocument().active() && !selectionDragging_ && !floatingDragging_ && !spaceHeld_ && !currentTools().handTool && !currentTools().zoomTool && !currentTools().eyedropperTool && !eyedropperHeld_){if(auto hit=symmetryHit(mouse->position(),mouse->ctrlPressed())){symmetryDragging_=true;symmetryDragAxis_=*hit;symmetryDragBefore_=currentDocument().symmetryCenter();captureMouse();return true;}}

      if(eyedropperGesture_.active()){if(msg->type()==ui::kMouseMoveMessage && !(mouse->display()&&routeNativeCanvasColorSampling(mouse->screenPosition())) && canvasViewport().contains(mouse->position())){updateEyedropperLens(mouse->position(),CanvasReferenceController::sample(*this,mouse->position()).value_or(sampleEyedropper(currentDocument(),p.x,p.y,eyedropperSource_)));sampleEyedropperAt(p,mouse->position());}if(msg->type()==ui::kMouseUpMessage && mouse->button()==strokeButton_){publishNativeOperation(*this,"color.sampled",currentDocument().identity());finishEyedropper();}return true;}

      if(msg->type()==ui::kMouseDownMessage && (mouse->left() || mouse->right()) && (currentTools().eyedropperTool || eyedropperHeld_ || paletteSamplingHeld_) && !spaceHeld_ && !currentDocument().active() && !selectionDragging_ && !floatingDragging_ && canvasViewport().contains(mouse->position())){paletteFocused_=false;requestFocus();currentPlayback().playing=false;strokeButton_=mouse->button();eyedropperGesture_.begin(mouse->right(),!currentTools().eyedropperTool || eyedropperHeld_ || paletteSamplingHeld_);captureMouse();beginCrossCanvasSampling();updateEyedropperLens(mouse->position(),CanvasReferenceController::sample(*this,mouse->position()).value_or(sampleEyedropper(currentDocument(),p.x,p.y,eyedropperSource_)));sampleEyedropperAt(p,mouse->position());updateNavigationCursor();return true;}

      if(drawingAnchorDragging_){if(msg->type()==ui::kMouseMoveMessage){auto at=transformCanvasPoint(mouse->position());const auto before=TransformPoint{std::floor(drawingAnchorDragBefore_.x*currentDocument().width()*2+.5)/2,std::floor(drawingAnchorDragBefore_.y*currentDocument().height()*2+.5)/2};auto round=[](double v){return std::copysign(std::floor(std::abs(v)+.5),v);};currentView().drawingAnchor={(before.x+round(at.x-drawingAnchorPointerStart_.x))/currentDocument().width(),(before.y+round(at.y-drawingAnchorPointerStart_.y))/currentDocument().height()};invalidateRect(canvasViewport());}if(msg->type()==ui::kMouseUpMessage){if(mouse->button()==ui::kButtonNone)currentView().drawingAnchor=drawingAnchorDragBefore_;else saveBrushPreferences();drawingAnchorDragging_=false;if(hasCapture())releaseMouse();refresh();}return true;}
      if(msg->type()==ui::kMouseDownMessage&&mouse->left()&&drawingAnchorActive()&&currentView().drawingAnchorVisible&&!currentDocument().active()&&!shapeDragging_&&!selectionDragging_&&!spaceHeld_&&!currentTools().handTool&&!eyedropperHeld_&&!mouse->shiftPressed()&&!mouse->ctrlPressed()&&!mouse->cmdPressed()&&!mouse->altPressed()&&canvasViewport().contains(mouse->position())){const auto anchor=canvasDocumentToDisplay(drawingAnchorPoint());if(std::abs(mouse->position().x-anchor.x)<=10&&std::abs(mouse->position().y-anchor.y)<=10){drawingAnchorDragging_=true;drawingAnchorDragBefore_=currentView().drawingAnchor;drawingAnchorPointerStart_=transformCanvasPoint(mouse->position());captureMouse();return true;}}
      if(msg->type()==ui::kMouseDownMessage && mouse->left() && !spaceHeld_ && !currentTools().handTool && !currentDocument().active() && !mouse->shiftPressed() && !mouse->ctrlPressed() && !mouse->cmdPressed() && !mouse->altPressed() && canvasViewport().contains(mouse->position()) && selectionPivotHit(mouse->position())){selectionPivotDragging_=true;selectionPivotStart_=selectionPivotPoint();selectionPivotPointerStart_=transformCanvasPoint(mouse->position());captureMouse();return true;}

      if(selectionPivotDragging_){if(msg->type()==ui::kMouseMoveMessage || (msg->type()==ui::kMouseUpMessage && mouse->left())){auto at=transformCanvasPoint(mouse->position());auto round=[](double v){return std::copysign(std::floor(std::abs(v)+.5),v);};currentView().pivot=TransformPoint{selectionPivotStart_.x+round(at.x-selectionPivotPointerStart_.x),selectionPivotStart_.y+round(at.y-selectionPivotPointerStart_.y)};invalidateRect(canvasViewport());}if(msg->type()==ui::kMouseUpMessage){if(mouse->button()==ui::kButtonNone)currentView().pivot=selectionPivotStart_;selectionPivotDragging_=false;if(hasCapture())releaseMouse();updateNavigationCursor();}return true;}

      if(currentTools().selectionTool){const bool shift=moveModifierHeld("addToSelection",*mouse),ctrl=moveModifierHeld("copySelectionContent",*mouse),right=mouse->right();const bool changed=selectionShift_!=shift||selectionCtrl_!=ctrl||selectionRight_!=right;selectionShift_=shift;selectionCtrl_=ctrl;selectionRight_=right;if(changed){layoutToolOptions();invalidateRect(canvasViewport());}}

      if(currentTools().selectionTool && currentTools().selectionKind==5){selectionBrushPointer_=canvasViewport().contains(mouse->position()) || selectionDragging_?std::optional<gfx::Point>{mouse->position()}:std::optional<gfx::Point>{};invalidateRect(canvasViewport());if(selectionDragging_ && !selectionBoxDragging_ && selectionBrushIdentity_!=currentDocument().identity()){selectionDragging_=false;selectionBrushStroke_={};if(hasCapture())releaseMouse();return true;}}

      if(msg->type()==ui::kMouseUpMessage && mouse->button()==ui::kButtonNone) {

        eyedropperHeld_=false;paletteSamplingHeld_=false;if(eyedropperGesture_.active())finishEyedropper();spaceHeld_=false;if(drawingAnchorDragging_){currentView().drawingAnchor=drawingAnchorDragBefore_;drawingAnchorDragging_=false;if(hasCapture())releaseMouse();}if(selectionPivotDragging_){currentView().pivot=selectionPivotStart_;selectionPivotDragging_=false;if(hasCapture())releaseMouse();}if(selectionDragging_ || floatingDragging_)endSelectionGesture(true);if(!restorePendingGradientPointer())cancelStroke();updateNavigationCursor();return true;

      }

      if(navigation_.pan_.active) {

        if(msg->type()==ui::kMouseMoveMessage || (msg->type()==ui::kMouseUpMessage && mouse->button()==navigation_.panButton_)) {

          NativePointerFrame::cancel(*this);applyPan(mouse->position());if(msg->type()==ui::kMouseUpMessage)saveDocumentView();

          if(msg->type()==ui::kMouseUpMessage) finishPan(false);

        }

        return true;

      }

      Point toolPoint=p;bool gradientPointerValid=true;
      // Legacy gradient geometry receives localPoint, before grid snapping.
      if((currentTools().gradientTool||currentTools().shapeTool)&&tileRepeatIdentity_==currentDocument().identity()&&currentView().tileRepeat!=repeat::Mode::Off){const auto mapped=repeat::map({double(p.x),double(p.y)},currentDocument().width(),currentDocument().height(),currentView().tileRepeat);if(mapped)toolPoint={int(mapped->local.x),int(mapped->local.y)};else if(msg->type()==ui::kMouseMoveMessage)return true;else if(currentTools().gradientTool)gradientPointerValid=false;else if(shapeDragging_)toolPoint={int(shapePointer_.x),int(shapePointer_.y)};}
      const auto drawPoint=currentTools().shapeTool&&(currentTools().shapeKind==ShapeKind::Line||currentTools().shapeKind==ShapeKind::Curve)&&msg->type()==ui::kMouseDownMessage?isoSnapPoint(gridSnapPoint(toolPoint)):gridSnapPoint(toolPoint);

      if(shapeDragging_&&currentTools().shapeKind==ShapeKind::Curve){
        try{
          if(msg->type()==ui::kMouseMoveMessage){if(curveEndpoint_)shapeSpec_.end={double(drawPoint.x),double(drawPoint.y)};else for(std::size_t i=curveAnchorIndex_;i<curveControls_.size();++i)curveControls_[i]={double(drawPoint.x),double(drawPoint.y)};shapeRequest_=true;shapeTick();}
          else if(msg->type()==ui::kMouseUpMessage&&(mouse->left()||mouse->right())){
            if(curveEndpoint_){curveControls_.assign(currentTools().curveAnchorCount,shapeSpec_.end);curveAnchorIndex_=0;curveEndpoint_=false;if(hasCapture())releaseMouse();shapeRequest_=true;shapeTick();refresh();}
            else if(++curveAnchorIndex_>=int(curveControls_.size()))finishCurveShape();
          }
        }catch(const std::exception& e){cancelStroke();status_=U"曲线失败："+unicodeText(e.what());refresh();}return true;
      }
      if(shapeDragging_&&currentTools().shapeKind==ShapeKind::Freeform){
        if(msg->type()==ui::kMouseMoveMessage){
          auto& path=shapeSpec_.polygonPath;const SelectionPoint next{drawPoint.x,drawPoint.y};
          if(path.empty()||path.back().x!=next.x||path.back().y!=next.y){path.push_back(next);polygonShapeRedo_.clear();}
          shapePointer_={double(drawPoint.x),double(drawPoint.y)};polygonShapePreview();
        }else if(msg->type()==ui::kMouseUpMessage&&mouse->button()==strokeButton_)finishPolygonShape();
        return true;
      }
      if(shapeDragging_&&currentTools().shapeKind==ShapeKind::Polygon){
        shapePointer_={double(drawPoint.x),double(drawPoint.y)};
        if(msg->type()==ui::kMouseDownMessage){if(mouse->right())polygonShapeStep(false);else if(mouse->left()){auto& path=shapeSpec_.polygonPath;if(path.empty()||path.back().x!=drawPoint.x||path.back().y!=drawPoint.y){path.push_back({drawPoint.x,drawPoint.y});polygonShapeRedo_.clear();}polygonShapePreview();}}
        else if(msg->type()==ui::kMouseMoveMessage)polygonShapePreview();
        else if(msg->type()==ui::kMouseUpMessage&&hasCapture())releaseMouse();
        return true;
      }
      if(shapeDragging_){const auto geometryKey=[&]{const auto& s=shapeSpec_;const auto& b=s.bounds;return std::make_tuple(s.start.x,s.start.y,s.end.x,s.end.y,b.x,b.y,b.width,b.height,b.angle);};const auto before=geometryKey();shapePointer_=currentTools().shapeKind==ShapeKind::Line?TransformPoint{double(toolPoint.x),double(toolPoint.y)}:TransformPoint{double(drawPoint.x),double(drawPoint.y)};if(msg->type()==ui::kMouseMoveMessage || (msg->type()==ui::kMouseUpMessage && mouse->button()==strokeButton_)){if(currentTools().shapeKind==ShapeKind::Line){const auto line=resolveBrushLine(isoShapeVertex_,toolPoint,mouse->shiftPressed());shapeSpec_.start={double(line.first.x),double(line.first.y)};shapeSpec_.end={double(line.second.x),double(line.second.y)};}else shapeGeometry_.update(shapeSpec_,{double(drawPoint.x),double(drawPoint.y)},mouse->shiftPressed(),bool(shapeDrawingAnchor_)||mouse->ctrlPressed() || mouse->cmdPressed(),mouse->altPressed(),currentTools().shapeRatio?currentTools().shapeRatioWidth/currentTools().shapeRatioHeight:0);if(shapeDrawingAnchor_)shapeSpec_.bounds=centerDrawingBounds(shapeSpec_.bounds,*shapeDrawingAnchor_);const bool changed=before!=geometryKey();shapeRequest_|=changed;if(msg->type()==ui::kMouseUpMessage){shapeTick();try{if(currentDocument().shapeActive())([&]{Document::HistoryLabelScope historyLabel(currentDocument(),currentTools().shapeKind==ShapeKind::Line?U"绘制直线":(currentTools().shapeKind==ShapeKind::Ellipse||currentTools().shapeKind==ShapeKind::EllipseOutline)?U"绘制椭圆":U"绘制矩形");const bool changed=currentDocument().commitShapePreview();if(changed&&currentDocument().layer().kind=="free-tile"&&currentDocument().activeMaskId().empty())publishNativeStroke(*this,currentDocument().identity(),activeRailTool());return changed;})();}catch(const std::exception& e){currentDocument().cancelShapePreview();status_=U"形状失败："+unicodeText(e.what());}shapeDragging_=shapeRequest_=false;if(hasCapture())releaseMouse();refresh();}else if(changed)invalidateRect(canvasViewport());}return true;}

      if(currentTools().shapeTool && msg->type()==ui::kMouseDownMessage && (mouse->left() || mouse->right()) && !spaceHeld_ && !currentTools().handTool && canvasViewport().contains(mouse->position()) && canvasDocumentContains(mouse->position())){hideTimelineSelectionGuides();paletteFocused_=false;currentDocument().clearPaletteSelection();requestFocus();currentPlayback().playing=false;strokeButton_=mouse->button();try{if(currentDocument().beginShapePreview(drawPoint)){shapePointer_=shapeSpec_.start=shapeSpec_.end={double(drawPoint.x),double(drawPoint.y)};shapeSpec_.bounds={double(drawPoint.x),double(drawPoint.y),1,1};shapeGeometry_={};shapeGeometry_.viewAngle=shapeViewAlignedAngle(currentView().rotation.degrees,currentView().rotation.mirrorX,currentView().rotation.mirrorY);shapeSpec_.bounds.angle=shapeGeometry_.viewAngle;shapeDrawingAnchor_.reset();if(drawingAnchorActive()){shapeDrawingAnchor_=drawingAnchorPoint();shapeSpec_.start={shapeDrawingAnchor_->x-.5,shapeDrawingAnchor_->y-.5};shapeGeometry_.update(shapeSpec_,shapePointer_,mouse->shiftPressed(),true,false,currentTools().shapeRatio?currentTools().shapeRatioWidth/currentTools().shapeRatioHeight:0);shapeSpec_.bounds=centerDrawingBounds(shapeSpec_.bounds,*shapeDrawingAnchor_);}isoShapeVertex_={int(shapeSpec_.start.x),int(shapeSpec_.start.y)};shapeColor_=(currentTools().shapeKind==ShapeKind::Line||currentTools().shapeKind==ShapeKind::Polygon||currentTools().shapeKind==ShapeKind::Freeform||currentTools().shapeKind==ShapeKind::Curve) && mouse->right()?currentDocument().palette().secondary:ink_;shapeIdentity_=currentDocument().identity();shapeDragging_=shapeRequest_=true;curveEndpoint_=true;curveAnchorIndex_=0;curveControls_.clear();captureMouse();if(currentTools().shapeKind==ShapeKind::Polygon||currentTools().shapeKind==ShapeKind::Freeform){shapeSpec_.polygonPath={{drawPoint.x,drawPoint.y}};polygonShapeRedo_.clear();polygonShapeCachePath_.clear();polygonShapeCache_.clear();polygonShapePreview();}else shapeTick();refresh();}}catch(const std::exception& e){currentDocument().cancelShapePreview();shapeDragging_=shapeRequest_=false;if(hasCapture())releaseMouse();status_=U"形状失败："+unicodeText(e.what());refresh();}return true;}

      if(gradientDragging_){if(msg->type()==ui::kMouseMoveMessage || (msg->type()==ui::kMouseUpMessage && mouse->button()==strokeButton_)){
        // Keep geometry state-machine updates, but do not rasterize identical previews.
        // Stops/colors are handled separately by gradientChanged/gradientTick.
        const auto geometryKey=[&]{const auto& s=gradientSpec_;const auto g=s.geometry.value_or(GradientGeometry{});return std::make_tuple(s.start.x,s.start.y,s.end.x,s.end.y,currentTools().gradientRadial,s.fromCenter,s.proportional,s.angle,bool(s.geometry),g.center.x,g.center.y,g.radiusX,g.radiusY);};
        const auto before=geometryKey();if(gradientPointerValid){const TransformPoint at{double(drawPoint.x),double(drawPoint.y)};if(gradientHandle_>=0){const TransformPoint delta{at.x-gradientHandlePress_.x,at.y-gradientHandlePress_.y};gradientSpec_=gradientHandleBefore_;if(gradientHandle_==0){gradientSpec_.start={gradientHandleBefore_.start.x+delta.x,gradientHandleBefore_.start.y+delta.y};gradientSpec_.geometry.reset();}else if(gradientHandle_==1){updateGradientGeometry(at,mouse->shiftPressed(),mouse->ctrlPressed() || mouse->cmdPressed(),mouse->altPressed());}else{gradientSpec_.start={gradientHandleBefore_.start.x+delta.x,gradientHandleBefore_.start.y+delta.y};gradientSpec_.end={gradientHandleBefore_.end.x+delta.x,gradientHandleBefore_.end.y+delta.y};if(gradientSpec_.geometry){gradientSpec_.geometry->center.x+=delta.x;gradientSpec_.geometry->center.y+=delta.y;}}}else updateGradientGeometry(at,mouse->shiftPressed(),mouse->ctrlPressed() || mouse->cmdPressed(),mouse->altPressed());}const bool changed=before!=geometryKey();gradientRequest_|=changed;if(msg->type()==ui::kMouseUpMessage){gradientTick();gradientDragging_=false;if(hasCapture())releaseMouse();if(currentTools().gradientConfirm){if(gradientSpec_.start.x==gradientSpec_.end.x && gradientSpec_.start.y==gradientSpec_.end.y)cancelGradientGesture();else{gradientPending_=true;refresh();}}else applyGradientGesture();}else if(changed)invalidateRect(canvasViewport());}return true;}

      if(gradientPending_ && gradientPointerValid && msg->type()==ui::kMouseDownMessage && mouse->left() && !mouse->ctrlPressed() && !mouse->cmdPressed() && !spaceHeld_ && canvasViewport().contains(mouse->position())){const auto at=TransformPoint{double(drawPoint.x),double(drawPoint.y)};gradientSpec_.radial=currentTools().gradientRadial;gradientHandle_=gradientEditHandle(gradientSpec_,at,canvasScale());if(gradientHandle_<0)return true;gradientHandlePress_=at;gradientHandleBefore_=gradientSpec_;gradientGeometry_={};gradientDragging_=true;strokeButton_=mouse->button();captureMouse();return true;}

      if(currentTools().gradientTool && !gradientPending_ && msg->type()==ui::kMouseDownMessage && (mouse->left() || mouse->right()) && !spaceHeld_ && !currentTools().handTool && canvasViewport().contains(mouse->position()) && canvasDocumentContains(mouse->position())){hideTimelineSelectionGuides();paletteFocused_=false;currentDocument().clearPaletteSelection();requestFocus();currentPlayback().playing=false;strokeButton_=mouse->button();gradientRight_=mouse->right();if(currentDocument().beginGradient(drawPoint,currentTools().gradientOptions)){gradientSpec_.start=gradientSpec_.end={double(drawPoint.x),double(drawPoint.y)};gradientSpec_.angle=0;gradientSpec_.geometry.reset();gradientGeometry_={};gradientDragging_=true;gradientIdentity_=currentDocument().identity();gradientContent_=currentDocument().contentRevision();gradientLayer_=currentDocument().layer().id;gradientFrame_=currentDocument().frame().id;gradientRequest_=true;captureMouse();gradientTick();refresh();}return true;}

      if(processMagicEraserInput(msg))return true;
      if(fillDragging_){if(msg->type()==ui::kMouseUpMessage && mouse->button()==strokeButton_){fillDragging_=false;fillCommitted_=false;if(hasCapture())releaseMouse();refresh();}return true;}

      if(currentTools().fillTool && msg->type()==ui::kMouseDownMessage && (mouse->left() || mouse->right()) && !spaceHeld_ && !currentTools().handTool && canvasViewport().contains(mouse->position()) && canvasDocumentContains(mouse->position())){hideTimelineSelectionGuides();paletteFocused_=false;currentDocument().clearPaletteSelection();requestFocus();currentPlayback().playing=false;strokeButton_=mouse->button();try{Point fillPoint=p;if(tileRepeatIdentity_==currentDocument().identity()&&currentView().tileRepeat!=repeat::Mode::Off){const auto mapped=repeat::map({double(p.x),double(p.y)},currentDocument().width(),currentDocument().height(),currentView().tileRepeat);if(!mapped)return true;fillPoint={int(mapped->local.x),int(mapped->local.y)};}fillPoint=gridSnapPoint(fillPoint);fillCommitted_=currentDocument().fillPatternPixels(fillPoint,mouse->right()?currentDocument().palette().secondary:ink_,currentTools().fillPattern,currentTools().fillOptions);if(fillCommitted_){recentDrag_.reset();paintedRecent(RecentPaintKind::Fill,mouse->right()?currentDocument().palette().secondary:ink_,true);publishNativeOperation(*this,"fill.completed",currentDocument().identity());}fillDragging_=fillCommitted_;if(fillDragging_)captureMouse();}catch(const std::exception& e){diagnostics::recordGlobal("error","fill.failed",{{"message",std::string(e.what())},{"canvasWidth",std::int64_t(currentDocument().width())},{"canvasHeight",std::int64_t(currentDocument().height())}});status_=U"填充失败："+unicodeText(e.what());}refresh();return true;}

      if(msg->type()==ui::kMouseDownMessage && (!currentDocument().active() || currentDocument().floating() || currentDocument().textDraftActive()) && !selectionDragging_ && !floatingDragging_ && canvasViewport().contains(mouse->position()) &&

         (mouse->middle() || (mouse->left() && (spaceHeld_ || currentTools().handTool)))) {

        navigation_.pan_.begin({mouse->position().x,mouse->position().y},{currentView().canvas.x,currentView().canvas.y});
        navigation_.panNeedsCleanFrame_=true;
        // Finish queued hover with navigation already owning the pointer.
        NativePointerFrame::flush(*this);
        captureMouse();requestFocus();
        for(auto bar:quickBars_)if(bar&&bar->isVisible())bar->invalidate();

        invalidateRect(canvasViewport()); // Remove the old brush preview before reuse.

        navigation_.panButton_=mouse->button();updateNavigationCursor();return true;

      }

      try {
      if((selectionDragging_ || floatingDragging_) && msg->type()==ui::kMouseMoveMessage){
        const bool localMove=(floatingDragging_||selectionBoxDragging_)&&!currentView().rotation.active()&&!symmetryHas(currentDocument().symmetryAxes)&&currentDocument().layer().kind.empty()&&!(tileRepeatIdentity_==currentDocument().identity()&&currentView().tileRepeat!=repeat::Mode::Off);
        auto feedbackBounds=[&]{gfx::Rect area;if(auto target=selectionControlTarget()){const auto box=transformBounds(*target);const auto a=canvasDocumentToDisplay({double(box.x),double(box.y)}),b=canvasDocumentToDisplay({double(box.x+box.width),double(box.y+box.height)});area={std::min(a.x,b.x),std::min(a.y,b.y),std::abs(b.x-a.x)+1,std::abs(b.y-a.y)+1};area.enlarge(24*uiScale);area&=canvasViewport();}return area;};
        const auto oldFeedback=localMove?feedbackBounds():gfx::Rect{};
        selectionMoved_|=std::abs(mouse->position().x-selectionPress_.x)>3 || std::abs(mouse->position().y-selectionPress_.y)>3;if(floatingDragging_ && !transformHandle_.empty()){auto current=transformCanvasPoint(mouse->position());if(tileRepeatIdentity_==currentDocument().identity()&&currentView().tileRepeat!=repeat::Mode::Off){const auto pressed=transformCanvasPoint(selectionPress_);const auto local=repeat::wrap({pressed.x,pressed.y},currentDocument().width(),currentDocument().height(),currentView().tileRepeat);current.x-=pressed.x-local.x;current.y-=pressed.y-local.y;}auto target=transformGestureStart_;if(currentView().freeTransform && target.quad){const int index=transformHandle_=="nw"?0:transformHandle_=="ne"?1:transformHandle_=="se"?2:3;auto quad=*target.quad;quad[index]={std::floor(current.x+.5),std::floor(current.y+.5)};if(selectionQuadConvex(quad)){target.quad=quad;const auto box=transformBounds(target);target.x=box.x;target.y=box.y;target.width=box.width;target.height=box.height;target.angle=0;target.shearX=target.shearY=0;}}

          else if(transformHandle_.rfind("shear-",0)==0)target=shearSelectionTransform(transformGestureStart_,{current.x-transformPointerStart_.x,current.y-transformPointerStart_.y},transformHandle_.back(),selectionPivotStart_,symmetryHas(currentDocument().symmetryAxes)&&currentDocument().activeMaskId().empty()&&currentDocument().layer().kind!="tilemap");

          else if(transformHandle_.rfind("rotate-",0)==0){const double cx=selectionPivotStart_.x,cy=selectionPivotStart_.y;const double delta=(std::atan2(current.y-cy,current.x-cx)-std::atan2(transformPointerStart_.y-cy,transformPointerStart_.x-cx))*180/3.141592653589793;target.angle=transformGestureStart_.angle+delta;if(moveModifierHeld("snapSelectionRotation",*mouse))target.angle=std::floor(target.angle/45+.5)*45;const double radians=(target.angle-transformGestureStart_.angle)*3.141592653589793/180,dx=transformGestureStart_.x+target.width/2-cx,dy=transformGestureStart_.y+target.height/2-cy;target.x=cx+dx*std::cos(radians)-dy*std::sin(radians)-target.width/2;target.y=cy+dx*std::sin(radians)+dy*std::cos(radians)-target.height/2;}else {target=resizeSelectionTransform(transformGestureStart_,{double(p.x-selectionStart_.x),double(p.y-selectionStart_.y)},transformHandle_,moveModifierHeld("proportionalSelectionTransform",*mouse),moveModifierHeld("integerSelectionScale",*mouse),mouse->altPressed()||tabletAssist_.modifier(currentDocument().identity(),1),selectionPivotStart_);if(currentView().pivot && !mouse->altPressed()&&!tabletAssist_.modifier(currentDocument().identity(),1)){const auto local=transformLocalPoint(transformGestureStart_,selectionPivotStart_);currentView().pivot=transformPoint(target,(local.x-transformGestureStart_.x)/transformGestureStart_.width,(local.y-transformGestureStart_.y)/transformGestureStart_.height);}}currentDocument().transformFloatingPaste(target,currentTools().selectionRotSprite);}else if(floatingDragging_&&currentDocument().paintCellMoving()){Point delta{p.x-selectionStart_.x,p.y-selectionStart_.y};if(selectionBefore_){const auto mapped=symmetrySelectionDragDelta(*selectionBefore_,{selectionStart_.x,selectionStart_.y},{delta.x,delta.y},currentDocument().width(),currentDocument().height(),currentDocument().symmetryAxes,currentDocument().symmetryCenter());delta={mapped.x,mapped.y};}const auto distance=constrainedSelectionDelta(delta,moveModifierHeld("constrainAxis",*mouse));currentDocument().updatePaintCellMove(distance.x,distance.y);if(currentView().pivot&&currentDocument().selection())currentView().pivot=TransformPoint{selectionPivotStart_.x+currentDocument().selection()->x-transformGestureStart_.x,selectionPivotStart_.y+currentDocument().selection()->y-transformGestureStart_.y};}else if(floatingDragging_){Point dragPoint=p;if(currentDocument().freeTileSelectionPlacementMoving()&&tileRepeatIdentity_==currentDocument().identity()&&currentView().tileRepeat!=repeat::Mode::Off){const auto mapped=repeat::map({double(p.x),double(p.y)},currentDocument().width(),currentDocument().height(),currentView().tileRepeat,true);if(!mapped)return true;dragPoint={int(mapped->local.x),int(mapped->local.y)};}int dx=dragPoint.x-selectionStart_.x,dy=dragPoint.y-selectionStart_.y;const auto mappedDistance=currentDocument().symmetryContentDragDelta({dx,dy});const auto rawDistance=constrainedSelectionDelta({mappedDistance.x,mappedDistance.y},moveModifierHeld("constrainAxis",*mouse));const auto box=transformBounds(transformGestureStart_);const auto distance=gridSnapMove(rawDistance,{double(box.x),double(box.y),double(box.width),double(box.height)});dx=distance.x;dy=distance.y;auto target=transformGestureStart_;target.x+=dx;target.y+=dy;if(target.quad)for(auto& point:*target.quad){point.x+=dx;point.y+=dy;}if(currentView().pivot)currentView().pivot=TransformPoint{selectionPivotStart_.x+dx,selectionPivotStart_.y+dy};if(target.flipOriginX)*target.flipOriginX+=dx;if(target.flipOriginY)*target.flipOriginY+=dy;currentDocument().transformFloatingPaste(target,currentTools().selectionRotSprite);}else if(selectionBoxDragging_){int dx=p.x-selectionStart_.x,dy=p.y-selectionStart_.y;const bool symmetric=currentDocument().layer().kind!="tilemap"&&symmetryHas(currentDocument().symmetryAxes);if(symmetric){const auto mapped=symmetrySelectionDragDelta(*selectionBefore_,{selectionStart_.x,selectionStart_.y},{dx,dy},currentDocument().width(),currentDocument().height(),currentDocument().symmetryAxes,currentDocument().symmetryCenter());dx=mapped.x;dy=mapped.y;}const auto distance=gridSnapMove(constrainedSelectionDelta({dx,dy},moveModifierHeld("constrainAxis",*mouse)),{double(selectionBefore_->x),double(selectionBefore_->y),double(selectionBefore_->width),double(selectionBefore_->height)});dx=distance.x;dy=distance.y;std::optional<SelectionMask> moved;if(symmetric)moved=translateSymmetrySelection(*selectionBefore_,{selectionStart_.x,selectionStart_.y},{dx,dy},currentDocument().width(),currentDocument().height(),currentDocument().symmetryAxes,currentDocument().symmetryCenter(),false);else{moved=selectionBefore_;moved->x+=dx;moved->y+=dy;}currentDocument().previewSelection(std::move(moved));}else updateSelectionCreation(p,tabletAssist_.modifier(currentDocument().identity(),0)||(mouse->shiftPressed() && !(selectionBefore_ && gestureSelectionMode_==1)),tabletAssist_.modifier(currentDocument().identity(),1)||mouse->ctrlPressed() || mouse->cmdPressed(),tabletAssist_.modifier(currentDocument().identity(),2)||mouse->altPressed());if(localMove){if(!oldFeedback.isEmpty())invalidateRect(oldFeedback);const auto next=feedbackBounds();if(!next.isEmpty())invalidateRect(next);}else invalidateRect(canvasViewport());return true;}

      if((selectionDragging_ || floatingDragging_) && msg->type()==ui::kMouseUpMessage){if(polygonPending_){if(hasCapture())releaseMouse();return true;}if(selectionDragging_ && !selectionBoxDragging_ && currentTools().selectionKind==4){if(hasCapture())releaseMouse();if(wand_.release())endSelectionGesture(false);else wandTick();return true;}endSelectionGesture(false);return true;}

      if(msg->type()==ui::kMouseDownMessage && (mouse->left() || mouse->right()) && !spaceHeld_ && !currentTools().handTool && canvasViewport().contains(mouse->position()) && (currentTools().selectionTool || currentDocument().floating())){

        const bool freeSelection=currentDocument().activeMaskId().empty()&&currentDocument().layer().kind=="free-tile";
        const auto freeSelectionBounds=freeSelection?freeTileSelectionTargetBounds(currentDocument()):std::optional<PixelRegion>{};
        if(freeSelection&&!freeSelectionBounds){status_=U"请在编辑模式选择可见且未锁定的自由瓦片实例";refresh();return true;}
        if(freeSelection&&currentTools().selectionKind==4&&(p.x<freeSelectionBounds->x||p.y<freeSelectionBounds->y||p.x>=freeSelectionBounds->x+freeSelectionBounds->w||p.y>=freeSelectionBounds->y+freeSelectionBounds->h))return true;

        if(polygonPending_){if(mouse->right())polygonStep(false);else{if(selectionPath_.empty() || selectionPath_.back().x!=p.x || selectionPath_.back().y!=p.y){selectionPath_.push_back({p.x,p.y});selectionPathRedo_.clear();}updateSelectionCreation(p);}return true;}

        bool quickPress=false;

        if(currentTools().selectionTool&&!currentView().freeTransform&&currentTools().selectionKind==0&&mouse->left()){const auto now=std::chrono::steady_clock::now();const auto at=mouse->position();const QuickSelectionPress press{double(at.x)/uiScale,double(at.y)/uiScale,0,std::chrono::duration<double,std::milli>(now.time_since_epoch()).count()};quickPress=!eyedropperHeld_&&isQuickSelectionSecondPress(quickSelectionPress_,press,quickSelectionExplicitDouble_?2:1);quickSelectionPress_=quickPress?std::nullopt:std::optional<QuickSelectionPress>{press};}

        if(quickPress){const auto cell=quickSelectionCellAt(p);if(cell){currentDocument().commitFloatingPaste();quickSelection_=true;quickSelectionCell_=*cell;}else quickPress=false;}

        if(!quickPress && mouse->left() && !mouse->shiftPressed() && !mouse->ctrlPressed() && !mouse->cmdPressed() && !mouse->altPressed() && selectionPivotHit(mouse->position())){selectionPivotDragging_=true;selectionPivotStart_=selectionPivotPoint();selectionPivotPointerStart_=transformCanvasPoint(mouse->position());captureMouse();return true;}

        gridMoveEnabled_=runtimePreferences_.flag("tools.gridAlignmentEnabled");

        hideTimelineSelectionGuides();paletteFocused_=false;requestFocus();const bool copy=moveModifierHeld("copySelectionContent",*mouse);int hit=mouse->left() && (currentView().freeTransform || !mouse->shiftPressed()) && !quickPress?selectionHit(mouse->position()):0;if(hit==2 && !copy && currentTools().selectionMode>=2 && !currentView().freeTransform)hit=0;if(hit && !currentView().freeTransform && tabletAssist_.owner==currentDocument().identity() && tabletAssist_.explicitMove)hit=tabletAssist_.boxMove?1:2;

        const auto handle=mouse->left() && (currentView().freeTransform || !mouse->shiftPressed()) && !quickPress?transformHit(mouse->position()):std::string{};if(currentView().freeTransform && !(mouse->left() && (hit==2 || !handle.empty())))return true;if(currentDocument().selection() && (hit || !handle.empty()))selectionPropertiesActive_=true;

        // Source content transforms need their own shared-source transaction.
        // Do not let the ordinary raster path consume the derived free-tile cache.
        beginAlignmentMove(hit==2 || (copy && hit==1) || !handle.empty());
        removeProperty("moonsprite.selection-drag-raster");
        if(!handle.empty()){const bool freeTransformBeforeCapture=currentView().freeTransform;if(!currentDocument().beginSelectionContentMove(copy,currentView().frameSelection,0,0,p,false,!currentView().freeTransform&&handle.rfind("rotate-",0)!=0&&handle.rfind("shear-",0)!=0,!currentView().freeTransform&&handle.rfind("rotate-",0)==0,!currentView().freeTransform&&handle.rfind("shear-",0)==0)){status_=U"目标图层隐藏或锁定";refresh();return true;}currentView().freeTransform=freeTransformBeforeCapture&&bool(currentDocument().floating());floatingDragging_=true;transformHandle_=handle;transformGestureStart_=*currentDocument().floatingTransform();transformPointerStart_=transformCanvasPoint(mouse->position());if(tileRepeatIdentity_==currentDocument().identity()){const auto local=repeat::wrap({transformPointerStart_.x,transformPointerStart_.y},currentDocument().width(),currentDocument().height(),currentView().tileRepeat);transformPointerStart_={local.x,local.y};}selectionPivotBeforeGesture_=currentView().pivot;selectionPivotStart_=selectionPivotPoint();selectionMoved_=false;selectionStart_=p;selectionPress_=mouse->position();currentPlayback().playing=false;captureMouse();invalidateRect(canvasViewport());return true;}

        if(hit==2 || (copy && hit==1)){const bool freeTransformBeforeCapture=currentView().freeTransform;const bool paintCells=currentDocument().layer().kind=="tilemap"&&currentDocument().tilemapMode()==tiles::Mode::Paint&&!currentView().freeTransform&&!currentDocument().floating();selectionCopyDrag_=copy && !currentDocument().floating();if(!(paintCells?currentDocument().beginPaintCellMove(copy):currentDocument().beginSelectionContentMove(copy,currentView().frameSelection,0,0,[&]{auto seed=p;if(tileRepeatIdentity_==currentDocument().identity()){const auto local=repeat::wrap({double(p.x),double(p.y)},currentDocument().width(),currentDocument().height(),currentView().tileRepeat);seed={int(local.x),int(local.y)};}return seed;}(),true))){status_=U"目标图层隐藏或锁定";refresh();return true;}currentView().freeTransform=freeTransformBeforeCapture&&bool(currentDocument().floating());floatingDragging_=true;if(currentDocument().paintCellMoving()){selectionBefore_=currentDocument().selection();const auto& selected=*currentDocument().selection();transformGestureStart_={double(selected.x),double(selected.y),double(selected.width),double(selected.height)};}else transformGestureStart_=*currentDocument().floatingTransform();selectionPivotBeforeGesture_=currentView().pivot;selectionPivotStart_=selectionPivotPoint();floatingStart_={int(std::floor(transformGestureStart_.x)),int(std::floor(transformGestureStart_.y))};currentPlayback().playing=false;}

        else if(hit==1){currentDocument().prepareSelectionBoxMove();selectionBefore_=currentDocument().selection();selectionDragging_=selectionBoxDragging_=true;}

        else{selectionPropertiesActive_=false;currentDocument().commitFloatingPaste();selectionBefore_=currentDocument().selection();selectionStatusBefore_=status_;selectionPreview_.reset();gestureSelectionMode_=mouse->right()?2:moveModifierHeld("addToSelection",*mouse)?1:currentTools().selectionMode;selectionDragging_=true;selectionBoxDragging_=false;polygonPending_=currentTools().selectionKind==3;selectionPath_={{p.x,p.y}};selectionPathRedo_.clear();if(currentTools().selectionKind==5){selectionBrushStroke_={};selectionBrushLast_={p.x,p.y};selectionBrushIdentity_=currentDocument().identity();}if(currentTools().selectionKind==4){wand_.begin({currentDocument().identity(),currentDocument().contentRevision(),currentDocument().layer().id,currentDocument().frame().id},std::make_shared<const std::vector<Pixel>>(freeSelection?std::vector<Pixel>{}:currentDocument().wandReferencePixels(currentTools().wandOptions.visibleLayers)));}}

        selectionMoved_=false;selectionStart_=selectionLast_=p;selectionPress_=mouse->position();

        marqueeDrawingAnchor_.reset();if(selectionDragging_&&!selectionBoxDragging_&&!quickSelection_&&currentTools().selectionKind<=1)marqueeViewAngle_=shapeViewAlignedAngle(currentView().rotation.degrees,currentView().rotation.mirrorX,currentView().rotation.mirrorY);if(selectionDragging_&&!selectionBoxDragging_&&!quickSelection_&&drawingAnchorActive()){marqueeDrawingAnchor_=drawingAnchorPoint();anchoredMarqueeGeometry_={};anchoredMarqueeGeometry_.viewAngle=marqueeViewAngle_;anchoredMarqueeSpec_={};anchoredMarqueeSpec_.start={marqueeDrawingAnchor_->x-.5,marqueeDrawingAnchor_->y-.5};}if(selectionDragging_ && !selectionBoxDragging_)updateSelectionCreation(p);captureMouse();return true;

      }

      }catch(const std::exception& error){
        NativePointerFrame::cancel(*this);try{if(selectionDragging_||floatingDragging_)endSelectionGesture(true);else currentDocument().cancelFloatingPaste();}catch(...){selectionDragging_=floatingDragging_=selectionBoxDragging_=false;if(hasCapture())releaseMouse();}
        status_=U"选区操作失败："+unicodeText(error.what());invalidateRect(canvasViewport());invalidateRect(statusBounds());return true;
      }
      if(processFreeTileInput(msg))return true;
      if(processSmoothInput(msg))return true;
      if(processAirbrushInput(msg))return true;
      const bool freeTileSourceEdit=ordinaryBrushTool()&&currentDocument().layer().kind=="free-tile"&&!currentDocument().freeTilePaintMode()&&currentDocument().activeMaskId().empty()&&currentDocument().layer().freeTiles&&!currentDocument().layer().freeTiles->sources.empty();
      if(msg->type()==ui::kMouseDownMessage && !currentDocument().active() && (mouse->left() || mouse->right()) && !spaceHeld_ && !currentTools().handTool && canvasViewport().contains(mouse->position()) && canvasDocumentContains(mouse->position()) && (currentDocument().rasterToolsAvailable()||(ordinaryBrushTool()&&currentDocument().maskBrushAvailable())||freeTileSourceEdit||(ordinaryBrushTool()&&currentDocument().activeMaskId().empty()&&currentDocument().layer().kind=="tilemap"&&!currentDocument().hasSelectedGroups()&&!currentDocument().layerEffectivelyLocked(currentDocument().layer())&&currentDocument().layerEffectivelyVisible(currentDocument().layer())))) {

        const bool paintsTiles=currentDocument().activeMaskId().empty()&&currentDocument().layer().kind=="tilemap"&&currentDocument().tilemapMode()==tiles::Mode::Paint;
        static constexpr auto transparentBrushHint=U"笔刷不透明度为 0%，调高后即可绘制";
        const auto brush=activeStrokeBrush();
        if(ordinaryBrushTool()&&!paintsTiles&&brush.opacity==0&&brush.ink!=InkMode::CopyAlphaColor){
          status_=transparentBrushHint;
          invalidateRect(statusBounds());
          return true;
        }
        if(status_==transparentBrushHint){status_.clear();invalidateRect(statusBounds());}

        hideTimelineSelectionGuides();paletteFocused_=false;const bool hadSelection=!currentDocument().palette().selected.empty();currentDocument().clearPaletteSelection();requestFocus(); captureMouse(); strokeButton_=mouse->button();

        const auto revision=currentDocument().contentRevision();const bool wasDirty=currentDocument().dirty();

        recentDrag_.reset();strokeColor_=mouse->right()?currentDocument().palette().secondary:currentTools().eraser?0:ink_;

        // Legacy createCanvasStrokeBrush consumes the selected in-memory image.
        // Resource loading belongs to selection/session restore, never mouse-down.
        currentPlayback().playing=false;const auto anchor=mouse->left() && moveModifierHeld("lineConnectionMode",*mouse) && ordinaryBrushTool()?brushLineAnchor():nullptr;

        const bool constrained=anchor&&moveModifierHeld("constrainLineDirections",*mouse);
        const bool stairLine=constrained&&runtimePreferences_.flag("tools.balancedShiftLineEnabled");
        Point target=isoSnapBrush(mouse->position()),lineStart=target;
        const auto lineRepeat=tileRepeatIdentity_==currentDocument().identity()?currentView().tileRepeat:repeat::Mode::Off;
        if(anchor){const auto nearest=repeat::nearestEquivalent({double(anchor->point.x),double(anchor->point.y)},{double(p.x),double(p.y)},currentDocument().width(),currentDocument().height(),lineRepeat);const auto line=resolveBrushLine({int(nearest.x),int(nearest.y)},p,constrained);lineStart=line.first;target=line.second;}
        const auto wrappedTarget=repeat::wrap({double(target.x),double(target.y)},currentDocument().width(),currentDocument().height(),lineRepeat);const Point anchorTarget{int(wrappedTarget.x),int(wrappedTarget.y)};

        if(anchor&&currentDocument().activeMaskId().empty()&&currentDocument().layer().kind=="free-tile"){
          const auto b=activeStrokeBrush();const auto v=resolveDynamics(true);const auto started=usage::now();
          try{Document::HistoryLabelScope historyLabel(currentDocument(),currentTools().eraser?U"橡皮擦连线":U"笔刷连线");
            const bool changed=currentDocument().paintFreeTileSourceLine(lineStart,target,currentTools().eraser?0:ink_,b,currentTools().pencilImageBrush?&*currentTools().pencilImageBrush:nullptr,currentTools().pencilImageBrushAngle,BrushPathPoint{target.x,target.y,v.size,dynamics::rounded(b.opacity*v.opacity),dynamics::wrapAngle(currentTools().pencilImageBrushAngle+v.angle),currentTools().eraser?std::nullopt:v.gradient},currentDocument().palette().secondary,currentTools().brushDynamics.gradientDither,runtimePreferences_.flag("tools.balancedShiftLineEnabled")||isoLineAlignmentActive(),lineRepeat);
            if(changed){publishNativeStroke(*this,currentDocument().identity(),activeRailTool());usageStatistics_.recordDrawing(true,std::max<usage::Milliseconds>(1,usage::now()-started));}
            brushFeedback_.brushLineAnchors_[currentTools().eraser?1:0]=BrushLineAnchor{anchorTarget,currentDocument().identity(),currentDocument().revision(),currentDocument().layer().id,currentDocument().frame().id,{},false};
          }catch(...){if(hasCapture())releaseMouse();throw;}
          if(hasCapture())releaseMouse();usageStrokeStarted_=0;syncTilesetPanel();refresh();return true;
        }

        usageStrokeStarted_=usage::now();beginDynamicBrush(mouse,lineStart,brushLineBaseline(anchor));
        if(currentDocument().layer().kind=="free-tile"&&!currentDocument().strokeActive()){if(hasCapture())releaseMouse();usageStrokeStarted_=0;refresh();return true;}

        if(anchor){

          if(isoBrushStroke_){auto from=isoBrushLast_,to=from;from.x=lineStart.x;from.y=lineStart.y;to.x=target.x;to.y=target.y;currentDocument().paintAlignedStrokePath({from,to},true);}
          else if(stairLine&&!(currentDocument().activeMaskId().empty()&&currentDocument().layer().kind=="tilemap"&&currentDocument().tilemapMode()==tiles::Mode::Paint)){
            const auto brush=activeStrokeBrush();
            const auto values=resolveDynamics(true);
            const double angle=dynamics::wrapAngle(currentTools().pencilImageBrushAngle+values.angle);
            const int opacity=dynamics::rounded(brush.opacity*values.opacity);
            const auto gradient=currentTools().eraser?std::nullopt:values.gradient;
            currentDocument().paintAlignedStrokePath({{lineStart.x,lineStart.y,values.size,opacity,angle,gradient},{target.x,target.y,values.size,opacity,angle,gradient}},true);
          }else updateDynamicBrush(mouse,target);
          auto baseline=currentDocument().strokeBaseline();const bool merge=anchor->mergeWithNext && brushLineBaseline(anchor);

          if(([&]{Document::HistoryLabelScope historyLabel(currentDocument(),currentTools().eraser?U"橡皮擦":U"绘制");return currentDocument().commitStroke();})()){publishNativeStroke(*this,currentDocument().identity(),activeRailTool());usageStatistics_.recordDrawing(true,std::max<usage::Milliseconds>(1,usage::now()-usageStrokeStarted_));if(merge)currentDocument().mergeLastStrokeEdits();brushFeedback_.brushLineAnchors_[currentTools().eraser?1:0]=BrushLineAnchor{anchorTarget,currentDocument().identity(),currentDocument().revision(),currentDocument().activeMaskId().empty()?currentDocument().layer().id:currentDocument().activeMaskId(),currentDocument().frame().id,std::move(baseline),false};}

          usageStrokeStarted_=usage::now();beginDynamicBrush(mouse,target,nullptr,false);

        }brushFeedback_.brushStrokeLast_=target;brushFeedback_.brushStrokePointer_=mouse->position();invalidateStrokePixels(revision);

        if(hadSelection) invalidateRect(paletteContentBounds());

        if(wasDirty!=currentDocument().dirty()) {layoutDocumentTab();const auto rc=uiLogical(bounds());const auto l=workspaceLayout(rc);invalidateRect(uiPhysical(gfx::Rect(rc.x+Layout::edge,rc.y+Layout::documentY,rc.w-2*Layout::edge,Layout::projectTabHeight+Layout::frame)));}

        return true;

      }

      if(currentDocument().active() && msg->type()==ui::kMouseMoveMessage) {
        const auto revision=currentDocument().contentRevision();const auto snapped=gridSnapBrush(p);
        updateDynamicBrush(mouse,snapped);brushFeedback_.brushStrokeLast_=isoBrushStroke_?Point{isoBrushLast_.x,isoBrushLast_.y}:snapped;
        brushFeedback_.brushStrokePointer_=mouse->position();invalidateStrokePixels(revision);return true;
      }

      if(currentDocument().active() && msg->type()==ui::kMouseUpMessage && mouse->button()==strokeButton_) {
        const auto revision=currentDocument().contentRevision();
        const bool wasDirty=currentDocument().dirty();
        if(mouse->position()!=brushFeedback_.brushStrokePointer_){
          const auto snapped=gridSnapBrush(p);updateDynamicBrush(mouse,snapped);
          brushFeedback_.brushStrokeLast_=isoBrushStroke_?Point{isoBrushLast_.x,isoBrushLast_.y}:snapped;
        }

        auto baseline=currentDocument().strokeBaselinePoints();invalidateStrokePixels(revision);const bool changed=([&]{Document::HistoryLabelScope historyLabel(currentDocument(),currentTools().eraser?U"橡皮擦":U"绘制");return currentDocument().commitStroke();})();

        if(changed){publishNativeStroke(*this,currentDocument().identity(),activeRailTool());usageStatistics_.recordDrawing(true,std::max<usage::Milliseconds>(1,usage::now()-usageStrokeStarted_));}usageStrokeStarted_=0;

        if(ordinaryBrushTool() && (changed || !brushLineAnchor())){const auto last=brushFeedback_.brushStrokeLast_;const auto local=repeat::wrap({double(last.x),double(last.y)},currentDocument().width(),currentDocument().height(),tileRepeatIdentity_==currentDocument().identity()?currentView().tileRepeat:repeat::Mode::Off);brushFeedback_.brushLineAnchors_[currentTools().eraser?1:0]=BrushLineAnchor{{int(local.x),int(local.y)},currentDocument().identity(),currentDocument().revision(),currentDocument().activeMaskId().empty()?currentDocument().layer().id:currentDocument().activeMaskId(),currentDocument().frame().id,{},true,std::move(baseline)};}

        finishBrushStrokeUi(changed,wasDirty);

        return true;}

    }

    return ui::Widget::onProcessMessage(msg);
  } catch(const std::exception& error) {
    // Painting/layout failures are not safely recoverable as input failures.
    // A rejected input must not escape manager.run and destroy the document.
    if(msg->type()!=ui::kMouseDownMessage&&msg->type()!=ui::kMouseUpMessage&&
       msg->type()!=ui::kMouseMoveMessage&&msg->type()!=ui::kMouseWheelMessage&&msg->type()!=ui::kDoubleClickMessage&&
       msg->type()!=ui::kKeyDownMessage&&msg->type()!=ui::kKeyUpMessage)throw;
    try {
      diagnostics::recordGlobal("error","editor.input-recovered",{{"message",std::string(error.what())},
        {"event",std::int64_t(msg->type())},{"tool",activeRailTool()},
        {"canvasWidth",std::int64_t(currentDocument().width())},
        {"canvasHeight",std::int64_t(currentDocument().height())},
        {"memoryBudget",std::int64_t(raster_memory::byteLimit())}});
    }catch(...){}
    try{cancelStroke();}catch(const std::exception& cleanup){
      try{diagnostics::recordGlobal("error","editor.input-cleanup",{{"message",std::string(cleanup.what())}});}catch(...){}
    }
    if(hasCapture())releaseMouse();
    try{status_=U"操作未完成："+unicodeText(error.what());refresh();}catch(...){}
    return true;
  }
}

}
