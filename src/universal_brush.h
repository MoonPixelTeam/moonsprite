#pragma once
#include "selection_tools.h"
#include "outline_samples.h"
#include <unordered_map>
#include <unordered_set>
#include <stdexcept>
namespace moon {
enum class UniversalBrushMode {Smooth,Outline,Fill,Denoise,Palette,Dilate,Erode};
struct UniversalBrushOptions {UniversalBrushMode mode=UniversalBrushMode::Smooth;int radius=1,strength=50;bool visibleLayers=false;std::optional<OutlineSettings> outline;bool rememberOutlineColor=false;};
inline const char32_t* universalBrushName(UniversalBrushMode mode){switch(mode){case UniversalBrushMode::Outline:return U"描边笔刷";case UniversalBrushMode::Fill:return U"填充笔刷";case UniversalBrushMode::Denoise:return U"降噪笔刷";case UniversalBrushMode::Palette:return U"色板笔刷";case UniversalBrushMode::Dilate:return U"膨胀笔刷";case UniversalBrushMode::Erode:return U"收缩笔刷";default:return U"平滑笔刷";}}
// Immutable source, coverage-constrained writes. Smart gap closure uses the
// existing BSD contiguous-region implementation in selection_tools.h.
template<class Read,class Nearest>
std::unordered_map<std::size_t,std::uint32_t> universalBrushPixels(int w,int h,const std::vector<std::size_t>& covered,const std::optional<SelectionMask>& selection,UniversalBrushOptions options,std::uint32_t foreground,Read read,Nearest nearest){
 using Color=std::uint32_t;std::unordered_map<std::size_t,Color> changed;if(w<=0||h<=0||covered.empty())return changed;
 const int radius=std::clamp(options.radius,1,8);std::unordered_set<std::size_t> included;included.reserve(covered.size());
 int left=w,top=h,right=0,bottom=0;
 for(auto key:covered){if(key>=std::size_t(w)*h)throw std::invalid_argument("Invalid universal brush coverage");const int x=int(key%w),y=int(key/w);if(selection&&!selectionContains(selection,x,y))continue;included.insert(key);left=std::min(left,x);top=std::min(top,y);right=std::max(right,x+1);bottom=std::max(bottom,y+1);}
 if(included.empty())return changed;
 auto source=[&](int x,int y)->Color{return x<0||y<0||x>=w||y>=h?0:read(x,y);};
 auto set=[&](int x,int y,Color color){const auto key=std::size_t(y)*w+x;if(included.count(key)&&source(x,y)!=color)changed[key]=color;};
 if(options.mode==UniversalBrushMode::Fill){
  // A one-pixel exterior keeps open shapes open, even against canvas edges.
  const int lw=right-left+2,lh=bottom-top+2;if(std::uint64_t(lw)*lh>4194304)throw std::length_error("填充笔刷区域过大，请分段涂抹");
  selection_detail::Mask matching(std::size_t(lw)*lh,1);
  for(int y=1;y<lh-1;++y)for(int x=1;x<lw-1;++x)matching[std::size_t(y)*lw+x]=(source(left+x-1,top+y-1)>>24)==0;
  const auto barrier=selection_detail::gapBarrier(matching,lw,lh,radius);
  std::vector<unsigned char> exterior(matching.size());std::vector<std::size_t> queue{0};exterior[0]=1;
  for(std::size_t i=0;i<queue.size();++i){const auto key=queue[i];const int x=int(key%lw),y=int(key/lw);for(auto delta:{SelectionPoint{-1,0},SelectionPoint{1,0},SelectionPoint{0,-1},SelectionPoint{0,1}}){const int nx=x+delta.x,ny=y+delta.y;if(nx<0||ny<0||nx>=lw||ny>=lh)continue;const auto next=std::size_t(ny)*lw+nx;if(!exterior[next]&&matching[next]&&!barrier[next]){exterior[next]=1;queue.push_back(next);}}}
  for(auto key:included){const int x=int(key%w),y=int(key/w);if(!(source(x,y)>>24)&&!exterior[std::size_t(y-top+1)*lw+x-left+1])set(x,y,foreground);}
  return changed;
 }
 if(options.mode==UniversalBrushMode::Outline)return changed;
 std::unordered_map<Color,Color> quantized;
 for(auto key:included){const int x=int(key%w),y=int(key/w);const Color before=source(x,y);Color after=before;
  if(options.mode==UniversalBrushMode::Palette){if(before>>24){auto found=quantized.find(before);if(found==quantized.end())found=quantized.emplace(before,nearest(before)).first;after=found->second;}}
  else if(options.mode==UniversalBrushMode::Denoise){
   if(!(before>>24))continue;std::map<Color,int> counts;for(int dy=-radius;dy<=radius;++dy)for(int dx=-radius;dx<=radius;++dx){const auto value=source(x+dx,y+dy);if(value>>24)++counts[value];}
   int support=counts[before];for(const auto& [color,count]:counts)if(count>support){after=color;support=count;}
   int total=0;for(const auto& item:counts)total+=item.second;
   const int threshold=std::clamp(options.strength,1,100);if(support*100<total*(100-threshold/2)||counts[before]>1)after=before;
  }else{
   bool any=false,empty=false;Color neighbor=0;int distance=100000;
   for(int dy=-radius;dy<=radius;++dy)for(int dx=-radius;dx<=radius;++dx){if(dx*dx+dy*dy>radius*radius)continue;const auto color=source(x+dx,y+dy);if(color>>24){any=true;if(dx*dx+dy*dy<distance){distance=dx*dx+dy*dy;neighbor=color;}}else empty=true;}
   if(options.mode==UniversalBrushMode::Dilate&&!(before>>24)&&any)after=neighbor;
   if(options.mode==UniversalBrushMode::Erode&&(before>>24)&&empty)after=0;
  }
  set(x,y,after);
 }
 return changed;
}
}
