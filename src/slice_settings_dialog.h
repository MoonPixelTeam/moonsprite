#pragma once
#include "native_widgets.h"
#include "document_slices.h"
#include "native_preferences_language.h"
#include "lua_script_numeric_widgets.h"
#include "ui/message.h"
#include "ui/resize_event.h"
namespace moon {
class SliceSettingsDialog final:public PixelDialog {
 const PixelFont& font_;const Skin& skin_;bool automatic_,accepted_=false,preview_=true;int width_,height_;std::array<ScriptNumberEntry*,6> fields_{};std::array<ScriptNumberLabel*,6> labels_{};std::array<double,6> values_{};PixelButton *confirm_,*cancel_,*headerClose_,*live_=nullptr;std::function<void(std::vector<SliceRect>)> changed_;
 AutoSliceSettings settings()const{return {sliceRound(values_[0]),sliceRound(values_[1]),sliceRound(values_[2]),sliceRound(values_[3]),sliceRound(values_[4]),sliceRound(values_[5])};}
 std::u32string text(const char* key)const{return preferenceMessage(const_cast<SliceSettingsDialog&>(*this),unicodeText(key));}
 std::u32string label(int i)const{static const char* automaticKeys[]={"common.width","common.height","toolOptions.autoSliceGapX","toolOptions.autoSliceGapY","toolOptions.autoSliceStartX","toolOptions.autoSliceStartY"};if(automatic_)return text(automaticKeys[i]);return i==0?U"X":i==1?U"Y":text(i==2?"common.width":"common.height");}
 std::u32string countText()const{const auto count=autoSliceCount(width_,height_,settings());auto value=text(count>10000?"toolOptions.autoSliceTooMany":"toolOptions.autoSliceCount");auto replace=[&](const std::u32string& key,std::uint64_t number){const auto n=std::to_string(number);const auto at=value.find(key);if(at!=std::u32string::npos)value.replace(at,key.size(),std::u32string(n.begin(),n.end()));};replace(U"{count}",count);replace(U"{limit}",10000);return value;}
 void commitFields(){for(auto field:fields_)if(field)field->commitValue();}
 void changed(){if(automatic_){const auto count=autoSliceCount(width_,height_,settings());confirm_->setEnabled(count>0&&count<=10000);if(changed_)changed_(preview_?autoSliceRects(width_,height_,settings()):std::vector<SliceRect>{});}invalidate();}
 void accept(){commitFields();if(confirm_->isEnabled()){accepted_=true;closeWindow(nullptr);}}

public:
 SliceSettingsDialog(const PixelFont& font,const Skin& skin,const Skin& icons,int w,int h,bool automatic,SliceRect rect={},std::function<void(std::vector<SliceRect>)> changed={},std::shared_ptr<PreferencesLanguage> language={}):PixelDialog(skin,"",ui::PopupWindow::ClickBehavior::CloseOnClickInOtherWindow),font_(font),skin_(skin),automatic_(automatic),width_(w),height_(h),changed_(std::move(changed)){
 if(language)setProperty(language);setAutoRemap(false);setWantFocus(true);setEnterBehavior(ui::PopupWindow::EnterBehavior::DoNothingOnEnter);if(automatic_)values_={double(std::min(16,w)),double(std::min(16,h)),0,0,0,0};else values_={double(rect.x),double(rect.y),double(rect.width),double(rect.height),0,0};
 for(int i=0;i<(automatic_?6:4);++i){
  const bool size=automatic_?i<2:i>=2;const int extent=i%2==0?width_:height_;
  auto entry=new ScriptNumberEntry(font,skin,values_[i],size?1:0,(automatic_&&i>=4)||(!automatic_&&i<2)?extent-1:extent,1,false);
  entry->suffix=automatic_||i>=2?U"px":U"";addChild(entry);fields_[i]=entry;
  entry->changed=[this,i](double next){values_[i]=next;this->changed();};entry->submitted=[this]{accept();};entry->cancel=[this]{closeWindow(nullptr);};
  labels_[i]=new ScriptNumberLabel([this,i]{return fields_[i];});addChild(labels_[i]);
 }

 confirm_=new PixelButton(font,skin,text(automatic?"toolOptions.autoSliceCreate":"common.apply"),[this]{accept();});addChild(confirm_);cancel_=new PixelButton(font,skin,text("common.cancel"),[this]{closeWindow(nullptr);});addChild(cancel_);headerClose_=new PixelButton(font,skin,U"",[this]{closeWindow(nullptr);});headerClose_->iconSkin=&icons;headerClose_->icon="close";headerClose_->skinStyle="icon_button";addChild(headerClose_);
 if(automatic_){live_=new PixelButton(font,skin,text("common.livePreview"),[this]{preview_=!preview_;live_->icon=preview_?"check":"checkboxUnchecked";this->changed();});live_->iconSkin=&icons;live_->bareIconWithCaption=true;live_->icon="check";addChild(live_);}this->changed();
 }
 bool accepted()const{return accepted_;}SliceRect rect()const{return clampSliceRect({sliceRound(values_[0]),sliceRound(values_[1]),sliceRound(values_[2]),sliceRound(values_[3])},width_,height_);}std::vector<SliceRect> rectangles()const{return autoSliceRects(width_,height_,settings());}
 gfx::Size minimumDialogSize(int)const override{int column=120;for(int i=0;i<(automatic_?6:4);++i)column=std::max(column,font_.measure(label(i))+8);const int buttons=font_.measure(confirm_->caption)+font_.measure(cancel_->caption)+50;return {std::max({260,2*column+14,buttons,font_.measure(text(automatic_?"toolOptions.autoSlice":"toolOptions.sliceProperties"))+36})*uiScale,DialogLayout::fit(DialogLayout::field(automatic_?3:1)+textControlHeight+(automatic_?38:0))*uiScale};}
 void onResize(ui::ResizeEvent& ev)override{setBoundsQuietly(ev.bounds());const auto r=bounds();const int column=(r.w-14*uiScale)/2;for(int i=0;i<(automatic_?6:4);++i){fields_[i]->setBounds({r.x+6*uiScale+(i%2)*(column+2*uiScale),r.y+DialogLayout::field(i/2)*uiScale,column,textControlHeight*uiScale});const auto b=fields_[i]->bounds();labels_[i]->setBounds({b.x,b.y-12*uiScale,b.w,10*uiScale});}const int cw=std::max(66,font_.measure(confirm_->caption)+16)*uiScale,xw=std::max(58,font_.measure(cancel_->caption)+16)*uiScale;confirm_->setBounds({r.x2()-6*uiScale-cw,r.y+DialogLayout::footer(r.h/uiScale)*uiScale,cw,20*uiScale});cancel_->setBounds({confirm_->bounds().x-2*uiScale-xw,r.y+DialogLayout::footer(r.h/uiScale)*uiScale,xw,20*uiScale});if(live_)live_->setBounds({r.x+6*uiScale,r.y+DialogLayout::field(3)*uiScale,(font_.measure(live_->caption)+24)*uiScale,20*uiScale});layoutHeaderButton(headerClose_);}
 void paintDialogContents(ui::PaintEvent& ev)override{auto& g=*ev.graphics();UiPaintScale scale(g);const auto r=uiLogical(clientBounds());drawDialogTitle(font_,g,r,text(automatic_?"toolOptions.autoSlice":"toolOptions.sliceProperties"));const int column=(r.w-14)/2;for(int i=0;i<(automatic_?6:4);++i)font_.draw(g,label(i),r.x+6+(i%2)*(column+2),r.y+DialogLayout::label(i/2),skin_["text"]);if(automatic_){auto lines=preferenceLines(font_,countText(),r.w-12);int y=r.y+DialogLayout::field(3)+24;for(auto& line:lines){font_.draw(g,line,r.x+6,y,skin_["text"]);y+=11;}}}
 bool onProcessMessage(ui::Message* msg)override{if(msg->type()==ui::kCloseMessage||msg->type()==ui::kCloseDisplayMessage)for(auto label:labels_)if(label)label->cancelDrag();if(processDialogGeometry(msg))return true;if(msg->type()==ui::kKeyDownMessage){const auto code=static_cast<ui::KeyMessage*>(msg)->scancode();if(code==ui::kKeyEsc){closeWindow(nullptr);return true;}if(code==ui::kKeyEnter||code==ui::kKeyEnterPad){for(auto field:fields_)if(field&&field->hasFocus())return field->onProcessMessage(msg);accept();return true;}}return PixelPopupWindow::onProcessMessage(msg);}
 ~SliceSettingsDialog(){for(auto label:labels_)if(label)label->cancelDrag();}
};
}
