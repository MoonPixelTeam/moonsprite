#include "raster_memory.h"
#include "animation_crossfade.h"
#include "layer_compositor.h"
#include "raster_geometry.h"
#include "raster_color_context.h"
#include "image_import_limits.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <unordered_set>
namespace moon {namespace {
bool validCurve(const std::array<double,4>& c){return std::all_of(c.begin(),c.end(),[](double v){return std::isfinite(v)&&v>=0&&v<=1;});}
const timeline::Cel* slot(const timeline::Timeline& t,const std::string& layer,const std::string& frame){return t.findCel(layer,frame);}
timeline::Resolution resolved(const timeline::Timeline& t,const timeline::Cel* c){if(!c)return {};const auto r=t.resolveSurface(c->id);if(r.issue!=timeline::LinkIssue::None)throw std::invalid_argument("Invalid tween Cel link");return r;}
std::optional<TweenRegion> contentBounds(const timeline::Surface* s,const RasterColorContext* context=nullptr){const RasterColorContext empty;const auto& colors=context?*context:empty;if(!s)return {};raster::validate(*s);raster::coordinate(std::int64_t(s->offsetX)+s->width);raster::coordinate(std::int64_t(s->offsetY)+s->height);int left=s->width,top=s->height,right=-1,bottom=-1;for(int y=0;y<s->height;++y)for(int x=0;x<s->width;++x)if(colors.visible(s->format,s->pixels[std::size_t(y)*s->width+x])){left=std::min(left,x);right=std::max(right,x);top=std::min(top,y);bottom=std::max(bottom,y);}if(right<left)return {};return TweenRegion{raster::coordinate(std::int64_t(s->offsetX)+left),raster::coordinate(std::int64_t(s->offsetY)+top),right-left+1,bottom-top+1};}
TweenRegion unite(std::optional<TweenRegion> a,std::optional<TweenRegion> b){if(!a)return b.value_or(TweenRegion{});if(!b)return *a;const int x=std::min(a->x,b->x),y=std::min(a->y,b->y);return {x,y,raster::coordinate(std::max(std::int64_t(a->x)+a->width,std::int64_t(b->x)+b->width)-x),raster::coordinate(std::max(std::int64_t(a->y)+a->height,std::int64_t(b->y)+b->height)-y)};}
timeline::Pixel read(const timeline::Surface* s,int x,int y){if(!s)return 0;const auto sx=std::int64_t(x)-s->offsetX,sy=std::int64_t(y)-s->offsetY;if(sx<0||sy<0||sx>=s->width||sy>=s->height)return 0;return s->pixels[std::size_t(sy)*s->width+std::size_t(sx)];}
unsigned byte(double n){return static_cast<unsigned>(std::clamp(std::floor(n+.5),0.,255.));}
std::size_t canvasPixels(int width,int height){validateImportedImageDimensions(width,height);return std::size_t(width)*height;}
}
void validateCrossfadeTweenOptions(const CrossfadeTweenOptions& o){if(o.frameCount<1||o.frameCount>120||o.duration<1||o.duration>60000||static_cast<unsigned>(o.layerScope)>2||static_cast<unsigned>(o.easing)>4||static_cast<unsigned>(o.betweenMode)>1||(o.easing==TweenEasing::Custom&&!validCurve(o.curve)))throw std::invalid_argument("Invalid crossfade tween options");}
double tweenProgress(double progress,TweenEasing easing,const std::array<double,4>& curve){const auto t=std::clamp(progress,0.,1.);if(t==0||t==1)return t;if(easing==TweenEasing::EaseIn)return t*t;if(easing==TweenEasing::EaseOut)return 1-(1-t)*(1-t);if(easing==TweenEasing::EaseInOut)return t*t*(3-2*t);if(easing!=TweenEasing::Custom)return t;const auto c=validCurve(curve)?curve:std::array<double,4>{.42,0,.58,1};auto cubic=[](double u,double a,double b){return 3*((1-u)*(1-u))*u*a+3*(1-u)*u*u*b+u*u*u;};double low=0,high=1;for(int i=0;i<32;++i){const auto mid=(low+high)/2;if(cubic(mid,c[0],c[2])<t)low=mid;else high=mid;}return cubic((low+high)/2,c[1],c[3]);}
CrossfadeSurfaceResult crossfadeTweenSurface(const timeline::Surface* start,const timeline::Surface* end,TweenRegion r,double progress,double startOpacity,double endOpacity,std::size_t maxPixels,std::optional<timeline::RasterFormat> format){if(r.width<1||r.height<1||r.width>16384||r.height>16384||std::uint64_t(r.width)*r.height>std::min<std::size_t>(maxPixels,16*1024*1024))throw std::length_error("Crossfade tween exceeds pixel budget");raster::coordinate(std::int64_t(r.x)+r.width);raster::coordinate(std::int64_t(r.y)+r.height);if(!std::isfinite(progress)||progress<0||progress>1||!std::isfinite(startOpacity)||!std::isfinite(endOpacity)||startOpacity<0||startOpacity>1||endOpacity<0||endOpacity>1)throw std::invalid_argument("Invalid crossfade opacity");CrossfadeSurfaceResult out;auto& s=out.surface;s.format=format.value_or(start?start->format:end?end->format:timeline::RasterFormat::Rgba);s.width=r.width;s.height=r.height;s.offsetX=r.x;s.offsetY=r.y;s.pixels.resize(std::size_t(r.width)*r.height);out.opacity=startOpacity*(1-progress)+endOpacity*progress;const auto amount=out.opacity>0?endOpacity*progress/out.opacity:progress;for(int y=0;y<r.height;++y)for(int x=0;x<r.width;++x){const auto a=read(start,r.x+x,r.y+y),b=read(end,r.x+x,r.y+y);if(s.format==timeline::RasterFormat::Indexed){
 // Legacy animation-crossfade.ts: phase is anchored in world coordinates;
 // choose raw IDs without palette lookup or alpha interpretation.
 static constexpr int dither[]={0,8,2,10,12,4,14,6,3,11,1,9,15,7,13,5};
 const auto phase=(static_cast<unsigned>(r.y+y)&3)*4+(static_cast<unsigned>(r.x+x)&3);
 s.pixels[std::size_t(y)*r.width+x]=amount>(dither[phase]+.5)/16?b:a;continue;
 }const double aa=(a>>24)*(1-amount),ab=(b>>24)*amount,alpha=aa+ab;if(alpha<=0)continue;timeline::Pixel value=byte(alpha)<<24;for(int shift:{0,8,16})value|=byte((((a>>shift)&255)*aa+((b>>shift)&255)*ab)/alpha)<<shift;s.pixels[std::size_t(y)*r.width+x]=value;}return out;}
CrossfadeTweenSource prepareCrossfadeTweenSource(const timeline::Timeline& t,const std::string& startFrame,const std::string& activeLayer,TweenLayerScope scope,const std::vector<std::string>& selectedLayers,TweenBetweenMode mode,const RasterColorContext* colors){
 if(!t.hasFrame(startFrame)||!t.hasLayer(activeLayer)||static_cast<unsigned>(scope)>2||static_cast<unsigned>(mode)>1)throw std::invalid_argument("Invalid tween source");
 const auto n=t.frameIndex(startFrame);if(n+1>=t.state().frames.size())throw std::invalid_argument("Tween needs a next frame");CrossfadeTweenSource out;out.startFrameId=startFrame;out.endFrameId=t.state().frames[n+1].id;std::size_t shapeBytes=0;
 const std::unordered_set<std::string> selected(selectedLayers.begin(),selectedLayers.end());
 for(const auto& l:t.state().layers){if(!l.kind.empty()||l.background||timeline::isLayerEffectivelyLocked(t.state(),l)||(scope==TweenLayerScope::Current&&l.id!=activeLayer)||(scope==TweenLayerScope::Selected&&!selected.count(l.id)))continue;
 const auto a=resolved(t,slot(t,l.id,out.startFrameId)),b=resolved(t,slot(t,l.id,out.endFrameId));const auto opacity=[&](const timeline::Resolution& r){return r.source?r.source->opacity.value_or(l.opacity):l.opacity;};
 const auto ab=contentBounds(a.surface,colors),bb=contentBounds(b.surface,colors);CrossfadeTweenLayerSource part;part.layerId=l.id;part.bounds=unite(ab,bb);part.startOpacity=opacity(a);part.endOpacity=opacity(b);
 if(mode==TweenBetweenMode::Morph){if(a.surface&&b.surface&&ab&&bb){part.morph=prepareMorphTween(*a.surface,*b.surface,colors);shapeBytes+=part.morph->byteLength();if(shapeBytes>raster_memory::pixelLimit())throw std::length_error("Morph tween exceeds prepared source budget");}else if(scope==TweenLayerScope::Current)throw std::invalid_argument("Morph tween requires content at both endpoints");}
 out.layerIds.push_back(l.id);out.layers.push_back(std::move(part));
 }if(out.layers.empty())throw std::invalid_argument("Tween has no unlocked raster layers");return out;
}
std::size_t crossfadeTweenAllocationBytes(const timeline::Timeline& t,int width,int height,const CrossfadeTweenOptions& o){validateCrossfadeTweenOptions(o);const auto pixels=canvasPixels(width,height);const auto bytes=std::uint64_t(pixels)*4*t.state().layers.size()*o.frameCount;if(bytes>128*1024*1024)throw std::length_error("Crossfade tween exceeds native dense allocation budget");return std::size_t(bytes);}

CrossfadeTweenFrame prepareCrossfadeTweenFrame(const timeline::Timeline& t,int width,int height,const CrossfadeTweenSource& source,const CrossfadeTweenOptions& o,int step,std::size_t* sharedRemaining,std::size_t maxPixels,const RasterColorContext* colors,const std::function<timeline::Pixel(timeline::Pixel)>& indexedColor){
 validateCrossfadeTweenOptions(o);const auto pixels=canvasPixels(width,height);if(step<0||step>o.frameCount+1||!t.hasFrame(source.startFrameId)||!t.hasFrame(source.endFrameId))throw std::invalid_argument("Invalid tween preview step");
 std::size_t localRemaining=128*1024*1024;auto& remaining=sharedRemaining?*sharedRemaining:localRemaining;auto consume=[&](std::size_t bytes){if(bytes>remaining)throw std::length_error("Tween exceeds allocation budget");remaining-=bytes;};auto fullCanvas=[&](const timeline::Surface* s){return s&&s->width==width&&s->height==height&&s->offsetX==0&&s->offsetY==0;};
 CrossfadeTweenFrame out;out.cels.reserve(t.state().layers.size());const double progress=tweenProgress(double(step)/(o.frameCount+1),o.easing,o.curve);
 for(const auto& l:t.state().layers){const auto* original=slot(t,l.id,source.startFrameId);const auto a=resolved(t,original),b=resolved(t,slot(t,l.id,source.endFrameId));timeline::Cel c;if(a.source){c=*a.source;c.id.clear();c.frameId.clear();c.linkedCelId.reset();c.runtimeSharedCelId.reset();}c.opacity=a.source?a.source->opacity:std::nullopt;c.zIndex=a.source?a.source->zIndex:0;c.layerId=l.id;const auto selected=std::find_if(source.layers.begin(),source.layers.end(),[&](const auto& p){return p.layerId==l.id;});
  if(selected!=source.layers.end()){
   CrossfadeSurfaceResult generated;const auto limit=std::min(maxPixels,remaining/sizeof(timeline::Pixel));
   if(selected->morph){if(!a.surface||!b.surface)throw std::invalid_argument("Invalid prepared morph endpoints");generated.surface=morphTweenSurface(*selected->morph,*a.surface,*b.surface,progress,limit,indexedColor);generated.opacity=selected->startOpacity*(1-progress)+selected->endOpacity*progress;}
   else generated=crossfadeTweenSurface(a.surface,b.surface,selected->bounds,progress,selected->startOpacity,selected->endOpacity,limit,colors&&colors->indexed()?std::optional<timeline::RasterFormat>{timeline::RasterFormat::Indexed}:std::nullopt);
   const auto generatedBytes=generated.surface.pixels.size()*sizeof(timeline::Pixel);consume(generatedBytes);const auto& s=generated.surface;
   const bool dense=!o.autoCropCanvas&&fullCanvas(a.surface)&&fullCanvas(b.surface)&&s.offsetX>=0&&s.offsetY>=0&&std::int64_t(s.offsetX)+s.width<=width&&std::int64_t(s.offsetY)+s.height<=height;
   if(dense){consume(pixels*sizeof(timeline::Pixel));timeline::Surface result;result.format=s.format;result.width=width;result.height=height;result.pixels.resize(pixels);for(int y=0;y<s.height;++y)std::copy_n(s.pixels.begin()+std::size_t(y)*s.width,s.width,result.pixels.begin()+std::size_t(y+s.offsetY)*width+s.offsetX);c.surface=std::move(result);remaining+=generatedBytes;}
   else c.surface=std::move(generated.surface);
   c.opacity=generated.opacity;c.zIndex=original?original->zIndex:0;
  }else if(a.surface){raster::validate(*a.surface);consume(a.surface->pixels.size()*sizeof(timeline::Pixel));c.surface=*a.surface;}
  else if(!a.source)continue;
  out.cels.push_back(std::move(c));
 }
 // Legacy animation-tween.ts maskOutput and animation-tween-masks.ts:
 // interpolate coverage in the moving owner's space; absent masks are neutral.
 std::vector<std::pair<std::string,bool>> owners;for(const auto& layer:t.state().layers)owners.push_back({layer.id,false});for(const auto& group:t.state().groups)owners.push_back({group.id,true});
 for(const auto& owner:owners){std::vector<std::string> children;if(!owner.second)children.push_back(owner.first);else for(const auto& layer:t.state().layers){auto parent=layer.groupId;std::unordered_set<std::string> seen;while(parent&&seen.insert(*parent).second){if(*parent==owner.first){children.push_back(layer.id);break;}const auto group=std::find_if(t.state().groups.begin(),t.state().groups.end(),[&](const auto& g){return g.id==*parent;});parent=group==t.state().groups.end()?std::nullopt:group->parentGroupId;}}
 const auto* start=timeline::resolvedMask(t.state(),owner.first,source.startFrameId);const auto* end=timeline::resolvedMask(t.state(),owner.first,source.endFrameId);const bool selected=!children.empty()&&std::all_of(children.begin(),children.end(),[&](const auto& id){return std::find(source.layerIds.begin(),source.layerIds.end(),id)!=source.layerIds.end();});if(!start&&(!selected||!end))continue;const auto* original=start?start:end;timeline::MaskSlot slot;slot.ownerId=owner.first;slot.group=owner.second;slot.mask=*original;slot.mask.id.clear();slot.mask.linkedMaskId.clear();
  if(selected&&!original->locked&&(!end||!end->locked)){
   auto ownerBounds=[&](const std::string& frame){std::optional<TweenRegion> result;for(const auto& id:children){auto bounds=contentBounds(resolved(t,t.findCel(id,frame)).surface,colors);if(bounds)result=unite(result,bounds);}return result.value_or(TweenRegion{});};
   const auto a=ownerBounds(source.startFrameId);const bool moving=std::any_of(source.layers.begin(),source.layers.end(),[&](const auto& part){return part.morph&&std::find(children.begin(),children.end(),part.layerId)!=children.end();});const auto b=moving?ownerBounds(source.endFrameId):a;
   auto lerp=[&](double x,double y){return x+(y-x)*progress;};const double tx=std::floor(lerp(a.x,b.x)+.5),ty=std::floor(lerp(a.y,b.y)+.5),tw=std::max(1.,std::floor(lerp(a.width,b.width)+.5)),th=std::max(1.,std::floor(lerp(a.height,b.height)+.5));
   double left=0,top=0,right=0,bottom=0;bool first=true;
   auto include=[&](const timeline::AttachedMask* mask,TweenRegion owner){if(!mask)return;const auto& m=mask->surface;const double x=mask->moveWithOwner?tx+(m.offsetX-owner.x)*tw/owner.width:m.offsetX,y=mask->moveWithOwner?ty+(m.offsetY-owner.y)*th/owner.height:m.offsetY,w=mask->moveWithOwner?m.width*tw/owner.width:m.width,h=mask->moveWithOwner?m.height*th/owner.height:m.height;if(first){left=x;top=y;right=x+w;bottom=y+h;first=false;}else{left=std::min(left,x);top=std::min(top,y);right=std::max(right,x+w);bottom=std::max(bottom,y+h);}};include(start,a);include(end,b);
   const auto lx=std::floor(left),ly=std::floor(top),rw=std::max(1.,std::ceil(right)-lx),rh=std::max(1.,std::ceil(bottom)-ly);if(!std::isfinite(lx)||!std::isfinite(ly)||lx<std::numeric_limits<int>::min()||ly<std::numeric_limits<int>::min()||lx+rw>std::numeric_limits<int>::max()||ly+rh>std::numeric_limits<int>::max()||rw>16384||rh>16384||rw*rh>std::min<std::size_t>(maxPixels,16*1024*1024))throw std::length_error("Tween mask exceeds pixel budget");
   timeline::Surface output;output.offsetX=int(lx);output.offsetY=int(ly);output.width=int(rw);output.height=int(rh);consume(std::size_t(output.width)*output.height*sizeof(timeline::Pixel));output.pixels.resize(std::size_t(output.width)*output.height);
   auto coverage=[&](const timeline::AttachedMask* mask,TweenRegion owner,double x,double y){if(!mask||!mask->visible)return 255u;const auto& m=mask->surface;const double sx=std::floor((mask->moveWithOwner?owner.x+(x-tx)*owner.width/tw:x)-m.offsetX),sy=std::floor((mask->moveWithOwner?owner.y+(y-ty)*owner.height/th:y)-m.offsetY);if(sx<0||sy<0||sx>=m.width||sy>=m.height)return 255u;return timeline::maskCoverage(m.pixels[std::size_t(sy)*m.width+std::size_t(sx)]);};
   for(int y=0;y<output.height;++y)for(int x=0;x<output.width;++x){const auto value=timeline::Pixel(std::floor(lerp(coverage(start,a,output.offsetX+x+.5,output.offsetY+y+.5),coverage(end,b,output.offsetX+x+.5,output.offsetY+y+.5))+.5));output.pixels[std::size_t(y)*output.width+x]=0xff000000u|value|(value<<8)|(value<<16);}
   slot.mask.surface=std::move(output);slot.mask.visible=true;
  }else consume(slot.mask.surface.pixels.size()*sizeof(timeline::Pixel));out.masks.push_back(std::move(slot));
 }
 return out;
}
TweenRegion styledTweenBounds(const timeline::Timeline& t,const std::string& layerId,TweenRegion bounds){
 CompositeRegion region{bounds.x,bounds.y,bounds.width,bounds.height};const auto layer=std::find_if(t.state().layers.begin(),t.state().layers.end(),[&](const auto& l){return l.id==layerId;});if(layer!=t.state().layers.end()){
  region=layerStyleOutputBounds(region,layer->layerStyles);auto parent=layer->groupId;std::unordered_set<std::string> visited;
  while(parent&&visited.insert(*parent).second){const auto group=std::find_if(t.state().groups.begin(),t.state().groups.end(),[&](const auto& g){return g.id==*parent;});if(group==t.state().groups.end())break;region=layerStyleOutputBounds(region,group->layerStyles);parent=group->parentGroupId;}
 }return {region.x,region.y,region.width,region.height};
}
TweenRegion crossfadeTweenPreviewBounds(const timeline::Timeline& t,const CrossfadeTweenSource& source,const RasterColorContext* colors){
 std::optional<TweenRegion> out;auto include=[&](std::optional<TweenRegion> b){if(b)out=out?std::optional<TweenRegion>{unite(out,b)}:b;};
 for(const auto& layer:t.state().layers)if(timeline::isLayerEffectivelyVisible(t.state(),layer))for(const auto& frame:{source.startFrameId,source.endFrameId}){auto content=contentBounds(resolved(t,slot(t,layer.id,frame)).surface,colors);if(content)include(styledTweenBounds(t,layer.id,*content));}
 for(const auto& part:source.layers)include(styledTweenBounds(t,part.layerId,part.bounds));return out.value_or(TweenRegion{});
}
std::vector<timeline::Pixel> compositeCrossfadeTweenPreview(const timeline::Timeline& t,int width,int height,const CrossfadeTweenSource& source,const CrossfadeTweenOptions& o,int step,std::optional<TweenRegion> region,const RasterColorContext* colors,const std::function<timeline::Pixel(timeline::Pixel)>& indexedColor){
 const auto r=region.value_or(TweenRegion{0,0,width,height});if(r.width<1||r.height<1||std::uint64_t(r.width)*r.height>1024*1024)throw std::length_error("Tween preview exceeds pixel budget");raster::coordinate(std::int64_t(r.x)+r.width);raster::coordinate(std::int64_t(r.y)+r.height);validateCrossfadeTweenOptions(o);if(step<0||step>o.frameCount+1||!t.hasFrame(source.startFrameId)||!t.hasFrame(source.endFrameId))throw std::invalid_argument("Invalid tween preview step");
 if(step==0||step==o.frameCount+1)return compositeNormalRegion(t,step==0?source.startFrameId:source.endFrameId,{r.x,r.y,r.width,r.height},{},nullptr,0,0,0,false,{}, {},nullptr,nullptr,colors);
 std::size_t remaining=raster_memory::pixelLimit();auto frame=prepareCrossfadeTweenFrame(t,width,height,source,o,step,&remaining,1024*1024,colors,indexedColor);timeline::State state;state.layers=t.state().layers;state.groups=t.state().groups;state.tilesets=t.state().tilesets;state.canvasWidth=t.state().canvasWidth;state.canvasHeight=t.state().canvasHeight;state.frames={{source.startFrameId,o.duration}};for(std::size_t i=0;i<frame.cels.size();++i){auto& c=frame.cels[i];c.id="crossfade-preview-"+std::to_string(i);c.frameId=source.startFrameId;}for(std::size_t i=0;i<frame.masks.size();++i){frame.masks[i].frameId=source.startFrameId;frame.masks[i].mask.id="crossfade-preview-mask-"+std::to_string(i);}state.masks=std::move(frame.masks);state.cels=std::move(frame.cels);return compositeNormalRegion(timeline::Timeline(std::move(state)),source.startFrameId,{r.x,r.y,r.width,r.height},{},nullptr,0,0,0,false,{}, {},nullptr,nullptr,colors);
}
}
