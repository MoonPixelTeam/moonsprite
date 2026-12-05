#pragma once
#include "symmetry_model.h"
#include "tile_repeat.h"
namespace moon {
struct SymmetrySegment {SymmetryCenter start,end;};
// legacy symmetry.ts::symmetryAxisSegment, including degenerate-corner rejection.
inline std::optional<SymmetrySegment> symmetryAxisSegment(SymmetryAxis axis,int width,int height,SymmetryCenter pivot){
 const double w=width,h=height;
 if(axis==SymmetryAxis::Horizontal)return pivot.y<0||pivot.y>h?std::nullopt:std::optional<SymmetrySegment>{{{0,pivot.y},{w,pivot.y}}};
 if(axis==SymmetryAxis::Vertical)return pivot.x<0||pivot.x>w?std::nullopt:std::optional<SymmetrySegment>{{{pivot.x,0},{pivot.x,h}}};
 std::vector<SymmetryCenter> points;auto add=[&](double x,double y){constexpr double epsilon=1e-6;if(x< -epsilon||y< -epsilon||x>w+epsilon||y>h+epsilon)return;const SymmetryCenter p{std::clamp(x,0.,w),std::clamp(y,0.,h)};for(auto candidate:points)if(std::abs(candidate.x-p.x)<epsilon&&std::abs(candidate.y-p.y)<epsilon)return;points.push_back(p);};
 if(axis==SymmetryAxis::DiagonalDown){const double offset=pivot.y-pivot.x;add(0,offset);add(w,w+offset);add(-offset,0);add(h-offset,h);}else{const double sum=pivot.x+pivot.y;add(0,sum);add(w,sum-w);add(sum,0);add(sum-h,h);}
 if(points.size()<2)return {};std::sort(points.begin(),points.end(),[](auto a,auto b){return a.x<b.x||(a.x==b.x&&a.y<b.y);});return SymmetrySegment{points.front(),points.back()};
}
inline double symmetrySegmentDistance(SymmetryCenter p,const SymmetrySegment& segment){const double dx=segment.end.x-segment.start.x,dy=segment.end.y-segment.start.y,length=dx*dx+dy*dy;if(length==0)return std::hypot(p.x-segment.start.x,p.y-segment.start.y);const double ratio=std::clamp(((p.x-segment.start.x)*dx+(p.y-segment.start.y)*dy)/length,0.,1.);return std::hypot(p.x-(segment.start.x+ratio*dx),p.y-(segment.start.y+ratio*dy));}
// canvas-symmetry-move uses the same continuous local point mapper as hit.
// No mapped point leaves the preview unchanged until a subsequent valid event.
inline std::optional<SymmetryCenter> symmetryDragCenter(SymmetryCenter center,SymmetryAxis axis,SymmetryCenter pointer,int width,int height,repeat::Mode mode){
 const auto mapped=repeat::map({pointer.x,pointer.y},width,height,mode);if(!mapped)return {};
 return moveSymmetryCenter(center,axis,{mapped->local.x,mapped->local.y},width,height);
}
// useCanvasSymmetryControls: locked gate, center first, finite segments in stable order.
// Point mapping belongs to the existing tile-repeat policy; physical display to
// continuous document coordinates is supplied by the native canvas transform.
inline std::optional<SymmetryAxis> symmetryAxisHit(SymmetryCenter point,int width,int height,SymmetryAxes axes,SymmetryCenter center,double zoom,int thickness,bool locked,bool ctrl,repeat::Mode mode=repeat::Mode::Off){
 if(!symmetryAxisDragAllowed(locked,ctrl)||!symmetryHas(axes))return {};
 const auto mapped=repeat::map({point.x,point.y},width,height,mode);if(!mapped)return {};point={mapped->local.x,mapped->local.y};
 if(std::hypot(point.x-center.x,point.y-center.y)<=std::max(.35,9/zoom))return SymmetryAxis::Center;
 const double radius=std::max(.25,std::max(7.,thickness/2.+4)/zoom);double best=radius;std::optional<SymmetryAxis> hit;
 const bool enabled[]{axes.horizontal||axes.rotational,axes.vertical||axes.rotational,axes.diagonalUp,axes.diagonalDown};
 for(int i=0;i<4;++i){if(!enabled[i])continue;const auto axis=SymmetryAxis(i);const auto segment=symmetryAxisSegment(axis,width,height,center);if(!segment)continue;const double distance=symmetrySegmentDistance(point,*segment);if(distance<=radius&&(!hit||distance<best)){hit=axis;best=distance;}}
 return hit;
}
}
