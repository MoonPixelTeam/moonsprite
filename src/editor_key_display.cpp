#include "editor.h"
#include "editor_key_display.h"
#include "key_display.h"
#include "shortcut_input.h"
#include "native_status_toast.h"
#include "pixel_text_area.h"
#include "free_tile_instances_panel.h"
#include "ui_frame_capture.h"
#include "ui/property.h"
namespace moon::editor {
class KeyDisplayController final:public ui::Property {
 Editor& e_;ui::Timer timer_;bool enabled_=false;
 struct Row {std::u32string text;int width=0;std::array<gfx::Color,3> colors{};os::SurfaceRef image;};
 std::map<std::pair<std::uint64_t,std::uint64_t>,Row> rows_;
public:
 std::map<std::uint64_t,key_display::State> sessions;
 std::map<std::uint64_t,gfx::Rect> damage;
 static key_display::Time now(){return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();}
 explicit KeyDisplayController(Editor& e):ui::Property("moonsprite.key-display"),e_(e),timer_(16,&e){timer_.Tick.connect([this]{sync();bool pending=false;const auto time=now();for(auto& [id,state]:sessions){state.expire(time);pending|=!state.entries.empty();if(auto at=damage.find(id);at!=damage.end())e_.invalidateRect(at->second);}if(!pending)timer_.stop();});}
 static std::shared_ptr<KeyDisplayController> get(Editor& e){auto result=std::dynamic_pointer_cast<KeyDisplayController>(e.getProperty("moonsprite.key-display"));if(!result){result=std::make_shared<KeyDisplayController>(e);e.setProperty(result);}return result;}
 void sync(){
  const bool enabled=e_.runtimePreferences_.flag("general.keyDisplayEnabled");if(!enabled){for(auto& [id,state]:sessions)state.clear();if(enabled_)e_.invalidate();timer_.stop();}enabled_=enabled;
  if(!enabled)rows_.clear();
  for(auto at=sessions.begin();at!=sessions.end();){bool exists=e_.activeDocument_&&e_.activeDocument_->identity()==at->first;for(const auto& session:e_.projects_)exists|=session->value&&session->value->identity()==at->first;if(!exists){damage.erase(at->first);for(auto row=rows_.begin();row!=rows_.end();)if(row->first.first==at->first)row=rows_.erase(row);else ++row;at=sessions.erase(at);}else ++at;}
 }
 int duration()const{return std::array<int,4>{800,1400,2000,3000}[e_.runtimePreferences_.index("general.keyDisplayDuration.Select")];}
 bool functions()const{return e_.runtimePreferences_.flag("general.keyDisplayFunction");}
 bool blocked(ui::Widget* target)const{
  if(e_.pending_!=Editor::Pending::None||e_.shortcutDialogOpen_||!ui::Manager::getDefault()->isWidgetClickable(&e_))return true;
  for(auto w=target;w;w=w->parent())if(dynamic_cast<ui::Entry*>(w)||dynamic_cast<PixelTextArea*>(w)||dynamic_cast<PixelDropdown*>(w))return true;
  return target&&target->window()!=e_.window();
 }
 static std::vector<std::string> mods(const ui::Message& event){std::vector<std::string> out;if(event.ctrlPressed())out.push_back("Ctrl");if(event.cmdPressed())out.push_back("Win");if(event.shiftPressed())out.push_back("Shift");if(event.altPressed())out.push_back("Alt");return out;}
 static std::string key(const ui::KeyMessage& event){switch(event.scancode()){
 case ui::kKeyLControl:case ui::kKeyRControl:return "Ctrl";case ui::kKeyLShift:case ui::kKeyRShift:return "Shift";case ui::kKeyAlt:case ui::kKeyAltGr:return "Alt";case ui::kKeyLWin:case ui::kKeyRWin:case ui::kKeyCommand:return "Win";case ui::kKeyInsert:return "Insert";case ui::kKeyPageUp:return "PageUp";case ui::kKeyPageDown:return "PageDown";default:if(event.scancode()!=ui::kKeyQuote&&event.unicodeChar()>=33&&event.unicodeChar()<=126)return std::string(1,char(event.unicodeChar()));return shortcuts::keyboardKey(event);}}
 key_display::Target target(gfx::Point point,ui::Widget* picked){
  auto under=[&](ui::Widget* candidate){for(auto w=picked;w;w=w->parent())if(w==candidate)return true;return false;};
  for(auto cell:e_.frameCells_)if(cell->isVisible()&&under(cell))return key_display::Target::Cel;
  if(e_.freeTileInstancesPanel_&&under(e_.freeTileInstancesPanel_)&&e_.freeTileInstancesPanel_->keyDisplayInstanceRowAt(point))return key_display::Target::Instance;
  for(auto row:e_.layerRows_)if(row->isVisible()&&under(row))return key_display::Target::Layer;
  if(e_.canvasOwnsPointer(point))return key_display::Target::Canvas;return key_display::Target::Other;
 }
 void observe(ui::Message* event){
  const auto type=event->type();if(type!=ui::kKeyDownMessage&&type!=ui::kKeyUpMessage&&type!=ui::kMouseDownMessage&&type!=ui::kMouseUpMessage&&type!=ui::kMouseWheelMessage&&type!=ui::kFocusLeaveMessage)return;
  sync();if(type==ui::kFocusLeaveMessage){if(auto focus=dynamic_cast<ui::FocusMessage*>(event);focus&&!focus->newFocus())for(auto& [id,state]:sessions)state.blur();return;}
  if(!enabled_||!e_.documentOpen_||e_.homeOpen_)return;
  auto& state=sessions[e_.currentDocument().identity()];const auto time=now();const auto before=state.next;
  if(auto keyboard=dynamic_cast<ui::KeyMessage*>(event)){
   const bool accepted=!blocked(ui::Manager::getDefault()->getFocus());
   if(type==ui::kKeyDownMessage)state.down(int(keyboard->scancode()),key(*keyboard),mods(*keyboard),bool(keyboard->repeat()),accepted,e_.shortcutBindings_,functions(),time,duration());
   else state.up(int(keyboard->scancode()),key(*keyboard),e_.shortcutBindings_,functions(),time,duration(),accepted);
  }else if(auto mouse=dynamic_cast<ui::MouseMessage*>(event)){
   if(mouse->pointerType()!=os::PointerType::Mouse)return;
   const auto point=mouse->display()?mouse->positionForDisplay(e_.display()):mouse->position();
   auto picked=mouse->display()?ui::Manager::getDefault()->pickFromScreenPos(mouse->screenPosition()):e_.frontWidgetAt(point,false);
   const bool accepted=!blocked(picked);
   if(type==ui::kMouseDownMessage&&accepted)state.pointerDown(int(mouse->button()),shortcuts::mouseKey(*mouse),mods(*mouse),target(point,picked));
   else if(type==ui::kMouseUpMessage)state.pointerUp(int(mouse->button()),e_.shortcutBindings_,functions(),time,duration(),accepted,e_.currentTools().moveAutoSelect&&e_.currentTools().moveTool);
   else if(type==ui::kMouseWheelMessage&&accepted&&e_.canvasOwnsPointer(point)){
    state.wheel=true;
    // Legacy dispatchWheelShortcutInput sends WheelUp/Down even if unbound.
    // Native routes wheels directly; modifier wheels remain visible here.
    if(!mods(*mouse).empty()&&mouse->wheelDelta().y){
     auto keys=state.gesture;for(const auto& mod:mods(*mouse))if(std::find(keys.begin(),keys.end(),mod)==keys.end())keys.push_back(mod);
     keys.push_back(mouse->wheelDelta().y<0?"WheelUp":"WheelDown");state.emit(std::move(keys),e_.shortcutBindings_,functions(),time,duration());state.gesture.clear();
    }
   }
  }
  if(state.next!=before){timer_.start();e_.invalidateRect(e_.canvasViewport());}
 }
 void paint(ui::Graphics& g){
  sync();if(!enabled_||!e_.documentOpen_||e_.homeOpen_)return;auto at=sessions.find(e_.currentDocument().identity());if(at==sessions.end())return;auto& state=at->second;const auto time=now();state.expire(time);if(state.entries.empty())return;
  const auto viewport=e_.canvasViewport();const double scale=uiScale*std::array<double,4>{.75,1.3,1.9,2.5}[e_.runtimePreferences_.index("general.keyDisplaySize.Select")];
  const int right=viewport.x2()-12*uiScale;int bottom=viewport.y2()-12*uiScale;
  const auto identity=e_.currentDocument().identity();
  for(auto row=rows_.begin();row!=rows_.end();){if(row->first.first==identity&&std::none_of(state.entries.begin(),state.entries.end(),[&](const auto& entry){return entry.id==row->first.second;}))row=rows_.erase(row);else ++row;}
  gfx::Rect damaged;g.saveClip();g.clipRect(viewport);
  for(auto item=state.entries.rbegin();item!=state.entries.rend();++item){
   std::u32string text=item->label;if(functions()&&!item->function.empty())text+=U"（"+item->function+U"）";
   // Legacy max-width belongs to the flex container; align-items:flex-end
   // preserves each card's intrinsic width. There is no text-overflow ellipsis.
   const int width=std::max(28,e_.font_.measure(text)+2*UiSpacing::padding),height=UiSpacing::labelHeight+2*UiSpacing::related;const auto life=ui_motion::level==ui_motion::Level::Off?std::pair<double,double>{1,0}:key_display::life(*item,time);
   const gfx::Point origin{right-int(std::ceil(width*scale)),bottom-int(std::ceil(height*scale))+int(std::lround(life.second*scale))};const gfx::Rect physical(origin.x,origin.y,int(std::ceil(width*scale)),int(std::ceil(height*scale)));damaged|=physical;
   auto& row=rows_[{identity,item->id}];const std::array<gfx::Color,3> colors{e_.skin_["panel"],e_.skin_["accent"],e_.skin_["text"]};
   if(!row.image||row.text!=text||row.width!=width||row.colors!=colors){row.text=text;row.width=width;row.colors=colors;row.image=os::instance()->makeRgbaSurface(width,height);row.image->clear();ui::Graphics local(row.image);PixelStatusToast toast(e_.font_,e_.skin_);toast.text=std::move(text);toast.paintLocal(local,{0,0,width,height});}
   ui::Paint opacity(gfx::rgba(255,255,255,int(std::lround(life.first*255))));g.drawSurface(row.image.get(),{0,0,width,height},physical,os::Sampling(os::Sampling::Filter::Nearest),&opacity);bottom-=int(std::ceil((height+3)*scale));
  }
  g.restoreClip();damaged.enlargeXW(2*uiScale);damaged.enlargeYH(6*uiScale);damage[e_.currentDocument().identity()]=damaged&viewport;
 }
};
void observeKeyDisplay(Editor& e,ui::Message* event){KeyDisplayController::get(e)->observe(event);}
void paintKeyDisplay(Editor& e,ui::Graphics& g){KeyDisplayController::get(e)->paint(g);}
void syncKeyDisplay(Editor& e){KeyDisplayController::get(e)->sync();}
}

namespace moon::editor {
void Editor::smokeKeyDisplay(){
 auto require=[](bool ok,const char* why){if(!ok)throw std::runtime_error(why);};smoke_=true;documentOpen_=true;homeOpen_=false;pending_=Pending::None;replaceDocumentForSmoke(Document(32,24));commands_[1]->Click();refresh();requestFocus();
 const auto original=runtimePreferences_;runtimePreferences_.set("general.keyDisplayEnabled","true");runtimePreferences_.set("general.keyDisplayFunction","true");runtimePreferences_.set("general.keyDisplayDuration.Select","0");auto controller=KeyDisplayController::get(*this);controller->sync();const auto id=currentDocument().identity();auto& state=controller->sessions[id];
 const auto pixels=currentDocument().canvasPixels();const auto history=currentDocument().historyPosition(),revision=currentDocument().revision();
 auto keyEvent=[&](ui::MessageType type,ui::KeyScancode code,ui::KeyModifiers modifiers=ui::kKeyNoneModifier,int repeat=0){ui::KeyMessage event(type,code,modifiers,0,repeat);observeKeyDisplay(*this,&event);};
 keyEvent(ui::kKeyDownMessage,ui::kKeyLControl,ui::kKeyCtrlModifier);require(state.entries.empty(),"Native modifier-only waits for release");keyEvent(ui::kKeyDownMessage,ui::kKeyZ,ui::kKeyCtrlModifier);require(state.entries.size()==1&&state.entries.back().label==U"Ctrl+Z"&&state.entries.back().function==shortcuts::find("undo")->label,"Native document-scoped key label without hover");keyEvent(ui::kKeyDownMessage,ui::kKeyZ,ui::kKeyCtrlModifier,1);require(state.entries.size()==2,"Native undo repeat visible");keyEvent(ui::kKeyUpMessage,ui::kKeyZ,ui::kKeyCtrlModifier);keyEvent(ui::kKeyUpMessage,ui::kKeyLControl);require(state.entries.size()==2,"Native key releases do not duplicate chord");
 keyEvent(ui::kKeyDownMessage,ui::kKeyA,ui::kKeyNoneModifier,1);require(state.entries.size()==2,"Native repeated ordinary key hidden");
 const auto viewport=canvasViewport();ui::MouseMessage wheel(ui::kMouseWheelMessage,os::PointerType::Mouse,ui::kButtonNone,ui::kKeyNoneModifier,viewport.center(),gfx::Point(0,-1));observeKeyDisplay(*this,&wheel);require(state.entries.size()==2,"Native plain wheel hidden");ui::MouseMessage modifiedWheel(ui::kMouseWheelMessage,os::PointerType::Mouse,ui::kButtonNone,ui::kKeyCtrlModifier,viewport.center(),gfx::Point(0,-1));observeKeyDisplay(*this,&modifiedWheel);require(state.entries.back().label==U"Ctrl+WheelUp","Native modified unbound wheel label");
 useMoveTool();currentTools().moveAutoSelect=true;ui::MouseMessage down(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyCtrlModifier,viewport.center()),up(ui::kMouseUpMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,viewport.center());const auto n=state.entries.size();observeKeyDisplay(*this,&down);require(state.entries.size()==n&&!state.mouse.empty(),"Native mouse chord waits for up");observeKeyDisplay(*this,&up);require(state.entries.size()==n+1&&state.entries.back().function==U"选择图层","Native canvas auto-select context");
 if(!frameCells_.empty()&&frameCells_.front()->isVisible()){const auto at=frameCells_.front()->bounds().center();ui::MouseMessage cellDown(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyCtrlModifier,at),cellUp(ui::kMouseUpMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyCtrlModifier,at);observeKeyDisplay(*this,&cellDown);observeKeyDisplay(*this,&cellUp);require(state.entries.back().function==U"选择动画单元格","Native actual timeline cell context");}
 const auto pendingEntries=state.entries.size();observeKeyDisplay(*this,&down);ui::FocusMessage blur(ui::kFocusLeaveMessage,this,nullptr);observeKeyDisplay(*this,&blur);observeKeyDisplay(*this,&up);require(state.mouse.empty()&&state.entries.size()==pendingEntries,"Native blur cancels mouse chord");requestFocus();
 auto row=[&](const std::string& name)->ui::Widget*{for(std::size_t i=0;i<preferences::catalog().size();++i)if(name==preferences::catalog()[i].id)return preferenceRows_[i];throw std::runtime_error("Key-display preference row missing");};
 showPreferences();auto toggle=dynamic_cast<PixelSwitch*>(row("general.keyDisplayEnabled"));require(toggle,"Native key-display toggle");if(toggle->checked())toggle->Click();require(!row("general.keyDisplayFunction")->isEnabled()&&!row("general.keyDisplaySize.Select")->isEnabled()&&!row("general.keyDisplayDuration.Select")->isEnabled(),"Native key-display dependent preferences disabled");const auto blockedEntries=state.entries.size();keyEvent(ui::kKeyDownMessage,ui::kKeyA);require(state.entries.size()==blockedEntries,"Native modal input hidden");toggle->Click();require(row("general.keyDisplayFunction")->isEnabled(),"Native key-display preferences enabled");auto sizes=dynamic_cast<PixelDropdown*>(row("general.keyDisplaySize.Select"));auto durations=dynamic_cast<PixelDropdown*>(row("general.keyDisplayDuration.Select"));require(sizes&&durations,"Native size/duration controls");sizes->setSelectedIndex(3,true);durations->setSelectedIndex(2,true);resolve(false);require(runtimePreferences_.index("general.keyDisplaySize.Select")==original.index("general.keyDisplaySize.Select")&&runtimePreferences_.index("general.keyDisplayDuration.Select")==0,"Native key-display Cancel preserves settings");
 showPreferences();sizes=dynamic_cast<PixelDropdown*>(row("general.keyDisplaySize.Select"));durations=dynamic_cast<PixelDropdown*>(row("general.keyDisplayDuration.Select"));sizes->setSelectedIndex(2,true);durations->setSelectedIndex(3,true);require(applyPreferences(),"Native key-display Apply");resolve(false);require(runtimePreferences_.index("general.keyDisplaySize.Select")==2&&controller->duration()==3000,"Native key-display applied options");requestFocus();
 const auto output=assets_.parent_path()/"key-display-test-owned";std::filesystem::create_directories(output);std::ofstream(output/"test-owned.marker")<<"key display module";
 state.clear();state.emit({"Ctrl","Z"},shortcutBindings_,true,KeyDisplayController::now()-300,3000);state.emit({"Ctrl","MouseLeft"},shortcutBindings_,true,KeyDisplayController::now()-300,3000,U"选择图层");
 auto render=[&](int size){runtimePreferences_.set("general.keyDisplaySize.Select",std::to_string(size));auto image=os::instance()->makeRgbaSurface(bounds().x2(),bounds().y2());image->clear();{ui::Graphics g(image);paintCanvas(g);}writeSmokeFrame(image.get(),output/(std::to_string(size)+".bmp"));return image;};
 for(int size=0;size<4;++size){const auto image=render(size);require(controller->damage.count(id)&&!controller->damage[id].isEmpty(),"Native key-display overlay occupies viewport");require(image->width()>0,"Native key-display rendered surface");}
 const auto previousSession=activeSession_;addProject(Document(8,8));refresh();requestFocus();keyEvent(ui::kKeyDownMessage,ui::kKeyB);require(controller->sessions[currentDocument().identity()].entries.size()==1&&controller->sessions[id].entries.size()==2,"Native key-display sessions independent");const auto old=std::find(projects_.begin(),projects_.end(),previousSession);require(old!=projects_.end(),"Key-display original session preserved");activateProject(std::size_t(old-projects_.begin()));refresh();require(controller->sessions[id].entries.size()==2,"Native key-display switch restores unexpired entries");

 // Exercise the actual Manager filter, including child-consumed input and
 // native mouse down/up registration; the observer must never consume it.
 state.clear();ui::KeyMessage filtered(ui::kKeyDownMessage,ui::kKeyF12,ui::kKeyNoneModifier,0,0);filtered.setDisplay(display());filtered.setFromFilter(true);filtered.setRecipient(this);require(!manager()->sendMessage(&filtered)&&state.entries.size()==1&&state.entries.back().label==U"F12","Actual Manager key-display filter");
 ui::MouseMessage filteredDown(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonRight,ui::kKeyCtrlModifier,canvasViewport().center()),filteredUp(ui::kMouseUpMessage,os::PointerType::Mouse,ui::kButtonRight,ui::kKeyNoneModifier,canvasViewport().center());for(auto event:{&filteredDown,&filteredUp}){event->setDisplay(display());event->setFromFilter(true);event->setRecipient(this);manager()->sendMessage(event);}require(state.entries.back().label==U"Ctrl+鼠标右键"&&state.mouse.empty(),"Actual Manager mouse filter pairing");
 // Capture the exact final damage rectangle, then expire through the real UI
 // timer while this diagnostic yields to the nested event loop.
 state.clear();
 ui::Window wait(ui::Window::WithoutTitleBar);wait.setDisplay(display(),false);wait.setBounds({bounds().x,bounds().y,40,40});ui::Timer finish(90,&wait);finish.Tick.connect([&]{finish.stop();wait.closeWindow(nullptr);});controller->sync();keyEvent(ui::kKeyDownMessage,ui::kKeyF11);for(auto& entry:state.entries)entry.started=KeyDisplayController::now()-entry.duration;finish.start();wait.openWindowInForeground();require(state.entries.empty(),"Actual UI timer expires key-display entries");requestFocus();
 require(currentDocument().canvasPixels()==pixels&&currentDocument().historyPosition()==history&&currentDocument().revision()==revision,"Key display must not change artwork or history");
 runtimePreferences_.set("general.keyDisplayEnabled","false");syncKeyDisplay(*this);for(const auto& [session,s]:controller->sessions)require(s.entries.empty()&&s.held.empty()&&s.mouse.empty(),"Disabling clears every session");runtimePreferences_=original;syncKeyDisplay(*this);replaceDocumentForSmoke(Document());refresh();
}
}
