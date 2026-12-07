#pragma once
#include "raster_memory.h"
#include "basic_brush_stamp.h"
#include "image_brush.h"
#include "raster_geometry.h"
#include "raster_pixel_edit.h"
#include "symmetry_model.h"
#include <map>
namespace moon {
// Actual canvas-render-brush-path drawBrushPathPreview: sample destinations
// once, reverse intrinsic paint stamps, and keep resource mapping in the owner.
template<class Emit> void visitGeometricBrushPreview(const std::vector<SelectionPoint>& points,BrushOptions brush,const PatternBrush* image,double angle,int width,int height,SymmetryAxes axes,SymmetryCenter center,const std::optional<SelectionMask>& selection,Emit emit,bool solidRuns=true){
 if(points.empty()||width<1||height<1)return;if(!std::isfinite(angle))throw std::invalid_argument("Invalid geometric brush angle");
 brush.size=std::clamp(brush.size,1,64);const auto footprint=selectionBrushFootprint(brush,angle);const auto stamp=image?std::optional<ImageBrushStamp>{prepareImageBrushStamp(*image,brush.size,angle)}:std::nullopt;
 const int sw=stamp?stamp->width:footprint.width,sh=stamp?stamp->height:footprint.height,spacing=brush.shape==BrushShape::Line?1:std::max(1,std::max(sw,sh)/16);
 std::vector<SelectionPoint> centers;centers.reserve(points.size());int since=0;for(std::size_t i=0;i<points.size();++i){if(i)++since;if(i&&i+1<points.size()&&since<spacing)continue;centers.push_back(points[i]);since=0;}
 const bool exact=brush.shape==BrushShape::Round||(brush.shape==BrushShape::Square&&std::fmod(angle,90.)==0)||(brush.shape==BrushShape::Line&&std::fmod(angle,360.)==0);
 if(solidRuns&&!image&&!brush.dither&&exact&&symmetryMatrices(axes).size()==1){
  std::map<int,std::vector<std::pair<int,int>>> rows;std::size_t intervals=0;
  for(auto p:centers)for(auto row:footprint.spans){const auto y=std::int64_t(p.y)-sh/2+row.y;if(y<0||y>=height)continue;const int left=int(std::max<std::int64_t>(0,std::int64_t(p.x)-sw/2+row.left)),right=int(std::min<std::int64_t>(width-1,std::int64_t(p.x)-sw/2+row.right));if(left<=right){if(++intervals>16*1024*1024)throw std::length_error("Brush preview spans exceed pixel budget");rows[int(y)].push_back({left,right});}}
  auto visit=[&](int y,int left,int right){for(int x=left;x<=right;++x)if(!selection||selectionContains(selection,x,y))emit(x,y,255,std::optional<std::uint32_t>{},false);};
  for(auto& [y,row]:rows){std::sort(row.begin(),row.end());int left=row.front().first,right=row.front().second;for(std::size_t i=1;i<row.size();++i)if(row[i].first<=right+1)right=std::max(right,row[i].second);else{visit(y,left,right);left=row[i].first;right=row[i].second;}visit(y,left,right);}return;
 }
 const std::uint64_t count=std::uint64_t(width)*height;if(count>raster_memory::byteLimit())throw std::length_error("Brush preview coverage exceeds pixel budget");std::vector<unsigned char> seen(std::size_t(count),0);
 std::optional<ImageBrushPatternSampler> pattern;if(image&&brush.imagePaintMode!=PatternPaintMode::Paint)pattern.emplace(*image,brush.imagePaintMode,points.front().x,points.front().y,brush.size);
 const bool overwrite=image&&image->intrinsicSize&&!pattern;if(overwrite)std::reverse(centers.begin(),centers.end());
 auto sample=[&](int x,int y,int coverage,std::optional<std::uint32_t> color){for(auto p:symmetryPoints({x,y},width,height,axes,center)){if(selection&&!selectionContains(selection,p.x,p.y))continue;const auto i=std::size_t(p.y)*width+p.x;if(seen[i])continue;seen[i]=1;emit(p.x,p.y,coverage,color,overwrite);}};
 for(auto p:centers)if(stamp){const auto& active=pattern?pattern->at(p.x,p.y,brush.size,angle):*stamp;for(auto s:active.samples)sample(raster::coordinate(std::int64_t(p.x)-active.width/2+s.x),raster::coordinate(std::int64_t(p.y)-active.height/2+s.y),s.coverage,s.color);}else for(auto row:footprint.spans)for(int x=row.left;x<=row.right;++x){const int px=raster::coordinate(std::int64_t(p.x)-sw/2+x),py=raster::coordinate(std::int64_t(p.y)-sh/2+row.y);if(brushDitherContains(brush,px,py))sample(px,py,255,{});}
}
inline std::uint32_t geometricPreviewColor(std::uint32_t base,std::uint32_t paint,int coverage,BrushOptions brush,bool overwrite){
 const int effective=int(std::floor(coverage*std::clamp(brush.opacity,0,100)/100.+.5));const auto stamp=resolveInkStampColor(brush.ink,paint,effective,100);
 if(brush.ink!=InkMode::Simple)return applyInkColor(brush.ink,base,stamp);if(overwrite)return stamp;
 if(effective<255||((paint>>24)>0&&(paint>>24)<255))return !(base>>24)&&!(stamp>>24)?0:raster::selectionRgbaOver(base,stamp);return paint;
}
}
