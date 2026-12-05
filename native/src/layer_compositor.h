#pragma once
#include "timeline_model.h"
#include "raster_geometry.h"
#include "raster_color_context.h"
namespace moon {
struct CompositeRegion {int x=0,y=0,width=0,height=0;};
// Legacy readMaskCoverage replaces only the transient preview coordinates;
// neighbouring style samples continue reading the original mask surface.
inline unsigned compositeMaskCoverage(const timeline::AttachedMask& mask,int x,int y,const timeline::AttachedMask* maskPreview,const timeline::Surface* pixelsPreview){
 if(maskPreview&&pixelsPreview&&mask.id==maskPreview->id)if(const auto i=raster::worldIndex(*pixelsPreview,x,y))return timeline::maskCoverage(pixelsPreview->pixels[*i]);
 return timeline::maskCoverage(raster::readWorld(mask.surface,x,y));
}
inline void applyCompositeMask(const timeline::AttachedMask* mask,std::vector<timeline::Pixel>& pixels,int x,int y,int width,int height,const timeline::AttachedMask* maskPreview,const timeline::Surface* pixelsPreview){
 if(!mask||!mask->visible)return;
 if(!maskPreview||!pixelsPreview||mask->id!=maskPreview->id){timeline::applyAttachedMask(mask,pixels,x,y,width,height);return;}
 for(int row=0;row<height;++row)for(int col=0;col<width;++col){auto& p=pixels[std::size_t(row)*width+col];const auto coverage=compositeMaskCoverage(*mask,x+col,y+row,maskPreview,pixelsPreview);p=(p&0xffffff)|(timeline::Pixel(std::floor((p>>24)*coverage/255.+.5))<<24);}
}
// Legacy layerStyleOutputBounds unions source, outer stroke and translated
// shadow blur. This is output geometry; source readers still see raw content.
inline CompositeRegion layerStyleOutputBounds(CompositeRegion b,const std::optional<timeline::ColorOverlayStyle>& style){if(b.width<=0||b.height<=0||!style||!style->enabled)return b;std::int64_t left=b.x,top=b.y,right=left+b.width,bottom=top+b.height;auto merge=[&](std::int64_t x,std::int64_t y,std::int64_t w,std::int64_t h){left=std::min(left,x);top=std::min(top,y);right=std::max(right,x+w);bottom=std::max(bottom,y+h);};if(style->stroke.enabled&&style->stroke.position!=0){const int n=style->stroke.size;merge(std::int64_t(b.x)-n,std::int64_t(b.y)-n,std::int64_t(b.width)+2*n,std::int64_t(b.height)+2*n);}if(style->shadow.enabled){const auto& sh=style->shadow;merge(std::int64_t(b.x)+sh.offsetX-sh.blur,std::int64_t(b.y)+sh.offsetY-sh.blur,std::int64_t(b.width)+2*sh.blur,std::int64_t(b.height)+2*sh.blur);}if(left<std::numeric_limits<int>::min()||top<std::numeric_limits<int>::min()||right>std::numeric_limits<int>::max()||bottom>std::numeric_limits<int>::max()||right-left>std::numeric_limits<int>::max()||bottom-top>std::numeric_limits<int>::max())throw std::length_error("Layer style bounds overflow");return {int(left),int(top),int(right-left),int(bottom-top)};}
// legacy compileCompositePointSampler: group geometry is the union of visible
// child source content bounds, independent of request tiles and group mask.
inline CompositeRegion groupStyleGeometry(const timeline::Timeline& timeline,const std::string& frame,const std::string& id,const std::string& previewLayer={},const std::vector<timeline::Pixel>* preview=nullptr,int previewWidth=0,int previewX=0,int previewY=0,const RasterColorContext* colors=nullptr){
 const auto& s=timeline.state();const RasterColorContext fallbackColors;const auto& sourceColors=colors?*colors:fallbackColors;std::optional<CompositeRegion> result;auto merge=[&](CompositeRegion b){if(b.width<=0||b.height<=0)return;if(!result){result=b;return;}const int x=std::min(result->x,b.x),y=std::min(result->y,b.y);result=CompositeRegion{x,y,std::max(result->x+result->width,b.x+b.width)-x,std::max(result->y+result->height,b.y+b.height)-y};};
 for(const auto& l:s.layers)if(l.groupId&&*l.groupId==id&&l.visible&&l.opacity>0){if(l.kind=="adjustment"){merge({0,0,s.canvasWidth,s.canvasHeight});continue;}const auto* cel=timeline.findCel(l.id,frame);const bool staged=preview&&l.id==previewLayer&&previewWidth>0;auto resolved=cel?timeline.resolveSurface(cel->id):timeline::Resolution{};if(!resolved.surface&&!staged)continue;timeline::Surface geometry;if(staged){geometry.width=previewWidth;geometry.height=int(preview->size()/std::size_t(previewWidth));geometry.offsetX=previewX;geometry.offsetY=previewY;}const auto& source=staged?geometry:*resolved.surface;int left=source.width,top=source.height,right=0,bottom=0;for(int y=0;y<source.height;++y)for(int x=0;x<source.width;++x)if((staged?(*preview)[std::size_t(y)*source.width+x]:(sourceColors.contentVisible(source.format,source.pixels[std::size_t(y)*source.width+x])?0xff000000:0))>>24){left=std::min(left,x);top=std::min(top,y);right=std::max(right,x+1);bottom=std::max(bottom,y+1);}if(right>left)merge(layerStyleOutputBounds({source.offsetX+left,source.offsetY+top,right-left,bottom-top},l.layerStyles));}
 for(const auto& g:s.groups)if(g.parentGroupId&&*g.parentGroupId==id&&g.visible&&g.opacity>0)merge(layerStyleOutputBounds(groupStyleGeometry(timeline,frame,g.id,previewLayer,preview,previewWidth,previewX,previewY,colors),g.layerStyles));return result.value_or(CompositeRegion{});
}
inline CompositeRegion rasterStyleGeometry(const timeline::Surface& surface,const RasterColorContext& colors){
 int left=surface.width,top=surface.height,right=0,bottom=0;
 for(int y=0;y<surface.height;++y)for(int x=0;x<surface.width;++x)if(colors.contentVisible(surface.format,surface.pixels[std::size_t(y)*surface.width+x])){left=std::min(left,x);top=std::min(top,y);right=std::max(right,x+1);bottom=std::max(bottom,y+1);}
 return right>left?CompositeRegion{surface.offsetX+left,surface.offsetY+top,right-left,bottom-top}:CompositeRegion{};
}
inline bool compositeContains(CompositeRegion bounds,int x,int y){return x>=bounds.x&&y>=bounds.y&&std::int64_t(x)<std::int64_t(bounds.x)+bounds.width&&std::int64_t(y)<std::int64_t(bounds.y)+bounds.height;}
// Tool point samplers compile content/output bounds once, while source pixels
// remain live. Display composition does not use this transaction-local input.
struct CompositeSamplingBounds {
 struct Item {CompositeRegion geometry,output;bool containsAdjustment=false;};
 std::unordered_map<std::string,Item> items;
 bool omitBackgrounds=false,clipStylesToCanvas=false;
};
CompositeSamplingBounds compileCompositeSamplingBounds(const timeline::Timeline&,const std::string& frame,const RasterColorContext&,bool omitBackgrounds=false);
// Adapter for legacy RGBA/indexed layer stacks, topmost first.
// Preview vectors are resolved RGBA colors; Surface words retain their format.
// Output is only the requested rectangle; caller retains unrelated cached pixels.
// Valid links resolve once per layer; stable storage origins do not affect world rendering.
// An optional preview owner replaces every linked instance of a staged owner.
std::vector<timeline::Pixel> compositeNormalRegion(const timeline::Timeline& timeline,
 const std::string& frameId,CompositeRegion region,const std::string& previewLayer={},const std::vector<timeline::Pixel>* preview=nullptr,int previewWidth=0,int previewX=0,int previewY=0,bool cacheContent=false,const std::string& targetLayerId={},const std::string& previewOwnerCelId={},const timeline::AttachedMask* maskPreview=nullptr,const timeline::Surface* maskPixelsPreview=nullptr,const RasterColorContext* colors=nullptr,const CompositeSamplingBounds* sampling=nullptr);
struct OnionSkinSettings {
 bool enabled=false,allLayers=false,showDuringPlayback=true;
 double previousFrames=1,nextFrames=1,previousOpacity=35,nextOpacity=35;
 timeline::Pixel previousColor=0xff5053ef,nextColor=0xffff7929;
};
// Display only: legacy ghost layers are inserted immediately below their owning layer.
std::vector<timeline::Pixel> compositeOnionRegion(const timeline::Timeline& timeline,
 const std::string& frameId,const std::string& layerId,CompositeRegion region,const OnionSkinSettings& settings,const std::string& previewLayer={},const std::vector<timeline::Pixel>* preview=nullptr,int previewWidth=0,const timeline::AttachedMask* maskPreview=nullptr,const RasterColorContext* colors=nullptr,int previewX=0,int previewY=0);
timeline::Pixel tintOnionPixel(timeline::Pixel source,timeline::Pixel tint,double opacity,int distance);
// Preserves the existing direct-pixel path for the editor's admitted single layer.
void compositeOpaqueRgbaRow(timeline::Pixel* output,const timeline::Pixel* source,std::size_t count);
}
