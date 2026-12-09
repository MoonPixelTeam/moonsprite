#pragma once
#include "native_widgets.h"
#include "native_preferences_language.h"
#include "ui/message_loop.h"
#include "ui_frame_capture.h"
#include "lua_script_numeric_widgets.h"
#include "ui/popup_window.h"
#include "ui/resize_event.h"
#include "ui/message.h"
namespace moon {
class CelPropertiesDialog final:public PixelDialog {
 const PixelFont& font_;const Skin& skin_;PixelSlider* opacity_;ScriptNumberEntry* z_;ScriptNumberLabel* zLabel_;PixelButton *close_,*headerClose_;int zIndex_;std::function<void(double,int)> changed_;std::u32string title_;int frameNumber_=1;std::size_t targetCount_=1;
 std::u32string text(const char* key)const{return preferenceMessage(const_cast<CelPropertiesDialog&>(*this),unicodeText(key));}
 void previewZ(){z_->commitValue();}

public:
 ~CelPropertiesDialog(){zLabel_->cancelDrag();}
 CelPropertiesDialog(const PixelFont& font,const Skin& skin,const Skin& icons,double opacity,int z,std::function<void(double,int)> changed,std::shared_ptr<PreferencesLanguage> language={},std::size_t targetCount=1,int frameNumber=1):PixelDialog(skin,"",ui::PopupWindow::ClickBehavior::CloseOnClickInOtherWindow),font_(font),skin_(skin),zIndex_(z),changed_(std::move(changed)){
  setProperty(std::make_shared<ui::Property>("moonsprite.block-canvas-cursor"));if(language)setProperty(language);targetCount_=targetCount;frameNumber_=frameNumber;title_=text(targetCount>1?"timeline.multipleCelProperties":"timeline.celPropertiesNumbered");if(const auto at=title_.find(U"{number}");at!=std::u32string::npos)title_.replace(at,8,unicodeText(std::to_string(frameNumber)));
  setAutoRemap(false);setWantFocus(true);opacity_=new PixelSlider(font,skin);opacity_->value=int(std::floor(opacity*100+.5));opacity_->changed=[this](int value){changed_(value/100.,zIndex_);};addChild(opacity_);
  z_=new ScriptNumberEntry(font,skin,z,-999,999,1,false);z_->changed=[this](double value){zIndex_=int(std::trunc(value));if(z_->value()!=zIndex_)z_->sync(zIndex_);changed_(opacity_->value/100.,zIndex_);};z_->submitted=[this]{closeWindow(nullptr);};z_->cancel=[this]{closeWindow(nullptr);};addChild(z_);zLabel_=new ScriptNumberLabel([this]{return z_;});addChild(zLabel_);

  close_=new PixelButton(font,skin,text("common.close"),[this]{previewZ();closeWindow(nullptr);});addChild(close_);headerClose_=new PixelButton(font,skin,U"",[this]{previewZ();closeWindow(nullptr);});headerClose_->iconSkin=&icons;headerClose_->icon="close";headerClose_->skinStyle="icon_button";addChild(headerClose_);
 }
 void onResize(ui::ResizeEvent& ev)override{setBoundsQuietly(ev.bounds());auto r=bounds();opacity_->setBounds({r.x+6*uiScale,r.y+DialogLayout::field()*uiScale,r.w-12*uiScale,textControlHeight*uiScale});z_->setBounds({r.x+6*uiScale,r.y+DialogLayout::field(1)*uiScale,r.w-12*uiScale,textControlHeight*uiScale});zLabel_->setBounds({r.x+6*uiScale,r.y+DialogLayout::label(1)*uiScale,r.w-12*uiScale,10*uiScale});const int closeWidth=std::max(55,font_.measure(close_->caption)+16);close_->setBounds({r.x2()-(closeWidth+6)*uiScale,r.y+DialogLayout::footer(r.h/uiScale)*uiScale,closeWidth*uiScale,textControlHeight*uiScale});layoutHeaderButton(headerClose_);}
  gfx::Size minimumDialogSize(int)const override{return {std::max({146,font_.measure(title_)+32,font_.measure(text("layers.opacity"))+12,font_.measure(text("timeline.zCoordinate"))+12,font_.measure(close_->caption)+28})*uiScale,DialogLayout::fit(DialogLayout::field(1)+textControlHeight)*uiScale};}
  void paintDialogContents(ui::PaintEvent& ev)override{auto& g=*ev.graphics();UiPaintScale scale(g);auto r=uiLogical(clientBounds());drawDialogTitle(font_,g,r,title_);font_.draw(g,text("layers.opacity"),r.x+6,r.y+DialogLayout::label(),skin_["text"]);font_.draw(g,text("timeline.zCoordinate"),r.x+6,r.y+DialogLayout::label(1),skin_["text"]);}
 bool onProcessMessage(ui::Message* msg)override{if(msg->type()==ui::kCloseMessage||msg->type()==ui::kCloseDisplayMessage)zLabel_->cancelDrag();if(msg->type()==ui::kKeyDownMessage){auto code=static_cast<ui::KeyMessage*>(msg)->scancode();if(code==ui::kKeyEsc){closeWindow(nullptr);return true;}if(code==ui::kKeyEnter||code==ui::kKeyEnterPad){const bool expression=z_->hasFocus()&&z_->text().find_first_of("+-*/()",1)!=std::string::npos;previewZ();if(!expression)closeWindow(nullptr);return true;}}return PixelPopupWindow::onProcessMessage(msg);}
 void smoke(){if(close_->caption!=text("common.close")||title_.find(U"{number}")!=std::u32string::npos||bounds().w<minimumDialogSize(bounds().w).w)throw std::runtime_error("Cel properties translated title/layout");const int original=zIndex_;z_->setText("8");z_->Change();if(zIndex_!=original)throw std::runtime_error("Cel Z draft applied early");z_->requestFocus();z_->setText("2*3");ui::KeyMessage expression(ui::kKeyDownMessage,ui::kKeyEnter,ui::kKeyNoneModifier,0,0);onProcessMessage(&expression);if(zIndex_!=6||!parent())throw std::runtime_error("Cel Z expression must commit without closing");z_->setText("1/0");onProcessMessage(&expression);if(zIndex_!=6||z_->value()!=6)throw std::runtime_error("Cel Z invalid restore");z_->adjustNumber(1);if(zIndex_!=7)throw std::runtime_error("Cel Z stepper");opacity_->value=37;opacity_->changed(37);z_->setText("-1001");previewZ();if(zIndex_!=-999)throw std::runtime_error("Cel Z clamp");z_->setText("24");previewZ();if(auto language=preferencesLanguage(*this);language&&(language->locale==1||language->locale==4)){bool done=false;int ticks=0;ui::Timer paint(16,this);paint.Tick.connect([&]{if(++ticks>=25){paint.stop();done=true;}});paint.start();ui::MessageLoop loop(manager());while(!done){loop.pumpMessages();manager()->flipAllDisplays();}manager()->invalidate();invalidate();manager()->flushRedraw();manager()->dispatchMessages();manager()->flipAllDisplays();writeSmokeFrame(display()->nativeSurface().get(),std::filesystem::current_path()/"native"/"build"/("cel-properties-language-"+std::to_string(language->locale)+(targetCount_>1?"-multiple.bmp":"-single.bmp")));}}
};
}
