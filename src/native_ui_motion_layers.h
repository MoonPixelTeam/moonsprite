#pragma once
#include "native_ui_motion_widgets.h"
#include "ui/window.h"
#include "ui/display.h"
#include "ui/tooltips.h"
#include "os/system.h"
#include <set>
namespace moon::ui_motion {
// Native foreground modality without entering a nested VM-blocking event loop.
inline constexpr const char* asyncModalKey="moonsprite.async-modal";
// Input-only children whose pixels are part of their parent's alpha group.
// They must neither cut holes in that group nor replay its background.
inline bool parentPainted(ui::Widget& widget){return bool(widget.getProperty("moonsprite.parent-painted"));}
// LAF cuts real Windows, while nested controls in sibling columns need their
// logical host's occlusion too (notably MenuBar's child menu items).
struct HostPaintClip final:ui::Property {
 static constexpr const char* key="moonsprite.host-paint-clip";
 std::function<gfx::Region(ui::Widget&,gfx::Region)> clip;
 HostPaintClip():ui::Property(key){}
};
// Directly restore a host's local background for a transparent child. The
// host can decline when the child overlaps other content or the frame alpha.
struct HostControlBackdrop final:ui::Property {
 static constexpr const char* key="moonsprite.host-control-backdrop";
 std::function<bool(ui::Widget&,ui::Graphics&,const gfx::Rect&)> paint;
 HostControlBackdrop():ui::Property(key){}
};
inline constexpr const char* backdropPassthroughKey="moonsprite.backdrop-passthrough";
inline bool paintControlBackdrop(ui::Widget& child,ui::Graphics& graphics){
 const auto damage=graphics.getClipBounds().offset(child.bounds().origin());
 if(damage.isEmpty())return false;
 auto* branch=&child;
 for(auto* parent=branch->parent();parent;branch=parent,parent=parent->parent()){
  if(auto backdrop=std::dynamic_pointer_cast<HostControlBackdrop>(parent->getProperty(HostControlBackdrop::key)))
   return backdrop->paint(*branch,graphics,damage);
  if(!parent->hasProperty(backdropPassthroughKey)||!parent->bounds().contains(damage))return false;
  for(auto* sibling:parent->children())
   if(sibling!=branch&&sibling->bounds().intersects(damage)&&sibling->isVisible()&&!parentPainted(*sibling))return false;
 }
 return false;
}
class ScopedHostPaintClip {
 ui::Graphics& graphics_;
public:
 ScopedHostPaintClip(ui::Widget& widget,ui::Graphics& graphics):graphics_(graphics){
  graphics_.saveClip();if(!widget.display()||graphics.display()!=widget.display())return;
  for(auto parent=widget.parent();parent;parent=parent->parent())if(auto policy=std::dynamic_pointer_cast<HostPaintClip>(parent->getProperty(HostPaintClip::key))){
   auto region=gfx::Region(graphics.getClipBounds());region.offset(widget.bounds().origin());
   region=policy->clip(widget,std::move(region));region.offset(-widget.bounds().origin());graphics_.clipRegion(region);break;
  }
 }
 ~ScopedHostPaintClip(){graphics_.restoreClip();}
};
// Animation rendering layers were retired on 2026-12-04. Preserve the static
// host clip above and the call signatures below while callers draw directly.
inline std::set<ui::UILayer*> entranceLayers;
struct CompositionPlane {ui::Display* display=nullptr;ui::UILayerRef layer;os::SurfaceRef raw,flattened;std::function<ui::UILayerRef()> parent;std::function<void()> cancel,present,prepare;std::uint64_t serial=0;};
inline std::map<ui::UILayer*,CompositionPlane> compositionPlanes;
inline bool requiresLiveRepaint(ui::Display*,gfx::Rect){return false;}
inline bool nestedInDisplay(ui::Display&,const ui::UILayerRef&){return false;}
inline ui::UILayerRef planeParent(const ui::UILayerRef&){return {};}
inline void composeBeforeFlip(ui::Display&){}
class EntranceLayer final:public ui::Property {
public:
 static constexpr const char* key="moonsprite.ui-entrance-layer";
 explicit EntranceLayer(ui::Window&):ui::Property(key){}
 static std::shared_ptr<EntranceLayer> find(ui::Window&){return {};}
 static void opened(ui::Window&){}
 static void closed(ui::Window&){}
 static os::SurfaceRef paintSurface(ui::Widget&,const os::SurfaceRef& fallback){return fallback;}
 ui::UILayerRef uiLayer()const{return {};}
 bool active()const{return false;}
 double opacity()const{return 1;}
 os::SurfaceRef surface()const{return {};}
};
class EmbeddedEntranceLayer;
struct EmbeddedGroups final:ui::Property {
 static constexpr const char* key="moonsprite.ui-embedded-groups";
 std::vector<std::weak_ptr<EmbeddedEntranceLayer>> groups;bool partitioning=false,partitioningSurface=false,columnsSeen=false;
 EmbeddedGroups():ui::Property(key){}
};
inline constexpr const char* workspaceEntranceKey="moonsprite.ui-workspace-entrance";
inline constexpr const char* columnEntrancePrefix="moonsprite.ui-column-entrance.";
inline constexpr const char* dockStackEntrancePrefix="moonsprite.ui-dock-stack.";
inline constexpr const char* settingsBodyEntrancePrefix="moonsprite.ui-settings-body.";
inline constexpr const char* tabletInputEntranceKey="moonsprite.ui-tablet-input-entrance";
class EmbeddedEntranceLayer final:public ui::Property {
public:
 static constexpr const char* key="moonsprite.ui-modal-entrance-layer";
 explicit EmbeddedEntranceLayer(ui::Widget&,const char* name=key):ui::Property(name){}
 static std::shared_ptr<EmbeddedEntranceLayer> find(ui::Widget&,const char* =key){return {};}
 static bool active(ui::Widget&,const char* =key){return false;}
 static void sync(ui::Widget&,std::uint64_t,gfx::Rect,std::function<bool(ui::Widget&)>,const char* =key,bool=false,std::function<gfx::Region()> ={},const char* =nullptr,std::function<gfx::Rect()> ={},Channel=Channel::Panel,int=0){}
 template<class Draw>static bool partitionColumns(ui::Widget&,ui::Graphics&,const Draw&,bool,gfx::Color=0){return false;}
 template<class Draw>static bool partitionSurface(ui::Widget&,const char*,ui::Graphics&,gfx::Color,const Draw&){return false;}
 static gfx::Region ancestorClip(ui::Widget&,gfx::Region fallback){return fallback;}
 template<class Draw>static void paintContent(ui::Widget&,const char*,ui::Graphics& graphics,gfx::Rect,const Draw& draw){draw(graphics);}
 static void translate(ui::Widget&,const char*,gfx::Point){}
 static void orderColumns(ui::Widget&,const std::vector<std::string>&){}
 ui::UILayerRef uiLayer()const{return {};}
 double opacity()const{return 1;}
 os::SurfaceRef surface()const{return {};}
 int depth()const{return 0;}
 bool descendsFrom(const std::string&)const{return false;}
 bool accepts(ui::Widget&)const{return false;}
 os::SurfaceRef surfaceFor(ui::Widget&,const os::SurfaceRef& fallback){return fallback;}
};
inline ui::UILayerRef embeddedParentLayer(ui::Widget&){return {};}
inline bool paintsToGroup(ui::Widget&){return false;}
inline bool enteringColumn(ui::Widget&,int){return false;}
inline os::SurfaceRef replayPaintSurface(ui::Widget&,const os::SurfaceRef& requested){return requested;}
inline void prepareGroupReplay(ui::Widget&,ui::Graphics&){}
inline os::SurfaceRef embeddedPaintSurface(ui::Widget&,const os::SurfaceRef& fallback){return fallback;}
}
