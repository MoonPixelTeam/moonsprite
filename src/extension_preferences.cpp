#include "extension_preferences.h"
#include "modal_shade.h"
#include "native_preferences_language.h"
#include "ui_frame_capture.h"
#include "ui/display.h"
#include "ui/manager.h"
#include "ui/message.h"
#include "ui/resize_event.h"
#include "extension_runtime_directory.h"
#include "extension_form_window.h"
#include "extension_localization.h"
#include "lua_script_service.h"
#include <future>
#include <algorithm>
#include <chrono>
#include <fstream>
#include <stdexcept>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
namespace moon::editor {
namespace {
std::u32string errorText(const std::exception& error){try{return unicodeText(error.what());}catch(...){const auto bytes=error.what();int n=MultiByteToWideChar(CP_ACP,0,bytes,-1,nullptr,0);if(n<=0)return U"操作失败，无法读取系统错误说明。";std::wstring wide(n,L'\0');MultiByteToWideChar(CP_ACP,0,bytes,-1,wide.data(),n);wide.resize(n-1);return unicodeText(winrt::to_string(wide));}}
struct ExtensionRow {std::string id;std::u32string name,author,description,version;bool enabled=false,managed=false,local=false;std::optional<extension::RuntimeCandidate> source;};
constexpr const char* extensionLocales[]{"zh-CN","en-US","ja-JP","ko-KR","fr-FR","de-DE","es-ES","pt-BR","ru-RU"};
std::u32string extensionMessage(ui::Widget& owner,const std::u32string& key,const std::u32string& name={}){auto value=preferenceMessage(owner,key);auto at=value.find(U"{name}");if(at!=std::u32string::npos)value.replace(at,6,name);return value;}
ExtensionRow localizedRow(const ExtensionRow& row,int locale){if(!row.source)return row;auto result=row;const auto candidate=extension::localizedCandidate(*row.source,extensionLocales[std::clamp(locale,0,8)]);result.name=unicodeText(candidate.metadata.name);result.description=unicodeText(candidate.metadata.description);return result;}
struct PreferencesResult {std::optional<std::vector<ExtensionRow>> rows;std::u32string error;bool committed=false;};
// One process-owned worker serializes accepted disk work. UI futures never join;
// normal process shutdown drains accepted operations before joining the worker.
class PreferencesQueue {
 std::mutex mutex_;std::condition_variable ready_;std::deque<std::function<void()>> jobs_;bool stopping_=false;std::thread worker_;
public:
 PreferencesQueue():worker_([this]{for(;;){std::function<void()> job;{std::unique_lock<std::mutex> lock(mutex_);ready_.wait(lock,[this]{return stopping_||!jobs_.empty();});if(jobs_.empty())return;job=std::move(jobs_.front());jobs_.pop_front();}job();}}){}
 ~PreferencesQueue(){{std::lock_guard<std::mutex> lock(mutex_);stopping_=true;}ready_.notify_one();worker_.join();}
 std::future<PreferencesResult> submit(std::function<std::vector<ExtensionRow>()> listing,std::function<void()> operation){auto promise=std::make_shared<std::promise<PreferencesResult>>();auto future=promise->get_future();auto job=[promise,listing=std::move(listing),operation=std::move(operation)]{PreferencesResult result;try{winrt::init_apartment(winrt::apartment_type::multi_threaded);struct Apartment{~Apartment(){winrt::uninit_apartment();}} apartment;if(operation){operation();result.committed=true;}result.rows=listing();}catch(const winrt::hresult_error& e){result.error=unicodeText(winrt::to_string(e.message()));}catch(const std::exception& e){result.error=errorText(e);}catch(...){result.error=U"操作失败。";}promise->set_value(std::move(result));};{std::lock_guard<std::mutex> lock(mutex_);jobs_.push_back(std::move(job));}ready_.notify_one();return future;}
};
PreferencesQueue& preferencesQueue(){static PreferencesQueue queue;return queue;}
class DeleteExtensionDialog final:public PixelDialog {
 const PixelFont& font_;const Skin& skin_;std::vector<std::u32string> lines_;PixelButton *yes_,*no_,*close_;bool accepted_=false,scripts_=false;std::u32string title_;int cancelWidth_=70,acceptWidth_=70;
public:
 DeleteExtensionDialog(const PixelFont& f,const Skin& s,const Skin& icons,const ExtensionRow& row,ui::Widget& language,bool scripts=false):PixelDialog(s,"",ClickBehavior::DoNothingOnClick,EnterBehavior::DoNothingOnEnter),font_(f),skin_(s),scripts_(scripts){attachModalShade(*this);setAutoRemap(false);title_=extensionMessage(language,scripts?U"preferences.scripts.deleteTitle":U"preferences.extensions.uninstallTitle");std::u32string line;int width=0;for(auto c:(extensionMessage(language,scripts?U"preferences.scripts.deleteMessage":U"preferences.extensions.uninstallMessage",row.name)+(scripts?U"":U"\n"+unicodeText(row.id)))){int advance=f.measure(std::u32string(1,c));if(c==U'\n'||(!line.empty()&&width+advance>288)){lines_.push_back(line);line.clear();width=0;if(c==U'\n')continue;}line+=c;width+=advance;}lines_.push_back(line);no_=new PixelButton(f,s,preferenceMessage(language,U"common.cancel"),[this]{choose(false);});yes_=new PixelButton(f,s,preferenceMessage(language,scripts?U"common.delete":U"preferences.extensions.uninstall"),[this]{choose(true);});yes_->icon="delete";yes_->iconSkin=&icons;yes_->iconWithCaption=true;close_=new PixelButton(f,s,U"",[this]{choose(false);});close_->icon="close";close_->iconSkin=&icons;close_->skinStyle="icon_button";for(auto b:{no_,yes_,close_})addChild(b);cancelWidth_=std::max(70,f.measure(no_->caption)+16);acceptWidth_=std::max(70,f.measure(yes_->caption)+32);}
 void choose(bool yes){accepted_=yes;closeWindow(nullptr);}bool accepted()const{return accepted_;}
 gfx::Size minimumDialogSize(int)const override{return {std::max(300,cancelWidth_+acceptWidth_+18)*uiScale,(DialogLayout::bodyTop+int(lines_.size())*12+6+textControlHeight+6)*uiScale};}
 void onResize(ui::ResizeEvent& ev)override{setBoundsQuietly(ev.bounds());auto r=bounds();int y=r.y+DialogLayout::footer(r.h/uiScale)*uiScale;no_->setBounds({r.x2()-(cancelWidth_+acceptWidth_+12)*uiScale,y,cancelWidth_*uiScale,20*uiScale});yes_->setBounds({r.x2()-(acceptWidth_+6)*uiScale,y,acceptWidth_*uiScale,20*uiScale});layoutHeaderButton(close_);}
 void paintDialogContents(ui::PaintEvent& ev)override{auto& g=*ev.graphics();UiPaintScale scale(g);auto r=uiLogical(clientBounds());drawDialogTitle(font_,g,r,title_);int y=r.y+DialogLayout::bodyTop;for(auto& line:lines_){font_.draw(g,line,r.x+6,y,skin_["text"]);y+=12;}}
 bool onProcessMessage(ui::Message* msg)override{if(msg->type()==ui::kKeyDownMessage&&static_cast<ui::KeyMessage*>(msg)->scancode()==ui::kKeyEsc){choose(false);return true;}return PixelDialog::onProcessMessage(msg);}
};
std::vector<ExtensionRow> listExtensions(const std::filesystem::path& root){std::filesystem::create_directories(root);std::vector<ExtensionRow> rows;for(auto& original:extension::RuntimeDirectory::list(root)){const auto& c=original;rows.push_back({c.extension.id,unicodeText(c.metadata.name),unicodeText(c.metadata.author),unicodeText(c.metadata.description),unicodeText(c.metadata.version),c.enabled,false,false,c});}return rows;}
std::vector<ExtensionRow> listScripts(const std::filesystem::path& root){auto listing=script::Service(root).list();std::vector<ExtensionRow> rows;for(auto value:listing.GetNamedArray(L"scripts")){auto item=value.GetObject();ExtensionRow row;row.id=winrt::to_string(item.GetNamedString(L"id"));row.name=unicodeText(winrt::to_string(item.GetNamedString(L"name")));row.managed=item.HasKey(L"extensionId");if(item.HasKey(L"extensionName"))row.author=unicodeText(winrt::to_string(item.GetNamedString(L"extensionName")));rows.push_back(std::move(row));}return rows;}
}
struct ExtensionPreferences::Impl {
 ExtensionPreferences& owner;const PixelFont& font;const Skin& skin;const Skin& icons;std::filesystem::path root;
 std::function<void()> changed,installedChanged,add;std::function<void(const std::filesystem::path&)> openFolder;
 ui::Timer timer;std::future<PreferencesResult> task;std::function<std::vector<ExtensionRow>()> listing;std::function<void()> publishCommitted;
 std::vector<ExtensionRow> rows;struct EntryLayout{int top=0,index=-1;std::u32string group;extension::PixelChoiceButton* button=nullptr;};std::vector<EntryLayout> entries;
 PixelButton *addButton,*toggleButton,*deleteButton,*folderButton,*refreshButton;PixelScrollBar* scrollbar;
 gfx::Rect clip,listBounds,rowViewport;std::u32string feedback=U"preferences.extensions.loading";
 std::string selectedId;int selected=-1,scroll=0,total=0,locale=0,width=-1,toolbarRows=1;
 bool loading=false,confirmation=false,scripts=false,refreshPending=false;std::optional<std::string> removeId;
 DeleteExtensionDialog* prompt=nullptr;
 Impl(ExtensionPreferences& o,const PixelFont& f,const Skin& s,const Skin& i,std::filesystem::path r,std::function<void()> c,std::function<void()> updated,bool scriptMode):owner(o),font(f),skin(s),icons(i),root(std::move(r)),changed(std::move(c)),installedChanged(std::move(updated)),timer(30,&o),scripts(scriptMode){
  listing=[root=root,scripts=scripts]{if(scripts)return listScripts(root);auto values=listExtensions(root);for(auto row:listScripts(root.parent_path()))if(!row.managed){row.local=true;row.enabled=true;values.push_back(std::move(row));}return values;};
  addButton=new PixelButton(font,skin,U"",[this]{if(add)add();});
  toggleButton=new PixelButton(font,skin,U"",[this]{if(selected>=0)toggle(selected,!rows[selected].enabled);});
  deleteButton=new PixelButton(font,skin,U"",[this]{if(selected>=0)remove(selected);});
  folderButton=new PixelButton(font,skin,U"",[this]{if(openFolder){auto path=root;if(selected>=0)path=(rows[selected].local||scripts)?(scripts?root:root.parent_path())/"scripts":root/std::filesystem::u8path(rows[selected].id);openFolder(path);}});
  refreshButton=new PixelButton(font,skin,U"",[this]{owner.refresh();});
  for(auto button:{addButton,toggleButton,deleteButton,folderButton,refreshButton}){owner.addChild(button);button->centerCaption=true;}
  scrollbar=new PixelScrollBar(s,true);owner.addChild(scrollbar);scrollbar->wheelStep=40*uiScale;scrollbar->changed=[this](int value){scroll=value/uiScale;layout();owner.invalidate();};
  timer.Tick.connect([this]{poll();});controls();
 }
 void notify(){width=-1;layout();owner.invalidate();if(changed)changed();}
 void controls(){
  const bool ready=!loading&&!confirmation,has=selected>=0&&selected<int(rows.size());
  addButton->caption=preferenceMessage(owner,U"preferences.extensions.add");toggleButton->caption=preferenceMessage(owner,has&&rows[selected].enabled?U"preferences.extensions.disable":U"preferences.extensions.enable");
  deleteButton->caption=preferenceMessage(owner,has&&(scripts||rows[selected].local)?U"common.delete":U"preferences.extensions.uninstall");
  folderButton->caption=preferenceMessage(owner,U"preferences.extensions.openFolder");refreshButton->caption=preferenceMessage(owner,U"common.refresh");
  addButton->setEnabled(ready&&bool(add)&&!scripts);toggleButton->setEnabled(ready&&has&&!scripts&&!rows[selected].local);
  deleteButton->setEnabled(ready&&has&&(!scripts||!rows[selected].managed));folderButton->setEnabled(ready&&bool(openFolder));refreshButton->setEnabled(ready);
 }
 void launch(std::function<void()> operation={},bool mutate=false,std::function<void()> publish={}){
  if(loading)return;loading=true;timer.start();publishCommitted=std::move(publish);feedback=operation?U"native.extensions.saving":U"preferences.extensions.loading";controls();
  try{task=preferencesQueue().submit(listing,std::move(operation));}catch(const std::exception& e){loading=false;timer.stop();publishCommitted={};feedback=errorText(e);controls();}notify();
 }
 void select(int index){
  if(index<0||index>=int(rows.size()))return;
  selected=index;selectedId=rows[index].id;
  layout();
  for(const auto& row:entries)if(row.index==selected){
   const int page=listBounds.h/uiScale;
   if(row.top<scroll)scroll=row.top;
   else if(row.top+menuPopupRowHeight()>scroll+page)scroll=row.top+menuPopupRowHeight()-page;
   break;
  }
  layout();owner.invalidate();
 }
 void toggle(std::size_t index,bool enabled){if(loading||confirmation||index>=rows.size()||scripts||rows[index].local)return;auto id=rows[index].id;launch([root=root,id,enabled]{extension::RuntimeDirectory::setEnabled(root,id,enabled);},true,[this,id,enabled]{for(auto& row:rows)if(row.id==id)row.enabled=enabled;});}
 void remove(std::size_t index){if(loading||confirmation||index>=rows.size()||(scripts&&rows[index].managed))return;confirmation=true;removeId=rows[index].id;const auto row=rows[index];controls();
  DeleteExtensionDialog popup(font,skin,icons,localizedRow(row,locale),owner,scripts||row.local);popup.setDisplay(owner.display(),false);auto size=popup.minimumDialogSize(0);auto center=owner.window()->bounds().center();popup.setBounds({center.x-size.w/2,center.y-size.h/2,size.w,size.h});prompt=&popup;popup.openWindowInForeground();prompt=nullptr;confirm(popup.accepted());
 }
 void confirm(bool accept){if(!confirmation)return;auto id=*removeId;const bool local=scripts||std::any_of(rows.begin(),rows.end(),[&](const auto& row){return row.id==id&&row.local;});confirmation=false;removeId.reset();
  if(accept)launch([root=root,id,local,scripts=scripts]{if(local)script::Service(scripts?root:root.parent_path()).remove(id);else extension::RuntimeDirectory::uninstall(root,id);},true,[this,id]{rows.erase(std::remove_if(rows.begin(),rows.end(),[&](const auto& row){return row.id==id;}),rows.end());});
  else{controls();notify();if(refreshPending){refreshPending=false;launch();}}
 }
 void rebuild(){
  selected=-1;for(int i=0;i<int(rows.size());++i)if(rows[i].id==selectedId){selected=i;break;}if(selected<0)selectedId.clear();
  for(const auto& entry:entries)if(entry.button){owner.removeChild(entry.button);delete entry.button;}
  entries.clear();
  int y=0;
  for(int group=0;group<2;++group){
   bool heading=false;
   for(int i=0;i<int(rows.size());++i){
    const bool local=scripts||rows[i].local;
    if(int(local)!=group)continue;
    if(!heading){
     if(y)y+=UiSpacing::group;
     entries.push_back({y,-1,preferenceMessage(owner,local?U"app.menu.file.scripts":U"preferences.groups.extensions")});
     y+=16;heading=true;
    }
    const auto row=localizedRow(rows[i],locale);
    auto title=row.name;
    if(!row.version.empty())title+=U"  v"+row.version;
    auto state=local?std::u32string{}:preferenceMessage(owner,row.enabled?U"preferences.extensions.enabled":U"preferences.extensions.disabled");
    auto* button=new extension::PixelChoiceButton(font,skin,std::move(title),std::move(state),[this,i]{select(i);owner.requestFocus();});
    button->skinStyle="menu-row";
    button->setTransparent(false);
    button->setFocusStop(false);
    button->paletteViewport=[this]{return rowViewport;};
    owner.addChild(button);
    entries.push_back({y,i,{},button});
    y+=menuPopupRowHeight();
   }
  }
  total=std::max(y,20);controls();
 }
 void poll(){if(!task.valid()||task.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;timer.stop();auto result=task.get();loading=false;if(result.committed&&publishCommitted)publishCommitted();publishCommitted={};if(result.rows)rows=std::move(*result.rows);feedback=std::move(result.error);rebuild();if(result.committed&&installedChanged)installedChanged();notify();if(refreshPending){refreshPending=false;launch();}}
 int buttonWidth(PixelButton* button){return std::max(38,font.measure(button->caption)+12);}
 int toolbarHeight(int available){int sum=0;for(auto b:{addButton,refreshButton,toggleButton,deleteButton,folderButton})sum+=buttonWidth(b)+2;toolbarRows=sum-2>available?2:1;return toolbarRows*20+(toolbarRows-1)*2;}
 void layout(){
  controls();const auto r=owner.bounds();const int w=std::max(1,r.w/uiScale),toolbar=toolbarHeight(w);int bottom=r.y2()-toolbar*uiScale;
  int x=r.x,y=bottom;const int first=buttonWidth(addButton)+buttonWidth(refreshButton)+2;
  for(auto b:{addButton,refreshButton}){int bw=buttonWidth(b);b->setBounds({x,y,bw*uiScale,20*uiScale});x+=(bw+2)*uiScale;}
  const int right=buttonWidth(toggleButton)+buttonWidth(deleteButton)+buttonWidth(folderButton)+4;
  x=toolbarRows==1?std::max(x,r.x2()-right*uiScale):r.x;y=toolbarRows==1?bottom:bottom+22*uiScale;
  for(auto b:{toggleButton,deleteButton,folderButton}){int bw=buttonWidth(b);b->setBounds({x,y,bw*uiScale,20*uiScale});x+=(bw+2)*uiScale;}
  const int note=feedback.empty()&&selected<0?0:16;listBounds={r.x,r.y,r.w,std::max(1,bottom-r.y-(6+note)*uiScale)};
  scroll=std::clamp(scroll,0,std::max(0,total-listBounds.h/uiScale));
  const bool overflow=total*uiScale>listBounds.h;
  scrollbar->setDockBounds(PixelScrollBar::edgeBounds(listBounds,true));
  scrollbar->configure(total*uiScale,listBounds.h,scroll*uiScale);scrollbar->setVisible(overflow);scrollbar->setEnabled(true);
  auto rowArea=listBounds;
  if(overflow)rowArea.w=std::max(0,scrollbar->bounds().x-listBounds.x);
  rowViewport=rowArea.createIntersection(clip);
  for(auto& entry:entries)if(auto* button=entry.button){
   const gfx::Rect box(rowArea.x,listBounds.y+(entry.top-scroll)*uiScale,rowArea.w,menuPopupRowHeight()*uiScale);
   const bool active=entry.index==selected;
   if(button->active!=active){button->active=active;button->invalidate();}
   if(button->bounds()!=box)button->setBounds(box);
   button->setVisible(rowViewport.intersects(box));
  }
  for(auto b:{addButton,refreshButton,toggleButton,deleteButton,folderButton})b->paletteViewport=[this]{return clip;};
 }
};
ExtensionPreferences::ExtensionPreferences(const PixelFont& font,const Skin& skin,const Skin& icons,std::filesystem::path root,std::function<void()> changed,std::function<void()> updated,bool scripts):ui::Widget(ui::kGenericWidget),impl_(std::make_unique<Impl>(*this,font,skin,icons,std::move(root),std::move(changed),std::move(updated),scripts)){setTransparent(false);setFocusStop(true);configurePreferencesLanguage(*this,script::executableDirectory()/"assets",0);}
ExtensionPreferences::~ExtensionPreferences()=default;
int ExtensionPreferences::contentHeight(int width){return impl_->total+impl_->toolbarHeight(width)+8;}
void ExtensionPreferences::actions(std::function<void()> add,std::function<void(const std::filesystem::path&)> folder){impl_->add=std::move(add);impl_->openFolder=std::move(folder);impl_->controls();}
void ExtensionPreferences::viewport(gfx::Rect clip){impl_->clip=clip;impl_->layout();}
void ExtensionPreferences::translateViewport(gfx::Point movement){
 impl_->clip.offset(movement);
 impl_->listBounds.offset(movement);
 impl_->rowViewport.offset(movement);
}
void ExtensionPreferences::refresh(){if(impl_->loading||impl_->confirmation){impl_->refreshPending=true;return;}impl_->launch();}
void ExtensionPreferences::setLanguage(int locale){if(!configurePreferencesLanguage(*this,script::executableDirectory()/"assets",locale))return;impl_->locale=std::clamp(locale,0,8);impl_->rebuild();impl_->notify();}
bool ExtensionPreferences::busy()const{return impl_->loading||impl_->confirmation;}
bool ExtensionPreferences::onProcessMessage(ui::Message* msg){
 if(msg->type()==ui::kMouseWheelMessage){auto mouse=static_cast<ui::MouseMessage*>(msg);if(impl_->listBounds.contains(mouse->position())){impl_->scroll=std::clamp(impl_->scroll-mouse->wheelDelta().y*40,0,std::max(0,impl_->total-impl_->listBounds.h/uiScale));impl_->layout();invalidate();return true;}}
 if(msg->type()==ui::kKeyDownMessage){auto key=static_cast<ui::KeyMessage*>(msg)->scancode();if(key==ui::kKeyDown||key==ui::kKeyUp){impl_->select(std::clamp(impl_->selected+(key==ui::kKeyDown?1:-1),0,std::max(0,int(impl_->rows.size())-1)));return true;}}
 return ui::Widget::onProcessMessage(msg);
}
void ExtensionPreferences::onResize(ui::ResizeEvent& ev){setBoundsQuietly(ev.bounds());impl_->layout();}
void ExtensionPreferences::onPaint(ui::PaintEvent& ev){
 auto& g=*ev.graphics();auto viewportClip=impl_->clip;viewportClip.offset(-bounds().origin());PhysicalViewportClip outer(g,viewportClip);UiPaintScale scale(g);const auto r=uiLogical(clientBounds());g.fillRect(impl_->skin["background"],r);
 auto list=uiLogical(impl_->listBounds.offset(-bounds().origin()));
 g.saveClip();g.clipRect(list);
 for(const auto& entry:impl_->entries){
  const int y=list.y+entry.top-impl_->scroll;
  if(!entry.button&&y+16>list.y&&y<list.y2())
   impl_->font.draw(g,entry.group,list.x+3,y+2,impl_->skin["muted"]);
 }
 if(impl_->rows.empty())impl_->font.draw(g,preferenceMessage(*this,impl_->scripts?U"app.menu.file.noScripts":U"preferences.extensions.empty"),list.x+3,list.y+5,impl_->skin["muted"]);
 g.restoreClip();if(!impl_->feedback.empty()||impl_->selected>=0){auto text=preferenceMessage(*this,impl_->feedback);if(impl_->feedback.empty()){const auto row=localizedRow(impl_->rows[impl_->selected],impl_->locale);text=row.name;if(!row.author.empty())text+=U" · "+row.author;if(!row.description.empty())text+=U"："+row.description;}while(!text.empty()&&impl_->font.measure(text)>r.w)text.pop_back();impl_->font.draw(g,text,r.x,list.y2()+2,impl_->skin["muted"]);}
}
void checkExtensionPreferences(const PixelFont& font,const Skin& skin,const Skin& icons,ui::Display* display,gfx::Rect area,const std::filesystem::path& directory){
 auto root=directory/"extensions";std::filesystem::create_directories(root/"managed");std::filesystem::create_directories(directory/"scripts");std::ofstream(directory/"test-owned.marker")<<"extension list UI fixture";
 std::ofstream(root/"managed/manifest.json")<<R"({"schemaVersion":1,"id":"managed","name":"Managed extension","version":"1","author":"MoonSprite","entry":"main.lua"})";std::ofstream(root/"managed/main.lua")<<"return 1";std::ofstream(directory/"scripts/.moonsprite-script-examples.v1")<<"1";std::ofstream(directory/"scripts/local.lua")<<"return 2";extension::RuntimeDirectory::setEnabled(root,"managed",true);
 class Host final:public PixelDialog{public:Host(const Skin& s):PixelDialog(s,"",ClickBehavior::DoNothingOnClick,EnterBehavior::DoNothingOnEnter){setAutoRemap(false);}gfx::Size minimumDialogSize(int)const override{return {280*uiScale,180*uiScale};}void onResize(ui::ResizeEvent& event)override{setBoundsQuietly(event.bounds());for(auto child:children())if(auto panel=dynamic_cast<ExtensionPreferences*>(child)){const auto body=uiPhysical(DialogLayout::body(uiLogical(clientBounds()))).offset(bounds().origin());panel->setBounds(body);panel->viewport(body);}}void paintDialogContents(ui::PaintEvent&)override{}}host(skin);
 host.setDisplay(display,false);host.setBounds({area.x+30,area.y+30,380*uiScale,240*uiScale});
 int notifications=0;auto panel=new ExtensionPreferences(font,skin,icons,root,{},[&]{++notifications;});host.addChild(panel);panel->setBounds({host.bounds().x+6*uiScale,host.bounds().y+27*uiScale,368*uiScale,207*uiScale});panel->viewport(panel->bounds());panel->actions([]{},[](const auto&){});
 auto require=[](bool value,const char* text){if(!value)throw std::runtime_error(text);};int phase=0,ticks=0;bool accept=false;ui::Timer driver(30,&host),confirm(20,&host);confirm.Tick.connect([&]{if(auto prompt=panel->impl_->prompt)prompt->choose(accept);});confirm.start();
 driver.Tick.connect([&]{if(++ticks>1000)throw std::runtime_error("Extension list timeout");if(panel->busy())return;auto& state=*panel->impl_;
  if(phase==0){require(state.rows.size()==2,"Extensions and local scripts must share list");require(!state.toggleButton->isEnabled(),"No selection enabled action");auto row=std::find_if(state.entries.begin(),state.entries.end(),[](const auto& entry){return entry.index==0;});require(row!=state.entries.end()&&row->button->isVisible()&&row->button->skinStyle=="menu-row","Shared extension option missing");require(row->button->bounds().x==state.listBounds.x&&row->button->bounds().x2()==state.listBounds.x2(),"Extension option does not reach both inner edges");{auto surface=os::instance()->makeRgbaSurface(area.w,area.h);ui::Graphics g(surface);const auto clip=g.getClipBounds();ui::PaintEvent paint(row->button,&g);row->button->onPaint(paint);require(g.getClipBounds()==clip,"Extension choice leaked its text clip to sibling rows");auto titleInk=[&]{int count=0;for(int y=0;y<menuPopupRowHeight()*uiScale;++y)for(int x=0;x<std::min(surface->width()/2,180*uiScale);++x)count+=surface->getPixel(x,y)==skin["text"];return count;};const int beforeTitle=titleInk();writeSmokeFrame(surface.get(),directory/"row-before.bmp");const auto box=row->button->bounds(),view=row->button->paletteViewport();std::ofstream(directory/"row-debug.txt")<<"caption="<<utf8Text(row->button->caption)<<" enabled="<<row->button->isEnabled()<<" row="<<box.x<<","<<box.y<<","<<box.w<<","<<box.h<<" viewport="<<view.x<<","<<view.y<<","<<view.w<<","<<view.h<<" text="<<skin["text"]<<" matches="<<beforeTitle;require(beforeTitle>0,"Extension title not painted");surface->clear();auto label=row->button->caption;row->button->caption.clear();ui::ResizeEvent resize(row->button,row->button->bounds());row->button->onResize(resize);row->button->caption=label;row->button->onPaint(paint);require(g.getClipBounds()==clip,"Extension choice repaint leaked its text clip");require(titleInk()==beforeTitle,"Extension title vanished during transient caption relayout");}row->button->Click();require(row->button->active&&state.toggleButton->isEnabled()&&state.deleteButton->isEnabled(),"Selected extension actions missing");require(state.listBounds.y2()<state.toggleButton->bounds().y,"Bottom actions overlap list");ui::Manager::getDefault()->flushRedraw();ui::Manager::getDefault()->dispatchMessages();ui::Manager::getDefault()->flipAllDisplays();writeSmokeFrame(host.display()->nativeSurface().get(),directory/"list.bmp");++phase;state.toggleButton->Click();return;}
  if(phase==1){require(!state.rows[0].enabled&&state.selectedId=="managed","Disable/preserve selection failed");require(state.toggleButton->caption==preferenceMessage(*panel,U"preferences.extensions.enable"),"Enable label failed");++phase;state.toggleButton->Click();return;}
  if(phase==2){require(state.rows[0].enabled&&notifications==2,"Enable persistence failed");++phase;accept=false;driver.stop();state.deleteButton->Click();driver.start();return;}
  if(phase==3){require(std::filesystem::exists(root/"managed"),"Cancel uninstalled extension");for(int i=0;i<int(state.rows.size());++i)if(state.rows[i].local)state.select(i);require(!state.toggleButton->isEnabled()&&state.deleteButton->isEnabled(),"Local script actions incorrect");++phase;accept=true;driver.stop();state.deleteButton->Click();driver.start();return;}
  if(phase==4){require(!std::filesystem::exists(directory/"scripts/local.lua")&&state.rows.size()==1,"Local script deletion failed");state.select(0);++phase;accept=true;driver.stop();state.deleteButton->Click();driver.start();return;}
  if(phase==5){require(state.rows.empty()&&!state.deleteButton->isEnabled(),"Uninstall selection not cleared");++phase;host.closeWindow(nullptr);}
 });panel->refresh();driver.start();host.openWindowInForeground();driver.stop();confirm.stop();require(phase==6,"Extension list checks incomplete");
 std::filesystem::create_directories(root/"managed");std::ofstream(root/"managed/manifest.json")<<R"({"schemaVersion":1,"id":"managed","name":"Managed extension","version":"1","entry":"main.lua"})";std::ofstream(root/"managed/main.lua")<<"return 1";extension::RuntimeDirectory::setEnabled(root,"managed",true);
 int committed=0;auto boundary=std::make_unique<ExtensionPreferences>(font,skin,icons,root,[]{},[&]{++committed;});auto& state=*boundary->impl_;state.rows=listExtensions(root);state.rebuild();state.listing=[]()->std::vector<ExtensionRow>{throw std::runtime_error("injected listing failure");};
 auto finish=[&]{if(state.task.wait_for(std::chrono::seconds(5))!=std::future_status::ready)throw std::runtime_error("Worker timeout");state.poll();};
 state.toggle(0,false);finish();require(committed==1&&!state.rows[0].enabled&&!state.feedback.empty()&&!extension::RuntimeDirectory::inspect(root,"managed",false).enabled,"Committed state lost after list failure");
 state.removeId="managed";state.confirmation=true;state.confirm(true);finish();require(committed==2&&state.rows.empty()&&!std::filesystem::exists(root/"managed"),"Committed deletion lost after list failure");
 auto release=std::make_shared<std::promise<void>>();auto gate=release->get_future().share();auto entered=std::make_shared<std::promise<void>>();auto started=entered->get_future();auto completed=std::make_shared<std::promise<void>>();auto done=completed->get_future();
 state.launch([gate,entered,completed]{entered->set_value();gate.wait();completed->set_value();},true);require(started.wait_for(std::chrono::seconds(5))==std::future_status::ready,"Held worker did not start");auto begin=std::chrono::steady_clock::now();boundary.reset();const bool quick=std::chrono::steady_clock::now()-begin<std::chrono::milliseconds(250);release->set_value();require(quick&&done.wait_for(std::chrono::seconds(5))==std::future_status::ready,"Destroyed panel waited for worker");

}
}
