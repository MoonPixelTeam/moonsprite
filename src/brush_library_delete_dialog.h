#pragma once
#include "native_widgets.h"
#include "native_preferences_language.h"
#include "ui/message.h"
#include "ui/resize_event.h"
namespace moon {
inline std::u32string confirmationText(const std::shared_ptr<PreferencesLanguage>& language,const char* key,std::u32string fallback={}){if(language){const auto found=language->text.find(unicodeText(key));if(found!=language->text.end())return found->second[std::clamp(language->locale,0,8)];}return fallback;}
inline std::u32string confirmationName(std::u32string message,const std::u32string& name){if(auto at=message.find(U"{name}");at!=std::u32string::npos)message.replace(at,6,name);return message;}

// Shared native requestDialog confirmation; no mutation before explicit acceptance.
class ConfirmationDialog:public PixelDialog {
 const PixelFont& font_;const Skin& skin_;std::u32string message_,title_,detail_;bool accepted_=false;PixelButton *cancel_,*remove_,*headerClose_;
 std::vector<std::u32string> lines(const std::u32string& value,int width)const{std::vector<std::u32string> result;std::u32string line;for(auto c:value){if(c==U'\n'){result.push_back(line);line.clear();continue;}auto next=line+c;if(!line.empty()&&font_.measure(next)>width){result.push_back(line);line.clear();}line+=c;}if(!line.empty())result.push_back(line);return result;}
 static constexpr int lineHeight=UiSpacing::labelHeight+UiSpacing::related;
 int buttonWidth(const PixelButton& button)const{return std::max(54,font_.measure(button.caption)+12);}
public:
 ConfirmationDialog(const PixelFont& font,const Skin& skin,const Skin& icons,std::u32string title,std::u32string message,std::u32string detail,std::u32string acceptCaption,std::shared_ptr<PreferencesLanguage> language={}):PixelDialog(skin,""),font_(font),skin_(skin),message_(std::move(message)),title_(std::move(title)),detail_(std::move(detail)){
  setAutoRemap(false);setWantFocus(true);cancel_=new PixelButton(font,skin,confirmationText(language,"common.cancel",U"取消"),[this]{closeWindow(nullptr);});remove_=new PixelButton(font,skin,std::move(acceptCaption),[this]{accepted_=true;closeWindow(nullptr);});headerClose_=new PixelButton(font,skin,U"",[this]{closeWindow(nullptr);});headerClose_->iconSkin=&icons;headerClose_->icon="close";headerClose_->skinStyle="icon_button";addChild(cancel_);addChild(remove_);addChild(headerClose_);
 }

 bool accepted()const{return accepted_;}
 gfx::Size minimumDialogSize(int physicalWidth)const override{
  const int minimum=std::max(font_.measure(title_)+36,
   2*DialogLayout::inset+buttonWidth(*cancel_)+UiSpacing::related+buttonWidth(*remove_));
  const int textWidth=std::max(minimum,physicalWidth/uiScale)-2*DialogLayout::inset;
  const int rows=int(lines(message_,textWidth).size()+lines(detail_,textWidth).size());
  const int gap=detail_.empty()?0:UiSpacing::related;
  return {minimum*uiScale,DialogLayout::fit(DialogLayout::bodyTop+rows*lineHeight+gap)*uiScale};
 }
 gfx::Size preferredSize(int physicalWidth)const{
  auto size=minimumDialogSize(physicalWidth);
  size.w=std::max(size.w,physicalWidth);
  return size;
 }
 void onResize(ui::ResizeEvent& ev)override{
  setBoundsQuietly(ev.bounds());
  const auto r=bounds();
  const int y=r.y+DialogLayout::footer(r.h/uiScale)*uiScale;
  const int acceptWidth=buttonWidth(*remove_),cancelWidth=buttonWidth(*cancel_);
  remove_->setBounds({r.x2()-(DialogLayout::inset+acceptWidth)*uiScale,y,acceptWidth*uiScale,textControlHeight*uiScale});
  cancel_->setBounds({remove_->bounds().x-(cancelWidth+UiSpacing::related)*uiScale,y,cancelWidth*uiScale,textControlHeight*uiScale});
  layoutHeaderButton(headerClose_);
 }
 void paintDialogContents(ui::PaintEvent& ev)override{
  auto& g=*ev.graphics();UiPaintScale scale(g);
  const auto r=uiLogical(clientBounds());
  drawDialogTitle(font_,g,r,title_);
  const auto body=DialogLayout::body(r);
  int y=body.y;
  auto draw=[&](const auto& value,const char* color){
   for(const auto& line:lines(value,body.w)){
    font_.draw(g,line,body.x,y,skin_[color]);y+=lineHeight;
   }
  };
  draw(message_,"text");
  if(!detail_.empty()){y+=UiSpacing::related;draw(detail_,"muted");}
 }
 bool onProcessMessage(ui::Message* msg)override{if(msg->type()==ui::kKeyDownMessage&&static_cast<ui::KeyMessage*>(msg)->scancode()==ui::kKeyEsc){closeWindow(nullptr);return true;}return PixelPopupWindow::onProcessMessage(msg);}
 void smoke(int choice){if(choice==2)remove_->Click();else if(choice==3)headerClose_->Click();else if(choice==1){ui::KeyMessage key(ui::kKeyDownMessage,ui::kKeyEsc,ui::kKeyNoneModifier,0,0);onProcessMessage(&key);}else cancel_->Click();}
};
// Existing brush callers retain their exact message, labels and decisions.
class BrushLibraryDeleteDialog final:public ConfirmationDialog {
public:
 BrushLibraryDeleteDialog(const PixelFont& font,const Skin& skin,const Skin& icons,std::u32string label,std::shared_ptr<PreferencesLanguage> language):ConfirmationDialog(font,skin,icons,confirmationText(language,"brush.deleteTitle",U"删除笔刷"),confirmationName(confirmationText(language,"brush.deleteMessage",U"确定删除“{name}”吗？"),label),confirmationText(language,"brush.deleteDetail",U"删除后无法从 MoonSprite 中恢复。"),confirmationText(language,"common.delete",U"删除"),language){}
 BrushLibraryDeleteDialog(const PixelFont& font,const Skin& skin,const Skin& icons,std::u32string label,std::u32string title=U"删除笔刷",std::u32string detail=U"删除后无法从 MoonSprite 中恢复。"):ConfirmationDialog(font,skin,icons,std::move(title),U"确定删除“"+label+U"”吗？",std::move(detail),U"删除"){}
};
}
