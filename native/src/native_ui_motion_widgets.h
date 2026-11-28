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
 static auto& live(){static std::vector<std::weak_ptr<WidgetState>> entries;return entries;}
 static void policy(){auto entries=live();for(auto& weak:entries)if(auto state=weak.lock()){state->sync();if(state->policyUpdate)state->policyUpdate();const auto updates=state->policyUpdates;for(const auto& [key,update]:updates)if(update)update();if(state->layout)state->layout();state->owner.invalidate();}auto& current=live();current.erase(std::remove_if(current.begin(),current.end(),[](const auto& weak){return weak.expired();}),current.end());}
 explicit WidgetState(ui::Widget& widget):ui::Property("moonsprite.ui-motion"),owner(widget),timer(16,&widget){timer.Tick.connect([this]{sync();const auto sampledAt=Clock::now();if(layout)layout();if(repaint)repaint();else owner.invalidate();
 // Decide using the time before publication. If layout crossed the deadline,
 // one final tick must still sample the target before this timer stops.
 if(!pending(sampledAt))timer.stop();});}
 bool pending(Time time)const{for(const auto& [key,value]:values)if(value.running(time))return true;for(const auto& [key,group]:states)if(group.progress.running(time))return true;return false;}
 void sync(){if(styleRevision!=revision){values.clear();states.clear();styleRevision=revision;timer.stop();}}
 static std::shared_ptr<WidgetState> create(ui::Widget& widget){auto state=std::make_shared<WidgetState>(widget);live().push_back(state);if(live().size()%256==0){auto& entries=live();entries.erase(std::remove_if(entries.begin(),entries.end(),[](const auto& weak){return weak.expired();}),entries.end());}policyChanged=policy;return state;}
 static std::shared_ptr<WidgetState> get(ui::Widget& widget){auto state=std::dynamic_pointer_cast<WidgetState>(widget.getProperty("moonsprite.ui-motion"));if(!state){state=create(widget);widget.setProperty(state);}state->sync();return state;}

};
inline double scalar(ui::Widget& widget,const std::string& key,double target,Channel channel,Ease ease=Ease::Linear){
 if(!duration(channel))return target;auto state=WidgetState::get(widget);const auto now=Clock::now();auto [it,inserted]=state->values.try_emplace(key,target);it->second.retarget(target,duration(channel),ease,now);if(it->second.running(now))state->timer.start();return it->second.sample(now);
}
// Blend native state materials as one premultiplied group. Text and input values
// render outside it, so a hover never freezes caret/typing/sampling or changes hits.
template<class Draw>
void stateMaterials(ui::Widget& widget,ui::Graphics& graphics,const std::string& key,const std::string& target,Channel channel,const Draw& draw,Time now=Clock::now(),const std::shared_ptr<WidgetState>& supplied={}){
 if(!graphics.display()||!duration(channel)){draw(target);return;}auto state=supplied?supplied:WidgetState::get(widget);state->sync();auto& group=state->states[key];
 if(group.target.empty()){group.target=target;group.from={{target,1}};draw(target);return;}
 if(group.target!=target){
  const auto weights=group.sample(now);const bool reversing=group.progress.running(now)&&target==group.reversingTarget;
  const double factor=reversing?std::clamp(std::abs(group.progress.sample(now)*group.factor+(1-group.factor)),0.,1.):1;
  std::string start;for(const auto& [slot,weight]:weights)if(weight>1-1e-12)start=slot;
  group.reversingTarget=reversing?group.target:start;group.from=weights;group.target=target;group.factor=factor;group.progress.reset(0);group.progress.retarget(1,duration(channel)*factor,Ease::Linear,now);
 }
 if(!group.progress.running(now)){group.from={{target,1}};draw(target);return;}
 state->timer.start();GroupLayer composite(graphics);for(const auto& [slot,weight]:group.sample(now))if(weight>0){OpacityLayer opacity(graphics,weight,true);draw(slot);}
}
}
