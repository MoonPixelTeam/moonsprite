#pragma once
#include "native_ui_motion_widgets.h"
#include <optional>
namespace moon::ui_motion {
// CSS color/opacity transitions keep glyphs and content live. Shared RGBA
// premultiplied RGBA scalars use one sample time; no text raster or widget geometry is retained.
inline gfx::Color controlColor(ui::Widget& owner,const std::string& key,gfx::Color target,bool live=true,Time now=Clock::now(),const std::shared_ptr<WidgetState>& supplied={}){
 if(!live||!duration(Channel::Fast))return target;auto state=supplied?supplied:WidgetState::get(owner);state->sync();const double alpha=gfx::geta(target);const double values[]{gfx::getr(target)*alpha/255.,gfx::getg(target)*alpha/255.,gfx::getb(target)*alpha/255.,alpha};double sampled[4];bool running=false;
 for(int i=0;i<4;++i){auto [at,inserted]=state->values.try_emplace(key+std::to_string(i),values[i]);at->second.retarget(values[i],duration(Channel::Fast),Ease::Linear,now);sampled[i]=at->second.sample(now);running|=at->second.running(now);}if(running)state->timer.start();
 auto channel=[&](int i){return sampled[3]<=0?0:std::clamp(int(std::lround(sampled[i]*255./sampled[3])),0,255);};return gfx::rgba(channel(0),channel(1),channel(2),std::clamp(int(std::lround(sampled[3])),0,255));
}
inline int controlOpacity(ui::Widget& owner,const std::string& key,int target,bool live=true){return !live?target:std::clamp(int(std::lround(scalar(owner,key,target,Channel::Fast))),0,255);}
inline int iconPressOffset(ui::Widget& owner,bool pressed,bool live=true,Time now=Clock::now()){
 if(!live||level==Level::Off)return 0;auto state=WidgetState::get(owner);auto [at,inserted]=state->values.try_emplace("button-icon-press",pressed?1.:0.);at->second.retarget(pressed?1.:0.,duration(Channel::Fast),Ease::Linear,now);if(at->second.running(now))state->timer.start();return int(std::lround(at->second.sample(now)));
}
// Actual Button variants use padding feedback; explicit button-press-content
// uses the CSS fast transform. Mark only verified action consumers.
struct ActionContent final:ui::Property {
 bool wrapped;
 explicit ActionContent(bool value):ui::Property("moonsprite.action-press-content"),wrapped(value){}
};
inline void markActionContent(ui::Widget& owner,bool wrapped=false){auto prior=std::dynamic_pointer_cast<ActionContent>(owner.getProperty("moonsprite.action-press-content"));if(prior&&prior->wrapped==wrapped)return;if(auto state=std::dynamic_pointer_cast<WidgetState>(owner.getProperty("moonsprite.ui-motion")))state->values.erase("button-icon-press");owner.setProperty(std::make_shared<ActionContent>(wrapped));}
inline std::optional<int> actionContentOffset(ui::Widget& owner,bool pressed,bool live=true){
 auto property=std::dynamic_pointer_cast<ActionContent>(owner.getProperty("moonsprite.action-press-content"));if(!property)return {};
 if(!live||level==Level::Off)return 0;
 return property->wrapped?iconPressOffset(owner,pressed,live):(pressed?1:0);
}

}
