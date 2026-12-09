#pragma once
#include "layer_quick_actions.h"
#include "animation_settings_dialog.h"
#include "native_widgets.h"
#include "ui_scale.h"
#include "ui/popup_window.h"
#include "ui/resize_event.h"
#include "ui/message.h"
#include "ui/display.h"
#include "ui/tooltips.h"
#include <stdexcept>
namespace moon {
// Legacy LayerSettingsEditor.tsx quick-actions subdialog only. Unsupported
// actions remain in the model and order; native migration gaps are read-only.
class LayerQuickActionList final:public ui::Widget {
 const PixelFont& font_;const Skin& skin_;const Skin& icons_;
 layerquick::Actions& actions_;std::function<bool(const std::string&)> connected_;
 ui::Timer timer_{16,this};std::string dragged_;gfx::Point pointer_;int scroll_=0;
 PixelScrollBar* bar_;std::function<void()> changed_;
 int checkboxHover_=-1,checkboxPress_=-1,minimumWidth_=220;
 public: std::function<void(std::u32string)> hint;
 private:
 int page()const{return std::max(0,bounds().h/uiScale);}
 int maximum()const{return std::max(0,int(actions_.size())*18-page());}
 int contentWidth()const{return std::max(0,bounds().w/uiScale-(maximum()>0?10:0));}
 int rowAt(gfx::Point p)const {if(!bounds().contains(p)||p.x>=bounds().x+contentWidth()*uiScale)return -1;const int i=((p.y-bounds().y)/uiScale+scroll_)/18;return i<int(actions_.size())?i:-1;}
 void setScroll(int value){scroll_=std::clamp(value,0,maximum());bar_->configure(int(actions_.size())*18,page(),scroll_);bar_->setVisible(maximum()>0);invalidate();}
 void reorderAt(gfx::Point p){const int target=rowAt(p);if(target<0||dragged_.empty())return;const bool after=(p.y-bounds().y)/uiScale+scroll_>=target*18+9;const auto id=actions_[target].id;if(layerquick::reorder(actions_,dragged_,id,after)){changed_();invalidate();}}
public:
 LayerQuickActionList(const PixelFont& font,const Skin& skin,const Skin& icons,layerquick::Actions& actions,std::function<bool(const std::string&)> connected,std::function<void()> changed,std::shared_ptr<PreferencesLanguage> language={}):ui::Widget(ui::kGenericWidget),font_(font),skin_(skin),icons_(icons),actions_(actions),connected_(std::move(connected)),changed_(std::move(changed)){
  if(language)setProperty(language);for(const auto& item:layerquick::metadata())minimumWidth_=std::max(minimumWidth_,font_.measure(label(item.id))+66);bar_=new PixelScrollBar(skin,true);addChild(bar_);bar_->wheelStep=20;bar_->changed=[this](int value){setScroll(value);};timer_.Tick.connect([this]{edgeTick();});
 }
 ~LayerQuickActionList(){endDrag();}
 std::u32string label(const std::string& id)const{return animationText(*this,("native.layerQuick."+id).c_str());}
 int minimumWidth()const{return minimumWidth_;}
 void onResize(ui::ResizeEvent& ev)override{setBoundsQuietly(ev.bounds());bar_->setBounds({bounds().x2()-8*uiScale,bounds().y,8*uiScale,bounds().h});setScroll(scroll_);}
 void endDrag(){timer_.stop();dragged_.clear();checkboxPress_=-1;checkboxHover_=-1;if(hasCapture())releaseMouse();invalidate();}
 void edgeTick(){if(dragged_.empty()||!hasCapture()){endDrag();return;}const auto p=uiLocalPoint(pointer_,bounds().origin());const int direction=layerquick::edgeDirection(p.x,p.y,0,0,bounds().w/uiScale-8,page());if(direction){setScroll(scroll_+direction*12);reorderAt(pointer_);}}
 void onPaint(ui::PaintEvent& ev)override{
  auto& g=*ev.graphics();UiPaintScale scale(g);auto r=uiLogical(clientBounds());r.w=contentWidth();g.fillRect(skin_["background"],uiLogical(clientBounds()));g.saveClip();g.clipRect({r.x,r.y,r.w,r.h});
  for(int i=0;i<int(actions_.size());++i){int y=r.y+i*18-scroll_;if(y+18<=r.y||y>=r.y2())continue;const auto& a=actions_[i];const auto m=layerquick::find(a.id);const bool connected=connected_(a.id),available=a.enabled||(connected&&layerquick::count(actions_)<layerquick::limit);if(a.id==dragged_)g.fillRect(skin_["panel"],{r.x,y,r.w,18});icons_.draw(g,"move",{r.x+3,y+3,11,11},true);icons_.draw(g,m->icon,{r.x+19,y+3,11,11},true,connected?255:96);g.saveClip();g.clipRect({r.x+34,y,r.w-64,18});font_.draw(g,label(a.id),r.x+34,y+4,skin_[connected?"text":"muted"]);g.restoreClip();skin_.drawCheckbox(g,{r.x+r.w-22,y+1,20,16},a.enabled,checkboxHover_==i,checkboxPress_==i && checkboxHover_==i,available);}
  g.restoreClip();
 }
 bool onProcessMessage(ui::Message* msg)override{
  if(msg->type()==ui::kMouseLeaveMessage || msg->type()==ui::kFocusLeaveMessage){checkboxHover_=-1;if(msg->type()==ui::kFocusLeaveMessage){checkboxPress_=-1;if(dragged_.empty()&&hasCapture())releaseMouse();}invalidate();}
  if(checkboxPress_>=0&&!hasCapture()){checkboxPress_=-1;invalidate();}
  if(msg->type()==ui::kKeyDownMessage&&static_cast<ui::KeyMessage*>(msg)->scancode()==ui::kKeyEsc&&hasCapture()){endDrag();return true;}
  if(msg->type()==ui::kMouseMoveMessage || msg->type()==ui::kMouseEnterMessage){const auto point=static_cast<ui::MouseMessage*>(msg)->position();const int row=rowAt(point);const int next=point.x>=bounds().x+(contentWidth()-24)*uiScale?row:-1;if(next!=checkboxHover_){checkboxHover_=next;invalidate();}}
  if(msg->type()==ui::kMouseUpMessage && checkboxPress_>=0){const int row=checkboxPress_;checkboxPress_=-1;if(hasCapture())releaseMouse();const auto point=static_cast<ui::MouseMessage*>(msg)->position();if(rowAt(point)==row && point.x>=bounds().x+(contentWidth()-24)*uiScale){const auto id=actions_[row].id;if(layerquick::toggle(actions_,id,!actions_[row].enabled,connected_))changed_();}invalidate();return true;}
  if(!dragged_.empty()&&msg->type()==ui::kFocusLeaveMessage){endDrag();return false;}
  if(msg->type()==ui::kMouseWheelMessage){auto m=static_cast<ui::MouseMessage*>(msg);setScroll(scroll_+m->wheelDelta().y*18);return true;}
  if(msg->type()==ui::kMouseDownMessage){auto m=static_cast<ui::MouseMessage*>(msg);if(!m->left())return false;const int i=rowAt(m->position());if(i<0)return false;const auto p=uiLocalPoint(m->position(),bounds().origin());if(p.x<17){endDrag();dragged_=actions_[i].id;pointer_=m->position();requestFocus();captureMouse();timer_.start();invalidate();return true;}if(p.x>=contentWidth()-24){checkboxHover_=checkboxPress_=i;captureMouse();invalidate();return true;}return true;}
  if(msg->type()==ui::kMouseMoveMessage&&!dragged_.empty()){if(!hasCapture()){endDrag();return false;}pointer_=static_cast<ui::MouseMessage*>(msg)->position();reorderAt(pointer_);return true;}
  if(msg->type()==ui::kMouseMoveMessage&&dragged_.empty()){const int i=rowAt(static_cast<ui::MouseMessage*>(msg)->position());if(hint)hint(i>=0&&!connected_(actions_[i].id)?animationText(*this,"native.layerSettings.unavailable"):U"");}
  if(msg->type()==ui::kMouseUpMessage&&!dragged_.empty()){endDrag();return true;}
  return ui::Widget::onProcessMessage(msg);
 }
 void smoke(){
  const auto originalBounds=bounds();ui::ResizeEvent compactSizeEvent(this,{originalBounds.x,originalBounds.y,originalBounds.w,54*uiScale});onResize(compactSizeEvent);if(!bar_->isVisible()||maximum()<=0)throw std::runtime_error("Quick actions overflow scrollbar missing");ui::ResizeEvent restore(this,originalBounds);onResize(restore);
  const auto original=actions_;const auto first=actions_.front().id;auto point=bounds().origin()+gfx::Point(5*uiScale,5*uiScale);ui::MouseMessage down(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,point);down.setDisplay(display());onProcessMessage(&down);if(!hasCapture()||dragged_!=first)throw std::runtime_error("Quick actions drag capture");
  point.y=bounds().y+35*uiScale;ui::MouseMessage move(ui::kMouseMoveMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,point);onProcessMessage(&move);if(actions_[1].id!=first||!hasCapture())throw std::runtime_error("Quick actions live reorder loses capture");pointer_={bounds().x+5*uiScale,bounds().y2()-1};edgeTick();if(scroll_!=12)throw std::runtime_error("Quick actions edge scroll");ui::MouseMessage up(ui::kMouseUpMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,point);onProcessMessage(&up);if(hasCapture()||!dragged_.empty()||timer_.isRunning())throw std::runtime_error("Quick actions capture release");actions_=original;setScroll(0);changed_();
  const auto checkboxPoint=gfx::Point(bounds().x+(contentWidth()-12)*uiScale,bounds().y+5*uiScale);ui::MouseMessage checkDown(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,checkboxPoint);checkDown.setDisplay(display());onProcessMessage(&checkDown);if(checkboxPress_!=0||!hasCapture())throw std::runtime_error("Quick checkbox press capture");endDrag();if(checkboxPress_!=-1||hasCapture())throw std::runtime_error("Quick checkbox page cancellation");ui::MouseMessage cancelledUp(ui::kMouseUpMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,checkboxPoint);onProcessMessage(&cancelledUp);if(actions_!=original)throw std::runtime_error("Cancelled quick checkbox toggled after returning");
  onProcessMessage(&checkDown);ui::KeyMessage escape(ui::kKeyDownMessage,ui::kKeyEsc,ui::kKeyNoneModifier,0,0);onProcessMessage(&escape);if(checkboxPress_!=-1||hasCapture()||actions_!=original)throw std::runtime_error("Quick checkbox Escape cancellation");
  onProcessMessage(&checkDown);onProcessMessage(&cancelledUp);if(actions_[0].enabled==original[0].enabled)throw std::runtime_error("Quick checkbox live toggle");actions_=original;changed_();
 }
};
// Clipped native body adapts Legacy modal-body scrolling; chrome stays fixed.
class LayerSettingsBody final:public ui::Widget {
public:
 std::function<void(ui::PaintEvent&)> paint;
 std::function<void(int)> scroll;
 LayerSettingsBody():ui::Widget(ui::kGenericWidget){setTransparent(true);}
 void onResize(ui::ResizeEvent& ev)override{setBoundsQuietly(ev.bounds());}
 void onPaint(ui::PaintEvent& ev)override{if(paint)paint(ev);}
 bool onProcessMessage(ui::Message* msg)override{if(msg->type()==ui::kMouseWheelMessage&&scroll){scroll(static_cast<ui::MouseMessage*>(msg)->wheelDelta().y*20);return true;}return ui::Widget::onProcessMessage(msg);}
};
// Both icons are existing Legacy assets; the button material stays reusable.
class LayerQuickEntry final:public PixelButton {
 const Skin& icons_;
public:
 LayerQuickEntry(const PixelFont& font,const Skin& skin,const Skin& icons,std::function<void()> action):PixelButton(font,skin,U"",std::move(action)),icons_(icons){iconSkin=&icons;icon="properties";iconWithCaption=true;}
 void onPaint(ui::PaintEvent& ev)override{PixelButton::onPaint(ev);auto& g=*ev.graphics();UiPaintScale scale(g);auto r=uiLogical(clientBounds());icons_.draw(g,"right",{r.x2()-16,r.y+(r.h-11)/2,11,11},true,isSelected()||hasMouse()?255:128);}
};
class LayerQuickActionsDialog final:public PixelDialog {
 const PixelFont& font_;const Skin& skin_;const Skin& icons_;layerquick::Actions& actions_;std::function<bool(const std::string&)> connected_;
 LayerQuickActionList* list_;PixelButton *close_,*headerClose_,*reset_;std::function<void()> changed_;
 PixelSlider* density_=nullptr;int densityValue_=0;
 PixelButton *side_=nullptr,*quick_=nullptr;
 ui::TooltipManager* tips_=nullptr;
 LayerSettingsBody *viewport_=nullptr,*body_=nullptr;PixelScrollBar* bodyScroll_=nullptr;AnimationSettingsControls* animation_=nullptr;int bodyOffset_=0;bool hidden_=false,autoHide_=true,quickPage_=false;gfx::Rect mainGeometry_,quickGeometry_;
 std::function<void(bool)> modeChanged_,sideChanged_;std::function<void()> panelReset_;

 std::u32string error_,hint_;int drag_=0;gfx::Point start_;gfx::Rect original_;
public:
 LayerQuickActionsDialog(const PixelFont& font,const Skin& skin,const Skin& icons,layerquick::Actions& actions,std::function<bool(const std::string&)> connected,std::function<void()> changed,std::shared_ptr<PreferencesLanguage> language={}):PixelDialog(skin,"",ui::PopupWindow::ClickBehavior::CloseOnClickInOtherWindow),font_(font),skin_(skin),icons_(icons),actions_(actions),connected_(connected),changed_(std::move(changed)){
  if(language)setProperty(language);setAutoRemap(false);setWantFocus(true);list_=new LayerQuickActionList(font,skin,icons,actions,std::move(connected),[this]{changed_();updateQuickEntry();invalidate();},language);addChild(list_);list_->hint=[this](std::u32string text){if(hint_!=text){hint_=std::move(text);invalidate();}};close_=new PixelButton(font,skin,animationText(*this,"common.close"),[this]{list_->endDrag();if(quickPage_){showQuickPage(false);return;}closeWindow(nullptr);});addChild(close_);headerClose_=new PixelButton(font,skin,U"",[this]{list_->endDrag();if(quickPage_){showQuickPage(false);return;}closeWindow(nullptr);});headerClose_->iconSkin=&icons;headerClose_->icon="close";headerClose_->skinStyle="icon_button";addChild(headerClose_);reset_=new PixelButton(font,skin,animationText(*this,"common.reset"),[this]{list_->endDrag();if(panelReset_)try{panelReset_();}catch(...){return;}actions_=layerquick::normalize({});changed_();updateQuickEntry();list_->invalidate();invalidate();});reset_->iconSkin=&icons;reset_->icon="restore";reset_->iconWithCaption=true;addChild(reset_);
 }
 ~LayerQuickActionsDialog(){list_->endDrag();}
 std::u32string densityLabel(int value)const{static const char* keys[]{"compact","normal","detailed","expanded","large","huge"};return animationText(*this,(std::string("layers.density.")+keys[std::clamp(value,0,5)]).c_str());}
 std::u32string densityDescription(int value)const{static const char* keys[]{"compact","normal","detailed","expanded","large","huge"};return animationText(*this,(std::string("layers.density.")+keys[std::clamp(value,0,5)]+"Description").c_str());}
 void updateDensityTip(){if(tips_&&density_){tips_->removeTooltipFor(density_);tips_->addTooltipFor(density_,utf8Text(densityLabel(densityValue_)+U"\n"+densityDescription(densityValue_)));}}
 void setDensity(int value,std::function<void(int)> changed){densityValue_=value;density_=new PixelSlider(font_,skin_);density_->minimum=0;density_->maximum=5;density_->percentage=false;density_->numberSuffix=U"";density_->value=value;density_->valueLabel=[this](int value){return densityLabel(value);};density_->changed=[this,changed](int next){densityValue_=next;density_->value=next;density_->invalidate();changed(next);updateDensityTip();invalidate();};addChild(density_);}
 void syncPanel(){if(!side_)return;side_->active=autoHide_;side_->invalidate();if(animation_)animation_->setVisible(!hidden_);if(density_)density_->setVisible(!hidden_);layoutMain();invalidate();}
 void setPanelSettings(const Skin& icons,bool hidden,bool autoHide,std::function<void(bool)> modeChanged,std::function<void(bool)> sideChanged,animationprefs::Settings& animationSettings,const std::filesystem::path& markers,std::function<void()> animationChanged,std::function<void()> reset,std::shared_ptr<PreferencesLanguage> language={}){hidden_=false;autoHide_=autoHide;modeChanged_=std::move(modeChanged);sideChanged_=std::move(sideChanged);
 side_=new PreferenceTextControl<PixelSwitch>(font_,skin_,animationText(*this,"layers.sideDockAutoHide"),autoHide_,[this](bool next){try{sideChanged_(next);autoHide_=next;}catch(...){}syncPanel();});addChild(side_);
 tips_=new ui::TooltipManager;addChild(tips_);updateDensityTip();
 tips_->addTooltipFor(side_,utf8Text(animationText(*this,"layers.sideDockAutoHideDescription")));
 viewport_=new LayerSettingsBody;addChild(viewport_);body_=new LayerSettingsBody;viewport_->addChild(body_);
 bodyScroll_=new PixelScrollBar(skin_,true);addChild(bodyScroll_);bodyScroll_->wheelStep=20;bodyScroll_->changed=[this](int value){bodyOffset_=value;layoutMain();};
 viewport_->scroll=body_->scroll=[this](int delta){bodyOffset_+=delta;layoutMain();};
 animation_=new AnimationSettingsControls(font_,skin_,icons,markers,animationSettings,[this,animationChanged]{animationChanged();layoutMain();},std::move(language));body_->addChild(animation_);
 animation_->popupOpen=[this](bool open){setClickBehavior(open?ui::PopupWindow::ClickBehavior::DoNothingOnClick:ui::PopupWindow::ClickBehavior::CloseOnClickInOtherWindow);};
 body_->paint=[this](ui::PaintEvent& ev){auto& g=*ev.graphics();UiPaintScale scale(g);auto r=uiLogical(body_->clientBounds());font_.draw(g,animationText(*this,"layers.thumbnailSize"),r.x+6,r.y,skin_["text"]);};
 quick_=new LayerQuickEntry(font_,skin_,icons,[this]{openQuickDialog();});addChild(quick_);updateQuickEntry();
 for(auto control:{static_cast<ui::Widget*>(side_),static_cast<ui::Widget*>(quick_),static_cast<ui::Widget*>(density_)})if(control){removeChild(control);body_->addChild(control);}
 panelReset_=[this,reset]{animation_->dismissTransient();reset();animation_->sync();hidden_=false;autoHide_=true;densityValue_=0;if(density_){density_->value=0;density_->invalidate();}updateDensityTip();syncPanel();};syncPanel();
 }
 void openQuickDialog(bool verify=false){
  if(animation_)animation_->dismissTransient();setClickBehavior(ui::PopupWindow::ClickBehavior::DoNothingOnClick);
  LayerQuickActionsDialog popup(font_,skin_,icons_,actions_,connected_,[this]{changed_();updateQuickEntry();},preferencesLanguage(*this));popup.setDisplay(display(),false);auto size=popup.minimumDialogSize(0);size.h=std::max(size.h,250*uiScale);const auto area=display()->bounds();popup.setBounds({std::clamp(bounds().x+16*uiScale,area.x,std::max(area.x,area.x2()-size.w)),std::clamp(bounds().y+20*uiScale,area.y,std::max(area.y,area.y2()-size.h)),size.w,size.h});ui::Timer check(30,&popup);if(verify){check.Tick.connect([&]{check.stop();if(!isVisible())throw std::runtime_error("Layer settings disappeared under quick actions");popup.list_->smoke();popup.closeWindow(nullptr);});check.start();}popup.openWindowInForeground();setClickBehavior(ui::PopupWindow::ClickBehavior::CloseOnClickInOtherWindow);requestFocus();invalidate();
 }
 void updateQuickEntry(){if(!quick_)return;quick_->caption=animationText(*this,"layers.quickActions")+U"  "+unicodeText(std::to_string(layerquick::count(actions_))+" / 5");quick_->invalidate();}
 mutable int summaryWidth_=-1;mutable std::vector<std::u32string> summaryLines_;
 std::vector<std::u32string> summaryLines()const{const int width=std::max(100,bounds().w/uiScale-12);if(width!=summaryWidth_){summaryWidth_=width;summaryLines_=preferenceLines(font_,animationText(*this,"layers.quickActionsDescription"),width);}return summaryLines_;}
 mutable int sideWidth_=-1,sideHeight_=20;
 int sideHeight()const{const int width=std::max(100,bounds().w/uiScale-66);if(width!=sideWidth_){sideWidth_=width;sideHeight_=std::max(20,int(preferenceLines(font_,side_->caption,width).size())*11+8);}return sideHeight_;}
 int animationY()const{return 38+sideHeight()+6;}
 void setQuickGeometry(gfx::Rect geometry){quickGeometry_=geometry;}
 gfx::Rect quickGeometry()const{return quickPage_?bounds():quickGeometry_;}
 gfx::Rect mainGeometry()const{return quickPage_?mainGeometry_:bounds();}
 bool quickPage()const{return quickPage_;}
 void showQuickPage(bool next){if(!side_||quickPage_==next)return;if(animation_)animation_->dismissTransient();list_->endDrag();if(next)mainGeometry_=bounds();else quickGeometry_=bounds();quickPage_=next;updateQuickEntry();auto target=next?quickGeometry_:mainGeometry_;if(target.isEmpty()){const auto center=bounds().center();target={center.x-140*uiScale,center.y-150*uiScale,280*uiScale,300*uiScale};}const auto floor=minimumDialogSize(target.w);target.w=std::max(target.w,floor.w);target.h=std::max(target.h,floor.h);if(display()){const auto view=display()->bounds();target.x=std::clamp(target.x,view.x,std::max(view.x,view.x2()-target.w));target.y=std::clamp(target.y,view.y,std::max(view.y,view.y2()-target.h));}setBounds(target);requestFocus();invalidate();}
 void setError(std::u32string text){error_=std::move(text);invalidate();}
 int listTop()const{return DialogLayout::bodyTop+(!side_&&density_?42:0);}
 int mainContentHeight()const{return hidden_?38+sideHeight()+28:animationY()+animation_->contentHeight()+26;}
 void layoutMain(){
  if(!viewport_||bounds().isEmpty())return;
  const auto r=bounds();const bool main=!quickPage_;for(auto b:{side_,quick_})b->setVisible(main);viewport_->setVisible(main);bodyScroll_->setVisible(false);
  const int page=std::max(20,r.h/uiScale-DialogLayout::bodyTop-32),height=mainContentHeight();const bool overflow=height>page;bodyScroll_->setVisible(main&&overflow);const int reserved=overflow?10:0;
  bodyOffset_=std::clamp(bodyOffset_,0,std::max(0,height-page));bodyScroll_->configure(height,page,bodyOffset_);
  viewport_->setBounds({r.x,r.y+DialogLayout::bodyTop*uiScale,r.w-reserved*uiScale,page*uiScale});
  bodyScroll_->setBounds({r.x2()-10*uiScale,r.y+DialogLayout::bodyTop*uiScale,8*uiScale,page*uiScale});
  body_->setBounds({r.x,r.y+(DialogLayout::bodyTop-bodyOffset_)*uiScale,r.w-reserved*uiScale,height*uiScale});viewport_->invalidate();
  const auto b=body_->bounds();auto place=[&](ui::Widget* c,int y,int h=textControlHeight){c->setBounds({b.x+6*uiScale,b.y+y*uiScale,b.w-12*uiScale,h*uiScale});};
  const int available=b.w/uiScale-12,left=(available+UiSpacing::sharedBorder)/2;
  if(density_){density_->setVisible(main&&!hidden_);place(density_,12);}
  place(side_,38,sideHeight());animation_->setVisible(main&&!hidden_);animation_->setBounds({b.x,b.y+animationY()*uiScale,b.w,animation_->contentHeight(b.w/uiScale)*uiScale});
  place(quick_,hidden_?38+sideHeight()+6:animationY()+animation_->contentHeight()+6);
 }
 void onResize(ui::ResizeEvent& ev)override{setBoundsQuietly(ev.bounds());const auto r=bounds();const bool main=side_&&!quickPage_;list_->setVisible(!main);reset_->setVisible(!side_||main);layoutMain();list_->setBounds({r.x+6*uiScale,r.y+listTop()*uiScale,r.w-12*uiScale,std::max(20*uiScale,r.h-(listTop()+48)*uiScale)});const int closeWidth=std::max(55,font_.measure(close_->caption)+16),resetWidth=std::max(55,font_.measure(reset_->caption)+34);close_->setBounds({r.x2()-(closeWidth+6)*uiScale,r.y+DialogLayout::footer(r.h/uiScale)*uiScale,closeWidth*uiScale,textControlHeight*uiScale});reset_->setBounds({r.x+6*uiScale,r.y+DialogLayout::footer(r.h/uiScale)*uiScale,resetWidth*uiScale,textControlHeight*uiScale});if(!side_&&density_)density_->setBounds({r.x+6*uiScale,r.y+(DialogLayout::bodyTop+26)*uiScale,r.w-12*uiScale,textControlHeight*uiScale});layoutHeaderButton(headerClose_);}
 gfx::Size minimumDialogSize(int)const override{return {std::max({210,!side_||quickPage_?list_->minimumWidth()+12:0,animation_&&!quickPage_?animation_->minimumWidth()+10:0,font_.measure(animationText(*this,"layers.thumbnailSize"))+22,font_.measure(animationText(*this,"layers.quickActions"))+90,font_.measure(animationText(*this,"layers.settingsLiveHint"))+12,0})*uiScale,(side_&&!quickPage_?227:listTop()+68)*uiScale};}
 void paintDialogContents(ui::PaintEvent& ev)override{auto& g=*ev.graphics();UiPaintScale scale(g);const auto r=uiLogical(clientBounds());drawDialogTitle(font_,g,r,animationText(*this,side_&&!quickPage_?"layers.settings":"layers.quickActions"));font_.draw(g,error_.empty()?hint_:error_,r.x+6,r.y2()-42,skin_["text"]);}
 void smokeAnimation(){animation_->smoke();}
 bool onProcessMessage(ui::Message* msg)override{
  if(msg->type()==ui::kCloseMessage){if(animation_)animation_->dismissTransient();list_->endDrag();drag_=0;if(hasCapture())releaseMouse();}
  if(msg->type()==ui::kMouseLeaveMessage)return true;
  if(msg->type()==ui::kKeyDownMessage&&static_cast<ui::KeyMessage*>(msg)->scancode()==ui::kKeyEsc){if(animation_)animation_->dismissTransient();list_->endDrag();if(quickPage_){showQuickPage(false);return true;}closeWindow(nullptr);return true;}
  if(msg->type()==ui::kFocusLeaveMessage){list_->endDrag();drag_=0;if(hasCapture())releaseMouse();}
  return PixelPopupWindow::onProcessMessage(msg);
 }
 void captureLanguage(const char* page){auto language=preferencesLanguage(*this);if(!language||!(language->locale==1||language->locale==4||language->locale==5))return;bool done=false;int ticks=0;ui::Timer paint(16,this);paint.Tick.connect([&]{if(++ticks>=25){paint.stop();done=true;}});paint.start();ui::MessageLoop loop(manager());while(!done){loop.pumpMessages();manager()->flipAllDisplays();}manager()->invalidate();invalidate();manager()->flushRedraw();manager()->dispatchMessages();manager()->flipAllDisplays();{std::ofstream layout(std::filesystem::current_path()/"native"/"build"/(std::string("layer-settings-language-")+std::to_string(language->locale)+"-"+page+"-geometry.txt"));const auto r=bounds();layout<<r.x<<","<<r.y<<","<<r.w<<","<<r.h<<" visible="<<isVisible()<<" transparent="<<isTransparent()<<" self="<<this;gfx::Region drawable;getDrawableRegion(drawable,ui::Widget::kCutTopWindows);const auto box=drawable.bounds();layout<<" drawable="<<box.x<<","<<box.y<<","<<box.w<<","<<box.h;for(auto window:display()->getWindows()){const auto area=window->bounds();layout<<"\nwindow "<<window<<" visible="<<window->isVisible()<<" type="<<typeid(*window).name()<<" bounds="<<area.x<<","<<area.y<<","<<area.w<<","<<area.h;gfx::Region wr;window->getDrawableRegion(wr,ui::Widget::kCutTopWindowsAndUseChildArea);layout<<" drawsPopupCenter="<<wr.contains(bounds().center());}for(auto child:children()){const auto area=child->bounds();layout<<"\nchild "<<typeid(*child).name()<<" visible="<<child->isVisible()<<" bounds="<<area.x<<","<<area.y<<","<<area.w<<","<<area.h;}for(const auto& area:drawable)layout<<"\ndraw="<<area.x<<","<<area.y<<","<<area.w<<","<<area.h;layout<<"\nlayers="<<display()->layers().size();for(auto layer:display()->layers()){auto clip=layer->clipRegion().bounds();layout<<"\nlayer "<<layer.get()<<" clip="<<clip.x<<","<<clip.y<<","<<clip.w<<","<<clip.h;}}std::string chromeFailure;{auto expected=os::instance()->makeRgbaSurface(bounds().w,bounds().h);expected->clear();{ui::Graphics reference(expected);ui::PaintEvent event(this,&reference);onPaint(event);}gfx::Region chrome;getDrawableRegion(chrome,ui::Widget::kCutTopWindows);const auto actual=display()->nativeSurface();os::SurfaceLock lockExpected(expected.get()),lockActual(actual.get());for(const auto& area:chrome)for(int y=area.y;y<area.y2()&&chromeFailure.empty();++y)for(int x=area.x;x<area.x2();++x){const auto color=expected->getPixel(x-bounds().x,y-bounds().y),found=actual->getPixel(x,y);if(gfx::geta(color)==255&&found!=color){chromeFailure="Foreground chrome mismatch locale="+std::to_string(language->locale)+" page="+page+" at="+std::to_string(x)+","+std::to_string(y)+" expected="+std::to_string(color)+" actual="+std::to_string(found);break;}}}if(!chromeFailure.empty()){writeSmokeFrame(display()->nativeSurface().get(),std::filesystem::current_path()/"native"/"build"/"layer-settings-chrome-failed.bmp");throw std::runtime_error(chromeFailure);}writeSmokeFrame(display()->backLayer()->surface().get(),std::filesystem::current_path()/"native"/"build"/(std::string("layer-settings-language-")+std::to_string(language->locale)+"-"+page+"-back.bmp"));writeSmokeFrame(display()->nativeSurface().get(),std::filesystem::current_path()/"native"/"build"/(std::string("layer-settings-language-")+std::to_string(language->locale)+"-"+page+".bmp"));}
 void smoke(){if(side_)openQuickDialog(true);captureLanguage("initial");if(close_->caption!=animationText(*this,"common.close")||reset_->caption!=animationText(*this,"common.reset"))throw std::runtime_error("Layer settings language not applied");const auto originalActions=actions_;if(side_)showQuickPage(true);if(bounds().w<list_->minimumWidth()*uiScale)throw std::runtime_error("Translated quick labels exceed page width");list_->smoke();if(actions_!=originalActions)throw std::runtime_error("Localized quick page changed restored action data");captureLanguage("quick");if(side_){showQuickPage(false);captureLanguage("main");}if(side_){const auto autoHide=autoHide_;side_->Click();if(autoHide_==autoHide)throw std::runtime_error("Panel side auto-hide live settings");side_->Click();if(autoHide_!=autoHide)throw std::runtime_error("Panel settings restoration");}if(density_){const auto original=densityValue_;density_->changed(5);if(densityValue_!=5)throw std::runtime_error("Density slider upper value");density_->changed(0);if(densityValue_!=0)throw std::runtime_error("Density slider lower value");density_->changed(original);}}
};
}
