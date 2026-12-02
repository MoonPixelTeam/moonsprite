#include "editor_theme.h"
#include "loop_dialog_language.h"
#include "editor.h"
#include "dialog_background.h"
#include "native_ui_motion_layers.h"
#include "cel_thumbnail.h"
#include "ui/system.h"
#include "animation_crossfade_dialog.h"
#include "cel_properties_dialog.h"
#include "pixel_text_area.h"
#include "custom_grid_dialog.h"
#include "animation_settings_dialog.h"
#include "layer_quick_actions_dialog.h"
#include "quick_command_drag_handle.h"
#include "sheet_import_preview.h"
#include "curve_editor_native.h"
#include "sprite_sheet_preview.h"
#include "loop_number_entry.h"
#include "frame_duration_palette_entry.h"
#include "layer_label_separator.h"
#include "gradient_stops_track.h"
#include "text_tool_dialog.h"
#include "ui_frame_capture.h"
#include "ui/paint_event.h"
#include "interaction_profile.h"
#include "system_string_compare.h"
#include "free_tile_instances_panel.h"
#include "raster_geometry.h"
#include "raster_color_context.h"
#include "lua_script_result.h"

namespace moon::editor {

std::vector<std::string> Editor::autoLinkVisibleTargets()const{return TimelineRows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_).ids(true);}

std::vector<std::string> Editor::autoLinkModifierTargets()const{auto ids=currentDocument().timelineSelection().layers;ids.erase(std::remove_if(ids.begin(),ids.end(),[this](const auto& id){return std::none_of(currentDocument().timeline().state().layers.begin(),currentDocument().timeline().state().layers.end(),[&](const auto& layer){return layer.id==id;});}),ids.end());return ids.size()>1?ids:autoLinkVisibleTargets();}

bool Editor::autoLinkValue(const std::string& id)const{const auto& layers=currentDocument().timeline().state().layers;const auto it=std::find_if(layers.begin(),layers.end(),[&](const auto& layer){return layer.id==id;});return it!=layers.end() && it->autoLinkAnimationCels;}

void Editor::finishAutoLinkGesture(){if(!autoLinkGesture_)return;autoLinkGesture_.reset();if(autoLinkGestureIdentity_==currentDocument().identity())currentDocument().commitAutoLinkGesture();if(hasCapture())releaseMouse();refresh();}

void Editor::updateAutoLinkGesture(const std::string& id){if(!autoLinkGesture_ || autoLinkGestureIdentity_!=currentDocument().identity())return;auto& gesture=*autoLinkGesture_;const auto ids=autoLinkVisibleTargets();const auto start=std::find(ids.begin(),ids.end(),gesture.start),end=std::find(ids.begin(),ids.end(),id);if(start==ids.end() || end==ids.end())return;const auto first=std::min(start,end),last=std::max(start,end);for(auto at=first;at<=last;++at)gesture.originals.emplace(*at,autoLinkValue(*at));for(const auto& [key,value]:gesture.originals){const auto at=std::find(ids.begin(),ids.end(),key);currentDocument().previewAutoLinkGesture(key,at>=first && at<=last?gesture.value:value);}refresh();}

void Editor::beginAutoLinkGesture(const std::string& id,const ui::MouseMessage& mouse){if(attachedMaskRow(id)){if(mouse.right()){showAttachedMaskMenu(attachedMaskOwner(id),currentDocument().frame().id);return;}if(mouse.left()){const auto owner=attachedMaskOwner(id);if(!maskLayerControlsAvailable(owner,currentDocument().frame().id))return;const auto* slot=timeline::resolvedMask(currentDocument().timeline().state(),owner,currentDocument().frame().id);if(slot){const auto m=*slot;currentDocument().setAttachedMaskFlags(owner,currentDocument().frame().id,m.visible,m.locked,m.moveWithOwner,!m.autoLinkAnimationCels);refresh();}}return;}

    if(!mouse.left() || pending_!=Pending::None)return;finishAutoLinkGesture();if(autoLinkGestureIdentity_!=currentDocument().identity()){autoLinkSoloTarget_.clear();autoLinkSoloOriginals_.clear();}autoLinkGestureIdentity_=currentDocument().identity();const bool value=!autoLinkValue(id);currentDocument().beginAutoLinkGesture();

    if(mouse.altPressed()){const auto ids=autoLinkModifierTargets();for(const auto& [key,original]:autoLinkSoloOriginals_)currentDocument().previewAutoLinkGesture(key,original);if(autoLinkSoloTarget_==id){autoLinkSoloTarget_.clear();autoLinkSoloOriginals_.clear();}else{autoLinkSoloOriginals_.clear();for(const auto& key:ids)autoLinkSoloOriginals_.emplace(key,autoLinkValue(key));for(const auto& key:ids)currentDocument().previewAutoLinkGesture(key,key==id);autoLinkSoloTarget_=id;}currentDocument().commitAutoLinkGesture();refresh();return;}

    if(mouse.ctrlPressed()){for(const auto& key:autoLinkModifierTargets())currentDocument().previewAutoLinkGesture(key,value);currentDocument().commitAutoLinkGesture();refresh();return;}

    autoLinkGesture_=AutoLinkGesture{id,value,{}};updateAutoLinkGesture(id);manager()->setCapture(this,true);requestFocus();

  }

bool Editor::processAutoLinkGesture(ui::Message* msg){
    if(advancedActive()&&msg->type()==ui::kMouseDownMessage)return false;if(!autoLinkGesture_)return false;if(autoLinkGestureIdentity_!=currentDocument().identity()){autoLinkGesture_.reset();if(hasCapture())releaseMouse();return false;}if(!hasCapture() || msg->type()==ui::kFocusLeaveMessage){finishAutoLinkGesture();return false;}if(msg->type()==ui::kMouseMoveMessage){const auto mouse=static_cast<ui::MouseMessage*>(msg);if(!mouse->left()){finishAutoLinkGesture();return true;}const TimelineRows rows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_);for(std::size_t n=0;n<layerAutoLinks_.size() && n+currentView().layers<rows.size();++n)if(layerAutoLinks_[n]->timelineVisible && layerAutoLinks_[n]->bounds().contains(mouse->position())){updateAutoLinkGesture(rows.at(int(n)+currentView().layers)->id);break;}return true;}if(msg->type()==ui::kMouseUpMessage){finishAutoLinkGesture();return true;}return false;}

bool Editor::processTimelineSelectionKeyboard(ui::Message* msg){

    if(msg->type()==ui::kFocusLeaveMessage){timelineSpaceFocus_=nullptr;return false;}

    const auto focus=manager()->getFocus();if(timelineSpaceFocus_ && (focus!=timelineSpaceFocus_ || timelineSpaceIdentity_!=currentDocument().identity()))timelineSpaceFocus_=nullptr;

    if(msg->type()!=ui::kKeyDownMessage && msg->type()!=ui::kKeyUpMessage)return false;

    const auto key=static_cast<ui::KeyMessage*>(msg);if(key->scancode()!=ui::kKeyEnter && key->scancode()!=ui::kKeySpace)return false;

    if(pending_!=Pending::None || homeOpen_ || !documentOpen_ || !columnShown(2)){timelineSpaceFocus_=nullptr;return false;}

    int header=-1,slot=-1;for(std::size_t i=0;i<frameHeaders_.size();++i)if(frameHeaders_[i]==focus && frameHeaders_[i]->timelineVisible && frameHeaders_[i]->isVisible() && frameHeaders_[i]->isEnabled())header=int(i);

    for(std::size_t i=0;i<frameCells_.size();++i)if(frameCells_[i]==focus && frameCells_[i]->timelineVisible && frameCells_[i]->isVisible() && frameCells_[i]->isEnabled())slot=int(i);

    if(header<0 && slot<0){timelineSpaceFocus_=nullptr;return false;}

    bool activate=key->scancode()==ui::kKeyEnter && msg->type()==ui::kKeyDownMessage;

    if(key->scancode()==ui::kKeySpace){if(msg->type()==ui::kKeyDownMessage){if(!key->repeat()){timelineSpaceFocus_=focus;timelineSpaceIdentity_=currentDocument().identity();}}else{activate=timelineSpaceFocus_==focus && timelineSpaceIdentity_==currentDocument().identity();timelineSpaceFocus_=nullptr;}}

    if(activate){const int mode=key->shiftPressed()?2:key->ctrlPressed()?1:0;const auto& state=currentDocument().timeline().state();if(header>=0){currentDocument().selectFrameHeader(state.frames.at(currentView().frames+header).id,mode,currentPlayback().playing);markFrameSelection();}else{const int cols=timelineColumns(columnLayout(uiLogical(clientBounds()),2));selectTimelineSlot(currentView().layers+slot/cols,currentView().frames+slot%cols,mode);currentView().frameSelection=false;timelineSelectionIdentity_=currentDocument().identity();currentView().guides=true;currentPlayback().playing=false;currentPlayback().loop={};}refresh();focus->requestFocus();}return true;

  }

bool Editor::processAutoLinkKeyboard(ui::Message* msg){

    if(msg->type()!=ui::kKeyDownMessage && msg->type()!=ui::kKeyUpMessage)return false;

    if(pending_!=Pending::None || homeOpen_ || !documentOpen_)return false;

    const auto key=static_cast<ui::KeyMessage*>(msg);if(key->scancode()!=ui::kKeyEnter && key->scancode()!=ui::kKeySpace)return false;

    const auto focus=manager()->getFocus();for(auto button:layerAutoLinks_)if(button==focus && button->isVisible() && button->isEnabled()){

      if(msg->type()==ui::kKeyDownMessage){button->Click();button->requestFocus();}return true;

    }return false;

  }

std::vector<std::string> Editor::visibilityVisibleTargets()const{
 const TimelineRows rows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_);std::vector<std::string> ids;
 for(int row=0;row<rows.size();++row){if(rows.mask(row)){const auto owner=rows.owner(row);if(!timeline::resolvedMask(currentDocument().timeline().state(),owner,currentDocument().frame().id))continue;if(!rows.group(row)&&!currentDocument().timeline().findCel(owner,currentDocument().frame().id))continue;}ids.push_back(rows.at(row)->id);}return ids;}

std::vector<std::string> Editor::visibilityModifierTargets()const{auto ids=visibilityVisibleTargets();auto selected=currentDocument().timelineSelection().layers;selected.insert(selected.end(),currentDocument().selectedGroupIds().begin(),currentDocument().selectedGroupIds().end());if(selected.size()>1)ids.erase(std::remove_if(ids.begin(),ids.end(),[&](const auto& id){return std::find(selected.begin(),selected.end(),id)==selected.end();}),ids.end());return ids;}

bool Editor::visibilityValue(const std::string& id)const{if(attachedMaskRow(id)){const auto* m=timeline::resolvedMask(currentDocument().timeline().state(),attachedMaskOwner(id),currentDocument().frame().id);return m&&m->visible;}if(const auto* g=currentDocument().findGroup(id))return g->visible;const auto& layers=currentDocument().timeline().state().layers;const auto it=std::find_if(layers.begin(),layers.end(),[&](const auto& layer){return layer.id==id;});return it!=layers.end() && it->visible;}

void Editor::finishVisibilityGesture(){if(!visibilityGesture_)return;visibilityGesture_.reset();if(visibilityGestureIdentity_==currentDocument().identity())currentDocument().commitVisibilityGesture();if(hasCapture())releaseMouse();refresh();}

void Editor::updateVisibilityGesture(const std::string& id){if(!visibilityGesture_ || visibilityGestureIdentity_!=currentDocument().identity())return;auto& gesture=*visibilityGesture_;const auto ids=visibilityVisibleTargets();const auto start=std::find(ids.begin(),ids.end(),gesture.start),end=std::find(ids.begin(),ids.end(),id);if(start==ids.end() || end==ids.end())return;const auto first=std::min(start,end),last=std::max(start,end);for(auto at=first;at<=last;++at)gesture.originals.emplace(*at,visibilityValue(*at));for(const auto& [key,value]:gesture.originals){const auto at=std::find(ids.begin(),ids.end(),key);currentDocument().previewVisibilityGesture(key,at>=first && at<=last?gesture.value:value);}refresh();}

void Editor::beginVisibilityGesture(const std::string& id,const ui::MouseMessage& mouse){
 if(attachedMaskRow(id)&&mouse.right()){showAttachedMaskMenu(attachedMaskOwner(id),currentDocument().frame().id);return;}

    if(!mouse.left() || pending_!=Pending::None)return;finishAutoLinkGesture();finishVisibilityGesture();if(visibilityGestureIdentity_!=currentDocument().identity()){visibilitySoloTarget_.clear();visibilitySoloOriginals_.clear();}visibilityGestureIdentity_=currentDocument().identity();const bool value=!visibilityValue(id);currentDocument().beginVisibilityGesture();

    if(mouse.altPressed()&&!attachedMaskRow(id)){const auto ids=visibilityModifierTargets();for(const auto& [key,original]:visibilitySoloOriginals_)currentDocument().previewVisibilityGesture(key,original);if(visibilitySoloTarget_==id){visibilitySoloTarget_.clear();visibilitySoloOriginals_.clear();}else{visibilitySoloOriginals_.clear();for(const auto& key:ids)visibilitySoloOriginals_.emplace(key,visibilityValue(key));for(const auto& key:ids)currentDocument().previewVisibilityGesture(key,key==id);visibilitySoloTarget_=id;}currentDocument().commitVisibilityGesture();refresh();return;}

    if(mouse.ctrlPressed()&&!attachedMaskRow(id)){for(const auto& key:visibilityModifierTargets())currentDocument().previewVisibilityGesture(key,value);currentDocument().commitVisibilityGesture();refresh();return;}

    visibilityGesture_=VisibilityGesture{id,value,{}};updateVisibilityGesture(id);manager()->setCapture(this,true);requestFocus();

  }

bool Editor::processVisibilityGesture(ui::Message* msg){
    if(advancedActive()&&msg->type()==ui::kMouseDownMessage)return false;if(!visibilityGesture_)return false;if(visibilityGestureIdentity_!=currentDocument().identity()){visibilityGesture_.reset();if(hasCapture())releaseMouse();return false;}if(!hasCapture() || msg->type()==ui::kFocusLeaveMessage){finishVisibilityGesture();return false;}if(msg->type()==ui::kMouseMoveMessage){const auto mouse=static_cast<ui::MouseMessage*>(msg);if(!mouse->left()){finishVisibilityGesture();return true;}const TimelineRows rows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_);for(std::size_t n=0;n<layerEyes_.size() && n+currentView().layers<rows.size();++n)if(layerEyes_[n]->timelineVisible && layerEyes_[n]->bounds().contains(mouse->position())){updateVisibilityGesture(rows.at(int(n)+currentView().layers)->id);break;}return true;}if(msg->type()==ui::kMouseUpMessage){finishVisibilityGesture();return true;}return false;}

std::vector<std::string> Editor::lockVisibleTargets()const{return TimelineRows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_).ids();}

std::vector<std::string> Editor::lockModifierTargets()const{auto ids=visibilityModifierTargets();ids.erase(std::remove_if(ids.begin(),ids.end(),[this](const auto& id){return attachedMaskRow(id);}),ids.end());return ids;}

bool Editor::lockValue(const std::string& id)const{if(attachedMaskRow(id)){const auto* m=timeline::resolvedMask(currentDocument().timeline().state(),attachedMaskOwner(id),currentDocument().frame().id);return m&&m->locked;}if(const auto* g=currentDocument().findGroup(id))return g->locked;const auto& layers=currentDocument().timeline().state().layers;const auto it=std::find_if(layers.begin(),layers.end(),[&](const auto& layer){return layer.id==id;});return it!=layers.end() && it->locked;}

void Editor::finishLockGesture(){if(!lockGesture_)return;lockGesture_.reset();if(lockGestureIdentity_==currentDocument().identity())currentDocument().commitLockGesture();if(hasCapture())releaseMouse();refresh();}

void Editor::updateLockGesture(const std::string& id){if(!lockGesture_ || lockGestureIdentity_!=currentDocument().identity())return;auto& gesture=*lockGesture_;const auto ids=lockVisibleTargets();const auto start=std::find(ids.begin(),ids.end(),gesture.start),end=std::find(ids.begin(),ids.end(),id);if(start==ids.end() || end==ids.end())return;const auto first=std::min(start,end),last=std::max(start,end);for(auto at=first;at<=last;++at)gesture.originals.emplace(*at,lockValue(*at));for(const auto& [key,value]:gesture.originals){const auto at=std::find(ids.begin(),ids.end(),key);currentDocument().previewLockGesture(key,at>=first && at<=last?gesture.value:value);}refresh();}

void Editor::beginLockGesture(const std::string& id,const ui::MouseMessage& mouse){if(attachedMaskRow(id)){if(mouse.right()){showAttachedMaskMenu(attachedMaskOwner(id),currentDocument().frame().id);return;}if(mouse.left()){const auto owner=attachedMaskOwner(id);if(!maskLayerControlsAvailable(owner,currentDocument().frame().id))return;const auto* slot=timeline::resolvedMask(currentDocument().timeline().state(),owner,currentDocument().frame().id);if(slot){const auto m=*slot;currentDocument().setAttachedMaskFlags(owner,currentDocument().frame().id,m.visible,!m.locked,m.moveWithOwner,m.autoLinkAnimationCels,&currentView().maskSlots);refresh();}}return;}

    if(!mouse.left() || pending_!=Pending::None)return;finishAutoLinkGesture();finishVisibilityGesture();finishLockGesture();if(lockGestureIdentity_!=currentDocument().identity()){lockSoloTarget_.clear();lockSoloOriginals_.clear();}lockGestureIdentity_=currentDocument().identity();const bool value=!lockValue(id);currentDocument().beginLockGesture();

    if(mouse.altPressed()){const auto ids=lockModifierTargets();for(const auto& [key,original]:lockSoloOriginals_)currentDocument().previewLockGesture(key,original);if(lockSoloTarget_==id){lockSoloTarget_.clear();lockSoloOriginals_.clear();}else{lockSoloOriginals_.clear();for(const auto& key:ids)lockSoloOriginals_.emplace(key,lockValue(key));for(const auto& key:ids)currentDocument().previewLockGesture(key,key==id);lockSoloTarget_=id;}currentDocument().commitLockGesture();refresh();return;}

    if(mouse.ctrlPressed()){for(const auto& key:lockModifierTargets())currentDocument().previewLockGesture(key,value);currentDocument().commitLockGesture();refresh();return;}

    lockGesture_=LockGesture{id,value,{}};updateLockGesture(id);manager()->setCapture(this,true);requestFocus();

  }

bool Editor::processLockGesture(ui::Message* msg){
    if(advancedActive()&&msg->type()==ui::kMouseDownMessage)return false;if(!lockGesture_)return false;if(lockGestureIdentity_!=currentDocument().identity()){lockGesture_.reset();if(hasCapture())releaseMouse();return false;}if(!hasCapture() || msg->type()==ui::kFocusLeaveMessage){finishLockGesture();return false;}if(msg->type()==ui::kMouseMoveMessage){const auto mouse=static_cast<ui::MouseMessage*>(msg);if(!mouse->left()){finishLockGesture();return true;}const TimelineRows rows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_);for(std::size_t n=0;n<layerLocks_.size() && n+currentView().layers<rows.size();++n)if(layerLocks_[n]->timelineVisible && layerLocks_[n]->bounds().contains(mouse->position())){updateLockGesture(rows.at(int(n)+currentView().layers)->id);break;}return true;}if(msg->type()==ui::kMouseUpMessage){finishLockGesture();return true;}return false;}

int Editor::timelineLabelWidth()const{

    const auto l=columnLayout(uiLogical(clientBounds()),2);if(timelineHidden_)return std::max(1,l.workW-10);int value=layerLabelWidth_.logical();

    const auto dock=docking_.groups[docking_.groupOf(2)].dock;

    if(docking_.custom && (dock==panels::Dock::Left || dock==panels::Dock::Right))value=std::min(value,std::max(40,l.workW-34));

    // Layout must not depend on child visibility: laf temporarily hides

    // widgets while painting their parent's background (Widget::paintEvent).

    constexpr int toolbarExtent=5+4*14+15+uiGap+2*14+15;

    return std::max(value,toolbarExtent);

  }

void Editor::setLayerLabelWidth(double physical){layerLabelWidth_.set(physical);if(!smoke_ && layerLabelReadable_)try{const auto path=palettePreferencePath().parent_path()/"layer-label-width.txt";std::filesystem::create_directories(path.parent_path());const auto value=std::to_string(layerLabelWidth_.physical);writeExportBytesAtomic(path,{value.begin(),value.end()});}catch(const std::exception& e){status_=U"图层列宽保存失败："+unicodeText(e.what());}layoutLayers();invalidateTimelineGrid();}

gfx::Rect Editor::layerLabelSeparatorBounds()const{const auto l=columnLayout(uiLogical(clientBounds()),2);const auto row=timelineRowViewport();return toDisplay(gfx::Rect(l.workX+5+timelineLabelWidth()-2,l.layerTop+timelineHeaderOffset(),4,timelineHeaderHeight()+row.h/uiScale)) & toDisplay(gfx::Rect(l.workX+5,l.layerTop+timelineHeaderOffset(),std::max(0,l.workW-10),timelineHeaderHeight()+row.h/uiScale));}

bool Editor::layerLabelHit(gfx::Point at)const{return !integratedFreeTileInstances() && documentOpen_ && !homeOpen_ && pending_==Pending::None && columnShown(2) && (topFloatingColumnAt(at)<0 || topFloatingColumnAt(at)==2) && layerLabelSeparatorBounds().contains(at) && !timelineBorderHit(at);}

bool Editor::processLayerLabelResize(ui::Message* msg){
    if(advancedActive()&&msg->type()==ui::kMouseDownMessage)return false;

    if((msg->type()==ui::kFocusEnterMessage || msg->type()==ui::kFocusLeaveMessage) && layerLabelSeparator_)invalidateTimelineGrid();

    if(layerLabelWidth_.dragging){

      if(!hasCapture() || msg->type()==ui::kFocusLeaveMessage || pending_!=Pending::None){layerLabelWidth_.finish();if(hasCapture())releaseMouse();return false;}

      if(msg->type()==ui::kMouseMoveMessage){setLayerLabelWidth(layerLabelWidth_.at(static_cast<ui::MouseMessage*>(msg)->position().x));return true;}

      if(msg->type()==ui::kMouseUpMessage && static_cast<ui::MouseMessage*>(msg)->left()){layerLabelWidth_.finish();if(hasCapture())releaseMouse();return true;}

    }

    if(msg->type()==ui::kKeyDownMessage && layerLabelSeparator_ && layerLabelSeparator_->hasFocus() && pending_==Pending::None){const auto key=static_cast<ui::KeyMessage*>(msg)->scancode();if(key==ui::kKeyLeft || key==ui::kKeyRight){setLayerLabelWidth(layerLabelWidth_.physical+(key==ui::kKeyLeft?-12:12));return true;}}

    if(msg->type()!=ui::kMouseDownMessage)return false;const auto mouse=static_cast<ui::MouseMessage*>(msg);if(!mouse->left() || !layerLabelHit(mouse->position()))return false;

    layerLabelSeparator_->requestFocus();layerLabelWidth_.begin(mouse->position().x);captureMouse();return true;

  }

void Editor::showCustomGridSettings(int verify){CustomGridDialog popup(font_,skin_,toolIcons_,currentDocument().customGrid(),[this](GridSettings settings){currentDocument().setCustomGrid(currentDocument().showCustomGrid(),settings);refresh();},preferencesLanguage(*this));popup.setDisplay(display(),false);popup.setBounds({bounds().center().x-100*uiScale,bounds().center().y-73*uiScale,200*uiScale,146*uiScale});ui::Timer timer(30,&popup);if(verify){timer.Tick.connect([&]{timer.stop();popup.smoke(verify==2);});timer.start();}popup.openWindowInForeground();requestFocus();}

bool Editor::persistAnimationSettings(){if(smoke_)return true;if(!animationSettingsReadable_){status_=U"动画设置源损坏，保存已禁用";return false;}try{animationprefs::save(palettePreferencePath().parent_path()/"animation-settings.json",{onion_,skipDisabledFrames_});persistIndependentThemeColors(*this,true);return true;}catch(const std::exception& e){status_=U"动画设置保存失败："+unicodeText(e.what());return false;}}

void Editor::showAnimationSettings(bool verify){animationprefs::Settings settings{onion_,skipDisabledFrames_};std::unique_ptr<AnimationSettingsDialog> popup;popup=std::make_unique<AnimationSettingsDialog>(font_,skin_,toolIcons_,assets_/"color-picker",settings,[&,this]{onion_=settings.onion;skipDisabledFrames_=settings.skipDisabledFrames;const bool saved=persistAnimationSettings();popup->setError(saved?U"":animationText(*this,animationSettingsReadable_?"native.animation.saveFailed":"native.animation.corrupt"));refresh();},preferencesLanguage(*this));popup->setDisplay(display(),false);auto r=animationSettingsGeometry_;if(r.isEmpty()){const int w=220*uiScale,h=popup->minimumDialogSize(w).h;r={bounds().center().x-w/2,bounds().center().y-h/2,w,h};}popup->setBounds(r);if(!animationSettingsReadable_)popup->setError(animationText(*this,"native.animation.corrupt"));ui::Timer timer(50,popup.get());if(verify){timer.Tick.connect([&]{timer.stop();popup->smoke();popup->closeWindow(nullptr);});timer.start();}popup->openWindowInForeground();animationSettingsGeometry_=popup->bounds();requestFocus();}

void Editor::showLayerQuickActions(bool verify){

    animationprefs::Settings panelAnimation{onion_,skipDisabledFrames_};
    std::unique_ptr<LayerQuickActionsDialog> popup;

    popup=std::make_unique<LayerQuickActionsDialog>(font_,skin_,toolIcons_,layerQuickActions_,[this](const std::string& id){return menuCommands_.connected(id);},[&,this]{try{if(!smoke_)layerquick::save(palettePreferencePath().parent_path()/"layer-quick-actions.json",layerQuickActions_);popup->setError({});}catch(const std::exception&){popup->setError(animationText(*this,"native.animation.saveFailed"));}refresh();},preferencesLanguage(*this));

    popup->setDensity(timelineDensity_,[this](int value){setTimelineDensity(value);});
    auto saveSide=[this](bool next){if(!smoke_){if(!layerSideDockReadable_)throw std::runtime_error(utf8Text(animationText(*this,"native.layerSettings.sideCorrupt")));const std::string value=next?"true\n":"false\n";writeExportBytesAtomic(palettePreferencePath().parent_path()/"layer-side-dock-auto-hide.txt",{value.begin(),value.end()});}layerSideDockAutoHide_=next;refresh();};
    popup->setPanelSettings(toolIcons_,timelineHidden_,layerSideDockAutoHide_,[&,this](bool hidden){try{setTimelineHidden(hidden);popup->setError({});}catch(const std::exception& e){popup->setError(unicodeText(e.what()));throw;}},[&,saveSide](bool value){try{saveSide(value);popup->setError({});}catch(const std::exception& e){popup->setError(unicodeText(e.what()));throw;}},panelAnimation,assets_/"color-picker",[&,this]{onion_=panelAnimation.onion;skipDisabledFrames_=panelAnimation.skipDisabledFrames;const bool saved=persistAnimationSettings();popup->setError(saved?U"":animationText(*this,"native.layerSettings.animationSave"));refresh();},[&,this,saveSide]{try{saveSide(true);setTimelineHidden(false);setTimelineDensity(0);panelAnimation={};onion_={};skipDisabledFrames_=true;if(!persistAnimationSettings())throw std::runtime_error(utf8Text(animationText(*this,"native.layerSettings.animationSave")));popup->setError({});refresh();}catch(const std::exception& e){popup->setError(unicodeText(e.what()));throw;}},preferencesLanguage(*this));


    popup->setDisplay(display(),false);popup->setQuickGeometry(layerQuickDialogGeometry_);gfx::Rect r;try{if(!smoke_){std::ifstream in(palettePreferencePath().parent_path()/"layer-settings-layout-v16.txt");int x,y,w,h;if(in>>x>>y>>w>>h)r={x,y,std::clamp(w,280*uiScale,640*uiScale),std::clamp(h,227*uiScale,760*uiScale)};}}catch(const std::exception&){popup->setError(animationText(*this,"native.layerSettings.layoutRead"));}const auto minimum=popup->minimumDialogSize(r.w);if(r.isEmpty())r={bounds().center().x-minimum.w/2,bounds().center().y-minimum.h/2,minimum.w,minimum.h};r.w=std::max(r.w,minimum.w);r.h=std::max(r.h,minimum.h);popup->setBounds(r);

    ui::Timer timer(50,popup.get());if(verify){timer.Tick.connect([&]{timer.stop();popup->smoke();popup->closeWindow(nullptr);});timer.start();}

    popup->openWindowInForeground();layerQuickDialogGeometry_=popup->quickGeometry();if(!smoke_)try{auto saveGeometry=[this](const char* name,gfx::Rect box){if(box.isEmpty())return;const auto text=std::to_string(box.x)+" "+std::to_string(box.y)+" "+std::to_string(box.w)+" "+std::to_string(box.h);writeExportBytesAtomic(palettePreferencePath().parent_path()/name,{text.begin(),text.end()});};saveGeometry("layer-settings-layout-v16.txt",popup->mainGeometry());saveGeometry("layer-quick-actions-layout-v1.txt",layerQuickDialogGeometry_);}catch(const std::exception&){status_=animationText(*this,"native.layerSettings.layoutSave");}requestFocus();

  }

bool Editor::enabledTimelineAction(std::size_t i) const {return pending_==Pending::None && (i<=6 || (i==7 && currentDocument().timeline().state().frames.size()>1) || i==8);}

void Editor::toolbarSelectFrame(std::size_t index){currentDocument().selectFrameHeader(currentDocument().timeline().state().frames.at(index).id,0,currentPlayback().playing);markFrameSelection();if(currentPlayback().playing)retargetTagPlayback();refresh();}

void Editor::toolbarStepFrame(int direction){const auto count=currentDocument().timeline().state().frames.size();const auto at=currentDocument().activeFrameIndex();toolbarSelectFrame(direction>0?(at+1)%count:(at?at-1:0));}

namespace {
// Canonical mask focus includes empty slots, which have no active mask ID.
std::string navigationMaskOwner(const Document& value,const std::vector<Document::MaskSlotKey>& slots,const std::optional<Document::MaskSlotKey>& anchor){
 if(!slots.empty())return anchor?anchor->first:slots.back().first;
 if(!value.timelineSelection().maskRows.empty())return value.timelineSelection().maskRows.back();
 if(!value.activeMaskId().empty())for(const auto& slot:value.timeline().state().masks)if(slot.mask.id==value.activeMaskId())return slot.ownerId;
 return {};
}
}
void Editor::keyboardStepFrame(int direction){if(timelineHidden_)return;

    if(currentPlayback().playing){currentPlayback().playing=false;refresh();return;}currentDocument().commitFloatingPaste();if(currentDocument().timeline().state().frames.size()<2)return;
    const auto maskOwner=navigationMaskOwner(currentDocument(),currentView().maskSlots,currentView().maskAnchor);
    const auto target=timeline::stepFrameId(currentDocument().timeline().state(),currentDocument().frame().id,direction,currentPlayback().tagMode,skipDisabledFrames_);
    if(!maskOwner.empty()){
      // stepAnimationCell snapshots the row before stepAnimationFrame clears
      // explicit selection, then replaces the destination mask-cell selection.
      selectMaskSlot(maskOwner,target.empty()?currentDocument().frame().id:target);return;
    }
    if(!target.empty() && target!=currentDocument().frame().id){currentDocument().clearTimelineSelection();clearTimelineRowSelection();currentDocument().selectFrame(target);}const auto* slot=currentDocument().timeline().findCel(currentDocument().layer().id,currentDocument().frame().id);if(slot)currentDocument().selectTimelineCel(slot->id);currentView().frameSelection=false;timelineSelectionIdentity_=currentDocument().identity();currentView().guides=true;paletteFocused_=false;refresh();

  }

bool Editor::celNavigationKey(ui::KeyScancode key){return key==ui::kKeyLeft || key==ui::kKeyRight || key==ui::kKeyUp || key==ui::kKeyDown;}

bool Editor::celNavigationBlocked() const {

    if(!documentOpen_ || homeOpen_ || pending_!=Pending::None || currentDocument().selection() || currentDocument().active() || timelineGesture_.kind || navigation_.pan_.active || selectionDragging_ || floatingDragging_ || shapeDragging_ || gradientDragging_ || gradientPending_ || fillDragging_ || eyedropperGesture_.active())return true;

    auto manager=ui::Manager::getDefault();auto focus=manager->getFocus();

    if(dynamic_cast<ui::Entry*>(focus))return true;

    if(focus){auto ancestor=focus;while(ancestor && ancestor!=this)ancestor=ancestor->parent();if(!ancestor)return true;}

    for(auto child:menuBar_->children())if(auto item=dynamic_cast<ui::MenuItem*>(child))if(item->hasSubmenuOpened())return true;

    return manager->getForegroundWindow() && manager->getForegroundWindow()!=window();

  }

void Editor::stopCelNavigation(){heldCelNavigation_.clear();celNavigationTimer_.stop();}

void Editor::releaseCelNavigation(ui::KeyScancode key){heldCelNavigation_.erase(std::remove_if(heldCelNavigation_.begin(),heldCelNavigation_.end(),[key](const auto& held){return held.key==key;}),heldCelNavigation_.end());if(heldCelNavigation_.empty())celNavigationTimer_.stop();}

void Editor::navigateCel(ui::KeyScancode key){
 if(celNavigationBlocked())return;if(currentPlayback().playing){currentPlayback().playing=false;refresh();return;}
 if(key==ui::kKeyLeft||key==ui::kKeyRight){if(currentDocument().timeline().state().frames.size()>1)keyboardStepFrame(key==ui::kKeyLeft?-1:1);return;}
 TimelineRows owners(currentDocument().timeline(),currentDocument().collapsedGroupIds(),false),visible(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_);
 std::vector<std::string> order;
 // animationLayerPanelSelectionRows puts masks before their owner; native
 // display order differs, so navigation must not use display indices directly.
 for(int r=0;r<owners.size();++r){const auto id=owners.owner(r);if(!timelineHidden_&&visible.index(TimelineRows::maskRowId(id))>=0)order.push_back(TimelineRows::maskRowId(id));order.push_back(id);}
 const auto maskOwner=navigationMaskOwner(currentDocument(),currentView().maskSlots,currentView().maskAnchor);
 std::string focus=!maskOwner.empty()?TimelineRows::maskRowId(maskOwner):currentView().virtualAnchor?currentView().virtualAnchor->rowId:currentDocument().selectedGroupId()?*currentDocument().selectedGroupId():currentDocument().layer().id;
 auto at=std::find(order.begin(),order.end(),focus);if(at==order.end())at=std::find(order.begin(),order.end(),currentDocument().layer().id);
 const int direction=key==ui::kKeyUp?-1:1,current=at==order.end()?(direction>0?-1:int(order.size())):int(at-order.begin());
 for(int next=current+direction;next>=0&&next<int(order.size());next+=direction){
  const int row=visible.index(order[next]);if(visible.mask(row)){currentDocument().commitFloatingPaste();selectMaskTimelineRow(row,int(currentDocument().activeFrameIndex()));return;}
  if(currentDocument().findGroup(order[next]))continue;const auto* cel=currentDocument().timeline().findCel(order[next],currentDocument().frame().id);if(!cel)continue;
  const auto id=cel->id;currentDocument().commitFloatingPaste();currentView().maskSlots.clear();currentView().maskAnchor.reset();currentDocument().exitAttachedMask();currentDocument().restoreTimelineRowSelection({},{});currentDocument().selectTimelineCel(id);currentView().virtualSlots.clear();currentView().virtualAnchor.reset();clearTimelineRowSelection();currentView().frameSelection=false;timelineSelectionIdentity_=currentDocument().identity();currentView().guides=true;paletteFocused_=false;refresh();return;
 }
}

void Editor::pressCelNavigation(ui::KeyScancode key,std::chrono::steady_clock::time_point now){

    if(std::any_of(heldCelNavigation_.begin(),heldCelNavigation_.end(),[key](const auto& held){return held.key==key;}))return;

    celNavigationIdentity_=currentDocument().identity();heldCelNavigation_.push_back({key,now+std::chrono::milliseconds(280)});navigateCel(key);celNavigationTimer_.start();

  }

void Editor::celNavigationTick(std::chrono::steady_clock::time_point now){

    if(celNavigationIdentity_!=currentDocument().identity() || celNavigationBlocked()){stopCelNavigation();return;}

    // Legacy Map iteration retains insertion order when several arrow keys are held.

    for(auto& held:heldCelNavigation_)if(now>=held.nextAt){navigateCel(held.key);held.nextAt=now+std::chrono::milliseconds(held.key==ui::kKeyLeft || held.key==ui::kKeyRight?50:120);}

  }

bool Editor::canDeleteWorkspaceContent() const {return currentDocument().selection().has_value() || currentDocument().floating() || !currentDocument().timelineSelection().cels.empty() || !currentDocument().selectedFrames().empty() || currentDocument().canDeleteLayers();}

void Editor::deleteWorkspaceContent(bool keyboard){

    currentPlayback().playing=false;cancelStroke();

    if(keyboard && paletteFocused_){currentDocument().deletePaletteColors(currentDocument().palette().selected);refresh();return;}

    // Legacy animation delete selection takes precedence over a stale canvas selection.
    if(!currentView().maskSlots.empty()||!currentDocument().timelineSelection().maskRows.empty()){deleteTimelineItems();return;}

    if(currentDocument().selection() || currentDocument().floating()){
      const bool paintPixelBlocked=currentDocument().tilemapPaintSelectionDeleteBlocked();
      currentDocument().deleteSelectedPixels();
      if(paintPixelBlocked)status_=U"请在瓦片集中选择新增、绘制或修改模式；其他像素操作需先栅格化图层。";
    }

    else if(!currentView().maskSlots.empty()||!currentDocument().timelineSelection().maskRows.empty()){deleteTimelineItems();return;}

    else if(!currentDocument().timelineSelection().cels.empty()){currentDocument().deleteSelectedCels();clearTimelineRowSelection();}

    else if(!currentDocument().selectedFrames().empty()){currentDocument().deleteSelectedFrames();currentView().frameSelection=false;clearTimelineRowSelection();}

    else if(keyboard && (!currentDocument().timelineSelection().layers.empty()||currentDocument().hasSelectedGroups()))currentDocument().deleteSelectedLayers();

    else if(keyboard){const auto* slot=currentDocument().timeline().findCel(currentDocument().layer().id,currentDocument().frame().id);if(slot){currentDocument().selectTimelineCel(slot->id);currentDocument().deleteSelectedCels();clearTimelineRowSelection();}}

    else currentDocument().deleteLayer();

    timelineSelectionIdentity_=currentDocument().identity();refresh();

  }

void Editor::seekFrame(std::size_t index) {currentDocument().clearTimelineSelection();clearTimelineRowSelection();currentDocument().clearFrameSelection();currentPlayback().loop={};currentView().frameSelection=false;currentPlayback().playing=false;currentDocument().selectFrame(currentDocument().timeline().state().frames.at(index).id);refresh();}

void Editor::createLayer(){currentPlayback().playing=false;currentDocument().addLayer();clearTimelineRowSelection();currentView().frameSelection=false;timelineSelectionIdentity_=currentDocument().identity();currentView().guides=true;paletteFocused_=false;refresh();}

void Editor::deleteTimelineItems(){if(!currentView().maskSlots.empty()||!currentDocument().timelineSelection().maskRows.empty()){if(currentDocument().deleteAttachedMasks(currentView().maskSlots))currentView().maskSlots.clear();else status_=U"未删除蒙版，请检查所属图层或图层组是否锁定";refresh();return;}currentPlayback().playing=false;cancelStroke();try{if(!currentDocument().timelineSelection().cels.empty())currentDocument().deleteSelectedCels(true);else{const auto count=currentDocument().timeline().state().frames.size();currentDocument().deleteSelectedFrames(true);if(currentDocument().timeline().state().frames.size()!=count){currentView().pivot.reset();currentView().pivotMask.reset();currentView().freeTransform=false;}}clearTimelineRowSelection();currentView().frameSelection=false;timelineSelectionIdentity_=currentDocument().identity();refresh();}catch(const std::exception& e){showSaveError(e);}}

void Editor::frameAction(int kind) {currentPlayback().playing=false;try{if(kind==2)currentDocument().deleteSelectedFrames();else {currentDocument().addFrame(kind==1);currentView().pivot.reset();currentView().pivotMask.reset();currentView().freeTransform=false;clearTimelineRowSelection();currentView().frameSelection=false;timelineSelectionIdentity_=currentDocument().identity();}refresh();}catch(const std::exception& e){showSaveError(e);}}

double Editor::normalizedPlaybackRate(double value){for(double rate:{.25,.5,1.,1.5,2.,3.})if(value==rate)return rate;return 1;}

std::chrono::steady_clock::duration Editor::playbackFrameDelay() const {return std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double,std::milli>(currentDocument().frame().duration/currentPlayback().rate));}

void Editor::readPlaybackPreferences(std::istream& in){double rate=1;int back=0;if(!(in>>rate>>back))throw std::runtime_error("Invalid animation playback preferences");savedPlaybackRate_=currentPlayback().rate=normalizedPlaybackRate(rate);savedPlaybackReturnToStart_=currentPlayback().returnToStart=back==1;std::string mode; savedPlaybackMode_.reset();if(in>>mode)if(mode=="once" || mode=="all" || mode=="tag")savedPlaybackMode_=mode;workspace::initializePlaybackMode(currentPlayback(),currentDocument(),savedPlaybackMode_);}

void Editor::writePlaybackPreferences(std::ostream& out)const{out<<savedPlaybackRate_<<' '<<savedPlaybackReturnToStart_<<' '<<savedPlaybackMode_.value_or("-");}

void Editor::savePlaybackPreferences(){if(smoke_)return;try{const auto path=palettePreferencePath().parent_path()/"animation-playback.txt";std::filesystem::create_directories(path.parent_path());std::ofstream out(path);writePlaybackPreferences(out);out.close();if(!out)throw std::runtime_error("Cannot save animation playback preferences");}catch(const std::exception& e){status_=U"播放偏好保存失败："+unicodeText(e.what());}}

void Editor::setPlaybackRate(double rate){savedPlaybackRate_=currentPlayback().rate=normalizedPlaybackRate(rate);if(currentPlayback().playing)currentPlayback().due=std::chrono::steady_clock::now()+playbackFrameDelay();savePlaybackPreferences();refresh();}

void Editor::completePlayback(bool once){currentPlayback().playing=false;currentPlayback().loop={};currentPlayback().tagCycle.clear();if(currentPlayback().returnToStart&&!currentPlayback().startFrame.empty()){const auto& frames=currentDocument().timeline().state().frames;if(std::any_of(frames.begin(),frames.end(),[this](const auto& f){return f.id==currentPlayback().startFrame;}))currentDocument().selectFrame(currentPlayback().startFrame,AnimationFrameOrigin::Playback);}else if(once){const auto& frames=currentDocument().timeline().state().frames;const auto first=std::find_if(frames.begin(),frames.end(),[](const auto& f){return !f.disabled;});if(first!=frames.end())currentDocument().selectFrame(first->id,AnimationFrameOrigin::Playback);}currentPlayback().startFrame.clear();}

void Editor::setPlaybackLoopMode(bool loop){currentPlayback().mode=loop?"all":"once";savedPlaybackMode_=currentPlayback().mode;savePlaybackPreferences();currentPlayback().tagMode=false;currentPlayback().tagCycle.clear();currentPlayback().loop={};currentDocument().setAnimationLoop(loop);if(currentPlayback().playing){currentPlayback().identity=currentDocument().identity();currentPlayback().revision=currentDocument().revision();}refresh();}

void Editor::playOnceMode(){setPlaybackLoopMode(false);}

void Editor::showPlaybackMenu(){PixelMenu menu(skin_);auto toggle=new PixelMenuItem(font_,skin_,currentPlayback().playing?U"暂停":U"播放");toggle->iconSkin=&toolIcons_;toggle->icon=currentPlayback().playing?"playback-pause":"playback-play";toggle->Click.connect([this]{togglePlayback();});menu.addChild(toggle);menu.addChild(new PixelMenuSeparator(skin_));const double rates[]{.25,.5,1,1.5,2,3};const char32_t* labels[]{U"0.25×",U"0.5×",U"1×",U"1.5×",U"2×",U"3×"};for(int i=0;i<6;++i){auto item=new PixelMenuItem(font_,skin_,labels[i]);item->checked=[this,rate=rates[i]]{return currentPlayback().rate==rate;};item->Click.connect([this,rate=rates[i]]{setPlaybackRate(rate);});menu.addChild(item);}menu.addChild(new PixelMenuSeparator(skin_));{auto item=new PixelMenuItem(font_,skin_,U"播放一次");item->checked=[this]{return currentPlayback().mode=="once";};item->Click.connect([this]{playOnceMode();});menu.addChild(item);}{auto item=new PixelMenuItem(font_,skin_,U"循环全部");item->checked=[this]{return currentPlayback().mode=="all";};item->Click.connect([this]{setPlaybackLoopMode(true);});menu.addChild(item);}{auto item=new PixelMenuItem(font_,skin_,U"循环当前段");item->checked=[this]{return currentPlayback().tagMode;};item->Click.connect([this]{setPlaybackTagMode();});menu.addChild(item);}auto back=new PixelMenuItem(font_,skin_,U"播放完成后返回起点");back->checked=[this]{return currentPlayback().returnToStart;};back->Click.connect([this]{savedPlaybackReturnToStart_=currentPlayback().returnToStart=!currentPlayback().returnToStart;savePlaybackPreferences();refresh();});menu.addChild(back);const auto at=timelineInactive_[2]->bounds();menu.showPopup({at.x,at.y2()},display());requestFocus();}

const timeline::LoopSection* Editor::playbackSection(const std::string& id)const{for(const auto& section:currentDocument().timeline().state().loopSections)if(section.id==id)return &section;return nullptr;}

bool Editor::playbackSectionContains(const timeline::LoopSection& section,const std::string& frame)const{const auto& state=currentDocument().timeline().state();const auto range=timeline::loopRange(state,section);for(int i=range.start;i>=0 && i<=range.end;++i)if(state.frames[i].id==frame)return true;return false;}

bool Editor::installPlaybackSection(const timeline::LoopSection& section,bool seek){const auto sequence=timeline::loopPlaybackFrames(currentDocument().timeline().state(),section);if(sequence.empty())return false;currentPlayback().loop={{section.id,0,{}},{},!section.repeatCount};if(seek)currentDocument().selectFrame(sequence.front(),AnimationFrameOrigin::Playback);currentPlayback().observedFrame=currentDocument().frame().id;return true;}

std::string Editor::nextTagFrame(const std::string& frame)const{const auto& frames=currentDocument().timeline().state().frames;int at=-1;for(int i=0;i<int(frames.size());++i)if(frames[i].id==frame)at=i;for(int n=1;n<=int(frames.size());++n){const auto& next=frames[(at+n)%frames.size()];if(!next.disabled)return next.id;}return {};}

void Editor::setPlaybackTagMode(){savedPlaybackMode_="tag";savePlaybackPreferences();currentPlayback().mode="tag";if(currentPlayback().tagMode && (!currentPlayback().playing || currentPlayback().loop.repeatIndefinitely))return;currentPlayback().tagMode=true;if(currentPlayback().playing){currentPlayback().loop={};currentPlayback().tagCycle.clear();const auto* section=timeline::loopAtFrame(currentDocument().timeline().state(),currentDocument().frame().id);if(!section || !installPlaybackSection(*section,true))currentPlayback().playing=false;else if(section->repeatCount)currentPlayback().tagCycle=section->id;}currentPlayback().observedFrame=currentDocument().frame().id;refresh();}

void Editor::retargetTagPlayback(){if(!currentPlayback().playing || !currentPlayback().tagMode)return;currentPlayback().loop={};currentPlayback().tagCycle.clear();const auto* section=timeline::loopAtFrame(currentDocument().timeline().state(),currentDocument().frame().id);if(section)installPlaybackSection(*section,false);currentPlayback().observedFrame=currentDocument().frame().id;}

bool Editor::continueTagPlayback(const std::string& next){if(next.empty())return false;const auto* cycle=playbackSection(currentPlayback().tagCycle);if(!currentPlayback().tagCycle.empty() && !cycle)return false;if(cycle && playbackSectionContains(*cycle,next))return installPlaybackSection(*cycle,true);if(cycle){const auto* section=timeline::loopAtFrame(currentDocument().timeline().state(),next);if(section && section->repeatCount)return installPlaybackSection(*section,true);currentPlayback().loop={};}currentDocument().selectFrame(next,AnimationFrameOrigin::Playback);return true;}

void Editor::startLoopPlayback(const std::string& id){currentDocument().commitFloatingPaste();cancelStroke();currentPlayback().startFrame=currentDocument().frame().id;const auto& state=currentDocument().timeline().state();const auto it=std::find_if(state.loopSections.begin(),state.loopSections.end(),[&](const auto& section){return section.id==id;});if(it==state.loopSections.end())return;const auto sequence=timeline::loopPlaybackFrames(state,*it);if(sequence.empty())return;currentPlayback().loop={{id,0,{}},{},!it->repeatCount};currentPlayback().tagCycle=currentPlayback().tagMode && it->repeatCount?id:std::string{};currentDocument().clearTimelineSelection();clearTimelineRowSelection();currentDocument().clearFrameSelection();currentView().frameSelection=false;currentDocument().selectFrame(sequence.front(),AnimationFrameOrigin::Playback);currentPlayback().observedFrame=currentDocument().frame().id;currentPlayback().playing=true;currentPlayback().identity=currentDocument().identity();currentPlayback().revision=currentDocument().revision();currentPlayback().due=std::chrono::steady_clock::now()+playbackFrameDelay();refresh();}

void Editor::updateFramesDisabled(bool disabled,bool toggle){

    if(!currentDocument().setSelectedFramesDisabled(disabled,toggle)){refresh();return;}

    if(currentPlayback().playing){currentPlayback().revision=currentDocument().revision();if(nextTagFrame(currentDocument().frame().id).empty()){currentPlayback().playing=false;currentPlayback().loop={};currentPlayback().tagCycle.clear();}else if(currentDocument().frame().disabled){currentPlayback().due=std::chrono::steady_clock::now();playbackTick();}}

    refresh();

  }

void Editor::applyScriptPlayback(Document& target,const script::PlaybackRequest& request){
 if(&target!=&currentDocument()||!documentOpen_||homeOpen_)throw std::logic_error("Lua playback document is not active");
 auto clear=[&]{currentPlayback().playing=false;currentPlayback().loop={};currentPlayback().tagCycle.clear();currentPlayback().startFrame.clear();currentPlayback().observedFrame=currentDocument().frame().id;};
 if(request.kind==script::PlaybackRequest::Kind::LoopChanged){if(currentPlayback().loop.current.sectionId==request.loopId||currentPlayback().tagCycle==request.loopId){clear();refresh();}return;}
 if(request.kind==script::PlaybackRequest::Kind::PlayLoop){
  currentDocument().commitFloatingPaste();cancelStroke();
  if(!request.section||request.firstFrameId.empty()){clear();refresh();return;}
  const auto& section=*request.section;currentPlayback().startFrame=currentDocument().frame().id;currentPlayback().loop={{section.id,0,{}},{},!section.repeatCount};currentPlayback().tagCycle=currentPlayback().tagMode&&section.repeatCount?section.id:std::string{};
  currentDocument().clearTimelineSelection();clearTimelineRowSelection();currentDocument().clearFrameSelection();currentView().frameSelection=false;currentDocument().selectFrame(request.firstFrameId,AnimationFrameOrigin::Playback);currentPlayback().playing=true;
  currentPlayback().identity=currentDocument().identity();currentPlayback().revision=currentDocument().revision();currentPlayback().observedFrame=currentDocument().frame().id;currentPlayback().due=std::chrono::steady_clock::now()+playbackFrameDelay();refresh();return;
 }
 if(request.kind==script::PlaybackRequest::Kind::SetPlaying&&currentPlayback().playing!=request.playing){const bool hidden=timelineHidden_;timelineHidden_=false;try{togglePlayback();}catch(...){timelineHidden_=hidden;throw;}timelineHidden_=hidden;}
}

void Editor::togglePlayback(){if(timelineHidden_)return;const bool next=!currentPlayback().playing;if(next)currentDocument().commitFloatingPaste();cancelStroke();currentPlayback().playing=next;if(currentPlayback().playing && nextTagFrame(currentDocument().frame().id).empty()){currentPlayback().playing=false;currentPlayback().loop={};currentPlayback().tagCycle.clear();}if(currentPlayback().playing){const bool paused=!currentPlayback().loop.current.sectionId.empty() && currentPlayback().identity==currentDocument().identity() && currentPlayback().revision==currentDocument().revision() && playbackSection(currentPlayback().loop.current.sectionId) && playbackSectionContains(*playbackSection(currentPlayback().loop.current.sectionId),currentDocument().frame().id);if(!paused){currentPlayback().startFrame=currentDocument().frame().id;currentPlayback().loop={};currentPlayback().tagCycle.clear();if(currentPlayback().tagMode){const auto* section=timeline::loopAtFrame(currentDocument().timeline().state(),currentDocument().frame().id);if(section){if(!installPlaybackSection(*section,true))currentPlayback().playing=false;else if(section->repeatCount)currentPlayback().tagCycle=section->id;}else if(currentDocument().frame().disabled){const auto nextFrame=nextTagFrame(currentDocument().frame().id);if(nextFrame.empty())currentPlayback().playing=false;else currentDocument().selectFrame(nextFrame,AnimationFrameOrigin::Playback);}}else{const auto& frames=currentDocument().timeline().state().frames;auto first=std::find_if(frames.begin(),frames.end(),[](const auto& f){return !f.disabled;});if(first==frames.end())currentPlayback().playing=false;else if(currentPlayback().mode=="once")currentDocument().selectFrame(first->id,AnimationFrameOrigin::Playback);else if(currentDocument().frame().disabled)currentDocument().selectFrame(nextTagFrame(currentDocument().frame().id),AnimationFrameOrigin::Playback);}}currentDocument().clearTimelineSelection();clearTimelineRowSelection();currentDocument().clearFrameSelection();currentView().frameSelection=false;currentPlayback().identity=currentDocument().identity();currentPlayback().revision=currentDocument().revision();currentPlayback().due=std::chrono::steady_clock::now()+playbackFrameDelay();}currentPlayback().observedFrame=currentDocument().frame().id;refresh();}

void Editor::playbackTick(){if(!currentPlayback().playing)return;if(pending_!=Pending::None || currentDocument().active() || currentPlayback().identity!=currentDocument().identity() || currentPlayback().revision!=currentDocument().revision()){currentPlayback().playing=false;currentPlayback().loop={};currentPlayback().tagCycle.clear();refresh();return;}const auto now=std::chrono::steady_clock::now();bool moved=false;int count=0;while(now>=currentPlayback().due && currentPlayback().playing && ++count<=10000){if(!currentPlayback().loop.current.sectionId.empty()){const auto* section=playbackSection(currentPlayback().loop.current.sectionId);const auto end=section?section->endFrameId:std::string{};const bool finite=section && section->repeatCount && !currentPlayback().loop.repeatIndefinitely;const auto step=timeline::advanceLoopPlayback(currentDocument().timeline().state(),currentPlayback().loop,currentDocument().frame().id);if(step.completed){if(!section){currentPlayback().playing=false;break;}if(currentPlayback().tagMode && finite){if(!continueTagPlayback(nextTagFrame(end))){currentPlayback().playing=false;break;}}else{completePlayback(false);moved=true;break;}}else currentDocument().selectFrame(step.frameId,AnimationFrameOrigin::Playback);}else if(currentPlayback().tagMode){if(!continueTagPlayback(nextTagFrame(currentDocument().frame().id))){currentPlayback().playing=false;break;}}else{const auto& frames=currentDocument().timeline().state().frames;auto index=currentDocument().activeFrameIndex()+1;while(index<frames.size() && frames[index].disabled)++index;if(index==frames.size()){if(currentPlayback().mode=="once"){completePlayback(true);moved=true;break;}index=0;while(index<frames.size() && frames[index].disabled)++index;}if(index==frames.size()){currentPlayback().playing=false;break;}currentDocument().selectFrame(frames[index].id,AnimationFrameOrigin::Playback);}currentPlayback().observedFrame=currentDocument().frame().id;currentPlayback().due+=playbackFrameDelay();moved=true;}if(moved)refresh(static_cast<RefreshScope>(unsigned(RefreshScope::Canvas)|unsigned(RefreshScope::Timeline)|unsigned(RefreshScope::Tools)|unsigned(RefreshScope::Commands)));}

void Editor::openLoopEditor(const std::string& id){currentPlayback().playing=false;cancelStroke();timeline::LoopSection draft;const auto& state=currentDocument().timeline().state();if(!id.empty()){const auto it=std::find_if(state.loopSections.begin(),state.loopSections.end(),[&](const auto& section){return section.id==id;});if(it==state.loopSections.end())return;draft=*it;}else{int n=1;for(;;++n){draft.name=loopDefaultName(*this,n);if(std::none_of(state.loopSections.begin(),state.loopSections.end(),[&](const auto& section){return section.name==draft.name;}))break;}auto selected=currentDocument().selectedFrames();if(selected.empty())selected={currentDocument().frame().id};int left=int(state.frames.size()),right=0;for(int i=0;i<int(state.frames.size());++i)if(std::find(selected.begin(),selected.end(),state.frames[i].id)!=selected.end()){left=std::min(left,i);right=i;}draft.startFrameId=state.frames[left].id;draft.endFrameId=state.frames[right].id;}loopDraft_=draft;static_cast<PixelDropdown*>(loopDirection_)->setOptions({loopDirectionText(*this,0),loopDirectionText(*this,1),loopDirectionText(*this,2),loopDirectionText(*this,3)});loopRepeat_->caption=loopText(*this,"timeline.loopSectionRepeatCount");const auto range=timeline::loopRange(state,draft);loopInputs_[0]->setText(utf8Text(draft.name));loopInputs_[1]->setText(std::to_string(range.start+1));loopInputs_[2]->setText(std::to_string(range.end+1));loopFinite_=bool(draft.repeatCount);for(int i=1;i<4;++i){auto input=static_cast<LoopNumberEntry*>(loopInputs_[i]);input->maximum=i==3?9999:int(state.frames.size());input->setValue(i==1?range.start+1:i==2?range.end+1:draft.repeatCount.value_or(1));}updateLoopRepeat();updateLoopDirection();pending_=Pending::LoopSection;for(auto input:loopInputs_)input->setVisible(true);loopDirection_->setVisible(true);loopRepeat_->setVisible(true);menuBar_->setEnabled(false);discard_->caption=loopText(*this,"common.save");discard_->setVisible(true);keep_->caption=loopText(*this,"common.cancel");keep_->setVisible(true);dialogClose_->setVisible(true);refresh();loopInputs_[0]->requestFocus();loopInputs_[0]->selectAllText();}

void Editor::updateLoopDirection(){const char* directions[]{"forward","reverse","ping-pong","ping-pong-reverse"};for(int i=0;i<4;++i)if(loopDraft_->direction==directions[i])static_cast<PixelDropdown*>(loopDirection_)->setSelectedIndex(i);}

void Editor::updateLoopRepeat(){if(!loopRepeat_)return;loopRepeat_->active=loopFinite_;loopRepeat_->icon=loopFinite_?"checkboxChecked":"checkboxUnchecked";loopInputs_[3]->setEnabled(loopFinite_);if(!loopFinite_)loopInputs_[3]->setText(utf8Text(loopText(*this,"timeline.loopSectionInfiniteShort")));invalidate();}

void Editor::toggleLoopRepeat(){loopFinite_=!loopFinite_;static_cast<LoopNumberEntry*>(loopInputs_[3])->setValue(1);updateLoopRepeat();}

std::u32string Editor::loopDisplayName()const{const auto raw=unicodeText(loopInputs_[0]->text());const auto name=javascriptTrim(raw);return name.empty()?loopDefaultName(*this,1):std::u32string(name.substr(0,64));}

std::pair<int,int> Editor::loopDisplayRange()const{const int count=int(currentDocument().timeline().state().frames.size());const int a=int(std::trunc(std::clamp(static_cast<LoopNumberEntry*>(loopInputs_[1])->value,1.0,double(count)))),b=int(std::trunc(std::clamp(static_cast<LoopNumberEntry*>(loopInputs_[2])->value,1.0,double(count))));return {std::min(a,b),std::max(a,b)};}

bool Editor::commitLoopEditor(){try{for(int i=1;i<4;++i)if(i!=3 || loopFinite_)static_cast<LoopNumberEntry*>(loopInputs_[i])->commitValue();auto draft=*loopDraft_;auto integer=[&](int index,int limit){const auto text=loopInputs_[index]->text();std::size_t used=0;const double raw=std::stod(text,&used);if(used!=text.size() || !std::isfinite(raw))throw std::invalid_argument("Loop field");return int(std::trunc(std::clamp(raw,1.0,double(limit))));};const int count=int(currentDocument().timeline().state().frames.size());int start=integer(1,count)-1,end=integer(2,count)-1;if(start>end)std::swap(start,end);draft.startFrameId=currentDocument().timeline().state().frames[start].id;draft.endFrameId=currentDocument().timeline().state().frames[end].id;draft.name=loopDisplayName();draft.repeatCount=loopFinite_?std::optional<int>{integer(3,9999)}:std::optional<int>{};if(!draft.id.empty()){const auto* existing=playbackSection(draft.id);if(existing && existing->name==draft.name && existing->startFrameId==draft.startFrameId && existing->endFrameId==draft.endFrameId && existing->direction==draft.direction && existing->repeatCount==draft.repeatCount)return true;}if(draft.id.empty())currentDocument().createLoopSection(draft);else currentDocument().updateLoopSection(draft);currentPlayback().loop={};return true;}catch(const std::exception&){status_=loopText(*this,"native.loop.invalid");invalidate();return false;}}

void Editor::openFramePropertiesFor(std::size_t index){if(pending_!=Pending::None || index>=currentDocument().timeline().state().frames.size())return;const auto id=currentDocument().timeline().state().frames[index].id;if(timelineGesture_.kind)finishTimelineGesture();currentDocument().selectFrame(id);showFrameDuration();}

bool Editor::commitFrameDurationDraft(){

    if(pending_!=Pending::FrameDuration)return false;const auto current=currentDocument().frame().duration;const auto raw=paletteInput_->text();

    static const std::regex token(R"((\s+|[+*/()\-]|(?:[0-9]+(?:\.[0-9]*)?|\.[0-9]+)(?:[eE][+\-]?[0-9]+)?))");std::size_t offset=0;std::smatch match;

    while(offset<raw.size()){const auto tail=raw.substr(offset);if(!std::regex_search(tail,match,token,std::regex_constants::match_continuous))break;offset+=match.length();}

    bool valid=!raw.empty()&&offset==raw.size();paletteInput_->numeric=true;if(valid)valid=paletteInput_->commitExpression();paletteInput_->numeric=false;

    if(valid)try{std::size_t used=0;const double value=std::stod(paletteInput_->text(),&used);if(used!=paletteInput_->text().size()||!std::isfinite(value))throw std::invalid_argument("Duration");const int duration=int(std::trunc(std::clamp(value,1.0,60000.0)));currentDocument().previewFrameDuration(duration);paletteInput_->setText(std::to_string(duration));refresh();return true;}catch(...){}

    paletteInput_->setText(std::to_string(current));invalidate();return false;

  }

void Editor::closePaletteModal(){if(pending_==Pending::Saving){dismissSaveProgress();return;}if(pending_==Pending::FrameDuration)commitFrameDurationDraft();resolve(false);}

void Editor::showFrameDuration() {currentPlayback().playing=false;cancelStroke();currentDocument().beginFrameDuration();pending_=Pending::FrameDuration;static_cast<FrameDurationPaletteEntry*>(paletteInput_)->durationMode=true;paletteInput_->numeric=false;paletteInput_->numericSteppers=true;paletteInput_->numericMinimum=1;paletteInput_->numericMaximum=60000;paletteInput_->numericStep=10;paletteInput_->numericValue=[this]{return double(currentDocument().frame().duration);};paletteInput_->wheel=[this](int delta){auto input=static_cast<FrameDurationPaletteEntry*>(paletteInput_);if(input->durationMode&&input->durationWheel)input->durationWheel(delta);};paletteInput_->setText(std::to_string(currentDocument().frame().duration));paletteInput_->suffix=U"ms";menuBar_->setEnabled(false);discard_->setVisible(false);keep_->caption=U"关闭";keep_->setVisible(true);dialogClose_->setVisible(true);paletteInput_->setVisible(true);refresh();paletteInput_->requestFocus();paletteInput_->selectAllText();}

void Editor::saveOnionSettings(){persistAnimationSettings();refresh();}

void Editor::toggleOnion(){onion_.enabled=!onion_.enabled;saveOnionSettings();refresh();}

void Editor::openOnionValue(int field){onionField_=field;pending_=Pending::OnionValue;const bool color=field>=4;double values[]{onion_.previousFrames,onion_.nextFrames,onion_.previousOpacity,onion_.nextOpacity};paletteInput_->setText(color?paletteHex(field==4?onion_.previousColor:onion_.nextColor):std::to_string(values[field]));paletteInput_->suffix=field<2?U"帧":field<4?U"%":U"";keep_->caption=U"关闭";keep_->setVisible(true);dialogClose_->setVisible(true);discard_->setVisible(false);paletteInput_->setVisible(true);menuBar_->setEnabled(false);refresh();paletteInput_->requestFocus();paletteInput_->selectAllText();}

void Editor::previewOnionValue(){try{auto value=paletteInput_->text();if(onionField_<4){std::size_t used=0;int next=std::stoi(value,&used);if(used!=value.size())return;double* target=onionField_==0?&onion_.previousFrames:onionField_==1?&onion_.nextFrames:onionField_==2?&onion_.previousOpacity:&onion_.nextOpacity;*target=std::clamp(double(next),0.,onionField_<2?8.:100.);}else{if(value.size() && value[0]=='#')value.erase(0,1);if(value.size()!=6 && value.size()!=8)return;Pixel next=0xff000000;for(std::size_t i=0;i<value.size()/2;++i){std::size_t used=0;auto byte=std::stoul(value.substr(i*2,2),&used,16);if(used!=2)return;next=(next&~(255u<<(i*8)))|Pixel(byte)<<(i*8);} (onionField_==4?onion_.previousColor:onion_.nextColor)=next;}invalidate();}catch(const std::exception&){} }

void Editor::showOnionMenu(){PixelMenu menu(skin_);auto item=[&](const char32_t* caption,std::function<void()> action,std::function<bool()> checked={}){auto b=new PixelMenuItem(font_,skin_,caption);b->Click.connect(action);b->checked=checked;menu.addChild(b);};item(U"显示洋葱皮",[this]{toggleOnion();},[this]{return onion_.enabled;});item(U"当前图层",[this]{onion_.allLayers=false;saveOnionSettings();},[this]{return !onion_.allLayers;});item(U"所有图层",[this]{onion_.allLayers=true;saveOnionSettings();},[this]{return onion_.allLayers;});item(U"播放时显示",[this]{onion_.showDuringPlayback=!onion_.showDuringPlayback;saveOnionSettings();},[this]{return onion_.showDuringPlayback;});menu.addChild(new PixelMenuSeparator(skin_));auto settings=new PixelMenuItem(font_,skin_,U"动画设置");settings->iconSkin=&toolIcons_;settings->icon="properties";settings->Click.connect([this]{showAnimationSettings();});menu.addChild(settings);const char32_t* names[]{U"前面帧数",U"后面帧数",U"前面不透明度",U"后面不透明度",U"前面颜色",U"后面颜色"};for(int i=0;i<6;++i)item(names[i],[this,i]{openOnionValue(i);});menu.showPopup(pointerMenuPosition(ui::get_mouse_position()),display());}

void Editor::buildLayerContextMenu(PixelMenu* menu,int kind) {

    auto add=[this,kind](PixelMenu* parent,const char32_t* title,const char* icon,const char32_t* shortcut,std::function<void()> action={},bool enabled=true){

      auto entry=new PixelMenuItem(font_,skin_,title,shortcut);entry->iconSkin=&toolIcons_;entry->icon=icon;entry->menuMarks=&toolIcons_;

      entry->setEnabled(pending_==Pending::None && bool(action) && enabled);

      if(action)entry->Click.connect([this,action,kind,target=contextFrameId_]{currentPlayback().playing=false;cancelStroke();try{if(kind==2 && !target.empty())currentDocument().selectFrame(target);action();refresh();}catch(const std::exception& e){showSaveError(e);}});

      parent->addChild(entry);

    };

    auto separator=[this](PixelMenu* parent){parent->addChild(new PixelMenuSeparator(skin_));};

    auto branch=[this](PixelMenu* parent,const char32_t* title,const char* icon){auto child=new PixelMenu(skin_);auto entry=new PixelMenuItem(font_,skin_,title);entry->iconSkin=&toolIcons_;entry->icon=icon;entry->menuMarks=&toolIcons_;entry->setSubmenu(child);parent->addChild(entry);return child;};

    auto create=[&](PixelMenu* menu){

    add(menu,U"新建图层","plus",U"Shift+N",[this]{createLayer();},true);

    add(menu,U"新建图层组","newFolder",U"Ctrl+G",[this]{currentDocument().createLayerGroup();refresh();},true);

    separator(menu);

    add(menu,U"渐变映射调整图层","gradientMap",U"",[this]{openGradientMapLayer(true);});

    add(menu,U"新建瓦片图层","tilemap",U"",[this]{showTilemapLayerDialog(false);},!currentDocument().active());

    add(menu,U"新建自由瓦片图层","freeTile",U"",[this]{menuCommands_.invoke("newFreeTileLayer");},menuCommands_.enabled("newFreeTileLayer"));

    add(menu,U"新建背景图层","image",U"",[this]{menuCommands_.invoke("newBackgroundLayer");},menuCommands_.enabled("newBackgroundLayer"));

    };

    if(kind==0){create(menu);return;}

    if(kind==1){

      create(branch(menu,U"新建","plus"));

    add(menu,U"复制所选对象","copy",U"",[this]{currentDocument().duplicateSelectedLayers();},currentDocument().canDuplicateSelectedLayers());

    const bool singleLayerContext=contextLayerIdentity_==currentDocument().identity()&&contextLayerTargets_.size()==1&&currentDocument().timeline().hasLayer(contextLayerTargets_.front());
    const auto contextLayer=singleLayerContext?contextLayerTargets_.front():std::string{};
    const auto* source=singleLayerContext?&currentDocument().timeline().state().layers[currentDocument().timeline().layerIndex(contextLayer)]:nullptr;
    const auto identity=currentDocument().identity();
    if(source&&source->kind=="free-tile")add(menu,U"打开实例图层","freeTile",U"",[this,contextLayer,identity]{if(currentDocument().identity()!=identity)return;currentDocument().selectLayer(contextLayer);currentDocument().setFreeTileInstanceView(true);if(freeTileInstancesSeparate_){freeTileInstancesOpen_=true;initializeDocking();docking_.custom=true;docking_.select(13);}refresh();},source->freeTiles&&!source->freeTiles->sources.empty()&&currentDocument().timeline().findCel(contextLayer,currentDocument().frame().id)&&currentDocument().timeline().findCel(contextLayer,currentDocument().frame().id)->freeTiles&&!currentDocument().timeline().findCel(contextLayer,currentDocument().frame().id)->freeTiles->instances.empty());
    add(menu,U"创建关联图层","linkedLayer",U"",[this,contextLayer,identity]{if(currentDocument().identity()==identity&&currentDocument().canCreateLinkedLayer(contextLayer))currentDocument().createLinkedLayer(contextLayer);},source&&currentDocument().canCreateLinkedLayer(contextLayer));

      {auto submenu=branch(menu,U"转换为","convertTo");

    add(submenu,U"转换为背景图层","image",U"",[this,contextLayer,identity]{if(currentDocument().identity()==identity&&currentDocument().timeline().hasLayer(contextLayer))currentDocument().setLayerBackground(contextLayer,true);},source&&source->kind.empty()&&!source->background);

    add(submenu,U"转换为瓦片图层","tilemap",U"",[this]{showTilemapLayerDialog(true);},currentDocument().layer().kind.empty()&&!currentDocument().layerEffectivelyLocked(currentDocument().layer())&&!currentDocument().active());

    add(submenu,U"转换为普通图层","image",U"",[this,contextLayer,identity]{if(currentDocument().identity()==identity&&currentDocument().canRasterizeLayer(contextLayer))currentDocument().rasterizeLayer(contextLayer);},source&&currentDocument().canRasterizeLayer(contextLayer));

      }

    separator(menu);

    const auto contextGroup=contextLayerIdentity_==identity&&!contextLayerTargets_.empty()&&currentDocument().findGroup(contextLayerTargets_.front())?contextLayerTargets_.front():std::string{};
    const bool singleGroupContext=!contextGroup.empty()&&contextLayerTargets_.size()==1;
    if(!contextGroup.empty()){
      add(menu,U"合并图层组","mergeDown",U"",[this,identity]{if(currentDocument().identity()==identity)menuCommands_.invoke("mergeLayerGroup");},singleGroupContext&&menuCommands_.enabled("mergeLayerGroup"));
    }else{
      add(menu,U"向下合并","mergeDown",U"",[this]{currentDocument().mergeLayerDown();},currentDocument().canMergeLayerDown());
      add(menu,U"合并所选图层","mergeDown",U"",[this]{currentDocument().mergeSelectedLayers();},currentDocument().canMergeSelectedLayers());
    }
    add(menu,U"合并可见图层","mergeVisible",U"",[this]{try{currentDocument().mergeVisibleLayers();refresh();}catch(const std::exception& e){status_=unicodeText(e.what());}},true);
    if(!contextGroup.empty()){
      add(menu,U"取消图层组","ungroupFolder",U"",[this,identity]{if(currentDocument().identity()==identity)menuCommands_.invoke("ungroupLayers");},singleGroupContext);
      const auto& bindings=shortcuts::forId(shortcutBindings_,"toggleSelectedGroupCollapsed");
      const auto hint=unicodeText(bindings.empty()?"":bindings.front());
      add(menu,U"展开／折叠图层组","folderOpen",hint.c_str(),[this,contextGroup,identity]{if(currentDocument().identity()==identity){currentDocument().toggleGroupCollapsed(contextGroup);refresh();}},singleGroupContext);
    }

    separator(menu);

    add(menu,currentDocument().activeClippingMask()?U"关闭剪贴蒙版":U"开启剪贴蒙版","clippingMask",U"Ctrl+Alt+G",[this]{currentDocument().toggleClippingMask();refresh();},currentDocument().canToggleClippingMask());

    {const auto group=currentDocument().selectedGroupId();const std::string command=group?"toggleGroupMask":"toggleLayerMask";
    const bool exists=group&&timeline::directMask(currentDocument().timeline().state(),*group,currentDocument().frame().id);
    add(menu,group?(exists?U"删除图层组蒙版":U"创建图层组蒙版"):U"创建图层蒙版","layerMask",U"",[this,command]{menuCommands_.invoke(command);refresh();},menuCommands_.enabled(command));}

    separator(menu);

      {auto submenu=branch(menu,U"图层样式","layerStyle");

    const auto styleSource=contextLayerIdentity_==identity&&!contextLayerTargets_.empty()?contextLayerTargets_.front():std::string{};
    const bool styleOwner=!styleSource.empty()&&(currentDocument().findGroup(styleSource)||(currentDocument().timeline().hasLayer(styleSource)&&currentDocument().timeline().state().layers[currentDocument().timeline().layerIndex(styleSource)].kind!="adjustment"));
    const auto configured=timeline::styleConfigured;
    const auto sourceStyle=currentDocument().layerStyle(styleSource);
    const bool selectionHasStyles=std::any_of(contextLayerTargets_.begin(),contextLayerTargets_.end(),[&](const auto& id){return configured(currentDocument().layerStyle(id));});
    add(submenu,U"图层样式","layerStyle",U"",[this,styleSource,identity]{if(currentDocument().identity()==identity)showColorOverlay(false,false,false,false,false,0,styleSource);},styleOwner&&!currentDocument().active());

    if(styleOwner&&configured(sourceStyle)){
      const bool enabled=timeline::styleVisible(sourceStyle);
      const auto targets=contextLayerTargets_;
      add(submenu,enabled?U"停用图层样式":U"启用图层样式",enabled?"eyeOff":"eye",U"",[this,targets,identity,enabled]{if(currentDocument().identity()==identity)currentDocument().setLayerStylesEnabled(targets,!enabled);},!currentDocument().active());
    }

    add(submenu,U"拆分图层样式","layerStyle",U"",[this,contextLayer,identity]{if(currentDocument().identity()==identity)currentDocument().splitLayerStyles(contextLayer);},singleLayerContext&&currentDocument().canSplitLayerStyles(contextLayer));

    separator(submenu);

    add(submenu,U"复制图层样式","copy",U"",[this,styleSource,identity]{if(currentDocument().identity()!=identity)return;copiedLayerStyle_=currentDocument().layerStyle(styleSource);layerStyleClipboard_=copiedLayerStyle_.has_value();},styleOwner&&configured(sourceStyle)&&!currentDocument().active());

    add(submenu,U"粘贴图层样式","paste",U"",[this,identity]{if(currentDocument().identity()==identity)menuCommands_.invoke("pasteLayerStyles");},styleOwner&&menuCommands_.enabled("pasteLayerStyles"));

    add(submenu,U"清除图层样式","clearRecords",U"",[this,identity]{if(currentDocument().identity()==identity&&currentDocument().beginLayerStyle())currentDocument().commitLayerStyle({});},styleOwner&&selectionHasStyles&&!currentDocument().active());

      }

    separator(menu);

    auto propertyTargets=contextLayerTargets_;
    if(currentDocument().selectedGroupId()&&currentDocument().selectedGroupIds().size()==1)
      propertyTargets={*currentDocument().selectedGroupId()};
    add(menu,U"属性","properties",U"",[this,targets=std::move(propertyTargets),identity=contextLayerIdentity_]{if(identity==currentDocument().identity() && !targets.empty())showLayerOpacity(targets);},contextLayerIdentity_==currentDocument().identity() && !contextLayerTargets_.empty());

    add(menu,U"删除","delete",U"Delete",[this]{currentDocument().deleteSelectedLayers();},currentDocument().canDeleteSelectedLayers());

      return;

    }

    if(kind==2){

    add(menu,U"创建循环节","link",U"",[this]{openLoopEditor();});

    add(menu,U"生成补间帧","plus",U"",[this]{showCrossfadeTween(currentDocument().frame().id,currentDocument().layer().id);});

    add(menu,U"帧属性","info",U"",[this]{showFrameDuration();},true);

    const bool allDisabled=currentDocument().selectedFramesDisabled();

    add(menu,allDisabled?U"启用帧":U"停用帧",allDisabled?"eye":"eyeOff",U"",[this,allDisabled]{updateFramesDisabled(!allDisabled);},true);

    separator(menu);

    add(menu,U"复制帧","copy",U"Ctrl+C",[this]{copyTimelineFrames();},true);

    add(menu,U"粘贴帧","paste",U"Ctrl+V",[this]{pasteTimelineFrames();},hasApplicationFrameClipboard());

    add(menu,U"反转帧顺序","swap",U"",[this]{currentDocument().reverseSelectedFrames();refresh();},currentDocument().canReverseSelectedFrames());

    separator(menu);

    add(menu,U"新增帧","copy",U"Alt+N",[this]{frameAction(1);},true);

    add(menu,U"新建空白帧","paste",U"Alt+B",[this]{frameAction(0);},true);

    add(menu,U"删除当前帧","delete",U"Alt+C",[this]{deleteTimelineItems();},currentDocument().timeline().state().frames.size()>1);

      return;

    }

    add(menu,U"生成补间帧","plus",U"",[this,id=contextCelId_,identity=contextCelIdentity_]{if(identity!=currentDocument().identity())return;const auto* c=currentDocument().timeline().findCelById(id);if(c)showCrossfadeTween(c->frameId,c->layerId);},contextCelIdentity_==currentDocument().identity()&&currentDocument().timeline().findCelById(contextCelId_));

    add(menu,U"新建图层蒙版","layerMask",U"",[this]{const auto group=currentDocument().selectedGroupId();currentDocument().createAttachedMask(group?*group:currentDocument().layer().id,currentDocument().frame().id,bool(group));refresh();},true);

    separator(menu);

    add(menu,U"粘贴图层蒙版单元格","paste",U"");

    separator(menu);

    add(menu,U"单元格属性","info",U"",[this,id=contextCelId_,identity=contextCelIdentity_]{if(identity==currentDocument().identity())showCelProperties(id);},contextCelIdentity_==currentDocument().identity() && currentDocument().timeline().findCelById(contextCelId_));

    separator(menu);

    add(menu,U"复制单元格","copy",U"Ctrl+C",[this]{copyTimelineCels();},!currentDocument().hasTilemapContent()||(!currentDocument().active()&&!currentDocument().selection()&&currentDocument().activeMaskId().empty()));

    add(menu,U"粘贴单元格","paste",U"Ctrl+V",[this]{pasteTimelineCels();},hasApplicationCelClipboard() && (currentDocument().hasTilemapContent()? !currentDocument().active()&&!currentDocument().selection()&&currentDocument().activeMaskId().empty()&&!applicationCelSelectionOnly():(applicationCelSelectionOnly() || !currentDocument().selection())));

    add(menu,U"反转单元格顺序","swap",U"",[this]{currentDocument().reverseSelectedCels();refresh();},currentDocument().canReverseSelectedCels());

    add(menu,U"连接单元格","link",U"",[this]{currentDocument().connectSelectedCels();refresh();},currentDocument().canConnectSelectedCels());

    add(menu,U"断开单元格连接","link",U"",[this]{currentDocument().disconnectSelectedCels();refresh();},currentDocument().canDisconnectSelectedCels());

    const auto* contextCel=contextCelIdentity_==currentDocument().identity()?currentDocument().timeline().findCelById(contextCelId_):nullptr;

    add(menu,U"删除单元格","delete",U"",[this]{deleteTimelineItems();},celHasContent(contextCel?contextCel:currentDocument().timeline().findCel(currentDocument().layer().id,currentDocument().frame().id)));

  }

void Editor::showCrossfadeTween(std::string start,std::string layer,int verify,std::string initialLoop){
 currentDocument().commitFloatingPaste();cancelStroke();currentDocument().cancelLayerOpacity();currentDocument().commitCelProperties();currentPlayback().playing=false;
 const auto identity=currentDocument().identity(),revision=currentDocument().revision(),history=currentDocument().historySize();const bool dirty=currentDocument().dirty();const auto selected=currentDocument().selectedLayerIdsWithGroups();const auto duration=currentDocument().timeline().state().frames.at(currentDocument().timeline().frameIndex(start)).duration;
 const bool loopRequested=!initialLoop.empty();const auto& state=currentDocument().timeline().state();std::vector<std::pair<std::string,std::u32string>> loops;for(const auto& section:state.loopSections)loops.push_back({section.id,section.name});if(initialLoop.empty()){if(auto section=timeline::loopAtFrame(state,start))initialLoop=section->id;else if(!state.loopSections.empty())initialLoop=state.loopSections.front().id;}const bool between=!loopRequested&&currentDocument().timeline().frameIndex(start)+1<state.frames.size();
 // Legacy preview and path canvases resolve palette IDs before uploading RGBA.
 const RasterColorContext tweenColors(currentDocument().displayPalette().entries,currentDocument().displayPalette().order(),currentDocument().colorMode(),currentDocument().pixelFormat());
 auto tweenColorId=[&](Pixel color){return tweenColors.colorId(color);};
 auto displaySurface=[&](timeline::Surface surface){if(surface.format==timeline::RasterFormat::Indexed){for(auto& value:surface.pixels)value=tweenColors.rgba(surface.format,value);surface.format=timeline::RasterFormat::Rgba;}return surface;};
 std::optional<CrossfadeTweenSource> source;TweenLayerScope sourceScope=TweenLayerScope::All;TweenBetweenMode sourceMode=TweenBetweenMode::Morph;
 std::optional<TransformTweenSource> transformSource;std::optional<TweenRegion> transformBounds;TransformTweenOptions sourceOptions,boundsOptions;
 std::optional<TransformTweenSource> endpointSource;TransformTweenOptions endpointSourceOptions,endpointShapeOptions;std::optional<timeline::Surface> endpointShape;bool endpointShapeReady=false;
 configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));AnimationCrossfadeDialog popup(font_,skin_,toolIcons_,duration,between,loopRequested,std::move(loops),initialLoop,[&,this](const AnimationTweenDialogOptions& options,int step)->AnimationTweenDialogPreview{
  if(currentDocument().identity()!=identity||currentDocument().revision()!=revision)throw std::runtime_error("Tween source changed; reopen the dialog");
  AnimationTweenDialogPreview result;
  if(options.between){if(!source||sourceScope!=options.layerScope||sourceMode!=options.betweenMode){source.reset();source=prepareCrossfadeTweenSource(currentDocument().timeline(),start,layer,options.layerScope,selected,options.betweenMode,&tweenColors);sourceScope=options.layerScope;sourceMode=options.betweenMode;}const auto b=crossfadeTweenPreviewBounds(currentDocument().timeline(),*source,&tweenColors);result={b.width,b.height,compositeCrossfadeTweenPreview(currentDocument().timeline(),currentDocument().width(),currentDocument().height(),*source,options,step,b,&tweenColors,tweenColorId),b.x,b.y};}
  else{if(!transformSource||sourceOptions.scope!=options.scope||sourceOptions.layerScope!=options.layerScope||sourceOptions.loopSectionId!=options.loopSectionId){transformSource=prepareTransformTweenSource(currentDocument().timeline(),start,layer,options,selected,&tweenColors);sourceOptions=options;transformBounds.reset();}
   if(!transformBounds||boundsOptions.frameCount!=options.frameCount||boundsOptions.offsetX!=options.offsetX||boundsOptions.offsetY!=options.offsetY||boundsOptions.rotation!=options.rotation||boundsOptions.scale!=options.scale||boundsOptions.easing!=options.easing||boundsOptions.curve!=options.curve||boundsOptions.path.has_value()!=options.path.has_value()||(boundsOptions.path&&options.path&&!tweenPathEqual(*boundsOptions.path,*options.path))||boundsOptions.pathAnchor.has_value()!=options.pathAnchor.has_value()||(boundsOptions.pathAnchor&&options.pathAnchor&&(boundsOptions.pathAnchor->x!=options.pathAnchor->x||boundsOptions.pathAnchor->y!=options.pathAnchor->y))){transformBounds=transformTweenPreviewBounds(currentDocument().timeline(),*transformSource,options,&tweenColors);boundsOptions=options;}const auto b=*transformBounds;result={b.width,b.height,compositeTransformTweenPreview(currentDocument().timeline(),*transformSource,options,step,b,&tweenColors),b.x,b.y};result.pathAnchor=options.pathAnchor.value_or(TweenPathPoint{std::floor(transformSource->pivot.x+transformSource->pivot.width/2.),std::floor(transformSource->pivot.y+transformSource->pivot.height/2.)});
  }
  result.layerCount=options.between?source->layerIds.size():transformSource->layerIds.size();
  if(verify&&(currentDocument().identity()!=identity||currentDocument().revision()!=revision||currentDocument().historySize()!=history||currentDocument().dirty()!=dirty))throw std::runtime_error("Tween preview modified source");return result;
 },[&,this](const AnimationTweenDialogOptions& options){if(currentDocument().identity()!=identity||currentDocument().revision()!=revision)throw std::runtime_error("Tween source changed; reopen the dialog");const bool generated=options.between?currentDocument().generateCrossfadeTween(start,layer,options,selected,currentView().pivot):currentDocument().generateTransformTween(start,layer,options,selected,currentView().pivot);if(generated){currentView().frameSelection=true;timelineSelectionIdentity_=identity;currentView().guides=true;refresh();}return generated;},preferencesLanguage(*this));


 const auto presetDirectory=verify>=13?std::filesystem::path("build/path-ui-presets-owned")/(std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64())):palettePreferencePath().parent_path();
 popup.setPathCallbacks(currentDocument().width(),currentDocument().height(),[&,this](const AnimationTweenDialogOptions& o){if(currentDocument().identity()!=identity||currentDocument().revision()!=revision)throw std::runtime_error("Tween source changed; reopen the dialog");TransformTweenOptions raw=o;raw.path.reset();raw.pathAnchor.reset();raw.rotation=0;raw.scale=100;raw.offsetX=raw.offsetY=0;auto source=prepareTransformTweenSource(currentDocument().timeline(),start,layer,raw,selected,&tweenColors);auto artwork=transformTweenPathArtwork(currentDocument().timeline(),source,layer,&tweenColors);if(artwork)artwork=displaySurface(std::move(*artwork));return std::make_pair(source.pivot,std::move(artwork));},[presetDirectory]{return TweenPathPresetStore(presetDirectory).load();},[presetDirectory](std::u32string name,const TweenPath& path){return TweenPathPresetStore(presetDirectory).save(std::move(name),path);});
 popup.setEndpointCallbacks([&,this](const AnimationTweenDialogOptions& o,bool enabled)->std::optional<TweenRegion>{
  auto clear=[&]{tweenEndpointImage_.reset();tweenEndpointIdentity_=tweenEndpointRevision_=0;invalidateRect(canvasViewport());};
  if(!enabled){clear();endpointSource.reset();endpointShape.reset();endpointShapeReady=false;return {};}
  if(currentDocument().identity()!=identity||currentDocument().revision()!=revision){clear();throw std::runtime_error("Tween source changed; reopen the dialog");}
  if(!endpointSource||endpointSourceOptions.scope!=o.scope||endpointSourceOptions.layerScope!=o.layerScope||endpointSourceOptions.loopSectionId!=o.loopSectionId){endpointSource=prepareTransformTweenSource(currentDocument().timeline(),start,layer,o,selected,&tweenColors);endpointSourceOptions=o;endpointShapeReady=false;}
  if(!endpointShapeReady||endpointShapeOptions.frameCount!=o.frameCount||endpointShapeOptions.rotation!=o.rotation||endpointShapeOptions.scale!=o.scale){endpointShape=transformTweenEndpointPreview(currentDocument().timeline(),*endpointSource,o,&tweenColors);if(endpointShape)endpointShape=displaySurface(std::move(*endpointShape));endpointShapeOptions=o;endpointShapeReady=true;tweenEndpointImage_.reset();if(endpointShape){auto image=os::instance()->makeRgbaSurface(endpointShape->width,endpointShape->height);if(!image)throw std::runtime_error("Cannot create endpoint preview");uploadRgbaRegion(*image,endpointShape->pixels.data(),endpointShape->width,endpointShape->height,endpointShape->width);tweenEndpointImage_=std::move(image);}}
  if(!endpointShape||!tweenEndpointImage_){clear();return {};}
  const auto translation=tweenTranslation(o,1);tweenEndpointX_=endpointShape->offsetX+std::floor(translation.x+.5);tweenEndpointY_=endpointShape->offsetY+std::floor(translation.y+.5);tweenEndpointIdentity_=identity;tweenEndpointRevision_=revision;invalidateRect(canvasViewport());
  if(verify&&(currentDocument().historySize()!=history||currentDocument().revision()!=revision||currentDocument().dirty()!=dirty))throw std::runtime_error("Endpoint preview modified source");return TweenRegion{int(tweenEndpointX_),int(tweenEndpointY_),tweenEndpointImage_->width(),tweenEndpointImage_->height()};
 },[this](gfx::Point p,bool beginning)->std::optional<TransformPoint>{if(beginning&&(!canvasViewport().contains(p)||topFloatingColumnAt(p)>=0||!currentTools().selectionTool||spaceHeld_||currentTools().handTool||currentPlayback().playing||selectionDragging_||floatingDragging_||gradientDragging_||shapeDragging_||currentDocument().active()))return {};return transformCanvasPoint(p);});
 popup.setCheckerboard(checkerboard_.light,checkerboard_.dark,checkerboard_.size);popup.setDisplay(display(),false);const auto dialogSize=popup.minimumDialogSize(0);popup.setBounds({bounds().center().x-dialogSize.w/2,bounds().center().y-dialogSize.h/2,dialogSize.w,dialogSize.h});if(verify==7||verify==8)popup.setBounds({bounds().x+4*uiScale,bounds().y+4*uiScale,360*uiScale,448*uiScale});ui::Timer timer(50,&popup);if(verify){timer.Tick.connect([&]{timer.stop();if(verify==16){popup.smokeLanguage();}else if(verify==7||verify==8){os::Surface* cached=nullptr;const auto originalPixels=currentDocument().pixels();popup.smokeEndpoint(gfx::Point(currentView().canvas.origin()),canvasScale(),verify==8,[&,this](int phase){if(currentDocument().identity()!=identity||currentDocument().revision()!=revision||currentDocument().historySize()!=history||currentDocument().dirty()!=dirty||currentDocument().pixels()!=originalPixels||currentDocument().floating()||currentDocument().active()||selectionDragging_||floatingDragging_)throw std::runtime_error("Endpoint gesture touched document");if(phase==6){if(tweenEndpointImage_)throw std::runtime_error("Endpoint toggle ghost leak");return;}if(!tweenEndpointImage_)throw std::runtime_error("Endpoint ghost missing");if(phase==0)cached=tweenEndpointImage_.get();if(phase>0&&phase<6&&cached!=tweenEndpointImage_.get())throw std::runtime_error("Endpoint translation/seek rerasterized");if(phase==2){auto image=os::instance()->makeRgbaSurface(bounds().w,bounds().h);image->clear();{ui::Graphics g(image);paintCanvas(g);}const int x=int(std::floor(currentView().canvas.x-bounds().x+(tweenEndpointX_+.5)*canvasScale()+.5)),y=int(std::floor(currentView().canvas.y-bounds().y+(tweenEndpointY_+.5)*canvasScale()+.5));if(x<0||y<0||x>=image->width()||y>=image->height())throw std::runtime_error("Endpoint alpha fixture outside canvas");const auto visible=image->getPixel(x,y);auto saved=tweenEndpointImage_;tweenEndpointImage_.reset();auto base=os::instance()->makeRgbaSurface(bounds().w,bounds().h);base->clear();{ui::Graphics g(base);paintCanvas(g);}tweenEndpointImage_=saved;const auto under=base->getPixel(x,y),source=saved->getPixel(0,0);auto checkChannel=[&](int actual,int color,int below){if(std::abs(actual-int(std::floor(color*.4+below*.6+.5)))>2)throw std::runtime_error("Endpoint render opacity must be .4");};checkChannel(gfx::getr(visible),gfx::getr(source),gfx::getr(under));checkChannel(gfx::getg(visible),gfx::getg(source),gfx::getg(under));checkChannel(gfx::getb(visible),gfx::getb(source),gfx::getb(under));}});}else if(verify==15)popup.smoke(true,true);else if(verify>=13)popup.smokePath(verify==14);else if(verify>=9)popup.smokeBetweenCrop(verify%2==0,verify<=10);else if(verify<=2)popup.smoke(verify==2);else popup.smokeTransform(verify==4||verify==6,verify>=5);});timer.start();}popup.openWindowInForeground();requestFocus();refresh();
}

void Editor::showCelProperties(const std::string& id,int verify){

    const auto* slot=currentDocument().timeline().findCelById(id);if(!slot)return;const auto source=currentDocument().timeline().resolveSurface(id);if(!source.source)return;const double opacity=source.source->opacity.value_or(1);const int z=source.source->zIndex;int frameNumber=1;for(std::size_t i=0;i<currentDocument().timeline().state().frames.size();++i)if(currentDocument().timeline().state().frames[i].id==slot->frameId)frameNumber=int(i+1);const auto identity=currentDocument().identity();auto targets=currentDocument().timelineSelection().cels;if(std::find(targets.begin(),targets.end(),id)==targets.end()){currentDocument().selectTimelineCel(id);targets={id};}if(!currentDocument().beginCelProperties(id,targets))return;

    try{CelPropertiesDialog popup(font_,skin_,toolIcons_,opacity,z,[this,identity](double opacity,int z){if(currentDocument().identity()==identity){currentDocument().previewCelProperties(opacity,z);refresh();}},preferencesLanguage(*this),targets.size(),frameNumber);popup.setDisplay(display(),false);const auto size=popup.minimumDialogSize(170*uiScale);popup.setBounds({bounds().center().x-size.w/2,bounds().center().y-size.h/2,size.w,size.h});ui::Timer timer(50,&popup);if(verify){timer.Tick.connect([&]{timer.stop();popup.smoke();ui::KeyMessage key(ui::kKeyDownMessage,verify==1?ui::kKeyEsc:ui::kKeyEnter,ui::kKeyNoneModifier,0,0);popup.onProcessMessage(&key);});timer.start();}popup.openWindowInForeground();if(currentDocument().identity()==identity)currentDocument().commitCelProperties();}catch(...){if(currentDocument().identity()==identity)currentDocument().cancelCelProperties();throw;}requestFocus();refresh();

  }

void Editor::prepareLayerContext(const std::string& id){if(attachedMaskRow(id)){maskContextOwner_=attachedMaskOwner(id);maskContextFrame_=currentDocument().frame().id;return;}maskContextOwner_.clear();TimelineRows rows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_);const auto* node=rows.at(rows.index(id));if(!node)return;const auto& selected=node->kind==LayerPanelKind::Group?currentDocument().selectedGroupIds():currentDocument().timelineSelection().layers;if(std::find(selected.begin(),selected.end(),id)==selected.end())currentDocument().selectTimelineRow(*node);contextLayerTargets_=currentDocument().timelineSelection().layers;contextLayerTargets_.insert(contextLayerTargets_.end(),currentDocument().selectedGroupIds().begin(),currentDocument().selectedGroupIds().end());if(const auto source=std::find(contextLayerTargets_.begin(),contextLayerTargets_.end(),id);source!=contextLayerTargets_.end())std::rotate(contextLayerTargets_.begin(),source,source+1);contextLayerIdentity_=currentDocument().identity();currentView().frameSelection=false;timelineSelectionIdentity_=currentDocument().identity();currentView().guides=true;paletteFocused_=false;refresh();}

void Editor::prepareCelContext(const std::string& id){

    const auto& selected=currentDocument().timelineSelection().cels;

    if(std::find(selected.begin(),selected.end(),id)==selected.end())currentDocument().selectTimelineCel(id);

    contextCelId_=id;contextCelIdentity_=currentDocument().identity();currentView().frameSelection=false;timelineSelectionIdentity_=currentDocument().identity();currentView().guides=true;refresh();

  }

void Editor::showLayerContextMenu(int kind){if(!maskContextOwner_.empty()){const auto owner=maskContextOwner_,frame=maskContextFrame_;maskContextOwner_.clear();showAttachedMaskMenu(owner,frame);return;}PixelMenu menu(skin_);buildLayerContextMenu(&menu,kind);menu.showPopup(pointerMenuPosition(ui::get_mouse_position()),display());}

bool Editor::celHasContent(const timeline::Cel* cel) {

    if(!cel)return false;bool cache=true;if(currentDocument().active()){const auto active=currentDocument().timeline().resolveSurface(currentDocument().cel().id),target=currentDocument().timeline().resolveSurface(cel->id);cache=!active.source||!target.source||active.source->id!=target.source->id;}return currentDocument().timeline().hasVisiblePixels(cel->id,cache);

  }

void Editor::clearTimelineRowSelection() {

    currentView().virtualSlots.clear();currentView().virtualAnchor.reset();selectedTimelineLayer_.clear();selectedTimelineCelLayer_.clear();selectedTimelineCelFrame_.clear();

  }

void Editor::markFrameSelection() {

    // Legacy selectAnimationFrame promotes selected mask cells to owner rows,
    // retaining the original active mask even when the new frame has no mask.
    if(!currentView().maskSlots.empty()){
      auto selection=currentDocument().timelineSelection();
      for(const auto& key:currentView().maskSlots)if(std::find(selection.maskRows.begin(),selection.maskRows.end(),key.first)==selection.maskRows.end())selection.maskRows.push_back(key.first);
      currentDocument().restoreTimelineRowSelection({}, {}, {});auto restored=currentDocument().timelineSelection();restored.maskRows=std::move(selection.maskRows);currentDocument().restoreTimelineSelection(std::move(restored),currentDocument().selectedFrames());
      currentView().maskSlots.clear();currentView().maskAnchor.reset();
    }

    currentView().virtualSlots.clear();currentView().virtualAnchor.reset();selectedTimelineLayer_.clear();selectedTimelineCelLayer_.clear();selectedTimelineCelFrame_.clear();currentView().guides=true;currentView().frameSelection=true;

  }

void Editor::selectTimelineLayer(std::size_t index){if(selectMaskPanelRow(int(index)))return;currentView().maskSlots.clear();currentDocument().exitAttachedMask();TimelineRows rows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_);if(const auto* n=rows.at(int(index)))currentDocument().selectTimelineRow(*n);currentView().virtualSlots.clear();currentView().virtualAnchor.reset();currentView().frameSelection=false;timelineSelectionIdentity_=currentDocument().identity();currentView().guides=true;paletteFocused_=false;refresh();}

void Editor::selectTimelineCel(std::size_t row,std::size_t column){if(selectMaskTimelineRow(int(row),int(column)))return;currentView().maskSlots.clear();currentDocument().exitAttachedMask();selectTimelineSlot(int(row),int(column));refresh();}

void Editor::hideTimelineSelectionGuides() {

    currentView().guides=false;layoutLayers();

    const auto rc=uiLogical(bounds());const auto l=columnLayout(rc,2);

    invalidateRect(uiPhysical(gfx::Rect(rc.x+l.workX,rc.y+l.layerTop,l.workW,l.bottom-l.layerTop)));

  }

bool Editor::clearTimelineSelectionFromBlank(const ui::MouseMessage& mouse) {

    if(integratedFreeTileInstances() || (pending_!=Pending::None && pending_!=Pending::LayerOpacity) || (pending_==Pending::LayerOpacity && dialogDisplayBounds().contains(mouse.position())) || !columnShown(2) || !documentOpen_ || homeOpen_ || timelineGesture_.kind || (!mouse.left() && !mouse.right()))return false;

    const auto rc=uiLogical(bounds());const auto l=columnLayout(rc,2);const auto point=mouse.position();

    if(!uiPhysical(gfx::Rect(rc.x+l.workX+2,rc.y+l.layerTop+timelineHeaderOffset(),l.workW-4,l.bottom-l.layerTop-timelineHeaderOffset()-2)).contains(point))return false;

    for(auto bar:{timelineHorizontal_,timelineVertical_})if(bar && bar->isVisible() && bar->bounds().contains(point))return false;

    // Legacy useLayerSelectionGuides: only list blank space dismisses selection;

    // row controls, frame headers and cels retain their own gesture handlers.

    for(const auto& buttons:{layerRows_,layerEyes_,layerLocks_,layerAutoLinks_,layerContentIcons_,frameHeaders_,frameCells_})for(auto button:buttons)

      if(button->timelineVisible && button->bounds().contains(point) && (!button->paletteViewport || button->paletteViewport().contains(point)))return false;

    currentDocument().clearTimelineSelection();clearTimelineRowSelection();currentView().maskSlots.clear();currentView().maskAnchor.reset();currentDocument().exitAttachedMask();currentView().frameSelection=false;

    currentView().guides=true;refresh();

    return mouse.left(); // Right click continues to the create-area menu.

  }

timeline::LoopSectionLayout Editor::loopTrackLayout() const {return timeline::layoutLoopSections(currentDocument().timeline().state(),loopTrackDrag_?std::optional<timeline::LoopSectionPreview>{{loopTrackDrag_->id,loopTrackDrag_->previewStart,loopTrackDrag_->previewEnd}}:std::nullopt,systemStringLess);}

int Editor::loopTrackHeight() const {return timelineHidden_?0:loopTrackLayout().laneCount*20;}

int Editor::timelineHeaderOffset() const {return 37+loopTrackHeight();}

int Editor::timelineRowHeight() const {return timelineHidden_?44:std::array<int,6>{12,21,27,36,48,64}[timelineDensity_];}

int Editor::timelineFrameWidth() const {return std::array<int,6>{12,17,27,36,48,64}[timelineDensity_];}

int Editor::timelineHeaderHeight() const {return timelineHidden_?0:timelineDensity_?17:12;}

int Editor::timelineThumbnailSize() const {return std::array<int,6>{0,0,23,32,44,60}[timelineDensity_];}

void Editor::setTimelineDensity(int density){density=std::clamp(density,0,5);if(density==timelineDensity_)return;timelineDensity_=density;currentView().frameRemainder=currentView().layerRemainder=0;if(!smoke_)try{const auto path=palettePreferencePath().parent_path()/"layer-display-density.txt";std::filesystem::create_directories(path.parent_path());const std::string value=timelineDensityKeys_[density];writeExportBytesAtomic(path,{value.begin(),value.end()});}catch(const std::exception&){status_=U"图层密度保存失败";}layoutLayers();invalidateTimelineGrid();}

int Editor::timelineRowsOffset() const {return timelineHidden_?37:timelineHeaderOffset()+timelineHeaderHeight();}

gfx::Rect Editor::loopTrackViewport() const {const auto l=columnLayout(uiLogical(clientBounds()),2);return toDisplay(gfx::Rect(l.workX+5+timelineLabelWidth(),l.layerTop+37,timelineScrollMetrics(l).width/uiScale,loopTrackHeight()));}

gfx::Rect Editor::loopTrackItemBounds(const timeline::LoopSectionLayoutItem& item) const {const auto l=columnLayout(uiLogical(clientBounds()),2);return toDisplay(gfx::Rect(l.workX+5+timelineLabelWidth()+(item.startIndex-currentView().frames)*timelineFrameWidth(),l.layerTop+37+item.lane*20,item.span*timelineFrameWidth(),item.laneSpan*20)).offset(-currentView().frameRemainder,0);}

Editor::LoopTrackHit Editor::loopTrackHit(gfx::Point point) const {if(!documentOpen_ || !columnShown(2) || pending_!=Pending::None || (topFloatingColumnAt(point)>=0 && topFloatingColumnAt(point)!=2) || !loopTrackViewport().contains(point))return {};const auto layout=loopTrackLayout();for(auto it=layout.items.rbegin();it!=layout.items.rend();++it){const auto box=loopTrackItemBounds(*it);if(point.y<box.y || point.y>=box.y2()+uiScale)continue;const int top=box.y+8*uiScale;if(point.y>=top){if(gfx::Rect(box.x-3*uiScale,top,9*uiScale,box.y2()+uiScale-top).contains(point))return {it->id,1};if(gfx::Rect(box.x2()-6*uiScale,top,9*uiScale,box.y2()+uiScale-top).contains(point))return {it->id,2};}if(box.contains(point))return {it->id,0};}return {};}

void Editor::buildLoopTrackMenu(PixelMenu& menu,const std::string& id){auto add=[&](const char32_t* title,const char* icon,std::function<void()> action){auto item=new PixelMenuItem(font_,skin_,title);item->iconSkin=&toolIcons_;item->icon=icon;item->setEnabled(playbackSection(id)!=nullptr);item->Click.connect(action);menu.addChild(item);};add(U"播放循环节","right",[this,id]{startLoopPlayback(id);});add(U"循环节属性","properties",[this,id]{openLoopEditor(id);});add(U"生成补间帧","plus",[this,id]{if(const auto* section=playbackSection(id)){const auto range=timeline::loopRange(currentDocument().timeline().state(),*section);if(range.start>=0)showCrossfadeTween(currentDocument().timeline().state().frames.at(range.start).id,currentDocument().layer().id,0,id);}});menu.addChild(new PixelMenuSeparator(skin_));add(U"删除循环节","delete",[this,id]{currentDocument().deleteLoopSection(id);if(currentPlayback().loop.current.sectionId==id){currentPlayback().playing=false;currentPlayback().loop={};}refresh();});}

void Editor::finishLoopTrackResize(bool cancel){if(!loopTrackDrag_)return;const auto drag=*loopTrackDrag_;loopTrackDrag_.reset();loopTrackTimer_.stop();if(hasCapture())releaseMouse();if(!cancel && drag.identity==currentDocument().identity() && drag.moved){if(const auto* current=playbackSection(drag.id)){auto section=*current;if(drag.previewStart!=drag.start || drag.previewEnd!=drag.end){section.startFrameId=currentDocument().timeline().state().frames.at(drag.previewStart).id;section.endFrameId=currentDocument().timeline().state().frames.at(drag.previewEnd).id;currentDocument().updateLoopSection(section);}}}refresh();}

void Editor::updateLoopTrackResize(gfx::Point point,bool scrolling){if(!loopTrackDrag_)return;auto& drag=*loopTrackDrag_;if(drag.identity!=currentDocument().identity() || !playbackSection(drag.id)){finishLoopTrackResize(true);return;}drag.pointer=point;const auto viewport=loopTrackViewport();if(scrolling){const auto metrics=timelineScrollMetrics(columnLayout(uiLogical(clientBounds()),2));int scroll=currentView().frames*timelineFrameWidth()*uiScale+currentView().frameRemainder;if(point.x>viewport.x2()-30*uiScale)scroll+=18*uiScale;else if(point.x<viewport.x+30*uiScale)scroll-=18*uiScale;scroll=std::clamp(scroll,0,std::max(0,metrics.contentWidth-metrics.width));currentView().frames=scroll/(timelineFrameWidth()*uiScale);currentView().frameRemainder=scroll%(timelineFrameWidth()*uiScale);}

    const double first=viewport.x-currentView().frames*timelineFrameWidth()*uiScale-currentView().frameRemainder;const int index=timeline::loopResizeFrameIndex(point.x,first,timelineFrameWidth()*uiScale,int(currentDocument().timeline().state().frames.size()),drag.edge==1);const int start=drag.edge==1?std::min(index,drag.end):drag.start,end=drag.edge==2?std::max(index,drag.start):drag.end;if(start!=drag.previewStart || end!=drag.previewEnd){drag.previewStart=start;drag.previewEnd=end;drag.moved=true;}layoutLayers();invalidateTimelineGrid();}

bool Editor::processLoopTrack(ui::Message* msg){
    if(advancedActive()&&msg->type()==ui::kMouseDownMessage)return false;if(loopTrackDrag_){if(!hasCapture() || msg->type()==ui::kFocusLeaveMessage || (msg->type()==ui::kKeyDownMessage && static_cast<ui::KeyMessage*>(msg)->scancode()==ui::kKeyEsc)){finishLoopTrackResize(true);return true;}if(msg->type()==ui::kMouseMoveMessage){updateLoopTrackResize(static_cast<ui::MouseMessage*>(msg)->position(),true);return true;}if(msg->type()==ui::kMouseUpMessage && static_cast<ui::MouseMessage*>(msg)->left()){updateLoopTrackResize(static_cast<ui::MouseMessage*>(msg)->position());finishLoopTrackResize();return true;}if(msg->type()==ui::kKeyDownMessage || msg->type()==ui::kKeyUpMessage)return true;}

    if(msg->type()!=ui::kMouseDownMessage && msg->type()!=ui::kDoubleClickMessage)return false;const auto mouse=static_cast<ui::MouseMessage*>(msg);const auto hit=loopTrackHit(mouse->position());if(hit.id.empty())return false;if(mouse->right()){if(msg->type()==ui::kDoubleClickMessage)return true;PixelMenu menu(skin_);buildLoopTrackMenu(menu,hit.id);menu.showPopup(pointerMenuPosition(mouse->position()),display());return true;}if(!mouse->left())return false;if(hit.edge && msg->type()==ui::kMouseDownMessage){const auto* section=playbackSection(hit.id);const auto range=timeline::loopRange(currentDocument().timeline().state(),*section);loopTrackDrag_=LoopTrackDrag{hit.id,hit.edge,range.start,range.end,range.start,range.end,currentDocument().identity(),false,mouse->position()};requestFocus();captureMouse();loopTrackTimer_.start();invalidateTimelineGrid();}else openLoopEditor(hit.id);return true;}

void Editor::paintLoopTrack(ui::Graphics& g){if(!loopTrackHeight())return;const auto viewport=loopTrackViewport().offset(-bounds().origin());g.saveClip();g.clipRect(viewport);UiPaintScale scale(g);const auto logical=uiLogical(viewport);skin_.draw(g,"timeline.loop.track",logical);for(const auto& item:loopTrackLayout().items){const auto box=uiLogical(loopTrackItemBounds(item).offset(-bounds().origin()));const auto* section=playbackSection(item.id);if(!section)continue;const bool playing=currentPlayback().playing && currentPlayback().loop.current.sectionId==item.id,hover=paletteMousePosition_ && loopTrackHit(*paletteMousePosition_).id==item.id;const char* slot=playing?"timeline.loop.playing":hover?"timeline.loop.hover":"timeline.loop.normal";skin_.draw(g,slot,gfx::Rect(box.x+2,box.y+9,box.w-4,box.h-8));const auto ink=font_.inkBounds(section->name);auto label=gfx::Rect(box.x+4,box.y,std::max(0,box.w-8),12);g.saveClip();g.clipRect(label);const int width=std::min(label.w,ink.w);auto background=gfx::Rect(box.x+(box.w-width)/2-1,box.y,width+2,12);skin_.draw(g,"timeline.loop.track",background);font_.draw(g,section->name,box.x+(box.w-ink.w)/2-ink.x,box.y-ink.y,skin_[playing?"accent":hover?"text":"muted"]);g.restoreClip();}g.restoreClip();}

Editor::TimelineScrollMetrics Editor::timelineScrollMetrics(const Layout& l) const {

    TimelineScrollMetrics m;if(timelineHidden_){m.height=std::max(uiScale,(l.bottom-l.layerTop-timelineRowsOffset()-6)*uiScale);m.contentHeight=TimelineRows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),false).size()*timelineRowHeight()*uiScale+timelineRowHeight()*uiScale;m.vertical=m.contentHeight>m.height;m.viewportWidth=std::max(uiScale,(l.workW-10-(m.vertical?6:0))*uiScale);m.width=0;m.contentWidth=0;return m;}const int width=std::max(uiScale,(l.workW-10)*uiScale),height=std::max(uiScale,(l.bottom-l.layerTop-timelineRowsOffset()-6)*uiScale);

    const int contentWidth=int(currentDocument().timeline().state().frames.size())*timelineFrameWidth()*uiScale,contentHeight=TimelineRows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_).size()*timelineRowHeight()*uiScale;

    for(int i=0;i<3;++i){m.viewportWidth=std::max(uiScale,width-(m.vertical?6*uiScale:0));m.width=std::max(0,m.viewportWidth-timelineLabelWidth()*uiScale);m.height=std::max(uiScale,height-(m.horizontal?6*uiScale:0));m.contentWidth=contentWidth+(contentWidth>m.width?m.width/2:0)+std::max(0,timelineLabelWidth()*uiScale-m.viewportWidth);m.contentHeight=contentHeight+timelineRowHeight()*uiScale;m.horizontal=m.contentWidth>m.width;m.vertical=m.contentHeight>m.height;}

    return m;

  }

int Editor::timelineColumns(const Layout& l) const {const auto m=timelineScrollMetrics(l);return std::max(1,(m.width+(m.vertical?6*uiScale:0)+currentView().frameRemainder+timelineFrameWidth()*uiScale-1)/(timelineFrameWidth()*uiScale));}

int Editor::timelineCapacity(const Layout& l) const {const auto m=timelineScrollMetrics(l);return std::max(1,(m.height+(m.horizontal?6*uiScale:0)+currentView().layerRemainder+timelineRowHeight()*uiScale-1)/(timelineRowHeight()*uiScale));}

gfx::Rect Editor::timelineRowViewport() const {const auto l=columnLayout(uiLogical(clientBounds()),2);const auto m=timelineScrollMetrics(l);return toDisplay(gfx::Rect(l.workX+5,l.layerTop+timelineRowsOffset(),m.viewportWidth/uiScale,m.height/uiScale));}

gfx::Rect Editor::timelineFrameViewport(bool header) const {auto r=timelineRowViewport();if(timelineHidden_)return gfx::Rect(r.x2(),r.y,0,header?0:r.h);r.x+=timelineLabelWidth()*uiScale;r.w=std::max(0,r.w-timelineLabelWidth()*uiScale);if(header){r.y-=timelineHeaderHeight()*uiScale;r.h=timelineHeaderHeight()*uiScale;}return r;}

gfx::Rect Editor::timelineMaterialViewport(gfx::Rect viewport,bool header) const {

    // Keep scrollbar input/range geometry, but paint actual cells below the

    // translucent sheet material instead of a reserved solid-color strip.

    const auto m=timelineScrollMetrics(columnLayout(uiLogical(clientBounds()),2));

    if(m.vertical)viewport.w+=6*uiScale;

    if(m.horizontal && !header)viewport.h+=6*uiScale;

    return viewport;

  }

void Editor::layoutTimelineScrollBars(const Layout& l) {

    if(!timelineHorizontal_)return;const auto m=timelineScrollMetrics(l);
    const auto row=toDisplay(gfx::Rect(l.workX+5,l.layerTop+timelineRowsOffset(),m.viewportWidth/uiScale,m.height/uiScale));
    if(smoke_ && _wgetenv(L"MOONSPRITE_VIEWPORT_METRICS_REFERENCE") && row!=timelineRowViewport())throw std::runtime_error("Scrollbar shared metrics differ from live row viewport");

    int vertical=std::clamp(currentView().layers*timelineRowHeight()*uiScale+currentView().layerRemainder,0,std::max(0,m.contentHeight-m.height));

    int horizontal=std::clamp(currentView().frames*timelineFrameWidth()*uiScale+currentView().frameRemainder,0,std::max(0,m.contentWidth-m.width));

    currentView().layers=vertical/(timelineRowHeight()*uiScale);currentView().layerRemainder=vertical%(timelineRowHeight()*uiScale);currentView().frames=horizontal/(timelineFrameWidth()*uiScale);currentView().frameRemainder=horizontal%(timelineFrameWidth()*uiScale);

    const auto verticalBounds=PixelScrollBar::gridBounds(row,true);if(timelineVertical_->bounds()!=verticalBounds)timelineVertical_->setDockBounds(verticalBounds);timelineVertical_->configure(m.contentHeight,m.height,vertical);

    const auto horizontalBounds=PixelScrollBar::gridBounds(row,false);if(timelineHorizontal_->bounds()!=horizontalBounds)timelineHorizontal_->setDockBounds(horizontalBounds);timelineHorizontal_->configure(m.contentWidth+std::min(timelineLabelWidth()*uiScale,m.viewportWidth),m.viewportWidth,horizontal);

    for(auto bar:{timelineHorizontal_,timelineVertical_}){bar->setEnabled(pending_==Pending::None);bar->wheelStep=(bar==timelineHorizontal_?timelineFrameWidth():timelineRowHeight())*uiScale;}

    timelineHorizontal_->setVisible(documentOpen_ && columnShown(2) && m.horizontal);timelineVertical_->setVisible(documentOpen_ && columnShown(2) && m.vertical);

  }

void Editor::bindTimelineThumbnail(std::size_t slot,const timeline::Cel* cel){

    if(thumbnailBindings_.size()<=slot)thumbnailBindings_.resize(slot+1);

    auto& binding=thumbnailBindings_[slot];

    if(!cel || !timelineThumbnailSize() || !thumbnailQueue_){if(binding.cancel)binding.cancel();binding={};return;}

    const auto stamp=currentDocument().timeline().thumbnailStorage(cel->id);const auto resolved=currentDocument().displayTimeline().resolveSurface(cel->id);

    if(!resolved.surface || !stamp.owner){if(binding.cancel)binding.cancel();binding={};return;}

    const auto* activeCel=currentDocument().timeline().findCel(currentDocument().layer().id,currentDocument().frame().id);const auto activeOwner=activeCel?currentDocument().timeline().resolveSurface(activeCel->id):timeline::Resolution{};const bool live=currentDocument().active() && activeOwner.source && resolved.source && activeOwner.source->id==resolved.source->id;const int size=timelineThumbnailSize()*uiScale;

    std::ostringstream key;key<<currentDocument().width()<<':'<<currentDocument().height()<<':'<<size<<':'<<resolved.surface->width<<':'<<resolved.surface->height<<':'<<resolved.surface->offsetX<<':'<<resolved.surface->offsetY<<':'<<std::setprecision(17)<<cel->opacity.value_or(1)<<":checker:content:"<<int(resolved.surface->format);
    if(resolved.surface->format==timeline::RasterFormat::Indexed)for(const auto& entry:currentDocument().displayPalette().entries)key<<':'<<entry.id<<','<<entry.color;

    if(currentDocument().active())key<<":preview:"<<currentDocument().gradientRevision();

    const auto revision=live?currentDocument().contentRevision():stamp.revision;

    if(binding.cel==cel->id && binding.key==key.str() && binding.identity==currentDocument().identity() && binding.owner==stamp.owner && binding.revision==revision && binding.live==live)return;

    if(binding.cancel)binding.cancel();const auto generation=binding.generation+1;

    binding={cel->id,key.str(),currentDocument().identity(),revision,generation,live,stamp.owner,{},{}};

    const auto identity=binding.identity;const auto id=cel->id;

    binding.cancel=thumbnailQueue_->schedule([this,slot,generation,identity,id,size]{

      if(slot>=thumbnailBindings_.size() || currentDocument().identity()!=identity)return;

      auto& current=thumbnailBindings_[slot];if(current.generation!=generation || current.cel!=id)return;

      const auto* cel=currentDocument().timeline().findCelById(id);if(!cel)return;const auto resolved=currentDocument().displayTimeline().resolveSurface(id);if(!resolved.surface)return;

      const auto stamp=currentDocument().timeline().thumbnailStorage(id);if(stamp.owner!=current.owner)return;

      CelThumbnailOptions options;options.targetSize=size;options.opacity=cel->opacity.value_or(1);

      const auto pixels=thumbnailCache_.get(stamp.owner,current.key,0,stamp.revision,[&]{const RasterColorContext colors(currentDocument().displayPalette().entries,currentDocument().displayPalette().order(),currentDocument().colorMode(),currentDocument().pixelFormat());return renderCelThumbnailPixels(currentDocument().width(),currentDocument().height(),*resolved.surface,options,&colors);},current.live);

      auto image=os::instance()->makeRgbaSurface(size,size);uploadRgbaRegion(*image,pixels->data(),size,size,size);

      if(current.generation!=generation || currentDocument().identity()!=identity)return;current.image=std::move(image);invalidateTimelineGrid();

    });

  }


namespace {
std::vector<timeline::Pixel> renderMaskThumbnailPixels(const Document& document,const timeline::AttachedMask& mask,int size){
 const auto* surface=&mask.surface;if(document.activeMaskId()==mask.id&&document.maskPreview())surface=&document.maskPreview()->surface;
 // ActiveLayerMaskThumbnail: white outside the mask; transparent mask pixels
 // reveal white. Frame the canvas, not just nonwhite mask content.
 std::vector<timeline::Pixel> pixels(std::size_t(size)*size,0xffffffff);
 const double scale=std::min(double(size)/document.width(),double(size)/document.height());
 const double ox=(size-document.width()*scale)/2,oy=(size-document.height()*scale)/2;
 for(int y=0;y<size;++y)for(int x=0;x<size;++x){const int cx=int(std::floor((x+.5-ox)/scale)),cy=int(std::floor((y+.5-oy)/scale));if(cx<0||cy<0||cx>=document.width()||cy>=document.height())continue;
  const auto value=timeline::maskCoverage(raster::readWorld(*surface,cx,cy));pixels[std::size_t(y)*size+x]=0xff000000|value|(value<<8)|(value<<16);
 }
 return pixels;
}
}

void Editor::bindHiddenTimelineThumbnail(TimelineButton* button,const std::string& owner,bool mask){
 const int size=30*uiScale;std::ostringstream key;key<<currentDocument().identity()<<':'<<owner<<':'<<currentDocument().frame().id<<':'<<mask<<':'<<currentDocument().contentRevision()<<':'<<currentDocument().revision()<<':'<<currentDocument().gradientRevision()<<':'<<size;if(button->timelineImageKey==key.str())return;if(button->cancelTimelineImage)button->cancelTimelineImage();button->timelineImage.reset();button->timelineImageKey=key.str();const auto expected=button->timelineImageKey;const auto identity=currentDocument().identity();
 if(!thumbnailQueue_)return;button->cancelTimelineImage=thumbnailQueue_->schedule([this,button,owner,mask,size,expected,identity]{if(currentDocument().identity()!=identity||button->timelineImageKey!=expected||!timelineHidden_)return;std::vector<timeline::Pixel> pixels;
 if(mask){const auto* source=timeline::resolvedMask(currentDocument().timeline().state(),owner,currentDocument().frame().id);if(!source)return;pixels=renderMaskThumbnailPixels(currentDocument(),*source,size);}
 else {if(!currentDocument().timeline().hasLayer(owner))return;const auto& layer=currentDocument().timeline().state().layers[currentDocument().timeline().layerIndex(owner)];if(layer.kind=="adjustment"&&layer.adjustment){GradientMapSampler sampler(layer.adjustment->gradientMap);pixels.resize(std::size_t(size)*size);for(int y=0;y<size;++y)for(int x=0;x<size;++x){const auto c=std::uint32_t((x*255)/std::max(1,size-1));pixels[std::size_t(y)*size+x]=sampler(0xff000000|c|(c<<8)|(c<<16),x,y);if(!layer.adjustment->enabled)pixels[std::size_t(y)*size+x]=(pixels[std::size_t(y)*size+x]&0xffffff)|0x66000000;}}
 else {const auto* cel=currentDocument().displayTimeline().findCel(owner,currentDocument().frame().id);if(!cel)return;const auto resolved=currentDocument().displayTimeline().resolveSurface(cel->id);if(!resolved.surface)return;const auto stamp=currentDocument().timeline().thumbnailStorage(cel->id);CelThumbnailOptions options;options.targetSize=size;options.opacity=cel->opacity.value_or(1);options.framing=CelThumbnailFraming::Canvas;const auto shared=thumbnailCache_.get(stamp.owner,expected,0,stamp.revision,[&]{const RasterColorContext colors(currentDocument().displayPalette().entries,currentDocument().displayPalette().order(),currentDocument().colorMode(),currentDocument().pixelFormat());return renderCelThumbnailPixels(currentDocument().width(),currentDocument().height(),*resolved.surface,options,&colors);},currentDocument().active());pixels=*shared;}}
 auto image=os::instance()->makeRgbaSurface(size,size);uploadRgbaRegion(*image,pixels.data(),size,size,size);if(button->timelineImageKey!=expected)return;button->timelineImage=std::move(image);invalidateTimelineGrid();});
}

// Legacy LayerTreeRow / useLayerContextActions: content entries do not start row gestures.
void Editor::openLayerContentIcon(int row,const std::string& icon){
 if(pending_!=Pending::None||currentDocument().active())return;
 const TimelineRows rows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_);
 const auto* layer=rows.layer(row);if(!rows.at(row))return;
 if(rows.mask(row)){if(icon=="layerMask")toggleMaskIsolation(rows.owner(row),currentDocument().frame().id,false);return;}
 if(icon=="layerStyle"||icon=="clippingMask"||icon=="layerMask"){
  const auto owner=rows.owner(row);currentDocument().selectTimelineRow(*rows.at(row));
  if(icon=="layerStyle")showColorOverlay(false,false,false,false,false,0,owner);
  else if(icon=="layerMask")showAttachedMaskMenu(owner,currentDocument().frame().id);
  else currentDocument().toggleClippingMask();
  refresh();return;
 }
 if(!layer)return;
 const auto id=layer->id,tileset=layer->tilemapTilesetId;
 if(icon=="text"){
  const auto* cel=currentDocument().timeline().findCel(id,currentDocument().frame().id);if(!cel)return;
  const auto resolved=currentDocument().timeline().resolveSurface(cel->id);
  auto data=resolved.source&&resolved.source->text?*resolved.source->text:newTextToolData(currentDocument().palette().primary);
  data.originX=resolved.surface?resolved.surface->offsetX:0;data.originY=resolved.surface?resolved.surface->offsetY:0;
  currentDocument().selectLayer(id);
  editText(data,cel->id);return;
 }
 currentDocument().selectLayer(id);
 if(icon=="gradientMap"){openGradientMapLayer();return;}
 if(icon!="freeTile"){
  currentDocument().clearTimelineSelection();currentView().maskSlots.clear();currentView().maskAnchor.reset();currentView().virtualSlots.clear();currentView().virtualAnchor.reset();currentView().frameSelection=false;
 }
 if(icon=="tilemap"){
  if(!tileset.empty())currentDocument().setSelectedTileset(tileset);
  tilesetPanelOpen_=true;initializeDocking();docking_.custom=true;docking_.select(11);
 }
 if(icon=="freeTile"){
  const auto* cel=currentDocument().timeline().findCel(id,currentDocument().frame().id);
  const auto resolved=cel?currentDocument().timeline().resolveSurface(cel->id):timeline::Resolution{};
  if(!resolved.source||!resolved.source->freeTiles||resolved.source->freeTiles->instances.empty()){status_=U"没有可打开的实例";refresh();return;}
  currentDocument().clearTimelineSelection();currentDocument().setFreeTileInstanceView(true);
  if(freeTileInstancesSeparate_){freeTileInstancesOpen_=true;initializeDocking();docking_.custom=true;docking_.select(13);}
 }
 refresh();
}
void Editor::layoutLayerContentIcons(){
 constexpr int slots=6,step=12;
 // PixelUtilityIcon.text and tool-text-normal share the exact legacy paths and alpha.
 // Reuse the existing editable sheet slice rather than duplicating its pixels.
 for(const auto suffix:{"","-disabled"})if(!toolIcons_.assets.patches.count(std::string("text")+suffix)){
  const auto source=toolIcons_.assets.patches.find(std::string("tool-text-normal")+suffix);
  if(source!=toolIcons_.assets.patches.end())toolIcons_.assets.patches[std::string("text")+suffix]=source->second;
 }
 while(layerContentIcons_.size()<layerRows_.size()*slots){
  const auto index=layerContentIcons_.size();
  auto button=timelineButton(U"",[this,index,slots]{const auto icon=layerContentIcons_[index]->icon;openLayerContentIcon(currentView().layers+int(index/slots),icon);});
  button->skinStyle="timeline-row";button->iconSkin=&toolIcons_;button->timelineParentPainted=true;
  button->doubleClick=[]{};button->doubleClickLeftOnly=true;
  button->hoverRepaint=[this]{invalidateTimelineGrid();};button->paletteViewport=[this]{return timelineRowViewport();};
  layerContentIcons_.push_back(button);
 }
 const TimelineRows rows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_);
 for(std::size_t i=0;i<layerRows_.size();++i){
  auto row=layerRows_[i];row->timelineCaptionRightPadding=0;
  const auto* layer=rows.layer(currentView().layers+int(i));std::vector<std::pair<std::string,std::string>> icons;
  if(layer&&!rows.mask(currentView().layers+int(i))&&row->timelineVisible){
   if(layer->kind=="text")icons.push_back({"text","编辑文字"});
   if(layer->kind=="adjustment")icons.push_back({"gradientMap","编辑渐变映射"});
   if(layer->kind=="tilemap")icons.push_back({"tilemap","选择瓦片图层与瓦片集"});
   if(layer->kind=="free-tile")icons.push_back({"freeTile","打开实例图层"});
   if(layer->background)icons.push_back({"image","背景图层"});
   if(!layer->linkedContentId.empty())icons.push_back({"linkedLayer","链接图层"});
  }
  if(rows.mask(currentView().layers+int(i))&&row->timelineVisible)icons.push_back({"layerMask","图层蒙版"});
  if(!rows.mask(currentView().layers+int(i))&&row->timelineVisible){
   const auto* group=layer?nullptr:currentDocument().findGroup(rows.owner(currentView().layers+int(i)));
   const auto styles=layer?layer->layerStyles:group?group->layerStyles:std::optional<timeline::ColorOverlayStyle>{};
   if(styles&&styles->enabled&&(styles->stroke.enabled||styles->shadow.enabled||styles->innerGlow.enabled||styles->overlayEnabled||styles->gradientEnabled||styles->gradientMapEnabled))icons.push_back({"layerStyle","图层样式"});
   if(layer?layer->clippingMask:group&&group->clippingMask)icons.push_back({"clippingMask","剪贴蒙版"});
  }
  row->timelineCaptionRightPadding=int(icons.size())*step;
  for(int k=0;k<slots;++k){auto b=layerContentIcons_[i*slots+k];const bool shown=k<int(icons.size());b->timelineVisible=shown;b->setVisible(shown);if(!shown)continue;
   b->icon=icons[k].first;b->active=row->active;b->setEnabled(pending_==Pending::None);b->setTransparent(columnFloating(2)||pending_!=Pending::None);
   const auto r=row->bounds();b->setBounds({r.x2()-(int(icons.size())-k)*step*uiScale,r.y,step*uiScale,r.h});
   if(layerTooltips_&&layerTooltips_->getTooltipFor(b)!=icons[k].second){layerTooltips_->removeTooltipFor(b);layerTooltips_->addTooltipFor(b,icons[k].second);}
  }
 }
}

void Editor::smokeLayerContentIcons(){
 std::ofstream trace(assets_.parent_path()/"layer-content-icons-trace.txt");auto stage=[&](const char* text){trace<<text<<std::endl;};stage("start");
 smoke_=true;documentOpen_=true;homeOpen_=false;pending_=Pending::None;currentPlayback().playing=false;
 setBounds({0,0,1280,960});replaceDocumentForSmoke(Document(16,16));currentView().layers=0;refresh();
 stage("initialized");
 replaceDocumentForSmoke(Document(16,16));currentDocument().addLayer();currentDocument().fillSelectionOrCanvas(0xffffffff);
 const auto owner=currentDocument().layer().id,frame=currentDocument().frame().id;currentDocument().createAttachedMask(owner,frame);currentDocument().exitAttachedMask();
 timeline::ColorOverlayStyle style;style.stroke.enabled=true;currentDocument().beginLayerStyle();currentDocument().commitLayerStyle(style);currentDocument().toggleClippingMask();refresh();
 {const TimelineRows rows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_);const int row=rows.index(owner)-currentView().layers;
  std::vector<std::string> found;for(int k=0;k<6;++k){auto b=layerContentIcons_.at(row*6+k);if(b->timelineVisible){found.push_back(b->icon);if(!toolIcons_.assets.patches.count(b->icon))throw std::runtime_error("Layer state icon missing legacy material");}}
  if(found!=std::vector<std::string>{"layerStyle","clippingMask"})throw std::runtime_error("Layer style/clipping/mask status icons missing");
 }
 currentDocument().deleteAttachedMask(owner,frame);currentDocument().setLayerStylesEnabled({owner},false);currentDocument().toggleClippingMask();refresh();
 for(auto b:layerContentIcons_)if(b->timelineVisible)throw std::runtime_error("Disabled layer state retained icon");
 stage("layer state icons passed");
 replaceDocumentForSmoke(Document(16,16));refresh();

 auto check=[&](const std::string& expected){
  stage(expected.c_str());
  refresh();const TimelineRows rows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_);const int row=rows.index(currentDocument().layer().id)-currentView().layers;
  if(row<0||row>=int(layerRows_.size()))throw std::runtime_error("Content icon fixture offscreen");
  auto b=layerContentIcons_.at(row*6);
  if(!b->timelineVisible||b->icon!=expected||b->bounds().x2()!=layerRows_[row]->bounds().x2()||b->bounds().h!=layerRows_[row]->bounds().h||layerRows_[row]->timelineCaptionRightPadding<12)throw std::runtime_error("Content icon geometry/type differs from legacy");
  if(!toolIcons_.assets.patches.count(expected)||!toolIcons_.assets.patches.count(expected+"-disabled"))throw std::runtime_error("Missing legacy content icon material");
  const auto selected=currentDocument().timelineSelection().layers;
  manager()->setMouse(b);
  stage("mouse");
  ui::MouseMessage enter(ui::kMouseEnterMessage,os::PointerType::Mouse,ui::kButtonNone,ui::kKeyNoneModifier,b->bounds().center());b->onProcessMessage(&enter);
  ui::MouseMessage down(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,b->bounds().center());b->onProcessMessage(&down);
  stage("down");
  if(timelineGesture_.kind||currentDocument().timelineSelection().layers!=selected)throw std::runtime_error("Content icon press leaked into row gesture");
  ui::MouseMessage up(ui::kMouseUpMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,b->bounds().center());b->onProcessMessage(&up);
  stage("up");
  return b;
 };
 currentDocument().setLayerBackground(currentDocument().layer().id,true);currentDocument().selectTimelineLayer(currentDocument().layer().id);check("image");
 if(!currentDocument().timelineSelection().layers.empty()||pending_!=Pending::None)throw std::runtime_error("Background icon must activate canvas context only");
 currentDocument().createGradientMapLayer();check("gradientMap");if(pending_!=Pending::ColorAdjustment||!editingLayerAdjustment_)throw std::runtime_error("Adjustment icon failed to open content editor");resolve(false);
 currentDocument().createTilemapLayer(2,2,U"瓦片图层");check("tilemap");if(!tilesetPanelOpen_||pending_!=Pending::None)throw std::runtime_error("Tilemap icon failed to show tileset panel");
 currentDocument().createFreeTileLayer(U"自由瓦片");check("freeTile");if(currentDocument().freeTileInstanceView()||pending_!=Pending::None)throw std::runtime_error("Empty free tile icon should show status only");
 replaceDocumentForSmoke(Document(16,16));auto text=newTextToolData(0xff123456);text.text=u"Text";timeline::Surface surface;surface.width=surface.height=1;surface.pixels={0xff123456};currentDocument().beginTextDraft(text,surface);currentDocument().commitTextDraft();
 const auto history=currentDocument().historySize();check("text");if(currentDocument().historySize()!=history||currentDocument().textDraftActive()||pending_!=Pending::None)throw std::runtime_error("Text icon cancel modified content/history");
 currentDocument().addLayer();const auto linked=currentDocument().createLinkedLayer(currentDocument().layer().id);if(linked.empty())throw std::runtime_error("Linked row fixture failed");currentDocument().selectLayer(linked);check("linkedLayer");
 timelineHidden_=true;refresh();const TimelineRows linkedRows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),false);const int linkedRow=linkedRows.index(linked)-currentView().layers;if(!layerContentIcons_.at(linkedRow*6)->timelineVisible)throw std::runtime_error("Ordinary mode lost special content entry");timelineHidden_=false;
 currentDocument().createTilemapLayer(2,2,U"瓦片图层");currentDocument().createGradientMapLayer();currentDocument().addLayer();currentDocument().setLayerBackground(currentDocument().layer().id,true);refresh();
 auto image=os::instance()->makeRgbaSurface(bounds().w,bounds().h);image->clear();{ui::Graphics g(image);ui::PaintEvent event(this,&g);onPaint(event);}writeSmokeFrame(image.get(),assets_.parent_path()/"layer-content-icons.bmp");
 replaceDocumentForSmoke(Document(16,16));refresh();for(auto b:layerContentIcons_)if(b->timelineVisible)throw std::runtime_error("Recycled normal row retained special icon");
}

void Editor::layoutHiddenTimelineRows(){
 const TimelineRows rows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),false);
 auto ensure=[&](std::vector<TimelineButton*>& pool,int kind){while(pool.size()<layerRows_.size()){const auto slot=pool.size();auto b=new TimelineButton(font_,skin_,U"",[this,slot,kind]{const TimelineRows rows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),false);const auto* n=rows.at(int(slot)+currentView().layers);if(!n||!timelineHidden_)return;const auto owner=n->id,frame=currentDocument().frame().id;if(kind==0){currentDocument().exitAttachedMask();currentView().maskSlots.clear();currentDocument().selectTimelineLayer(owner);}else if(kind==1){currentDocument().selectAttachedMask(owner,frame,false);currentDocument().clearTimelineSelection();currentView().maskSlots.clear();currentView().virtualSlots.clear();currentView().virtualAnchor.reset();}else if(const auto* m=timeline::resolvedMask(currentDocument().timeline().state(),owner,frame))currentDocument().setMaskMoveWithOwner(owner,frame,!m->moveWithOwner);refresh();});if(kind==1)b->pointerPress=[this,b,slot](const ui::MouseMessage& mouse){const TimelineRows rows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),false);const auto* n=rows.at(int(slot)+currentView().layers);if(!n||!timelineHidden_)return;if(mouse.right()){showAttachedMaskMenu(n->id,currentDocument().frame().id);return;}if(mouse.altPressed()){toggleMaskIsolation(n->id,currentDocument().frame().id,mouse.shiftPressed());currentView().maskSlots.clear();currentView().maskAnchor.reset();currentDocument().clearTimelineSelection();refresh();}else b->Click();};b->skinStyle="timeline-row";b->timelineParentPainted=true;b->iconSkin=&toolIcons_;b->hoverRepaint=[this]{invalidateTimelineGrid();};b->paletteViewport=[this]{return timelineRowViewport();};addChild(b);pool.push_back(b);}};
 ensure(hiddenCelThumbnails_,0);ensure(hiddenMaskThumbnails_,1);ensure(hiddenMaskLinks_,2);
 for(std::size_t i=0;i<layerRows_.size();++i){auto cel=hiddenCelThumbnails_[i],mask=hiddenMaskThumbnails_[i],link=hiddenMaskLinks_[i];for(auto b:{cel,mask,link}){b->timelineVisible=false;b->setVisible(false);b->setEnabled(pending_==Pending::None);if(!timelineHidden_&&b->cancelTimelineImage){b->cancelTimelineImage();b->cancelTimelineImage={};b->timelineImageKey.clear();b->timelineImage.reset();}}if(!timelineHidden_||!layerRows_[i]->timelineVisible)continue;const int index=int(i)+currentView().layers;const auto* node=rows.at(index);if(!node)continue;auto row=layerRows_[i];const auto owner=node->id;const auto frame=currentDocument().frame().id;const bool group=node->kind==LayerPanelKind::Group;const auto* attached=timeline::directMask(currentDocument().timeline().state(),owner,frame);auto rect=row->bounds();rect.x-=12*uiScale;rect.w+=12*uiScale;row->setBounds(rect);layerAutoLinks_[i]->setVisible(group);layerAutoLinks_[i]->timelineVisible=group;int left=rect.x+(2+node->depth*TimelineButton::timelineIndentWidth+(group?14:0))*uiScale;const int top=rect.y+6*uiScale;
 auto show=[&](TimelineButton* b,gfx::Rect box){b->setBounds(box);b->timelineVisible=true;b->setVisible(true);b->setTransparent(columnFloating(2)||pending_!=Pending::None);};
 if(!group){show(cel,{left,top,32*uiScale,32*uiScale});cel->active=currentDocument().activeMaskId().empty()&&currentDocument().layer().id==owner;cel->context=[this,owner]{if(const auto* c=currentDocument().timeline().findCel(owner,currentDocument().frame().id)){prepareCelContext(c->id);showLayerContextMenu(3);}};bindHiddenTimelineThumbnail(cel,owner,false);left+=34*uiScale;}
 if(attached){show(link,{left,top+8*uiScale,12*uiScale,15*uiScale});link->icon="aspectLink";link->active=timeline::resolvedMask(currentDocument().timeline().state(),owner,frame)->moveWithOwner;left+=14*uiScale;show(mask,{left,top,32*uiScale,32*uiScale});mask->active=currentDocument().activeMaskId()==timeline::resolvedMask(currentDocument().timeline().state(),owner,frame)->id;mask->context=[this,owner]{showAttachedMaskMenu(owner,currentDocument().frame().id);};bindHiddenTimelineThumbnail(mask,owner,true);left+=34*uiScale;}
 row->timelineCaptionPadding=(left-rect.x)/uiScale+2;}
}

void Editor::layoutLayers() {InteractionScope interactionScope(1,"timeline-layout");syncHistoryPanel();

    timelinePaintCacheValid_=false;

    const int priorLabelWidth=timelineLabelWidth();

    auto place=[](ui::Widget* widget,const gfx::Rect& box){if(widget->bounds()!=box)widget->setBounds(box);};

    if(timelineSelectionIdentity_!=currentDocument().identity()){clearTimelineRowSelection();currentView().virtualSlots.clear();currentView().virtualAnchor.reset();currentView().frameSelection=false;currentView().guides=true;timelineSelectionIdentity_=currentDocument().identity();}

    currentView().frameSelection=!currentDocument().selectedFrames().empty();

    const auto& formal=currentDocument().timelineSelection();

    selectedTimelineLayer_=formal.layers.empty()?std::string{}:formal.layers.back();

    const auto* selectedCel=formal.cels.empty()?nullptr:currentDocument().timeline().findCelById(formal.cels.back());

    selectedTimelineCelLayer_=selectedCel?selectedCel->layerId:std::string{};selectedTimelineCelFrame_=selectedCel?selectedCel->frameId:std::string{};

    if(!layerRow_)return;const auto rc=uiLogical(clientBounds());const auto l=columnLayout(rc,2);const int x=rc.x+l.workX+5,y=rc.y+l.layerTop;

    layoutFreeTileInstancePanel();
    if(integratedFreeTileInstances()&&documentOpen_&&!homeOpen_&&columnShown(2)){
      for(const auto& controls:{layerRows_,layerEyes_,layerLocks_,layerAutoLinks_,layerContentIcons_,frameHeaders_,frameCells_,hiddenCelThumbnails_,hiddenMaskThumbnails_,hiddenMaskLinks_})for(auto b:controls){b->timelineVisible=false;b->setVisible(false);}
      for(auto b:timelineInactive_)b->setVisible(false);for(auto b:layerQuickButtons_)b->setVisible(false);
      for(ui::Widget* w:{static_cast<ui::Widget*>(layerProperties_),static_cast<ui::Widget*>(layerQuickSettings_),static_cast<ui::Widget*>(layerLabelSeparator_),static_cast<ui::Widget*>(timelineHorizontal_),static_cast<ui::Widget*>(timelineVertical_)})if(w)w->setVisible(false);
      return;
    }

    const std::unordered_set<std::string> selectedLayers(formal.layers.begin(),formal.layers.end());

    timelineSelectedCels_.clear();timelineSelectedCels_.insert(formal.cels.begin(),formal.cels.end());

    const std::unordered_set<std::string> selectedFrames(currentDocument().selectedFrames().begin(),currentDocument().selectedFrames().end());

    const auto& layers=currentDocument().timeline().state().layers;const TimelineRows visual(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_);

    layoutTimelineScrollBars(l);const int capacity=timelineCapacity(l);

    while(layerRows_.size()<std::size_t(std::min(capacity,visual.size()))) {

      const auto i=layerRows_.size();auto select=[this,i]{selectTimelineLayer(currentView().layers+i);};

      auto row=i==0?layerRow_:timelineButton(U"",select);if(i==0)row->Click.connect(select);row->skinStyle="timeline-row";row->doubleClickLeftOnly=true;row->doubleClick=[this,i]{TimelineRows rows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_);if(!rows.mask(currentView().layers+int(i)))openLayerPropertiesFor(currentView().layers+i);};row->context=[this,i]{prepareLayerContext(TimelineRows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_).at(int(i)+currentView().layers)->id);showLayerContextMenu(1);};

      row->pointerPress=[this,i](const ui::MouseMessage& mouse){if(processGroupExpandGesture(const_cast<ui::MouseMessage*>(&mouse)))return;beginTimelineGesture(1,currentView().layers+int(i),-1,mouse);};
      // This row alone remains interactive under the property form. Its
      // pointer hook still rejects clicks covered by the actual form.
      if(auto background=dynamic_cast<DialogBackground<TimelineButton>*>(row))
        background->blocked=[this]{return pending_!=Pending::None && pending_!=Pending::LayerOpacity;};


      auto eye=i==0?layerEye_:timelineButton(U"",[this,i]{const auto id=TimelineRows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_).at(int(i)+currentView().layers)->id;currentDocument().beginVisibilityGesture();currentDocument().previewVisibilityGesture(id,!visibilityValue(id));currentDocument().commitVisibilityGesture();refresh();});eye->iconSkin=&toolIcons_;eye->skinStyle="timeline-row";eye->context=[this,i]{prepareLayerContext(TimelineRows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_).at(int(i)+currentView().layers)->id);showLayerContextMenu(1);};eye->pointerPress=[this,i](const ui::MouseMessage& mouse){if(mouse.right()){prepareLayerContext(TimelineRows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_).at(int(i)+currentView().layers)->id);showLayerContextMenu(1);return;}beginVisibilityGesture(TimelineRows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_).at(int(i)+currentView().layers)->id,mouse);};

      auto lock=timelineButton(U"",[this,i]{const auto id=TimelineRows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_).at(int(i)+currentView().layers)->id;ui::MouseMessage press(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,{});beginLockGesture(id,press);finishLockGesture();refresh();});lock->iconSkin=&toolIcons_;lock->skinStyle="timeline-row";lock->context=[this,i]{prepareLayerContext(TimelineRows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_).at(int(i)+currentView().layers)->id);showLayerContextMenu(1);};lock->pointerPress=[this,i](const ui::MouseMessage& mouse){if(mouse.right()){prepareLayerContext(TimelineRows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_).at(int(i)+currentView().layers)->id);showLayerContextMenu(1);return;}beginLockGesture(TimelineRows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_).at(int(i)+currentView().layers)->id,mouse);};

      auto autoLink=timelineButton(U"",[this,i]{TimelineRows rows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_);const auto* node=rows.at(int(i)+currentView().layers);if(!node)return;if(!rows.mask(int(i)+currentView().layers)&&rows.group(int(i)+currentView().layers))currentDocument().toggleGroupCollapsed(node->id);else{ui::MouseMessage press(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,{});beginAutoLinkGesture(node->id,press);finishAutoLinkGesture();}refresh();});

      autoLink->skinStyle="timeline-row";autoLink->iconSkin=&toolIcons_;autoLink->pointerPress=[this,i](const ui::MouseMessage& mouse){if(processGroupExpandGesture(const_cast<ui::MouseMessage*>(&mouse)))return;beginAutoLinkGesture(TimelineRows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_).at(int(i)+currentView().layers)->id,mouse);};

      layerRows_.push_back(row);layerEyes_.push_back(eye);layerLocks_.push_back(lock);layerAutoLinks_.push_back(autoLink);

    }

    for(std::size_t i=0;i<layerRows_.size();++i) {

      const bool shown=columnShown(2) && int(i)<capacity && int(i)+currentView().layers<visual.size();const int rowY=y+timelineRowsOffset()+int(i)*timelineRowHeight();

      for(auto b:{layerRows_[i],layerEyes_[i],layerLocks_[i],layerAutoLinks_[i]}){b->timelineParentPainted=true;b->timelineVisible=shown;b->setTransparent(columnFloating(2) || (pending_!=Pending::None&&pending_!=Pending::LayerOpacity));b->hoverRepaint=[this]{invalidateTimelineGrid();};b->paletteViewport=[this]{return timelineRowViewport();};b->setVisible(shown);b->setEnabled(pending_==Pending::None || (pending_==Pending::LayerOpacity && b==layerRows_[i] && !visual.mask(int(i)+currentView().layers)));}

      if(!shown)continue;const auto* node=visual.at(int(i)+currentView().layers);const auto* layer=visual.layer(int(i)+currentView().layers);const auto* group=visual.group(int(i)+currentView().layers);auto row=layerRows_[i];row->caption=visual.mask(int(i)+currentView().layers)?(group?U"图层组蒙版":U"图层蒙版"):(group?group->name:layer->name);row->icon="";row->timelineDisplayColor=group?group->displayColor:layer->displayColor;row->iconSkin=&toolIcons_;row->timelineAncestorColors=visual.ancestorColors(int(i)+currentView().layers);const auto* nextRow=visual.at(int(i)+currentView().layers+1);row->timelineNextRowDepth=nextRow?nextRow->depth:0;row->timelineCaptionPadding=2+int(row->timelineAncestorColors.size())*TimelineButton::timelineIndentWidth;
      if(layerTooltips_)layerTooltips_->removeTooltipFor(row);
      row->active=group?currentDocument().selectedGroupId()==node->id:node->id==currentDocument().layer().id;row->timelineSelected=currentView().guides&&currentDocument().selectedFrames().empty()&&formal.cels.empty()&&currentView().virtualSlots.empty()&&(group?std::find(currentDocument().selectedGroupIds().begin(),currentDocument().selectedGroupIds().end(),node->id)!=currentDocument().selectedGroupIds().end():selectedLayers.count(node->id)!=0);
      if(!visual.mask(int(i)+currentView().layers)&&(!currentView().maskSlots.empty()||!formal.maskRows.empty()||!currentDocument().activeMaskId().empty()))row->active=false;
      if(visual.mask(int(i)+currentView().layers)){const auto* mask=timeline::resolvedMask(currentDocument().timeline().state(),visual.owner(int(i)+currentView().layers),currentDocument().frame().id);row->active=(mask&&currentDocument().activeMaskId()==mask->id)||(currentView().maskAnchor&&currentView().maskAnchor->first==visual.owner(int(i)+currentView().layers)&&!currentView().maskSlots.empty())||(!formal.maskRows.empty()&&formal.maskRows.back()==visual.owner(int(i)+currentView().layers));row->timelineSelected=currentView().guides&&std::find(formal.maskRows.begin(),formal.maskRows.end(),visual.owner(int(i)+currentView().layers))!=formal.maskRows.end();}
      for(auto button:{layerEyes_[i],layerLocks_[i],layerAutoLinks_[i]})button->active=row->active;
      layerAutoLinks_[i]->icon=layer?(layer->autoLinkAnimationCels?"animation-auto-link-on":"animation-auto-link-off"):(std::find(currentDocument().collapsedGroupIds().begin(),currentDocument().collapsedGroupIds().end(),node->id)==currentDocument().collapsedGroupIds().end()?"folderOpen":"folder");if(visual.mask(int(i)+currentView().layers)){const auto* m=timeline::resolvedMask(currentDocument().timeline().state(),visual.owner(int(i)+currentView().layers),currentDocument().frame().id);layerAutoLinks_[i]->icon=m&&m->autoLinkAnimationCels?"animation-auto-link-on":"animation-auto-link-off";}layerAutoLinks_[i]->setEnabled(pending_==Pending::None);place(layerAutoLinks_[i],toDisplay(gfx::Rect(x+24,rowY,12,timelineRowHeight())).offset(0,-currentView().layerRemainder));
      if(visual.mask(int(i)+currentView().layers)){const auto owner=visual.owner(int(i)+currentView().layers);const auto* m=timeline::resolvedMask(currentDocument().timeline().state(),owner,currentDocument().frame().id);const bool exists=pending_==Pending::None&&m;layerEyes_[i]->setEnabled(exists);layerLocks_[i]->setEnabled(exists&&maskLayerControlsAvailable(owner,currentDocument().frame().id));layerAutoLinks_[i]->setEnabled(exists&&maskLayerControlsAvailable(owner,currentDocument().frame().id));}
      place(row,toDisplay(gfx::Rect(x+36,rowY,timelineLabelWidth()-36,timelineRowHeight())).offset(0,-currentView().layerRemainder));layerEyes_[i]->icon=visibilityValue(node->id)?"eye":"eyeOff";place(layerEyes_[i],toDisplay(gfx::Rect(x,rowY,12,timelineRowHeight())).offset(0,-currentView().layerRemainder));layerLocks_[i]->icon=lockValue(node->id)?"lock":"unlock";place(layerLocks_[i],toDisplay(gfx::Rect(x+12,rowY,12,timelineRowHeight())).offset(0,-currentView().layerRemainder));

    }

    const auto& frames=currentDocument().timeline().state().frames;const int columns=timelineColumns(l);const int active=int(currentDocument().activeFrameIndex());if(!timelineGesture_.kind && !loopTrackDrag_ && !layerLabelWidth_.dragging && timelineLastActiveFrame_!=currentDocument().frame().id){if(active<currentView().frames){currentView().frames=active;currentView().frameRemainder=0;}else if(active>=currentView().frames+columns){currentView().frames=active-columns+1;currentView().frameRemainder=0;}}timelineLastActiveFrame_=currentDocument().frame().id;layoutTimelineScrollBars(l);

    while(frameHeaders_.size()<std::size_t(columns)){const auto col=frameHeaders_.size();auto b=timelineButton(U"",[this,col]{currentDocument().selectFrameHeader(currentDocument().timeline().state().frames.at(currentView().frames+col).id,0,currentPlayback().playing);markFrameSelection();refresh();});b->skinStyle="timeline-row";

      b->pointerPress=[this,col](const ui::MouseMessage& mouse){beginTimelineGesture(2,-1,currentView().frames+int(col),mouse);};

      b->doubleClickLeftOnly=true;b->doubleClick=[this,col]{openFramePropertiesFor(currentView().frames+col);};

      b->context=[this,col]{const auto id=currentDocument().timeline().state().frames.at(currentView().frames+col).id;if(std::find(currentDocument().selectedFrames().begin(),currentDocument().selectedFrames().end(),id)==currentDocument().selectedFrames().end())currentDocument().selectFrameHeader(id,0,currentPlayback().playing);markFrameSelection();contextFrameId_=id;refresh();showLayerContextMenu(2);};frameHeaders_.push_back(b);}

    for(std::size_t col=0;col<frameHeaders_.size();++col){auto b=frameHeaders_[col];const int index=currentView().frames+int(col);const bool shown=columnShown(2) && !timelineHidden_ && int(col)<columns && index<int(frames.size());b->timelineParentPainted=true;b->timelineVisible=shown;b->setTransparent(columnFloating(2) || pending_!=Pending::None);b->hoverRepaint=[this]{invalidateTimelineGrid();};b->paletteViewport=[this]{return timelineFrameViewport(true);};b->setVisible(shown);b->setEnabled(pending_==Pending::None);if(shown){const auto n=std::to_string(index+1);b->caption=std::u32string(n.begin(),n.end());b->centerCaption=true;b->active=frames[index].id==currentDocument().frame().id || selectedFrames.count(frames[index].id)!=0;b->timelineSelected=currentView().guides && currentView().frameSelection && selectedFrames.count(frames[index].id)!=0;place(b,toDisplay(gfx::Rect(x+timelineLabelWidth()+int(col)*timelineFrameWidth(),y+timelineHeaderOffset(),timelineFrameWidth(),timelineHeaderHeight())).offset(-currentView().frameRemainder,0));}}

    while(frameCells_.size()<std::size_t(columns*capacity)){const auto slot=frameCells_.size();auto b=timelineButton(U"",[this,slot]{const auto rc=uiLogical(clientBounds());const auto l=columnLayout(rc,2);const int cols=timelineColumns(l);selectTimelineCel(currentView().layers+slot/cols,currentView().frames+slot%cols);});b->skinStyle="timeline-row";b->timelineCel=true;b->context=[this,slot]{const auto rc=uiLogical(clientBounds());const auto l=columnLayout(rc,2);const int cols=timelineColumns(l);if(const auto* cel=TimelineRows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_).cel(currentView().layers+slot/cols,currentView().frames+slot%cols)){prepareCelContext(cel->id);showLayerContextMenu(3);}};frameCells_.push_back(b);}

    const auto maskVisualSlots=maskTimelineVisualSlots();
    for(std::size_t slot=0;slot<frameCells_.size();++slot){auto b=frameCells_[slot];const int row=int(slot)/columns,col=int(slot)%columns,index=currentView().frames+col;const bool shown=columnShown(2) && !timelineHidden_ && row<capacity && row+currentView().layers<visual.size() && index<int(frames.size());b->timelineParentPainted=true;b->timelineVisible=shown;b->setTransparent(columnFloating(2) || pending_!=Pending::None);b->hoverRepaint=[this]{invalidateTimelineGrid();};b->paletteViewport=[this]{return timelineFrameViewport();};b->setVisible(shown);b->setEnabled(pending_==Pending::None);b->pointerPress=[this,row,col](const ui::MouseMessage& mouse){beginTimelineGesture(3,row+currentView().layers,col+currentView().frames,mouse);};if(shown){const auto* cel=visual.cel(row+currentView().layers,index);const bool maskRow=visual.mask(row+currentView().layers);const auto* mask=maskRow?timeline::resolvedMask(currentDocument().timeline().state(),visual.owner(row+currentView().layers),frames[index].id):nullptr;b->timelineMaskCell=maskRow;b->timelineMaskMarkerSelected=false;b->timelineCel=mask?true:celHasContent(cel);b->iconSkin=&toolIcons_;b->icon="";b->active=(visual.at(row+currentView().layers)->id==currentDocument().layer().id || currentDocument().selectedGroupId()==visual.at(row+currentView().layers)->id) || frames[index].id==currentDocument().frame().id;b->timelineSelected=currentView().maskSlots.empty() && currentView().guides && (cel?timelineSelectedCels_.count(cel->id)!=0:std::find(currentView().virtualSlots.begin(),currentView().virtualSlots.end(),*visual.slot(row+currentView().layers,index))!=currentView().virtualSlots.end());if(!maskRow&&(!currentView().maskSlots.empty()||!formal.maskRows.empty()||!currentDocument().activeMaskId().empty()))b->active=frames[index].id==currentDocument().frame().id;
    if(maskRow){
      const auto owner=visual.owner(row+currentView().layers);
      const bool rowSelected=currentView().guides&&currentDocument().selectedFrames().empty()&&std::find(formal.maskRows.begin(),formal.maskRows.end(),owner)!=formal.maskRows.end();
      const bool cellSelected=std::find(maskVisualSlots.begin(),maskVisualSlots.end(),std::make_pair(owner,frames[index].id))!=maskVisualSlots.end();
      const bool frameSelected=currentView().guides&&selectedFrames.count(frames[index].id)!=0;
      const bool current=mask&&currentDocument().activeMaskId()==mask->id&&frames[index].id==currentDocument().frame().id;
      const bool ordinaryContext=currentView().maskSlots.empty()&&formal.maskRows.empty()&&currentDocument().activeMaskId().empty();
      bool selectedColumn=false;for(const auto& key:maskVisualSlots)selectedColumn=selectedColumn||key.second==frames[index].id;
      if(ordinaryContext)for(const auto& id:formal.cels){const auto* c=currentDocument().timeline().findCelById(id);selectedColumn=selectedColumn||(c&&c->frameId==frames[index].id);}
      const bool enabledFrame=!currentPlayback().playing||!frames[index].disabled;
      b->icon="";b->timelineSelected=currentView().guides&&cellSelected;
      b->timelineMaskMarkerSelected=rowSelected||frameSelected||cellSelected||current;
      b->active=rowSelected||frameSelected||cellSelected||(enabledFrame&&(current||selectedColumn||frames[index].id==currentDocument().frame().id));
      if(!enabledFrame)b->active=false;
    }place(b,toDisplay(gfx::Rect(x+timelineLabelWidth()+col*timelineFrameWidth(),y+timelineRowsOffset()+row*timelineRowHeight(),timelineFrameWidth(),timelineRowHeight())).offset(-currentView().frameRemainder,-currentView().layerRemainder));}}

    for(std::size_t slot=0;slot<frameCells_.size();++slot){const auto b=frameCells_[slot];const int row=int(slot)/columns,col=int(slot)%columns;const timeline::Cel* cel=b->timelineVisible?visual.cel(row+currentView().layers,currentView().frames+col):nullptr;bindTimelineThumbnail(slot,cel);if(b->timelineVisible&&visual.mask(row+currentView().layers)){const auto* m=timeline::resolvedMask(currentDocument().timeline().state(),visual.owner(row+currentView().layers),currentDocument().timeline().state().frames[currentView().frames+col].id);b->icon="";b->timelineCel=bool(m);
      if(b->cancelTimelineImage)b->cancelTimelineImage();b->cancelTimelineImage={};
      const int size=timelineThumbnailSize()*uiScale;
      const auto owner=visual.owner(row+currentView().layers),frame=currentDocument().timeline().state().frames[currentView().frames+col].id;
      std::ostringstream key;key<<currentDocument().identity()<<':'<<owner<<':'<<frame<<':'<<size<<':'<<currentDocument().revision()<<':'<<currentDocument().contentRevision()<<':'<<currentDocument().gradientRevision();
      if(!m||!size){b->timelineImage.reset();b->timelineImageKey.clear();}
      else if(b->timelineImageKey!=key.str()){
        b->timelineImageKey=key.str();const auto pixels=renderMaskThumbnailPixels(currentDocument(),*m,size);
        b->timelineImage=os::instance()->makeRgbaSurface(size,size);uploadRgbaRegion(*b->timelineImage,pixels.data(),size,size,size);
      }
      if(size)b->timelineCel=false;}else {b->timelineImage.reset();b->timelineImageKey.clear();if(timelineThumbnailSize())b->timelineCel=false;}}

    thumbnailCache_.prune();

    const auto propertiesBounds=toDisplay(gfx::Rect(rc.x+l.workX+l.workW-20,y+19,15,16));if(layerProperties_->bounds()!=propertiesBounds)layerProperties_->setBounds(propertiesBounds);

    layerLabelSeparator_->setBounds(layerLabelSeparatorBounds());layerLabelSeparator_->setVisible(columnShown(2)&&!timelineHidden_);layerLabelSeparator_->setEnabled(pending_==Pending::None);

    layerHeaderOpacity_->setVisible(false);

    const auto layerDock=docking_.groups[docking_.groupOf(2)].dock;
    const bool hideSideActions=layerSideDockAutoHide_&&!timelineHidden_&&(layerDock==panels::Dock::Left||layerDock==panels::Dock::Right);
    for(std::size_t i=0;i<timelineInactive_.size();++i){auto b=timelineInactive_[i];gfx::Rect at;

      if(i<5)at={x+int(i)*14,y+19,15,16};

      else if(i<8)at={x+4*14+15+uiGap+int(i-5)*14,y+19,15,16};

      else if(i<10)at={rc.x+l.workX+l.workW-48+int(i-8)*14,y+19,15,16};

      else at={x+12+int(i-10)*12,y+timelineRowsOffset(),12,12};

      b->setBounds(toDisplay(at));b->setVisible(columnShown(2) && !timelineHidden_ && i<8 && !(hideSideActions&&i>=6));b->setEnabled(enabledTimelineAction(i));if(i==5)b->active=onion_.enabled;if(i==2){b->active=currentPlayback().playing;b->icon=currentPlayback().playing?"playback-pause":"playback-play";}

    }

    const auto quick=layerquick::visible(layerQuickActions_,[this](const std::string& id){return menuCommands_.connected(id);});

    const int quickRight=rc.x+l.workX+l.workW-20;

    for(std::size_t i=0;i<layerQuickButtons_.size();++i){auto b=layerQuickButtons_[i];const int buttonX=quickRight-int(quick.size()-i)*14;const bool shown=columnShown(2)&&!hideSideActions&&i<quick.size() && toDisplay(gfx::Rect(buttonX,y+19,15,15)).x>=(timelineHidden_?toDisplay(gfx::Rect(x,y,1,1)).x:timelineInactive_[7]->bounds().x2()+uiGap*uiScale);b->setVisible(shown);if(shown){const auto id=quick[i].id;b->icon=layerquick::find(id)->icon;b->columnHeaderAction=true;place(b,toDisplay(gfx::Rect(buttonX,y+19,15,15)));b->setEnabled(pending_==Pending::None && menuCommands_.enabled(id));}}

    layerQuickSettings_->columnHeaderAction=true;layerQuickSettings_->setBounds(toDisplay(gfx::Rect(quickRight,y+19,15,15)));layerQuickSettings_->setVisible(columnShown(2));layerQuickSettings_->setEnabled(pending_==Pending::None);

    layoutHiddenTimelineRows();
    layoutLayerContentIcons();
    if(priorLabelWidth!=timelineLabelWidth()){layoutLayers();return;}

    const bool enabled=pending_==Pending::None;

    for(auto b:{layerProperties_}){b->setEnabled(enabled && (!formal.layers.empty()||currentDocument().hasSelectedGroups()));b->setVisible(false);}



  }

double Editor::canvasScale() const {return currentView().zoom*canvasBackingScale;}

bool Editor::modalControl(ui::Widget* w) const {
    if(w&&w->id()=="replace-color-value")return pending_==Pending::ReplaceColor;
    if(w&&w->id()=="image-resize-number-label")return pending_==Pending::ImageResize;
    if(w&&w->id()=="loop-number-label")return pending_==Pending::LoopSection;
    if(w&&w->id()=="preference-search")return pending_==Pending::Preferences;
    if(w&&w->id()=="preference-color-trigger")return pending_==Pending::Preferences;
    for(auto current=w;current&&current!=this;current=current->parent())if((current->id()=="extension-preferences"||current->id()=="script-preferences"))return pending_==Pending::Preferences;
    if(dynamic_cast<QuickCommandDragHandle*>(w))return true;

    if(storedPaletteModalControl(w))return true;

    if(w==gmTrack_||w==gmPicker_||w==gmPreset_||w==gmDither_||w==gmPosition_||w==gmColor_||w==gmName_||w==gmMode_||w==gmReverse_||w==gmPalette_||w==gmSave_||w==gmDelete_||w==gmAdd_||w==gmRemove_||w==gmRestore_||w==gmFlipStops_)return true;

    if(w==aaAutoButton_ || w==aaInterior_ || w==aaLiveButton_ || w==aaSource_ || w==aaOpacity_ || w==aaOpacitySlider_ || w==aaColorEntry_ || w==aaPicker_)return true;

    if(w==convolutionScroll_ || w==convolutionTiled_ || w==convolutionLive_ || w==convolutionApply_ || std::find(convolutionPresets_.begin(),convolutionPresets_.end(),w)!=convolutionPresets_.end() || std::find(convolutionChannels_.begin(),convolutionChannels_.end(),w)!=convolutionChannels_.end())return true;

    if(w==preferenceNavBar_ || w==preferenceContentBar_ || w==errorScrollBar_ || w==dialogClose_ || w==saveBeforeClose_ || w==discard_ || w==keep_ || w==paletteInput_ || w==layerOpacityRange_ || w==layerBlendMode_ || w==layerDescription_ || w==layerDisplayColor_ || w==layerNoColor_ || w==loopDirection_ || w==loopRepeat_ || w==replaceScopeButton_ || w==replacePreviewButton_ || w==replaceRememberButton_ || w==importSheetPreview_ || w==importSheetChoose_ || w==importSheetFit_ || w==importSheetLayout_ || w==importSheetPartial_ || w==importSheetPadding_ || w==gifRange_ || w==gifDirection_ || w==gifTrim_ || w==exportFormatButton_ || w==exportOpenFolderButton_ || w==sheetName_ || w==sheetSplitLayers_ || w==sheetSplitLoops_ || w==sheetFile_ || w==sheetOpenAfter_ || w==sheetLocation_ || w==sheetLivePreview_ || w==sheetValue_ || w==sheetPreview_ || w==exportScaleInput_ || w==exportTrimButton_ || w==exportSelectionButton_ || w==resizeDetect_ || w==resizeLock_ || w==resizeMethod_ || w==adjustmentPreview_ || w==adjustmentColorize_ || std::find(adjustmentToneButtons_.begin(),adjustmentToneButtons_.end(),w)!=adjustmentToneButtons_.end() || w==curveEditor_ || w==curveChannelButton_ || w==curveResetButton_ || w==curveDeleteButton_ || w==extractNameInput_ || w==extractModeButton_)return true;

    if(std::find(paletteSavePreview_.begin(),paletteSavePreview_.end(),w)!=paletteSavePreview_.end())return true;

    if(w==exportFilename_ || w==exportLocation_)return true;for(auto field:layerPresetColors_)if(w==field)return true;for(auto row:preferenceColorRows_)if(w==row.first||w==row.second)return true;for(auto row:preferenceScaleRows_)if(w==row.first||w==row.second)return true;for(auto row:preferenceSizeRows_)if(w==row.width||w==row.height||w==row.remove)return true;

    if(w==exportPresets_.choices || w==exportPresets_.name || w==exportPresets_.save || w==exportPresets_.remove)return true;

    if(w==exportScaleBar_||w==exportLayerButton_ || std::find(exportScaleButtons_.begin(),exportScaleButtons_.end(),w)!=exportScaleButtons_.end())return true;

    auto contains=[w](const auto& items){return std::any_of(items.begin(),items.end(),[w](auto item){return item==w;});};

    return w==preferenceApply_ || contains(preferenceTabs_) || contains(preferenceFields_) || contains(checkerboardFields_) || contains(preferenceRows_) || contains(loopInputs_) || contains(replaceInputs_) || contains(replaceSample_) || contains(importSheetInputs_) || contains(gifInputs_) || contains(sheetButtons_) || contains(sheetPages_) || contains(sheetLayouts_) || contains(resizeInputs_) || contains(adjustmentInputs_) || contains(adjustmentSliders_);

  }

void Editor::invalidateTimelineGrid() {

    timelinePaintCacheValid_=false;

    const auto rc=uiLogical(bounds());const auto l=columnLayout(rc,2);

    invalidateRect(uiPhysical(gfx::Rect(rc.x+l.workX,rc.y+l.layerTop+35,l.workW,l.bottom-l.layerTop-35)));

  }

bool Editor::timelineBorderHit(gfx::Point point) const {

    for(const auto& outline:timelineOutlines()){auto material=skin_.selectionMaterialBounds(uiPhysical(outline.border).offset(outline.offset));material.offset(bounds().x,bounds().y);if(outline.clip.contains(point) && skin_.selectionContains(material,point))return true;}return false;

  }

void Editor::beginTimelineGesture(int kind,int row,int column,const ui::MouseMessage& mouse,bool outline){
 // The property form is non-modal to row selection. Reuse the document's
 // ordinary Ctrl/Shift selection rules without starting a content move.
 if(pending_==Pending::LayerOpacity){
  if(kind!=1 || !mouse.left() || dialogDisplayBounds().contains(mouse.position()))return;
  TimelineRows rows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_);
  const auto* target=rows.at(row);if(!target || rows.mask(row))return;
  currentDocument().selectTimelineRow(*target,mouse.shiftPressed()?2:(mouse.ctrlPressed()||mouse.cmdPressed())?1:0);
  currentView().virtualSlots.clear();currentView().virtualAnchor.reset();currentView().frameSelection=false;
  timelineSelectionIdentity_=currentDocument().identity();currentView().guides=true;paletteFocused_=false;
  refresh();return;
 }

 if(pending_!=Pending::None||!documentOpen_||timelineGesture_.kind)return;
 // Mask row names select rows, whereas mask frame cells select/edit slots.
 // Legacy row clicks prefer Shift range over Ctrl toggle and never start a move.
 if(kind==1&&mouse.left()&&!mouse.altPressed()&&selectMaskPanelRow(row,mouse.shiftPressed()?2:(mouse.ctrlPressed()||mouse.cmdPressed())?1:0))return;
 if(row>=0){TimelineRows maskRows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_);if(maskRows.mask(row)){
  const int col=column<0?int(currentDocument().activeFrameIndex()):column;
  if(mouse.right()){if(col>=0&&col<int(currentDocument().timeline().state().frames.size())){const auto key=std::make_pair(maskRows.owner(row),currentDocument().timeline().state().frames[col].id);if(std::find(currentView().maskSlots.begin(),currentView().maskSlots.end(),key)==currentView().maskSlots.end())selectMaskTimelineRow(row,col);showAttachedMaskMenu(key.first,key.second);}return;}
  if(!mouse.left())return;if(mouse.altPressed()){if(col>=0&&col<int(currentDocument().timeline().state().frames.size()))toggleMaskIsolation(maskRows.owner(row),currentDocument().timeline().state().frames[col].id,mouse.shiftPressed());return;}kind=4;column=col;
 }}
 if(pending_!=Pending::None||!documentOpen_||timelineGesture_.kind)return;const auto& state=currentDocument().timeline().state();TimelineRows visual(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_);if((kind!=2&&!visual.at(row))||(kind!=1&&(column<0||column>=int(state.frames.size()))))return;if(kind==3&&visual.group(row)&&!mouse.left())return;
 auto& d=timelineGesture_;d={};d.kind=kind;d.starting=true;d.row=d.targetRow=row;d.column=d.targetColumn=column;d.origin=d.pointer=mouse.position();d.identity=currentDocument().identity();d.right=mouse.right();d.copy=mouse.altPressed()&&!d.right;d.altClick=d.copy;d.addContent=mouse.shiftPressed();d.snapshot=currentDocument().captureAnimationSelection();d.virtualSlots=currentView().virtualSlots;d.virtualAnchor=currentView().virtualAnchor;d.mode=(mouse.ctrlPressed()||mouse.cmdPressed())?1:mouse.shiftPressed()?2:0;
 d.masks=currentView().maskSlots;d.maskAnchor=currentView().maskAnchor;

 if(kind!=4&&kind!=2){currentView().maskSlots.clear();currentDocument().exitAttachedMask();}
 auto has=[](const auto& ids,const auto& id){return std::find(ids.begin(),ids.end(),id)!=ids.end();};
 if(kind==4){d.pointerAnchor=visual.slot(row,column);const auto key=std::make_pair(visual.owner(row),state.frames[column].id);if(d.mode==2&&has(d.masks,key))d.mode=1;d.canMove=!d.mode&&has(d.masks,key)&&(outline||timelineBorderHit(mouse.position()));if(!d.canMove)selectMaskTimelineRow(row,column,d.mode);}
 else if(kind==1){auto node=*visual.at(row);d.anchor=node.id;d.canMove=!d.mode;const auto& selected=node.kind==LayerPanelKind::Group?d.snapshot.groups:d.snapshot.selection.layers;if(!has(selected,d.anchor)||d.mode)currentDocument().selectTimelineRow(node,d.mode);currentView().virtualSlots.clear();currentView().virtualAnchor.reset();currentView().frameSelection=false;}
 else if(kind==2){d.anchor=state.frames[column].id;d.canMove=!d.mode&&has(d.snapshot.frames,d.anchor)&&(outline||d.copy||(d.right&&d.snapshot.frames.size()>1)||timelineBorderHit(mouse.position()));if(d.mode)currentDocument().selectFrameHeader(d.anchor,d.mode,currentPlayback().playing);else if(!d.canMove)currentDocument().selectFrameHeader(d.anchor,0,currentPlayback().playing);currentView().virtualSlots.clear();currentView().virtualAnchor.reset();markFrameSelection();}
 else{d.pointerAnchor=visual.slot(row,column);const auto* cel=visual.cel(row,column);const bool virtualSelected=has(currentView().virtualSlots,*d.pointerAnchor);bool selected=cel?has(d.snapshot.selection.cels,cel->id):virtualSelected;if(d.mode==2&&selected)d.mode=1;const bool boundary=outline||timelineBorderHit(mouse.position());if(!cel&&virtualSelected&&!d.mode&&boundary)cel=visual.mixedAnchor(*d.pointerAnchor,d.snapshot.selection.cels);if(cel)d.anchor=cel->id;d.canMove=cel&&(d.copy||(!d.mode&&selected&&(boundary||(d.right&&d.snapshot.selection.cels.size()>1))));if(!d.canMove&&!d.mode)selectTimelineSlot(row,column);else if(d.copy&&!selected)selectTimelineSlot(row,column);currentView().frameSelection=false;}
 d.minRow=int(state.layers.size());d.maxRow=-1;d.minColumn=int(state.frames.size());d.maxColumn=-1;if(d.canMove&&kind==3)for(const auto& id:currentDocument().timelineSelection().cels)if(const auto* c=currentDocument().timeline().findCelById(id)){int r=int(currentDocument().timeline().layerIndex(c->layerId)),col=visual.frameIndex(c->frameId);d.minRow=std::min(d.minRow,r);d.maxRow=std::max(d.maxRow,r);d.minColumn=std::min(d.minColumn,col);d.maxColumn=std::max(d.maxColumn,col);}
 timelineSelectionIdentity_=currentDocument().identity();currentView().guides=true;paletteFocused_=false;requestFocus();if(manager())manager()->setCapture(this,true);d.starting=false;timelineScrollTimer_.start();refresh();
}

void Editor::updateTimelineGesture(gfx::Point pointer,bool copy,bool scrolling){
 auto& d=timelineGesture_;if(!d.kind)return;if(d.identity!=currentDocument().identity()){finishTimelineGesture(true);return;}d.pointer=pointer;d.copy=copy&&!d.right;if(!d.moved&&std::hypot(double(pointer.x-d.origin.x),double(pointer.y-d.origin.y))<4)return;d.moved=true;
 const auto l=columnLayout(uiLogical(bounds()),2);const auto at=uiLogical(gfx::Rect(pointer.x-bounds().x,pointer.y-bounds().y,1,1)).origin();const auto& s=currentDocument().timeline().state();TimelineRows visual(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_);if(!visual.size()||s.frames.empty())return;const int columns=timelineColumns(l),capacity=timelineCapacity(l);
 if(scrolling){if(d.kind!=1){if(at.x<l.workX+20+timelineLabelWidth())currentView().frames=std::max(0,currentView().frames-1);else if(at.x>=l.workX+5+timelineLabelWidth()+columns*timelineFrameWidth()-15)currentView().frames=std::min(std::max(0,int(s.frames.size())-columns),currentView().frames+1);}if(d.kind!=2){if(at.y<l.layerTop+timelineRowsOffset()+timelineRowHeight())currentView().layers=std::max(0,currentView().layers-1);else if(at.y>=l.layerTop+timelineRowsOffset()+capacity*timelineRowHeight()-timelineRowHeight())currentView().layers=std::min(std::max(0,visual.size()-capacity),currentView().layers+1);}}
 const double rowAt=(double(at.y-l.layerTop-timelineRowsOffset())+double(currentView().layerRemainder)/uiScale)/timelineRowHeight();d.targetRow=std::clamp(currentView().layers+int(std::floor(rowAt)),0,visual.size()-1);d.targetColumn=std::clamp(currentView().frames+int(std::floor((double(at.x-l.workX-5-timelineLabelWidth())+double(currentView().frameRemainder)/uiScale)/timelineFrameWidth())),0,int(s.frames.size())-1);const double fraction=rowAt-std::floor(rowAt);d.after=d.kind==1?fraction>=.5:(pointer.x-timelineFrameViewport().x+currentView().frameRemainder)%(timelineFrameWidth()*uiScale)>=timelineFrameWidth()*uiScale/2;
 d.realTargetCel.clear();d.rowDrop.reset();
 if(d.kind==4&&d.canMove){d.maskDrop.reset();d.maskPlacements.clear();if(visual.mask(d.targetRow)){const auto target=std::make_pair(visual.owner(d.targetRow),s.frames[d.targetColumn].id);std::vector<Document::MaskSlotKey> sources;for(const auto& key:d.masks)if(timeline::directMask(s,key.first,key.second))sources.push_back(key);d.maskPlacements=currentDocument().mapAttachedMaskBlock(sources,{visual.owner(d.row),s.frames[d.column].id},target);if(!d.maskPlacements.empty())d.maskDrop=target;}}

 if(d.kind==1&&d.canMove){using K=LayerPanelDropTarget::Kind;const auto* node=visual.at(d.targetRow);auto drop=LayerPanelDropTarget{node->kind==LayerPanelKind::Group?(fraction<=.25?K::Above:fraction>=.75?K::Below:K::Inside):(d.after?K::Below:K::Above),node->kind,node->id};if(rowAt+currentView().layers<0)drop={K::Top,LayerPanelKind::Layer,{}};else if(rowAt+currentView().layers>=visual.size())drop={K::Bottom,LayerPanelKind::Layer,{}};
  if(node->kind==LayerPanelKind::Group){const auto* g=visual.group(d.targetRow);bool followingRoot=false;for(int i=d.targetRow+1;i<visual.size();++i)if(visual.at(i)->depth==0){followingRoot=true;break;}bool fromTarget=false;for(const auto& id:currentDocument().timelineSelection().layers){auto it=std::find_if(s.layers.begin(),s.layers.end(),[&](const auto& l){return l.id==id;});if(it!=s.layers.end()&&it->groupId==std::optional<std::string>(node->id))fromTarget=true;}for(const auto& id:currentDocument().selectedGroupIds()){const auto* selected=currentDocument().findGroup(id);if(id==node->id||(selected&&selected->parentGroupId==std::optional<std::string>(node->id)))fromTarget=true;}if(g&&!g->parentGroupId&&!followingRoot&&!fromTarget&&fraction>=.8)drop={K::Bottom,LayerPanelKind::Layer,{}};}
  bool blocked=false;if(drop.kind!=K::Top&&drop.kind!=K::Bottom){if(node->kind==LayerPanelKind::Layer&&!d.copy&&std::find(currentDocument().timelineSelection().layers.begin(),currentDocument().timelineSelection().layers.end(),node->id)!=currentDocument().timelineSelection().layers.end())blocked=true;std::optional<std::string> parent=node->kind==LayerPanelKind::Group?std::optional<std::string>(node->id):visual.layer(d.targetRow)->groupId;std::set<std::string> seen;while(parent&&seen.insert(*parent).second){if(std::find(currentDocument().selectedGroupIds().begin(),currentDocument().selectedGroupIds().end(),*parent)!=currentDocument().selectedGroupIds().end()){blocked=true;break;}const auto* g=currentDocument().findGroup(*parent);parent=g?g->parentGroupId:std::nullopt;}}if(!blocked)d.rowDrop=drop;
 }
 if(d.canMove&&d.kind==3){const auto* anchor=currentDocument().timeline().findCelById(d.anchor);const timeline::Cel* candidate=nullptr;if(anchor&&d.pointerAnchor){if(!d.virtualSlots.empty())candidate=visual.mixedTarget(*anchor,*d.pointerAnchor,d.targetRow,d.targetColumn);else candidate=visual.cel(d.targetRow,d.targetColumn);}if(anchor&&candidate&&d.maxRow>=d.minRow){const int ar=int(currentDocument().timeline().layerIndex(anchor->layerId)),ac=visual.frameIndex(anchor->frameId);const int dr=std::clamp(int(currentDocument().timeline().layerIndex(candidate->layerId))-ar,-d.minRow,int(s.layers.size())-1-d.maxRow),dc=std::clamp(visual.frameIndex(candidate->frameId)-ac,-d.minColumn,int(s.frames.size())-1-d.maxColumn);if(const auto* target=currentDocument().timeline().findCel(s.layers[ar+dr].id,s.frames[ac+dc].id))d.realTargetCel=target->id;}}
 if(!d.canMove){if(d.kind==4){
  // Rebuild from the press snapshot so dragging back shrinks the range.
  auto keys=d.mode?d.masks:std::vector<std::pair<std::string,std::string>>{};
  int target=d.targetRow;if(!visual.mask(target)){int best=d.row;for(int r=std::min(d.row,target);r<=std::max(d.row,target);++r)if(visual.mask(r)&&std::abs(r-target)<std::abs(best-target))best=r;target=best;}
  for(int r=std::min(d.row,target);r<=std::max(d.row,target);++r)if(visual.mask(r))for(int c=std::min(d.column,d.targetColumn);c<=std::max(d.column,d.targetColumn);++c){auto key=std::make_pair(visual.owner(r),s.frames[c].id);if(std::find(keys.begin(),keys.end(),key)==keys.end())keys.push_back(key);}
  selectMaskTimelineRow(target,d.targetColumn,0,&keys);
 }else if(d.kind==2){currentDocument().selectFrameHeader(d.anchor,0,currentPlayback().playing);currentDocument().selectFrameHeader(s.frames[d.targetColumn].id,2,currentPlayback().playing);markFrameSelection();}else if(d.kind==3)selectTimelineSlot(d.targetRow,d.targetColumn,0,visual.rectangle(d.row,d.column,d.targetRow,d.targetColumn));}
 layoutLayers();invalidateTimelineGrid();
}

void Editor::finishTimelineGesture(bool cancel){
 const auto d=timelineGesture_;if(!d.kind)return;timelineScrollTimer_.stop();timelineGesture_={};if(hasCapture())releaseMouse();if(d.identity!=currentDocument().identity())return;const auto& s=currentDocument().timeline().state();TimelineRows visual(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_);
 if(cancel){if(currentDocument().restoreAnimationSelection(d.snapshot)&&!d.snapshot.sessionSelection){currentView().virtualSlots=d.virtualSlots;currentView().virtualAnchor=d.virtualAnchor;currentView().maskSlots=d.masks;currentView().maskAnchor=d.maskAnchor;}}
 else if(d.canMove&&d.moved){currentPlayback().playing=false;currentPlayback().loop={};if(d.kind==4){if(d.maskDrop)try{reportMaskTransfer(currentDocument().moveAttachedMasks(d.masks,{visual.owner(d.row),s.frames[d.column].id},*d.maskDrop));}catch(const std::exception& e){showSaveError(e);}}else if(d.kind==1){if(d.rowDrop)currentDocument().moveLayerPanelRows(*d.rowDrop,d.copy);}else if(d.kind==2){try{if(d.copy)currentDocument().copyTimelineFrames(s.frames[d.targetColumn].id,d.after);else currentDocument().moveSelectedFrames(s.frames[d.targetColumn].id,d.after);}catch(const std::exception& e){showSaveError(e);}}else{const auto* source=currentDocument().timeline().findCelById(d.anchor);const auto* target=currentDocument().timeline().findCelById(d.realTargetCel);if(source&&target){const auto groups=visual.movedGroups(d.virtualSlots,*source,*target);try{currentDocument().moveTimelineCels(d.anchor,d.realTargetCel,d.copy);currentView().virtualSlots=groups;currentView().virtualAnchor=groups.empty()?std::nullopt:std::optional<TimelineSlot>(groups.back());}catch(const std::exception& e){showSaveError(e);}}}}
 else if(!d.moved){if(d.kind==4&&d.canMove)selectMaskTimelineRow(d.row,d.column,d.mode);else if(d.kind==1&&!d.mode){if(const auto* n=visual.at(visual.index(d.anchor)))currentDocument().selectTimelineRow(*n);}else if(d.kind==2&&!d.mode&&!(d.right&&d.canMove)){currentDocument().selectFrameHeader(d.anchor,0,currentPlayback().playing);markFrameSelection();}else if(d.kind==3&&!(d.right&&d.canMove)){if(d.altClick&&!d.anchor.empty()&&visual.layer(d.row)){currentDocument().selectTimelineCelContent(d.anchor,d.addContent);selectionCommandOverride_=true;currentTools().selectionTool=true;selectionPropertiesActive_=true;}else selectTimelineSlot(d.row,d.column,d.mode);}}
 currentView().guides=true;currentView().frameSelection=!currentDocument().selectedFrames().empty();refresh();if(!cancel&&d.right&&!d.moved){if(d.kind==1){prepareLayerContext(d.anchor);showLayerContextMenu(1);}else if(d.kind==3&&!d.anchor.empty()){prepareCelContext(d.anchor);showLayerContextMenu(3);}else if(d.kind==2)showLayerContextMenu(2);}if(currentPlayback().playing&&!cancel){currentDocument().restoreTimelineSelection({},{});currentView().virtualSlots.clear();currentView().virtualAnchor.reset();currentView().frameSelection=false;refresh();}
}

bool Editor::beginTimelineOutline(const ui::MouseMessage& mouse){
 if(advancedActive())return false;int floating=topFloatingColumnAt(mouse.position());if(floating>=0&&floating!=2)return false;if(!documentOpen_||!columnShown(2)||pending_!=Pending::None||timelineGesture_.kind||(!mouse.left()&&!mouse.right())||!timelineBorderHit(mouse.position()))return false;const auto l=columnLayout(uiLogical(bounds()),2);const auto at=uiLogical(gfx::Rect(mouse.position().x-bounds().x,mouse.position().y-bounds().y,1,1)).origin();const auto& s=currentDocument().timeline().state();TimelineRows rows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_);if(!rows.size()||s.frames.empty())return false;int row=std::clamp(currentView().layers+int(std::floor((double(at.y-l.layerTop-timelineRowsOffset())+double(currentView().layerRemainder)/uiScale)/timelineRowHeight())),0,rows.size()-1),column=std::clamp(currentView().frames+int(std::floor((double(at.x-l.workX-5-timelineLabelWidth())+double(currentView().frameRemainder)/uiScale)/timelineFrameWidth())),0,int(s.frames.size())-1);
 if(!currentView().maskSlots.empty()){
  int bestRow=-1,bestColumn=-1,distance=std::numeric_limits<int>::max();for(const auto& slot:currentView().maskSlots){const int r=rows.index(TimelineRows::maskRowId(slot.first)),c=rows.frameIndex(slot.second);if(r<0||c<0)continue;const int next=std::abs(r-row)+std::abs(c-column);if(next<distance){distance=next;bestRow=r;bestColumn=c;}}
  if(bestRow<0)return false;beginTimelineGesture(4,bestRow,bestColumn,mouse,true);
 }
 else if(!currentDocument().timelineSelection().cels.empty()||!currentView().virtualSlots.empty()){int distance=std::numeric_limits<int>::max(),bestRow=-1,bestColumn=-1;auto consider=[&](const TimelineSlot& slot){int r=rows.index(slot.rowId),c=rows.frameIndex(slot.frameId);if(r<0||c<0)return;int next=std::abs(r-row)+std::abs(c-column);if(next<distance){distance=next;bestRow=r;bestColumn=c;}};for(const auto& slot:currentView().virtualSlots)consider(slot);for(const auto& id:currentDocument().timelineSelection().cels)if(const auto* c=currentDocument().timeline().findCelById(id))consider({c->layerId,c->frameId});if(bestRow<0)return false;beginTimelineGesture(3,bestRow,bestColumn,mouse,true);}
 else if(!currentDocument().selectedFrames().empty())beginTimelineGesture(2,-1,column,mouse,true);else if(!currentDocument().timelineSelection().layers.empty()||currentDocument().hasSelectedGroups())beginTimelineGesture(1,row,-1,mouse,true);else return false;return timelineGesture_.kind!=0;
}

std::vector<Editor::TimelineOutline> Editor::timelineOutlines()const{
 std::vector<TimelineOutline> out;if(!documentOpen_||!columnShown(2)||!currentView().guides)return out;
 const bool noSelection=currentDocument().timelineSelection().cels.empty() && currentView().virtualSlots.empty() && currentView().maskSlots.empty() && timelineGesture_.virtualSlots.empty() && timelineGesture_.maskPlacements.empty() &&
   std::none_of(layerRows_.begin(),layerRows_.end(),[](const auto* b){return b->timelineSelected;}) &&
   std::none_of(frameHeaders_.begin(),frameHeaders_.end(),[](const auto* b){return b->timelineSelected;});
 const bool emptyReference=smoke_ && _wgetenv(L"MOONSPRITE_EMPTY_SELECTION_REFERENCE");
 if(noSelection && !emptyReference)return out;
 const auto& state=currentDocument().timeline().state();const TimelineRows visual(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_);const auto l=columnLayout(uiLogical(bounds()),2);const int rows=std::max(0,std::min(timelineCapacity(l),visual.size()-currentView().layers)),cols=timelineHidden_?0:std::max(0,std::min(timelineColumns(l),int(state.frames.size())-currentView().frames));const int x=l.workX+5,y=l.layerTop+timelineHeaderOffset();
 auto add=[&](gfx::Rect box,gfx::Point offset,gfx::Rect clip){clip.enlarge(2*uiScale);auto material=skin_.selectionMaterialBounds(uiPhysical(box).offset(offset));material.offset(bounds().x,bounds().y);out.push_back({box,paletteMousePosition_&&clip.contains(*paletteMousePosition_)&&skin_.selectionContains(material,*paletteMousePosition_),offset,clip});};
 for(int r=0;r<rows;){if(r>=int(layerRows_.size())||!layerRows_[r]->timelineSelected){++r;continue;}int first=r;while(r<rows&&r<int(layerRows_.size())&&layerRows_[r]->timelineSelected)++r;add({x+timelineNameOffset(),y+timelineHeaderHeight()+first*timelineRowHeight(),timelineLabelWidth()-timelineNameOffset()+cols*timelineFrameWidth()+1,(r-first)*timelineRowHeight()+1},{0,-currentView().layerRemainder},timelineRowViewport());}
 for(int c=0;c<cols;){if(c>=int(frameHeaders_.size())||!frameHeaders_[c]->timelineSelected){++c;continue;}int first=c;while(c<cols&&c<int(frameHeaders_.size())&&frameHeaders_[c]->timelineSelected)++c;add({x+timelineLabelWidth()+first*timelineFrameWidth(),y,(c-first)*timelineFrameWidth()+1,rows*timelineRowHeight()+timelineHeaderHeight()+1},{-currentView().frameRemainder,0},timelineFrameViewport(true)|timelineFrameViewport());}
 // Mask rows are separated by owner rows. Outline each contiguous selected run
 // through the same material, physical-coordinate and alpha-hit pipeline.
 const auto maskVisualSlots=maskTimelineVisualSlots();
 for(int r=0;r<rows;++r)if(visual.mask(r+currentView().layers)){
  auto selected=[&](int c){return std::find(maskVisualSlots.begin(),maskVisualSlots.end(),std::make_pair(visual.owner(r+currentView().layers),state.frames[c+currentView().frames].id))!=maskVisualSlots.end();};
  for(int c=0;c<cols;){if(!selected(c)){++c;continue;}const int first=c;while(c<cols&&selected(c))++c;add({x+timelineLabelWidth()+first*timelineFrameWidth(),y+timelineHeaderHeight()+r*timelineRowHeight(),(c-first)*timelineFrameWidth()+1,timelineRowHeight()+1},{-currentView().frameRemainder,-currentView().layerRemainder},timelineFrameViewport());}
 }
 std::vector<TimelineSlot> slots=currentView().virtualSlots;const auto& d=timelineGesture_;const bool moving=d.kind==3&&d.canMove&&d.moved;const auto* anchor=moving?currentDocument().timeline().findCelById(d.anchor):nullptr;const auto* target=moving?currentDocument().timeline().findCelById(d.realTargetCel):nullptr;int dr=0,dc=0;if(anchor&&target){dr=int(currentDocument().timeline().layerIndex(target->layerId))-int(currentDocument().timeline().layerIndex(anchor->layerId));dc=visual.frameIndex(target->frameId)-visual.frameIndex(anchor->frameId);slots=visual.movedGroups(d.virtualSlots,*anchor,*target);}std::unordered_set<std::string> outlineVisibleRows;for(int r=0;r<rows;++r)if(const auto* node=visual.at(r+currentView().layers))outlineVisibleRows.insert(node->id);if(currentView().maskSlots.empty())for(const auto& id:currentDocument().timelineSelection().cels){const auto* cel=currentDocument().timeline().findCelById(id);if(!cel)continue;
 // Stationary rows keep their ID: reject offscreen rows before layer/frame
 // index queries. Translated selections still resolve the destination row.
 if(dr==0 && !outlineVisibleRows.count(cel->layerId))continue;
 const int r=int(currentDocument().timeline().layerIndex(cel->layerId))+dr;
 if(r<0 || r>=int(state.layers.size()) || !outlineVisibleRows.count(state.layers[r].id))continue;
 const int c=visual.frameIndex(cel->frameId)+dc;
 if(c>=currentView().frames&&c<currentView().frames+cols)slots.push_back({state.layers[r].id,state.frames[c].id});}
 // Only visible rows can contribute. The former visual.index() linearly
 // searched every row for every selected slot, including offscreen slots.
 std::unordered_map<std::string,int> visibleRows;visibleRows.reserve(rows);
 for(int r=0;r<rows;++r)if(const auto* node=visual.at(r+currentView().layers))visibleRows.emplace(node->id,r);
 int top=rows,bottom=-1,left=cols,right=-1;
 for(const auto& slot:slots){const auto found=visibleRows.find(slot.rowId);if(found==visibleRows.end())continue;const int r=found->second,c=visual.frameIndex(slot.frameId)-currentView().frames;if(c<0||c>=cols)continue;top=std::min(top,r);bottom=std::max(bottom,r);left=std::min(left,c);right=std::max(right,c);}
 if(smoke_&&_wgetenv(L"MOONSPRITE_OUTLINE_REFERENCE")){auto referenceSlots=slots;if(currentView().maskSlots.empty())for(const auto& id:currentDocument().timelineSelection().cels)if(const auto* cel=currentDocument().timeline().findCelById(id)){int r=int(currentDocument().timeline().layerIndex(cel->layerId))+dr,c=visual.frameIndex(cel->frameId)+dc;if(r>=0&&r<int(state.layers.size())&&c>=0&&c<int(state.frames.size()))referenceSlots.push_back({state.layers[r].id,state.frames[c].id});}int t=rows,b=-1,lft=cols,rgt=-1;for(const auto& slot:referenceSlots){int r=visual.index(slot.rowId)-currentView().layers,c=visual.frameIndex(slot.frameId)-currentView().frames;if(r<0||r>=rows||c<0||c>=cols)continue;t=std::min(t,r);b=std::max(b,r);lft=std::min(lft,c);rgt=std::max(rgt,c);}if(t!=top||b!=bottom||lft!=left||rgt!=right)throw std::runtime_error("Timeline outline visible bounds differ from reference");}
 if(bottom>=0)add({x+timelineLabelWidth()+left*timelineFrameWidth(),y+timelineHeaderHeight()+top*timelineRowHeight(),(right-left+1)*timelineFrameWidth()+1,(bottom-top+1)*timelineRowHeight()+1},{-currentView().frameRemainder,-currentView().layerRemainder},timelineFrameViewport());if(noSelection && emptyReference && !out.empty())throw std::runtime_error("Empty timeline selection produced an outline");return out;
}

void Editor::paintTimelineGrid(ui::Graphics& g) {InteractionScope interactionScope(10,"timeline-paint");
    if(ui_motion::EmbeddedEntranceLayer::partitionColumns(*this,g,[this](ui::Graphics& target){paintTimelineGrid(target);},false))return;

    if(!documentOpen_ || !columnShown(2))return;
    if(integratedFreeTileInstances())return;

    g.saveClip();clipColumn(g,2,true);
    // Occluded child background passes can have no drawable pixels. Avoid
    // rebuilding rows, viewports and selection outlines for an empty clip.
    if(g.getClipBounds().isEmpty() && !(smoke_ && _wgetenv(L"MOONSPRITE_EMPTY_CLIP_REFERENCE"))){g.restoreClip();return;}
    paintLoopTrack(g);{

    auto backgroundHover=[&](TimelineButton* button){

      return paletteMousePosition_ && button->bounds().contains(*paletteMousePosition_);

    };

    // Transparent hit widgets ask their parent to repaint this same composite.

    // Their temporarily hidden flag during laf's background pass is not layout visibility.

    // Viewports are immutable during this synchronous composition. Input keeps
    // its live callbacks; paint reuses one clip per control category.
    const auto paintLayout=columnLayout(uiLogical(clientBounds()),2);
    const bool insertion=timelineGesture_.kind && timelineGesture_.kind!=3 && timelineGesture_.canMove && timelineGesture_.moved;
    // Conservative union of every scrollbar combination, including minimum
    // viewports and selection overhang. Loop track has already painted above.
    const int gridX=paintLayout.workX+5,rowY=paintLayout.layerTop+timelineRowsOffset();
    const int gridRight=gridX+std::max(std::max(1,paintLayout.workW-10)+6,timelineLabelWidth()+6);
    const int gridBottom=rowY+std::max(1,paintLayout.bottom-rowY-6)+6;
    auto coarseMaterial=uiPhysical(gfx::Rect(gridX,rowY-timelineHeaderHeight(),gridRight-gridX,gridBottom-rowY+timelineHeaderHeight()));
    coarseMaterial.enlarge(2*uiScale);
    const bool compareEarly=smoke_ && _wgetenv(L"MOONSPRITE_GRID_EARLY_REFERENCE");
    if(!insertion && !gfx::Rect(coarseMaterial).offset(-bounds().origin()).intersects(g.getClipBounds()) && !compareEarly &&
       !(smoke_ && _wgetenv(L"MOONSPRITE_GRID_DAMAGE_REFERENCE"))){g.restoreClip();return;}
    const auto paintMetrics=timelineScrollMetrics(paintLayout);
    const auto rowViewport=toDisplay(gfx::Rect(paintLayout.workX+5,paintLayout.layerTop+timelineRowsOffset(),paintMetrics.viewportWidth/uiScale,paintMetrics.height/uiScale));
    auto frameViewport=rowViewport;
    if(timelineHidden_){frameViewport.x=frameViewport.x2();frameViewport.w=0;}
    else{frameViewport.x+=timelineLabelWidth()*uiScale;frameViewport.w=std::max(0,frameViewport.w-timelineLabelWidth()*uiScale);}
    auto headerViewport=frameViewport;
    if(timelineHidden_)headerViewport.h=0;
    else{headerViewport.y-=timelineHeaderHeight()*uiScale;headerViewport.h=timelineHeaderHeight()*uiScale;}
    auto material=[&](gfx::Rect box,bool header=false){if(paintMetrics.vertical)box.w+=6*uiScale;if(paintMetrics.horizontal&&!header)box.h+=6*uiScale;return box;};
    const auto rowMaterial=material(rowViewport),frameMaterial=material(frameViewport),headerMaterial=material(headerViewport,true);
    if(smoke_ && _wgetenv(L"MOONSPRITE_VIEWPORT_METRICS_REFERENCE") &&
       (rowMaterial!=timelineMaterialViewport(timelineRowViewport()) || frameMaterial!=timelineMaterialViewport(timelineFrameViewport()) || headerMaterial!=timelineMaterialViewport(timelineFrameViewport(true),true)))throw std::runtime_error("Shared paint metrics differ from live material viewports");
    // All grid primitives are clipped to these viewports. Selection materials
    // extend two physical skin pixels beyond them; retain that overhang.
    auto gridMaterial=rowMaterial|frameMaterial|headerMaterial;
    gridMaterial.enlarge(2*uiScale);
    if(compareEarly && !coarseMaterial.contains(gridMaterial))throw std::runtime_error("Early grid bound excludes actual material viewport");
    if(!insertion && !gridMaterial.offset(-bounds().origin()).intersects(g.getClipBounds()) &&
       !(smoke_ && _wgetenv(L"MOONSPRITE_GRID_DAMAGE_REFERENCE"))){g.restoreClip();return;}
    const bool referenceClip=smoke_ && _wgetenv(L"MOONSPRITE_TIMELINE_CLIP_REFERENCE");

    // Keep vector identity and slot index instead of copying vectors and searching
    // them again for every painted control. Preserve the original paint order.
    for(const auto* buttons:{&layerRows_,&layerEyes_,&layerLocks_,&layerAutoLinks_,&layerContentIcons_,&frameHeaders_,&frameCells_,&hiddenCelThumbnails_,&hiddenMaskThumbnails_,&hiddenMaskLinks_})for(std::size_t slot=0;slot<buttons->size();++slot) {
      auto b=(*buttons)[slot];
      const bool header=buttons==&frameHeaders_;

      if(!b->timelineVisible)continue;

      auto box=b->bounds();box.offset(-bounds().x,-bounds().y);

      auto materialBox=box;materialBox.w+=uiScale;materialBox.h+=uiScale;

      if(!materialBox.intersects(g.getClipBounds()))continue;

      b->timelineBackgroundHover=backgroundHover(b);

      const auto material=header?headerMaterial:buttons==&frameCells_?frameMaterial:rowMaterial;
      if(referenceClip && b->paletteViewport && material!=timelineMaterialViewport(b->paletteViewport(),header))
        throw std::runtime_error("Timeline shared paint clip differs from live callback");
      g.saveClip();if(b->paletteViewport)g.clipRect(gfx::Rect(material).offset(-bounds().origin()));

      b->paintTimelineContent(g,gfx::Rect(0,0,box.w/uiScale,box.h/uiScale),box.origin());

      if(timelineThumbnailSize()){

        if(buttons==&frameCells_){if(slot<thumbnailBindings_.size() && thumbnailBindings_[slot].image){const auto& image=thumbnailBindings_[slot].image;const int size=timelineThumbnailSize()*uiScale;const gfx::Rect target(box.x+(box.w-size)/2,box.y+(box.h-size)/2,size,size);g.drawSurface(image.get(),gfx::Rect(0,0,size,size),target,os::Sampling(),nullptr);}}

      }

      // LayersPanel disabled-frame SVG: rising diagonal, inset 4, currentColor .72.

      if(header){const auto index=currentView().frames+int(slot);if(index<int(currentDocument().timeline().state().frames.size()) && currentDocument().timeline().state().frames[index].disabled){UiPaintScale scale(g);const auto rc=uiLogical(box);g.drawLine(gfx::rgba(gfx::getr(skin_["timelineInk"]),gfx::getg(skin_["timelineInk"]),gfx::getb(skin_["timelineInk"]),184),gfx::Point(rc.x+2,rc.y2()-3),gfx::Point(rc.x2()-3,rc.y+2));}}

      g.restoreClip();

    }

    // Adjacent canonical linked slots reuse the user's original ball as a

    // 3/1/3 horizontal nine-slice. Only visible content receives a marker.
    // Thumbnail and hidden timelines never draw these dots. Avoid resolving
    // every visible linked surface when the entire pass has no output.
    if((!timelineHidden_ && !timelineThumbnailSize()) ||
       (smoke_ && _wgetenv(L"MOONSPRITE_LINK_PASS_REFERENCE"))) {

      g.saveClip();g.clipRect(gfx::Rect(frameMaterial).offset(-bounds().origin()));

      {UiPaintScale scale(g,gfx::Point(-currentView().frameRemainder,-currentView().layerRemainder));const auto l=columnLayout(uiLogical(bounds()),2);

      const int columns=timelineColumns(l);

      // One immutable row view per composition, shared by all visible runs.
      const TimelineRows visual(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_);
      const int rows=std::min(timelineCapacity(l),visual.size()-currentView().layers);

      const auto& frames=currentDocument().timeline().state().frames;

      const int visible=std::min(columns,int(frames.size())-currentView().frames);

      for(int row=0;!timelineHidden_&&row<rows;++row) {
        if(visual.mask(row+currentView().layers)){
          // deriveTimelineLinks: only mask roots link mask slots. Never borrow
          // the owner's cel links. Contiguous masks form square blocks; gaps
          // retain individual slots joined by a thin connector.
          std::map<std::string,std::vector<int>> groups;
          const auto owner=visual.owner(row+currentView().layers);
          for(int col=0;col<visible;++col)if(const auto* m=timeline::resolvedMask(currentDocument().timeline().state(),owner,frames[currentView().frames+col].id))groups[m->id].push_back(col);
          const int mx=l.workX+5+timelineLabelWidth()+(timelineFrameWidth()-7)/2+1;
          const int my=l.layerTop+timelineRowsOffset()+row*timelineRowHeight()+1+(timelineRowHeight()-7)/2;
          for(const auto& entry:groups){const auto& linked=entry.second;if(linked.size()<2)continue;
            for(std::size_t n=1;n<linked.size();++n){const int first=linked[n-1],last=linked[n];


              const gfx::Rect connector(mx+first*timelineFrameWidth()+6,my+(last-first==1?0:2),(last-first)*timelineFrameWidth()-5,last-first==1?7:3);
              if(last-first==1)skin_.draw(g,"timeline.linked-dot",{mx+first*timelineFrameWidth(),my,7+(last-first)*timelineFrameWidth(),7});
              else {g.fillRect(skin_["timelineInk"],connector);g.drawRect(skin_["timelineGrid"],connector);}
            }
          }
          continue;
        }
        const auto* visualLayer=visual.layer(row+currentView().layers);if(!visualLayer)continue;
        const auto& layer=*visualLayer;
        for(int col=0;col<visible;) {

        const auto* left=currentDocument().timeline().findCel(layer.id,frames[currentView().frames+col].id);

        if(!left){++col;continue;}
        const auto a=currentDocument().timeline().resolveSurface(left->id);

        const int first=col++;

        if(!a.source || !celHasContent(left))continue;

        while(col<visible) {

          const auto* next=currentDocument().timeline().findCel(layer.id,frames[currentView().frames+col].id);

          if(!next)break;
          const auto b=currentDocument().timeline().resolveSurface(next->id);

          if(!b.source || a.source->id!=b.source->id)break;

          ++col;

        }

        // Match TimelineButton dots: center inside the cell after its top grid border.
        // Draw each complete run once: overlapping pairwise rounded caps

        // would leave dark seams inside runs of three or more cels.

        if(!timelineThumbnailSize() && col-first>1)skin_.draw(g,"timeline.linked-dot",gfx::Rect(l.workX+5+timelineLabelWidth()+(timelineFrameWidth()-7)/2+1+first*timelineFrameWidth(),l.layerTop+timelineRowsOffset()+row*timelineRowHeight()+1+(timelineRowHeight()-7)/2,7+(col-first-1)*timelineFrameWidth(),7));

        }
      }

    }

      }g.restoreClip();

    {UiPaintScale scale(g);

    if(timelineGesture_.kind && timelineGesture_.canMove && timelineGesture_.moved && timelineGesture_.kind!=3&&timelineGesture_.kind!=4){const auto l=columnLayout(uiLogical(bounds()),2);const auto& d=timelineGesture_;if(d.kind==1){const int row=d.targetRow-currentView().layers+(d.after?1:0);skin_.drawSelectionBorder(g,uiPhysical(gfx::Rect(l.workX+41,l.layerTop+timelineRowsOffset()+row*timelineRowHeight(),timelineLabelWidth()-36+std::min(timelineColumns(l),int(currentDocument().timeline().state().frames.size())-currentView().frames)*timelineFrameWidth()+1,1)),false);}else{const int col=d.targetColumn-currentView().frames+(d.after?1:0);skin_.drawSelectionBorder(g,uiPhysical(gfx::Rect(l.workX+5+timelineLabelWidth()+col*timelineFrameWidth(),l.layerTop+timelineHeaderOffset(),1,std::min(timelineCapacity(l),TimelineRows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_).size()-currentView().layers)*timelineRowHeight()+timelineHeaderHeight()+1)),false);}}

    }

    if(gifDropTargetIndex_){const auto grid=timelineFrameViewport(true)|timelineFrameViewport();g.saveClip();g.clipRect(gfx::Rect(grid).offset(-bounds().origin()));const int x=grid.x+(*gifDropTargetIndex_-currentView().frames)*timelineFrameWidth()*uiScale-currentView().frameRemainder-uiScale;g.fillRect(skin_["accent"],gfx::Rect(x-bounds().x,grid.y-bounds().y,2*uiScale,grid.h));g.restoreClip();}

    for(const auto& outline:timelineOutlines()) {

      // 3px skin frame: outer black, white, inner black. The inner black

      // coincides with the existing 1px grid border; the other two extend out.

      auto outlineClip=outline.clip;outlineClip.offset(-bounds().origin());g.saveClip();g.clipRect(outlineClip);{UiPaintScale scale(g);skin_.drawSelectionBorder(g,uiPhysical(outline.border).offset(outline.offset),outline.hover);}g.restoreClip();

    }

    }g.restoreClip();

  }

void Editor::paintTimelineCached(ui::Graphics& g,const Layout& ll,gfx::Rect area) {
    if(ui_motion::EmbeddedEntranceLayer::partitionColumns(*this,g,[this,&ll,area](ui::Graphics& target){paintTimelineCached(target,ll,area);},false))return;
    // Scrolled edge widgets may extend into the surrounding panel frame.
    // Fill only that overhang, then reuse the single timeline composition.
    if(!area.contains(g.getClipBounds())){
      gfx::Region outside(g.getClipBounds());outside-=gfx::Region(area);
      g.saveClip();g.clipRegion(outside);paintPanelBackdrops(g,true);g.restoreClip();
    }

    if(!timelinePaintCache_ || timelinePaintCacheBounds_!=area){

      timelinePaintCache_=os::instance()->makeRgbaSurface(area.w,area.h);timelinePaintCacheBounds_=area;timelinePaintCacheValid_=false;

    }

    if(!timelinePaintCacheValid_){
      {ui::Graphics backing(timelinePaintCache_);backing.fillRect(skin_["panel"],{0,0,area.w,area.h});}

      ui::Graphics cache(nullptr,timelinePaintCache_,-area.x,-area.y);cache.clipRect(area);

      {UiPaintScale scale(cache);cache.fillRect(skin_["background"],uiLogical(clientBounds()));paintWorkLayer(cache,uiLogical(clientBounds()));paintTimelineBackground(cache,ll);}

      paintTimelineGrid(cache);timelinePaintCacheValid_=true;++timelineCachePaints_;

    }

    g.saveClip();clipColumn(g,2,true);ui::Paint copy;copy.blendMode(os::BlendMode::Src);

    g.drawSurface(timelinePaintCache_.get(),{0,0,area.w,area.h},area,os::Sampling(),&copy);g.restoreClip();

  }

void Editor::paintTimelineBackground(ui::Graphics& g,const Layout& ll) {

      g.saveClip();clipColumn(g,2,true);const gfx::Rect outer=docking_.custom?columnFrame(2):gfx::Rect(ll.workX,ll.layerTop,ll.workW,ll.bottom-ll.layerTop);

      if(columnFloating(2))FloatingColumnChrome::paint(skin_,g,outer);else if(!skin_.draw(g,"timeline.frame",outer)){g.fillRect(skin_["panel"],outer);g.drawRect(skin_["timelineGrid"],outer);

      g.drawRect(skin_["timelineEdge"],gfx::Rect(outer.x+1,outer.y+1,outer.w-2,outer.h-2));g.drawRect(skin_["timelineGrid"],gfx::Rect(outer.x+2,outer.y+2,outer.w-4,outer.h-4));}

      const int x=ll.workX+5,y=ll.layerTop+timelineHeaderOffset(),gx=x+timelineLabelWidth();

      if(!skin_.draw(g,"timeline.grid",gfx::Rect(ll.workX+5,y,ll.workW-9,ll.bottom-y-5))){g.fillRect(skin_["timelineBackground"],gfx::Rect(ll.workX+5,y,ll.workW-9,ll.bottom-y-5));

      g.drawRect(skin_["timelineGrid"],gfx::Rect(ll.workX+5,y,ll.workW-9,ll.bottom-y-5));}

      if(timelineHidden_){g.restoreClip();return;}
      // Complete user-supplied cell frames overlap one base pixel. Actual

      // row/header widgets paint the rest; no independent grid extensions.

      // Only the label header and paired-bar corner need scroll metrics.
      // Bound both possible corner positions (with/without either 6px bar)
      // before building TimelineRows for unrelated child background damage.
      const int rowTop=ll.layerTop+timelineRowsOffset();
      const int minRight=x+std::max(1,ll.workW-16),maxRight=x+std::max(1,ll.workW-10);
      const int minBottom=rowTop+std::max(1,ll.bottom-rowTop-12),maxBottom=rowTop+std::max(1,ll.bottom-rowTop-6);
      const gfx::Rect headerDamage(x,y,std::max(36,timelineLabelWidth())+1,timelineHeaderHeight()+1);
      const gfx::Rect cornerDamage(minRight,minBottom,maxRight-minRight+7,maxBottom-minBottom+7);
      const auto damage=g.getClipBounds();
      if(!uiPhysical(headerDamage).intersects(damage) && !uiPhysical(cornerDamage).intersects(damage) && !(smoke_ && _wgetenv(L"MOONSPRITE_BACKGROUND_DAMAGE_REFERENCE"))){g.restoreClip();return;}
      const auto metrics=timelineScrollMetrics(ll);
      g.saveClip();g.clipRect(gfx::Rect(x,y,metrics.viewportWidth/uiScale,timelineHeaderHeight()+metrics.height/uiScale));

      for(int offset:{0,12,24,36}){

        const int width=offset==36?timelineLabelWidth()-36:12;const gfx::Rect header(x+offset,y,width,timelineHeaderHeight());

        skin_.draw(g,"timeline.row",header);

        skin_.draw(g,"timeline.cell",gfx::Rect(header.x,header.y,header.w+1,header.h+1));

      }

      for(int i=0;i<3;++i)toolIcons_.draw(g,std::string(i==0?"eye":i==1?"lock":"animation-auto-link-off")+"-disabled",gfx::Rect(x+i*12+1,y+1,11,11),true);g.restoreClip();

      if(metrics.horizontal && metrics.vertical){
        const auto row=toDisplay(gfx::Rect(ll.workX+5,ll.layerTop+timelineRowsOffset(),metrics.viewportWidth/uiScale,metrics.height/uiScale));
        if(smoke_ && _wgetenv(L"MOONSPRITE_BACKGROUND_METRICS_REFERENCE") && row!=timelineRowViewport())throw std::runtime_error("Timeline background metrics differ from live viewport");
        paintScrollbarCorner(g,row);
      }

      g.restoreClip();

  }


bool Editor::processTimelineInput(ui::Message* msg){
    if(integratedFreeTileInstances())return processPanelGesture(msg);
    if(processLayerLabelResize(msg))return true;
    if(processGroupExpandGesture(msg))return true;

    // Capture routes a second frame-header click to Editor rather than its button.

    if(pending_==Pending::None && columnShown(2) && msg->type()==ui::kDoubleClickMessage && static_cast<ui::MouseMessage*>(msg)->left()){const auto point=static_cast<ui::MouseMessage*>(msg)->position();for(std::size_t col=0;col<frameHeaders_.size();++col)if(frameHeaders_[col]->timelineVisible && frameHeaders_[col]->bounds().contains(point)){openFramePropertiesFor(currentView().frames+col);return true;}}

    if(pending_==Pending::None && columnShown(2) && msg->type()==ui::kDoubleClickMessage && static_cast<ui::MouseMessage*>(msg)->left()){const auto point=static_cast<ui::MouseMessage*>(msg)->position();for(auto icon:layerContentIcons_)if(icon->timelineVisible&&icon->bounds().contains(point)&&timelineRowViewport().contains(point))return true;for(std::size_t row=0;row<layerRows_.size();++row)if(layerRows_[row]->timelineVisible && layerRows_[row]->bounds().contains(point)){TimelineRows rows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_);if(!rows.mask(currentView().layers+int(row)))openLayerPropertiesFor(currentView().layers+row);return true;}}

    if(msg->type()==ui::kFocusLeaveMessage)stopCelNavigation();

    if(msg->type()==ui::kKeyUpMessage)releaseCelNavigation(static_cast<ui::KeyMessage*>(msg)->scancode());

    if(processLockGesture(msg))return true;

    if(processVisibilityGesture(msg))return true;

    if(processAutoLinkGesture(msg))return true;

    if(processLoopTrack(msg))return true;

    if(processPanelGesture(msg))return true;

    if(timelineGesture_.kind && !timelineGesture_.starting){

      if(msg->type()==ui::kKeyDownMessage || msg->type()==ui::kKeyUpMessage){timelineGesture_.copy=static_cast<ui::KeyMessage*>(msg)->altPressed() && !timelineGesture_.right;}

      if(!hasCapture() && (msg->type()==ui::kMouseMoveMessage || msg->type()==ui::kMouseUpMessage || msg->type()==ui::kKeyDownMessage))finishTimelineGesture(true);

      else if(msg->type()==ui::kKeyDownMessage && static_cast<ui::KeyMessage*>(msg)->scancode()==ui::kKeyEsc){finishTimelineGesture(true);return true;}

      else if(msg->type()==ui::kKeyDownMessage || msg->type()==ui::kKeyUpMessage){invalidateTimelineGrid();return true;}

      else if(msg->type()==ui::kMouseMoveMessage){const auto mouse=static_cast<ui::MouseMessage*>(msg);updateTimelineGesture(mouse->position(),mouse->altPressed());return true;}

      else if(msg->type()==ui::kMouseUpMessage){const auto mouse=static_cast<ui::MouseMessage*>(msg);if((timelineGesture_.right && mouse->right()) || (!timelineGesture_.right && mouse->left())){updateTimelineGesture(mouse->position(),mouse->altPressed());finishTimelineGesture();}return true;}

    }

    if(msg->type()==ui::kMouseDownMessage && beginTimelineOutline(*static_cast<ui::MouseMessage*>(msg)))return true;

    if(!advancedActive() && msg->type()==ui::kMouseDownMessage && clearTimelineSelectionFromBlank(*static_cast<ui::MouseMessage*>(msg)))return true;

    return false;
}
}

namespace moon::editor {
void Editor::selectTimelineSlot(int row,int column,int mode,const std::vector<TimelineSlot>& replacement){if(selectMaskTimelineRow(row,column,mode))return;currentView().maskSlots.clear();currentDocument().exitAttachedMask();
 TimelineRows rows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_);const auto target=rows.slot(row,column);if(!target)return;
 std::vector<TimelineSlot> slots=currentView().virtualSlots;for(const auto& id:currentDocument().timelineSelection().cels)if(const auto* c=currentDocument().timeline().findCelById(id))slots.push_back({c->layerId,c->frameId});
 if(!replacement.empty())slots=replacement;else if(mode==2){auto anchor=currentView().virtualAnchor;if(!anchor&&!currentDocument().timelineSelection().celAnchor.empty())if(const auto* c=currentDocument().timeline().findCelById(currentDocument().timelineSelection().celAnchor))anchor=TimelineSlot{c->layerId,c->frameId};const int ar=anchor?rows.index(anchor->rowId):-1,ac=anchor?rows.frameIndex(anchor->frameId):-1;slots=ar<0||ac<0?std::vector<TimelineSlot>{*target}:rows.rectangle(ar,ac,row,column);}else if(mode==1){auto at=std::find(slots.begin(),slots.end(),*target);if(at==slots.end())slots.push_back(*target);else slots.erase(at);}else slots={*target};
 currentView().virtualSlots.clear();std::vector<std::string> real;for(const auto& slot:slots){int r=rows.index(slot.rowId),c=rows.frameIndex(slot.frameId);if(const auto* cel=rows.cel(r,c)){if(std::find(real.begin(),real.end(),cel->id)==real.end())real.push_back(cel->id);}else if(rows.group(r)&&c>=0&&std::find(currentView().virtualSlots.begin(),currentView().virtualSlots.end(),slot)==currentView().virtualSlots.end())currentView().virtualSlots.push_back(slot);}
 if(!real.empty()){const auto* focus=rows.cel(row,column);currentDocument().selectTimelineCel(focus&&std::find(real.begin(),real.end(),focus->id)!=real.end()?focus->id:real.back(),0,real);}else currentDocument().restoreTimelineSelection({},{});
 if(rows.group(row)){currentDocument().selectTimelineRow(*rows.at(row));auto formal=currentDocument().timelineSelection();formal.cels=real;formal.celAnchor=real.empty()?std::string{}:real.back();currentDocument().restoreTimelineSelection(std::move(formal),{});currentDocument().selectFrame(target->frameId);}
 if(mode!=2)currentView().virtualAnchor=target;currentView().frameSelection=false;timelineSelectionIdentity_=currentDocument().identity();currentView().guides=true;currentPlayback().playing=false;currentPlayback().loop={};
}
}
namespace moon::editor {
gfx::Rect Editor::groupExpandBounds(int row)const{TimelineRows rows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_);const auto* node=rows.at(row);const int slot=row-currentView().layers;if(!node||node->kind!=LayerPanelKind::Group||slot<0||slot>=int(layerRows_.size())||!layerRows_[slot]->timelineVisible)return {};return layerAutoLinks_[slot]->bounds()&timelineRowViewport();}
bool Editor::processGroupExpandGesture(ui::Message* msg){
 auto finish=[&]{groupExpandGesture_.reset();if(hasCapture())releaseMouse();};if(groupExpandIdentity_!=currentDocument().identity()){if(groupExpandGesture_)finish();groupExpandSolo_.clear();groupExpandSoloOriginals_.clear();groupExpandIdentity_=currentDocument().identity();}
 if(groupExpandGesture_&&(!hasCapture()||msg->type()==ui::kFocusLeaveMessage)){finish();return false;}if(groupExpandGesture_&&msg->type()==ui::kMouseUpMessage){finish();return true;}
 if(msg->type()!=ui::kMouseDownMessage&&msg->type()!=ui::kMouseMoveMessage)return false;auto m=static_cast<ui::MouseMessage*>(msg);if(groupExpandGesture_&&!m->left()){finish();return true;}if(!m->left()||pending_!=Pending::None||homeOpen_||!documentOpen_||!columnShown(2))return false;if(!groupExpandGesture_){const int floating=topFloatingColumnAt(m->position());if((floating>=0&&floating!=2)||timelineBorderHit(m->position()))return false;}TimelineRows rows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_);std::string hit;for(int row=0;row<rows.size();++row)if(!rows.mask(row)&&groupExpandBounds(row).contains(m->position())){hit=rows.at(row)->id;break;}if(hit.empty())return bool(groupExpandGesture_);
 auto expanded=[&](const std::string& id){return std::find(currentDocument().collapsedGroupIds().begin(),currentDocument().collapsedGroupIds().end(),id)==currentDocument().collapsedGroupIds().end();};auto apply=[&](const std::string& id,bool value){if(currentDocument().findGroup(id)&&expanded(id)!=value)currentDocument().toggleGroupCollapsed(id);};std::vector<std::string> ids;for(int row=0;row<rows.size();++row)if(rows.group(row))ids.push_back(rows.at(row)->id);
 if(msg->type()==ui::kMouseDownMessage){if(groupExpandGesture_)finish();const bool value=!expanded(hit);auto modifiers=ids;const auto selectedCount=currentDocument().selectedGroupIds().size()+currentDocument().timelineSelection().layers.size();if(selectedCount>1)modifiers.erase(std::remove_if(modifiers.begin(),modifiers.end(),[&](const auto& id){return std::find(currentDocument().selectedGroupIds().begin(),currentDocument().selectedGroupIds().end(),id)==currentDocument().selectedGroupIds().end();}),modifiers.end());if(m->altPressed()){for(const auto& item:groupExpandSoloOriginals_)apply(item.first,item.second);if(groupExpandSolo_==hit){groupExpandSolo_.clear();groupExpandSoloOriginals_.clear();}else{groupExpandSoloOriginals_.clear();for(const auto& id:modifiers)groupExpandSoloOriginals_[id]=expanded(id);for(const auto& id:modifiers)apply(id,id==hit);groupExpandSolo_=hit;}refresh();return true;}if(m->ctrlPressed()){for(const auto& id:modifiers)apply(id,value);refresh();return true;}groupExpandGesture_=GroupExpandGesture{hit,value,{}};requestFocus();manager()->setCapture(this,true);}
 if(groupExpandGesture_){auto& d=*groupExpandGesture_;auto a=std::find(ids.begin(),ids.end(),d.start),b=std::find(ids.begin(),ids.end(),hit);if(a!=ids.end()&&b!=ids.end()){auto first=std::min(a,b),last=std::max(a,b);for(auto it=first;it<=last;++it)d.originals.emplace(*it,expanded(*it));for(const auto& item:d.originals){auto p=std::find(ids.begin(),ids.end(),item.first);apply(item.first,p!=ids.end()&&p>=first&&p<=last?d.value:item.second);}}refresh();return true;}return false;
}
}
