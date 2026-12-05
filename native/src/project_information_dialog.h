#pragma once
#include "native_widgets.h"
#include "document.h"
#include "native_preferences_language.h"
#include "ui/tooltips.h"
#include "ui/message.h"
#include "ui/resize_event.h"
#include "project_information_format.h"
namespace moon {
class ProjectInformationPane final:public ui::Widget {
 const PixelFont& font_;const Skin& skin_;const Skin& icons_;PixelScrollBar* bar_;int offset_=0,total_=0;
 struct Item {std::u32string label,value;std::string icon;};
 struct Row {Item item;std::vector<std::u32string> lines,labels;gfx::Rect box;int valueX=0;bool highlight=false;};
 std::vector<Item> highlights_,details_;std::vector<Row> rows_;
 std::vector<std::u32string> wrap(const std::u32string& value,int width)const{std::vector<std::u32string> result;std::u32string line;for(auto ch:value){if(ch==U'\n'){result.push_back(line);line.clear();continue;}if(!line.empty()&&font_.measure(line+ch)>std::max(1,width)){result.push_back(line);line.clear();}line+=ch;}if(!line.empty()||result.empty())result.push_back(line);return result;}
 void scrollTo(int v){offset_=std::clamp(v,0,std::max(0,total_-bounds().h/uiScale));bar_->configure(total_,std::max(1,bounds().h/uiScale),offset_);invalidate();}
 void reflow(){rows_.clear();const int width=std::max(1,bounds().w/uiScale-13),half=std::max(1,(width-6)/2);int y=3;
 int labelWidth=0;for(const auto& item:details_)labelWidth=std::max(labelWidth,font_.measure(item.label));labelWidth=std::clamp(labelWidth,60,std::max(60,width*45/100));
 for(const auto& item:details_){Row row;row.item=item;row.valueX=labelWidth+12;row.labels=wrap(item.label,labelWidth);row.lines=wrap(item.value,width-row.valueX-4);row.box={3,y,width,std::max(textControlHeight,int(std::max(row.lines.size(),row.labels.size()))*12+6)};y+=row.box.h+2;rows_.push_back(std::move(row));}total_=y+3;const auto r=bounds();bar_->setBounds({r.x2()-7*uiScale,r.y,7*uiScale,r.h});bar_->setVisible(total_>r.h/uiScale);scrollTo(offset_);}

public:
 ProjectInformationPane(const PixelFont& f,const Skin& s,const Skin& icons,const Document& d,std::shared_ptr<PreferencesLanguage> language={}):ui::Widget(ui::kGenericWidget),font_(f),skin_(s),icons_(icons){if(language)setProperty(language);auto text=[this](const char* key){return preferenceMessage(*this,unicodeText(key));};setTransparent(true);setFocusStop(true);bar_=new PixelScrollBar(s,true);addChild(bar_);bar_->wheelStep=36;bar_->changed=[this](int v){scrollTo(v);};const ProjectInformationFormat format;const auto& info=d.projectInformation();auto duration=unicodeText(projectDuration(info.drawingTimeMs));
 details_={{text("projectInfo.name"),d.name(),{}},{text("projectInfo.canvas"),unicodeText(std::to_string(d.width())+" x "+std::to_string(d.height())+" px"),{}},{text("projectInfo.colorMode"),d.colorMode()==color_mode::Mode::Indexed?text("colorMode.indexed"):d.colorMode()==color_mode::Mode::Grayscale?text("colorMode.grayscale"):text("colorMode.rgba"),{}},{text("projectInfo.layers"),unicodeText(std::to_string(d.timeline().state().layers.size())),{}},{text("projectInfo.strokes"),unicodeText(format.number(info.strokeCount)),{}},{text("projectInfo.drawingTime"),duration,{}},{text("projectInfo.createdAt"),unicodeText(format.date(info.createdAt)),{}},{text("projectInfo.updatedAt"),unicodeText(format.date(info.updatedAt)),{}}};}

 int detailCount()const{return int(details_.size());}int scroll()const{return offset_;}void smokeScroll(){scrollTo(total_);}
 void onResize(ui::ResizeEvent& ev)override{setBoundsQuietly(ev.bounds());reflow();}
 bool onProcessMessage(ui::Message* msg)override{if(msg->type()==ui::kMouseWheelMessage){scrollTo(offset_+static_cast<ui::MouseMessage*>(msg)->wheelDelta().y*36);return true;}if(msg->type()==ui::kKeyDownMessage){auto key=static_cast<ui::KeyMessage*>(msg)->scancode();if(key==ui::kKeyUp||key==ui::kKeyDown||key==ui::kKeyPageUp||key==ui::kKeyPageDown){scrollTo(offset_+(key==ui::kKeyUp||key==ui::kKeyPageUp?-1:1)*(key==ui::kKeyUp||key==ui::kKeyDown?36:bounds().h/uiScale));return true;}}return ui::Widget::onProcessMessage(msg);}
 void smokeLayout()const{if(!highlights_.empty()||details_.size()!=8)throw std::runtime_error("Project information row catalog");for(const auto& row:rows_){const int labelWidth=row.highlight?row.box.w-24:row.valueX-12;const int valueWidth=row.highlight?row.box.w-8:row.box.w-row.valueX-4;for(const auto& line:row.labels)if(font_.measure(line)>std::max(1,labelWidth))throw std::runtime_error("Project information label overflow");for(const auto& line:row.lines)if(font_.measure(line)>std::max(1,valueWidth))throw std::runtime_error("Project information value overflow");}}
 void onPaint(ui::PaintEvent& ev)override{auto& g=*ev.graphics();UiPaintScale scale(g);const auto r=uiLogical(clientBounds());skin_.draw(g,"panel_content",r);g.saveClip();g.clipRect({r.x+2,r.y+2,std::max(0,r.w-11),std::max(0,r.h-4)});for(const auto& row:rows_){auto box=gfx::Rect(row.box).offset(r.origin()+gfx::Point(0,-offset_));if(box.y2()<r.y||box.y>=r.y2())continue;int y=box.y+3,x=box.x+row.valueX;if(row.highlight){icons_.draw(g,row.item.icon,{box.x+3,y,11,11},true);for(const auto& label:row.labels){font_.draw(g,label,box.x+18,y,skin_["muted"]);y+=12;}y+=4;x=box.x+3;}else{int labelY=y;for(const auto& label:row.labels){font_.draw(g,label,box.x+3,labelY,skin_["muted"]);labelY+=12;}}for(const auto& line:row.lines){font_.draw(g,line,x,y,skin_["text"]);y+=12;}}g.restoreClip();}

};
class ProjectInformationDialog final:public PixelDialog {
 const PixelFont& font_;const Skin& skin_;ProjectInformationPane* content_;PixelButton *done_,*close_;
public:
 ProjectInformationDialog(const PixelFont& f,const Skin& s,const Skin& icons,const Document& d,std::shared_ptr<PreferencesLanguage> language={}):PixelDialog(s,"",ui::PopupWindow::ClickBehavior::CloseOnClickInOtherWindow),font_(f),skin_(s){if(language)setProperty(language);setAutoRemap(false);setWantFocus(true);setEnterBehavior(ui::PopupWindow::EnterBehavior::DoNothingOnEnter);content_=new ProjectInformationPane(f,s,icons,d,language);addChild(content_);done_=new PixelButton(f,s,preferenceMessage(*this,U"common.done"),[this]{closeWindow(nullptr);});addChild(done_);close_=new PixelButton(f,s,U"",[this]{closeWindow(nullptr);});close_->iconSkin=&icons;close_->icon="close";close_->skinStyle="icon_button";addChild(close_);auto tips=new ui::TooltipManager;addChild(tips);tips->addTooltipFor(close_,utf8Text(preferenceMessage(*this,U"common.close")));}
 gfx::Size minimumDialogSize(int)const override{return {std::max({270,font_.measure(preferenceMessage(const_cast<ProjectInformationDialog&>(*this),U"projectInfo.title"))+38,font_.measure(done_->caption)+24})*uiScale,180*uiScale};}
 void onResize(ui::ResizeEvent& ev)override{setBoundsQuietly(ev.bounds());const auto r=bounds();const int w=r.w/uiScale,h=r.h/uiScale;layoutHeaderButton(close_);const int footer=DialogLayout::footer(h);content_->setBounds(uiPhysical({6,DialogLayout::bodyTop,w-12,std::max(1,footer-6-DialogLayout::bodyTop)}).offset(r.origin()));const int doneWidth=std::max(56,font_.measure(done_->caption)+16);done_->setBounds(uiPhysical({w-doneWidth-6,footer,doneWidth,textControlHeight}).offset(r.origin()));}
 void paintDialogContents(ui::PaintEvent& ev)override{auto& g=*ev.graphics();UiPaintScale scale(g);drawDialogTitle(font_,g,uiLogical(clientBounds()),preferenceMessage(*this,U"projectInfo.title"));}
 bool onProcessMessage(ui::Message* msg)override{if(processDialogGeometry(msg))return true;if(msg->type()==ui::kKeyDownMessage&&static_cast<ui::KeyMessage*>(msg)->scancode()==ui::kKeyEsc){closeWindow(nullptr);return true;}return PixelPopupWindow::onProcessMessage(msg);}
 void smokeLayout()const{content_->smokeLayout();}void focusContent(){content_->requestFocus();}int detailCount()const{return content_->detailCount();}void smokeScroll(){content_->smokeScroll();}int scroll()const{return content_->scroll();}void smokeDone(){done_->Click();}
};
}

