#pragma once
#include "native_widgets.h"
#include "native_ui_motion_widgets.h"
namespace moon::ui_motion {
// User-approved18x9 native switch art. Crop original5x5 thumbs; recover
// covered uniform track pixels from the same source row's visible centre.
// Original endpoints reconstruct byte-for-byte; no icon or glyph is drawn.
struct SwitchParts final:ui::Property {
 std::array<std::shared_ptr<const SkinBitmap>,4> originals{};Skin parts;unsigned generation=revision;bool valid=false;
 SwitchParts():ui::Property("moonsprite.switch-motion-parts"){}
 static auto get(ui::Widget& owner,const Skin& skin){
  auto state=std::dynamic_pointer_cast<SwitchParts>(owner.getProperty("moonsprite.switch-motion-parts"));if(!state){state=std::make_shared<SwitchParts>();owner.setProperty(state);}bool changed=state->generation!=revision;
  for(int i=0;i<4;++i){const auto key=std::string(i>=2?"switch.on.":"switch.off.")+(i%2?"hover":"normal");const auto at=skin.assets.patches.find(key);const auto source=at==skin.assets.patches.end()?std::shared_ptr<const SkinBitmap>{}:at->second.bitmap;changed|=state->originals[i]!=source;state->originals[i]=source;}
  if(!changed)return state;state->generation=revision;state->parts=Skin{};state->valid=true;
  for(int i=0;i<4;++i){const auto source=state->originals[i];if(!source||source->width!=18||source->height!=9){state->valid=false;break;}
   auto track=std::make_shared<SkinBitmap>(*source),thumb=std::make_shared<SkinBitmap>();thumb->width=thumb->height=5;thumb->pixels.resize(25);const int left=i>=2?11:2;
   for(int y=0;y<5;++y)for(int x=0;x<5;++x){thumb->pixels[y*5+x]=source->pixels[(y+2)*18+left+x];track->pixels[(y+2)*18+left+x]=source->pixels[(y+2)*18+8];}
   state->parts.assets.patches["track"+std::to_string(i)]={track,0,0,0,0};state->parts.assets.patches["thumb"+std::to_string(i)]={thumb,0,0,0,0};
  }return state;
 }
};
inline double switchThumbOffset(ui::Widget& owner,bool on,Time now=Clock::now()){
 if(!duration(Channel::Normal))return on?9:0;auto state=WidgetState::get(owner);auto [at,inserted]=state->values.try_emplace("switch-thumb-position",on?9.:0.);at->second.retarget(on?9.:0.,duration(Channel::Normal),Ease::Linear,now);if(at->second.running(now))state->timer.start();return at->second.sample(now);
}
inline bool drawSwitchMotion(ui::Widget& owner,const Skin& skin,ui::Graphics& graphics,gfx::Rect toggle,bool on,bool hover,int opacity,Time now=Clock::now()){
 // Explicit offscreen controls retain original final-state material, matching
 // existing skin/state pixel diagnostics. Live targets share WidgetState.
 if(!graphics.display()||level==Level::Off)return false;
 auto parts=SwitchParts::get(owner,skin);if(!parts->valid)return false;const int variant=(on?2:0)+(hover?1:0);
 OpacityLayer opacityGroup(graphics,double(opacity)/255.);
 parts->parts.draw(graphics,"track"+std::to_string(variant),toggle,true,255);
 const int offset=int(std::lround(switchThumbOffset(owner,on,now)));
 stateMaterials(owner,graphics,"switch-thumb-color",std::to_string(variant),Channel::Fast,[&](const auto& state){parts->parts.draw(graphics,"thumb"+state,{toggle.x+2+offset,toggle.y+2,5,5},true,255);},now);return true;
}
}
