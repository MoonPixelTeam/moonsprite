#include "timeline_gif_placement.h"
#include "attached_mask_lookup.h"
#include "native_selection_interaction.h"
#include "timeline_emphasis.h"
#include "editor_theme.h"
#include "loop_dialog_language.h"
#include "editor.h"
#include "dialog_background.h"
#include "native_ui_motion_layers.h"
#include "cel_thumbnail.h"
#include "ui/system.h"
#include "animation_crossfade_dialog.h"
#include "cel_properties_dialog.h"
#include "preview_panel.h"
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
#include "native_pointer_frame.h"
#include "system_string_compare.h"
#include "free_tile_instances_panel.h"
#include "raster_geometry.h"
#include "raster_color_context.h"
#include "lua_script_result.h"
#include <set>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

namespace moon::editor {
namespace {
void paintFrameInsertion(ui::Widget& owner,const Skin& skin,ui::Graphics& g,int px,int top,int bottom){
 struct FrameInsertMaterial final:ui::Property{os::SurfaceRef down,up;FrameInsertMaterial():ui::Property("moonsprite.frame-insert-material"){} };
        auto material=std::dynamic_pointer_cast<FrameInsertMaterial>(owner.getProperty("moonsprite.frame-insert-material"));if(!material){material=std::make_shared<FrameInsertMaterial>();const auto& source=skin.assets.patches.at("timeline.insert-left").bitmap;material->down=os::instance()->makeRgbaSurface(7,5);material->up=os::instance()->makeRgbaSurface(7,5);{os::SurfaceLock a(material->down.get()),b(material->up.get());for(int y=0;y<7;++y)for(int x=0;x<5;++x){const auto c=source->pixels[y*5+x];const auto color=gfx::rgba(c&255,(c>>8)&255,(c>>16)&255,c>>24);material->down->putPixel(color,6-y,x);material->up->putPixel(color,y,4-x);}}owner.setProperty(material);}
        ui::Paint paint;paint.blendMode(os::BlendMode::SrcOver);g.drawSurface(material->down.get(),{0,0,7,5},{px-6,top-8,14,10},os::Sampling(),&paint);g.drawSurface(material->up.get(),{0,0,7,5},{px-6,bottom,14,10},os::Sampling(),&paint);
}
void paintLayerInsertion(ui::Widget& owner,const Skin& skin,ui::Graphics& g,int left,int right,int y){
        // User correction: insertion cue moved up one physical pixel.
        // User-requested fixed2x nearest scaling of the supplied5x7 markers.
        // End markers only: no horizontal connector.
        struct InsertionMaterial final:ui::Property {std::map<std::string,std::pair<std::shared_ptr<const SkinBitmap>,os::SurfaceRef>> images;InsertionMaterial():ui::Property("moonsprite.layer-insertion-material"){} };
        auto cache=std::dynamic_pointer_cast<InsertionMaterial>(owner.getProperty("moonsprite.layer-insertion-material"));if(!cache){cache=std::make_shared<InsertionMaterial>();owner.setProperty(cache);}
        for(const auto& item:std::array<std::pair<const char*,int>,2>{{{"timeline.insert-left",left-8},{"timeline.insert-right",right}}}){
          const auto source=skin.assets.patches.find(item.first);if(source==skin.assets.patches.end())continue;
          auto& image=cache->images[item.first];if(image.first!=source->second.bitmap){image.first=source->second.bitmap;image.second=os::instance()->makeRgbaSurface(5,7);os::SurfaceLock lock(image.second.get());for(int yy=0;yy<7;++yy)for(int xx=0;xx<5;++xx){const auto c=image.first->pixels[yy*5+xx];image.second->putPixel(gfx::rgba(c&255,(c>>8)&255,(c>>16)&255,c>>24),xx,yy);}}
          ui::Paint paint;paint.blendMode(os::BlendMode::SrcOver);
          g.drawSurface(image.second.get(),{0,0,5,7},{item.second,y-6,10,14},os::Sampling(),&paint);
        }
}
// The visual slots include translated drag destinations and selected empty cells.
class MaskVisualSelection {
public:
 explicit MaskVisualSelection(const std::vector<Document::MaskSlotKey>& slots) {
  for(const auto& [owner,frame]:slots){
   framesByOwner_[owner].insert(frame);
   columns.insert(frame);
  }
 }

 bool contains(std::string_view owner,std::string_view frame) const {
  const auto row=framesByOwner_.find(owner);
  return row!=framesByOwner_.end()&&row->second.count(frame)!=0;
 }

 std::unordered_set<std::string_view> columns;

private:
 std::unordered_map<std::string_view,std::unordered_set<std::string_view>> framesByOwner_;
};

constexpr int timelinePanelInset=3;
constexpr int loopLaneHeight=14,loopToolbarTop=20;
struct TimelineCellMaterial final : ui::Property {
 static constexpr const char* key="moonsprite.timeline-cell-material";
 explicit TimelineCellMaterial(gfx::Rect bounds):ui::Property(key),bounds(bounds){}
 gfx::Rect bounds;
};

gfx::Rect timelineCellMaterialBounds(const TimelineButton& button){
 const auto material=std::static_pointer_cast<TimelineCellMaterial>(button.getProperty(TimelineCellMaterial::key));
 return material?material->bounds:button.bounds();
}

void placeTimelineCell(TimelineButton& cell,gfx::Rect material,const gfx::Rect& panel){
 const auto hit=material&panel;
 if(hit==material){
  if(cell.hasProperty(TimelineCellMaterial::key))cell.removeProperty(TimelineCellMaterial::key);
 }else if(auto prior=std::static_pointer_cast<TimelineCellMaterial>(cell.getProperty(TimelineCellMaterial::key))){
  prior->bounds=material;
 }else cell.setProperty(std::make_shared<TimelineCellMaterial>(material));
 if(cell.bounds()!=hit)cell.setBounds(hit);
}

struct LoopTrackLayoutCache final : ui::Property {
 static constexpr const char* key="moonsprite.loop-track-layout";
 LoopTrackLayoutCache():ui::Property(key){}

 const timeline::LoopSectionLayout& get(const Document& doc){
  if(identity!=doc.identity() || revision!=doc.revision()){
   layout=timeline::layoutLoopSections(doc.timeline().state(),std::nullopt,systemStringLess);
   identity=doc.identity();
   revision=doc.revision();
  }
  return layout;
 }

 std::optional<std::uint64_t> identity;
 std::uint64_t revision=0;
 timeline::LoopSectionLayout layout;
};

struct TimelineRowCountCache final : ui::Property {
 static constexpr const char* key="moonsprite.timeline-row-count";
 TimelineRowCountCache():ui::Property(key){}

 int get(const Document& doc,bool includeMasks){
  if(!count||identity!=doc.identity()||revision!=doc.revision()||maskRows!=includeMasks||
     collapsed!=doc.collapsedGroupIds()){
   set(doc,includeMasks,TimelineRows(doc.timeline(),doc.collapsedGroupIds(),includeMasks).size());
  }
  return *count;
 }
 void set(const Document& doc,bool includeMasks,int rows){
  collapsed=doc.collapsedGroupIds();
  identity=doc.identity();revision=doc.revision();maskRows=includeMasks;count=rows;
 }

 std::optional<int> count;
 std::uint64_t identity=0,revision=0;
 bool maskRows=false;
 std::vector<std::string> collapsed;
};

struct LoopTrackGeometry {gfx::Rect bracket,label,leftEdge,rightEdge;};
LoopTrackGeometry loopGeometry(gfx::Rect box,const PixelFont& font,const std::u32string& name){
 CompactUiTextScope compact(true);
 const int inset=0;const int width=std::min(std::max(0,box.w-8*uiScale),font.inkBounds(name).w*uiScale);
 const gfx::Rect bracket(box.x+inset,box.y+5*uiScale,std::max(0,box.w-2*inset),std::max(0,box.h-5*uiScale));
 const gfx::Rect label(box.x+(box.w-width)/2,box.y,width,8*uiScale);
 const int tolerance=3*uiScale;
 return {bracket,label,{bracket.x-tolerance,bracket.y,2*tolerance+uiScale,bracket.h},{bracket.x2()-tolerance-uiScale,bracket.y,2*tolerance+uiScale,bracket.h}};
}


// useLayerContextActions: Alt+left on the effect indicator copies after a
// four-device-pixel drag; release outside a different owner or Escape cancels.
class LayerStyleTransferButton:public TimelineButton{
 bool dragging_=false,moved_=false;gfx::Point start_;
public:
 using TimelineButton::TimelineButton;
 std::function<bool(gfx::Point,int)> transfer;
 bool onProcessMessage(ui::Message* msg)override{
  if(dragging_&&(!hasCapture()||msg->type()==ui::kFocusLeaveMessage||(msg->type()==ui::kKeyDownMessage&&static_cast<ui::KeyMessage*>(msg)->scancode()==ui::kKeyEsc))){dragging_=false;if(hasCapture())releaseMouse();if(transfer)transfer(start_,3);return true;}
  if(msg->type()==ui::kMouseDownMessage&&icon=="layerStyle"&&isEnabled()){auto m=static_cast<ui::MouseMessage*>(msg);if(m->left()&&m->altPressed()&&(!paletteViewport||paletteViewport().contains(m->position()))){start_=m->position();moved_=false;if(transfer&&transfer(start_,0)){dragging_=true;captureMouse();}return true;}}
  if(dragging_&&msg->type()==ui::kSetCursorMessage){ui::set_mouse_cursor(ui::kArrowCursor);return true;}
  if(dragging_&&(msg->type()==ui::kMouseMoveMessage||msg->type()==ui::kMouseUpMessage)){const auto p=static_cast<ui::MouseMessage*>(msg)->position();moved_=moved_||std::hypot(double(p.x-start_.x),double(p.y-start_.y))>=4;if(msg->type()==ui::kMouseUpMessage){dragging_=false;releaseMouse();if(transfer)transfer(p,moved_?2:3);if(!moved_)Click();}else if(moved_&&transfer)transfer(p,1);return true;}
  return TimelineButton::onProcessMessage(msg);
 }
};
class LayerStyleDragGhost final:public ui::Widget{
 const PixelFont& font_;const Skin& skin_;const Skin& icons_;
public:LayerStyleDragGhost(const PixelFont& font,const Skin& skin,const Skin& icons):ui::Widget(ui::kGenericWidget),font_(font),skin_(skin),icons_(icons){setId("layer-style-drag-ghost");setTransparent(true);setVisible(false);}
 gfx::Size preferredSize()const{return {(font_.measure(U"复制图层样式")+29)*uiScale,20*uiScale};}
 void onPaint(ui::PaintEvent& event)override{const auto size=preferredSize();auto material=os::instance()->makeRgbaSurface(size.w,size.h);material->clear();{ui::Graphics g(material);UiPaintScale scale(g);gfx::Rect r{0,0,size.w/uiScale,20};g.fillRect(skin_["panel"],r);g.drawRect(skin_["border"],r);icons_.draw(g,"layerStyle",{5,4,11,11},true);font_.draw(g,U"复制图层样式",20,DialogLayout::centeredInkY(font_,U"复制图层样式",0,20),skin_["text"]);}ui::Paint paint;paint.skPaint().setAlpha(184);event.graphics()->drawSurface(material.get(),{0,0,size.w,size.h},clientBounds(),os::Sampling(),&paint);}
};
struct LayerStyleTransferState{std::uint64_t identity=0;std::string source,target;TimelineButton* highlight=nullptr;bool oldActive=false;LayerStyleDragGhost* ghost=nullptr;};
}


std::vector<std::string> Editor::autoLinkVisibleTargets()const{return TimelineRows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_).ids(true);}

std::vector<std::string> Editor::autoLinkModifierTargets()const{auto ids=currentDocument().timelineSelection().layers;ids.erase(std::remove_if(ids.begin(),ids.end(),[this](const auto& id){return std::none_of(currentDocument().timeline().state().layers.begin(),currentDocument().timeline().state().layers.end(),[&](const auto& layer){return layer.id==id;});}),ids.end());return ids.size()>1?ids:autoLinkVisibleTargets();}

bool Editor::autoLinkValue(const std::string& id)const{const auto& layers=currentDocument().timeline().state().layers;const auto it=std::find_if(layers.begin(),layers.end(),[&](const auto& layer){return layer.id==id;});return it!=layers.end() && it->autoLinkAnimationCels;}

void Editor::finishAutoLinkGesture(){if(!autoLinkGesture_)return;autoLinkGesture_.reset();if(autoLinkGestureIdentity_==currentDocument().identity())currentDocument().commitAutoLinkGesture();if(hasCapture()){releaseMouse();manager()->_updateMouseWidgets();}refresh();}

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

    if(activate){const int mode=key->shiftPressed()?2:key->ctrlPressed()?1:0;const auto& state=currentDocument().timeline().state();if(header>=0){currentDocument().selectFrameHeader(state.frames.at(currentView().frames+header).id,mode,currentPlayback().playing);markFrameSelection();}else{const int cols=timelineColumns(columnLayout(uiLogical(clientBounds()),2));selectTimelineSlot(currentView().layers+slot/cols,currentView().frames+slot%cols,mode);currentView().frameSelection=false;timelineSelectionIdentity_=currentDocument().identity();currentView().guides=true;currentPlayback().playing=false;currentPlayback().loop={};}refresh(std::getenv("MOONSPRITE_TIMELINE_REFRESH_REFERENCE")?RefreshScope::All:static_cast<RefreshScope>(unsigned(RefreshScope::Canvas)|unsigned(RefreshScope::Timeline)|unsigned(RefreshScope::Tools)|unsigned(RefreshScope::Commands)));focus->requestFocus();}return true;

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

void Editor::finishVisibilityGesture(){if(!visibilityGesture_)return;visibilityGesture_.reset();if(visibilityGestureIdentity_==currentDocument().identity())currentDocument().commitVisibilityGesture();if(hasCapture()){releaseMouse();manager()->_updateMouseWidgets();}refresh();}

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

void Editor::finishLockGesture(){if(!lockGesture_)return;lockGesture_.reset();if(lockGestureIdentity_==currentDocument().identity())currentDocument().commitLockGesture();if(hasCapture()){releaseMouse();manager()->_updateMouseWidgets();}refresh();}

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

    const auto l=columnLayout(uiLogical(clientBounds()),2);if(timelineHidden_)return std::max(1,l.workW-2*timelinePanelInset);int value=layerLabelWidth_.logical();

    const auto dock=docking_.groups[docking_.groupOf(2)].dock;

    if(docking_.custom && (dock==panels::Dock::Left || dock==panels::Dock::Right))value=std::min(value,std::max(40,l.workW-34));

    // Layout must not depend on child visibility: laf temporarily hides

    // widgets while painting their parent's background (Widget::paintEvent).

    constexpr int toolbarExtent=5+4*14+15+uiGap+2*14+15;

    return std::max(value,toolbarExtent);

  }

void Editor::setLayerLabelWidth(double physical){layerLabelWidth_.set(physical);if(!smoke_ && layerLabelReadable_)try{const auto path=palettePreferencePath().parent_path()/"layer-label-width.txt";std::filesystem::create_directories(path.parent_path());const auto value=std::to_string(layerLabelWidth_.physical);writeExportBytesAtomic(path,{value.begin(),value.end()});}catch(const std::exception& e){status_=U"图层列宽保存失败："+unicodeText(e.what());}layoutLayers();invalidateTimelineGrid();}

gfx::Rect Editor::layerLabelSeparatorBounds()const{const auto l=columnLayout(uiLogical(clientBounds()),2);const auto row=timelineRowViewport();return toDisplay(gfx::Rect(l.workX+timelinePanelInset+timelineLabelWidth()-2,l.layerTop+timelineHeaderOffset(),4,timelineHeaderHeight()+row.h/uiScale)) & toDisplay(gfx::Rect(l.workX+timelinePanelInset,l.layerTop+timelineHeaderOffset(),std::max(0,l.workW-2*timelinePanelInset),timelineHeaderHeight()+row.h/uiScale));}

bool Editor::layerLabelHit(gfx::Point at)const{return layerLabelSeparator_&&layerLabelSeparator_->bounds().contains(at)&& !integratedFreeTileInstances() && documentOpen_ && !homeOpen_ && pending_==Pending::None && columnShown(2) && (topFloatingColumnAt(at)<0 || topFloatingColumnAt(at)==2) && layerLabelSeparatorBounds().contains(at) && !timelineBorderHit(at);}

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


    popup->setDisplay(display(),false);popup->setQuickGeometry(layerQuickDialogGeometry_);gfx::Rect r;try{if(!smoke_){std::ifstream in(palettePreferencePath().parent_path()/"layer-settings-layout-v18.txt");int x,y,w,h;if(in>>x>>y>>w>>h)r={x,y,std::clamp(w,220*uiScale,640*uiScale),std::clamp(h,227*uiScale,760*uiScale)};}}catch(const std::exception&){popup->setError(animationText(*this,"native.layerSettings.layoutRead"));}const auto minimum=popup->minimumDialogSize(r.w);if(r.isEmpty())r={bounds().center().x-minimum.w/2,bounds().center().y-minimum.h/2,minimum.w,minimum.h};r.w=std::max(r.w,minimum.w);r.h=std::max(r.h,minimum.h);popup->setBounds(r);

    ui::Timer timer(50,popup.get());if(verify){timer.Tick.connect([&]{timer.stop();popup->smoke();popup->closeWindow(nullptr);});timer.start();}

    popup->openWindowInForeground();layerQuickDialogGeometry_=popup->quickGeometry();if(!smoke_)try{auto saveGeometry=[this](const char* name,gfx::Rect box){if(box.isEmpty())return;const auto text=std::to_string(box.x)+" "+std::to_string(box.y)+" "+std::to_string(box.w)+" "+std::to_string(box.h);writeExportBytesAtomic(palettePreferencePath().parent_path()/name,{text.begin(),text.end()});};saveGeometry("layer-settings-layout-v18.txt",popup->mainGeometry());saveGeometry("layer-quick-actions-layout-v1.txt",layerQuickDialogGeometry_);}catch(const std::exception&){status_=animationText(*this,"native.layerSettings.layoutSave");}requestFocus();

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

void Editor::seekFrame(std::size_t index) {
 currentDocument().clearTimelineSelection();clearTimelineRowSelection();currentDocument().clearFrameSelection();
 currentPlayback().loop={};currentView().frameSelection=false;currentPlayback().playing=false;
 currentDocument().selectFrame(currentDocument().timeline().state().frames.at(index).id);
 refresh(static_cast<RefreshScope>(unsigned(RefreshScope::Canvas)|unsigned(RefreshScope::Timeline)|
                                   unsigned(RefreshScope::Tools)|unsigned(RefreshScope::Commands)));
}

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

std::string Editor::nextTagFrame(const std::string& frame)const{
 const auto& timeline=currentDocument().timeline();
 const auto& frames=timeline.state().frames;
 auto next=timeline.hasFrame(frame)?timeline.frameIndex(frame)+1:0;
 for(std::size_t remaining=frames.size();remaining>0;--remaining){
  if(next==frames.size())next=0;
  const auto& candidate=frames[next++];
  if(!candidate.disabled)return candidate.id;
 }
 return {};
}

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

void Editor::playbackTick(){
 auto& playback=currentPlayback();
 if(!playback.playing)return;
 auto& document=currentDocument();
 if(pending_!=Pending::None||document.active()||playback.identity!=document.identity()||playback.revision!=document.revision()){
  playback.playing=false;playback.loop={};playback.tagCycle.clear();refresh();return;
 }
 using Clock=std::chrono::steady_clock;
 const auto now=Clock::now();
 if(now<playback.due)return;
 if(!playback.tagMode&&playback.loop.current.sectionId.empty()){
  const auto& frames=document.timeline().state().frames;
  const bool once=playback.mode=="once";
  auto enabledFrom=[&](std::size_t index){
   while(index<frames.size()&&frames[index].disabled)++index;
   return index;
  };
  const auto original=document.activeFrameIndex();
  auto next=[&](std::size_t index){
   const auto later=enabledFrom(index+1);
   return later==frames.size()&&!once?enabledFrom(0):later;
  };
  const auto first=next(original);
  const auto entered=playback.due;
  auto deadline=entered;
  auto displayed=first;
  auto last=original;
  bool crossedCycle=false;
  while(displayed<frames.size()){
   last=displayed;
   const auto duration=std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double,std::milli>(frames[displayed].duration/playback.rate));
   deadline+=std::max(Clock::duration(1),duration);
   if(now<deadline)break;
   displayed=next(displayed);
   if(displayed==first&&!crossedCycle){
    const auto period=deadline-entered;
    deadline=now-((now-deadline)%period);
    crossedCycle=true;
   }
  }
  if(displayed<frames.size()){
   // Preserve the session cleanup from leaving a frame even when a whole
   // cycle lands on that same frame. At most one intermediate projection.
   if(displayed==original&&first!=original)document.selectFrame(frames[first].id,AnimationFrameOrigin::Playback);
   document.selectFrame(frames[displayed].id,AnimationFrameOrigin::Playback);
   playback.due=deadline;
  }else if(once){
   const bool wantsStart=playback.returnToStart&&!playback.startFrame.empty();
   const bool missingStart=wantsStart&&!document.timeline().hasFrame(playback.startFrame);
   const auto returnIndex=wantsStart&&!missingStart?document.timeline().frameIndex(playback.startFrame):enabledFrom(0);
   if(missingStart)document.selectFrame(frames[last].id,AnimationFrameOrigin::Playback);
   else if(returnIndex==original&&first<frames.size())document.selectFrame(frames[first].id,AnimationFrameOrigin::Playback);
   playback.due=deadline;
   completePlayback(true);
  }else playback.playing=false;
 }else{
  // Section traversal retains the existing nested and finite-loop state.
  // Keep any remaining elapsed time on the clock for the next timer tick.
  const auto budget=now+std::chrono::milliseconds(2);
  do{
   if(!playback.loop.current.sectionId.empty()){
    const auto* section=playbackSection(playback.loop.current.sectionId);
    const auto step=timeline::advanceLoopPlayback(document.timeline().state(),playback.loop,document.frame().id);
    if(!step.completed)document.selectFrame(step.frameId,AnimationFrameOrigin::Playback);
    else if(!section){playback.playing=false;break;}
    else if(playback.tagMode&&section->repeatCount&&!playback.loop.repeatIndefinitely){
     if(!continueTagPlayback(nextTagFrame(section->endFrameId))){playback.playing=false;break;}
    }else{completePlayback(false);break;}
   }else if(!continueTagPlayback(nextTagFrame(document.frame().id))){playback.playing=false;break;}
   playback.due+=playbackFrameDelay();
  }while(now>=playback.due&&Clock::now()<budget);
 }
 playback.observedFrame=document.frame().id;
 if(playback.playing&&!std::getenv("MOONSPRITE_PLAYBACK_REFRESH_REFERENCE")){
  // Aseprite Editor::setFrame notifies frame-dependent views and invalidates
  // the canvas; it does not rebuild the workspace. Keep the complete timeline
  // painter here, and update mounted cells only when their geometry is stable.
  const auto& state=document.timeline().state();
  const auto layout=columnLayout(uiLogical(clientBounds()),2);
  const int columns=timelineColumns(layout),active=int(document.activeFrameIndex());
  const bool ordinaryFrame=!timelineHidden_&&state.masks.empty()&&document.layer().kind.empty()&&
    !document.hasSelectedGroups()&&!currentView().frameSelection&&!integratedFreeTileInstances()&&
    !timelineGesture_.kind&&!loopTrackDrag_&&!layerLabelWidth_.dragging;
  const auto metrics=timelineScrollMetrics(layout);
  const int frameLeft=(active-currentView().frames)*timelineFrameWidth()*uiScale-currentView().frameRemainder;
  const bool stable=ordinaryFrame&&frameLeft>0&&frameLeft+timelineFrameWidth()*uiScale<=metrics.width;
  if(stable){
   const TimelineRows rows(document.timeline(),document.collapsedGroupIds(),true);
   for(std::size_t i=0;i<frameHeaders_.size();++i)if(frameHeaders_[i]->timelineVisible)
    frameHeaders_[i]->active=currentView().frames+int(i)==active;
   for(std::size_t i=0;i<frameCells_.size();++i)if(frameCells_[i]->timelineVisible){
    const auto* row=rows.at(currentView().layers+int(i)/columns);
    frameCells_[i]->active=(row&&row->id==document.layer().id)||currentView().frames+int(i)%columns==active;
   }
   timelineLastActiveFrame_=document.frame().id;
  }else layoutLayers();
  // Cel opacity and frame-dependent command availability remain synchronous.
  // History, references, resources and durable workspace state do not change.
  // Ordinary raster playback changes neither brush configuration nor command
  // enablement. Their own editing handlers still refresh them immediately.
  if(!ordinaryFrame){syncLayerPropertiesSelection();layoutToolOptions();updateCommandStates();syncQuickCommands();}
  invalidateRect(canvasViewport());invalidateRect(statusBounds());invalidateTimelineGrid();
  if(previewPanel_&&previewPanel_->isVisible())previewPanel_->invalidate();
  return;
 }
 // Frame changes project cel geometry, opacity, thumbnails and action state.
 // Reconcile the full timeline before repainting; a cached playhead strip
 // cannot stand in for those state transitions.
 refresh(static_cast<RefreshScope>(unsigned(RefreshScope::Canvas)|unsigned(RefreshScope::Timeline)|unsigned(RefreshScope::Tools)|unsigned(RefreshScope::Commands)));
}

void Editor::openLoopEditor(const std::string& id){modalGeometry_.erase(Pending::LoopSection);currentPlayback().playing=false;cancelStroke();timeline::LoopSection draft;const auto& state=currentDocument().timeline().state();if(!id.empty()){const auto it=std::find_if(state.loopSections.begin(),state.loopSections.end(),[&](const auto& section){return section.id==id;});if(it==state.loopSections.end())return;draft=*it;}else{int n=1;for(;;++n){draft.name=loopDefaultName(*this,n);if(std::none_of(state.loopSections.begin(),state.loopSections.end(),[&](const auto& section){return section.name==draft.name;}))break;}auto selected=currentDocument().selectedFrames();if(selected.empty())selected={currentDocument().frame().id};int left=int(state.frames.size()),right=0;for(int i=0;i<int(state.frames.size());++i)if(std::find(selected.begin(),selected.end(),state.frames[i].id)!=selected.end()){left=std::min(left,i);right=i;}draft.startFrameId=state.frames[left].id;draft.endFrameId=state.frames[right].id;}loopDraft_=draft;static_cast<PixelDropdown*>(loopDirection_)->setOptions({loopDirectionText(*this,0),loopDirectionText(*this,1),loopDirectionText(*this,2),loopDirectionText(*this,3)});loopRepeat_->caption=loopText(*this,"timeline.loopSectionRepeatCount");const auto range=timeline::loopRange(state,draft);loopInputs_[0]->setText(utf8Text(draft.name));loopInputs_[1]->setText(std::to_string(range.start+1));loopInputs_[2]->setText(std::to_string(range.end+1));loopFinite_=bool(draft.repeatCount);for(int i=1;i<4;++i){auto input=static_cast<LoopNumberEntry*>(loopInputs_[i]);input->maximum=i==3?9999:int(state.frames.size());input->setValue(i==1?range.start+1:i==2?range.end+1:draft.repeatCount.value_or(1));}updateLoopRepeat();updateLoopDirection();pending_=Pending::LoopSection;for(auto input:loopInputs_)input->setVisible(true);loopDirection_->setVisible(true);loopRepeat_->setVisible(true);menuBar_->setEnabled(false);discard_->caption=loopText(*this,"common.save");discard_->setVisible(true);keep_->caption=loopText(*this,"common.cancel");keep_->setVisible(true);dialogClose_->setVisible(true);refresh();loopInputs_[0]->requestFocus();loopInputs_[0]->selectAllText();}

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

    if(valid)try{std::size_t used=0;const double value=std::stod(paletteInput_->text(),&used);if(used!=paletteInput_->text().size()||!std::isfinite(value))throw std::invalid_argument("Duration");const int duration=int(std::trunc(std::clamp(value,1.0,60000.0)));currentDocument().previewFrameDuration(duration);paletteInput_->setText(std::to_string(duration));return true;}catch(...){}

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

    add(submenu,U"转换为普通图层","image",U"",[this,contextLayer,identity]{if(currentDocument().identity()!=identity)return;if(currentDocument().selectedGroupId()&&currentDocument().activeClippingMask())currentDocument().convertClippingMaskToLayer();else if(currentDocument().canRasterizeLayer(contextLayer))currentDocument().rasterizeLayer(contextLayer);refresh();},(source&&currentDocument().canRasterizeLayer(contextLayer))||(contextLayerTargets_.size()==1&&currentDocument().selectedGroupId()&&currentDocument().activeClippingMask()&&currentDocument().canToggleClippingMask()));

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
      auto createMenu=branch(menu,U"新建","plus");
      add(createMenu,U"新建空白帧","plus",U"Alt+B",[this]{frameAction(0);},true);
      add(createMenu,U"创建循环节","link",U"",[this]{openLoopEditor();});
      add(menu,U"复制当前帧","copy",U"Alt+N",[this]{frameAction(1);},true);
      add(menu,U"删除当前帧","delete",U"Alt+C",[this]{deleteTimelineItems();},currentDocument().timeline().state().frames.size()>1);
      separator(menu);
      add(menu,U"复制帧","copy",U"Ctrl+C",[this]{copyTimelineFrames();},true);
      add(menu,U"粘贴帧","paste",U"Ctrl+V",[this]{pasteTimelineFrames();},hasApplicationFrameClipboard());
      separator(menu);
      add(menu,U"反转帧顺序","swap",U"",[this]{currentDocument().reverseSelectedFrames();refresh();},currentDocument().canReverseSelectedFrames());
      add(menu,U"生成补间帧","plus",U"",[this]{showCrossfadeTween(currentDocument().frame().id,currentDocument().layer().id);});
      const bool allDisabled=currentDocument().selectedFramesDisabled();
      add(menu,allDisabled?U"启用帧":U"停用帧",allDisabled?"eye":"eyeOff",U"",[this,allDisabled]{updateFramesDisabled(!allDisabled);},true);
      separator(menu);
      add(menu,U"帧属性","info",U"",[this]{showFrameDuration();},true);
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
 popup.setCheckerboard(checkerboard_.light,checkerboard_.dark,checkerboard_.size);popup.setDisplay(display(),false);const auto dialogSize=popup.minimumDialogSize(0);popup.setBounds({bounds().center().x-dialogSize.w/2,bounds().center().y-dialogSize.h/2,dialogSize.w,dialogSize.h});if(verify==7||verify==8)popup.setBounds({bounds().x+4*uiScale,bounds().y+4*uiScale,360*uiScale,448*uiScale});ui::Timer timer(50,&popup);if(verify){timer.Tick.connect([&]{timer.stop();if(verify==17){popup.smokeProgress();popup.closeWindow(nullptr);}else if(verify==16){popup.smokeLanguage();}else if(verify==7||verify==8){os::Surface* cached=nullptr;const auto originalPixels=currentDocument().pixels();popup.smokeEndpoint(gfx::Point(currentView().canvas.origin()),canvasScale(),verify==8,[&,this](int phase){if(currentDocument().identity()!=identity||currentDocument().revision()!=revision||currentDocument().historySize()!=history||currentDocument().dirty()!=dirty||currentDocument().pixels()!=originalPixels||currentDocument().floating()||currentDocument().active()||selectionDragging_||floatingDragging_)throw std::runtime_error("Endpoint gesture touched document");if(phase==6){if(tweenEndpointImage_)throw std::runtime_error("Endpoint toggle ghost leak");return;}if(!tweenEndpointImage_)throw std::runtime_error("Endpoint ghost missing");if(phase==0)cached=tweenEndpointImage_.get();if(phase>0&&phase<6&&cached!=tweenEndpointImage_.get())throw std::runtime_error("Endpoint translation/seek rerasterized");if(phase==2){auto image=os::instance()->makeRgbaSurface(bounds().w,bounds().h);image->clear();{ui::Graphics g(image);paintCanvas(g);}const int x=int(std::floor(currentView().canvas.x-bounds().x+(tweenEndpointX_+.5)*canvasScale()+.5)),y=int(std::floor(currentView().canvas.y-bounds().y+(tweenEndpointY_+.5)*canvasScale()+.5));if(x<0||y<0||x>=image->width()||y>=image->height())throw std::runtime_error("Endpoint alpha fixture outside canvas");const auto visible=image->getPixel(x,y);auto saved=tweenEndpointImage_;tweenEndpointImage_.reset();auto base=os::instance()->makeRgbaSurface(bounds().w,bounds().h);base->clear();{ui::Graphics g(base);paintCanvas(g);}tweenEndpointImage_=saved;const auto under=base->getPixel(x,y),source=saved->getPixel(0,0);auto checkChannel=[&](int actual,int color,int below){if(std::abs(actual-int(std::floor(color*.4+below*.6+.5)))>2)throw std::runtime_error("Endpoint render opacity must be .4");};checkChannel(gfx::getr(visible),gfx::getr(source),gfx::getr(under));checkChannel(gfx::getg(visible),gfx::getg(source),gfx::getg(under));checkChannel(gfx::getb(visible),gfx::getb(source),gfx::getb(under));}});}else if(verify==15)popup.smoke(true,true);else if(verify>=13)popup.smokePath(verify==14);else if(verify>=9)popup.smokeBetweenCrop(verify%2==0,verify<=10);else if(verify<=2)popup.smoke(verify==2);else popup.smokeTransform(verify==4||verify==6,verify>=5);});timer.start();}popup.openWindowInForeground();requestFocus();refresh();
}

void Editor::showCelProperties(const std::string& id,int verify){
  auto& document=currentDocument();
  const auto* slot=document.timeline().findCelById(id);
  if(!slot)return;
  const auto source=document.timeline().resolveSurface(id);
  if(!source.source)return;
  const double opacity=source.source->opacity.value_or(1);
  const int z=source.source->zIndex;
  const auto& frames=document.timeline().state().frames;
  const auto frame=std::find_if(frames.begin(),frames.end(),[&](const auto& frame){return frame.id==slot->frameId;});
  const int frameNumber=frame==frames.end()?1:int(frame-frames.begin())+1;
  const auto identity=document.identity();
  auto targets=document.timelineSelection().cels;
  if(std::find(targets.begin(),targets.end(),id)==targets.end()){
    document.selectTimelineCel(id);
    targets={id};
  }
  if(!document.beginCelProperties(id,targets))return;

  try{
    std::optional<std::pair<double,int>> pending,previous;
    ui::Timer preview(16,this);
    CelPropertiesDialog popup(font_,skin_,toolIcons_,opacity,z,[&](double nextOpacity,int nextZ){
      const auto value=std::make_pair(nextOpacity,nextZ);
      if(pending==value)return;
      previous=std::exchange(pending,value);
      if(!preview.isRunning())preview.start();
    },preferencesLanguage(*this),targets.size(),frameNumber);
    auto flush=[&]{
      preview.stop();
      const auto value=std::exchange(pending,std::nullopt);
      const auto earlier=std::exchange(previous,std::nullopt);
      if(!value||currentDocument().identity()!=identity)return;
      auto apply=[&](const auto& values){return currentDocument().previewCelProperties(values.first,values.second);};
      if(!apply(*value)){
        // A gesture returning to its starting value still creates the same
        // compound undo step, even if it takes place within one paint frame.
        if(!earlier||!apply(*earlier))return;
        apply(*value);
      }
      invalidateRect(canvasViewport());
      if(previewPanel_&&previewPanel_->isVisible())previewPanel_->invalidate();
    };
    preview.Tick.connect(flush);
    popup.setDisplay(display(),false);
    const auto size=popup.minimumDialogSize(170*uiScale);
    popup.setBounds({bounds().center().x-size.w/2,bounds().center().y-size.h/2,size.w,size.h});
    ui::Timer timer(50,&popup);
    if(verify){
      timer.Tick.connect([&]{
        timer.stop();
        if(verify!=3)popup.smoke();
        ui::KeyMessage key(ui::kKeyDownMessage,verify==1||verify==3?ui::kKeyEsc:ui::kKeyEnter,ui::kKeyNoneModifier,0,0);
        popup.onProcessMessage(&key);
      });
      timer.start();
    }
    popup.openWindowInForeground();
    flush();
    if(currentDocument().identity()==identity)currentDocument().commitCelProperties();
  }catch(...){
    if(currentDocument().identity()==identity)currentDocument().cancelCelProperties();
    throw;
  }
  requestFocus();
  refresh();
}

void Editor::prepareLayerContext(const std::string& sourceId){const std::string id=sourceId;if(attachedMaskRow(id)){maskContextOwner_=attachedMaskOwner(id);maskContextFrame_=currentDocument().frame().id;return;}maskContextOwner_.clear();TimelineRows rows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_);const auto* node=rows.at(rows.index(id));if(!node)return;const auto& selected=node->kind==LayerPanelKind::Group?currentDocument().selectedGroupIds():currentDocument().timelineSelection().layers;if(std::find(selected.begin(),selected.end(),id)==selected.end())currentDocument().selectTimelineRow(*node);contextLayerTargets_=currentDocument().timelineSelection().layers;contextLayerTargets_.insert(contextLayerTargets_.end(),currentDocument().selectedGroupIds().begin(),currentDocument().selectedGroupIds().end());if(const auto source=std::find(contextLayerTargets_.begin(),contextLayerTargets_.end(),id);source!=contextLayerTargets_.end())std::rotate(contextLayerTargets_.begin(),source,source+1);contextLayerIdentity_=currentDocument().identity();currentView().frameSelection=false;timelineSelectionIdentity_=currentDocument().identity();currentView().guides=true;paletteFocused_=false;refresh();}

void Editor::prepareCelContext(const std::string& id){

    const auto& selected=currentDocument().timelineSelection().cels;

    if(std::find(selected.begin(),selected.end(),id)==selected.end())currentDocument().selectTimelineCel(id);

    contextCelId_=id;contextCelIdentity_=currentDocument().identity();currentView().frameSelection=false;timelineSelectionIdentity_=currentDocument().identity();currentView().guides=true;refresh();

  }

void Editor::showLayerContextMenu(int kind){if(!maskContextOwner_.empty()){const auto owner=maskContextOwner_,frame=maskContextFrame_;maskContextOwner_.clear();showAttachedMaskMenu(owner,frame);return;}PixelMenu menu(skin_);buildLayerContextMenu(&menu,kind);menu.showPopup(pointerMenuPosition(ui::get_mouse_position()),display());}

bool Editor::celHasContent(const timeline::Cel* cel) {

    if(!cel)return false;
    const auto& document=currentDocument();
    const auto& timeline=document.timeline();
    bool cache=true;
    if(document.active()){
      const auto* slot=timeline.findCel(document.layer().id,document.frame().id);
      const auto active=slot?timeline.resolveSurface(slot->id):timeline::Resolution{};
      const auto target=timeline.resolveSurface(cel->id);
      cache=!active.source||!target.source||active.source->id!=target.source->id;
    }
    if(!cache&&!std::getenv("MOONSPRITE_LIVE_CONTENT_REFERENCE")){
      // The core's persistent summary cannot cache borrowed writable storage.
      // UI paint can reuse an exact query within one published content revision;
      // every live stroke update/cancel publishes before the next paint.
      struct LiveContent final:ui::Property {
        std::uint64_t identity=0,revision=0,documentRevision=0;
        std::string owner;const void* storage=nullptr;bool value=false,valid=false;
        std::optional<Point> visiblePoint;
        LiveContent():ui::Property("moonsprite.live-cel-content"){}
      };
      const auto target=timeline.resolveSurface(cel->id);
      if(!target.source||!target.surface)return false;
      auto memo=std::dynamic_pointer_cast<LiveContent>(getProperty("moonsprite.live-cel-content"));
      if(!memo){memo=std::make_shared<LiveContent>();setProperty(memo);}
      const auto storage=target.surface->pixels.identity();
      if(memo->valid&&memo->identity==document.identity()&&memo->revision==document.contentRevision()&&
         memo->documentRevision==document.revision()&&memo->owner==target.source->id&&memo->storage==storage)return memo->value;
      std::optional<Point> visiblePoint;
      const auto& surface=*target.surface;
      if(surface.format==timeline::RasterFormat::Rgba&&surface.width>0&&surface.height>0&&
         std::uint64_t(surface.width)*surface.height==surface.pixels.size()&&
         !std::getenv("MOONSPRITE_LIVE_WITNESS_REFERENCE")){
        // A real alpha-bearing pixel is a sufficient proof of presence. Check
        // the previous proof in current world coordinates before searching the
        // latest dirty patch. Neither a missed proof nor an empty patch proves
        // absence; those cases retain the original complete storage scan.
        if(memo->identity==document.identity()&&memo->owner==target.source->id&&memo->visiblePoint&&
           (raster::readWorld(surface,memo->visiblePoint->x,memo->visiblePoint->y)>>24))visiblePoint=memo->visiblePoint;
        if(!visiblePoint){const auto dirty=document.lastContentChange();
          const auto left=std::max({std::int64_t(dirty.x),std::int64_t(surface.offsetX),std::int64_t(0)}),top=std::max({std::int64_t(dirty.y),std::int64_t(surface.offsetY),std::int64_t(0)});
          const auto right=std::min({std::int64_t(dirty.x)+dirty.w,std::int64_t(surface.offsetX)+surface.width,std::int64_t(document.width())}),bottom=std::min({std::int64_t(dirty.y)+dirty.h,std::int64_t(surface.offsetY)+surface.height,std::int64_t(document.height())});
          int budget=4096;
          for(auto y=top;y<bottom&&budget&&!visiblePoint;++y){
            if(right<=left)break;
            const auto* pixels=surface.pixels.data()+std::size_t(y-surface.offsetY)*surface.width+std::size_t(left-surface.offsetX);
            for(auto x=left;x<right&&budget;--budget,++x,++pixels)if(*pixels>>24){visiblePoint=Point{int(x),int(y)};break;}
          }
        }
      }
      const bool value=visiblePoint.has_value()||timeline.hasVisiblePixels(cel->id,false);
      memo->identity=document.identity();memo->revision=document.contentRevision();memo->documentRevision=document.revision();
      memo->owner=target.source->id;memo->storage=storage;memo->value=value;memo->visiblePoint=visiblePoint;memo->valid=true;
      return value;
    }
    return timeline.hasVisiblePixels(cel->id,cache);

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

void Editor::selectTimelineLayer(std::size_t index){if(selectMaskPanelRow(int(index)))return;currentView().maskSlots.clear();currentDocument().exitAttachedMask();TimelineRows rows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_);if(const auto* n=rows.at(int(index)))currentDocument().selectTimelineRow(*n);currentView().virtualSlots.clear();currentView().virtualAnchor.reset();currentView().frameSelection=false;timelineSelectionIdentity_=currentDocument().identity();currentView().guides=true;paletteFocused_=false;refresh(std::getenv("MOONSPRITE_TIMELINE_REFRESH_REFERENCE")?RefreshScope::All:static_cast<RefreshScope>(unsigned(RefreshScope::Canvas)|unsigned(RefreshScope::Timeline)|unsigned(RefreshScope::Tools)|unsigned(RefreshScope::Commands)));}

void Editor::selectTimelineCel(std::size_t row,std::size_t column){if(selectMaskTimelineRow(int(row),int(column)))return;currentView().maskSlots.clear();currentDocument().exitAttachedMask();selectTimelineSlot(int(row),int(column));refresh(std::getenv("MOONSPRITE_TIMELINE_REFRESH_REFERENCE")?RefreshScope::All:static_cast<RefreshScope>(unsigned(RefreshScope::Canvas)|unsigned(RefreshScope::Timeline)|unsigned(RefreshScope::Tools)|unsigned(RefreshScope::Commands)));}

void Editor::hideTimelineSelectionGuides() {

    if(!currentView().guides)return;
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

timeline::LoopSectionLayout Editor::loopTrackLayout() const {
 const auto& doc=currentDocument();
 auto cache=std::static_pointer_cast<LoopTrackLayoutCache>(getProperty(LoopTrackLayoutCache::key));
 auto layout=cache?cache->get(doc):timeline::layoutLoopSections(doc.timeline().state(),std::nullopt,systemStringLess);
 // Keep the original lanes and nesting stable until the resize is committed.
 if(loopTrackDrag_)for(auto& item:layout.items)if(item.id==loopTrackDrag_->id){item.startIndex=loopTrackDrag_->previewStart;item.span=loopTrackDrag_->previewEnd-loopTrackDrag_->previewStart+1;break;}
 return layout;
}

int Editor::loopTrackHeight() const {
 const auto& doc=currentDocument();
 if(timelineHidden_ || doc.timeline().state().loopSections.empty())return 0;
 const auto cache=std::static_pointer_cast<LoopTrackLayoutCache>(getProperty(LoopTrackLayoutCache::key));
 const int lanes=cache?cache->get(doc).laneCount:loopTrackLayout().laneCount;
 return lanes?std::max(18,lanes*loopLaneHeight):0;
}

int Editor::timelineHeaderOffset() const {return std::max(34,loopToolbarTop+loopTrackHeight());}

int Editor::timelineRowHeight() const {return timelineHidden_?44:std::array<int,6>{12,21,27,36,48,64}[timelineDensity_];}

int Editor::timelineFrameWidth() const {return std::array<int,6>{12,17,27,36,48,64}[timelineDensity_];}

int Editor::timelineHeaderHeight() const {return timelineHidden_?0:timelineDensity_?17:12;}

int Editor::timelineThumbnailSize() const {return std::array<int,6>{0,0,23,32,44,60}[timelineDensity_];}

void Editor::setTimelineDensity(int density){density=std::clamp(density,0,5);if(density==timelineDensity_)return;timelineDensity_=density;currentView().frameRemainder=currentView().layerRemainder=0;if(!smoke_)try{const auto path=palettePreferencePath().parent_path()/"layer-display-density.txt";std::filesystem::create_directories(path.parent_path());const std::string value=timelineDensityKeys_[density];writeExportBytesAtomic(path,{value.begin(),value.end()});}catch(const std::exception&){status_=U"图层密度保存失败";}layoutLayers();invalidateTimelineGrid();}

int Editor::timelineRowsOffset() const {return timelineHidden_?38:timelineHeaderOffset()+timelineHeaderHeight();}

gfx::Rect Editor::loopTrackViewport() const {const auto l=columnLayout(uiLogical(clientBounds()),2);return toDisplay(gfx::Rect(l.workX+timelinePanelInset+timelineLabelWidth(),l.layerTop+loopToolbarTop,timelineScrollMetrics(l).width/uiScale,loopTrackHeight()));}

gfx::Rect Editor::loopTrackItemBounds(const timeline::LoopSectionLayoutItem& item) const {
 const auto l=columnLayout(uiLogical(clientBounds()),2);
 const auto cache=std::static_pointer_cast<LoopTrackLayoutCache>(getProperty(LoopTrackLayoutCache::key));
 const int lanes=cache?cache->get(currentDocument()).laneCount:loopTrackLayout().laneCount;
 const int lastLanePadding=item.lane+item.laneSpan==lanes?loopTrackHeight()-lanes*loopLaneHeight:0;
 return toDisplay(gfx::Rect(l.workX+timelinePanelInset+timelineLabelWidth()+(item.startIndex-currentView().frames)*timelineFrameWidth(),
   l.layerTop+loopToolbarTop+item.lane*loopLaneHeight,item.span*timelineFrameWidth(),
   item.laneSpan*loopLaneHeight+lastLanePadding)).offset(-currentView().frameRemainder,0);
}

Editor::LoopTrackHit Editor::loopTrackHit(gfx::Point point) const {
 if(!documentOpen_||timelineHidden_||pending_!=Pending::None||
    currentDocument().timeline().state().loopSections.empty()||!columnShown(2))return {};
 const auto l=columnLayout(uiLogical(clientBounds()),2);
 const int top=toDisplay({0,l.layerTop+loopToolbarTop,1,1}).y;
 if(point.y<top||point.y>=top+loopTrackHeight()*uiScale)return {};
 const auto floating=topFloatingColumnAt(point);
 if((floating>=0&&floating!=2)||!loopTrackViewport().contains(point))return {};
 const auto layout=loopTrackLayout();
 // Labels own their visible gap, including nested labels above a parent side.
 for(auto it=layout.items.rbegin();it!=layout.items.rend();++it)if(const auto* section=playbackSection(it->id))if(loopGeometry(loopTrackItemBounds(*it),font_,section->name).label.contains(point))return {it->id,0};
 LoopTrackHit edge;int distance=std::numeric_limits<int>::max();
 for(auto it=layout.items.rbegin();it!=layout.items.rend();++it)if(const auto* section=playbackSection(it->id)){
  const auto shape=loopGeometry(loopTrackItemBounds(*it),font_,section->name);
  for(int side:{1,2})if((side==1?shape.leftEdge:shape.rightEdge).contains(point)){
   const int delta=std::abs(point.x-(side==1?shape.bracket.x:shape.bracket.x2()-uiScale));
   if(delta<distance){distance=delta;edge={it->id,side};}
  }
 }
 if(!edge.id.empty())return edge;
 for(auto it=layout.items.rbegin();it!=layout.items.rend();++it)if(const auto* section=playbackSection(it->id)){
  const auto box=loopTrackItemBounds(*it);const auto shape=loopGeometry(box,font_,section->name);
  // The parent's empty spanning interior never masks its children's lane.
  if(point.x>=shape.bracket.x&&point.x<shape.bracket.x2()&&point.y>=box.y&&point.y<box.y+loopLaneHeight*uiScale)return {it->id,0};
 }
 return {};
}

void Editor::buildLoopTrackMenu(PixelMenu& menu,const std::string& id){auto add=[&](const char32_t* title,const char* icon,std::function<void()> action){auto item=new PixelMenuItem(font_,skin_,title);item->iconSkin=&toolIcons_;item->icon=icon;item->setEnabled(playbackSection(id)!=nullptr);item->Click.connect(action);menu.addChild(item);};add(U"播放循环节","right",[this,id]{startLoopPlayback(id);});add(U"循环节属性","properties",[this,id]{openLoopEditor(id);});add(U"生成补间帧","plus",[this,id]{if(const auto* section=playbackSection(id)){const auto range=timeline::loopRange(currentDocument().timeline().state(),*section);if(range.start>=0)showCrossfadeTween(currentDocument().timeline().state().frames.at(range.start).id,currentDocument().layer().id,0,id);}});menu.addChild(new PixelMenuSeparator(skin_));add(U"删除循环节","delete",[this,id]{currentDocument().deleteLoopSection(id);if(currentPlayback().loop.current.sectionId==id){currentPlayback().playing=false;currentPlayback().loop={};}refresh();});}

void Editor::finishLoopTrackResize(bool cancel){if(!loopTrackDrag_)return;const auto drag=*loopTrackDrag_;loopTrackDrag_.reset();loopTrackTimer_.stop();if(hasCapture())releaseMouse();if(!cancel && drag.identity==currentDocument().identity() && drag.moved){if(const auto* current=playbackSection(drag.id)){auto section=*current;if(drag.previewStart!=drag.start || drag.previewEnd!=drag.end){section.startFrameId=currentDocument().timeline().state().frames.at(drag.previewStart).id;section.endFrameId=currentDocument().timeline().state().frames.at(drag.previewEnd).id;currentDocument().updateLoopSection(section);}}}refresh();}

void Editor::updateLoopTrackResize(gfx::Point point,bool scrolling){if(!loopTrackDrag_)return;auto& drag=*loopTrackDrag_;if(drag.identity!=currentDocument().identity() || !playbackSection(drag.id)){finishLoopTrackResize(true);return;}drag.pointer=point;const auto viewport=loopTrackViewport();const int oldScroll=currentView().frames*timelineFrameWidth()*uiScale+currentView().frameRemainder;if(scrolling){const auto metrics=timelineScrollMetrics(columnLayout(uiLogical(clientBounds()),2));int scroll=currentView().frames*timelineFrameWidth()*uiScale+currentView().frameRemainder;if(point.x>viewport.x2()-30*uiScale)scroll+=18*uiScale;else if(point.x<viewport.x+30*uiScale)scroll-=18*uiScale;scroll=std::clamp(scroll,0,std::max(0,metrics.contentWidth-metrics.width));currentView().frames=scroll/(timelineFrameWidth()*uiScale);currentView().frameRemainder=scroll%(timelineFrameWidth()*uiScale);}

    const double first=viewport.x-currentView().frames*timelineFrameWidth()*uiScale-currentView().frameRemainder;const int index=timeline::loopResizeFrameIndex(point.x,first,timelineFrameWidth()*uiScale,int(currentDocument().timeline().state().frames.size()),drag.edge==1);const int start=drag.edge==1?std::min(index,drag.end):drag.start,end=drag.edge==2?std::max(index,drag.start):drag.end;const bool changed=start!=drag.previewStart||end!=drag.previewEnd;
 if(changed){drag.previewStart=start;drag.previewEnd=end;drag.moved=true;}
 const bool scrolled=oldScroll!=currentView().frames*timelineFrameWidth()*uiScale+currentView().frameRemainder;
 if(scrolled)layoutLayers();
 if(changed||scrolled)invalidateTimelineGrid();}

bool Editor::processLoopTrack(ui::Message* msg){
    if(advancedActive()&&msg->type()==ui::kMouseDownMessage)return false;if(loopTrackDrag_){if(!hasCapture() || msg->type()==ui::kFocusLeaveMessage || (msg->type()==ui::kKeyDownMessage && static_cast<ui::KeyMessage*>(msg)->scancode()==ui::kKeyEsc)){finishLoopTrackResize(true);return true;}if(msg->type()==ui::kMouseMoveMessage){updateLoopTrackResize(static_cast<ui::MouseMessage*>(msg)->position(),true);return true;}if(msg->type()==ui::kMouseUpMessage && static_cast<ui::MouseMessage*>(msg)->left()){updateLoopTrackResize(static_cast<ui::MouseMessage*>(msg)->position());finishLoopTrackResize();return true;}if(msg->type()==ui::kKeyDownMessage || msg->type()==ui::kKeyUpMessage)return true;}

    if(msg->type()!=ui::kMouseDownMessage && msg->type()!=ui::kDoubleClickMessage)return false;const auto mouse=static_cast<ui::MouseMessage*>(msg);const auto hit=loopTrackHit(mouse->position());if(hit.id.empty())return false;if(mouse->right()){if(msg->type()==ui::kDoubleClickMessage)return true;PixelMenu menu(skin_);buildLoopTrackMenu(menu,hit.id);menu.showPopup(pointerMenuPosition(mouse->position()),display());return true;}if(!mouse->left())return false;if(hit.edge && msg->type()==ui::kMouseDownMessage){const auto* section=playbackSection(hit.id);const auto range=timeline::loopRange(currentDocument().timeline().state(),*section);loopTrackDrag_=LoopTrackDrag{hit.id,hit.edge,range.start,range.end,range.start,range.end,currentDocument().identity(),false,mouse->position()};requestFocus();captureMouse();loopTrackTimer_.start();invalidateTimelineGrid();}else openLoopEditor(hit.id);return true;}

void Editor::paintLoopTrack(ui::Graphics& g){
 if(!loopTrackHeight())return;
 const auto viewport=loopTrackViewport().offset(-bounds().origin());
 if(!viewport.intersects(g.getClipBounds()))return;
 g.saveClip();g.clipRect(viewport);
 const auto hover=loopTrackDrag_?loopTrackDrag_->id:paletteMousePosition_?loopTrackHit(*paletteMousePosition_).id:std::string{};
 for(const auto& item:loopTrackLayout().items){
  const auto* section=playbackSection(item.id);if(!section)continue;
  const auto physical=loopTrackItemBounds(item).offset(-bounds().origin());
  const auto shape=loopGeometry(physical,font_,section->name);
  const auto phase=physical.origin()-uiPhysical(uiLogical(physical)).origin();UiPaintScale scale(g,phase);
  const auto logical=[&](gfx::Rect r){return uiLogical(r.offset(-phase));};
  const auto box=logical(physical),bracket=logical(shape.bracket),label=logical(shape.label);
  const bool playing=currentPlayback().playing&&currentPlayback().loop.current.sectionId==item.id;
  const char* slot=playing?"timeline.loop.playing":hover==item.id?"timeline.loop.hover":"timeline.loop.normal";
  auto gap=label;gap.x-=2;gap.w+=4;
  const int cut=std::clamp(gap.y2(),bracket.y,bracket.y2());
  for(const auto clip:{gfx::Rect(bracket.x,bracket.y,std::max(0,gap.x-bracket.x),cut-bracket.y),gfx::Rect(gap.x2(),bracket.y,std::max(0,bracket.x2()-gap.x2()),cut-bracket.y),gfx::Rect(bracket.x,cut,bracket.w,bracket.y2()-cut)}){
   if(clip.isEmpty())continue;g.saveClip();g.clipRect(clip);skin_.draw(g,slot,bracket);g.restoreClip();
  }
  CompactUiTextScope compact(true);const auto ink=font_.inkBounds(section->name);
  font_.draw(g,section->name,box.x+(box.w-ink.w)/2-ink.x,box.y-ink.y,skin_[playing?"accent":"text"]);
 }
 g.restoreClip();
}

Editor::TimelineScrollMetrics Editor::timelineScrollMetrics(const Layout& l,int rowCount) const {
    const auto& document=currentDocument();
    const auto& state=document.timeline().state();
    if(rowCount<0){
      // A flat timeline contributes one visual row per layer when mask rows
      // are absent or hidden. Drawing and hit testing only need its extent.
      if(state.groups.empty()&&(timelineHidden_||state.masks.empty()))rowCount=int(state.layers.size());
      else if(auto cache=std::static_pointer_cast<TimelineRowCountCache>(getProperty(TimelineRowCountCache::key)))
        rowCount=cache->get(document,!timelineHidden_);
      else rowCount=TimelineRows(document.timeline(),document.collapsedGroupIds(),!timelineHidden_).size();
    }
    const int rowHeight=timelineRowHeight()*uiScale;
    const int bottom=columnFloating(2)?ColumnChrome::workspaceBounds(columnFrame(2),true).y2():l.bottom-timelinePanelInset;
    const int height=std::max(uiScale,(bottom-l.layerTop-timelineRowsOffset())*uiScale);
    const int contentHeight=rowCount*rowHeight;
    TimelineScrollMetrics m;
    if(timelineHidden_){
      m.height=height;
      m.contentHeight=contentHeight+rowHeight;
      m.vertical=m.contentHeight>m.height;
      m.viewportWidth=std::max(uiScale,(l.workW-2*timelinePanelInset-(m.vertical?7:0))*uiScale);
      m.width=0;
      m.contentWidth=0;
      return m;
    }
    const int width=std::max(uiScale,(l.workW-2*timelinePanelInset)*uiScale);
    const int contentWidth=int(state.frames.size())*timelineFrameWidth()*uiScale;

    for(int i=0;i<3;++i){m.viewportWidth=std::max(uiScale,width-(m.vertical?7*uiScale:0));m.width=std::max(0,m.viewportWidth-timelineLabelWidth()*uiScale);m.height=std::max(uiScale,height-(m.horizontal?7*uiScale:0));m.contentWidth=contentWidth+(contentWidth>m.width?m.width/2:0)+std::max(0,timelineLabelWidth()*uiScale-m.viewportWidth);m.contentHeight=contentHeight+timelineRowHeight()*uiScale;m.horizontal=m.contentWidth>m.width;m.vertical=m.contentHeight>m.height;}

    return m;

  }

int Editor::timelineColumns(const Layout& l,int rowCount) const {const auto m=timelineScrollMetrics(l,rowCount);return std::max(1,(m.width+currentView().frameRemainder+timelineFrameWidth()*uiScale-1)/(timelineFrameWidth()*uiScale));}

int Editor::timelineCapacity(const Layout& l,int rowCount) const {const auto m=timelineScrollMetrics(l,rowCount);return std::max(1,(m.height+currentView().layerRemainder+timelineRowHeight()*uiScale-1)/(timelineRowHeight()*uiScale));}

gfx::Rect Editor::timelineRowViewport(int rowCount) const {const auto l=columnLayout(uiLogical(clientBounds()),2);const auto m=timelineScrollMetrics(l,rowCount);return toDisplay(gfx::Rect(l.workX+timelinePanelInset,l.layerTop+timelineRowsOffset(),m.viewportWidth/uiScale,m.height/uiScale));}

gfx::Rect Editor::timelineFrameViewport(bool header,int rowCount) const {auto r=timelineRowViewport(rowCount);if(timelineHidden_)return gfx::Rect(r.x2(),r.y,0,header?0:r.h);r.x+=timelineLabelWidth()*uiScale;r.w=std::max(0,r.w-timelineLabelWidth()*uiScale);if(header){r.y-=timelineHeaderHeight()*uiScale;r.h=timelineHeaderHeight()*uiScale;}return r;}

gfx::Rect Editor::timelineMaterialViewport(gfx::Rect viewport,bool header) const {

    // Keep scrollbar input/range geometry, but paint actual cells below the

    // translucent sheet material instead of a reserved solid-color strip.

    const auto m=timelineScrollMetrics(columnLayout(uiLogical(clientBounds()),2));

    return viewport;

  }

void Editor::layoutTimelineScrollBars(const Layout& l,int rowCount) {

    if(!timelineHorizontal_)return;const auto m=timelineScrollMetrics(l,rowCount);
    const auto row=toDisplay(gfx::Rect(l.workX+timelinePanelInset,l.layerTop+timelineRowsOffset(),m.viewportWidth/uiScale,m.height/uiScale));
    if(smoke_ && _wgetenv(L"MOONSPRITE_VIEWPORT_METRICS_REFERENCE") && row!=timelineRowViewport())throw std::runtime_error("Scrollbar shared metrics differ from live row viewport");

    int vertical=std::clamp(currentView().layers*timelineRowHeight()*uiScale+currentView().layerRemainder,0,std::max(0,m.contentHeight-m.height));

    int horizontal=std::clamp(currentView().frames*timelineFrameWidth()*uiScale+currentView().frameRemainder,0,std::max(0,m.contentWidth-m.width));

    currentView().layers=vertical/(timelineRowHeight()*uiScale);currentView().layerRemainder=vertical%(timelineRowHeight()*uiScale);currentView().frames=horizontal/(timelineFrameWidth()*uiScale);currentView().frameRemainder=horizontal%(timelineFrameWidth()*uiScale);

    const gfx::Rect verticalBounds(row.x2(),row.y,7*uiScale,row.h);if(timelineVertical_->bounds()!=verticalBounds)timelineVertical_->setDockBounds(verticalBounds);timelineVertical_->configure(m.contentHeight,m.height,vertical);

    const gfx::Rect horizontalBounds(row.x,row.y2(),row.w,7*uiScale);if(timelineHorizontal_->bounds()!=horizontalBounds)timelineHorizontal_->setDockBounds(horizontalBounds);timelineHorizontal_->configure(m.contentWidth+std::min(timelineLabelWidth()*uiScale,m.viewportWidth),m.viewportWidth,horizontal);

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

    binding.cancel=thumbnailQueue_->scheduleSteps([this,slot,generation,identity,id,size,
      scan=CelThumbnailBoundsScan{},colors=std::optional<RasterColorContext>{},
      storage=static_cast<const void*>(nullptr),storageRevision=std::uint64_t(0),
      previewRevision=std::uint64_t(0)]() mutable {

      if(slot>=thumbnailBindings_.size() || currentDocument().identity()!=identity)return true;

      auto& current=thumbnailBindings_[slot];if(current.generation!=generation || current.cel!=id)return true;

      const auto& document=currentDocument();
      const auto* cel=document.timeline().findCelById(id);if(!cel)return true;
      const auto resolved=document.displayTimeline().resolveSurface(id);if(!resolved.surface)return true;

      const auto stamp=document.timeline().thumbnailStorage(id);
      if(stamp.owner!=current.owner||(current.live?document.contentRevision():stamp.revision)!=current.revision)return true;

      CelThumbnailOptions options;options.targetSize=size;options.opacity=cel->opacity.value_or(1);

      CelThumbnailCache::Result pixels;
      if(!current.live)pixels=thumbnailCache_.find(stamp.owner,current.key,0,stamp.revision);
      if(!pixels){
        const auto& source=*resolved.surface;
        if(!colors||storage!=source.pixels.identity()||storageRevision!=source.pixels.revision()||previewRevision!=document.gradientRevision()){
          scan={};
          colors.emplace(document.displayPalette().entries,document.displayPalette().order(),document.colorMode(),document.pixelFormat());
          storage=source.pixels.identity();storageRevision=source.pixels.revision();previewRevision=document.gradientRevision();
        }
        // Resolve the source again on every step. Keep only progress and
        // version keys while control goes back to the UI event loop.
        if(!scan.advance(source,*colors,4096))return false;
        pixels=thumbnailCache_.get(stamp.owner,current.key,0,stamp.revision,[&]{
          return renderCelThumbnailPixels(document.width(),document.height(),source,options,&*colors,&scan);
        },current.live);
      }

      auto image=os::instance()->makeRgbaSurface(size,size);uploadRgbaRegion(*image,pixels->data(),size,size,size);

      if(current.generation==generation&&currentDocument().identity()==identity){current.image=std::move(image);invalidateTimelineGrid();}
      return true;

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
 if(icon=="clippingMask")return; // Status indicator only; do not select or mutate its owner.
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
 const auto layout=columnLayout(uiLogical(clientBounds()),2);
 const auto panel=toDisplay({layout.workX,layout.layerTop,layout.workW,layout.bottom-layout.layerTop});
 constexpr int slots=6,step=TimelineButton::controlWidth;
 // PixelUtilityIcon.text and tool-text-normal share the exact legacy paths and alpha.
 // Reuse the existing editable sheet slice rather than duplicating its pixels.
 for(const auto suffix:{"","-disabled"})if(!toolIcons_.assets.patches.count(std::string("text")+suffix)){
  const auto source=toolIcons_.assets.patches.find(std::string("tool-text-normal")+suffix);
  if(source!=toolIcons_.assets.patches.end())toolIcons_.assets.patches[std::string("text")+suffix]=source->second;
 }
 while(layerContentIcons_.size()<layerRows_.size()*slots){
  const auto index=layerContentIcons_.size();
  auto button=new DialogBackground<LayerStyleTransferButton>(font_,skin_,U"",[this,index,slots]{const auto icon=layerContentIcons_[index]->icon;openLayerContentIcon(currentView().layers+int(index/slots),icon);});configureDialogBackground(button);addChild(button);
  auto drag=std::make_shared<LayerStyleTransferState>();
  button->transfer=[this,index,slots,drag](gfx::Point pointer,int phase){
   auto clear=[&]{if(phase!=1&&drag->ghost){const auto old=drag->ghost->bounds();drag->ghost->setVisible(false);invalidateRect(old);}if(drag->highlight){drag->highlight->active=drag->oldActive;drag->highlight->invalidate();drag->highlight=nullptr;}};
   if(phase==0){const TimelineRows rows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_);drag->identity=currentDocument().identity();drag->source=rows.owner(currentView().layers+int(index/slots));drag->target.clear();return pending_==Pending::None&&!currentDocument().active()&&currentDocument().layerStyle(drag->source).has_value();}
   clear();drag->target.clear();if(phase==3||drag->identity!=currentDocument().identity())return false;
   if(phase==1){if(!drag->ghost){drag->ghost=new LayerStyleDragGhost(font_,skin_,toolIcons_);addChild(drag->ghost);}const auto old=drag->ghost->bounds();const auto size=drag->ghost->preferredSize();drag->ghost->setBounds({pointer.x+12,pointer.y+12,size.w,size.h});drag->ghost->setVisible(true);if(children().back()!=drag->ghost)moveChildTo(drag->ghost,children().back());drag->ghost->invalidate();invalidateRect(old|drag->ghost->bounds());}

   const TimelineRows rows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_);
   for(int i=0;i<int(layerRows_.size());++i)if(layerRows_[i]->timelineVisible&&layerRows_[i]->bounds().contains(pointer)&&timelineRowViewport().contains(pointer)){
    const int row=currentView().layers+i;if(rows.mask(row))break;const auto owner=rows.owner(row);if(owner==drag->source)break;const auto* layer=rows.layer(row);const auto* group=rows.group(row);if(layer?(layer->kind=="adjustment"||currentDocument().layerEffectivelyLocked(*layer)):!group||timeline::isGroupEffectivelyLocked(currentDocument().timeline().state(),*group))break;
    drag->target=owner;if(phase==1){drag->highlight=layerRows_[i];drag->oldActive=drag->highlight->active;drag->highlight->active=true;drag->highlight->invalidate();}break;
   }
   if(phase==2&&!drag->target.empty())if(auto style=currentDocument().layerStyle(drag->source)){
    const auto selection=currentDocument().captureAnimationSelection();const auto* target=rows.at(rows.index(drag->target));if(!target)return false;currentDocument().selectTimelineRow(*target);const bool begun=currentDocument().beginLayerStyle();currentDocument().restoreAnimationSelection(selection);if(begun)currentDocument().commitLayerStyle(style);refresh();
   }return true;
  };
  button->skinStyle="timeline-row";button->iconSkin=&toolIcons_;button->setParentPainted();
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
   b->pointerPress=icons[k].first=="clippingMask"?std::function<void(const ui::MouseMessage&)>([](const ui::MouseMessage&){}):std::function<void(const ui::MouseMessage&)>{};
   b->icon=icons[k].first;b->active=row->active;b->timelineSelected=row->timelineSelected;b->setEnabled(pending_==Pending::None);b->setTransparent(columnFloating(2)||pending_!=Pending::None);
   const auto r=timelineCellMaterialBounds(*row);
   placeTimelineCell(*b,TimelineButton::trailingControl(r,int(icons.size())-1-k,uiScale),panel);
   if(layerTooltips_&&layerTooltips_->getTooltipFor(b)!=icons[k].second){layerTooltips_->removeTooltipFor(b);layerTooltips_->addTooltipFor(b,icons[k].second);}
  }
 }
}

void Editor::smokeLayerContentIcons(){
 std::ofstream trace(assets_.parent_path()/"layer-content-icons-trace.txt");auto stage=[&](const char* text){trace<<text<<std::endl;};stage("start");
 smoke_=true;documentOpen_=true;homeOpen_=false;pending_=Pending::None;currentPlayback().playing=false;
 setBounds({0,0,1280,960});replaceDocumentForSmoke(Document(16,16));currentView().layers=0;refresh();
 stage("initialized");
 if(std::getenv("MOONSPRITE_LAYER_ICON_COLOR_ONLY")){
  layersPanelOpen_=true;dockColumn(2,panels::Dock::Bottom);
  currentDocument().setLayerBackground(currentDocument().layer().id,true);
  currentDocument().createGradientMapLayer();currentDocument().createTilemapLayer(2,2,U"颜色验证");refresh();
  auto image=os::instance()->makeRgbaSurface(bounds().w,bounds().h);image->clear();
  {ui::Graphics g(image);ui::PaintEvent event(this,&g);onPaint(event);}
  int verified=0;os::SurfaceLock lock(image.get());
  for(auto button:layerContentIcons_)if(button->timelineVisible){
   const auto expected=timelineEmphasisInk(skin_,button->active||button->timelineSelected);int matches=0;
   for(int y=button->bounds().y+uiScale;y<button->bounds().y2()-uiScale;++y)for(int x=button->bounds().x+uiScale;x<button->bounds().x2()-uiScale;++x)
    matches+=image->getPixel(x-bounds().x,y-bounds().y)==expected;
   if(!matches)throw std::runtime_error("Layer type icon differs from adjacent row text ink: "+button->icon);
   ++verified;
  }
  if(verified<3)throw std::runtime_error("Missing background/adjustment/tilemap color fixtures");
  writeSmokeFrame(image.get(),assets_.parent_path()/"layer-content-icon-colors.bmp");stage("type icon row colors passed");return;
 }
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
 auto ensure=[&](std::vector<TimelineButton*>& pool,int kind){while(pool.size()<layerRows_.size()){const auto slot=pool.size();auto b=new TimelineButton(font_,skin_,U"",[this,slot,kind]{const TimelineRows rows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),false);const auto* n=rows.at(int(slot)+currentView().layers);if(!n||!timelineHidden_)return;const auto owner=n->id,frame=currentDocument().frame().id;if(kind==0){currentDocument().exitAttachedMask();currentView().maskSlots.clear();currentDocument().selectTimelineLayer(owner);}else if(kind==1){currentDocument().selectAttachedMask(owner,frame,false);currentDocument().clearTimelineSelection();currentView().maskSlots.clear();currentView().virtualSlots.clear();currentView().virtualAnchor.reset();}else if(const auto* m=timeline::resolvedMask(currentDocument().timeline().state(),owner,frame))currentDocument().setMaskMoveWithOwner(owner,frame,!m->moveWithOwner);refresh();});if(kind==1)b->pointerPress=[this,b,slot](const ui::MouseMessage& mouse){const TimelineRows rows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),false);const auto* n=rows.at(int(slot)+currentView().layers);if(!n||!timelineHidden_)return;if(mouse.right()){showAttachedMaskMenu(n->id,currentDocument().frame().id);return;}if(mouse.altPressed()){toggleMaskIsolation(n->id,currentDocument().frame().id,mouse.shiftPressed());currentView().maskSlots.clear();currentView().maskAnchor.reset();currentDocument().clearTimelineSelection();refresh();}else b->Click();};b->skinStyle="timeline-row";b->setParentPainted();b->iconSkin=&toolIcons_;b->hoverRepaint=[this]{invalidateTimelineGrid();};b->paletteViewport=[this]{return timelineRowViewport();};addChild(b);pool.push_back(b);}};
 if(!timelineHidden_){
  for(const auto* pool:{&hiddenCelThumbnails_,&hiddenMaskThumbnails_,&hiddenMaskLinks_})for(auto* button:*pool){
   button->timelineVisible=false;button->setVisible(false);
   if(button->cancelTimelineImage){button->cancelTimelineImage();button->cancelTimelineImage={};button->timelineImageKey.clear();button->timelineImage.reset();}
  }
  return;
 }
 const TimelineRows rows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),false);
 timeline::AttachedMaskLookup masks(currentDocument().timeline().state());
 const auto& frame=currentDocument().frame().id;
 ensure(hiddenCelThumbnails_,0);ensure(hiddenMaskThumbnails_,1);ensure(hiddenMaskLinks_,2);
 for(std::size_t i=0;i<layerRows_.size();++i){auto cel=hiddenCelThumbnails_[i],mask=hiddenMaskThumbnails_[i],link=hiddenMaskLinks_[i];for(auto b:{cel,mask,link}){b->timelineVisible=false;b->setVisible(false);b->setEnabled(pending_==Pending::None);}if(!layerRows_[i]->timelineVisible)continue;const int index=int(i)+currentView().layers;const auto* node=rows.at(index);if(!node)continue;auto row=layerRows_[i];const auto owner=node->id;const bool group=node->kind==LayerPanelKind::Group;const auto* attached=masks.resolve(owner,frame);auto rect=row->bounds();rect.x-=12*uiScale;rect.w+=12*uiScale;row->setBounds(rect);layerAutoLinks_[i]->setVisible(group);layerAutoLinks_[i]->timelineVisible=group;int left=rect.x+(2+node->depth*TimelineButton::timelineIndentWidth+(group?14:0))*uiScale;const int top=rect.y+6*uiScale;
 auto show=[&](TimelineButton* b,gfx::Rect box){b->setBounds(box);b->timelineVisible=true;b->setVisible(true);b->setTransparent(columnFloating(2)||pending_!=Pending::None);};
 if(!group){show(cel,{left,top,32*uiScale,32*uiScale});cel->active=currentDocument().activeMaskId().empty()&&currentDocument().layer().id==owner;cel->context=[this,owner]{if(const auto* c=currentDocument().timeline().findCel(owner,currentDocument().frame().id)){prepareCelContext(c->id);showLayerContextMenu(3);}};bindHiddenTimelineThumbnail(cel,owner,false);left+=34*uiScale;}
 if(attached){show(link,{left,top+8*uiScale,12*uiScale,15*uiScale});link->icon="aspectLink";link->active=attached->moveWithOwner;left+=14*uiScale;show(mask,{left,top,32*uiScale,32*uiScale});mask->active=currentDocument().activeMaskId()==attached->id;mask->context=[this,owner]{showAttachedMaskMenu(owner,currentDocument().frame().id);};bindHiddenTimelineThumbnail(mask,owner,true);left+=34*uiScale;}
 row->timelineCaptionPadding=(left-rect.x)/uiScale+2;}
}

void Editor::layoutLayers() {InteractionScope interactionScope(1,"timeline-layout");

    if(!hasProperty(LoopTrackLayoutCache::key))setProperty(std::make_shared<LoopTrackLayoutCache>());

    timelinePaintCacheValid_=false;

    const int priorLabelWidth=timelineLabelWidth();

    auto place=[](ui::Widget* widget,const gfx::Rect& box){if(widget->bounds()!=box)widget->setBounds(box);};

    if(timelineSelectionIdentity_!=currentDocument().identity()){clearTimelineRowSelection();currentView().virtualSlots.clear();currentView().virtualAnchor.reset();currentView().frameSelection=false;currentView().guides=true;timelineSelectionIdentity_=currentDocument().identity();}

    currentView().frameSelection=!currentDocument().selectedFrames().empty();

    const auto& formal=currentDocument().timelineSelection();
    timeline::AttachedMaskLookup maskLookup(currentDocument().timeline().state());

    selectedTimelineLayer_=formal.layers.empty()?std::string{}:formal.layers.back();

    const auto* selectedCel=formal.cels.empty()?nullptr:currentDocument().timeline().findCelById(formal.cels.back());

    selectedTimelineCelLayer_=selectedCel?selectedCel->layerId:std::string{};selectedTimelineCelFrame_=selectedCel?selectedCel->frameId:std::string{};

    if(!layerRow_)return;const auto rc=uiLogical(clientBounds());const auto l=columnLayout(rc,2);const int x=rc.x+l.workX+timelinePanelInset,y=rc.y+l.layerTop;
    const auto panelClip=toDisplay({l.workX,l.layerTop,l.workW,l.bottom-l.layerTop});
    auto placeCell=[&](TimelineButton* cell,gfx::Rect material){placeTimelineCell(*cell,material,panelClip);};

    layoutFreeTileInstancePanel();
    if(integratedFreeTileInstances()&&documentOpen_&&!homeOpen_&&columnShown(2)){
      for(const auto& controls:{layerRows_,layerEyes_,layerLocks_,layerAutoLinks_,layerContentIcons_,frameHeaders_,frameCells_,hiddenCelThumbnails_,hiddenMaskThumbnails_,hiddenMaskLinks_})for(auto b:controls){b->timelineVisible=false;b->setVisible(false);}
      for(auto b:timelineInactive_){b->timelineVisible=false;b->setVisible(false);}for(auto b:layerQuickButtons_)b->setVisible(false);
      for(ui::Widget* w:{static_cast<ui::Widget*>(layerProperties_),static_cast<ui::Widget*>(layerQuickSettings_),static_cast<ui::Widget*>(layerLabelSeparator_),static_cast<ui::Widget*>(timelineHorizontal_),static_cast<ui::Widget*>(timelineVertical_)})if(w)w->setVisible(false);
      return;
    }

    const std::unordered_set<std::string> selectedLayers(formal.layers.begin(),formal.layers.end());

    timelineSelectedCels_.clear();timelineSelectedCels_.insert(formal.cels.begin(),formal.cels.end());

    const std::unordered_set<std::string> selectedFrames(currentDocument().selectedFrames().begin(),currentDocument().selectedFrames().end());

    const auto& layers=currentDocument().timeline().state().layers;const TimelineRows visual(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_);

    if(!currentDocument().timeline().state().groups.empty()||(!timelineHidden_&&!currentDocument().timeline().state().masks.empty())){
      auto cache=std::static_pointer_cast<TimelineRowCountCache>(getProperty(TimelineRowCountCache::key));
      if(!cache){cache=std::make_shared<TimelineRowCountCache>();setProperty(cache);}
      cache->set(currentDocument(),!timelineHidden_,visual.size());
    }

    layoutTimelineScrollBars(l,visual.size());const int capacity=timelineCapacity(l,visual.size());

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

      for(auto b:{layerRows_[i],layerEyes_[i],layerLocks_[i],layerAutoLinks_[i]}){b->setParentPainted();b->timelineVisible=shown;b->setTransparent(columnFloating(2) || (pending_!=Pending::None&&pending_!=Pending::LayerOpacity));b->hoverRepaint=[this]{invalidateTimelineGrid();};b->paletteViewport=[this]{return timelineRowViewport();};b->setVisible(shown);b->setEnabled(pending_==Pending::None || (pending_==Pending::LayerOpacity && b==layerRows_[i] && !visual.mask(int(i)+currentView().layers)));}

      if(!shown)continue;const auto* node=visual.at(int(i)+currentView().layers);const auto* layer=visual.layer(int(i)+currentView().layers);const auto* group=visual.group(int(i)+currentView().layers);auto row=layerRows_[i];row->caption=visual.mask(int(i)+currentView().layers)?(group?U"图层组蒙版":U"图层蒙版"):(group?group->name:layer->name);row->icon="";row->timelineDisplayColor=group?group->displayColor:layer->displayColor;row->iconSkin=&toolIcons_;row->timelineAncestorColors=visual.ancestorColors(int(i)+currentView().layers);const auto* nextRow=visual.at(int(i)+currentView().layers+1);row->timelineNextRowDepth=nextRow?nextRow->depth:0;row->timelineCaptionPadding=2+int(row->timelineAncestorColors.size())*TimelineButton::timelineIndentWidth;
      if(layerTooltips_)layerTooltips_->removeTooltipFor(row);
      row->active=group?currentDocument().selectedGroupId()==node->id:!currentDocument().hasSelectedGroups()&&node->id==currentDocument().layer().id;row->timelineSelected=currentView().guides&&currentDocument().selectedFrames().empty()&&formal.cels.empty()&&currentView().virtualSlots.empty()&&(group?std::find(currentDocument().selectedGroupIds().begin(),currentDocument().selectedGroupIds().end(),node->id)!=currentDocument().selectedGroupIds().end():selectedLayers.count(node->id)!=0);
      if(!visual.mask(int(i)+currentView().layers)&&(!currentView().maskSlots.empty()||!formal.maskRows.empty()||!currentDocument().activeMaskId().empty()))row->active=false;
      if(visual.mask(int(i)+currentView().layers)){const auto* mask=maskLookup.resolve(visual.owner(int(i)+currentView().layers),currentDocument().frame().id);row->active=(mask&&currentDocument().activeMaskId()==mask->id)||(currentView().maskAnchor&&currentView().maskAnchor->first==visual.owner(int(i)+currentView().layers)&&!currentView().maskSlots.empty())||(!formal.maskRows.empty()&&formal.maskRows.back()==visual.owner(int(i)+currentView().layers));row->timelineSelected=currentView().guides&&std::find(formal.maskRows.begin(),formal.maskRows.end(),visual.owner(int(i)+currentView().layers))!=formal.maskRows.end();}
      // Legacy LayerTreeRow keeps the own eye state, but dims inherited hiding.
      bool inheritedHidden=false,inheritedLocked=false;auto parentId=layer?layer->groupId:group?group->parentGroupId:std::optional<std::string>{};
      std::unordered_set<std::string> ancestors;
      while(parentId&&ancestors.insert(*parentId).second){const auto* parent=currentDocument().findGroup(*parentId);if(!parent)break;inheritedHidden=inheritedHidden||!parent->visible;inheritedLocked=inheritedLocked||parent->locked;parentId=parent->parentGroupId;}
      if(visual.mask(int(i)+currentView().layers))inheritedHidden=inheritedHidden||(layer?!layer->visible:group&&!group->visible);
      static const auto inheritedEye=std::make_shared<ui::Property>("moonsprite.inherited-hidden-eye");
      if(inheritedHidden){if(!layerEyes_[i]->hasProperty("moonsprite.inherited-hidden-eye"))layerEyes_[i]->setProperty(inheritedEye);}
      else layerEyes_[i]->removeProperty("moonsprite.inherited-hidden-eye");
      static const auto inheritedLock=std::make_shared<ui::Property>("moonsprite.inherited-locked-control");
      if(inheritedLocked){if(!layerLocks_[i]->hasProperty("moonsprite.inherited-locked-control"))layerLocks_[i]->setProperty(inheritedLock);}
      else layerLocks_[i]->removeProperty("moonsprite.inherited-locked-control");
      for(auto button:{layerEyes_[i],layerLocks_[i],layerAutoLinks_[i]})button->active=row->active;
      layerAutoLinks_[i]->icon=layer?(layer->autoLinkAnimationCels?"animation-auto-link-on":"animation-auto-link-off"):(std::find(currentDocument().collapsedGroupIds().begin(),currentDocument().collapsedGroupIds().end(),node->id)==currentDocument().collapsedGroupIds().end()?"folderOpen":"folder");if(visual.mask(int(i)+currentView().layers)){const auto* m=maskLookup.resolve(visual.owner(int(i)+currentView().layers),currentDocument().frame().id);layerAutoLinks_[i]->icon=m&&m->autoLinkAnimationCels?"animation-auto-link-on":"animation-auto-link-off";}layerAutoLinks_[i]->setEnabled(pending_==Pending::None);placeCell(layerAutoLinks_[i],toDisplay(gfx::Rect(x+24,rowY,12,timelineRowHeight())).offset(0,-currentView().layerRemainder));
      if(visual.mask(int(i)+currentView().layers)){const auto owner=visual.owner(int(i)+currentView().layers);const auto* m=maskLookup.resolve(owner,currentDocument().frame().id);const bool exists=pending_==Pending::None&&m;layerEyes_[i]->setEnabled(exists);layerLocks_[i]->setEnabled(exists&&maskLayerControlsAvailable(owner,currentDocument().frame().id));layerAutoLinks_[i]->setEnabled(exists&&maskLayerControlsAvailable(owner,currentDocument().frame().id));}
      for(auto control:{layerEyes_[i],layerLocks_[i],layerAutoLinks_[i]}){control->active=row->active;control->timelineSelected=row->timelineSelected;}placeCell(row,toDisplay(gfx::Rect(x+36,rowY,timelineLabelWidth()-36,timelineRowHeight())).offset(0,-currentView().layerRemainder));layerEyes_[i]->icon=visibilityValue(node->id)?"eye":"eyeOff";placeCell(layerEyes_[i],toDisplay(TimelineButton::leadingControl({x,rowY,0,timelineRowHeight()},0,1)).offset(0,-currentView().layerRemainder));layerLocks_[i]->icon=lockValue(node->id)?"lock":"unlock";placeCell(layerLocks_[i],toDisplay(TimelineButton::leadingControl({x,rowY,0,timelineRowHeight()},1,1)).offset(0,-currentView().layerRemainder));

    }

    const auto& frames=currentDocument().timeline().state().frames;int columns=timelineColumns(l,visual.size());const int active=int(currentDocument().activeFrameIndex());if(!timelineGesture_.kind && !loopTrackDrag_ && !layerLabelWidth_.dragging && timelineLastActiveFrame_!=currentDocument().frame().id){if(currentPlayback().playing){
      // Aseprite showCel semantics: once a playing cel reaches an edge,
      // move it to the middle, leaving room for the following half-page.
      const auto metrics=timelineScrollMetrics(l,visual.size());const int width=timelineFrameWidth()*uiScale;
      const int left=(active-currentView().frames)*width-currentView().frameRemainder;
      if(left<=0||left+width>metrics.width){const int scroll=std::max(0,active*width-std::max(0,(metrics.width-width)/2));currentView().frames=scroll/width;currentView().frameRemainder=scroll%width;}
    }else if(active<currentView().frames){currentView().frames=active;currentView().frameRemainder=0;}else if(active>=currentView().frames+columns){currentView().frames=active-columns+1;currentView().frameRemainder=0;}}timelineLastActiveFrame_=currentDocument().frame().id;layoutTimelineScrollBars(l,visual.size());
    // Paging can introduce a partially visible edge column. Mount and later
    // index cells with the post-scroll stride, never the previous page width.
    columns=timelineColumns(l,visual.size());

    while(frameHeaders_.size()<std::size_t(columns)){const auto col=frameHeaders_.size();auto b=timelineButton(U"",[this,col]{currentDocument().selectFrameHeader(currentDocument().timeline().state().frames.at(currentView().frames+col).id,0,currentPlayback().playing);markFrameSelection();refresh(std::getenv("MOONSPRITE_TIMELINE_REFRESH_REFERENCE")?RefreshScope::All:static_cast<RefreshScope>(unsigned(RefreshScope::Canvas)|unsigned(RefreshScope::Timeline)|unsigned(RefreshScope::Tools)|unsigned(RefreshScope::Commands)));});b->skinStyle="timeline-row";

      b->pointerPress=[this,col](const ui::MouseMessage& mouse){beginTimelineGesture(2,-1,currentView().frames+int(col),mouse);};

      b->doubleClickLeftOnly=true;b->doubleClick=[this,col]{openFramePropertiesFor(currentView().frames+col);};

      b->context=[this,col]{const auto id=currentDocument().timeline().state().frames.at(currentView().frames+col).id;if(std::find(currentDocument().selectedFrames().begin(),currentDocument().selectedFrames().end(),id)==currentDocument().selectedFrames().end())currentDocument().selectFrameHeader(id,0,currentPlayback().playing);markFrameSelection();contextFrameId_=id;refresh();showLayerContextMenu(2);};frameHeaders_.push_back(b);}

    for(std::size_t col=0;col<frameHeaders_.size();++col){auto b=frameHeaders_[col];const int index=currentView().frames+int(col);const bool shown=columnShown(2) && !timelineHidden_ && int(col)<columns && index<int(frames.size());b->setParentPainted();b->timelineVisible=shown;b->setTransparent(columnFloating(2) || pending_!=Pending::None);b->hoverRepaint=[this]{invalidateTimelineGrid();};b->paletteViewport=[this]{return timelineFrameViewport(true);};b->setVisible(shown);b->setEnabled(pending_==Pending::None);if(shown){const auto n=std::to_string(index+1);b->caption=std::u32string(n.begin(),n.end());b->centerCaption=true;b->active=frames[index].id==currentDocument().frame().id || selectedFrames.count(frames[index].id)!=0;b->timelineSelected=currentView().guides && currentView().frameSelection && selectedFrames.count(frames[index].id)!=0;placeCell(b,toDisplay(gfx::Rect(x+timelineLabelWidth()+int(col)*timelineFrameWidth(),y+timelineHeaderOffset(),timelineFrameWidth(),timelineHeaderHeight())).offset(-currentView().frameRemainder,0));}}

    while(frameCells_.size()<std::size_t(columns*capacity)){const auto slot=frameCells_.size();auto b=timelineButton(U"",[this,slot]{const auto rc=uiLogical(clientBounds());const auto l=columnLayout(rc,2);const int cols=timelineColumns(l);selectTimelineCel(currentView().layers+slot/cols,currentView().frames+slot%cols);});b->skinStyle="timeline-row";b->timelineCel=true;b->context=[this,slot]{const auto rc=uiLogical(clientBounds());const auto l=columnLayout(rc,2);const int cols=timelineColumns(l);if(const auto* cel=TimelineRows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_).cel(currentView().layers+slot/cols,currentView().frames+slot%cols)){prepareCelContext(cel->id);showLayerContextMenu(3);}};frameCells_.push_back(b);}

    const auto maskVisualSlots=maskTimelineVisualSlots();
    MaskVisualSelection maskSelection(maskVisualSlots);
    const std::unordered_set<std::string_view> selectedMaskRows(formal.maskRows.begin(),formal.maskRows.end());
    std::unordered_map<std::string_view,std::unordered_set<std::string_view>> selectedEmptyFrames;
    if(currentView().guides&&currentView().maskSlots.empty())
      for(const auto& slot:currentView().virtualSlots)selectedEmptyFrames[slot.rowId].insert(slot.frameId);
    const auto emptySlotSelected=[&](const std::string& row,const std::string& frame){
      const auto found=selectedEmptyFrames.find(row);
      return found!=selectedEmptyFrames.end()&&found->second.count(frame)!=0;
    };
    const bool ordinaryMaskContext=currentView().maskSlots.empty()&&formal.maskRows.empty()&&currentDocument().activeMaskId().empty();
    const bool visibleMaskRows=[&]{
      if(timelineHidden_||!columnShown(2))return false;
      for(int row=0;row<capacity&&row+currentView().layers<visual.size();++row)
        if(visual.mask(row+currentView().layers))return true;
      return false;
    }();
    if(visibleMaskRows&&ordinaryMaskContext){
      for(const auto& id:formal.cels)
        if(const auto* cel=currentDocument().timeline().findCelById(id))maskSelection.columns.insert(cel->frameId);
    }
    for(std::size_t slot=0;slot<frameCells_.size();++slot){auto b=frameCells_[slot];const int row=int(slot)/columns,col=int(slot)%columns,index=currentView().frames+col;const bool shown=columnShown(2) && !timelineHidden_ && row<capacity && row+currentView().layers<visual.size() && index<int(frames.size());b->setParentPainted();b->timelineVisible=shown;b->setTransparent(columnFloating(2) || pending_!=Pending::None);b->hoverRepaint=[this]{invalidateTimelineGrid();};b->paletteViewport=[this]{return timelineFrameViewport();};b->setVisible(shown);b->setEnabled(pending_==Pending::None);b->pointerPress=[this,row,col](const ui::MouseMessage& mouse){beginTimelineGesture(3,row+currentView().layers,col+currentView().frames,mouse);};
    b->doubleClickLeftOnly=true;
    b->doubleClick=[this,row,col]{
      if(pending_!=Pending::None)return;
      const int targetRow=row+currentView().layers,targetColumn=col+currentView().frames;
      const TimelineRows rows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_);
      if(rows.mask(targetRow))return;
      const auto* cel=rows.cel(targetRow,targetColumn);
      const auto* layer=rows.layer(targetRow);
      if(!cel||!layer)return;
      const auto id=cel->id;
      showCelProperties(id);
    };if(shown){
    const int documentRow=row+currentView().layers;
    const auto& rowId=visual.at(documentRow)->id;
    const auto& frameId=frames[index].id;
    const auto* cel=visual.cel(documentRow,index);
    const bool maskRow=visual.mask(documentRow);
    const auto* mask=maskRow?maskLookup.resolve(visual.owner(documentRow),frameId):nullptr;
    b->timelineMaskCell=maskRow;b->timelineMaskMarkerSelected=false;b->timelineCel=mask||celHasContent(cel);
    b->iconSkin=&toolIcons_;b->icon="";
    b->active=(!currentDocument().hasSelectedGroups()&&rowId==currentDocument().layer().id)||
      currentDocument().selectedGroupId()==rowId||frameId==currentDocument().frame().id;
    b->timelineSelected=currentView().maskSlots.empty()&&currentView().guides&&
      (cel?timelineSelectedCels_.count(cel->id)!=0:emptySlotSelected(rowId,frameId));
    if(!maskRow&&!ordinaryMaskContext)b->active=frameId==currentDocument().frame().id;
    if(maskRow){
      const auto owner=visual.owner(row+currentView().layers);
      const bool rowSelected=currentView().guides&&currentDocument().selectedFrames().empty()&&selectedMaskRows.count(owner)!=0;
      const bool cellSelected=maskSelection.contains(owner,frames[index].id);
      const bool frameSelected=currentView().guides&&selectedFrames.count(frames[index].id)!=0;
      const bool current=mask&&currentDocument().activeMaskId()==mask->id&&frames[index].id==currentDocument().frame().id;
      const bool selectedColumn=maskSelection.columns.count(frames[index].id)!=0;
      const bool enabledFrame=!currentPlayback().playing||!frames[index].disabled;
      b->icon="";b->timelineSelected=currentView().guides&&cellSelected;
      b->timelineMaskMarkerSelected=rowSelected||frameSelected||cellSelected||current;
      b->active=rowSelected||frameSelected||cellSelected||(enabledFrame&&(current||selectedColumn||frames[index].id==currentDocument().frame().id));
      if(!enabledFrame)b->active=false;
    }placeCell(b,toDisplay(gfx::Rect(x+timelineLabelWidth()+col*timelineFrameWidth(),y+timelineRowsOffset()+row*timelineRowHeight(),timelineFrameWidth(),timelineRowHeight())).offset(-currentView().frameRemainder,-currentView().layerRemainder));}}

    for(std::size_t slot=0;slot<frameCells_.size();++slot){const auto b=frameCells_[slot];const int row=int(slot)/columns,col=int(slot)%columns;const timeline::Cel* cel=b->timelineVisible?visual.cel(row+currentView().layers,currentView().frames+col):nullptr;bindTimelineThumbnail(slot,cel);if(b->timelineVisible&&visual.mask(row+currentView().layers)){const auto* m=maskLookup.resolve(visual.owner(row+currentView().layers),currentDocument().timeline().state().frames[currentView().frames+col].id);b->icon="";b->timelineCel=bool(m);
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

    const int toolbarY=y+timelineHeaderOffset()-UiSpacing::iconSize-UiSpacing::related;
    const auto propertiesBounds=toDisplay(gfx::Rect(rc.x+l.workX+l.workW-20,toolbarY,15,15));if(layerProperties_->bounds()!=propertiesBounds)layerProperties_->setBounds(propertiesBounds);

    place(layerLabelSeparator_,layerLabelSeparatorBounds());layerLabelSeparator_->setVisible(columnShown(2)&&!timelineHidden_);layerLabelSeparator_->setEnabled(pending_==Pending::None);

    layerHeaderOpacity_->setVisible(false);

    const auto layerDock=docking_.groups[docking_.groupOf(2)].dock;
    const bool hideSideActions=layerSideDockAutoHide_&&!timelineHidden_&&(layerDock==panels::Dock::Left||layerDock==panels::Dock::Right);
    for(std::size_t i=0;i<timelineInactive_.size();++i){auto b=timelineInactive_[i];gfx::Rect at;

      if(i<5)at={x+int(i)*14,toolbarY,15,15};

      else if(i<8)at={x+4*14+15+uiGap+int(i-5)*14,toolbarY,15,15};

      else if(i<10)at={rc.x+l.workX+l.workW-48+int(i-8)*14,toolbarY,15,15};

      else at={x+int(i-10)*12,y+timelineHeaderOffset(),12,timelineHeaderHeight()};

      if(i>=10){b->setParentPainted();b->timelineVisible=columnShown(2)&&!timelineHidden_;b->setTransparent(columnFloating(2)||pending_!=Pending::None);b->timelineImmediate=true;b->hoverRepaint=[this]{invalidateTimelineGrid();};}
      place(b,toDisplay(at));b->setVisible(columnShown(2) && !timelineHidden_ && (i<8||i>=10) && !(hideSideActions&&i>=6&&i<10));b->setEnabled(i>=10?pending_==Pending::None:enabledTimelineAction(i));if(i>=10)b->active=false;if(i==5)b->active=onion_.enabled;if(i==2){b->active=currentPlayback().playing;b->icon=currentPlayback().playing?"playback-pause":"playback-play";}

    }

    if(timelineInactive_.size()>=13){
      std::vector<std::string> roots;const auto& state=currentDocument().timeline().state();
      for(const auto& group:state.groups)if(!group.parentGroupId)roots.push_back(group.id);
      for(const auto& layer:state.layers)if(!layer.groupId)roots.push_back(layer.id);
      const bool visible=roots.empty()||std::any_of(roots.begin(),roots.end(),[this](const auto& id){return visibilityValue(id);});
      const bool locked=!roots.empty()&&std::all_of(roots.begin(),roots.end(),[this](const auto& id){return lockValue(id);});
      const auto linkedRows=autoLinkVisibleTargets();const bool linked=!linkedRows.empty()&&std::all_of(linkedRows.begin(),linkedRows.end(),[this](const auto& id){return autoLinkValue(id);});
      timelineInactive_[10]->icon=visible?"eye":"eyeOff";timelineInactive_[10]->active=false;timelineInactive_[10]->timelineSelected=false;
      timelineInactive_[11]->icon=locked?"lock":"unlock";timelineInactive_[11]->active=false;timelineInactive_[11]->timelineSelected=false;
      timelineInactive_[12]->icon=linked?"animation-auto-link-on":"animation-auto-link-off";timelineInactive_[12]->active=false;timelineInactive_[12]->timelineSelected=false;
    }

    const auto quick=layerquick::visible(layerQuickActions_,[this](const std::string& id){return menuCommands_.connected(id);});

    const int quickRight=x+l.workW-2*timelinePanelInset-UiSpacing::iconSize;
    const auto trackLeft=loopTrackViewport().x;
    const auto trackRight=std::int64_t(trackLeft)+std::int64_t(currentDocument().timeline().state().frames.size())*timelineFrameWidth()*uiScale-std::int64_t(currentView().frames)*timelineFrameWidth()*uiScale-currentView().frameRemainder;
    const auto coveredByTrack=[&](int buttonX){return !timelineHidden_&&loopTrackHeight()>0&&trackRight>toDisplay(gfx::Rect(buttonX,toolbarY,1,1)).x;};

    for(std::size_t i=0;i<layerQuickButtons_.size();++i){auto b=layerQuickButtons_[i];const int buttonX=quickRight-int(quick.size()-i)*14;const bool shown=columnShown(2)&&!hideSideActions&&i<quick.size() && !coveredByTrack(buttonX) && toDisplay(gfx::Rect(buttonX,toolbarY,15,15)).x>=(timelineHidden_?toDisplay(gfx::Rect(x,y,1,1)).x:timelineInactive_[7]->bounds().x2()+uiGap*uiScale);b->setVisible(shown);if(shown){const auto id=quick[i].id;b->icon=layerquick::find(id)->icon;b->columnHeaderAction=true;place(b,toDisplay(gfx::Rect(buttonX,toolbarY,15,15)));b->setEnabled(pending_==Pending::None && menuCommands_.enabled(id));}}

    layerQuickSettings_->columnHeaderAction=true;place(layerQuickSettings_,toDisplay(gfx::Rect(quickRight,toolbarY,15,15)));layerQuickSettings_->setVisible(columnShown(2)&&!coveredByTrack(quickRight));layerQuickSettings_->setEnabled(pending_==Pending::None);

    layoutHiddenTimelineRows();
    layoutLayerContentIcons();
    if(priorLabelWidth!=timelineLabelWidth()){layoutLayers();return;}

    const bool enabled=pending_==Pending::None;

    for(auto b:{layerProperties_}){b->setEnabled(enabled && (!formal.layers.empty()||currentDocument().hasSelectedGroups()));b->setVisible(false);}



  }

double Editor::canvasScale() const {return currentView().zoom*canvasBackingScale;}

bool Editor::modalControl(ui::Widget* w) const {
    if(w&&w->id()=="extension-export-option")return pending_==Pending::StaticExport||pending_==Pending::GifExport;
    if(w&&w->id()=="curve-channel-tab")return pending_==Pending::ColorAdjustment;
    if(w&&w->id()=="anti-alias-control")return pending_==Pending::AntiAlias;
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

    if(w==preferenceNavBar_ || w==preferenceContentBar_ || w==errorScrollBar_ || w==dialogClose_ || w==saveBeforeClose_ || w==discard_ || w==keep_ || w==paletteInput_ || w==layerOpacityRange_ || w==layerBlendMode_ || w==layerDescription_ || w==layerDisplayColor_ || w==layerNoColor_ || w==loopDirection_ || w==loopRepeat_ || w==replaceScopeButton_ || w==replacePreviewButton_ || w==replaceRememberButton_ || w==importSheetPreview_ || w==importSheetChoose_ || w==importSheetFit_ || w==importSheetLayout_ || w==importSheetPartial_ || w==importSheetPadding_ || w==gifRange_ || w==gifDirection_ || w==gifTrim_ || w==exportFormatButton_ || w==exportOpenFolderButton_ || w==sheetName_ || w==sheetSplitLayers_ || w==sheetSplitLoops_ || w==sheetFile_ || w==sheetOpenAfter_ || w==sheetLocation_ || w==sheetLivePreview_ || w==sheetValue_ || w==sheetPreview_ || w==exportScaleInput_ || w==exportTrimButton_ || w==exportSelectionButton_ || w==resizeDetect_ || w==resizeLock_ || w==resizeMethod_ || w==adjustmentPreview_ || w==adjustmentColorize_ || std::find(adjustmentToneButtons_.begin(),adjustmentToneButtons_.end(),w)!=adjustmentToneButtons_.end() || w==curveEditor_ || w==curveChannelButton_ || w==curveResetButton_ || w==curveDeleteButton_ || w==extractNameInput_ || std::find(extractModeButtons_.begin(),extractModeButtons_.end(),w)!=extractModeButtons_.end())return true;

    if(std::find(paletteSavePreview_.begin(),paletteSavePreview_.end(),w)!=paletteSavePreview_.end())return true;

    if(w==exportFilename_ || w==exportLocation_)return true;for(auto field:layerPresetColors_)if(w==field)return true;for(auto row:preferenceColorRows_)if(w==row.first||w==row.second)return true;for(auto row:preferenceScaleRows_)if(w==row.first||w==row.second)return true;for(auto row:preferenceSizeRows_)if(w==row.width||w==row.height||w==row.remove)return true;

    if(w==exportPresets_.choices || w==exportPresets_.name || w==exportPresets_.save || w==exportPresets_.remove)return true;

    if(w==exportScaleBar_||w==exportLayerButton_ || std::find(exportScaleButtons_.begin(),exportScaleButtons_.end(),w)!=exportScaleButtons_.end())return true;

    auto contains=[w](const auto& items){return std::any_of(items.begin(),items.end(),[w](auto item){return item==w;});};

    return w==preferenceApply_ || contains(preferenceTabs_) || contains(preferenceFields_) || contains(checkerboardFields_) || contains(preferenceRows_) || contains(loopInputs_) || contains(replaceInputs_) || contains(replaceSample_) || contains(importSheetInputs_) || contains(gifInputs_) || contains(sheetButtons_) || contains(sheetPages_) || contains(sheetLayouts_) || contains(resizeInputs_) || contains(adjustmentInputs_) || contains(adjustmentSliders_);

  }

gfx::Rect Editor::timelineScrollPaintBounds(const Layout& layout) const {
    return uiPhysical({layout.workX,layout.layerTop+loopToolbarTop,layout.workW,
                       std::max(0,layout.bottom-layout.layerTop-loopToolbarTop)});
  }

void Editor::invalidateTimelineGrid() {

    timelinePaintCacheValid_=false;

    const auto l=columnLayout(uiLogical(clientBounds()),2);
    invalidateRect(timelineScrollPaintBounds(l).offset(bounds().origin()));
    // Grid material extends under the shared border. Its damage must also
    // repaint the opaque tracks, otherwise grid lines replace their pixels.
    for(auto bar:{timelineHorizontal_,timelineVertical_})if(bar&&bar->isVisible())bar->invalidate();

  }

bool Editor::timelineBorderHit(gfx::Point point) const {

    for(const auto& outline:timelineOutlines()){auto material=skin_.selectionMaterialBounds(uiPhysical(outline.border).offset(outline.offset));material.offset(bounds().x,bounds().y);if(outline.clip.contains(point) && skin_.selectionContains(material,point))return true;}return false;

  }

bool Editor::timelineCellEdgeHit(gfx::Point point) const {
 if(!timelineFrameViewport().contains(point))return false;
 for(const auto* cell:frameCells_)if(cell->timelineVisible&&cell->timelineSelected){const auto box=timelineCellMaterialBounds(*cell);auto inside=box;inside.shrink(uiScale);if(box.contains(point)&&!inside.contains(point))return true;}
 return false;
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
 // Resolve the stable row ID once on right press. A refresh can scroll/rebind
 // pooled widgets before release; never open a second menu from that new row.
 if(kind==1&&mouse.right()){TimelineRows rows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_);if(!rows.mask(row)){if(const auto* node=rows.at(row)){const auto id=node->id;prepareLayerContext(id);showLayerContextMenu(1);}return;}}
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
 else if(kind==2){d.anchor=state.frames[column].id;d.canMove=!d.mode&&has(d.snapshot.frames,d.anchor)&&(outline||d.copy||d.right||timelineBorderHit(mouse.position()));if(d.mode)currentDocument().selectFrameHeader(d.anchor,d.mode,currentPlayback().playing);else if(!d.canMove)currentDocument().selectFrameHeader(d.anchor,0,currentPlayback().playing);currentView().virtualSlots.clear();currentView().virtualAnchor.reset();markFrameSelection();}
 else{d.pointerAnchor=visual.slot(row,column);const auto* cel=visual.cel(row,column);const bool virtualSelected=has(currentView().virtualSlots,*d.pointerAnchor);bool selected=cel?has(d.snapshot.selection.cels,cel->id):virtualSelected;if(d.mode==2&&selected)d.mode=1;const bool boundary=outline||timelineBorderHit(mouse.position())||timelineCellEdgeHit(mouse.position());if(!cel&&virtualSelected&&!d.mode&&boundary)cel=visual.mixedAnchor(*d.pointerAnchor,d.snapshot.selection.cels);if(cel)d.anchor=cel->id;d.canMove=cel&&(d.copy||selectionDragIntent(mouse.left(),mouse.right(),d.mode!=0,boundary,selected));if(!d.canMove&&!d.mode)selectTimelineSlot(row,column);else if(d.copy&&!selected)selectTimelineSlot(row,column);currentView().frameSelection=false;}
 const auto viewport=timelineFrameViewport();
 d.originPointerColumn=currentView().frames+int(std::floor(double(mouse.position().x-viewport.x+currentView().frameRemainder)/(timelineFrameWidth()*uiScale)));
 d.originPointerRow=currentView().layers+int(std::floor(double(mouse.position().y-viewport.y+currentView().layerRemainder)/(timelineRowHeight()*uiScale)));
 d.minRow=int(state.layers.size());d.maxRow=-1;d.minColumn=int(state.frames.size());d.maxColumn=-1;if(d.canMove&&kind==3)for(const auto& id:currentDocument().timelineSelection().cels)if(const auto* c=currentDocument().timeline().findCelById(id)){int r=int(currentDocument().timeline().layerIndex(c->layerId)),col=visual.frameIndex(c->frameId);d.minRow=std::min(d.minRow,r);d.maxRow=std::max(d.maxRow,r);d.minColumn=std::min(d.minColumn,col);d.maxColumn=std::max(d.maxColumn,col);}
 timelineSelectionIdentity_=currentDocument().identity();currentView().guides=true;paletteFocused_=false;requestFocus();if(manager())manager()->setCapture(this,true);d.starting=false;timelineScrollTimer_.start();refresh(std::getenv("MOONSPRITE_TIMELINE_REFRESH_REFERENCE")?RefreshScope::All:static_cast<RefreshScope>(unsigned(RefreshScope::Canvas)|unsigned(RefreshScope::Timeline)|unsigned(RefreshScope::Tools)|unsigned(RefreshScope::Commands)));
}

void Editor::updateTimelineGesture(gfx::Point pointer,bool copy,bool scrolling){
 auto& d=timelineGesture_;if(!d.kind)return;if(d.identity!=currentDocument().identity()){finishTimelineGesture(true);return;}
 const bool wasMoved=d.moved,wasCopy=d.copy,wasAfter=d.after;
 const int oldRow=d.targetRow,oldColumn=d.targetColumn;
 const int oldScrollRow=currentView().layers,oldScrollColumn=currentView().frames;
 d.pointer=pointer;d.copy=copy&&!d.right;if(!d.moved&&std::hypot(double(pointer.x-d.origin.x),double(pointer.y-d.origin.y))<4)return;d.moved=true;
 const auto l=columnLayout(uiLogical(bounds()),2);const auto at=uiLogical(gfx::Rect(pointer.x-bounds().x,pointer.y-bounds().y,1,1)).origin();const auto& s=currentDocument().timeline().state();TimelineRows visual(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_);if(!visual.size()||s.frames.empty())return;const int columns=timelineColumns(l,visual.size()),capacity=timelineCapacity(l,visual.size());
 if(scrolling){if(d.kind!=1){if(at.x<l.workX+20+timelineLabelWidth())currentView().frames=std::max(0,currentView().frames-1);else if(at.x>=l.workX+timelinePanelInset+timelineLabelWidth()+columns*timelineFrameWidth()-15)currentView().frames=std::min(std::max(0,int(s.frames.size())-columns),currentView().frames+1);}if(d.kind!=2){if(at.y<l.layerTop+timelineRowsOffset()+timelineRowHeight())currentView().layers=std::max(0,currentView().layers-1);else if(at.y>=l.layerTop+timelineRowsOffset()+capacity*timelineRowHeight()-timelineRowHeight())currentView().layers=std::min(std::max(0,visual.size()-capacity),currentView().layers+1);}}
 const auto frameViewport=d.kind==1?gfx::Rect{}:timelineFrameViewport(false,visual.size());
 const double rowAt=(double(at.y-l.layerTop-timelineRowsOffset())+double(currentView().layerRemainder)/uiScale)/timelineRowHeight();d.targetRow=std::clamp(currentView().layers+int(std::floor(rowAt)),0,visual.size()-1);d.targetColumn=std::clamp(currentView().frames+int(std::floor((double(at.x-l.workX-5-timelineLabelWidth())+double(currentView().frameRemainder)/uiScale)/timelineFrameWidth())),0,d.kind==3&&d.canMove?9999:int(s.frames.size())-1);const double fraction=rowAt-std::floor(rowAt);d.after=d.kind==1?fraction>=.5:(pointer.x-frameViewport.x+currentView().frameRemainder)%(timelineFrameWidth()*uiScale)>=timelineFrameWidth()*uiScale/2;
 if(d.kind==2){const int offset=pointer.x-frameViewport.x+currentView().frameRemainder+currentView().frames*timelineFrameWidth()*uiScale;if(offset>=int(s.frames.size())*timelineFrameWidth()*uiScale)d.after=true;else if(offset<0)d.after=false;}
 auto realTarget=std::move(d.realTargetCel);
 auto rowDrop=std::move(d.rowDrop);
 d.realTargetCel.clear();d.rowDrop.reset();
 if(d.kind==4&&d.canMove){d.maskDrop.reset();d.maskPlacements.clear();if(visual.mask(d.targetRow)){const auto target=std::make_pair(visual.owner(d.targetRow),s.frames[d.targetColumn].id);std::vector<Document::MaskSlotKey> sources;for(const auto& key:d.masks)if(timeline::directMask(s,key.first,key.second))sources.push_back(key);d.maskPlacements=currentDocument().mapAttachedMaskBlock(sources,{visual.owner(d.row),s.frames[d.column].id},target);if(!d.maskPlacements.empty())d.maskDrop=target;}}

 if(d.kind==1&&d.canMove){using K=LayerPanelDropTarget::Kind;const auto* node=visual.at(d.targetRow);auto drop=LayerPanelDropTarget{node->kind==LayerPanelKind::Group?(fraction<.15?K::Above:fraction>=.85?K::Below:K::Inside):(d.after?K::Below:K::Above),node->kind,node->id};const auto viewport=timelineRowViewport();if(pointer.y<viewport.y||rowAt+currentView().layers<0)drop={K::Top,LayerPanelKind::Layer,{}};else if(pointer.y>=viewport.y2()||rowAt+currentView().layers>=visual.size())drop={K::Bottom,LayerPanelKind::Layer,{}};
  bool blocked=false;if(drop.kind!=K::Top&&drop.kind!=K::Bottom){if(node->kind==LayerPanelKind::Layer&&!d.copy&&std::find(currentDocument().timelineSelection().layers.begin(),currentDocument().timelineSelection().layers.end(),node->id)!=currentDocument().timelineSelection().layers.end())blocked=true;std::optional<std::string> parent=node->kind==LayerPanelKind::Group?std::optional<std::string>(node->id):visual.layer(d.targetRow)->groupId;std::set<std::string> seen;while(parent&&seen.insert(*parent).second){if(std::find(currentDocument().selectedGroupIds().begin(),currentDocument().selectedGroupIds().end(),*parent)!=currentDocument().selectedGroupIds().end()){blocked=true;break;}const auto* g=currentDocument().findGroup(*parent);parent=g?g->parentGroupId:std::nullopt;}}if(!blocked)d.rowDrop=drop;
 }
 if(d.canMove&&d.kind==3){
  const auto* anchor=currentDocument().timeline().findCelById(d.anchor);
  if(anchor&&d.pointerAnchor&&d.maxRow>=d.minRow){
   const int ar=int(currentDocument().timeline().layerIndex(anchor->layerId)),ac=visual.frameIndex(anchor->frameId);
   const int pointerColumn=currentView().frames+int(std::floor(double(pointer.x-frameViewport.x+currentView().frameRemainder)/(timelineFrameWidth()*uiScale)));
   const int pointerRow=currentView().layers+int(std::floor(double(pointer.y-frameViewport.y+currentView().layerRemainder)/(timelineRowHeight()*uiScale)));
   const int desiredRow=d.row+pointerRow-d.originPointerRow;
   const auto* candidate=visual.mixedTarget(*anchor,*d.pointerAnchor,std::clamp(desiredRow,0,visual.size()-1),ac);
   if(candidate){
    const int dr=std::clamp(int(currentDocument().timeline().layerIndex(candidate->layerId))-ar,-d.minRow,int(s.layers.size())-1-d.maxRow);
    const int dc=std::clamp(pointerColumn-d.originPointerColumn,-d.minColumn,9999-d.maxColumn);
    d.targetColumn=ac+dc;d.targetRow=visual.index(s.layers[ar+dr].id);
    if(const auto* target=currentDocument().timeline().findCel(s.layers[ar+dr].id,s.frames[std::min(d.targetColumn,int(s.frames.size())-1)].id))d.realTargetCel=target->id;
   }
  }
 }

 const bool scrolled=oldScrollRow!=currentView().layers||oldScrollColumn!=currentView().frames;
 if(wasMoved&&!scrolled&&wasCopy==d.copy){
  if(d.kind==1&&d.canMove&&oldRow==d.targetRow&&
     ((!rowDrop&&!d.rowDrop)||(rowDrop&&d.rowDrop&&rowDrop->kind==d.rowDrop->kind&&rowDrop->id==d.rowDrop->id)))return;
  if(oldColumn==d.targetColumn&&((d.kind==2&&(!d.canMove||wasAfter==d.after))||
     (d.kind==3&&oldRow==d.targetRow&&realTarget==d.realTargetCel)))return;
 }

 if(!d.canMove){if(d.kind==4){
  // Rebuild from the press snapshot so dragging back shrinks the range.
  auto keys=d.mode?d.masks:std::vector<std::pair<std::string,std::string>>{};
  int target=d.targetRow;if(!visual.mask(target)){int best=d.row;for(int r=std::min(d.row,target);r<=std::max(d.row,target);++r)if(visual.mask(r)&&std::abs(r-target)<std::abs(best-target))best=r;target=best;}
  // Legacy selection stores membership separately from insertion order.
  std::set<Document::MaskSlotKey> selected(keys.begin(),keys.end());
  for(int r=std::min(d.row,target);r<=std::max(d.row,target);++r){
   if(!visual.mask(r))continue;
   const auto owner=visual.owner(r);
   for(int c=std::min(d.column,d.targetColumn);c<=std::max(d.column,d.targetColumn);++c){
    const auto [slot,added]=selected.emplace(owner,s.frames[c].id);
    if(added)keys.push_back(*slot);
   }
  }
  selectMaskTimelineRow(target,d.targetColumn,0,&keys);
 }else if(d.kind==2){currentDocument().selectFrameHeader(d.anchor,0,true);currentDocument().selectFrameHeader(s.frames[d.targetColumn].id,2,currentPlayback().playing);markFrameSelection();}else if(d.kind==3)selectTimelineSlot(d.targetRow,d.targetColumn,0,visual.rectangle(d.row,d.column,d.targetRow,d.targetColumn));}
 if(scrolled||!d.canMove)layoutLayers();
 invalidateTimelineGrid();
}

void Editor::finishTimelineGesture(bool cancel){
 if(!timelineGesture_.kind)return;
 NativePointerFrame::cancel(*this);
 const auto d=std::exchange(timelineGesture_,{});
 timelineScrollTimer_.stop();if(hasCapture())releaseMouse();if(d.identity!=currentDocument().identity())return;const auto& s=currentDocument().timeline().state();TimelineRows visual(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_);
 if(cancel){if(currentDocument().restoreAnimationSelection(d.snapshot)&&!d.snapshot.sessionSelection){currentView().virtualSlots=d.virtualSlots;currentView().virtualAnchor=d.virtualAnchor;currentView().maskSlots=d.masks;currentView().maskAnchor=d.maskAnchor;}}
 else if(d.canMove&&d.moved){currentPlayback().playing=false;currentPlayback().loop={};if(d.kind==4){if(d.maskDrop)try{reportMaskTransfer(currentDocument().moveAttachedMasks(d.masks,{visual.owner(d.row),s.frames[d.column].id},*d.maskDrop));}catch(const std::exception& e){showSaveError(e);}}else if(d.kind==1){if(d.rowDrop)currentDocument().moveLayerPanelRows(*d.rowDrop,d.copy);}else if(d.kind==2){try{if(d.copy)currentDocument().copyTimelineFrames(s.frames[d.targetColumn].id,d.after);else currentDocument().moveSelectedFrames(s.frames[d.targetColumn].id,d.after);}catch(const std::exception& e){showSaveError(e);}}else{const auto* source=currentDocument().timeline().findCelById(d.anchor);const auto* target=currentDocument().timeline().findCelById(d.realTargetCel);if(source&&target){std::vector<std::pair<std::string,int>> groupTargets;const int rd=visual.index(target->layerId)-visual.index(source->layerId),cd=d.targetColumn-visual.frameIndex(source->frameId);for(const auto& slot:d.virtualSlots){const auto* node=visual.at(visual.index(slot.rowId)+rd);if(node&&node->kind==LayerPanelKind::Group)groupTargets.push_back({node->id,visual.frameIndex(slot.frameId)+cd});}try{currentDocument().moveTimelineCels(d.anchor,d.realTargetCel,d.copy,d.targetColumn);std::vector<TimelineSlot> groups;const auto& frames=currentDocument().timeline().state().frames;for(const auto& group:groupTargets)if(group.second>=0&&group.second<int(frames.size()))groups.push_back({group.first,frames[group.second].id});currentView().virtualSlots=groups;currentView().virtualAnchor=groups.empty()?std::nullopt:std::optional<TimelineSlot>(groups.back());}catch(const std::exception& e){showSaveError(e);}}}}
 else if(!d.moved){if(d.kind==4&&d.canMove)selectMaskTimelineRow(d.row,d.column,d.mode);else if(d.kind==1&&!d.mode){if(const auto* n=visual.at(visual.index(d.anchor)))currentDocument().selectTimelineRow(*n);}else if(d.kind==2&&!d.mode&&!(d.right&&d.canMove)){currentDocument().selectFrameHeader(d.anchor,0,currentPlayback().playing);markFrameSelection();}else if(d.kind==3&&!(d.right&&d.canMove)){if(d.altClick&&!d.anchor.empty()&&visual.layer(d.row)){currentDocument().selectTimelineCelContent(d.anchor,d.addContent);selectionCommandOverride_=true;currentTools().selectionTool=true;selectionPropertiesActive_=true;}else selectTimelineSlot(d.row,d.column,d.mode);}}
 currentView().guides=true;currentView().frameSelection=!currentDocument().selectedFrames().empty();if(!cancel&&d.canMove&&d.moved)refresh();else refresh(std::getenv("MOONSPRITE_TIMELINE_REFRESH_REFERENCE")?RefreshScope::All:static_cast<RefreshScope>(unsigned(RefreshScope::Canvas)|unsigned(RefreshScope::Timeline)|unsigned(RefreshScope::Tools)|unsigned(RefreshScope::Commands)));if(!cancel&&d.right&&!d.moved){if(d.kind==1){prepareLayerContext(d.anchor);showLayerContextMenu(1);}else if(d.kind==3&&!d.anchor.empty()){prepareCelContext(d.anchor);showLayerContextMenu(3);}else if(d.kind==2)showLayerContextMenu(2);}if(currentPlayback().playing&&!cancel){currentDocument().restoreTimelineSelection({},{});currentView().virtualSlots.clear();currentView().virtualAnchor.reset();currentView().frameSelection=false;refresh(std::getenv("MOONSPRITE_TIMELINE_REFRESH_REFERENCE")?RefreshScope::All:static_cast<RefreshScope>(unsigned(RefreshScope::Canvas)|unsigned(RefreshScope::Timeline)|unsigned(RefreshScope::Tools)|unsigned(RefreshScope::Commands)));}
}

bool Editor::beginTimelineOutline(const ui::MouseMessage& mouse){
 if(advancedActive())return false;int floating=topFloatingColumnAt(mouse.position());if(floating>=0&&floating!=2)return false;bool selectedInterior=false;if(mouse.right()&&(!currentDocument().timelineSelection().cels.empty()||!currentDocument().selectedFrames().empty()))for(const auto& outline:timelineOutlines()){auto box=uiPhysical(outline.border).offset(outline.offset);box.offset(bounds().origin());if(outline.clip.contains(mouse.position())&&box.contains(mouse.position())){selectedInterior=true;break;}}
 if(!documentOpen_||!columnShown(2)||pending_!=Pending::None||timelineGesture_.kind||(!mouse.left()&&!mouse.right())||(!timelineBorderHit(mouse.position())&&!timelineCellEdgeHit(mouse.position())&&!selectedInterior))return false;const auto l=columnLayout(uiLogical(bounds()),2);const auto at=uiLogical(gfx::Rect(mouse.position().x-bounds().x,mouse.position().y-bounds().y,1,1)).origin();const auto& s=currentDocument().timeline().state();TimelineRows rows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_);if(!rows.size()||s.frames.empty())return false;int row=std::clamp(currentView().layers+int(std::floor((double(at.y-l.layerTop-timelineRowsOffset())+double(currentView().layerRemainder)/uiScale)/timelineRowHeight())),0,rows.size()-1),column=std::clamp(currentView().frames+int(std::floor((double(at.x-l.workX-5-timelineLabelWidth())+double(currentView().frameRemainder)/uiScale)/timelineFrameWidth())),0,int(s.frames.size())-1);
 if(!currentView().maskSlots.empty()){
  int bestRow=-1,bestColumn=-1,distance=std::numeric_limits<int>::max();for(const auto& slot:currentView().maskSlots){const int r=rows.index(TimelineRows::maskRowId(slot.first)),c=rows.frameIndex(slot.second);if(r<0||c<0)continue;const int next=std::abs(r-row)+std::abs(c-column);if(next<distance){distance=next;bestRow=r;bestColumn=c;}}
  if(bestRow<0)return false;beginTimelineGesture(4,bestRow,bestColumn,mouse,true);
 }
 else if(!currentDocument().timelineSelection().cels.empty()||!currentView().virtualSlots.empty()){int distance=std::numeric_limits<int>::max(),bestRow=-1,bestColumn=-1;auto consider=[&](const TimelineSlot& slot){int r=rows.index(slot.rowId),c=rows.frameIndex(slot.frameId);if(r<0||c<0)return;int next=std::abs(r-row)+std::abs(c-column);if(next<distance){distance=next;bestRow=r;bestColumn=c;}};for(const auto& slot:currentView().virtualSlots)consider(slot);for(const auto& id:currentDocument().timelineSelection().cels)if(const auto* c=currentDocument().timeline().findCelById(id))consider({c->layerId,c->frameId});if(bestRow<0)return false;beginTimelineGesture(3,bestRow,bestColumn,mouse,true);}
 else if(!currentDocument().selectedFrames().empty())beginTimelineGesture(2,-1,column,mouse,true);else if(!currentDocument().timelineSelection().layers.empty()||currentDocument().hasSelectedGroups())beginTimelineGesture(1,row,-1,mouse,true);else return false;return timelineGesture_.kind!=0;
}

std::vector<Editor::TimelineOutline> Editor::timelineOutlines(const TimelineRows* paintRows)const{
 std::vector<TimelineOutline> out;if(!documentOpen_||!columnShown(2)||!currentView().guides)return out;
 const bool noSelection=currentDocument().timelineSelection().cels.empty() && currentView().virtualSlots.empty() && currentView().maskSlots.empty() && timelineGesture_.virtualSlots.empty() && timelineGesture_.maskPlacements.empty() &&
   std::none_of(layerRows_.begin(),layerRows_.end(),[](const auto* b){return b->timelineSelected;}) &&
   std::none_of(frameHeaders_.begin(),frameHeaders_.end(),[](const auto* b){return b->timelineSelected;});
 const bool emptyReference=smoke_ && _wgetenv(L"MOONSPRITE_EMPTY_SELECTION_REFERENCE");
 if(noSelection && !emptyReference)return out;
 const auto& state=currentDocument().timeline().state();
 std::optional<TimelineRows> ownedRows;
 if(!paintRows)ownedRows.emplace(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_);
 const auto& visual=paintRows?*paintRows:*ownedRows;
 const auto l=columnLayout(uiLogical(bounds()),2);const int rows=std::max(0,std::min(timelineCapacity(l,visual.size()),visual.size()-currentView().layers)),cols=timelineHidden_?0:std::max(0,std::min(timelineColumns(l,visual.size()),int(state.frames.size())-currentView().frames));const int x=l.workX+timelinePanelInset,y=l.layerTop+timelineHeaderOffset();
 const auto rowViewport=timelineRowViewport(visual.size());
 const auto frameViewport=timelineFrameViewport(false,visual.size());
 const auto frameHeaderViewport=timelineFrameViewport(true,visual.size());
 auto add=[&](gfx::Rect box,gfx::Point offset,gfx::Rect clip){box.shrink(1);clip.enlarge(2*uiScale);auto material=skin_.selectionMaterialBounds(uiPhysical(box).offset(offset));material.offset(bounds().x,bounds().y);out.push_back({box,paletteMousePosition_&&clip.contains(*paletteMousePosition_)&&skin_.selectionContains(material,*paletteMousePosition_),offset,clip});};
 for(int r=0;r<rows;){if(r>=int(layerRows_.size())||!layerRows_[r]->timelineSelected){++r;continue;}int first=r;while(r<rows&&r<int(layerRows_.size())&&layerRows_[r]->timelineSelected)++r;add({x+timelineNameOffset(),y+timelineHeaderHeight()+first*timelineRowHeight(),timelineLabelWidth()-timelineNameOffset()+cols*timelineFrameWidth()+1,(r-first)*timelineRowHeight()+1},{0,-currentView().layerRemainder},rowViewport);}
 for(int c=0;c<cols;){if(c>=int(frameHeaders_.size())||!frameHeaders_[c]->timelineSelected){++c;continue;}int first=c;while(c<cols&&c<int(frameHeaders_.size())&&frameHeaders_[c]->timelineSelected)++c;add({x+timelineLabelWidth()+first*timelineFrameWidth(),y,(c-first)*timelineFrameWidth()+1,rows*timelineRowHeight()+timelineHeaderHeight()+1},{-currentView().frameRemainder,0},frameHeaderViewport|frameViewport);}
 // Mask rows are separated by owner rows. Outline each contiguous selected run
 // through the same material, physical-coordinate and alpha-hit pipeline.
 const auto maskVisualSlots=maskTimelineVisualSlots();
 const MaskVisualSelection maskSelection(maskVisualSlots);
 if(!maskVisualSlots.empty())for(int r=0;r<rows;++r)if(visual.mask(r+currentView().layers)){
  const auto owner=visual.owner(r+currentView().layers);
  auto selected=[&](int c){return maskSelection.contains(owner,state.frames[c+currentView().frames].id);};
  for(int c=0;c<cols;){if(!selected(c)){++c;continue;}const int first=c;while(c<cols&&selected(c))++c;add({x+timelineLabelWidth()+first*timelineFrameWidth(),y+timelineHeaderHeight()+r*timelineRowHeight(),(c-first)*timelineFrameWidth()+1,timelineRowHeight()+1},{-currentView().frameRemainder,-currentView().layerRemainder},frameViewport);}
 }
 const auto& d=timelineGesture_;const bool moving=d.kind==3&&d.canMove&&d.moved;
 const auto* anchor=moving?currentDocument().timeline().findCelById(d.anchor):nullptr;
 const auto* target=moving?currentDocument().timeline().findCelById(d.realTargetCel):nullptr;
 const int dr=anchor&&target?int(currentDocument().timeline().layerIndex(target->layerId))-int(currentDocument().timeline().layerIndex(anchor->layerId)):0;
 const int dc=anchor&&target?d.targetColumn-visual.frameIndex(anchor->frameId):0;
 const int visualDelta=anchor&&target?visual.index(target->layerId)-visual.index(anchor->layerId):0;
 const int columns=timelineHidden_?0:timelineColumns(l,visual.size());int top=visual.size(),bottom=-1,left=10000,right=-1;
 const auto include=[&](int row,int col){if(row<0||row>=visual.size()||col<0||col>9999)return;top=std::min(top,row);bottom=std::max(bottom,row);left=std::min(left,col);right=std::max(right,col);};
 for(const auto& slot:currentView().virtualSlots){const int row=visual.index(slot.rowId)+visualDelta;if(!moving||(visual.at(row)&&visual.at(row)->kind==LayerPanelKind::Group))include(row,visual.frameIndex(slot.frameId)+dc);}
 if(currentView().maskSlots.empty())for(const auto& id:currentDocument().timelineSelection().cels)if(const auto* cel=currentDocument().timeline().findCelById(id)){
  const int row=int(currentDocument().timeline().layerIndex(cel->layerId))+dr;if(row>=0&&row<int(state.layers.size()))include(visual.index(state.layers[row].id),visual.frameIndex(cel->frameId)+dc);
 }
 if(bottom>=0&&columns>0)add({x+timelineLabelWidth()+(left-currentView().frames)*timelineFrameWidth(),y+timelineHeaderHeight()+(top-currentView().layers)*timelineRowHeight(),(right-left+1)*timelineFrameWidth()+1,(bottom-top+1)*timelineRowHeight()+1},{-currentView().frameRemainder,-currentView().layerRemainder},frameViewport);
 if(noSelection&&emptyReference&&!out.empty())throw std::runtime_error("Empty timeline selection produced an outline");return out;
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

      return !(timelineGesture_.kind&&timelineGesture_.canMove&&timelineGesture_.moved) && paletteMousePosition_ && button->bounds().contains(*paletteMousePosition_);

    };

    // Transparent hit widgets ask their parent to repaint this same composite.

    // Their temporarily hidden flag during laf's background pass is not layout visibility.

    // Viewports are immutable during this synchronous composition. Input keeps
    // its live callbacks; paint reuses one clip per control category.
    const auto paintLayout=columnLayout(uiLogical(clientBounds()),2);
    const bool insertion=timelineGesture_.kind && timelineGesture_.kind!=3 && timelineGesture_.canMove && timelineGesture_.moved;
    // Conservative union of every scrollbar combination, including minimum
    // viewports and selection overhang. Loop track has already painted above.
    const int gridX=paintLayout.workX+timelinePanelInset,rowY=paintLayout.layerTop+timelineRowsOffset();
    const int gridRight=gridX+std::max(std::max(1,paintLayout.workW-2*timelinePanelInset)+6,timelineLabelWidth()+6);
    const int gridBottom=rowY+std::max(1,paintLayout.bottom-rowY-6)+6;
    auto coarseMaterial=uiPhysical(gfx::Rect(gridX,rowY-timelineHeaderHeight(),gridRight-gridX,gridBottom-rowY+timelineHeaderHeight()));
    coarseMaterial.enlarge(2*uiScale);
    const bool compareEarly=smoke_ && _wgetenv(L"MOONSPRITE_GRID_EARLY_REFERENCE");
    if(!insertion && !gfx::Rect(coarseMaterial).offset(-bounds().origin()).intersects(g.getClipBounds()) && !compareEarly &&
       !(smoke_ && _wgetenv(L"MOONSPRITE_GRID_DAMAGE_REFERENCE"))){g.restoreClip();return;}
    const auto& doc=currentDocument();
    const TimelineRows paintRows(doc.timeline(),doc.collapsedGroupIds(),!timelineHidden_);
    const auto paintMetrics=timelineScrollMetrics(paintLayout,paintRows.size());
    const auto rowViewport=toDisplay(gfx::Rect(paintLayout.workX+timelinePanelInset,paintLayout.layerTop+timelineRowsOffset(),paintMetrics.viewportWidth/uiScale,paintMetrics.height/uiScale));
    auto frameViewport=rowViewport;
    if(timelineHidden_){frameViewport.x=frameViewport.x2();frameViewport.w=0;}
    else{frameViewport.x+=timelineLabelWidth()*uiScale;frameViewport.w=std::max(0,frameViewport.w-timelineLabelWidth()*uiScale);}
    auto headerViewport=frameViewport;
    if(timelineHidden_)headerViewport.h=0;
    else{headerViewport.y-=timelineHeaderHeight()*uiScale;headerViewport.h=timelineHeaderHeight()*uiScale;}
    auto material=[&](gfx::Rect box,bool header=false){return box;};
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

    const int activeColumn=int(doc.activeFrameIndex())-currentView().frames;
    const auto& activeMask=doc.activeMaskId();
    const bool maskFocus=!activeMask.empty()||!currentView().maskSlots.empty()||
                         !doc.timelineSelection().maskRows.empty();
    constexpr int inactiveEmphasis=77;
    const auto inactiveColor=timelineEmphasisInk(skin_,false);
    const int timelineColumnsForPaint=timelineColumns(paintLayout,paintRows.size());
    const bool playing=currentPlayback().playing;
    const bool frameFocusSuppressed=!playing&&currentView().frameSelection&&currentView().guides;
    const bool cellDrag=timelineGesture_.kind==3&&timelineGesture_.canMove&&timelineGesture_.moved;
    const auto cellEmphasis=[&](int row,int column,bool currentRow){
      if(cellDrag)return inactiveEmphasis;
      const auto slot=std::size_t(row*timelineColumnsForPaint+column);
      const bool selected=!playing&&currentView().guides&&(
        (slot<frameCells_.size()&&frameCells_[slot]->timelineSelected)||
        (column>=0&&column<int(frameHeaders_.size())&&frameHeaders_[column]->timelineSelected)||
        (row>=0&&row<int(layerRows_.size())&&layerRows_[row]->timelineSelected));
      return selected||(!frameFocusSuppressed&&currentRow&&column==activeColumn)?255:inactiveEmphasis;
    };
    std::unordered_set<std::string> contextRows,contextFrames;
    if(currentView().guides){
      for(const auto& id:doc.selectedFrames())contextFrames.insert(id);
      for(std::size_t row=0;row<layerRows_.size();++row)if(layerRows_[row]->timelineVisible&&layerRows_[row]->timelineSelected)if(const auto* node=paintRows.at(currentView().layers+int(row)))contextRows.insert(node->id);
      for(const auto& id:doc.timelineSelection().cels)if(const auto* cel=doc.timeline().findCelById(id)){contextRows.insert(cel->layerId);contextFrames.insert(cel->frameId);}
      for(const auto& slot:currentView().virtualSlots){contextRows.insert(slot.rowId);contextFrames.insert(slot.frameId);}
      for(const auto& slot:currentView().maskSlots){contextRows.insert(TimelineRows::maskRowId(slot.first));contextFrames.insert(slot.second);}
    }
    const auto ordinaryRowIsCurrent=[&](const timeline::Layer* layer){
      return layer&&!doc.hasSelectedGroups()&&layer->id==doc.layer().id&&(!maskFocus||currentPlayback().playing);
    };
    const auto maskIsCurrent=[&](const std::string& id){
      return !activeMask.empty()&&id==activeMask;
    };

    // Header is opaque even when the timeline-row material has transparent pixels.
    const gfx::Rect headerBand(rowMaterial.x,headerMaterial.y,headerMaterial.x2()-rowMaterial.x,headerMaterial.h);
    g.fillRect(skin_["timelineBackground"],gfx::Rect(headerBand).offset(-bounds().origin()));
    using GridCell=std::pair<gfx::Rect,gfx::Rect>; // complete geometry, visible clip
    std::vector<GridCell> gridCells;
    for(const auto* cells:{&layerRows_,&layerEyes_,&layerLocks_,&layerAutoLinks_,&layerContentIcons_,&frameHeaders_,&frameCells_})
      for(auto cell:*cells)if(cell->timelineVisible){auto r=timelineCellMaterialBounds(*cell);r.offset(-bounds().origin());if(cells==&layerRows_)r.w=std::max(0,r.w-cell->timelineCaptionRightPadding*uiScale);if(r.w>0)gridCells.push_back({r,gfx::Rect(cells==&frameHeaders_?headerMaterial:cells==&frameCells_?frameMaterial:rowMaterial).offset(-bounds().origin())});}
    for(std::size_t i=10;i<timelineInactive_.size();++i)if(timelineInactive_[i]->timelineVisible){
      auto r=timelineInactive_[i]->bounds();r.offset(-bounds().origin());gridCells.push_back({r,gfx::Rect(headerBand).offset(-bounds().origin())});
    }
    if(!timelineHidden_){const int x=rowViewport.x-bounds().x+36*uiScale;const int width=headerViewport.x-bounds().x-x;if(width>0)gridCells.push_back({{x,headerViewport.y-bounds().y,width,headerViewport.h},gfx::Rect(headerBand).offset(-bounds().origin())});}
    bool uniformCellBackground=false;
    if(!std::getenv("MOONSPRITE_TIMELINE_CELL_BACKGROUND_REFERENCE")){
      const auto rowPatch=skin_.assets.patches.find("timeline.row"),gridPatch=skin_.assets.patches.find("timeline.grid");
      if(rowPatch!=skin_.assets.patches.end()&&gridPatch!=skin_.assets.patches.end()){
        const auto& rowBitmap=*rowPatch->second.bitmap;const auto& gridBitmap=*gridPatch->second.bitmap;
        const auto fill=gridBitmap.pixels[(gridBitmap.height/2)*gridBitmap.width+gridBitmap.width/2];
        uniformCellBackground=(fill>>24)==255&&std::all_of(rowBitmap.pixels.begin(),rowBitmap.pixels.end(),[&](auto color){return color==fill;});
        for(int y=gridPatch->second.top;uniformCellBackground&&y<gridBitmap.height-gridPatch->second.bottom;++y)
          for(int x=gridPatch->second.left;x<gridBitmap.width-gridPatch->second.right;++x)if(gridBitmap.pixels[y*gridBitmap.width+x]!=fill){uniformCellBackground=false;break;}
      }
    }
    // Keep vector identity and slot index instead of copying vectors and searching
    // them again for every painted control. Preserve the original paint order.
    for(const auto* buttons:{&layerRows_,&layerEyes_,&layerLocks_,&layerAutoLinks_,&layerContentIcons_,&timelineInactive_,&frameHeaders_,&frameCells_,&hiddenCelThumbnails_,&hiddenMaskThumbnails_,&hiddenMaskLinks_})for(std::size_t slot=0;slot<buttons->size();++slot) {
      auto b=(*buttons)[slot];
      const bool header=buttons==&frameHeaders_||buttons==&timelineInactive_;
      if(buttons==&timelineInactive_&&slot<10)continue;

      if(!b->timelineVisible)continue;

      auto box=timelineCellMaterialBounds(*b);box.offset(-bounds().x,-bounds().y);

      auto materialBox=box;materialBox.w+=uiScale;materialBox.h+=uiScale;

      if(!materialBox.intersects(g.getClipBounds()))continue;

      b->timelineBackgroundHover=backgroundHover(b);

      const auto material=header?headerMaterial:buttons==&frameCells_?frameMaterial:rowMaterial;
      if(referenceClip && b->paletteViewport && material!=timelineMaterialViewport(b->paletteViewport(),header))
        throw std::runtime_error("Timeline shared paint clip differs from live callback");
      g.saveClip();if(b->paletteViewport)g.clipRect(gfx::Rect(material).offset(-bounds().origin()));

      const int col=buttons==&timelineInactive_?-1:buttons==&frameCells_?int(slot)%timelineColumnsForPaint:header?int(slot):-1;
      const int row=header?-1:buttons==&frameCells_?int(slot)/timelineColumnsForPaint:buttons==&layerContentIcons_?int(slot)/6:int(slot);
      const auto* node=row>=0?paintRows.at(currentView().layers+row):nullptr;
      const auto& framesForContext=doc.timeline().state().frames;
      const bool context=(node&&contextRows.count(node->id))||(col>=0&&currentView().frames+col<int(framesForContext.size())&&contextFrames.count(framesForContext[currentView().frames+col].id));
      const bool savedActive=b->active,savedHover=b->timelineBackgroundHover;
      if(context&&buttons!=&layerContentIcons_){b->active=true;b->timelineBackgroundHover=false;}
      b->paintTimelineContent(g,{0,0,box.w/uiScale,box.h/uiScale},box.origin(),
                              buttons==&frameCells_&&!timelineThumbnailSize()?0:255,false,buttons==&frameCells_&&uniformCellBackground);
      b->active=savedActive;b->timelineBackgroundHover=savedHover;

      if(timelineThumbnailSize()){

        if(buttons==&frameCells_){if(slot<thumbnailBindings_.size() && thumbnailBindings_[slot].image){const auto& image=thumbnailBindings_[slot].image;const int size=timelineThumbnailSize()*uiScale;const gfx::Rect target(box.x+(box.w-size)/2,box.y+(box.h-size)/2,size,size);ui::Paint paint;paint.blendMode(os::BlendMode::SrcOver);g.drawSurface(image.get(),gfx::Rect(0,0,size,size),target,os::Sampling(),&paint);}}

      }

      if(buttons==&frameHeaders_){const auto index=currentView().frames+int(slot);if(index<int(currentDocument().timeline().state().frames.size())&&currentDocument().timeline().state().frames[index].disabled){UiPaintScale scale(g);const auto rc=uiLogical(box);toolIcons_.draw(g,"frame-disabled",{rc.x+1+(rc.w-1-9)/2,rc.y+1+(rc.h-1-9)/2,9,9},true);}}

      g.restoreClip();

    }

    // Content and its frame share the same origin. Compose the original
    // perimeter after content, before the cell grid; never repair it with lines.
    {
      const auto layout=columnLayout(uiLogical(clientBounds()),2);
      const int top=layout.layerTop+timelineHeaderOffset();
      const auto column=columnFrame(2);
      const int bottom=columnFloating(2)?ColumnChrome::workspaceBounds(column,true).y2():layout.bottom-timelinePanelInset;
      const gfx::Rect frame(layout.workX+timelinePanelInset,top,std::max(0,layout.workW-2*timelinePanelInset),std::max(0,bottom-top));
      auto border=uiPhysical(frame);gfx::Region perimeter(border);auto inside=border;inside.shrink(uiScale);perimeter-=gfx::Region(inside);
      g.saveClip();g.clipRegion(perimeter);{UiPaintScale scale(g);skin_.draw(g,"timeline.grid",frame);}g.restoreClip();
    }

    // Adjacent canonical linked slots reuse the user's original ball as a

    // 3/1/3 horizontal nine-slice. Only visible content receives a marker.
    // Thumbnail and hidden timelines never draw these dots. Avoid resolving
    // every visible linked surface when the entire pass has no output.
    // One source-material grid layer: junction alpha is written once, never
    // accumulated or overwritten by neighbouring opaque edge segments.
    if(!gridCells.empty()){
      gfx::Rect area;for(const auto& cell:gridCells){const auto& r=cell.first;area|=gfx::Rect(r.x,r.y,r.w+uiScale,r.h+uiScale);}
      struct GridCache{std::vector<GridCell> cells;std::shared_ptr<const SkinBitmap> bitmap;int scale=0;gfx::Rect area;os::SurfaceRef surface;};
      static thread_local GridCache cache;
      const auto bitmap=skin_.assets.patches.at("timeline.cell").bitmap;
      if(cache.cells!=gridCells||cache.bitmap!=bitmap||cache.scale!=uiScale){
        std::vector<timeline::Pixel> pixels(std::size_t(area.w)*area.h);
        gfx::Rect visibleClip;
        auto write=[&](int x,int y,timeline::Pixel color){
          const auto offset=std::size_t(y-area.y)*area.w+(x-area.x);
          for(int row=0;row<uiScale;++row)for(int col=0;col<uiScale;++col)if(visibleClip.contains(gfx::Point(x+col,y+row)))pixels[offset+std::size_t(row)*area.w+col]=color;
        };
        const auto& b=*bitmap;const auto horizontal=b.pixels[b.width/2],vertical=b.pixels[(b.height/2)*b.width];
        for(const auto& cell:gridCells){const auto& r=cell.first;visibleClip=cell.second;for(int x=r.x;x<=r.x2();x+=uiScale){write(x,r.y,horizontal);write(x,r.y2(),horizontal);}for(int y=r.y;y<=r.y2();y+=uiScale){write(r.x,y,vertical);write(r.x2(),y,vertical);}}
        for(const auto& cell:gridCells){const auto& r=cell.first;visibleClip=cell.second;write(r.x,r.y,b.pixels[0]);write(r.x2(),r.y,b.pixels[b.width-1]);write(r.x,r.y2(),b.pixels[(b.height-1)*b.width]);write(r.x2(),r.y2(),b.pixels.back());}
        if(!cache.surface||cache.area.size()!=area.size())cache.surface=os::instance()->makeRgbaSurface(area.w,area.h);
        uploadRgbaRegion(*cache.surface,pixels.data(),area.w,area.h,area.w);
        cache.cells=gridCells;cache.bitmap=bitmap;cache.scale=uiScale;cache.area=area;
      }
      if(smoke_)for(const auto& cell:gridCells){const auto& r=cell.first;if(!cell.second.contains(r.origin()))continue;const auto c=cache.surface->getPixel(r.x-area.x,r.y-area.y);if(gfx::geta(c)!=int(bitmap->pixels[0]>>24))throw std::runtime_error("Timeline junction alpha differs from original material");}
      g.saveClip();g.clipRect(gfx::Rect(rowMaterial|headerMaterial).offset(-bounds().origin()));
      ui::Paint blend;blend.blendMode(os::BlendMode::SrcOver);
      g.drawSurface(cache.surface.get(),{0,0,area.w,area.h},area,os::Sampling(),&blend);g.restoreClip();
    }

    if((!timelineHidden_ && !timelineThumbnailSize()) ||
       (smoke_ && _wgetenv(L"MOONSPRITE_LINK_PASS_REFERENCE"))) {

      g.saveClip();g.clipRect(gfx::Rect(frameMaterial).offset(-bounds().origin()));

      {UiPaintScale scale(g,gfx::Point(-currentView().frameRemainder,-currentView().layerRemainder));const auto l=columnLayout(uiLogical(bounds()),2);

      const int columns=timelineColumns(l,paintRows.size());

      // One immutable row view per composition, shared by all visible runs.
      const auto& visual=paintRows;
      const int rows=std::min(timelineCapacity(l,visual.size()),visual.size()-currentView().layers);

      const auto& frames=currentDocument().timeline().state().frames;

      const int visible=std::min(columns,int(frames.size())-currentView().frames);

      const int cellWidth=timelineFrameWidth();
      const int gridX=l.workX+timelinePanelInset+timelineLabelWidth();
      const int markerX=gridX+(cellWidth-7)/2+1;
      // Exact supplied two-state material, including the partially transparent
      // corner pixels; no recoloring or opacity multiplier.
      const auto paintMarker=[&](const char* material,gfx::Rect marker,bool dot,int emphasis){
        const auto state=std::string(material)+(emphasis==255?"":"-dark");
        skin_.draw(g,skin_.assets.patches.count(state)?state:material,marker,dot);
      };
      const auto paintRun=[&](int first,int last,int y,int row,bool currentRow){
        const gfx::Rect marker(markerX+first*cellWidth,y,7+(last-first)*cellWidth,7);
        const bool dot=first==last;
        const char* material=dot?"timeline.dot":"timeline.linked-dot";
        if(dot){
          paintMarker(material,marker,dot,cellEmphasis(row,first,currentRow));
          return;
        }
        // Paint disjoint portions so linked markers never stack translucent pixels.
        const auto piece=[&](int x,int end,int opacity){
          if(end<=x)return;
          g.saveClip();
          g.clipRect({x,marker.y,end-x,marker.h});
          paintMarker(material,marker,false,opacity);
              g.restoreClip();
        };
        for(int column=first;column<=last;++column){
          const int left=gridX+column*cellWidth;
          piece(std::max(left,marker.x),std::min(left+cellWidth,marker.x2()),cellEmphasis(row,column,currentRow));
        }
      };
      for(int row=0;!timelineHidden_&&!timelineThumbnailSize()&&row<rows;++row){
        const int index=row+currentView().layers;
        const int y=l.layerTop+timelineRowsOffset()+row*timelineRowHeight()+1+(timelineRowHeight()-7)/2;
        if(visual.mask(index)){
          std::map<std::string,std::vector<int>> groups;
          const auto owner=visual.owner(index);
          for(int col=0;col<visible;++col)
            if(const auto* mask=timeline::resolvedMask(doc.timeline().state(),owner,frames[currentView().frames+col].id))
              groups[mask->id].push_back(col);
          for(const auto& [id,linked]:groups){
            const bool currentRow=maskIsCurrent(id);
            for(std::size_t n=0;n<linked.size();){
              const int first=linked[n++];
              if(n>1){
                const int previous=linked[n-2];
                const gfx::Rect connector(markerX+previous*cellWidth+7,y+2,(first-previous)*cellWidth-7,3);
                g.fillRect(inactiveColor,connector);
              }
              while(n<linked.size()&&linked[n]==linked[n-1]+1)++n;
              paintRun(first,linked[n-1],y,row,currentRow);
            }
          }
          continue;
        }
        const auto* layer=visual.layer(index);
        if(!layer)continue;
        const bool currentRow=ordinaryRowIsCurrent(layer);
        for(int col=0;col<visible;){
          const int first=col++;
          const auto* cel=doc.timeline().findCel(layer->id,frames[currentView().frames+first].id);
          if(!cel||!celHasContent(cel))continue;
          const auto a=doc.timeline().resolveSurface(cel->id);
          if(a.source)while(col<visible){
            const auto* next=doc.timeline().findCel(layer->id,frames[currentView().frames+col].id);
            if(!next)break;
            const auto b=doc.timeline().resolveSurface(next->id);
            if(!b.source||a.source->id!=b.source->id)break;
            ++col;
          }
          paintRun(first,col-1,y,row,currentRow);
        }
      }

    }

      }g.restoreClip();

    if(timelineGesture_.kind && timelineGesture_.canMove && timelineGesture_.moved && timelineGesture_.kind!=3&&timelineGesture_.kind!=4){
      const auto l=columnLayout(uiLogical(bounds()),2);const auto& d=timelineGesture_;
      if(d.kind==1 && d.rowDrop){
        using K=LayerPanelDropTarget::Kind;
        const auto drop=d.rowDrop->kind;
        const int row=d.targetRow-currentView().layers;
        const auto viewport=rowViewport;
        const int left=(l.workX+timelinePanelInset+timelineNameOffset())*uiScale;
        const int right=(l.workX+timelinePanelInset+timelineLabelWidth()+std::min(timelineColumnsForPaint,int(currentDocument().timeline().state().frames.size())-currentView().frames)*timelineFrameWidth())*uiScale-currentView().frameRemainder;
        int y=(l.layerTop+timelineRowsOffset()+row*timelineRowHeight())*uiScale-currentView().layerRemainder;
        if(drop==K::Inside)y+=timelineRowHeight()*uiScale/2;
        else if(drop==K::Below)y+=timelineRowHeight()*uiScale;
        else if(drop==K::Top)y=viewport.y-bounds().y;
        else if(drop==K::Bottom)y=std::min(viewport.y2()-bounds().y,(l.layerTop+timelineRowsOffset()+(paintRows.size()-currentView().layers)*timelineRowHeight())*uiScale-currentView().layerRemainder);
        paintLayerInsertion(*this,skin_,g,left,right,y);
      }else if(d.kind!=1){
        const int col=d.targetColumn-currentView().frames+(d.after?1:0);const int px=(l.workX+timelinePanelInset+timelineLabelWidth()+col*timelineFrameWidth())*uiScale-currentView().frameRemainder;
        const int top=(l.layerTop+timelineHeaderOffset())*uiScale,bottom=(l.layerTop+timelineRowsOffset()+std::min(timelineCapacity(l,paintRows.size()),paintRows.size()-currentView().layers)*timelineRowHeight())*uiScale;
        paintFrameInsertion(*this,skin_,g,px,top,bottom);
      }
    }

    if(gifDropTargetIndex_){
      const auto grid=timelineFrameViewport(true)|timelineFrameViewport();const auto body=timelineFrameViewport();
      const auto placement=std::dynamic_pointer_cast<TimelineGifPlacement>(getProperty(TimelineGifPlacement::key));
      const bool futureFrame=*gifDropTargetIndex_>=int(currentDocument().timeline().state().frames.size());
      const int x=grid.x+(*gifDropTargetIndex_-currentView().frames)*timelineFrameWidth()*uiScale-currentView().frameRemainder;
      const int y=body.y+((placement?placement->row:currentView().layers)-currentView().layers)*timelineRowHeight()*uiScale-currentView().layerRemainder;
      if(placement&&!placement->intoLayer()){
        const auto viewport=timelineRowViewport();
        const int left=(paintLayout.workX+timelinePanelInset+timelineNameOffset())*uiScale;
        const int columns=std::max(1,std::min(timelineColumnsForPaint,std::max(int(currentDocument().timeline().state().frames.size()),*gifDropTargetIndex_+1)-currentView().frames));
        const int right=(paintLayout.workX+timelinePanelInset+timelineLabelWidth()+columns*timelineFrameWidth())*uiScale-currentView().frameRemainder;
        int markerY=y-bounds().y;
        if(placement->target.kind==LayerPanelDropTarget::Kind::Inside)markerY-=timelineRowHeight()*uiScale/2;
        else if(placement->target.kind==LayerPanelDropTarget::Kind::Top)markerY=viewport.y-bounds().y;
        else if(placement->target.kind==LayerPanelDropTarget::Kind::Bottom)markerY=std::min(viewport.y2()-bounds().y,markerY);
        // GIF keeps both axes visible: use the same endpoints as layer moves.
        paintLayerInsertion(*this,skin_,g,left,right,markerY);
      }
      g.saveClip();g.clipRect(gfx::Rect(grid.x-8,grid.y-10,grid.w+16,grid.h+20).offset(-bounds().origin()));
      if(futureFrame){
        auto headerClip=timelineFrameViewport(true);headerClip.h+=uiScale; // Shared cell bottom edge lies below the header content viewport.
        g.saveClip();g.clipRect(headerClip.offset(-bounds().origin()));
        TimelineButton preview(font_,skin_,unicodeText(std::to_string(*gifDropTargetIndex_+1)),[]{});
        preview.skinStyle="timeline-row";preview.centerCaption=true;preview.active=placement&&placement->intoLayer();preview.timelineSelected=preview.active;preview.timelineImmediate=true;
        preview.paintTimelineContent(g,{0,0,timelineFrameWidth(),timelineHeaderHeight()},{x-bounds().x,grid.y-bounds().y});
        g.restoreClip();
      }
      const int frameMarkerBottom=std::min(body.y2(),body.y+(std::min(timelineCapacity(paintLayout,paintRows.size()),std::max(0,paintRows.size()-currentView().layers)))*timelineRowHeight()*uiScale-currentView().layerRemainder);
      if(!futureFrame&&(!placement||!placement->intoLayer()))paintFrameInsertion(*this,skin_,g,x-bounds().x,grid.y-bounds().y,frameMarkerBottom-bounds().y);
      g.saveClip();g.clipRect(gfx::Rect(body).offset(-bounds().origin()));
      const gfx::Rect cell(x-bounds().x+uiScale,y-bounds().y+uiScale,(timelineFrameWidth()-1)*uiScale,(timelineRowHeight()-1)*uiScale);
      if(placement&&placement->intoLayer()){UiPaintScale scale(g);skin_.drawSelectionBorder(g,cell,false);}
      g.restoreClip();g.restoreClip();
    }

    for(const auto& outline:timelineOutlines(&paintRows)) {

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
      g.saveClip();g.clipRegion(outside);paintPanelBackdrops(g,true);paintTimelineGrid(g);g.restoreClip();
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

      ColumnChrome::paint(skin_,g,outer,columnFloating(2));

      const int x=ll.workX+timelinePanelInset,y=ll.layerTop+timelineHeaderOffset(),gx=x+timelineLabelWidth();

      const int bottomInset=columnFloating(2)?ll.bottom-ColumnChrome::workspaceBounds(outer,true).y2():timelinePanelInset;
      const gfx::Rect grid(x,y,std::max(0,ll.workW-2*timelinePanelInset),ll.bottom-y-bottomInset);
      // Its perimeter is composited once after row contents in paintTimelineGrid.
      g.saveClip();auto inner=grid;if(!integratedFreeTileInstances())inner.shrink(1);g.clipRect(inner);
      skin_.draw(g,"timeline.grid",grid);g.restoreClip();

      if(timelineHidden_){g.restoreClip();return;}
      // Complete user-supplied cell frames overlap one base pixel. Actual

      // row/header widgets paint the rest; no independent grid extensions.

      // Only the label header and paired-bar corner need scroll metrics.
      // Bound both possible corner positions (with/without either 6px bar)
      // before building TimelineRows for unrelated child background damage.
      const int rowTop=ll.layerTop+timelineRowsOffset();
      const int minRight=x+std::max(1,ll.workW-16),maxRight=x+std::max(1,ll.workW-2*timelinePanelInset);
      const int minBottom=rowTop+std::max(1,ll.bottom-rowTop-12),maxBottom=rowTop+std::max(1,ll.bottom-rowTop-6);
      const gfx::Rect headerDamage(x,y,std::max(36,timelineLabelWidth())+1,timelineHeaderHeight()+1);
      const gfx::Rect cornerDamage(minRight,minBottom,maxRight-minRight+7,maxBottom-minBottom+7);
      const auto damage=g.getClipBounds();
      if(!uiPhysical(headerDamage).intersects(damage) && !uiPhysical(cornerDamage).intersects(damage) && !(smoke_ && _wgetenv(L"MOONSPRITE_BACKGROUND_DAMAGE_REFERENCE"))){g.restoreClip();return;}
      const auto metrics=timelineScrollMetrics(ll);
      g.saveClip();g.clipRect(gfx::Rect(x,y,metrics.viewportWidth/uiScale,timelineHeaderHeight()+metrics.height/uiScale));

      g.restoreClip();

      if(metrics.horizontal && metrics.vertical){
        const auto row=toDisplay(gfx::Rect(ll.workX+timelinePanelInset,ll.layerTop+timelineRowsOffset(),metrics.viewportWidth/uiScale,metrics.height/uiScale));
        if(smoke_ && _wgetenv(L"MOONSPRITE_BACKGROUND_METRICS_REFERENCE") && row!=timelineRowViewport())throw std::runtime_error("Timeline background metrics differ from live viewport");
        paintScrollbarCorner(g,row);
      }

      g.restoreClip();

  }


bool Editor::processTimelineInput(ui::Message* msg){
    if(integratedFreeTileInstances())return processPanelGesture(msg);
    if(pending_==Pending::None&&documentOpen_&&columnShown(2)&&msg->type()==ui::kDoubleClickMessage){
      const auto mouse=static_cast<ui::MouseMessage*>(msg);const auto point=mouse->position();
      const auto body=timelineRowViewport(),header=timelineFrameViewport(true),cells=timelineFrameViewport();
      if(mouse->left()&&(topFloatingColumnAt(point)<0||topFloatingColumnAt(point)==2)&&(body.contains(point)||header.contains(point))){
        TimelineRows rows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_);
        const int row=currentView().layers+(point.y-body.y+currentView().layerRemainder)/(timelineRowHeight()*uiScale);
        const int column=currentView().frames+(point.x-cells.x+currentView().frameRemainder)/(timelineFrameWidth()*uiScale);
        const bool blankRow=body.contains(point)&&row>=rows.size();
        const bool blankColumn=point.x>=cells.x&&column>=int(currentDocument().timeline().state().frames.size());
        if(blankRow||blankColumn){if(timelineGesture_.kind)finishTimelineGesture(true);const auto id=currentDocument().cel().id;showCelProperties(id,smoke_&&_wgetenv(L"MOONSPRITE_CEL_DOUBLE_CLICK_CHECK")?3:0);return true;}
      }
    }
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

    // Utility gestures capture Editor, so a stationary second click can still
    // arrive here before LAF has repicked a child. Route both click events to
    // the visible utility control; rows/cels keep their double-click actions.
    if(pending_==Pending::None&&(msg->type()==ui::kMouseDownMessage||msg->type()==ui::kDoubleClickMessage)){
      auto mouse=static_cast<ui::MouseMessage*>(msg);if(timelineRowViewport().contains(mouse->position()))
      for(auto list:{&layerEyes_,&layerLocks_,&layerAutoLinks_})for(auto button:*list)
      if(button->timelineVisible&&button->isVisible()&&button->isEnabled()&&button->bounds().contains(mouse->position())){
        ui::MouseMessage down(ui::kMouseDownMessage,*mouse,mouse->position());return button->onProcessMessage(&down);
      }
    }
    if(pending_==Pending::None&&columnShown(2)&&msg->type()==ui::kDoubleClickMessage){
      const auto mouse=static_cast<ui::MouseMessage*>(msg);const auto point=mouse->position();
      if(mouse->left()&&timelineFrameViewport().contains(point)&&(topFloatingColumnAt(point)<0||topFloatingColumnAt(point)==2)){
        if(timelineGesture_.kind)finishTimelineGesture(true);
        const auto viewport=timelineFrameViewport();TimelineRows rows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_);
        const int row=currentView().layers+(point.y-viewport.y+currentView().layerRemainder)/(timelineRowHeight()*uiScale);
        const int column=currentView().frames+(point.x-viewport.x+currentView().frameRemainder)/(timelineFrameWidth()*uiScale);
        if(const auto* cel=rows.cel(row,column)){const auto id=cel->id;showCelProperties(id,smoke_&&_wgetenv(L"MOONSPRITE_CEL_DOUBLE_CLICK_CHECK")?3:0);return true;}
      }
      const auto blankArea=timelineRowViewport()|timelineFrameViewport(true);
      if(mouse->left()&&blankArea.contains(point)&&(topFloatingColumnAt(point)<0||topFloatingColumnAt(point)==2)){
        if(timelineGesture_.kind)finishTimelineGesture(true);
        const auto id=currentDocument().cel().id;
        showCelProperties(id,smoke_&&_wgetenv(L"MOONSPRITE_CEL_DOUBLE_CLICK_CHECK")?3:0);return true;
      }
    }
    if(processLoopTrack(msg))return true;

    if(processPanelGesture(msg))return true;

    if(timelineGesture_.kind && !timelineGesture_.starting){

      if(!hasCapture() && (msg->type()==ui::kMouseMoveMessage || msg->type()==ui::kMouseUpMessage || msg->type()==ui::kKeyDownMessage))finishTimelineGesture(true);

      else if(msg->type()==ui::kKeyDownMessage && static_cast<ui::KeyMessage*>(msg)->scancode()==ui::kKeyEsc){finishTimelineGesture(true);return true;}

      else if(msg->type()==ui::kKeyDownMessage || msg->type()==ui::kKeyUpMessage){
        NativePointerFrame::flush(*this);
        timelineGesture_.copy=static_cast<ui::KeyMessage*>(msg)->altPressed()&&!timelineGesture_.right;
        invalidateTimelineGrid();return true;
      }

      else if(msg->type()==ui::kMouseMoveMessage){
        const auto* mouse=static_cast<ui::MouseMessage*>(msg);
        NativePointerFrame::queue(*this,[this,point=mouse->position(),copy=mouse->altPressed()]{if(hasCapture())updateTimelineGesture(point,copy);});
        return true;
      }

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
 std::vector<TimelineSlot> generated;
 if(replacement.empty()){
  if(mode==2){auto anchor=currentView().virtualAnchor;if(!anchor&&!currentDocument().timelineSelection().celAnchor.empty())if(const auto* c=currentDocument().timeline().findCelById(currentDocument().timelineSelection().celAnchor))anchor=TimelineSlot{c->layerId,c->frameId};const int ar=anchor?rows.index(anchor->rowId):-1,ac=anchor?rows.frameIndex(anchor->frameId):-1;generated=ar<0||ac<0?std::vector<TimelineSlot>{*target}:rows.rectangle(ar,ac,row,column);}
  else if(mode==1){
   generated=currentView().virtualSlots;
   for(const auto& id:currentDocument().timelineSelection().cels)if(const auto* c=currentDocument().timeline().findCelById(id))generated.push_back({c->layerId,c->frameId});
   auto at=std::find(generated.begin(),generated.end(),*target);if(at==generated.end())generated.push_back(*target);else generated.erase(at);
  }else generated={*target};
 }
 const auto& slots=replacement.empty()?generated:replacement;
 currentView().virtualSlots.clear();
 std::vector<std::string> real;
 std::unordered_set<std::string_view> realIds;
 std::unordered_map<int,std::unordered_set<int>> virtualColumns;
 for(const auto& slot:slots){
  const int r=rows.index(slot.rowId),c=rows.frameIndex(slot.frameId);
  if(const auto* cel=rows.cel(r,c)){
   if(realIds.insert(cel->id).second)real.push_back(cel->id);
  }else if(const auto* node=rows.at(r);node&&node->kind==LayerPanelKind::Group&&c>=0&&virtualColumns[r].insert(c).second){
   currentView().virtualSlots.push_back(slot);
  }
 }
 if(!real.empty()){const auto* focus=rows.cel(row,column);currentDocument().selectTimelineCel(focus&&realIds.count(focus->id)?focus->id:real.back(),0,real);}else currentDocument().restoreTimelineSelection({},{});
 if(rows.group(row)){currentDocument().selectTimelineRow(*rows.at(row));auto formal=currentDocument().timelineSelection();formal.cels=real;formal.celAnchor=real.empty()?std::string{}:real.back();currentDocument().restoreTimelineSelection(std::move(formal),{});currentDocument().selectFrame(target->frameId);}
 if(mode!=2)currentView().virtualAnchor=target;currentView().frameSelection=false;timelineSelectionIdentity_=currentDocument().identity();currentView().guides=true;currentPlayback().playing=false;currentPlayback().loop={};
}
}
namespace moon::editor {
gfx::Rect Editor::groupExpandBounds(int row)const{TimelineRows rows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_);const auto* node=rows.at(row);const int slot=row-currentView().layers;if(!node||node->kind!=LayerPanelKind::Group||slot<0||slot>=int(layerRows_.size())||!layerRows_[slot]->timelineVisible)return {};return layerAutoLinks_[slot]->bounds()&timelineRowViewport();}
bool Editor::processGroupExpandGesture(ui::Message* msg){
 auto finish=[&]{groupExpandGesture_.reset();if(hasCapture())releaseMouse();};if(groupExpandIdentity_!=currentDocument().identity()){if(groupExpandGesture_)finish();groupExpandSolo_.clear();groupExpandSoloOriginals_.clear();groupExpandIdentity_=currentDocument().identity();}
 if(groupExpandGesture_&&(!hasCapture()||msg->type()==ui::kFocusLeaveMessage)){finish();return false;}if(groupExpandGesture_&&msg->type()==ui::kMouseUpMessage){finish();return true;}
 if(msg->type()!=ui::kMouseDownMessage&&msg->type()!=ui::kMouseMoveMessage)return false;
 auto m=static_cast<ui::MouseMessage*>(msg);
 if(groupExpandGesture_&&!m->left()){finish();return true;}
 if(!m->left()||pending_!=Pending::None||homeOpen_||!documentOpen_||!columnShown(2)||currentDocument().timeline().state().groups.empty())return false;
 // Legacy binds the gesture to the folder controls of visible rows. Reject
 // other pointer targets before building a timeline hierarchy.
 int slot=-1;
 for(int i=0;i<int(layerAutoLinks_.size());++i){
  const auto* button=layerAutoLinks_[i];
  if(button->timelineVisible&&(button->icon=="folder"||button->icon=="folderOpen")&&button->bounds().contains(m->position())){slot=i;break;}
 }
 if(slot<0)return bool(groupExpandGesture_);
 const TimelineRows rows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_);
 const int row=currentView().layers+slot;
 const auto* node=rows.at(row);
 if(!node||node->kind!=LayerPanelKind::Group||rows.mask(row)||!timelineRowViewport(rows.size()).contains(m->position()))return bool(groupExpandGesture_);
 if(!groupExpandGesture_){const int floating=topFloatingColumnAt(m->position());if((floating>=0&&floating!=2)||timelineBorderHit(m->position()))return false;}
 const auto& hit=node->id;
 auto expanded=[&](const std::string& id){return std::find(currentDocument().collapsedGroupIds().begin(),currentDocument().collapsedGroupIds().end(),id)==currentDocument().collapsedGroupIds().end();};auto apply=[&](const std::string& id,bool value){if(currentDocument().findGroup(id)&&expanded(id)!=value)currentDocument().toggleGroupCollapsed(id);};std::vector<std::string> ids;for(int i=0;i<rows.size();++i)if(!rows.mask(i)&&rows.at(i)->kind==LayerPanelKind::Group)ids.push_back(rows.at(i)->id);
 if(msg->type()==ui::kMouseDownMessage){if(groupExpandGesture_)finish();const bool value=!expanded(hit);auto modifiers=ids;const auto selectedCount=currentDocument().selectedGroupIds().size()+currentDocument().timelineSelection().layers.size();if(selectedCount>1)modifiers.erase(std::remove_if(modifiers.begin(),modifiers.end(),[&](const auto& id){return std::find(currentDocument().selectedGroupIds().begin(),currentDocument().selectedGroupIds().end(),id)==currentDocument().selectedGroupIds().end();}),modifiers.end());if(m->altPressed()){for(const auto& item:groupExpandSoloOriginals_)apply(item.first,item.second);if(groupExpandSolo_==hit){groupExpandSolo_.clear();groupExpandSoloOriginals_.clear();}else{groupExpandSoloOriginals_.clear();for(const auto& id:modifiers)groupExpandSoloOriginals_[id]=expanded(id);for(const auto& id:modifiers)apply(id,id==hit);groupExpandSolo_=hit;}refresh();return true;}if(m->ctrlPressed()){for(const auto& id:modifiers)apply(id,value);refresh();return true;}groupExpandGesture_=GroupExpandGesture{hit,value,{}};requestFocus();manager()->setCapture(this,true);}
 if(groupExpandGesture_){
  auto& drag=*groupExpandGesture_;
  const int start=rows.index(drag.start);
  if(start>=0){
   const int first=std::min(start,row),last=std::max(start,row);
   for(int i=first;i<=last;++i)if(!rows.mask(i)&&rows.at(i)->kind==LayerPanelKind::Group){
    const auto& id=rows.at(i)->id;
    if(!drag.originals.count(id))drag.originals.emplace(id,expanded(id));
   }
   for(const auto& [id,original]:drag.originals){
    const int position=rows.index(id);
    apply(id,position>=first&&position<=last?drag.value:original);
   }
  }
  refresh();return true;
 }
 return false;
}
}
