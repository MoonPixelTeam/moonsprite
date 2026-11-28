#include "editor_theme.h"
#include "image_export.h"
#include "native_app_luminance.h"
#include "native_tooltip_policy.h"
#include "editor.h"
#include "native_ui_motion.h"
#include "preview_panel.h"
#include "ui/property.h"
#include "ui/display.h"
#include "ui/window.h"
#include "os/event.h"
#include "os/event_queue.h"
#include "ui_frame_capture.h"
#include <commctrl.h>
#include <shellapi.h>
#include <fstream>
#include <iomanip>
#include <set>
namespace moon::editor {
class ThemeController final:public ui::Property,public std::enable_shared_from_this<ThemeController> {
 using Object=winrt::Windows::Data::Json::JsonObject;
 Editor& e_;SkinAssets original_;std::map<std::string,Object> definitions_;std::map<std::string,SkinAssets> cache_;std::string applied_;HWND hwnd_=nullptr;bool disposed_=false,explicit_=false;
 std::optional<std::array<Pixel,3>> draftVisuals_;
 std::optional<int> motionPreference_;
 bool restoredVisuals_=false,drafting_=false,following_=false;std::string systemId_="dark";std::function<void()> undoPreview_;
 std::function<std::string()> system_=[] {DWORD light=0,size=sizeof(light);return RegGetValueW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",L"AppsUseLightTheme",RRF_RT_REG_DWORD,nullptr,&light,&size)==ERROR_SUCCESS&&light?"light":"dark";};
 static Pixel rgba(const Object& object){return Pixel(object.GetNamedNumber(L"r"))|(Pixel(object.GetNamedNumber(L"g"))<<8)|(Pixel(object.GetNamedNumber(L"b"))<<16)|(Pixel(object.GetNamedNumber(L"a"))<<24);}
 static gfx::Color color(Pixel p){return gfx::rgba(p&255,(p>>8)&255,(p>>16)&255,p>>24);}
 static std::string hex(Pixel p){std::ostringstream out;out<<'#'<<std::hex<<std::setfill('0');for(int i=0;i<4;++i)out<<std::setw(2)<<((p>>(i*8))&255);return out.str();}
 std::string chosen(const preferences::RuntimeSettings& prefs)const{return prefs.flag("theme.followSystem")?systemId_:prefs.get("theme.activeThemeId");}
 bool external()const{return explicit_||original_.themeXml.lexically_normal()!=std::filesystem::absolute(e_.assets_/"themes/moonsprite-dark/theme.xml").lexically_normal();}
 static const std::vector<std::pair<const char*,const char*>>& roles(){static const std::vector<std::pair<const char*,const char*>> value={{"background","--theme-app-background"},{"panel","--theme-surface"},{"button","--theme-raised-surface"},{"border","--theme-border"},{"text","--theme-text-primary"},{"textButtonLabel","--theme-text-primary"},{"muted","--theme-text-muted"},{"accent","--theme-accent"},{"accentSoft","--theme-accent-soft"},{"onAccent","--theme-on-accent"},{"success","--theme-success"},{"accentHover","--theme-accent-hover"},{"dangerHover","--theme-danger-hover"},{"checkerA","--theme-checker-light"},{"checkerB","--theme-checker-dark"},{"timelineBackground","--theme-layers-background"},{"timelineEdge","--theme-border-strong"},{"timelineInk","--theme-text-primary"},{"groupNormal","--theme-raised-surface"},{"groupNormalInk","--theme-icon-muted"},{"groupHover","--theme-surface-hover"},{"groupHoverInk","--theme-text-primary"},{"groupActive","--theme-surface-active"},{"groupActiveInk","--theme-text-primary"},{"groupClicked","--theme-surface-active"},{"groupClickedInk","--theme-text-primary"}};return value;}
 static void validate(const Object& object){
  const auto id=winrt::to_string(object.GetNamedString(L"id"));preferences::RuntimeSettings valid;valid.set("theme.activeThemeId",id);if(valid.get("theme.activeThemeId")!=id)throw std::runtime_error("Invalid native theme identity");const auto name=object.GetNamedString(L"name");if(name.empty()||name.size()>256)throw std::runtime_error("Invalid native theme name");
  const auto colors=object.GetNamedObject(L"colors");for(const auto& role:roles())if(!colors.HasKey(winrt::to_hstring(role.second)))throw std::runtime_error(std::string("Missing native theme role: ")+role.second);for(const auto& value:colors){const double n=value.Value().GetNumber();if(!std::isfinite(n)||n<0||n>4294967295.||n!=std::floor(n))throw std::runtime_error("Invalid native theme color");}
  const auto visuals=object.GetNamedObject(L"visualDefaults");for(const auto key:{L"checkerLight",L"checkerDark",L"pixelGrid",L"customGrid",L"onionPrevious",L"onionNext",L"symmetryAxis"}){const auto value=visuals.GetNamedObject(key);for(const auto channel:{L"r",L"g",L"b",L"a"}){const auto n=value.GetNamedNumber(channel);if(!std::isfinite(n)||n<0||n>255||n!=std::floor(n))throw std::runtime_error("Invalid native visual default");}}
 }
 SkinAssets prepare(const std::string& id){
  if(id=="dark")return original_;auto found=cache_.find(id);if(found!=cache_.end())return found->second;
  const auto values=definitions_.at(id).GetNamedObject(L"colors");auto get=[&](const char* key){return Pixel(values.GetNamedNumber(winrt::to_hstring(key)));};auto next=original_;

  for(const auto& role:roles())next.colors[role.first]=get(role.second);
  // Native materials replace CSS surfaces. Preserve their pixel geometry,
  // alpha and black/white outlines; map UI ink/surface tones to legacy roles.
  // Selection, cursor and tool/icon artwork retains its original bitmap.
  const std::array<const char*,4> ramp{"background","panel","border","text"};
  auto luma=[](Pixel p){return .299*(p&255)+.587*((p>>8)&255)+.114*((p>>16)&255);};
  std::map<Pixel,Pixel> colors;for(auto role:ramp)colors[original_.colors.at(role)&0xffffff]=next.colors.at(role)&0xffffff;colors[original_.colors.at("accent")&0xffffff]=next.colors.at("accent")&0xffffff;
  auto tint=[&](Pixel p){const auto rgb=p&0xffffff;if(!rgb||rgb==0xffffff||!(p>>24))return p;auto known=colors.find(rgb);if(known!=colors.end())return (p&0xff000000)|known->second;const double n=luma(p);int a=0,b=1;if(n>=luma(original_.colors.at(ramp[1])))a=1,b=2;if(n>=luma(original_.colors.at(ramp[2])))a=2,b=3;const auto from=original_.colors.at(ramp[a]),to=original_.colors.at(ramp[b]);const double amount=std::clamp((n-luma(from))/std::max(1.,luma(to)-luma(from)),0.,1.);const auto lo=next.colors.at(ramp[a]),hi=next.colors.at(ramp[b]);Pixel result=p&0xff000000;for(int shift:{0,8,16})result|=Pixel(std::floor(((lo>>shift)&255)*(1-amount)+((hi>>shift)&255)*amount+.5))<<shift;colors[rgb]=result&0xffffff;return result;};
  std::map<const SkinBitmap*,std::shared_ptr<const SkinBitmap>> images;
  for(auto& [slot,patch]:next.patches){if(slot.rfind("selection",0)==0||slot.rfind("cursor",0)==0||slot.rfind("icon.",0)==0||slot.rfind("tool.",0)==0)continue;auto& image=images[patch.bitmap.get()];if(!image){auto copy=std::make_shared<SkinBitmap>(*patch.bitmap);for(auto& p:copy->pixels)p=tint(p);image=std::move(copy);}patch.bitmap=image;}
  cache_[id]=next;return next;
 }
 const preferences::RuntimeSettings& effective()const{return drafting_&&e_.pending_==Editor::Pending::Preferences?e_.runtimePreferenceDraft_:e_.runtimePreferences_;}
 // NX-002: integer whole-interface scale, canvas backing remains independent.
 void interfaceScale(){
  const int next=effective().index("general.uiScale.Select")==1?1:2;
  if(next==uiScale)return;
  const int previous=uiScale;
  if(e_.toolFlyout_)e_.toolFlyout_->closeWindow(nullptr);
  // Use the same existing tooltip cancellation lifecycle without changing policy.
  for(const auto& entry:tooltips::policy().cancel)entry.second();
  struct Placement{std::shared_ptr<Editor::ProjectSession> session;VirtualCanvasRect canvas;gfx::Rect viewport;TransformPoint anchor;};
  std::vector<Placement> placements;
  const auto active=e_.activeSession_;const auto document=e_.activeDocument_;
  auto sessions=e_.projects_;if(std::find(sessions.begin(),sessions.end(),active)==sessions.end())sessions.push_back(active);
  for(const auto& session:sessions)if(session->value&&!session->view.canvas.isEmpty()){
   e_.activeSession_=session;e_.activeDocument_=session->value;
   const auto viewport=e_.canvasViewport();placements.push_back({session,session->view.canvas,viewport,e_.canvasDocumentPoint(viewport.center())});
  }
  e_.activeSession_=active;e_.activeDocument_=document;
  uiScale=next; // Set before reflow, so recursive refresh observes a stable factor.
  e_.setBounds(e_.bounds());
  // layoutDocumentPanes already translates visible sessions. Replace only the
  // remaining translation, including scrollbar extents and inactive sessions.
  for(const auto& placement:placements){
   e_.activeSession_=placement.session;e_.activeDocument_=placement.session->value;
   placement.session->view.canvas=placement.canvas;
   // Solve the old document anchor under the new physical viewport center.
   // A parity change moves the true rotation pivot by half a physical pixel.
   const auto target=e_.canvasViewport().center();TransformPoint origin;
   if(e_.runtimePreferences_.index("editing.rotationIndicatorPosition.Select")==1){
    const auto local=placement.session->view.rotation.forward({placement.anchor.x*e_.canvasScale(),placement.anchor.y*e_.canvasScale()},{placement.canvas.w/2.,placement.canvas.h/2.});
    origin={target.x-local.x,target.y-local.y};
   }else{
    const auto local=placement.session->view.rotation.inverse({double(target.x),double(target.y)},e_.canvasRotationPivot());
    origin={local.x-placement.anchor.x*e_.canvasScale(),local.y-placement.anchor.y*e_.canvasScale()};
   }
   placement.session->view.canvas.x=std::round(origin.x);placement.session->view.canvas.y=std::round(origin.y);
  }
  e_.activeSession_=active;e_.activeDocument_=document;
  e_.layoutCanvasScrollBars();
  if(auto manager=ui::Manager::getDefault()){
   const auto roots=manager->children();
   for(auto root:roots)if(auto window=dynamic_cast<ui::Window*>(root);window&&!window->isDesktop()&&window->isVisible()&&(window->isMoveable()||window->isSizeable())){
    const auto before=window->bounds();const auto area=window->display()?window->display()->bounds():e_.bounds();
    const int w=std::min(area.w,std::max(1,before.w*next/previous)),h=std::min(area.h,std::max(1,before.h*next/previous));
    window->setBounds({std::clamp(before.center().x-w/2,area.x,std::max(area.x,area.x2()-w)),std::clamp(before.center().y-h/2,area.y,std::max(area.y,area.y2()-h)),w,h});
   }
   manager->invalidate();
  }
  e_.invalidate();
 }
 void appearance(){
  const int motion=effective().index("general.uiMotionLevel.Select");if(!motionPreference_||*motionPreference_!=motion){motionPreference_=motion;ui_motion::configure(ui_motion::Level(motion));}
  interfaceScale();
  if(tool_icon_size::setLarge(effective().index("general.toolIconScale.Select")==1)){if(e_.toolFlyout_)e_.toolFlyout_->closeWindow(nullptr);e_.layoutToolRail();e_.invalidate();}
  const bool appScope=effective().index("appearance.relativeLuminanceScope.Select")==1;
  if(e_.previewPanel_)e_.previewPanel_->syncRelativeLuminance(e_.currentView().relativeLuminance,appScope);
  if(app_luminance::setEnabled(e_.currentView().relativeLuminance&&appScope))if(auto manager=ui::Manager::getDefault()){manager->invalidate();for(auto widget:manager->children())if(auto display=widget->display()){widget->invalidate();display->dirtyRect(display->bounds());}}
  if(external())return;const bool follow=effective().flag("theme.followSystem");if(follow&&!following_)systemId_=system_();following_=follow;const auto id=chosen(effective());if(applied_==id)return;auto next=prepare(id);e_.skin_.assets=std::move(next);e_.skin_.cache.clear();e_.toolIcons_.assets.colors=e_.skin_.assets.colors;e_.toolIcons_.cache.clear();applied_=id;ui_motion::finishStyles();if(ui::Manager::getDefault())ui::Manager::getDefault()->invalidate();}
 static LRESULT CALLBACK procedure(HWND window,UINT message,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR data){auto& self=*reinterpret_cast<ThemeController*>(data);if(message==WM_NCDESTROY){RemoveWindowSubclass(window,procedure,reinterpret_cast<UINT_PTR>(&self));self.hwnd_=nullptr;}else if((message==WM_SETTINGCHANGE||message==WM_THEMECHANGED)&&self.e_.display()&&self.effective().flag("theme.followSystem")){const auto weak=self.weak_from_this();os::Event event;event.setType(os::Event::Callback);event.setWindow(base::AddRef(self.e_.display()->nativeWindow()));event.setCallback([weak]{if(auto owner=weak.lock();owner&&!owner->disposed_){auto callback=new ui::CallbackMessage([weak]{if(auto live=weak.lock();live&&!live->disposed_){live->systemId_=live->system_();live->following_=live->effective().flag("theme.followSystem");live->appearance();live->sync();}});callback->setRecipient(&owner->e_);ui::Manager::getDefault()->enqueueMessage(callback);}});os::queue_event(event);}return DefSubclassProc(window,message,wp,lp);}
public:
 explicit ThemeController(Editor& e):ui::Property("moonsprite.runtime-theme"),e_(e),original_(e.skin_.assets){try{
  int argc=0;if(auto argv=CommandLineToArgvW(GetCommandLineW(),&argc)){for(int i=1;i<argc;++i)if(std::wstring(argv[i])==L"--theme")explicit_=true;LocalFree(argv);}
  std::ifstream in(e.assets_/"themes/builtin-themes.json",std::ios::binary);if(!in)throw std::runtime_error("Missing native theme catalog");const std::string text((std::istreambuf_iterator<char>(in)),{});
  for(auto item:winrt::Windows::Data::Json::JsonArray::Parse(winrt::to_hstring(text))){auto object=item.GetObject();validate(object);if(!definitions_.emplace(winrt::to_string(object.GetNamedString(L"id")),object).second)throw std::runtime_error("Duplicate native theme identity");}
  for(const auto& item:preferences::catalog()){const std::string key=item.id;if(key.rfind("theme.theme.",0)==0&&!definitions_.count(key.substr(12)))throw std::runtime_error("Incomplete native theme catalog");}
 }catch(const winrt::hresult_error& error){throw std::runtime_error("Invalid native theme catalog: "+winrt::to_string(error.message()));}}

 ~ThemeController(){dispose();}
 static std::shared_ptr<ThemeController> get(Editor& e){auto result=std::dynamic_pointer_cast<ThemeController>(e.getProperty("moonsprite.runtime-theme"));if(!result){result=std::make_shared<ThemeController>(e);e.setProperty(result);}return result;}
 void initialize(){if(disposed_)return;if(!hwnd_&&e_.display()&&!external()){hwnd_=static_cast<HWND>(e_.display()->nativeWindow()->nativeHandle());if(!SetWindowSubclass(hwnd_,procedure,reinterpret_cast<UINT_PTR>(this),reinterpret_cast<DWORD_PTR>(this)))throw std::runtime_error("Cannot observe Windows theme changes");}appearance();restoreStartupVisuals();}
 void restoreStartupVisuals(){
  // Companion readers run before createPreferencesControls finishes. Apply
  // the authoritative theme only once, after all those readers have returned.
  if(restoredVisuals_||!e_.preferenceApply_)return;
  restoredVisuals_=true;
  if(external()||!e_.runtimePreferencesReadable_||!e_.runtimePreferences_.themeVisualOverrides)return;
  const auto visual=definitions_.at(chosen(e_.runtimePreferences_)).GetNamedObject(L"visualDefaults");
  const auto& overrides=*e_.runtimePreferences_.themeVisualOverrides;
  auto resolved=[&](const char* role){const auto at=overrides.find(role);return at==overrides.end()?rgba(visual.GetNamedObject(winrt::to_hstring(role))):at->second;};
  e_.checkerboard_.light=color(resolved("checkerLight"));e_.checkerboard_.dark=color(resolved("checkerDark"));
  e_.runtimePreferences_.set("appearance.pixelGridColor",hex(resolved("pixelGrid")));
  e_.runtimePreferences_.set("appearance.gridColor",hex(resolved("customGrid")));
  e_.onion_.previousColor=resolved("onionPrevious");e_.onion_.nextColor=resolved("onionNext");e_.symmetryColor_=resolved("symmetryAxis");
  e_.runtimePreferenceDraft_=e_.runtimePreferences_;e_.checkerboardDraft_=e_.checkerboard_;
  if(e_.previewPanel_){e_.previewPanel_->checkerboard=e_.checkerboard_;e_.previewPanel_->invalidate();}
 }
 void begin(){
  drafting_=true;draftVisuals_.reset();const auto checker=e_.checkerboard_;
  const auto previous=e_.onion_.previousColor,next=e_.onion_.nextColor,symmetry=e_.symmetryColor_;
  std::map<std::string,std::optional<std::string>> colors;
  for(const auto& item:preferences::catalog())if(preferences::runtimeSetting(item.id)&&(item.kind==preferences::Kind::Color||std::string(item.id)=="cursor.cursorColorMode.Select"||std::string(item.id)=="cursor.selectionPreviewColorMode.Select"||std::string(item.id)=="tools.gradientLineVisible")){
   const auto at=e_.runtimePreferences_.values.find(item.id);
   colors[item.id]=at==e_.runtimePreferences_.values.end()?std::nullopt:std::optional<std::string>{at->second};
  }
  undoPreview_=[this,checker,previous,next,symmetry,colors]{
   e_.checkerboard_=checker;if(e_.previewPanel_){e_.previewPanel_->checkerboard=checker;e_.previewPanel_->invalidate();}
   e_.onion_.previousColor=previous;e_.onion_.nextColor=next;e_.symmetryColor_=symmetry;
   for(const auto& [key,value]:colors){if(value)e_.runtimePreferences_.values[key]=*value;else e_.runtimePreferences_.values.erase(key);}
  };
 }
 void end(){if(undoPreview_)undoPreview_();undoPreview_={};drafting_=false;draftVisuals_.reset();appearance();}
 bool available()const{return !external();}
 void ensureOverrides(){
  auto& overrides=e_.runtimePreferenceDraft_.themeVisualOverrides;if(overrides)return;
  auto packed=[](gfx::Color c){return Pixel(gfx::getr(c))|(Pixel(gfx::getg(c))<<8)|(Pixel(gfx::getb(c))<<16)|(Pixel(gfx::geta(c))<<24);};
  Pixel pixel=0,grid=0;pickerParseRgbaHex(unicodeText(e_.runtimePreferenceDraft_.get("appearance.pixelGridColor")),pixel);pickerParseRgbaHex(unicodeText(e_.runtimePreferenceDraft_.get("appearance.gridColor")),grid);
  overrides=preferences::RuntimeSettings::ThemeVisualOverrides{{"checkerLight",packed(e_.checkerboardDraft_.light)},{"checkerDark",packed(e_.checkerboardDraft_.dark)},{"pixelGrid",pixel},{"customGrid",grid},{"onionPrevious",e_.onion_.previousColor},{"onionNext",e_.onion_.nextColor},{"symmetryAxis",e_.symmetryColor_}};
 }
 void overrideColor(const std::string& role,Pixel value){if(!preferences::RuntimeSettings::themeVisualKey(role))throw std::invalid_argument("Invalid theme visual role");ensureOverrides();(*e_.runtimePreferenceDraft_.themeVisualOverrides)[role]=value;}
 // Match normalizeThemePreferences -> themeWithInferredVisualColors ->
 // saveThemePreferences. Keep the explicit empty-object identity separately
 // from the native empty map used for a legacy absent override object.
 void inferSavedColors(preferences::RuntimeSettings& next,bool draft){
  using Overrides=preferences::RuntimeSettings::ThemeVisualOverrides;
  const auto visual=definitions_.at(chosen(next)).GetNamedObject(L"visualDefaults");
  const auto dark=definitions_.at("dark").GetNamedObject(L"visualDefaults");
  auto packed=[](gfx::Color c){return Pixel(gfx::getr(c))|(Pixel(gfx::getg(c))<<8)|(Pixel(gfx::getb(c))<<16)|(Pixel(gfx::geta(c))<<24);};
  const auto checker=draft?e_.checkerboardDraft_:e_.checkerboard_;
  Pixel pixel=0,grid=0;pickerParseRgbaHex(unicodeText(next.get("appearance.pixelGridColor")),pixel);pickerParseRgbaHex(unicodeText(next.get("appearance.gridColor")),grid);
  const Overrides current{{"checkerLight",packed(checker.light)},{"checkerDark",packed(checker.dark)},{"pixelGrid",pixel},{"customGrid",grid},{"onionPrevious",e_.onion_.previousColor},{"onionNext",e_.onion_.nextColor},{"symmetryAxis",e_.symmetryColor_}};
  Overrides defaults,darkDefaults;for(const auto& [role,value]:current){defaults[role]=rgba(visual.GetNamedObject(winrt::to_hstring(role)));darkDefaults[role]=rgba(dark.GetNamedObject(winrt::to_hstring(role)));}
  next.inferSavedThemeColors(current,defaults,darkDefaults);
 }
 void prepareSave(preferences::RuntimeSettings& next){
  inferSavedColors(next,true);
  // Complete fallible companion writes before Editor publishes accepted
  // runtime settings. Keep the draft on failure so Apply can be retried.
  if(draftVisuals_){
   if(!e_.persistAnimationSettings())throw std::runtime_error("Cannot save theme onion colors");
   if(!e_.saveSymmetryPreferences())throw std::runtime_error("Cannot save theme symmetry color");
  }
 }
 void persistIndependentColors(bool onion){
  if(e_.pending_==Editor::Pending::Preferences||e_.smoke_)return;
  auto next=e_.runtimePreferences_;inferSavedColors(next,false);
  if(next.themeVisualOverrides==e_.runtimePreferences_.themeVisualOverrides&&next.values==e_.runtimePreferences_.values)return;
  if(!e_.runtimePreferencesReadable_)throw std::runtime_error("Original editor preferences unreadable; theme colors not saved");
  const auto path=e_.palettePreferencePath().parent_path()/"editor-preferences.txt";
  const auto bytes=next.encode();std::filesystem::create_directories(path.parent_path());writeExportBytesAtomic(path,{bytes.begin(),bytes.end()});
  e_.runtimePreferences_=std::move(next);
 }
 void follow(){
  if(external()){sync();return;}
  if(e_.runtimePreferenceDraft_.flag("theme.followSystem")){systemId_=system_();following_=true;}
  ensureOverrides();const auto active=e_.runtimePreferenceDraft_.get("theme.activeThemeId"),flag=e_.runtimePreferenceDraft_.get("theme.followSystem");
  select(chosen(e_.runtimePreferenceDraft_),false);
  e_.runtimePreferenceDraft_.set("theme.activeThemeId",active);e_.runtimePreferenceDraft_.set("theme.followSystem",flag);e_.syncPreferenceCatalog();sync();
 }
 void select(const std::string& id,bool resetOverrides=true){if(external())throw std::runtime_error("Explicit --theme overrides built-in palette selection");if(resetOverrides){e_.runtimePreferenceDraft_.themeVisualOverrides=preferences::RuntimeSettings::ThemeVisualOverrides{};e_.runtimePreferenceDraft_.values.erase("theme.visualOverridesObject");}
 const auto visual=definitions_.at(id).GetNamedObject(L"visualDefaults");
 auto resolved=[&](const wchar_t* role){const auto key=winrt::to_string(role);const auto& overrides=e_.runtimePreferenceDraft_.themeVisualOverrides;if(overrides){auto at=overrides->find(key);if(at!=overrides->end())return at->second;}return rgba(visual.GetNamedObject(role));};e_.runtimePreferenceDraft_.set("theme.activeThemeId",id);e_.runtimePreferenceDraft_.set("theme.followSystem","false");e_.runtimePreferenceDraft_.set("appearance.pixelGridColor",hex(resolved(L"pixelGrid")));e_.runtimePreferenceDraft_.set("appearance.gridColor",hex(resolved(L"customGrid")));e_.checkerboardDraft_.light=color(resolved(L"checkerLight"));e_.checkerboardDraft_.dark=color(resolved(L"checkerDark"));e_.checkerboardFields_[1]->setText(e_.paletteHex(resolved(L"checkerLight")));e_.checkerboardFields_[2]->setText(e_.paletteHex(resolved(L"checkerDark")));draftVisuals_=std::array<Pixel,3>{resolved(L"onionPrevious"),resolved(L"onionNext"),resolved(L"symmetryAxis")};e_.checkerboard_=e_.checkerboardDraft_;if(e_.previewPanel_){e_.previewPanel_->checkerboard=e_.checkerboard_;e_.previewPanel_->invalidate();}e_.onion_.previousColor=(*draftVisuals_)[0];e_.onion_.nextColor=(*draftVisuals_)[1];e_.symmetryColor_=(*draftVisuals_)[2];e_.runtimePreferences_.values["appearance.pixelGridColor"]=e_.runtimePreferenceDraft_.get("appearance.pixelGridColor");e_.runtimePreferences_.values["appearance.gridColor"]=e_.runtimePreferenceDraft_.get("appearance.gridColor");e_.syncPreferenceCatalog();e_.refresh();}
 // Legacy PreferencesDialog.clearVisualOverrides resets only its requested group.
 void restoreColors(const std::string& action){
  if(action!="appearance.restoreChecker"&&action!="appearance.restorePixelGrid"&&action!="appearance.restoreGrid")throw std::invalid_argument("Unknown theme visual reset");
  ensureOverrides();e_.runtimePreferenceDraft_.values["theme.visualOverridesObject"]="true";auto& overrides=*e_.runtimePreferenceDraft_.themeVisualOverrides;
  if(action=="appearance.restoreChecker"){overrides.erase("checkerLight");overrides.erase("checkerDark");}
  else overrides.erase(action=="appearance.restorePixelGrid"?"pixelGrid":"customGrid");
  const auto visual=definitions_.at(chosen(e_.runtimePreferenceDraft_)).GetNamedObject(L"visualDefaults");
  if(action=="appearance.restoreChecker"){
   const auto light=rgba(visual.GetNamedObject(L"checkerLight")),dark=rgba(visual.GetNamedObject(L"checkerDark"));
   e_.checkerboardDraft_.light=color(light);e_.checkerboardDraft_.dark=color(dark);
   e_.checkerboardFields_[1]->setText(e_.paletteHex(light));e_.checkerboardFields_[2]->setText(e_.paletteHex(dark));
   e_.checkerboard_=e_.checkerboardDraft_;if(e_.previewPanel_){e_.previewPanel_->checkerboard=e_.checkerboard_;e_.previewPanel_->invalidate();}
  }else{
   const auto key=action=="appearance.restorePixelGrid"?"appearance.pixelGridColor":"appearance.gridColor";
   const auto value=hex(rgba(visual.GetNamedObject(action=="appearance.restorePixelGrid"?L"pixelGrid":L"customGrid")));
   e_.runtimePreferenceDraft_.set(key,value);e_.runtimePreferences_.values[key]=value;
  }
  e_.preferenceFeedback_.clear();e_.syncPreferenceCatalog();e_.refresh();
 }
 void apply(){initialize();begin();}
 void sync(){if(e_.pending_!=Editor::Pending::Preferences)return;appearance();const auto id=chosen(e_.runtimePreferenceDraft_);if(external()&&e_.preferenceSection_==3)e_.preferenceFeedback_=U"--theme 已指定外部皮肤";for(std::size_t i=0;i<preferences::catalog().size();++i){const std::string key=preferences::catalog()[i].id;if(key.rfind("theme.theme.",0)==0)if(auto button=dynamic_cast<PixelButton*>(e_.preferenceRows_[i])){button->caption=unicodeText(winrt::to_string(definitions_.at(key.substr(12)).GetNamedString(L"name")));button->active=!external()&&key.substr(12)==id;button->invalidate();}}}
 void dispose(){app_luminance::setEnabled(false);disposed_=true;if(hwnd_&&IsWindow(hwnd_))RemoveWindowSubclass(hwnd_,procedure,reinterpret_cast<UINT_PTR>(this));hwnd_=nullptr;}
 static void smoke(Editor&);
 static void smokeMotion(Editor&);
 static void smokeLuminance(Editor&);
 static void smokeIconSize(Editor&);
 static void smokeScale(Editor&);
};
void initializeRuntimeTheme(Editor& e){ThemeController::get(e)->initialize();}
bool runtimeThemeSelectionAvailable(Editor& e){return ThemeController::get(e)->available();}
void chooseRuntimeTheme(Editor& e,const std::string& id){ThemeController::get(e)->select(id);}
void restoreRuntimeThemeColors(Editor& e,const std::string& action){ThemeController::get(e)->restoreColors(action);}
void beginRuntimeThemeDraft(Editor& e){ThemeController::get(e)->begin();}
void endRuntimeThemeDraft(Editor& e){ThemeController::get(e)->end();}
void applyRuntimeTheme(Editor& e){ThemeController::get(e)->apply();}
void syncRuntimeThemeControls(Editor& e){ThemeController::get(e)->sync();}
void followRuntimeThemeDraft(Editor& e){ThemeController::get(e)->follow();}
void overrideRuntimeThemeColor(Editor& e,const std::string& role,std::uint32_t value){ThemeController::get(e)->overrideColor(role,value);}
void prepareRuntimeThemeSave(Editor& e,preferences::RuntimeSettings& next){ThemeController::get(e)->prepareSave(next);}
void persistIndependentThemeColors(Editor& e,bool onion){ThemeController::get(e)->persistIndependentColors(onion);}
void disposeRuntimeTheme(Editor& e){if(auto value=std::dynamic_pointer_cast<ThemeController>(e.getProperty("moonsprite.runtime-theme")))value->dispose();}
void smokeRuntimeThemes(Editor& e){ThemeController::smoke(e);}
void smokeAppLuminance(Editor& e){ThemeController::smokeLuminance(e);}
void smokeToolIconSize(Editor& e){ThemeController::smokeIconSize(e);}
void smokeInterfaceScale(Editor& e){ThemeController::smokeScale(e);}
}

namespace moon::editor {
void ThemeController::smokeMotion(Editor& e){
 auto require=[](bool value,const char* why){if(!value)throw std::runtime_error(why);};
 e.smoke_=true;e.homeOpen_=false;e.documentOpen_=true;e.replaceDocumentForSmoke(Document(8,8));e.refresh();
 const std::wstring commandLine=GetCommandLineW();const std::wstring prefix=L"--ui-motion-startup=";if(const auto at=commandLine.find(prefix);at!=std::wstring::npos){const int expected=int(commandLine.at(at+prefix.size())-L'0');require(expected>=0&&expected<4&&e.runtimePreferences_.index("general.uiMotionLevel.Select")==expected&&ui_motion::level==ui_motion::Level(expected),"Motion actual process restart loads accepted record");}
 const auto saved=e.runtimePreferences_;const auto pixels=e.currentDocument().pixels();const auto revision=e.currentDocument().revision(),history=e.currentDocument().historyPosition();auto controller=get(e);auto& c=*controller;
 struct Restore{std::function<void()> run;~Restore(){run();}}restore{[&]{if(e.pending_==Editor::Pending::Preferences)e.resolve(false);e.runtimePreferences_=saved;c.motionPreference_.reset();c.appearance();e.refresh();}};
 auto control=[&]()->PixelDropdown*{for(std::size_t i=0;i<preferences::catalog().size();++i)if(std::string(preferences::catalog()[i].id)=="general.uiMotionLevel.Select")return dynamic_cast<PixelDropdown*>(e.preferenceRows_[i]);return nullptr;};
 e.runtimePreferences_.set("general.uiMotionLevel.Select","1");e.refresh();require(ui_motion::level==ui_motion::Level::Subtle,"Motion accepted preference applies to production policy");
 for(int level=0;level<4;++level){
  e.showPreferences();e.preferenceTabs_[0]->Click();require(control()&&control()->isEnabled(),"Four-level native motion preference available");control()->setSelectedIndex(level,true);
  require(ui_motion::level==ui_motion::Level(level)&&e.runtimePreferences_.index("general.uiMotionLevel.Select")==1,"Motion draft preview must not overwrite accepted setting");e.resolve(false);
  require(ui_motion::level==ui_motion::Level::Subtle&&e.runtimePreferences_.index("general.uiMotionLevel.Select")==1,"Motion Cancel restores accepted policy");
 }
 for(int level:{3,0,2,1}){
  e.showPreferences();e.preferenceTabs_[0]->Click();control()->setSelectedIndex(level,true);require(e.applyPreferences(),"Four-level motion Apply failed");
  const int next=(level+1)%4;control()->setSelectedIndex(next,true);e.resolve(false);require(ui_motion::level==ui_motion::Level(level)&&e.runtimePreferences_.index("general.uiMotionLevel.Select")==level,"Motion Cancel after Apply preserves rebased setting");
  std::istringstream input(e.runtimePreferences_.encode());const auto loaded=preferences::RuntimeSettings::decode(input);require(loaded.index("general.uiMotionLevel.Select")==level&&loaded.values.at("general.animationsEnabled")==std::string(level?"true":"false"),"Motion stored policy/compatibility boolean roundtrip");
  e.runtimePreferences_=loaded;c.motionPreference_.reset();c.appearance();require(ui_motion::level==ui_motion::Level(level),"Motion startup policy uses decoded persisted level");
 }
 const auto directory=e.assets_.parent_path()/"ui-motion-test-owned";std::filesystem::create_directories(directory);const auto path=directory/("accepted-motion-"+std::to_string(GetCurrentProcessId())+".txt");const auto text=e.runtimePreferences_.encode();writeExportBytesAtomic(path,{text.begin(),text.end()});std::ifstream persisted(path);require(preferences::RuntimeSettings::decode(persisted).index("general.uiMotionLevel.Select")==1,"Motion actual native atomic record reopens");
 require(e.currentDocument().pixels()==pixels&&e.currentDocument().revision()==revision&&e.currentDocument().historyPosition()==history,"Motion preferences edit no artwork or history");
}
void ThemeController::smoke(Editor& e){
 if(std::wstring(GetCommandLineW()).find(L"--ui-motion-preferences-only")!=std::wstring::npos){smokeMotion(e);return;}
 auto require=[](bool value,const char* why){if(!value)throw std::runtime_error(why);};e.smoke_=true;e.homeOpen_=false;e.documentOpen_=true;e.pending_=Editor::Pending::None;e.replaceDocumentForSmoke(Document(8,8));e.refresh();auto controller=get(e);auto& c=*controller;
 std::string mode="light";int reads=0;const auto saved=e.runtimePreferences_;const auto checker=e.checkerboard_;const auto onion=e.onion_;const auto symmetry=e.symmetryColor_;const auto system=c.system_;const auto pixels=e.currentDocument().canvasPixels();const auto history=e.currentDocument().historyPosition(),revision=e.currentDocument().revision();
 struct Restore{std::function<void()> fn;~Restore(){fn();}}restore{[&]{if(e.pending_!=Editor::Pending::None)e.resolve(false);e.runtimePreferences_=saved;e.checkerboard_=checker;if(e.previewPanel_)e.previewPanel_->checkerboard=checker;e.onion_=onion;e.symmetryColor_=symmetry;c.system_=system;c.following_=false;c.draftVisuals_.reset();c.applied_.clear();c.appearance();e.refresh();}};
 const auto output=e.assets_.parent_path()/"runtime-theme-owned";std::filesystem::create_directories(output);std::ofstream(output/"test-owned.marker")<<"runtime theme diagnostic";
 auto control=[&](const std::string& id)->ui::Widget*{for(std::size_t i=0;i<preferences::catalog().size();++i)if(id==preferences::catalog()[i].id)return e.preferenceRows_[i];return nullptr;};
 if(!c.available()){const auto colors=e.skin_.assets.colors;e.runtimePreferences_.set("theme.activeThemeId","pink");e.runtimePreferences_.set("theme.followSystem","true");e.refresh();require(e.skin_.assets.colors==colors,"Explicit CLI skin was overwritten at startup");e.showPreferences();e.preferenceTabs_[3]->Click();require(control("theme.theme.pink")&&!control("theme.theme.pink")->isEnabled()&&control("theme.followSystem")&&!control("theme.followSystem")->isEnabled(),"Explicit CLI skin did not disable conflicting palette controls");e.resolve(false);std::ofstream(output/"external-passed.txt")<<"Actual external --theme load wins over saved palette/follow-system; conflicting controls unavailable; original colors preserved";return;}
 // Invalid resource data fails at load, before a live theme action can run.
 for(int kind=0;kind<5;++kind){using namespace winrt::Windows::Data::Json;auto broken=Object::Parse(c.definitions_.begin()->second.Stringify());if(kind==0)broken.GetNamedObject(L"colors").Remove(L"--theme-text-primary");if(kind==1)broken.GetNamedObject(L"colors").SetNamedValue(L"--theme-text-primary",JsonValue::CreateNumberValue(-1));if(kind==2)broken.GetNamedObject(L"visualDefaults").GetNamedObject(L"pixelGrid").SetNamedValue(L"r",JsonValue::CreateNumberValue(256));if(kind==3)broken.SetNamedValue(L"name",JsonValue::CreateStringValue(L""));if(kind==4)broken.SetNamedValue(L"id",JsonValue::CreateStringValue(L"unknown"));bool rejected=false;try{validate(broken);}catch(...){rejected=true;}require(rejected,"Invalid theme resource reached live UI");}
 e.runtimePreferences_.set("theme.followSystem","false");e.runtimePreferences_.set("theme.activeThemeId","dark");c.appearance();const auto dark=e.skin_.assets.colors;require(dark==c.original_.colors,"Theme default must preserve user pixel palette");
 e.showPreferences();e.preferenceTabs_[3]->Click();auto pink=dynamic_cast<PixelButton*>(control("theme.theme.pink"));require(pink&&pink->isEnabled(),"Native theme action control unavailable");pink->Click();require(e.runtimePreferences_.get("theme.activeThemeId")=="dark"&&c.applied_=="pink"&&e.runtimePreferenceDraft_.get("theme.activeThemeId")=="pink","Theme preview or saved identity is incorrect");e.resolve(false);require(e.skin_.assets.colors==dark&&e.runtimePreferences_.get("theme.activeThemeId")=="dark","Theme Cancel lost original appearance");
 auto capture=[&](const std::string& name){auto surface=os::instance()->makeRgbaSurface(e.bounds().x2(),e.bounds().y2());surface->clear();auto layer=e.display()->backLayer();const auto prior=layer->surface();layer->setSurface(surface);try{std::vector<ui::Widget*> widgets{&e};for(std::size_t i=0;i<widgets.size();++i){auto widget=widgets[i];if(!widget->isVisible())continue;for(auto child:widget->children())widgets.push_back(child);const auto visible=widget->bounds()&e.bounds();if(visible.isEmpty())continue;ui::PaintMessage message(0,visible);widget->sendMessage(&message);}}catch(...){layer->setSurface(prior);throw;}layer->setSurface(prior);writeSmokeFrame(surface.get(),output/(name+".bmp"));};
 for(const auto& [id,data]:c.definitions_){
  e.showPreferences();e.preferenceTabs_[3]->Click();auto button=dynamic_cast<PixelButton*>(control("theme.theme."+id));require(button&&button->isEnabled(),"Built-in theme missing native action");button->Click();const auto before=e.skin_.assets.colors;require(e.applyPreferences(),"Native theme Apply failed");require(e.runtimePreferences_.get("theme.activeThemeId")==id&&!e.runtimePreferences_.flag("theme.followSystem")&&button->active,"Theme Apply did not select requested palette");
  if(id!="dark"){const auto colors=data.GetNamedObject(L"colors");require(e.skin_.assets.colors.at("background")==Pixel(colors.GetNamedNumber(L"--theme-app-background"))&&e.skin_.assets.colors.at("text")==Pixel(colors.GetNamedNumber(L"--theme-text-primary")),"Native theme roles differ from actual legacy resolution");}else require(e.skin_.assets.colors==dark,"Selecting dark did not restore exact original colors");
  const auto visual=data.GetNamedObject(L"visualDefaults");require(e.onion_.previousColor==rgba(visual.GetNamedObject(L"onionPrevious"))&&e.onion_.nextColor==rgba(visual.GetNamedObject(L"onionNext"))&&e.symmetryColor_==rgba(visual.GetNamedObject(L"symmetryAxis")),"Theme visual defaults not applied through actual preferences");
  for(const auto& [slot,original]:c.original_.patches){const auto& actual=e.skin_.assets.patches.at(slot);require(actual.left==original.left&&actual.right==original.right&&actual.top==original.top&&actual.bottom==original.bottom&&actual.bitmap->width==original.bitmap->width&&actual.bitmap->height==original.bitmap->height,"Theme changed material geometry");require(actual.bitmap->pixels.size()==original.bitmap->pixels.size(),"Theme changed material pixel count");for(std::size_t n=0;n<original.bitmap->pixels.size();++n)require((actual.bitmap->pixels[n]>>24)==(original.bitmap->pixels[n]>>24),"Theme changed material alpha/hit coverage");if(slot.rfind("selection",0)==0||slot.rfind("cursor",0)==0||slot.rfind("icon.",0)==0||slot.rfind("tool.",0)==0)require(actual.bitmap==original.bitmap,"Theme replaced selection/cursor/icon artwork");}
  e.resolve(false);e.refresh();if(id=="dark"||id=="light"||id=="pink"||id=="mint"||id=="classic")capture(id);
 }
 // Restore through actual controls for every legacy theme, with unrelated custom colors.
 for(const auto& [id,data]:c.definitions_){
  e.runtimePreferences_.set("theme.followSystem","false");e.runtimePreferences_.set("theme.activeThemeId",id);
  e.runtimePreferences_.set("appearance.pixelGridColor","#12345678");e.runtimePreferences_.set("appearance.gridColor","#87654321");
  e.checkerboard_.size=23;e.checkerboard_.light=color(0xff030201);e.checkerboard_.dark=color(0xff060504);c.appearance();
  const auto originalChecker=e.checkerboard_;const auto previous=e.onion_.previousColor,next=e.onion_.nextColor,symmetry=e.symmetryColor_;const auto visual=data.GetNamedObject(L"visualDefaults");
  auto click=[&](const char* key){auto button=dynamic_cast<PixelButton*>(control(key));require(button&&button->isEnabled(),"Theme color restore unavailable");button->Click();};
  e.showPreferences();e.preferenceTabs_[2]->Click();click("appearance.restorePixelGrid");
  require(e.runtimePreferenceDraft_.get("appearance.pixelGridColor")==hex(rgba(visual.GetNamedObject(L"pixelGrid")))&&e.runtimePreferenceDraft_.get("appearance.gridColor")=="#87654321"&&e.checkerboardDraft_.light==originalChecker.light,"Pixel restore changed unrelated values");
  click("appearance.restoreGrid");require(e.runtimePreferenceDraft_.get("appearance.gridColor")==hex(rgba(visual.GetNamedObject(L"customGrid")))&&e.checkerboardDraft_.dark==originalChecker.dark,"Grid restore changed unrelated values");
  click("appearance.restoreChecker");
  require(e.checkerboard_.light==color(rgba(visual.GetNamedObject(L"checkerLight")))&&e.checkerboard_.dark==color(rgba(visual.GetNamedObject(L"checkerDark")))&&e.checkerboardDraft_.size==23&&e.onion_.previousColor==previous&&e.onion_.nextColor==next&&e.symmetryColor_==symmetry&&e.runtimePreferenceDraft_.get("theme.activeThemeId")==id&&!e.runtimePreferenceDraft_.flag("theme.followSystem"),"Checker restore changed size/theme/unrelated visuals");
  e.resolve(false);require(e.checkerboard_.light==originalChecker.light&&e.checkerboard_.dark==originalChecker.dark&&e.runtimePreferences_.get("appearance.pixelGridColor")=="#12345678"&&e.runtimePreferences_.get("appearance.gridColor")=="#87654321","Restore Cancel did not roll back previews");
  e.showPreferences();e.preferenceTabs_[2]->Click();for(const auto key:{"appearance.restoreChecker","appearance.restorePixelGrid","appearance.restoreGrid"})click(key);
  require(e.applyPreferences(),"Theme visual restore Apply failed");e.resolve(false);
  require(e.runtimePreferences_.get("appearance.pixelGridColor")==hex(rgba(visual.GetNamedObject(L"pixelGrid")))&&e.runtimePreferences_.get("appearance.gridColor")==hex(rgba(visual.GetNamedObject(L"customGrid")))&&e.checkerboard_.light==color(rgba(visual.GetNamedObject(L"checkerLight"))),"Applied restore lost on closing preferences");
 }
 // Test the actual window notification/FIFO without changing Windows settings.
 c.system_=[&]{++reads;return mode;};e.onion_.previousColor=0x80443322;e.runtimePreferences_.set("appearance.gridColor","#12345678");e.runtimePreferences_.set("theme.followSystem","true");c.appearance();require(c.applied_=="light","Follow-system startup did not resolve light");const int cachedReads=reads;for(int i=0;i<5;++i)e.refresh();require(reads==cachedReads,"Ordinary UI refresh polled the Windows theme instead of using notifications");mode="dark";SendMessageW(c.hwnd_,WM_SETTINGCHANGE,0,0);ui::Manager::getDefault()->generateMessages();ui::Manager::getDefault()->dispatchMessages();require(c.applied_=="dark"&&e.onion_.previousColor==0x80443322&&e.runtimePreferences_.get("appearance.gridColor")=="#12345678","System theme event changed user visual overrides or failed to apply");
 e.showPreferences();e.preferenceTabs_[2]->Click();dynamic_cast<PixelButton*>(control("appearance.restoreGrid"))->Click();require(e.runtimePreferenceDraft_.flag("theme.followSystem")&&e.runtimePreferenceDraft_.get("appearance.gridColor")==hex(rgba(c.definitions_.at("dark").GetNamedObject(L"visualDefaults").GetNamedObject(L"customGrid"))),"Restore did not use current system theme or disabled following");e.resolve(false);
 e.runtimePreferences_.set("theme.followSystem","false");e.runtimePreferences_.set("theme.activeThemeId","mint");c.appearance();mode="light";SendMessageW(c.hwnd_,WM_SETTINGCHANGE,0,0);ui::Manager::getDefault()->generateMessages();ui::Manager::getDefault()->dispatchMessages();require(c.applied_=="mint","Disabled follow-system reacted to a Windows theme event");
 e.showPreferences();e.preferenceTabs_[3]->Click();auto follow=dynamic_cast<PixelSwitch*>(control("theme.followSystem"));require(follow&&follow->isEnabled(),"Follow-system actual switch missing");follow->Click();e.resolve(false);require(!e.runtimePreferences_.flag("theme.followSystem"),"Follow-system Cancel applied draft");e.showPreferences();e.preferenceTabs_[3]->Click();follow->Click();require(e.applyPreferences(),"Follow-system actual Apply failed");e.resolve(false);require(e.runtimePreferences_.flag("theme.followSystem")&&c.applied_=="light","Follow-system applied setting missing");
 std::istringstream persisted(e.runtimePreferences_.encode());const auto loaded=preferences::RuntimeSettings::decode(persisted);require(loaded.get("theme.activeThemeId")=="mint"&&loaded.flag("theme.followSystem"),"Theme preference persistence failed");
 const auto path=c.original_.themeXml;const auto colors=e.skin_.assets.colors;c.original_.themeXml=e.assets_/"themes/external/theme.xml";require(!c.available(),"Explicit external theme did not take precedence");e.runtimePreferences_.set("theme.activeThemeId","pink");c.applied_.clear();c.appearance();require(e.skin_.assets.colors==colors,"External theme was overwritten by saved built-in selection");c.original_.themeXml=path;
 require(e.currentDocument().canvasPixels()==pixels&&e.currentDocument().historyPosition()==history&&e.currentDocument().revision()==revision,"Runtime themes mutated artwork/history");std::ofstream(output/"passed.txt")<<c.definitions_.size()<<" actual legacy theme definitions, native controls, Cancel/Apply, material alpha/geometry, system event FIFO, overrides, persistence, external precedence and artwork isolation passed";
}
void ThemeController::smokeLuminance(Editor& e){
 auto require=[](bool value,const char* why){if(!value)throw std::runtime_error(why);};e.smoke_=true;e.homeOpen_=false;e.documentOpen_=true;e.replaceDocumentForSmoke(Document(8,8));e.refresh();const auto saved=e.runtimePreferences_;const bool view=e.currentView().relativeLuminance;auto controller=get(e);auto& c=*controller;
 const auto pixels=e.currentDocument().canvasPixels();const auto history=e.currentDocument().historyPosition(),revision=e.currentDocument().revision();
 auto display=e.display();auto layer=ui::UILayer::Make();auto source=os::instance()->makeRgbaSurface(4,1);source->clear();const std::array<gfx::Color,4> colors{gfx::rgba(255,0,0),gfx::rgba(0,255,0),gfx::rgba(0,0,255),gfx::rgba(140,90,210)};for(int i=0;i<4;++i)source->putPixel(colors[i],i,0);layer->setSurface(source);layer->setPosition({24,24});display->addLayer(layer);
 auto blend=ui::UILayer::Make();auto ink=os::instance()->makeRgbaSurface(1,1);ink->putPixel(gfx::rgba(200,150,40,170),0,0);blend->setSurface(ink);blend->setPosition({27,24});os::Paint blendPaint;blendPaint.blendMode(os::BlendMode::Multiply);blend->setPaint(blendPaint);display->addLayer(blend);
 std::array<gfx::Color,4> last{};std::filesystem::path framePath;
 app_luminance::compositionObserver=[&](os::Surface* surface){os::SurfaceLock lock(surface);for(int i=0;i<4;++i)last[i]=surface->getPixel(24+i,24);if(!framePath.empty())writeSmokeFrame(surface,framePath);};
 struct Restore{std::function<void()> fn;~Restore(){fn();}}restore{[&]{if(e.pending_==Editor::Pending::Preferences)e.resolve(false);app_luminance::compositionObserver={};display->removeLayer(blend);display->removeLayer(layer);e.runtimePreferences_=saved;e.setRelativeLuminance(view);e.refresh();}};
 auto flip=[&]{display->dirtyRect({24,24,4,1});display->flipDisplay();};
 auto sampled=[&]{return last;};
 e.runtimePreferences_.set("appearance.relativeLuminanceScope.Select","0");e.setRelativeLuminance(true);e.refresh();require(!app_luminance::enabled()&&(!e.previewPanel_||!e.previewPanel_->relativeLuminance()),"Canvas-only scope leaked into whole app or inherited preview");flip();const auto original=sampled();require(gfx::getr(original[0])>240&&gfx::getg(original[0])<5,"Compositor fixture lost original color");const auto idleCount=app_luminance::compositions;display->flipDisplay();require(app_luminance::compositions==idleCount,"No-damage display recomposed app filter");
 auto control=[&]{for(std::size_t i=0;i<preferences::catalog().size();++i)if(std::string(preferences::catalog()[i].id)=="appearance.relativeLuminanceScope.Select")return dynamic_cast<PixelDropdown*>(e.preferenceRows_[i]);return static_cast<PixelDropdown*>(nullptr);};
 e.showPreferences();e.preferenceTabs_[2]->Click();auto select=control();require(select&&select->isEnabled(),"Luminance scope control unavailable");select->setSelectedIndex(1,true);require(app_luminance::enabled()&&(!e.previewPanel_||e.previewPanel_->relativeLuminance()),"App scope draft did not reach compositor/preview");flip();const auto filtered=sampled();
 for(int i=0;i<4;++i){const int expected=int(std::floor(.2126*gfx::getr(original[i])+.7152*gfx::getg(original[i])+.0722*gfx::getb(original[i])+.5));require(std::abs(gfx::getr(filtered[i])-expected)<=1&&gfx::getr(filtered[i])==gfx::getg(filtered[i])&&gfx::getg(filtered[i])==gfx::getb(filtered[i])&&gfx::geta(filtered[i])==gfx::geta(original[i]),("App filter differs from CSS grayscale after layer blending i="+std::to_string(i)+" original="+std::to_string(original[i])+" actual="+std::to_string(filtered[i])+" expected="+std::to_string(expected)).c_str());require(source->getPixel(i,0)==colors[i],"Presentation filter altered retained color source");}
 require(gfx::getr(filtered[0])==54&&gfx::getr(filtered[1])==182&&gfx::getr(filtered[2])==18,"CSS primary grayscale coefficients mismatch");
 e.resolve(false);require(!app_luminance::enabled(),"Scope Cancel leaked");flip();require(sampled()==original,"Disabling app filter failed to restore original UI colors");
 e.showPreferences();e.preferenceTabs_[2]->Click();control()->setSelectedIndex(1,true);require(e.applyPreferences(),"App scope Apply failed");e.resolve(false);require(app_luminance::enabled()&&e.runtimePreferences_.index("appearance.relativeLuminanceScope.Select")==1,"Applied app scope lost on dialog close");std::istringstream persisted(e.runtimePreferences_.encode());require(preferences::RuntimeSettings::decode(persisted).index("appearance.relativeLuminanceScope.Select")==1,"App scope persistence failed");
 e.menuCommands_.invoke("relativeLuminance");require(!app_luminance::enabled()&&!e.currentView().relativeLuminance,"Luminance command did not disable app filter");e.menuCommands_.invoke("relativeLuminance");require(app_luminance::enabled()&&e.currentView().relativeLuminance,"Luminance command did not reenable app filter");
 const auto output=e.assets_.parent_path()/"app-luminance-owned";std::filesystem::create_directories(output);
 auto frame=[&](const char* name){std::vector<ui::Widget*> widgets{&e};for(std::size_t i=0;i<widgets.size();++i){auto widget=widgets[i];if(!widget->isVisible())continue;for(auto child:widget->children())widgets.push_back(child);const auto visible=widget->bounds()&e.bounds();if(visible.isEmpty())continue;ui::PaintMessage message(0,visible);widget->sendMessage(&message);}framePath=output/name;display->dirtyRect(display->bounds());display->flipDisplay();framePath.clear();};
 e.showPreferences();e.preferenceTabs_[2]->Click();frame("app.bmp");control()->setSelectedIndex(0,true);frame("canvas.bmp");e.resolve(false);
 require(e.currentDocument().canvasPixels()==pixels&&e.currentDocument().historyPosition()==history&&e.currentDocument().revision()==revision,"Luminance scope mutated artwork/history");std::ofstream(output/"passed.txt")<<"Actual native scope select/preview/Cancel/Apply/persistence/command, final Display composition/CSS coefficients/blend order/retained source/no damage, preview inheritance and artwork isolation passed";
}

void ThemeController::smokeIconSize(Editor& e){
 auto require=[](bool value,const char* why){if(!value)throw std::runtime_error(why);};e.smoke_=true;e.homeOpen_=false;e.documentOpen_=true;e.replaceDocumentForSmoke(Document(8,8));e.refresh();const auto saved=e.runtimePreferences_;const auto savedBindings=e.shortcutBindings_;const auto side=e.toolRailSide_;auto controller=get(e);auto& c=*controller;
 struct Restore{std::function<void()> fn;~Restore(){fn();}}restore{[&]{if(e.pending_==Editor::Pending::Preferences)e.resolve(false);e.runtimePreferences_=saved;e.shortcutBindings_=savedBindings;c.appearance();e.setToolRailSide(side,false);e.refresh();}};
 const auto pixels=e.currentDocument().canvasPixels();const auto history=e.currentDocument().historyPosition(),revision=e.currentDocument().revision();const auto buttons=e.toolRail_;
 e.runtimePreferences_.set("general.toolIconScale.Select","0");e.refresh();
 auto control=[&]{for(std::size_t i=0;i<preferences::catalog().size();++i)if(std::string(preferences::catalog()[i].id)=="general.toolIconScale.Select")return dynamic_cast<PixelDropdown*>(e.preferenceRows_[i]);return static_cast<PixelDropdown*>(nullptr);};
 // The common renderer must not resize other icon groups (timeline/utility/etc).
 auto utility=[&]{auto surface=os::instance()->makeRgbaSurface(30,32);surface->clear();PixelButton button(e.font_,e.skin_,U"",[]{});button.setBounds({0,0,30,32});button.iconSkin=&e.toolIcons_;button.icon="move";button.iconGroupCount=1;ui::Graphics graphics(surface);ui::PaintEvent paint(&button,&graphics);button.onPaint(paint);std::vector<gfx::Color> result;os::SurfaceLock lock(surface.get());for(int y=0;y<32;++y)for(int x=0;x<30;++x)result.push_back(surface->getPixel(x,y));return result;};const auto normalUtility=utility();
 e.showPreferences();e.preferenceTabs_[0]->Click();require(control()&&control()->isEnabled(),"Tool icon size setting unavailable");control()->setSelectedIndex(1,true);require(tool_icon_size::large()&&e.runtimePreferences_.index("general.toolIconScale.Select")==0,"Large icon live preview changed accepted setting");require(utility()==normalUtility,"Large tool setting resized unrelated utility icon group");e.resolve(false);require(!tool_icon_size::large()&&e.runtimePreferences_.index("general.toolIconScale.Select")==0,"Tool icon Cancel failed");
 const auto output=e.assets_.parent_path()/"tool-icon-size-owned";std::filesystem::create_directories(output);
 auto frame=[&](const char* name){std::vector<ui::Widget*> widgets{&e};for(std::size_t i=0;i<widgets.size();++i){auto widget=widgets[i];if(!widget->isVisible())continue;for(auto child:widget->children())widgets.push_back(child);const auto visible=widget->bounds()&e.bounds();if(visible.isEmpty())continue;ui::PaintMessage message(0,visible);widget->sendMessage(&message);}auto previous=app_luminance::compositionObserver;app_luminance::compositionObserver=[&](os::Surface* surface){writeSmokeFrame(surface,output/name);};try{e.display()->dirtyRect(e.display()->bounds());e.display()->flipDisplay();}catch(...){app_luminance::compositionObserver=previous;throw;}app_luminance::compositionObserver=previous;};
 for(int mode=0;mode<2;++mode){e.showPreferences();e.preferenceTabs_[0]->Click();control()->setSelectedIndex(mode,true);require(e.applyPreferences(),"Tool icon Apply failed");e.resolve(false);require(tool_icon_size::large()==bool(mode)&&e.runtimePreferences_.index("general.toolIconScale.Select")==mode,"Applied tool size lost on close");std::istringstream persisted(e.runtimePreferences_.encode());require(preferences::RuntimeSettings::decode(persisted).index("general.toolIconScale.Select")==mode,"Tool size persistence mismatch");
  for(int edge=0;edge<4;++edge){e.setToolRailSide(edge,false);e.refresh();const auto geometry=Editor::Layout::rail(uiLogical(e.clientBounds()),edge,int(e.toolRail_.size()));require(geometry.step==(mode?21:edge<2?15:14),"Tool size joined geometry step mismatch");for(auto button:e.toolRail_)require(button->bounds().w==(mode?44:30)&&button->bounds().h==(mode?44:32)&&button->toolRailIcon,"Tool button extent or scope mismatch");require(e.toolRail_==buttons,"Changing size rebuilt tool buttons");e.showToolGroup(3,true,1);if(edge==0)frame(mode?"large.bmp":"normal.bmp");}
 }
 // Every original large bitmap survives the native draw at the exact old32px size.
 std::size_t variants=0;for(const auto& [normal,alias]:tool_icon_size::variants){if(normal.size()>=9&&normal.compare(normal.size()-9,9,"-disabled")==0)continue;const auto& bitmap=*e.toolIcons_.assets.patches.at(alias).bitmap;require((bitmap.width==16||bitmap.width==32)&&bitmap.width==bitmap.height,"Unexpected large legacy icon grid");auto surface=os::instance()->makeRgbaSurface(32,32);surface->clear();{ui::Graphics graphics(surface);UiPaintScale scale(graphics);require(e.toolIcons_.draw(graphics,alias,{0,0,16,16},true,255,true),"Large icon draw missing");}os::SurfaceLock lock(surface.get());const int scale=32/bitmap.width;for(int y=0;y<32;++y)for(int x=0;x<32;++x)require(gfx::geta(surface->getPixel(x,y))==(bitmap.pixels[std::size_t(y/scale)*bitmap.width+x/scale]>>24),"Large original alpha was cropped or resampled");++variants;}
 require(variants==29,"Not all actual legacy large variants checked");
 e.setToolRailSide(0,false);e.refresh();auto button=e.toolRail_[0];require(bool(button->toolRailShortcut)&&!button->toolRailShortcut().empty(),"Large mode lacks native shortcut badge");const auto shortcut=tool_icon_size::shortcuts.at("pencil");e.shortcutBindings_[shortcut]={"Ctrl+Alt+F8"};button->icon="tool-pencil-normal";button->hover();require(e.status_.find(U"Ctrl+Alt+F8")!=std::u32string::npos,"Clipped large shortcut lacks full hover explanation");e.shortcutBindings_=savedBindings;
 // Overflow on both axes keeps the final group reachable in large mode.
 const auto bounds=e.bounds();for(int edge=0;edge<4;++edge){e.setBounds(edge>=2?gfx::Rect(0,0,240,960):gfx::Rect(0,0,1280,360));e.setToolRailSide(edge,false);e.layoutToolRail();const auto geometry=Editor::Layout::rail(uiLogical(e.clientBounds()),edge,int(e.toolRail_.size()));require(geometry.overflow&&e.railScrollBar_->isVisible(),"Large tool overflow missing scrollbar");e.railScrollBar_->changed(100000);const auto last=e.toolRail_.back()->bounds(),view=e.toDisplay(geometry.viewport);require(edge>=2?last.x2()==view.x2():last.y2()==view.y2(),"Last large tool group unreachable");}e.setBounds(bounds);e.refresh();
 require(e.currentDocument().canvasPixels()==pixels&&e.currentDocument().historyPosition()==history&&e.currentDocument().revision()==revision,"Tool size changed artwork/history");std::ofstream(output/"passed.txt")<<"29 actual legacy large SVG variants; live size setting/Cancel/Apply/persistence; both sizes all4 edges/flyouts/retained controls/overflow; exact32px alpha; shortcuts and unrelated control/document isolation passed";
}

void ThemeController::smokeScale(Editor& e){
 auto require=[](bool value,const char* why){if(!value)throw std::runtime_error(why);};
 e.smoke_=true;e.homeOpen_=false;e.documentOpen_=true;e.pending_=Editor::Pending::None;
 const auto saved=e.runtimePreferences_;const auto bounds=e.bounds();auto controller=get(e);auto& c=*controller;
 struct Restore{std::function<void()> fn;~Restore(){fn();}}restore{[&]{if(e.pending_==Editor::Pending::Preferences)e.resolve(false);e.runtimePreferences_=saved;c.appearance();e.setBounds(bounds);e.refresh();}};
 e.runtimePreferences_.set("general.toolIconScale.Select","0");e.runtimePreferences_.set("general.uiScale.Select","4");e.refresh();require(uiScale==2,"Default interface factor differs from2");
 e.replaceDocumentForSmoke(Document(64,48));e.ensureProjects();const auto first=e.activeSession_;
 e.addProject(Document(40,32));const auto second=e.activeSession_;e.activateProject(0);
 e.setCanvasZoom(e.canvasViewport().center(),4);e.currentView().rotation={33,true,false};e.refresh();
 const auto pixels=e.currentDocument().canvasPixels();const auto history=e.currentDocument().historyPosition(),revision=e.currentDocument().revision();
 auto control=[&]{for(std::size_t i=0;i<preferences::catalog().size();++i)if(std::string(preferences::catalog()[i].id)=="general.uiScale.Select")return dynamic_cast<PixelDropdown*>(e.preferenceRows_[i]);return static_cast<PixelDropdown*>(nullptr);};
 auto center=[&]{return e.canvasDocumentPoint(e.canvasViewport().center());};
 const auto output=e.assets_.parent_path()/"interface-scale-owned";std::filesystem::create_directories(output);std::ofstream(output/"test-owned.marker")<<"native integer UI scale diagnostic";
 auto frame=[&](const char* name){std::vector<ui::Widget*> widgets{&e};for(std::size_t i=0;i<widgets.size();++i){auto widget=widgets[i];if(!widget->isVisible())continue;for(auto child:widget->children())widgets.push_back(child);const auto visible=widget->bounds()&e.bounds();if(visible.isEmpty())continue;ui::PaintMessage message(0,visible);widget->sendMessage(&message);}auto previous=app_luminance::compositionObserver;app_luminance::compositionObserver=[&](os::Surface* surface){writeSmokeFrame(surface,output/name);};try{e.display()->dirtyRect(e.display()->bounds());e.display()->flipDisplay();}catch(...){app_luminance::compositionObserver=previous;throw;}app_luminance::compositionObserver=previous;};
 e.setBounds({7,11,1200,900});e.refresh();
 // Chrome changes must preserve the document point beneath the viewport center,
 // physical artwork scale, other sessions, preview zoom and original view-v1 units.
 for(int edge=0;edge<4;++edge){e.setToolRailSide(edge,false);e.refresh();
  for(int index:{1,4}){
   e.showPreferences();e.preferenceTabs_[0]->Click();auto select=control();require(select&&select->isEnabled(),"UI scale setting unavailable");
   const auto before=center();const auto canvas=e.currentView().canvas;const auto zoom=e.currentView().zoom;const auto inactiveZoom=second->view.zoom;
   const auto preview=e.previewPanel_?e.previewPanel_->previewZoom():0.;
   const int accepted=e.runtimePreferences_.index("general.uiScale.Select");select->setSelectedIndex(index,true);
   require(uiScale==(index==1?1:2)&&e.runtimePreferences_.index("general.uiScale.Select")==accepted,"Scale draft did not preview independently");
   const auto after=center();require(std::hypot(before.x-after.x,before.y-after.y)*e.canvasScale()<=std::sqrt(.5)+1e-7,("Interface factor displaced rotated viewport center edge="+std::to_string(edge)+" index="+std::to_string(index)+" before="+std::to_string(before.x)+","+std::to_string(before.y)+" after="+std::to_string(after.x)+","+std::to_string(after.y)+" canvas="+std::to_string(canvas.x)+","+std::to_string(canvas.y)+" ->"+std::to_string(e.currentView().canvas.x)+","+std::to_string(e.currentView().canvas.y)).c_str());
   require(e.currentView().zoom==zoom&&second->view.zoom==inactiveZoom&&e.canvasScale()==zoom*canvasBackingScale&&e.currentView().canvas.size()==canvas.size(),"Interface factor changed canvas physical scale or another session zoom");
   require(e.currentView().rotation.degrees==33&&e.currentView().rotation.mirrorX&&!e.currentView().rotation.mirrorY,"Interface factor changed rotation/mirror");
   require(!e.previewPanel_||e.previewPanel_->previewZoom()==preview,"Interface factor changed preview artwork zoom");
   const auto origin=e.bounds().origin();require(uiLocalPoint(origin+gfx::Point(13*uiScale+uiScale-1,17*uiScale+uiScale-1),origin)==gfx::Point(13,17),"Odd-origin physical input mapping");
   for(auto button:e.toolRail_)require(button->bounds().w==15*uiScale&&button->bounds().h==16*uiScale,"Tool rail did not reflow at integer scale");
   const auto fraction=select->selectedIndex();for(int unavailable:{0,2,3}){select->setSelectedIndex(unavailable,true);require(select->selectedIndex()==fraction,"Fractional native interface scale activated");}
   require(e.applyPreferences(),"Interface scale Apply failed");e.resolve(false);require(uiScale==(index==1?1:2)&&e.runtimePreferences_.index("general.uiScale.Select")==index,"Applied scale lost on close");
   std::istringstream persisted(e.runtimePreferences_.encode());require(preferences::RuntimeSettings::decode(persisted).index("general.uiScale.Select")==index,"Interface factor persistence roundtrip");
   if(edge==0)frame(index==1?"one.bmp":"two.bmp");
  }
 }
 // Cancel and Apply rebasing use the same appearance lifecycle as themes/reset.
 e.showPreferences();e.preferenceTabs_[0]->Click();control()->setSelectedIndex(1,true);e.resolve(false);require(uiScale==2&&e.runtimePreferences_.index("general.uiScale.Select")==4,"Scale Cancel did not restore accepted factor");
 e.showPreferences();e.preferenceTabs_[0]->Click();control()->setSelectedIndex(1,true);require(e.applyPreferences(),"Scale Apply rebase failed");control()->setSelectedIndex(4,true);e.resolve(false);require(uiScale==1&&e.runtimePreferences_.index("general.uiScale.Select")==1,"Cancel discarded previously applied factor");
 // Actual public zoom operations retain the same physical ratio at either UI factor.
 for(int index:{4,1}){e.runtimePreferences_.set("general.uiScale.Select",std::to_string(index));e.refresh();const auto at=e.canvasViewport().center();const auto before=e.canvasDocumentPoint(at);e.setCanvasZoom(at,3);const auto after=e.canvasDocumentPoint(at);require(e.currentView().zoom==3&&e.canvasScale()==6&&std::abs(before.x-after.x)<.3&&std::abs(before.y-after.y)<.3,"Native public zoom anchor or factor changed with interface scale");e.fitCanvas();require(e.currentView().canvas.w==int(e.currentDocument().width()*e.canvasScale()),"Fit uses interface factor as artwork zoom");}
 require(e.currentDocument().canvasPixels()==pixels&&e.currentDocument().historyPosition()==history&&e.currentDocument().revision()==revision,"Interface scaling changed artwork/history");
 // Exercise real pointer mapping after each factor, then restore artwork with Undo.
 e.currentView().rotation={};e.currentTools().brushDynamics={};e.currentTools().pencilImageBrush.reset();e.currentTools().brushProfiles[0]={1,100,BrushShape::Square};e.commands_[1]->Click();e.ink_=0xff123456;
 for(int index:{4,1}){e.runtimePreferences_.set("general.uiScale.Select",std::to_string(index));e.refresh();e.setCanvasZoom(e.canvasViewport().center(),4);const auto p=e.canvasDocumentToDisplay({10.25,8.25});e.requestFocus();
  ui::MouseMessage down(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,p),up(ui::kMouseUpMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,p);e.onProcessMessage(&down);e.onProcessMessage(&up);
  require(e.currentDocument().canvasPixels()[8*64+10]==0xff123456,"Interface factor changed actual native paint target");e.currentDocument().undo();require(e.currentDocument().canvasPixels()==pixels,"Scale pointer diagnostic Undo did not restore artwork");
 }
 std::ofstream(output/"passed.txt")<<"Actual native100/200 preference preview/Cancel/Apply rebase/persistence, fractional rejection, four rail sides, physical canvas zoom/rotated mirrored center, inactive session zoom, preview zoom, odd origin and artwork/history isolation passed";
}

}
