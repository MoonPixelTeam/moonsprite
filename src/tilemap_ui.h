#pragma once
#include "document.h"
#include "native_preferences_language.h"
#include "lua_script_numeric_widgets.h"
#include "javascript_text.h"
#include "ui/tooltips.h"
#include "tileset_management_panel.h"
#include "native_widgets.h"
#include "canvas_renderer.h"
#include "os/system.h"
#include "os/surface.h"
#include "ui/message.h"
#include "ui/resize_event.h"
#include <map>
#include <array>
namespace moon {
class TilemapLayerDialog final:public PixelDialog {
 const PixelFont& font_;const Skin& skin_;bool convert_,submitting_=false;std::vector<tiles::Tileset> sets_;
 PixelEntry* name_;ScriptNumberEntry *width_,*height_;PixelDropdown* shared_;PixelButton *close_,*ok_,*cancel_;
 std::array<ScriptNumberLabel*,2> dimensionLabels_{};std::u32string error_,defaultName_,title_,nameLabel_,widthLabel_,heightLabel_,setLabel_,description_,hint_;
 std::u32string text(const char32_t* key,const char32_t* fallback){return preferencesLanguage(*this)?preferenceMessage(*this,key):std::u32string(fallback);}
 int body(int width)const{return DialogLayout::bodyTop+(convert_?int(preferenceLines(font_,description_,width-12).size())*11+6:0);}
 int sizeLabel(int width)const{return body(width)+10+textControlHeight+6+(convert_?0:10+textControlHeight+6+(shared_->selectedIndex()>0?int(preferenceLines(font_,hint_,width-12).size())*11+6:0));}
 int footer(int width)const{return sizeLabel(width)+10+textControlHeight+8+22;}
 void controls(){for(auto w:std::array<ui::Widget*,6>{name_,width_,height_,shared_,ok_,cancel_})w->setEnabled(!submitting_);close_->setEnabled(!submitting_);if(!convert_&&shared_->selectedIndex()>0){width_->setEnabled(false);height_->setEnabled(false);}}
 void submit(){if(submitting_)return;submitting_=true;controls();try{
  width_->commitValue();height_->commitValue();auto name=std::u32string(javascriptTrim(unicodeText(name_->text())));if(name.empty())name=defaultName_;
  const auto i=shared_->selectedIndex();const auto shared=!convert_&&i>0?sets_.at(std::size_t(i-1)).id:std::string{};
  if(!accept(name,int(std::trunc(width_->value())),int(std::trunc(height_->value())),shared))throw std::runtime_error(utf8Text(text(U"workspace.canvasCreateError",U"无法创建画布")));
  closeWindow(nullptr);
 }catch(const std::exception& e){error_=unicodeText(e.what());invalidate();}submitting_=false;controls();}
public:
 std::function<bool(std::u32string,int,int,const std::string&)> accept;
 TilemapLayerDialog(const PixelFont& font,const Skin& skin,const Skin& icons,const Document& doc,bool convert,std::shared_ptr<PreferencesLanguage> language={})
 :PixelDialog(skin,""),font_(font),skin_(skin),convert_(convert){
  if(language)setProperty(language);setAutoRemap(false);setWantFocus(true);setEnterBehavior(ui::PopupWindow::EnterBehavior::DoNothingOnEnter);
  defaultName_=convert?std::u32string(javascriptTrim(doc.layer().name)):std::u32string{};if(defaultName_.empty())defaultName_=text(U"workspace.tilemap.layerName",U"瓦片图层");
  title_=text(convert?U"layers.convertToTilemap":U"layers.newTilemap",convert?U"转换为瓦片图层":U"新建瓦片图层");nameLabel_=text(U"layers.name",U"名称");widthLabel_=text(U"layers.tileWidth",U"瓦片宽度");heightLabel_=text(U"layers.tileHeight",U"瓦片高度");setLabel_=text(U"layers.tilemapTileset",U"瓦片集");description_=text(U"layers.convertTilemapDialogDescription",U"按瓦片尺寸裁切当前图层的每一帧。");hint_=text(U"layers.existingTilemapTilesetHint",U"使用已有瓦片集的尺寸。");
  name_=new PixelEntry(font,skin);name_->setMaxTextLength(96);name_->setText(utf8Text(defaultName_));name_->accept=[this]{submit();};addChild(name_);
  width_=new ScriptNumberEntry(font,skin,std::max(1,std::min(16,doc.width())),1,256,1,false);height_=new ScriptNumberEntry(font,skin,std::max(1,std::min(16,doc.height())),1,256,1,false);
  int axis=0;for(auto entry:{width_,height_}){entry->suffix=U"px";entry->submitted=[this]{submit();};entry->cancel=[this]{if(!submitting_)closeWindow(nullptr);};addChild(entry);dimensionLabels_[axis]=new ScriptNumberLabel([entry]{return entry;});addChild(dimensionLabels_[axis++]);}
  shared_=new PixelDropdown(font,skin);addChild(shared_);std::vector<std::u32string> options{text(U"layers.newTilemapTileset",U"新增瓦片集")},tips{text(U"layers.newTilemapTilesetDescription",U"为此图层创建独立的瓦片集。")};
  for(const auto& t:doc.timeline().state().tilesets)if(std::any_of(doc.timeline().state().layers.begin(),doc.timeline().state().layers.end(),[&](const auto& l){return l.kind=="tilemap"&&l.tilemapTilesetId==t.id;})){tiles::Tileset header;header.id=t.id;header.name=t.name;header.tileWidth=t.tileWidth;header.tileHeight=t.tileHeight;sets_.push_back(std::move(header));options.push_back(t.name);tips.push_back(unicodeText(std::to_string(t.tileWidth)+" x "+std::to_string(t.tileHeight)+"px"));}
  shared_->setOptions(options);for(const auto& tip:tips)shared_->optionTooltips.push_back(utf8Text(tip));shared_->setSelectedIndex(0);shared_->changed=[this](int i){if(i>0){width_->sync(sets_.at(i-1).tileWidth);height_->sync(sets_.at(i-1).tileHeight);}controls();const auto r=bounds();const auto size=minimumDialogSize(r.w);setBounds({r.x,r.y,size.w,size.h});};shared_->setVisible(!convert_);
  close_=new PixelButton(font,skin,U"",[this]{if(!submitting_)closeWindow(nullptr);});close_->iconSkin=&icons;close_->icon="close";close_->skinStyle="icon_button";
  ok_=new PixelButton(font,skin,text(convert?U"layers.convertTilemap":U"layers.createTilemap",convert?U"转换":U"创建"),[this]{submit();});ok_->iconSkin=&icons;ok_->icon="tilemap";ok_->iconWithCaption=true;cancel_=new PixelButton(font,skin,text(U"common.cancel",U"取消"),[this]{if(!submitting_)closeWindow(nullptr);});for(auto button:{close_,ok_,cancel_})addChild(button);
 }
 gfx::Size minimumDialogSize(int requested)const override{const int buttons=font_.measure(ok_->caption)+font_.measure(cancel_->caption)+56;const int width=std::max({280,2*font_.measure(widthLabel_)+20,2*font_.measure(heightLabel_)+20,font_.measure(setLabel_)+12,buttons});return {width*uiScale,(footer(std::max(width,requested/uiScale))+textControlHeight+6)*uiScale};}
 void onResize(ui::ResizeEvent& ev)override{setBoundsQuietly(ev.bounds());const auto r=bounds();const int w=r.w/uiScale;auto place=[&](ui::Widget* c,int x,int y,int width){c->setBounds({r.x+x*uiScale,r.y+y*uiScale,width*uiScale,textControlHeight*uiScale});};layoutHeaderButton(close_);place(name_,6,body(w)+10,w-12);place(shared_,6,body(w)+10+textControlHeight+16,w-12);const int y=sizeLabel(w);place(width_,6,y+10,(w-14)/2);place(height_,8+(w-14)/2,y+10,(w-14)/2);place(dimensionLabels_[0],6,y,(w-14)/2);place(dimensionLabels_[1],8+(w-14)/2,y,(w-14)/2);int cancelWidth=font_.measure(cancel_->caption)+18,okWidth=font_.measure(ok_->caption)+34;place(cancel_,w-8-cancelWidth-okWidth,footer(w),cancelWidth);place(ok_,w-6-okWidth,footer(w),okWidth);}
 void paintDialogContents(ui::PaintEvent& ev)override{auto& g=*ev.graphics();UiPaintScale scale(g);const auto r=uiLogical(clientBounds());auto title=title_;while(!title.empty()&&font_.measure(title)>r.w-32)title.pop_back();drawDialogTitle(font_,g,r,title);int y=DialogLayout::bodyTop;if(convert_)for(const auto& line:preferenceLines(font_,description_,r.w-12)){font_.draw(g,line,r.x+6,r.y+y,skin_["text"]);y+=11;}font_.draw(g,nameLabel_,r.x+6,r.y+body(r.w),skin_["text"]);if(!convert_){font_.draw(g,setLabel_,r.x+6,r.y+body(r.w)+10+textControlHeight+6,skin_["text"]);if(shared_->selectedIndex()>0){int hintY=body(r.w)+20+2*textControlHeight+6;for(const auto& line:preferenceLines(font_,hint_,r.w-12)){font_.draw(g,line,r.x+6,r.y+hintY,skin_["text"]);hintY+=11;}}}font_.draw(g,widthLabel_,r.x+6,r.y+sizeLabel(r.w),skin_["text"]);font_.draw(g,heightLabel_,r.x+8+(r.w-14)/2,r.y+sizeLabel(r.w),skin_["text"]);if(!error_.empty()){auto lines=preferenceLines(font_,error_,r.w-12);if(!lines.empty())font_.draw(g,lines.front(),r.x+6,r.y+footer(r.w)-16,skin_["text"]);}}
 void smoke(int mode){if(mode==0){if(name_->text().empty()||!width_->bounds().createIntersection(height_->bounds()).isEmpty())throw std::runtime_error("Tilemap dialog default/layout");cancel_->Click();return;}name_->setText("  ");if(mode==2){if(sets_.empty())throw std::runtime_error("Tilemap shared fixture");shared_->setSelectedIndex(1,true);if(width_->isEnabled()||height_->isEnabled()||width_->value()!=sets_[0].tileWidth||height_->value()!=sets_[0].tileHeight)throw std::runtime_error("Tilemap shared dimensions");submit();return;}const auto initial=width_->value();width_->setText("1+2");width_->Change();if(width_->value()!=initial)throw std::runtime_error("Tilemap dimension draft published");ui::KeyMessage enter(ui::kKeyDownMessage,ui::kKeyEnter,ui::kKeyNoneModifier,0,0);width_->onProcessMessage(&enter);if(width_->value()!=3||!isVisible())throw std::runtime_error("Tilemap expression submitted dialog");height_->setText("2.9");height_->commitValue();submit();if(mode==3){if(!isVisible()||error_.empty())throw std::runtime_error("Tilemap failed submit closed form");cancel_->Click();}}
};
// Legacy FreeTileLayerDialog: name plus new/shared collection, no tile-size fields.
class FreeTileLayerDialog final:public PixelDialog {
 const PixelFont& font_;const Skin& skin_;PixelEntry* name_;PixelDropdown* sets_;PixelButton *close_,*ok_,*cancel_;std::vector<std::string> ids_;std::u32string error_,defaultName_,title_,nameLabel_,setLabel_,hint_;bool submitting_=false;
 std::u32string text(const char32_t* key,const char32_t* fallback){return preferencesLanguage(*this)?preferenceMessage(*this,key):std::u32string(fallback);}
 int footerY(int width)const{return DialogLayout::field(1)+textControlHeight+6+(sets_->selectedIndex()>0?int(preferenceLines(font_,hint_,width-12).size())*11+6:0)+22;}
 void controls(){for(auto w:std::array<ui::Widget*,5>{name_,sets_,close_,ok_,cancel_})w->setEnabled(!submitting_);}
 void submit(){if(submitting_)return;submitting_=true;controls();try{auto name=std::u32string(javascriptTrim(unicodeText(name_->text())));if(name.empty())name=defaultName_;const auto i=sets_->selectedIndex();if(!accept(name,i>0?ids_.at(std::size_t(i-1)):std::string{}))throw std::runtime_error(utf8Text(text(U"workspace.canvasCreateError",U"无法创建画布。")));closeWindow(nullptr);}catch(const std::exception& e){error_=unicodeText(e.what());invalidate();}submitting_=false;controls();}
public:
 std::function<bool(std::u32string,const std::string&)> accept;
 FreeTileLayerDialog(const PixelFont& font,const Skin& skin,const Skin& icons,const Document& doc,std::shared_ptr<PreferencesLanguage> language={}):PixelDialog(skin,""),font_(font),skin_(skin){
  if(language)setProperty(language);title_=text(U"layers.newFreeTile",U"新建自由瓦片图层");defaultName_=text(U"workspace.freeTile.layerName",U"自由瓦片图层");nameLabel_=text(U"layers.name",U"名称");setLabel_=text(U"layers.freeTileSet",U"瓦片集");hint_=text(U"layers.existingFreeTileSetHint",U"此图层共享源瓦片，实例仍保持独立。");
  setAutoRemap(false);setWantFocus(true);name_=new PixelEntry(font,skin);name_->setMaxTextLength(96);name_->setText(utf8Text(defaultName_));name_->accept=[this]{submit();};sets_=new PixelDropdown(font,skin);std::vector<std::u32string> names{text(U"layers.newFreeTileSet",U"新增瓦片集")};sets_->optionTooltips.push_back(utf8Text(text(U"layers.newFreeTileSetDescription",U"为此图层创建独立的瓦片集。")));
  for(const auto& l:doc.timeline().state().layers)if(l.kind=="free-tile"&&l.freeTiles&&std::find(ids_.begin(),ids_.end(),l.freeTiles->setId)==ids_.end()){ids_.push_back(l.freeTiles->setId);names.push_back(l.name);auto count=text(U"layers.freeTileSetSourceCount",U"{count} 个源瓦片");if(auto at=count.find(U"{count}");at!=std::u32string::npos)count.replace(at,7,unicodeText(std::to_string(l.freeTiles->sources.size())));sets_->optionTooltips.push_back(utf8Text(count));}
  sets_->setOptions(names);sets_->setSelectedIndex(0);sets_->changed=[this](int){const auto r=bounds();const auto size=minimumDialogSize(r.w);setBounds({r.x,r.y,size.w,size.h});};close_=new PixelButton(font,skin,U"",[this]{if(!submitting_)closeWindow(nullptr);});close_->iconSkin=&icons;close_->icon="close";close_->skinStyle="icon_button";ok_=new PixelButton(font,skin,text(U"layers.createFreeTile",U"创建"),[this]{submit();});ok_->iconSkin=&icons;ok_->icon="freeTile";ok_->iconWithCaption=true;cancel_=new PixelButton(font,skin,text(U"common.cancel",U"取消"),[this]{if(!submitting_)closeWindow(nullptr);});for(ui::Widget* w:std::array<ui::Widget*,5>{name_,sets_,close_,ok_,cancel_})addChild(w);
  auto tips=new ui::TooltipManager;addChild(tips);tips->addTooltipFor(close_,utf8Text(text(U"common.close",U"关闭")));
 }
 gfx::Size minimumDialogSize(int requested)const override{const int width=std::max({260,font_.measure(nameLabel_)+12,font_.measure(setLabel_)+12,font_.measure(ok_->caption)+font_.measure(cancel_->caption)+58});return {width*uiScale,(footerY(std::max(width,requested/uiScale))+textControlHeight+6)*uiScale};}
 void onResize(ui::ResizeEvent& ev)override{setBoundsQuietly(ev.bounds());const auto r=bounds();const int w=r.w/uiScale;layoutHeaderButton(close_);auto place=[&](ui::Widget* c,int x,int y,int width){c->setBounds({r.x+x*uiScale,r.y+y*uiScale,width*uiScale,textControlHeight*uiScale});};place(name_,6,DialogLayout::field(),w-12);place(sets_,6,DialogLayout::field(1),w-12);const int y=footerY(w),okWidth=font_.measure(ok_->caption)+34,cancelWidth=font_.measure(cancel_->caption)+18;place(cancel_,w-8-okWidth-cancelWidth,y,cancelWidth);place(ok_,w-6-okWidth,y,okWidth);}
 void paintDialogContents(ui::PaintEvent& ev)override{auto& g=*ev.graphics();UiPaintScale scale(g);const auto r=uiLogical(clientBounds());auto title=title_;while(!title.empty()&&font_.measure(title)>r.w-32)title.pop_back();drawDialogTitle(font_,g,r,title);font_.draw(g,nameLabel_,r.x+6,r.y+DialogLayout::label(),skin_["text"]);font_.draw(g,setLabel_,r.x+6,r.y+DialogLayout::label(1),skin_["text"]);if(sets_->selectedIndex()>0){int y=DialogLayout::field(1)+textControlHeight+6;for(const auto& line:preferenceLines(font_,hint_,r.w-12)){font_.draw(g,line,r.x+6,r.y+y,skin_["text"]);y+=11;}}if(!error_.empty()){const auto lines=preferenceLines(font_,error_,r.w-12);if(!lines.empty())font_.draw(g,lines.front(),r.x+6,r.y+footerY(r.w)-16,skin_["text"]);}}
 void smoke(int mode){if(mode==6){submit();return;}if(mode==5){name_->setText("Retry name");submit();if(!isVisible()||error_.empty())throw std::runtime_error("Free layer failed submit lost draft");cancel_->Click();return;}if(mode==1||mode==4){if(name_->text()!=utf8Text(defaultName_)||ok_->bounds().createIntersection(cancel_->bounds()).w>0)throw std::runtime_error("Free layer localized defaults/layout");closeWindow(nullptr);return;}if(mode==3&&!ids_.empty())sets_->setSelectedIndex(1,true);name_->setText("   ");submit();}
};

}
