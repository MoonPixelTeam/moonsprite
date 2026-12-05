#pragma once
#include "selection_tools.h"
namespace moon {
// tools-brush paintBrush geometryAngle and brushStampDimensions. Reuse the
// existing exact legacy trig and 16-entry solidBrushPreviewRowSpans cache.
inline double basicBrushGeometryAngle(BrushOptions brush,double angle){return brush.size<=1||brush.shape==BrushShape::Round||std::abs(std::fmod(angle,360.))<.0001?0:angle;}
inline int basicBrushExtent(BrushOptions brush,double angle){brush.size=std::clamp(brush.size,1,64);angle=basicBrushGeometryAngle(brush,angle);if(!angle||brush.shape!=BrushShape::Square)return brush.size;const auto [c,s]=legacyBrushRotationTrig(angle);return std::max(1,int(std::ceil(brush.size*(std::abs(c)+std::abs(s))-1e-9)));}
// Document's existing stamp storage uses size/2 as its anchor. Translate the
// legacy rotated spans into that space once, without changing pixel storage,
// ink/coverage/history or allocating a padded bitmap for every stamp.
inline std::vector<BrushSpan> basicBrushSpans(BrushOptions brush,double angle){angle=basicBrushGeometryAngle(brush,angle);if(!angle)return brushSpans(brush);auto footprint=selectionBrushFootprint(brush,angle);const int dx=brush.size/2-footprint.width/2,dy=brush.size/2-footprint.height/2;for(auto& row:footprint.spans){row.y+=dy;row.left+=dx;row.right+=dx;}return std::move(footprint.spans);}
inline bool rotatedLineNeedsBridge(BrushOptions brush,double angle){return brush.shape==BrushShape::Line&&brush.size>1&&std::abs(std::fmod(angle,180.))>=.0001;}
template<class Stamp> inline void visitRotatedBrushLine(int ax,int ay,int bx,int by,int reach,bool image,BrushOptions brush,double angle,int width,int height,Stamp stamp,bool unbounded=false,std::optional<std::pair<std::int64_t,std::int64_t>> bounds={}){
 if(!rotatedLineNeedsBridge(brush,angle)){visitBrushLine(ax,ay,bx,by,reach,image,brush.shape==BrushShape::Line,width,height,stamp,unbounded,bounds);return;}
 // continuousLinePointsWithFixForLineBrush inserts the cardinal X step before
 // a diagonal Y step. Retain native bounded traversal and input direction.
 const bool steep=std::abs(std::int64_t(by)-ay)>std::abs(std::int64_t(bx)-ax);
 if(steep){std::swap(ax,ay);std::swap(bx,by);}const bool reversed=ax>bx;
 if(reversed){std::swap(ax,bx);std::swap(ay,by);}
 const std::uint64_t span=std::int64_t(bx)-ax;
 if(!span){if(steep)stamp(ay,ax);else stamp(ax,ay);return;}
 const auto delta=std::int64_t(by)-ay;const std::uint64_t slope=std::abs(delta);
 const auto first=unbounded?std::int64_t(ax):std::max<std::int64_t>(bounds?bounds->first:-std::int64_t(reach),ax);
 const auto last=unbounded?std::int64_t(bx):std::min<std::int64_t>(bounds?bounds->second:std::int64_t(steep?height:width)+reach-1,bx);
 std::optional<SelectionPoint> previous;
 for(auto cursor=first;cursor<=last;++cursor){const auto major=reversed?last-(cursor-first):cursor;
  const std::uint64_t offset=major-std::int64_t(ax);
  // Continuous line uses >=/<=, whereas ordinary raster uses >/<.
  // Reverse ties must therefore be complementary in normalized major space.
  const auto step=(offset*slope+(reversed?(span-1)/2:span/2))/span;
  const int minor=int(std::int64_t(ay)+(delta<0?-std::int64_t(step):std::int64_t(step)));
  const int x=steep?minor:int(major),y=steep?int(major):minor;
  if(previous&&x!=previous->x&&y!=previous->y)stamp(x,previous->y);
  stamp(x,y);previous=SelectionPoint{x,y};
 }
}
}
