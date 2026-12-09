#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <unordered_set>
#include <vector>
#include <array>
#include <cassert>
#include <cstdlib>
#include <limits>
#include <climits>
#include "raster_memory.h"
#include "selection_model.h"
namespace moon {
struct SymmetryPixel {int x,y;};
struct SymmetryAxes {bool horizontal=false,vertical=false,diagonalUp=false,diagonalDown=false,rotational=false;};
struct SymmetryCenter {double x=0,y=0;};
enum class SymmetryAxis {Horizontal,Vertical,DiagonalUp,DiagonalDown,Rotational,Center};
inline SymmetryCenter defaultSymmetryCenter(int width,int height){return {width/2.0,height/2.0};}
inline SymmetryCenter moveSymmetryCenter(SymmetryCenter center,SymmetryAxis axis,SymmetryCenter point,int width,int height){
 if(axis==SymmetryAxis::Center){center=point;}else if(axis==SymmetryAxis::Horizontal)center.y=point.y;else if(axis==SymmetryAxis::Vertical)center.x=point.x;else if(axis==SymmetryAxis::DiagonalDown){const auto d=(point.y-center.y-(point.x-center.x))/2;center.x-=d;center.y+=d;}else{const auto d=(point.x-center.x+point.y-center.y)/2;center.x+=d;center.y+=d;}
 center.x=std::clamp(std::floor(center.x*2+.5)/2,0.0,double(width));center.y=std::clamp(std::floor(center.y*2+.5)/2,0.0,double(height));return center;
}
struct SymmetryMatrix{int xx,xy,yx,yy;};
inline const std::vector<SymmetryMatrix>& symmetryMatrices(SymmetryAxes axes){
 const unsigned key=unsigned(axes.horizontal)|(axes.vertical<<1)|(axes.diagonalDown<<2)|(axes.diagonalUp<<3)|(axes.rotational<<4);static std::array<std::vector<SymmetryMatrix>,32> cache;auto& stored=cache[key];if(!stored.empty())return stored;
 using M=SymmetryMatrix;std::vector<M> generators;if(axes.horizontal)generators.push_back({1,0,0,-1});if(axes.vertical)generators.push_back({-1,0,0,1});if(axes.diagonalDown)generators.push_back({0,1,1,0});if(axes.diagonalUp)generators.push_back({0,-1,-1,0});if(axes.rotational)generators.push_back({0,-1,1,0});std::vector<M> group{{1,0,0,1}};auto same=[](M a,M b){return a.xx==b.xx&&a.xy==b.xy&&a.yx==b.yx&&a.yy==b.yy;};for(size_t i=0;i<group.size();++i)for(auto g:generators){M n{g.xx*group[i].xx+g.xy*group[i].yx,g.xx*group[i].xy+g.xy*group[i].yy,g.yx*group[i].xx+g.yy*group[i].yx,g.yx*group[i].xy+g.yy*group[i].yy};if(std::none_of(group.begin(),group.end(),[&](M x){return same(x,n);}))group.push_back(n);}
 stored=std::move(group);return stored;
}
inline std::vector<SymmetryPixel> referenceSymmetryPoints(SymmetryPixel point,int width,int height,SymmetryAxes axes,SymmetryCenter center,bool clip=true){
 const auto& group=symmetryMatrices(axes); std::vector<SymmetryPixel> result;std::unordered_set<std::uint64_t> seen;const double dx=point.x+.5-center.x,dy=point.y+.5-center.y;for(size_t i=0;i<group.size();++i){const auto m=group[i];const int x=i?int(std::floor(center.x+m.xx*dx+m.xy*dy)):point.x,y=i?int(std::floor(center.y+m.yx*dx+m.yy*dy)):point.y;if(clip&&(x<0||y<0||x>=width||y>=height))continue;const auto key=(std::uint64_t(std::uint32_t(x))<<32)|std::uint32_t(y);if(seen.insert(key).second)result.push_back({x,y});}return result;
}
// A square symmetry orbit has at most eight points. Prepare immutable group
// state once per raster; keep the legacy floating arithmetic and first-seen order.
class SymmetryPointOrbit {
 const std::vector<SymmetryMatrix>& matrices_;int width_,height_;SymmetryAxes axes_;SymmetryCenter center_;bool clip_,reference_;
public:
 SymmetryPointOrbit(int width,int height,SymmetryAxes axes,SymmetryCenter center,bool clip=true):matrices_(symmetryMatrices(axes)),width_(width),height_(height),axes_(axes),center_(center),clip_(clip),reference_(std::getenv("MOONSPRITE_SYMMETRY_ORBIT_REFERENCE")!=nullptr){}
 bool reference()const{return reference_;}
 template<class Predicate> bool all(SymmetryPixel point,const Predicate& accept)const{
  if(reference_){for(auto p:referenceSymmetryPoints(point,width_,height_,axes_,center_,clip_))if(!accept(p))return false;return true;}
  assert(matrices_.size()<=8);std::array<SymmetryPixel,8> seen;std::size_t count=0;const double dx=point.x+.5-center_.x,dy=point.y+.5-center_.y;
  for(std::size_t i=0;i<matrices_.size();++i){const auto m=matrices_[i];const SymmetryPixel p=i?SymmetryPixel{int(std::floor(center_.x+m.xx*dx+m.xy*dy)),int(std::floor(center_.y+m.yx*dx+m.yy*dy))}:point;
   if(clip_&&(p.x<0||p.y<0||p.x>=width_||p.y>=height_))continue;bool duplicate=false;for(std::size_t n=0;n<count;++n)if(seen[n].x==p.x&&seen[n].y==p.y){duplicate=true;break;}if(duplicate)continue;seen[count++]=p;if(!accept(p))return false;
  }return true;
 }
 template<class Paint> void visit(SymmetryPixel point,const Paint& paint)const{all(point,[&](auto p){paint(p);return true;});}
};
inline std::vector<SymmetryPixel> symmetryPoints(SymmetryPixel point,int width,int height,SymmetryAxes axes,SymmetryCenter center,bool clip=true){
 if(std::getenv("MOONSPRITE_SYMMETRY_ORBIT_REFERENCE"))return referenceSymmetryPoints(point,width,height,axes,center,clip);
 std::vector<SymmetryPixel> out;out.reserve(symmetryMatrices(axes).size());SymmetryPointOrbit(width,height,axes,center,clip).visit(point,[&](auto p){out.push_back(p);});return out;
}
template<class Painter> inline void symmetryPaintSpan(int y,int left,int right,int width,int height,SymmetryAxes axes,SymmetryCenter center,Painter paint){
 if(right<left)return;paint(y,left,right);const auto& matrices=symmetryMatrices(axes);const double dx=left+.5-center.x,dy=y+.5-center.y,endDx=right+.5-center.x;
 for(size_t i=1;i<matrices.size();++i){auto m=matrices[i];const int x=int(std::floor(center.x+m.xx*dx+m.xy*dy)),py=int(std::floor(center.y+m.yx*dx+m.yy*dy));if(m.xx){const int endX=int(std::floor(center.x+m.xx*endDx+m.xy*dy));paint(py,std::min(x,endX),std::max(x,endX));}else if(x>=0&&x<width){const int endY=int(std::floor(center.y+m.yx*endDx+m.yy*dy));for(int row=std::max(0,std::min(py,endY));row<=std::min(height-1,std::max(py,endY));++row)paint(row,x,x);}}
}
inline bool symmetryHas(SymmetryAxes a){return a.horizontal||a.vertical||a.diagonalUp||a.diagonalDown||a.rotational;}
// legacy core/symmetry.ts symmetrySelection: union unique clipped pixel orbits.
// legacy core/symmetry.ts: keep matrix association and first-seen orbit order.
struct SymmetryOrbitPixel {SymmetryPixel point;SymmetryMatrix matrix;};
inline std::vector<SymmetryOrbitPixel> symmetryPixelOrbit(SymmetryPixel point,int width,int height,SymmetryAxes axes,SymmetryCenter center,bool clip){
 std::vector<SymmetryOrbitPixel> out;const auto& matrices=symmetryMatrices(axes);const double dx=point.x+.5-center.x,dy=point.y+.5-center.y;
 for(std::size_t i=0;i<matrices.size();++i){const auto m=matrices[i];const SymmetryPixel p=i?SymmetryPixel{int(std::floor(center.x+m.xx*dx+m.xy*dy)),int(std::floor(center.y+m.yx*dx+m.yy*dy))}:point;if(clip&&(p.x<0||p.y<0||p.x>=width||p.y>=height))continue;if(std::none_of(out.begin(),out.end(),[&](const auto& v){return v.point.x==p.x&&v.point.y==p.y;}))out.push_back({p,m});}return out;
}
inline bool symmetryRotationalOnly(SymmetryAxes a){return a.rotational&&!a.horizontal&&!a.vertical&&!a.diagonalUp&&!a.diagonalDown;}
inline bool symmetryUsesPressedRegion(SymmetryAxes axes,SymmetryCenter center){if(symmetryRotationalOnly(axes))return true;if(!symmetryHas(axes)||std::floor(center.x-center.y)==center.x-center.y)return false;const auto& matrices=symmetryMatrices(axes);return std::any_of(matrices.begin(),matrices.end(),[](auto m){return m.xy!=0;});}
inline int symmetryPressedSector(SymmetryPixel p,SymmetryAxes axes,SymmetryCenter center){
 const double dx=p.x+.5-center.x,dy=p.y+.5-center.y;if(symmetryRotationalOnly(axes)){const double epsilon=1e-9;if(std::abs(dx)<epsilon&&std::abs(dy)<epsilon)return -1;if(std::abs(dx)<epsilon)return dy<0?0:2;if(std::abs(dy)<epsilon)return dx>=0?1:3;return dx>=0?(dy<0?1:2):(dy<0?0:3);}
 double bx=dx,by=dy;int sector=0;const auto& matrices=symmetryMatrices(axes);for(std::size_t i=0;i<matrices.size();++i){const auto m=matrices[i];const double x=m.xx*dx+m.xy*dy,y=m.yx*dx+m.yy*dy;if(y<by||(y==by&&x<bx)){bx=x;by=y;sector=int(i);}}return sector;
}
inline SymmetryPixel symmetrySelectionDragDelta(const SelectionMask& selection,SymmetryPixel start,SymmetryPixel delta,int width,int height,SymmetryAxes axes,SymmetryCenter center){
 if(!symmetryHas(axes)||(symmetryUsesPressedRegion(axes,center)&&selectionContains(selection,start.x,start.y)))return delta;const auto orbit=symmetryPixelOrbit(start,width,height,axes,center,false);const bool selected=std::any_of(orbit.begin(),orbit.end(),[&](auto v){return selectionContains(selection,v.point.x,v.point.y);});const SymmetryOrbitPixel* best=nullptr;for(const auto& v:orbit){if(selected&&!selectionContains(selection,v.point.x,v.point.y))continue;if(!best||v.point.y*width+v.point.x<best->point.y*width+best->point.x)best=&v;}if(!best)return delta;const auto m=best->matrix;return {m.xx*delta.x+m.xy*delta.y,m.yx*delta.x+m.yy*delta.y};
}
// Union-only geometry does not need a point list or hash node per pixel.
// Allocate a bounded byte raster, write unions directly, then retain the exact
// legacy non-canonical mask and crop. Large/sparse domains keep the old path.
class SymmetrySelectionRaster {
 SelectionMask mask_;bool any_=false;int left_=0,top_=0,right_=0,bottom_=0;
public:
 static std::optional<SymmetrySelectionRaster> prepare(const SelectionMask& domain,int width,int height,SymmetryAxes axes,SymmetryCenter center,bool clip){
  if(domain.width<=0||domain.height<=0)return {};const SymmetryPointOrbit orbit(width,height,axes,center,false);std::int64_t l=INT64_MAX,t=INT64_MAX,r=INT64_MIN,b=INT64_MIN;
  const auto ex=std::int64_t(domain.x)+domain.width-1,ey=std::int64_t(domain.y)+domain.height-1;if(ex>INT_MAX||ey>INT_MAX)return {};
  for(auto corner:std::array<SymmetryPixel,4>{{{domain.x,domain.y},{int(ex),domain.y},{domain.x,int(ey)},{int(ex),int(ey)}}})orbit.visit(corner,[&](auto p){l=std::min(l,std::int64_t(p.x));t=std::min(t,std::int64_t(p.y));r=std::max(r,std::int64_t(p.x)+1);b=std::max(b,std::int64_t(p.y)+1);});
  if(clip){l=std::max<std::int64_t>(0,l);t=std::max<std::int64_t>(0,t);r=std::min<std::int64_t>(width,r);b=std::min<std::int64_t>(height,b);}if(r<=l||b<=t)return {};
  const auto w=std::uint64_t(r-l),h=std::uint64_t(b-t),budget=std::min<std::size_t>(16*1024*1024,raster_memory::byteLimit()/64);if(w>INT_MAX||h>INT_MAX||w>budget/h)return {};
  SymmetrySelectionRaster out;out.mask_={int(l),int(t),int(w),int(h),{}};out.mask_.mask.resize(std::size_t(w*h));out.left_=out.mask_.width;out.top_=out.mask_.height;return out;
 }
 void add(SymmetryPixel p){const int x=p.x-mask_.x,y=p.y-mask_.y;assert(x>=0&&y>=0&&x<mask_.width&&y<mask_.height);auto& value=mask_.mask[std::size_t(y)*mask_.width+x];if(value)return;value=1;any_=true;left_=std::min(left_,x);top_=std::min(top_,y);right_=std::max(right_,x+1);bottom_=std::max(bottom_,y+1);}
 std::optional<SelectionMask> finish(){if(!any_)return {};if(left_==0&&top_==0&&right_==mask_.width&&bottom_==mask_.height)return std::move(mask_);SelectionMask out{mask_.x+left_,mask_.y+top_,right_-left_,bottom_-top_,{}};out.mask.resize(std::size_t(out.width)*out.height);for(int y=top_;y<bottom_;++y)std::copy_n(mask_.mask.begin()+std::size_t(y)*mask_.width+left_,out.width,out.mask.begin()+std::size_t(y-top_)*out.width);return out;}
};
inline std::optional<SelectionMask> symmetrySelection(const std::optional<SelectionMask>& selection,int width,int height,SymmetryAxes axes,SymmetryCenter center){
 if(!selection||!symmetryHas(axes))return selection;
 const SymmetryPointOrbit orbit(width,height,axes,center);
 if(!std::getenv("MOONSPRITE_SYMMETRY_RASTER_REFERENCE"))if(auto raster=SymmetrySelectionRaster::prepare(*selection,width,height,axes,center,true)){
  for(int y=selection->y;y<selection->y+selection->height;++y)for(int x=selection->x;x<selection->x+selection->width;++x)if(selectionContains(selection,x,y))orbit.visit({x,y},[&](auto p){raster->add(p);});return raster->finish();
 }
 std::vector<SymmetryPixel> points;std::unordered_set<std::uint64_t> seen;int left=width,top=height,right=-1,bottom=-1;
 for(int y=selection->y;y<selection->y+selection->height;++y)for(int x=selection->x;x<selection->x+selection->width;++x){if(!selectionContains(selection,x,y))continue;orbit.visit({x,y},[&](auto point){const auto key=(std::uint64_t(std::uint32_t(point.x))<<32)|std::uint32_t(point.y);if(!seen.insert(key).second)return;points.push_back(point);left=std::min(left,point.x);top=std::min(top,point.y);right=std::max(right,point.x);bottom=std::max(bottom,point.y);});}
 if(points.empty())return {};SelectionMask result{left,top,right-left+1,bottom-top+1,{}};result.mask.resize(std::size_t(result.width)*result.height);for(auto point:points)result.mask[std::size_t(point.y-top)*result.width+point.x-left]=1;return result;
}
// Only the integer translation branch of transformSymmetrySelection, with a pressed region.
inline std::optional<SelectionMask> translateSymmetrySelection(const SelectionMask& selection,SymmetryPixel start,SymmetryPixel delta,int width,int height,SymmetryAxes axes,SymmetryCenter center,bool clipToCanvas=true){
 const std::int64_t dx=std::int64_t(selection.x)+delta.x,dy=std::int64_t(selection.y)+delta.y;
 auto raster=!std::getenv("MOONSPRITE_SYMMETRY_RASTER_REFERENCE")&&dx>=INT_MIN&&dx<=INT_MAX&&dy>=INT_MIN&&dy<=INT_MAX?SymmetrySelectionRaster::prepare(SelectionMask{int(dx),int(dy),selection.width,selection.height,{}},width,height,axes,center,clipToCanvas):std::optional<SymmetrySelectionRaster>{};
 int left=0,top=0,right=-1,bottom=-1;bool found=false;SelectionMask out;bool fill=false;auto append=[&](SymmetryPixel p){if(raster){raster->add(p);found=true;return;}if(fill){out.mask[std::size_t(p.y-top)*out.width+p.x-left]=1;return;}if(!found){left=right=p.x;top=bottom=p.y;found=true;}else{left=std::min(left,p.x);top=std::min(top,p.y);right=std::max(right,p.x);bottom=std::max(bottom,p.y);}};
 const SymmetryPointOrbit orbit(width,height,axes,center,clipToCanvas);
 const bool pressed=symmetryUsesPressedRegion(axes,center)&&selectionContains(selection,start.x,start.y);const int sector=symmetryPressedSector(start,axes,center);
 auto collect=[&](bool region){for(int y=selection.y;y<selection.y+selection.height;++y)for(int x=selection.x;x<selection.x+selection.width;++x){if(!selectionContains(selection,x,y))continue;if(region){if(symmetryPressedSector({x,y},axes,center)!=sector)continue;}else{const int tx=x+delta.x,ty=y+delta.y;if(clipToCanvas&&(tx<0||ty<0||tx>=width||ty>=height))continue;const bool representative=orbit.all({x,y},[&](auto p){return !(selectionContains(selection,p.x,p.y)&&p.y*width+p.x<y*width+x);});if(!representative)continue;}orbit.visit({x+delta.x,y+delta.y},append);}};
 bool usePressed=pressed;if(usePressed)collect(true);if(!found){usePressed=false;collect(false);}if(!found)return {};if(raster)return raster->finish();out={left,top,right-left+1,bottom-top+1,{}};out.mask.resize(std::size_t(out.width)*out.height);fill=true;collect(usePressed);return out;
}
inline bool symmetryAxisDragAllowed(bool locked,bool ctrlHeld){return !locked||ctrlHeld;}
}
