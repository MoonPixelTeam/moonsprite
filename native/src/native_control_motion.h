#pragma once
#include "native_ui_motion_widgets.h"
#include <optional>
namespace moon::ui_motion {
// CSS color/opacity transitions keep glyphs and content live. Shared RGBA
// premultiplied RGBA scalars use one sample time; no text raster or widget geometry is retained.
inline gfx::Color controlColor(ui::Widget& owner,const std::string& key,gfx::Color target,bool live=true,Time now=Clock::now(),const std::shared_ptr<WidgetState>& supplied={}){
 return target;
}
inline int controlOpacity(ui::Widget& owner,const std::string& key,int target,bool live=true){return !live?target:std::clamp(int(std::lround(scalar(owner,key,target,Channel::Fast))),0,255);}
inline int iconPressOffset(ui::Widget& owner,bool pressed,bool live=true,Time now=Clock::now()){
 return 0; // PixelButton owns the shared half-pixel press transform.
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
 return 0;
}

}
