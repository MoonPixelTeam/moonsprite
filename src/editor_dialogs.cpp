#include "native_folder_picker.h"
#include "native_export_animation.h"
#include "editor_timeline_rows.h"
#include "loop_dialog_language.h"
#include "native_control_motion.h"
#include "native_repaint_profile.h"
#include "lua_script_numeric_widgets.h"
#include "ui/property.h"
#include "native_tooltip_policy.h"
#include "native_ui_motion_layers.h"
#include "tablet_input_pad.h"
#include "editor_key_display.h"
#include "editor.h"
#include "floating_column_surface.h"
#include "brush_preference_write.h"
#include "replacement_history_label.h"
#include "layer_property_preview.h"
#include "javascript_text.h"
#include "native_preferences_language.h"
#include "native_menu_language.h"
#include "native_progress_motion.h"
#include "native_ui_content_motion.h"
#include "native_session_state.h"
#include "editor_theme.h"
#include "native_preference_search.h"
#include "native_text_case.h"
#include <icu.h>
#include "brush_library_delete_dialog.h"
#include "ui_frame_capture.h"
#include "save_format_dialog.h"
#include "native_extension_bridge.h"
#include "native_canvas_color_sampling.h"
#include "native_global_color_drag.h"
#include "indexed_color_adjustment.h"
#include <tuple>
#include "webp_export.h"
#include "recent_export_paths.h"
#include "pixel_text_area.h"
#include <shlobj.h>
#include "ui/fit_bounds.h"
#include <winrt/Windows.Data.Json.h>
#include "image_resize_task.h"
#include "quick_command_drag_handle.h"
#include "layer_compositor.h"
#include "canvas_resize_dialog.h"
#include "ui/system.h"
#include "filter_preset_dialog.h"
#include "filter_preview_controllers.h"
#include "curve_editor_native.h"
#include "sprite_sheet_preview.h"
#include "preview_task.h"
#include "document_snapshot.h"
#include "ui/tooltips.h"
#include "ui/message_loop.h"
#include "loop_number_entry.h"
#include "frame_duration_palette_entry.h"
#include "preview_panel.h"
#include "floating_panel_geometry.h"
#include "dialog_background.h"
#include "gradient_stops_track.h"
#include "interaction_profile.h"
#include "lua_script_service.h"
#include "extension_preferences.h"
#include "extension_menu_adapter.h"
#include "color_overlay_dialog.h"
#include "timelapse_session.h"
#include "sheet_import_preview.h"
#include "sheet_import_language.h"
#include "palette_extraction_language.h"

namespace moon::editor {
void moveEmbeddedDialogBackdrop(Editor& owner,const gfx::Rect& frame);
namespace {
struct ToolStatusGesture final:ui::Property {
  std::optional<TransformPoint> start;
  ToolStatusGesture():ui::Property("moonsprite.tool-status-gesture"){}
};
}
void observeToolStatusGesture(ui::Widget& owner,ui::Message* message,TransformPoint point,bool canvas){
  auto state=std::dynamic_pointer_cast<ToolStatusGesture>(owner.getProperty("moonsprite.tool-status-gesture"));
  if(message->type()==ui::kMouseDownMessage&&canvas){auto mouse=static_cast<ui::MouseMessage*>(message);if(mouse->left()||mouse->right()){if(!state){state=std::make_shared<ToolStatusGesture>();owner.setProperty(state);}state->start=point;}}
  if(state&&(message->type()==ui::kMouseUpMessage||message->type()==ui::kFocusLeaveMessage))state->start.reset();
}
namespace {
struct ExtensionExportControls final:ui::Property {
 struct Control{std::string owner,id;PixelSwitch* widget;std::string tooltip;};std::vector<Control> controls;ui::TooltipManager tips;
 ExtensionExportControls():ui::Property("moonsprite.extension-export-controls"){}
};
std::vector<extension::ExportDialogOption> extensionExportOptions(const ui::Widget& owner){auto bridge=nativeExtensionBridge(owner);return bridge&&bridge->active&&bridge->exportOptions?bridge->exportOptions():std::vector<extension::ExportDialogOption>{};}
int extensionExportHeight(const ui::Widget& owner){const auto count=extensionExportOptions(owner).size();return count?int(count)*(textControlHeight+UiSpacing::related)+UiSpacing::group:0;}
std::u32string exportText(ui::Widget& owner,const char* key){return preferenceMessage(owner,unicodeText(key));}
// SaveProgressOverlay uses the captured save/saveAs kind for running and complete phases.
struct SaveFeedbackText {
 std::u32string title,body,meta;int width,height;std::vector<std::u32string> bodyRows,metaRows;
 static std::vector<std::u32string> wrap(const PixelFont& font,const std::u32string& text,int width){std::vector<std::u32string> rows;std::u32string line;for(auto ch:text){if(ch==U'\n'||(!line.empty()&&font.measure(line+ch)>std::max(1,width))){rows.push_back(line);line.clear();if(ch==U'\n')continue;}line+=ch;}if(!line.empty())rows.push_back(line);return rows;}
 SaveFeedbackText(ui::Widget& owner,const PixelFont& font,bool complete,int available=0){const bool saveAs=bool(owner.getProperty("moonsprite.save-as-feedback"));title=preferenceMessage(owner,saveAs?U"workspace.saveAs.progressTitle":U"workspace.save.progressTitle");body=preferenceMessage(owner,complete?(saveAs?U"workspace.saveAs.progressDone":U"workspace.save.progressDone"):U"workspace.save.encodingProject");meta=preferenceMessage(owner,complete?U"app.progress.complete":U"app.progress.processing");width=available?available:std::max(184,std::max(font.measure(title)+36,std::min(230,font.measure(body)+34)));bodyRows=wrap(font,body,width-34);metaRows.clear();const int bodyHeight=std::max(16,12*int(bodyRows.size()));height=DialogLayout::bodyTop+bodyHeight+16+DialogLayout::inset;}
};
struct LayerPropertyTitleState final:ui::Property {bool group=false,allGroups=false;std::size_t count=1;std::vector<std::string> selection;std::uint64_t identity=0;PixelCheckbox* cumulative=nullptr;LayerPropertyTitleState():ui::Property("moonsprite.layer-property-title"){};};
int groupPropertyExtra(const ui::Widget& owner,const PixelFont& font,int width){auto state=std::dynamic_pointer_cast<LayerPropertyTitleState>(owner.getProperty("moonsprite.layer-property-title"));if(!state||!state->allGroups)return 0;return 26+int(preferenceLines(font,preferenceMessage(const_cast<ui::Widget&>(owner),U"layers.cumulativeBlendDescription"),std::max(1,width-12)).size())*11;}
std::u32string layerPropertyTitle(ui::Widget& owner,const std::u32string& name){auto state=std::dynamic_pointer_cast<LayerPropertyTitleState>(owner.getProperty("moonsprite.layer-property-title"));auto title=preferenceMessage(owner,state&&state->count>1?U"layers.multipleProperties":state&&state->group?U"layers.groupProperties":U"layers.layerPropertiesNamed");if(auto at=title.find(U"{name}");at!=std::u32string::npos)title.replace(at,6,name);return title;}

// This caller requests ColorValueControl dismissOnFocusLoss even after dragging.
// Keep dismissal filters separate from the shared picker's sampling filters.
class ReplacementColorDismiss final:public ui::Widget {
 ColorEditorPopup& editor_;PixelButton& trigger_;bool watching_=false;
 void watch(bool value){if(watching_==value)return;watching_=value;if(value)editor_.setClickBehavior(ui::PopupWindow::ClickBehavior::DoNothingOnClick);for(auto type:{ui::kFocusLeaveMessage,ui::kMouseDownMessage})if(value)ui::Manager::getDefault()->addMessageFilter(type,this);else ui::Manager::getDefault()->removeMessageFilter(type,this);}
public:ReplacementColorDismiss(ColorEditorPopup& editor,PixelButton& trigger):ui::Widget(ui::kGenericWidget),editor_(editor),trigger_(trigger){editor_.Open.connect([this](ui::Event&){watch(true);});editor_.Close.connect([this](ui::CloseEvent&){watch(false);});}~ReplacementColorDismiss(){watch(false);}
 bool onProcessMessage(ui::Message* msg)override{if(!editor_.isVisible()||editor_.sampling())return false;bool dismiss=msg->type()==ui::kFocusLeaveMessage&&!static_cast<ui::FocusMessage*>(msg)->newFocus();if(msg->type()==ui::kMouseDownMessage){const auto mouse=static_cast<ui::MouseMessage*>(msg);const auto p=mouse->positionForDisplay(editor_.display());dismiss=!editor_.bounds().contains(p)&&!trigger_.bounds().contains(p);}if(dismiss){ui::KeyMessage escape(ui::kKeyDownMessage,ui::kKeyEsc,ui::kKeyNoneModifier,0,0);editor_.onProcessMessage(&escape);}return false;}
};
struct ReplaceFormState final:ui::Property {
 std::array<PixelButton*,2> colors{};PixelButton* direction=nullptr;std::array<std::unique_ptr<ReplacementColorDismiss>,2> dismissal;std::array<std::unique_ptr<ColorEditorPopup>,2> editors;std::vector<std::string> scopes;std::u32string targetStatus;ui::TooltipManager tips;
 ReplaceFormState():ui::Property("moonsprite.replace-form"){}
};
std::shared_ptr<ReplaceFormState> replaceForm(ui::Widget& owner){auto state=std::dynamic_pointer_cast<ReplaceFormState>(owner.getProperty("moonsprite.replace-form"));if(!state){state=std::make_shared<ReplaceFormState>();owner.setProperty(state);}return state;}
constexpr int replaceColorLabels=DialogLayout::bodyTop,replaceColorFields=replaceColorLabels+UiSpacing::labelHeight+DialogLayout::gap;
constexpr int replaceRangeField=replaceColorFields+textControlHeight+DialogLayout::group,replaceCountY=replaceRangeField+textControlHeight+DialogLayout::gap,replacePreviewY=replaceCountY+UiSpacing::labelHeight+DialogLayout::group,replaceRememberY=replacePreviewY;
// ImageResizeDialog keeps rounded percentages independently after scale detection.
struct ImageResizeFormState final:ui::Property {
 double percent[2]{100,100};int minimumLocale=-2,minimumWidth=360;std::array<ScriptNumberLabel*,4> labels{};ui::TooltipManager tips;
 ImageResizeFormState():ui::Property("moonsprite.image-resize-form"){}
};
std::shared_ptr<ImageResizeFormState> resizeForm(ui::Widget& owner){auto state=std::dynamic_pointer_cast<ImageResizeFormState>(owner.getProperty("moonsprite.image-resize-form"));if(!state){state=std::make_shared<ImageResizeFormState>();owner.setProperty(state);}return state;}
std::u32string resizeText(const ui::Widget& owner,const char* key){return preferenceMessage(const_cast<ui::Widget&>(owner),unicodeText(key));}
std::u32string resizeScaleTitle(const ui::Widget& owner){return resizeText(owner,"imageResize.scale");}
std::u32string resizeFound(const ui::Widget& owner,int scale,int width,int height){auto text=resizeText(owner,"imageResize.detectedScale");for(const auto& part:std::array<std::pair<std::u32string,int>,3>{{{U"{scale}",scale},{U"{width}",width},{U"{height}",height}}}){const auto at=text.find(part.first);if(at!=std::u32string::npos)text.replace(at,part.first.size(),unicodeText(std::to_string(part.second)));}return text;}
int resizeMinimumWidth(const ui::Widget& owner,const PixelFont& font){
 const int field=2*(font.measure(U"99999px")+12)+2*DialogLayout::inset+DialogLayout::gap;
 const int footer=2*DialogLayout::inset+DialogLayout::gap+std::max(66,font.measure(resizeText(owner,"common.cancel"))+16)+std::max(66,font.measure(resizeText(owner,"common.done"))+16);
 return std::max({footer,field,font.measure(resizeText(owner,"imageResize.title"))+38,font.measure(resizeText(owner,"imageResize.detectScale"))+30,font.measure(resizeText(owner,"imageResize.interpolation"))+12});
}
constexpr int resizePixelTitle=DialogLayout::bodyTop;
constexpr int resizePixelLabel=resizePixelTitle+UiSpacing::labelHeight+DialogLayout::group;
constexpr int resizePixelField=resizePixelLabel+UiSpacing::labelHeight+DialogLayout::gap;
constexpr int resizePercentTitle=resizePixelField+textControlHeight+DialogLayout::group;
constexpr int resizePercentLabel=resizePercentTitle+UiSpacing::labelHeight+DialogLayout::group;
constexpr int resizePercentField=resizePercentLabel+UiSpacing::labelHeight+DialogLayout::gap;
constexpr int resizeDetectY=resizePercentField+textControlHeight+DialogLayout::group;
constexpr int resizeStatusY=resizeDetectY+textControlHeight+DialogLayout::gap;
constexpr int resizeMethodLabel=resizeStatusY+DialogLayout::group;
constexpr int resizeMethodY=resizeMethodLabel+UiSpacing::labelHeight+DialogLayout::gap;

// Single-file formats reuse the same snapshot/task/cancel boundary as batch
// exports. Waiting pumps the native UI, preserving existing caller sequencing.
struct OrdinaryExportCancelled final:std::exception {const char* what()const noexcept override{return "Export cancelled";}};
void writeOrdinaryExport(const Document& source,workspace::BatchExportTask& task,
 workspace::ExportProgress& visibleProgress,bool& exporting,bool& saving,bool& closePending,
 std::function<void()> refresh,std::function<void()> close,
 const std::filesystem::path& path,std::function<std::vector<std::uint8_t>(const Document&)> encode,
 std::optional<StaticImageExportOptions> png={}){
 if(!task.begin(source,1))throw std::runtime_error("Export already running");
 visibleProgress=task.progress();const auto job=visibleProgress;const auto selection=source.selection();
 exporting=true;saving=true;
 struct Guard {std::function<void()> done;~Guard(){done();}} guard{[&]{exporting=false;saving=false;visibleProgress={};refresh();if(closePending){closePending=false;auto message=new ui::CallbackMessage(std::move(close));message->setRecipient(ui::Manager::getDefault());ui::Manager::getDefault()->enqueueMessage(message);}}};
 refresh();ui::MessageLoop loop(ui::Manager::getDefault());loop.pumpMessages();
 while(task.capturing()){
  auto captured=task.capture(source,std::chrono::steady_clock::now()+std::chrono::milliseconds(2));
  if(captured.kind==workspace::BatchExportTask::Capture::Cancelled)throw OrdinaryExportCancelled{};
  if(captured.kind==workspace::BatchExportTask::Capture::Failed)throw std::runtime_error(captured.error);
  if(captured.kind==workspace::BatchExportTask::Capture::Ready){
   auto snapshot=std::make_shared<DocumentSnapshot>(std::move(*captured.snapshot));
   task.launch([snapshot,selection,path,encode=std::move(encode),png](workspace::ExportProgress progress){
    if(progress.cancelled())return workspace::BatchExportTask::Result{workspace::BatchExportTask::Result::Cancelled,0,{}};
    auto copy=std::make_unique<Document>(snapshot->finish());copy->previewSelection(selection);
    if(png){
     if(!writeStaticImagePngAtomic(path,*copy,*png,[&]{return progress.cancelled();}))
      return workspace::BatchExportTask::Result{workspace::BatchExportTask::Result::Cancelled,0,{}};
    }else{
     auto bytes=encode(*copy);
     if(progress.cancelled())return workspace::BatchExportTask::Result{workspace::BatchExportTask::Result::Cancelled,0,{}};
     writeExportBytesAtomic(path,bytes);
    }
    progress.report(1);return workspace::BatchExportTask::Result{workspace::BatchExportTask::Result::Succeeded,1,{}};
   });
  }else loop.pumpMessages();
 }
 for(;;){
  if(auto result=task.poll()){
   if(result->kind==workspace::BatchExportTask::Result::Failed)throw std::runtime_error(result->error);
   if(result->kind==workspace::BatchExportTask::Result::Cancelled||job.cancelled())throw OrdinaryExportCancelled{};
   return;
  }
  loop.pumpMessages();std::this_thread::sleep_for(std::chrono::milliseconds(1));
 }
}
std::shared_ptr<PreferenceSearchState> preferenceSearch(ui::Widget* editor){return std::dynamic_pointer_cast<PreferenceSearchState>(editor->getProperty("moonsprite.preference-search"));}

bool preferenceSearchUnmatched(ui::Widget* editor,const preferences::Item& item){
 const auto search=preferenceSearch(editor);if(!search||search->query.empty()||!search->dimSections[item.section])return false;
 std::u32string text=preferenceText(*editor,item.kind==preferences::Kind::Action?item.group:item.label);
 if(item.kind!=preferences::Kind::Action){for(const auto& option:item.options)text+=U" "+preferenceText(*editor,option);std::string key=item.id;for(const auto suffix:{".Select",".Number",".Text",".Color"})if(key.size()>=std::string(suffix).size()&&key.compare(key.size()-std::string(suffix).size(),std::string(suffix).size(),suffix)==0){key.resize(key.size()-std::string(suffix).size());break;}auto found=search->fields[item.section].find(U"@id:"+unicodeText(key));if(found==search->fields[item.section].end())found=search->fields[item.section].find(item.label);if(found!=search->fields[item.section].end())text+=U" "+found->second;}
 return !search->matches(std::move(text));
}
bool extensionActionStartsRow(std::string_view id){
 return id=="extensions.preferences.extensions.add"||id=="extensions.app.menu.file.openScriptFolder";
}
bool extensionActionEndsRow(std::string_view id){
 return id=="extensions.preferences.extensions.openFolder"||id=="extensions.common.refresh";
}
int extensionActionHeight(const PixelFont& font,ui::Widget& owner,int width){
 int height=textControlHeight;
 static const auto actions=[]{
  std::vector<const preferences::Item*> result;
  for(const auto& action:preferences::catalog())if(extensionActionStartsRow(action.id)||extensionActionEndsRow(action.id))result.push_back(&action);
  return result;
 }();
 for(auto action:actions)height=std::max(height,int(preferenceLines(font,preferenceText(owner,action->label),std::max(1,width-12)).size())*11+8);
 return height;
}
bool extensionPlaceholder(const char* id){return std::string(id)=="extensions.preferences.extensions.enable"||std::string(id)=="extensions.uninstall"||std::string(id)=="extensions.script.delete";}
std::shared_ptr<ExtensionPreferencesProperty> extensionPanel(ui::Widget* editor){return std::dynamic_pointer_cast<ExtensionPreferencesProperty>(editor->getProperty("moonsprite.extension-preferences"));}
// NumberInput.tsx resets its local draft only when the controlled value changes.
struct PreferenceNumberValue final:ui::Property {
 std::string value;
 explicit PreferenceNumberValue(std::string v):ui::Property("moonsprite.preference-number-value"),value(std::move(v)){}
};
void syncPreferenceNumber(PixelEntry& entry,const std::string& value){
 auto previous=std::dynamic_pointer_cast<PreferenceNumberValue>(entry.getProperty("moonsprite.preference-number-value"));
 if(!previous||previous->value!=value){entry.setText(value);entry.setProperty(std::make_shared<PreferenceNumberValue>(value));}
}
struct PreferenceColorEditor : ui::Property {
 PixelButton* trigger=nullptr;std::unique_ptr<ColorEditorPopup> popup;bool closing=false,suppressChanges=false;
 PreferenceColorEditor():ui::Property("moonsprite.preference-color-editor"){}
 void close(bool publish=false){
   if(closing||!popup||!popup->isVisible())return;
   closing=true;suppressChanges=!publish;
   try{popup->finishSampling();popup->closeWindow(nullptr);}
   catch(...){closing=false;suppressChanges=false;throw;}
   closing=false;suppressChanges=false;
 }
};
void syncPreferenceColorEntry(PixelEntry& entry){
 if(auto color=std::dynamic_pointer_cast<PreferenceColorEditor>(entry.getProperty("moonsprite.preference-color-editor"))){
   Pixel value;if(pickerParseRgbaHex(unicodeText(entry.text()),value)){
     color->trigger->swatch=value;color->trigger->invalidate();
     if(!color->closing&&color->popup&&color->popup->isVisible())color->popup->receiveColor(value);
   }
 }
}
struct PreferencePresetEditor : ui::Property {
 int index=-1;bool closing=false;ColorEditorPopup* observedPopup=nullptr;
 PreferencePresetEditor():ui::Property("moonsprite.preference-preset-editor"){}
};
std::shared_ptr<PreferencePresetEditor> preferencePresetEditor(ui::Widget& owner){
 auto state=std::dynamic_pointer_cast<PreferencePresetEditor>(owner.getProperty("moonsprite.preference-preset-editor"));
 if(!state){state=std::make_shared<PreferencePresetEditor>();owner.setProperty(state);}return state;
}
void closePreferencePresetEditor(ui::Widget& owner,ColorEditorPopup* popup,bool publish=false){
 auto state=preferencePresetEditor(owner);if(state->closing||state->index<0)return;
 state->closing=true;if(!publish)state->index=-1;
 try{if(popup&&popup->isVisible()){popup->finishSampling();popup->closeWindow(nullptr);}}
 catch(...){state->index=-1;state->closing=false;throw;}
 state->index=-1;state->closing=false;
}
struct QuickPreferenceHandle : ui::Property {
 QuickCommandDragHandle* handle;
 explicit QuickPreferenceHandle(QuickCommandDragHandle* h):ui::Property("moonsprite.quick-preference-handle"),handle(h){}
};
std::vector<std::size_t> quickPreferenceOrder(const std::vector<quick::Bar>& bars,const std::vector<color_editor::Mode>& modes){
 std::vector<std::size_t> order;const auto& rows=preferences::catalog();
 static const auto commandRows=[] {std::map<std::string,std::size_t> result;const auto& catalog=preferences::catalog();for(std::size_t i=0;i<catalog.size();++i)result[catalog[i].id]=i;return result;}();
 for(std::size_t i=0;i<rows.size();++i){const std::string key=rows[i].id;if(key.rfind("quickCommands.bar",0)==0&&key.find(".command.")!=std::string::npos)continue;
  if(color_editor::preferenceIndex(key)>=0){if(key=="colorLayers.mode.0")for(const auto& mode:modes)order.push_back(commandRows.at("colorLayers.mode."+std::to_string(color_editor::catalogIndex(mode.id))));continue;}
  order.push_back(i);
  if(key.rfind("quickCommands.bar",0)==0&&key.find(".collapse")!=std::string::npos){const auto b=key[17]-'0';for(auto& c:bars[b].commands){const auto id="quickCommands.bar"+std::to_string(b)+".command."+c.id;if(auto at=commandRows.find(id);at!=commandRows.end())order.push_back(at->second);}}}
 return order;
}
}

void Editor::openFilterPreset(FilterPreset preset,int verify,bool initialLcd){
 if(initialLcd&&smoke_&&!verify)verify=2;
 if(!documentOpen_||homeOpen_||pending_!=Pending::None||(currentDocument().active()&&!currentDocument().floating()))return;
 const bool lcdAvailable=currentDocument().timelineSelection().layers.size()==1;if(initialLcd&&!lcdAvailable)return;
 currentDocument().commitFloatingPaste();cancelStroke();currentPlayback().playing=false;if(!currentDocument().beginFilterPreview())return;
 workspace::PresetFilterPreviewController controller(currentDocument().identity());
 const auto previewOwner=std::weak_ptr<Document>(activeDocument_);
 auto repaintPreview=[this]{
  invalidateRect(canvasViewport());
  if(previewPanel_&&previewPanel_->isVisible())previewPanel_->invalidate();
 };
 auto preview=[&](std::optional<PresetFilterOptions> options){if(controller.finished())return;controller.preview(currentDocument(),options);repaintPreview();};
 auto apply=[&](PresetFilterOptions options){controller.apply(currentDocument(),options);repaintPreview();};
 auto poll=[&]()->std::optional<bool>{auto result=controller.poll(currentDocument());if(result.changed)repaintPreview();return result.applied;};
 auto cleanup=[&]{if(auto owner=previewOwner.lock())controller.end(*owner);else controller.end();refresh();};
 try{
  configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));PresetFilterDialog popup(font_,skin_,toolIcons_,preset,preview,apply,poll,lcdAvailable,initialLcd,preferencesLanguage(*this));popup.setDisplay(display(),false);const int width=popup.preferredWidth()*uiScale,height=popup.preferredHeight(width);const auto view=canvasViewport();popup.setBounds({view.x+(view.w-width)/2,view.y+(view.h-height)/2,width,height});
  ui::Timer timer(70,&popup);int phase=0;const auto started=std::chrono::steady_clock::now();if(verify){timer.Tick.connect([&]{if(std::chrono::steady_clock::now()-started>std::chrono::seconds(10))throw std::runtime_error("Filter dialog worker timed out");if(phase==0){if(verify==3){popup.smokeLanguage();popup.smokeStep(2);timer.stop();return;}if(initialLcd)popup.smokeLcdStep(0);else popup.smokeStep(0);phase=1;}else if(phase==1&&!controller.busy()){if(initialLcd)popup.smokeLcdStep(1);else popup.smokeStep(1);phase=2;}else if(phase==2&&controller.published()){writeSmokeFrame(popup.display()->nativeSurface().get(),assets_.parent_path()/(initialLcd?"lcd-filter-dialog-smoke.bmp":"filter-presets-smoke.bmp"));if(initialLcd)popup.smokeLcdStep(verify==1?2:3);else popup.smokeStep(verify==1?2:3);phase=3;timer.stop();}});timer.start();}
  popup.openWindowInForeground();timer.stop();cleanup();
 }catch(...){cleanup();throw;}requestFocus();
}

void Editor::openCanvasResize(int verify){
 if(!documentOpen_||homeOpen_||pending_!=Pending::None||(currentDocument().active()&&!currentDocument().floating()))return;
 if(!currentDocument().floating())cancelStroke();currentPlayback().playing=false;const auto identity=currentDocument().identity(),revision=currentDocument().revision(),history=currentDocument().historySize();const bool dirty=currentDocument().dirty();
 auto clear=[&]{canvasResizePreview_.reset();canvasResizeIdentity_=canvasResizeRevision_=0;invalidateRect(canvasViewport());};
 auto valid=[&]{return currentDocument().identity()==identity&&currentDocument().revision()==revision;};
 auto rect=[&](const CanvasResizeDraftValue& v)->std::optional<gfx::Rect>{if(!valid())return {};const double z=canvasScale();auto coordinate=[](double n){return int(std::clamp(std::floor(n+.5),-10000000.,10000000.));};const int x=coordinate(currentView().canvas.x-double(v.offsetX)*z),y=coordinate(currentView().canvas.y-double(v.offsetY)*z),right=coordinate(currentView().canvas.x+(double(v.width)-v.offsetX)*z),bottom=coordinate(currentView().canvas.y+(double(v.height)-v.offsetY)*z);return gfx::Rect(x,y,std::max(1,right-x),std::max(1,bottom-y));};
 auto hit=[&](gfx::Point p){if(!valid()||!canvasResizePreview_||!canvasViewport().contains(p))return -1;const auto v=*canvasResizePreview_;const auto r=rect({v[0],v[1],v[2],v[3]});if(!r)return -1;const auto q=currentView().rotation.inverse({double(p.x),double(p.y)},canvasRotationPivot());return canvasResizePreviewHit(q.x,q.y,r->x,r->y,r->x2(),r->y2(),8.*uiScale);};
 auto previewCursor=[&](gfx::Point p)->const char*{const int edge=hit(p);if(edge<0)return canvasViewport().contains(p)?"move":"default";if(!edge)return "move";const auto direction=currentView().rotation.forward({edge&1?-1.:edge&2?1.:0.,edge&4?-1.:edge&8?1.:0.},{0,0});const int bucket=(int(std::floor(std::atan2(direction.y,direction.x)*180/3.141592653589793/45+.5))%4+4)%4;return bucket==0?"ew-resize":bucket==1?"nwse-resize":bucket==2?"ns-resize":"nesw-resize";};
 CanvasResizeDialog* activePopup=nullptr;VirtualCanvasRect panBefore;
 CanvasResizeDialog popup(font_,skin_,toolIcons_,currentDocument().width(),currentDocument().height(),[&](std::optional<CanvasResizeDraftValue> v){if(!v||!valid()){clear();return;}canvasResizePreview_=std::array<int,4>{v->width,v->height,v->offsetX,v->offsetY};canvasResizeIdentity_=identity;canvasResizeRevision_=revision;invalidateRect(canvasViewport());if(verify&&(currentDocument().historySize()!=history||currentDocument().dirty()!=dirty))throw std::runtime_error("Canvas resize preview edited document");},[&](const CanvasResizeDraft& d){if(!valid())return false;const auto v=d.value;const bool applied=currentDocument().resizeCanvas(v.width,v.height,d.anchor,v.offsetX,v.offsetY,d.trimOutside,currentView().pivot);if(applied){const double scale=canvasScale();currentView().canvas.x-=v.offsetX*scale;currentView().canvas.y-=v.offsetY*scale;currentView().canvas.w=v.width*scale;currentView().canvas.h=v.height*scale;clear();constrainCanvas();refresh();}return applied;},[&](gfx::Point p)->std::optional<gfx::Point>{if(!valid()||(!canvasViewport().contains(p)&&!(activePopup&&activePopup->hasCapture())))return {};const auto q=transformCanvasPoint(p);return gfx::Point(int(std::clamp(std::floor(q.x),-10000000.,10000000.)),int(std::clamp(std::floor(q.y),-10000000.,10000000.)));},rect);
 activePopup=&popup;popup.setCanvasNavigation([&](const ui::MouseMessage& m){if(valid()&&runtimePreferences_.flag("editing.wheelZoomEnabled")&&m.wheelDelta().y)zoomCanvas(m.position(),m.wheelDelta().y<0?1:-1);updateNavigationCursor();},previewCursor,[&](gfx::Point delta,int phase){if(!valid())return;if(phase==0){panBefore=currentView().canvas;return;}currentView().canvas=panBefore;if(phase!=3){panCanvasDisplay(delta.x,delta.y);constrainCanvas();}invalidateRect(canvasViewport());if(phase>=2)saveDocumentView();},hit,[this]{updateNavigationCursor();});popup.setLanguage(verify?0:runtimePreferences_.index("general.language.Select"));popup.setDisplay(display(),false);const auto view=canvasViewport();const int width=std::max(180*uiScale,popup.minimumDialogSize(0).w);const auto height=popup.minimumDialogSize(width).h;const auto area=display()->bounds();popup.setBounds(initialDialogBounds(area,view,{width,height},true,12*uiScale));
  ui::Timer timer(50,&popup);if(verify){timer.Tick.connect([&]{timer.stop();if(verify==1){const auto previous=popup.bounds();popup.setBounds({canvasViewport().x2()+20,previous.y,previous.w,previous.h});const auto at=canvasViewport().center();const auto zoom=currentView().zoom;const auto draft=canvasResizePreview_;ui::MouseMessage wheel(ui::kMouseWheelMessage,os::PointerType::Mouse,ui::kButtonNone,ui::kKeyNoneModifier,at,gfx::Point(0,-1));wheel.setDisplay(display());if(!popup.onProcessMessage(&wheel)||currentView().zoom==zoom||canvasResizePreview_!=draft||currentDocument().historySize()!=history)throw std::runtime_error("Canvas resize modal wheel must zoom view without editing draft/history");setCanvasZoom(at,zoom);const auto panOrigin=currentView().canvas;auto panEvent=[&](ui::MessageType type,gfx::Point point,ui::MouseButton button){ui::MouseMessage event(type,os::PointerType::Mouse,button,ui::kKeyNoneModifier,point);event.setDisplay(display());return popup.onProcessMessage(&event);};if(!panEvent(ui::kMouseDownMessage,at,ui::kButtonMiddle)||!popup.hasCapture())throw std::runtime_error("Canvas resize middle pan press/capture missing");panEvent(ui::kMouseMoveMessage,at+gfx::Point(24,18),ui::kButtonMiddle);if(currentView().canvas==panOrigin||std::string(popup.geometryCursor(at))!="grabbing")throw std::runtime_error("Canvas resize middle pan did not move view");panEvent(ui::kMouseUpMessage,at+gfx::Point(24,18),ui::kButtonMiddle);if(popup.hasCapture()||canvasResizePreview_!=draft||currentDocument().historySize()!=history)throw std::runtime_error("Canvas resize pan edited draft/history or leaked capture");currentView().canvas=panOrigin;invalidateRect(canvasViewport());const auto savedView=currentView().canvas;const auto savedRotation=currentView().rotation;popup.setProperty(std::make_shared<ui::Property>("moonsprite.canvas-resize-check"));const auto savedMouse=ui::get_mouse_position();
for(const auto point:{canvasViewport().origin()+gfx::Point(2,2),gfx::Point(canvasViewport().x2()-2,canvasViewport().y+2),gfx::Point(canvasViewport().x+2,canvasViewport().y2()-2)})if(hit(point)<0&&(std::string(previewCursor(point))!="move"||std::string(popup.geometryCursor(point))!="move"||std::string(cursorAt(point))!="move"))throw std::runtime_error("Canvas resize background must use move cursor");
for(double scale:{.0625,.25,.75,1.,1.5,4.,16.,64.})for(double angle:{0.,37.,90.}){
 currentView().zoom=scale;currentView().canvas={double(at.x)-currentDocument().width()*canvasScale()/2,double(at.y)-currentDocument().height()*canvasScale()/2,std::round(currentDocument().width()*canvasScale()),std::round(currentDocument().height()*canvasScale())};currentView().rotation.degrees=angle;
 const auto box=rect({(*draft)[0],(*draft)[1],(*draft)[2],(*draft)[3]});if(!box)throw std::runtime_error("Canvas resize test missing preview");
 for(const auto local:{gfx::Point(box->x,box->y),gfx::Point(box->x2(),box->y),gfx::Point(box->x,box->y2()),gfx::Point(box->x2(),box->y2()),gfx::Point(box->x+box->w/2,box->y),gfx::Point(box->x+box->w/2,box->y2()),gfx::Point(box->x,box->y+box->h/2),gfx::Point(box->x2(),box->y+box->h/2)}){const auto rotated=currentView().rotation.forward({double(local.x),double(local.y)},canvasRotationPivot());const gfx::Point point(int(std::lround(rotated.x)),int(std::lround(rotated.y)));if(!canvasViewport().contains(point))continue;if(hit(point)<1||std::string(previewCursor(point))=="default"||std::string(popup.geometryCursor(point))!=previewCursor(point)||std::string(cursorAt(point))!=previewCursor(point))throw std::runtime_error("Canvas resize zoom/rotation hover mismatch scale="+std::to_string(scale));
 const auto cursorKey=std::string("moonsprite.checked-cursor.")+previewCursor(point);popup.removeProperty(cursorKey);ui::set_mouse_position(point,display());manager()->_updateMouseWidgets();updateNavigationCursor();if(!popup.hasProperty(cursorKey))throw std::runtime_error("Canvas resize actual modal cursor routing mismatch scale="+std::to_string(scale));
 const auto value=canvasResizePreview_;if(!panEvent(ui::kMouseDownMessage,point,ui::kButtonLeft)||!popup.hasCapture())throw std::runtime_error("Canvas resize visible edge not captured");if(std::string(popup.geometryCursor(point+gfx::Point(2000,2000)))!=previewCursor(point))throw std::runtime_error("Canvas resize drag cursor changed outside canvas");ui::KeyMessage escape(ui::kKeyDownMessage,ui::kKeyEsc,ui::kKeyNoneModifier,0,0);popup.onProcessMessage(&escape);if(popup.hasCapture()||canvasResizePreview_!=value)throw std::runtime_error("Canvas resize edge cancel changed draft");}
}
currentView().rotation=savedRotation;currentView().zoom=zoom;currentView().canvas=savedView;SetCursorPos(savedMouse.x,savedMouse.y);
const auto edge=canvasDocumentToDisplay({0.,currentDocument().height()/2.});if(canvasViewport().contains(edge)&&std::string(popup.geometryCursor(edge))=="default")throw std::runtime_error("Canvas resize preview edge cursor missing");popup.setBounds(previous);}if(verify==1)popup.smokeLanguages([&](int locale){if(locale==1||locale==4){manager()->flushRedraw();manager()->dispatchMessages();manager()->flipAllDisplays();writeSmokeFrame(popup.display()->nativeSurface().get(),assets_.parent_path()/("canvas-resize-language-"+std::to_string(locale)+".bmp"));}});if(verify>=3){unsigned images=0;popup.smokeLarge(verify==4,[&]{manager()->flushRedraw();manager()->dispatchMessages();manager()->flipAllDisplays();writeSmokeFrame(popup.display()->nativeSurface().get(),assets_.parent_path()/(images++?"canvas-resize-large-smoke.bmp":"canvas-resize-large-invalid-smoke.bmp"));});}else popup.smoke(verify==2,[&]{writeSmokeFrame(popup.display()->nativeSurface().get(),assets_.parent_path()/"canvas-resize-smoke.bmp");});});timer.start();}
 try{popup.openWindowInForeground();}catch(...){clear();throw;}clear();requestFocus();
}


std::vector<std::string> Editor::replaceTargets()const{if((replaceScope_=="selection"||replaceScope_=="layer")&&!currentDocument().activeMaskId().empty())return {currentDocument().activeMaskId()};std::vector<std::string> ids;const auto& state=currentDocument().timeline().state();int start=-1,end=-1;if(replaceScope_.rfind("loop-section:",0)==0){auto it=std::find_if(state.loopSections.begin(),state.loopSections.end(),[this](const auto& l){return l.id==replaceScope_.substr(13);});if(it!=state.loopSections.end()){auto range=timeline::loopRange(state,*it);start=range.start;end=range.end;}}

    for(const auto& c:state.cels){bool include=replaceScope_=="document" || ((replaceScope_=="selection" || replaceScope_=="layer") && c.layerId==currentDocument().layer().id && c.frameId==currentDocument().frame().id) || (replaceScope_=="layers" && std::find(currentDocument().timelineSelection().layers.begin(),currentDocument().timelineSelection().layers.end(),c.layerId)!=currentDocument().timelineSelection().layers.end()) || (replaceScope_=="frames" && std::find(currentDocument().selectedFrames().begin(),currentDocument().selectedFrames().end(),c.frameId)!=currentDocument().selectedFrames().end()) || (replaceScope_=="cells" && std::find(currentDocument().timelineSelection().cels.begin(),currentDocument().timelineSelection().cels.end(),c.id)!=currentDocument().timelineSelection().cels.end());if(start>=0){auto it=std::find_if(state.frames.begin(),state.frames.end(),[&](const auto& f){return f.id==c.frameId;});auto index=int(it-state.frames.begin());include=index>=start && index<=end;}if(include)ids.push_back(c.id);}return ids;}

void Editor::cancelReplacePreview(){currentDocument().cancelColorAdjustment();currentDocument().cancelPaletteReplacement();}

void Editor::updateReplaceUi(){
 auto state=replaceForm(*this);auto& d=currentDocument();const auto& timeline=d.timeline().state();const bool selection=d.selection().has_value();std::size_t count=0;bool ready=false;
 if(replaceScope_=="document"){count=timeline.layers.size();ready=true;}else if(replaceScope_=="layer"){count=1;ready=true;}else if(replaceScope_=="selection"){count=selection?1:0;ready=selection;}else if(replaceScope_=="layers"){count=d.timelineSelection().layers.size();ready=count>0;}else if(replaceScope_=="frames"){count=d.selectedFrames().size();ready=count>0;}else if(replaceScope_=="cells"){count=d.timelineSelection().cels.size();ready=count>0;}else if(replaceScope_=="palette"){count=std::count_if(d.palette().entries.begin(),d.palette().entries.end(),[](const auto& e){return e.id!=0;});ready=count>0;}
 std::vector<std::u32string> options{U"全局",U"选区",U"选择的图层",U"选中的帧",U"选中的单元格",U"色板"};state->scopes={"document","selection","layers","frames","cells","palette"};std::vector<std::string> hints{u8"替换项目内所有图层和帧中的匹配颜色。",u8"只替换当前活动内容中选区覆盖的匹配颜色。",u8"替换已选图层在所有帧中的匹配颜色。",u8"替换已选帧中所有图层的匹配颜色。",u8"只替换时间轴中已选单元格的匹配颜色。",u8"替换色板中与原颜色完全相同的色块。"};
 for(const auto& loop:timeline.loopSections){const auto id="loop-section:"+loop.id;state->scopes.push_back(id);options.push_back(U"循环节："+loop.name);const auto range=timeline::loopRange(timeline,loop);hints.push_back(utf8Text(loop.name)+u8"：第 "+std::to_string(range.start+1)+u8" 至 "+std::to_string(range.end+1)+u8" 帧，"+(loop.direction=="reverse"?u8"反向":u8"正向")+u8"，重复 "+(loop.repeatCount?std::to_string(*loop.repeatCount):u8"无限"));if(replaceScope_==id){ready=range.start>=0&&range.end>=range.start;count=ready?std::size_t(range.end-range.start+1)*timeline.layers.size():0;}}
 auto found=std::find(state->scopes.begin(),state->scopes.end(),replaceScope_);int selected=int(found-state->scopes.begin());if(found==state->scopes.end()){state->scopes.push_back(replaceScope_);options.push_back(replaceScope_=="layer"?U"当前图层":U"请先在图层或时间轴中选择对应内容。");hints.push_back(utf8Text(options.back()));}
 if(auto dropdown=dynamic_cast<PixelDropdown*>(replaceScopeButton_)){dropdown->setOptions(std::move(options));dropdown->optionTooltips=std::move(hints);dropdown->setSelectedIndex(selected);}
 state->targetStatus=ready?U"当前目标："+unicodeText(std::to_string(count))+U" 项":U"请先在图层或时间轴中选择对应内容。";
 Pixel a,b;const bool valid=parsePaletteHex(replaceInputs_[0]->text(),a)&&parsePaletteHex(replaceInputs_[1]->text(),b);discard_->setEnabled(ready&&valid&&replaceSource_!=replaceDestination_);
 for(int i=0;i<2;++i){state->colors[i]->swatch=i?replaceDestination_:replaceSource_;state->colors[i]->invalidate();replaceSample_[i]->active=replaceSampling_==i;}
 for(int i=0;i<2;++i)if(state->editors[i]&&state->editors[i]->isVisible())state->editors[i]->receiveColor(i?replaceDestination_:replaceSource_);
 if(auto toggle=dynamic_cast<PixelSwitch*>(replacePreviewButton_))toggle->setChecked(replacePreview_);if(auto toggle=dynamic_cast<PixelSwitch*>(replaceRememberButton_))toggle->setChecked(replaceRemember_);
}

void Editor::previewReplace(){cancelReplacePreview();updateReplaceUi();if(replaceSampling_<0&&discard_->isEnabled()){if(replaceScope_=="palette"){if(currentDocument().beginPaletteReplacement(replacePreview_?std::optional<Pixel>{replaceSource_}:std::nullopt))currentDocument().updatePaletteReplacement(replaceSource_,replaceDestination_,replacePreview_);}else{if(replacePreview_)setSharedColor(replaceSource_,false);if(currentDocument().beginColorReplacement(replaceTargets(),replaceScope_=="selection"))currentDocument().updateColorReplacement(replaceSource_,replaceDestination_,replacePreview_);}}saveReplacePreferences();refresh();}

void Editor::changeReplaceColor(int target,Pixel color,bool sampled){cancelReplacePreview();if(target==0){setSharedColor(color,false);replaceSource_=color;}else replaceDestination_=color;replaceInputs_[target]->setText(paletteHex(color));previewReplace();}

void Editor::beginReplaceSampling(int target){auto form=replaceForm(*this);for(auto& editor:form->editors)if(editor)editor->finishSampling();if(replaceSampling_==target){finishReplaceSampling();return;}if(replaceSampling_<0){cancelReplacePreview();replaceReturnTools_={currentTools().selectionTool,currentTools().shapeTool,currentTools().gradientTool,currentTools().fillTool,currentTools().handTool,currentTools().eraser,currentTools().eyedropperTool,eyedropperHeld_,currentTools().zoomTool};}replaceSampling_=target;currentTools().selectionTool=currentTools().shapeTool=currentTools().gradientTool=currentTools().fillTool=currentTools().handTool=currentTools().eraser=eyedropperHeld_=currentTools().zoomTool=false;currentTools().eyedropperTool=true;currentPlayback().playing=false;updateReplaceUi();requestFocus();layoutToolOptions();refresh();}

void Editor::finishReplaceSampling(){if(replaceSampling_<0 || replaceSamplingFinishing_)return;replaceSamplingFinishing_=true;endNativeCanvasColorSampling(*this);if(eyedropperGesture_.active())eyedropperGesture_.finish();if(hasCapture())releaseMouse();replaceSampling_=-1;currentTools().selectionTool=replaceReturnTools_[0];currentTools().shapeTool=replaceReturnTools_[1];currentTools().gradientTool=replaceReturnTools_[2];currentTools().fillTool=replaceReturnTools_[3];currentTools().handTool=replaceReturnTools_[4];currentTools().eraser=replaceReturnTools_[5];currentTools().eyedropperTool=replaceReturnTools_[6];eyedropperHeld_=replaceReturnTools_[7];currentTools().zoomTool=replaceReturnTools_[8];replaceSamplingFinishing_=false;layoutToolOptions();previewReplace();updateNavigationCursor();}

void Editor::openReplaceColor(){if(pending_!=Pending::None || currentDocument().active(false))return;if(!replaceLoaded_){std::ifstream in(palettePreferencePath().parent_path()/"color-replacement.txt");std::int64_t source=-1,destination=-1;if(!(in>>std::quoted(replaceScope_)>>replacePreview_>>replaceRemember_>>source>>destination)||source < -1||source>UINT32_MAX||destination < -1||destination>UINT32_MAX){replaceScope_="layers";replacePreview_=false;replaceRemember_=true;replaceSource_=currentDocument().palette().primary;replaceDestination_=currentDocument().palette().secondary;}else{replaceSource_=source<0?currentDocument().palette().primary:Pixel(source);replaceDestination_=destination<0?currentDocument().palette().secondary:Pixel(destination);}if(replaceScope_!="document"&&replaceScope_!="selection"&&replaceScope_!="layers"&&replaceScope_!="frames"&&replaceScope_!="cells"&&replaceScope_!="palette"&&replaceScope_.rfind("loop-section:",0)!=0)replaceScope_="layers";replaceLoaded_=true;}if(!replaceRemember_){replaceSource_=currentDocument().palette().primary;replaceDestination_=currentDocument().palette().secondary;}cancelStroke();currentPlayback().playing=false;pending_=Pending::ReplaceColor;menuBar_->setEnabled(false);replaceInputs_[0]->setText(paletteHex(replaceSource_));replaceInputs_[1]->setText(paletteHex(replaceDestination_));discard_->caption=U"替换";discard_->iconSkin=&toolIcons_;discard_->icon="refresh";discard_->iconWithCaption=true;keep_->caption=U"取消";discard_->setVisible(true);keep_->setVisible(true);dialogClose_->setVisible(true);previewReplace();refresh();}

void Editor::createReplaceControls(){for(const auto suffix:{"","-disabled"}){const auto name=std::string("replace-eyedropper")+suffix;toolIcons_.assets.patches[name]=importSkinPng(assets_/"tool-icons"/(std::string("tool-eyedropper-normal")+suffix+".png"),32);}for(int i=0;i<2;++i){auto input=new PixelEntry(font_,skin_);addChild(input);replaceInputs_[i]=input;input->setVisible(false);auto changed=[this,input,i]{Pixel color;if(parsePaletteHex(input->text(),color))changeReplaceColor(i,color);else discard_->setEnabled(false);};input->Change.connect(changed);input->blur=changed;input->accept=[this]{if(discard_->isEnabled())resolve(true);};input->cancel=[this]{resolve(false);};replaceSample_[i]=button(U"",[this,i]{beginReplaceSampling(i);});replaceSample_[i]->iconSkin=&toolIcons_;replaceSample_[i]->icon="replace-eyedropper";replaceSample_[i]->skinStyle="icon_button";replaceSample_[i]->setEnabled(true);replaceSample_[i]->setVisible(false);}

    auto state=replaceForm(*this);
    for(int i=0;i<2;++i){state->colors[i]=button(U"",[this,i]{auto state=replaceForm(*this);finishReplaceSampling();if(state->editors[i]&&state->editors[i]->isVisible()){state->editors[i]->finishSampling();state->editors[i]->closeWindow(nullptr);return;}if(!state->editors[i]){state->editors[i]=std::make_unique<ColorEditorPopup>(font_,skin_,toolIcons_,palettePreferencePath().parent_path()/(i?"replace-color-target-size.txt":"replace-color-source-size.txt"));state->dismissal[i]=std::make_unique<ReplacementColorDismiss>(*state->editors[i],*state->colors[i]);}if(state->editors[i]->isVisible())state->editors[i]->closeWindow(nullptr);std::vector<Pixel> palette;for(const auto& e:currentDocument().palette().entries)palette.push_back(e.color);state->editors[i]->setDisplay(display(),false);state->editors[i]->open(state->colors[i]->bounds(),bounds(),i?replaceDestination_:replaceSource_,i?U"替换为":U"初始颜色",palette,[this,i](Pixel color){if(pending_==Pending::ReplaceColor)changeReplaceColor(i,color);},[this,i](bool sampling){auto state=replaceForm(*this);setColorEditorSampling(sampling,state->editors[i].get());if(!sampling&&pending_==Pending::ReplaceColor)previewReplace();});state->editors[i]->canvasSamplingInput=[this](ui::Message* message){if(auto mouse=dynamic_cast<ui::MouseMessage*>(message);mouse&&!eyedropperGesture_.active()&&dialogDisplayBounds().contains(mouse->positionForDisplay(display())))return false;return processColorEditorCanvasSampling(message);};});state->colors[i]->colorRole=true;state->colors[i]->setId("replace-color-value");state->colors[i]->setVisible(false);bindGlobalColorDrag(*state->colors[i],[this,i](Pixel color){if(pending_==Pending::ReplaceColor)changeReplaceColor(i,color);});state->tips.addTooltipFor(replaceSample_[i],i?u8"从画布吸取替换颜色":u8"从画布吸取初始颜色");}
    state->direction=button(U"",[]{});state->direction->iconSkin=&toolIcons_;state->direction->icon="right";state->direction->bareIconWithCaption=false;state->direction->bareIconNoBackground=true;state->direction->setId("replace-color-value");state->direction->setVisible(false);
    auto dropdown=new PixelDropdown(font_,skin_);addChild(dropdown);replaceScopeButton_=dropdown;dropdown->optionGroups={{0,U"目标"}};dropdown->markSelectedOption=true;dropdown->changed=[this](int index){auto state=replaceForm(*this);if(index>=0&&index<int(state->scopes.size())){replaceScope_=state->scopes[index];previewReplace();}};
    replacePreviewButton_=switchButton(U"实时预览",false,[this](bool value){replacePreview_=value;previewReplace();});replaceRememberButton_=switchButton(U"记住颜色",true,[this](bool value){replaceRemember_=value;if(!value){cancelReplacePreview();replaceSource_=currentDocument().palette().primary;replaceDestination_=currentDocument().palette().secondary;replaceInputs_[0]->setText(paletteHex(replaceSource_));replaceInputs_[1]->setText(paletteHex(replaceDestination_));}previewReplace();});for(auto b:{replacePreviewButton_,replaceRememberButton_}){b->iconSkin=&toolIcons_;b->icon="eye";}for(auto b:{replaceScopeButton_,replacePreviewButton_,replaceRememberButton_})b->setVisible(false);state->tips.addTooltipFor(replaceRememberButton_,u8"开启后保留本次选择的颜色，下次打开时继续使用；关闭后使用当前前景色和背景色。");state->tips.addTooltipFor(replacePreviewButton_,u8"在画布上临时显示替换结果，取消后不保留更改。");

  }

void Editor::stopAntiAlias(){antiAlias_.end();}

void Editor::changeAntiAlias(){
 try{antiAlias_.controller.change(currentDocument());}
 catch(const std::exception& e){status_=U"抗锯齿失败："+unicodeText(e.what());refresh();return;}
 const auto modal=modalBounds(uiLogical(clientBounds()));
 const auto frame=toDisplay(modal);
 if(stackedPending_!=pending_||!modalSurface_->isVisible()||modalSurface_->bounds()!=frame){refresh();return;}
 layoutAntiAlias(modal);
 if(&currentDocument().displayPalette()!=&currentDocument().palette())syncPaletteButtons();
 invalidateRect(frame);
 invalidateRect(canvasViewport());
 if(previewPanel_&&previewPanel_->isVisible())previewPanel_->invalidate();
}

void Editor::requestAntiAliasApply(){aaPicker_->finishInteraction();antiAlias_.controller.apply();refresh();}

void Editor::antiAliasTick(){
 if(pending_!=Pending::AntiAlias)return;
 try{
  const bool running=antiAlias_.controller.running();const auto update=antiAlias_.poll(currentDocument());
  if(update.state==workspace::FilterPreviewUpdate::Close){resolve(false);return;}
  switch(update.problem){
   case workspace::FilterPreviewUpdate::Failed:status_=U"抗锯齿失败："+unicodeText(update.error);break;
   case workspace::FilterPreviewUpdate::TargetChanged:status_=U"抗锯齿目标已变化";break;
   case workspace::FilterPreviewUpdate::NoContent:status_=U"没有可处理的内容";break;
   case workspace::FilterPreviewUpdate::Stale:status_=U"抗锯齿结果已失效";break;
   default:break;
  }
  if(update.problem!=workspace::FilterPreviewUpdate::NoProblem){refresh();return;}
  if(update.state!=workspace::FilterPreviewUpdate::None){
   invalidateRect(canvasViewport());
   if(previewPanel_&&previewPanel_->isVisible())previewPanel_->invalidate();
  }
  if(running!=antiAlias_.controller.running())invalidateRect(dialogDisplayBounds());
 }catch(const std::exception& e){status_=U"抗锯齿失败："+unicodeText(e.what());refresh();}
}

void Editor::openAntiAlias(){
 modalGeometry_.erase(Pending::AntiAlias);
 if(pending_!=Pending::None||currentDocument().active())return;
 try{if(!antiAlias_.begin(activeDocument_,currentView().maskSlots)){status_=U"目标图层已锁定或没有可处理的内容";invalidate();return;}}
 catch(const std::exception& e){status_=U"抗锯齿失败："+unicodeText(e.what());invalidate();return;}
 currentPlayback().playing=false;aaPicker_->syncColors(antiAlias_.controller.custom,antiAlias_.controller.custom);aaColorEntry_->setText(paletteHex(antiAlias_.controller.custom));aaOpacity_->setText("50");aaSource_->setSelectedIndex(0);pending_=Pending::AntiAlias;menuBar_->setEnabled(false);discard_->caption=U"应用";keep_->caption=U"取消";discard_->setVisible(true);keep_->setVisible(true);dialogClose_->setVisible(true);changeAntiAlias();
}

namespace {
struct AntiAliasControlsState final:ui::Property{
 std::array<PixelButton*,3> sources{};PixelButton* color=nullptr;std::unique_ptr<ColorEditorPopup> popup;bool closing=false;
 AntiAliasControlsState():ui::Property("moonsprite.anti-alias-controls"){}
};
}
void Editor::createAntiAliasControls(){
 auto toggle=[this](const char32_t* label,std::function<void(bool)> action){auto b=new DialogBackground<PixelSwitch>(font_,skin_,label,false,std::move(action));configureDialogBackground(b);addChild(b);b->setId("anti-alias-control");b->setVisible(false);return b;};
 aaAutoButton_=toggle(U"自动取色",[this](bool value){antiAlias_.controller.automatic=value;changeAntiAlias();});aaInterior_=toggle(U"包含内部颜色",[this](bool value){antiAlias_.controller.options.interior=value;changeAntiAlias();});aaLiveButton_=toggle(U"实时预览",[this](bool value){antiAlias_.controller.live=value;changeAntiAlias();});
 auto state=std::make_shared<AntiAliasControlsState>();setProperty(state);
 const char32_t* names[]{U"自动取色",U"画布颜色",U"色板颜色"};for(int i=0;i<3;++i){auto b=button(names[i],[this,i]{antiAlias_.controller.options.colorSource=i;changeAntiAlias();});b->setId("anti-alias-control");b->iconGroupCount=3;b->iconGroupIndex=i;b->setVisible(false);state->sources[i]=b;}
 state->color=button(U"",[this,state]{if(!state->popup){state->popup=std::make_unique<ColorEditorPopup>(font_,skin_,toolIcons_,palettePreferencePath().parent_path()/"anti-alias-color-editor.txt");state->popup->canvasSamplingInput=[this](ui::Message* message){if(auto mouse=dynamic_cast<ui::MouseMessage*>(message);mouse&&!eyedropperGesture_.active()&&dialogDisplayBounds().contains(mouse->positionForDisplay(display())))return false;return processColorEditorCanvasSampling(message);};}state->popup->setDisplay(display(),false);std::vector<Pixel> palette;for(auto e:currentDocument().palette().entries)palette.push_back(e.color);state->popup->open(state->color->bounds(),display()->bounds(),antiAlias_.controller.custom,U"颜色",palette,[this,weak=std::weak_ptr<AntiAliasControlsState>(state)](Pixel c){auto state=weak.lock();if(!state||state->closing||pending_!=Pending::AntiAlias||antiAlias_.controller.automatic||c==antiAlias_.controller.custom)return;antiAlias_.controller.custom=c;aaColorEntry_->setText(paletteHex(c));aaPicker_->syncColors(c,c);changeAntiAlias();},[this,weak=std::weak_ptr<AntiAliasControlsState>(state)](bool sampling){if(auto state=weak.lock())setColorEditorSampling(sampling,state->popup.get());});});state->color->colorRole=true;state->color->setId("anti-alias-control");state->color->setVisible(false);
 auto source=new DialogBackground<PixelDropdown>(font_,skin_);configureDialogBackground(source);addChild(source);aaSource_=source;source->setOptions({U"自动取色",U"画布颜色",U"色板颜色"});source->changed=[this](int i){antiAlias_.controller.options.colorSource=i;changeAntiAlias();};source->setVisible(false);

    aaOpacity_=new PixelEntry(font_,skin_);aaOpacity_->numeric=true;aaOpacity_->suffix=U"%";addChild(aaOpacity_);aaOpacity_->setVisible(false);auto opacityChanged=[this]{try{std::size_t used=0;auto n=std::stod(aaOpacity_->text(),&used);if(used!=aaOpacity_->text().size()||!std::isfinite(n))return;antiAlias_.controller.options.opacity=int(std::clamp(std::floor(n+.5),0.0,100.0));changeAntiAlias();}catch(...){}};aaOpacity_->Change.connect(opacityChanged);aaOpacity_->blur=opacityChanged;aaOpacity_->accept=[this]{requestAntiAliasApply();};aaOpacity_->cancel=[this]{resolve(false);};

    aaOpacitySlider_=new PixelSlider(font_,skin_);aaOpacitySlider_->minimum=0;aaOpacitySlider_->maximum=100;aaOpacitySlider_->percentage=true;aaOpacitySlider_->changed=[this](int v){antiAlias_.controller.options.opacity=v;aaOpacity_->setText(std::to_string(v));changeAntiAlias();};addChild(aaOpacitySlider_);aaOpacitySlider_->setVisible(false);

    aaColorEntry_=new PixelEntry(font_,skin_);addChild(aaColorEntry_);aaColorEntry_->setVisible(false);auto colorChanged=[this]{Pixel c;if(parsePaletteHex(aaColorEntry_->text(),c)){antiAlias_.controller.custom=c;aaPicker_->syncColors(c,c);changeAntiAlias();}};aaColorEntry_->Change.connect(colorChanged);aaColorEntry_->blur=colorChanged;aaColorEntry_->accept=[this]{requestAntiAliasApply();};aaColorEntry_->cancel=[this]{resolve(false);};

    auto picker=new DialogBackground<NativeColorPicker>(font_,skin_,assets_/"color-picker");configureDialogBackground(picker);addChild(picker);aaPicker_=picker;picker->changed=[this](Pixel c,bool){antiAlias_.controller.custom=c;aaColorEntry_->setText(paletteHex(c));changeAntiAlias();};picker->setVisible(false);

  }

void Editor::layoutAntiAlias(const gfx::Rect& modal){
 const bool show=pending_==Pending::AntiAlias,busy=antiAlias_.controller.committing(),automatic=antiAlias_.controller.automatic,opacity=automatic&&antiAlias_.controller.options.colorSource==0;
 auto place=[&](ui::Widget* w,int y,int height=textControlHeight){w->setBounds(toDisplay({modal.x+6,modal.y+y,modal.w-12,height}));};
 for(auto b:{aaAutoButton_,aaInterior_,aaLiveButton_}){b->setVisible(show);b->setEnabled(!busy);}
 aaAutoButton_->active=automatic;aaInterior_->active=antiAlias_.controller.options.interior;aaLiveButton_->active=antiAlias_.controller.live;place(aaAutoButton_,27);
 aaSource_->setVisible(false);aaOpacity_->setVisible(false);aaColorEntry_->setVisible(false);aaPicker_->setVisible(false);
 if(auto state=std::dynamic_pointer_cast<AntiAliasControlsState>(getProperty("moonsprite.anti-alias-controls"))){const int width=modal.w-12;for(int i=0;i<3;++i){auto b=state->sources[i];b->active=antiAlias_.controller.options.colorSource==i;b->setEnabled(!busy);b->setVisible(show&&automatic);int left=i*(width-1)/3,right=(i+1)*(width-1)/3;b->setBounds(toDisplay({modal.x+6+left,modal.y+49,right-left+1,20}));}state->color->swatch=antiAlias_.controller.custom;state->color->setEnabled(!busy);state->color->setVisible(show&&!automatic);place(state->color,49);if((!show||automatic)&&state->popup&&state->popup->isVisible()&&!state->closing){state->closing=true;state->popup->closeWindow(nullptr);state->closing=false;}}
 aaOpacitySlider_->setEnabled(!busy);aaOpacitySlider_->setVisible(show&&opacity);aaOpacitySlider_->value=antiAlias_.controller.options.opacity;place(aaOpacitySlider_,75);{auto rect=aaOpacitySlider_->bounds();const int inset=(font_.measure(U"不透明度")+UiSpacing::related)*uiScale;rect.x+=inset;rect.w-=inset;aaOpacitySlider_->setBounds(rect);}
 place(aaInterior_,opacity?101:75);const int footer=modalActionY(modal);aaLiveButton_->setBounds(toDisplay({modal.x+6,footer,std::max(86,font_.measure(aaLiveButton_->caption)+36),20}));
 if(show){discard_->setEnabled(!busy);keep_->setEnabled(true);dialogClose_->setEnabled(true);}
}

void Editor::stopConvolution(){convolution_.end();}

void Editor::changeConvolution(){
 try{convolution_.controller.change(currentDocument());}
 catch(const std::exception& e){status_=U"卷积失败："+unicodeText(e.what());refresh();return;}
 if(stackedPending_!=pending_){refresh();return;}
 layoutConvolution(modalBounds(uiLogical(clientBounds())));
 if(&currentDocument().displayPalette()!=&currentDocument().palette())syncPaletteButtons();
 invalidateRect(dialogDisplayBounds());
 invalidateRect(canvasViewport());
 if(previewPanel_&&previewPanel_->isVisible())previewPanel_->invalidate();
}

void Editor::requestConvolutionApply(bool close){if(convolution_.controller.apply(close)){resolve(false);return;}refresh();}

void Editor::convolutionTick(){
 if(pending_!=Pending::Convolution)return;
 try{
  const bool running=convolution_.controller.running(),committing=convolution_.controller.committing();const auto update=convolution_.poll(currentDocument());
  if(update.state==workspace::FilterPreviewUpdate::Close){resolve(false);return;}
  switch(update.problem){
   case workspace::FilterPreviewUpdate::Failed:status_=U"卷积失败："+unicodeText(update.error);break;
   case workspace::FilterPreviewUpdate::TargetChanged:status_=U"卷积预览目标已变化";break;
   case workspace::FilterPreviewUpdate::NoContent:status_=U"没有可处理的内容";break;
   case workspace::FilterPreviewUpdate::Stale:status_=U"卷积结果已失效";break;
   default:break;
  }
  if(update.problem!=workspace::FilterPreviewUpdate::NoProblem||committing!=convolution_.controller.committing()){refresh();return;}
  if(update.state!=workspace::FilterPreviewUpdate::None){
   invalidateRect(canvasViewport());
   if(previewPanel_&&previewPanel_->isVisible())previewPanel_->invalidate();
  }
  if(running!=convolution_.controller.running())invalidateRect(dialogDisplayBounds());
 }catch(const std::exception& e){status_=U"卷积失败："+unicodeText(e.what());refresh();}
}

void Editor::openConvolution(){
 if(pending_!=Pending::None||currentDocument().active())return;
 try{if(!convolution_.begin(activeDocument_,currentDocument().timelineSelection().layers))return;}
 catch(const std::exception& e){status_=U"卷积失败："+unicodeText(e.what());refresh();return;}
 currentPlayback().playing=false;convolutionScrollPixels_=0;pending_=Pending::Convolution;menuBar_->setEnabled(false);discard_->caption=U"完成";keep_->caption=U"取消";changeConvolution();
}

void Editor::createConvolutionControls(){for(std::size_t i=0;i<convolutionPresets().size();++i){auto control=button(unicodeText(convolutionPresets()[i].id),[this,i]{convolution_.controller.options.presetId=convolutionPresets()[i].id;convolution_.controller.options.channels=convolutionPresets()[i].channels;changeConvolution();});control->setVisible(false);convolutionPresets_.push_back(control);}const char32_t* names[]{U"R",U"G",U"B",U"A"};for(int i=0;i<4;++i)convolutionChannels_[i]=button(names[i],[this,i]{convolution_.controller.options.channels[i]=!convolution_.controller.options.channels[i];changeConvolution();});convolutionTiled_=button(U"平铺",[this]{convolution_.controller.options.tiled=!convolution_.controller.options.tiled;changeConvolution();});convolutionLive_=button(U"实时预览",[this]{convolution_.controller.live=!convolution_.controller.live;try{convolution_.controller.change(currentDocument(),false);}catch(const std::exception& e){status_=U"卷积失败："+unicodeText(e.what());refresh();return;}layoutConvolution(modalBounds(uiLogical(clientBounds())));invalidateRect(dialogDisplayBounds());invalidateRect(canvasViewport());if(previewPanel_&&previewPanel_->isVisible())previewPanel_->invalidate();});convolutionApply_=button(U"应用",[this]{requestConvolutionApply(false);});for(auto control:{convolutionTiled_,convolutionLive_}){control->iconSkin=&toolIcons_;control->bareIconWithCaption=true;}for(auto control:convolutionChannels_)control->setVisible(false);for(auto control:{convolutionTiled_,convolutionLive_,convolutionApply_})control->setVisible(false);auto scroll=new DialogBackground<PixelScrollBar>(skin_,true);configureDialogBackground(scroll);convolutionScroll_=scroll;addChild(scroll);convolutionScroll_->changed=[this](int v){convolutionScrollPixels_=v;refresh();};convolutionScroll_->setVisible(false);}

void Editor::layoutConvolution(const gfx::Rect& modal){bool show=pending_==Pending::Convolution,busy=convolution_.controller.committing()!=0;auto viewport=toDisplay(gfx::Rect(modal.x+DialogLayout::inset,modal.y+DialogLayout::bodyTop,std::max(70,modal.w-102),DialogLayout::footer(modal.h)-DialogLayout::group-DialogLayout::bodyTop));int total=int(convolutionPresets_.size())*DialogLayout::rowStep*uiScale;convolutionScrollPixels_=std::clamp(convolutionScrollPixels_,0,std::max(0,total-viewport.h));convolutionScroll_->setVisible(show);convolutionScroll_->setEnabled(!busy);convolutionScroll_->setDockBounds(gfx::Rect(viewport.x2()-7*uiScale,viewport.y,7*uiScale,viewport.h));convolutionScroll_->configure(total,viewport.h,convolutionScrollPixels_);convolutionScroll_->wheelStep=DialogLayout::rowStep*uiScale;viewport.w-=8*uiScale;for(std::size_t i=0;i<convolutionPresets_.size();++i){auto control=convolutionPresets_[i];control->setBounds(gfx::Rect(viewport.x,viewport.y+int(i)*DialogLayout::rowStep*uiScale-convolutionScrollPixels_,viewport.w,textControlHeight*uiScale));control->paletteViewport=[viewport]{return viewport;};control->active=convolution_.controller.options.presetId==convolutionPresets()[i].id;control->setEnabled(!busy);control->setVisible(show&&viewport.intersects(control->bounds()));}int x=modal.x2()-DialogLayout::inset-88;for(int i=0;i<4;++i){auto c=convolutionChannels_[i];c->setVisible(show);c->setEnabled(!busy);c->active=convolution_.controller.options.channels[i];c->setBounds(toDisplay(gfx::Rect(x+i*22,modal.y+DialogLayout::bodyTop,20,textControlHeight)));}int y=modal.y+DialogLayout::bodyTop+DialogLayout::rowStep;for(auto c:{convolutionTiled_,convolutionLive_,convolutionApply_}){c->setVisible(show);c->setEnabled(!busy);c->setBounds(toDisplay(gfx::Rect(x,y,88,textControlHeight)));y+=DialogLayout::rowStep;}convolutionTiled_->icon=convolution_.controller.options.tiled?"check":"checkboxUnchecked";convolutionLive_->icon=convolution_.controller.live?"check":"checkboxUnchecked";if(show){discard_->setEnabled(!busy);keep_->setEnabled(!busy);dialogClose_->setEnabled(!busy);}}

void Editor::cancelGradientMapJob(){gradientMap_.end();}

void Editor::scheduleGradientMap(bool commit){
 try{gradientMap_.controller.request(currentDocument(),adjustmentSpec_.gradientMap,adjustmentPreviewEnabled_,commit,historyAdjustmentLabel());}
 catch(const std::exception& e){status_=U"渐变映射失败："+unicodeText(e.what());}
 updateAdjustmentControls();
 invalidateRect(dialogDisplayBounds());
 if(commit||!adjustmentPreviewEnabled_){
   const auto& document=currentDocument();
   if(&document.displayPalette()!=&document.palette())syncPaletteButtons();
   invalidateRect(canvasViewport());
   if(previewPanel_&&previewPanel_->isVisible())previewPanel_->invalidate();
 }
}

void Editor::gradientMapTick(){
 if(editingLayerAdjustment_||pending_!=Pending::ColorAdjustment||adjustmentSpec_.kind!=ColorAdjustmentKind::GradientMap)return;
 try{
  const bool running=gradientMap_.controller.running();const auto update=gradientMap_.poll(currentDocument());
  if(update.state==workspace::FilterPreviewUpdate::Close){resolve(false);return;}
  if(update.problem==workspace::FilterPreviewUpdate::Failed)status_=U"渐变映射失败："+unicodeText(update.error);
  else if(update.problem!=workspace::FilterPreviewUpdate::NoProblem)status_=U"渐变映射结果已失效";
  if(update.problem!=workspace::FilterPreviewUpdate::NoProblem){refresh();return;}
  if(update.state!=workspace::FilterPreviewUpdate::None){
    const auto& document=currentDocument();
    if(&document.displayPalette()!=&document.palette())syncPaletteButtons();
    ColorEditorPopup::refreshActivePalettes();
    invalidateRect(canvasViewport());
    if(previewPanel_&&previewPanel_->isVisible())previewPanel_->invalidate();
  }
  if(running!=gradientMap_.controller.running())invalidateRect(dialogDisplayBounds());
 }catch(const std::exception& e){status_=U"渐变映射失败："+unicodeText(e.what());refresh();}
}

GradientMapPresetStore Editor::gradientMapStore()const{return GradientMapPresetStore(palettePreferencePath().parent_path());}

void Editor::gmChanged(bool controlsChanged){if(editingLayerAdjustment_&&controlsChanged)layerAdjustmentEnabled_=true;auto& settings=adjustmentSpec_.gradientMap;settings=normalizeGradientMap(settings);gmStop_=std::clamp(gmStop_,0,int(settings.stops.size())-1);auto stop=settings.stops[gmStop_];if(!gmPosition_->hasFocus())gmPosition_->setText(std::to_string(gradientRound(stop.position*100)));if(!gmColor_->hasFocus())gmColor_->setText(paletteHex(stop.color));gmPicker_->syncColors(stop.color,stop.color);const int match=matchGradientMapPreset(settings,gmKeys_,gmSaved_);gmPreset_->setSelectedIndex(match);if(match<0)gmPreset_->caption=U"自定义";previewAdjustment();}

void Editor::gmRefreshPresets(){std::vector<std::u32string> names;gmKeys_.clear();for(int i=0;i<8;++i)if(std::find(gmHidden_.begin(),gmHidden_.end(),i)==gmHidden_.end()){names.push_back(gradientMapBuiltins()[i].name);gmKeys_.push_back(i);}for(int i=0;i<int(gmSaved_.size());++i){names.push_back(unicodeText(gmSaved_[i].name));gmKeys_.push_back(8+i);}gmPreset_->setOptions(names);gmPreset_->setSelectedIndex(-1);}

void Editor::openGradientMapLayer(bool create){if(pending_!=Pending::None||currentDocument().active())return;try{if(create)currentDocument().createGradientMapLayer();if(!currentDocument().beginLayerAdjustment())return;editingLayerAdjustment_=true;currentPlayback().playing=false;adjustmentSpec_={};adjustmentSpec_.kind=ColorAdjustmentKind::GradientMap;adjustmentSpec_.gradientMap=currentDocument().layer().adjustment->gradientMap;layerAdjustmentEnabled_=currentDocument().layer().adjustment->enabled;adjustmentPreviewEnabled_=true;pending_=Pending::ColorAdjustment;menuBar_->setEnabled(false);discard_->caption=U"应用";keep_->caption=U"取消";discard_->setVisible(true);keep_->setVisible(true);dialogClose_->setVisible(true);gmReadable_=true;try{gmSaved_=gradientMapStore().load();gmHidden_=gradientMapStore().hidden();}catch(const std::exception& e){gmSaved_.clear();gmHidden_.clear();gmReadable_=false;status_=U"预设读取失败："+unicodeText(e.what());}gmName_->setText("");gmRefreshPresets();gmStop_=0;gmDither_->setSelectedIndex(adjustmentSpec_.gradientMap.dither);gmChanged(false);refresh();}catch(const std::exception& e){status_=unicodeText(e.what());if(editingLayerAdjustment_){currentDocument().cancelLayerAdjustment();editingLayerAdjustment_=false;}refresh();}}
void Editor::openGradientMap(){openColorAdjustment(ColorAdjustmentKind::GradientMap);if(pending_!=Pending::ColorAdjustment)return;gmReadable_=true;gmError_.clear();try{gmSaved_=gradientMapStore().load();gmHidden_=gradientMapStore().hidden();}catch(const std::exception& e){gmSaved_.clear();gmHidden_.clear();gmReadable_=false;gmError_=U"预设读取失败";status_=U"预设读取失败："+unicodeText(e.what());}gmName_->setText("");gmRefreshPresets();gmStop_=0;gmDither_->setSelectedIndex(0);gmChanged();}

void Editor::createGradientMapControls(){gmTrack_=new GradientStopsTrack(toolIcons_);gmTrack_->stops=&adjustmentSpec_.gradientMap.stops;gmTrack_->selected=&gmStop_;gmTrack_->changed=[this]{gmChanged();};addChild(gmTrack_);gmTrack_->setVisible(false);auto dropdown=[this](){auto d=new DialogBackground<PixelDropdown>(font_,skin_);configureDialogBackground(d);addChild(d);d->setVisible(false);return d;};gmPreset_=dropdown();gmPreset_->changed=[this](int i){if(i<0||i>=int(gmKeys_.size()))return;auto key=gmKeys_[i];adjustmentSpec_.gradientMap=gradientMapPresetSettings(key,gmSaved_);gmStop_=0;gmDither_->setSelectedIndex(adjustmentSpec_.gradientMap.dither);gmChanged();};gmDither_=dropdown();gmDither_->setOptions({U"无",U"Bayer 2",U"Bayer 4",U"Bayer 8",U"棋盘",U"斜线",U"反向斜线",U"水平",U"垂直"});gmDither_->changed=[this](int i){adjustmentSpec_.gradientMap.dither=i;gmChanged();};auto entry=[this](){auto e=new PixelEntry(font_,skin_);addChild(e);e->setVisible(false);e->cancel=[this]{resolve(false);};return e;};gmPosition_=entry();gmPosition_->numeric=true;gmPosition_->suffix=U"%";gmPosition_->Change.connect([this]{try{double position=std::stod(gmPosition_->text())/100;if(!std::isfinite(position))return;auto& stops=adjustmentSpec_.gradientMap.stops;moveGradientStop(stops,gmStop_,position,stops[gmStop_].position);gmChanged();}catch(...){}});gmColor_=entry();gmColor_->Change.connect([this]{Pixel color;if(parsePaletteHex(gmColor_->text(),color)){adjustmentSpec_.gradientMap.stops[gmStop_].color=color|0xff000000;gmChanged();}});gmName_=entry();gmName_->Change.connect([this]{refresh();});

 auto picker=new DialogBackground<NativeColorPicker>(font_,skin_,assets_/"color-picker");configureDialogBackground(picker);addChild(picker);gmPicker_=picker;picker->changed=[this](Pixel c,bool){adjustmentSpec_.gradientMap.stops[gmStop_].color=c|0xff000000;gmChanged();};picker->setVisible(false);

 gmMode_=button(U"连续",[this]{adjustmentSpec_.gradientMap.steps=!adjustmentSpec_.gradientMap.steps;gmChanged();});gmReverse_=button(U"反向",[this]{adjustmentSpec_.gradientMap.reverse=!adjustmentSpec_.gradientMap.reverse;gmChanged();});gmPalette_=button(U"来自色卡",[this]{adjustmentSpec_.gradientMap.stops=gradientMapPaletteStops(currentDocument().palette());gmStop_=0;gmChanged();});gmSave_=button(U"保存预设",[this]{try{auto next=gradientMapStore().save(gmName_->text(),adjustmentSpec_.gradientMap);gmSaved_=std::move(next);gmName_->setText("");gmRefreshPresets();gmError_.clear();status_=U"预设已保存";}catch(const std::exception& e){gmError_=U"预设保存失败";status_=U"保存失败："+unicodeText(e.what());}refresh();});gmDelete_=button(U"删除预设",[this]{int i=gmPreset_->selectedIndex();if(i<0||i>=int(gmKeys_.size()))return;int key=gmKeys_[i];try{if(key<8)gmHidden_=gradientMapStore().hide(key);else gmSaved_=gradientMapStore().remove(gmSaved_[key-8].name);gmRefreshPresets();gmError_.clear();}catch(const std::exception& e){gmError_=U"预设删除失败";status_=U"删除失败："+unicodeText(e.what());}refresh();});gmAdd_=button(U"添加色标",[this]{auto& stops=adjustmentSpec_.gradientMap.stops;if(stops.size()<256&&editor::addGradientStopInLargestGap(stops,gmStop_))gmChanged();});gmRemove_=button(U"删除色标",[this]{if(editor::removeGradientStop(adjustmentSpec_.gradientMap.stops,gmStop_))gmChanged();});gmRestore_=button(U"重置颜色",[this]{auto& stops=adjustmentSpec_.gradientMap.stops;editor::resetGradientStops(stops,gmStop_,stops.front().color,stops.back().color);gmChanged();});gmFlipStops_=button(U"反转色标",[this]{editor::reverseGradientStops(adjustmentSpec_.gradientMap.stops,gmStop_);gmChanged();});gmReverse_->skinStyle="checkbox";for(auto b:{gmMode_,gmReverse_,gmPalette_,gmSave_,gmDelete_,gmAdd_,gmRemove_,gmRestore_,gmFlipStops_})b->setVisible(false);gmRemove_->caption.clear();gmRemove_->icon="delete";gmRemove_->iconSkin=&toolIcons_;}

namespace {
struct AdjustmentPreviewFrame final:ui::Property {
  static constexpr auto key="moonsprite.adjustment-preview-frame";
  ui::Timer timer;
  workspace::PreviewTask<Document::GradientMapTask> task;
  ColorAdjustment options;
  explicit AdjustmentPreviewFrame(ui::Widget& owner):ui::Property(key),timer(16,&owner){}
  ~AdjustmentPreviewFrame(){timer.stop();}
};
}

void Editor::updateAdjustmentControls(){

    if(adjustmentSpec_.kind==ColorAdjustmentKind::GradientMap){adjustmentPreview_->active=adjustmentPreviewEnabled_;gmReverse_->active=adjustmentSpec_.gradientMap.reverse;gmMode_->active=adjustmentSpec_.gradientMap.steps;gmMode_->caption=adjustmentSpec_.gradientMap.steps?U"阶梯":U"连续";gmReverse_->invalidate();gmMode_->invalidate();gmTrack_->invalidate();return;}

    if(adjustmentSpec_.kind==ColorAdjustmentKind::Curves){const char32_t* names[]{U"RGB",U"红色",U"绿色",U"蓝色"};curveChannelButton_->caption=names[curveChannel_];curveEditor_->points=&adjustmentSpec_.curves[curveChannel_];curveEditor_->histogram=&curveHistogram_[curveChannel_];curveEditor_->channel=curveChannel_;int index=curveEditor_->selected>=0&&curveEditor_->selected<int(curveEditor_->points->size())?curveEditor_->selected:0;auto p=(*curveEditor_->points)[index];for(int axis=0;axis<2;++axis)if(!adjustmentInputs_[axis]->hasFocus())adjustmentInputs_[axis]->setText(std::to_string(int(axis?p.y:p.x)));adjustmentInputs_[0]->setEnabled(index>0&&index<int(curveEditor_->points->size())-1);curveDeleteButton_->setEnabled(index>0&&index<int(curveEditor_->points->size())-1);adjustmentPreview_->active=adjustmentPreviewEnabled_;curveEditor_->invalidate();return;}for(auto input:adjustmentInputs_)input->setEnabled(true);

    for(int i=0;i<3;++i){double value=adjustmentSpec_.kind==ColorAdjustmentKind::ColorBalance?adjustmentSpec_.balance[adjustmentTone_][i]:adjustmentSpec_.kind==ColorAdjustmentKind::BrightnessContrast?(i?adjustmentSpec_.contrast:adjustmentSpec_.brightness):i==0?adjustmentSpec_.hue:i==1?adjustmentSpec_.saturation:adjustmentSpec_.lightness;auto slider=adjustmentSliders_[i];int minimum=-100,maximum=100;

      if(adjustmentSpec_.kind==ColorAdjustmentKind::HueSaturation){if(i==0){minimum=adjustmentSpec_.colorize?0:-180;maximum=adjustmentSpec_.colorize?360:180;}else if(i==1&&adjustmentSpec_.colorize)minimum=0;}

      if(slider->minimum!=minimum||slider->maximum!=maximum||slider->value!=int(value)){
        slider->minimum=minimum;slider->maximum=maximum;slider->value=int(value);slider->invalidate();
      }
      auto input=adjustmentInputs_[i];
      if(!input->hasFocus()){
        const auto text=std::to_string(int(value));
        if(input->text()!=text)input->setText(text);
      }
    }
    const bool balance=adjustmentSpec_.kind==ColorAdjustmentKind::ColorBalance;
    const bool active=balance?adjustmentSpec_.preserveLuminosity:adjustmentSpec_.colorize;
    const auto* caption=balance?U"保持亮度":U"着色";
    const auto* icon=active?"check":"checkboxUnchecked";
    if(adjustmentColorize_->active!=active||adjustmentColorize_->caption!=caption||adjustmentColorize_->icon!=icon){
      adjustmentColorize_->active=active;
      adjustmentColorize_->caption=caption;
      adjustmentColorize_->icon=icon;
      adjustmentColorize_->invalidate();
    }
    adjustmentPreview_->active=adjustmentPreviewEnabled_;
    for(int i=0;i<3;++i){
      auto* button=adjustmentToneButtons_[i];
      if(button&&button->active!=(i==adjustmentTone_)){
        button->active=i==adjustmentTone_;
        button->invalidate();
      }
    }

  }

void Editor::previewAdjustment(){
  if(pending_!=Pending::ColorAdjustment)return;
  if(!editingLayerAdjustment_&&adjustmentSpec_.kind==ColorAdjustmentKind::GradientMap){
    scheduleGradientMap();
    return;
  }
  updateAdjustmentControls();
  const auto render=[this,identity=currentDocument().identity()]{
    if(pending_!=Pending::ColorAdjustment||!documentOpen_||identity!=currentDocument().identity())return;
    try{
      if(editingLayerAdjustment_)
        currentDocument().previewLayerAdjustment(adjustmentSpec_.gradientMap,adjustmentPreviewEnabled_,layerAdjustmentEnabled_);
      else
        currentDocument().updateColorAdjustment(adjustmentSpec_,adjustmentPreviewEnabled_);
      const auto& document=currentDocument();
      if(&document.displayPalette()!=&document.palette())syncPaletteButtons();
      ColorEditorPopup::refreshActivePalettes();
      gfx::Region damage(canvasViewport());
      if(modalSurface_&&modalSurface_->isVisible()&&!ui_motion::EmbeddedEntranceLayer::active(*this)){
        auto interior=modalSurface_->bounds();
        interior.shrink(3*uiScale);
        damage-=gfx::Region(interior);
      }
      invalidateRegion(damage);
      if(previewPanel_&&previewPanel_->isVisible())previewPanel_->invalidate();
    }catch(const std::exception& e){
      status_=U"颜色调整失败："+unicodeText(e.what());
      invalidate();
    }
  };
  if(smoke_||std::getenv("MOONSPRITE_SYNC_ADJUSTMENT_REFERENCE")||editingLayerAdjustment_||!currentDocument().activeMaskId().empty()){render();return;}
  auto frame=std::dynamic_pointer_cast<AdjustmentPreviewFrame>(getProperty(AdjustmentPreviewFrame::key));
  if(!frame){
    frame=std::make_shared<AdjustmentPreviewFrame>(*this);
    const auto owner=std::weak_ptr<Document>(activeDocument_);const auto session=currentDocument().colorAdjustmentSession();
    frame->timer.Tick.connect([this,weak=std::weak_ptr<AdjustmentPreviewFrame>(frame),owner,session]{
      const auto state=weak.lock();const auto document=owner.lock();if(!state)return;
      if(!document||document!=activeDocument_||pending_!=Pending::ColorAdjustment||document->colorAdjustmentSession()!=session){state->task.cancel();state->timer.stop();return;}
      try{
        const auto options=state->options;
        auto result=state->task.poll(document->identity(),[&]{return document->captureGradientMapTask();},[options](auto& task,const auto& cancelled){return Document::runColorAdjustmentTask(task,options,cancelled);});
        if(result){state->task.acknowledge();
          if(!result->error.empty()){status_=U"颜色调整失败："+unicodeText(result->error);invalidateRect(statusBounds());}
          else if(!result->cancelled&&result->task&&document->publishGradientMapTask(std::move(*result->task))){
            if(&document->displayPalette()!=&document->palette())syncPaletteButtons();ColorEditorPopup::refreshActivePalettes();
            gfx::Region damage(canvasViewport());if(modalSurface_&&modalSurface_->isVisible()&&!ui_motion::EmbeddedEntranceLayer::active(*this)){auto interior=modalSurface_->bounds();interior.shrink(3*uiScale);damage-=gfx::Region(interior);}invalidateRegion(damage);if(previewPanel_&&previewPanel_->isVisible())previewPanel_->invalidate();
          }
        }
      }catch(const std::exception& error){state->task.cancel();status_=U"颜色调整失败："+unicodeText(error.what());invalidateRect(statusBounds());}
      if(!state->task.busy())state->timer.stop();
    });
    setProperty(frame);
  }
  frame->options=adjustmentSpec_;
  if(!adjustmentPreviewEnabled_){frame->task.cancel();frame->timer.stop();render();return;}
  frame->task.request(currentDocument().identity(),workspace::PreviewIntent::Preview,workspace::PreviewClock::now()+std::chrono::milliseconds(16));
  if(!frame->timer.isRunning())frame->timer.start();
}

void Editor::openColorAdjustment(ColorAdjustmentKind kind){modalGeometry_.erase(Pending::ColorAdjustment);if(pending_!=Pending::None || currentDocument().active())return;currentDocument().commitFloatingPaste();cancelStroke();try{if(kind==ColorAdjustmentKind::GradientMap)gradientMap_.bind(activeDocument_);if(!currentDocument().beginColorAdjustment(kind==ColorAdjustmentKind::GradientMap?currentDocument().timelineSelection().layers:std::vector<std::string>{})){if(kind==ColorAdjustmentKind::GradientMap)gradientMap_.end();return;}if(kind==ColorAdjustmentKind::GradientMap)gradientMap_.adoptPreview();}catch(const std::exception& e){if(kind==ColorAdjustmentKind::GradientMap)gradientMap_.end();status_=U"颜色调整失败："+unicodeText(e.what());refresh();return;}currentPlayback().playing=false;adjustmentSpec_={};adjustmentSpec_.kind=kind;curveChannel_=0;if(kind==ColorAdjustmentKind::Curves){const auto* surface=currentDocument().activeSurfaceIfPresent();curveHistogram_={};if(surface)curveHistogram_=surface->format==timeline::RasterFormat::Indexed?indexed_adjustment::histogram(surface->pixels,currentDocument().displayPalette()):buildCurveHistogram(surface->pixels);curveEditor_->selectChannel();}adjustmentTone_=1;adjustmentPreviewEnabled_=true;relativeHsl_={};hasColorizedHsl_=false;pending_=Pending::ColorAdjustment;menuBar_->setEnabled(false);discard_->caption=U"应用";keep_->caption=U"取消";discard_->setVisible(true);keep_->setVisible(true);dialogClose_->setVisible(true);if(kind==ColorAdjustmentKind::Invert||kind==ColorAdjustmentKind::GradientMap)previewAdjustment();else updateAdjustmentControls();refresh();}

void Editor::updateResizeFields(){if(imageResizeTask_)return;resizeUpdating_=true;auto state=resizeForm(*this);for(int i=0;i<4;++i){const double value=i==0?resizeWidth_:i==1?resizeHeight_:state->percent[i-2];if(auto entry=dynamic_cast<ScriptNumberEntry*>(resizeInputs_[i]))entry->sync(value);else resizeInputs_[i]->setText(std::to_string(int(value)));}state->tips.addTooltipFor(resizeLock_,utf8Text(resizeText(*this,resizeLocked_?"imageResize.unlockRatio":"imageResize.lockRatio")).c_str());resizeLock_->icon=resizeLocked_?"lock":"unlock";resizeLock_->invalidate();if(auto dropdown=dynamic_cast<PixelDropdown*>(resizeMethod_))dropdown->setSelectedIndex(resizeMethodValue_==ImageInterpolation::Nearest?0:1);resizeUpdating_=false;}

void Editor::openImageResize(){if(pending_!=Pending::None||(currentDocument().active()&&!currentDocument().floating()))return;if(!currentDocument().floating())cancelStroke();currentPlayback().playing=false;resizeWidth_=currentDocument().width();resizeHeight_=currentDocument().height();auto state=resizeForm(*this);state->percent[0]=state->percent[1]=100;resizeLocked_=true;resizeMethodValue_=ImageInterpolation::Nearest;resizeDetecting_=false;resizeDetectionStatus_=resizeText(*this,"imageResize.detectScaleHint");pending_=Pending::ImageResize;menuBar_->setEnabled(false);dynamic_cast<PixelDropdown*>(resizeMethod_)->setOptions({resizeText(*this,"imageResize.nearest"),resizeText(*this,"imageResize.smooth")});state->tips.addTooltipFor(resizeDetect_,utf8Text(resizeText(*this,"imageResize.detectScaleHint")).c_str());discard_->caption=resizeText(*this,"common.done");keep_->caption=resizeText(*this,"common.cancel");discard_->setVisible(true);keep_->setVisible(true);dialogClose_->setVisible(true);updateResizeFields();refresh();resizeInputs_[0]->requestFocus();resizeInputs_[0]->selectAllText();}

bool Editor::framePngBusy()const{return scriptExporting_||framePngTask_.busy();}

bool Editor::supportedExportPreference(int index)const{return index>=0&&index<=8;}

void Editor::unsupportedExportPreference(){status_=U"默认导出格式尚未接入，请在首选项选择已支持格式";refresh();}

void Editor::openFramePngExport(bool usePreference){if(pending_!=Pending::None||!resolveGradientForIo())return;if(usePreference&&pending_==Pending::None&&(!currentDocument().active()||currentDocument().floating())&&restoreExportMemory(true))return;const int preferred=usePreference?runtimePreferences_.index("files.exportFormat.Select"):1;openGifExport();if(pending_==Pending::GifExport){framePngMode_=true;framePngAutomatic_=true;frameBmp_=false;frameIco_=false;frameSvg_=false;frameJpeg_=false;setFrameSequenceFormat(preferred==2?FrameSequenceFormat::Jpeg:preferred==4?FrameSequenceFormat::Svg:preferred==6?FrameSequenceFormat::Bmp:preferred==7?FrameSequenceFormat::Ico:FrameSequenceFormat::Png,preferred!=2&&preferred!=4&&preferred!=6&&preferred!=7);refresh();}}

ExportConflictChoice Editor::framePngConflict(const std::filesystem::path& path,const std::filesystem::path& suggested){
 configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));
 auto message=exportText(*this,"file.export.conflictMessage"),detail=exportText(*this,"file.export.conflictDetail");if(const auto at=message.find(U"{name}");at!=std::u32string::npos)message.replace(at,6,path.filename().u32string());if(const auto at=detail.find(U"{suggestedName}");at!=std::u32string::npos)detail.replace(at,15,suggested.filename().u32string());
 std::vector<std::pair<std::u32string,int>> actions{{exportText(*this,"file.export.conflictOverwrite"),int(ExportConflictChoice::Overwrite)},{exportText(*this,"file.export.conflictRename"),int(ExportConflictChoice::Rename)}};
 if(pending_!=Pending::SpriteSheet){actions.emplace_back(exportText(*this,"file.export.conflictOverwriteAll"),int(ExportConflictChoice::OverwriteAll));actions.emplace_back(exportText(*this,"file.export.conflictRenameAll"),int(ExportConflictChoice::RenameAll));}actions.emplace_back(exportText(*this,"file.export.conflictCancel"),int(ExportConflictChoice::Cancel));
 SaveFormatDecisionDialog popup(font_,skin_,toolIcons_,exportText(*this,"file.export.conflictTitle"),message+U"\n\n"+detail,actions);popup.setDisplay(display(),false);const auto size=popup.initialSize();const auto center=bounds().center();ui::fit_bounds(display(),&popup,{center.x-size.w/2,center.y-size.h/2,size.w,size.h});popup.openWindowInForeground();requestFocus();return ExportConflictChoice(popup.result());
}

void Editor::beginFramePngExport(const std::filesystem::path& path,const ExportConflictResolver& resolver){if(framePngBusy())return;

   animationLayerJob_=false;auto options=gifOptions_;options.protection=ExportProtection(runtimePreferences_.index("files.exportProtection.Select"));if(!gifExplicitRange_&&options.loopSectionId.empty()){options.frameStart=1;options.frameEnd=int(currentDocument().timeline().state().frames.size());}FramePngExportOptions requested{options,framePngAutomatic_,frameBmp_,frameIco_,frameSvg_,frameJpeg_};auto ids=framePngExportFrameIds(currentDocument().timeline().state(),requested);auto paths=planFrameSequencePaths(path.parent_path(),path.filename().u32string(),ids.size(),resolver,requested.jpeg?FrameSequenceFormat::Jpeg:requested.svg?FrameSequenceFormat::Svg:requested.ico?FrameSequenceFormat::Ico:requested.bmp?FrameSequenceFormat::Bmp:FrameSequenceFormat::Png);if(!paths){status_=exportText(*this,"native.export.cancelledWritten");return;}exportSequenceMemoryName_=path.filename().u8string();framePngOptions_=requested;framePngPaths_=std::move(*paths);exportedDirectory_=path.parent_path();if(!framePngTask_.begin(currentDocument(),ids.size()))return;beginNativeExport(*this,currentDocument().identity());framePngProgress_=framePngTask_.progress();refresh();

  }

bool Editor::saveFramePngExport(){wchar_t filename[32768]{};auto name=std::filesystem::path(currentDocument().name()).stem().wstring()+(frameJpeg_?L".jpg":frameSvg_?L".svg":frameIco_?L".ico":frameBmp_?L".bmp":L".png");std::copy_n(name.c_str(),std::min<std::size_t>(name.size(),32767),filename);OPENFILENAMEW dialog{};dialog.lStructSize=sizeof(dialog);dialog.hwndOwner=GetActiveWindow();dialog.lpstrFile=filename;dialog.nMaxFile=32768;dialog.lpstrFilter=frameJpeg_?L"JPEG 帧序列\0*.jpg;*.jpeg\0\0":frameSvg_?L"SVG 帧序列\0*.svg\0\0":frameIco_?L"ICO 帧序列\0*.ico\0\0":frameBmp_?L"BMP 帧序列\0*.bmp\0\0":framePngAutomatic_?L"PNG 自动 帧序列\0*.png\0\0":L"PNG RGBA 帧序列\0*.png\0\0";dialog.lpstrDefExt=frameJpeg_?L"jpg":frameSvg_?L"svg":frameIco_?L"ico":frameBmp_?L"bmp":L"png";dialog.Flags=OFN_EXPLORER|OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST;if(!chooseFormExportFile(&dialog)){if(CommDlgExtendedError())status_=U"无法打开导出文件对话框";return false;}try{beginFramePngExport(filename,[this](const auto& path,const auto& suggested){return framePngConflict(path,suggested);});}catch(const std::exception& e){status_=exportText(*this,"workspace.export.error")+U" "+unicodeText(e.what());}return false;}

void Editor::framePngTick(){if(scriptExporting_)return;try{
 if(framePngTask_.capturing()){
  auto captured=framePngTask_.capture(currentDocument(),std::chrono::steady_clock::now()+std::chrono::milliseconds(2));
  if(captured.kind==workspace::BatchExportTask::Capture::Cancelled){status_=exportText(*this,"native.export.cancelledWritten");resolve(false);return;}
  if(captured.kind==workspace::BatchExportTask::Capture::Failed)throw std::runtime_error(captured.error);
  if(captured.kind!=workspace::BatchExportTask::Capture::Ready)return;
  auto snapshot=std::make_shared<DocumentSnapshot>(std::move(*captured.snapshot));
  auto options=framePngOptions_;auto paths=framePngPaths_;const bool layerJob=animationLayerJob_;auto layerOptions=animationLayerOptions_;auto layerPlan=animationLayerPlan_;
  framePngTask_.launch([snapshot,options,paths=std::move(paths),layerJob,layerOptions,layerPlan=std::move(layerPlan)](workspace::ExportProgress job)mutable{
   auto copy=snapshot->finish();auto cancel=[job]{return job.cancelled();};auto progress=[job](std::size_t n,std::size_t){job.report(n);};
   const auto count=layerJob?writeAnimationLayerExport(copy,layerOptions,layerPlan,cancel,progress):writeFramePngSequence(copy,options,paths,cancel,progress);
   return workspace::BatchExportTask::Result{job.cancelled()?workspace::BatchExportTask::Result::Cancelled:workspace::BatchExportTask::Result::Succeeded,count,{}};
  });refresh();
 }
 auto result=framePngTask_.poll();if(!result){if(framePngTask_.running())invalidate();return;}
 {if(result->kind==workspace::BatchExportTask::Result::Cancelled)status_=exportText(*this,"native.export.cancelledWritten");else if(result->kind==workspace::BatchExportTask::Result::Failed){status_=exportText(*this,"workspace.export.error")+U" "+unicodeText(result->error);exportOpenFolderRequested_=false;refresh();return;}else {status_=exportText(*this,animationLayerJob_?"file.export.layers":"file.export.frames");if(const auto at=status_.find(U"{count}");at!=std::u32string::npos)status_.replace(at,7,unicodeText(std::to_string(result->written)));};if(result->kind!=workspace::BatchExportTask::Result::Cancelled){rememberSuccessfulExport(exportedDirectory_/std::filesystem::u8path(exportSequenceMemoryName_));usageStatistics_.recordExport(animationLayerJob_?(animationLayerOptions_.staticImage?(animationLayerOptions_.format==5?"jpeg":animationLayerOptions_.format==3?"svg":animationLayerOptions_.format==2?"ico":animationLayerOptions_.format==1?"bmp":"png"):animationLayerOptions_.webp?"webp":"gif"):framePngOptions_.jpeg?"jpeg":framePngOptions_.svg?"svg":framePngOptions_.ico?"ico":framePngOptions_.bmp?"bmp":"png");publishNativeExport(*this,nativeExportIdentity(*this,currentDocument().identity()),animationLayerJob_?(animationLayerOptions_.staticImage?(animationLayerOptions_.format==5?"jpeg":animationLayerOptions_.format==3?"svg":animationLayerOptions_.format==2?"ico":animationLayerOptions_.format==1?"bmp":animationLayerOptions_.format==4?"png-auto":"png-rgba"):animationLayerOptions_.webp?"webp":"gif"):framePngOptions_.jpeg?"jpeg":framePngOptions_.svg?"svg":framePngOptions_.ico?"ico":framePngOptions_.bmp?"bmp":framePngOptions_.automatic?"png-auto":"png-rgba");if(!framePngPaths_.empty())recordRecentExportPath(framePngPaths_.back());playExportSuccessSound();}const bool openFolder=exportOpenFolderRequested_&&result->kind!=workspace::BatchExportTask::Result::Cancelled;const auto folder=exportedDirectory_;resolve(false);if(openFolder)finishExportFolder(folder);}}catch(const std::exception& e){framePngTask_.discardCapture();exportOpenFolderRequested_=false;status_=(animationLayerJob_?U"图层批量导出失败：":U"帧序列导出失败：")+unicodeText(e.what());refresh();}}

void Editor::openGifExport(){if(pending_!=Pending::None||!resolveGradientForIo())return;exportProjectFormat_=0;exportSlices_=false;exportSliceId_.clear();exportOpenFolderRequested_=false;exportedDirectory_.clear();if(pending_!=Pending::None||(currentDocument().active()&&!currentDocument().floating()))return;framePngMode_=false;exportAllLayers_=false;animationLayerJob_=false;gifWebp_=false;frameSvg_=false;frameJpeg_=false;gifInputs_[0]->suffix=U"";gifOptions_={};gifOptions_.scalePercent=runtimePreferences_.defaultExportScale();exportScaleScroll_=0;gifOptions_.frameEnd=int(currentDocument().timeline().state().frames.size());gifExplicitRange_=false;pending_=Pending::GifExport;exportDirectory_=preferredExportDirectory();exportDefaultName_.clear();exportFilename_->setText("");exportPresets_.name->setText("");updateExportPresetOptions();menuBar_->setEnabled(false);gifInputs_[0]->setText(std::to_string(gifOptions_.scalePercent));gifInputs_[1]->setText("1");gifInputs_[2]->setText(std::to_string(gifOptions_.frameEnd));discard_->caption=U"导出 GIF";keep_->caption=U"取消";discard_->setVisible(true);keep_->setVisible(true);dialogClose_->setVisible(true);refresh();}

void Editor::switchAnimatedExportFormat(bool webp){const auto presetName=exportPresets_.name->text();const bool previousSlices=exportSlices_;const auto previousSliceId=exportSliceId_;const bool animated=pending_==Pending::GifExport;const bool staticDraft=pending_==Pending::StaticExport;const auto previous=gifOptions_;const bool allLayers=exportAllLayers_;const bool range=gifExplicitRange_;const auto name=exportFilename_->text();const auto directory=exportDirectory_;const auto image=exportOptions_;if(pending_!=Pending::None)resolve(false);openGifExport();if(pending_!=Pending::GifExport)return;gifWebp_=webp;if(staticDraft){gifOptions_=previous;gifExplicitRange_=range;}if(animated){gifOptions_=previous;gifExplicitRange_=range;exportAllLayers_=allLayers;}else{gifOptions_.scalePercent=image.scalePercent;gifOptions_.trim=image.trim;gifOptions_.trimCommon=image.trimCommon;gifOptions_.layerId=image.layerId;gifOptions_.selection=image.selection&&currentDocument().selection().has_value();exportAllLayers_=allLayers;}exportFilename_->setText(name);exportDirectory_=directory;gifInputs_[0]->setText(std::to_string(gifOptions_.scalePercent));gifInputs_[1]->setText(std::to_string(gifOptions_.frameStart));gifInputs_[2]->setText(std::to_string(gifOptions_.frameEnd));discard_->caption=webp?U"导出 WebP":U"导出 GIF";exportSlices_=previousSlices;exportSliceId_=previousSliceId;exportPresets_.name->setText(presetName);updateExportPresetOptions();refresh();}

void Editor::beginAnimationLayerExport(const std::filesystem::path& path,const ExportConflictResolver& resolver){if(framePngBusy())return;auto options=gifOptions_;options.selection=false;options.layerId.clear();options.protection=ExportProtection(runtimePreferences_.index("files.exportProtection.Select"));if(!gifExplicitRange_&&options.loopSectionId.empty()){options.frameStart=1;options.frameEnd=int(currentDocument().timeline().state().frames.size());}auto plan=planAnimationLayerExport(currentDocument(),{},path.parent_path(),path.filename().u32string(),gifWebp_,resolver);if(!plan){status_=exportText(*this,"native.export.cancelledWritten");return;}exportAllLayers_=true;gifOptions_.layerId.clear();gifOptions_.selection=false;animationLayerJob_=true;animationLayerOptions_={options,gifWebp_};animationLayerPlan_=std::move(*plan);framePngPaths_=animationLayerPlan_.paths;exportSequenceMemoryName_=path.filename().u8string();exportedDirectory_=path.parent_path();if(!framePngTask_.begin(currentDocument(),framePngPaths_.size()))return;beginNativeExport(*this,currentDocument().identity());framePngProgress_=framePngTask_.progress();refresh();}

bool Editor::saveAnimationLayerExport(){wchar_t filename[32768]{};OPENFILENAMEW dialog{};dialog.lStructSize=sizeof(dialog);dialog.hwndOwner=GetActiveWindow();dialog.lpstrFile=filename;dialog.nMaxFile=32768;dialog.lpstrFilter=gifWebp_?L"WebP 图层批量\0*.webp\0\0":L"GIF 图层批量\0*.gif\0\0";dialog.lpstrDefExt=gifWebp_?L"webp":L"gif";dialog.Flags=OFN_EXPLORER|OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST;if(!chooseFormExportFile(&dialog))return false;try{beginAnimationLayerExport(filename,[this](const auto& path,const auto& suggested){return framePngConflict(path,suggested);});}catch(const std::exception& e){status_=exportText(*this,"workspace.export.error")+U" "+unicodeText(e.what());refresh();}return false;}

bool Editor::saveGifExport(){if(exportSlices_)return saveSliceExport();if(framePngMode_)return saveFramePngExport();if(!gifOptions_.layerId.empty()&&!currentDocument().timeline().hasLayer(gifOptions_.layerId)){exportAllLayers_=true;gifOptions_.layerId.clear();gifOptions_.selection=false;}if(exportAllLayers_)return saveAnimationLayerExport();const auto extension=gifWebp_?L".webp":L".gif";wchar_t filename[32768]{};auto name=std::filesystem::path(currentDocument().name()).stem().wstring()+extension;std::copy_n(name.c_str(),std::min<std::size_t>(name.size(),32767),filename);OPENFILENAMEW dialog{};dialog.lStructSize=sizeof(dialog);dialog.hwndOwner=GetActiveWindow();dialog.lpstrFile=filename;dialog.nMaxFile=32768;dialog.lpstrFilter=gifWebp_?L"WebP 动画\0*.webp\0\0":L"GIF 动画\0*.gif\0\0";dialog.lpstrDefExt=gifWebp_?L"webp":L"gif";dialog.Flags=OFN_EXPLORER|OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|(gifOptions_.layerId.empty()?OFN_OVERWRITEPROMPT:0);if(!chooseFormExportFile(&dialog)){if(CommDlgExtendedError())status_=U"无法打开导出文件对话框";return false;}try{auto options=gifOptions_;options.protection=ExportProtection(runtimePreferences_.index("files.exportProtection.Select"));if(!gifExplicitRange_ && options.loopSectionId.empty()){options.frameStart=1;options.frameEnd=int(currentDocument().timeline().state().frames.size());}auto output=std::filesystem::path(filename);const auto requested=output;const bool layerTarget=!options.layerId.empty();if(layerTarget){const auto& layer=currentDocument().timeline().state().layers[currentDocument().timeline().layerIndex(options.layerId)];auto stem=framePngExportStem(output.filename().u32string())+U"-"+framePngExportStem(layer.name,U"layer-1");output=output.parent_path()/std::filesystem::path(stem+(gifWebp_?U".webp":U".gif"));if(std::filesystem::exists(output)){std::filesystem::path suggested;for(int n=1;n<10000;++n){auto suffix=std::to_string(n);auto path=output.parent_path()/std::filesystem::path(stem+U" ("+std::u32string(suffix.begin(),suffix.end())+U")"+(gifWebp_?U".webp":U".gif"));if(!std::filesystem::exists(path)){suggested=path;break;}}if(suggested.empty())return false;const auto choice=framePngConflict(output,suggested);if(choice==ExportConflictChoice::Cancel)return false;if(choice==ExportConflictChoice::Rename||choice==ExportConflictChoice::RenameAll)output=suggested;}}const bool webp=gifWebp_;writeOrdinaryExport(currentDocument(),framePngTask_,framePngProgress_,scriptExporting_,scriptSaving_,scriptSaveClose_,[this]{refresh();},[this]{requestClose();},output,[options,webp](const Document& copy){return webp?encodeAnimationWebp(copy,options).bytes:encodeAnimationGif(copy,options).bytes;});exportedDirectory_=output.parent_path();rememberSuccessfulExport(layerTarget?requested:output);recordRecentExportPath(output);usageStatistics_.recordExport(gifWebp_?"webp":"gif");if(!gifWebp_)rememberNativeExportAnimation(*this,currentDocument().identity(),currentDocument().contentRevision(),output);else removeProperty(NativeExportAnimation::key);publishNativeExport(*this,currentDocument().identity(),gifWebp_?"webp":"gif");playExportSuccessSound();status_=exportText(*this,"workspace.export.done");return true;}catch(const OrdinaryExportCancelled&){status_=exportText(*this,"native.export.cancelledWritten");return false;}catch(const std::exception& e){status_=exportText(*this,"workspace.export.error")+U" "+unicodeText(e.what());invalidate();return false;}}

void Editor::createGifExportControls(){for(int i=0;i<3;++i){auto input=new PixelEntry(font_,skin_);input->numeric=true;input->deferredNumeric=true;input->numericExpressionFilter=true;input->numericSteppers=true;
 input->numericMinimum=1;input->numericMaximum=i==0?6400:1;
 input->numericMounted=[this,input]{return pending_==Pending::GifExport&&input->isVisible()&&input->isEnabled();};
 input->numericValue=[this,i]{return i==0?double(gifOptions_.scalePercent)/(framePngMode_&&frameSvg_?100.:1.):double(i==1?gifOptions_.frameStart:gifOptions_.frameEnd);};addChild(input);gifInputs_[i]=input;input->setVisible(false);auto change=[this,input,i]{try{std::size_t used=0;double v=std::stod(input->text(),&used);if(used!=input->text().size()||!std::isfinite(v))return;int n=int(std::floor((i==0&&framePngMode_&&frameSvg_?std::clamp(v,1.0,64.0)*100:std::clamp(v,1.0,i==0?6400.0:double(currentDocument().timeline().state().frames.size())))+.5));(i==0?gifOptions_.scalePercent:i==1?gifOptions_.frameStart:gifOptions_.frameEnd)=n;}catch(...){} };input->Change.connect(change);input->deferredCommit=change;input->blur=[]{};input->accept=[this]{resolve(true);};input->cancel=[this]{resolve(false);};}

    gifRange_=button(U"全部帧",[this]{PixelMenu menu(skin_);auto add=[&](std::u32string name,std::string id,bool range){auto item=new PixelMenuItem(font_,skin_,name);item->Click.connect([this,id,range]{gifExplicitRange_=range;gifOptions_.loopSectionId=id;refresh();});menu.addChild(item);};add(U"全部帧","",false);add(U"指定帧范围","",true);for(const auto& loop:currentDocument().timeline().state().loopSections)add(U"循环段："+loop.name,loop.id,false);auto at=gifRange_->bounds();menu.showPopup({at.x,at.y2()},display());requestFocus();});

    gifDirection_=button(U"正向",[this]{PixelMenu menu(skin_);const char32_t* names[]{U"正向",U"反向",U"正向往返",U"反向往返"};for(int i=0;i<4;++i){auto item=new PixelMenuItem(font_,skin_,names[i]);item->Click.connect([this,i]{gifOptions_.direction=GifDirection(i);refresh();});menu.addChild(item);}auto at=gifDirection_->bounds();menu.showPopup({at.x,at.y2()},display());requestFocus();});gifTrim_=button(U"裁切透明边",[this]{gifOptions_.trim=!gifOptions_.trim;refresh();});gifTrim_->iconSkin=&toolIcons_;gifTrim_->bareIconWithCaption=true;for(auto b:{gifRange_,gifDirection_,gifTrim_})b->setVisible(false);

  }

namespace {
__declspec(noinline) std::unique_ptr<Document> finishSheetSnapshot(DocumentSnapshot& snapshot){return std::make_unique<Document>(snapshot.finish());}
struct SheetResultNames {std::u32string document,layer;};
SheetResultNames sheetResultNames(ui::Widget& owner,const Document& source){auto name=exportText(owner,"workspace.spriteSheet.documentName");if(const auto at=name.find(U"{name}");at!=std::u32string::npos)name.replace(at,6,source.name());return {std::move(name),exportText(owner,"workspace.spriteSheet.layerName")};}
std::u32string sheetCountMessage(ui::Widget& owner,const char* key){auto text=exportText(owner,key);if(const auto at=text.find(U"{count}");at!=std::u32string::npos)text.replace(at,7,U"1");return text;}
std::u32string sheetFailure(ui::Widget& owner,const std::string& error){const std::map<std::string,const char*> keys{{"Sprite sheet dimensions exceed range","core.spriteSheet.dimensions"},{"Invalid sprite sheet area","core.spriteSheet.invalidArea"},{"Sprite sheet slice source unavailable","core.spriteSheet.areaMissing"},{"Sprite sheet loop missing","core.spriteSheet.loopMissing"},{"No sprite sheet items","core.spriteSheet.noItems"}};const auto found=keys.find(error);if(found!=keys.end())return exportText(owner,found->second);return exportText(owner,"workspace.spriteSheet.error")+U" "+unicodeText(error);}
__declspec(noinline) std::unique_ptr<Document> makeSheetDocument(const Document& source,const SpriteSheetOptions& options,const SheetResultNames& names){auto image=buildSpriteSheetImage(source,options);return std::make_unique<Document>(Document::fromSpriteSheetRaster(image.width,image.height,std::move(image.pixels),names.document,names.layer));}
std::unique_ptr<Document> buildSheetDocumentAsync(const Document& source,const SpriteSheetOptions& options,SheetResultNames names){
 auto snapshot=std::make_unique<DocumentSnapshot>(source);const auto selection=source.selection();const auto frames=source.selectedFrames();ui::MessageLoop loop(ui::Manager::getDefault());
 while(!snapshot->advance(source,std::chrono::steady_clock::now()+std::chrono::milliseconds(2)))loop.pumpMessages();
 auto task=std::async(std::launch::async,[snapshot=std::move(snapshot),selection,frames,options,names=std::move(names)]()mutable{auto source=finishSheetSnapshot(*snapshot);source->previewSelection(selection);source->restoreTimelineSelection({},frames);return makeSheetDocument(*source,options,names);});
 while(task.wait_for(std::chrono::milliseconds(0))!=std::future_status::ready){loop.pumpMessages();task.wait_for(std::chrono::milliseconds(4));}
 return task.get();
}
struct SheetPreviewWork {
 SheetResultNames names;
 std::unique_ptr<DocumentSnapshot> snapshot;
 SpriteSheetOptions options;
 std::optional<SelectionMask> selection;
 std::vector<std::string> frames;
 std::unique_ptr<Document> result;
};
struct SheetDialogState final:ui::Property {
 static constexpr const char* key="moonsprite.sprite-sheet-dialog";
 SheetDialogState():ui::Property(key){}
 std::shared_ptr<Document> source;
 std::filesystem::path sourcePath;
 std::uint64_t preview=0;
 bool busy=false,wantCapture=false;
 workspace::PreviewClock::time_point due;
 std::unique_ptr<DocumentSnapshot> snapshot;
 std::optional<SheetPreviewWork> ready;
 workspace::PreviewTask<SheetPreviewWork> work;
 std::function<void(std::unique_ptr<Document>)> publish;
 std::function<void()> closePreview;
 std::unique_ptr<ui::TooltipManager> tips=std::make_unique<ui::TooltipManager>();
};
std::shared_ptr<SheetDialogState> sheetState(ui::Widget& owner){return std::dynamic_pointer_cast<SheetDialogState>(owner.getProperty(SheetDialogState::key));}
Document& sheetDocument(ui::Widget& owner,Document& fallback){const auto state=sheetState(owner);return state&&state->source?*state->source:fallback;}
bool sameSheetOptions(const SpriteSheetOptions& a,const SpriteSheetOptions& b){
  auto fields=[](const auto& o){return std::tie(o.layout,o.constraint,o.fixedColumns,o.fixedRows,o.fixedWidth,o.fixedHeight,o.mergeDuplicates,o.ignoreEmpty,o.selection,o.splitLayers,o.splitLoopSections,o.frameScope,o.layerScope,o.selectedLayerIds,o.sliceId);};
  return fields(a)==fields(b);
}
}
void Editor::spriteSheetPreviewTick(){
 const auto state=sheetState(*this);
 if(pending_!=Pending::SpriteSheet||!sheetPreviewEnabled_||!state){sheetPreviewTimer_.stop();return;}
 if(state->busy)return;
 updateSpriteSheetPreview(false);
 auto& source=*state->source;
 try{
  if(std::none_of(projects_.begin(),projects_.end(),[&](const auto& session){return session->value==state->source;}))throw std::runtime_error("精灵表源文档已关闭");
  const auto now=workspace::PreviewClock::now();
  if(state->wantCapture&&now>=state->due){
   // legacy previewSpriteSheet commits the active source paste only when its
   // debounced preview starts. Merely opening/canceling keeps the pending paste.
   if(source.floating()){
    source.commitFloatingPaste();updateSpriteSheetPreview(false);state->due=now;
   }
   if(!state->snapshot)state->snapshot=std::make_unique<DocumentSnapshot>(source);
   const auto progress=state->snapshot->advanceChecked(source,now+std::chrono::milliseconds(2));
   if(progress==DocumentSnapshot::Progress::SourceChanged){sheetPreviewOptions_.reset();updateSpriteSheetPreview();return;}
   if(progress==DocumentSnapshot::Progress::Complete){
    SheetPreviewWork request;request.names=sheetResultNames(*this,source);request.snapshot=std::move(state->snapshot);request.options=sheetOptions_;request.selection=source.selection();request.frames=source.selectedFrames();
    state->ready=std::move(request);state->wantCapture=false;
    state->work.request(source.identity(),workspace::PreviewIntent::Preview,now,source.revision());
   }
  }
  auto completed=state->work.poll(source.identity(),[this,state]() -> std::optional<SheetPreviewWork>{++sheetPreviewBuilds_;auto result=std::move(state->ready);state->ready.reset();return result;},
   [](SheetPreviewWork& work,const std::function<bool()>& cancelled){
    if(cancelled())return false;
    auto source=finishSheetSnapshot(*work.snapshot);source->previewSelection(work.selection);source->restoreTimelineSelection({},work.frames);
    if(cancelled())return false;
    work.result=makeSheetDocument(*source,work.options,work.names);
    return !cancelled();
   },now);
  if(!completed)return;
  if(!completed->error.empty()||completed->cancelled||!completed->task||!completed->task->result)throw std::runtime_error(completed->error.empty()?"无法生成精灵表预览":completed->error);
  sheetPreviewValid_=true;state->publish(std::move(completed->task->result));refresh();
 }catch(const std::exception& e){
  sheetPreviewValid_=false;sheetPreviewEnabled_=false;sheetPreviewTimer_.stop();state->work.cancel();state->snapshot.reset();state->ready.reset();state->wantCapture=false;state->closePreview();
  status_=sheetFailure(*this,e.what());refresh();
 }
}
void Editor::updateSpriteSheetPreview(bool retryFailed){
 const auto state=sheetState(*this);
 if(pending_!=Pending::SpriteSheet||!sheetPreviewEnabled_||!state||state->busy)return;
 const auto& source=*state->source;
 const std::vector<std::string> emptyFrames;const std::string emptyId;
 const auto& frames=sheetOptions_.frameScope=="selected"?source.selectedFrames():emptyFrames;
 const auto& frame=sheetOptions_.frameScope=="selected"&&frames.empty()?source.frame().id:emptyId;
 const auto& layer=sheetOptions_.layerScope=="selected"&&sheetOptions_.selectedLayerIds.empty()?source.layer().id:emptyId;
 const auto selection=sheetOptions_.selection?source.selectionRevision():0;
 const bool current=sheetPreviewOptions_&&sameSheetOptions(*sheetPreviewOptions_,sheetOptions_)&&sheetPreviewIdentity_==source.identity()&&sheetPreviewRevision_==source.revision()&&sheetPreviewContent_==source.contentRevision()&&sheetPreviewSelection_==selection&&sheetPreviewFrame_==frame&&sheetPreviewLayer_==layer&&sheetPreviewFrames_==frames;
 if(current)return;
 sheetPreviewOptions_=sheetOptions_;sheetPreviewIdentity_=source.identity();sheetPreviewRevision_=source.revision();sheetPreviewContent_=source.contentRevision();sheetPreviewSelection_=selection;sheetPreviewFrame_=frame;sheetPreviewLayer_=layer;sheetPreviewFrames_=frames;
 sheetPreviewValid_=false;state->work.cancel();state->snapshot.reset();state->ready.reset();state->wantCapture=true;state->due=workspace::PreviewClock::now()+std::chrono::milliseconds(80);
 sheetPreviewTimer_.start();
}
void Editor::openSpriteSheet(){
 if(pending_!=Pending::None||!resolveGradientForIo()||(currentDocument().active()&&!currentDocument().floating()))return;
 configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));
 sheetOutputFile_=sheetOpenAfterExport_=sheetPreviewEnabled_=false;sheetPage_=0;
 sheetExportedPath_.clear();sheetDirectory_=preferredExportDirectory();
 if(sheetDirectory_.empty())try{sheetDirectory_=fillBrushLibraryDirectory().parent_path()/"exports";std::filesystem::create_directories(sheetDirectory_);}catch(const std::exception& e){status_=U"无法创建默认导出目录："+unicodeText(e.what());invalidate();return;}
 ensureProjects();auto state=std::make_shared<SheetDialogState>();state->source=activeDocument_;state->sourcePath=currentPath().empty()?currentDocument().sourceFilePath():currentPath();
 const auto weak=std::weak_ptr<SheetDialogState>(state);
 state->closePreview=[this,weak]{
  const auto state=weak.lock();if(!state||!state->preview)return;
  const bool wasPreview=currentDocument().identity()==state->preview;const auto active=activeDocument_;
  projects_.erase(std::remove_if(projects_.begin(),projects_.end(),[&](const auto& session){return session->value&&session->value->identity()==state->preview;}),projects_.end());state->preview=0;
  const auto wanted=wasPreview?state->source:active;
  const auto found=std::find_if(projects_.begin(),projects_.end(),[&](const auto& session){return session->value==wanted;});
  if(found!=projects_.end())restoreProject(std::size_t(found-projects_.begin()));
  else if(!projects_.empty())restoreProject(projects_.size()-1);
 };
 state->publish=[this,weak](std::unique_ptr<Document> result){
  const auto state=weak.lock();if(!state||!sheetPreviewEnabled_||pending_!=Pending::SpriteSheet)return;
  std::optional<ProjectViewState> view;std::optional<std::tuple<bool,bool,GridSettings>> grid;
  for(const auto& session:projects_)if(session->value&&session->value->identity()==state->preview){view=session->view;grid=std::make_tuple(session->value->showPixelGrid(),session->value->showCustomGrid(),session->value->customGrid());}
  const auto previous=state->preview;result->markSaved();addProject(std::move(*result));currentDocument().markSaved();currentRecovery().suppressed=true;
  if(view){currentView().canvas=view->canvas;currentView().zoom=view->zoom;currentView().rotation=view->rotation;currentView().tileRepeat=view->tileRepeat;currentView().guides=view->guides;currentView().isoViewEnabled=view->isoViewEnabled;bindTileRepeat(currentView().tileRepeat);}
  if(grid){currentDocument().setPixelGrid(std::get<0>(*grid),false);currentDocument().setCustomGrid(std::get<1>(*grid),std::get<2>(*grid),false);currentDocument().markSaved();}
  state->preview=currentDocument().identity();
  if(previous)projects_.erase(std::remove_if(projects_.begin(),projects_.end(),[&](const auto& session){return session->value&&session->value->identity()==previous;}),projects_.end());
  const auto found=std::find(projects_.begin(),projects_.end(),activeSession_);activeProject_=std::size_t(found-projects_.begin());reconcileDocumentPanes();refresh();
 };
 setProperty(state);
 state->tips->addTooltipFor(sheetButtons_[4],utf8Text(exportText(*this,"spriteSheet.mergeDuplicatesHint")));
 state->tips->addTooltipFor(sheetButtons_[5],utf8Text(exportText(*this,"spriteSheet.ignoreEmptyHint")));
 state->tips->addTooltipFor(sheetSplitLayers_,utf8Text(exportText(*this,"spriteSheet.layers.splitHint")));
 state->tips->addTooltipFor(sheetSplitLoops_,utf8Text(exportText(*this,"spriteSheet.frames.splitLoopsHint")));
 sheetOptions_={};sheetOptions_.fixedWidth=currentDocument().width()*4;sheetOptions_.fixedHeight=currentDocument().height()*4;
 sheetOptions_.selectedLayerIds=currentDocument().selectedLayerIdsWithGroups();
 sheetValue_->setText("4");auto defaultName=exportText(*this,"spriteSheet.output.defaultName");if(const auto at=defaultName.find(U"{name}");at!=std::u32string::npos)defaultName.replace(at,6,currentDocument().name());sheetName_->setText(std::filesystem::path(defaultName).u8string());
 sheetPreviewOptions_.reset();sheetPreviewValid_=false;sheetPreview_->clearImage();sheetPreview_->setVisible(false);
 pending_=Pending::SpriteSheet;menuBar_->setEnabled(false);discard_->caption=U"生成精灵表";keep_->caption=U"取消";
 discard_->setEnabled(true);discard_->setVisible(true);keep_->setVisible(true);dialogClose_->setVisible(true);refresh();
}

bool Editor::saveSpriteSheet(){
 const auto state=sheetState(*this);if(!state||state->busy)return false;
 const bool resumePreview=sheetPreviewEnabled_&&(!sheetPreviewValid_||state->wantCapture||state->work.busy());state->busy=true;state->work.cancel();state->snapshot.reset();state->ready.reset();state->wantCapture=false;
 struct Restore{std::function<void()> done;~Restore(){done();}}restore{[&]{state->busy=false;if(pending_==Pending::SpriteSheet){if(resumePreview&&sheetPreviewEnabled_){sheetPreviewOptions_.reset();updateSpriteSheetPreview();}refresh();}}};
 refresh();
 try{
  if(javascriptTrim(unicodeText(sheetName_->text())).empty()||sheetDirectory_.empty())throw std::runtime_error("请输入导出文件名和目录");
  const auto requested=exportFormPath();
  if(!std::filesystem::is_directory(sheetDirectory_))throw std::runtime_error("导出目录不存在");
  auto paths=resolveExportDestinations({requested},[this](const auto& path,const auto& suggested){return framePngConflict(path,suggested);});
  if(!paths)return false;const auto path=paths->front();
  auto& source=*state->source;auto snapshot=std::make_unique<DocumentSnapshot>(source);
  const auto options=sheetOptions_;const auto selection=source.selection();const auto frames=source.selectedFrames();
  ui::MessageLoop loop(ui::Manager::getDefault());
  while(!snapshot->advance(source,std::chrono::steady_clock::now()+std::chrono::milliseconds(2)))loop.pumpMessages();
  auto task=std::async(std::launch::async,[snapshot=std::move(snapshot),options,selection,frames,path]()mutable{
   auto source=finishSheetSnapshot(*snapshot);source->previewSelection(selection);source->restoreTimelineSelection({},frames);
   writeStaticImagePngAtomic(path,encodeSpriteSheet(*source,options));
  });
  while(task.wait_for(std::chrono::milliseconds(0))!=std::future_status::ready){loop.pumpMessages();task.wait_for(std::chrono::milliseconds(4));}
  task.get();sheetExportedPath_=path;rememberExportDirectory(path);recordRecentExportPath(path);usageStatistics_.recordExport("png-sprite-sheet");
  status_=sheetCountMessage(*this,"workspace.spriteSheet.exported");return true;
 }catch(const std::exception& e){status_=sheetFailure(*this,e.what());invalidate();return false;}
}

void Editor::setSpriteSheetLayout(int layout){
 auto& o=sheetOptions_;o.layout=SheetLayout(layout);
 if(layout<2)o.constraint=SheetConstraint::None;
 else if(layout==2){if(o.constraint==SheetConstraint::FixedRows)o.constraint=SheetConstraint::FixedColumns;if(o.constraint==SheetConstraint::FixedHeight)o.constraint=SheetConstraint::FixedWidth;}
 else {if(o.constraint==SheetConstraint::FixedColumns)o.constraint=SheetConstraint::FixedRows;if(o.constraint==SheetConstraint::FixedWidth)o.constraint=SheetConstraint::FixedHeight;}
 updateSpriteSheetPreview();refresh();
}

void Editor::createSpriteSheetControls(){sheetPreviewTimer_.Tick.connect([this]{spriteSheetPreviewTick();});sheetPreview_=new SpriteSheetPreview(skin_);addChild(sheetPreview_);

    const auto dropdown=[this](int index){auto value=new DialogBackground<PixelDropdown>(font_,skin_);configureDialogBackground(value);addChild(value);sheetButtons_[index]=value;return value;};
    // Slot zero is retained for existing diagnostics; actual layout uses segments.
    sheetButtons_[0]=button(U"排列",[this]{setSpriteSheetLayout(int(sheetOptions_.layout));});
    auto constraint=dropdown(1);constraint->changed=[this](int i){const bool columns=sheetOptions_.layout==SheetLayout::Columns;sheetOptions_.constraint=i==0?SheetConstraint::None:i==1?(columns?SheetConstraint::FixedRows:SheetConstraint::FixedColumns):(columns?SheetConstraint::FixedHeight:SheetConstraint::FixedWidth);updateSpriteSheetPreview();refresh();};
    auto frames=dropdown(2);frames->changed=[this](int i){const auto& loops=sheetDocument(*this,currentDocument()).timeline().state().loopSections;sheetOptions_.frameScope=i==0?"all":i==1?"selected":i>=2&&i-2<int(loops.size())?"loop:"+loops[i-2].id:"all";updateSpriteSheetPreview();refresh();};
    auto layers=dropdown(3);layers->setOptions({U"可见图层",U"所有图层",U"已选图层"});layers->changed=[this](int i){sheetOptions_.layerScope=i==0?"visible":i==1?"all":"selected";updateSpriteSheetPreview();refresh();};
    sheetButtons_[4]=button(U"合并重复项",[this]{sheetOptions_.mergeDuplicates=!sheetOptions_.mergeDuplicates;updateSpriteSheetPreview();refresh();});
    sheetButtons_[5]=button(U"忽略空缺项",[this]{sheetOptions_.ignoreEmpty=!sheetOptions_.ignoreEmpty;updateSpriteSheetPreview();refresh();});
    auto area=dropdown(6);area->changed=[this](int i){const auto& source=sheetDocument(*this,currentDocument());sheetOptions_.selection=i==1;sheetOptions_.sliceId=i>=2&&i-2<int(source.slices().size())?source.slices()[i-2].id:std::string{};updateSpriteSheetPreview();refresh();};
    area->optionEnabled=[this](int i){return i!=1||sheetDocument(*this,currentDocument()).selection().has_value();};
    for(auto b:sheetButtons_){b->setVisible(false);b->iconSkin=&toolIcons_;}

    sheetValue_=new PixelEntry(font_,skin_);sheetValue_->numeric=true;sheetValue_->deferredNumeric=true;sheetValue_->numericExpressionFilter=true;sheetValue_->numericSteppers=true;
    sheetValue_->numericMounted=[this]{return pending_==Pending::SpriteSheet&&sheetPage_==0&&sheetOptions_.constraint!=SheetConstraint::None;};
    sheetValue_->numericValue=[this]{const auto c=sheetOptions_.constraint;return double(c==SheetConstraint::FixedColumns?sheetOptions_.fixedColumns:c==SheetConstraint::FixedRows?sheetOptions_.fixedRows:c==SheetConstraint::FixedWidth?sheetOptions_.fixedWidth:sheetOptions_.fixedHeight);};addChild(sheetValue_);sheetValue_->setVisible(false);auto change=[this]{if(pending_!=Pending::SpriteSheet||sheetOptions_.constraint==SheetConstraint::None)return;try{std::size_t used=0;double v=std::stod(sheetValue_->text(),&used);if(used!=sheetValue_->text().size()||!std::isfinite(v))return;auto c=sheetOptions_.constraint;int minimum=1;if(c==SheetConstraint::FixedWidth||c==SheetConstraint::FixedHeight){int w=sheetDocument(*this,currentDocument()).width(),h=sheetDocument(*this,currentDocument()).height();if(sheetOptions_.selection&&sheetDocument(*this,currentDocument()).selection()){w=sheetDocument(*this,currentDocument()).selection()->width;h=sheetDocument(*this,currentDocument()).selection()->height;}for(const auto& slice:sheetDocument(*this,currentDocument()).slices())if(slice.id==sheetOptions_.sliceId){auto r=clampSliceRect(slice.rect,sheetDocument(*this,currentDocument()).width(),sheetDocument(*this,currentDocument()).height());w=r.width;h=r.height;}minimum=c==SheetConstraint::FixedWidth?w:h;}// NumberInput normalizes max first; the actual SpriteSheet callback
// then restores the source-area minimum for pixel dimensions.
int n=std::max(minimum,int(std::floor(std::min(c==SheetConstraint::FixedWidth||c==SheetConstraint::FixedHeight?262144.0:16384.0,std::max(double(minimum),v))+.5)));(c==SheetConstraint::FixedColumns?sheetOptions_.fixedColumns:c==SheetConstraint::FixedRows?sheetOptions_.fixedRows:c==SheetConstraint::FixedWidth?sheetOptions_.fixedWidth:sheetOptions_.fixedHeight)=n;updateSpriteSheetPreview();refresh();}catch(...){} };sheetValue_->Change.connect(change);sheetValue_->deferredCommit=change;sheetValue_->blur=[]{};sheetValue_->accept=[this]{resolve(true);};sheetValue_->cancel=[this]{resolve(false);};

    const char32_t* pages[]{U"布局",U"精灵",U"输出"};
    for(int i=0;i<3;++i){sheetPages_[i]=button(pages[i],[this,i]{sheetPage_=i;refresh();if(i==2&&sheetOutputFile_)sheetName_->requestFocus();});sheetPages_[i]->setVisible(false);}
    const char32_t* layouts[]{U"横向",U"纵向",U"按行",U"按列"};
    for(int i=0;i<4;++i){sheetLayouts_[i]=button(layouts[i],[this,i]{setSpriteSheetLayout(i);});sheetLayouts_[i]->setVisible(false);}
    sheetSplitLayers_=button(U"拆分图层",[this]{sheetOptions_.splitLayers=!sheetOptions_.splitLayers;updateSpriteSheetPreview();refresh();});
    sheetSplitLoops_=button(U"拆分循环节",[this]{sheetOptions_.splitLoopSections=!sheetOptions_.splitLoopSections;updateSpriteSheetPreview();refresh();});
    sheetFile_=button(U"输出文件",[this]{sheetOutputFile_=!sheetOutputFile_;refresh();if(sheetOutputFile_)sheetName_->requestFocus();});
    sheetOpenAfter_=button(U"导出后自动打开",[this]{sheetOpenAfterExport_=!sheetOpenAfterExport_;refresh();});
    sheetLocation_=button(U"",[this]{PixelMenu menu(skin_);buildExportLocationMenu(menu);const auto at=sheetLocation_->bounds();menu.showPopup({at.x,at.y2()},display());requestFocus();});
    sheetLocation_->iconSkin=&toolIcons_;sheetLocation_->icon="folderOpen";sheetLocation_->skinStyle="icon_button";
    sheetLivePreview_=button(U"预览",[this]{
      sheetPreviewEnabled_=!sheetPreviewEnabled_;
      if(sheetPreviewEnabled_){sheetPreviewTimer_.start();sheetPreviewOptions_.reset();updateSpriteSheetPreview();}
      else {sheetPreviewTimer_.stop();sheetPreviewOptions_.reset();sheetPreview_->clearImage();if(auto state=sheetState(*this)){state->work.cancel();state->snapshot.reset();state->ready.reset();state->wantCapture=false;state->closePreview();}}
      refresh();
    });
    for(auto control:{sheetSplitLayers_,sheetSplitLoops_,sheetFile_,sheetOpenAfter_,sheetLivePreview_}){control->iconSkin=&toolIcons_;control->bareIconWithCaption=true;control->setVisible(false);}
    sheetLocation_->setVisible(false);
    sheetName_=new DialogBackground<PixelEntry>(font_,skin_);configureDialogBackground(static_cast<DialogBackground<PixelEntry>*>(sheetName_));
    sheetName_->setMaxTextLength(160);addChild(sheetName_);sheetName_->setVisible(false);
    sheetName_->Change.connect([this]{refresh();});sheetName_->accept=[this]{resolve(true);};sheetName_->cancel=[this]{resolve(false);};

  }

void Editor::layoutSpriteSheet(gfx::Rect modal){
 const bool show=pending_==Pending::SpriteSheet;
 if(!show){for(auto b:sheetPages_)b->setVisible(false);for(auto b:sheetLayouts_)b->setVisible(false);for(auto b:{sheetSplitLayers_,sheetSplitLoops_,sheetFile_,sheetOpenAfter_,sheetLocation_,sheetLivePreview_})b->setVisible(false);sheetName_->setVisible(false);for(auto b:sheetButtons_)b->setVisible(false);sheetValue_->setVisible(false);sheetPreview_->setVisible(false);return;}
 auto place=[&](ui::Widget* control,int x,int y,int w,bool visible=true){control->setVisible(show&&visible);if(show&&visible)control->setBounds(toDisplay({modal.x+x,modal.y+y,w,textControlHeight}));};
 const auto state=sheetState(*this);const bool busy=state&&state->busy;
 const char* pageKeys[]{"section.layout","section.sprite","section.output"};const char* layoutKeys[]{"layout.horizontal","layout.vertical","layout.rows","layout.columns"};
 for(int i=0;i<3;++i)sheetPages_[i]->caption=exportText(*this,(std::string("spriteSheet.")+pageKeys[i]).c_str());
 for(int i=0;i<4;++i)sheetLayouts_[i]->caption=exportText(*this,(std::string("spriteSheet.")+layoutKeys[i]).c_str());
 sheetButtons_[4]->caption=exportText(*this,"spriteSheet.mergeDuplicates");sheetButtons_[5]->caption=exportText(*this,"spriteSheet.ignoreEmpty");
 sheetSplitLayers_->caption=exportText(*this,"spriteSheet.layers.split");sheetSplitLoops_->caption=exportText(*this,"spriteSheet.frames.splitLoops");
 sheetFile_->caption=exportText(*this,"spriteSheet.output.file");sheetOpenAfter_->caption=exportText(*this,"spriteSheet.output.openAfterExport");sheetLivePreview_->caption=exportText(*this,"spriteSheet.preview");keep_->caption=exportText(*this,"common.cancel");
 static_cast<PixelDropdown*>(sheetButtons_[3])->setOptions({exportText(*this,"spriteSheet.layers.visible"),exportText(*this,"spriteSheet.layers.all"),exportText(*this,"spriteSheet.layers.selected")});
 for(auto b:sheetButtons_)b->setEnabled(!busy);
 for(auto b:sheetPages_)b->setEnabled(!busy);for(auto b:sheetLayouts_)b->setEnabled(!busy);
 for(auto b:{sheetSplitLayers_,sheetSplitLoops_,sheetFile_,sheetOpenAfter_,sheetLocation_,sheetLivePreview_})b->setEnabled(!busy);
 sheetName_->setEnabled(!busy);sheetValue_->setEnabled(!busy);keep_->setEnabled(!busy);dialogClose_->setEnabled(!busy);
 const int width=modal.w-2*DialogLayout::inset;
 for(int i=0;i<3;++i){int left=i*(width+2)/3,right=(i+1)*(width+2)/3;place(sheetPages_[i],6+left-i,DialogLayout::bodyTop,right-left);sheetPages_[i]->active=sheetPage_==i;}
 const bool layout=sheetPage_==0,sprite=sheetPage_==1,output=sheetPage_==2;
 int layoutCell=0;for(auto b:sheetLayouts_)layoutCell=std::max(layoutCell,font_.measure(b->caption)+16);const bool wrapLayout=layoutCell*4>width;const int layoutShift=wrapLayout?22:0,layoutColumns=wrapLayout?2:4;for(int i=0;i<4;++i){const int col=i%layoutColumns;int left=col*(width+layoutColumns-1)/layoutColumns,right=(col+1)*(width+layoutColumns-1)/layoutColumns;place(sheetLayouts_[i],6+left-col,65+(i/layoutColumns)*22,right-left,layout);sheetLayouts_[i]->active=int(sheetOptions_.layout)==i;}
 for(auto b:sheetButtons_)b->setVisible(false);
 const auto c=sheetOptions_.constraint;
 auto constraint=static_cast<PixelDropdown*>(sheetButtons_[1]);const bool columns=sheetOptions_.layout==SheetLayout::Columns;
 constraint->setOptions({exportText(*this,"spriteSheet.constraint.none"),exportText(*this,columns?"spriteSheet.constraint.fixedRows":"spriteSheet.constraint.fixedColumns"),exportText(*this,columns?"spriteSheet.constraint.fixedHeight":"spriteSheet.constraint.fixedWidth")});constraint->setSelectedIndex(c==SheetConstraint::None?0:c==SheetConstraint::FixedColumns||c==SheetConstraint::FixedRows?1:2);
 auto& source=sheetDocument(*this,currentDocument());
 auto area=static_cast<PixelDropdown*>(sheetButtons_[6]);std::vector<std::u32string> areas{exportText(*this,"spriteSheet.area.canvas"),exportText(*this,"spriteSheet.area.selection")};int areaIndex=sheetOptions_.selection?1:0;
 for(const auto& slice:source.slices()){areas.push_back(slice.name);if(slice.id==sheetOptions_.sliceId)areaIndex=int(areas.size())-1;}area->setOptions(std::move(areas));area->setSelectedIndex(areaIndex);
 static_cast<PixelDropdown*>(sheetButtons_[3])->setSelectedIndex(sheetOptions_.layerScope=="visible"?0:sheetOptions_.layerScope=="all"?1:2);
 auto frames=static_cast<PixelDropdown*>(sheetButtons_[2]);std::vector<std::u32string> names{exportText(*this,"spriteSheet.frames.all"),exportText(*this,"spriteSheet.frames.selected")};int frameIndex=sheetOptions_.frameScope=="selected"?1:0;
 for(const auto& loop:source.timeline().state().loopSections){names.push_back(loop.name);if(sheetOptions_.frameScope=="loop:"+loop.id)frameIndex=int(names.size())-1;}frames->setOptions(std::move(names));frames->setSelectedIndex(frameIndex);

sheetButtons_[1]->setEnabled(sheetOptions_.layout==SheetLayout::Rows||sheetOptions_.layout==SheetLayout::Columns);
 place(sheetButtons_[1],6,103+layoutShift,c==SheetConstraint::None?width:width-82,layout);
 place(sheetValue_,modal.w-86,103+layoutShift,80,layout&&c!=SheetConstraint::None);
 sheetValue_->numericMaximum=c==SheetConstraint::FixedWidth||c==SheetConstraint::FixedHeight?262144:16384;sheetValue_->numericMinimum=1;sheetValue_->suffix=U"";
 if(c==SheetConstraint::FixedWidth||c==SheetConstraint::FixedHeight){int w=source.width(),h=source.height();if(sheetOptions_.selection&&source.selection()){w=source.selection()->width;h=source.selection()->height;}for(const auto& slice:source.slices())if(slice.id==sheetOptions_.sliceId){auto r=clampSliceRect(slice.rect,source.width(),source.height());w=r.width;h=r.height;}sheetValue_->numericMinimum=c==SheetConstraint::FixedWidth?w:h;sheetValue_->suffix=U"px";}

 if(c!=SheetConstraint::None&&!sheetValue_->hasFocus())sheetValue_->setText(std::to_string(c==SheetConstraint::FixedColumns?sheetOptions_.fixedColumns:c==SheetConstraint::FixedRows?sheetOptions_.fixedRows:c==SheetConstraint::FixedWidth?sheetOptions_.fixedWidth:sheetOptions_.fixedHeight));
 place(sheetButtons_[4],6,129+layoutShift,(width-2)/2,layout);place(sheetButtons_[5],8+(width-2)/2,129+layoutShift,(width-2)/2,layout);
 sheetButtons_[4]->icon=sheetOptions_.mergeDuplicates?"check":"checkboxUnchecked";sheetButtons_[5]->icon=sheetOptions_.ignoreEmpty?"check":"checkboxUnchecked";
 sheetButtons_[4]->bareIconWithCaption=sheetButtons_[5]->bareIconWithCaption=true;
 sheetButtons_[6]->setEnabled(!busy);sheetButtons_[4]->setEnabled(!busy);sheetButtons_[5]->setEnabled(!busy); place(sheetButtons_[6],6,65,width,sprite);
 const int splitWidth=std::max(font_.measure(sheetSplitLayers_->caption),font_.measure(sheetSplitLoops_->caption))+30;const int scopeWidth=width-splitWidth-2;place(sheetButtons_[3],6,103,scopeWidth,sprite);place(sheetSplitLayers_,8+scopeWidth,103,splitWidth,sprite);
 const auto& layers=sheetDocument(*this,currentDocument()).timeline().state().layers;int layerCount=0;
 for(const auto& layer:layers)if(sheetOptions_.layerScope=="all"||(sheetOptions_.layerScope=="visible"&&sheetDocument(*this,currentDocument()).layerEffectivelyVisible(layer))||(sheetOptions_.layerScope=="selected"&&(sheetOptions_.selectedLayerIds.empty()?layer.id==sheetDocument(*this,currentDocument()).layer().id:std::find(sheetOptions_.selectedLayerIds.begin(),sheetOptions_.selectedLayerIds.end(),layer.id)!=sheetOptions_.selectedLayerIds.end())))++layerCount;
 sheetSplitLayers_->setEnabled(layerCount>=2);
 sheetButtons_[2]->setEnabled(!sheetOptions_.splitLoopSections);
 place(sheetButtons_[2],6,141,scopeWidth,sprite);place(sheetSplitLoops_,8+scopeWidth,141,splitWidth,sprite);
 sheetSplitLoops_->setEnabled(!sheetDocument(*this,currentDocument()).timeline().state().loopSections.empty());
 auto check=[](PixelButton* control,bool value){control->icon=value?"check":"checkboxUnchecked";};
 check(sheetSplitLayers_,sheetOptions_.splitLayers);check(sheetSplitLoops_,sheetOptions_.splitLoopSections);
 place(sheetFile_,6,53,width,output);check(sheetFile_,sheetOutputFile_);
 place(sheetOpenAfter_,6,79,width,output&&sheetOutputFile_);check(sheetOpenAfter_,sheetOpenAfterExport_);
 place(sheetName_,6,117,width-22,output&&sheetOutputFile_);place(sheetLocation_,modal.w-26,117,20,output&&sheetOutputFile_);
 const int action=modalActionY(modal);
 discard_->caption=exportText(*this,sheetOutputFile_?"spriteSheet.action.export":"spriteSheet.action.create");
 const int createWidth=font_.measure(discard_->caption)+34,cancelWidth=std::max(66,font_.measure(keep_->caption)+16);
 place(sheetLivePreview_,6,action-modal.y,font_.measure(sheetLivePreview_->caption)+30);check(sheetLivePreview_,sheetPreviewEnabled_);
 place(keep_,modal.w-8-createWidth-cancelWidth,action-modal.y,cancelWidth);place(discard_,modal.w-6-createWidth,action-modal.y,createWidth);
 discard_->iconSkin=&toolIcons_;discard_->icon="export";discard_->iconWithCaption=true;
 discard_->setEnabled((!sheetOutputFile_||(!sheetDirectory_.empty()&&!javascriptTrim(unicodeText(sheetName_->text())).empty())));
 if(busy){discard_->setEnabled(false);discard_->caption=exportText(*this,sheetOutputFile_?"spriteSheet.action.export":"spriteSheet.action.create");for(auto b:sheetButtons_)b->setEnabled(false);sheetSplitLayers_->setEnabled(false);sheetSplitLoops_->setEnabled(false);}
 sheetPreview_->setVisible(false);
 if(state)state->tips->addTooltipFor(sheetLocation_,sheetDirectory_.u8string());
}

void Editor::switchStaticExportFormat(int format){const auto presetName=exportPresets_.name->text();const bool previousSlices=exportSlices_;const auto previousSliceId=exportSliceId_;const bool wasStatic=pending_==Pending::StaticExport,wasSvg=wasStatic&&staticSvg_;const bool wasAnimated=pending_==Pending::GifExport;const bool previousAllLayers=exportAllLayers_;const auto animation=gifOptions_;const bool explicitRange=gifExplicitRange_;const auto previous=exportOptions_;const auto previousName=exportFilename_->text();const auto previousDirectory=exportDirectory_;if(pending_!=Pending::None)resolve(false);openStaticExport();if(pending_!=Pending::StaticExport)return;exportProjectFormat_=format>=7?format:0;if(wasStatic||wasAnimated){gifOptions_=animation;gifExplicitRange_=explicitRange;}if(wasAnimated){exportFilename_->setText(previousName);exportDirectory_=previousDirectory;exportOptions_.scalePercent=animation.scalePercent;exportOptions_.trim=animation.trim;exportOptions_.trimCommon=animation.trimCommon;exportOptions_.selection=animation.selection&&currentDocument().selection().has_value();exportOptions_.layerId=animation.layerId;}if(wasStatic){exportFilename_->setText(previousName);exportDirectory_=previousDirectory;exportOptions_=previous;}exportAllLayers_=previousAllLayers;staticBmp_=format==1;staticIco_=format==2;staticSvg_=format==3;staticJpeg_=format==5;exportOptions_.automatic=format==4;if(staticSvg_&&wasStatic){exportOptions_.trim=previous.trim;exportOptions_.selection=previous.selection;}if(wasSvg&&!staticSvg_){exportOptions_.scalePercent=previous.scalePercent;exportOptions_.trim=previous.trim;exportOptions_.selection=previous.selection;}if(staticSvg_)exportOptions_.scalePercent=100;exportScaleInput_->suffix=staticSvg_?U"x":U"%";exportScaleInput_->setText(staticSvg_?"1":std::to_string(exportOptions_.scalePercent));discard_->caption=staticJpeg_?U"导出 JPEG":staticSvg_?U"导出 SVG":staticIco_?U"导出 ICO":staticBmp_?U"导出 BMP":U"导出 PNG";exportSlices_=previousSlices;exportSliceId_=previousSliceId;
 if(exportProjectFormat_){exportSlices_=false;exportSliceId_.clear();exportAllLayers_=false;exportOptions_.selection=false;exportOptions_.layerId.clear();discard_->caption=exportProjectFormat_==7?U"导出 PSD":exportProjectFormat_==8?U"导出 ASE":exportProjectFormat_==9?U"导出 ASEPRITE":U"导出 MoonSprite";if(exportProjectFormat_==10){exportOptions_.scalePercent=100;exportOptions_.trim=exportOptions_.trimCommon=false;exportScaleInput_->setText("100");}}
 exportPresets_.name->setText(presetName);updateExportPresetOptions();refresh();}

void Editor::openSvgExport(){switchStaticExportFormat(3);}

void Editor::openIcoExport(){openStaticExport();if(pending_!=Pending::StaticExport)return;staticIco_=true;discard_->caption=U"导出 ICO";refresh();}

void Editor::openBmpExport(){openStaticExport();if(pending_!=Pending::StaticExport)return;staticBmp_=true;discard_->caption=U"导出 BMP";refresh();}

void Editor::writeCurrentStaticExport(const std::filesystem::path& path){
 auto options=exportOptions_;options.protection=ExportProtection(runtimePreferences_.index("files.exportProtection.Select"));const int format=staticJpeg_?5:staticSvg_?3:staticIco_?2:staticBmp_?1:0;
 writeOrdinaryExport(currentDocument(),framePngTask_,framePngProgress_,scriptExporting_,scriptSaving_,scriptSaveClose_,[this]{refresh();},[this]{requestClose();},path,[options,format](const Document& copy){
  if(format==5)return encodeStaticImageJpeg(copy,options).bytes;
  if(format==3)return encodeStaticImageSvg(copy,options).bytes;
  if(format==2)return encodeStaticImageIco(copy,options).bytes;
  if(format==1)return encodeStaticImageBmp(copy,options).bytes;
  throw std::logic_error("Unexpected buffered export format");
 },format==0?std::optional{options}:std::nullopt);
}

void Editor::openDocumentExport(){if(pending_!=Pending::None||!resolveGradientForIo())return;if(pending_!=Pending::None||(currentDocument().active()&&!currentDocument().floating()))return;if(restoreExportMemory())return;const int preferred=runtimePreferences_.index("files.exportFormat.Select");if(preferred==0){switchStaticExportFormat(10);return;}if(currentDocument().timeline().state().frames.size()>1){openGifExport();return;}if(preferred==8){switchStaticExportFormat(7);return;}if(preferred==3||preferred==5){openGifExport();gifWebp_=preferred==3;discard_->caption=gifWebp_?U"导出 WebP":U"导出 GIF";refresh();return;}if(!supportedExportPreference(preferred)){unsupportedExportPreference();return;}switchStaticExportFormat(preferred==2?5:preferred==4?3:preferred==6?1:preferred==7?2:4);}

void Editor::setFrameSequenceFormat(FrameSequenceFormat format,bool automatic){const bool wasSvg=frameSvg_;frameJpeg_=format==FrameSequenceFormat::Jpeg;frameSvg_=format==FrameSequenceFormat::Svg;frameIco_=format==FrameSequenceFormat::Ico;frameBmp_=format==FrameSequenceFormat::Bmp;framePngAutomatic_=automatic;if(frameSvg_)gifOptions_.scalePercent=100;if(frameSvg_||wasSvg){gifInputs_[0]->suffix=frameSvg_?U"x":U"";gifInputs_[0]->setText(frameSvg_?"1":std::to_string(gifOptions_.scalePercent));}discard_->caption=frameSvg_?U"导出 SVG 序列":frameIco_?U"导出 ICO 序列":frameBmp_?U"导出 BMP 序列":U"导出 PNG 序列";refresh();}

void Editor::finishExportFolder(const std::filesystem::path& directory){if(directory.empty())return;try{projectFolderLauncher_(directory);}catch(const std::exception& e){status_=unicodeText(e.what());invalidate();}}

void Editor::exportAndOpenFolder(){if(framePngBusy())return;exportedDirectory_.clear();exportOpenFolderRequested_=true;resolve(true);if(pending_!=Pending::None&&!framePngBusy())exportOpenFolderRequested_=false;}

void Editor::createExportFormatControl(){exportOpenFolderButton_=button(U"导出并打开文件夹",[this]{exportAndOpenFolder();});exportOpenFolderButton_->skinStyle="text_button";exportOpenFolderButton_->setVisible(false);exportFormatButton_=button(U"格式",[this]{PixelMenu menu(skin_);if(pending_==Pending::GifExport&&framePngMode_){for(bool automatic:{false,true}){auto item=new PixelMenuItem(font_,skin_,automatic?U"PNG 自动":U"PNG RGBA");item->Click.connect([this,automatic]{setFrameSequenceFormat(FrameSequenceFormat::Png,automatic);});menu.addChild(item);}auto bmp=new PixelMenuItem(font_,skin_,U"BMP");bmp->Click.connect([this]{setFrameSequenceFormat(FrameSequenceFormat::Bmp);});menu.addChild(bmp);auto ico=new PixelMenuItem(font_,skin_,U"ICO");ico->Click.connect([this]{setFrameSequenceFormat(FrameSequenceFormat::Ico);});menu.addChild(ico);auto svg=new PixelMenuItem(font_,skin_,U"SVG");svg->Click.connect([this]{setFrameSequenceFormat(FrameSequenceFormat::Svg);});menu.addChild(svg);auto jpeg=new PixelMenuItem(font_,skin_,U"JPEG");jpeg->Click.connect([this]{setFrameSequenceFormat(FrameSequenceFormat::Jpeg);});menu.addChild(jpeg);auto at=exportFormatButton_->bounds();menu.showPopup({at.x,at.y2()},display());requestFocus();return;}auto add=[&](std::u32string name,std::function<void()> action){auto item=new PixelMenuItem(font_,skin_,name);item->Click.connect([this,action]{action();});menu.addChild(item);};add(U"PNG RGBA",[this]{switchStaticExportFormat(0);});add(U"GIF",[this]{switchAnimatedExportFormat(false);});add(U"WebP",[this]{switchAnimatedExportFormat(true);});add(U"PNG 自动",[this]{switchStaticExportFormat(4);});add(U"BMP",[this]{switchStaticExportFormat(1);});add(U"ICO",[this]{switchStaticExportFormat(2);});add(U"SVG",[this]{openSvgExport();});add(U"JPEG",[this]{switchStaticExportFormat(5);});for(auto text:{U"其它格式 · 未接入"}){auto item=new PixelMenuItem(font_,skin_,text);item->setEnabled(false);menu.addChild(item);}auto at=exportFormatButton_->bounds();menu.showPopup({at.x,at.y2()},display());requestFocus();});exportFormatButton_->setVisible(false);}

void Editor::ensureExportScaleButtons(){

    while(exportScaleButtons_.size()<runtimePreferences_.exportScales.size()){const auto i=exportScaleButtons_.size();auto b=button(U"",[this,i]{if(i>=runtimePreferences_.exportScales.size())return;const int value=runtimePreferences_.exportScales[i];const bool animated=pending_==Pending::GifExport;const bool svg=animated?(framePngMode_&&frameSvg_):staticSvg_;(animated?gifOptions_.scalePercent:exportOptions_.scalePercent)=value;auto entry=animated?gifInputs_[0]:exportScaleInput_;std::ostringstream text;text<<(svg?value/100.:value);entry->setText(text.str());refresh();});b->setVisible(false);exportScaleButtons_.push_back(b);}

  }

void Editor::createExportScalePresets(){ensureExportScaleButtons();exportScaleBar_=new PixelScrollBar(skin_,false);addChild(exportScaleBar_);exportScaleBar_->setVisible(false);exportScaleBar_->changed=[this](int value){exportScaleScroll_=value;layoutModal();invalidateRect(dialogDisplayBounds());};exportScaleBar_->wheelStep=40*uiScale;}

PixelDropdown* Editor::exportDropdown(PixelButton*& previous) {

    auto dropdown=new DialogBackground<PixelDropdown>(font_,skin_);configureDialogBackground(dropdown);addChild(dropdown);dropdown->setVisible(false);

    removeChild(previous);delete previous;previous=dropdown;return dropdown;

  }

std::wstring Editor::exportExtension()const {if(pending_==Pending::SpriteSheet)return L".png";if(pending_==Pending::StaticExport&&exportProjectFormat_)return exportProjectFormat_==7?L".psd":exportProjectFormat_==8?L".ase":exportProjectFormat_==9?L".aseprite":L".moonsprite";return pending_==Pending::GifExport?(framePngMode_?(frameJpeg_?L".jpg":frameSvg_?L".svg":frameIco_?L".ico":frameBmp_?L".bmp":L".png"):(gifWebp_?L".webp":L".gif")):(staticJpeg_?L".jpg":staticSvg_?L".svg":staticIco_?L".ico":staticBmp_?L".bmp":L".png");}

std::filesystem::path Editor::exportFormPath()const {
 // The existing sequence stem helper is the port of document-files.ts
 // sanitizeFileStem; a filename is not a path, including ordinary exports.
 if(pending_==Pending::SpriteSheet)return sheetDirectory_/std::filesystem::path(framePngExportStem(unicodeText(sheetName_->text()),U"MoonSprite-sprite-sheet")+U".png");
 const auto fallback=framePngExportStem(currentDocument().name());
 return exportDirectory_/std::filesystem::path(framePngExportStem(unicodeText(exportFilename_->text()),fallback)+std::filesystem::path(exportExtension()).u32string());
}

bool Editor::chooseFormExportFile(OPENFILENAMEW* dialog){

    try{auto path=exportFormPath();auto value=path.wstring();if(value.size()>=dialog->nMaxFile)throw std::runtime_error("导出路径过长");std::copy(value.begin(),value.end(),dialog->lpstrFile);dialog->lpstrFile[value.size()]=0;

      if(exportDirectory_.empty())return chooseExportFile_(dialog);

      if(!std::filesystem::is_directory(exportDirectory_))throw std::runtime_error("导出目录不存在");

      if((dialog->Flags&OFN_OVERWRITEPROMPT) && std::filesystem::exists(path) && MessageBoxW(GetActiveWindow(),L"文件已存在，是否覆盖？",L"导出",MB_YESNO|MB_ICONQUESTION)!=IDYES)return false;

      return true;

    }catch(const std::exception& e){status_=unicodeText(e.what());return false;}

  }

void Editor::chooseExportLocation(){

    auto& directory=pending_==Pending::SpriteSheet?sheetDirectory_:exportDirectory_;auto name=pending_==Pending::SpriteSheet?sheetName_:exportFilename_;
    wchar_t filename[32768]{};auto value=exportFormPath().wstring();std::copy_n(value.c_str(),std::min<size_t>(value.size(),32767),filename);

    OPENFILENAMEW dialog{};dialog.lStructSize=sizeof(dialog);dialog.hwndOwner=GetActiveWindow();dialog.lpstrFile=filename;dialog.nMaxFile=32768;dialog.lpstrFilter=L"导出文件\0*.*\0\0";dialog.Flags=OFN_EXPLORER|OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST;

    if(chooseExportFile_(&dialog)){auto path=std::filesystem::path(filename);directory=path.parent_path();name->setText(path.filename().u8string());refresh();}

  }

void Editor::buildExportLocationMenu(PixelMenu& menu){

    auto directory=[this]() -> std::filesystem::path& {return pending_==Pending::SpriteSheet?sheetDirectory_:exportDirectory_;};
    auto add=[&](const std::u32string& text,std::function<void()> action={}){auto item=new PixelMenuItem(font_,skin_,text);item->setEnabled(bool(action));if(action)item->Click.connect(std::move(action));menu.addChild(item);return item;};

    auto choose=add(exportText(*this,"app.export.choosePath"),[this]{try{chooseExportLocation();}catch(const std::exception& e){status_=unicodeText(e.what());}});choose->iconSkin=&toolIcons_;choose->icon="folderOpen";

    auto gallery=add(exportText(*this,"app.export.localGallery"),[this,directory]{try{const auto path=galleryDirectory();std::filesystem::create_directories(path);directory()=path;}catch(const std::exception& e){status_=unicodeText(e.what());}refresh();});gallery->iconSkin=&toolIcons_;gallery->icon="image";

    const auto sheet=sheetState(*this);const auto project=pending_==Pending::SpriteSheet&&sheet?sheet->sourcePath:(currentPath().empty()?currentDocument().sourceFilePath():currentPath());

    const auto root=recent_export_paths::parent(project.u8string());

    if(!root.empty())add([&]{auto label=exportText(*this,"app.export.projectRootDirectory");const auto at=label.find(U"{path}");if(at!=std::u32string::npos)label.replace(at,6,unicodeText(root));return label;}(),[this,root,directory]{directory()=std::filesystem::u8path(root);refresh();});

    menu.addChild(new PixelMenuSeparator(skin_));add(exportText(*this,"app.export.recentPaths"));

    const auto items=recent_export_paths::load(recentExportPathsPath());

    if(items.empty())add(exportText(*this,"app.export.noRecentPaths"));

    for(const auto& item:items)add(unicodeText(item.filePath),[this,path=item.filePath,directory]{directory()=std::filesystem::u8path(recent_export_paths::parent(path));refresh();});

  }

void Editor::showExportLocationMenu(){PixelMenu menu(skin_);buildExportLocationMenu(menu);const auto at=exportLocation_->bounds();menu.showPopup({at.x,at.y2()},display());requestFocus();}

void Editor::createExportComponents() {

    exportFilename_=new DialogBackground<PixelEntry>(font_,skin_);configureDialogBackground(static_cast<DialogBackground<PixelEntry>*>(exportFilename_));addChild(exportFilename_);

    exportLocation_=button(U"",[this]{showExportLocationMenu();});

    exportLocation_->iconSkin=&toolIcons_;exportLocation_->icon="folderOpen";exportLocation_->skinStyle="icon_button";exportLocation_->iconGroupCount=1;

    auto format=exportDropdown(exportFormatButton_);

    format->setOptions({U"PNG RGBA",U"PNG 自动",U"GIF",U"BMP",U"ICO",U"SVG",U"JPEG",U"WebP",U"PSD",U"ASEPRITE",U"MoonSprite 工程",U"ASE"});

    format->optionEnabled=[](int i){return i>=0&&i<=11;};

    format->changed=[this](int i){if(i==11){switchStaticExportFormat(8);return;}if(i==10){switchStaticExportFormat(10);return;}if(i==8||i==9){switchStaticExportFormat(i==8?7:9);return;}if(i==2||i==7){switchAnimatedExportFormat(i==7);return;}if(pending_==Pending::GifExport&&framePngMode_){setFrameSequenceFormat(i==6?FrameSequenceFormat::Jpeg:i==3?FrameSequenceFormat::Bmp:i==4?FrameSequenceFormat::Ico:i==5?FrameSequenceFormat::Svg:FrameSequenceFormat::Png,i==1);return;}if(i==2||i==7){switchAnimatedExportFormat(i==7);}else if(i==5)openSvgExport();else switchStaticExportFormat(i==6?5:i==1?4:i==3?1:i==4?2:0);};

    auto target=exportDropdown(exportLayerButton_);

    target->prepareOptions=[this,target]{std::vector<std::u32string> names{exportText(*this,"app.export.targetDocument"),exportText(*this,"app.export.targetSelection")};const bool gif=pending_==Pending::GifExport&&!framePngMode_;const auto& id=gif?gifOptions_.layerId:exportOptions_.layerId;int selected=(gif?gifOptions_.selection:exportOptions_.selection)?1:0;int index=2;for(const auto& layer:currentDocument().timeline().state().layers){names.push_back(exportText(*this,"app.export.targetLayer")+U": "+layer.name);if(layer.id==id)selected=index;++index;}if(!framePngMode_||pending_==Pending::StaticExport){if(exportAllLayers_)selected=int(names.size());names.push_back(exportText(*this,"app.export.allLayers"));if(exportSlices_&&exportSliceId_.empty())selected=int(names.size());names.push_back(exportText(*this,"app.export.allSlices"));for(const auto& slice:currentDocument().slices()){if(exportSlices_&&slice.id==exportSliceId_)selected=int(names.size());names.push_back(exportText(*this,"app.export.targetSlices")+U": "+slice.name);}}target->setOptions(std::move(names));target->setSelectedIndex(selected);};

    target->optionEnabled=[this](int i){const int layers=int(currentDocument().timeline().state().layers.size());if(i==1)return currentDocument().selection().has_value();if(framePngMode_&&pending_!=Pending::StaticExport)return i<layers+2;if(i>=layers+3)return !currentDocument().slices().empty();return true;};

    target->changed=[this](int i){const int layers=int(currentDocument().timeline().state().layers.size());exportSlices_=i>=layers+3;exportSliceId_.clear();if(i>=layers+4&&i-layers-4<int(currentDocument().slices().size()))exportSliceId_=currentDocument().slices()[i-layers-4].id;if(pending_==Pending::GifExport){exportAllLayers_=i==layers+2;gifOptions_.selection=i==1;gifOptions_.layerId=i>=2&&i<layers+2?currentDocument().timeline().state().layers[i-2].id:std::string{};}else{exportAllLayers_=i==layers+2;exportOptions_.selection=i==1;exportOptions_.layerId=i>=2&&i<layers+2?currentDocument().timeline().state().layers[i-2].id:std::string{};}refresh();};

    auto trim=exportDropdown(exportTrimButton_);trim->setOptions({U"不修剪",U"独立修剪",U"统一修剪"});trim->changed=[this](int i){exportOptions_.trim=i!=0;exportOptions_.trimCommon=i==2;refresh();};

    auto range=exportDropdown(gifRange_);range->prepareOptions=[this,range]{const bool still=staticExportFrameRange();std::vector<std::u32string> names;if(still)names.push_back(exportText(*this,"app.export.currentFrame"));names.push_back(exportText(*this,"app.export.gifAllFrames"));names.push_back(exportText(*this,"app.export.gifFrameRange"));int index=still?3:2,selected=still?0:gifExplicitRange_?1:0;for(const auto& loop:currentDocument().timeline().state().loopSections){names.push_back([&]{auto label=exportText(*this,"app.export.gifLoopSection");const auto at=label.find(U"{name}");if(at!=std::u32string::npos)label.replace(at,6,loop.name);return label;}());if(!still&&loop.id==gifOptions_.loopSectionId)selected=index;++index;}if(pending_==Pending::GifExport&&framePngMode_&&currentDocument().timeline().state().frames.size()>1)names.push_back(exportText(*this,"app.export.currentFrame"));range->setOptions(std::move(names));range->setSelectedIndex(selected);};

    range->changed=[this](int i){if(pending_==Pending::GifExport&&framePngMode_&&currentDocument().timeline().state().frames.size()>1&&i==int(currentDocument().timeline().state().loopSections.size())+2){const int format=frameJpeg_?5:frameSvg_?3:frameIco_?2:frameBmp_?1:framePngAutomatic_?4:0;switchStaticExportFormat(format);gifExplicitRange_=false;gifOptions_.loopSectionId.clear();return;}if(staticExportFrameRange()){if(i==0)return;--i;const auto animation=gifOptions_;const auto presetName=exportPresets_.name->text();const auto image=exportOptions_;const auto name=exportFilename_->text();const auto directory=exportDirectory_;const auto format=staticJpeg_?FrameSequenceFormat::Jpeg:staticSvg_?FrameSequenceFormat::Svg:staticIco_?FrameSequenceFormat::Ico:staticBmp_?FrameSequenceFormat::Bmp:FrameSequenceFormat::Png;resolve(false);openFramePngExport(false);exportPresets_.name->setText(presetName);updateExportPresetOptions();setFrameSequenceFormat(format,image.automatic);gifOptions_=animation;gifOptions_.scalePercent=image.scalePercent;gifOptions_.trim=image.trim;gifOptions_.trimCommon=image.trimCommon;exportFilename_->setText(name);exportDirectory_=directory;gifInputs_[0]->setText(frameSvg_?std::to_string(image.scalePercent/100.0):std::to_string(image.scalePercent));}gifExplicitRange_=i==1;gifOptions_.loopSectionId=i>=2&&i<int(currentDocument().timeline().state().loopSections.size())+2?currentDocument().timeline().state().loopSections[i-2].id:std::string{};refresh();};

    auto animationTrim=exportDropdown(gifTrim_);animationTrim->setOptions({U"不修剪",U"独立修剪",U"统一修剪"});animationTrim->changed=[this](int i){gifOptions_.trim=i!=0;gifOptions_.trimCommon=i==2;refresh();};

    auto direction=exportDropdown(gifDirection_);direction->setOptions({U"正向",U"反向",U"正向往返",U"反向往返"});direction->changed=[this](int i){gifOptions_.direction=GifDirection(i);refresh();};

    exportPresets_=PixelPresetControls::create([this]{auto e=new DialogBackground<PixelEntry>(font_,skin_);configureDialogBackground(e);addChild(e);return e;},

      [this](std::u32string label,std::function<void()> action){return button(std::move(label),std::move(action));},

      [this]{auto d=new DialogBackground<PixelDropdown>(font_,skin_);configureDialogBackground(d);addChild(d);return d;},toolIcons_,

      [this](int i){if(i>0&&i<=int(savedExportPresets_.size()))applyExportPreset(savedExportPresets_[i-1]);else if(i==0){exportPresets_.name->setText("");exportPresetFeedback_.clear();refresh();}},[this]{saveExportPreset();},[this]{deleteExportPreset();});

    exportPresets_.name->Change.connect([this]{layoutModal();invalidate();});

    loadExportPresets();updateExportPresetOptions();

  }

std::filesystem::path Editor::exportPresetPath()const {return exportPresetPathOverride_.empty()?palettePreferencePath().parent_path()/"export-presets-v1.txt":exportPresetPathOverride_;}

void Editor::updateExportPresetOptions(){std::vector<std::u32string> names{exportText(*this,"app.export.choosePreset")};int selected=0;for(const auto& preset:savedExportPresets_){names.push_back(unicodeText(preset.name+" · "+std::to_string(preset.kind?preset.animation.scalePercent:preset.image.scalePercent)+"%"));if(preset.name==exportPresets_.name->text())selected=int(names.size())-1;}exportPresets_.choices->setOptions(std::move(names));exportPresets_.choices->setSelectedIndex(selected);}

void Editor::loadExportPresets(){savedExportPresets_.clear();exportPresetsReadable_=true;try{if(!std::filesystem::exists(exportPresetPath()))return;std::ifstream in(exportPresetPath());std::string header;std::getline(in,header);const bool version7=header=="MoonSprite export-presets 7",version6=version7||header=="MoonSprite export-presets 6",version5=version6||header=="MoonSprite export-presets 5",version4=version5||header=="MoonSprite export-presets 4",version3=version4||header=="MoonSprite export-presets 3",version2=version3||header=="MoonSprite export-presets 2";if(!version2&&header!="MoonSprite export-presets 1")throw std::runtime_error("Preset version");while(in>>std::ws&&!in.eof()){ExportPreset p;int direction=0;if(!(in>>std::quoted(p.name)>>p.kind>>p.format>>p.explicitRange>>p.image.scalePercent>>p.image.trim>>p.image.trimCommon>>p.image.selection>>p.image.automatic>>std::quoted(p.image.layerId)>>p.animation.scalePercent>>p.animation.frameStart>>p.animation.frameEnd>>std::quoted(p.animation.loopSectionId)>>direction>>p.animation.trim)||p.name.empty()||p.kind<0||p.kind>2||p.format<0||p.format>10||(p.kind==1&&p.format==5)||(p.kind!=1&&p.format==6)||(p.format>6&&p.kind!=0)||p.image.scalePercent<1||p.image.scalePercent>6400||p.animation.scalePercent<1||p.animation.scalePercent>6400||p.animation.frameStart<1||p.animation.frameEnd<1||direction<0||direction>3)throw std::runtime_error("Preset data");if(version2&&!(in>>p.animation.trimCommon))throw std::runtime_error("Preset trim mode");if(version3&&!(in>>std::quoted(p.animation.layerId)))throw std::runtime_error("Preset layer");if(version4&&!(in>>p.animation.selection))throw std::runtime_error("Preset selection");if(version5&&!(in>>p.allLayers))throw std::runtime_error("Preset all layers");if(version6&&!(in>>p.slices>>std::quoted(p.sliceId)))throw std::runtime_error("Preset slices");if(version7&&!(in>>std::quoted(p.filename)>>std::quoted(p.directory)))throw std::runtime_error("Preset destination");p.animation.direction=GifDirection(direction);savedExportPresets_.push_back(std::move(p));}}catch(...){savedExportPresets_.clear();exportPresetsReadable_=false;exportPresetFeedback_=U"预设文件损坏，保存已禁用";}}

bool Editor::persistExportPresets(const std::vector<ExportPreset>& next){if(!exportPresetsReadable_)return false;try{std::ostringstream out;out<<"MoonSprite export-presets 7\n";for(const auto& p:next)out<<std::quoted(p.name)<<' '<<p.kind<<' '<<p.format<<' '<<p.explicitRange<<' '<<p.image.scalePercent<<' '<<p.image.trim<<' '<<p.image.trimCommon<<' '<<p.image.selection<<' '<<p.image.automatic<<' '<<std::quoted(p.image.layerId)<<' '<<p.animation.scalePercent<<' '<<p.animation.frameStart<<' '<<p.animation.frameEnd<<' '<<std::quoted(p.animation.loopSectionId)<<' '<<int(p.animation.direction)<<' '<<p.animation.trim<<' '<<p.animation.trimCommon<<' '<<std::quoted(p.animation.layerId)<<' '<<p.animation.selection<<' '<<p.allLayers<<' '<<p.slices<<' '<<std::quoted(p.sliceId)<<' '<<std::quoted(p.filename)<<' '<<std::quoted(p.directory)<<'\n';auto text=out.str();std::filesystem::create_directories(exportPresetPath().parent_path());writeExportBytesAtomic(exportPresetPath(),{text.begin(),text.end()});return true;}catch(...){exportPresetFeedback_=exportText(*this,"app.export.presetSaveFailed");return false;}}

void Editor::saveExportPreset(){for(auto input:{exportScaleInput_,gifInputs_[0],gifInputs_[1],gifInputs_[2]})if(input->hasFocus()&&input->isVisible()&&input->isEnabled())input->commitExpression();auto name=exportPresets_.name->text();const auto first=name.find_first_not_of(" \t\r\n"),last=name.find_last_not_of(" \t\r\n");if(first==std::string::npos){exportPresetFeedback_=exportText(*this,"app.export.presetNameRequired");refresh();return;}name=name.substr(first,last-first+1);ExportPreset p;p.name=name;p.filename=exportFilename_->text();p.directory=exportDirectory_.u8string();p.kind=pending_==Pending::StaticExport?0:framePngMode_?2:1;p.format=p.kind==0?(exportProjectFormat_?exportProjectFormat_:staticJpeg_?5:staticSvg_?3:staticIco_?2:staticBmp_?1:exportOptions_.automatic?4:0):(p.kind==1?(gifWebp_?6:0):frameJpeg_?5:frameSvg_?3:frameIco_?2:frameBmp_?1:framePngAutomatic_?4:0);p.explicitRange=gifExplicitRange_;p.image=exportOptions_;p.animation=gifOptions_;p.allLayers=p.kind!=2&&exportAllLayers_;p.slices=exportSlices_;p.sliceId=exportSliceId_;auto next=savedExportPresets_;next.erase(std::remove_if(next.begin(),next.end(),[&](const auto& item){return item.name==name;}),next.end());next.push_back(p);if(persistExportPresets(next)){savedExportPresets_=std::move(next);exportPresets_.name->setText(name);exportPresetFeedback_=confirmationName(exportText(*this,"app.export.presetSaved"),unicodeText(name));updateExportPresetOptions();}refresh();}

void Editor::deleteExportPreset(){auto name=exportPresets_.name->text();const auto first=name.find_first_not_of(" \t\r\n"),last=name.find_last_not_of(" \t\r\n");if(first==std::string::npos)return;name=name.substr(first,last-first+1);auto next=savedExportPresets_;next.erase(std::remove_if(next.begin(),next.end(),[&](const auto& p){return p.name==name;}),next.end());if(persistExportPresets(next)){savedExportPresets_=std::move(next);exportPresets_.name->setText("");exportPresetFeedback_.clear();updateExportPresetOptions();}refresh();}

void Editor::applyExportPreset(ExportPreset p){resolve(false);if(p.kind==0){openStaticExport();switchStaticExportFormat(p.format);gifOptions_=p.animation;gifExplicitRange_=p.explicitRange;const int count=int(currentDocument().timeline().state().frames.size());gifOptions_.frameStart=std::clamp(gifOptions_.frameStart,1,count);gifOptions_.frameEnd=std::clamp(gifOptions_.frameEnd,1,count);if(!gifOptions_.loopSectionId.empty()&&std::none_of(currentDocument().timeline().state().loopSections.begin(),currentDocument().timeline().state().loopSections.end(),[&](const auto& loop){return loop.id==gifOptions_.loopSectionId;}))gifOptions_.loopSectionId.clear();exportOptions_=p.image;exportAllLayers_=p.allLayers;if(!currentDocument().selection())exportOptions_.selection=false;if(!exportOptions_.layerId.empty()&&!currentDocument().timeline().hasLayer(exportOptions_.layerId)){exportAllLayers_=true;exportOptions_.layerId.clear();}if(exportAllLayers_){exportOptions_.layerId.clear();exportOptions_.selection=false;}exportScaleInput_->suffix=staticSvg_?U"x":U"%";exportScaleInput_->setText(staticSvg_?std::to_string(exportOptions_.scalePercent/100.0):std::to_string(exportOptions_.scalePercent));}else{if(p.kind==2){openFramePngExport(false);setFrameSequenceFormat(p.format==5?FrameSequenceFormat::Jpeg:p.format==3?FrameSequenceFormat::Svg:p.format==2?FrameSequenceFormat::Ico:p.format==1?FrameSequenceFormat::Bmp:FrameSequenceFormat::Png,p.format==4);}else {openGifExport();gifWebp_=p.format==6;discard_->caption=gifWebp_?U"导出 WebP":U"导出 GIF";}gifOptions_=p.animation;exportAllLayers_=p.kind==1&&p.allLayers;if(!currentDocument().selection())gifOptions_.selection=false;if(gifOptions_.selection)gifOptions_.layerId.clear();if(framePngMode_){gifOptions_.layerId.clear();gifOptions_.selection=false;}else if(!gifOptions_.layerId.empty()&&!currentDocument().timeline().hasLayer(gifOptions_.layerId)){exportAllLayers_=true;gifOptions_.layerId.clear();}if(exportAllLayers_){gifOptions_.layerId.clear();gifOptions_.selection=false;}const int count=int(currentDocument().timeline().state().frames.size());gifOptions_.frameStart=std::clamp(gifOptions_.frameStart,1,count);gifOptions_.frameEnd=std::clamp(gifOptions_.frameEnd,1,count);if(!gifOptions_.loopSectionId.empty()&&std::none_of(currentDocument().timeline().state().loopSections.begin(),currentDocument().timeline().state().loopSections.end(),[&](const auto& loop){return loop.id==gifOptions_.loopSectionId;}))gifOptions_.loopSectionId.clear();gifExplicitRange_=p.explicitRange;gifInputs_[0]->setText(framePngMode_&&frameSvg_?std::to_string(gifOptions_.scalePercent/100.0):std::to_string(gifOptions_.scalePercent));gifInputs_[1]->setText(std::to_string(gifOptions_.frameStart));gifInputs_[2]->setText(std::to_string(gifOptions_.frameEnd));}exportSlices_=p.slices&&!currentDocument().slices().empty();exportSliceId_=exportSlices_&&std::any_of(currentDocument().slices().begin(),currentDocument().slices().end(),[&](const auto& slice){return slice.id==p.sliceId;})?p.sliceId:std::string{};if(exportProjectFormat_){exportSlices_=false;exportSliceId_.clear();exportAllLayers_=false;exportOptions_.selection=false;exportOptions_.layerId.clear();discard_->caption=exportProjectFormat_==7?U"导出 PSD":exportProjectFormat_==8?U"导出 ASE":exportProjectFormat_==9?U"导出 ASEPRITE":U"导出 MoonSprite";if(exportProjectFormat_==10){exportOptions_.scalePercent=100;exportOptions_.trim=exportOptions_.trimCommon=false;exportScaleInput_->setText("100");}}if(!p.filename.empty()){exportFilename_->setText(p.filename);exportDirectory_=std::filesystem::u8path(p.directory);}exportPresets_.name->setText(p.name);exportPresetFeedback_.clear();updateExportPresetOptions();refresh();}

bool Editor::staticExportFrameRange() const {return pending_==Pending::StaticExport&&!exportProjectFormat_&&!exportSlices_&&!exportAllLayers_&&!exportOptions_.selection&&exportOptions_.layerId.empty()&&currentDocument().timeline().state().frames.size()>1;}

int Editor::exportScaleY() const {return DialogLayout::label(pending_==Pending::GifExport?(gifExplicitRange_?5:4):staticExportFrameRange()?3:2);}

void Editor::layoutExportForm(const gfx::Rect& modal) {

    const bool show=pending_==Pending::StaticExport||pending_==Pending::GifExport;

    const bool animated=pending_==Pending::GifExport,busy=framePngBusy();

    if(show){discard_->setEnabled(!busy);keep_->setEnabled(true);dialogClose_->setEnabled(true);exportFilename_->setEnabled(!busy);exportLocation_->setEnabled(!busy);exportLayerButton_->setEnabled(!busy&&!exportProjectFormat_);exportSelectionButton_->setEnabled(!busy&&!exportProjectFormat_&&currentDocument().selection().has_value());exportScaleInput_->setEnabled(!busy&&exportProjectFormat_!=10);exportTrimButton_->setEnabled(!busy&&!exportProjectFormat_);for(auto c:{static_cast<ui::Widget*>(exportPresets_.choices),static_cast<ui::Widget*>(exportPresets_.name),static_cast<ui::Widget*>(exportPresets_.save),static_cast<ui::Widget*>(exportPresets_.remove)})c->setEnabled(!busy);}

    ensureExportScaleButtons();for(auto b:exportScaleButtons_)b->setVisible(false);if(exportScaleBar_)exportScaleBar_->setVisible(false);

    for(auto c:{static_cast<ui::Widget*>(exportPresets_.choices),static_cast<ui::Widget*>(exportPresets_.name),static_cast<ui::Widget*>(exportPresets_.save),static_cast<ui::Widget*>(exportPresets_.remove)})c->setVisible(show);

    exportFilename_->setVisible(show);exportLocation_->setVisible(show);

    auto extensionControls=std::dynamic_pointer_cast<ExtensionExportControls>(getProperty("moonsprite.extension-export-controls"));if(!extensionControls){extensionControls=std::make_shared<ExtensionExportControls>();setProperty(extensionControls);}for(auto& control:extensionControls->controls)control.widget->setVisible(false);
    if(!show)return;
    const auto contributed=contributedExportOptions();
    for(const auto& option:contributed){auto found=std::find_if(extensionControls->controls.begin(),extensionControls->controls.end(),[&](const auto& control){return control.owner==option.owner&&control.id==option.id;});if(found==extensionControls->controls.end()){auto* toggle=new DialogBackground<PixelSwitch>(font_,skin_,unicodeText(option.label),option.value,[this,owner=option.owner,id=option.id](bool value){if(auto bridge=nativeExtensionBridge(*this);bridge&&bridge->setExportOption)bridge->setExportOption(owner,id,value);});configureDialogBackground(toggle);toggle->setId("extension-export-option");addChild(toggle);extensionControls->controls.push_back({option.owner,option.id,toggle});}}
    int extensionY=modal.y+modal.h-DialogLayout::footerInset-textControlHeight-UiSpacing::group-int(contributed.size())*(textControlHeight+UiSpacing::related);
    for(const auto& option:contributed)for(auto& control:extensionControls->controls)if(control.owner==option.owner&&control.id==option.id){if(control.tooltip!=option.tooltip){extensionControls->tips.removeTooltipFor(control.widget);if(!option.tooltip.empty())extensionControls->tips.addTooltipFor(control.widget,option.tooltip);control.tooltip=option.tooltip;}control.widget->caption=unicodeText(option.label);control.widget->setChecked(option.value);control.widget->setEnabled(!busy);control.widget->setBounds(toDisplay({modal.x+DialogLayout::inset,extensionY,modal.w-2*DialogLayout::inset,textControlHeight}));control.widget->setVisible(true);extensionY+=textControlHeight+UiSpacing::related;}
    configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));
    auto text=[this](const char* key){return exportText(*this,key);};
    keep_->caption=text("common.cancel");discard_->caption=text("app.menu.file.export");exportOpenFolderButton_->caption=text("app.export.exportAndOpenFolder");
    static_cast<PixelDropdown*>(exportFormatButton_)->setOptions({text("app.export.pngRgba"),text("app.export.pngAuto"),text("app.export.gif"),U"BMP (.bmp)",U"ICO (.ico)",text("app.export.svg"),text("app.export.jpegWhite"),text("app.export.webp"),text("app.export.psd"),text("app.export.aseprite"),text("saveAs.format.moonsprite"),text("app.export.ase")});
    const std::vector<std::u32string> trimLabels{text("app.export.trimNone"),text("app.export.trimIndividual"),text("app.export.trimCommon")};
    static_cast<PixelDropdown*>(exportTrimButton_)->setOptions(trimLabels);static_cast<PixelDropdown*>(gifTrim_)->setOptions(trimLabels);
    static_cast<PixelDropdown*>(gifDirection_)->setOptions({text("app.export.gifForward"),text("app.export.gifReverse"),text("app.export.gifForwardPingPong"),text("app.export.gifReversePingPong")});
    updateExportPresetOptions();
    exportPresets_.save->caption=text("app.export.savePreset");
    exportScaleInput_->numericMaximum=staticSvg_?64:6400;
    gifInputs_[0]->numericMaximum=framePngMode_&&frameSvg_?64:6400;
    gifInputs_[0]->suffix=framePngMode_&&frameSvg_?U"x":U"%";
    for(int i=1;i<3;++i)gifInputs_[i]->numericMaximum=std::max(1,int(currentDocument().timeline().state().frames.size()));


    const int x=modal.x+6,w=modal.w-12;int column=(w-2)/2,right=x+column+2;

    auto place=[&](ui::Widget* control,int left,int top,int width){control->setBounds(toDisplay({left,modal.y+top,width,textControlHeight}));};

    static_cast<PixelDropdown*>(exportFormatButton_)->setSelectedIndex(exportProjectFormat_?(exportProjectFormat_==10?10:exportProjectFormat_==8?11:exportProjectFormat_==7?8:9):(animated?framePngMode_&&frameJpeg_:staticJpeg_)?6:animated&&!framePngMode_?(gifWebp_?7:2):(animated?frameSvg_:staticSvg_)?5:(animated?frameIco_:staticIco_)?4:(animated?frameBmp_:staticBmp_)?3:(animated?framePngAutomatic_:exportOptions_.automatic)?1:0);

    column=std::clamp(std::max(column,font_.measure(exportFormatButton_->caption)+24),1,w-74);right=x+column+2;

    auto defaultName=std::filesystem::path(withExportExtension(currentDocument().name(),std::filesystem::path(exportExtension()).u32string()));

    if(exportFilename_->text().empty() || exportFilename_->text()==exportDefaultName_)exportFilename_->setText(defaultName.u8string());

    else {auto name=std::filesystem::path(withExportExtension(unicodeText(exportFilename_->text()),std::filesystem::path(exportExtension()).u32string()));if(name.u8string()!=exportFilename_->text())exportFilename_->setText(name.u8string());}

    exportDefaultName_=defaultName.u8string();

    exportFilename_->setEnabled(!busy);exportLocation_->setEnabled(!busy);

    place(exportFilename_,x,DialogLayout::field(),w-textControlHeight-2);exportLocation_->setBounds(toDisplay({x+w-textControlHeight,modal.y+DialogLayout::field(),textControlHeight,textControlHeight}));

    place(exportFormatButton_,x,DialogLayout::field(1),column);

    exportLayerButton_->setVisible(true);exportLayerButton_->setEnabled(!busy&&!exportProjectFormat_&&(!animated||!framePngMode_));

    if(animated)exportLayerButton_->caption=exportAllLayers_?text("app.export.allLayers"):gifOptions_.selection?text("app.export.targetSelection"):framePngMode_||gifOptions_.layerId.empty()?text("app.export.targetDocument"):currentDocument().timeline().hasLayer(gifOptions_.layerId)?currentDocument().timeline().state().layers[currentDocument().timeline().layerIndex(gifOptions_.layerId)].name:U"图层已删除 · 未接入";

    else exportLayerButton_->caption=exportAllLayers_?text("app.export.allLayers"):exportOptions_.selection?text("app.export.targetSelection"):exportOptions_.layerId.empty()?text("app.export.targetDocument"):currentDocument().timeline().state().layers[currentDocument().timeline().layerIndex(exportOptions_.layerId)].name;

    if(!animated||!framePngMode_)static_cast<PixelDropdown*>(exportLayerButton_)->prepareOptions();

    place(exportLayerButton_,right,DialogLayout::field(1),w-column-2);

    exportSelectionButton_->setVisible(false);

    exportPresets_.layout(toDisplay({x,modal.y+exportScaleY()+88,w,42}),font_);

    exportPresets_.save->setEnabled(exportPresetsReadable_&&!busy);exportPresets_.name->setEnabled(!busy);exportPresets_.choices->setEnabled(!busy);

    exportPresets_.remove->setEnabled(exportPresetsReadable_&&!busy&&std::any_of(savedExportPresets_.begin(),savedExportPresets_.end(),[this](const auto& p){return p.name==exportPresets_.name->text();}));

    if(animated){

      static_cast<PixelDropdown*>(gifRange_)->prepareOptions();static_cast<PixelDropdown*>(gifDirection_)->setSelectedIndex(int(gifOptions_.direction));

      place(gifRange_,x,DialogLayout::field(2),w);

      for(int i=1;i<3;++i)place(gifInputs_[i],i==1?x:right,DialogLayout::field(3),i==1?column:w-column-2);

      place(gifDirection_,x,DialogLayout::field(3)+(gifExplicitRange_?38:0),w);

      place(gifTrim_,x,exportScaleY()+50,w);static_cast<PixelDropdown*>(gifTrim_)->setSelectedIndex(gifOptions_.trimCommon?2:gifOptions_.trim?1:0);

    }else{

      if(staticExportFrameRange()){gifRange_->setVisible(true);gifRange_->setEnabled(!busy);static_cast<PixelDropdown*>(gifRange_)->prepareOptions();place(gifRange_,x,DialogLayout::field(2),w);}

      static_cast<PixelDropdown*>(exportTrimButton_)->setSelectedIndex(exportOptions_.trimCommon?2:exportOptions_.trim?1:0);

      place(exportTrimButton_,x,exportScaleY()+50,w);

      // Trim is a selector; a checkbox icon incorrectly implies two states.

      exportTrimButton_->icon.clear();exportTrimButton_->bareIconWithCaption=false;

    }

    const int scaleY=exportScaleY()+12,inputWidth=runtimePreferences_.exportScales.empty()?w:70;

    place(animated?gifInputs_[0]:exportScaleInput_,x,scaleY,inputWidth);

    const bool svg=animated?(framePngMode_&&frameSvg_):staticSvg_;

    const int current=animated?gifOptions_.scalePercent:exportOptions_.scalePercent;

    const int presetX=x+inputWidth+2,presetWidth=std::max(0,w-inputWidth-2);

    std::vector<int> widths;int total=0;for(int value:runtimePreferences_.exportScales){std::ostringstream text;text<<(svg?value/100.:value);const auto label=unicodeText(text.str())+(svg?U"x":U"%");const int width=std::max(28,font_.measure(label)+12);widths.push_back(width);total+=width-1;}

    exportScaleScroll_=0;exportScaleViewport_=toDisplay({presetX,modal.y+scaleY,presetWidth,textControlHeight});int at=presetX;

    for(std::size_t i=0;i<runtimePreferences_.exportScales.size();++i){auto b=exportScaleButtons_[i];const int value=runtimePreferences_.exportScales[i];std::ostringstream text;text<<(svg?value/100.:value);b->caption=unicodeText(text.str())+(svg?U"x":U"%");b->active=current==value;b->setEnabled(!busy);const auto full=toDisplay({at,modal.y+scaleY,widths[i],textControlHeight}).offset(-exportScaleScroll_,0);const auto clipped=full.createIntersection(exportScaleViewport_);b->paletteMaterialRect=gfx::Rect(full).offset(-clipped.origin());b->setBounds(clipped);b->paletteViewport=[this]{return exportScaleViewport_;};b->setVisible(full.x2()<=exportScaleViewport_.x2()&&!clipped.isEmpty());at+=widths[i]-1;}

    if(exportScaleBar_)exportScaleBar_->setVisible(false);

    if(!animated&&exportProjectFormat_==10){exportScaleInput_->setVisible(false);exportTrimButton_->setVisible(false);for(auto b:exportScaleButtons_)b->setVisible(false);if(exportScaleBar_)exportScaleBar_->setVisible(false);}

    const int action=modalActionY(modal),cancelWidth=std::max(48,font_.measure(keep_->caption)+12),folderWidth=font_.measure(exportOpenFolderButton_->caption)+12,exportWidth=std::max(48,font_.measure(discard_->caption)+12);

    keep_->setBounds(toDisplay({x,action,cancelWidth,textControlHeight}));

    discard_->setBounds(toDisplay({x+w-exportWidth,action,exportWidth,textControlHeight}));

    exportOpenFolderButton_->setBounds(toDisplay({x+w-exportWidth-2-folderWidth,action,folderWidth,textControlHeight}));

  }

std::vector<extension::ExportDialogOption> Editor::contributedExportOptions()const{auto options=extensionExportOptions(*this);const auto format=std::filesystem::path(exportExtension()).u8string().substr(1);options.erase(std::remove_if(options.begin(),options.end(),[&](const auto& option){return !option.formats.empty()&&std::find(option.formats.begin(),option.formats.end(),format)==option.formats.end();}),options.end());return options;}
int Editor::contributedExportHeight()const{const auto count=contributedExportOptions().size();return count?int(count)*(textControlHeight+UiSpacing::related)+UiSpacing::group:0;}
void Editor::openStaticExport(){if(pending_!=Pending::None||!resolveGradientForIo())return;exportProjectFormat_=0;exportSlices_=false;exportSliceId_.clear();exportAllLayers_=false;animationLayerJob_=false;exportOpenFolderRequested_=false;exportedDirectory_.clear();staticBmp_=false;staticIco_=false;staticSvg_=false;staticJpeg_=false;exportScaleInput_->suffix=U"%";if(pending_!=Pending::None||(currentDocument().active()&&!currentDocument().floating()))return;exportOptions_={};exportOptions_.scalePercent=runtimePreferences_.defaultExportScale();exportScaleScroll_=0;pending_=Pending::StaticExport;gifOptions_={};gifOptions_.frameEnd=int(currentDocument().timeline().state().frames.size());gifExplicitRange_=false;exportDirectory_=preferredExportDirectory();exportDefaultName_.clear();exportFilename_->setText("");exportPresets_.name->setText("");updateExportPresetOptions();menuBar_->setEnabled(false);exportScaleInput_->setText(std::to_string(exportOptions_.scalePercent));discard_->caption=U"导出 PNG";keep_->caption=U"取消";discard_->setVisible(true);keep_->setVisible(true);dialogClose_->setVisible(true);refresh();}

void Editor::beginStaticLayerExport(const std::filesystem::path& path,const ExportConflictResolver& resolver){if(framePngBusy())return;const int format=staticJpeg_?5:staticSvg_?3:staticIco_?2:staticBmp_?1:exportOptions_.automatic?4:0;auto plan=planStaticLayerExport(currentDocument(),{},path.parent_path(),path.filename().u32string(),format,resolver);if(!plan){status_=exportText(*this,"native.export.cancelledWritten");return;}exportAllLayers_=true;exportOptions_.layerId.clear();exportOptions_.selection=false;animationLayerJob_=true;animationLayerOptions_={};animationLayerOptions_.staticImage=true;animationLayerOptions_.image=exportOptions_;animationLayerOptions_.image.protection=ExportProtection(runtimePreferences_.index("files.exportProtection.Select"));animationLayerOptions_.format=format;animationLayerPlan_=std::move(*plan);framePngPaths_=animationLayerPlan_.paths;exportSequenceMemoryName_=path.filename().u8string();exportedDirectory_=path.parent_path();if(!framePngTask_.begin(currentDocument(),framePngPaths_.size()))return;beginNativeExport(*this,currentDocument().identity());framePngProgress_=framePngTask_.progress();refresh();}

bool Editor::saveStaticLayerExport(){wchar_t filename[32768]{};OPENFILENAMEW dialog{};dialog.lStructSize=sizeof(dialog);dialog.hwndOwner=GetActiveWindow();dialog.lpstrFile=filename;dialog.nMaxFile=32768;const auto extension=exportExtension().substr(1);dialog.lpstrDefExt=extension.c_str();dialog.lpstrFilter=staticJpeg_?L"JPEG 图层批量\0*.jpg\0\0":staticSvg_?L"SVG 图层批量\0*.svg\0\0":staticIco_?L"ICO 图层批量\0*.ico\0\0":staticBmp_?L"BMP 图层批量\0*.bmp\0\0":L"PNG 图层批量\0*.png\0\0";dialog.Flags=OFN_EXPLORER|OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST;if(!chooseFormExportFile(&dialog))return false;try{beginStaticLayerExport(filename,[this](const auto& path,const auto& suggested){return framePngConflict(path,suggested);});}catch(const std::exception& e){status_=exportText(*this,"workspace.export.error")+U" "+unicodeText(e.what());refresh();}return false;}

bool Editor::saveStaticExport(){if(exportProjectFormat_){using namespace winrt::Windows::Data::Json;JsonObject options;options.Insert(L"format",JsonValue::CreateStringValue(exportProjectFormat_==7?L"psd":exportProjectFormat_==8?L"ase":exportProjectFormat_==9?L"aseprite":L"moonsprite"));options.Insert(L"name",JsonValue::CreateStringValue(winrt::to_hstring(exportFilename_->text())));options.Insert(L"directory",JsonValue::CreateStringValue(exportDirectory_.wstring()));options.Insert(L"scalePercent",JsonValue::CreateNumberValue(exportOptions_.scalePercent));options.Insert(L"presetName",JsonValue::CreateStringValue(winrt::to_hstring(exportPresets_.name->text())));const auto json=winrt::to_string(options.Stringify());auto bridge=nativeExtensionBridge(*this);auto captured=bridge?bridge->capturedExportOptions:std::vector<extension::ExportDialogOption>{};const bool capturedForm=bridge&&bridge->exportFormCaptured;resolve(false);if(bridge){bridge->capturedExportOptions=std::move(captured);bridge->exportFormCaptured=capturedForm;}runScriptExport(json);return true;}if(exportSlices_)return saveSliceExport();if(!exportOptions_.layerId.empty()&&!currentDocument().timeline().hasLayer(exportOptions_.layerId)){exportAllLayers_=true;exportOptions_.layerId.clear();exportOptions_.selection=false;}if(exportAllLayers_)return saveStaticLayerExport();wchar_t filename[32768]{};auto name=(exportOptions_.layerId.empty()?std::filesystem::path(currentDocument().name()).stem():std::filesystem::path(staticLayerExportStem(currentDocument(),exportOptions_.layerId))).wstring()+(staticJpeg_?L".jpg":staticSvg_?L".svg":staticIco_?L".ico":staticBmp_?L".bmp":L".png");std::copy_n(name.c_str(),std::min<std::size_t>(name.size(),32767),filename);OPENFILENAMEW dialog{};dialog.lStructSize=sizeof(dialog);dialog.hwndOwner=GetActiveWindow();dialog.lpstrFile=filename;dialog.nMaxFile=32768;dialog.lpstrFilter=staticJpeg_?L"JPEG 图片\0*.jpg;*.jpeg\0\0":staticSvg_?L"SVG 图片\0*.svg\0\0":staticIco_?L"ICO 图片\0*.ico\0\0":staticBmp_?L"BMP 图片\0*.bmp\0\0":exportOptions_.automatic?L"PNG 自动 图片\0*.png\0\0":L"PNG RGBA 图片\0*.png\0\0";dialog.lpstrDefExt=staticJpeg_?L"jpg":staticSvg_?L"svg":staticIco_?L"ico":staticBmp_?L"bmp":L"png";dialog.Flags=OFN_EXPLORER|OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|(exportOptions_.layerId.empty()?OFN_OVERWRITEPROMPT:0);if(!chooseFormExportFile(&dialog)){const auto error=CommDlgExtendedError();if(error)status_=U"无法打开导出文件对话框";return false;}try{const auto requested=std::filesystem::path(filename);auto output=requested;const bool layerTarget=!exportOptions_.layerId.empty();
 if(layerTarget){const auto format=staticJpeg_?5:staticSvg_?3:staticIco_?2:staticBmp_?1:exportOptions_.automatic?4:0;const auto plan=planStaticLayerExport(currentDocument(),exportOptions_.layerId,requested.parent_path(),requested.filename().u32string(),format,[this](const auto& path,const auto& suggested){return framePngConflict(path,suggested);});if(!plan){status_=exportText(*this,"native.export.cancelledWritten");return false;}output=plan->paths.front();}
 writeCurrentStaticExport(output);exportedDirectory_=output.parent_path();rememberSuccessfulExport(layerTarget?requested:output);recordRecentExportPath(output);usageStatistics_.recordExport(staticJpeg_?"jpeg":staticSvg_?"svg":staticIco_?"ico":staticBmp_?"bmp":"png");publishNativeExport(*this,currentDocument().identity(),staticJpeg_?"jpeg":staticSvg_?"svg":staticIco_?"ico":staticBmp_?"bmp":exportOptions_.automatic?"png-auto":"png-rgba");playExportSuccessSound();status_=exportText(*this,"workspace.export.done");return true;}catch(const OrdinaryExportCancelled&){status_=exportText(*this,"native.export.cancelledWritten");return false;}catch(const std::exception& e){status_=U"导出失败："+unicodeText(e.what());invalidate();return false;}}

void Editor::createStaticExportControls(){exportScaleInput_=new PixelEntry(font_,skin_);exportScaleInput_->numeric=true;exportScaleInput_->deferredNumeric=true;exportScaleInput_->numericExpressionFilter=true;exportScaleInput_->numericSteppers=true;
 exportScaleInput_->numericMinimum=1;exportScaleInput_->numericMaximum=6400;
 exportScaleInput_->numericMounted=[this]{return pending_==Pending::StaticExport&&exportScaleInput_->isVisible()&&exportScaleInput_->isEnabled();};
 exportScaleInput_->numericValue=[this]{return double(exportOptions_.scalePercent)/(staticSvg_?100.:1.);};exportScaleInput_->suffix=U"%";addChild(exportScaleInput_);exportScaleInput_->setVisible(false);auto change=[this]{try{std::size_t used=0;double v=std::stod(exportScaleInput_->text(),&used);if(used==exportScaleInput_->text().size()&&std::isfinite(v))exportOptions_.scalePercent=int(std::floor((staticSvg_?std::clamp(v,1.0,64.0)*100:std::clamp(v,1.0,6400.0))+.5));}catch(...){} };exportScaleInput_->Change.connect(change);exportScaleInput_->deferredCommit=change;exportScaleInput_->blur=[]{};exportScaleInput_->accept=[this]{resolve(true);};exportScaleInput_->cancel=[this]{resolve(false);};exportTrimButton_=button(U"修剪",[this]{PixelMenu menu(skin_);const char32_t* names[]{U"不修剪",U"独立修剪",U"统一修剪"};for(int mode=0;mode<3;++mode){auto item=new PixelMenuItem(font_,skin_,names[mode]);item->checked=[this,mode]{return mode==(exportOptions_.trimCommon?2:exportOptions_.trim?1:0);};item->Click.connect([this,mode]{exportOptions_.trim=mode!=0;exportOptions_.trimCommon=mode==2;refresh();});menu.addChild(item);}auto at=exportTrimButton_->bounds();menu.showPopup({at.x,at.y2()},display());requestFocus();});exportSelectionButton_=button(U"仅像素选区",[this]{exportOptions_.selection=!exportOptions_.selection;exportOptions_.layerId.clear();refresh();});exportLayerButton_=button(U"导出目标",[this]{PixelMenu menu(skin_);auto add=[&](std::u32string name,std::string id){auto item=new PixelMenuItem(font_,skin_,name);item->checked=[this,id]{return !exportOptions_.selection&&exportOptions_.layerId==id;};item->Click.connect([this,id]{exportOptions_.selection=false;exportOptions_.layerId=id;refresh();});menu.addChild(item);};add(U"整幅文档",{});for(const auto& layer:currentDocument().timeline().state().layers)add(U"图层："+layer.name,layer.id);auto at=exportLayerButton_->bounds();menu.showPopup({at.x,at.y2()},display());requestFocus();});exportLayerButton_->setVisible(false);for(auto b:{exportTrimButton_,exportSelectionButton_}){b->iconSkin=&toolIcons_;b->bareIconWithCaption=true;b->setVisible(false);}}

void Editor::createResizeControls(){imageResizeTimer_.Tick.connect([this]{tickImageResize();});auto state=resizeForm(*this);for(int i=0;i<4;++i){auto input=new ScriptNumberEntry(font_,skin_,100,1,i<2?16384:6400,1,false);input->suffix=i<2?U"px":U"%";addChild(input);resizeInputs_[i]=input;input->setVisible(false);input->changed=[this,i](double raw){if(resizeUpdating_||imageResizeTask_||pending_!=Pending::ImageResize)return;const bool horizontal=i%2==0;const int original=horizontal?currentDocument().width():currentDocument().height();const double value=i<2?raw:original*std::clamp(raw,1.,6400.)/100.;const int n=int(std::clamp(std::floor(value+.5),1.,16384.));resizeDetectionStatus_=resizeText(*this,"imageResize.detectScaleHint");(horizontal?resizeWidth_:resizeHeight_)=n;if(resizeLocked_)(horizontal?resizeHeight_:resizeWidth_)=std::max(1,int(std::floor(double(n)*(horizontal?currentDocument().height():currentDocument().width())/original+.5)));auto state=resizeForm(*this);state->percent[0]=std::max(1.,std::floor(100.*resizeWidth_/currentDocument().width()+.5));state->percent[1]=std::max(1.,std::floor(100.*resizeHeight_/currentDocument().height()+.5));updateResizeFields();invalidate();};input->submitted=[this]{resolve(true);};input->cancel=[this]{resolve(false);};auto label=new ScriptNumberLabel([this,i]{return dynamic_cast<ScriptNumberEntry*>(resizeInputs_[i]);});label->setId("image-resize-number-label");addChild(label);state->labels[i]=label;label->setVisible(false);}
 resizeLock_=button(U"",[this]{if(imageResizeTask_)return;resizeLocked_=!resizeLocked_;updateResizeFields();});resizeLock_->iconSkin=&toolIcons_;resizeLock_->skinStyle="icon_button";resizeLock_->setVisible(false);
 auto method=new PixelDropdown(font_,skin_);addChild(method);resizeMethod_=method;method->setOptions({U"最近邻（像素）",U"平滑（双线性）"});method->setSelectedIndex(0);method->changed=[this](int i){if(!imageResizeTask_)resizeMethodValue_=i==0?ImageInterpolation::Nearest:ImageInterpolation::Smooth;};method->setVisible(false);
 resizeDetect_=button(U"识别倍率",[this]{beginImageScaleDetection();});resizeDetect_->iconSkin=&toolIcons_;resizeDetect_->icon="extractColors";resizeDetect_->iconWithCaption=true;resizeDetect_->setVisible(false);state->tips.addTooltipFor(resizeDetect_,u8"识别最近邻放大形成的重复像素块");}


namespace {
struct CurveChannelTabs final:ui::Property {
  std::array<PixelButton*,4> buttons{};
  CurveChannelTabs():ui::Property("moonsprite.curve-channel-tabs"){}
};
std::shared_ptr<CurveChannelTabs> curveChannelTabs(ui::Widget& owner) {
  return std::dynamic_pointer_cast<CurveChannelTabs>(owner.getProperty("moonsprite.curve-channel-tabs"));
}
}
void Editor::createAdjustmentControls(){

    curveEditor_=new CurveEditorNative(skin_);addChild(curveEditor_);curveEditor_->changed=[this]{previewAdjustment();};curveChannelButton_=button(U"RGB",[this]{curveChannel_=(curveChannel_+1)%4;curveEditor_->selectChannel();updateAdjustmentControls();});curveResetButton_=button(U"重置通道",[this]{curveEditor_->resetChannel();});curveDeleteButton_=button(U"删除点",[this]{curveEditor_->deleteSelected();});for(auto b:{curveChannelButton_,curveResetButton_,curveDeleteButton_})b->setVisible(false);curveResetButton_->skinStyle="text_button";curveResetButton_->icon.clear();curveResetButton_->iconSkin=&toolIcons_;curveDeleteButton_->skinStyle="text_button";curveDeleteButton_->icon.clear();curveDeleteButton_->iconSkin=&toolIcons_;

    auto tabs=std::make_shared<CurveChannelTabs>();setProperty(tabs);
    const char32_t* channelNames[]{U"RGB",U"红",U"绿",U"蓝"};
    for(int i=0;i<4;++i){auto tab=button(channelNames[i],[this,i]{curveChannel_=i;curveEditor_->selectChannel();updateAdjustmentControls();layoutModal();});tab->setId("curve-channel-tab");tab->iconGroupCount=4;tab->iconGroupIndex=i;tab->setVisible(false);tabs->buttons[i]=tab;}

    for(int i=0;i<3;++i){auto input=new PixelEntry(font_,skin_);input->numeric=true;addChild(input);adjustmentInputs_[i]=input;input->setVisible(false);auto changed=[this,input,i]{try{std::size_t used=0;double v=std::stod(input->text(),&used);if(used!=input->text().size() || !std::isfinite(v))return;if(adjustmentSpec_.kind==ColorAdjustmentKind::Curves){curveEditor_->setCoordinate(i,v);return;}double lo=-100,hi=100;if(adjustmentSpec_.kind==ColorAdjustmentKind::HueSaturation && i==0){lo=adjustmentSpec_.colorize?0:-180;hi=adjustmentSpec_.colorize?360:180;}if(adjustmentSpec_.colorize && i==1)lo=0;v=std::clamp(std::floor(v+.5),lo,hi);if(adjustmentSpec_.kind==ColorAdjustmentKind::ColorBalance)adjustmentSpec_.balance[adjustmentTone_][i]=v;else if(adjustmentSpec_.kind==ColorAdjustmentKind::BrightnessContrast)(i?adjustmentSpec_.contrast:adjustmentSpec_.brightness)=v;else (i==0?adjustmentSpec_.hue:i==1?adjustmentSpec_.saturation:adjustmentSpec_.lightness)=v;previewAdjustment();}catch(...){} };input->Change.connect(changed);input->blur=changed;input->accept=[this]{resolve(true);};input->cancel=[this]{resolve(false);};}

    for(int i=0;i<3;++i){

      auto slider=new DialogBackground<PixelSlider>(font_,skin_);configureDialogBackground(slider);addChild(slider);

      adjustmentSliders_[i]=slider;slider->percentage=false;slider->numberSuffix.clear();slider->setVisible(false);

      slider->changed=[this,i](int value){adjustmentInputs_[i]->setText(std::to_string(value));adjustmentInputs_[i]->Change();};

    }

    adjustmentPreview_=switchButton(U"实时预览",adjustmentPreviewEnabled_,[this](bool checked){adjustmentPreviewEnabled_=checked;previewAdjustment();});adjustmentPreview_->icon="eye";adjustmentColorize_=button(U"着色",[this]{if(adjustmentSpec_.kind==ColorAdjustmentKind::ColorBalance){adjustmentSpec_.preserveLuminosity=!adjustmentSpec_.preserveLuminosity;previewAdjustment();return;}auto current=std::array<double,3>{adjustmentSpec_.hue,adjustmentSpec_.saturation,adjustmentSpec_.lightness};if(!adjustmentSpec_.colorize){relativeHsl_=current;if(!hasColorizedHsl_){auto c=currentDocument().palette().primary;const double r=(c&255)/255.0,g=((c>>8)&255)/255.0,b=((c>>16)&255)/255.0,hi=std::max({r,g,b}),lo=std::min({r,g,b}),d=hi-lo;const double h=d==0?0:std::fmod((hi==r?(g-b)/d:hi==g?(b-r)/d+2:(r-g)/d+4)*60+360,360);colorizedHsl_={std::floor(h+.5),25,adjustmentSpec_.lightness};}current=colorizedHsl_;}else{colorizedHsl_=current;hasColorizedHsl_=true;current=relativeHsl_;}adjustmentSpec_.colorize=!adjustmentSpec_.colorize;adjustmentSpec_.hue=current[0];adjustmentSpec_.saturation=current[1];adjustmentSpec_.lightness=current[2];previewAdjustment();});{const char32_t* tones[]{U"阴影",U"中间调",U"高光"};for(int i=0;i<3;++i){adjustmentToneButtons_[i]=button(tones[i],[this,i]{adjustmentTone_=i;updateAdjustmentControls();});adjustmentToneButtons_[i]->setVisible(false);}adjustmentToneButton_=adjustmentToneButtons_[1];}adjustmentColorize_->skinStyle="checkbox";for(auto tone:adjustmentToneButtons_)tone->setVisible(false);for(auto b:{adjustmentPreview_,adjustmentColorize_}){b->setVisible(false);b->iconSkin=&toolIcons_;b->bareIconWithCaption=true;}

  }

namespace {
std::vector<std::string> selectedPropertyTargets(const Document& document){
  auto targets=document.selectedGroupIds();
  if(targets.empty()&&document.selectedGroupId())targets.push_back(*document.selectedGroupId());
  targets.erase(std::remove_if(targets.begin(),targets.end(),[&](const auto& id){return !document.findGroup(id);}),targets.end());
  if(!document.selectedGroupId() || targets.size()!=1){
    for(const auto& id:document.timelineSelection().layers)
      if(document.timeline().hasLayer(id) && std::find(targets.begin(),targets.end(),id)==targets.end())targets.push_back(id);
  }
  return targets;
}
}
void Editor::openSelectedLayerProperties(){if(pending_!=Pending::None)return;if(!currentDocument().hasSelectedGroups()&&currentDocument().layer().kind=="adjustment"&&currentDocument().timelineSelection().layers.size()<=1){openGradientMapLayer();return;}auto ids=selectedPropertyTargets(currentDocument());if(!ids.empty())showLayerOpacity(ids);}

void Editor::openLayerPropertiesFor(std::size_t index){if(pending_!=Pending::None)return;TimelineRows rows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_);const auto* row=rows.at(int(index));if(!row)return;const auto id=row->id;if(row->kind==LayerPanelKind::Layer&&currentDocument().timeline().hasLayer(id)&&currentDocument().timeline().state().layers[currentDocument().timeline().layerIndex(id)].kind=="adjustment"){currentDocument().selectLayer(id);openGradientMapLayer();return;}if(timelineGesture_.kind)finishTimelineGesture(true);auto targets=selectedPropertyTargets(currentDocument());if(targets.size()<2||std::find(targets.begin(),targets.end(),id)==targets.end())targets={id};showLayerOpacity(targets);}

void Editor::syncLayerPropertiesSelection(){
  if(pending_!=Pending::LayerOpacity)return;
  auto state=std::dynamic_pointer_cast<LayerPropertyTitleState>(getProperty("moonsprite.layer-property-title"));
  if(!state || state->identity!=currentDocument().identity())return;
  auto selected=selectedPropertyTargets(currentDocument());
  if(selected==state->selection)return;
  state->selection=selected;
  // Empty selection leaves the current form open, as in LayerPropertyEditor.
  if(!selected.empty())showLayerOpacity(selected);
}

void Editor::showLayerOpacity(const std::vector<std::string>& targets) {
    // Reopening must finish the old transaction before beginLayerProperties,
    // whose cancellation path would otherwise discard its live preview.
    if(pending_==Pending::LayerOpacity){
      if(colorEditorPopup_&&colorEditorPopup_->isVisible())colorEditorPopup_->closeWindow(nullptr);
      flushLayerPropertyPreview(*this);currentDocument().commitLayerOpacity();
    }


    configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));
    static const char* blendKeys[]={"normal","darken","multiply","colorBurn","linearBurn","lighten","screen","colorDodge","linearDodge","overlay","softLight","hardLight","vividLight","linearLight","pinLight","hardMix","difference","exclusion","subtract","divide","hue","saturation","color","luminosity"};std::vector<std::u32string> blendNames;for(auto key:blendKeys)blendNames.push_back(preferenceMessage(*this,unicodeText(std::string("blend.")+key)));layerBlendMode_->setOptions(blendNames);layerNoColor_->caption=preferenceMessage(*this,U"layers.noDisplayColor");
    auto preview=std::make_shared<LayerPropertyPreview>(this,[this,lastContent=currentDocument().contentRevision()]() mutable {
      const bool contentChanged=lastContent!=currentDocument().contentRevision();lastContent=currentDocument().contentRevision();
      // Live properties change pixels or row metadata, never panel structure.
      // A general refresh also rebuilds unrelated inspectors and extension state.
      if(contentChanged){
        gfx::Region damage(canvasViewport());
        // The settled opaque form does not change when its artwork preview
        // changes. Keep that damage out of its controls and background.
        if(modalSurface_&&modalSurface_->isVisible()&&!ui_motion::EmbeddedEntranceLayer::active(*this))damage-=gfx::Region(modalSurface_->bounds());
        invalidateRegion(damage);if(previewPanel_&&previewPanel_->isVisible())previewPanel_->invalidate();
      }
      bool metadataChanged=false,gridChanged=false;
      const TimelineRows rows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_);
      for(std::size_t i=0;i<layerRows_.size();++i)if(auto row=layerRows_[i];row->isVisible()){
        const int index=currentView().layers+int(i);if(!rows.at(index))continue;
        const auto* group=rows.group(index);const auto* layer=rows.layer(index);
        const auto caption=rows.mask(index)?(group?U"图层组蒙版":U"图层蒙版"):(group?group->name:layer->name);
        const auto color=group?group->displayColor:layer->displayColor;const auto ancestors=rows.ancestorColors(index);
        if(row->caption!=caption||row->timelineDisplayColor!=color||row->timelineAncestorColors!=ancestors){gridChanged|=row->timelineDisplayColor!=color||row->timelineAncestorColors!=ancestors;row->caption=caption;row->timelineDisplayColor=color;row->timelineAncestorColors=ancestors;row->invalidate();metadataChanged=true;}
      }
      if(metadataChanged){timelinePaintCacheValid_=false;if(gridChanged)invalidateTimelineGrid();const auto dialog=dialogDisplayBounds();invalidateRect({dialog.x,dialog.y,dialog.w,FloatingColumnChrome::headerHeight*uiScale});}
    });preview->valid=[this,identity=currentDocument().identity()]{return currentDocument().identity()==identity;};preview->targets=targets.empty()?std::max(std::size_t(1),currentDocument().timelineSelection().layers.size()):targets.size();setProperty(preview);
    cancelStroke();currentDocument().beginLayerProperties(targets);DocumentLayer source=currentDocument().layer();if(!targets.empty()){if(const auto* g=currentDocument().findGroup(targets.front())){source.name=g->name;source.opacity=g->opacity;source.blendMode=g->blendMode;source.description=g->description;source.displayColor=g->displayColor;}else{auto at=std::find_if(currentDocument().timeline().state().layers.begin(),currentDocument().timeline().state().layers.end(),[&](const auto& l){return l.id==targets.front();});if(at==currentDocument().timeline().state().layers.end())return;source=*at;}}auto titleState=std::dynamic_pointer_cast<LayerPropertyTitleState>(getProperty("moonsprite.layer-property-title"));if(!titleState){titleState=std::make_shared<LayerPropertyTitleState>();setProperty(titleState);}titleState->identity=currentDocument().identity();titleState->selection=selectedPropertyTargets(currentDocument());titleState->group=!targets.empty()&&currentDocument().findGroup(targets.front());titleState->count=targets.empty()?std::max(std::size_t(1),currentDocument().timelineSelection().layers.size()):targets.size();setProperty(titleState);titleState->allGroups=!targets.empty()&&std::all_of(targets.begin(),targets.end(),[this](const auto& id){return currentDocument().findGroup(id)!=nullptr;});if(!titleState->cumulative){titleState->cumulative=new PixelCheckbox(font_,skin_,U"",false,[this](bool enabled){previewLayerProperty(*this,LayerPropertyField::Cumulative,[this,enabled]{currentDocument().previewGroupCumulativeBlend(enabled);});invalidateRect(dialogDisplayBounds());});addChild(titleState->cumulative);}titleState->cumulative->caption=preferenceMessage(*this,U"layers.cumulativeBlend");titleState->cumulative->setVisible(titleState->allGroups);if(titleState->allGroups)titleState->cumulative->setChecked(currentDocument().findGroup(targets.front())->cumulativeBlend);bool locked=false;if(titleState->count==1){if(titleState->group)locked=timeline::isGroupEffectivelyLocked(currentDocument().timeline().state(),*currentDocument().findGroup(targets.front()));else locked=timeline::isLayerEffectivelyLocked(currentDocument().timeline().state(),source);}layerOpacityRange_->setEnabled(!locked);layerBlendMode_->setEnabled(!locked);titleState->cumulative->setEnabled(!locked);pending_=Pending::LayerOpacity;paletteInput_->numeric=false;paletteInput_->suffix.clear();paletteInput_->setText(utf8Text(source.name));paletteInput_->setVisible(true);

    layerOpacityRange_->value=int(std::lround(source.opacity*100));layerOpacityRange_->setVisible(true);layerBlendMode_->setSelectedIndex(int(*parseLayerBlendMode(source.blendMode)));layerBlendMode_->setVisible(true);layerDescription_->setValue(source.description);layerDisplayColor_->swatch=source.displayColor.value_or(0u);layerNoColor_->active=!source.displayColor.has_value();

    keep_->caption=preferenceMessage(*this,U"common.close");keep_->setVisible(true);dialogClose_->setVisible(true);menuBar_->setEnabled(false);

    for(auto b:commands_)b->setEnabled(false);for(auto b:swatches_)b->setEnabled(false);for(auto b:panelTabs_)b->setEnabled(false);

    paletteActions_->setEnabled(false);refresh();paletteInput_->requestFocus();paletteInput_->selectAllText();

  }

void Editor::showRecoveryPreferences() {

    PixelMenu popup(skin_);

    auto toggle=new PixelMenuItem(font_,skin_,U"自动恢复保存");toggle->checked=[this]{return recoveryPreferences_.enabled;};toggle->Click.connect([this]{auto p=recoveryPreferences_;p.enabled=!p.enabled;setRecoveryPreferences(p);});popup.addChild(toggle);

    const double values[]{0.5,1,2,5,10};const char32_t* names[]{U"30 秒",U"1 分钟",U"2 分钟",U"5 分钟",U"10 分钟"};

    for(int i=0;i<5;++i){auto entry=new PixelMenuItem(font_,skin_,names[i]);const double value=values[i];entry->checked=[this,value]{return recoveryPreferences_.minutes==value;};entry->Click.connect([this,value]{auto p=recoveryPreferences_;p.minutes=value;setRecoveryPreferences(p);});popup.addChild(entry);}

    for(int days:{1,7,30,365}){const auto n=std::to_string(days);auto entry=new PixelMenuItem(font_,skin_,U"保留期预览："+std::u32string(n.begin(),n.end())+U" 天");entry->checked=[this,days]{return recoveryPreferences_.retentionDays==days;};entry->Click.connect([this,days]{auto p=recoveryPreferences_;p.retentionDays=days;setRecoveryPreferences(p);});popup.addChild(entry);}

    popup.showPopup(gfx::Point(bounds().x+8,bounds().y+36),display());

  }

const char32_t* Editor::preferenceSectionTitle(int i){static const char32_t* names[]{U"常规",U"快捷命令",U"外观",U"主题",U"指针",U"编辑",U"工具",U"撤销",U"文件",U"颜色与图层",U"预设",U"扩展",U"数位板",U"重置"};return names[i];}

std::vector<int> Editor::preferencePageFields()const{

    if(preferenceSection_==6)return {1,2,3};

    if(preferenceSection_==5)return {0,4,5};

    if(preferenceSection_==8)return {6,7,8};

    return {};

  }

void Editor::createPreferencesControls(){
    auto search=std::make_shared<PreferenceSearchState>();search->normalize=nativeUnicodeLower;
    auto searchEntry=new DialogBackground<PixelEntry>(font_,skin_);configureDialogBackground(searchEntry);searchEntry->setPlaceholder("搜索设置");searchEntry->setId("preference-search");searchEntry->setVisible(false);addChild(searchEntry);search->field=searchEntry;setProperty(search);
    searchEntry->Change.connect([this,search]{search->query=nativeUnicodeLower(std::u32string(javascriptTrim(unicodeText(search->field->text()))));if(pending_==Pending::Preferences){layoutModal();invalidateRect(dialogDisplayBounds());}});


    for(int i=0;i<14;++i){preferenceTabs_[i]=button(preferenceSectionTitle(i),[this,i]{
      // Commit while the departing page is still enabled: focus-leave messages
      // can arrive after layout has disabled its dynamic preset entries.
      if(pending_==Pending::Preferences&&preferenceSection_!=i){
        for(auto field:children())if(auto entry=dynamic_cast<PixelEntry*>(field);entry&&entry->deferredNumeric&&entry->hasFocus())entry->commitExpression();
      }
      preferenceSection_=i;preferenceContentPixels_=0;preferenceFeedback_.clear();layoutModal();invalidate();});preferenceTabs_[i]->skinStyle="menu-row";preferenceTabs_[i]->setVisible(false);}

    const std::vector<std::u32string> choices[]{ {U"阶梯",U"平滑"},{U"合成图像",U"当前图层"},{U"关闭",U"开启"},{U"最小 · 50%",U"较小 · 75%",U"中等 · 100%",U"较大 · 125%"},{U"0.25×",U"0.5×",U"1×",U"1.5×",U"2×",U"3×"},{U"关闭",U"开启"},{U"关闭",U"开启"},{U"30 秒",U"1 分钟",U"2 分钟",U"5 分钟",U"10 分钟",U"30 分钟",U"60 分钟"},{U"1 天",U"7 天",U"30 天",U"365 天"} };

    for(int i=0;i<9;++i){auto field=new DialogBackground<PixelDropdown>(font_,skin_);configureDialogBackground(field);addChild(field);preferenceFields_[i]=field;field->setOptions(choices[i]);field->setVisible(false);field->changed=[this,i](int value){auto& d=preferenceDraft_;const double rates[]{.25,.5,1,1.5,2,3},minutes[]{.5,1,2,5,10,30,60};const int days[]{1,7,30,365};if(i==0)d.smooth=value==1;if(i==1)d.source=value;if(i==2)d.lens=value==1;if(i==3)d.lensSize=value;if(i==4)d.rate=rates[value];if(i==5)d.returnStart=value==1;if(i==6)d.recovery.enabled=value==1;if(i==7)d.recovery.minutes=minutes[value];if(i==8)d.recovery.retentionDays=days[value];preferenceFeedback_.clear();layoutModal();invalidate();};}

    for(int i=0;i<3;++i){

      auto field=new DialogBackground<PixelEntry>(font_,skin_);configureDialogBackground(field);addChild(field);checkerboardFields_[i]=field;field->setVisible(false);field->numeric=i==0;field->suffix=i==0?U"px":U"";

      auto changed=[this,i,field]{
        if(pending_!=Pending::Preferences)return;

        if(i==0){try{const double value=std::stod(field->text());if(std::isfinite(value))checkerboardDraft_.size=int(std::floor(std::clamp(value,1.,256.)+.5));}catch(...){} }

        else {
          auto& accepted=i==1?checkerboardDraft_.light:checkerboardDraft_.dark;
          if(pending_==Pending::Preferences){Pixel value;if(pickerParseRgbaHex(unicodeText(field->text()),value)){
            const auto next=gfx::rgba(value&255,(value>>8)&255,(value>>16)&255,255);
            if(next!=accepted)overrideRuntimeThemeColor(*this,i==1?"checkerLight":"checkerDark",value|0xff000000u);
            accepted=next;
          }}
          field->setText(colorValueHex(Pixel(gfx::getr(accepted))|(Pixel(gfx::getg(accepted))<<8)|(Pixel(gfx::getb(accepted))<<16)|0xff000000u));
          syncPreferenceColorEntry(*field);
        }

        if(pending_==Pending::Preferences){
          checkerboard_=checkerboardDraft_;
          if(previewPanel_){previewPanel_->checkerboard=checkerboard_;previewPanel_->invalidate();}
          invalidate();
        }
        preferenceFeedback_.clear();

      };

      if(i==0){
        field->Change.connect(changed);
        field->deferredNumeric=true;field->numericExpressionFilter=true;field->numericSteppers=true;field->numericMinimum=1;field->numericMaximum=256;
        field->numericValue=[this]{return double(checkerboardDraft_.size);};field->numericMounted=[this]{return pending_==Pending::Preferences;};field->deferredCommit=changed;field->blur=[]{};
        field->accept=[this]{resolve(true);};
      }else{field->blur=changed;field->accept=[field]{if(field->blur)field->blur();field->releaseFocus();};}
      field->cancel=[this]{resolve(false);};

    }

    try{std::ifstream in(palettePreferencePath().parent_path()/"canvas-checkerboard.txt");if(in){const auto v=preferences::decodeCheckerboard(in);checkerboard_.size=v.size;checkerboard_.light=gfx::rgba(v.light&255,(v.light>>8)&255,(v.light>>16)&255,v.light>>24);checkerboard_.dark=gfx::rgba(v.dark&255,(v.dark>>8)&255,(v.dark>>16)&255,v.dark>>24);}}catch(const std::exception& e){status_=U"棋盘格偏好读取失败："+unicodeText(e.what());}

    if(previewPanel_)previewPanel_->checkerboard=checkerboard_;

    try{const auto path=palettePreferencePath().parent_path()/"editor-preferences.txt";if(std::filesystem::exists(path)){std::ifstream input(path,std::ios::binary);if(!input)throw std::runtime_error("Cannot open editor preferences");runtimePreferences_=preferences::RuntimeSettings::decode(input);}else{
      // Companion files can predate the combined preference record. Preserve
      // their unknown override identity; only a genuinely fresh profile is empty.
      for(const auto name:{"canvas-checkerboard.txt","animation-settings.json","onion-skin.txt","symmetry.txt"})
        if(std::filesystem::exists(path.parent_path()/name)){runtimePreferences_.themeVisualOverrides.reset();break;}
    }}

    catch(const std::exception& e){runtimePreferencesReadable_=false;status_=U"首选项读取失败，保留原文件："+unicodeText(e.what());}

    tooltips::setEnabled(runtimePreferences_.flag("general.tooltipsEnabled"));
    ColorEditorPopup::setModePreferences(runtimePreferences_.colorEditorModes);
    runtimePreferenceDraft_=runtimePreferences_;resetPreferencePresetDrafts();quickBarsDraft_=quickBarsConfig_;syncQuickPreferenceValues();syncPreferenceScales();syncPreferenceSizes();syncPreferenceColors();currentTools().gradientConfirm=runtimePreferences_.index("tools.gradientApplicationMode.Select")==1;

    createPreferenceCatalogControls();

    preferenceApply_=button(U"应用",[this]{applyPreferences();});ui_motion::markActionContent(*preferenceApply_);preferenceApply_->setVisible(false);

    std::ifstream lens(palettePreferencePath().parent_path()/"eyedropper-lens.txt");int enabled,size;if(lens>>enabled>>size){eyedropperLensEnabled_=enabled!=0;eyedropperLensSize_=std::clamp(size,0,3);}

  }

bool Editor::preferenceDirectoryAction(const std::string& key){return key=="extensions.app.menu.file.openScriptFolder"||key=="extensions.common.refresh"||key=="extensions.preferences.extensions.add"||key=="extensions.preferences.extensions.openFolder"||key=="files.projectBackupDirectory.choose" || key=="files.projectBackupDirectory.restore" || key=="files.saveDirectory.choose" || key=="files.saveDirectory.restore" || key=="files.exportDirectory.choose" || key=="files.exportDirectory.restore";}

void Editor::preferenceDirectoryActionRun(const std::string& action){
    if(action=="extensions.common.refresh"){if(auto p=extensionPanel(this);p&&p->scripts)p->scripts->refresh();return;}
    if(action=="extensions.app.menu.file.openScriptFolder"){try{script::Service(script::executableDirectory(),projectFolderLauncher_).openFolder();}catch(const std::exception& e){preferenceFeedback_=unicodeText(e.what());invalidate();}return;}
    if(action=="extensions.preferences.extensions.add"){if(auto p=extensionPanel(this);p&&p->panel->busy())return;wchar_t filename[32768]{};OPENFILENAMEW dialog{};dialog.lStructSize=sizeof(dialog);dialog.hwndOwner=GetActiveWindow();dialog.lpstrFile=filename;dialog.nMaxFile=32768;dialog.lpstrFilter=L"MoonSprite 扩展包\0*.msext\0\0";dialog.Flags=OFN_EXPLORER|OFN_NOCHANGEDIR|OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST;if(GetOpenFileNameW(&dialog)){openPath(filename);if(auto p=extensionPanel(this)){p->panel->refresh();if(p->scripts)p->scripts->refresh();}}else if(CommDlgExtendedError()){preferenceFeedback_=U"无法打开扩展包选择对话框";invalidate();}return;}
    if(action=="extensions.preferences.extensions.openFolder"){try{auto directory=script::executableDirectory()/"extensions";std::filesystem::create_directories(directory);projectFolderLauncher_(directory);}catch(const std::exception& e){preferenceFeedback_=unicodeText(e.what());invalidate();}return;}

    const std::string key=action.find("projectBackupDirectory")!=std::string::npos?"files.projectBackupDirectory.Text":action.find("saveDirectory")!=std::string::npos?"files.saveDirectory.Text":"files.exportDirectory.Text";

    if(action.find(".restore")!=std::string::npos)runtimePreferenceDraft_.set(key,"");

    else {

      auto initial=std::filesystem::u8path(runtimePreferenceDraft_.get(key));
      if(initial.empty()&&key=="files.saveDirectory.Text")initial=galleryDirectory();
      if(initial.empty()&&key=="files.exportDirectory.Text")initial=fillBrushLibraryDirectory().parent_path()/"exports";
      std::error_code initialError;if(!initial.empty()&&!std::filesystem::is_directory(initial,initialError)){
        auto parent=initial.parent_path();initialError.clear();if(std::filesystem::is_directory(parent,initialError))initial=std::move(parent);else initial.clear();
      }
      auto selected=chooseNativeFolder(GetActiveWindow(),L"选择文件夹",initial);if(!selected)return;
      runtimePreferenceDraft_.set(key,selected->u8string());

    }

    syncPreferenceCatalog();layoutModal();invalidateRect(dialogDisplayBounds());

  }

bool Editor::fixedExportScaleRow(const preferences::Item& item){const std::string key=item.id;return key.find("presets.size")==0||key.find("presets.exportScale")==0||key.find("presets.deleteScale")==0||key.find("presets.layerColor")==0||key.find("presets.deleteLayerColor")==0;}

void Editor::changePreferenceColor(std::size_t index,Pixel color){if(index>=runtimePreferenceDraft_.layerDisplayColors.size())return;runtimePreferenceDraft_.layerDisplayColors[index]=color|0xff000000u;syncPreferenceColors();layoutModal();invalidateRect(dialogDisplayBounds());}
void Editor::preferenceColorAction(const std::string& key){if(key=="presets.restoreColors")runtimePreferenceDraft_.layerDisplayColors=defaultLayerDisplayColors();else if(key=="presets.addColor"&&runtimePreferenceDraft_.layerDisplayColors.size()<12)runtimePreferenceDraft_.layerDisplayColors.push_back(0xff757575u);syncPreferenceColors();layoutModal();invalidateRect(dialogDisplayBounds());}
void Editor::syncPreferenceColors(){
 while(preferenceColorRows_.size()<runtimePreferenceDraft_.layerDisplayColors.size()){
  const auto index=preferenceColorRows_.size();
  auto color=new DialogBackground<PixelButton>(font_,skin_,U"",[this,index]{
   if(pending_!=Pending::Preferences||preferenceSection_!=10||index>=runtimePreferenceDraft_.layerDisplayColors.size())return;
   auto state=preferencePresetEditor(*this);const bool toggle=state->index==int(index)&&colorEditorPopup_&&colorEditorPopup_->isVisible();
   closePreferencePresetEditor(*this,colorEditorPopup_.get(),true);if(toggle)return;
   if(!colorEditorPopup_)colorEditorPopup_=std::make_unique<ColorEditorPopup>(font_,skin_,toolIcons_,smoke_?assets_.parent_path()/"color-editor-smoke-size.txt":palettePreferencePath().parent_path()/"color-editor-layer-preset-size.txt");
   if(state->observedPopup!=colorEditorPopup_.get()){
    state->observedPopup=colorEditorPopup_.get();
    colorEditorPopup_->Close.connect([weak=std::weak_ptr<PreferencePresetEditor>(state)](ui::CloseEvent&){
     if(auto state=weak.lock())state->index=-1;
    });
   }
   state->index=int(index);
   colorEditorPopup_->open(preferenceColorRows_[index].first->bounds(),bounds(),runtimePreferenceDraft_.layerDisplayColors[index],U"图层预设颜色",runtimePreferenceDraft_.layerDisplayColors,[this,index](Pixel value){
    if(preferencePresetEditor(*this)->index==int(index)&&pending_==Pending::Preferences&&preferenceSection_==10)changePreferenceColor(index,value);
   },[this](bool active){
    if(active&&(!documentOpen_||homeOpen_||pending_!=Pending::Preferences||preferenceSection_!=10)){colorEditorPopup_->finishSampling();return;}
    setColorEditorSampling(active,colorEditorPopup_.get());
   });
   colorEditorPopup_->canvasSamplingInput=[this](ui::Message* message){
    if(auto mouse=dynamic_cast<ui::MouseMessage*>(message);mouse&&!eyedropperGesture_.active()&&dialogDisplayBounds().contains(mouse->positionForDisplay(display())))return false;
    return processColorEditorCanvasSampling(message);
   };
  });
  configureDialogBackground(color);addChild(color);
  bindGlobalColorDrag(*color,[this,index](Pixel c){if(pending_==Pending::Preferences&&preferenceSection_==10)changePreferenceColor(index,c);});color->colorRole=true;color->setVisible(false);
  auto remove=button(U"",[this,index]{
   if(runtimePreferenceDraft_.layerDisplayColors.size()<=1||index>=runtimePreferenceDraft_.layerDisplayColors.size())return;
   closePreferencePresetEditor(*this,colorEditorPopup_.get());
   runtimePreferenceDraft_.layerDisplayColors.erase(runtimePreferenceDraft_.layerDisplayColors.begin()+index);syncPreferenceColors();layoutModal();invalidateRect(dialogDisplayBounds());
  });
  remove->icon="delete";remove->iconSkin=&toolIcons_;remove->skinStyle="icon_button";remove->setVisible(false);preferenceColorRows_.push_back({color,remove});
 }
 for(std::size_t index=0;index<runtimePreferenceDraft_.layerDisplayColors.size();++index)preferenceColorRows_[index].first->swatch=runtimePreferenceDraft_.layerDisplayColors[index];
 auto state=preferencePresetEditor(*this);
 if(!state->closing&&state->index>=0&&colorEditorPopup_&&colorEditorPopup_->isVisible()){
  if(std::size_t(state->index)>=runtimePreferenceDraft_.layerDisplayColors.size())closePreferencePresetEditor(*this,colorEditorPopup_.get());
  else colorEditorPopup_->receiveColor(runtimePreferenceDraft_.layerDisplayColors[state->index]);
 }
}
void Editor::layoutLayerPresetColors(const gfx::Rect& modal){
 while(layerPresetColors_.size()<runtimePreferences_.layerDisplayColors.size()){const auto index=layerPresetColors_.size();auto field=button(U"",[this,index]{if(pending_!=Pending::LayerOpacity||index>=runtimePreferences_.layerDisplayColors.size())return;const auto color=runtimePreferences_.layerDisplayColors[index];previewLayerProperty(*this,LayerPropertyField::Color,[this,color]{currentDocument().previewLayerDisplayColor(color);});layerDisplayColor_->swatch=color;layerNoColor_->active=false;invalidateRect(dialogDisplayBounds());});field->colorRole=true;field->setProperty(std::make_shared<ui::Property>("moonsprite.color-swatch-only"));field->paletteDisplayName.clear();field->setVisible(false);layerPresetColors_.push_back(field);}
 for(std::size_t index=0;index<layerPresetColors_.size();++index){auto field=layerPresetColors_[index];const bool visible=false;field->setVisible(visible);field->setEnabled(visible);if(visible){field->swatch=runtimePreferences_.layerDisplayColors[index];field->active=!layerNoColor_->active&&layerDisplayColor_->swatch==field->swatch;field->setBounds(toDisplay({modal.x+6+(int(index)+1)*(textControlHeight+2),modal.y+153+groupPropertyExtra(*this,font_,modal.w),textControlHeight,textControlHeight}));}}
}

void Editor::resetPreferencePresetDrafts(){
 preferenceSizeDraft_.clear();for(const auto& size:runtimePreferenceDraft_.documentSizes)preferenceSizeDraft_.push_back({double(size[0]),double(size[1])});
 preferenceScaleDraft_.assign(runtimePreferenceDraft_.exportScales.begin(),runtimePreferenceDraft_.exportScales.end());
}
void Editor::readPreferenceScales(bool normalize){
 for(std::size_t i=0;i<preferenceScaleDraft_.size();++i)preferenceScaleRows_[i].first->commitExpression();
 if(normalize){runtimePreferenceDraft_.exportScales=preferences::RuntimeSettings::normalizeExportScales(preferenceScaleDraft_);preferenceScaleDraft_.assign(runtimePreferenceDraft_.exportScales.begin(),runtimePreferenceDraft_.exportScales.end());}
}
void Editor::syncPreferenceScales(){
 while(preferenceScaleRows_.size()<preferenceScaleDraft_.size()){
  const auto i=preferenceScaleRows_.size();auto field=new DialogBackground<PixelEntry>(font_,skin_);configureDialogBackground(field);field->suffix=U"%";
  field->numeric=true;field->deferredNumeric=true;field->numericExpressionFilter=true;field->numericSteppers=true;field->numericMinimum=1;field->numericMaximum=6400;
  field->numericValue=[this,i]{return i<preferenceScaleDraft_.size()?preferenceScaleDraft_[i]:100.;};
  field->numericMounted=[this,i]{return pending_==Pending::Preferences&&i<preferenceScaleDraft_.size();};
  auto commit=[this,i,field]{if(i<preferenceScaleDraft_.size())preferenceScaleDraft_[i]=std::clamp(std::stod(field->text()),1.,6400.);};
  field->Change.connect(commit);field->deferredCommit=commit;field->blur=[]{};field->accept=[this]{resolve(true);};field->cancel=[this]{resolve(false);};
  addChild(field);field->setVisible(false);
  auto remove=button(U"",[this,i]{readPreferenceScales();if(preferenceScaleDraft_.size()>1&&i<preferenceScaleDraft_.size())preferenceScaleDraft_.erase(preferenceScaleDraft_.begin()+i);syncPreferenceScales();layoutModal();invalidateRect(dialogDisplayBounds());});
  remove->icon="delete";remove->iconSkin=&toolIcons_;remove->skinStyle="icon_button";remove->setVisible(false);preferenceScaleRows_.push_back({field,remove});
 }
 for(std::size_t i=0;i<preferenceScaleDraft_.size();++i)preferenceScaleRows_[i].first->restoreNumericDraft();
}
void Editor::readPreferenceSizes(bool normalize){
 for(std::size_t i=0;i<preferenceSizeDraft_.size();++i){preferenceSizeRows_[i].width->commitExpression();preferenceSizeRows_[i].height->commitExpression();}
 if(normalize){runtimePreferenceDraft_.documentSizes=preferences::RuntimeSettings::normalizeDocumentSizes(preferenceSizeDraft_);preferenceSizeDraft_.clear();for(const auto& size:runtimePreferenceDraft_.documentSizes)preferenceSizeDraft_.push_back({double(size[0]),double(size[1])});}
}
void Editor::syncPreferenceSizes(){
 while(preferenceSizeRows_.size()<preferenceSizeDraft_.size()){
  const auto i=preferenceSizeRows_.size();auto make=[this,i](int axis){
   auto field=new DialogBackground<PixelEntry>(font_,skin_);configureDialogBackground(field);field->suffix=U"px";
   field->numeric=true;field->deferredNumeric=true;field->numericExpressionFilter=true;field->numericSteppers=true;field->numericMinimum=1;field->numericMaximum=16384;
   field->numericValue=[this,i,axis]{return i<preferenceSizeDraft_.size()?preferenceSizeDraft_[i][axis]:64.;};
   field->numericMounted=[this,i]{return pending_==Pending::Preferences&&i<preferenceSizeDraft_.size();};
   auto commit=[this,i,axis,field]{if(i<preferenceSizeDraft_.size())preferenceSizeDraft_[i][axis]=std::clamp(std::stod(field->text()),1.,16384.);};
   field->Change.connect(commit);field->deferredCommit=commit;field->blur=[]{};field->accept=[this]{resolve(true);};field->cancel=[this]{resolve(false);};
   addChild(field);field->setVisible(false);return field;
  };
  auto width=make(0),height=make(1);auto remove=button(U"",[this,i]{readPreferenceSizes(false);if(preferenceSizeDraft_.size()>1&&i<preferenceSizeDraft_.size())preferenceSizeDraft_.erase(preferenceSizeDraft_.begin()+i);syncPreferenceSizes();layoutModal();invalidateRect(dialogDisplayBounds());});
  remove->icon="delete";remove->iconSkin=&toolIcons_;remove->skinStyle="icon_button";remove->setVisible(false);preferenceSizeRows_.push_back({width,height,remove});
 }
 for(std::size_t i=0;i<preferenceSizeDraft_.size();++i){preferenceSizeRows_[i].width->restoreNumericDraft();preferenceSizeRows_[i].height->restoreNumericDraft();}
}
void Editor::addPreferenceSize(){readPreferenceSizes(false);preferenceSizeDraft_.push_back({64,64});syncPreferenceSizes();layoutModal();invalidateRect(dialogDisplayBounds());}
void Editor::addPreferenceScale(){readPreferenceScales();preferenceScaleDraft_.push_back(100);syncPreferenceScales();layoutModal();invalidateRect(dialogDisplayBounds());}

bool Editor::preferenceRowEnabled(const preferences::Item& item) const {
    if(std::string(item.id).rfind("theme.",0)==0)return runtimeThemeSelectionAvailable(*const_cast<Editor*>(this));
    if(std::string(item.id)=="appearance.restoreChecker"||std::string(item.id)=="appearance.restorePixelGrid"||std::string(item.id)=="appearance.restoreGrid")return true;
    if(std::string(item.id)=="tablet.inputTest")return true;
    if(std::string(item.id)=="tablet.clearTest"){for(auto field:preferenceRows_)if(auto pad=dynamic_cast<TabletInputPad*>(field))return pad->tested();return false;}

    if(std::string(item.id)=="extensions.common.refresh")if(auto p=extensionPanel(const_cast<Editor*>(this));p&&p->scripts)return !p->scripts->busy();
    if(std::string(item.id)=="extensions.preferences.extensions.add")if(auto p=extensionPanel(const_cast<Editor*>(this)))return !p->panel->busy();

    if(std::string(item.id)=="colorLayers.mode.restore")return true;
    if(std::string(item.id)=="reset.resetAll")return true;
    if(std::string(item.id)=="files.recoveryRetentionDays.Number")return true;
    if(std::string(item.id)=="quickCommands.restore"||(std::string(item.id).rfind("quickCommands.bar",0)==0&&std::string(item.id).find(".collapse")!=std::string::npos))return true;if(std::string(item.id)=="presets.addColor")return runtimePreferenceDraft_.layerDisplayColors.size()<12;if(std::string(item.id)=="presets.restoreColors")return true;if(std::string(item.id)=="presets.addScale"||std::string(item.id)=="presets.addSize")return true;if(item.binding<0 && !preferences::runtimeSetting(item.id) && !preferenceDirectoryAction(item.id))return false;

    const std::string key=item.id;
    if(key=="files.saveDirectory.restore"||key=="files.exportDirectory.restore"||key=="files.projectBackupDirectory.restore")
      if(runtimePreferenceDraft_.get(key.substr(0,key.size()-7)+"Text").empty())return false;
    if(const int i=color_editor::preferenceIndex(key);i>=0&&color_editor::enabled(runtimePreferenceDraft_.colorEditorModes,i)&&std::count_if(runtimePreferenceDraft_.colorEditorModes.begin(),runtimePreferenceDraft_.colorEditorModes.end(),[](const auto& v){return v.enabled;})==1)return false;

    if(key.rfind("quickCommands.bar",0)==0&&key.find(".command.")!=std::string::npos){const auto& commands=quickBarsDraft_[key[17]-'0'].commands;for(auto& c:commands)if(c.id==key.substr(27)&&c.enabled&&std::count_if(commands.begin(),commands.end(),[](auto& c){return c.enabled;})==1)return false;}
    if(key.find("files.saveDirectory")==0 && runtimePreferenceDraft_.index("files.saveLocationMode.Select")!=1)return false;

    if(key.find("files.exportDirectory")==0 && runtimePreferenceDraft_.index("files.exportLocationMode.Select")!=1)return false;

    if(key=="undo.historyLimit.Number" && !runtimePreferenceDraft_.flag("undo.historyLimitEnabled"))return false;

    if(key=="cursor.selectionPreviewColor.Color" && runtimePreferenceDraft_.index("cursor.selectionPreviewColorMode.Select")!=1)return false;
    if(key=="cursor.cursorColor.Color" && runtimePreferenceDraft_.index("cursor.cursorColorMode.Select")!=1)return false;
    if((key=="general.keyDisplayFunction"||key=="general.keyDisplaySize.Select"||key=="general.keyDisplayDuration.Select")&&!runtimePreferenceDraft_.flag("general.keyDisplayEnabled"))return false;
    if(key=="tools.gradientLineColor.Color" && !runtimePreferenceDraft_.flag("tools.gradientLineVisible"))return false;

    if(key=="editing.wheelZoomMode.Select" && !runtimePreferenceDraft_.flag("editing.wheelZoomEnabled"))return false;

    if(item.binding==3 && !preferenceDraft_.lens)return false;

    return true;

  }

namespace { std::string preferenceInlineTarget(const std::string& key); struct PreferenceActionTips final:ui::Property {ui::TooltipManager tips;PreferenceActionTips():ui::Property("moonsprite.preference-action-tips"){} }; }
void Editor::createPreferenceCatalogControls(){
    auto actionTips=std::make_shared<PreferenceActionTips>();setProperty(actionTips);

    for(const auto& item:preferences::catalog()){

      ui::Widget* widget=nullptr;

      if(std::string(item.id)=="tablet.inputTest"){auto field=new DialogBackground<TabletInputPad>(font_,skin_);configureDialogBackground(field);field->changed=[this]{layoutModal();invalidateRect(dialogDisplayBounds());};addChild(field);widget=field;}
      else if(item.binding>=0 && item.binding<9 && item.kind==preferences::Kind::Select)widget=preferenceFields_[item.binding];

      else if(item.binding>=9 && item.binding<=11)widget=checkerboardFields_[item.binding-9];

      else if(item.kind==preferences::Kind::Toggle){

        const int binding=item.binding;

        auto field=new DialogBackground<PreferenceTextControl<PixelSwitch>>(font_,skin_,item.label,std::string(item.value)=="true",[this,binding](bool value){

          if(binding==2)preferenceFields_[2]->setSelectedIndex(value,true);

          if(binding==5)preferenceFields_[5]->setSelectedIndex(value,true);

          layoutModal();invalidateRect(dialogDisplayBounds());

        });configureDialogBackground(field);addChild(field);widget=field;

      }else if(item.kind==preferences::Kind::Select){

        auto field=new DialogBackground<PixelDropdown>(font_,skin_);configureDialogBackground(field);addChild(field);widget=field;field->setOptions(item.options);field->setSelectedIndex(item.selected);if(std::string(item.id)=="general.uiScale.Select")field->optionEnabled=[](int i){return i==1||i==4;};if(std::string(item.id)=="files.exportFormat.Select"){auto labels=item.options;for(int i=0;i<int(labels.size());++i)if(!supportedExportPreference(i))labels[i]+=U" · 未接入";field->setOptions(std::move(labels));field->optionEnabled=[this](int i){return supportedExportPreference(i);};}

        if(item.binding==12){field->changed=[this](int value){const double minutes[]{.5,1,2,5,10};preferenceDraft_.recovery.enabled=value!=0;if(value>0)preferenceDraft_.recovery.minutes=minutes[std::clamp(value-1,0,4)];layoutModal();invalidate();};}

      }else if(item.kind==preferences::Kind::Action){const std::string key=item.id;auto field=new DialogBackground<PreferenceTextControl<PixelButton>>(font_,skin_,item.label,[this,key]{if(key=="reset.resetAll"){showResetPreferences();return;}if(key.rfind("theme.theme.",0)==0){chooseRuntimeTheme(*this,key.substr(12));return;}if(key=="appearance.restoreChecker"||key=="appearance.restorePixelGrid"||key=="appearance.restoreGrid"){restoreRuntimeThemeColors(*this,key);return;}if(key=="tablet.clearTest"){for(auto field:preferenceRows_)if(auto pad=dynamic_cast<TabletInputPad*>(field))pad->clear();return;}if(key=="colorLayers.mode.restore"){runtimePreferenceDraft_.colorEditorModes=color_editor::defaults();syncPreferenceCatalog();layoutModal();invalidate();return;}if(key.rfind("quickCommands.bar",0)==0&&key.find(".collapse")!=std::string::npos){quickPreferenceAction(key);return;}if(key=="quickCommands.restore"){quickBarsDraft_=quick::defaultBars();syncQuickPreferenceValues();syncPreferenceCatalog();layoutModal();invalidate();return;}if(key=="presets.addColor"||key=="presets.restoreColors"){preferenceColorAction(key);return;}if(key=="presets.addSize"){addPreferenceSize();return;}if(key=="presets.addScale"){addPreferenceScale();return;}if(preferenceDirectoryAction(key))preferenceDirectoryActionRun(key);});configureDialogBackground(field);addChild(field);if(key=="tablet.clearTest")field->caption=U"清空测试笔迹";if(key=="presets.addSize"||key=="presets.addScale"||key=="presets.addColor"||key=="presets.restoreColors"||key=="colorLayers.mode.restore"){field->iconSkin=&toolIcons_;field->icon=(key=="presets.addSize"||key=="presets.addScale"||key=="presets.addColor")?"plus":"restore";}if(key=="presets.addSize"||key=="presets.addScale"){field->iconWithCaption=true;field->skinStyle="text_button";}widget=field;}

      else if(item.kind==preferences::Kind::Color){

        auto field=new DialogBackground<PreferenceTextControl<PixelButton>>(font_,skin_,U"",[]{});configureDialogBackground(field);addChild(field);field->colorRole=true;Pixel value;if(parsePaletteHex(item.value,value))field->swatch=value;widget=field;

      }else {

        auto field=new DialogBackground<PixelEntry>(font_,skin_);configureDialogBackground(field);addChild(field);field->numeric=item.kind==preferences::Kind::Number;field->setText(item.value);widget=field;

      }

      if(!preferenceInlineTarget(item.id).empty())if(auto button=dynamic_cast<PixelButton*>(widget)){button->caption.clear();button->iconSkin=&toolIcons_;button->icon=std::string(item.id).find(".choose")!=std::string::npos?"folderOpen":"restore";button->skinStyle="icon_button";actionTips->tips.addTooltipFor(button,utf8Text(item.label));}
      if(preferences::runtimeSetting(item.id)){

        const std::string key=item.id;
        if(key=="files.saveDirectory.Text"||key=="files.exportDirectory.Text"||key=="files.projectBackupDirectory.Text")static_cast<PixelEntry*>(widget)->setReadOnly(true);

        auto change=[this,key](std::string value){try{if(key=="general.preferences.usageStatisticsEnabled")setUsageStatisticsEnabled(value=="true");quickPreferenceChanged(key,value);runtimePreferenceDraft_.set(key,std::move(value));if(key=="cursor.cursorColorMode.Select"||key=="cursor.selectionPreviewColorMode.Select"||key=="tools.gradientLineVisible"){runtimePreferences_.values[key]=runtimePreferenceDraft_.get(key);invalidate();}if(key=="theme.followSystem")followRuntimeThemeDraft(*this);if(key=="appearance.relativeLuminanceScope.Select"||key=="general.toolIconScale.Select"||key=="general.uiScale.Select"||key=="general.interfaceFont.Select")refresh();if(key.rfind("quickCommands.bar",0)==0)syncQuickPreferenceValues();if(color_editor::preferenceIndex(key)>=0)syncPreferenceCatalog();preferenceFeedback_.clear();}catch(const std::exception& e){preferenceFeedback_=unicodeText(e.what());}layoutModal();invalidateRect(dialogDisplayBounds());};

        if(auto toggle=dynamic_cast<PixelSwitch*>(widget))toggle->Click.connect([change,toggle]{if(toggle->isEnabled())change(toggle->checked()?"true":"false");});

        else if(auto select=dynamic_cast<PixelDropdown*>(widget))select->changed=[change](int value){change(std::to_string(value));};

        else if(item.kind==preferences::Kind::Color){

          removeChild(widget);delete widget;auto entry=new DialogBackground<PixelEntry>(font_,skin_);configureDialogBackground(entry);addChild(entry);widget=entry;

          entry->blur=[this,key,change,entry]{
            const auto accepted=runtimePreferenceDraft_.get(key);
            if(pending_!=Pending::Preferences||!preferences::conditionalRowVisible(runtimePreferenceDraft_,key,preferenceDraft_.lens)){
              entry->setText(accepted);return;
            }
            Pixel prior=0,next=0;
            if(pickerParseRgbaHex(unicodeText(accepted),prior)&&pickerParseRgbaHex(unicodeText(entry->text()),next,int(prior>>24))){
              if(next!=prior&&(key=="appearance.pixelGridColor"||key=="appearance.gridColor"))overrideRuntimeThemeColor(*this,key=="appearance.pixelGridColor"?"pixelGrid":"customGrid",next);
              const auto normalized=colorValueHex(next);change(normalized);entry->setText(normalized);
              // Legacy preview publishes all accepted color preferences. The
              // theme draft lifecycle restores them on Cancel and rebases Apply.
              runtimePreferences_.values[key]=normalized;invalidate();
            }else {entry->setText(accepted);preferenceFeedback_.clear();invalidateRect(dialogDisplayBounds());}
            syncPreferenceColorEntry(*entry);
          };
          entry->accept=[entry]{if(entry->blur)entry->blur();entry->releaseFocus();};entry->cancel=[this]{resolve(false);};

        }else if(auto entry=dynamic_cast<PixelEntry*>(widget)){
          if(item.kind==preferences::Kind::Number){
            entry->deferredNumeric=true;entry->numericExpressionFilter=true;entry->numericSteppers=true;entry->numericMinimum=1;
            entry->numericMaximum=key=="undo.historyLimit.Number"?10000:key=="tools.alignmentThreshold.Number"?32:key=="tools.lineDirectionStep.Number"?16:key=="files.projectBackupVersions.Number"?10:key=="files.projectBackupRetentionDays.Number"?365:8;
            entry->numericValue=[this,key]{return double(runtimePreferenceDraft_.index(key));};
            entry->numericMounted=[this,key]{return pending_==Pending::Preferences&&preferences::conditionalRowVisible(runtimePreferenceDraft_,key,preferenceDraft_.lens);};
            auto commit=[this,key,change,entry]{change(entry->text());syncPreferenceNumber(*entry,runtimePreferenceDraft_.get(key));};entry->Change.connect(commit);entry->deferredCommit=commit;entry->blur=[]{};entry->accept=[this]{resolve(true);};
          }else if(!entry->isReadOnly()){entry->Change.connect([change,entry]{change(entry->text());});entry->blur=[change,entry]{change(entry->text());};}
          entry->cancel=[this]{resolve(false);};
        }

      }

      if(std::string(item.id)=="files.recoveryRetentionDays.Number"){
        auto entry=static_cast<PixelEntry*>(widget);
        entry->deferredNumeric=true;entry->numericExpressionFilter=true;entry->numericSteppers=true;entry->numericMinimum=1;entry->numericMaximum=365;
        entry->numericValue=[this]{return double(preferenceDraft_.recovery.retentionDays);};
        auto change=[this,entry]{try{preferenceDraft_.recovery.retentionDays=int(std::floor(std::clamp(std::stod(entry->text()),1.,365.)+.5));syncPreferenceNumber(*entry,std::to_string(preferenceDraft_.recovery.retentionDays));}catch(...){} };
        entry->Change.connect(change);entry->deferredCommit=change;entry->blur=[]{};
        entry->accept=[this]{resolve(true);};entry->cancel=[this]{resolve(false);};
      }
      const std::string quickKey=item.id;
      if(quickKey.rfind("quickCommands.bar",0)==0&&quickKey.find(".command.")!=std::string::npos){
        auto handle=new DialogBackground<QuickCommandDragHandle>(font_,skin_,toolIcons_);configureDialogBackground(handle);addChild(handle);handle->setVisible(false);widget->setProperty(std::make_shared<QuickPreferenceHandle>(handle));
        handle->viewport=[this]{return preferenceViewport_;};
        handle->move=[this,quickKey](gfx::Point point,bool scroll){
          if(pending_!=Pending::Preferences||preferenceSection_!=1)return;const int bar=quickKey[17]-'0';const auto view=preferenceViewport_;
          if(scroll){const int edge=std::clamp(view.h/4,16*uiScale,32*uiScale);const int direction=point.x>=view.x&&point.x<=view.x2()?(point.y<=view.y+edge?-1:point.y>=view.y2()-edge?1:0):0;if(direction){const int old=preferenceContentPixels_;preferenceContentPixels_+=direction*12*uiScale;layoutModal();if(old!=preferenceContentPixels_)invalidateRect(dialogDisplayBounds());}return;}
          if(!view.contains(point))return;
          for(std::size_t i=0;i<preferenceRows_.size();++i){const std::string target=preferences::catalog()[i].id;if(target.rfind("quickCommands.bar",0)!=0||target.find(".command.")==std::string::npos||target[17]-'0'!=bar||!preferenceRows_[i]->isVisible())continue;const auto r=preferenceRows_[i]->bounds();if(point.y<r.y||point.y>=r.y2())continue;
            const auto& commands=quickBarsDraft_[bar].commands;const auto source=std::find_if(commands.begin(),commands.end(),[&](const auto& c){return c.id==quickKey.substr(27);});const auto destination=std::find_if(commands.begin(),commands.end(),[&](const auto& c){return c.id==target.substr(27);});if(source==commands.end()||destination==commands.end()||source->enabled!=destination->enabled)break;
            if(quick::reorderCommands(quickBarsDraft_[bar].commands,quickKey.substr(27),target.substr(27),point.y>=r.center().y)){syncQuickPreferenceValues();layoutModal();invalidateRect(dialogDisplayBounds());}break;}
        };
      }
      if(color_editor::preferenceIndex(quickKey)>=0){
        auto handle=new DialogBackground<QuickCommandDragHandle>(font_,skin_,toolIcons_);configureDialogBackground(handle);addChild(handle);handle->setVisible(false);widget->setProperty(std::make_shared<QuickPreferenceHandle>(handle));
        handle->viewport=[this]{return preferenceViewport_;};
        handle->move=[this,quickKey](gfx::Point point,bool scroll){
          if(pending_!=Pending::Preferences||preferenceSection_!=9)return;const auto view=preferenceViewport_;
          if(scroll){const int edge=std::clamp(view.h/4,16*uiScale,32*uiScale);const int direction=point.x>=view.x&&point.x<=view.x2()?(point.y<=view.y+edge?-1:point.y>=view.y2()-edge?1:0):0;if(direction){const int old=preferenceContentPixels_;preferenceContentPixels_+=direction*12*uiScale;layoutModal();if(old!=preferenceContentPixels_)invalidateRect(dialogDisplayBounds());}return;}
          if(!view.contains(point))return;
          for(std::size_t i=0;i<preferenceRows_.size();++i){const int target=color_editor::preferenceIndex(preferences::catalog()[i].id);if(target<0||!preferenceRows_[i]->isVisible())continue;const auto r=preferenceRows_[i]->bounds();if(point.y<r.y||point.y>=r.y2())continue;
            if(color_editor::reorder(runtimePreferenceDraft_.colorEditorModes,color_editor::defaults()[color_editor::preferenceIndex(quickKey)].id,color_editor::defaults()[target].id,point.y>=r.center().y)){layoutModal();invalidateRect(dialogDisplayBounds());}break;}
        };
      }
      if(item.kind==preferences::Kind::Color&&!fixedExportScaleRow(item)){
        const std::string key=item.id;auto entry=dynamic_cast<PixelEntry*>(widget);
        if(entry){
          auto state=std::make_shared<PreferenceColorEditor>();widget->setProperty(state);
          auto trigger=new DialogBackground<PixelButton>(font_,skin_,U"",[this,key,entry,state]{
            if(pending_!=Pending::Preferences||!preferences::conditionalRowVisible(runtimePreferenceDraft_,key,preferenceDraft_.lens))return;
            if(state->popup&&state->popup->isVisible()){state->close(true);return;}
            if(entry->blur)entry->blur();Pixel color;if(!pickerParseRgbaHex(unicodeText(entry->text()),color))return;
            if(!state->popup)state->popup=std::make_unique<ColorEditorPopup>(font_,skin_,toolIcons_,smoke_?assets_.parent_path()/"color-editor-smoke-size.txt":palettePreferencePath().parent_path()/"color-editor-preferences-size.txt");
            state->popup->open(state->trigger->bounds(),bounds(),color,preferenceText(*this,preferences::RuntimeSettings::item(key).label),{},[this,key,entry,weak=std::weak_ptr<PreferenceColorEditor>(state)](Pixel value){
              auto state=weak.lock();if(!state)return;
              if(state->suppressChanges||pending_!=Pending::Preferences||!preferences::conditionalRowVisible(runtimePreferenceDraft_,key,preferenceDraft_.lens))return;
              if(key=="appearance.pixelGridColor"||key=="appearance.gridColor")overrideRuntimeThemeColor(*this,key=="appearance.pixelGridColor"?"pixelGrid":"customGrid",value);
              else if(key=="appearance.checkerboard.lightColor"||key=="appearance.checkerboard.darkColor")overrideRuntimeThemeColor(*this,key=="appearance.checkerboard.lightColor"?"checkerLight":"checkerDark",value|0xff000000u);
              entry->setText(colorValueHex(value));if(entry->blur)entry->blur();Pixel accepted;if(pickerParseRgbaHex(unicodeText(entry->text()),accepted))state->trigger->swatch=accepted;
            },[this,weak=std::weak_ptr<PreferenceColorEditor>(state)](bool active){
              if(auto state=weak.lock()){
                if(active&&(!documentOpen_||homeOpen_||pending_!=Pending::Preferences)){state->popup->finishSampling();return;}
                setColorEditorSampling(active,state->popup.get());
              }
            });
            state->popup->canvasSamplingInput=[this](ui::Message* message){
              if(auto mouse=dynamic_cast<ui::MouseMessage*>(message);mouse&&!eyedropperGesture_.active()&&dialogDisplayBounds().contains(mouse->positionForDisplay(display())))return false;
              return processColorEditorCanvasSampling(message);
            };
          });
          configureDialogBackground(trigger);addChild(trigger);trigger->setId("preference-color-trigger");trigger->colorRole=true;trigger->setVisible(false);state->trigger=trigger;
          bindGlobalColorDrag(*trigger,[this,key,entry,weak=std::weak_ptr<PreferenceColorEditor>(state)](Pixel value){
            auto state=weak.lock();if(!state||state->suppressChanges||pending_!=Pending::Preferences||!preferences::conditionalRowVisible(runtimePreferenceDraft_,key,preferenceDraft_.lens))return;
            if(key=="appearance.pixelGridColor"||key=="appearance.gridColor")overrideRuntimeThemeColor(*this,key=="appearance.pixelGridColor"?"pixelGrid":"customGrid",value);
              else if(key=="appearance.checkerboard.lightColor"||key=="appearance.checkerboard.darkColor")overrideRuntimeThemeColor(*this,key=="appearance.checkerboard.lightColor"?"checkerLight":"checkerDark",value|0xff000000u);
              entry->setText(colorValueHex(value));if(entry->blur)entry->blur();
          });
        }
      }
      widget->setVisible(false);widget->setEnabled(false);preferenceRows_.push_back(widget);

    }

    preferenceRowY_.resize(preferenceRows_.size());
    auto panel=new ExtensionPreferences(font_,skin_,toolIcons_,script::executableDirectory()/"extensions",[this]{if(pending_==Pending::Preferences){layoutModal();invalidate();}},[this]{updateScriptsMenu();if(auto p=extensionPanel(this);p&&p->scripts)p->scripts->refresh();});addChild(panel);panel->setVisible(false);panel->setId("extension-preferences");panel->actions([this]{preferenceDirectoryActionRun("extensions.preferences.extensions.add");},[this](const std::filesystem::path& path){try{std::filesystem::create_directories(path);projectFolderLauncher_(path);}catch(const std::exception& error){preferenceFeedback_=unicodeText(error.what());invalidate();}});setProperty(std::make_shared<ExtensionPreferencesProperty>(panel));
    auto scripts=new ExtensionPreferences(font_,skin_,toolIcons_,script::executableDirectory(),[this]{if(pending_==Pending::Preferences){layoutModal();invalidate();}},[this]{updateScriptsMenu();},true);addChild(scripts);scripts->setVisible(false);scripts->setId("script-preferences");extensionPanel(this)->scripts=scripts;

  }

void Editor::syncPreferenceCatalog(){
    configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));
    if(auto search=preferenceSearch(this);search&&search->locale!=runtimePreferences_.index("general.language.Select")){
      const int locale=std::clamp(runtimePreferences_.index("general.language.Select"),0,8);
      std::ifstream input(assets_/"preference-search.json",std::ios::binary);if(!input)throw std::runtime_error("Missing native preference search metadata");
      std::string bytes((std::istreambuf_iterator<char>(input)),{});const auto root=winrt::Windows::Data::Json::JsonObject::Parse(winrt::to_hstring(bytes));
      const auto locales=root.GetNamedArray(L"locales");if(locales.Size()!=9)throw std::runtime_error("Incomplete preference search languages");
      const auto corpus=locales.GetObjectAt(locale);const auto sections=corpus.GetNamedArray(L"sections"),fields=corpus.GetNamedArray(L"fields"),dim=corpus.GetNamedArray(L"dimSections");
      if(sections.Size()!=14||fields.Size()!=14||dim.Size()!=14)throw std::runtime_error("Incomplete native preference search metadata");
      for(int i=0;i<14;++i){search->sections[i].clear();search->fields[i].clear();for(const auto& value:sections.GetArrayAt(i))search->sections[i].push_back(unicodeText(winrt::to_string(value.GetString())));for(const auto& value:fields.GetObjectAt(i))search->fields[i].emplace(unicodeText(winrt::to_string(value.Key())),unicodeText(winrt::to_string(value.Value().GetString())));search->dimSections[i]=dim.GetBooleanAt(i);}
      for(const auto& item:preferences::catalog()){search->sections[item.section].push_back(preferenceText(*this,item.label));for(const auto& option:item.options)search->sections[item.section].push_back(preferenceText(*this,option));}
      search->folded.clear();search->locale=locale;
    }
    for(int section=0;section<14;++section)preferenceTabs_[section]->caption=preferenceText(*this,preferenceSectionTitle(section));
    if(auto search=preferenceSearch(this))search->field->setPlaceholder(utf8Text(preferenceText(*this,U"搜索设置")));
    if(auto extensions=extensionPanel(this)){extensions->panel->setLanguage(runtimePreferences_.index("general.language.Select"));if(extensions->scripts)extensions->scripts->setLanguage(runtimePreferences_.index("general.language.Select"));}
    syncRuntimeThemeControls(*this);

    for(std::size_t i=0;i<preferenceRows_.size();++i){const auto& item=preferences::catalog()[i];
      if(auto button=dynamic_cast<PixelButton*>(preferenceRows_[i]);button&&(item.kind==preferences::Kind::Action||item.kind==preferences::Kind::Toggle))button->caption=preferenceInlineTarget(item.id).empty()?preferenceText(*this,item.label):U"";
      if(auto select=dynamic_cast<PixelDropdown*>(preferenceRows_[i]);select&&!item.options.empty()){auto values=item.options;for(auto& option:values)option=preferenceText(*this,option);const auto selected=select->selectedIndex();select->setOptions(values);select->setSelectedIndex(selected);}
      if(preferences::runtimeSetting(item.id)){

        if(auto toggle=dynamic_cast<PixelSwitch*>(preferenceRows_[i]))toggle->setChecked(runtimePreferenceDraft_.flag(item.id));

        else if(auto select=dynamic_cast<PixelDropdown*>(preferenceRows_[i]))select->setSelectedIndex(runtimePreferenceDraft_.index(item.id));

        else if(auto entry=dynamic_cast<PixelEntry*>(preferenceRows_[i])){
          if(item.kind==preferences::Kind::Number)syncPreferenceNumber(*entry,runtimePreferenceDraft_.get(item.id));
          else entry->setText(runtimePreferenceDraft_.get(item.id));
          const std::string key=item.id;
          if(entry->text().empty()){
            if(key=="files.saveDirectory.Text")entry->setText(galleryDirectory().u8string());
            if(key=="files.exportDirectory.Text")entry->setText((fillBrushLibraryDirectory().parent_path()/"exports").u8string());
            if(key=="files.projectBackupDirectory.Text")entry->setText((palettePreferencePath().parent_path()/"project-backups").u8string());
          }
        }

      }

      if(auto entry=dynamic_cast<PixelEntry*>(preferenceRows_[i]))syncPreferenceColorEntry(*entry);
      if(std::string(item.id).rfind("quickCommands.bar",0)==0&&std::string(item.id).find(".collapse")!=std::string::npos){if(auto b=dynamic_cast<PixelButton*>(preferenceRows_[i]))b->caption=preferenceText(*this,quickPreferenceCollapsed_[item.id[17]-'0']?U"展开指令列表":U"折叠指令列表");}
      if(auto toggle=dynamic_cast<PixelSwitch*>(preferenceRows_[i])){if(item.binding==2)toggle->setChecked(preferenceDraft_.lens);if(item.binding==5)toggle->setChecked(preferenceDraft_.returnStart);}

      if(std::string(item.id)=="files.recoveryRetentionDays.Number")syncPreferenceNumber(*static_cast<PixelEntry*>(preferenceRows_[i]),std::to_string(preferenceDraft_.recovery.retentionDays));
      if(item.binding==12){int selected=0;if(preferenceDraft_.recovery.enabled){const double minutes[]{.5,1,2,5,10};selected=4;for(int j=0;j<5;++j)if(minutes[j]==preferenceDraft_.recovery.minutes)selected=j+1;}static_cast<PixelDropdown*>(preferenceRows_[i])->setSelectedIndex(selected);}

    }

  }

namespace {
// Actions occupy the same row as their target field, using the shared square icon button.
std::string preferenceInlineTarget(const std::string& key){
 if(key=="appearance.restoreChecker")return "appearance.checkerboard.darkColor";
 if(key=="appearance.restorePixelGrid")return "appearance.pixelGridColor";
 if(key=="appearance.restoreGrid")return "appearance.gridColor";
 for(const auto* prefix:{"files.saveDirectory.","files.exportDirectory.","files.projectBackupDirectory."})
  if(key==std::string(prefix)+"choose"||key==std::string(prefix)+"restore")return std::string(prefix)+"Text";
 return {};
}
}

int Editor::preferenceCatalogHeight(){
    if(preferenceSection_==11)return 0;

    std::u32string group;int y=0;

    for(auto i:quickPreferenceOrder(quickBarsDraft_,runtimePreferenceDraft_.colorEditorModes)){const auto& item=preferences::catalog()[i];if(item.section!=preferenceSection_||fixedExportScaleRow(item)||quickPreferenceHidden(item.id)||extensionPlaceholder(item.id)||!preferences::conditionalRowVisible(runtimePreferenceDraft_,item.id,preferenceDraft_.lens))continue;

      if(!preferenceInlineTarget(item.id).empty())continue;
      if(group!=item.group){if(y)y+=UiSpacing::group+2*UiSpacing::related;group=item.group;y+=UiSpacing::labelHeight+UiSpacing::related;}

      else if(!extensionActionEndsRow(item.id))y+=preferenceOptionGap;

      preferenceRowY_[i]=y;
      if(extensionActionStartsRow(item.id))continue;
      if(extensionActionEndsRow(item.id))y+=extensionActionHeight(font_,*this,(preferenceViewport_.w/uiScale-2)/2);
      else if(auto pad=dynamic_cast<TabletInputPad*>(preferenceRows_[i]))y+=pad->contentHeight();else {int lines=1,width=0;const int available=item.kind==preferences::Kind::Toggle?std::max(50,preferenceViewport_.w/uiScale-46):item.kind==preferences::Kind::Action?std::max(50,preferenceViewport_.w/uiScale-30):std::max(50,(preferenceViewport_.w/uiScale-10)*55/100)-4;for(auto c:preferenceText(*this,item.label)){const int next=font_.measure(std::u32string(1,c));if(width&&width+next>available){++lines;width=0;}width+=next;}y+=std::max(textControlHeight,lines*11+8);}if(std::string(item.id)=="extensions.common.refresh")if(auto p=extensionPanel(this);p&&p->scripts){p->scriptsTop=y+preferenceOptionGap;y+=preferenceOptionGap+p->scripts->contentHeight(std::max(110,preferenceViewport_.w/uiScale));}if(std::string(item.id)=="extensions.preferences.extensions.openFolder")if(auto p=extensionPanel(this)){p->top=y+preferenceOptionGap;y+=preferenceOptionGap+p->panel->contentHeight(std::max(110,preferenceViewport_.w/uiScale));}if(std::string(item.id)=="presets.addColor"){preferenceColorRowsY_=y+preferenceOptionGap;y+=int(runtimePreferenceDraft_.layerDisplayColors.size())*(textControlHeight+preferenceOptionGap);}if(std::string(item.id)=="presets.addSize"){preferenceSizeRowsY_=y+preferenceOptionGap;y+=int(preferenceSizeDraft_.size())*(textControlHeight+preferenceOptionGap);}if(std::string(item.id)=="presets.addScale"){preferenceScaleRowsY_=y+preferenceOptionGap;y+=int(preferenceScaleDraft_.size())*(textControlHeight+preferenceOptionGap);}

    }

    static const auto inlineRows=[] {
      std::vector<std::pair<std::size_t,std::size_t>> rows;
      const auto& catalog=preferences::catalog();
      for(std::size_t i=0;i<catalog.size();++i){const auto target=preferenceInlineTarget(catalog[i].id);if(target.empty())continue;for(std::size_t j=0;j<catalog.size();++j)if(target==catalog[j].id)rows.emplace_back(i,j);}
      return rows;
    }();
    for(const auto& row:inlineRows)preferenceRowY_[row.first]=preferenceRowY_[row.second];
    return y+6;

  }

void Editor::paintPreferenceCatalog(ui::Graphics& g,gfx::Rect modal){
    if(preferenceSection_==11)return;

    const auto view=uiLogical(preferenceViewport_.offset(-bounds().origin()));

    g.saveClip();g.clipRect(view);std::u32string group;

    const int labelWidth=std::max(50,(view.w-10)*55/100);

    for(auto i:quickPreferenceOrder(quickBarsDraft_,runtimePreferenceDraft_.colorEditorModes)){const auto& item=preferences::catalog()[i];if(item.section!=preferenceSection_||fixedExportScaleRow(item)||quickPreferenceHidden(item.id)||extensionPlaceholder(item.id)||!preferences::conditionalRowVisible(runtimePreferenceDraft_,item.id,preferenceDraft_.lens))continue;

      const int y=view.y+preferenceRowY_[i]-preferenceContentPixels_/uiScale;

      if(!preferenceInlineTarget(item.id).empty())continue;
      if(group!=item.group){group=item.group;font_.draw(g,preferenceText(*this,group),view.x+2,y-UiSpacing::labelHeight-UiSpacing::related,skin_["muted"]);}

      if(item.kind==preferences::Kind::Action || item.kind==preferences::Kind::Toggle || std::string(item.id)=="tablet.inputTest")continue;

      const bool unmatched=preferenceSearchUnmatched(this,item);PreferenceSearchPaint searchPaint(g,unmatched);
      const auto color=skin_[preferenceRowEnabled(item)&&!unmatched?"text":"muted"];

      std::u32string line;int lineY=y+4;

      for(char32_t c:preferenceText(*this,item.label)){if(font_.measure(line+std::u32string(1,c))>labelWidth-4 && !line.empty()){font_.draw(g,line,view.x+2,lineY,color);line.clear();lineY+=11;}line+=c;}

      font_.draw(g,line,view.x+2,lineY,color);

    }

    g.restoreClip();

  }

void Editor::showPreferences(){preferenceNavPixels_=preferenceContentPixels_=0;
    if(auto search=preferenceSearch(this)){search->query.clear();search->field->setText("");}

    if(pending_!=Pending::None || (currentDocument().active() && !currentDocument().floating()) || selectionDragging_ || floatingDragging_ || navigation_.zoomDragging_ || eyedropperGesture_.active())return;

    preferenceDraft_={navigation_.zoomSmooth_,eyedropperLensEnabled_,currentPlayback().returnToStart,int(eyedropperSource_),eyedropperLensSize_,currentPlayback().rate,recoveryPreferences_};preferenceFeedback_.clear();

    auto index=[](const auto& values,auto value,int fallback){for(int i=0;i<int(std::size(values));++i)if(values[i]==value)return i;return fallback;};

    const double rates[]{.25,.5,1,1.5,2,3},minutes[]{.5,1,2,5,10,30,60};const int days[]{1,7,30,365};

    const int selected[]{int(navigation_.zoomSmooth_),int(eyedropperSource_),int(eyedropperLensEnabled_),eyedropperLensSize_,index(rates,currentPlayback().rate,2),int(currentPlayback().returnToStart),int(recoveryPreferences_.enabled),index(minutes,recoveryPreferences_.minutes,3),index(days,recoveryPreferences_.retentionDays,1)};

    for(int i=0;i<9;++i)preferenceFields_[i]->setSelectedIndex(selected[i]);

    for(auto field:preferenceRows_)field->removeProperty("moonsprite.preference-number-value");
    runtimePreferenceDraft_=runtimePreferences_;resetPreferencePresetDrafts();beginRuntimeThemeDraft(*this);quickBarsDraft_=quickBarsConfig_;syncQuickPreferenceValues();syncPreferenceScales();syncPreferenceSizes();syncPreferenceColors();

    runtimePreferenceDraft_.set("tools.gradientApplicationMode.Select",currentTools().gradientConfirm?"1":"0");

    checkerboardDraft_=checkerboard_;

    checkerboardFields_[0]->setText(std::to_string(checkerboardDraft_.size));

    for(int i=1;i<3;++i){const auto c=i==1?checkerboardDraft_.light:checkerboardDraft_.dark;checkerboardFields_[i]->setText(paletteHex(Pixel(gfx::getr(c))|(Pixel(gfx::getg(c))<<8)|(Pixel(gfx::getb(c))<<16)|(Pixel(gfx::geta(c))<<24)));}

    syncPreferenceCatalog();if(auto p=extensionPanel(this)){p->panel->refresh();if(p->scripts)p->scripts->refresh();}

    currentPlayback().playing=false;pending_=Pending::Preferences;discard_->caption=U"确定";keep_->caption=U"取消";discard_->setVisible(true);keep_->setVisible(true);dialogClose_->setVisible(true);saveBeforeClose_->setVisible(false);menuBar_->setEnabled(false);refresh();preferenceTabs_[preferenceSection_]->requestFocus();

  }

void Editor::showResetPreferences(){
 if(pending_!=Pending::Preferences)return;
 ConfirmationDialog popup(font_,skin_,toolIcons_,U"恢复所有初始设置",U"确定恢复 MoonSprite 的所有软件设置吗？",U"将重置首选项、主题、快捷键和工具配置记录。保留最近工程、图库置顶、工作区布局、扩展存储及用户文件。原配置留在软件配置目录的备份中。",U"恢复所有初始设置");
 popup.setId("reset-preferences-confirm");popup.setDisplay(display(),false);const auto r=bounds();const int width=360*uiScale,height=popup.minimumDialogSize(width).h;popup.setBounds({r.center().x-width/2,r.center().y-height/2,width,height});
 std::exception_ptr diagnosticError;ui::Timer driver(30,&popup);if(smoke_&&resetPreferenceChoiceForSmoke_>=0){driver.Tick.connect([&]{driver.stop();try{
   auto surface=os::instance()->makeRgbaSurface(bounds().x2(),bounds().y2());surface->clear();auto layer=display()->backLayer();auto prior=layer->surface();layer->setSurface(surface);
   try{std::vector<ui::Widget*> widgets{&popup};for(std::size_t i=0;i<widgets.size();++i){auto widget=widgets[i];if(!widget->isVisible())continue;for(auto child:widget->children())widgets.push_back(child);ui::PaintMessage paint(0,widget->bounds());widget->sendMessage(&paint);}}catch(...){layer->setSurface(prior);throw;}layer->setSurface(prior);writeSmokeFrame(surface.get(),resetPreferenceRootForSmoke_/"confirmation.bmp");
   popup.smoke(resetPreferenceChoiceForSmoke_);
  }catch(...){diagnosticError=std::current_exception();popup.closeWindow(nullptr);}});driver.start();}
 popup.openWindowInForeground();driver.stop();if(diagnosticError)std::rethrow_exception(diagnosticError);if(popup.accepted())resetPreferences();requestFocus();
}
bool Editor::resetPreferences(){
 try{
  if(pending_!=Pending::Preferences)throw std::runtime_error("Native preferences are not open");
  if(smoke_&&resetPreferenceRootForSmoke_.empty())throw std::runtime_error("Reset diagnostic requires isolated settings root");
  waitToolPreferenceWrites();
  const auto root=smoke_?resetPreferenceRootForSmoke_:palettePreferencePath().parent_path();
  const auto backup=[&]{BrushPreferenceReadScope readScope(root,BrushPreferenceAccess::Archive);return preferences::resetStoredSettings(root);}();
  // Legacy immediately reloads editor preferences; live document tool sessions
  // and saved user resources are not replaced by a settings reset.
  recentColors_={};recentDrag_.reset();recentColorsEphemeral_=smoke_;
  savedExportPresets_.clear();exportPresetsReadable_=true;exportPresetFeedback_.clear();if(exportPresets_.name)exportPresets_.name->setText("");if(exportPresets_.choices)updateExportPresetOptions();
  currentTools().toolBrushProfilesReadable=currentTools().inkPreferencesReadable=currentTools().dynamicsPreferencesReadable=true;
  for(auto& project:projects_)project->tools.toolBrushProfilesReadable=project->tools.inkPreferencesReadable=project->tools.dynamicsPreferencesReadable=true;
  endRuntimeThemeDraft(*this);runtimePreferences_={};runtimePreferenceDraft_=runtimePreferences_;resetPreferencePresetDrafts();runtimePreferencesReadable_=true;
  checkerboard_={};checkerboardDraft_=checkerboard_;quickBarsConfig_=quick::defaultBars();quickBarsDraft_=quickBarsConfig_;syncQuickPreferenceValues();
  preferenceDraft_={false,true,false,0,2,1,{}};navigation_.zoomSmooth_=false;eyedropperLensEnabled_=true;eyedropperLensSize_=2;recoveryPreferences_={};
  currentPlayback().rate=1;currentPlayback().returnToStart=false;eyedropperSource_=EyedropperSource::Composite;currentTools().gradientConfirm=false;isoSettings_={};onion_={};symmetryThickness_=1;symmetryColor_=0xffff0000;symmetryLocked_=false;
  const int defaults[]{0,0,1,2,2,0,1,3,1};for(int i=0;i<9;++i)preferenceFields_[i]->setSelectedIndex(defaults[i]);
  for(auto& project:projects_){project->recovery.queue.setIntervalMinutes(recoveryPreferences_.minutes);project->recovery.due=std::chrono::steady_clock::now()+std::chrono::minutes(5);}
  currentRecovery().queue.setIntervalMinutes(recoveryPreferences_.minutes);currentRecovery().due=std::chrono::steady_clock::now()+std::chrono::minutes(5);
  checkerboardFields_[0]->setText(std::to_string(checkerboardDraft_.size));checkerboardFields_[1]->setText("#C0C0C0");checkerboardFields_[2]->setText("#808080");
  shortcutBindings_=shortcuts::defaults();shortcutReadable_=true;syncShortcutLabels();
  tooltips::setEnabled(true);syncKeyDisplay(*this);ColorEditorPopup::setModePreferences(runtimePreferences_.colorEditorModes);syncPreferenceSizes();syncPreferenceScales();syncPreferenceColors();syncPreferenceCatalog();
  beginRuntimeThemeDraft(*this);if(runtimeThemeSelectionAvailable(*this)){chooseRuntimeTheme(*this,"dark");runtimePreferences_=runtimePreferenceDraft_;beginRuntimeThemeDraft(*this);}syncRuntimeThemeControls(*this);if(previewPanel_){previewPanel_->checkerboard=checkerboard_;previewPanel_->invalidate();}
  applyWorkspacePreferences();preferenceContentPixels_=0;preferenceFeedback_=U"软件设置已恢复，原配置已保留备份";layoutModal();refresh();return true;
 }catch(const std::exception& e){preferenceFeedback_=U"重置失败："+unicodeText(e.what());status_=preferenceFeedback_;layoutModal();invalidate();return false;}
}

void Editor::smokeResetPreferences(){
 smoke_=true;homeOpen_=false;documentOpen_=true;replaceDocumentForSmoke(Document(8,8));refresh();
 const auto root=assets_.parent_path()/"reset-preferences-owned"/(std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64()));std::filesystem::create_directories(root);resetPreferenceRootForSmoke_=root;
 auto require=[](bool value,const char* message){if(!value)throw std::runtime_error(message);};
 auto write=[](const auto& path,const auto& text){std::ofstream out(path,std::ios::binary);out<<text;if(!out)throw std::runtime_error("Reset diagnostic write failed");};
 auto read=[](const auto& path){std::ifstream in(path,std::ios::binary);return std::string(std::istreambuf_iterator<char>(in),{});};
 for(const auto& name:preferences::resettableRecords())write(root/name,"original "+name);
 const std::vector<std::string> preserved{"home-recent.txt","gallery-pins.json","workspace-panels.txt","workspace-sizes.txt","tool-rail-side.txt","extension-storage.json","palette-library.txt","home-recent-v2.txt","moonsprite.gallery-pins.v1","main-window-state-v2.json","popup-panel-sizes.txt","unknown-user-file.txt"};
 for(const auto& name:preserved)write(root/name,"preserved "+name);
 for(const auto& name:{"recovery","recordings","brushes","palettes","workspaces"}){std::filesystem::create_directory(root/name);write(root/name/"user-data.txt","user-owned");}
 runtimePreferences_.set("theme.activeThemeId","pink");navigation_.zoomSmooth_=true;currentPlayback().rate=3;currentPlayback().returnToStart=true;currentTools().gradientConfirm=true;runtimePreferences_.set("general.toolIconScale.Select","1");runtimePreferences_.set("general.tooltipsEnabled","false");runtimePreferences_.documentSizes={{73,41}};runtimePreferences_.exportScales={150};quickBarsConfig_.clear();
 const auto pixels=currentDocument().canvasPixels();const auto revision=currentDocument().revision(),history=currentDocument().historyPosition();const auto format=currentDocument().pixelFormat();
 showPreferences();chooseRuntimeTheme(*this,"light");preferenceTabs_[13]->Click();PixelButton* action=nullptr;for(std::size_t i=0;i<preferences::catalog().size();++i)if(std::string(preferences::catalog()[i].id)=="reset.resetAll")action=dynamic_cast<PixelButton*>(preferenceRows_[i]);require(action&&action->isEnabled()&&modalControl(action),"Reset action unavailable");
 for(int choice:{0,1,3}){resetPreferenceChoiceForSmoke_=choice;action->Click();require(std::filesystem::exists(root/"editor-preferences.txt")&&runtimePreferences_.index("general.toolIconScale.Select")==1,"Reset cancel/Escape/close changed settings");}
 // A locked later file forces rollback of records already archived.
 const HANDLE locked=CreateFileW((root/"shortcuts-v2.json").c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);require(locked!=INVALID_HANDLE_VALUE,"Cannot lock reset diagnostic setting");const bool failed=resetPreferences();CloseHandle(locked);require(!failed&&runtimePreferences_.index("general.toolIconScale.Select")==1,"Failed reset changed accepted state");
 for(const auto& name:preferences::resettableRecords())require(read(root/name)=="original "+name,"Failed reset did not roll back every record");
 savedExportPresets_.emplace_back();savedExportPresets_.back().name="owned-reset";exportPresetsReadable_=false;
 recentColors_.remember({0xff123456});currentTools().toolBrushProfilesReadable=currentTools().inkPreferencesReadable=currentTools().dynamicsPreferencesReadable=false;
 resetPreferenceChoiceForSmoke_=2;action->Click();require(runtimePreferences_.index("general.toolIconScale.Select")==0&&runtimePreferences_.flag("general.tooltipsEnabled")&&runtimePreferences_.documentSizes==preferences::RuntimeSettings::defaultDocumentSizes()&&runtimePreferences_.exportScales==std::vector<int>({100,200,400,1000,2000})&&!quickBarsConfig_.empty(),"Reset failed to reload defaults");
 require(savedExportPresets_.empty()&&exportPresetsReadable_,"Reset retained cached export presets or blocked new presets");
 require(recentColors_.values().empty()&&currentTools().toolBrushProfilesReadable&&currentTools().inkPreferencesReadable&&currentTools().dynamicsPreferencesReadable,"Reset retained recent-color cache or blocked future valid profile writes");
 require(runtimePreferences_.get("theme.activeThemeId")=="dark"&&currentPlayback().rate==1&&!currentPlayback().returnToStart&&!currentTools().gradientConfirm&&preferenceFields_[0]->selectedIndex()==0&&preferenceFields_[4]->selectedIndex()==2,"Reset left stale native draft controls or live defaults");
 for(const auto& name:preferences::resettableRecords()){require(!std::filesystem::exists(root/name),"Reset left active configuration");bool retained=false;for(const auto& item:std::filesystem::directory_iterator(root))if(item.is_directory()&&item.path().filename().u8string().find("settings-reset-backup-")==0&&read(item.path()/name)=="original "+name)retained=true;require(retained,"Reset lost original configuration backup");}
 for(const auto& name:preserved)require(read(root/name)=="preserved "+name,"Reset touched retained state or user file");for(const auto& name:{"recovery","recordings","brushes","palettes","workspaces"})require(read(root/name/"user-data.txt")=="user-owned","Reset entered a user data directory");
 resolve(false);require(runtimePreferences_.index("general.toolIconScale.Select")==0,"Closing settings reverted a completed reset");showPreferences();preferenceTabs_[0]->Click();require(runtimePreferenceDraft_.exportScales==runtimePreferences_.exportScales,"Reset reopening restored stale draft");resolve(false);
 require(currentDocument().canvasPixels()==pixels&&currentDocument().revision()==revision&&currentDocument().historyPosition()==history&&currentDocument().pixelFormat()==format,"Reset mutated artwork/history/pixel format");
 std::ofstream(root/"passed.txt")<<"Actual native reset action/confirmation Cancel Escape close/locked-file rollback/all registered settings archived/defaults/reopen and Cancel baseline/user-data and artwork isolation passed";
}

bool Editor::applyPreferences(){

    try{

      if(!runtimePreferencesReadable_)throw std::runtime_error("首选项文件读取失败，请先修复 editor-preferences.txt，原文件未被覆盖");
      closePreferencePresetEditor(*this,colorEditorPopup_.get(),true);
      for(auto field:preferenceRows_)if(auto color=std::dynamic_pointer_cast<PreferenceColorEditor>(field->getProperty("moonsprite.preference-color-editor")))color->close(true);

      for(std::size_t i=0;i<preferenceRows_.size();++i)if(preferences::runtimeSetting(preferences::catalog()[i].id)&&preferences::catalog()[i].kind==preferences::Kind::Number&&preferences::conditionalRowVisible(runtimePreferenceDraft_,preferences::catalog()[i].id,preferenceDraft_.lens))
        static_cast<PixelEntry*>(preferenceRows_[i])->commitExpression();
      for(std::size_t i=0;i<preferenceRows_.size();++i)if(preferences::runtimeSetting(preferences::catalog()[i].id)&&preferences::catalog()[i].kind==preferences::Kind::Color&&preferences::conditionalRowVisible(runtimePreferenceDraft_,preferences::catalog()[i].id,preferenceDraft_.lens)){
        auto field=static_cast<PixelEntry*>(preferenceRows_[i]);if(field->blur)field->blur();
      }
      checkerboardFields_[0]->commitExpression();
      for(int i=1;i<3;++i)if(checkerboardFields_[i]->blur)checkerboardFields_[i]->blur();

      readPreferenceSizes(true);syncPreferenceSizes();readPreferenceScales(true);syncPreferenceScales();runtimePreferenceDraft_.layerDisplayColors=normalizeLayerDisplayColors(runtimePreferenceDraft_.layerDisplayColors);syncPreferenceColors();auto next=runtimePreferenceDraft_;next.values["quickCommands.bars.json"]=quick::encodeBars(quickBarsDraft_);

      for(std::size_t i=0;i<preferenceRows_.size();++i)if(preferences::runtimeSetting(preferences::catalog()[i].id))if(auto field=dynamic_cast<PixelEntry*>(preferenceRows_[i])){

        const auto& item=preferences::catalog()[i];
        // Numeric controls publish accepted values through deferredCommit above.
        // A disabled field can still contain a draft that must not be persisted.
        if(item.kind==preferences::Kind::Number||item.kind==preferences::Kind::Color||field->isReadOnly()||!preferences::conditionalRowVisible(runtimePreferenceDraft_,item.id,preferenceDraft_.lens))continue;

        try{quickPreferenceChanged(item.id,field->text());next.set(item.id,field->text());}catch(const std::exception& e){throw std::runtime_error(utf8Text(item.label)+": "+e.what());}

      }

      prepareRuntimeThemeSave(*this,next);
      next.values["quickCommands.bars.json"]=quick::encodeBars(quickBarsDraft_);
      for(std::size_t i=0;i<preferenceRows_.size();++i)if(std::string(preferences::catalog()[i].id)=="files.recoveryRetentionDays.Number")
        static_cast<PixelEntry*>(preferenceRows_[i])->commitExpression();
      auto d=preferenceDraft_;
      d.recovery=recovery::normalizePreferences(d.recovery);


      if(!smoke_){const auto dir=palettePreferencePath().parent_path();std::filesystem::create_directories(dir);auto write=[&](const char* name,const std::string& text){try{writeExportBytesAtomic(dir/name,std::vector<std::uint8_t>(text.begin(),text.end()));}catch(const std::exception& e){throw std::runtime_error(std::string(name)+": "+e.what());}};

        auto packed=[](gfx::Color c){return unsigned(gfx::getr(c))|(unsigned(gfx::getg(c))<<8)|(unsigned(gfx::getb(c))<<16)|(unsigned(gfx::geta(c))<<24);};

        write("editor-preferences.txt",next.encode());

        write("canvas-checkerboard.txt",preferences::encodeCheckerboard({checkerboardDraft_.size,packed(checkerboardDraft_.light),packed(checkerboardDraft_.dark)}));

        write("zoom-tool-drag-mode.txt",d.smooth?"smooth":"stepped");write("eyedropper-source.txt",d.source?"current-layer":"composite");write("eyedropper-lens.txt",std::to_string(int(d.lens))+" "+std::to_string(d.lensSize));write("animation-playback.txt",std::to_string(d.rate)+" "+std::to_string(int(d.returnStart))+(savedPlaybackMode_?" "+*savedPlaybackMode_:""));recovery::savePreferencesAtomic(recoveryDirectory().parent_path()/"recovery-preferences.txt",d.recovery);

      }

      const bool pixelFormatChanged=runtimePreferences_.index("colorLayers.pixelFormat.Select")!=next.index("colorLayers.pixelFormat.Select");
      runtimePreferences_=std::move(next);tooltips::setEnabled(runtimePreferences_.flag("general.tooltipsEnabled"));syncKeyDisplay(*this);ColorEditorPopup::setModePreferences(runtimePreferences_.colorEditorModes);if(pixelFormatChanged){const auto format=color_mode::PixelFormat(runtimePreferences_.index("colorLayers.pixelFormat.Select"));currentDocument().setPixelFormat(format);for(auto& project:projects_)if(project->value&&project->value!=activeDocument_)project->value->setPixelFormat(format);}
      quickBarsConfig_=quickBarsDraft_;applyWorkspacePreferences();runtimePreferenceDraft_=runtimePreferences_;resetPreferencePresetDrafts();currentTools().gradientConfirm=runtimePreferences_.index("tools.gradientApplicationMode.Select")==1;

      for(auto& slot:projects_){slot->recovery.queue.setIntervalMinutes(d.recovery.minutes);slot->recovery.due=std::chrono::steady_clock::now()+std::chrono::milliseconds(static_cast<long long>(d.recovery.minutes*60000));}

      syncPreferenceCatalog();

      checkerboard_=checkerboardDraft_;applyRuntimeTheme(*this);if(previewPanel_){previewPanel_->checkerboard=checkerboard_;previewPanel_->invalidate();}

      navigation_.zoomSmooth_=d.smooth;eyedropperSource_=d.source?EyedropperSource::CurrentLayer:EyedropperSource::Composite;eyedropperLensEnabled_=d.lens;eyedropperLensSize_=d.lensSize;currentPlayback().rate=d.rate;currentPlayback().returnToStart=d.returnStart;recoveryPreferences_=d.recovery;currentRecovery().queue.setIntervalMinutes(d.recovery.minutes);currentRecovery().due=std::chrono::steady_clock::now()+std::chrono::milliseconds(static_cast<long long>(d.recovery.minutes*60000));preferenceDraft_=d;preferenceFeedback_.clear();refresh();return true;

    }catch(const std::exception& e){preferenceFeedback_=U"保存失败："+unicodeText(e.what());status_=preferenceFeedback_;layoutModal();invalidate();return false;}

  }

gfx::Rect Editor::preferenceFeedbackBounds(gfx::Rect modal) const {

    return {modal.x+6,modalActionY(modal)-18,modal.w-12,12};

  }

gfx::Rect Editor::preferenceBodyBounds(gfx::Rect modal) const {

    const int nav=preferenceNavWidth(*const_cast<Editor*>(this),font_);return {modal.x+nav+12,modal.y+DialogLayout::bodyTop,modal.w-nav-18,std::max(1,(preferenceFeedback_.empty()?modalActionY(modal)-6:preferenceFeedbackBounds(modal).y-6)-(modal.y+DialogLayout::bodyTop))};

  }

void Editor::layoutPreferences(gfx::Rect modal){

    if(!preferenceApply_)return;
    const bool show=pending_==Pending::Preferences;
    constexpr auto mounted="moonsprite.preferences-layout-mounted";
    // Legacy mounts preference sections only while the settings dialog is open.
    // Run the existing transition cleanup once, then skip the hidden form.
    if(show){
      if(!getProperty(mounted))setProperty(std::make_shared<ui::Property>(mounted));
    }else{
      if(!getProperty(mounted))return;
      removeProperty(mounted);
    }
    if(!show||preferenceSection_!=10)closePreferencePresetEditor(*this,colorEditorPopup_.get());
    if(configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select")))syncPreferenceCatalog();

    const auto body=preferenceBodyBounds(modal);

    auto nav=toDisplay(gfx::Rect(modal.x+6,modal.y+DialogLayout::bodyTop,preferenceNavWidth(*this,font_),body.h));

    if(auto search=preferenceSearch(this)){search->field->setBounds({nav.x,nav.y,nav.w,textControlHeight*uiScale});search->field->setVisible(show);search->field->setEnabled(show);nav.y+=(textControlHeight+UiSpacing::related)*uiScale;nav.h=std::max(1,nav.h-(textControlHeight+UiSpacing::related)*uiScale);}

    const int navTotal=14*15*uiScale;preferenceNavPixels_=std::clamp(preferenceNavPixels_,0,std::max(0,navTotal-nav.h));const bool navOverflow=navTotal>nav.h;

    const int contentInset=preferenceSection_==11?PanelChromeLayout::rim:DialogLayout::inset;
    auto content=toDisplay(gfx::Rect(body.x+contentInset,body.y+contentInset,body.w-2*contentInset,std::max(1,body.h-2*contentInset)));

    preferenceViewport_=content;preferenceViewport_.w-=6*uiScale;
    struct GeometryLayout final:ui::Property {
      int width=-1,section=-1,height=0;
      GeometryLayout():ui::Property("moonsprite.preferences-geometry-layout"){}
    };
    const bool geometry=(sizeDrag_==SizeDrag::Modal||sizeDrag_==SizeDrag::ModalMove)&&!std::getenv("MOONSPRITE_PREFERENCE_GEOMETRY_REFERENCE");
    auto cached=std::dynamic_pointer_cast<GeometryLayout>(getProperty("moonsprite.preferences-geometry-layout"));
    if(!geometry){removeProperty("moonsprite.preferences-geometry-layout");cached.reset();}
    if(geometry&&!cached){cached=std::make_shared<GeometryLayout>();setProperty(cached);}
    int catalogHeight;
    if(cached&&cached->width==preferenceViewport_.w&&cached->section==preferenceSection_)catalogHeight=cached->height;
    else {catalogHeight=preferenceCatalogHeight();if(cached){cached->width=preferenceViewport_.w;cached->section=preferenceSection_;cached->height=catalogHeight;}}
    const bool contentOverflow=preferenceSection_!=11&&catalogHeight*uiScale>content.h;
    if(contentOverflow){
      content.w-=6*uiScale;
      if(preferenceSection_==11){
        preferenceViewport_=content;
        catalogHeight=preferenceCatalogHeight();
      }
    }
    const int contentTotal=catalogHeight*uiScale;preferenceContentPixels_=std::clamp(preferenceContentPixels_,0,std::max(0,contentTotal-content.h));

    if(preferenceNavBar_){preferenceNavBar_->setDockBounds(PixelScrollBar::edgeBounds(nav,true));preferenceNavBar_->configure(navTotal,nav.h,preferenceNavPixels_);preferenceNavBar_->wheelStep=15*uiScale;preferenceNavBar_->setVisible(show && navOverflow);preferenceNavBar_->setEnabled(show);}

    if(navOverflow)nav.w-=6*uiScale;

    if(preferenceContentBar_){auto trackFrame=toDisplay(gfx::Rect(body.x+2,body.y+2,body.w-4,body.h-4));preferenceContentBar_->setDockBounds(PixelScrollBar::edgeBounds(trackFrame,true));preferenceContentBar_->configure(contentTotal,content.h,preferenceContentPixels_);preferenceContentBar_->wheelStep=24*uiScale;preferenceContentBar_->setVisible(show && contentOverflow);preferenceContentBar_->setEnabled(show);}

    for(int i=0;i<14;++i){auto tab=preferenceTabs_[i];if(auto search=preferenceSearch(this)){bool matches=search->matches(preferenceText(*this,preferenceSectionTitle(i)));for(const auto& text:search->sections[i])matches=matches||search->matches(preferenceText(*this,text));searchVisual(*tab,!matches,true);}tab->setEnabled(show);tab->active=preferenceSection_==i;tab->setBounds(gfx::Rect(nav.x,nav.y+i*15*uiScale-preferenceNavPixels_,nav.w,15*uiScale));tab->paletteViewport=[nav]{return nav;};tab->setVisible(show && nav.intersects(tab->bounds()));}

    preferenceViewport_=content;
    if(auto p=extensionPanel(this)){auto panel=p->panel;const bool visible=show&&preferenceSection_==11;panel->setVisible(visible);panel->setEnabled(visible);if(visible){panel->viewport(content);if(panel->bounds()!=content)panel->setBounds(content);scrollViewports_[panel]=content;}else scrollViewports_.erase(panel);}
    if(auto p=extensionPanel(this);p&&p->scripts){auto panel=p->scripts;const bool visible=false;panel->setVisible(visible);panel->setEnabled(visible);if(visible){panel->setBounds({content.x,content.y+p->scriptsTop*uiScale-preferenceContentPixels_,content.w,panel->contentHeight(content.w/uiScale)*uiScale});panel->viewport(content);scrollViewports_[panel]=content;}else scrollViewports_.erase(panel);}

    for(auto field:preferenceFields_)field->setVisible(false);

    for(auto field:checkerboardFields_)field->setVisible(false);

    const int labelWidth=std::max(50,(content.w/uiScale-10)*55/100);

    std::ofstream searchTrace;if(auto search=preferenceSearch(this);smoke_&&search&&!search->query.empty()){searchTrace.open(assets_.parent_path()/"preference-search-row-states.txt");searchTrace<<utf8Text(search->query)<<'\n';}
    for(std::size_t i=0;i<preferenceRows_.size();++i){auto field=preferenceRows_[i];const auto& item=preferences::catalog()[i];const bool searchUnmatched=preferenceSearchUnmatched(this,item);searchVisual(*field,searchUnmatched);if(searchTrace&&item.section==preferenceSection_)searchTrace<<item.id<<' '<<searchUnmatched<<'\n';

      if(item.section==11||item.section!=preferenceSection_||fixedExportScaleRow(item)||quickPreferenceHidden(item.id)||extensionPlaceholder(item.id)||!preferences::conditionalRowVisible(runtimePreferenceDraft_,item.id,preferenceDraft_.lens)){if(auto color=std::dynamic_pointer_cast<PreferenceColorEditor>(field->getProperty("moonsprite.preference-color-editor"))){color->trigger->setVisible(false);color->close();}field->setVisible(false);if(auto pad=dynamic_cast<TabletInputPad*>(field))pad->reset();if(auto handle=std::dynamic_pointer_cast<QuickPreferenceHandle>(field->getProperty("moonsprite.quick-preference-handle")))handle->handle->setVisible(false);continue;}

      const int x=content.x+(labelWidth+4)*uiScale,y=content.y+preferenceRowY_[i]*uiScale-preferenceContentPixels_;

      auto rect=gfx::Rect(x,y,std::max(24*uiScale,content.x2()-x-4*uiScale),textControlHeight*uiScale);

      if(item.kind==preferences::Kind::Action || item.kind==preferences::Kind::Toggle)rect=gfx::Rect(content.x+2*uiScale,y,content.w-6*uiScale,std::max(textControlHeight,int(preferenceLines(font_,preferenceText(*this,item.label),std::max(50,content.w/uiScale-(item.kind==preferences::Kind::Toggle?46:30))).size())*11+8)*uiScale);

      if(extensionActionStartsRow(item.id)||extensionActionEndsRow(item.id)){
        const int width=(content.w/uiScale-UiSpacing::related)/2;
        rect={content.x+(extensionActionEndsRow(item.id)?(width+UiSpacing::related)*uiScale:0),
          y,width*uiScale,extensionActionHeight(font_,*this,width)*uiScale};
      }
      if(auto handle=std::dynamic_pointer_cast<QuickPreferenceHandle>(field->getProperty("moonsprite.quick-preference-handle"))){auto h=handle->handle;h->setBounds({rect.x,rect.y+(textControlHeight-15)*uiScale/2,15*uiScale,15*uiScale});h->setVisible(show&&content.intersects(h->bounds()));h->setEnabled(show);h->paletteViewport=[content]{return content;};rect.x+=17*uiScale;rect.w-=17*uiScale;}
      if(auto pad=dynamic_cast<TabletInputPad*>(field)){rect={content.x+2*uiScale,y,content.w-6*uiScale,pad->contentHeight()*uiScale};pad->viewport=[content]{return content;};if(!show)pad->reset();}
      const auto inlineTarget=preferenceInlineTarget(item.id);
      const bool directoryTarget=std::string(item.id)=="files.saveDirectory.Text"||std::string(item.id)=="files.exportDirectory.Text"||std::string(item.id)=="files.projectBackupDirectory.Text";
      const bool colorTarget=std::string(item.id)=="appearance.checkerboard.darkColor"||std::string(item.id)=="appearance.pixelGridColor"||std::string(item.id)=="appearance.gridColor";
      if(directoryTarget)rect.w-=2*(textControlHeight+UiSpacing::related)*uiScale;
      else if(colorTarget)rect.w-=(textControlHeight+UiSpacing::related)*uiScale;
      if(!inlineTarget.empty()){
        const bool directory=inlineTarget.rfind("files.",0)==0;
        const bool choose=std::string(item.id).find(".choose")!=std::string::npos;
        rect={content.x2()-(4+textControlHeight+(directory&&choose?textControlHeight+UiSpacing::related:0))*uiScale,y,textControlHeight*uiScale,textControlHeight*uiScale};
      }
      if(auto color=std::dynamic_pointer_cast<PreferenceColorEditor>(field->getProperty("moonsprite.preference-color-editor"))){
        auto trigger=color->trigger;trigger->setBounds(rect);trigger->paletteViewport=[content]{return content;};
        trigger->setVisible(show&&content.intersects(trigger->bounds()));trigger->setEnabled(show&&preferenceRowEnabled(item));searchVisual(*trigger,searchUnmatched);
        if(auto entry=dynamic_cast<PixelEntry*>(field)){Pixel value;if(pickerParseRgbaHex(unicodeText(entry->text()),value))trigger->swatch=value;}
        if(!show)color->close();field->setVisible(false);continue;
      }
      field->setBounds(rect);field->setEnabled(show && preferenceRowEnabled(item));

      if(auto button=dynamic_cast<PixelButton*>(field))button->paletteViewport=[content]{return content;};

      if(auto entry=dynamic_cast<PixelEntry*>(field))entry->paletteViewport=[content]{return content;};

      field->setVisible(show && content.intersects(rect));

    }

    for(std::size_t i=0;i<preferenceSizeRows_.size();++i){auto row=preferenceSizeRows_[i];const bool active=show&&preferenceSection_==10&&i<preferenceSizeDraft_.size();const int y=content.y+(preferenceSizeRowsY_+int(i)*(textControlHeight+preferenceOptionGap))*uiScale-preferenceContentPixels_;const int half=std::max(16*uiScale,(content.w-34*uiScale)/2);row.width->setBounds({content.x+2*uiScale,y,half,textControlHeight*uiScale});row.height->setBounds({row.width->bounds().x2()+2*uiScale,y,half,textControlHeight*uiScale});row.remove->setBounds({row.height->bounds().x2()+2*uiScale,y,20*uiScale,textControlHeight*uiScale});for(auto field:{static_cast<ui::Widget*>(row.width),static_cast<ui::Widget*>(row.height),static_cast<ui::Widget*>(row.remove)}){field->setVisible(active&&content.intersects(field->bounds()));field->setEnabled(active);}row.width->paletteViewport=[content]{return content;};row.height->paletteViewport=[content]{return content;};row.remove->paletteViewport=[content]{return content;};row.remove->setEnabled(active&&preferenceSizeDraft_.size()>1);}

    for(std::size_t i=0;i<preferenceScaleRows_.size();++i){auto [entry,remove]=preferenceScaleRows_[i];const bool active=show&&preferenceSection_==10&&i<preferenceScaleDraft_.size();const int y=content.y+(preferenceScaleRowsY_+int(i)*(textControlHeight+preferenceOptionGap))*uiScale-preferenceContentPixels_;const auto rect=gfx::Rect(content.x+2*uiScale,y,std::max(24*uiScale,content.w-30*uiScale),textControlHeight*uiScale);entry->setBounds(rect);remove->setBounds(gfx::Rect(rect.x2()+2*uiScale,y,20*uiScale,textControlHeight*uiScale));entry->paletteViewport=[content]{return content;};remove->paletteViewport=[content]{return content;};entry->setVisible(active&&content.intersects(rect));remove->setVisible(active&&content.intersects(remove->bounds()));entry->setEnabled(active);remove->setEnabled(active&&preferenceScaleDraft_.size()>1);}

    for(std::size_t index=0;index<preferenceColorRows_.size();++index){auto [color,remove]=preferenceColorRows_[index];const bool active=show&&preferenceSection_==10&&index<runtimePreferenceDraft_.layerDisplayColors.size();const int y=content.y+(preferenceColorRowsY_+int(index)*(textControlHeight+preferenceOptionGap))*uiScale-preferenceContentPixels_;const auto rect=gfx::Rect(content.x+2*uiScale,y,std::max(24*uiScale,content.w-30*uiScale),textControlHeight*uiScale);color->setBounds(rect);remove->setBounds({rect.x2()+2*uiScale,y,20*uiScale,textControlHeight*uiScale});color->paletteViewport=[content]{return content;};remove->paletteViewport=[content]{return content;};color->setVisible(active&&content.intersects(rect));remove->setVisible(active&&content.intersects(remove->bounds()));color->setEnabled(active);remove->setEnabled(active&&runtimePreferenceDraft_.layerDisplayColors.size()>1);}
    preferenceApply_->setVisible(show);preferenceApply_->setEnabled(show);

    if(show){keep_->caption=preferenceText(*this,U"取消");preferenceApply_->caption=preferenceText(*this,U"应用");discard_->caption=preferenceText(*this,U"确定");int x=modal.x2()-3*58-2*uiGap-6;keep_->setBounds(toDisplay(gfx::Rect(x,modalActionY(modal),58,textControlHeight)));preferenceApply_->setBounds(toDisplay(gfx::Rect(x+58+uiGap,modalActionY(modal),58,textControlHeight)));discard_->setBounds(toDisplay(gfx::Rect(x+116+2*uiGap,modalActionY(modal),58,textControlHeight)));}
    // Actual TabletInputSettings .settings-section-body owns only its test
    // canvas/telemetry/Clear. PreferenceGroup bodies have no entrance CSS.
    ui::Widget *input=nullptr,*clear=nullptr;
    for(std::size_t i=0;i<preferenceRows_.size();++i){const std::string id=preferences::catalog()[i].id;if(id=="tablet.inputTest")input=preferenceRows_[i];else if(id=="tablet.clearTest")clear=preferenceRows_[i];}
    const bool enter=show&&preferenceSection_==12&&input;
    gfx::Rect groupBounds;if(enter){groupBounds=input->bounds();if(clear)groupBounds|=clear->bounds();groupBounds&=preferenceViewport_;}
    ui_motion::EmbeddedEntranceLayer::sync(*this,enter?1:0,groupBounds,[input,clear](ui::Widget& widget){for(auto current=&widget;current;current=current->parent())if(current==input||current==clear)return true;return false;},ui_motion::tabletInputEntranceKey);

  }

bool Editor::processPreferencesWheel(ui::MouseMessage& mouse){

    if(pending_!=Pending::Preferences)return false;

    const auto modal=modalBounds(uiLogical(clientBounds()));

    const auto body=preferenceBodyBounds(modal);

    const auto nav=toDisplay(gfx::Rect(modal.x+6,modal.y+DialogLayout::bodyTop,preferenceNavWidth(*this,font_),body.h-1));
    if(auto search=preferenceSearch(this);search&&search->field->bounds().contains(mouse.position()))return false;

    const auto content=toDisplay(body);

    auto bar=nav.contains(mouse.position())?preferenceNavBar_:content.contains(mouse.position())?preferenceContentBar_:nullptr;

    if(!bar)return false;

    // Route the whole container through the same scroll model as its bar.

    // This also consumes boundary events instead of changing child inputs.

    bar->onProcessMessage(&mouse);return true;

  }

void Editor::ask(Pending action) {
    if(scriptSaving_)return;
    if(pending_==Pending::LayerOpacity)resolve(false);
    if(imageResizeTask_)return;

    if(pending_==Pending::SheetImport&&importSheetTask_)return;

    if(colorEditorPopup_&&colorEditorPopup_->isVisible())colorEditorPopup_->closeWindow(nullptr);

    if(action==Pending::New){showNewDocument();return;}

    if(action==Pending::Open){acceptOpen();return;}

    if(action==Pending::Close){
      // workspace-recording.flushTimelapseCaptures attempts every session and
      // aggregates failures; one blocked library must not strand other captures.
      const auto flushAllRecordings=[this]{
        std::u32string failures;
        for(std::size_t i=0;i<projects_.size();++i){
          if(flushTimelapse(&projectDocument(i)))continue;
          if(!failures.empty())failures+=U"\n";
          failures+=projectDocument(i).name()+U"："+status_;
        }
        if(failures.empty())return true;
        status_=std::move(failures);invalidate();return false;
      };
      const bool starting=!closingWorkspace_;
      if(starting){workspaceCloseConfirmed_.clear();closingWorkspace_=true;}
      ensureProjects();
      if(starting&&documentOpen_){
        // Resolve the active preview before switching: ordinary tab activation
        // settles its source gesture. Legacy resolves every pending operation
        // and flushes every recording before asking about dirty documents.
        if(!resolveGradientForIo()){closingWorkspace_=false;return;}
        for(std::size_t i=0;i<projects_.size();++i){
          if(projectDocument(i).gradientActive()){
            activateProject(i);
            if(!resolveGradientForIo()){closingWorkspace_=false;return;}
          }
        }
        if(!flushAllRecordings()){closingWorkspace_=false;return;}
      }
      std::size_t next=0;
      // Legacy iterates the dirty-session list without recursing over clean tabs.
      while(next<projects_.size()){
        const auto identity=projectDocument(next).identity();
        if(std::find(workspaceCloseConfirmed_.begin(),workspaceCloseConfirmed_.end(),identity)!=workspaceCloseConfirmed_.end()){++next;continue;}
        if(projectDocument(next).dirty())break;
        workspaceCloseConfirmed_.push_back(identity);++next;
      }
      if(next==projects_.size()){
        // Legacy approves the window with its sessions still alive.
        try{
          if(!flushAllRecordings()){closingWorkspace_=false;return;}
          // Legacy waits for saves again after all document choices/recordings.
          if(!backgroundSaves_.empty()||!queuedSaves_.empty()||!deferredSaveCloses_.empty()){closeAfterBackgroundSaves_=true;return;}
          if(const auto session=std::dynamic_pointer_cast<NativeSessionState>(getProperty(NativeSessionState::name)))session->mark(true);
          closeRequested();
        }catch(const std::exception& error){closingWorkspace_=false;showSaveError(error);errorTitle_=U"无法退出软件";refresh();}
        return;
      }
      activateProject(next);
    }

    if(action==Pending::CloseDocument && !documentOpen_)return;
    if(!resolveGradientForIo()){closingWorkspace_=false;return;}

    if((action==Pending::Close||action==Pending::CloseDocument)&&(backgroundSaveBusy(currentDocument().identity())||std::any_of(queuedSaves_.begin(),queuedSaves_.end(),[&](const auto& q){return q.identity==currentDocument().identity();}))){if(std::none_of(deferredSaveCloses_.begin(),deferredSaveCloses_.end(),[&](const auto& c){return c.identity==currentDocument().identity();}))deferredSaveCloses_.push_back({currentDocument().identity(),action});return;}

    currentDocument().commitFloatingPaste();if(!flushTimelapse()){closingWorkspace_=false;return;}

    if(colorPicker_) colorPicker_->finishInteraction();

    cancelStroke();

    if(!currentDocument().dirty()) { if(action==Pending::New) {showNewDocument();} else if(action==Pending::Open) acceptOpen(); else if(action==Pending::Close){continueWorkspaceClose(false);} else if(action==Pending::CloseDocument)closeDocumentTab(); refresh(); return; }

    spaceHeld_=false;updateNavigationCursor();

    pending_=action;modalGeometry_.erase(action);configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));layoutModal();layoutPalette();

    layoutDocumentTab();

    menuBar_->setEnabled(false);

    paletteActions_->setEnabled(false);

    for(auto b:commands_) b->setEnabled(false);

    for(auto b:swatches_) b->setEnabled(false);

    for(auto b:panelTabs_) b->setEnabled(false);

    paletteActions_->setEnabled(false);

    dialogClose_->setVisible(true);

    saveBeforeClose_->setVisible(true);discard_->setVisible(true); keep_->setVisible(true); keep_->requestFocus(); applyHomeVisibility();invalidate();

  }

void Editor::resolve(bool discard) {
    if(pending_==Pending::SpriteSheet)if(const auto state=sheetState(*this)){
     if(state->busy)return;
     // workspace.exportSpriteSheet commits before conflict/encoding, including
     // canceled output choices; dialog Cancel never enters this branch.
     if(discard&&state->source->floating())try{state->source->commitFloatingPaste();}
     catch(const std::exception& e){status_=unicodeText(e.what());refresh();return;}
    }
    if(pending_==Pending::SpriteSheet&&discard&&sheetValue_->isVisible())sheetValue_->commitExpression();

    if(pending_==Pending::SheetImport&&importSheetTask_)return;

    if((pending_==Pending::StaticExport||pending_==Pending::GifExport)&&framePngBusy()){if(!discard)framePngProgress_.cancel();return;}

    if(pending_==Pending::Saving)return;
    if(pending_==Pending::StaticExport||pending_==Pending::GifExport){
     if(discard)try{
      for(auto input:{exportScaleInput_,gifInputs_[0],gifInputs_[1],gifInputs_[2]})if(input->hasFocus()&&input->isVisible()&&input->isEnabled())input->commitExpression();
      // Legacy workspace.exportActive commits before path/conflict/encoding.
      // Opening or cancelling the form leaves floating paste intact.
      currentDocument().commitFloatingPaste();
     }catch(const std::exception& e){status_=unicodeText(e.what());refresh();return;}
     if(modalNumberScrub_==exportScaleInput_||std::find(std::begin(gifInputs_),std::end(gifInputs_),modalNumberScrub_)!=std::end(gifInputs_)){modalNumberScrub_=nullptr;if(hasCapture())releaseMouse();}
    }


    finishSizeDrag();

    if(pending_==Pending::ColorAdjustment&&adjustmentSpec_.kind==ColorAdjustmentKind::GradientMap&&discard&&!editingLayerAdjustment_){gmPicker_->finishInteraction();scheduleGradientMap(true);refresh();return;}

    if(pending_==Pending::AntiAlias && discard){requestAntiAliasApply();return;}

    if(pending_==Pending::Convolution && convolution_.controller.committing() && !discard)return;

    if(pending_==Pending::Convolution && discard){requestConvolutionApply(true);return;}

    const auto action=pending_;

    if((action==Pending::StaticExport||action==Pending::GifExport)&&discard)if(auto bridge=nativeExtensionBridge(*this)){bridge->capturedExportOptions=contributedExportOptions();bridge->exportTitle=utf8Text(currentDocument().name());bridge->exportRevision=currentDocument().contentRevision();bridge->exportFormCaptured=true;}
    struct ExportCaptureGuard {std::shared_ptr<NativeExtensionBridge> bridge;std::function<bool()> busy;~ExportCaptureGuard(){if(bridge&&!busy()){bridge->exportFormCaptured=false;bridge->capturedExportOptions.clear();}}} exportCaptureGuard{(action==Pending::StaticExport||action==Pending::GifExport)?nativeExtensionBridge(*this):nullptr,[this]{return framePngBusy();}};

    std::optional<Document> createdSheet;

    const bool completedSheet=action==Pending::SpriteSheet&&discard;
    const auto sheetIdentity=completedSheet?sheetDocument(*this,currentDocument()).identity():0;

    bool openExportedSheet=completedSheet&&sheetOutputFile_&&sheetOpenAfterExport_;

    const bool openExportFolder=discard&&exportOpenFolderRequested_&&(action==Pending::StaticExport||action==Pending::GifExport);

    if(action==Pending::AntiAlias){aaPicker_->finishInteraction();stopAntiAlias();for(auto c:{aaAutoButton_,aaInterior_,aaLiveButton_})c->setVisible(false);aaSource_->setVisible(false);aaOpacity_->setVisible(false);aaOpacitySlider_->setVisible(false);aaColorEntry_->setVisible(false);aaPicker_->setVisible(false);discard_->caption=U"丢弃";discard_->setEnabled(true);keep_->setEnabled(true);dialogClose_->setEnabled(true);}

    if(action==Pending::Convolution){stopConvolution();for(auto c:convolutionPresets_)c->setVisible(false);for(auto c:convolutionChannels_)c->setVisible(false);for(auto c:{convolutionTiled_,convolutionLive_,convolutionApply_})c->setVisible(false);convolutionScroll_->setVisible(false);discard_->caption=U"丢弃";discard_->setEnabled(true);keep_->setEnabled(true);dialogClose_->setEnabled(true);}

    if(action==Pending::PaletteSave)ui_motion::markActionContent(*discard_);
    if(action==Pending::Preferences){if(discard && !applyPreferences())return;closePreferencePresetEditor(*this,colorEditorPopup_.get());
      // Stopping sampling can refresh/layout the editor. Retire all popup
      // callbacks before restoring the accepted theme preview baseline.
      for(auto field:preferenceRows_)if(auto color=std::dynamic_pointer_cast<PreferenceColorEditor>(field->getProperty("moonsprite.preference-color-editor")))color->close();
      if(auto search=preferenceSearch(this))search->field->setVisible(false);discard=false;endRuntimeThemeDraft(*this);discard_->caption=U"丢弃";for(auto tab:preferenceTabs_)tab->setVisible(false);for(auto field:preferenceFields_)field->setVisible(false);for(auto field:checkerboardFields_)field->setVisible(false);for(auto field:preferenceRows_){if(auto color=std::dynamic_pointer_cast<PreferenceColorEditor>(field->getProperty("moonsprite.preference-color-editor"))){color->trigger->setVisible(false);color->close();}if(auto pad=dynamic_cast<TabletInputPad*>(field))pad->reset();field->setVisible(false);}preferenceApply_->setVisible(false);}

    if(action==Pending::ReplaceColor){if(discard&&!discard_->isEnabled())return;auto state=replaceForm(*this);for(auto& editor:state->editors)if(editor){editor->finishSampling();editor->closeWindow(nullptr);}for(auto color:state->colors)color->setVisible(false);state->direction->setVisible(false);finishReplaceSampling();cancelReplacePreview();if(discard){if(replaceScope_=="palette"){if(currentDocument().beginPaletteReplacement()){currentDocument().updatePaletteReplacement(replaceSource_,replaceDestination_,true);currentDocument().commitPaletteReplacement();}}else if(currentDocument().beginColorReplacement(replaceTargets(),replaceScope_=="selection")){currentDocument().updateColorReplacement(replaceSource_,replaceDestination_,true);([&]{const auto key=replacementHistoryKey(replaceScope_);Document::HistoryLabelScope historyLabel(currentDocument(),key?preferenceMessage(*this,key):U"替换颜色");return currentDocument().commitColorAdjustment();})();}}for(auto input:replaceInputs_)input->setVisible(false);for(auto b:replaceSample_)b->setVisible(false);for(auto b:{replaceScopeButton_,replacePreviewButton_,replaceRememberButton_})b->setVisible(false);discard_->setEnabled(true);discard_->caption=U"丢弃";discard_->icon.clear();discard_->iconWithCaption=false;keep_->caption=U"取消";discard=false;}

    if(action==Pending::BrushFolderName){if(discard){const auto draft=unicodeText(paletteInput_->text());const std::u32string name(javascriptTrim(draft));if(name.empty()){status_=preferenceMessage(*this,U"brush.folderNameRequired");refresh();return;}try{PatternBrushLibrary library(fillBrushLibraryDirectory());auto result=fillFolderRename_?library.renameFolder(fillFolderEditing_,utf8Text(name)):library.createFolder(utf8Text(name),fillFolderEditing_);fillFolder_=result.id;brushLibraryNeedsReload_=true;status_=confirmationName(preferenceMessage(*this,fillFolderRename_?U"brush.folderRenamed":U"brush.folderCreated"),unicodeText(result.name));}catch(const std::exception& e){status_=unicodeText(e.what());refresh();return;}}paletteInput_->setVisible(false);discard_->caption=U"丢弃";keep_->caption=U"取消";discard=false;}

    if(action==Pending::SheetImport){if(importSheetTask_)return;if(importSheetPreview_)importSheetPreview_->finishDraft();if(discard){beginSheetImport();return;}if(importSheetPreview_)importSheetPreview_->close();if(std::find(importSheetInputs_.begin(),importSheetInputs_.end(),modalNumberScrub_)!=importSheetInputs_.end()){modalNumberScrub_=nullptr;if(hasCapture())releaseMouse();}importSheetChoose_->setVisible(false);importSheetFit_->setVisible(false);for(auto input:importSheetInputs_)input->setVisible(false);importSheetLayout_->setVisible(false);importSheetPartial_->setVisible(false);importSheetPadding_->setVisible(false);importSheetOptions_.selectionSnapshot.reset();discard_->setEnabled(true);discard_->caption=U"丢弃";keep_->caption=U"取消";discard=false;}

    if(action==Pending::GifExport){if(discard&&!saveGifExport())return;discard_->setEnabled(true);for(auto input:gifInputs_)input->setVisible(false);for(auto b:{gifRange_,gifDirection_,gifTrim_})b->setVisible(false);discard_->caption=U"丢弃";keep_->caption=U"取消";discard=false;}

    if(action==Pending::SpriteSheet){if(discard){if(sheetOutputFile_){if(!saveSpriteSheet())return;
 if(sheetOpenAfterExport_){const auto modal=pending_;pending_=Pending::None;try{openSheetOutput_(sheetExportedPath_);}catch(const std::exception& e){pending_=modal;status_=unicodeText(e.what());refresh();return;}pending_=modal;openExportedSheet=false;}
 }else{
 const auto state=sheetState(*this);const bool resume=sheetPreviewEnabled_&&(!sheetPreviewValid_||state->wantCapture||state->work.busy());
 state->busy=true;state->work.cancel();state->snapshot.reset();state->ready.reset();state->wantCapture=false;refresh();
 try{auto result=buildSheetDocumentAsync(*state->source,sheetOptions_,sheetResultNames(*this,*state->source));createdSheet=std::move(*result);state->busy=false;}
 catch(const std::exception& e){state->busy=false;if(resume&&sheetPreviewEnabled_){sheetPreviewOptions_.reset();updateSpriteSheetPreview();}status_=sheetFailure(*this,e.what());refresh();return;}
 }}sheetPreviewTimer_.stop();if(modalNumberScrub_==sheetValue_){modalNumberScrub_=nullptr;if(hasCapture())releaseMouse();}discard_->icon.clear();discard_->iconWithCaption=false;sheetPreviewEnabled_=false;
 if(auto state=sheetState(*this)){state->work.cancel();state->snapshot.reset();state->ready.reset();state->wantCapture=false;state->closePreview();}removeProperty(SheetDialogState::key);sheetPreviewOptions_.reset();sheetPreview_->clearImage();discard_->setEnabled(true);
 for(auto b:sheetPages_)b->setVisible(false);for(auto b:sheetLayouts_)b->setVisible(false);
 for(auto b:{sheetSplitLayers_,sheetSplitLoops_,sheetFile_,sheetOpenAfter_,sheetLocation_,sheetLivePreview_})b->setVisible(false);sheetName_->setVisible(false);
 for(auto b:sheetButtons_)b->setVisible(false);sheetValue_->setVisible(false);if(sheetPreview_)sheetPreview_->setVisible(false);discard_->caption=U"丢弃";keep_->caption=U"取消";discard=false;}

    if(action==Pending::StaticExport){if(discard&&!saveStaticExport())return;exportScaleInput_->setVisible(false);exportTrimButton_->setVisible(false);exportSelectionButton_->setVisible(false);exportLayerButton_->setVisible(false);discard_->caption=U"丢弃";keep_->caption=U"取消";discard=false;}

    if(action==Pending::ImageResize){for(auto label:resizeForm(*this)->labels)label->cancelDrag();if(imageResizeTask_){if(discard)return;imageResizeTask_->cancel();imageResizeTask_.reset();imageResizeTimer_.stop();status_.clear();setImageResizeBusyControls();}else if(discard){beginImageResize();return;}for(auto input:resizeInputs_){input->setVisible(false);}resizeLock_->setVisible(false);resizeMethod_->setVisible(false);resizeDetect_->setVisible(false);discard_->caption=U"丢弃";keep_->caption=U"取消";discard=false;}

    if(action==Pending::ColorAdjustment){if(adjustmentSpec_.kind==ColorAdjustmentKind::GradientMap)gmPicker_->finishInteraction();removeProperty(AdjustmentPreviewFrame::key);if(editingLayerAdjustment_){if(discard)currentDocument().commitLayerAdjustment(adjustmentSpec_.gradientMap,layerAdjustmentEnabled_);else currentDocument().cancelLayerAdjustment();editingLayerAdjustment_=false;discard=false;}cancelGradientMapJob();if(discard){try{currentDocument().updateColorAdjustment(adjustmentSpec_,true);([&]{Document::HistoryLabelScope historyLabel(currentDocument(),historyAdjustmentLabel());return currentDocument().commitColorAdjustment();})();}catch(const std::exception& e){status_=U"颜色调整失败："+unicodeText(e.what());refresh();return;}}else if(adjustmentSpec_.kind!=ColorAdjustmentKind::GradientMap)currentDocument().cancelColorAdjustment();for(auto input:adjustmentInputs_)input->setVisible(false);adjustmentPreview_->setVisible(false);adjustmentColorize_->setVisible(false);for(auto tone:adjustmentToneButtons_)tone->setVisible(false);curveEditor_->setVisible(false);for(auto b:{curveChannelButton_,curveResetButton_,curveDeleteButton_})b->setVisible(false);discard_->caption=U"丢弃";keep_->caption=U"取消";discard=false;}

    if(action==Pending::PaletteLibrary){storedPaletteScroll_->setVisible(false);for(auto b:storedPaletteRows_)b->setVisible(false);for(auto& row:storedPaletteSwatches_)for(auto b:row)b->setVisible(false);for(auto b:storedPaletteActions_)b->setVisible(false);discard=false;}

    if(action==Pending::PaletteSave){paletteSaveName_=unicodeText(paletteInput_->text());if(discard&&!savePalettePng())return;paletteSaveNew_->setVisible(false);paletteSaveCurrent_->setVisible(false);paletteInput_->setVisible(false);for(auto b:paletteSavePreview_)b->setVisible(false);discard_->caption=U"丢弃";keep_->caption=U"取消";discard=false;}

    if(action==Pending::PaletteExtract){if(discard && !applyPaletteExtraction())return;paletteInput_->setVisible(false);extractNameInput_->setVisible(false);for(auto* mode:extractModeButtons_)mode->setVisible(false);discard_->caption=U"丢弃";keep_->caption=U"取消";discard=false;}

    if(action==Pending::LoopSection){if(discard && !commitLoopEditor())return;for(auto input:loopInputs_){input->setVisible(false);}loopDirection_->setVisible(false);loopRepeat_->setVisible(false);loopDraft_.reset();discard_->caption=U"丢弃";keep_->caption=U"取消";discard=false;}

    if(action==Pending::OnionValue){previewOnionValue();saveOnionSettings();paletteInput_->setVisible(false);paletteInput_->suffix.clear();discard=false;}

    if(action==Pending::FrameDuration){static_cast<FrameDurationPaletteEntry*>(paletteInput_)->durationMode=false;paletteInput_->numericSteppers=false;paletteInput_->numericStep=1;paletteInput_->numericMinimum=0;paletteInput_->numericMaximum=100;paletteInput_->numericValue={};paletteInput_->wheel={};currentDocument().commitFrameDuration();paletteInput_->setVisible(false);paletteInput_->suffix.clear();discard=false;}

    if(action==Pending::LayerOpacity){flushLayerPropertyPreview(*this);if(auto scope=std::dynamic_pointer_cast<LayerPropertyTitleState>(getProperty("moonsprite.layer-property-title"));scope&&scope->cumulative)scope->cumulative->setVisible(false);if(colorEditorPopup_&&colorEditorPopup_->isVisible())colorEditorPopup_->closeWindow(nullptr);currentDocument().commitLayerOpacity();for(auto field:layerPresetColors_)field->setVisible(false);layerDescription_->setVisible(false);layerDisplayColor_->setVisible(false);layerNoColor_->setVisible(false);layerOpacityRange_->setVisible(false);layerBlendMode_->setVisible(false);paletteInput_->setVisible(false);discard=false;}

    if(action==Pending::PaletteName || action==Pending::ColorRole) {

      if(action==Pending::PaletteName && discard) currentDocument().renamePaletteColor(renameId_,unicodeText(paletteInput_->text()));

      if(action==Pending::ColorRole) commitPaletteHex();

      pending_=Pending::None;paletteInput_->setVisible(false);discard_->caption=U"丢弃";keep_->caption=U"取消";

      discard=false;

    }

    pending_=Pending::None;

    if(action==Pending::StaticExport||action==Pending::GifExport){exportOpenFolderRequested_=false;if(exportOpenFolderButton_)exportOpenFolderButton_->setVisible(false);}

    menuBar_->setEnabled(true);

    dialogClose_->setVisible(false);saveBeforeClose_->setVisible(false);

    discard_->setVisible(false); keep_->setVisible(false);

    for(auto b:commands_) b->setEnabled(true);

    for(auto b:swatches_) b->setEnabled(true);

    for(auto b:panelTabs_) b->setEnabled(true);

    if(discard) { if(action==Pending::New) {showNewDocument();} else if(action==Pending::Open) acceptOpen(); else if(action==Pending::Close){continueWorkspaceClose(true);} else if(action==Pending::CloseDocument)closeDocumentTab(); }

    if((action==Pending::Close||action==Pending::CloseDocument)&&!discard){closingWorkspace_=false;closeAfterBackgroundSaves_=false;}

    if(action==Pending::Open&&!discard)importAfterOpen_=false;

    openCandidate_.reset();candidateRecovery_=false;keep_->caption=U"取消";

    requestFocus(); refresh();

    if(openExportFolder)finishExportFolder(exportedDirectory_);

    if(createdSheet){addProject(std::move(*createdSheet));status_=sheetCountMessage(*this,"workspace.spriteSheet.created");invalidate();}

    if(openExportedSheet&&!sheetExportedPath_.empty()){try{openSheetOutput_(sheetExportedPath_);}catch(const std::exception& e){status_=unicodeText(e.what());invalidate();return;}}

    if(completedSheet){if(sheetOutputFile_)publishNativeExport(*this,sheetIdentity,"png-sprite-sheet");playExportSuccessSound();}

  }

std::u32string Editor::modalHint() const {

    switch(pending_) {

      case Pending::Preferences:return U"";

      case Pending::LayerOpacity:return U"拖动预览，关闭后应用";

      case Pending::FrameDuration:return U"1–60000 ms，修改预览，关闭保存";

      case Pending::PaletteExtract:return U"扫描线顺序 · 非透明RGBA · 数量1–4096";

      case Pending::BrushFolderName:return preferenceMessage(const_cast<Editor&>(*this),U"brush.folderName");

      case Pending::PaletteName:return U"编辑名称，确定后应用";

      case Pending::ColorRole:return U"HEX：6 或 8 位；回车 / 关闭提交";

      case Pending::OnionValue:return onionField_<2?U"0–8 帧":onionField_<4?U"0–100%":U"HEX：6 或 8 位";

      case Pending::LoopSection:return U"";

      case Pending::OpenError:return U"当前内容保持不变";

      default:return U"保存成功后继续；取消保留当前内容";

    }

  }

int Editor::paletteSaveDialogWidth()const{auto& owner=const_cast<Editor&>(*this);int width=280;for(auto key:{"palette.saveTitle","palette.saveAsNew","palette.savePng"})width=std::max(width,font_.measure(extractionText(owner,key))+40);return width;}

int Editor::modalPreferredWidth() const {
    if(pending_==Pending::LoopSection)return loopMetrics(*this,font_,int(currentDocument().timeline().state().frames.size())).width;
    if(pending_==Pending::Saving)return SaveFeedbackText(const_cast<Editor&>(*this),font_,false).width;
    if(pending_==Pending::New||pending_==Pending::Open||pending_==Pending::Close||pending_==Pending::CloseDocument){auto& owner=const_cast<Editor&>(*this);int width=12+2*uiGap;for(auto key:{U"common.cancel",U"app.discard",U"common.save"})width+=std::max(66,font_.measure(preferenceMessage(owner,key))+16);return std::max({220,width,std::min(260,font_.measure(preferenceMessage(owner,U"workspace.unsaved.detail"))+12),font_.measure(preferenceMessage(owner,U"workspace.unsaved.title"))+36});}

    if(pending_==Pending::BrushFolderName)return std::max(300,font_.measure(preferenceMessage(const_cast<Editor&>(*this),fillFolderRename_?U"brush.renameFolder":U"brush.createFolder"))+36);

    if(pending_==Pending::LayerOpacity){int width=180;for(auto key:{"layers.name","layers.blendMode","layers.opacity","layers.displayColor"})width=std::max(width,font_.measure(preferenceMessage(const_cast<Editor&>(*this),unicodeText(key)))+16);width=std::max(width,font_.measure(layerNoColor_->caption)+40);return width;}
    if(pending_==Pending::SpriteSheet){auto& owner=const_cast<Editor&>(*this);int width=340,segment=0;for(auto key:{"spriteSheet.layout.horizontal","spriteSheet.layout.vertical","spriteSheet.layout.rows","spriteSheet.layout.columns"})segment=std::max(segment,font_.measure(exportText(owner,key))+16);width=std::max(width,segment*4+12);width=std::max(width,2*(std::max(font_.measure(exportText(owner,"spriteSheet.mergeDuplicates")),font_.measure(exportText(owner,"spriteSheet.ignoreEmpty")))+30)+14);width=std::max(width,std::max(font_.measure(exportText(owner,"spriteSheet.layers.selected")),font_.measure(exportText(owner,"spriteSheet.frames.selected")))+std::max(font_.measure(exportText(owner,"spriteSheet.layers.split")),font_.measure(exportText(owner,"spriteSheet.frames.splitLoops")))+70);width=std::max(width,font_.measure(exportText(owner,"spriteSheet.output.openAfterExport"))+42);width=std::max(width,font_.measure(exportText(owner,"spriteSheet.preview"))+std::max(font_.measure(exportText(owner,"spriteSheet.action.export")),font_.measure(exportText(owner,"spriteSheet.action.create")))+font_.measure(exportText(owner,"common.cancel"))+88);return width;}
    if(pending_==Pending::SheetImport)return sheetImportSide(const_cast<Editor&>(*this),font_)+238;
    if(pending_==Pending::PaletteName)return std::max(320,font_.measure(extractionText(const_cast<Editor&>(*this),"palette.name"))+36);
    if(pending_==Pending::PaletteExtract)return extractionWidth(const_cast<Editor&>(*this),font_);
    if(pending_==Pending::PaletteLibrary){auto& owner=const_cast<Editor&>(*this);int width=2*DialogLayout::inset;for(auto key:{"palette.openUserFolder","palette.import","palette.refresh"})width+=font_.measure(extractionText(owner,key))+27+DialogLayout::gap;return std::max(280,width-DialogLayout::gap);}
    if(pending_==Pending::ImageResize)return resizeMinimumWidth(*this,font_);
    if(pending_==Pending::ReplaceColor)return 288;
    if(pending_==Pending::PaletteSave)return paletteSaveDialogWidth();

    if(pending_==Pending::StaticExport||pending_==Pending::GifExport){
      auto& owner=const_cast<Editor&>(*this);auto text=[&](const char* key){return exportText(owner,key);};
      const bool animated=pending_==Pending::GifExport;
      const char* format=exportProjectFormat_?(exportProjectFormat_==10?"saveAs.format.moonsprite":exportProjectFormat_==7?"app.export.psd":exportProjectFormat_==8?"app.export.ase":"app.export.aseprite"):
        (animated?frameJpeg_:staticJpeg_)?"app.export.jpegWhite":animated&&!framePngMode_?(gifWebp_?"app.export.webp":"app.export.gif"):
        (animated?frameSvg_:staticSvg_)?"app.export.svg":(animated?frameIco_:staticIco_)?nullptr:(animated?frameBmp_:staticBmp_)?nullptr:
        (animated?framePngAutomatic_:exportOptions_.automatic)?"app.export.pngAuto":"app.export.pngRgba";
      const int formatWidth=format?font_.measure(text(format))+24:86;
      const int footer=std::max(48,font_.measure(text("common.cancel"))+12)+std::max(48,font_.measure(text("app.menu.file.export"))+12)+font_.measure(text("app.export.exportAndOpenFolder"))+12+16;
      return std::max({220,footer,formatWidth+86});
    }



    if(pending_==Pending::ColorAdjustment)return adjustmentSpec_.kind==ColorAdjustmentKind::GradientMap?260:adjustmentSpec_.kind==ColorAdjustmentKind::Curves?240:220;

    if(pending_==Pending::AntiAlias)return std::max(248,font_.measure(U"自动取色")+font_.measure(U"画布颜色")+font_.measure(U"色板颜色")+60);

    if(pending_==Pending::Convolution)return 248;

    if(pending_==Pending::Preferences)return 310;

    const bool simple=pending_==Pending::LayerOpacity||pending_==Pending::FrameDuration||pending_==Pending::PaletteName||pending_==Pending::ColorRole||pending_==Pending::OnionValue||pending_==Pending::BrushFolderName;

    const bool confirmation=pending_==Pending::New||pending_==Pending::Open||pending_==Pending::Close||pending_==Pending::CloseDocument;

    // Legacy ModalShell: fit content first, then clamp to the available viewport.

    const int contentMinimum=simple?78:confirmation?3*66+2*uiGap+12:240;

    return std::max({contentMinimum,font_.measure(modalHint())+12,

      pending_==Pending::OpenError?font_.measure(errorTitle_)+25:0});

  }

std::vector<std::u32string> Editor::modalErrorLines(int width) const {

    std::vector<std::u32string> lines;std::u32string line;int advance=0;

    auto content=openError_;if(pending_==Pending::New||pending_==Pending::Open||pending_==Pending::Close||pending_==Pending::CloseDocument){auto& owner=const_cast<Editor&>(*this);content=confirmationName(preferenceMessage(owner,U"workspace.unsaved.message"),currentDocument().name())+U"\n"+preferenceMessage(owner,U"workspace.unsaved.detail");}
    for(char32_t c:content) {

      if(c==U'\r')continue;

      const int glyph=font_.measure(std::u32string(1,c));

      if(c==U'\n' || (!line.empty() && advance+glyph>width)) {

        lines.push_back(line);line.clear();advance=0;

      }

      if(c!=U'\n'){line+=c;advance+=glyph;}

    }

    lines.push_back(line);return lines;

  }

int Editor::modalErrorVisibleLines(gfx::Rect modal) const {return std::max(1,(modal.h-59)/12);}

int Editor::compactModalPreferredHeight() const {if(pending_==Pending::PaletteLibrary)return 260;if(pending_==Pending::StaticExport||pending_==Pending::GifExport)return exportScaleY()+174+contributedExportHeight();if(pending_==Pending::ColorAdjustment&&adjustmentSpec_.kind==ColorAdjustmentKind::GradientMap)return DialogLayout::fit(322);if(pending_==Pending::AntiAlias)return DialogLayout::fit((antiAlias_.controller.automatic&&antiAlias_.controller.options.colorSource==0?101:75)+20);if(pending_==Pending::Convolution)return 190;if(pending_==Pending::Preferences)return 260;return pending_==Pending::LayerOpacity?204:pending_==Pending::SheetImport?205:pending_==Pending::GifExport?170:pending_==Pending::SpriteSheet?205:pending_==Pending::StaticExport?142:pending_==Pending::ReplaceColor?131:pending_==Pending::BrushFolderName?75:pending_==Pending::ImageResize?164:pending_==Pending::ColorAdjustment?(adjustmentSpec_.kind==ColorAdjustmentKind::Curves?297:adjustmentSpec_.kind==ColorAdjustmentKind::ColorBalance?253:adjustmentSpec_.kind==ColorAdjustmentKind::HueSaturation?227:163):pending_==Pending::PaletteSave?152:pending_==Pending::PaletteExtract?136:pending_==Pending::LoopSection?LoopFormLayout::height:pending_==Pending::OpenError?99:pending_==Pending::PaletteName || pending_==Pending::ColorRole || pending_==Pending::LayerOpacity || pending_==Pending::FrameDuration || pending_==Pending::OnionValue?75:67;}

int Editor::modalPreferredHeight() const {
    if(pending_==Pending::New||pending_==Pending::Open||pending_==Pending::Close||pending_==Pending::CloseDocument)return DialogLayout::bodyTop+int(modalErrorLines(modalPreferredWidth()-12).size())*12+DialogLayout::group+textControlHeight+DialogLayout::inset;
    if(pending_==Pending::BrushFolderName){const auto hint=preferenceMessage(const_cast<Editor&>(*this),fillFolderRename_?U"brush.folderRenameHint":U"brush.folderNameHint");const int lines=int(preferenceLines(font_,hint,modalPreferredWidth()-12).size())+(status_.empty()?0:int(preferenceLines(font_,status_,modalPreferredWidth()-12).size())+1);return DialogLayout::fit(DialogLayout::field()+textControlHeight+4+lines*12);}
    if(pending_==Pending::SpriteSheet)return DialogLayout::fit(195);

    if(pending_==Pending::Saving)return std::max(SaveFeedbackText(const_cast<Editor&>(*this),font_,false).height,SaveFeedbackText(const_cast<Editor&>(*this),font_,true).height);
    if(pending_==Pending::StaticExport||pending_==Pending::GifExport){int bottom=exportScaleY()+130+(exportPresetFeedback_.empty()?0:16);if(framePngBusy())bottom=std::max(bottom,exportScaleY()+156);return DialogLayout::fit(bottom+contributedExportHeight());}
    if(pending_==Pending::ColorAdjustment&&adjustmentSpec_.kind==ColorAdjustmentKind::Curves)return DialogLayout::fit(285);
if(pending_==Pending::ColorAdjustment && adjustmentSpec_.kind!=ColorAdjustmentKind::Curves && adjustmentSpec_.kind!=ColorAdjustmentKind::GradientMap){const bool hsl=adjustmentSpec_.kind==ColorAdjustmentKind::HueSaturation,balance=adjustmentSpec_.kind==ColorAdjustmentKind::ColorBalance;const int top=DialogLayout::bodyTop+(balance?26:0),count=(hsl||balance)?3:2;return DialogLayout::fit(top+count*DialogLayout::fieldStep+((hsl||balance)?22:0)+textControlHeight);}
    if(pending_==Pending::LayerOpacity)return DialogLayout::fit(173+groupPropertyExtra(*this,font_,modalPreferredWidth()));
    if(pending_==Pending::LoopSection)return DialogLayout::fit(LoopFormLayout::summary+loopMetrics(*this,font_,int(currentDocument().timeline().state().frames.size())).summaryRows*(UiSpacing::labelHeight+DialogLayout::gap));
    if(pending_==Pending::ReplaceColor)return DialogLayout::fit(replaceRememberY+textControlHeight);
    if(pending_==Pending::PaletteSave){
      const int available=display()?display()->bounds().w/uiScale-2*uiGap:paletteSaveDialogWidth();
      const int width=std::min(paletteSaveDialogWidth(),std::max(240,available));
      return const_cast<Editor*>(this)->paletteSaveFooter({0,0,width,0},false);
    }
    if(pending_==Pending::PaletteExtract)return PaletteExtractionLayout::height;
    if(pending_==Pending::SheetImport)return sheetImportFormHeight(const_cast<Editor&>(*this),font_)+(importSheetPaddingEnabled_?38:0);
    if(pending_==Pending::ImageResize)return DialogLayout::fit(resizeMethodY+textControlHeight);
    if(pending_==Pending::PaletteName||pending_==Pending::ColorRole||pending_==Pending::FrameDuration||pending_==Pending::OnionValue||pending_==Pending::BrushFolderName)return DialogLayout::fit(DialogLayout::field()+textControlHeight);
    return compactModalPreferredHeight()+6;}

gfx::Size Editor::modalMinimumSize() const {
    const bool confirmation=pending_==Pending::New||pending_==Pending::Open||pending_==Pending::Close||pending_==Pending::CloseDocument;
    int width=confirmation?modalPreferredWidth():std::min(240,modalPreferredWidth()),height=modalPreferredHeight();
    if(pending_==Pending::Saving)width=modalPreferredWidth();
    if(pending_==Pending::LayerOpacity)width=std::max(140,modalPreferredWidth()-20);
    if(pending_==Pending::SpriteSheet)width=modalPreferredWidth();
    if(pending_==Pending::ReplaceColor)width=std::max(232,2*font_.measure(U"记住颜色")+68);
    if(pending_==Pending::ImageResize)width=resizeMinimumWidth(*this,font_);
    if(pending_==Pending::StaticExport||pending_==Pending::GifExport)width=modalPreferredWidth();
    else if(pending_==Pending::Preferences){width=310;height=190;}
    else if(pending_==Pending::PaletteLibrary){width=modalPreferredWidth();height=260;}
    else if(pending_==Pending::PaletteExtract)width=modalPreferredWidth();
    else if(pending_==Pending::PaletteSave){
      width=std::min(240,paletteSaveDialogWidth());
      height=const_cast<Editor*>(this)->paletteSaveFooter({0,0,paletteSaveDialogWidth(),0},false);
    }
    else if(pending_==Pending::AntiAlias)width=std::max(260,std::max(86,font_.measure(aaLiveButton_->caption)+36)+2*66+2*DialogLayout::gap+2*DialogLayout::inset);
    else if(pending_==Pending::Convolution)width=248;
    else if(pending_==Pending::OpenError){width=214;height=99;}
    else if(pending_==Pending::SheetImport){width=modalPreferredWidth();height=modalPreferredHeight();}
    else if(pending_==Pending::LoopSection)width=loopMetrics(*this,font_,int(currentDocument().timeline().state().frames.size())).width;
    else if(pending_==Pending::BrushFolderName)width=modalPreferredWidth();
    else if(pending_==Pending::PaletteName && renameId_!=EmptyPaletteSlot)width=modalPreferredWidth();
    return {width,height};
  }

gfx::Rect Editor::modalBounds(gfx::Rect rc) const {

    const auto saved=modalGeometry_.find(pending_);
    if(saved!=modalGeometry_.end()&&pending_!=Pending::Saving){
      auto rect=saved->second;
      if(rc.w>2*uiGap&&rc.h>2*uiGap){
        if(sizeDrag_==SizeDrag::ModalMove)return rect;
        const auto floor=modalMinimumSize();
        rect.w=std::max(floor.w,rect.w);
        const int minHeight=pending_==Pending::PaletteSave?
          const_cast<Editor*>(this)->paletteSaveFooter(rect,false):floor.h;
        rect.h=std::max(minHeight,rect.h);
        ui::limit_with_workarea({rc.x+uiGap,rc.y+uiGap,rc.w-2*uiGap,rc.h-2*uiGap},rect);
      }
      return rect;
    }

    const auto floor=modalMinimumSize();
    const int h=modalPreferredHeight();
    const int width=std::min(std::max(modalPreferredWidth(),floor.w),std::max(240,rc.w-2*uiGap));

    const bool confirmation=pending_==Pending::New||pending_==Pending::Open||pending_==Pending::Close||pending_==Pending::CloseDocument;
    const int preferredHeight=(pending_==Pending::OpenError)?

      std::max(h,std::min(59+int(modalErrorLines(width-20).size())*12,std::max(h,rc.h*3/4))):pending_==Pending::Preferences?280:h;

    const bool right=pending_==Pending::ImageResize||pending_==Pending::ReplaceColor||pending_==Pending::ColorAdjustment||pending_==Pending::Convolution||pending_==Pending::AntiAlias;
    const auto stage=uiLogical(canvasViewport().offset(-bounds().origin()));
    auto rect=initialDialogBounds(rc,stage,{width,preferredHeight},right,12);
    if(pending_==Pending::Saving){rect={stage.x+(stage.w-width)/2,stage.y+UiSpacing::related,width,preferredHeight};}

    if(rc.w<=2*uiGap || rc.h<=2*uiGap)return rect;

    rect.w=std::max(floor.w,rect.w);rect.h=std::max(floor.h,rect.h);

    // Direct MIT Aseprite reuse, in the parent display's logical coordinates.

    ui::limit_with_workarea(gfx::Rect(rc.x+uiGap,rc.y+uiGap,rc.w-2*uiGap,rc.h-2*uiGap),rect);

    return rect;

  }

Editor::SizeDrag Editor::sizeHandleAt(gfx::Point point) const {

    if(pending_!=Pending::None) {

      const auto modal=dialogDisplayBounds();

      if(panelResizeEdges(modal,point))return SizeDrag::Modal;

      if(dialogClose_ && dialogClose_->isVisible() && dialogClose_->bounds().contains(point))return SizeDrag::None;

      if(modal.contains(point) && point.y<modal.y+FloatingColumnChrome::headerHeight*uiScale)return SizeDrag::ModalMove;

      return SizeDrag::None;

    }

    if(docking_.custom)return SizeDrag::None;
    const auto rc=uiLogical(clientBounds());const auto l=workspaceLayout(rc);

    if(palettePanelOpen_ && colorPickerOpen_ && toDisplay(gfx::Rect(rc.x+l.rightX,rc.y+l.split-uiGap,l.right,2*uiGap)).contains(point))return SizeDrag::ColorSplit;

    if((palettePanelOpen_ || colorPickerOpen_) && toDisplay(gfx::Rect(rc.x+l.rightX+l.right-1,rc.y+l.tabY,uiGap+2,l.bottom-l.tabY)).contains(point))return SizeDrag::DockWidth;

    if(layersPanelOpen_ && toDisplay(gfx::Rect(rc.x+l.workX,rc.y+l.layerTop-uiGap,l.workW,2*uiGap)).contains(point))return SizeDrag::Timeline;

    return SizeDrag::None;

  }

void Editor::finishSizeDrag() {

    flushSizeGeometry();

    if(sizeDrag_==SizeDrag::None)return;

    if(hasCapture())releaseMouse();sizeDrag_=SizeDrag::None;sizeDragEdges_=0;

    if(pending_==Pending::None)saveWorkspaceSizes();
    updateNavigationCursor();

  }

void Editor::flushSizeGeometry() {

    sizeTimer_.stop();if(!pendingSizePointer_)return;

    const auto point=*pendingSizePointer_;pendingSizePointer_.reset();

    if(sizeDrag_==SizeDrag::None || !hasCapture())return;

    const gfx::Point delta((point.x-sizeDragMouse_.x)/uiScale,(point.y-sizeDragMouse_.y)/uiScale);

    const auto rc=uiLogical(clientBounds());

    if(sizeDrag_==SizeDrag::Modal||sizeDrag_==SizeDrag::ModalMove){

      const gfx::Rect viewport(rc.x+uiGap,rc.y+uiGap,rc.w-2*uiGap,rc.h-2*uiGap);
      const auto oldModal=modalSurface_&&modalSurface_->isVisible()
        ?uiLogical(gfx::Rect(modalSurface_->bounds()).offset(-bounds().origin()))
        :modalBounds(rc);
      auto modal=sizeDragBounds_;

      if(sizeDrag_==SizeDrag::Modal){
        const auto minimum=modalMinimumSize();
        const auto candidate=resizedPanel(modal,delta,sizeDragEdges_,viewport,minimum);
        modal=pending_==Pending::PaletteSave?
          resizedPanel(modal,delta,sizeDragEdges_,viewport,{minimum.w,paletteSaveFooter(candidate,false)}):candidate;
      }

      else {modal.offset(delta);ui::limit_with_workarea(viewport,modal);}

      if(modal==oldModal)return;

      const bool moving=sizeDrag_==SizeDrag::ModalMove&&modal.size()==oldModal.size();
      const auto oldFrame=toDisplay(oldModal);
      const auto frame=toDisplay(modal);
      const auto movement=frame.origin()-oldFrame.origin();
      const bool hosted=modalSurface_&&modalSurface_->isVisible()&&
        modalSurface_->bounds()==oldFrame&&!ui_motion::EmbeddedEntranceLayer::active(*this);
      const bool translate=moving&&hosted&&!std::getenv("MOONSPRITE_EMBEDDED_GEOMETRY_REFERENCE")&&
        !(pending_==Pending::Preferences&&std::getenv("MOONSPRITE_PREFERENCE_GEOMETRY_REFERENCE"));

      ++sizeLayoutUpdates_;
      if(translate){
        gfx::Region before;
        modalSurface_->getDrawableRegion(before,ui::Widget::kCutTopWindowsAndUseChildArea);
        SurfaceTranslation translation(display(),before);
        translation.exclude(dialogFrameUnderlay(skin_,oldFrame,before));
        translation.exclude(getUpdateRegion());
        const auto isDialogWidget=[&](ui::Widget* child){
          return !child->hasFlags(ui::HIDDEN)&&(child==modalSurface_||modalControl(child));
        };
        for(auto* child:children())if(isDialogWidget(child)){
          translation.excludeDirty(*child);
          const auto offsetViewport=[&](auto& callback){
            if(callback){const auto clip=callback().offset(movement);callback=[clip]{return clip;};}
          };
          if(auto* button=dynamic_cast<PixelButton*>(child))offsetViewport(button->paletteViewport);
          if(auto* entry=dynamic_cast<PixelEntry*>(child))offsetViewport(entry->paletteViewport);
          if(auto* pad=dynamic_cast<TabletInputPad*>(child))offsetViewport(pad->viewport);
          if(auto* panel=dynamic_cast<ExtensionPreferences*>(child))panel->translateViewport(movement);
          if(auto it=scrollViewports_.find(child);it!=scrollViewports_.end())it->second.offset(movement);
          child->offsetWidgets(movement.x,movement.y);
        }
        preferenceViewport_.offset(movement);
        exportScaleViewport_.offset(movement);
        modalGeometry_[pending_]=modal;
        gfx::Region after;
        modalSurface_->getDrawableRegion(after,ui::Widget::kCutTopWindowsAndUseChildArea);
        auto damage=translation.repaint(after,movement);
        auto exposed=before;
        exposed-=after;
        damage|=exposed;
        moveEmbeddedDialogBackdrop(*this,frame);
        invalidateRegion(damage);
      }else{
        modalGeometry_[pending_]=modal;
        modal=modalBounds(rc);
        const auto fitted=toDisplay(modal);
        const auto coverage=oldFrame.createUnion(fitted);
        {
          const ScopedGeometryDamage damage(coverage);
          layoutModal();
          if(!hosted)raiseDockWidgets();
          else{
            if(modalSurface_->bounds()!=fitted)modalSurface_->setBounds(fitted);
            moveEmbeddedDialogBackdrop(*this,fitted);
          }
        }
        gfx::Region damage(oldFrame);
        damage|=gfx::Region(fitted);
        invalidateRegion(damage);
      }
      return;

    }

    const auto oldWidth=dockWidth_,oldHeight=timelineHeight_;const auto oldShare=paletteShare_;

    const auto pinnedOrigin=currentView().rotation.forward({currentView().canvas.x,currentView().canvas.y},canvasRotationPivot());
    const auto l=workspaceLayout(rc);

    if(sizeDrag_==SizeDrag::DockWidth)dockWidth_=std::clamp(sizeDragValue_+delta.x,116,std::max(116,rc.w-Layout::edge-l.rightX-uiGap-160));

    else if(sizeDrag_==SizeDrag::ColorSplit)paletteShare_=double(std::clamp(sizeDragValue_+delta.y,70,std::max(70,l.bottom-l.top-100)))/std::max(1,l.bottom-l.top);

    else if(sizeDrag_==SizeDrag::Timeline)timelineHeight_=std::clamp(sizeDragValue_-delta.y,65,std::max(65,l.bottom-l.top-100));

    if(oldWidth==dockWidth_ && oldHeight==timelineHeight_ && oldShare==paletteShare_)return;

    ++sizeLayoutUpdates_;

    if(sizeDrag_!=SizeDrag::ColorSplit){const auto restored=currentView().rotation.inverse(pinnedOrigin,canvasRotationPivot());currentView().canvas.x=restored.x;currentView().canvas.y=restored.y;}

    // Resize only affected controls in the coalesced frame. A dock-width

    // change also moves the canvas property row; keep its widgets and labels

    // in this same geometry update without a full-editor refresh.

    const auto damage=toDisplay(sizeDrag_==SizeDrag::ColorSplit
      ?gfx::Rect(rc.x+l.rightX,rc.y+l.top,l.right,l.bottom-l.top)
      :gfx::Rect(rc.x+(sizeDrag_==SizeDrag::Timeline?l.workX:l.rightX),rc.y+l.tabY,
                 rc.w-(sizeDrag_==SizeDrag::Timeline?l.workX:l.rightX),l.bottom-l.tabY));
    {
      const ScopedGeometryDamage deferDamage(damage);
      if(sizeDrag_!=SizeDrag::Timeline)layoutPalette();
      if(sizeDrag_==SizeDrag::DockWidth){layoutPanelTabs();layoutToolOptions();}
      else if(sizeDrag_==SizeDrag::ColorSplit)layoutPanelTabs(1);
      else if(sizeDrag_==SizeDrag::Timeline)layoutPanelTabs(2);
      if(sizeDrag_!=SizeDrag::ColorSplit)layoutLayers();
    }

    raiseDockWidgets();layoutCanvasScrollBars();

    invalidateRect(damage);

  }

bool Editor::processSizeDrag(ui::Message* msg) {
    if(advancedActive()&&pending_==Pending::None&&sizeDrag_==SizeDrag::None)return false;

    if(sizeDrag_!=SizeDrag::None && !hasCapture())finishSizeDrag();

    if(sizeDrag_!=SizeDrag::None) {

      if(msg->type()==ui::kMouseUpMessage) {pendingSizePointer_=static_cast<ui::MouseMessage*>(msg)->position();finishSizeDrag();return true;}

      if((selectionDragging_ || floatingDragging_) && (msg->type()==ui::kKeyDownMessage || msg->type()==ui::kKeyUpMessage)){const auto key=static_cast<ui::KeyMessage*>(msg);if(key->scancode()>=ui::kKeyLShift && key->scancode()<=ui::kKeyCommand){ui::MouseMessage move(ui::kMouseMoveMessage,os::PointerType::Mouse,selectionRight_?ui::kButtonRight:ui::kButtonLeft,key->modifiers(),selectionPointerPosition_);selectionSyntheticMove_=true;onProcessMessage(&move);selectionSyntheticMove_=false;return true;}}

    if(msg->type()==ui::kMouseLeaveMessage){selectionBrushPointer_.reset();invalidateRect(canvasViewport());}

    if(msg->type()==ui::kFocusLeaveMessage) {const auto next=static_cast<ui::FocusMessage*>(msg)->newFocus();if(!next || (next!=this && !next->hasAncestor(this)))finishSizeDrag();return false;}

      if(msg->type()==ui::kKeyDownMessage && static_cast<ui::KeyMessage*>(msg)->scancode()==ui::kKeyEsc) {finishSizeDrag();return true;}

      if(msg->type()==ui::kMouseMoveMessage) {

        pendingSizePointer_=static_cast<ui::MouseMessage*>(msg)->position();

        if(!sizeTimer_.isRunning())sizeTimer_.start();return true;

      }

    }

    if(msg->type()!=ui::kMouseDownMessage || (pending_==Pending::None && (currentDocument().active() || navigation_.pan_.active)))return false;

    const auto mouse=static_cast<ui::MouseMessage*>(msg);if(!mouse->left())return false;

    const auto handle=sizeHandleAt(mouse->position());if(handle==SizeDrag::None)return false;

    sizeDrag_=handle;sizeDragMouse_=mouse->position();const auto rc=uiLogical(clientBounds());const auto l=workspaceLayout(rc);

    if(handle==SizeDrag::Modal || handle==SizeDrag::ModalMove){sizeDragBounds_=modalBounds(rc);sizeDragEdges_=panelResizeEdges(toDisplay(sizeDragBounds_),sizeDragMouse_);}

    else sizeDragValue_=handle==SizeDrag::DockWidth?l.right:handle==SizeDrag::ColorSplit?l.split-l.top:l.bottom-l.layerTop;

    captureMouse();
    if(hasCapture())setProperty(std::make_shared<ui::Property>("moonsprite.geometry-capture"));
    updateNavigationCursor();
    return true;

  }

int Editor::modalActionY(const gfx::Rect& modal) const {return modal.y+DialogLayout::footer(modal.h);}

void Editor::layoutModal() {const auto rc=uiLogical(clientBounds());
    const bool confirmation=pending_==Pending::New||pending_==Pending::Open||pending_==Pending::Close||pending_==Pending::CloseDocument;
    const auto keepAt=std::find(children().begin(),children().end(),keep_),discardAt=std::find(children().begin(),children().end(),discard_);
    if(confirmation&&keepAt>discardAt)moveChildTo(keep_,discard_);else if(!confirmation&&discardAt>keepAt)moveChildTo(discard_,keep_);
    if(confirmation){saveBeforeClose_->caption=preferenceMessage(*this,U"common.save");discard_->caption=preferenceMessage(*this,U"app.discard");keep_->caption=preferenceMessage(*this,U"common.cancel");discard_->icon.clear();discard_->iconWithCaption=false;}
    if(pending_==Pending::OpenError)keep_->caption=preferenceMessage(*this,U"common.ok");

    const auto modal=modalBounds(rc);

    if(pending_==Pending::Preferences&&(sizeDrag_==SizeDrag::Modal||sizeDrag_==SizeDrag::ModalMove)&&!std::getenv("MOONSPRITE_PREFERENCE_GEOMETRY_REFERENCE")){
      FloatingColumnChrome::layoutHeaderButton(dialogClose_,toDisplay(modal));
      layoutPreferences(modal);return;
    }

    // The final preferences pass below also places its action buttons after
    // generic modal layout. No intervening modal layout reads its geometry.
    if(smoke_ && _wgetenv(L"MOONSPRITE_DUPLICATE_PREFERENCES_REFERENCE"))layoutPreferences(modal);

    const auto scrollContent=confirmation?confirmationName(preferenceMessage(*this,U"workspace.unsaved.message"),currentDocument().name())+preferenceMessage(*this,U"workspace.unsaved.detail"):openError_;if(modalErrorContent_!=scrollContent){modalErrorContent_=scrollContent;modalErrorScroll_=errorScrollPixels_=0;}

    const int errorPage=modalErrorVisibleLines(modal)*12*uiScale,errorTotal=int(modalErrorLines(modal.w-(confirmation?12:20)).size())*12*uiScale;

    errorScrollPixels_=std::clamp(errorScrollPixels_,0,std::max(0,errorTotal-errorPage));modalErrorScroll_=errorScrollPixels_/(12*uiScale);

    if(errorScrollBar_){errorScrollBar_->setDockBounds(toDisplay(gfx::Rect(modal.x2()-13,modal.y+32,7,errorPage/uiScale)));errorScrollBar_->configure(errorTotal,errorPage,errorScrollPixels_);errorScrollBar_->wheelStep=36*uiScale;errorScrollBar_->setVisible((pending_==Pending::OpenError||confirmation) && errorTotal>errorPage);errorScrollBar_->setEnabled(pending_==Pending::OpenError||confirmation);}

    const int actionY=modalActionY(modal);

    FloatingColumnChrome::layoutHeaderButton(dialogClose_,toDisplay(modal));



    const bool two=confirmation || pending_==Pending::PaletteSave || pending_==Pending::AntiAlias || pending_==Pending::Convolution || pending_==Pending::SheetImport || pending_==Pending::GifExport || pending_==Pending::SpriteSheet || pending_==Pending::StaticExport || pending_==Pending::ReplaceColor || pending_==Pending::BrushFolderName || pending_==Pending::ImageResize || pending_==Pending::ColorAdjustment || pending_==Pending::PaletteExtract || pending_==Pending::LoopSection || (pending_==Pending::PaletteName && renameId_!=EmptyPaletteSlot);

    const int doneWidth=std::max(66,font_.measure(discard_->caption)+16),cancelWidth=std::max(66,font_.measure(keep_->caption)+16);
    int right=modal.x2()-DialogLayout::inset;
    if(confirmation){const int saveWidth=std::max(66,font_.measure(saveBeforeClose_->caption)+16);saveBeforeClose_->setBounds(toDisplay({right-saveWidth,actionY,saveWidth,textControlHeight}));right-=saveWidth+DialogLayout::gap;discard_->setBounds(toDisplay({right-doneWidth,actionY,doneWidth,textControlHeight}));right-=doneWidth+DialogLayout::gap;}
    else if(two){discard_->setBounds(toDisplay({right-doneWidth,actionY,doneWidth,textControlHeight}));right-=doneWidth+DialogLayout::gap;}
    keep_->setBounds(toDisplay({right-cancelWidth,actionY,cancelWidth,textControlHeight}));

    if(exportOpenFolderButton_){const bool show=pending_==Pending::StaticExport||pending_==Pending::GifExport;exportOpenFolderButton_->setVisible(show);exportOpenFolderButton_->setEnabled(!framePngBusy());if(show){const int done=std::max(66,font_.measure(discard_->caption)+16),cancel=std::max(66,font_.measure(keep_->caption)+16),folder=std::max(120,font_.measure(exportOpenFolderButton_->caption)+16),right=modal.x2()-DialogLayout::inset;discard_->setBounds(toDisplay({right-done,actionY,done,textControlHeight}));exportOpenFolderButton_->setBounds(toDisplay({right-done-DialogLayout::gap-folder,actionY,folder,textControlHeight}));keep_->setBounds(toDisplay({right-done-2*DialogLayout::gap-folder-cancel,actionY,cancel,textControlHeight}));}}

    if(layerOpacityRange_)layerOpacityRange_->setBounds(toDisplay(gfx::Rect(modal.x+6,modal.y+DialogLayout::field(),modal.w-12,textControlHeight)));

    if(layerDescription_){const int extra=groupPropertyExtra(*this,font_,modal.w);const bool visible=pending_==Pending::LayerOpacity;layerDescription_->setVisible(false);layerDisplayColor_->setVisible(visible);const int side=textControlHeight;layerNoColor_->setBounds(toDisplay({modal.x+6,modal.y+153+extra,side,side}));layerNoColor_->caption.clear();layerNoColor_->colorRole=true;layerNoColor_->setProperty(std::make_shared<ui::Property>("moonsprite.color-swatch-only"));layerNoColor_->swatch=0;layerNoColor_->paletteDisplayName.clear();layerDisplayColor_->setBounds(toDisplay({modal.x+6,modal.y+153+extra,modal.w-12,side}));layerNoColor_->setVisible(false);layerDisplayColor_->caption.clear();layerDisplayColor_->removeProperty("moonsprite.color-role-caption");layerDisplayColor_->removeProperty("moonsprite.color-swatch-only");layerDisplayColor_->paletteDisplayName.clear();}

    if(auto scope=std::dynamic_pointer_cast<LayerPropertyTitleState>(getProperty("moonsprite.layer-property-title"));scope&&scope->cumulative){scope->cumulative->setVisible(pending_==Pending::LayerOpacity&&scope->allGroups);if(scope->cumulative->isVisible())scope->cumulative->setBounds(toDisplay({modal.x+6,modal.y+141,modal.w-12,textControlHeight}));}
    layoutLayerPresetColors(modal);
    if(layerBlendMode_){layerBlendMode_->setVisible(pending_==Pending::LayerOpacity);layerBlendMode_->setProperty(std::make_shared<ui::Property>("moonsprite.dialog-control-background"));layerBlendMode_->setTransparent(false);layerBlendMode_->setBounds(toDisplay(gfx::Rect(modal.x+6,modal.y+115,modal.w-12,textControlHeight)));}

    if(pending_==Pending::LayerOpacity){
      layerOpacityRange_->setProperty(std::make_shared<ui::Property>("moonsprite.dialog-control-background"));
      layerOpacityRange_->setTransparent(false);
      layerOpacityRange_->setBounds(toDisplay(gfx::Rect(modal.x+6,modal.y+77,modal.w-12,textControlHeight)));
    }

    if(loopDirection_){const bool show=pending_==Pending::LoopSection;const int half=(modal.w-18)/2,labelWidth=show?loopMetrics(*this,font_,int(currentDocument().timeline().state().frames.size())).label:44;loopInputs_[0]->setBounds(toDisplay({modal.x+6+labelWidth,modal.y+DialogLayout::bodyTop,modal.w-12-labelWidth,textControlHeight}));for(int i=1;i<4;++i){auto number=static_cast<LoopNumberEntry*>(loopInputs_[i]);auto scrub=number->scrubLabel();scrub->setVisible(show&&(i!=3||loopFinite_));if(i<3){const int x=modal.x+6+(i-1)*(half+6);scrub->setBounds(toDisplay({x,modal.y+LoopFormLayout::rangeLabel,half,10}));number->setBounds(toDisplay({x,modal.y+LoopFormLayout::rangeField,half,textControlHeight}));}else{number->setBounds(toDisplay({modal.x+6+labelWidth,modal.y+LoopFormLayout::repeat,modal.w-12-labelWidth,textControlHeight}));scrub->setBounds(toDisplay({modal.x+6,modal.y+LoopFormLayout::repeat,0,0}));}}loopDirection_->setBounds(toDisplay({modal.x+6+labelWidth,modal.y+LoopFormLayout::direction,modal.w-12-labelWidth,textControlHeight}));loopRepeat_->setBounds(toDisplay({modal.x+6,modal.y+LoopFormLayout::repeat,labelWidth-2,textControlHeight}));if(show){const int doneWidth=std::max(57,font_.measure(discard_->caption)+16),cancelWidth=std::max(55,font_.measure(keep_->caption)+16);discard_->setBounds(toDisplay({modal.x2()-6-doneWidth,actionY,doneWidth,textControlHeight}));keep_->setBounds(toDisplay({modal.x2()-6-doneWidth-2-cancelWidth,actionY,cancelWidth,textControlHeight}));}}


    if(paletteInput_){
      paletteInput_->setTransparent(pending_!=Pending::LayerOpacity);
      if(pending_==Pending::LayerOpacity)paletteInput_->setProperty(std::make_shared<ui::Property>("moonsprite.dialog-control-background"));
      paletteInput_->setBounds(toDisplay(gfx::Rect(modal.x+6,modal.y+DialogLayout::field(),modal.w-12,textControlHeight)));
    }

    if(replaceScopeButton_){const bool show=pending_==Pending::ReplaceColor;if(show)updateReplaceUi();auto state=replaceForm(*this);const int inset=DialogLayout::inset,gap=DialogLayout::gap,arrow=UiSpacing::iconSize,half=(modal.w-2*inset-arrow-2*DialogLayout::group)/2;for(int i=0;i<2;++i){const int x=modal.x+inset+i*(half+arrow+2*DialogLayout::group);replaceInputs_[i]->setVisible(false);state->colors[i]->setVisible(show);state->colors[i]->setBounds(toDisplay({x,modal.y+replaceColorFields,half-textControlHeight-gap,textControlHeight}));replaceSample_[i]->setVisible(show);replaceSample_[i]->setBounds(toDisplay({x+half-textControlHeight,modal.y+replaceColorFields,textControlHeight,textControlHeight}));}state->direction->setVisible(show);state->direction->setBounds(toDisplay({modal.x+inset+half+DialogLayout::group,modal.y+replaceColorFields+(textControlHeight-arrow)/2,arrow,arrow}));replaceScopeButton_->setVisible(show);replaceScopeButton_->setBounds(toDisplay({modal.x+inset+22,modal.y+replaceRangeField,modal.w-2*inset-22,textControlHeight}));replacePreviewButton_->setVisible(show);replaceRememberButton_->setVisible(show);const int toggleGap=DialogLayout::gap,toggleWidth=(modal.w-2*inset-toggleGap)/2;replacePreviewButton_->setBounds(toDisplay({modal.x+inset,modal.y+replacePreviewY,toggleWidth,textControlHeight}));replaceRememberButton_->setBounds(toDisplay({modal.x+inset+toggleWidth+toggleGap,modal.y+replaceRememberY,toggleWidth,textControlHeight}));if(show){const int cancelWidth=font_.measure(keep_->caption)+12,replaceWidth=font_.measure(discard_->caption)+(discard_->icon.empty()?12:29);discard_->setBounds(toDisplay({modal.x2()-inset-replaceWidth,actionY,replaceWidth,textControlHeight}));keep_->setBounds(toDisplay({modal.x2()-inset-replaceWidth-gap-cancelWidth,actionY,cancelWidth,textControlHeight}));}}


    layoutSheetImport(modal);

    if(gifRange_){bool show=pending_==Pending::GifExport;gifInputs_[0]->setVisible(show);gifInputs_[0]->setBounds(toDisplay(gfx::Rect(modal.x+70,modal.y+DialogLayout::bodyTop,modal.w-76,textControlHeight)));for(int i=1;i<3;++i){gifInputs_[i]->setVisible(show && gifExplicitRange_);gifInputs_[i]->setBounds(toDisplay(gfx::Rect(modal.x+(i==1?6:modal.w/2),modal.y+71,modal.w/2-10,textControlHeight)));}gifRange_->setVisible(show);gifRange_->caption=gifExplicitRange_?U"指定帧范围":gifOptions_.loopSectionId.empty()?U"全部帧":U"循环段";gifRange_->setBounds(toDisplay(gfx::Rect(modal.x+6,modal.y+48,modal.w-12,textControlHeight)));const char32_t* names[]{U"正向",U"反向",U"正向往返",U"反向往返"};gifDirection_->caption=names[int(gifOptions_.direction)];gifDirection_->setVisible(show);gifDirection_->setBounds(toDisplay(gfx::Rect(modal.x+6,modal.y+94,modal.w-12,textControlHeight)));gifTrim_->setVisible(show);gifTrim_->icon=gifOptions_.trim?"check":"checkboxUnchecked";gifTrim_->setBounds(toDisplay(gfx::Rect(modal.x+6,modal.y+117,110,textControlHeight)));if(show&&(framePngMode_||animationLayerJob_||scriptExporting_)){const bool ready=!framePngBusy();for(auto input:gifInputs_)input->setEnabled(ready);for(auto b:{gifRange_,gifDirection_,gifTrim_})b->setEnabled(ready);discard_->setEnabled(ready);keep_->setEnabled(true);dialogClose_->setEnabled(true);}else if(show){for(auto input:gifInputs_)input->setEnabled(true);for(auto b:{gifRange_,gifDirection_,gifTrim_})b->setEnabled(true);}}

    if(exportFormatButton_){const bool show=pending_==Pending::StaticExport||pending_==Pending::GifExport;exportFormatButton_->setVisible(show);exportFormatButton_->caption=exportProjectFormat_?(exportProjectFormat_==7?U"PSD":exportProjectFormat_==8?U"ASE":exportProjectFormat_==9?U"ASEPRITE":U"MoonSprite"):pending_==Pending::GifExport?(framePngMode_?(frameJpeg_?U"JPEG":frameSvg_?U"SVG":frameIco_?U"ICO":frameBmp_?U"BMP":framePngAutomatic_?U"PNG 自动":U"PNG RGBA"):(gifWebp_?U"WebP":U"GIF")):(staticJpeg_?U"JPEG":staticSvg_?U"SVG":staticIco_?U"ICO":staticBmp_?U"BMP":exportOptions_.automatic?U"PNG 自动":U"PNG RGBA");exportFormatButton_->setEnabled(!framePngBusy());exportFormatButton_->setBounds(toDisplay(gfx::Rect(modal.x2()-80,modal.y+3,62,textControlHeight)));}

    if(sheetValue_)layoutSpriteSheet(modal);

    if(exportScaleInput_){const bool show=pending_==Pending::StaticExport;exportScaleInput_->setVisible(show);exportScaleInput_->setBounds(toDisplay(gfx::Rect(modal.x+70,modal.y+DialogLayout::bodyTop,modal.w-76,textControlHeight)));exportTrimButton_->setVisible(show);exportSelectionButton_->setVisible(show);exportSelectionButton_->setEnabled(currentDocument().selection().has_value());exportTrimButton_->caption=exportOptions_.trimCommon?U"统一修剪":exportOptions_.trim?U"独立修剪":U"不修剪";exportTrimButton_->icon=(exportOptions_.trim||exportOptions_.trimCommon)?"check":"checkboxUnchecked";exportSelectionButton_->icon=exportOptions_.selection?"check":"checkboxUnchecked";exportTrimButton_->setBounds(toDisplay(gfx::Rect(modal.x+6,modal.y+50,110,textControlHeight)));exportSelectionButton_->setBounds(toDisplay(gfx::Rect(modal.x+6,modal.y+73,110,textControlHeight)));exportLayerButton_->setVisible(show);exportLayerButton_->caption=exportOptions_.layerId.empty()?U"目标：整幅文档":U"目标：图层 "+currentDocument().timeline().state().layers[currentDocument().timeline().layerIndex(exportOptions_.layerId)].name;exportLayerButton_->setBounds(toDisplay(gfx::Rect(modal.x+124,modal.y+73,modal.w-130,textControlHeight)));}

    layoutExportForm(modal);

    if(resizeMethod_){setImageResizeBusyControls();const bool show=pending_==Pending::ImageResize;const int gap=DialogLayout::gap,inset=DialogLayout::inset,half=(modal.w-2*inset-gap)/2;auto state=resizeForm(*this);for(int i=0;i<4;++i){const int x=modal.x+inset+(i%2)*(half+gap),y=modal.y+(i<2?resizePixelField:resizePercentField);resizeInputs_[i]->setVisible(show);resizeInputs_[i]->setBounds(toDisplay({x,y,half,textControlHeight}));state->labels[i]->setVisible(show);state->labels[i]->setBounds(toDisplay({x,modal.y+(i<2?resizePixelLabel:resizePercentLabel),half,UiSpacing::labelHeight}));}resizeLock_->setVisible(show);resizeMethod_->setVisible(show);resizeDetect_->setVisible(show);resizeDetect_->setBounds(toDisplay({modal.x+inset,modal.y+resizeDetectY,modal.w-2*inset,textControlHeight}));resizeLock_->setBounds(toDisplay({modal.x+modal.w-inset-15,modal.y+resizePixelTitle,15,15}));resizeMethod_->setBounds(toDisplay({modal.x+inset,modal.y+resizeMethodY,modal.w-2*inset,textControlHeight}));if(show){const int doneWidth=std::max(66,font_.measure(discard_->caption)+16),cancelWidth=std::max(66,font_.measure(keep_->caption)+16);discard_->setBounds(toDisplay({modal.x2()-inset-doneWidth,actionY,doneWidth,textControlHeight}));keep_->setBounds(toDisplay({modal.x2()-inset-doneWidth-gap-cancelWidth,actionY,cancelWidth,textControlHeight}));}}

    if(aaPicker_)layoutAntiAlias(modal);

    if(convolutionScroll_)layoutConvolution(modal);

    if(curveEditor_){
      const bool show=pending_==Pending::ColorAdjustment&&adjustmentSpec_.kind==ColorAdjustmentKind::Curves;
      curveEditor_->setVisible(show);curveChannelButton_->setVisible(false);
      const int left=modal.x+DialogLayout::inset,width=modal.w-2*DialogLayout::inset,top=modal.y+DialogLayout::bodyTop;
      if(auto tabs=curveChannelTabs(*this))for(int i=0;i<4;++i){auto tab=tabs->buttons[i];tab->setVisible(show);tab->active=i==curveChannel_;const int x=i*(width-1)/4,end=(i+1)*(width-1)/4;tab->setBounds(toDisplay({left+x,top,end-x+1,textControlHeight}));}
      const int plotTop=top+textControlHeight+DialogLayout::group,plotSize=std::min(width,160);
      curveEditor_->setBounds(toDisplay({left+(width-plotSize)/2,plotTop,plotSize,plotSize}));
      const int valuesTop=plotTop+plotSize+uiGap;
      curveResetButton_->setVisible(show);curveDeleteButton_->setVisible(show);
      curveResetButton_->setBounds(toDisplay({left,valuesTop+textControlHeight+uiGap,(width-uiGap)/2,textControlHeight}));
      curveDeleteButton_->setBounds(toDisplay({left+(width-uiGap)/2+uiGap,valuesTop+textControlHeight+uiGap,width-(width-uiGap)/2-uiGap,textControlHeight}));
      if(show){for(int i=0;i<3;++i){adjustmentInputs_[i]->setVisible(i<2);adjustmentInputs_[i]->setBounds(toDisplay({left+12+i*(width/2),valuesTop,width/2-14,textControlHeight}));}adjustmentPreview_->setVisible(true);adjustmentPreview_->setBounds(toDisplay({left,valuesTop+2*(textControlHeight+uiGap)+DialogLayout::group,90,textControlHeight}));adjustmentColorize_->setVisible(false);for(auto tone:adjustmentToneButtons_)tone->setVisible(false);}
    }

    const bool basicAdjustment=pending_==Pending::ColorAdjustment && adjustmentSpec_.kind!=ColorAdjustmentKind::Curves && adjustmentSpec_.kind!=ColorAdjustmentKind::GradientMap;

    for(auto slider:adjustmentSliders_)slider->setVisible(basicAdjustment);

    if(adjustmentPreview_ && adjustmentSpec_.kind!=ColorAdjustmentKind::Curves){

      const bool show=basicAdjustment,hsl=adjustmentSpec_.kind==ColorAdjustmentKind::HueSaturation,balance=adjustmentSpec_.kind==ColorAdjustmentKind::ColorBalance;

      const int count=(hsl||balance)?3:2,top=balance?DialogLayout::bodyTop+textControlHeight+DialogLayout::group:DialogLayout::bodyTop,w=modal.w-12;

      for(int i=0;i<3;++i){const bool row=show&&i<count;adjustmentInputs_[i]->setVisible(row);adjustmentSliders_[i]->setVisible(row);

        const auto slider=adjustmentSliders_[i];const int width=std::max(adjustmentInputs_[i]->widthForValue(unicodeText(std::to_string(slider->minimum))),adjustmentInputs_[i]->widthForValue(unicodeText(std::to_string(slider->maximum))));adjustmentInputs_[i]->setFixedContentWidth(width);

        slider->setBounds(toDisplay({modal.x+6,modal.y+top+12+i*DialogLayout::fieldStep,w-width-2,textControlHeight}));

        adjustmentInputs_[i]->setBounds(toDisplay({modal.x+6+w-width,modal.y+top+12+i*DialogLayout::fieldStep,width,textControlHeight}));}

      for(int i=0;i<3;++i){auto tone=adjustmentToneButtons_[i];tone->setVisible(show&&balance);const int left=i*(w-1)/3,right=(i+1)*(w-1)/3;tone->setBounds(toDisplay({modal.x+6+left,modal.y+DialogLayout::bodyTop,right-left+1,textControlHeight}));}

      const int options=top+count*DialogLayout::fieldStep;

      adjustmentColorize_->setVisible(show&&(hsl||balance));adjustmentColorize_->setBounds(toDisplay({modal.x+6,modal.y+options,w,textControlHeight}));

      adjustmentPreview_->setVisible(show);adjustmentPreview_->setBounds(toDisplay({modal.x+6,modal.y+options+((hsl||balance)?22:0),w,textControlHeight}));

    }

    if(gmPicker_)layoutGradientMap(modal);

    if(pending_==Pending::ColorAdjustment){

      discard_->setBounds(toDisplay({modal.x2()-72,actionY,66,textControlHeight}));

      keep_->setBounds(toDisplay({modal.x2()-140,actionY,66,textControlHeight}));

    }

    if(pending_==Pending::PaletteSave){
      const auto& colors=paletteSaveSnapshot_;
      const int count=int(std::min(colors.size(),paletteSavePreview_.size()));
      const auto body=DialogLayout::body(modal);
      const PaletteSavePreviewLayout preview(body.w,count);
      for(int i=0;i<int(paletteSavePreview_.size());++i){
        auto* swatch=paletteSavePreview_[i];
        swatch->setVisible(i<count);
        if(i<count){
          swatch->swatch=colors[i];
          swatch->setBounds(toDisplay(preview.cell(i).offset(body.x,modal.y)));
        }
      }
      discard_->setEnabled(count>0);
    }

    if(pending_==Pending::PaletteName){discard_->caption=extractionText(*this,"common.save");keep_->caption=extractionText(*this,"common.cancel");const int done=std::max(66,font_.measure(discard_->caption)+16),cancel=std::max(66,font_.measure(keep_->caption)+16);discard_->setBounds(toDisplay({modal.x2()-6-done,actionY,done,textControlHeight}));keep_->setBounds(toDisplay({modal.x2()-8-done-cancel,actionY,cancel,textControlHeight}));}
    layoutStoredPaletteControls(modal);

    const bool extracting=pending_==Pending::PaletteExtract;
    extractNameInput_->setVisible(extracting&&extractMode_==0);
    for(auto* mode:extractModeButtons_)mode->setVisible(extracting);
    if(extracting){
      const auto body=DialogLayout::body(modal);
      const int shared=UiSpacing::sharedBorder;
      for(int i=0;i<int(extractModeButtons_.size());++i){
        auto* mode=extractModeButtons_[i];
        const int x=body.x+(body.w-shared)*i/3;
        const int right=body.x+(body.w-shared)*(i+1)/3+shared;
        mode->caption=extractionModeText(*this,i);
        mode->active=extractMode_==i;
        mode->setBounds(toDisplay({x,modal.y+DialogLayout::field(),right-x,textControlHeight}));
        if(layerTooltips_){
          const auto hint=utf8Text(extractionHint(*this,i));
          if(layerTooltips_->getTooltipFor(mode)!=hint){
            layerTooltips_->removeTooltipFor(mode);
            layerTooltips_->addTooltipFor(mode,hint);
          }
        }
      }
      const int fieldY=modal.y+PaletteExtractionLayout::fieldY;
      const int limit=PaletteExtractionLayout::limitWidth(*this,font_);
      const int nameX=body.x+limit+DialogLayout::gap;
      paletteInput_->setBounds(toDisplay({body.x,fieldY,limit,textControlHeight}));
      if(extractMode_==0)extractNameInput_->setBounds(toDisplay({nameX,fieldY,body.x2()-nameX,textControlHeight}));
      discard_->caption=extractionText(*this,"palette.extractColors");
      keep_->caption=extractionText(*this,"common.cancel");
      const int done=font_.measure(discard_->caption)+16;
      const int cancel=std::max(66,font_.measure(keep_->caption)+16);
      discard_->setBounds(toDisplay({body.x2()-done,actionY,done,textControlHeight}));
      keep_->setBounds(toDisplay({body.x2()-done-DialogLayout::gap-cancel,actionY,cancel,textControlHeight}));
    }


    layoutPreferences(modal);

  }

namespace {
    struct OverflowState final:ui::Property {
      std::vector<PixelMenuItem*> entries;
      PixelMenuItem* more=nullptr;
      bool layoutQueued=false;
      gfx::Rect queuedBar;
      OverflowState():ui::Property("moonsprite.top-menu-overflow"){}
    };
}
namespace {
bool submenuDetached(ui::MenuItem* item){if(item->hasSubmenuOpened())return false;auto submenu=item->getSubmenu();if(!submenu)return true;if(submenu->parent())return false;for(auto child:submenu->children())if(auto row=dynamic_cast<ui::MenuItem*>(child);row&&!submenuDetached(row))return false;return true;}
}
bool restoreTopMenuEntries(ui::Menu* menu){
 auto state=std::dynamic_pointer_cast<OverflowState>(menu->getProperty("moonsprite.top-menu-overflow"));if(!state){for(auto child:menu->children())if(auto item=dynamic_cast<PixelMenuItem*>(child);item&&!submenuDetached(item))return false;return true;}if(state->layoutQueued)return false;
 for(auto item:state->entries)if(!submenuDetached(item))return false;if(state->more&&!submenuDetached(state->more))return false;
 for(auto item:state->entries){if(item->parent())item->parent()->removeChild(item);menu->addChild(item);}
 if(state->more){
 // Extension menu reconciliation restores the top bar through this path too.
 // Match layoutTopMenu's ordinary removal: no translated raw item may survive
 // its widget, or the next language refresh writes into freed caption storage.
 for(auto owner=static_cast<ui::Widget*>(menu);owner;owner=owner->parent())if(auto language=std::dynamic_pointer_cast<MenuLanguageState>(owner->getProperty("moonsprite.menu-language")))for(auto it=language->items.begin();it!=language->items.end();)if(it->second.widget==state->more)it=language->items.erase(it);else ++it;
 if(state->more->parent())state->more->parent()->removeChild(state->more);delete state->more;state->more=nullptr;}menu->removeProperty("moonsprite.top-menu-overflow");return true;
}
void Editor::layoutTopMenu(gfx::Rect bar) {
    if(workspaceMenuButton_)workspaceMenuButton_->setVisible(false); // Workspace lives in the right action group.


    if(!menuBar_)return;auto menu=menuBar_->getMenu();

    auto state=std::dynamic_pointer_cast<OverflowState>(menu->getProperty("moonsprite.top-menu-overflow"));
    if(!state){state=std::make_shared<OverflowState>();for(auto child:menu->children())if(auto entry=dynamic_cast<PixelMenuItem*>(child))state->entries.push_back(entry);menu->setProperty(state);}
    const auto& entries=state->entries;
    auto originalBar=bar;
    if(state->layoutQueued){state->queuedBar=originalBar;return;}
    // Aseprite closes popup windows through queued messages. Reparent only
    // after those messages have detached their MenuBox from the old owner.
    bool opened=state->more && state->more->hasSubmenuOpened();
    for(auto entry:entries)opened=opened || entry->hasSubmenuOpened();
    if(opened && menuBar_->bounds()==bar)return;
    if(opened){
      menuBar_->cancelMenuLoop();
      state->layoutQueued=true;state->queuedBar=originalBar;
      auto callback=new ui::CallbackMessage([this,state]{state->layoutQueued=false;layoutTopMenu(state->queuedBar);});
      callback->setRecipient(this);manager()->enqueueMessage(callback);
      return;
    }
    // Measure top-level metrics without moving popup rows into the bar.
    // Reuse the existing objects whenever the overflow boundary is unchanged.
    // All top-level entries share the same skin padding. Measure each label
    // once per layout, then vary only that shared padding while finding a fit.
    // Keep this local so caption, scale and skin changes need no cache invalidation.
    std::vector<int> widths; widths.reserve(entries.size());
    int baseWidth=menu->border().width()+menuBar_->border().width()+std::max(0,int(entries.size())-1)*menu->childSpacing();
    for(auto entry:entries){const int width=entry->topMenuSizeHint(0).w;widths.push_back(width);baseWidth+=width;}
    int reduction=0;
    auto paddingDelta=[&]{return entries.empty()?0:widths.front()-entries.front()->topMenuSizeHint(reduction).w;};
    auto required=[&]{
      const int width=baseWidth-int(entries.size())*paddingDelta();
      if(smoke_){int reference=menu->border().width()+menuBar_->border().width()+std::max(0,int(entries.size())-1)*menu->childSpacing();for(auto entry:entries)reference+=entry->topMenuSizeHint(reduction).w;if(width!=reference)throw std::runtime_error("Top menu shared padding measurement mismatch");}
      return width;
    };
    int previous=required();
    for(reduction=1;previous>bar.w && reduction<=32;++reduction){
      const int width=required();if(width==previous)break;previous=width;
    }
    // Match the last measured reduction (including the unsqueezed fit case).
    if(previous<=bar.w)reduction=std::max(0,reduction-1);
    reduction=std::min(reduction,32);
    for(auto entry:entries)entry->barInsetReduction=reduction;
    std::size_t keep=entries.size();
    if(required()>bar.w){
      if(!state->more){state->more=new PixelMenuItem(font_,skin_,menuLanguageCaption(*this,assets_,runtimePreferences_.index("general.language.Select"),"more",U"更多"));registerMenuLanguage(*this,*state->more,"more",U"更多");state->more->menuMarks=&toolIcons_;state->more->setSubmenu(new PixelMenu(skin_));}
      const int gap=menu->childSpacing();
      int width=menu->border().width()+menuBar_->border().width()+state->more->topMenuSizeHint(0).w;
      const int delta=paddingDelta();
      for(keep=0;keep<entries.size();++keep){const int next=widths[keep]-delta+gap;if(width+next>bar.w)break;width+=next;}
    }
    const std::size_t current=state->more && state->more->parent()==menu?menu->children().size()-1:entries.size();
    if(current!=keep){
      // Preserve order on both sides by moving only the changed suffix.
      auto submenu=state->more->getSubmenu();
      if(keep<current){
        for(std::size_t i=current;i>keep;--i){auto entry=entries[i-1];menu->removeChild(entry);submenu->insertChild(0,entry);}
      }else{
        if(state->more->parent()==menu)menu->removeChild(state->more);
        for(std::size_t i=current;i<keep;++i){auto entry=entries[i];submenu->removeChild(entry);menu->addChild(entry);}
      }
    }
    if(keep<entries.size()){
      if(state->more->parent()!=menu)menu->addChild(state->more);
    }else if(state->more){
      if(state->more->parent()==menu)menu->removeChild(state->more);
      menuLanguageState(*this)->items.erase("more");
      delete state->more;state->more=nullptr;
    }

    menuBar_->setBounds(bar);

    // Center the actual menu rows, rather than only their taller container.

    for(auto child:menu->children()){auto r=child->bounds();r.y=bar.y+(bar.h-r.h)/2;if(child->bounds()!=r)child->setBounds(r);}

  }

void Editor::paintScrollbarCorner(ui::Graphics& g,gfx::Rect physicalViewport) {
    if(!ui_motion::entranceLayers.empty()){
    const auto name=std::string("moonsprite.ui-pane-entrance.")+std::to_string(currentDocument().identity());const auto group=ui_motion::EmbeddedEntranceLayer::find(*this,name.c_str());
    if(group&&group->uiLayer()&&g.display()==display()&&g.getInternalSurface()!=group->surface().get()){
      bool canonical=g.getInternalSurface()==display()->backLayer()->surface().get();for(const auto& [key,plane]:ui_motion::compositionPlanes)if(plane.display==display()&&(plane.raw.get()==g.getInternalSurface()||plane.flattened.get()==g.getInternalSurface()))canonical=true;
      if(canonical){const auto r=uiLogical(gfx::Rect(physicalViewport).offset(-bounds().origin()));ui_motion::EmbeddedEntranceLayer::paintContent(*this,name.c_str(),g,{r.x2(),r.y2(),7,7},[&](ui::Graphics& target){paintScrollbarCorner(target,physicalViewport);});return;}
    }

    }
    const auto r=uiLogical(physicalViewport.offset(-bounds().origin()));

    // Reuse sheet track black and panel fill; both paired bars share this cap.

    skin_.draw(g,"scrollbar.horizontal.track",gfx::Rect(r.x2(),r.y2(),7,7));

    skin_.draw(g,"timeline.row",gfx::Rect(r.x2(),r.y2()+1,6,5));

  }

void Editor::paintPanelBackdrops(ui::Graphics& g,bool includeFloating) {
    if(ui_motion::EmbeddedEntranceLayer::partitionColumns(*this,g,[this,includeFloating](ui::Graphics& target){paintPanelBackdrops(target,includeFloating);},true,skin_["background"]))return;
    InteractionScope backdropScope(15,"panel-backdrops");

    // Separate bounded, opt-in backdrop phases without expanding hot-path
    // profiling state shared by every editor translation unit.
    struct BackdropProfile {
      struct Entry {std::uint64_t calls=0;double ms=0;};
      std::array<Entry,8> entries{};std::filesystem::path path;
      BackdropProfile(){if(const auto value=_wgetenv(L"MOONSPRITE_INTERACTION_PROFILE")){path=value;path+=L".backdrops.tsv";}}
      ~BackdropProfile(){if(path.empty())return;try{std::ofstream out(path);out<<"phase\tcalls\ttotal_ms\n";const char* names[]{"base-fill","workspace","palette","pickers","history","instances","timeline","panel-skin"};for(int i=0;i<8;++i)out<<names[i]<<'\t'<<entries[i].calls<<'\t'<<entries[i].ms<<'\n';}catch(...){}}
    };
    static BackdropProfile profile;
    struct Phase {
      BackdropProfile::Entry* entry=nullptr;std::chrono::steady_clock::time_point start;
      explicit Phase(int index){if(!profile.path.empty()){entry=&profile.entries[index];start=std::chrono::steady_clock::now();}}
      ~Phase(){if(entry){++entry->calls;entry->ms+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();}}
    };
    UiPaintScale scale(g);const auto rc=uiLogical(clientBounds());
    if(advancedActive()){g.fillRect(skin_["background"],rc);if(advancedMode_==1)g.fillRect(skin_["panel"],gfx::Rect(0,0,rc.w,Layout::optionsHeight+Layout::gap));return;}

    {Phase phase(0);g.fillRect(skin_["background"],rc);paintWorkLayer(g,rc);}

    // A control wholly inside one column needs only that column's backdrop.
    // Keep outer corners on the general path: their alpha can expose a column
    // or document pane underneath. Shared borders/content remain unchanged.
    const auto headerDamage=g.getClipBounds();
    for(int id=0;id<panels::columnCount;++id){
      if(!columnShown(id)||(columnFloating(id)&&!includeFloating))continue;
      const auto frame=columnFrame(id);
      auto interior=uiPhysical(frame);interior.shrink(2*uiScale);
      if(!interior.contains(headerDamage))continue;
      bool overlaps=false;
      for(int other=0;other<panels::columnCount;++other){
        if(other==id||!columnShown(other)||(columnFloating(other)&&!includeFloating)||docking_.groupOf(other)==docking_.groupOf(id))continue;
        if(uiPhysical(columnFrame(other)).intersects(headerDamage)){overlaps=true;break;}
      }
      if(overlaps)continue;
      if(id==3)break; // The preview widget owns its backdrop.
      if(id==2){paintTimelineBackground(g,columnLayout(rc,2));return;}
      g.saveClip();clipColumn(g,id,true);ColumnChrome::paint(skin_,g,frame,columnFloating(id));
      if(id==0)skin_.draw(g,"panel_content",uiLogical(paletteContentBounds().offset(-bounds().origin())));
      else if(panels::isPicker(id))skin_.draw(g,"panel_content",columnLayout(rc,id).pickerGradient(runtimePreferences_.flag("colorLayers.recentColorsVisible")&&!recentColors_.values().empty()));
      else if(id!=11&&id!=12)skin_.draw(g,"panel_content",columnChrome(id).content);
      g.restoreClip();return;
    }

    auto panel=[&](const gfx::Rect& box,const char* slot,const char* fill) {
      // Panel skin patches are confined to their target rectangle. Avoid
      // preparing nine-slices for unrelated child background damage.
      if(!uiPhysical(box).intersects(g.getClipBounds()) && !(smoke_ && _wgetenv(L"MOONSPRITE_PANEL_DAMAGE_REFERENCE")))return;
      Phase phase(7);g.fillRect(skin_[fill],box);

      if(!skin_.draw(g,slot,box)) g.drawRect(skin_["border"],box);

    };

    const auto damage=g.getClipBounds();
    const bool referenceColumns=smoke_ && _wgetenv(L"MOONSPRITE_BACKDROP_COLUMNS_REFERENCE");
    auto touches=[&](gfx::Rect outer,gfx::Rect content){return referenceColumns || uiPhysical(outer|content).intersects(damage);};
    const auto l=workspaceLayout(rc);
    if(touches(l.workspacePanel(),l.workspaceContent())){Phase phase(1);g.saveClip();clipColumn(g,-1,true);if(!documentPanes_.visible()){ColumnChrome::paint(skin_,g,l.workspacePanel(),false);skin_.draw(g,"panel_content",l.workspaceContent());}

    if(canvasHorizontal_ && canvasHorizontal_->isVisible() && canvasVertical_->isVisible())paintScrollbarCorner(g,canvasViewport());

    g.restoreClip();}

    if(columnShown(0) && (includeFloating || !columnFloating(0))){
      Phase phase(2);const auto pl=columnLayout(rc,0);
      const gfx::Rect colorPanel=docking_.custom?columnFrame(0):gfx::Rect(pl.rightX,pl.tabY,pl.right,pl.paletteBottom(colorPickerOpen_)-pl.tabY);
      const auto colorContent=uiLogical(paletteContentBounds().offset(-bounds().origin()));
      // Both palette layers share the same immutable column occlusion.
      if(touches(colorPanel,colorContent)){
      g.saveClip();clipColumn(g,0,true);
      ColumnChrome::paint(skin_,g,colorPanel,columnFloating(0));
      skin_.draw(g,"panel_content",colorContent);g.restoreClip();
      }
    }

    {Phase phase(3);for(int id=1;id<panels::columnCount;++id)if(panels::isPicker(id)&&columnShown(id)&&(includeFloating||!columnFloating(id))){
      const auto pickerLayout=columnLayout(rc,id);
      const auto outer=docking_.custom?columnFrame(id):pickerLayout.pickerPanel();
      const auto content=pickerLayout.pickerGradient(runtimePreferences_.flag("colorLayers.recentColorsVisible")&&!recentColors_.values().empty());

      if(!touches(outer,content))continue;
      g.saveClip();clipColumn(g,id,true);
      ColumnChrome::paint(skin_,g,outer,columnFloating(id));
      skin_.draw(g,"panel_content",content);g.restoreClip();
    }

    }
    // Every inspector shares the same column chrome. Keeping a hand-written
    // subset here omitted reference/tablet/tileset/brush-library backgrounds.
    for(int id=8;id<panels::columnCount;++id)if(columnShown(id)&&documentOpen_&&(includeFloating||!columnFloating(id))){
      Phase phase(id==13?5:4);const auto outer=columnFrame(id),content=columnChrome(id).content;
      if(touches(outer,content)){g.saveClip();clipColumn(g,id,true);ColumnChrome::paint(skin_,g,outer,columnFloating(id));if(id!=11&&id!=12)skin_.draw(g,"panel_content",content);g.restoreClip();}
    }
    if(columnShown(2) && documentOpen_ && (includeFloating || !columnFloating(2))){

      const auto layout=columnLayout(rc,2);const auto frame=docking_.custom?columnFrame(2):gfx::Rect(layout.workX,layout.layerTop,layout.workW,layout.bottom-layout.layerTop);
      if(touches(frame,frame)){Phase phase(6);paintTimelineBackground(g,layout);}

    }

}

void Editor::paintChrome(ui::Graphics& g,bool includeFloating) {
  ++chromePaints_;paintPanelBackdrops(g,includeFloating);
  if(advancedActive() || includeFloating)return;
  UiPaintScale scale(g);
  paintDocumentTab(g);paintStatusText(g);
}

void Editor::paintStatusText(ui::Graphics& g) {
    if(advancedActive())return;

    // Called with the same logical 2x transform as paintChrome.

    const auto rc=uiLogical(clientBounds());

    // Status/zoom text is confined to this existing shared clip band.
    // Child background replays outside it need no formatting or glyph bounds.
    const gfx::Rect textBand(uiGap,rc.h-Layout::statusHeight+uiGap,std::max(0,rc.w-2*uiGap),Layout::labelInkHeight);
    if(!uiPhysical(textBand).intersects(g.getClipBounds()) && !(smoke_ && _wgetenv(L"MOONSPRITE_STATUS_DAMAGE_REFERENCE")))return;

    auto label=[&](const std::u32string& s,int x,int y,bool muted=false){font_.draw(g,s,x,y,skin_[muted?"muted":"text"]);};

    auto translated=[&](const std::u32string& key){return preferenceMessage(*this,key);};
    auto number=[](int value){return unicodeText(std::to_string(value));};
    auto substitute=[](std::u32string value,const std::u32string& token,const std::u32string& replacement){if(auto at=value.find(token);at!=std::u32string::npos)value.replace(at,token.size(),replacement);return value;};
    std::u32string information=translated(U"status.ready");
    if(documentOpen_&&!homeOpen_){
      const auto mode=currentDocument().colorMode();
      information=translated(mode==color_mode::Mode::Indexed?U"colorMode.indexed":mode==color_mode::Mode::Grayscale?U"colorMode.grayscale":U"colorMode.rgba");
      information+=U"  "+substitute(translated(U"status.layers"),U"{count}",number(int(currentDocument().timeline().state().layers.size())));
      information+=U"  "+number(int(std::floor(currentView().zoom*100+.5)))+U"%  ";
      const auto& selection=selectionDragging_&&selectionPreview_?selectionPreview_:currentDocument().selection();
      information+=selection?substitute(substitute(translated(U"status.selection"),U"{width}",number(selection->width)),U"{height}",number(selection->height)):translated(U"status.noSelection");
      if(paletteMousePosition_&&canvasOwnsPointer(*paletteMousePosition_)){
        const auto point=canvasDocumentPoint(*paletteMousePosition_);
        auto formatPoint=[&](double x,double y){return U"("+number(int(std::round(x)))+U", "+number(int(std::round(y)))+U")";};
        auto tool=currentTools().selectionTool?U"selection":currentTools().shapeTool?(currentTools().shapeKind==ShapeKind::Line?U"直线":U"形状"):currentTools().eraser?U"橡皮擦":currentTools().moveTool?U"移动":currentTools().handTool?U"抓手":currentTools().zoomTool?U"缩放":currentTools().rotateTool?U"旋转":currentTools().eyedropperTool?U"取色器":currentTools().gradientTool?U"渐变":currentTools().fillTool?U"填充":currentTools().textTool?U"文字":currentTools().liquifyTool?U"液化":currentTools().smoothTool?U"平滑":currentTools().airbrushTool?U"喷枪":U"铅笔";
        std::u32string details=U"工具："+std::u32string(tool)+U" · 光标 "+formatPoint(point.x,point.y);
        const auto gesture=std::dynamic_pointer_cast<ToolStatusGesture>(getProperty("moonsprite.tool-status-gesture"));
        const bool brushGesture=gesture&&gesture->start&&(currentDocument().strokeActive()||smoothDragging_||airbrushDragging_||liquifyDragging_);
        if(selectionDragging_||shapeDragging_||gradientDragging_||floatingDragging_||moveDragging_||brushGesture){
          const TransformPoint start=brushGesture?TransformPoint{double(gesture->start->x),double(gesture->start->y)}:selectionDragging_?TransformPoint{double(selectionStart_.x),double(selectionStart_.y)}:shapeDragging_?shapeSpec_.start:gradientDragging_?gradientSpec_.start:floatingDragging_?TransformPoint{double(floatingStart_.x),double(floatingStart_.y)}:TransformPoint{double(moveStart_.x),double(moveStart_.y)};
          const double dx=point.x-start.x,dy=point.y-start.y;
          details+=U" · 起点 "+formatPoint(start.x,start.y);
          if(selectionDragging_||shapeDragging_){details+=U" · 终点 "+formatPoint(point.x,point.y);if(shapeDragging_&&currentTools().shapeKind==ShapeKind::Line){std::ostringstream values;values<<std::fixed<<std::setprecision(1)<<std::fmod(std::atan2(-dy,dx)*180/3.141592653589793+360,360);details+=U" · 角度 "+unicodeText(values.str())+U"°";values.str("");values<<std::hypot(dx,dy);details+=U" · 长度 "+unicodeText(values.str());}else details+=U" · 尺寸 "+number(int(std::abs(std::round(dx))))+U" × "+number(int(std::abs(std::round(dy))));}
          else details+=U" · 位移 "+formatPoint(dx,dy);
        }
        information=details+U"  "+information;
      }
    }
    const int y=rc.h-Layout::statusHeight+uiGap;
    g.saveClip();g.clipRect({uiGap,y,std::max(0,rc.w-2*uiGap),Layout::labelInkHeight});
    const auto ink=font_.inkBounds(information);label(information,uiGap-ink.x,y-ink.y);
    // Legacy keeps transient workspace messages to the right of document facts.
    // Tool hover/history text must never replace color mode, zoom or selection.
    const int left=uiGap+font_.measure(information)+6;
    const auto messageInk=font_.inkBounds(status_);const int right=rc.w-uiGap-messageInk.w;
    if(right>=left){g.clipRect({left,y,std::max(0,rc.w-uiGap-left),Layout::labelInkHeight});label(status_,right-messageInk.x,y-messageInk.y,true);}
    g.restoreClip();

  }

void verifySaveFeedbackLanguage(ui::Widget& owner,const PixelFont& font){for(bool complete:{false,true}){const SaveFeedbackText text(owner,font,complete);if(text.title.find(U"workspace.")==0||text.body.find(U"workspace.")==0||text.meta.find(U"app.")==0)throw std::runtime_error("Save progress locale key missing");for(const auto& row:text.bodyRows)if(font.measure(row)>text.width-34)throw std::runtime_error("Save progress body overflow");for(const auto& row:text.metaRows)if(font.measure(row)>text.width-12)throw std::runtime_error("Save progress meta overflow");}}
void Editor::paintDialog(ui::Graphics& g) {

    UiPaintScale scale(g);const auto rc=uiLogical(clientBounds());
    const auto modal=pending_!=Pending::None?modalBounds(rc):gfx::Rect{};

    auto label=[&](const std::u32string& text,int x,int y,bool muted=false) {if(x==modal.x+6 && y==modal.y+(FloatingColumnChrome::headerHeight-PixelFont::cell)/2){FloatingColumnChrome::drawTitle(skin_,font_,g,modal,text);return;}font_.draw(g,text,x,y,skin_[muted?"muted":"text"]);};

    auto paintSaving=[&](const gfx::Rect& modal,bool complete){const SaveFeedbackText content(*this,font_,complete,modal.w);FloatingColumnChrome::drawTitle(skin_,font_,g,modal,content.title);if(complete)toolIcons_.draw(g,"check",{modal.x+6,modal.y+DialogLayout::bodyTop,16,16},true);else drawProgressGlyph(*this,g,skin_,{modal.x+6,modal.y+DialogLayout::bodyTop,16,16},[this]{return pending_==Pending::Saving;});int y=modal.y+DialogLayout::bodyTop;for(const auto& row:content.bodyRows){font_.draw(g,row,modal.x+26,y+3,skin_["text"]);y+=12;}y=modal.y+DialogLayout::bodyTop+std::max(16,12*int(content.bodyRows.size()))+6;drawNativeProgressTrack(*this,g,skin_,{modal.x+6,y,modal.w-12,6},true,complete);y+=14;for(const auto& row:content.metaRows){font_.draw(g,row,modal.x+6,y,skin_["muted"]);y+=12;}};
    if(pending_==Pending::None&&nativeSaveFeedbackComplete(*this)){const auto modal=nativeSaveFeedbackBounds(*this);skin_.drawDialogBackground(g,modal);paintSaving(modal,true);return;}
    if(pending_!=Pending::None) {

      skin_.drawDialogBackground(g,modal);

      if(pending_==Pending::Saving){paintSaving(modal,false);return;}

      if(pending_==Pending::ReplaceColor){const int x=modal.x+DialogLayout::inset,half=(modal.w-2*DialogLayout::inset-UiSpacing::iconSize-2*DialogLayout::group)/2;label(U"替换颜色",x,modal.y+(FloatingColumnChrome::headerHeight-PixelFont::cell)/2);label(U"初始颜色",x,modal.y+replaceColorLabels);label(U"替换为",x+half+UiSpacing::iconSize+2*DialogLayout::group,modal.y+replaceColorLabels);label(U"目标",x,modal.y+replaceRangeField+(textControlHeight-UiSpacing::labelHeight)/2);label(replaceForm(*this)->targetStatus,x,modal.y+replaceCountY);return;}


      if(pending_==Pending::Preferences){

        label(preferenceText(*this,U"首选项"),modal.x+6,modal.y+(FloatingColumnChrome::headerHeight-PixelFont::cell)/2);

        const auto body=preferenceBodyBounds(modal);g.fillRect(skin_["background"],body);skin_.draw(g,"panel_outer",body);

        paintPreferenceCatalog(g,modal);

        if(!preferenceFeedback_.empty()){

          const auto feedback=preferenceFeedbackBounds(modal);auto text=preferenceFeedback_;

          while(!text.empty() && font_.measure(text)>feedback.w)text.pop_back();

          if(text.size()<preferenceFeedback_.size()){while(!text.empty() && font_.measure(text+U"…")>feedback.w)text.pop_back();text+=U"…";}

          g.saveClip();g.clipRect(feedback);label(text,feedback.x,feedback.y);g.restoreClip();

        }return;

      }

      if(pending_==Pending::SheetImport){paintSheetImport(g,modal);return;}

      if(pending_==Pending::GifExport){

        label(exportText(*this,"app.export.settings"),modal.x+6,modal.y+(FloatingColumnChrome::headerHeight-PixelFont::cell)/2);

        const int right=modal.x+6+(modal.w-18)/2+6;

        label(exportText(*this,"app.export.fileName"),modal.x+6,modal.y+DialogLayout::label());label(exportText(*this,"app.export.format"),modal.x+6,modal.y+DialogLayout::label(1));label(exportText(*this,"app.export.target"),right,modal.y+DialogLayout::label(1));

        label(exportText(*this,"app.export.gifRange"),modal.x+6,modal.y+DialogLayout::label(2));

        if(gifExplicitRange_){label(exportText(*this,"app.export.gifStart"),modal.x+6,modal.y+DialogLayout::label(3));label(exportText(*this,"app.export.gifEnd"),right,modal.y+DialogLayout::label(3));}

        label(exportText(*this,"app.export.gifDirection"),modal.x+6,modal.y+DialogLayout::label(3)+(gifExplicitRange_?38:0));

        label(framePngMode_&&frameSvg_?exportText(*this,"app.export.scale"):exportText(*this,"app.export.scalePercent"),modal.x+6,modal.y+exportScaleY());

        label(exportText(*this,"app.export.trim"),modal.x+6,modal.y+exportScaleY()+38);

        label(exportText(*this,"app.export.preset"),modal.x+6,modal.y+exportScaleY()+76);if(!exportPresetFeedback_.empty())label(exportPresetFeedback_,modal.x+6,modal.y+exportScaleY()+132,true);

        if(framePngBusy())label(exportText(*this,"workspace.export.progressTitle")+U" "+unicodeText(std::to_string(framePngProgress_.written()))+U" / "+unicodeText(std::to_string(framePngProgress_.total())),modal.x+6,modal.y+exportScaleY()+146);return;

      }

      if(pending_==Pending::SpriteSheet){
 label(exportText(*this,"spriteSheet.title"),modal.x+6,modal.y+(FloatingColumnChrome::headerHeight-PixelFont::cell)/2);
 if(sheetPage_==0){int layoutCell=0;for(auto b:sheetLayouts_)layoutCell=std::max(layoutCell,font_.measure(b->caption)+16);const int layoutShift=layoutCell*4>modal.w-12?22:0;label(exportText(*this,"spriteSheet.layout.type"),modal.x+6,modal.y+53);label(exportText(*this,"spriteSheet.constraint.label"),modal.x+6,modal.y+91+layoutShift);const auto c=sheetOptions_.constraint;if(c!=SheetConstraint::None)label(c==SheetConstraint::FixedColumns?exportText(*this,"spriteSheet.constraint.columns"):c==SheetConstraint::FixedRows?exportText(*this,"spriteSheet.constraint.rows"):c==SheetConstraint::FixedWidth?exportText(*this,"spriteSheet.constraint.width"):exportText(*this,"spriteSheet.constraint.height"),modal.x2()-86,modal.y+91+layoutShift);}
 else if(sheetPage_==1){label(exportText(*this,"spriteSheet.area.label"),modal.x+6,modal.y+53);label(exportText(*this,"spriteSheet.layers.label"),modal.x+6,modal.y+91);label(exportText(*this,"spriteSheet.frames.label"),modal.x+6,modal.y+129);}
 else if(sheetOutputFile_){label(exportText(*this,"spriteSheet.output.name"),modal.x+6,modal.y+105);auto path=unicodeText(sheetDirectory_.u8string());while(!path.empty()&&font_.measure(path)>modal.w-12)path.pop_back();label(path,modal.x+6,modal.y+143);}
 return;
}

      if(pending_==Pending::StaticExport){

        label(exportText(*this,"app.export.settings"),modal.x+6,modal.y+(FloatingColumnChrome::headerHeight-PixelFont::cell)/2);

        label(exportText(*this,"app.export.fileName"),modal.x+6,modal.y+DialogLayout::label());label(exportText(*this,"app.export.format"),modal.x+6,modal.y+DialogLayout::label(1));label(exportText(*this,"app.export.target"),uiLogical(exportLayerButton_->bounds()).x,modal.y+DialogLayout::label(1));

        if(staticExportFrameRange())label(exportText(*this,"app.export.gifRange"),modal.x+6,modal.y+DialogLayout::label(2));

        if(exportProjectFormat_!=10)label(staticSvg_?exportText(*this,"app.export.scale"):exportText(*this,"app.export.scalePercent"),modal.x+6,modal.y+exportScaleY());

        if(exportProjectFormat_!=10)label(exportText(*this,"app.export.trim"),modal.x+6,modal.y+exportScaleY()+38);

        label(exportText(*this,"app.export.preset"),modal.x+6,modal.y+exportScaleY()+76);if(!exportPresetFeedback_.empty())label(exportPresetFeedback_,modal.x+6,modal.y+exportScaleY()+132,true);if(framePngBusy())label(exportText(*this,"workspace.export.progressTitle")+U" "+unicodeText(std::to_string(framePngProgress_.written()))+U" / "+unicodeText(std::to_string(framePngProgress_.total())),modal.x+6,modal.y+exportScaleY()+146);return;

      }

      if(pending_==Pending::ImageResize){label(resizeText(*this,"imageResize.title"),modal.x+DialogLayout::inset,modal.y+(FloatingColumnChrome::headerHeight-PixelFont::cell)/2);const int x=modal.x+DialogLayout::inset,half=(modal.w-2*DialogLayout::inset-DialogLayout::gap)/2;label(resizeText(*this,"imageResize.pixelSize"),x,modal.y+resizePixelTitle);label(resizeText(*this,"common.width"),x,modal.y+resizePixelLabel);label(resizeText(*this,"common.height"),x+half+DialogLayout::gap,modal.y+resizePixelLabel);label(resizeScaleTitle(*this),x,modal.y+resizePercentTitle);label(resizeText(*this,"common.width"),x,modal.y+resizePercentLabel);label(resizeText(*this,"common.height"),x+half+DialogLayout::gap,modal.y+resizePercentLabel);g.saveClip();g.clipRect({x,modal.y+resizeStatusY,modal.w-2*DialogLayout::inset,2*(UiSpacing::labelHeight+DialogLayout::gap)});int lineY=modal.y+resizeStatusY;for(const auto& line:preferenceLines(font_,resizeDetecting_?resizeText(*this,"imageResize.detectingScale"):std::u32string{},modal.w-2*DialogLayout::inset)){label(line,x,lineY);lineY+=UiSpacing::labelHeight+DialogLayout::gap;}g.restoreClip();label(resizeText(*this,"imageResize.interpolation"),x,modal.y+resizeMethodLabel);return;}

      if(pending_==Pending::AntiAlias){label(U"自动抗锯齿",modal.x+6,modal.y+(FloatingColumnChrome::headerHeight-PixelFont::cell)/2);if(antiAlias_.controller.automatic&&antiAlias_.controller.options.colorSource==0)label(U"不透明度",modal.x+6,modal.y+DialogLayout::centeredInkY(font_,U"不透明度",75,textControlHeight));return;}

      if(pending_==Pending::Convolution){label(U"卷积矩阵",modal.x+6,modal.y+(FloatingColumnChrome::headerHeight-PixelFont::cell)/2);if(convolution_.controller.busy())label(U"处理中…",modal.x2()-96,modal.y+124);return;}

      if(pending_==Pending::ColorAdjustment&&adjustmentSpec_.kind==ColorAdjustmentKind::GradientMap){label(U"渐变映射",modal.x+6,modal.y+(FloatingColumnChrome::headerHeight-PixelFont::cell)/2);if(!gmError_.empty())label(gmError_,modal.x+6,modal.y2()-45);else if(gradientMap_.controller.busy())label(U"处理中…",modal.x+6,modal.y2()-45);return;}

      if(pending_==Pending::ColorAdjustment&&adjustmentSpec_.kind==ColorAdjustmentKind::Curves){label(U"曲线",modal.x+6,modal.y+(FloatingColumnChrome::headerHeight-PixelFont::cell)/2);label(U"X",modal.x+6,modal.y+220);label(U"Y",modal.x+6+(modal.w-12)/2,modal.y+220);return;}

      if(pending_==Pending::ColorAdjustment){const bool hsl=adjustmentSpec_.kind==ColorAdjustmentKind::HueSaturation;const bool balance=adjustmentSpec_.kind==ColorAdjustmentKind::ColorBalance;label(balance?U"色彩平衡":hsl?U"色相/饱和度":U"亮度/对比度",modal.x+6,modal.y+(FloatingColumnChrome::headerHeight-PixelFont::cell)/2);const char32_t* names[]{balance?U"青色 / 红色":hsl?U"色相":U"亮度",balance?U"洋红 / 绿色":hsl?U"饱和度":U"对比度",balance?U"黄色 / 蓝色":U"明度"};for(int i=0;i<((hsl || balance)?3:2);++i)label(names[i],modal.x+6,modal.y+(balance?DialogLayout::bodyTop+textControlHeight+DialogLayout::group:DialogLayout::bodyTop)+i*DialogLayout::fieldStep);return;}

      if(pending_==Pending::PaletteLibrary){label(extractionText(*this,"palette.localPalettes"),modal.x+6,modal.y+(FloatingColumnChrome::headerHeight-PixelFont::cell)/2);if(storedPalettes_.empty())label(extractionText(*this,getProperty("moonsprite.stored-palette-loading")?"palette.loading":"palette.empty"),modal.x+DialogLayout::inset,modal.y+DialogLayout::bodyTop+textControlHeight+DialogLayout::gap);return;}

      if(pending_==Pending::PaletteSave){
        const auto body=DialogLayout::body(modal);
        const auto count=paletteSaveSnapshot_.size();
        const PaletteSavePreviewLayout preview(body.w,int(std::min(count,paletteSavePreview_.size())));
        FloatingColumnChrome::drawTitle(skin_,font_,g,modal,extractionText(*this,"palette.saveTitle"));
        label(extractionText(*this,"palette.name"),body.x,body.y);
        label(extractionFormat(extractionText(*this,"palette.colorCount"),U"",count),body.x,modal.y+preview.countY());
        return;
      }

      if(pending_==Pending::PaletteExtract){
        const auto body=DialogLayout::body(modal);
        label(extractionText(*this,"palette.extractTitle"),body.x,modal.y+(FloatingColumnChrome::headerHeight-PixelFont::cell)/2);
        label(extractionText(*this,"palette.extractMethod"),body.x,body.y);
        const int y=modal.y+PaletteExtractionLayout::labelY;
        label(extractionText(*this,"palette.extract.limit"),body.x,y);
        if(extractMode_==0)
          label(extractionText(*this,"palette.name"),body.x+PaletteExtractionLayout::limitWidth(*this,font_)+DialogLayout::gap,y);
        return;
      }

      if(pending_==Pending::LoopSection){
        label(loopText(*this,loopDraft_->id.empty()?"timeline.createLoopSection":"timeline.loopSectionProperties"),modal.x+6,modal.y+(FloatingColumnChrome::headerHeight-PixelFont::cell)/2);
        const int nameY=DialogLayout::centeredInkY(font_,loopText(*this,"timeline.loopSectionName"),modal.y+DialogLayout::bodyTop,textControlHeight);
        label(loopText(*this,"timeline.loopSectionName"),modal.x+6,nameY);
        const auto range=loopDisplayRange();const int count=int(currentDocument().timeline().state().frames.size());
        const int half=(modal.w-18)/2;
        label(loopText(*this,"timeline.loopSectionStart"),modal.x+6,modal.y+LoopFormLayout::rangeLabel);
        label(loopText(*this,"timeline.loopSectionEnd"),modal.x+half+12,modal.y+LoopFormLayout::rangeLabel);
        const auto bar=gfx::Rect(modal.x+6,modal.y+LoopFormLayout::rangeBar,modal.w-12,3);
        g.fillRect(skin_["panel"],bar);g.fillRect(skin_["accent"],{bar.x+(range.first-1)*bar.w/count,bar.y,std::max(1,(range.second-range.first+1)*bar.w/count),bar.h});
        const int directionY=DialogLayout::centeredInkY(font_,loopText(*this,"timeline.loopSectionDirection"),modal.y+LoopFormLayout::direction,textControlHeight);
        label(loopText(*this,"timeline.loopSectionDirection"),modal.x+6,directionY);
        const auto counter=loopCountText(*this,range.second-range.first+1,count);
        label(counter,modal.x+6,modal.y+LoopFormLayout::summary,true);return;
      }


      if(pending_==Pending::OnionValue){label(U"洋葱皮设置",modal.x+6,modal.y+(FloatingColumnChrome::headerHeight-PixelFont::cell)/2);label(onionField_<2?U"0–8 帧":onionField_<4?U"0–100%":U"HEX：6 或 8 位",modal.x+6,modal.y+DialogLayout::bodyTop);return;}

      if(pending_==Pending::FrameDuration){label(U"帧时长",modal.x+6,modal.y+(FloatingColumnChrome::headerHeight-PixelFont::cell)/2);label(U"1–60000 ms，修改预览，关闭保存",modal.x+6,modal.y+DialogLayout::bodyTop);return;}

      if(pending_==Pending::LayerOpacity){auto title=layerPropertyTitle(*this,unicodeText(paletteInput_->text()));while(!title.empty()&&font_.measure(title)>modal.w-38)title.pop_back();label(title,modal.x+6,modal.y+(FloatingColumnChrome::headerHeight-PixelFont::cell)/2);label(preferenceMessage(*this,U"layers.name"),modal.x+6,modal.y+DialogLayout::bodyTop);label(preferenceMessage(*this,U"layers.opacity"),modal.x+6,modal.y+65);label(preferenceMessage(*this,U"layers.blendMode"),modal.x+6,modal.y+103);const int extra=groupPropertyExtra(*this,font_,modal.w);if(extra){int y=modal.y+163;for(auto& line:preferenceLines(font_,preferenceMessage(*this,U"layers.cumulativeBlendDescription"),modal.w-12)){label(line,modal.x+6,y);y+=11;}}label(preferenceMessage(*this,U"layers.displayColor"),modal.x+6,modal.y+141+extra);return;}

      if(pending_==Pending::BrushFolderName){label(preferenceMessage(*this,fillFolderRename_?U"brush.renameFolder":U"brush.createFolder"),modal.x+6,modal.y+(FloatingColumnChrome::headerHeight-PixelFont::cell)/2);label(preferenceMessage(*this,U"brush.folderName"),modal.x+6,modal.y+DialogLayout::bodyTop);int y=modal.y+DialogLayout::field()+textControlHeight+4;for(auto& line:preferenceLines(font_,preferenceMessage(*this,fillFolderRename_?U"brush.folderRenameHint":U"brush.folderNameHint"),modal.w-12)){label(line,modal.x+6,y);y+=12;}if(!status_.empty()){y+=12;for(auto& line:preferenceLines(font_,status_,modal.w-12)){label(line,modal.x+6,y);y+=12;}}return;}

      if(pending_==Pending::PaletteName || pending_==Pending::ColorRole) {

        label(pending_==Pending::PaletteName?extractionText(*this,"palette.name"):editingSecondary_?U"背景色":U"前景色",modal.x+6,modal.y+(FloatingColumnChrome::headerHeight-PixelFont::cell)/2);

        label(pending_==Pending::PaletteName?extractionText(*this,"palette.name"):U"HEX：6 或 8 位；回车 / 关闭提交",modal.x+6,modal.y+DialogLayout::bodyTop);

        return;

      }

      if(pending_==Pending::OpenError||pending_==Pending::New||pending_==Pending::Open||pending_==Pending::Close||pending_==Pending::CloseDocument) {

        label(pending_==Pending::OpenError?errorTitle_:preferenceMessage(*this,U"workspace.unsaved.title"),modal.x+6,modal.y+(FloatingColumnChrome::headerHeight-PixelFont::cell)/2);



        const bool confirmation=pending_!=Pending::OpenError;const int textTop=confirmation?DialogLayout::bodyTop:32;
        const auto lines=modalErrorLines(modal.w-(confirmation?12:20));const int visible=modalErrorVisibleLines(modal);

        const int first=errorScrollPixels_/(12*uiScale),remainder=errorScrollPixels_%(12*uiScale);

        g.saveClip();g.clipRect(gfx::Rect(modal.x+6,modal.y+textTop,modal.w-(confirmation?12:20),visible*12));

        // Graphics is already at UI scale here; preserve sub-row scrolling.

        g.save();g.concat(gfx::Matrix::MakeAll(1,0,0,0,1,-double(remainder)/uiScale,0,0,1));

        for(int i=0;i<=visible && first+i<int(lines.size());++i)label(lines[first+i],modal.x+6,modal.y+textTop+i*12);

        g.restore();g.restoreClip();

        return;

      }



    }

  }


bool Editor::processModalInput(ui::Message* msg){
    if(modalNumberScrub_ && (msg->type()==ui::kMouseMoveMessage || msg->type()==ui::kMouseUpMessage)){

      const auto mouse=static_cast<ui::MouseMessage*>(msg);

      if(msg->type()==ui::kMouseMoveMessage){const int dx=mouse->position().x-numberScrubLastX_;numberScrubLastX_=mouse->position().x;modalNumberScrub_->adjustNumber(dx*(mouse->shiftPressed()?10:1));}

      else{modalNumberScrub_=nullptr;if(hasCapture())releaseMouse();}return true;

    }

    if(pending_!=Pending::None && msg->type()==ui::kMouseDownMessage){

      const auto mouse=static_cast<ui::MouseMessage*>(msg);

      if(mouse->left())for(auto child:children())if(auto entry=dynamic_cast<PixelEntry*>(child)){

        if(!entry->numeric || !entry->isVisible() || !entry->isEnabled())continue;

        const auto rect=entry->bounds();const auto at=mouse->position();

        if((pending_==Pending::SpriteSheet&&entry==sheetValue_||(pending_==Pending::StaticExport||pending_==Pending::GifExport)&&(entry==exportScaleInput_||std::find(std::begin(gifInputs_),std::end(gifInputs_),entry)!=std::end(gifInputs_)))?gfx::Rect(rect.x,rect.y-12*uiScale,rect.w,10*uiScale).contains(at):(at.x<rect.x && at.x>=rect.x-60*uiScale && at.y>=rect.y && at.y<rect.y2())){

          modalNumberScrub_=entry;numberScrubLastX_=at.x;captureMouse();return true;

        }

      }

    }

    if(msg->type()==ui::kMouseWheelMessage && processPreferencesWheel(*static_cast<ui::MouseMessage*>(msg)))return true;

    if((pending_==Pending::OpenError||pending_==Pending::New||pending_==Pending::Open||pending_==Pending::Close||pending_==Pending::CloseDocument) && msg->type()==ui::kMouseWheelMessage) {

      const auto mouse=static_cast<ui::MouseMessage*>(msg);const auto modal=modalBounds(uiLogical(bounds()));

      if(uiPhysical(modal).contains(mouse->position())) {

        const int maximum=std::max(0,int(modalErrorLines(modal.w-20).size())-modalErrorVisibleLines(modal));

        // View::scrollByMessage uses three text rows per ordinary wheel step.

        errorScrollPixels_=std::clamp(errorScrollPixels_+mouse->wheelDelta().y*36*uiScale,0,maximum*12*uiScale);layoutModal();

        invalidateRect(uiPhysical(modal));return true;

      }

    }

    return false;
}
void Editor::layoutGradientMap(const gfx::Rect& modal){bool show=pending_==Pending::ColorAdjustment&&adjustmentSpec_.kind==ColorAdjustmentKind::GradientMap;auto place=[&](ui::Widget* w,gfx::Rect r){w->setVisible(show);w->setEnabled(!gradientMap_.controller.committing());w->setBounds(toDisplay(r));};int x=modal.x+6,y=modal.y+DialogLayout::bodyTop,w=modal.w-12;place(gmPreset_,{x,y,w-80,textControlHeight});place(gmDelete_,{x+w-78,y,78,textControlHeight});y+=26;place(gmTrack_,{x,y,w,22});y+=28;place(gmPosition_,{x,y,64,textControlHeight});place(gmColor_,{x+66,y,w-140,textControlHeight});place(gmAdd_,{x+w-72,y,54,textControlHeight});place(gmRemove_,{x+w-16,y,16,textControlHeight});y+=26;place(gmPicker_,{x,y,w,85});y+=91;place(gmMode_,{x,y,58,textControlHeight});place(gmReverse_,{x+60,y,58,textControlHeight});place(gmPalette_,{x+120,y,72,textControlHeight});y+=26;place(gmRestore_,{x,y,90,textControlHeight});place(gmFlipStops_,{x+92,y,90,textControlHeight});y+=26;place(gmDither_,{x,y,w,textControlHeight});y+=26;place(gmName_,{x,y,w-82,textControlHeight});place(gmSave_,{x+w-80,y,80,textControlHeight});gmMode_->caption=adjustmentSpec_.gradientMap.steps?U"阶梯":U"连续";gmReverse_->active=adjustmentSpec_.gradientMap.reverse;gmMode_->active=adjustmentSpec_.gradientMap.steps;gmRemove_->setEnabled(!gradientMap_.controller.committing()&&adjustmentSpec_.gradientMap.stops.size()>2);gmAdd_->setEnabled(!gradientMap_.controller.committing()&&adjustmentSpec_.gradientMap.stops.size()<256);gmSave_->setEnabled(!gradientMap_.controller.committing()&&gmReadable_&&GradientMapPresetStore::validName(gmName_->text()));gmDelete_->setEnabled(!gradientMap_.controller.committing()&&gmReadable_&&gmPreset_->selectedIndex()>=0);gmPalette_->setEnabled(std::any_of(currentDocument().palette().entries.begin(),currentDocument().palette().entries.end(),[](auto e){return e.color>>24;}));if(show){for(auto e:adjustmentInputs_)e->setVisible(false);adjustmentColorize_->setVisible(false);for(auto tone:adjustmentToneButtons_)tone->setVisible(false);adjustmentPreview_->setVisible(true);adjustmentPreview_->setBounds(toDisplay(gfx::Rect(x,modal.y+302,w,textControlHeight)));}}

void Editor::showColorOverlay(bool verify,bool gradient,bool stroke,bool shadow,bool innerGlow,int mapCheck,const std::string& source){for(auto id:{"outline-kernel-round","outline-kernel-square","outline-kernel-horizontal","outline-kernel-vertical","outline-direction-on","outline-direction-off","restore"})if(!toolIcons_.assets.patches.count(id))toolIcons_.assets.patches[id]=importSkinPng(assets_/"utility-icons"/(std::string(id)+".png"),32);if(pending_!=Pending::None||currentDocument().active()||currentDocument().layerStyleTargets().empty())return;currentPlayback().playing=false;if(!currentDocument().beginLayerStyle())return;struct StylePreviewScope{Editor& editor;StylePreviewScope(Editor& e):editor(e){editor.setProperty(std::make_shared<ui::Property>("moonsprite.layer-style-preview"));}~StylePreviewScope(){editor.removeProperty("moonsprite.layer-style-preview");}} stylePreviewScope(*this);try{ColorOverlayDialog popup(font_,skin_,toolIcons_,assets_/"color-picker",currentDocument(),[this]{invalidateRect(canvasViewport());if(previewPanel_&&previewPanel_->isVisible())previewPanel_->invalidate();invalidateTimelineGrid();},[](Pixel p){return paletteHex(p);},[](const std::string& text,Pixel& p){return parsePaletteHex(text,p);},[this]{return gradientMapStore();},source,palettePreferencePath().parent_path()/"layer-style-color-editor.txt",preferencesLanguage(*this));popup.setDisplay(display(),false);auto minimum=popup.minimumDialogSize(0);popup.setBounds({bounds().center().x-minimum.w/2,bounds().center().y-minimum.h/2,minimum.w,minimum.h});ui::Timer timer(100,&popup);int layoutPhase=0;if(verify){timer.Tick.connect([&]{if(layoutPhase==0){popup.smokeLayout({});popup.smokeShowPage(0);++layoutPhase;return;}if(layoutPhase<=6){const auto r=popup.bounds();auto source=popup.display()->nativeSurface();auto image=os::instance()->makeRgbaSurface(r.w,r.h);{os::SurfaceLock in(source.get());os::SurfaceLock out(image.get());for(int y=0;y<r.h;++y)for(int x=0;x<r.w;++x)image->putPixel(source->getPixel(r.x+x,r.y+y),x,y);}writeSmokeFrame(image.get(),assets_.parent_path()/("layer-style-layout-"+std::to_string(layoutPhase-1)+"-language-"+std::to_string(runtimePreferences_.index("general.language.Select"))+".bmp"));if(layoutPhase<6){popup.smokeShowPage(layoutPhase);++layoutPhase;return;}}timer.stop();popup.smokeShowPage(0);if(mapCheck)popup.smokeMap(mapCheck==1);else if(innerGlow)popup.smokeInnerGlow(true);else if(shadow)popup.smokeShadow(true);else if(stroke)popup.smokeStroke(true);else if(gradient)popup.smokeGradient(true);else popup.smokeEdit(true);});timer.start();}popup.openWindowInForeground();timer.stop();}catch(...){currentDocument().cancelLayerStyle();throw;}requestFocus();refresh();}
void Editor::smokeColorOverlay(){smoke_=true;setBounds({0,0,1280,960});documentOpen_=true;homeOpen_=false;replaceDocumentForSmoke(Document(1,1));currentDocument().beginStroke({0,0},0x800000ff);currentDocument().commitStroke();refresh();if(_wgetenv(L"MOONSPRITE_STYLE_TRANSFER_CHECK")){
 for(bool group:{false,true}){
  replaceDocumentForSmoke(Document(8,8));auto& doc=currentDocument();const auto source=doc.layer().id;timeline::ColorOverlayStyle copied;copied.stroke.enabled=true;copied.stroke.size=3;doc.beginLayerStyle();doc.commitLayerStyle(copied);doc.addLayer();std::string target=doc.layer().id;if(group){doc.createLayerGroup();target=*doc.selectedGroupId();}refresh();
  TimelineRows rows(doc.timeline(),doc.collapsedGroupIds(),!timelineHidden_);int sourceRow=rows.index(source)-currentView().layers,targetRow=rows.index(target)-currentView().layers;PixelButton* indicator=nullptr;for(int slot=0;slot<6;++slot){auto b=layerContentIcons_.at(sourceRow*6+slot);if(!b->hasFlags(ui::HIDDEN)&&b->icon=="layerStyle")indicator=b;}if(!indicator)throw std::runtime_error("Style transfer source indicator missing");const auto from=indicator->bounds().center(),to=layerRows_.at(targetRow)->bounds().center();
  auto send=[&](ui::MessageType type,gfx::Point point){ui::MouseMessage event(type,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyAltModifier,point);event.setDisplay(display());indicator->onProcessMessage(&event);if(type==ui::kMouseDownMessage&&!indicator->hasCapture())throw std::runtime_error("Style transfer source did not capture pointer");};
  const auto history=doc.historyPosition();const auto active=doc.layer().id;const auto selected=doc.timelineSelection().layers;send(ui::kMouseDownMessage,from);send(ui::kMouseMoveMessage,to);ui::Widget* ghost=nullptr;for(auto child:children())if(child->id()=="layer-style-drag-ghost")ghost=child;if(!ghost||ghost->hasFlags(ui::HIDDEN)||ghost->bounds().origin()!=to+gfx::Point(12,12))throw std::runtime_error("Style drag ghost missing or misplaced");ui::KeyMessage escape(ui::kKeyDownMessage,ui::kKeyEsc,ui::kKeyNoneModifier,0,0);indicator->onProcessMessage(&escape);if(!ghost->hasFlags(ui::HIDDEN))throw std::runtime_error("Style drag ghost survived cancellation");if(doc.historyPosition()!=history||doc.layerStyle(target)||indicator->hasCapture())throw std::runtime_error("Style transfer Escape changed target");
  send(ui::kMouseDownMessage,from);send(ui::kMouseMoveMessage,to);send(ui::kMouseUpMessage,to);if(!ghost->hasFlags(ui::HIDDEN))throw std::runtime_error("Style drag ghost survived drop");if(timeline::styleSignature(doc.layerStyle(target))!=timeline::styleSignature(copied)||doc.historyPosition()!=history+1||doc.layer().id!=active||doc.timelineSelection().layers!=selected)throw std::runtime_error("Alt style transfer failed or changed row selection: group="+std::to_string(group)+" history="+std::to_string(doc.historyPosition())+" expected="+std::to_string(history+1)+" target="+std::to_string(bool(doc.layerStyle(target)))+" active="+std::to_string(doc.layer().id==active)+" selected="+std::to_string(doc.timelineSelection().layers==selected));doc.undo();if(doc.layerStyle(target))throw std::runtime_error("Style transfer undo failed");doc.redo();if(!doc.layerStyle(target))throw std::runtime_error("Style transfer redo failed");
 }return;
 }const int styleLocale=runtimePreferences_.index("general.language.Select");for(int locale=0;locale<9;++locale){runtimePreferences_.set("general.language.Select",std::to_string(locale));refresh();const auto before=currentDocument().historyPosition();showColorOverlay(true,false,false,false,false,3);if(currentDocument().historyPosition()!=before||currentDocument().active())throw std::runtime_error("Style language cancel changed history");}runtimePreferences_.set("general.language.Select",std::to_string(styleLocale));refresh();if(!menuCommands_.connected("openLayerStyles")||!menuCommands_.enabled("openLayerStyles"))throw std::runtime_error("Layer style menu unavailable");showColorOverlay(true);if(!currentDocument().layer().layerStyles||!currentDocument().layer().layerStyles->overlayEnabled||currentDocument().active())throw std::runtime_error("Layer style dialog commit");auto style=currentDocument().layer().layerStyles;menuCommands_.invoke("toggleLayerStyles");if(currentDocument().layer().layerStyles->enabled)throw std::runtime_error("Style toggle");currentDocument().undo();menuCommands_.invoke("copyLayerStyles");menuCommands_.invoke("clearLayerStyles");if(currentDocument().layer().layerStyles)throw std::runtime_error("Style clear");menuCommands_.invoke("pasteLayerStyles");if(timeline::styleSignature(currentDocument().layer().layerStyles)!=timeline::styleSignature(style))throw std::runtime_error("Style paste");showColorOverlay(true,true);if(!currentDocument().layer().layerStyles->gradientEnabled||currentDocument().layer().layerStyles->gradientAngle!=90)throw std::runtime_error("Gradient overlay actual controls commit");showColorOverlay(true,false,true);if(!currentDocument().layer().layerStyles->stroke.enabled||currentDocument().layer().layerStyles->stroke.size!=2||!currentDocument().layer().layerStyles->stroke.smartHue||!currentDocument().layer().layerStyles->stroke.followOpacity)throw std::runtime_error("Stroke actual dialog controls commit");showColorOverlay(true,false,false,true);if(!currentDocument().layer().layerStyles->shadow.enabled||currentDocument().layer().layerStyles->shadow.offsetX!=-2||currentDocument().layer().layerStyles->shadow.offsetY!=3||currentDocument().layer().layerStyles->shadow.blur!=2||!currentDocument().layer().layerStyles->shadow.smart||currentDocument().layer().layerStyles->shadow.darkness!=37)throw std::runtime_error("Shadow actual dialog controls commit");showColorOverlay(true,false,false,false,true);if(!currentDocument().layer().layerStyles->innerGlow.enabled||currentDocument().layer().layerStyles->innerGlow.size!=3||currentDocument().layer().layerStyles->innerGlow.color!=0x80eeccee)throw std::runtime_error("Inner glow actual dialog controls commit");style=currentDocument().layer().layerStyles;menuCommands_.invoke("copyLayerStyles");menuCommands_.invoke("clearLayerStyles");menuCommands_.invoke("pasteLayerStyles");if(timeline::styleSignature(currentDocument().layer().layerStyles)!=timeline::styleSignature(style))throw std::runtime_error("Inner glow actual menu copy paste");style=currentDocument().layer().layerStyles;const auto beforeMapHistory=currentDocument().historySize();showColorOverlay(true,false,false,false,false,2);if(timeline::styleSignature(currentDocument().layer().layerStyles)!=timeline::styleSignature(style)||currentDocument().historySize()!=beforeMapHistory)throw std::runtime_error("Gradient map actual cancel");showColorOverlay(true,false,false,false,false,1);const auto& mapped=*currentDocument().layer().layerStyles;if(!mapped.gradientMapEnabled||mapped.gradientMap.stops.size()!=3||mapped.gradientMap.stops[1].position!=.37||mapped.gradientMap.stops[1].color!=0xffef3412||!mapped.gradientMap.steps||!mapped.gradientMap.reverse||mapped.gradientMap.dither!=3||currentDocument().historySize()!=beforeMapHistory+1)throw std::runtime_error("Gradient map actual controls commit");style=currentDocument().layer().layerStyles;menuCommands_.invoke("copyLayerStyles");menuCommands_.invoke("clearLayerStyles");menuCommands_.invoke("pasteLayerStyles");if(timeline::styleSignature(currentDocument().layer().layerStyles)!=timeline::styleSignature(style))throw std::runtime_error("Gradient map actual copy paste");const auto sourceId=currentDocument().layer().id;const auto beforeSplit=currentDocument().historyPosition();const auto raw=currentDocument().pixels();if(!menuCommands_.enabled("splitLayerStyles")||!menuCommands_.invoke("splitLayerStyles")||currentDocument().layer().layerStyles||currentDocument().historyPosition()!=beforeSplit+1||currentDocument().timeline().state().groups.size()!=1||currentDocument().pixels()!=raw)throw std::runtime_error("Style split actual main menu");currentDocument().undo();if(!currentDocument().layer().layerStyles||currentDocument().layer().id!=sourceId)throw std::runtime_error("Style split actual undo");{prepareLayerContext(currentDocument().layer().id);PixelMenu context(skin_);buildLayerContextMenu(&context,1);PixelMenuItem* split=nullptr;for(auto child:context.children())if(auto branch=dynamic_cast<PixelMenuItem*>(child);branch&&branch->getSubmenu()&&branch->icon=="layerStyle"){for(auto child:branch->getSubmenu()->children())if(auto item=dynamic_cast<PixelMenuItem*>(child);item&&item->icon=="layerStyle")split=item;}if(!split||!split->isEnabled())throw std::runtime_error("Style split actual context menu available");split->Click();if(currentDocument().layer().layerStyles||currentDocument().historyPosition()!=beforeSplit+1)throw std::runtime_error("Style split actual context menu executes");}currentDocument().undo();const auto bakeComposite=[&]{return compositeNormalRegion(currentDocument().timeline(),currentDocument().frame().id,{0,0,currentDocument().width(),currentDocument().height()});};const auto bakePixels=bakeComposite();const auto bakeHistory=currentDocument().historyPosition();if(!menuCommands_.enabled("convertLayerToRaster")||!menuCommands_.invoke("convertLayerToRaster")||currentDocument().layer().layerStyles||currentDocument().historyPosition()!=bakeHistory+1||bakeComposite()!=bakePixels)throw std::runtime_error("Styled rasterize actual main menu");currentDocument().undo();{prepareLayerContext(currentDocument().layer().id);PixelMenu context(skin_);buildLayerContextMenu(&context,1);PixelMenuItem* raster=nullptr;for(auto child:context.children())if(auto branch=dynamic_cast<PixelMenuItem*>(child);branch&&branch->getSubmenu()&&branch->icon=="convertTo"){auto& children=branch->getSubmenu()->children();if(children.size()>2)raster=dynamic_cast<PixelMenuItem*>(children[2]);}if(!raster||!raster->isEnabled())throw std::runtime_error("Styled rasterize actual context available");raster->Click();if(currentDocument().layer().layerStyles||currentDocument().historyPosition()!=bakeHistory+1||bakeComposite()!=bakePixels)throw std::runtime_error("Styled rasterize actual context executes");}currentDocument().undo();}


void Editor::setImageResizeBusyControls(){const bool enabled=!imageResizeTask_;for(auto input:resizeInputs_)input->setEnabled(enabled);for(auto label:resizeForm(*this)->labels){if(!enabled)label->cancelDrag();label->setEnabled(enabled);}resizeDetect_->caption=resizeText(*this,resizeDetecting_?"imageResize.detectingScale":"imageResize.detectScale");resizeLock_->setEnabled(enabled);resizeMethod_->setEnabled(enabled);resizeDetect_->setEnabled(enabled);if(pending_==Pending::ImageResize){discard_->setEnabled(enabled);keep_->setEnabled(true);dialogClose_->setEnabled(true);}}
void Editor::beginImageScaleDetection(){
 if(imageResizeTask_||pending_!=Pending::ImageResize)return;try{resizeDetecting_=true;imageResizeTask_=std::make_shared<ImageResizeTask>(currentDocument(),currentDocument().width(),currentDocument().height(),ImageInterpolation::Nearest,imageResizeExecutor_,true);resizeDetectionStatus_=resizeText(*this,"imageResize.detectingScale");setImageResizeBusyControls();imageResizeTimer_.start();invalidate();}catch(const std::exception& error){resizeDetecting_=false;resizeDetectionStatus_=resizeText(*this,"imageResize.scaleDetectionError");status_=unicodeText(error.what());invalidate();}
}
void Editor::beginImageResize(){
 if(imageResizeTask_)return;for(auto input:resizeInputs_)if(input->hasFocus())if(auto number=dynamic_cast<ScriptNumberEntry*>(input))number->commitValue();resizeDetecting_=false;try{imageResizeTask_=std::make_shared<ImageResizeTask>(currentDocument(),resizeWidth_,resizeHeight_,resizeMethodValue_,imageResizeExecutor_);status_=resizeText(*this,"native.imageResize.resizing");setImageResizeBusyControls();imageResizeTimer_.start();invalidate();}
 catch(const std::exception& error){status_=resizeText(*this,"native.imageResize.failed")+unicodeText(error.what());invalidate();}
}
void Editor::tickImageResize(){
 if(!imageResizeTask_){imageResizeTimer_.stop();return;}if(pending_!=Pending::ImageResize&&!quickResize_){imageResizeTask_->cancel();imageResizeTask_.reset();imageResizeTimer_.stop();return;}
 auto task=imageResizeTask_;task->tick(currentDocument());if(task->busy())return;
 if(quickResize_){
  imageResizeTask_.reset();
  if(resizeDetecting_&&task->phase()==ImageResizeTask::Phase::Ready&&task->detectedScale()>1){const int scale=task->detectedScale();resizeDetecting_=false;try{imageResizeTask_=std::make_shared<ImageResizeTask>(currentDocument(),std::max(1,int(std::floor(double(currentDocument().width())/scale+.5))),std::max(1,int(std::floor(double(currentDocument().height())/scale+.5))),ImageInterpolation::Nearest,imageResizeExecutor_);status_=U"正在按识别倍率缩放…";return;}catch(const std::exception& e){status_=unicodeText(e.what());}}
  else if(resizeDetecting_)status_=task->phase()==ImageResizeTask::Phase::Ready?U"未识别到像素倍率":U"像素倍率识别已取消或失败";
  else if(task->phase()==ImageResizeTask::Phase::Ready&&task->commit(currentDocument())){status_.clear();fitCanvas();}else status_=U"倍率缩放已取消或失败";
  quickResize_=resizeDetecting_=false;imageResizeTimer_.stop();setImageResizeBusyControls();refresh();return;
 }
 if(resizeDetecting_){imageResizeTimer_.stop();imageResizeTask_.reset();resizeDetecting_=false;setImageResizeBusyControls();if(task->phase()!=ImageResizeTask::Phase::Ready)resizeDetectionStatus_=resizeText(*this,"imageResize.scaleDetectionError");else if(task->detectedScale()<=1)resizeDetectionStatus_=resizeText(*this,"imageResize.scaleNotDetected");else{const int scale=task->detectedScale();resizeWidth_=std::max(1,int(std::floor(double(currentDocument().width())/scale+.5)));resizeHeight_=std::max(1,int(std::floor(double(currentDocument().height())/scale+.5)));resizeMethodValue_=ImageInterpolation::Nearest;auto state=resizeForm(*this);state->percent[0]=state->percent[1]=std::max(1.,std::floor(100./scale+.5));resizeUpdating_=true;requestFocus();resizeUpdating_=false;updateResizeFields();resizeDetectionStatus_=resizeFound(*this,scale,resizeWidth_,resizeHeight_);}refresh();return;}
 const bool applied=task->phase()==ImageResizeTask::Phase::Ready&&task->commit(currentDocument());
 imageResizeTimer_.stop();imageResizeTask_.reset();setImageResizeBusyControls();if(applied){status_.clear();fitCanvas();resolve(false);}else{status_=resizeText(*this,"native.imageResize.failed")+unicodeText(task->error().empty()?"Image resize cancelled":task->error());invalidate();}
}
void Editor::waitImageResizeForSmoke(){const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(30);while(imageResizeTask_&&std::chrono::steady_clock::now()<until){tickImageResize();Sleep(1);}if(imageResizeTask_)throw std::runtime_error("Image resize worker timed out");}
}
