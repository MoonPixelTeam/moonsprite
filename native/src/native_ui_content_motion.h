#pragma once
#include "native_ui_motion_widgets.h"
namespace moon::ui_motion {
// CSS keyed .status-message content entrance. The original
// caller owns mount identity; text changes do not silently become transitions.
class ContentEntrance final:public ui::Property,public std::enable_shared_from_this<ContentEntrance> {
 ui::Widget& owner_;ui::Timer timer_;Value progress_{1};std::u32string token_;gfx::Rect damage_;bool mounted_=false;
 explicit ContentEntrance(ui::Widget& owner,const char* key):ui::Property(key),owner_(owner),timer_(16,&owner){timer_.Tick.connect([this]{owner_.invalidateRect(damage_);if(!progress_.running())timer_.stop();});}
 void finish(){progress_.reset(1);timer_.stop();owner_.invalidateRect(damage_);if(level!=Level::Normal&&level!=Level::Full)mounted_=false;}
public:
 static auto find(ui::Widget& owner,const char* key){return std::dynamic_pointer_cast<ContentEntrance>(owner.getProperty(key));}
 static auto sync(ui::Widget& owner,const char* key,const std::u32string& token,gfx::Rect damage,Time now=Clock::now()){
  auto state=find(owner,key);const bool enabled=level==Level::Normal||level==Level::Full;
  if(!state){if(!enabled||token.empty())return state;state=std::shared_ptr<ContentEntrance>(new ContentEntrance(owner,key));owner.setProperty(state);const auto weak=std::weak_ptr<ContentEntrance>(state);WidgetState::get(owner)->policyUpdates[key]=[weak]{if(auto live=weak.lock())live->finish();};}
  state->damage_=damage;if(!enabled||token.empty()){state->finish();state->mounted_=false;state->token_=token;return state;}
  if(!state->mounted_||state->token_!=token){state->mounted_=true;state->token_=token;state->progress_.reset(0);state->progress_.retarget(1,duration(Channel::Normal),Ease::Out,now);state->timer_.start();}return state;
 }
 double progress(Time now=Clock::now())const{return progress_.sample(now);}
 bool running(Time now=Clock::now())const{return progress_.running(now);}
 template<class Draw>static void paint(ui::Widget& owner,const char* key,const std::u32string& token,gfx::Rect physicalDamage,ui::Graphics& graphics,const Draw& draw,Time now=Clock::now()){
  // Diagnostic offscreen paints preserve their explicit final-content target.
  if(graphics.display()!=owner.display()||!graphics.display()){draw();return;}
  const auto state=sync(owner,key,token,physicalDamage,now);const double value=state?state->progress(now):1;
  auto surface=dynamic_cast<os::SkiaSurface*>(graphics.getInternalSurface());if(!surface||value>=1){draw();return;}
  auto& canvas=surface->canvas();const int saved=canvas.getSaveCount();SkPaint opacity;opacity.setAlphaf(float(value));canvas.saveLayer(nullptr,&opacity);canvas.translate(0,float(3*(1-value)));draw();canvas.restoreToCount(saved);
 }
};
}
