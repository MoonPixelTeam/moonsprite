#pragma once
#include "selection_tools.h"
#include <cstdlib>
namespace moon {
// Same packed-color test and scanline connectivity as legacy
// magic-wand-selection-engine.ts. Keep smart closure and transparent-exterior
// behavior in the established implementation, including hidden-RGB semantics.
inline std::optional<SelectionMask> fastRegionSelection(const std::vector<std::uint32_t>& pixels,int w,int h,int sx,int sy,WandOptions options={},const std::optional<SelectionMask>& selection={}){
 if(std::getenv("MOONSPRITE_TOOL_REFERENCE")||options.gapClosing)return magicWandSelection(pixels,w,h,sx,sy,options,selection);
 if(w<1||h<1||sx<0||sy<0||sx>=w||sy>=h||pixels.size()!=std::size_t(w)*h)return {};
 const auto target=pixels[std::size_t(sy)*w+sx];
 if(options.contiguous&&options.connectivity==4&&!selection&&target==0)return magicWandSelection(pixels,w,h,sx,sy,options,selection);
 const int tolerance=std::clamp(options.tolerance,0,255);
 const int l=selection?std::max(0,selection->x):0,t=selection?std::max(0,selection->y):0;
 const int r=selection?int(std::min<std::int64_t>(w,std::int64_t(selection->x)+selection->width)):w,b=selection?int(std::min<std::int64_t>(h,std::int64_t(selection->y)+selection->height)):h;
 if(r<=l||b<=t)return {};
 auto match=[&](int x,int y){
  if(selection&&!selection->mask.empty()&&selection->mask[std::size_t(y-selection->y)*selection->width+x-selection->x]!=1)return false;
  const auto color=pixels[std::size_t(y)*w+x];if(!tolerance)return color==target;
  for(int shift:{0,8,16,24})if(std::abs(int((color>>shift)&255)-int((target>>shift)&255))>tolerance)return false;return true;
 };
 struct Span{int y,left,right;};std::vector<Span> spans;
 int left=r,top=b,right=l,bottom=t;std::size_t count=0;
 auto append=[&](int y,int from,int to){spans.push_back({y,from,to});left=std::min(left,from);right=std::max(right,to);top=std::min(top,y);bottom=std::max(bottom,y+1);count+=to-from;};
 if(!options.contiguous){
  // A checkerboard can contain one span per two pixels. Use a single mask
  // instead of retaining O(area) span records for global color selection.
  SelectionMask out{l,t,r-l,b-t,{}};out.mask.resize(std::size_t(out.width)*out.height);
  for(int y=t;y<b;++y){int x=l;while(x<r){while(x<r&&!match(x,y))++x;const int start=x;while(x<r&&match(x,y))++x;if(x>start){std::fill(out.mask.begin()+std::size_t(y-t)*out.width+start-l,out.mask.begin()+std::size_t(y-t)*out.width+x-l,1);left=std::min(left,start);right=std::max(right,x);top=std::min(top,y);bottom=std::max(bottom,y+1);count+=x-start;}}}
  if(!count)return {};if(count==std::size_t(right-left)*(bottom-top))return SelectionMask{left,top,right-left,bottom-top,{}};
  if(left==l&&right==r&&top==t&&bottom==b)return out;
  SelectionMask trimmed{left,top,right-left,bottom-top,{}};trimmed.mask.resize(std::size_t(trimmed.width)*trimmed.height);for(int y=top;y<bottom;++y)std::copy_n(out.mask.begin()+std::size_t(y-t)*out.width+left-l,trimmed.width,trimmed.mask.begin()+std::size_t(y-top)*trimmed.width);return trimmed;
 }else{
  if(sx<l||sy<t||sx>=r||sy>=b||!match(sx,sy))return {};
  std::vector<std::vector<unsigned char>> visited(b-t);std::vector<Span> queue{{sy,sx,sx+1}};
  auto allowed=[&](int x,int y){return (visited[y-t].empty()||!visited[y-t][x-l])&&match(x,y);};
  auto enqueue=[&](int y,int from,int to){if(y<t||y>=b)return;int x=std::max(l,from);const int end=std::min(r,to);while(x<end){while(x<end&&!allowed(x,y))++x;const int start=x;while(x<end&&allowed(x,y))++x;if(x>start)queue.push_back({y,start,x});}};
  while(!queue.empty()){
   const auto seed=queue.back();queue.pop_back();if(!allowed(seed.left,seed.y))continue;
   int from=seed.left,to=from+1;while(from>l&&allowed(from-1,seed.y))--from;while(to<r&&allowed(to,seed.y))++to;
   auto& row=visited[seed.y-t];if(row.empty())row.resize(r-l);std::fill(row.begin()+from-l,row.begin()+to-l,1);append(seed.y,from,to);
   const int halo=options.connectivity==8?1:0;enqueue(seed.y-1,from-halo,to+halo);enqueue(seed.y+1,from-halo,to+halo);
  }
 }
 if(!count)return {};SelectionMask out{left,top,right-left,bottom-top,{}};
 if(count==std::size_t(out.width)*out.height)return out;
 out.mask.resize(std::size_t(out.width)*out.height);for(const auto& span:spans)std::fill(out.mask.begin()+std::size_t(span.y-top)*out.width+span.left-left,out.mask.begin()+std::size_t(span.y-top)*out.width+span.right-left,1);return out;
}
}
