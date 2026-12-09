#pragma once
#pragma push_macro("near")
#pragma push_macro("far")
#include "ui/window.h"
#include "ui/display.h"
#include "ui/timer.h"
#include "ui/property.h"
#include "ui/layer.h"
#include "os/os.h"
#include "os/system.h"
#include "os/surface.h"
#include "os/paint.h"
#include <algorithm>
#include <vector>
#include <map>
#pragma pop_macro("far")
#pragma pop_macro("near")
namespace moon {
// One retained alpha layer per display. The visible window stack supplies its
// clip, so a window below the owner is shaded even though both paint on the
// same UI back layer.
struct ModalShade final:ui::Property {
 static constexpr auto key="moonsprite.embedded-dialog-shade";
 struct Composite {ui::UILayerRef layer;gfx::Region clip;};
 static std::vector<ModalShade*>& active(){static std::vector<ModalShade*> values;return values;}
 static std::map<ui::Display*,Composite>& composites(){static std::map<ui::Display*,Composite> values;return values;}
 ui::Widget& owner;
 bool wholeDisplay=false;
 ui::Timer timer;
 ui::Display* attached=nullptr;
 gfx::Rect dialog;
 ui::Window* foreground=nullptr;
 explicit ModalShade(ui::Widget& editor,bool full=false):ui::Property(key),owner(editor),wholeDisplay(full),timer(16,&editor){
  active().push_back(this);timer.Tick.connect([this]{sync();});timer.start();
 }
 ~ModalShade(){timer.stop();auto& values=active();values.erase(std::remove(values.begin(),values.end(),this),values.end());detach();}
 void detach(){auto* previous=attached;attached=nullptr;if(previous)syncDisplay(previous);}
 static void syncDisplay(ui::Display* display){
  if(!display)return;
  gfx::Region next;
  const auto& windows=display->getWindows();
  for(auto* shade:active())if(shade->owner.display()==display&&shade->owner.isVisible()){
   auto* host=shade->foreground?shade->foreground:shade->owner.window();
   if(!host)continue;
   const auto position=std::find(windows.begin(),windows.end(),host);
   if(position==windows.end()||!host->isVisible())continue;
   shade->attached=display;
   auto area=shade->wholeDisplay?display->bounds():shade->owner.bounds();
   area&=display->bounds();
   gfx::Region clip(area);
   // Display windows are ordered front to back. An embedded dialog shares
   // its host with the workspace and only excludes its own frame there.
   for(auto it=windows.begin();it!=position;++it)if((*it)->isVisible()){
    gfx::Region windowRegion;
    (*it)->getRegion(windowRegion);
    clip-=windowRegion;
   }
   if(shade->foreground){
    gfx::Region windowRegion;
    host->getRegion(windowRegion);
    clip-=windowRegion;
   }else clip-=gfx::Region(shade->dialog);
   next|=clip;
  }
  auto& states=composites();auto found=states.find(display);
  if(next.isEmpty()){if(found!=states.end()){display->removeLayer(found->second.layer);states.erase(found);}return;}
  // Allocate only on first use or display resize; dragging reuses this surface.
  const auto area=display->bounds();
  if(found==states.end()||found->second.layer->bounds()!=area){
   if(found!=states.end()){display->removeLayer(found->second.layer);states.erase(found);}
   auto surface=os::instance()->makeRgbaSurface(area.w,area.h);surface->clear();
   surface->drawRect(gfx::Rect(0,0,area.w,area.h),os::Paint(gfx::rgba(0,0,0,115)));
   Composite state;state.layer=ui::UILayer::Make();state.layer->setSurface(surface);state.layer->setPosition(area.origin());
   os::Paint blend;blend.blendMode(os::BlendMode::SrcOver);state.layer->setPaint(blend);
   // Install the clip before publishing the new layer.
   state.clip=next;state.layer->setClipRegion(next);display->addLayer(state.layer);
   found=states.emplace(display,std::move(state)).first;
  }
  auto& state=found->second;
  if(!std::equal(state.clip.begin(),state.clip.end(),next.begin(),next.end())){
   gfx::Region damage,uncovered;damage.createSubtraction(state.clip,next);uncovered.createSubtraction(next,state.clip);damage|=uncovered;
   state.clip=std::move(next);state.layer->setClipRegion(state.clip);
   for(const auto& rect:damage)display->dirtyRect(rect);
  }
 }
 void sync(){auto* display=owner.display();if(!display||!owner.isVisible()){detach();return;}if(attached!=display){detach();attached=display;}syncDisplay(display);}
};
inline void attachModalShade(ui::Window& window){
 auto shade=std::make_shared<ModalShade>(window,true);shade->foreground=&window;window.setProperty(shade);
}
}
