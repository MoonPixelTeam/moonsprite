#pragma once
#include "native_preferences_language.h"
#include "home_link_icons.h"
#include "ui/message.h"
#include "ui/resize_event.h"
namespace moon {
class HomeLinkButton final:public PixelButton {
 int kind_;
public:
 HomeLinkButton(const PixelFont& font,const Skin& skin,int kind,std::function<void()> action):PixelButton(font,skin,U"",std::move(action)),kind_(kind){skinStyle="icon_button";}
 void onPaint(ui::PaintEvent& event)override{PixelButton::onPaint(event);auto& g=*event.graphics();UiPaintScale scale(g);const auto r=uiLogical(clientBounds());auto color=skin_[isEnabled()?"text":"muted"];drawHomeLink(g,kind_,{r.x+(r.w-11)/2,r.y+(r.h-11)/2},color);}
};
class HomeLanguageDialog final:public PixelDialog {
 const PixelFont& font_;const Skin& skin_;std::array<PixelButton*,9> choices_{};PixelButton *apply_,*cancel_,*close_;int selected_;std::function<bool(int)> applyAction_;std::u32string error_;
 std::u32string text(const char* key)const{return preferenceMessage(const_cast<HomeLanguageDialog&>(*this),unicodeText(key));}
 void select(int value){selected_=value;for(int i=0;i<9;++i){choices_[i]->active=i==selected_;choices_[i]->invalidate();}}
 int top(int width)const{return DialogLayout::bodyTop+int(preferenceLines(font_,text("home.languageDialogDescription"),width-12).size())*12+8;}
public:
 HomeLanguageDialog(const PixelFont& font,const Skin& skin,const Skin& icons,int current,std::shared_ptr<PreferencesLanguage> language,std::function<bool(int)> apply):PixelDialog(skin,"",ui::PopupWindow::ClickBehavior::CloseOnClickInOtherWindow),font_(font),skin_(skin),selected_(current),applyAction_(std::move(apply)){
  setProperty(language);setAutoRemap(false);setWantFocus(true);setEnterBehavior(ui::PopupWindow::EnterBehavior::DoNothingOnEnter);
  static const char* locales[]{"zh-CN","en-US","ja-JP","ko-KR","fr-FR","de-DE","es-ES","pt-BR","ru-RU"};
  for(int i=0;i<9;++i){const auto key=unicodeText(std::string("locale.")+locales[i]);const auto name=language->text.at(key)[i];choices_[i]=new PixelButton(font,skin,name+U"  "+unicodeText(locales[i]),[this,i]{select(i);});addChild(choices_[i]);}
  cancel_=new PixelButton(font,skin,text("common.cancel"),[this]{closeWindow(nullptr);});apply_=new PixelButton(font,skin,text("preferences.confirm"),[this]{if(applyAction_(selected_))closeWindow(nullptr);else{error_=text("home.switchLanguageFailed");invalidate();}});close_=new PixelButton(font,skin,U"",[this]{closeWindow(nullptr);});close_->iconSkin=&icons;close_->icon="close";close_->skinStyle="icon_button";for(auto b:{cancel_,apply_,close_})addChild(b);select(current);
 }
 gfx::Size minimumDialogSize(int physicalWidth)const override{int width=340;for(auto b:choices_)width=std::max(width,font_.measure(b->caption)+24);width=std::max({width,font_.measure(text("home.languageDialogTitle"))+38,font_.measure(cancel_->caption)+font_.measure(apply_->caption)+44});const int w=std::max(width,physicalWidth/uiScale);return {width*uiScale,std::max(360,top(w)+9*24+50)*uiScale};}
 void onResize(ui::ResizeEvent& ev)override{setBoundsQuietly(ev.bounds());const auto r=bounds();const int w=r.w/uiScale,h=r.h/uiScale;layoutHeaderButton(close_);const int y=top(w);const int order[]{0,1,2,3,6,4,5,7,8};for(int row=0;row<9;++row)choices_[order[row]]->setBounds(uiPhysical({6,y+row*24,w-12,22}).offset(r.origin()));const int aw=font_.measure(apply_->caption)+16,cw=font_.measure(cancel_->caption)+16;apply_->setBounds(uiPhysical({w-6-aw,DialogLayout::footer(h),aw,textControlHeight}).offset(r.origin()));cancel_->setBounds(uiPhysical({w-8-aw-cw,DialogLayout::footer(h),cw,textControlHeight}).offset(r.origin()));}
 void paintDialogContents(ui::PaintEvent& ev)override{auto& g=*ev.graphics();UiPaintScale scale(g);const auto r=uiLogical(clientBounds());drawDialogTitle(font_,g,r,text("home.languageDialogTitle"));int y=DialogLayout::bodyTop;for(const auto& line:preferenceLines(font_,text("home.languageDialogDescription"),r.w-12)){font_.draw(g,line,6,y,skin_["text"]);y+=12;}if(!error_.empty())font_.draw(g,error_,6,DialogLayout::footer(r.h)-16,skin_["text"]);}
 bool onProcessMessage(ui::Message* message)override{if(processDialogGeometry(message))return true;if(message->type()==ui::kKeyDownMessage&&static_cast<ui::KeyMessage*>(message)->scancode()==ui::kKeyEsc){closeWindow(nullptr);return true;}return PixelPopupWindow::onProcessMessage(message);}
 void smoke(int selection,bool apply){choices_.at(selection)->Click();if(selected_!=selection||!choices_[selection]->active||!apply_->bounds().createIntersection(cancel_->bounds()).isEmpty())throw std::runtime_error("Home language draft/layout");if(apply)apply_->Click();else cancel_->Click();}
};
}
