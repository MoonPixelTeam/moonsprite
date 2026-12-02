#pragma once
#include "shortcut_input.h"
#include "shortcut_language.h"
#include "shortcut_io.h"
#include "shortcut_recorder.h"
#include "shortcut_command_row.h"
#include "ui_frame_capture.h"
#include "history_display_dialog.h"
namespace moon {
class ShortcutSearchEntry final:public PixelEntry {
 const PixelFont& font_;const Skin& skin_;const ShortcutLanguage& language_;
public:ShortcutSearchEntry(const PixelFont& font,const Skin& skin,const ShortcutLanguage& language):PixelEntry(font,skin),font_(font),skin_(skin),language_(language){}
 void onPaint(ui::PaintEvent& event)override{PixelEntry::onPaint(event);if(text().empty()){auto& g=*event.graphics();UiPaintScale scale(g);auto r=uiLogical(clientBounds());font_.draw(g,language_.text("shortcuts.search",U"搜索快捷键"),r.x+6,DialogLayout::centeredInkY(font_,U"搜索快捷键",r.y,r.h),skin_["muted"]);}}
};
class ShortcutDialog final:public PixelDialog {
 class Viewport final:public ui::Widget {const Skin& skin_;public:Viewport(const Skin& skin):ui::Widget(ui::kGenericWidget),skin_(skin){setTransparent(false);}void onResize(ui::ResizeEvent& event)override{setBoundsQuietly(event.bounds());}void onPaint(ui::PaintEvent& event)override{auto& g=*event.graphics();UiPaintScale scale(g);g.fillRect(skin_["background"],uiLogical(clientBounds()));}};
 const PixelFont& font_;const Skin& skin_;const Skin& icons_;ShortcutLanguage language_;shortcuts::Bindings draft_;
 std::function<bool(const std::string&)> supported_;std::function<std::u32string(const shortcuts::Bindings&)> save_;std::function<std::optional<std::string>()> import_;std::function<bool(const std::string&)> export_;
 ShortcutSearchEntry* search_;std::vector<PixelButton*> navigation_;Viewport* viewport_;PixelScrollBar* bar_;
 PixelButton *all_,*done_,*close_,*importButton_,*exportButton_;
 std::vector<std::string> categories_;std::vector<ShortcutCommandRow*> rows_;std::string section_="tools",selected_;std::u32string notice_,conflicts_;int scroll_=0,total_=0;bool recording_=false;
 std::filesystem::path captureDirectory_;ui::Timer refreshTimer_{1,this};std::optional<std::pair<std::string,int>> pendingRecord_;
 PixelButton* button(std::u32string label,std::function<void()> action){auto b=new PixelButton(font_,skin_,std::move(label),std::move(action));addChild(b);return b;}
 int sideWidth()const{return preferenceNavWidth(*const_cast<ShortcutDialog*>(this),font_)+12;}
 int footerWidth(const PixelButton* button,int minimum)const{return std::max(minimum,font_.measure(button->caption)+(button->icon.empty()?14:30));}
 std::vector<std::u32string> noticeLines(int width)const{return notice_.empty()?std::vector<std::u32string>{}:shortcutWrapped(font_,notice_,width);}
 std::vector<std::u32string> conflictLines(int width)const{return conflicts_.empty()?std::vector<std::u32string>{}:shortcutWrapped(font_,conflicts_,width);}
 bool matches(const shortcuts::Definition& d)const{const auto query=unicodeText(search_->text());if(historySearchMatches(language_.command(d.id,d.label),query)||historySearchMatches(language_.group(d.group,d.groupLabel),query)||historySearchMatches(unicodeText(d.id),query))return true;const auto& values=shortcuts::forId(draft_,d.id);if(values.empty())return historySearchMatches(language_.text("shortcuts.unset",U"未设置"),query);std::u32string combined;for(auto& value:values){auto display=language_.binding(value);if(historySearchMatches(display,query)||historySearchMatches(unicodeText(value),query))return true;if(!combined.empty())combined+=U" / ";combined+=display;}return historySearchMatches(combined,query);}
 void queueSync(){refreshTimer_.start();}
 void relayoutRows(){const auto r=viewport_->bounds();total_=0;std::vector<int> heights;for(auto row:rows_){int h=row->logicalHeight(r.w/uiScale)*uiScale;heights.push_back(h);total_+=h;}scroll_=std::clamp(scroll_,0,std::max(0,total_-r.h));int y=r.y-scroll_;for(std::size_t i=0;i<rows_.size();++i){auto row=rows_[i];row->setBounds({r.x,y,r.w,heights[i]});row->setVisible(y<r.y2()&&y+heights[i]>r.y);y+=heights[i];}bar_->setVisible(total_>r.h);bar_->configure(total_,r.h,scroll_);viewport_->invalidate();}
 void deferRecord(const std::string& id,int index){pendingRecord_=std::make_pair(id,index);queueSync();}
 void flushDeferred(int verify=0){refreshTimer_.stop();if(recording_)return;if(pendingRecord_){auto next=std::move(*pendingRecord_);pendingRecord_.reset();record(next.first,next.second,verify);}else sync();}
 void record(const std::string& id,int index,int verify=0){if(!supported_(id))return;selected_=id;recording_=true;struct Restore{ShortcutDialog& owner;~Restore(){owner.recording_=false;owner.setClickBehavior(ui::PopupWindow::ClickBehavior::CloseOnClickInOtherWindow);owner.queueSync();}}restore{*this};setClickBehavior(ui::PopupWindow::ClickBehavior::DoNothingOnClick);ShortcutRecorder popup(font_,skin_,icons_,language_,draft_,id,index,[this]{notice_.clear();queueSync();});popup.setDisplay(display(),false);auto size=popup.minimumDialogSize(uiScale);auto r=bounds();popup.setBounds({r.center().x-size.w/2,r.center().y-size.h/2,size.w,size.h});ui::Timer timer(80,&popup);int step=0;if(verify){timer.Tick.connect([&]{if(step++==0){auto first=rows_.empty()?nullptr:rows_.front();sync();if(!rows_.empty()&&rows_.front()!=first)throw std::runtime_error("Recorder rebuilt active parent rows");popup.smokeCandidate("Ctrl+Alt+F8");return;}timer.stop();if(verify==2){ui::KeyMessage escape(ui::kKeyDownMessage,ui::kKeyEsc,ui::kKeyNoneModifier,0,0);popup.onProcessMessage(&escape);return;}if(verify==3){popup.closeWindow(nullptr);return;}if(!captureDirectory_.empty())writeSmokeFrame(popup.display()->nativeSurface().get(),captureDirectory_/("shortcut-recorder-language-"+std::to_string(language_.locale())+".bmp"));popup.apply();});timer.start();}popup.openWindowInForeground();timer.stop();if(!popup.displaced().empty()){std::u32string owners;for(auto& owner:popup.displaced()){const auto* d=shortcuts::find(owner);if(!owners.empty())owners+=language_.text("shortcuts.labelSeparator",U"、");owners+=d?language_.command(owner,d->label):unicodeText(owner);}notice_=language_.format("shortcuts.reassigned",U"“{shortcut}”已从 {commands} 转移。",{{U"shortcut",language_.binding(popup.candidate())},{U"commands",owners}});}}
public:
 ShortcutDialog(const PixelFont& font,const Skin& skin,const Skin& icons,const shortcuts::Bindings& values,std::function<bool(const std::string&)> supported,std::function<std::u32string(const shortcuts::Bindings&)> save,std::function<std::optional<std::string>()> readFile,std::function<bool(const std::string&)> writeFile,std::filesystem::path captureDirectory={},int locale=0):PixelDialog(skin,"",ui::PopupWindow::ClickBehavior::CloseOnClickInOtherWindow),font_(font),skin_(skin),icons_(icons),language_(captureDirectory/"assets",locale),draft_(values),supported_(std::move(supported)),save_(std::move(save)),import_(std::move(readFile)),export_(std::move(writeFile)),captureDirectory_(std::move(captureDirectory)){
  setAutoRemap(false);setWantFocus(true);setEnterBehavior(ui::PopupWindow::EnterBehavior::DoNothingOnEnter);
  search_=new ShortcutSearchEntry(font,skin,language_);addChild(search_);search_->Change.connect([this]{sync();});
  viewport_=new Viewport(skin);addChild(viewport_);bar_=new PixelScrollBar(skin,true);bar_->wheelStep=24*uiScale;bar_->changed=[this](int value){scroll_=value;relayoutRows();};addChild(bar_);
  importButton_=button(language_.text("shortcuts.import",U"导入"),[this]{setClickBehavior(ui::PopupWindow::ClickBehavior::DoNothingOnClick);try{if(auto text=import_()){auto imported=shortcuts::decode(*text);draft_=std::move(imported);notice_=language_.text("shortcuts.importSuccess",U"快捷键配置导入成功。");sync();}}catch(const std::exception&){notice_=language_.text("shortcuts.importError",U"快捷键文件无法读取，请选择 MoonSprite 导出的 JSON 文件。");sync();}setClickBehavior(ui::PopupWindow::ClickBehavior::CloseOnClickInOtherWindow);});
  exportButton_=button(language_.text("shortcuts.export",U"导出"),[this]{setClickBehavior(ui::PopupWindow::ClickBehavior::DoNothingOnClick);try{if(export_(shortcuts::encode(draft_))){notice_.clear();sync();}}catch(const std::exception&){notice_=language_.text("shortcuts.exportError",U"快捷键设置导出失败，请重新选择保存位置。");sync();}setClickBehavior(ui::PopupWindow::ClickBehavior::CloseOnClickInOtherWindow);});
  for(auto b:{importButton_,exportButton_}){b->iconSkin=&icons;b->iconWithCaption=true;}importButton_->icon="folderOpen";exportButton_->icon="export";
  all_=button(language_.text("common.reset",U"重置"),[this]{draft_=shortcuts::defaults();notice_.clear();sync();});done_=button(language_.text("common.done",U"完成"),[this]{notice_=save_(draft_);if(notice_.empty())closeWindow(nullptr);else sync();});close_=button(U"",[this]{closeWindow(nullptr);});close_->iconSkin=&icons;close_->icon="close";close_->skinStyle="icon_button";
  refreshTimer_.Tick.connect([this]{flushDeferred();});for(auto& d:shortcuts::catalog())if(std::find(categories_.begin(),categories_.end(),d.group)==categories_.end())categories_.push_back(d.group);for(const auto& category:categories_){auto b=button(U"",[this,category]{section_=category;scroll_=0;sync();});b->skinStyle="menu-row";navigation_.push_back(b);}sync();
 }
 void sync(){if(recording_){queueSync();return;}refreshTimer_.stop();for(std::size_t i=0;i<categories_.size();++i){bool any=false;std::u32string label;for(auto& d:shortcuts::catalog())if(d.group==categories_[i]){label=language_.group(d.group,d.groupLabel);any=any||matches(d);}navigation_[i]->caption=label;navigation_[i]->active=categories_[i]==section_;searchVisual(*navigation_[i],!any);navigation_[i]->invalidate();}
  for(auto row:rows_){viewport_->removeChild(row);delete row;}rows_.clear();conflicts_.clear();
  for(const auto& d:shortcuts::catalog()){for(auto& binding:shortcuts::forId(draft_,d.id))if(!shortcuts::blockedBy(draft_,d.id,binding).empty()){if(!conflicts_.empty())conflicts_+=U"；";const auto winner=shortcuts::blockedBy(draft_,d.id,binding);const auto* owner=shortcuts::find(winner);conflicts_+=language_.format("shortcuts.conflictItem",U"“{shortcut}”：{winner} 优先，{blocked}无法触发",{{U"shortcut",language_.binding(binding)},{U"winner",owner?language_.command(winner,owner->label):unicodeText(winner)},{U"blocked",language_.command(d.id,d.label)}});}
   if(d.group!=section_)continue;const auto id=d.id;auto row=new ShortcutCommandRow(font_,skin_,icons_,language_,d,draft_,supported_(id),!matches(d),[this]{return viewport_->bounds();},[this,id](int index){deferRecord(id,index);},[this,id](int index){shortcuts::remove(draft_,id,std::size_t(index));notice_.clear();queueSync();},[this,id]{shortcuts::reset(draft_,id);notice_.clear();queueSync();});viewport_->addChild(row);rows_.push_back(row);
  }if(!bounds().isEmpty()){ui::ResizeEvent event(this,bounds());onResize(event);}invalidate();
 }
 gfx::Size minimumDialogSize(int)const override{const int footer=footerWidth(importButton_,64)+footerWidth(exportButton_,64)+footerWidth(all_,64)+footerWidth(done_,55)+18;return {std::max(sideWidth()+300,footer)*uiScale,(DialogLayout::bodyTop+26+std::max(4,int(navigation_.size()))*15+32)*uiScale};}
 gfx::Rect contentFrame(gfx::Rect r)const{return {r.x+sideWidth(),r.y+DialogLayout::bodyTop,std::max(1,r.w-sideWidth()-6),std::max(1,DialogLayout::footer(r.h)-DialogLayout::group-DialogLayout::bodyTop)};}
 void onResize(ui::ResizeEvent& event)override{
  setBoundsQuietly(event.bounds());auto r=bounds();const int w=r.w/uiScale,h=r.h/uiScale,side=sideWidth(),body=DialogLayout::bodyTop,footer=DialogLayout::footer(h);auto frame=contentFrame({0,0,w,h});
  auto place=[&](ui::Widget* child,gfx::Rect rect){child->setBounds(uiPhysical(rect).offset(r.origin()));};layoutHeaderButton(close_);
  place(search_,{6,body,side-12,textControlHeight});for(int i=0;i<int(navigation_.size());++i)place(navigation_[i],{6,body+textControlHeight+UiSpacing::related+i*15,side-12,15});
  const int header=20+int(noticeLines(frame.w-12).size()+conflictLines(frame.w-12).size())*12;
  place(viewport_,{frame.x+6,frame.y+6+header,std::max(1,frame.w-20),std::max(1,frame.h-12-header)});place(bar_,{frame.x2()-11,frame.y+6+header,7,std::max(1,frame.h-12-header)});
  const int iw=footerWidth(importButton_,64),ew=footerWidth(exportButton_,64),rw=footerWidth(all_,64),dw=footerWidth(done_,55);place(importButton_,{6,footer,iw,20});place(exportButton_,{8+iw,footer,ew,20});place(all_,{10+iw+ew,footer,rw,20});place(done_,{w-6-dw,footer,dw,20});relayoutRows();
 }
 void paintDialogContents(ui::PaintEvent& event)override{
  auto& g=*event.graphics();UiPaintScale scale(g);const auto r=uiLogical(clientBounds());drawDialogTitle(font_,g,r,language_.text("shortcuts.title",U"快捷键设置"));const auto frame=contentFrame(r);g.fillRect(skin_["background"],frame);skin_.draw(g,"panel_outer",frame);
  std::u32string title=shortcuts::trim(search_->text()).empty()?U"":language_.text("shortcuts.resultsTitle",U"搜索结果");if(title.empty())for(auto& d:shortcuts::catalog())if(d.group==section_){title=language_.group(d.group,d.groupLabel);break;}
  const int x=frame.x+6,y=frame.y+6;g.saveClip();g.clipRect({x,y,frame.w-12,frame.h-12});font_.draw(g,title+U"    "+language_.format("shortcuts.commandCount",U"{count} 个命令",{{U"count",unicodeText(std::to_string(rows_.size()))}}),x,y,skin_["text"]);int line=y+20;for(const auto& text:noticeLines(frame.w-12)){font_.draw(g,text,x,line,skin_["text"]);line+=12;}for(const auto& text:conflictLines(frame.w-12)){font_.draw(g,text,x,line,skin_["muted"]);line+=12;}g.restoreClip();
 }
 bool onProcessMessage(ui::Message* message)override{if(recording_&&message->fromFilter())return false;if(processDialogGeometry(message))return true;if(message->type()==ui::kKeyDownMessage&&static_cast<ui::KeyMessage*>(message)->scancode()==ui::kKeyEsc){closeWindow(nullptr);return true;}if(message->type()==ui::kMouseWheelMessage){auto m=static_cast<ui::MouseMessage*>(message);if(viewport_->bounds().contains(m->position())){scroll_+=m->wheelDelta().y*24*uiScale;relayoutRows();return true;}}return PixelPopupWindow::onProcessMessage(message);}
 void smoke(){
 if(language_.text("shortcuts.title",U"").empty()||language_.command("undo",U"").empty()||language_.group("tools",U"").empty())throw std::runtime_error("Missing shortcut language catalog");
 if(language_.locale()==1&&(language_.command("undo",U"")!=U"Undo"||language_.binding("Ctrl+MouseMiddle")!=U"Ctrl+Middle Mouse"))throw std::runtime_error("English labels changed stored binding semantics");
 const auto before=draft_;const auto read=import_;const auto write=export_;const auto initialCount=rows_.size();
 search_->setText("undo");sync();if(section_!="tools"||rows_.size()!=initialCount||std::any_of(rows_.begin(),rows_.end(),[](auto row){return !row->unmatched();}))throw std::runtime_error("Shortcut search filtered or switched section");
 section_="edit";sync();auto row=[&](const std::string& id){auto found=std::find_if(rows_.begin(),rows_.end(),[&](auto item){return item->id==id;});if(found==rows_.end())throw std::runtime_error("Missing shortcut row");return *found;};
 if(row("undo")->unmatched()||!row("undo")->addEnabled())throw std::runtime_error("Shortcut search disabled matching action");
 const auto cancelBaseline=draft_;row("undo")->editForCheck(0);if(recording_||!pendingRecord_)throw std::runtime_error("Recorder opened inside row callback");flushDeferred(2);sync();if(draft_!=cancelBaseline)throw std::runtime_error("Escape changed shortcut draft");
 row("undo")->editForCheck(0);flushDeferred(3);sync();if(draft_!=cancelBaseline)throw std::runtime_error("Closing recorder changed shortcut draft");
 deferRecord("undo",-1);flushDeferred(1);sync();if(!shortcuts::matches(draft_,"undo","Ctrl+Alt+F8"))throw std::runtime_error("Shortcut actual recorder apply");
 const auto count=shortcuts::forId(draft_,"undo").size();row("undo")->removeForCheck(count-1);sync();if(shortcuts::forId(draft_,"undo").size()!=count-1)throw std::runtime_error("Shortcut row delete index");
 shortcuts::assign(draft_,"undo","F9");sync();row("undo")->resetForCheck();sync();if(row("undo")->resetEnabled()||shortcuts::forId(draft_,"undo")!=shortcuts::forId(shortcuts::defaults(),"undo"))throw std::runtime_error("Shortcut per-command reset");
 notice_=U"prior";const auto stable=draft_;import_=[]()->std::optional<std::string>{return {};};importButton_->Click();if(notice_!=U"prior"||draft_!=stable)throw std::runtime_error("Cancelled shortcut import changed draft");
 import_=[]()->std::optional<std::string>{return "invalid json";};importButton_->Click();if(draft_!=stable||notice_.empty())throw std::runtime_error("Invalid shortcut import changed draft");
 auto custom=shortcuts::defaults();shortcuts::assign(custom,"undo","F10");const auto data=shortcuts::encode(custom);import_=[data]()->std::optional<std::string>{return data;};importButton_->Click();if(draft_!=custom)throw std::runtime_error("Shortcut import not installed as draft");
 notice_=U"keep on cancel";export_=[](const std::string&){return false;};exportButton_->Click();if(notice_!=U"keep on cancel")throw std::runtime_error("Cancelled shortcut export cleared notice");
 std::string exported;export_=[&](const std::string& value){exported=value;return true;};exportButton_->Click();if(shortcuts::decode(exported)!=custom||!notice_.empty())throw std::runtime_error("Shortcut export did not use draft");
 export_=[](const std::string&)->bool{throw std::runtime_error("fixture failure");};exportButton_->Click();if(notice_.empty()||draft_!=custom)throw std::runtime_error("Failed shortcut export changed draft");
 all_->Click();if(draft_!=shortcuts::defaults()||!notice_.empty())throw std::runtime_error("Shortcut reset-all did not restore defaults");
 import_=read;export_=write;draft_=before;search_->setText("");section_="tools";notice_.clear();sync();
}
};
}
