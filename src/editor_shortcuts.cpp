#include "editor.h"
#include "editor_canvas_references.h"
#include "pixel_text_area.h"
#include "layer_quick_actions_dialog.h"
#include "tool_property_popup.h"
#include "preview_panel.h"
#include "ui_frame_capture.h"
#include "free_tile_instances_panel.h"
#include "tileset_management_panel.h"
#include "shortcut_io.h"
#include "shortcut_dialog.h"
#include <fstream>
#include <sstream>
namespace moon::editor {
bool toggleTemporaryColumn(Editor&,int);void closeTemporaryColumn(Editor&);
// app-tools-shortcuts + activeToolShortcutFor: cycle from the actual current
// tool/subtype, including changes made through the rail or another binding.
std::string nextShortcutTool(const std::vector<std::string>& candidates,const std::string& rail){
 if(candidates.empty())return {};
 static const std::map<std::string,std::string> targets{
  {"selection.rectangle","tool.selection"},{"selection.brush","tool.selection"},{"selection.ellipse","tool.selection.ellipse"},{"selection.lasso","lasso"},{"selection.polygon-lasso","polygonLasso"},{"selection.magic","magic"},
  {"shape.rectangle-outline","tool.shape.rectangleOutline"},{"shape.rectangle","tool.shape.rectangle"},{"shape.ellipse-outline","tool.shape.ellipseOutline"},{"shape.ellipse","tool.shape.ellipse"},{"shape.freeform","tool.shape.freeform"},{"shape.polygon","tool.shape.polygon"},
  {"line.line","tool.line"},{"line.curve","tool.curve"},{"move.move","tool.move"},{"move.slice","tool.slice"},{"fill.bucket","tool.fill"},{"fill.gradient","tool.fill.gradient"},{"magic-eraser","tool.magicEraser"}
 };
 const auto mapped=targets.find(rail);const auto active=mapped==targets.end()?"tool."+rail:mapped->second;
 const auto at=std::find(candidates.begin(),candidates.end(),active);
 return at==candidates.end()?candidates.front():candidates[(std::size_t(at-candidates.begin())+1)%candidates.size()];
}

std::string Editor::shortcutCommand(const std::string& id)const{if((id=="outlineSelectionInside"||id=="closeDocument")&&menuCommands_.connected(id))return id;if(const auto* d=shortcuts::find(id);d&&d->group=="brushes"&&menuCommands_.connected(id))return id;if((id=="saveWorkspaceLayout"||id=="openWorkspaceManager"||id=="resetWorkspaceLayout"||id=="addFreeTileSource"||id=="openFreeTileSourceProperties"||id=="deleteTilesetSelection")&&menuCommands_.connected(id))return id;for(const auto& e:menus::catalog())if(!e.group&&(id==e.shortcutId||id==e.id)&&menuCommands_.connected(e.id))return e.id;return {};}
bool Editor::shortcutSupported(const std::string& id)const{const auto* d=shortcuts::find(id);if(!d)return false;if(d->held){if(id=="lineConnectionMode"||id=="constrainLineDirections"||id=="copySelectionContent"||id=="addToSelection"||id=="proportionalSelectionTransform"||id=="integerSelectionScale"||id=="snapSelectionRotation"||id=="addForegroundToPalette"||id=="copyLayerOnDrag"||id=="constrainAxis"||id=="brushSizeAdjust"||id=="brushSizeWheelAdjust"||id=="snapViewRotation"||id=="resetViewRotation")return true;if(id.size()>6&&id.substr(id.size()-6)==".quick")return shortcutSupported(id.substr(0,id.size()-6));return false;}if(!shortcutCommand(id).empty())return true;static const std::set<std::string> extra{"popupColorPanel","popupPalettePanel","popupLayersPanel","popupPreviewPanel","popupTilesetPanel","popupBrushLibraryPanel","openHome","swapForegroundBackground","convertColorMode","toggleSelectedLayerVisibility","toggleSelectedLayerLock","togglePaletteEditLock","extractPaletteColors","togglePaletteColorSync","reversePaletteColors","createPaletteGradient","createPaletteHueGradient","sortPaletteHue","sortPaletteSaturation","sortPaletteBrightness","sortPaletteLuminance","sortPaletteRed","sortPaletteGreen","sortPaletteBlue","sortPaletteAlpha","paletteSortAscending","paletteSortDescending","paletteSwatchTiny","paletteSwatchSmall","paletteSwatchMedium","paletteSwatchLarge","paletteSwatchHuge","savePalette","openPaletteFolder","refreshPalettes","viewZoom100","viewZoom200","viewZoom400","viewZoom800","viewZoom3200","selectionModeReplace","selectionModeAdd","selectionModeSubtract","selectionModeIntersect","togglePerfectPixels","toggleContiguous","toggleSmartClosure","toggleRoundedCorners","toggleFixedRatio","toggleMoveAutoSelect","toggleSymmetryHorizontal","toggleSymmetryVertical","toggleSymmetryDiagonalUp","toggleSymmetryDiagonalDown","toggleSymmetryRotational","resetSymmetryCenter","tilemapModeEdit","tilemapModeCreate","tilemapModeHybrid","tilemapModePaint","freeTileModeEdit","freeTileModePaint","showOnlyFreeTileInstance","rotateFreeTileInstance90","mirrorFreeTileInstanceHorizontal","mirrorFreeTileInstanceVertical","deleteFreeTileInstances","openFreeTileInstanceProperties","copyAnimationFrames","pasteAnimationFrames","pasteAnimationCels","connectAnimationCels","disconnectAnimationCels","enableAnimationFrames","disableAnimationFrames","toggleAnimationFramesDisabled","toggleOnionSkin","openLayerSettings","createAnimationLoopSection","openAnimationFrameProperties","playAnimationLoopSection","openAnimationLoopSectionProperties","deleteAnimationLoopSection","openAnimationCelProperties","animationPlaybackOnce","animationPlaybackAll","animationPlaybackTag","toggleAnimationReturnToStart","animationPlaybackSpeed025","animationPlaybackSpeed050","animationPlaybackSpeed100","animationPlaybackSpeed150","animationPlaybackSpeed200","animationPlaybackSpeed300","copyAnimationMasks","pasteAnimationMasks","connectAnimationMasks","disconnectAnimationMasks","toggleAnimationMask","tool.magicEraser","tool.smooth","tool.liquify","tool.airbrush","tool.slice","selectAllSlices","openAutoSlice","openSliceProperties","tool.rotate","tool.text","tool.move","tool.pencil","tool.eraser","tool.selection","tool.selection.ellipse","lasso","polygonLasso","magic","tool.hand","tool.shape","tool.line","tool.shape.rectangleOutline","tool.shape.rectangle","tool.shape.ellipseOutline","tool.shape.ellipse","tool.shape.polygon","tool.shape.freeform","tool.curve","tool.fill","tool.fill.gradient","tool.eyedropper","tool.zoom","deleteSelection","copyAnimationCel","brushSizeDecrease","brushSizeIncrease","brushShapeRound","brushShapeSquare","brushShapeLine","addAnimationFrame","addLinkedAnimationFrame","addBlankAnimationFrame","deleteAnimationFrame","toggleAnimationPlayback","previousAnimationFrame","nextAnimationFrame"};return extra.count(id)!=0;}
void Editor::syncShortcutLabels(){for(const auto& e:menus::catalog()){if(!e.shortcutId||!*e.shortcutId)continue;const auto item=menuItems_.find(e.id);if(item==menuItems_.end())continue;const auto& keys=shortcuts::forId(shortcutBindings_,e.shortcutId);item->second->setShortcut(unicodeText(keys.empty()?"":keys.front()));}}
void Editor::initializeShortcuts(){if(!smoke_)try{const auto file=palettePreferencePath().parent_path()/"shortcuts-v2.json";if(std::filesystem::exists(file)){if(std::filesystem::file_size(file)>1024*1024)throw std::runtime_error("Shortcut JSON exceeds 1 MiB");std::ifstream in(file,std::ios::binary);if(!in)throw std::runtime_error("Cannot read shortcut settings");std::ostringstream text;text<<in.rdbuf();shortcutBindings_=shortcuts::decode(text.str());}}catch(const std::exception& e){shortcutReadable_=false;status_=U"快捷键读取失败："+unicodeText(e.what());}menuCommands_.bind("openShortcutSettings",{[this]{showShortcutSettings();},[this]{return pending_==Pending::None;},{}});shortcutDeferredTimer_.Tick.connect([this]{if(pending_!=Pending::None)return;if(deferredShortcuts_.empty()){shortcutDeferredTimer_.stop();return;}const auto next=deferredShortcuts_.front();if(documentOpen_&&next.first==currentDocument().identity()&&shortcutGestureBusy(next.second))return;deferredShortcuts_.erase(deferredShortcuts_.begin());if(documentOpen_&&next.first==currentDocument().identity())dispatchShortcutAction(next.second);if(deferredShortcuts_.empty())shortcutDeferredTimer_.stop();});syncShortcutLabels();}
std::u32string Editor::saveShortcuts(const shortcuts::Bindings& values){try{if(!smoke_){if(!shortcutReadable_)return U"原快捷键文件无法读取，未覆盖";const auto text=shortcuts::encode(values);std::filesystem::create_directories(palettePreferencePath().parent_path());writeExportBytesAtomic(palettePreferencePath().parent_path()/"shortcuts-v2.json",std::vector<std::uint8_t>(text.begin(),text.end()));}shortcutBindings_=values;syncShortcutLabels();refresh();return {};}catch(const std::exception& e){return U"快捷键保存失败："+unicodeText(e.what());}}
std::optional<std::string> Editor::shortcutImportFile(){wchar_t name[32768]{};OPENFILENAMEW dialog{};dialog.lStructSize=sizeof(dialog);dialog.lpstrFilter=L"JSON (*.json)\0*.json\0\0";dialog.lpstrFile=name;dialog.nMaxFile=32768;dialog.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;if(!GetOpenFileNameW(&dialog))return {};const auto file=std::filesystem::path(name);if(std::filesystem::file_size(file)>1024*1024)throw std::runtime_error("Shortcut JSON exceeds 1 MiB");std::ifstream in(file,std::ios::binary);if(!in)throw std::runtime_error("Cannot read shortcut file");std::ostringstream text;text<<in.rdbuf();return text.str();}
void Editor::shortcutExportFile(const std::string& text){wchar_t name[32768]=L"moonsprite-shortcuts.json";OPENFILENAMEW dialog{};dialog.lStructSize=sizeof(dialog);dialog.lpstrFilter=L"JSON (*.json)\0*.json\0\0";dialog.lpstrFile=name;dialog.nMaxFile=32768;dialog.lpstrDefExt=L"json";dialog.Flags=OFN_OVERWRITEPROMPT|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;if(GetSaveFileNameW(&dialog))writeExportBytesAtomic(std::filesystem::path(name),std::vector<std::uint8_t>(text.begin(),text.end()));}
void Editor::showShortcutSettings(bool verify){if(pending_!=Pending::None||shortcutDialogOpen_)return;for(int languagePass=0;languagePass<(verify?9:1);++languagePass){ShortcutDialog popup(font_,skin_,toolIcons_,shortcutBindings_,[this](const std::string& id){return shortcutSupported(id);},[this](const shortcuts::Bindings& values){return saveShortcuts(values);},[this]{return shortcutImportFile();},[this](const std::string& text){wchar_t name[32768]=L"moonsprite-shortcuts.json";OPENFILENAMEW dialog{};dialog.lStructSize=sizeof(dialog);dialog.lpstrFilter=L"JSON (*.json)\0*.json\0\0";dialog.lpstrFile=name;dialog.nMaxFile=32768;dialog.lpstrDefExt=L"json";dialog.Flags=OFN_OVERWRITEPROMPT|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;if(!GetSaveFileNameW(&dialog))return false;writeExportBytesAtomic(std::filesystem::path(name),std::vector<std::uint8_t>(text.begin(),text.end()));playExportSuccessSound();return true;},assets_.parent_path(),verify?languagePass:runtimePreferences_.index("general.language.Select"));popup.setDisplay(display(),false);const auto r=uiLogical(bounds());const auto floor=uiLogical(gfx::Rect(popup.minimumDialogSize(0)));const int width=std::max(floor.w,std::min(460,r.w-12)),height=std::max(floor.h,std::min(300,r.h-12));popup.setBounds(toDisplay({r.x+std::max(0,(r.w-width)/2),r.y+std::max(0,(r.h-height)/2),width,height}));ui::Timer timer(120,&popup);std::exception_ptr error;int stage=0;if(verify){timer.Tick.connect([&]{try{if(stage++==0){std::ofstream(assets_.parent_path()/"shortcuts-progress.txt",std::ios::app)<<"before-recorder\n";popup.smoke();std::ofstream(assets_.parent_path()/"shortcuts-progress.txt",std::ios::app)<<"after-recorder\n";return;}timer.stop();writeSmokeFrame(popup.display()->nativeSurface().get(),assets_.parent_path()/("shortcut-settings-language-"+std::to_string(languagePass)+".bmp"));popup.closeWindow(nullptr);}catch(...){error=std::current_exception();timer.stop();popup.closeWindow(nullptr);}});timer.start();}shortcutDialogOpen_=true;popup.openWindowInForeground();shortcutDialogOpen_=false;timer.stop();refresh();requestFocus();if(error)std::rethrow_exception(error);}}

bool Editor::runShortcutCommand(const std::string& id){if(pending_!=Pending::None||!shortcutSupported(id))return false;if(gradientPending_&&(id.rfind("tool.",0)==0||id=="lasso"||id=="polygonLasso"||id=="magic")){status_=U"请先应用或取消渐变";refresh();return true;}if(shortcutTemporaryRestore_){flushBrushSizePreferences();shortcutTemporaryRestore_();shortcutTemporaryRestore_={};shortcutTemporaryId_.clear();}const char* popupIds[]={"popupPalettePanel","popupColorPanel","popupLayersPanel","popupPreviewPanel","popupTilesetPanel","popupBrushLibraryPanel"};const int popupColumns[]={0,1,2,3,11,12};for(int i=0;i<6;++i)if(id==popupIds[i])return toggleTemporaryColumn(*this,popupColumns[i]);
if(getProperty("moonsprite.temporary-column-active"))closeTemporaryColumn(*this);
if(id=="openHome"){showHome(true);return true;}if(id=="swapForegroundBackground"){swapSharedColors();ink_=currentDocument().palette().primary;refresh();return true;}const bool working=documentOpen_&&!homeOpen_;if(working&&CanvasReferenceController::command(*this,id))return true;if(id=="copy"){if(working)copyEditorClipboard();return true;}if(id=="cut"){if(working)copyEditorClipboard(true);return true;}if(id=="paste"){if(working)pasteEditorClipboard();return true;}if(id=="undo"||id=="redo"){if(working)requestHistoryAction(id=="undo"?workspace::HistoryAction::Undo:workspace::HistoryAction::Redo);return true;}if(!working){const auto command=shortcutCommand(id);auto item=menuItems_.find(command);if(item!=menuItems_.end()&&item->second->available&&!item->second->available())return true;if(!command.empty())menuCommands_.invoke(command);return true;}
// app-document-shortcuts cycles rgba -> indexed -> grayscale -> rgba.
if(id=="convertColorMode"){
 const char* commands[]={"convertColorModeIndexed","convertColorModeGrayscale","convertColorModeRgba"};
 menuCommands_.invoke(commands[int(currentDocument().colorMode())]);refresh();return true;
}
// Legacy app-view-shortcuts toggles ISO; the menu entry selects ISO explicitly.
if(id=="toggleIsoView"){if(!historyGestureBusy()){currentView().isoViewEnabled=!currentView().isoViewEnabled;refresh();}return true;}
// PalettePanel shortcut handler: use the existing panel actions and document transactions.
const auto* definition=shortcuts::find(id);
if(definition&&definition->group=="color"&&id!="swapForegroundBackground"&&id!="addForegroundToPalette"){
 if(!columnShown(0)||currentDocument().active())return true;
 const char* sorts[]={"sortPaletteHue","sortPaletteSaturation","sortPaletteBrightness","sortPaletteLuminance","sortPaletteRed","sortPaletteGreen","sortPaletteBlue","sortPaletteAlpha"};
 for(int i=0;i<8;++i)if(id==sorts[i]){currentDocument().sortPaletteColors(Document::PaletteSortMode(i),paletteSortDescending_);refresh();return true;}
 const char* sizes[]={"paletteSwatchTiny","paletteSwatchSmall","paletteSwatchMedium","paletteSwatchLarge","paletteSwatchHuge"};
 for(int i=0;i<5;++i)if(id==sizes[i]){chooseSwatchSize(i,!smoke_);return true;}
 if(id=="togglePaletteEditLock")togglePaletteLock();
 else if(id=="extractPaletteColors")openPaletteExtraction();
 else if(id=="togglePaletteColorSync")choosePaletteSynchronization(!syncPaletteColors_);
 else if(id=="reversePaletteColors"){currentDocument().reversePaletteColors();refresh();}
 else if(id=="createPaletteGradient"||id=="createPaletteHueGradient"){if(paletteGradientSlots().size()>=2)applyPaletteGradient(id=="createPaletteHueGradient");}
 else if(id=="paletteSortAscending"||id=="paletteSortDescending")choosePaletteSortDirection(id=="paletteSortDescending");
 else if(id=="savePalette")openPaletteSave();
 else if(id=="openPaletteFolder"){if(!storedPaletteActions_.empty())storedPaletteActions_[0]->Click();}
 else if(id=="refreshPalettes")refreshStoredPalettes();
 return true;
}
// Legacy handleSelectionShortcuts targets preview under the pointer first,
// otherwise the canvas pointer, or preserves the canvas pan when outside it.
const std::pair<const char*,double> zoomCommands[]={{"viewZoom100",1},{"viewZoom200",2},{"viewZoom400",4},{"viewZoom800",8},{"viewZoom3200",32}};
for(const auto& command:zoomCommands)if(id==command.first){
 const auto pointer=paletteMousePosition_;
 if(pointer&&previewPanel_&&previewPanel_->isVisible()&&columnShown(3)&&previewPanel_->bounds().contains(*pointer)){
   bool previewOwns=false;for(auto widget=frontWidgetAt(*pointer,false);widget;widget=widget->parent())if(widget==previewPanel_){previewOwns=true;break;}
   if(previewOwns){previewPanel_->zoomPreviewTo(command.second,*pointer);return true;}
 }
 const auto anchor=pointer&&canvasOwnsPointer(*pointer)?*pointer:canvasDocumentToDisplay({currentDocument().width()/2.,currentDocument().height()/2.});
 setCanvasZoom(anchor,command.second);return true;
}
// Legacy handleSelectionShortcuts switches to selection, retains its kind,
// then sets the requested mode through the same controls as the properties bar.
const char* selectionModes[]={"selectionModeReplace","selectionModeAdd","selectionModeSubtract","selectionModeIntersect"};
for(int i=0;i<4;++i)if(id==selectionModes[i]){
 if(currentDocument().active()&&!currentDocument().floating())return true;
 useSelectionTool();
 if(currentTools().selectionTool){currentTools().rotateTool=false;selectionModeButtons_[i]->Click();refresh();}
 return true;
}
// Legacy app-tools-shortcuts gates these commands by the actual tool kind.
// Reuse property-button callbacks so UI state and preference writes stay shared.
if(id=="togglePerfectPixels"||id=="toggleContiguous"||id=="toggleSmartClosure"||id=="toggleRoundedCorners"||id=="toggleFixedRatio"||id=="toggleMoveAutoSelect"){
 if(currentDocument().active())return true;
 const auto tool=activeRailTool();
 const bool magic=tool=="selection.magic",erase=tool=="magic-eraser",bucket=tool=="fill.bucket";
 const bool rectangle=tool=="shape.rectangle"||tool=="shape.rectangle-outline";
 if(id=="togglePerfectPixels"){
   if(tool=="pencil"||tool=="eraser"||tool=="line.line"||tool=="line.curve")perfectPixelsButton_->Click();
 }else if(id=="toggleContiguous"){
   if(magic||erase)wandContiguousButton_->Click();
   else if(bucket)fillContiguousButton_->Click();
   else if(tool=="fill.gradient")gradientContiguous_->Click();
 }else if(id=="toggleSmartClosure"){
   if((magic&&currentTools().wandOptions.contiguous)||(erase&&currentTools().magicEraserContiguous))wandGapButton_->Click();
   else if(bucket&&currentTools().fillOptions.contiguous)fillGapButton_->Click();
 }else if(id=="toggleRoundedCorners"){
   if(tool=="selection.rectangle")selectionRoundedButton_->Click();
   else if(rectangle)shapeRoundedButton_->Click();
 }else if(id=="toggleFixedRatio"){
   if(rectangle||tool=="shape.ellipse"||tool=="shape.ellipse-outline"){
     // Legacy shortcut enables a new 1:1 ratio, not the last disabled ratio.
     if(!currentTools().shapeRatio)currentTools().shapeRatioWidth=currentTools().shapeRatioHeight=1;
     shapeRatioButton_->Click();
   }
 }else if(moveOptions_[0])moveOptions_[0]->Click();
 return true;
}
// Legacy app-tools-shortcuts uses the same setters as the tool-property buttons.
const char* symmetryCommands[]={"toggleSymmetryHorizontal","toggleSymmetryVertical","toggleSymmetryDiagonalUp","toggleSymmetryDiagonalDown","toggleSymmetryRotational"};
for(int i=0;i<5;++i)if(id==symmetryCommands[i]){toggleSymmetry(i);return true;}
if(id=="resetSymmetryCenter"){if(!currentDocument().active()){currentDocument().setSymmetryCenter(defaultSymmetryCenter(currentDocument().width(),currentDocument().height()));refresh();}return true;}
// Legacy useLayerPanelShortcuts dispatches dedicated timeline commands
// directly, independently of generic clipboard focus precedence.
// Brush library commands operate on resources/preferences without resetting the active brush.
if(const auto* d=shortcuts::find(id);d&&d->group=="brushes"){const auto command=shortcutCommand(id);if(!command.empty())menuCommands_.invoke(command);return true;}
// Legacy TilesetPanel owns two mode command families. Route them through
// the same session setters as its existing buttons, without cancelling an
// unrelated edit or creating content history for a mode-only action.
if(id=="tilemapModeEdit"||id=="tilemapModeCreate"||id=="tilemapModeHybrid"||id=="tilemapModePaint"||id=="freeTileModeEdit"||id=="freeTileModePaint"){
 if(!tilesetPanel_||!tilesetPanel_->isVisible()||currentDocument().active()||tilesetPanel_->selectedTilesetId().empty())return true;
 const bool free=id=="freeTileModeEdit"||id=="freeTileModePaint";
 if(free){if(tilesetPanel_->canAddSource())currentDocument().setFreeTilePaintMode(id=="freeTileModePaint");}
 else if(currentDocument().layer().kind!="free-tile")currentDocument().setTilemapMode(id=="tilemapModeEdit"?tiles::Mode::Edit:id=="tilemapModeCreate"?tiles::Mode::Create:id=="tilemapModeHybrid"?tiles::Mode::Hybrid:tiles::Mode::Paint);
 refresh();return true;
}
// Legacy FreeTileInstanceLayers shortcutCommandHandlerRef uses the primary
// entry for transforms/solo and the selected range for delete, just like its
// context menu. Reuse Document property/delete transactions and lock guards.
if(id=="showOnlyFreeTileInstance"||id=="rotateFreeTileInstance90"||id=="mirrorFreeTileInstanceHorizontal"||id=="mirrorFreeTileInstanceVertical"||id=="deleteFreeTileInstances"){
 if(!freeTileInstancesPanel_||!freeTileInstancesPanel_->isVisible()||currentDocument().active()||!currentDocument().freeTileInstanceView()||!currentDocument().freeTileCel().freeTiles)return true;
 const auto selected=currentDocument().selectedFreeTileInstances();auto target=currentDocument().primaryFreeTileInstance();if(target.empty()&&!selected.empty())target=selected.front();
 const auto& instances=currentDocument().freeTileCel().freeTiles->instances;const auto found=std::find_if(instances.begin(),instances.end(),[&](const auto& instance){return instance.id==target;});if(found==instances.end())return true;
 if(id=="showOnlyFreeTileInstance")currentDocument().showOnlyFreeTileInstance(target);
 else if(id=="deleteFreeTileInstances")currentDocument().deleteFreeTileInstances(std::find(selected.begin(),selected.end(),target)!=selected.end()?selected:std::vector<std::string>{target});
 else if(!found->locked){Document::FreeTileInstanceChanges changes;if(id=="rotateFreeTileInstance90")changes.rotation=(found->rotation+1)%4;else if(id=="mirrorFreeTileInstanceHorizontal")changes.flipHorizontal=!found->flipHorizontal;else changes.flipVertical=!found->flipVertical;currentDocument().setFreeTileInstanceProperties(target,changes);}
 refresh();return true;
}
if(id=="openFreeTileInstanceProperties"){if(freeTileInstancesPanel_)freeTileInstancesPanel_->openSelectedProperties();return true;}
if(id=="copyAnimationFrames"){copyTimelineFrames();return true;}
if(id=="pasteAnimationFrames"){pasteTimelineFrames();return true;}
if(id=="pasteAnimationCels"){pasteTimelineCels();return true;}
if(id=="connectAnimationCels"||id=="disconnectAnimationCels"){if(id=="connectAnimationCels")currentDocument().connectSelectedCels();else currentDocument().disconnectSelectedCels();refresh();return true;}
if(id=="enableAnimationFrames"||id=="disableAnimationFrames"||id=="toggleAnimationFramesDisabled"){updateFramesDisabled(id=="disableAnimationFrames",id=="toggleAnimationFramesDisabled");return true;}
if(id=="createAnimationLoopSection"){openLoopEditor();return true;}
if(id=="openAnimationFrameProperties"){openFramePropertiesFor(currentDocument().activeFrameIndex());return true;}
if(id=="openAnimationCelProperties"){const auto& selected=currentDocument().timelineSelection().cels;const auto* target=selected.empty()?currentDocument().timeline().findCel(currentDocument().layer().id,currentDocument().frame().id):currentDocument().timeline().findCelById(selected.front());if(target)showCelProperties(target->id);return true;}
if(id=="playAnimationLoopSection"||id=="openAnimationLoopSectionProperties"||id=="deleteAnimationLoopSection"){
 // Legacy shortcutLoopSection: exact selected range takes precedence over playhead.
 const auto& state=currentDocument().timeline().state();const auto& selected=currentDocument().selectedFrames();
 const timeline::LoopSection* section=nullptr;
 if(!selected.empty())for(const auto& candidate:state.loopSections){
  const auto range=timeline::loopRange(state,candidate);
  if(range.start<0||range.end<range.start||std::size_t(range.end-range.start+1)!=selected.size())continue;
  bool exact=true;for(int i=range.start;i<=range.end;++i)if(std::find(selected.begin(),selected.end(),state.frames[i].id)==selected.end()){exact=false;break;}
  if(exact){section=&candidate;break;}
 }
 if(!section)section=timeline::loopAtFrame(state,currentDocument().frame().id);
 if(!section)return true;
 const auto sectionId=section->id;
 if(id=="playAnimationLoopSection")startLoopPlayback(sectionId);
 else if(id=="openAnimationLoopSectionProperties")openLoopEditor(sectionId);
 else {currentDocument().deleteLoopSection(sectionId);if(currentPlayback().loop.current.sectionId==sectionId){currentPlayback().playing=false;currentPlayback().loop={};}refresh();}
 return true;
}
// app-layers-shortcuts: invert each direct target in order, with the active
// layer fallback even when groups are selected. Each legacy call is an edit.
if(id=="toggleSelectedLayerVisibility"||id=="toggleSelectedLayerLock"){
 auto layers=currentDocument().selectedDirectLayerIds();if(layers.empty())layers.push_back(currentDocument().layer().id);
 const auto groups=currentDocument().selectedGroupIds();layers.insert(layers.end(),groups.begin(),groups.end());
 const bool visibility=id=="toggleSelectedLayerVisibility";
 for(const auto& target:layers){
  const auto& state=currentDocument().timeline().state();
  const auto layer=std::find_if(state.layers.begin(),state.layers.end(),[&](const auto& value){return value.id==target;});
  const auto* group=currentDocument().findGroup(target);if(layer==state.layers.end()&&!group)continue;
  const bool value=visibility?(group?group->visible:layer->visible):(group?group->locked:layer->locked);
  if(visibility){currentDocument().beginVisibilityGesture();currentDocument().previewVisibilityGesture(target,!value);currentDocument().commitVisibilityGesture();}
  else{
   // Row-drag unlocking reveals ancestors; property shortcuts only change the
   // target's own flag. Preserve ancestors inside the existing transaction.
   std::vector<std::string> lockedAncestors;auto parent=group?group->parentGroupId:layer->groupId;
   while(parent){const auto* ancestor=currentDocument().findGroup(*parent);if(!ancestor)break;if(ancestor->locked)lockedAncestors.push_back(ancestor->id);parent=ancestor->parentGroupId;}
   currentDocument().beginLockGesture();currentDocument().previewLockGesture(target,!value);
   for(const auto& ancestor:lockedAncestors)currentDocument().previewLockGesture(ancestor,true);
   currentDocument().commitLockGesture();
  }
 }
 refresh();return true;
}
if(id=="openLayerSettings"){showLayerQuickActions();return true;}
if(id=="toggleOnionSkin"){if(!timelineHidden_)toggleOnion();return true;}
if(id=="animationPlaybackOnce"){playOnceMode();return true;}
if(id=="animationPlaybackAll"){setPlaybackLoopMode(true);return true;}
if(id=="animationPlaybackTag"){setPlaybackTagMode();return true;}
if(id=="toggleAnimationReturnToStart"){currentPlayback().returnToStart=!currentPlayback().returnToStart;savePlaybackPreferences();refresh();return true;}
// Legacy app-layers-shortcuts: one explicit command/rate mapping.
static constexpr std::pair<const char*,double> playbackRates[]{
 {"animationPlaybackSpeed025",.25},{"animationPlaybackSpeed050",.5},
 {"animationPlaybackSpeed100",1},{"animationPlaybackSpeed150",1.5},
 {"animationPlaybackSpeed200",2},{"animationPlaybackSpeed300",3}
};
for(const auto& command:playbackRates)if(id==command.first){setPlaybackRate(command.second);return true;}
if(id=="copyAnimationMasks"){copyMaskTimeline();return true;}
if(id=="pasteAnimationMasks"){if(!currentView().maskSlots.empty()){const auto target=currentView().maskSlots.back();pasteMaskTimeline(target.first,target.second);}return true;}
if(id=="connectAnimationMasks"||id=="disconnectAnimationMasks"){currentDocument().linkAttachedMasks(currentView().maskSlots,id=="disconnectAnimationMasks");refresh();return true;}
if(id=="toggleAnimationMask"){
 // Legacy toggleShortcutAnimationMask uses the first selected mask/cel,
 // then the first selected group, and finally the active ordinary layer.
 std::optional<Document::MaskSlotKey> target;
 if(!currentView().maskSlots.empty())target=currentView().maskSlots.front();
 else if(!currentDocument().timelineSelection().cels.empty())if(const auto* c=currentDocument().timeline().findCelById(currentDocument().timelineSelection().cels.front()))target=Document::MaskSlotKey{c->layerId,c->frameId};
 if(!target&&!currentView().virtualSlots.empty())target=Document::MaskSlotKey{currentView().virtualSlots.front().rowId,currentView().virtualSlots.front().frameId};
 const auto group=currentDocument().selectedGroupIds().empty()?currentDocument().selectedGroupId():std::optional<std::string>(currentDocument().selectedGroupIds().front());
 if(!target)target=Document::MaskSlotKey{group.value_or(currentDocument().layer().id),currentDocument().frame().id};
 const auto owner=target->first,frame=target->second;const bool isGroup=currentDocument().findGroup(owner)!=nullptr;
 if(timeline::resolvedMask(currentDocument().timeline().state(),owner,frame)){
  if(currentDocument().deleteAttachedMask(owner,frame)){currentView().maskSlots.erase(std::remove(currentView().maskSlots.begin(),currentView().maskSlots.end(),*target),currentView().maskSlots.end());if(currentView().maskSlots.empty())currentView().maskAnchor.reset();}
 }else if(currentDocument().createAttachedMask(owner,frame,isGroup))selectMaskSlot(owner,frame);
 refresh();return true;
}
if(id=="deleteLayer"){if(sliceTool()&&!paletteFocused_&&!currentDocument().selectedSliceIds().empty())currentDocument().deleteSlices(currentDocument().selectedSliceIds());else deleteWorkspaceContent(true);refresh();return true;}if(id=="deleteSelection"){if(sliceTool()&&!paletteFocused_)currentDocument().deleteSlices(currentDocument().selectedSliceIds());else deleteWorkspaceContent(true);refresh();return true;}if(id=="copyAnimationCel"){if(!paletteFocused_&&!currentDocument().selection()&&!currentDocument().timelineSelection().cels.empty())copyTimelineCels();return true;}
if(id=="addAnimationFrame"||id=="addBlankAnimationFrame"||id=="addLinkedAnimationFrame"||id=="deleteAnimationFrame"){if(columnShown(2)){if(id=="addLinkedAnimationFrame"){currentPlayback().playing=false;currentDocument().addLinkedFrame(currentView().frameSelection);refresh();}else if(id=="deleteAnimationFrame")deleteTimelineItems();else frameAction(id=="addAnimationFrame"?1:0);}return true;}
if(id=="toggleAnimationPlayback"){if(columnShown(2)&&currentDocument().timeline().state().frames.size()>1&&!currentDocument().selection()&&!celNavigationBlocked())togglePlayback();return true;}if(id=="previousAnimationFrame"||id=="nextAnimationFrame"){if(columnShown(2)&&!celNavigationBlocked())keyboardStepFrame(id=="previousAnimationFrame"?-1:1);return true;}if(id=="createBrushFromSelection"){if(currentDocument().selection())menuCommands_.invoke("createBrushFromSelection");else beginTemporaryBrushCapture();return true;}
if(id=="brushSizeDecrease"||id=="brushSizeIncrease"){
 if(!smoothDragging_&&(modifierBrushSupported()||currentTools().shapeTool))
  setModifierBrushSize(modifierBrushSize()+(id=="brushSizeIncrease"?1:-1));
 return true;
}
if(id=="brushShapeRound"||id=="brushShapeSquare"||id=="brushShapeLine"){
 // setBrushImage(null) clears the temporary image marker as well as the stamp.
 currentTools().pencilImageBrushId.clear();currentTools().pencilImageBrush.reset();currentTools().temporaryBrushActive=false;currentTools().fillPattern.brushes.clear();currentTools().fillPatternCandidates.clear();currentTools().fillImageName.clear();
 const auto shape=BrushShape(id=="brushShapeRound"?0:id=="brushShapeSquare"?1:2);
 if(currentTools().smoothTool){currentTools().smoothBrush.shape=shape;saveSmoothPreferences();}
 else currentTools().brushProfiles[currentTools().eraser?1:0].shape=shape;
 // Legacy setBrushTexture('solid') is separate from its brush dither setting.
 currentTools().fillPattern.texture=FillTexture::Solid;
 saveBrushPreferences();refresh();return true;
}
if(id=="selectAllSlices"||id=="openAutoSlice"||id=="openSliceProperties")return runToolCommand(id);
if(id.rfind("tool.",0)==0||id=="lasso"||id=="polygonLasso"||id=="magic"){if(!paletteFocused_)return runToolCommand(id);return true;}
const auto command=shortcutCommand(id);if(command.empty())return false;auto item=menuItems_.find(command);if(item!=menuItems_.end()&&item->second->available&&!item->second->available())return true;if(command!="undo"&&command!="redo"&&command!="pasteAsNewDocument"&&command!="openAbout"&&!gradientIoCommand(command))cancelStroke();menuCommands_.invoke(command);refresh();return true;}
bool Editor::runToolCommand(const std::string& id){
// Legacy setTool checks the canvas gesture lock/pending gradient before mutation.
const bool toolRequest=id.rfind("tool.",0)==0||id=="lasso"||id=="polygonLasso"||id=="magic";
if(toolRequest&&(historyGestureBusy()||gradientPending_))return true;
// Legacy setTool returns before touching an already active liquify session.
if(id=="tool.liquify"&&currentTools().liquifyTool)return true;
if(id=="tool.rotate"){currentDocument().commitFloatingPaste();cancelStroke();currentTools().liquifyTool=false;currentTools().liquifyReset.position.reset();currentTools().smoothTool=false;currentTools().airbrushTool=false;currentTools().textTool=currentTools().moveTool=currentTools().selectionTool=currentTools().shapeTool=currentTools().eyedropperTool=currentTools().zoomTool=currentTools().gradientTool=currentTools().fillTool=currentTools().handTool=false;currentTools().rotateTool=true;refresh();return true;}
if(id=="tool.text"){useTextTool();return true;}
if(id=="tool.slice"){useSliceTool();return true;}if(id=="selectAllSlices"){currentDocument().selectAllSlices();refresh();return true;}if(id=="openAutoSlice"){showAutomaticSlices();return true;}if(id=="openSliceProperties"){showSliceProperties();return true;}
if(id=="tool.move"){useMoveTool();return true;}
if(id=="tool.pencil"||id=="tool.eraser"||id=="tool.hand"){currentDocument().commitFloatingPaste();cancelStroke();currentTools().liquifyTool=false;currentTools().liquifyReset.position.reset();currentTools().smoothTool=false;currentTools().airbrushTool=false;currentTools().rotateTool=false;currentTools().textTool=false;currentTools().moveTool=false;currentTools().selectionTool=currentTools().shapeTool=currentTools().eyedropperTool=currentTools().zoomTool=currentTools().gradientTool=currentTools().fillTool=false;currentTools().handTool=id=="tool.hand";currentTools().eraser=id=="tool.eraser";updateNavigationCursor();refresh();return true;}
if(id=="tool.selection"||id=="tool.selection.ellipse"||id=="lasso"||id=="polygonLasso"||id=="magic"){useSelectionTool(id=="tool.selection"?0:id=="tool.selection.ellipse"?1:id=="lasso"?2:id=="polygonLasso"?3:4);return true;}
if(id=="tool.shape"||id=="tool.line"||id=="tool.shape.rectangleOutline"||id=="tool.shape.rectangle"||id=="tool.shape.ellipseOutline"||id=="tool.shape.ellipse"||id=="tool.shape.polygon"||id=="tool.shape.freeform"||id=="tool.curve"){useShapeTool(id=="tool.curve"?ShapeKind::Curve:id=="tool.shape.freeform"?ShapeKind::Freeform:id=="tool.shape.polygon"?ShapeKind::Polygon:id=="tool.line"?ShapeKind::Line:id=="tool.shape.rectangleOutline"?ShapeKind::RectangleOutline:id=="tool.shape.ellipseOutline"?ShapeKind::EllipseOutline:id=="tool.shape.ellipse"?ShapeKind::Ellipse:id=="tool.shape"?(currentTools().shapeToolKind):ShapeKind::Rectangle);return true;}
if(id=="tool.magicEraser"){useMagicEraserTool();return true;}if(id=="tool.smooth"){useSmoothTool();return true;}if(id=="tool.liquify"){cancelStroke();currentTools().rotateTool=currentTools().textTool=currentTools().moveTool=currentTools().selectionTool=currentTools().shapeTool=currentTools().eyedropperTool=currentTools().zoomTool=currentTools().gradientTool=currentTools().fillTool=currentTools().handTool=currentTools().eraser=currentTools().smoothTool=currentTools().airbrushTool=false;currentTools().liquifyTool=true;currentTools().liquifyReset={};toolRowScroll_=0;refresh();return true;}if(id=="tool.airbrush"){useAirbrushTool();return true;}if(id=="tool.fill"){useFillTool();return true;}if(id=="tool.fill.gradient"){useGradientTool();return true;}if(id=="tool.eyedropper"){useEyedropperTool();return true;}if(id=="tool.zoom"){useZoomTool();return true;}
return false;
}
bool Editor::shortcutGestureBusy(const std::string& id)const{
 // A stationary gradient is a pending IO decision. The existing resolver must
 // receive it; only a live drag/capture should keep that decision queued.
 if(gradientPending_&&gradientIoCommand(id))return currentDocument().strokeActive()||hasCapture()||selectionDragging_||floatingDragging_||shapeDragging_||gradientDragging_||fillDragging_||navigation_.zoomDragging_;
 return historyGestureBusy();
}
void Editor::dispatchShortcutAction(const std::string& id){
 if(documentOpen_&&!homeOpen_&&(id=="undo"||id=="redo")){
  requestHistoryAction(id=="undo"?workspace::HistoryAction::Undo:workspace::HistoryAction::Redo);return;
 }
 if(documentOpen_&&shortcutGestureBusy(id)){
  deferredShortcuts_.push_back({currentDocument().identity(),id});shortcutDeferredTimer_.start();return;
 }
 runShortcutCommand(id);
}
int Editor::routeShortcutMessage(ui::Message* msg){if(msg->type()!=ui::kKeyDownMessage)return 0;auto key=static_cast<ui::KeyMessage*>(msg);auto focus=ui::Manager::getDefault()->getFocus();if(shortcutDialogOpen_)return 2;if(pending_!=Pending::None)return 0;if(dynamic_cast<ui::Entry*>(focus)||dynamic_cast<PixelTextArea*>(focus))return 2;const auto chord=shortcuts::keyboardText(*key);if(!shortcuts::recordableBinding("undo",chord))return 0;
if(referencePanel_&&referencePanel_->owns(focus)){if(shortcuts::matches(shortcutBindings_,"paste",chord)&&!key->repeat())referencePanel_->pasteReference();return 2;}
if(focus&&focus->window()!=window())return 2;
if(key->scancode()==ui::kKeyEnter&&(gradientDragging_||gradientPending_||selectionDragging_||floatingDragging_||shapeDragging_||currentDocument().selection()||dynamic_cast<ui::Button*>(focus)))return 0;
std::vector<std::string> candidates;for(const auto& d:shortcuts::catalog())if(!d.held&&shortcutSupported(d.id)&&shortcuts::matches(shortcutBindings_,d.id,chord)){if(d.id=="deselect"&&(!currentDocument().selection()||paletteFocused_))continue;if(d.id=="copyAnimationCel"&&(currentDocument().selection()||paletteFocused_))continue;candidates.push_back(d.id);}
if(!candidates.empty()){std::string id=candidates.front();if(candidates.size()>1&&std::all_of(candidates.begin(),candidates.end(),[](const auto& v){return shortcuts::find(v)->cycling;})){id=nextShortcutTool(candidates,activeRailTool());}if(key->repeat()&&id!="undo"&&id!="redo"&&id!="brushSizeDecrease"&&id!="brushSizeIncrease")return 1;dispatchShortcutAction(id);return 1;}
for(const auto& d:shortcuts::catalog())if(d.held&&shortcutSupported(d.id)&&shortcuts::matches(shortcutBindings_,d.id,chord))return 1;const auto initial=shortcuts::defaults();for(const auto& d:shortcuts::catalog())if(!d.held&&shortcutSupported(d.id)&&shortcuts::matches(initial,d.id,chord))return 1;return 0;}

void Editor::smokeShortcutSettings(){smoke_=true;
 auto trace=[this](const char* stage){std::ofstream(assets_.parent_path()/"shortcuts-progress.txt",std::ios::app)<<stage<<'\n';};trace("begin");
if(std::wstring(GetCommandLineW()).find(L"--palette-shortcuts-check")!=std::wstring::npos){
 const auto bindings=shortcutBindings_;const auto lock=paletteLocked_,sync=syncPaletteColors_,descending=paletteSortDescending_;const int size=swatchSize_;
 auto require=[](bool ok,const char* why){if(!ok)throw std::runtime_error(why);};
 auto send=[&](const char* id,int repeat=0){require(shortcutSupported(id),"Palette shortcut unavailable");shortcutBindings_.clear();shortcuts::assign(shortcutBindings_,id,"F8");requestFocus();ui::KeyMessage event(ui::kKeyDownMessage,ui::kKeyF8,ui::kKeyNoneModifier,0,repeat);require(routeShortcutMessage(&event)==1,"Palette shortcut route");};
 homeOpen_=false;documentOpen_=true;pending_=Pending::None;dockColumn(0,panels::Dock::Left);refresh();
 smokePaletteSort();replaceDocumentForSmoke(Document(2,1));currentDocument().applyExtractedPalette({0xff112233,0xff445566,0xff778899});currentDocument().markSaved();refresh();
 const auto pixels=currentDocument().pixels();const auto history=currentDocument().historySize();
 send("togglePaletteEditLock");require(paletteLocked_!=lock,"Palette lock shortcut");send("togglePaletteEditLock",1);require(paletteLocked_!=lock,"Palette lock repeated");send("togglePaletteEditLock");require(paletteLocked_==lock,"Palette unlock shortcut");
 send("togglePaletteColorSync");require(syncPaletteColors_!=sync,"Palette sync shortcut");send("togglePaletteColorSync");
 const char* sizes[]={"paletteSwatchTiny","paletteSwatchSmall","paletteSwatchMedium","paletteSwatchLarge","paletteSwatchHuge"};for(int i=0;i<5;++i){send(sizes[i]);require(swatchSize_==i,"Palette swatch size shortcut");}
 require(currentDocument().historySize()==history&&currentDocument().pixels()==pixels&&!currentDocument().dirty(),"Palette preferences changed artwork/history");
 const auto before=paletteSaveColors();send("reversePaletteColors");const auto after=paletteSaveColors();require(after==std::vector<Pixel>({0xff778899,0xff445566,0xff112233})&&currentDocument().historySize()==history+1,"Palette reverse shortcut/history");currentDocument().undo();require(paletteSaveColors()==before,"Palette reverse undo");currentDocument().redo();require(paletteSaveColors()==after,"Palette reverse redo");
 send("extractPaletteColors");require(pending_!=Pending::None,"Palette extraction dialog shortcut");resolve(false);require(paletteSaveColors()==after,"Extraction cancel changed palette");
 send("savePalette");require(pending_==Pending::PaletteSave,"Palette save dialog shortcut");resolve(false);require(paletteSaveColors()==after,"Save cancel changed palette");
 const auto h=currentDocument().historySize();currentDocument().clearPaletteSelection();send("createPaletteGradient");send("createPaletteHueGradient");require(currentDocument().historySize()==h,"Unselected palette gradient changed history");
 // Both gradient shortcuts reach the selected slot range, including undo and redo.
 const bool manual=paletteManual_;paletteManual_=false;paletteBoxRange_.reset();
 for(bool hue:{false,true}){
  replaceDocumentForSmoke(Document(1,1));currentDocument().applyExtractedPalette({0xff0000ff,0xff00ff00,0xffff0000});const auto ids=currentDocument().palette().order();currentDocument().selectPalette(ids.front());currentDocument().selectPalette(ids.back(),true);refresh();
  const auto old=paletteSaveColors();const auto h=currentDocument().historySize();send(hue?"createPaletteHueGradient":"createPaletteGradient");const auto result=paletteSaveColors();require(result==std::vector<Pixel>({0xff0000ff,hue?0xffff00ffu:0xff800080u,0xffff0000})&&currentDocument().historySize()==h+1,"Palette gradient shortcut pixels/history");currentDocument().undo();require(paletteSaveColors()==old,"Palette gradient shortcut undo");currentDocument().redo();require(paletteSaveColors()==result,"Palette gradient shortcut redo");
 }
 paletteManual_=manual;
 const auto revision=currentDocument().revision();
 homeOpen_=true;send("reversePaletteColors");require(currentDocument().revision()==revision,"Palette shortcut changed home document");homeOpen_=false;
 runShortcutCommand("tool.pencil");currentDocument().deselectPixels();currentDocument().beginStroke({0,0},0xffabcdef);send("reversePaletteColors");require(currentDocument().active()&&!deferredShortcuts_.empty(),"Palette shortcut cancelled active drawing");currentDocument().cancelStroke();deferredShortcuts_.clear();shortcutDeferredTimer_.stop();
 // Reuse the established gradient content/history oracle as well.
 smokePaletteGradient();
 paletteLocked_=lock;choosePaletteSynchronization(sync);choosePaletteSortDirection(descending);chooseSwatchSize(size,false);shortcutBindings_=bindings;replaceDocumentForSmoke(Document());refresh();return;
}

if(std::wstring(GetCommandLineW()).find(L"--view-zoom-shortcuts-check")!=std::wstring::npos){
 const auto bindings=shortcutBindings_;const auto pointer=paletteMousePosition_;const auto rotation=currentView().rotation;const auto previewOpen=previewPanelOpen_;
 auto require=[](bool ok,const char* why){if(!ok)throw std::runtime_error(why);};
 setBounds(gfx::Rect(0,0,1280,960));homeOpen_=false;documentOpen_=true;paletteFocused_=false;replaceDocumentForSmoke(Document(64,48));currentDocument().beginStroke({1,1},0xff123456);currentDocument().commitStroke();currentDocument().undo();currentDocument().markSaved();currentView().rotation={};fitCanvas();refresh();
 const auto pixels=currentDocument().pixels();const auto history=currentDocument().historySize(),revision=currentDocument().revision();
 const std::pair<const char*,double> commands[]={{"viewZoom100",1},{"viewZoom200",2},{"viewZoom400",4},{"viewZoom800",8},{"viewZoom3200",32}};
 auto send=[&](const char* id,int repeat=0){require(shortcutSupported(id),"Zoom shortcut unavailable");shortcutBindings_.clear();shortcuts::assign(shortcutBindings_,id,"F8");requestFocus();ui::KeyMessage event(ui::kKeyDownMessage,ui::kKeyF8,ui::kKeyNoneModifier,0,repeat);require(routeShortcutMessage(&event)==1,"Zoom shortcut route");};
 for(const auto& command:commands){const auto anchor=canvasViewport().center();paletteMousePosition_=anchor;const auto before=canvasDocumentPoint(anchor);send(command.first);const auto after=canvasDocumentToDisplay(before);require(currentView().zoom==command.second,"Zoom shortcut wrong scale");require(std::abs(after.x-anchor.x)<=1&&std::abs(after.y-anchor.y)<=1,"Zoom shortcut lost pointer anchor");}
 paletteMousePosition_.reset();const auto center=canvasDocumentToDisplay({32,24});send("viewZoom200");require(currentView().zoom==2&&std::abs(canvasDocumentToDisplay({32,24}).x-center.x)<=1&&std::abs(canvasDocumentToDisplay({32,24}).y-center.y)<=1,"Zoom without pointer changed canvas pan");
 const auto unchanged=currentView().canvas;send("viewZoom3200",1);require(currentView().zoom==2&&currentView().canvas==unchanged,"Repeated zoom shortcut executed");
 for(auto pose:std::vector<view::Rotation>{{30,false,false},{30,true,false},{30,true,true}}){currentView().rotation=pose;fitCanvas();const auto anchor=canvasViewport().center();paletteMousePosition_=anchor;const auto before=canvasDocumentPoint(anchor);send("viewZoom400");const auto after=canvasDocumentToDisplay(before);require(std::abs(after.x-anchor.x)<=2&&std::abs(after.y-anchor.y)<=2,"Rotated mirrored zoom anchor changed");}
 currentView().rotation={};previewPanelOpen_=true;dockColumn(3,panels::Dock::Right);refresh();require(previewPanel_->isVisible(),"Preview zoom fixture hidden");previewPanel_->setBounds(gfx::Rect(bounds().x2()-300,bounds().y+120,280,240));paletteMousePosition_=previewPanel_->bounds().center();const auto mainCanvas=currentView().canvas;const auto mainZoom=currentView().zoom;
 for(const auto& command:commands){send(command.first);if(previewPanel_->previewZoom()!=command.second)throw std::runtime_error("Preview shortcut wrong scale expected="+std::to_string(command.second)+" actual="+std::to_string(previewPanel_->previewZoom())+" main="+std::to_string(currentView().zoom)+" top="+std::to_string(topFloatingColumnAt(*paletteMousePosition_))+" shown="+std::to_string(columnShown(3))+" hit="+(frontWidgetAt(*paletteMousePosition_,false)==previewPanel_?"preview":frontWidgetAt(*paletteMousePosition_,false)==this?"editor":"other")+" w="+std::to_string(previewPanel_->bounds().w)+" h="+std::to_string(previewPanel_->bounds().h));require(currentView().zoom==mainZoom&&currentView().canvas==mainCanvas,"Preview shortcut changed main canvas");}
 require(currentDocument().pixels()==pixels&&currentDocument().historySize()==history&&currentDocument().revision()==revision&&!currentDocument().dirty()&&currentDocument().canRedo(),"View zoom changed content/history/redo");
 homeOpen_=true;documentOpen_=false;send("viewZoom100");require(currentView().zoom==mainZoom,"Zoom shortcut executed without document");homeOpen_=false;documentOpen_=true;
 previewPanelOpen_=previewOpen;currentView().rotation=rotation;paletteMousePosition_=pointer;shortcutBindings_=bindings;replaceDocumentForSmoke(Document());refresh();return;
}
if(std::wstring(GetCommandLineW()).find(L"--selection-mode-shortcuts-check")!=std::wstring::npos){
 const auto bindings=shortcutBindings_;
 auto require=[](bool ok,const char* why){if(!ok)throw std::runtime_error(why);};
 const char* modes[]={"selectionModeReplace","selectionModeAdd","selectionModeSubtract","selectionModeIntersect"};
 homeOpen_=false;documentOpen_=true;paletteFocused_=false;replaceDocumentForSmoke(Document(8,8));currentDocument().beginStroke({0,0},0xff123456);currentDocument().commitStroke();currentDocument().undo();currentDocument().markSaved();fitCanvas();refresh();
 const auto pixels=currentDocument().pixels();const auto revision=currentDocument().revision(),history=currentDocument().historySize();
 auto send=[&](int mode,int repeat=0){require(shortcutSupported(modes[mode]),"Selection mode shortcut unavailable");shortcutBindings_.clear();shortcuts::assign(shortcutBindings_,modes[mode],"F8");requestFocus();ui::KeyMessage key(ui::kKeyDownMessage,ui::kKeyF8,ui::kKeyNoneModifier,0,repeat);require(routeShortcutMessage(&key)==1,"Selection mode shortcut not routed");};
 for(int kind=0;kind<6;++kind){
   useSelectionTool(kind);runShortcutCommand("tool.pencil");
   for(int mode=0;mode<4;++mode){send(mode);require(currentTools().selectionTool&&currentTools().selectionKind==kind&&currentTools().selectionMode==mode,"Selection mode did not preserve tool kind");for(int i=0;i<4;++i)require(selectionModeButtons_[i]->active==(i==mode),"Selection mode button mismatch");}
 }
 runShortcutCommand("tool.rotate");send(1);require(!currentTools().rotateTool&&currentTools().selectionTool&&activeRailTool()=="selection.brush","Selection mode did not leave rotation tool");
 runShortcutCommand("tool.pencil");send(2,1);require(!currentTools().selectionTool&&currentTools().selectionMode==1,"Repeated selection-mode key changed tool/mode");
 require(currentDocument().pixels()==pixels&&currentDocument().revision()==revision&&currentDocument().historySize()==history&&currentDocument().canRedo()&&!currentDocument().dirty(),"Mode-only shortcut changed content/history/redo");
 // Real rectangle gestures verify that the selected mode reaches existing mask logic.
 useSelectionTool(0);currentDocument().symmetryAxes={};currentView().rotation={};currentView().drawFromCanvasCenter=false;currentTools().selectionRounded=false;selectionPropertiesActive_=currentView().freeTransform=currentView().selectionPivotVisible=false;currentView().pivot.reset();currentView().pivotMask.reset();currentView().zoom=20;refresh();
 auto pointer=[&](ui::MessageType type,int x,int y,ui::KeyModifiers modifiers=ui::kKeyNoneModifier){ui::MouseMessage event(type,os::PointerType::Mouse,ui::kButtonLeft,modifiers,canvasDocumentToDisplay({x+.5,y+.5}));onProcessMessage(&event);};
 for(int mode=0;mode<4;++mode){
   quickSelectionPress_.reset();quickSelectionExplicitDouble_=false;currentDocument().symmetryAxes={};currentDocument().previewSelection(SelectionMask{2,2,3,3,{}});send(mode);
   pointer(ui::kMouseDownMessage,0,3);pointer(ui::kMouseMoveMessage,3,5);pointer(ui::kMouseUpMessage,3,5);
   for(int y=0;y<8;++y)for(int x=0;x<8;++x){const bool before=x>=2&&x<=4&&y>=2&&y<=4,drawn=x<=3&&y>=3&&y<=5;const bool expected=mode==0?drawn:mode==1?(before||drawn):mode==2?(before&&!drawn):(before&&drawn);if(selectionContains(currentDocument().selection(),x,y)!=expected)throw std::runtime_error("Selection-mode gesture mask mismatch mode="+std::to_string(mode)+" x="+std::to_string(x)+" y="+std::to_string(y)+" dragging="+std::to_string(selectionDragging_)+" move="+std::to_string(floatingDragging_)+" box="+std::to_string(selectionBoxDragging_)+" start="+std::to_string(selectionStart_.x)+","+std::to_string(selectionStart_.y)+" end="+std::to_string(selectionLast_.x)+","+std::to_string(selectionLast_.y)+" gesture="+std::to_string(gestureSelectionMode_)+" zoom="+std::to_string(currentView().zoom)+" mask="+(currentDocument().selection()?std::to_string(currentDocument().selection()->x)+","+std::to_string(currentDocument().selection()->y)+","+std::to_string(currentDocument().selection()->width)+","+std::to_string(currentDocument().selection()->height):"null"));}
   require(currentDocument().pixels()==pixels&&!currentDocument().dirty(),"Selection-mode gesture changed pixels/dirty");
   currentDocument().undo();require(selectionContains(currentDocument().selection(),4,2)&&!selectionContains(currentDocument().selection(),0,5),"Selection-mode undo lost old mask");currentDocument().redo();
 }
 // A mode switch commits an existing floating paste through the shared tool setter.
 replaceDocumentForSmoke(Document(8,8));useSelectionTool(0);SelectionClipboard floating;floating.width=floating.height=1;floating.pixels={0xff123456};require(currentDocument().beginFloatingPaste(floating,5,5),"Mode floating fixture");send(3);require(!currentDocument().floating()&&currentDocument().pixels()[45]==0xff123456&&currentTools().selectionMode==3,"Mode switch failed to commit floating paste");currentDocument().undo();require(currentDocument().pixels()[45]==0,"Mode floating commit undo");currentDocument().redo();require(currentDocument().pixels()[45]==0xff123456,"Mode floating commit redo");
 homeOpen_=true;documentOpen_=false;runShortcutCommand("tool.pencil");const auto inactiveMode=currentTools().selectionMode;send(0);require(currentTools().selectionMode==inactiveMode,"Selection mode changed without document");homeOpen_=false;documentOpen_=true;
 runShortcutCommand("tool.pencil");currentDocument().deselectPixels();const auto modeBefore=currentTools().selectionMode;currentDocument().beginStroke({2,2},0xff654321);send(0);require(currentDocument().active()&&!currentTools().selectionTool&&currentTools().selectionMode==modeBefore&&!deferredShortcuts_.empty(),"Selection-mode shortcut cancelled active stroke");currentDocument().cancelStroke();deferredShortcuts_.clear();shortcutDeferredTimer_.stop();
 shortcutBindings_=bindings;replaceDocumentForSmoke(Document());refresh();return;
}
auto check=[](bool ok,const char* why){if(!ok)throw std::runtime_error(why);};check(menuCommands_.connected("openShortcutSettings"),"Shortcut actual menu binding");check(shortcutSupported("tool.text")&&shortcutSupported("tool.move")&&shortcutSupported("tool.pencil.quick"),"Shortcut unsupported commands disabled");const auto original=shortcutBindings_;if(std::wstring(GetCommandLineW()).find(L"--tool-property-shortcuts-check")==std::wstring::npos){replaceDocumentForSmoke(Document(4,4));documentOpen_=true;homeOpen_=false;refresh();requestFocus();auto values=original;values["undo"].clear();shortcuts::assign(values,"undo","F8");check(saveShortcuts(values).empty(),"Shortcut in-memory save");currentDocument().beginStroke({0,0},0xff123456);currentDocument().commitStroke();auto send=[&](ui::KeyScancode code,ui::KeyModifiers mods=ui::kKeyNoneModifier){ui::KeyMessage key(ui::kKeyDownMessage,code,mods,0,0);return routeShortcutMessage(&key);};check(send(ui::kKeyF8)==1&&!currentDocument().canUndo(),"Shortcut custom undo executes");currentDocument().redo();check(send(ui::kKeyZ,ui::kKeyCtrlModifier)==1&&currentDocument().canUndo(),"Shortcut displaced old default suppressed");shortcuts::assign(shortcutBindings_,"tool.pencil","F7");shortcuts::assign(shortcutBindings_,"tool.eraser","F7");runToolCommand("tool.hand");send(ui::kKeyF7);check(!currentTools().eraser,"Shortcut cycle first tool");send(ui::kKeyF7);check(currentTools().eraser,"Shortcut cycle next tool");shortcuts::assign(shortcutBindings_,"undo","F8");currentDocument().beginStroke({1,1},0xffabcdef);send(ui::kKeyF8);check(currentDocument().strokeActive()&&historyCommands_.next()&&historyCommands_.next()->document==currentDocument().identity(),"Shortcut gesture queues by document identity");currentDocument().cancelStroke();applyDeferredHistoryPosition();check(!currentDocument().canUndo()&&!historyCommands_.pending(),"Shortcut queued undo executes after gesture");currentDocument().redo();currentDocument().beginStroke({1,1},0xffabcdef);send(ui::kKeyF8);currentDocument().cancelStroke();replaceDocumentForSmoke(Document(4,4));applyDeferredHistoryPosition();check(!historyCommands_.pending()&&currentDocument().historyPosition()==0,"Shortcut queued undo revoked for changed document");trace("before-settings");const auto beforeDialog=shortcutBindings_;showShortcutSettings(true);trace("after-settings");check(shortcutBindings_==beforeDialog,"Shortcut dialog cancel preserves active bindings");// Five dedicated mask commands are configurable without assigning defaults.
for(const auto* id:{"copyAnimationMasks","pasteAnimationMasks","connectAnimationMasks","disconnectAnimationMasks","toggleAnimationMask"})check(shortcutSupported(id),"Mask command unavailable in shortcut settings");
replaceDocumentForSmoke(Document(2,1));currentDocument().fillSelectionOrCanvas(0xff123456);const auto owner=currentDocument().layer().id,first=currentDocument().frame().id;currentDocument().addFrame(true);const auto second=currentDocument().frame().id;currentDocument().selectFrame(first);currentView().maskSlots.clear();currentDocument().clearTimelineSelection();refresh();requestFocus();
auto maskKey=[&](const std::string& id){shortcuts::assign(shortcutBindings_,id,"F9");check(send(ui::kKeyF9)==1,"Dedicated mask shortcut was not routed");shortcutBindings_.erase(id);};
maskKey("toggleAnimationMask");check(timeline::directMask(currentDocument().timeline().state(),owner,first)&&currentView().maskSlots==std::vector<Document::MaskSlotKey>{{owner,first}},"Mask toggle shortcut did not create selected slot");
maskKey("copyAnimationMasks");check(currentDocument().hasMaskClipboard(),"Mask copy shortcut did not capture snapshot");selectMaskSlot(owner,second);maskKey("pasteAnimationMasks");check(timeline::directMask(currentDocument().timeline().state(),owner,second),"Mask paste shortcut missed selected destination");
currentView().maskSlots={{owner,first},{owner,second}};refresh();maskKey("connectAnimationMasks");check(timeline::resolvedMask(currentDocument().timeline().state(),owner,first)==timeline::resolvedMask(currentDocument().timeline().state(),owner,second),"Mask connect shortcut failed");
maskKey("disconnectAnimationMasks");check(timeline::resolvedMask(currentDocument().timeline().state(),owner,first)!=timeline::resolvedMask(currentDocument().timeline().state(),owner,second),"Mask disconnect shortcut failed");
maskKey("toggleAnimationMask");check(!timeline::directMask(currentDocument().timeline().state(),owner,first)&&timeline::directMask(currentDocument().timeline().state(),owner,second)&&currentView().maskSlots==std::vector<Document::MaskSlotKey>{{owner,second}},"Mask toggle must delete only first selected slot");currentDocument().undo();refresh();check(timeline::directMask(currentDocument().timeline().state(),owner,first),"Mask shortcut delete undo failed");
currentDocument().exitAttachedMask();currentView().maskSlots.clear();currentDocument().clearTimelineSelection();check(currentDocument().createLayerGroup(),"Mask shortcut group fixture");const auto group=*currentDocument().selectedGroupId();refresh();maskKey("toggleAnimationMask");check(timeline::directMask(currentDocument().timeline().state(),group,currentDocument().frame().id),"Mask toggle shortcut did not target selected group");maskKey("toggleAnimationMask");check(!timeline::directMask(currentDocument().timeline().state(),group,currentDocument().frame().id),"Group mask toggle did not delete current slot");
currentView().maskSlots.clear();currentView().maskAnchor.reset();
for(const auto* id:{"copyAnimationFrames","pasteAnimationFrames","pasteAnimationCels","connectAnimationCels","disconnectAnimationCels","enableAnimationFrames","disableAnimationFrames","toggleAnimationFramesDisabled","toggleOnionSkin","openLayerSettings","createAnimationLoopSection","openAnimationFrameProperties","playAnimationLoopSection","openAnimationLoopSectionProperties","deleteAnimationLoopSection","openAnimationCelProperties","animationPlaybackOnce","animationPlaybackAll","animationPlaybackTag","toggleAnimationReturnToStart","animationPlaybackSpeed025","animationPlaybackSpeed050","animationPlaybackSpeed100","animationPlaybackSpeed150","animationPlaybackSpeed200","animationPlaybackSpeed300"})check(shortcutSupported(id),"Timeline command unavailable in shortcut settings");
replaceDocumentForSmoke(Document(2,1));currentDocument().fillSelectionOrCanvas(0xff123456);const auto clipOwner=currentDocument().layer().id,clipFirst=currentDocument().frame().id;currentDocument().addFrame(false);const auto clipSecond=currentDocument().frame().id;currentDocument().selectFrameHeader(clipFirst);markFrameSelection();refresh();requestFocus();
maskKey("copyAnimationFrames");const auto frameHistory=currentDocument().historyPosition();maskKey("pasteAnimationFrames");check(currentDocument().timeline().state().frames.size()==3&&currentDocument().historyPosition()==frameHistory+1,"Dedicated frame paste did not insert copied frame atomically");check(currentDocument().pixels()[0]==0xff123456,"Dedicated frame clipboard lost pixels");currentDocument().undo();refresh();check(currentDocument().timeline().state().frames.size()==2,"Dedicated frame paste undo failed");
const auto sourceCel=currentDocument().timeline().findCel(clipOwner,clipFirst)->id,targetCel=currentDocument().timeline().findCel(clipOwner,clipSecond)->id;currentDocument().selectTimelineCel(sourceCel);currentView().frameSelection=false;refresh();maskKey("copyAnimationCel");currentDocument().selectTimelineCel(targetCel);refresh();maskKey("pasteAnimationCels");check(currentDocument().timeline().resolveSurface(targetCel).surface&&currentDocument().timeline().resolveSurface(targetCel).surface->pixels[0]==0xff123456,"Dedicated cel paste lost content or target");
currentDocument().selectTimelineCel(sourceCel);currentDocument().selectTimelineCel(targetCel,1);refresh();maskKey("connectAnimationCels");check(currentDocument().timeline().resolveSurface(sourceCel).source->id==currentDocument().timeline().resolveSurface(targetCel).source->id,"Dedicated cel linking did not share source");maskKey("disconnectAnimationCels");check(currentDocument().timeline().resolveSurface(sourceCel).source->id!=currentDocument().timeline().resolveSurface(targetCel).source->id,"Dedicated cel unlinking failed");
currentDocument().selectFrameHeader(clipFirst);currentDocument().selectFrameHeader(clipSecond,1);markFrameSelection();refresh();const auto disabledHistory=currentDocument().historyPosition();maskKey("disableAnimationFrames");check(currentDocument().selectedFramesDisabled()&&currentDocument().historyPosition()==disabledHistory+1,"Dedicated frame disable missed selected range/history");maskKey("enableAnimationFrames");check(!currentDocument().timeline().state().frames[0].disabled&&!currentDocument().timeline().state().frames[1].disabled,"Dedicated frame enable missed range");maskKey("toggleAnimationFramesDisabled");check(currentDocument().selectedFramesDisabled(),"Dedicated frame toggle did not disable enabled range");maskKey("toggleAnimationFramesDisabled");check(!currentDocument().timeline().state().frames[0].disabled&&!currentDocument().timeline().state().frames[1].disabled,"Dedicated frame toggle did not enable disabled range");
currentDocument().selectFrameHeader(clipFirst);currentDocument().setSelectedFramesDisabled(true);currentDocument().selectFrameHeader(clipSecond,1);markFrameSelection();const auto mixedHistory=currentDocument().historyPosition();maskKey("toggleAnimationFramesDisabled");check(!currentDocument().timeline().state().frames[0].disabled&&currentDocument().timeline().state().frames[1].disabled&&currentDocument().historyPosition()==mixedHistory+1,"Dedicated frame toggle did not invert mixed states in one history entry");currentDocument().undo();check(currentDocument().timeline().state().frames[0].disabled&&!currentDocument().timeline().state().frames[1].disabled,"Mixed frame toggle undo lost original states");currentDocument().redo();check(!currentDocument().timeline().state().frames[0].disabled&&currentDocument().timeline().state().frames[1].disabled,"Mixed frame toggle redo lost inverted states");
// Dedicated loop/property commands: actual key events, including nested range precedence.
currentPlayback().playing=false;replaceDocumentForSmoke(Document(1,1));for(int i=0;i<3;++i)currentDocument().addFrame();refresh();requestFocus();
const auto sectionFrames=currentDocument().timeline().state().frames;
currentDocument().selectFrameHeader(sectionFrames[0].id);currentDocument().selectFrameHeader(sectionFrames[3].id,2);markFrameSelection();
const auto createHistory=currentDocument().historyPosition();maskKey("createAnimationLoopSection");check(pending_==Pending::LoopSection&&loopDraft_&&loopDraft_->id.empty()&&loopDraft_->startFrameId==sectionFrames[0].id&&loopDraft_->endFrameId==sectionFrames[3].id,"Loop creator shortcut lost selected range");resolve(false);check(currentDocument().historyPosition()==createHistory&&currentDocument().timeline().state().loopSections.empty(),"Loop creator cancel changed content");requestFocus();
maskKey("createAnimationLoopSection");resolve(true);check(currentDocument().historyPosition()==createHistory+1&&currentDocument().timeline().state().loopSections.size()==1,"Loop creator shortcut did not commit one transaction");const auto outerId=currentDocument().timeline().state().loopSections.front().id;
timeline::LoopSection inner;inner.name=U"inner";inner.startFrameId=sectionFrames[1].id;inner.endFrameId=sectionFrames[2].id;const auto innerId=currentDocument().createLoopSection(inner);
currentDocument().selectFrameHeader(sectionFrames[0].id);currentDocument().selectFrameHeader(sectionFrames[3].id,2);currentDocument().selectFrame(sectionFrames[1].id);markFrameSelection();refresh();requestFocus();
maskKey("openAnimationLoopSectionProperties");check(pending_==Pending::LoopSection&&loopDraft_&&loopDraft_->id==outerId,"Loop properties did not prioritize exact frame selection");resolve(false);requestFocus();
maskKey("playAnimationLoopSection");check(currentPlayback().playing&&currentPlayback().loop.current.sectionId==outerId,"Loop playback did not prioritize exact frame selection");currentPlayback().playing=false;
currentDocument().selectFrameHeader(sectionFrames[0].id);currentDocument().selectFrameHeader(sectionFrames[3].id,2);currentDocument().selectFrame(sectionFrames[1].id);markFrameSelection();requestFocus();const auto deleteHistory=currentDocument().historyPosition();maskKey("deleteAnimationLoopSection");check(!playbackSection(outerId)&&playbackSection(innerId)&&currentDocument().historyPosition()==deleteHistory+1,"Loop deletion did not prioritize exact selected range");currentDocument().undo();check(playbackSection(outerId)&&playbackSection(innerId),"Loop deletion undo lost definition");
currentDocument().clearFrameSelection();currentDocument().selectFrame(sectionFrames[1].id);refresh();requestFocus();maskKey("openAnimationLoopSectionProperties");check(loopDraft_&&loopDraft_->id==innerId,"Loop shortcut fallback did not choose innermost playhead section");resolve(false);requestFocus();
currentDocument().selectFrame(sectionFrames[0].id);currentDocument().selectFrameHeader(sectionFrames[0].id);currentDocument().selectFrameHeader(sectionFrames[3].id,2);refresh();requestFocus();const auto propertyHistory=currentDocument().historyPosition();maskKey("openAnimationFrameProperties");check(pending_==Pending::FrameDuration,"Frame properties shortcut did not open");resolve(false);check(currentDocument().historyPosition()==propertyHistory,"Unchanged frame properties added history");requestFocus();
// Cel properties is an actual modal window; close it through its UI timer without edits.
trace("before-cel-modal");std::exception_ptr celShortcutError;bool celShortcutOpened=false;ui::Timer celShortcutTimer(60,this);celShortcutTimer.Tick.connect([&]{celShortcutTimer.stop();try{auto focused=ui::Manager::getDefault()->getFocus();check(focused&&focused->window()!=window(),"Cel properties shortcut did not open modal");celShortcutOpened=true;focused->window()->closeWindow(nullptr);}catch(...){celShortcutError=std::current_exception();}});celShortcutTimer.start();maskKey("openAnimationCelProperties");celShortcutTimer.stop();if(celShortcutError)std::rethrow_exception(celShortcutError);check(celShortcutOpened&&currentDocument().historyPosition()==propertyHistory,"Unchanged cel properties added history");requestFocus();
trace("after-cel-modal");
// No matching section must be a no-op for all three targeted commands.
replaceDocumentForSmoke(Document(1,1));refresh();requestFocus();const auto noSectionHistory=currentDocument().historyPosition();maskKey("playAnimationLoopSection");maskKey("openAnimationLoopSectionProperties");maskKey("deleteAnimationLoopSection");check(!currentPlayback().playing&&pending_==Pending::None&&currentDocument().historyPosition()==noSectionHistory,"Missing loop target was not a no-op");
// Legacy openAnimationCelProperties uses first selected cel even if another layer is active.
replaceDocumentForSmoke(Document(1,1));const auto propertySource=currentDocument().cel().id;currentDocument().addLayer();const auto propertyOther=currentDocument().cel().id;currentDocument().selectTimelineCel(propertySource);currentDocument().selectLayer(currentDocument().timeline().findCelById(propertyOther)->layerId);refresh();requestFocus();const auto selectedPropertyCels=currentDocument().timelineSelection().cels;const auto selectedPropertyHistory=currentDocument().historyPosition();
std::exception_ptr selectedPropertyError;bool selectedPropertyOpened=false;ui::Timer selectedPropertyTimer(60,this);selectedPropertyTimer.Tick.connect([&]{selectedPropertyTimer.stop();auto focused=ui::Manager::getDefault()->getFocus();auto popup=focused?focused->window():nullptr;try{check(popup&&popup!=window(),"Selected cel shortcut did not open modal");for(auto child:popup->children())if(auto slider=dynamic_cast<PixelSlider*>(child)){slider->changed(42);selectedPropertyOpened=true;break;}check(selectedPropertyOpened,"Selected cel opacity component missing");}catch(...){selectedPropertyError=std::current_exception();}if(popup&&popup!=window())popup->closeWindow(nullptr);});selectedPropertyTimer.start();maskKey("openAnimationCelProperties");selectedPropertyTimer.stop();if(selectedPropertyError)std::rethrow_exception(selectedPropertyError);check(selectedPropertyOpened&&currentDocument().timeline().findCelById(propertySource)->opacity==.42&&currentDocument().timeline().findCelById(propertyOther)->opacity.value_or(1)==1&&currentDocument().timelineSelection().cels==selectedPropertyCels&&currentDocument().historyPosition()==selectedPropertyHistory+1,"Cel shortcut edited active layer instead of first selected cel");currentDocument().undo();check(currentDocument().timeline().findCelById(propertySource)->opacity.value_or(1)==1,"Selected cel property shortcut undo failed");requestFocus();
const auto originalOnion=onion_;const auto onionHistory=currentDocument().historyPosition(),onionRevision=currentDocument().revision();const auto onionSelection=currentDocument().timelineSelection().cels;maskKey("toggleOnionSkin");check(onion_.enabled!=originalOnion.enabled&&currentDocument().historyPosition()==onionHistory&&currentDocument().revision()==onionRevision&&currentDocument().timelineSelection().cels==onionSelection,"Onion shortcut changed content/history/selection");shortcuts::assign(shortcutBindings_,"toggleOnionSkin","F9");ui::KeyMessage onionRepeat(ui::kKeyDownMessage,ui::kKeyF9,ui::kKeyNoneModifier,0,1);check(routeShortcutMessage(&onionRepeat)==1&&onion_.enabled!=originalOnion.enabled,"Onion shortcut repeated toggle");shortcutBindings_.erase("toggleOnionSkin");maskKey("toggleOnionSkin");check(onion_.enabled==originalOnion.enabled,"Onion shortcut did not toggle back");homeOpen_=true;documentOpen_=false;maskKey("toggleOnionSkin");check(onion_.enabled==originalOnion.enabled,"Onion shortcut executed without document");homeOpen_=false;documentOpen_=true;const auto previousTimelineHidden=timelineHidden_;timelineHidden_=true;maskKey("toggleOnionSkin");check(onion_.enabled==originalOnion.enabled,"Onion shortcut ignored hidden timeline guard");timelineHidden_=previousTimelineHidden;onion_=originalOnion;
// Layer settings shortcut and sidebar structure visibility use the same existing popup.
const auto priorDocking=docking_;const auto priorSideHide=layerSideDockAutoHide_;const auto priorHidden=timelineHidden_;const auto priorDensity=timelineDensity_;const auto priorOnionSettings=onion_;const auto priorSkip=skipDisabledFrames_;const auto priorQuickActions=layerQuickActions_;const auto priorSettingsGeometry=layerQuickDialogGeometry_;
setTimelineHidden(false,false);layerSideDockAutoHide_=true;docking_.place(2,panels::Dock::Left);refresh();requestFocus();check(!timelineInactive_[6]->isVisible()&&!timelineInactive_[7]->isVisible()&&timelineInactive_[5]->isVisible(),"Side dock did not hide only frame structure controls");
std::exception_ptr panelSettingsError;bool panelSettingsOpened=false,animationSettingsOpened=false;ui::Timer panelSettingsTimer(60,this);panelSettingsTimer.Tick.connect([&]{panelSettingsTimer.stop();auto focused=ui::Manager::getDefault()->getFocus();auto popup=focused?focused->window():nullptr;try{check(popup&&popup!=window(),"Layer settings shortcut did not open popup");PixelButton *mode=nullptr,*ordinary=nullptr,*side=nullptr,*reset=nullptr;std::vector<ui::Widget*> settingWidgets;std::function<void(ui::Widget*)> collectSettings=[&](ui::Widget* parent){for(auto child:parent->children()){settingWidgets.push_back(child);collectSettings(child);}};collectSettings(popup);AnimationSettingsControls* animation=nullptr;for(auto child:settingWidgets){if(auto button=dynamic_cast<PixelButton*>(child)){if(button->caption==U"动画模式")mode=button;else if(button->caption==U"普通模式")ordinary=button;else if(button->caption==U"左右吸附时自动隐藏按钮")side=button;else if(button->caption==U"重置")reset=button;}if(auto controls=dynamic_cast<AnimationSettingsControls*>(child))animation=controls;}check(mode&&ordinary&&side&&animation&&reset,"Layer settings missing inline controls");check(mode->active&&!ordinary->active,"Layer mode segments initial selection");const auto modeHistory=currentDocument().historyPosition();mode->Click();check(currentDocument().historyPosition()==modeHistory&&!timelineHidden_,"Selecting current mode changed content");PixelSlider* density=nullptr;for(auto child:settingWidgets)if(auto slider=dynamic_cast<PixelSlider*>(child))if(slider->valueLabel)density=slider;check(density&&density->valueLabel(1)==U"标准"&&density->valueLabel(5)==U"特大","Density labels missing legacy semantics");const int savedDensity=timelineDensity_;for(int value=0;value<6;++value){density->changed(value);check(timelineDensity_==value&&!density->valueLabel(value).empty(),"Density option failed live update");}density->changed(savedDensity);panelSettingsOpened=true;auto settingsPage=dynamic_cast<LayerQuickActionsDialog*>(popup);check(settingsPage&&!settingsPage->quickPage(),"Settings did not start on main page");PixelButton *quickPageButton=nullptr,*backButton=nullptr;LayerQuickActionList* quickList=nullptr;for(auto child:settingWidgets){if(auto button=dynamic_cast<PixelButton*>(child)){if(button->caption.find(U"图层快捷操作  ")==0)quickPageButton=button;if(button->caption==U"关闭")backButton=button;}if(auto list=dynamic_cast<LayerQuickActionList*>(child))quickList=list;}check(quickPageButton&&backButton&&quickList&&!quickList->isVisible(),"Main settings exposed quick action list instead of subpage entry");const auto mainPageBounds=popup->bounds();quickPageButton->Click();check(settingsPage->quickPage()&&quickList->isVisible()&&!mode->isVisible()&&!reset->isVisible(),"Quick action subpage did not replace settings controls");quickList->smoke();check(quickPageButton->caption==U"图层快捷操作  "+unicodeText(std::to_string(layerquick::count(layerQuickActions_))+" / 5"),"Quick action count stale after live changes");popup->invalidate();popup->flushRedraw();ui::Manager::getDefault()->dispatchMessages();popup->display()->flipDisplay();writeSmokeFrame(popup->display()->nativeSurface().get(),assets_.parent_path()/"layer-quick-actions-migration-smoke.bmp");auto childBounds=popup->bounds();childBounds.w+=20*uiScale;popup->setBounds(childBounds);backButton->Click();check(!settingsPage->quickPage()&&popup->bounds()==mainPageBounds&&mode->isVisible()&&!quickList->isVisible(),"Quick close did not return to main settings geometry");quickPageButton->Click();check(popup->bounds()==childBounds,"Quick page failed to remember independent geometry");ui::KeyMessage quickEscape(ui::kKeyDownMessage,ui::kKeyEsc,ui::kKeyNoneModifier,0,0);settingsPage->onProcessMessage(&quickEscape);check(!settingsPage->quickPage()&&popup->isVisible()&&popup->bounds()==mainPageBounds,"Quick Escape closed whole settings");popup->invalidate();popup->flushRedraw();ui::Manager::getDefault()->dispatchMessages();popup->display()->flipDisplay();writeSmokeFrame(popup->display()->nativeSurface().get(),assets_.parent_path()/"layer-settings-migration-smoke.bmp");ordinary->Click();check(ordinary->active&&!mode->active&&timelineHidden_&&!animation->isVisible()&&!density->isVisible(),"Layer settings ordinary mode gate");mode->Click();check(mode->active&&!ordinary->active&&!timelineHidden_&&animation->isVisible()&&density->isVisible(),"Layer settings animation mode gate");side->Click();check(!layerSideDockAutoHide_&&timelineInactive_[6]->isVisible()&&timelineInactive_[7]->isVisible(),"Side hide off did not restore structure buttons");side->Click();check(layerSideDockAutoHide_&&!timelineInactive_[6]->isVisible(),"Side hide on did not hide structure buttons");
settingsPage->smokeAnimation();animationSettingsOpened=true;PixelButton* inlineOnion=nullptr;PixelScrollBar* settingsScroll=nullptr;for(auto child:settingWidgets){if(auto button=dynamic_cast<PixelButton*>(child))if(button->caption==U"启用洋葱皮")inlineOnion=button;if(child->parent()==popup)if(auto bar=dynamic_cast<PixelScrollBar*>(child))settingsScroll=bar;}check(inlineOnion&&settingsScroll,"Inline onion or scroll bar missing");if(!onion_.enabled)inlineOnion->Click();check(onion_.enabled&&onion_.showDuringPlayback,"Inline onion enable did not update live editor");popup->requestFocus();ui::Manager::getDefault()->dispatchMessages();settingsScroll->changed(10000);check(animation->bounds().y<popup->bounds().y+DialogLayout::bodyTop*uiScale,"Expanded animation body failed to scroll");check(quickPageButton->bounds().y2()<=settingsScroll->bounds().y2(),"Scrolled settings footer clips quick action button");popup->invalidate();popup->flushRedraw();ui::Manager::getDefault()->dispatchMessages();popup->display()->flipDisplay();writeSmokeFrame(popup->display()->nativeSurface().get(),assets_.parent_path()/"layer-settings-onion-inline-smoke.bmp");settingsScroll->changed(0);ordinary->Click();check(!animation->isVisible(),"Ordinary mode did not hide inline animation");mode->Click();check(animation->isVisible()&&onion_.enabled,"Restoring timeline lost onion settings");check(popup->isVisible(),"Editing inline animation closed layer settings");onion_.enabled=true;skipDisabledFrames_=false;setTimelineDensity(3);reset->Click();check(!timelineHidden_&&layerSideDockAutoHide_&&timelineDensity_==0&&!onion_.enabled&&skipDisabledFrames_,"Layer settings reset did not restore legacy defaults");}catch(...){panelSettingsError=std::current_exception();}if(popup&&popup!=window())popup->closeWindow(nullptr);});trace("before-layer-settings");panelSettingsTimer.start();const auto settingsContentHistory=currentDocument().historyPosition();maskKey("openLayerSettings");panelSettingsTimer.stop();if(panelSettingsError)std::rethrow_exception(panelSettingsError);check(panelSettingsOpened&&animationSettingsOpened&&currentDocument().historyPosition()==settingsContentHistory,"Panel settings changed document history or missed nested popup");
trace("after-layer-settings");docking_=priorDocking;layerSideDockAutoHide_=priorSideHide;setTimelineHidden(priorHidden,false);setTimelineDensity(priorDensity);onion_=priorOnionSettings;skipDisabledFrames_=priorSkip;layerQuickActions_=priorQuickActions;layerQuickDialogGeometry_=priorSettingsGeometry;refresh();requestFocus();
// Exercise every playback command through the real key router, not just supported().
const auto oldRate=currentPlayback().rate;const auto oldReturn=currentPlayback().returnToStart;const auto oldMode=savedPlaybackMode_;
currentPlayback().playing=false;replaceDocumentForSmoke(Document(1,1));currentDocument().addFrame();refresh();currentDocument().markSaved();requestFocus();
const auto playbackHistory=currentDocument().historyPosition();
maskKey("animationPlaybackOnce");check(currentPlayback().mode=="once"&&!currentPlayback().tagMode&&!currentDocument().animationLoop()&&currentDocument().historyPosition()==playbackHistory+1,"Playback once shortcut missed legacy loop transaction");
maskKey("animationPlaybackOnce");check(currentDocument().historyPosition()==playbackHistory+1,"Repeated once command added history");
maskKey("animationPlaybackAll");check(currentPlayback().mode=="all"&&!currentPlayback().tagMode&&currentDocument().animationLoop()&&currentDocument().historyPosition()==playbackHistory+2,"Playback all shortcut missed legacy loop transaction");
const auto settingsHistory=currentDocument().historyPosition(),settingsRevision=currentDocument().revision();
maskKey("animationPlaybackTag");check(currentPlayback().tagMode&&currentPlayback().mode=="tag"&&savedPlaybackMode_==std::optional<std::string>{"tag"},"Playback tag shortcut missed session mode");
const auto initialReturn=currentPlayback().returnToStart;maskKey("toggleAnimationReturnToStart");check(currentPlayback().returnToStart!=initialReturn,"Return-to-start shortcut did not toggle");maskKey("toggleAnimationReturnToStart");check(currentPlayback().returnToStart==initialReturn,"Return-to-start shortcut did not restore");
for(const auto& command:std::vector<std::pair<std::string,double>>{{"animationPlaybackSpeed025",.25},{"animationPlaybackSpeed050",.5},{"animationPlaybackSpeed100",1},{"animationPlaybackSpeed150",1.5},{"animationPlaybackSpeed200",2},{"animationPlaybackSpeed300",3}}){maskKey(command.first);check(currentPlayback().rate==command.second&&std::abs(std::chrono::duration<double,std::milli>(playbackFrameDelay()).count()-currentDocument().frame().duration/command.second)<.001,"Playback speed shortcut mapped wrong rate/delay");}
check(currentDocument().historyPosition()==settingsHistory&&currentDocument().revision()==settingsRevision,"Playback session settings changed document history/content");
shortcuts::assign(shortcutBindings_,"toggleAnimationReturnToStart","F9");ui::KeyMessage repeated(ui::kKeyDownMessage,ui::kKeyF9,ui::kKeyNoneModifier,0,1);check(routeShortcutMessage(&repeated)==1&&currentPlayback().returnToStart==initialReturn,"Repeated playback shortcut executed");shortcutBindings_.erase("toggleAnimationReturnToStart");
maskKey("animationPlaybackAll");togglePlayback();check(currentPlayback().playing,"Playback shortcut running fixture");const auto runningFrame=currentDocument().frame().id;const auto runningHistory=currentDocument().historyPosition();currentPlayback().due=std::chrono::steady_clock::now()-std::chrono::seconds(1);maskKey("animationPlaybackSpeed050");check(currentPlayback().playing&&currentDocument().frame().id==runningFrame&&currentDocument().historyPosition()==runningHistory&&currentPlayback().due>std::chrono::steady_clock::now(),"Live speed shortcut lost playback/frame/history or deadline");currentPlayback().playing=false;
homeOpen_=true;documentOpen_=false;const auto inactiveRate=currentPlayback().rate;const auto inactiveMode=currentPlayback().mode;maskKey("animationPlaybackSpeed300");maskKey("animationPlaybackOnce");maskKey("toggleAnimationReturnToStart");check(currentPlayback().rate==inactiveRate&&currentPlayback().mode==inactiveMode&&currentPlayback().returnToStart==initialReturn,"Playback shortcut executed without active document");homeOpen_=false;documentOpen_=true;
currentPlayback().rate=oldRate;currentPlayback().returnToStart=oldReturn;savedPlaybackMode_=oldMode;currentPlayback().loop={};currentPlayback().tagCycle.clear();
}
// Tool-property commands: real keys, legacy context gates, shared button state.
{
replaceDocumentForSmoke(Document(8,8));homeOpen_=false;documentOpen_=true;paletteFocused_=false;
currentDocument().beginStroke({1,1},0xffabcdef);currentDocument().commitStroke();currentDocument().undo();currentDocument().markSaved();refresh();
const auto propertyPixels=currentDocument().pixels();const auto propertyHistory=currentDocument().historySize(),propertyRevision=currentDocument().revision();
auto propertyKey=[&](const char* id,int repeat=0){check(shortcutSupported(id),"Property shortcut unavailable");shortcutBindings_.clear();shortcuts::assign(shortcutBindings_,id,"F8");requestFocus();ui::KeyMessage event(ui::kKeyDownMessage,ui::kKeyF8,ui::kKeyNoneModifier,0,repeat);check(routeShortcutMessage(&event)==1,"Property shortcut route");};
auto tool=[&](const char* id){check(runShortcutCommand(id),"Property fixture tool");};
for(const char* id:{"tool.pencil","tool.eraser","tool.line","tool.curve"}){
 tool(id);const bool before=currentTools().brushProfiles[0].perfectPixels;propertyKey("togglePerfectPixels");check(currentTools().brushProfiles[0].perfectPixels!=before&&perfectPixelsButton_->icon==(before?"checkboxUnchecked":"check"),"Perfect pixels shortcut/button mismatch");propertyKey("togglePerfectPixels",1);check(currentTools().brushProfiles[0].perfectPixels!=before,"Perfect pixels key repeated");propertyKey("togglePerfectPixels");
}
tool("magic");const bool wandBefore=currentTools().wandOptions.contiguous;propertyKey("toggleContiguous");check(currentTools().wandOptions.contiguous!=wandBefore,"Wand contiguous shortcut");
currentTools().wandOptions.contiguous=false;const bool gapBefore=currentTools().wandOptions.gapClosing;propertyKey("toggleSmartClosure");check(currentTools().wandOptions.gapClosing==gapBefore,"Noncontiguous wand closure changed");propertyKey("toggleContiguous");propertyKey("toggleSmartClosure");check(currentTools().wandOptions.gapClosing!=gapBefore,"Wand closure shortcut");
tool("tool.magicEraser");currentTools().magicEraserContiguous=false;const bool eraserGap=currentTools().wandOptions.gapClosing;propertyKey("toggleSmartClosure");check(currentTools().wandOptions.gapClosing==eraserGap,"Global magic eraser closure changed");propertyKey("toggleContiguous");check(currentTools().magicEraserContiguous,"Magic eraser contiguous shortcut");propertyKey("toggleSmartClosure");check(currentTools().wandOptions.gapClosing!=eraserGap,"Magic eraser closure shortcut");
tool("tool.fill");currentTools().fillOptions.contiguous=false;const bool fillGap=currentTools().fillOptions.gapClosing;propertyKey("toggleSmartClosure");check(currentTools().fillOptions.gapClosing==fillGap,"Global bucket closure changed");propertyKey("toggleContiguous");check(currentTools().fillOptions.contiguous,"Bucket contiguous shortcut");propertyKey("toggleSmartClosure");check(currentTools().fillOptions.gapClosing!=fillGap,"Bucket closure shortcut");
tool("tool.fill.gradient");const bool gradientBefore=currentTools().gradientOptions.contiguous;propertyKey("toggleContiguous");check(currentTools().gradientOptions.contiguous!=gradientBefore,"Gradient contiguous shortcut");const bool gradientGap=currentTools().fillOptions.gapClosing;propertyKey("toggleSmartClosure");check(currentTools().fillOptions.gapClosing==gradientGap,"Gradient changed bucket closure");
tool("tool.selection");const bool selectionRound=currentTools().selectionRounded;propertyKey("toggleRoundedCorners");check(currentTools().selectionRounded!=selectionRound,"Rectangle selection round shortcut");
for(const char* id:{"tool.shape.rectangleOutline","tool.shape.rectangle"}){tool(id);const bool rounded=currentTools().shapeRounded;propertyKey("toggleRoundedCorners");check(currentTools().shapeRounded!=rounded,"Rectangle shape round shortcut");}
for(const char* id:{"tool.shape.rectangleOutline","tool.shape.rectangle","tool.shape.ellipseOutline","tool.shape.ellipse"}){tool(id);currentTools().shapeRatio=false;currentTools().shapeRatioWidth=3;currentTools().shapeRatioHeight=2;propertyKey("toggleFixedRatio");check(currentTools().shapeRatio&&currentTools().shapeRatioWidth==1&&currentTools().shapeRatioHeight==1,"Shape ratio shortcut did not enable 1:1");propertyKey("toggleFixedRatio");check(!currentTools().shapeRatio,"Shape ratio shortcut did not disable");}
for(const char* id:{"tool.shape.polygon","tool.shape.freeform","tool.line","tool.curve"}){tool(id);currentTools().shapeRatio=false;const bool rounded=currentTools().shapeRounded;propertyKey("toggleFixedRatio");propertyKey("toggleRoundedCorners");check(!currentTools().shapeRatio&&currentTools().shapeRounded==rounded,"Unsupported shape property changed");}
tool("tool.hand");const bool perfectBefore=currentTools().brushProfiles[0].perfectPixels,contiguousBefore=currentTools().wandOptions.contiguous;propertyKey("togglePerfectPixels");propertyKey("toggleContiguous");check(currentTools().brushProfiles[0].perfectPixels==perfectBefore&&currentTools().wandOptions.contiguous==contiguousBefore,"Unrelated tool property changed");
const bool autoSelect=currentTools().moveAutoSelect;propertyKey("toggleMoveAutoSelect");check(currentTools().moveAutoSelect!=autoSelect,"Move auto-select unavailable outside move tool");propertyKey("toggleMoveAutoSelect");check(currentTools().moveAutoSelect==autoSelect,"Move auto-select restore");
check(currentDocument().pixels()==propertyPixels&&currentDocument().historySize()==propertyHistory&&currentDocument().revision()==propertyRevision&&!currentDocument().dirty()&&currentDocument().canRedo(),"Tool properties changed document/history/redo");
// No active project, focused input, and active gesture retain existing route protection.
homeOpen_=true;documentOpen_=false;propertyKey("toggleMoveAutoSelect");check(currentTools().moveAutoSelect==autoSelect,"Inactive project property changed");homeOpen_=false;documentOpen_=true;
tool("tool.pencil");shortcutBindings_.clear();shortcuts::assign(shortcutBindings_,"togglePerfectPixels","F8");brushSizeInput_->requestFocus();ui::KeyMessage inputKey(ui::kKeyDownMessage,ui::kKeyF8,ui::kKeyNoneModifier,0,0);check(routeShortcutMessage(&inputKey)==2,"Property shortcut intercepted input");requestFocus();
currentDocument().beginStroke({2,2},0xff123456);const bool gesturePerfect=currentTools().brushProfiles[0].perfectPixels;propertyKey("togglePerfectPixels");check(currentDocument().active()&&currentTools().brushProfiles[0].perfectPixels==gesturePerfect&&!deferredShortcuts_.empty(),"Property shortcut cancelled active gesture");currentDocument().cancelStroke();deferredShortcuts_.clear();shortcutDeferredTimer_.stop();
}
shortcutBindings_=original;syncShortcutLabels();replaceDocumentForSmoke(Document());refresh();trace("end");
{std::ofstream out(assets_.parent_path()/"shortcuts-progress.txt",std::ios::app);for(auto child:manager()->children())out<<"window type="<<child->type()<<" visible="<<child->isVisible()<<" desktop="<<(child==window())<<" range="<<(child==propertyRangePopup_.get())<<" layer-settings="<<(dynamic_cast<LayerQuickActionsDialog*>(child)!=nullptr)<<'\n';}}
}
