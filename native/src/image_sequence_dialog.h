#pragma once
#include "image_sequence_import.h"
#include "image_decode.h"
#include "native_widgets.h"
#include "native_preferences_language.h"
#include "lua_script_numeric_widgets.h"
#include "native_progress_motion.h"
#include "ui/message.h"
#include "ui/manager.h"
#include "ui/message_loop.h"
#include "ui/resize_event.h"
#include "ui/timer.h"
#include <future>
namespace moon {
// Legacy checkbox row selected tint is separate from its checked glyph.
class ImageSequenceRow final:public PixelCheckbox {
 const Skin& skin_;
public:
 ImageSequenceRow(const PixelFont& font,const Skin& skin,const std::string& path):PixelCheckbox(font,skin,unicodeText(path),true,[](bool){}),skin_(skin){}
 void onPaint(ui::PaintEvent& ev)override{
  auto& g=*ev.graphics();g.saveClip();if(paletteViewport)g.clipRect(paletteViewport().offset(-bounds().origin()));{
   UiPaintScale scale(g);auto r=uiLogical(clientBounds());
   if(checked()){const auto base=skin_["background"];auto mix=[](int a,int b){return (a*86+b*14+50)/100;};g.fillRect(gfx::rgba(mix(gfx::getr(base),41),mix(gfx::getg(base),121),mix(gfx::getb(base),255)),r);}
   if(hasMouse()||hasFocus())g.drawRect(skin_["border"],r);
  }g.restoreClip();PixelCheckbox::onPaint(ev);
 }
};
class ImageSequenceRows final:public ui::Widget{
 const Skin& skin_;PixelScrollBar *bar_,*horizontal_;std::vector<PixelCheckbox*> rows_;int scroll_=0,scrollX_=0,contentWidth_=0;
 gfx::Rect viewport()const{auto r=bounds();r.shrink(uiScale);r.w=std::max(1,r.w-(bar_->isVisible()?9*uiScale:0));r.h=std::max(1,r.h-(horizontal_->isVisible()?9*uiScale:0));return r;}
 void layout(){auto r=bounds();r.shrink(uiScale);const int step=(textControlHeight+UiSpacing::related)*uiScale,total=rows_.empty()?0:int(rows_.size())*step-UiSpacing::related*uiScale;bool vertical=false,horizontal=false;
  for(int i=0;i<2;++i){vertical=total>r.h-(horizontal?9*uiScale:0);horizontal=contentWidth_>r.w-(vertical?9*uiScale:0);}bar_->setVisible(vertical);horizontal_->setVisible(horizontal);const auto view=viewport();
  scroll_=std::clamp(scroll_,0,std::max(0,total-view.h));scrollX_=std::clamp(scrollX_,0,std::max(0,contentWidth_-view.w));
  if(vertical){bar_->setBounds({r.x2()-7*uiScale,r.y,7*uiScale,view.h});bar_->configure(total,view.h,scroll_);}if(horizontal){horizontal_->setBounds({r.x,r.y2()-7*uiScale,view.w,7*uiScale});horizontal_->configure(contentWidth_,view.w,scrollX_);}
  for(std::size_t i=0;i<rows_.size();++i){const int y=view.y+int(i)*step-scroll_;const gfx::Rect box(view.x-scrollX_,y,std::max(view.w,contentWidth_),textControlHeight*uiScale);rows_[i]->setBounds(box);rows_[i]->setVisible(box.intersects(view));}
 }
public:
 ImageSequenceRows(const PixelFont& font,const Skin& skin,const std::vector<std::string>& paths):ui::Widget(ui::kGenericWidget),skin_(skin){setTransparent(false);bar_=new PixelScrollBar(skin,true);horizontal_=new PixelScrollBar(skin,false);addChild(bar_);addChild(horizontal_);bar_->changed=[this](int value){scroll_=value;layout();invalidate();};horizontal_->changed=[this](int value){scrollX_=value;layout();invalidate();};
  for(const auto& path:paths){auto row=new ImageSequenceRow(font,skin,path);row->skinStyle="checkbox";row->paletteViewport=[this]{return viewport();};contentWidth_=std::max(contentWidth_,(font.measure(row->caption)+18)*uiScale);rows_.push_back(row);addChild(row);}
  removeChild(bar_);removeChild(horizontal_);addChild(bar_);addChild(horizontal_);
 }
 int preferredHeight(int logicalWidth)const{const int visible=int(std::min<std::size_t>(rows_.size(),6));const bool vertical=rows_.size()>6;const bool horizontal=contentWidth_>(logicalWidth-2-(vertical?9:0))*uiScale;return std::max(0,visible*DialogLayout::rowStep-UiSpacing::related)+2+(horizontal?9:0);}
 std::vector<std::size_t> selected()const{std::vector<std::size_t> result;for(std::size_t i=0;i<rows_.size();++i)if(rows_[i]->checked())result.push_back(i);return result;}
 void select(const std::vector<std::size_t>& indices){for(std::size_t i=0;i<rows_.size();++i)rows_[i]->setChecked(std::find(indices.begin(),indices.end(),i)!=indices.end());}
 void onResize(ui::ResizeEvent& ev)override{setBoundsQuietly(ev.bounds());layout();}
 void onPaint(ui::PaintEvent& ev)override{auto& g=*ev.graphics();UiPaintScale scale(g);skin_.draw(g,"panel_content",uiLogical(clientBounds()));}
 bool onProcessMessage(ui::Message* msg)override{if(msg->type()==ui::kMouseWheelMessage){const auto m=static_cast<ui::MouseMessage*>(msg);if(m->shiftPressed()||m->wheelDelta().x)scrollX_+=(m->wheelDelta().x?m->wheelDelta().x:m->wheelDelta().y)*16*uiScale;else scroll_+=m->wheelDelta().y*(textControlHeight+UiSpacing::related)*uiScale*3;layout();invalidate();return true;}return ui::Widget::onProcessMessage(msg);}
};
// Legacy imageSequence AppDialog, using the shared native skin and controls.
class ImageSequenceDialog final:public PixelDialog{
 const PixelFont& font_;const Skin& skin_;std::size_t count_;image_sequence::Settings& settings_;image_sequence::Choice choice_=image_sequence::Choice::Cancel;
 ImageSequenceRows* rows_;ScriptNumberEntry* duration_;ScriptNumberLabel* durationLabel_;PixelCheckbox *repeat_,*remember_;PixelButton *cancel_,*separate_,*animation_,*close_;
 std::u32string text(const char* key)const{return preferenceMessage(const_cast<ImageSequenceDialog&>(*this),unicodeText(key));}
 std::u32string message()const{auto value=text("sequence.message");if(auto at=value.find(U"{count}");at!=std::u32string::npos)value.replace(at,7,unicodeText(std::to_string(count_)));return value;}
 int rowsTop(int width)const{return DialogLayout::bodyTop+int(preferenceLines(font_,message(),width-12).size())*12+12;}
 int buttonWidth(const PixelButton* button,int floor)const{return std::max(floor,font_.measure(button->caption)+16);}
 void finish(image_sequence::Choice choice){durationLabel_->cancelDrag();choice_=choice;if(choice!=image_sequence::Choice::Cancel){duration_->commitExpression();settings_.duration=image_sequence::duration(duration_->value());settings_.selected=rows_->selected();settings_.repeat=repeat_->checked();settings_.remember=remember_->checked();}closeWindow(nullptr);}
public:
 ImageSequenceDialog(const PixelFont& font,const Skin& skin,const Skin& icons,const std::vector<std::string>& paths,image_sequence::Settings& settings,std::shared_ptr<PreferencesLanguage> language={}):PixelDialog(skin,""),font_(font),skin_(skin),count_(paths.size()),settings_(settings){
  if(language)setProperty(language);setAutoRemap(false);setWantFocus(true);rows_=new ImageSequenceRows(font,skin,paths);if(settings.selected)rows_->select(*settings.selected);addChild(rows_);
  duration_=new ScriptNumberEntry(font,skin,image_sequence::duration(settings.duration),1,60000,1,true);duration_->suffix=U"ms";duration_->changed=[this](double value){const auto next=image_sequence::duration(value);settings_.duration=next;if(value!=next)duration_->sync(next);};duration_->cancel=[this]{finish(image_sequence::Choice::Cancel);};addChild(duration_);
  durationLabel_=new ScriptNumberLabel([this]{return duration_;});addChild(durationLabel_);

  repeat_=new PixelCheckbox(font,skin,text("sequence.repeat"),settings.repeat,[](bool){});remember_=new PixelCheckbox(font,skin,text("sequence.remember"),settings.remember,[](bool){});repeat_->skinStyle=remember_->skinStyle="checkbox";addChild(repeat_);addChild(remember_);
  cancel_=new PixelButton(font,skin,text("common.cancel"),[this]{finish(image_sequence::Choice::Cancel);});separate_=new PixelButton(font,skin,text("sequence.separate"),[this]{finish(image_sequence::Choice::Separate);});animation_=new PixelButton(font,skin,text("sequence.animation"),[this]{finish(image_sequence::Choice::Animation);});close_=new PixelButton(font,skin,U"",[this]{finish(image_sequence::Choice::Cancel);});close_->iconSkin=&icons;close_->icon="close";close_->skinStyle="icon_button";for(auto b:{cancel_,separate_,animation_,close_})addChild(b);
 }
 image_sequence::Choice choice()const{return choice_;}
 gfx::Size minimumDialogSize(int)const override{const int width=std::max({300,font_.measure(text("sequence.title"))+36,font_.measure(repeat_->caption)+34,font_.measure(remember_->caption)+34,buttonWidth(animation_,126)+buttonWidth(separate_,86)+buttonWidth(cancel_,54)+16});const int bodyBottom=rowsTop(width)+rows_->preferredHeight(width-12)+UiSpacing::group+UiSpacing::labelHeight+UiSpacing::related+3*textControlHeight+2*UiSpacing::related;return {width*uiScale,DialogLayout::fit(bodyBottom)*uiScale};}
 void onResize(ui::ResizeEvent& ev)override{setBoundsQuietly(ev.bounds());const auto r=bounds();const int footer=DialogLayout::footer(r.h/uiScale),top=rowsTop(r.w/uiScale);const int durationLabel=footer-UiSpacing::group-3*(textControlHeight+UiSpacing::related)-UiSpacing::labelHeight;rows_->setBounds({r.x+6*uiScale,r.y+top*uiScale,r.w-12*uiScale,(durationLabel-UiSpacing::group-top)*uiScale});duration_->setBounds({r.x+6*uiScale,r.y+(durationLabel+12)*uiScale,88*uiScale,textControlHeight*uiScale});durationLabel_->setBounds({duration_->bounds().x,duration_->bounds().y-12*uiScale,std::max(duration_->bounds().w,font_.measure(text("sequence.duration"))*uiScale),10*uiScale});repeat_->setBounds({r.x+6*uiScale,duration_->bounds().y2()+2*uiScale,r.w-12*uiScale,textControlHeight*uiScale});remember_->setBounds({r.x+6*uiScale,repeat_->bounds().y2()+2*uiScale,r.w-12*uiScale,textControlHeight*uiScale});const int aw=buttonWidth(animation_,126)*uiScale,sw=buttonWidth(separate_,86)*uiScale,cw=buttonWidth(cancel_,54)*uiScale;animation_->setBounds({r.x2()-6*uiScale-aw,r.y+footer*uiScale,aw,textControlHeight*uiScale});separate_->setBounds({animation_->bounds().x-2*uiScale-sw,animation_->bounds().y,sw,textControlHeight*uiScale});cancel_->setBounds({separate_->bounds().x-2*uiScale-cw,animation_->bounds().y,cw,textControlHeight*uiScale});layoutHeaderButton(close_);}
 void paintDialogContents(ui::PaintEvent& ev)override{auto& g=*ev.graphics();UiPaintScale scale(g);const auto r=uiLogical(clientBounds());drawDialogTitle(font_,g,r,text("sequence.title"));int y=r.y+DialogLayout::bodyTop;for(auto& line:preferenceLines(font_,message(),r.w-12)){font_.draw(g,line,r.x+6,y,skin_["text"]);y+=12;}font_.draw(g,text("sequence.files"),r.x+6,y,skin_["text"]);font_.draw(g,text("sequence.duration"),r.x+6,(duration_->bounds().y-bounds().y)/uiScale-12+r.y,skin_["text"]);}

 bool onProcessMessage(ui::Message* msg)override{if(processDialogGeometry(msg))return true;if(msg->type()==ui::kKeyDownMessage&&static_cast<ui::KeyMessage*>(msg)->scancode()==ui::kKeyEsc){finish(image_sequence::Choice::Cancel);return true;}return PixelPopupWindow::onProcessMessage(msg);}
 void smoke(image_sequence::Choice choice,std::vector<std::size_t> selected,double duration=100,bool repeat=false,bool remember=false){rows_->select(selected);duration_->sync(duration);repeat_->setChecked(repeat);remember_->setChecked(remember);finish(choice);}
};
// Legacy awaits decode/composite; a native worker keeps the modal event loop
// responsive while preserving the same all-or-nothing document publication.
class DocumentLoadingDialog final:public PixelDialog {
 // The close guard outlives the visible progress popup. A hidden progress
 // window must not let OS shutdown destroy its caller while a read is pending.
 class CloseGuard final:public ui::Widget {
  bool requested_=false;std::function<void()> deferred_;CloseGuard* previous_;
  inline static CloseGuard* current_=nullptr;
 public:
  CloseGuard():ui::Widget(ui::kGenericWidget),previous_(current_){current_=this;ui::Manager::getDefault()->addMessageFilter(ui::kCloseDisplayMessage,this);}
  static bool defer(std::function<void()> action){if(!current_)return false;current_->deferred_=std::move(action);return true;}
  bool onProcessMessage(ui::Message* msg)override{if(msg->type()==ui::kCloseDisplayMessage&&msg->display()==ui::Manager::getDefault()->display()){requested_=true;return true;}return ui::Widget::onProcessMessage(msg);}
  ~CloseGuard(){auto* manager=ui::Manager::getDefault();manager->removeMessageFilter(ui::kCloseDisplayMessage,this);current_=previous_;if(previous_){previous_->requested_=previous_->requested_||requested_;if(deferred_)previous_->deferred_=std::move(deferred_);return;}if(deferred_){auto* callback=new ui::CallbackMessage(std::move(deferred_));callback->setRecipient(manager);manager->enqueueMessage(callback);}else if(requested_){auto* msg=new ui::Message(ui::kCloseDisplayMessage);msg->setDisplay(manager->display());msg->setRecipient(manager);msg->setPropagateToChildren(true);manager->enqueueMessage(msg);}}
 } closeGuard_;
 const PixelFont& font_;const Skin& skin_;std::u32string title_,decoding_=U"正在解析项目…",processing_=U"请保持当前窗口开启";std::future<Document> task_;ui::Timer timer_{20,this};PixelButton* close_;
public:
 DocumentLoadingDialog(const PixelFont& font,const Skin& skin,std::function<Document()> task,std::u32string title=U"图片序列",const Skin* icons=nullptr):DocumentLoadingDialog(font,skin,std::async(std::launch::async,std::move(task)),std::move(title),icons){}
 DocumentLoadingDialog(const PixelFont& font,const Skin& skin,std::future<Document> task,std::u32string title=U"图片序列",const Skin* icons=nullptr):PixelDialog(skin,""),font_(font),skin_(skin),title_(std::move(title)),task_(std::move(task)){
  setAutoRemap(false);
  close_=new PixelButton(font,skin,U"",[this]{dismiss();});close_->iconSkin=icons?icons:&skin;close_->icon="close";close_->skinStyle="icon_button";addChild(close_);
  timer_.Tick.connect([this]{if(task_.wait_for(std::chrono::seconds(0))==std::future_status::ready){if(isVisible())closeWindow(nullptr);}});timer_.start();
 }
 // setDisplay registers even a never-opened popup. LAF only detaches it in
 // _closeWindow when it was actually parented; fast-path suppression must
 // release that registration explicitly before the stack object disappears.
 ~DocumentLoadingDialog(){if(!parent())setDisplay(nullptr,false);}
 void setLanguage(std::shared_ptr<PreferencesLanguage> language){if(!language)return;setProperty(language);title_=preferenceMessage(*this,U"workspace.open.progressTitle");decoding_=preferenceMessage(*this,U"workspace.open.decoding");processing_=preferenceMessage(*this,U"app.progress.processing");invalidate();}
 std::vector<std::u32string> rows(const std::u32string& text,int width)const{std::vector<std::u32string> result;std::u32string row;for(auto ch:text){if(ch==U'\n'||(!row.empty()&&font_.measure(row+ch)>std::max(1,width))){result.push_back(row);row.clear();if(ch==U'\n')continue;}row+=ch;}if(!row.empty())result.push_back(row);return result;}
 gfx::Size minimumDialogSize(int)const override{const int width=std::max(260,font_.measure(title_)+56);return {width*uiScale,(DialogLayout::bodyTop+std::max(22,int(rows(decoding_,width-46).size())*12)+20+int(rows(processing_,width-12).size())*12+DialogLayout::inset)*uiScale};}
 void onResize(ui::ResizeEvent& ev)override{setBoundsQuietly(ev.bounds());layoutHeaderButton(close_);}
 void paintDialogContents(ui::PaintEvent& ev)override{auto& g=*ev.graphics();UiPaintScale scale(g);const auto r=uiLogical(clientBounds());drawDialogTitle(font_,g,r,title_);const auto body=rows(decoding_,r.w-46);const int bodyHeight=std::max(22,int(body.size())*12);drawProgressGlyph(*this,g,skin_,{r.x+DialogLayout::inset,r.y+DialogLayout::bodyTop,22,22},[this]{return task_.valid()&&task_.wait_for(std::chrono::seconds(0))!=std::future_status::ready;});int y=r.y+DialogLayout::bodyTop;for(const auto& row:body){font_.draw(g,row,r.x+DialogLayout::inset+22+UiSpacing::related,y,skin_["text"]);y+=12;}y=r.y+DialogLayout::bodyTop+bodyHeight+6;drawNativeProgressTrack(*this,g,skin_,{r.x+6,y,r.w-12,6},false);y+=14;for(const auto& row:rows(processing_,r.w-12)){font_.draw(g,row,r.x+6,y,skin_["muted"]);y+=12;}}
 void verifyLanguage(){const auto size=minimumDialogSize(0);if(title_!=preferenceMessage(*this,U"workspace.open.progressTitle")||decoding_!=preferenceMessage(*this,U"workspace.open.decoding")||processing_!=preferenceMessage(*this,U"app.progress.processing"))throw std::runtime_error("Loading window language mismatch");const int width=size.w/uiScale;for(const auto& row:rows(decoding_,width-46))if(font_.measure(row)>width-46)throw std::runtime_error("Loading body overflow");for(const auto& row:rows(processing_,width-12))if(font_.measure(row)>width-12)throw std::runtime_error("Loading status overflow");}
 // Legacy openProgress.dismiss only hides the overlay; decoding still completes.
 static bool deferClose(std::function<void()> action){return CloseGuard::defer(std::move(action));}
 void dismiss(){closeWindow(nullptr);}
 bool onProcessMessage(ui::Message* msg)override{
  if(msg->type()==ui::kKeyDownMessage&&static_cast<ui::KeyMessage*>(msg)->scancode()==ui::kKeyEsc)return true;
  return PixelDialog::onProcessMessage(msg);
 }
 Document run(const std::function<bool()>& canPublish={}){
  // Legacy schedules visible progress on requestAnimationFrame. Use one native
  // UI frame (16ms timer) and suppress it if the task has already completed.
  bool nextFrame=false;ui::Timer appearance(16,this);
  appearance.Tick.connect([&]{nextFrame=true;appearance.stop();});appearance.start();
  ui::MessageLoop loop(ui::Manager::getDefault());
  while(task_.wait_for(std::chrono::seconds(0))!=std::future_status::ready&&(!nextFrame||(canPublish&&!canPublish())))loop.pumpMessages();
  appearance.stop();
  if(task_.wait_for(std::chrono::seconds(0))!=std::future_status::ready)openWindowInForeground();
  return result(canPublish);
 }
 Document result(const std::function<bool()>& canPublish={}){
  // Continue the same LAF event pump after the foreground overlay is dismissed.
  // The stack-owned task and its caller stay alive; editing is now accessible.
  ui::MessageLoop loop(ui::Manager::getDefault());
  while(task_.wait_for(std::chrono::seconds(0))!=std::future_status::ready||(canPublish&&!canPublish()))loop.pumpMessages();
  timer_.stop();return task_.get();
 }
};
inline bool openImageSequenceDocuments(const PixelFont& font,const Skin& skin,const Skin& icons,ui::Display* display,const gfx::Rect& bounds,const std::filesystem::path& preference,const std::vector<std::string>& paths,image_sequence::Host host,const std::function<void(ImageSequenceDialog&)>& automate={},const std::function<bool()>& canPublish={},std::shared_ptr<PreferencesLanguage> language={}){
 const auto report=host.error;host.error=[language,report](const std::string& error){const char* key=error=="无法保存图片序列提醒设置，下次仍会询问。"?"sequence.rememberFailed":error=="这些图片的尺寸不一致，或包含已有动画，未合并。请重新选择并分别打开。"?"sequence.incompatible":nullptr;if(key&&language){const auto found=language->text.find(unicodeText(key));if(found!=language->text.end()){report(utf8Text(found->second[std::clamp(language->locale,0,8)]));return;}}report(error);};
 host.read=[](const std::string& path){return openRasterImage(std::filesystem::u8path(path));};
 host.ask=[&](const auto& batch,auto& settings){ImageSequenceDialog dialog(font,skin,icons,batch,settings,language);dialog.setDisplay(display,false);const auto size=dialog.minimumDialogSize(bounds.w);dialog.setBounds({bounds.center().x-size.w/2,bounds.center().y-size.h/2,size.w,size.h});std::unique_ptr<ui::Timer> timer;if(automate){timer=std::make_unique<ui::Timer>(80,&dialog);timer->Tick.connect([&]{timer->stop();automate(dialog);});timer->start();}dialog.openWindowInForeground();return dialog.choice();};
 host.work=[&](std::function<Document()> task){DocumentLoadingDialog dialog(font,skin,std::move(task),U"图片序列",&icons);dialog.setLanguage(language);dialog.setDisplay(display,false);const auto size=dialog.minimumDialogSize(bounds.w);dialog.setBounds({bounds.center().x-size.w/2,bounds.center().y-size.h/2,size.w,size.h});return dialog.run(canPublish);};
 return image_sequence::open(paths,preference,host);
}
}
