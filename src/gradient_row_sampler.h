#pragma once
#include "gradient_model.h"
#include <cstdlib>
#include <cstring>
#include <array>
#include <future>
#include <thread>
#if defined(_M_X64) || defined(__SSE2__)
#include <emmintrin.h>
#endif
namespace moon {
// Legacy gradientAmount with immutable gesture geometry compiled once.
// Keep each pixel's original arithmetic order; dithering uses the existing
// residue-run sampler so quantization boundaries are unchanged.
class PreparedGradientSampler {
 const GradientSpec& spec_;GradientSampler colors_;GradientGeometry geometry_;
 double dx_,dy_,length_,c_,s_;bool reference_,batchLinear_;
public:
 explicit PreparedGradientSampler(const GradientSpec& spec):spec_(spec),colors_(spec),geometry_(resolveGradientGeometry(spec)),dx_(spec.end.x-spec.start.x),dy_(spec.end.y-spec.start.y),length_(dx_*dx_+dy_*dy_),c_(std::cos(spec.angle*3.141592653589793/180)),s_(std::sin(spec.angle*3.141592653589793/180)),reference_(std::getenv("MOONSPRITE_TOOL_REFERENCE")!=nullptr),batchLinear_(!std::getenv("MOONSPRITE_INTERACTION_V2_REFERENCE")){}
 void row(int y,int left,int right,std::uint32_t* out)const{
  if(reference_||(!spec_.radial&&spec_.dither)){colors_.row(y,left,right,out);return;}
#if defined(_M_X64) || defined(__SSE2__)
  // Two pixels in parallel, retaining double precision and the scalar
  // multiply/add/divide order. No reciprocal approximation or FMA is used.
  if(!spec_.radial&&!spec_.dither&&spec_.stops.size()<2&&std::isfinite(length_)&&std::isfinite((y-spec_.start.y)*dy_)&&batchLinear_){
   auto a=spec_.first,b=spec_.last;if(!(a>>24)&&(b>>24))a=(a&0xff000000)|(b&0xffffff);if((a>>24)&&!(b>>24))b=(b&0xff000000)|(a&0xffffff);
   const auto start=_mm_set1_pd(spec_.start.x),dx=_mm_set1_pd(dx_),dy=_mm_set1_pd((y-spec_.start.y)*dy_),length=_mm_set1_pd(length_),zero=_mm_setzero_pd(),one=_mm_set1_pd(1.),half=_mm_set1_pd(.5);
   int x=left;for(;x+1<right;x+=2){const auto coordinates=_mm_set_pd(double(x)+1.,double(x));const auto t=length_?_mm_min_pd(one,_mm_max_pd(zero,_mm_div_pd(_mm_add_pd(_mm_mul_pd(_mm_sub_pd(coordinates,start),dx),dy),length))):zero;auto pixels=_mm_setzero_si128();
    for(int shift:{0,8,16,24}){const auto first=_mm_set1_pd((a>>shift)&255),delta=_mm_set1_pd(double((b>>shift)&255)-double((a>>shift)&255));auto channel=_mm_cvttpd_epi32(_mm_add_pd(_mm_add_pd(first,_mm_mul_pd(delta,t)),half));channel=_mm_sll_epi32(channel,_mm_cvtsi32_si128(shift));pixels=_mm_or_si128(pixels,channel);}
    const auto packed=_mm_cvtsi128_si64(pixels);std::memcpy(out+(x-left),&packed,sizeof(packed));
   }
   if(x<right)out[x-left]=colors_.forAmount(length_?std::clamp(((x-spec_.start.x)*dx_+(y-spec_.start.y)*dy_)/length_,0.,1.):0.,x,y);
   return;
  }
#endif
  for(int x=left;x<right;++x){double amount;
   if(spec_.radial){
    if(!geometry_.radiusX&&!geometry_.radiusY)amount=0;
    else{const double dx=x-geometry_.center.x,dy=y-geometry_.center.y,a=std::abs(c_*dx+s_*dy),b=std::abs(-s_*dx+c_*dy);amount=std::clamp(std::hypot(geometry_.radiusX?a/geometry_.radiusX:a==0?0:INFINITY,geometry_.radiusY?b/geometry_.radiusY:b==0?0:INFINITY),0.0,1.0);}
   }else amount=length_?std::clamp(((x-spec_.start.x)*dx_+(y-spec_.start.y)*dy_)/length_,0.0,1.0):0;
   out[x-left]=colors_.forAmount(amount,x,y);
  }
 }
};
// Exact opacity-100 source-over shortcuts for the dominant fully opaque /
// fully transparent destinations. With an opaque destination the denominator
// is 255, so integer rounding has no half-way ties and matches the legacy
// double/lround operation. Partial-alpha destinations retain that operation.
inline std::uint32_t gradientPreviewOver(std::uint32_t base,std::uint32_t source){
 const auto alpha=source>>24;if(!alpha)return 0;if(alpha==255||(base>>24)==0)return source;
 if((base>>24)!=255)return brushComposite(base,source,100);
 std::uint32_t out=0xff000000;for(int shift:{0,8,16})out|=((((source>>shift)&255)*alpha+((base>>shift)&255)*(255-alpha)+127)/255)<<shift;return out;
}
inline void gradientPreviewRow(std::uint32_t* out,const std::uint32_t* base,const std::uint32_t* source,std::size_t count,bool vectorized=!std::getenv("MOONSPRITE_INTERACTION_V2_REFERENCE")){
 std::size_t i=0;
#if defined(_M_X64) || defined(__SSE2__)
 if(vectorized){
  const auto zero=_mm_setzero_si128(),full=_mm_set1_epi16(255),round=_mm_set1_epi16(127),one=_mm_set1_epi16(1),opaque=_mm_set1_epi32(int(0xff000000u));
  for(;i+1<count;i+=2){
   if((base[i]>>24)==255&&(base[i+1]>>24)==255){
    std::uint64_t a,b;std::memcpy(&a,source+i,8);std::memcpy(&b,base+i,8);const auto src=_mm_unpacklo_epi8(_mm_cvtsi64_si128(a),zero),dst=_mm_unpacklo_epi8(_mm_cvtsi64_si128(b),zero);
    const auto alpha=_mm_shufflehi_epi16(_mm_shufflelo_epi16(src,_MM_SHUFFLE(3,3,3,3)),_MM_SHUFFLE(3,3,3,3));
    auto sum=_mm_add_epi16(_mm_add_epi16(_mm_mullo_epi16(src,alpha),_mm_mullo_epi16(dst,_mm_sub_epi16(full,alpha))),round);
    sum=_mm_srli_epi16(_mm_add_epi16(_mm_add_epi16(sum,one),_mm_srli_epi16(sum,8)),8);
    const auto packed=_mm_cvtsi128_si64(_mm_or_si128(_mm_packus_epi16(sum,zero),opaque));std::memcpy(out+i,&packed,8);
   }else for(std::size_t n=i;n<i+2;++n)out[n]=(source[n]>>24)?gradientPreviewOver(base[n],source[n]):base[n];
  }
 }
#endif
 for(;i<count;++i)out[i]=(source[i]>>24)?gradientPreviewOver(base[i],source[i]):base[i];
}
// The source and both masks are immutable during a gradient gesture. Only
// selected runs can differ from baseline; holes need neither sampling nor paint.
template<class Paint>
void visitGradientRunsRange(const SelectionMask& region,const std::optional<SelectionMask>& selection,int firstRow,int lastRow,Paint paint){
 const int left=selection?std::max(region.x,selection->x):region.x,top=std::max(firstRow,selection?std::max(region.y,selection->y):region.y);
 const int right=selection?std::min(region.x+region.width,selection->x+selection->width):region.x+region.width,bottom=std::min(lastRow,selection?std::min(region.y+region.height,selection->y+selection->height):region.y+region.height);
 if(right<=left||bottom<=top)return;
 for(int y=top;y<bottom;++y){
  const auto* a=region.mask.empty()?nullptr:region.mask.data()+std::size_t(y-region.y)*region.width;
  const auto* b=selection&&!selection->mask.empty()?selection->mask.data()+std::size_t(y-selection->y)*selection->width:nullptr;
  if(!a&&!b){paint(y,left,right);continue;}
  auto selected=[&](int x){return (!a||a[x-region.x]==1)&&(!b||b[x-selection->x]==1);};
  int x=left;while(x<right){while(x<right&&!selected(x))++x;const int start=x;while(x<right&&selected(x))++x;if(x>start)paint(y,start,x);}
 }
}
template<class Paint>
void visitGradientRuns(const SelectionMask& region,const std::optional<SelectionMask>& selection,Paint paint){visitGradientRunsRange(region,selection,region.y,region.y+region.height,paint);}

// Pure disjoint row writes. No document, history, palette cache or UI object is
// accessed by workers; all jobs finish before the preview revision is published.
inline void paintGradientRgbaPreview(const GradientSpec& spec,const SelectionMask& region,const std::optional<SelectionMask>& selection,const std::uint32_t* baseline,std::uint32_t* output,int width){
 const int top=selection?std::max(region.y,selection->y):region.y,bottom=selection?std::min(region.y+region.height,selection->y+selection->height):region.y+region.height;
 const int left=selection?std::max(region.x,selection->x):region.x,right=selection?std::min(region.x+region.width,selection->x+selection->width):region.x+region.width;
 if(bottom<=top||right<=left)return;
 const auto area=std::uint64_t(right-left)*std::uint64_t(bottom-top);
 const unsigned count=area>=1024*1024&&!std::getenv("MOONSPRITE_INTERACTION_V3_REFERENCE")?std::max(1u,std::min({4u,std::thread::hardware_concurrency(),unsigned(bottom-top)})):1u;
 std::vector<std::vector<std::uint32_t>> rows(count);std::vector<PreparedGradientSampler> samplers;samplers.reserve(count);
 for(unsigned i=0;i<count;++i){rows[i].resize(std::size_t(right-left));samplers.emplace_back(spec);}
 const bool vectorized=!std::getenv("MOONSPRITE_INTERACTION_V2_REFERENCE");
 auto run=[&](unsigned lane,int begin,int end){visitGradientRunsRange(region,selection,begin,end,[&](int y,int x1,int x2){samplers[lane].row(y,x1,x2,rows[lane].data());const auto offset=std::size_t(y)*width+x1;gradientPreviewRow(output+offset,baseline+offset,rows[lane].data(),x2-x1,vectorized);});};
 std::array<std::future<void>,3> jobs;unsigned launched=0;int cursor=top;
 for(unsigned lane=0;lane+1<count;++lane){const int end=top+int(std::int64_t(bottom-top)*(lane+1)/count);try{jobs[launched]=std::async(std::launch::async,run,lane,cursor,end);}catch(...){break;}++launched;cursor=end;}
 run(launched,cursor,bottom);for(unsigned i=0;i<launched;++i)jobs[i].get();
}

}
