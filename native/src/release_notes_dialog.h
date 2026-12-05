#pragma once
#include "help_dialog.h"
#include "release_notes.h"
#include "project_information_format.h"
namespace moon {
class ReleaseNotesDialog final:public PixelDialog {
 const PixelFont& font_;const Skin& skin_;const releases::Definition& release_;int language_;HelpPane* body_;PixelButton *done_,*close_;
 std::u32string text(const char32_t* zh,const char32_t* en)const{return language_?en:zh;}
 std::u32string translated(const releases::Text& value)const{const auto key=U"native.release."+value[0];auto language=preferencesLanguage(const_cast<ReleaseNotesDialog&>(*this));if(language&&language->text.count(key))return preferenceMessage(const_cast<ReleaseNotesDialog&>(*this),key);return value[language_];}
 std::u32string message(const char* key)const{return preferenceMessage(const_cast<ReleaseNotesDialog&>(*this),unicodeText(key));}
 std::u32string countLabel(std::size_t count)const{auto value=message("latestRelease.itemCount");const auto at=value.find(U"{count}");if(at!=std::u32string::npos)value.replace(at,7,unicodeText(std::to_string(count)));return value;}
 std::u32string title()const{return message("latestRelease.title")+text(U" · 旧版历史",U" · Legacy history");}
public:
 ReleaseNotesDialog(const PixelFont& font,const Skin& skin,const Skin& icons,const releases::Definition& release,int language=0,std::shared_ptr<PreferencesLanguage> languageData={}):PixelDialog(skin,"",ui::PopupWindow::ClickBehavior::CloseOnClickInOtherWindow),font_(font),skin_(skin),release_(release),language_(language==0?0:1){if(languageData)setProperty(languageData);setAutoRemap(false);setWantFocus(true);setEnterBehavior(ui::PopupWindow::EnterBehavior::DoNothingOnEnter);body_=new HelpPane(font,skin);addChild(body_);
 std::vector<HelpPane::Block> blocks;
 blocks.push_back({text(U"原生开发版 · 以下为旧版发行说明",U"Native development build · Legacy release notes"),-1,true});blocks.push_back({text(U"旧版版本：",U"Legacy version: ")+unicodeText(release_.version)});static const char* locales[]{"zh-CN","en-US","ja-JP","ko-KR","fr-FR","de-DE","es-ES","pt-BR","ru-RU"};ProjectInformationFormat format(locales[std::clamp(language,0,8)],{},"yMMMMd");blocks.push_back({unicodeText(format.date(release_.publishedAt+"T00:00:00")),-1,true});blocks.push_back({translated(release_.summary)});
 for(const auto& section:release_.sections){blocks.push_back({translated(section.title)+U" · "+countLabel(section.items.size()),-1,true});for(const auto& item:section.items)blocks.push_back({translated(item)});}body_->setBlocks(std::move(blocks));
 done_=new PixelButton(font,skin,message("common.done"),[this]{closeWindow(nullptr);});addChild(done_);close_=new PixelButton(font,skin,U"",[this]{closeWindow(nullptr);});close_->iconSkin=&icons;close_->icon="close";close_->skinStyle="icon_button";addChild(close_);}
 gfx::Size minimumDialogSize(int)const override{return {std::max({480,font_.measure(title())+38,font_.measure(done_->caption)+28})*uiScale,420*uiScale};}
 void onResize(ui::ResizeEvent& ev)override{setBoundsQuietly(ev.bounds());const auto r=bounds();const int w=r.w/uiScale,h=r.h/uiScale;layoutHeaderButton(close_);const int footer=DialogLayout::footer(h);body_->setBounds(uiPhysical({6,DialogLayout::bodyTop,w-12,std::max(1,footer-6-DialogLayout::bodyTop)}).offset(r.origin()));const int dw=font_.measure(done_->caption)+16;done_->setBounds(uiPhysical({w-6-dw,footer,dw,textControlHeight}).offset(r.origin()));}
 void paintDialogContents(ui::PaintEvent& ev)override{auto& g=*ev.graphics();UiPaintScale scale(g);drawDialogTitle(font_,g,uiLogical(clientBounds()),title());}
 bool onProcessMessage(ui::Message* msg)override{if(processDialogGeometry(msg))return true;if(msg->type()==ui::kKeyDownMessage&&static_cast<ui::KeyMessage*>(msg)->scancode()==ui::kKeyEsc){closeWindow(nullptr);return true;}return PixelPopupWindow::onProcessMessage(msg);}
 std::string version()const{return release_.version;}int itemCount()const{int count=0;for(const auto& section:release_.sections)count+=int(section.items.size());return count;}void focusContent(){body_->requestFocus();}int scroll()const{return body_->scroll();}
 void smokeLanguage(){if(done_->caption!=message("common.done")||translated(release_.summary).find(U"native.release.")==0||done_->bounds().w/uiScale<font_.measure(done_->caption)+12)throw std::runtime_error("Release language/layout missing");}
 void smokeScroll(){ui::KeyMessage key(ui::kKeyDownMessage,ui::kKeyPageDown,ui::kKeyNoneModifier,0,0);body_->onProcessMessage(&key);}void smokeDone(){done_->Click();}void smokeClose(){close_->Click();}
};
}