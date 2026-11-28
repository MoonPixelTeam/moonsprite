#include "canvas_reference_dialog.h"
#include "ui/message.h"
#include "ui/resize_event.h"
#include "ui/manager.h"
#include "ui/tooltips.h"
#include <iomanip>
#include <sstream>
namespace moon {namespace {
std::string number(double n){std::ostringstream s;s<<std::setprecision(12)<<n;return s.str();}
// Legacy NumberInput's scrub/stepper is one grouped reference transaction.
class ReferenceEntry final:public PixelEntry {
 bool gestureActive_=false;
 const PixelFont& font_;
public:
 std::function<void(bool)> gesture;
 ReferenceEntry(const PixelFont& font,const Skin& skin):PixelEntry(font,skin),font_(font){}
 bool onProcessMessage(ui::Message* msg)override{
  if(isEnabled()&&msg->type()==ui::kMouseDownMessage){const auto m=static_cast<ui::MouseMessage*>(msg);if(m->left()&&(m->position().x<bounds().x+4*uiScale||(m->position().x>=bounds().x2()-std::max(fontSuffixWidth(),18*uiScale)))){gestureActive_=true;if(gesture)gesture(false);}}
  const bool handled=PixelEntry::onProcessMessage(msg);
  if(gestureActive_&&(msg->type()==ui::kMouseUpMessage||msg->type()==ui::kFocusLeaveMessage||!hasCapture())){gestureActive_=false;if(gesture)gesture(true);}
  return handled;
 }
 int fontSuffixWidth()const{return (font_.measure(suffix)+4)*uiScale;}
};
class ReferenceSlider final:public PixelSlider {
 int percentScale_;bool dragging_=false,keyActive_=false;
 void publish(int next,bool shift){next=std::clamp(next,minimum,maximum);if(shift&&next!=minimum&&next!=maximum){const int stride=percentScale_?10*percentScale_:5;next=std::clamp(int(std::floor(double(next)/stride+.5))*stride,minimum,maximum);}if(next!=value){value=next;if(changed)changed(value);invalidate();}}
 void end(){if(dragging_||keyActive_){dragging_=keyActive_=false;if(hasCapture())releaseMouse();if(interactionCommit)interactionCommit();}}
public:
 ReferenceSlider(const PixelFont& font,const Skin& skin,int percentScale):PixelSlider(font,skin),percentScale_(percentScale){}
 ~ReferenceSlider(){end();}
 bool onProcessMessage(ui::Message* message)override{if(!isEnabled()){end();return PixelSlider::onProcessMessage(message);}if(message->type()==ui::kFocusLeaveMessage)end();
  if(message->type()==ui::kMouseWheelMessage){auto m=static_cast<ui::MouseMessage*>(message);if(m->wheelDelta().y){const int stride=m->shiftPressed()?(percentScale_?10*percentScale_:5):1;if(interactionBegin)interactionBegin();publish(value+(m->wheelDelta().y<0?stride:-stride),false);if(interactionCommit)interactionCommit();}return true;}
  if(message->type()==ui::kMouseDownMessage||message->type()==ui::kMouseMoveMessage||message->type()==ui::kMouseUpMessage){auto m=static_cast<ui::MouseMessage*>(message);if(message->type()==ui::kMouseDownMessage&&m->left()){requestFocus();captureMouse();dragging_=true;if(interactionBegin)interactionBegin();}if(dragging_){if(!hasCapture()){end();return true;}const auto r=bounds();const double t=std::clamp(double(m->position().x-r.x-uiScale)/std::max(1,r.w-2*uiScale-1),0.,1.);publish(int(std::floor(minimum+t*(maximum-minimum)+.5)),m->shiftPressed());if(message->type()==ui::kMouseUpMessage&&m->left())end();return true;}}
  if(message->type()==ui::kKeyUpMessage&&keyActive_){end();return true;}
  if(message->type()==ui::kKeyDownMessage){auto k=static_cast<ui::KeyMessage*>(message);int next=value;switch(k->scancode()){case ui::kKeyLeft:case ui::kKeyDown:--next;break;case ui::kKeyRight:case ui::kKeyUp:++next;break;case ui::kKeyHome:next=minimum;break;case ui::kKeyEnd:next=maximum;break;case ui::kKeyPageUp:next+=std::max(1,(maximum-minimum)/10);break;case ui::kKeyPageDown:next-=std::max(1,(maximum-minimum)/10);break;default:return PixelSlider::onProcessMessage(message);}if(!keyActive_){keyActive_=true;if(interactionBegin)interactionBegin();}publish(next,k->shiftPressed());return true;}
  return PixelSlider::onProcessMessage(message);
 }
};
class ReferenceLabel final:public ui::Widget {
 PixelEntry* field_;std::function<void(bool)> gesture_;bool dragging_=false;int lastX_=0;
public:
 ReferenceLabel(PixelEntry* field,std::function<void(bool)> gesture):ui::Widget(ui::kGenericWidget),field_(field),gesture_(std::move(gesture)){setTransparent(true);}
 void finish(){if(dragging_){dragging_=false;if(hasCapture())releaseMouse();gesture_(true);}}
 ~ReferenceLabel(){finish();}
 bool onProcessMessage(ui::Message* msg)override{if(dragging_&&(!hasCapture()||!field_->isEnabled()))finish();if(msg->type()==ui::kMouseDownMessage){auto m=static_cast<ui::MouseMessage*>(msg);if(m->left()&&field_->isEnabled()){lastX_=m->position().x;gesture_(false);dragging_=true;captureMouse();return true;}}if(dragging_&&msg->type()==ui::kMouseMoveMessage){auto m=static_cast<ui::MouseMessage*>(msg);const double delta=double(m->position().x-lastX_)/uiScale;lastX_=m->position().x;const auto next=std::clamp(field_->numericValue()+delta*field_->numericStep*(m->shiftPressed()?10:1),field_->numericMinimum,field_->numericMaximum);field_->setText(number(next));field_->Change();return true;}if(dragging_&&(msg->type()==ui::kMouseUpMessage||msg->type()==ui::kFocusLeaveMessage)){finish();return true;}return ui::Widget::onProcessMessage(msg);}
};
}
std::u32string CanvasReferenceDialog::text(const char* key)const{return preferenceMessage(const_cast<CanvasReferenceDialog&>(*this),unicodeText(key));}
double CanvasReferenceDialog::value(int i)const{const auto r=read_();if(!r)return 0;const double values[]{r->x,r->y,r->width/r->initial.value_or(*r).width*100,r->angle,r->opacity.value_or(1)*100};return i==4?std::floor(values[i]+.5):std::floor(values[i]*100+.5)/100;}
CanvasReferenceDialog::CanvasReferenceDialog(const PixelFont& font,const Skin& skin,const Skin& icons,std::function<const CanvasReference*()> read,std::function<void(ReferencePatch)> update,std::function<void(int)> action,std::function<void(bool)> gesture,std::shared_ptr<PreferencesLanguage> language)
 :PixelDialog(skin,"",ClickBehavior::CloseOnClickInOtherWindow),font_(font),skin_(skin),read_(std::move(read)),update_(std::move(update)),action_(std::move(action)),gesture_(std::move(gesture)){
 if(language)setProperty(language);setAutoRemap(false);setWantFocus(true);for(auto key:{"reference.scale","reference.angle","reference.opacity"})labelWidth_=std::max(labelWidth_,font_.measure(text(key)));labelWidth_=std::max(labelWidth_,font_.measure(U"X"));
 for(int i=0;i<5;++i){auto field=new ReferenceEntry(font,skin);fields_[i]=field;field->numeric=true;field->deferredNumeric=true;field->numericExpressionFilter=true;field->numericSteppers=true;field->numericMinimum=i==2?.01:i==4?0:-std::numeric_limits<double>::max();field->numericMaximum=i==4?100:std::numeric_limits<double>::max();field->numericValue=[this,i]{return value(i);};field->numericMounted=[this,field]{return !finished_&&isVisible()&&field->isEnabled();};field->numericStep=i==0||i==1||i==3?.01:1;field->suffix=i==2||i==4?U"%":i==3?U"°":U"";field->gesture=[this](bool end){gesture_(end);};addChild(field);auto commit=[this,i]{if(syncing_)return;try{std::size_t used=0;const auto value=std::stod(fields_[i]->text(),&used);if(used==fields_[i]->text().size())change(i,value);}catch(const std::exception&){}};field->Change.connect(commit);field->deferredCommit=commit;labels_[i]=new ReferenceLabel(field,gesture_);addChild(labels_[i]);field->blur=[this]{sync();};field->accept=[this]{gesture_(true);sync();};field->cancel=[this]{dismiss();};field->focus=[this,i]{const int next=i>=2?i-2:-1;if(expanded_!=next){const auto previous=minimumDialogSize(0);expanded_=next;const auto nextSize=minimumDialogSize(0);auto box=bounds();box.h+=nextSize.h-previous.h;setBounds(box);layout();invalidate();}};}
 for(int i=0;i<3;++i){auto slider=new ReferenceSlider(font,skin,i==0?100:i==2?1:0);sliders_[i]=slider;addChild(slider);slider->interactionBegin=[this]{gesture_(false);};slider->interactionCommit=[this]{gesture_(true);};slider->interactionCancel=[this]{gesture_(true);};slider->changed=[this,i](int n){change(i+2,i==0?n/100.:double(n));};slider->valueLabel=[i](int n){return unicodeText(number(i==0?n/100.:double(n)))+(i==1?U"°":U"%");};}
 const std::u32string labels[]{text("reference.flipX"),text("reference.flipY"),U"",U"",U"",U"",U""};const char* glyphs[]{"","","unlock","export","refresh","canvasTop","delete"};
 auto tips=new ui::TooltipManager;addChild(tips);const char* descriptions[]{"reference.flipX","reference.flipY","reference.lockHint","reference.fixedSizeHint","reference.resetHint","reference.bringToFrontHint","common.delete"};
 for(int i=0;i<7;++i){buttons_[i]=new PixelButton(font,skin,labels[i],[this,i]{gesture_(true);action_(i);sync();if(i==6)dismiss();});if(*glyphs[i]){buttons_[i]->icon=glyphs[i];buttons_[i]->iconSkin=&icons;buttons_[i]->skinStyle="icon_button";}addChild(buttons_[i]);tips->addTooltipFor(buttons_[i],utf8Text(text(descriptions[i])));}
 close_=new PixelButton(font,skin,U"",[this]{dismiss();});close_->icon="close";close_->iconSkin=&icons;close_->skinStyle="icon_button";addChild(close_);lockTip_=[this,tips](bool locked){tips->addTooltipFor(buttons_[2],utf8Text(text(locked?"reference.unlockHint":"reference.lockHint")));};sync();
}
void CanvasReferenceDialog::checkNumeric(){auto field=fields_[0];const auto before=value(0);field->setText("20+50");field->onChange();if(value(0)!=before)throw std::runtime_error("Reference draft published while typing");ui::KeyMessage enter(ui::kKeyDownMessage,ui::kKeyEnter,ui::kKeyNoneModifier,0,0);field->onProcessMessage(&enter);if(value(0)!=70||!isVisible())throw std::runtime_error("Reference expression Enter");field->setText("1/0");if(field->commitExpression()||field->text()!="70")throw std::runtime_error("Reference invalid recovery");auto label=static_cast<ReferenceLabel*>(labels_[0]);auto at=label->bounds().center();ui::MouseMessage down(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,at),move(ui::kMouseMoveMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyShiftModifier,at+gfx::Point(uiScale,0)),up(ui::kMouseUpMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,at+gfx::Point(uiScale,0));label->onProcessMessage(&down);label->onProcessMessage(&move);label->onProcessMessage(&up);if(std::abs(value(0)-70.1)>.00001||label->hasCapture())throw std::runtime_error("Reference label scaled grouped drag");if(fields_[2]->numericStep!=1||fields_[2]->numericMinimum!=.01||fields_[4]->numericMaximum!=100)throw std::runtime_error("Reference numeric bounds/steps");field->setText(number(before));field->commitExpression();}
void CanvasReferenceDialog::filters(bool enabled){if(enabled==extraFilters_)return;extraFilters_=enabled;for(auto type:{ui::kMouseWheelMessage,ui::kFocusEnterMessage,ui::kFocusLeaveMessage}){if(enabled)ui::Manager::getDefault()->addMessageFilter(type,this);else ui::Manager::getDefault()->removeMessageFilter(type,this);}}
CanvasReferenceDialog::~CanvasReferenceDialog(){filters(false);for(auto label:labels_)static_cast<ReferenceLabel*>(label)->finish();if(!finished_)gesture_(true);}
void CanvasReferenceDialog::dismiss(){if(finished_)return;finished_=true;for(auto label:labels_)static_cast<ReferenceLabel*>(label)->finish();gesture_(true);closeWindow(nullptr);}
void CanvasReferenceDialog::change(int i,double n){if(!std::isfinite(n))return;const auto* r=read_();if(!r||r->locked)return;ReferencePatch p;switch(i){case 0:p.x=n;break;case 1:p.y=n;break;case 2:if(n<.01)return;p.width=r->initial.value_or(*r).width*n/100;break;case 3:p.angle=n;break;case 4:if(n<0||n>100)return;p.opacity=n/100;break;}update_(p);sync();}
void CanvasReferenceDialog::sync(){const auto* r=read_();if(!r)return;syncing_=true;const double values[]{r->x,r->y,r->width/r->initial.value_or(*r).width*100,r->angle,r->opacity.value_or(1)*100};for(int i=0;i<5;++i){fields_[i]->setEnabled(!r->locked);if(!fields_[i]->hasFocus())fields_[i]->setText(number(value(i)));}for(int i=0;i<3;++i){auto s=sliders_[i];s->setEnabled(!r->locked);s->minimum=i==0?1:i==1?int(std::clamp(values[3],-100000000.,-180.)):0;s->maximum=i==0?int(std::min(100000000.,std::max(1000.,values[2])*100)):i==1?int(std::min(100000000.,std::max(180.,values[3]))):100;s->value=int(std::clamp(values[i+2]*(i==0?100:1),double(s->minimum),double(s->maximum)));}for(int i=0;i<7;++i)buttons_[i]->setEnabled(i==2||i==5||!r->locked);buttons_[0]->active=r->flipX;buttons_[1]->active=r->flipY;buttons_[2]->active=r->locked;buttons_[2]->icon=r->locked?"lock":"unlock";if(lockTip_)lockTip_(r->locked);buttons_[3]->active=r->floating.value_or(false);syncing_=false;layout();invalidate();}
gfx::Size CanvasReferenceDialog::minimumDialogSize(int)const{const int label=labelWidth_,field=fields_[3]->widthForValue(U"-1000000.00°"),flips=2*std::max(font_.measure(text("reference.flipX")),font_.measure(text("reference.flipY")))+2*UiSpacing::padding*2+UiSpacing::related;const int width=std::max(label+UiSpacing::related+field,flips)+2*UiSpacing::padding;const int rows=5*DialogLayout::rowStep-UiSpacing::related+(expanded_>=0?DialogLayout::rowStep:0);return {width*uiScale,(DialogLayout::bodyTop+rows+UiSpacing::group+textControlHeight+UiSpacing::group+UiSpacing::iconSize+UiSpacing::padding)*uiScale};}
void CanvasReferenceDialog::layout(){
 const auto r=bounds();if(!close_)return;layoutHeaderButton(close_);const int width=r.w/uiScale;
 const int x=UiSpacing::padding+labelWidth_+UiSpacing::related,fieldWidth=width-x-UiSpacing::padding;
 int y=DialogLayout::bodyTop;
 for(int i=0;i<5;++i){fields_[i]->setBounds(uiDisplayRect({x,y,fieldWidth,textControlHeight},r.origin()));labels_[i]->setBounds(uiDisplayRect({UiSpacing::padding,y,labelWidth_,textControlHeight},r.origin()));y+=DialogLayout::rowStep;
  if(i>=2){auto slider=sliders_[i-2];slider->setVisible(expanded_==i-2);if(expanded_==i-2){slider->setBounds(uiDisplayRect({x,y,fieldWidth,textControlHeight},r.origin()));y+=DialogLayout::rowStep;}}
 }
 y+=UiSpacing::group-UiSpacing::related;const int buttonWidth=(width-2*UiSpacing::padding-UiSpacing::related)/2;
 for(int i=0;i<2;++i)buttons_[i]->setBounds(uiDisplayRect({UiSpacing::padding+i*(buttonWidth+UiSpacing::related),y,buttonWidth,textControlHeight},r.origin()));
 y+=textControlHeight+UiSpacing::group;
 for(int i=2;i<7;++i)buttons_[i]->setBounds(uiDisplayRect({i==6?width-UiSpacing::padding-UiSpacing::iconSize:UiSpacing::padding+(i-2)*(UiSpacing::iconSize+UiSpacing::related),y,UiSpacing::iconSize,UiSpacing::iconSize},r.origin()));
}
void CanvasReferenceDialog::onResize(ui::ResizeEvent& ev){setBoundsQuietly(ev.bounds());layout();}
void CanvasReferenceDialog::paintDialogContents(ui::PaintEvent& ev){auto& g=*ev.graphics();UiPaintScale scale(g);const auto r=uiLogical(clientBounds());const auto* image=read_();auto title=image?unicodeText(image->name):text("panel.reference");const int available=std::max(0,r.w-UiSpacing::padding-5-UiSpacing::iconSize-UiSpacing::related);while(!title.empty()&&font_.measure(title)>available)title.pop_back();drawDialogTitle(font_,g,r,title);const std::u32string labels[]{U"X",U"Y",text("reference.scale"),text("reference.angle"),text("reference.opacity")};int y=DialogLayout::bodyTop;for(int i=0;i<5;++i){font_.draw(g,labels[i],r.x+UiSpacing::padding,DialogLayout::centeredInkY(font_,labels[i],r.y+y,textControlHeight),skin_["text"]);y+=DialogLayout::rowStep;if(i>=2&&expanded_==i-2)y+=DialogLayout::rowStep;}}
bool CanvasReferenceDialog::onProcessMessage(ui::Message* msg){
 if(msg->type()==ui::kOpenMessage)filters(true);
 if(msg->type()==ui::kCloseMessage){filters(false);if(!finished_){finished_=true;gesture_(true);}}
 if(isVisible()){
  if(auto focus=dynamic_cast<ui::FocusMessage*>(msg);focus&&(msg->type()==ui::kFocusEnterMessage||msg->type()==ui::kFocusLeaveMessage)){
   const auto next=focus->newFocus();if(next!=ui::Manager::getDefault()->getFocus())return false;if(!next||next->window()!=this){dismiss();return false;}
   bool keep=false;for(int i=2;i<5;++i)keep|=next==fields_[i]||next==sliders_[i-2];
   if(!keep&&expanded_>=0){const auto old=minimumDialogSize(0);expanded_=-1;auto box=bounds();box.h+=minimumDialogSize(0).h-old.h;setBounds(box);layout();invalidate();}
  }
  if(msg->type()==ui::kMouseWheelMessage){const auto mouse=static_cast<ui::MouseMessage*>(msg);if(mouse->display()&&mouse->display()!=display()||!bounds().contains(mouse->position())){dismiss();return false;}}
  if(msg->type()==ui::kKeyDownMessage){const auto key=static_cast<ui::KeyMessage*>(msg);if(key->scancode()==ui::kKeyEsc){dismiss();return true;}const auto focus=ui::Manager::getDefault()->getFocus();if(!focus||focus->window()!=this){dismiss();return false;}}
 }
 if(processDialogGeometry(msg))return true;return PixelDialog::onProcessMessage(msg);
}
}
