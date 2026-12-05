#pragma once
#include "native_widgets.h"
#include "brush_dynamics.h"
#include "ui/paint_event.h"
namespace moon {
class BrushDynamicsChart final:public ui::Widget {
 const Skin& skin_;const PixelFont& font_;std::function<dynamics::Mapping()> mapping_;std::function<dynamics::Input()> input_;
public:
 BrushDynamicsChart(const Skin& s,const PixelFont& f,std::function<dynamics::Mapping()> m,std::function<dynamics::Input()> in):ui::Widget(ui::kGenericWidget),skin_(s),font_(f),mapping_(m),input_(in){setTransparent(true);}
 void onPaint(ui::PaintEvent& ev)override{auto& g=*ev.graphics();UiPaintScale scale(g);const auto r=uiLogical(clientBounds());g.fillRect(skin_["background"],r);auto m=mapping_();const auto in=input_();const bool available=m.sensor==dynamics::Sensor::Speed||(m.sensor==dynamics::Sensor::Pressure&&in.pressureAvailable);const int chartH=std::max(1,r.h-18);for(int x=0;x<r.w;++x){double t=double(x)/std::max(1,r.w-1);if(m.inverse)t=1-t;const int y=r.y+chartH-1-dynamics::rounded(dynamics::curveValue(m.curve,t)*(chartH-1));g.fillRect(skin_["text"],{r.x+x,y,1,1});}const double value=m.sensor==dynamics::Sensor::Pressure?in.pressure*100:in.speed;const auto text=available?unicodeText(std::to_string(dynamics::rounded(value))+(m.sensor==dynamics::Sensor::Pressure?"%":" px/s")):U"传感器未活动";font_.draw(g,text,r.x,r.y+chartH+3,skin_["text"]);if(available&&m.sensor!=dynamics::Sensor::None){const int x=r.x+dynamics::rounded(std::clamp(value/(m.sensor==dynamics::Sensor::Speed?4000:100),0.,1.)*(r.w-1));g.fillRect(gfx::rgba(230,0,255,255),{x,r.y,1,chartH});}}
};
}
