#pragma once
#include "custom_grid.h"
#include "native_widgets.h"
#include "native_preferences_language.h"
#include "lua_script_numeric_widgets.h"
#include "ui/message_loop.h"
#include "ui_frame_capture.h"
#include "ui/popup_window.h"
#include "ui/resize_event.h"
#include "ui/message.h"
#include <sstream>
namespace moon {
class CustomGridDialog final:public PixelDialog {
 const PixelFont& font_;const Skin& skin_;GridSettings draft_;ScriptNumberEntry* fields_[4];ScriptNumberLabel* labels_[4];PixelButton *done_,*cancel_,*close_;std::function<void(GridSettings)> apply_;
 std::u32string text(const char* key)const{return preferenceMessage(const_cast<CustomGridDialog&>(*this),unicodeText(key));}
 std::u32string label(int index)const{static const char* keys[]{"gridSettings.x","gridSettings.y","gridSettings.width","gridSettings.height"};return text(keys[index]);}
 int labelWidth_=64;
 double& value(int i){return i==0?draft_.x:i==1?draft_.y:i==2?draft_.width:draft_.height;}
 void sync(int i){fields_[i]->sync(value(i));}
 void commit(int i){fields_[i]->commitValue();}
 void done(){for(int i=0;i<4;++i)commit(i);apply_(draft_);closeWindow(nullptr);}
public:
 CustomGridDialog(const PixelFont& font,const Skin& skin,const Skin& icons,GridSettings initial,std::function<void(GridSettings)> apply,std::shared_ptr<PreferencesLanguage> language={}):PixelDialog(skin,"",ui::PopupWindow::ClickBehavior::CloseOnClickInOtherWindow),font_(font),skin_(skin),draft_(normalizeGridSettings(initial)),apply_(std::move(apply)){
  if(language)setProperty(language);setAutoRemap(false);setWantFocus(true);setEnterBehavior(ui::PopupWindow::EnterBehavior::DoNothingOnEnter);
  for(int i=0;i<4;++i){auto e=fields_[i]=new ScriptNumberEntry(font,skin,value(i),i<2?-std::numeric_limits<double>::max():1,std::numeric_limits<double>::max(),1,true);addChild(e);e->suffix=U"px";e->changed=[this,i](double next){value(i)=next;draft_=normalizeGridSettings(draft_);if(fields_[i]->value()!=value(i))sync(i);};e->submitted=[this]{done();};e->cancel=[this]{closeWindow(nullptr);};auto scrub=labels_[i]=new ScriptNumberLabel([this,i]{return fields_[i];});addChild(scrub);labelWidth_=std::max(labelWidth_,font.measure(label(i))+2);}
  auto button=[&](std::u32string label,std::function<void()> fn){auto b=new PixelButton(font,skin,label,std::move(fn));addChild(b);return b;};done_=button(text("common.done"),[this]{done();});cancel_=button(text("common.cancel"),[this]{closeWindow(nullptr);});close_=button(U"",[this]{closeWindow(nullptr);});close_->iconSkin=&icons;close_->icon="close";close_->skinStyle="icon_button";

 }
 void onResize(ui::ResizeEvent& ev)override{setBoundsQuietly(ev.bounds());auto r=bounds();auto place=[&](ui::Widget* w,int x,int y,int width,int height){w->setBounds({r.x+x*uiScale,r.y+y*uiScale,width*uiScale,height*uiScale});};const int w=r.w/uiScale,h=r.h/uiScale;for(int i=0;i<4;++i){place(fields_[i],6+labelWidth_,DialogLayout::row(i),w-12-labelWidth_,textControlHeight);place(labels_[i],6,DialogLayout::row(i)+(textControlHeight-10)/2,labelWidth_-2,10);}layoutHeaderButton(close_);const int doneWidth=std::max(57,font_.measure(done_->caption)+16),cancelWidth=std::max(55,font_.measure(cancel_->caption)+16);place(cancel_,w-6-doneWidth-2-cancelWidth,DialogLayout::footer(h),cancelWidth,textControlHeight);place(done_,w-6-doneWidth,DialogLayout::footer(h),doneWidth,textControlHeight);}
  gfx::Size minimumDialogSize(int)const override {
   int field=0;for(auto entry:fields_)field=std::max(field,entry->widthForValue(U"-9999"));
   return {std::max({146,12+labelWidth_+field,font_.measure(text("gridSettings.title"))+32,font_.measure(done_->caption)+font_.measure(cancel_->caption)+48})*uiScale,DialogLayout::fit(DialogLayout::row(3)+textControlHeight)*uiScale};
 }
  void paintDialogContents(ui::PaintEvent& ev)override{auto& g=*ev.graphics();UiPaintScale scale(g);auto r=uiLogical(clientBounds());drawDialogTitle(font_,g,r,text("gridSettings.title"));for(int i=0;i<4;++i)font_.draw(g,label(i),r.x+6,DialogLayout::centeredInkY(font_,label(i),r.y+DialogLayout::row(i),textControlHeight),skin_["text"]);}
 bool onProcessMessage(ui::Message* msg)override{if(msg->type()==ui::kCloseMessage||msg->type()==ui::kCloseDisplayMessage)for(auto label:labels_)label->cancelDrag();if(msg->type()==ui::kKeyDownMessage){const auto key=static_cast<ui::KeyMessage*>(msg)->scancode();if(key==ui::kKeyEsc){closeWindow(nullptr);return true;}if(key==ui::kKeyEnter||key==ui::kKeyEnterPad){for(auto field:fields_)if(field->hasFocus())return field->onProcessMessage(msg);done();return true;}}return PixelPopupWindow::onProcessMessage(msg);}
 ~CustomGridDialog(){for(auto label:labels_)label->cancelDrag();}
 void smoke(bool apply){fields_[0]->setText("3.9");fields_[0]->Change();if(draft_.x!=3)throw std::runtime_error("Grid live integer normalization");fields_[0]->adjustNumber(1);if(draft_.x!=4)throw std::runtime_error("Grid stepper updates draft");fields_[0]->setText("2+3");fields_[0]->Change();if(draft_.x!=4)throw std::runtime_error("Grid expression committed while typing");ui::KeyMessage enter(ui::kKeyDownMessage,ui::kKeyEnter,ui::kKeyNoneModifier,0,0);fields_[0]->onProcessMessage(&enter);if(draft_.x!=5||!parent())throw std::runtime_error("Grid expression Enter closed form");fields_[0]->setText("1/0");fields_[0]->onProcessMessage(&enter);if(draft_.x!=5||fields_[0]->value()!=5)throw std::runtime_error("Grid invalid expression recovery");auto point=labels_[0]->bounds().center();ui::MouseMessage down(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,point),move(ui::kMouseMoveMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,point+gfx::Point(uiScale,0)),up(ui::kMouseUpMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,point+gfx::Point(uiScale,0));labels_[0]->onProcessMessage(&down);labels_[0]->onProcessMessage(&move);labels_[0]->onProcessMessage(&up);if(draft_.x!=6||labels_[0]->hasCapture())throw std::runtime_error("Grid label drag/capture");fields_[0]->setText("-3.8");fields_[1]->setText("4+2");fields_[2]->setText("0");fields_[3]->setText("7.9");for(int i=0;i<4;++i)commit(i);if(draft_!=GridSettings{-3,6,1,7})throw std::runtime_error("Grid draft normalization");if(done_->caption!=text("common.done")||cancel_->caption!=text("common.cancel"))throw std::runtime_error("Grid localized footer");for(int i=0;i<4;++i)if(labels_[i]->bounds().x2()>fields_[i]->bounds().x)throw std::runtime_error("Grid localized label overlap");if(auto language=preferencesLanguage(*this);language&&(language->locale==1||language->locale==4)&&apply){bool ready=false;int ticks=0;ui::Timer paint(16,this);paint.Tick.connect([&]{if(++ticks==20){paint.stop();ready=true;}});paint.start();ui::MessageLoop loop(manager());while(!ready){loop.pumpMessages();manager()->flipAllDisplays();}writeSmokeFrame(display()->nativeSurface().get(),std::filesystem::current_path()/"native"/"build"/("custom-grid-language-"+std::to_string(language->locale)+".bmp"));}if(apply)done_->Click();else cancel_->Click();}
};
}
