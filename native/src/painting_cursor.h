#pragma once
#include "gfx/rect.h"
#include <algorithm>
#include <cmath>
#include <string>
#include <optional>
#include <cstdint>
namespace moon {
// Legacy scaledCursorUrl Canvas nearest sampling: destination centers; an
// exact source-pixel boundary belongs to the preceding pixel.
inline int cursorSourceCoordinate(int coordinate,int original,int scaled){return std::clamp(int(std::ceil((coordinate+.5)*original/std::max(1,scaled)))-1,0,std::max(0,original-1));}
// canvas-pen-cursor-state.ts: descriptors are independent of the view matrix.
struct PaintingCursorPlan {
 enum Shape {Cross,Dot,PixelCross};
 bool visible=false,native=false;std::optional<std::uint32_t> color;Shape shape=Cross;gfx::RectF target;
};
inline PaintingCursorPlan paintingCursorPlan(const std::string& role,int shape,double scale,bool local,bool selectionPointer,float x,float y,int interfaceScale){
 const bool selection=role=="crosshair"||role=="selection-black"||role=="selection-white"||role.rfind("custom-crosshair:",0)==0;
 const bool adaptive=selection||role=="pencil-black"||role=="pencil-white";
 PaintingCursorPlan result;if(!adaptive||(selection&&!selectionPointer&&local))return result;
 scale=std::clamp(scale,1.,4.);result.visible=true;
 result.shape=(!selection||selectionPointer)?PaintingCursorPlan::Shape(std::clamp(shape,0,2)):PaintingCursorPlan::Cross;
 // DOM dot CSS units are scaled by the interface; image descriptors divide
 // out that scale first. Keep that observable difference from the real source.
 const float factor=float(scale)*(result.shape==PaintingCursorPlan::Dot?std::max(1,interfaceScale):1);
 const float size=(result.shape==PaintingCursorPlan::Dot?3:32)*factor;
 const float hotspot=(result.shape==PaintingCursorPlan::Dot?1.5f:15.f)*factor;
 result.target={x-hotspot,y-hotspot,size,size};return result;
}
}
