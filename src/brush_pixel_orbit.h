#pragma once
#include "symmetry_model.h"
#include "tile_repeat.h"
#include <array>
#include <cassert>
#include <cstdlib>

namespace moon {
// Legacy symmetryPoints preserves first-seen transformed points, then brush
// tiling wraps them. In particular distinct orbit points that wrap to the same
// destination must still visit it twice for image/ink coverage semantics.
class BrushPixelOrbit {
 const std::vector<SymmetryMatrix>& matrices_;
 SymmetryAxes axes_;SymmetryCenter center_;int width_,height_;
 repeat::Mode repeat_;bool reference_;
 static int wrap(int value,int size){if(value>=0&&value<size)return value;const int remainder=value%size;return remainder<0?remainder+size:remainder;}
public:
 BrushPixelOrbit(int width,int height,SymmetryAxes axes,SymmetryCenter center,repeat::Mode repeat):
  matrices_(symmetryMatrices(axes)),axes_(axes),center_(center),width_(width),height_(height),repeat_(repeat),
  reference_(std::getenv("MOONSPRITE_PIXEL_ORBIT_REFERENCE")!=nullptr) {}
 template<class Paint> void visit(SymmetryPixel point,const Paint& paint)const {
  if(reference_){auto points=symmetryPoints(point,width_,height_,axes_,center_,repeat_==repeat::Mode::Off);
   for(auto p:points){const auto local=repeat::wrap({double(p.x),double(p.y)},width_,height_,repeat_);p={int(local.x),int(local.y)};if(p.x>=0&&p.y>=0&&p.x<width_&&p.y<height_)paint(p);}return;
  }
  // The enabled square-symmetry group has at most eight matrices.
  assert(matrices_.size()<=8);std::array<SymmetryPixel,8> seen;std::size_t count=0;
  const double dx=point.x+.5-center_.x,dy=point.y+.5-center_.y;
  for(std::size_t i=0;i<matrices_.size();++i){const auto m=matrices_[i];
   SymmetryPixel p=i?SymmetryPixel{int(std::floor(center_.x+m.xx*dx+m.xy*dy)),int(std::floor(center_.y+m.yx*dx+m.yy*dy))}:point;
   if(repeat_==repeat::Mode::Off&&(p.x<0||p.y<0||p.x>=width_||p.y>=height_))continue;
   bool duplicate=false;for(std::size_t n=0;n<count;++n)if(seen[n].x==p.x&&seen[n].y==p.y){duplicate=true;break;}
   if(duplicate)continue;seen[count++]=p;
   if(repeat::includesX(repeat_)&&width_>0)p.x=wrap(p.x,width_);
   if(repeat::includesY(repeat_)&&height_>0)p.y=wrap(p.y,height_);
   if(p.x>=0&&p.y>=0&&p.x<width_&&p.y<height_)paint(p);
  }
 }
};
}
