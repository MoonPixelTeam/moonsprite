#include "native_ui_motion.h"
#include "editor.h"
#include "ui_frame_capture.h"
#include "modal_shade.h"
#include "floating_panel_geometry.h"
namespace moon::editor {

std::vector<std::vector<HelpPane::Block>> readUsageTips(const std::filesystem::path& file,bool english){
 std::ifstream input(file,std::ios::binary|std::ios::ate);
 if(!input||input.tellg()<=0||input.tellg()>256*1024)return {};
 input.seekg(0);
 std::vector<std::vector<HelpPane::Block>> tips;
 bool selected=false;
 for(std::string line;std::getline(input,line);){
  if(!line.empty()&&line.back()=='\r')line.pop_back();
  if(line.compare(0,3,"\xef\xbb\xbf")==0)line.erase(0,3);
  if(line.rfind("# ",0)==0){
   if(selected)break;
   selected=line==(english?"# Software tips":u8"# 软件小技巧");
  }else if(selected&&line.rfind("## ",0)==0){
   tips.push_back({{unicodeText(line.substr(3)),-1,true}});
  }else if(selected&&!line.empty()&&!tips.empty()){
   tips.back().push_back({unicodeText(line)});
  }
 }
 tips.erase(std::remove_if(tips.begin(),tips.end(),[](const auto& tip){return tip.size()<2;}),tips.end());
 return tips;
}

namespace {
class UsageTipsDialog final:public PixelDialog {
 const PixelFont& font_;
 HelpPane* content_;
 PixelButton *close_,*done_;
 std::u32string title_;
public:
 UsageTipsDialog(const PixelFont& font,const Skin& skin,const Skin& icons,
                 std::shared_ptr<PreferencesLanguage> language,std::vector<HelpPane::Block> blocks)
  :PixelDialog(skin,""),font_(font),title_(language->locale==0?U"使用技巧":U"Tips"){
  setProperty(language);
  setAutoRemap(false);
  setWantFocus(true);
  setEnterBehavior(ui::PopupWindow::EnterBehavior::DoNothingOnEnter);
  attachModalShade(*this);
  auto dismiss=[this]{closeWindow(nullptr);};
  close_=new PixelButton(font,skin,U"",dismiss);
  close_->iconSkin=&icons;
  close_->icon="close";
  close_->skinStyle="icon_button";
  done_=new PixelButton(font,skin,preferenceMessage(*this,U"common.close"),dismiss);
  content_=new HelpPane(font,skin,false);
  addChild(content_);addChild(close_);addChild(done_);
  content_->setBlocks(std::move(blocks));
 }
 gfx::Size minimumDialogSize(int)const override{return {180*uiScale,120*uiScale};}
 void onResize(ui::ResizeEvent& event)override{
  setBoundsQuietly(event.bounds());
  const auto r=uiLogical(clientBounds());
  layoutHeaderButton(close_);
  content_->setBounds(uiDisplayRect(DialogLayout::body(r),bounds().origin()));
  const int width=font_.measure(done_->caption)+16;
  done_->setBounds(uiDisplayRect({r.x2()-DialogLayout::inset-width,DialogLayout::footer(r.h),width,textControlHeight},bounds().origin()));
 }
 void paintDialogContents(ui::PaintEvent& event)override{
  auto& g=*event.graphics();UiPaintScale scale(g);
  drawDialogTitle(font_,g,uiLogical(clientBounds()),title_);
 }
 bool onProcessMessage(ui::Message* message)override{
  if(message->type()==ui::kKeyDownMessage&&static_cast<ui::KeyMessage*>(message)->scancode()==ui::kKeyEsc){
   closeWindow(nullptr);return true;
  }
  return PixelDialog::onProcessMessage(message);
 }
};
}

void Editor::showUsageTips(){
 if(pending_!=Pending::None)return;
 configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));
 const auto language=preferencesLanguage(*this);
 const bool english=language->locale!=0;
 auto tips=readUsageTips(assets_/"home"/"software-tips.md",english);
 std::vector<HelpPane::Block> blocks;
 for(auto& tip:tips)for(auto& block:tip)blocks.push_back(std::move(block));
 if(blocks.empty())blocks.push_back({english?U"Could not read the tips document.":U"无法读取使用技巧文档。"});
 UsageTipsDialog popup(font_,skin_,toolIcons_,language,std::move(blocks));
 popup.setDisplay(display(),false);
 const auto area=bounds();
 const auto minimum=popup.minimumDialogSize(0);
 popup.setBounds(initialDialogBounds(area,area,
  {std::clamp(area.w-12*uiScale,minimum.w,330*uiScale),std::clamp(area.h-12*uiScale,minimum.h,240*uiScale)},false,0));
 ui::Timer close(100,&popup);
 if(helpVerify_){
  close.Tick.connect([&]{close.stop();popup.closeWindow(nullptr);});
  close.start();
 }
 popup.openWindowInForeground();
 requestFocus();refresh();
}
void Editor::smokeHelp(){if(std::wstring(GetCommandLineW()).find(L"--component-library-only")!=std::wstring::npos){const auto priorMotion=ui_motion::level;struct RestoreMotion{ui_motion::Level value;~RestoreMotion(){ui_motion::configure(value);}}restoreMotion{priorMotion};ui_motion::configure(ui_motion::Level::Full);smoke_=true;const auto before=currentDocument().identity(),history=currentDocument().historyPosition(),revision=currentDocument().revision();const auto pixels=currentDocument().pixels();helpVerify_=true;try{auto item=menuItems_.at("openComponentLibrary");homeOpen_=true;documentOpen_=false;refresh();item->validateItem();if(!item->isEnabled()||!shortcutSupported("openComponentLibrary"))throw std::runtime_error("Component library actual home menu unavailable");
 auto fileImport=menuItems_.at("importSpriteSheet");fileImport->validateItem();for(const auto* id:{"importSpriteSheetDocument","importSpriteSheetSelection"}){auto source=menuItems_.at(id);source->validateItem();if(source->isEnabled())throw std::runtime_error("Home enabled document-only sprite sheet source");}if(!fileImport->isEnabled())throw std::runtime_error("Home disabled sprite sheet file source");bool chose=false;const auto choose=chooseSheetFile_;chooseSheetFile_=[&](OPENFILENAMEW*){chose=true;return false;};fileImport->Click();chooseSheetFile_=choose;if(!chose||!homeOpen_||documentOpen_||pending_!=Pending::None)throw std::runtime_error("Home file import cancellation changed session");
 item->Click();homeOpen_=false;documentOpen_=true;refresh();item->validateItem();if(!item->isEnabled())throw std::runtime_error("Component library actual document menu unavailable");}catch(...){helpVerify_=false;throw;}helpVerify_=false;if(currentDocument().identity()!=before||currentDocument().historyPosition()!=history||currentDocument().revision()!=revision||currentDocument().pixels()!=pixels)throw std::runtime_error("Component library changed artwork/history");return;}
 smoke_=true;pending_=Pending::None;documentOpen_=false;homeOpen_=true;refresh();
 if(menuCommands_.connected("userGuide")||!menuCommands_.connected("tips"))
  throw std::runtime_error("Help menu did not replace the old dialogs with Usage Tips");
 for(bool english:{false,true})if(readUsageTips(assets_/"home"/"software-tips.md",english).size()<2)
  throw std::runtime_error("Missing usage tips from shared document");
 const auto before=currentDocument().historyPosition();
 helpVerify_=true;menuCommands_.invoke("tips");helpVerify_=false;
 if(currentDocument().historyPosition()!=before)throw std::runtime_error("Usage Tips changed document history");
}
}
