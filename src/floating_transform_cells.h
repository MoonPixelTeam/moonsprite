#pragma once
#include "selection_transform.h"
#include <limits>
#include <stdexcept>
namespace moon {
// Same forward seeds, inverse candidates and two-neighbour closure as
// fastSelectionTransformCells. Dense state replaces per-pixel tree nodes;
// callers consume column-major cells directly without a second output array.
template<class Emit>
void forEachFloatingTransformCell(const SelectionClipboard& source,const SelectionTransform& t,int cw,int ch,bool geometryOnly,bool clip,Emit emit,bool rowMajor=false){
 const auto bounds=transformBounds(t);
 const int l=clip?std::max(0,bounds.x):bounds.x,top=clip?std::max(0,bounds.y):bounds.y;
 const int r=clip?std::min(cw,bounds.x+bounds.width):bounds.x+bounds.width,bottom=clip?std::min(ch,bounds.y+bounds.height):bounds.y+bounds.height;
 if(r<=l||bottom<=top)return;
 const auto angle=std::fmod(std::fmod(t.angle,360)+360,360);
 const bool preserving=!t.quad&&t.shearX==0&&t.shearY==0&&angle!=0&&!t.flipHorizontal&&!t.flipVertical&&t.width==source.width&&t.height==source.height;
 auto valid=[&](std::size_t i){return source.mask[i]==1&&(geometryOnly||(!preserving&&!t.quad&&source.opaqueIds)||source.opaque(source.pixels[i]));};
 auto output=[&](int x,int y,std::size_t i){emit(TransformCell{x,y,i<source.pixels.size()?source.pixels[i]:0,i});};
 // Hoist invariant trigonometry/determinant while retaining the exact legacy
 // arithmetic order (including local-coordinate round trips at pixel edges).
 const double radians=t.angle*3.141592653589793/180,c=transformSnap(std::cos(radians)),sn=transformSnap(std::sin(radians));
 const double cx=t.x+t.width/2,cy=t.y+t.height/2,det=t.width*t.height-t.shearX*t.shearY;
 const bool rasterReference=std::getenv("MOONSPRITE_SELECTION_RASTER_REFERENCE")!=nullptr;
 const auto inverseQuad=t.quad&&!rasterReference?selectionHomography(*t.quad,std::array<TransformPoint,4>{{{0,0},{1,0},{1,1},{0,1}}}):std::optional<std::array<double,8>>{};
 auto offset=[&](int x,int y)->std::optional<std::size_t>{
  double px,py;
  if(t.quad){if(rasterReference)return transformSourceOffset(source,t,x,y);if(!inverseQuad)return {};const auto& a=*inverseQuad;const double denominator=a[6]*(x+.5)+a[7]*(y+.5)+1;if(std::abs(denominator)<1e-10)return {};px=t.x+((a[0]*(x+.5)+a[1]*(y+.5)+a[2])/denominator)*t.width;py=t.y+((a[3]*(x+.5)+a[4]*(y+.5)+a[5])/denominator)*t.height;}
  else{if(std::abs(det)<1e-9)return {};const double dx=(x+.5-cx)*c+(y+.5-cy)*sn,dy=-(x+.5-cx)*sn+(y+.5-cy)*c;
   px=t.x+(.5+(dx*t.height-dy*t.shearX)/det)*t.width;py=t.y+(.5+(dy*t.width-dx*t.shearY)/det)*t.height;}
  double u=(px-t.x)/t.width,v=(py-t.y)/t.height;if(u<-1e-9||u>1+1e-9||v<-1e-9||v>1+1e-9)return {};
  if(t.flipHorizontal&&(!t.flipOriginX||*t.flipOriginX>t.x+1e-9))u=1-u;if(t.flipVertical&&(!t.flipOriginY||*t.flipOriginY>t.y+1e-9))v=1-v;
  const int sx=std::clamp(int(std::floor(u*source.width)),0,source.width-1),sy=std::clamp(int(std::floor(v*source.height)),0,source.height-1);const auto i=std::size_t(sy)*source.width+sx;return source.mask[i]==1?std::optional<std::size_t>{i}:std::nullopt;
 };
 auto forward=[&](double u,double v){const double x=(u-.5)*t.width+t.shearX*(v-.5),y=(v-.5)*t.height+t.shearY*(u-.5);return TransformPoint{transformSnap(cx+x*c-y*sn),transformSnap(cy+x*sn+y*c)};};
 // Axis-aligned scaling is separable. Retain every arithmetic operation and
 // floor/clamp boundary, but evaluate each destination column/row only once.
 if(!rasterReference&&!t.quad&&t.shearX==0&&t.shearY==0&&c==1&&sn==0&&std::abs(det)>=1e-9){
  auto sampleAxis=[](double coordinate,double center,double origin,double extent,double otherExtent,double determinant,int sourceExtent,bool flip){const double d=coordinate+.5-center;const double p=origin+(.5+(d*otherExtent)/determinant)*extent;double u=(p-origin)/extent;if(u<-1e-9||u>1+1e-9)return -1;if(flip)u=1-u;return std::clamp(int(std::floor(u*sourceExtent)),0,sourceExtent-1);};
  std::vector<int> columns(std::size_t(r-l));
  const bool flipX=t.flipHorizontal&&(!t.flipOriginX||*t.flipOriginX>t.x+1e-9),flipY=t.flipVertical&&(!t.flipOriginY||*t.flipOriginY>t.y+1e-9);
  for(int x=l;x<r;++x)columns[x-l]=sampleAxis(x,cx,t.x,t.width,t.height,det,source.width,flipX);
  auto row=[&](int y){return sampleAxis(y,cy,t.y,t.height,t.width,det,source.height,flipY);};
  auto cell=[&](int x,int y,int sx,int sy){if(sx<0||sy<0)return;const auto i=std::size_t(sy)*source.width+sx;if(valid(i))output(x,y,i);};
  if(rowMajor){for(int y=top;y<bottom;++y){const auto sy=row(y);if(sy<0)continue;for(int x=l;x<r;++x)cell(x,y,columns[x-l],sy);}}
  else{std::vector<int> rows(std::size_t(bottom-top));for(int y=top;y<bottom;++y)rows[y-top]=row(y);for(int x=l;x<r;++x)if(columns[x-l]>=0)for(int y=top;y<bottom;++y)cell(x,y,columns[x-l],rows[y-top]);}
  return;
 }
 if(!preserving){if(rowMajor){for(int y=top;y<bottom;++y)for(int x=l;x<r;++x)if(const auto i=offset(x,y);i&&valid(*i))output(x,y,*i);}else for(int x=l;x<r;++x)for(int y=top;y<bottom;++y)if(const auto i=offset(x,y);i&&valid(*i))output(x,y,*i);return;}
 const auto width=std::size_t(r-l),height=std::size_t(bottom-top);
 if(width>std::numeric_limits<std::size_t>::max()/height)throw std::length_error("Floating transform area overflow");
 std::vector<unsigned char> state(width*height);std::vector<std::size_t> offsets(state.size());
 auto index=[&](int x,int y){return std::size_t(y-top)*width+std::size_t(x-l);};
 for(int y=0;y<source.height;++y)for(int x=0;x<source.width;++x){const auto i=std::size_t(y)*source.width+x;if(!valid(i)||(!geometryOnly&&source.capturedOpaquePixels&&source.capturedOpaqueIds&&!source.capturedOpaqueIds->count(source.pixels[i])))continue;const auto p=forward((x+.5)/source.width,(y+.5)/source.height);const int dx=int(std::floor(p.x)),dy=int(std::floor(p.y));if(dx>=l&&dx<r&&dy>=top&&dy<bottom){const auto n=index(dx,dy);if(!state[n]){state[n]=1;offsets[n]=i;}}}
 for(int y=top;y<bottom;++y)for(int x=l;x<r;++x){const auto n=index(x,y);if(state[n])continue;if(const auto i=offset(x,y);i&&valid(*i)){state[n]=2;offsets[n]=*i;}}
 std::vector<std::size_t> queue;
 auto activate=[&](std::size_t n){if(state[n]!=2)return;const auto x=n%width,y=n/width;int neighbors=(x&&state[n-1]==1)+(x+1<width&&state[n+1]==1)+(y&&state[n-width]==1)+(y+1<height&&state[n+width]==1);if(neighbors>=2){state[n]=1;queue.push_back(n);}};
 for(std::size_t n=0;n<state.size();++n)activate(n);
 for(std::size_t q=0;q<queue.size();++q){const auto n=queue[q],x=n%width,y=n/width;if(x)activate(n-1);if(x+1<width)activate(n+1);if(y)activate(n-width);if(y+1<height)activate(n+width);}
 if(rowMajor){for(int y=top;y<bottom;++y)for(int x=l;x<r;++x){const auto n=index(x,y);if(state[n]==1)output(x,y,offsets[n]);}}else for(int x=l;x<r;++x)for(int y=top;y<bottom;++y){const auto n=index(x,y);if(state[n]==1)output(x,y,offsets[n]);}
}
inline std::vector<TransformCell> denseFloatingTransformCells(const SelectionClipboard& source,const SelectionTransform& t,int cw,int ch,bool geometryOnly=false,bool clip=true,bool legacyOrder=false){
 if(legacyOrder)return fastSelectionTransformCells(source,t,cw,ch,geometryOnly,clip,true);
 std::vector<TransformCell> result;
 forEachFloatingTransformCell(source,t,cw,ch,geometryOnly,clip,[&](const auto& cell){result.push_back(cell);});
 return result;
}

}
