#include "editor.h"
#include "native_repaint_profile.h"
#include "native_selection_interaction.h"
#include "document_slice_names.h"
#include "brush_dynamics_range.h"
#include "history_label_language.h"
#include "layer_property_preview.h"
#include "native_menu_language.h"
#include "native_preferences_language.h"
#include "palette_extraction_language.h"
#include "native_control_motion.h"
#include "native_ui_motion_layers.h"
#include "component_library_dialog.h"
#include "editor_theme.h"
#include "ui_frame_capture.h"
#include "editor_touch.h"
#include "extension_package.h"
#include "editor_canvas_references.h"
#include "native_global_color_drag.h"
#include "native_canvas_color_sampling.h"
#include "interaction_profile.h"
#include "task_poll_schedule.h"
#include "animation_settings.h"
#include "color_picker_scheme_ui.h"
#include "pixel_text_area.h"
#include "project_import.h"
#include "project_file.h"
#include "image_sequence_dialog.h"
#include "new_document_dialog.h"
#include "aseprite_io.h"
#include "psd_import.h"
#include "image_resize_task.h"
#include "lua_script_service.h"
#include "tool_property_popup.h"
#include "loop_number_entry.h"
#include "frame_duration_palette_entry.h"
#include "layer_label_separator.h"
#include "preview_panel.h"
#include "floating_column_surface.h"
#include "dialog_background.h"
#include "lua_script_window_host.h"
#include "lua_mse_snapshot.h"
#include "extension_menu_adapter.h"
#include "extension_js_host.h"
#include "native_extension_js_form.h"
#include "native_extension_sprite.h"
#include "native_extension_bridge.h"
#include "extension_native_services.h"

namespace moon::editor {
namespace {
// ui::Menu::OpenPopup fires for showPopup(), while a menu-bar submenu opens
// through kOpenMessage. Adapt only script discovery to that native lifecycle.
class ScriptDiscoveryMenu final:public PixelMenu {
public:
 using PixelMenu::PixelMenu;
 bool onProcessMessage(ui::Message* message)override{if(message->type()==ui::kOpenMessage)OpenPopup();return PixelMenu::onProcessMessage(message);}
};
}

Editor::~Editor() {clearSliceNameFormatter(this);clearHistoryLabelTranslator(this);if(pending_==Pending::LayerOpacity)resolve(false);refreshCursor_={};disposeRuntimeTheme(*this);disposeTouchInput(*this);CanvasReferenceController::dispose(*this);endNativeCanvasColorSampling(*this);unregisterNativeCanvasColorSurface(*this);clearGlobalColorDragEnvironment(this);ColorEditorPopup::clearPaletteProvider(this);ColorEditorPopup::clearLanguageProvider(this);panelStateTimer_.stop();flushColorRoles();colorRolesTimer_.stop();stopScripts();imageResizeTimer_.stop();imageResizeTask_.reset();importSheetTimer_.stop();importSheetTask_.reset();saveLayerPanelState(true);closeParameterRange();if(dynamicsPopup_){dynamicsPopup_->closeWindow(nullptr);dynamicsPopup_.reset();}if(auto telemetry=std::dynamic_pointer_cast<BrushDynamicsTelemetry>(getProperty("moonsprite.dynamics-telemetry")))telemetry->dispose();workspacePresetTimer_.stop();flushWorkspacePresetSave();diagnosticTimer_.stop();if(diagnostics_){diagnostics_->record("session","native.stopped");diagnostics_->flush();diagnostics_.reset();}saveDocumentView();usageStatistics_.flush();persistUsageStatistics();advancedNoticeTimer_.stop();thumbnailQueue_.reset();thumbnailTimer_.stop();if(colorEditorPopup_){colorEditorPopup_->closeWindow(nullptr);colorEditorPopup_.reset();}flushBrushSizePreferences();if(framePngProgress_)framePngProgress_.cancel();floatingViewportSaveTimer_.stop();cancelGradientMapJob();stopAntiAlias();stopConvolution();if(propertyRangePopup_){propertyRangePopup_->closeWindow(nullptr);propertyRangePopup_.reset();}celNavigationTimer_.stop();if(toolFlyout_){toolFlyout_->closeWindow(nullptr);toolFlyout_.reset();}antsTimer_.stop();sizeTimer_.stop();if(recoveryTimer_){recoveryTimer_->stop();delete recoveryTimer_;}if(currentRecovery().worker.valid())currentRecovery().worker.wait();}

bool playExportWave(const std::filesystem::path&,std::function<void(MMRESULT)>);
Editor::Editor(const PixelFont& font,Skin& skin,std::filesystem::path assets,std::function<void()> refreshCursor,std::filesystem::path recoveryRoot,bool skipWorkspaceRestore)

    : ui::Widget(ui::kGenericWidget),font_(font),skin_(skin),assets_(std::move(assets)),refreshCursor_(std::move(refreshCursor)),skipWorkspaceRestore_(skipWorkspaceRestore) {

    if(!std::getenv("MOONSPRITE_CHILD_HOLES_REFERENCE"))setProperty(std::make_shared<ui::Property>("moonsprite.retain-child-underlay"));
    playExportSound_=[](const auto& path){return playExportWave(path,{});};
    bindProjectDocument(activeDocument_);
    bindSelectionCursor(*this,[this](gfx::Point){return hasCapture()&&timelineGesture_.kind&&timelineGesture_.canMove;});
    setHistoryLabelTranslator(this,[this](const std::u32string& label){if(smoke_)return label;configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));const auto key=historyLabelTranslationKey(label);if(key.empty())return label;const auto translated=preferenceMessage(*this,key);return translated==key?label:translated;});
    setSliceNameFormatter(this,[this](std::size_t index){if(smoke_)return std::u32string{};configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));const std::u32string key=U"workspace.slice.defaultName";auto value=preferenceMessage(*this,key);if(value==key)return std::u32string{};const auto number=std::to_string(index);const std::u32string digits(number.begin(),number.end()),token=U"{index}";std::size_t at=0;while((at=value.find(token,at))!=std::u32string::npos){value.replace(at,token.size(),digits);at+=digits.size();}return value;});
    ColorEditorPopup::setLanguageProvider(this,[this](const std::u32string& key){configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));return preferenceMessage(*this,key);});
    ColorEditorPopup::setPaletteProvider(this,[this]{const auto& palette=currentDocument().displayPalette();return documentOpen_?colorEditorPalette(palette.entries,palette.order()):std::vector<ColorEditorPaletteEntry>{};});

    openSheetOutput_=[this](const auto& path){openPath(path);for(std::size_t i=0;i<projects_.size();++i)if(sameProjectPath(path,projectDocument(i).sourceFilePath())||sameProjectPath(path,i==activeProject_?currentPath():projects_[i]->path))return;throw std::runtime_error(utf8Text(status_));};
      projectFolderLauncher_=[](const std::filesystem::path& directory){

    // Structured Windows Shell API: the directory is never parsed as a command.

    SHELLEXECUTEINFOW action{};action.cbSize=sizeof(action);action.fMask=SEE_MASK_FLAG_NO_UI;

    action.lpVerb=L"open";action.lpFile=directory.c_str();action.nShow=SW_SHOWNORMAL;

    if(!ShellExecuteExW(&action))throw std::runtime_error("无法打开工程文件夹 (Windows "+std::to_string(GetLastError())+")");

  };

    CelThumbnailScheduler scheduler;

    scheduler.postDeferred=[this](std::function<void()> callback){const auto handle=++thumbnailHandle_;thumbnailDeferred_.emplace(handle,std::move(callback));thumbnailTimer_.start();return handle;};

    scheduler.cancelDeferred=[this](std::uint64_t handle){thumbnailDeferred_.erase(handle);if(thumbnailDeferred_.empty())thumbnailTimer_.stop();};

    scheduler.nowMs=[]{return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();};

    thumbnailQueue_=std::make_unique<CelThumbnailQueue>(std::move(scheduler));

    thumbnailTimer_.Tick.connect([this]{thumbnailTimer_.stop();if(thumbnailDeferred_.empty())return;auto first=thumbnailDeferred_.begin();auto callback=std::move(first->second);thumbnailDeferred_.erase(first);try{callback();}catch(const std::exception& e){status_=U"缩略图失败："+unicodeText(e.what());}if(!thumbnailDeferred_.empty())thumbnailTimer_.start();});

    floatingViewportSaveTimer_.Tick.connect([this]{floatingViewportSaveTimer_.stop();saveWorkspaceSizes();});
    advancedNoticeTimer_.Tick.connect([this]{advancedNoticeTimer_.stop();advancedNotice_=false;invalidate();});

    recoveryDirectory_=std::move(recoveryRoot);

    setFocusStop(true); setExpansive(true);

    loopTrackTimer_.Tick.connect([this]{if(loopTrackDrag_){if(!hasCapture())finishLoopTrackResize(true);else updateLoopTrackResize(loopTrackDrag_->pointer,true);}});

    timelineScrollTimer_.Tick.connect([this]{if(timelineGesture_.kind){if(!hasCapture())finishTimelineGesture(true);else updateTimelineGesture(timelineGesture_.pointer,timelineGesture_.copy,true);}});

    antsTimer_.Tick.connect([this]{

      if(!currentView().showSelectionOutline || !currentDocument().selection() || !documentOpen_ || homeOpen_ || !isVisible()){antsTimer_.stop();return;}

      if(floatingDragging_||selectionBoxDragging_)return;
      antsOffset_=(antsOffset_+1)&7;
      if(tileRepeatIdentity_==currentDocument().identity()&&currentView().tileRepeat!=repeat::Mode::Off){invalidateRect(canvasViewport());return;}

      const auto& s=*currentDocument().selection();const double scale=canvasScale();

      auto dirty=projectCanvasDrawingBounds(gfx::RectT<double>(std::floor(currentView().canvas.x+s.x*scale)-2,std::floor(currentView().canvas.y+s.y*scale)-2,std::ceil(s.width*scale)+5,std::ceil(s.height*scale)+5));

      dirty&=canvasViewport();invalidateRect(dirty);

    });

    celNavigationTimer_.Tick.connect([this]{celNavigationTick(std::chrono::steady_clock::now());});

    auto scroll=[this](bool vertical){auto bar=new DialogBackground<PixelScrollBar>(skin_,vertical);configureDialogBackground(bar);addChild(bar);return bar;};

    railScrollBar_=scroll(true);railScrollBar_->changed=[this](int value){railScrollPixels_=value;layoutToolRail();invalidate();};railVerticalScrollBar_=railScrollBar_;railHorizontalScrollBar_=scroll(false);railHorizontalScrollBar_->changed=[this](int value){railScrollPixels_=value;layoutToolRail();invalidate();};railHorizontalScrollBar_->setVisible(false);

    timelineHorizontal_=scroll(false);timelineVertical_=scroll(true);timelineHorizontal_->setMaterialOpacity(255,255);timelineVertical_->setMaterialOpacity(255,255);canvasHorizontal_=scroll(false);canvasVertical_=scroll(true);canvasHorizontal_->setTransparent(false);canvasVertical_->setTransparent(false);homeScrollBar_=scroll(true);errorScrollBar_=scroll(true);preferenceNavBar_=scroll(true);preferenceContentBar_=scroll(true);

    preferenceNavBar_->changed=[this](int value){preferenceNavPixels_=value;layoutModal();invalidateRect(dialogDisplayBounds());};

    preferenceContentBar_->changed=[this](int value){preferenceContentPixels_=value;layoutModal();invalidateRect(dialogDisplayBounds());};

    const auto scrollTimeline=[this](SpaceDragScroll::Position p){
      if(p.x==currentView().frames*timelineFrameWidth()*uiScale+currentView().frameRemainder&&p.y==currentView().layers*timelineRowHeight()*uiScale+currentView().layerRemainder)return;
      currentView().frames=p.x/(timelineFrameWidth()*uiScale);currentView().frameRemainder=p.x%(timelineFrameWidth()*uiScale);
      currentView().layers=p.y/(timelineRowHeight()*uiScale);currentView().layerRemainder=p.y%(timelineRowHeight()*uiScale);
      const auto l=columnLayout(uiLogical(clientBounds()),2);
      const auto coverage=toDisplay(gfx::Rect(l.workX,l.layerTop,l.workW,l.bottom-l.layerTop));
      // Every moved hit widget belongs to this final repaint. Avoid walking
      // the entire UI tree for each intermediate control rectangle.
      {const ScopedGeometryDamage damage(coverage);layoutLayers();}
      invalidateRect(coverage);
    };
    timelineHorizontal_->changed=[this,scrollTimeline](int value){scrollTimeline({value,currentView().layers*timelineRowHeight()*uiScale+currentView().layerRemainder});};
    timelineVertical_->changed=[this,scrollTimeline](int value){scrollTimeline({currentView().frames*timelineFrameWidth()*uiScale+currentView().frameRemainder,value});};

    homeScrollBar_->changed=[this](int value){homeScrollPixels_=value;layoutHome();invalidate();};

    errorScrollBar_->changed=[this](int value){errorScrollPixels_=value;modalErrorScroll_=value/(12*uiScale);layoutModal();invalidateRect(dialogDisplayBounds());};

    canvasHorizontal_->changed=[this](int value){const auto v=canvasViewport();const auto b=canvasDisplayBounds();const double start=v.x,page=v.w,size=b.w;const double upper=clampVirtualCanvasAxis(INFINITY,start,page,size),lower=clampVirtualCanvasAxis(-INFINITY,start,page,size),unit=std::max(1.,(upper-lower+page)/(INT_MAX-1.));panCanvasDisplay(upper-value*unit-b.x,0);constrainCanvas();saveDocumentView();invalidateRect(canvasViewport());};

    canvasVertical_->changed=[this](int value){const auto v=canvasViewport();const auto b=canvasDisplayBounds();const double start=v.y,page=v.h,size=b.h;const double upper=clampVirtualCanvasAxis(INFINITY,start,page,size),lower=clampVirtualCanvasAxis(-INFINITY,start,page,size),unit=std::max(1.,(upper-lower+page)/(INT_MAX-1.));panCanvasDisplay(0,upper-value*unit-b.y);constrainCanvas();saveDocumentView();invalidateRect(canvasViewport());};

    paletteGrowthHandle_=button(U"",[]{});paletteGrowthHandle_->centerCaption=true;paletteGrowthHandle_->skinStyle="palette-resize";paletteGrowthHandle_->setTransparent(true);paletteGrowthHandle_->pointerPress=[this](const ui::MouseMessage& mouse){beginPaletteGrowth(mouse);};paletteGrowthHandle_->paletteViewport=[this]{return paletteViewportBounds();};

    paletteHorizontalBar_=scroll(false);paletteHorizontalBar_->changed=[this](int value){currentView().paletteScrollX=value;layoutPalette(0);invalidateRect(paletteContentBounds());};

    paletteScrollBar_=scroll(true);paletteScrollBar_->changed=[this](int value){currentView().paletteScroll=value;layoutPalette(0);invalidateRect(paletteContentBounds());};

    registerScrollDrag([this]{return columnShown(0)?paletteViewportBounds():gfx::Rect();},{

      [this]{return SpaceDragScroll::Position{currentView().paletteScrollX,currentView().paletteScroll};},

      [this]{const auto viewport=paletteViewportBounds();return SpaceDragScroll::Position{paletteHorizontalBar_&&paletteHorizontalBar_->isVisible()?std::max(0,paletteHorizontalBar_->size()-viewport.w):0,paletteScrollBar_&&paletteScrollBar_->isVisible()?std::max(0,paletteScrollBar_->size()-viewport.h):0};},

      [this](SpaceDragScroll::Position p){if(currentView().paletteScrollX==p.x&&currentView().paletteScroll==p.y)return;currentView().paletteScrollX=p.x;currentView().paletteScroll=p.y;layoutPalette(0);invalidateRect(paletteContentBounds());}});

    registerScrollDrag([this]{return columnShown(2)?timelineRowViewport():gfx::Rect();},{

      [this]{return SpaceDragScroll::Position{currentView().frames*timelineFrameWidth()*uiScale+currentView().frameRemainder,currentView().layers*timelineRowHeight()*uiScale+currentView().layerRemainder};},

      [this]{const auto m=timelineScrollMetrics(columnLayout(uiLogical(clientBounds()),2));return SpaceDragScroll::Position{std::max(0,m.contentWidth-m.width),std::max(0,m.contentHeight-m.height)};},

      scrollTimeline});

    paletteSelectionOverlay_=new FloatingColumnSurface;paletteSelectionOverlay_->setTransparent(true);addChild(paletteSelectionOverlay_);

    paletteSelectionOverlay_->paint=[this](ui::Graphics& g){const bool hover=paletteMousePosition_ && paletteOutlineContains(*paletteMousePosition_);paintPaletteContour(skin_,paletteSelectionEdges_,g,paletteSelectionOverlay_->bounds().origin(),paletteViewportBounds(),hover);};

    paletteSelectionOverlay_->pointer=[this](ui::Message* msg){if(pending_!=Pending::None)return false;if(msg->type()==ui::kMouseDownMessage){const auto mouse=static_cast<ui::MouseMessage*>(msg);beginPalettePointer(paletteManual_?paletteSlotAt(mouse->position()):std::min(paletteSlotAt(mouse->position()),paletteButtonIds_.size()-1),*mouse);return true;}return false;};

    auto pollSchedule=std::make_shared<workspace::TaskPollSchedule>(
      workspace::TaskPollSchedule::Catalog{{[this]{galleryTick();}},
       {[this]{homeFolderTick();}},
       {[this]{homeRecoveryTick();},[this]{return std::size_t(recoveryCatalogWorker_.valid())+std::size_t(recoveryDiscardWorker_.valid());}}},
      workspace::TaskPollSchedule::Capture{{[this]{timelapseTick();}},
       {[this]{liquifyTick();}},
       {[this]{if(brushFeedback_.brushPreferencesPending_ && !brushFeedback_.modifierBrushSize_ && std::chrono::steady_clock::now()>=brushFeedback_.brushPreferencesDue_)flushBrushSizePreferences();},[this]{return std::size_t(brushFeedback_.brushPreferencesPending_);}}},
      workspace::TaskPollSchedule::Persistence{{[this]{saveTick();},[this]{return backgroundSaves_.size()+std::size_t(saveJob_.snapshot.has_value()||saveJob_.worker.valid());}},
       {[this]{framePngTick();},[this]{return std::size_t(framePngTask_.busy());}}},
      workspace::TaskPollSchedule::Interaction{{[this]{if(paletteGesture_ && !paletteGesture_->active && !paletteGesture_->moving && !paletteGesture_->secondary && std::chrono::steady_clock::now()-paletteGesture_->began>=std::chrono::milliseconds(360))updatePalettePointer(paletteGesture_->origin);}},
       {[this]{playbackTick();}}},
      workspace::TaskPollSchedule::Maintenance{{[this]{recoveryTick();}},
       {[this]{usageStatisticsTick();}}},
      workspace::TaskPollSchedule::Preview{{[this]{convolutionTick();},[this]{return convolution_.controller.pendingCount();}},
       {[this]{antiAliasTick();},[this]{return antiAlias_.controller.pendingCount();}},
       {[this]{gradientMapTick();},[this]{return gradientMap_.controller.pendingCount();}},
       {[this]{wandTick();},[this]{return wand_.pendingCount();}},
       {[this]{gradientTick();},[this]{return std::size_t(gradientRequest_);}},
       {[this]{shapeTick();},[this]{return std::size_t(shapeRequest_);}}});
    recoveryTimer_=new ui::Timer(16,this);recoveryTimer_->Tick.connect([pollSchedule]{
      pollSchedule->poll(InteractionProfile::get().tasks);
    });recoveryTimer_->start();

    commands_.push_back(button(U"新建",[this]{ask(Pending::New);}));

    documentTabNew_=button(U"",[this]{ask(Pending::New);});documentTabNew_->iconSkin=&toolIcons_;documentTabNew_->icon="plus";documentTabNew_->tabAdd=true;

    documentTabClose_=button(U"",[this]{activateProject(0);ask(Pending::CloseDocument);});documentTabClose_->iconSkin=&toolIcons_;documentTabClose_->icon="close";documentTabClose_->bareTabIcon=true;

    commands_.push_back(button(U"画笔",[this]{if(shapeDragging_ || gradientPending_ || gradientDragging_)return;currentDocument().commitFloatingPaste();cancelStroke();currentTools().liquifyTool=false;currentTools().liquifyReset.position.reset();currentTools().smoothTool=false;currentTools().airbrushTool=false;currentTools().rotateTool=false;currentTools().textTool=false;currentTools().moveTool=false;currentTools().selectionTool=false;currentTools().shapeTool=false;currentTools().eyedropperTool=false;currentTools().zoomTool=false;currentTools().gradientTool=false;currentTools().fillTool=false;currentTools().handTool=false;currentTools().eraser=false;updateNavigationCursor();refresh();}));

    commands_.push_back(button(U"橡皮",[this]{if(shapeDragging_ || gradientPending_ || gradientDragging_)return;currentDocument().commitFloatingPaste();cancelStroke();currentTools().liquifyTool=false;currentTools().liquifyReset.position.reset();currentTools().smoothTool=false;currentTools().airbrushTool=false;currentTools().rotateTool=false;currentTools().textTool=false;currentTools().moveTool=false;currentTools().selectionTool=false;currentTools().shapeTool=false;currentTools().eyedropperTool=false;currentTools().zoomTool=false;currentTools().gradientTool=false;currentTools().fillTool=false;currentTools().handTool=false;currentTools().eraser=true;updateNavigationCursor();refresh();}));

    commands_.push_back(button(U"撤销",[this]{requestHistoryAction(workspace::HistoryAction::Undo);}));

    commands_.push_back(button(U"重做",[this]{requestHistoryAction(workspace::HistoryAction::Redo);}));

    commands_.push_back(button(U"手",[this]{if(shapeDragging_ || gradientPending_ || gradientDragging_)return;currentDocument().commitFloatingPaste();cancelStroke();currentTools().liquifyTool=false;currentTools().liquifyReset.position.reset();currentTools().smoothTool=false;currentTools().airbrushTool=false;currentTools().rotateTool=false;currentTools().textTool=false;currentTools().moveTool=false;currentTools().shapeTool=false;currentTools().eyedropperTool=false;currentTools().zoomTool=false;currentTools().gradientTool=false;currentTools().fillTool=false;currentTools().handTool=true;updateNavigationCursor();refresh();}));

    createToolRail();

    loadPaletteSize();

    try{const auto path=palettePreferencePath().parent_path()/"animation-playback.txt";if(std::filesystem::exists(path)){std::ifstream in(path);readPlaybackPreferences(in);}}catch(const std::exception& e){savedPlaybackRate_=currentPlayback().rate=1;savedPlaybackReturnToStart_=currentPlayback().returnToStart=false;savedPlaybackMode_.reset();status_=U"播放偏好读取失败："+unicodeText(e.what());}

    layerLabelSeparator_=new LayerLabelSeparator;layerLabelSeparator_->process=[this](ui::Message* msg){return processLayerLabelResize(msg);};addChild(layerLabelSeparator_);

    try{const auto path=palettePreferencePath().parent_path()/"layer-label-width.txt";if(std::filesystem::exists(path)){std::ifstream in(path);std::string value;if(!in || !std::getline(in,value))throw std::runtime_error("Cannot read layer label width");layerLabelWidth_.physical=layerlabel::load(value);}}catch(const std::exception& e){layerLabelReadable_=false;status_=U"图层列宽读取失败，保存已禁用："+unicodeText(e.what());}

    try{auto settings=animationprefs::load(palettePreferencePath().parent_path()/"animation-settings.json",palettePreferencePath().parent_path()/"onion-skin.txt");onion_=settings.onion;skipDisabledFrames_=settings.skipDisabledFrames;}catch(const std::exception& e){animationSettingsReadable_=false;status_=U"动画设置读取失败，保存已禁用："+unicodeText(e.what());}

    // Recent colors belong to this project session; do not import prior runs.

    for(const auto icon:{"up","down","restore","paletteCenter","moreLines","paletteLocal","extractColors","autoSlice","rotateClockwise90","selectionFlipHorizontal","selectionFlipVertical","properties","workspace","aspectLink","selectionOutline","lock","unlock","undo","redo","dither","image","checkboxUnchecked","checkboxChecked","more","brush-round","brush-square","brush-line","liquify-mode-push","liquify-mode-inflate","liquify-mode-deflate","liquify-mode-twist-clockwise","liquify-mode-twist-counter-clockwise","ink-simple","ink-copy-alpha-color","ink-lock-alpha","pressure-dynamics","symmetry-horizontal","symmetry-vertical","symmetry-diagonal-up","symmetry-diagonal-down","symmetry-rotational","close","plus","minus","follow","canvasTopLeft","canvasTop","canvasTopRight","canvasLeft","canvasAnchorCenter","canvasRight","canvasBottomLeft","canvasBottom","canvasBottomRight","eye","eyeOff","delete","playback-first","playback-previous","playback-play","playback-pause","playback-next","playback-last","left","right","check","copy","link","onion","animation-auto-link-off","animation-auto-link-on","newFolder","ungroupFolder","gradientMap","tileModeEdit","tileModeCreate","tileModeHybrid","tilePaint","tilemap","freeTile","linkedLayer","convertTo","mergeDown","mergeVisible","clippingMask","layerMask","layerStyle","paste","clearRecords","info","swap","move","home","folder","folderOpen","save","import","export","refresh","selection-pivot","draw-with-anchor","anchor-preset-nw","anchor-preset-n","anchor-preset-ne","anchor-preset-w","anchor-preset-center","anchor-preset-e","anchor-preset-sw","anchor-preset-s","anchor-preset-se","gradient-linear","gradient-radial","gradient-stop","about-git-fork","about-external-link","pin","project-pencil","project-drawing-time","project-layer-count"}) for(const auto suffix:{"","-disabled"}) {

      const auto name=std::string(icon)+suffix;const auto atlas=skin_.assets.patches.find("icon."+name);toolIcons_.assets.patches[name]=atlas==skin_.assets.patches.end()?importSkinPng(assets_/"utility-icons"/(name+".png"),32):atlas->second;

    }

    for(const auto icon:{"selection-replace","selection-add","selection-subtract","selection-intersect","selection-shrink","selection-pivot-preset-0","selection-pivot-preset-1","selection-pivot-preset-2","selection-pivot-preset-3","selection-pivot-preset-4","selection-pivot-preset-5","selection-pivot-preset-6","selection-pivot-preset-7","selection-pivot-preset-8"})for(const auto suffix:{"","-disabled"}){const auto name=std::string(icon)+suffix;toolIcons_.assets.patches[name]=importSkinPng(assets_/"utility-icons"/(name+".png"),32);}

    toolIcons_.assets.patches["frame-move"]=importSkinPng(assets_/"utility-icons"/"frame-move.png",32);
    toolIcons_.assets.patches["frame-disabled"]=importSkinPng(assets_/"utility-icons"/"frame-disabled.png",32);
    for(const auto icon:{"playback-first","playback-previous","playback-play","playback-next","playback-last","onion","plus","delete","plus","newFolder","eye","lock","animation-auto-link-off"}){const auto index=timelineInactive_.size();auto b=timelineButton(U"",[this,index]{switch(index){case 0:toolbarSelectFrame(0);break;case 1:toolbarStepFrame(-1);break;case 2:togglePlayback();break;case 3:toolbarStepFrame(1);break;case 4:toolbarSelectFrame(currentDocument().timeline().state().frames.size()-1);break;case 5:toggleOnion();break;case 6:frameAction(0);break;case 7:deleteTimelineItems();break;case 8:createLayer();break;case 10:{const auto& state=currentDocument().timeline().state();std::vector<std::string> ids;for(const auto& group:state.groups)if(!group.parentGroupId)ids.push_back(group.id);for(const auto& layer:state.layers)if(!layer.groupId)ids.push_back(layer.id);const bool value=!std::all_of(ids.begin(),ids.end(),[this](const auto& id){return visibilityValue(id);});currentDocument().beginVisibilityGesture();for(const auto& id:ids)currentDocument().previewVisibilityGesture(id,value);currentDocument().commitVisibilityGesture();refresh();break;}case 11:{const auto& state=currentDocument().timeline().state();std::vector<std::string> ids;for(const auto& group:state.groups)if(!group.parentGroupId)ids.push_back(group.id);for(const auto& layer:state.layers)if(!layer.groupId)ids.push_back(layer.id);const bool value=std::all_of(ids.begin(),ids.end(),[this](const auto& id){return !lockValue(id);});currentDocument().beginLockGesture();for(const auto& id:ids)currentDocument().previewLockGesture(id,value);currentDocument().commitLockGesture();refresh();break;}case 12:{const auto ids=autoLinkVisibleTargets();const bool value=!std::all_of(ids.begin(),ids.end(),[this](const auto& id){return autoLinkValue(id);});currentDocument().beginAutoLinkGesture();for(const auto& id:ids)currentDocument().previewAutoLinkGesture(id,value);currentDocument().commitAutoLinkGesture();refresh();break;}}});b->iconSkin=&toolIcons_;b->icon=icon;b->skinStyle=index<10?"icon_button":"timeline-row";if(index<10){b->iconGroupIndex=int(index<5?index:index<8?index-5:index-8);b->iconGroupCount=index<5?5:3;}timelineInactive_.push_back(b);if(index==5)b->context=[this]{showOnionMenu();};if(index==2)b->context=[this]{showPlaybackMenu();};}

    layerEye_=timelineButton(U"",[this]{const TimelineRows rows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_);const auto* node=rows.at(currentView().layers);if(!node)return;const auto id=node->id;currentDocument().beginVisibilityGesture();currentDocument().previewVisibilityGesture(id,!visibilityValue(id));currentDocument().commitVisibilityGesture();refresh();});layerEye_->iconSkin=&toolIcons_;layerEye_->skinStyle="timeline-row";

    layerRow_=timelineButton(currentDocument().layer().name,[]{});

    layerRow_->skinStyle="timeline-row";

    layerRow_->doubleClick=[this]{showLayerOpacity();};

    try{const auto path=palettePreferencePath().parent_path()/"layer-side-dock-auto-hide.txt";if(std::filesystem::exists(path)){if(std::filesystem::file_size(path)>16)throw std::runtime_error("Invalid side dock preference");std::ifstream in(path);std::string value;if(!(in>>value)||(value!="true"&&value!="false")||!(in>>std::ws).eof())throw std::runtime_error("Invalid side dock preference");layerSideDockAutoHide_=value=="true";}}catch(const std::exception& e){layerSideDockReadable_=false;status_=U"图层侧边隐藏设置读取失败，保存已禁用："+unicodeText(e.what());}
    {std::ifstream in(palettePreferencePath().parent_path()/"layer-display-density.txt");std::string value;in>>value;for(int i=0;i<6;++i)if(value==timelineDensityKeys_[i])timelineDensity_=i;}

    try{layerQuickActions_=layerquick::load(palettePreferencePath().parent_path()/"layer-quick-actions.json");auto path=palettePreferencePath().parent_path()/"layer-quick-actions-layout-v1.txt";std::ifstream in(path);int x,y,w,h;if(in>>x>>y>>w>>h)layerQuickDialogGeometry_={x,y,std::clamp(w,340,640),std::clamp(h,360,760)};}catch(const std::exception& e){status_=U"快捷操作偏好读取失败："+unicodeText(e.what());}

    layerQuickSettings_=button(U"",[this]{showLayerQuickActions();});layerQuickSettings_->iconSkin=&toolIcons_;layerQuickSettings_->icon="properties";layerQuickSettings_->skinStyle="icon_button";layerQuickSettings_->hover=[this]{status_=U"图层设置";invalidateRect(statusBounds());};

    for(int i=0;i<layerquick::limit;++i){auto b=button(U"",[this,i]{const auto quick=layerquick::visible(layerQuickActions_,[this](const std::string& id){return menuCommands_.connected(id);});if(i<int(quick.size()))menuCommands_.invoke(quick[i].id);});b->iconSkin=&toolIcons_;b->skinStyle="icon_button";b->hover=[this,i]{const auto quick=layerquick::visible(layerQuickActions_,[this](const std::string& id){return menuCommands_.connected(id);});if(i<int(quick.size()))status_=layerquick::find(quick[i].id)->label;invalidateRect(statusBounds());};layerQuickButtons_.push_back(b);}

    layerProperties_=button(U"",[this]{openSelectedLayerProperties();});layerProperties_->iconSkin=&toolIcons_;layerProperties_->icon="properties";layerProperties_->skinStyle="icon_button";layerProperties_->iconGroupIndex=2;layerProperties_->iconGroupCount=3;

    layerHeaderOpacity_=new PixelSlider(font_,skin_);addChild(layerHeaderOpacity_);

    layerHeaderOpacity_->interactionBegin=[this]{currentDocument().beginLayerOpacity();};

    layerHeaderOpacity_->changed=[this](int value){currentDocument().previewLayerOpacity(value/100.0);invalidate();};

    layerHeaderOpacity_->interactionCommit=[this]{currentDocument().commitLayerOpacity();refresh();};

    layerHeaderOpacity_->interactionCancel=[this]{currentDocument().cancelLayerOpacity();refresh();};

    createToolOptions();createGradientOptions();connectLegacyPropertyRanges();createShapeOptions();createEyedropperOptions();createMoveOptions();createSliceOptions();initializePropertyEntryWidths();

    try{std::ifstream in(palettePreferencePath().parent_path()/"symmetry.txt");if(in){for(int i=0;i<5;++i)in>>symmetryFlag(i);in>>symmetryLocked_>>symmetryThickness_>>symmetryColor_;symmetryThickness_=std::clamp(symmetryThickness_,1,8);persistedSymmetryAxes_=currentDocument().symmetryAxes;symmetryInitialized_=symmetryHas(currentDocument().symmetryAxes);}}catch(const std::exception& e){status_=U"对称偏好读取失败："+unicodeText(e.what());}createFillPatternOptions();migratePropertyDropdowns();

    paletteActions_=button(U"",[this]{showPaletteActions();});

    paletteActions_->iconSkin=&toolIcons_;paletteActions_->icon="properties";

    paletteActions_->iconGroupCount=2;paletteActions_->iconGroupIndex=1;

    paletteLibrary_=button(U"",[this]{openStoredPaletteLibrary();});paletteLibrary_->iconSkin=&toolIcons_;paletteLibrary_->icon="paletteLocal";

    paletteLibrary_->iconGroupCount=2;paletteLibrary_->iconGroupIndex=0;paletteLibrary_->setEnabled(true);

    paletteLibrary_->hover=[this]{status_=U"选择本地色板";invalidateRect(statusBounds());};

    paletteActions_->hover=[this]{status_=U"颜色尺寸 · Ctrl + 滚轮调整";invalidateRect(statusBounds());};

    paletteLock_=button(U"",[this]{togglePaletteLock();});paletteLock_->iconSkin=&toolIcons_;

    paletteLock_->hover=[this]{status_=paletteLocked_?U"锁定：改变角色颜色不修改色卡":U"解锁：改变已绑定的角色颜色会修改色卡";invalidateRect(statusBounds());};

    primaryRole_=button(U"",[this]{showRoleColorEditor(false);});

    secondaryRole_=button(U"",[this]{showRoleColorEditor(true);});
    bindGlobalColorDrag(*primaryRole_,[this](Pixel c){setSharedColor(c,false);refresh();});
    bindGlobalColorDrag(*secondaryRole_,[this](Pixel c){setSharedColor(c,true);refresh();});

    primaryRole_->hover=[this]{status_=U"前景色 · 点击编辑 HEX";invalidateRect(statusBounds());};

    secondaryRole_->hover=[this]{status_=U"背景色 · 点击编辑 HEX";invalidateRect(statusBounds());};

    extractNameInput_=new PixelEntry(font_,skin_);addChild(extractNameInput_);extractNameInput_->setVisible(false);extractNameInput_->accept=[this]{resolve(true);};extractNameInput_->cancel=[this]{resolve(false);};

    for(int i=0;i<int(extractModeButtons_.size());++i){
      auto* mode=button(U"",[this,i]{extractMode_=i;layoutModal();invalidateRect(dialogDisplayBounds());});
      mode->setVisible(false);
      extractModeButtons_[i]=mode;
    }

    createAdjustmentControls();

    createGradientMapControls();createAntiAliasControls();createConvolutionControls();createPreferencesControls();createReplaceControls();createResizeControls();createStaticExportControls();createSpriteSheetControls();createGifExportControls();createExportFormatControl();createExportScalePresets();createExportComponents();createSheetImportControls();

    paletteInput_=new FrameDurationPaletteEntry(font_,skin_);static_cast<FrameDurationPaletteEntry*>(paletteInput_)->durationCommit=[this]{commitFrameDurationDraft();};static_cast<FrameDurationPaletteEntry*>(paletteInput_)->durationWheel=[this](int delta){if(pending_!=Pending::FrameDuration)return;const int duration=std::clamp(currentDocument().frame().duration+delta*10,1,60000);currentDocument().previewFrameDuration(duration);paletteInput_->setText(std::to_string(duration));};addChild(paletteInput_);paletteInput_->setVisible(false);

    for(int i=0;i<4;++i){auto& input=loopInputs_[i];input=i==0?new PixelEntry(font_,skin_):new LoopNumberEntry(font_,skin_);input->numeric=i!=0;addChild(input);input->setVisible(false);input->accept=[this]{resolve(true);};input->cancel=[this]{resolve(false);};if(i){auto number=static_cast<LoopNumberEntry*>(input);number->scrubLabel();number->committed=[this]{invalidate();};input->Change.connect([number]{number->updateLiveValue();});}else input->Change.connect([this]{invalidate();});}

    loopRepeat_=button(U"重复次数",[this]{toggleLoopRepeat();});loopRepeat_->iconSkin=&toolIcons_;loopRepeat_->bareIconWithCaption=true;loopRepeat_->setVisible(false);

    auto loopDropdown=new DialogBackground<PixelDropdown>(font_,skin_);configureDialogBackground(loopDropdown);addChild(loopDropdown);loopDirection_=loopDropdown;

    loopDropdown->setOptions({U"\u6b63\u5411",U"\u53cd\u5411",U"\u6b63\u5411\u5f80\u8fd4",U"\u53cd\u5411\u5f80\u8fd4"});

    loopDropdown->changed=[this](int index){if(!loopDraft_)return;const char* directions[]{"forward","reverse","ping-pong","ping-pong-reverse"};loopDraft_->direction=directions[index];updateLoopDirection();invalidate();};loopDirection_->setVisible(false);

    createStoredPaletteControls();

    for(int i=0;i<24;++i){auto b=button(U"",[]{});b->paletteCell=true;b->setFocusStop(false);b->setVisible(false);paletteSavePreview_.push_back(b);}

    paletteInput_->accept=[this]{resolve(pending_==Pending::PaletteSave || pending_==Pending::BrushFolderName || pending_==Pending::PaletteName || pending_==Pending::PaletteExtract || pending_==Pending::LayerOpacity);};

    paletteInput_->Change.connect([this]{if(pending_==Pending::BrushFolderName&&!status_.empty()){status_.clear();refresh();}if(pending_==Pending::PaletteSave)paletteSaveName_=unicodeText(paletteInput_->text());if(pending_==Pending::LayerOpacity){const auto name=unicodeText(paletteInput_->text());previewLayerProperty(*this,LayerPropertyField::Name,[this,name]{currentDocument().previewLayerName(name);});}if(pending_==Pending::OnionValue)previewOnionValue();});

    paletteInput_->cancel=[this]{resolve(false);};

    paletteInput_->blur=[this]{if(pending_==Pending::ColorRole) commitPaletteHex();else if(pending_==Pending::FrameDuration&&static_cast<FrameDurationPaletteEntry*>(paletteInput_)->durationMode)commitFrameDurationDraft();};

    panelTabs_.push_back(button(U"色板",[this]{cancelStroke();refresh();}));

    panelTabs_[0]->context=[this]{showColumnContextMenu(Column::Palette);};

    dockingTabs_[0]=panelTabs_[0];const char32_t* dockNames[]{U"色板",pickerColumnName(1),U"图层",U"预览",pickerColumnName(4),pickerColumnName(5),pickerColumnName(6),pickerColumnName(7),U"历史",U"参考图",U"数位板辅助",U"瓦片集",U"图案笔刷",U"实例图层",U"资源管理器"};
    static_assert(std::size(dockNames)==panels::columnCount,"Every column requires an initial title");

    for(int id=1;id<panels::columnCount;++id)dockingTabs_[id]=button(dockNames[id],[this,id]{docking_.select(id);refresh();saveWorkspaceSizes();});

    for(int id=0;id<panels::columnCount;++id){dockingTabs_[id]->pointerPress=[this,id](const ui::MouseMessage& m){beginPanelGesture(id,m);};dockingTabs_[id]->context=[this,id]{showColumnContextMenu(Column(id));};}

    const char* closeCommands[]{"togglePalettePanel","toggleColorPanel","toggleLayersPanel"};

    for(int id=0;id<3;++id){columnClose_[id]=button(U"",[this,command=std::string(closeCommands[id])]{cancelStroke();menuCommands_.invoke(command);saveWorkspaceSizes();});columnClose_[id]->iconSkin=&toolIcons_;columnClose_[id]->icon="close";columnClose_[id]->skinStyle="icon_button";columnClose_[id]->setVisible(false);}

    panelDockTimer_.setInterval(8);
    panelDockTimer_.Tick.connect([this]{tickPanelGesture();});

    auto hostClip=std::make_shared<ui_motion::HostPaintClip>();
    hostClip->clip=[this](ui::Widget& widget,gfx::Region region){
      auto direct=&widget;while(direct->parent()&&direct->parent()!=this)direct=direct->parent();
      if(modalControl(direct)||direct==modalSurface_)return region;
      if(pending_!=Pending::None&&modalSurface_&&modalSurface_->isVisible())
        region-=gfx::Region(modalSurface_->bounds());
      // Home hides all workspace columns; their stored floating rectangles must
      // not punch holes in independently repainted home controls.
      if(region.isEmpty()||homeOpen_)return region;
      // The child order is also the pointer hit order. Clip only earlier
      // siblings, including independently painted controls inside a panel.
      if(getProperty("moonsprite.floating-document-paint-clip")&&direct->parent()==this){
        const auto& ordered=children();
        const auto damage=region.bounds();
        for(auto it=ordered.rbegin();it!=ordered.rend()&&*it!=direct;++it){
          auto above=*it;
          if(above->bounds().intersects(damage)&&above->isVisible()&&above->getProperty("moonsprite.document-pane-surface"))
            region-=gfx::Region(above->bounds());
        }
        if(region.isEmpty())return region;
      }
      const int own=widgetColumn(direct);const auto geometry=columnGeometry(uiLogical(clientBounds()));
      for(const auto& pane:documentPanes_.floating)if(pane.pinned&&(direct->getProperty("moonsprite.document-pane."+pane.document)||direct->getProperty("moonsprite.document-controls."+pane.document)))return region;
      for(int id=0;id<panels::columnCount;++id)if(geometry.shown[id]&&columnFloating(id)){
        if(ui_motion::enteringColumn(*this,id))continue;
        if(own>=0&&docking_.groupOf(own)==docking_.groupOf(id))continue;
        if(own>=0&&columnFloating(own)&&(groupFocus(id)<groupFocus(own)||(groupFocus(id)==groupFocus(own)&&docking_.groupOf(id)<docking_.groupOf(own))))continue;
        const auto r=geometry.panel[id];region-=gfx::Region(toDisplay({r.x,r.y,r.w,r.h}));
      }
      return region;
    };setProperty(hostClip);
    auto backdrop=std::make_shared<ui_motion::HostControlBackdrop>();
    backdrop->paint=[this](ui::Widget& child,ui::Graphics& target,const gfx::Rect& damage){
      if(pending_==Pending::None){
        if(homeOpen_||advancedActive()||
           (!dynamic_cast<PixelEntry*>(&child)&&!dynamic_cast<PixelDropdown*>(&child)&&!dynamic_cast<PixelSlider*>(&child)))return false;
        const auto layout=workspaceLayout(uiLogical(clientBounds()));
        if(!toDisplay({layout.workX,optionsTop(),layout.workW,Layout::optionsHeight}).contains(child.bounds()))return false;
        ui::Graphics background(target.display(),base::AddRef(target.getInternalSurface()),bounds().x,bounds().y);
        background.saveClip();
        background.clipRect(gfx::Rect(damage).offset(-bounds().origin()));
        {UiPaintScale scale(background);paintWorkLayer(background,uiLogical(clientBounds()));}
        background.restoreClip();
        return true;
      }
      if(!modalSurface_||!modalSurface_->isVisible()||!modalControl(&child))return false;
      const auto frame=modalSurface_->bounds();
      if(!frame.contains(damage)||!dialogFrameUnderlay(skin_,frame,gfx::Region(damage)).isEmpty())return false;
      for(auto* sibling:children()){
        if(sibling!=&child&&sibling!=modalSurface_&&sibling->bounds().intersects(damage)&&
           sibling->isVisible()&&modalControl(sibling)&&!ui_motion::parentPainted(*sibling))return false;
      }
      ui::Graphics background(target.display(),base::AddRef(target.getInternalSurface()),bounds().x,bounds().y);
      background.saveClip();
      background.clipRect(gfx::Rect(damage).offset(-bounds().origin()));
      paintDialog(background);
      background.restoreClip();
      return true;
    };
    setProperty(backdrop);
    modalSurface_=new FloatingColumnSurface;addChild(modalSurface_);

    modalSurface_->paint=[this](ui::Graphics& child){
      const auto frame=modalSurface_->bounds();const auto clip=child.getClipBounds().offset(frame.origin()-bounds().origin());
      ui::Graphics g(child.display(),base::AddRef(child.getInternalSurface()),bounds().x,bounds().y);g.saveClip();g.clipRect(clip);
      // The sheet's border contains alpha. Rebuild its underlay, not its opaque
      // body, so repeated partial paints cannot accumulate the shadow.
      const auto edges=dialogFrameUnderlay(skin_,frame,gfx::Region(gfx::Rect(clip).offset(bounds().origin())));
      if(!edges.isEmpty()){
          struct HiddenForm {std::vector<ui::Widget*> items;~HiddenForm(){for(auto w:items)w->disableFlags(ui::HIDDEN);}} hidden;
          for(auto w:children())if((w==modalSurface_||modalControl(w))&&!w->hasFlags(ui::HIDDEN)){hidden.items.push_back(w);w->enableFlags(ui::HIDDEN);}
          // Widget::paint is private in the MIT UI API. Send the existing
          // paint messages in its breadth-first order onto the same back layer.
          std::vector<ui::Widget*> queue{this};
          for(std::size_t i=0;i<queue.size();++i){auto w=queue[i];if(!w->isVisible())continue;
            queue.insert(queue.end(),w->children().begin(),w->children().end());
            if(!w->bounds().intersects(edges.bounds())||ui_motion::parentPainted(*w))continue;
            gfx::Region visible;w->getDrawableRegion(visible,ui::Widget::kCutTopWindows);visible&=edges;
            for(const auto& rect:visible){
              g.saveClip();g.clipRect(gfx::Rect(rect).offset(-bounds().origin()));
              ui::PaintMessage message(0,rect);message.setDisplay(display());message.setRecipient(w);w->sendMessage(&message);
              g.restoreClip();
            }
          }
      }
      paintDialog(g);g.restoreClip();
    };

    modalSurface_->pointer=[this](ui::Message* msg){return pending_!=Pending::None&&processSizeDrag(msg);};

    dockFeedback_=new DockFeedback;dockFeedback_->paint=[this](ui::Graphics& g){paintDockFeedback(g);};addChild(dockFeedback_);

    for(int id=0;id<panels::columnCount;++id){auto surface=new FloatingColumnSurface;floatingSurfaces_[id]=surface;addChild(surface);surface->paint=[this,surface,id](ui::Graphics& child){const auto clip=child.getClipBounds().offset(surface->bounds().origin()-bounds().origin());ui::Graphics g(child.display(),base::AddRef(child.getInternalSurface()),bounds().x,bounds().y);g.saveClip();g.clipRect(clip);clipColumn(g,id,true);paintChrome(g,true);paintTimelineGrid(g);g.restoreClip();

      // Floating surfaces also clear the header. Restore only the exposed

      // portion of inactive labels; the frame remains above their lower edge.

      if(columnFloating(id)){const auto physicalClip=child.getClipBounds().offset(surface->bounds().origin());for(int tabId:docking_.groups[docking_.groupOf(id)].tabs){auto tab=dockingTabs_[tabId];if(!tab || !tab->isVisible() || tab->active)continue;auto visible=tab->bounds();visible.h=std::max(0,toDisplay(columnFrame(id)).y-visible.y);ui::Graphics label(child.display(),base::AddRef(child.getInternalSurface()),tab->bounds().x,tab->bounds().y);label.saveClip();label.clipRect((visible&physicalClip).offset(-tab->bounds().origin()));ui::PaintEvent ev(tab,&label);tab->onPaint(ev);label.restoreClip();}}

    };}

    const char* topIcons[]{"plus","folderOpen","save","workspace","image"};

    for(int i=0;i<5;++i){topActions_[i]=button(i==4?U"导出":U"",[this,i]{switch(i){case 0:ask(Pending::New);break;case 1:chooseProject();break;case 2:menuCommands_.invoke("save");break;case 3:showWorkspacePresetMenu();break;case 4:openDocumentExport();break;}});topActions_[i]->iconSkin=&toolIcons_;topActions_[i]->icon=topIcons[i];topActions_[i]->iconWithCaption=i==4;topActions_[i]->iconGroupCount=i<4?4:0;topActions_[i]->iconGroupIndex=i;}

    auto picker=new DialogBackground<NativeColorPicker>(font_,skin_,assets_/"color-picker");configureDialogBackground(picker);colorPicker_=picker;addChild(colorPicker_);colorPicker_->setVisible(false);

    if(!smoke_)try{colorPicker_->setScheme(loadColorPickerScheme(palettePreferencePath().parent_path()/"color-picker-scheme-v1.txt"));}catch(const std::exception& e){pickerSchemeReadable_=false;status_=U"调色盘方案读取失败："+unicodeText(e.what());}

    pickerRestore_=button(U"",[this]{restorePickerSquare();});pickerRestore_->iconSkin=&toolIcons_;pickerRestore_->icon="paletteCenter";

    if(!smoke_)try{colorPicker_->setMoonField(loadColorPickerMoonField(palettePreferencePath().parent_path()/"color-picker-moon-field-v1.txt"));}catch(const std::exception& e){pickerMoonFieldReadable_=false;status_=unicodeText(e.what());}

    if(!smoke_)try{colorPicker_->setQuantization(loadColorPickerQuantization(palettePreferencePath().parent_path()/"color-picker-quantization-v1.txt"));}catch(const std::exception& e){pickerQuantizationReadable_=false;status_=unicodeText(e.what());}

    pickerScheme_=button(U"",[this]{colorPicker_->finishInteraction();auto at=pickerScheme_->bounds();configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));showColorPickerSchemeMenu(*this,font_,skin_,toolIcons_,colorPicker_->scheme(),{at.x,at.y2()},display(),[this](ColorPickerScheme scheme){colorPicker_->setScheme(scheme);if(!smoke_&&pickerSchemeReadable_)try{saveColorPickerScheme(palettePreferencePath().parent_path()/"color-picker-scheme-v1.txt",scheme);}catch(const std::exception& e){status_=U"调色盘方案保存失败："+unicodeText(e.what());}refresh();},colorPicker_->moonField(),[this](PickerMoonField field){colorPicker_->setMoonField(field);if(!smoke_&&pickerMoonFieldReadable_)try{saveColorPickerMoonField(palettePreferencePath().parent_path()/"color-picker-moon-field-v1.txt",field);}catch(const std::exception& e){status_=unicodeText(e.what());}refresh();},colorPicker_->quantization(),[this](PickerQuantization config){colorPicker_->setQuantization(config);if(!smoke_&&pickerQuantizationReadable_)try{saveColorPickerQuantization(palettePreferencePath().parent_path()/"color-picker-quantization-v1.txt",config);}catch(const std::exception& e){status_=unicodeText(e.what());}refresh();},true);requestFocus();});pickerScheme_->iconSkin=&toolIcons_;pickerScheme_->icon="moreLines";

    colorPicker_->changed=[this](Pixel color,bool secondary){setSharedColor(color,secondary);syncPaletteButtons();pickerPrimary_->swatch=currentDocument().displayPalette().primary;pickerSecondary_->swatch=currentDocument().displayPalette().secondary;pickerPrimary_->invalidate();pickerSecondary_->invalidate();for(auto button:{eyedropperForegroundButton_,eyedropperBackgroundButton_})if(button){button->swatch=button==eyedropperForegroundButton_?currentDocument().displayPalette().primary:currentDocument().displayPalette().secondary;button->invalidate();}colorPicker_->syncColors(currentDocument().displayPalette().primary,currentDocument().displayPalette().secondary);for(auto& picker:pickerColumns_)if(picker.picker)picker.picker->syncColors(currentDocument().displayPalette().primary,currentDocument().displayPalette().secondary);if(gradientPending_){gradientRequest_=true;gradientTick();}updateNavigationCursor();const auto damage=brushPreviewDamage(paletteMousePosition_);if(!damage.isEmpty())invalidateRect(damage);};

    pickerPrimary_=button(U"",[this]{showRoleColorEditor(false,pickerPrimary_);});pickerPrimary_->colorRole=true;

    pickerSecondary_=button(U"",[this]{showRoleColorEditor(true,pickerSecondary_);});pickerSecondary_->colorRole=true;
    bindGlobalColorDrag(*pickerPrimary_,[this](Pixel c){setSharedColor(c,false);refresh();});
    bindGlobalColorDrag(*pickerSecondary_,[this](Pixel c){setSharedColor(c,true);refresh();});

    pickerAdd_=button(U"",[this]{try{currentDocument().addPaletteColor(currentDocument().palette().primary,paletteLocked_);}catch(const std::length_error&){status_=U"颜色编号超出当前支持范围";}refresh();});

    pickerAdd_->iconSkin=&toolIcons_;pickerAdd_->icon="plus";

    colorPicker_->pointerSamplingCompleted=[this](const ui::MouseMessage& mouse){completePanelColorSampling(mouse);};
    colorPicker_->interactionBegin=[this]{if(!gradientPending_)cancelStroke();paletteFocused_=false;};

    pickerColumns_[1]={colorPicker_,pickerRestore_,pickerScheme_,pickerPrimary_,pickerSecondary_,pickerAdd_,{}};
    colorPicker_->setScheme(ColorPickerScheme::SvSquare);createExtraPickerColumns();

    for(auto b:panelTabs_) b->tab=true;

    panelTabs_[0]->firstTab=true;

    dialogClose_=button(U"",[this]{closePaletteModal();});dialogClose_->iconSkin=&toolIcons_;dialogClose_->icon="close";

    discard_=button(U"丢弃",[this]{resolve(true);}); keep_=button(U"取消",[this]{closePaletteModal();});

    saveBeforeClose_=button(U"保存",[this]{
      const bool applicationClose=pending_==Pending::Close;const auto identity=currentDocument().identity();
      if(saveProject(false)){resolve(true);return;}
      // Legacy resolveDocumentClose treats a cancelled save as exit cancellation.
      // A dispatched/queued save owns its continuation and is not a cancellation.
      if(applicationClose&&pending_==Pending::Close&&currentDocument().identity()==identity&&!backgroundSaveBusy(identity)&&std::none_of(queuedSaves_.begin(),queuedSaves_.end(),[&](const auto& save){return save.identity==identity;}))resolve(false);
    });for(auto control:{discard_,keep_,saveBeforeClose_})ui_motion::markActionContent(*control);

    dialogClose_->setVisible(false);saveBeforeClose_->setVisible(false);

    discard_->setVisible(false); keep_->setVisible(false); refresh();

    layerTooltips_=new ui::TooltipManager;addChild(layerTooltips_);

    layerDescription_=new PixelTextArea(font_,skin_);addChild(layerDescription_);layerDescription_->setVisible(false);

    layerDisplayColor_=button(U"",[this]{if(pending_!=Pending::LayerOpacity)return;if(!colorEditorPopup_)colorEditorPopup_=std::make_unique<ColorEditorPopup>(font_,skin_,toolIcons_,smoke_?assets_.parent_path()/"color-editor-smoke-size.txt":palettePreferencePath().parent_path()/"color-editor-role-size.txt");std::vector<Pixel> colors;for(const auto& c:currentDocument().palette().entries)if(c.id)colors.push_back(c.color);colorEditorPopup_->setLayerDisplayPresets(runtimePreferences_.layerDisplayColors);colorEditorPopup_->open(layerDisplayColor_->bounds(),bounds(),layerDisplayColor_->swatch,preferenceMessage(*this,U"layers.colorControl"),colors,[this](Pixel color){if(pending_==Pending::LayerOpacity){if(color==0){layerNoColor_->Click();layerDisplayColor_->swatch=0;}else{previewLayerProperty(*this,LayerPropertyField::Color,[this,color]{currentDocument().previewLayerDisplayColor(color);});layerDisplayColor_->swatch=color;layerNoColor_->active=false;}invalidateRect(dialogDisplayBounds());}},{});});ColorEditorPopup::configureLayerDisplayTrigger(*layerDisplayColor_,toolIcons_);layerDisplayColor_->setVisible(false);
    bindGlobalColorDrag(*layerDisplayColor_,[this](Pixel c){if(pending_==Pending::LayerOpacity){previewLayerProperty(*this,LayerPropertyField::Color,[this,c]{currentDocument().previewLayerDisplayColor(c);});layerDisplayColor_->swatch=c;layerNoColor_->active=false;invalidateRect(dialogDisplayBounds());}});

    layerNoColor_=button(U"无色",[this]{previewLayerProperty(*this,LayerPropertyField::Color,[this]{currentDocument().previewLayerDisplayColor({});});layerDisplayColor_->swatch=0xffff7929u;layerNoColor_->active=true;invalidateRect(dialogDisplayBounds());});layerNoColor_->setVisible(false);

    layerBlendMode_=new PixelDropdown(font_,skin_);addChild(layerBlendMode_);layerBlendMode_->setOptions({U"正常",U"变暗",U"正片叠底",U"颜色加深",U"线性加深",U"变亮",U"滤色",U"颜色减淡",U"线性减淡（添加）",U"叠加",U"柔光",U"强光",U"亮光",U"线性光",U"点光",U"实色混合",U"差值",U"排除",U"减去",U"划分",U"色相",U"饱和度",U"颜色",U"明度"});layerBlendMode_->setVisible(false);layerBlendMode_->changed=[this](int index){previewLayerProperty(*this,LayerPropertyField::Blend,[this,index]{currentDocument().previewLayerBlendMode(std::string(layerBlendModeName(LayerBlendMode(index))));});invalidateRect(dialogDisplayBounds());};

    layerOpacityRange_=new PixelSlider(font_,skin_);addChild(layerOpacityRange_);layerOpacityRange_->setVisible(false);

    layerOpacityRange_->changed=[this](int value){previewLayerProperty(*this,LayerPropertyField::Opacity,[this,value]{currentDocument().previewLayerOpacity(value/100.0);});};
    layerOpacityRange_->interactionBegin=[this]{if(auto state=layerPropertyPreview(*this))state->dragging=true;};
    layerOpacityRange_->interactionCommit=[this]{if(auto state=layerPropertyPreview(*this))state->finish();};
    layerOpacityRange_->interactionCancel=layerOpacityRange_->interactionCommit;

    brushRange_=new PixelSlider(font_,skin_);addChild(brushRange_);brushRange_->setVisible(false);

    brushRange_->changed=[this](int value){

      if(!brushRangeOpacity_){
        setModifierBrushSize(value);
        if(brushSizeInput_->hasFocus())brushSizeInput_->restoreNumericDraft();
        return;
      }
      auto& parameter=currentTools().brushProfiles[currentTools().eraser?1:0].opacity;
      if(parameter==value)return;
      const auto previousPreview=brushPreviewDamage(paletteMousePosition_);
      parameter=value;

      updatingBrushFields_=true;brushOpacityInput_->setText(std::to_string(value));updatingBrushFields_=false;

      saveBrushPreferences();
      const auto preview=previousPreview|brushPreviewDamage(paletteMousePosition_);
      if(!preview.isEmpty())invalidateRect(preview);

    };

    menuBar_=new ui::MenuBar(ui::MenuBar::ProcessTopLevelShortcuts::kNo);

    auto root=new PixelMenu(skin_);root->setBorder(gfx::Border(0));root->setChildSpacing(uiGap*uiScale);

    menuBar_->setMenu(root);addChild(menuBar_);

    homeButton_=new PixelMenuItem(font_,skin_,U"首页");
    registerMenuLanguage(*this,*homeButton_,"home",U"首页");

    homeButton_->available=[this]{return pending_==Pending::None && !currentDocument().active();};

    homeButton_->Click.connect([this]{showHome(true);});root->addChild(homeButton_);

    auto group=[&](std::u32string title,bool enabled=true) {

      auto item=new PixelMenuItem(font_,skin_,std::move(title));auto menu=new PixelMenu(skin_);

      item->setSubmenu(menu);item->setEnabled(enabled);root->addChild(item);return menu;

    };

    auto item=[&](PixelMenu* menu,const std::string& id,std::u32string title,std::u32string shortcut,

                  std::function<void()> action,std::function<bool()> enabled={},std::function<bool()> checked={}) {

      auto entry=new PixelMenuItem(font_,skin_,title,std::move(shortcut));
      registerMenuLanguage(*this,*entry,id,title);

      entry->menuMarks=&toolIcons_;

      entry->available=[this,enabled,id]{return pending_==Pending::None && (documentOpen_ && !homeOpen_ || id=="openScriptFolder" || id=="diagnostics" || id=="tips" || id=="openComponentLibrary" || id=="usageStatistics" || id=="openShortcutSettings" || id=="openPreferences" || id=="newDocument" || id=="openDocument" || id=="importSpriteSheet" || id=="pasteAsNewDocument" || id=="openAbout" || id=="openLatestRelease" || id=="closeWindow" || id.find("toggle")==0) && (!enabled || enabled());};

      entry->checked=std::move(checked);

      entry->Click.connect([this,entry,action,id]{if(entry->available()) {if(id!="undo"&&id!="redo"&&id!="pasteAsNewDocument"&&id!="openAbout"&&id!="openLatestRelease"&&id!="tips"&&id!="openComponentLibrary"&&!gradientIoCommand(id))cancelStroke();const auto started=std::chrono::steady_clock::now();diagnostics::recordGlobal("operation-start","menu."+id);try{action();}catch(const std::exception& e){diagnostics::recordGlobal("error","menu."+id,{{"message",std::string(e.what())}});throw;}catch(...){diagnostics::recordGlobal("error","menu."+id,{{"message",std::string("non-standard exception")}});throw;}const double duration=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count();diagnostics::recordGlobal("operation-end","menu."+id,{{"outcome",std::string("ok")},{"durationMs",duration}});if(duration>=5000)diagnostics::recordGlobal("operation-slow","menu."+id,{{"durationMs",duration}});refresh();}});

      menu->addChild(entry);menuItems_[id]=entry;

    };

menuCommands_.bind("toggleFullscreen",{[this]{toggleFullscreen();},[this]{return display() && display()->nativeWindow();},[this]{return fullscreen();}});

menuCommands_.bind("openProjectFolder",{[this]{openProjectFolder();},[this]{return documentOpen_ && !homeOpen_ && !projectFolderSource().empty();},{}});

menuCommands_.bind("replaceColor",{[this]{openReplaceColor();},{},{}});

menuCommands_.bind("importSpriteSheet",{[this]{chooseSheetSource();},{},{}});

menuCommands_.bind("importSpriteSheetDocument",{[this]{openSheetImport(false);},{},{}});

menuCommands_.bind("importSpriteSheetSelection",{[this]{openSheetImport(true);},[this]{return currentDocument().selection().has_value();},{}});

menuCommands_.bind("exportSpriteSheet",{[this]{openSpriteSheet();},{},{}});

menuCommands_.bind("exportAllFrames",{[this]{openFramePngExport();},[this]{return currentDocument().timeline().state().frames.size()>1;},{}});

menuCommands_.bind("exportDocument",{[this]{openDocumentExport();},{},{}});

for(const auto& choice:std::vector<std::pair<std::string,color_mode::Mode>>{{"convertColorModeRgba",color_mode::Mode::Rgba},{"convertColorModeIndexed",color_mode::Mode::Indexed},{"convertColorModeGrayscale",color_mode::Mode::Grayscale}}){const auto mode=choice.second;menuCommands_.bind(choice.first,{[this,mode]{try{if(currentDocument().convertColorMode(mode))refresh();}catch(const std::exception& e){status_=U"颜色模式转换失败："+unicodeText(e.what());refresh();}},[this]{return documentOpen_&&!homeOpen_&&pending_==Pending::None&&!historyGestureBusy()&&!currentDocument().active();},[this,mode]{return currentDocument().colorMode()==mode;}});}
menuCommands_.bind("canvasResize",{[this]{openCanvasResize();},[this]{return documentOpen_&&!homeOpen_&&pending_==Pending::None&&(!currentDocument().active()||currentDocument().floating());},{}});
for(const auto& definition:filterPresetDefinitions()){const auto preset=definition.preset;menuCommands_.bind("filter:"+std::string(definition.id),{[this,preset]{openFilterPreset(preset);},[this]{return documentOpen_&&!homeOpen_&&pending_==Pending::None&&(!currentDocument().active()||currentDocument().floating());},{}});}
menuCommands_.bind("lcdScreen",{[this]{openFilterPreset(FilterPreset::CrtSubtle,0,true);},[this]{return documentOpen_&&!homeOpen_&&pending_==Pending::None&&(!currentDocument().active()||currentDocument().floating())&&currentDocument().timelineSelection().layers.size()==1;},{}});
menuCommands_.bind("imageResize",{[this]{openImageResize();},{},{}});

menuCommands_.bind("invertColors",{[this]{try{if(currentDocument().beginColorAdjustment()){ColorAdjustment a;a.kind=ColorAdjustmentKind::Invert;currentDocument().updateColorAdjustment(a);{Document::HistoryLabelScope historyLabel(currentDocument(),U"反相");currentDocument().commitColorAdjustment();}refresh();}}catch(const std::exception& e){currentDocument().cancelColorAdjustment();status_=U"颜色调整失败："+unicodeText(e.what());refresh();}},{},{}});

menuCommands_.bind("gradientMap",{[this]{openGradientMap();},{},{}});

menuCommands_.bind("outline",{[this]{openOutline();},{},{}});
menuCommands_.bind("quickOutline",{[this]{quickOutline();},{},{}});
menuCommands_.bind("outlineSelectionInside",{[this]{quickOutline(true);},[this]{return bool(currentDocument().selection());},{}});
menuCommands_.bind("quickAntiAlias",{[this]{openAntiAlias();},{},{}});

menuCommands_.bind("cropCanvas",{[this]{cropCanvas();},[this]{return currentDocument().selection().has_value();},{}});

menuCommands_.bind("trimCurrentFrame",{[this]{trimCanvas(false);},{},{}});

menuCommands_.bind("trimCanvas",{[this]{trimCanvas(true);},{},{}});

menuCommands_.bind("convolution",{[this]{openConvolution();},{},{}});

menuCommands_.bind("adjustmentCurves",{[this]{openColorAdjustment(ColorAdjustmentKind::Curves);},{},{}});

menuCommands_.bind("adjustmentColorBalance",{[this]{openColorAdjustment(ColorAdjustmentKind::ColorBalance);},{},{}});

menuCommands_.bind("adjustmentBrightnessContrast",{[this]{openColorAdjustment(ColorAdjustmentKind::BrightnessContrast);},{},{}});

menuCommands_.bind("adjustmentHueSaturation",{[this]{openColorAdjustment(ColorAdjustmentKind::HueSaturation);},{},{}});

menuCommands_.bind("transform",{[this]{beginLayerTransform();},{},{}});

menuCommands_.bind("newBackgroundLayer",{[this]{showBackgroundLayer();},[this]{return documentOpen_&&!homeOpen_&&pending_==Pending::None&&!historyGestureBusy();},{}});
auto backgroundTarget=[this]{return documentOpen_&&!homeOpen_&&pending_==Pending::None&&!historyGestureBusy()&&!currentDocument().hasSelectedGroups()&&currentDocument().timelineSelection().layers.size()<=1;};
menuCommands_.bind("createLinkedLayer",{[this]{currentDocument().createLinkedLayer(currentDocument().layer().id);refresh();},[this,backgroundTarget]{return backgroundTarget()&&currentDocument().canCreateLinkedLayer(currentDocument().layer().id);},{}});
menuCommands_.bind("convertLayerToBackground",{[this]{currentDocument().setLayerBackground(currentDocument().layer().id,true);refresh();},[this,backgroundTarget]{return backgroundTarget()&&currentDocument().layer().kind.empty()&&!currentDocument().layer().background;},{}});
menuCommands_.bind("convertLayerToRaster",{[this]{currentDocument().rasterizeLayer(currentDocument().layer().id);refresh();},[this,backgroundTarget]{return backgroundTarget()&&currentDocument().canRasterizeLayer(currentDocument().layer().id);},{}});
menuCommands_.bind("newLayer",{[this]{createLayer();},{},{}});

menuCommands_.bind("mergeVisibleLayers",{[this]{try{currentDocument().mergeVisibleLayers();refresh();}catch(const std::exception& e){status_=unicodeText(e.what());}},[this]{int count=0;for(const auto& l:currentDocument().timeline().state().layers)if(currentDocument().layerEffectivelyVisible(l)){if(currentDocument().layerEffectivelyLocked(l))return false;++count;}return count>=2;},{}});

menuCommands_.bind("duplicateLayer",{[this]{currentDocument().duplicateSelectedLayers();refresh();},[this]{return currentDocument().canDuplicateSelectedLayers();},{}});

menuCommands_.bind("mergeLayerDown",{[this]{try{currentDocument().mergeLayerDown();refresh();}catch(const std::exception& e){status_=unicodeText(e.what());}},{[this]{return currentDocument().canMergeLayerDown();}},{}});

menuCommands_.bind("mergeSelectedLayers",{[this]{try{currentDocument().mergeSelectedLayers();refresh();}catch(const std::exception& e){status_=unicodeText(e.what());}},[this]{return currentDocument().canMergeSelectedLayers();},{}});

menuCommands_.bind("deleteLayer",{[this]{currentDocument().deleteSelectedLayers();},[this]{return currentDocument().canDeleteSelectedLayers();},{}});

menuCommands_.bind("editDelete",{[this]{deleteWorkspaceContent(false);},[this]{return canDeleteWorkspaceContent();},{}});

menuCommands_.bind("newDocument",{[this]{ask(Pending::New);},{},{}});

menuCommands_.bind("openDocument",{[this]{chooseProject();},{},{}});

menuCommands_.bind("openTimelapse",{[this]{showTimelapse();},[this]{return documentOpen_&&!homeOpen_&&pending_==Pending::None;},{}});
menuCommands_.bind("closeDocument",{[this]{ask(Pending::CloseDocument);},[this]{return documentOpen_&&!homeOpen_&&pending_==Pending::None;},{}});
menuCommands_.bind("save",{[this]{saveProject(false);},{},{}});

menuCommands_.bind("saveAs",{[this]{showSaveAs();},{},{}});

menuCommands_.bind("undo",{[this]{requestHistoryAction(workspace::HistoryAction::Undo);},[this]{return historyActionAvailable(workspace::HistoryAction::Undo);},{}});

menuCommands_.bind("redo",{[this]{requestHistoryAction(workspace::HistoryAction::Redo);},[this]{return historyActionAvailable(workspace::HistoryAction::Redo);},{}});

// Preferences and layer properties are partial migrations: title/description in

// the destination dialog must state recovery-only and opacity-only coverage.

menuCommands_.bind("openPreferences",{[this]{showPreferences();},{},{}});

menuCommands_.bind("createLayerGroup",{[this]{currentDocument().createLayerGroup();refresh();},[this]{return pending_==Pending::None;},{}});
menuCommands_.bind("ungroupLayers",{[this]{currentDocument().ungroupSelected();refresh();},[this]{return currentDocument().hasSelectedGroups();},{}});
menuCommands_.bind("mergeLayerGroup",{[this]{currentDocument().mergeSelectedGroup();refresh();},[this]{return documentOpen_&&!homeOpen_&&pending_==Pending::None&&!historyGestureBusy()&&currentDocument().canMergeSelectedGroup();},{}});
menuCommands_.bind("toggleSelectedGroupCollapsed",{[this]{auto groups=currentDocument().selectedGroupIds();for(const auto& id:groups)currentDocument().toggleGroupCollapsed(id);refresh();},[this]{return documentOpen_&&!homeOpen_&&pending_==Pending::None&&!currentDocument().selectedGroupIds().empty();},{}});
menuCommands_.bind("toggleClippingMask",{[this]{currentDocument().toggleClippingMask();refresh();},[this]{return currentDocument().canToggleClippingMask();},[this]{return currentDocument().activeClippingMask();}});
menuCommands_.bind("toggleLayerMask",{[this]{const auto owner=selectedMaskPropertyOwner();if(owner.empty())return;if(currentDocument().layerEffectivelyLocked(currentDocument().timeline().state().layers[currentDocument().timeline().layerIndex(owner)])){status_=U"图层已锁定，无法创建蒙版";return;}if(currentDocument().createLayerMasksForLayer(owner)){currentView().maskSlots.clear();if(!currentDocument().activeMaskId().empty())currentView().maskSlots.push_back({owner,currentDocument().frame().id});currentView().virtualSlots.clear();currentView().virtualAnchor.reset();currentView().frameSelection=false;}refresh();},[this]{const auto owner=selectedMaskPropertyOwner();return documentOpen_&&!homeOpen_&&pending_==Pending::None&&!owner.empty()&&!currentDocument().findGroup(owner)&&currentDocument().canCreateLayerMasksForLayer(owner);},{}});
menuCommands_.bind("toggleGroupMask",{[this]{const auto owner=selectedMaskPropertyOwner();const auto* group=currentDocument().findGroup(owner);if(!group)return;if(timeline::isGroupEffectivelyLocked(currentDocument().timeline().state(),*group)){status_=U"图层组已锁定，无法修改蒙版";return;}const auto frame=currentDocument().frame().id;if(timeline::directMask(currentDocument().timeline().state(),owner,frame))currentDocument().deleteAttachedMask(owner,frame);else currentDocument().createAttachedMask(owner,frame,true);currentView().maskSlots.clear();if(!currentDocument().activeMaskId().empty())currentView().maskSlots.push_back({owner,frame});currentView().virtualSlots.clear();currentView().virtualAnchor.reset();currentView().frameSelection=false;refresh();},[this]{const auto owner=selectedMaskPropertyOwner();return documentOpen_&&!homeOpen_&&pending_==Pending::None&&!owner.empty()&&currentDocument().findGroup(owner);},{}});
menuCommands_.bind("maskMoveBinding",{[this]{if(const auto* slot=selectedOwnerMask()){const auto* mask=timeline::resolvedMask(currentDocument().timeline().state(),slot->ownerId,slot->frameId);if(mask)currentDocument().setMaskMoveWithOwner(slot->ownerId,slot->frameId,!mask->moveWithOwner);}refresh();},[this]{return documentOpen_&&!homeOpen_&&pending_==Pending::None&&selectedOwnerMask();},{}});
menuCommands_.bind("openLayerStyles",{[this]{showColorOverlay();},[this]{return documentOpen_&&!homeOpen_&&pending_==Pending::None&&!currentDocument().active()&&!currentDocument().layerStyleTargets().empty();},{}});
menuCommands_.bind("toggleLayerStyles",{[this]{auto ids=currentDocument().layerStyleTargets();if(ids.empty())return;currentDocument().setLayerStylesEnabled(ids,!timeline::styleVisible(currentDocument().layerStyle(ids.front())));refresh();},[this]{auto ids=currentDocument().layerStyleTargets();return documentOpen_&&!homeOpen_&&pending_==Pending::None&&!currentDocument().active()&&!ids.empty()&&timeline::styleConfigured(currentDocument().layerStyle(ids.front()));},[this]{auto ids=currentDocument().layerStyleTargets();return !ids.empty()&&timeline::styleVisible(currentDocument().layerStyle(ids.front()));}});
menuCommands_.bind("copyLayerStyles",{[this]{auto ids=currentDocument().layerStyleTargets();if(!ids.empty()){copiedLayerStyle_=currentDocument().layerStyle(ids.front());layerStyleClipboard_=copiedLayerStyle_.has_value();}},[this]{auto ids=currentDocument().layerStyleTargets();return !currentDocument().active()&&!ids.empty()&&currentDocument().layerStyle(ids.front()).has_value();},{}});
menuCommands_.bind("pasteLayerStyles",{[this]{if(layerStyleClipboard_&&currentDocument().beginLayerStyle())currentDocument().commitLayerStyle(copiedLayerStyle_);refresh();},[this]{return layerStyleClipboard_&&!currentDocument().active()&&!currentDocument().layerStyleTargets().empty();},{}});
menuCommands_.bind("splitLayerStyles",{[this]{try{currentDocument().splitLayerStyles();refresh();}catch(const std::exception& e){showSaveError(e);}},[this]{return pending_==Pending::None&&currentDocument().canSplitLayerStyles();},{}});
menuCommands_.bind("clearLayerStyles",{[this]{if(currentDocument().beginLayerStyle())currentDocument().commitLayerStyle({});refresh();},[this]{auto ids=currentDocument().layerStyleTargets();return !currentDocument().active()&&!ids.empty()&&currentDocument().layerStyle(ids.front()).has_value();},{}});
menuCommands_.bind("newGradientMapLayer",{[this]{openGradientMapLayer(true);},[this]{return documentOpen_&&!homeOpen_&&pending_==Pending::None&&!currentDocument().active();},{}});
menuCommands_.bind("openLayerProperties",{[this]{openSelectedLayerProperties();},[this]{return !currentDocument().timelineSelection().layers.empty()||currentDocument().hasSelectedGroups();},{}});

menuCommands_.bind("advancedMode",{[this]{cycleAdvancedMode();},[this]{return documentOpen_&&!homeOpen_&&pending_==Pending::None;},[this]{return advancedActive();}});
menuCommands_.bind("resetView",{[this]{

 currentView().zoom=16; const auto viewport=canvasViewport();

 const double width=std::round(currentDocument().width()*canvasScale());

 const double height=std::round(currentDocument().height()*canvasScale());

 currentView().canvas=gfx::RectT<double>(viewport.x+std::trunc((viewport.w-width)/2),viewport.y+std::trunc((viewport.h-height)/2),width,height);

 invalidate();

},{},{}});

menuCommands_.bind("gridAlignment",{[this]{try{auto next=runtimePreferences_;next.set("tools.gridAlignmentEnabled",next.flag("tools.gridAlignmentEnabled")?"false":"true");if(!smoke_){if(!runtimePreferencesReadable_)throw std::runtime_error("editor-preferences.txt unreadable");const auto text=next.encode();writeExportBytesAtomic(palettePreferencePath().parent_path()/"editor-preferences.txt",std::vector<std::uint8_t>(text.begin(),text.end()));}runtimePreferences_=std::move(next);refresh();}catch(const std::exception& e){status_=U"网格对齐保存失败："+unicodeText(e.what());refresh();}},[this]{return documentOpen_&&pending_==Pending::None;},[this]{return runtimePreferences_.flag("tools.gridAlignmentEnabled");}});
menuCommands_.bind("smartAlignment",{[this]{try{auto next=runtimePreferences_;next.set("tools.smartAlignmentEnabled",next.flag("tools.smartAlignmentEnabled")?"false":"true");if(!smoke_){if(!runtimePreferencesReadable_)throw std::runtime_error("editor-preferences.txt unreadable");const auto text=next.encode();writeExportBytesAtomic(palettePreferencePath().parent_path()/"editor-preferences.txt",std::vector<std::uint8_t>(text.begin(),text.end()));}runtimePreferences_=std::move(next);refresh();}catch(const std::exception& e){status_=U"智能对齐保存失败："+unicodeText(e.what());refresh();}},[this]{return documentOpen_&&pending_==Pending::None;},[this]{return runtimePreferences_.flag("tools.smartAlignmentEnabled");}});
menuCommands_.bind("alignmentGuides",{[this]{try{auto next=runtimePreferences_;next.set("tools.alignmentGuidesVisible",next.flag("tools.alignmentGuidesVisible")?"false":"true");if(!smoke_){if(!runtimePreferencesReadable_)throw std::runtime_error("editor-preferences.txt unreadable");const auto text=next.encode();writeExportBytesAtomic(palettePreferencePath().parent_path()/"editor-preferences.txt",std::vector<std::uint8_t>(text.begin(),text.end()));}runtimePreferences_=std::move(next);refresh();}catch(const std::exception& e){status_=U"对齐辅助线保存失败："+unicodeText(e.what());refresh();}},[this]{return documentOpen_&&pending_==Pending::None;},[this]{return runtimePreferences_.flag("tools.alignmentGuidesVisible");}});

menuCommands_.bind("toggleCustomGrid",{[this]{currentDocument().setCustomGrid(!currentDocument().showCustomGrid(),currentDocument().customGrid());refresh();},[this]{return documentOpen_&&pending_==Pending::None;},[this]{return currentDocument().showCustomGrid();}});

menuCommands_.bind("openGridSettings",{[this]{showCustomGridSettings();},[this]{return documentOpen_&&pending_==Pending::None;}});

menuCommands_.bind("toggleGrid",{[this]{currentDocument().setPixelGrid(!currentDocument().showPixelGrid());refresh();},[this]{return documentOpen_&&pending_==Pending::None;},[this]{return currentDocument().showPixelGrid();}});

    menuCommands_.bind("toggleColorPanel",{[this]{togglePickerColumn(1);},{},[this]{return colorPickerOpen_;}});
    const char* pickerCommands[]{"toggleMoonRingPanel","toggleHsPanel","toggleWheelPanel","toggleNormalMapPanel"};
    for(int id=4;id<8;++id)menuCommands_.bind(pickerCommands[id-4],{[this,id]{togglePickerColumn(id);},{},[this,id]{return pickerOpen_[id];}});

menuCommands_.bind("toggleLayersPanel",{[this]{layersPanelOpen_=!layersPanelOpen_;refresh();},{},[this]{return columnShown(2);}});

menuCommands_.bind("togglePalettePanel",{[this]{palettePanelOpen_=!palettePanelOpen_;if(palettePanelOpen_)docking_.select(0);refresh();saveWorkspaceSizes();},{},[this]{return palettePanelOpen_;}});

menuCommands_.bind("togglePreviewPanel",{[this]{previewPanelOpen_=!previewPanelOpen_;if(previewPanelOpen_)docking_.select(3);refresh();saveWorkspaceSizes();},{},[this]{return previewPanelOpen_;}});

menuCommands_.bind("relativeLuminance",{[this]{setRelativeLuminance(!currentView().relativeLuminance);invalidateRect(canvasViewport());},{},[this]{return currentView().relativeLuminance;}});

menuCommands_.bind("toggleSelectionOutline",{[this]{toggleSelectionOutline();refresh();},[this]{return bool(currentDocument().selection());},[this]{return !currentView().showSelectionOutline;}});

menuCommands_.bind("flipHorizontal",{[this]{currentDocument().flipContent(true);refresh();},{},{}});

menuCommands_.bind("flipVertical",{[this]{currentDocument().flipContent(false);refresh();},{},{}});

menuCommands_.bind("rotateContentClockwise",{[this]{if(currentDocument().rotateContent(90)){currentView().pivot.reset();currentPlayback().playing=false;}refresh();},{},{}});

menuCommands_.bind("rotateContentCounterClockwise",{[this]{if(currentDocument().rotateContent(-90)){currentView().pivot.reset();currentPlayback().playing=false;}refresh();},{},{}});

menuCommands_.bind("rotateContent180",{[this]{if(currentDocument().rotateContent180()){currentView().pivot.reset();currentPlayback().playing=false;}refresh();},{},{}});

menuCommands_.bind("centerContentBoth",{[this]{centerContent(true,true);},{},{}});

menuCommands_.bind("centerContentHorizontal",{[this]{centerContent(true,false);},{},{}});

menuCommands_.bind("centerContentVertical",{[this]{centerContent(false,true);},{},{}});

menuCommands_.bind("copyMerged",{[this]{copyMergedPixels();},[this]{return !currentDocument().active() || currentDocument().floating();},{}});

menuCommands_.bind("fillForeground",{[this]{currentPlayback().playing=false;if(currentDocument().fillSelectionOrCanvas(currentDocument().palette().primary))publishNativeOperation(*this,"fill.completed",currentDocument().identity());refresh();},[this]{return !currentDocument().active() || currentDocument().floating();},{}});

menuCommands_.bind("freeTransform",{[this]{startFreeSelectionTransform();},[this]{return bool(currentDocument().selection());},{}});

menuCommands_.bind("createBackgroundPresetFromSelection",{[this]{createSelectionBackgroundPreset();},[this]{return bool(currentDocument().selection());},{}});

menuCommands_.bind("createBrushFromSelection",{[this]{createBrushFromSelection();},[this]{return bool(currentDocument().selection()) && !currentDocument().active();},{}});

menuCommands_.bind("selectAll",{[this]{selectAllPixels();},{}, {}});

menuCommands_.bind("deselect",{[this]{currentDocument().deselectPixels();selectionPropertiesActive_=false;currentView().freeTransform=false;currentView().pivot.reset();currentView().pivotMask.reset();refresh();},[this]{return bool(currentDocument().selection());},{}});

menuCommands_.bind("invertSelection",{[this]{currentDocument().invertPixels();refresh();},[this]{return bool(currentDocument().selection());},{}});

menuCommands_.bind("copy",{[this]{copyEditorClipboard();},[this]{if(celClipboardContext()&&!currentDocument().active()&&!currentDocument().activeMaskId().empty())return true;if(!paletteFocused_&&currentView().frameSelection&&currentView().maskSlots.empty()&&!celClipboardContext())return !currentDocument().active();if(!paletteFocused_&&currentDocument().selection()&&currentDocument().layer().kind=="free-tile"&&currentDocument().activeMaskId().empty())return pixelClipboardContext();if(!paletteFocused_&&!currentDocument().selection()&&!currentView().maskSlots.empty())return true;if(!paletteFocused_&&currentDocument().freeTileInstanceView()&&!currentDocument().selectedFreeTileInstances().empty())return true;return paletteFocused_?!currentDocument().palette().selected.empty():mixedPixelCopyContext()||!currentDocument().hasTilemapContent()||(!currentDocument().active()&&!currentDocument().selection()&&currentDocument().activeMaskId().empty());},{}});

menuCommands_.bind("cut",{[this]{copyEditorClipboard(true);},[this]{if(celClipboardContext()&&!currentDocument().active()&&!currentDocument().activeMaskId().empty()&&!currentDocument().selection())return !currentDocument().layerEffectivelyLocked(currentDocument().layer());if(!paletteFocused_&&currentView().frameSelection&&currentView().maskSlots.empty()&&!celClipboardContext())return !currentDocument().active();if(!paletteFocused_&&currentDocument().selection()&&currentDocument().layer().kind=="free-tile"&&currentDocument().activeMaskId().empty())return pixelClipboardContext();if(!paletteFocused_&&!currentDocument().selection()&&!currentView().maskSlots.empty())return true;if(!paletteFocused_&&currentDocument().freeTileInstanceView()&&!currentDocument().selectedFreeTileInstances().empty())return true;if(mixedPixelCopyContext(true))return true;if(currentDocument().hasTilemapContent())return !paletteFocused_&&!currentDocument().selection()&&currentDocument().activeMaskId().empty()&&(!celClipboardContext()||!currentDocument().active())&&(celClipboardContext()||currentView().frameSelection||currentDocument().canDeleteSelectedLayers());return !paletteFocused_&&(currentDocument().selection()||celClipboardContext()||currentView().frameSelection||currentDocument().canDeleteSelectedLayers());},{}});

openScriptFolder_=[] {script::Service().openFolder();};
menuCommands_.bind("openScriptFolder",{[this]{try{openScriptFolder_();}catch(const std::exception& e){status_=U"打开脚本文件夹失败："+unicodeText(e.what());invalidate();}},{},{}});
menuCommands_.bind("tips",{[this]{showUsageTips();},[this]{return pending_==Pending::None;},{}});
menuCommands_.bind("openProjectInfo",{[this]{showProjectInformation(projectInformationVerify_);},[this]{return pending_==Pending::None&&documentOpen_&&!homeOpen_;},{}});
menuCommands_.bind("openLatestRelease",{[this]{showLatestRelease(0,releaseNotesVerify_);},[this]{return pending_==Pending::None;},{}});
menuCommands_.bind("openAbout",{[this]{showAbout();},[this]{return pending_==Pending::None;},{}});
menuCommands_.bind("pasteAsNewDocument",{[this]{pasteAsNewDocument();},[this]{return pending_==Pending::None;},{}});
// Explicit paste targets bypass palette/frame routing while preserving the
// clipboard service's external-image versus structured-layer precedence.
menuCommands_.bind("pasteToCurrentCell",{[this]{
 const bool palette=paletteFocused_,frames=currentView().frameSelection;paletteFocused_=false;currentView().frameSelection=false;
 try{const auto payload=pixelClipboard_.read();if(!payload&&layerClipboardSnapshot_)currentDocument().pasteLayerClipboard(*layerClipboardSnapshot_);else pasteSelectionPixels();}catch(...){paletteFocused_=palette;currentView().frameSelection=frames;throw;}
 paletteFocused_=palette;currentView().frameSelection=frames;refresh();
},[this]{return !historyGestureBusy()&&(currentDocument().layer().kind.empty()||currentDocument().layer().kind=="free-tile"||!currentDocument().activeMaskId().empty());},{}});
menuCommands_.bind("pasteAsNewLayer",{[this]{
 const auto system=pixelClipboard_.readSystemSelection();
 if(layerClipboardSnapshot_&&pixelClipboard_.preferStructuredCopy(system)){currentDocument().pasteLayerClipboard(*layerClipboardSnapshot_);currentView().virtualSlots.clear();currentView().virtualAnchor.reset();refresh();return;}
 const auto payload=pixelClipboard_.read();if(!payload){if(layerClipboardSnapshot_)currentDocument().pasteLayerClipboard(*layerClipboardSnapshot_);else status_=U"剪贴板没有可粘贴内容";refresh();return;}
 const auto viewport=canvasViewport();const double scale=canvasScale();
 const auto placement=PixelClipboard::resolvePlacement(*payload,currentDocument().width(),currentDocument().height(),int(std::floor((viewport.x-currentView().canvas.x)/scale)),int(std::floor((viewport.y-currentView().canvas.y)/scale)),int(std::ceil((viewport.x2()-currentView().canvas.x)/scale)),int(std::ceil((viewport.y2()-currentView().canvas.y)/scale)));
 if(currentDocument().pastePixelsAsNewLayer(*payload,placement,currentView().pivot)){currentPlayback().playing=false;currentTools().liquifyTool=currentTools().smoothTool=currentTools().airbrushTool=currentTools().textTool=currentTools().moveTool=currentTools().shapeTool=currentTools().gradientTool=currentTools().fillTool=currentTools().eraser=currentTools().eyedropperTool=currentTools().handTool=false;currentTools().zoomTool=false;currentTools().selectionTool=true;currentTools().selectionKind=currentTools().selectionMode=0;selectionPropertiesActive_=currentView().freeTransform=false;currentView().pivot.reset();currentView().pivotMask.reset();currentView().maskSlots.clear();currentView().virtualSlots.clear();currentView().virtualAnchor.reset();currentView().frameSelection=false;paletteFocused_=false;status_=U"已粘贴为新图层。";}refresh();
},[this]{return !historyGestureBusy();},{}});
menuCommands_.bind("paste",{[this]{pasteEditorClipboard();},[this]{if(celClipboardContext()&&hasApplicationCelClipboard()&&(!applicationCelSelectionOnly()||currentDocument().layer().kind.empty()))return !currentDocument().active()&&!currentDocument().layerEffectivelyLocked(currentDocument().layer());if(!paletteFocused_&&currentView().frameSelection&&hasApplicationFrameClipboard()&&currentView().maskSlots.empty()&&!celClipboardContext())return !currentDocument().active();if(!paletteFocused_&&!currentDocument().selection()&&currentDocument().hasMaskClipboard()&&(!currentView().maskSlots.empty()||celClipboardContext()))return true;if(mixedPixelPasteContext())return true;if(!paletteFocused_&&currentDocument().layer().kind=="free-tile"&&currentDocument().layer().freeTiles&&currentDocument().freeTileCel().freeTiles&&currentDocument().activeMaskId().empty()&&!currentDocument().layerEffectivelyLocked(currentDocument().layer())&&!currentDocument().active()&&!currentView().frameSelection)return true;if(currentDocument().hasTilemapContent()&&!paletteFocused_)return currentDocument().activeMaskId().empty()&&(layerClipboardSnapshot_||(celClipboardContext()?!currentDocument().active()&&!currentDocument().selection()&&hasApplicationCelClipboard()&&!applicationCelSelectionOnly():currentView().frameSelection&&hasApplicationFrameClipboard()));return bool(layerClipboardSnapshot_)||paletteFocused_||(celClipboardContext()?hasApplicationCelClipboard()&&(applicationCelSelectionOnly()||!currentDocument().selection()):currentView().frameSelection?hasApplicationFrameClipboard():pixelClipboardContext());},{}});

// Existing item(...) helper owns pending/dialog checks and cancelStroke.

// Do NOT recreate skin/editor entries. Keep external theme runtime loading.

std::function<void(PixelMenu*,const std::string&)> appendChildren=[&](PixelMenu* parent,const std::string& id){

 if(id=="recent"){recentMenu_=parent;updateRecentMenu();}else if(id=="scripts"){scriptsMenu_=parent;parent->OpenPopup.connect([this]{auto refresh=new ui::CallbackMessage([this]{if(scripts_)updateScriptsMenu();});refresh->setRecipient(manager());manager()->enqueueMessage(refresh);});auto empty=new PixelMenuItem(font_,skin_,U"没有可用脚本");empty->setEnabled(false);parent->addChild(empty);}

 for(const auto& e:menus::catalog())if(id==e.parent){

  if(e.separatorBefore && !parent->children().empty())parent->addChild(new PixelMenuSeparator(skin_));

  if(e.group){PixelMenu* branch=std::string(e.id)=="scripts"?new ScriptDiscoveryMenu(skin_):new PixelMenu(skin_);

   auto trigger=new PixelMenuItem(font_,skin_,e.title);registerMenuLanguage(*this,*trigger,e.id,e.title);trigger->setId(e.id);trigger->menuMarks=&toolIcons_;trigger->setSubmenu(branch);parent->addChild(trigger);appendChildren(branch,e.id);

  }else{

   const std::string command=e.id;

   item(parent,command,e.title,unicodeText(e.shortcut),[this,command]{menuCommands_.invoke(command);},[this,command]{return menuCommands_.enabled(command);},[this,command]{return menuCommands_.checked(command);});

  }

 }

};

PixelMenu* fileMenu=nullptr;

for(const auto& e:menus::catalog())if(!*e.parent){auto branch=group(e.title);branch->getOwnerMenuItem()->setId(e.id);registerMenuLanguage(*this,*static_cast<PixelMenuItem*>(branch->getOwnerMenuItem()),e.id,e.title);if(std::string(e.id)=="file")fileMenu=branch;appendChildren(branch,e.id);}



    menuItems_["new"]=menuItems_.at("newDocument");menuItems_["open"]=menuItems_.at("openDocument");

    sizeTimer_.setInterval(8);
    sizeTimer_.Tick.connect([this]{flushSizeGeometry();});

    auto preview=new DialogBackground<PreviewPanel>(font_,skin_,toolIcons_,currentDocument());configureDialogBackground(preview);configureDialogBackground(preview->closeButton());for(auto child:preview->children())if(auto action=dynamic_cast<DialogBackground<PixelButton>*>(child))configureDialogBackground(action);previewPanel_=preview;columnClose_[3]=preview->closeButton();addChild(previewPanel_);

    initializeReferencePanel();initializeFolderBrowser();initializeProjectRollback();
    createHistoryPanel();
    createTabletPanel();createTilesetPanel();createBrushLibraryPanel();initializeViewRotation();initializeQuickCommands();
    previewPanel_->configurePreviewSource([this]{const auto middle=canvasViewport().center();const auto at=canvasDocumentPoint(middle);return preview::Point{at.x,at.y};});
    previewPanel_->samplingCompleted=[this]{publishNativeOperation(*this,"color.sampled",currentDocument().identity());};
    previewPanel_->sampled=[this](timeline::Pixel color,bool secondary){setSharedColor(color,secondary);refresh();};
    previewPanel_->context=[this]{showColumnContextMenu(Column::Preview);};

    previewPanel_->paintTabs=[this](ui::Graphics& source){

      const auto clip=source.getClipBounds().offset(previewPanel_->bounds().origin());

      const auto& group=docking_.groups[docking_.groupOf(3)];

      auto paint=[&](int id){auto tab=dockingTabs_[id];if(!tab || !tab->isVisible())return;

        ui::Graphics g(source.display(),base::AddRef(source.getInternalSurface()),tab->bounds().x,tab->bounds().y);

        auto visible=tab->bounds();if(!tab->active)visible.h=std::max(0,toDisplay(columnFrame(3)).y-visible.y);

        g.saveClip();g.clipRect(tab->clientBounds());g.clipRect((visible&clip).offset(-tab->bounds().origin()));ui::PaintEvent ev(tab,&g);tab->onPaint(ev);g.restoreClip();};

      for(int id:group.tabs)if(!columnShown(id))paint(id);

      for(int id:group.tabs)if(columnShown(id))paint(id);

    };

    previewPanel_->closed=[this]{previewPanelOpen_=false;refresh();saveWorkspaceSizes();};

    previewPanel_->geometryChanged=[this]{saveWorkspaceSizes();updateNavigationCursor();};

    loadWorkspaceSizes();
    if(folderBrowserOpen()) { initializeDocking();docking_.custom=true;docking_.select(14); }
    menuCommands_.bind("openComponentLibrary",{[this]{try{showComponentLibrary(font_,skin_,toolIcons_,assets_,display(),bounds(),helpVerify_);requestFocus();refresh();}catch(const std::exception& e){if(helpVerify_)throw;showSaveError(e);errorTitle_=U"无法打开组件库";refresh();}},[this]{return pending_==Pending::None;},{}});
    initializeWorkspacePresets();
    initializeShortcuts();

    try {recoveryPreferences_=recovery::loadPreferences(recoveryDirectory().parent_path()/"recovery-preferences.txt");currentRecovery().queue.setIntervalMinutes(recoveryPreferences_.minutes);currentRecovery().due=std::chrono::steady_clock::now()+std::chrono::milliseconds(static_cast<long long>(recoveryPreferences_.minutes*60000));}catch(const std::exception&e){status_=U"恢复设置读取失败："+unicodeText(e.what());}loadRecoveries(true);createHome();applyWorkspacePreferences();initializeColorRoles();refresh();

  }

namespace {
class ExtensionInputObserver final:public ui::Widget {
 ui::Display* display_;std::function<void(bool)> send_;
public:
 ExtensionInputObserver(ui::Display* display,std::function<void(bool)> send):ui::Widget(ui::kGenericWidget),display_(display),send_(std::move(send)){for(auto type:{ui::kMouseDownMessage,ui::kMouseMoveMessage,ui::kMouseWheelMessage,ui::kKeyDownMessage})ui::Manager::getDefault()->addMessageFilter(type,this);}
 ~ExtensionInputObserver()override{ui::Manager::getDefault()->removeMessageFilterFor(this);}
 bool onProcessMessage(ui::Message* message)override{if(message->fromFilter()&&(!message->display()||message->display()==display_)){if(message->type()!=ui::kKeyDownMessage&&nativeJsSpritesHandleMouse(*static_cast<ui::MouseMessage*>(message)))return false;send_(message->type()!=ui::kKeyDownMessage);}return false;}
};
}
struct Editor::ScriptState {
 script::Runtime runtime;script::Client client;std::unique_ptr<ExtensionMenuAdapter> menus;std::unique_ptr<extension::JsRuntimeHost> extensions;std::unique_ptr<ExtensionInputObserver> extensionInput;std::unique_ptr<ScriptWindowHost> host;ui::Timer timer;std::future<PatternBrushListing> brushes;std::vector<StoredPatternBrush> localBrushes;std::vector<std::u32string> notifications;std::string queued;std::uint64_t queuedIdentity=0;std::string queuedLayer,queuedFrame;std::uint64_t menuRevision=0;std::chrono::steady_clock::time_point editorSample_;bool pumping=false,publishingMenu=false;
 ScriptState(Editor& editor,const std::filesystem::path& root):runtime(root),client(runtime),timer(30,&editor){}
};
void Editor::initializeScripts(const std::filesystem::path& root){
 if(scripts_)return;try{
  auto state=std::make_shared<ScriptState>(*this,root.empty()?script::executableDirectory():root);scripts_=state;
  state->host=std::make_unique<ScriptWindowHost>(state->client,font_,skin_,toolIcons_,display(),palettePreferencePath().parent_path()/"color-picker-size.txt",[this](const Document& d){
   using namespace winrt::Windows::Data::Json;JsonArray entries;const auto visible=columnVisibility();
   for(const auto& [name,index]:std::initializer_list<std::pair<const wchar_t*,int>>{{L"color",1},{L"palette",0},{L"layers",2},{L"freeTileInstances",13},{L"history",8},{L"preview",3},{L"reference",9},{L"tileset",11},{L"brushes",12},{L"tabletAssist",10}}){JsonObject item;item.Insert(L"id",JsonValue::CreateStringValue(name));item.Insert(L"visible",JsonValue::CreateBooleanValue(visible[index]));const auto group=docking_.groupOf(index);auto dock=group>=0?docking_.groups[group].dock:panels::Dock::Right;if(!docking_.custom){if(index==0||index==1)dock=panels::Dock::Left;else if(index==2)dock=panels::Dock::Bottom;}const wchar_t* docks[]{L"left",L"right",L"bottom",L"floating"};item.Insert(L"dock",JsonValue::CreateStringValue(docks[int(dock)]));entries.Append(item);}
   return script::buildMseSnapshot(d,scripts_->localBrushes,entries,currentPath().empty()?std::nullopt:std::optional<std::filesystem::path>(currentPath()));
  },[this](Document&& d){addProject(std::move(d));refresh();});
  state->host->setLanguageProvider([this]{return runtimePreferences_.index("general.language.Select");});
  state->host->samplingChanged=[this](bool active,ColorEditorPopup* target){setColorEditorSampling(active,target);};
  state->host->canvasSamplingInput=[this](ui::Message* message){return processColorEditorCanvasSampling(message);};
  state->host->setNotificationHost([weak=std::weak_ptr<ScriptState>(state)](const std::u32string& message){if(auto active=weak.lock())active->notifications.push_back(message);});
  state->host->setStyleClipboardHost({[this]{return layerStyleClipboard_?copiedLayerStyle_:std::optional<timeline::ColorOverlayStyle>{};},[this](const auto& style){copiedLayerStyle_=style;layerStyleClipboard_=true;}});
  state->host->setPanelHost([this](Document& d,const script::PanelRequest& request){
   if(&d!=&currentDocument()||!documentOpen_||homeOpen_)return;
   const std::map<std::string,int> columns{{"color",1},{"palette",0},{"layers",2},{"freeTileInstances",13},{"history",8},{"preview",3},{"reference",9},{"tileset",11},{"brushes",12},{"tabletAssist",10}};const auto id=columns.at(request.id);
   if(request.visible&&columnVisibility()[id]!=*request.visible){
    if(id==13){freeTileInstancesOpen_=*request.visible;if(*request.visible){initializeDocking();docking_.custom=true;docking_.select(id);}refresh();saveWorkspaceSizes();}
    else{const std::map<int,const char*> commands{{0,"togglePalettePanel"},{1,"toggleColorPanel"},{2,"toggleLayersPanel"},{3,"togglePreviewPanel"},{8,"panelHistory"},{9,"panelReference"},{10,"panelTabletAssist"},{11,"toggleTilesetPanel"},{12,"toggleBrushLibraryPanel"}};menuCommands_.invoke(commands.at(id));saveWorkspaceSizes();}
   }
   if(request.dock){const std::map<std::string,panels::Dock> docks{{"left",panels::Dock::Left},{"right",panels::Dock::Right},{"bottom",panels::Dock::Bottom},{"floating",panels::Dock::Floating}};dockColumn(id,docks.at(*request.dock));}
  });
  state->host->setBrushHost([this](Document& d,const script::BrushRequest& request){
   if(&d!=&currentDocument()||!documentOpen_||homeOpen_)throw std::logic_error("Lua brush target changed");
   if(request.kind==script::BrushRequest::Kind::CreateFromSelection){
    if(!request.error.empty()){status_=unicodeText(request.error);invalidate();return;}
    try{if(!request.brush)throw std::logic_error("Missing selection brush");const auto& brush=*request.brush;
     PatternBrushLibrary captureLibrary(fillBrushLibraryDirectory());auto value=captureLibrary.save("笔刷",encodePatternBrushPng(brush),true,brush.sourceX,brush.sourceY);
     if(!currentTools().temporaryBrushReturnProfile)currentTools().temporaryBrushReturnProfile=currentTools().brushProfiles[0];currentTools().temporaryBrushActive=true;currentTools().brushProfiles[0].imagePaintMode=PatternPaintMode::Paint;currentTools().pencilImageBrushAngle=0;currentTools().pencilImageBrushId=value.id;currentTools().pencilImageBrush=brush;currentTools().fillPattern.brushes.clear();currentTools().fillLibrarySelection={};currentTools().fillImageName.clear();d.previewSelection({});currentView().pivot.reset();selectionPropertiesActive_=false;currentView().freeTransform=false;currentTools().selectionTool=currentTools().shapeTool=currentTools().eyedropperTool=currentTools().zoomTool=currentTools().gradientTool=currentTools().fillTool=currentTools().handTool=currentTools().eraser=false;brushLibraryNeedsReload_=true;
     status_=U"选区笔刷已保存到本地库";scripts_->localBrushes=captureLibrary.list().brushes;
    }catch(const std::exception& e){status_=U"创建选区笔刷失败："+unicodeText(e.what());}refresh();return;
   }
   PatternBrushLibrary library(fillBrushLibraryDirectory());
   if(request.kind==script::BrushRequest::Kind::ImportImages){
    wchar_t filename[32768]{};OPENFILENAMEW picker{};picker.lStructSize=sizeof(picker);picker.hwndOwner=GetActiveWindow();picker.lpstrFile=filename;picker.nMaxFile=32768;picker.lpstrFilter=L"图案图像\0*.png;*.jpg;*.jpeg;*.bmp;*.gif;*.webp\0\0";picker.Flags=OFN_EXPLORER|OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|OFN_FILEMUSTEXIST|OFN_ALLOWMULTISELECT;
    if(!GetOpenFileNameW(&picker))return;
    std::vector<std::filesystem::path> paths;auto first=std::filesystem::path(filename);auto next=filename+std::wcslen(filename)+1;if(!*next)paths.push_back(first);else for(;*next;next+=std::wcslen(next)+1)paths.push_back(first/next);
    // Legacy importBrushPaths retains successful files, reports per-file
    // failures to its caller, and does not activate the imported brush.
    for(const auto& path:paths)try{auto imported=importPatternBrush(path);library.save(utf8Text(imported.name),encodePatternBrushPng(imported.brush));}catch(const std::exception&){}
   }else{
    const auto& id=request.id;const auto project=std::find_if(d.projectBrushes().begin(),d.projectBrushes().end(),[&](const auto& b){return b.metadata.id==id;});
    if(project!=d.projectBrushes().end()){d.deleteProjectBrush(id);currentTools().fillLibrarySelection.removed("project:"+id);if(currentTools().pencilImageBrushId=="project:"+id){currentTools().pencilImageBrushId.clear();currentTools().pencilImageBrush.reset();}applyFillLibrarySelection();}
    else library.remove(id);
   }
   brushLibraryNeedsReload_=true;scripts_->localBrushes=library.list().brushes;refresh();
  });
  script::WorkspaceHost workspace;
  workspace.current=[this]()->Document*{return documentOpen_&&!homeOpen_?&currentDocument():nullptr;};
  workspace.find=[this](std::uint64_t id)->Document*{const auto owner=resolveSession(id);return owner?&owner->value:nullptr;};
  workspace.focus=[this](std::uint64_t id)->Document*{ensureProjects();for(std::size_t i=0;i<projects_.size();++i)if(projectDocument(i).identity()==id){activateProject(i);return documentOpen_&&currentDocument().identity()==id?&currentDocument():nullptr;}return nullptr;};
  workspace.execute=[this](const std::string& path,const std::string& options){runScriptWorkspace(path,options);};
  state->host->setWorkspaceHost(std::move(workspace));
  state->host->setExportHost([this](Document& d,const std::string& options){if(&d!=&currentDocument()||!documentOpen_||homeOpen_)throw std::logic_error("Lua export target changed");runScriptExport(options);});
  state->host->setSaveHost([this](Document& d,const script::SaveRequest& request){
   if(&d!=&currentDocument()||!documentOpen_||homeOpen_)throw std::logic_error("Lua save target changed");
   scriptSaving_=true;struct SaveGuard{bool& value;~SaveGuard(){value=false;}} savingGuard{scriptSaving_};
   const auto identity=d.identity();saveProject(request.saveAs,identity,request.optionsJson);
   // Pump the established bounded snapshot/worker save until it publishes. The
   // script coordinator remains receiving, so nested timers cannot rerun it.
   ui::MessageLoop loop(ui::Manager::getDefault());
   auto queued=[&]{return std::any_of(queuedSaves_.begin(),queuedSaves_.end(),[&](const auto& q){return q.identity==identity;});};
   while(pending_==Pending::Saving||backgroundSaveBusy(identity)||queued()){if(pending_!=Pending::None&&pending_!=Pending::Saving)break;saveTick();if(pending_==Pending::Saving||backgroundSaveBusy(identity)||queued())loop.pumpMessages();}
   if(scriptSaveClose_){scriptSaveClose_=false;auto callback=new ui::CallbackMessage([this]{requestClose();});callback->setRecipient(ui::Manager::getDefault());ui::Manager::getDefault()->enqueueMessage(callback);}
  });
  state->host->setPlaybackHost([this](Document& d,const script::PlaybackRequest& request){applyScriptPlayback(d,request);});
  if(!smoke_){try{const auto directory=(root.empty()?script::executableDirectory():root)/"extensions";std::filesystem::create_directories(directory);extension::ensureBuiltinPackage(std::filesystem::canonical(directory),"moonsprite.pet.nailong",assets_/"bundled-extensions/pet-companion.msext");}catch(const std::exception& error){state->notifications.push_back(U"内置宠物扩展更新失败："+unicodeText(error.what()));}catch(const winrt::hresult_error& error){state->notifications.push_back(U"内置宠物扩展更新失败："+unicodeText(winrt::to_string(error.message())));}}
  state->menus=std::make_unique<ExtensionMenuAdapter>(font_,skin_,toolIcons_,this,menuBar_,palettePreferencePath().parent_path()/"extension-storage.json",[this]{return pending_==Pending::None;},[this]{return documentOpen_&&!homeOpen_;},[this]{return !scripts_||scripts_->client.busy()||!scripts_->queued.empty();},[this](const std::string& id){runScript(id);},[this]{layoutTopMenu(menuBar_->bounds());refresh();},[this](const std::u32string& error){status_=error;invalidate();});
  state->extensions=std::make_unique<extension::JsRuntimeHost>((root.empty()?script::executableDirectory():root)/"extensions",smoke_?root/"extension-runtime-storage.json":palettePreferencePath().parent_path()/"extension-storage.json",extensionWorkspaceServices(),extension::nativeHostServices([this](const winrt::hstring& message){status_=unicodeText(winrt::to_string(message));invalidate();}),[this](const std::string& id){auto status=[this](const winrt::hstring& message){status_=unicodeText(winrt::to_string(message));invalidate();};return diagnostics_?extension::nativeDiagnosticServices(diagnostics_,id,status):extension::DiagnosticServices{{},status,{}};},[weak=std::weak_ptr<ScriptState>(state)](auto host,const auto& token){if(auto live=weak.lock();live&&live->menus)live->menus->bindRuntime(std::move(host),token.extensionId,token.generation);},[weak=std::weak_ptr<ScriptState>(state)](const std::string& id){if(auto live=weak.lock();live&&live->menus)live->menus->unbindRuntime(id);},[this](const std::string& error){status_=U"扩展 Runtime："+unicodeText(error);invalidate();},[this]{return homeOpen_;},[this,root](const std::string& id,const extension::WindowDefinition& definition,extension::JsFormCallbacks callbacks)->std::unique_ptr<extension::JsFormPresentation>{if(definition.component==L"sprite")return makeNativeJsSprite(font_,skin_,*this,definition,std::move(callbacks));return std::make_unique<NativeJsForm>(font_,skin_,assets_,display(),smoke_?root:palettePreferencePath().parent_path(),id,definition,std::move(callbacks));});
  auto bridge=std::make_shared<NativeExtensionBridge>();bridge->accepts=[weak=std::weak_ptr<ScriptState>(state)](const std::string& path){auto live=weak.lock();return live&&live->extensions&&live->extensions->acceptsFile(path);};bridge->route=[weak=std::weak_ptr<ScriptState>(state)](auto paths,auto done){if(auto live=weak.lock();live&&live->extensions)live->extensions->routeFiles(std::move(paths),std::move(done));};bridge->publish=[weak=std::weak_ptr<ScriptState>(state)](const auto& event){if(auto live=weak.lock();live&&live->extensions)live->extensions->publish(event);};bridge->exportOptions=[weak=std::weak_ptr<ScriptState>(state)]{if(auto live=weak.lock();live&&live->extensions)return live->extensions->exportOptions();return std::vector<extension::ExportDialogOption>{};};bridge->setExportOption=[weak=std::weak_ptr<ScriptState>(state)](const auto& owner,const auto& id,bool value){if(auto live=weak.lock();live&&live->extensions)live->extensions->setExportOption(owner,id,value);};setProperty(bridge);
  state->extensionInput=std::make_unique<ExtensionInputObserver>(display(),[weak=std::weak_ptr<ScriptState>(state)](bool pointer){if(auto live=weak.lock();live&&live->extensions)live->extensions->interaction(pointer);});
  state->timer.Tick.connect([this]{pumpScripts();});state->timer.start();publishExtensionState();updateScriptsMenu();
 }catch(const std::exception& e){stopScripts();status_=U"脚本初始化失败："+unicodeText(e.what());invalidate();}
}
void Editor::publishExtensionState(){if(!scripts_||!scripts_->extensions)return;if(scripts_->extensions->observesEditor())scripts_->extensions->observeEditor(extensionEditorSnapshot());static const char* locales[]={"zh-CN","en-US","ja-JP","ko-KR","fr-FR","de-DE","es-ES","pt-BR","ru-RU"};scripts_->extensions->locale(locales[std::clamp(runtimePreferences_.index("general.language.Select"),0,8)]);}
void Editor::stopScripts(){if(auto bridge=nativeExtensionBridge(*this))bridge->active=false;removeProperty(NativeExtensionBridge::name);if(!scripts_)return;scripts_->timer.stop();scripts_->extensionInput.reset();scripts_->extensions.reset();scripts_->host.reset();scripts_.reset();}
void Editor::runScript(const std::string& id){if(!scripts_||scripts_->client.busy()||!scripts_->queued.empty()||pending_!=Pending::None||!documentOpen_||homeOpen_)return;cancelStroke();if(!scripts_->brushes.valid())scripts_->brushes=std::async(std::launch::async,[path=fillBrushLibraryDirectory()]{return PatternBrushLibrary(path).list();});scripts_->queued=id;scripts_->queuedIdentity=currentDocument().identity();scripts_->queuedLayer=currentDocument().layer().id;scripts_->queuedFrame=currentDocument().frame().id;}
bool Editor::escapeScript(){if(!scripts_||(!scripts_->client.session()&&!scripts_->host->hasReport()))return false;scripts_->host->queueEscape();return true;}
void Editor::pumpScripts(){
 if(!scripts_||scripts_->pumping)return;auto state=scripts_;const int interval=nativeJsSpritesVisible()?16:30;if(state->timer.interval()!=interval)state->timer.setInterval(interval);state->pumping=true;struct Guard{bool& value;~Guard(){value=false;}} guard{state->pumping};
 const auto sampleEditor=[&]{
  // A visible sprite needs timely animation and input delivery. The editor
  // snapshot traverses open documents and keeps its normal 30ms cadence.
  const auto now=std::chrono::steady_clock::now();
  if(!smoke_&&interval<30&&now-state->editorSample_<std::chrono::milliseconds(30))return;
  state->editorSample_=now;
  publishExtensionState();
 };
 if(state->brushes.valid()&&state->brushes.wait_for(std::chrono::seconds(0))==std::future_status::ready){try{state->localBrushes=state->brushes.get().brushes;}catch(const std::exception& e){state->queued.clear();state->client.failRequest(e.what());}}
 state->client.pollListing();
 // Publish discovery only after reception; do not enqueue another scan here.
 if(state->menuRevision!=state->client.listingRevision()){struct Publishing{bool& flag;Publishing(bool& f):flag(f){flag=true;}~Publishing(){flag=false;}} publishing(state->publishingMenu);updateScriptsMenu();}
 if(pending_!=Pending::None){
  sampleEditor();if(state->extensions)state->extensions->pump();
  if(pending_==Pending::Preferences&&state->menus)state->menus->pump(true);
  return;
 }
 if(state->menus)state->menus->pump();
 sampleEditor();if(state->extensions)state->extensions->pump();
 auto* active=documentOpen_&&!homeOpen_?&currentDocument():nullptr;
 const auto identity=currentDocument().identity(),content=currentDocument().contentRevision(),history=currentDocument().historyRevision(),overlay=currentDocument().floatingOverlayRevision();const auto frame=currentDocument().frame().id,layer=currentDocument().layer().id;
 if(!state->queued.empty()&&!state->brushes.valid()){auto id=std::move(state->queued);state->queued.clear();if(active&&state->queuedIdentity==currentDocument().identity()&&state->queuedLayer==currentDocument().layer().id&&state->queuedFrame==currentDocument().frame().id)state->host->run(active,std::move(id));}
 state->host->pump(active,std::chrono::steady_clock::now()+std::chrono::milliseconds(3));
 // Legacy setTimeout(0): deliver after result handling and any tab adoption.
 if(!state->notifications.empty()){status_=std::move(state->notifications.back());state->notifications.clear();invalidate();}
 if(identity!=currentDocument().identity()||content!=currentDocument().contentRevision()||history!=currentDocument().historyRevision()||overlay!=currentDocument().floatingOverlayRevision()||frame!=currentDocument().frame().id||layer!=currentDocument().layer().id)refresh();
}
void Editor::updateScriptsMenu(){
 if(!scriptsMenu_||!scripts_)return;auto& client=scripts_->client;if(!scripts_->publishingMenu)client.refresh();scripts_->menuRevision=client.listingRevision();auto folderItem=menuItems_.at("openScriptFolder");
 if(scripts_->menus)scripts_->menus->request(client.extensionsJson());
 if(scripts_->extensions){scripts_->extensions->observeEditor(extensionEditorSnapshot());scripts_->extensions->reconcile(client.extensionsJson(),client.listingRevision());}
 using namespace winrt::Windows::Data::Json;JsonArray list;for(auto value:JsonArray::Parse(winrt::to_hstring(client.scriptsJson())))if(!scripts_->menus||!scripts_->menus->placed(winrt::to_string(value.GetObject().GetNamedString(L"id"))))list.Append(value);
 struct Listing:ui::Property{std::string value;explicit Listing(std::string v):ui::Property("moonsprite.script-menu-listing"),value(std::move(v)){}};
 const auto signature=winrt::to_string(list.Stringify())+(client.loadFailed()?"failed":"ready");
 if(auto old=std::dynamic_pointer_cast<Listing>(scriptsMenu_->getProperty("moonsprite.script-menu-listing"));old&&old->value==signature){if(!list.Size())if(auto row=dynamic_cast<PixelMenuItem*>(scriptsMenu_->children().front())){row->setCaption(client.loading()?U"正在加载脚本…":client.loadFailed()?U"脚本列表读取失败":U"没有可用脚本");}return;}
 scriptsMenu_->setProperty(std::make_shared<Listing>(signature));
 auto children=scriptsMenu_->children();for(auto child:children){scriptsMenu_->removeChild(child);if(child!=folderItem)delete child;}
 if(client.loadFailed()||!list.Size()){auto empty=new PixelMenuItem(font_,skin_,client.loading()?U"正在加载脚本…":client.loadFailed()?U"脚本列表读取失败":U"没有可用脚本");empty->setEnabled(false);scriptsMenu_->addChild(empty);}
 else for(const auto& value:list){auto entry=value.GetObject();const auto id=winrt::to_string(entry.GetNamedString(L"id"));auto row=new PixelMenuItem(font_,skin_,unicodeText(winrt::to_string(entry.GetNamedString(L"name"))));row->available=[this]{return scripts_&&!scripts_->client.busy()&&scripts_->queued.empty()&&documentOpen_&&!homeOpen_&&pending_==Pending::None;};row->setId(id.c_str());row->Click.connect([this,id]{runScript(id);});scriptsMenu_->addChild(row);}
 scriptsMenu_->addChild(new PixelMenuSeparator(skin_));scriptsMenu_->addChild(folderItem);
 // The MIT Aseprite MenuBoxWindow owns popup geometry. Reflow its current
 // contents in place after asynchronous publication, retaining its screen anchor.
 if(auto owner=scriptsMenu_->getOwnerMenuItem();owner&&owner->hasSubmenuOpened()){
  auto popup=owner->getSubmenuContainer()->window();const auto previous=popup->bounds();popup->remapWindow();auto next=popup->bounds();const auto area=popup->display()->bounds();next.x=std::clamp(previous.x,area.x,std::max(area.x,area.x2()-next.w));next.y=std::clamp(previous.y,area.y,std::max(area.y,area.y2()-next.h));popup->setBounds(next);popup->invalidate();
 }
}
// Keep archive decoding temporaries off the nested UI/script verification stack.
__declspec(noinline) static std::unique_ptr<Document> readScriptBoundaryProject(const std::filesystem::path& path){
 std::ifstream file(path,std::ios::binary|std::ios::ate);if(!file)throw std::runtime_error("Boundary output missing");auto bytes=std::make_shared<project::Bytes>(std::size_t(file.tellg()));file.seekg(0);if(!file.read(reinterpret_cast<char*>(bytes->data()),std::streamsize(bytes->size())))throw std::runtime_error("Boundary output read failed");
 return std::make_unique<Document>(project::createEditableDocument(project::prepareEditableImport(project::readProjectManifest(bytes))));
}
// Keep the large integration fixture off the enclosing entry-check stack.
__declspec(noinline) void Editor::smokeScriptWorkspace(const std::filesystem::path& root){
 // Real workspace boundaries through the asynchronous production host.
 {
  using namespace winrt::Windows::Data::Json;
  auto runBoundary=[&](const std::string& code,bool fail=false){std::ofstream(root/"workspace-check-trace.txt",std::ios::app)<<"\n"<<code<<std::endl;std::ofstream(root/"scripts/workspace-entry.lua")<<code;runScript("workspace-entry.lua");const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(30);do{pumpScripts();std::this_thread::yield();}while((!scripts_->queued.empty()||scripts_->client.running())&&std::chrono::steady_clock::now()<until);if(scripts_->client.running()||(!scripts_->client.error().empty())!=fail)throw std::runtime_error("Formal workspace boundary failed: "+scripts_->client.error());if(fail){if(!escapeScript())throw std::runtime_error("Boundary report missing");pumpScripts();}};
  std::ofstream(root/"workspace-check-trace.txt")<<"start";
  const auto sourceId=currentDocument().identity();const auto originalCount=projects_.size();const auto originalPalette=currentDocument().palette().entries.size();const std::size_t freshPalette=32; // native builtin palette contract
  runBoundary("assert(mse.isSupported('document.create') and mse.capabilities.document.status=='stable'); app.transaction('create boundary',function() app.activeImage:drawPixel(0,0,0xff123456); mse.document.create{name='Script boundary',width=4,height=2}; mse.palette.create{r=14,g=15,b=16} end)");
  if(currentDocument().identity()==sourceId||currentDocument().name()!=U"Script boundary"||currentDocument().width()!=4||currentDocument().height()!=2||projects_.size()!=originalCount+1||currentDocument().palette().entries.size()!=freshPalette+1)throw std::runtime_error("Formal create did not switch active session");
  const auto createdId=currentDocument().identity();auto source=saveProjectIndex(sourceId);if(!source)throw std::runtime_error("Formal boundary source lost");activateProject(*source);if(currentDocument().pixels()[0]!=0xff123456)throw std::runtime_error("Formal boundary source prefix missing");currentDocument().undo();if(currentDocument().pixels()[0])throw std::runtime_error("Formal boundary source undo failed");currentDocument().redo();
  runBoundary("app.transaction(function() mse.document.create{name='Next batch',width=2,height=1}; mse.palette.create{r=2,g=3,b=4} end); app.transaction(function() mse.palette.create{r=5,g=6,b=7} end)");
  if(currentDocument().identity()!=sourceId||currentDocument().palette().entries.size()!=originalPalette+1)throw std::runtime_error("Formal next batch did not refocus source");
  const auto beforeFail=currentDocument().palette().entries.size(),history=currentDocument().historyPosition();runBoundary("app.transaction(function() mse.palette.create{r=21,g=22,b=23}; mse.document.create{name='Survive failure',width=2,height=1}; mse.palette.create{r=24,g=25,b=26}; mse.workspace.showPanel('invalid-panel') end)",true);
  if(currentDocument().name()!=U"Survive failure"||currentDocument().palette().entries.size()!=freshPalette+1)throw std::runtime_error("Formal failure lost new session effects");source=saveProjectIndex(sourceId);activateProject(*source);if(currentDocument().palette().entries.size()!=beforeFail||currentDocument().historyPosition()!=history)throw std::runtime_error("Formal failure did not rollback background source");
  const auto dir=root/("workspace-"+std::to_string(GetTickCount64()));std::filesystem::create_directories(dir);auto image=std::make_unique<Document>(2,1);image->beginStroke({0,0},0xffabcdef);image->commitStroke();writeExportBytesAtomic(dir/"open.png",encodeStaticImagePng(*image,{}).png);
  const auto imported=std::make_unique<Document>(openRasterImage(dir/"open.png"));const auto importedPalette=imported->palette().entries.size();
  auto quote=[](const std::filesystem::path& p){return winrt::to_string(JsonValue::CreateStringValue(winrt::to_hstring(p.u8string())).Stringify());};
  runBoundary("mse.document.open{path="+quote(dir/"open.png")+"}; mse.palette.create{r=31,g=32,b=33}");if(currentDocument().pixels()[0]!=0xffabcdef||currentDocument().palette().entries.size()!=importedPalette+1)throw std::runtime_error("Formal explicit open boundary failed");
  const auto openedId=currentDocument().identity();runBoundary("mse.io.open{path="+quote(dir/"open.png")+"}; mse.palette.create{r=34,g=35,b=36}");if(currentDocument().identity()!=openedId||currentDocument().palette().entries.size()!=importedPalette+2)throw std::runtime_error("Formal open existing tab alias failed");
  const auto oldChooser=chooseOpenFile_;chooseOpenFile_=[&](OPENFILENAMEW* chooser){const auto path=(dir/L"open.png").wstring();std::copy(path.begin(),path.end(),chooser->lpstrFile);chooser->lpstrFile[path.size()]=0;chooser->lpstrFile[path.size()+1]=0;return true;};runBoundary("mse.io.open(); mse.palette.create{r=46,g=47,b=48}");if(currentDocument().identity()!=openedId||currentDocument().palette().entries.size()!=importedPalette+3)throw std::runtime_error("Formal chooser success did not use open path");
  chooseOpenFile_=[](OPENFILENAMEW*){return false;};runBoundary("mse.io.open(); mse.palette.create{r=37,g=38,b=39}");chooseOpenFile_=oldChooser;if(currentDocument().identity()!=openedId||currentDocument().palette().entries.size()!=importedPalette+4)throw std::runtime_error("Formal chooser cancellation did not continue");
  runBoundary("mse.document.open{path="+quote(dir/"missing.moonsprite")+"}; mse.palette.create{r=40,g=41,b=42}");if(pending_!=Pending::None||currentDocument().identity()!=openedId||currentDocument().palette().entries.size()!=importedPalette+5)throw std::runtime_error("Formal failed open did not continue");
  // Indexed workspace creation continues subsequent operations in the new session.
  runBoundary("mse.document.create{colorMode='indexed',width=3,height=2}; mse.palette.create{r=43,g=44,b=45}");if(currentDocument().identity()==openedId||currentDocument().colorMode()!=color_mode::Mode::Indexed||currentDocument().activeSurface().format!=timeline::RasterFormat::Indexed||currentDocument().palette().entries.size()!=freshPalette+2)throw std::runtime_error("Formal indexed creation did not continue");
  const auto ioSource=currentDocument().identity();const auto ioSourcePalette=currentDocument().palette().entries.size();
  runBoundary("assert(mse.isSupported('document.open') and mse.isSupported('io.open')); app.transaction(function() mse.document.create{name='Boundary IO',width=2,height=1}; mse.palette.create{r=70,g=71,b=72}; mse.document.save{saveAs=true,options={name='boundary-saved',format='moonsprite',directory="+quote(dir)+"}}; mse.io.export{format='png-rgba',name='boundary-export',directory="+quote(dir)+"}; mse.palette.create{r=73,g=74,b=75} end)");
  const auto ioId=currentDocument().identity();auto saved=readScriptBoundaryProject(dir/"boundary-saved.moonsprite");
  if(ioId==ioSource||saved->name()!=U"Boundary IO"||saved->palette().entries.size()!=freshPalette+1||currentDocument().palette().entries.size()!=freshPalette+2||!currentDocument().dirty()||!std::filesystem::is_regular_file(dir/"boundary-export.png"))throw std::runtime_error("Formal boundary save/export prefix wrong");
  source=saveProjectIndex(ioSource);activateProject(*source);if(currentDocument().palette().entries.size()!=ioSourcePalette)throw std::runtime_error("Formal boundary I/O modified original palette");
  runBoundary("app.transaction(function() mse.palette.create{r=80,g=81,b=82}; mse.document.create{name='Boundary failed IO',width=2,height=1}; mse.palette.create{r=83,g=84,b=85}; mse.io.save{saveAs=true,options={name='boundary-failed-saved',format='moonsprite',directory="+quote(dir)+"}}; mse.io.export{format='png-rgba',name='boundary-failed-export',directory="+quote(dir)+"}; mse.palette.create{r=86,g=87,b=88}; mse.workspace.showPanel('invalid-panel') end)",true);
  auto failedSaved=readScriptBoundaryProject(dir/"boundary-failed-saved.moonsprite");
  if(currentDocument().name()!=U"Boundary failed IO"||currentDocument().palette().entries.size()!=freshPalette+2||failedSaved->palette().entries.size()!=freshPalette+1||!std::filesystem::is_regular_file(dir/"boundary-failed-export.png"))throw std::runtime_error("Formal boundary failed I/O lost external effects");
  source=saveProjectIndex(ioSource);activateProject(*source);if(currentDocument().palette().entries.size()!=ioSourcePalette)throw std::runtime_error("Formal boundary failed I/O did not rollback source");
  auto checkFloatingBoundary=[&]() __declspec(noinline) {
  for(int side:{5,257})for(bool fail:{false,true})for(bool canceled:{false,true}){
   auto candidate=std::make_unique<Document>(side,side);candidate->beginStroke({0,0},0xff123456);candidate->commitStroke();candidate->clearHistory();replaceDocumentForSmoke(std::move(*candidate));currentPath().clear();currentDocument().previewSelection(SelectionMask{0,0,1,1,{}});currentDocument().nudgeSelectionContent(1,0);refresh();
   const auto floatingSource=currentDocument().identity();const auto floatBefore=currentDocument().pixels();const auto floatHistory=currentDocument().historyPosition();const auto chooser=chooseOpenFile_;chooseOpenFile_=[](OPENFILENAMEW*){return false;};
   std::string code="app.transaction(function() app.activeImage:drawPixel(3,0,0xffabcdef); ";code+=canceled?"mse.io.open()":"mse.document.open{path="+quote(dir/"open.png")+"}";code+="; mse.palette.create{r=91,g=92,b=93}";if(fail)code+="; mse.workspace.showPanel('invalid-panel')";code+=" end)";runBoundary(code,fail);chooseOpenFile_=chooser;
   const auto slot=saveProjectIndex(floatingSource);if(!slot)throw std::runtime_error("Formal floating boundary source lost");
   // Inspect background state before tab activation commits a pending preview.
   const auto& state=projectDocument(*slot);
   if(fail){if(!state.floating()||state.pixels()!=floatBefore||state.historyPosition()!=floatHistory)throw std::runtime_error("Formal floating boundary rollback lost preview/history");}
   else if(canceled){if(currentDocument().identity()!=floatingSource||!state.floating()||state.pixels()[3]!=0xffabcdef)throw std::runtime_error("Formal canceled boundary lost preview/outside write");currentDocument().cancelFloatingPaste();if(currentDocument().pixels()[0]!=0xff123456||currentDocument().pixels()[3]!=0xffabcdef)throw std::runtime_error("Formal canceled boundary cancel lost pixels");}
   else if(state.floating()||state.pixels()[1]!=0xff123456||state.pixels()[3]!=0xffabcdef)throw std::runtime_error("Formal open boundary lost committed preview/outside write");
  }
  };checkFloatingBoundary();
  auto checkLayerTail=[&]() __declspec(noinline) {
   for(int scenario=0;scenario<4;++scenario){
    replaceDocumentForSmoke(std::move(*std::make_unique<Document>(3,1)));currentPath().clear();refresh();const auto id=currentDocument().identity();const auto layer=currentDocument().layer().id;const auto picker=chooseOpenFile_;chooseOpenFile_=[](OPENFILENAMEW*){return false;};
    std::string code="app.transaction(function() app.activeImage:drawPixel(0,0,0xff123456); ";if(scenario>=2)code+="mse.layers.create{name='Survivor'}; mse.layers.remove('"+layer+"'); ";code+=scenario==1?"mse.io.open()":"mse.document.create{name='Layer tail boundary',width=2,height=1}";code+="; mse.palette.create{r=101,g=102,b=103} end); ";if(scenario!=3)code+="local l=app.activeSprite:newLayer(); l.name='Tail layer'; app.activeLayer=nil; app.activeFrame=nil";else code+="app.transaction(function() mse.palette.create{r=104,g=105,b=106} end)";
    runBoundary(code,scenario>=2);chooseOpenFile_=picker;const auto slot=saveProjectIndex(id);if(!slot)throw std::runtime_error("Formal layer tail source lost");const auto& state=projectDocument(*slot);
    if(scenario>=2){if(state.timeline().hasLayer(layer)||state.timeline().state().layers.size()!=1||state.layer().name!=U"Survivor")throw std::runtime_error("Formal missing source layer tail altered survivor");}
    else{if(currentDocument().identity()!=id||currentDocument().layer().name!=U"Tail layer"||currentDocument().timeline().state().layers.size()!=2||currentDocument().historySize()!=2)throw std::runtime_error("Formal layer tail source/history wrong");currentDocument().undo();if(currentDocument().layer().id!=layer||currentDocument().pixels()[0]!=0xff123456)throw std::runtime_error("Formal layer tail undo failed");currentDocument().undo();if(currentDocument().pixels()[0])throw std::runtime_error("Formal layer tail source undo failed");currentDocument().redo();currentDocument().redo();if(currentDocument().layer().name!=U"Tail layer")throw std::runtime_error("Formal layer tail redo failed");}
   }
  };checkLayerTail();
  if(!saveProjectIndex(createdId))throw std::runtime_error("Earlier created session lost");
 }
}
void Editor::smokeScriptEntry(){
 using namespace winrt::Windows::Data::Json;
 smoke_=true;homeOpen_=false;documentOpen_=true;pending_=Pending::None;currentPlayback().playing=false;replaceDocumentForSmoke(std::move(*std::make_unique<Document>(3,1)));refresh();const bool helloRuntime=std::wstring(GetCommandLineW()).find(L"--hello-runtime-only")!=std::wstring::npos;const bool petModule=std::wstring(GetCommandLineW()).find(L"--pet-module-only")!=std::wstring::npos;const bool indexedLifecycle=std::wstring(GetCommandLineW()).find(L"--indexed-lifecycle-only")!=std::wstring::npos;const bool indexedCreation=std::wstring(GetCommandLineW()).find(L"--indexed-creation-only")!=std::wstring::npos;const auto root=script::executableDirectory()/(helloRuntime?"hello-runtime-test-owned-"+std::to_string(GetTickCount64()):petModule?"pet-module-test-owned-"+std::to_string(GetTickCount64()):indexedCreation?"indexed-creation-test-owned-"+std::to_string(GetTickCount64()):indexedLifecycle?"indexed-lifecycle-test-owned-"+std::to_string(GetTickCount64()):"script-entry-test-owned");std::filesystem::create_directories(root/"scripts");std::ofstream(root/"test-owned.marker")<<"script entry fixture";std::ofstream(root/"scripts/entry.lua")<<"app.activeImage:drawPixel(1,0,0xff123456); print('entry'); local d=Dialog('Entry'); d:button{id='done',text='Done',onclick=function() app.activeImage:drawPixel(2,0,0xffabcdef); d:close() end}; d:show{wait=false}";
 if(petModule){std::filesystem::create_directories(root/"extensions");extension::ensureBuiltinPackage(root/"extensions","moonsprite.pet.nailong",assets_/"bundled-extensions/pet-companion.msext");extension::RuntimeDirectory::setEnabled(root/"extensions","moonsprite.pet.nailong",false);}

 if(helloRuntime){const auto target=root/"extensions/com.example.hello-runtime";std::filesystem::create_directories(target);std::filesystem::copy(assets_/"examples/hello-runtime",target,std::filesystem::copy_options::recursive|std::filesystem::copy_options::overwrite_existing);extension::RuntimeDirectory::setEnabled(root/"extensions","com.example.hello-runtime",true);}
 brushLibraryTestDirectory_=root/"brushes";initializeScripts(root);if(!scripts_)throw std::runtime_error("Script initialization failed");const bool operationOnly=std::wstring(GetCommandLineW()).find(L"--operation-events-only")!=std::wstring::npos;if(std::wstring(GetCommandLineW()).find(L"--sprite-ui-only")!=std::wstring::npos){checkNativeJsSprites(font_,skin_,*this,root);stopScripts();return;}

 if(std::wstring(GetCommandLineW()).find(L"--script-menu-only")!=std::wstring::npos){
  auto await=[&]{const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(10);do{pumpScripts();manager()->dispatchMessages();std::this_thread::yield();}while(scripts_->client.loading()&&std::chrono::steady_clock::now()<until);if(scripts_->client.loading())throw std::runtime_error("Script menu discovery timeout");};await();updateScriptsMenu();await();
  auto owner=scriptsMenu_->getOwnerMenuItem();if(!owner)throw std::runtime_error("Script submenu owner missing");
  if(auto parent=dynamic_cast<ui::Menu*>(owner->parent());parent&&parent->getOwnerMenuItem()){auto top=parent->getOwnerMenuItem();top->openSubmenu();ui::MessageLoop loop(manager());const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(3);while(!top->hasSubmenuOpened()&&std::chrono::steady_clock::now()<until)loop.pumpMessages();}
  owner->openSubmenu();{ui::MessageLoop loop(manager());const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(3);while(!owner->hasSubmenuOpened()&&std::chrono::steady_clock::now()<until)loop.pumpMessages();}
  if(!owner->hasSubmenuOpened())throw std::runtime_error("Script submenu failed opening");auto first=scriptsMenu_->children().front();scriptsMenu_->OpenPopup();manager()->dispatchMessages();await();if(!owner->hasSubmenuOpened()||scriptsMenu_->children().front()!=first)throw std::runtime_error("Hover refresh dismissed or rebuilt stable script menu");
  owner->getSubmenuContainer()->cancelMenuLoop();manager()->dispatchMessages();if(menuItems_.count("recovery"))throw std::runtime_error("Removed File recovery entry retained");stopScripts();return;
 }

 if(helloRuntime){
  auto require=[](bool value,const char* why){if(!value)throw std::runtime_error(why);};
  const auto pixels=currentDocument().canvasPixels();const auto history=currentDocument().historyPosition(),revision=currentDocument().revision();
  auto wait=[&](auto ready){const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(12);do{pumpScripts();manager()->dispatchMessages();std::this_thread::yield();}while(!ready()&&std::chrono::steady_clock::now()<deadline);if(!ready())throw std::runtime_error("Hello Runtime actual native roundtrip failed: "+utf8Text(status_));};
  std::function<PixelMenuItem*(ui::Menu*,const std::string&)> find=[&](ui::Menu* menu,const std::string& suffix)->PixelMenuItem*{for(auto child:menu->children())if(auto row=dynamic_cast<PixelMenuItem*>(child)){const std::string id=row->id();if(id.find("com.example.hello-runtime")!=std::string::npos&&id.size()>=suffix.size()&&id.compare(id.size()-suffix.size(),suffix.size(),suffix)==0)return row;if(row->getSubmenu())if(auto found=find(row->getSubmenu(),suffix))return found;}return nullptr;};
  auto form=[&]()->extension::FormWindow*{for(auto window:display()->getWindows())if(auto view=dynamic_cast<extension::FormWindow*>(window);view&&view->renderedForCheck(L"greeting"))return view;return nullptr;};
  auto greeting=[&](const std::wstring& text){auto view=form();return view&&view->stateForCheck().loaded()&&!view->stateForCheck().busy()&&view->stateForCheck().view().GetNamedArray(L"nodes").GetObjectAt(0).GetNamedString(L"label")==text;};
  wait([&]{return find(menuBar_->getMenu(),":hello")&&find(menuBar_->getMenu(),":settings");});find(menuBar_->getMenu(),":hello")->Click();wait([&]{return greeting(L"你好，MoonSprite！");});require(form()->controlForCheck(L"close"),"Actual example close button missing");
  find(menuBar_->getMenu(),":hello")->Click();wait([&]{return greeting(L"你好，MoonSprite！");});int forms=0;for(auto window:display()->getWindows())if(dynamic_cast<extension::FormWindow*>(window))++forms;require(forms==1,"Reopening Hello command duplicated native form");
  auto settings=[&](bool reset){bool acted=false;int ticks=0;ui::Timer driver(20,this);driver.Tick.connect([&]{if(++ticks>600)throw std::runtime_error("Hello native settings dialog timed out");for(auto window:display()->getWindows())if(window->id()=="extension-settings:com.example.hello-runtime"){
   std::vector<ui::Widget*> widgets{window};PixelEntry* entry=nullptr;PixelButton* done=nullptr;PixelButton* restore=nullptr;for(std::size_t i=0;i<widgets.size();++i){for(auto child:widgets[i]->children())widgets.push_back(child);if(widgets[i]->id()=="greeting")entry=dynamic_cast<PixelEntry*>(widgets[i]);if(auto button=dynamic_cast<PixelButton*>(widgets[i])){if(button->caption==U"完成")done=button;if(button->caption==U"重置")restore=button;}}
   require(entry&&done&&restore,"Hello native settings controls missing");if(reset)restore->Click();else{entry->setText("原生问候 Moon 🌙");entry->Change();}acted=true;driver.stop();done->Click();return;}
  });driver.start();find(menuBar_->getMenu(),":settings")->Click();wait([&]{return acted;});driver.stop();};
  settings(false);wait([&]{return greeting(L"原生问候 Moon 🌙");});extension::Storage saved(root/"extension-runtime-storage.json");require(saved.get(u"com.example.hello-runtime",u"preferences").GetObject().GetNamedString(L"greeting")==L"原生问候 Moon 🌙","Actual example settings failed to persist Unicode");
  auto view=form();const auto r=view->bounds();auto frame=os::instance()->makeRgbaSurface(bounds().x2(),bounds().y2());frame->clear();auto layer=display()->backLayer();const auto prior=layer->surface();layer->setSurface(frame);std::vector<ui::Widget*> widgets{view};try{for(std::size_t i=0;i<widgets.size();++i){auto widget=widgets[i];if(!widget->isVisible())continue;for(auto child:widget->children())widgets.push_back(child);const auto visible=widget->bounds()&r;if(visible.isEmpty())continue;ui::PaintMessage paint(0,visible);widget->sendMessage(&paint);}}catch(...){layer->setSurface(prior);throw;}layer->setSurface(prior);auto crop=os::instance()->makeRgbaSurface(r.w,r.h);crop->clear();ui::Graphics g(crop);g.drawSurface(frame.get(),r,{0,0,r.w,r.h},os::Sampling(),nullptr);writeSmokeFrame(crop.get(),root/"native-form.bmp");
  dynamic_cast<PixelButton*>(form()->controlForCheck(L"close"))->Click();wait([&]{return !form();});find(menuBar_->getMenu(),":hello")->Click();wait([&]{return greeting(L"原生问候 Moon 🌙");});settings(true);wait([&]{return greeting(L"你好，MoonSprite！");});
  extension::RuntimeDirectory::setEnabled(root/"extensions","com.example.hello-runtime",false);updateScriptsMenu();wait([&]{return !scripts_->client.loading()&&!form()&&!find(menuBar_->getMenu(),":hello");});require(currentDocument().canvasPixels()==pixels&&currentDocument().historyPosition()==history&&currentDocument().revision()==revision,"Hello Runtime UI mutated artwork/history");stopScripts();std::ofstream(root/"passed.txt")<<"Actual legacy example/native menus/handshake/reopen/Unicode settings live update/reset/persistence/close/disable/artwork isolation passed";std::ofstream("hello-runtime-result-path.txt")<<root.u8string();return;
 }
 if(indexedCreation){
  auto require=[](bool value,const char* why){if(!value)throw std::runtime_error(why);};
  std::ofstream("indexed-creation-result-path.txt")<<root.u8string();
  runScriptWorkspace("document.create",R"({"width":3,"height":2,"name":"Indexed workspace","colorMode":"indexed"})");
  require(currentDocument().colorMode()==color_mode::Mode::Indexed&&currentDocument().activeSurface().format==timeline::RasterFormat::Indexed&&!currentDocument().canUndo()&&currentDocument().palette().entries.size()==33,"Formal indexed workspace creation");
  NewDocumentDialog dialog(font_,skin_,toolIcons_,root/"indexed-presets.txt",[](std::u32string,int,int){return false;});
  dialog.createWithMode=[&](std::u32string name,int width,int height,bool record,color_mode::Mode mode){auto made=Document::withBuiltinPalette(width,height,std::move(name),mode);made.mutableTimelapseSettings().enabled=record;addProject(std::move(made));return true;};
  dialog.setDisplay(display(),false);dialog.setBounds({bounds().x+20,bounds().y+20,320*uiScale,dialog.preferredHeight(320)*uiScale});dialog.smokeIndexed();
  auto& d=currentDocument();require(d.colorMode()==color_mode::Mode::Indexed&&d.activeSurface().format==timeline::RasterFormat::Indexed&&d.width()==9&&d.height()==7&&d.timelapseSettings().enabled&&d.palette().entries.size()==33&&d.historySize()==0,"Formal indexed dialog creation");
  const auto ink=d.palette().entries[2].color;d.beginStroke({0,0},ink);d.commitStroke();const auto raw=d.canvasPixels(),visible=d.wandReferencePixels(false);refresh();
  menuItems_.at("convertColorModeRgba")->Click();require(d.colorMode()==color_mode::Mode::Rgba&&d.canvasPixels()==visible,"Formal indexed to RGBA menu");
  menuItems_.at("undo")->Click();require(d.colorMode()==color_mode::Mode::Indexed&&d.canvasPixels()==raw,"Formal conversion Undo");menuItems_.at("redo")->Click();require(d.colorMode()==color_mode::Mode::Rgba,"Formal conversion Redo");
  menuItems_.at("convertColorModeIndexed")->Click();require(d.colorMode()==color_mode::Mode::Indexed&&d.canvasPixels()==raw,"Formal RGBA to indexed menu");const auto history=d.historySize();menuItems_.at("convertColorModeIndexed")->Click();require(d.historySize()==history,"Formal same-mode conversion adds history");
  menuItems_.at("convertColorModeGrayscale")->Click();require(d.colorMode()==color_mode::Mode::Grayscale,"Formal indexed to grayscale menu");menuItems_.at("undo")->Click();require(d.colorMode()==color_mode::Mode::Indexed&&d.canvasPixels()==raw,"Formal grayscale Undo IDs");
  const auto output=root/"created-indexed.moonsprite";const auto owner=d.identity();savePath(output,false,false,owner);const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(20);while(pending_==Pending::Saving&&std::chrono::steady_clock::now()<until){saveTick();manager()->dispatchMessages();std::this_thread::sleep_for(std::chrono::milliseconds(1));}require(pending_==Pending::None&&std::filesystem::exists(output)&&!d.dirty(),"Formal indexed creation save");
  setProperty(std::make_shared<ui::Property>("moonsprite.duplicate-document-open"));openPath(output);require(pending_==Pending::None&&currentDocument().identity()!=owner&&currentDocument().colorMode()==color_mode::Mode::Indexed&&currentDocument().canvasPixels()==raw&&currentDocument().wandReferencePixels(false)==visible,"Formal indexed creation reopen");stopScripts();std::ofstream(root/"indexed-creation-formal-passed.txt")<<"Indexed dialog/preset, workspace creation, conversion menus, Undo/Redo, save and independent reopen passed";return;
 }
 if(indexedLifecycle){
  auto require=[](bool value,const char* why){if(!value)throw std::runtime_error(why);};const auto fixture=script::executableDirectory().parent_path()/"indexed-project-reader-fixtures/indexed-indexed-0-0-0.moonsprite";const auto output=root/("indexed-reopened-"+std::to_string(GetTickCount64())+".moonsprite");
  std::ofstream("indexed-lifecycle-result-path.txt")<<root.u8string();
  openPath(fixture);require(pending_==Pending::None&&currentDocument().colorMode()==color_mode::Mode::Indexed,"Formal indexed project open failed");auto& d=currentDocument();const auto raw=d.pixels(),visible=d.wandReferencePixels(false);require(d.activeSurface().format==timeline::RasterFormat::Indexed,"Formal indexed open relabeled IDs as RGBA");const auto history=d.historyPosition();Pixel color=0;for(const auto& entry:d.palette().entries)if((entry.color>>24)&&entry.color!=visible.front()){color=entry.color;break;}require(bool(color>>24),"Indexed fixture has no alternate visible color");d.beginStroke({0,0},color);d.commitStroke();refresh();require(d.historyPosition()==history+1&&d.pixels()!=raw,"Formal indexed edit did not create an ID transaction");const auto edited=d.pixels();menuItems_.at("undo")->Click();require(d.pixels()==raw&&d.wandReferencePixels(false)==visible,"Formal indexed Undo changed original IDs");menuItems_.at("redo")->Click();require(d.pixels()==edited,"Formal indexed Redo lost IDs");
  const auto owner=d.identity();savePath(output,false,false,owner);const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(20);while(pending_==Pending::Saving&&std::chrono::steady_clock::now()<until){saveTick();manager()->dispatchMessages();std::this_thread::yield();}require(pending_==Pending::None&&std::filesystem::is_regular_file(output)&&!currentDocument().dirty(),"Formal indexed save did not finish");
  setProperty(std::make_shared<ui::Property>("moonsprite.duplicate-document-open"));openPath(output);require(pending_==Pending::None&&currentDocument().identity()!=owner&&currentDocument().colorMode()==color_mode::Mode::Indexed&&currentDocument().pixels()==edited,"Formal indexed reopen lost mode/IDs or reused original owner");stopScripts();std::ofstream(root/"indexed-lifecycle-formal-passed.txt")<<"Actual indexed project open, ID edit, Undo/Redo, save and independent reopen passed";return;
 }
 if(petModule){
  checkNativeJsSprites(font_,skin_,*this,root);
  auto waitPet=[&](auto ready){const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(20);do{pumpScripts();manager()->dispatchMessages();std::this_thread::yield();}while(!ready()&&std::chrono::steady_clock::now()<until);if(!ready())throw std::runtime_error("Actual pet module formal entry failed: "+utf8Text(status_));};
  std::function<PixelMenuItem*(ui::Menu*,const std::string&)> findPet=[&](ui::Menu* menu,const std::string& suffix)->PixelMenuItem*{for(auto child:menu->children())if(auto row=dynamic_cast<PixelMenuItem*>(child)){const std::string id=row->id();if(id.find("moonsprite.pet.nailong")!=std::string::npos&&id.size()>=suffix.size()&&id.compare(id.size()-suffix.size(),suffix.size(),suffix)==0)return row;if(row->getSubmenu())if(auto found=findPet(row->getSubmenu(),suffix))return found;}return nullptr;};
  waitPet([&]{return !scripts_->client.loading();});
  if(findPet(menuBar_->getMenu(),":pet-menu"))throw std::runtime_error("Disabled pet menu was published");
  showPreferences();
  extension::RuntimeDirectory::setEnabled(root/"extensions","moonsprite.pet.nailong",true);updateScriptsMenu();
  waitPet([&]{return !scripts_->client.loading()&&findPet(menuBar_->getMenu(),":dynamic:builtin");});
  resolve(false);
  const auto* petMenu=findPet(menuBar_->getMenu(),":pet-menu");
  if(!petMenu||!petMenu->isVisible()||petMenu->bounds().isEmpty())throw std::runtime_error("Pet menu was published without a visible layout");
  if(!restoreTopMenuEntries(menuBar_->getMenu()))throw std::runtime_error("Pet top menu cannot restore closed menu layout");
  int petTopCount=0;for(auto child:menuBar_->getMenu()->children())if(auto row=dynamic_cast<PixelMenuItem*>(child)){if(row!=homeButton_&&!row->hasSubmenu())throw std::runtime_error("Obsolete static top menu placeholder remains");if(row->id()=="extension-menu:moonsprite.pet.nailong:pet-menu")++petTopCount;}
  if(petTopCount!=1)throw std::runtime_error("Actual bundled pet top menu missing or duplicated");
  auto toggle=findPet(menuBar_->getMenu(),":dynamic:builtin");toggle->Click();waitPet([&]{return nativeJsSpritesVisible();});
  waitPet([&]{for(const auto& layer:display()->layers())if(layer->surface()&&layer->surface()->width()==160&&layer->surface()->height()==160)return true;return false;});
  auto managerItem=findPet(menuBar_->getMenu(),":dynamic:manager");if(!managerItem)throw std::runtime_error("Actual pet manager menu missing");managerItem->Click();
  auto form=[&]()->extension::FormWindow*{for(auto* window:display()->getWindows())if(auto* view=dynamic_cast<extension::FormWindow*>(window);view&&view->controlForCheck(L"newName"))return view;return nullptr;};waitPet([&]{return form()&&!form()->stateForCheck().busy();});waitPet([&]{return form()->imageCountForCheck()>0;});
  manager()->flushRedraw();manager()->dispatchMessages();manager()->flipAllDisplays();
  writeSmokeFrame(display()->nativeSurface().get(),root/"pet-manager.bmp");
  auto* addTrigger=dynamic_cast<PixelButton*>(form()->controlForCheck(L"add-trigger"));
  if(!addTrigger)throw std::runtime_error("Pet animation slot action missing");
  addTrigger->Click();waitPet([&]{return form()->promptForCheck(L"trigger-dialog")&&!form()->stateForCheck().busy();});
  auto* trigger=form()->promptForCheck(L"trigger-dialog");
  const auto managerBounds=form()->bounds();
  const gfx::Point outside{managerBounds.x+16*uiScale,managerBounds.y+40*uiScale};
  if(trigger->bounds().contains(outside))throw std::runtime_error("Pet outside-click smoke point overlaps the prompt");
  ui::MouseMessage dismiss(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,outside);
  dismiss.setDisplay(display());dismiss.setRecipient(form());dismiss.setFromFilter(true);
  if(!form()->onProcessMessage(&dismiss))throw std::runtime_error("Outside click did not dismiss the animation slot");
  waitPet([&]{return !form()->promptForCheck(L"trigger-dialog")&&!form()->stateForCheck().busy();});
  if(!form()->controlForCheck(L"create")->isEnabled())throw std::runtime_error("Manager controls stayed disabled after dismissal");

  auto* entry=dynamic_cast<PixelEntry*>(form()->controlForCheck(L"newName"));if(!entry)throw std::runtime_error("Actual pet native name field missing");entry->setText("原生模块月猫");entry->Change();auto* create=dynamic_cast<PixelButton*>(form()->controlForCheck(L"create"));if(!create)throw std::runtime_error("Actual pet create button missing");create->Click();
  waitPet([&]{extension::Storage disk(root/"extension-runtime-storage.json");auto pets=disk.get(u"moonsprite.pet.nailong",u"pet-sprites");if(pets.ValueType()!=JsonValueType::Array)return false;for(const auto& item:pets.GetArray())if(item.GetObject().GetNamedString(L"name")==L"原生模块月猫")return form()&&!form()->stateForCheck().busy();return false;});
  extension::RuntimeDirectory::setEnabled(root/"extensions","moonsprite.pet.nailong",false);updateScriptsMenu();waitPet([&]{return !scripts_->client.loading()&&!nativeJsSpritesVisible()&&!form()&&!findPet(menuBar_->getMenu(),":dynamic:builtin");});stopScripts();std::ofstream(root/"pet-module-formal-passed.txt")<<"Actual bundled pet native menu, rendered sprite, actual FormWindow name/create persistence and disable cleanup passed";return;
 }
 auto checkPriorEntries=[&]() __declspec(noinline) {
 scripts_->host->setGeometryStorageForCheck(root/("lua-window-geometry-"+std::to_string(GetTickCount64())+".json"));const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(20);while((scripts_->client.loading()||scripts_->brushes.valid())&&std::chrono::steady_clock::now()<end){pumpScripts();std::this_thread::yield();}updateScriptsMenu();bool found=false;for(auto child:scriptsMenu_->children())if(auto row=dynamic_cast<PixelMenuItem*>(child);row&&row->id()=="entry.lua"){row->Click();found=true;break;}if(!found)throw std::runtime_error("Discovered script missing from menu");
 while((!scripts_->queued.empty()||scripts_->client.running())&&std::chrono::steady_clock::now()<end){pumpScripts();std::this_thread::yield();}if(currentDocument().pixels()[1]!=0xff123456||!scripts_->client.session()||scripts_->host->windowCount()!=1||!scripts_->host->hasReport())throw std::runtime_error("Menu run did not apply/show native dialog");runScript("entry.lua");if(!scripts_->queued.empty())throw std::runtime_error("Modeless session allowed rerun");
 if(auto manager=ui::Manager::getDefault())manager->invalidate();
 auto models=winrt::Windows::Data::Json::JsonArray::Parse(winrt::to_hstring(scripts_->client.session()->dialogsJson));auto id=winrt::to_string(models.GetObjectAt(0).GetNamedString(L"id"));scripts_->host->verifyReportGeometryForCheck();scripts_->host->verifyGeometryForCheck(id,winrt::to_string(models.GetObjectAt(0).Stringify()));scripts_->host->window(id)->clickForCheck("done");do{pumpScripts();std::this_thread::yield();}while(scripts_->client.running()&&std::chrono::steady_clock::now()<end);if(currentDocument().pixels()[2]!=0xffabcdef||scripts_->client.session())throw std::runtime_error("Native menu dialog callback failed");currentDocument().undo();if(currentDocument().pixels()[2])throw std::runtime_error("Menu script undo failed");currentDocument().redo();if(currentDocument().pixels()[2]!=0xffabcdef)throw std::runtime_error("Menu script redo failed");
 // Lua ColorValueControl uses the editor's existing canvas sampler, including
 // callback busy cancellation and model replacement while the popup survives.
 {
  std::ofstream(root/"scripts/color-sampling.lua")<<"local n=0; local d=Dialog('Sampling'); d:color{id='color',color=Color{r=1,g=2,b=3,a=4},onchange=function() n=n+1; d:modify{id='count',text=tostring(n)} end}; d:label{id='count',text='0'}; d:button{id='done',text='Done',onclick=function() d:close() end}; d:show{wait=false}";
  auto waitColor=[&]{const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(15);do{pumpScripts();std::this_thread::yield();}while((!scripts_->queued.empty()||scripts_->client.running())&&std::chrono::steady_clock::now()<until);if(scripts_->client.running()||!scripts_->client.error().empty())throw std::runtime_error("Lua canvas sample callback failed: "+scripts_->client.error());};
  runScript("color-sampling.lua");waitColor();fitCanvas();refresh();auto model=JsonArray::Parse(winrt::to_hstring(scripts_->client.session()->dialogsJson)).GetObjectAt(0);const auto key=winrt::to_string(model.GetNamedString(L"id"));auto* dialog=scripts_->host->window(key);const auto area=display()->bounds();dialog->setBounds(gfx::Rect(area.x+6*uiScale,area.y+6*uiScale,dialog->bounds().w,dialog->bounds().h));auto* picker=dialog->openColorForCheck("color");picker->setBounds(gfx::Rect(area.x+6*uiScale,area.y+6*uiScale,picker->bounds().w,picker->bounds().h));
  const auto pixels=currentDocument().pixels();const auto history=currentDocument().historySize();const auto secondary=currentDocument().palette().secondary;
  runShortcutCommand("tool.pencil");picker->testSampling();if(!colorEditorSampling_||colorEditorSamplingTarget_!=picker||!currentTools().eyedropperTool)throw std::runtime_error("Lua sampler not connected to editor");
  ui::KeyMessage escape(ui::kKeyDownMessage,ui::kKeyEsc,ui::kKeyNoneModifier,0,0);picker->onProcessMessage(&escape);if(colorEditorSampling_||!picker->isVisible()||currentTools().eyedropperTool)throw std::runtime_error("Lua sample Escape must retain popup and restore tool");
  for(const auto* tool:{"tool.move","tool.text","tool.rotate","tool.smooth","tool.airbrush","tool.liquify","tool.magicEraser"}){runShortcutCommand(tool);const auto original=currentTools();picker->testSampling();if(currentTools().moveTool||currentTools().textTool||currentTools().rotateTool||currentTools().smoothTool||currentTools().airbrushTool||currentTools().liquifyTool||currentTools().magicEraserTool)throw std::runtime_error("Sampling retained conflicting tool");picker->finishSampling();if(currentTools().moveTool!=original.moveTool||currentTools().textTool!=original.textTool||currentTools().rotateTool!=original.rotateTool||currentTools().smoothTool!=original.smoothTool||currentTools().airbrushTool!=original.airbrushTool||currentTools().liquifyTool!=original.liquifyTool||currentTools().magicEraserTool!=original.magicEraserTool)throw std::runtime_error("Sampling did not restore original advanced tool");}runShortcutCommand("tool.pencil");
  picker->testSampling();runShortcutCommand("tool.eraser");if(picker->sampling()||colorEditorSampling_||!currentTools().eraser)throw std::runtime_error("Lua sampler did not follow tool change");runShortcutCommand("tool.pencil");
  std::optional<gfx::Point> point;const auto viewport=canvasViewport();for(int y=viewport.y+1;y<viewport.y2()&&!point;y+=std::max(1,viewport.h/20))for(int x=viewport.x+1;x<viewport.x2();x+=std::max(1,viewport.w/20)){gfx::Point at(x,y);if(!picker->bounds().contains(at)&&!dialog->bounds().contains(at)&&canvasDocumentContains(at)){point=at;break;}}
  if(!point)throw std::runtime_error("Lua sample fixture needs visible canvas");const auto pixel=transformCanvasPoint(*point);const auto expected=sampleEyedropper(currentDocument(),int(std::floor(pixel.x)),int(std::floor(pixel.y)),eyedropperSource_);
  picker->testSampling();ui::MouseMessage down(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,*point);down.setDisplay(display());down.setFromFilter(true);if(!picker->onProcessMessage(&down))throw std::runtime_error("Lua sample press leaked to restored drawing tool");
  if(!dialog->busyForCheck()||picker->sampling()||colorEditorSampling_||eyedropperGesture_.active()||picker->hasCapture()||picker->color()!=expected)throw std::runtime_error("Lua sample did not commit/cancel capture on callback busy");
  waitColor();if(!picker->isVisible()||dialog->busyForCheck()||picker->color()!=expected)throw std::runtime_error("Lua sample model replacement lost popup/color");auto returned=JsonArray::Parse(winrt::to_hstring(scripts_->client.session()->dialogsJson)).GetObjectAt(0);bool once=false;for(auto v:returned.GetNamedArray(L"controls")){auto c=v.GetObject();if(c.GetNamedString(L"id")==L"count")once=c.GetNamedString(L"text")==L"1";}if(!once)throw std::runtime_error("Lua sample onchange not delivered exactly once");
  // Sampling the same accepted color starts a drag without a Lua callback.
  picker->testSampling();picker->onProcessMessage(&down);if(!eyedropperGesture_.active()||dialog->busyForCheck())throw std::runtime_error("Unchanged Lua sample must keep captured drag");ui::MouseMessage up(ui::kMouseUpMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,picker->bounds().center());up.setDisplay(display());up.setFromFilter(true);picker->onProcessMessage(&up);if(colorEditorSampling_||eyedropperGesture_.active()||picker->hasCapture())throw std::runtime_error("Lua sample release over popup leaked capture");
  picker->testSampling();const auto sourceDocument=activeDocument_;bindProjectDocument(std::make_shared<Document>(3,1));refresh();if(colorEditorSampling_||picker->sampling())throw std::runtime_error("Lua sampler survived document switch");bindProjectDocument(sourceDocument);refresh();runShortcutCommand("tool.pencil");
  picker->testSampling();if(dialog->openColorForCheck("color")!=picker||picker->sampling()||colorEditorSampling_)throw std::runtime_error("Lua picker reopen retained old sampling owner");
  picker->testSampling();dialog->setBusy(true);if(colorEditorSampling_||picker->sampling())throw std::runtime_error("Busy Lua dialog retained sampling");dialog->setBusy(false);
  picker->testSampling();picker->closeWindow(nullptr);if(colorEditorSampling_||currentTools().eyedropperTool)throw std::runtime_error("Lua picker close retained sampling");picker=dialog->openColorForCheck("color");picker->testSampling();dialog->closeFromHost();if(colorEditorSampling_||picker->isVisible()||picker->hasCapture())throw std::runtime_error("Lua parent close retained sampling popup");
  if(currentDocument().pixels()!=pixels||currentDocument().historySize()!=history||currentDocument().palette().primary!=expected||currentDocument().palette().secondary!=secondary)throw std::runtime_error("Lua color sample did not preserve artwork/history or publish foreground");dialog->clickForCheck("done");waitColor();
 }
 // Production dialog callbacks must repaint deferred overlays without pixel/history changes.
 for(int side:{5,257}){
  replaceDocumentForSmoke(std::move(*std::make_unique<Document>(side,side)));currentDocument().beginStroke({0,0},0xff123456);currentDocument().commitStroke();currentDocument().clearHistory();refresh();
  std::ofstream(root/"scripts/transform-dialog.lua")<<"app.transaction(function() mse.selection.set{x=0,y=0,width=1,height=1}; mse.selection.transform{dx=1} end); local d=Dialog('Transform'); d:button{id='move',text='Move',onclick=function() mse.selection.transform{dx=1} end}; d:button{id='finish',text='Finish',onclick=function() d:close() end}; d:button{id='fail',text='Fail',onclick=function() app.transaction(function() mse.selection.transform{dx=1}; mse.palette.update(999,{name='bad'}) end) end}; d:show{wait=false}";
  auto pumpTransform=[&]{const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(10);do{pumpScripts();std::this_thread::yield();}while((!scripts_->queued.empty()||scripts_->client.running())&&std::chrono::steady_clock::now()<until);if(scripts_->client.running()||!scripts_->client.error().empty())throw std::runtime_error("Formal transform callback failed");};
  runScript("transform-dialog.lua");pumpTransform();if(!currentDocument().floating()||!currentDocument().selection()||currentDocument().selection()->x!=1||!scripts_->client.session())throw std::runtime_error("Formal transform initial state missing");
  const auto dialog=winrt::to_string(JsonArray::Parse(winrt::to_hstring(scripts_->client.session()->dialogsJson)).GetObjectAt(0).GetNamedString(L"id"));const auto contentBefore=currentDocument().contentRevision(),historyBefore=currentDocument().historyRevision(),refreshBefore=panelFullRefreshes_;
  scripts_->host->window(dialog)->clickForCheck("move");pumpTransform();if(currentDocument().selection()->x!=2||!currentDocument().floating()||panelFullRefreshes_==refreshBefore)throw std::runtime_error("Formal transform callback did not refresh");if(side==257&&(currentDocument().contentRevision()!=contentBefore||currentDocument().historyRevision()!=historyBefore))throw std::runtime_error("Deferred transform callback changed content/history");
  scripts_->host->window(dialog)->clickForCheck("finish");pumpTransform();if(scripts_->client.session()||scripts_->host->windowCount()||!currentDocument().floating())throw std::runtime_error("Formal transform close lost pending selection");currentDocument().commitFloatingPaste();if(currentDocument().pixels()[2]!=0xff123456||currentDocument().pixels()[0])throw std::runtime_error("Formal transform commit wrong");currentDocument().undo();if(currentDocument().pixels()[0]!=0xff123456||currentDocument().pixels()[2])throw std::runtime_error("Formal transform undo wrong");currentDocument().redo();if(currentDocument().pixels()[2]!=0xff123456)throw std::runtime_error("Formal transform redo wrong");
  replaceDocumentForSmoke(std::move(*std::make_unique<Document>(side,side)));currentDocument().beginStroke({0,0},0xff123456);currentDocument().commitStroke();currentDocument().clearHistory();runScript("transform-dialog.lua");pumpTransform();const auto failedDialog=winrt::to_string(JsonArray::Parse(winrt::to_hstring(scripts_->client.session()->dialogsJson)).GetObjectAt(0).GetNamedString(L"id"));const auto failHistory=currentDocument().historyPosition();scripts_->host->window(failedDialog)->clickForCheck("fail");const auto failureUntil=std::chrono::steady_clock::now()+std::chrono::seconds(10);do{pumpScripts();std::this_thread::yield();}while(scripts_->client.running()&&std::chrono::steady_clock::now()<failureUntil);if(scripts_->client.running()||scripts_->client.error().empty()||scripts_->client.session()||scripts_->host->windowCount()||!scripts_->host->hasReport()||!currentDocument().floating()||currentDocument().selection()->x!=1||currentDocument().historyPosition()!=failHistory)throw std::runtime_error("Formal transform failure cleanup/rollback wrong");currentDocument().cancelFloatingPaste();if(currentDocument().pixels()[0]!=0xff123456)throw std::runtime_error("Formal transform failure cancel wrong");if(!escapeScript())throw std::runtime_error("Formal transform failure report Escape refused");pumpScripts();
 }
 // Fresh invocations must retain the existing floating transaction through async discovery.
 std::ofstream(root/"scripts/continue-floating.lua")<<"assert(mse.isSupported('selection.transform')); assert(mse.capabilities.selection.status=='stable'); mse.selection.transform{dx=1}";
 std::ofstream(root/"scripts/fail-floating.lua")<<"app.transaction(function() mse.selection.transform{dx=1}; mse.palette.update(999,{name='bad'}) end)";
 for(int side:{5,257})for(bool fail:{false,true}){
  replaceDocumentForSmoke(std::move(*std::make_unique<Document>(side,side)));currentDocument().beginStroke({0,0},0xff123456);currentDocument().commitStroke();currentDocument().clearHistory();currentDocument().previewSelection(SelectionMask{0,0,1,1,{}});if(!currentDocument().nudgeSelectionContent(1,0)||!currentDocument().floating())throw std::runtime_error("Fresh script floating setup failed");refresh();
  const auto launchHistory=currentDocument().historyRevision(),launchContent=currentDocument().contentRevision(),launchOverlay=currentDocument().floatingOverlayRevision();const auto launchPosition=currentDocument().historyPosition();
  std::promise<PatternBrushListing> wait;scripts_->brushes=wait.get_future();runScript(fail?"fail-floating.lua":"continue-floating.lua");
  if(scripts_->queued.empty()||!currentDocument().floating()||currentDocument().selection()->x!=1||currentDocument().historyRevision()!=launchHistory||currentDocument().contentRevision()!=launchContent||currentDocument().floatingOverlayRevision()!=launchOverlay)throw std::runtime_error("Fresh script launch committed floating state");
  pumpScripts();if(scripts_->queued.empty()||!currentDocument().floating()||currentDocument().historyPosition()!=launchPosition)throw std::runtime_error("Brush wait lost floating state");wait.set_value(PatternBrushListing{});
  const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(10);do{pumpScripts();std::this_thread::yield();}while((!scripts_->queued.empty()||scripts_->client.running())&&std::chrono::steady_clock::now()<until);
  if(!scripts_->queued.empty()||scripts_->client.running()||!currentDocument().floating()||!currentDocument().selection()||currentDocument().selection()->x!=(fail?1:2)||scripts_->client.session()||scripts_->host->windowCount())throw std::runtime_error("Fresh script floating completion wrong");
  if(fail){if(scripts_->client.error().empty()||!scripts_->host->hasReport()||currentDocument().historyPosition()!=launchPosition)throw std::runtime_error("Fresh script failure changed history or lost report");currentDocument().cancelFloatingPaste();if(currentDocument().pixels()[0]!=0xff123456||currentDocument().pixels()[1]||currentDocument().pixels()[2])throw std::runtime_error("Fresh script failure cancel lost source");if(!escapeScript())throw std::runtime_error("Fresh script failure report Escape refused");pumpScripts();}
  else{if(!scripts_->client.error().empty())throw std::runtime_error("Fresh script transform failed");if(side==257&&(currentDocument().contentRevision()!=launchContent||currentDocument().historyRevision()!=launchHistory))throw std::runtime_error("Fresh deferred script materialized floating state");currentDocument().commitFloatingPaste();if(currentDocument().pixels()[0]||currentDocument().pixels()[2]!=0xff123456)throw std::runtime_error("Fresh script commit lost source");currentDocument().undo();if(currentDocument().pixels()[0]!=0xff123456||currentDocument().pixels()[2])throw std::runtime_error("Fresh script undo split floating transaction");currentDocument().redo();if(currentDocument().pixels()[0]||currentDocument().pixels()[2]!=0xff123456)throw std::runtime_error("Fresh script redo wrong");}
 }
 // Formal save aliases must wait for the existing async save and preserve MSE order.
 {const auto picker=chooseSaveFile_;const auto savedPath=currentPath();const auto preferences=runtimePreferences_;const auto async=asyncSaveForSmoke_;const auto decision=asepriteSaveDecisionForSmoke_;struct Restore{std::function<void()> run;~Restore(){run();}} restore{[&]{chooseSaveFile_=picker;currentPath()=savedPath;runtimePreferences_=preferences;asyncSaveForSmoke_=async;asepriteSaveDecisionForSmoke_=decision;}};asyncSaveForSmoke_=true;runtimePreferences_.set("files.saveOriginalFormat","true");asepriteSaveDecisionForSmoke_=[](bool,const auto&){return 2;};
  auto runSave=[&](const std::string& source){std::ofstream(root/"scripts/save-entry.lua")<<source;runScript("save-entry.lua");const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(20);do{pumpScripts();std::this_thread::yield();}while((!scripts_->queued.empty()||scripts_->client.running())&&std::chrono::steady_clock::now()<until);if(!scripts_->queued.empty()||scripts_->client.running()||!scripts_->client.error().empty())throw std::runtime_error("Formal script save failed: "+scripts_->client.error());};
  replaceDocumentForSmoke(std::move(*std::make_unique<Document>(3,1)));currentPath().clear();refresh();const auto path=root/"script-saved.moonsprite";chooseSaveFile_=[&](OPENFILENAMEW* chooser){auto text=path.wstring();std::copy(text.begin(),text.end(),chooser->lpstrFile);chooser->lpstrFile[text.size()]=0;chooser->nFilterIndex=1;return true;};
  runSave("app.transaction(function() app.activeImage:drawPixel(0,0,0xff123456); mse.document.save(); mse.palette.create{r=3,g=4,b=5} end)");auto read=[&](const auto& path){std::ifstream file(path,std::ios::binary);auto bytes=std::make_shared<project::Bytes>();bytes->assign(std::istreambuf_iterator<char>(file),{});return bytes;};auto opened=project::createEditableDocument(project::prepareEditableImport(project::readProjectManifest(read(path))));if(opened.pixels()[0]!=0xff123456||opened.palette().entries.size()+1!=currentDocument().palette().entries.size()||!currentDocument().dirty()||pending_!=Pending::None)throw std::runtime_error("Formal save did not wait before next operation");currentDocument().undo();if(currentDocument().pixels()[0]||currentDocument().palette().entries.size()!=opened.palette().entries.size())throw std::runtime_error("Formal saved script undo wrong");currentDocument().redo();
  runSave("mse.io.save()");if(currentDocument().dirty()||project::createEditableDocument(project::prepareEditableImport(project::readProjectManifest(read(path)))).palette().entries.size()!=currentDocument().palette().entries.size())throw std::runtime_error("Formal io save alias failed");
  JsonObject options;options.Insert(L"directory",JsonValue::CreateStringValue(root.wstring()));const auto encodedDirectory=winrt::to_string(options.GetNamedValue(L"directory").Stringify());
  runSave("mse.document.save{saveAs=true,options={name='scaled.png',format='png',scalePercent=200,directory="+encodedDirectory+"}}");auto png=openRasterImage(root/"scaled.png");if(png.width()!=6||png.height()!=2||currentDocument().width()!=3||currentDocument().height()!=1)throw std::runtime_error("Formal script save options scaling wrong");
  for(bool image:{false,true}){
   replaceDocumentForSmoke(std::move(*std::make_unique<Document>(3,1)));currentPath().clear();currentDocument().markSaved();refresh();const auto failurePath=root/(image?"saved-before-error.png":"saved-before-error.moonsprite");
   chooseSaveFile_=[&](OPENFILENAMEW* chooser){auto text=failurePath.wstring();std::copy(text.begin(),text.end(),chooser->lpstrFile);chooser->lpstrFile[text.size()]=0;chooser->nFilterIndex=image?4:1;return true;};
   std::ofstream(root/"scripts/save-entry.lua")<<"app.transaction(function() app.activeImage:drawPixel(2,0,0xffabcdef); mse.document.save{saveAs=true,options={format='"<<(image?"png":"moonsprite")<<"'}}; mse.palette.update(999,{name='bad'}) end)";
   runScript("save-entry.lua");const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(20);do{pumpScripts();std::this_thread::yield();}while((!scripts_->queued.empty()||scripts_->client.running())&&std::chrono::steady_clock::now()<until);
   if(scripts_->client.running()||!scripts_->queued.empty()||scripts_->client.error().empty()||currentDocument().pixels()[2]||currentDocument().dirty()||currentDocument().historyPosition()!=0)throw std::runtime_error("Formal save failure did not restore batch baseline");
   if(image){if(currentPath()!=failurePath||currentDocument().name()!=failurePath.filename().u32string()||openRasterImage(failurePath).pixels()[2]!=0xffabcdef)throw std::runtime_error("Formal image save failure lost persisted metadata");}
   else{auto persisted=project::createEditableDocument(project::prepareEditableImport(project::readProjectManifest(read(failurePath))));if(currentPath()!=failurePath||currentDocument().projectId().empty()||currentDocument().projectId()!=persisted.projectId()||!currentDocument().sourceArchive()||persisted.pixels()[2]!=0xffabcdef)throw std::runtime_error("Formal native save failure lost persisted identity");}
   if(!escapeScript())throw std::runtime_error("Formal save failure report Escape refused");pumpScripts();
   runSave("app.activeImage:drawPixel(1,0,0xff112233); mse.document.save()");if(currentDocument().dirty()||currentDocument().pixels()[1]!=0xff112233)throw std::runtime_error("Formal save failed to recover after rollback");
  }
  chooseSaveFile_=[](OPENFILENAMEW*){return false;};const auto revision=currentDocument().revision();runSave("mse.io.save{saveAs=true}; mse.palette.create{r=7,g=8,b=9}");if(currentDocument().revision()==revision||pending_!=Pending::None)throw std::runtime_error("Formal save cancellation stopped later operation");
 }
 // Full export host uses the production chooser, snapshot, worker and encoders.
 {const auto picker=chooseExportFile_;const auto originalPath=currentPath();const auto previousMemory=exportMemoryPathOverride_;struct Restore{std::function<void()> run;~Restore(){run();}} restore{[&]{chooseExportFile_=picker;currentPath()=originalPath;exportMemoryPathOverride_=previousMemory;}};
  // Unique fixture destinations avoid prompting over earlier test-owned exports.
  const auto directory=root/("exports-"+std::to_string(GetTickCount64()));std::filesystem::create_directories(directory);exportMemoryPathOverride_=directory/"settings.txt";
  JsonObject value;value.Insert(L"directory",JsonValue::CreateStringValue(directory.wstring()));const auto encodedDirectory=winrt::to_string(value.GetNamedValue(L"directory").Stringify());
  auto run=[&](const std::string& source,bool fail=false){std::ofstream(root/"scripts/export-entry.lua")<<"assert(mse.isSupported('io.export') and mse.capabilities.io.status=='stable'); "<<source;runScript("export-entry.lua");const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(30);do{pumpScripts();std::this_thread::yield();}while((!scripts_->queued.empty()||scripts_->client.running())&&std::chrono::steady_clock::now()<until);if(!scripts_->queued.empty()||scripts_->client.running()||scripts_->client.error().empty()==fail)throw std::runtime_error("Formal script export failed: "+scripts_->client.error());if(fail){if(!escapeScript())throw std::runtime_error("Export error report Escape refused");pumpScripts();}};
  auto bytes=[&](const auto& path){std::ifstream input(path,std::ios::binary);return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(input),{});};
  replaceDocumentForSmoke(std::move(*std::make_unique<Document>(3,2)));currentPath().clear();refresh();
  for(const std::string format:{"png-rgba","png-auto","bmp","ico","svg","jpeg","gif","webp","psd","ase","aseprite","moonsprite"}){
   const auto extension=format=="png-rgba"||format=="png-auto"?"png":format=="jpeg"?"jpg":format;
   const auto name="format-"+format;const auto output=directory/(name+"."+extension);const auto identity=currentDocument().identity();const auto projectId=currentDocument().projectId();const auto archive=currentDocument().sourceArchive();const auto source=currentDocument().sourceFilePath();const auto savedName=currentDocument().name();
   run("app.transaction(function() app.activeImage:drawPixel(0,0,0xff123456); mse.io.export{format='"+format+"',name='"+name+"',directory="+encodedDirectory+",scalePercent=200}; mse.palette.create{r=1,g=2,b=3} end)");
   if(!std::filesystem::is_regular_file(output)||currentDocument().identity()!=identity||currentDocument().projectId()!=projectId||currentDocument().sourceArchive()!=archive||currentDocument().sourceFilePath()!=source||currentDocument().name()!=savedName||!currentPath().empty()||!currentDocument().dirty()||pending_!=Pending::None)throw std::runtime_error("Export mutated persistence state or omitted file: "+format);
   auto memory=readExportMemory();if(memory.empty()||memory.front().filename!=output.filename().u8string()||std::filesystem::u8path(memory.front().directory)!=directory)throw std::runtime_error("Script export memory missing: "+format);
   openDocumentExport();if(exportDirectory_!=directory||exportFilename_->text()!=output.filename().u8string()||exportExtension()!=output.extension().wstring()||(format=="moonsprite"?exportOptions_.scalePercent!=100:format=="gif"||format=="webp"?gifOptions_.scalePercent!=200:exportOptions_.scalePercent!=200))throw std::runtime_error("Script export memory restoration wrong: "+format);resolve(false);
   if(format=="png-rgba"||format=="png-auto"||format=="bmp"||format=="jpeg"||format=="webp"){auto image=std::make_unique<Document>(openRasterImage(output));if(image->width()!=6||image->height()!=4)throw std::runtime_error("Export format scale wrong: "+format);}
   if(format=="ico"){auto data=bytes(output);if(data.size()<22||data[2]!=1||data[4]!=1||data[6]!=6||data[7]!=4)throw std::runtime_error("Export ICO dimensions wrong");}
   if(format=="gif"){auto image=std::make_unique<Document>(openGifAnimation(output));if(image->width()!=6||image->height()!=4)throw std::runtime_error("Export GIF scale wrong");}
   if(format=="psd"){auto image=std::make_unique<Document>(openPsd(output));if(image->width()!=6||image->height()!=4)throw std::runtime_error("Export PSD scale wrong");}
   if(format=="ase"||format=="aseprite"){auto image=std::make_unique<Document>(openAseprite(output));if(image->width()!=6||image->height()!=4)throw std::runtime_error("Export ASE scale wrong");}
   if(format=="moonsprite"){auto file=std::make_shared<project::Bytes>(bytes(output));auto image=std::make_unique<Document>(project::createEditableDocument(project::prepareEditableImport(project::readProjectManifest(file))));if(image->width()!=3||image->height()!=2||image->palette().entries.size()+1!=currentDocument().palette().entries.size())throw std::runtime_error("Native export changed dimensions or operation order");}
  }
  // Production chooser path is used when no directory is supplied.
  const auto chosen=directory/"chosen-output";chooseExportFile_=[&](OPENFILENAMEW* chooser){auto text=chosen.wstring();std::copy(text.begin(),text.end(),chooser->lpstrFile);chooser->lpstrFile[text.size()]=0;return true;};run("mse.io.export{format='png-rgba'}");if(!std::filesystem::is_regular_file(directory/"chosen-output.png"))throw std::runtime_error("Export chooser did not normalize extension");
  // Selection mask and transformed prefix, subsequent failure leaves export on disk.
  replaceDocumentForSmoke(std::move(*std::make_unique<Document>(3,1)));refresh();run("app.transaction(function() app.activeImage:drawPixel(0,0,0xffabcdef); mse.selection.set{x=0,y=0,width=2,height=1,mask={1,0}}; mse.selection.transform{dx=1}; mse.io.export{format='png-rgba',target='selection',name='masked-prefix',directory="+encodedDirectory+"}; mse.palette.update(999,{name='bad'}) end)",true);
  auto masked=std::make_unique<Document>(openRasterImage(directory/"masked-prefix.png"));if(masked->width()!=2||masked->height()!=1||masked->pixels()[0]!=0xffabcdef||masked->pixels()[1]||currentDocument().pixels()[0]||currentDocument().historyPosition()!=0||currentDocument().selection())throw std::runtime_error("Export mask/prefix/rollback wrong "+std::to_string(masked->width())+"x"+std::to_string(masked->height())+" p="+std::to_string(masked->pixels()[0])+","+std::to_string(masked->pixels().back())+" live="+std::to_string(currentDocument().pixels()[0])+" history="+std::to_string(currentDocument().historyPosition())+" selection="+std::to_string(bool(currentDocument().selection())));
  // Layers, invalid requested layer fallback, slices and directed frame range.
  replaceDocumentForSmoke(std::move(*std::make_unique<Document>(3,2)));currentDocument().beginStroke({0,0},0xff123456);currentDocument().commitStroke();const auto bottom=currentDocument().layer().id;currentDocument().addLayer();currentDocument().beginStroke({2,1},0xffabcdef);currentDocument().commitStroke();currentDocument().createSlices({{0,0,1,1}});refresh();
  run("mse.io.export{format='png-rgba',target='layer',layerId='missing',name='layers',directory="+encodedDirectory+"}");std::size_t layerFiles=0;for(const auto& entry:std::filesystem::directory_iterator(directory))if(entry.path().filename().u8string().rfind("layers-",0)==0)++layerFiles;if(layerFiles!=2)throw std::runtime_error("Export layer fallback omitted layers");
  run("mse.io.export{format='png-rgba',target='slices',directory="+encodedDirectory+"}");bool sliceFile=false;for(const auto& entry:std::filesystem::directory_iterator(directory))if(entry.path().filename().u8string().rfind("layers-",0)!=0&&entry.path().extension()==L".png"){auto image=std::make_unique<Document>(openRasterImage(entry.path()));sliceFile|=image->width()==1&&image->height()==1;}if(!sliceFile)throw std::runtime_error("Export slice output missing");
  openDocumentExport();if(!exportSlices_||exportDirectory_!=directory)throw std::runtime_error("Slice export memory lost target/directory");resolve(false);
  replaceDocumentForSmoke(std::move(*std::make_unique<Document>(3,1)));currentDocument().beginStroke({0,0},0xff112233);currentDocument().commitStroke();currentDocument().addFrame(true);currentDocument().beginStroke({0,0},0xff445566);currentDocument().commitStroke();currentDocument().addFrame(true);currentDocument().beginStroke({0,0},0xff778899);currentDocument().commitStroke();refresh();
  run("mse.io.export{format='png-rgba',target='frames',name='sequence',directory="+encodedDirectory+",gifFrameRange='range',gifFrameStart=2,gifFrameEnd=3,gifDirection='reverse'}");if(openRasterImage(directory/"sequence-001.png").pixels()[0]!=0xff778899||openRasterImage(directory/"sequence-002.png").pixels()[0]!=0xff445566)throw std::runtime_error("Export sequence order/range wrong");
  run("mse.io.export{format='webp',target='frames',name='frames-webp',directory="+encodedDirectory+"}");if(!std::filesystem::is_regular_file(directory/"frames-webp.webp"))throw std::runtime_error("WebP frames document fallback missing");
  // Directed GIF range and static crop use the same production option decoding.
  run("mse.io.export{format='gif',name='reverse-range',directory="+encodedDirectory+",gifFrameRange='range',gifFrameStart=2,gifFrameEnd=3,gifDirection='reverse'}");auto directed=std::make_unique<Document>(openGifAnimation(directory/"reverse-range.gif"));if(directed->timeline().state().frames.size()!=2||directed->pixels()[0]!=0xff778899)throw std::runtime_error("Export GIF directed range wrong");
  replaceDocumentForSmoke(std::move(*std::make_unique<Document>(5,4)));currentDocument().beginStroke({2,1},0xff123456);currentDocument().commitStroke();refresh();run("mse.io.export{format='png-rgba',name='trimmed',directory="+encodedDirectory+",trimMode='individual',scalePercent=200}");auto trimmed=std::make_unique<Document>(openRasterImage(directory/"trimmed.png"));if(trimmed->width()!=2||trimmed->height()!=2||trimmed->pixels()[0]!=0xff123456)throw std::runtime_error("Export trim/scale wrong");
  // Cancel while bounded capture/worker is active; later MSE must still run.
  replaceDocumentForSmoke(std::move(*std::make_unique<Document>(257,257)));refresh();bool canceled=false;ui::Timer cancelExport(1,this);cancelExport.Tick.connect([&]{if(scriptExporting_){canceled=true;cancelExport.stop();resolve(false);}});cancelExport.start();run("mse.io.export{format='png-rgba',name='canceled',directory="+encodedDirectory+"}; mse.palette.create{r=22,g=33,b=44}");cancelExport.stop();if(!canceled||pending_!=Pending::None||currentDocument().palette().entries.back().color!=0xff2c2116)throw std::runtime_error("Export active cancellation did not continue");
  chooseExportFile_=[](OPENFILENAMEW*){return false;};auto count=currentDocument().palette().entries.size();run("mse.io.export{}; mse.palette.create{r=9,g=8,b=7}");if(currentDocument().palette().entries.size()!=count+1||pending_!=Pending::None)throw std::runtime_error("Export cancellation stopped script");
  count=currentDocument().palette().entries.size();run("mse.io.export{format='moonsprite',target='selection',directory="+encodedDirectory+"}; mse.palette.create{r=6,g=5,b=4}");if(currentDocument().palette().entries.size()!=count+1)throw std::runtime_error("Export workspace failure aborted script");
 }
 replaceDocumentForSmoke(std::move(*std::make_unique<Document>(3,1)));refresh();
 // Production menu receives completed discovery without a second open.
 auto menuHas=[&](const std::string& id){for(auto child:scriptsMenu_->children())if(child->id()==id)return true;return false;};
 auto awaitMenu=[&]{const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(10);while(scripts_->client.loading()&&std::chrono::steady_clock::now()<until){pumpScripts();std::this_thread::yield();}if(scripts_->client.loading())throw std::runtime_error("Menu discovery timeout");};
 awaitMenu();std::ofstream(root/"scripts/live-menu.lua")<<"return 1";updateScriptsMenu();for(int n=0;n<20;++n)scripts_->client.refresh();awaitMenu();if(!menuHas("live-menu.lua"))throw std::runtime_error("Completed scan did not publish menu addition");
 // Keep the real top-menu popup open while the next publication adds an item.
 auto* menuOwner=scriptsMenu_->getOwnerMenuItem();if(!menuOwner)throw std::runtime_error("Script menu owner missing");
 if(auto parentMenu=dynamic_cast<ui::Menu*>(menuOwner->parent());parentMenu&&parentMenu->getOwnerMenuItem()){auto top=parentMenu->getOwnerMenuItem();top->openSubmenu();ui::MessageLoop loop(ui::Manager::getDefault());const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(5);while(!top->hasSubmenuOpened()&&std::chrono::steady_clock::now()<until)loop.pumpMessages();}
 menuOwner->openSubmenu();
 {ui::MessageLoop loop(ui::Manager::getDefault());const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(5);while(!menuOwner->hasSubmenuOpened()&&std::chrono::steady_clock::now()<until)loop.pumpMessages();}
 if(!menuOwner->hasSubmenuOpened())throw std::runtime_error("Script menu popup did not open");
 auto stableRow=scriptsMenu_->children().front();scriptsMenu_->OpenPopup();awaitMenu();if(!menuOwner->hasSubmenuOpened()||scriptsMenu_->children().front()!=stableRow)throw std::runtime_error("Hover script refresh destroyed or dismissed unchanged popup");
 std::ofstream(root/"scripts/live-popup.lua")<<"return 2";scriptsMenu_->OpenPopup();awaitMenu();auto* added=scriptsMenu_->findItemById("live-popup.lua");if(!added||added->bounds().isEmpty()||!scriptsMenu_->bounds().contains(added->bounds()))throw std::runtime_error("Open popup did not lay out discovered item");
 menuOwner->getSubmenuContainer()->cancelMenuLoop();{ui::MessageLoop loop(ui::Manager::getDefault());const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(5);while(menuOwner->hasSubmenuOpened()&&std::chrono::steady_clock::now()<until)loop.pumpMessages();}if(menuOwner->hasSubmenuOpened())throw std::runtime_error("Script menu popup did not close");
 scripts_->runtime.remove("live-popup.lua").get();
 scripts_->runtime.remove("live-menu.lua").get();updateScriptsMenu();awaitMenu();if(menuHas("live-menu.lua"))throw std::runtime_error("Completed scan did not publish menu deletion");
 const auto stableRevision=scripts_->client.listingRevision();for(int n=0;n<20;++n)pumpScripts();if(scripts_->client.loading()||scripts_->client.listingRevision()!=stableRevision)throw std::runtime_error("Menu publication started a refresh loop");
 std::ofstream(root/"menu-discovery-passed.txt")<<"add/remove/open-popup/coalesced-refresh/idle passed";
 smokeScriptWorkspace(root);
 // A slow brush listing must not prevent list reception or native report pumping.
 std::promise<PatternBrushListing> delayed;auto ready=delayed.get_future();scripts_->brushes=std::move(ready);scripts_->client.refresh();const auto listEnd=std::chrono::steady_clock::now()+std::chrono::seconds(5);while(scripts_->client.loading()&&std::chrono::steady_clock::now()<listEnd){pumpScripts();std::this_thread::yield();}if(scripts_->client.loading())throw std::runtime_error("Brush loading blocked script discovery");
 runScript("entry.lua");if(scripts_->queued.empty())throw std::runtime_error("Delayed run was not queued");auto oldIdentity=currentDocument().identity();replaceDocumentForSmoke(std::move(*std::make_unique<Document>(3,1)));delayed.set_value(PatternBrushListing{});while(!scripts_->queued.empty()&&std::chrono::steady_clock::now()<listEnd){pumpScripts();std::this_thread::yield();}if(!scripts_->queued.empty()||scripts_->client.running()||currentDocument().identity()==oldIdentity||currentDocument().pixels()[1])throw std::runtime_error("Queued run changed new document");
 // Layer/frame changes during deferred discovery cancel the queued original target.
 auto cancelAfterSwitch=[&](bool layer){replaceDocumentForSmoke(std::move(*std::make_unique<Document>(3,1)));const auto originalLayer=currentDocument().layer().id;currentDocument().addLayer();currentDocument().addFrame();const auto originalFrame=currentDocument().timeline().state().frames.front().id;std::promise<PatternBrushListing> wait;scripts_->brushes=wait.get_future();runScript("entry.lua");if(scripts_->queued.empty())throw std::runtime_error("Target-switch run was not queued");if(layer)currentDocument().selectLayer(originalLayer);else currentDocument().selectFrame(originalFrame);wait.set_value(PatternBrushListing{});pumpScripts();if(!scripts_->queued.empty()||scripts_->client.running())throw std::runtime_error("Queued run followed changed layer/frame");};
 cancelAfterSwitch(true);cancelAfterSwitch(false);
 // Selection alone does not publish a content/history revision; the Editor must still refresh.
 replaceDocumentForSmoke(std::move(*std::make_unique<Document>(3,1)));currentDocument().addLayer();const auto otherLayer=currentDocument().timeline().state().layers.back().id;const auto originalHistory=currentDocument().historyRevision();const auto originalContent=currentDocument().contentRevision();const auto refreshes=panelFullRefreshes_;
 std::ofstream(root/"scripts/select-layer.lua")<<"app.activeLayer=app.activeSprite.layers[1]";runScript("select-layer.lua");const auto selectionEnd=std::chrono::steady_clock::now()+std::chrono::seconds(10);while((!scripts_->queued.empty()||scripts_->client.running())&&std::chrono::steady_clock::now()<selectionEnd){pumpScripts();std::this_thread::yield();}if(currentDocument().layer().id!=otherLayer||currentDocument().historyRevision()!=originalHistory||currentDocument().contentRevision()!=originalContent||panelFullRefreshes_==refreshes)throw std::runtime_error("Layer-only script selection did not refresh without history");
 auto folder=menuItems_.at("openScriptFolder");for(int pass=0;pass<3;++pass){updateScriptsMenu();const auto rows=scriptsMenu_->children();if(std::count(rows.begin(),rows.end(),folder)!=1||menuItems_.at("openScriptFolder")!=folder)throw std::runtime_error("Script menu lost original folder command");}
 std::ofstream(root/"scripts/broken.lua")<<"error('entry-failure')";runScript("broken.lua");const auto failureEnd=std::chrono::steady_clock::now()+std::chrono::seconds(10);while((!scripts_->queued.empty()||scripts_->client.running())&&std::chrono::steady_clock::now()<failureEnd){pumpScripts();std::this_thread::yield();}if(scripts_->client.error().empty()||!scripts_->host->hasReport())throw std::runtime_error("Menu script error not shown");if(!escapeScript())throw std::runtime_error("Script report Escape refused");pumpScripts();if(scripts_->host->hasReport())throw std::runtime_error("Script report Escape retained report");
 std::ofstream(root/"scripts/recover.lua")<<"app.activeImage:drawPixel(0,0,0xff112233)";runScript("recover.lua");while((!scripts_->queued.empty()||scripts_->client.running())&&std::chrono::steady_clock::now()<failureEnd){pumpScripts();std::this_thread::yield();}if(currentDocument().pixels()[0]!=0xff112233||!scripts_->client.error().empty())throw std::runtime_error("Menu script did not recover after failure");
 // Exercise the production host for every panel and all four dock destinations.
 const auto savedDocking=docking_;const auto savedVisible=columnVisibility();const auto panelHistory=currentDocument().historyPosition();const auto panelIdentity=currentDocument().identity();
 auto runPanelCheck=[&](const std::string& source){std::ofstream(root/"scripts/workspace-panels.lua")<<source;runScript("workspace-panels.lua");const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(10);while((!scripts_->queued.empty()||scripts_->client.running())&&std::chrono::steady_clock::now()<until){pumpScripts();std::this_thread::yield();}if(!scripts_->queued.empty()||scripts_->client.running()||!scripts_->client.error().empty())throw std::runtime_error("Formal workspace panel script failed: "+scripts_->client.error());};
 for(const auto& [name,index]:std::initializer_list<std::pair<const char*,int>>{{"color",1},{"palette",0},{"layers",2},{"history",8},{"preview",3},{"reference",9},{"tileset",11},{"brushes",12},{"tabletAssist",10}}){
  runPanelCheck(std::string("mse.workspace.hidePanel('")+name+"')");if(columnVisibility()[index])throw std::runtime_error("Script hide panel ignored");
  runPanelCheck(std::string("mse.workspace.showPanel('")+name+"')");if(!columnVisibility()[index])throw std::runtime_error("Script show panel ignored");
  for(const auto& [dock,expected]:std::initializer_list<std::pair<const char*,panels::Dock>>{{"left",panels::Dock::Left},{"right",panels::Dock::Right},{"bottom",panels::Dock::Bottom},{"floating",panels::Dock::Floating}}){runPanelCheck(std::string("mse.workspace.setPanel('")+name+"',{dock='"+dock+"',visible=true})");if(docking_.groups[docking_.groupOf(index)].dock!=expected)throw std::runtime_error("Script panel docking ignored");}
 }
 runPanelCheck("mse.workspace.showPanel('freeTileInstances')");if(freeTileInstancesOpen_)throw std::runtime_error("Empty raster instance panel bypassed existing availability");
 if(currentDocument().identity()!=panelIdentity||currentDocument().historyPosition()!=panelHistory||currentDocument().pixels()[0]!=0xff112233)throw std::runtime_error("Panel script edited document");
 palettePanelOpen_=savedVisible[0];colorPickerOpen_=savedVisible[1];layersPanelOpen_=savedVisible[2];previewPanelOpen_=savedVisible[3];historyPanelOpen_=savedVisible[8];referencePanelOpen_=savedVisible[9];tabletVisibility_.visible=savedVisible[10];tilesetPanelOpen_=savedVisible[11];brushLibraryPanelOpen_=savedVisible[12];docking_=savedDocking;
 // Styles share one document transaction and the native menu clipboard.
 const auto savedStyleClipboard=copiedLayerStyle_;const auto savedStyleClipboardValid=layerStyleClipboard_;const auto styleHistory=currentDocument().historyPosition();
 runPanelCheck("app.transaction(function() app.activeImage:drawPixel(1,0,0xff765432); mse.styles.apply{styles={colorOverlay={enabled=true,color={r=17,g=34,b=51,a=255}},shadow={enabled=true,offsetX=-3}}}; mse.styles.copy(); mse.styles.setEnabled{enabled=false} end)");
 if(currentDocument().historyPosition()!=styleHistory+1||!currentDocument().layer().layerStyles||currentDocument().layer().layerStyles->enabled||currentDocument().layer().layerStyles->color!=0xff332211||!layerStyleClipboard_||!copiedLayerStyle_||!copiedLayerStyle_->enabled)throw std::runtime_error("Formal script style transaction/clipboard failed");
 currentDocument().undo();if(currentDocument().layer().layerStyles||currentDocument().pixels()[1])throw std::runtime_error("Formal script style undo failed");currentDocument().redo();
 runPanelCheck("mse.styles.clear()");if(currentDocument().layer().layerStyles)throw std::runtime_error("Formal style clear ignored");
 if(!menuCommands_.invoke("pasteLayerStyles")||!currentDocument().layer().layerStyles||!currentDocument().layer().layerStyles->enabled)throw std::runtime_error("Native paste did not use script clipboard: active="+std::to_string(currentDocument().active())+" targets="+std::to_string(currentDocument().layerStyleTargets().size())+" valid="+std::to_string(layerStyleClipboard_)+" copied="+std::to_string(bool(copiedLayerStyle_))+" enabled="+std::to_string(copiedLayerStyle_&&copiedLayerStyle_->enabled)+" style="+std::to_string(bool(currentDocument().layer().layerStyles))+" group="+currentDocument().selectedGroupId().value_or("none"));
 if(!menuCommands_.invoke("copyLayerStyles"))throw std::runtime_error("Native copy style refused");runPanelCheck("mse.styles.clear(); mse.styles.paste()");if(!currentDocument().layer().layerStyles||currentDocument().layer().layerStyles->shadow.offsetX!=-3)throw std::runtime_error("Script paste did not use native clipboard");
 copiedLayerStyle_=savedStyleClipboard;layerStyleClipboard_=savedStyleClipboardValid;
 const auto propertyHistory=currentDocument().historyPosition();const auto propertyName=currentDocument().layer().name;const auto propertyPixel=currentDocument().pixels()[0];
 runPanelCheck("app.transaction(function() app.activeImage:drawPixel(0,0,0xffaabbcc); mse.layers.update{name='  Script properties  ',description=' raw ',opacity=128,blendMode='multiply',x=4,y=5,displayColor={r=1,g=2,b=3}} end)");
 if(currentDocument().historyPosition()!=propertyHistory+1||currentDocument().layer().name!=U"Script properties"||currentDocument().layer().description!=U" raw "||currentDocument().layer().opacity!=128./255.||currentDocument().activeSurfaceIfPresent()->offsetX!=4||currentDocument().pixels()[0]!=0xffaabbcc)throw std::runtime_error("Formal script layer properties failed");
 currentDocument().undo();if(currentDocument().layer().name!=propertyName||currentDocument().activeSurfaceIfPresent()->offsetX!=0||currentDocument().pixels()[0]!=propertyPixel)throw std::runtime_error("Formal script layer properties undo failed");currentDocument().redo();if(currentDocument().layer().name!=U"Script properties"||currentDocument().activeSurfaceIfPresent()->offsetY!=5)throw std::runtime_error("Formal script layer properties redo failed");currentDocument().undo();

 // Project brush removal uses the real script host and persists without history.
 ProjectBrushResource scriptBrush;scriptBrush.metadata.id="script-owned-brush";scriptBrush.metadata.name="Script brush";scriptBrush.metadata.width=scriptBrush.metadata.height=1;scriptBrush.metadata.dataFile="brushes/script-owned.gray";scriptBrush.brush.width=scriptBrush.brush.height=1;scriptBrush.brush.coverage={255};scriptBrush.brush.colors={0xff123456};currentDocument().setImportedProjectBrushes({scriptBrush});const auto brushHistory=currentDocument().historyPosition();
 runPanelCheck("mse.brushes.remove('script-owned-brush')");if(!currentDocument().projectBrushes().empty()||currentDocument().historyPosition()!=brushHistory||!project::readProjectManifest(project::encodeEditableProject(currentDocument()).bytes).customBrushes.empty())throw std::runtime_error("Formal script project brush removal failed");
 PatternBrushLibrary scriptLibrary(fillBrushLibraryDirectory());const auto localScriptBrush=scriptLibrary.save("script-owned-local",encodePatternBrushPng(scriptBrush.brush));const auto localBrushHistory=currentDocument().historyPosition();runPanelCheck("mse.brushes.remove('"+localScriptBrush.id+"')");if(std::filesystem::exists(std::filesystem::u8path(localScriptBrush.filePath))||currentDocument().historyPosition()!=localBrushHistory)throw std::runtime_error("Formal script local brush deletion failed");
 // Selection brush creation uses the operation-time raster and the formal host.
 currentDocument().previewSelection(SelectionMask{0,0,1,1,{}});const auto captureHistory=currentDocument().historyPosition();
 runPanelCheck("app.transaction(function() app.activeImage:drawPixel(0,0,0xff2468ac); mse.brushes.createFromSelection() end)");
 const auto capturedBrushId=currentTools().pencilImageBrushId;const auto captureListing=scriptLibrary.list();if(std::none_of(captureListing.brushes.begin(),captureListing.brushes.end(),[&](const auto& b){return b.id==capturedBrushId&&b.intrinsicSize&&b.sourceX==0&&b.sourceY==0;}))throw std::runtime_error("Formal captured brush metadata missing");
 if(currentDocument().selection()||!currentTools().pencilImageBrush||currentTools().pencilImageBrush->colors!=std::vector<Pixel>{0xff2468ac}||currentDocument().historyPosition()!=captureHistory+1||currentTools().selectionTool||currentTools().eraser)throw std::runtime_error("Formal selection brush capture failed");
 currentDocument().undo();currentDocument().redo();if(currentDocument().pixels()[0]!=0xff2468ac)throw std::runtime_error("Formal selection brush history failed");currentDocument().undo();scriptLibrary.remove(capturedBrushId);currentTools().pencilImageBrushId.clear();currentTools().pencilImageBrush.reset();currentDocument().previewSelection({});
 // Free source and instance mutations use the production async script host.
 const auto freeScriptRaster=currentDocument().layer().id,freeScriptFrame=currentDocument().frame().id;const auto freeHistory=currentDocument().historyPosition();
 runPanelCheck("app.transaction(function() mse.freeTiles.createLayer{name='Script free'}; mse.freeTiles.createSource{name='Script source'} end)");
 auto freeLayer=std::find_if(currentDocument().timeline().state().layers.begin(),currentDocument().timeline().state().layers.end(),[](const auto& l){return l.name==U"Script free";});if(freeLayer==currentDocument().timeline().state().layers.end()||freeLayer->freeTiles->sources.size()!=2||currentDocument().historyPosition()!=freeHistory+1)throw std::runtime_error("Formal free source creation failed");
 const auto freeLayerId=freeLayer->id,freeSourceId=freeLayer->freeTiles->sources.back().id;
 runPanelCheck("app.transaction(function() mse.freeTiles.edit{sourceId='"+freeSourceId+"',pixels={4279383126}}; mse.freeTiles.place{layerId='"+freeLayerId+"',sourceId='"+freeSourceId+"',x=1,y=0} end)");currentDocument().selectLayer(freeLayerId);if(currentDocument().pixels()[1]!=0xff123456||currentDocument().cel().freeTiles->instances.size()!=1)throw std::runtime_error("Formal free edit/place failed");const auto freeInstanceId=currentDocument().cel().freeTiles->instances.front().id;currentDocument().undo();currentDocument().selectLayer(freeLayerId);if(!currentDocument().cel().freeTiles->instances.empty())throw std::runtime_error("Formal free undo failed");currentDocument().redo();currentDocument().selectLayer(freeLayerId);if(currentDocument().cel().freeTiles->instances.front().id!=freeInstanceId||currentDocument().pixels()[1]!=0xff123456)throw std::runtime_error("Formal free redo failed");currentDocument().undo();currentDocument().undo();currentDocument().selectLayer(freeScriptRaster);currentDocument().selectFrame(freeScriptFrame);
 // Grid-tile script operations enter the same production host and history.
 const auto tileScriptRaster=currentDocument().layer().id;const auto tileScriptHistory=currentDocument().historyPosition();
 runPanelCheck("app.transaction(function() mse.tiles.createLayer{name='Script tiles',tileWidth=1,tileHeight=1}; mse.tiles.place{x=0,y=0} end)");
 auto scriptTile=std::find_if(currentDocument().timeline().state().layers.begin(),currentDocument().timeline().state().layers.end(),[](const auto& l){return l.name==U"Script tiles";});
 if(scriptTile==currentDocument().timeline().state().layers.end()||currentDocument().historyPosition()!=tileScriptHistory+1||!tilesetPanelOpen_)throw std::runtime_error("Formal grid script create/place failed");
 const auto scriptTileLayer=scriptTile->id,scriptSet=scriptTile->tilemapTilesetId;auto scriptSetIt=std::find_if(currentDocument().timeline().state().tilesets.begin(),currentDocument().timeline().state().tilesets.end(),[&](const auto& t){return t.id==scriptSet;});const auto scriptTileId=scriptSetIt->tileIds.front();
 currentDocument().selectLayer(tileScriptRaster);runPanelCheck("mse.tiles.edit{tilesetId='"+scriptSet+"',tileId='"+scriptTileId+"',pixels={4279383126}}");currentDocument().selectLayer(scriptTileLayer);if(currentDocument().pixels()[0]!=0xff123456)throw std::runtime_error("Formal grid source edit failed");
 currentDocument().undo();currentDocument().selectLayer(scriptTileLayer);if(currentDocument().pixels()[0])throw std::runtime_error("Formal grid source undo failed");currentDocument().redo();currentDocument().selectLayer(scriptTileLayer);if(currentDocument().pixels()[0]!=0xff123456)throw std::runtime_error("Formal grid source redo failed");currentDocument().undo();currentDocument().undo();currentDocument().selectLayer(tileScriptRaster);
 const auto structureCount=currentDocument().timeline().state().layers.size(),structureHistory=currentDocument().historyPosition();
 runPanelCheck("app.transaction(function() mse.layers.create{name='Script created'}; mse.layers.duplicate(); mse.layers.update{name='Script copied'} end)");
 if(currentDocument().timeline().state().layers.size()!=structureCount+2||currentDocument().historyPosition()!=structureHistory+1)throw std::runtime_error("Formal script layer structure failed");
 currentDocument().undo();if(currentDocument().timeline().state().layers.size()!=structureCount)throw std::runtime_error("Formal script structure undo failed");currentDocument().redo();if(currentDocument().timeline().state().layers.size()!=structureCount+2)throw std::runtime_error("Formal script structure redo failed");currentDocument().undo();

 runPanelCheck("mse.ui.notify{message='Native notification 🌙'}");if(status_!=U"Native notification 🌙")throw std::runtime_error("Formal script notification failed");
 runPanelCheck("mse.ui.notify{message=false,text='ignored'}");if(!status_.empty())throw std::runtime_error("Formal script empty notification failed");

 // Panel requests finish on the original tab before created documents are adopted.
 ensureProjects();const auto sourceIdentity=currentDocument().identity();const auto sourceTab=activeProject_,tabs=projects_.size();
 runPanelCheck("mse.workspace.hidePanel('palette'); local s=Sprite(2,2); s.name='Script adopted'; app.activeImage:drawPixel(0,0,0xff556677)");
 if(projects_.size()!=tabs+1||currentDocument().identity()==sourceIdentity||currentDocument().width()!=2||currentDocument().height()!=2||currentDocument().name()!=U"Script adopted"||currentDocument().pixels()[0]!=0xff556677||palettePanelOpen_||projectDocument(sourceTab).identity()!=sourceIdentity||projectDocument(sourceTab).pixels()[0]!=0xff112233)throw std::runtime_error("Script panel/document adoption boundary lost original tab or pixels");
 palettePanelOpen_=savedVisible[0];
 // Verify the production discovery -> contributed menu -> Lua path, including
 // the real shared More overflow layout rather than a separate test menu tree.
 auto checkContributions=[&]() __declspec(noinline) {
  const auto package=root/"extensions"/"menu-entry";std::filesystem::create_directories(package);
  std::ofstream(package/"manifest.json")<<R"({"schemaVersion":2,"id":"menu-entry","name":"Entry menu","version":"1","commands":[{"id":"paint","name":"Paint entry","entry":"paint.lua"}],"topMenus":[{"id":"entry","name":"Entry contribution","position":"before:help","commands":["paint"]}],"menuItems":[{"id":"edit","menu":"edit","position":"end","commands":["paint"]}]})";
  std::ofstream(package/"paint.lua")<<"app.activeImage:drawPixel(1,0,0xff765432)";extension::RuntimeDirectory::setEnabled(root/"extensions","menu-entry",true);
  std::function<PixelMenuItem*(ui::Menu*,const std::string&)> find=[&](ui::Menu* menu,const std::string& id)->PixelMenuItem*{for(auto child:menu->children())if(auto item=dynamic_cast<PixelMenuItem*>(child)){if(item->id()==id)return item;if(auto submenu=item->getSubmenu())if(auto found=find(submenu,id))return found;}return nullptr;};
  const std::string topId="extension-menu:menu-entry:entry";
  auto publish=[&](bool visible){updateScriptsMenu();const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(10);do{pumpScripts();manager()->dispatchMessages();std::this_thread::yield();}while((scripts_->client.loading()||bool(find(menuBar_->getMenu(),topId))!=visible)&&std::chrono::steady_clock::now()<until);if(scripts_->client.loading()||bool(find(menuBar_->getMenu(),topId))!=visible)throw std::runtime_error("Formal contribution discovery/publication timeout");};
  publish(true);for(auto child:scriptsMenu_->children())if(child->id()=="extension:menu-entry:paint")throw std::runtime_error("Placed Lua duplicated in Scripts");
  const auto ordinaryBar=menuBar_->bounds();layoutTopMenu({ordinaryBar.x,ordinaryBar.y,170*uiScale,ordinaryBar.h});auto top=find(menuBar_->getMenu(),topId);if(!top||top->parent()==menuBar_->getMenu())throw std::runtime_error("Contributed top menu not retained in More");
  auto action=find(menuBar_->getMenu(),"menu-entry:menu-item:edit:paint");if(!action)throw std::runtime_error("Formal builtin contribution missing");action->Click();manager()->dispatchMessages();const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(10);do{pumpScripts();std::this_thread::yield();}while((!scripts_->queued.empty()||scripts_->client.running())&&std::chrono::steady_clock::now()<until);if(currentDocument().pixels()[1]!=0xff765432)throw std::runtime_error("Formal contributed Lua did not execute");
  extension::RuntimeDirectory::setEnabled(root/"extensions","menu-entry",false);publish(false);if(find(menuBar_->getMenu(),"menu-entry:menu-item:edit:paint"))throw std::runtime_error("Disabled formal contribution retained builtin command");refresh();std::ofstream(root/"menu-contributions-passed.txt")<<"production discovery, placement, More, Lua execution and disable passed";
 };checkContributions();
 };if(!operationOnly)checkPriorEntries();
 auto checkJsRuntime=[&]() __declspec(noinline) {
  const auto package=root/"extensions"/"native-js";std::filesystem::create_directories(package);const auto key="formal-"+std::to_string(GetTickCount64());
  std::ofstream(package/"manifest.json")<<R"({"schemaVersion":2,"id":"native-js","name":"Native JS","version":"1","apiVersion":"1.0.0","commands":[{"id":"go","name":"Native runtime command","runtimeEvent":"formal"}],"menuItems":[{"id":"edit","menu":"edit","commands":["go"]}],"runtime":{"entry":"runtime.html","permissions":["runtime","commands","storage","ui","windows","resources","events","io","document.write"],"resources":{"form":"form.html"}}})";
  std::ofstream(package/"runtime.html")<<"<script>let drops=0;moonsprite.on('files-dropped',event=>moonsprite.storage.set({key:'formal-drop',value:{name:event.files[0].name,bytes:event.files[0].bytes,count:++drops}}));const exports=[];moonsprite.on('export-complete',event=>{exports.push(event);return moonsprite.storage.set({key:'formal-exports',value:exports});});const observed=[];moonsprite.on('editor-event',event=>{observed.push({name:event.name,detail:event.detail,projectId:event.projectId});return moonsprite.storage.set({key:'formal-events',value:observed});});moonsprite.on('activate',async()=>{await moonsprite.storage.remove({key:'formal-drop'});await moonsprite.storage.remove({key:'formal-events'});await moonsprite.storage.remove({key:'formal-exports'});await moonsprite.storage.set({key:'"<<key<<"',value:'ready'});await moonsprite.runtime.setFileDropTypes({extensions:['.custom']});await moonsprite.ui.notify({message:'JS formal ready'});});moonsprite.on('command',async event=>{if(event.event==='history-undo'||event.event==='history-redo'){await moonsprite.document[event.event==='history-undo'?'undo':'redo']();await moonsprite.ui.notify({message:event.event+'-requested'});return;}await moonsprite.storage.set({key:'"<<key<<"',value:event.event});await moonsprite.ui.notify({message:'JS formal command'});await moonsprite.windows.open({windowId:'profile',resourceId:'form',options:{presentation:'dialog',component:'form',title:'JS profile'}});});</script>";
  std::ofstream(package/"form.html")<<R"HTML(<script>
let model={name:'Moon'};
const view=requestId=>moonsprite.window.postMessage({type:'ui-state',status:requestId?'Saved':'Ready',nodes:[{id:'name',type:'input',label:'Name',value:model.name},{id:'profile-save',type:'button',label:'Save',action:{type:'save'}},{id:'profile-close',type:'button',label:'Close',action:{type:'close'}}],...(requestId?{result:{requestId}}:{})});
moonsprite.window.onMessage(async message=>{if(message.type==='close'){await moonsprite.window.close();return;}if(message.type!=='save')return;model={...model,...message.values};const preview='x'.repeat(400000);await moonsprite.assets.set('preview',preview);if(await moonsprite.assets.get('preview')!==preview)throw Error('native asset roundtrip');await moonsprite.assets.remove('preview');await moonsprite.storage.set('profile-form',model);await moonsprite.window.postMessage({type:'saved',name:model.name});await view(message.requestId);});view().catch(console.error);
</script>)HTML";
  std::function<PixelMenuItem*(ui::Menu*)> find=[&](ui::Menu* menu)->PixelMenuItem*{for(auto child:menu->children())if(auto row=dynamic_cast<PixelMenuItem*>(child)){if(row->id()=="native-js:menu-item:edit:go")return row;if(row->getSubmenu())if(auto found=find(row->getSubmenu()))return found;}return nullptr;};
  auto publish=[&](bool enabled){extension::RuntimeDirectory::setEnabled(root/"extensions","native-js",enabled);updateScriptsMenu();const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(15);do{pumpScripts();manager()->dispatchMessages();std::this_thread::yield();}while((scripts_->client.loading()||bool(find(menuBar_->getMenu()))!=enabled||(enabled&&status_!=U"JS formal ready"))&&std::chrono::steady_clock::now()<until);if(scripts_->client.loading()||bool(find(menuBar_->getMenu()))!=enabled||(enabled&&status_!=U"JS formal ready"))throw std::runtime_error("Formal QuickJS discovery/start failed: "+utf8Text(status_));};
  publish(true);auto command=find(menuBar_->getMenu());command->Click();manager()->dispatchMessages();const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(10);do{pumpScripts();manager()->dispatchMessages();std::this_thread::yield();}while(status_!=U"JS formal command"&&std::chrono::steady_clock::now()<until);if(status_!=U"JS formal command")throw std::runtime_error("Formal native menu did not execute QuickJS");extension::Storage saved(root/"extension-runtime-storage.json");if(saved.get(u"native-js",std::u16string(key.begin(),key.end())).GetString()!=L"formal")throw std::runtime_error("Formal QuickJS command storage missing");auto form=[&]()->extension::FormWindow*{for(auto* window:display()->getWindows())if(auto* view=dynamic_cast<extension::FormWindow*>(window);view&&view->controlForCheck(L"profile-save"))return view;return nullptr;};
  auto waitForm=[&](auto ready){const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(10);do{pumpScripts();manager()->dispatchMessages();std::this_thread::yield();}while(!ready()&&std::chrono::steady_clock::now()<deadline);if(!ready())throw std::runtime_error("Formal QuickJS native form roundtrip failed: "+utf8Text(status_));};
  waitForm([&]{return form()!=nullptr;});auto* view=form();auto* field=dynamic_cast<PixelEntry*>(view->controlForCheck(L"name"));if(!field)throw std::runtime_error("Real JS form input missing");field->setText("Native Moon");field->Change();dynamic_cast<PixelButton*>(view->controlForCheck(L"profile-save"))->Click();
  waitForm([&]{return form()&&!form()->stateForCheck().busy()&&form()->stateForCheck().view().GetNamedString(L"status",L"")==L"Saved";});extension::Storage formSaved(root/"extension-runtime-storage.json");if(formSaved.get(u"native-js",u"profile-form").GetObject().GetNamedString(L"name")!=L"Native Moon"||form()->stateForCheck().drafts().Size()!=0)throw std::runtime_error("Formal JS form draft/storage mismatch");
  runToolCommand(activeRailTool()=="eraser"?"tool.pencil":"tool.eraser");refresh();setSharedColor(currentDocument().palette().primary^0x00010101u,false);currentDocument().deselectPixels();refresh();currentDocument().selectAllPixels();currentView().zoom+=1;refresh();
  waitForm([&]{extension::Storage events(root/"extension-runtime-storage.json");auto value=events.get(u"native-js",u"formal-events");if(value.ValueType()!=winrt::Windows::Data::Json::JsonValueType::Array)return false;std::set<std::wstring> names;for(auto event:value.GetArray())names.insert(std::wstring(event.GetObject().GetNamedString(L"name")));return names.count(L"tool.changed")&&names.count(L"color.primary-changed")&&names.count(L"selection.created")&&names.count(L"view.changed");});
  dynamic_cast<PixelButton*>(form()->controlForCheck(L"profile-close"))->Click();waitForm([&]{return form()==nullptr;});
  auto operationEvents=[&]{extension::Storage disk(root/"extension-runtime-storage.json");auto value=disk.get(u"native-js",u"formal-events");return value.ValueType()==winrt::Windows::Data::Json::JsonValueType::Array?value.GetArray():winrt::Windows::Data::Json::JsonArray{};};
  auto operationCount=[&](const wchar_t* name){int count=0;for(const auto& item:operationEvents())if(item.GetObject().GetNamedString(L"name")==name)++count;return count;};
  currentDocument().deselectPixels();currentDocument().beginStroke({0,0},currentDocument().palette().primary^0x00010101u);if(!currentDocument().commitStroke())throw std::runtime_error("History event fixture edit did not commit");refresh();const auto historyPosition=currentDocument().historyPosition();const int undone=operationCount(L"history.undo"),redone=operationCount(L"history.redo");requestHistoryAction(workspace::HistoryAction::Undo);requestHistoryAction(workspace::HistoryAction::Redo);
  waitForm([&]{return operationCount(L"history.undo")==undone+1&&operationCount(L"history.redo")==redone+1;});if(currentDocument().historyPosition()!=historyPosition)throw std::runtime_error("Extension history event fixture changed final position");
  requestHistoryAction(workspace::HistoryAction::Redo);pumpScripts();pumpScripts();if(operationCount(L"history.redo")!=redone+1)throw std::runtime_error("Empty redo published extension completion");
  // Real JS requests must reach the production history coordinator and return
  // through the subscribed VM event bridge, including empty-history rejection.
  const auto jsHistoryProject=std::to_string(currentDocument().identity());
  const auto jsHistoryPixels=currentDocument().pixels();
  auto jsHistory=[&](bool redo){extension::RuntimeEvent command;command.type="command";command.commandId="go";command.event=redo?"history-redo":"history-undo";status_.clear();scripts_->extensions->publish(command);waitForm([&]{return status_==(redo?U"history-redo-requested":U"history-undo-requested");});};
  const auto jsUndone=operationCount(L"history.undo"),jsRedone=operationCount(L"history.redo");
  jsHistory(false);waitForm([&]{return operationCount(L"history.undo")==jsUndone+1;});if(currentDocument().historyPosition()+1!=historyPosition||currentDocument().pixels()==jsHistoryPixels)throw std::runtime_error("JS request did not undo real editor pixels");
  jsHistory(true);waitForm([&]{return operationCount(L"history.redo")==jsRedone+1;});if(currentDocument().historyPosition()!=historyPosition||currentDocument().pixels()!=jsHistoryPixels)throw std::runtime_error("JS request did not redo real editor pixels");
  jsHistory(true);pumpScripts();pumpScripts();if(operationCount(L"history.redo")!=jsRedone+1||currentDocument().historyPosition()!=historyPosition)throw std::runtime_error("Empty JS redo published completion or changed history");
  for(const auto& item:operationEvents()){auto event=item.GetObject();const auto name=event.GetNamedString(L"name");if((name==L"history.undo"||name==L"history.redo")&&event.GetNamedString(L"projectId")!=winrt::to_hstring(jsHistoryProject))throw std::runtime_error("Real history event project identity lost");}
  currentDocument().beginStroke({0,0},currentDocument().palette().primary^0x00040404u);currentDocument().commitStroke();const auto jumpEnd=currentDocument().historyPosition();const auto undoBeforeJump=operationCount(L"history.undo"),redoBeforeJump=operationCount(L"history.redo");requestHistoryPosition(jumpEnd-2);requestHistoryPosition(jumpEnd);waitForm([&]{return operationCount(L"history.undo")==undoBeforeJump+2&&operationCount(L"history.redo")==redoBeforeJump+2;});requestHistoryPosition(jumpEnd);pumpScripts();pumpScripts();if(operationCount(L"history.undo")!=undoBeforeJump+2||operationCount(L"history.redo")!=redoBeforeJump+2)throw std::runtime_error("Empty history jump published extension completion");
  auto savedEvent=[&](bool exact){for(const auto& item:operationEvents()){auto event=item.GetObject();if(event.GetNamedString(L"name")==L"document.saved"&&event.GetNamedObject(L"detail").GetNamedBoolean(L"fullySaved")==exact)return true;}return false;};
  const auto saveFile=root/"extension-operation-events.moonsprite";const bool priorAsync=asyncSaveForSmoke_;asyncSaveForSmoke_=true;savePath(saveFile,false,false,currentDocument().identity());asyncSaveForSmoke_=priorAsync;if(pending_!=Pending::Saving)throw std::runtime_error("Save event fixture could not start");const auto saveDeadline=std::chrono::steady_clock::now()+std::chrono::seconds(15);while(pending_==Pending::Saving&&std::chrono::steady_clock::now()<saveDeadline){saveTick();manager()->dispatchMessages();std::this_thread::yield();}if(pending_!=Pending::None)throw std::runtime_error("Save event fixture failed");waitForm([&]{return savedEvent(true);});
  currentDocument().beginStroke({0,0},currentDocument().palette().primary^0x00020202u);currentDocument().commitStroke();SaveJob older;older.version=workspace::SaveVersion::capture(currentDocument());older.path=root/"extension-operation-older.moonsprite";auto encoded=project::encodeEditableProject(currentDocument());writeExportBytesAtomic(older.path,*encoded.bytes);currentDocument().beginStroke({0,0},currentDocument().palette().primary^0x00030303u);currentDocument().commitStroke();if(completeSaveJob(older,std::move(encoded),true))throw std::runtime_error("Older save event fixture unexpectedly exact");waitForm([&]{return savedEvent(false);});
  // Exercise production success/cancel entry points through the real VM subscription.
  addProject(Document::withBuiltinPalette(64,64,U"Extension completion input"));runToolCommand("tool.pencil");currentTools().pencilImageBrush.reset();currentTools().brushProfiles[0]={};currentTools().brushDynamics={};fitCanvas();refresh();manager()->dispatchMessages();
  const auto drawingBefore=operationCount(L"drawing.completed"),fillBefore=operationCount(L"fill.completed"),sampleBefore=operationCount(L"color.sampled");
  std::optional<gfx::Point> inputPoint;for(int y=0;y<currentDocument().height()&&!inputPoint;++y)for(int x=0;x<currentDocument().width();++x){const auto at=canvasDocumentToDisplay({x+.5,y+.5});if(canvasDocumentContains(at)&&canvasOwnsPointer(at)){inputPoint=at;break;}}
  if(!inputPoint){auto capture=manager()->getCapture();auto at=canvasDocumentToDisplay({.5,.5});auto front=frontWidgetAt(at,false);auto picked=manager()->pickFromScreenPos(display()->nativeWindow()->pointToScreen(at));throw std::runtime_error(std::string("Completion fixture has no exposed canvas: capture=")+(capture?typeid(*capture).name():"none")+" front="+(front?typeid(*front).name():"none")+" picked="+(picked?typeid(*picked).name():"none"));}
  auto pointer=[&](ui::MessageType type,int){const auto at=*inputPoint;ui::MouseMessage event(type,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,at);event.setDisplay(display());if(type==ui::kMouseDownMessage&&!canvasOwnsPointer(at))throw std::runtime_error("Completion fixture canvas hit rejected: "+std::to_string(at.x)+","+std::to_string(at.y)+" pending="+std::to_string(int(pending_))+" advanced="+std::to_string(advancedActive()));onProcessMessage(&event);};
  setSharedColor(0xff596a7bu,false);pointer(ui::kMouseDownMessage,0);if(!currentDocument().strokeActive())throw std::runtime_error("Completion fixture pointer did not begin stroke: "+utf8Text(status_));pointer(ui::kMouseUpMessage,0);
  waitForm([&]{return operationCount(L"drawing.completed")==drawingBefore+1;});
  // Painting identical pixels and cancelling a live stroke must not complete.
  pointer(ui::kMouseDownMessage,0);pointer(ui::kMouseUpMessage,0);setSharedColor(0xff718293u,false);pointer(ui::kMouseDownMessage,0);cancelStroke();
  runToolCommand("tool.fill");pointer(ui::kMouseDownMessage,0);pointer(ui::kMouseUpMessage,0);
  waitForm([&]{return operationCount(L"fill.completed")==fillBefore+1;});
  pointer(ui::kMouseDownMessage,0);pointer(ui::kMouseUpMessage,0);
  setSharedColor(0xff91a2b3u,false);menuCommands_.invoke("fillForeground");
  waitForm([&]{return operationCount(L"fill.completed")==fillBefore+2;});
  runToolCommand("tool.eyedropper");pointer(ui::kMouseDownMessage,0);pointer(ui::kMouseMoveMessage,1);pointer(ui::kMouseUpMessage,1);finishEyedropper();
  waitForm([&]{return operationCount(L"color.sampled")==sampleBefore+1;});
  runToolCommand("tool.eyedropper");pointer(ui::kMouseDownMessage,0);ui::KeyMessage cancelSample(ui::kKeyDownMessage,ui::kKeyEsc,ui::kKeyNoneModifier,0,0);onProcessMessage(&cancelSample);if(eyedropperGesture_.active())throw std::runtime_error("Sampling Escape fixture did not end gesture");pumpScripts();pumpScripts();if(operationCount(L"color.sampled")!=sampleBefore+1)throw std::runtime_error("Cancelled sampling emitted completion");
  if(operationCount(L"drawing.completed")!=drawingBefore+1||operationCount(L"fill.completed")!=fillBefore+2)throw std::runtime_error("No-op/cancel operation emitted completion");
  for(const auto& item:operationEvents()){auto event=item.GetObject();if(event.GetNamedString(L"name")==L"drawing.completed"&&(event.GetNamedObject(L"detail").GetNamedString(L"tool")!=L"pencil"||event.GetNamedString(L"projectId")!=winrt::to_hstring(std::to_string(currentDocument().identity()))))throw std::runtime_error("Stroke completion tool/project mismatch");}

  // Legacy commitFreeTilePlacement records stroke activity even when source
  // pixels are unchanged: placing/erasing an instance is a completed drawing.
  const auto priorLayer=currentDocument().layer().id;
  if(!currentDocument().createFreeTileLayer(U"Completion events"))throw std::runtime_error("Free-tile completion layer fixture");SelectionClipboard completionTile;completionTile.width=completionTile.height=1;completionTile.pixels={0xff335577};if(!currentDocument().pasteFreeTilePixels(completionTile,{2,0}))throw std::runtime_error("Free-tile completion source fixture");currentDocument().setFreeTilePaintMode(true);runToolCommand("tool.pencil");refresh();requestFocus();
  const auto placementBefore=operationCount(L"drawing.completed");const auto placementHistory=currentDocument().historyPosition();const auto placementInstances=currentDocument().freeTileCel().freeTiles->instances.size();
  pointer(ui::kMouseDownMessage,0);if(!currentDocument().freeTilePlacementActive())throw std::runtime_error("Free-tile completion pointer did not begin placement");pointer(ui::kMouseUpMessage,0);waitForm([&]{return operationCount(L"drawing.completed")==placementBefore+1;});if(currentDocument().historyPosition()!=placementHistory+1||currentDocument().freeTileCel().freeTiles->instances.size()!=placementInstances+1)throw std::runtime_error("Free-tile completion did not retain actual placement");
  pointer(ui::kMouseDownMessage,0);ui::KeyMessage cancelPlacement(ui::kKeyDownMessage,ui::kKeyEsc,ui::kKeyNoneModifier,0,0);onProcessMessage(&cancelPlacement);pumpScripts();pumpScripts();if(operationCount(L"drawing.completed")!=placementBefore+1||currentDocument().freeTilePlacementActive()||currentDocument().historyPosition()!=placementHistory+1)throw std::runtime_error("Cancelled free-tile placement emitted completion/history");
  runToolCommand("tool.eraser");pointer(ui::kMouseDownMessage,0);pointer(ui::kMouseUpMessage,0);waitForm([&]{return operationCount(L"drawing.completed")==placementBefore+2;});if(currentDocument().freeTileCel().freeTiles->instances.size()!=placementInstances)throw std::runtime_error("Free-tile eraser completion lost instance semantics");
  pointer(ui::kMouseDownMessage,0);pointer(ui::kMouseUpMessage,0);pumpScripts();pumpScripts();if(operationCount(L"drawing.completed")!=placementBefore+2)throw std::runtime_error("Empty free-tile erase emitted completion");
  const auto lastDrawing=[&]{JsonObject found;for(const auto& item:operationEvents()){auto event=item.GetObject();if(event.GetNamedString(L"name")==L"drawing.completed")found=event;}return found;}();if(lastDrawing.GetNamedObject(L"detail").GetNamedString(L"tool")!=L"eraser"||lastDrawing.GetNamedString(L"projectId")!=winrt::to_hstring(std::to_string(currentDocument().identity())))throw std::runtime_error("Free-tile completion tool/project mismatch");

  // Free-source shape/gradient commits carry stroke activity in the legacy
  // source transaction, unlike ordinary raster shape/gradient commits.
  currentDocument().setFreeTilePaintMode(false);useGradientTool();gradientSpec_={};gradientSpec_.start={1,0};gradientSpec_.end={2,0};gradientSpec_.first=0xff112244;gradientSpec_.last=0xffbbddff;currentTools().gradientOptions.contiguous=false;
  if(!currentDocument().beginGradient({2,0},currentTools().gradientOptions))throw std::runtime_error("Free-source gradient completion fixture");gradientIdentity_=currentDocument().identity();gradientContent_=currentDocument().contentRevision();gradientLayer_=currentDocument().layer().id;gradientFrame_=currentDocument().frame().id;gradientDragging_=true;
  const auto sourceFillBefore=operationCount(L"fill.completed");if(!applyGradientGesture())throw std::runtime_error("Free-source gradient completion did not apply");waitForm([&]{return operationCount(L"fill.completed")==sourceFillBefore+1;});
  runToolCommand("tool.shape.rectangle");shapeSpec_={};shapeSpec_.kind=ShapeKind::Rectangle;shapeSpec_.bounds={2,0,1,1};shapeSpec_.start={2,0};shapeSpec_.end={2,0};shapeColor_=0xffee4422;shapeIdentity_=currentDocument().identity();if(!currentDocument().beginShapePreview(Point{2,0}))throw std::runtime_error("Free-source shape completion fixture");shapeDragging_=true;shapeRequest_=true;shapePointer_={2,0};shapeGeometry_={};strokeButton_=ui::kButtonLeft;captureMouse();
  const auto shapeBefore=operationCount(L"drawing.completed");pointer(ui::kMouseUpMessage,0);waitForm([&]{return operationCount(L"drawing.completed")==shapeBefore+1;});
  currentDocument().selectLayer(priorLayer);runToolCommand("tool.pencil");refresh();
  smokeExtensionPanelSampling([&]{return operationCount(L"color.sampled");},[&](int expected){waitForm([&]{return operationCount(L"color.sampled")==expected;});});
  auto exportEvents=[&]{extension::Storage disk(root/"extension-runtime-storage.json");auto value=disk.get(u"native-js",u"formal-exports");return value.ValueType()==JsonValueType::Array?value.GetArray():JsonArray{};};
  const auto exportBefore=exportEvents().Size();const auto exportOwner=currentDocument().identity();
  auto drainExport=[&]{const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(15);while(framePngBusy()&&std::chrono::steady_clock::now()<deadline){framePngTick();pumpScripts();manager()->dispatchMessages();std::this_thread::yield();}if(framePngBusy())throw std::runtime_error("Extension export completion fixture timed out");};
  framePngAutomatic_=false;beginFramePngExport(root/"extension-event.png",[](const auto&,const auto&){return ExportConflictChoice::OverwriteAll;});drainExport();
  waitForm([&]{return exportEvents().Size()==exportBefore+1;});auto exported=exportEvents().GetObjectAt(exportBefore);if(exported.GetNamedString(L"format")!=L"png-rgba"||exported.GetNamedString(L"projectId")!=winrt::to_hstring(std::to_string(exportOwner)))throw std::runtime_error("Export completion format/project mismatch");
  beginFramePngExport(root/"extension-cancelled.png",[](const auto&,const auto&){return ExportConflictChoice::OverwriteAll;});framePngTask_.cancel();drainExport();pumpScripts();pumpScripts();if(exportEvents().Size()!=exportBefore+1)throw std::runtime_error("Cancelled export emitted completion");

  // A real filesystem failure must not be translated into export success.
  // All paths belong to this existing fixture; retain failure evidence.
  const auto exportBlocker=root/("export-parent-file-"+std::to_string(GetTickCount64()));{std::ofstream file(exportBlocker);file<<"test-owned export failure";}
  const auto failedHistory=currentDocument().historyPosition(),failedRevision=currentDocument().revision();const auto failureBefore=exportEvents().Size();
  beginFramePngExport(exportBlocker/"failure.png",[](const auto&,const auto&){return ExportConflictChoice::OverwriteAll;});drainExport();pumpScripts();pumpScripts();if(exportEvents().Size()!=failureBefore||currentDocument().historyPosition()!=failedHistory||currentDocument().revision()!=failedRevision||std::filesystem::exists(exportBlocker/"failure.png"))throw std::runtime_error("Failed filesystem export emitted completion or edited document");
  const auto dropped=root/"Pet.CUSTOM";{std::ofstream out(dropped,std::ios::binary);const char bytes[]={char(0),char(128),char(255)};out.write(bytes,3);}
  auto bridge=nativeExtensionBridge(*this);if(!bridge||!bridge->accepts(dropped.u8string()))throw std::runtime_error("Formal custom suffix registration missing");
  const auto identity=currentDocument().identity();
  class Dropped final:public os::DragDataProvider{base::paths paths_;public:explicit Dropped(base::paths paths):paths_(std::move(paths)){}base::paths getPaths()override{return paths_;}os::SurfaceRef getImage()override{return {};}std::string getUrl()override{return {};}bool contains(os::DragDataItemType type)override{return type==os::DragDataItemType::Paths;}};
  auto drop=[&]{os::DragEvent event(display()->nativeWindow(),os::DropOperation::Copy,{-1,-1},std::make_unique<Dropped>(base::paths{dropped.u8string(),dropped.u8string(),(root/"unregistered-secret.txt").u8string()}));display()->nativeWindow()->notifyDrop(event);if(!event.acceptDrop())throw std::runtime_error("Formal custom suffix drop was not accepted");};drop();drop();
  waitForm([&]{extension::Storage disk(root/"extension-runtime-storage.json");auto value=disk.get(u"native-js",u"formal-drop");return value.ValueType()==winrt::Windows::Data::Json::JsonValueType::Object&&value.GetObject().GetNamedNumber(L"count")==1&&value.GetObject().GetNamedString(L"name")==L"Pet.CUSTOM";});extension::Storage dropDisk(root/"extension-runtime-storage.json");auto received=dropDisk.get(u"native-js",u"formal-drop").GetObject();auto data=received.GetNamedArray(L"bytes");if(received.GetNamedString(L"name")!=L"Pet.CUSTOM"||received.GetNamedNumber(L"count")!=1||data.Size()!=3||data.GetNumberAt(0)!=0||data.GetNumberAt(1)!=128||data.GetNumberAt(2)!=255||currentDocument().identity()!=identity)throw std::runtime_error("Formal extension drop name/bytes/dedupe/document isolation failed");
  const auto normal=root/"normal-extension-drop.png",mixed=root/"mixed.custom";std::filesystem::copy_file(assets_/"utility-icons"/"check.png",normal,std::filesystem::copy_options::overwrite_existing);{std::ofstream out(mixed,std::ios::binary);out.put('M');}
  const auto oldDocument=activeDocument_;const auto oldRevision=oldDocument->contentRevision(),oldHistory=oldDocument->historyPosition();const auto oldCount=projects_.size();
  {os::DragEvent event(display()->nativeWindow(),os::DropOperation::Copy,{-1,-1},std::make_unique<Dropped>(base::paths{mixed.u8string(),normal.u8string()}));display()->nativeWindow()->notifyDrop(event);if(!event.acceptDrop())throw std::runtime_error("Formal mixed extension/document drop rejected");}
  waitForm([&]{extension::Storage disk(root/"extension-runtime-storage.json");auto value=disk.get(u"native-js",u"formal-drop");return currentDocument().sourceFilePath()==normal&&value.ValueType()==winrt::Windows::Data::Json::JsonValueType::Object&&value.GetObject().GetNamedNumber(L"count")==2;});if(projects_.size()!=oldCount+1||oldDocument->contentRevision()!=oldRevision||oldDocument->historyPosition()!=oldHistory)throw std::runtime_error("Mixed extension drop failed normal document routing or altered prior project");if(const auto owner=saveProjectIndex(identity))activateProject(*owner);else throw std::runtime_error("Mixed extension drop lost prior document");
  command=find(menuBar_->getMenu());command->Click();waitForm([&]{return form()!=nullptr;});
  const auto popupDrop=root/"popup.custom";{std::ofstream out(popupDrop,std::ios::binary);out.put('P');}{os::DragEvent hover(display()->nativeWindow(),os::DropOperation::Copy,form()->bounds().center(),std::make_unique<Dropped>(base::paths{popupDrop.u8string()}));display()->nativeWindow()->notifyDragEnter(hover);if(hover.dropResult()!=os::DropOperation::Copy)throw std::runtime_error("Extension drop hover over popup was not claimed");}{os::DragEvent event(display()->nativeWindow(),os::DropOperation::Copy,form()->bounds().center(),std::make_unique<Dropped>(base::paths{popupDrop.u8string()}));display()->nativeWindow()->notifyDrop(event);if(!event.acceptDrop())throw std::runtime_error("Extension drop over popup was not claimed");}
  waitForm([&]{extension::Storage disk(root/"extension-runtime-storage.json");auto value=disk.get(u"native-js",u"formal-drop");return value.ValueType()==winrt::Windows::Data::Json::JsonValueType::Object&&value.GetObject().GetNamedNumber(L"count")==3&&value.GetObject().GetNamedString(L"name")==L"popup.custom";});publish(false);if(form()||bridge->accepts(dropped.u8string()))throw std::runtime_error("Disabled runtime retained form/drop registration");publish(true);publish(false);
 };checkJsRuntime();
 stopScripts();replaceDocumentForSmoke(std::move(*std::make_unique<Document>()));refresh();
}

}
