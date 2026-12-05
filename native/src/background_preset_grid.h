#pragma once
#include "background_preset_load.h"
#include "native_widgets.h"
#include "native_preferences_language.h"
#include "canvas_renderer.h"
#include "os/system.h"
#include "os/surface.h"
#include "ui/message.h"
#include "ui/resize_event.h"
#include "ui/tooltips.h"
namespace moon {
// Same 100% repeating pixels as BackgroundPatternPreview: resizing reveals more
// repeats, and never rescales the tile. The cached surface belongs to the card.
inline std::vector<Pixel> backgroundPresetPreview(const timeline::Surface& tile,int width,int height){
 std::vector<Pixel> pixels(std::size_t(width)*height);
 for(int y=0;y<height;++y)for(int x=0;x<width;++x)pixels[std::size_t(y)*width+x]=tile.pixels[std::size_t(y%tile.height)*tile.width+x%tile.width];
 return pixels;
}
inline void drawBackgroundPresetSelection(ui::Graphics& g,const Skin& skin,gfx::Rect displayBorder,gfx::Point paintOrigin,bool hover){
 const auto material=skin.selectionMaterialBounds(displayBorder);
 // Skin coordinates are display-physical, including odd/negative window origins.
 const auto phase=material.origin()-uiPhysical(uiLogical(material)).origin();
 UiPaintScale scaling(g,phase-paintOrigin);skin.drawSelectionBorder(g,displayBorder,hover);
}
class BackgroundPresetCard final:public PixelButton {
 timeline::Surface tile_;gfx::Rect border_;os::SurfaceRef preview_;int previewSize_=0;bool selected_=false,borderHover_=false;
public:
 std::function<void()> focusCard;std::function<void(int)> scroll;
 BackgroundPresetCard(const PixelFont& font,const Skin& skin,std::u32string title,timeline::Surface tile,std::function<void()> action)
 :PixelButton(font,skin,std::move(title),std::move(action)),tile_(std::move(tile)){}
 void frame(gfx::Rect border){const auto material=skin_.selectionMaterialBounds(border);border_=gfx::Rect(border).offset(-material.origin());setBounds(material);}
 void select(bool value){if(selected_!=value){selected_=value;invalidate();}}
 gfx::Rect frame()const{return gfx::Rect(border_).offset(bounds().origin());}
 bool borderHit(gfx::Point display)const{return skin_.selectionContains(skin_.selectionMaterialBounds(frame()),display);}
 bool activationContains(gfx::Point point)const{return (!paletteViewport||paletteViewport().contains(point))&&(frame().contains(point)||(selected_&&borderHit(point)));}
 bool onProcessMessage(ui::Message* message)override{
  if(message->type()==ui::kFocusEnterMessage&&focusCard)focusCard();
  if(message->type()==ui::kMouseWheelMessage&&scroll){scroll(static_cast<ui::MouseMessage*>(message)->wheelDelta().y);return true;}
  if(message->type()==ui::kMouseMoveMessage||message->type()==ui::kMouseDownMessage||message->type()==ui::kMouseUpMessage){
   const auto point=static_cast<ui::MouseMessage*>(message)->position();const bool hover=selected_&&borderHit(point);
   if(hover!=borderHover_){borderHover_=hover;invalidate();}
   if(message->type()==ui::kMouseDownMessage&&(!static_cast<ui::MouseMessage*>(message)->left()||!activationContains(point)))return false;
   if(message->type()==ui::kMouseUpMessage&&hasCapture()){releaseMouse();setSelected(false);if(isEnabled()&&static_cast<ui::MouseMessage*>(message)->left()&&activationContains(point))Click();return true;}
   if(!hasCapture()&&!activationContains(point))return false;
  }
  if(message->type()==ui::kMouseLeaveMessage&&borderHover_){borderHover_=false;invalidate();}
  return PixelButton::onProcessMessage(message);
 }
 void onPaint(ui::PaintEvent& event)override{
  auto& g=*event.graphics();PhysicalViewportClip clip(g,paletteViewport?std::optional<gfx::Rect>(paletteViewport().offset(-bounds().origin())):std::nullopt);
  g.fillRect(skin_["background"],clientBounds());
  {UiPaintScale scaling(g);const auto r=uiLogical(border_);skin_.draw(g,isSelected()?"button.pressed":contentPointerInside()?"button.hover":"button.normal",r);
   const int size=std::max(1,r.w-14);if(previewSize_!=size){previewSize_=size;preview_=os::instance()->makeRgbaSurface(size,size);const auto pixels=backgroundPresetPreview(tile_,size,size);uploadRgbaRegion(*preview_,pixels.data(),size,size,size);}
   skin_.draw(g,"panel_content",{r.x+6,r.y+6,size+2,size+2});const gfx::Rect image(r.x+7,r.y+7,size,size);g.fillRect(skin_["background"],image);ui::Paint paint;paint.blendMode(os::BlendMode::SrcOver);g.drawSurface(preview_.get(),{0,0,size,size},image,os::Sampling(os::Sampling::Filter::Nearest),&paint);
   auto title=caption;if(font_.measure(title)>r.w-6){while(!title.empty()&&font_.measure(title+U"…")>r.w-6)title.pop_back();title+=U"…";}font_.draw(g,title,r.x+(r.w-font_.measure(title))/2,r.y+size+10,skin_["text"]);
  }
  if(selected_)drawBackgroundPresetSelection(g,skin_,frame(),bounds().origin(),borderHover_);
 }
};
class BackgroundPresetGrid final:public ui::Widget {
 const PixelFont& font_;const Skin& skin_;std::vector<BackgroundPresetCard*> cards_;PixelScrollBar* bar_;ui::TooltipManager tips_;int scroll_=0,total_=0,columns_=1,selected_=0,rowHeight_=0;std::vector<std::string> ids_;std::u32string state_;std::vector<std::u32string> stateLines_;
 gfx::Rect viewport()const{return {bounds().x,bounds().y,std::max(1,bounds().w-8*uiScale),bounds().h};}
 void layout(){
  const auto view=viewport();const int width=std::max(56,view.w/uiScale-6);columns_=std::max(1,(width+6)/62);const int cell=std::min(64,(width-(columns_-1)*6)/columns_),height=cell+18;
  rowHeight_=height;const int rows=(int(cards_.size())+columns_-1)/columns_;stateLines_=state_.empty()?std::vector<std::u32string>{}:preferenceLines(font_,state_,width-6);total_=(6+rows*height+int(stateLines_.size())*12)*uiScale;scroll_=std::clamp(scroll_,0,std::max(0,total_-view.h));
  for(int i=0;i<int(cards_.size());++i){const auto border=uiDisplayRect({3+(i%columns_)*(cell+6),3+(i/columns_)*height,cell,cell+12},view.origin()).offset(0,-scroll_);cards_[i]->frame(border);cards_[i]->setVisible(true);}
  bar_->setBounds({bounds().x2()-7*uiScale,bounds().y,7*uiScale,bounds().h});bar_->configure(total_,view.h,scroll_);bar_->setVisible(total_>view.h);
 }
 void scrollBy(int delta){scroll_+=delta*36*uiScale;layout();invalidate();}
 void reveal(int index){const auto view=viewport();const auto r=cards_[index]->bounds();if(r.y<view.y)scroll_-=view.y-r.y;else if(r.y2()>view.y2())scroll_+=r.y2()-view.y2();layout();invalidate();}
public:
 std::function<void(int)> changed;
 BackgroundPresetGrid(const PixelFont& font,const Skin& skin):ui::Widget(ui::kGenericWidget),font_(font),skin_(skin){setTransparent(true);bar_=new PixelScrollBar(skin,true);addChild(bar_);bar_->wheelStep=36*uiScale;bar_->changed=[this](int n){scroll_=n;layout();invalidate();};}
 bool interacting()const{for(const auto card:cards_)if(card->hasCapture()||card->isSelected())return true;return false;}
 void setItems(std::vector<std::string> ids,std::vector<std::u32string> names,const std::vector<timeline::Surface>& tiles,int selected){
  std::string focused;for(int i=0;i<int(cards_.size());++i)if(cards_[i]->hasFocus())focused=ids_[i];ids_=std::move(ids);
  for(auto card:cards_){tips_.removeTooltipFor(card);delete card;}cards_.clear();
  for(int i=0;i<int(names.size());++i){auto card=new BackgroundPresetCard(font_,skin_,names[i],tiles[i],[this,i]{setSelected(i);if(changed)changed(i);});cards_.push_back(card);addChild(card);tips_.addTooltipFor(card,utf8Text(names[i]));card->paletteViewport=[this]{return viewport();};card->focusCard=[this,i]{reveal(i);};card->scroll=[this](int n){scrollBy(n);};}
  selected_=selected;for(int i=0;i<int(cards_.size());++i)cards_[i]->select(i==selected_);layout();if(!focused.empty())for(int i=0;i<int(ids_.size());++i)if(ids_[i]==focused)cards_[i]->requestFocus();invalidate();
 }
 void setSelected(int selected){selected_=selected;for(int i=0;i<int(cards_.size());++i)cards_[i]->select(i==selected);invalidate();}
 void state(std::u32string value){state_=std::move(value);layout();invalidate();}
 void onResize(ui::ResizeEvent& event)override{setBoundsQuietly(event.bounds());layout();}
 bool onProcessMessage(ui::Message* message)override{if(message->type()==ui::kMouseWheelMessage){scrollBy(static_cast<ui::MouseMessage*>(message)->wheelDelta().y);return true;}return ui::Widget::onProcessMessage(message);}
 void onPaint(ui::PaintEvent& event)override{auto& g=*event.graphics();UiPaintScale scaling(g);const auto r=uiLogical(clientBounds());if(!state_.empty()){int y=3+(int(cards_.size())+columns_-1)/columns_*rowHeight_-scroll_/uiScale;for(const auto& line:stateLines_){font_.draw(g,line,r.x+3,r.y+y,skin_["muted"]);y+=12;}}}
};
void checkBackgroundPresetGrid(const PixelFont&,const Skin&,const std::filesystem::path& output);
}
