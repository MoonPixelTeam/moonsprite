#pragma once
#include "shortcut_recorder.h"
#include "shortcut_language.h"
#include "native_preference_search.h"
#include "ui/tooltips.h"
namespace moon {
inline std::u32string shortcutBindingDisplay(const std::string& value){static const std::map<std::string,std::u32string> labels{{"MouseLeft",U"鼠标左键"},{"MouseRight",U"鼠标右键"},{"MouseMiddle",U"鼠标中键"},{"MouseBack",U"鼠标侧键 1"},{"MouseForward",U"鼠标侧键 2"},{"MouseDoubleLeft",U"鼠标左键双击"},{"WheelUp",U"滚轮向上"},{"WheelDown",U"滚轮向下"}};std::istringstream in(value);std::string part;std::u32string result;while(std::getline(in,part,'+')){if(!result.empty())result+=U"+";auto found=labels.find(part);result+=found==labels.end()?unicodeText(part):found->second;}return result;}
inline std::vector<std::u32string> shortcutWrapped(const PixelFont& font,const std::u32string& value,int width){std::vector<std::u32string> lines(1);for(auto c:value){if(c==U'\n'){lines.emplace_back();continue;}auto next=lines.back()+c;if(!lines.back().empty()&&font.measure(next)>width)lines.emplace_back(1,c);else lines.back()=std::move(next);}return lines;}
class ShortcutCommandRow final:public ui::Widget {
 const PixelFont& font_;const Skin& skin_;const ShortcutLanguage& language_;std::u32string title_;std::vector<PixelButton*> bindings_,remove_;PixelButton *add_,*reset_;bool unmatched_,customized_;std::function<gfx::Rect()> viewport_;
 int nameWidth()const{return std::max(100,(bounds().w/uiScale-52)*45/100);}
public:
 const std::string id;
 ShortcutCommandRow(const PixelFont& font,const Skin& skin,const Skin& icons,const ShortcutLanguage& language,const shortcuts::Definition& definition,const shortcuts::Bindings& values,bool connected,bool unmatched,std::function<gfx::Rect()> viewport,std::function<void(int)> edit,std::function<void(int)> remove,std::function<void()> reset):ui::Widget(ui::kGenericWidget),font_(font),skin_(skin),language_(language),title_(language.command(definition.id,definition.label)+(connected?(std::u32string{}):language.locale()?U" [Unavailable]":U" [未迁移]")),unmatched_(unmatched),viewport_(std::move(viewport)),id(definition.id){
  const auto& current=shortcuts::forId(values,id);customized_=current!=shortcuts::forId(shortcuts::defaults(),id);searchVisual(*this,unmatched_);
  auto button=[&](std::u32string label,std::function<void()> action){auto b=new PixelButton(font,skin,std::move(label),std::move(action));b->paletteViewport=viewport_;b->setEnabled(connected);searchVisual(*b,unmatched_);addChild(b);return b;};
  auto tips=new ui::TooltipManager;addChild(tips);
  for(std::size_t i=0;i<current.size();++i){auto label=language_.binding(current[i]);const auto blocked=shortcuts::blockedBy(values,id,current[i]);if(!blocked.empty())label+=language_.locale()?U" (!)":U"（冲突）";bindings_.push_back(button(std::move(label),[edit,i]{edit(int(i));}));tips->addTooltipFor(bindings_.back(),utf8Text(language_.format("shortcuts.changeAria",U"修改“{label}”的快捷键“{shortcut}”",{{U"label",language_.command(id,definition.label)},{U"shortcut",language_.binding(current[i])}})));auto b=button(U"",[remove,i]{remove(int(i));});b->iconSkin=&icons;b->icon="delete";b->skinStyle="icon_button";remove_.push_back(b);tips->addTooltipFor(b,utf8Text(language_.format("shortcuts.deleteAria",U"删除“{label}”的快捷键“{shortcut}”",{{U"label",language_.command(id,definition.label)},{U"shortcut",language_.binding(current[i])}})));}
  add_=button(U"",[edit]{edit(-1);});add_->iconSkin=&icons;add_->icon="plus";add_->skinStyle="icon_button";reset_=button(U"",std::move(reset));reset_->iconSkin=&icons;reset_->icon="restore";reset_->skinStyle="icon_button";reset_->setEnabled(connected&&customized_);
  tips->addTooltipFor(add_,utf8Text(language_.format("shortcuts.addAria",U"为“{label}”添加快捷键",{{U"label",language_.command(id,definition.label)}})));tips->addTooltipFor(reset_,utf8Text(language_.format("shortcuts.resetAria",U"恢复“{label}”的默认快捷键",{{U"label",language_.command(id,definition.label)}})));
 }
 int logicalHeight(int width)const{int name=std::max(100,(width-52)*45/100);return std::max({32,int(bindings_.size())*24+8,int(shortcutWrapped(font_,title_,name).size())*12+12});}
 bool unmatched()const{return unmatched_;}
 bool resetEnabled()const{return reset_->isEnabled();}
 bool addEnabled()const{return add_->isEnabled();}
 void removeForCheck(std::size_t index){remove_.at(index)->Click();}
 void editForCheck(std::size_t index){bindings_.at(index)->Click();}
 void resetForCheck(){reset_->Click();}
 void onResize(ui::ResizeEvent& event)override{setBoundsQuietly(event.bounds());auto r=bounds();int w=r.w/uiScale,n=nameWidth(),x=n+8,available=std::max(35,w-x-76);auto place=[&](ui::Widget* b,gfx::Rect rect){b->setBounds(uiPhysical(rect).offset(r.origin()));};for(std::size_t i=0;i<bindings_.size();++i){place(bindings_[i],{x,4+int(i)*24,available,20});place(remove_[i],{x+available+2,4+int(i)*24,20,20});}place(add_,{w-48,4,20,20});place(reset_,{w-24,4,20,20});}
 void onPaint(ui::PaintEvent& event)override{auto& g=*event.graphics();auto clip=(viewport_()&bounds()).offset(-bounds().origin());g.saveClip();UiPaintScale scale(g);g.clipRect(uiLogical(clip));auto r=uiLogical(clientBounds());g.fillRect(skin_["background"],r);{PreferenceSearchPaint muted(g,*this);if(customized_)g.fillRect(skin_["accent"],{0,3,1,std::max(0,r.h-6)});auto lines=shortcutWrapped(font_,title_,nameWidth()-5);int y=6;for(auto& line:lines){font_.draw(g,line,4,y,skin_["text"]);y+=12;}if(bindings_.empty())font_.draw(g,language_.text("shortcuts.unset",U"未设置"),nameWidth()+8,8,skin_["muted"]);g.fillRect(skin_["border"],{3,r.h-1,std::max(0,r.w-6),1});}g.restoreClip();}
};
}
