#include "native_tooltip_check.h"
#include "native_tooltip_policy.h"
#include "native_tooltip_content.h"
#include "native_widgets.h"
#include "theme_atlas.h"
#include "ui_frame_capture.h"
#include "ui/widget.h"
#include "ui/tooltips.h"
#include "ui/manager.h"
#include "ui/message.h"
#include "ui/paint_event.h"
#include "ui/graphics.h"
#include "ui/display.h"
#include "os/os.h"
#include "os/sampling.h"
#include <chrono>
#include <thread>
#include <fstream>
#include <stdexcept>
namespace moon {
void checkNativeTooltipPolicy(ui::Widget& owner,const std::filesystem::path& output){
 auto require=[](bool ok,const char* why){if(!ok)throw std::runtime_error(why);};
 const bool original=tooltips::enabled();struct Restore{bool enabled;~Restore(){tooltips::setEnabled(enabled);}}restore{original};
 auto manager=ui::Manager::getDefault();
 auto tip=[&]()->ui::TipWindow*{for(auto widget:manager->children())if(auto window=dynamic_cast<ui::TipWindow*>(widget);window&&window->isVisible())return window;return nullptr;};
 auto pump=[&](int milliseconds){const auto until=std::chrono::steady_clock::now()+std::chrono::milliseconds(milliseconds);do{ui::Timer::pollTimers();manager->dispatchMessages();std::this_thread::sleep_for(std::chrono::milliseconds(8));}while(std::chrono::steady_clock::now()<until);};
 auto anchor=std::make_unique<ui::Widget>(ui::kGenericWidget);owner.addChild(anchor.get());anchor->setBounds({owner.bounds().x+80,owner.bounds().y+80,40,30});anchor->setTransparent(true);
 ui::TooltipManager first,second;owner.addChild(&first);owner.addChild(&second);
 first.addTooltipFor(anchor.get(),"原生悬浮描述 Native hint");second.addTooltipFor(anchor.get(),"Other window hint");
 auto send=[&](ui::TooltipManager& tips,ui::MessageType type){ui::Message event(type);event.setRecipient(anchor.get());event.setDisplay(owner.display());return tips.sendMessage(&event);};
 tooltips::setEnabled(true);pump(0);send(first,ui::kMouseEnterMessage);pump(280);require(!tip(),"Native title tooltip must retain600ms delay");pump(370);require(tip()&&tip()->text()=="原生悬浮描述 Native hint","Actual native tooltip timer opens text window");
 std::filesystem::create_directories(output);std::ofstream(output/"test-owned.marker")<<"native tooltip policy diagnostic";
 {auto window=tip();const auto r=window->bounds();require(r.w>0&&r.h>0&&r.x>=owner.display()->bounds().x&&r.y>=owner.display()->bounds().y,"Tooltip native viewport placement");auto layer=window->display()->backLayer();const auto prior=layer->surface();auto frame=os::instance()->makeRgbaSurface(layer->surface()->width(),layer->surface()->height());frame->clear();struct SurfaceRestore{ui::UILayerRef layer;os::SurfaceRef surface;~SurfaceRestore(){layer->setSurface(surface);}}surfaceRestore{layer,prior};layer->setSurface(frame);std::vector<ui::Widget*> widgets{window};for(std::size_t i=0;i<widgets.size();++i){auto widget=widgets[i];if(!widget->isVisible())continue;for(auto child:widget->children())widgets.push_back(child);const auto visible=widget->bounds()&r;if(visible.isEmpty())continue;ui::PaintMessage paint(0,visible);widget->sendMessage(&paint);}auto crop=os::instance()->makeRgbaSurface(r.w,r.h);crop->clear();ui::Graphics g(crop);g.drawSurface(frame.get(),r,{0,0,r.w,r.h},os::Sampling(),nullptr);writeSmokeFrame(crop.get(),output/"tooltip.bmp");
 const auto blue=gfx::rgba(41,121,255);require(crop->getPixel(2*uiScale,r.h/2)==blue,"Tooltip must retain the supplied blue background behind its text child");
 // Child-only dirty paints must cover every pixel with blue or text, independent of the underlying canvas.
 for(auto child:window->children())if(child->isVisible()){
   {ui::Graphics erase(frame);erase.fillRect(gfx::rgba(230,20,90),child->bounds());}
   ui::PaintMessage dirty(0,child->bounds());child->sendMessage(&dirty);
   for(int y=child->bounds().y;y<child->bounds().y2();++y)for(int x=child->bounds().x;x<child->bounds().x2();++x){const auto c=frame->getPixel(x,y);require(c==blue||c==gfx::rgba(255,255,255),"Tooltip dirty text repaint exposes canvas through its body");}
 }
 bool white=false;for(int y=0;y<r.h;++y)for(int x=0;x<r.w;++x)white=white||crop->getPixel(x,y)==gfx::rgba(255,255,255);require(white,"Tooltip text must use the supplied white foreground");}
 send(second,ui::kMouseEnterMessage);tooltips::setEnabled(false);require(!tip(),"Disable closes all live tooltip windows immediately");pump(650);require(!tip(),"Disable cancels pending tooltip in other manager");
 {ui::TooltipManager later;owner.addChild(&later);later.addTooltipFor(anchor.get(),"New extension hint");send(later,ui::kMouseEnterMessage);pump(650);require(!tip(),"Managers created while disabled inherit policy");}
 tooltips::setEnabled(true);pump(650);require(!tip(),"Re-enable never resurrects pending old hover");send(first,ui::kFocusEnterMessage);pump(650);require(tip(),"Keyboard focus opens the native title tooltip");send(first,ui::kFocusLeaveMessage);require(!tip(),"Focus departure closes tooltip");
 send(first,ui::kMouseEnterMessage);send(first,ui::kMouseLeaveMessage);pump(650);require(!tip(),"Pointer departure cancels delayed native hint");
 send(first,ui::kMouseEnterMessage);tooltips::setEnabled(false);tooltips::setEnabled(true);pump(650);require(!tip(),"Rapid disable-enable cancels original timer");
 require(first.getTooltipFor(anchor.get())=="原生悬浮描述 Native hint","Disabling preserves registered hint text");
 first.removeTooltipFor(anchor.get());second.removeTooltipFor(anchor.get());
 // Actual shared native renderers supply visible text. Never infer labels
 // from icon names, entry values, or a dirty framebuffer's clipped region.
 const auto assets=output.parent_path()/"assets";PixelFont font((assets/"fonts/fusion-pixel-10px-monospaced-zh_hans.bdf").u8string());auto skin=Skin::load(assets/"dark.skin");skin.assets=loadThemeAtlas(assets/"themes/moonsprite-dark/theme.xml").assets;
 // The pressed material has a deeper fixed shadow. Its middle must never tile that shadow.
 {auto image=os::instance()->makeRgbaSurface(100,20);image->clear();ui::Graphics g(image);skin.draw(g,"button.pressed",{0,0,100,20});const auto center=image->getPixel(50,10);for(int x=4;x<96;++x)require(image->getPixel(x,10)==center,"Pressed wide button repeats inset shadow");}
 {
   PixelButton button(font,skin,U"",[]{});button.iconSkin=&skin;button.icon="icon.plus";button.setBounds({0,0,15*uiScale,15*uiScale});
   auto frame=os::instance()->makeRgbaSurface(15*uiScale,15*uiScale);frame->clear();{ui::Graphics g(frame);ui::PaintEvent e(&button,&g);button.onPaint(e);}
   require(gfx::geta(frame->getPixel(0,7*uiScale))!=0 && gfx::geta(frame->getPixel(14*uiScale,7*uiScale))!=0,"Shared15px icon button was shrunk by pressed border insets");
 }
 // Check translucent material corners against an explicit nonwhite host.
 for(const auto* slot:{"menu_popup","role_button.normal","role_button.hover","entry.normal","column_frame","panel_outer"}){
   const auto& bitmap=*skin.assets.patches.at(slot).bitmap;
   auto rendered=os::instance()->makeRgbaSurface(108,68);const auto host=gfx::rgba(24,48,72);
   {ui::Graphics g(rendered);g.fillRect(host,{0,0,108,68});skin.draw(g,slot,{4,4,100,60});}
   for(int corner=0;corner<4;++corner){const auto source=bitmap.pixels[((corner&2)?bitmap.height-1:0)*bitmap.width+((corner&1)?bitmap.width-1:0)];const int alpha=source>>24;const auto actual=rendered->getPixel((corner&1)?103:4,(corner&2)?63:4);
     for(int channel=0;channel<3;++channel){const int base=24*(channel+1),value=(source>>(8*channel))&255,expected=(value*alpha+base*(255-alpha)+127)/255;const int result=channel==0?gfx::getr(actual):channel==1?gfx::getg(actual):gfx::getb(actual);require(std::abs(result-expected)<=1,"Shared material translucent corner replaced host with white");}
   }
 }
 {
   PixelButton color(font,skin,U"",[]{});color.colorRole=true;color.swatch=0xffffffff; color.setBounds({0,0,100*uiScale,20*uiScale});
   auto image=os::instance()->makeRgbaSurface(color.bounds().w,color.bounds().h);{ui::Graphics g(image);g.fillRect(gfx::rgba(24,48,72),{0,0,image->width(),image->height()});ui::PaintEvent paint(&color,&g);color.onPaint(paint);}
   const auto corner=image->getPixel(0,0);require(gfx::getr(corner)<24&&gfx::getg(corner)<48&&gfx::getb(corner)<72,"White color swatch leaked beneath transparent frame corner");
 }
 PixelButton label(font,skin,U"Save",[]{});owner.addChild(&label);label.setBounds({owner.bounds().x+100,owner.bounds().y+100,300,40});
 auto paint=[&](PixelButton& widget,bool damaged=false){auto frame=os::instance()->makeRgbaSurface(widget.bounds().w,widget.bounds().h);frame->clear();ui::Graphics graphics(frame);if(damaged)graphics.clipRect({0,0,1,1});ui::PaintEvent event(&widget,&graphics);widget.onPaint(event);};
 ui::TooltipManager content;owner.addChild(&content);
 auto enter=[&](ui::Widget& widget){ui::Message event(ui::kMouseEnterMessage);event.setRecipient(&widget);event.setDisplay(owner.display());content.sendMessage(&event);};
 auto leave=[&](ui::Widget& widget){ui::Message event(ui::kMouseLeaveMessage);event.setRecipient(&widget);event.setDisplay(owner.display());content.sendMessage(&event);};
 auto expect=[&](ui::Widget& widget,const std::string& text,bool opens,const char* why){content.addTooltipFor(&widget,text);enter(widget);pump(650);require(bool(tip())==opens,why);leave(widget);content.removeTooltipFor(&widget);};
 paint(label);expect(label,"Save",false,"Repeated native label must not open a tooltip");expect(label,"Save (Ctrl+S)",true,"Shortcut information must remain visible");
 require(tooltips::normalized(U" \tBrush\n size\u00a0\ufeff")==U"Brush size","Legacy ECMAScript tooltip whitespace normalization");label.caption=U"Brush size";paint(label);expect(label,"  Brush\n size ",false,"Normalized repeated label must be suppressed");
 label.caption.clear();label.icon="check";Skin icons;icons.assets.patches["check"]=importSkinPng(assets/"utility-icons/check.png",32);label.iconSkin=&icons;paint(label);expect(label,"Save",true,"Icon explanations are not visible text labels");label.icon.clear();label.iconSkin=nullptr;
 label.caption=U"Opacity";paint(label);expect(label,"Controls layer transparency",true,"Supplementary information must remain visible");
 label.caption=U"Long document name";label.setBounds({label.bounds().x,label.bounds().y,40,40});paint(label);expect(label,"Long document name",true,"Clipped native labels must expose their complete text");label.setBounds({label.bounds().x,label.bounds().y,300,40});paint(label);expect(label,"Long document name",false,"Fitting native labels must suppress duplicate hints");paint(label,true);require(tooltips::redundant(label,U"Long document name"),"Dirty paint clipping must not masquerade as label truncation");
 ui::Widget nested(ui::kGenericWidget);owner.addChild(&nested);nested.setBounds({label.bounds().x,label.bounds().y+60,300,40});PixelButton left(font,skin,U"New",[]{}),right(font,skin,U" layer",[]{});nested.addChild(&left);nested.addChild(&right);left.labelOnly=right.labelOnly=true;left.setBounds({nested.bounds().x,nested.bounds().y,60,40});right.setBounds({nested.bounds().x+60,nested.bounds().y,100,40});paint(left);paint(right);expect(nested,"New layer",false,"Nested visible text joins without decorative icon names");left.setVisible(false);right.setVisible(false);expect(nested,"New layer",true,"Hidden descendants must not suppress explanatory hints");
 label.caption=U"Save";paint(label);content.addTooltipFor(&label,"Save");enter(label);label.caption=U"Different label";paint(label);pump(650);require(tip(),"Delayed native tooltip must re-evaluate current label text");leave(label);content.removeTooltipFor(&label);
 PixelDropdown dropdown(font,skin);owner.addChild(&dropdown);dropdown.setBounds(label.bounds());dropdown.setOptions({U"Normal"});paint(dropdown);require(tooltips::redundant(dropdown,U"Normal"),"Dropdown shared renderer supplies actual selected text");
 PixelMenuItem menu(font,skin,U"Open");owner.addChild(&menu);menu.setBounds(label.bounds());{auto frame=os::instance()->makeRgbaSurface(menu.bounds().w,menu.bounds().h);ui::Graphics graphics(frame);ui::PaintEvent event(&menu,&graphics);menu.onPaint(event);}require(tooltips::redundant(menu,U"Open"),"Native menu shared renderer supplies actual caption");
}
}
