#pragma once
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <optional>
#include <memory>
#include <unordered_set>
#include <vector>
#include "brush.h"
namespace moon {
struct SelectionMask {int x=0,y=0,width=0,height=0;std::vector<unsigned char> mask;};
// Direct mask callers must not implicitly construct an optional<SelectionMask>:
// that copies the entire nonrectangular mask for every point query.
inline bool selectionContains(const SelectionMask& selection,int x,int y){if(x<selection.x||y<selection.y||x>=selection.x+selection.width||y>=selection.y+selection.height)return false;return selection.mask.empty()||selection.mask[std::size_t(y-selection.y)*selection.width+x-selection.x]==1;}
inline bool selectionContains(const std::optional<SelectionMask>& selection,int x,int y){if(!selection || x<selection->x || y<selection->y || x>=selection->x+selection->width || y>=selection->y+selection->height)return false;return selection->mask.empty() || selection->mask[(y-selection->y)*selection->width+x-selection->x]==1;}
// Legacy selectionContentHit: true mask edges take priority over its interior.
inline int referenceSelectionContentHit(const std::optional<SelectionMask>& s,double px,double py,double radius){
 if(!s)return 0;const double r2=radius*radius;
 auto segment=[&](double x1,double y1,double x2,double y2){const double x=std::clamp(px,x1,x2),y=std::clamp(py,y1,y2);return (px-x)*(px-x)+(py-y)*(py-y)<=r2;};
 for(int y=std::max(s->y,int(std::floor(py-radius))-1);y<std::min(s->y+s->height,int(std::ceil(py+radius))+1);++y)
 for(int x=std::max(s->x,int(std::floor(px-radius))-1);x<std::min(s->x+s->width,int(std::ceil(px+radius))+1);++x)if(selectionContains(s,x,y)){
  if((!selectionContains(s,x,y-1) && segment(x,y,x+1,y)) || (!selectionContains(s,x,y+1) && segment(x,y+1,x+1,y+1)) || (!selectionContains(s,x-1,y) && segment(x,y,x,y+1)) || (!selectionContains(s,x+1,y) && segment(x+1,y,x+1,y+1)))return 1;
 }
 return selectionContains(s,int(std::floor(px)),int(std::floor(py)))?2:0;
}
inline int selectionContentHit(const std::optional<SelectionMask>& s,double px,double py,double radius){
 if(!s)return 0;
 if(!s->mask.empty()||s->width<=0||s->height<=0||std::getenv("MOONSPRITE_SELECTION_MASK_REFERENCE"))return referenceSelectionContentHit(s,px,py,radius);
 const double right=double(s->x)+s->width,bottom=double(s->y)+s->height,r2=radius*radius;
 auto segment=[&](double x1,double y1,double x2,double y2){const double x=std::clamp(px,x1,x2),y=std::clamp(py,y1,y2);return (px-x)*(px-x)+(py-y)*(py-y)<=r2;};
 if(segment(s->x,s->y,right,s->y)||segment(s->x,bottom,right,bottom)||segment(s->x,s->y,s->x,bottom)||segment(right,s->y,right,bottom))return 1;
 return selectionContains(s,int(std::floor(px)),int(std::floor(py)))?2:0;
}
inline bool selectionEqual(const std::optional<SelectionMask>& a,const std::optional<SelectionMask>& b){if(!a || !b)return bool(a)==bool(b);return a->x==b->x && a->y==b->y && a->width==b->width && a->height==b->height && a->mask==b->mask;}
inline std::optional<SelectionMask> referenceTrimSelection(SelectionMask s){int left=s.width,top=s.height,right=-1,bottom=-1;if(s.mask.empty())return s.width>0 && s.height>0?std::optional<SelectionMask>{s}:std::optional<SelectionMask>{};for(int y=0;y<s.height;++y)for(int x=0;x<s.width;++x)if(s.mask[y*s.width+x]){left=std::min(left,x);top=std::min(top,y);right=std::max(right,x);bottom=std::max(bottom,y);}if(right<0)return {};SelectionMask out{s.x+left,s.y+top,right-left+1,bottom-top+1,{}};out.mask.resize(out.width*out.height);bool rectangle=true;for(int y=0;y<out.height;++y)for(int x=0;x<out.width;++x){auto value=s.mask[(y+top)*s.width+x+left];out.mask[y*out.width+x]=value;rectangle&=value==1;}if(rectangle)out.mask.clear();return out;}
// Preserve legacy mask bytes and rectangle canonicalization, without allocating
// and copying a second full-sized mask when trimming leaves the bounds intact.
inline std::optional<SelectionMask> trimSelection(SelectionMask s){
 if(std::getenv("MOONSPRITE_SELECTION_MASK_REFERENCE"))return referenceTrimSelection(std::move(s));
 if(s.mask.empty())return s.width>0&&s.height>0?std::optional<SelectionMask>{std::move(s)}:std::nullopt;
 int left=s.width,top=s.height,right=0,bottom=0;std::size_t ones=0;
 for(int y=0;y<s.height;++y)for(int x=0;x<s.width;++x){const auto value=s.mask[std::size_t(y)*s.width+x];ones+=value==1;if(value){left=std::min(left,x);right=std::max(right,x+1);top=std::min(top,y);bottom=std::max(bottom,y+1);}}
 if(right<=left)return {};
 if(ones==std::size_t(right-left)*(bottom-top))return SelectionMask{s.x+left,s.y+top,right-left,bottom-top,{}};
 if(left==0&&top==0&&right==s.width&&bottom==s.height)return s;
 SelectionMask out{s.x+left,s.y+top,right-left,bottom-top,{}};out.mask.resize(std::size_t(out.width)*out.height);
 for(int y=top;y<bottom;++y)std::copy_n(s.mask.begin()+std::size_t(y)*s.width+left,out.width,out.mask.begin()+std::size_t(y-top)*out.width);
 return out;
}
inline std::optional<SelectionMask> rectangleSelection(int x,int y,int width,int height,int canvasWidth,int canvasHeight){const int right=std::min(canvasWidth,x+width),bottom=std::min(canvasHeight,y+height);x=std::max(0,x);y=std::max(0,y);if(right<=x || bottom<=y)return {};return SelectionMask{x,y,right-x,bottom-y,{}};}
// 0 replace, 1 add, 2 subtract, 3 intersect; legacy combineSelection.
inline std::optional<SelectionMask> referenceCombineSelection(const std::optional<SelectionMask>& a,const std::optional<SelectionMask>& b,int mode){if(mode==0)return b;if(!a)return mode==1?b:std::optional<SelectionMask>{};if(!b)return mode==2?a:std::optional<SelectionMask>{};const int x=std::min(a->x,b->x),y=std::min(a->y,b->y),right=std::max(a->x+a->width,b->x+b->width),bottom=std::max(a->y+a->height,b->y+b->height);SelectionMask s{x,y,right-x,bottom-y,{}};s.mask.resize(s.width*s.height);for(int row=0;row<s.height;++row)for(int col=0;col<s.width;++col){const bool av=selectionContains(a,x+col,y+row),bv=selectionContains(b,x+col,y+row);s.mask[row*s.width+col]=mode==1?(av||bv):mode==2?(av&&!bv):(av&&bv);}return trimSelection(std::move(s));}
inline std::optional<SelectionMask> combineSelection(const std::optional<SelectionMask>& a,const std::optional<SelectionMask>& b,int mode){
 if(std::getenv("MOONSPRITE_SELECTION_MASK_REFERENCE"))return referenceCombineSelection(a,b,mode);
 if(mode==0)return b;if(!a)return mode==1?b:std::optional<SelectionMask>{};if(!b)return mode==2?a:std::optional<SelectionMask>{};
 const int il=std::max(a->x,b->x),it=std::max(a->y,b->y),ir=std::min(a->x+a->width,b->x+b->width),ib=std::min(a->y+a->height,b->y+b->height);
 if(mode!=1&&mode!=2&&(ir<=il||ib<=it))return {};
 if(a->mask.empty()&&b->mask.empty()){
  if(mode!=1&&mode!=2)return SelectionMask{il,it,ir-il,ib-it,{}};
  if(mode==2){if(ir<=il||ib<=it)return a;if(il==a->x&&it==a->y&&ir==a->x+a->width&&ib==a->y+a->height)return {};}
  if(mode==1){if(il==a->x&&it==a->y&&ir==a->x+a->width&&ib==a->y+a->height)return b;if(il==b->x&&it==b->y&&ir==b->x+b->width&&ib==b->y+b->height)return a;}
 }
 const int x=mode==1?std::min(a->x,b->x):mode==2?a->x:il,y=mode==1?std::min(a->y,b->y):mode==2?a->y:it;
 const int right=mode==1?std::max(a->x+a->width,b->x+b->width):mode==2?a->x+a->width:ir,bottom=mode==1?std::max(a->y+a->height,b->y+b->height):mode==2?a->y+a->height:ib;
 SelectionMask out{x,y,right-x,bottom-y,{}};out.mask.resize(std::size_t(out.width)*out.height);
 auto apply=[&](const SelectionMask& input,bool incoming){const int l=std::max(x,input.x),t=std::max(y,input.y),r=std::min(right,input.x+input.width),b=std::min(bottom,input.y+input.height);
  for(int py=t;py<b;++py){auto* destination=out.mask.data()+std::size_t(py-y)*out.width+l-x;const auto offset=std::size_t(py-input.y)*input.width+l-input.x;
   for(int px=l;px<r;++px){const bool selected=input.mask.empty()||input.mask[offset+px-l]==1;if(!incoming||mode==1){if(selected)destination[px-l]=1;}else if(mode==2){if(selected)destination[px-l]=0;}else destination[px-l]=static_cast<unsigned char>(destination[px-l]&&selected);}
  }
 };
 apply(*a,false);apply(*b,true);return trimSelection(std::move(out));
}
inline std::optional<SelectionMask> invertSelection(const std::optional<SelectionMask>& selection,int width,int height){if(!selection)return {};SelectionMask out{0,0,width,height,{}};out.mask.resize(width*height);bool any=false;for(int y=0;y<height;++y)for(int x=0;x<width;++x){out.mask[y*width+x]=!selectionContains(selection,x,y);any|=out.mask[y*width+x]!=0;}return any?std::optional<SelectionMask>{std::move(out)}:std::optional<SelectionMask>{};}
struct SelectionClipboard {
 int width=0,height=0;std::optional<int> originX,originY;std::vector<std::uint32_t> pixels;std::vector<unsigned char> mask;
 // Internal indexed transform sources retain IDs. External clipboards remain
 // RGBA. Generic sampling uses the first palette entry; RotSprite uses the
 // current opaque-ID union, while translation retains capture-time offsets.
 mutable std::shared_ptr<const std::unordered_set<std::uint32_t>> opaqueIds, rotationOpaqueIds, capturedOpaqueIds;
 mutable bool capturedOpaquePixels=false;
 bool opaque(std::uint32_t value)const{return opaqueIds?value!=0&&opaqueIds->count(value)!=0:(value>>24)!=0;}
 bool rotationOpaque(std::uint32_t value)const{return rotationOpaqueIds?value!=0&&rotationOpaqueIds->count(value)!=0:opaque(value);}
 bool translationOpaque(std::uint32_t value,bool repeat=false,bool deferred=false)const{if(deferred)return repeat?opaque(value):rotationOpaque(value);return capturedOpaqueIds&&(!repeat||capturedOpaquePixels)?value!=0&&capturedOpaqueIds->count(value)!=0:opaque(value);}
};
}
