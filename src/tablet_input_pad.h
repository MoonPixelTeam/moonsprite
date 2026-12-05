#pragma once
#include "native_widgets.h"
#include "ui/paint.h"
#include "ui/message.h"
#include "os/sampling.h"
#include "gfx/path.h"
#include <iomanip>
#include <sstream>
#include <optional>
namespace moon {
// TabletInputSettings.tsx: a private fixed520x100 canvas, not an editor brush.
class TabletInputPad:public ui::Widget {
 const PixelFont& font_;const Skin& skin_;os::SurfaceRef image_;bool tested_=false,held_=false;os::PointerType owner_=os::PointerType::Unknown;
 std::string type_="—";double pressure_=0;int buttons_=0;
 std::array<std::optional<int>,3> sensors_{};
 // A queued OS sample must not survive a tab unmount, reset or destruction.
 std::shared_ptr<unsigned> sensorEpoch_=std::make_shared<unsigned>(0);
 static std::string typeName(os::PointerType type){return type==os::PointerType::Pen||type==os::PointerType::Eraser?"pen":type==os::PointerType::Touch?"touch":type==os::PointerType::Mouse||type==os::PointerType::Touchpad?"mouse":"unknown";}
 static int button(ui::MouseButton value){return value==ui::kButtonLeft?1:value==ui::kButtonRight?2:value==ui::kButtonMiddle?4:value==ui::kButtonX1?8:value==ui::kButtonX2?16:0;}
public:
 std::function<gfx::Rect()> viewport;std::function<void()> changed;
 TabletInputPad(const PixelFont& font,const Skin& skin):ui::Widget(ui::kGenericWidget),font_(font),skin_(skin){setTransparent(true);setFocusStop(true);image_=os::instance()->makeRgbaSurface(520,100);image_->clear();}
 bool tested()const{return tested_;}const os::SurfaceRef& image()const{return image_;}double pressure()const{return pressure_;}const std::string& pointerType()const{return type_;}int buttons()const{return buttons_;}
 using PenSensors=std::array<std::optional<int>,3>;
 std::weak_ptr<unsigned> sensorLifetime()const{return sensorEpoch_;}
 unsigned sensorEpoch()const{return *sensorEpoch_;}
 const PenSensors& penSensors()const{return sensors_;}
 void observePenSensors(PenSensors sample){sensors_=std::move(sample);invalidate();}
 static constexpr int canvasHeight=100;
 int contentHeight()const{return canvasHeight+UiSpacing::group+3*(UiSpacing::labelHeight+UiSpacing::related);}
 gfx::Rect canvasBounds()const{return {bounds().x+uiScale,bounds().y+uiScale,std::max(1,bounds().w-2*uiScale),(canvasHeight-2)*uiScale};}
 std::array<std::u32string,3> telemetry()const{std::ostringstream value;value.imbue(std::locale::classic());value<<std::fixed<<std::setprecision(2)<<pressure_;auto angle=[](const std::optional<int>& v){return v?unicodeText(std::to_string(*v))+U"°":U"不可用";};return {unicodeText(type_)+U" · 压力 "+unicodeText(value.str()),U"按键 "+unicodeText(std::to_string(buttons_)),U"倾斜 "+angle(sensors_[0])+U" / "+angle(sensors_[1])+U" · 旋转 "+angle(sensors_[2])};}
 void stop(){held_=false;owner_=os::PointerType::Unknown;if(hasCapture())releaseMouse();}
 void reset(){++*sensorEpoch_;sensors_={};stop();if(tested_||type_!="—"||buttons_){image_->clear();tested_=false;type_="—";pressure_=0;buttons_=0;invalidate();}}
 void clear(){stop();image_->clear();tested_=false;invalidate();if(changed)changed();}
 bool onProcessMessage(ui::Message* message)override{
  if(message->type()==ui::kFocusLeaveMessage){auto focus=dynamic_cast<ui::FocusMessage*>(message);if(focus&&!focus->newFocus())stop();}
  auto mouse=dynamic_cast<ui::MouseMessage*>(message);if(!mouse)return ui::Widget::onProcessMessage(message);
  const auto type=message->type();if(type!=ui::kMouseDownMessage&&type!=ui::kMouseMoveMessage&&type!=ui::kMouseUpMessage)return ui::Widget::onProcessMessage(message);
  if(!isEnabled()||!isVisible())return false;if(held_&&!hasCapture()){stop();buttons_=0;}const auto area=canvasBounds();const auto point=mouse->position();const auto clip=viewport?viewport():bounds();
  if(!hasCapture()&&(!area.contains(point)||!clip.contains(point)))return false;
  if(held_&&owner_!=mouse->pointerType()&&!((owner_==os::PointerType::Pen||owner_==os::PointerType::Eraser)&&(mouse->pointerType()==os::PointerType::Pen||mouse->pointerType()==os::PointerType::Eraser)))return true;
  if(type==ui::kMouseDownMessage){requestFocus();captureMouse();held_=true;owner_=mouse->pointerType();buttons_=mouse->pointerType()==os::PointerType::Eraser?32:button(mouse->button());tested_=true;if(changed)changed();return true;}
  if(type==ui::kMouseUpMessage){stop();return true;}
  type_=typeName(mouse->pointerType());pressure_=std::isfinite(mouse->pressure())?std::clamp(double(mouse->pressure()),0.,1.):0;
  if(type_!="pen")sensors_={};
  if(!held_)buttons_=mouse->pointerType()==os::PointerType::Eraser&&mouse->button()!=ui::kButtonNone?32:button(mouse->button());else if(mouse->button()!=ui::kButtonNone)buttons_=mouse->pointerType()==os::PointerType::Eraser?32:button(mouse->button());
  if(held_&&!hasCapture()){stop();buttons_=0;}
  if(buttons_){const double x=double(point.x-area.x)*520/area.w,y=double(point.y-area.y)*100/area.h,r=std::max(1.,pressure_*8);gfx::Path circle;circle.skPath().addCircle(float(x),float(y),float(r));ui::Paint paint(skin_["accent"]);paint.style(ui::Paint::Fill);paint.antialias(true);ui::Graphics g(image_);g.drawPath(circle,paint);}
  invalidate();return true;
 }
 void onPaint(ui::PaintEvent& ev)override{auto& g=*ev.graphics();PhysicalViewportClip clip(g,viewport?std::optional<gfx::Rect>(viewport().offset(-bounds().origin())):std::nullopt);
  {UiPaintScale scale(g);skin_.draw(g,"entry.normal",{0,0,bounds().w/uiScale,canvasHeight});int y=canvasHeight+UiSpacing::group;const int available=std::max(0,bounds().w/uiScale-2*UiSpacing::related);for(auto line:telemetry()){while(!line.empty()&&font_.measure(line)>available)line.pop_back();font_.draw(g,line,UiSpacing::related,y,skin_["text"]);y+=UiSpacing::labelHeight+UiSpacing::related;}}
  const auto area=canvasBounds().offset(-bounds().origin());ui::Paint over;over.blendMode(os::BlendMode::SrcOver);g.drawSurface(image_.get(),{0,0,520,100},area,os::Sampling(os::Sampling::Filter::Linear),&over);
 }
};
}
