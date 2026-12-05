#pragma once
#include "canvas_renderer.h"
#include "gradient_model.h"
#include "ui/graphics.h"
#include "ui/paint.h"
#include "gfx/path.h"
namespace moon::editor {
// canvas-render-gradient.ts final guide pass. Geometry stays owned by the
// existing gradient model; these coordinates are physical display pixels.
inline void drawGradientGuide(ui::Graphics& g,const GradientSpec& spec,const VirtualCanvasRect& canvas,double zoom,gfx::Color color,bool visible,bool pending){
 if(!visible&&!pending)return;
 auto x=[&](double n){return float(canvas.x+(n+.5)*zoom);};auto y=[&](double n){return float(canvas.y+(n+.5)*zoom);};
 ui::Paint paint(color);paint.style(ui::Paint::Stroke);paint.strokeWidth(1);paint.antialias(true);gfx::Path path;
 const auto geometry=resolveGradientGeometry(spec);
 if(spec.radial){const float cx=x(geometry.center.x),cy=y(geometry.center.y),rx=float(std::max(.5,geometry.radiusX*zoom)),ry=float(std::max(.5,geometry.radiusY*zoom));path.skPath().addOval(SkRect::MakeLTRB(cx-rx,cy-ry,cx+rx,cy+ry));SkMatrix rotation;rotation.setRotate(float(spec.angle),cx,cy);path.skPath().transform(rotation);}
 else path.moveTo(x(spec.start.x),y(spec.start.y)).lineTo(x(spec.end.x),y(spec.end.y));
 g.drawPath(path,paint);paint.style(ui::Paint::Fill);
 auto marker=[&](TransformPoint at){gfx::Path mark;mark.skPath().addRect(SkRect::MakeXYWH(x(at.x)-2,y(at.y)-2,5,5));g.drawPath(mark,paint);};
 if(spec.radial){marker(geometry.center);if(pending)marker(spec.end);}else{marker(spec.start);marker(spec.end);}
}
}
