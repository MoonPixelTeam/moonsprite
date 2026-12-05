#include "canvas_renderer.h"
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
namespace moon {
namespace {
struct DisplayScene {
 const os::Surface* source=nullptr;std::uint64_t identity=0,uploads=0,pendingUpload=0;
 gfx::Rect box;gfx::RectT<double> target;gfx::Color a=0,b=0;double cell=0;
 os::SurfaceRef pixels;PixelRegion dirty;
};
thread_local std::array<DisplayScene,4> displayScenes;
thread_local unsigned nextDisplayScene=0;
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
  if(!previewFrame_.empty()){previewFrame_.clear();identity_=0;}
  const bool floatingChanged=floatingRevision_!=doc.floatingOverlayRevision();
  const bool gradientChanged=gradientRevision_!=doc.gradientRevision();
 const bool paletteChanged=documentRevision_!=doc.revision()&&revision_==doc.contentRevision();
 const bool displayChanged=paletteChanged || syncedRelativeLuminance_!=relativeLuminance_ || syncedOnionGeneration_!=onionGeneration_ || (onion_.enabled && onionLayer_!=doc.layer().id);
  if(content_ && identity_==doc.identity() && revision_==doc.contentRevision() && !displayChanged && !gradientChanged && !floatingChanged) return;
  const bool replacement=!content_ || identity_!=doc.identity() || content_->width()!=doc.width() || content_->height()!=doc.height();
  if(replacement) {
    content_=os::instance()->makeRgbaSurface(doc.width(),doc.height());
    if(!content_) throw std::runtime_error("Cannot allocate canvas content cache");
    for(auto& scene:displayScenes)if(scene.source==content_.get())scene=DisplayScene{};
  }
  if(syncTilemapPreview(doc,doc.frame().id,!replacement&&gradientChanged&&revision_==doc.contentRevision()&&!displayChanged&&!floatingChanged))return;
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
  const auto* displaySlot=doc.displayTimeline().findCel(doc.layer().id,doc.frame().id);
  const auto* activeSurface=displaySlot?doc.displayTimeline().resolveSurface(displaySlot->id).surface:doc.activeSurfaceIfPresent();
  const bool canvasStorage=doc.gradientPreviewPixels() || (activeSurface && raster::fullCanvas(*activeSurface,doc.width(),doc.height()));
  const bool direct=(!activeSurface||activeSurface->format==timeline::RasterFormat::Rgba)&&!(doc.layer().kind=="tilemap"&&doc.active())&&!doc.maskIsolated()&&doc.displayTimeline().state().masks.empty()&&canvasStorage && !doc.floatingDeferred() && !onion_.enabled && doc.displayTimeline().state().groups.empty() && doc.displayTimeline().state().layers.size()==1 && !timeline::styleVisible(doc.layer().layerStyles) && doc.layer().visible && doc.layer().blendMode=="normal" && frameCelOpacity(doc.displayTimeline(),doc.layer(),doc.frame().id)==1;
  const bool localPatches=!replacement&&!displayChanged&&!gradientChanged&&!floatingChanged&&
    !styleDamage.fullCanvas&&pendingRevision_==doc.contentRevision()&&!pendingRegions_.isEmpty();
  const RasterColorContext colors(doc.displayPalette().entries,doc.displayPalette().order(),doc.colorMode(),doc.pixelFormat());
  auto upload=[&](PixelRegion region){
    const auto overlay=doc.floatingDeferred()?doc.floatingOverlayRegion(onion_.enabled?PixelRegion{0,0,doc.width(),doc.height()}:region):std::vector<timeline::Pixel>{};
    const auto* preview=doc.floatingDeferred()?&overlay:doc.gradientPreviewPixels();
    const auto* absentPreview=!preview&&!displaySlot?activeSurface:nullptr;
    if(absentPreview)preview=&static_cast<const std::vector<timeline::Pixel>&>(absentPreview->pixels);
    const bool localFloating=doc.floatingDeferred()&&!onion_.enabled;
    const int previewWidth=absentPreview?absentPreview->width:localFloating?region.w:doc.width();
    const int previewX=absentPreview?absentPreview->offsetX:localFloating?region.x:0;
    const int previewY=absentPreview?absentPreview->offsetY:localFloating?region.y:0;
    const auto composed=doc.maskIsolated()?doc.maskDisplayRegion(region):direct?std::vector<timeline::Pixel>{}:(onion_.enabled?compositeOnionRegion(doc.displayTimeline(),doc.frame().id,doc.layer().id,{region.x,region.y,region.w,region.h},onion_,doc.layer().id,preview,previewWidth,doc.maskPreview(),&colors,previewX,previewY):compositeNormalRegion(doc.displayTimeline(),doc.frame().id,{region.x,region.y,region.w,region.h},doc.layer().id,preview,previewWidth,previewX,previewY,!doc.active(),{},{},doc.maskPreview(),nullptr,&colors));
    {
      // Resolve the active storage once per upload, not once per pixel. Skia
      // handles packed straight RGBA -> native premultiplied conversion in bulk.
      const auto* source=direct?doc.displayPixels().data()+std::size_t(region.y)*doc.width()+region.x:composed.data();
      if(relativeLuminance_){std::vector<timeline::Pixel> gray(std::size_t(region.w)*region.h);const auto stride=direct?doc.width():region.w;for(int y=0;y<region.h;++y)for(int x=0;x<region.w;++x)gray[std::size_t(y)*region.w+x]=relativeLuminancePixel(source[std::size_t(y)*stride+x]);uploadRgbaRegion(*content_,gray.data(),region.w,region.h,region.w,region.x,region.y);}
      else uploadRgbaRegion(*content_,source,region.w,region.h,direct?doc.width():region.w,region.x,region.y);
    }
    uploadedPixels_+=std::uint64_t(region.w)*region.h;
    // Retain upload damage for already zoomed rotation scenes. Several core
    // samples/uploads may arrive before their next presentation.
    for(auto& scene:displayScenes)if(scene.source==content_.get()&&scene.identity==doc.identity()){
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
    auto sceneBox=target.createIntersection(canvasSceneClip(g,true));
    if(!screenScene)sceneBox.offset(-target.x,-target.y);sceneBox.enlarge(2);sceneBox=sceneBox.createIntersection(sceneTarget);
    static const bool exactScene=std::getenv("MOONSPRITE_ROTATION_EXACT_SCENE_REFERENCE")!=nullptr;
    if(!exactScene){constexpr double tile=128;const double l=std::floor(sceneBox.x/tile)*tile,t=std::floor(sceneBox.y/tile)*tile,r=std::ceil(sceneBox.x2()/tile)*tile,b=std::ceil(sceneBox.y2()/tile)*tile;sceneBox=gfx::RectT<double>(l,t,r-l,b-t).createIntersection(sceneTarget);}
    const int left=int(std::floor(sceneBox.x)),top=int(std::floor(sceneBox.y));
    const int width=int(std::ceil(sceneBox.x2()))-left,height=int(std::ceil(sceneBox.y2()))-top;
    if(width>0&&height>0&&std::uint64_t(width)*height<=16ull*1024*1024){
      auto& scenes=displayScenes;
      const gfx::Rect requested(left,top,width,height);DisplayScene* selected=nullptr;
      auto compatible=[&](const DisplayScene& candidate){return candidate.pixels&&candidate.source==content_.get()&&candidate.identity==identity_&&candidate.target==sceneTarget&&candidate.a==a&&candidate.b==b&&candidate.cell==cell;};
      static const bool dirtyReference=std::getenv("MOONSPRITE_ROTATION_DIRTY_REFERENCE")!=nullptr;
      // Rebase changes can change Skia's last-bit interpolation rounding. A
      // dirty repair keeps the exact source rectangle of a fresh composition.
      auto currentOrRepairable=[&](const DisplayScene& scene){return scene.uploads==uploads_||(!dirtyReference&&scene.box==requested&&scene.pendingUpload==uploads_&&!scene.dirty.empty());};
      if(!exactScene)for(auto& candidate:scenes)if(compatible(candidate)&&currentOrRepairable(candidate)&&candidate.box.contains(requested)){selected=&candidate;break;}
      if(!selected)for(auto& candidate:scenes)if(candidate.source==content_.get()&&candidate.box==requested){selected=&candidate;break;}
      if(!selected){selected=&scenes[nextDisplayScene++%scenes.size()];std::uint64_t retained=0;for(auto& candidate:scenes)if(&candidate!=selected&&candidate.pixels)retained+=std::uint64_t(candidate.pixels->width())*candidate.pixels->height();if(retained+std::uint64_t(width)*height>24ull*1024*1024)for(auto& candidate:scenes)if(&candidate!=selected)candidate=DisplayScene{};}
      auto& scene=*selected;const auto box=compatible(scene)&&currentOrRepairable(scene)&&scene.box.contains(requested)?scene.box:requested;
      if(!compatible(scene)||scene.uploads!=uploads_||scene.box!=box){
        const bool repair=!exactScene&&!dirtyReference&&compatible(scene)&&scene.box==box&&scene.pendingUpload==uploads_&&!scene.dirty.empty();
        if(!scene.pixels||scene.pixels->width()<width||scene.pixels->height()<height){const int capacityWidth=(width+127)/128*128,capacityHeight=(height+127)/128*128;scene.pixels=os::instance()->makeRgbaSurface(capacityWidth,capacityHeight);}
        gfx::Rect damage(0,0,box.w,box.h);
        const gfx::RectT<double> localTarget(sceneTarget.x-box.x,sceneTarget.y-box.y,target.w,target.h);
        if(repair){
          const double sx=target.w/content_->width(),sy=target.h/content_->height();
          const auto& d=scene.dirty;
          const int l=int(std::floor(std::clamp(localTarget.x+d.x*sx-2.,0.,double(box.w)))),t=int(std::floor(std::clamp(localTarget.y+d.y*sy-2.,0.,double(box.h))));
          const int r=int(std::ceil(std::clamp(localTarget.x+(d.x+d.w)*sx+2.,0.,double(box.w)))),b=int(std::ceil(std::clamp(localTarget.y+(d.y+d.h)*sy+2.,0.,double(box.h))));
          damage={l,t,r-l,b-t};
        }
        ui::Graphics local(scene.pixels);local.save();local.clipRect(damage);
        ui::Paint backdrop(a);if(cell>=2)backdrop.skPaint().setShader(checker_.makeShader(SkTileMode::kRepeat,SkTileMode::kRepeat,SkSamplingOptions(),SkMatrix::MakeAll(float(cell),0,float(localTarget.x),0,float(cell),float(localTarget.y),0,0,1)));
        local.fillRect(a,damage);local.drawRect(gfx::Rect(0,0,box.w,box.h),backdrop);ui::Paint over;over.blendMode(os::BlendMode::SrcOver);drawVirtualRgbaSurface(local,*content_,localTarget,over,smoothMinification);local.restore();
        scene.source=content_.get();scene.identity=identity_;scene.uploads=uploads_;scene.box=box;scene.target=sceneTarget;scene.a=a;scene.b=b;scene.cell=cell;
        scene.dirty={};scene.pendingUpload=uploads_;
      }
      // Preserve subpixel placement after rebasing. Integer Graphics::drawSurface
      // destinations would otherwise snap artwork independently from its frame.
      ui::Paint over;over.blendMode(os::BlendMode::SrcOver);over.antialias(true);
      g.save();g.concat(gfx::Matrix::MakeAll(1,0,float(target.x-sceneTarget.x),0,1,float(target.y-sceneTarget.y),0,0,1));
      g.drawSurface(scene.pixels.get(),{0,0,box.w,box.h},box,os::Sampling(os::Sampling::Filter::Linear),&over);g.restore();
      return;
    }
  }

  if(cached){
    g.drawRect(gfx::Rect(target),background);ui::Paint composite;composite.blendMode(os::BlendMode::SrcOver);
    g.drawSurface(content_.get(),gfx::Rect(0,0,content_->width(),content_->height()),gfx::Rect(target),sampling,&composite);return;
  }
  g.drawRect(gfx::Rect(int(std::floor(visible.x)),int(std::floor(visible.y)),int(std::ceil(visible.x2())-std::floor(visible.x)),int(std::ceil(visible.y2())-std::floor(visible.y))),background);
  ui::Paint composite;composite.blendMode(os::BlendMode::SrcOver);
  drawVirtualRgbaSurface(g,*content_,target,composite,smoothMinification);
}
}
