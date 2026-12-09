#include "editor.h"
#include "outline_settings_json.h"
#include "recent_projects_pane.h"
#include "lua_script_service.h"
#include "modifier_brush_preview.h"
#include "native_pointer_frame.h"
#include "native_repaint_profile.h"
#include "brush_preference_write.h"
#include "selection_property_transform.h"
#include "dropdown_pixel_previews.h"
#include "tool_brush_profiles.h"
#include "ink_preferences.h"
#include "tool_rail_memory.h"
#include "symmetry_axis_hit.h"
#include "native_ui_content_motion.h"
#include "native_control_motion.h"
#include "native_app_luminance.h"
#include "ui_frame_capture.h"
#include "native_ui_motion_layers.h"
#include <winrt/Windows.Data.Json.h>
#include "native_tool_rail_grip.h"
#include "editor_theme.h"
#include "native_extension_bridge.h"
#include "editor_canvas_references.h"
#include "native_global_color_drag.h"
#include "native_canvas_color_sampling.h"
#include "eyedropper_lens.h"
#include "eyedropper_quick_select.h"
#include "shortcut_input.h"
#include "include/effects/SkImageFilters.h"
#include "recent_export_paths.h"
#include "palette_layout.h"
#include "legacy_tools.h"
#include "background_preset_library.h"
#include "selection_pattern_brush.h"
#include "home_banner_pane.h"
#include "home_language_dialog.h"
#include "ui/fit_bounds.h"
#include "tool_property_popup.h"
#include "preview_panel.h"
#include "floating_column_surface.h"
#include "dialog_background.h"
#include "gradient_stops_track.h"
#include "interaction_profile.h"
#include "brush_library_delete_dialog.h"
#include "modal_shade.h"
#include "fill_pattern_settings_dialog.h"
#include "latest_task_queue.h"
#include "ui/property.h"
#include <mmdeviceapi.h>
#include <audioclient.h>

namespace moon::editor {
std::vector<std::vector<HelpPane::Block>> readUsageTips(const std::filesystem::path&,bool);


namespace {
constexpr const char32_t* airbrushFieldKeys[]{U"toolOptions.airbrushScatterRadius",U"toolOptions.airbrushParticleRadius",U"toolOptions.brushRotation",U"toolOptions.airbrushDensity",U"toolOptions.airbrushInterval"};
constexpr const char32_t* airbrushHintKeys[]{U"toolOptions.airbrushScatterRadiusHint",U"toolOptions.airbrushParticleRadiusHint",U"toolOptions.brushRotationValue",U"toolOptions.airbrushDensityHint",U"toolOptions.airbrushIntervalHint"};
std::u32string railToolText(Editor& editor,const std::string& id,bool group=false){
 auto text=preferenceMessage(editor,unicodeText("native.tool."+id+".label"))+U"\n"+preferenceMessage(editor,unicodeText("native.tool."+id+".description"));if(group)text+=U"\n"+preferenceMessage(editor,U"native.tool.groupHint");
 std::u32string bindings;const auto shortcut=tool_icon_size::shortcuts.find(id);if(shortcut!=tool_icon_size::shortcuts.end())for(const auto& key:shortcuts::forId(editor.shortcutBindings_,shortcut->second)){if(!bindings.empty())bindings+=U" / ";bindings+=unicodeText(key);}if(bindings.empty())bindings=preferenceMessage(editor,U"common.unset");auto hint=preferenceMessage(editor,U"tools.shortcut");const auto token=hint.find(U"{shortcut}");if(token!=std::u32string::npos)hint.replace(token,10,bindings);return text+U"\n"+hint;
}
struct ToolRailMemory final:ui::Property {rail::Memory values;bool readable=true;ToolRailMemory():ui::Property("moonsprite.tool-rail-memory"){};};
std::shared_ptr<ToolRailMemory> railMemory(ui::Widget& owner){return std::dynamic_pointer_cast<ToolRailMemory>(owner.getProperty("moonsprite.tool-rail-memory"));}
struct EyedropperToolControls final:ui::Property {
 PixelButton* label=nullptr;
 EyedropperToolControls():ui::Property("moonsprite.eyedropper-tool-controls"){}
};
std::shared_ptr<EyedropperToolControls> eyedropperToolControls(ui::Widget& owner){return std::dynamic_pointer_cast<EyedropperToolControls>(owner.getProperty("moonsprite.eyedropper-tool-controls"));}
struct HandToolControls final:ui::Property {
 std::array<PixelButton*,3> buttons{};
 HandToolControls():ui::Property("moonsprite.hand-tool-controls"){}
};
std::shared_ptr<HandToolControls> handToolControls(ui::Widget& owner){
 return std::dynamic_pointer_cast<HandToolControls>(owner.getProperty("moonsprite.hand-tool-controls"));
}
struct ZoomToolControls final:ui::Property {
 PixelEntry* percentage=nullptr;
 std::array<PixelButton*,4> presets{};
 ZoomToolControls():ui::Property("moonsprite.zoom-tool-controls"){}
};
std::shared_ptr<ZoomToolControls> zoomToolControls(ui::Widget& owner){return std::dynamic_pointer_cast<ZoomToolControls>(owner.getProperty("moonsprite.zoom-tool-controls"));}
struct RotationToolControls final:ui::Property {
 PixelEntry* angle=nullptr;PixelButton *label=nullptr,*reset=nullptr;double displayed=INFINITY;
 std::array<PixelButton*,4> presets{};
 RotationToolControls():ui::Property("moonsprite.rotation-tool-controls"){}
};
std::shared_ptr<RotationToolControls> rotationToolControls(ui::Widget& owner){return std::dynamic_pointer_cast<RotationToolControls>(owner.getProperty("moonsprite.rotation-tool-controls"));}
struct SelectionPropertyControls final:ui::Property {
 PixelEntry* shear=nullptr;PixelButton* ratioButton=nullptr;PixelButton* algorithmLabel=nullptr;std::array<PixelButton*,6> labels{};
 struct Session {std::optional<double> ratio;std::uint64_t revision=0;bool floating=false;};std::map<std::uint64_t,Session> sessions;std::optional<double> ratio;std::uint64_t identity=0,revision=0;bool floating=false;
 SelectionPropertyControls():ui::Property("moonsprite.selection-property-controls"){}
};
std::shared_ptr<SelectionPropertyControls> selectionPropertyControls(ui::Widget& owner){return std::dynamic_pointer_cast<SelectionPropertyControls>(owner.getProperty("moonsprite.selection-property-controls"));}
}

void closeTemporaryColumn(Editor&);
namespace {
// HomeWorkspace home-steam-card: original title, logo, description and action.
std::vector<std::u32string> homeSteamLines(const PixelFont& font,int width,const std::u32string& text){
 std::vector<std::u32string> rows;std::u32string line;
 for(auto ch:text){if(ch==U'\n'||(!line.empty()&&font.measure(line+ch)>std::max(1,width))){rows.push_back(line);line.clear();if(ch==U'\n')continue;}line+=ch;}
 if(!line.empty())rows.push_back(line);return rows;
}
struct HomeSteamLayout {
 static constexpr int headerHeight=20;
 int actionHeight,height;
 HomeSteamLayout(const PixelFont& font,int width,const std::u32string& action){
  actionHeight=std::max(textControlHeight,int(homeSteamLines(font,width-4*UiSpacing::group,action).size())*12+8);
  height=2*UiSpacing::group+headerHeight+UiSpacing::related+actionHeight;
 }
};
class HomeTipsPanel final:public PixelButton {
 struct PaintedLine {std::u32string text;int y;bool primary;};
 struct Layout {int width=0,height=0;std::vector<PaintedLine> lines;};
 const std::filesystem::path file_;
 std::vector<HelpPane::Block> paragraphs_;
 std::array<Layout,2> layouts_;
 int language_=-1;
 bool entered_=false;
 std::size_t entry_=0;
 bool systemFont_=false;
 int active_=0;
 gfx::Rect card_;
 void reload(bool english){
  paragraphs_.clear();
  auto tips=readUsageTips(file_,english);
  if(!tips.empty())paragraphs_=std::move(tips[entry_%tips.size()]);
  else paragraphs_.push_back({english?U"Could not read the tips document.":U"无法读取使用技巧文档。"});
  layouts_={};
 }
public:
 HomeTipsPanel(const PixelFont& font,const Skin& skin,std::filesystem::path file,std::function<void()> open)
  :PixelButton(font,skin,U"",std::move(open)),file_(std::move(file)){
  setId("home-software-tips");
  setTransparent(true);
 }
 void sync(bool shown,bool english){
  if(!shown){language_=-1;setVisible(false);return;}
  if(language_<0){
   if(entered_)++entry_;
   entered_=true;
  }
  if(language_!=int(english)){language_=english;reload(english);}
  const bool system=usesUiSystemFont();
  if(systemFont_!=system){systemFont_=system;layouts_={};}
 }
 std::u32string currentTitle()const{return !paragraphs_.empty()&&paragraphs_.front().heading?paragraphs_.front().text:U"";}
 int height(int width,bool narrow){
  auto& layout=layouts_[narrow];
  if(layout.width==width)return layout.height;
  layout={};layout.width=width;
  int y=UiSpacing::group;
  for(std::size_t i=0;i<paragraphs_.size();++i){
   const auto& paragraph=paragraphs_[i];
   for(auto& line:homeSteamLines(font_,width-2*UiSpacing::group,paragraph.text)){
    layout.lines.push_back({std::move(line),y,!paragraph.heading});
    y+=12;
   }
   if(i+1<paragraphs_.size())y+=paragraph.heading?UiSpacing::related:UiSpacing::group;
  }
  return layout.height=y+UiSpacing::group;
 }
 void place(const gfx::Rect& physical,const gfx::Rect& viewport,bool shown,bool narrow){
  const auto clipped=physical&viewport;
  card_=physical;card_.offset(-clipped.origin());
  active_=narrow;
  setBounds(clipped);
  setVisible(shown&&!clipped.isEmpty());
  if(isVisible())invalidate();
 }
 void onPaint(ui::PaintEvent& event)override{
  auto& g=*event.graphics();
  UiPaintScale scale(g);
  const auto card=uiLogical(card_);
  const auto viewport=uiLogical(clientBounds());
  g.fillRect(skin_["panel"],card);
  const char* material=isEnabled()&&isSelected()?"button.pressed":
   isEnabled()&&(hasMouse()||hasFocus())?"button.hover":"panel_outer";
  skin_.draw(g,material,card);
  for(const auto& line:layouts_[active_].lines){
   const int y=card.y+line.y;
   if(y+12>viewport.y&&y<viewport.y2())
    font_.draw(g,line.text,card.x+UiSpacing::group,y,skin_[line.primary&&isEnabled()?"text":"muted"]);
  }
 }
};
constexpr int homeEntryHeight=38;
constexpr int homeEntryStep=homeEntryHeight-1;
constexpr int homeResourceOffset=2*homeEntryStep+homeEntryHeight+UiSpacing::group;
class HomeEntryButton final:public PixelButton {
public:
 std::u32string detail;
 HomeEntryButton(const PixelFont& font,const Skin& skin,std::function<void()> action):PixelButton(font,skin,U"",std::move(action)){}
 void onPaint(ui::PaintEvent& event)override{
  const auto title=caption;const auto glyph=icon;caption.clear();icon.clear();PixelButton::onPaint(event);caption=title;icon=glyph;
  auto& g=*event.graphics();PhysicalViewportClip clip(g,paletteViewport?std::optional<gfx::Rect>(paletteViewport().offset(-bounds().origin())):std::nullopt);UiPaintScale scale(g);const auto r=uiLogical(clientBounds());
  if(iconSkin)iconSkin->draw(g,glyph,{r.x+6,r.y+(r.h-15)/2,15,15},true);
  g.saveClip();g.clipRect({r.x+27,r.y+1,std::max(0,r.w-33),r.h-2});font_.draw(g,title,r.x+27,r.y+7,skin_["text"]);font_.draw(g,detail,r.x+27,r.y+21,skin_["muted"]);g.restoreClip();
 }
};
class HomeSteamButton:public PixelButton {
public:
 HomeSteamButton(const PixelFont& font,const Skin& skin,std::function<void()> action):PixelButton(font,skin,U"",std::move(action)){setId("home-steam-wishlist");}
 void onPaint(ui::PaintEvent& ev)override{const auto text=caption;caption.clear();PixelButton::onPaint(ev);caption=text;auto& g=*ev.graphics();PhysicalViewportClip clip(g,paletteViewport?std::optional<gfx::Rect>(paletteViewport().offset(-bounds().origin())):std::nullopt);UiPaintScale scale(g);const auto r=uiLogical(clientBounds());const auto rows=homeSteamLines(font_,r.w-12,text);int y=r.y+(r.h-int(rows.size())*12)/2;for(const auto& row:rows){font_.draw(g,row,r.x+(r.w-font_.measure(row))/2,y,skin_[isEnabled()?"text":"muted"]);y+=12;}}
 void verify()const{const auto r=uiLogical(clientBounds());const auto rows=homeSteamLines(font_,r.w-12,caption);for(const auto& row:rows)if(font_.measure(row)>r.w-12)throw std::runtime_error("Steam action text wider than content");if(int(rows.size())*12+6>r.h)throw std::runtime_error("Steam action lines taller than content");}
};
// HomeWorkspace triggerLogoSpin and CSS moon-logo-spin are an explicit action,
// independent of the passive motion preference. Keep the current native logo art.
class HomeLogoButton final:public PixelButton {
 ui::Widget& editor_;ui::Timer timer_;int clicks_=0;ui_motion::Time last_{},started_{};bool spinning_=false;
public:
 HomeLogoButton(ui::Widget& editor,const PixelFont& font,const Skin& skin):PixelButton(font,skin,U"",[this]{click();}),editor_(editor),timer_(16,this){setId("moonsprite.home-logo-action");setTransparent(true);ui_motion::WidgetState::get(*this)->repaint=[this]{damage();};timer_.Tick.connect([this]{if(!isVisible()){reset();return;}advance();damage();});}
 void damage(){auto r=bounds();r.x-=7*uiScale;r.y-=7*uiScale;r.w+=14*uiScale;r.h+=14*uiScale;editor_.invalidateRect(r);}
 void reset(){clicks_=0;last_={};spinning_=false;timer_.stop();damage();}
 void click(ui_motion::Time now=ui_motion::Clock::now()){if(!clicks_||std::chrono::duration<double,std::milli>(now-last_).count()>850)clicks_=0;++clicks_;last_=now;if(clicks_<5)return;clicks_=0;if(!spinning_){spinning_=true;started_=now;timer_.start();damage();}}
 void advance(ui_motion::Time now=ui_motion::Clock::now()){if(spinning_&&std::chrono::duration<double,std::milli>(now-started_).count()>=2000){spinning_=false;timer_.stop();}}
 bool spinning()const{return spinning_;}
 bool timerRunning()const{return timer_.isRunning();}
 double angle(ui_motion::Time now=ui_motion::Clock::now())const{if(!spinning_)return 0;const double elapsed=std::chrono::duration<double,std::milli>(now-started_).count();if(elapsed>=2000)return 0;const double t=std::fmod(std::max(0.,elapsed),760.)/760.;constexpr double times[]{0,.12,.34,.62,.84,1},degrees[]{0,18,132,256,336,360};for(int i=1;i<6;++i)if(t<=times[i])return degrees[i-1]+(degrees[i]-degrees[i-1])*(t-times[i-1])/(times[i]-times[i-1]);return 0;}
 void onPaint(ui::PaintEvent&)override{} // Editor paints the logo, including overflow.
};
// HomeWorkspace loading state uses refresh .spin, distinct from the save mask.
class HomeLoadingMotion final:public ui::Property,public std::enable_shared_from_this<HomeLoadingMotion> {
 ui::Widget& owner_;ui::Timer timer_;ui_motion::Time started_=ui_motion::Clock::now();bool active_=false,enabled_=ui_motion::level!=ui_motion::Level::Off;gfx::Rect damage_;
 explicit HomeLoadingMotion(ui::Widget& owner):ui::Property("moonsprite.home-loading-motion"),owner_(owner),timer_(100,&owner){timer_.Tick.connect([this]{if(active_&&owner_.isVisible()){gfx::Region visible;owner_.getDrawableRegion(visible,ui::Widget::kCutTopWindowsAndUseChildArea);visible&=gfx::Region(damage_);if(visible.isEmpty())timer_.stop();else owner_.invalidateRect(damage_);}else timer_.stop();});}
public:
 static auto get(ui::Widget& owner){auto value=std::dynamic_pointer_cast<HomeLoadingMotion>(owner.getProperty("moonsprite.home-loading-motion"));if(!value){value=std::shared_ptr<HomeLoadingMotion>(new HomeLoadingMotion(owner));owner.setProperty(value);const auto weak=std::weak_ptr<HomeLoadingMotion>(value);ui_motion::WidgetState::get(owner)->policyUpdates["home-loading"]=[weak]{if(auto state=weak.lock())state->policy();};}return value;}
 void policy(){const bool enabled=ui_motion::level!=ui_motion::Level::Off;if(enabled&&!enabled_)started_=ui_motion::Clock::now();enabled_=enabled;timer_.stop();if(active_&&enabled_)timer_.start();owner_.invalidateRect(damage_);}
 void sync(bool active,gfx::Rect damage){damage_=damage;if(active_!=active){active_=active;started_=ui_motion::Clock::now();}if(active_&&ui_motion::level!=ui_motion::Level::Off)timer_.start();else timer_.stop();}
 static int step(double elapsed){return int(std::floor(std::max(0.,elapsed)/100.))%8;}
 int angle()const{return ui_motion::level==ui_motion::Level::Off?0:step(std::chrono::duration<double,std::milli>(ui_motion::Clock::now()-started_).count())*45;}
 bool running()const{return timer_.isRunning();}
};
// CSS document-tab state follows the keyed document, including native reorder.
// Reuse shared materials/Value/policy/Timer; only damage targets are tab-local.
struct DocumentTabMotion final:ui::Property,public std::enable_shared_from_this<DocumentTabMotion> {
 struct Entry{std::shared_ptr<ui_motion::WidgetState> state;gfx::Rect bounds;};
 ui::Widget& owner;std::map<std::uint64_t,Entry> entries;
 explicit DocumentTabMotion(ui::Widget& widget):ui::Property("moonsprite.document-tab-motion"),owner(widget){}
 static auto get(ui::Widget& widget){auto value=std::dynamic_pointer_cast<DocumentTabMotion>(widget.getProperty("moonsprite.document-tab-motion"));if(!value){value=std::make_shared<DocumentTabMotion>(widget);widget.setProperty(value);}return value;}
 void prune(const std::set<std::uint64_t>& live){for(auto it=entries.begin();it!=entries.end();)if(!live.count(it->first))it=entries.erase(it);else ++it;}
 auto state(std::uint64_t id,gfx::Rect bounds){auto& entry=entries[id];if(!entry.state){entry.state=ui_motion::WidgetState::create(owner);const auto weak=weak_from_this();entry.state->repaint=[weak,id]{if(auto live=weak.lock())if(auto at=live->entries.find(id);at!=live->entries.end())live->owner.invalidateRect(at->second.bounds);};}entry.bounds=bounds;return entry.state;}
};
// Legacy magnifier pending RAF sample and source-region cache, owned by the editor.
struct EyedropperLensWork final:ui::Property {
 bool pending=false,rendering=false,cached=false;
 gfx::Point pointer;Pixel sampled=0;
 std::uint64_t identity=0,revision=0,previewRevision=0,renders=0,reads=0;
 std::string frame,layer,mask;EyedropperSource source=EyedropperSource::Composite;
 int x=0,y=0;std::vector<Pixel> pixels;
 bool quickActive=false,quickSuppressed=false;
 std::uint64_t quickOwner=0;
 std::optional<Pixel> quickOriginal,quickColor;
 EyedropperLensWork():ui::Property("moonsprite.eyedropper-lens-work"){}
};
struct BrushWrites final:ui::Property {
 LatestTaskQueue<BrushWrite> queue{[](auto value){return std::async(std::launch::async,[value]{writeBrushBatch(*value);});},[]{}};
 std::vector<LatestTaskQueue<BrushWrite>::Acknowledgement> acknowledgements;
 ui::Timer timer;std::function<void()> error;
 BrushWrites(ui::Widget* owner,std::function<void()> failure):ui::Property("moonsprite.brush-writes"),timer(16,owner),error(std::move(failure)){timer.Tick.connect([this]{poll(false);});}
 void poll(bool wait){if(wait)queue.waitIdle();else queue.poll();for(auto it=acknowledgements.begin();it!=acknowledgements.end();){if((*it)->wait_for(std::chrono::seconds(0))!=std::future_status::ready){++it;continue;}try{(*it)->get();}catch(const std::exception&){if(error)error();}it=acknowledgements.erase(it);}if(!queue.busy())timer.stop();}
 void enqueue(BrushWrite value){poll(false);const auto pending=queue.pendingValue(),active=queue.runningValue();const auto latest=pending?pending:active;if(latest&&latest->root==value.root&&latest->text==value.text&&latest->toolProfilesReadable==value.toolProfilesReadable&&latest->inkReadable==value.inkReadable&&latest->dynamicsReadable==value.dynamicsReadable)return;auto ack=queue.enqueue(std::make_shared<const BrushWrite>(std::move(value)));if(acknowledgements.empty()||acknowledgements.back()!=ack)acknowledgements.push_back(ack);timer.start();}
 ~BrushWrites(){timer.stop();error={};poll(true);}
};
void waitBrushWrites(const ui::Widget* owner){if(auto writes=std::dynamic_pointer_cast<BrushWrites>(owner->getProperty("moonsprite.brush-writes")))writes->poll(true);}
struct BrushSaveProfile {
 std::filesystem::path path;std::uint64_t calls=0;double total=0,maximum=0;
 BrushSaveProfile(){if(const auto value=_wgetenv(L"MOONSPRITE_INTERACTION_PROFILE")){path=value;path+=L".brush-save.tsv";}}
 ~BrushSaveProfile(){if(path.empty())return;try{std::ofstream out(path);out<<"calls\ttotal_ms\tmax_ms\n"<<calls<<'\t'<<total<<'\t'<<maximum<<'\n';}catch(...){}}
};
BrushSaveProfile& brushSaveProfile(){static BrushSaveProfile value;return value;}
struct BrushSaveScope {BrushSaveProfile& profile=brushSaveProfile();std::chrono::steady_clock::time_point start;BrushSaveScope(){if(!profile.path.empty())start=std::chrono::steady_clock::now();}~BrushSaveScope(){if(!profile.path.empty()){const auto ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();++profile.calls;profile.total+=ms;profile.maximum=std::max(profile.maximum,ms);}}};
}
std::u32string homeTipsTitleForCheck(ui::Widget& editor){
 if(auto* tips=editor.findChildT<HomeTipsPanel>("home-software-tips"))return tips->currentTitle();
 return {};
}
void verifyHomeSteamAction(ui::Widget& editor){auto button=editor.findChildT<HomeSteamButton>("home-steam-wishlist");if(!button)throw std::runtime_error("Missing Steam action");button->verify();}
// Reuse the real mounted action for the existing home-sections acceptance.
void verifyHomeLogoMotion(ui::Widget& editor,const std::filesystem::path& output){
 auto loading=HomeLoadingMotion::get(editor);const auto loadingPrior=ui_motion::level;ui_motion::configure(ui_motion::Level::Full);loading->sync(true,editor.bounds());if(!loading->running()||HomeLoadingMotion::step(99.999)!=0||HomeLoadingMotion::step(100)!=1||HomeLoadingMotion::step(799.999)!=7||HomeLoadingMotion::step(800)!=0)throw std::runtime_error("Home loading must use actual800ms steps8");ui_motion::configure(ui_motion::Level::Off);if(loading->running()||loading->angle()!=0)throw std::runtime_error("Home loading Off must stop rotation");loading->sync(false,{});if(loading->running())throw std::runtime_error("Home loading completion retained Timer");ui_motion::configure(loadingPrior);
 auto logo=editor.findChildT<HomeLogoButton>("moonsprite.home-logo-action");if(!logo)throw std::runtime_error("Actual home logo action missing");
 const auto prior=ui_motion::level;struct Restore{HomeLogoButton& logo;ui_motion::Level level;~Restore(){logo.reset();ui_motion::configure(level);}}restore{*logo,prior};
 auto require=[](bool ok,const char* why){if(!ok)throw std::runtime_error(why);};const auto start=ui_motion::Clock::now();auto at=[&](double ms){return start+std::chrono::duration_cast<ui_motion::Clock::duration>(std::chrono::duration<double,std::milli>(ms));};
 logo->reset();for(int i=0;i<4;++i)logo->click(at(i*100));require(!logo->spinning(),"Logo needs five clicks");logo->click(at(1200));require(!logo->spinning(),"Logo click gap above850ms resets count");
 logo->reset();ui_motion::configure(ui_motion::Level::Off);for(int i=0;i<5;++i)logo->Click();require(logo->spinning()&&logo->timerRunning(),"Explicit logo action must work with passive motion Off");logo->reset();for(int i=0;i<5;++i)logo->click(at(0));
 require(std::abs(logo->angle(at(91.2))-18)<.001&&std::abs(logo->angle(at(258.4))-132)<.001&&std::abs(logo->angle(at(471.2))-256)<.001&&std::abs(logo->angle(at(638.4))-336)<.001,"Logo uses actual CSS angle keyframes");
 for(int i=0;i<5;++i)logo->click(at(900));logo->advance(at(1999));require(logo->spinning(),"Repeated trigger must not shorten or restart active logo effect");logo->advance(at(2000));require(!logo->spinning()&&!logo->timerRunning(),"Logo stops after original two seconds despite repeated trigger");
 logo->reset();for(int i=0;i<5;++i)logo->click(at(i*850));require(logo->spinning(),"Logo850ms boundary remains inclusive");logo->reset();require(!logo->timerRunning(),"Logo unmount releases explicit timer");
 require(logo->isVisible()&&logo->isEnabled()&&!logo->bounds().isEmpty(),"Logo action must be reachable in actual home layout");
 const auto oldMouse=editor.manager()->getMouse();struct RestoreMouse{ui::Manager& manager;ui::Widget* prior;~RestoreMouse(){manager.setMouse(prior);}}restoreMouse{*editor.manager(),oldMouse};editor.manager()->setMouse(logo);editor.manager()->dispatchMessages();
 for(int i=0;i<5;++i){for(const auto type:{ui::kMouseDownMessage,ui::kMouseUpMessage}){auto message=new ui::MouseMessage(type,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,logo->bounds().center());message->setDisplay(editor.display());message->setRecipient(logo);editor.manager()->enqueueMessage(message);editor.manager()->dispatchMessages();}}
 require(logo->spinning(),"Actual native logo mouse clicks must reach the effect");logo->reset();
 std::filesystem::create_directories(output);auto capture=[&](const char* file){bool captured=false;const auto previous=app_luminance::compositionObserver;struct RestoreObserver{std::function<void(os::Surface*)> previous;~RestoreObserver(){app_luminance::compositionObserver=std::move(previous);}}restoreObserver{previous};app_luminance::compositionObserver=[&](os::Surface* surface){captured=true;if(previous)previous(surface);if(std::string(file)=="logo-rest.bmp"){os::SurfaceLock lock(surface);const auto r=logo->bounds();require(surface->getPixel(r.x,r.y)==surface->getPixel(r.x-1,r.y-1),"Logo transparent corner must preserve actual home background");}writeSmokeFrame(surface,output/file);};editor.manager()->invalidate();editor.manager()->flushRedraw();editor.manager()->dispatchMessages();editor.display()->dirtyRect(editor.display()->bounds());editor.display()->flipDisplay();require(captured,"Logo actual display capture missing");};
 capture("logo-rest.bmp");const auto renderStart=ui_motion::Clock::now()-std::chrono::milliseconds(300);for(int i=0;i<5;++i)logo->click(renderStart);capture("logo-spin.bmp");logo->reset();

}
bool Editor::isToolAvailableForSession(const char* id) const {
  if(!documentOpen_ || pending_!=Pending::None) return false;
  std::string raw=id ? id : "";
  const auto dot=raw.find('.');
  const std::string s=dot==std::string::npos?raw:raw.substr(0,dot);
  if(s=="move"||s=="selection"||s=="shape"||s=="line"||s=="fill") {
    // Rail child ids are canonicalized before applying the legacy session matrix.
  }
  std::vector<std::string> selected=currentDocument().selectedDirectLayerIds();
  if(selected.empty() && !currentDocument().layer().id.empty()) selected.push_back(currentDocument().layer().id);
  bool special=false,text=false,tilemap=false,freeTile=false;
  for(const auto& layer:currentDocument().timeline().state().layers) {
    if(std::find(selected.begin(),selected.end(),layer.id)==selected.end()) continue;
    if(!layer.kind.empty()) special=true;
    if(layer.kind=="text") text=true;
    if(layer.kind=="tilemap") tilemap=true;
    if(layer.kind=="free-tile") freeTile=true;
  }
  if(s=="magic-eraser" && special) return false;
  if(!currentDocument().activeMaskId().empty()) return true;
  if(currentDocument().hasSelectedGroups()) return s=="move"||s=="hand"||s=="zoom"||s=="rotate";
  if(text) return s=="text"||s=="move"||s=="eyedropper"||s=="hand"||s=="zoom"||s=="rotate";
  if(tilemap && currentDocument().tilemapMode()==tiles::Mode::Paint)
    return s=="pencil"||s=="eraser"||s=="selection"||s=="move"||s=="eyedropper"||s=="hand"||s=="zoom"||s=="rotate";
  if(freeTile) return (s=="selection"&&!currentDocument().freeTilePaintMode())||((raw=="fill"||raw=="fill.bucket"||raw=="fill.gradient"||s=="shape"||s=="line"||s=="airbrush")&&!currentDocument().freeTilePaintMode()&&currentDocument().layer().freeTiles&&!currentDocument().layer().freeTiles->sources.empty())||s=="hand"||s=="zoom"||s=="rotate"||s=="eyedropper"||((raw=="move"||raw=="move.move")&&currentDocument().freeTileInstanceView())||((currentDocument().freeTilePaintMode()||(currentDocument().layer().freeTiles&&!currentDocument().layer().freeTiles->sources.empty()))&&(s=="pencil"||s=="eraser"));
  if(special) return true;
  if(s=="eyedropper") return true;
  return currentDocument().rasterToolsAvailable()||s=="zoom"||s=="move"||s=="hand"||s=="rotate";
}void Editor::loadMagicEraserPreferences(){waitBrushWrites(this);
 try{const auto preferenceRoot=smoke_&&workspacePresetTestDirectory_?*workspacePresetTestDirectory_:palettePreferencePath().parent_path();BrushPreferenceReadScope readScope(preferenceRoot);
 const auto path=smoke_&&workspacePresetTestDirectory_?*workspacePresetTestDirectory_:palettePreferencePath().parent_path();std::ifstream in(path/"magic-eraser-options.txt");int contiguous,tolerance,gap,threshold;if(in>>contiguous>>tolerance>>gap>>threshold){currentTools().magicEraserContiguous=contiguous!=0;currentTools().wandOptions.tolerance=std::clamp(tolerance,0,255);currentTools().wandOptions.gapClosing=gap!=0;currentTools().wandOptions.gapThreshold=std::clamp(threshold,1,16);}
 }catch(const std::exception& e){status_=U"工具偏好恢复失败，原记录已保留："+unicodeText(e.what());}
}
void Editor::smokeFillPatternSettings(){
 smoke_=true;homeOpen_=false;documentOpen_=true;replaceDocumentForSmoke(Document(8,8));pending_=Pending::None;useFillTool();const auto original=currentTools().fillPattern;const auto originalDirectory=workspacePresetTestDirectory_;const auto testDirectory=assets_.parent_path()/"pattern-dialog-test-owned"/(std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64()));std::filesystem::create_directories(testDirectory);workspacePresetTestDirectory_=testDirectory;
 struct Restore{std::function<void()> fn;~Restore(){fn();}}restore{[&]{currentTools().fillPattern=original;workspacePresetTestDirectory_=originalDirectory;refresh();}};
 auto require=[](bool value,const char* reason){if(!value)throw std::runtime_error(reason);};auto values=[](const PatternSettings& s){return std::array<int,9>{s.randomDensity,s.randomCount,s.randomSpacing,int(s.randomOverlap),s.regularCount,s.regularSpacingX,s.regularSpacingY,int(s.regularOverlap),s.regularRowOffset};};
 currentTools().fillPattern.mode=PatternMode::Random;currentTools().fillPattern.paintMode=PatternPaintMode::Source;currentTools().fillPattern.settings={};currentTools().fillPattern.settings.regularCount=8;currentTools().fillPattern.settings.regularSpacingX=7;currentTools().fillPattern.settings.regularSpacingY=9;currentTools().fillPattern.settings.regularOverlap=true;currentTools().fillPattern.settings.regularRowOffset=11;const auto baseline=currentTools().fillPattern.settings;const auto pixels=currentDocument().canvasPixels();const auto history=currentDocument().historyPosition();
 const int savedLocale=runtimePreferences_.index("general.language.Select");for(int locale=0;locale<9;++locale){runtimePreferences_.set("general.language.Select",std::to_string(locale));for(auto mode:{PatternMode::Random,PatternMode::Regular}){currentTools().fillPattern.mode=mode;showFillPatternSettings(locale==0?14:15);require(values(currentTools().fillPattern.settings)==values(baseline),"Pattern localized cancel changed settings");}}runtimePreferences_.set("general.language.Select",std::to_string(savedLocale));currentTools().fillPattern.mode=PatternMode::Random;
 for(int cancel:{0,6,7,10}){showFillPatternSettings(cancel);require(values(currentTools().fillPattern.settings)==values(baseline)&&!std::filesystem::exists(testDirectory/"fill-pattern-options.txt"),"Pattern Cancel Escape header-close discard draft and do not persist");}
 showFillPatternSettings(8);require(currentTools().fillPattern.settings.randomDensity==37&&currentTools().fillPattern.settings.randomCount==0&&currentTools().fillPattern.settings.regularCount==8&&currentTools().fillPattern.settings.regularRowOffset==11,"Pattern Enter commits only active random fields");const auto saved=currentTools().fillPattern.settings;currentTools().fillPattern.settings={};currentTools().fillPattern.mode=PatternMode::Default;currentTools().fillPattern.paintMode=PatternPaintMode::Paint;loadFillPatternPreferences();require(values(currentTools().fillPattern.settings)==values(saved)&&currentTools().fillPattern.mode==PatternMode::Random&&currentTools().fillPattern.paintMode==PatternPaintMode::Source,"Pattern accepted settings/mode/sampling restore from isolated preferences");
 showFillPatternSettings(2);require(currentTools().fillPattern.settings.randomCount==17&&currentTools().fillPattern.settings.randomDensity==37,"Pattern target count toggles preserve dormant density/count");currentTools().fillPattern.settings.randomSpacing=12;currentTools().fillPattern.settings.randomOverlap=true;showFillPatternSettings(3);require(currentTools().fillPattern.settings.randomOverlap&&currentTools().fillPattern.settings.randomSpacing==0,"Pattern random overlap conflict normalization and zero gap apply");const auto randomBeforeRegular=values(currentTools().fillPattern.settings);
 currentTools().fillPattern.mode=PatternMode::Regular;currentTools().fillPattern.settings.regularOverlap=true;currentTools().fillPattern.settings.regularSpacingX=-8;currentTools().fillPattern.settings.regularSpacingY=-3;showFillPatternSettings(4);require(!currentTools().fillPattern.settings.regularOverlap&&currentTools().fillPattern.settings.regularSpacingX==0&&currentTools().fillPattern.settings.regularSpacingY==0&&currentTools().fillPattern.settings.regularRowOffset==0&&currentTools().fillPattern.settings.randomCount==randomBeforeRegular[1],"Pattern disabling regular overlap clears negatives/row offset without random changes");showFillPatternSettings(5);require(currentTools().fillPattern.settings.regularCount==0&&currentTools().fillPattern.settings.regularSpacingX==0&&currentTools().fillPattern.settings.regularSpacingY==0&&currentTools().fillPattern.settings.randomDensity==randomBeforeRegular[0]&&currentTools().fillPattern.settings.randomCount==randomBeforeRegular[1],"Pattern Reset applies current mode only and restores automatic count");showFillPatternSettings(9);require(currentTools().fillPattern.settings.regularSpacingX==13,"Pattern Enter commits current unblurred arithmetic spacing field before redisplay");

 const auto beforePresets=values(currentTools().fillPattern.settings);const FillPatternPresetStore presets(testDirectory);showFillPatternSettings(11);require(values(currentTools().fillPattern.settings)==beforePresets&&presets.load().size()==1,"Pattern library saves immediately while parent cancellation discards parameter draft");showFillPatternSettings(12);require(values(currentTools().fillPattern.settings)==beforePresets&&presets.load().empty(),"Pattern preset update and confirmed deletion persist independently of parent cancellation");
 const std::string future="{\"version\":2,\"presets\":[]}";{std::ofstream out(presets.path(),std::ios::binary);out<<future;}showFillPatternSettings(13);auto readPresetFile=[&]{std::ifstream in(presets.path(),std::ios::binary);std::ostringstream text;text<<in.rdbuf();return text.str();};require(readPresetFile()==future&&values(currentTools().fillPattern.settings)==beforePresets,"Pattern unreadable library survives failed UI save and parent cancellation");bool refused=false;try{presets.remove("missing");}catch(const std::exception&){refused=true;}require(refused&&readPresetFile()==future,"Pattern unreadable library cannot be overwritten through delete");
 require(currentDocument().canvasPixels()==pixels&&currentDocument().historyPosition()==history&&!currentDocument().dirty(),"Pattern property transactions do not edit image or history");
 {std::ofstream invalid(testDirectory/"fill-pattern-options.txt");invalid<<"1 1 0 37 broken";}const auto beforeBad=currentTools().fillPattern.settings;loadFillPatternPreferences();require(values(currentTools().fillPattern.settings)==values(beforeBad)&&currentTools().fillPattern.mode==PatternMode::Regular,"Malformed pattern preferences cannot partially change live parameters");
}
void Editor::loadFillPatternPreferences(){waitBrushWrites(this);
 try{const auto preferenceRoot=smoke_&&workspacePresetTestDirectory_?*workspacePresetTestDirectory_:palettePreferencePath().parent_path();BrushPreferenceReadScope readScope(preferenceRoot);
 {const auto directory=smoke_&&workspacePresetTestDirectory_?*workspacePresetTestDirectory_:palettePreferencePath().parent_path();std::ifstream modes(directory/"image-brush-modes.txt");if(modes){int version,pencil,eraser;if((modes>>version>>pencil>>eraser)&&version==1&&pencil>=0&&pencil<=2&&eraser>=0&&eraser<=2&&(modes>>std::ws).eof()){currentTools().brushProfiles[0].imagePaintMode=PatternPaintMode(pencil);currentTools().brushProfiles[1].imagePaintMode=PatternPaintMode(eraser);}else status_=U"图像笔刷模式偏好读取失败，保留当前模式";}}

 const auto directory=smoke_&&workspacePresetTestDirectory_?*workspacePresetTestDirectory_:palettePreferencePath().parent_path();std::ifstream in(directory/"fill-pattern-options.txt");int version,mode,paint,randomOverlap,regularOverlap;PatternSettings settings;
 if(!(in>>version>>mode>>paint>>settings.randomDensity>>settings.randomCount>>settings.randomSpacing>>randomOverlap>>settings.regularCount>>settings.regularSpacingX>>settings.regularSpacingY>>regularOverlap>>settings.regularRowOffset)||version!=1)return;
 settings.randomDensity=std::clamp(settings.randomDensity,0,1000);settings.randomCount=std::clamp(settings.randomCount,0,100000);settings.randomSpacing=std::clamp(settings.randomSpacing,0,4096);settings.randomOverlap=randomOverlap!=0;settings.regularCount=std::clamp(settings.regularCount,0,100000);settings.regularSpacingX=std::clamp(settings.regularSpacingX,-4096,4096);settings.regularSpacingY=std::clamp(settings.regularSpacingY,-4096,4096);settings.regularOverlap=regularOverlap!=0;settings.regularRowOffset=std::clamp(settings.regularRowOffset,0,100);currentTools().fillPattern.settings=settings;currentTools().fillPattern.mode=PatternMode(std::clamp(mode,0,2));currentTools().fillPattern.paintMode=PatternPaintMode(std::clamp(paint,0,2));
 }catch(const std::exception& e){status_=U"工具偏好恢复失败，原记录已保留："+unicodeText(e.what());}
}
void Editor::showFillPatternSettings(int verify){
 if(currentTools().fillPattern.mode==PatternMode::Default||currentDocument().active())return;
 configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));const auto identity=currentDocument().identity();const auto mode=currentTools().fillPattern.mode;PixelEntry* rangeOwner=nullptr;FillPatternSettingsDialog* owner=nullptr;
 auto updateHotRegion=[&]{if(!owner||!owner->display())return;gfx::Region hot;auto add=[&](const gfx::Rect& area){hot|=gfx::Region(gfx::Rect(display()->nativeWindow()->pointToScreen(area.origin()),area.size()));};add(owner->bounds());if(propertyRangePopup_&&propertyRangePopup_->isVisible())add(propertyRangePopup_->bounds());owner->setClickBehavior(ui::PopupWindow::ClickBehavior::CloseOnClickOutsideHotRegion);owner->setHotRegion(hot);};
 auto closeRange=[&]{if(propertyRangePopup_){propertyRangePopup_->closeWindow(nullptr);propertyRangePopup_.reset();}propertyRangeSlider_=nullptr;rangeOwner=nullptr;updateHotRegion();};
 auto visibleRange=[&]{return propertyRangePopup_&&propertyRangePopup_->isVisible();};
 auto syncRange=[&](PixelEntry* entry,int low,int high){if(rangeOwner!=entry||!visibleRange()||!propertyRangeSlider_)return;auto range=propertyRangeSlider_;range->minimum=low;range->maximum=high;range->percentage=entry->suffix==U"%";range->numberSuffix=entry->suffix;try{range->value=std::clamp(int(std::stod(entry->text())),low,high);}catch(const std::exception&){}range->invalidate();};
 auto openRange=[&](PixelEntry* entry,int low,int high){if(rangeOwner!=entry||!visibleRange()){showPropertyRange(entry,low,high);rangeOwner=entry;}if(propertyRangeSlider_)propertyRangeSlider_->changed=[entry](int value){auto field=static_cast<ScriptNumberEntry*>(entry);field->sync(value);if(field->changed)field->changed(value);};syncRange(entry,low,high);updateHotRegion();};
 auto ownsRangeFocus=[&](ui::Widget* target){return target&&propertyRangePopup_&&target->window()==propertyRangePopup_.get();};
 closeRange();FillPatternSettingsDialog popup(font_,skin_,toolIcons_,mode,currentTools().fillPattern.settings,(smoke_&&workspacePresetTestDirectory_?*workspacePresetTestDirectory_:palettePreferencePath().parent_path()),openRange,syncRange,closeRange,visibleRange,ownsRangeFocus,preferencesLanguage(*this));owner=&popup;popup.setDisplay(display(),false);const auto size=popup.minimumDialogSize(320*uiScale);popup.setBounds({bounds().center().x-size.w/2,bounds().center().y-size.h/2,size.w,size.h});updateHotRegion();
 struct RangeLifetime{std::function<void()> close;~RangeLifetime(){close();}}rangeLifetime{closeRange};
 ui::Timer timer(30,&popup);if(verify>=0){timer.Tick.connect([&]{timer.stop();popup.smoke(verify);});timer.start();}popup.openWindowInForeground();timer.stop();closeRange();
 if(popup.accepted()&&currentDocument().identity()==identity&&currentTools().fillPattern.mode==mode){const auto value=popup.result();auto& target=currentTools().fillPattern.settings;if(mode==PatternMode::Random){target.randomDensity=value.randomDensity;target.randomCount=value.randomCount;target.randomSpacing=value.randomSpacing;target.randomOverlap=value.randomOverlap;}else{target.regularCount=value.regularCount;target.regularSpacingX=value.regularSpacingX;target.regularSpacingY=value.regularSpacingY;target.regularOverlap=value.regularOverlap;target.regularRowOffset=value.regularRowOffset;}saveBrushPreferences();}
 requestFocus();refresh();
}

void Editor::useMagicEraserTool(){
 if(currentDocument().active()||selectionDragging_||floatingDragging_||gradientPending_)return;
 if(!currentDocument().layer().kind.empty()){status_=U"魔术橡皮擦仅支持普通像素图层及其蒙版";refresh();return;}
 useFillTool();currentTools().rotateTool=false;currentTools().magicEraserTool=true;toolRowScroll_=0;refresh();
}
bool Editor::processMagicEraserInput(ui::Message* msg){
 if(!(currentTools().fillTool&&currentTools().magicEraserTool))return false;
 if(msg->type()!=ui::kMouseDownMessage&&msg->type()!=ui::kMouseMoveMessage&&msg->type()!=ui::kMouseUpMessage)return false;
 auto mouse=static_cast<ui::MouseMessage*>(msg);
 if(magicEraserDragging_){
  if(mouse->right()){cancelStroke();return true;}
  if(msg->type()==ui::kMouseUpMessage&&mouse->button()==strokeButton_){magicEraserDragging_=false;Document::HistoryLabelScope label(currentDocument(),U"魔术橡皮擦");currentDocument().commitStroke();if(hasCapture())releaseMouse();refresh();}return true;
 }
 // Legacy canvas-pointer-down starts this one-shot gesture only for a left
 // press. Let moves and other buttons reach their normal handlers.
 if(msg->type()!=ui::kMouseDownMessage||!mouse->left())return false;
 if(spaceHeld_||currentTools().handTool||eyedropperHeld_)return false;
 if(msg->type()==ui::kMouseDownMessage&&canvasViewport().contains(mouse->position())){
  if(!mouse->left()||!canvasDocumentContains(mouse->position()))return true;
  hideTimelineSelectionGuides();paletteFocused_=false;currentDocument().clearPaletteSelection();requestFocus();currentPlayback().playing=false;strokeButton_=mouse->button();auto options=currentTools().wandOptions;options.contiguous=currentTools().magicEraserContiguous;options.gapClosing=options.contiguous&&options.gapClosing;
  try{auto point=canvasPoint(mouse->position());if(tileRepeatIdentity_==currentDocument().identity()&&currentView().tileRepeat!=repeat::Mode::Off){const auto mapped=repeat::map({double(point.x),double(point.y)},currentDocument().width(),currentDocument().height(),currentView().tileRepeat);if(!mapped)return true;point={int(mapped->local.x),int(mapped->local.y)};}magicEraserDragging_=currentDocument().eraseMatchingColor(point,options,true);if(magicEraserDragging_)captureMouse();}catch(const std::exception& e){currentDocument().cancelStroke();status_=U"魔术橡皮擦失败："+unicodeText(e.what());}refresh();return true;
 }return canvasViewport().contains(mouse->position());
}
namespace { int ditherSmokeChoice=-1; }

void Editor::useAirbrushTool(){if((currentDocument().active()&&!currentDocument().floating())||selectionDragging_||floatingDragging_)return;currentDocument().commitFloatingPaste();cancelStroke();currentTools().liquifyTool=currentTools().smoothTool=false;currentTools().liquifyReset.position.reset();currentTools().rotateTool=currentTools().textTool=currentTools().moveTool=currentTools().selectionTool=currentTools().shapeTool=currentTools().eyedropperTool=currentTools().zoomTool=currentTools().gradientTool=currentTools().fillTool=currentTools().handTool=currentTools().eraser=false;currentTools().airbrushTool=true;toolRowScroll_=0;refresh();}
void Editor::saveAirbrushPreferences(){if(smoke_&&!workspacePresetTestDirectory_)return;try{const auto path=(smoke_?*workspacePresetTestDirectory_:palettePreferencePath().parent_path())/"airbrush-options.txt";std::filesystem::create_directories(path.parent_path());std::ofstream out(path);out.exceptions(std::ios::badbit|std::ios::failbit);const auto& s=currentTools().airbrushSettings;out<<s.particleRadius<<' '<<int(s.shape)<<' '<<s.angle<<' '<<s.scatterRadius<<' '<<s.density<<' '<<s.intervalMs<<'\n';}catch(...){status_=U"喷枪参数已调整，但偏好保存失败";}}
void Editor::sprayAirbrush(){if(!airbrushDragging_||!currentDocument().strokeActive())return;std::vector<SelectionPoint> particles;generateAirbrushParticles(airbrushCenter_,currentTools().airbrushSettings,[this]{return std::generate_canonical<double,53>(airbrushRandom_);},[&](auto p){particles.push_back(p);});BrushOptions b;b.size=currentTools().airbrushSettings.particleRadius*2-1;b.shape=currentTools().airbrushSettings.shape;const auto revision=currentDocument().contentRevision();currentDocument().sprayStroke(particles,b,b.shape==BrushShape::Round?0:currentTools().airbrushSettings.angle);invalidateStrokePixels(revision);}
void Editor::createAirbrushOptions(){

 auto shape=button(U"",[this]{brushShapeMenu();});shape->hover=[this]{configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));status_=preferenceMessage(*this,U"toolOptions.airbrushParticleShape");invalidateRect(statusBounds());};shape->iconSkin=&toolIcons_;airbrushShapeButton_=shape;airbrushControls_.push_back({shape,19});
 const int lo[]={1,1,-180,1,16},hi[]={64,16,180,128,1000};
 for(int i=0;i<5;++i){auto label=button(U"",[]{});label->labelOnly=true;label->setEnabled(false);airbrushControls_.push_back({label,0});auto entry=new PixelEntry(font_,skin_);entry->numeric=true;entry->deferredNumeric=true;entry->numericMounted=[this,i]{return currentTools().airbrushTool&&(i!=2||currentTools().airbrushSettings.shape!=BrushShape::Round);};entry->numericMinimum=lo[i];entry->numericMaximum=hi[i];entry->numericValue=[this,i]{const auto& s=currentTools().airbrushSettings;const int values[]={s.scatterRadius,s.particleRadius,s.angle,s.density,s.intervalMs};return double(values[i]);};entry->suffix=i<2?U"px":i==2?U"°":i==4?U"ms":U"";addChild(entry);entry->setFixedContentWidth(entry->widthForValue(i==2?U"-180":i==4?U"1000":U"128"));airbrushFields_[i]=entry;airbrushControls_.push_back({entry,entry->contentWidth()});auto commit=[this,entry,i,low=lo[i],high=hi[i]]{try{std::size_t used;double value=std::stod(entry->text(),&used);if(used!=entry->text().size()||!std::isfinite(value))return;auto& s=currentTools().airbrushSettings;int* fields[]={&s.scatterRadius,&s.particleRadius,&s.angle,&s.density,&s.intervalMs};const int next=int(std::floor(std::clamp(value,double(low),double(high))+.5));if(i==0){setModifierBrushSize(next);return;}*fields[i]=next;saveAirbrushPreferences();}catch(...){}layoutToolOptions();invalidateRect(canvasViewport());};entry->deferredCommit=commit;entry->Change.connect(commit);entry->blur=commit;entry->accept=[this,commit]{commit();closeParameterRange();requestFocus();};entry->cancel=[this]{closeParameterRange();};entry->focus=[this,entry,low=lo[i],high=hi[i]]{openParameterRange(entry,low,high);};}
 airbrushTimer_.Tick.connect([this]{if(!airbrushDragging_||!currentDocument().strokeActive()||!hasCapture()||homeOpen_||pending_!=Pending::None){airbrushTimer_.stop();if(airbrushDragging_)cancelStroke();return;}auto now=[] {return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();};try{nextAirbrushAt_=advanceAirbrushClock(nextAirbrushAt_,now(),currentTools().airbrushSettings.intervalMs,[this]{sprayAirbrush();},now);}catch(const std::exception& e){cancelStroke();status_=unicodeText(e.what());}});
}
void Editor::layoutAirbrushOptions(){
 const auto& settings=currentTools().airbrushSettings;const int values[]={settings.scatterRadius,settings.particleRadius,settings.angle,settings.density,settings.intervalMs};const char* icons[]{"brush-round","brush-square","brush-line"};airbrushShapeButton_->icon=icons[int(settings.shape)];
 if(layerTooltips_){layerTooltips_->addTooltipFor(airbrushShapeButton_,utf8Text(preferenceMessage(*this,U"toolOptions.airbrushParticleShape")));for(int field=0;field<5;++field){const auto hint=utf8Text(preferenceMessage(*this,airbrushHintKeys[field]));layerTooltips_->addTooltipFor(airbrushFields_[field],hint);layerTooltips_->addTooltipFor(airbrushControls_[1+field*2].first,hint);}}
 int x=uiLogical(bounds()).x+workspaceLayout(uiLogical(bounds())).workX;const bool usable=pending_==Pending::None&&!currentDocument().active();
 for(std::size_t i=0;i<airbrushControls_.size();++i){auto& control=airbrushControls_[i];
  // The old airbrush row exposes brushOpacity between scatter radius and particle radius.
  // Reuse the same draft, range and profile persistence controls as the ordinary brush.
  if(i==3&&currentTools().airbrushTool){if(!brushOpacityInput_->hasFocus())brushOpacityInput_->setText(std::to_string(currentTools().brushProfiles[0].opacity));for(int index:{4,5}){auto widget=toolControls_[index].first;const int width=toolControls_[index].second;widget->setVisible(true);widget->setEnabled(usable);placePropertyControl(widget,x,width);x+=propertyControlWidth(widget,width)+uiGap;}if(layerTooltips_)layerTooltips_->addTooltipFor(brushOpacityInput_,utf8Text(preferenceMessage(*this,U"layers.opacityValue")));}
  if(i%2==1){auto label=static_cast<PixelButton*>(control.first);label->caption=preferenceMessage(*this,airbrushFieldKeys[(i-1)/2]);control.second=font_.measure(label->caption);}
  const bool radiusCaption=i==1;const bool visible=currentTools().airbrushTool&&!radiusCaption&&!(settings.shape==BrushShape::Round&&(i==5||i==6));control.first->setVisible(visible);control.first->setEnabled(usable);if(visible){placePropertyControl(control.first,x,control.second);x+=propertyControlWidth(control.first,control.second)+uiGap;}
 }
 for(int field=0;field<5;++field)if(!airbrushFields_[field]->hasFocus()&&airbrushFields_[field]->text()!=std::to_string(values[field]))airbrushFields_[field]->setText(std::to_string(values[field]));
}

std::filesystem::path Editor::recentExportPathsPath()const{return recentExportPathsPathOverride_.empty()?palettePreferencePath().parent_path()/"recent-export-paths-v1.txt":recentExportPathsPathOverride_;}

void Editor::recordRecentExportPath(const std::filesystem::path& output){if(!smoke_||!recentExportPathsPathOverride_.empty())recent_export_paths::record(recentExportPathsPath(),output.u8string());}

std::filesystem::path Editor::recentExportDirectoryPath()const{return recentExportDirectoryPathOverride_.empty()?palettePreferencePath().parent_path()/"last-export-directory-v1.txt":recentExportDirectoryPathOverride_;}

std::filesystem::path Editor::preferredExportDirectory()const{

    if(runtimePreferences_.index("files.exportLocationMode.Select")==0&&(!smoke_||!recentExportDirectoryPathOverride_.empty()))try{

      std::ifstream in(recentExportDirectoryPath());std::string header,value;std::getline(in,header);

      if(header=="MoonSprite last-export-directory 1"&&(in>>std::quoted(value))&&!value.empty()&&(in>>std::ws).eof())return std::filesystem::u8path(value);

    }catch(...){}

    return std::filesystem::u8path(runtimePreferences_.get("files.exportDirectory.Text"));

  }

void Editor::rememberExportDirectory(const std::filesystem::path& output){

    if(smoke_&&recentExportDirectoryPathOverride_.empty())return;const auto directory=output.parent_path();if(directory.empty())return;

    try{std::ostringstream out;out<<"MoonSprite last-export-directory 1\n"<<std::quoted(directory.u8string())<<'\n';auto text=out.str();std::filesystem::create_directories(recentExportDirectoryPath().parent_path());writeExportBytesAtomic(recentExportDirectoryPath(),{text.begin(),text.end()});}catch(...){/* A successful export remains successful if preferences cannot be saved. */}

  }

std::filesystem::path Editor::exportMemoryPath()const{return exportMemoryPathOverride_.empty()?palettePreferencePath().parent_path()/"document-export-settings-v1.txt":exportMemoryPathOverride_;}

std::string Editor::exportMemoryIdentity()const{

    auto path=currentPath().empty()?currentDocument().sourceFilePath():currentPath();

    if(!path.empty()){auto value=path.generic_wstring();CharLowerBuffW(value.data(),DWORD(value.size()));return "path:"+std::filesystem::path(value).generic_u8string();}

    static const auto session=std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64());

    return "id:"+session+"-"+std::to_string(currentDocument().identity());

  }

std::vector<Editor::RememberedExport> Editor::readExportMemory()const{

    std::vector<RememberedExport> result;

    try{std::ifstream in(exportMemoryPath());std::string header;std::getline(in,header);const bool version6=header=="MoonSprite document-export-settings 6",version5=version6||header=="MoonSprite document-export-settings 5",version4=version5||header=="MoonSprite document-export-settings 4",version3=version4||header=="MoonSprite document-export-settings 3",version2=version3||header=="MoonSprite document-export-settings 2";if(!version2&&header!="MoonSprite document-export-settings 1")return result;

      while(in>>std::ws&&!in.eof()){RememberedExport r;auto& p=r.settings;int direction=0;

        if(!(in>>std::quoted(r.identity)>>std::quoted(r.filename)>>std::quoted(p.name)>>p.kind>>p.format>>p.explicitRange>>p.image.scalePercent>>p.image.trim>>p.image.trimCommon>>p.image.selection>>p.image.automatic>>std::quoted(p.image.layerId)>>p.animation.scalePercent>>p.animation.frameStart>>p.animation.frameEnd>>std::quoted(p.animation.loopSectionId)>>direction>>p.animation.trim>>p.animation.trimCommon))return {};

        if(r.identity.empty()||r.filename.empty()||p.kind<0||p.kind>2||p.format<0||p.format>10||(p.kind==1&&p.format==5)||(p.kind!=1&&p.format==6)||(p.format>6&&p.kind!=0)||p.image.scalePercent<1||p.image.scalePercent>6400||p.animation.scalePercent<1||p.animation.scalePercent>6400||p.animation.frameStart<1||p.animation.frameEnd<1||direction<0||direction>3)return {};

        if(version2&&!(in>>std::quoted(p.animation.layerId)))return {};if(version3&&!(in>>p.animation.selection))return {};if(version4&&!(in>>p.allLayers))return {};if(version5&&!(in>>p.slices>>std::quoted(p.sliceId)>>std::quoted(r.directory)))return {};if(version6){std::size_t count;if(!(in>>count)||count>10000)return {};for(std::size_t i=0;i<count;++i){std::string id;if(!(in>>std::quoted(id)))return {};r.identities.push_back(std::move(id));}}else r.identities={r.identity};p.animation.direction=GifDirection(direction);result.push_back(std::move(r));

      }

    }catch(...){return {};}return result;

  }

// Legacy AudioContext plays the original PCM as application media. Use a dedicated
// waveOut stream rather than the PlaySound notification channel; retain the buffer
// and device until WOM_DONE, without blocking an export or the UI thread.
// A broken/missing legacy WAVE_MAPPER must not silence application feedback.
// WASAPI selects the current multimedia endpoint without changing system settings.
HRESULT playExportOnDefaultEndpoint(WAVEFORMATEX& format,const std::vector<char>& samples){
 const auto apartment=CoInitializeEx(nullptr,COINIT_MULTITHREADED);struct Apartment{HRESULT result;~Apartment(){if(SUCCEEDED(result))CoUninitialize();}} scope{apartment};if(FAILED(apartment))return apartment;
 try{winrt::com_ptr<IMMDeviceEnumerator> enumerator;winrt::check_hresult(CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_ALL,__uuidof(IMMDeviceEnumerator),enumerator.put_void()));winrt::com_ptr<IMMDevice> endpoint;winrt::check_hresult(enumerator->GetDefaultAudioEndpoint(eRender,eMultimedia,endpoint.put()));winrt::com_ptr<IAudioClient> client;winrt::check_hresult(endpoint->Activate(__uuidof(IAudioClient),CLSCTX_ALL,nullptr,client.put_void()));winrt::check_hresult(client->Initialize(AUDCLNT_SHAREMODE_SHARED,AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM|AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY,10000000,0,&format,nullptr));
  winrt::com_ptr<IAudioRenderClient> render;winrt::check_hresult(client->GetService(__uuidof(IAudioRenderClient),render.put_void()));UINT32 capacity=0;winrt::check_hresult(client->GetBufferSize(&capacity));const auto frames=UINT32(samples.size()/format.nBlockAlign);UINT32 sent=0;bool started=false;const auto deadline=GetTickCount64()+5000;
  while(GetTickCount64()<deadline){UINT32 padding=0;winrt::check_hresult(client->GetCurrentPadding(&padding));const auto count=std::min(frames-sent,capacity-padding);if(count){BYTE* buffer=nullptr;winrt::check_hresult(render->GetBuffer(count,&buffer));std::memcpy(buffer,samples.data()+std::size_t(sent)*format.nBlockAlign,std::size_t(count)*format.nBlockAlign);winrt::check_hresult(render->ReleaseBuffer(count,0));sent+=count;}if(!started){winrt::check_hresult(client->Start());started=true;}if(sent==frames&&!padding&&!count){client->Stop();return S_OK;}Sleep(5);
  }client->Stop();return HRESULT_FROM_WIN32(WAIT_TIMEOUT);
 }catch(const winrt::hresult_error& error){return error.code();}catch(...){return E_FAIL;}
}

bool playExportWave(const std::filesystem::path& path,std::function<void(MMRESULT)> completed){
 std::thread([path,completed=std::move(completed)]{
  bool reported=false;auto finish=[&](MMRESULT result){if(!reported){reported=true;if(completed)completed(result);}};
  auto failure=[&](const char* stage,MMRESULT result){diagnostics::recordGlobal("error","audio.export-success",{{"stage",std::string(stage)},{"result",std::int64_t(result)}});finish(result);};
  try{
  auto wav=mmioOpenW(const_cast<wchar_t*>(path.c_str()),nullptr,MMIO_READ|MMIO_ALLOCBUF);if(!wav){failure("open-wave",MMSYSERR_ERROR);return;}
  MMCKINFO riff{};riff.fccType=mmioFOURCC('W','A','V','E');MMCKINFO format{};format.ckid=mmioFOURCC('f','m','t',' ');WAVEFORMATEX pcm{};
  if(mmioDescend(wav,&riff,nullptr,MMIO_FINDRIFF)||mmioDescend(wav,&format,&riff,MMIO_FINDCHUNK)||format.cksize<16||mmioRead(wav,reinterpret_cast<HPSTR>(&pcm),16)!=16||pcm.wFormatTag!=WAVE_FORMAT_PCM){mmioClose(wav,0);failure("wave-format",WAVERR_BADFORMAT);return;}
  mmioAscend(wav,&format,0);MMCKINFO data{};data.ckid=mmioFOURCC('d','a','t','a');if(mmioDescend(wav,&data,&riff,MMIO_FINDCHUNK)||!data.cksize||data.cksize>4*1024*1024){mmioClose(wav,0);failure("wave-data",MMSYSERR_ERROR);return;}
  std::vector<char> samples(data.cksize);const auto read=mmioRead(wav,samples.data(),LONG(samples.size()));mmioClose(wav,0);if(read!=LONG(samples.size())){failure("wave-read",MMSYSERR_ERROR);return;}
  const auto done=CreateEventW(nullptr,FALSE,FALSE,nullptr);if(!done){failure("completion-event",MMSYSERR_ERROR);return;}HWAVEOUT device=nullptr;auto result=waveOutOpen(&device,WAVE_MAPPER,&pcm,reinterpret_cast<DWORD_PTR>(done),0,CALLBACK_EVENT);
  if(result){CloseHandle(done);const auto fallback=playExportOnDefaultEndpoint(pcm,samples);if(FAILED(fallback))failure("default-endpoint",MMRESULT(fallback));else finish(MMSYSERR_NOERROR);return;}
  WAVEHDR buffer{};buffer.lpData=samples.data();buffer.dwBufferLength=DWORD(samples.size());result=waveOutPrepareHeader(device,&buffer,sizeof(buffer));if(!result){ResetEvent(done);result=waveOutWrite(device,&buffer,sizeof(buffer));if(!result){const auto deadline=GetTickCount64()+5000;while(!(buffer.dwFlags&WHDR_DONE)&&GetTickCount64()<deadline)WaitForSingleObject(done,100);if(!(buffer.dwFlags&WHDR_DONE)){waveOutReset(device);failure("output-timeout",MMSYSERR_ERROR);}}waveOutUnprepareHeader(device,&buffer,sizeof(buffer));}if(result)failure("output-write",result);waveOutClose(device);CloseHandle(done);finish(MMSYSERR_NOERROR);
  }catch(...){failure("playback-exception",MMSYSERR_ERROR);}
 }).detach();return true;
}

void Editor::playExportSuccessSound() noexcept {try{if(!runtimePreferences_.flag("files.exportSoundEnabled"))return;const auto packaged=script::executableDirectory()/"assets/audio/export-success.wav";const auto file=std::filesystem::is_regular_file(packaged)?packaged:std::filesystem::absolute(assets_/"audio/export-success.wav");if(playExportSound_(file))return;}catch(...){}if(!exportSoundErrorReported_){exportSoundErrorReported_=true;OutputDebugStringW(L"MoonSprite audio.export-success: playback unavailable\n");}}

void Editor::rememberSuccessfulExport(const std::filesystem::path& path){

    rememberExportDirectory(path);

    if(smoke_&&exportMemoryPathOverride_.empty())return;

    try{RememberedExport r;r.identity=exportMemoryIdentity();r.filename=path.filename().u8string();r.directory=path.parent_path().u8string();auto& p=r.settings;

      p.name=exportPresets_.name->text();p.kind=pending_==Pending::StaticExport?0:framePngMode_?2:1;

      p.format=p.kind==0?(exportProjectFormat_?exportProjectFormat_:staticJpeg_?5:staticSvg_?3:staticIco_?2:staticBmp_?1:exportOptions_.automatic?4:0):(p.kind==1?(gifWebp_?6:0):frameJpeg_?5:frameSvg_?3:frameIco_?2:frameBmp_?1:framePngAutomatic_?4:0);

      p.explicitRange=gifExplicitRange_;p.image=exportOptions_;p.animation=gifOptions_;p.allLayers=p.kind!=2&&exportAllLayers_;p.slices=exportSlices_;p.sliceId=exportSliceId_;

      auto entries=readExportMemory();entries.erase(std::remove_if(entries.begin(),entries.end(),[&](const auto& old){return old.identity==r.identity||std::find(old.identities.begin(),old.identities.end(),r.identity)!=old.identities.end();}),entries.end());r.identities={r.identity};entries.insert(entries.begin(),std::move(r));if(entries.size()>100)entries.resize(100);

      std::ostringstream out;out<<"MoonSprite document-export-settings 6\n";for(const auto& item:entries){const auto& v=item.settings;out<<std::quoted(item.identity)<<' '<<std::quoted(item.filename)<<' '<<std::quoted(v.name)<<' '<<v.kind<<' '<<v.format<<' '<<v.explicitRange<<' '<<v.image.scalePercent<<' '<<v.image.trim<<' '<<v.image.trimCommon<<' '<<v.image.selection<<' '<<v.image.automatic<<' '<<std::quoted(v.image.layerId)<<' '<<v.animation.scalePercent<<' '<<v.animation.frameStart<<' '<<v.animation.frameEnd<<' '<<std::quoted(v.animation.loopSectionId)<<' '<<int(v.animation.direction)<<' '<<v.animation.trim<<' '<<v.animation.trimCommon<<' '<<std::quoted(v.animation.layerId)<<' '<<v.animation.selection<<' '<<v.allLayers<<' '<<v.slices<<' '<<std::quoted(v.sliceId)<<' '<<std::quoted(item.directory)<<' '<<item.identities.size();for(const auto& id:item.identities)out<<' '<<std::quoted(id);out<<'\n';}

      auto text=out.str();std::filesystem::create_directories(exportMemoryPath().parent_path());writeExportBytesAtomic(exportMemoryPath(),{text.begin(),text.end()});

    }catch(...){/* Export succeeded; unavailable preference storage must not fail the export. */}

  }

bool Editor::restoreExportMemory(bool frames){

    if(restoringExportMemory_||(smoke_&&exportMemoryPathOverride_.empty()))return false;

    auto entries=readExportMemory();auto it=std::find_if(entries.begin(),entries.end(),[&](const auto& r){const auto identity=exportMemoryIdentity();return r.identity==identity||std::find(r.identities.begin(),r.identities.end(),identity)!=r.identities.end();});if(it==entries.end())return false;

    auto p=it->settings;if(frames){if(p.kind==1||p.format>6)p.format=4;if(p.kind==0){p.animation.scalePercent=p.image.scalePercent;p.animation.trim=p.image.trim;p.animation.trimCommon=p.image.trimCommon;}p.kind=2;p.animation.layerId.clear();p.animation.selection=false;p.allLayers=false;p.slices=false;p.sliceId.clear();}

    else if(p.kind==2&&currentDocument().timeline().state().frames.size()<=1){p.kind=0;p.image.scalePercent=p.animation.scalePercent;p.image.trim=p.animation.trim;p.image.trimCommon=p.animation.trimCommon;p.image.automatic=p.format==4;p.image.selection=false;p.image.layerId.clear();}

    restoringExportMemory_=true;try{applyExportPreset(p);}catch(...){restoringExportMemory_=false;throw;}restoringExportMemory_=false;

    if(!it->directory.empty())exportDirectory_=std::filesystem::u8path(it->directory);exportFilename_->setText(it->filename);auto name=std::filesystem::u8path(it->filename);name.replace_extension(exportExtension());exportFilename_->setText(name.u8string());

    const auto target=[](const ExportPreset& value){if(value.kind==2)return 5;if(value.slices)return 3;if(value.allLayers)return 2;if(value.kind==0?value.image.selection:value.animation.selection)return 1;if(!(value.kind==0?value.image.layerId:value.animation.layerId).empty())return 4;return 0;};
    const bool knownPreset=std::any_of(savedExportPresets_.begin(),savedExportPresets_.end(),[&](const auto& preset){return preset.name==p.name&&preset.kind==p.kind&&preset.format==p.format&&target(preset)==target(p);});

    if(!knownPreset)exportPresets_.name->setText("");updateExportPresetOptions();refresh();return true;

  }

void Editor::restoreSaveControls(){for(auto state:savingControlStates_)state.first->setEnabled(state.second);savingControlStates_.clear();}

void Editor::setRelativeLuminance(bool enabled){currentView().relativeLuminance=enabled;initializeRuntimeTheme(*this);renderer_.setRelativeLuminance(enabled);currentDocument().setDeferredFloatingDisplaySupported(!enabled);}

void Editor::toggleSelectionOutline(){currentView().showSelectionOutline=!currentView().showSelectionOutline;if(!currentView().showSelectionOutline)antsTimer_.stop();invalidateRect(canvasViewport());}

bool Editor::advancedActive()const{return advancedMode_!=0;}

int Editor::optionsTop()const{return advancedActive()?0:dockArea(uiLogical(clientBounds())).y;}

bool Editor::advancedToolWidget(ui::Widget* w)const{
    if(w==commands_[3]||w==commands_[4]||w==brushRange_||w==gradientRadialButton_||w==eyedropperSourceButton_||w==eyedropperForegroundButton_||w==eyedropperBackgroundButton_||w==eyedropperReplaceButton_)return true;
    for(const auto& item:toolControls_)if(w==item.first)return true;
    if(w==drawingAnchorButton_||w==drawingAnchorPresetButton_||w==curveAnchorInput_)return true;
    for(const auto* list:{&selectionControls_,&fillControls_,&gradientControls_,&shapeControls_,&liquifyControls_,&airbrushControls_,&smoothControls_})for(const auto& item:*list)if(w==item.first)return true;
    for(auto button:symmetryButtons_)if(w==button)return true;
    return false;
  }

void Editor::restoreAdvancedVisibility(){
    const auto current=children();
    for(const auto& saved:advancedHidden_)if(std::find(current.begin(),current.end(),saved.first)!=current.end())saved.first->setVisible(saved.second);
    advancedHidden_.clear();
  }

void Editor::applyAdvancedVisibility(){
    if(!advancedActive())return;
    for(auto child:children()){
      const bool keep=child==canvasHorizontal_||child==canvasVertical_||
        (pending_!=Pending::None&&(child==modalSurface_||modalControl(child)))||
        (advancedMode_==1&&advancedToolWidget(child));
      if(keep)continue;
      if(std::none_of(advancedHidden_.begin(),advancedHidden_.end(),[child](const auto& item){return item.first==child;}))advancedHidden_.push_back({child,child->isVisible()});
      child->setVisible(false);
    }
  }

void Editor::changeAdvancedMode(int next){
    const auto oldView=canvasViewport();
    restoreAdvancedVisibility();advancedMode_=next;
    const auto delta=canvasViewport().center()-oldView.center();currentView().canvas.offset(delta);
    if(navigation_.pan_.active){navigation_.pan_.origin.x+=delta.x;navigation_.pan_.origin.y+=delta.y;}
    ui::ResizeEvent resize(this,bounds());onResize(resize);refresh();
  }

void Editor::cycleAdvancedMode(){if(!documentOpen_||homeOpen_||pending_!=Pending::None)return;changeAdvancedMode((advancedMode_+1)%3);advancedNotice_=true;advancedNoticeTimer_.stop();advancedNoticeTimer_.start();invalidate();}

void Editor::paintAdvancedNotice(ui::Graphics& graphics){
    if(!advancedNotice_)return;
    UiPaintScale scale(graphics);const auto rc=uiLogical(clientBounds());
    const std::u32string title=U"高级模式已开启",hint=U"Ctrl+F 恢复";
    const auto a=font_.inkBounds(title),b=font_.inkBounds(hint);
    const int w=std::min(rc.w,std::max(a.w,b.w)+4*uiGap+6),h=2*Layout::fontHeight+5*uiGap+6;
    const gfx::Rect box(std::max(0,(rc.w-w)/2),std::max(0,std::min(64,rc.h-h)),w,h);
    graphics.fillRect(skin_["panel"],box);skin_.draw(graphics,"panel_outer",box);
    font_.draw(graphics,title,box.x+(box.w-a.w)/2-a.x,box.y+3+2*uiGap-a.y,skin_["text"]);
    font_.draw(graphics,hint,box.x+(box.w-b.w)/2-b.x,box.y+3+3*uiGap+Layout::fontHeight-b.y,skin_["muted"]);
  }

gfx::Rect Editor::toDisplay(gfx::Rect local)const{return uiDisplayRect(local,bounds().origin());}

gfx::Rect Editor::dialogDisplayBounds()const{return toDisplay(modalBounds(uiLogical(clientBounds())));}

panels::Visibility Editor::columnVisibility()const{auto visible=pickerOpen_;visible[0]=palettePanelOpen_;visible[1]=colorPickerOpen_;visible[2]=layersPanelOpen_&&documentOpen_;visible[3]=previewPanelOpen_;visible[8]=historyPanelOpen_&&documentOpen_;visible[9]=referencePanelOpen_;visible[10]=tabletVisibility_.visible&&documentOpen_;visible[11]=tilesetPanelOpen_&&documentOpen_;visible[12]=brushLibraryPanelOpen_&&documentOpen_;visible[14]=folderBrowserOpen();visible[13]=freeTileInstancesSeparate_&&freeTileInstancesOpen_&&documentOpen_&&!homeOpen_;return visible;}

panels::Rect Editor::dockArea(gfx::Rect rc)const{const auto r=Layout::rail(rc,toolRailSide_,int(toolRail_.size())).main;return {r.x,r.y,r.w,r.h};}

panels::Rect Editor::floatingArea(gfx::Rect rc)const{return {0,0,rc.w,rc.h};}

void Editor::loadWorkspaceSizes() {

    std::ifstream in(palettePreferencePath().parent_path()/"workspace-sizes.txt");readWorkspaceSizes(in);

    bool pickerLayoutLoaded=false;
    std::ifstream panelsIn(palettePreferencePath().parent_path()/"workspace-panels.txt");if(docking_.read(panelsIn)){bool p,c,l,v;if(panelsIn>>p>>c>>l>>v){palettePanelOpen_=p;colorPickerOpen_=c;layersPanelOpen_=l;previewPanelOpen_=v;std::string tag;if(panelsIn>>tag && tag=="picker-columns-v1"){pickerLayoutLoaded=true;for(int id=4;id<8;++id)if(!(panelsIn>>pickerOpen_[id]))pickerLayoutLoaded=false;}}}if(!pickerLayoutLoaded)setupDefaultPickerGroup();
    for(int id=4;id<8;++id)if(pickerOpen_[id]){if(!colorPickerOpen_){colorPicker_->setScheme(pickerColumnScheme(id));colorPickerOpen_=true;}pickerOpen_[id]=false;}


  }

void Editor::readWorkspaceSizes(std::istream& in) {

    std::string header;

    if(!(in>>header) || header!="moonsprite-workspace-sizes-v1")return;

    std::string line;std::getline(in,line);

    while(std::getline(in,line)) {

      std::istringstream row(line);std::string kind;row>>kind;

      if(kind=="dock") {

        int width,height;double share;

        if(row>>width>>share>>height && width>=0 && width<=8192 && std::isfinite(share) && share>=0 && share<=1 && height>=65 && height<=8192)

          {dockWidth_=width;paletteShare_=share;timelineHeight_=height;}

      } else {

        std::string key;if(kind=="modal")row>>key;

        gfx::Rect r;if(!(row>>r.x>>r.y>>r.w>>r.h) || std::abs(double(r.x))>16384 || std::abs(double(r.y))>16384 || r.w>8192 || r.h>8192)continue;

        if(kind=="preview" && r.w>=180 && r.h>=120 && previewPanel_)previewPanel_->setBounds(r);

        if(kind=="modal" && r.w>0 && r.h>0)for(int i=1;i<=int(Pending::Preferences);++i)

          if(key==modalSizeKey(Pending(i)))modalGeometry_[Pending(i)]=r;

      }

    }

  }

void Editor::saveSelectionPreferences(){if(smoke_&&!workspacePresetTestDirectory_)return;try{const auto path=smoke_?*workspacePresetTestDirectory_:palettePreferencePath().parent_path();std::filesystem::create_directories(path);std::ostringstream out;out<<currentTools().selectionRounded<<' '<<currentTools().selectionCornerRadius<<' '<<currentTools().selectionMode<<' '<<currentView().selectionPivotVisible<<'\n';writeBrushPreferenceText(path/"selection-options.txt",out.str());saveBrushPreferences();}catch(...){status_=U"选区偏好保存失败";}}

int Editor::inkProfileIndex()const{if(shortcutTemporaryRestore_)return currentTools().brushProfileOwner;const auto tool=workspace::brushToolIndex(currentTools());return tool>=0?tool:currentTools().brushProfileOwner;}
InkMode Editor::currentInkMode()const{return currentTools().inkProfiles[inkProfileIndex()];}
BrushOptions Editor::activeStrokeBrush()const{auto b=currentTools().brushProfiles[currentTools().eraser?1:0];b.ink=currentTools().eraser?InkMode::Simple:currentInkMode();b.optimizedRotation=runtimePreferences_.flag("tools.optimizedRotationEnabled");return b;}
std::filesystem::path Editor::inkModesPath()const{return inkPreferenceOverride_.empty()?palettePreferencePath().parent_path()/"ink-modes.txt":inkPreferenceOverride_;}
void Editor::loadInkPreferences(){currentTools().inkPreferencesReadable=true;try{const auto path=inkModesPath();BrushPreferenceReadScope readScope(path.parent_path());if(!std::filesystem::exists(path))return;currentTools().inkPreferencesReadable=false;std::ifstream in(path);const auto ink=workspace::readInkPreferences(in);currentTools().inkProfiles=ink.modes;currentTools().syncInkAcrossTools=ink.sync;currentTools().inkPreferencesReadable=true;}catch(...){status_=U"墨水偏好读取失败，原记录已保留";}}
void Editor::saveInkPreferences(){if(smoke_&&inkPreferenceOverride_.empty())return;try{waitBrushWrites(this);currentTools().inkPreferencesReadable=true;std::filesystem::create_directories(inkModesPath().parent_path());workspace::InkPreferences ink;ink.sync=currentTools().syncInkAcrossTools;ink.modes=currentTools().inkProfiles;ink.root=currentTools().inkProfiles[inkProfileIndex()];const auto text=workspace::writeInkPreferences(ink);writeBrushPreferenceText(inkModesPath(),text,false);saveBrushPreferences();}catch(...){status_=U"墨水模式已调整，但偏好保存失败";}}
void Editor::chooseInkMode(InkMode mode){currentTools().inkProfiles[inkProfileIndex()]=mode;if(currentTools().syncInkAcrossTools)currentTools().inkProfiles.fill(mode);saveInkPreferences();layoutToolOptions();invalidateRect(canvasViewport());}
void Editor::smokeInkModes(){
 auto require=[](bool v,const char* m){if(!v)throw std::runtime_error(m);};const auto savedModes=currentTools().inkProfiles;const bool savedSync=currentTools().syncInkAcrossTools;const auto savedOverride=inkPreferenceOverride_;const auto savedPending=pending_;
 struct Restore{std::function<void()> f;~Restore(){f();}} restore{[&]{currentTools().inkProfiles=savedModes;currentTools().syncInkAcrossTools=savedSync;inkPreferenceOverride_=savedOverride;pending_=savedPending;layoutToolOptions();}};
 require(workspacePresetTestDirectory_.has_value(),"Ink isolated fixture"); pending_=Pending::None;
 const auto savedImage=currentTools().pencilImageBrush;const auto savedImageId=currentTools().pencilImageBrushId;
 const auto savedPencil=currentTools().brushProfiles[0],savedEraser=currentTools().brushProfiles[1];const auto savedStep=runtimePreferences_.index("tools.lineDirectionStep.Number");auto savedRuntimeValues=runtimePreferences_.values;
 struct RestoreBrush{std::function<void()> f;~RestoreBrush(){f();}} restoreBrush{[&]{currentTools().pencilImageBrush=savedImage;currentTools().pencilImageBrushId=savedImageId;currentTools().brushProfiles[0]=savedPencil;currentTools().brushProfiles[1]=savedEraser;runtimePreferences_.values.swap(savedRuntimeValues);ditherSmokeChoice=-1;layoutToolOptions();}};
 if(std::wstring(GetCommandLineW()).find(L"--brush-write-queue-only")!=std::wstring::npos){
  const auto identity=currentDocument().identity();const auto pixels=currentDocument().canvasPixels();const auto history=currentDocument().historySize(),revision=currentDocument().revision();const auto dirty=currentDocument().dirty();
  for(int i=0;i<40;++i){currentTools().brushProfiles[0].size=i+1;currentTools().brushProfiles[0].opacity=i;saveBrushPreferences();}
  waitBrushWrites(this);const auto root=*workspacePresetTestDirectory_;auto read=[](const auto& path){std::ifstream in(path,std::ios::binary);return std::string(std::istreambuf_iterator<char>(in),{});};
  std::istringstream profile(read(root/"brush-profiles.txt"));int size=0,opacity=0;require(bool(profile>>size>>opacity)&&size==40&&opacity==39,"Brush queue lost latest parameters");
  const auto reportRoot=_wgetenv(L"MOONSPRITE_BRUSH_SAVE_REPORT_ROOT");const auto output=reportRoot?std::filesystem::path(reportRoot):std::filesystem::path("build/test-tmp/brush-save-result");std::filesystem::create_directories(output);
  for(auto name:brushFiles){const auto bytes=read(root/name);std::ofstream out(output/name,std::ios::binary);out<<bytes;}
  BrushWrite value;value.root=root/"recovered";for(int i=0;i<int(std::size(brushFiles));++i)value.text[i]=std::to_string(i);
  const auto blocked=root/"blocked";writeExportBytesAtomic(blocked,{1});int errors=0;
  {BrushWrites writes(this,[&]{++errors;});auto bad=value;bad.root=blocked;writes.enqueue(bad);writes.poll(true);require(errors==1,"Brush queue write failure not reported");writes.enqueue(value);writes.poll(true);for(int i=0;i<7;++i)require(read(value.root/brushFiles[i])==value.text[i],"Brush queue failed recovery batch");}
  {BrushWrites writes(this,{});value.root=root/"closed";for(int i=0;i<40;++i){value.text.fill(std::to_string(i));writes.enqueue(value);}}
  for(auto name:brushFiles)require(read(value.root/name)=="39","Brush writer destructor failed final batch");
  require(currentDocument().identity()==identity&&currentDocument().canvasPixels()==pixels&&currentDocument().historySize()==history&&currentDocument().revision()==revision&&currentDocument().dirty()==dirty,"Brush settings queue modified document");std::ofstream(output/"check.txt")<<"latest_six_files=pass\nfailure_recovery=pass\ndestructor_batch=pass\nartwork_history=pass\n";return;
 }
 lineStepInput_->setText("99");lineStepInput_->Change();require(runtimePreferences_.index("tools.lineDirectionStep.Number")==16,"Stair actual numeric control clamps max");lineStepInput_->setText("0");lineStepInput_->Change();require(runtimePreferences_.index("tools.lineDirectionStep.Number")==1,"Stair actual numeric control clamps min");
 const bool perfectBefore=currentTools().brushProfiles[0].perfectPixels;perfectPixelsButton_->Click();require(currentTools().brushProfiles[0].perfectPixels!=perfectBefore&&currentTools().brushProfiles[1].perfectPixels!=perfectBefore,"Perfect actual checkbox applies session setting");
 currentTools().pencilImageBrush.reset();currentTools().brushProfiles[currentTools().eraser?1:0].dither=false;ditherSmokeChoice=5;showBrushDitherPopup();ditherSmokeChoice=-1;const auto& testedDither=currentTools().brushProfiles[currentTools().eraser?1:0];require(testedDither.dither&&testedDither.ditherTemplate==BrushDitherTemplate::Bayer2,"Dither actual popup selects template");
 waitBrushWrites(this);
 {std::ifstream in(*workspacePresetTestDirectory_/"pixel-stroke-options.txt");int perfect=-1,step=-1;require(bool(in>>perfect>>step)&&perfect==int(!perfectBefore)&&step==1,"Pixel stroke isolated preferences persist");}
 {std::ifstream in(*workspacePresetTestDirectory_/"brush-dither-options.txt");int enabled,t,stage;for(int i=0;i<2;++i){require(bool(in>>enabled>>t>>stage),"Dither isolated profiles stored");if(i==(currentTools().eraser?1:0))require(enabled&&t==5,"Dither selected profile persists");}}
inkPreferenceOverride_=*workspacePresetTestDirectory_/"ink-modes.txt";pending_=Pending::None;
 for(int i=0;i<3;++i){showInkMenu(i);require(currentInkMode()==InkMode(i),"Ink actual menu row selection");}
 showInkMenu(1);showInkMenu(3);require(currentTools().syncInkAcrossTools&&std::all_of(currentTools().inkProfiles.begin(),currentTools().inkProfiles.end(),[](auto m){return m==InkMode::CopyAlphaColor;}),"Ink sync all profiles");
 currentTools().inkProfiles.fill(InkMode::Simple);currentTools().syncInkAcrossTools=false;loadInkPreferences();require(currentTools().syncInkAcrossTools&&currentInkMode()==InkMode::CopyAlphaColor,"Ink persisted state");const auto before=currentTools().inkProfiles;writeExportBytesAtomic(inkPreferenceOverride_,{'b','a','d'});loadInkPreferences();require(currentTools().inkProfiles==before&&currentTools().syncInkAcrossTools,"Malformed ink preferences preserve valid state");
}
void Editor::showInkMenu(int smokeChoice){
 if(pending_!=Pending::None||currentDocument().active())return;
 const bool verify=smokeChoice==-2;std::optional<decltype(runtimePreferences_.values)> originalValues;std::optional<workspace::ToolSessionState> originalTools;if(verify){originalValues=runtimePreferences_.values;originalTools=currentTools();}const auto originalOverride=inkPreferenceOverride_;
 struct RestoreInkMenu{std::function<void()> fn;~RestoreInkMenu(){fn();}}restore{[&]{if(verify){currentTools()=std::move(*originalTools);runtimePreferences_.values=std::move(*originalValues);inkPreferenceOverride_=originalOverride;configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));refresh();}}};
 if(verify){const auto folder=assets_.parent_path()/"ink-menu-test-owned"/std::to_string(GetTickCount64());std::filesystem::create_directories(folder);std::ofstream(folder/"test-owned.marker")<<"ink menu";inkPreferenceOverride_=folder/"ink-modes.txt";}
 static constexpr const char32_t* labels[]{U"toolOptions.inkSimple",U"toolOptions.inkCopyAlphaColor",U"toolOptions.inkLockAlpha",U"ink.syncAllTools"};
 static constexpr const char32_t* hints[]{U"toolOptions.inkSimpleHint",U"toolOptions.inkCopyAlphaColorHint",U"toolOptions.inkLockAlphaHint",U"ink.syncAllToolsHint"};
 for(int languagePass=0;languagePass<(verify?9:1);++languagePass){
  if(verify){runtimePreferences_.set("general.language.Select",std::to_string(languagePass));const char* tools[]{"tool.pencil","tool.eraser","tool.line"};runShortcutCommand(tools[languagePass%3]);for(int i=0;i<8;++i)currentTools().inkProfiles[i]=InkMode(i%3);currentTools().syncInkAcrossTools=false;}
  configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));auto t=[this](const char32_t* key){return preferenceMessage(*this,key);};
  const int inset=menuPopupContentInsets(skin_).left();
  const int menuRow=menuPopupRowHeight();
  const int dividerY=inset+3*menuRow;
  const int syncY=dividerY+3;
  int width=0;for(auto key:labels)width=std::max(width,font_.measure(t(key))+24+2*inset);
  ToolPropertyPopup popup(skin_,font_,U"");
  popup.useMenuFrame();
  popup.setDisplay(display(),false);popup.setWantFocus(true);
  popup.setBounds(toolPopupBounds(inkButton_,width,syncY+menuRow+inset));
  ui::TooltipManager tips;
  std::array<PixelButton*,4> rows{};
  auto addRow=[&](int i,int y,std::function<void()> click){
    auto* item=new PixelButton(font_,skin_,t(labels[i]),std::move(click));
    item->skinStyle="menu-row";
    item->iconSkin=&toolIcons_;
    popup.place(item,{inset,y,width-2*inset,menuRow});
    tips.addTooltipFor(item,utf8Text(t(hints[i])));
    rows[i]=item;
  };
  auto checked=[&](int i){return i==3?currentTools().syncInkAcrossTools:int(currentInkMode())==i;};
  auto sync=[&]{for(int i=0;i<4;++i)rows[i]->icon=checked(i)?"check":"checkboxUnchecked";popup.invalidate();};
  for(int i=0;i<3;++i)addRow(i,inset+i*menuRow,[&,i]{chooseInkMode(InkMode(i));popup.closeWindow(nullptr);});
  popup.place(new PixelMenuSeparator(skin_),{inset,dividerY,width-2*inset,3});
  addRow(3,syncY,[&]{
   auto& tools=currentTools();
   tools.syncInkAcrossTools=!tools.syncInkAcrossTools;
   if(tools.syncInkAcrossTools)tools.inkProfiles.fill(currentInkMode());
   saveInkPreferences();layoutToolOptions();sync();
  });
  sync();
  ui::Timer timer(60,&popup);bool executed=false;std::exception_ptr failure;
  if(verify||smokeChoice>=0){timer.Tick.connect([&]{timer.stop();executed=true;try{
   if(!verify){rows.at(smokeChoice)->Click();popup.closeWindow(nullptr);return;}
   const auto pixels=currentDocument().canvasPixels();const auto history=currentDocument().historySize();const auto revision=currentDocument().revision();const auto current=currentInkMode();
   for(int i=0;i<4;++i){if(tips.getTooltipFor(rows[i])!=utf8Text(t(hints[i]))||font_.measure(rows[i]->caption)+24>width-2*inset||!popup.bounds().contains(rows[i]->bounds()))throw std::runtime_error("Ink localized label/description geometry");if((rows[i]->icon=="check")!=(i==3?currentTools().syncInkAcrossTools:int(current)==i))throw std::runtime_error("Ink actual menu check state");}
   rows[3]->Click();if(!popup.parent()||!currentTools().syncInkAcrossTools||!std::all_of(currentTools().inkProfiles.begin(),currentTools().inkProfiles.end(),[&](InkMode mode){return mode==current;}))throw std::runtime_error("Ink enabling sync must retain popup and copy current mode");
   if(languagePass%2==0){rows[3]->Click();if(!popup.parent()||currentTools().syncInkAcrossTools)throw std::runtime_error("Ink disabling sync must retain popup");}
   manager()->invalidate();manager()->flushRedraw();manager()->dispatchMessages();manager()->flipAllDisplays();if(languagePass==0||languagePass==1||languagePass==4)writeSmokeFrame(popup.display()->nativeSurface().get(),assets_.parent_path()/("ink-menu-"+std::to_string(languagePass)+".bmp"));
   const auto before=currentTools().inkProfiles;const int target=inkProfileIndex(),choice=(languagePass+1)%3;rows[choice]->Click();if(popup.parent()||currentInkMode()!=InkMode(choice))throw std::runtime_error("Ink mode must select and close popup");
   for(int i=0;i<8;++i)if(currentTools().inkProfiles[i]!=(currentTools().syncInkAcrossTools||i==target?InkMode(choice):before[i]))throw std::runtime_error("Ink independent or synchronized profile ownership");
   const auto saved=currentTools().inkProfiles;const bool savedSync=currentTools().syncInkAcrossTools;currentTools().inkProfiles.fill(InkMode::Simple);currentTools().syncInkAcrossTools=!savedSync;loadInkPreferences();if(currentTools().inkProfiles!=saved||currentTools().syncInkAcrossTools!=savedSync)throw std::runtime_error("Ink actual preference reload");
   if(currentDocument().canvasPixels()!=pixels||currentDocument().historySize()!=history||currentDocument().revision()!=revision)throw std::runtime_error("Ink setting changed artwork/history");
  }catch(...){failure=std::current_exception();popup.closeWindow(nullptr);}});timer.start();}
  popup.openWindowInForeground();timer.stop();requestFocus();if(failure)std::rethrow_exception(failure);if((verify||smokeChoice>=0)&&!executed)throw std::runtime_error("Ink menu verification did not execute");
 }
}


void Editor::saveBrushPreferences() {
    drawingAnchorDefaults_=currentView().drawingAnchor;drawingAnchorDefaultEnabled_=currentView().drawFromCanvasCenter;drawingAnchorDefaultVisible_=currentView().drawingAnchorVisible;
    if(shortcutTemporaryRestore_)workspace::propagateQuickBrushProfileValues(currentTools());
    workspace::initializeBrushToolProfiles(currentTools());

    brushFeedback_.brushPreferencesPending_=false;++brushFeedback_.brushPreferenceWrites_;

    if(smoke_&&!workspacePresetTestDirectory_) return;

    BrushSaveScope scope;
    try {

      const auto path=smoke_?*workspacePresetTestDirectory_:palettePreferencePath().parent_path();BrushWrite value;value.root=path;const int active=workspace::brushToolIndex(currentTools());const auto live=workspace::captureBrushToolProfile(currentTools(),active>=0?active:0,false);value.inkReadable=currentTools().inkPreferencesReadable;value.dynamicsReadable=currentTools().dynamicsPreferencesReadable;

      {std::ostringstream modes;modes<<1<<' '<<int(live.paintMode)<<' '<<int(currentTools().brushProfiles[1].imagePaintMode);value.text[0]=modes.str();}
      std::ostringstream pixelStroke;pixelStroke<<currentTools().brushProfiles[0].perfectPixels<<' '<<std::clamp(runtimePreferences_.index("tools.lineDirectionStep.Number"),1,16)<<'\n';
      {const auto& settings=currentTools().fillPattern.settings;std::ostringstream patternOut;patternOut<<1<<' '<<int(currentTools().fillPattern.mode)<<' '<<int(live.paintMode)<<' '<<settings.randomDensity<<' '<<settings.randomCount<<' '<<settings.randomSpacing<<' '<<settings.randomOverlap<<' '<<settings.regularCount<<' '<<settings.regularSpacingX<<' '<<settings.regularSpacingY<<' '<<settings.regularOverlap<<' '<<settings.regularRowOffset;value.text[2]=patternOut.str();}
      std::ostringstream ditherOut;for(const auto& b:std::array<BrushOptions,2>{live.brush,currentTools().brushProfiles[1]})ditherOut<<b.dither<<' '<<int(b.ditherTemplate)<<' '<<b.ditherStage<<'\n';
      std::ostringstream magicOut;magicOut<<currentTools().magicEraserContiguous<<' '<<currentTools().wandOptions.tolerance<<' '<<currentTools().wandOptions.gapClosing<<' '<<currentTools().wandOptions.gapThreshold<<'\n';
      std::ostringstream out;

      for(const auto& brush:std::array<BrushOptions,2>{live.brush,currentTools().brushProfiles[1]}) out<<brush.size<<' '<<brush.opacity<<' '<<int(brush.shape)<<'\n';

      out<<live.angle<<' '<<currentTools().selectionRotSprite<<'\n';out<<currentTools().fillOptions.tolerance<<' '<<currentTools().fillOptions.contiguous<<' '<<currentTools().fillOptions.gapClosing<<' '<<currentTools().fillOptions.gapThreshold<<' '<<currentTools().fillOptions.visibleLayers<<' '<<currentTools().fillOptions.connectivity<<'\n';out<<currentTools().gradientRadial<<' '<<currentTools().gradientDither<<' '<<currentTools().gradientOptions.tolerance<<' '<<currentTools().gradientOptions.contiguous<<' '<<currentTools().gradientConfirm<<' '<<currentTools().gradientFreeform<<' '<<currentTools().gradientStops.size()<<'\n';for(const auto& stop:currentTools().gradientStops)out<<stop.position<<' '<<stop.color<<'\n';out<<int(currentTools().shapeKind)<<' '<<currentTools().shapeRounded<<' '<<currentTools().shapeRadius<<' '<<currentTools().shapeRatio<<' '<<currentTools().shapeRatioWidth<<' '<<currentTools().shapeRatioHeight<<'\n';out<<int(currentTools().fillPattern.texture)<<' '<<currentTools().fillPattern.textureScale<<'\n';out<<currentTools().curveAnchorCount<<'\n';out<<currentView().drawFromCanvasCenter<<' '<<currentView().drawingAnchorVisible<<' '<<std::setprecision(17)<<currentView().drawingAnchor.x<<' '<<currentView().drawingAnchor.y<<'\n';value.text[1]=pixelStroke.str();value.text[3]=ditherOut.str();value.text[4]=magicOut.str();writeProceduralFillSettings(out,currentTools().fillPattern);workspace::writeToolMemory(out,currentTools(),false,currentTools().inkProfiles[inkProfileIndex()]);value.text[5]=out.str();{std::ostringstream profiles;workspace::writeBrushToolProfiles(profiles,currentTools());value.text[7]=profiles.str();value.toolProfilesReadable=currentTools().toolBrushProfilesReadable;}
      {std::ostringstream image;image<<"image-brush-v1 "<<std::quoted(currentTools().temporaryBrushActive||currentTools().temporaryBrushCapture?std::string{}:currentTools().pencilImageBrushId)<<' '<<std::setprecision(17)<<currentTools().pencilImageBrushAngle;value.text[6]=image.str();}
      {workspace::InkPreferences ink;ink.sync=currentTools().syncInkAcrossTools;ink.modes=currentTools().inkProfiles;ink.root=currentTools().inkProfiles[inkProfileIndex()];value.text[8]=workspace::writeInkPreferences(ink);}
      {std::ostringstream dynamics;dynamics<<std::setprecision(17)<<"brush-dynamics-v6 "<<currentTools().brushDynamics.gradientDither<<'\n';for(const auto& m:currentTools().brushDynamics.effects)dynamics<<int(m.sensor)<<' '<<m.outputMin<<' '<<m.outputMax<<' '<<m.inputMin<<' '<<m.inputMax<<' '<<int(m.curve)<<' '<<m.inverse<<'\n';value.text[9]=dynamics.str();}
      if(_wgetenv(L"MOONSPRITE_BRUSH_SAVE_SYNC_REFERENCE")){waitBrushWrites(this);writeBrushBatch(value);}
      else{auto writes=std::dynamic_pointer_cast<BrushWrites>(getProperty("moonsprite.brush-writes"));if(!writes){writes=std::make_shared<BrushWrites>(this,[this]{status_=U"笔刷参数已调整，但偏好保存失败";invalidateRect(statusBounds());});setProperty(writes);}writes->enqueue(std::move(value));}

    } catch(const std::exception&) {status_=U"笔刷参数已调整，但偏好保存失败";}

  }

void Editor::commitBrushField(bool opacity) {

    if(updatingBrushFields_ || currentTools().handTool || pending_!=Pending::None) return;

    auto input=opacity?brushOpacityInput_:brushSizeInput_;

    try {

      std::size_t end=0;const auto value=std::stod(input->text(),&end);

      if(end!=input->text().size() || !std::isfinite(value)) return;

      auto& brush=currentTools().brushProfiles[currentTools().eraser?1:0];

      const int next=int(std::floor(std::clamp(value,opacity?0.0:1.0,opacity?100.0:64.0)+0.5));

      auto& target=opacity?brush.opacity:brush.size;

      if(!opacity){setModifierBrushSize(next);return;}
      if(target!=next) {target=next;saveBrushPreferences();if(brushRange_ && brushRangeOpacity_) {brushRange_->value=next;brushRange_->invalidate();}}

    } catch(const std::exception&) {return;}

  }


namespace {
constexpr const char* basicShapeIcons[]{"brush-round","brush-square","brush-line"};
constexpr const char32_t* basicShapeKeys[]{U"toolOptions.roundBrush",U"toolOptions.squareBrush",U"toolOptions.lineBrush"};
class BrushShapeWindow final:public PixelDialog {
 const PixelFont& font_;const Skin& skin_;const Skin& icons_;
 std::function<BrushShape()> shape_;std::function<double()> angle_;std::function<bool()> image_,valid_;
 std::function<void(BrushShape)> choose_;std::function<std::u32string(const char32_t*)> text_;
 static constexpr int padding=2*UiSpacing::related;
 static constexpr int buttonSize=UiSpacing::controlHeight;
 static constexpr int popupWidth=2*padding+3*buttonSize-2;
 static constexpr int popupHeight=2*padding+buttonSize;
 ui::Widget& owner_;ui::Widget* triggerWidget_=nullptr;ui::TooltipManager tips_;std::array<PixelButton*,3> buttons_{};gfx::Rect trigger_;bool watching_=false;
 class Preview final:public PixelButton {
  const Skin& icons_;int shape_;std::function<double()> angle_;
 public:Preview(const PixelFont& f,const Skin& s,const Skin& icons,int shape,std::function<double()> angle,std::function<void()> choose):PixelButton(f,s,U"",std::move(choose)),icons_(icons),shape_(shape),angle_(std::move(angle)){skinStyle="icon_button";}
  void onPaint(ui::PaintEvent& event)override{PixelButton::onPaint(event);auto& g=*event.graphics();UiPaintScale scale(g);const auto r=uiLogical(clientBounds());g.save();gfx::Matrix rotation;rotation.setRotate(float(shape_==0?0:angle_()),float(r.x+r.w/2+g.getInternalDeltaX()),float(r.y+r.h/2+g.getInternalDeltaY()));g.concat(rotation);icons_.draw(g,basicShapeIcons[shape_],{r.x+(r.w-11)/2,r.y+(r.h-11)/2,11,11},true);g.restore();}
 };
 void watch(bool enabled){if(watching_==enabled)return;watching_=enabled;for(auto type:{ui::kMouseDownMessage,ui::kFocusLeaveMessage,ui::kFocusEnterMessage,ui::kKeyDownMessage})if(enabled)ui::Manager::getDefault()->addMessageFilter(type,this);else ui::Manager::getDefault()->removeMessageFilter(type,this);}
public:
 BrushShapeWindow(ui::Widget& owner,const PixelFont& font,const Skin& skin,const Skin& icons,std::function<BrushShape()> shape,std::function<double()> angle,std::function<bool()> image,std::function<bool()> valid,std::function<void(BrushShape)> choose,std::function<std::u32string(const char32_t*)> text)
 :PixelDialog(skin,"",ui::PopupWindow::ClickBehavior::DoNothingOnClick,ui::PopupWindow::EnterBehavior::DoNothingOnEnter),font_(font),skin_(skin),icons_(icons),shape_(std::move(shape)),angle_(std::move(angle)),image_(std::move(image)),valid_(std::move(valid)),choose_(std::move(choose)),text_(std::move(text)),owner_(owner){
  setAutoRemap(false);setWantFocus(false);setProperty(std::make_shared<ui::Property>("moonsprite.dialog.fixed-size"));
  useMenuFrame();
  for(int n=0;n<3;++n){buttons_[n]=new Preview(font_,skin_,icons_,n,angle_,[this,n]{this->choose(n);});addChild(buttons_[n]);tips_.addTooltipFor(buttons_[n],utf8Text(text_(basicShapeKeys[n])));}
  Open.connect([this](ui::Event&){watch(true);});Close.connect([this](ui::CloseEvent&){watch(false);});
 }
 ~BrushShapeWindow(){dismiss();watch(false);}
 gfx::Size minimumDialogSize(int)const override{return {popupWidth*uiScale,popupHeight*uiScale};}
 void paintDialogContents(ui::PaintEvent&)override{}
 void onResize(ui::ResizeEvent& event)override{setBoundsQuietly(event.bounds());for(int n=0;n<3;++n)buttons_[n]->setBounds(uiPhysical({padding+n*(buttonSize-1),padding,buttonSize,buttonSize}).offset(bounds().origin()));}
 void show(ui::Widget* widget,gfx::Rect viewport){triggerWidget_=widget;auto trigger=widget->bounds();trigger_=trigger;const auto size=minimumDialogSize(0);setBounds({std::clamp(trigger.x,viewport.x,std::max(viewport.x,viewport.x2()-size.w)),std::clamp(trigger.y2()+uiGap*uiScale,viewport.y,std::max(viewport.y,viewport.y2()-size.h)),size.w,size.h});refresh();openWindow();}
 void refresh(){if(!valid_()){dismiss();return;}for(int n=0;n<3;++n){const bool active=!image_()&&int(shape_())==n;if(buttons_[n]->active!=active){buttons_[n]->active=active;buttons_[n]->invalidate();}}}
 void choose(int n){if(n<0||n>2||!valid_())return;dismiss();choose_(BrushShape(n));}
 void click(int n){buttons_.at(n)->Click();}
 bool selected(int n)const{return buttons_.at(n)->active;}
 std::string hint(int n){return tips_.getTooltipFor(buttons_.at(n));}
 void dismiss(){if(parent())closeWindow(nullptr);watch(false);}
 bool onProcessMessage(ui::Message* message)override{
  if(parent()&&isVisible()){
   if(message->type()==ui::kMouseDownMessage){auto point=static_cast<ui::MouseMessage*>(message)->positionForDisplay(display());if(!bounds().contains(point)&&!trigger_.contains(point))dismiss();}
   if(message->type()==ui::kFocusLeaveMessage&&!static_cast<ui::FocusMessage*>(message)->newFocus()&&!ui::Manager::getDefault()->getFocus())dismiss();
   if(message->type()==ui::kFocusEnterMessage){auto focus=ui::Manager::getDefault()->getFocus();if(focus&&focus!=&owner_&&focus!=triggerWidget_&&focus->window()!=this)dismiss();}
   if(message->type()==ui::kKeyDownMessage&&static_cast<ui::KeyMessage*>(message)->scancode()==ui::kKeyEsc)dismiss();
  }
  if(message->fromFilter())return false;return PixelDialog::onProcessMessage(message);
 }
};
struct BrushShapePopupState final:ui::Property {std::unique_ptr<BrushShapeWindow> window;BrushShapePopupState():ui::Property("moonsprite.brush-shape-popup"){} };
std::shared_ptr<BrushShapePopupState> brushShapePopupState(ui::Widget& owner){return std::dynamic_pointer_cast<BrushShapePopupState>(owner.getProperty("moonsprite.brush-shape-popup"));}
void refreshBrushShapeWindow(ui::Widget& owner){if(auto state=brushShapePopupState(owner);state&&state->window&&state->window->parent())state->window->refresh();}
}
void Editor::brushShapeMenu(){
 if(getProperty("moonsprite.verify-brush-shape")){
  removeProperty("moonsprite.verify-brush-shape");const auto tools=currentTools();const auto values=runtimePreferences_.values;const auto originalDirectory=workspacePresetTestDirectory_;auto directory=assets_.parent_path()/"brush-shape-test-owned"/std::to_string(GetTickCount64());std::filesystem::create_directories(directory);std::ofstream(directory/"test-owned.marker")<<"basic brush selector";workspacePresetTestDirectory_=directory;
  auto dismiss=[&]{if(auto state=brushShapePopupState(*this);state&&state->window)state->window->dismiss();};
  struct Restore{std::function<void()> fn;~Restore(){fn();}}restore{[&]{dismiss();waitToolPreferenceWrites();currentTools()=tools;runtimePreferences_.values=values;workspacePresetTestDirectory_=originalDirectory;configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));refresh();}};
  auto require=[](bool value,const char* reason){if(!value)throw std::runtime_error(reason);};const auto pixels=currentDocument().pixels();const auto history=currentDocument().historySize();
  auto open=[&]{dismiss();brushShapeMenu();manager()->dispatchMessages();auto state=brushShapePopupState(*this);require(state&&state->window&&state->window->parent(),"Shape selector actual nonmodal window");return state;};
  for(int locale=0;locale<9;++locale){runtimePreferences_.set("general.language.Select",std::to_string(locale));runToolCommand("tool.pencil");currentTools().pencilImageBrush.reset();currentTools().pencilImageBrushId.clear();currentTools().pencilImageBrushAngle=37;for(int n=0;n<3;++n){auto state=open();brushShapeButton_->hover();require(status_==preferenceMessage(*this,U"toolOptions.basicBrushes"),"Shape actual localized toolbar hint");auto& popup=*state->window;require(popup.hint(n)==utf8Text(preferenceMessage(*this,basicShapeKeys[n])),"Shape selector actual nine-language tooltips");popup.click(n);require(!popup.parent()&&int(currentTools().brushProfiles[0].shape)==n,"Shape selector native choice closes and selects");}
   if(locale==1||locale==4){auto state=open();manager()->invalidate();manager()->flushRedraw();manager()->dispatchMessages();manager()->flipAllDisplays();writeSmokeFrame(state->window->display()->nativeSurface().get(),directory/("shape-selector-"+std::to_string(locale)+".bmp"));dismiss();}
  }
  for(const char* tool:{"tool.pencil","tool.eraser","tool.line","tool.smooth","tool.selection.brush","tool.airbrush"}){
   runToolCommand(tool);if(std::string(tool)=="tool.selection.brush")useSelectionTool(5);
   const bool air=currentTools().airbrushTool,smooth=currentTools().smoothTool;const int profile=currentTools().eraser?1:0;
   currentTools().brushProfiles[0].size=7;currentTools().brushProfiles[0].opacity=63;currentTools().brushProfiles[0].dither=true;currentTools().brushProfiles[0].ditherStage=3;currentTools().brushProfiles[1].size=9;currentTools().brushProfiles[1].opacity=47;currentTools().smoothBrush.size=11;currentTools().smoothAngle=-37;currentTools().airbrushSettings.scatterRadius=13;currentTools().airbrushSettings.angle=28;
   for(int n=0;n<3;++n){PatternBrush image;image.width=image.height=1;image.coverage={255};currentTools().pencilImageBrush=image;currentTools().pencilImageBrushId="test-image";currentTools().temporaryBrushActive=true;currentTools().fillPattern.texture=FillTexture::Wood;currentTools().fillPattern.brushes={image,image};currentTools().fillPatternCandidates={image,image};auto state=open();for(int c=0;c<3;++c)if(!air&&!smooth&&!currentTools().selectionTool)require(!state->window->selected(c),"Shape selector does not mark a basic preset while image is active");state->window->click(n);
    if(air){require(currentTools().airbrushSettings.shape==BrushShape(n)&&currentTools().pencilImageBrush&&currentTools().temporaryBrushActive&&currentTools().fillPattern.texture==FillTexture::Wood&&currentTools().airbrushSettings.scatterRadius==13&&currentTools().airbrushSettings.angle==28,"Airbrush shape touches only particle shape");}
    else{require(!currentTools().pencilImageBrush&&currentTools().pencilImageBrushId.empty()&&!currentTools().temporaryBrushActive&&currentTools().fillPattern.brushes.empty()&&currentTools().fillPatternCandidates.empty()&&currentTools().fillPattern.texture==FillTexture::Solid,"Basic shape clears actual image/temporary/multi-pattern state");require((smooth?currentTools().smoothBrush.shape:currentTools().brushProfiles[profile].shape)==BrushShape(n),"Shape selector targets current tool adapter");}
    require(currentTools().brushProfiles[0].size==7&&currentTools().brushProfiles[0].opacity==63&&currentTools().brushProfiles[0].dither&&currentTools().brushProfiles[0].ditherStage==3&&currentTools().brushProfiles[1].size==9&&currentTools().brushProfiles[1].opacity==47&&currentTools().smoothBrush.size==11&&currentTools().smoothAngle==-37,"Shape selection preserves size opacity angle and dither");
   }
  }
  runToolCommand("tool.pencil");currentTools().pencilImageBrush.reset();currentTools().pencilImageBrushId.clear();currentTools().temporaryBrushActive=false;currentTools().brushProfiles[0].shape=BrushShape::Line;
  auto state=open();require(state->window->selected(2)&&!state->window->selected(0),"Shape preset checked state");state->window->click(2);require(currentTools().brushProfiles[0].shape==BrushShape::Line&&!state->window->parent(),"Selected shape remains selected and closes");
  state=open();brushShapeMenu();require(!state->window->parent(),"Shape same trigger closes");state=open();ui::KeyMessage escape(ui::kKeyDownMessage,ui::kKeyEsc,ui::kKeyNoneModifier,0,0);state->window->onProcessMessage(&escape);require(!state->window->parent(),"Shape Escape closes");
  state=open();ui::MouseMessage outside(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,{bounds().x,bounds().y});outside.setDisplay(display());state->window->onProcessMessage(&outside);require(!state->window->parent(),"Shape outside click closes");
  state=open();imageBrushButton_->requestFocus();manager()->dispatchMessages();require(!state->window->parent(),"Shape focus on another control closes");state=open();manager()->freeFocus();ui::FocusMessage blur(ui::kFocusLeaveMessage,this,nullptr);state->window->onProcessMessage(&blur);require(!state->window->parent(),"Shape application blur closes");requestFocus();state=open();runToolCommand("tool.fill");require(!state->window->parent(),"Shape tool switch closes");
  runToolCommand("tool.pencil");auto persistedShape=currentTools().brushProfiles[0].shape;waitToolPreferenceWrites();loadSessionToolPreferences(false);require(currentTools().brushProfiles[0].shape==persistedShape,"Shape actual production preference roundtrip");
  require(currentDocument().pixels()==pixels&&currentDocument().historySize()==history,"Shape settings leave artwork and history unchanged");
  return;
 }
 if(pending_!=Pending::None||currentDocument().active()||smoothDragging_||airbrushDragging_)return;
 auto state=brushShapePopupState(*this);if(!state){state=std::make_shared<BrushShapePopupState>();setProperty(state);}if(state->window&&state->window->parent()){state->window->dismiss();return;}
 const int mode=currentTools().airbrushTool?1:currentTools().smoothTool?2:currentTools().selectionTool?3:0;
 const auto tool=activeRailTool();const auto document=currentDocument().identity();configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));
 auto trigger=mode==1?airbrushShapeButton_:mode==2?static_cast<PixelButton*>(smoothControls_[0].first):brushShapeButton_;
 state->window=std::make_unique<BrushShapeWindow>(*this,font_,skin_,toolIcons_,[this,mode]{return mode==1?currentTools().airbrushSettings.shape:mode==2?currentTools().smoothBrush.shape:currentTools().brushProfiles[currentTools().eraser?1:0].shape;},[this,mode]{return mode==1?0.:mode==2?double(currentTools().smoothAngle):currentTools().pencilImageBrushAngle;},[this,mode]{return mode==0&&!currentTools().pencilImageBrushId.empty()&&procedural::kind(currentTools().pencilImageBrushId)<0;},[this,tool,document]{return documentOpen_&&!homeOpen_&&pending_==Pending::None&&currentDocument().identity()==document&&activeRailTool()==tool&&!currentDocument().active()&&!smoothDragging_&&!airbrushDragging_;},[this,mode](BrushShape shape){if(mode==1){currentTools().airbrushSettings.shape=shape;saveAirbrushPreferences();layoutToolOptions();invalidateRect(canvasViewport());}else runShortcutCommand(shape==BrushShape::Round?"brushShapeRound":shape==BrushShape::Square?"brushShapeSquare":"brushShapeLine");},[this](const char32_t* key){return preferenceMessage(*this,key);});
 state->window->setDisplay(display(),false);state->window->show(trigger,display()->bounds());
}

gfx::Rect Editor::toolPopupBounds(ui::Widget* trigger,int width,int height){

    const auto view=display()->bounds(),at=trigger->bounds();

    return {std::clamp(at.x,view.x,std::max(view.x,view.x2()-width*uiScale)),std::clamp(at.y2()+uiGap*uiScale,view.y,std::max(view.y,view.y2()-height*uiScale)),width*uiScale,height*uiScale};

  }

void Editor::showPropertyRange(PixelEntry* entry,int minimum,int maximum){

    if(!isVisible() || !entry->isEnabled() || !entry->isVisible() || pending_!=Pending::None)return;

    closeParameterRange();
    if(propertyRangePopup_)propertyRangePopup_->closeWindow(nullptr);

    propertyRangePopup_=std::make_unique<ToolPropertyPopup>(skin_,font_,U"");

    // All toolbar fields use the compact menu frame and the shared slider.
    constexpr int inset=2*UiSpacing::related;
    constexpr int sliderWidth=104;
    auto& popup=*propertyRangePopup_;
    popup.useMenuFrame();
    popup.setDisplay(display(),false);
    popup.setBounds(toolPopupBounds(entry,sliderWidth+2*inset,textControlHeight+2*inset));

    // FocusEnter can open the flyout before the initiating MouseDown is

    // dispatched. Keep that same click on the owner from closing it again.

    popup.setClickBehavior(ui::PopupWindow::ClickBehavior::CloseOnClickOutsideHotRegion);

    gfx::Region hotRegion;

    for(const auto& area:{entry->bounds(),popup.bounds()})hotRegion|=gfx::Region(gfx::Rect(display()->nativeWindow()->pointToScreen(area.origin()),area.size()));

    popup.setHotRegion(hotRegion);

    const int factor=entry->numericStep>0&&entry->numericStep<1?int(std::round(1/entry->numericStep)):1;
    auto range=new PixelSlider(font_,skin_);propertyRangeSlider_=range;range->minimum=minimum*factor;range->maximum=maximum*factor;range->percentage=entry->suffix==U"%";range->numberSuffix=entry->suffix;if(factor!=1)range->valueLabel=[factor,entry](int value){std::ostringstream out;out<<double(value)/factor;return unicodeText(out.str())+entry->suffix;};

    try{range->value=std::clamp(int(std::floor((entry->deferredNumeric&&entry->numericValue?entry->numericValue():std::stod(entry->text()))*factor+.5)),minimum*factor,maximum*factor);}catch(...){range->value=minimum;}

    range->changed=[entry,factor](int value){std::ostringstream out;out<<double(value)/factor;entry->setText(out.str());entry->Change();};

    popup.place(range,{inset,inset,sliderWidth,textControlHeight});popup.openWindow();

  }

void Editor::showBrushRange(bool opacity) {

    if(currentTools().handTool || pending_!=Pending::None)return;
    // Legacy shape outline width is plain NumberInput, without brush flyout.
    if(currentTools().shapeTool&&(currentTools().shapeKind==ShapeKind::RectangleOutline||currentTools().shapeKind==ShapeKind::EllipseOutline))return;

    if((currentTools().airbrushTool&&opacity)||(currentTools().selectionTool&&currentTools().selectionKind==5&&!opacity)||(currentTools().shapeTool&&(currentTools().shapeKind==ShapeKind::Line||currentTools().shapeKind==ShapeKind::Curve)))openParameterRange(opacity?brushOpacityInput_:brushSizeInput_,opacity?0:1,opacity?100:64);else showPropertyRange(opacity?brushOpacityInput_:brushSizeInput_,opacity?0:1,opacity?100:64);

  }

gfx::Rect Editor::homeBounds() const {

    const auto rc=uiLogical(bounds());const int width=std::min(584,rc.w-2*UiSpacing::padding);

    const int top=Layout::documentY+Layout::projectTabHeight+UiSpacing::group;
    return {rc.x+(rc.w-width)/2,rc.y+top,width,rc.h-top-Layout::statusHeight-UiSpacing::group};

  }

int Editor::homeBannerHeight() const {const auto box=homeBounds();return std::max(1,box.w*110/560);}

int Editor::homeContentY() const {return homeBounds().y+28+UiSpacing::group+homeBannerHeight()+UiSpacing::group;}

int Editor::homeLeftWidth() const {auto& owner=const_cast<Editor&>(*this);return std::min(std::max({168,font_.measure(preferenceMessage(owner,U"home.newSprite"))+45,font_.measure(preferenceMessage(owner,U"home.openSprite"))+45}),(homeBounds().w-UiSpacing::group)/2);}

std::filesystem::path Editor::homeRecentPath() const {return palettePreferencePath().parent_path()/"home-recent.txt";}

void Editor::recordHomeRecent(const std::filesystem::path& path){if(path.empty()||(smoke_&&recentSettingsOverride_.empty()))return;if(recent::record(homeRecent_,path.u8string(),recent::now())){recentErrors_.erase(path.u8string());saveRecentProjects();updateRecentMenu();if(homeOpen_&&homeSection_==0)loadHomeSection();}}

void Editor::loadHomeSection() {

    homeEntries_.clear();homeScroll_=homeScrollPixels_=0;

    if(homeSection_==1)loadGallery();
    if(homeSection_==3)loadHomeFolder();
    if(homeSection_==0)for(const auto& value:homeRecent_)homeEntries_.push_back({unicodeText(recent::baseName(value.path)),std::filesystem::u8path(value.path),{}});

    if(homeSection_==2){loadRecoveries();for(const auto& row:recoveryCatalog_.rows())homeEntries_.push_back({unicodeText(row.name),recoveryDirectory()/std::filesystem::u8path(row.id+".moonsprite"),row.id});}

  }

void Editor::layoutHome() {

    if(homeActions_.empty())return;
    configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));
    auto message=[this](const char* key){return preferenceMessage(*this,unicodeText(key));};
    homeActions_[0]->caption=message("home.newSprite");homeActions_[1]->caption=message("home.openSprite");homeActions_[2]->caption=message("home.projectBackups");homeActions_[3]->caption=message("home.steamWishlist");
    for(int i=0;i<3;++i)if(auto entry=dynamic_cast<HomeEntryButton*>(homeActions_[i])){static const char* keys[]{"home.newSpriteDetail","home.openSpriteDetail","home.openProjectBackups"};entry->detail=message(keys[i]);}
    homeReturn_->caption=preferencesLanguage(*this)->locale==0?U"返回最近工程":U"Return to recent project";
    HomeLoadingMotion::get(*this)->sync(homeOpen_&&((homeSection_==1&&galleryLoading_)||(homeSection_==3&&folderLoading_)),toDisplay(homeBounds()));
    auto syncNews=[this]{if(!homeAnnouncements_)return;for(auto child:homeAnnouncements_->children())if(auto card=dynamic_cast<HomeAnnouncementButton*>(child)){
      auto body=[card]{auto area=card->bounds();area.h+=3*uiScale;return area;};const auto viewport=homeAnnouncements_->bounds();
      const auto area=homeOpen_&&viewport.intersects(card->bounds())&&card->isVisible()?body():gfx::Rect{};
      ui_motion::EmbeddedEntranceLayer::sync(*card,homeOpen_?1:0,area,[card](ui::Widget& widget){return &widget==card;},"moonsprite.news-content-motion",false,[this,card]{auto area=card->bounds();area.h+=3*uiScale;gfx::Region region(area&homeAnnouncements_->bounds());if(pending_!=Pending::None&&!ui_motion::EmbeddedEntranceLayer::active(*this))region-=gfx::Region(dialogDisplayBounds());if(display())for(auto window:display()->getWindows())if(window!=this->window()&&window->isVisible()&&!ui_motion::paintsToGroup(*window))region-=gfx::Region(window->bounds());return region;},nullptr,body,ui_motion::Channel::Normal,3*uiScale);
    }};


    const bool shown=homeOpen_;const bool usable=shown && pending_==Pending::None;

    const auto box=homeBounds();const int left=homeLeftWidth(),right=box.x+left+UiSpacing::group,width=box.w-left-UiSpacing::group;
    if(auto logo=findChildT<HomeLogoButton>("moonsprite.home-logo-action")){logo->setBounds(uiPhysical({box.x,box.y,28,28}));logo->setEnabled(usable);logo->setVisible(shown);if(!shown)logo->reset();}

    if(homeBannerPane_){homeBannerPane_->setLanguage(preferencesLanguage(*this));homeBannerPane_->setBounds(uiPhysical({box.x,box.y+28+UiSpacing::group,box.w,homeBannerHeight()}));homeBannerPane_->setVisible(shown);homeBannerPane_->setEnabled(usable);homeBannerPane_->setActive(shown);if(shown&&(homeBannerInitialized_||!recentSettingsOverride_.empty())&&(!smoke_||!recentSettingsOverride_.empty()))homeBannerPane_->start(galleryDirectory());}
    const int top=homeContentY(),resourceTop=top+homeResourceOffset;
    const auto resourceViewport=uiPhysical(gfx::Rect(box.x,resourceTop,left,std::max(1,box.y2()-resourceTop)));
    const auto steamCaption=message("home.steamWishlist");
    const auto steamLayout=[&](int w){return HomeSteamLayout(font_,std::max(1,w),steamCaption);};
    auto* tips=homeAnnouncements_->findChildT<HomeTipsPanel>("home-software-tips");
    tips->sync(shown,preferencesLanguage(*this)->locale!=0);
    const auto resourceHeight=[&](const HomeSteamLayout& steam,int tipsHeight){
      return steam.height+UiSpacing::group+tipsHeight+UiSpacing::group;
    };
    auto steam=steamLayout(left);

    homeAnnouncements_->setLanguage(preferencesLanguage(*this));
    homeAnnouncements_->setVisible(shown);
    homeAnnouncements_->setEnabled(usable);
    homeAnnouncements_->setBounds(resourceViewport);
    homeAnnouncements_->setNewsVisible(false);
    int tipsHeight=shown?tips->height(std::max(1,left),false):0;
    const bool resourceScroll=resourceHeight(steam,tipsHeight)*uiScale>resourceViewport.h;
    const int sideWidth=std::max(1,left-(resourceScroll?6:0));
    if(resourceScroll){
      steam=steamLayout(sideWidth);
      if(shown)tipsHeight=tips->height(sideWidth,true);
    }
    homeAnnouncements_->configure(resourceHeight(steam,tipsHeight));
    const int resourceOffset=homeAnnouncements_->offset();
    const int steamTop=resourceTop-resourceOffset;
    const auto tipsBox=uiPhysical({box.x,steamTop+steam.height+UiSpacing::group,sideWidth,tipsHeight});
    tips->setEnabled(usable);
    tips->place(tipsBox,resourceViewport,shown,resourceScroll);
    for(std::size_t i=0;i<homeActions_.size();++i){
      auto* action=homeActions_[i];
      const bool primary=i<3;
      gfx::Rect row(box.x,primary?top+int(i)*homeEntryStep:resourceTop-resourceOffset,sideWidth,homeEntryHeight);
      if(i==3)row={box.x+6,steamTop+steam.height-6-steam.actionHeight,std::max(1,sideWidth-12),steam.actionHeight};
      action->paletteViewport=primary?std::function<gfx::Rect()>{}:std::function<gfx::Rect()>{[resourceViewport]{return resourceViewport;}};
      action->setBounds(uiPhysical(row));
      action->setVisible(shown&&(primary||resourceViewport.intersects(action->bounds())));
      action->setEnabled(usable);
    }

    homeReturn_->setVisible(shown && documentOpen_);homeReturn_->setBounds(uiPhysical(gfx::Rect(box.x2()-96-UiSpacing::related-94,box.y+8,94,textControlHeight)));

    homeReturn_->setEnabled(usable);
    for(int i=0;i<5;++i)if(auto link=findChildT<HomeLinkButton>(("home-link-"+std::to_string(i)).c_str())){link->setVisible(shown);link->setEnabled(usable);link->setBounds(uiPhysical({box.x2()-96+i*19,box.y+8,20,20}));if(layerTooltips_){static const char* keys[]{"home.qqDescription","home.communityDescription","home.steamDescription","home.githubDescription","home.languageDescription"};layerTooltips_->addTooltipFor(link,utf8Text(message(keys[i])));}}


    const int toolsWidth=homeSection_==0?57:homeSection_==2?15:43;const int tabSpace=std::max(1,width-toolsWidth-UiSpacing::related);
    auto sectionLabel=[&](const home::Section& section){return section.kind=="folder"?unicodeText(section.name):message(section.kind=="recent"?"home.section.recent":section.kind=="gallery"?"home.section.galleryTab":"home.section.recovery");};
    std::vector<std::size_t> sectionIndices;int preferredTab=76;for(std::size_t i=0;i<homeSections_.size();++i){const auto& section=homeSections_[i];if(section.kind=="recovery"&&recoveryCatalog_.rows().empty())continue;sectionIndices.push_back(i);preferredTab=std::max(preferredTab,std::min(150,font_.measure(sectionLabel(section))+12));}
    const int sectionCount=int(sectionIndices.size());const int visibleTabs=std::min(sectionCount,std::max(1,(tabSpace-19)/preferredTab));const int tabWidth=std::min(preferredTab,std::max(1,(tabSpace-(visibleTabs<sectionCount?19:0))/std::max(1,visibleTabs)));
    while(homeTabs_.size()<homeSections_.size()){const auto slot=homeTabs_.size();auto b=button(U"",[this,slot]{if(slot<homeSections_.size())selectHomeSection(homeSections_[slot].id);});homeTabs_.push_back(b);}
    const auto active=std::find_if(homeSections_.begin(),homeSections_.end(),[this](const auto& section){return section.id==homeSectionId_;});const auto activeIndex=std::size_t(active-homeSections_.begin());const auto activePosition=std::find(sectionIndices.begin(),sectionIndices.end(),activeIndex);const bool activeOverflow=activePosition!=sectionIndices.end()&&int(activePosition-sectionIndices.begin())>=visibleTabs;
    for(std::size_t i=0;i<homeTabs_.size();++i){auto b=homeTabs_[i];const auto at=std::find(sectionIndices.begin(),sectionIndices.end(),i);const int position=int(at-sectionIndices.begin());const bool visible=at!=sectionIndices.end()&&(position<visibleTabs-(activeOverflow?1:0)||(activeOverflow&&i==activeIndex));const int slot=activeOverflow&&i==activeIndex?visibleTabs-1:position;b->setVisible(shown&&visible);b->setEnabled(usable);if(i<homeSections_.size()){const auto& entry=homeSections_[i];b->caption=sectionLabel(entry);b->active=entry.id==homeSectionId_;if(layerTooltips_)layerTooltips_->addTooltipFor(b,utf8Text(entry.kind=="folder"?unicodeText(entry.directory):b->caption));}b->setBounds(uiPhysical(gfx::Rect(right+slot*(tabWidth-1),top,std::max(1,tabWidth),textControlHeight)));}
    homeMore_->setVisible(shown&&visibleTabs<sectionCount);homeMore_->setEnabled(usable);homeMore_->setBounds(uiPhysical({right+visibleTabs*(tabWidth-1),top+textControlHeight-15,15,15}));homeManage_->setVisible(shown);homeManage_->setEnabled(usable);

    const int recentToolsY=top+textControlHeight-15,listTop=top+textControlHeight+UiSpacing::related+Layout::inset;
    std::vector<PixelButton*> tools;
    if(homeSection_==0)tools={recentPrivacy_,recentRefresh_,recentClear_,homeManage_};
    else if(homeSection_==2)tools={homeManage_};
    else tools={galleryFolder_,recentRefresh_,homeManage_};
    for(auto control:{recentPrivacy_,recentRefresh_,recentClear_,galleryFolder_})if(control)control->setVisible(false);
    int toolX=box.x2()-toolsWidth;for(auto control:tools)if(control){control->setBounds(uiPhysical({toolX,recentToolsY,15,15}));control->setVisible(shown);control->setEnabled(usable);toolX+=14;}
    if(recentPrivacy_)recentPrivacy_->icon=recentHidden_?"eyeOff":"eye";
    if(layerTooltips_){auto tip=[&](ui::Widget* control,const char* key){if(control)layerTooltips_->addTooltipFor(control,utf8Text(message(key)));};tip(homeActions_[0],"home.newSpriteDetail");tip(homeActions_[1],"home.openSpriteDetail");tip(homeActions_[2],"home.openProjectBackups");tip(homeActions_[3],"home.steamDescription");tip(homeMore_,"home.moreSections");tip(homeManage_,"home.manageSections");tip(recentPrivacy_,recentHidden_?"home.showRecentProjects":"home.hideRecentProjects");tip(recentRefresh_,"home.refreshSection");tip(recentClear_,"home.clearUnpinned");tip(galleryFolder_,homeSection_==1?"home.openGalleryFolder":"home.openSectionFolder");}

    if(recentClear_)recentClear_->setEnabled(usable&&std::any_of(homeRecent_.begin(),homeRecent_.end(),[](const auto& v){return !v.pinned;}));
    auto viewport=uiPhysical(gfx::Rect(right+Layout::inset,listTop,std::max(1,width-2*Layout::inset),std::max(1,box.y2()-listTop-Layout::inset)));

    if(homeScrollBar_)homeScrollBar_->setVisible(false);
    for(auto row:homeRows_)row->setVisible(false);
    if(recentPane_){
      recentPane_->setProperty(preferencesLanguage(*this));recentPane_->setVisible(shown);recentPane_->setEnabled(usable);
      if(!shown){if(auto retry=findChildT<PixelButton>("home-section-retry"))retry->setVisible(false);recentPane_->setActive(false);syncNews();return;}
      recentPane_->setBounds(viewport);
      recentPane_->setCacheDirectory(homeSection_==2?std::filesystem::path{}:smoke_&&recentSettingsOverride_.empty()?std::filesystem::path{}:(recentSettingsOverride_.empty()?homeRecentPath().parent_path():recentSettingsOverride_)/"project-preview-cache");
      recentPane_->setRecovery(homeSection_==2);recentPane_->setDensity(homeSection_==2?1:recentDensity_);recentPane_->setFolder(homeSection_==3);recentPane_->setGallery(homeSection_==1||homeSection_==3);
      if(homeSection_==2){homeFilesHidden_=false;recentPane_->setRecoveries(recoveryCatalog_.rows(),recoveryDirectory(),recoveryPreferences_.retentionDays);}
      else{auto visible=homeSection_==3?folderProjects_:homeSection_==1?galleryProjects_:homeRecent_;const auto originalCount=visible.size();visible.erase(std::remove_if(visible.begin(),visible.end(),[this](const auto& p){return !home::matches(p.path,homeFormats_);}),visible.end());homeFilesHidden_=visible.size()!=originalCount;recentPane_->setProjects(visible,recentErrors_,homeSection_==0&&recentHidden_);}
      recentPane_->setActive(true);
    }



    if(auto retry=findChildT<PixelButton>("home-section-retry")){
      const bool loading=homeSection_==2?recoveryCatalog_.status()==recovery::CatalogStatus::Loading:homeSection_==3?folderLoading_:homeSection_==1&&galleryLoading_;
      const bool failed=homeSection_==2?recoveryCatalog_.status()==recovery::CatalogStatus::Failed:homeSection_==3?!folderError_.empty():homeSection_==1&&!galleryError_.empty();
      retry->caption=message("home.retry");
      retry->setVisible(shown&&recentPane_&&recentPane_->count()==0&&!loading&&failed);
      retry->setEnabled(usable&&!loading);
      const int retryWidth=std::max(64,font_.measure(retry->caption)+20);
      retry->setBounds(uiPhysical({right+std::max(0,(width-retryWidth)/2),listTop+std::max(0,viewport.h/uiScale-26),std::min(width,retryWidth),21}));
    }

    syncNews();
  }

void Editor::showHome(bool open) {
    closeTemporaryColumn(*this);

    if(open&&colorEditorPopup_&&colorEditorPopup_->isVisible())colorEditorPopup_->closeWindow(nullptr);

    if(pending_!=Pending::None || currentDocument().active())return;

    if(open && advancedActive())changeAdvancedMode(0);
    currentPlayback().playing=false;

    if(open && !homeOpen_){homeVisibility_.clear();for(auto child:children())homeVisibility_.push_back({child,!child->hasFlags(ui::HIDDEN)});loadHomeSection();if(homeBannerPane_&&(homeBannerInitialized_||!recentSettingsOverride_.empty())&&(!smoke_||!recentSettingsOverride_.empty()))homeBannerPane_->start(galleryDirectory(),true);}

    homeOpen_=open;refresh();

  }

void Editor::applyHomeVisibility() {

    if(homeOpen_){for(auto child:children())if(child!=modalSurface_ && child!=menuBar_ && child!=homeButton_ && child!=discard_ && child!=keep_ && child!=dialogClose_ && child!=saveBeforeClose_ && child!=paletteInput_)child->setVisible(false);}

    if(homeOpen_)layoutDocumentTab();

    layoutHome();if(pending_==Pending::OpenError)layoutModal();if(pending_==Pending::Preferences)layoutPreferences(modalBounds(uiLogical(clientBounds())));

  }

void Editor::createHome() {

    auto image=[&](const std::filesystem::path& path){const auto patch=importSkinPng(path,2048);const auto& b=*patch.bitmap;auto surface=os::instance()->makeRgbaSurface(b.width,b.height);surface->clear();{os::SurfaceLock lock(surface.get());for(int y=0;y<b.height;++y)for(int x=0;x<b.width;++x){const auto p=b.pixels[y*b.width+x];surface->putPixel(gfx::rgba(p&255,(p>>8)&255,(p>>16)&255,p>>24),x,y);}}return surface;};

    homeLogo_=image(assets_/"home/logo.png");addChild(new HomeLogoButton(*this,font_,skin_));homeBannerPane_=new HomeBannerPane(font_,skin_,toolIcons_,assets_);addChild(homeBannerPane_);homeBannerPane_->open=[this](const auto& banner){openHomeBanner(banner);};homeBannerPane_->author=[this](const std::string& url){try{homeBannerAuthorLauncher_(url);}catch(const std::exception& e){status_=unicodeText(e.what());invalidate();}};

    loadRecentProjects();

    homeAnnouncements_=new HomeAnnouncementsPane(font_,skin_,[this](std::size_t index){showLatestRelease(index,releaseNotesVerify_);},[this]{layoutHome();});addChild(homeAnnouncements_);
    auto action=[&](const char32_t* title,const char* icon,std::function<void()> run={}){PixelButton* b=nullptr;if(homeActions_.size()==3){auto steam=new DialogBackground<HomeSteamButton>(font_,skin_,run);configureDialogBackground(steam);addChild(steam);b=steam;}else if(homeActions_.size()<3){b=new HomeEntryButton(font_,skin_,run?run:[]{});addChild(b);}else b=button(title,run?run:[]{});b->iconSkin=&toolIcons_;b->icon=icon;b->iconWithCaption=true;if(homeActions_.size()<3)ui_motion::markActionContent(*b,true);b->setEnabled(bool(run));homeActions_.push_back(b);};

    action(U"新建精灵","plus",[this]{ask(Pending::New);});action(U"打开精灵","folderOpen",[this]{chooseProject();});action(U"工程备份","save",[this]{try{const auto directory=projectBackupPolicy().directory;std::filesystem::create_directories(directory);projectFolderLauncher_(directory);}catch(const std::exception& e){status_=preferenceMessage(*this,U"home.openProjectBackupsFailed")+U" "+unicodeText(e.what());invalidate();}});action(U"Steam 愿望单","link",[this]{try{homeBannerAuthorLauncher_("https://store.steampowered.com/search/?term=MoonSprite");}catch(const std::exception& e){status_=unicodeText(e.what());invalidate();}catch(...){status_=preferenceMessage(*this,U"home.openLinkFailed");invalidate();}});

    homeActions_[3]->iconWithCaption=false;homeActions_[3]->icon.clear();
    homeAnnouncements_->addChild(new HomeTipsPanel(font_,skin_,assets_/"home"/"software-tips.md",[this]{showUsageTips();}));


    for(int i=0;i<3;++i){const char32_t* titles[]{U"最近文件",U"画廊",U"恢复"};auto b=button(titles[i],[this,i]{if(std::size_t(i)<homeSections_.size())selectHomeSection(homeSections_[i].id);});homeTabs_.push_back(b);}

    homeReturn_=button(U"返回最近工程",[this]{showHome(false);});
    for(int kind=0;kind<5;++kind){auto link=new HomeLinkButton(font_,skin_,kind,[this,kind]{if(kind<4){static const char* urls[]{"https://qm.qq.com/q/3OUXtFg4lW","https://moonsprite.art","https://store.steampowered.com/search/?term=MoonSprite","https://github.com/MoonPixelTeam/moonsprite"};try{homeBannerAuthorLauncher_(urls[kind]);}catch(const std::exception& e){status_=unicodeText(e.what());invalidate();}catch(...){status_=preferenceMessage(*this,U"home.openLinkFailed");invalidate();}return;}
      configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));HomeLanguageDialog popup(font_,skin_,toolIcons_,runtimePreferences_.index("general.language.Select"),preferencesLanguage(*this),[this](int locale){try{auto next=runtimePreferences_;next.set("general.language.Select",std::to_string(locale));if(!smoke_||!recentSettingsOverride_.empty()){if(!smoke_&&!runtimePreferencesReadable_)throw std::runtime_error("Original preferences unreadable; file preserved");const auto bytes=next.encode();const auto file=(smoke_?recentSettingsOverride_:palettePreferencePath().parent_path())/"editor-preferences.txt";std::filesystem::create_directories(file.parent_path());writeExportBytesAtomic(file,{bytes.begin(),bytes.end()});}runtimePreferences_=std::move(next);refresh();return true;}catch(const std::exception& e){status_=unicodeText(e.what());invalidate();return false;}});popup.setDisplay(display(),false);const auto file=(smoke_?recentSettingsOverride_:palettePreferencePath().parent_path())/"home-language-v3-layout.txt";const bool persistGeometry=!smoke_||!recentSettingsOverride_.empty();gfx::Rect geometry;bool readable=true;if(persistGeometry)try{if(std::filesystem::exists(file)){std::ifstream input(file);std::string tag;int x,y,w,h;if(!(input>>tag>>x>>y>>w>>h)||tag!="home-language-v3"||w<1||h<1||w>32768||h>32768)throw std::runtime_error("Invalid language window geometry");geometry={x,y,w,h};}}catch(const std::exception& e){readable=false;status_=unicodeText(e.what());}const auto size=popup.minimumDialogSize(geometry.w>0?geometry.w:380*uiScale);if(geometry.isEmpty()){const int w=std::max(380*uiScale,size.w),h=std::max(540*uiScale,size.h);geometry={bounds().center().x-w/2,bounds().center().y-h/2,w,h};}geometry.w=std::max(size.w,std::min(geometry.w,480*uiScale));geometry.h=std::max(size.h,std::min(geometry.h,620*uiScale));ui::fit_bounds(display(),&popup,geometry,[](const gfx::Rect& area,gfx::Rect& frame,auto){ui::limit_with_workarea(area,frame);});popup.openWindowInForeground();if(persistGeometry&&readable)try{const auto r=popup.bounds();const auto encoded=std::string("home-language-v3 ")+std::to_string(r.x)+" "+std::to_string(r.y)+" "+std::to_string(r.w)+" "+std::to_string(r.h)+"\n";std::filesystem::create_directories(file.parent_path());writeExportBytesAtomic(file,{encoded.begin(),encoded.end()});}catch(const std::exception& e){status_=unicodeText(e.what());}requestFocus();refresh();});link->setId(("home-link-"+std::to_string(kind)).c_str());addChild(link);}

    recentPane_=new RecentProjectsPane(font_,skin_,toolIcons_);addChild(recentPane_);
    recentPane_->setProperty(std::make_shared<ControlUnderlay>([this](ui::Graphics& target){
      if(!homeOpen_||pending_!=Pending::None)return false;
      // The list's shared panel material is the only background under cards.
      // Avoid replaying home branding, resources and every sibling per row.
      ui::Graphics background(target.display(),base::AddRef(target.getInternalSurface()),bounds().x,bounds().y);
      background.saveClip();background.clipRect(target.getClipBounds().offset(recentPane_->bounds().origin()-bounds().origin()));
      auto list=uiLogical(recentPane_->bounds().offset(-bounds().origin()));list.x-=Layout::inset;list.w+=2*Layout::inset;list.h+=Layout::inset;
      {UiPaintScale scale(background);background.fillRect(skin_["panel"],list);skin_.draw(background,"panel_outer",list);}
      background.restoreClip();return true;
    }));
recentPane_->densityChanged=[this](int value){recentDensity_=value;if(smoke_&&recentSettingsOverride_.empty())return;try{const auto dir=recentSettingsOverride_.empty()?homeRecentPath().parent_path():recentSettingsOverride_;std::filesystem::create_directories(dir);const std::string text=value==0?"small":value==2?"large":"medium";writeExportBytesAtomic(dir/"moonsprite.home-project-layout.v1",{text.begin(),text.end()});}catch(...){}};
    recentPane_->open=[this](const std::string& path,bool background){if(homeSection_==2){const auto id=std::filesystem::u8path(path).stem().u8string();if(auto record=recoveryCatalog_.find(id))restoreRecovery(std::filesystem::u8path(path),id,unicodeText(record->name));}else openRecentProject(path,background);};recentPane_->pin=[this](const std::string& path){if(homeSection_==1||homeSection_==3)toggleGalleryPin(path);else{recent::togglePin(homeRecent_,path);recentChanged();}};recentPane_->remove=[this](const std::string& path){if(homeSection_==2)discardHomeRecovery(std::filesystem::u8path(path).stem().u8string());else if(homeSection_==1)deleteGalleryProject(path);else if(homeSection_==0)removeRecentProject(path);};recentPane_->folder=[this](const std::string& path){openRecentFolder(path);};recentPane_->reordered=[this](std::vector<std::string> paths){if(homeSection_==0){recent::reorder(homeRecent_,paths);recentChanged();}};
    auto recentTool=[&](const char* icon,std::function<void()> action){auto b=button(U"",std::move(action));b->iconSkin=&toolIcons_;b->icon=icon;b->skinStyle="icon_button";return b;};
    recentPrivacy_=recentTool("eye",[this]{toggleRecentPrivacy();});recentRefresh_=recentTool("refresh",[this]{if(homeSection_==0)loadRecentProjects();loadHomeSection();refresh();});recentClear_=recentTool("clearRecords",[this]{recent::clear(homeRecent_);recentChanged();});

    galleryFolder_=recentTool("folderOpen",[this]{if(auto f=activeHomeFolder()){try{if(!std::filesystem::is_directory(std::filesystem::u8path(f->directory)))throw std::runtime_error("Folder is unavailable");projectFolderLauncher_(std::filesystem::u8path(f->directory));}catch(const std::exception& e){status_=unicodeText(e.what());invalidate();}}else openGalleryFolder();});
    auto retry=button(U"",[this]{loadHomeSection();refresh();});retry->setId("home-section-retry");retry->setVisible(false);

    homeManage_=recentTool("properties",[this]{showHomeSectionManager();});homeMore_=recentTool("more",[this]{showHomeOverflow();});

    layoutHome();

  }

void Editor::paintWorkLayer(ui::Graphics& g,const gfx::Rect& rc) {
    if(advancedActive()){g.fillRect(skin_["background"],rc);if(advancedMode_==1)g.fillRect(skin_["panel"],gfx::Rect(0,0,rc.w,Layout::optionsHeight+Layout::gap));return;}

    const int top=Layout::documentY+Layout::projectTabHeight-1;

    g.fillRect(skin_["panel"],gfx::Rect(0,top,rc.w,rc.h-top));

    g.fillRect(gfx::rgba(0,0,0,255),gfx::Rect(0,top,rc.w,1));

    g.fillRect(gfx::rgba(66,79,103,255),gfx::Rect(0,top+1,rc.w,1));

  }

void Editor::paintDocumentTab(ui::Graphics& g) {
    if(advancedActive())return;

    const auto rc=uiLogical(clientBounds());g.saveClip();g.clipRect({0,Layout::documentY,std::max(1,rc.w-17),Layout::projectTabHeight});
    // Fragmented parent damage often lies entirely outside the project strip.
    // Respect the actual transformed clip before visiting every open project.
    if(g.getClipBounds().isEmpty() && !(smoke_ && _wgetenv(L"MOONSPRITE_PROJECT_TAB_REFERENCE"))){g.restoreClip();return;}

    const bool live=bool(g.display());auto motion=live?DocumentTabMotion::get(*this):std::shared_ptr<DocumentTabMotion>{};if(motion){std::set<std::uint64_t> identities;for(std::size_t i=0;i<projects_.size();++i)identities.insert(projectDocument(i).identity());motion->prune(identities);}const auto now=ui_motion::Clock::now();
    for(std::size_t i=0;i<projects_.size();++i){if(projectTabRects_[i].isEmpty())continue;const auto& value=projectDocument(i);auto tab=uiLogical(projectTabRects_[i]);tab.offset(-bounds().x/uiScale,-bounds().y/uiScale);const bool active=i==activeProject_ && !homeOpen_;

      if(motion){auto state=motion->state(value.identity(),projectTabRects_[i]);ui_motion::stateMaterials(*this,g,"material",active?"active":"inactive",ui_motion::Channel::Fast,[&](const auto& visual){skin_.draw(g,std::string("project_tab.")+visual,tab);},now,state);}else skin_.draw(g,active?"project_tab.active":"project_tab.inactive",tab);

      const auto ink=font_.inkBounds(value.name());const int width=std::max(0,std::min(ink.w,tab.w-2*Layout::inset-11-uiGap-(value.dirty()?3+uiGap:0)));

      const int contentTop=tab.y+1,contentHeight=tab.h-2,textY=contentTop+(contentHeight-ink.h)/2+1;
      g.saveClip();g.clipRect({tab.x+Layout::inset,contentTop,width,contentHeight});font_.draw(g,value.name(),tab.x+Layout::inset-ink.x,textY-ink.y,skin_["text"]);g.restoreClip();

      if(value.dirty())g.fillRect(gfx::rgba(41,121,255,255),{tab.x+Layout::inset+width+uiGap,textY+(ink.h-3)/2,3,3});

    }g.restoreClip();

  }

void Editor::paintHome(ui::Graphics& g) {

    UiPaintScale scale(g);const auto rc=uiLogical(clientBounds()),absolute=homeBounds();auto box=absolute;box.offset(-bounds().x/uiScale,-bounds().y/uiScale);

    g.fillRect(skin_["background"],rc);

    if(documentOpen_)paintDocumentTab(g);

    auto text=[&](const std::u32string& title,int x,int y,bool muted=false){font_.draw(g,title,x,y,skin_[muted?"muted":"text"]);};

    g.save();if(auto logo=findChildT<HomeLogoButton>("moonsprite.home-logo-action");logo&&g.display()){
      const double angle=logo->angle();if(logo->spinning()){gfx::Matrix rotation;rotation.setRotate(float(angle),float(box.x+14+g.getInternalDeltaX()),float(box.y+14+g.getInternalDeltaY()));g.concat(rotation);}else if(ui_motion::iconPressOffset(*logo,logo->isEnabled()&&logo->isSelected(),true))g.concat(gfx::Matrix::MakeTrans(0,1));
    }os::Paint logoPaint;logoPaint.blendMode(os::BlendMode::SrcOver);g.drawSurface(homeLogo_.get(),gfx::Rect(0,0,14,14),gfx::Rect(box.x,box.y,28,28),os::Sampling(),&logoPaint);g.restore();

    text(U"MOONSPRITE",box.x+36,box.y+2);text(preferenceMessage(*this,U"home.tagline"),box.x+36,box.y+17,true);



    const int left=homeLeftWidth(),right=box.x+left+UiSpacing::group,width=box.w-left-UiSpacing::group;

    const int top=homeContentY()-bounds().y/uiScale;

    const int listTop=top+textControlHeight+UiSpacing::related;
    const gfx::Rect list(right,listTop,width,std::max(12,box.y2()-listTop));g.fillRect(skin_["panel"],list);skin_.draw(g,"panel_outer",list);

    const int resourceTop=top+homeResourceOffset;





    // Share the resource pane's exact scroll offset and physical input viewport.
    if(homeAnnouncements_){
      auto viewport=uiLogical(homeAnnouncements_->bounds());viewport.offset(-bounds().x/uiScale,-bounds().y/uiScale);
      const int cardWidth=std::max(1,left-(homeAnnouncements_->maximum()>0?6:0));
      const HomeSteamLayout layout(font_,cardWidth,preferenceMessage(*this,U"home.steamWishlist"));
      const gfx::Rect card(box.x,resourceTop-homeAnnouncements_->offset(),cardWidth,layout.height);
      g.saveClip();g.clipRect(viewport);g.fillRect(skin_["panel"],card);skin_.draw(g,"panel_outer",card);
      const int x=card.x+UiSpacing::group,y=card.y+UiSpacing::group;
      const int mid=y+HomeSteamLayout::headerHeight/2;
      const auto title=U"MoonSprite · "+preferenceMessage(*this,U"home.steam");
      drawHomeLink(g,2,{card.x2()-UiSpacing::group-11,mid-5},skin_["muted"]);
      os::Paint paint;paint.blendMode(os::BlendMode::SrcOver);
      g.drawSurface(homeLogo_.get(),{0,0,14,14},{x,mid-7,14,14},os::Sampling(),&paint);
      const int titleX=x+14+UiSpacing::group;
      g.clipRect({titleX,y,std::max(0,card.x2()-UiSpacing::group-11-UiSpacing::related-titleX),HomeSteamLayout::headerHeight});
      font_.draw(g,title,titleX,mid-PixelFont::cell/2,skin_[pending_==Pending::None?"text":"muted"]);
      g.restoreClip();
    }

    if(recentPane_->count()==0){

      auto message=[this](const char* key){return preferenceMessage(*this,unicodeText(key));};
      const bool loading=homeSection_==2?recoveryCatalog_.status()==recovery::CatalogStatus::Loading:homeSection_==3?folderLoading_:homeSection_==1&&galleryLoading_;
      const bool failed=homeSection_==2?recoveryCatalog_.status()==recovery::CatalogStatus::Failed:homeSection_==3?!folderError_.empty():homeSection_==1&&!galleryError_.empty();
      const std::u32string heading=loading?message("home.readingProjects"):failed?message("home.readSectionFailed"):message(homeSection_==2?"home.emptyRecovery":homeSection_==3?"home.emptyFolder":homeSection_==1?"home.emptyGallery":"home.emptyRecent");
      const std::u32string detail=failed?(homeSection_==3?unicodeText(folderError_):homeSection_==1?unicodeText(galleryError_):std::u32string{}):loading?std::u32string{}:message(homeSection_==2?"home.emptyRecoveryDetail":homeSection_==3?"home.emptyFolderDetail":homeSection_==1?"home.emptyGalleryDetail":"home.emptyRecentDetail");

      const int y=list.y+std::max(8,(list.h-32)/2);

      g.saveClip();g.clipRect(gfx::Rect(right+6,list.y+4,width-12,std::max(0,list.h-8-(failed&&!loading?28:0))));

      const bool sectionLoading=(homeSection_==1&&galleryLoading_)||(homeSection_==3&&folderLoading_);
      if(sectionLoading){auto motion=HomeLoadingMotion::get(*this);motion->sync(true,toDisplay({right+width/2-16,y-30,32,32}));g.save();gfx::Matrix rotation;rotation.setRotate(float(g.display()?motion->angle():0),float(right+width/2+g.getInternalDeltaX()),float(y-14+g.getInternalDeltaY()));g.concat(rotation);if(auto surface=dynamic_cast<os::SkiaSurface*>(g.getInternalSurface())){auto& canvas=surface->canvas();const int saved=canvas.getSaveCount();SkPaint tint;tint.setColorFilter(SkColorFilters::Blend(SkColorSetARGB(gfx::geta(skin_["muted"]),gfx::getr(skin_["muted"]),gfx::getg(skin_["muted"]),gfx::getb(skin_["muted"])),SkBlendMode::kSrcIn));canvas.saveLayer(nullptr,&tint);toolIcons_.draw(g,"refresh",{right+width/2-11,y-25,22,22},true,255,true);canvas.restoreToCount(saved);}g.restore();}
      const auto displayHeading=homeSection_!=2&&homeFilesHidden_?message("home.emptyFileFilter"):heading;const auto displayDetail=homeSection_!=2&&homeFilesHidden_?message("home.emptyFileFilterDetail"):detail;int lineY=y;for(const auto& line:preferenceLines(font_,displayHeading,width-12)){text(line,right+(width-font_.measure(line))/2,lineY);lineY+=12;}lineY+=7;for(const auto& line:preferenceLines(font_,displayDetail,width-12)){text(line,right+(width-font_.measure(line))/2,lineY,true);lineY+=12;}g.restoreClip();

    }

    ui_motion::ContentEntrance::paint(*this,"moonsprite.status-message-motion",status_,toDisplay({uiGap,rc.h-Layout::statusHeight+uiGap,std::max(0,rc.w-2*uiGap),Layout::labelInkHeight}),g,[&]{text(status_,uiGap,rc.h-Layout::statusHeight+uiGap,true);});

  }

// EditorToolOptions brush-dither popover: nonmodal, transient until a title
// drag makes it resident. The existing brush sampler owns every preview pixel.
class BrushDitherWindow final:public PixelDialog {
 const PixelFont& font_;const Skin& skin_;const Skin& icons_;
 std::function<BrushOptions()> get_;std::function<void(BrushOptions)> set_;std::function<bool()> valid_;
 std::function<std::u32string(const char32_t*)> text_;std::function<int()> language_;std::function<gfx::Rect()> viewport_,trigger_;
 gfx::Size desired_;int cachedLanguage_=-1,cachedScale_=-1;std::array<int,3> cachedBrush_{{-1,-1,-1}};
 ui::TooltipManager tips_;bool watching_=false,dragging_=false,resident_=false;gfx::Point press_;gfx::Rect before_;
 class Choice final:public PixelButton{public:BrushOptions preview;Choice(const PixelFont& f,const Skin& s,std::function<void()> action):PixelButton(f,s,U"",std::move(action)){}void onPaint(ui::PaintEvent& event)override{const auto label=caption;caption.clear();PixelButton::onPaint(event);caption=label;auto& g=*event.graphics();UiPaintScale scale(g);const auto r=uiLogical(clientBounds());const int top=r.y+(r.h-16)/2;for(int y=0;y<8;++y)for(int x=0;x<8;++x)g.fillRect(skin_[brushDitherContains(preview,x,y)?"text":"panel"],{r.x+5+x*2,top+y*2,2,2});font_.draw(g,label,r.x+27,r.y+(r.h-10)/2,skin_[isEnabled()?"text":"muted"]);}};
 static constexpr int rows=4;
 static constexpr int cellHeight=textControlHeight+2;
 static constexpr int stageTop=DialogLayout::bodyTop+rows*cellHeight+(rows-1)*DialogLayout::gap+DialogLayout::group;
 static constexpr int popupHeight=stageTop+textControlHeight+DialogLayout::inset;
 std::array<Choice*,8> choices_{};PixelButton *previous_,*next_,*stage_,*stageName_,*close_;
 inline static constexpr const char32_t* keys_[]{U"toolOptions.gradientDither.checker",U"toolOptions.gradientDither.diagonalLeft",U"toolOptions.gradientDither.diagonalRight",U"toolOptions.gradientDither.horizontal",U"toolOptions.gradientDither.vertical",U"toolOptions.gradientDither.bayer2",U"toolOptions.gradientDither.bayer4",U"toolOptions.gradientDither.bayer8"};
 void watch(bool value){if(watching_==value)return;watching_=value;for(auto type:{ui::kMouseDownMessage,ui::kMouseMoveMessage,ui::kMouseUpMessage,ui::kKeyDownMessage,ui::kFocusLeaveMessage})if(value)ui::Manager::getDefault()->addMessageFilter(type,this);else ui::Manager::getDefault()->removeMessageFilter(type,this);}
 gfx::Rect clamped(gfx::Rect rect)const{const auto viewport=viewport_();const int gap=8*uiScale;rect.x=std::clamp(rect.x,viewport.x+gap,std::max(viewport.x+gap,viewport.x2()-rect.w-gap));rect.y=std::clamp(rect.y,viewport.y+gap,std::max(viewport.y+gap,viewport.y2()-rect.h-gap));return rect;}
 void layout(){
  const CompactUiTextScope fullSize(false);
  constexpr int inset=DialogLayout::inset,gap=DialogLayout::gap,icon=UiSpacing::iconSize;
  const auto r=bounds();
  const int width=r.w/uiScale-2*inset,left=(width-gap)/2;
  auto place=[&](ui::Widget* widget,gfx::Rect box){widget->setBounds(uiPhysical(box).offset(r.origin()));};
  for(int n=0;n<8;++n){
   const bool right=n%2;
   place(choices_[n],{inset+(right?left+gap:0),DialogLayout::bodyTop+(n/2)*(cellHeight+gap),right?width-gap-left:left,cellHeight});
  }
  const int valueWidth=font_.measure(U"64/64")+2*gap;
  const int end=inset+width, stepperX=end-2*icon-valueWidth;
  const int buttonY=stageTop+(textControlHeight-icon)/2;
  place(stageName_,{inset,stageTop,stepperX-inset-gap,textControlHeight});
  place(previous_,{stepperX,buttonY,icon,icon});
  place(stage_,{stepperX+icon,stageTop,valueWidth,textControlHeight});
  place(next_,{end-icon,buttonY,icon,icon});
  layoutHeaderButton(close_);
 }
public:
 BrushDitherWindow(const PixelFont& font,const Skin& skin,const Skin& icons,std::function<BrushOptions()> get,std::function<void(BrushOptions)> set,std::function<bool()> valid,std::function<std::u32string(const char32_t*)> text,std::function<int()> language,std::function<gfx::Rect()> viewport,std::function<gfx::Rect()> trigger)
 :PixelDialog(skin,"",ui::PopupWindow::ClickBehavior::DoNothingOnClick,ui::PopupWindow::EnterBehavior::DoNothingOnEnter),font_(font),skin_(skin),icons_(icons),get_(std::move(get)),set_(std::move(set)),valid_(std::move(valid)),text_(std::move(text)),language_(std::move(language)),viewport_(std::move(viewport)),trigger_(std::move(trigger)){
  setAutoRemap(false);setWantFocus(true);setProperty(std::make_shared<ui::Property>("moonsprite.dialog.fixed-size"));
  for(int n=0;n<8;++n){choices_[n]=new Choice(font,skin,[this,n]{choose(n);});addChild(choices_[n]);}
  previous_=new PixelButton(font,skin,U"",[this]{step(-1);});previous_->icon="left";previous_->iconSkin=&icons_;addChild(previous_);
  next_=new PixelButton(font,skin,U"",[this]{step(1);});next_->icon="right";next_->iconSkin=&icons_;addChild(next_);
  stage_=new PixelButton(font,skin,U"",[]{});stage_->labelOnly=true;stage_->transparentLabel=true;stage_->centerCaption=true;stage_->enableFlags(ui::IGNORE_MOUSE);addChild(stage_);stageName_=new PixelButton(font,skin,U"",[]{});stageName_->labelOnly=true;stageName_->transparentLabel=true;addChild(stageName_);
  close_=new PixelButton(font,skin,U"",[this]{dismiss();});close_->icon="close";close_->iconSkin=&icons_;addChild(close_);
  Open.connect([this](ui::Event&){watch(true);});Close.connect([this](ui::CloseEvent&){watch(false);dragging_=false;if(hasCapture())releaseMouse();});
 }
 ~BrushDitherWindow(){dismiss();watch(false);}
 gfx::Size minimumDialogSize(int)const override{return desired_;}
 void refresh(){
  // Toolbar reflow uses 80% text, while the popup keeps full-size labels.
  const CompactUiTextScope fullSize(false);
  if(!valid_()){dismiss();return;}auto brush=get_();const std::array<int,3> values{{int(brush.dither),int(brush.ditherTemplate),brush.ditherStage}};const int locale=language_();if(values==cachedBrush_&&locale==cachedLanguage_&&cachedScale_==uiScale){if(parent())setBounds(clamped(bounds()));return;}cachedBrush_=values;cachedLanguage_=locale;cachedScale_=uiScale;int cell=0;for(auto key:keys_)cell=std::max(cell,font_.measure(text_(key))+32);const int stageWidth=font_.measure(text_(U"toolOptions.brushDitherStage"))+font_.measure(U"64/64")+2*UiSpacing::iconSize+3*DialogLayout::gap+2*DialogLayout::inset;desired_={std::max({cell*2+14,font_.measure(text_(U"toolOptions.brushDither"))+38,stageWidth})*uiScale,popupHeight*uiScale};for(int n=0;n<8;++n){auto b=brush;b.dither=true;b.ditherTemplate=BrushDitherTemplate(n);b.ditherStage=std::clamp(int(std::lround(double(brush.ditherStage)/brushDitherStageCount(brush.ditherTemplate)*brushDitherStageCount(b.ditherTemplate))),1,brushDitherStageCount(b.ditherTemplate));choices_[n]->preview=b;choices_[n]->active=brush.dither&&int(brush.ditherTemplate)==n;choices_[n]->caption=text_(keys_[n]);}
  previous_->setEnabled(brush.dither);next_->setEnabled(brush.dither);stage_->caption=unicodeText(std::to_string(brush.ditherStage)+"/"+std::to_string(brushDitherStageCount(brush.ditherTemplate)));stageName_->caption=text_(U"toolOptions.brushDitherStage");tips_.addTooltipFor(previous_,utf8Text(text_(U"toolOptions.brushDitherPreviousStage")));tips_.addTooltipFor(next_,utf8Text(text_(U"toolOptions.brushDitherNextStage")));if(parent()){auto rect=bounds();const auto size=minimumDialogSize(0);rect.w=size.w;rect.h=size.h;setBounds(clamped(rect));layout();}invalidate();
 }
 void show(){if(!valid_())return;resident_=false;dragging_=false;refresh();const auto size=minimumDialogSize(0);const auto trigger=trigger_();setBounds(clamped({trigger.x,trigger.y2()+2*uiScale,size.w,size.h}));layout();openWindow();}
 void dismiss(){dragging_=false;if(hasCapture())releaseMouse();if(parent())closeWindow(nullptr);watch(false);}
 bool resident()const{return resident_;}
 void choose(int n){if(n<0||n>=int(choices_.size()))throw std::out_of_range("Dither template");auto brush=get_();if(brush.dither&&int(brush.ditherTemplate)==n)brush.dither=false;else{brush.ditherStage=choices_[n]->preview.ditherStage;brush.ditherTemplate=BrushDitherTemplate(n);brush.dither=true;}set_(brush);refresh();}
 void step(int amount){auto brush=get_();if(!brush.dither)return;brush.ditherStage=std::clamp(brush.ditherStage+amount,1,brushDitherStageCount(brush.ditherTemplate));set_(brush);refresh();}
 void verifyControls()const{const auto brush=get_();for(int n=0;n<8;++n){const auto b=choices_[n];if(b->active!=(brush.dither&&int(brush.ditherTemplate)==n))
   throw std::runtime_error("Dither template selected state: "+std::to_string(n));
  const int available=b->bounds().w/uiScale;
  const int required=font_.measure(b->caption)+32;
  if(required>available)throw std::runtime_error("Dither template width: "+utf8Text(b->caption)+" needs "+std::to_string(required)+", has "+std::to_string(available)+", frame "+std::to_string(bounds().w/uiScale)+", desired "+std::to_string(desired_.w/uiScale));if(!bounds().contains(b->bounds()))throw std::runtime_error("Dither choice outside popup");}if(previous_->isEnabled()!=brush.dither||next_->isEnabled()!=brush.dither)throw std::runtime_error("Dither disabled stage controls");if(font_.measure(stageName_->caption)>stageName_->bounds().w/uiScale)throw std::runtime_error("Dither localized stage label overflow");}
 void paintDialogContents(ui::PaintEvent& event)override{auto& g=*event.graphics();UiPaintScale scale(g);drawDialogTitle(font_,g,uiLogical(clientBounds()),text_(U"toolOptions.brushDither"));}
 void onResize(ui::ResizeEvent& event)override{setBoundsQuietly(event.bounds());layout();}
 bool onProcessMessage(ui::Message* msg)override{
  if(isVisible()){
   if(msg->type()==ui::kKeyDownMessage&&static_cast<ui::KeyMessage*>(msg)->scancode()==ui::kKeyEsc){dismiss();return false;}
   if(msg->type()==ui::kFocusLeaveMessage&&!static_cast<ui::FocusMessage*>(msg)->newFocus()&&!ui::Manager::getDefault()->getFocus()){dragging_=false;if(hasCapture())releaseMouse();if(!resident_)dismiss();return false;}
   if(auto mouse=dynamic_cast<ui::MouseMessage*>(msg)){const auto point=mouse->positionForDisplay(display());if(msg->type()==ui::kMouseDownMessage){if(!bounds().contains(point)){if(!resident_&&!trigger_().contains(point))dismiss();return false;}if(mouse->left()&&point.y<bounds().y+FloatingColumnChrome::headerHeight*uiScale&&!close_->bounds().contains(point)){press_=point;before_=bounds();dragging_=true;captureMouse();return true;}}
    if(dragging_&&msg->type()==ui::kMouseMoveMessage){const auto delta=point-press_;if(std::hypot(double(delta.x),double(delta.y))>=3*uiScale)resident_=true;setBounds(clamped(before_.offset(delta)));return true;}
    if(dragging_&&msg->type()==ui::kMouseUpMessage){dragging_=false;if(hasCapture())releaseMouse();return true;}
   }
  }
  if(msg->fromFilter())return false;return PixelDialog::onProcessMessage(msg);
 }
};
struct BrushDitherPopupState final:ui::Property{std::unique_ptr<BrushDitherWindow> window;BrushDitherPopupState():ui::Property("moonsprite.brush-dither-popup"){} };
std::shared_ptr<BrushDitherPopupState> brushDitherPopupState(ui::Widget& owner){return std::dynamic_pointer_cast<BrushDitherPopupState>(owner.getProperty("moonsprite.brush-dither-popup"));}
void refreshBrushDitherWindow(ui::Widget& owner){if(auto state=brushDitherPopupState(owner);state&&state->window&&state->window->parent())state->window->refresh();}
void Editor::showBrushDitherPopup(){
 if(currentTools().pencilImageBrush||currentDocument().active())return;
 auto state=brushDitherPopupState(*this);if(!state){state=std::make_shared<BrushDitherPopupState>();setProperty(state);state->window=std::make_unique<BrushDitherWindow>(font_,skin_,toolIcons_,[this]{return currentTools().brushProfiles[currentTools().eraser?1:0];},[this](BrushOptions brush){auto& target=currentTools().brushProfiles[currentTools().eraser?1:0];target.dither=brush.dither;target.ditherTemplate=brush.ditherTemplate;target.ditherStage=brush.ditherStage;saveBrushPreferences();layoutToolOptions();invalidateRect(canvasViewport());},[this]{if(!documentOpen_||homeOpen_||currentTools().pencilImageBrush)return false;const auto tool=activeRailTool();return tool=="pencil"||tool=="eraser"||tool=="line.line"||tool=="line.curve"||tool=="smooth"||tool=="airbrush";},[this](const char32_t* key){configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));return preferenceMessage(*this,key);},[this]{return runtimePreferences_.index("general.language.Select");},[this]{return bounds();},[this]{return toolControls_[1].first->bounds();});state->window->setDisplay(display(),false);}
 auto& popup=*state->window;if(popup.parent()){popup.dismiss();return;}popup.show();
 if(ditherSmokeChoice>=0){popup.choose(ditherSmokeChoice);popup.dismiss();requestFocus();return;}
 if(smoke_){
  const auto originalValues=runtimePreferences_.values;const auto originalTools=currentTools();const auto originalDirectory=workspacePresetTestDirectory_;struct RestoreDither{std::function<void()> fn;~RestoreDither(){fn();}}restore{[&]{popup.dismiss();currentTools()=originalTools;runtimePreferences_.values=originalValues;workspacePresetTestDirectory_=originalDirectory;refresh();}};
  const auto directory=assets_.parent_path()/"dither-popup-test-owned"/std::to_string(GetTickCount64());std::filesystem::create_directories(directory);std::ofstream(directory/"test-owned.marker")<<"brush dither";workspacePresetTestDirectory_=directory;const auto pixels=currentDocument().canvasPixels();const auto history=currentDocument().historySize();
  auto mouse=[&](ui::MessageType type,gfx::Point point){ui::MouseMessage event(type,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,point);event.setDisplay(display());popup.onProcessMessage(&event);};
  for(int locale=0;locale<9;++locale){runtimePreferences_.set("general.language.Select",std::to_string(locale));if(!popup.parent())popup.show();popup.refresh();for(int profile=0;profile<2;++profile){runShortcutCommand(profile?"tool.eraser":"tool.pencil");currentTools().pencilImageBrush.reset();currentTools().pencilImageBrushId.clear();if(!popup.parent())popup.show();for(int n=0;n<8;++n){auto& b=currentTools().brushProfiles[profile];b.dither=false;b.ditherTemplate=BrushDitherTemplate::Bayer4;b.ditherStage=8;popup.refresh();popup.choose(n);if(!b.dither||int(b.ditherTemplate)!=n||b.ditherStage!=std::max(1,int(std::lround(brushDitherStageCount(BrushDitherTemplate(n))*.5))))throw std::runtime_error("Dither actual template proportional stage");popup.verifyControls();popup.step(-100);if(b.ditherStage!=1)throw std::runtime_error("Dither lower stage bound");popup.step(100);if(b.ditherStage!=brushDitherStageCount(b.ditherTemplate))throw std::runtime_error("Dither upper stage bound");popup.choose(n);popup.verifyControls();if(b.dither)throw std::runtime_error("Dither selected template must disable");}}
   if(!popup.parent())throw std::runtime_error("Dither nonmodal window closed during choices");auto& preview=currentTools().brushProfiles[1];preview.dither=false;preview.ditherTemplate=BrushDitherTemplate::Bayer4;preview.ditherStage=8;popup.refresh();popup.choose(6);manager()->invalidate();manager()->flushRedraw();manager()->dispatchMessages();manager()->flipAllDisplays();if(locale==0||locale==1||locale==4)writeSmokeFrame(popup.display()->nativeSurface().get(),assets_.parent_path()/("brush-dither-popup-"+std::to_string(locale)+".bmp"));popup.dismiss();
  }
  runtimePreferences_.values=originalValues;runShortcutCommand("tool.pencil");popup.show();const auto frame=popup.bounds();const auto title=frame.origin()+gfx::Point(8*uiScale,8*uiScale);mouse(ui::kMouseDownMessage,title);mouse(ui::kMouseMoveMessage,title+gfx::Point(-12*uiScale,12*uiScale));mouse(ui::kMouseUpMessage,title+gfx::Point(-12*uiScale,12*uiScale));if(!popup.resident()||popup.bounds()==frame)throw std::runtime_error("Dither title drag did not become resident");mouse(ui::kMouseDownMessage,popup.bounds().origin()-gfx::Point(2,2));if(!popup.parent())throw std::runtime_error("Resident dither closed on outside click");manager()->freeFocus();ui::FocusMessage blur(ui::kFocusLeaveMessage,&popup,nullptr);popup.onProcessMessage(&blur);if(!popup.parent())throw std::runtime_error("Resident dither closed on app blur");requestFocus();
  ui::KeyMessage escape(ui::kKeyDownMessage,ui::kKeyEsc,ui::kKeyNoneModifier,0,0);popup.onProcessMessage(&escape);if(popup.parent())throw std::runtime_error("Dither Escape did not close resident window");popup.show();if(popup.resident())throw std::runtime_error("Reopened dither kept resident flag");mouse(ui::kMouseDownMessage,popup.bounds().origin()-gfx::Point(2,2));if(popup.parent())throw std::runtime_error("Transient dither outside click");popup.show();manager()->freeFocus();popup.onProcessMessage(&blur);if(popup.parent())throw std::runtime_error("Transient dither retained on app blur");requestFocus();popup.show();showBrushDitherPopup();if(popup.parent())throw std::runtime_error("Same dither trigger did not toggle closed");popup.show();runShortcutCommand("tool.fill");if(popup.parent())throw std::runtime_error("Unsupported tool retained dither window");runShortcutCommand("tool.pencil");popup.show();PatternBrush image;image.width=image.height=1;image.coverage={255};currentTools().pencilImageBrush=image;layoutToolOptions();if(popup.parent())throw std::runtime_error("Image brush retained dither window");currentTools().pencilImageBrush.reset();
  waitToolPreferenceWrites();{std::ifstream in(directory/"brush-dither-options.txt");for(int profile=0;profile<2;++profile){int enabled,kind,stage;if(!(in>>enabled>>kind>>stage)||(enabled!=0)!=currentTools().brushProfiles[profile].dither||kind!=int(currentTools().brushProfiles[profile].ditherTemplate)||stage!=currentTools().brushProfiles[profile].ditherStage)throw std::runtime_error("Dither popup actual preference persistence");}}
  if(currentDocument().canvasPixels()!=pixels||currentDocument().historySize()!=history)throw std::runtime_error("Dither settings changed artwork/history");
  popup.show();const auto residentStart=popup.bounds().origin()+gfx::Point(8*uiScale,8*uiScale);mouse(ui::kMouseDownMessage,residentStart);mouse(ui::kMouseMoveMessage,residentStart+gfx::Point(-16*uiScale,16*uiScale));mouse(ui::kMouseUpMessage,residentStart+gfx::Point(-16*uiScale,16*uiScale));
  replaceDocumentForSmoke(Document(8,8));runShortcutCommand("tool.pencil");currentTools().brushProfiles[0]={1,100,BrushShape::Square,false,1,true,BrushDitherTemplate::Bayer4,8};currentTools().inkProfiles.fill(InkMode::Simple);currentTools().pencilImageBrush.reset();currentDocument().symmetryAxes={};fitCanvas();refresh();
  // Keep the resident window in the test, with the stroke on exposed canvas.
  const auto viewport=canvasViewport(), popupFrame=popup.bounds();
  popup.setBounds({bounds().x,bounds().y,popupFrame.w,popupFrame.h});
  if(!viewport.contains(canvasDocumentToDisplay({2.5,6.5})))throw std::runtime_error("Resident dither stroke fixture outside canvas");
  const auto previousInk=ink_;ink_=0xff123456;auto pointer=[&](ui::MessageType type,int x,int y){const auto point=canvasDocumentToDisplay({x+.5,y+.5});if(popup.bounds().contains(point))throw std::runtime_error("Resident dither stroke fixture overlaps popup");ui::MouseMessage event(type,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,point);event.setDisplay(display());onProcessMessage(&event);if(type==ui::kMouseDownMessage)enableFlags(ui::HAS_CAPTURE);};
  pointer(ui::kMouseDownMessage,2,6);pointer(ui::kMouseMoveMessage,4,6);pointer(ui::kMouseUpMessage,4,6);ink_=previousInk;
  if(!popup.parent()||!popup.resident()||popup.isForeground()||currentDocument().historyPosition()!=1||currentDocument().pixels()==std::vector<Pixel>(64))throw std::runtime_error("Resident dither blocked actual canvas stroke");const auto output=currentDocument().pixels();if(output[6*8+2]!=0xff123456||output[6*8+3]!=0||output[6*8+4]!=0xff123456)throw std::runtime_error("Resident actual stroke did not use dither mask");currentDocument().undo();if(currentDocument().pixels()!=std::vector<Pixel>(64))throw std::runtime_error("Resident dither stroke Undo");currentDocument().redo();if(currentDocument().pixels()!=output)throw std::runtime_error("Resident dither stroke Redo");popup.dismiss();
 }
}
// Legacy createSession/loadToolSettings: load values without creating controls.
void Editor::waitToolPreferenceWrites(){flushBrushSizePreferences();waitBrushWrites(this);}
void Editor::setEyedropperSource(EyedropperSource source){
 eyedropperSource_=source;
 if(smoke_)return;
 try{const auto path=palettePreferencePath().parent_path()/"eyedropper-source.txt";std::filesystem::create_directories(path.parent_path());const std::string value=source==EyedropperSource::CurrentLayer?"current-layer":"composite";writeExportBytesAtomic(path,{value.begin(),value.end()});}
 catch(const std::exception& e){status_=U"吸管设置保存失败："+unicodeText(e.what());}
}

void Editor::loadSessionToolPreferences(bool reset){
 waitBrushWrites(this);currentTools().toolBrushProfilesInitialized=false;currentTools().toolBrushProfilesReadable=true;
 const auto directory=smoke_&&workspacePresetTestDirectory_?*workspacePresetTestDirectory_:palettePreferencePath().parent_path();
 if(reset){
  currentView().drawingAnchor={.5,.5};currentView().drawingAnchorVisible=true;currentView().drawFromCanvasCenter=false;
  for(auto& brush:currentTools().brushProfiles)brush={};
  currentTools().selectionMode=currentTools().selectionKind=currentTools().selectionBrushAngle=0;currentTools().selectionRounded=currentTools().selectionRotSprite=false;currentTools().selectionCornerRadius=4;currentView().selectionPivotVisible=true;currentTools().wandOptions={};
  shapeSpec_={};currentTools().shapeKind=ShapeKind::Rectangle;currentTools().shapeRounded=currentTools().shapeRatio=false;currentTools().shapeRadius=4;currentTools().shapeRatioWidth=currentTools().shapeRatioHeight=1;currentTools().curveAnchorCount=2;
  currentTools().fillOptions={};currentTools().fillPattern={};currentTools().fillLibrarySelection={};currentTools().fillImageName.clear();currentTools().rememberGradientTool=false;currentTools().lineToolKind=ShapeKind::Line;currentTools().shapeToolKind=ShapeKind::Rectangle;gradientSpec_={};currentTools().gradientRadial=false;currentTools().gradientDither=0;currentTools().gradientOptions={};currentTools().gradientStops.clear();currentTools().gradientConfirm=currentTools().gradientFreeform=false;
  currentTools().inkProfiles={};currentTools().syncInkAcrossTools=false;currentTools().pencilImageBrush.reset();currentTools().pencilImageBrushId.clear();currentTools().pencilImageBrushAngle=0;
  currentTools().brushDynamics={};currentTools().airbrushSettings={};currentTools().liquifyOptions={};currentTools().universalBrush={};currentTools().smoothStrength=50;currentTools().smoothAngle=0;currentTools().smoothBrush={};currentTools().moveAutoSelect=true;currentTools().magicEraserContiguous=false;
 }
 std::optional<BrushPreferenceReadScope> readScope;try{readScope.emplace(directory);}catch(const std::exception& e){currentTools().toolBrushProfilesReadable=currentTools().inkPreferencesReadable=currentTools().dynamicsPreferencesReadable=false;status_=U"工具偏好恢复失败，原记录已保留："+unicodeText(e.what());return;}
 try{std::ifstream in(directory/"airbrush-options.txt");AirbrushSettings s;int shape;if(in>>s.particleRadius>>shape>>s.angle>>s.scatterRadius>>s.density>>s.intervalMs){s.particleRadius=std::clamp(s.particleRadius,1,16);s.shape=BrushShape(std::clamp(shape,0,2));s.angle=std::clamp(s.angle,-180,180);s.scatterRadius=std::clamp(s.scatterRadius,1,64);s.density=std::clamp(s.density,1,128);s.intervalMs=std::clamp(s.intervalMs,16,1000);currentTools().airbrushSettings=s;}}catch(...){}
 try{std::ifstream in(directory/"universal-outline-v1.json");std::string json{std::istreambuf_iterator<char>(in),{}};if(!json.empty()){auto object=winrt::Windows::Data::Json::JsonObject::Parse(winrt::to_hstring(json));currentTools().universalBrush.outline=decodeOutlineSettings(object,currentDocument().palette().primary);currentTools().universalBrush.rememberOutlineColor=object.GetNamedBoolean(L"rememberColor",false);if(currentTools().universalBrush.outline&&!currentTools().universalBrush.rememberOutlineColor)currentTools().universalBrush.outline->color=currentDocument().palette().primary;}}catch(...){}
 try{std::ifstream in(directory/"smooth-brush-v1.txt");std::string tag;int s,a,size,shape;if(in>>tag>>s>>a>>size>>shape&&tag=="smooth-v1"){currentTools().smoothStrength=std::clamp(s,0,100);currentTools().smoothAngle=std::clamp(a,-180,180);currentTools().smoothBrush.size=std::clamp(size,1,64);currentTools().smoothBrush.shape=BrushShape(std::clamp(shape,0,2));int mode=0,radius=1;if(in>>mode>>radius){currentTools().universalBrush.mode=UniversalBrushMode(std::clamp(mode,0,6));currentTools().universalBrush.radius=std::clamp(radius,1,8);bool visible=false;if(in>>visible)currentTools().universalBrush.visibleLayers=visible;}}}catch(...){}
    try {

      {std::ifstream selectionSettings(directory/"selection-options.txt");int rounded,radius,mode,pivot;if(selectionSettings>>rounded>>radius>>mode>>pivot){currentTools().selectionRounded=rounded!=0;currentTools().selectionCornerRadius=std::clamp(radius,0,256);currentTools().selectionMode=std::clamp(mode,0,3);currentView().selectionPivotVisible=pivot!=0;}}

      const auto path=directory/"brush-profiles.txt";

      if(std::filesystem::exists(path)) {

        std::ifstream in(path);int size,opacity,shape;

        for(auto& brush:currentTools().brushProfiles) {if(!(in>>size>>opacity>>shape)) throw std::runtime_error("Invalid brush preferences");

          brush={std::clamp(size,1,64),std::clamp(opacity,0,100),BrushShape(std::clamp(shape,0,2))};}int angle;if(in>>angle)currentTools().selectionBrushAngle=std::clamp(angle,-180,180);int algorithm;if(in>>algorithm)currentTools().selectionRotSprite=algorithm==1;int tolerance,contiguous,gap,threshold,reference,connectivity;if(in>>tolerance>>contiguous>>gap>>threshold>>reference>>connectivity)currentTools().fillOptions={std::clamp(tolerance,0,255),connectivity==8?8:4,std::clamp(threshold,1,16),contiguous!=0,gap!=0,reference!=0};int radial,dither,gt,gc,confirm,freeform;std::size_t stops;if(in>>radial>>dither>>gt>>gc>>confirm>>freeform>>stops){currentTools().gradientRadial=radial!=0;currentTools().gradientDither=std::clamp(dither,0,8);currentTools().gradientOptions.tolerance=std::clamp(gt,0,255);currentTools().gradientOptions.contiguous=gc!=0;currentTools().gradientConfirm=runtimePreferences_.values.count("tools.gradientApplicationMode.Select")?runtimePreferences_.index("tools.gradientApplicationMode.Select")==1:confirm!=0;currentTools().gradientFreeform=freeform!=0;for(std::size_t i=0;i<stops;++i){GradientStop stop;if(!(in>>stop.position>>stop.color))break;if(std::isfinite(stop.position)){stop.position=std::clamp(stop.position,0.0,1.0);currentTools().gradientStops.push_back(stop);}}std::stable_sort(currentTools().gradientStops.begin(),currentTools().gradientStops.end(),[](auto a,auto b){return a.position<b.position;});}int kind,rounded,radius,ratio;double rw,rh;if(in>>kind>>rounded>>radius>>ratio>>rw>>rh){currentTools().shapeKind=ShapeKind(std::clamp(kind,0,7));currentTools().shapeRounded=rounded!=0;currentTools().shapeRadius=std::clamp(radius,0,256);currentTools().shapeRatio=ratio!=0;if(std::isfinite(rw))currentTools().shapeRatioWidth=std::clamp(rw,.1,100.0);if(std::isfinite(rh))currentTools().shapeRatioHeight=std::clamp(rh,.1,100.0);}int texture,textureScale;if(in>>texture>>textureScale){currentTools().fillPattern.texture=FillTexture(std::clamp(texture,0,3));currentTools().fillPattern.textureScale=std::clamp(textureScale,1,16);}int anchors;if(in>>anchors)currentTools().curveAnchorCount=std::clamp(anchors,1,8);int enabled,visible;double anchorX,anchorY;if(in>>enabled>>visible>>anchorX>>anchorY){currentView().drawFromCanvasCenter=enabled!=0;currentView().drawingAnchorVisible=visible!=0;if(std::isfinite(anchorX)&&std::isfinite(anchorY))currentView().drawingAnchor={anchorX,anchorY};}drawingAnchorDefaults_=currentView().drawingAnchor;drawingAnchorDefaultEnabled_=currentView().drawFromCanvasCenter;drawingAnchorDefaultVisible_=currentView().drawingAnchorVisible;readProceduralFillSettings(in,currentTools().fillPattern);currentTools().lineToolKind=(currentTools().shapeKind==ShapeKind::Curve?ShapeKind::Curve:ShapeKind::Line);currentTools().shapeToolKind=currentTools().shapeKind==ShapeKind::Line||currentTools().shapeKind==ShapeKind::Curve?ShapeKind::Rectangle:currentTools().shapeKind;workspace::readToolMemory(in,currentTools());

      }

    } catch(const std::exception&) {status_=U"笔刷偏好读取失败，使用有效默认值";}

    loadMagicEraserPreferences();
    loadFillPatternPreferences();

    {std::ifstream in(directory/"brush-dither-options.txt");for(auto& b:currentTools().brushProfiles){int enabled,t,stage;if(!(in>>enabled>>t>>stage))break;b.dither=enabled!=0;b.ditherTemplate=BrushDitherTemplate(std::clamp(t,0,7));b.ditherStage=std::clamp(stage,1,brushDitherStageCount(b.ditherTemplate));}}
    {std::ifstream in(directory/"pixel-stroke-options.txt");int perfect=0,step=1;if(in>>perfect>>step){for(auto& b:currentTools().brushProfiles)b.perfectPixels=perfect!=0;if(!runtimePreferences_.values.count("tools.lineDirectionStep.Number"))runtimePreferences_.set("tools.lineDirectionStep.Number",std::to_string(std::clamp(step,1,16)));}}
    currentTools().wandOptions.connectivity=currentTools().fillOptions.connectivity;currentTools().wandOptions.visibleLayers=currentTools().fillOptions.visibleLayers;


 // Existing adapters retain their validation and file format; test roots never
 // redirect a production user's preference files.
 const auto oldInk=inkPreferenceOverride_,oldDynamics=dynamicsPreferenceOverride_,oldLiquify=liquifyPreferenceOverride_;
 if(smoke_&&workspacePresetTestDirectory_){inkPreferenceOverride_=directory/"ink-modes.txt";dynamicsPreferenceOverride_=directory/"brush-dynamics-v6.txt";liquifyPreferenceOverride_=directory/"liquify-options.txt";}
 loadInkPreferences();loadDynamicsPreferences();loadLiquifyPreferences();
 inkPreferenceOverride_=oldInk;dynamicsPreferenceOverride_=oldDynamics;liquifyPreferenceOverride_=oldLiquify;
 {std::ifstream in(directory/"image-brush-selection-v1.txt");std::string version,id;double angle;if(in>>version>>std::quoted(id)>>angle&&version=="image-brush-v1"&&id.size()<=4096&&std::isfinite(angle)&&(in>>std::ws).eof()){currentTools().pencilImageBrushId=id;currentTools().pencilImageBrushAngle=std::clamp(angle,-180.,180.);resolvePencilImageBrush();}}
 {std::ifstream in(directory/"move-tool-v1.txt");std::string tag;int value;if(in>>tag>>value&&tag=="move-tool-v1"&&(value==0||value==1))currentTools().moveAutoSelect=value!=0;}
 workspace::initializeBrushToolProfiles(currentTools());
 try{const auto file=directory/"tool-brush-profiles-v1.txt";if(std::filesystem::exists(file)){if(std::filesystem::file_size(file)>128*1024)throw std::runtime_error("Tool brush profile file exceeds native preference budget");std::ifstream in(file);workspace::readBrushToolProfiles(in,currentTools());if(!currentTools().pencilImageBrushId.empty()&&!currentTools().pencilImageBrush){resolvePencilImageBrush();if(currentTools().pencilImageBrush)currentTools().fillPattern.brushes={*currentTools().pencilImageBrush};}}}catch(const std::exception& e){currentTools().toolBrushProfilesReadable=false;status_=U"工具笔刷配置读取失败："+unicodeText(e.what());}
}

void Editor::createToolOptions() {waitBrushWrites(this);
 createLiquifyOptions();
    createSmoothOptions();
    createAirbrushOptions();
    loadSessionToolPreferences(false);

    auto icon=[&](const char* name,const char32_t* hint,bool enabled=false) {

      auto control=button(U"",[]{});control->icon=name;control->iconSkin=&toolIcons_;control->setEnabled(enabled);

      control->hover=[this,hint]{status_=hint;invalidateRect(statusBounds());};toolControls_.push_back({control,15});return control;

    };

    auto label=[&](const char32_t* text) {auto control=button(text,[]{});control->labelOnly=true;control->setEnabled(false);toolControls_.push_back({control,font_.measure(text)});return control;};
    brushShapeButton_=icon("brush-round",U"笔刷形状",true);brushShapeButton_->Click.connect([this]{brushShapeMenu();});brushShapeButton_->hover=[this]{configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));status_=preferenceMessage(*this,U"toolOptions.basicBrushes");invalidateRect(statusBounds());};

    auto ditherButton=icon("dither",U"笔刷抖动",true);ditherButton->Click.connect([this]{showBrushDitherPopup();});imageBrushButton_=icon("image",U"图像笔刷",true);imageBrushButton_->Click.connect([this]{menuCommands_.invoke("toggleBrushLibraryPanel");});imageBrushButton_->hover=[this]{status_=preferenceMessage(*this,U"toolOptions.openBrushLibrary");invalidateRect(statusBounds());};

    toolControls_[0].gap=toolControls_[1].gap=-1;

    auto number=[&](bool opacity) {

      auto control=new PixelEntry(font_,skin_);addChild(control);control->numeric=true;control->deferredNumeric=true;
      control->numericMinimum=opacity?0:1;control->numericMaximum=opacity?100:64;
      control->numericMounted=[this,opacity]{if(opacity&&currentTools().airbrushTool)return true;const bool line=currentTools().shapeTool&&(currentTools().shapeKind==ShapeKind::Line||currentTools().shapeKind==ShapeKind::Curve);if(ordinaryBrushTool()||line)return opacity||!(currentTools().pencilImageBrush&&currentTools().pencilImageBrush->intrinsicSize);if(currentTools().shapeTool&&(currentTools().shapeKind==ShapeKind::RectangleOutline||currentTools().shapeKind==ShapeKind::EllipseOutline))return !opacity;return !opacity&&currentTools().selectionTool&&currentTools().selectionKind==5&&!selectionPropertiesActive_;};

      control->numericValue=[this,opacity]{const auto& b=currentTools().brushProfiles[currentTools().eraser?1:0];return double(opacity?b.opacity:b.size);};
      control->suffix=opacity?U"%":U"px";

      const int width=control->widthForValue(opacity?U"100":U"64");

      control->setFixedContentWidth(width);

      toolControls_.push_back({control,width});

      control->focus=[this,opacity]{showBrushRange(opacity);};

      auto commit=[this,opacity]{commitBrushField(opacity);if(opacity&&!updatingBrushFields_)layoutToolOptions();};
      control->deferredCommit=commit;
      control->Change.connect(commit);

      control->accept=[this,opacity]{commitBrushField(opacity);requestFocus();layoutToolOptions();};

      control->blur=[this,opacity]{commitBrushField(opacity);};

      control->cancel=[this]{closeParameterRange();};

      control->wheel=[this,opacity,control](int delta){
        if(!opacity){
          setModifierBrushSize(modifierBrushSize()+delta);
          if(control->hasFocus())control->restoreNumericDraft();
          return;
        }
        auto& value=currentTools().brushProfiles[currentTools().eraser?1:0].opacity;
        value=std::clamp(value+delta,0,100);control->setText(std::to_string(value));saveBrushPreferences();layoutToolOptions();invalidate();
      };

      return control;

    };
    brushSizeInput_=number(false);label(U"不透明度");brushOpacityInput_=number(true);

    {auto scrubLabel=static_cast<PixelButton*>(toolControls_[4].first);scrubLabel->setEnabled(true);scrubLabel->framePress=[this](const ui::MouseMessage& msg){numberScrubLastX_=msg.position().x;};scrubLabel->frameDrag=[this](int x){brushOpacityInput_->adjustNumber((x-numberScrubLastX_)*((os::instance()->keyModifiers() & ui::kKeyShiftModifier)?10:1));numberScrubLastX_=x;};}

    auto stepLabel=label(preferenceMessage(*this,U"toolOptions.lineDirectionStep").c_str());
    stepLabel->setId("line-stair-label");
    stepLabel->setEnabled(true);
    stepLabel->enableFlags(ui::IGNORE_MOUSE);
    toolControls_.back().pencilOnly=true;

    lineStepInput_=new PixelEntry(font_,skin_);auto step=lineStepInput_;addChild(step);step->setText(std::to_string(std::clamp(runtimePreferences_.index("tools.lineDirectionStep.Number"),1,16)));step->setEnabled(true);step->hover=[this]{status_=U"斜向直线阶梯比例（1–16）；Shift 直线或 Ctrl+Shift 连接线";invalidateRect(statusBounds());};toolControls_.push_back({step,22,uiGap,true});
    auto commitStep=[this]{
      constexpr auto key="tools.lineDirectionStep.Number";
      const int previous=std::clamp(runtimePreferences_.index(key),1,16);
      try{
        std::size_t used=0;
        const auto text=lineStepInput_->text();
        const double parsed=std::stod(text,&used);
        if(used!=text.size()||!std::isfinite(parsed))return;
        const int value=int(std::floor(std::clamp(parsed,1.,16.)+.5));
        if(value!=previous){
          auto next=runtimePreferences_;
          next.set(key,std::to_string(value));
          if(!smoke_){
            if(!runtimePreferencesReadable_)throw std::runtime_error("Original preferences unreadable; file preserved");
            const auto bytes=next.encode();
            writeExportBytesAtomic(palettePreferencePath().parent_path()/"editor-preferences.txt",{bytes.begin(),bytes.end()});
          }
          runtimePreferences_=std::move(next);
          saveBrushPreferences();
          invalidateRect(canvasViewport());
        }
        if(lineStepInput_->text()!=std::to_string(value))lineStepInput_->setText(std::to_string(value));
      }catch(const std::exception&){
        lineStepInput_->setText(std::to_string(previous));
      }
    };
    step->numeric=true;
    step->numericMinimum=1;
    step->numericMaximum=16;
    step->numericStep=1;
    step->focus=[this,step]{showPropertyRange(step,1,16);};
    step->Change.connect(commitStep);
    step->accept=[this,commitStep]{commitStep();requestFocus();};
    step->blur=commitStep;
    perfectPixelsButton_=icon("checkboxUnchecked",U"完美像素：移除笔画转角的多余像素",true);auto perfect=perfectPixelsButton_;perfect->Click.connect([this]{const bool enabled=!currentTools().brushProfiles[0].perfectPixels;for(auto& b:currentTools().brushProfiles)b.perfectPixels=enabled;saveBrushPreferences();layoutToolOptions();invalidate();});perfect->caption=U"完美像素";perfect->hover=[this]{status_=preferenceMessage(*this,U"toolOptions.perfectPixels");invalidateRect(statusBounds());};perfect->bareIconWithCaption=true;toolControls_.back().second=11+uiGap+font_.measure(perfect->caption);

    inkButton_=icon("ink-simple",U"墨水模式",true);inkButton_->Click.connect([this]{showInkMenu();});dynamicsButton_=icon("pressure-dynamics",U"压力与速度动态",true);dynamicsButton_->Click.connect([this]{showDynamicsOptions();});

    const auto symmetryStart=toolControls_.size();

    const char* symmetryIcons[]{"symmetry-horizontal","symmetry-vertical","symmetry-diagonal-up","symmetry-diagonal-down","symmetry-rotational","more"};

    for(int i=0;i<6;++i){auto b=icon(symmetryIcons[i],i<5?U"对称绘制":U"对称轴设置");b->setEnabled(true);symmetryButtons_[i]=b;b->Click.connect([this,i]{if(i==5)showSymmetryMenu();else toggleSymmetry(i);});}

    for(std::size_t i=symmetryStart;i+1<toolControls_.size();++i) toolControls_[i].gap=-1;
    commands_[3]->icon="undo";commands_[4]->icon="redo";

    for(auto b:{commands_[3],commands_[4]}) {b->iconSkin=&toolIcons_;b->iconWithCaption=true;}

    auto option=[&](const char32_t* text,int width,auto action){auto b=button(text,action);selectionControls_.push_back({b,width});return b;};

    auto modeGroup=new ui::Widget(ui::kGenericWidget);modeGroup->setTransparent(true);addChild(modeGroup);selectionControls_.push_back({modeGroup,57});

    const char* modeIcons[]{"selection-replace","selection-add","selection-subtract","selection-intersect"};

    const char32_t* modeNames[]{U"替换选区",U"添加选区",U"减去选区",U"相交选区"};

    for(int i=0;i<4;++i){auto b=new PixelButton(font_,skin_,U"",[this,i]{currentTools().selectionMode=i;saveSelectionPreferences();layoutToolOptions();invalidateRect(canvasViewport());});b->icon=modeIcons[i];b->iconSkin=&toolIcons_;b->skinStyle="icon_button";b->iconGroupIndex=i;b->iconGroupCount=4;b->hover=[this,i,modeNames]{status_=modeNames[i];invalidateRect(statusBounds());};modeGroup->addChild(b);selectionModeButtons_[i]=b;}

    auto wandNumber=[&](bool gap){auto entry=new PixelEntry(font_,skin_);entry->numeric=true;entry->deferredNumeric=true;entry->numericExpressionFilter=true;entry->numericSteppers=true;entry->setId(gap?"wand-gap":"wand-tolerance");if(gap)entry->suffix=U"px";
      entry->numericMounted=[this,gap]{const bool eraser=currentTools().fillTool&&currentTools().magicEraserTool;const bool wand=currentTools().selectionTool&&currentTools().selectionKind==4&&!selectionPropertiesActive_;return (wand||eraser)&&(!gap||((eraser?currentTools().magicEraserContiguous:currentTools().wandOptions.contiguous)&&currentTools().wandOptions.gapClosing));};entry->numericMinimum=gap?1:0;entry->numericMaximum=gap?16:255;entry->numericValue=[this,gap]{return double(gap?currentTools().wandOptions.gapThreshold:currentTools().wandOptions.tolerance);};
      addChild(entry);selectionControls_.push_back({entry,gap?30:32});auto commit=[this,entry,gap]{try{std::size_t used=0;const double raw=std::stod(entry->text(),&used);if(used!=entry->text().size()||!std::isfinite(raw))return;const int value=int(std::floor(std::clamp(raw,gap?1.:0.,gap?16.:255.)+.5));if(gap)currentTools().wandOptions.gapThreshold=value;else currentTools().wandOptions.tolerance=value;saveBrushPreferences();}catch(...){}layoutToolOptions();};entry->deferredCommit=commit;entry->Change.connect(commit);entry->accept=[this,commit]{commit();closeParameterRange();requestFocus();};entry->blur=commit;entry->cancel=[this]{closeParameterRange();};entry->focus=[this,entry,gap]{openParameterRange(entry,gap?1:0,gap?16:255);};entry->hover=[this,gap]{status_=preferenceMessage(*this,gap?U"toolOptions.closureThresholdHint":U"toolOptions.magicWandTolerance");invalidateRect(statusBounds());};return entry;};

    auto wandToleranceLabel=option(U"容差",28,[]{});wandToleranceLabel->labelOnly=true;wandToleranceLabel->setId("wand-tolerance-label");wandToleranceInput_=wandNumber(false);wandToleranceLabel->pointerPress=[this](const ui::MouseMessage& message){if(message.left()){wandToleranceInput_->requestFocus();openParameterRange(wandToleranceInput_,0,255);}};

    wandContiguousButton_=option(U"连续",45,[this]{if(currentTools().fillTool&&currentTools().magicEraserTool)currentTools().magicEraserContiguous=!currentTools().magicEraserContiguous;else currentTools().wandOptions.contiguous=!currentTools().wandOptions.contiguous;saveBrushPreferences();layoutToolOptions();invalidate();});

    wandGapButton_=option(U"智能闭合",65,[this]{currentTools().wandOptions.gapClosing=!currentTools().wandOptions.gapClosing;saveBrushPreferences();layoutToolOptions();invalidate();});wandGapInput_=wandNumber(true);

    for(auto b:{wandContiguousButton_,wandGapButton_}){b->iconSkin=&toolIcons_;b->bareIconWithCaption=true;}

    wandConnectivityButton_=option(U"4 方连接",57,[this]{currentTools().wandOptions.connectivity=currentTools().wandOptions.connectivity==4?8:4;currentTools().fillOptions.connectivity=currentTools().wandOptions.connectivity;saveBrushPreferences();layoutToolOptions();invalidate();});

    wandReferenceButton_=option(U"",15,[this]{showFillSettings(wandReferenceButton_);});wandReferenceButton_->icon="properties";wandReferenceButton_->iconSkin=&toolIcons_;

    selectionBrushAngleInput_=new PixelEntry(font_,skin_);selectionBrushAngleInput_->numeric=true;selectionBrushAngleInput_->deferredNumeric=true;selectionBrushAngleInput_->numericExpressionFilter=true;selectionBrushAngleInput_->numericSteppers=true;selectionBrushAngleInput_->suffix=U"°";selectionBrushAngleInput_->numericMinimum=-180;selectionBrushAngleInput_->numericMaximum=180;selectionBrushAngleInput_->numericValue=[this]{return currentTools().pencilImageBrushAngle;};selectionBrushAngleInput_->numericMounted=[this]{const auto& b=currentTools().brushProfiles[0];return currentTools().selectionTool&&currentTools().selectionKind==5&&!selectionPropertiesActive_&&b.size>1&&b.shape!=BrushShape::Round;};addChild(selectionBrushAngleInput_);selectionControls_.push_back({selectionBrushAngleInput_,42});
    auto angleCommit=[this]{try{std::size_t used=0;const double value=std::stod(selectionBrushAngleInput_->text(),&used);if(used!=selectionBrushAngleInput_->text().size()||!std::isfinite(value))return;currentTools().pencilImageBrushAngle=std::floor(std::clamp(value,-180.,180.)+.5);currentTools().selectionBrushAngle=int(currentTools().pencilImageBrushAngle);saveBrushPreferences();}catch(...){}layoutToolOptions();invalidateRect(canvasViewport());};selectionBrushAngleInput_->deferredCommit=angleCommit;selectionBrushAngleInput_->Change.connect(angleCommit);selectionBrushAngleInput_->blur=angleCommit;selectionBrushAngleInput_->accept=[this,angleCommit]{angleCommit();closeParameterRange();requestFocus();};selectionBrushAngleInput_->cancel=[this]{closeParameterRange();};selectionBrushAngleInput_->focus=[this]{openParameterRange(selectionBrushAngleInput_,-180,180);};selectionBrushAngleInput_->hover=[this]{status_=preferenceMessage(*this,U"toolOptions.adjustBrushRotation");invalidateRect(statusBounds());};

    selectionAlgorithmButton_=option(U"快速旋转",70,[this]{if(selectionDragging_ || floatingDragging_)return;currentTools().selectionRotSprite=!currentTools().selectionRotSprite;saveBrushPreferences();if(auto target=currentDocument().floatingTransform())currentDocument().transformFloatingPaste(*target,currentTools().selectionRotSprite);layoutToolOptions();invalidateRect(canvasViewport());});

    auto propertyState=std::make_shared<SelectionPropertyControls>();setProperty(propertyState);propertyState->algorithmLabel=button(U"",[]{});propertyState->algorithmLabel->labelOnly=true;propertyState->algorithmLabel->setEnabled(false);propertyState->algorithmLabel->setVisible(false);
    propertyState->ratioButton=button(U"",[this,propertyState]{if(currentView().freeTransform)return;if(auto t=selectionTransformTarget()){propertyState->ratio=propertyState->ratio?std::nullopt:std::optional<double>(t->width/std::max(1.,t->height));layoutToolOptions();}});propertyState->ratioButton->setId("selection-aspect-ratio");propertyState->ratioButton->icon="aspectLink";propertyState->ratioButton->iconSkin=&toolIcons_;propertyState->ratioButton->setVisible(false);
    for(int index=0;index<6;++index){
      auto input=new PixelEntry(font_,skin_);input->numeric=true;input->deferredNumeric=true;input->numericExpressionFilter=true;input->numericSteppers=true;input->numericMinimum=index>=4?(index==4?-180:-89):-1000000000;input->numericMaximum=index>=4?(index==4?180:89):1000000000;input->numericStep=index>=4?.1:1;input->numericMounted=[this]{return currentTools().selectionTool&&selectionPropertiesActive_&&bool(currentDocument().selection());};
      input->numericValue=[this,index]{if(auto target=selectionTransformTarget()){const auto value=selectionPropertyTarget(*target);const auto t=&value;if(index==0)return t->x;if(index==1)return t->y;if(index==2)return t->width*(t->flipHorizontal?-1:1);if(index==3)return t->height*(t->flipVertical?-1:1);if(index==4)return t->angle;return selectionPropertyShearAngle(*t);}return 0.;};if(index>=4)input->suffix=U"°";addChild(input);
      if(index<5){selectionTransformFields_[index]=input;selectionControls_.push_back({input,48});}else {propertyState->shear=input;input->setId("selection-shear-angle");input->setVisible(false);}
      auto label=button(U"",[]{});label->labelOnly=true;label->setEnabled(false);label->setVisible(false);propertyState->labels[index]=label;
      if(index>=4)input->focus=[this,input,index]{openParameterRange(input,index==4?-180:-89,index==4?180:89);};
      auto commit=[this,input,index,propertyState]{if(selectionDragging_||floatingDragging_)return;try{std::size_t used=0;const double value=std::stod(input->text(),&used);if(used!=input->text().size()||!std::isfinite(value)||!currentDocument().selection())return;auto current=selectionTransformTarget();if(!current)return;const auto legacy=selectionPropertyTarget(*current);const auto pivot=currentView().pivot.value_or(TransformPoint{legacy.x+legacy.width/2,legacy.y+legacy.height/2});auto target=selectionPropertyChange(*current,index,value,pivot,currentView().freeTransform?std::nullopt:propertyState->ratio);if(!currentDocument().beginSelectionContentMove(false,currentView().frameSelection))return;currentDocument().transformFloatingPaste(target,currentTools().selectionRotSprite);selectionPropertiesActive_=true;layoutToolOptions();invalidateRect(canvasViewport());}catch(...){}};
      input->deferredCommit=commit;input->Change.connect(commit);input->blur=commit;input->accept=[this,commit]{commit();closeParameterRange();requestFocus();layoutToolOptions();};input->cancel=[this]{closeParameterRange();};
    }


    auto fillButton=[&](const char32_t* caption,int width,std::function<void()> action){auto b=button(caption,[this,action]{action();saveBrushPreferences();layoutToolOptions();invalidate();});fillControls_.push_back({b,width});return b;};

    auto fillNumber=[&](bool gap){auto input=new PixelEntry(font_,skin_);input->numeric=true;input->deferredNumeric=true;input->numericExpressionFilter=true;input->numericSteppers=true;input->numericMounted=[this,gap]{return currentTools().fillTool&&!currentTools().magicEraserTool&&(!gap||(currentTools().fillOptions.contiguous&&currentTools().fillOptions.gapClosing));};if(gap)input->suffix=U"px";input->numericMinimum=gap?1:0;input->numericMaximum=gap?16:255;input->numericValue=[this,gap]{return double(gap?currentTools().fillOptions.gapThreshold:currentTools().fillOptions.tolerance);};addChild(input);fillControls_.push_back({input,34});auto commit=[this,input,gap]{try{std::size_t used=0;double value=std::stod(input->text(),&used);if(used!=input->text().size() || !std::isfinite(value))return;const int next=int(std::floor(std::clamp(value,gap?1.0:0.0,gap?16.0:255.0)+.5));if(gap)currentTools().fillOptions.gapThreshold=next;else currentTools().fillOptions.tolerance=next;saveBrushPreferences();}catch(...){}layoutToolOptions();};input->deferredCommit=commit;input->Change.connect(commit);input->blur=commit;input->accept=[this,commit]{commit();closeParameterRange();requestFocus();};input->cancel=[this]{closeParameterRange();requestFocus();};input->focus=[this,input,gap]{openParameterRange(input,gap?1:0,gap?16:255);};return input;};

    auto fillToleranceLabel=fillButton(U"容差",28,[]{});fillToleranceLabel->labelOnly=true;fillToleranceLabel->setId("fill-tolerance-label");fillToleranceInput_=fillNumber(false);fillToleranceLabel->pointerPress=[this](const ui::MouseMessage& message){if(message.left()){fillToleranceInput_->requestFocus();openParameterRange(fillToleranceInput_,0,255);}};

    fillContiguousButton_=fillButton(U"连续",45,[this]{currentTools().fillOptions.contiguous=!currentTools().fillOptions.contiguous;});

    fillGapButton_=fillButton(U"智能闭合",65,[this]{currentTools().fillOptions.gapClosing=!currentTools().fillOptions.gapClosing;});auto gapLabel=fillButton(U"",0,[]{});gapLabel->labelOnly=true;gapLabel->setId("fill-gap-label");fillGapInput_=fillNumber(true);gapLabel->pointerPress=[this](const ui::MouseMessage& message){if(message.left()){fillGapInput_->requestFocus();openParameterRange(fillGapInput_,1,16);}};

    for(auto b:{fillContiguousButton_,fillGapButton_}){b->iconSkin=&toolIcons_;b->bareIconWithCaption=true;}

    fillConnectivityButton_=fillButton(U"4 方连接",57,[this]{currentTools().fillOptions.connectivity=currentTools().fillOptions.connectivity==4?8:4;currentTools().wandOptions.connectivity=currentTools().fillOptions.connectivity;});

    fillReferenceButton_=fillButton(U"",15,[this]{showFillSettings(fillReferenceButton_);});fillReferenceButton_->icon="properties";fillReferenceButton_->iconSkin=&toolIcons_;
    for(auto [widget,key]:std::initializer_list<std::pair<PixelButton*,const char32_t*>>{{fillContiguousButton_,U"toolOptions.contiguousFill"},{fillGapButton_,U"toolOptions.smartClosureHint"},{gapLabel,U"toolOptions.closureThresholdHint"},{fillReferenceButton_,U"toolOptions.fillSettings"}})widget->hover=[this,key]{status_=preferenceMessage(*this,key);invalidateRect(statusBounds());};fillToleranceInput_->hover=[this]{status_=preferenceMessage(*this,U"toolOptions.fillTolerance");invalidateRect(statusBounds());};fillGapInput_->hover=[this]{status_=preferenceMessage(*this,U"toolOptions.closureThresholdHint");invalidateRect(statusBounds());};auto pivotButton=option(U"",15,[this]{showSelectionPivotPopup();});pivotButton->icon="selection-pivot-preset-4";pivotButton->iconSkin=&toolIcons_;pivotButton->iconGroupCount=1;

    auto shrinkButton=option(U"",15,[this]{shrinkSelectionToContent();});shrinkButton->icon="selection-shrink";shrinkButton->iconSkin=&toolIcons_;shrinkButton->iconGroupCount=1;shrinkButton->hover=[this]{status_=U"收缩选区至内容";invalidateRect(statusBounds());};

    selectionRoundedButton_=option(U"圆角",43,[this]{currentTools().selectionRounded=!currentTools().selectionRounded;saveSelectionPreferences();layoutToolOptions();invalidate();});selectionRoundedButton_->iconSkin=&toolIcons_;selectionRoundedButton_->bareIconWithCaption=true;

    selectionCornerRadiusInput_=new PixelEntry(font_,skin_);selectionCornerRadiusInput_->numeric=true;selectionCornerRadiusInput_->deferredNumeric=true;selectionCornerRadiusInput_->numericExpressionFilter=true;selectionCornerRadiusInput_->numericSteppers=true;selectionCornerRadiusInput_->numericMinimum=0;selectionCornerRadiusInput_->numericMaximum=256;selectionCornerRadiusInput_->numericValue=[this]{return double(currentTools().selectionCornerRadius);};selectionCornerRadiusInput_->numericMounted=[this]{return currentTools().selectionTool&&currentTools().selectionKind==0&&currentTools().selectionRounded&&!selectionPropertiesActive_;};selectionCornerRadiusInput_->suffix=U"px";addChild(selectionCornerRadiusInput_);selectionControls_.push_back({selectionCornerRadiusInput_,44});auto radiusCommit=[this]{try{std::size_t used=0;double value=std::stod(selectionCornerRadiusInput_->text(),&used);if(used==selectionCornerRadiusInput_->text().size() && std::isfinite(value)){currentTools().selectionCornerRadius=int(std::floor(std::clamp(value,0.0,256.0)+.5));saveSelectionPreferences();}}catch(...){}layoutToolOptions();};selectionCornerRadiusInput_->deferredCommit=radiusCommit;selectionCornerRadiusInput_->Change.connect(radiusCommit);selectionCornerRadiusInput_->blur=radiusCommit;selectionCornerRadiusInput_->accept=[this,radiusCommit]{radiusCommit();requestFocus();};selectionCornerRadiusInput_->cancel=[]{};selectionCornerRadiusInput_->hover=[this]{status_=preferenceMessage(*this,U"toolOptions.cornerRadius");invalidateRect(statusBounds());};
    // Append this label so existing selection transform control slots remain stable.
    auto wandGapLabel=option(U"",0,[]{});wandGapLabel->labelOnly=true;wandGapLabel->setId("wand-gap-label");wandGapLabel->pointerPress=[this](const ui::MouseMessage& message){if(message.left()){wandGapInput_->requestFocus();openParameterRange(wandGapInput_,1,16);}};
    for(auto [widget,key]:std::initializer_list<std::pair<PixelButton*,const char32_t*>>{{wandContiguousButton_,U"toolOptions.contiguousSelection"},{wandGapButton_,U"toolOptions.smartClosureHint"},{wandGapLabel,U"toolOptions.closureThresholdHint"},{wandReferenceButton_,U"toolOptions.fillSettings"}})widget->hover=[this,key]{status_=preferenceMessage(*this,key);invalidateRect(statusBounds());};
    // EditorToolOptions stroke angle: per-tool profile, native draft semantics.
    auto basicAngle=new PixelEntry(font_,skin_);basicAngle->setId("basic-brush-angle");
    addChild(basicAngle);basicAngle->numeric=true;basicAngle->deferredNumeric=true;
    basicAngle->suffix=U"°";basicAngle->numericMinimum=-180;basicAngle->numericMaximum=180;
    basicAngle->numericMounted=[this]{const auto& b=currentTools().brushProfiles[currentTools().eraser?1:0];return (ordinaryBrushTool()||(currentTools().shapeTool&&(currentTools().shapeKind==ShapeKind::Line||currentTools().shapeKind==ShapeKind::Curve)))&&(currentTools().pencilImageBrush||(b.size>1&&b.shape!=BrushShape::Round));};
    basicAngle->numericValue=[this]{return currentTools().pencilImageBrushAngle;};
    basicAngle->setFixedContentWidth(basicAngle->widthForValue(U"-180"));
    toolControls_.push_back({basicAngle,basicAngle->contentWidth()});
    basicAngle->hover=[this]{status_=preferenceMessage(*this,U"toolOptions.adjustBrushRotation");invalidateRect(statusBounds());};
    auto commitBasicAngle=[this,basicAngle]{if(!basicAngle->numericMounted())return;try{std::size_t used=0;const double value=std::stod(basicAngle->text(),&used);if(used!=basicAngle->text().size()||!std::isfinite(value))return;currentTools().pencilImageBrushAngle=std::floor(std::clamp(value,-180.,180.)+.5);saveBrushPreferences();}catch(...){}layoutToolOptions();invalidateRect(canvasViewport());};
    basicAngle->deferredCommit=commitBasicAngle;basicAngle->Change.connect(commitBasicAngle);basicAngle->blur=commitBasicAngle;
    basicAngle->accept=[this,commitBasicAngle]{commitBasicAngle();closeParameterRange();requestFocus();};
    basicAngle->cancel=[this]{closeParameterRange();};
    basicAngle->focus=[this,basicAngle]{openParameterRange(basicAngle,-180,180);};


  }

void Editor::showFillSettings(PixelButton* trigger,bool gradient){
    configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));
    auto text=[this](const char32_t* key){return preferenceMessage(*this,key);};
    PixelMenu menu(skin_);menu.setProperty(std::make_shared<ui::Property>("moonsprite.fill-settings"));const bool wand=trigger==wandReferenceButton_;const bool visible=gradient?currentTools().gradientOptions.visibleLayers:wand?currentTools().wandOptions.visibleLayers:currentTools().fillOptions.visibleLayers;const int connectivity=gradient?currentTools().gradientOptions.connectivity:wand?currentTools().wandOptions.connectivity:currentTools().fillOptions.connectivity;
    std::array<PixelMenuItem*,4> choices{};
    auto heading=[&](const char32_t* key){auto item=new PixelMenuItem(font_,skin_,text(key));item->setEnabled(false);menu.addChild(item);};
    heading(U"toolOptions.fillReference");
    for(int i=0;i<2;++i){auto item=new PixelMenuItem(font_,skin_,text(i?U"toolOptions.fillReferenceVisibleLayers":U"toolOptions.fillReferenceCurrentLayer"));item->menuMarks=&toolIcons_;item->checked=[visible,i]{return visible==(i!=0);};item->Click.connect([this,i,gradient]{currentTools().fillOptions.visibleLayers=currentTools().wandOptions.visibleLayers=currentTools().gradientOptions.visibleLayers=i!=0;if(gradient)gradientChanged();else{saveBrushPreferences();refresh();}});menu.addChild(item);choices[i]=item;}
    menu.addChild(new PixelMenuSeparator(skin_));heading(U"toolOptions.fillConnectivity");
    for(int n:{4,8}){auto item=new PixelMenuItem(font_,skin_,text(n==4?U"toolOptions.fillConnectivity4":U"toolOptions.fillConnectivity8"));item->menuMarks=&toolIcons_;item->checked=[connectivity,n]{return connectivity==n;};item->Click.connect([this,n,gradient]{currentTools().fillOptions.connectivity=currentTools().wandOptions.connectivity=currentTools().gradientOptions.connectivity=n;if(gradient)gradientChanged();else{saveBrushPreferences();refresh();}});menu.addChild(item);choices[n==4?2:3]=item;}
    int testChoice=-1;if(smoke_)for(int n=0;n<4;++n)if(getProperty("moonsprite.fill-settings-check-"+std::to_string(n)))testChoice=n;
    bool exercised=false;std::exception_ptr failure;ui::Timer verify(40,this);
    if(testChoice>=0){verify.Tick.connect([&]{verify.stop();try{for(int n=0;n<4;++n)if(!menu.bounds().contains(choices[n]->bounds())||choices[n]->checked()!=(n<2?visible==(n!=0):connectivity==(n==2?4:8)))throw std::runtime_error("Fill reference menu geometry or selected state");choices[testChoice]->Click();exercised=true;}catch(...){failure=std::current_exception();}if(menu.window())menu.window()->closeWindow(nullptr);});verify.start();}
    const auto at=trigger->bounds();menu.showPopup({at.x,at.y2()},display());verify.stop();requestFocus();
    if(failure)std::rethrow_exception(failure);if(testChoice>=0&&!exercised)throw std::runtime_error("Fill reference menu verification did not run");
}

void Editor::showGradientStopsMenu(bool verify){
    const bool samplingPendingAtOpen=gradientPending_;

    currentTools().gradientFreeform=true;if(currentTools().gradientStops.size()<2)resetGradientStops(currentTools().gradientStops,gradientStop_,ink_,currentDocument().palette().secondary);

    constexpr int inset=DialogLayout::inset,gap=DialogLayout::gap;
    constexpr int trackHeight=22,fieldY=DialogLayout::bodyTop+trackHeight+gap;
    constexpr int actionsY=fieldY+DialogLayout::rowStep;
    constexpr int height=DialogLayout::fit(actionsY+textControlHeight);
    const int positionWidth=font_.measure(U"100%")+16;
    const int hexWidth=font_.measure(U"#FFFFFFFF")+16;
    const int actionWidth=std::max({font_.measure(U"添加"),font_.measure(U"删除"),font_.measure(U"反转"),font_.measure(U"重置")})+14;
    const int bodyWidth=std::max(positionWidth+2*hexWidth+2*gap,4*actionWidth+3*gap);
    const int width=bodyWidth+2*inset;
    const int hexX=inset+positionWidth+gap, swatchX=hexX+hexWidth+gap;
    ToolPropertyPopup popup(skin_,font_,U"自由色标");
    popup.setDisplay(display(),false);popup.setWantFocus(true);
    popup.setBounds(toolPopupBounds(gradientFreeformButton_,width,height));

    auto track=new GradientStopsTrack(toolIcons_);
    track->stops=&currentTools().gradientStops;track->selected=&gradientStop_;
    popup.place(track,{inset,DialogLayout::bodyTop,bodyWidth,trackHeight});

    auto position=new PixelEntry(font_,skin_);position->numeric=true;position->suffix=U"%";
    popup.place(position,{inset,fieldY,positionWidth,textControlHeight});

    auto color=new PixelEntry(font_,skin_);
    popup.place(color,{hexX,fieldY,hexWidth,textControlHeight});
    // GradientStopsEditor.tsx: selected-stop filled ColorValueControl.
    bool closingStops=false;
    std::unique_ptr<ColorEditorPopup> stopColorEditor;
    gradientStopsFocusOwner_=&popup;
    struct ResetStopsFocus {std::function<void()> run;~ResetStopsFocus(){run();}} resetStopsFocus{[this]{gradientStopsFocusOwner_=nullptr;gradientStopsColorFocusOwner_=nullptr;}};
    PixelButton* colorValue=nullptr;
    colorValue=new PixelButton(font_,skin_,U"",[&,this]{
      if(stopColorEditor && stopColorEditor->isVisible()){stopColorEditor->closeWindow(nullptr);return;}
      if(!stopColorEditor){
        stopColorEditor=std::make_unique<ColorEditorPopup>(font_,skin_,toolIcons_,smoke_?assets_.parent_path()/"gradient-color-editor-smoke-size.txt":palettePreferencePath().parent_path()/"gradient-color-editor-size.txt");
        gradientStopsColorFocusOwner_=stopColorEditor.get();
        stopColorEditor->Close.connect([&](ui::CloseEvent&){if(!closingStops){popup.setClickBehavior(ui::PopupWindow::ClickBehavior::CloseOnClickInOtherWindow);popup.requestFocus();}});
      }
      std::vector<Pixel> colors;for(const auto& entry:currentDocument().palette().entries)if(entry.id)colors.push_back(entry.color);
      popup.setClickBehavior(ui::PopupWindow::ClickBehavior::DoNothingOnClick);
      stopColorEditor->open(colorValue->bounds(),bounds(),currentTools().gradientStops[gradientStop_].color,U"渐变色标",colors,[&,this](Pixel next){
        if(closingStops || currentTools().gradientStops.empty())return;
        gradientStop_=std::clamp(gradientStop_,0,int(currentTools().gradientStops.size())-1);
        currentTools().gradientStops[gradientStop_].color=next;colorValue->swatch=next;
        if(!color->hasFocus())color->setText(paletteHex(next));
        colorValue->invalidate();track->invalidate();gradientChanged();
      },[&,this](bool active){setColorEditorSampling(active,stopColorEditor.get());});
      stopColorEditor->canvasSamplingInput=[&,this](ui::Message* message){
        if(auto mouse=dynamic_cast<ui::MouseMessage*>(message);mouse&&!eyedropperGesture_.active()&&popup.bounds().contains(mouse->positionForDisplay(popup.display())))return false;
        return processColorEditorCanvasSampling(message);
      };
    });
    colorValue->colorRole=true;
    bindGlobalColorDrag(*colorValue,[&,this](Pixel next){if(closingStops||currentTools().gradientStops.empty())return;gradientStop_=std::clamp(gradientStop_,0,int(currentTools().gradientStops.size())-1);currentTools().gradientStops[gradientStop_].color=next;colorValue->swatch=next;if(!color->hasFocus())color->setText(paletteHex(next));colorValue->invalidate();track->invalidate();gradientChanged();});
    popup.place(colorValue,{swatchX,fieldY,width-inset-swatchX,textControlHeight});
    popup.Close.connect([&](ui::CloseEvent&){closingStops=true;if(stopColorEditor)stopColorEditor->closeWindow(nullptr);});

    auto sync=[&]{if(stopColorEditor && stopColorEditor->isVisible()){closingStops=true;stopColorEditor->closeWindow(nullptr);closingStops=false;}gradientStop_=std::clamp(gradientStop_,0,int(currentTools().gradientStops.size())-1);if(!position->hasFocus())position->setText(std::to_string(gradientRound(currentTools().gradientStops[gradientStop_].position*100)));if(!color->hasFocus())color->setText(paletteHex(currentTools().gradientStops[gradientStop_].color));colorValue->swatch=currentTools().gradientStops[gradientStop_].color;colorValue->invalidate();track->invalidate();};sync();

    track->changed=[&,this]{sync();gradientChanged();};
    track->activateColor=[&]{colorValue->Click();};

    position->Change.connect([&,this]{try{const double next=std::stod(position->text())/100;if(!std::isfinite(next))return;auto& stops=currentTools().gradientStops;moveGradientStop(stops,gradientStop_,next,stops[gradientStop_].position);gradientChanged();sync();}catch(...){} });

    color->Change.connect([&,this]{Pixel next;if(parsePaletteHex(color->text(),next)){currentTools().gradientStops[gradientStop_].color=next;gradientChanged();colorValue->swatch=next;colorValue->invalidate();track->invalidate();}});

    for(int index:{14,15,16,17}){auto source=static_cast<PixelButton*>(gradientControls_[index].first);auto action=new PixelButton(font_,skin_,source->caption,[&,source]{source->Click();sync();});const int available=bodyWidth-3*gap;const int column=index-14;const int start=column*available/4;popup.place(action,{inset+start+column*gap,actionsY,(column+1)*available/4-start,textControlHeight});}

    auto close=new PixelButton(font_,skin_,U"关闭",[&]{popup.closeWindow(nullptr);});popup.place(close,{width-inset-actionWidth,DialogLayout::footer(height),actionWidth,textControlHeight});

    ui::Timer timer(50,&popup);if(verify){timer.Tick.connect([&]{if(gradientPending_!=samplingPendingAtOpen || (samplingPendingAtOpen&&!currentDocument().gradientActive()))throw std::runtime_error("Opening gradient color windows cancelled pending gradient");if(track->parent()!=&popup || position->parent()!=&popup || color->parent()!=&popup)throw std::runtime_error("Gradient editor controls must belong to dialog");for(auto widget:{static_cast<ui::Widget*>(track),static_cast<ui::Widget*>(position),static_cast<ui::Widget*>(color),static_cast<ui::Widget*>(colorValue),static_cast<ui::Widget*>(close)}){const auto point=popup.display()->nativeWindow()->pointToScreen(widget->bounds().center());if(manager()->pickFromScreenPos(point)!=widget || !manager()->isWidgetClickable(widget))throw std::runtime_error("Property dialog click blocked: target="+std::to_string(widget==track?0:widget==position?1:widget==color?2:3)+" bounds="+std::to_string(widget->bounds().x)+","+std::to_string(widget->bounds().y)+" popup="+std::to_string(popup.bounds().x)+","+std::to_string(popup.bounds().y)+" picked="+std::to_string(manager()->pickFromScreenPos(point)==&popup)+" clickable="+std::to_string(manager()->isWidgetClickable(widget)));ui::MouseMessage down(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,widget->bounds().center());down.setDisplay(popup.display());down.setFromFilter(true);if(manager()->sendMessage(&down))throw std::runtime_error("Background global filter swallowed popup click");}const auto beforeColor=currentTools().gradientStops[gradientStop_].color;const auto beforeHistory=currentDocument().historySize();const auto beforePixels=currentDocument().pixels();
      if(std::wstring(GetCommandLineW()).find(L"--linked-gradient-cancel-only")!=std::wstring::npos){
       const auto savedStops=currentTools().gradientStops;const int savedStop=gradientStop_;const auto h=currentDocument().historyPosition();const auto pixels=currentDocument().pixels();
       currentTools().gradientStops={{0,0xff123456},{.5,0xffabcdef},{1,0xff778899}};gradientStop_=1;
       const auto r=track->bounds();const int startX=r.x+5*uiScale+(r.w-11*uiScale)/2;const int y=r.y+10*uiScale;const int toX=startX+24*uiScale;
       auto pointer=[&](ui::MessageType type,int x,int py,ui::MouseButton button){ui::MouseMessage event(type,os::PointerType::Mouse,button,ui::kKeyNoneModifier,{x,py});event.setDisplay(popup.display());track->onProcessMessage(&event);if(type==ui::kMouseDownMessage)track->enableFlags(ui::HAS_CAPTURE);};
       auto unchanged=[&]{return currentTools().gradientStops.size()==3&&currentTools().gradientStops[1].position==.5;};
       pointer(ui::kMouseDownMessage,startX,y,ui::kButtonLeft);pointer(ui::kMouseMoveMessage,toX,y,ui::kButtonNone);pointer(ui::kMouseUpMessage,toX,y,ui::kButtonLeft);
       if(!unchanged()||track->hasCapture())throw std::runtime_error("Gradient late unpressed move after click must cancel without changing stop");
       pointer(ui::kMouseDownMessage,startX,y,ui::kButtonLeft);pointer(ui::kMouseMoveMessage,toX,y,ui::kButtonLeft);const double moved=currentTools().gradientStops[1].position;
       if(!(moved>.5))throw std::runtime_error("Gradient pressed move still updates selected stop");
       pointer(ui::kMouseMoveMessage,toX,r.y2()+25*uiScale,ui::kButtonLeft);pointer(ui::kMouseMoveMessage,toX+30*uiScale,y,ui::kButtonNone);pointer(ui::kMouseUpMessage,toX+30*uiScale,y,ui::kButtonLeft);
       if(currentTools().gradientStops.size()!=3||currentTools().gradientStops[1].position!=moved||track->hasCapture())throw std::runtime_error("Gradient unpressed move clears pending deletion while preserving already moved value");
       pointer(ui::kMouseMoveMessage,startX,y,ui::kButtonLeft);if(currentTools().gradientStops[1].position!=moved)throw std::runtime_error("Gradient cancelled drag must ignore later pressed move");
       pointer(ui::kMouseDownMessage,toX,y,ui::kButtonLeft);pointer(ui::kMouseMoveMessage,toX,r.y2()+25*uiScale,ui::kButtonLeft);pointer(ui::kMouseUpMessage,toX,r.y2()+25*uiScale,ui::kButtonLeft);
       if(currentTools().gradientStops.size()!=2||track->hasCapture()||currentDocument().historyPosition()!=h||currentDocument().pixels()!=pixels)throw std::runtime_error("Gradient normal pressed removal keeps two endpoints and document pixels history unchanged");
       currentTools().gradientStops=savedStops;gradientStop_=savedStop;track->changed();track->invalidate();
      }
      const auto stopsBeforeDouble=currentTools().gradientStops;const int originalStop=gradientStop_;
      auto doubleStop=[&](int index,ui::MouseButton button){const auto r=track->bounds();const int x=r.x+gradientRound(currentTools().gradientStops[index].position*(r.w/uiScale-11))*uiScale+5*uiScale;ui::MouseMessage event(ui::kDoubleClickMessage,os::PointerType::Mouse,button,ui::kKeyNoneModifier,{x,r.y+10*uiScale});event.setDisplay(popup.display());track->onProcessMessage(&event);};
      const int activatedStop=gradientStop_==0?int(currentTools().gradientStops.size())-1:0;
      doubleStop(activatedStop,ui::kButtonRight);
      if(stopColorEditor && stopColorEditor->isVisible())throw std::runtime_error("Gradient right double click opened color editor");
      doubleStop(activatedStop,ui::kButtonLeft);
      if(!stopColorEditor || !stopColorEditor->isVisible() || gradientStop_!=activatedStop || stopColorEditor->color()!=currentTools().gradientStops[activatedStop].color || !std::equal(currentTools().gradientStops.begin(),currentTools().gradientStops.end(),stopsBeforeDouble.begin(),stopsBeforeDouble.end(),[](const auto& a,const auto& b){return a.position==b.position&&a.color==b.color;}) || track->hasCapture())throw std::runtime_error("Gradient stop double click selects exact stop and opens owned color editor without mutation");
      doubleStop(originalStop,ui::kButtonLeft);
      if(gradientStop_!=originalStop || !stopColorEditor->isVisible() || stopColorEditor->color()!=beforeColor)throw std::runtime_error("Gradient double click switches owned editor to selected stop");
      {ui::MouseMessage blank(ui::kDoubleClickMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,{track->bounds().center().x,track->bounds().y});blank.setDisplay(popup.display());track->onProcessMessage(&blank);}
      if(gradientStop_!=originalStop || currentTools().gradientStops.size()!=stopsBeforeDouble.size() || !stopColorEditor->isVisible())throw std::runtime_error("Gradient empty ramp double click leaves stop and editor unchanged");
      if(!stopColorEditor || !stopColorEditor->isVisible())throw std::runtime_error("Gradient selected color editor entry");
      stopColorEditor->sampled(0x40112233);
      if(currentTools().gradientStops[gradientStop_].color!=0x40112233 || colorValue->swatch!=0x40112233 || color->text()!=paletteHex(0x40112233))throw std::runtime_error("Gradient selected color live alpha/HEX sync");
      if(currentDocument().historySize()!=beforeHistory || currentDocument().pixels()!=beforePixels)throw std::runtime_error("Gradient color editor changed committed pixels/history");
      if(gradientPending_!=samplingPendingAtOpen)throw std::runtime_error("Gradient popup lost pending transaction before sampling");
      const bool pendingBefore=gradientPending_;const auto primaryBefore=currentDocument().palette().primary,secondaryBefore=currentDocument().palette().secondary;
      const bool gradientToolBefore=currentTools().gradientTool;
      stopColorEditor->testSampling();
      if(!colorEditorSampling_||colorEditorSamplingTarget_!=stopColorEditor.get()||!currentTools().eyedropperTool||gradientPending_!=pendingBefore)throw std::runtime_error("Gradient stop sampling begins preserving transaction");
      std::optional<gfx::Point> samplePoint;
      const auto viewport=canvasViewport();
      for(int y=viewport.y+1;y<viewport.y2()&&!samplePoint;y+=std::max(1,viewport.h/12))for(int x=viewport.x+1;x<viewport.x2();x+=std::max(1,viewport.w/12)){
        gfx::Point at(x,y);if(!popup.bounds().contains(at)&&!stopColorEditor->bounds().contains(at)&&canvasDocumentContains(at)){samplePoint=at;break;}
      }
      if(!samplePoint)throw std::runtime_error("Gradient sampling fixture needs visible canvas outside popups");
      auto sampleMouse=[&](ui::MessageType type){ui::MouseMessage event(type,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,*samplePoint);event.setDisplay(display());event.setFromFilter(true);return stopColorEditor->onProcessMessage(&event);};
      const auto pixel=transformCanvasPoint(*samplePoint);const auto expected=sampleEyedropper(currentDocument(),int(std::floor(pixel.x)),int(std::floor(pixel.y)),eyedropperSource_);
      if(!sampleMouse(ui::kMouseDownMessage)||currentTools().gradientStops[gradientStop_].color!=expected)throw std::runtime_error("Gradient stop samples canvas RGBA");
      sampleMouse(ui::kMouseMoveMessage);sampleMouse(ui::kMouseUpMessage);
      if(colorEditorSampling_||colorEditorSamplingTarget_||eyedropperGesture_.active()||currentTools().gradientTool!=gradientToolBefore||gradientPending_!=pendingBefore||currentDocument().palette().primary!=expected||currentDocument().palette().secondary!=secondaryBefore||currentDocument().historySize()!=beforeHistory||currentDocument().pixels()!=beforePixels)throw std::runtime_error("Gradient sample release restores tool and publishes foreground without history/pixel changes");
      stopColorEditor->testSampling();ui::KeyMessage escape(ui::kKeyDownMessage,ui::kKeyEsc,ui::kKeyNoneModifier,0,0);stopColorEditor->onProcessMessage(&escape);
      if(colorEditorSampling_||colorEditorSamplingTarget_||!stopColorEditor->isVisible()||gradientPending_!=pendingBefore)throw std::runtime_error("Gradient sampling Escape ends only sample");
      stopColorEditor->sampled(beforeColor);stopColorEditor->closeWindow(nullptr);
      colorValue->Click();if(!stopColorEditor->isVisible())throw std::runtime_error("Gradient color editor reopen");
      stopColorEditor->testSampling();
      timer.stop();popup.closeWindow(nullptr);
      if(colorEditorSampling_||colorEditorSamplingTarget_||eyedropperGesture_.active())throw std::runtime_error("Gradient parent close left sampling state");
      if(stopColorEditor->isVisible())throw std::runtime_error("Gradient parent close left color editor open");
    });timer.start();}

    popup.openWindowInForeground();closingStops=true;if(stopColorEditor)stopColorEditor->closeWindow(nullptr);requestFocus();gradientChanged();if(verify&&(gradientPending_!=samplingPendingAtOpen || (samplingPendingAtOpen&&!currentDocument().gradientActive())))throw std::runtime_error("Closing gradient color windows cancelled pending gradient");

  }

void Editor::showFillTexturePopup(bool verify){
    configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));
    auto message=[this](const char32_t* key){return preferenceMessage(*this,key);};
    std::optional<workspace::ToolSessionState> verifyBefore;if(verify)verifyBefore=currentTools();
    struct RestoreTextureFixture{std::function<void()> restore;~RestoreTextureFixture(){if(restore)restore();}} restoreFixture{verify?std::function<void()>([&]{currentTools()=std::move(*verifyBefore);refresh();}):std::function<void()>{}};


    const char32_t* nameKeys[]{U"toolOptions.texture.solid",U"toolOptions.texture.cracks",U"toolOptions.texture.wood",U"toolOptions.texture.grain"};
    const char32_t* generatedKeys[]{U"core.brush.proceduralNoise",U"core.brush.proceduralClouds",U"core.brush.proceduralCells",U"core.brush.proceduralFibers"};
    std::array<std::u32string,4> names,generatedNames;
    int choiceWidth=68;for(int n=0;n<4;++n){names[n]=message(nameKeys[n]);generatedNames[n]=message(generatedKeys[n]);choiceWidth=std::max({choiceWidth,font_.measure(names[n])+12,font_.measure(generatedNames[n])+32});}
    const char32_t* labelKeys[4][3]={{U"toolOptions.parameter.grain",U"toolOptions.parameter.density",U"toolOptions.parameter.contrast"},{U"toolOptions.parameter.scale",U"toolOptions.parameter.detail",U"toolOptions.parameter.contrast"},{U"toolOptions.parameter.size",U"toolOptions.parameter.edge",U"toolOptions.parameter.random"},{U"toolOptions.parameter.spacing",U"toolOptions.parameter.curvature",U"toolOptions.parameter.disorder"}};
    int labelWidth=112;for(const auto& row:labelKeys)for(auto key:row)labelWidth=std::max(labelWidth,font_.measure(message(key))+8);
    for(auto key:{U"toolOptions.parameter.seed",U"toolOptions.parameter.direction",U"toolOptions.amount"})labelWidth=std::max(labelWidth,font_.measure(message(key))+8);
    for(auto key:{U"toolOptions.textureDither",U"toolOptions.textureAntialiasing"})labelWidth=std::max(labelWidth,font_.measure(message(key))-78);
    const int leftWidth=choiceWidth*2+2,rightX=leftWidth+20,entryX=rightX+labelWidth+6;
    ToolPropertyPopup popup(skin_,font_,message(U"toolOptions.fillTexture"));popup.setDisplay(display(),false);popup.setWantFocus(true);popup.setBounds(toolPopupBounds(fillTextureButton_,entryX+90,310));

    auto range=new PixelSlider(font_,skin_);range->minimum=1;range->maximum=16;range->value=currentTools().fillPattern.textureScale;range->percentage=false;popup.place(range,{6,150,leftWidth,textControlHeight});range->setVisible(currentTools().fillPattern.texture!=FillTexture::Solid);

    range->changed=[this](int value){currentTools().fillPattern.textureScale=value;saveBrushPreferences();refresh();};

    std::function<void()> syncProcedural;
    std::array<PixelButton*,4> choices{};

    for(int i=0;i<4;++i){auto choice=new PixelButton(font_,skin_,names[i],[&,i]{// EditorToolOptions.chooseStaticTexture first calls setBrushImage(null).
      currentTools().pencilImageBrush.reset();currentTools().pencilImageBrushId.clear();currentTools().temporaryBrushActive=false;
      currentTools().fillPattern.brushes.clear();currentTools().fillLibrarySelection={};currentTools().fillImageName.clear();
      currentTools().fillPattern.texture=FillTexture(i);range->setVisible(i!=0);for(int j=0;j<4;++j){choices[j]->active=j==i;choices[j]->invalidate();}saveBrushPreferences();refresh();if(syncProcedural)syncProcedural();});choices[i]=choice;choice->active=currentTools().fillPattern.brushes.empty()&&currentTools().pencilImageBrushId.empty()&&int(currentTools().fillPattern.texture)==i;popup.place(choice,{6+(i%2)*(choiceWidth+2),DialogLayout::bodyTop+(i/2)*22,choiceWidth,textControlHeight});}

    auto close=new PixelButton(font_,skin_,message(U"common.close"),[&]{popup.closeWindow(nullptr);});popup.place(close,{6,282,leftWidth,textControlHeight});

    // Legacy BrushThumbnail uses the generated 64x64 coverage as white alpha.
    class ProceduralTextureChoice final:public PixelButton {
     int kind_;std::array<int,5> cached_{{-1,-1,-1,-1,-1}};
     decltype(os::instance()->makeRgbaSurface(64,64)) preview_;
    public:
     ProceduralTextureChoice(const PixelFont& font,const Skin& skin,std::u32string text,std::function<void()> action,int kind):PixelButton(font,skin,text,std::move(action)),kind_(kind){}
     void update(procedural::Settings settings){const std::array<int,5> next{{settings.seed,settings.scale,settings.detail,settings.variation,settings.angle}};if(next==cached_)return;cached_=next;const auto brush=makeProceduralFillBrush(kind_,settings);preview_=os::instance()->makeRgbaSurface(64,64);if(preview_){os::SurfaceLock lock(preview_.get());for(int y=0;y<64;++y)for(int x=0;x<64;++x)preview_->putPixel(gfx::rgba(255,255,255,brush.coverage[y*64+x]),x,y);}}
     void onPaint(ui::PaintEvent& event)override{const auto text=caption;caption.clear();PixelButton::onPaint(event);caption=text;auto& g=*event.graphics();UiPaintScale scale(g);const auto r=uiLogical(clientBounds());if(preview_){ui::Paint paint;paint.blendMode(os::BlendMode::SrcOver);g.drawSurface(preview_.get(),{0,0,64,64},{r.x+4,r.y+(r.h-16)/2,16,16},os::Sampling(os::Sampling::Filter::Nearest),&paint);}font_.draw(g,text,r.x+25,r.y+(r.h-10)/2,skin_[isEnabled()?"text":"muted"]);}
    };
    std::array<ProceduralTextureChoice*,4> generated{};std::array<PixelEntry*,9> numbers{};std::array<PixelButton*,9> numberLabels{};
    auto installGenerated=[&](int kind){auto& pattern=currentTools().fillPattern;pattern.texture=FillTexture::Solid;pattern.brushes={makeProceduralFillBrush(kind,pattern.proceduralSettings[kind])};currentTools().pencilImageBrush.reset();currentTools().pencilImageBrushId=procedural::id(kind);currentTools().temporaryBrushActive=false;currentTools().fillLibrarySelection={};currentTools().fillImageName=generatedNames[kind];range->setVisible(false);saveBrushPreferences();refresh();if(syncProcedural)syncProcedural();};
    for(int kind=0;kind<4;++kind){generated[kind]=new ProceduralTextureChoice(font_,skin_,generatedNames[kind],[&,kind]{installGenerated(kind);},kind);popup.place(generated[kind],{6+(kind%2)*(choiceWidth+2),82+(kind/2)*22,choiceWidth,textControlHeight});}
    const std::u32string parameterNames[]{message(U"toolOptions.parameter.seed"),U"",U"",U"",message(U"toolOptions.parameter.direction"),U"",U"",U"",message(U"toolOptions.amount")};
    for(int field=0;field<9;++field){auto label=new PixelButton(font_,skin_,parameterNames[field],[]{});label->labelOnly=true;numberLabels[field]=label;auto entry=new PixelEntry(font_,skin_);numbers[field]=entry;entry->numeric=true;entry->deferredNumeric=true;entry->numericMinimum=0;entry->numericMaximum=9999;
     auto commit=[&,field,entry]{const int kind=procedural::kind(currentTools().pencilImageBrushId);if(kind<0)return;try{std::size_t used=0;const double parsed=std::stod(entry->text(),&used);if(used==entry->text().size()&&std::isfinite(parsed)){const int value=int(std::floor(std::clamp(parsed,-100000.,100000.)+.5));auto& pattern=currentTools().fillPattern;if(field<5){auto setting=pattern.proceduralSettings[kind];*procedural::fields(setting)[field]=value;pattern.proceduralSettings[kind]=procedural::normalize(kind,setting);pattern.brushes={makeProceduralFillBrush(kind,pattern.proceduralSettings[kind])};}else if(field==5)pattern.threshold=std::clamp(value,0,255);else if(field==6)pattern.blackPoint=std::clamp(value,0,255);else if(field==7)pattern.whitePoint=std::clamp(value,0,255);else pattern.proceduralAntialiasStrength=std::clamp(value,1,100);saveBrushPreferences();refresh();}}catch(const std::exception&){}if(syncProcedural)syncProcedural();};
     entry->deferredCommit=commit;entry->Change.connect(commit);entry->blur=commit;entry->accept=[&,commit]{commit();popup.requestFocus();};
     popup.place(label,{rightX,26+field*24,labelWidth,textControlHeight});popup.place(entry,{entryX,26+field*24,84,textControlHeight});
    }
    ui::TooltipManager proceduralTips;
    std::array<PixelButton*,3> presets{};
    static constexpr int presetValues[4][3][3]={{{1,42,30},{2,50,50},{6,60,75}},{{12,4,25},{18,3,45},{38,2,80}},{{7,25,35},{12,38,70},{25,62,95}},{{5,18,12},{9,35,28},{17,72,58}}};
    const char32_t* presetNames[4][3]={{U"toolOptions.preset.fine",U"toolOptions.preset.standard",U"toolOptions.preset.coarse"},{U"toolOptions.preset.soft",U"toolOptions.preset.standard",U"toolOptions.preset.surging"},{U"toolOptions.preset.cells",U"toolOptions.preset.standard",U"toolOptions.preset.rocks"},{U"toolOptions.preset.fineFibers",U"toolOptions.preset.standard",U"toolOptions.preset.woodGrain"}};
    for(int n=0;n<3;++n){presets[n]=new PixelButton(font_,skin_,U"",[&,n]{const int kind=procedural::kind(currentTools().pencilImageBrushId);if(kind<0)return;auto& setting=currentTools().fillPattern.proceduralSettings[kind];setting.scale=presetValues[kind][n][0];setting.detail=presetValues[kind][n][1];setting.variation=presetValues[kind][n][2];installGenerated(kind);});popup.place(presets[n],{6,188+n*22,leftWidth,textControlHeight});}
    auto randomSeed=new PixelButton(font_,skin_,U"",[&]{const int kind=procedural::kind(currentTools().pencilImageBrushId);if(kind<0)return;static thread_local std::mt19937 random(std::random_device{}());currentTools().fillPattern.proceduralSettings[kind].seed=std::uniform_int_distribution<int>(0,9999)(random);installGenerated(kind);});randomSeed->iconSkin=&toolIcons_;randomSeed->icon="refresh";popup.place(randomSeed,{6,258,15,15});proceduralTips.addTooltipFor(randomSeed,utf8Text(message(U"toolOptions.randomizeSeed")));
    PixelButton* outputMode=nullptr;PixelButton* inverse=nullptr;PixelButton* antialias=nullptr;
    outputMode=new PixelButton(font_,skin_,message(U"toolOptions.textureDither"),[&]{currentTools().fillPattern.thresholdMode=!currentTools().fillPattern.thresholdMode;saveBrushPreferences();refresh();syncProcedural();});popup.place(outputMode,{rightX,252,labelWidth+90,textControlHeight});proceduralTips.addTooltipFor(outputMode,utf8Text(message(U"toolOptions.textureDitherHint")));
    inverse=new PixelButton(font_,skin_,U"反相",[&]{currentTools().fillPattern.invert=!currentTools().fillPattern.invert;saveBrushPreferences();refresh();syncProcedural();});popup.place(inverse,{226,252,64,textControlHeight});
    antialias=new PixelButton(font_,skin_,message(U"toolOptions.textureAntialiasing"),[&]{currentTools().fillPattern.proceduralAntialias=!currentTools().fillPattern.proceduralAntialias;saveBrushPreferences();refresh();syncProcedural();});popup.place(antialias,{rightX,276,labelWidth+90,textControlHeight});
    syncProcedural=[&]{const int kind=procedural::kind(currentTools().pencilImageBrushId);for(int n=0;n<4;++n){generated[n]->update(currentTools().fillPattern.proceduralSettings[n]);generated[n]->active=n==kind;choices[n]->active=kind<0&&currentTools().fillPattern.brushes.empty()&&int(currentTools().fillPattern.texture)==n;generated[n]->invalidate();choices[n]->invalidate();}for(int field=0;field<9;++field){const bool exposed=kind>=0&&(field<4||(field==4&&kind==3)||(field==8&&currentTools().fillPattern.proceduralAntialias));numbers[field]->setVisible(exposed);numberLabels[field]->setVisible(exposed);if(kind<0)continue;auto settings=currentTools().fillPattern.proceduralSettings[kind];auto& pattern=currentTools().fillPattern;const int value=field<5?*procedural::fields(settings)[field]:field==5?pattern.threshold:field==6?pattern.blackPoint:field==7?pattern.whitePoint:pattern.proceduralAntialiasStrength;numbers[field]->numericMinimum=field<5?procedural::minimum(kind,field):field==8?1:0;numbers[field]->numericMaximum=field<5?procedural::maximum(kind,field):field==8?100:255;if(!numbers[field]->hasFocus())numbers[field]->setText(std::to_string(value));}for(int n=0;n<3;++n){presets[n]->setVisible(kind>=0);if(kind>=0)presets[n]->caption=message(presetNames[kind][n]);}randomSeed->setVisible(kind>=0);if(kind>=0){for(int n=0;n<3;++n)numberLabels[n+1]->caption=message(labelKeys[kind][n]);}for(auto control:{outputMode,antialias})control->setVisible(kind>=0);inverse->setVisible(false);outputMode->active=!currentTools().fillPattern.thresholdMode;inverse->active=currentTools().fillPattern.invert;antialias->active=currentTools().fillPattern.proceduralAntialias;popup.invalidate();};syncProcedural();

    ui::Timer timer(50,&popup);if(verify){timer.Tick.connect([&]{
      timer.stop();if(range->parent()!=&popup || fillTextureScale_->isVisible())throw std::runtime_error("Texture scale must stay inside popup");
      // Expected FNV coverage digests from actual legacy brushTextureContains.
      static constexpr std::uint32_t expected[4][3]={{3699744158u,3699744158u,3699744158u},{64545547u,1383376079u,3699744158u},{445054992u,2115875020u,3699744158u},{3681076292u,2868268589u,3699744158u}};
      for(int texture=0;texture<4;++texture){
       PatternBrush stamp;stamp.width=stamp.height=1;stamp.coverage={255};stamp.colors={0xffabcdef};currentTools().pencilImageBrush=stamp;currentTools().pencilImageBrushId="test-owned-stamp";currentTools().temporaryBrushActive=true;currentTools().fillPattern.brushes={stamp};currentTools().fillLibrarySelection.ids={"test-owned-stamp"};currentTools().fillLibrarySelection.active="test-owned-stamp";currentTools().fillImageName=U"fixture";
       choices[texture]->Click();
       if(currentTools().pencilImageBrush||!currentTools().pencilImageBrushId.empty()||currentTools().temporaryBrushActive||!currentTools().fillPattern.brushes.empty()||!currentTools().fillLibrarySelection.ids.empty()||!currentTools().fillImageName.empty())throw std::runtime_error("Static texture retained selected image brush");
       for(int i=0;i<4;++i)if(choices[i]->active!=(i==texture))throw std::runtime_error("Static texture active choice differs");
       if(range->isVisible()!=(texture!=0))throw std::runtime_error("Static texture scale visibility differs");
       int scaleIndex=0;for(int scale:{1,3,16}){
        range->value=scale;range->changed(scale);if(currentTools().fillPattern.textureScale!=scale)throw std::runtime_error("Texture scale route");
        Document sample(16,16);sample.previewSelection(SelectionMask{1,2,13,11,{}});const auto before=sample.pixels();
        if(!sample.fillPatternPixels({2,3},0xff123456,currentTools().fillPattern,{}))throw std::runtime_error("Static texture produced no fill");
        const auto output=sample.pixels();std::uint32_t digest=2166136261u;for(auto pixel:output){if(pixel&&pixel!=0xff123456)throw std::runtime_error("Static texture retained image color");digest=(digest^std::uint32_t(pixel!=0))*16777619u;}
        if(digest!=expected[texture][scaleIndex++])throw std::runtime_error("Static texture differs from actual legacy oracle");
        if(sample.historyPosition()!=1)throw std::runtime_error("Texture fill must create one edit");sample.undo();if(sample.pixels()!=before)throw std::runtime_error("Texture Undo");sample.redo();if(sample.pixels()!=output)throw std::runtime_error("Texture Redo");
       }
      }
      for(int kind=0;kind<4;++kind){generated[kind]->Click();if(procedural::kind(currentTools().pencilImageBrushId)!=kind||currentTools().pencilImageBrush||currentTools().fillPattern.brushes.size()!=1||currentTools().fillPattern.brushes[0].proceduralKind!=kind)throw std::runtime_error("Procedural texture selection route");
       const int presetSeed=currentTools().fillPattern.proceduralSettings[kind].seed,presetAngle=currentTools().fillPattern.proceduralSettings[kind].angle;
       for(int n=0;n<3;++n){presets[n]->Click();const auto& setting=currentTools().fillPattern.proceduralSettings[kind];if(setting.scale!=presetValues[kind][n][0]||setting.detail!=presetValues[kind][n][1]||setting.variation!=presetValues[kind][n][2]||setting.seed!=presetSeed||setting.angle!=presetAngle)throw std::runtime_error("Procedural preset must preserve seed/direction");}
       randomSeed->Click();if(currentTools().fillPattern.proceduralSettings[kind].seed<0||currentTools().fillPattern.proceduralSettings[kind].seed>9999)throw std::runtime_error("Procedural random seed range");currentTools().fillPattern.proceduralSettings[kind].seed=presetSeed;installGenerated(kind);
       const auto original=currentTools().fillPattern.proceduralSettings[kind];numbers[0]->setText(std::to_string(original.seed+1));numbers[0]->Change();if(currentTools().fillPattern.proceduralSettings[kind].seed!=original.seed+1)throw std::runtime_error("Procedural seed entry");
       numbers[1]->setText("99999");numbers[1]->Change();if(currentTools().fillPattern.proceduralSettings[kind].scale!=procedural::maximum(kind,1))throw std::runtime_error("Procedural scale clamp");
       const auto previousMode=currentTools().fillPattern.thresholdMode;outputMode->Click();if(currentTools().fillPattern.thresholdMode==previousMode)throw std::runtime_error("Procedural output toggle");inverse->Click();antialias->Click();
       std::stringstream stored;writeProceduralFillSettings(stored,currentTools().fillPattern);PatternFillOptions restored;readProceduralFillSettings(stored,restored);if(restored.proceduralSettings[kind].seed!=original.seed+1||restored.proceduralSettings[kind].scale!=procedural::maximum(kind,1)||restored.proceduralAntialias!=currentTools().fillPattern.proceduralAntialias||restored.thresholdMode!=currentTools().fillPattern.thresholdMode)throw std::runtime_error("Procedural settings persistence codec");
       Document filled(70,4);auto pattern=currentTools().fillPattern;pattern.mode=PatternMode::Default;pattern.thresholdMode=false;pattern.proceduralAntialias=true;pattern.proceduralAntialiasStrength=100;if(!filled.fillPatternPixels({0,0},0x80123456,pattern,{}))throw std::runtime_error("Procedural actual fill empty");const auto output=filled.pixels();filled.undo();if(filled.pixels()!=std::vector<Pixel>(280))throw std::runtime_error("Procedural fill Undo");filled.redo();if(filled.pixels()!=output)throw std::runtime_error("Procedural fill Redo");
      }
      // Actual preference batch and production reload in a test-owned directory.
      {const auto originalDirectory=workspacePresetTestDirectory_;const auto originalView=currentView();const auto originalValues=runtimePreferences_.values;const auto folder=assets_.parent_path()/"procedural-fill-test-owned"/std::to_string(GetTickCount64());std::filesystem::create_directories(folder);std::ofstream(folder/"test-owned.marker")<<"procedural fill";workspacePresetTestDirectory_=folder;
       installGenerated(3);const auto expected=currentTools().fillPattern.proceduralSettings[3];saveBrushPreferences();waitBrushWrites(this);currentTools().fillPattern=PatternFillOptions{};currentTools().pencilImageBrushId.clear();loadSessionToolPreferences(false);
       if(currentTools().pencilImageBrushId!="procedural:fibers"||currentTools().pencilImageBrush||currentTools().fillPattern.brushes.size()!=1||currentTools().fillPattern.brushes[0].proceduralKind!=3||currentTools().fillPattern.proceduralSettings[3].seed!=expected.seed||currentTools().fillPattern.proceduralSettings[3].scale!=expected.scale)throw std::runtime_error("Procedural real preference reload lost generated source");
       workspacePresetTestDirectory_=originalDirectory;currentView()=originalView;runtimePreferences_.values=originalValues;syncProcedural();
      }
      manager()->invalidate();manager()->flushRedraw();manager()->dispatchMessages();manager()->flipAllDisplays();writeSmokeFrame(popup.display()->nativeSurface().get(),assets_.parent_path()/"procedural-fill-window.bmp");
      // Static selection must also retire a generated source.
      choices[0]->Click();if(procedural::kind(currentTools().pencilImageBrushId)>=0||!currentTools().fillPattern.brushes.empty())throw std::runtime_error("Static choice retained procedural source");
      popup.closeWindow(nullptr);
    });timer.start();}

    popup.openWindowInForeground();requestFocus();

  }

void Editor::createGradientOptions(){

    auto control=[&](const char32_t* name,int width,std::function<void()> action){auto b=button(name,[this,action]{action();gradientChanged();});gradientControls_.push_back({b,width});return b;};

    gradientType_=control(U"线性",47,[this]{currentTools().gradientRadial=false;gradientSpec_.geometry.reset();gradientGeometry_={};});gradientType_->caption.clear();gradientType_->iconSkin=&toolIcons_;gradientType_->icon="gradient-linear";gradientType_->iconGroupCount=2;

    gradientRadialButton_=button(U"",[this]{currentTools().gradientRadial=true;gradientSpec_.geometry.reset();gradientGeometry_={};gradientChanged();});gradientRadialButton_->iconSkin=&toolIcons_;gradientRadialButton_->icon="gradient-radial";gradientRadialButton_->iconGroupCount=2;gradientRadialButton_->iconGroupIndex=1;

    auto toleranceLabel=control(U"容差",28,[]{});toleranceLabel->labelOnly=true;toleranceLabel->setId("gradient-tolerance-label");

    gradientTolerance_=new PixelEntry(font_,skin_);gradientTolerance_->numeric=true;gradientTolerance_->deferredNumeric=true;gradientTolerance_->numericExpressionFilter=true;gradientTolerance_->numericSteppers=true;gradientTolerance_->numericMinimum=0;gradientTolerance_->numericMaximum=255;gradientTolerance_->numericValue=[this]{return double(currentTools().gradientOptions.tolerance);};gradientTolerance_->numericMounted=[this]{return currentTools().gradientTool;};gradientTolerance_->setId("gradient-tolerance");addChild(gradientTolerance_);gradientControls_.push_back({gradientTolerance_,32});
    auto tolerance=[this]{try{std::size_t used=0;const auto n=std::stod(gradientTolerance_->text(),&used);if(used!=gradientTolerance_->text().size()||!std::isfinite(n))return;currentTools().gradientOptions.tolerance=gradientRound(std::clamp(n,0.,255.));gradientChanged();}catch(...){} };
    gradientTolerance_->deferredCommit=tolerance;gradientTolerance_->Change.connect(tolerance);gradientTolerance_->blur=tolerance;gradientTolerance_->accept=[this,tolerance]{tolerance();closeParameterRange();requestFocus();};gradientTolerance_->cancel=[this]{closeParameterRange();};gradientTolerance_->focus=[this]{openParameterRange(gradientTolerance_,0,255);};gradientTolerance_->hover=[this]{status_=preferenceMessage(*this,U"toolOptions.gradientTolerance");invalidateRect(statusBounds());};
    toleranceLabel->pointerPress=[this](const ui::MouseMessage& event){if(event.left()){gradientTolerance_->requestFocus();openParameterRange(gradientTolerance_,0,255);}};


    gradientContiguous_=control(U"连续",45,[this]{currentTools().gradientOptions.contiguous=!currentTools().gradientOptions.contiguous;});gradientContiguous_->iconSkin=&toolIcons_;gradientContiguous_->bareIconWithCaption=true;

    gradientReference_=control(U"",15,[this]{showFillSettings(gradientReference_,true);});gradientReference_->icon="properties";gradientReference_->iconSkin=&toolIcons_;

    gradientConnectivity_=control(U"4 方连接",57,[this]{currentTools().fillOptions.connectivity=currentTools().wandOptions.connectivity=currentTools().gradientOptions.connectivity=currentTools().gradientOptions.connectivity==4?8:4;});

    gradientDither_=control(U"无抖动",92,[this]{PixelMenu menu(skin_);const char32_t* names[]{U"无抖动",U"Bayer 2×2",U"Bayer 4×4",U"Bayer 8×8",U"棋盘",U"对角线",U"反向对角线",U"水平线",U"垂直线"};for(int i=0;i<9;++i){auto item=new PixelMenuItem(font_,skin_,names[i]);item->checked=[this,i]{return currentTools().gradientDither==i;};item->Click.connect([this,i]{currentTools().gradientDither=i;gradientChanged();});menu.addChild(item);}menu.showPopup(gfx::Point(gradientDither_->bounds().x,gradientDither_->bounds().y2()),display());});gradientDither_->iconSkin=&toolIcons_;gradientDither_->icon="dither";gradientDither_->iconWithCaption=true;

    gradientFreeformButton_=control(U"自由色标",65,[this]{showGradientStopsMenu();});gradientFreeformButton_->iconSkin=&toolIcons_;gradientFreeformButton_->bareIconWithCaption=false;

    gradientMode_=control(U"即时应用",65,[this]{currentTools().gradientConfirm=!currentTools().gradientConfirm;});
    for(auto [widget,key]:std::initializer_list<std::pair<PixelButton*,const char32_t*>>{{gradientType_,U"toolOptions.gradientLinear"},{gradientRadialButton_,U"toolOptions.gradientRadial"},{gradientContiguous_,U"toolOptions.contiguousGradient"},{gradientReference_,U"toolOptions.fillSettings"},{gradientFreeformButton_,U"toolOptions.gradientFreeform"}})widget->hover=[this,key]{status_=preferenceMessage(*this,key);invalidateRect(statusBounds());};

    control(U"应用",40,[this]{applyGradientGesture();});control(U"取消",40,[this]{cancelGradientGesture();});

    control(U"色标",40,[this]{PixelMenu menu(skin_);for(int i=0;i<int(currentTools().gradientStops.size());++i){auto item=new PixelMenuItem(font_,skin_,unicodeText(std::to_string(gradientRound(currentTools().gradientStops[i].position*100)))+U"% "+unicodeText(paletteHex(currentTools().gradientStops[i].color)));item->checked=[this,i]{return gradientStop_==i;};item->Click.connect([this,i]{gradientStop_=i;layoutToolOptions();invalidate();});menu.addChild(item);}auto anchor=gradientControls_[11].first->bounds();menu.showPopup(gfx::Point(anchor.x,anchor.y2()),display());});

    gradientStopPosition_=new PixelEntry(font_,skin_);gradientStopPosition_->numeric=true;gradientStopPosition_->suffix=U"%";addChild(gradientStopPosition_);gradientControls_.push_back({gradientStopPosition_,48});auto position=[this]{if(currentTools().gradientStops.empty())return;try{std::size_t used=0;const auto n=std::stod(gradientStopPosition_->text(),&used);if(used!=gradientStopPosition_->text().size() || !std::isfinite(n))return;auto& stops=currentTools().gradientStops;moveGradientStop(stops,gradientStop_,n/100,stops[gradientStop_].position);gradientChanged();}catch(...){} };gradientStopPosition_->Change.connect(position);gradientStopPosition_->blur=position;gradientStopPosition_->accept=[this,position]{position();requestFocus();};

    gradientStopColor_=new PixelEntry(font_,skin_);addChild(gradientStopColor_);gradientControls_.push_back({gradientStopColor_,80});auto color=[this]{if(currentTools().gradientStops.empty())return;Pixel next;if(parsePaletteHex(gradientStopColor_->text(),next)){currentTools().gradientStops[gradientStop_].color=next;gradientChanged();}};gradientStopColor_->Change.connect(color);gradientStopColor_->blur=color;gradientStopColor_->accept=[this,color]{color();requestFocus();};

    control(U"添加",40,[this]{if(addGradientStopInLargestGap(currentTools().gradientStops,gradientStop_))gradientChanged();});control(U"删除",40,[this]{removeGradientStop(currentTools().gradientStops,gradientStop_);});

    control(U"反转",40,[this]{reverseGradientStops(currentTools().gradientStops,gradientStop_);});

    control(U"重置",40,[this]{resetGradientStops(currentTools().gradientStops,gradientStop_,ink_,currentDocument().palette().secondary);});auto track=new GradientStopsTrack(toolIcons_);track->stops=&currentTools().gradientStops;track->selected=&gradientStop_;track->changed=[this]{gradientChanged();};addChild(track);gradientControls_.push_back({track,180});

  }

void Editor::connectLegacyPropertyRanges(){

    auto bind=[this](PixelEntry* entry,int minimum,int maximum){entry->focus=[this,entry,minimum,maximum]{showPropertyRange(entry,minimum,maximum);};};

    // Selection brush angle uses the shared numeric range lifecycle above.

  }

void Editor::createShapeOptions(){drawingAnchorButton_=button(U"",[this]{currentView().drawFromCanvasCenter=!currentView().drawFromCanvasCenter;saveBrushPreferences();refresh();});drawingAnchorButton_->icon="draw-with-anchor";drawingAnchorButton_->iconSkin=&toolIcons_;drawingAnchorButton_->hover=[this]{status_=U"从绘图锚点绘制";invalidateRect(statusBounds());};drawingAnchorPresetButton_=button(U"",[this]{showDrawingAnchorPopup();});drawingAnchorPresetButton_->icon="anchor-preset-center";drawingAnchorPresetButton_->iconSkin=&toolIcons_;curveAnchorInput_=new PixelEntry(font_,skin_);addChild(curveAnchorInput_);curveAnchorInput_->numeric=true;curveAnchorInput_->deferredNumeric=true;curveAnchorInput_->suffix=U"";curveAnchorInput_->setVisible(false);
    curveAnchorInput_->numericMounted=[this]{return currentTools().shapeTool&&currentTools().shapeKind==ShapeKind::Curve;};curveAnchorInput_->numericMinimum=1;curveAnchorInput_->numericMaximum=8;curveAnchorInput_->numericValue=[this]{return double(currentTools().curveAnchorCount);};
    auto commitCurveCount=[this]{try{std::size_t used=0;const auto value=std::stod(curveAnchorInput_->text(),&used);if(used!=curveAnchorInput_->text().size()||!std::isfinite(value))return;currentTools().curveAnchorCount=int(std::floor(std::clamp(value,1.,8.)+.5));saveBrushPreferences();}catch(...){}layoutToolOptions();};
    curveAnchorInput_->deferredCommit=commitCurveCount;curveAnchorInput_->Change.connect(commitCurveCount);curveAnchorInput_->blur=commitCurveCount;curveAnchorInput_->accept=[this,commitCurveCount]{commitCurveCount();closeParameterRange();requestFocus();};curveAnchorInput_->cancel=[this]{closeParameterRange();};curveAnchorInput_->focus=[this]{openParameterRange(curveAnchorInput_,1,8);};curveAnchorInput_->hover=[this]{status_=preferenceMessage(*this,U"toolOptions.curveAnchorCountHint");invalidateRect(statusBounds());};
    auto option=[&](const char32_t* text,int width,std::function<void()> action){auto b=button(text,[this,action]{action();saveBrushPreferences();layoutToolOptions();invalidate();});shapeControls_.push_back({b,width});return b;};shapeModeButton_=option(U"矩形填充",76,[this]{showToolGroup((currentTools().shapeKind==ShapeKind::Line||currentTools().shapeKind==ShapeKind::Curve)?5:4);});shapeModeButton_->iconSkin=&toolIcons_;shapeModeButton_->iconWithCaption=true;shapeRoundedButton_=option(U"圆角",45,[this]{currentTools().shapeRounded=!currentTools().shapeRounded;});shapeRatioButton_=option(U"固定比例",65,[this]{currentTools().shapeRatio=!currentTools().shapeRatio;if(currentTools().shapeRatio)currentTools().shapeRatioWidth=currentTools().shapeRatioHeight=1;});for(auto b:{shapeRoundedButton_,shapeRatioButton_}){b->iconSkin=&toolIcons_;b->bareIconWithCaption=true;}

    auto number=[&](int field,const char32_t* suffix,int width){
      auto input=new PixelEntry(font_,skin_);input->numeric=true;input->deferredNumeric=true;input->numericExpressionFilter=true;input->numericSteppers=true;input->numericMinimum=field==0?0:.1;input->numericMaximum=field==0?256:100;input->numericStep=field==0?1:.1;input->suffix=suffix;addChild(input);shapeControls_.push_back({input,width});
      input->numericMounted=[this,field]{const auto kind=currentTools().shapeKind;const bool rect=kind==ShapeKind::Rectangle||kind==ShapeKind::RectangleOutline,ellipse=kind==ShapeKind::Ellipse||kind==ShapeKind::EllipseOutline;return currentTools().shapeTool&&(field==0?rect&&currentTools().shapeRounded:(rect||ellipse)&&currentTools().shapeRatio);};
      input->numericValue=[this,field]{return field==0?double(currentTools().shapeRadius):field==1?currentTools().shapeRatioWidth:currentTools().shapeRatioHeight;};
      auto commit=[this,input,field]{try{std::size_t used=0;const auto value=std::stod(input->text(),&used);if(used!=input->text().size()||!std::isfinite(value))return;const auto normalized=field==0?std::floor(std::clamp(value,0.,256.)+.5):std::floor(std::clamp(value,.1,100.)*10+.5)/10;if(normalized!=input->numericValue()){if(field==0)currentTools().shapeRadius=int(normalized);else (field==1?currentTools().shapeRatioWidth:currentTools().shapeRatioHeight)=normalized;saveBrushPreferences();}layoutToolOptions();invalidate();}catch(...){} };
      input->deferredCommit=commit;input->Change.connect(commit);input->blur=commit;input->accept=[this]{requestFocus();};input->cancel=[this]{requestFocus();};input->hover=[this,field]{status_=preferenceMessage(*this,field==0?U"toolOptions.cornerRadius":field==1?U"toolOptions.shapeWidthRatio":U"toolOptions.shapeHeightRatio");invalidateRect(statusBounds());};return input;
    };shapeRadiusInput_=number(0,U"px",48);shapeRatioWidthInput_=number(1,U"",38);shapeRatioHeightInput_=number(2,U"",38);
    auto swap=option(U"",19,[this]{std::swap(currentTools().shapeRatioWidth,currentTools().shapeRatioHeight);});swap->iconSkin=&toolIcons_;swap->icon="swap";swap->hover=[this]{status_=preferenceMessage(*this,U"toolOptions.swapRatio");invalidateRect(statusBounds());};
    auto label=[&](const char* id){auto b=button(U"",[]{});b->setId(id);b->labelOnly=true;b->setEnabled(false);shapeControls_.push_back({b,0});return b;};label("shape-outline-width-label");label("shape-ratio-separator")->caption=U":";


    auto curveLabel=button(U"",[]{});curveLabel->setId("curve-anchor-label");curveLabel->labelOnly=true;curveLabel->setEnabled(false);shapeControls_.push_back({curveLabel,0});
  }

void Editor::migratePropertyDropdowns() {

    auto* imageModeDropdown=new DialogBackground<PixelDropdown>(font_,skin_);configureDialogBackground(imageModeDropdown);imagePaintModeDropdown_=imageModeDropdown;addChild(imagePaintModeDropdown_);imagePaintModeDropdown_->setOptions({U"油漆笔刷",U"图案与来源对齐",U"图案与目标对齐"});imagePaintModeDropdown_->prepareOptions=[this]{imagePaintModeDropdown_->setOptions({preferenceMessage(*this,U"toolOptions.brushMode.paint"),preferenceMessage(*this,U"toolOptions.brushMode.patternSource"),preferenceMessage(*this,U"toolOptions.brushMode.patternTarget")});imagePaintModeDropdown_->setSelectedIndex(int(currentTools().brushProfiles[currentTools().eraser?1:0].imagePaintMode));};imagePaintModeDropdown_->changed=[this](int mode){if(mode<0||mode>2||currentDocument().active())return;currentTools().brushProfiles[currentTools().eraser?1:0].imagePaintMode=PatternPaintMode(mode);saveBrushPreferences();refresh();};propertyDropdowns_.push_back(imagePaintModeDropdown_);toolControls_.push_back({imagePaintModeDropdown_,0});

    auto convert=[this](PixelButton*& old,std::vector<std::u32string> names,std::function<int()> current,std::function<void(int)> choose) {

      auto next=new DialogBackground<PixelDropdown>(font_,skin_);configureDialogBackground(next);addChild(next);

      next->setOptions(std::move(names));next->setSelectedIndex(current());

      next->prepareOptions=[next,current]{next->setSelectedIndex(current());};propertyDropdowns_.push_back(next);

      next->changed=[this,choose](int index){choose(index);saveBrushPreferences();refresh();};

      auto replace=[&](auto& controls){for(auto& c:controls)if(c.first==old){c.first=next;c.second=std::max(c.second,font_.measure(next->caption)+25);}};

      replace(toolControls_);replace(selectionControls_);replace(fillControls_);replace(gradientControls_);replace(shapeControls_);

      auto previous=old;old=next;removeChild(previous);delete previous;

    };

    convert(selectionAlgorithmButton_,{U"\u5feb\u901f\u65cb\u8f6c",U"RotSprite"},[this]{return currentTools().selectionRotSprite;},[this](int i){currentTools().selectionRotSprite=i!=0;if(auto target=currentDocument().floatingTransform())currentDocument().transformFloatingPaste(*target,currentTools().selectionRotSprite);});

    static_cast<PixelDropdown*>(selectionAlgorithmButton_)->prepareOptions=[this]{auto dropdown=static_cast<PixelDropdown*>(selectionAlgorithmButton_);dropdown->setOptions({preferenceMessage(*this,U"toolOptions.selectionRotationAlgorithm.fast"),preferenceMessage(*this,U"toolOptions.selectionRotationAlgorithm.rotsprite")});dropdown->setSelectedIndex(currentTools().selectionRotSprite?1:0);dropdown->markSelectedOption=true;dropdown->optionTooltips={utf8Text(preferenceMessage(*this,U"toolOptions.selectionRotationAlgorithm.fast")),utf8Text(preferenceMessage(*this,U"toolOptions.selectionRotationAlgorithm.rotsprite"))};};
    convert(gradientDither_,{U"\u65e0\u6296\u52a8",U"Bayer 2\u00d72",U"Bayer 4\u00d74",U"Bayer 8\u00d78",U"\u68cb\u76d8",U"\u5bf9\u89d2\u7ebf",U"\u53cd\u5411\u5bf9\u89d2\u7ebf",U"\u6c34\u5e73\u7ebf",U"\u5782\u76f4\u7ebf"},[this]{return currentTools().gradientDither;},[this](int i){currentTools().gradientDither=i;gradientChanged();});
    auto ditherPreviews=std::make_shared<DropdownPixelPreviews>();ditherPreviews->width=104;ditherPreviews->height=16;ditherPreviews->separators={1};
    for(int n=0;n<9;++n){GradientSpec spec;spec.start={0,0};spec.end={103,0};spec.first=0xff000000;spec.last=0xffffffff;spec.dither=n;GradientSampler sample(spec);std::vector<Pixel> pixels(104*16);for(int y=0;y<16;++y)for(int x=0;x<104;++x)pixels[y*104+x]=sample.sample(x,y);ditherPreviews->rows.push_back(std::move(pixels));}
    gradientDither_->setProperty(ditherPreviews);static_cast<PixelDropdown*>(gradientDither_)->notifyOnReselect=true;
    static_cast<PixelDropdown*>(gradientDither_)->prepareOptions=[this]{const char32_t* keys[]{U"toolOptions.gradientDither.none",U"toolOptions.gradientDither.bayer2",U"toolOptions.gradientDither.bayer4",U"toolOptions.gradientDither.bayer8",U"toolOptions.gradientDither.checker",U"toolOptions.gradientDither.diagonalLeft",U"toolOptions.gradientDither.diagonalRight",U"toolOptions.gradientDither.horizontal",U"toolOptions.gradientDither.vertical"};std::vector<std::u32string> names;for(auto key:keys)names.push_back(preferenceMessage(*this,key));auto dropdown=static_cast<PixelDropdown*>(gradientDither_);dropdown->setOptions(std::move(names));dropdown->setSelectedIndex(currentTools().gradientDither);};


    convert(eyedropperSourceButton_,{U"\u5408\u6210\u56fe\u50cf",U"\u5f53\u524d\u56fe\u5c42"},[this]{return eyedropperSource_==EyedropperSource::CurrentLayer;},[this](int i){setEyedropperSource(i?EyedropperSource::CurrentLayer:EyedropperSource::Composite);});
    static_cast<PixelDropdown*>(eyedropperSourceButton_)->prepareOptions=[this]{auto d=static_cast<PixelDropdown*>(eyedropperSourceButton_);d->setOptions({preferenceMessage(*this,U"toolOptions.eyedropperSourceComposite"),preferenceMessage(*this,U"toolOptions.eyedropperSourceLayer")});d->setSelectedIndex(eyedropperSource_==EyedropperSource::CurrentLayer?1:0);d->markSelectedOption=true;d->optionTooltips={utf8Text(preferenceMessage(*this,U"toolOptions.eyedropperSourceComposite")+U" — "+preferenceMessage(*this,U"toolOptions.eyedropperSourceCompositeHint")),utf8Text(preferenceMessage(*this,U"toolOptions.eyedropperSourceLayer")+U" — "+preferenceMessage(*this,U"toolOptions.eyedropperSourceLayerHint"))};};


  }

void Editor::initializePropertyEntryWidths() {
    CompactUiTextScope compact(true);
    for(const auto& item:toolControls_)if(auto entry=dynamic_cast<PixelEntry*>(item.first))entry->compactToolControl=true;
    for(const auto* list:{&selectionControls_,&fillControls_,&gradientControls_,&shapeControls_,&smoothControls_,&airbrushControls_,&liquifyControls_})for(const auto& item:*list)if(auto entry=dynamic_cast<PixelEntry*>(item.first))entry->compactToolControl=true;

    // Reserve the full supported display range once, independently of edits.

    auto reserve=[](const auto& list){for(const auto& item:list)if(auto entry=dynamic_cast<PixelEntry*>(item.first))

      if(!entry->hasFixedContentWidth())entry->setFixedContentWidth(entry->widthForValue(U"000"));};

    reserve(toolControls_);reserve(selectionControls_);reserve(fillControls_);reserve(gradientControls_);reserve(shapeControls_);

    auto fit=[](PixelEntry* entry,const char32_t* longest){if(entry)entry->setFixedContentWidth(entry->widthForValue(longest));};

    fit(brushSizeInput_,U"64");fit(brushOpacityInput_,U"100");fit(lineStepInput_,U"16");
    fit(liquifyRadiusInput_,U"64");fit(liquifyStrengthInput_,U"100");fit(liquifySmoothingInput_,U"100");
    fit(smoothAngleInput_,U"-180");fit(smoothStrengthInput_,U"100");
    if(smoothControls_.size()>1)fit(dynamic_cast<PixelEntry*>(smoothControls_[1].first),U"64");
    if(sliceName_)sliceName_->setFixedContentWidth(88);

    fit(wandToleranceInput_,U"255");fit(wandGapInput_,U"16");fit(fillToleranceInput_,U"255");fit(fillGapInput_,U"16");

    fit(selectionBrushAngleInput_,U"-180");fit(gradientTolerance_,U"255");fit(gradientStopPosition_,U"100");fit(gradientStopColor_,U"#FFFFFFFF");

    fit(shapeRadiusInput_,U"256");fit(shapeRatioWidthInput_,U"100.0");fit(shapeRatioHeightInput_,U"100.0");
    fit(curveAnchorInput_,U"8");fit(selectionCornerRadiusInput_,U"256");
    for(int i=0;i<4;++i)fit(selectionTransformFields_[i],U"-9999");
    fit(selectionTransformFields_[4],U"-180");
    if(auto controls=selectionPropertyControls(*this))fit(controls->shear,U"-89");

  }

int Editor::propertyControlWidth(ui::Widget* control,int width) const {
    CompactUiTextScope compact(true);
    if(auto entry=dynamic_cast<PixelEntry*>(control))entry->compactToolControl=true;

    const auto button=dynamic_cast<PixelButton*>(control);

    if(auto entry=dynamic_cast<PixelEntry*>(control))return entry->contentWidth();

    if(control==gradientType_)return 29;

    if(auto dropdown=dynamic_cast<PixelDropdown*>(control))return std::max(width,font_.measure(dropdown->caption)+25);

    if(button&&button->labelOnly)return font_.measure(button->caption);
    if(button&&button->isCheckbox())return 15+uiGap+font_.measure(button->caption);
    return button && !button->icon.empty() && button->caption.empty()?propertyIconWidth:width;

  }

void Editor::placePropertyControl(ui::Widget* control,int x,int width) {
    if(auto b=dynamic_cast<PixelButton*>(control))b->compactToolControl=true;
    if(auto e=dynamic_cast<PixelEntry*>(control))e->compactToolControl=true;

    const int height=15;

    const auto next=uiPhysical(gfx::Rect(x,uiLogical(bounds()).y+optionsTop()+(Layout::optionsHeight-height)/2,propertyControlWidth(control,width),height));
    // Entries also refresh text/caret viewport after content and suffix changes.
    if(control->bounds()!=next || dynamic_cast<PixelEntry*>(control) || (smoke_ && _wgetenv(L"MOONSPRITE_TOOL_LAYOUT_REFERENCE")))control->setBounds(next);

  }

bool Editor::supportsToolSymmetry()const{return legacyToolHasSymmetryControls(activeRailTool());}

void Editor::layoutSymmetryOptions(){

    const auto rc=uiLogical(bounds());const auto layout=workspaceLayout(rc);

    int left=rc.x+layout.workX;

    auto include=[&](ui::Widget* control){if(!control->hasFlags(ui::HIDDEN))left=std::max(left,control->bounds().x2()/uiScale+uiGap);};

    for(const auto& c:toolControls_)if(std::find(symmetryButtons_.begin(),symmetryButtons_.end(),c.first)==symmetryButtons_.end())include(c.first);

    include(drawingAnchorButton_);include(drawingAnchorPresetButton_);
    for(const auto* controls:{&selectionControls_,&fillControls_,&gradientControls_,&shapeControls_,&liquifyControls_,&airbrushControls_,&smoothControls_})for(const auto& c:*controls)include(c.first);

    const int right=commands_[3]->bounds().x/uiScale-uiGap;left=std::min(left,right-85);const bool show=supportsToolSymmetry();
    configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));const char32_t* symmetryLabels[]{U"toolOptions.symmetryHorizontal",U"toolOptions.symmetryVertical",U"toolOptions.symmetryDiagonalUp",U"toolOptions.symmetryDiagonalDown",U"toolOptions.symmetryRotational",U"toolOptions.symmetryMore"};for(int i=0;i<6;++i)if(layerTooltips_&&symmetryButtons_[i])layerTooltips_->addTooltipFor(symmetryButtons_[i],utf8Text(preferenceMessage(*this,symmetryLabels[i])));

    for(int i=0;i<6;++i){auto b=symmetryButtons_[i];if(!b)continue;placePropertyControl(b,left+i*14,15);b->setVisible(show && left+85<=right);b->setEnabled(pending_==Pending::None && !currentDocument().active() && !selectionDragging_ && !symmetryDragging_);if(i<5)b->active=symmetryFlag(i);}

  }

void Editor::layoutToolRail() {
 struct AdvancedVisibility{Editor& e;~AdvancedVisibility(){e.applyAdvancedVisibility();}} advancedVisibility{*this};
 if(!railVerticalScrollBar_||!railHorizontalScrollBar_)return;const auto rc=uiLogical(clientBounds());const auto geometry=Layout::rail(rc,toolRailSide_,int(toolRail_.size()));const auto viewport=toDisplay(geometry.viewport);auto active=geometry.horizontal?railHorizontalScrollBar_:railVerticalScrollBar_;auto inactive=geometry.horizontal?railVerticalScrollBar_:railHorizontalScrollBar_;inactive->setVisible(false);railScrollBar_=active;
 auto grip=toolRailGrip(*this);if(!grip){grip=new ToolRailGrip(font_,skin_,toolIcons_);addChild(grip);setProperty(std::make_shared<ToolRailGripRef>(grip));grip->viewport=[this]{return bounds();};grip->currentSide=[this]{return toolRailSide_;};grip->commit=[this](int side){try{setToolRailSide(side);}catch(const std::exception& error){try{status_=unicodeText(error.what());}catch(const std::range_error&){status_=U"系统文件操作失败，请检查工作区目录与写入权限。";}refresh();}};}
 if(layerTooltips_){configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));layerTooltips_->addTooltipFor(grip,utf8Text(preferenceMessage(*this,U"tools.moveToolbar")),ui::TOP);}
 grip->setBounds(toDisplay(geometry.grip));grip->setVisible(!homeOpen_&&documentOpen_);grip->setEnabled(documentOpen_&&pending_==Pending::None);
 const int page=geometry.page*uiScale,total=geometry.total*uiScale;railScrollPixels_=std::clamp(railScrollPixels_,0,std::max(0,total-page));
 for(std::size_t i=0;i<toolRail_.size();++i){auto b=toolRail_[i];auto box=geometry.viewport;box.w=tool_icon_size::width();box.h=tool_icon_size::height();if(geometry.horizontal)box.x+=int(i)*geometry.step;else box.y+=int(i)*geometry.step;const auto next=toDisplay(box).offset(geometry.horizontal?-railScrollPixels_:0,geometry.horizontal?0:-railScrollPixels_);if(b->bounds()!=next || (smoke_ && _wgetenv(L"MOONSPRITE_TOOL_LAYOUT_REFERENCE")))b->setBounds(next);b->paletteViewport=[viewport]{return viewport;};b->setVisible(!homeOpen_&&viewport.intersects(b->bounds()));}
 active->setDockBounds(toDisplay(geometry.bar));active->configure(total,page,railScrollPixels_);active->wheelStep=geometry.step*uiScale;active->setVisible(!homeOpen_&&geometry.overflow);active->setEnabled(pending_==Pending::None);
}

void Editor::finishToolScrollLayout() {

    const auto rc=uiLogical(bounds());const auto l=workspaceLayout(rc);

    const int left=(rc.x+l.workX)*uiScale,right=commands_[3]->bounds().x-uiGap*uiScale-(supportsToolSymmetry()?(85+uiGap)*uiScale:0);

    const gfx::Rect viewport(left,(rc.y+optionsTop())*uiScale,std::max(uiScale,right-left),Layout::optionsHeight*uiScale);

    std::vector<ui::Widget*> controls;auto add=[&](ui::Widget* w){if(w && w->parent()==this && !w->hasFlags(ui::HIDDEN) && std::find(controls.begin(),controls.end(),w)==controls.end())controls.push_back(w);};

    add(drawingAnchorButton_);add(drawingAnchorPresetButton_);add(curveAnchorInput_);
    for(auto& c:toolControls_)if(std::find(symmetryButtons_.begin(),symmetryButtons_.end(),c.first)==symmetryButtons_.end())add(c.first);

    for(const auto* list:{&selectionControls_,&fillControls_,&gradientControls_,&shapeControls_,&liquifyControls_,&airbrushControls_,&smoothControls_})for(const auto& c:*list)add(c.first);

    for(auto w:selectionModeButtons_)if(!selectionControls_.empty() && !selectionControls_[0].first->hasFlags(ui::HIDDEN))add(w);

    for(const auto& c:sliceControls_)add(c.first);
    add(gradientRadialButton_);add(eyedropperSourceButton_);
    if(auto state=rotationToolControls(*this)){add(state->label);add(state->angle);add(state->reset);for(auto preset:state->presets)add(preset);}
    if(auto state=handToolControls(*this))for(auto control:state->buttons)add(control);
    if(auto state=zoomToolControls(*this)){add(state->percentage);for(auto control:state->presets)add(control);}
    if(auto state=eyedropperToolControls(*this))add(state->label);
    if(auto state=selectionPropertyControls(*this)){add(state->shear);add(state->ratioButton);add(state->algorithmLabel);for(auto label:state->labels)add(label);}
    add(eyedropperForegroundButton_);add(eyedropperBackgroundButton_);add(eyedropperReplaceButton_);

    int end=left;for(auto w:controls)end=std::max(end,w->bounds().x2());const int total=end-left;

    toolRowScroll_=std::clamp(toolRowScroll_,0,std::max(0,total-viewport.w));

    for(auto w:controls){scrollViewports_[w]=viewport;if(toolRowScroll_!=0 || (smoke_ && _wgetenv(L"MOONSPRITE_TOOL_LAYOUT_REFERENCE"))){if(w->children().empty())w->setBounds(w->bounds().offset(-toolRowScroll_,0));else {w->setBoundsQuietly(w->bounds().offset(-toolRowScroll_,0));for(auto child:w->children())child->setBounds(child->bounds().offset(-toolRowScroll_,0));}}w->setVisible(viewport.intersects(w->bounds()));if(auto b=dynamic_cast<PixelButton*>(w))b->paletteViewport=[viewport]{return viewport;};if(auto entry=dynamic_cast<PixelEntry*>(w))entry->paletteViewport=[viewport]{return viewport;};}

    for(auto b:selectionModeButtons_)if(b)b->paletteViewport=[viewport]{return viewport;};

    int symmetryX=left;for(auto w:controls)if(!w->hasFlags(ui::HIDDEN))symmetryX=std::max(symmetryX,std::min(w->bounds().x2(),viewport.x2())+uiGap*uiScale);

    if(supportsToolSymmetry())for(int i=0;i<6;++i)if(symmetryButtons_[i]){auto b=symmetryButtons_[i];auto r=b->bounds();r.x=symmetryX+i*14*uiScale;b->setBounds(r);b->setVisible(symmetryX+85*uiScale<=commands_[3]->bounds().x-uiGap*uiScale);}

  }

void Editor::layoutToolOptions() {
    CompactUiTextScope compact(true);
    if(auto preview=modifierBrushPreview(*this);preview&&preview->rollback&&!preview->valid(currentDocument().identity(),activeRailTool())){preview->discard();const bool pressed=brushFeedback_.modifierBrushSize_&&brushFeedback_.modifierBrushSize_->pressed;brushFeedback_.modifierBrushSize_.reset();brushFeedback_.brushPreferencesPending_=false;if(pressed&&hasCapture())releaseMouse();}
    if(auto state=selectionPropertyControls(*this)){if(!currentTools().selectionTool)state->algorithmLabel->setVisible(false);const bool active=currentTools().selectionTool&&selectionPropertiesActive_&&bool(currentDocument().selection());if(!active){state->shear->setVisible(false);state->ratioButton->setVisible(false);for(auto label:state->labels)label->setVisible(false);}const auto identity=currentDocument().identity();if(state->identity!=identity){if(state->identity)state->sessions[state->identity]={state->ratio,state->revision,state->floating};const auto saved=state->sessions.find(identity);state->ratio=saved==state->sessions.end()?std::nullopt:saved->second.ratio;state->revision=saved==state->sessions.end()?currentDocument().selectionRevision():saved->second.revision;state->floating=saved!=state->sessions.end()&&saved->second.floating;state->identity=identity;for(auto it=state->sessions.begin();it!=state->sessions.end();){bool alive=it->first==identity;for(std::size_t n=0;!alive&&n<projects_.size();++n)alive=projectDocument(n).identity()==it->first;if(!alive)it=state->sessions.erase(it);else ++it;}}
      const bool floating=bool(currentDocument().floating());if(currentView().freeTransform||!currentDocument().selection()||(state->revision!=currentDocument().selectionRevision()&&!floating&&!state->floating))state->ratio.reset();state->revision=currentDocument().selectionRevision();state->floating=floating;}
    if(auto state=handToolControls(*this);state&&!currentTools().handTool)for(auto control:state->buttons)control->setVisible(false);
    if(auto state=zoomToolControls(*this);state&&!currentTools().zoomTool){state->percentage->setVisible(false);for(auto control:state->presets)control->setVisible(false);}
    if(auto state=rotationToolControls(*this);state&&!currentTools().rotateTool){state->label->setVisible(false);state->angle->setVisible(false);state->reset->setVisible(false);for(auto preset:state->presets)preset->setVisible(false);}
    if(auto state=eyedropperToolControls(*this);state&&!currentTools().eyedropperTool)state->label->setVisible(false);
    PixelEntry* basicAngle=nullptr;for(const auto& c:toolControls_)if(c.first->id()=="basic-brush-angle")basicAngle=static_cast<PixelEntry*>(c.first);

    if(!shortcutTemporaryRestore_&&currentTools().temporaryBrushCapture&&!currentTools().selectionTool){const auto capture=*currentTools().temporaryBrushCapture;currentTools().selectionKind=capture.kind;currentTools().selectionMode=capture.mode;currentTools().selectionRounded=capture.rounded;currentTools().selectionCornerRadius=capture.radius;currentTools().temporaryBrushCapture.reset();currentTools().lastBrushTool=-1;}
    const bool airbrushOpacityContext=currentTools().lastBrushTool==1||currentTools().airbrushTool;
    if(!shortcutTemporaryRestore_&&!currentTools().temporaryBrushCapture&&workspace::synchronizeBrushToolProfiles(currentTools())){if(airbrushOpacityContext&&brushOpacityInput_){closeParameterRange();brushOpacityInput_->restoreNumericDraft();}if(!currentTools().pencilImageBrushId.empty()&&!currentTools().pencilImageBrush&&procedural::kind(currentTools().pencilImageBrushId)<0){resolvePencilImageBrush();if(currentTools().pencilImageBrush)currentTools().fillPattern.brushes={*currentTools().pencilImageBrush};}saveBrushPreferences();}
    refreshBrushDitherWindow(*this);
    refreshBrushShapeWindow(*this);
    if(dynamicsPopup_&&dynamicsPopup_->isVisible())syncDynamicsOptions();
    InteractionScope optionsScope(13,"tool-options-layout");
    // Entry::setText always rebuilds shaped character boxes, even for the
    // identical value. Resizing only changes placement; keep the existing
    // boxes/caret until the displayed model value actually changes.
    const bool textReference=smoke_ && _wgetenv(L"MOONSPRITE_TOOL_TEXT_REFERENCE");
    auto syncText=[&](PixelEntry* entry,const std::string& value){if(textReference || entry->text()!=value)entry->setText(value);};
    if(basicAngle){if(!basicAngle->hasFocus())syncText(basicAngle,std::to_string(int(currentTools().pencilImageBrushAngle)));basicAngle->setEnabled(documentOpen_&&!homeOpen_&&pending_==Pending::None&&!currentDocument().active());}
    if(brushSizeInput_){brushSizeInput_->numericSteppers=(currentTools().selectionTool&&currentTools().selectionKind==5&&!selectionPropertiesActive_)||(currentTools().shapeTool&&(currentTools().shapeKind==ShapeKind::RectangleOutline||currentTools().shapeKind==ShapeKind::EllipseOutline));brushSizeInput_->numericExpressionFilter=brushSizeInput_->numericSteppers;brushSizeInput_->setFixedContentWidth(brushSizeInput_->widthForValue(U"64"));}
    if(perfectPixelsButton_){perfectPixelsButton_->caption=preferenceMessage(*this,U"toolOptions.perfectPixels");toolControls_[8].second=11+uiGap+font_.measure(perfectPixelsButton_->caption);}
    if(toolControls_.size()>4){auto label=static_cast<PixelButton*>(toolControls_[4].first);label->caption=preferenceMessage(*this,U"layers.opacity");toolControls_[4].second=font_.measure(label->caption);}
    int patternModeWidth=0;
    if(imagePaintModeDropdown_&&currentTools().pencilImageBrush){
      imagePaintModeDropdown_->prepareOptions();
      CompactUiTextScope compact(true);
      for(const auto* key:{U"toolOptions.brushMode.paint",U"toolOptions.brushMode.patternSource",U"toolOptions.brushMode.patternTarget"})
        patternModeWidth=std::max(patternModeWidth,font_.measure(preferenceMessage(*this,key))+25);
      for(auto& control:toolControls_)if(control.first==imagePaintModeDropdown_){control.second=patternModeWidth;break;}
    }
    if(imagePaintModeDropdown_&&!(currentTools().pencilImageBrush&&currentTools().pencilImageBrush->intrinsicSize&&(ordinaryBrushTool()||(currentTools().shapeTool&&(currentTools().shapeKind==ShapeKind::Line||currentTools().shapeKind==ShapeKind::Curve)))))imagePaintModeDropdown_->setVisible(false);
    // Eligible shape/selection branches place these same controls below.
    // Hiding first frees focus/capture and invalidates the occupied area.
    if(drawingAnchorButton_ && (!drawingAnchorEligible() || (smoke_ && _wgetenv(L"MOONSPRITE_ANCHOR_VISIBILITY_REFERENCE")))){drawingAnchorButton_->setVisible(false);drawingAnchorPresetButton_->setVisible(false);}

    ++brushFeedback_.toolOptionsLayouts_;


    struct Finish {Editor& editor;~Finish(){editor.syncToolRailMemory();editor.layoutMoveOptions();editor.layoutSliceOptions();editor.finishToolScrollLayout();editor.applyAdvancedVisibility();editor.syncParameterRange();}} finish{*this};

    if(!currentDocument().selection()&&!currentDocument().floating())selectionPropertiesActive_=false;

    if(toolControls_.empty()) return;

    for(auto dropdown:propertyDropdowns_)if(dropdown->prepareOptions)dropdown->prepareOptions();

    for(int i=0;i<5;++i)if(symmetryButtons_[i])symmetryButtons_[i]->active=symmetryFlag(i);

    if(brushRange_ && (currentTools().handTool || pending_!=Pending::None)) brushRange_->setVisible(false);

    const auto rc=uiLogical(bounds());const auto optionsLayout=workspaceLayout(rc);const bool usable=pending_==Pending::None && !currentDocument().active();if(inkButton_){auto m=currentInkMode();inkButton_->icon=m==InkMode::Simple?"ink-simple":m==InkMode::CopyAlphaColor?"ink-copy-alpha-color":"ink-lock-alpha";inkButton_->setEnabled(usable);}

    PixelButton *wandToleranceLabel=nullptr,*wandGapLabel=nullptr;for(const auto& c:selectionControls_){if(c.first->id()=="wand-tolerance-label")wandToleranceLabel=static_cast<PixelButton*>(c.first);if(c.first->id()=="wand-gap-label")wandGapLabel=static_cast<PixelButton*>(c.first);}
    if(wandGapLabel)wandGapLabel->setVisible(false);
    const std::array<ui::Widget*,7> wandControls{{wandToleranceLabel,wandToleranceInput_,wandContiguousButton_,wandGapButton_,wandGapLabel,wandGapInput_,wandReferenceButton_}};
    auto placeWandOptions=[&](int& x,bool eraser){
      const bool contiguous=eraser?currentTools().magicEraserContiguous:currentTools().wandOptions.contiguous;
      if(!wandToleranceInput_->hasFocus())syncText(wandToleranceInput_,std::to_string(currentTools().wandOptions.tolerance));if(!wandGapInput_->hasFocus())syncText(wandGapInput_,std::to_string(currentTools().wandOptions.gapThreshold));
      wandToleranceLabel->caption=preferenceMessage(*this,U"toolOptions.tolerance");wandGapLabel->caption=preferenceMessage(*this,U"toolOptions.closureThreshold");wandContiguousButton_->caption=preferenceMessage(*this,U"toolOptions.contiguous");wandGapButton_->caption=preferenceMessage(*this,U"toolOptions.smartClosure");wandReferenceButton_->caption.clear();wandConnectivityButton_->setVisible(false);
      wandContiguousButton_->icon=contiguous?"check":"checkboxUnchecked";wandGapButton_->icon=currentTools().wandOptions.gapClosing?"check":"checkboxUnchecked";
      for(auto widget:wandControls){const bool threshold=widget==wandGapLabel||widget==wandGapInput_;const bool show=(!(widget==wandGapButton_||threshold)||contiguous)&&(!threshold||currentTools().wandOptions.gapClosing);int width=15;if(auto label=dynamic_cast<PixelButton*>(widget))width=font_.measure(label->caption)+(label->labelOnly?0:11+uiGap);width=propertyControlWidth(widget,width);widget->setVisible(show);widget->setEnabled(usable&&!selectionDragging_&&!floatingDragging_&&!magicEraserDragging_);placePropertyControl(widget,x,width);if(show)x+=width+uiGap;}
    };
    if(homeButton_){homeButton_->setEnabled(usable);homeButton_->setVisible(true);}

    commands_[0]->setVisible(false);

    commands_[3]->compactToolControl=true;commands_[4]->compactToolControl=true;
    for(auto action:{commands_[3],commands_[4]}){action->caption.clear();action->iconWithCaption=false;}
    commands_[3]->setBounds(uiPhysical(gfx::Rect(rc.x+optionsLayout.workX+optionsLayout.workW-29,rc.y+optionsTop()+(Layout::optionsHeight-15)/2,15,15)));

    commands_[4]->setBounds(uiPhysical(gfx::Rect(rc.x+optionsLayout.workX+optionsLayout.workW-15,rc.y+optionsTop()+(Layout::optionsHeight-15)/2,15,15)));

    if(eyedropperSourceButton_)eyedropperSourceButton_->setVisible(false);
    for(auto control:{eyedropperForegroundButton_,eyedropperBackgroundButton_,eyedropperReplaceButton_})if(control)control->setVisible(false);

    if(!currentTools().fillTool||currentTools().magicEraserTool)for(auto& control:fillControls_)control.first->setVisible(false);

    if(!currentTools().gradientTool)for(auto& control:gradientControls_)control.first->setVisible(false);

    if(gradientRadialButton_)gradientRadialButton_->setVisible(false);

    if(!currentTools().liquifyTool)for(auto& control:liquifyControls_)control.first->setVisible(false);
    for(auto& control:shapeControls_){auto field=dynamic_cast<PixelEntry*>(control.first);if(!(field&&field->numericMounted&&field->numericMounted()))control.first->setVisible(false);}
    if(!currentTools().smoothTool)for(auto& c:smoothControls_)c.first->setVisible(false);
    if(currentTools().rotateTool){
      auto state=rotationToolControls(*this);if(!state){state=std::make_shared<RotationToolControls>();setProperty(state);state->label=button(U"",[]{});state->label->labelOnly=true;state->label->setEnabled(false);state->angle=new PixelEntry(font_,skin_);addChild(state->angle);auto entry=state->angle;entry->setId("view-rotation-angle");entry->numeric=true;entry->deferredNumeric=true;entry->numericExpressionFilter=false;entry->numericSteppers=false;entry->numericMinimum=0;entry->numericMaximum=359.9;entry->numericStep=.1;entry->numericValue=[this]{return std::floor(currentView().rotation.degrees*10+.5)/10;};entry->numericMounted=[this]{return currentTools().rotateTool;};entry->setFixedContentWidth(entry->widthForValue(U"359.9"));auto commit=[this,entry]{try{std::size_t used=0;const double value=std::stod(entry->text(),&used);if(used!=entry->text().size()||!std::isfinite(value))return;setViewRotation(value);}catch(...){} };entry->deferredCommit=commit;entry->Change.connect(commit);entry->blur=commit;entry->accept=[this,commit]{commit();requestFocus();};entry->hover=[this]{status_=preferenceMessage(*this,U"toolOptions.rotation");invalidateRect(statusBounds());};state->reset=button(U"",[this]{setViewRotation(0);});state->reset->setId("view-rotation-reset");
        for(int i=0;i<4;++i){
          const int angle=i*90;
          state->presets[i]=button(unicodeText(std::to_string(angle))+U"°",[this,angle]{setViewRotation(angle);});
        }
      }
      for(auto& c:toolControls_)c.first->setVisible(false);for(auto& c:selectionControls_)c.first->setVisible(false);for(auto& c:airbrushControls_)c.first->setVisible(false);if(brushRange_)brushRange_->setVisible(false);for(auto button:symmetryButtons_)button->setVisible(false);
      state->label->caption=preferenceMessage(*this,U"toolOptions.rotation");state->reset->caption=preferenceMessage(*this,U"toolOptions.resetView");const double value=state->angle->numericValue();if(state->displayed!=value||!state->angle->hasFocus()){state->displayed=value;state->angle->restoreNumericDraft();}int x=rc.x+optionsLayout.workX;for(auto [widget,width]:std::initializer_list<std::pair<ui::Widget*,int>>{{state->label,font_.measure(state->label->caption)},{state->angle,state->angle->contentWidth()},{state->reset,font_.measure(state->reset->caption)+8}}){widget->setVisible(true);if(widget!=state->label)widget->setEnabled(documentOpen_&&!homeOpen_&&pending_==Pending::None&&!rotationDragging_);placePropertyControl(widget,x,width);x+=width+uiGap;}
      for(auto preset:state->presets){preset->setVisible(true);preset->setEnabled(state->angle->isEnabled());const int width=font_.measure(preset->caption)+12;placePropertyControl(preset,x,width);x+=width-1;}
      return;
    }

    if(currentTools().smoothTool){for(auto& c:toolControls_)c.first->setVisible(false);for(auto& c:selectionControls_)c.first->setVisible(false);for(auto& c:airbrushControls_)c.first->setVisible(false);if(brushRange_)brushRange_->setVisible(false);int x=rc.x+optionsLayout.workX;const auto mode=currentTools().universalBrush.mode;universalBrushSelect_->setSelectedIndex(int(mode));const int modeWidth=font_.measure(U"膨胀笔刷")+18;placePropertyControl(universalBrushSelect_,x,modeWidth);universalBrushSelect_->setVisible(true);universalBrushSelect_->setEnabled(usable&&!smoothDragging_);x+=propertyControlWidth(universalBrushSelect_,modeWidth)+uiGap;universalOutlineSettings_->setVisible(mode==UniversalBrushMode::Outline);universalOutlineSettings_->setEnabled(usable&&!smoothDragging_);if(mode==UniversalBrushMode::Outline){placePropertyControl(universalOutlineSettings_,x,15);x+=propertyControlWidth(universalOutlineSettings_,15)+uiGap;}if(!universalRadiusInput_->hasFocus())syncText(universalRadiusInput_,std::to_string(currentTools().universalBrush.radius));const auto& b=currentTools().smoothBrush;auto shape=static_cast<PixelButton*>(smoothControls_[0].first);shape->icon=b.shape==BrushShape::Round?"brush-round":b.shape==BrushShape::Square?"brush-square":"brush-line";auto size=static_cast<PixelEntry*>(smoothControls_[1].first);if(!size->hasFocus())syncText(size,std::to_string(b.size));if(!smoothAngleInput_->hasFocus())syncText(smoothAngleInput_,std::to_string(currentTools().smoothAngle));if(!smoothStrengthInput_->hasFocus())syncText(smoothStrengthInput_,std::to_string(currentTools().smoothStrength));for(auto& c:smoothControls_){if(c.first==universalBrushSelect_||c.first==universalOutlineSettings_)continue;if(c.first==universalSampleSelect_)universalSampleSelect_->setSelectedIndex(currentTools().universalBrush.visibleLayers?1:0);if(c.first->id()=="universal-radius-label"){auto label=static_cast<PixelButton*>(c.first);label->caption=mode==UniversalBrushMode::Fill?U"闭合间隙":mode==UniversalBrushMode::Denoise?U"邻域":U"厚度";c.second=font_.measure(label->caption);}if(c.first->id()=="smooth-angle-label"||c.first->id()=="smooth-strength-label"){auto label=static_cast<PixelButton*>(c.first);label->caption=c.first->id()=="smooth-strength-label"&&mode==UniversalBrushMode::Denoise?U"净化强度":preferenceMessage(*this,c.first->id()=="smooth-angle-label"?U"toolOptions.brushRotation":U"toolOptions.pressureEffectStrength");c.second=font_.measure(label->caption);}const bool angular=c.first==smoothAngleInput_||c.first==smoothControls_[2].first;const bool radiusControl=c.first==universalRadiusInput_||c.first->id()=="universal-radius-label";const bool strengthControl=c.first==smoothStrengthInput_||c.first->id()=="smooth-strength-label";const bool visible=(c.first!=universalOutlineSettings_||mode==UniversalBrushMode::Outline)&&(c.first!=universalSampleSelect_||mode==UniversalBrushMode::Fill)&&(!angular||(b.size>1&&b.shape!=BrushShape::Round))&&(!radiusControl||(mode!=UniversalBrushMode::Smooth&&mode!=UniversalBrushMode::Palette&&mode!=UniversalBrushMode::Outline))&&(!strengthControl||(mode==UniversalBrushMode::Smooth||mode==UniversalBrushMode::Denoise));c.first->setVisible(visible);c.first->setEnabled(usable&&!smoothDragging_);if(visible){placePropertyControl(c.first,x,c.second);x+=propertyControlWidth(c.first,c.second)+uiGap;}}if(layerTooltips_){layerTooltips_->addTooltipFor(shape,utf8Text(preferenceMessage(*this,U"toolOptions.basicBrushes")));layerTooltips_->addTooltipFor(size,utf8Text(preferenceMessage(*this,U"toolOptions.brushSizeValue")));layerTooltips_->addTooltipFor(smoothAngleInput_,utf8Text(preferenceMessage(*this,U"toolOptions.brushRotationValue")));const char* strengthTip=mode==UniversalBrushMode::Denoise?u8"净化强度：值越大，越容易将孤立的杂色替换为周围的主要颜色。":u8"平滑强度：值越大，对像素轮廓的锯齿和突出小点的整理越明显。";const char* radiusTip=mode==UniversalBrushMode::Denoise?u8"邻域：判断杂色时向四周参考的像素半径。1px 表示参考中心周围的 3×3 像素。":mode==UniversalBrushMode::Fill?u8"闭合间隙：允许算法连接轮廓中的小缺口；值越大，可跨过的缺口越大。":u8"厚度：局部膨胀或收缩的像素半径，决定轮廓加粗或减细的范围。";layerTooltips_->addTooltipFor(smoothStrengthInput_,strengthTip);layerTooltips_->addTooltipFor(universalRadiusInput_,radiusTip);for(const auto& item:smoothControls_){if(item.first->id()=="smooth-strength-label")layerTooltips_->addTooltipFor(item.first,strengthTip);if(item.first->id()=="universal-radius-label")layerTooltips_->addTooltipFor(item.first,radiusTip);}}if(mode==UniversalBrushMode::Smooth&&perfectPixelsButton_){perfectPixelsButton_->icon=currentTools().brushProfiles[0].perfectPixels?"check":"checkboxUnchecked";placePropertyControl(perfectPixelsButton_,x,toolControls_[8].second);perfectPixelsButton_->setVisible(true);perfectPixelsButton_->setEnabled(usable&&!smoothDragging_);x+=propertyControlWidth(perfectPixelsButton_,toolControls_[8].second)+uiGap;if(layerTooltips_)layerTooltips_->addTooltipFor(perfectPixelsButton_,utf8Text(preferenceMessage(*this,U"toolOptions.perfectPixels")));}if(dynamicsButton_){placePropertyControl(dynamicsButton_,x,15);dynamicsButton_->setVisible(true);dynamicsButton_->setEnabled(usable&&!smoothDragging_);}layoutSymmetryOptions();return;}
    layoutAirbrushOptions();
    if(currentTools().airbrushTool){for(auto& c:toolControls_)if(c.first!=toolControls_[4].first&&c.first!=brushOpacityInput_)c.first->setVisible(false);for(auto& c:selectionControls_)c.first->setVisible(false);if(brushRange_)brushRange_->setVisible(false);layoutSymmetryOptions();return;}

    if(layoutLiquifyOptions())return;
    if(currentTools().moveTool||currentTools().textTool){for(auto& c:toolControls_)c.first->setVisible(false);for(auto& c:selectionControls_)c.first->setVisible(false);if(brushRange_)brushRange_->setVisible(false);layoutSymmetryOptions();return;}
    if(currentTools().handTool){
      for(auto& c:toolControls_)c.first->setVisible(false);
      for(auto& c:selectionControls_)c.first->setVisible(false);
      auto controls=handToolControls(*this);
      if(!controls){
        controls=std::make_shared<HandToolControls>();setProperty(controls);
        controls->buttons[0]=button(U"100%",[this]{setCanvasZoom(canvasViewport().center(),1);});
        auto center=[this]{
          const auto point=canvasDocumentToDisplay({currentDocument().width()/2.,currentDocument().height()/2.});
          const auto delta=canvasViewport().center()-point;
          panCanvasDisplay(delta.x,delta.y);constrainCanvas();saveDocumentView();
          invalidateRect(canvasFullViewport());invalidateRect(statusBounds());
        };
        controls->buttons[1]=button(U"画布中心",center);
        controls->buttons[2]=button(U"适应屏幕",[this,center]{
          const auto viewport=canvasViewport();const auto image=canvasDisplayBounds();
          const double width=std::max(1,viewport.w-12*uiScale),height=std::max(1,viewport.h-12*uiScale);
          const double zoom=currentView().zoom*std::min(width/std::max(1.,image.w),height/std::max(1.,image.h));
          setCanvasZoom(viewport.center(),std::clamp(zoom,1./64,64.));center();
        });
      }
      int x=rc.x+optionsLayout.workX;
      for(auto control:controls->buttons){
        const int width=font_.measure(control->caption)+12;
        placePropertyControl(control,x,width);control->setVisible(true);control->setEnabled(usable);
        x+=width+uiGap;
      }
      layoutSymmetryOptions();return;
    }
    if(currentTools().zoomTool){for(auto& c:toolControls_)c.first->setVisible(false);for(auto& c:selectionControls_)c.first->setVisible(false);if(brushRange_)brushRange_->setVisible(false);
      auto state=zoomToolControls(*this);if(!state){state=std::make_shared<ZoomToolControls>();setProperty(state);
        auto entry=new PixelEntry(font_,skin_);state->percentage=entry;addChild(entry);
        entry->setId("view-zoom-percent");entry->compactToolControl=true;
        entry->numeric=true;entry->deferredNumeric=true;entry->suffix=U"%";
        entry->numericMinimum=1.5625;entry->numericMaximum=6400;entry->numericStep=1;
        entry->numericMounted=[this]{return currentTools().zoomTool;};
        entry->numericValue=[this]{return currentView().zoom*100;};
        entry->setFixedContentWidth(entry->widthForValue(U"6400.0"));
        auto commit=[this,entry]{
          try{std::size_t used=0;const auto value=std::stod(entry->text(),&used);
            if(used==entry->text().size()&&std::isfinite(value)&&value>0)setCanvasZoom(canvasViewport().center(),std::clamp(value/100.,1./64,64.));
          }catch(const std::exception&){}
        };
        entry->deferredCommit=commit;entry->Change.connect(commit);entry->blur=commit;
        entry->accept=[this,entry,commit]{commit();entry->restoreNumericDraft();requestFocus();};
        constexpr int scales[]{1,2,4,8};for(int i=0;i<4;++i){const int zoom=scales[i];state->presets[i]=button(unicodeText(std::to_string(zoom*100))+U"%",[this,zoom]{setCanvasZoom(canvasViewport().center(),zoom);layoutToolOptions();});state->presets[i]->setId(("zoom-preset-"+std::to_string(zoom*100)).c_str());}}
      int x=rc.x+optionsLayout.workX;
      auto percentage=state->percentage;
      percentage->setVisible(true);percentage->setEnabled(usable);
      if(!percentage->hasFocus())percentage->restoreNumericDraft();
      placePropertyControl(percentage,x,percentage->contentWidth());x+=percentage->contentWidth()+uiGap;
      for(int i=0;i<4;++i){auto b=state->presets[i];b->setVisible(true);b->setEnabled(usable);b->active=false;const int width=font_.measure(b->caption)+12;placePropertyControl(b,x,width);x+=width-1;}layoutSymmetryOptions();return;}

    if(currentTools().eyedropperTool && eyedropperSourceButton_){
      for(auto& c:toolControls_)c.first->setVisible(false);
      for(auto& c:selectionControls_)c.first->setVisible(false);
      if(brushRange_)brushRange_->setVisible(false);
      int x=rc.x+optionsLayout.workX;
      const bool enabled=(usable || replaceSampling_>=0) && !eyedropperGesture_.active();
      auto place=[&](PixelButton* control,int width){placePropertyControl(control,x,width);control->setVisible(true);control->setEnabled(enabled);x+=propertyControlWidth(control,width)+uiGap;};
      auto state=eyedropperToolControls(*this);if(!state){state=std::make_shared<EyedropperToolControls>();setProperty(state);state->label=button(U"",[]{});state->label->setId("eyedropper-source-label");state->label->labelOnly=true;}
      state->label->caption=preferenceMessage(*this,U"toolOptions.eyedropperSource");place(state->label,font_.measure(state->label->caption));state->label->setEnabled(false);
      place(eyedropperSourceButton_,std::max(font_.measure(preferenceMessage(*this,U"toolOptions.eyedropperSourceComposite")),font_.measure(preferenceMessage(*this,U"toolOptions.eyedropperSourceLayer")))+22);x+=6-uiGap;
      eyedropperForegroundButton_->colorRoleLabel=preferenceMessage(*this,U"toolOptions.eyedropperForeground");eyedropperBackgroundButton_->colorRoleLabel=preferenceMessage(*this,U"toolOptions.eyedropperBackground");eyedropperReplaceButton_->caption=preferenceMessage(*this,U"toolOptions.replaceColor");
      if(layerTooltips_){const auto sourceHint=utf8Text(preferenceMessage(*this,U"toolOptions.eyedropperSourceHint"));layerTooltips_->addTooltipFor(state->label,sourceHint);layerTooltips_->addTooltipFor(eyedropperSourceButton_,sourceHint);layerTooltips_->addTooltipFor(eyedropperReplaceButton_,utf8Text(preferenceMessage(*this,U"toolOptions.replaceColorHint")));}

      eyedropperForegroundButton_->swatch=currentDocument().displayPalette().primary;
      eyedropperBackgroundButton_->swatch=currentDocument().displayPalette().secondary;
      const int colorWidth=font_.measure(U"#FFFFFFFF")+8;
      place(eyedropperForegroundButton_,colorWidth+font_.measure(U" "+eyedropperForegroundButton_->colorRoleLabel));place(eyedropperBackgroundButton_,colorWidth+font_.measure(U" "+eyedropperBackgroundButton_->colorRoleLabel));x+=6-uiGap;
      place(eyedropperReplaceButton_,font_.measure(eyedropperReplaceButton_->caption)+24);
      layoutSymmetryOptions();return;
    }

    if(currentTools().fillTool&&currentTools().magicEraserTool){
      for(auto& c:toolControls_)c.first->setVisible(false);for(auto& c:selectionControls_)if(std::find(wandControls.begin(),wandControls.end(),c.first)==wandControls.end())c.first->setVisible(false);if(brushRange_)brushRange_->setVisible(false);
      int x=rc.x+optionsLayout.workX;placeWandOptions(x,true);
      layoutSymmetryOptions();return;
    }

    if(curveAnchorInput_&&!(currentTools().shapeTool&&currentTools().shapeKind==ShapeKind::Curve))curveAnchorInput_->setVisible(false);
    if(currentTools().shapeTool && !shapeControls_.empty()){
      const bool line=currentTools().shapeKind==ShapeKind::Line||currentTools().shapeKind==ShapeKind::Curve;
      const bool rect=currentTools().shapeKind==ShapeKind::Rectangle||currentTools().shapeKind==ShapeKind::RectangleOutline;
      const bool outline=currentTools().shapeKind==ShapeKind::RectangleOutline||currentTools().shapeKind==ShapeKind::EllipseOutline;
      const bool regular=currentTools().shapeKind!=ShapeKind::Polygon&&currentTools().shapeKind!=ShapeKind::Freeform;
      const bool intrinsic=currentTools().pencilImageBrush&&currentTools().pencilImageBrush->intrinsicSize;
      auto mounted=[&](ui::Widget* w){if(w==inkButton_)return line;if(w==brushSizeInput_)return line?!currentTools().pencilImageBrush:outline;
        return line&&(w==brushShapeButton_||w==toolControls_[1].first||w==imageBrushButton_||w==toolControls_[4].first||w==brushOpacityInput_||w==perfectPixelsButton_||(w==basicAngle&&basicAngle->numericMounted())||(w==imagePaintModeDropdown_&&intrinsic));};
      for(auto& c:toolControls_)if(!mounted(c.first))c.first->setVisible(false);
      for(auto& c:selectionControls_)c.first->setVisible(false);
      if(brushRange_)brushRange_->setVisible(false);
      int x=rc.x+optionsLayout.workX;
      const char32_t* labels[]{U"直线",U"矩形描边",U"矩形填充",U"椭圆描边",U"椭圆填充",U"多边形填充",U"自由形状",U"曲线"};
      const char* icons[]{"shape-line-normal","shape-rectangle-normal","shape-rectangle-fill-normal","shape-ellipse-normal","shape-ellipse-fill-normal","shape-polygon-normal","shape-freeform-normal","shape-curve-normal"};
      shapeModeButton_->caption=labels[int(currentTools().shapeKind)];shapeModeButton_->icon=icons[int(currentTools().shapeKind)];shapeModeButton_->setVisible(false);

      shapeRoundedButton_->caption=preferenceMessage(*this,U"toolOptions.roundedCorners");shapeRatioButton_->caption=preferenceMessage(*this,U"toolOptions.fixedRatio");
      shapeRoundedButton_->icon=currentTools().shapeRounded?"check":"checkboxUnchecked";shapeRatioButton_->icon=currentTools().shapeRatio?"check":"checkboxUnchecked";
      if(!shapeRadiusInput_->hasFocus())syncText(shapeRadiusInput_,std::to_string(currentTools().shapeRadius));
      for(auto field:{shapeRatioWidthInput_,shapeRatioHeightInput_})if(!field->hasFocus()){std::ostringstream text;text<<(field==shapeRatioWidthInput_?currentTools().shapeRatioWidth:currentTools().shapeRatioHeight);syncText(field,text.str());}
      auto place=[&](ui::Widget* w,int width){width=propertyControlWidth(w,width);placePropertyControl(w,x,width);w->setVisible(true);w->setEnabled(usable&&!shapeDragging_);x+=width+uiGap;};

      if(line){
        const auto& brush=currentTools().brushProfiles[0];
        brushShapeButton_->icon=brush.shape==BrushShape::Round?"brush-round":brush.shape==BrushShape::Square?"brush-square":"brush-line";brushShapeButton_->active=!currentTools().pencilImageBrush;
        place(brushShapeButton_,15);auto dither=static_cast<PixelButton*>(toolControls_[1].first);dither->active=brush.dither&&!currentTools().pencilImageBrush;place(dither,15);dither->setEnabled(usable&&!shapeDragging_&&!currentTools().pencilImageBrush);
        place(imageBrushButton_,15);imageBrushButton_->active=bool(currentTools().pencilImageBrush);
        if(!currentTools().pencilImageBrush){if(!brushSizeInput_->hasFocus())syncText(brushSizeInput_,std::to_string(brush.size));place(brushSizeInput_,toolControls_[3].second);}
        if(!brushOpacityInput_->hasFocus())syncText(brushOpacityInput_,std::to_string(brush.opacity));
        place(toolControls_[4].first,toolControls_[4].second);toolControls_[4].first->setEnabled(usable&&!shapeDragging_);place(brushOpacityInput_,toolControls_[5].second);
        if(basicAngle&&basicAngle->numericMounted())place(basicAngle,basicAngle->contentWidth());
        if(intrinsic&&imagePaintModeDropdown_)place(imagePaintModeDropdown_,patternModeWidth);
        perfectPixelsButton_->icon=brush.perfectPixels?"check":"checkboxUnchecked";place(perfectPixelsButton_,toolControls_[8].second);
      }else if(outline){for(const auto& c:shapeControls_)if(c.first->id()=="shape-outline-width-label"){auto label=static_cast<PixelButton*>(c.first);label->caption=preferenceMessage(*this,U"outline.width");place(label,font_.measure(label->caption));label->setEnabled(false);}if(!brushSizeInput_->hasFocus())syncText(brushSizeInput_,std::to_string(currentTools().brushProfiles[0].size));place(brushSizeInput_,toolControls_[3].second);}
      if(line)place(inkButton_,15);
      if(!line&&regular){layoutDrawingAnchor(x);if(rect){place(shapeRoundedButton_,11+uiGap+font_.measure(shapeRoundedButton_->caption));if(currentTools().shapeRounded)place(shapeRadiusInput_,48);}place(shapeRatioButton_,11+uiGap+font_.measure(shapeRatioButton_->caption));if(currentTools().shapeRatio){place(shapeRatioWidthInput_,38);for(const auto& c:shapeControls_)if(c.first->id()=="shape-ratio-separator"){place(c.first,font_.measure(U":"));c.first->setEnabled(false);}place(shapeRatioHeightInput_,38);place(shapeControls_[6].first,19);}}
      if(currentTools().shapeKind==ShapeKind::Curve){
        for(const auto& c:shapeControls_)if(c.first->id()=="curve-anchor-label"){auto label=static_cast<PixelButton*>(c.first);label->caption=preferenceMessage(*this,U"toolOptions.curveAnchorCount");place(label,font_.measure(label->caption));label->setEnabled(false);}
        if(!curveAnchorInput_->hasFocus())syncText(curveAnchorInput_,std::to_string(currentTools().curveAnchorCount));place(curveAnchorInput_,28);
      }
      if(line||!regular)layoutDrawingAnchor(x);layoutSymmetryOptions();return;
    }

    if(currentTools().gradientTool && !gradientControls_.empty()){for(auto& c:toolControls_)c.first->setVisible(false);for(auto& c:selectionControls_)c.first->setVisible(false);if(brushRange_)brushRange_->setVisible(false);const int left=rc.x+optionsLayout.workX,right=commands_[3]->bounds().x/uiScale-uiGap-(supportsToolSymmetry()?85+uiGap:0);int total=0;for(int i=0;i<int(gradientControls_.size());++i)if((i<8 && i!=5) || (i>=9 && i<11 && gradientPending_))total+=propertyControlWidth(gradientControls_[i].first,gradientControls_[i].second)+uiGap;int x=left;

      gradientType_->caption.clear();gradientType_->icon="gradient-linear";gradientType_->active=!currentTools().gradientRadial;gradientRadialButton_->active=currentTools().gradientRadial;if(!gradientTolerance_->hasFocus())syncText(gradientTolerance_,std::to_string(currentTools().gradientOptions.tolerance));gradientContiguous_->icon=currentTools().gradientOptions.contiguous?"check":"checkboxUnchecked";gradientReference_->caption.clear();gradientConnectivity_->caption=currentTools().gradientOptions.connectivity==4?U"4 方连接":U"8 方连接";const char32_t* dithers[]{U"无抖动",U"Bayer 2×2",U"Bayer 4×4",U"Bayer 8×8",U"棋盘",U"对角线",U"反向对角线",U"水平线",U"垂直线"};const char32_t* ditherKeys[]{U"toolOptions.gradientDither.none",U"toolOptions.gradientDither.bayer2",U"toolOptions.gradientDither.bayer4",U"toolOptions.gradientDither.bayer8",U"toolOptions.gradientDither.checker",U"toolOptions.gradientDither.diagonalLeft",U"toolOptions.gradientDither.diagonalRight",U"toolOptions.gradientDither.horizontal",U"toolOptions.gradientDither.vertical"};gradientDither_->caption=preferenceMessage(*this,ditherKeys[currentTools().gradientDither]);gradientFreeformButton_->icon.clear();gradientMode_->caption=currentTools().gradientConfirm?U"确认应用":U"即时应用";gradientFreeformButton_->caption=preferenceMessage(*this,U"toolOptions.gradientFreeform");gradientContiguous_->caption=preferenceMessage(*this,U"toolOptions.contiguous");if(!currentTools().gradientStops.empty()){gradientStop_=std::clamp(gradientStop_,0,int(currentTools().gradientStops.size())-1);if(!gradientStopPosition_->hasFocus()){std::ostringstream text;text<<currentTools().gradientStops[gradientStop_].position*100;syncText(gradientStopPosition_,text.str());}if(!gradientStopColor_->hasFocus())syncText(gradientStopColor_,paletteHex(currentTools().gradientStops[gradientStop_].color));}

      for(int i=0;i<int(gradientControls_.size());++i){auto [w,width]=gradientControls_[i];if(w->id()=="gradient-tolerance-label"){auto label=static_cast<PixelButton*>(w);label->caption=preferenceMessage(*this,U"toolOptions.tolerance");width=font_.measure(label->caption);}if(w==gradientContiguous_)width=11+uiGap+font_.measure(gradientContiguous_->caption);if(w==gradientFreeformButton_)width=font_.measure(gradientFreeformButton_->caption)+8;if(i==9||i==10){auto button=static_cast<PixelButton*>(w);button->caption=preferenceMessage(*this,i==9?U"common.apply":U"common.cancel");width=font_.measure(button->caption)+8;}width=propertyControlWidth(w,width);const bool applies=(i<8 && i!=5) || (i>=9 && i<11 && gradientPending_);w->setVisible(applies);w->setEnabled(pending_==Pending::None && !gradientDragging_);placePropertyControl(w,x,width);if(i==0){gradientType_->setBounds(uiPhysical(gfx::Rect(x,rc.y+optionsTop()+(Layout::optionsHeight-15)/2,15,15)));placePropertyControl(gradientRadialButton_,x+14,15);gradientRadialButton_->setVisible(!w->hasFlags(ui::HIDDEN));gradientRadialButton_->setEnabled(w->isEnabled());}if(applies)x+=width+uiGap;}layoutSymmetryOptions();return;}



    if(currentTools().fillTool){for(auto& c:toolControls_)c.first->setVisible(false);for(auto& c:selectionControls_)c.first->setVisible(false);if(brushRange_)brushRange_->setVisible(false);int x=rc.x+optionsLayout.workX,right=commands_[3]->bounds().x/uiScale-uiGap-(supportsToolSymmetry()?85+uiGap:0);

      if(!fillToleranceInput_->hasFocus())syncText(fillToleranceInput_,std::to_string(currentTools().fillOptions.tolerance));if(!fillGapInput_->hasFocus())syncText(fillGapInput_,std::to_string(currentTools().fillOptions.gapThreshold));fillContiguousButton_->icon=currentTools().fillOptions.contiguous?"check":"checkboxUnchecked";fillGapButton_->icon=currentTools().fillOptions.gapClosing?"check":"checkboxUnchecked";fillConnectivityButton_->caption=currentTools().fillOptions.connectivity==4?U"4 方连接":U"8 方连接";fillReferenceButton_->caption.clear();fillContiguousButton_->caption=preferenceMessage(*this,U"toolOptions.contiguous");fillGapButton_->caption=preferenceMessage(*this,U"toolOptions.smartClosure");

      const char32_t* textureNames[]{U"纯色",U"裂纹",U"木纹",U"颗粒"};fillTextureButton_->caption=textureNames[int(currentTools().fillPattern.texture)];fillImageButton_->active=!currentTools().fillPattern.brushes.empty();if(!fillTextureScale_->hasFocus())syncText(fillTextureScale_,std::to_string(currentTools().fillPattern.textureScale));

      for(auto [control,width]:fillControls_){
        auto label=dynamic_cast<PixelButton*>(control);const bool toleranceLabel=control->id()=="fill-tolerance-label",gapLabel=control->id()=="fill-gap-label";
        if(toleranceLabel||gapLabel){label->caption=preferenceMessage(*this,toleranceLabel?U"toolOptions.tolerance":U"toolOptions.closureThreshold");width=font_.measure(label->caption);}
        if(control==fillContiguousButton_||control==fillGapButton_)width=11+uiGap+font_.measure(label->caption);
        width=propertyControlWidth(control,width);const bool closure=control==fillGapButton_||control==fillGapInput_||gapLabel;
        const bool show=control!=fillTextureScale_&&control!=fillConnectivityButton_&&(!closure||currentTools().fillOptions.contiguous)&&(!(control==fillGapInput_||gapLabel)||currentTools().fillOptions.gapClosing);
        control->setVisible(show);control->setEnabled(usable&&!fillDragging_);placePropertyControl(control,x,width);if(show)x+=width+uiGap;
      }layoutSymmetryOptions();return;}

    if(currentTools().selectionTool){if(brushRange_ && currentTools().selectionKind!=5)brushRange_->setVisible(false);for(auto& c:toolControls_)if(!(currentTools().selectionKind==5&&!selectionPropertiesActive_&&(c.first==brushSizeInput_||c.first==brushShapeButton_)))c.first->setVisible(false);int x=rc.x+optionsLayout.workX,right=commands_[3]->bounds().x/uiScale-uiGap-(supportsToolSymmetry()?85+uiGap:0);

      if(currentTools().selectionKind==5 && !selectionPropertiesActive_){const auto& brush=currentTools().brushProfiles[0];if(!brushSizeInput_->hasFocus())syncText(brushSizeInput_,std::to_string(brush.size));brushSizeInput_->setEnabled(usable && !selectionDragging_);brushShapeButton_->setEnabled(usable && !selectionDragging_);brushShapeButton_->icon=brush.shape==BrushShape::Round?"brush-round":brush.shape==BrushShape::Square?"brush-square":"brush-line";for(auto index:{0,3}){auto& control=toolControls_[index];control.first->setVisible(true);placePropertyControl(control.first,x,control.second);x+=propertyControlWidth(control.first,control.second)+uiGap;}}

      selectionRoundedButton_->caption=preferenceMessage(*this,U"toolOptions.roundedCorners");selectionRoundedButton_->icon=currentTools().selectionRounded?"check":"checkboxUnchecked";if(!selectionCornerRadiusInput_->hasFocus())syncText(selectionCornerRadiusInput_,std::to_string(currentTools().selectionCornerRadius));

      const char32_t* modes[]{U"替换选区",U"添加选区",U"减去选区",U"相交选区"};for(int i=0;i<4;++i)selectionModeButtons_[i]->active=i==(selectionRight_?2:selectionShift_?1:currentTools().selectionMode);

      selectionAlgorithmButton_->caption=preferenceMessage(*this,currentTools().selectionRotSprite?U"toolOptions.selectionRotationAlgorithm.rotsprite":U"toolOptions.selectionRotationAlgorithm.fast");if(!selectionBrushAngleInput_->hasFocus())syncText(selectionBrushAngleInput_,std::to_string(int(currentTools().pencilImageBrushAngle)));if(!wandToleranceInput_->hasFocus())syncText(wandToleranceInput_,std::to_string(currentTools().wandOptions.tolerance));if(!wandGapInput_->hasFocus())syncText(wandGapInput_,std::to_string(currentTools().wandOptions.gapThreshold));wandContiguousButton_->icon=currentTools().wandOptions.contiguous?"check":"checkboxUnchecked";wandGapButton_->icon=currentTools().wandOptions.gapClosing?"check":"checkboxUnchecked";wandConnectivityButton_->caption=currentTools().wandOptions.connectivity==4?U"4 方连接":U"8 方连接";wandReferenceButton_->caption.clear();

      if(auto transform=selectionTransformTarget()){const auto value=selectionPropertyTarget(*transform);const auto target=&value;const double values[]{target->x,target->y,target->width*(target->flipHorizontal?-1:1),target->height*(target->flipVertical?-1:1),target->angle};for(int i=0;i<5;++i)if(!selectionTransformFields_[i]->hasFocus()){std::ostringstream text;text<<values[i];syncText(selectionTransformFields_[i],text.str());}}

      auto placeSelectionProperties=[&]{auto state=selectionPropertyControls(*this);if(!state)return;const char32_t* keys[]{U"X",U"Y",U"common.width",U"common.height",U"toolOptions.selectionRotation",U"toolOptions.selectionShearAngle"};for(int n=0;n<6;++n){auto entry=n<5?selectionTransformFields_[n]:state->shear;auto label=state->labels[n];label->caption=n<2?keys[n]:preferenceMessage(*this,keys[n]);label->setVisible(true);placePropertyControl(label,x,font_.measure(label->caption));x+=font_.measure(label->caption)+uiGap;entry->setVisible(true);entry->setEnabled((usable||currentDocument().floating())&&!selectionDragging_&&!floatingDragging_);if(!entry->hasFocus()){std::ostringstream text;text<<entry->numericValue();syncText(entry,text.str());}placePropertyControl(entry,x,entry->contentWidth());x+=entry->contentWidth()+uiGap;if(n==2){auto button=state->ratioButton;button->setVisible(true);button->active=bool(state->ratio)&&!currentView().freeTransform;button->setEnabled(!currentView().freeTransform);button->hover=[this,state]{status_=preferenceMessage(*this,state->ratio?U"imageResize.unlockRatio":U"imageResize.lockRatio");invalidateRect(statusBounds());};placePropertyControl(button,x,15);x+=15+uiGap;}}};
      for(std::size_t i=0;i<selectionControls_.size();++i){auto [control,width]=selectionControls_[i];if(i==9){control->setVisible(false);continue;}if(selectionPropertiesActive_&&currentDocument().selection()&&i>=10&&i<15){if(i==10)placeSelectionProperties();continue;}if(control==wandGapLabel)continue;if(control==selectionRoundedButton_)width=11+uiGap+font_.measure(selectionRoundedButton_->caption);if(currentTools().selectionKind==4&&!selectionPropertiesActive_&&i>=1&&i<8){if(i==1)placeWandOptions(x,false);continue;}width=propertyControlWidth(control,width);const bool show=i!=6 && ((i==9 && selectionPropertiesActive_) || (i==17 && currentTools().selectionKind==0 && !selectionPropertiesActive_) || (i==18 && currentTools().selectionKind==0 && currentTools().selectionRounded && !selectionPropertiesActive_) || ((i==15 || i==16) && currentDocument().selection()) || (selectionPropertiesActive_ && currentDocument().selection()?i>=10 && i<17:i==0 || (currentTools().selectionKind==4 && i>0 && i<8) || (currentTools().selectionKind==5 && i==8 && currentTools().brushProfiles[0].size>1 && currentTools().brushProfiles[0].shape!=BrushShape::Round)));control->setVisible(show);control->setEnabled((usable || currentDocument().floating()) && !selectionDragging_ && !floatingDragging_ && (control!=wandGapButton_ && control!=wandGapInput_ || currentTools().wandOptions.contiguous));placePropertyControl(control,x,width);if(i==0)for(int m=0;m<4;++m)selectionModeButtons_[m]->setBounds(uiPhysical(gfx::Rect(x+m*14,rc.y+optionsTop()+(Layout::optionsHeight-15)/2,propertyIconWidth,15)));if(show)x+=width+uiGap;}if(auto state=selectionPropertyControls(*this)){auto label=state->algorithmLabel;label->caption=preferenceMessage(*this,U"toolOptions.selectionRotationAlgorithm");label->setVisible(true);placePropertyControl(label,x,font_.measure(label->caption));x+=font_.measure(label->caption)+uiGap;selectionAlgorithmButton_->setVisible(true);selectionAlgorithmButton_->setEnabled((usable||currentDocument().floating())&&!selectionDragging_&&!floatingDragging_);placePropertyControl(selectionAlgorithmButton_,x,propertyControlWidth(selectionAlgorithmButton_,70));x+=propertyControlWidth(selectionAlgorithmButton_,70)+uiGap;}layoutDrawingAnchor(x);layoutSymmetryOptions();return;}

    for(auto& c:selectionControls_)c.first->setVisible(false);

    if(perfectPixelsButton_){perfectPixelsButton_->icon=currentTools().brushProfiles[0].perfectPixels?"check":"checkboxUnchecked";perfectPixelsButton_->setEnabled(usable&&!currentDocument().active());}
    const int profile=currentTools().eraser?1:0;const auto& brush=currentTools().brushProfiles[profile];

    updatingBrushFields_=true;

    if(!lineStepInput_->hasFocus())syncText(lineStepInput_,std::to_string(runtimePreferences_.index("tools.lineDirectionStep.Number")));
    for(const auto& control:toolControls_)
      if(control.first->id()=="line-stair-label")
        static_cast<PixelButton*>(control.first)->caption=preferenceMessage(*this,U"toolOptions.lineDirectionStep");
    if(!brushSizeInput_->hasFocus() || shownBrushProfile_!=profile) syncText(brushSizeInput_,std::to_string(brush.size));

    if(!brushOpacityInput_->hasFocus() || shownBrushProfile_!=profile) syncText(brushOpacityInput_,std::to_string(brush.opacity));

    updatingBrushFields_=false;shownBrushProfile_=profile;

    brushShapeButton_->icon=brush.shape==BrushShape::Round?"brush-round":brush.shape==BrushShape::Square?"brush-square":"brush-line";

    auto ditherControl=static_cast<PixelButton*>(toolControls_[1].first);ditherControl->active=brush.dither&&currentTools().pencilImageBrushId.empty();ditherControl->setEnabled(usable&&currentTools().pencilImageBrushId.empty()&&!currentDocument().active());
    brushShapeButton_->active=currentTools().pencilImageBrushId.empty();imageBrushButton_->active=!currentTools().pencilImageBrushId.empty();imageBrushButton_->setEnabled(usable);brushShapeButton_->setEnabled(usable);brushSizeInput_->setEnabled(usable && !(currentTools().pencilImageBrush&&currentTools().pencilImageBrush->intrinsicSize));brushOpacityInput_->setEnabled(usable);

    const int right=commands_[3]->bounds().x/uiScale-uiGap-(supportsToolSymmetry()?85+uiGap:0),left=rc.x+optionsLayout.workX;int total=0;

    const bool pattern=ordinaryBrushTool()&&bool(currentTools().pencilImageBrush);
    auto appliesToBrush=[&](const auto& control){
      if(currentTools().eraser&&control.pencilOnly)return false;
      if(control.first==brushSizeInput_)return !pattern;
      if(control.first==basicAngle)return basicAngle->numericMounted();
      if(control.first==imagePaintModeDropdown_)return pattern&&currentTools().pencilImageBrush->intrinsicSize;
      return true;
    };
    for(const auto& control:toolControls_)
      if(appliesToBrush(control)&&std::find(symmetryButtons_.begin(),symmetryButtons_.end(),control.first)==symmetryButtons_.end())
        total+=propertyControlWidth(control.first,control.second)+control.gap;

    int x=left;

    for(std::size_t i=0;i<toolControls_.size();++i) {

      auto& control=toolControls_[i];if(control.first==basicAngle)continue;if(std::find(symmetryButtons_.begin(),symmetryButtons_.end(),control.first)!=symmetryButtons_.end()){
        // These controls are laid out immediately below by layoutSymmetryOptions.
        // Hiding them here makes Manager invalidate every sibling and release
        // focus/capture, only to show the same buttons again in this call.
        if(smoke_ && _wgetenv(L"MOONSPRITE_SYMMETRY_VISIBILITY_REFERENCE"))control.first->setVisible(false);
        continue;
      }const bool applies=appliesToBrush(control);

      const auto button=dynamic_cast<PixelButton*>(control.first);

      const bool entry=dynamic_cast<PixelEntry*>(control.first)!=nullptr;

      placePropertyControl(control.first,x,control.second);

      control.first->setVisible(!currentTools().handTool && applies);
      if(control.first==imagePaintModeDropdown_)control.first->setEnabled(usable);

      if(applies) x+=propertyControlWidth(control.first,control.second)+control.gap;
      if(control.first==brushOpacityInput_&&basicAngle){const bool show=!currentTools().handTool&&basicAngle->numericMounted();placePropertyControl(basicAngle,x,basicAngle->contentWidth());basicAngle->setVisible(show);if(show)x+=propertyControlWidth(basicAngle,basicAngle->contentWidth())+uiGap;}


    }

    layoutSymmetryOptions();

  }

std::vector<int> Editor::paletteViewSlots()const{
 auto& cache=paletteLayoutCache_;if(cache.identity!=currentDocument().identity()||cache.revision!=currentDocument().revision()||cache.columns!=paletteColumns_||cache.manual!=paletteManual_){const auto& p=currentDocument().palette();auto slots=paletteManual_?fitPaletteSlotsToGrid(normalizePaletteSlots(p.entries,p.order(),p.slots,p.columns),p.columns,paletteColumns_).slots:visiblePaletteOrder(p.entries,p.order());cache.slots=std::move(slots);cache.identity=currentDocument().identity();cache.revision=currentDocument().revision();cache.columns=paletteColumns_;cache.manual=paletteManual_;}return cache.slots;
}

PaletteViewSelection Editor::capturePaletteView()const{PaletteViewSelection view;view.columns=paletteColumns_;view.focused=paletteFocusedSlot_;if(paletteBoxRange_&&paletteBoxRange_->identity==currentDocument().identity())view.box=std::make_pair(paletteBoxRange_->start,paletteBoxRange_->end);return view;}

void Editor::restorePaletteView(){const auto serial=currentDocument().paletteViewRestoreSerial();if(paletteRestoreIdentity_==currentDocument().identity()&&paletteRestoreSerial_==serial)return;paletteRestoreIdentity_=currentDocument().identity();paletteRestoreSerial_=serial;if(const auto& view=currentDocument().paletteViewRestore()){auto map=[&](std::size_t i){return i/view->columns*paletteColumns_+i%view->columns;};paletteFocusedSlot_=view->focused?std::optional<std::size_t>(map(*view->focused)):std::nullopt;if(view->box)paletteBoxRange_=PaletteBoxRange{currentDocument().identity(),map(view->box->first),map(view->box->second),currentDocument().palette().selected};else paletteBoxRange_.reset();}}

void Editor::choosePaletteLayout(bool manual){if(paletteGesture_)finishPalettePointer(true);if(paletteGrowth_)finishPaletteGrowth(true);paletteManual_=manual;if(!smoke_)try{const auto path=palettePreferencePath().parent_path();std::filesystem::create_directories(path);std::ofstream out(path/"palette-layout-mode.txt");out<<(manual?"manual":"auto");if(!out)throw std::runtime_error("Palette layout write");}catch(...){status_=U"色板布局偏好保存失败";}refresh();}

void Editor::addManualPaletteColor(std::size_t slot){const auto slots=paletteViewSlots();if(slot<slots.size()&&slots[slot]!=EmptyPaletteSlot)return;try{currentDocument().addPaletteColor(currentDocument().palette().primary,paletteLocked_,slot,&slots,paletteColumns_);}catch(const std::length_error&){status_=U"颜色编号超出当前支持范围";refresh();return;}if(!paletteLocked_){paletteFocusedSlot_.reset();paletteBoxRange_.reset();}refresh();}

std::string Editor::activeRailTool() const {
    if(currentTools().liquifyTool)return "liquify";
    if(currentTools().smoothTool)return "smooth";
    if(currentTools().airbrushTool)return "airbrush";
    if(currentTools().rotateTool)return "rotate";
    if(currentTools().textTool)return "text";
    if(currentTools().moveTool)return currentTools().sliceMode?"move.slice":"move.move";

    if(currentTools().shapeTool){const char* ids[]{"line.line","shape.rectangle-outline","shape.rectangle","shape.ellipse-outline","shape.ellipse","shape.polygon","shape.freeform","line.curve"};return ids[int(currentTools().shapeKind)];}

    if(currentTools().zoomTool)return "zoom";

    if(currentTools().eyedropperTool)return "eyedropper";

    if(currentTools().handTool)return "hand";

    if(currentTools().selectionTool)return legacyToolGroups()[3][currentTools().selectionKind].id;

    if(currentTools().gradientTool)return "fill.gradient";

    if(currentTools().fillTool)return currentTools().magicEraserTool?"magic-eraser":"fill.bucket";

    return currentTools().eraser?legacyToolGroups()[1].front().id:legacyToolGroups()[0].front().id;

  }

void Editor::cancelStroke() {
    // A committed wheel/key change belongs to the outgoing tool. Hover-only
    // sizing still follows the existing tool/session rollback rules.
    const auto sizing=modifierBrushPreview(*this);
    if(brushFeedback_.brushPreferencesPending_&&(!sizing||!sizing->rollback))
      flushBrushSizePreferences();
    if(liquifyDragging_)finishLiquifyGesture(true);
    if(smoothDragging_)usageStrokeStarted_=0; smoothDragging_=false;smoothArea_={};
    dynamicsStroke_=false;magicEraserDragging_=false;
    airbrushDragging_=false;airbrushTimer_.stop();
    if(sliceDrag_)finishSliceGesture(true);
    if(moveDragging_)finishMoveGesture(true);

    currentPlayback().playing=false;
    if(currentTools().temporaryBrushCapture)exitTemporaryBrushCapture();

    finishPan(true);

    curveControls_.clear();curveEndpoint_=true;curveAnchorIndex_=0;shapeSpec_.polygonPath.clear();shapeSpec_.polygonContour.clear();polygonShapeRedo_.clear();polygonShapeCachePath_.clear();polygonShapeCache_.clear();shapeDragging_=shapeRequest_=false;gradientDragging_=gradientPending_=gradientRequest_=false;gradientHandle_=-1;if(fillDragging_){fillDragging_=false;if(fillCommitted_){fillCommitted_=false;currentDocument().undo();}}currentDocument().cancelStroke(); if(hasCapture()) releaseMouse(); refresh();

  }

bool& Editor::symmetryFlag(int i){auto& a=currentDocument().symmetryAxes;return i==0?a.horizontal:i==1?a.vertical:i==2?a.diagonalUp:i==3?a.diagonalDown:a.rotational;}

bool Editor::saveSymmetryPreferences(){try{if(smoke_&&!workspacePresetTestDirectory_)return true;const auto path=(smoke_?*workspacePresetTestDirectory_:palettePreferencePath().parent_path())/"symmetry.txt";std::ostringstream out;for(int i=0;i<5;++i)out<<symmetryFlag(i)<<' ';out<<symmetryLocked_<<' '<<symmetryThickness_<<' '<<symmetryColor_;const auto bytes=out.str();std::filesystem::create_directories(path.parent_path());writeExportBytesAtomic(path,{bytes.begin(),bytes.end()});if(!smoke_)persistIndependentThemeColors(*this,false);return true;}catch(const std::exception& e){status_=U"对称偏好保存失败："+unicodeText(e.what());return false;}}

void Editor::toggleSymmetry(int i){
  if(currentDocument().active() || i<0 || i>4)return;
  const bool on=!symmetryFlag(i);
  const auto viewport=canvasViewport();
  const auto center=currentDocument().symmetryCenter();
  // Legacy symmetryAxisSegment + viewportSegmentVisible: test the finite
  // displayed axis, rather than requiring its center to be on screen.
  auto visible=[&]{
    if(viewport.w<=0 || viewport.h<=0)return true;
    auto displayPoint=[&](double x,double y){return currentView().rotation.forward({currentView().canvas.x+x*canvasScale(),currentView().canvas.y+y*canvasScale()},canvasRotationPivot());};
    const auto pivot=displayPoint(center.x,center.y);
    if(i==4)return pivot.x>=viewport.x && pivot.x<=viewport.x2() && pivot.y>=viewport.y && pivot.y<=viewport.y2();
    const auto segment=symmetryAxisSegment(SymmetryAxis(i),currentDocument().width(),currentDocument().height(),center);if(!segment)return false;
    const auto start=displayPoint(segment->start.x,segment->start.y),end=displayPoint(segment->end.x,segment->end.y);
    double from=0,to=1;const double dx=end.x-start.x,dy=end.y-start.y;
    for(const auto edge:std::array<std::pair<double,double>,4>{{{start.x-viewport.x,dx},{viewport.x2()-start.x,-dx},{start.y-viewport.y,dy},{viewport.y2()-start.y,-dy}}}){
      if(edge.second==0){if(edge.first<0)return false;continue;}
      const double ratio=-edge.first/edge.second;
      if(edge.second>0)from=std::max(from,ratio);else to=std::min(to,ratio);
      if(from>to)return false;
    }
    return true;
  };
  if(on && (!symmetryInitialized_ || !visible())){
    const auto at=canvasDocumentPoint(viewport.center());
    const auto next=moveSymmetryCenter(center,SymmetryAxis::Center,{at.x,at.y},currentDocument().width(),currentDocument().height());
    if(next.x!=center.x || next.y!=center.y)currentDocument().setSymmetryCenter(next);
  }
  if(on)symmetryInitialized_=true;
  symmetryFlag(i)=on;persistedSymmetryAxes_=currentDocument().symmetryAxes;saveSymmetryPreferences();refresh();
}

void Editor::showSymmetryMenu(){
 const int originalLocale=runtimePreferences_.index("general.language.Select");const auto originalValues=runtimePreferences_.values;const auto originalDirectory=workspacePresetTestDirectory_;const auto originalColor=symmetryColor_;const int originalThickness=symmetryThickness_;const bool originalLocked=symmetryLocked_;
 struct RestoreSymmetryMenu{std::function<void()> fn;~RestoreSymmetryMenu(){fn();}} restore{[&]{if(smoke_)runtimePreferences_.values=originalValues;configurePreferencesLanguage(*this,assets_,originalLocale);if(smoke_){workspacePresetTestDirectory_=originalDirectory;symmetryColor_=originalColor;symmetryThickness_=originalThickness;symmetryLocked_=originalLocked;}}};
 if(smoke_){const auto dir=assets_.parent_path()/"symmetry-settings-test-owned"/std::to_string(GetTickCount64());std::filesystem::create_directories(dir);std::ofstream(dir/"test-owned.marker")<<"symmetry settings";workspacePresetTestDirectory_=dir;}
 const auto originalWindows=smoke_?display()->getWindows().size():0;
 for(int locale=0;locale<(smoke_?10:1);++locale){
  // The last smoke pass dismisses before creating any visible color editor.
  const bool unopenedColorCheck=smoke_&&locale==9;
  const int language=smoke_&&!unopenedColorCheck?locale:originalLocale;
  if(smoke_)runtimePreferences_.set("general.language.Select",std::to_string(language));
  configurePreferencesLanguage(*this,assets_,language);
  auto t=[this](const char32_t* key){return preferenceMessage(*this,key);};
  constexpr int gap=DialogLayout::gap,row=DialogLayout::rowStep;
  const int inset=menuPopupContentInsets(skin_).left();
  constexpr int thicknessWidth=48;
  const int menuRow=menuPopupRowHeight();
  const int menuHeight=2*inset+3*menuRow;
  const int detailsY=menuHeight-inset+DialogLayout::group;
  const int expandedHeight=detailsY+2*row+textControlHeight+inset;
  int width=font_.measure(t(U"toolOptions.symmetryAxisThickness"))+thicknessWidth+gap+2*inset;
  for(auto key:{U"toolOptions.resetSymmetryAxis",U"toolOptions.lockSymmetryAxis",U"toolOptions.unlockSymmetryAxis",U"toolOptions.adjustSymmetryAxis",U"toolOptions.symmetryAxisColor"})width=std::max(width,font_.measure(t(key))+32+2*inset);
  ToolPropertyPopup popup(skin_,font_,U"");
  popup.useMenuFrame();
  popup.setDisplay(display(),false);popup.setWantFocus(true);
  popup.setProperty(std::make_shared<ui::Property>("moonsprite.dialog.fixed-size"));
  popup.setClickBehavior(ui::PopupWindow::ClickBehavior::DoNothingOnClick);
  popup.setBounds(toolPopupBounds(symmetryButtons_[5],width,menuHeight));
  ui::TooltipManager tips;
  ColorEditorPopup colorEditor(font_,skin_,toolIcons_,(smoke_?*workspacePresetTestDirectory_:palettePreferencePath().parent_path())/"symmetry-color-size.txt");colorEditor.setClickBehavior(ui::PopupWindow::ClickBehavior::DoNothingOnClick);
  PixelButton *lock=nullptr,*color=nullptr,*adjust=nullptr;bool expanded=false;std::function<void()> sync;
  auto action=[&](std::u32string label,const char* icon,int y,std::function<void()> callback){auto button=new PixelButton(font_,skin_,std::move(label),std::move(callback));button->iconSkin=&toolIcons_;button->icon=icon;button->skinStyle="menu-row";popup.place(button,{inset,y,width-2*inset,menuRow});return button;};
  auto reset=action(t(U"toolOptions.resetSymmetryAxis"),"refresh",inset,[&]{currentDocument().setSymmetryCenter(defaultSymmetryCenter(currentDocument().width(),currentDocument().height()));refresh();popup.closeWindow(nullptr);});
  lock=action(U"","lock",inset+menuRow,[&]{symmetryLocked_=!symmetryLocked_;saveSymmetryPreferences();sync();});tips.addTooltipFor(lock,utf8Text(t(U"toolOptions.symmetryLockHint")));
  adjust=action(t(U"toolOptions.adjustSymmetryAxis"),"properties",inset+2*menuRow,[&]{expanded=!expanded;if(!expanded&&colorEditor.isVisible())colorEditor.closeWindow(nullptr);sync();});
  auto colorChanged=[&](Pixel value){symmetryColor_=value;saveSymmetryPreferences();sync();invalidateRect(canvasViewport());};
  color=new PixelButton(font_,skin_,U"",[&]{if(colorEditor.isVisible()){colorEditor.finishSampling();colorEditor.closeWindow(nullptr);return;}std::vector<Pixel> palette;for(const auto& entry:currentDocument().palette().entries)palette.push_back(entry.color);colorEditor.open(color->bounds(),bounds(),symmetryColor_,t(U"toolOptions.symmetryAxisColor"),palette,colorChanged,{});colorEditor.setClickBehavior(ui::PopupWindow::ClickBehavior::DoNothingOnClick);});color->colorRole=true;popup.place(color,{inset,detailsY,width-2*inset,textControlHeight});tips.addTooltipFor(color,utf8Text(t(U"toolOptions.symmetryAxisColor")));
  auto thicknessLabel=new PixelButton(font_,skin_,t(U"toolOptions.symmetryAxisThickness"),[]{});thicknessLabel->labelOnly=true;thicknessLabel->transparentLabel=true;popup.place(thicknessLabel,{inset,detailsY+row,width-2*inset-gap-thicknessWidth,textControlHeight});
  auto entry=new PixelEntry(font_,skin_);entry->numeric=true;entry->numericMinimum=1;entry->numericMaximum=8;entry->suffix=U"px";popup.place(entry,{width-inset-thicknessWidth,detailsY+row,thicknessWidth,textControlHeight});
  auto slider=new PixelSlider(font_,skin_);slider->minimum=1;slider->maximum=8;slider->percentage=false;popup.place(slider,{inset,detailsY+2*row,width-2*inset,textControlHeight});
  auto thicknessChanged=[&](int value){symmetryThickness_=std::clamp(value,1,8);saveSymmetryPreferences();sync();invalidateRect(canvasViewport());};
  auto commit=[&]{try{std::size_t used=0;const double value=std::stod(entry->text(),&used);if(used==entry->text().size()&&std::isfinite(value))thicknessChanged(int(std::floor(std::clamp(value,1.,8.)+.5)));else sync();}catch(...){sync();}};entry->Change.connect(commit);entry->blur=commit;entry->accept=commit;slider->changed=thicknessChanged;
  sync=[&]{lock->caption=t(symmetryLocked_?U"toolOptions.unlockSymmetryAxis":U"toolOptions.lockSymmetryAxis");lock->icon=symmetryLocked_?"lock":"unlock";adjust->active=expanded;color->swatch=symmetryColor_;color->caption=unicodeText(paletteHex(symmetryColor_));slider->value=symmetryThickness_;if(!entry->hasFocus())entry->setText(std::to_string(symmetryThickness_));for(ui::Widget* widget:std::array<ui::Widget*,4>{{color,thicknessLabel,entry,slider}})widget->setVisible(expanded);const auto frame=toolPopupBounds(symmetryButtons_[5],width,expanded?expandedHeight:menuHeight);if(frame!=popup.bounds())popup.setBounds(frame);popup.invalidate();};sync();
  // Legacy outside-click keeps the whole color editor exempt, while another
  // control in this menu closes only the editor. Both close on app blur.
  class Dismiss final:public ui::Widget{ToolPropertyPopup& popup_;ColorEditorPopup& editor_;PixelButton& trigger_;public:Dismiss(ToolPropertyPopup& p,ColorEditorPopup& e,PixelButton& t):ui::Widget(ui::kGenericWidget),popup_(p),editor_(e),trigger_(t){for(auto type:{ui::kMouseDownMessage,ui::kFocusLeaveMessage})ui::Manager::getDefault()->addMessageFilter(type,this);}~Dismiss(){for(auto type:{ui::kMouseDownMessage,ui::kFocusLeaveMessage})ui::Manager::getDefault()->removeMessageFilter(type,this);}bool onProcessMessage(ui::Message* msg)override{if(!popup_.parent()||!popup_.isVisible())return false;bool outside=false,inside=false;if(msg->type()==ui::kFocusLeaveMessage){auto focus=static_cast<ui::FocusMessage*>(msg);outside=!focus->newFocus()&&!ui::Manager::getDefault()->getFocus();}else if(msg->type()==ui::kMouseDownMessage){const auto point=static_cast<ui::MouseMessage*>(msg)->positionForDisplay(popup_.display());if(editor_.isVisible()&&editor_.bounds().contains(point))return false;inside=popup_.bounds().contains(point);outside=!inside;if(inside&&trigger_.bounds().contains(point))return false;}if((inside||outside)&&editor_.isVisible()){ui::KeyMessage escape(ui::kKeyDownMessage,ui::kKeyEsc,ui::kKeyNoneModifier,0,0);editor_.onProcessMessage(&escape);}if(outside)popup_.closeWindow(nullptr);return false;}} dismiss(popup,colorEditor,*color);
  bool verified=false;std::exception_ptr failure;ui::Timer verify(80,&popup);if(smoke_){verify.Tick.connect([&]{verify.stop();verified=true;try{if(unopenedColorCheck){popup.closeWindow(nullptr);return;}const auto pixels=currentDocument().canvasPixels();const auto history=currentDocument().historySize();if(font_.measure(thicknessLabel->caption)>thicknessLabel->bounds().w/uiScale)throw std::runtime_error("Symmetry thickness label overflow");for(auto button:{reset,lock,adjust})if(font_.measure(button->caption)+32>width-2*inset)throw std::runtime_error("Symmetry localized action overflow");adjust->Click();if(!color->isVisible()||!slider->isVisible())throw std::runtime_error("Symmetry settings expansion");const bool before=symmetryLocked_;lock->Click();if(symmetryLocked_==before||lock->caption!=t(symmetryLocked_?U"toolOptions.unlockSymmetryAxis":U"toolOptions.lockSymmetryAxis"))throw std::runtime_error("Symmetry lock binding/label");lock->Click();entry->setText("99");entry->Change();if(symmetryThickness_!=8)throw std::runtime_error("Symmetry thickness upper clamp");slider->changed(3);if(symmetryThickness_!=3||entry->text()!="3")throw std::runtime_error("Symmetry slider binding");color->Click();if(!colorEditor.isVisible())throw std::runtime_error("Symmetry color editor did not open");ui::MouseMessage childClick(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,colorEditor.bounds().center());childClick.setDisplay(colorEditor.display());dismiss.onProcessMessage(&childClick);if(!colorEditor.isVisible()||!popup.isVisible())throw std::runtime_error("Symmetry color child click closed parent");color->requestFocus();manager()->dispatchMessages();colorEditor.sampled(0x7f563412);if(symmetryColor_!=0x7f563412||color->swatch!=symmetryColor_)throw std::runtime_error("Symmetry color editor RGBA binding");colorEditor.closeWindow(nullptr);std::ifstream saved(*workspacePresetTestDirectory_/"symmetry.txt");bool axes[5],locked;int thickness;Pixel value;for(auto& axis:axes)saved>>axis;if(!(saved>>locked>>thickness>>value)||locked!=symmetryLocked_||thickness!=3||value!=symmetryColor_)throw std::runtime_error("Symmetry actual preference persistence");if(currentDocument().canvasPixels()!=pixels||currentDocument().historySize()!=history)throw std::runtime_error("Symmetry appearance changed artwork/history");manager()->invalidate();manager()->flushRedraw();manager()->dispatchMessages();manager()->flipAllDisplays();if(locale==0||locale==1||locale==4)writeSmokeFrame(popup.display()->nativeSurface().get(),assets_.parent_path()/("symmetry-settings-"+std::to_string(locale)+".bmp"));if(locale==0){reset->Click();const auto center=currentDocument().symmetryCenter(),expected=defaultSymmetryCenter(currentDocument().width(),currentDocument().height());if(center.x!=expected.x||center.y!=expected.y)throw std::runtime_error("Symmetry reset control");}else{ui::MouseMessage outside(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,popup.bounds().origin()-gfx::Point(2,2));outside.setDisplay(popup.display());dismiss.onProcessMessage(&outside);if(popup.parent())throw std::runtime_error("Symmetry outside click did not close menu");}}catch(...){failure=std::current_exception();colorEditor.closeWindow(nullptr);popup.closeWindow(nullptr);}});verify.start();}
  popup.openWindowInForeground();verify.stop();if(colorEditor.isVisible())colorEditor.closeWindow(nullptr);requestFocus();if(failure)std::rethrow_exception(failure);if(smoke_&&!verified)throw std::runtime_error("Symmetry settings verification did not execute");
 }
 if(smoke_&&display()->getWindows().size()!=originalWindows)
  throw std::runtime_error("Symmetry menu left a closed window registered");
}


std::optional<SymmetryAxis> Editor::symmetryHit(gfx::Point at,bool ctrl)const{
 if(!canvasViewport().contains(at))return {};const auto p=canvasDocumentPoint(at);const auto mode=tileRepeatIdentity_==currentDocument().identity()?currentView().tileRepeat:repeat::Mode::Off;
 return symmetryAxisHit({p.x,p.y},currentDocument().width(),currentDocument().height(),currentDocument().symmetryAxes,currentDocument().symmetryCenter(),canvasScale(),symmetryThickness_,symmetryLocked_,ctrl,mode);
}

void Editor::finishSymmetryDrag(bool cancel){if(!symmetryDragging_)return;if(!cancel)currentDocument().setSymmetryCenter(currentDocument().symmetryCenter());symmetryDragging_=false;if(hasCapture())releaseMouse();updateNavigationCursor();refresh();}

void Editor::useEyedropperTool(){if((currentDocument().active()&&!currentDocument().floating()) || selectionDragging_ || floatingDragging_ || shapeDragging_ || gradientDragging_ || gradientPending_ || fillDragging_ || eyedropperGesture_.active() || navigation_.zoomDragging_)return;currentDocument().commitFloatingPaste();cancelStroke();currentTools().liquifyTool=false;currentTools().liquifyReset.position.reset();currentTools().smoothTool=false;currentTools().airbrushTool=false;currentTools().rotateTool=false;currentTools().textTool=false;currentTools().moveTool=false;currentTools().selectionTool=currentTools().shapeTool=currentTools().gradientTool=currentTools().fillTool=currentTools().handTool=currentTools().eraser=currentTools().zoomTool=false;currentTools().eyedropperTool=true;currentPlayback().playing=false;layoutToolOptions();refresh();}

std::pair<std::uint64_t,std::uint64_t> eyedropperLensWorkCounts(const ui::Widget& owner){
 const auto work=std::dynamic_pointer_cast<EyedropperLensWork>(owner.getProperty("moonsprite.eyedropper-lens-work"));
 return work?std::make_pair(work->renders,work->reads):std::make_pair(std::uint64_t(0),std::uint64_t(0));
}

bool Editor::samplingPointerActive() const {
 const auto work=std::dynamic_pointer_cast<EyedropperLensWork>(getProperty("moonsprite.eyedropper-lens-work"));
 return eyedropperHeld_||paletteSamplingHeld_||eyedropperGesture_.active()||currentTools().eyedropperTool||(work&&work->quickActive&&work->quickOwner==currentDocument().identity());
}

void Editor::flushQuickEyedropperColor(){
 const auto work=std::dynamic_pointer_cast<EyedropperLensWork>(getProperty("moonsprite.eyedropper-lens-work"));
 if(!work||!work->quickColor)return;
 const auto color=*work->quickColor;work->quickColor.reset();
 if(work->quickOwner==currentDocument().identity()&&currentDocument().palette().primary!=color){setSharedColor(color,false);syncPaletteButtons();pickerPrimary_->swatch=currentDocument().displayPalette().primary;pickerSecondary_->swatch=currentDocument().displayPalette().secondary;pickerPrimary_->invalidate();pickerSecondary_->invalidate();for(auto button:{eyedropperForegroundButton_,eyedropperBackgroundButton_})if(button){button->swatch=button==eyedropperForegroundButton_?currentDocument().displayPalette().primary:currentDocument().displayPalette().secondary;button->invalidate();}colorPicker_->syncColors(currentDocument().displayPalette().primary,currentDocument().displayPalette().secondary);for(auto& picker:pickerColumns_)if(picker.picker)picker.picker->syncColors(currentDocument().displayPalette().primary,currentDocument().displayPalette().secondary);if(gradientPending_){gradientRequest_=true;gradientTick();}}
}

bool Editor::processQuickEyedropper(ui::Message* msg){
 auto work=std::dynamic_pointer_cast<EyedropperLensWork>(getProperty("moonsprite.eyedropper-lens-work"));
 const auto key=dynamic_cast<ui::KeyMessage*>(msg);
 const bool down=msg->type()==ui::kKeyDownMessage,up=msg->type()==ui::kKeyUpMessage;
 const bool enabled=runtimePreferences_.flag("tools.eyedropperQuickSelect");
 auto clear=[&](bool suppressed){
  work->quickActive=false;work->quickSuppressed=suppressed;work->quickOriginal.reset();work->quickColor.reset();
  if(!eyedropperGesture_.active()){work->pending=false;eyedropperLensSurface_.reset();invalidateRect(canvasViewport());}
  refreshCanvasPointerFeedback();updateNavigationCursor();
 };
 // Legacy blur/focus cancels transient sampling without restoring the color.
 if(work&&(work->quickOwner!=currentDocument().identity()||!enabled||
    msg->type()==ui::kFocusLeaveMessage||msg->type()==ui::kFocusEnterMessage)){
  if(work->quickActive||work->quickSuppressed)clear(false);
 }
 const bool matched=key&&shortcuts::matches(shortcutBindings_,"tool.eyedropper.quick",shortcuts::keyboardText(*key));
 if(work&&down&&work->quickActive&&!matched){
  const auto original=work->quickOriginal;clear(true);
  if(original&&currentDocument().palette().primary!=*original){setSharedColor(*original,false);refresh();}
 }
 if(work&&down&&key->scancode()==ui::kKeyAlt&&!key->repeat())work->quickSuppressed=false;
 if(work&&up&&work->quickActive){
  auto released=shortcuts::keyboardKey(*key);
  switch(key->scancode()){
   case ui::kKeyAlt:case ui::kKeyAltGr:released="Alt";break;
   case ui::kKeyLControl:case ui::kKeyRControl:released="Ctrl";break;
   case ui::kKeyLShift:case ui::kKeyRShift:released="Shift";break;
   case ui::kKeyLWin:case ui::kKeyRWin:case ui::kKeyCommand:released="Win";break;
   default:break;
  }
  bool ends=false;
  for(const auto& binding:shortcuts::forId(shortcutBindings_,"tool.eyedropper.quick")){
   std::istringstream parts(shortcuts::normalize(binding));std::string part;
   while(std::getline(parts,part,'+'))if(shortcuts::lower(part)==shortcuts::lower(released))ends=true;
  }
  if(ends){flushQuickEyedropperColor();clear(false);return false;}
 }
 // Chord rollback runs before the text/modal gate, as in the legacy keyboard
 // dispatcher; a focused field must not retain a provisional foreground color.
 if(work&&shortcutInputBlocked()&&(work->quickActive||work->quickSuppressed))clear(false);
 if(!enabled||msg->fromFilter())return false;
 const auto mouse=dynamic_cast<ui::MouseMessage*>(msg);
 if(work&&work->quickActive&&mouse&&msg->type()==ui::kMouseDownMessage&&
    (mouse->left()||mouse->right())&&canvasOwnsPointer(mouse->position())){
  // sampleAtPoint begins a separate captured gesture, with its own previous
  // color; keep the quick original available for a subsequent chord rollback.
  flushQuickEyedropperColor();work->pending=false;eyedropperLensSurface_.reset();
 }
 const bool moving=msg->type()==ui::kMouseMoveMessage&&work&&work->quickActive;
 if(!moving&&!(down&&matched))return false;
 const auto pointer=moving?std::optional<gfx::Point>{mouse->position()}:paletteMousePosition_;
 const bool visible=pointer&&canvasOwnsPointer(*pointer);
 const bool sizing=modifierBrushSupported()&&moveModifierHeld("brushSizeAdjust",*msg);
 const bool blocked=(work&&work->quickSuppressed)||currentTools().moveTool||currentPlayback().playing||currentView().freeTransform||bool(canvasResizePreview_);
 const bool dragging=CanvasReferenceController::dragging(*this)||historyGestureBusy()||eyedropperGesture_.active()||moveDragging_||rotationDragging_||drawingAnchorDragging_||selectionPivotDragging_||symmetryDragging_||navigation_.pan_.active||currentDocument().freeTilePlacementActive();
 if(!shouldQuickSelectEyedropper({enabled,true,key&&key->repeat(),visible,documentOpen_&&!homeOpen_,dragging,spaceHeld_,sizing,blocked,shortcutInputBlocked()}))return false;
 if(!work){work=std::make_shared<EyedropperLensWork>();setProperty(work);}
 work->quickActive=true;work->quickOwner=currentDocument().identity();
 // Quick hover samples RGBA, including transparent space outside finite repeats.
 auto at=canvasDocumentPoint(*pointer);
 if(tileRepeatIdentity_==currentDocument().identity()&&currentView().tileRepeat!=repeat::Mode::Off)
  if(const auto local=repeat::map({at.x,at.y},currentDocument().width(),currentDocument().height(),currentView().tileRepeat))at={local->local.x,local->local.y};
 const auto referenceColor=CanvasReferenceController::sample(*this,*pointer);
 const auto color=referenceColor?*referenceColor:sampleEyedropper(currentDocument(),int(std::floor(at.x)),int(std::floor(at.y)),eyedropperSource_);
 if(!work->quickOriginal)work->quickOriginal=currentDocument().palette().primary;
 updateEyedropperLens(*pointer,color);
 work->quickColor=color;
 if(down)flushQuickEyedropperColor();
 else if(!eyedropperLensEnabled_)NativePointerFrame::queue(*this,[this]{flushQuickEyedropperColor();});
 updateNavigationCursor();return true;
}

void Editor::smokeQuickEyedropper(){
 const auto preferences=runtimePreferences_.values;
 const auto bindings=shortcutBindings_;
 const bool locked=paletteLocked_,lens=eyedropperLensEnabled_;
 auto work=std::dynamic_pointer_cast<EyedropperLensWork>(getProperty("moonsprite.eyedropper-lens-work"));
 if(!work){work=std::make_shared<EyedropperLensWork>();setProperty(work);}
 struct Restore{std::function<void()> fn;~Restore(){fn();}}restore{[&]{
  work->quickActive=work->quickSuppressed=work->pending=false;work->quickOriginal.reset();work->quickColor.reset();
  eyedropperLensSurface_.reset();runtimePreferences_.values=preferences;shortcutBindings_=bindings;
  paletteLocked_=locked;eyedropperLensEnabled_=lens;moveHeldKeys_.clear();eyedropperHeld_=spaceHeld_=false;
 }};
 auto check=[](bool ok,const char* why){if(!ok)throw std::runtime_error(why);};
 replaceDocumentForSmoke(Document(8,8));homeOpen_=false;documentOpen_=true;pending_=Pending::None;
 runShortcutCommand("tool.pencil");paletteLocked_=true;eyedropperLensEnabled_=true;
 currentDocument().beginStroke({2,2},0x80443322);currentDocument().commitStroke();
 currentDocument().beginStroke({3,2},0xffabcdef);currentDocument().commitStroke();currentDocument().markSaved();
 refresh();fitCanvas();currentView().zoom=4;const auto area=canvasViewport();currentView().canvas={area.center().x-32,area.center().y-32,64,64};refresh();requestFocus();
 shortcutBindings_.clear();shortcutBindings_["tool.eyedropper.quick"]={"F8"};
 auto at=[&](double x,double y){return canvasDocumentToDisplay({x+.25,y+.25});};
 auto key=[&](ui::MessageType type,ui::KeyScancode code=ui::kKeyF8,ui::KeyModifiers modifiers=ui::kKeyNoneModifier,int repeat=0){ui::KeyMessage event(type,code,modifiers,0,repeat);onProcessMessage(&event);};
 auto hover=[&](double x,double y){const auto p=at(x,y);updatePaletteMouse(p);ui::MouseMessage event(ui::kMouseMoveMessage,os::PointerType::Mouse,ui::kButtonNone,ui::kKeyNoneModifier,p);onProcessMessage(&event);};
 auto flush=[&]{auto target=os::instance()->makeRgbaSurface(bounds().w,bounds().h);ui::Graphics g(target);paintEyedropperLens(g);};
 auto resetColor=[&]{setSharedColor(0xff102030,false);};
 const auto pixels=currentDocument().pixels();const auto history=currentDocument().historySize(),revision=currentDocument().contentRevision();
 const auto palette=currentDocument().palette().entries;const auto recent=recentColors_.values();
 runtimePreferences_.set("tools.eyedropperQuickSelect","false");resetColor();hover(2,2);key(ui::kKeyDownMessage);key(ui::kKeyUpMessage);
 check(!work->quickActive&&currentDocument().palette().primary==0xff102030,"Quick eyedropper default disabled");
 runtimePreferences_.set("tools.eyedropperQuickSelect","true");
 check(preferenceRowEnabled(preferences::RuntimeSettings::item("tools.eyedropperQuickSelect")),"Quick eyedropper preference enabled");
 key(ui::kKeyDownMessage);check(work->quickActive&&!eyedropperGesture_.active()&&!hasCapture()&&currentDocument().palette().primary==0x80443322&&eyedropperLensSurface_&&eyedropperLensPrevious_==0xff102030,"Quick eyedropper first key samples alpha with original lens and no capture");
 const auto count=eyedropperLensWorkCounts(*this);key(ui::kKeyDownMessage,ui::kKeyF8,ui::kKeyNoneModifier,1);
 check(eyedropperLensWorkCounts(*this)==count,"Quick eyedropper repeat is ignored");
 hover(3,2);check(work->quickColor==0xffabcdef&&currentDocument().palette().primary==0x80443322,"Quick hover queues color until paint");flush();
 check(currentDocument().palette().primary==0xffabcdef&&eyedropperLensPrevious_==0xff102030,"Quick hover flush keeps original color");
 hover(4,2);key(ui::kKeyUpMessage);
 check(!work->quickActive&&!work->quickColor&&!eyedropperLensSurface_&&currentDocument().palette().primary==0,"Quick release flushes last transparent sample and clears lens");
 resetColor();hover(2,2);key(ui::kKeyDownMessage);hover(3,2);
 ui::KeyMessage chord(ui::kKeyDownMessage,ui::kKeyLControl,ui::kKeyCtrlModifier,0,0);chord.setFromFilter(true);processQuickEyedropper(&chord);
 check(!work->quickActive&&work->quickSuppressed&&!work->quickColor&&!eyedropperLensSurface_&&currentDocument().palette().primary==0xff102030,"Filtered chord cancels pending color and restores original");
 key(ui::kKeyUpMessage);hover(3,2);key(ui::kKeyDownMessage);
 check(!work->quickActive&&currentDocument().palette().primary==0xff102030,"Custom binding retains legacy suppression until Alt/focus reset");key(ui::kKeyUpMessage);
 ui::FocusMessage focus(ui::kFocusEnterMessage,this,this);processQuickEyedropper(&focus);
 key(ui::kKeyDownMessage);check(work->quickActive,"Focus reset permits quick eyedropper");
 ui::FocusMessage blur(ui::kFocusLeaveMessage,nullptr,this);processQuickEyedropper(&blur);
 check(!work->quickActive&&!eyedropperLensSurface_&&currentDocument().palette().primary==0xffabcdef,"Blur clears quick state without restoring color");key(ui::kKeyUpMessage);
 // Every contextual gate exercises the actual editor key route.
 for(int gate=0;gate<7;++gate){resetColor();hover(2,2);
  if(gate==0)currentTools().moveTool=true;
  if(gate==1)currentPlayback().playing=true;
  if(gate==2)currentView().freeTransform=true;
  if(gate==3)canvasResizePreview_=std::array<int,4>{0,0,8,8};
  // Exercise a real active stroke without introducing a preview mutation into
  // the sampling-isolation baseline (contentRevision is monotonic on cancel).
  if(gate==4)currentDocument().beginStroke({1,1},0xff010203,{},nullptr,0,nullptr,false);
  if(gate==5){
   // A preceding eyedropper fixture scrolls its option row. Bring the real
   // pencil entry into its registered viewport before asserting text focus.
   if(const auto viewport=scrollViewports_.find(brushSizeInput_);viewport!=scrollViewports_.end()){
    toolRowScroll_+=brushSizeInput_->bounds().center().x-viewport->second.center().x;layoutToolOptions();
   }
   brushSizeInput_->requestFocus();check(brushSizeInput_->hasFocus(),"Quick eyedropper text-entry gate fixture focus");
  }
  if(gate==6)updatePaletteMouse({});
  key(ui::kKeyDownMessage);check(!work->quickActive&&currentDocument().palette().primary==0xff102030,("Quick eyedropper context gate="+std::to_string(gate)).c_str());key(ui::kKeyUpMessage);
  currentTools().moveTool=false;currentPlayback().playing=false;currentView().freeTransform=false;canvasResizePreview_.reset();
  if(gate==4)currentDocument().cancelStroke();requestFocus();
 }
 // Legacy sampling cursor belongs to the canvas viewport, including its empty surroundings.
 {const bool eyedropper=currentTools().eyedropperTool;currentTools().eyedropperTool=true;
  for(double angle:{0.,31.}){setViewRotation(angle);
   check(std::string(cursorAt(at(2,2)))=="eyedropper","Selected eyedropper missing inside rotated image");
   check(std::string(cursorAt(at(-2,-2)))=="eyedropper","Legacy eyedropper missing in canvas viewport margin");
   check(std::string(cursorAt({bounds().x+2,bounds().y+2}))!="eyedropper","Eyedropper escapes canvas viewport into UI");
  }
  setViewRotation(0);currentTools().eyedropperTool=eyedropper;
 }
 // Configured modifier chord: either constituent releases the gesture.
 shortcutBindings_["tool.eyedropper.quick"]={"Ctrl+F8"};hover(2,2);key(ui::kKeyDownMessage,ui::kKeyF8,ui::kKeyCtrlModifier);
 check(work->quickActive&&currentDocument().palette().primary==0x80443322,"Configured modified quick binding");
 hover(3,2);key(ui::kKeyUpMessage,ui::kKeyLControl);
 check(!work->quickActive&&currentDocument().palette().primary==0xffabcdef,"Modifier release commits pending sample");key(ui::kKeyUpMessage);
 shortcutBindings_["tool.eyedropper.quick"]={"Alt"};resetColor();hover(2,2);key(ui::kKeyDownMessage,ui::kKeyAlt,ui::kKeyAltModifier);
 check(work->quickActive&&eyedropperHeld_,"Default Alt quick select starts");
 // Timer messages have no keyboard modifier payload. Stationary Alt must not
 // oscillate between the painting cursor and sampling cursor on each tick.
 for(int tick=0;tick<20;++tick){ui::Message idle(ui::kTimerMessage);syncShortcutTools(idle);check(eyedropperHeld_&&samplingPointerActive()&&std::string(cursorAt(*paletteMousePosition_))=="eyedropper"&&!paintingPointerPlan(*paletteMousePosition_,"pencil-black").visible,"Stationary Alt lost cursor ownership on timer tick");}

 {const bool held=eyedropperHeld_,rotate=currentTools().rotateTool;eyedropperHeld_=false;currentTools().rotateTool=true;
  check(samplingPointerActive()&&std::string(cursorAt(*paletteMousePosition_))=="eyedropper"&&!paintingPointerPlan(*paletteMousePosition_,"crosshair").visible&&!selectionPointerVisible(*paletteMousePosition_),"Quick sampling exclusively owns cursor while temporary tool state is syncing");
  currentTools().rotateTool=rotate;eyedropperHeld_=held;
 }

 key(ui::kKeyDownMessage,ui::kKeyLControl,ui::KeyModifiers(ui::kKeyCtrlModifier|ui::kKeyAltModifier));key(ui::kKeyUpMessage,ui::kKeyLControl,ui::kKeyAltModifier);key(ui::kKeyUpMessage,ui::kKeyAlt);
 check(work->quickSuppressed&&currentDocument().palette().primary==0xff102030,"Alt chord rollback stays suppressed");
 key(ui::kKeyDownMessage,ui::kKeyAlt,ui::kKeyAltModifier);check(work->quickActive,"Fresh Alt press resets suppression");key(ui::kKeyUpMessage,ui::kKeyAlt);
 // Same source/mask/repeat readers as click sampling, without tile-resource selection.
 shortcutBindings_["tool.eyedropper.quick"]={"F8"};
 for(const auto source:{EyedropperSource::CurrentLayer,EyedropperSource::Composite}){
  eyedropperSource_=source;hover(2,2);key(ui::kKeyDownMessage);check(currentDocument().palette().primary==sampleEyedropper(currentDocument(),2,2,source),"Quick source reader");key(ui::kKeyUpMessage);
 }
 tileRepeatIdentity_=currentDocument().identity();currentView().tileRepeat=repeat::Mode::Both;
 hover(10,2);key(ui::kKeyDownMessage);check(currentDocument().palette().primary==0x80443322,"Quick finite repeat local point");hover(26,2);key(ui::kKeyUpMessage);
 check(currentDocument().palette().primary==0,"Quick outside finite repeat samples transparent");currentView().tileRepeat=repeat::Mode::Off;
 check(currentDocument().pixels()==pixels,"Quick sampling preserves artwork pixels");
 check(currentDocument().historySize()==history&&currentDocument().contentRevision()==revision&&!currentDocument().dirty(),"Quick sampling preserves artwork history/revision/dirty state");
 check(currentDocument().palette().entries.size()==palette.size()&&recentColors_.values()==recent&&!currentTools().eyedropperTool,"Quick sampling preserves palette count/recent/tool");
 // Queued color delivery is independent of whether the lens is displayed.
 eyedropperLensEnabled_=false;resetColor();hover(2,2);key(ui::kKeyDownMessage);hover(3,2);flush();
 check(work->quickActive&&!eyedropperLensSurface_&&currentDocument().palette().primary==0xffabcdef,"Quick sampling flushes with magnifier disabled");key(ui::kKeyUpMessage);eyedropperLensEnabled_=true;
 // Mouse sampling owns a new original color while Alt hover keeps its rollback
 // original; release returns to quick hover without finishing the selected tool.
 shortcutBindings_["tool.eyedropper.quick"]={"Alt"};resetColor();hover(2,2);key(ui::kKeyDownMessage,ui::kKeyAlt,ui::kKeyAltModifier);hover(3,2);
 auto pointer=[&](ui::MessageType type,double x,double y){ui::MouseMessage event(type,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyAltModifier,at(x,y));onProcessMessage(&event);};
 pointer(ui::kMouseDownMessage,2,2);
 check(eyedropperGesture_.active()&&work->quickActive&&eyedropperLensPrevious_==0xffabcdef&&currentDocument().palette().primary==0x80443322,"Quick hover transitions to captured mouse sampling with its own original");
 pointer(ui::kMouseUpMessage,2,2);hover(3,2);flush();
 check(!eyedropperGesture_.active()&&work->quickActive&&eyedropperLensPrevious_==0xff102030&&currentDocument().palette().primary==0xffabcdef,"Mouse release resumes quick hover and its original");key(ui::kKeyUpMessage,ui::kKeyAlt);
 shortcutBindings_["tool.eyedropper.quick"]={"F8"};
 // A queued sample cannot reach the next document or restore its old original.
 hover(2,2);key(ui::kKeyDownMessage);hover(3,2);replaceDocumentForSmoke(Document(8,8));setSharedColor(0xff556677,false);flush();
 check(currentDocument().palette().primary==0xff556677,"Quick queued sample respects document identity");key(ui::kKeyUpMessage);
 check(!work->quickActive&&!work->quickOriginal&&!work->quickColor,"Quick document switch clears transient state");
}

static gfx::Rect lensDamage(gfx::Point pointer,gfx::Rect viewport,int index){const double scales[]{.5,.75,1,1.25};const int size=int(128*scales[std::clamp(index,0,3)])*uiScale;const auto p=eyedropper_lens::position({double(pointer.x-viewport.x),double(pointer.y-viewport.y)},{double(viewport.w),double(viewport.h)},size);gfx::Rect r(viewport.x+int(std::floor(p.x)),viewport.y+int(std::floor(p.y)),size,size);r.enlarge(12*uiScale);return r&viewport;}
void Editor::updateEyedropperLens(gfx::Point pointer,Pixel sampled) {

    auto work=std::dynamic_pointer_cast<EyedropperLensWork>(getProperty("moonsprite.eyedropper-lens-work"));
    if(!work){work=std::make_shared<EyedropperLensWork>();setProperty(work);}
    if(!eyedropperLensEnabled_){work->pending=false;eyedropperLensSurface_.reset();return;}
    if(tileRepeatIdentity_==currentDocument().identity()&&currentView().tileRepeat!=repeat::Mode::Off){const auto at=canvasDocumentPoint(pointer);if(!repeat::map({at.x,at.y},currentDocument().width(),currentDocument().height(),currentView().tileRepeat)&&!work->quickActive)return;}
    // First preview remains immediate; subsequent pointer bursts render once at paint.
    if(!work->rendering&&!eyedropperLensSurface_)invalidateRect(lensDamage(pointer,canvasViewport(),eyedropperLensSize_));
    if(!work->rendering&&eyedropperLensSurface_){invalidateRect(lensDamage(eyedropperLensPointer_,canvasViewport(),eyedropperLensSize_));work->pointer=pointer;work->sampled=sampled;work->pending=true;invalidateRect(lensDamage(pointer,canvasViewport(),eyedropperLensSize_));return;}
    work->pending=false;

    if(!eyedropperLensSurface_)eyedropperLensPrevious_=work->quickActive&&!eyedropperGesture_.active()&&work->quickOriginal?*work->quickOriginal:eyedropperGesture_.secondary()?currentDocument().palette().secondary:currentDocument().palette().primary;

    eyedropperLensPointer_=pointer;

    auto at=canvasDocumentPoint(pointer);
    if(tileRepeatIdentity_==currentDocument().identity()&&currentView().tileRepeat!=repeat::Mode::Off){
      const auto mapped=repeat::map({at.x,at.y},currentDocument().width(),currentDocument().height(),currentView().tileRepeat);
      if(!mapped&&!work->quickActive)return;
      if(mapped)at={mapped->local.x,mapped->local.y};
      sampled=sampleEyedropper(currentDocument(),int(std::floor(at.x)),int(std::floor(at.y)),eyedropperSource_);
    }
    const double px=at.x,py=at.y;

    const int sx=int(std::floor(px))-12,sy=int(std::floor(py))-12;

    if(!work->cached||work->identity!=currentDocument().identity()||work->revision!=currentDocument().revision()||work->previewRevision!=currentDocument().gradientRevision()||work->frame!=currentDocument().frame().id||work->layer!=currentDocument().layer().id||work->mask!=currentDocument().activeMaskId()||work->source!=eyedropperSource_||work->x!=sx||work->y!=sy){
      auto pixels=renderEyedropperRegion(currentDocument(),{sx,sy,25,25},eyedropperSource_);
      work->pixels=std::move(pixels);work->identity=currentDocument().identity();work->revision=currentDocument().revision();work->previewRevision=currentDocument().gradientRevision();work->frame=currentDocument().frame().id;work->layer=currentDocument().layer().id;work->mask=currentDocument().activeMaskId();work->source=eyedropperSource_;work->x=sx;work->y=sy;work->cached=true;++work->reads;
    }
    const auto& pixels=work->pixels;++work->renders;

    // CSS 256/204 becomes logical 128/102; native view.zoom is logical,
    // so convert it to CSS pixels before applying relative magnification.
    std::vector<Pixel> displayPixels(pixels.size());
    for(int y=0;y<25;++y)for(int x=0;x<25;++x){
      const auto c=checkerboard_.at(sx+x,sy+y);
      const Pixel bg=Pixel(gfx::getr(c)|(gfx::getg(c)<<8)|(gfx::getb(c)<<16)|0xff000000);
      displayPixels[y*25+x]=eyedropper_lens::over(bg,pixels[y*25+x]);
    }
    // Native themes expose a subset of legacy seed colors. Match darkestSeed
    // using their existing equivalents, including user skin overrides.
    Pixel ink=0;double darkest=1e9;
    for(const auto key:{"background","panel","button","border","text","muted","accent"}){
      const auto c=skin_[key];const Pixel p=Pixel(gfx::getr(c)|(gfx::getg(c)<<8)|(gfx::getb(c)<<16)|(gfx::geta(c)<<24));
      if(eyedropper_lens::themeLuminance(p)<darkest){ink=p;darkest=eyedropper_lens::themeLuminance(p);}
    }
    const eyedropper_lens::Field field{displayPixels,{px,py},sx,sy,currentView().zoom*2,currentView().rotation,runtimePreferences_.flag("tools.eyedropperMagnifierDistortionEnabled")};
    const auto& pointerBitmap=*eyedropperLensPointers_[eyedropper_lens::luminance(sampled)<145?1:0].bitmap;
    const auto shell=eyedropper_lens::shell(field,{eyedropperLensMasks_[0].bitmap.get(),eyedropperLensMasks_[1].bitmap.get(),eyedropperLensMasks_[2].bitmap.get(),eyedropperLensMasks_[3].bitmap.get()},pointerBitmap,sampled,eyedropperLensPrevious_,ink,runtimePreferences_.index("tools.eyedropperMagnifierStyle.Select")==1);
    if(!eyedropperLensSurface_)eyedropperLensSurface_=os::instance()->makeRgbaSurface(128,128);
    os::SurfaceLock lock(eyedropperLensSurface_.get());
    for(int y=0;y<128;++y)for(int x=0;x<128;++x){const auto c=shell[y*128+x];eyedropperLensSurface_->putPixel(gfx::rgba(c&255,(c>>8)&255,(c>>16)&255,c>>24),x,y);}

  }

void Editor::paintEyedropperLens(ui::Graphics& g) {

    flushQuickEyedropperColor();
    const auto quick=std::dynamic_pointer_cast<EyedropperLensWork>(getProperty("moonsprite.eyedropper-lens-work"));
    const bool quickVisible=quick&&quick->quickActive&&quick->quickOwner==currentDocument().identity()&&paletteMousePosition_&&canvasOwnsPointer(*paletteMousePosition_);
    if((!eyedropperGesture_.active()&&!quickVisible) || !eyedropperLensSurface_)return;
    if(auto work=std::dynamic_pointer_cast<EyedropperLensWork>(getProperty("moonsprite.eyedropper-lens-work"));work&&work->pending){
      work->rendering=true;
      try{updateEyedropperLens(work->pointer,work->sampled);}catch(...){work->rendering=false;throw;}
      work->rendering=false;
    }

    UiPaintScale scale(g);auto viewport=uiLogical(canvasViewport());viewport.offset(-bounds().x/uiScale,-bounds().y/uiScale);

    const double lensSizes[]{.5,.75,1,1.25};const int size=int(128*lensSizes[eyedropperLensSize_]);const gfx::Point pointer((eyedropperLensPointer_.x-bounds().x)/uiScale,(eyedropperLensPointer_.y-bounds().y)/uiScale);

    const auto placement=eyedropper_lens::position({double(pointer.x-viewport.x)*2,double(pointer.y-viewport.y)*2},{double(viewport.w)*2,double(viewport.h)*2},size*2);
    const int x=viewport.x+int(std::floor(placement.x/2)),y=viewport.y+int(std::floor(placement.y/2));

    ui::Paint composite;composite.blendMode(os::BlendMode::SrcOver);
    // Legacy drop-shadow(3px 4px 4px): CSS blur radius is twice sigma.
    const bool dark=gfx::getr(skin_["background"])*.2126+gfx::getg(skin_["background"])*.7152+gfx::getb(skin_["background"])*.0722<gfx::getr(skin_["text"])*.2126+gfx::getg(skin_["text"])*.7152+gfx::getb(skin_["text"])*.0722;
    const float factor=float(lensSizes[eyedropperLensSize_]);
    composite.skPaint().setImageFilter(SkImageFilters::DropShadow(1.5f*factor,2*factor,factor,factor,dark?SkColorSetARGB(158,0,0,0):SkColorSetARGB(82,24,32,43),nullptr));
    g.saveClip();g.clipRect(viewport);g.drawSurface(eyedropperLensSurface_.get(),gfx::Rect(0,0,128,128),gfx::Rect(x,y,size,size),os::Sampling(),&composite);g.restoreClip();

  }

bool Editor::processColorEditorCanvasSampling(ui::Message* msg){
  auto target=colorEditorSamplingTarget_;
  if(!colorEditorSampling_||!target)return false;
  auto finish=[&]{target->finishSampling();};
  if(currentDocument().identity()!=colorEditorSamplingIdentity_){finish();return false;}
  if(msg->type()==ui::kKeyDownMessage){
    if(static_cast<ui::KeyMessage*>(msg)->scancode()==ui::kKeyEsc){finish();return true;}
    return false;
  }
  if(msg->type()==ui::kFocusLeaveMessage){
    const auto focus=static_cast<ui::FocusMessage*>(msg);
    if(!focus->newFocus()){finish();return false;}
    return false;
  }
  const auto mouse=dynamic_cast<ui::MouseMessage*>(msg);if(!mouse)return false;
  if(eyedropperGesture_.active()&&msg->type()==ui::kMouseMoveMessage&&mouse->display()&&routeNativeCanvasColorSampling(mouse->screenPosition()))return true;
  const auto point=mouse->positionForDisplay(display());
  const bool active=eyedropperGesture_.active();
  // A captured drag can finish over its source popup or outside the canvas.
  if(active&&msg->type()==ui::kMouseUpMessage){if(mouse->button()==strokeButton_||mouse->button()==ui::kButtonNone){publishNativeOperation(*this,"color.sampled",currentDocument().identity());finishEyedropper();return true;}return true;}
  if(target->bounds().contains(mouse->positionForDisplay(target->display())))return false;
  if(!active&&!canvasViewport().contains(point))return false;
  try{
    if(msg->type()==ui::kMouseDownMessage){
      if(!mouse->left()&&!mouse->right())return false;
      if(!active){strokeButton_=mouse->button();eyedropperGesture_.begin(mouse->right(),false);target->captureMouse();beginCrossCanvasSampling();}
    }else if(msg->type()==ui::kMouseUpMessage){
      if(active&&(mouse->button()==strokeButton_||mouse->button()==ui::kButtonNone)){publishNativeOperation(*this,"color.sampled",currentDocument().identity());finishEyedropper();return true;}
      return active;
    }else if(msg->type()!=ui::kMouseMoveMessage)return false;
    if(eyedropperGesture_.active()&&canvasViewport().contains(point)){
      const auto p=transformCanvasPoint(point);const Point at{int(std::floor(p.x)),int(std::floor(p.y))};
      const auto color=CanvasReferenceController::sample(*this,point).value_or(sampleEyedropper(currentDocument(),at.x,at.y,eyedropperSource_));
      updateEyedropperLens(point,color);sampleEyedropperAt(at,point);
      // Lua onCommit can synchronously disable the picker and end sampling.
      // The already sampled press must still be consumed after tool restore.
      return true;
    }
    return eyedropperGesture_.active();
  }catch(const std::exception& e){finish();status_=U"渐变色标采色失败："+unicodeText(e.what());invalidate();return true;}
}

void Editor::beginCrossCanvasSampling(){
  const auto identity=currentDocument().identity();
  beginNativeCanvasColorSampling(*this,[this,identity](Pixel color,gfx::Point screen){
    if(identity!=currentDocument().identity()||!eyedropperGesture_.active())return;
    eyedropperGesture_.sample(color);
    setSharedColor(color,eyedropperGesture_.secondary());
    if(colorEditorSampling_&&colorEditorSamplingTarget_)colorEditorSamplingTarget_->sampled(color);
    if(replaceSampling_>=0)changeReplaceColor(replaceSampling_,color,true);
    // Legacy cross-stage callback passes target color and client position to
    // the source document magnifier; it does not replace the lens reader.
    if(display())updateEyedropperLens(display()->nativeWindow()->pointFromScreen(screen),color);
    refresh();
  });
}

void Editor::syncCrossCanvasIntent(){
  if(colorEditorSampling_&&colorEditorSamplingTarget_&&(!documentOpen_||homeOpen_||currentDocument().identity()!=colorEditorSamplingIdentity_||!currentTools().eyedropperTool))colorEditorSamplingTarget_->finishSampling();
  const bool enabled=documentOpen_&&!homeOpen_&&currentTools().eyedropperTool;
  const auto identity=currentDocument().identity();
  syncNativeCanvasColorIntent(*this,enabled,[this,identity](Pixel color,gfx::Point,bool secondary){
    if(identity!=currentDocument().identity())return;
    // Intent clicks publish color/completion without starting a captured drag
    // or switching the source document/tool (useCanvasColorSampling).
    setSharedColor(color,secondary);
    publishNativeOperation(*this,"color.sampled",currentDocument().identity());
    if(colorEditorSampling_&&colorEditorSamplingTarget_){colorEditorSamplingTarget_->sampled(color);colorEditorSamplingTarget_->finishSampling();}
    if(replaceSampling_>=0){changeReplaceColor(replaceSampling_,color,true);finishReplaceSampling();}
    refresh();
  });
}

bool Editor::processCrossCanvasIntent(const ui::MouseMessage& mouse){
  if(!mouse.display()||mouse.middle()||(!mouse.left()&&!mouse.right()))return false;
  const bool navigation=mouse.left()&&(currentPlayback().playing||mouse.ctrlPressed()||mouse.cmdPressed()||spaceHeld_||currentTools().handTool||currentTools().zoomTool||currentTools().rotateTool);
  return !navigation&&routeNativeCanvasColorIntent(mouse.screenPosition(),mouse.right());
}

void Editor::sampleEyedropperAt(Point p,std::optional<gfx::Point> displayPoint){
 try{
  const auto reference=displayPoint?CanvasReferenceController::sample(*this,*displayPoint):std::optional<Pixel>{};
  if(!reference&&tileRepeatIdentity_==currentDocument().identity()&&currentView().tileRepeat!=repeat::Mode::Off){const auto mapped=repeat::map({double(p.x),double(p.y)},currentDocument().width(),currentDocument().height(),currentView().tileRepeat);if(!mapped)return;p={int(mapped->local.x),int(mapped->local.y)};}
  const auto color=reference?*reference:sampleEyedropper(currentDocument(),p.x,p.y,eyedropperSource_);
  eyedropperGesture_.sample(color);setSharedColor(color,eyedropperGesture_.secondary());if(colorEditorSampling_&&colorEditorSamplingTarget_)colorEditorSamplingTarget_->sampled(color);
  if(replaceSampling_>=0){changeReplaceColor(replaceSampling_,color,true);refresh();}else{syncPaletteButtons();pickerPrimary_->swatch=currentDocument().displayPalette().primary;pickerSecondary_->swatch=currentDocument().displayPalette().secondary;pickerPrimary_->invalidate();pickerSecondary_->invalidate();for(auto button:{eyedropperForegroundButton_,eyedropperBackgroundButton_})if(button){button->swatch=button==eyedropperForegroundButton_?currentDocument().displayPalette().primary:currentDocument().displayPalette().secondary;button->invalidate();}colorPicker_->syncColors(currentDocument().displayPalette().primary,currentDocument().displayPalette().secondary);for(auto& picker:pickerColumns_)if(picker.picker)picker.picker->syncColors(currentDocument().displayPalette().primary,currentDocument().displayPalette().secondary);if(gradientPending_){gradientRequest_=true;gradientTick();}}
 }catch(const std::exception& e){status_=U"采色失败："+unicodeText(e.what());invalidate();}
}

void Editor::finishEyedropper(){endNativeCanvasColorSampling(*this);if(auto work=std::dynamic_pointer_cast<EyedropperLensWork>(getProperty("moonsprite.eyedropper-lens-work")))work->pending=false;const bool returnToPencil=currentTools().eyedropperTool && replaceSampling_<0 && !colorEditorSampling_ && runtimePreferences_.flag("tools.eyedropperSwitchToPencil");const bool editorSampling=colorEditorSampling_;const auto added=eyedropperGesture_.finish(paletteSamplingHeld_);if(added)try{currentDocument().addPaletteColor(*added);}catch(const std::length_error&){status_=U"颜色编号超出当前支持范围";}eyedropperLensSurface_.reset();if(hasCapture())releaseMouse();if(replaceSampling_>=0)finishReplaceSampling();if(editorSampling&&colorEditorSamplingTarget_)colorEditorSamplingTarget_->finishSampling();if(returnToPencil){currentTools().eyedropperTool=false;currentTools().selectionTool=currentTools().shapeTool=currentTools().gradientTool=currentTools().fillTool=currentTools().handTool=currentTools().zoomTool=currentTools().eraser=false;}updateNavigationCursor();refresh();}

std::filesystem::path Editor::fillBrushLibraryDirectory() const {if(brushLibraryTestDirectory_)return *brushLibraryTestDirectory_;

    wchar_t path[32768]{};const auto size=GetModuleFileNameW(nullptr,path,32768);if(!size || size==32768)throw std::runtime_error("Cannot locate native brush library");return std::filesystem::path(path).parent_path()/L"brushes";

  }

std::filesystem::path Editor::backgroundPresetDirectory() const {return fillBrushLibraryDirectory().parent_path()/L"BackgroundPresets";}

void Editor::createSelectionBackgroundPreset(){currentDocument().commitFloatingPaste();if(!currentDocument().selection()){status_=U"请先创建选区";refresh();return;}try{auto image=encodeSelectionBackgroundPreset(currentDocument(),*currentDocument().selection());if(!image){status_=U"选区中没有可用的背景预设像素";refresh();return;}BackgroundPresetLibrary library(backgroundPresetTestDirectory_.value_or(backgroundPresetDirectory()));library.save(U"选区背景预设",image->png);status_=U"已保存背景预设";}catch(const std::exception& e){status_=U"保存背景预设失败："+unicodeText(e.what());}refresh();}

void Editor::resolvePencilImageBrush(){currentTools().pencilImageBrush.reset();if(currentTools().pencilImageBrushId.empty())return;try{const int generated=procedural::kind(currentTools().pencilImageBrushId);if(generated>=0){currentTools().fillPattern.brushes={makeProceduralFillBrush(generated,currentTools().fillPattern.proceduralSettings[generated])};configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));const char32_t* names[]{U"core.brush.proceduralNoise",U"core.brush.proceduralClouds",U"core.brush.proceduralCells",U"core.brush.proceduralFibers"};currentTools().fillImageName=preferenceMessage(*this,names[generated]);return;}if(currentTools().pencilImageBrushId.rfind("project:",0)==0){const auto id=currentTools().pencilImageBrushId.substr(8);for(const auto& item:currentDocument().projectBrushes())if(item.metadata.id==id){workspace::rememberPatternBrushReturn(currentTools());if(!currentTools().temporaryBrushReturnProfile)currentTools().temporaryBrushReturnProfile=currentTools().brushProfiles[0];currentTools().pencilImageBrush=item.brush;currentTools().fillImageName=unicodeText(item.metadata.name);currentTools().temporaryBrushActive=false;return;}throw std::runtime_error("工程笔刷已不存在");}PatternBrushLibrary library(fillBrushLibraryDirectory());for(const auto& item:library.list().brushes)if(item.id==currentTools().pencilImageBrushId){workspace::rememberPatternBrushReturn(currentTools());if(!currentTools().temporaryBrushReturnProfile)currentTools().temporaryBrushReturnProfile=currentTools().brushProfiles[0];currentTools().pencilImageBrush=importPatternBrush(std::filesystem::u8path(item.filePath)).brush;currentTools().fillImageName=unicodeText(std::filesystem::u8path(item.filePath).stem().u8string());currentTools().pencilImageBrush->selectionColorMapping=item.sourceX.has_value()&&item.sourceY.has_value();currentTools().pencilImageBrush->sourceX=item.sourceX.value_or(0);currentTools().pencilImageBrush->sourceY=item.sourceY.value_or(0);currentTools().temporaryBrushActive=false;return;}throw std::runtime_error("本地笔刷已不存在");}catch(const std::exception& e){currentTools().pencilImageBrushId.clear();status_=U"图像笔刷不可用："+unicodeText(e.what());}}


void Editor::deleteFillLibrarySelection(const std::vector<std::string>& ids){
 if(ids.empty()||pending_!=Pending::None||currentDocument().active())return;
 try{PatternBrushLibrary library(fillBrushLibraryDirectory());for(const auto& id:ids){if(id.rfind("project:",0)==0)currentDocument().deleteProjectBrush(id.substr(8));else library.remove(id);currentTools().fillLibrarySelection.removed(id);}applyFillLibrarySelection();saveBrushPreferences();status_=U"已删除笔刷："+unicodeText(std::to_string(ids.size()));}catch(const std::exception& e){const auto error=std::string(e.what());try{applyFillLibrarySelection();}catch(const std::exception&){currentTools().fillPattern.brushes.clear();currentTools().fillImageName.clear();currentTools().pencilImageBrushId.clear();currentTools().pencilImageBrush.reset();}status_=U"删除图案失败："+unicodeText(error);}brushLibraryNeedsReload_=true;refresh();
}
void Editor::confirmFillLibraryDelete(int verify){
 if(pending_!=Pending::None||currentDocument().active()||currentTools().fillLibrarySelection.ids.empty())return;
 try{PatternBrushLibrary library(fillBrushLibraryDirectory());const auto listing=library.list();std::vector<std::string> ids;std::u32string name;auto add=[&](const std::string& id,const std::string& label){if(std::find(currentTools().fillLibrarySelection.ids.begin(),currentTools().fillLibrarySelection.ids.end(),id)!=currentTools().fillLibrarySelection.ids.end()){ids.push_back(id);name=unicodeText(label);}};for(const auto& item:listing.brushes)if(item.folderId==fillFolder_)add(item.id,item.name);if(fillFolder_.empty())for(const auto& item:currentDocument().projectBrushes())add("project:"+item.metadata.id,item.metadata.name);if(ids.empty())return;configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));if(ids.size()>1){name=preferenceMessage(*this,U"brush.multipleName");if(auto at=name.find(U"{count}");at!=std::u32string::npos)name.replace(at,7,unicodeText(std::to_string(ids.size())));}
 const auto identity=currentDocument().identity();BrushLibraryDeleteDialog popup(font_,skin_,toolIcons_,name,preferencesLanguage(*this));popup.setDisplay(display(),false);attachModalShade(popup);const auto size=popup.preferredSize(250*uiScale);popup.setBounds({bounds().center().x-size.w/2,bounds().center().y-size.h/2,size.w,size.h});ui::Timer timer(30,&popup);if(verify){timer.Tick.connect([&]{timer.stop();if(verify==1&&runtimePreferences_.index("general.language.Select")==4)writeSmokeFrame(popup.display()->nativeSurface().get(),assets_.parent_path()/"brush-delete-language-fr.bmp");popup.smoke(verify-1);});timer.start();}popup.openWindowInForeground();if(popup.accepted()&&currentDocument().identity()==identity)deleteFillLibrarySelection(ids);
 }catch(const std::exception& e){status_=U"删除图案失败："+unicodeText(e.what());}requestFocus();refresh();
}

void Editor::editFillFolder(bool rename){if(rename&&fillFolder_.empty())return;configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));status_.clear();fillFolderRename_=rename;fillFolderEditing_=fillFolder_;paletteInput_->numeric=false;paletteInput_->suffix.clear();paletteInput_->setText(rename?std::filesystem::u8path(fillFolder_).filename().u8string():"");pending_=Pending::BrushFolderName;menuBar_->setEnabled(false);discard_->caption=preferenceMessage(*this,rename?U"brush.renameFolder":U"common.create");keep_->caption=preferenceMessage(*this,U"common.cancel");discard_->setVisible(true);keep_->setVisible(true);dialogClose_->setVisible(true);paletteInput_->setVisible(true);refresh();paletteInput_->requestFocus();paletteInput_->selectAllText();}

void Editor::moveFillBrushes(const std::string& folder){try{PatternBrushLibrary library(fillBrushLibraryDirectory());for(const auto& id:currentTools().fillLibrarySelection.ids)if(id.rfind("project:",0)!=0)library.move(id,folder);status_=U"已移动选中图案";}catch(const std::exception& e){status_=U"移动图案失败："+unicodeText(e.what());}brushLibraryNeedsReload_=true;refresh();}

void Editor::confirmFillFolderDelete(){if(fillFolder_.empty())return;const auto target=fillFolder_;configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));const auto language=preferencesLanguage(*this);const auto name=std::filesystem::u8path(target).filename().u32string();ConfirmationDialog popup(font_,skin_,toolIcons_,confirmationText(language,"brush.deleteFolderTitle",U"删除笔刷文件夹"),confirmationName(confirmationText(language,"brush.deleteFolderMessage",U"确定删除文件夹“{name}”吗？"),name),confirmationText(language,"brush.deleteFolderDetail",U"文件夹内的全部笔刷和子文件夹都会被永久删除。"),confirmationText(language,"common.delete",U"删除"),language);popup.setDisplay(display(),false);attachModalShade(popup);const auto size=popup.preferredSize(270*uiScale);popup.setBounds({bounds().center().x-size.w/2,bounds().center().y-size.h/2,size.w,size.h});popup.openWindowInForeground();if(popup.accepted()){try{PatternBrushLibrary library(fillBrushLibraryDirectory());auto before=library.list();library.removeFolder(target);for(const auto& item:before.brushes)if(item.folderId==target||item.folderId.rfind(target+"/",0)==0)currentTools().fillLibrarySelection.removed(item.id);fillFolder_.clear();applyFillLibrarySelection();saveBrushPreferences();status_=U"已删除图案文件夹";}catch(const std::exception& e){status_=U"删除文件夹失败："+unicodeText(e.what());}brushLibraryNeedsReload_=true;}requestFocus();refresh();}

// legacy workspace-commands-tool.ts274-311 and workspace-temporary-brush.test.ts.
void Editor::beginTemporaryBrushCapture(){
 if(currentTools().temporaryBrushCapture || (currentDocument().active()&&!currentDocument().floating()) || selectionDragging_ || floatingDragging_ || shapeDragging_ || gradientPending_ || gradientDragging_ || fillDragging_ || eyedropperGesture_.active())return;
 currentDocument().commitFloatingPaste();cancelStroke();
 workspace::rememberPatternBrushReturn(currentTools());if(!currentTools().temporaryBrushReturnProfile)currentTools().temporaryBrushReturnProfile=currentTools().brushProfiles[0];
 const auto inherited=workspace::captureBrushToolProfile(currentTools(),std::max(0,workspace::brushToolIndex(currentTools())),false);workspace::copyBrushProfileFields(currentTools().brushProfiles[0],inherited.brush);currentTools().pencilImageBrushAngle=inherited.angle;
 currentTools().temporaryBrushCapture=TemporaryBrushCapture{currentTools().selectionKind,currentTools().selectionMode,currentTools().selectionCornerRadius,currentTools().selectionRounded,currentDocument().identity()};
 currentTools().selectionKind=0;currentTools().selectionMode=0;currentTools().selectionRounded=false;currentView().freeTransform=selectionPropertiesActive_=false;
 currentTools().selectionTool=true;currentTools().shapeTool=currentTools().eyedropperTool=currentTools().zoomTool=currentTools().gradientTool=currentTools().fillTool=currentTools().handTool=currentTools().eraser=false;
 status_=U"拖出矩形捕获临时笔刷，Esc 取消";refresh();
}
void Editor::finishTemporaryBrushCapture(const SelectionMask& selection){
 if(!currentTools().temporaryBrushCapture || currentTools().temporaryBrushCapture->identity!=currentDocument().identity())return;
 try{
  const RasterColorContext captureColors(currentDocument().palette().entries,currentDocument().palette().order());auto brush=createSelectionPatternBrush(currentDocument().activeSurfaceIfPresent(),currentDocument().width(),currentDocument().height(),selection,&captureColors);
  if(!brush){status_=U"选区中没有可用笔刷像素";return;}
  const auto old=*currentTools().temporaryBrushCapture;currentTools().selectionKind=old.kind;currentTools().selectionMode=old.mode;currentTools().selectionRounded=old.rounded;currentTools().selectionCornerRadius=old.radius;currentTools().temporaryBrushCapture.reset();
  const auto returned=currentTools().patternBrushReturnProfile.value_or(currentTools().toolBrushProfiles[0]);workspace::applyBrushToolProfile(currentTools(),0,&returned);currentTools().lastBrushTool=0;
  if(currentTools().temporaryBrushReturnProfile)currentTools().brushProfiles[0]=*currentTools().temporaryBrushReturnProfile;
  currentTools().pencilImageBrush=std::move(brush);currentTools().pencilImageBrushId="temporary-capture";currentTools().pencilImageBrushAngle=0;currentTools().temporaryBrushActive=true;currentTools().brushProfiles[0].imagePaintMode=PatternPaintMode::Paint;currentTools().fillPattern.paintMode=PatternPaintMode::Paint;
  currentTools().fillPattern.brushes.clear();currentTools().fillLibrarySelection={};currentTools().fillImageName.clear();
  currentTools().selectionTool=currentTools().shapeTool=currentTools().eyedropperTool=currentTools().zoomTool=currentTools().gradientTool=currentTools().fillTool=currentTools().handTool=currentTools().eraser=false;
  status_=U"已捕获临时笔刷，Esc 恢复普通笔刷";
 }catch(const std::exception& e){status_=U"捕获笔刷失败："+unicodeText(e.what());}
}
void Editor::exitTemporaryBrushCapture(){
 const bool capturing=bool(currentTools().temporaryBrushCapture);
 if(capturing){const auto old=*currentTools().temporaryBrushCapture;currentTools().selectionKind=old.kind;currentTools().selectionMode=old.mode;currentTools().selectionRounded=old.rounded;currentTools().selectionCornerRadius=old.radius;currentTools().temporaryBrushCapture.reset();}
 const int active=workspace::brushToolIndex(currentTools());const auto paintMode=active==4?currentTools().fillPattern.paintMode:currentTools().brushProfiles[active==3?1:0].imagePaintMode;
 const auto returned=currentTools().patternBrushReturnProfile.value_or(currentTools().toolBrushProfiles[0]);const int target=capturing?0:workspace::brushToolIndex(currentTools());const int owner=currentTools().brushProfileOwner;workspace::applyBrushToolProfile(currentTools(),target>=0?target:0,&returned);if(target<0)currentTools().brushProfileOwner=owner;
 if(currentTools().temporaryBrushReturnProfile)currentTools().brushProfiles[0]=*currentTools().temporaryBrushReturnProfile;
 currentTools().brushProfiles[active==3?1:0].imagePaintMode=paintMode;currentTools().fillPattern.paintMode=paintMode;
 currentTools().temporaryBrushReturnProfile.reset();currentTools().patternBrushReturnProfile.reset();currentTools().temporaryBrushActive=false;currentTools().pencilImageBrush.reset();currentTools().pencilImageBrushId.clear();currentTools().fillPattern.brushes.clear();currentTools().fillLibrarySelection={};currentTools().fillImageName.clear();
 if(capturing)currentTools().selectionTool=currentTools().shapeTool=currentTools().eyedropperTool=currentTools().zoomTool=currentTools().gradientTool=currentTools().fillTool=currentTools().handTool=currentTools().eraser=false;
 if(capturing)currentTools().lastBrushTool=0;else if(target>=0){currentTools().toolBrushProfiles[target]=workspace::captureBrushToolProfile(currentTools(),target);currentTools().lastBrushTool=target;}
}

void Editor::createBrushFromSelection(){

    currentDocument().commitFloatingPaste();if(!currentDocument().selection()){status_=U"需要像素选区";refresh();return;}

    try{const RasterColorContext captureColors(currentDocument().palette().entries,currentDocument().palette().order());auto brush=createSelectionPatternBrush(currentDocument().activeSurfaceIfPresent(),currentDocument().width(),currentDocument().height(),*currentDocument().selection(),&captureColors);if(!brush){status_=U"选区中没有可用笔刷像素";refresh();return;}const auto directory=smoke_?fillBrushLibraryDirectory().parent_path().parent_path()/"pattern-brush-library-fixture":fillBrushLibraryDirectory();PatternBrushLibrary library(directory);auto value=library.save("笔刷",encodePatternBrushPng(*brush),true,brush->sourceX,brush->sourceY);runToolCommand("tool.pencil");workspace::rememberPatternBrushReturn(currentTools());if(!currentTools().temporaryBrushReturnProfile)currentTools().temporaryBrushReturnProfile=currentTools().brushProfiles[0];currentTools().temporaryBrushActive=false;currentTools().pencilImageBrushId=value.id;currentTools().pencilImageBrush=*brush;currentTools().fillPattern.brushes.clear();currentTools().fillLibrarySelection={};currentTools().fillImageName.clear();currentDocument().previewSelection({});currentView().pivot.reset();selectionPropertiesActive_=false;currentView().freeTransform=false;currentTools().selectionTool=currentTools().shapeTool=currentTools().eyedropperTool=currentTools().gradientTool=currentTools().fillTool=currentTools().handTool=currentTools().eraser=false;saveBrushPreferences();brushLibraryNeedsReload_=true;status_=U"选区笔刷已保存到本地库";}catch(const std::exception& e){status_=U"创建选区笔刷失败："+unicodeText(e.what());}refresh();

  }

void Editor::createFillBrushFromSelection(){

    currentDocument().commitFloatingPaste();if(!currentDocument().selection()){status_=U"需要选区";refresh();return;}

    try{const RasterColorContext captureColors(currentDocument().palette().entries,currentDocument().palette().order());auto brush=createSelectionPatternBrush(currentDocument().activeSurfaceIfPresent(),currentDocument().width(),currentDocument().height(),*currentDocument().selection(),&captureColors);if(!brush){status_=U"选区中没有可用笔刷像素";refresh();return;}PatternBrushLibrary library(fillBrushLibraryDirectory());auto value=library.save("笔刷",encodePatternBrushPng(*brush),true,brush->sourceX,brush->sourceY);if(!fillFolder_.empty())library.move(value.id,fillFolder_);PatternBrushSelection selection;selection.ids={value.id};selection.active=selection.anchor=value.id;std::vector<PatternBrush> patterns{*brush};auto active=*brush;const auto name=unicodeText(std::filesystem::u8path(value.filePath).stem().u8string());workspace::rememberPatternBrushReturn(currentTools());if(!currentTools().temporaryBrushReturnProfile)currentTools().temporaryBrushReturnProfile=currentTools().brushProfiles[0];currentTools().temporaryBrushActive=false;currentTools().fillLibrarySelection=std::move(selection);currentTools().fillPattern.brushes=std::move(patterns);currentTools().pencilImageBrushId=value.id;currentTools().pencilImageBrush=std::move(active);currentTools().fillImageName=name;currentDocument().previewSelection({});selectionPropertiesActive_=false;saveBrushPreferences();brushLibraryNeedsReload_=true;status_=U"选区笔刷已保存到本地库";}catch(const std::exception& e){status_=U"创建选区笔刷失败："+unicodeText(e.what());}refresh();

  }

void Editor::createFillPatternOptions(){

    fillTextureButton_=button(U"纯色",[this]{showFillTexturePopup();});fillControls_.push_back({fillTextureButton_,48});

    fillTextureScale_=new PixelEntry(font_,skin_);fillTextureScale_->numeric=true;addChild(fillTextureScale_);fillControls_.push_back({fillTextureScale_,32});auto scale=[this]{try{currentTools().fillPattern.textureScale=std::clamp(std::stoi(fillTextureScale_->text()),1,16);saveBrushPreferences();}catch(...){}layoutToolOptions();};fillTextureScale_->Change.connect(scale);fillTextureScale_->blur=scale;fillTextureScale_->accept=[this,scale]{scale();requestFocus();};

    fillImageButton_=button(U"图案",[this]{showFillLibraryMenu();});fillControls_.push_back({fillImageButton_,48});

  }

void Editor::createEyedropperOptions(){

    int maskIndex=0;for(const auto name:{"viewport","eyedropper-magnifier-sampled-mask","eyedropper-magnifier-previous-mask","eyedropper-magnifier-frame"})eyedropperLensMasks_[maskIndex++]=importSkinPng(assets_/"eyedropper"/(std::string(name)+".png"),64);

    eyedropperLensPointers_[0]=importSkinPng(assets_/"cursors/02-Slice-2.png",32);eyedropperLensPointers_[1]=importSkinPng(assets_/"cursors/03-Slice-3.png",32);

    registerNativeCanvasColorSurface(*this,[this](gfx::Point screen)->std::optional<Pixel>{
      if(!documentOpen_||homeOpen_||!display())return {};
      const auto p=display()->nativeWindow()->pointFromScreen(screen);
      const auto originalSession=activeSession_;const auto originalDocument=activeDocument_;const auto originalRepeat=tileRepeatIdentity_;const auto source=eyedropperSource_;
      struct RestoreSample {Editor& e;std::shared_ptr<ProjectSession> session;std::shared_ptr<Document> document;std::uint64_t repeat;~RestoreSample(){e.activeSession_=session;e.activeDocument_=document;e.tileRepeatIdentity_=repeat;}} restoreSample{*this,originalSession,originalDocument,originalRepeat};
      if((documentPanes_.visible()||!documentPanes_.floating.empty())&&!advancedActive())for(const auto& session:projects_)if(std::to_string(session->value->identity())==documentPaneAt(p)){activeSession_=session;activeDocument_=session->value;tileRepeatIdentity_=session->value->identity();break;}
      if(!canvasViewport().contains(p))return {};
      if(const auto color=CanvasReferenceController::sample(*this,p))return color;
      auto at=canvasDocumentPoint(p);
      if(tileRepeatIdentity_==currentDocument().identity()&&currentView().tileRepeat!=repeat::Mode::Off){const auto mapped=repeat::map({at.x,at.y},currentDocument().width(),currentDocument().height(),currentView().tileRepeat);if(!mapped)return Pixel(0);at={mapped->local.x,mapped->local.y};}
      if(at.x<0||at.y<0||at.x>=currentDocument().width()||at.y>=currentDocument().height())return Pixel(0);
      return sampleEyedropper(currentDocument(),int(std::floor(at.x)),int(std::floor(at.y)),source);
    },[this](bool){updateNavigationCursor();},[this](gfx::Point screen){if(!documentOpen_||homeOpen_||!display())return false;const auto point=display()->nativeWindow()->pointFromScreen(screen);
      if((documentPanes_.visible()||!documentPanes_.floating.empty())&&!advancedActive()){return !documentPaneAt(point).empty();}return canvasViewport().contains(point);});
    setGlobalColorDragEnvironment(this,[this]{
      GlobalColorDragEnvironment e;e.skin=&skin_;e.magnifier=eyedropperLensEnabled_;e.line=runtimePreferences_.index("tools.eyedropperMagnifierStyle.Select")==1;e.distortion=runtimePreferences_.flag("tools.eyedropperMagnifierDistortionEnabled");
      const double sizes[]{.5,.75,1,1.25};e.size=sizes[std::clamp(eyedropperLensSize_,0,3)];e.masks=eyedropperLensMasks_;e.pointers=eyedropperLensPointers_;
      const auto identity=currentDocument().identity();e.valid=[this,identity]{return identity==currentDocument().identity();};e.cursor=[this](bool){updateNavigationCursor();};
      e.hideAt=[this](ui::Widget* w){const int id=widgetColumn(w);return id==1||(id>=4&&id<=7);};
      e.canvas=[](gfx::Point screen,ui::Widget*){return sampleNativeCanvasColor(screen);};return e;
    });
    {std::ifstream in(palettePreferencePath().parent_path()/"zoom-tool-drag-mode.txt");std::string mode;if(in>>mode)navigation_.zoomSmooth_=mode=="smooth";}

    // localStorage preference becomes the existing native preference directory.

    if(!smoke_)try{std::ifstream in(palettePreferencePath().parent_path()/"eyedropper-source.txt",std::ios::binary);const std::string value((std::istreambuf_iterator<char>(in)),{});eyedropperSource_=value=="current-layer"?EyedropperSource::CurrentLayer:EyedropperSource::Composite;}catch(const std::exception& e){status_=U"吸管设置读取失败："+unicodeText(e.what());}

    eyedropperSourceButton_=button(U"合成图像",[this]{PixelMenu menu(skin_);for(int i=0;i<2;++i){auto item=new PixelMenuItem(font_,skin_,i?U"当前图层":U"合成图像");item->checked=[this,i]{return eyedropperSource_==(i?EyedropperSource::CurrentLayer:EyedropperSource::Composite);};item->Click.connect([this,i]{setEyedropperSource(i?EyedropperSource::CurrentLayer:EyedropperSource::Composite);refresh();});menu.addChild(item);}const auto at=eyedropperSourceButton_->bounds();menu.showPopup({at.x,at.y2()},display());requestFocus();});

    // legacy EditorToolOptions: filled role controls and refresh replacement entry.
    eyedropperForegroundButton_=button(U"",[this]{showRoleColorEditor(false,eyedropperForegroundButton_);});
    eyedropperBackgroundButton_=button(U"",[this]{showRoleColorEditor(true,eyedropperBackgroundButton_);});
    for(auto control:{eyedropperForegroundButton_,eyedropperBackgroundButton_})control->colorRole=true;
    bindGlobalColorDrag(*eyedropperForegroundButton_,[this](Pixel c){setSharedColor(c,false);refresh();});
    bindGlobalColorDrag(*eyedropperBackgroundButton_,[this](Pixel c){setSharedColor(c,true);refresh();});
    eyedropperForegroundButton_->hover=[this]{status_=preferenceMessage(*this,U"toolOptions.eyedropperForeground");invalidateRect(statusBounds());};
    eyedropperBackgroundButton_->hover=[this]{status_=preferenceMessage(*this,U"toolOptions.eyedropperBackground");invalidateRect(statusBounds());};
    eyedropperReplaceButton_=button(U"替换颜色",[this]{openReplaceColor();});
  }

std::string Editor::primaryRailTool(std::size_t index) const {auto state=railMemory(const_cast<Editor&>(*this));return rail::primary(index,state?state->values:rail::Memory{},activeRailTool(),[this](const char* id){return isToolAvailableForSession(id);}).id;}
void Editor::syncToolRailMemory(){configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));auto state=railMemory(*this);if(!state)return;if(documentOpen_&&!homeOpen_&&!shortcutTemporaryRestore_&&rail::remember(state->values,activeRailTool())&&state->readable&&(!smoke_||workspacePresetTestDirectory_))try{const auto path=(smoke_?*workspacePresetTestDirectory_:palettePreferencePath().parent_path())/"tool-rail-memory-v1.txt";const auto bytes=rail::encode(state->values);std::filesystem::create_directories(path.parent_path());writeExportBytesAtomic(path,{bytes.begin(),bytes.end()});}catch(...){status_=U"工具栏记忆保存失败";}for(std::size_t i=0;i<toolRail_.size();++i){const auto& primary=rail::primary(i,state->values,activeRailTool(),[this](const char* id){return isToolAvailableForSession(id);});toolRail_[i]->icon=std::string(primary.icon)+"-normal";if(layerTooltips_)layerTooltips_->addTooltipFor(toolRail_[i],utf8Text(railToolText(*this,primary.id,legacyToolGroups()[i].size()>1)));}}
void Editor::activateRailTool(const std::string& id){if(historyGestureBusy()||gradientPending_)return;if(!isToolAvailableForSession(id.c_str()))return;if(id=="selection.brush"){useSelectionTool(5);return;}const auto shortcut=tool_icon_size::shortcuts.find(id);if(shortcut!=tool_icon_size::shortcuts.end())runToolCommand(shortcut->second);}

void Editor::showToolGroup(std::size_t index,bool smoke,int smokeChoice) {
    configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));

    if(floatingDragging_ || (selectionDragging_ && currentTools().selectionKind==5))return;

    if(pending_!=Pending::None) return;

    class ToolFlyout final:public ui::PopupWindow {

    public:ui::TooltipManager tips;ToolFlyout():ui::PopupWindow("",ui::PopupWindow::ClickBehavior::CloseOnClickInOtherWindow){setAutoRemap(false);setWantFocus(true);}

      bool onProcessMessage(ui::Message* msg)override{if(msg->type()==ui::kKeyDownMessage && static_cast<ui::KeyMessage*>(msg)->scancode()==ui::kKeyEsc){closeWindow(nullptr);return true;}return ui::PopupWindow::onProcessMessage(msg);}

    };

    // Legacy's manual popover allows the rest of the rail to keep receiving input.

    if(toolFlyout_)toolFlyout_->closeWindow(nullptr);

    toolFlyout_=std::make_unique<ToolFlyout>();

    auto& popup=static_cast<ToolFlyout&>(*toolFlyout_);

    std::vector<PixelButton*> buttons;

    const auto& group=legacyToolGroups()[index];

    const auto anchor=toolRail_[index]->bounds();

    const int step=tool_icon_size::width()-1;const int width=(int(group.size())*step+1)*uiScale,height=tool_icon_size::height()*uiScale;

    const auto view=display()->bounds();

    int x=anchor.x2()+uiGap*uiScale,y=anchor.y;if(toolRailSide_==1)x=anchor.x-uiGap*uiScale-width;else if(toolRailSide_==2){x=anchor.x;y=anchor.y2()+uiGap*uiScale;}else if(toolRailSide_==3){x=anchor.x;y=anchor.y-uiGap*uiScale-height;}
    const gfx::Rect area(std::clamp(x,view.x,std::max(view.x,view.x2()-width)),std::clamp(y,view.y,std::max(view.y,view.y2()-height)),width,height);

    popup.setBounds(area);

    for(const auto& tool:legacyToolGroups()[index]) {

      const bool available=isToolAvailableForSession(tool.id);

      auto item=new PixelButton(font_,skin_,U"",[]{});

      item->iconGroupIndex=int(buttons.size());item->iconGroupCount=int(group.size());item->toolRailIcon=true;

      item->hover=[this,id=std::string(tool.id)]{configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));status_=preferenceMessage(*this,unicodeText("native.tool."+id+".label"));invalidateRect(statusBounds());};popup.tips.addTooltipFor(item,utf8Text(railToolText(*this,tool.id)));

      item->iconSkin=&toolIcons_;item->icon=std::string(tool.icon)+"-normal";

      item->setEnabled(available);

      item->active=activeRailTool()==tool.id;

      if(available) item->Click.connect([this,id=std::string(tool.id)]{activateRailTool(id);});

      if(available)item->Click.connect([window=&popup]{window->closeWindow(nullptr);});

      popup.addChild(item);buttons.push_back(item);

    }

    auto place=[window=&popup,buttons]{const auto box=window->bounds();for(int i=0;i<int(buttons.size());++i)buttons[i]->setBounds(gfx::Rect(box.x+i*(tool_icon_size::width()-1)*uiScale,box.y,tool_icon_size::width()*uiScale,tool_icon_size::height()*uiScale));};

    popup.Resize.connect([place](ui::ResizeEvent&){place();});place();
    popup.Close.connect([this](ui::CloseEvent&){toolRailFlyoutOpen_=false;raiseDockWidgets();invalidate();});
    std::vector<std::pair<gfx::Point,ui::Widget*>> previousRailHits;
    if(smoke)for(auto button:toolRail_)if(button->isEnabled()&&button->isVisible()){const auto screen=display()->nativeWindow()->pointToScreen(button->bounds().center());previousRailHits.push_back({screen,manager()->pickFromScreenPos(screen)});}
    toolRailFlyoutOpen_=true;raiseDockWidgets();invalidate();
    popup.openWindow();

    if(smoke){

      if(popup.isForeground())throw std::runtime_error("Tool flyout must not block background hover");

      for(auto button:toolRail_)if(button->isEnabled() && button->isVisible()){

        const auto point=display()->nativeWindow()->pointToScreen(button->bounds().center());

        if(auto picked=manager()->pickFromScreenPos(point);picked!=button){auto rect=[](gfx::Rect r){return std::to_string(r.x)+","+std::to_string(r.y)+","+std::to_string(r.w)+","+std::to_string(r.h);};throw std::runtime_error("Tool flyout blocked another rail button side="+std::to_string(toolRailSide_)+" button="+rect(button->bounds())+" popup="+rect(popup.bounds())+" editor="+rect(bounds())+" display="+rect(display()->bounds())+" picked="+(picked?rect(picked->bounds()):std::string("null")));}

      }

      for(int i=0;i<int(buttons.size());++i){const auto box=buttons[i]->bounds();if(box.w!=tool_icon_size::width()*uiScale || box.h!=tool_icon_size::height()*uiScale || box.y!=buttons[0]->bounds().y || (i && box.x!=buttons[i-1]->bounds().x2()-uiScale))throw std::runtime_error("Tool flyout must be one connected horizontal row");if(buttons[i]->active!=(activeRailTool()==group[i].id))throw std::runtime_error("Tool flyout selection mismatch");}

      if(smokeChoice>=0)buttons.at(std::size_t(smokeChoice))->Click();
      popup.closeWindow(nullptr);
      if(toolRailFlyoutOpen_)throw std::runtime_error("Tool flyout close retained raised rail state");
      for(const auto& hit:previousRailHits)if(manager()->pickFromScreenPos(hit.first)!=hit.second)throw std::runtime_error("Tool flyout close failed to restore prior floating hit order");

    }

  }

void Editor::createToolRail() {
    for(const int command:{1,2,5})commands_[command]->setVisible(false);
    auto memory=std::make_shared<ToolRailMemory>();if(!smoke_||workspacePresetTestDirectory_)try{const auto path=(smoke_?*workspacePresetTestDirectory_:palettePreferencePath().parent_path())/"tool-rail-memory-v1.txt";if(std::filesystem::exists(path)){std::ifstream in(path);memory->values=rail::decode(in);}}catch(...){memory->readable=false;status_=U"工具栏记忆读取失败，原记录已保留";}setProperty(memory);

    toolIcons_.colors=skin_.colors;

    toolIcons_.assets.colors=skin_.assets.colors;

    toolIcons_.monochromeIcons=true;
    try{using namespace winrt::Windows::Data::Json;std::ifstream in(assets_/"tool-icons/large/catalog.json");if(!in)throw std::runtime_error("Missing legacy large tool catalog");const std::string text((std::istreambuf_iterator<char>(in)),{});const auto catalog=JsonObject::Parse(winrt::to_hstring(text));tool_icon_size::variants.clear();tool_icon_size::shortcuts.clear();
     for(auto item:catalog.GetNamedArray(L"variants")){const auto object=item.GetObject();const auto normal=winrt::to_string(object.GetNamedString(L"normal")),alias=winrt::to_string(object.GetNamedString(L"alias")),file=winrt::to_string(object.GetNamedString(L"file"));if(normal.empty()||alias.rfind("large.",0)!=0||std::filesystem::path(file).filename()!=std::filesystem::path(file)||std::filesystem::path(file).extension()!=L".png")throw std::runtime_error("Invalid large tool icon identity");for(const auto suffix:{"","-disabled"}){const auto key=normal+suffix,name=alias+suffix;if(!tool_icon_size::variants.emplace(key,name).second)throw std::runtime_error("Duplicate large tool mapping");auto filename=std::filesystem::path(file);filename=filename.stem().wstring()+std::filesystem::path(suffix).wstring()+filename.extension().wstring();const auto atlas=skin_.assets.patches.find("icon."+name);toolIcons_.assets.patches[name]=atlas==skin_.assets.patches.end()?importSkinPng(assets_/"tool-icons/large"/filename,32):atlas->second;}}
     for(auto item:catalog.GetNamedArray(L"tools")){auto object=item.GetObject();const auto id=winrt::to_string(object.GetNamedString(L"id")),shortcut=winrt::to_string(object.GetNamedString(L"shortcut"));if(!tool_icon_size::shortcuts.emplace(id,shortcut).second)throw std::runtime_error("Duplicate tool shortcut mapping");}
     for(const auto& group:legacyToolGroups())for(const auto& tool:group)if(!tool_icon_size::variants.count(std::string(tool.icon)+"-normal")||!tool_icon_size::shortcuts.count(tool.id))throw std::runtime_error("Incomplete legacy tool icon/shortcut catalog");
    }catch(const winrt::hresult_error& error){throw std::runtime_error("Invalid legacy tool icon catalog: "+winrt::to_string(error.message()));}


    for(std::size_t index=0;index<legacyToolGroups().size();++index) {

      const auto& group=legacyToolGroups()[index];

      for(const auto& tool:group) {

        for(const auto* suffix:{"-normal","-normal-disabled"}) {

          const auto name=std::string(tool.icon)+suffix;

          const auto atlas=skin_.assets.patches.find("icon."+name);toolIcons_.assets.patches[name]=atlas==skin_.assets.patches.end()?importSkinPng(assets_/"tool-icons"/(name+".png"),32):atlas->second;

        }

      }

      const auto& first=group.front();

      auto b=button(first.label,[this,index]{activateRailTool(primaryRailTool(index));});

      commands_.push_back(b);

      b->caption.clear();b->skinStyle="icon_button";b->iconGroupCount=1;b->toolRailIcon=true;

      b->iconSkin=&toolIcons_;b->icon=std::string(first.icon)+"-normal";

      b->mutedIcon=false;

      b->hover=[this,index] {

        const auto& group=legacyToolGroups()[index];

        const auto id=primaryRailTool(index);

        configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));status_=preferenceMessage(*this,unicodeText("native.tool."+id+".label"));
        if(group.size()>1)status_+=U" · "+preferenceMessage(*this,U"native.tool.groupHint");

        invalidateRect(gfx::Rect(bounds().x,bounds().y2()-36,bounds().w,36));

      };

      b->toolRailShortcut=[this,index]{for(const auto& tool:legacyToolGroups()[index])if(toolRail_[index]->icon==std::string(tool.icon)+"-normal"){const auto& keys=shortcuts::forId(shortcutBindings_,tool_icon_size::shortcuts.at(tool.id));return keys.empty()?std::u32string{}:unicodeText(keys.front());}return std::u32string{};};
      const auto previousHover=b->hover;b->hover=[this,b,previousHover]{if(previousHover)previousHover();if(tool_icon_size::large()){const auto label=b->toolRailShortcut();if(!label.empty())status_+=U" · "+label;}};
      if(group.size()>1) {

        b->context=[this,index]{showToolGroup(index);};

        b->openGroup=[this,index]{showToolGroup(index);};

      }

      toolRail_.push_back(b);

    }

  }


void Editor::saveSmoothPreferences(){if(smoke_&&!workspacePresetTestDirectory_)return;try{const auto p=(smoke_?*workspacePresetTestDirectory_:palettePreferencePath().parent_path())/"smooth-brush-v1.txt";std::filesystem::create_directories(p.parent_path());std::ostringstream out;out<<"smooth-v1 "<<currentTools().smoothStrength<<' '<<currentTools().smoothAngle<<' '<<currentTools().smoothBrush.size<<' '<<int(currentTools().smoothBrush.shape)<<' '<<int(currentTools().universalBrush.mode)<<' '<<currentTools().universalBrush.radius<<' '<<currentTools().universalBrush.visibleLayers<<'\n';writeBrushPreferenceText(p,out.str());saveBrushPreferences();}catch(...){status_=U"万能笔刷参数已调整，但偏好保存失败";}}
void Editor::createSmoothOptions(){

 auto label=[&](const char* id){auto b=button(U"",[]{});b->setId(id);b->labelOnly=true;b->setEnabled(false);smoothControls_.push_back({b,0});};
 auto number=[&](int field,const char32_t* suffix){auto e=new PixelEntry(font_,skin_);e->numeric=true;e->deferredNumeric=true;e->numericMounted=[this,field]{return currentTools().smoothTool&&(field!=1||(currentTools().smoothBrush.size>1&&currentTools().smoothBrush.shape!=BrushShape::Round));};e->numericMinimum=field==0?1:field==1?-180:0;e->numericMaximum=field==0?64:field==1?180:100;e->numericValue=[this,field]{return double(field==0?currentTools().smoothBrush.size:field==1?currentTools().smoothAngle:currentTools().smoothStrength);};e->suffix=suffix;e->setFixedContentWidth(e->widthForValue(field==1?U"-180":U"100"));addChild(e);smoothControls_.push_back({e,e->widthForValue(field==1?U"-180":U"100")});auto commit=[this,e,field]{if(smoothDragging_)return;try{std::size_t used=0;const auto v=std::stod(e->text(),&used);if(used!=e->text().size()||!std::isfinite(v))return;const int value=int(std::floor(std::clamp(v,-1000.0,1000.0)+.5));if(field==0){setModifierBrushSize(value);return;}(field==1?currentTools().smoothAngle:currentTools().smoothStrength)=std::clamp(value,field==1?-180:0,field==1?180:100);saveSmoothPreferences();layoutToolOptions();invalidateRect(canvasViewport());}catch(...){}};e->deferredCommit=commit;e->Change.connect(commit);e->blur=commit;e->accept=[this,commit]{commit();closeParameterRange();requestFocus();};e->cancel=[this]{closeParameterRange();};e->focus=[this,e,field]{openParameterRange(e,field==0?1:field==1?-180:0,field==0?64:field==1?180:100);};return e;};
 auto shape=button(U"",[this]{brushShapeMenu();});shape->hover=[this]{configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));status_=preferenceMessage(*this,U"toolOptions.basicBrushes");invalidateRect(statusBounds());};shape->iconSkin=&toolIcons_;smoothControls_.push_back({shape,15});
 number(0,U"px");label("smooth-angle-label");smoothAngleInput_=number(1,U"°");label("smooth-strength-label");smoothStrengthInput_=number(2,U"%");
 universalBrushSelect_=new PixelDropdown(font_,skin_);universalBrushSelect_->changed=[this](int mode){if(smoothDragging_)return;closeParameterRange();currentTools().universalBrush.mode=UniversalBrushMode(std::clamp(mode,0,6));saveSmoothPreferences();layoutToolOptions();invalidateRect(canvasViewport());};
 universalBrushSelect_->setId("universal-brush-mode");std::vector<std::u32string> modes;for(int mode=0;mode<7;++mode)modes.emplace_back(universalBrushName(UniversalBrushMode(mode)));universalBrushSelect_->setOptions(modes);universalBrushSelect_->optionTooltips={u8"平滑：整理涂抹区域内的像素轮廓，减少锯齿和小突起。",u8"描边：按设置给涂抹区域扫过的已有图像轮廓添加描边。",u8"填充：识别已有轮廓的闭合内部，只给透明区域填色。",u8"降噪：参考周围像素的主要颜色，净化孤立的杂色。",u8"色板：把涂抹区域的颜色映射为当前色板中最接近的颜色。",u8"膨胀：向外扩展已有不透明像素，局部加粗轮廓。",u8"收缩：清除已有图像的边缘像素，局部减细轮廓。"};addChild(universalBrushSelect_);smoothControls_.push_back({universalBrushSelect_,94});
 universalOutlineSettings_=button(U"",[this]{openUniversalOutlineSettings();});universalOutlineSettings_->iconSkin=&toolIcons_;universalOutlineSettings_->icon="properties";universalOutlineSettings_->setId("universal-outline-settings");smoothControls_.push_back({universalOutlineSettings_,15});
 universalSampleSelect_=new PixelDropdown(font_,skin_);universalSampleSelect_->setOptions({U"取样：当前图层",U"取样：可见图层"});universalSampleSelect_->changed=[this](int i){if(smoothDragging_)return;currentTools().universalBrush.visibleLayers=i==1;saveSmoothPreferences();};addChild(universalSampleSelect_);smoothControls_.push_back({universalSampleSelect_,100});
 label("universal-radius-label");universalRadiusInput_=new PixelEntry(font_,skin_);auto radius=universalRadiusInput_;radius->numeric=true;radius->deferredNumeric=true;radius->numericMinimum=1;radius->numericMaximum=8;radius->numericMounted=[this]{return currentTools().smoothTool&&currentTools().universalBrush.mode!=UniversalBrushMode::Smooth&&currentTools().universalBrush.mode!=UniversalBrushMode::Palette&&currentTools().universalBrush.mode!=UniversalBrushMode::Outline;};radius->numericValue=[this]{return double(currentTools().universalBrush.radius);};radius->suffix=U"px";radius->setFixedContentWidth(radius->widthForValue(U"8"));addChild(radius);smoothControls_.push_back({radius,radius->widthForValue(U"8")});
 if(layerTooltips_){layerTooltips_->addTooltipFor(universalOutlineSettings_,u8"描边笔刷设置：颜色、宽度、内外位置、形状和方向；只影响描边笔刷。");layerTooltips_->addTooltipFor(universalSampleSelect_,u8"当前图层：使用当前图层的像素判断闭合区域。可见图层：使用所有可见图层合成后的轮廓，填色仍写入当前图层。");}
 auto commitRadius=[this,radius]{if(smoothDragging_)return;try{currentTools().universalBrush.radius=std::clamp(std::stoi(radius->text()),1,8);saveSmoothPreferences();layoutToolOptions();}catch(...){}};radius->deferredCommit=commitRadius;radius->Change.connect(commitRadius);radius->blur=commitRadius;radius->accept=[this,commitRadius]{commitRadius();closeParameterRange();requestFocus();};radius->focus=[this,radius]{openParameterRange(radius,1,8);};radius->cancel=[this]{closeParameterRange();};


}

}



