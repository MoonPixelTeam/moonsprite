#pragma once
#include "native_ui_motion_widgets.h"
#include "ui/window.h"
#include "ui/display.h"
#include "ui/tooltips.h"
#include "os/system.h"
#include <set>
namespace moon::ui_motion {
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
inline std::set<ui::UILayer*> entranceLayers;
inline bool entranceBlocked(ui::Display& display,const ui::UILayerRef& layer){for(const auto& item:display.layers()){if(item==layer)return false;if(entranceLayers.count(item.get()))return true;}return false;}
struct CompositionPlane {
 ui::Display* display=nullptr;ui::UILayerRef layer;os::SurfaceRef raw,flattened;
 std::function<ui::UILayerRef()> parent;std::function<void()> cancel,present,prepare;std::uint64_t serial=0;
};
inline std::map<ui::UILayer*,CompositionPlane> compositionPlanes;
inline std::uint64_t nextPlaneSerial=0;
struct PlaneIdentity {ui::UILayer* pointer=nullptr;std::uint64_t serial=0;};
inline PlaneIdentity planeIdentity(const ui::UILayerRef& layer){const auto at=compositionPlanes.find(layer.get());return at==compositionPlanes.end()?PlaneIdentity{}:PlaneIdentity{layer.get(),at->second.serial};}
inline ui::UILayerRef resolvePlane(PlaneIdentity identity){const auto at=compositionPlanes.find(identity.pointer);return at!=compositionPlanes.end()&&at->second.serial==identity.serial?at->second.layer:ui::UILayerRef{};}

inline os::SurfaceRef rawSurface(const ui::UILayerRef& layer){if(!layer)return {};const auto at=compositionPlanes.find(layer.get());return at==compositionPlanes.end()?layer->surface():at->second.raw;}
inline void setRawSurface(const ui::UILayerRef& layer,const os::SurfaceRef& surface){if(auto at=compositionPlanes.find(layer.get());at!=compositionPlanes.end()){at->second.raw=surface;at->second.flattened.reset();}layer->setSurface(surface);}
inline void registerPlane(ui::Display& display,const ui::UILayerRef& layer,std::function<ui::UILayerRef()> parent,std::function<void()> cancel,std::function<void()> present={},std::function<void()> prepare={}){compositionPlanes[layer.get()]={&display,layer,layer->surface(),{},std::move(parent),std::move(cancel),std::move(present),std::move(prepare),++nextPlaneSerial};}
inline ui::UILayerRef planeParent(const ui::UILayerRef& layer){
 const auto at=compositionPlanes.find(layer.get());if(at==compositionPlanes.end()||!at->second.parent)return {};
 const auto parent=at->second.parent();if(!parent||parent==layer)return {};const auto found=compositionPlanes.find(parent.get());if(found==compositionPlanes.end()||found->second.display!=at->second.display)return {};return parent;
}
inline os::SurfaceRef planeDestination(const ui::UILayerRef& layer,const os::SurfaceRef& back){const auto parent=planeParent(layer);return parent?rawSurface(parent):back;}
inline void cancelPlaneChildren(const ui::UILayerRef& layer){std::vector<std::function<void()>> callbacks;for(const auto& [key,node]:compositionPlanes)if(node.layer!=layer&&planeParent(node.layer)==layer&&node.cancel)callbacks.push_back(node.cancel);for(const auto& cancel:callbacks)cancel();}
inline bool requiresLiveRepaint(ui::Display* display,gfx::Rect area){if(!display||entranceLayers.empty())return false;for(const auto& [key,node]:compositionPlanes)if(node.display==display){const auto clip=node.layer->clipRegion().isEmpty()?display->bounds():node.layer->clipRegion().bounds();if(area.intersects(clip))return true;}return false;}
inline bool nestedInDisplay(ui::Display& display,const ui::UILayerRef& layer){const auto at=compositionPlanes.find(layer.get());return at!=compositionPlanes.end()&&at->second.display==&display&&bool(planeParent(layer));}
// Native children finish painting their own source planes before Display flips.
// Build each completed parent group once, then Display applies its own alpha.
inline void composeBeforeFlip(ui::Display& display){
 if(entranceLayers.empty()||compositionPlanes.empty())return;
 // CSS resolves a newly mounted animation with its first rendered style
 // frame. Native construction/layout can be expensive; arm once here after
 // source painting, so that work cannot consume the whole entrance duration.
 // Visibility may change after the last Timer (e.g. an entering Window
 // becomes an opaque native foreground). Refresh existing clips only; these
 // callbacks never release or create a plane during map traversal.
 for(auto& [key,plane]:compositionPlanes)if(plane.display==&display&&plane.prepare)plane.prepare();
 for(auto& [key,plane]:compositionPlanes)if(plane.display==&display&&plane.present){auto present=std::move(plane.present);plane.present={};present();}
 std::map<ui::UILayer*,std::vector<ui::UILayerRef>> children;std::vector<ui::UILayerRef> roots;
 for(const auto& layer:display.layers())if(auto at=compositionPlanes.find(layer.get());at!=compositionPlanes.end()&&at->second.display==&display){if(const auto parent=planeParent(layer))children[parent.get()].push_back(layer);else roots.push_back(layer);}
 std::set<ui::UILayer*> visiting,done;
 std::function<void(const ui::UILayerRef&)> compose=[&](const auto& layer){
  if(done.count(layer.get())||!visiting.insert(layer.get()).second)return;
  auto& plane=compositionPlanes.at(layer.get());const auto& list=children[layer.get()];
  for(const auto& child:list)compose(child);
  if(list.empty()){plane.flattened.reset();layer->setSurface(plane.raw);}
  else{
   if(!plane.flattened||plane.flattened->width()!=plane.raw->width()||plane.flattened->height()!=plane.raw->height())plane.flattened=os::instance()->makeRgbaSurface(plane.raw->width(),plane.raw->height(),plane.raw->colorSpace());
   auto& output=plane.flattened;output->clear();output->saveClip();if(!layer->clipRegion().isEmpty())output->clipRegion(layer->clipRegion());os::Paint own;own.blendMode(os::BlendMode::SrcOver);const gfx::Rect full(0,0,plane.raw->width(),plane.raw->height());output->drawSurface(plane.raw.get(),full,full,os::Sampling(),&own);
   for(const auto& child:list){output->saveClip();if(!child->clipRegion().isEmpty())output->clipRegion(child->clipRegion());const auto source=child->surface();const gfx::Rect area(0,0,source->width(),source->height());output->drawSurface(source.get(),area,gfx::Rect(area).offset(child->position()),os::Sampling(),&child->paint());output->restoreClip();}
   output->restoreClip();layer->setSurface(output);
  }
  visiting.erase(layer.get());done.insert(layer.get());
 };
 for(const auto& root:roots)compose(root);
}
os::SurfaceRef embeddedPaintSurface(ui::Widget&,const os::SurfaceRef&);
ui::UILayerRef embeddedParentLayer(ui::Widget&);

// CSS modal/popover opacity applies to the completed group of native children.
// Reuse MIT UI's existing UILayer and compositor, never a captured screen frame.
class EntranceLayer final:public ui::Property,public std::enable_shared_from_this<EntranceLayer> {
 ui::Window& window_;ui::Display* display_=nullptr;ui::UILayerRef layer_;gfx::Rect bounds_;Value alpha_{1};ui::Timer timer_;bool presented_=false;
 bool blocked()const{return display_&&layer_&&entranceBlocked(*display_,layer_);}

 void release(bool commit,bool invalidate=true){
  timer_.stop();if(!layer_)return;if(!commit)cancelPlaneChildren(layer_);
  if(commit&&display_&&window_.isVisible()){auto target=planeDestination(layer_,display_->backLayer()->surface());const auto source=rawSurface(layer_);auto rect=bounds_&display_->bounds();if(target&&source&&!rect.isEmpty()){os::Paint paint;paint.blendMode(os::BlendMode::SrcOver);target->drawSurface(source.get(),rect,rect,os::Sampling(),&paint);}}
  compositionPlanes.erase(layer_.get());entranceLayers.erase(layer_.get());if(display_)display_->removeLayer(layer_);layer_.reset();if(invalidate&&window_.isVisible())window_.invalidate();display_=nullptr;
 }
 void tick(){if(!window_.isVisible()){release(false);return;}if(!layer_)return;os::Paint paint;paint.blendMode(os::BlendMode::SrcOver);paint.skPaint().setAlphaf(float(alpha_.sample()));layer_->setPaint(paint);display_->dirtyRect(bounds_);if(presented_&&!alpha_.running()&&!blocked())release(true);}
 static bool popover(ui::Widget& widget){if(dynamic_cast<ui::TipWindow*>(&widget)||widget.type()==ui::kMenuWidget||widget.type()==ui::kMenuBoxWidget)return true;for(auto child:widget.children())if(popover(*child))return true;return false;}
public:
 static constexpr const char* key="moonsprite.ui-entrance-layer";
 explicit EntranceLayer(ui::Window& window):ui::Property(key),window_(window),timer_(16,&window){timer_.Tick.connect([this]{tick();});}
 ~EntranceLayer(){release(false,false);}
 static auto find(ui::Window& window){return std::dynamic_pointer_cast<EntranceLayer>(window.getProperty(key));}
 static void opened(ui::Window& window){
  if(window.isDesktop())return;auto prior=find(window);if(prior)prior->release(false);if(level!=Level::Normal&&level!=Level::Full)return;
  if(!prior){prior=std::make_shared<EntranceLayer>(window);window.setProperty(prior);}
  const auto weak=std::weak_ptr<EntranceLayer>(prior);WidgetState::get(window)->policyUpdate=[weak]{if(auto state=weak.lock())state->release(true);};
  prior->display_=window.display();if(!prior->display_)return;const auto back=prior->display_->backLayer()->surface();if(!back)return;
  auto surface=os::instance()->makeRgbaSurface(back->width(),back->height(),back->colorSpace());surface->clear();prior->bounds_=window.bounds();prior->layer_=ui::UILayer::Make();setRawSurface(prior->layer_,surface);prior->layer_->setClipRegion(gfx::Region(prior->bounds_));os::Paint paint;paint.blendMode(os::BlendMode::SrcOver);paint.skPaint().setAlpha(0);prior->layer_->setPaint(paint);prior->display_->addLayer(prior->layer_);entranceLayers.insert(prior->layer_.get());registerPlane(*prior->display_,prior->layer_,{},[weak]{if(auto group=weak.lock())group->release(false,false);},[weak]{if(auto group=weak.lock()){group->presented_=true;group->alpha_.retarget(1,duration(popover(group->window_)?Channel::Fast:Channel::Panel),Ease::Out);}});
  prior->presented_=false;prior->alpha_.reset(0);prior->timer_.start();window.invalidate();
 }
 static void closed(ui::Window& window){if(auto state=find(window))state->release(false,false);}
 static os::SurfaceRef paintSurface(ui::Widget& widget,const os::SurfaceRef& fallback){
  if((level!=Level::Normal&&level!=Level::Full)||entranceLayers.empty())return fallback;auto window=widget.window();if(!window)return fallback;auto state=find(*window);if(!state||!state->layer_)return embeddedPaintSurface(widget,fallback);
  const auto bounds=window->bounds();if(state->bounds_!=bounds){state->display_->dirtyRect(state->bounds_);state->bounds_=bounds;rawSurface(state->layer_)->clear();state->layer_->setClipRegion(gfx::Region(bounds));state->display_->dirtyRect(bounds);}
  const auto surface=rawSurface(state->layer_);if(surface->width()!=fallback->width()||surface->height()!=fallback->height()){auto next=os::instance()->makeRgbaSurface(fallback->width(),fallback->height(),fallback->colorSpace());next->clear();setRawSurface(state->layer_,next);window->invalidate();return embeddedPaintSurface(widget,next);}return embeddedPaintSurface(widget,surface);
 }
 ui::UILayerRef uiLayer()const{return layer_;}
 bool active()const{return bool(layer_);}
 double opacity()const{return alpha_.sample();}
 os::SurfaceRef surface()const{return layer_?rawSurface(layer_):os::SurfaceRef{};}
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
class EmbeddedEntranceLayer final:public ui::Property,public std::enable_shared_from_this<EmbeddedEntranceLayer> {
 ui::Widget& owner_;std::uint64_t token_=0;gfx::Rect bounds_;ui::Display* display_=nullptr;ui::UILayerRef layer_;Value alpha_{1};ui::Timer timer_;std::function<bool(ui::Widget&)> contains_;std::function<gfx::Region()> visible_;bool routeBackground_=false,presented_=false;Channel channel_=Channel::Panel;int slidePixels_=0;std::string parentName_;std::function<gfx::Rect()> boundsProvider_;
 std::vector<PlaneIdentity> publishedParents_;
 // Only live layout/paint paths inspect Widget properties. Component's property
 // map can itself be destructing when a layer's destructor cancels descendants.
 ui::UILayerRef resolveLiveParent()const{
  auto name=parentName_;std::set<std::string> seen;while(!name.empty()&&seen.insert(name).second){auto parent=std::dynamic_pointer_cast<EmbeddedEntranceLayer>(owner_.getProperty(name));if(!parent)break;if(parent->layer_)return parent->layer_;name=parent->parentName_;}
  if(auto parent=embeddedParentLayer(owner_))return parent;
  if(auto window=owner_.window())if(auto parent=EntranceLayer::find(*window);parent&&parent->active())return parent->uiLayer();return {};
 }
 ui::UILayerRef parentLayer()const{for(const auto& identity:publishedParents_)if(auto layer=resolvePlane(identity))return layer;return {};}
 void publishParents(){
  publishedParents_.clear();std::set<ui::UILayer*> seen;if(layer_)seen.insert(layer_.get());
  for(auto parent=resolveLiveParent();parent&&seen.insert(parent.get()).second;parent=planeParent(parent)){const auto identity=planeIdentity(parent);if(identity.pointer)publishedParents_.push_back(identity);}
 }
 void ensureSurface(){if(!layer_||!display_)return;const auto back=display_->backLayer()->surface(),source=rawSurface(layer_);if(source->width()==back->width()&&source->height()==back->height())return;auto next=os::instance()->makeRgbaSurface(back->width(),back->height(),back->colorSpace());next->clear();setRawSurface(layer_,next);owner_.invalidate();display_->dirtyRect(bounds_);}
 void refreshBounds(){if(!layer_||!boundsProvider_)return;const auto bounds=boundsProvider_();if(bounds==bounds_)return;display_->dirtyRect(bounds_);bounds_=bounds;if(bounds.isEmpty()){release(false);return;}rawSurface(layer_)->clear();layer_->setClipRegion(layerClip());display_->dirtyRect(bounds_);owner_.invalidate();}
 gfx::Region visibleRegion()const{auto region=visible_?visible_():gfx::Region(bounds_);region&=gfx::Region(bounds_);return region;}
 gfx::Region layerClip()const{auto region=visibleRegion();return region.isEmpty()?gfx::Region(gfx::Rect(-1,-1,1,1)):region;}
 void release(bool commit,bool invalidate=true){timer_.stop();if(!layer_)return;if(!commit)cancelPlaneChildren(layer_);if(commit&&display_&&owner_.isVisible()){auto target=planeDestination(layer_,display_->backLayer()->surface());const auto source=rawSurface(layer_);const auto rect=bounds_&display_->bounds();if(target&&source&&!rect.isEmpty()){target->saveClip();target->clipRegion(layerClip());os::Paint paint;paint.blendMode(os::BlendMode::SrcOver);target->drawSurface(source.get(),rect,rect,os::Sampling(),&paint);target->restoreClip();}}compositionPlanes.erase(layer_.get());entranceLayers.erase(layer_.get());if(display_)display_->removeLayer(layer_);layer_.reset();if(invalidate&&owner_.isVisible())owner_.invalidate();display_=nullptr;}
 void tick(){if(!owner_.isVisible()){release(false);return;}ensureSurface();refreshBounds();if(!layer_)return;layer_->setClipRegion(layerClip());os::Paint paint;paint.blendMode(os::BlendMode::SrcOver);const double alpha=alpha_.sample();paint.skPaint().setAlphaf(float(alpha));layer_->setPaint(paint);layer_->setPosition({0,int(std::lround(slidePixels_*(1-alpha)))});display_->dirtyRect(bounds_);if(presented_&&!alpha_.running()&&!entranceBlocked(*display_,layer_))release(true);}
public:
 static constexpr const char* key="moonsprite.ui-modal-entrance-layer";
 explicit EmbeddedEntranceLayer(ui::Widget& owner,const char* name=key):ui::Property(name),owner_(owner),timer_(16,&owner){timer_.Tick.connect([this]{tick();});}
 ~EmbeddedEntranceLayer(){release(false,false);}
 static auto find(ui::Widget& owner,const char* name=key){return std::dynamic_pointer_cast<EmbeddedEntranceLayer>(owner.getProperty(name));}
 double opacity()const{return alpha_.sample();}
 os::SurfaceRef surface()const{return layer_?rawSurface(layer_):os::SurfaceRef{};}
 static bool active(ui::Widget& owner,const char* name=key){const auto group=find(owner,name);return group&&bool(group->layer_);}
 static void sync(ui::Widget& owner,std::uint64_t token,gfx::Rect bounds,std::function<bool(ui::Widget&)> contains,const char* name=key,bool routeBackground=false,std::function<gfx::Region()> visible={},const char* parentName=nullptr,std::function<gfx::Rect()> boundsProvider={},Channel channel=Channel::Panel,int slidePixels=0){
  auto group=find(owner,name);if(!group){if(!token||(level!=Level::Normal&&level!=Level::Full))return;group=std::make_shared<EmbeddedEntranceLayer>(owner,name);owner.setProperty(group);const auto weak=std::weak_ptr<EmbeddedEntranceLayer>(group);WidgetState::get(owner)->policyUpdates[name]=[weak]{if(auto live=weak.lock()){live->release(true);if(level!=Level::Normal&&level!=Level::Full)live->token_=0;}};auto registry=std::dynamic_pointer_cast<EmbeddedGroups>(owner.getProperty(EmbeddedGroups::key));if(!registry){registry=std::make_shared<EmbeddedGroups>();owner.setProperty(registry);}registry->groups.push_back(group);}
  group->contains_=std::move(contains);group->routeBackground_=routeBackground;group->visible_=std::move(visible);group->parentName_=parentName?parentName:"";group->boundsProvider_=std::move(boundsProvider);group->channel_=channel;group->slidePixels_=slidePixels;group->publishParents();
  if(level!=Level::Normal&&level!=Level::Full){group->release(false);group->token_=0;return;}
  if(group->getName().find(columnEntrancePrefix)==0)if(auto registry=std::dynamic_pointer_cast<EmbeddedGroups>(owner.getProperty(EmbeddedGroups::key)))registry->columnsSeen=true;
  if(group->token_==token){group->ensureSurface();if(group->layer_)group->layer_->setClipRegion(group->layerClip());if(group->layer_&&bounds.isEmpty()){group->release(false);return;}if(group->layer_&&group->bounds_!=bounds){group->display_->dirtyRect(group->bounds_);group->bounds_=bounds;rawSurface(group->layer_)->clear();group->layer_->setClipRegion(group->layerClip());group->display_->dirtyRect(bounds);owner.invalidate();}return;}
  group->release(false);group->token_=token;if(!token||bounds.isEmpty()||(level!=Level::Normal&&level!=Level::Full))return;group->display_=owner.display();if(!group->display_)return;auto back=group->display_->backLayer()->surface();if(!back)return;group->bounds_=bounds;group->layer_=ui::UILayer::Make();group->layer_->setPosition({0,group->slidePixels_});auto surface=os::instance()->makeRgbaSurface(back->width(),back->height(),back->colorSpace());surface->clear();setRawSurface(group->layer_,surface);group->layer_->setClipRegion(group->layerClip());os::Paint paint;paint.blendMode(os::BlendMode::SrcOver);paint.skPaint().setAlpha(0);group->layer_->setPaint(paint);group->display_->addLayer(group->layer_);entranceLayers.insert(group->layer_.get());const auto planeWeak=std::weak_ptr<EmbeddedEntranceLayer>(group);registerPlane(*group->display_,group->layer_,[planeWeak]{if(auto live=planeWeak.lock())return live->parentLayer();return ui::UILayerRef{};},[planeWeak]{if(auto live=planeWeak.lock()){live->release(false,false);live->token_=0;}},[planeWeak]{if(auto live=planeWeak.lock()){live->presented_=true;live->alpha_.retarget(1,duration(live->channel_),Ease::Out);}},[planeWeak]{if(auto live=planeWeak.lock();live&&live->layer_){live->publishParents();live->layer_->setClipRegion(live->layerClip());}});group->presented_=false;group->alpha_.reset(0);group->timer_.start();owner.invalidate();
 }
 // Partition only original back-layer UI paints. Existing offscreen caches,
 // transparent-parent replays and named targets keep their original surface.
 template<class Draw> static bool partitionColumns(ui::Widget& owner,ui::Graphics& graphics,const Draw& draw,bool backgroundPass,gfx::Color backdrop=0){
  if((level!=Level::Normal&&level!=Level::Full)||entranceLayers.empty()||!owner.display()||graphics.display()!=owner.display())return false;
  const bool originalBack=graphics.getInternalSurface()==owner.display()->backLayer()->surface().get();const auto workspace=find(owner,workspaceEntranceKey);
  if(!originalBack&&(!workspace||!workspace->layer_||graphics.getInternalSurface()!=rawSurface(workspace->layer_).get()))return false;
  auto registry=std::dynamic_pointer_cast<EmbeddedGroups>(owner.getProperty(EmbeddedGroups::key));if(!registry||registry->partitioning)return false;
  auto source=dynamic_cast<os::SkiaSurface*>(graphics.getInternalSurface());if(!source)return false;
  gfx::Region clip;source->canvas().temporary_internal_getRgnClip(&clip.skRegion());
  struct Part{std::shared_ptr<EmbeddedEntranceLayer> group;gfx::Region clip;};std::vector<Part> parts;auto outside=clip;
  for(const auto& weak:registry->groups)if(auto group=weak.lock();group&&group->layer_&&group->getName().find(columnEntrancePrefix)==0&&(!backgroundPass||group->routeBackground_)){
   auto region=clip;region&=gfx::Region(group->bounds_);if(region.isEmpty())continue;outside-=region;parts.push_back({group,region});
  }
  if(parts.empty())return false;
  struct Guard{bool& flag;Guard(bool& flag):flag(flag){flag=true;}~Guard(){flag=false;}}guard(registry->partitioning);
  const auto matrix=graphics.matrix();
  for(auto& part:parts){
   if(backgroundPass){graphics.save();graphics.resetMatrix();graphics.getInternalSurface()->clipRegion(part.clip);os::Paint paint;paint.color(originalBack?backdrop:gfx::rgba(0,0,0,0));paint.blendMode(os::BlendMode::Src);graphics.getInternalSurface()->drawRect(part.group->bounds_,paint);graphics.restore();}
   ui::Graphics target(graphics.display(),rawSurface(part.group->layer_),graphics.getInternalDeltaX(),graphics.getInternalDeltaY());target.save();target.resetMatrix();target.getInternalSurface()->clipRegion(part.clip);target.setMatrix(matrix);draw(target);target.restore();
  }
  graphics.save();graphics.resetMatrix();graphics.getInternalSurface()->clipRegion(outside);graphics.setMatrix(matrix);if(!outside.isEmpty())draw(graphics);graphics.restore();return true;
 }
 // Split the existing Editor paint at the actual workspace surface boundary.
 // Original backing retains its plain underlay; the source is still painted
 // through the same editor routine, including existing caches and clip holes.
 template<class Draw> static bool partitionSurface(ui::Widget& owner,const char* name,ui::Graphics& graphics,gfx::Color backdrop,const Draw& draw){
  if(entranceLayers.empty()||!owner.display()||graphics.display()!=owner.display()||graphics.getInternalSurface()!=owner.display()->backLayer()->surface().get())return false;
  auto group=find(owner,name);auto registry=std::dynamic_pointer_cast<EmbeddedGroups>(owner.getProperty(EmbeddedGroups::key));if(!group||!group->layer_||!registry||registry->partitioningSurface)return false;
  group->ensureSurface();
  auto source=dynamic_cast<os::SkiaSurface*>(graphics.getInternalSurface());if(!source)return false;
  gfx::Region clip;source->canvas().temporary_internal_getRgnClip(&clip.skRegion());auto inside=clip;inside&=group->visibleRegion();if(inside.isEmpty())return false;auto outside=clip;outside-=inside;
  struct Guard{bool& flag;Guard(bool& value):flag(value){flag=true;}~Guard(){flag=false;}}guard(registry->partitioningSurface);
  const auto matrix=graphics.matrix();graphics.save();graphics.resetMatrix();graphics.getInternalSurface()->clipRegion(inside);os::Paint underlay;underlay.color(backdrop);underlay.blendMode(os::BlendMode::Src);graphics.getInternalSurface()->drawRect(group->bounds_,underlay);graphics.restore();
  ui::Graphics target(graphics.display(),rawSurface(group->layer_),graphics.getInternalDeltaX(),graphics.getInternalDeltaY());target.save();target.resetMatrix();target.getInternalSurface()->clipRegion(inside);target.setMatrix(matrix);draw(target);target.restore();
  graphics.save();graphics.resetMatrix();graphics.getInternalSurface()->clipRegion(outside);graphics.setMatrix(matrix);if(!outside.isEmpty())draw(graphics);graphics.restore();return true;
 }
 // Child-owner content must retain the existing logical host's occlusion
 // even after that host's temporary entrance layer has finished.
 static gfx::Region ancestorClip(ui::Widget& widget,gfx::Region fallback){
  for(auto current=widget.parent();current;current=current->parent())if(auto registry=std::dynamic_pointer_cast<EmbeddedGroups>(current->getProperty(EmbeddedGroups::key))){gfx::Region selected;int depth=-1;
   for(const auto& weak:registry->groups)if(auto group=weak.lock();group&&group->contains_&&group->visible_&&group->contains_(widget)){const int next=group->depth();if(next<depth)continue;auto region=group->visible_();if(next>depth||(selected.isEmpty()&&!region.isEmpty())){selected=region;depth=next;}}
   if(depth>=0){fallback&=selected;return fallback;}
  }return fallback;
 }
 // Route only existing custom-drawn body content, preserving the current
 // device clip/matrix and original parent background. Explicit offscreen paints
 // retain their supplied target, like the regular widget replay adapter.
 template<class Draw> static void paintContent(ui::Widget& owner,const char* name,ui::Graphics& graphics,gfx::Rect logicalBounds,const Draw& draw){
  auto group=find(owner,name);if(!group||!group->layer_||!owner.display()||graphics.display()!=owner.display()){draw(graphics);return;}
  bool canonical=graphics.getInternalSurface()==owner.display()->backLayer()->surface().get();
  for(const auto& [key,plane]:compositionPlanes)if(plane.display==owner.display()&&(plane.raw.get()==graphics.getInternalSurface()||plane.flattened.get()==graphics.getInternalSurface()))canonical=true;
  auto source=dynamic_cast<os::SkiaSurface*>(graphics.getInternalSurface());if(!canonical||!source){draw(graphics);return;}
  gfx::Region clip;source->canvas().temporary_internal_getRgnClip(&clip.skRegion());clip&=group->visibleRegion();if(clip.isEmpty())return;
  ui::Graphics target(graphics.display(),rawSurface(group->layer_),graphics.getInternalDeltaX(),graphics.getInternalDeltaY());target.save();target.resetMatrix();target.getInternalSurface()->clipRegion(clip);target.setMatrix(graphics.matrix());os::Paint clear;clear.color(gfx::rgba(0,0,0,0));clear.blendMode(os::BlendMode::Src);target.drawRect(logicalBounds,clear);draw(target);target.restore();
 }
 ui::UILayerRef uiLayer()const{return layer_;}
 int depth()const{int count=0;auto name=parentName_;std::set<std::string> seen;while(!name.empty()&&seen.insert(name).second){auto parent=std::dynamic_pointer_cast<EmbeddedEntranceLayer>(owner_.getProperty(name));if(!parent)break;++count;name=parent->parentName_;}return count;}
 bool descendsFrom(const std::string& ancestor)const{auto name=parentName_;std::set<std::string> seen;while(!name.empty()&&seen.insert(name).second){if(name==ancestor)return true;auto parent=std::dynamic_pointer_cast<EmbeddedEntranceLayer>(owner_.getProperty(name));if(!parent)break;name=parent->parentName_;}return false;}
 bool accepts(ui::Widget& widget)const{return layer_&&contains_&&contains_(widget);}
 static void translate(ui::Widget& owner,const char* name,gfx::Point delta){
  if(entranceLayers.empty()||delta==gfx::Point())return;auto group=find(owner,name);if(!group||!group->layer_)return;const auto previous=group->bounds_;
  rawSurface(group->layer_)->scrollTo(previous,delta.x,delta.y);group->bounds_.offset(delta);group->layer_->setClipRegion(group->layerClip());group->display_->dirtyRect(previous|group->bounds_);
 }
 static void orderColumns(ui::Widget& owner,const std::vector<std::string>& names){
  auto display=owner.display();if(!display)return;const auto old=display->layers();std::vector<ui::UILayerRef> ordered;std::size_t first=old.size();
  for(const auto& name:names)if(auto group=find(owner,name.c_str());group&&group->layer_){ordered.push_back(group->layer_);const auto at=std::find(old.begin(),old.end(),group->layer_);if(at!=old.end())first=std::min(first,std::size_t(at-old.begin()));}
  if(ordered.empty()||first==0||first==old.size())return;auto next=old;next.erase(std::remove_if(next.begin(),next.end(),[&](const auto& layer){return std::find(ordered.begin(),ordered.end(),layer)!=ordered.end();}),next.end());next.insert(next.begin()+1,ordered.begin(),ordered.end());if(next==old)return;
  for(std::size_t i=1;i<old.size();++i)display->removeLayer(old[i]);for(std::size_t i=1;i<next.size();++i)display->addLayer(next[i]);
 }
 os::SurfaceRef surfaceFor(ui::Widget& widget,const os::SurfaceRef& fallback){if(!layer_||!contains_||!contains_(widget))return {};refreshBounds();if(!layer_)return {};auto surface=rawSurface(layer_);if(surface->width()!=fallback->width()||surface->height()!=fallback->height()){surface=os::instance()->makeRgbaSurface(fallback->width(),fallback->height(),fallback->colorSpace());surface->clear();setRawSurface(layer_,surface);owner_.invalidate();}return surface;}
};
// Named content inside an actual native child widget inherits its nearest
// registered ancestor owner (e.g. TabletAssistPanel inside a floating column).
inline ui::UILayerRef embeddedParentLayer(ui::Widget& widget){
 for(auto current=widget.parent();current;current=current->parent())if(auto registry=std::dynamic_pointer_cast<EmbeddedGroups>(current->getProperty(EmbeddedGroups::key))){std::shared_ptr<EmbeddedEntranceLayer> selected;int depth=-1;for(const auto& weak:registry->groups)if(auto group=weak.lock();group&&group->accepts(widget)&&group->depth()>depth){selected=group;depth=group->depth();}if(selected)return selected->uiLayer();}return {};
}
inline bool paintsToGroup(ui::Widget& widget){
 if(entranceLayers.empty()||(level!=Level::Normal&&level!=Level::Full))return false;
 if(auto window=widget.window())if(auto group=EntranceLayer::find(*window);group&&group->active())return true;
 for(auto current=&widget;current;current=current->parent())if(auto registry=std::dynamic_pointer_cast<EmbeddedGroups>(current->getProperty(EmbeddedGroups::key)))for(const auto& weak:registry->groups)if(auto group=weak.lock();group&&group->accepts(widget))return true;
 return false;
}
inline bool enteringColumn(ui::Widget& owner,int id){return !entranceLayers.empty()&&EmbeddedEntranceLayer::active(owner,(std::string(columnEntrancePrefix)+std::to_string(id)).c_str());}
// Widget::paint's existing parent/sibling replay must keep each UI owner on
// its canonical target. Explicit offscreen rendering retains its given target.
inline os::SurfaceRef replayPaintSurface(ui::Widget& widget,const os::SurfaceRef& requested){
 if(entranceLayers.empty()||!widget.display())return requested;auto display=widget.display();bool uiTarget=false;for(const auto& layer:display->layers())if(layer->surface()==requested||rawSurface(layer)==requested){uiTarget=true;break;}if(!uiTarget)return requested;
 return EntranceLayer::paintSurface(widget,display->backLayer()->surface());
}
// Clear a transparent control's previous pixels before the original parent
// replay. Siblings in the same group repaint on that target; ungrouped parent
// backgrounds repaint on their own target, so old short labels cannot linger.
inline void prepareGroupReplay(ui::Widget& widget,ui::Graphics& graphics){
 if(!paintsToGroup(widget)||!widget.display())return;
 const auto target=EntranceLayer::paintSurface(widget,widget.display()->backLayer()->surface());if(target.get()!=graphics.getInternalSurface())return;
 graphics.save();graphics.resetMatrix();os::Paint clear;clear.color(gfx::rgba(0,0,0,0));clear.blendMode(os::BlendMode::Src);graphics.drawRect(widget.clientBounds(),clear);graphics.restore();
}
inline os::SurfaceRef embeddedPaintSurface(ui::Widget& widget,const os::SurfaceRef& fallback){for(auto current=&widget;current;current=current->parent()){
 std::shared_ptr<EmbeddedEntranceLayer> selected;int depth=-1;auto modal=EmbeddedEntranceLayer::find(*current);const bool modalOwns=modal&&modal->accepts(widget);
 if(auto registry=std::dynamic_pointer_cast<EmbeddedGroups>(current->getProperty(EmbeddedGroups::key)))for(auto at=registry->groups.rbegin();at!=registry->groups.rend();++at)if(auto group=at->lock();group&&group->accepts(widget)){
  if(modalOwns&&group!=modal&&!group->descendsFrom(EmbeddedEntranceLayer::key))continue;const int next=group->depth();if(next>depth){selected=group;depth=next;}
 }
 if(selected)if(auto surface=selected->surfaceFor(widget,fallback))return surface;
 }return fallback;}

}
