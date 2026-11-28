#pragma once
#include <algorithm>
#include <cmath>
#include <vector>
namespace moon {
inline bool shouldRenderPixelGrid(double zoom){return std::isfinite(zoom)&&zoom>=8;}
inline std::vector<int> pixelGridLines(double origin,double physicalScale,int pixels,int clipFrom,int clipTo){
 std::vector<int> result;if(!std::isfinite(physicalScale)||physicalScale<=0||pixels<0||clipTo<clipFrom)return result;
 const double from=std::ceil((clipFrom-origin)/physicalScale),to=std::floor((clipTo-origin)/physicalScale);if(from>pixels||to<0)return result;
 const int first=int(std::max(0.,from)),last=int(std::min(double(pixels),to));
 for(int i=first;i<=last;++i)result.push_back(int(std::floor(origin+i*physicalScale+.5)));return result;
}
}
