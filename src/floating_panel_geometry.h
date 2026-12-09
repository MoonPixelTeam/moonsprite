#pragma once
#include "panel_docking.h"
#include "ui_scale.h"
#include "gfx/rect.h"
#include <algorithm>
#include <cmath>
namespace moon::editor {
// Cache layout in owner-relative physical pixels. Window::offsetWidgets moves
// a complete subtree without calling onResize, so cached screen coordinates
// cannot be used for a later partial repaint or child layout.
class LocalWidgetRect {
 gfx::Rect local_;
public:
 void assign(gfx::Rect physical,gfx::Point ownerOrigin){local_=physical.offset(-ownerOrigin);}
 gfx::Rect at(gfx::Point ownerOrigin)const{return gfx::Rect(local_).offset(ownerOrigin);}
 gfx::Rect local()const{return local_;}
 bool isEmpty()const{return local_.isEmpty();}
};
// ModalShell.initialModalPosition: center, or the 75%-of-stage right position.
inline gfx::Rect initialDialogBounds(gfx::Rect area,gfx::Rect stage,gfx::Size size,bool right,int margin){
 const int width=std::min(size.w,std::max(1,area.w-2*margin)),height=std::min(size.h,std::max(1,area.h-2*margin));
 const int center=right?int(std::lround(stage.x+stage.w*.75)):area.x+area.w/2;
 return {std::clamp(center-width/2,area.x+margin,std::max(area.x+margin,area.x2()-width-margin)),area.y+std::max(margin,(area.h-height)/2),width,height};
}
inline int panelResizeEdges(gfx::Rect rect,gfx::Point point) {

  if(!rect.contains(point))return 0;

  const int edge=3*uiScale;

  return (point.x<rect.x+edge?1:0)|(point.x>=rect.x2()-edge?2:0)|

         (point.y<rect.y+edge?4:0)|(point.y>=rect.y2()-edge?8:0);

}

inline const char* panelResizeCursor(int edges) {

  if((edges&1 && edges&4) || (edges&2 && edges&8))return "nwse-resize";

  if((edges&1 && edges&8) || (edges&2 && edges&4))return "nesw-resize";

  return edges&3?"ew-resize":edges&12?"ns-resize":"default";

}

// floating-panel.tsx: anchored E/S/W/N arithmetic and minimum-size gates.

inline gfx::Rect resizedPanel(gfx::Rect start,gfx::Point delta,int edges,gfx::Rect viewport,gfx::Size minimum) {

  auto next=start;const int minWidth=std::min(minimum.w,viewport.w),minHeight=std::min(minimum.h,viewport.h);

  if(edges&2)next.w=std::max(minWidth,std::min(start.w+delta.x,viewport.x2()-start.x));

  if(edges&8)next.h=std::max(minHeight,std::min(start.h+delta.y,viewport.y2()-start.y));

  if(edges&1){next.w=std::max(minWidth,std::min(start.w-delta.x,start.x2()-viewport.x));next.x=start.x2()-next.w;}

  if(edges&4){next.h=std::max(minHeight,std::min(start.h-delta.y,start.y2()-viewport.y));next.y=start.y2()-next.h;}

  return next;

}

}
