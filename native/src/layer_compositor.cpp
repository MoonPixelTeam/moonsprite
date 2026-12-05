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
namespace moon {
namespace {
using Pixel=timeline::Pixel;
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
 for(std::size_t p=0;p<count;) {
  const auto alpha=source[p]>>24;
  if(!alpha){++p;continue;}
  if(alpha==255){const auto first=p++;while(p<count && (source[p]>>24)==255)++p;std::copy(source+first,source+p,output+first);continue;}
  // Match legacy's opaque destination fast path (round once per channel).
  if((output[p]>>24)==255){const auto a=alpha/255.0;Pixel result=0xff000000;for(int shift:{0,8,16})result|=Pixel(std::floor(((source[p]>>shift)&255)*a+((output[p]>>shift)&255)*(1-a)+0.5))<<shift;output[p]=result;}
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
 if(r.width<0 || r.height<0 || std::int64_t(r.x)+r.width>std::numeric_limits<int>::max() || std::int64_t(r.y)+r.height>std::numeric_limits<int>::max() || std::uint64_t(r.width)*r.height>64*1024*1024)throw std::invalid_argument("Invalid composite region");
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
   auto styleRead=[&](int x,int y){return inCanvas(x,y)?read(x,y):Pixel(0);};LayerStyleSampler sampler(layer.layerStyles,&colors);for(int y=0;y<r.height;++y)for(int x=0;x<r.width;++x){const int wx=r.x+x,wy=r.y+y;const auto p=(sampling||(!staged&&colors.indexed()))&&!compositeContains(outputBounds,wx,wy)?Pixel(0):inCanvas(wx,wy)?sampler.sample(read(wx,wy),wx,wy,s.offsetX,s.offsetY,s.width,s.height,styleRead):read(wx,wy);auto& d=out[std::size_t(y)*r.width+x];d=mode==LayerBlendMode::Normal?over(d,p,opacity):blendLayerPixel(d,p,opacity,mode);}return;
  }
  const auto mappedStyle=colors.mappedStyle(layer.layerStyles);
  auto masked=[&](Pixel p,int x,int y){if(mask&&mask->visible){const auto n=compositeMaskCoverage(*mask,x,y,maskPreview,maskPixelsPreview);p=(p&0xffffff)|(Pixel(std::floor((p>>24)*n/255.+.5))<<24);}if(!inCanvas(x,y))return p;p=timeline::applyColorOverlay(p,mappedStyle);return timeline::applyGradientOverlay(p,mappedStyle,x,y,s.offsetX,s.offsetY,s.width,s.height);};
  if(preview && (layer.id==previewLayer || (!previewOwnerCelId.empty() && resolved.source && resolved.source->id==previewOwnerCelId)||linkedPreview)){for(int y=0;y<r.height;++y)for(int x=0;x<r.width;++x){const auto px=std::int64_t(r.x)+x-previewX-linkedDx,py=std::int64_t(r.y)+y-previewY-linkedDy;if(px>=0 && py>=0 && px<previewWidth && std::uint64_t(py)*previewWidth+px<preview->size())out[std::size_t(y)*r.width+x]=mode==LayerBlendMode::Normal?over(out[std::size_t(y)*r.width+x],masked((*preview)[std::size_t(py)*previewWidth+std::size_t(px)],r.x+x,r.y+y),opacity):blendLayerPixel(out[std::size_t(y)*r.width+x],masked((*preview)[std::size_t(py)*previewWidth+std::size_t(px)],r.x+x,r.y+y),opacity,mode);}return;}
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
  for(auto y=top;y<bottom;++y){
   const auto src=raster::worldIndex(s,left,y).value(),dst=std::size_t(y-r.y)*r.width+std::size_t(left-r.x);
   if(s.format==timeline::RasterFormat::Indexed||(mask&&mask->visible)||hasStyle){for(auto x=left;x<right;++x){auto& dstPixel=out[dst+std::size_t(x-left)];const auto p=masked(colors.rgba(s.format,s.pixels[src+std::size_t(x-left)]),int(x),int(y));dstPixel=mode==LayerBlendMode::Normal?over(dstPixel,p,opacity):blendLayerPixel(dstPixel,p,opacity,mode);}continue;}
   if(mode!=LayerBlendMode::Normal)blendLayerRow(out.data()+dst,s.pixels.data()+src,std::size_t(right-left),opacity,mode);
   else if(opacity==1)compositeOpaqueRgbaRow(out.data()+dst,s.pixels.data()+src,std::size_t(right-left));
   else {
    auto* output=out.data()+dst;const auto* source=s.pixels.data()+src;
    for(std::size_t x=0;x<std::size_t(right-left);++x){const Pixel p=source[x];const auto alpha=p>>24;if(!alpha)continue;
     output[x]=(output[x]>>24)?over(output[x],p,opacity):(p&0xffffff)|isolatedAlpha[alpha];
    }
   }
  }
 };
 if(sampling||(colors.indexed()&&std::any_of(state.groups.begin(),state.groups.end(),[](const auto& g){return timeline::styleVisible(g.layerStyles);}))||std::any_of(state.layers.begin(),state.layers.end(),[](const auto& l){return layerStyleNeedsSampling(l.layerStyles);})||std::any_of(state.groups.begin(),state.groups.end(),[](const auto& g){return layerStyleNeedsSampling(g.layerStyles);})||std::any_of(state.layers.begin(),state.layers.end(),[](const auto& l){return l.clippingMask;})||std::any_of(state.groups.begin(),state.groups.end(),[](const auto& g){return g.clippingMask||g.cumulativeBlend;}))return compositeClippingRegion(timeline,frameId,r,masks,[&](auto i,auto tile,auto& pixels){renderLayer(i,tile,pixels,true);},maskPreview,previewLayer,preview,previewWidth,previewX,previewY,maskPixelsPreview,&colors,sampling);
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
 if(region.width<0||region.height<0||std::int64_t(region.x)+region.width>std::numeric_limits<int>::max()||std::int64_t(region.y)+region.height>std::numeric_limits<int>::max()||std::uint64_t(region.width)*region.height>64*1024*1024)throw std::invalid_argument("Invalid onion region");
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
