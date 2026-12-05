#pragma once
#include "brush_dynamics.h"
#include "native_pointer_observation.h"
#include "native_control_motion.h"
#include "native_widgets.h"
#include "ui/manager.h"
#include "ui/message.h"
#include "ui/paint_event.h"
#include "ui/resize_event.h"
#include <set>
namespace moon {
// BrushDynamicsTelemetryCapture + PointerPressureAdapter. Presentation state is
// deliberately separate from the stroke resolver (including its pressure gate).
class BrushDynamicsTelemetry final:public ui::Widget,public ui::Property {
 struct Stream {std::optional<double> pressure;bool proved=false;};
 std::map<std::uint64_t,Stream> streams_;
 std::set<os::PointerType> nativePointers_;
 std::shared_ptr<int> lifetime_=std::make_shared<int>(0);
 ui::Display* registeredDisplay_=nullptr;bool captureInput_=true;
 std::optional<dynamics::SpeedState> speed_;
 ui::Timer publish_,stop_;
 std::function<std::uint64_t()> document_;
 std::function<ui::Display*()> display_;
public:
 struct Snapshot {std::uint64_t document=0;std::optional<double> pressure;double speed=0;bool active=false;};
 Snapshot pending,snapshot;
 std::map<const void*,std::function<void()>> listeners;
 static double now(){return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();}
 BrushDynamicsTelemetry(std::function<std::uint64_t()> document,std::function<ui::Display*()> display,bool captureInput=true):ui::Widget(ui::kGenericWidget),ui::Property("moonsprite.dynamics-telemetry"),publish_(16,this),stop_(160,this),document_(std::move(document)),display_(std::move(display)){
  captureInput_=captureInput;
  publish_.Tick.connect([this]{publish_.stop();syncDocument();snapshot=pending;auto callbacks=listeners;for(const auto& [owner,changed]:callbacks)changed();});
  stop_.Tick.connect([this]{stop_.stop();if(syncDocument()||!pending.document)return;if(speed_)speed_->speed=0;pending.speed=0;pending.active=true;queue();});
  if(captureInput_)for(auto type:{ui::kMouseDownMessage,ui::kMouseMoveMessage,ui::kMouseUpMessage,ui::kMouseLeaveMessage,ui::kFocusLeaveMessage})ui::Manager::getDefault()->addMessageFilter(type,this);
  if(captureInput_)syncDocument();
 }
 // Release input hooks while the Editor callbacks still have a live owner.
 // Child ranges can retain this shared presentation object until UI teardown.
 void dispose(){lifetime_.reset();pointer_observation::listeners.erase(this);ui::Manager::getDefault()->removeMessageFilterFor(this);publish_.stop();stop_.stop();captureInput_=false;document_=[] {return std::uint64_t(0);};display_=[] {return static_cast<ui::Display*>(nullptr);};listeners.clear();}
 ~BrushDynamicsTelemetry()override{dispose();}
 void queue(){if(!publish_.isRunning())publish_.start();}
 void inactive(){stop_.stop();speed_.reset();streams_.clear();pending={document_(),{},0,false};queue();}
 bool syncDocument(){installNative();if(pending.document==document_())return false;inactive();return true;}
 void flush(){publish_.tick();}
 void stopped(){stop_.tick();}
 bool waitingToStop()const{return stop_.isRunning();}
 void observe(ui::Message* message,double time=now()){
  syncDocument();
  if(message->type()==ui::kFocusLeaveMessage){if(auto focus=dynamic_cast<ui::FocusMessage*>(message);focus&&!focus->newFocus())inactive();return;}
  if(message->type()==ui::kMouseLeaveMessage){if(!ui::Manager::getDefault()->getMouse())inactive();return;}
  const auto type=message->type();if(type!=ui::kMouseDownMessage&&type!=ui::kMouseMoveMessage&&type!=ui::kMouseUpMessage)return;
  auto mouse=static_cast<ui::MouseMessage*>(message);if(message->display()&&message->display()!=display_())return;
  const auto point=mouse->display()?mouse->positionForDisplay(display_()):mouse->position();
  sample(type,std::uint64_t(mouse->pointerType())<<32,mouse->pointerType(),point,time,std::isfinite(mouse->pressure())?std::optional<double>(mouse->pressure()):std::nullopt);
 }
 void sample(ui::MessageType type,std::uint64_t id,os::PointerType pointer,gfx::Point point,double time,std::optional<double> raw){
  syncDocument();if(!pending.document)return;
  if(type==ui::kMouseDownMessage){speed_.reset();streams_.erase(id);}
  auto& stream=streams_[id];const auto pressure=raw&&std::isfinite(*raw)?std::optional<double>(std::clamp(*raw,0.,1.)):std::nullopt;const auto p=pressure?pressure:stream.pressure;
  const bool pen=pointer==os::PointerType::Pen||pointer==os::PointerType::Eraser;
  stream.proved=stream.proved||pen||dynamics::reliablePressure(false,pointer==os::PointerType::Touch,pressure.value_or(std::numeric_limits<double>::quiet_NaN()),stream.pressure);
  if(pressure)stream.pressure=pressure;
  pending.pressure=stream.proved&&p?std::optional<double>(*p*100):std::nullopt;pending.active=true;
  if(type==ui::kMouseUpMessage){pending.pressure=stream.proved?std::optional<double>(0):std::nullopt;pending.speed=0;if(speed_)speed_->speed=0;streams_.erase(id);stop_.stop();}
  else{pending.speed=dynamics::trackSpeed(speed_,double(point.x)/uiScale,double(point.y)/uiScale,time);stop_.stop();stop_.start();}
  queue();
 }
 void nativeSample(const pointer_observation::Sample& value){
  nativePointers_.insert(value.type);
  if(value.phase==pointer_observation::Phase::Cancel||value.phase==pointer_observation::Phase::Leave){inactive();return;}
  sample(value.phase==pointer_observation::Phase::Down?ui::kMouseDownMessage:value.phase==pointer_observation::Phase::Up?ui::kMouseUpMessage:ui::kMouseMoveMessage,value.id,value.type,value.point,value.time,value.pressure);
 }
 void installNative(){
  if(!captureInput_)return;auto display=display_();if(!display||registeredDisplay_==display)return;registeredDisplay_=display;
  const std::weak_ptr<int> weak=lifetime_;
  pointer_observation::listeners[this]={display,[this,weak](const std::vector<pointer_observation::Sample>& values)->std::function<void()>{
   if(weak.expired())return {};const auto document=document_();if(!document)return {};return [this,weak,document,values]{if(weak.expired()||document_()!=document)return;for(const auto& value:values)nativeSample(value);};
  }};
 }

 bool onProcessMessage(ui::Message* message)override{if(message->fromFilter()){if(auto mouse=dynamic_cast<ui::MouseMessage*>(message))if(nativePointers_.count(mouse->pointerType()))return false;observe(message);return false;}return ui::Widget::onProcessMessage(message);}
};

// EditorToolOptions::BrushDynamicsRangeControl. Two real keyboard focus stops,
// one captured hit surface; the numeric input fields remain the existing ones.
class BrushDynamicsRange final:public ui::Widget {
 const Skin& skin_;const PixelFont& font_;
 std::function<dynamics::Mapping()> mapping_;
 std::function<void(bool,double)> change_;
 std::shared_ptr<BrushDynamicsTelemetry> telemetry_;
 bool maximum_=true,dragging_=false,thumbDrag_=false;
 class Endpoint final:public ui::Widget {
  BrushDynamicsRange& owner_;bool maximum_;
 public:
  Endpoint(BrushDynamicsRange& owner,bool maximum):ui::Widget(ui::kGenericWidget),owner_(owner),maximum_(maximum){setTransparent(true);setFocusStop(true);}
  bool onProcessMessage(ui::Message* message)override{if(message->type()==ui::kFocusEnterMessage){owner_.maximum_=maximum_;owner_.invalidate();}if(message->type()==ui::kFocusLeaveMessage)invalidate();if(auto mouse=dynamic_cast<ui::MouseMessage*>(message);mouse&&message->type()==ui::kMouseDownMessage&&maximum_!=owner_.maximum_){auto active=owner_.maximum_?owner_.maximumThumb_:owner_.minimumThumb_;if(active->bounds().contains(mouse->position()))return owner_.handle(message,owner_.maximum_);}return owner_.handle(message,maximum_)||ui::Widget::onProcessMessage(message);}
  void onPaint(ui::PaintEvent& ev)override{auto& g=*ev.graphics();UiPaintScale scale(g);auto draw=[&](gfx::Rect r,bool focused){owner_.skin_.draw(g,"slider.normal",r);if(r.w>2&&r.h>2)g.fillRect(owner_.skin_[focused?"accent":"text"],{r.x+1,r.y+1,r.w-2,r.h-2});};draw(uiLogical(clientBounds()),hasFocus());if(maximum_!=owner_.maximum_){auto active=owner_.maximum_?owner_.maximumThumb_:owner_.minimumThumb_;auto overlap=bounds()&active->bounds();if(!overlap.isEmpty()){g.saveClip();g.clipRect(uiLogical(overlap.offset(-bounds().origin())));draw(uiLogical(active->bounds().offset(-bounds().origin())),active->hasFocus());g.restoreClip();}}}
 };
 Endpoint *minimumThumb_,*maximumThumb_;
 gfx::Color role(const char* key,gfx::Color fallback)const{if(skin_.assets.colors.count(key)||skin_.colors.count(key))return skin_[key];return fallback;}
 double limit()const{return mapping_().sensor==dynamics::Sensor::Speed?4000:100;}
 double step()const{return mapping_().sensor==dynamics::Sensor::Speed?10:1;}
 void update(bool maximum,double value){const auto m=mapping_();value=std::clamp(value,0.,limit());change_(maximum,maximum?std::max(value,m.inputMin):std::min(value,m.inputMax));refresh();}
 double atX(int x,bool shift,bool thumb)const{const auto r=bounds();const int inset=thumb?4*uiScale:0,width=std::max(1,r.w-2*inset);double value=std::floor(std::clamp(double(x-r.x-inset)/width,0.,1.)*limit()/step()+.5)*step();if(shift&&value!=0&&value!=limit()){const double stride=std::max(step(),limit()==100?10.:5.);value=std::floor(value/stride+.5)*stride;}return std::clamp(value,0.,limit());}
 void finish(){dragging_=false;if(hasCapture())releaseMouse();}
public:
 std::u32string inactiveText=U"传感器未活动",liveLabel;
 BrushDynamicsRange(const Skin& skin,const PixelFont& font,std::function<dynamics::Mapping()> mapping,std::function<void(bool,double)> change,std::shared_ptr<BrushDynamicsTelemetry> telemetry):ui::Widget(ui::kGenericWidget),skin_(skin),font_(font),mapping_(std::move(mapping)),change_(std::move(change)),telemetry_(std::move(telemetry)){
  setTransparent(true);minimumThumb_=new Endpoint(*this,false);maximumThumb_=new Endpoint(*this,true);addChild(minimumThumb_);addChild(maximumThumb_);telemetry_->listeners[this]=[this]{if(isVisible())invalidate();};
 }
 ~BrushDynamicsRange()override{telemetry_->listeners.erase(this);}
 void refresh(){const auto m=mapping_();const auto r=bounds();const bool enabled=m.sensor!=dynamics::Sensor::None;setEnabled(enabled);for(auto maximum:{false,true}){auto thumb=maximum?maximumThumb_:minimumThumb_;const double v=maximum?m.inputMax:m.inputMin;thumb->setEnabled(enabled);thumb->setBounds({r.x+int(std::lround(std::clamp(v/limit(),0.,1.)*std::max(0,r.w-8*uiScale))),r.y+14*uiScale,8*uiScale,16*uiScale});}invalidate();}
 void onResize(ui::ResizeEvent& ev)override{setBoundsQuietly(ev.bounds());refresh();}
 bool handle(ui::Message* message,std::optional<bool> endpoint={}){
  if(!isEnabled()){finish();return false;}
  if(message->type()==ui::kFocusLeaveMessage){if(auto focus=dynamic_cast<ui::FocusMessage*>(message);focus&&!focus->newFocus())finish();return false;}
  if(message->type()==ui::kMouseDownMessage||message->type()==ui::kMouseMoveMessage||message->type()==ui::kMouseUpMessage){auto mouse=static_cast<ui::MouseMessage*>(message);
   if(message->type()==ui::kMouseDownMessage&&mouse->left()){const auto m=mapping_();const double v=atX(mouse->position().x,mouse->shiftPressed(),bool(endpoint));maximum_=endpoint.value_or(std::abs(v-m.inputMin)==std::abs(v-m.inputMax)?!maximum_:std::abs(v-m.inputMax)<std::abs(v-m.inputMin));(maximum_?maximumThumb_:minimumThumb_)->requestFocus();captureMouse();dragging_=true;thumbDrag_=bool(endpoint);update(maximum_,v);return true;}
   if(dragging_&&!hasCapture())dragging_=false;
   if(dragging_){if(message->type()==ui::kMouseMoveMessage)update(maximum_,atX(mouse->position().x,mouse->shiftPressed(),thumbDrag_));if(message->type()==ui::kMouseUpMessage)finish();return true;}
  }
  if(message->type()==ui::kMouseWheelMessage){auto mouse=static_cast<ui::MouseMessage*>(message);const int delta=mouse->wheelDelta().y;if(delta){const bool maximum=endpoint.value_or(maximum_);const auto m=mapping_();const double stride=mouse->shiftPressed()?std::max(step(),limit()==100?10.:5.):step();update(maximum,(maximum?m.inputMax:m.inputMin)+(delta<0?stride:-stride));}return true;}
  if(endpoint&&message->type()==ui::kKeyDownMessage){auto key=static_cast<ui::KeyMessage*>(message);const auto m=mapping_();double v=*endpoint?m.inputMax:m.inputMin;switch(key->scancode()){case ui::kKeyLeft:case ui::kKeyDown:v-=step();break;case ui::kKeyRight:case ui::kKeyUp:v+=step();break;case ui::kKeyHome:v=0;break;case ui::kKeyEnd:v=limit();break;case ui::kKeyPageDown:v-=limit()/10;break;case ui::kKeyPageUp:v+=limit()/10;break;default:return false;}update(*endpoint,v);return true;}
  return false;
 }
 bool onProcessMessage(ui::Message* message)override{return handle(message)||ui::Widget::onProcessMessage(message);}
 void onPaint(ui::PaintEvent& ev)override{
  telemetry_->syncDocument();const auto m=mapping_();const auto sample=telemetry_->snapshot;const bool same=sample.document&&sample.document==telemetry_->pending.document;
  const auto value=!same||m.sensor==dynamics::Sensor::None?std::optional<double>{}:m.sensor==dynamics::Sensor::Pressure?sample.pressure:std::optional<double>(sample.speed);
  const bool active=same&&sample.active;const bool live=display()!=nullptr;auto& g=*ev.graphics();UiPaintScale scale(g);const auto r=uiLogical(clientBounds());
  const auto text=value?unicodeText(std::to_string(int(std::floor(*value+.5)))+(m.sensor==dynamics::Sensor::Speed?" px/s":"%")):inactiveText;
  {ui_motion::OpacityLayer opacity(g,live?ui_motion::scalar(*this,"pressure-live-text",value?(active?1.:.45):.28,ui_motion::Channel::Fast):(value?(active?1.:.45):.28));font_.draw(g,liveLabel+text,r.x,r.y,skin_[active&&value?"accent":"muted"]);}
  const gfx::Rect track{r.x,r.y+21,r.w,4};g.fillRect(skin_["border"],track);
  const int start=int(std::lround(std::clamp(m.inputMin/limit(),0.,1.)*r.w)),end=int(std::lround(std::clamp(m.inputMax/limit(),0.,1.)*r.w));
  g.fillRect(role("accentSoft",gfx::rgba(24,42,70)),{r.x+start,track.y-1,std::max(1,end-start),6});g.drawRect(skin_["accent"],{r.x+start,track.y-1,std::max(1,end-start),6});
  const double position=value?std::clamp(*value/limit(),0.,1.):0;const double x=live?ui_motion::scalar(*this,"pressure-live-position",position,ui_motion::Channel::Fast):position;
  const double alpha=value?(active?1.:.32):0;ui_motion::OpacityLayer opacity(g,live?ui_motion::scalar(*this,"pressure-live-opacity",alpha,ui_motion::Channel::Fast):alpha);
  const int width=int(std::lround(x*r.w));if(width>0)g.fillRect(skin_["accent"],{track.x,track.y,width,track.h});g.fillRect(skin_["accent"],{track.x+width-2,track.y-5,4,12});g.fillRect(role("onAccent",gfx::rgba(255,255,255)),{track.x+width-1,track.y-4,2,10});
 }
};
}
