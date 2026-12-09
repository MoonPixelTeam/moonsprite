#pragma once
#include "native_global_color_drag.h"
#include "native_preferences_language.h"
#include "animation_settings.h"
#include "native_widgets.h"
#include "native_color_picker.h"
#include "ui_scale.h"
#include "ui/popup_window.h"
#include "ui/resize_event.h"
#include "ui/message.h"
#include "ui/manager.h"
#include "ui/tooltips.h"
#include <charconv>
#include "ui/message_loop.h"
#include "ui_frame_capture.h"
#include <sstream>
#include <cmath>
namespace moon {
inline std::u32string animationText(const ui::Widget& owner,const char* key){return preferenceMessage(const_cast<ui::Widget&>(owner),unicodeText(key));}
class AnimationSettingNumber final:public PixelEntry {
public:
 double value=0,maximum=100;std::function<void(double)> committed;
 AnimationSettingNumber(const PixelFont& font,const Skin& skin):PixelEntry(font,skin){numeric=true;numericSteppers=true;numericExpressionFilter=true;numericStep=1;numericValue=[this]{return value;};}
 void sync(double next){value=next;numericMinimum=0;numericMaximum=maximum;char text[64];const auto result=std::to_chars(text,text+sizeof(text),next);if(result.ec==std::errc{})setText(std::string(text,result.ptr));}
 void commit(){if(!commitExpression()){sync(value);return;}try{const double next=std::stod(text());if(!std::isfinite(next)){sync(value);return;}sync(std::clamp(next,0.,maximum));if(committed)committed(value);}catch(...){sync(value);}}
 bool onProcessMessage(ui::Message* msg)override{if(isEnabled()&&!isReadOnly()&&msg->type()==ui::kKeyDownMessage&&(static_cast<ui::KeyMessage*>(msg)->scancode()==ui::kKeyEnter||static_cast<ui::KeyMessage*>(msg)->scancode()==ui::kKeyEnterPad)){commit();return true;}return PixelEntry::onProcessMessage(msg);}
};
class AnimationColorPopup final:public PixelDialog {
 const PixelFont& font_;const Skin& skin_;NativeColorPicker* picker_;PixelEntry* hex_;PixelButton* close_;std::uint32_t value_;std::function<void(std::uint32_t)> changed_;std::u32string title_;
 static std::string hex(std::uint32_t c){static const char digits[]="0123456789ABCDEF";std::string s="#";for(int shift:{0,8,16,24}){const auto b=(c>>shift)&255;s+=digits[b>>4];s+=digits[b&15];}return s;}
public:
 AnimationColorPopup(const PixelFont& font,const Skin& skin,const std::filesystem::path& markers,std::uint32_t value,std::function<void(std::uint32_t)> changed,std::shared_ptr<PreferencesLanguage> language={},std::u32string title=U"洋葱皮颜色 RGBA"):PixelDialog(skin,"",ui::PopupWindow::ClickBehavior::CloseOnClickInOtherWindow),font_(font),skin_(skin),value_(value),changed_(std::move(changed)){
  if(language)setProperty(language);title_=std::move(title);setAutoRemap(false);setWantFocus(true);setEnterBehavior(ui::PopupWindow::EnterBehavior::DoNothingOnEnter);picker_=new NativeColorPicker(font,skin,markers);addChild(picker_);hex_=new PixelEntry(font,skin);addChild(hex_);hex_->setText(hex(value));picker_->syncColors(value,value);picker_->changed=[this](std::uint32_t c,bool){value_=c;hex_->setText(hex(c));changed_(c);};
  auto update=[this]{auto s=hex_->text();if(!s.empty()&&s[0]=='#')s.erase(0,1);if(s.size()!=6&&s.size()!=8)return;std::uint32_t c=s.size()==6?value_&0xff000000:0;for(std::size_t i=0;i<s.size()/2;++i){const auto byte=s.substr(i*2,2);if(byte.find_first_not_of("0123456789abcdefABCDEF")!=std::string::npos)return;c|=std::uint32_t(std::stoul(byte,nullptr,16))<<(i*8);}value_=c;picker_->syncColors(c,c);changed_(c);};hex_->Change.connect(update);hex_->blur=[this,update]{update();hex_->setText(hex(value_));};hex_->accept=hex_->blur;close_=new PixelButton(font,skin,animationText(*this,"common.close"),[this]{picker_->finishInteraction();closeWindow(nullptr);});addChild(close_);
 }
 ~AnimationColorPopup(){picker_->finishInteraction();}
 void smoke(){hex_->setText("#12345678");hex_->Change();if(value_!=0x78563412)throw std::runtime_error("Animation color RGBA alpha input");hex_->setText("#ABCDEF");hex_->Change();if(value_!=0x78efcdab)throw std::runtime_error("Animation color RGB preserves alpha");picker_->changed(0x40332211,false);if(value_!=0x40332211||hex_->text()!="#11223340")throw std::runtime_error("Animation native picker output");}
 void onResize(ui::ResizeEvent& ev)override{setBoundsQuietly(ev.bounds());auto r=bounds();picker_->setBounds({r.x+6*uiScale,r.y+DialogLayout::bodyTop*uiScale,r.w-12*uiScale,r.h-(DialogLayout::bodyTop+textControlHeight+2*DialogLayout::inset)*uiScale});hex_->setBounds({r.x+6*uiScale,r.y+DialogLayout::footer(r.h/uiScale)*uiScale,r.w-(14+std::max(55,font_.measure(close_->caption)+16))*uiScale,textControlHeight*uiScale});const int closeWidth=std::max(55,font_.measure(close_->caption)+16);close_->setBounds({r.x2()-(closeWidth+6)*uiScale,r.y+DialogLayout::footer(r.h/uiScale)*uiScale,closeWidth*uiScale,textControlHeight*uiScale});}
 gfx::Size minimumDialogSize(int)const override{return {std::max({175,font_.measure(title_)+34,font_.measure(close_->caption)+100})*uiScale,178*uiScale};}
 void paintDialogContents(ui::PaintEvent& ev)override{auto& g=*ev.graphics();UiPaintScale scale(g);auto r=uiLogical(clientBounds());drawDialogTitle(font_,g,r,title_);}
 bool onProcessMessage(ui::Message* msg)override{if(msg->type()==ui::kMouseLeaveMessage)return true;if(msg->type()==ui::kCloseMessage)picker_->finishInteraction();return PixelPopupWindow::onProcessMessage(msg);}
};
class AnimationSettingsControls final:public ui::Widget {
 const PixelFont& font_;const Skin& skin_;const Skin& icons_;std::filesystem::path markers_;
 animationprefs::Settings& settings_;std::function<void()> changed_;
 PixelButton *skip_,*enabled_,*playback_,*scope_[2],*colors_[2];
 AnimationSettingNumber* values_[4];PixelSlider* opacity_[2];int shownOpacity_=-1;
 bool colorOpen_=false,rangeFilters_=false;ui::TooltipManager* tips_=nullptr;
 int fieldLeft_=48,minimumWidth_=210;
 int fieldLeft()const{return fieldLeft_;}
 struct Layout{int skipH,section,enabled,enabledH,playback,playbackH,scope,columns,range,opacity,slider,colors;};
 mutable int measuredWidth_=-1;mutable Layout layout_{};
 const Layout& metrics(int width=0)const{if(width<=0)width=bounds().w?bounds().w/uiScale:minimumWidth_;if(width==measuredWidth_)return layout_;measuredWidth_=width;auto height=[&](PixelButton* button){return std::max(textControlHeight,int(preferenceLines(font_,button->caption,std::max(1,width-56)).size())*11+8);};layout_.skipH=height(skip_);layout_.section=layout_.skipH+6;layout_.enabled=layout_.section+12;layout_.enabledH=height(enabled_);layout_.playback=layout_.enabled+layout_.enabledH+2;layout_.playbackH=height(playback_);layout_.scope=layout_.playback+layout_.playbackH+6;layout_.columns=layout_.scope+26;layout_.range=layout_.columns+12;layout_.opacity=layout_.range+22;layout_.slider=layout_.opacity+22;layout_.colors=layout_.slider+22;return layout_;}
 double numeric(int i)const{return i==0?settings_.onion.previousFrames:i==1?settings_.onion.nextFrames:i==2?settings_.onion.previousOpacity:settings_.onion.nextOpacity;}
 void commitNumeric(int i,double value){const double next=value;auto& o=settings_.onion;double* target=i==0?&o.previousFrames:i==1?&o.nextFrames:i==2?&o.previousOpacity:&o.nextOpacity;*target=std::clamp(next,0.,i<2?8.:100.);apply();}
 void checkbox(PixelButton* b,bool value){b->active=value;b->invalidate();}
 void closeRange(){shownOpacity_=-1;if(rangeFilters_){rangeFilters_=false;auto manager=ui::Manager::getDefault();manager->removeMessageFilter(ui::kMouseDownMessage,this);manager->removeMessageFilter(ui::kFocusEnterMessage,this);}layoutControls();invalidate();}
 void openRange(int index){shownOpacity_=index;if(!rangeFilters_){rangeFilters_=true;auto manager=ui::Manager::getDefault();manager->addMessageFilter(ui::kMouseDownMessage,this);manager->addMessageFilter(ui::kFocusEnterMessage,this);}layoutControls();invalidate();}
 void apply(){sync();changed_();}
 void color(int index,bool verify=false){commitInputs();closeRange();colorOpen_=true;if(popupOpen)popupOpen(true);AnimationColorPopup popup(font_,skin_,markers_,index?settings_.onion.nextColor:settings_.onion.previousColor,[this,index](std::uint32_t c){(index?settings_.onion.nextColor:settings_.onion.previousColor)=c;apply();},preferencesLanguage(*this),animationText(*this,index?"layers.nextColor":"layers.previousColor")+U" RGBA");popup.setDisplay(display(),false);const auto view=display()->bounds();const int width=std::min(200*uiScale,view.w),height=std::min(220*uiScale,view.h);const auto origin=bounds().origin();popup.setBounds({std::clamp(origin.x+10*uiScale,view.x,view.x2()-width),std::clamp(origin.y+40*uiScale,view.y,view.y2()-height),width,height});ui::Timer timer(50,&popup);if(verify){timer.Tick.connect([&]{popup.smoke();timer.stop();popup.closeWindow(nullptr);});timer.start();}popup.openWindowInForeground();colorOpen_=false;if(popupOpen)popupOpen(false);requestFocus();}
public:
 AnimationSettingsControls(const PixelFont& font,const Skin& skin,const Skin& icons,const std::filesystem::path& markers,animationprefs::Settings& settings,std::function<void()> changed,std::shared_ptr<PreferencesLanguage> language={}):ui::Widget(ui::kGenericWidget),font_(font),skin_(skin),icons_(icons),markers_(markers),settings_(settings),changed_(std::move(changed)){
  if(language)setProperty(language);setTransparent(true);auto button=[&](std::u32string title,std::function<void()> action){auto b=new PixelButton(font,skin,title,action);addChild(b);return b;};
  skip_=new PreferenceTextControl<PixelSwitch>(font,skin,animationText(*this,"layers.skipDisabledFrames"),settings_.skipDisabledFrames,[this](bool value){settings_.skipDisabledFrames=value;apply();});addChild(skip_);
  enabled_=new PreferenceTextControl<PixelSwitch>(font,skin,animationText(*this,"layers.onionSkinEnabled"),settings_.onion.enabled,[this](bool value){auto& o=settings_.onion;o.enabled=value;if(value)o.showDuringPlayback=true;else closeRange();apply();});addChild(enabled_);
  playback_=new PreferenceTextControl<PixelSwitch>(font,skin,animationText(*this,"layers.onionSkinDuringPlayback"),settings_.onion.showDuringPlayback,[this](bool value){settings_.onion.showDuringPlayback=value;apply();});addChild(playback_);
  tips_=new ui::TooltipManager;addChild(tips_);tips_->addTooltipFor(skip_,utf8Text(animationText(*this,"layers.skipDisabledFramesDescription")));
  for(int i=0;i<2;++i){scope_[i]=button(animationText(*this,i?"layers.onionSkinAllLayers":"layers.onionSkinCurrentLayer"),[this,i]{if(settings_.onion.allLayers==(i!=0))return;settings_.onion.allLayers=i!=0;apply();});colors_[i]=button(U"",[this,i]{color(i);});colors_[i]->skinStyle="color-value";colors_[i]->colorRole=true;bindGlobalColorDrag(*colors_[i],[this,i](std::uint32_t c){(i?settings_.onion.nextColor:settings_.onion.previousColor)=c;apply();});}
  for(int i=0;i<4;++i){auto e=new AnimationSettingNumber(font,skin);values_[i]=e;e->numeric=true;e->maximum=i<2?8:100;e->suffix=i<2?U"":U"%";addChild(e);e->committed=[this,i](double v){commitNumeric(i,v);};e->blur=[e]{e->commit();};e->wheel=[this,i,e](int delta){commitNumeric(i,numeric(i)+delta);e->sync(numeric(i));};if(i>=2)e->focus=[this,i]{openRange(i-2);};}
  for(int i=0;i<2;++i){auto slider=new PixelSlider(font,skin);opacity_[i]=slider;slider->minimum=0;slider->maximum=100;slider->changed=[this,i](int value){commitNumeric(i+2,value);values_[i+2]->sync(numeric(i+2));};addChild(slider);}
  fieldLeft_=8+std::max({font_.measure(animationText(*this,"layers.onionSkinScope")),font_.measure(animationText(*this,"layers.onionSkinRange")),font_.measure(animationText(*this,"layers.onionSkinOpacity")),font_.measure(animationText(*this,"layers.onionSkinColors"))});minimumWidth_=std::max(210,fieldLeft_+8+2*(std::max({font_.measure(scope_[0]->caption),font_.measure(scope_[1]->caption),font_.measure(animationText(*this,"layers.previous")),font_.measure(animationText(*this,"layers.next")),55})+14));
  sync();
 }
 ~AnimationSettingsControls(){if(rangeFilters_){auto manager=ui::Manager::getDefault();manager->removeMessageFilter(ui::kMouseDownMessage,this);manager->removeMessageFilter(ui::kFocusEnterMessage,this);}}
 void commitInputs(){for(auto e:values_)if(e->hasFocus())e->commit();}
 void sync(){checkbox(skip_,settings_.skipDisabledFrames);checkbox(enabled_,settings_.onion.enabled);checkbox(playback_,settings_.onion.showDuringPlayback);for(int i=0;i<4;++i)if(!values_[i]->hasFocus())values_[i]->sync(numeric(i));for(int i=0;i<2;++i){scope_[i]->active=settings_.onion.allLayers==(i!=0);colors_[i]->swatch=i?settings_.onion.nextColor:settings_.onion.previousColor;colors_[i]->invalidate();opacity_[i]->value=int(std::floor(numeric(i+2)+.5));opacity_[i]->invalidate();}layoutControls();invalidate();}
 void layoutControls(){
  if(bounds().isEmpty())return;
  const auto r=bounds();const int w=r.w/uiScale;auto place=[&](ui::Widget* c,gfx::Rect b){c->setBounds(uiPhysical(b).offset(r.origin()));};
  const auto& m=metrics(w);place(skip_,{6,0,w-12,m.skipH});place(enabled_,{6,m.enabled,w-12,m.enabledH});
  const bool enabled=settings_.onion.enabled;place(playback_,{6,m.playback,w-12,m.playbackH});playback_->setVisible(enabled);
  const int left=fieldLeft(),column=(w-left-8)/2;const int scopeWidth=w-left-6,leftScope=(scopeWidth+UiSpacing::sharedBorder)/2;for(int i=0;i<2;++i){const int x=left+i*(column+2);place(scope_[i],{i?left+leftScope-UiSpacing::sharedBorder:left,m.scope,i?scopeWidth-leftScope+UiSpacing::sharedBorder:leftScope,textControlHeight});scope_[i]->setVisible(enabled);place(colors_[i],{x,m.colors,column,textControlHeight});colors_[i]->setVisible(enabled);place(opacity_[i],{x,m.slider,column,textControlHeight});opacity_[i]->setVisible(enabled&&shownOpacity_==i);}
  for(int i=0;i<4;++i){place(values_[i],{left+(i%2)*(column+2),i<2?m.range:m.opacity,column,textControlHeight});values_[i]->setVisible(enabled);}

 }
 void onResize(ui::ResizeEvent& ev)override{setBoundsQuietly(ev.bounds());layoutControls();}
 int minimumWidth()const{return minimumWidth_;}
 int contentHeight(int width=0)const{const auto& m=metrics(width);return settings_.onion.enabled?m.colors+20:m.enabled+m.enabledH;}
 void onPaint(ui::PaintEvent& ev)override{
  auto& g=*ev.graphics();UiPaintScale scale(g);auto r=uiLogical(clientBounds());const auto& m=metrics(r.w);auto text=[&](const char* key,int x,int y){font_.draw(g,animationText(*this,key),r.x+x,r.y+y,skin_["text"]);};text("layers.onionSkin",6,m.section);
  if(settings_.onion.enabled){text("layers.onionSkinScope",6,m.scope+5);text("layers.previous",fieldLeft(),m.columns);text("layers.next",fieldLeft()+(r.w-fieldLeft()-8)/2+2,m.columns);text("layers.onionSkinRange",6,m.range+5);text("layers.onionSkinOpacity",6,m.opacity+5);text("layers.onionSkinColors",6,m.colors+5);}

 }
 bool onProcessMessage(ui::Message* msg)override{
  if(msg->fromFilter()){
   if(shownOpacity_<0||colorOpen_)return false;
   if(msg->type()==ui::kMouseDownMessage){const auto mouse=static_cast<ui::MouseMessage*>(msg);const auto point=mouse->position();if(mouse->display()!=display()||!isVisible()||(!values_[shownOpacity_+2]->bounds().contains(point)&&!opacity_[shownOpacity_]->bounds().contains(point)))closeRange();}
   else if(msg->type()==ui::kFocusEnterMessage){auto next=static_cast<ui::FocusMessage*>(msg)->newFocus();if(next!=values_[shownOpacity_+2]&&next!=opacity_[shownOpacity_])closeRange();}
   return false;
  }
  return ui::Widget::onProcessMessage(msg);
 }
 std::function<void(bool)> popupOpen;
 void dismissTransient(){commitInputs();closeRange();}
 void verifyLanguage(){if(skip_->caption!=animationText(*this,"layers.skipDisabledFrames")||enabled_->caption!=animationText(*this,"layers.onionSkinEnabled")||playback_->caption!=animationText(*this,"layers.onionSkinDuringPlayback"))throw std::runtime_error("Animation setting locale not applied");const auto& m=metrics();if(skip_->bounds().y2()>enabled_->bounds().y||enabled_->bounds().y2()>playback_->bounds().y||fieldLeft()<8+font_.measure(animationText(*this,"layers.onionSkinOpacity")))throw std::runtime_error("Animation translated row overlap");}
 void smoke(){
  verifyLanguage();const auto original=settings_;skip_->Click();if(settings_.skipDisabledFrames==original.skipDisabledFrames)throw std::runtime_error("Animation skip toggle");settings_.onion.enabled=false;settings_.onion.showDuringPlayback=false;sync();enabled_->Click();if(!settings_.onion.enabled||!settings_.onion.showDuringPlayback||!values_[0]->isVisible())throw std::runtime_error("Onion enabled control transition");playback_->Click();scope_[1]->Click();if(settings_.onion.showDuringPlayback||!settings_.onion.allLayers)throw std::runtime_error("Onion scope/playback UI");const auto beforeFrames=settings_.onion.previousFrames;values_[0]->setText("7");values_[0]->Change();if(settings_.onion.previousFrames!=beforeFrames)throw std::runtime_error("Onion numeric text must stay draft");values_[0]->sync(beforeFrames);values_[0]->adjustNumber(1);if(settings_.onion.previousFrames!=std::min(8.,beforeFrames+1))throw std::runtime_error("Onion shared stepper updates accepted value");values_[2]->sync(.58);if(values_[2]->text()!="0.58")throw std::runtime_error("Onion shortest decimal display");values_[2]->setText("1/0");values_[2]->commit();if(values_[2]->value!=.58)throw std::runtime_error("Onion invalid expression restore");values_[0]->setText("2+3");ui::KeyMessage enter(ui::kKeyDownMessage,ui::kKeyEnter,ui::kKeyNoneModifier,0,0);values_[0]->onProcessMessage(&enter);values_[2]->setText("32.5");values_[2]->commit();if(settings_.onion.previousOpacity!=32.5)throw std::runtime_error("Onion fractional opacity");values_[2]->setText("125");values_[2]->commit();if(settings_.onion.previousFrames!=5||settings_.onion.previousOpacity!=100)throw std::runtime_error("Onion expressions/clamp");values_[3]->requestFocus();ui::Manager::getDefault()->dispatchMessages();openRange(1);opacity_[1]->changed(17);if(settings_.onion.nextOpacity!=17||values_[3]->text()!="17")throw std::runtime_error("Onion opacity slider / focused entry synchronization");
  const auto sliderPoint=opacity_[1]->bounds().center();ui::MouseMessage sliderPress(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,sliderPoint);sliderPress.setDisplay(display());sliderPress.setFromFilter(true);onProcessMessage(&sliderPress);if(shownOpacity_!=1)throw std::runtime_error("Onion range closed on own slider");
  ui::MouseMessage outside(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,bounds().origin()-gfx::Point(2*uiScale,2*uiScale));outside.setDisplay(display());outside.setFromFilter(true);onProcessMessage(&outside);if(shownOpacity_!=-1||rangeFilters_)throw std::runtime_error("Onion outside press did not close range");values_[3]->focus();if(shownOpacity_!=1)throw std::runtime_error("Focused opacity click failed to reopen range");ui::FocusMessage focusOther(ui::kFocusEnterMessage,values_[3],skip_);focusOther.setFromFilter(true);onProcessMessage(&focusOther);if(shownOpacity_!=-1)throw std::runtime_error("Onion keyboard focus did not close range");
  openRange(0);enabled_->Click();if(shownOpacity_!=-1||values_[0]->isVisible())throw std::runtime_error("Onion disable retained transient controls");enabled_->Click();if(!settings_.onion.enabled||!settings_.onion.showDuringPlayback)throw std::runtime_error("Onion reenabling playback default");color(0,true);if(settings_.onion.previousColor!=0x40332211)throw std::runtime_error("Animation color live settings");dismissTransient();skip_->requestFocus();ui::Manager::getDefault()->dispatchMessages();{bool done=false;int ticks=0;ui::Timer wait(16,this);wait.Tick.connect([&]{if(++ticks>=25){wait.stop();done=true;}});wait.start();ui::MessageLoop loop(manager());while(!done)loop.pumpMessages();manager()->invalidate();manager()->flushRedraw();manager()->dispatchMessages();manager()->flipAllDisplays();writeSmokeFrame(display()->nativeSurface().get(),std::filesystem::current_path()/"native"/"build"/"animation-settings-final.bmp");if(auto language=preferencesLanguage(*this))writeSmokeFrame(display()->nativeSurface().get(),std::filesystem::current_path()/"native"/"build"/("animation-settings-language-"+std::to_string(language->locale)+".bmp"));}settings_=original;sync();changed_();
 }
};
class AnimationSettingsDialog final:public PixelDialog {
 const PixelFont& font_;const Skin& skin_;animationprefs::Settings& settings_;
 AnimationSettingsControls* controls_;PixelButton *close_,*headerClose_,*reset_;std::u32string error_;
public:
 AnimationSettingsDialog(const PixelFont& font,const Skin& skin,const Skin& icons,const std::filesystem::path& markers,animationprefs::Settings& settings,std::function<void()> changed,std::shared_ptr<PreferencesLanguage> language={}):PixelDialog(skin,"",ui::PopupWindow::ClickBehavior::CloseOnClickInOtherWindow),font_(font),skin_(skin),settings_(settings){
  if(language)setProperty(language);setAutoRemap(false);setWantFocus(true);setEnterBehavior(ui::PopupWindow::EnterBehavior::DoNothingOnEnter);
  controls_=new AnimationSettingsControls(font,skin,icons,markers,settings,[this,changed]{changed();relayout();},language);addChild(controls_);
  controls_->popupOpen=[this](bool open){setClickBehavior(open?ui::PopupWindow::ClickBehavior::DoNothingOnClick:ui::PopupWindow::ClickBehavior::CloseOnClickInOtherWindow);};
  auto close=[this]{controls_->dismissTransient();closeWindow(nullptr);};
  close_=new PixelButton(font,skin,animationText(*this,"common.close"),close);addChild(close_);
  headerClose_=new PixelButton(font,skin,U"",close);headerClose_->iconSkin=&icons;headerClose_->icon="close";headerClose_->skinStyle="icon_button";addChild(headerClose_);
  reset_=new PixelButton(font,skin,animationText(*this,"common.reset"),[this,changed]{controls_->dismissTransient();settings_=animationprefs::Settings{};controls_->sync();changed();relayout();});reset_->iconSkin=&icons;reset_->icon="restore";reset_->iconWithCaption=true;addChild(reset_);
 }
 void setError(std::u32string error){error_=std::move(error);invalidate();}
 void relayout(){if(bounds().isEmpty())return;auto r=bounds();auto floor=minimumDialogSize(r.w);r.w=std::max(r.w,floor.w);r.h=std::max(r.h,floor.h);setBounds(r);invalidate();}
 void onResize(ui::ResizeEvent& ev)override{setBoundsQuietly(ev.bounds());auto r=bounds();controls_->setBounds({r.x,r.y+DialogLayout::bodyTop*uiScale,r.w,controls_->contentHeight(r.w/uiScale)*uiScale});layoutHeaderButton(headerClose_);const int closeWidth=std::max(55,font_.measure(close_->caption)+16),resetWidth=std::max(55,font_.measure(reset_->caption)+34);close_->setBounds({r.x2()-(closeWidth+6)*uiScale,r.y+DialogLayout::footer(r.h/uiScale)*uiScale,closeWidth*uiScale,textControlHeight*uiScale});reset_->setBounds({r.x+6*uiScale,r.y+DialogLayout::footer(r.h/uiScale)*uiScale,resetWidth*uiScale,textControlHeight*uiScale});}
 gfx::Size minimumDialogSize(int)const override{return {std::max({controls_->minimumWidth(),font_.measure(animationText(*this,"layers.animationSettings"))+34,font_.measure(animationText(*this,"layers.settingsLiveHint"))+12})*uiScale,(DialogLayout::bodyTop+controls_->contentHeight()+48)*uiScale};}
 void paintDialogContents(ui::PaintEvent& ev)override{auto& g=*ev.graphics();UiPaintScale scale(g);auto r=uiLogical(clientBounds());drawDialogTitle(font_,g,r,animationText(*this,"layers.animationSettings"));font_.draw(g,error_.empty()?animationText(*this,"layers.settingsLiveHint"):error_,r.x+6,r.y2()-42,skin_["text"]);}
 bool onProcessMessage(ui::Message* msg)override{if(msg->type()==ui::kCloseMessage)controls_->dismissTransient();if(msg->type()==ui::kKeyDownMessage&&static_cast<ui::KeyMessage*>(msg)->scancode()==ui::kKeyEsc){controls_->dismissTransient();closeWindow(nullptr);return true;}return PixelPopupWindow::onProcessMessage(msg);}
 void smoke(){const auto original=settings_;const auto geometry=bounds();
  for(int edge:{1,2,4,8,5,6,9,10}){setBounds(geometry);auto r=bounds();const gfx::Point from(edge&1?r.x+1:edge&2?r.x2()-1:r.x+r.w/2,edge&4?r.y+1:edge&8?r.y2()-1:r.y+r.h/2);auto send=[&](ui::MessageType type,gfx::Point p){ui::MouseMessage m(type,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,p);processDialogGeometry(&m);};const gfx::Point delta(edge&1?10000:edge&2?-10000:0,edge&4?10000:edge&8?-10000:0);send(ui::kMouseDownMessage,from);send(ui::kMouseMoveMessage,from+delta);send(ui::kMouseUpMessage,from+delta);auto result=bounds();auto floor=minimumDialogSize(result.w);if(result.w<floor.w||result.h<floor.h||(edge&1&&result.x2()!=r.x2())||(edge&4&&result.y2()!=r.y2()))throw std::runtime_error("Shared popup content floor / opposite edge");}setBounds(geometry);
  controls_->smoke();reset_->Click();if(settings_.onion.enabled||!settings_.skipDisabledFrames||settings_.onion.previousColor!=0xff5053ef)throw std::runtime_error("Animation scoped defaults");settings_=original;controls_->sync();relayout();}
};
}
