#include "gradient_row_sampler.h"
#include "selection_region_fast.h"
#include "raster_memory.h"
#include "document.h"
#include "raster_geometry.h"
#include "layer_compositor.h"
#include "raster_pixel_edit.h"
#include <algorithm>
#include <stdexcept>
namespace moon {
namespace {
// gradientRegionSelection uses magicWandSelection's resolved-color matching,
// including tolerance zero. An explicit full domain disables the RGBA wand's
// empty-alpha shortcut; the paint selection never blocks region traversal.
std::optional<SelectionMask> indexedGradientRegion(const Document& d,const timeline::Surface* source,Point seed,WandOptions options,const RasterColorContext& colors){
 std::vector<Pixel> reference;
 if(options.visibleLayers)reference=compositeNormalRegion(d.timeline(),d.frame().id,{0,0,d.width(),d.height()},{},nullptr,0,0,0,false,{},{},nullptr,nullptr,&colors);
 else{reference.resize(std::size_t(d.width())*d.height());if(source)for(int y=0;y<d.height();++y)for(int x=0;x<d.width();++x)if(const auto i=raster::worldIndex(*source,x,y))reference[std::size_t(y)*d.width()+x]=colors.toolColor(source->format,source->pixels[*i]);}
 return fastRegionSelection(reference,d.width(),d.height(),seed.x,seed.y,options,SelectionMask{0,0,d.width(),d.height(),{}});
}
// Count retained and temporary packed buffers before allocating. Existing
// preview/region state remains intact when a new update cannot be prepared.
void indexedGradientBudget(const Document& d,std::size_t buffers){
 const std::size_t limit=raster_memory::byteLimit();std::size_t used=0;
 auto account=[&](std::size_t n){if(n>(limit-used)/sizeof(Pixel))throw std::length_error("Indexed gradient exceeds document pixel budget");used+=n*sizeof(Pixel);};
 for(const auto& c:d.timeline().state().cels)if(c.surface)account(c.surface->pixels.size());
 for(std::size_t i=0;i<buffers;++i)account(std::size_t(d.width())*d.height());
}
}
bool Document::indexedGradientAvailable()const{return activeMaskId_.empty()&&layer().kind.empty()&&(activeSurfaceIfPresent()?activeSurfaceIfPresent()->format==timeline::RasterFormat::Indexed:colorMode_==color_mode::Mode::Indexed);}
bool Document::beginIndexedGradient(Point seed,WandOptions options){
 const auto* source=activeSurfaceIfPresent();indexedGradientBudget(*this,gradient_?8:5);options.gapClosing=false;
 const RasterColorContext colors(palette_.entries,palette_.order(),colorMode_,pixelFormat_);
 auto region=indexedGradientRegion(*this,source,seed,options,colors);if(!region)return false;
 auto baseline=source?sparseFillCanvas(*source):std::vector<Pixel>(std::size_t(width_)*height_);
 GradientPreview pending{seed,source?cel().id:std::string{},layer().id,frame().id,baseline,selection_,std::move(region),options,contentRevision_};
 pending.indexedDisplay=std::vector<Pixel>(baseline.size());
 if(source)for(int y=0;y<height_;++y)for(int x=0;x<width_;++x)if(const auto i=raster::worldIndex(*source,x,y))(*pending.indexedDisplay)[std::size_t(y)*width_+x]=colors.rgba(source->format,source->pixels[*i]);
 if(!source){pending.absentRaster=true;pending.absentRasterBaseline=std::move(baseline);}
 else if(!raster::fullCanvas(*source,width_,height_)){const auto r=timeline_.resolveSurface(cel().id);if(r.issue!=timeline::LinkIssue::None||!r.source)throw std::logic_error("Invalid indexed gradient owner");pending.sparse=SparseGradientBaseline{std::move(baseline),r.source->id,source->width,source->height,source->offsetX,source->offsetY,source->storageOriginX,source->storageOriginY};}
 gradient_=std::move(pending);++gradientRevision_;return true;
}
bool Document::updateIndexedGradient(const GradientSpec& spec,WandOptions options){
 if(gradient_->sparse&&!sparseGradientSourceValid()){cancelGradient();return false;}
 auto& g=*gradient_;options.gapClosing=false;indexedGradientBudget(*this,8);
 const RasterColorContext colors(palette_.entries,palette_.order(),colorMode_,pixelFormat_);const auto* surface=activeSurfaceIfPresent();
 auto region=g.region;
 if(options.tolerance!=g.options.tolerance||options.contiguous!=g.options.contiguous||options.connectivity!=g.options.connectivity||options.visibleLayers!=g.options.visibleLayers)region=indexedGradientRegion(*this,surface,g.seed,options,colors);
 const auto& baseline=g.sparse?g.sparse->canvas:previewBaseline();auto packed=baseline;std::vector<Pixel> display(baseline.size());
 for(int y=0;y<height_;++y)for(int x=0;x<width_;++x)if(surface)if(const auto i=raster::worldIndex(*surface,x,y))display[std::size_t(y)*width_+x]=colors.rgba(surface->format,surface->pixels[*i]);
 if(region){const auto& r=*region;PreparedGradientSampler sampler(spec);std::vector<Pixel> row(r.width);
  for(int y=r.y;y<r.y+r.height;++y){sampler.row(y,r.x,r.x+r.width,row.data());for(int x=r.x;x<r.x+r.width;++x){if(!selectionContains(region,x,y)||(g.selection&&!selectionContains(g.selection,x,y)))continue;const auto i=std::size_t(y)*width_+x;const auto source=row[x-r.x];
   // applyGradient expands first, so new storage contains real indexed zero.
   // recordPixel normalizes even an alpha-zero source's unchanged raw ID.
   packed[i]=colors.packedValue(timeline::RasterFormat::Indexed,raster::paintValue(timeline::RasterFormat::Indexed,baseline[i],{},source,colors,true));
   // canvas-render-gradient reads the original layer, where out-of-bounds is
   // transparent, then resolves the replacement back to a visible palette color.
   const auto local=surface?raster::worldIndex(*surface,x,y):std::nullopt;
   const auto current=local?colors.toolColor(surface->format,surface->pixels[*local]):0;
   const auto replacement=raster::selectionRgbaOver(current,source);
   display[i]=colors.toolColor(timeline::RasterFormat::Indexed,colors.colorId(replacement));
  }}
 }
 g.preview=std::move(packed);g.indexedDisplay=std::move(display);g.region=std::move(region);g.options=options;++gradientRevision_;return true;
}
// Reuse the live preview's captured context instead of cloning/hash-scanning a
// second selection at the file dialog. IO decisions cannot authorize a new target.
bool Document::gradientContextValid()const{
 return gradientActive()&&gradient_->contentRevision==contentRevision_&&gradient_->layerId==layer().id&&gradient_->frameId==frame().id&&selectionEqual(gradient_->selection,selection_)&&(gradient_->mask?maskPreviewValid():activeMaskId_.empty())&&!layerEffectivelyLocked(layer());
}
// Preserve literal packed-color barriers without applying the user's paint mask to traversal.
static std::optional<SelectionMask> sparseGradientRegion(const std::vector<Pixel>& pixels,int w,int h,Point seed,WandOptions options){
 std::optional<SelectionMask> domain;
 if(options.contiguous&&!options.gapClosing&&options.connectivity==4&&pixels[std::size_t(seed.y)*w+seed.x]==0&&std::any_of(pixels.begin(),pixels.end(),[](Pixel p){return p!=0&&(p>>24)==0;}))domain=SelectionMask{0,0,w,h,{}};
 return fastRegionSelection(pixels,w,h,seed.x,seed.y,options,domain);
}
bool Document::sparseGradientSourceValid()const{
 if(!gradient_||!gradient_->sparse)return false;const auto& g=*gradient_;const auto& b=*g.sparse;
 const auto r=timeline_.resolveSurface(g.celId);if(r.issue!=timeline::LinkIssue::None||!r.source||!r.surface)return false;const auto& s=*r.surface;
 return r.source->id==b.ownerId&&s.width==b.width&&s.height==b.height&&s.offsetX==b.offsetX&&s.offsetY==b.offsetY&&s.storageOriginX==b.originX&&s.storageOriginY==b.originY;
}
bool Document::beginSparseGradient(Point seed,WandOptions options){
 const auto r=timeline_.resolveSurface(cel().id);if(r.issue!=timeline::LinkIssue::None||!r.source||!r.surface)throw std::logic_error("Invalid gradient owner");const auto& s=*r.surface;raster::validate(s);
 const std::size_t limit=raster_memory::byteLimit();std::size_t used=0;
 auto account=[&](std::size_t count){if(count>(limit-used)/sizeof(Pixel))throw std::length_error("Gradient preview exceeds document pixel budget");used+=count*sizeof(Pixel);};
 for(const auto& c:timeline_.state().cels)if(c.surface)account(c.surface->pixels.size());
 const auto count=std::size_t(width_)*height_;account(count);account(count);if(options.visibleLayers)account(count);
 if(gradient_){account(gradient_->preview.size());if(gradient_->sparse)account(gradient_->sparse->canvas.size());}
 auto baseline=sparseFillCanvas(s);options.gapClosing=false;
 const auto reference=options.visibleLayers?[&]{const RasterColorContext colors(palette_.entries,palette_.order(),colorMode_,pixelFormat_);return compositeNormalRegion(timeline_,frame().id,{0,0,width_,height_},{},nullptr,0,0,0,false,{},{},nullptr,nullptr,&colors);}():std::vector<Pixel>{};
 auto region=sparseGradientRegion(options.visibleLayers?reference:baseline,width_,height_,seed,options);if(!region)return false;
 GradientPreview pending{seed,cel().id,layer().id,frame().id,baseline,selection_,std::move(region),options,contentRevision_};
 pending.sparse=SparseGradientBaseline{std::move(baseline),r.source->id,s.width,s.height,s.offsetX,s.offsetY,s.storageOriginX,s.storageOriginY};
 gradient_=std::move(pending);++gradientRevision_;return true;
}
bool Document::updateSparseGradient(const GradientSpec& spec,WandOptions options){
 if(!sparseGradientSourceValid()){cancelGradient();return false;}auto& g=*gradient_;const auto& baseline=g.sparse->canvas;options.gapClosing=false;
 const std::size_t limit=raster_memory::byteLimit();std::size_t used=0;auto account=[&](std::size_t count){if(count>(limit-used)/sizeof(Pixel))throw std::length_error("Gradient update exceeds document pixel budget");used+=count*sizeof(Pixel);};for(const auto& c:timeline_.state().cels)if(c.surface)account(c.surface->pixels.size());account(baseline.size());account(g.preview.size());const auto baseUsed=used;
 const bool regionChanged=options.tolerance!=g.options.tolerance||options.contiguous!=g.options.contiguous||options.connectivity!=g.options.connectivity||options.visibleLayers!=g.options.visibleLayers;
 std::optional<SelectionMask> updatedRegion;
 if(regionChanged){
  if(options.visibleLayers)account(std::size_t(width_)*height_);const auto reference=options.visibleLayers?[&]{const RasterColorContext colors(palette_.entries,palette_.order(),colorMode_,pixelFormat_);return compositeNormalRegion(timeline_,frame().id,{0,0,width_,height_},{},nullptr,0,0,0,false,{},{},nullptr,nullptr,&colors);}():std::vector<Pixel>{};
  updatedRegion=sparseGradientRegion(options.visibleLayers?reference:baseline,width_,height_,g.seed,options);
 }
 const auto& region=regionChanged?updatedRegion:g.region;
 used=baseUsed;account(region?std::size_t(region->width):0);PreparedGradientSampler sample(spec);std::vector<Pixel> row(region?std::size_t(region->width):0);
 if(g.region&&(regionChanged||std::getenv("MOONSPRITE_TOOL_REFERENCE"))){const auto& r=*g.region;for(int y=r.y;y<r.y+r.height;++y)std::copy_n(baseline.begin()+std::size_t(y)*width_+r.x,r.width,g.preview.begin()+std::size_t(y)*width_+r.x);}
 if(region){const auto& r=*region;if(std::getenv("MOONSPRITE_TOOL_REFERENCE")){for(int y=r.y;y<r.y+r.height;++y){sample.row(y,r.x,r.x+r.width,row.data());for(int x=r.x;x<r.x+r.width;++x){const auto i=std::size_t(y)*width_+x;const auto current=baseline[i],source=row[x-r.x];g.preview[i]=selectionContains(region,x,y)&&(!g.selection||selectionContains(g.selection,x,y))&&(source>>24)?normalizeCanvasPacked(brushComposite(current,source,100)):current;}}}
 else if(colorMode_==color_mode::Mode::Rgba&&pixelFormat_==color_mode::PixelFormat::Rgba32&&!std::getenv("MOONSPRITE_INTERACTION_V2_REFERENCE")&&!std::getenv("MOONSPRITE_INTERACTION_V3_REFERENCE"))paintGradientRgbaPreview(spec,r,g.selection,baseline.data(),g.preview.data(),width_);else visitGradientRuns(r,g.selection,[&](int y,int left,int right){sample.row(y,left,right,row.data());if(colorMode_==color_mode::Mode::Rgba&&pixelFormat_==color_mode::PixelFormat::Rgba32&&!std::getenv("MOONSPRITE_INTERACTION_V2_REFERENCE")){const auto offset=std::size_t(y)*width_+left;gradientPreviewRow(g.preview.data()+offset,baseline.data()+offset,row.data(),right-left);return;}for(int x=left;x<right;++x){const auto i=std::size_t(y)*width_+x;const auto current=baseline[i],source=row[x-left];g.preview[i]=(source>>24)?normalizeCanvasPacked(gradientPreviewOver(current,source)):current;}});}
 if(regionChanged)g.region=std::move(updatedRegion);g.options=options;++gradientRevision_;return true;
}
bool Document::commitSparseGradient(){
 if(!sparseGradientSourceValid()){cancelGradient();return false;}const auto& g=*gradient_;
 if(!g.region){cancelGradient();return false;}
 const auto& region=*g.region;
 const int left=int(std::max<std::int64_t>({0,region.x,g.selection?g.selection->x:0}));
 const int top=int(std::max<std::int64_t>({0,region.y,g.selection?g.selection->y:0}));
 const int right=int(std::min<std::int64_t>({width_,std::int64_t(region.x)+region.width,g.selection?std::int64_t(g.selection->x)+g.selection->width:width_}));
 const int bottom=int(std::min<std::int64_t>({height_,std::int64_t(region.y)+region.height,g.selection?std::int64_t(g.selection->y)+g.selection->height:height_}));
 if(right<=left||bottom<=top){cancelGradient();return false;}
 const auto resolved=timeline_.resolveSurface(g.celId);if(resolved.issue!=timeline::LinkIssue::None||!resolved.source||!resolved.surface)throw std::logic_error("Invalid gradient owner");const auto& source=*resolved.surface;
 const std::size_t limit=raster_memory::byteLimit();std::size_t used=0;
 auto account=[&](std::size_t count){if(count>(limit-used)/sizeof(Pixel))throw std::length_error("Gradient commit exceeds document pixel budget");used+=count*sizeof(Pixel);};
 for(const auto& c:timeline_.state().cels)if(c.surface)account(c.surface->pixels.size());account(g.sparse->canvas.size());account(g.preview.size());if(g.indexedDisplay)account(g.indexedDisplay->size());
 auto candidate=raster::expanded(source,{left,top,right,bottom},limit-used);if(candidate)account(candidate->pixels.size());
 const auto& prepared=candidate?*candidate:source;
 const bool placeholder=source.width==1&&source.height==1&&(source.format==timeline::RasterFormat::Indexed?source.pixels[0]==0:(source.pixels[0]>>24)==0);
 auto afterAt=[&](int x,int y){const auto i=std::size_t(y)*width_+x;const auto after=g.preview[i];return placeholder&&x==source.offsetX&&y==source.offsetY&&after==g.sparse->canvas[i]?Pixel(0):after;};
 auto beforeAt=[&](int x,int y){return raster::readWorld(prepared,x,y);};
 int dirtyLeft=width_,dirtyTop=height_,dirtyRight=0,dirtyBottom=0;
 for(int y=top;y<bottom;++y)for(int x=left;x<right;++x)if(beforeAt(x,y)!=afterAt(x,y)){dirtyLeft=std::min(dirtyLeft,x);dirtyTop=std::min(dirtyTop,y);dirtyRight=std::max(dirtyRight,x+1);dirtyBottom=std::max(dirtyBottom,y+1);}
 const bool changed=dirtyRight>dirtyLeft;
 Edit edit{{},state_,nextState_};
 if(changed){
  edit.contentHistory.targetCelId=g.celId;edit.beforeSelection=edit.afterSelection=selectedFrames_;
  edit.contentHistory.pixelAddress=PixelAddressSpace{width_,height_,raster::coordinate(std::int64_t(prepared.storageOriginX.value_or(0))-prepared.offsetX),raster::coordinate(std::int64_t(prepared.storageOriginY.value_or(0))-prepared.offsetY)};
  if(std::size_t(right-left)*(bottom-top)>=512*512){
   DensePixels dense{left,top,right-left,bottom-top,{},{}};const auto count=std::size_t(dense.width)*dense.height;account(count);account(count);dense.before.reserve(count);dense.after.reserve(count);
   for(int y=top;y<bottom;++y)for(int x=left;x<right;++x){dense.before.push_back(beforeAt(x,y));dense.after.push_back(afterAt(x,y));}edit.contentHistory.dense=std::move(dense);
  }else for(int y=dirtyTop;y<dirtyBottom;++y)for(int x=dirtyLeft;x<dirtyRight;++x){const auto before=beforeAt(x,y),after=afterAt(x,y);if(before!=after)edit.pixels.push_back({std::size_t(y)*width_+x,before,after});}
  reserveHistoryEntries();
 }
 if(candidate){
  if(!changed&&placeholder){timeline::Surface restored=source;restored.pixels[0]=0;restored.storageOriginX=0;restored.storageOriginY=0;candidate=std::move(restored);}
  else for(int y=top;y<bottom;++y)for(int x=left;x<right;++x)candidate->pixels[*raster::worldIndex(*candidate,x,y)]=afterAt(x,y);
 }
 if(candidate||changed){auto* owner=timeline_.mutableOwnedSurface(resolved.source->id);if(!owner)throw std::logic_error("Missing gradient owner");if(candidate)std::swap(*owner,*candidate);else for(int y=top;y<bottom;++y)for(int x=left;x<right;++x)owner->pixels[*raster::worldIndex(*owner,x,y)]=afterAt(x,y);}
 cancelGradient();change_={};if(!changed)return false;
 change_={dirtyLeft,dirtyTop,dirtyRight-dirtyLeft,dirtyBottom-dirtyTop};publishChange();pushEdit(std::move(edit),U"渐变");return true;
}
}
