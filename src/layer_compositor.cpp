#include "layer_move_composite_cache.h"
#include <cstring>
#include "raster_memory.h"
#include "attached_mask_lookup.h"
#include "layer_compositor.h"
#include "layer_style_sampler.h"
#include "layer_group_compositor.h"
#include "cel_properties.h"
#include "layer_blend.h"
#include "raster_geometry.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <thread>
namespace moon {
namespace {
using Pixel=timeline::Pixel;
template<class Render> void styleRows(int top,int bottom,int width,const Render& render){
 if(std::getenv("MOONSPRITE_STYLE_RENDER_REFERENCE")||std::uint64_t(bottom-top)*width<32*1024){render(top,bottom);return;}
 const unsigned lanes=std::max(1u,std::min(4u,std::thread::hardware_concurrency()));
 std::array<std::thread,3> workers;std::array<std::exception_ptr,4> errors{};unsigned started=0;
 auto run=[&](unsigned i){try{render(top+int((std::int64_t(bottom-top)*i)/lanes),top+int((std::int64_t(bottom-top)*(i+1))/lanes));}catch(...){errors[i]=std::current_exception();}};
 for(unsigned i=1;i<lanes;++i){try{workers[started]=std::thread(run,i);++started;}catch(...){for(unsigned j=i;j<lanes;++j)run(j);break;}}
 run(0);for(unsigned i=0;i<started;++i)workers[i].join();for(const auto& error:errors)if(error)std::rethrow_exception(error);
}
Pixel over(Pixel bottom,Pixel top,double opacity) {
 const unsigned sa=top>>24,ba=bottom>>24;if(!sa || opacity<=0)return bottom;
 if(opacity==1 && (!ba || sa==255))return top;
 const double a=sa/255.0*opacity,b=ba/255.0,total=a+b*(1-a);if(total<=0)return bottom;
 Pixel result=Pixel(std::floor(total*255+0.5))<<24;
 for(int shift:{0,8,16})result|=Pixel(std::floor((((top>>shift)&255)*a+((bottom>>shift)&255)*b*(1-a))/total+0.5))<<shift;
 return result;
}
}
void compositeOpaqueRgbaRow(Pixel* output,const Pixel* source,std::size_t count) {
 const bool reference=std::getenv("MOONSPRITE_MOVE_INPUT_REFERENCE")!=nullptr;
 for(std::size_t p=0;p<count;) {
  const auto alpha=source[p]>>24;
  if(!alpha){++p;continue;}
  if(alpha==255){const auto first=p++;while(p<count && (source[p]>>24)==255)++p;std::copy(source+first,source+p,output+first);continue;}
  // Match legacy's opaque destination fast path (round once per channel).
  if((output[p]>>24)==255){Pixel result=0xff000000;if(reference){const auto a=alpha/255.0;for(int shift:{0,8,16})result|=Pixel(std::floor(((source[p]>>shift)&255)*a+((output[p]>>shift)&255)*(1-a)+0.5))<<shift;}else for(int shift:{0,8,16})result|=((((source[p]>>shift)&255)*alpha+((output[p]>>shift)&255)*(255-alpha)+127)/255)<<shift;output[p]=result;}
  else output[p]=over(output[p],source[p],1);
  ++p;
 }
}
CompositeSamplingBounds compileCompositeSamplingBounds(const timeline::Timeline& timeline,const std::string& frame,const RasterColorContext& colors,bool omitBackgrounds){
 CompositeSamplingBounds result;result.omitBackgrounds=omitBackgrounds;const auto& state=timeline.state();
 for(const auto& l:state.layers){auto& item=result.items[l.id];item.containsAdjustment=l.kind=="adjustment"&&l.adjustment&&l.adjustment->enabled;
  if(omitBackgrounds&&l.background)continue;
  if(l.kind=="adjustment")item.geometry={0,0,state.canvasWidth,state.canvasHeight};
  else if(const auto* cel=timeline.findCel(l.id,frame)){const auto r=timeline.resolveSurface(cel->id);if(r.surface)item.geometry=rasterStyleGeometry(*r.surface,colors);}
  item.output=layerStyleOutputBounds(item.geometry,l.layerStyles);
 }
 const auto rows=buildLayerPanelTree(state);
 for(auto row=rows.rbegin();row!=rows.rend();++row)if(row->kind==LayerPanelKind::Group){const auto found=std::find_if(state.groups.begin(),state.groups.end(),[&](const auto& g){return g.id==row->id;});auto& item=result.items[row->id];
  auto add=[&](const std::string& id,bool visible){const auto& child=result.items.at(id);item.containsAdjustment=item.containsAdjustment||child.containsAdjustment;const auto b=child.output;if(!visible||b.width<=0||b.height<=0)return;auto& a=item.geometry;if(a.width<=0||a.height<=0){a=b;return;}const int x=std::min(a.x,b.x),y=std::min(a.y,b.y);a={x,y,std::max(a.x+a.width,b.x+b.width)-x,std::max(a.y+a.height,b.y+b.height)-y};};
  for(const auto& l:state.layers)if(l.groupId&&*l.groupId==row->id)add(l.id,l.visible&&l.opacity>0);
  for(const auto& g:state.groups)if(g.parentGroupId&&*g.parentGroupId==row->id)add(g.id,g.visible&&g.opacity>0);
  item.output=layerStyleOutputBounds(item.geometry,found->layerStyles);if(item.geometry.width<=0||item.geometry.height<=0)item.geometry={0,0,state.canvasWidth,state.canvasHeight};
 }
 return result;
}
std::vector<Pixel> compositeNormalRegion(const timeline::Timeline& timeline,const std::string& frameId,CompositeRegion r,const std::string& previewLayer,const std::vector<Pixel>* preview,int previewWidth,int previewX,int previewY,bool cacheContent,const std::string& targetLayerId,const std::string& previewOwnerCelId,const timeline::AttachedMask* maskPreview,const timeline::Surface* maskPixelsPreview,const RasterColorContext* colorContext,const CompositeSamplingBounds* sampling) {
 const auto& state=timeline.state();const RasterColorContext fallbackColors;const auto& colors=colorContext?*colorContext:fallbackColors;
 auto inCanvas=[&](int x,int y){return (!colors.indexed()&&!(sampling&&sampling->clipStylesToCanvas))||(x>=0&&y>=0&&(state.canvasWidth<=0||x<state.canvasWidth)&&(state.canvasHeight<=0||y<state.canvasHeight));};
 const auto* linkedPreviewSlot=previewLayer.empty()?nullptr:timeline.findCel(previewLayer,frameId);
 const auto linkedPreviewRoot=linkedPreviewSlot?timeline.resolveSurface(linkedPreviewSlot->id):timeline::Resolution{};

 if(!timeline.hasFrame(frameId))throw std::invalid_argument("Unknown composite frame");
 if(r.width<0 || r.height<0 || std::int64_t(r.x)+r.width>std::numeric_limits<int>::max() || std::int64_t(r.y)+r.height>std::numeric_limits<int>::max() || std::uint64_t(r.width)*r.height>raster_memory::pixelLimit())throw std::invalid_argument("Invalid composite region");
 // legacy document-composite-region::compositeRegion copies a sole full-opacity
 // RGBA raster by rows, including RGB under zero alpha. Keep previews and all
 // effect/mask/resource paths on their existing compositor.
 if(!sampling&&!preview&&!maskPreview&&state.groups.empty()&&state.layers.size()==1){
  const auto& layer=state.layers.front();
  if(layer.kind.empty()&&layer.visible&&layer.blendMode=="normal"&&!layer.clippingMask&&!timeline::styleVisible(layer.layerStyles)&&frameCelOpacity(timeline,layer,frameId)==1&&!timeline::resolvedMask(state,layer.id,frameId)&&(targetLayerId.empty()||targetLayerId==layer.id)){
   const auto* cel=timeline.findCel(layer.id,frameId);
   const auto resolved=cel?timeline.resolveSurface(cel->id):timeline::Resolution{};
   if(resolved.issue!=timeline::LinkIssue::None)throw std::invalid_argument("Invalid composite cel link");
   std::vector<Pixel> output(std::size_t(r.width)*r.height,0);
   if(resolved.surface){const auto& s=*resolved.surface;
    const auto left=std::max<std::int64_t>(r.x,s.offsetX),top=std::max<std::int64_t>(r.y,s.offsetY),right=std::min<std::int64_t>(std::int64_t(r.x)+r.width,std::int64_t(s.offsetX)+s.width),bottom=std::min<std::int64_t>(std::int64_t(r.y)+r.height,std::int64_t(s.offsetY)+s.height);
    if(right>left)for(auto y=top;y<bottom;++y){const auto src=std::size_t(y-s.offsetY)*s.width+std::size_t(left-s.offsetX),dst=std::size_t(y-r.y)*r.width+std::size_t(left-r.x);if(s.format==timeline::RasterFormat::Rgba)std::copy_n(s.pixels.data()+src,std::size_t(right-left),output.data()+dst);else for(auto x=left;x<right;++x)output[dst+std::size_t(x-left)]=colors.rgba(s.format,s.pixels[src+std::size_t(x-left)]);}
   }
   return output;
  }
 }
 // Storage origins identify stable history coordinates; world rendering uses
 // surface offsets only, including after an owner expands without cropping.
 timeline::AttachedMaskLookup masks(state);
 // For a cached stationary suffix, only pixels which still depend on the
 // moving backdrop need the original sequence of blends replayed.
 const LayerMoveCompositeCache* suffixReplay=nullptr;
 auto renderLayer=[&](std::size_t index,CompositeRegion r,std::vector<Pixel>& out,bool raw=false){
  const auto& layer=state.layers[index];
  if(!layer.visible||(!targetLayerId.empty()&&layer.id!=targetLayerId)||(sampling&&sampling->omitBackgrounds&&layer.background))return;
  const double opacity=raw?1:frameCelOpacity(timeline,layer,frameId);
  if(opacity<=0)return;
  const auto mode=raw?LayerBlendMode::Normal:*parseLayerBlendMode(layer.blendMode);
  const auto* mask=masks.resolve(layer.id,frameId);if(maskPreview&&mask&&maskPreview->id==mask->id)mask=maskPreview;
  if(layer.kind=="adjustment"){
   if(!layer.adjustment||!layer.adjustment->enabled)return;GradientMapSampler sample(layer.adjustment->gradientMap);const double amountBase=frameCelOpacity(timeline,layer,frameId);const auto blend=*parseLayerBlendMode(layer.blendMode);
   for(int y=0;y<r.height;++y)for(int x=0;x<r.width;++x){const int wx=r.x+x,wy=r.y+y;if(wx<0||wy<0||(state.canvasWidth>0&&wx>=state.canvasWidth)||(state.canvasHeight>0&&wy>=state.canvasHeight))continue;auto& pixel=out[std::size_t(y)*r.width+x];if(!(pixel>>24))continue;const double amount=amountBase*(mask&&mask->visible?compositeMaskCoverage(*mask,wx,wy,maskPreview,maskPixelsPreview)/255.:1.);if(amount<=0)continue;const auto mapped=sample(pixel,wx,wy);const auto alpha=pixel&0xff000000;if(blend==LayerBlendMode::Normal){Pixel result=alpha;for(int shift:{0,8,16})result|=Pixel(std::floor(((pixel>>shift)&255)*(1-amount)+((mapped>>shift)&255)*amount+.5))<<shift;pixel=result;}else pixel=(blendLayerPixel(pixel|0xff000000,mapped|0xff000000,amount,blend)&0xffffff)|alpha;
   }return;
  }
  const auto* cel=timeline.findCel(layer.id,frameId);
  const bool absentPreview=!cel&&preview&&layer.id==previewLayer&&previewWidth>0;
  if(!cel&&!absentPreview)return;const auto resolved=cel?timeline.resolveSurface(cel->id):timeline::Resolution{};if(resolved.issue!=timeline::LinkIssue::None)throw std::invalid_argument("Invalid composite cel link");if(!resolved.surface&&!absentPreview)return;
  // A display-only raster may precede Cel creation (legacy recordPixel).
  timeline::Surface previewGeometry;if(absentPreview){previewGeometry.width=previewWidth;previewGeometry.height=int(preview->size()/std::size_t(previewWidth));previewGeometry.offsetX=previewX;previewGeometry.offsetY=previewY;}
  const auto& s=absentPreview?previewGeometry:*resolved.surface;
  const bool linkedPreview=linkedPreviewRoot.surface&&s.pixels.identity()==linkedPreviewRoot.surface->pixels.identity();
  const std::int64_t linkedDx=linkedPreview?std::int64_t(s.offsetX)-linkedPreviewRoot.surface->offsetX:0,linkedDy=linkedPreview?std::int64_t(s.offsetY)-linkedPreviewRoot.surface->offsetY:0;
  const bool hasStyle=timeline::styleVisible(layer.layerStyles);
  if(sampling||layerStyleNeedsSampling(layer.layerStyles)||(colors.indexed()&&hasStyle)){
   const bool staged=preview&&(layer.id==previewLayer||(!previewOwnerCelId.empty()&&resolved.source&&resolved.source->id==previewOwnerCelId)||linkedPreview);
   auto read=[&](int x,int y){Pixel p=0;if(staged){const auto px=std::int64_t(x)-previewX-linkedDx,py=std::int64_t(y)-previewY-linkedDy;if(px>=0&&py>=0&&px<previewWidth&&std::uint64_t(py)*previewWidth+px<preview->size())p=(*preview)[std::size_t(py)*previewWidth+std::size_t(px)];}else p=colors.readWorld(s,x,y);if(mask&&mask->visible){const auto n=compositeMaskCoverage(*mask,x,y,maskPreview,maskPixelsPreview);p=(p&0xffffff)|(Pixel(std::floor((p>>24)*n/255.+.5))<<24);}return p;};
   const auto outputBounds=sampling?sampling->items.at(layer.id).output:!staged&&colors.indexed()?layerStyleOutputBounds(rasterStyleGeometry(s,colors),layer.layerStyles):CompositeRegion{};
   auto styleRead=[&](int x,int y){return inCanvas(x,y)?read(x,y):Pixel(0);};LayerStyleSampler sampler(layer.layerStyles,&colors);
   int x0=0,y0=0,x1=r.width,y1=r.height;
   if(!staged&&!sampling&&mode==LayerBlendMode::Normal&&s.format==timeline::RasterFormat::Rgba&&!std::getenv("MOONSPRITE_STYLE_RENDER_REFERENCE")){
     if(auto rows=LayerMoveCompositeCache::sourceRows(s)){
       int left=s.width,top=s.height,right=0,bottom=0;
       for(int y=0;y<s.height;++y){const auto span=rows->range(s,y);if(span.first>=span.second)continue;left=std::min(left,span.first);right=std::max(right,span.second);top=std::min(top,y);bottom=y+1;}
       if(right<=left)return;
       const auto bounds=layerStyleOutputBounds({s.offsetX+left,s.offsetY+top,right-left,bottom-top},layer.layerStyles);
       x0=int(std::clamp<std::int64_t>(std::int64_t(bounds.x)-r.x,0,r.width));y0=int(std::clamp<std::int64_t>(std::int64_t(bounds.y)-r.y,0,r.height));
       x1=int(std::clamp<std::int64_t>(std::int64_t(bounds.x)+bounds.width-r.x,0,r.width));y1=int(std::clamp<std::int64_t>(std::int64_t(bounds.y)+bounds.height-r.y,0,r.height));
     }
   }
   std::shared_ptr<const StyleCoverage> coverage;
   const bool coverageRegion=!std::getenv("MOONSPRITE_STYLE_COVERAGE_REGION_REFERENCE");
   const int coverageX=coverageRegion?x0:0,coverageY=coverageRegion?y0:0,coverageW=coverageRegion?x1-x0:r.width,coverageH=coverageRegion?y1-y0:r.height;
   if(hasStyle&&!staged&&!(mask&&mask->visible)&&s.format==timeline::RasterFormat::Rgba&&!colors.indexed()&&!std::getenv("MOONSPRITE_STYLE_COVERAGE_REFERENCE"))coverage=prepareStyleCoverage(s,r.x+coverageX,r.y+coverageY,coverageW,coverageH,*layer.layerStyles,styleRead);
   styleRows(y0,y1,x1-x0,[&](int top,int bottom){for(int y=top;y<bottom;++y)for(int x=x0;x<x1;++x){const int wx=r.x+x,wy=r.y+y;const auto p=(sampling||(!staged&&colors.indexed()))&&!compositeContains(outputBounds,wx,wy)?Pixel(0):inCanvas(wx,wy)?sampler.sample(read(wx,wy),wx,wy,s.offsetX,s.offsetY,s.width,s.height,styleRead,nullptr,styleCoverageAt(coverage.get(),std::size_t(y-coverageY)*coverageW+x-coverageX)):read(wx,wy);auto& d=out[std::size_t(y)*r.width+x];d=mode==LayerBlendMode::Normal?over(d,p,opacity):blendLayerPixel(d,p,opacity,mode);}});return;
  }
  const auto mappedStyle=colors.mappedStyle(layer.layerStyles);
  const bool fastStyle=hasStyle&&!std::getenv("MOONSPRITE_STYLE_RENDER_REFERENCE");
  std::array<std::array<unsigned,256>,3> overlayLut{};
  if(fastStyle&&mappedStyle->overlayEnabled){const double amount=(mappedStyle->color>>24)/255.;for(int channel=0;channel<3;++channel)for(int value=0;value<256;++value)overlayLut[channel][value]=unsigned(std::floor(value+double(int((mappedStyle->color>>(channel*8))&255)-value)*amount+.5));}
  auto gradientStyle=mappedStyle;if(gradientStyle){gradientStyle->overlayEnabled=false;gradientStyle->stroke.enabled=false;gradientStyle->shadow.enabled=false;gradientStyle->innerGlow.enabled=false;gradientStyle->gradientMapEnabled=false;}
  const LayerStyleSampler gradientSampler(gradientStyle);
  auto masked=[&](Pixel p,int x,int y){if(mask&&mask->visible){const auto n=compositeMaskCoverage(*mask,x,y,maskPreview,maskPixelsPreview);p=(p&0xffffff)|(Pixel(std::floor((p>>24)*n/255.+.5))<<24);}if(!inCanvas(x,y))return p;if(fastStyle){if(!(p>>24))return p;if(mappedStyle->overlayEnabled)p=(p&0xff000000)|overlayLut[0][p&255]|(overlayLut[1][(p>>8)&255]<<8)|(overlayLut[2][(p>>16)&255]<<16);if(mappedStyle->gradientEnabled)p=gradientSampler.sample(p,x,y,s.offsetX,s.offsetY,s.width,s.height,[](int,int){return Pixel(0);});return p;}p=timeline::applyColorOverlay(p,mappedStyle);return timeline::applyGradientOverlay(p,mappedStyle,x,y,s.offsetX,s.offsetY,s.width,s.height);};
  if(preview && (layer.id==previewLayer || (!previewOwnerCelId.empty() && resolved.source && resolved.source->id==previewOwnerCelId)||linkedPreview)){
   if(!std::getenv("MOONSPRITE_INTERACTION_V2_REFERENCE")&&mode==LayerBlendMode::Normal&&opacity==1&&!hasStyle&&!(mask&&mask->visible)&&!colors.indexed()&&previewWidth>0){
    const auto left=std::max<std::int64_t>(r.x,std::int64_t(previewX)+linkedDx),right=std::min<std::int64_t>(std::int64_t(r.x)+r.width,std::int64_t(previewX)+linkedDx+previewWidth);
    if(right>left)for(int y=0;y<r.height;++y){const auto py=std::int64_t(r.y)+y-previewY-linkedDy,px=left-previewX-linkedDx;if(py<0)continue;const auto offset=std::uint64_t(py)*previewWidth+px;if(offset>=preview->size())continue;const auto count=std::min<std::size_t>(std::size_t(right-left),preview->size()-std::size_t(offset));compositeOpaqueRgbaRow(out.data()+std::size_t(y)*r.width+std::size_t(left-r.x),preview->data()+offset,count);}return;
   }
   for(int y=0;y<r.height;++y)for(int x=0;x<r.width;++x){const auto px=std::int64_t(r.x)+x-previewX-linkedDx,py=std::int64_t(r.y)+y-previewY-linkedDy;if(px>=0 && py>=0 && px<previewWidth && std::uint64_t(py)*previewWidth+px<preview->size())out[std::size_t(y)*r.width+x]=mode==LayerBlendMode::Normal?over(out[std::size_t(y)*r.width+x],masked((*preview)[std::size_t(py)*previewWidth+std::size_t(px)],r.x+x,r.y+y),opacity):blendLayerPixel(out[std::size_t(y)*r.width+x],masked((*preview)[std::size_t(py)*previewWidth+std::size_t(px)],r.x+x,r.y+y),opacity,mode);}return;
  }
  const auto left=std::max<std::int64_t>(r.x,s.offsetX),top=std::max<std::int64_t>(r.y,s.offsetY);
  const auto right=std::min<std::int64_t>(std::int64_t(r.x)+r.width,std::int64_t(s.offsetX)+s.width),bottom=std::min<std::int64_t>(std::int64_t(r.y)+r.height,std::int64_t(s.offsetY)+s.height);
  if(right<=left||bottom<=top)return;
  // Legacy opacityGroupCompositeStack excludes empty owners. Reuse only
  // committed summaries while callers may hold live mutable pixel storage.
  if(cacheContent?!timeline.hasVisiblePixels(cel->id,colors):timeline.isKnownEmpty(cel->id,colors))return;
  // A transparent destination keeps source RGB. Preserve the scalar alpha
  // rounding order, but compute it once per possible byte instead of per pixel.
  std::array<Pixel,256> isolatedAlpha{};
  if(mode==LayerBlendMode::Normal && opacity!=1)
   for(unsigned a=1;a<256;++a)isolatedAlpha[a]=Pixel(std::floor((a/255.0*opacity)*255+0.5))<<24;
  auto* moveCache=LayerMoveCompositeScope::current();
  std::shared_ptr<LayerMoveCompositeCache::Rows> rowBounds;
  const bool cacheRows=moveCache||(cacheContent&&!std::getenv("MOONSPRITE_FIRST_DRAG_REFERENCE")&&!std::getenv("MOONSPRITE_LAYER_MOVE_REFERENCE"));
  if(cacheRows&&std::uint64_t(s.height)*sizeof(std::pair<int,int>)<=raster_memory::byteLimit()/64&&mode==LayerBlendMode::Normal&&s.format==timeline::RasterFormat::Rgba&&!(mask&&mask->visible)&&(!hasStyle||fastStyle))rowBounds=moveCache?moveCache->rowsFor(s):LayerMoveCompositeCache::sourceRows(s);
  auto renderRows=[&](int first,int last){for(auto y=first;y<last;++y){
   auto rowLeft=left,rowRight=right;
   if(rowBounds){const auto span=rowBounds->range(s,int(y-s.offsetY));rowLeft=std::max(rowLeft,std::int64_t(s.offsetX)+span.first);rowRight=std::min(rowRight,std::int64_t(s.offsetX)+span.second);if(rowRight<=rowLeft)continue;}
   auto blendSpan=[&](std::int64_t rowLeft,std::int64_t rowRight){
   const auto src=raster::worldIndex(s,rowLeft,y).value(),dst=std::size_t(y-r.y)*r.width+std::size_t(rowLeft-r.x);
   if(s.format==timeline::RasterFormat::Indexed||(mask&&mask->visible)||hasStyle){for(auto x=rowLeft;x<rowRight;++x){auto& dstPixel=out[dst+std::size_t(x-rowLeft)];const auto raw=colors.rgba(s.format,s.pixels[src+std::size_t(x-rowLeft)]);if(fastStyle&&mode==LayerBlendMode::Normal&&!(raw>>24))continue;const auto p=masked(raw,int(x),int(y));dstPixel=mode==LayerBlendMode::Normal?over(dstPixel,p,opacity):blendLayerPixel(dstPixel,p,opacity,mode);}return;}
   if(mode!=LayerBlendMode::Normal)blendLayerRow(out.data()+dst,s.pixels.data()+src,std::size_t(rowRight-rowLeft),opacity,mode);
   else if(opacity==1)compositeOpaqueRgbaRow(out.data()+dst,s.pixels.data()+src,std::size_t(rowRight-rowLeft));
   else {
    auto* output=out.data()+dst;const auto* source=s.pixels.data()+src;
    for(std::size_t x=0;x<std::size_t(rowRight-rowLeft);++x){const Pixel p=source[x];const auto alpha=p>>24;if(!alpha)continue;
     output[x]=(output[x]>>24)?over(output[x],p,opacity):(p&0xffffff)|isolatedAlpha[alpha];
    }
   }
   };
   if(!suffixReplay)blendSpan(rowLeft,rowRight);
   else if(!suffixReplay->replayRows.empty()){
    const auto row=std::size_t(y-r.y);
    for(auto i=suffixReplay->replayRows[row];i<suffixReplay->replayRows[row+1];++i){const auto run=suffixReplay->replayRuns[i];const auto begin=std::max(rowLeft,std::int64_t(r.x)+run.first),end=std::min(rowRight,std::int64_t(r.x)+run.second);if(begin<end)blendSpan(begin,end);}
   }else{
    const auto offset=std::size_t(y-r.y)*r.width;
    while(rowLeft<rowRight){while(rowLeft<rowRight&&suffixReplay->suffixDependent[offset+std::size_t(rowLeft-r.x)]!=1)++rowLeft;const auto begin=rowLeft;while(rowLeft<rowRight&&suffixReplay->suffixDependent[offset+std::size_t(rowLeft-r.x)]==1)++rowLeft;if(begin<rowLeft)blendSpan(begin,rowLeft);}
   }
  }};
  if(fastStyle)styleRows(int(top),int(bottom),int(right-left),renderRows);else renderRows(int(top),int(bottom));
 };
 const auto* styleCache=LayerMoveCompositeScope::current();
 const bool cachedStyle=styleCache&&styleCache->dynamicProperties&&state.masks.empty()&&!colors.indexed()&&
   std::all_of(state.groups.begin(),state.groups.end(),[](const auto& g){return g.opacity==1&&g.blendMode=="normal"&&!g.clippingMask&&!g.cumulativeBlend&&!timeline::styleVisible(g.layerStyles);});
 const bool sampledLayer=std::any_of(state.layers.begin(),state.layers.end(),[&](const auto& l){if(!layerStyleNeedsSampling(l.layerStyles))return false;if(cachedStyle){const auto* c=timeline.findCel(l.id,frameId);const auto source=c?timeline.resolveSurface(c->id):timeline::Resolution{};if(source.source&&std::find(styleCache->owners.begin(),styleCache->owners.end(),source.source->id)!=styleCache->owners.end())return false;}return true;});
 if(sampling||(colors.indexed()&&std::any_of(state.groups.begin(),state.groups.end(),[](const auto& g){return timeline::styleVisible(g.layerStyles);}))||sampledLayer||std::any_of(state.groups.begin(),state.groups.end(),[](const auto& g){return layerStyleNeedsSampling(g.layerStyles);})||std::any_of(state.layers.begin(),state.layers.end(),[](const auto& l){return l.clippingMask;})||std::any_of(state.groups.begin(),state.groups.end(),[](const auto& g){return g.clippingMask||g.cumulativeBlend;}))return compositeClippingRegion(timeline,frameId,r,masks,[&](auto i,auto tile,auto& pixels){renderLayer(i,tile,pixels,true);},maskPreview,previewLayer,preview,previewWidth,previewX,previewY,maskPixelsPreview,&colors,sampling);
 // Pass-through normal groups share the same live backdrop, so preserve
 // their exact traversal. Cache the prefix and the backdrop-independent pixels
 // of the suffix; dependent pixels retain the original sequence of blends.
 // Isolated groups, masks, styles and special raster types keep the full path.
 if(auto* cache=LayerMoveCompositeScope::current();cache&&!std::getenv("MOONSPRITE_MOVE_INPUT_REFERENCE")&&(!preview||!std::getenv("MOONSPRITE_INTERACTION_V2_REFERENCE"))&&!maskPreview&&!sampling&&targetLayerId.empty()&&state.masks.empty()&&
    std::all_of(state.groups.begin(),state.groups.end(),[](const auto& g){return g.opacity==1&&g.blendMode=="normal"&&!g.clippingMask&&!g.cumulativeBlend&&!timeline::styleVisible(g.layerStyles);})&&
    std::all_of(state.layers.begin(),state.layers.end(),[&](const auto& l){const auto* cel=timeline.findCel(l.id,frameId);const auto resolved=cel?timeline.resolveSurface(cel->id):timeline::Resolution{};const bool dynamic=cache->dynamicProperties&&resolved.source&&std::find(cache->owners.begin(),cache->owners.end(),resolved.source->id)!=cache->owners.end();return l.kind.empty()&&!l.clippingMask&&(!timeline::styleVisible(l.layerStyles)||dynamic);})){
  ++layerMoveCacheEligible;std::vector<std::size_t> order;
  if(state.groups.empty())order=frameCompositeLayerOrder(timeline,frameId);
  else (void)compositeGroupedRegion(timeline,frameId,CompositeRegion{0,0,1,1},masks,[&](std::size_t index,auto,auto&){order.push_back(index);});
  std::size_t first=order.size(),last=0;std::vector<std::uint64_t> signature;signature.reserve(order.size()*11);bool supported=true;
  for(std::size_t n=0;n<order.size();++n){const auto& l=state.layers[order[n]];const auto* cel=timeline.findCel(l.id,frameId);const auto resolved=cel?timeline.resolveSurface(cel->id):timeline::Resolution{};
   if(resolved.issue!=timeline::LinkIssue::None){supported=false;break;}
   const auto* surface=resolved.surface;if(surface&&surface->format!=timeline::RasterFormat::Rgba){supported=false;break;}
   const bool moving=(resolved.source&&std::find(cache->owners.begin(),cache->owners.end(),resolved.source->id)!=cache->owners.end())||(preview&&(l.id==previewLayer||(surface&&linkedPreviewRoot.surface&&surface->pixels.identity()==linkedPreviewRoot.surface->pixels.identity())));if(moving){first=std::min(first,n);last=n;}
   const double opacity=frameCelOpacity(timeline,l,frameId);std::uint64_t opacityBits=0;std::memcpy(&opacityBits,&opacity,sizeof(opacity));
   const bool dynamic=moving&&cache->dynamicProperties;
   signature.push_back(order[n]);signature.push_back(dynamic?0:l.visible);signature.push_back(dynamic?0:opacityBits);signature.push_back(moving);
   signature.push_back(dynamic?0:static_cast<std::uint64_t>(*parseLayerBlendMode(l.blendMode)));
   signature.push_back(!dynamic&&surface?surface->pixels.revision():0);signature.push_back(!dynamic&&surface?reinterpret_cast<std::uintptr_t>(surface->pixels.identity()):0);
   signature.push_back(surface?surface->width:0);signature.push_back(surface?surface->height:0);
   signature.push_back(surface&&!moving?std::uint32_t(surface->offsetX):0);signature.push_back(surface&&!moving?std::uint32_t(surface->offsetY):0);
  }
  layerMoveCacheFirst=first;const auto area=std::uint64_t(r.width)*r.height;
  if(supported&&first<order.size()&&area*9<=raster_memory::byteLimit()/8){
   const bool same=cache->valid&&cache->signature==signature&&cache->region.x==r.x&&cache->region.y==r.y&&cache->region.width==r.width&&cache->region.height==r.height;
   if(!same){
    // Only backdrop-independent suffix pixels are reused. An opaque scratch
    // backdrop accelerates cache preparation; every reused pixel has replaced
    // it with a normal fully opaque source before any later blending.
    std::vector<Pixel> base(std::size_t(area),0),suffix(std::size_t(area),0xff000000u);std::vector<std::uint8_t> dependent(std::size_t(area),2);
    for(std::size_t n=0;n<first;++n)renderLayer(order[n],r,base);
    for(std::size_t n=last+1;n<order.size();++n){
     const auto& layer=state.layers[order[n]];renderLayer(order[n],r,suffix);
     const auto opacity=frameCelOpacity(timeline,layer,frameId);if(!layer.visible||opacity<=0)continue;
     const bool replaces=layer.blendMode=="normal"&&opacity==1;
     const auto* cel=timeline.findCel(layer.id,frameId);const auto resolved=cel?timeline.resolveSurface(cel->id):timeline::Resolution{};if(!resolved.surface)continue;const auto& s=*resolved.surface;
     const auto left=std::max<std::int64_t>(r.x,s.offsetX),top=std::max<std::int64_t>(r.y,s.offsetY),right=std::min<std::int64_t>(std::int64_t(r.x)+r.width,std::int64_t(s.offsetX)+s.width),bottom=std::min<std::int64_t>(std::int64_t(r.y)+r.height,std::int64_t(s.offsetY)+s.height);
     for(auto y=top;y<bottom;++y)for(auto x=left;x<right;++x){const auto alpha=s.pixels[std::size_t(y-s.offsetY)*s.width+std::size_t(x-s.offsetX)]>>24;
      // Non-normal scalar blending clears hidden RGB when both alphas are
      // zero. Even an alpha-zero source must replay that observable operation.
      if(!alpha&&layer.blendMode=="normal")continue;auto& value=dependent[std::size_t(y-r.y)*r.width+std::size_t(x-r.x)];if(replaces&&alpha==255)value=0;else if(value)value=1;}
    }
    // 2 means no source operation touched the pixel. Do not infer this from
    // rounded output alpha: tiny opacity can still affect translucent RGB.
    cache->base=std::move(base);cache->suffix=std::move(suffix);cache->suffixDependent=std::move(dependent);cache->signature=std::move(signature);cache->region=r;cache->valid=true;++layerMoveCacheBuilds;
    cache->replayRuns.clear();cache->replayRows.clear();
    const auto rowBytes=(std::uint64_t(r.height)+1)*sizeof(std::size_t),budget=raster_memory::byteLimit()/8;
    const auto availableRuns=budget>area*9+rowBytes?(budget-area*9-rowBytes)/sizeof(std::pair<int,int>):0;
    if(availableRuns&&!std::getenv("MOONSPRITE_INTERACTION_V2_REFERENCE")){
     cache->replayRows.reserve(std::size_t(r.height)+1);const auto maxRuns=std::min<std::size_t>(availableRuns,std::max<std::size_t>(1024,std::size_t(area)/8));bool compact=true;
     for(int y=0;y<r.height&&compact;++y){cache->replayRows.push_back(cache->replayRuns.size());const auto offset=std::size_t(y)*r.width;int x=0;
      while(x<r.width){while(x<r.width&&cache->suffixDependent[offset+x]!=1)++x;const auto start=x;while(x<r.width&&cache->suffixDependent[offset+x]==1)++x;if(start<x)cache->replayRuns.emplace_back(start,x);if(cache->replayRuns.size()>maxRuns){compact=false;break;}}
     }
     if(compact)cache->replayRows.push_back(cache->replayRuns.size());else{cache->replayRows.clear();cache->replayRuns.clear();}
    }
   }
   else ++layerMoveCacheHits;
   auto out=cache->base;for(std::size_t n=first;n<=last;++n)renderLayer(order[n],r,out);
   for(std::size_t p=0;p<out.size();++p)if(!cache->suffixDependent[p])out[p]=cache->suffix[p];
   suffixReplay=cache;
   for(std::size_t n=last+1;n<order.size();++n)renderLayer(order[n],r,out);
   suffixReplay=nullptr;return out;
  }
 }
 if(!state.groups.empty())return compositeGroupedRegion(timeline,frameId,r,masks,renderLayer,maskPreview,previewLayer,preview,previewWidth,previewX,previewY,maskPixelsPreview,&colors);
 std::vector<Pixel> out(std::size_t(r.width)*r.height,0);for(const auto index:frameCompositeLayerOrder(timeline,frameId))renderLayer(index,r,out);
 return out;
}
Pixel tintOnionPixel(Pixel source,Pixel tint,double opacity,int distance){if(!(source>>24))return 0;const double brightness=.25+(((source&255)*.2126+((source>>8)&255)*.7152+((source>>16)&255)*.0722)/255)*.75;Pixel result=Pixel(std::floor((source>>24)*(std::clamp(opacity,0.,100.)/100.0)/std::max(1,distance)*(tint>>24)/255+.5))<<24;for(int shift:{0,8,16})result|=Pixel(std::floor(((tint>>shift)&255)*brightness+.5))<<shift;return result;}
namespace {
// Legacy onion-skin.ts creates display-only layers below a clipping chain's
// base, then runs the ordinary composite plan. Never mutate artwork/history.
std::vector<Pixel> compositeClippingOnionRegion(const timeline::Timeline& timeline,const std::string& frameId,const std::string& layerId,CompositeRegion region,const OnionSkinSettings& settings,const std::string& previewLayer,const std::vector<Pixel>* preview,int previewWidth,const timeline::AttachedMask* maskPreview,const RasterColorContext* colorContext,int previewX,int previewY){
 const auto& original=timeline.state();timeline::AttachedMaskLookup masks(original);const RasterColorContext fallbackColors;const auto& colors=colorContext?*colorContext:fallbackColors;
 if(region.width<0||region.height<0||std::int64_t(region.x)+region.width>std::numeric_limits<int>::max()||std::int64_t(region.y)+region.height>std::numeric_limits<int>::max()||std::uint64_t(region.width)*region.height>raster_memory::pixelLimit())throw std::invalid_argument("Invalid onion region");
 timeline::State display;display.canvasWidth=original.canvasWidth;display.canvasHeight=original.canvasHeight;display.layers=original.layers;display.frames=original.frames;display.groups=original.groups;display.loopSections=original.loopSections;
 // Keep committed raster storage shared in this transient shell. Ordinary
 // Timeline/LinkedPixelStorage copy semantics remain deep value copies.
 auto sharedSurface=[](const timeline::Surface& s){timeline::Surface out;out.width=s.width;out.height=s.height;out.offsetX=s.offsetX;out.offsetY=s.offsetY;out.storageOriginX=s.storageOriginX;out.storageOriginY=s.storageOriginY;out.format=s.format;out.pixels.share(s.pixels);return out;};
 for(const auto& c:original.cels){timeline::Cel copy;copy.id=c.id;copy.layerId=c.layerId;copy.frameId=c.frameId;copy.linkedCelId=c.linkedCelId;copy.runtimeSharedCelId=c.runtimeSharedCelId;copy.opacity=c.opacity;copy.zIndex=c.zIndex;copy.text=c.text;if(c.surface)copy.surface=sharedSurface(*c.surface);display.cels.push_back(std::move(copy));}
 for(const auto& m:original.masks){timeline::MaskSlot copy;copy.ownerId=m.ownerId;copy.frameId=m.frameId;copy.group=m.group;copy.mask.id=m.mask.id;copy.mask.linkedMaskId=m.mask.linkedMaskId;copy.mask.visible=m.mask.visible;copy.mask.locked=m.mask.locked;copy.mask.autoLinkAnimationCels=m.mask.autoLinkAnimationCels;copy.mask.moveWithOwner=m.mask.moveWithOwner;copy.mask.surface=sharedSurface(m.mask.surface);display.masks.push_back(std::move(copy));}
 const auto& frames=original.frames;const int active=int(timeline.frameIndex(frameId));const auto* section=timeline::loopAtFrame(original,frameId);const auto range=section?timeline::loopRange(original,*section):timeline::LoopRange{0,int(frames.size())-1};const int length=range.end-range.start+1;
 struct Ref{std::string frame;int distance;Pixel tint;double opacity;};std::vector<Ref> refs;
 auto appendRefs=[&](bool previous){const int limit=std::min(int(std::floor(std::clamp(previous?settings.previousFrames:settings.nextFrames,0.,8.)+.5)),section?length-1:8);for(int d=limit;d>=1;--d){int n=active+(previous?-d:d);if(section)n=range.start+(n-range.start+length)%length;if(n>=0&&n<int(frames.size()))refs.push_back({frames[n].id,d,previous?settings.previousColor:settings.nextColor,previous?settings.previousOpacity:settings.nextOpacity});}};
 appendRefs(true);appendRefs(false);std::vector<std::vector<timeline::Layer>> ghosts(original.layers.size());std::size_t serial=0;
 // Native stores top-first, legacy bottom-first: reverse both requested
 // owners and generated insertions to preserve the legacy render order.
 for(std::size_t cursor=original.layers.size();cursor>0;--cursor){const auto i=cursor-1;const auto& layer=original.layers[i];if((settings.allLayers?bool(layer.background):layer.id!=layerId)||!timeline::isLayerEffectivelyVisible(original,layer))continue;
  auto anchor=i;while(anchor+1<original.layers.size()&&original.layers[anchor].clippingMask&&original.layers[anchor+1].groupId==layer.groupId)++anchor;int z=0;if(const auto* c=timeline.findCel(original.layers[anchor].id,frameId)){const auto r=timeline.resolveSurface(c->id);if(r.source)z=r.source->zIndex;}
  for(const auto& ref:refs){if(ref.opacity<=0||!(ref.tint>>24))continue;const auto* c=timeline.findCel(layer.id,ref.frame);if(!c)continue;const auto resolved=timeline.resolveSurface(c->id);if(resolved.issue!=timeline::LinkIssue::None)throw std::invalid_argument("Invalid onion link");if(!resolved.surface)continue;
   const auto& s=*resolved.surface;const auto* mask=masks.resolve(layer.id,ref.frame);std::vector<Pixel> pixels(std::size_t(region.width)*region.height);bool visible=false;
   auto read=[&](int x,int y){auto p=colors.readWorld(s,x,y);if(mask&&mask->visible){const auto n=timeline::maskCoverage(raster::readWorld(mask->surface,x,y));p=(p&0xffffff)|(Pixel(std::floor((p>>24)*n/255.+.5))<<24);}return p;};LayerStyleSampler sampler(layer.layerStyles,&colors);
   const auto indexed=colors.indexed();
   const auto outputBounds=indexed?layerStyleOutputBounds(rasterStyleGeometry(s,colors),layer.layerStyles):CompositeRegion{};
   const auto celOpacity=frameCelOpacity(timeline,layer,ref.frame);
   auto inCanvas=[&](int x,int y){return !indexed||(x>=0&&y>=0&&(original.canvasWidth<=0||x<original.canvasWidth)&&(original.canvasHeight<=0||y<original.canvasHeight));};auto styleRead=[&](int x,int y){return inCanvas(x,y)?read(x,y):Pixel(0);};for(int y=0;y<region.height;++y)for(int x=0;x<region.width;++x){const int wx=region.x+x,wy=region.y+y;if(indexed&&(!inCanvas(wx,wy)||!compositeContains(outputBounds,wx,wy)))continue;auto source=inCanvas(wx,wy)?sampler.sample(read(wx,wy),wx,wy,s.offsetX,s.offsetY,s.width,s.height,styleRead):read(wx,wy);auto& p=pixels[std::size_t(y)*region.width+x];p=tintOnionPixel(over(0,source,celOpacity),ref.tint,ref.opacity,ref.distance);visible=visible||bool(p>>24);}
   if(!visible)continue;std::string id;do{id="__moon_onion_display_"+std::to_string(++serial);}while(timeline.hasLayer(id)||timeline.findCelById(id));timeline::Layer ghost;ghost.id=id;ghost.name=U"Onion skin";ghost.locked=true;ghost.groupId=layer.groupId;ghosts[anchor].push_back(std::move(ghost));timeline::Cel cel;cel.id=id;cel.layerId=id;cel.frameId=frameId;cel.zIndex=z;cel.surface=timeline::Surface{region.width,region.height,region.x,region.y,{},{},timeline::LinkedPixelStorage(std::move(pixels))};display.cels.push_back(std::move(cel));
  }
 }
 display.layers.clear();for(std::size_t i=0;i<original.layers.size();++i){display.layers.push_back(original.layers[i]);for(auto g=ghosts[i].rbegin();g!=ghosts[i].rend();++g)display.layers.push_back(std::move(*g));}
 // Render-only projection: tile authority remains on the source Timeline.
 // This transient shell borrows committed raster caches and cannot edit/save.
 for(auto& layer:display.layers)if(layer.kind=="tilemap"){layer.kind.clear();layer.tilemapTilesetId.clear();}
 return compositeNormalRegion(timeline::Timeline(std::move(display)),frameId,region,previewLayer,preview,previewWidth,previewX,previewY,false,{},{},maskPreview,nullptr,colorContext);
}
}
std::vector<Pixel> compositeOnionRegion(const timeline::Timeline& timeline,const std::string& frameId,const std::string& layerId,CompositeRegion region,const OnionSkinSettings& settings,const std::string& previewLayer,const std::vector<Pixel>* preview,int previewWidth,const timeline::AttachedMask* maskPreview,const RasterColorContext* colorContext,int previewX,int previewY){
 const RasterColorContext fallbackColors;const auto& colors=colorContext?*colorContext:fallbackColors;
 if(!settings.enabled || timeline.state().frames.size()<2)return compositeNormalRegion(timeline,frameId,region,previewLayer,preview,previewWidth,previewX,previewY,false,{},{},maskPreview,nullptr,colorContext);
 if(colors.indexed()||std::any_of(timeline.state().layers.begin(),timeline.state().layers.end(),[](const auto& l){return l.clippingMask||l.kind=="adjustment"||layerStyleNeedsSampling(l.layerStyles);})||std::any_of(timeline.state().groups.begin(),timeline.state().groups.end(),[](const auto& g){return g.clippingMask||g.cumulativeBlend||layerStyleNeedsSampling(g.layerStyles);}))return compositeClippingOnionRegion(timeline,frameId,layerId,region,settings,previewLayer,preview,previewWidth,maskPreview,colorContext,previewX,previewY);
 const auto* linkedPreviewSlot=previewLayer.empty()?nullptr:timeline.findCel(previewLayer,frameId);
 const auto linkedPreviewRoot=linkedPreviewSlot?timeline.resolveSurface(linkedPreviewSlot->id):timeline::Resolution{};

 const auto& frames=timeline.state().frames;const auto active=std::find_if(frames.begin(),frames.end(),[&](const auto& f){return f.id==frameId;});if(active==frames.end())throw std::invalid_argument("Unknown onion frame");const int index=int(active-frames.begin());
 const auto* section=timeline::loopAtFrame(timeline.state(),frameId);const auto range=section?timeline::loopRange(timeline.state(),*section):timeline::LoopRange{0,int(frames.size())-1};const int length=range.end-range.start+1;auto neighbor=[&](int offset){const int target=index+offset;return section?range.start+(target-range.start+length)%length:target;};
 timeline::AttachedMaskLookup masks(timeline.state());
 auto renderLayer=[&](std::size_t index,CompositeRegion region,std::vector<Pixel>& out){const auto& layer=timeline.state().layers[index];const auto mode=*parseLayerBlendMode(layer.blendMode);const auto mappedStyle=colors.mappedStyle(layer.layerStyles);if(!layer.visible)return;
  auto blend=[&](const std::string& id,bool ghost,Pixel tint,double opacity,int distance){const auto* slot=timeline.findCel(layer.id,id);const bool absentPreview=!slot&&!ghost&&id==frameId&&preview&&layer.id==previewLayer&&previewWidth>0;if(!slot&&!absentPreview)return;const auto resolved=slot?timeline.resolveSurface(slot->id):timeline::Resolution{};if(resolved.issue!=timeline::LinkIssue::None)throw std::invalid_argument("Invalid onion link");if(!resolved.surface&&!absentPreview)return;timeline::Surface previewGeometry;if(absentPreview){previewGeometry.width=previewWidth;previewGeometry.height=int(preview->size()/std::size_t(previewWidth));previewGeometry.offsetX=previewX;previewGeometry.offsetY=previewY;}const auto& s=absentPreview?previewGeometry:*resolved.surface;const double celOpacity=frameCelOpacity(timeline,layer,id);
   const bool linkedPreview=linkedPreviewRoot.surface&&s.pixels.identity()==linkedPreviewRoot.surface->pixels.identity();const auto dx=linkedPreview?std::int64_t(s.offsetX)-linkedPreviewRoot.surface->offsetX:0,dy=linkedPreview?std::int64_t(s.offsetY)-linkedPreviewRoot.surface->offsetY:0;
   const auto left=std::max<std::int64_t>(region.x,s.offsetX);
   const auto top=std::max<std::int64_t>(region.y,s.offsetY);
   const auto right=std::min(std::int64_t(region.x)+region.width,std::int64_t(s.offsetX)+s.width);
   const auto bottom=std::min(std::int64_t(region.y)+region.height,std::int64_t(s.offsetY)+s.height);
   if(left>=right||top>=bottom)return;
   const auto* mask=masks.resolve(layer.id,id);
   if(maskPreview&&mask&&maskPreview->id==mask->id)mask=maskPreview;
   const bool masked=mask&&mask->visible;
   const bool showPreview=preview&&!ghost&&id==frameId&&(layer.id==previewLayer||linkedPreview);
   for(auto y=top;y<bottom;++y)for(auto x=left;x<right;++x){
    const auto sourceIndex=std::size_t(y-s.offsetY)*s.width+std::size_t(x-s.offsetX);
    Pixel source=absentPreview?Pixel{}:colors.rgba(s.format,s.pixels[sourceIndex]);
    if(showPreview){
     const auto px=x-previewX-dx,py=y-previewY-dy;
     source=px>=0&&py>=0&&px<previewWidth&&std::uint64_t(py)*previewWidth+px<preview->size()
       ?(*preview)[std::size_t(py)*previewWidth+std::size_t(px)]:0;
    }
    if(masked){
     const auto coverage=timeline::maskCoverage(raster::readWorld(mask->surface,x,y));
     source=(source&0xffffff)|(Pixel(std::floor((source>>24)*coverage/255.+.5))<<24);
    }
    source=timeline::applyColorOverlay(source,mappedStyle);
    source=timeline::applyGradientOverlay(source,mappedStyle,int(x),int(y),s.offsetX,s.offsetY,s.width,s.height);
    auto& destination=out[std::size_t(y-region.y)*region.width+std::size_t(x-region.x)];
    if(ghost){
     const auto isolated=over(0,source,celOpacity);
     destination=over(destination,tintOnionPixel(isolated,tint,opacity,distance),1);
    }else{
     destination=mode==LayerBlendMode::Normal?over(destination,source,celOpacity)
       :blendLayerPixel(destination,source,celOpacity,mode);
    }
   }
  };
  if(settings.allLayers || layer.id==layerId){for(int distance=std::min(int(std::floor(std::clamp(settings.previousFrames,0.,8.)+.5)),section?length-1:8);distance>=1;--distance){const int n=neighbor(-distance);if(n>=0)blend(frames[n].id,true,settings.previousColor,settings.previousOpacity,distance);}for(int distance=1;distance<=std::min(int(std::floor(std::clamp(settings.nextFrames,0.,8.)+.5)),section?length-1:8);++distance){const int n=neighbor(distance);if(n<int(frames.size()))blend(frames[n].id,true,settings.nextColor,settings.nextOpacity,distance);}}
  blend(frameId,false,0,0,0);
 };
 if(!timeline.state().groups.empty())return compositeGroupedRegion(timeline,frameId,region,masks,renderLayer,maskPreview,previewLayer,preview,previewWidth,previewX,previewY,nullptr,&colors);
 std::vector<Pixel> out(std::size_t(region.width)*region.height,0);for(const auto index:frameCompositeLayerOrder(timeline,frameId))renderLayer(index,region,out);
 return out;
}

}
