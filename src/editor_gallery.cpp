#include "editor.h"
#include "recent_projects_pane.h"
#include "project_file.h"
#include "ui_frame_capture.h"
#include "brush_library_delete_dialog.h"
namespace moon::editor {
std::filesystem::path Editor::galleryDirectory()const{if(!recentSettingsOverride_.empty())return recentSettingsOverride_/"gallery";wchar_t path[32768]{};const auto n=GetModuleFileNameW(nullptr,path,32768);if(!n||n==32768)throw std::runtime_error("Cannot locate MoonSprite gallery");return std::filesystem::path(path).parent_path()/"gallery";}
std::filesystem::path Editor::galleryMarker()const{return (recentSettingsOverride_.empty()?homeRecentPath().parent_path():recentSettingsOverride_)/"builtin-example-installed.v1";}
void Editor::saveGalleryPins(){const auto text=gallery::encodePins(galleryPins_);const auto file=(recentSettingsOverride_.empty()?homeRecentPath().parent_path():recentSettingsOverride_)/"moonsprite.gallery-pins.v1";writeExportBytesAtomic(file,{text.begin(),text.end()});}
void Editor::loadGallery(){
 galleryProjects_.clear();galleryError_.clear();galleryLoading_=true;
 if(smoke_&&recentSettingsOverride_.empty()){galleryLoading_=false;return;}
 try{const auto directory=galleryDirectory(),marker=galleryMarker(),resource=assets_/"home"/gallery::exampleName,pinsFile=marker.parent_path()/"moonsprite.gallery-pins.v1";
 galleryPins_.clear();try{galleryPins_=gallery::decodePins(gallery::read(pinsFile));}catch(...){}const auto pins=galleryPins_;
 galleryGeneration_=galleryQueue_.request([directory,marker,resource,pins](const std::function<bool()>& canceled){if(canceled())return std::vector<recent::Project>{};try{gallery::ensureExample(directory,marker,resource,writeExportBytesAtomic);}catch(...){}if(canceled())return std::vector<recent::Project>{};std::filesystem::create_directories(directory);return gallery::list(directory,pins,canceled);});
 }catch(const std::exception& e){galleryLoading_=false;galleryError_=e.what();}
}
void Editor::galleryTick(){auto result=galleryQueue_.take();if(!result||result->generation!=galleryGeneration_)return;galleryLoading_=false;galleryError_=std::move(result->error);galleryProjects_=std::move(result->projects);const auto example=galleryDirectory()/gallery::exampleName;if(std::any_of(galleryProjects_.begin(),galleryProjects_.end(),[&](const auto& p){return p.path==example.u8string();})&&std::none_of(homeRecent_.begin(),homeRecent_.end(),[&](const auto& p){return p.path==example.u8string();})){recent::record(homeRecent_,example.u8string(),recent::now());recent::togglePin(homeRecent_,example.u8string());saveRecentProjects();updateRecentMenu();}if(homeSection_==1&&!galleryError_.empty())status_=U"画廊读取失败："+unicodeText(galleryError_);if(homeOpen_){if(homeSection_==0)loadHomeSection();refresh();}}
void Editor::toggleGalleryPin(const std::string& path){try{auto next=galleryPins_;auto it=std::find(next.begin(),next.end(),path);if(it==next.end())next.push_back(path);else next.erase(it);auto previous=std::move(galleryPins_);galleryPins_=std::move(next);try{saveGalleryPins();}catch(...){galleryPins_=std::move(previous);throw;}for(auto& p:galleryProjects_)p.pinned=std::find(galleryPins_.begin(),galleryPins_.end(),p.path)!=galleryPins_.end();gallery::sort(galleryProjects_);for(auto& p:folderProjects_)p.pinned=std::find(galleryPins_.begin(),galleryPins_.end(),p.path)!=galleryPins_.end();gallery::sort(folderProjects_,true);}catch(const std::exception& e){status_=unicodeText(e.what());}refresh();}
void Editor::openGalleryFolder(){try{auto directory=galleryDirectory();std::filesystem::create_directories(directory);projectFolderLauncher_(directory);}catch(const std::exception& e){status_=unicodeText(e.what());}invalidate();}
void Editor::deleteGalleryProject(const std::string& path,int verify){
 if(pending_!=Pending::None||homeSection_!=1)return;try{const auto file=std::filesystem::u8path(path);if(std::none_of(galleryProjects_.begin(),galleryProjects_.end(),[&](const auto& p){return p.path==path;}))throw std::runtime_error("Gallery project is no longer listed");if(file.parent_path()!=galleryDirectory())throw std::runtime_error("Project is outside gallery");
 configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));const auto language=preferencesLanguage(*this);auto message=[&](const char* key){return preferenceMessage(*this,unicodeText(key));};
 ConfirmationDialog popup(font_,skin_,toolIcons_,message("home.deleteProject"),confirmationName(message("home.deleteConfirm"),file.stem().u32string()),message("home.deleteDetail"),message("home.deleteProject"),language);popup.setDisplay(display(),false);const auto size=popup.minimumDialogSize(340*uiScale);popup.setBounds({bounds().center().x-size.w/2,bounds().center().y-size.h/2,size.w,size.h});ui::Timer timer(30,&popup);if(verify){timer.Tick.connect([&]{timer.stop();if(verify==1)writeSmokeFrame(popup.display()->nativeSurface().get(),recentSettingsOverride_/"gallery-delete-confirm.bmp");popup.smoke(verify-1);});timer.start();}popup.openWindowInForeground();if(!popup.accepted())return;
 galleryQueue_.cancel();galleryLoading_=false;gallery::remove(galleryDirectory(),file.filename().u8string(),galleryMarker(),writeExportBytesAtomic);
 galleryPins_.erase(std::remove(galleryPins_.begin(),galleryPins_.end(),path),galleryPins_.end());try{saveGalleryPins();}catch(const std::exception& e){status_=unicodeText(e.what());}
 recent::remove(homeRecent_,path);recentErrors_.erase(path);saveRecentProjects();updateRecentMenu();galleryProjects_.erase(std::remove_if(galleryProjects_.begin(),galleryProjects_.end(),[&](const auto& p){return p.path==path;}),galleryProjects_.end());status_=confirmationName(preferenceMessage(*this,U"home.deletedMessage"),file.stem().u32string());
 }catch(const std::exception& e){configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));status_=preferenceMessage(*this,U"home.deleteFailed")+U" "+unicodeText(e.what());}requestFocus();refresh();
}
void Editor::smokeGallery(){
 if(std::getenv("MOONSPRITE_SCROLL_PERFORMANCE")){
  smoke_=true;homeOpen_=true;documentOpen_=false;pending_=Pending::None;homeSection_=0;homeSectionId_="recent";ui_motion::configure(ui_motion::Level::Off);
  setBounds({0,0,1280,960});refresh();
  std::vector<recent::Project> items;for(int i=0;i<10000;++i)items.push_back({"scroll-fixture-"+std::to_string(i)+".moonsprite",i,false});
  recentPane_->setRecovery(false);recentPane_->setGallery(true);recentPane_->setDensity(1);recentPane_->setProjects(items,{},false);recentPane_->setActive(true);
  auto* bar=recentPane_->smokeScrollBar();
  std::filesystem::create_directories("build/test-tmp");std::ofstream report("build/test-tmp/scroll-performance.txt");
  auto drain=[&]{manager()->dispatchMessages();manager()->flushRedraw();manager()->dispatchMessages();};drain();
  auto frame=[&]{auto* surface=display()->nativeWindow()->surface();os::SurfaceLock lock(surface);std::vector<gfx::Color> pixels;auto area=recentPane_->bounds();for(int y=area.y;y<area.y2();++y)for(int x=area.x;x<area.x2();++x)pixels.push_back(surface->getPixel(x,y));return pixels;};
  for(int density:{0,1,2}){
   recentPane_->setDensity(density);recentPane_->smokeScrollTo(0);drain();std::vector<double> times;
   for(int i=0;i<24;++i){const auto start=std::chrono::steady_clock::now();for(int n=0;n<8;++n){auto* event=new ui::MouseMessage(ui::kMouseWheelMessage,os::PointerType::Mouse,ui::kButtonNone,ui::kKeyNoneModifier,bar->bounds().center(),gfx::Point(0,1));event->setDisplay(display());event->setRecipient(bar);manager()->enqueueMessage(event);}drain();times.push_back(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());
    const auto before=frame();recentPane_->invalidate();drain();if(before!=frame())throw std::runtime_error("Scrolled project cards differ from full redraw");
   }
   std::sort(times.begin(),times.end());report<<"density="<<density<<" batch8_median_ms="<<times[12]<<" max_ms="<<times.back()<<" controls="<<recentPane_->controlRows()<<std::endl;
   if(recentPane_->controlRows()>128||recentPane_->smokeScroll()<=0)throw std::runtime_error("Project scroll failed to advance or virtualize");
  }
  const auto original=bar->changed;int updates=0;bar->changed=[&](int value){++updates;if(original)original(value);};
  auto pointer=[&](ui::MessageType type,gfx::Point point){auto* event=new ui::MouseMessage(type,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,point);event->setDisplay(display());event->setRecipient(bar);manager()->enqueueMessage(event);};
  const auto thumb=bar->thumbBounds().center();pointer(ui::kMouseDownMessage,thumb);drain();updates=0;
  for(int i=1;i<=32;++i)pointer(ui::kMouseMoveMessage,thumb+gfx::Point(0,i));
  pointer(ui::kSetCursorMessage,thumb+gfx::Point(0,32));drain();
  if(!std::getenv("MOONSPRITE_SCROLL_EAGER_REFERENCE")&&updates!=1)throw std::runtime_error("Scrollbar drag did not coalesce to one content update");
  const int endpoint=recentPane_->smokeScroll();pointer(ui::kMouseUpMessage,thumb+gfx::Point(0,32));drain();
  if(recentPane_->smokeScroll()!=endpoint||bar->hasCapture())throw std::runtime_error("Scrollbar release lost endpoint/capture");
  bar->changed=original;
  recentPane_->setActive(false);report<<"scroll_pixels_and_virtualization=pass\n";return;
 }

 smoke_=true;pending_=Pending::None;documentOpen_=false;homeOpen_=true;homeSection_=1;homeSectionId_="gallery";
 recentSettingsOverride_=assets_.parent_path()/("gallery-ui-test-owned-"+std::to_string(recent::now()));std::filesystem::create_directories(galleryDirectory());std::ofstream(recentSettingsOverride_/"test-owned.marker")<<"Gallery UI test only";
 auto check=[](bool v,const char* why){if(!v)throw std::runtime_error(why);};auto wait=[&]{const auto deadline=GetTickCount64()+10000;while(galleryLoading_&&GetTickCount64()<deadline){galleryTick();Sleep(5);}check(!galleryLoading_&&galleryError_.empty(),"Background gallery list completion");refresh();};
 Document a(2,2),b(3,1);a.beginStroke({0,0},0xff112233);a.commitStroke();const auto first=galleryDirectory()/L"测试一.moonsprite",second=galleryDirectory()/"second.moonsprite";project::saveDocumentAtomic(a,first);project::saveDocumentAtomic(b,second);std::ofstream(galleryDirectory()/"ignored.png")<<"not a gallery project";std::filesystem::create_directories(galleryDirectory()/"nested");project::saveDocumentAtomic(a,galleryDirectory()/"nested/ignored.moonsprite");
 loadHomeSection();wait();check(galleryProjects_.size()==3&&recentPane_->count()==3&&homeTabs_[1]->isEnabled(),"Gallery enabled with seeded example and immediate projects only");check(std::any_of(homeRecent_.begin(),homeRecent_.end(),[&](const auto& p){return p.path==(galleryDirectory()/gallery::exampleName).u8string()&&p.pinned;}),"Legacy first-install recent example pin");
 auto index=[&](const std::filesystem::path& path){for(std::size_t i=0;i<galleryProjects_.size();++i)if(galleryProjects_[i].path==path.u8string())return i;throw std::runtime_error("Gallery record missing");};
 auto deadline=GetTickCount64()+8000;while(!recentPane_->smokePreview(index(first))&&GetTickCount64()<deadline)Sleep(5);check(recentPane_->smokePreview(index(first)),"Gallery preview uploaded");
 recentPane_->smokePin(index(first));check(galleryProjects_.front().path==first.u8string()&&galleryProjects_.front().pinned,"Gallery pin callback sorts without recent cap");loadHomeSection();wait();check(galleryProjects_.front().pinned&&galleryProjects_.front().path==first.u8string(),"Gallery pins persist");
 std::filesystem::path opened;auto launcher=projectFolderLauncher_;projectFolderLauncher_=[&](const auto& p){opened=p;};galleryFolder_->Click();check(opened==galleryDirectory(),"Gallery folder button uses actual directory");projectFolderLauncher_=launcher;
 const int previousLocale=runtimePreferences_.index("general.language.Select");for(int locale=0;locale<9;++locale){runtimePreferences_.set("general.language.Select",std::to_string(locale));for(int decision:{1,2,4}){const auto count=galleryProjects_.size(),recentCount=homeRecent_.size();deleteGalleryProject(first.u8string(),decision);check(std::filesystem::exists(first)&&galleryProjects_.size()==count&&homeRecent_.size()==recentCount,"Localized gallery cancel changed file or metadata");}}runtimePreferences_.set("general.language.Select",std::to_string(previousLocale));configurePreferencesLanguage(*this,assets_,previousLocale);
 // The actual Windows delete path must refuse an open file without dropping UI metadata.
 {const auto count=galleryProjects_.size(),recentCount=homeRecent_.size();HANDLE held=CreateFileW(first.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);check(held!=INVALID_HANDLE_VALUE,"Gallery delete lock fixture");deleteGalleryProject(first.u8string(),3);CloseHandle(held);check(std::filesystem::exists(first)&&galleryProjects_.size()==count&&homeRecent_.size()==recentCount&&status_.find(preferenceMessage(*this,U"home.deleteFailed"))==0,"Failed gallery deletion changed metadata or lost error");}
 recordHomeRecent(first);deleteGalleryProject(first.u8string(),1);check(std::filesystem::exists(first)&&galleryProjects_.size()==3,"Cancel gallery deletion preserves file and list");deleteGalleryProject(first.u8string(),2);check(std::filesystem::exists(first),"Escape gallery deletion preserves project");
 deleteGalleryProject(first.u8string(),3);check(!std::filesystem::exists(first)&&galleryProjects_.size()==2&&std::none_of(homeRecent_.begin(),homeRecent_.end(),[&](const auto& p){return p.path==first.u8string();})&&galleryPins_.empty(),"Confirmed delete removes only file, recent and gallery pin");
 const auto example=galleryDirectory()/gallery::exampleName;deleteGalleryProject(example.u8string(),3);check(gallery::read(galleryMarker())=="deleted","Example delete records opt out");loadHomeSection();wait();check(galleryProjects_.size()==1&&!std::filesystem::exists(example),"Refresh never reinstalls deleted example");
 recentPane_->smokeOpen(0);check(sameProjectPath(currentPath(),second)&&currentDocument().width()==3,"Gallery actual open callback");showHome(true);wait();
 auto saved=galleryProjects_;std::vector<recent::Project> many;for(int i=0;i<10000;++i)many.push_back({(galleryDirectory()/(std::to_string(i)+".moonsprite")).u8string(),i,false});recentPane_->setProjects(many,{},false);recentPane_->setDensity(0);recentPane_->smokeScrollTo(5000*23*uiScale);check(recentPane_->count()==10000&&recentPane_->controlRows()<128,"Gallery controls bounded by visible viewport");auto pinCallback=recentPane_->pin;std::string clicked;recentPane_->pin=[&](const std::string& p){clicked=p;};recentPane_->smokePin(5000);check(clicked==many[5000].path,"Recycled card callback resolves full record index");recentPane_->pin=pinCallback;recentPane_->setDensity(1);recentPane_->setProjects(saved,{},false);recentPane_->smokeScrollTo(0);
 loadHomeSection();homeSection_=0;loadHomeSection();Sleep(30);galleryTick();check(homeSection_==0&&recentPane_->count()!=10000,"Background gallery result cannot replace recent view");homeSection_=1;loadHomeSection();wait();
}
}
