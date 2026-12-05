#pragma once
#include "native_ui_motion_widgets.h"
namespace moon::ui_motion {
// Static API retained for existing content call sites; no animation state/timer.
class ContentEntrance final:public ui::Property {
public:
 explicit ContentEntrance(const char* key):ui::Property(key){}
 static std::shared_ptr<ContentEntrance> find(ui::Widget&,const char*){return {};}
 static std::shared_ptr<ContentEntrance> sync(ui::Widget&,const char*,const std::u32string&,gfx::Rect,Time=Clock::now()){return {};}
 double progress(Time=Clock::now())const{return 1;}
 bool running(Time=Clock::now())const{return false;}
 template<class Draw>static void paint(ui::Widget&,const char*,const std::u32string&,gfx::Rect,ui::Graphics&,const Draw& draw,Time=Clock::now()){draw();}
};
}
