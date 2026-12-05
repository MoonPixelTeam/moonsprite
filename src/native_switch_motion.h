#pragma once
#include "native_widgets.h"
#include "native_ui_motion_widgets.h"
namespace moon::ui_motion {
// Retained call signature; switches always draw the complete static skin patch.
inline double switchThumbOffset(ui::Widget&,bool on,Time=Clock::now()){return on?9:0;}
inline bool drawSwitchMotion(ui::Widget&,const Skin&,ui::Graphics&,gfx::Rect,bool,bool,int,Time=Clock::now()){return false;}
}
