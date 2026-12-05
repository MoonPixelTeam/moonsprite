#pragma once
#include "panel_docking.h"
#include "gfx/region.h"
namespace moon {
struct NativeColumnClip {gfx::Region region;bool subtracted=false;};
// Exact existing Editor::clipColumn subtraction, shared by source painting and
// transient canvas visibility. Transparent entrances retain their underlay.
template<class Focus,class Transparent>
NativeColumnClip nativeColumnClip(const panels::Model& model,const panels::Geometry& geometry,int id,gfx::Rect damage,int scale,const Focus& focus,const Transparent& transparent){
 NativeColumnClip result{gfx::Region(damage),false};const int own=id<0?-1:model.groupOf(id);
 for(int other=0;other<panels::columnCount;++other){if(!geometry.shown[other]||other==id)continue;const int group=model.groupOf(other);if(model.groups[group].dock!=panels::Dock::Floating||group==own)continue;
  if(own>=0&&model.groups[own].dock==panels::Dock::Floating&&(focus(other)<focus(id)||(focus(other)==focus(id)&&group<own)))continue;
  if(transparent(other))continue;const auto r=geometry.panel[other];const gfx::Rect box(r.x*scale,r.y*scale,r.w*scale,r.h*scale);
  if(box.intersects(damage)){result.region-=gfx::Region(box);result.subtracted=true;}
 }return result;
}
}
