#pragma once
#include "native_progress_motion.h"
#include "native_widgets.h"
#include "project_backup.h"
#include "native_preferences_language.h"
#include "project_information_format.h"
#include "ui/message.h"
#include "ui/resize_event.h"
#include <ctime>
#include <sstream>
#include <iomanip>
namespace moon {
inline std::u32string rollbackBytes(std::uint64_t bytes){if(bytes<1024)return unicodeText(std::to_string(bytes))+U" B";double value=double(bytes)/1024;int unit=0;const char* units[]{"KB","MB","GB","TB"};while(value>=1024&&unit<3){value/=1024;++unit;}const int digits=value>=10?0:1;const auto rounded=std::uint64_t(std::floor(value*(digits?10:1)+.5));const auto number=digits?std::to_string(rounded/10)+"."+std::to_string(rounded%10):std::to_string(rounded);return unicodeText(number+" "+units[unit]);}

class ProjectRollbackRows final:public ui::Widget {
 const PixelFont& font_;const Skin& skin_;const Skin& icons_;PixelScrollBar* bar_;std::vector<project::BackupRecord> rows_;int scroll_=0,pressed_=-1;bool busy_=false;
 std::vector<std::u32string> titles_,details_;std::vector<int> offsets_;bool loading_=true;int restoringIndex_=-1;
 std::u32string text(const char* key)const{return preferenceMessage(const_cast<ProjectRollbackRows&>(*this),unicodeText(key));}
 int actionWidth()const{return std::max(font_.measure(text("rollback.title")),font_.measure(text("rollback.restoring")))+12;}
 int totalHeight()const{return offsets_.empty()?0:offsets_.back()*uiScale;}
 int maximum()const{return std::max(0,totalHeight()-bounds().h);}
 void measure(){offsets_.assign(1,0);const int width=std::max(1,bounds().w/uiScale-actionWidth()-20);for(const auto& detail:details_)offsets_.push_back(offsets_.back()+std::max(40,18+int(preferenceLines(font_,detail,width).size())*12+4));}
 gfx::Rect actionBounds(int i)const{return {bounds().x2()-(actionWidth()+8)*uiScale,bounds().y+(offsets_[i]+9)*uiScale-scroll_,actionWidth()*uiScale,textControlHeight*uiScale};}
 int actionAt(gfx::Point p)const{if(busy_||loading_||!bounds().contains(p))return -1;for(int i=0;i<int(rows_.size());++i)if(actionBounds(i).contains(p))return i;return -1;}
 void configure(){scroll_=std::clamp(scroll_,0,maximum());bar_->setVisible(maximum()>0);bar_->setBounds({bounds().x2()-7*uiScale,bounds().y,7*uiScale,bounds().h});bar_->configure(totalHeight(),bounds().h,scroll_);}
public:
 std::function<void(std::size_t)> restore;std::u32string message;
 ProjectRollbackRows(const PixelFont& f,const Skin& s,const Skin& icons,std::shared_ptr<PreferencesLanguage> language):ui::Widget(ui::kGenericWidget),font_(f),skin_(s),icons_(icons){setProperty(language);bar_=new PixelScrollBar(s,true);addChild(bar_);bar_->changed=[this](int value){scroll_=value;configure();invalidate();};}
 void setRows(std::vector<project::BackupRecord> rows){rows_=std::move(rows);titles_.clear();details_.clear();static const char* locales[]{"zh-CN","en-US","ja-JP","ko-KR","fr-FR","de-DE","es-ES","pt-BR","ru-RU"};auto language=preferencesLanguage(*this);ProjectInformationFormat format(locales[language?std::clamp(language->locale,0,8):0]);for(std::size_t i=0;i<rows_.size();++i){auto title=text("rollback.version");const auto at=title.find(U"{index}");if(at!=std::u32string::npos)title.replace(at,7,unicodeText(std::to_string(rows_.size()-i)));titles_.push_back(std::move(title));details_.push_back(unicodeText(format.dateMilliseconds(double(rows_[i].modifiedMs)))+U" · "+rollbackBytes(rows_[i].size));}scroll_=0;measure();configure();invalidate();}
 void setLoading(bool loading){loading_=loading;invalidate();}
 void setRestoringIndex(int index){restoringIndex_=index;}
 void setBusy(bool v){busy_=v;bar_->setEnabled(!v);invalidate();}
 void onResize(ui::ResizeEvent& ev)override{setBoundsQuietly(ev.bounds());measure();configure();}
 bool onProcessMessage(ui::Message* m)override{
  if(m->type()==ui::kMouseWheelMessage&&!busy_){scroll_+=static_cast<ui::MouseMessage*>(m)->wheelDelta().y*40*uiScale;configure();invalidate();return true;}
  if(m->type()==ui::kMouseDownMessage&&static_cast<ui::MouseMessage*>(m)->left()){pressed_=actionAt(static_cast<ui::MouseMessage*>(m)->position());if(pressed_>=0){captureMouse();invalidate();return true;}}
  if(m->type()==ui::kMouseUpMessage&&hasCapture()){releaseMouse();const int p=pressed_;pressed_=-1;invalidate();if(p>=0&&p==actionAt(static_cast<ui::MouseMessage*>(m)->position())&&restore)restore(std::size_t(p));return true;}
  return ui::Widget::onProcessMessage(m);
 }
 void onPaint(ui::PaintEvent& ev)override{auto& g=*ev.graphics();UiPaintScale scale(g);const auto r=uiLogical(clientBounds());skin_.draw(g,"panel_content",r);g.saveClip();g.clipRect({r.x,r.y,std::max(0,r.w-8),r.h});if(loading_||rows_.empty()){int y=r.y+6;for(const auto& line:preferenceLines(font_,loading_?text("rollback.loading"):text("rollback.empty"),r.w-12)){font_.draw(g,line,r.x+3,y,skin_["muted"]);y+=12;}}else for(int i=0;i<int(rows_.size());++i){const int y=r.y+offsets_[i]-scroll_/uiScale;if(y>=r.y2())break;if(y+offsets_[i+1]-offsets_[i]<r.y)continue;icons_.draw(g,"restore",{r.x+3,y+3,15,15},true);font_.draw(g,titles_[i],r.x+20,y+4,skin_["text"]);int lineY=y+20;for(const auto& line:preferenceLines(font_,details_[i],r.w-actionWidth()-20)){font_.draw(g,line,r.x+3,lineY,skin_["muted"]);lineY+=12;}gfx::Rect action{r.x2()-actionWidth()-8,y+9,actionWidth(),textControlHeight};skin_.draw(g,busy_?"button.disabled":pressed_==i?"button.pressed":"button.normal",action);const auto caption=text(busy_&&restoringIndex_==i?"rollback.restoring":"rollback.title");font_.draw(g,caption,action.x+6,DialogLayout::centeredInkY(font_,caption,action.y,action.h),skin_[busy_?"muted":"text"]);}g.restoreClip();}
 int minimumWidth()const{int titleWidth=0;for(const auto& title:titles_)titleWidth=std::max(titleWidth,font_.measure(title));return actionWidth()+titleWidth+44;}

};
class ProjectRollbackDialog final:public PixelDialog {
 const PixelFont& font_;const Skin& skin_;ProjectRollbackRows* list_;PixelButton *refresh_,*close_,*header_;bool busy_=false,restoring_=false;std::u32string state_;
 std::u32string text(const char* key)const{return preferenceMessage(const_cast<ProjectRollbackDialog&>(*this),unicodeText(key));}
 int descriptionHeight(int width)const{return int(preferenceLines(font_,text("rollback.description"),width-40).size())*12;}
 int stateHeight(int width)const{return std::max(16,int(preferenceLines(font_,state_,width-12).size())*12);}
public:
 std::function<void()> refreshRequested;std::function<void(std::size_t)> restoreRequested;
 ProjectRollbackDialog(const PixelFont& f,const Skin& s,const Skin& icons,std::shared_ptr<PreferencesLanguage> language):PixelDialog(s,""),font_(f),skin_(s){setProperty(language);setAutoRemap(false);setWantFocus(true);list_=new ProjectRollbackRows(f,s,icons,language);addChild(list_);list_->restore=[this](std::size_t i){if(!busy_&&restoreRequested)restoreRequested(i);};auto button=[&](std::u32string text,std::function<void()> action){auto b=new PixelButton(f,s,std::move(text),std::move(action));addChild(b);return b;};refresh_=button(text("palette.refresh"),[this]{if(!busy_&&refreshRequested)refreshRequested();});refresh_->iconSkin=&icons;refresh_->icon="refresh";refresh_->iconWithCaption=true;close_=button(text("common.close"),[this]{if(!restoring_)closeWindow(nullptr);});header_=button(U"",[this]{if(!restoring_)closeWindow(nullptr);});header_->iconSkin=&icons;header_->icon="close";header_->skinStyle="icon_button";}
 void smokeRefresh(){refresh_->Click();}
 void smokeClose(){close_->Click();}
 const std::u32string& state()const{return state_;}
 void showRows(std::vector<project::BackupRecord> rows){list_->setRows(std::move(rows));}
 void markRestore(std::size_t index){list_->setRestoringIndex(int(index));}
 void setState(bool busy,std::u32string state,bool restoring=false){busy_=busy;restoring_=busy&&restoring;state_=std::move(state);list_->setBusy(busy);list_->setLoading(busy&&!restoring);refresh_->setEnabled(!busy);close_->setEnabled(!restoring_);header_->setEnabled(!restoring_);if(!bounds().isEmpty()){ui::ResizeEvent event(this,bounds());onResize(event);}invalidate();}
 gfx::Size minimumDialogSize(int)const override{return {std::max({400,font_.measure(text("rollback.title"))+38,font_.measure(refresh_->caption)+font_.measure(close_->caption)+70,list_->minimumWidth()})*uiScale,280*uiScale};}
 void onResize(ui::ResizeEvent& ev)override{setBoundsQuietly(ev.bounds());const auto r=bounds();const int w=r.w/uiScale,h=r.h/uiScale;auto place=[&](ui::Widget* c,gfx::Rect b){c->setBounds(uiPhysical(b).offset(r.origin()));};layoutHeaderButton(header_);const int top=DialogLayout::bodyTop+descriptionHeight(w)+6;place(list_,{6,top,w-12,std::max(0,DialogLayout::footer(h)-stateHeight(w)-4-top)});place(refresh_,{6,DialogLayout::footer(h),font_.measure(refresh_->caption)+30,textControlHeight});const int cw=font_.measure(close_->caption)+16;place(close_,{w-6-cw,DialogLayout::footer(h),cw,textControlHeight});}
 void paintDialogContents(ui::PaintEvent& ev)override{auto& g=*ev.graphics();UiPaintScale scale(g);const auto r=uiLogical(clientBounds());drawDialogTitle(font_,g,r,text("rollback.title"));drawProgressGlyph(*this,g,skin_,{r.x2()-28,r.y+DialogLayout::bodyTop,22,22},[this]{return restoring_;});int y=r.y+DialogLayout::bodyTop;for(const auto& line:preferenceLines(font_,text("rollback.description"),r.w-40)){font_.draw(g,line,r.x+6,y,skin_["text"]);y+=12;}y=r.y+DialogLayout::footer(r.h)-stateHeight(r.w);for(const auto& line:preferenceLines(font_,state_,r.w-12)){font_.draw(g,line,r.x+6,y,skin_["text"]);y+=12;}}
 void smokeLanguage(){if(refresh_->caption!=text("palette.refresh")||close_->caption!=text("common.close")||!refresh_->bounds().createIntersection(close_->bounds()).isEmpty()||list_->bounds().h<=0)throw std::runtime_error("Rollback localized layout");setState(true,text("rollback.loading"));if(!close_->isEnabled()||refresh_->isEnabled())throw std::runtime_error("Rollback loading close/refresh contract");setState(true,text("rollback.progressDescription"),true);if(close_->isEnabled())throw std::runtime_error("Rollback restoring close contract");setState(false,U"");smokeClose();}
 bool onProcessMessage(ui::Message* m)override{if(!restoring_&&processDialogGeometry(m))return true;if(m->type()==ui::kKeyDownMessage&&static_cast<ui::KeyMessage*>(m)->scancode()==ui::kKeyEsc){if(!restoring_)closeWindow(nullptr);return true;}return PixelPopupWindow::onProcessMessage(m);}
};
}
