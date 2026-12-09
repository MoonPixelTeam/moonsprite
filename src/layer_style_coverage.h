#pragma once
#include "timeline_model.h"
#include "raster_memory.h"
#include <map>
#include <memory>
#include <sstream>
#include <type_traits>
#include <cstdlib>
namespace moon {
// Exact port of legacy/core/layer-style-coverage.ts. These are coverage
// values, not blurred/approximated artwork. Colors remain in the sampler.
struct StyleCoverage {
 std::vector<double> shadow,glow,outside,inside;
 std::size_t bytes()const{return (shadow.size()+glow.size()+outside.size()+inside.size())*sizeof(double);}
};
struct StyleCoverageAt {double shadow=-1,glow=-1,outside=-1,inside=-1;};
inline StyleCoverageAt styleCoverageAt(const StyleCoverage* c,std::size_t i){
 if(!c)return {};return {c->shadow.empty()?-1:c->shadow[i],c->glow.empty()?-1:c->glow[i],c->outside.empty()?-1:c->outside[i],c->inside.empty()?-1:c->inside[i]};
}
class StyleCoverageScope {
public:
 struct Store {std::map<std::string,std::shared_ptr<const StyleCoverage>> entries;std::size_t bytes=0;};
 inline static thread_local Store* current=nullptr;
 Store* before;
 explicit StyleCoverageScope(Store& store):before(current){current=&store;}
 ~StyleCoverageScope(){current=before;}
};
template<class Read> std::shared_ptr<const StyleCoverage> prepareStyleCoverage(const timeline::Surface& source,int x,int y,int w,int h,const timeline::ColorOverlayStyle& s,const Read& read){
 if(!s.enabled||w<=0||h<=0)return {};
 const auto& stroke=s.stroke;
 const int metric=!stroke.enabled||stroke.smartHue||stroke.followOpacity?0:stroke.kernel==1&&stroke.directions==255?1:stroke.kernel==2&&stroke.directions==24?2:stroke.kernel==3&&stroke.directions==66?3:0;
 const int sr=s.shadow.enabled?s.shadow.blur:0,gr=s.innerGlow.enabled?s.innerGlow.size:0,tr=metric?stroke.size:0,radius=std::max({sr,gr,tr});
 if(!s.shadow.enabled&&!s.innerGlow.enabled&&!metric)return {};
 const int ox=s.shadow.enabled?s.shadow.offsetX:0,oy=s.shadow.enabled?s.shadow.offsetY:0;
 const auto lx=std::int64_t(x)-radius-std::max(0,ox),ty=std::int64_t(y)-radius-std::max(0,oy),ww=std::int64_t(w)+2*radius+std::abs(ox),hh=std::int64_t(h)+2*radius+std::abs(oy);
 if(lx<INT_MIN||ty<INT_MIN||lx+ww>INT_MAX||ty+hh>INT_MAX||ww>INT_MAX||hh>INT_MAX)return {};
 const int left=int(lx),top=int(ty),width=int(ww),height=int(hh);
 const auto count=std::size_t(w)*h,area=std::size_t(width)*height;
 const auto budget=std::min<std::size_t>(128ull*1024*1024,raster_memory::byteLimit()/16);
 if(area>budget/5||count>budget/(4*sizeof(double)))return {};
 std::ostringstream key;key<<source.pixels.identity()<<':'<<source.pixels.revision()<<':'<<source.offsetX<<':'<<source.offsetY<<':'<<source.width<<':'<<source.height<<':'<<x<<':'<<y<<':'<<w<<':'<<h<<':'<<s.shadow.enabled<<':'<<sr<<':'<<ox<<':'<<oy<<':'<<s.innerGlow.enabled<<':'<<gr<<':'<<metric<<':'<<tr<<':'<<stroke.position;
 auto* store=StyleCoverageScope::current;
 if(store){auto found=store->entries.find(key.str());if(found!=store->entries.end())return found->second;}
 auto out=std::make_shared<StyleCoverage>();
 if(s.shadow.enabled)out->shadow.resize(count);
 if(s.innerGlow.enabled)out->glow.resize(count);
 if(metric&&stroke.position!=0)out->outside.resize(count);
 if(metric&&stroke.position!=1)out->inside.resize(count);
 std::vector<unsigned char> alpha(area),rowMax,rowMin,colMax,colMin;
 std::size_t transparent=0,opaque=0;
 for(int py=0;py<height;++py)for(int px=0;px<width;++px){const auto a=read(left+px,top+py)>>24;alpha[std::size_t(py)*width+px]=a;transparent+=a==0;opaque+=a==255;}
 const bool extremaReference=std::getenv("MOONSPRITE_STYLE_EXTREMA_REFERENCE")!=nullptr;
 const bool saturationReference=std::getenv("MOONSPRITE_STYLE_SATURATION_REFERENCE")!=nullptr;
 const bool skipMax=!saturationReference&&opaque>area/2,skipMin=!saturationReference&&transparent>area/2;
 const bool needsMax=extremaReference||sr>0||(metric==1&&!out->outside.empty());
 const bool needsMin=extremaReference||gr>0||(metric==1&&!out->inside.empty());
 if(needsMax)rowMax=colMax=alpha;
 if(needsMin)rowMin=colMin=alpha;
 auto index=[&](int px,int py){return std::size_t(py-top)*width+std::size_t(px-left);};
 if(!out->shadow.empty())for(int py=0;py<h;++py)for(int px=0;px<w;++px)out->shadow[std::size_t(py)*w+px]=alpha[index(x+px-ox,y+py-oy)]/255.;
 for(int distance=1;distance<=radius;++distance){
  if(distance<=sr||distance<=gr||(metric==1&&distance<=tr)){
   // Specialize outside the pixel loop. A shadow/outer stroke only needs
   // maxima; inner glow/inner stroke only needs minima. Mixed effects keep both.
   auto update=[&](auto maxima,auto minima,auto skip){for(int py=0;py<height;++py)for(int px=0;px<width;++px){const auto i=std::size_t(py)*width+px;
    // Mixed extrema keep their original vector-friendly loop. Checking four
    // arrays costs more there; specialize only data-rich single-sided runs.
    if constexpr(decltype(skip)::value&&decltype(maxima)::value){if(rowMax[i]==255&&colMax[i]==255)continue;}
    if constexpr(decltype(skip)::value&&decltype(minima)::value){if(rowMin[i]==0&&colMin[i]==0)continue;}
    const unsigned char west=px>=distance?alpha[i-distance]:0,east=px+distance<width?alpha[i+distance]:0,north=py>=distance?alpha[i-std::size_t(distance)*width]:0,south=py+distance<height?alpha[i+std::size_t(distance)*width]:0;
    if constexpr(decltype(maxima)::value){rowMax[i]=std::max({rowMax[i],west,east});colMax[i]=std::max({colMax[i],north,south});}
    if constexpr(decltype(minima)::value){rowMin[i]=std::min({rowMin[i],west,east});colMin[i]=std::min({colMin[i],north,south});}
   }};
   const bool high=extremaReference||distance<=sr||(metric==1&&!out->outside.empty()&&distance<=tr),low=extremaReference||distance<=gr||(metric==1&&!out->inside.empty()&&distance<=tr);
   if(high&&low)update(std::true_type{},std::true_type{},std::false_type{});
   else if(high){if(skipMax)update(std::true_type{},std::false_type{},std::true_type{});else update(std::true_type{},std::false_type{},std::false_type{});}
   else if(low){if(skipMin)update(std::false_type{},std::true_type{},std::true_type{});else update(std::false_type{},std::true_type{},std::false_type{});}
  }
  auto maximum=[&](std::size_t i){return std::max({rowMax[i-std::size_t(distance)*width],rowMax[i+std::size_t(distance)*width],colMax[i-distance],colMax[i+distance]});};
  auto minimum=[&](std::size_t i){return std::min({rowMin[i-std::size_t(distance)*width],rowMin[i+std::size_t(distance)*width],colMin[i-distance],colMin[i+distance]});};
  for(int py=0;py<h;++py)for(int px=0;px<w;++px){const auto at=std::size_t(py)*w+px,i=index(x+px,y+py);
   if(!out->shadow.empty()&&distance<=sr)out->shadow[at]=std::max(out->shadow[at],(maximum(index(x+px-ox,y+py-oy))/255.)*(1-double(distance)/(sr+1)));
   if(!out->glow.empty()&&distance<=gr&&out->glow[at]==0){const double transparent=1-minimum(i)/255.;if(transparent>0)out->glow[at]=transparent*(gr-distance+1)/gr;}
   if(metric&&distance<=tr){unsigned high=0,low=255;if(metric==1){if(!out->outside.empty())high=maximum(i);if(!out->inside.empty())low=minimum(i);}else{const auto step=metric==2?std::size_t(distance):std::size_t(distance)*width;high=std::max(alpha[i-step],alpha[i+step]);low=std::min(alpha[i-step],alpha[i+step]);}if(!out->outside.empty()&&high)out->outside[at]=1;if(!out->inside.empty()&&!low)out->inside[at]=1;}
  }
 }
 if(store){const auto cost=out->bytes();while(store->bytes+cost>budget&&!store->entries.empty()){store->bytes-=store->entries.begin()->second->bytes();store->entries.erase(store->entries.begin());}store->bytes+=cost;store->entries.emplace(key.str(),out);}
 return out;
}
}
