#pragma once
#include "native_ui_motion.h"
#include "ui/property.h"
#include "ui/widget.h"
#include "ui/timer.h"
#include "ui/graphics.h"
#include "os/skia/skia_surface.h"
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>
namespace moon::ui_motion {
// Existing native Skia group compositing, as used by preference-search opacity.
// State is owned by the widget; Timer destruction releases callbacks with it.
class OpacityLayer {
 SkCanvas* canvas_=nullptr;int save_=0;
public:
 OpacityLayer(ui::Graphics& graphics,double alpha,bool additive=false){if(alpha<1||additive)if(auto surface=dynamic_cast<os::SkiaSurface*>(graphics.getInternalSurface())){canvas_=&surface->canvas();save_=canvas_->getSaveCount();SkPaint paint;paint.setAlphaf(float(std::clamp(alpha,0.,1.)));if(additive)paint.setBlendMode(SkBlendMode::kPlus);canvas_->saveLayer(nullptr,&paint);}}
 ~OpacityLayer(){if(canvas_)canvas_->restoreToCount(save_);}
};
class GroupLayer {
 SkCanvas* canvas_=nullptr;int save_=0;
public:
 explicit GroupLayer(ui::Graphics& graphics){if(auto surface=dynamic_cast<os::SkiaSurface*>(graphics.getInternalSurface())){canvas_=&surface->canvas();save_=canvas_->getSaveCount();canvas_->saveLayer(nullptr,nullptr);}}
 ~GroupLayer(){if(canvas_)canvas_->restoreToCount(save_);}
};
struct WidgetState final:ui::Property {
 ui::Widget& owner;ui::Timer timer;unsigned styleRevision=revision;
 std::map<std::string,Value> values;
 struct States {
  std::string target,reversingTarget;std::map<std::string,double> from;Value progress{1};double factor=1;
  std::map<std::string,double> sample(Time now)const{auto weights=from;const auto value=progress.sample(now);for(auto& item:weights)item.second*=1-value;weights[target]+=value;return weights;}
 };
 std::map<std::string,States> states;
 std::function<void()> layout,policyUpdate,repaint;
 std::map<std::string,std::function<void()>> policyUpdates;
 explicit WidgetState(ui::Widget& widget):ui::Property("moonsprite.ui-motion"),owner(widget),timer(16,&widget){}
 bool pending(Time)const{return false;}
 void sync(){timer.stop();values.clear();states.clear();}
 static std::shared_ptr<WidgetState> create(ui::Widget& widget){return std::make_shared<WidgetState>(widget);}
 static std::shared_ptr<WidgetState> get(ui::Widget& widget){auto state=std::dynamic_pointer_cast<WidgetState>(widget.getProperty("moonsprite.ui-motion"));if(!state){state=create(widget);widget.setProperty(state);}return state;}

};
// Static compatibility entry points: no transition state, timers or blending.
inline double scalar(ui::Widget&,const std::string&,double target,Channel,Ease=Ease::Linear){return target;}
template<class Draw>
void stateMaterials(ui::Widget&,ui::Graphics&,const std::string&,const std::string& target,Channel,const Draw& draw,Time=Clock::now(),const std::shared_ptr<WidgetState>& supplied={}){draw(target);}
}
