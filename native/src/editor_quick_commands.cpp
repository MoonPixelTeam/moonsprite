#include "editor.h"
#include "loop_number_entry.h"
#include "native_control_motion.h"
#include "tablet_input_pad.h"
#include "sprite_sheet_preview.h"
#include "native_app_luminance.h"
#include "native_ui_motion_layers.h"
#include "native_ui_content_motion.h"
#include "ui/message_loop.h"
#include "native_extension_bridge.h"
#include "image_resize_task.h"
#include "ui_frame_capture.h"
#include "quick_command_metadata.h"
#include "quick_command_tooltip.h"
#include "quick_command_composite.h"
#include "quick_command_drag_handle.h"
#include "extension_editor_events.h"
#include <winrt/base.h>
#include "ui/property.h"
namespace moon::editor {
namespace {
// EditorCanvasHost.tsx mounts a bar per canvas. Inactive document bars remain
// collapsed; the first toggle activates that document and expands its bar.
struct PaneQuickBars final:ui::Property {
 std::map<std::uint64_t,std::array<QuickCommandBar*,4>> bars;
 PaneQuickBars():ui::Property("moonsprite.pane-quick-bars"){}
};
const quick::Metadata* metadata(const std::string& id){for(auto& m:quick::metadata)if(id==m.id)return &m;return nullptr;}
std::string utf8(const std::u16string& value){return winrt::to_string(winrt::hstring(reinterpret_cast<const wchar_t*>(value.data()),std::uint32_t(value.size())));}
std::u16string utf16(const std::string& value){auto s=winrt::to_hstring(value);return {reinterpret_cast<const char16_t*>(s.data()),s.size()};}
}
void Editor::initializeQuickCommands(){
 auto it=runtimePreferences_.values.find("quickCommands.bars.json");if(it!=runtimePreferences_.values.end())quickBarsConfig_=quick::parseBars(it->second);
 quickBarsDraft_=quickBarsConfig_;
 for(unsigned i=0;i<4;++i)quickPreferenceCollapsed_[i]=quickBarsDraft_[i].edge==quick::Edge::None;
 for(auto& m:quick::metadata)for(auto suffix:{"","-disabled"}){const auto name=std::string(m.icon)+suffix;if(!toolIcons_.assets.patches.count(name))toolIcons_.assets.patches[name]=importSkinPng(assets_/"utility-icons"/(name+".png"),32);}
 for(unsigned i=0;i<4;++i){auto b=new QuickCommandBar(font_,skin_,toolIcons_);addChild(b);quickBars_[i]=b;
  b->setProperty(std::make_shared<quick::Composite>([this](ui::Widget& widget,ui::PaintEvent& event,const quick::Composite::Paint& paint){compositeControl(widget,event,paint);}));
  b->setProperty(std::make_shared<quick::ShortcutTooltip>([this](const std::string& id){return quick::primaryShortcut(shortcutBindings_,id);}));
  b->changed=[this,i](const quick::Bar& bar){quickBarsConfig_[i]=bar;saveQuickCommands();syncQuickCommands();};
  b->enabled=[this](const std::string& id){return quickCommandEnabled(id);};b->checked=[this](const std::string& id){auto m=metadata(id);if(id=="selectionOutline")return bool(currentDocument().selection())&&currentView().showSelectionOutline;return m&&menuCommands_.checked(m->command);};
  b->execute=[this](const std::string& id,bool right){runQuickCommand(id,right);};b->settings=[this]{preferenceSection_=1;showPreferences();};
 }
}
void Editor::saveQuickCommands(){try{if(!runtimePreferencesReadable_)throw std::runtime_error("原首选项读取失败，未覆盖");auto next=runtimePreferences_;next.values["quickCommands.bars.json"]=quick::encodeBars(quickBarsConfig_);if(!smoke_){auto text=next.encode();auto path=palettePreferencePath().parent_path()/"editor-preferences.txt";std::filesystem::create_directories(path.parent_path());writeExportBytesAtomic(path,{text.begin(),text.end()});}runtimePreferences_=std::move(next);}catch(const std::exception& e){status_=U"快捷指令栏保存失败："+unicodeText(e.what());}}
void Editor::syncQuickCommands(){
 auto panes=std::dynamic_pointer_cast<PaneQuickBars>(getProperty("moonsprite.pane-quick-bars"));
 if(!panes){panes=std::make_shared<PaneQuickBars>();setProperty(panes);}
 // Widgets are parent-owned, and removed before discarding their identity.
 for(auto it=panes->bars.begin();it!=panes->bars.end();){
  const bool exists=std::any_of(projects_.begin(),projects_.end(),[&](const auto& session){return session->value->identity()==it->first;});
  if(!exists){for(auto bar:it->second){removeChild(bar);delete bar;}it=panes->bars.erase(it);}else ++it;
 }
 if((documentPanes_.visible()||!documentPanes_.floating.empty())&&!advancedActive())for(const auto& session:projects_){
  const auto identity=session->value->identity();if(session==activeSession_||documentPaneBounds(std::to_string(identity)).isEmpty())continue;
  if(!panes->bars.count(identity)){
   auto& bars=panes->bars[identity];
   for(unsigned i=0;i<4;++i){auto b=new QuickCommandBar(font_,skin_,toolIcons_);addChild(b);bars[i]=b;b->setVisible(false);b->setProperty(std::make_shared<ui::Property>("moonsprite.document-controls."+std::to_string(identity)));
    b->setProperty(std::make_shared<quick::Composite>([this](ui::Widget& widget,ui::PaintEvent& event,const quick::Composite::Paint& paint){compositeControl(widget,event,paint);}));
    b->setProperty(std::make_shared<quick::ShortcutTooltip>([this](const std::string& id){return quick::primaryShortcut(shortcutBindings_,id);}));
    b->changed=[this,identity,i](const quick::Bar& value){
     const auto requested=value;
     const auto it=std::find_if(projects_.begin(),projects_.end(),[&](const auto& owner){return owner->value->identity()==identity;});if(it==projects_.end()||pending_!=Pending::None)return;
     const auto index=std::size_t(it-projects_.begin());activateProject(index);if(currentDocument().identity()!=identity)return;
     quickBarsConfig_[i]=requested;saveQuickCommands();syncQuickCommands();
    };
   }
  }
 }
 for(auto& [identity,bars]:panes->bars){
  const auto area=documentPaneBounds(std::to_string(identity));
  for(unsigned i=0;i<4;++i){auto b=bars[i];const bool show=!getProperty("moonsprite.pane-return-preview."+std::to_string(identity))&&documentOpen_&&!homeOpen_&&!advancedActive()&&(documentPanes_.visible()||!documentPanes_.floating.empty())&&identity!=currentDocument().identity()&&!area.isEmpty()&&runtimePreferences_.flag("quickCommands.quickCommandBarEnabled")&&quickBarsConfig_[i].edge!=quick::Edge::None;
   b->setVisible(show);if(show){auto collapsed=quickBarsConfig_[i];collapsed.expanded=false;b->sync(collapsed,area,runtimePreferences_.flag("quickCommands.quickCommandBarTranslucent"),pending_==Pending::None&&!historyGestureBusy());}
  }
 }
 for(unsigned i=0;i<4;++i)if(auto b=quickBars_[i]){for(const auto& session:projects_)b->removeProperty("moonsprite.document-controls."+std::to_string(session->value->identity()));b->setProperty(std::make_shared<ui::Property>("moonsprite.document-controls."+std::to_string(currentDocument().identity())));const bool show=!getProperty("moonsprite.pane-return-preview."+std::to_string(currentDocument().identity()))&&documentOpen_&&!homeOpen_&&runtimePreferences_.flag("quickCommands.quickCommandBarEnabled")&&quickBarsConfig_[i].edge!=quick::Edge::None;
  b->setVisible(show);if(show)b->sync(quickBarsConfig_[i],canvasViewport(),runtimePreferences_.flag("quickCommands.quickCommandBarTranslucent"),pending_==Pending::None&&!historyGestureBusy());
  if(show&&gradientPending_){for(auto control:gradientControls_)if(control.first->isVisible()&&control.first->bounds().intersects(b->bounds())){b->setVisible(false);break;}}}
}
bool Editor::quickCommandEnabled(const std::string& id)const{
 if(!documentOpen_||homeOpen_||pending_!=Pending::None||historyGestureBusy()||imageResizeTask_)return false;
 if(id=="deleteSelection")return bool(currentDocument().selection());
 if(id=="swapForegroundBackground")return true;
 if(id=="detectImageScale")return true;
 const auto* m=metadata(id);if(!m||!menuCommands_.connected(m->command)||!menuCommands_.enabled(m->command))return false;
 if(auto it=menuItems_.find(m->command);it!=menuItems_.end()&&it->second->available&&!it->second->available())return false;
 return true;
}
void Editor::runQuickCommand(const std::string& id,bool right){
 if(pending_!=Pending::None)return;
 if(right){if(id=="fillForeground"){if(quickCommandEnabled(id)){if(currentDocument().fillSelectionOrCanvas(currentDocument().palette().secondary))publishNativeOperation(*this,"fill.completed",currentDocument().identity());refresh();}}else if(id=="customGrid")showCustomGridSettings();else if(id=="pixelGrid"||id=="relativeLuminance"){preferenceSection_=2;showPreferences();}return;}
 paletteFocused_=false;if(!quickCommandEnabled(id))return;
 if(id=="detectImageScale"){try{quickResize_=resizeDetecting_=true;imageResizeTask_=std::make_shared<ImageResizeTask>(currentDocument(),currentDocument().width(),currentDocument().height(),ImageInterpolation::Nearest,imageResizeExecutor_,true);imageResizeTimer_.start();status_=U"正在识别像素倍率…";}catch(const std::exception& e){quickResize_=resizeDetecting_=false;status_=unicodeText(e.what());}}
 else if(id=="tileRepeatX"||id=="tileRepeatY"||id=="tileRepeatBoth"){const auto mode=id=="tileRepeatX"?repeat::Mode::X:id=="tileRepeatY"?repeat::Mode::Y:repeat::Mode::Both;setTileRepeat(tileRepeatIdentity_==currentDocument().identity()&&currentView().tileRepeat==mode?repeat::Mode::Off:mode);}
 else if(id=="quickAntiAlias")openAntiAlias();
 else if(id=="swapForegroundBackground"){swapSharedColors();}
 else if(id=="deleteSelection")currentDocument().deleteSelectedPixels();
 else if(auto m=metadata(id))menuCommands_.invoke(m->command);
 refresh();
}
void Editor::syncQuickPreferenceValues(){
 for(unsigned i=0;i<4;++i){const auto key="quickCommands.bar"+std::to_string(i)+".";auto& b=quickBarsDraft_[i];runtimePreferenceDraft_.values[key+"name"]=utf8(b.name);runtimePreferenceDraft_.values[key+"edge"]=std::to_string(int(b.edge));for(auto& c:b.commands)runtimePreferenceDraft_.values[key+"command."+c.id]=c.enabled?"true":"false";}
}
void Editor::quickPreferenceChanged(const std::string& key,const std::string& value){
 if(key.rfind("quickCommands.bar",0)!=0||key.size()<20)return;const int i=key[17]-'0';if(i<0||i>=4)return;auto& b=quickBarsDraft_[i];auto part=key.substr(19);
 if(part=="name"){b.name=utf16(value);if(b.name.size()>32)b.name.resize(32);}else if(part=="edge"){b.edge=quick::Edge(std::stoi(value));quickPreferenceCollapsed_[i]=b.edge==quick::Edge::None;}else if(part.rfind("command.",0)==0){const auto id=part.substr(8);auto found=std::find_if(b.commands.begin(),b.commands.end(),[&](auto& c){return c.id==id;});if(found==b.commands.end())return;const bool enabled=value=="true";if(!enabled&&found->enabled&&std::count_if(b.commands.begin(),b.commands.end(),[](auto& c){return c.enabled;})==1)return;auto item=*found;item.enabled=enabled;std::vector<quick::Command> next;for(auto c:b.commands)if(c.id!=id&&c.enabled)next.push_back(c);next.push_back(item);for(auto c:b.commands)if(c.id!=id&&!c.enabled)next.push_back(c);b.commands=std::move(next);}
}
bool Editor::quickPreferenceHidden(const std::string& key)const{return key.rfind("quickCommands.bar",0)==0&&key.size()>19&&key.substr(19).rfind("command.",0)==0&&quickPreferenceCollapsed_[key[17]-'0'];}
void Editor::quickPreferenceAction(const std::string& key){const int i=key[17]-'0';if(i<0||i>=4)return;quickPreferenceCollapsed_[i]=!quickPreferenceCollapsed_[i];syncPreferenceCatalog();layoutModal();invalidate();}
void Editor::smokeQuickCommands(){
 {ui::Widget action(ui::kGenericWidget);ui_motion::markActionContent(action);const auto prior=ui_motion::level;struct RestoreActionLevel{ui_motion::Level value;~RestoreActionLevel(){ui_motion::configure(value);}}restore{prior};ui_motion::configure(ui_motion::Level::Full);if(ui_motion::actionContentOffset(action,false)!=0||ui_motion::actionContentOffset(action,true)!=1)throw std::runtime_error("Unwrapped action padding feedback must be immediate one pixel");ui_motion::markActionContent(action,true);ui_motion::actionContentOffset(action,false);ui_motion::actionContentOffset(action,true);auto state=ui_motion::WidgetState::get(action);if(!state->values.at("button-icon-press").running())throw std::runtime_error("Wrapped action content must use original fast transition");ui_motion::configure(ui_motion::Level::Off);if(ui_motion::actionContentOffset(action,true)!=0||state->timer.isRunning())throw std::runtime_error("Action Off retains press motion");}

 smoke_=true;homeOpen_=false;documentOpen_=true;runtimePreferences_.values["quickCommands.quickCommandBarEnabled"]="true";const auto saved=quickBarsConfig_;const auto revision=currentDocument().revision();quickBarsConfig_=quick::defaultBars();refresh();const auto beforeBarState=extensionEditorSnapshot();if(!quickBars_[0]->isVisible())throw std::runtime_error("Quick bar invisible");quickBars_[0]->smoke();if(!quickBarsConfig_[0].expanded||currentDocument().revision()!=revision)throw std::runtime_error("Quick bar toggle/history");if(!extension::changedEditorEvents(beforeBarState,extensionEditorSnapshot()).empty())throw std::runtime_error("Quick bar preferences emitted workspace view events");
 {
  const auto prior=ui_motion::level;struct RestoreMotion{ui_motion::Level value;~RestoreMotion(){ui_motion::configure(value);}}restoreMotion{prior};ui_motion::configure(ui_motion::Level::Full);
  const auto identity=currentDocument().identity(),history=currentDocument().historyPosition(),contentRevision=currentDocument().revision();const auto pixels=currentDocument().pixels();openImageResize();auto group=ui_motion::EmbeddedEntranceLayer::find(*this);if(pending_!=Pending::ImageResize||!group||!ui_motion::EmbeddedEntranceLayer::active(*this)||group->opacity()>=1)throw std::runtime_error("Actual sibling modal entrance missing");auto surface=group->surface();const auto back=display()->backLayer()->surface();if(group->surfaceFor(*resizeInputs_[0],back)!=surface||group->surfaceFor(*homeButton_,back))throw std::runtime_error("Modal group did not retain exact control ownership");
  bool done=false;int ticks=0;ui::Timer wait(16,this);wait.Tick.connect([&]{if(++ticks>40||!ui_motion::EmbeddedEntranceLayer::active(*this)){wait.stop();done=true;}});wait.start();ui::MessageLoop loop(manager());while(!done)loop.pumpMessages();wait.stop();if(ui_motion::EmbeddedEntranceLayer::active(*this))throw std::runtime_error("Sibling modal entrance failed to settle");{os::SurfaceLock lock(surface.get());const auto center=resizeInputs_[0]->bounds().center();if(!(surface->getPixel(center.x,center.y)>>24))throw std::runtime_error("Native modal child not rendered to completed group");}resolve(false);if(pending_!=Pending::None||currentDocument().identity()!=identity||currentDocument().historyPosition()!=history||currentDocument().revision()!=contentRevision||currentDocument().pixels()!=pixels)throw std::runtime_error("Modal animation changed artwork/history or cancel");
 }
 {
  const auto prior=ui_motion::level;const auto savedDock=docking_;const bool savedLayers=layersPanelOpen_;const auto priorCanvas=currentView().canvas;
  struct RestoreLayoutMotion{std::function<void()> run;~RestoreLayoutMotion(){run();}}restore{[&]{ui_motion::configure(ui_motion::Level::Off);docking_=savedDock;layersPanelOpen_=savedLayers;refresh();currentView().canvas=priorCanvas;ui_motion::configure(prior);refresh();}};
  ui_motion::configure(ui_motion::Level::Full);docking_.custom=false;layersPanelOpen_=true;refresh();
  auto wait=[&](int milliseconds){bool done=false;ui::Timer timer(milliseconds,this);timer.Tick.connect([&]{timer.stop();done=true;});timer.start();ui::MessageLoop loop(manager());while(!done)loop.pumpMessages();};
  wait(150);
  const auto before=canvasFullViewport();const auto anchor=canvasDocumentPoint(canvasViewport().center());const auto content=currentDocument().pixels();const auto history=currentDocument().historyPosition(),revision=currentDocument().revision();
  layersPanelOpen_=false;refresh();const auto start=canvasFullViewport();
  if(start!=before)throw std::runtime_error("Workspace panel transition skipped original starting grid");
  wait(24);const auto middle=canvasFullViewport();if(middle.h<before.h)throw std::runtime_error("Workspace transition moved in wrong direction");
  const auto published=canvasFullViewport();if(canvasFullViewport()!=published||workspaceLayout(uiLogical(clientBounds())).workspaceContent().h+2<before.h/uiScale)throw std::runtime_error("Workspace paint/hit geometry not published consistently");
  wait(150);const auto final=canvasFullViewport();const auto raw=Layout(uiLogical(clientBounds()),false,dockWidth_,paletteShare_,timelineHeight_,toolRailSide_,int(toolRail_.size())).workspaceContent();const auto expected=toDisplay({raw.x+1,raw.y+1,raw.w-1,raw.h-2});
  if(final!=expected||final.h<=before.h)throw std::runtime_error("Workspace transition failed to reach original Layout geometry");
  const auto afterAnchor=canvasDocumentPoint(canvasViewport().center());if(std::abs(anchor.x-afterAnchor.x)>.01||std::abs(anchor.y-afterAnchor.y)>.01)throw std::runtime_error("Workspace transition displaced canvas anchor twice");
  layersPanelOpen_=true;refresh();ui_motion::configure(ui_motion::Level::Off);if(canvasFullViewport()!=before||ui_motion::WidgetState::get(*this)->timer.isRunning())throw std::runtime_error("Off failed to settle workspace layout/timer");
  if(currentDocument().pixels()!=content||currentDocument().historyPosition()!=history||currentDocument().revision()!=revision)throw std::runtime_error("Workspace transition changed artwork/history");
 }
 {
  const auto prior=ui_motion::level;const auto savedDock=docking_;const auto savedView=currentView().canvas;
  const auto content=currentDocument().pixels();const auto history=currentDocument().historyPosition(),revision=currentDocument().revision();
  struct RestoreCustomMotion{std::function<void()> run;~RestoreCustomMotion(){run();}}restore{[&]{ui_motion::configure(ui_motion::Level::Off);docking_=savedDock;refresh();currentView().canvas=savedView;ui_motion::configure(prior);refresh();}};
  auto require=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
  auto wait=[&](int ms){bool done=false;ui::Timer timer(ms,this);timer.Tick.connect([&]{timer.stop();done=true;});timer.start();ui::MessageLoop loop(manager());while(!done)loop.pumpMessages();};
  const auto rc=uiLogical(clientBounds());auto raw=[&]{return docking_.layout(dockArea(rc),columnVisibility(),Layout::gap,floatingArea(rc));};
  auto finalMatches=[&]{const auto expected=raw(),actual=columnGeometry(rc);require(actual.canvas==expected.canvas,"Custom workspace final canvas differs from original docking model");for(int id=0;id<panels::columnCount;++id)if(expected.shown[id]&&!(actual.panel[id]==expected.panel[id])){auto rect=[](const panels::Rect& r){return std::to_string(r.x)+","+std::to_string(r.y)+","+std::to_string(r.w)+","+std::to_string(r.h);};throw std::runtime_error("Custom workspace final panel differs: id="+std::to_string(id)+" actual="+rect(actual.panel[id])+" expected="+rect(expected.panel[id])+" level="+std::to_string(int(ui_motion::level))+" left="+std::to_string(docking_.leftWidth));}};
  ui_motion::configure(ui_motion::Level::Off);initializeDocking();docking_.custom=true;docking_.place(0,panels::Dock::Left,-1,true,false,{120,100,220,180});docking_.leftWidth=140;refresh();finalMatches();
  ui_motion::configure(ui_motion::Level::Full);refresh();wait(150);const auto before=columnGeometry(rc);const auto initialWidth=docking_.leftWidth;
  docking_.leftWidth=initialWidth+24;refresh();require(columnGeometry(rc).canvas==before.canvas,"Custom width transition skipped published start");wait(24);const auto middle=columnGeometry(rc);
  docking_.leftWidth=initialWidth+12;refresh();require(columnGeometry(rc).canvas==middle.canvas,"Custom retarget jumped instead of using published geometry");wait(160);finalMatches();
  docking_.leftWidth=initialWidth+20;refresh();ui_motion::finishStyles();finalMatches();
  docking_.leftWidth=initialWidth+8;refresh();ui_motion::configure(ui_motion::Level::Off);refresh();finalMatches();require(!getProperty("moonsprite.workspace-motion"),"Off retained custom workspace geometry state");
  ui_motion::configure(ui_motion::Level::Full);refresh();docking_.place(0,panels::Dock::Floating,-1,true,false,{120,100,220,180});refresh();wait(160);finalMatches();
  auto group=ui_motion::EmbeddedEntranceLayer::find(*this,(std::string(ui_motion::columnEntrancePrefix)+"0").c_str());if(group&&group->uiLayer())require(!ui_motion::planeParent(group->uiLayer()),"Custom floating group retained old dock parent");
  docking_.place(0,panels::Dock::Left,-1,true,false,{120,100,220,180});refresh();wait(160);finalMatches();
  for(const auto& [key,plane]:ui_motion::compositionPlanes){std::set<ui::UILayer*> seen;for(auto current=plane.layer;current;current=ui_motion::planeParent(current))require(seen.insert(current.get()).second,"Custom redock created a composition parent cycle");}
  ui_motion::configure(ui_motion::Level::Off);refresh();finalMatches();require(currentDocument().pixels()==content&&currentDocument().historyPosition()==history&&currentDocument().revision()==revision,"Custom motion changed artwork or history");
 }
 {
  const auto prior=ui_motion::level;const bool savedPalette=palettePanelOpen_;const auto originalCanvas=currentView().canvas;
  struct RestoreColumn{std::function<void()> run;~RestoreColumn(){run();}}restore{[&]{ui_motion::configure(ui_motion::Level::Off);palettePanelOpen_=savedPalette;refresh();currentView().canvas=originalCanvas;ui_motion::configure(prior);refresh();}};
  const auto content=currentDocument().pixels();const auto history=currentDocument().historyPosition(),revision=currentDocument().revision();
  ui_motion::configure(ui_motion::Level::Full);palettePanelOpen_=false;refresh();palettePanelOpen_=true;refresh();
  const auto key=std::string(ui_motion::columnEntrancePrefix)+"0";auto group=ui_motion::EmbeddedEntranceLayer::find(*this,key.c_str());
  if(!group||!ui_motion::EmbeddedEntranceLayer::active(*this,key.c_str())||group->opacity()>=1)throw std::runtime_error("Palette column did not mount its original native group");
  const auto source=group->surface(),back=display()->backLayer()->surface();
  if(ui_motion::EntranceLayer::paintSurface(*primaryRole_,back)!=source||ui_motion::EntranceLayer::paintSurface(*paletteActions_,back)!=source||ui_motion::EntranceLayer::paintSurface(*topActions_[0],back)==source)throw std::runtime_error("Column group changed control ownership");
  manager()->invalidate();manager()->flushRedraw();manager()->dispatchMessages();
  const auto r=columnGeometry(uiLogical(bounds())).panel[0];const auto frame=toDisplay({r.x,r.y,r.w,r.h});
  bool material=false,separate=false;{os::SurfaceLock sourceLock(source.get()),backLock(back.get());for(int y=std::max(0,frame.y);y<std::min(source->height(),frame.y2())&&!separate;++y)for(int x=std::max(0,frame.x);x<std::min(source->width(),frame.x2());++x){const auto pixel=source->getPixel(x,y);if(gfx::geta(pixel)==255&&pixel!=skin_["background"]){material=true;if(back->getPixel(x,y)==skin_["background"]){separate=true;break;}}}}
  if(!material||!separate)throw std::runtime_error("Column background still paints opaque in the original back layer");
  bool composed=false,ancestorComposed=false;int observedFrames=0;std::string stackFrame="mountedParent="+std::to_string(bool(ui_motion::planeParent(group->uiLayer())));const auto mountedStack=stackFrame;const auto priorObserver=app_luminance::compositionObserver;
  app_luminance::compositionObserver=[&](os::Surface* completed){
   if(priorObserver)priorObserver(completed);if((composed&&ancestorComposed)||!ui_motion::EmbeddedEntranceLayer::active(*this,key.c_str()))return;
   ++observedFrames;int alpha=group->uiLayer()->paint().skPaint().getAlpha();stackFrame="a="+std::to_string(alpha)+" parent="+std::to_string(bool(ui_motion::planeParent(group->uiLayer())));if(alpha<=0||alpha>=255)return;
   if(ui_motion::planeParent(group->uiLayer())&&!group->descendsFrom(std::string(ui_motion::dockStackEntrancePrefix)+std::to_string(int(docking_.custom?docking_.groups[docking_.groupOf(0)].dock:panels::Dock::Left))))throw std::runtime_error("Dock column lost its actual stack ancestor");
   for(auto parent=ui_motion::planeParent(group->uiLayer());parent;parent=ui_motion::planeParent(parent)){
    const auto parentAlpha=parent->paint().skPaint().getAlpha();stackFrame+=" parentAlpha="+std::to_string(parentAlpha);if(parentAlpha<=0)return;alpha=(alpha*parentAlpha+127)/255;ancestorComposed|=parentAlpha<255;
   }
   os::SurfaceLock sourceLock(source.get()),backLock(back.get()),completedLock(completed);
   for(int y=std::max(0,frame.y);y<std::min(source->height(),frame.y2());++y)for(int x=std::max(0,frame.x);x<std::min(source->width(),frame.x2());++x){const auto from=source->getPixel(x,y),base=back->getPixel(x,y);if(gfx::geta(from)!=255||base!=skin_["background"]||from==base)continue;const auto actual=completed->getPixel(x,y);auto close=[&](int front,int behind,int observed){return std::abs(observed-(front*alpha+behind*(255-alpha)+127)/255)<=2;};if(!close(gfx::getr(from),gfx::getr(base),gfx::getr(actual))||!close(gfx::getg(from),gfx::getg(base),gfx::getg(actual))||!close(gfx::getb(from),gfx::getb(base),gfx::getb(actual)))throw std::runtime_error("Completed column UI compositor did not blend the whole group");composed=true;return;}
  };
  bool done=false;ui::Timer wait(170,this);wait.Tick.connect([&]{wait.stop();done=true;});wait.start();ui::MessageLoop loop(manager());
  try{while(!done)loop.pumpMessages();}catch(...){app_luminance::compositionObserver=priorObserver;throw;}app_luminance::compositionObserver=priorObserver;
  if(!composed)throw std::runtime_error("Column/stack fractional composition: "+mountedStack+" frames="+std::to_string(observedFrames)+" composed="+std::to_string(composed)+" ancestor="+std::to_string(ancestorComposed)+" "+stackFrame);
  if(ui_motion::EmbeddedEntranceLayer::active(*this,key.c_str()))throw std::runtime_error("Column group failed to settle and release target");
  palettePanelOpen_=false;refresh();palettePanelOpen_=true;refresh();ui_motion::configure(ui_motion::Level::Off);
  if(ui_motion::EmbeddedEntranceLayer::active(*this,key.c_str()))throw std::runtime_error("Off retained column group");
  // Keep the timed child-pixel check independent of a full layout rebuild.
  // Actual home/workspace mount verifies stack ancestry without assuming the
  // first expensive complete paint finishes before the CSS120ms duration.
  ui_motion::configure(ui_motion::Level::Full);homeOpen_=true;refresh();homeOpen_=false;refresh();
  group=ui_motion::EmbeddedEntranceLayer::find(*this,key.c_str());
  if(!group||!group->uiLayer()||!ui_motion::planeParent(group->uiLayer())||!group->descendsFrom(std::string(ui_motion::dockStackEntrancePrefix)+std::to_string(int(docking_.custom?docking_.groups[docking_.groupOf(0)].dock:panels::Dock::Left))))throw std::runtime_error("Workspace mount did not restore the actual dock-stack ancestry");
  const auto workspace=ui_motion::EmbeddedEntranceLayer::find(*this,ui_motion::workspaceEntranceKey);const auto stack=ui_motion::planeParent(group->uiLayer());
  if(!workspace||!workspace->uiLayer()||ui_motion::planeParent(stack)!=workspace->uiLayer()||ui_motion::EntranceLayer::paintSurface(*canvasHorizontal_,back)!=workspace->surface()||ui_motion::EntranceLayer::paintSurface(*topActions_[0],back)==workspace->surface()||ui_motion::EntranceLayer::paintSurface(*documentTabNew_,back)==workspace->surface())throw std::runtime_error("Workspace root changed exact menu/tab/canvas ownership");
  const auto priorAdvanced=advancedMode_;advancedMode_=2;refresh();
  if(!workspace->uiLayer()||workspace->uiLayer()->clipRegion().bounds()!=bounds()||workspace->surface()->width()!=back->width()||workspace->surface()->height()!=back->height())throw std::runtime_error("Advanced workspace root did not follow actual viewport geometry");
  advancedMode_=priorAdvanced;refresh();
  ui_motion::configure(ui_motion::Level::Off);refresh();
  const auto savedDock=docking_;ui_motion::configure(ui_motion::Level::Full);initializeDocking();docking_.custom=true;const auto floating=panels::Rect{120,100,220,180};docking_.place(0,panels::Dock::Floating,-1,true,false,floating);refresh();
  const auto floatingBefore=columnGeometry(uiLogical(bounds())).panel[0];const auto visibleBefore=paletteLock_->bounds();if(!paletteLock_->isVisible())throw std::runtime_error("Floating drag fixture must use the visible palette lock control");const auto at=dockingTabs_[0]->bounds().center();ui::MouseMessage down(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,at);beginPanelGesture(0,down);const auto oldBlits=panelBlitMoves_;
  updatePanelGesture(at+gfx::Point(14*uiScale,9*uiScale));const auto floatingAfter=columnGeometry(uiLogical(bounds())).panel[0];
  if(floatingAfter.x==floatingBefore.x||paletteLock_->bounds()==visibleBefore||panelBlitMoves_!=oldBlits)throw std::runtime_error("Fading floating column: gesture="+std::to_string(panelGesture_.id)+" active="+std::to_string(currentDocument().active())+" pending="+std::to_string(int(pending_))+" timeline="+std::to_string(timelineGesture_.kind)+" x="+std::to_string(floatingBefore.x)+"->"+std::to_string(floatingAfter.x)+" widget="+std::to_string(visibleBefore.x)+","+std::to_string(visibleBefore.y)+"->"+std::to_string(paletteLock_->bounds().x)+","+std::to_string(paletteLock_->bounds().y)+" blits="+std::to_string(oldBlits)+"->"+std::to_string(panelBlitMoves_)+" grouped="+std::to_string(ui_motion::enteringColumn(*this,0)));
  const auto moving=ui_motion::EmbeddedEntranceLayer::find(*this,key.c_str());if(!moving||ui_motion::EntranceLayer::paintSurface(*paletteLock_,back)!=moving->surface())throw std::runtime_error("Moved floating column lost original child target");
  if(ui_motion::planeParent(moving->uiLayer()))throw std::runtime_error("Floating column became a workspace descendant");
  finishPanelGesture(false);if(!(columnGeometry(uiLogical(bounds())).panel[0]==floatingAfter))throw std::runtime_error("Finished floating drag restored stale published geometry");
  ui_motion::configure(ui_motion::Level::Off);docking_=savedDock;refresh();
  if(currentDocument().pixels()!=content||currentDocument().historyPosition()!=history||currentDocument().revision()!=revision)throw std::runtime_error("Column entrance changed artwork/history");
 }
 {
  const auto prior=ui_motion::level;struct RestoreMotion{ui_motion::Level value;~RestoreMotion(){ui_motion::configure(value);}}restoreMotion{prior};ui_motion::configure(ui_motion::Level::Full);
  const auto content=currentDocument().pixels();const auto history=currentDocument().historyPosition(),revision=currentDocument().revision();
  openLoopEditor();
  const auto rangeKey=std::string(ui_motion::settingsBodyEntrancePrefix)+"loop-range",playKey=std::string(ui_motion::settingsBodyEntrancePrefix)+"loop-playback";
  const auto range=ui_motion::EmbeddedEntranceLayer::find(*this,rangeKey.c_str()),play=ui_motion::EmbeddedEntranceLayer::find(*this,playKey.c_str()),modal=ui_motion::EmbeddedEntranceLayer::find(*this);
  const auto back=display()->backLayer()->surface();
  if(!range||!play||!modal||!range->uiLayer()||!play->uiLayer()||ui_motion::planeParent(range->uiLayer())!=modal->uiLayer()||ui_motion::planeParent(play->uiLayer())!=modal->uiLayer()||ui_motion::EntranceLayer::paintSurface(*loopInputs_[1],back)!=range->surface()||ui_motion::EntranceLayer::paintSurface(*loopDirection_,back)!=play->surface()||ui_motion::EntranceLayer::paintSurface(*loopInputs_[0],back)!=modal->surface())throw std::runtime_error("Loop SettingsSection body/native ownership mismatch");
  manager()->invalidate();manager()->flushRedraw();manager()->dispatchMessages();
  const auto loopModal=modalBounds(uiLogical(clientBounds()));const auto preview=toDisplay({loopModal.x+6,loopModal.y+LoopFormLayout::rangeBar,loopModal.w-12,5});const auto sample=preview.center();
  {os::SurfaceLock lock(range->surface().get());if(gfx::geta(range->surface()->getPixel(sample.x,sample.y))!=255)throw std::runtime_error("Loop range preview did not enter with its existing controls");}
  resolve(false);if(ui_motion::EmbeddedEntranceLayer::active(*this,rangeKey.c_str())||ui_motion::EmbeddedEntranceLayer::active(*this,playKey.c_str()))throw std::runtime_error("Loop close retained SettingsSection body");
  openSpriteSheet();const auto layoutKey=std::string(ui_motion::settingsBodyEntrancePrefix)+"sheet-layout",sourceKey=std::string(ui_motion::settingsBodyEntrancePrefix)+"sheet-source";
  const auto layout=ui_motion::EmbeddedEntranceLayer::find(*this,layoutKey.c_str());
  if(!layout||!layout->uiLayer()||!ui_motion::nestedInDisplay(*display(),layout->uiLayer())||ui_motion::EntranceLayer::paintSurface(*sheetButtons_[4],back)!=layout->surface())throw std::runtime_error("Sprite sheet layout body ownership mismatch");
  sheetPages_[1]->Click();
  const auto sourceGroup=ui_motion::EmbeddedEntranceLayer::find(*this,sourceKey.c_str());
  if(!sourceGroup||!sourceGroup->uiLayer()||ui_motion::EntranceLayer::paintSurface(*sheetButtons_[2],back)!=sourceGroup->surface()||ui_motion::EmbeddedEntranceLayer::active(*this,layoutKey.c_str()))throw std::runtime_error("Sprite sheet source page body mismatch");
  sheetPages_[2]->Click();sheetFile_->Click();
  const auto outputKey=std::string(ui_motion::settingsBodyEntrancePrefix)+"sheet-output";
  const auto output=ui_motion::EmbeddedEntranceLayer::find(*this,outputKey.c_str());
  if(!output||!output->uiLayer()||ui_motion::EntranceLayer::paintSurface(*sheetName_,back)!=output->surface()||ui_motion::EmbeddedEntranceLayer::active(*this,sourceKey.c_str()))throw std::runtime_error("Sprite sheet output page body mismatch");
  resolve(false);if(ui_motion::EmbeddedEntranceLayer::active(*this,layoutKey.c_str())||ui_motion::EmbeddedEntranceLayer::active(*this,sourceKey.c_str())||ui_motion::EmbeddedEntranceLayer::active(*this,outputKey.c_str()))throw std::runtime_error("Sprite sheet close retained SettingsSection body");
  preferenceSection_=12;showPreferences();
  auto group=ui_motion::EmbeddedEntranceLayer::find(*this,ui_motion::tabletInputEntranceKey);
  ui::Widget *pad=nullptr,*clear=nullptr;for(std::size_t i=0;i<preferenceRows_.size();++i){const std::string id=preferences::catalog()[i].id;if(id=="tablet.inputTest")pad=preferenceRows_[i];if(id=="tablet.clearTest")clear=preferenceRows_[i];}
  if(!group||!pad||!clear)throw std::runtime_error("Tablet settings-section group not registered");
  if(!ui_motion::EmbeddedEntranceLayer::active(*this,ui_motion::tabletInputEntranceKey)){
   // A section mounted wholly below the scroll viewport consumes its entrance.
   preferenceContentPixels_=preferenceCatalogHeight()*uiScale;layoutModal();
   if(ui_motion::EmbeddedEntranceLayer::active(*this,ui_motion::tabletInputEntranceKey))throw std::runtime_error("Scrolling remounted an offscreen settings entrance");
   resolve(false);preferenceSection_=0;showPreferences();preferenceSection_=12;preferenceContentPixels_=preferenceCatalogHeight()*uiScale;layoutModal();
   group=ui_motion::EmbeddedEntranceLayer::find(*this,ui_motion::tabletInputEntranceKey);
  }
  if(!ui_motion::EmbeddedEntranceLayer::active(*this,ui_motion::tabletInputEntranceKey)||group->opacity()>=1||group->opacity()<0)throw std::runtime_error("Visible tablet section did not enter as one native group");
  auto surface=group->surface();
  if(ui_motion::EntranceLayer::paintSurface(*pad,display()->backLayer()->surface())!=surface||ui_motion::EntranceLayer::paintSurface(*clear,display()->backLayer()->surface())!=surface||ui_motion::EntranceLayer::paintSurface(*preferenceTabs_[12],display()->backLayer()->surface())==surface||ui_motion::EntranceLayer::paintSurface(*preferenceApply_,display()->backLayer()->surface())==surface)throw std::runtime_error("Tablet group contains navigation/footer or splits its children");
  {ui::PaintMessage paint(0,pad->bounds()&preferenceViewport_);pad->sendMessage(&paint);}
  bool opaque=false;{os::SurfaceLock lock(surface.get());const auto area=pad->bounds()&preferenceViewport_;for(int y=std::max(0,area.y);y<std::min(area.y2(),surface->height())&&!opaque;++y)for(int x=std::max(0,area.x);x<std::min(area.x2(),surface->width());++x)if(surface->getPixel(x,y)>>24){opaque=true;break;}}
  if(!opaque)throw std::runtime_error("Tablet section child did not paint to original native group");
  ui_motion::finishStyles();if(ui_motion::EmbeddedEntranceLayer::active(*this,ui_motion::tabletInputEntranceKey))throw std::runtime_error("Style cleanup retained named group");
  resolve(false);if(pending_!=Pending::None||currentDocument().pixels()!=content||currentDocument().historyPosition()!=history||currentDocument().revision()!=revision)throw std::runtime_error("Tablet entrance changed artwork/history or Cancel");
 }
 {
  const auto prior=ui_motion::level;struct RestoreContent{ui_motion::Level value;~RestoreContent(){ui_motion::configure(value);}}restore{prior};ui_motion::configure(ui_motion::Level::Full);
  const auto pixels=currentDocument().pixels();const auto history=currentDocument().historyPosition();showHome(true);
  const auto now=ui_motion::Clock::now();const gfx::Rect damage(0,0,12,12);const char* key="moonsprite.content-motion-diagnostic";auto content=ui_motion::ContentEntrance::sync(*this,key,U"first",damage,now);
  if(!content||content->progress(now)!=0||!content->running(now))throw std::runtime_error("Keyed content entrance skipped original CSS start");
  const auto alpha=content->progress(now+std::chrono::milliseconds(60));if(alpha<=0||alpha>=1)throw std::runtime_error("Content entrance did not interpolate");
  auto image=os::instance()->makeRgbaSurface(12,12);image->clear();{ui::Graphics target(display(),image,0,0);ui_motion::ContentEntrance::paint(*this,key,U"first",damage,target,[&]{target.fillRect(gfx::rgba(255,0,0),{2,2,4,4});},now+std::chrono::milliseconds(60));}int peak=0;{os::SurfaceLock lock(image.get());for(int y=0;y<12;++y)for(int x=0;x<12;++x)peak=std::max(peak,int(gfx::geta(image->getPixel(x,y))));}if(std::abs(peak-int(std::lround(alpha*255)))>1)throw std::runtime_error("Content group actual paint lost its CSS alpha");
  if(ui_motion::ContentEntrance::sync(*this,key,U"first",damage,now+std::chrono::milliseconds(60))->progress(now+std::chrono::milliseconds(60))!=alpha)throw std::runtime_error("Unchanged status text restarted entrance");
  if(ui_motion::ContentEntrance::sync(*this,key,U"second",damage,now+std::chrono::milliseconds(60))->progress(now+std::chrono::milliseconds(60))!=0)throw std::runtime_error("Changed message failed keyed remount");
  ui_motion::finishStyles();if(content->running()||content->progress()!=1)throw std::runtime_error("Theme cleanup retained content Timer");
  ui_motion::configure(ui_motion::Level::Off);if(content->running()||content->progress()!=1)throw std::runtime_error("Off retained content entrance");showHome(false);
  if(currentDocument().pixels()!=pixels||currentDocument().historyPosition()!=history)throw std::runtime_error("Home/status animation changed artwork/history");
 }
 const auto savedBindings=shortcutBindings_;
 auto tooltip=[&](const std::string& icon){ui::TooltipManager* tips=nullptr;PixelButton* button=nullptr;for(auto child:quickBars_[0]->children()){if(auto t=dynamic_cast<ui::TooltipManager*>(child))tips=t;if(auto b=dynamic_cast<PixelButton*>(child);b&&b->icon==icon)button=b;}if(!tips||!button)throw std::runtime_error("Quick tooltip widget missing");return tips->getTooltipFor(button);};
 shortcutBindings_["flipHorizontal"]={"Ctrl+MouseBack","F8"};syncQuickCommands();if(tooltip("selectionFlipHorizontal").find("Ctrl+鼠标侧键 1")==std::string::npos||tooltip("selectionFlipHorizontal").find("F8")!=std::string::npos)throw std::runtime_error("Quick tooltip primary/localized binding");
 shortcutBindings_["flipHorizontal"]={};syncQuickCommands();if(tooltip("selectionFlipHorizontal").find("鼠标侧键")!=std::string::npos)throw std::runtime_error("Quick tooltip retained removed binding");
 shortcutBindings_.erase("flipHorizontal");syncQuickCommands();const auto primary=quick::primaryShortcut(shortcutBindings_,"flipHorizontal");if(!primary.empty()&&tooltip("selectionFlipHorizontal").find(primary)==std::string::npos)throw std::runtime_error("Quick tooltip default binding");
 shortcutBindings_=savedBindings;syncQuickCommands();
 for(auto edge:{quick::Edge::Top,quick::Edge::Right,quick::Edge::Bottom,quick::Edge::Left}){quickBarsConfig_[0].edge=edge;syncQuickCommands();if(!canvasViewport().contains(quickBars_[0]->bounds()))throw std::runtime_error("Quick bar outside viewport");}
 quickBarsDraft_=quickBarsConfig_;syncQuickPreferenceValues();quickPreferenceChanged("quickCommands.bar0.name","Custom");quickPreferenceChanged("quickCommands.bar0.edge","2");if(quickBarsDraft_[0].name!=u"Custom"||quickBarsDraft_[0].edge!=quick::Edge::Bottom)throw std::runtime_error("Quick preference wiring");

 replaceDocumentForSmoke(Document(4,4));currentDocument().fillSelectionOrCanvas(0xff123456);currentDocument().selectAllPixels();refresh();const auto selected=currentDocument().selection();const auto history=currentDocument().historySize();runQuickCommand("canvasMirrorHorizontal",false);if(!currentView().rotation.mirrorX||currentDocument().historySize()!=history||!currentDocument().selection())throw std::runtime_error("Quick mirror affected pixels/history/selection");runQuickCommand("canvasMirrorHorizontal",false);
 std::vector<Pixel> pixels(24*16);for(int y=0;y<16;++y)for(int x=0;x<24;++x)pixels[y*24+x]=((x/4+y/4)%2)?0xff112233:0xff445566;replaceDocumentForSmoke(Document::fromImage(24,16,pixels,U"快捷倍率"));refresh();runQuickCommand("detectImageScale",false);waitImageResizeForSmoke();if(currentDocument().width()!=6||currentDocument().height()!=4||currentDocument().historySize()!=1||pending_!=Pending::None)throw std::runtime_error("Quick detection direct resize");currentDocument().undo();if(currentDocument().pixels()!=pixels)throw std::runtime_error("Quick detection undo");

 std::function<void()> held;imageResizeExecutor_=[&](std::function<void()> work){held=std::move(work);};runQuickCommand("detectImageScale",false);for(int i=0;i<1000&&!held;++i)tickImageResize();if(!held)throw std::runtime_error("Quick detection worker not queued");const auto beforeCancel=currentDocument().historySize();ui::KeyMessage escape(ui::kKeyDownMessage,ui::kKeyEsc,ui::kKeyNoneModifier,0,0);onProcessMessage(&escape);held();if(imageResizeTask_||quickResize_||currentDocument().historySize()!=beforeCancel)throw std::runtime_error("Quick detection cancel history");imageResizeExecutor_={};
 quickBarsConfig_[0].edge=quick::Edge::Top;refresh();manager()->invalidate();manager()->flushRedraw();manager()->dispatchMessages();manager()->flipAllDisplays();writeSmokeFrame(display()->nativeSurface().get(),assets_.parent_path()/"quick-command-bar.bmp");quickBarsConfig_=saved;refresh();
 // Explicit paste commands must ignore palette/frame routing and share one
 // structural undo transaction for image-as-layer.
 replaceDocumentForSmoke(Document(8,8));documentOpen_=true;homeOpen_=false;const auto pasteOwner=currentDocument().layer().id;
 SelectionClipboard pasteImage;pasteImage.width=2;pasteImage.height=1;pasteImage.originX=1;pasteImage.originY=2;pasteImage.pixels={0xff123456,0xffabcdef};
 auto clipboardReader=pixelClipboard_.exchangeSystemImageReaderForSmoke([pasteImage]{return std::optional<SelectionClipboard>{pasteImage};});
 const auto pastePreference=runtimePreferences_.get("editing.pasteTarget.Select");runtimePreferences_.values["editing.pasteTarget.Select"]="0";
 layerClipboardSnapshot_.reset();freeTileInstanceClipboard_.reset();paletteFocused_=true;currentView().frameSelection=true;refresh();
 if(!menuCommands_.connected("pasteAsNewLayer")||!shortcutSupported("pasteAsNewLayer"))throw std::runtime_error("Special paste command/shortcut missing");
 const auto pasteHistory=currentDocument().historySize();if(!menuItems_.at("pasteAsNewLayer")->available())throw std::runtime_error("Paste new layer menu disabled");menuItems_.at("pasteAsNewLayer")->Click();const auto pasteLayer=currentDocument().layer().id;
 if(pasteLayer==pasteOwner||currentDocument().timeline().state().layers.size()!=2||currentDocument().historySize()!=pasteHistory+1||!currentTools().selectionTool||!currentDocument().selection()||currentDocument().selection()->x!=1||currentDocument().selection()->y!=2)throw std::runtime_error("Paste new layer UI/context/history");
 currentDocument().undo();if(currentDocument().layer().id!=pasteOwner||currentDocument().timeline().state().layers.size()!=1)throw std::runtime_error("Paste new layer undo");currentDocument().redo();
 paletteFocused_=true;currentView().frameSelection=true;refresh();if(!menuItems_.at("pasteToCurrentCell")->available())throw std::runtime_error("Paste current cell menu disabled");menuItems_.at("pasteToCurrentCell")->Click();if(!currentDocument().floating()||currentDocument().layer().id!=pasteLayer||currentDocument().timeline().state().layers.size()!=2)throw std::runtime_error("Paste current cell routing");currentDocument().cancelFloatingPaste();
 paletteFocused_=false;currentView().frameSelection=false;currentDocument().selectTimelineLayer(pasteLayer);layerClipboardSnapshot_=currentDocument().copyLayerClipboard();pixelClipboard_.captureStructuredCopyBaseline();
 const auto structuredCount=currentDocument().timeline().state().layers.size();menuCommands_.invoke("pasteAsNewLayer");if(currentDocument().timeline().state().layers.size()!=structuredCount+1||currentDocument().layer().name.find(U"副本")==std::u32string::npos)throw std::runtime_error("Paste new layer internal precedence");
 auto newer=pasteImage;newer.pixels[0]=0xff998877;pixelClipboard_.exchangeSystemImageReaderForSmoke([newer]{return std::optional<SelectionClipboard>{newer};});menuCommands_.invoke("pasteAsNewLayer");if(currentDocument().layer().name!=U"粘贴图层")throw std::runtime_error("Paste new layer external precedence");layerClipboardSnapshot_.reset();
 runtimePreferences_.values["editing.pasteTarget.Select"]="1";const auto preferenceLayers=currentDocument().timeline().state().layers.size();pasteEditorClipboard();if(currentDocument().timeline().state().layers.size()!=preferenceLayers+1||currentDocument().layer().name!=U"粘贴图层")throw std::runtime_error("Paste target preference route");runtimePreferences_.values["editing.pasteTarget.Select"]="2";const auto beforeProjectPaste=projects_.size();newDocumentClipboardReaderForSmoke_=[newer]{return std::optional<SelectionClipboard>{newer};};pasteEditorClipboard();newDocumentClipboardReaderForSmoke_={};if(projects_.size()!=beforeProjectPaste+1||currentDocument().width()!=2||currentDocument().height()!=1||currentDocument().canUndo())throw std::runtime_error("Paste target new project route");runtimePreferences_.values["editing.pasteTarget.Select"]=pastePreference;
 pixelClipboard_.exchangeSystemImageReaderForSmoke(std::move(clipboardReader));paletteFocused_=false;currentView().frameSelection=false;refresh();
 preferenceSection_=1;showPreferences();quickBarsDraft_=quick::defaultBars();quickPreferenceCollapsed_.fill(true);quickPreferenceCollapsed_[0]=false;syncQuickPreferenceValues();syncPreferenceCatalog();layoutModal();
 auto row=[&](const std::string& id)->ui::Widget*{const auto key="quickCommands.bar0.command."+id;for(unsigned i=0;i<preferences::catalog().size();++i)if(key==preferences::catalog()[i].id)return preferenceRows_[i];return nullptr;};
 const auto first=quickBarsDraft_[0].commands[0].id,second=quickBarsDraft_[0].commands[1].id;auto a=row(first),b=row(second);if(!a||!b||a->bounds().y>=b->bounds().y)throw std::runtime_error("Quick preference display order");
 // Fresh1x profiles can place these rows below the current scroll viewport.
 // Scroll the actual settings surface before sending the original drag gesture.
 if(b->bounds().y2()+uiGap*uiScale>preferenceViewport_.y2()){preferenceContentPixels_+=b->bounds().y2()+uiGap*uiScale-preferenceViewport_.y2();layoutModal();}
 if(!a->isVisible()||!b->isVisible()||!preferenceViewport_.contains(a->bounds().center())||!preferenceViewport_.contains(b->bounds().center()))throw std::runtime_error("Quick drag fixture rows outside actual viewport");
 QuickCommandDragHandle* handle=nullptr;for(auto child:children())if(auto h=dynamic_cast<QuickCommandDragHandle*>(child);h&&h->isVisible()&&h->bounds().center().y>=a->bounds().y&&h->bounds().center().y<a->bounds().y2())handle=h;
 if(!handle||!modalControl(handle))throw std::runtime_error("Quick preference handle/modal route");
 auto from=handle->bounds().center();auto target=b->bounds().center();target.y+=uiScale;
 ui::MouseMessage down(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,from),move(ui::kMouseMoveMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,target),up(ui::kMouseUpMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,target);
 handle->onProcessMessage(&down);handle->onProcessMessage(&move);handle->onProcessMessage(&up);
 if(quickBarsDraft_[0].commands[0].id!=second||row(second)->bounds().y>=row(first)->bounds().y||handle->hasCapture())throw std::runtime_error("Quick preference actual drag order/release: first="+quickBarsDraft_[0].commands[0].id+" expected="+second+" from="+std::to_string(from.x)+","+std::to_string(from.y)+" target="+std::to_string(target.x)+","+std::to_string(target.y)+" view="+std::to_string(preferenceViewport_.x)+","+std::to_string(preferenceViewport_.y)+","+std::to_string(preferenceViewport_.w)+","+std::to_string(preferenceViewport_.h)+" rows="+std::to_string(row(first)->bounds().y)+","+std::to_string(row(second)->bounds().y)+" capture="+std::to_string(handle->hasCapture()));
 const int scrollBefore=preferenceContentPixels_;handle->move({preferenceViewport_.center().x,preferenceViewport_.y2()-1},true);if(preferenceContentPixels_<=scrollBefore)throw std::runtime_error("Quick preference edge autoscroll");
 preferenceContentPixels_=0;layoutModal();manager()->invalidate();manager()->flushRedraw();manager()->dispatchMessages();manager()->flipAllDisplays();writeSmokeFrame(display()->nativeSurface().get(),assets_.parent_path()/"quick-command-preferences.bmp");
 resolve(false);if(quickBarsConfig_[0].commands[0].id!=saved[0].commands[0].id)throw std::runtime_error("Cancelled preferences persisted order");refresh();
}
}
