#pragma once
#include "native_widgets.h"
#include "os/system.h"
#include "ui/display.h"
#include "ui/layer.h"
#include "ui/property.h"
#include "ui/timer.h"
#include <cmath>
namespace moon::editor {
// Actual useAppWorkspaceLayout pointer drag and workspace-layout-preferences
// nearest-edge algorithm. Input/frame coordinates are display physical pixels.
class ToolRailGrip final:public PixelButton {
 const Skin& skin_;ui::Timer guard_;gfx::Point start_;bool down_=false,moved_=false;int target_=0;ui::UILayerRef preview_;ui::Display* attached_=nullptr;gfx::Rect previewRect_;gfx::Color previewColor_=0;
 void showPreview(){
  const auto frame=viewport();const int length=44*uiScale,thickness=3*uiScale,margin=2*uiScale;
  gfx::Rect rect=target_<2?gfx::Rect(target_==0?frame.x+margin:frame.x2()-margin-thickness,frame.center().y-length/2,thickness,length):gfx::Rect(frame.center().x-length/2,target_==2?frame.y+margin:frame.y2()-margin-thickness,length,thickness);
  auto display=this->display();if(!display)return;
  const auto color=skin_["accent"];
  if(!preview_){preview_=ui::UILayer::Make();attached_=display;display->addLayer(preview_);}
  if(rect!=previewRect_||color!=previewColor_){display->dirtyRect(previewRect_);auto surface=os::instance()->makeRgbaSurface(rect.w,rect.h);surface->clear();os::Paint paint(color);surface->drawRect(gfx::Rect(0,0,rect.w,rect.h),paint);preview_->setSurface(surface);preview_->setPosition(rect.origin());preview_->setClipRegion(gfx::Region(frame));previewRect_=rect;previewColor_=color;display->dirtyRect(rect);}
 }
public:
 std::function<gfx::Rect()> viewport;std::function<int()> currentSide;std::function<void(int)> commit;
 static int targetAt(gfx::Point point,gfx::Rect frame){const int w=std::max(1,frame.w),h=std::max(1,frame.h),x=std::clamp(point.x-frame.x,0,w),y=std::clamp(point.y-frame.y,0,h);const std::array<int,4> distances{x,w-x,y,h-y};int side=0;for(int i=1;i<4;++i)if(distances[i]<distances[side])side=i;return side;}
 ToolRailGrip(const PixelFont& font,const Skin& skin,const Skin& icons):PixelButton(font,skin,U"",[]{}),skin_(skin),guard_(16,this){iconSkin=&icons;icon="move";skinStyle="icon_button";setTransparent(true);setId("tool-rail-grip");guard_.Tick.connect([this]{if(down_&&(!hasCapture()||!isEnabled()||!isVisible()))cancel();});}
 ~ToolRailGrip()override{cancel();}
 void onPaint(ui::PaintEvent& event)override{auto& g=*event.graphics();UiPaintScale scale(g);const auto r=uiLogical(clientBounds());iconSkin->draw(g,icon,{r.x+(r.w-11)/2,r.y+(r.h-11)/2,11,11},true);if(down_&&moved_)showPreview();}
 bool dragging()const{return down_;}bool moved()const{return moved_;}int candidate()const{return target_;}bool previewVisible()const{return bool(preview_);}gfx::Rect previewBounds()const{return previewRect_;}
 void cancel(){guard_.stop();down_=moved_=false;setSelected(false);if(preview_){if(attached_&&display()==attached_)attached_->removeLayer(preview_);preview_.reset();attached_=nullptr;previewRect_={};}if(hasCapture())releaseMouse();invalidate();}
 bool onProcessMessage(ui::Message* msg)override{
  if(down_&&!hasCapture())cancel();
  if(msg->type()==ui::kFocusLeaveMessage&&down_){const auto focus=dynamic_cast<ui::FocusMessage*>(msg);if(!focus||!focus->newFocus()){cancel();return false;}}
  if(msg->type()==ui::kMouseDownMessage){auto mouse=static_cast<ui::MouseMessage*>(msg);if(mouse->button()!=ui::kButtonLeft||!isEnabled())return false;if(!bounds().contains(mouse->position()))return false;start_=mouse->position();target_=currentSide();moved_=false;captureMouse();if(!hasCapture())return false;down_=true;setSelected(true);guard_.start();invalidate();return true;}
  if(msg->type()==ui::kMouseMoveMessage&&down_){auto mouse=static_cast<ui::MouseMessage*>(msg);const auto point=mouse->position();if(!moved_&&std::hypot(double(point.x-start_.x),double(point.y-start_.y))<4)return true;moved_=true;target_=targetAt(point,viewport());showPreview();return true;}
  if(msg->type()==ui::kMouseUpMessage&&down_){const bool accept=moved_;const int side=target_;cancel();if(accept&&commit)commit(side);return true;}
  return PixelButton::onProcessMessage(msg);
 }
};
struct ToolRailGripRef final:ui::Property {ToolRailGrip* grip;explicit ToolRailGripRef(ToolRailGrip* value):ui::Property("moonsprite.tool-rail-grip"),grip(value){}};
inline ToolRailGrip* toolRailGrip(const ui::Widget& owner){auto ref=std::dynamic_pointer_cast<ToolRailGripRef>(owner.getProperty("moonsprite.tool-rail-grip"));return ref?ref->grip:nullptr;}
}
