#pragma once
#include "brush.h"

namespace moon {
// Prepare the fixed source/coverage of legacy tools-brush uniformCoverage.
// Transparent destinations need no division. With an opaque destination,
// round((src*a + dst*(255-a))/255) is exact: an odd denominator has no ties.
// Other destination alphas retain the original floating-point compositor.
class SolidBrushInk {
  std::uint32_t color_;
  InkMode ink_;
  int opacity_,coverage_,alpha_,inverse_;
  unsigned red_,green_,blue_;
public:
  SolidBrushInk(std::uint32_t color,int opacity,InkMode ink):
    color_(color),ink_(ink),opacity_(std::clamp(opacity,0,100)),
    coverage_(int(std::lround(255*opacity_/100.0))),
    alpha_(int(std::lround((color>>24)*coverage_/255.0))),inverse_(255-alpha_),
    red_((color&255)*alpha_),green_(((color>>8)&255)*alpha_),blue_(((color>>16)&255)*alpha_) {}
  std::uint32_t operator()(std::uint32_t base)const {
    if(ink_==InkMode::CopyAlphaColor)return color_;
    if(!coverage_)return base;
    if(ink_==InkMode::LockAlpha&&(!alpha_||!(base>>24)))return base;
    std::uint32_t value;
    if(!(color_>>24))value=coverage_==255?0:(base&0xffffff)|
      (std::uint32_t(std::lround((base>>24)*(1-coverage_/255.0)))<<24);
    else if(alpha_==255)value=color_;
    else if(!alpha_)value=color_&0xffffff;
    else if(!(base>>24))value=(color_&0xffffff)|(std::uint32_t(alpha_)<<24);
    else if((base>>24)==255)value=0xff000000u|
      ((red_+(base&255)*inverse_+127)/255)|
      (((green_+((base>>8)&255)*inverse_+127)/255)<<8)|
      (((blue_+((base>>16)&255)*inverse_+127)/255)<<16);
    else value=brushComposite(base,color_,opacity_);
    return ink_==InkMode::LockAlpha?(value&0xffffff)|(base&0xff000000):value;
  }
};
}
