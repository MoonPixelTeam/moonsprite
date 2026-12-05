#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <iomanip>
#include <istream>
#include <ostream>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
namespace moon::popup_sizes {
inline constexpr std::array<int,6> columns{0,1,2,3,11,12};
// Half legacy CSS pixels, like the existing native popup defaults. Zero means
// that dimension was not remembered. Retain oversize data until a viewport exists.
struct Size {double width=0,height=0;};
using Values=std::array<Size,14>;
inline void write(std::ostream& out,const Values& values){out<<"popup-sizes-v2\n"<<std::setprecision(17);for(int id:columns)out<<id<<' '<<values[id].width<<' '<<values[id].height<<'\n';}
inline Values read(std::istream& in){std::string version;if(!(in>>version)||(version!="popup-sizes-v1"&&version!="popup-sizes-v2"))throw std::runtime_error("Invalid popup sizes");Values values{};std::set<int> seen;for(int n=0;n<6;++n){int id;double w,h;if(!(in>>id>>w>>h)||std::find(columns.begin(),columns.end(),id)==columns.end()||!seen.insert(id).second||!std::isfinite(w)||!std::isfinite(h)||w<0||h<0||(version=="popup-sizes-v1"&&(w>8192||h>8192||w!=std::floor(w)||h!=std::floor(h))))throw std::runtime_error("Invalid popup size");values[id]={w,h};}if(!(in>>std::ws).eof())throw std::runtime_error("Trailing popup size data");return values;}
inline Size defaults(int id){return id==2?Size{380,260}:id==3?Size{180,190}:id==11?Size{210,260}:id==12?Size{190,240}:Size{180,260};}
inline std::pair<int,int> resolve(Size saved,int id,int viewportWidth,int viewportHeight,int areaWidth,int areaHeight){
 const auto initial=defaults(id);
 auto dimension=[](double stored,double fallback,int viewport,int area,int minimum){
  const double start=std::max(double(minimum),std::min(fallback,double(viewport)-6));
  // Actual loadFloatingPosition: implausibly large remembered dimensions use
  // the initial dimension; other stored dimensions clamp to viewport - 12 CSS px.
  const double loaded=stored<=0||stored>viewport*1.25?start:std::max(double(minimum),std::min(double(viewport)-6,stored));
  // Native popup lives in the work area. Keep its existing containment margin.
  return int(std::lround(std::max(double(minimum),std::min(loaded,double(area)-12))));
 };
 return {dimension(saved.width,initial.width,viewportWidth,areaWidth,90),dimension(saved.height,initial.height,viewportHeight,areaHeight,60)};
}
}
