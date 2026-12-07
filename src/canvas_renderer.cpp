#include "layer_move_composite_cache.h"
#include "layer_style_preview_cache.h"
#include "canvas_raster_window.h"
#include "canvas_renderer.h"
#include "canvas_screen_cache_scope.h"
#include "layer_style_sampler.h"
#include "canvas_surface_draw.h"
#include "os/skia/skia_surface.h"
#include "include/core/SkImage.h"
#include "relative_luminance.h"
#include "layer_compositor.h"
#include "cel_properties.h"
#include "raster_geometry.h"
#include "os/sampling.h"
#include "ui/paint.h"
#include "include/core/SkShader.h"
#include "include/core/SkTileMode.h"
#include <stdexcept>
#include <cstdlib>
#include <future>
#include <thread>
#include <cstring>
namespace moon {
namespace {
struct DisplayScene {
 const os::Surface* source=nullptr;std::uint64_t identity=0,uploads=0,pendingUpload=0;
 gfx::Rect box;gfx::RectT<double> target;gfx::Color a=0,b=0;double cell=0;
 os::SurfaceRef pixels,screen;PixelRegion dirty;bool smooth=false,sourceWindowChanged=false;
 SkMatrix screenMatrix;gfx::Size screenSize;bool screenValid=false;
};
thread_local std::array<DisplayScene,4> displayScenes;
thread_local unsigned nextDisplayScene=0;
// Source-sized opaque tiles avoid repeating checker shading and alpha blending
// for every enlarged device pixel. Four slots, at most 32 MiB in total.
struct OpaqueScene {
 const os::Surface* source=nullptr;std::uint64_t identity=0,uploads=0;
 gfx::Color a=0,b=0;int checkerSize=0;bool solid=false;os::SurfaceRef pixels;
 std::uint64_t observedUploads=0;unsigned stableDraws=0;
};
thread_local std::array<OpaqueScene,4> opaqueScenes;
thread_local unsigned nextOpaqueScene=0;
// Integer nearest enlargement can replicate an expanded row instead of running
// the general image sampler for every device pixel. Only opaque CPU surfaces,
// identity transforms and rectangular clips qualify; all other draws fall back.
bool drawOpaqueIntegerRows(ui::Graphics& g,os::Surface& source,const gfx::RectT<double>& target,int scale){

 if(scale<2||!g.matrix().skMatrix().isIdentity()||std::getenv("MOONSPRITE_INTEGER_ROWS_REFERENCE"))return false;
 auto* src=dynamic_cast<os::SkiaSurface*>(&source);auto* dst=dynamic_cast<os::SkiaSurface*>(g.getInternalSurface());
 if(!src||!dst||!src->isValid()||!dst->isValid())return false;
 auto& canvas=dst->canvas();if(!canvas.isClipRect())return false;
 auto input=src->bitmap().pixmap();auto output=dst->bitmap().pixmap();
 if(input.colorType()!=output.colorType()||input.info().bytesPerPixel()!=4||!input.addr()||!output.addr())return false;
 if(!SkColorSpace::Equals(input.colorSpace(),output.colorSpace()))return false;
 const int x=int(target.x)+g.getInternalDeltaX(),y=int(target.y)+g.getInternalDeltaY();
 auto clip=canvas.getDeviceClipBounds();clip.intersect(SkIRect::MakeXYWH(x,y,int(target.w),int(target.h)));clip.intersect(SkIRect::MakeWH(output.width(),output.height()));
 if(clip.isEmpty())return true;
 os::SurfaceLock sourceLock(src),destinationLock(dst);
 const int left=clip.left(),right=clip.right();
 for(int top=clip.top();top<clip.bottom();){
  const int sy=(top-y)/scale,end=std::min(clip.bottom(),y+(sy+1)*scale);
  auto* row=output.writable_addr32(left,top);const auto* from=input.addr32(0,sy);
  for(int column=left;column<right;){const int sx=(column-x)/scale,stop=std::min(right,x+(sx+1)*scale);std::fill(row+column-left,row+stop-left,from[sx]);column=stop;}
  for(int next=top+1;next<end;++next)std::memcpy(output.writable_addr32(left,next),row,std::size_t(right-left)*4);
  top=end;
 }
 dst->bitmap().notifyPixelsChanged();
 // Register Graphics damage through its public painter; SrcOver with zero
 // alpha is a raster no-op, while Graphics retains the presentation bounds.
 ui::Paint damage(gfx::rgba(0,0,0,0));damage.blendMode(os::BlendMode::SrcOver);g.drawRect(gfx::Rect(target),damage);return true;
}

// Graphics::getClipBounds is a device clip with only the widget offset removed.
// Legacy clips the rotation scene in unrotated coordinates. Invert the complete
// view matrix before using a clip to crop source content.
gfx::RectT<double> canvasSceneClip(ui::Graphics& g,bool wholeSurface=false){
 const float dx=float(g.getInternalDeltaX()),dy=float(g.getInternalDeltaY());
 const auto clip=wholeSurface?gfx::Rect(-int(dx),-int(dy),g.getInternalSurface()->width(),g.getInternalSurface()->height()):g.getClipBounds();SkMatrix inverse;
 if(!g.matrix().skMatrix().invert(&inverse))return {};
 const auto rect=inverse.mapRect(SkRect::MakeXYWH(float(clip.x)+dx,float(clip.y)+dy,float(clip.w),float(clip.h)));
 return {double(rect.x()-dx),double(rect.y()-dy),double(rect.width()),double(rect.height())};
}
}

void uploadRgbaRegion(os::Surface& target,const timeline::Pixel* source,int width,int height,std::size_t rowPixels,int x,int y){
  if(!source || width<1 || height<1 || rowPixels<std::size_t(width) || x<0 || y<0 || width>target.width()-x || height>target.height()-y)throw std::invalid_argument("Invalid RGBA upload region source="+std::to_string(bool(source))+" size="+std::to_string(width)+"x"+std::to_string(height)+" stride="+std::to_string(rowPixels)+" origin="+std::to_string(x)+","+std::to_string(y)+" target="+std::to_string(target.width())+"x"+std::to_string(target.height()));
  os::SurfaceLock lock(&target);
  auto* skia=dynamic_cast<os::SkiaSurface*>(&target);
  if(skia && skia->canvas().writePixels(SkImageInfo::Make(width,height,kRGBA_8888_SkColorType,kUnpremul_SkAlphaType),source,rowPixels*sizeof(timeline::Pixel),x,y))return;
  for(int row=0;row<height;++row)for(int col=0;col<width;++col){const auto p=source[std::size_t(row)*rowPixels+col];ui::Paint paint(gfx::rgba(p&255,(p>>8)&255,(p>>16)&255,p>>24));paint.blendMode(os::BlendMode::Src);target.drawRect(gfx::Rect(x+col,y+row,1,1),paint);}
}
void CanvasRenderer::setOnionSkin(OnionSkinSettings settings,bool playing){
 const bool effective=settings.enabled && (!playing || settings.showDuringPlayback);
 if(onion_.enabled!=effective || onion_.allLayers!=settings.allLayers || onion_.previousFrames!=settings.previousFrames || onion_.nextFrames!=settings.nextFrames || onion_.previousOpacity!=settings.previousOpacity || onion_.nextOpacity!=settings.nextOpacity || onion_.previousColor!=settings.previousColor || onion_.nextColor!=settings.nextColor)++onionGeneration_;
 onion_=settings;onion_.enabled=effective;onionPlaying_=playing;
}
void CanvasRenderer::noteChange(const Document& doc) {
  if(!content_ || identity_!=doc.identity() || doc.contentRevision()==revision_) return;
  // Multiple UI consumers can report the same revision (pointer-up after the
  // last sample). That must not discard the preceding accumulated damage.
  if(pendingRevision_==doc.contentRevision())return;
  const auto previous=pendingChange_.empty()?revision_:pendingRevision_;
  if(doc.contentRevision()!=previous+1) {pendingChange_={};pendingRegions_.clear();pendingRevision_=0;return;}
  const auto region=doc.lastContentChange();
  if(!region.empty()) {
    pendingChange_.include(region.x,region.y);pendingChange_.include(region.x+region.w-1,region.y+region.h-1);
    // Legacy canvas-composite-cache keeps bounded disjoint dirty rectangles.
    // Keep their exact union; only collapse when fragmentation exceeds its
    // normal 32-region bound, never allocate a canvas-sized scratch mask.
    pendingRegions_|=gfx::Region(gfx::Rect(region.x,region.y,region.w,region.h));
    if(pendingRegions_.size()>32)pendingRegions_=gfx::Region(gfx::Rect(pendingChange_.x,pendingChange_.y,pendingChange_.w,pendingChange_.h));
  }
  pendingRevision_=doc.contentRevision();
}
// Dirty-rectangle adapter, retaining the last displayed preview footprint.
bool CanvasRenderer::syncTilemapPreview(const Document& doc,const std::string& frame,bool eligible){
 const auto* next=doc.tilemapPreviewRegions();const auto& state=doc.displayTimeline().state();
 const bool simple=state.groups.empty()&&state.masks.empty()&&!doc.maskIsolated()&&std::none_of(state.layers.begin(),state.layers.end(),[](const auto& layer){return timeline::styleVisible(layer.layerStyles);});
 if(!eligible||!simple||(!next&&!tilemapPreviewLocal_))return false;
 auto regions=tilemapPreviewRegions_;if(next)regions.insert(regions.end(),next->begin(),next->end());
 std::vector<PixelRegion> unique;for(auto region:regions){const int left=std::clamp(region.x,0,doc.width()),top=std::clamp(region.y,0,doc.height()),right=std::clamp(region.x+region.w,0,doc.width()),bottom=std::clamp(region.y+region.h,0,doc.height());if(right<=left||bottom<=top)continue;region={left,top,right-left,bottom-top};if(std::none_of(unique.begin(),unique.end(),[&](const auto& r){return r.x==region.x&&r.y==region.y&&r.w==region.w&&r.h==region.h;}))unique.push_back(region);}
 const RasterColorContext colors(doc.displayPalette().entries,doc.displayPalette().order(),doc.colorMode(),doc.pixelFormat());
 for(const auto& region:unique){auto pixels=onion_.enabled?compositeOnionRegion(doc.displayTimeline(),frame,doc.layer().id,{region.x,region.y,region.w,region.h},onion_,{},nullptr,0,nullptr,&colors):compositeNormalRegion(doc.displayTimeline(),frame,{region.x,region.y,region.w,region.h},{},nullptr,0,0,0,false,{},{},nullptr,nullptr,&colors);if(relativeLuminance_)for(auto& value:pixels)value=relativeLuminancePixel(value);uploadRgbaRegion(*content_,pixels.data(),region.w,region.h,region.w,region.x,region.y);uploadedPixels_+=std::uint64_t(region.w)*region.h;}
 tilemapPreviewRegions_=next?*next:std::vector<PixelRegion>{};tilemapPreviewLocal_=next!=nullptr;
 syncedRelativeLuminance_=relativeLuminance_;onionLayer_=doc.layer().id;syncedOnionGeneration_=onionGeneration_;floatingRevision_=doc.floatingOverlayRevision();gradientRevision_=doc.gradientRevision();gradientBounds_=doc.gradientBounds();identity_=doc.identity();revision_=doc.contentRevision();documentRevision_=doc.revision();++uploads_;pendingChange_={};pendingRegions_.clear();pendingRevision_=0;return true;
}
void CanvasRenderer::sync(const Document& doc) {
  struct Progress {std::weak_ptr<LayerStylePreviewCache::Progressive> source;std::size_t count=0;bool painted=false;};
  static thread_local std::map<const CanvasRenderer*,Progress> progressStates;
  if(progressStates.size()>4&&!progressStates.count(this))progressStates.clear();
  auto& progress=progressStates[this];
  const auto partial=LayerStylePreviewCache::progressive;
  if(partial&&partial->matches(doc)&&content_&&identity_==doc.identity()&&content_->width()==doc.width()&&content_->height()==doc.height()&&!onion_.enabled&&!doc.maskIsolated()){
    if(progress.source.lock()!=partial){progress.source=partial;progress.count=0;}
    PixelRegion damage;
    for(;progress.count<partial->tiles.size();++progress.count){const auto& tile=*partial->tiles[progress.count];
      if(relativeLuminance_){auto pixels=tile.pixels;for(auto& p:pixels)p=relativeLuminancePixel(p);uploadRgbaRegion(*content_,pixels.data(),tile.width,tile.height,tile.width,0,tile.y);}
      else uploadRgbaRegion(*content_,tile.pixels.data(),tile.width,tile.height,tile.width,0,tile.y);
      damage.include(0,tile.y);damage.include(tile.width-1,tile.y+tile.height-1);uploadedPixels_+=tile.pixels.size();progress.painted=true;
    }
    if(!damage.empty()){++uploads_;for(auto& scene:displayScenes)if(scene.source==content_.get()&&scene.identity==doc.identity()){scene.dirty.include(damage.x,damage.y);scene.dirty.include(damage.x+damage.w-1,damage.y+damage.h-1);scene.pendingUpload=uploads_;}}
    return;
  }
  // Cancellation or a complete result must repair any partially shown frame.
  if(progress.painted){identity_=0;progress=Progress{};}
  static thread_local std::map<const CanvasRenderer*,LayerMoveCompositeCache> moveCaches;
  if(moveCaches.size()>4&&!moveCaches.count(this))moveCaches.clear();
  auto& moveCache=moveCaches[this];LayerMoveCompositeCache* activeMove=nullptr;
  const bool gradientCache=doc.gradientActive()&&doc.gradientPreviewPixels()&&doc.layer().kind.empty()&&!std::getenv("MOONSPRITE_INTERACTION_V2_REFERENCE");
  const auto previewOwners=std::getenv("MOONSPRITE_PROPERTY_COMPOSITE_REFERENCE")?std::vector<std::string>{}:doc.previewCompositeOwners();
  if((doc.layerMoveActive()||gradientCache||!previewOwners.empty())&&!onion_.enabled&&!doc.maskIsolated()&&!std::getenv("MOONSPRITE_LAYER_MOVE_REFERENCE")){
    std::vector<std::string> owners;
    auto targets=doc.layerMoveTargets();targets.insert(targets.end(),previewOwners.begin(),previewOwners.end());if(gradientCache)if(const auto* cel=doc.displayTimeline().findCel(doc.layer().id,doc.frame().id))targets.push_back(cel->id);
    for(const auto& id:targets){const auto resolved=doc.displayTimeline().resolveSurface(id);if(resolved.source&&std::find(owners.begin(),owners.end(),resolved.source->id)==owners.end())owners.push_back(resolved.source->id);}
    if(!owners.empty()){
      // Stationary pixels are validated by the compositor's full signature.
      // A completed move/undo changes document revision without changing them.
      if(moveCache.dynamicProperties!=!previewOwners.empty()||moveCache.identity!=doc.identity()||(moveCache.revision!=doc.revision()&&std::getenv("MOONSPRITE_INTERACTION_V3_REFERENCE"))||moveCache.frame!=doc.frame().id||moveCache.owners!=owners)moveCache.reset();
      moveCache.identity=doc.identity();moveCache.revision=doc.revision();moveCache.frame=doc.frame().id;moveCache.owners=std::move(owners);
      moveCache.dynamicProperties=!previewOwners.empty();activeMove=&moveCache;++layerMoveCacheScopes;
    }
  }
  if(!activeMove){
    const auto retained=moveCache.base.capacity()*sizeof(timeline::Pixel)+moveCache.suffix.capacity()*sizeof(timeline::Pixel)+moveCache.suffixDependent.capacity()+moveCache.replayRuns.capacity()*sizeof(std::pair<int,int>)+moveCache.replayRows.capacity()*sizeof(std::size_t);
    if(std::getenv("MOONSPRITE_INTERACTION_V3_REFERENCE")||moveCache.identity!=doc.identity()||retained>raster_memory::byteLimit()/8)moveCache.reset();
  }
  LayerMoveCompositeScope moveScope(activeMove);
  static thread_local std::map<const CanvasRenderer*,std::array<int,4>> validWindows;
  const auto requested=CanvasRasterWindowScope::current().value_or(std::array<int,4>{0,0,doc.width(),doc.height()});
  auto foundWindow=validWindows.find(this);
  const bool windowChanged=foundWindow==validWindows.end()||foundWindow->second!=requested;
  const bool limited=requested!=std::array<int,4>{0,0,doc.width(),doc.height()};
  if(!previewFrame_.empty()){previewFrame_.clear();identity_=0;}
  const bool floatingChanged=floatingRevision_!=doc.floatingOverlayRevision();
  const bool gradientChanged=gradientRevision_!=doc.gradientRevision();
 const bool paletteChanged=documentRevision_!=doc.revision()&&revision_==doc.contentRevision();
 const bool displayChanged=paletteChanged || syncedRelativeLuminance_!=relativeLuminance_ || syncedOnionGeneration_!=onionGeneration_ || (onion_.enabled && onionLayer_!=doc.layer().id);
  if(content_ && identity_==doc.identity() && revision_==doc.contentRevision() && !displayChanged && !gradientChanged && !floatingChanged && !windowChanged) return;
  const bool replacement=!content_ || identity_!=doc.identity() || content_->width()!=doc.width() || content_->height()!=doc.height();
  if(replacement) {
    content_=os::instance()->makeRgbaSurface(doc.width(),doc.height());
    if(!content_) throw std::runtime_error("Cannot allocate canvas content cache");
    for(auto& scene:displayScenes)if(scene.source==content_.get())scene=DisplayScene{};
  }
  if(!limited&&!windowChanged&&syncTilemapPreview(doc,doc.frame().id,!replacement&&gradientChanged&&revision_==doc.contentRevision()&&!displayChanged&&!floatingChanged))return;
  // Missed revisions/new document require a full upload; otherwise repair only
  // the core's dirty rectangle (including live stroke/cancel/undo/redo changes).
  auto region=doc.lastContentChange();
  if(!replacement && !pendingChange_.empty() && pendingRevision_==doc.contentRevision()) region=pendingChange_;
  else if(replacement || revision_+1!=doc.contentRevision() || region.empty()) region={0,0,doc.width(),doc.height()};
  if(gradientChanged && !replacement && revision_==doc.contentRevision()){region=gradientBounds_;const auto next=doc.gradientBounds();if(!next.empty()){region.include(next.x,next.y);region.include(next.x+next.w-1,next.y+next.h-1);}if(region.empty())region={0,0,doc.width(),doc.height()};}
  if(displayChanged)region={0,0,doc.width(),doc.height()};
  if(gradientChanged&&(doc.tilemapPreviewRegions()||tilemapPreviewLocal_))region={0,0,doc.width(),doc.height()};
  if(floatingChanged&&!replacement&&!displayChanged){if(revision_==doc.contentRevision()&&floatingRevision_+1==doc.floatingOverlayRevision())region=doc.floatingOverlayChange();else if(floatingRevision_+1!=doc.floatingOverlayRevision())region={0,0,doc.width(),doc.height()};else{auto delta=doc.floatingOverlayChange();if(!delta.empty()){region.include(delta.x,delta.y);region.include(delta.x+delta.w-1,delta.y+delta.h-1);}}if(region.empty())region={0,0,doc.width(),doc.height()};}
  // Spatial effects can change outside the raw stroke dirty rectangle, and
  // group gradients can move across all content when source bounds change.
  const auto& effectState=doc.displayTimeline().state();
  const auto styleDamage=layerStyleDamage(effectState);
  region=styleDamage.bounds(region,doc.width(),doc.height());
  // A moving dirty rectangle changes with every offset. A stable viewport
  // footprint lets the stationary composite survive those geometry changes.
  const bool stableMove=activeMove&&!std::getenv("MOONSPRITE_MOVE_INPUT_REFERENCE");
  if(windowChanged||stableMove)region={requested[0],requested[1],requested[2],requested[3]};
  else if(limited){const int x=std::max(region.x,requested[0]),y=std::max(region.y,requested[1]);const int r=std::min(region.x+region.w,requested[0]+requested[2]),b=std::min(region.y+region.h,requested[1]+requested[3]);region={x,y,std::max(0,r-x),std::max(0,b-y)};}
  const auto* displaySlot=doc.displayTimeline().findCel(doc.layer().id,doc.frame().id);
  const auto* activeSurface=displaySlot?doc.displayTimeline().resolveSurface(displaySlot->id).surface:doc.activeSurfaceIfPresent();
  const bool canvasStorage=doc.gradientPreviewPixels() || (activeSurface && raster::fullCanvas(*activeSurface,doc.width(),doc.height()));
  const bool direct=(!activeSurface||activeSurface->format==timeline::RasterFormat::Rgba)&&!(doc.layer().kind=="tilemap"&&doc.active())&&!doc.maskIsolated()&&doc.displayTimeline().state().masks.empty()&&canvasStorage && !doc.floatingDeferred() && !onion_.enabled && doc.displayTimeline().state().groups.empty() && doc.displayTimeline().state().layers.size()==1 && !timeline::styleVisible(doc.layer().layerStyles) && doc.layer().visible && doc.layer().blendMode=="normal" && frameCelOpacity(doc.displayTimeline(),doc.layer(),doc.frame().id)==1;
  const bool localPatches=!stableMove&&!limited&&!windowChanged&&!replacement&&!displayChanged&&!gradientChanged&&!floatingChanged&&
    !styleDamage.fullCanvas&&pendingRevision_==doc.contentRevision()&&!pendingRegions_.isEmpty();
  const RasterColorContext colors(doc.displayPalette().entries,doc.displayPalette().order(),doc.colorMode(),doc.pixelFormat());
  auto upload=[&](PixelRegion region){
    if(region.empty())return;
    const auto overlay=doc.floatingDeferred()?doc.floatingOverlayRegion(onion_.enabled?PixelRegion{0,0,doc.width(),doc.height()}:region):std::vector<timeline::Pixel>{};
    const auto* preview=doc.floatingDeferred()?&overlay:doc.gradientPreviewPixels();
    const auto* absentPreview=!preview&&!displaySlot?activeSurface:nullptr;
    if(absentPreview)preview=&static_cast<const std::vector<timeline::Pixel>&>(absentPreview->pixels);
    const bool localFloating=doc.floatingDeferred()&&!onion_.enabled;
    const int previewWidth=absentPreview?absentPreview->width:localFloating?region.w:doc.width();
    const int previewX=absentPreview?absentPreview->offsetX:localFloating?region.x:0;
    const int previewY=absentPreview?absentPreview->offsetY:localFloating?region.y:0;
    const auto* stylePreview=!onion_.enabled&&!doc.maskIsolated()?LayerStylePreviewCache::find(doc):nullptr;
    const auto composed=stylePreview?std::vector<timeline::Pixel>{}:doc.maskIsolated()?doc.maskDisplayRegion(region):direct?std::vector<timeline::Pixel>{}:(onion_.enabled?compositeOnionRegion(doc.displayTimeline(),doc.frame().id,doc.layer().id,{region.x,region.y,region.w,region.h},onion_,doc.layer().id,preview,previewWidth,doc.maskPreview(),&colors,previewX,previewY):compositeNormalRegion(doc.displayTimeline(),doc.frame().id,{region.x,region.y,region.w,region.h},doc.layer().id,preview,previewWidth,previewX,previewY,!doc.active(),{},{},doc.maskPreview(),nullptr,&colors));
    {
      // Resolve the active storage once per upload, not once per pixel. Skia
      // handles packed straight RGBA -> native premultiplied conversion in bulk.
      const auto* source=stylePreview?stylePreview->data()+std::size_t(region.y)*doc.width()+region.x:direct?doc.displayPixels().data()+std::size_t(region.y)*doc.width()+region.x:composed.data();
      if(relativeLuminance_){std::vector<timeline::Pixel> gray(std::size_t(region.w)*region.h);const auto stride=(direct||stylePreview)?doc.width():region.w;for(int y=0;y<region.h;++y)for(int x=0;x<region.w;++x)gray[std::size_t(y)*region.w+x]=relativeLuminancePixel(source[std::size_t(y)*stride+x]);uploadRgbaRegion(*content_,gray.data(),region.w,region.h,region.w,region.x,region.y);}
      else uploadRgbaRegion(*content_,source,region.w,region.h,(direct||stylePreview)?doc.width():region.w,region.x,region.y);
    }
    uploadedPixels_+=std::uint64_t(region.w)*region.h;
    // Retain upload damage for already zoomed rotation scenes. Several core
    // samples/uploads may arrive before their next presentation.
    for(auto& scene:displayScenes)if(scene.source==content_.get()&&scene.identity==doc.identity()){
      scene.sourceWindowChanged|=windowChanged;
      if(scene.uploads!=uploads_&&scene.pendingUpload!=uploads_&&scene.pendingUpload!=uploads_+1)
        scene.dirty={0,0,doc.width(),doc.height()};
      scene.dirty.include(region.x,region.y);
      scene.dirty.include(region.x+region.w-1,region.y+region.h-1);
      scene.pendingUpload=uploads_+1;
    }
  };
  static const bool dirtyReference=std::getenv("MOONSPRITE_DIRTY_UNION_REFERENCE")!=nullptr;
  if(localPatches&&!dirtyReference){
    auto patches=pendingRegions_;
    if(styleDamage.expands()){
      patches.clear();
      for(const auto& patch:pendingRegions_){
        const auto affected=styleDamage.bounds(PixelRegion{patch.x,patch.y,patch.w,patch.h},doc.width(),doc.height());
        if(affected.empty())continue;
        patches|=gfx::Region(gfx::Rect(affected.x,affected.y,affected.w,affected.h));
        if(patches.size()>32){
          patches=gfx::Region(gfx::Rect(region.x,region.y,region.w,region.h));
          break;
        }
      }
    }
    patches&=gfx::Region(gfx::Rect(0,0,doc.width(),doc.height()));
    for(const auto& patch:patches)upload({patch.x,patch.y,patch.w,patch.h});
  }else upload(region);
  if(validWindows.size()>64)validWindows.clear();validWindows[this]=requested;
  const auto* tileRegions=doc.tilemapPreviewRegions();tilemapPreviewLocal_=tileRegions!=nullptr;tilemapPreviewRegions_=tileRegions?*tileRegions:std::vector<PixelRegion>{};
  syncedRelativeLuminance_=relativeLuminance_;onionLayer_=doc.layer().id;syncedOnionGeneration_=onionGeneration_;
  floatingRevision_=doc.floatingOverlayRevision();gradientRevision_=doc.gradientRevision();gradientBounds_=doc.gradientBounds();identity_=doc.identity();revision_=doc.contentRevision();documentRevision_=doc.revision();++uploads_;pendingChange_={};pendingRegions_.clear();pendingRevision_=0;
}
void CanvasRenderer::syncFrame(const Document& doc,const std::string& frame){
 if(frame==doc.frame().id){sync(doc);return;}
 const bool same=content_&&identity_==doc.identity()&&revision_==doc.contentRevision()&&previewFrame_==frame&&content_->width()==doc.width()&&content_->height()==doc.height();
 const bool displaySame=documentRevision_==doc.revision()&&syncedRelativeLuminance_==relativeLuminance_&&syncedOnionGeneration_==onionGeneration_;
 if(same&&displaySame&&gradientRevision_==doc.gradientRevision()&&floatingRevision_==doc.floatingOverlayRevision())return;
 if(syncTilemapPreview(doc,frame,same&&displaySame&&!onion_.enabled&&gradientRevision_!=doc.gradientRevision()&&floatingRevision_==doc.floatingOverlayRevision()))return;
 if(!content_||content_->width()!=doc.width()||content_->height()!=doc.height()){content_=os::instance()->makeRgbaSurface(doc.width(),doc.height());if(!content_)throw std::runtime_error("Cannot allocate preview frame");}
 const RasterColorContext colors(doc.displayPalette().entries,doc.displayPalette().order(),doc.colorMode(),doc.pixelFormat());
 auto pixels=compositeNormalRegion(doc.displayTimeline(),frame,{0,0,doc.width(),doc.height()},{},nullptr,0,0,0,false,{},{},nullptr,nullptr,&colors);if(relativeLuminance_)for(auto& value:pixels)value=relativeLuminancePixel(value);uploadRgbaRegion(*content_,pixels.data(),doc.width(),doc.height(),doc.width());previewFrame_=frame;identity_=doc.identity();revision_=doc.contentRevision();documentRevision_=doc.revision();syncedRelativeLuminance_=relativeLuminance_;syncedOnionGeneration_=onionGeneration_;gradientRevision_=doc.gradientRevision();floatingRevision_=doc.floatingOverlayRevision();gradientBounds_=doc.gradientBounds();const auto* regions=doc.tilemapPreviewRegions();tilemapPreviewLocal_=regions!=nullptr;tilemapPreviewRegions_=regions?*regions:std::vector<PixelRegion>{};uploadedPixels_+=std::uint64_t(doc.width())*doc.height();++uploads_;pendingChange_={};pendingRegions_.clear();pendingRevision_=0;
}
void drawVirtualRgbaSurface(ui::Graphics& g,os::Surface& surface,const gfx::RectT<double>& target,const os::Paint& paint,bool smooth){
 const auto visible=target.createIntersection(canvasSceneClip(g));if(visible.isEmpty())return;
 constexpr double exactRange=8.*1024*1024;
 if(surface.width()<exactRange&&surface.height()<exactRange&&std::abs(target.x)<exactRange&&std::abs(target.y)<exactRange&&std::abs(target.x2())<exactRange&&std::abs(target.y2())<exactRange&&target.w<exactRange&&target.h<exactRange&&std::trunc(target.x)==target.x&&std::trunc(target.y)==target.y&&std::trunc(target.w)==target.w&&std::trunc(target.h)==target.h){g.drawSurface(&surface,gfx::Rect(0,0,surface.width(),surface.height()),gfx::Rect(target),os::Sampling(smooth?os::Sampling::Filter::Linear:os::Sampling::Filter::Nearest),&paint);return;}
 const double sx=target.w/surface.width(),sy=target.h/surface.height();
 const int left=std::clamp(int(std::floor((visible.x-target.x)/sx)),0,surface.width()-1),top=std::clamp(int(std::floor((visible.y-target.y)/sy)),0,surface.height()-1);
 const int right=std::clamp(int(std::ceil((visible.x2()-target.x)/sx)),left+1,surface.width()),bottom=std::clamp(int(std::ceil((visible.y2()-target.y)/sy)),top+1,surface.height());
  auto* source=dynamic_cast<os::SkiaSurface*>(&surface);
  auto* destination=dynamic_cast<os::SkiaSurface*>(g.getInternalSurface());
  if(!source||!destination)throw std::runtime_error("Native canvas requires the configured Skia backend");
  SkPixmap subset;if(!source->bitmap().pixmap().extractSubset(&subset,SkIRect::MakeLTRB(left,top,right,bottom)))throw std::runtime_error("Invalid visible canvas subset");
  const auto image=SkImages::RasterFromPixmap(subset,nullptr,nullptr);
  const double x=target.x+left*sx+g.getInternalDeltaX(),y=target.y+top*sy+g.getInternalDeltaY();
  destination->canvas().drawImageRect(image,SkRect::MakeWH(float(right-left),float(bottom-top)),
    SkRect::MakeXYWH(float(x),float(y),float((right-left)*sx),float((bottom-top)*sy)),SkSamplingOptions(smooth?SkFilterMode::kLinear:SkFilterMode::kNearest),&paint.skPaint(),SkCanvas::kStrict_SrcRectConstraint);
}
void drawVirtualRgbaSurface(ui::Graphics& g,os::Surface& surface,const gfx::RectT<double>& target,const os::Paint& paint){drawVirtualRgbaSurface(g,surface,target,paint,false);}
void CanvasRenderer::draw(ui::Graphics& g,const gfx::RectT<double>& target,double pixelScale,gfx::Color a,gfx::Color b,int checkerSize,bool smoothMinification) {
  if(!content_) throw std::runtime_error("Canvas cache must be synchronized before drawing");
  if(checker_.empty() || checkerA_!=a || checkerB_!=b) {
    // legacy uses a fixed 2x2 tile; never allocate a viewport-sized checker.
    SkBitmap tile;
    if(!tile.tryAllocPixels(SkImageInfo::MakeN32Premul(2,2))) throw std::runtime_error("Cannot allocate checker tile");
    for(int y=0;y<2;++y) for(int x=0;x<2;++x) {
      const auto c=(x+y)%2?b:a;
      *tile.getAddr32(x,y)=SkColorSetARGB(255,gfx::getr(c),gfx::getg(c),gfx::getb(c));
    }
    tile.setImmutable();checker_=tile;checkerA_=a;checkerB_=b;
  }
  // Clip in virtual coordinates before narrowing to the drawing backend.
  // Rebase the immutable bitmap subset to zero to keep SkScalar precision at
  // the final pixel of a thin sheet; no full-size copy or upload is introduced.
  const auto clip=canvasSceneClip(g);
  const auto visible=target.createIntersection(clip);if(visible.isEmpty())return;
  // Keep the established cache/GPU path for ordinary representable canvases.
  // A visible subset is needed only when full-rectangle/source float precision
  // cannot retain individual device pixels. This is not an admission limit.
  constexpr double exactRange=8.*1024*1024;
  const bool cached=content_->width()<exactRange&&content_->height()<exactRange&&
    std::abs(target.x)<exactRange&&std::abs(target.y)<exactRange&&std::abs(target.x2())<exactRange&&std::abs(target.y2())<exactRange&&
    target.w<exactRange&&target.h<exactRange&&std::trunc(target.x)==target.x&&std::trunc(target.y)==target.y&&std::trunc(target.w)==target.w&&std::trunc(target.h)==target.h;
  ui::Paint background(a);
  // legacy canvas-render-background.ts: document-anchored fixed 2x2 tile,
  // light first; cells below two display pixels collapse to solid light.
  const double cell=std::clamp(checkerSize,1,256)*pixelScale;
  if(cell>=2) {
    const auto matrix=SkMatrix::MakeAll(float(cell),0,float(cached?target.x+g.getInternalDeltaX():std::fmod(target.x+g.getInternalDeltaX(),2*cell)),
                                      0,float(cell),float(cached?target.y+g.getInternalDeltaY():std::fmod(target.y+g.getInternalDeltaY(),2*cell)),0,0,1);
    background.skPaint().setShader(checker_.makeShader(SkTileMode::kRepeat,SkTileMode::kRepeat,SkSamplingOptions(),matrix));
  }
  const auto transform=g.matrix();const bool rotated=std::abs(transform.getSkewX())>1e-6||std::abs(transform.getSkewY())>1e-6;
  background.antialias(rotated);
  const os::Sampling sampling(smoothMinification?os::Sampling::Filter::Linear:os::Sampling::Filter::Nearest);
  os::Surface* opaque=nullptr;
  const auto sourceArea=std::uint64_t(content_->width())*content_->height();
  if(cached&&!smoothMinification&&pixelScale>=1&&std::trunc(pixelScale)==pixelScale&&
     target.w==content_->width()*pixelScale&&target.h==content_->height()*pixelScale&&
     gfx::geta(a)==255&&gfx::geta(b)==255&&sourceArea<=4ull*1024*1024&&
     !std::getenv("MOONSPRITE_ZOOM_COMPOSITE_REFERENCE")){
    OpaqueScene* entry=nullptr;
    for(auto& candidate:opaqueScenes)if(candidate.source==content_.get()&&candidate.identity==identity_){entry=&candidate;break;}
    if(!entry)entry=&opaqueScenes[nextOpaqueScene++%opaqueScenes.size()];
    if(entry->source!=content_.get()||entry->identity!=identity_){*entry=OpaqueScene{};entry->source=content_.get();entry->identity=identity_;}
    if(!entry->stableDraws||entry->observedUploads!=uploads_){entry->observedUploads=uploads_;entry->stableDraws=1;}
    else entry->stableDraws=2;
    // At 1:1, composing then copying costs more than the two original passes
    // on every animation tick. Build only after content survives another draw.
    // Enlarged output amortizes the source pass immediately.
    const bool smallRepair=!rotated&&sourceArea>visible.w*visible.h&&
      (!entry->pixels||entry->uploads!=uploads_)&&!std::getenv("MOONSPRITE_BRUSH_LOCAL_COMPOSITE_REFERENCE");
    // A pen sample invalidates a few screen pixels. Do not recompose a whole
    // source-sized checker/image cache just to repair that tiny footprint.
    if(!smallRepair&&(pixelScale>1||entry->stableDraws>1)){
    const int size=std::clamp(checkerSize,1,256);const bool solid=cell<2;
    if(!entry->pixels||entry->source!=content_.get()||entry->identity!=identity_||entry->uploads!=uploads_||entry->a!=a||entry->b!=b||entry->checkerSize!=size||entry->solid!=solid){
      if(!entry->pixels||entry->pixels->width()!=content_->width()||entry->pixels->height()!=content_->height()){
        std::uint64_t retained=sourceArea;
        for(auto& other:opaqueScenes)if(&other!=entry&&other.pixels)retained+=std::uint64_t(other.pixels->width())*other.pixels->height();
        if(retained>8ull*1024*1024)for(auto& other:opaqueScenes)if(&other!=entry)other=OpaqueScene{};
        entry->pixels=os::instance()->makeRgbaSurface(content_->width(),content_->height());
      }
      ui::Graphics local(entry->pixels);ui::Paint backdrop(a);backdrop.blendMode(os::BlendMode::Src);
      if(!solid)backdrop.skPaint().setShader(checker_.makeShader(SkTileMode::kRepeat,SkTileMode::kRepeat,SkSamplingOptions(),SkMatrix::Scale(float(size),float(size))));
      local.drawRect(gfx::Rect(0,0,content_->width(),content_->height()),backdrop);
      local.drawRgbaSurface(content_.get(),0,0);
      entry->source=content_.get();entry->identity=identity_;entry->uploads=uploads_;entry->a=a;entry->b=b;entry->checkerSize=size;entry->solid=solid;
    }
    opaque=entry->pixels.get();
    }
  }
  if(rotated){
    // legacy canvas-render-frame: rotate the already zoomed scene, never the
    // source bitmap. Linear interpolation is limited to one display pixel.
    // Cache in document display space: a view translation/rotation changes
    // placement only, not the already zoomed pixels (legacy rotationScene).
    static const bool screenScene=std::getenv("MOONSPRITE_ROTATION_SCREEN_SCENE_REFERENCE")!=nullptr;
    const gfx::RectT<double> sceneTarget(screenScene?target.x:0,screenScene?target.y:0,target.w,target.h);
    // A repaint clip must not select a different texture origin from a full
    // paint: rotating those crops can change interpolation rounding. Keep one
    // scene footprint for the current surface/view; dirty repairs remain small.
    const bool wholeScene=!std::getenv("MOONSPRITE_ROTATION_VISIBLE_REFERENCE")&&target.w*target.h<=4.*1024*1024;
    auto sceneBox=wholeScene?target:target.createIntersection(canvasSceneClip(g,true));
    if(!screenScene)sceneBox.offset(-target.x,-target.y);sceneBox.enlarge(2);sceneBox=sceneBox.createIntersection(sceneTarget);
    static const bool exactScene=std::getenv("MOONSPRITE_ROTATION_EXACT_SCENE_REFERENCE")!=nullptr;
    if(!exactScene){
      // At 50% and above on the default 2x display, integer source scaling
      // permits a stable padded window without changing resampling phase.
      // Retain nearby pixels across pan steps instead of rebuilding at every
      // 128px window boundary. Keep the existing allocation ceiling.
      const bool padded=!wholeScene&&!screenScene&&pixelScale>=1&&std::trunc(pixelScale)==pixelScale&&!std::getenv("MOONSPRITE_PAN_WINDOW_REFERENCE")&&!std::getenv("MOONSPRITE_ROTATION_PAN_REFERENCE");
      auto requested=sceneBox;if(padded)requested.enlarge(256);
      const double tile=padded?512:128;
      const double l=std::floor(requested.x/tile)*tile,t=std::floor(requested.y/tile)*tile,r=std::ceil(requested.x2()/tile)*tile,b=std::ceil(requested.y2()/tile)*tile;
      auto candidate=gfx::RectT<double>(l,t,r-l,b-t).createIntersection(sceneTarget);
      if(padded&&candidate.w*candidate.h>16.*1024*1024){const double a=std::floor(sceneBox.x/128)*128,b=std::floor(sceneBox.y/128)*128,c=std::ceil(sceneBox.x2()/128)*128,d=std::ceil(sceneBox.y2()/128)*128;candidate=gfx::RectT<double>(a,b,c-a,d-b).createIntersection(sceneTarget);}
      sceneBox=candidate;
    }
    const int left=int(std::floor(sceneBox.x)),top=int(std::floor(sceneBox.y));
    const int width=int(std::ceil(sceneBox.x2()))-left,height=int(std::ceil(sceneBox.y2()))-top;
    if(width>0&&height>0&&std::uint64_t(width)*height<=16ull*1024*1024){
      auto& scenes=displayScenes;
      const gfx::Rect requested(left,top,width,height);DisplayScene* selected=nullptr;
      auto compatible=[&](const DisplayScene& candidate){return candidate.pixels&&candidate.source==content_.get()&&candidate.identity==identity_&&candidate.target==sceneTarget&&candidate.a==a&&candidate.b==b&&candidate.cell==cell&&candidate.smooth==smoothMinification;};
      static const bool dirtyReference=std::getenv("MOONSPRITE_ROTATION_DIRTY_REFERENCE")!=nullptr;
      // Rebase changes can change Skia's last-bit interpolation rounding. A
      // dirty repair keeps the exact source rectangle of a fresh composition.
      auto currentOrRepairable=[&](const DisplayScene& scene){return scene.uploads==uploads_||(!dirtyReference&&scene.box==requested&&scene.pendingUpload==uploads_&&!scene.dirty.empty());};
      if(!exactScene)for(auto& candidate:scenes)if(compatible(candidate)&&currentOrRepairable(candidate)&&candidate.box.contains(requested)){selected=&candidate;break;}
      const bool panScroll=CanvasScreenCacheScope::panning()&&pixelScale>=1&&std::trunc(pixelScale)==pixelScale&&!std::getenv("MOONSPRITE_ROTATION_REBASE_REFERENCE");
      if(!selected&&panScroll)for(auto& candidate:scenes)if(compatible(candidate)&&candidate.uploads==uploads_&&candidate.box.intersects(requested)){selected=&candidate;break;}
      if(!selected)for(auto& candidate:scenes)if(candidate.source==content_.get()&&candidate.box==requested){selected=&candidate;break;}
      if(!selected){selected=&scenes[nextDisplayScene++%scenes.size()];std::uint64_t retained=0;for(auto& candidate:scenes)if(&candidate!=selected&&candidate.pixels)retained+=std::uint64_t(candidate.pixels->width())*candidate.pixels->height();if(retained+std::uint64_t(width)*height>24ull*1024*1024)for(auto& candidate:scenes)if(&candidate!=selected)candidate=DisplayScene{};}
      auto& scene=*selected;const auto box=compatible(scene)&&currentOrRepairable(scene)&&scene.box.contains(requested)?scene.box:requested;
      gfx::Rect screenRepair;bool changedScene=false;
      if(!compatible(scene)||scene.uploads!=uploads_||scene.box!=box){
        changedScene=true;
        const bool repair=!exactScene&&!dirtyReference&&!scene.sourceWindowChanged&&compatible(scene)&&scene.box==box&&scene.pendingUpload==uploads_&&!scene.dirty.empty();
        const auto oldPixels=scene.pixels;
        if(!scene.pixels||scene.pixels->width()<width||scene.pixels->height()<height){const int capacityWidth=(width+127)/128*128,capacityHeight=(height+127)/128*128;scene.pixels=os::instance()->makeRgbaSurface(capacityWidth,capacityHeight);}
        gfx::Rect damage(0,0,box.w,box.h);
        gfx::Region repairs(damage);
        if(panScroll&&compatible(scene)&&scene.uploads==uploads_&&scene.box.intersects(box)&&scene.box!=box){
          const auto delta=scene.box.origin()-box.origin();
          const auto overlap=scene.box.createIntersection(box);
          if(oldPixels==scene.pixels)scene.pixels->scrollTo({0,0,scene.box.w,scene.box.h},delta.x,delta.y);
          else oldPixels->blitTo(scene.pixels.get(),overlap.x-scene.box.x,overlap.y-scene.box.y,overlap.x-box.x,overlap.y-box.y,overlap.w,overlap.h);
          repairs-=gfx::Region(gfx::Rect(overlap).offset(-box.origin()));
        }
        const gfx::RectT<double> localTarget(sceneTarget.x-box.x,sceneTarget.y-box.y,target.w,target.h);
        if(repair){
          const double sx=target.w/content_->width(),sy=target.h/content_->height();
          const auto& d=scene.dirty;
          const int l=int(std::floor(std::clamp(localTarget.x+d.x*sx-2.,0.,double(box.w)))),t=int(std::floor(std::clamp(localTarget.y+d.y*sy-2.,0.,double(box.h))));
          const int r=int(std::ceil(std::clamp(localTarget.x+(d.x+d.w)*sx+2.,0.,double(box.w)))),b=int(std::ceil(std::clamp(localTarget.y+(d.y+d.h)*sy+2.,0.,double(box.h))));
          damage={l,t,r-l,b-t};
        }
        screenRepair=damage;
        if(repair)repairs=gfx::Region(damage);
        if(!repair)scene.screenValid=false;
        for(const auto& patch:repairs){
        ui::Graphics local(scene.pixels);local.save();local.clipRect(patch);
        ui::Paint backdrop(a);if(cell>=2)backdrop.skPaint().setShader(checker_.makeShader(SkTileMode::kRepeat,SkTileMode::kRepeat,SkSamplingOptions(),SkMatrix::MakeAll(float(cell),0,float(localTarget.x),0,float(cell),float(localTarget.y),0,0,1)));
        // Opaque checker paint already replaces the entire clipped damage.
        // A preceding clear writes those same pixels a second time.
        if(std::getenv("MOONSPRITE_ROTATED_BRUSH_BATCH_REFERENCE")||gfx::geta(a)!=255||gfx::geta(b)!=255)local.fillRect(a,damage);
        if(opaque){ui::Paint replace;replace.blendMode(os::BlendMode::Src);drawVirtualRgbaSurface(local,*opaque,localTarget,replace,false);}
        else{local.drawRect(gfx::Rect(0,0,box.w,box.h),backdrop);ui::Paint over;over.blendMode(os::BlendMode::SrcOver);drawVirtualRgbaSurface(local,*content_,localTarget,over,smoothMinification);}local.restore();
        }
        scene.source=content_.get();scene.identity=identity_;scene.uploads=uploads_;scene.box=box;scene.target=sceneTarget;scene.a=a;scene.b=b;scene.cell=cell;
        scene.dirty={};scene.pendingUpload=uploads_;scene.smooth=smoothMinification;scene.sourceWindowChanged=false;
      }
      // Preserve subpixel placement after rebasing. Integer Graphics::drawSurface
      // destinations would otherwise snap artwork independently from its frame.
      ui::Paint over;over.blendMode(os::BlendMode::SrcOver);over.antialias(true);
      const auto placement=gfx::Matrix::MakeAll(1,0,float(target.x-sceneTarget.x),0,1,float(target.y-sceneTarget.y),0,0,1);
      const int screenW=g.getInternalSurface()->width(),screenH=g.getInternalSurface()->height();
      static const bool reference=std::getenv("MOONSPRITE_ROTATION_SCREEN_CACHE_REFERENCE")!=nullptr;
      const auto total=SkMatrix::Concat(SkMatrix::Concat(g.matrix().skMatrix(),placement.skMatrix()),SkMatrix::Translate(float(g.getInternalDeltaX()),float(g.getInternalDeltaY())));
      if(CanvasScreenCacheScope::enabled()&&!reference&&std::uint64_t(screenW)*screenH<=4ull*1024*1024){
        const bool full=!scene.screen||scene.screenSize!=gfx::Size(screenW,screenH)||!scene.screenValid||scene.screenMatrix!=total;
        if(!scene.screen||scene.screenSize!=gfx::Size(screenW,screenH)){
          // Keep main-canvas and preview images without evicting each other
          // on every paint. Combined screen storage is capped at 32 MiB.
          std::uint64_t retained=std::uint64_t(screenW)*screenH;
          for(const auto& other:scenes)if(&other!=&scene&&other.screen)retained+=std::uint64_t(other.screen->width())*other.screen->height();
          if(retained>8ull*1024*1024)for(auto& other:scenes)if(&other!=&scene){other.screen.reset();other.screenValid=false;}
          scene.screen=os::instance()->makeRgbaSurface(screenW,screenH);scene.screenSize={screenW,screenH};
        }
        if(full||changedScene){
          gfx::Rect dirty(0,0,screenW,screenH);
          if(!full){const auto d=total.mapRect(SkRect::MakeXYWH(float(box.x+screenRepair.x),float(box.y+screenRepair.y),float(screenRepair.w),float(screenRepair.h)));dirty={int(std::floor(d.left()))-2,int(std::floor(d.top()))-2,int(std::ceil(d.width()))+4,int(std::ceil(d.height()))+4};dirty&=gfx::Rect(0,0,screenW,screenH);}
          // Snapshot the immutable source once for this repair, rather than
          // asking Surface::drawSurface to create it for every device tile.
          auto* source=static_cast<os::SkiaSurface*>(scene.pixels.get());
          const auto sourceImage=SkImages::RasterFromPixmap(source->bitmap().pixmap(),nullptr,nullptr);
          const bool sharedImage=!std::getenv("MOONSPRITE_ROTATION_TILE_IMAGE_REFERENCE");
          auto paintTile=[&](gfx::Rect tile){ui::Graphics screen(scene.screen);screen.save();screen.clipRect(tile);
            ui::Paint clear(gfx::rgba(0,0,0,0));clear.blendMode(os::BlendMode::Src);screen.drawRect(tile,clear);
            screen.setMatrix(gfx::Matrix::MakeAll(total.getScaleX(),total.getSkewX(),total.getTranslateX(),total.getSkewY(),total.getScaleY(),total.getTranslateY(),0,0,1));
            if(sharedImage){auto& canvas=static_cast<os::SkiaSurface*>(scene.screen.get())->canvas();canvas.drawImageRect(sourceImage,SkRect::MakeWH(float(box.w),float(box.h)),SkRect::MakeXYWH(float(box.x),float(box.y),float(box.w),float(box.h)),SkSamplingOptions(SkFilterMode::kLinear),&over.skPaint(),SkCanvas::kStrict_SrcRectConstraint);}
            else screen.drawSurface(scene.pixels.get(),{0,0,box.w,box.h},box,os::Sampling(os::Sampling::Filter::Linear),&over);screen.restore();};
          if(std::getenv("MOONSPRITE_ROTATION_LOCAL_REFERENCE"))paintTile(dirty);
          else{
            // Anchor sampling clips to device-space tiles. A dirty rectangle
            // must not change Skia's interpolation phase compared with a full
            // paint; each repaired tile follows the identical draw sequence.
            constexpr int tileSize=256;
            for(int y=dirty.y/tileSize*tileSize;y<dirty.y2();y+=tileSize)for(int x=dirty.x/tileSize*tileSize;x<dirty.x2();x+=tileSize)
              paintTile(gfx::Rect(x,y,std::min(tileSize,screenW-x),std::min(tileSize,screenH-y)));
          }
          scene.screenMatrix=total;scene.screenValid=true;
        }
        g.save();g.resetMatrix();g.drawSurface(scene.screen.get(),{0,0,screenW,screenH},{-g.getInternalDeltaX(),-g.getInternalDeltaY(),screenW,screenH},os::Sampling(),&over);g.restore();
      }else{
        scene.screenValid=false;scene.screenMatrix=total;
        bool parallelPan=false;
        auto* destination=static_cast<os::SkiaSurface*>(g.getInternalSurface());
        auto& device=destination->canvas();const auto clip=device.getDeviceClipBounds();
        // Keep full bitmap coordinates in each disjoint worker range.
        if(CanvasScreenCacheScope::panning()&&device.isClipRect()&&std::uint64_t(clip.width())*clip.height()>=512*1024&&destination->isValid()){
          auto bitmap=destination->bitmap();const auto texture=SkImages::RasterFromPixmap(static_cast<os::SkiaSurface*>(scene.pixels.get())->bitmap().pixmap(),nullptr,nullptr);
          device.save();device.concat(placement.skMatrix());const auto matrix=device.getTotalMatrix();device.restore();
          const unsigned lanes=std::max(1u,std::min(4u,std::thread::hardware_concurrency()));
          auto renderRows=[&](int top,int bottom){SkBitmap rows;if(!rows.installPixels(bitmap.info(),bitmap.getPixels(),bitmap.rowBytes()))throw std::bad_alloc();SkCanvas canvas(rows);canvas.clipRect(SkRect::MakeLTRB(float(clip.left()),float(top),float(clip.right()),float(bottom)));canvas.setMatrix(matrix);canvas.drawImageRect(texture,SkRect::MakeWH(float(box.w),float(box.h)),SkRect::MakeXYWH(float(box.x),float(box.y),float(box.w),float(box.h)),SkSamplingOptions(SkFilterMode::kLinear),&over.skPaint(),SkCanvas::kStrict_SrcRectConstraint);};
          std::array<std::future<void>,3> jobs;unsigned launched=0;int cursor=clip.top();
          for(unsigned lane=0;lane+1<lanes;++lane){const int end=clip.top()+int(std::int64_t(clip.height())*(lane+1)/lanes);try{jobs[launched]=std::async(std::launch::async,renderRows,cursor,end);}catch(...){break;}++launched;cursor=end;}
          renderRows(cursor,clip.bottom());for(unsigned lane=0;lane<launched;++lane)jobs[lane].get();          destination->bitmap().notifyPixelsChanged();parallelPan=true;
        }
        if(!parallelPan){g.save();g.concat(placement);g.drawSurface(scene.pixels.get(),{0,0,box.w,box.h},box,os::Sampling(os::Sampling::Filter::Linear),&over);g.restore();}
      }
      return;
    }
  }

  if(cached){
    if(opaque){if(drawOpaqueIntegerRows(g,*opaque,target,int(pixelScale)))return;ui::Paint replace;replace.blendMode(os::BlendMode::Src);g.drawSurface(opaque,{0,0,opaque->width(),opaque->height()},gfx::Rect(target),sampling,&replace);return;}
    g.drawRect(gfx::Rect(target),background);ui::Paint composite;composite.blendMode(os::BlendMode::SrcOver);
    g.drawSurface(content_.get(),gfx::Rect(0,0,content_->width(),content_->height()),gfx::Rect(target),sampling,&composite);return;
  }
  g.drawRect(gfx::Rect(int(std::floor(visible.x)),int(std::floor(visible.y)),int(std::ceil(visible.x2())-std::floor(visible.x)),int(std::ceil(visible.y2())-std::floor(visible.y))),background);
  ui::Paint composite;composite.blendMode(os::BlendMode::SrcOver);
  drawVirtualRgbaSurface(g,*content_,target,composite,smoothMinification);
}
}
