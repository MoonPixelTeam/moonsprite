#include "editor.h"
#include "background_preset_load.h"
#include "background_preset_grid.h"
#include "preview_task.h"
#include "ui_frame_capture.h"
#include "background_layer.h"
#include "image_decode.h"
#include <shellapi.h>
namespace moon::editor {
class BackgroundDialog final:public PixelDialog {
 const PixelFont& font_;const Skin& skin_;const Skin& icons_;std::filesystem::path directory_;
 BackgroundPresetGrid* choices_;PixelEntry* path_;PixelButton *create_,*cancel_,*close_,*folder_,*refresh_;ui::TooltipManager pathTips_;
 std::vector<std::filesystem::path> files_;std::vector<timeline::Surface> tiles_;std::u32string error_;int selected_=0;
 std::function<void(const timeline::Surface&,bool)> commit_;
 workspace::PreviewTask<BackgroundPresetLoad> loadWork_;ui::Timer loadTimer_;bool loading_=false;
 std::u32string stateText()const{return error_;}
 int stateHeight(int width)const{if(error_.empty())return 0;return int(preferenceLines(font_,stateText(),std::max(100,width-12)).size())*12;}
 void loadTick(){
  if(choices_->interacting())return; // Keep a pressed card alive until release.
  const auto directory=directory_;
  auto result=loadWork_.poll(1,[directory]()->std::optional<BackgroundPresetLoad>{return BackgroundPresetLoad{directory};},runBackgroundPresetLoad,workspace::PreviewClock::now());
  if(!result)return;
  loading_=false;loadTimer_.stop();refresh_->setEnabled(true);
  const auto previous=selected_>0&&selected_<=int(files_.size())?files_[selected_-1]:std::filesystem::path{};
  files_.clear();tiles_.clear();std::vector<std::string> ids{"moonsprite:solid"};std::vector<std::u32string> names{text(U"layers.backgroundPattern.solid")};
  if(!result->error.empty()||!result->task||result->cancelled)error_=text(U"layers.backgroundPresetReadError");
  else{
   for(auto& loaded:result->task->presets){ids.push_back(loaded.preset.id);names.push_back(label(loaded.preset));files_.push_back(std::filesystem::u8path(loaded.preset.filePath));tiles_.push_back(std::move(loaded.tile));}
   if(result->task->failed){error_=text(U"layers.backgroundPresetSomeFailed");const auto marker=error_.find(U"{count}");if(marker!=std::u32string::npos)error_.replace(marker,7,unicodeText(std::to_string(result->task->failed)));}
  }
  selected_=0;for(std::size_t i=0;i<files_.size();++i)if(files_[i]==previous)selected_=int(i)+1;
  auto displayTiles=tiles_;displayTiles.insert(displayTiles.begin(),solidPreview());choices_->setItems(std::move(ids),std::move(names),displayTiles,selected_);choices_->state(files_.empty()?text(U"layers.backgroundPresetEmpty"):U"");if(!bounds().isEmpty()){ui::ResizeEvent event(this,bounds());onResize(event);}invalidate();
 }
 std::u32string text(const char32_t* key)const{return preferenceMessage(const_cast<BackgroundDialog&>(*this),key);}
 std::u32string label(const StoredBackgroundPreset& preset)const{
  auto id=preset.id;for(auto& c:id)if(c>='A'&&c<='Z')c+=32;
  const std::pair<const char*,const char32_t*> keys[]={{"grid.png",U"layers.backgroundPattern.grid"},{"stripes.png",U"layers.backgroundPattern.stripes"},{"diamond.png",U"layers.backgroundPattern.diamond"},{"diamond-nested.png",U"layers.backgroundPattern.diamond-nested"},{"circles.png",U"layers.backgroundPattern.circles"}};
  for(const auto& [name,key]:keys)if(id==name)return text(key);return unicodeText(preset.name);
 }

 void load(){
  // Legacy keeps the last successful choices usable while refreshing. Only
  // the current generation may publish; closing cancels without joining I/O.
  error_.clear();loading_=true;refresh_->setEnabled(false);choices_->state(files_.empty()?text(U"layers.backgroundPresetLoading"):U"");
  loadWork_.request(1,workspace::PreviewIntent::Preview,workspace::PreviewClock::now());
  loadTimer_.start();loadTick();invalidate();
 }
public:
 BackgroundDialog(const PixelFont& f,const Skin& s,const Skin& icons,std::filesystem::path directory,std::function<void(const timeline::Surface&,bool)> commit,std::shared_ptr<PreferencesLanguage> language)
 :PixelDialog(s,"",ui::PopupWindow::ClickBehavior::DoNothingOnClick),font_(f),skin_(s),icons_(icons),directory_(std::move(directory)),commit_(std::move(commit)),loadTimer_(16,this){
  if(language)setProperty(language);setProperty(std::make_shared<ui::Property>("moonsprite.dialog.repaint-on-move"));setAutoRemap(false);setWantFocus(true);choices_=new BackgroundPresetGrid(f,s);addChild(choices_);choices_->changed=[this](int i){selected_=i;invalidate();};choices_->setItems({"moonsprite:solid"},{text(U"layers.backgroundPattern.solid")},{solidPreview()},0);
  path_=new PixelEntry(f,s);path_->setReadOnly(true);path_->setText(directory_.u8string());path_->setFocusStop(false);addChild(path_);pathTips_.addTooltipFor(path_,directory_.u8string());loadTimer_.Tick.connect([this]{loadTick();});
  create_=new PixelButton(f,s,text(U"layers.createBackground"),[this]{try{if(selected_==0){timeline::Surface solid;solid.width=solid.height=1;solid.pixels={backgroundPatternColor("solid",0,0)};commit_(solid,true);}else commit_(tiles_.at(selected_-1),false);closeWindow(nullptr);}catch(const std::exception& e){error_=unicodeText(e.what());invalidate();}});
  create_->icon="image";create_->iconSkin=&icons_;create_->iconWithCaption=true;
  cancel_=new PixelButton(f,s,text(U"common.cancel"),[this]{closeWindow(nullptr);});close_=new PixelButton(f,s,U"",[this]{closeWindow(nullptr);});close_->icon="close";close_->iconSkin=&icons_;close_->skinStyle="icon_button";
  folder_=new PixelButton(f,s,text(U"layers.openBackgroundPresetFolder"),[this]{try{std::filesystem::create_directories(directory_);const auto result=reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr,L"open",directory_.c_str(),nullptr,nullptr,SW_SHOWNORMAL));if(result<=32)throw std::runtime_error("Cannot open background preset folder");}catch(const std::exception&){error_=text(U"layers.backgroundPresetOpenError");invalidate();}});folder_->icon="folderOpen";folder_->iconSkin=&icons_;folder_->caption=U"";folder_->skinStyle="icon_button";pathTips_.addTooltipFor(folder_,utf8Text(text(U"layers.openBackgroundPresetFolder")));
  refresh_=new PixelButton(f,s,text(U"palette.refresh"),[this]{load();});refresh_->icon="refresh";refresh_->iconSkin=&icons_;refresh_->caption=U"";refresh_->skinStyle="icon_button";pathTips_.addTooltipFor(refresh_,utf8Text(text(U"palette.refresh")));for(auto b:{create_,cancel_,close_,folder_,refresh_})addChild(b);load();
 }
 ~BackgroundDialog(){loadTimer_.stop();loadWork_.cancel();}
 gfx::Size minimumDialogSize(int requestedWidth)const override{
  const int width=std::max({230,font_.measure(text(U"layers.newBackground"))+36,font_.measure(create_->caption)+font_.measure(cancel_->caption)+58});
  const int actual=std::max(width,requestedWidth/uiScale),gridWidth=actual-26,columns=std::max(1,(gridWidth+6)/62),cell=std::min(64,(gridWidth-(columns-1)*6)/columns);
  return {width*uiScale,(DialogLayout::bodyTop+20+6+cell+24+stateHeight(actual)+32)*uiScale};
 }
 void onResize(ui::ResizeEvent& ev)override{
  setBoundsQuietly(ev.bounds());const auto r=bounds();const int y=DialogLayout::bodyTop;
  const int pathWidth=r.w/uiScale-12-44;
  path_->setBounds({r.x+6*uiScale,r.y+y*uiScale,pathWidth*uiScale,20*uiScale});
  auto pathLabel=unicodeText(directory_.u8string());if(font_.measure(pathLabel)>pathWidth-6){while(!pathLabel.empty()&&font_.measure(pathLabel+U"…")>pathWidth-6)pathLabel.pop_back();pathLabel+=U"…";}path_->setText(utf8Text(pathLabel));
  folder_->setBounds({r.x2()-48*uiScale,r.y+y*uiScale,20*uiScale,20*uiScale});refresh_->setBounds({r.x2()-26*uiScale,r.y+y*uiScale,20*uiScale,20*uiScale});
  const int top=y+26,bottom=r.h/uiScale-32-stateHeight(r.w/uiScale);choices_->setBounds({r.x+6*uiScale,r.y+top*uiScale,r.w-12*uiScale,std::max(1,bottom-top)*uiScale});
  const int createWidth=font_.measure(create_->caption)+28,cancelWidth=font_.measure(cancel_->caption)+16;
  create_->setBounds({r.x2()-(createWidth+6)*uiScale,r.y+DialogLayout::footer(r.h/uiScale)*uiScale,createWidth*uiScale,20*uiScale});cancel_->setBounds({create_->bounds().x-(cancelWidth+2)*uiScale,r.y+DialogLayout::footer(r.h/uiScale)*uiScale,cancelWidth*uiScale,20*uiScale});layoutHeaderButton(close_);
 }
 void paintDialogContents(ui::PaintEvent& ev)override{
  auto& g=*ev.graphics();UiPaintScale scale(g);const auto r=uiLogical(clientBounds());drawDialogTitle(font_,g,r,text(U"layers.newBackground"));
  if(!error_.empty()){int ey=r.y2()-32-int(preferenceLines(font_,error_,r.w-12).size())*12;for(const auto& line:preferenceLines(font_,error_,r.w-12)){font_.draw(g,line,r.x+6,ey,skin_["text"]);ey+=12;}}
 }

 static const timeline::Surface& solidPreview(){static const timeline::Surface tile{1,1,0,0,{},{},{backgroundPatternColor("solid",0,0)}};return tile;}
 bool onProcessMessage(ui::Message* msg)override{if(processDialogGeometry(msg))return true;if(msg->type()==ui::kKeyDownMessage&&static_cast<ui::KeyMessage*>(msg)->scancode()==ui::kKeyEsc){closeWindow(nullptr);return true;}return PixelPopupWindow::onProcessMessage(msg);}
 void smokeCreate(){const auto old=bounds();const auto delta=gfx::Point(13,-9);setBounds(gfx::Rect(old).offset(delta));for(auto child:choices_->children())if(auto card=dynamic_cast<BackgroundPresetCard*>(child)){if(!card->bounds().contains(card->frame().center())||(choices_->bounds().contains(card->frame().center())&&!card->activationContains(card->frame().center())))throw std::runtime_error("Moved background card frame/hit mismatch");}setBounds(old);create_->Click();}
};
void Editor::showBackgroundLayer(bool verify){
 constexpr auto openFlag="moonsprite.background-dialog-open";
 if(!documentOpen_||homeOpen_||pending_!=Pending::None||getProperty(openFlag))return;
 setProperty(std::make_shared<ui::Property>(openFlag));
 struct ClearOpenFlag {
  Editor& owner;
  const char* name;
  ~ClearOpenFlag(){owner.removeProperty(name);}
 } clear{*this,openFlag};
 configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));
 const auto identity=currentDocument().identity();
 const auto directory=smoke_?assets_.parent_path()/"background-dialog-smoke-owned":backgroundPresetDirectory();
 BackgroundDialog popup(font_,skin_,toolIcons_,directory,[this,identity](const auto& tile,bool solid){
  if(currentDocument().identity()!=identity||currentDocument().active())
    throw std::runtime_error("Finish the current canvas gesture first");
  currentDocument().createBackgroundLayer(tile,solid);
 },preferencesLanguage(*this));
 popup.setDisplay(display(),false);
 const auto area=bounds();
 const auto minimum=popup.minimumDialogSize(area.w);
 const int w=std::max(minimum.w,std::min(area.w-12*uiScale,320*uiScale));
 const int h=popup.minimumDialogSize(w).h;
 popup.setBounds({area.center().x-w/2,area.center().y-h/2,w,h});
 ui::Timer lifetime(80,&popup),capture(120,&popup);
 lifetime.Tick.connect([&]{
  if(!documentOpen_||homeOpen_||currentDocument().identity()!=identity||pending_!=Pending::None||
     !window()||!window()->isVisible())popup.closeWindow(nullptr);
 });
 if(verify){
  capture.Tick.connect([&]{
   capture.stop();
   if(!manager()->isWidgetClickable(this))throw std::runtime_error("Background dialog blocks the canvas");
   writeSmokeFrame(popup.display()->nativeSurface().get(),assets_.parent_path()/"background-dialog-smoke.bmp");
   popup.smokeCreate();
  });
  capture.start();
 }
 // The nested loop manages the local popup lifetime without marking it foreground.
 popup.openWindow();
 lifetime.start();
 manager()->_runModalWindow(&popup);
 requestFocus();refresh();
}

void Editor::smokeBackgroundLayers(){smoke_=true;homeOpen_=false;documentOpen_=true;pending_=Pending::None;replaceDocumentForSmoke(Document(8,6));refresh();const auto active=currentDocument().layer().id;const auto history=currentDocument().historySize();showBackgroundLayer(true);if(currentDocument().timeline().state().layers.size()!=2||currentDocument().layer().id!=active||currentDocument().historySize()!=history+1||!currentDocument().timeline().state().layers.back().background)throw std::runtime_error("Background dialog creation changed editing focus or history");const auto background=currentDocument().timeline().state().layers.back().id;if(!menuCommands_.connected("convertLayerToBackground")||!menuCommands_.connected("convertLayerToRaster"))throw std::runtime_error("Background commands missing");currentDocument().selectLayer(background);menuCommands_.invoke("convertLayerToRaster");if(currentDocument().layer().background)throw std::runtime_error("Actual convert-to-raster command");menuCommands_.invoke("convertLayerToBackground");if(!currentDocument().layer().background)throw std::runtime_error("Actual convert-to-background command");replaceDocumentForSmoke(Document());refresh();}
}

namespace moon::editor {
void Editor::smokeLinkedLayers(){smoke_=true;homeOpen_=false;documentOpen_=true;pending_=Pending::None;replaceDocumentForSmoke(Document(6,1));currentDocument().beginStroke({0,0},0xff123456);currentDocument().commitStroke();const auto source=currentDocument().layer().id;refresh();const auto history=currentDocument().historyPosition();if(!menuCommands_.enabled("createLinkedLayer")||!menuCommands_.invoke("createLinkedLayer"))throw std::runtime_error("Actual linked-layer menu unavailable");const auto copy=currentDocument().layer().id;const auto frame=currentDocument().frame().id;auto surface=[&](const std::string& layer){return currentDocument().timeline().resolveSurface(currentDocument().timeline().findCel(layer,frame)->id).surface;};if(copy==source||currentDocument().historyPosition()!=history+1||surface(copy)->pixels.identity()!=surface(source)->pixels.identity())throw std::runtime_error("Actual linked layer creation");currentDocument().beginStroke({0,0},0xffabcdef);if(surface(source)->pixels[0]!=0xffabcdef)throw std::runtime_error("Linked live paint preview");currentDocument().cancelStroke();if(surface(source)->pixels[0]!=0xff123456)throw std::runtime_error("Linked paint cancel");if(!menuCommands_.enabled("convertLayerToRaster")||!menuCommands_.invoke("convertLayerToRaster")||!currentDocument().layer().linkedContentId.empty()||surface(copy)->pixels.identity()==surface(source)->pixels.identity())throw std::runtime_error("Actual linked layer raster conversion");currentDocument().undo();if(currentDocument().layer().linkedContentId.empty()||surface(copy)->pixels.identity()!=surface(source)->pixels.identity())throw std::runtime_error("Linked conversion undo");currentDocument().redo();if(!currentDocument().layer().linkedContentId.empty())throw std::runtime_error("Linked conversion redo");replaceDocumentForSmoke(Document());refresh();}
}
