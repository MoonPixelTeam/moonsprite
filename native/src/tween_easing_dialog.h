#pragma once
#include "tween_dialog_language.h"
#include "tween_easing_model.h"
#include "native_widgets.h"
#include "lua_script_numeric_widgets.h"
#include "ui/tooltips.h"
#include "ui/message_loop.h"
#include "ui_frame_capture.h"
#include "ui/message.h"
#include "ui/resize_event.h"
#include "ui/paint.h"
#include "ui/timer.h"
#include <sstream>
namespace moon {
class TweenEasingPlot final:public ui::Widget {
 const PixelFont& font_;const Skin& skin_;TweenEasingDraft& draft_;int frames_;std::function<void()> changed_;
 void notify(){if(changed_)changed_();invalidate();}
public:
 TweenEasingPlot(const PixelFont& font,const Skin& skin,TweenEasingDraft& draft,int frames,std::function<void()> changed,std::shared_ptr<PreferencesLanguage> language={}):ui::Widget(ui::kGenericWidget),font_(font),skin_(skin),draft_(draft),frames_(frames),changed_(std::move(changed)){if(language)setProperty(language);setFocusStop(true);}
 gfx::Point pointPosition(double x,double y)const{return {bounds().x+int((12+x*100)/124*bounds().w),bounds().y+int((10+(1-y)*100)/124*bounds().h)};}
 void cancelDrag(){draft_.cancel();if(hasCapture())releaseMouse();notify();}
 void finishDrag(){draft_.finish();if(hasCapture())releaseMouse();}
 bool onProcessMessage(ui::Message* msg)override{
  if(draft_.dragged>=0&&!hasCapture())draft_.finish();
  if(msg->type()==ui::kFocusLeaveMessage&&draft_.dragged>=0){const auto f=static_cast<ui::FocusMessage*>(msg);if(!f->newFocus()||f->newFocus()->window()!=window())cancelDrag();}
  if(msg->type()!=ui::kMouseDownMessage&&msg->type()!=ui::kMouseMoveMessage&&msg->type()!=ui::kMouseUpMessage)return ui::Widget::onProcessMessage(msg);
  const auto m=static_cast<ui::MouseMessage*>(msg);
  if(msg->type()==ui::kMouseDownMessage&&m->left()){const auto curve=draft_.displayed();for(int index:{0,2}){const auto at=pointPosition(curve[index],curve[index+1]);if(std::abs(at.x-m->position().x)<=4*uiScale&&std::abs(at.y-m->position().y)<=4*uiScale){requestFocus();draft_.begin(index);captureMouse();return true;}}}
  if(msg->type()==ui::kMouseMoveMessage&&hasCapture()&&draft_.dragged>=0){const auto p=tweenCurvePlotPoint(m->position().x,m->position().y,bounds().x,bounds().y,bounds().w,bounds().h);draft_.move(p.first,p.second);notify();return true;}
  if(msg->type()==ui::kMouseUpMessage&&hasCapture()){draft_.finish();releaseMouse();return true;}
  return ui::Widget::onProcessMessage(msg);
 }
 void onPaint(ui::PaintEvent& ev)override{
  auto& g=*ev.graphics();UiPaintScale scale(g);const auto r=uiLogical(clientBounds());g.fillRect(skin_["background"],r);const auto curve=draft_.displayed();auto pos=[&](double x,double y){return gfx::Point(r.x+int((12+x*100)/124*r.w),r.y+int((10+(1-y)*100)/124*r.h));};
  const auto lo=pos(0,0),hi=pos(1,1);for(int i=0;i<=4;++i){const auto p=pos(i/4.,i/4.);g.drawLine(skin_["panel"],{p.x,hi.y},{p.x,lo.y});g.drawLine(skin_["panel"],{lo.x,p.y},{hi.x,p.y});}
  for(int i=1;i<=100;++i)g.drawLine(skin_["text"],pos((i-1)/100.,tweenProgress((i-1)/100.,draft_.easing,curve)),pos(i/100.,tweenProgress(i/100.,draft_.easing,curve)));
  const int samples=std::max(1,std::min(frames_,40));for(int i=0;i<=samples;++i){const double t=double(i)/samples;const auto p=pos(t,tweenProgress(t,draft_.easing,curve));g.fillRect(skin_["text"],{p.x-1,p.y-1,3,3});}
  g.drawLine(skin_["panel"],lo,pos(curve[0],curve[1]));g.drawLine(skin_["panel"],hi,pos(curve[2],curve[3]));
  for(int index:{0,2}){const auto p=pos(curve[index],curve[index+1]);g.fillRect(skin_["background"],{p.x-4,p.y-4,8,8});g.drawRect(skin_["text"],{p.x-4,p.y-4,8,8});}
  font_.draw(g,tweenText(*this,U"完成度"),r.x+4,r.y+1,skin_["text"]);font_.draw(g,tweenText(*this,U"时间"),r.x+(r.w-font_.measure(tweenText(*this,U"时间")))/2,r.y+r.h-11,skin_["text"]);
 }
};
class TweenEasingDialog final:public PixelDialog {
 const PixelFont& font_;const Skin& skin_;TweenEasingDraft draft_;PixelDropdown* easing_;ScriptNumberEntry* values_[4];ScriptNumberLabel* labels_[4];TweenEasingPlot* plot_;PixelButton *reset_,*apply_,*cancel_,*close_;std::optional<std::pair<TweenEasing,std::array<double,4>>> result_;
 void sync(){const auto curve=draft_.displayed();easing_->setSelectedIndex(int(draft_.easing));for(int i=0;i<4;++i){values_[i]->sync(curve[i]);char value[64];const auto result=std::to_chars(value,value+sizeof(value),curve[i]);if(result.ec==std::errc{})values_[i]->setText(std::string(value,result.ptr));}plot_->invalidate();}
 void commit(int index){values_[index]->commitValue();}

 void accept(){for(int i=0;i<4;++i)if(values_[i]->hasFocus())commit(i);plot_->finishDrag();result_=std::make_pair(draft_.easing,draft_.custom);closeWindow(nullptr);}
public:
 TweenEasingDialog(const PixelFont& font,const Skin& skin,const Skin& icons,TweenEasing easing,std::array<double,4> curve,int frames,std::shared_ptr<PreferencesLanguage> language={}):PixelDialog(skin,"",ui::PopupWindow::ClickBehavior::DoNothingOnClick),font_(font),skin_(skin){
  if(language)setProperty(language);draft_.easing=easing;draft_.custom=curve;setAutoRemap(false);setWantFocus(true);setEnterBehavior(ui::PopupWindow::EnterBehavior::DoNothingOnEnter);
  easing_=new PixelDropdown(font,skin);addChild(easing_);easing_->setOptions({tweenText(*this,U"线性"),tweenText(*this,U"缓入"),tweenText(*this,U"缓出"),tweenText(*this,U"缓入缓出"),tweenText(*this,U"自定义曲线")});easing_->changed=[this](int i){draft_.easing=TweenEasing(i);sync();};
  plot_=new TweenEasingPlot(font,skin,draft_,frames,[this]{sync();},language);addChild(plot_);
  for(int i=0;i<4;++i){auto e=new ScriptNumberEntry(font,skin,draft_.displayed()[i],0,1,.01,false);values_[i]=e;addChild(e);e->changed=[this,i](double value){draft_.set(i,value);sync();};e->cancel=[this]{closeWindow(nullptr);};labels_[i]=new ScriptNumberLabel([this,i]{return values_[i];});addChild(labels_[i]);}

  auto button=[&](const char32_t* text,std::function<void()> action){auto b=new PixelButton(font,skin,tweenText(*this,text),std::move(action));addChild(b);return b;};
  reset_=button(U"重置",[this]{draft_.reset();sync();});apply_=button(U"应用",[this]{accept();});cancel_=button(U"取消",[this]{closeWindow(nullptr);});close_=button(U"",[this]{closeWindow(nullptr);});close_->iconSkin=&icons;close_->icon="close";close_->skinStyle="icon_button";sync();
 }
 const auto& result()const{return result_;}
 ~TweenEasingDialog(){for(auto label:labels_)label->cancelDrag();plot_->finishDrag();}
 void onResize(ui::ResizeEvent& ev)override{setBoundsQuietly(ev.bounds());const auto r=bounds();const int w=r.w/uiScale,h=r.h/uiScale;auto place=[&](ui::Widget* c,int x,int y,int cw,int ch){c->setBounds(uiDisplayRect({x,y,cw,ch},r.origin()));};layoutHeaderButton(close_);const int label=font_.measure(tweenText(*this,U"缓动"))+12;place(easing_,label,DialogLayout::bodyTop,w-label-6,textControlHeight);const int plotTop=55+int(preferenceLines(font_,tweenText(*this,U"横轴为时间，纵轴为完成度。"),w-12).size())*12;place(plot_,6,plotTop,w-12,h-plotTop-105);for(int i=0;i<4;++i){const int x=6+i*(w-10)/4,width=(w-18)/4;place(labels_[i],x,h-92,width,UiSpacing::labelHeight);place(values_[i],x,h-80,width,textControlHeight);}const int cw=font_.measure(cancel_->caption)+16,aw=font_.measure(apply_->caption)+16;place(reset_,6,h-52,font_.measure(reset_->caption)+16,textControlHeight);place(cancel_,w-cw-aw-8,DialogLayout::footer(h),cw,textControlHeight);place(apply_,w-aw-6,DialogLayout::footer(h),aw,textControlHeight);}
 gfx::Size minimumDialogSize(int)const override{return {std::max(280,font_.measure(cancel_->caption)+font_.measure(apply_->caption)+60)*uiScale,360*uiScale};}
 void paintDialogContents(ui::PaintEvent& ev)override{auto& g=*ev.graphics();UiPaintScale scale(g);const auto r=uiLogical(clientBounds());auto text=[&](std::u32string value,int x,int y){g.saveClip();g.clipRect({r.x+x,r.y+y,r.w-x-6,UiSpacing::labelHeight});font_.draw(g,tweenText(*this,value),r.x+x,r.y+y,skin_["text"]);g.restoreClip();};drawDialogTitle(font_,g,r,tweenText(*this,U"编辑缓动曲线"));text(U"缓动",6,DialogLayout::bodyTop+3);int hintY=53;for(const auto& line:preferenceLines(font_,tweenText(*this,U"横轴为时间，纵轴为完成度。"),r.w-12)){text(line,6,hintY);hintY+=12;}const char32_t* names[]={U"X1",U"Y1",U"X2",U"Y2"};for(int i=0;i<4;++i){const auto b=labels_[i]->bounds();text(names[i],(b.x-bounds().x)/uiScale,(b.y-bounds().y)/uiScale);}}
 bool onProcessMessage(ui::Message* msg)override{if(msg->type()==ui::kCloseMessage||msg->type()==ui::kCloseDisplayMessage){for(auto label:labels_)label->cancelDrag();plot_->finishDrag();}if(msg->type()==ui::kKeyDownMessage){const auto key=static_cast<ui::KeyMessage*>(msg);if(key->scancode()==ui::kKeyEsc){closeWindow(nullptr);return true;}if(key->scancode()==ui::kKeyEnter||key->scancode()==ui::kKeyEnterPad){for(int i=0;i<4;++i)if(values_[i]->hasFocus()){const bool expression=values_[i]->text().find_first_of("+-*/()",1)!=std::string::npos;commit(i);if(!expression)values_[i]->releaseFocus();return true;}}}return PixelPopupWindow::onProcessMessage(msg);}

 void smoke(int action){if(action==3){if(!cancel_->bounds().createIntersection(apply_->bounds()).isEmpty())throw std::runtime_error("Curve localized footer overlap");cancel_->Click();return;}
  const auto savedEasing=draft_.easing;const auto savedCurve=draft_.custom;const auto shown=draft_.displayed();values_[0]->setText(".20");values_[0]->Change();if(draft_.easing!=savedEasing||draft_.custom!=savedCurve)throw std::runtime_error("Easing text draft committed early");values_[0]->requestFocus();values_[0]->setText("1/4");ui::KeyMessage enter(ui::kKeyDownMessage,ui::kKeyEnter,ui::kKeyNoneModifier,0,0);onProcessMessage(&enter);if(draft_.custom[0]!=.25||result_||!parent())throw std::runtime_error("Easing expression Enter applied dialog");values_[0]->setText("1/0");onProcessMessage(&enter);if(draft_.custom[0]!=.25||values_[0]->value()!=.25)throw std::runtime_error("Easing invalid expression restore");values_[0]->adjustNumber(1);if(std::abs(draft_.custom[0]-.26)>1e-10)throw std::runtime_error("Easing stepper precision");const auto point=labels_[0]->bounds().center();ui::MouseMessage ld(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,point),lm(ui::kMouseMoveMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,point+gfx::Point(uiScale,0)),lu(ui::kMouseUpMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,point+gfx::Point(uiScale,0));labels_[0]->onProcessMessage(&ld);labels_[0]->onProcessMessage(&lm);labels_[0]->onProcessMessage(&lu);if(std::abs(draft_.custom[0]-.27)>1e-10||labels_[0]->hasCapture())throw std::runtime_error("Easing label scrub units/capture");values_[0]->setText(".28");onProcessMessage(&enter);if(draft_.custom[0]!=.28||result_||values_[0]->hasFocus())throw std::runtime_error("Easing numeric Enter must only blur");draft_.easing=savedEasing;draft_.custom=savedCurve;sync();
  easing_->setSelectedIndex(0,true);values_[0]->setText(".25");commit(0);if(draft_.easing!=TweenEasing::Custom||draft_.custom!=std::array<double,4>{.25,1./3,2./3,2./3})throw std::runtime_error("Preset easing edit");
  draft_.reset();sync();if(values_[2]->text()!="0.58")throw std::runtime_error("Easing number display must use shortest roundtrip");const auto original=draft_.custom;const auto at=plot_->pointPosition(.42,0);ui::MouseMessage down(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,at);plot_->onProcessMessage(&down);
  const auto target=plot_->pointPosition(.25,.75);ui::MouseMessage move(ui::kMouseMoveMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,target);plot_->onProcessMessage(&move);if(std::abs(draft_.custom[0]-.25)>.015||std::abs(draft_.custom[1]-.75)>.015)throw std::runtime_error("Easing handle drag");plot_->cancelDrag();if(draft_.custom!=original)throw std::runtime_error("Easing pointer cancel");
  values_[0]->setText(".25");commit(0);static bool captured=false;if(!captured){captured=true;bool done=false;int ticks=0;ui::Timer wait(16,this);wait.Tick.connect([&]{if(++ticks>=25){wait.stop();done=true;}});wait.start();ui::MessageLoop loop(manager());while(!done)loop.pumpMessages();manager()->invalidate();manager()->flushRedraw();manager()->dispatchMessages();manager()->flipAllDisplays();writeSmokeFrame(display()->nativeSurface().get(),std::filesystem::current_path()/"native"/"build"/"tween-easing-child-final.bmp");}if(action==1)accept();else if(action==2){ui::KeyMessage escape(ui::kKeyDownMessage,ui::kKeyEsc,ui::kKeyNoneModifier,0,0);onProcessMessage(&escape);}else cancel_->Click();
 }
};
}
