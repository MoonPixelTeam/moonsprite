#include "editor.h"
#include "layer_style_sampler.h"
#include "panel_language.h"
#include "loop_number_entry.h"
#include "native_progress_motion.h"
#include "native_column_clip.h"
#include "native_ui_motion_layers.h"
#include "native_repaint_profile.h"
#include "native_tool_rail_grip.h"
#include "native_global_color_drag.h"
#include "color_picker_scheme_ui.h"
#include "ui/move_region.h"
#include "ui/system.h"
#include "palette_layout.h"
#include "layer_label_separator.h"
#include "preview_panel.h"
#include "floating_column_surface.h"
#include "floating_panel_geometry.h"
#include "popup_panel_sizes.h"
#include "dialog_background.h"
#include "modal_shade.h"
#include "interaction_profile.h"
#include "free_tile_instances_panel.h"
#include <unordered_set>
#include "latest_task_queue.h"
#include "ui/property.h"

namespace moon::editor {
namespace {
struct StrokeTimelineRefresh final:ui::Property {
 bool queued=false;
 StrokeTimelineRefresh():ui::Property("moonsprite.stroke-timeline-refresh"){}
};
using EmbeddedDialogShade=ModalShade;

}  // namespace

void moveEmbeddedDialogBackdrop(Editor& owner,const gfx::Rect& frame){
  const auto shade=std::dynamic_pointer_cast<EmbeddedDialogShade>(owner.getProperty(EmbeddedDialogShade::key));
  if(shade){shade->dialog=frame;shade->sync();}
}

void openShadedDialog(Editor& owner, ui::Window& dialog) {
  EmbeddedDialogShade shade(owner);
  shade.foreground = &dialog;
  shade.sync();
  dialog.openWindowInForeground();
}

namespace {
// User restores independent legacy panels: retain placement/visibility, split tabs.
void separatePanelGroups(panels::Model& model){
 if(std::none_of(model.groups.begin(),model.groups.end(),[](const auto& group){return group.tabs.size()>1;}))return;
 std::vector<panels::Group> independent;
 for(const auto& group:model.groups)for(int id:group.tabs){auto panel=group;panel.tabs={id};panel.active=id;
  panel.weight=group.weight/std::max(1,int(group.tabs.size()));
  if(group.tabs.size()>1){panel.fixedExtent=0;panel.lockedExtent=0;}
  independent.push_back(std::move(panel));
 }
 model.groups=std::move(independent);
}

// EditorCanvasHost activates the document before a scrollbar receives input.
// Forward that first event to the newly bound active scrollbar so its capture
// survives the inactive widget being hidden during activation.
class PaneScrollBar final:public PixelScrollBar {
public:
 using PixelScrollBar::PixelScrollBar;
 std::function<PixelScrollBar*()> activate;
 std::function<void(ui::Widget&,ui::PaintEvent&,const std::function<void()>&)> composite;
 void onPaint(ui::PaintEvent& event)override{if(composite)composite(*this,event,[&]{PixelScrollBar::onPaint(event);});else PixelScrollBar::onPaint(event);}
 bool onProcessMessage(ui::Message* message)override{
  if(isEnabled()&&activate&&((message->type()==ui::kMouseDownMessage&&!static_cast<ui::MouseMessage*>(message)->middle())||message->type()==ui::kMouseWheelMessage)){
   if(auto target=activate();target&&target!=this)return target->onProcessMessage(message);
  }
  return PixelScrollBar::onProcessMessage(message);
 }
};
struct PaneScrollBars final:ui::Property {
 std::map<std::uint64_t,std::array<PixelScrollBar*,2>> bars;
 bool layingOut=false;
 PaneScrollBars():ui::Property("moonsprite.pane-scrollbars"){}
};
struct WorkspaceWrite {std::filesystem::path root;std::string sizes,panels;};
void writeWorkspaceBatch(const WorkspaceWrite& value){
 std::filesystem::create_directories(value.root);
 auto write=[&](const char* name,const std::string& text){std::ofstream out(value.root/name);out<<text;out.close();if(!out)throw std::runtime_error(std::string("Cannot save ")+name);};
 write("workspace-sizes.txt",value.sizes);write("workspace-panels.txt",value.panels);
}
struct WorkspaceWrites final:ui::Property {
 LatestTaskQueue<WorkspaceWrite> queue{[](auto value){return std::async(std::launch::async,[value]{writeWorkspaceBatch(*value);});},[]{}};
 std::vector<LatestTaskQueue<WorkspaceWrite>::Acknowledgement> acknowledgements;
 ui::Timer timer;std::function<void(const std::string&)> error;
 WorkspaceWrites(ui::Widget* owner,std::function<void(const std::string&)> failure):ui::Property("moonsprite.workspace-writes"),timer(16,owner),error(std::move(failure)){timer.Tick.connect([this]{poll(false);});}
 void poll(bool wait){if(wait)queue.waitIdle();else queue.poll();for(auto it=acknowledgements.begin();it!=acknowledgements.end();){if((*it)->wait_for(std::chrono::seconds(0))!=std::future_status::ready){++it;continue;}try{(*it)->get();}catch(const std::exception& e){if(error)error(e.what());}it=acknowledgements.erase(it);}if(!queue.busy())timer.stop();}
 void enqueue(WorkspaceWrite value){poll(false);const auto pending=queue.pendingValue(),active=queue.runningValue();const auto latest=pending?pending:active;if(latest&&latest->root==value.root&&latest->sizes==value.sizes&&latest->panels==value.panels)return;auto ack=queue.enqueue(std::make_shared<const WorkspaceWrite>(std::move(value)));if(acknowledgements.empty()||acknowledgements.back()!=ack)acknowledgements.push_back(ack);timer.start();}
 ~WorkspaceWrites(){timer.stop();error={};poll(true);}
};
}
namespace {
// styles.css editor-layout/work-area grid transitions. Layout remains owned by
// the existing Model/Layout; only the published presentation rectangles vary.
struct WorkspaceMotion final:ui::Property {
 static constexpr const char* key="moonsprite.workspace-motion";
 bool initialized=false,readingRaw=false,advance=false,immediate=false;gfx::Rect area;ui_motion::Time frameTime{};
 std::array<std::string,panels::columnCount> topology;
 std::array<int,10> base{},workspace{};panels::Geometry geometry;
 WorkspaceMotion():ui::Property(key){}
};
template<class Layout> auto motionFields(Layout& l){return std::array<int*,10>{&l.right,&l.rightX,&l.workX,&l.workW,&l.tabY,&l.top,&l.bottom,&l.split,&l.layerTop,&l.pickerTop};}
}
// PreviewPanel.tsx zoom-shortcut handler; reuse the existing anchored preview view.



panels::Geometry Editor::columnGeometry(gfx::Rect rc)const{InteractionScope interactionScope(0,"geometry");
    if(const auto motion=std::dynamic_pointer_cast<WorkspaceMotion>(getProperty(WorkspaceMotion::key));motion&&motion->initialized&&!motion->readingRaw&&panelGesture_.id<0&&sizeDrag_==SizeDrag::None&&motion->area.size()==rc.size())return motion->geometry;


    if(docking_.custom){
      // Public docking fields can change without a revision notification.
      // Compare the complete layout input instead of relying on invalidation.
      struct Cache {const Editor* owner=nullptr;panels::Model model;panels::Rect area,viewport;panels::Visibility visible{};panels::Geometry result;};
      static thread_local Cache cache;
      const auto area=dockArea(rc),viewport=floatingArea(rc);const auto visible=columnVisibility();
      auto sameGroup=[](const panels::Group& a,const panels::Group& b){return a.tabs==b.tabs&&a.active==b.active&&a.dock==b.dock&&a.weight==b.weight&&a.width==b.width&&a.floating==b.floating&&a.floatingArea==b.floatingArea&&a.fixedExtent==b.fixedExtent&&a.lockedExtent==b.lockedExtent;};
      const auto& old=cache.model;
      const bool same=cache.owner==this&&cache.area==area&&cache.viewport==viewport&&cache.visible==visible&&old.leftWidth==docking_.leftWidth&&old.rightWidth==docking_.rightWidth&&old.bottomHeight==docking_.bottomHeight&&old.bottomShare==docking_.bottomShare&&old.groups.size()==docking_.groups.size()&&std::equal(old.groups.begin(),old.groups.end(),docking_.groups.begin(),sameGroup);
      if(!same){cache.result=docking_.layout(area,visible,Layout::gap,viewport);cache.model=docking_;cache.area=area;cache.viewport=viewport;cache.visible=visible;cache.owner=this;}
      return cache.result;
    }

    const Layout l(rc,layersPanelOpen_,dockWidth_,paletteShare_,timelineHeight_,toolRailSide_,int(toolRail_.size()));panels::Geometry g;g.shown=columnVisibility();

    g.panel[0]={l.rightX,l.tabY,l.right,l.paletteBottom(colorPickerOpen_)-l.tabY};auto c=l.pickerPanel();g.panel[1]={c.x,c.y,c.w,c.h};g.panel[2]={l.workX,l.layerTop,l.workW,l.bottom-l.layerTop};

    if(previewPanel_){auto r=uiLogical(previewPanel_->bounds());g.panel[3]={r.x-rc.x,r.y-rc.y,r.w,r.h};}return g;

  }

bool Editor::columnShown(int id)const{if(advancedActive())return false;return docking_.custom?docking_.shown(id,columnVisibility()):columnVisibility()[id];}

Editor::Layout Editor::workspaceLayout(gfx::Rect rc)const{

    Layout l(rc,layersPanelOpen_,dockWidth_,paletteShare_,timelineHeight_,toolRailSide_,int(toolRail_.size()));
    if(const auto motion=std::dynamic_pointer_cast<WorkspaceMotion>(getProperty(WorkspaceMotion::key));motion&&motion->initialized&&!motion->readingRaw&&panelGesture_.id<0&&sizeDrag_==SizeDrag::None&&motion->area.size()==rc.size()){const auto fields=motionFields(l);for(std::size_t i=0;i<fields.size();++i)*fields[i]=motion->workspace[i];return l;}

    if(advancedActive()){l.workX=0;l.workW=rc.w;l.top=advancedMode_==1?Layout::optionsHeight:0;l.bottom=rc.h;l.layerTop=rc.h+Layout::gap;return l;}

    if(docking_.custom){auto r=columnGeometry(rc).canvas;l.workX=r.x;l.workW=r.w;l.top=r.y+Layout::optionsHeight;l.layerTop=r.y+r.h+Layout::gap;}

    return l;

  }

Editor::Layout Editor::columnLayout(gfx::Rect rc,int id)const{

    Layout l(rc,layersPanelOpen_,dockWidth_,paletteShare_,timelineHeight_,toolRailSide_,int(toolRail_.size()));
    if(const auto motion=std::dynamic_pointer_cast<WorkspaceMotion>(getProperty(WorkspaceMotion::key));motion&&motion->initialized&&!motion->readingRaw&&panelGesture_.id<0&&sizeDrag_==SizeDrag::None&&motion->area.size()==rc.size()){const auto fields=motionFields(l);for(std::size_t i=0;i<fields.size();++i)*fields[i]=motion->base[i];}
    if(!docking_.custom)return l;

    auto r=columnGeometry(rc).panel[id];

    if(id==2){l.workX=r.x;l.workW=r.w;l.layerTop=r.y-14;l.bottom=r.y+r.h;}

    else{l.rightX=r.x;l.right=r.w;l.tabY=r.y;l.top=r.y+Layout::tabHeight;l.split=panels::isPicker(id)?r.y:r.y+r.h+Layout::gap;l.bottom=r.y+r.h;if(panels::isPicker(id)){l.pickerTop=columnChrome(id).content.y-PanelChromeLayout::actionHeight-uiGap;if(columnFloating(id))l.bottom-=2;}}

    return l;

  }

PanelChromeLayout Editor::columnChrome(int id)const{
 auto frame=columnFrame(id);auto chrome=PanelChromeLayout(frame,columnFrameTop(id)==0,id==3||id==9||id==10?0:PanelChromeLayout::actionHeight);
 if(id!=2 || columnFloating(id)){
  const bool floating=columnFloating(id);
  const int side=3;chrome.actions={frame.x+side,frame.y+ColumnChrome::actionY(floating),std::max(0,frame.w-2*side),15};
  chrome.content=ColumnChrome::workspaceBounds(frame,floating);
 }
 return chrome;
}

int Editor::columnBodyTop(int id)const{return columnChrome(id).actions.y;}

void Editor::initializeDocking(){

    if(docking_.custom)return;const auto rc=uiLogical(bounds());if(rc.w<=0||rc.h<=0||dockArea(rc).h<=0)return;const auto geometry=columnGeometry(rc);docking_.leftWidth=geometry.panel[0].w;

    docking_.bottomHeight=timelineHeight_;docking_.bottomShare=std::clamp(double(timelineHeight_)/std::max(1,dockArea(rc).h),0.0,1.0);

    for(int i=0;i<panels::columnCount;++i){if(i>=8)continue;auto& group=docking_.groups[docking_.groupOf(i)];group.weight=std::max(1,geometry.panel[i].h);if(geometry.panel[i].w>0&&geometry.panel[i].h>0){group.floating=geometry.panel[i];group.floatingArea=floatingArea(rc);}group.width=std::max(140,geometry.panel[i].w);}

  }

void Editor::restorePickerSquare(int id) {

    if(pending_!=Pending::None || !columnShown(id))return;

    pickerColumns_[id].picker->finishInteraction();const auto rc=uiLogical(bounds());

    // Restore against uncompressed 10px hue/alpha strips, even when the current
    // viewport is too short to expose a usable field.
    auto fieldSlot=[&]{auto box=columnLayout(rc,id).pickerGradient(runtimePreferences_.flag("colorLayers.recentColorsVisible")&&!recentColors_.values().empty());box.shrink(1);return PickerBox{0,0,box.w,box.h-20};};

    auto field=fieldSlot();int delta=field.w-field.h;if(std::abs(delta)<=1)return;

    if(!docking_.custom){const Layout l(rc,layersPanelOpen_,dockWidth_,paletteShare_,timelineHeight_,toolRailSide_,int(toolRail_.size()));paletteShare_=double(std::clamp(l.split-l.top-delta,70,std::max(70,l.bottom-l.top-100)))/std::max(1,l.bottom-l.top);}

    else {

      auto geometry=columnGeometry(rc);int group=docking_.groupOf(id);auto dock=docking_.groups[group].dock;auto r=geometry.panel[id];

      if(dock==panels::Dock::Floating && r.y>=rc.h*.55 && r.y+r.h>=rc.h-72){docking_.placeGroup(id,panels::Dock::Bottom,-1,true,false,r);group=docking_.groupOf(id);dock=panels::Dock::Bottom;refresh();geometry=columnGeometry(rc);r=geometry.panel[id];field=fieldSlot();delta=field.w-field.h;}

      if(dock==panels::Dock::Bottom && r.w-delta<116){const auto area=dockArea(rc);docking_.bottomShare=double(std::clamp(r.h+116-(r.w-delta),70,std::max(70,area.h-100)))/std::max(1,area.h);refresh();geometry=columnGeometry(rc);r=geometry.panel[id];field=fieldSlot();delta=field.w-field.h;}

      if(dock==panels::Dock::Floating){auto& g=docking_.groups[group];g.floating=r;g.floating.h=std::clamp(r.h+delta,80,4096);g.floatingArea=floatingArea(rc);}

      else {

        std::vector<int> siblings;for(int i=0;i<int(docking_.groups.size());++i)if(docking_.groups[i].dock==dock){bool visible=false;for(int id:docking_.groups[i].tabs)visible|=columnVisibility()[id];if(visible)siblings.push_back(i);}

        auto size=[&](int i){auto b=geometry.panel[docking_.groups[i].active];return dock==panels::Dock::Bottom?b.w:b.h;};

        if(dock==panels::Dock::Bottom){int main=-1;for(int i:siblings)if(std::find(docking_.groups[i].tabs.begin(),docking_.groups[i].tabs.end(),2)!=docking_.groups[i].tabs.end())main=i;if(main<0)main=siblings.front();

          if(group!=main)docking_.groups[group].width=std::clamp(r.w-delta,116,std::max(116,r.w+size(main)-180));

          else if(siblings.size()>1){const int desired=std::clamp(r.w-delta,116,std::max(116,r.w));int remaining=r.w-desired;for(int i:siblings)if(i!=group){docking_.groups[i].width=size(i)+remaining;remaining=0;}}

          else docking_.groups[group].fixedExtent=std::clamp(r.w-delta,116,4096);
          auto& color=docking_.groups[group];color.lockedExtent=color.fixedExtent?color.fixedExtent:std::clamp(r.w-delta,116,std::max(116,group==main?r.w:r.w+size(main)-180));color.fixedExtent=0;color.width=color.lockedExtent;

        }else if(siblings.size()>1){int available=0;for(int i:siblings)available+=size(i);const int desired=std::clamp(r.h+delta,80,std::max(80,available-70*int(siblings.size()-1)));int remaining=available-desired;int others=available-r.h;for(int i:siblings)docking_.groups[i].weight=i==group?desired:std::max(1,int(std::round(double(size(i))*remaining/std::max(1,others))));}

        else docking_.groups[group].fixedExtent=std::clamp(r.h+delta,80,4096);
        if(dock!=panels::Dock::Bottom){auto& color=docking_.groups[group];color.lockedExtent=color.fixedExtent?color.fixedExtent:int(color.weight);color.fixedExtent=0;}

      }

    }

    refresh();saveWorkspaceSizes();

  }

void Editor::dockColumn(int id,panels::Dock dock){initializeDocking();const auto rc=uiLogical(bounds());auto r=columnGeometry(rc).panel[id];if(dock==panels::Dock::Floating&&!columnFloating(id)){r.w=std::max(r.w,180);r.h=std::max(r.h,120);}docking_.place(id,dock,-1,true,false,r);docking_.groups[docking_.groupOf(id)].floatingArea=floatingArea(rc);refresh();saveWorkspaceSizes();}

void Editor::clipColumn(ui::Graphics& g,int id,bool physical)const {

    if(advancedActive())return;
    if(id<0&&getProperty("moonsprite.pane-surface-paint")){
      for(const auto& f:documentPanes_.floating)if(f.document==std::to_string(currentDocument().identity())&&f.pinned)return;
    }

    if(!docking_.custom)return;const auto geometry=columnGeometry(uiLogical(bounds()));const auto damage=g.getClipBounds();
    auto transparent=[this](int column){return ui_motion::enteringColumn(*const_cast<Editor*>(this),column);};
    const auto result=nativeColumnClip(docking_,geometry,id,damage,uiScale,[this](int column){return groupFocus(column);},transparent);
    const bool compare=smoke_&&_wgetenv(L"MOONSPRITE_OCCLUSION_REFERENCE"),forceClip=smoke_&&_wgetenv(L"MOONSPRITE_NO_OCCLUSION_REFERENCE");
    if(compare){gfx::Region reference(damage);const int own=id<0?-1:docking_.groupOf(id);for(int other=0;other<panels::columnCount;++other){if(!geometry.shown[other]||other==id)continue;const int group=docking_.groupOf(other);if(docking_.groups[group].dock!=panels::Dock::Floating||group==own||transparent(other))continue;if(own>=0&&docking_.groups[own].dock==panels::Dock::Floating&&(groupFocus(other)<groupFocus(id)||(groupFocus(other)==groupFocus(id)&&group<own)))continue;const auto r=geometry.panel[other];reference-=gfx::Region(uiPhysical({r.x,r.y,r.w,r.h}));}auto missing=reference;missing-=result.region;auto extra=result.region;extra-=reference;if(!missing.isEmpty()||!extra.isEmpty())throw std::runtime_error("Column occlusion differs from full subtraction");}
    if(result.subtracted||forceClip)g.clipRegion(result.region);

  }

bool Editor::columnFloating(int id)const{return (docking_.custom || id==3) && docking_.groups[docking_.groupOf(id)].dock==panels::Dock::Floating;}

int Editor::columnFrameTop(int id)const{if(columnFloating(id))return 0;int count=0;for(int tab:docking_.groups[docking_.groupOf(id)].tabs)count+=columnVisibility()[tab];return count>1?Layout::tabHeight-Layout::frame:0;}

gfx::Rect Editor::columnFrame(int id)const{auto r=columnGeometry(uiLogical(bounds())).panel[id];const int top=columnFrameTop(id);return {r.x,r.y+top,r.w,r.h-top};}

int Editor::topFloatingColumnAt(gfx::Point point)const{
    if(advancedActive())return -1;

    if(!docking_.custom)return previewPanel_ && columnShown(3) && previewPanel_->isVisible() && columnFloating(3) && previewPanel_->bounds().contains(point)?3:-1;const auto geometry=columnGeometry(uiLogical(bounds()));

    int top=-1;std::uint64_t rank=0;

    for(const auto& group:docking_.groups){if(group.dock!=panels::Dock::Floating)continue;for(int id:group.tabs)if(geometry.shown[id]){const auto r=geometry.panel[id];const auto focus=groupFocus(id);if(toDisplay(gfx::Rect(r.x,r.y,r.w,r.h)).contains(point) && (top<0 || focus>=rank)){top=id;rank=focus;}}}

    return top;

  }

std::uint64_t Editor::groupFocus(int id)const{std::uint64_t rank=0;for(int tab:docking_.groups[docking_.groupOf(id)].tabs)rank=std::max(rank,floatingFocus_[tab]);return rank;}

void Editor::focusOverlayAt(gfx::Point point){

    const int id=topFloatingColumnAt(point);const bool dialog=pending_!=Pending::None && dialogDisplayBounds().contains(point);

    if(dialog){dialogFocus_=++overlayClock_;raiseDockWidgets();invalidate();return;}

    if(pending_==Pending::None && id>=0){for(int tab:docking_.groups[docking_.groupOf(id)].tabs)floatingFocus_[tab]=++overlayClock_;raiseFloatingAt(point);raiseDockWidgets();invalidate();}

  }

int Editor::widgetColumn(ui::Widget* w)const{

    for(int id=0;id<panels::columnCount;++id)if(w==dockingTabs_[id] || w==columnClose_[id] || w==floatingSurfaces_[id])return id;

    // Focus notifications are queued; a temporary popup may already be gone.

    // Identify only registered column widgets without dereferencing the target.

    if(w==timelineHorizontal_ || w==timelineVertical_)return 2;

    if(w==freeTileInstanceSettings_||(freeTileInstancesPanel_&&freeTileInstancesPanel_->owns(w)))return freeTileInstancesSeparate_?13:2;
    if(previewPanel_&&previewPanel_->owns(w))return 3;
    if(referencePanel_&&referencePanel_->owns(w))return 9;
    if(tilesetPanel_&&(tilesetPanel_->owns(w)||w==tilesetDelete_||w==tilesetAdd_))return 11;
    if(brushLibraryPanel_&&(brushLibraryPanel_->owns(w)||std::find(brushLibraryActions_.begin(),brushLibraryActions_.end(),w)!=brushLibraryActions_.end()))return 12;
    if(tabletPanel_&&tabletPanel_->owns(w))return 10;
    if(historyList_&&(w==historyList_||w==historyList_->scrollBar()||w==historySettings_))return 8;

    for(int id=4;id<8;++id){const auto& p=pickerColumns_[id];if(w==p.picker || w==p.settings || w==p.restore || w==p.primary || w==p.secondary || w==p.add || std::find(p.recent.begin(),p.recent.end(),w)!=p.recent.end())return id;}
    if(w==pickerAdd_)return 0;
    if(w==colorPicker_ || w==pickerScheme_ || w==pickerRestore_ || w==pickerPrimary_ || w==pickerSecondary_)return 1;

    for(auto b:recentButtons_)if(w==b)return 1;

    if(w==paletteHorizontalBar_ || w==paletteGrowthHandle_ || w==paletteScrollBar_ || w==paletteSelectionOverlay_ || w==paletteActions_ || w==paletteLibrary_ || w==paletteLock_ || w==primaryRole_ || w==secondaryRole_)return 0;

    for(auto b:swatches_)if(w==b)return 0;

    for(const auto* list:{&layerRows_,&layerEyes_,&layerLocks_,&layerAutoLinks_,&layerContentIcons_,&frameHeaders_,&frameCells_,&timelineInactive_})for(auto b:*list)if(w==b)return 2;

    if(w==layerProperties_ || w==layerQuickSettings_ || std::find(layerQuickButtons_.begin(),layerQuickButtons_.end(),w)!=layerQuickButtons_.end())return 2;if(w==layerLabelSeparator_)return 2;return -1;

  }

bool Editor::floatingChrome(ui::Widget* w)const{for(int id=0;id<panels::columnCount;++id)if(columnFloating(id) && (w==dockingTabs_[id] || w==columnClose_[id] || (id==3 && w==previewPanel_)))return true;return false;}

void Editor::raiseFloatingAt(gfx::Point point){

    if(!docking_.custom)return;const auto geometry=columnGeometry(uiLogical(bounds()));

    for(int i=int(docking_.groups.size())-1;i>=0;--i){auto& group=docking_.groups[i];if(group.dock!=panels::Dock::Floating)continue;int active=-1;for(int tab:group.tabs)if(geometry.shown[tab])active=tab;if(active<0)continue;auto r=geometry.panel[active];if(!uiPhysical(gfx::Rect(r.x,r.y,r.w,r.h)).offset(bounds().origin()).contains(point))continue;

      if(i!=int(docking_.groups.size())-1){auto moved=group;docking_.groups.erase(docking_.groups.begin()+i);docking_.groups.push_back(std::move(moved));refresh();}break;

    }

  }

void Editor::raiseDockWidgets() {
    InteractionScope stackingScope(12,"widget-stacking");
    layoutFloatingColumnActions();

    const auto geometry=columnGeometry(uiLogical(bounds()));

    for(int id=0;id<panels::columnCount;++id)if(auto surface=floatingSurfaces_[id]){const bool show=(columnFloating(id) || (docking_.custom && columnFrameTop(id)>0))&&columnShown(id)&&id!=3;surface->setVisible(show);if(show){const auto r=geometry.panel[id];auto frame=columnFrame(id);frame.h=Layout::frame;const auto next=toDisplay(columnFloating(id)?gfx::Rect(r.x,r.y,r.w,r.h):frame);if(surface->bounds()!=next)surface->setBounds(next);}}

    // WorkspacePanels mounts each inspector/bottom group by its real panel
    // identity. Native tabs use the existing active group's control ownership.
    const auto entranceRegistry=std::dynamic_pointer_cast<ui_motion::EmbeddedGroups>(getProperty(ui_motion::EmbeddedGroups::key));
    const bool enterColumns=ui_motion::level==ui_motion::Level::Normal||ui_motion::level==ui_motion::Level::Full;
    // EditorWorkspaceShell excludes global menus/document tabs/status. Portal
    // floating panels/documents and modal controls keep their original owners.
    const bool workspaceShown=!homeOpen_&&documentOpen_;
    const auto workspaceRect=advancedActive()?clientBounds():gfx::Rect(0,Layout::optionsY*uiScale,bounds().w,std::max(0,bounds().h-(Layout::optionsY+Layout::statusHeight)*uiScale));
    ui_motion::EmbeddedEntranceLayer::sync(*this,workspaceShown?1:0,workspaceShown?gfx::Rect(workspaceRect).offset(bounds().origin()):gfx::Rect{},[this](ui::Widget& widget){
      auto direct=&widget;while(direct->parent()&&direct->parent()!=this)direct=direct->parent();if(direct==this||direct->parent()!=this)return false;
      if(direct==menuBar_||direct==workspaceMenuButton_||direct==homeButton_||direct==documentTabNew_||direct==documentTabClose_||direct==modalSurface_||modalControl(direct)||std::find(topActions_.begin(),topActions_.end(),direct)!=topActions_.end()||std::find(projectCloseButtons_.begin(),projectCloseButtons_.end(),direct)!=projectCloseButtons_.end())return false;
      const int column=direct==paletteSelectionOverlay_?0:widgetColumn(direct);if(column>=0)return !columnFloating(column);
      if(!advancedActive())for(const auto& pane:documentPanes_.floating){if(direct->getProperty("moonsprite.document-pane."+pane.document)||direct->getProperty("moonsprite.document-controls."+pane.document))return false;if(pane.document==std::to_string(currentDocument().identity())&&(direct==canvasHorizontal_||direct==canvasVertical_))return false;}
      return true;
    },ui_motion::workspaceEntranceKey,false,[this]{
      const auto rect=advancedActive()?clientBounds():gfx::Rect(0,Layout::optionsY*uiScale,bounds().w,std::max(0,bounds().h-(Layout::optionsY+Layout::statusHeight)*uiScale));gfx::Region region(gfx::Rect(rect).offset(bounds().origin()));
      if(!advancedActive())for(const auto& pane:documentPanes_.floating)if(!getProperty("moonsprite.pane-return-preview."+pane.document)){const auto& r=pane.initial;region-=gfx::Region(gfx::Rect(int(r.left),int(r.top),int(r.width),int(r.height)));}
      const auto geometry=columnGeometry(uiLogical(bounds()));for(int id=0;id<panels::columnCount;++id)if(columnShown(id)&&columnFloating(id)&&!ui_motion::enteringColumn(*this,id)){const auto r=geometry.panel[id];region-=gfx::Region(toDisplay({r.x,r.y,r.w,r.h}));}
      if(pending_!=Pending::None&&!ui_motion::EmbeddedEntranceLayer::active(*this))region-=gfx::Region(dialogDisplayBounds());if(display())for(auto window:display()->getWindows())if(window!=this->window()&&window->isVisible()&&!ui_motion::paintsToGroup(*window))region-=gfx::Region(window->bounds());return region;
    });
    // WorkspacePanels::renderDock mounts one stack per fixed dock. The
    // stack has no independent pixels; its completed child groups receive
    // the ancestor opacity once in the existing nested compositor.
    auto dockOf=[this](int id){return columnFloating(id)?panels::Dock::Floating:docking_.custom?docking_.groups[docking_.groupOf(id)].dock:id==2?panels::Dock::Bottom:panels::Dock::Left;};
    if(enterColumns||(entranceRegistry&&entranceRegistry->columnsSeen))for(int dock=0;dock<3;++dock){
      gfx::Rect area;for(int id=0;id<panels::columnCount;++id)if(!homeOpen_&&!advancedActive()&&documentOpen_&&columnShown(id)&&int(dockOf(id))==dock){const auto r=geometry.panel[id];area|=toDisplay({r.x,r.y,r.w,r.h});}
      const auto name=std::string(ui_motion::dockStackEntrancePrefix)+std::to_string(dock);
      ui_motion::EmbeddedEntranceLayer::sync(*this,area.isEmpty()?0:1,area,[](ui::Widget&){return false;},name.c_str(),false,{},ui_motion::workspaceEntranceKey);
    }
    if(enterColumns||(entranceRegistry&&entranceRegistry->columnsSeen))for(int id=0;id<panels::columnCount;++id){
      const bool show=!homeOpen_&&!advancedActive()&&documentOpen_&&columnShown(id);
      const auto group=docking_.groupOf(id);std::uint64_t token=1;
      if(show){token=1469598103934665603ull;auto mix=[&](unsigned value){token^=value+1;token*=1099511628211ull;};mix(columnFloating(id)?3:docking_.custom?unsigned(docking_.groups[group].dock):id==2?2:0);for(int tab:docking_.groups[group].tabs)mix(tab);if(!token)token=1;}
      const auto name=std::string(ui_motion::columnEntrancePrefix)+std::to_string(id);const auto r=geometry.panel[id];const auto frame=show?toDisplay({r.x,r.y,r.w,r.h}):gfx::Rect{};
      const auto stackName=std::string(ui_motion::dockStackEntrancePrefix)+std::to_string(int(dockOf(id)));
      ui_motion::EmbeddedEntranceLayer::sync(*this,show?token:0,frame,[this,id](ui::Widget& widget){const auto group=docking_.groupOf(id);for(auto current=&widget;current&&current!=this;current=current->parent()){const int column=current==paletteSelectionOverlay_?0:widgetColumn(current);if(column>=0&&docking_.groupOf(column)==group)return true;}return false;},name.c_str(),!columnFloating(id),[this,id]{
        const auto r=columnGeometry(uiLogical(bounds())).panel[id];gfx::Region region(toDisplay({r.x,r.y,r.w,r.h}));for(const auto& pane:documentPanes_.floating)if(!columnFloating(id)||pane.pinned){const auto& r=pane.initial;region-=gfx::Region(gfx::Rect(int(r.left),int(r.top),int(r.width),int(r.height)));}
        if(pending_!=Pending::None&&!ui_motion::EmbeddedEntranceLayer::active(*this))region-=gfx::Region(dialogDisplayBounds());if(display())for(auto window:display()->getWindows())if(window!=this->window()&&window->isVisible()&&!ui_motion::paintsToGroup(*window))region-=gfx::Region(window->bounds());return region;
      },columnFloating(id)?nullptr:stackName.c_str());
    }

    if(!enterColumns&&entranceRegistry)entranceRegistry->columnsSeen=false;

    if(stackedPending_!=pending_){stackedPending_=pending_;if(pending_!=Pending::None)dialogFocus_=++overlayClock_;}

    if(modalSurface_){const bool feedback=pending_==Pending::None&&nativeSaveFeedbackComplete(*this);modalSurface_->setVisible(pending_!=Pending::None||feedback);const auto rect=feedback?toDisplay(nativeSaveFeedbackBounds(*this)):dialogDisplayBounds();if((pending_!=Pending::None||feedback)&&modalSurface_->bounds()!=rect)modalSurface_->setBounds(rect);}

    const bool blockingBackdrop=pending_==Pending::New||pending_==Pending::Preferences||
      pending_==Pending::StaticExport||pending_==Pending::GifExport||pending_==Pending::SpriteSheet||
      pending_==Pending::Open||pending_==Pending::Close||pending_==Pending::CloseDocument;
    const auto dialog=modalSurface_?modalSurface_->bounds():gfx::Rect{};
    const auto shade=std::dynamic_pointer_cast<EmbeddedDialogShade>(getProperty(EmbeddedDialogShade::key));
    if(!blockingBackdrop){if(shade)removeProperty(EmbeddedDialogShade::key);}
    else if(display()&&!dialog.isEmpty()){
      auto active=shade;
      if(!active){active=std::make_shared<EmbeddedDialogShade>(*this);setProperty(active);}
      active->dialog=dialog;active->sync();
    }

    const bool animateModal=modalSurface_&&pending_!=Pending::None&&pending_!=Pending::Preferences&&pending_!=Pending::Saving;
    ui_motion::EmbeddedEntranceLayer::sync(*this,animateModal?std::uint64_t(pending_):0,animateModal?modalSurface_->bounds():gfx::Rect{},[this](ui::Widget& widget){for(auto current=&widget;current&&current!=this;current=current->parent())if(current==modalSurface_||modalControl(current))return true;return false;});

    // Existing flattened native dialogs keep their actual control identities.
    // Map the legacy SettingsSection bodies without changing their layout.
    auto body=[&](const char* suffix,bool shown,std::vector<ui::Widget*> controls,gfx::Rect extra={}){
      gfx::Rect area=extra;for(auto control:controls)if(control&&control->isVisible())area|=control->bounds();
      const auto name=std::string(ui_motion::settingsBodyEntrancePrefix)+suffix;
      ui_motion::EmbeddedEntranceLayer::sync(*this,shown?std::uint64_t(pending_):0,shown?area:gfx::Rect{},[this,controls=std::move(controls)](ui::Widget& widget){for(auto current=&widget;current&&current!=this;current=current->parent())if(std::find(controls.begin(),controls.end(),current)!=controls.end())return true;return false;},name.c_str(),false,{},ui_motion::EmbeddedEntranceLayer::key);
    };
    if(enterColumns||entranceRegistry){const auto modal=modalBounds(uiLogical(clientBounds()));
    body("loop-range",pending_==Pending::LoopSection,{loopInputs_[1],loopInputs_[2],static_cast<LoopNumberEntry*>(loopInputs_[1])->scrubLabel(),static_cast<LoopNumberEntry*>(loopInputs_[2])->scrubLabel()},toDisplay({modal.x+6,modal.y+LoopFormLayout::rangeLabel,modal.w-12,LoopFormLayout::rangeField+textControlHeight-LoopFormLayout::rangeLabel}));
    body("loop-playback",pending_==Pending::LoopSection,{loopInputs_[3],loopRepeat_,loopDirection_},toDisplay({modal.x+6,modal.y+LoopFormLayout::direction,modal.w-12,LoopFormLayout::repeat+textControlHeight-LoopFormLayout::direction}));
    body("sheet-layout",pending_==Pending::SpriteSheet&&sheetPage_==0,{sheetLayouts_[0],sheetLayouts_[1],sheetLayouts_[2],sheetLayouts_[3],sheetButtons_[1],sheetButtons_[4],sheetButtons_[5],sheetValue_});
    body("sheet-source",pending_==Pending::SpriteSheet&&sheetPage_==1,{sheetButtons_[2],sheetButtons_[3],sheetButtons_[6],sheetSplitLayers_,sheetSplitLoops_});
    body("sheet-output",pending_==Pending::SpriteSheet&&sheetPage_==2&&sheetOutputFile_,{sheetOpenAfter_,sheetName_,sheetLocation_});}

    // Build the requested order first. Repeatedly moving every child to the
    // back shifts the entire sibling vector even when the final order is stable.
    std::vector<ui::Widget*> requested;
    auto raise=[this,&requested](ui::Widget* w){if(w && w->parent()==this)requested.push_back(w);};

    auto column=[&](int id){

      for(int tab:docking_.groups[docking_.groupOf(id)].tabs)if(tab!=id)raise(dockingTabs_[tab]);

      raise(floatingSurfaces_[id]);

      if(id==0){for(auto w:swatches_)if(!w->active)raise(w);for(auto w:swatches_)if(w->active)raise(w);raise(paletteGrowthHandle_);raise(paletteScrollBar_);raise(paletteHorizontalBar_);for(auto w:{pickerAdd_,paletteActions_,paletteLibrary_,paletteLock_,primaryRole_,secondaryRole_})raise(w);raise(paletteSelectionOverlay_);}

      if(id>=4&&id<=7){const auto& p=pickerColumns_[id];raise(p.picker);for(auto w:{p.primary,p.secondary,p.add,p.settings,p.restore})raise(w);for(auto w:p.recent)raise(w);}
      if(id==1){raise(colorPicker_);for(auto w:{pickerPrimary_,pickerSecondary_,pickerAdd_,pickerScheme_,pickerRestore_})raise(w);for(auto w:recentButtons_)raise(w);}

      if(id==2){for(const auto* list:{&layerRows_,&layerEyes_,&layerLocks_,&layerAutoLinks_,&layerContentIcons_,&frameHeaders_,&frameCells_,&timelineInactive_})for(auto w:*list)raise(w);raise(layerProperties_);raise(layerQuickSettings_);raise(layerLabelSeparator_);for(auto w:layerQuickButtons_)raise(w);raise(timelineHorizontal_);raise(timelineVertical_);}

      if(id==(freeTileInstancesSeparate_?13:2)){raise(freeTileInstancesPanel_);raise(freeTileInstanceSettings_);}
      if(id==3)raise(previewPanel_);
      if(id==9)raise(referencePanel_);
      if(id==10)raise(tabletPanel_);if(id==11){raise(tilesetPanel_);if(tilesetPanel_)raise(tilesetPanel_->paintAction());raise(tilesetAdd_);raise(tilesetDelete_);}if(id==12){raise(brushLibraryPanel_);for(auto b:brushLibraryActions_)raise(b);}
      if(id==8){raise(historyList_);raise(historySettings_);}

      raise(dockingTabs_[id]);if(columnFloating(id))raise(columnClose_[id]);

    };

    // EditorCanvasHost mounts quick bars for every visible document pane.
    // Keep them below floating columns and modal controls in the same order.
    const auto currentControls="moonsprite.document-controls."+std::to_string(currentDocument().identity());
    for(auto child:children())if(dynamic_cast<QuickCommandBar*>(child)||child->hasProperty(currentControls))raise(child);
    for(const auto& session:projects_){
      const auto controls="moonsprite.document-controls."+std::to_string(session->value->identity());
      for(auto child:children())if(child->hasProperty(controls))raise(child);
    }
    const auto visibility=columnVisibility();std::vector<int> overlays;

    for(const auto& group:docking_.groups)for(int id:group.tabs)if(docking_.shown(id,visibility)){if(group.dock==panels::Dock::Floating && (docking_.custom || id==3))overlays.push_back(id);else column(id);}

    auto pane=[&](const auto& floating){
      for(auto child:children())if(child->getProperty("moonsprite.document-pane."+floating.document))raise(child);
      for(auto child:children())if(child->getProperty("moonsprite.document-controls."+floating.document))raise(child);
      if(floating.document==std::to_string(currentDocument().identity())){raise(canvasHorizontal_);raise(canvasVertical_);}
    };
    for(const auto& floating:documentPanes_.floating)if(!floating.pinned)pane(floating);
    if(pending_!=Pending::None||nativeSaveFeedbackComplete(*this))overlays.push_back(-1);

    std::stable_sort(overlays.begin(),overlays.end(),[this](int a,int b){if(a<0)return false;if(b<0)return true;return groupFocus(a)<groupFocus(b);});

    for(int id:overlays)if(id>=0)column(id);
    for(const auto& floating:documentPanes_.floating)if(floating.pinned)pane(floating);
    for(int id:overlays){if(id<0){raise(modalSurface_);const auto controls=children();for(auto child:controls)if(modalControl(child))raise(child);}}

    // Legacy rail180, floating220+, rail with an open flyout240.
    if(toolRailFlyoutOpen_ && pending_==Pending::None){if(auto grip=toolRailGrip(*this))raise(grip);for(auto button:toolRail_)raise(button);raise(railScrollBar_);}
    if(dockFeedback_ && !dockFeedback_->hasFlags(ui::HIDDEN))raise(dockFeedback_);
    for(auto child:children())if(child->getProperty("moonsprite.document-pane-drag-overlay")&&!child->hasFlags(ui::HIDDEN))raise(child);
    std::unordered_set<ui::Widget*> seen;std::vector<ui::Widget*> suffix;suffix.reserve(requested.size());
    // Raising a widget twice gives its last occurrence priority.
    for(auto at=requested.rbegin();at!=requested.rend();++at)if(seen.insert(*at).second)suffix.push_back(*at);
    const bool ordered=std::equal(suffix.begin(),suffix.end(),children().rbegin());
    if(smoke_ && _wgetenv(L"MOONSPRITE_STACK_REFERENCE")){auto expected=children();for(auto w:requested){expected.erase(std::find(expected.begin(),expected.end(),w));expected.push_back(w);}auto optimized=children();for(auto at=suffix.rbegin();at!=suffix.rend();++at){optimized.erase(std::find(optimized.begin(),optimized.end(),*at));optimized.push_back(*at);}if(expected!=optimized)throw std::runtime_error("Widget stacking optimization differs from sequential raises");}
    if(!ordered)for(auto at=suffix.rbegin();at!=suffix.rend();++at)if(children().back()!=*at)moveChildTo(*at,children().back());
    if(enterColumns){std::vector<std::string> entranceOrder{ui_motion::workspaceEntranceKey};for(int dock=0;dock<3;++dock)entranceOrder.push_back(std::string(ui_motion::dockStackEntrancePrefix)+std::to_string(dock));for(int id=0;id<panels::columnCount;++id)if(columnShown(id)&&!columnFloating(id))entranceOrder.push_back(std::string(ui_motion::columnEntrancePrefix)+std::to_string(id));for(int id:overlays)if(id>=0)entranceOrder.push_back(std::string(ui_motion::columnEntrancePrefix)+std::to_string(id));ui_motion::EmbeddedEntranceLayer::orderColumns(*this,entranceOrder);}


  }

void Editor::beginPanelGesture(int id,const ui::MouseMessage& mouse,int edges,bool wholeGroup) {

    if(pending_!=Pending::None || (pending_==Pending::None && currentDocument().active()) || timelineGesture_.kind || panelGesture_.id>=0)return;

    if(mouse.right()){showColumnContextMenu(Column(id));return;}if(!mouse.left())return;

    pendingPanelPointer_.reset();auto& d=panelGesture_;d={};d.id=id;d.edges=edges;d.wholeGroup=wholeGroup || edges || columnFloating(id);d.origin=d.pointer=mouse.position();d.before=docking_;d.tabStart=dockingTabs_[id]->bounds();d.start=columnGeometry(uiLogical(bounds())).panel[id];

    manager()->setCapture(this,true);
    if(hasCapture())setProperty(std::make_shared<ui::Property>("moonsprite.geometry-capture"));
    requestFocus();panelDockTimer_.start();

  }

void Editor::finishPanelGesture(bool cancel) {

    if(panelGesture_.id<0)return;if(!cancel)flushDockPointer();else pendingPanelPointer_.reset();
    auto motion=std::dynamic_pointer_cast<WorkspaceMotion>(getProperty(WorkspaceMotion::key));if(motion)motion->immediate=true;
    struct FinalGeometry{std::shared_ptr<WorkspaceMotion> motion;~FinalGeometry(){if(motion)motion->immediate=false;}}finalGeometry{motion};
    const auto d=panelGesture_;panelGesture_={};panelDockTimer_.stop();if(hasCapture())releaseMouse();

    if(cancel)docking_=d.before;

    else if(!d.moved)docking_.select(d.id);

    else if(!d.edges && d.before.groups[d.before.groupOf(d.id)].dock!=panels::Dock::Floating && (d.confirmed.group>=0 || d.confirmed.dock!=panels::Dock::Floating)){

      initializeDocking();if(d.wholeGroup)docking_.placeGroup(d.id,d.confirmed.dock,d.confirmed.group,d.confirmed.after,d.confirmed.merge,d.start,d.confirmed.tabIndex);else docking_.place(d.id,d.confirmed.dock,d.confirmed.group,d.confirmed.after,d.confirmed.merge,d.start,d.confirmed.tabIndex);

    }else if(d.moved && !d.edges && (d.before.groups[d.before.groupOf(d.id)].dock!=panels::Dock::Floating || (!d.wholeGroup && d.before.groups[d.before.groupOf(d.id)].tabs.size()>1))){docking_=d.before;}

    if(!cancel && d.moved && docking_.groups[docking_.groupOf(d.id)].dock==panels::Dock::Floating)docking_.groups[docking_.groupOf(d.id)].floatingArea=floatingArea(uiLogical(bounds()));

    if(dockFeedback_)dockFeedback_->setVisible(false);

    const bool geometryOnly=d.moved && (d.edges || d.before.groups[d.before.groupOf(d.id)].dock==panels::Dock::Floating);

    if(cancel || !geometryOnly)refresh();else if(motion)setBounds(bounds());if(!cancel)saveWorkspaceSizes();updateNavigationCursor();

  }

void Editor::tickPanelGesture() {

    flushDockPointer();

    auto& d=panelGesture_;if(d.id<0)return;if(!hasCapture()){finishPanelGesture(true);return;}

    if(!d.moved)return;

    if(!d.edges && !(d.confirmed==d.candidate) && (d.candidate.group>=0 || d.candidate.dock!=panels::Dock::Floating) && std::chrono::steady_clock::now()>=d.due){const auto previous=dockFeedbackBounds();d.confirmed=d.candidate;if(dockFeedback_)dockFeedback_->invalidateRect(previous|dockFeedbackBounds());}

  }

gfx::Rect Editor::dockGhostRect()const{

    const auto& d=panelGesture_;if(d.id<0)return {};

    const auto pointer=uiLocalPoint(d.pointer,bounds().origin());

    const int width=font_.inkBounds(dockingTabs_[d.id]->caption).w+10;

    return {pointer.x-width/2,pointer.y+uiGap,width,Layout::tabHeight};

  }

gfx::Rect Editor::dockFeedbackBounds()const{

    const auto& d=panelGesture_;if(d.id<0 || !d.moved)return {};

    auto ghost=toDisplay(dockGhostRect());

    if(d.confirmed.group>=0 || d.confirmed.dock!=panels::Dock::Floating){auto r=d.confirmed.preview;ghost|=toDisplay(gfx::Rect(r.x,r.y,r.w,r.h));}

    return ghost;

  }

void Editor::flushDockPointer(){if(!pendingPanelPointer_)return;const auto pointer=*pendingPanelPointer_;pendingPanelPointer_.reset();if(panelGesture_.id>=0 && hasCapture())updatePanelGesture(pointer);}

void Editor::moveFloatingWidgets(int id,gfx::Point delta){

    if(delta==gfx::Point())return;

    std::vector<ui::Widget*> widgets;

    const int group=docking_.groupOf(id);

    auto add=[&](ui::Widget* child){if(child && child->parent()==this && !child->hasFlags(ui::HIDDEN))widgets.push_back(child);};

    for(int column:docking_.groups[group].tabs){

      add(dockingTabs_[column]);add(floatingSurfaces_[column]);add(columnClose_[column]);

      if(column==0){add(paletteHorizontalBar_);add(paletteGrowthHandle_);add(paletteSelectionOverlay_);add(paletteScrollBar_);for(auto w:swatches_)add(w);for(auto w:{pickerAdd_,paletteActions_,paletteLibrary_,paletteLock_,primaryRole_,secondaryRole_})add(w);}

      if(column>=4&&column<=7){const auto& p=pickerColumns_[column];add(p.picker);for(auto w:{p.primary,p.secondary,p.add,p.settings,p.restore})add(w);for(auto w:p.recent)add(w);}
      if(column==1){add(colorPicker_);for(auto w:{pickerPrimary_,pickerSecondary_,pickerAdd_,pickerScheme_,pickerRestore_})add(w);for(auto w:recentButtons_)add(w);}

      if(column==2){for(const auto* list:{&layerRows_,&layerEyes_,&layerLocks_,&layerAutoLinks_,&layerContentIcons_,&frameHeaders_,&frameCells_,&timelineInactive_})for(auto w:*list)add(w);add(layerProperties_);add(layerQuickSettings_);add(layerLabelSeparator_);for(auto w:layerQuickButtons_)add(w);}

      if(column==2){add(timelineHorizontal_);add(timelineVertical_);}

      if(column==3)add(previewPanel_);
      if(column==9)add(referencePanel_);
      if(column==10)add(tabletPanel_);if(column==11){add(tilesetPanel_);if(tilesetPanel_)add(tilesetPanel_->paintAction());add(tilesetAdd_);add(tilesetDelete_);}if(column==12){add(brushLibraryPanel_);for(auto b:brushLibraryActions_)add(b);}
      if(column==8){add(historyList_);add(historySettings_);}
      if(column==(freeTileInstancesSeparate_?13:2)){add(freeTileInstancesPanel_);add(freeTileInstanceSettings_);}

    }

    auto visibleRegion=[&]{gfx::Region result;

      // The panel surface covers its controls. Only query a separate drawable
      // region for widgets that extend beyond the surface (or standalone panels).
      auto shell=id==3?static_cast<ui::Widget*>(previewPanel_):static_cast<ui::Widget*>(floatingSurfaces_[id]);
      if(shell&&shell->isVisible())shell->getDrawableRegion(result,ui::Widget::kCutTopWindowsAndUseChildArea);
      for(auto child:widgets){
        if(child==shell||(!result.isEmpty()&&result.contains(child->bounds())==gfx::Region::In))continue;
        gfx::Region drawable;child->getDrawableRegion(drawable,ui::Widget::kCutTopWindowsAndUseChildArea);result|=drawable;
      }

      // Window::getDrawableRegion cuts windows above it. Our columns are

      // sibling widgets inside one Window, so apply the same occlusion here.

      const auto geometry=columnGeometry(uiLogical(clientBounds()));

      for(int other=0;other<panels::columnCount;++other){if(!geometry.shown[other] || !columnFloating(other))continue;if(ui_motion::enteringColumn(*this,other))continue;

        const int front=docking_.groupOf(other);if(front==group)continue;

        if(groupFocus(other)<groupFocus(id) || (groupFocus(other)==groupFocus(id) && front<group))continue;

        const auto r=geometry.panel[other];result-=gfx::Region(toDisplay(gfx::Rect(r.x,r.y,r.w,r.h)));

      }

      if(pending_!=Pending::None)result-=gfx::Region(dialogDisplayBounds());

      return result;

    };

    const auto oldDrawable=visibleRegion();
    gfx::Region reusable;
    if(display()&&!display()->nativeWindow()->gpuAcceleration()&&
       std::none_of(docking_.groups[group].tabs.begin(),docking_.groups[group].tabs.end(),
         [this](int column){return ui_motion::enteringColumn(*this,column);})){
      reusable=oldDrawable;
      reusable-=getUpdateRegion();
      reusable-=display()->getInvalidRegion();
      const auto excludeDirty=[&](const auto& visit,ui::Widget* widget)->void{
        if(reusable.isEmpty()||widget->hasFlags(ui::HIDDEN))return;
        reusable-=widget->getUpdateRegion();
        for(auto* child:widget->children())visit(visit,child);
      };
      for(auto* widget:widgets)excludeDirty(excludeDirty,widget);
    }

    if(std::find(widgets.begin(),widgets.end(),paletteSelectionOverlay_)!=widgets.end()){paletteSelectionBorder_.offset(delta);for(auto& edge:paletteSelectionEdges_){edge.border.offset(delta);edge.clip.offset(delta);for(auto& piece:edge.pieces)piece.offset(delta);}}

    for(auto child:widgets){
      child->offsetWidgets(delta.x,delta.y);
      // Compound panels cache absolute inner viewports in onResize. Moving the
      // outer widget must refresh those caches even when its size is unchanged.
      if(!dynamic_cast<PixelButton*>(child)&&!dynamic_cast<FloatingColumnSurface*>(child))child->setBounds(child->bounds());
    }
    for(int column:docking_.groups[group].tabs)ui_motion::EmbeddedEntranceLayer::translate(*this,(std::string(ui_motion::columnEntrancePrefix)+std::to_string(column)).c_str(),delta);

    const auto newDrawable=visibleRegion();

    gfx::Region damage;
    damage.createSubtraction(oldDrawable,newDrawable);

    // Reuse the intersection at both positions, excluding pending paint.
    // If a control is dirty, the rest of the surface can still be transferred.
    auto source=newDrawable;
    source.offset(-delta.x,-delta.y);
    reusable&=source;
    if(!reusable.isEmpty()){
      ui::move_region(display(),reusable,delta.x,delta.y);
      ++panelBlitMoves_;
    }
    source-=reusable;
    source.offset(delta.x,delta.y);
    damage|=source;
    invalidateRegion(damage);

    ++panelGeometryUpdates_;

  }

void Editor::layoutGestureColumns(int id,bool all,const panels::Geometry* previous){
    for(auto* control:children()){
      if(control->hasProperty(ControlUnderlay::key)||
         (!dynamic_cast<PixelEntry*>(control)&&!dynamic_cast<PixelDropdown*>(control)&&!dynamic_cast<PixelSlider*>(control)))continue;
      control->setProperty(std::make_shared<ControlUnderlay>([this,control](ui::Graphics& target){
        if(homeOpen_||pending_!=Pending::None||advancedActive())return false;
        const auto layout=workspaceLayout(uiLogical(clientBounds()));
        if(!toDisplay({layout.workX,optionsTop(),layout.workW,Layout::optionsHeight}).contains(control->bounds()))return false;
        ui::Graphics background(target.display(),base::AddRef(target.getInternalSurface()),bounds().x,bounds().y);
        background.saveClip();
        background.clipRect(target.getClipBounds().offset(control->bounds().origin()-bounds().origin()));
        {UiPaintScale scale(background);paintWorkLayer(background,uiLogical(clientBounds()));}
        background.restoreClip();
        return true;
      }));
    }

    if(all){
      const auto& before=*previous;
      const auto after=columnGeometry(uiLogical(clientBounds()));
      const auto displayRect=[&](panels::Rect r){return toDisplay({r.x,r.y,r.w,r.h});};
      gfx::Region damage;
      for(const auto& group:docking_.groups){
        int active=-1;for(int tab:group.tabs)if(after.shown[tab])active=tab;
        if(active<0 || before.panel[active]==after.panel[active])continue;
        const auto oldFrame=displayRect(before.panel[active]);
        const auto newFrame=displayRect(after.panel[active]);
        const auto coverage=oldFrame.createUnion(newFrame);
        const ScopedGeometryDamage deferDamage(coverage);
        layoutPanelTabs(active);
        for(int tab:group.tabs)if(after.shown[tab]){
          if(tab==0 || panels::isPicker(tab))layoutPalette(tab);
          if(tab==2)layoutLayers();
        }
        damage|=gfx::Region(coverage);
      }
      if(!(before.canvas==after.canvas)){
        const auto oldCanvas=displayRect(before.canvas);
        const auto newCanvas=displayRect(after.canvas);
        const auto coverage=oldCanvas.createUnion(newCanvas);
        const ScopedGeometryDamage deferDamage(coverage);
        // Tabs span the window. Only their document panes track the dock.
        layoutDocumentPanes();
        if(before.canvas.x!=after.canvas.x||before.canvas.w!=after.canvas.w)
          layoutToolOptions();
        // Dock resizing changes the visible crop, not the artwork transform.
        layoutCanvasScrollBars();
        damage|=gfx::Region(coverage);
      }
      if(damage.isEmpty())return;
      raiseDockWidgets();
      invalidateRegion(damage);
    }else{
      const auto r=columnGeometry(uiLogical(clientBounds())).panel[id];
      const auto frame=toDisplay({r.x,r.y,r.w,r.h});
      {
        const ScopedGeometryDamage damage(frame);
        if(auto* surface=floatingSurfaces_[id];surface&&surface->isVisible()&&surface->bounds()!=frame)
          surface->setBounds(frame);
        layoutPanelTabs(id);
        if(id==0||panels::isPicker(id))layoutPalette(id);
        if(id==2)layoutLayers();
      }
      raiseDockWidgets();
      invalidateRect(frame);
    }

    ++panelGeometryUpdates_;

  }

void Editor::updatePanelGesture(gfx::Point pointer) {

    auto& d=panelGesture_;if(d.id<0)return;const auto previousFeedback=dockFeedbackBounds();d.pointer=pointer;const auto delta=pointer-d.origin;

    if(!d.moved && std::hypot(double(delta.x),double(delta.y))<(d.edges?1:8))return;

    d.moved=true;initializeDocking();const auto rc=uiLogical(bounds());

    if(d.edges>=16){const auto pinnedCanvas=currentView().canvas.origin();const auto pinnedOrigin=currentView().rotation.forward({currentView().canvas.x,currentView().canvas.y},canvasRotationPivot());const auto previous=columnGeometry(uiLogical(clientBounds()));const auto resizedDock=docking_.groups[docking_.groupOf(d.id)].dock;for(auto& group:docking_.groups)if(group.dock==resizedDock)group.fixedExtent=0;if((d.edges==128&&std::abs(delta.y)>uiScale)||(d.edges==256&&std::abs(delta.x)>uiScale))docking_.releaseLockedExtents(resizedDock);const int dx=delta.x/uiScale,dy=delta.y/uiScale;

      if(d.edges==16)docking_.leftWidth=std::clamp(d.before.leftWidth+dx,96,4096);

      else if(d.edges==32)docking_.rightWidth=std::clamp(d.before.rightWidth-dx,96,4096);

      else if(d.edges==64)docking_.bottomShare=std::clamp(double(d.start.h-dy)/std::max(1,dockArea(rc).h),.1,.8);

      else if(d.neighbor>=0){const int own=docking_.groupOf(d.id);const auto geometry=d.before.layout(dockArea(rc),columnVisibility());const auto next=geometry.panel[d.before.groups[d.neighbor].active];

        if(d.edges==128){const auto dock=d.before.groups[own].dock;bool measured=false;for(const auto& group:d.before.groups)measured|=group.dock==dock&&group.lockedExtent>0;double total=0;int count=0;
          for(int i=0;i<int(d.before.groups.size());++i){const auto& group=d.before.groups[i];if(group.dock!=dock)continue;int shown=-1;for(int tab:group.tabs)if(geometry.shown[tab])shown=tab;if(shown<0)continue;docking_.groups[i].weight=measured?std::max(1,geometry.panel[shown].h):group.weight;total+=docking_.groups[i].weight;++count;}
          const double change=std::clamp(dy,std::min(0,70-d.start.h),std::max(0,next.h-70))*total/std::max(1,dockArea(rc).h-2*(count-1));docking_.groups[own].weight+=change;docking_.groups[d.neighbor].weight-=change;

        }else{docking_.resizeBottomPair(d.before,geometry,own,d.neighbor,dx);}

      }

      layoutGestureColumns(d.id,true,&previous);
      const auto restored=runtimePreferences_.index("editing.rotationIndicatorPosition.Select")==1?view::Point{pinnedCanvas.x,pinnedCanvas.y}:currentView().rotation.inverse(pinnedOrigin,canvasRotationPivot());
      currentView().canvas.x=restored.x;currentView().canvas.y=restored.y;layoutCanvasScrollBars();return;

    }

    if(d.edges){
      // A floating column must retain its title and its actual header controls.
      int actions=0;for(auto child:children())if(auto b=dynamic_cast<PixelButton*>(child);b&&b->isVisible()&&b->columnHeaderAction&&widgetColumn(b)==d.id)actions+=UiSpacing::iconSize-1;
      if(d.id==3&&previewPanel_)for(auto child:previewPanel_->children())if(auto b=dynamic_cast<PixelButton*>(child);b&&b->isVisible())actions+=UiSpacing::iconSize-1;
      if(d.id==9&&referencePanel_)for(auto b:referencePanel_->headerActions())if(b->isVisible())actions+=UiSpacing::iconSize-1;
      const int title=d.id==2?0:font_.measure(panelLanguageName(*this,d.id));
      const gfx::Size minimum(std::max(d.id==2?180:96,title+actions+12),ColumnChrome::headerHeight+2+2*textControlHeight+6);
      const auto area=floatingArea(rc);const auto adjusted=resizedPanel(gfx::Rect(d.start.x,d.start.y,d.start.w,d.start.h),gfx::Point(delta.x/uiScale,delta.y/uiScale),d.edges,gfx::Rect(area.x,area.y,area.w,area.h),minimum);auto& group=docking_.groups[docking_.groupOf(d.id)];const panels::Rect next{adjusted.x,adjusted.y,adjusted.w,adjusted.h};const auto previous=columnGeometry(uiLogical(clientBounds())).panel[d.id];if(previous==next)return;group.floating=next;group.floatingArea=floatingArea(rc);docking_.custom=true;layoutGestureColumns(d.id,false);
      gfx::Region exposed(toDisplay({previous.x,previous.y,previous.w,previous.h}));
      exposed-=gfx::Region(toDisplay({next.x,next.y,next.w,next.h}));
      if(!exposed.isEmpty())invalidateRegion(exposed);
      return;
    }

    // Floating columns only move. Docking is an explicit context-menu action.

    if(d.before.groups[d.before.groupOf(d.id)].dock==panels::Dock::Floating){

      d.candidate={};d.confirmed={};auto& group=docking_.groups[docking_.groupOf(d.id)];

      const auto previous=columnGeometry(uiLogical(clientBounds())).panel[d.id];

      const panels::Rect next{d.start.x+delta.x/uiScale,d.start.y+delta.y/uiScale,d.start.w,d.start.h};group.floating=next;group.floatingArea=floatingArea(rc);docking_.custom=true;

      const auto positioned=columnGeometry(uiLogical(clientBounds())).panel[d.id];group.floating=positioned;

      const gfx::Point movement((positioned.x-previous.x)*uiScale,(positioned.y-previous.y)*uiScale);

      if(dockFeedback_)dockFeedback_->setVisible(false);moveFloatingWidgets(d.id,movement);return;

    }

    // Preview is evaluated against the unchanged dock layout, never the dragged one.

    auto reference=d.before;if(!reference.custom){reference=docking_;reference.custom=true;}

    auto geometry=d.before.custom?reference.layout(dockArea(rc),columnVisibility(),Layout::gap,floatingArea(rc)):columnGeometry(rc);const auto local=uiLocalPoint(pointer,bounds().origin());const int px=local.x,py=local.y;

    auto next=reference.targetAt(px,py,d.id,geometry,dockArea(rc),(d.candidate.group>=0 || d.candidate.dock!=panels::Dock::Floating)?&d.candidate:nullptr);
    if(next.merge)next={};

    if(d.wholeGroup && next.group==reference.groupOf(d.id) && !next.merge)next={};

    if(next.merge && next.group>=0){

      const auto& tabs=reference.groups[next.group].tabs;next.tabIndex=int(tabs.size());

      const auto target=geometry.panel[tabs.front()];int edge=target.x+(tabs.size()==1?5:0);

      for(int index=0;index<int(tabs.size());++index){int tab=tabs[index];if(!columnVisibility()[tab])continue;const int width=font_.inkBounds(dockingTabs_[tab]->caption).w+10;if(px<edge+width/2){next.tabIndex=index;break;}edge+=width-1;}

      next.preview={edge,target.y,std::max(14,font_.inkBounds(dockingTabs_[d.id]->caption).w+10),14};

    }

    if(!(next==d.candidate)){d.candidate=next;d.confirmed={};d.due=std::chrono::steady_clock::now()+std::chrono::milliseconds(100);}

    if(dockFeedback_){dockingTabs_[d.id]->setVisible(false);if(dockFeedback_->bounds()!=bounds())dockFeedback_->setBounds(bounds());dockFeedback_->setVisible(true);if(children().back()!=dockFeedback_)moveChildTo(dockFeedback_,children().back());dockFeedback_->invalidateRect(previousFeedback|dockFeedbackBounds());}

  }

bool Editor::dispatchPanelGesture(ui::Message* msg){
 // Document dividers/headers and inactive floating canvases own their press
 // before any covered inspector can start scrolling or moving.
 if(msg->type()==ui::kMouseDownMessage&&pending_==Pending::None&&!hasCapture()){
  if(processDocumentPanes(msg))return true;
  const auto point=static_cast<ui::MouseMessage*>(msg)->position();
  if(frontWidgetAt(point,false)==this)for(const auto& pane:documentPanes_.floating)
   if(gfx::Rect(int(pane.initial.left),int(pane.initial.top),int(pane.initial.width),int(pane.initial.height)).contains(point))return false;
 }
 if(advancedActive()&&pending_==Pending::None&&panelGesture_.id<0&&sizeDrag_==SizeDrag::None)return false;
 if(auto mouse=dynamic_cast<ui::MouseMessage*>(msg);mouse&&msg->type()==ui::kMouseDownMessage&&pending_==Pending::None&&!hasCapture()){
  std::vector<ui::Widget*> widgets(children().begin(),children().end());
  for(std::size_t i=0;i<widgets.size();++i){auto w=widgets[i];if(!w->isVisible())continue;for(auto c:w->children())widgets.push_back(c);
   if(auto b=dynamic_cast<PixelButton*>(w);b&&!b->tab&&!b->labelOnly&&b->bounds().contains(mouse->position())&&widgetColumn(b)>=0)return false;
  }
 }
 // Floating documents sit above docked columns; pinned documents also sit
 // above floating columns. Do not start a gesture on the covered column.
 if(msg->type()==ui::kMouseDownMessage&&pending_==Pending::None&&!homeOpen_&&!hasCapture()){
  const auto point=static_cast<ui::MouseMessage*>(msg)->position();
  for(const auto& pane:documentPanes_.floating)if(pane.pinned||topFloatingColumnAt(point)<0)
   for(auto child:children())if(child->getProperty("moonsprite.document-pane."+pane.document)&&child->isVisible()&&child->bounds().contains(point))return false;
 }
 return manager()->isWidgetClickable(this) && (processLayerLabelResize(msg) || processSizeDrag(msg) || processLoopTrack(msg) || processPanelGesture(msg));
}

Editor::PanelResizeHit Editor::panelResizeAt(gfx::Point point)const{
    if(advancedActive())return {};

    if(!docking_.custom || homeOpen_ || pending_!=Pending::None || currentDocument().active())return {};

    for(auto close:columnClose_)if(close && close->isVisible() && close->bounds().contains(point))return {};

    const auto geometry=columnGeometry(uiLogical(clientBounds()));

    const int floating=topFloatingColumnAt(point);

    if(floating>=0){const auto r=geometry.panel[floating];return {floating,panelResizeEdges(toDisplay(gfx::Rect(r.x,r.y,r.w,r.h)),point),-1};}

    for(int id=0;id<panels::columnCount;++id){if(!geometry.shown[id])continue;

      const auto r=geometry.panel[id];const int own=docking_.groupOf(id);const auto dock=docking_.groups[own].dock;

      auto contains=[&](gfx::Rect box){return toDisplay(box).contains(point);};

      if(dock==panels::Dock::Left && contains({r.x+r.w-1,r.y,4,r.h}))return {id,16,-1};

      if(dock==panels::Dock::Right && contains({r.x-3,r.y,4,r.h}))return {id,32,-1};

      if(dock==panels::Dock::Bottom && contains({r.x,r.y-3,r.w,4}))return {id,64,-1};

      for(int other=0;other<panels::columnCount;++other){if(!geometry.shown[other])continue;

        const int neighbor=docking_.groupOf(other);if(own==neighbor || docking_.groups[neighbor].dock!=dock)continue;

        const auto n=geometry.panel[other];const bool vertical=dock==panels::Dock::Left || dock==panels::Dock::Right;

        const bool adjacent=vertical?n.y==r.y+r.h+Layout::gap:n.x==r.x+r.w+Layout::gap;

        const auto band=vertical?gfx::Rect(r.x,r.y+r.h-1,r.w,4):gfx::Rect(r.x+r.w-1,r.y,4,r.h);

        if(dock!=panels::Dock::Floating && adjacent && contains(band))return {id,vertical?128:256,neighbor};

      }

    }

    return {};

  }

const char* Editor::panelResizeHitCursor(int edges){return edges>=16?(edges==16 || edges==32 || edges==256?"ew-resize":"ns-resize"):panelResizeCursor(edges);}

bool Editor::processPanelGesture(ui::Message* msg) {
    if(auto mouse=dynamic_cast<ui::MouseMessage*>(msg);mouse&&panelGesture_.id<0&&!hasCapture()&&referencePanel_&&referencePanel_->isVisible()&&referencePanel_->actionAt(mouse->position()))return false;
    if(advancedActive()&&pending_==Pending::None&&panelGesture_.id<0&&sizeDrag_==SizeDrag::None)return false;

    if(panelGesture_.id>=0){

      if(msg->type()==ui::kKeyDownMessage){if(static_cast<ui::KeyMessage*>(msg)->scancode()==ui::kKeyEsc)finishPanelGesture(true);return true;}

      if(msg->type()==ui::kFocusLeaveMessage && !hasCapture()){finishPanelGesture(true);return false;}

      if(msg->type()==ui::kMouseMoveMessage){pendingPanelPointer_=static_cast<ui::MouseMessage*>(msg)->position();return true;}

      if(msg->type()==ui::kMouseUpMessage){updatePanelGesture(static_cast<ui::MouseMessage*>(msg)->position());tickPanelGesture();

        finishPanelGesture();return true;}

    }

    if(msg->type()!=ui::kMouseDownMessage || homeOpen_)return false;

    const auto mouse=static_cast<ui::MouseMessage*>(msg);focusOverlayAt(mouse->position());

    if(pending_!=Pending::None)return false;

    // A shared dock divider can overlap the next column's title bounds.

    // Preserve its resize route before starting a tab/title move.

    if(!docking_.custom && sizeHandleAt(mouse->position())!=SizeDrag::None)return false;

    raiseFloatingAt(mouse->position());const auto rc=uiLogical(bounds());const auto geometry=columnGeometry(rc);const int floatingHit=topFloatingColumnAt(mouse->position());

    for(auto child:children())if(auto button=dynamic_cast<PixelButton*>(child))if(!button->labelOnly && !button->tab && button->bounds().contains(mouse->position()) && button->isVisible() && widgetColumn(button)>=0 && (floatingHit<0 || widgetColumn(button)==floatingHit))return false;

    if(mouse->left()){const auto resize=panelResizeAt(mouse->position());if(resize.edges){beginPanelGesture(resize.id,*mouse,resize.edges);panelGesture_.neighbor=resize.neighbor;return true;}}



    for(int id=0;id<panels::columnCount;++id){auto tab=dockingTabs_[id];if(tab && !tab->hasFlags(ui::HIDDEN) && tab->isEnabled() && tab->bounds().contains(mouse->position()) && (floatingHit<0 || docking_.groupOf(id)==docking_.groupOf(floatingHit))){beginPanelGesture(id,*mouse);return true;}}

    for(int id=0;id<panels::columnCount;++id)if(columnClose_[id] && !columnClose_[id]->hasFlags(ui::HIDDEN) && columnShown(id) && (floatingHit<0 || floatingHit==id) && columnClose_[id]->bounds().contains(mouse->position()))return false;

    // The legacy independent preview owns its capture/coalesced move path.

    // Managed docked previews use the shared tab dispatcher above.

    if(!docking_.custom && previewPanel_ && columnShown(3) && previewPanel_->bounds().contains(mouse->position()))return false;

    for(int id=panels::columnCount-1;id>=0;--id){if(!geometry.shown[id] || (floatingHit>=0 && id!=floatingHit))continue;auto r=geometry.panel[id];const auto physical=toDisplay(gfx::Rect(r.x,r.y,r.w,r.h));

      const int headerHeight=ColumnChrome::bodyTop({0,0,1,1},columnFloating(id));
      if(toDisplay(gfx::Rect(r.x,r.y,r.w,headerHeight)).contains(mouse->position())){beginPanelGesture(id,*mouse,0,true);return true;}

    }

    return false;

  }

void Editor::buildColumnContextMenu(PixelMenu& menu,Column column) {

    configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));

    const char* commands[]{"togglePalettePanel","toggleColorPanel","toggleLayersPanel","togglePreviewPanel"};

    auto add=[&](std::u32string title,const char* icon,std::function<void()> action={}) {

      auto item=new PixelMenuItem(font_,skin_,std::move(title));item->iconSkin=&toolIcons_;item->menuMarks=&toolIcons_;item->icon=icon;

      item->setEnabled(pending_==Pending::None && bool(action));

      if(action)item->Click.connect(action);

      menu.addChild(item);return item;

    };

    if(int(column)==2||int(column)==13){auto child=new PixelMenu(skin_);auto entry=new PixelMenuItem(font_,skin_,preferenceMessage(*this,U"layers.thumbnailSize"));entry->setSubmenu(child);menu.addChild(entry);const char32_t* labels[]{U"layers.density.compact",U"layers.density.normal",U"layers.density.detailed",U"layers.density.expanded",U"layers.density.large",U"layers.density.huge"};for(int i=0;i<6;++i){auto item=new PixelMenuItem(font_,skin_,preferenceMessage(*this,labels[i]));item->menuMarks=&toolIcons_;item->checked=[this,i]{return timelineDensity_==i;};item->Click.connect([this,i]{setTimelineDensity(i);});child->addChild(item);}}

    if(int(column)==13){add(preferenceMessage(*this,U"freeTiles.instanceLayerSettings"),"properties",[this]{showFreeTileInstancePanelSettings();});menu.addChild(new PixelMenuSeparator(skin_));}
    if(int(column)==11){auto item=add(preferenceMessage(*this,U"tileset.clearUnused"),"delete",[this]{if(currentDocument().layer().kind=="free-tile"){tilesetPanel_->cancelPending();if(currentDocument().clearUnusedTilesetTiles(tilesetPanel_->selectedTilesetId()))refresh();}else tilesetPanel_->clearUnused();});item->setEnabled(pending_==Pending::None&&tilesetPanel_&&(tilesetPanel_->canManage()||tilesetPanel_->canAddSource()));menu.addChild(new PixelMenuSeparator(skin_));}
    add(panelLanguageFormat(preferenceMessage(*this,U"panel.hide"),panelLanguageName(*this,int(column))),"eyeOff",[this,column]{cancelStroke();if(int(column)==13){freeTileInstancesOpen_=false;refresh();}else if(int(column)==12)menuCommands_.invoke("toggleBrushLibraryPanel");else if(int(column)==11)menuCommands_.invoke("toggleTilesetPanel");else if(int(column)==10)menuCommands_.invoke("panelTabletAssist");else if(int(column)==9)menuCommands_.invoke("panelReference");else if(int(column)==8)menuCommands_.invoke("panelHistory");else if(panels::isPicker(int(column)))togglePickerColumn(int(column));else {const char* commands[]{"togglePalettePanel","toggleColorPanel","toggleLayersPanel","togglePreviewPanel"};menuCommands_.invoke(commands[int(column)]);}});

    menu.addChild(new PixelMenuSeparator(skin_));

    const char32_t* docks[]{U"panel.dock.left",U"panel.dock.right",U"panel.dock.bottom",U"panel.dock.floating"};

    const int current=int(docking_.groups[docking_.groupOf(int(column))].dock);

    for(int i=0;i<4;++i)add(preferenceMessage(*this,docks[i]),i==current?"check":"move",[this,column,i]{dockColumn(int(column),panels::Dock(i));});

    if(int(column)==9){menu.addChild(new PixelMenuSeparator(skin_));auto item=add(preferenceMessage(*this,U"preview.relativeLuminance"),"",[this]{referenceSession().relativeLuminance=!referenceSession().relativeLuminance;syncReferencePanels();});item->checked=[this]{return referenceSession().relativeLuminance;};}
    if(column==Column::Preview){menu.addChild(new PixelMenuSeparator(skin_));auto item=add(preferenceMessage(*this,U"preview.relativeLuminance"),"",[this]{previewPanel_->toggleRelativeLuminance();});item->checked=[this]{return previewPanel_->relativeLuminance();};}

  }

gfx::Point Editor::pointerMenuPosition(gfx::Point screenPosition) const {

    // Menu::showPopup/fit_bounds take coordinates relative to parentDisplay.

    return display()->nativeWindow()->pointFromScreen(screenPosition);

  }

void Editor::showColumnContextMenu(Column column) {

    if(pending_!=Pending::None)return;

    PixelMenu menu(skin_);buildColumnContextMenu(menu,column);menu.showPopup(pointerMenuPosition(ui::get_mouse_position()),display());

  }

PixelButton* Editor::button(std::u32string label,std::function<void()> action) {

    auto b=new DialogBackground<PixelButton>(font_,skin_,std::move(label),[this,action=std::move(action)] {

      for(auto& picker:pickerColumns_)if(picker.picker)picker.picker->finishInteraction();

      if(brushRange_) brushRange_->setVisible(false);paletteFocused_=false;action();

      if(pending_==Pending::None) requestFocus();

    }); configureDialogBackground(b);addChild(b);
    b->setProperty(std::make_shared<ControlUnderlay>([this,b](ui::Graphics& target){
      static const bool reference=std::getenv("MOONSPRITE_HEADER_REPLAY_REFERENCE")!=nullptr;
      if(reference||homeOpen_||pending_!=Pending::None||advancedActive())return false;
      const auto layout=workspaceLayout(uiLogical(clientBounds()));
      const bool options=toDisplay({layout.workX,optionsTop(),layout.workW,Layout::optionsHeight}).contains(b->bounds());
      bool eligible=options;
      const int column=widgetColumn(b);
      if(!eligible&&column>=0&&columnShown(column)){
        const auto frame=columnFrame(column);
        eligible=toDisplay(frame).contains(b->bounds());
      }
      if(!eligible)return false;
      ui::Graphics background(target.display(),base::AddRef(target.getInternalSurface()),bounds().x,bounds().y);
      background.saveClip();
      background.clipRect(target.getClipBounds().offset(b->bounds().origin()-bounds().origin()));
      if(options){UiPaintScale scale(background);paintWorkLayer(background,uiLogical(clientBounds()));}
      else paintPanelBackdrops(background,true);
      background.restoreClip();
      return true;
    }));
    return b;

  }

PixelSwitch* Editor::switchButton(std::u32string label,bool checked,std::function<void(bool)> changed) {

    auto b=new DialogBackground<PixelSwitch>(font_,skin_,std::move(label),checked,[this,changed=std::move(changed)](bool value){

      for(auto& picker:pickerColumns_)if(picker.picker)picker.picker->finishInteraction();

      if(brushRange_)brushRange_->setVisible(false);paletteFocused_=false;changed(value);

      if(pending_==Pending::None)requestFocus();

    });configureDialogBackground(b);addChild(b);return b;

  }

Point Editor::canvasPoint(gfx::Point p) const {

    const auto at=canvasDocumentPoint(p);return {int(std::floor(at.x)),int(std::floor(at.y))};

  }

gfx::Rect Editor::documentWorkspaceViewport() const {

    const auto rc=uiLogical(clientBounds()); const auto l=workspaceLayout(rc);

    if(advancedActive()){const int top=advancedMode_==1?Layout::optionsHeight:0;return toDisplay(gfx::Rect(0,top,rc.w,std::max(1,rc.h-top)));}

    const auto content=l.workspaceContent();

    // Keep artwork and pan invalidation inside the inner content frame.

    return toDisplay(gfx::Rect(content.x+1,content.y+1,content.w-1,content.h-2));

  }

gfx::Rect Editor::canvasFullViewport() const {
    if(documentPaneViewport_)return *documentPaneViewport_;
    const auto pane=documentPaneBounds(std::to_string(currentDocument().identity()));
    return pane.isEmpty()?documentWorkspaceViewport():pane;
  }

gfx::Rect Editor::canvasViewport() const {

    auto r=canvasFullViewport();if(!runtimePreferences_.flag("editing.canvasViewScrollbarsEnabled"))return r;

    const double a=currentView().rotation.degrees*3.14159265358979323846/180;const gfx::SizeT<double> b(std::ceil(std::abs(std::cos(a))*currentView().canvas.w+std::abs(std::sin(a))*currentView().canvas.h),std::ceil(std::abs(std::sin(a))*currentView().canvas.w+std::abs(std::cos(a))*currentView().canvas.h));const bool horizontal=b.w>r.w,vertical=b.h>r.h;

    if(vertical || b.h>r.h-(horizontal?6*uiScale:0))r.w-=6*uiScale;

    if(horizontal || b.w>r.w)r.h-=6*uiScale;

    r.w=std::max(1,r.w);r.h=std::max(1,r.h);return r;

  }

void Editor::layoutCanvasScrollBars() {
 if(!canvasHorizontal_)return;
 auto state=std::dynamic_pointer_cast<PaneScrollBars>(getProperty("moonsprite.pane-scrollbars"));
 if(!state){state=std::make_shared<PaneScrollBars>();setProperty(state);}
 if(state->layingOut)return;
 state->layingOut=true;struct Reset{bool& value;~Reset(){value=false;}} reset{state->layingOut};
 auto configure=[&](PixelScrollBar* bar,bool vertical){
  const auto r=canvasViewport(),full=canvasFullViewport();const auto b=canvasDisplayBounds();
  const double size=vertical?b.h:b.w,origin=vertical?b.y:b.x;const int start=vertical?r.y:r.x,page=vertical?r.h:r.w;
  const double upper=clampVirtualCanvasAxis(INFINITY,start,page,size),lower=clampVirtualCanvasAxis(-INFINITY,start,page,size);const double unit=std::max(1.,(upper-lower+page)/(INT_MAX-1.));
  const auto track=PixelScrollBar::gridBounds(r,vertical);if(bar->bounds()!=track)bar->setDockBounds(track);
  bar->configure(int(std::ceil((upper-lower+page)/unit)),std::max(1,int(std::lround(page/unit))),int(std::lround((upper-origin)/unit)));bar->wheelStep=std::max(1,int(std::lround(24*uiScale/unit)));
  bar->setVisible(!getProperty("moonsprite.pane-return-preview."+std::to_string(currentDocument().identity()))&&documentOpen_&&!homeOpen_&&(vertical?r.w<full.w:r.y2()<full.y2()));bar->setEnabled(pending_==Pending::None&&!currentDocument().active());
 };
 configure(canvasHorizontal_,false);configure(canvasVertical_,true);
 // A captured canvas pan changes only the current view's scrollbar values.
 // Other panes, ownership and visibility cannot change until capture ends;
 // finishPan performs the full reconciliation (including cancel/release).
 if(navigation_.pan_.active&&hasCapture()&&!getProperty("moonsprite.pan-layout-reference"))return;
 for(auto it=state->bars.begin();it!=state->bars.end();){
  if(std::none_of(projects_.begin(),projects_.end(),[&](const auto& owner){return owner->value->identity()==it->first;})){
   for(auto bar:it->second){removeChild(bar);delete bar;}it=state->bars.erase(it);
  }else ++it;
 }
 const auto selected=activeSession_;const auto document=activeDocument_;
 struct Restore{Editor& e;std::shared_ptr<ProjectSession> session;std::shared_ptr<Document> document;~Restore(){e.activeSession_=session;e.activeDocument_=document;}} restore{*this,selected,document};
 for(const auto& session:projects_){
  const auto identity=session->value->identity();const auto area=documentPaneBounds(std::to_string(identity));
  const bool show=session!=selected&&!area.isEmpty()&&!advancedActive()&&(documentPanes_.visible()||!documentPanes_.floating.empty());
  if(show&&!state->bars.count(identity)){
   auto& bars=state->bars[identity];
   for(int axis=0;axis<2;++axis){
    auto bar=new PaneScrollBar(skin_,axis!=0);addChild(bar);bar->setTransparent(false);bars[axis]=bar;
    bar->composite=[this](ui::Widget& widget,ui::PaintEvent& event,const std::function<void()>& paint){compositeControl(widget,event,paint);};
    bar->activate=[this,identity,axis]() -> PixelScrollBar* {
     if(pending_!=Pending::None||homeOpen_)return nullptr;
     for(std::size_t index=0;index<projects_.size();++index)if(projects_[index]->value->identity()==identity){activateProject(index);return currentDocument().identity()==identity?(axis?canvasVertical_:canvasHorizontal_):nullptr;}
     return nullptr;
    };
    bar->setProperty(std::make_shared<ui::Property>("moonsprite.document-controls."+std::to_string(identity)));
    bar->changed=[this,weak=std::weak_ptr<ProjectSession>(session),axis](int value){
     const auto owner=weak.lock();if(!owner||pending_!=Pending::None)return;
     const auto beforeSession=activeSession_;const auto beforeDocument=activeDocument_;
     activeSession_=owner;activeDocument_=owner->value;
     struct RestoreOwner{Editor& e;std::shared_ptr<ProjectSession> session;std::shared_ptr<Document> document;~RestoreOwner(){e.activeSession_=session;e.activeDocument_=document;}} restore{*this,beforeSession,beforeDocument};
     const auto v=canvasViewport();const auto b=canvasDisplayBounds();const double size=axis?b.h:b.w,start=axis?v.y:v.x,page=axis?v.h:v.w;const double upper=clampVirtualCanvasAxis(INFINITY,start,page,size),lower=clampVirtualCanvasAxis(-INFINITY,start,page,size),unit=std::max(1.,(upper-lower+page)/(INT_MAX-1.));
     panCanvasDisplay(axis?0:upper-value*unit-b.x,axis?upper-value*unit-b.y:0);constrainCanvas();saveDocumentView();
     activeSession_=beforeSession;activeDocument_=beforeDocument;layoutCanvasScrollBars();invalidateRect(documentPaneBounds(std::to_string(owner->value->identity())));
    };
   }
  }
  if(auto it=state->bars.find(identity);it!=state->bars.end()){
   activeSession_=session;activeDocument_=session->value;
   for(int axis=0;axis<2;++axis)if(show)configure(it->second[axis],axis!=0);else it->second[axis]->setVisible(false);
  }
 }
}

gfx::Rect Editor::changedCanvasPixels() const {

    const auto region=layerStyleDamageBounds(currentDocument().displayTimeline().state(),currentDocument().lastContentChange(),currentDocument().width(),currentDocument().height());if(region.empty()) return {};

    const double scale=canvasScale();

    const double left=std::floor(currentView().canvas.x+region.x*scale)-1,top=std::floor(currentView().canvas.y+region.y*scale)-1;
    const double right=std::ceil(currentView().canvas.x+(region.x+region.w)*scale)+1,bottom=std::ceil(currentView().canvas.y+(region.y+region.h)*scale)+1;
    double l=left,t=top,r=right,b=bottom;if(currentView().rotation.active()){l=t=1e20;r=b=-1e20;for(auto q:std::array<view::Point,4>{{{left,top},{right,top},{left,bottom},{right,bottom}}}){const auto p=currentView().rotation.forward(q,canvasRotationPivot());l=std::min(l,p.x);t=std::min(t,p.y);r=std::max(r,p.x);b=std::max(b,p.y);}l-=2;t-=2;r+=2;b+=2;}
    const auto visible=gfx::RectT<double>(l,t,r-l,b-t).createIntersection(gfx::RectT<double>(canvasViewport()));
    return projectCanvasDrawingBounds(visible);

  }

void Editor::invalidateStrokePixels(std::uint64_t before) {

    if(currentDocument().contentRevision()==before) return;

    renderer_.noteChange(currentDocument());

    if(timelineThumbnailSize()&&columnShown(2)){
      auto state=std::dynamic_pointer_cast<StrokeTimelineRefresh>(getProperty("moonsprite.stroke-timeline-refresh"));
      if(!state){state=std::make_shared<StrokeTimelineRefresh>();setProperty(state);}
      if(!state->queued){
        state->queued=true;
        auto* update=new ui::CallbackMessage([this,weak=std::weak_ptr<StrokeTimelineRefresh>(state)]{
          const auto pending=weak.lock();if(!pending)return;pending->queued=false;
          if(documentOpen_&&timelineThumbnailSize()&&columnShown(2)){layoutLayers();invalidateTimelineGrid();}
        });
        update->setRecipient(ui::Manager::getDefault());ui::Manager::getDefault()->enqueueMessage(update);
      }
    }

    if(recentDrag_.observe(recentColors_,RecentPaintKind::Draw,currentTools().eraser,strokeColor_,true)) {
      persistRecentColors();

      layoutPalette();const auto rc=uiLogical(bounds());const auto l=columnLayout(rc,0);auto dock=l.pickerPanel();dock.offset(rc.x,rc.y);invalidateRect(uiPhysical(dock));

    }

    const auto area=changedCanvasPixels();if(tileRepeatIdentity_==currentDocument().identity()&&currentView().tileRepeat!=repeat::Mode::Off)invalidateRect(canvasViewport());else if(!area.isEmpty()) invalidateRect(area);
    const auto surfaceDamage=tileRepeatIdentity_==currentDocument().identity()&&currentView().tileRepeat!=repeat::Mode::Off?canvasViewport():area;
    if(!surfaceDamage.isEmpty())for(auto child:children())if(child->isVisible()&&child->getProperty("moonsprite.document-pane-surface")&&child->getProperty("moonsprite.document-pane."+std::to_string(currentDocument().identity())))child->invalidateRect(surfaceDamage.createIntersection(child->bounds()));

    if(previewPanel_ && previewPanel_->isVisible()){previewPanel_->noteContentChange();previewPanel_->invalidate();}

  }

void Editor::fitCanvas() {

    if((documentPanes_.visible()||!documentPanes_.floating.empty())&&!advancedActive()){
      const auto area=canvasViewport();currentView().zoom=std::max(1,std::min(8,std::min((area.w/canvasBackingScale-24*uiScale/canvasBackingScale)/currentDocument().width(),(area.h/canvasBackingScale-24*uiScale/canvasBackingScale)/currentDocument().height())));
      const double w=std::round(currentDocument().width()*canvasScale()),h=std::round(currentDocument().height()*canvasScale());currentView().canvas={area.center().x-w/2,area.center().y-h/2,w,h};layoutCanvasScrollBars();invalidate();return;
    }

    const auto rc=uiLogical(bounds()); const auto l=workspaceLayout(rc);

    currentView().zoom=std::max(1,std::min(8,std::min(((l.workW-24)*uiScale/canvasBackingScale)/currentDocument().width(),((l.workspaceContent().h-24)*uiScale/canvasBackingScale)/currentDocument().height())));

    currentView().canvas={
      std::trunc((rc.x+l.workX+(l.workW-currentDocument().width()*canvasScale()/uiScale)/2))*uiScale,
      std::trunc((rc.y+l.top+(l.workspacePanel().h-currentDocument().height()*canvasScale()/uiScale)/2))*uiScale,
      std::round(currentDocument().width()*canvasScale()),std::round(currentDocument().height()*canvasScale())};

    layoutCanvasScrollBars();invalidate();

  }

void Editor::zoomCanvas(gfx::Point anchor,int direction) {

    const double next=runtimePreferences_.index("editing.wheelZoomMode.Select")==0?std::clamp(currentView().zoom*std::pow(2.,direction/4.),.0625,64.):nextCanvasScale(currentView().zoom,direction);

    setCanvasZoom(anchor,next);

  }

gfx::Rect Editor::statusBounds() const {const auto rc=uiLogical(clientBounds());return toDisplay(gfx::Rect(0,rc.h-Layout::statusHeight,rc.w,Layout::statusHeight));}

void Editor::setCanvasZoom(gfx::Point anchor,double next) {

    if(next==currentView().zoom) return;

    const auto before=canvasDocumentPoint(anchor);const auto origin=zoomedVirtualCanvasOrigin({currentView().canvas.x,currentView().canvas.y},{double(anchor.x),double(anchor.y)},canvasScale(),next*canvasBackingScale);

    currentView().zoom=next;currentView().canvas=gfx::RectT<double>(origin.x,origin.y,std::round(currentDocument().width()*canvasScale()),std::round(currentDocument().height()*canvasScale()));

    const auto after=canvasDocumentToDisplay(before);const auto delta=currentView().rotation.inverse({double(anchor.x-after.x),double(anchor.y-after.y)},{0,0});if(runtimePreferences_.index("editing.rotationIndicatorPosition.Select")==1){currentView().canvas.x+=anchor.x-after.x;currentView().canvas.y+=anchor.y-after.y;}else{currentView().canvas.x+=std::round(delta.x);currentView().canvas.y+=std::round(delta.y);}constrainCanvas();saveDocumentView();

    // Legacy scheduleZoomPreview reuses the content draw scheduler. Zoom is

    // view-only: repaint its viewport, scrollbar strips and percentage label.

    if(zoomFullRedraw_)invalidate();

    else{auto damage=canvasFullViewport();damage.enlarge(uiScale);invalidateRect(damage);invalidateRect(statusBounds());}

    if(currentTools().zoomTool)
      if(auto entry=dynamic_cast<PixelEntry*>(findChild("view-zoom-percent"));entry&&!entry->hasFocus()){
        entry->restoreNumericDraft();
        entry->invalidate();
      }

  }

void Editor::useZoomTool() {

    if(currentDocument().active() && !currentDocument().floating())return;

    if(selectionDragging_ || floatingDragging_ || shapeDragging_ || gradientDragging_ || gradientPending_ || fillDragging_ || eyedropperGesture_.active() || navigation_.zoomDragging_)return;

    currentDocument().commitFloatingPaste();currentTools().liquifyTool=false;currentTools().liquifyReset.position.reset();currentTools().smoothTool=false;currentTools().airbrushTool=false;currentTools().rotateTool=false;
    currentTools().textTool=false;currentTools().moveTool=false;currentTools().selectionTool=currentTools().shapeTool=currentTools().gradientTool=currentTools().fillTool=currentTools().handTool=currentTools().eraser=currentTools().eyedropperTool=false;currentTools().zoomTool=true;toolRowScroll_=0;refresh();updateNavigationCursor();

  }

void Editor::finishZoomTool() {navigation_.zoomDragging_=false;if(hasCapture())releaseMouse();updateNavigationCursor();}

void Editor::layoutPanelTabs(int only) {
    struct ReferenceLayout {Editor& e;int only;~ReferenceLayout(){
      auto affected=[&](int id){return only<0||e.docking_.groupOf(id)==e.docking_.groupOf(only);};
      if(affected(9))e.layoutReferencePanel();if(affected(8))e.layoutHistoryPanel();if(affected(10))e.layoutTabletPanel();if(affected(11))e.layoutTilesetPanel();if(affected(12))e.layoutBrushLibraryPanel();if(affected(13))e.layoutFreeTileInstancePanel();
    }} referenceLayout{*this,only};
    struct AdvancedVisibility{Editor& e;~AdvancedVisibility(){e.applyAdvancedVisibility();}} advancedVisibility{*this};

    if(panelTabs_.empty())return;
    configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));
    const auto groupIndex=only<0?-1:docking_.groupOf(only);
    for(int id=0;id<panels::columnCount;++id)if(dockingTabs_[id]&&(only<0||docking_.groupOf(id)==groupIndex)){auto caption=id==1?std::u32string(U"调色盘"):panelLanguageName(*this,id);if(id==8)caption+=U"（"+unicodeText(std::to_string(currentDocument().historyPosition())+"/"+std::to_string(currentDocument().historySize()))+U"）";if(id==13)caption+=U" · "+currentDocument().layer().name;if(dockingTabs_[id]->caption!=caption){dockingTabs_[id]->caption=std::move(caption);dockingTabs_[id]->invalidate();}}
    const auto rc=uiLogical(clientBounds());const auto geometry=columnGeometry(rc);

    for(int id=0;id<panels::columnCount;++id){if(only>=0 && docking_.groupOf(id)!=docking_.groupOf(only))continue;auto tab=dockingTabs_[id];if(!tab)continue;const int groupIndex=docking_.groupOf(id);const auto& group=docking_.groups[groupIndex];

      std::vector<int> tabs;for(int item:group.tabs)if(columnVisibility()[item])tabs.push_back(item);

      const bool visible=id!=2 && columnVisibility()[id] && (id!=3 || docking_.custom);tab->setVisible(visible && !(panelGesture_.id==id && panelGesture_.moved && !panelGesture_.edges && !columnFloating(id)));tab->setEnabled(pending_==Pending::None || columnFloating(id));if(!visible)continue;

      const auto r=geometry.panel[id];const bool single=tabs.size()==1;tab->labelOnly=single;tab->transparentLabel=columnFloating(id);tab->tab=!single;tab->active=geometry.shown[id];

      int x=r.x+(single?3:0);for(int item:tabs){if(item==id)break;x+=font_.inkBounds(dockingTabs_[item]->caption).w+9;}tab->firstTab=!tabs.empty()&&tabs.front()==id;

      const auto ink=font_.inkBounds(tab->caption);if(id!=2){tab->setTransparent(true);tab->transparentLabel=true;tab->setBounds(toDisplay({rc.x+x,rc.y+r.y+ColumnChrome::actionY(columnFloating(id)),ink.w,ColumnChrome::actionSize}));}else tab->setBounds(toDisplay(gfx::Rect(rc.x+x,rc.y+r.y+(single?(columnFloating(id)?(ColumnChrome::headerHeight-ink.h)/2-ink.y:5-ink.y):0),single?ink.w:ink.w+10,single?10:Layout::tabHeight)));

    }

    if(previewPanel_ && (only<0 || docking_.groupOf(only)==docking_.groupOf(3))){previewPanel_->managed=docking_.custom;previewPanel_->floatingChrome=columnFloating(3);previewPanel_->frameTop=docking_.custom?columnFrameTop(3):0;if(!docking_.custom)previewPanel_->constrain(toDisplay(rc));

      if(docking_.custom){auto r=geometry.panel[3];previewPanel_->setBounds(toDisplay(gfx::Rect(rc.x+r.x,rc.y+r.y,r.w,r.h)));}

      previewPanel_->setVisible(columnShown(3));if(columnShown(3))previewPanel_->invalidate();}

    for(int id=0;id<panels::columnCount;++id)if(auto close=columnClose_[id]){

      if(only>=0 && docking_.groupOf(id)!=docking_.groupOf(only))continue;

      const bool floating=columnFloating(id) || (id==3 && !docking_.custom);

      close->setVisible(false);close->setEnabled(pending_==Pending::None || floating);

      if(id!=3){const auto r=geometry.panel[id];close->setBounds(toDisplay(ColumnChrome::closeBounds({rc.x+r.x,rc.y+r.y,r.w,r.h})));}

    }

  }

int Editor::paletteActionsY(const Layout& l) const {

    return columnChrome(0).actions.y;

  }

gfx::Rect Editor::paletteContentBounds() const {
    return toDisplay(columnChrome(0).content);
  }

gfx::Rect Editor::paletteViewportBounds() const {auto r=paletteContentBounds();if(paletteScrollBar_ && paletteScrollBar_->isVisible())r.w=std::max(1,r.w-6*uiScale);if(paletteHorizontalBar_&&paletteHorizontalBar_->isVisible())r.h=std::max(1,r.h-6*uiScale);return r;}

void Editor::layoutPalette(int only) {

    const auto rc=uiLogical(clientBounds());const auto l=columnLayout(rc,0);

    if(only<0 || only==0){

    auto area=uiLogical(paletteContentBounds().offset(-bounds().origin()));

    // User correction: connected cells share a single base-pixel black edge.

    // Keep the outer cell size; adjacent bounds overlap only on that edge.

    const int cell=swatchPixels_[swatchSize_]/uiScale,step=cell-1,padding=0;

    int rows=std::max(1,(area.h-padding*2-1)/step);

    int count=int(swatches_.size())+(paletteManual_||paletteGesture_&&paletteGesture_->moving?0:1);

    int columns=std::max(1,(area.w-padding*2-1)/step);

    const auto storedSlots=paletteManual_?normalizePaletteSlots(currentDocument().palette().entries,currentDocument().palette().order(),currentDocument().palette().slots,currentDocument().palette().columns):std::vector<int>{};
    if(paletteManual_){const auto fit=fitPaletteSlotsToGrid(storedSlots,currentDocument().palette().columns,columns);columns=fit.columns;count=int(fit.slots.size());while(count>columns&&fit.slots[count-1]==EmptyPaletteSlot)--count;if(2*padding+columns*step+1>area.w)rows=std::max(1,(area.h-6-padding*2-1)/step);}

    const bool overflow=(count+columns-1)/columns>rows;

    if(overflow){area.w=std::max(1,area.w-6);columns=std::max(1,(area.w-padding*2-1)/step);}

    if(paletteManual_){const auto fitted=fitPaletteSlotsToGrid(storedSlots,currentDocument().palette().columns,columns);columns=fitted.columns;if(columns!=paletteColumns_){paletteColumns_=columns;syncPaletteButtons();}}

    if(paletteGrowth_)columns=paletteGrowth_->preview.columns;

    paletteColumns_=columns;

    if(paletteScrollBar_){auto track=PixelScrollBar::edgeBounds(paletteContentBounds(),true);track.y+=uiScale;track.h=std::max(uiScale,track.h-2*uiScale);

      paletteScrollBar_->setDockBounds(track);paletteScrollBar_->wheelStep=step*uiScale;paletteScrollBar_->setVisible(columnShown(0) && overflow);paletteScrollBar_->setEnabled(pending_==Pending::None);}

    const int contentWidth=(2*padding+columns*step+1)*uiScale;const bool horizontal=paletteManual_&&contentWidth>area.w*uiScale;

    if(paletteHorizontalBar_){auto track=PixelScrollBar::edgeBounds(paletteContentBounds(),false);if(overflow)track.w=std::max(uiScale,track.w-6*uiScale);paletteHorizontalBar_->setDockBounds(track);paletteHorizontalBar_->setVisible(columnShown(0)&&horizontal);paletteHorizontalBar_->setEnabled(pending_==Pending::None);paletteHorizontalBar_->wheelStep=step*uiScale;}

    currentView().paletteScrollX=horizontal?std::clamp(currentView().paletteScrollX,0,std::max(0,contentWidth-paletteViewportBounds().w)):0;if(paletteHorizontalBar_)paletteHorizontalBar_->configure(contentWidth,paletteViewportBounds().w,currentView().paletteScrollX);

    const int contentHeight=(2*padding+((count+columns-1)/columns)*step+1)*uiScale;

    currentView().paletteScroll=overflow?std::clamp(currentView().paletteScroll,0,std::max(0,contentHeight-paletteViewportBounds().h)):0;

    if(paletteScrollBar_)paletteScrollBar_->configure(contentHeight,paletteViewportBounds().h,currentView().paletteScroll);

    if(paletteGrowthHandle_){const auto slot=paletteGrowth_?paletteGrowth_->preview.handleSlot:swatches_.size();const auto physical=toDisplay(gfx::Rect(area.x+padding+int(slot%columns)*step,area.y+padding+int(slot/columns)*step,cell,cell)).offset(0,-currentView().paletteScroll);paletteGrowthHandle_->setBounds(physical & paletteViewportBounds());paletteGrowthHandle_->setVisible(!paletteManual_&&columnShown(0)&&!(paletteGesture_&&paletteGesture_->moving)&&physical.intersects(paletteViewportBounds()));paletteGrowthHandle_->setEnabled(pending_==Pending::None);paletteGrowthHandle_->active=paletteGrowth_.has_value();}

    restorePaletteView();
    // Scrollbar visibility and dock geometry are settled for this layout pass.
    // Keep callbacks live, but share this immutable viewport across swatches.
    const auto paletteViewport=paletteViewportBounds();
    const bool compareViewport=smoke_ && _wgetenv(L"MOONSPRITE_PALETTE_VIEWPORT_REFERENCE");

    std::optional<PaletteSlotRange> manualRange;if(paletteManual_){if(paletteBoxRange_&&paletteBoxRange_->identity==currentDocument().identity())manualRange=paletteSlotRange(columns,paletteBoxRange_->start,paletteBoxRange_->end);else for(std::size_t i=0;i<paletteButtonIds_.size();++i)if(paletteButtonIds_[i]!=EmptyPaletteSlot&&std::find(currentDocument().palette().selected.begin(),currentDocument().palette().selected.end(),paletteButtonIds_[i])!=currentDocument().palette().selected.end()){const auto x=i%columns,y=i/columns;if(!manualRange)manualRange=PaletteSlotRange{x,y,x,y};else{manualRange->left=std::min(manualRange->left,x);manualRange->right=std::max(manualRange->right,x);manualRange->top=std::min(manualRange->top,y);manualRange->bottom=std::max(manualRange->bottom,y);}}}const bool manualBox=manualRange.has_value();

    const bool shared=!swatches_.empty();

    paletteSelectionBorder_={};paletteSelectionEdges_.clear();

    for(std::size_t i=0;i<swatches_.size();++i) {

      swatches_[i]->paletteSharedSelection=shared;

      const int row=int(i)/columns;

      swatches_[i]->paletteMarkerSize=swatchSize_<2?0:swatchSize_<4?1:2;

      auto cellBounds=gfx::Rect(area.x+padding+int(i%columns)*step,area.y+padding+row*step,cell,cell);

      auto physical=toDisplay(cellBounds).offset(-currentView().paletteScrollX,-currentView().paletteScroll);swatches_[i]->paletteViewport=[this]{return paletteViewportBounds();};if(swatches_[i]->active && shared)paletteSelectionBorder_=paletteSelectionBorder_.isEmpty()?physical:(paletteSelectionBorder_|physical);

      if(swatches_[i]->active && !shared)physical=skin_.selectionMaterialBounds(physical);

      if(compareViewport && paletteViewport!=paletteViewportBounds())throw std::runtime_error("Palette viewport changed during swatch layout");
      const auto clipped=physical & paletteViewport;

      swatches_[i]->paletteMaterialRect=gfx::Rect(physical).offset(-clipped.origin());

      swatches_[i]->setBounds(clipped);

      swatches_[i]->setVisible(columnShown(0) && paletteViewport.intersects(swatches_[i]->bounds()));

    }

    if(shared&&!manualBox){
      std::vector<bool> selected;selected.reserve(swatches_.size());for(auto swatch:swatches_)selected.push_back(swatch->active);
      paletteSelectionEdges_=paletteSelectionContour(skin_,selected,columns,swatches_.front()->paletteColorBounds(),step,cell,
        smoke_ && std::getenv("MOONSPRITE_PALETTE_EDGE_REFERENCE"),1);
    }

    if(manualBox){const auto range=*manualRange;const auto origin=toDisplay(gfx::Rect(area.x+padding,area.y+padding,1,1)).origin()-gfx::Point(currentView().paletteScrollX,currentView().paletteScroll);gfx::Rect border(origin.x+int(range.left)*step*uiScale,origin.y+int(range.top)*step*uiScale,int(range.right-range.left)*step*uiScale+cell*uiScale,int(range.bottom-range.top)*step*uiScale+cell*uiScale);border.shrink(uiScale);paletteSelectionBorder_=border;paletteSelectionEdges_.clear();const auto material=skin_.selectionMaterialBounds(border);paletteSelectionEdges_.push_back({border,material,{material},0});}

    if(paletteSelectionOverlay_){const bool show=shared && columnShown(0) && !paletteSelectionBorder_.isEmpty();paletteSelectionOverlay_->setVisible(show);if(show)paletteSelectionOverlay_->setBounds(skin_.selectionMaterialBounds(paletteSelectionBorder_)&paletteViewport);paletteSelectionOverlay_->invalidate();}

    // Paint surrounding selection frames after neighboring color cells.

    // A dock resize publishes the final order through raiseDockWidgets.
    if(panelGesture_.edges<16){
      for(auto swatch:swatches_)if(swatch->active)moveChildTo(swatch,children().back());
      if(paletteSelectionOverlay_&&paletteSelectionOverlay_->isVisible())moveChildTo(paletteSelectionOverlay_,children().back());
    }

    if(paletteLock_) {

      paletteLock_->setBounds(toDisplay(gfx::Rect(rc.x+l.rightX+l.right-Layout::inset-29,rc.y+paletteActionsY(l),15,15)));

      paletteLock_->icon=paletteLocked_?"lock":"unlock";

      primaryRole_->setBounds(toDisplay(gfx::Rect(rc.x+l.rightX+Layout::inset+2*(15+uiGap),rc.y+paletteActionsY(l)+1,22,14)));

      secondaryRole_->setBounds(toDisplay(gfx::Rect(rc.x+l.rightX+Layout::inset+2*(15+uiGap)+22+uiGap,rc.y+paletteActionsY(l)+1,22,14)));

      primaryRole_->swatch=currentDocument().displayPalette().primary;secondaryRole_->swatch=currentDocument().displayPalette().secondary;

      // Palette chrome stays the same when the picker is hidden or tabbed.

      // Role color controls belong to the picker, not a fallback palette row.

      for(auto b:{paletteLock_,primaryRole_,secondaryRole_}) {b->setVisible(columnShown(0) && b==paletteLock_);b->setEnabled(pending_==Pending::None);}

    }

    if(paletteActions_) {

      const int right=rc.x+l.rightX+l.right-Layout::inset;

      paletteLibrary_->setBounds(toDisplay(gfx::Rect(right-43,rc.y+paletteActionsY(l),15,15)));

      paletteLibrary_->setVisible(columnShown(0));paletteLibrary_->setEnabled(true);

      paletteActions_->setBounds(toDisplay(gfx::Rect(right-15,rc.y+paletteActionsY(l),15,15)));

      paletteActions_->setVisible(columnShown(0));

      paletteActions_->setEnabled(pending_==Pending::None);

    }

    }

    for(int id=4;id<8;++id)if(only<0 || docking_.groupOf(id)==docking_.groupOf(only))layoutPickerColumn(id);

    if(colorPicker_ && (only<0 || only==1)) {

      auto inner=columnLayout(rc,1).pickerGradient((runtimePreferences_.flag("colorLayers.recentColorsVisible") && !recentColors_.values().empty()));inner.offset(rc.x,rc.y);inner.shrink(1);inner=toDisplay(inner);

      if(colorPicker_->bounds()!=inner)colorPicker_->setBounds(inner);

      colorPicker_->syncColors(currentDocument().displayPalette().primary,currentDocument().displayPalette().secondary);

      colorPicker_->setVisible(columnShown(1));

      colorPicker_->setEnabled(pending_==Pending::None);

      const auto actions=columnChrome(1).actions;pickerScheme_->setBounds(toDisplay(gfx::Rect(rc.x+actions.x2()-15,rc.y+actions.y,15,15)));pickerScheme_->setVisible(columnShown(1));pickerScheme_->setEnabled(pending_==Pending::None);pickerRestore_->setBounds(toDisplay(gfx::Rect(rc.x+actions.x2()-31,rc.y+actions.y,15,15)));pickerRestore_->setVisible(columnShown(1));pickerRestore_->setEnabled(pending_==Pending::None);

    }

    if(pickerPrimary_ && (only<0 || only==1)) {

      const auto box=columnLayout(rc,1).pickerGradient((runtimePreferences_.flag("colorLayers.recentColorsVisible") && !recentColors_.values().empty()));

      const int x=rc.x+box.x,y=rc.y+box.y2()+uiGap;

      const bool shown=columnShown(1);

      bool inPalette=false;for(int id:currentDocument().palette().slots) if(const auto entry=currentDocument().paletteEntry(id)) if(entry->color==currentDocument().palette().primary) inPalette=true;

      const int half=std::max(1,(box.w-2)/2);
      pickerPrimary_->setBounds(toDisplay(gfx::Rect(x,y,half,20)));
      pickerSecondary_->setBounds(toDisplay(gfx::Rect(x+half+2,y,std::max(1,box.w-half-2),20)));

      pickerPrimary_->swatch=currentDocument().displayPalette().primary;pickerSecondary_->swatch=currentDocument().displayPalette().secondary;

      pickerPrimary_->setVisible(shown);pickerSecondary_->setVisible(shown);

      for(auto b:{pickerPrimary_,pickerSecondary_,pickerAdd_})b->setEnabled(pending_==Pending::None);

      pickerAdd_->setBounds(toDisplay(gfx::Rect(x+half-15,y+(20-15)/2,15,15)));

      pickerAdd_->setVisible(columnShown(0));

      constexpr int recentSize=12;

      const int capacity=std::max(0,(box.w+uiGap)/(recentSize+uiGap));

      while(recentButtons_.size()<recentColors_.values().size()) {

        const auto index=recentButtons_.size();auto b=button(U"",[]{});b->paletteCell=true;b->recentColorSwatch=true;

        b->palettePress=[this,index](const ui::MouseMessage& mouse) {

          if(!mouse.left() && !mouse.right()) return;

          colorPicker_->finishInteraction();setSharedColor(recentColors_.values().at(index),mouse.right());refresh();

        };recentButtons_.push_back(b);

      }

      for(std::size_t i=0;i<recentButtons_.size();++i) {

        auto b=recentButtons_[i];const bool exists=runtimePreferences_.flag("colorLayers.recentColorsVisible") && i<recentColors_.values().size();

        if(exists) b->swatch=recentColors_.values()[i];

        b->setBounds(toDisplay(gfx::Rect(x+int(i)*(recentSize+uiGap),y+20+uiGap,recentSize,recentSize)));

        b->setVisible(shown && exists && int(i)<capacity);

      }

    }

  }

std::filesystem::path Editor::palettePreferencePath() const {

    const auto base=_wgetenv(L"LOCALAPPDATA");

    if(!base) throw std::runtime_error("LOCALAPPDATA unavailable");

    return std::filesystem::path(base)/L"MoonSprite"/L"Native"/L"palette-swatch-size.txt";

  }

const char* Editor::modalSizeKey(Pending action) {

    // Persistent keys must not depend on enum ordinals: new dialogs used to

    // shift existing names and read beyond the old eleven-entry array.

    switch(action){

      case Pending::None:return "none";case Pending::New:return "new";

      case Pending::Open:return "open";case Pending::OpenError:return "error";

      case Pending::Close:return "close";case Pending::CloseDocument:return "close-document";

      case Pending::Preferences:return "preferences";

      case Pending::LayerOpacity:return "layer-properties-compact-v4";case Pending::FrameDuration:return "frame-duration";

      case Pending::LoopSection:return "loop";case Pending::OnionValue:return "onion";

      case Pending::PaletteName:return "palette-name";case Pending::ColorRole:return "color-role";

      case Pending::AntiAlias:return "anti-alias";case Pending::Convolution:return "convolution";case Pending::PaletteSave:return "palette-save";case Pending::PaletteExtract:return "palette-extract";case Pending::ColorAdjustment:return "color-adjustment";

      case Pending::ReplaceColor:return "replace-color";case Pending::ImageResize:return "image-resize-compact-v3";

      case Pending::BrushFolderName:return "brush-folder-name";case Pending::StaticExport:return "static-export-compact-v2";

      case Pending::SpriteSheet:return "sprite-sheet";case Pending::GifExport:return "gif-export-compact-v2";

      case Pending::SheetImport:return "sheet-import";

    }

    return "none";

  }

void Editor::writeWorkspaceSizes(std::ostream& out) const {

    out.precision(17);out<<"moonsprite-workspace-sizes-v1\n";

    out<<"dock "<<dockWidth_<<' '<<paletteShare_<<' '<<timelineHeight_<<'\n';

    if(previewPanel_) {const auto r=previewPanel_->bounds();out<<"preview "<<r.x<<' '<<r.y<<' '<<r.w<<' '<<r.h<<'\n';}

    for(const auto& item:modalGeometry_) {const auto r=item.second;out<<"modal "<<modalSizeKey(item.first)<<' '<<r.x<<' '<<r.y<<' '<<r.w<<' '<<r.h<<'\n';}

  }

void Editor::saveWorkspaceSizes() {
    if(getProperty("moonsprite.temporary-column-active"))return;
    queueWorkspacePresetSave();

    const auto testRoot=smoke_?_wgetenv(L"MOONSPRITE_WORKSPACE_SAVE_TEST_ROOT"):nullptr;
    if(smoke_&&!testRoot)return;
    if(testRoot && _wgetenv(L"MOONSPRITE_WORKSPACE_SAVE_QUEUE_CHECK")){
      static bool checked=false;if(!checked){checked=true;
        const auto root=std::filesystem::path(testRoot)/"queue-check";int errors=0;
        auto read=[](const auto& file){std::ifstream in(file);return std::string(std::istreambuf_iterator<char>(in),{});};
        {WorkspaceWrites writes(this,[&](const std::string&){++errors;});for(int i=0;i<40;++i)writes.enqueue({root,std::to_string(i),"panels-"+std::to_string(i)});writes.poll(true);
         if(errors||read(root/"workspace-sizes.txt")!="39"||read(root/"workspace-panels.txt")!="panels-39")throw std::runtime_error("Workspace final batch mismatch");
         const auto blocker=root/"blocker.txt";{std::ofstream out(blocker);out<<"file";}writes.enqueue({blocker,"failure","failure"});writes.poll(true);if(errors!=1)throw std::runtime_error("Workspace write error missing");
         writes.enqueue({root,"recovered","recovered-panels"});writes.poll(true);if(read(root/"workspace-panels.txt")!="recovered-panels")throw std::runtime_error("Workspace recovery failed");}
        {WorkspaceWrites closing(this,{});closing.enqueue({root,"closed","closed-panels"});}
        if(read(root/"workspace-sizes.txt")!="closed"||read(root/"workspace-panels.txt")!="closed-panels")throw std::runtime_error("Workspace close flush failed");
      }
    }
    struct SaveProfile {
      std::filesystem::path path;std::uint64_t calls=0;double total=0,maximum=0;
      SaveProfile(){if(const auto value=_wgetenv(L"MOONSPRITE_INTERACTION_PROFILE")){path=value;path+=L".workspace-save.tsv";}}
      ~SaveProfile(){if(path.empty())return;try{std::ofstream out(path);out<<"calls\ttotal_ms\tmax_ms\n"<<calls<<'\t'<<total<<'\t'<<maximum<<'\n';}catch(...){}}
    };
    static SaveProfile profile;
    struct Scope {bool enabled=!profile.path.empty();std::chrono::steady_clock::time_point start;Scope(){if(enabled)start=std::chrono::steady_clock::now();}~Scope(){if(enabled){const auto ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();++profile.calls;profile.total+=ms;profile.maximum=std::max(profile.maximum,ms);}}} scope;
    try {

      const auto root=testRoot?std::filesystem::path(testRoot):palettePreferencePath().parent_path();
      std::ostringstream sizes,panels;writeWorkspaceSizes(sizes);docking_.write(panels);
      panels<<palettePanelOpen_<<' '<<colorPickerOpen_<<' '<<layersPanelOpen_<<' '<<previewPanelOpen_<<'\n';panels<<"picker-columns-v1";for(int id=4;id<8;++id)panels<<' '<<pickerOpen_[id];panels<<'\n';
      WorkspaceWrite value{root,sizes.str(),panels.str()};
      static const bool synchronous=std::getenv("MOONSPRITE_WORKSPACE_SAVE_SYNC_REFERENCE")!=nullptr;
      if(synchronous)writeWorkspaceBatch(value);
      else{auto writes=std::dynamic_pointer_cast<WorkspaceWrites>(getProperty("moonsprite.workspace-writes"));if(!writes){writes=std::make_shared<WorkspaceWrites>(this,[this](const std::string& message){status_=U"栏目尺寸保存失败："+unicodeText(message);invalidateRect(statusBounds());});setProperty(writes);}writes->enqueue(std::move(value));}

    }catch(const std::exception& e){status_=U"栏目尺寸保存失败："+unicodeText(e.what());}

  }

void Editor::onResize(ui::ResizeEvent& ev) {
    InteractionScope resizeScope(14,"window-layout");
    separatePanelGroups(docking_);
    pickerOpen_.fill(false);

    restoreAdvancedVisibility();
    const auto oldView=canvasViewport();const auto oldCanvas=currentView().canvas.origin();const auto pinnedOrigin=currentView().rotation.forward({currentView().canvas.x,currentView().canvas.y},canvasRotationPivot());const bool positioned=!currentView().canvas.isEmpty();const auto previousWindow=floatingArea(uiLogical(bounds()));

    setBoundsQuietly(ev.bounds());const auto rc=uiLogical(bounds());

    const auto nextWindow=floatingArea(rc);const bool viewportChanged=previousWindow.w>0 && previousWindow.h>0 && !(previousWindow==nextWindow);

    if(viewportChanged && !advancedActive())docking_.resizeFloating(previousWindow,nextWindow);

    auto motion=std::dynamic_pointer_cast<WorkspaceMotion>(getProperty(WorkspaceMotion::key));
    if(motion||ui_motion::duration(ui_motion::Channel::Panel)){
      if(!motion){motion=std::make_shared<WorkspaceMotion>();setProperty(motion);}
      motion->readingRaw=true;
      auto base=Layout(rc,layersPanelOpen_,dockWidth_,paletteShare_,timelineHeight_,toolRailSide_,int(toolRail_.size()));
      auto workspace=workspaceLayout(rc);auto geometry=columnGeometry(rc);
      motion->readingRaw=false;
      const bool snap=motion->immediate||!motion->initialized||viewportChanged||motion->area.size()!=rc.size()||advancedActive()||sizeDrag_!=SizeDrag::None||panelGesture_.id>=0||documentPaneResize_||projectTabDragging_||getProperty("moonsprite.pane-header-drag")||!ui_motion::duration(ui_motion::Channel::Panel);
      const auto now=motion->advance?motion->frameTime:ui_motion::Clock::now();auto state=ui_motion::WidgetState::get(*this);
      auto interpolate=[&](const std::string& key,int target,int published){auto [it,inserted]=state->values.try_emplace("workspace:"+key,target);if(snap){it->second.reset(target);return target;}it->second.retarget(target,ui_motion::duration(ui_motion::Channel::Panel),ui_motion::Ease::Panel,now);return inserted?target:motion->advance?int(std::round(it->second.sample(now))):published;};
      const auto baseFields=motionFields(base),workFields=motionFields(workspace);
      for(std::size_t i=0;i<baseFields.size();++i){motion->base[i]=interpolate("base/"+std::to_string(i),*baseFields[i],motion->base[i]);motion->workspace[i]=interpolate("work/"+std::to_string(i),*workFields[i],motion->workspace[i]);}
      auto rectangle=[&](const std::string& key,panels::Rect target,panels::Rect published,bool newContent=false){
        auto component=[&](const char* name,int target,int published){const auto slot=key+name;if(newContent)state->values.erase("workspace:"+slot);return interpolate(slot,target,published);};
        return panels::Rect{component("/x",target.x,published.x),component("/y",target.y,published.y),component("/w",target.w,published.w),component("/h",target.h,published.h)};
      };
      for(int id=0;id<panels::columnCount;++id){
        std::string topology=docking_.custom?"custom":"default";const auto group=docking_.groupOf(id);if(group>=0){topology+="/"+std::to_string(int(docking_.groups[group].dock));for(int tab:docking_.groups[group].tabs)topology+="/"+std::to_string(tab);}
        geometry.panel[id]=rectangle("panel/"+std::to_string(id),geometry.panel[id],motion->geometry.panel[id],topology!=motion->topology[id]||!motion->geometry.shown[id]||!geometry.shown[id]);motion->topology[id]=std::move(topology);
      }
      geometry.canvas=rectangle("canvas",geometry.canvas,motion->geometry.canvas);motion->geometry=geometry;motion->area=rc;motion->initialized=true;
      // Embedded modal owns policyUpdate; use the independent layout callback.
      const auto weak=std::weak_ptr<WorkspaceMotion>(motion);
      state->layout=[this,weak]{if(auto value=weak.lock()){value->advance=true;value->frameTime=ui_motion::Clock::now();setBounds(bounds());value->advance=false;}};if(state->pending(now))state->timer.start();
      layoutDocumentPanes();
      if(!ui_motion::duration(ui_motion::Channel::Panel)){
        state->layout={};for(auto it=state->values.begin();it!=state->values.end();)if(it->first.compare(0,10,"workspace:")==0)it=state->values.erase(it);else ++it;
        if(!state->pending(now))state->timer.stop();removeProperty(WorkspaceMotion::key);
      }
    }
    const auto l=workspaceLayout(rc);

    if(positioned){const auto nextView=canvasViewport();const auto delta=nextView.center()-oldView.center();
      if(viewportChanged){
        currentView().canvas.offset(motion?delta-(currentView().canvas.origin()-oldCanvas):delta);
        if(navigation_.pan_.active){navigation_.pan_.origin.x+=delta.x;navigation_.pan_.origin.y+=delta.y;}
      }else{
        const auto restored=runtimePreferences_.index("editing.rotationIndicatorPosition.Select")==1?view::Point{oldCanvas.x,oldCanvas.y}:currentView().rotation.inverse(pinnedOrigin,canvasRotationPivot());
        currentView().canvas.x=restored.x;currentView().canvas.y=restored.y;
      }
    }

    const int actionSize=UiSpacing::iconSize;
    const int actionGroupWidth=4*actionSize-3;

    const int actionWidth=actionGroupWidth+uiGap+42;

    layoutTopMenu(uiPhysical(gfx::Rect(rc.x+uiGap,rc.y,rc.w-2*uiGap-actionWidth+1,Layout::menuHeight)));

    // Aseprite setBounds emits ResizeEvent and invalidates even an unchanged
    // rectangle. These leaf actions need resizing only when their target moves.
    for(int i=0;i<5;++i)if(topActions_[i]){topActions_[i]->compactToolControl=i==4;topActions_[i]->columnHeaderAction=i<4;topActions_[i]->iconGroupCount=i<4?4:0;const auto target=uiPhysical(gfx::Rect(rc.x+rc.w-uiGap-actionWidth+(i<4?i*(actionSize-1):actionGroupWidth+uiGap),rc.y+(Layout::menuHeight-actionSize)/2,i==4?42:actionSize,actionSize));if(topActions_[i]->bounds()!=target)topActions_[i]->setBounds(target);}

    layoutToolOptions();

    layoutToolRail();

    layoutPanelTabs();

    layoutDocumentTab();

    layoutPalette();layoutLayers();panelScrollDrag_.resized();

    if(currentView().canvas.isEmpty()) fitCanvas();

    layoutCanvasScrollBars();layoutModal();raiseDockWidgets();applyHomeVisibility();
    // layoutModal places preferences; applyHomeVisibility restores them after
    // any home hiding. A third pass has no intervening layout input changes.
    if(smoke_ && _wgetenv(L"MOONSPRITE_RESIZE_PREFERENCES_REFERENCE") && pending_==Pending::Preferences)layoutPreferences(modalBounds(uiLogical(clientBounds())));

    applyAdvancedVisibility();
    if(viewportChanged && !advancedActive() && !smoke_ && previewPanel_)floatingViewportSaveTimer_.start();

  }

const char32_t* Editor::pickerColumnName(int id){switch(id){case 4:return U"月环";case 5:return U"色相／饱和度平面";case 6:return U"色轮";case 7:return U"切线空间法线球";default:return U"饱和度／明度";}}
ColorPickerScheme Editor::pickerColumnScheme(int id){switch(id){case 4:return ColorPickerScheme::MoonRing;case 5:return ColorPickerScheme::HsSquare;case 6:return ColorPickerScheme::Wheel;case 7:return ColorPickerScheme::NormalMap;default:return ColorPickerScheme::SvSquare;}}
void Editor::togglePickerColumn(int id){
  if(id!=1){colorPicker_->setScheme(pickerColumnScheme(id));colorPickerOpen_=true;pickerOpen_.fill(false);refresh();saveWorkspaceSizes();return;}
  auto& p=pickerColumns_[id];p.picker->finishInteraction();bool& visible=colorPickerOpen_;visible=!visible;
  if(visible){initializeDocking();docking_.custom=true;docking_.select(id);}refresh();saveWorkspaceSizes();
}
void Editor::setupDefaultPickerGroup(){
  initializeDocking();docking_.custom=true;docking_.leftWidth=std::max(docking_.leftWidth,220);
  separatePanelGroups(docking_);
  pickerOpen_[4]=pickerOpen_[5]=pickerOpen_[6]=pickerOpen_[7]=false;colorPickerOpen_=true;
}
void Editor::createExtraPickerColumns(){
  for(int id=4;id<8;++id){auto& p=pickerColumns_[id];
    auto picker=new DialogBackground<NativeColorPicker>(font_,skin_,assets_/"color-picker");configureDialogBackground(picker);p.picker=picker;addChild(picker);picker->setVisible(false);picker->setScheme(pickerColumnScheme(id));picker->setMoonField(colorPicker_->moonField());picker->setQuantization(colorPicker_->quantization());
    picker->changed=[this](Pixel color,bool secondary){colorPicker_->changed(color,secondary);};
    picker->interactionBegin=[this]{if(!gradientPending_)cancelStroke();paletteFocused_=false;};
    picker->pointerSamplingCompleted=[this](const ui::MouseMessage& mouse){completePanelColorSampling(mouse);};
    p.restore=button(U"",[this,id]{restorePickerSquare(id);});p.restore->iconSkin=&toolIcons_;p.restore->icon="paletteCenter";
    p.settings=button(U"",[this,id]{auto& p=pickerColumns_[id];p.picker->finishInteraction();auto at=p.settings->bounds();configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));showColorPickerSchemeMenu(*this,font_,skin_,toolIcons_,p.picker->scheme(),{at.x,at.y2()},display(),{},p.picker->moonField(),[this,id](PickerMoonField f){pickerColumns_[id].picker->setMoonField(f);if(!smoke_&&pickerMoonFieldReadable_)try{saveColorPickerMoonField(palettePreferencePath().parent_path()/"color-picker-moon-field-v1.txt",f);}catch(const std::exception& e){status_=unicodeText(e.what());}refresh();},p.picker->quantization(),[this,id](PickerQuantization q){for(auto& column:pickerColumns_)if(column.picker)column.picker->setQuantization(q);if(!smoke_&&pickerQuantizationReadable_)try{saveColorPickerQuantization(palettePreferencePath().parent_path()/"color-picker-quantization-v1.txt",q);}catch(const std::exception& e){status_=unicodeText(e.what());}refresh();},false);requestFocus();});p.settings->iconSkin=&toolIcons_;p.settings->icon="moreLines";
    p.primary=button(U"",[this,id]{showRoleColorEditor(false,pickerColumns_[id].primary);});p.primary->colorRole=true;
    p.secondary=button(U"",[this,id]{showRoleColorEditor(true,pickerColumns_[id].secondary);});p.secondary->colorRole=true;
    bindGlobalColorDrag(*p.primary,[this](Pixel c){setSharedColor(c,false);refresh();});
    bindGlobalColorDrag(*p.secondary,[this](Pixel c){setSharedColor(c,true);refresh();});
    p.add=button(U"",[this]{try{currentDocument().addPaletteColor(currentDocument().palette().primary,paletteLocked_);}catch(const std::length_error&){status_=U"颜色编号超出当前支持范围";}refresh();});p.add->iconSkin=&toolIcons_;p.add->icon="plus";
    columnClose_[id]=button(U"",[this,id]{togglePickerColumn(id);});columnClose_[id]->iconSkin=&toolIcons_;columnClose_[id]->icon="close";columnClose_[id]->skinStyle="icon_button";columnClose_[id]->setVisible(false);
  }
}
void Editor::layoutPickerColumn(int id){
  auto& p=pickerColumns_[id];if(!p.picker)return;const auto rc=uiLogical(clientBounds());const auto box=columnLayout(rc,id).pickerGradient(runtimePreferences_.flag("colorLayers.recentColorsVisible")&&!recentColors_.values().empty());auto inner=box;inner.offset(rc.x,rc.y);inner.shrink(1);if(p.picker->bounds()!=toDisplay(inner))p.picker->setBounds(toDisplay(inner));p.picker->syncColors(currentDocument().displayPalette().primary,currentDocument().displayPalette().secondary);
  const bool shown=columnShown(id);p.picker->setVisible(shown);p.picker->setEnabled(pending_==Pending::None);const auto actions=columnChrome(id).actions;
  p.settings->setBounds(toDisplay({rc.x+actions.x2()-15,rc.y+actions.y,15,15}));p.restore->setBounds(toDisplay({rc.x+actions.x2()-31,rc.y+actions.y,15,15}));
  const int x=rc.x+box.x,y=rc.y+box.y2()+uiGap;bool inPalette=false;for(int slot:currentDocument().palette().slots)if(auto entry=currentDocument().paletteEntry(slot))inPalette|=entry->color==currentDocument().palette().primary;
  const int half=std::max(1,(box.w-2)/2);p.primary->setBounds(toDisplay({x,y,half,20}));p.secondary->setBounds(toDisplay({x+half+2,y,std::max(1,box.w-half-2),20}));p.add->setBounds(toDisplay({x+half-15,y+2,15,15}));p.primary->swatch=currentDocument().displayPalette().primary;p.secondary->swatch=currentDocument().displayPalette().secondary;
  for(auto b:{p.settings,p.restore,p.primary,p.secondary,p.add}){b->setVisible(shown);b->setEnabled(pending_==Pending::None);}p.add->setVisible(false);
  while(p.recent.size()<recentColors_.values().size()){auto index=p.recent.size();auto b=button(U"",[]{});b->paletteCell=true;b->recentColorSwatch=true;b->palettePress=[this,id,index](const ui::MouseMessage& m){if(!m.left()&&!m.right())return;pickerColumns_[id].picker->finishInteraction();setSharedColor(recentColors_.values().at(index),m.right());refresh();};p.recent.push_back(b);}
  for(std::size_t i=0;i<p.recent.size();++i){auto b=p.recent[i];bool exists=runtimePreferences_.flag("colorLayers.recentColorsVisible")&&i<recentColors_.values().size();if(exists)b->swatch=recentColors_.values()[i];b->setBounds(toDisplay({x+int(i)*14,y+22,12,12}));b->setVisible(shown&&exists&&int(i)<(box.w+2)/14);b->setEnabled(pending_==Pending::None);}
}


void Editor::compositeControl(ui::Widget& widget,ui::PaintEvent& ev,const std::function<void()>& paint){
      InteractionScope compositionProfile(15,"control-composition");
      if(ev.graphics()->getClipBounds().isEmpty())return;
      // The shared host clip has already cut the modal and floating columns.
      // Replaying those occlusion rules here rebuilds the whole form once per
      // background button; the property form needs only each control's pixels.
      // Timeline hit widgets have no own pixels. They must still request the
      // cached parent composition when a live property changes their row.
      const auto timelineCell=dynamic_cast<TimelineButton*>(&widget);
      if(pending_==Pending::LayerOpacity&&!timelineCell){
        if(!widget.isTransparent()&&modalControl(&widget)){
          auto& target=*ev.graphics();ui::Graphics background(target.display(),base::AddRef(target.getInternalSurface()),bounds().x,bounds().y);
          background.saveClip();background.clipRect(target.getClipBounds().offset(widget.bounds().origin()-bounds().origin()));paintDialog(background);background.restoreClip();
        }
        paint();return;
      }
      const bool parentPaintedCell=timelineCell&&timelineCell->timelineParentPainted&&
        !(freeTileInstancesPanel_&&freeTileInstancesPanel_->owns(&widget));
      const int id=parentPaintedCell?2:widgetColumn(&widget);
      std::string paneOwner;
      for(const auto& session:projects_)if(widget.getProperty("moonsprite.document-controls."+std::to_string(session->value->identity())))paneOwner=std::to_string(session->value->identity());
      if(&widget==canvasHorizontal_||&widget==canvasVertical_)paneOwner=std::to_string(currentDocument().identity());
      const bool pinnedOwner=std::any_of(documentPanes_.floating.begin(),documentPanes_.floating.end(),[&](const auto& pane){return pane.document==paneOwner&&pane.pinned;});

      auto& g=*ev.graphics();g.saveClip();
      // A bare tab hit target has no background of its own. Repaint its exact
      // underlying tab material through the title painter on every local damage.
      if(auto close=dynamic_cast<PixelButton*>(&widget);close&&close->bareTabIcon){
        auto clip=g.getClipBounds();clip.offset(widget.bounds().origin()-bounds().origin());
        ui::Graphics title(g.display(),base::AddRef(g.getInternalSurface()),bounds().x,bounds().y);
        title.saveClip();title.clipRect(clip);{UiPaintScale scale(title);paintDocumentTab(title);}title.restoreClip();
        paint();g.restoreClip();return;
      }


      // Sibling columns share a native Window. Apply Window-style occlusion

      // to independent child repaints as well as the column background.

      gfx::Region visible(widget.clientBounds());const auto geometry=columnGeometry(uiLogical(clientBounds()));
      if(docking_.custom&&!columnFloating(2)&&
         (parentPaintedCell||&widget==timelineHorizontal_||&widget==timelineVertical_)){
        // A fractionally scrolled hit widget can extend past the column.
        // Its parent background must not repaint a neighboring docked panel.
        const auto frame=geometry.panel[2];
        visible&=gfx::Region(widget.toClient(toDisplay({frame.x,frame.y,frame.w,frame.h})));
      }

      for(int other=0;other<panels::columnCount;++other){if(homeOpen_ || pinnedOwner || !geometry.shown[other] || !columnFloating(other))continue;if(ui_motion::enteringColumn(*this,other))continue;

        if(id>=0 && docking_.groupOf(other)==docking_.groupOf(id))continue;

        if(id>=0 && columnFloating(id) && (groupFocus(other)<groupFocus(id) || (groupFocus(other)==groupFocus(id) && docking_.groupOf(other)<docking_.groupOf(id))))continue;

        if(modalControl(&widget))continue;

        const auto r=geometry.panel[other];visible-=gfx::Region(widget.toClient(toDisplay(gfx::Rect(r.x,r.y,r.w,r.h))));

      }

      if(!homeOpen_&&!modalControl(&widget)){
        const auto& owner=paneOwner;
        int ownRank=-1,rank=0;for(bool pinned:{false,true})for(const auto& f:documentPanes_.floating)if(f.pinned==pinned){if(f.document==owner)ownRank=rank;++rank;}
        rank=0;for(bool pinned:{false,true})for(const auto& f:documentPanes_.floating)if(f.pinned==pinned){
          const int currentRank=rank++;if(f.document==owner||currentRank<ownRank)continue;
          if(id>=0&&columnFloating(id)&&!pinned)continue;
          const auto& r=f.initial;visible-=gfx::Region(widget.toClient(gfx::Rect(int(r.left),int(r.top),int(r.width),int(r.height))));
        }
      }
      g.clipRegion(visible);
      if(g.getClipBounds().isEmpty()){g.restoreClip();return;}

      auto paintControl=[&]{
        // A single panel title is ink over its shared header material. Restore
        // that material before the label's independent repaint, never a patch
        // of generic panel/background color behind the caption.
        if(id>=0&&&widget==dockingTabs_[id])if(auto label=dynamic_cast<PixelButton*>(&widget);label&&label->labelOnly&&label->transparentLabel){
          ui::Graphics header(g.display(),base::AddRef(g.getInternalSurface()),bounds().x,bounds().y);
          header.saveClip();header.clipRect(g.getClipBounds().offset(widget.bounds().origin()-bounds().origin()));
          {UiPaintScale scale(header);ColumnChrome::paint(skin_,header,uiLogical(toDisplay(columnFrame(id)).offset(-bounds().origin())),columnFloating(id));}
          header.restoreClip();paint();return;
        }
        // A modal child repaint must first restore the actual dialog material.
        // Otherwise its alpha corners blend against stale pixels from an older state.
        if(pending_!=Pending::None&&!widget.isTransparent()&&modalControl(&widget)&&&widget!=modalSurface_){
          auto clip=g.getClipBounds();clip.offset(widget.bounds().origin()-bounds().origin());
          ui::Graphics background(g.display(),base::AddRef(g.getInternalSurface()),bounds().x,bounds().y);
          background.saveClip();background.clipRect(clip);paintDialog(background);background.restoreClip();
        }

        if((&widget==canvasHorizontal_ || &widget==canvasVertical_ || dynamic_cast<QuickCommandBar*>(&widget)) && pending_==Pending::None){

          auto clip=visible;clip&=gfx::Region(g.getClipBounds());clip.offset(widget.bounds().origin()-bounds().origin());

          ui::Graphics background(g.display(),base::AddRef(g.getInternalSurface()),bounds().x,bounds().y);

          background.saveClip();background.clipRegion(clip);
          // Resolve the document host before restoring translucent control
          // corners. The active canvas can belong to a different pane, and
          // its workspace backdrop must never cover a floating host.
          if(!paneOwner.empty()){
            background.fillRect(skin_["background"],clip.bounds());
            paintDocumentPanes(background);
          }else{paintCanvasBackdrop(background);paintCanvas(background);}
          background.restoreClip();

          paint();return;

        }

        if(parentPaintedCell&&!widget.isTransparent()){

          auto clip=visible;clip&=gfx::Region(g.getClipBounds());clip.offset(widget.bounds().origin()-bounds().origin());

          ui::Graphics background(g.display(),base::AddRef(g.getInternalSurface()),bounds().x,bounds().y);

          background.saveClip();background.clipRegion(clip);

          const auto ll=columnLayout(uiLogical(clientBounds()),2);

          const auto area=timelineScrollPaintBounds(ll);

          paintTimelineCached(background,ll,area);background.restoreClip();return;

        }

        if(auto bar=dynamic_cast<PixelScrollBar*>(&widget);bar && bar->translucent()){

          auto clip=visible;clip&=gfx::Region(g.getClipBounds());

          if(pending_!=Pending::None && !modalControl(&widget))clip-=gfx::Region(widget.toClient(dialogDisplayBounds()));

          clip.offset(widget.bounds().origin()-bounds().origin());

          ui::Graphics background(g.display(),base::AddRef(g.getInternalSurface()),bounds().x,bounds().y);

          background.saveClip();background.clipRegion(clip);

          const auto ll=columnLayout(uiLogical(clientBounds()),2);

          const auto area=timelineScrollPaintBounds(ll);

          if(id==2 && pending_==Pending::None && !columnFloating(2) && area.contains(background.getClipBounds()))paintTimelineCached(background,ll,area);

          else{paintChrome(background,true);paintTimelineGrid(background);}

          background.restoreClip();

        }

        paint();

      };

      if(pending_==Pending::None || modalControl(&widget) || ui_motion::EmbeddedEntranceLayer::active(*this)){paintControl();g.restoreClip();return;}

      const auto modal=dialogDisplayBounds();

      gfx::Region outside(widget.clientBounds());outside-=gfx::Region(widget.toClient(modal));

      g.saveClip();g.clipRegion(outside);paintControl();g.restoreClip();

      // HostPaintClip and the opaque modalSurface own this region. A background
      // control must never recursively repaint the modal or its sibling controls.
      // Doing so repeats layout/composition for each dirty button and can erase
      // already-painted fields during the same partial redraw.
      g.restoreClip();

}

TimelineButton* Editor::timelineButton(std::u32string label,std::function<void()> action){
  auto control=new DialogBackground<TimelineButton>(font_,skin_,std::move(label),std::move(action));
  configureDialogBackground(control);addChild(control);return control;
}
void Editor::layoutFloatingColumnActions(){
  auto place=[](ui::Widget* widget,gfx::Rect rect){if(widget->bounds()!=rect)widget->setBounds(rect);};
  if(pickerAdd_){pickerAdd_->iconGroupCount=0;pickerAdd_->setVisible(columnShown(0));pickerAdd_->setEnabled(pending_==Pending::None);}
  for(int id=0;id<panels::columnCount;++id){
    std::vector<PixelButton*> actions;
    if(id==0)actions={pickerAdd_,paletteLibrary_,paletteLock_,paletteActions_};
    else if(panels::isPicker(id)){const auto& p=pickerColumns_[id];actions={p.restore,p.settings};}
    else if((id==13&&freeTileInstancesSeparate_)||(id==2&&integratedFreeTileInstances()))actions={freeTileInstanceSettings_};
    else if(id==8)actions={historySettings_};
    else if(id==9&&referencePanel_)actions=referencePanel_->headerActions();
    else if(id==10)actions={};
    else if(id==11){if(tilesetPanel_)actions.push_back(tilesetPanel_->paintAction());if(tilesetAdd_&&tilesetAdd_->isVisible())actions.push_back(tilesetAdd_);actions.push_back(tilesetDelete_);}else if(id==12)actions.assign(brushLibraryActions_.begin(),brushLibraryActions_.end());
    else if(id==2){for(std::size_t i=0;i<timelineInactive_.size()&&i<8;++i){auto b=timelineInactive_[i];if(b && b->isVisible())actions.push_back(b);}for(auto b:layerQuickButtons_)if(b && b->isVisible())actions.push_back(b);if(layerQuickSettings_)actions.push_back(layerQuickSettings_);if(layerProperties_ && layerProperties_->isVisible())actions.push_back(layerProperties_);}
    const bool floating=columnFloating(id);const bool headerActions=id!=2;const auto& titleMaterial=*skin_.assets.patches.at(floating?"column_frame":"column_embedded").bitmap;const auto titlePixel=titleMaterial.pixels[std::min(2,titleMaterial.height/2)*titleMaterial.width+titleMaterial.width/2];const auto titleColor=gfx::rgba(titlePixel&255,(titlePixel>>8)&255,(titlePixel>>16)&255,titlePixel>>24);auto frame=columnFrame(id);int right=frame.x2()-3;
    if(floating&&!columnClose_[id]){
      columnClose_[id]=button(U"",[this,id]{cancelStroke();if(id==13){freeTileInstancesOpen_=false;refresh();}else if(id==12)menuCommands_.invoke("toggleBrushLibraryPanel");else if(id==11)menuCommands_.invoke("toggleTilesetPanel");else if(id==10)menuCommands_.invoke("panelTabletAssist");else if(id==9)menuCommands_.invoke("panelReference");else if(id==8)menuCommands_.invoke("panelHistory");else if(panels::isPicker(id))togglePickerColumn(id);else {const char* commands[]{"togglePalettePanel","toggleColorPanel","toggleLayersPanel","togglePreviewPanel"};menuCommands_.invoke(commands[id]);}saveWorkspaceSizes();});
      columnClose_[id]->iconSkin=&toolIcons_;columnClose_[id]->icon="close";columnClose_[id]->skinStyle="icon_button";
    }
    if(floating&&columnClose_[id]){
      auto close=columnClose_[id];close->columnHeaderAction=true;close->setBgColor(titleColor);
      auto rect=uiDisplayRect(ColumnChrome::closeBounds({0,0,frame.w,frame.h}),toDisplay(frame).origin());
      if(id==2)rect.offset(0,2*uiScale);
      place(close,rect);
      right=uiLocalPoint(close->bounds().origin(),bounds().origin()).x-UiSpacing::related;
    }

    for(auto it=actions.rbegin();it!=actions.rend();++it){auto b=*it;if(!b)continue;b->columnHeaderAction=headerActions;b->setBgColor(titleColor);if(headerActions){right-=15;place(b,toDisplay({right,frame.y+ColumnChrome::actionY(floating),15,15}));right+=1;}}
    if(headerActions){
      auto directBackground=[this,id](PixelButton* control){
        if(!control||control->hasProperty(ControlUnderlay::key))return;
        control->setProperty(std::make_shared<ControlUnderlay>([this,id,control](ui::Graphics& target){
          static const bool reference=std::getenv("MOONSPRITE_HEADER_REPLAY_REFERENCE")!=nullptr;
          if(reference||homeOpen_||pending_!=Pending::None||!columnShown(id))return false;
          const auto frame=columnFrame(id);
          const auto header=toDisplay({frame.x,frame.y,frame.w,ColumnChrome::headerHeight});
          if(!header.contains(control->bounds()))return false;
          ui::Graphics background(target.display(),base::AddRef(target.getInternalSurface()),bounds().x,bounds().y);
          background.saveClip();
          background.clipRect(target.getClipBounds().offset(control->bounds().origin()-bounds().origin()));
          paintPanelBackdrops(background,true);
          background.restoreClip();
          return true;
        }));
      };
      for(auto* control:actions)directBackground(control);
      directBackground(dockingTabs_[id]);directBackground(columnClose_[id]);
    }
    if(headerActions && dockingTabs_[id]){auto tab=dockingTabs_[id];auto r=tab->bounds();int edge=toDisplay({right,frame.y,1,1}).x;if(id==3&&previewPanel_)for(auto child:previewPanel_->children())if(auto button=dynamic_cast<PixelButton*>(child);button&&button->isVisible())edge=std::min(edge,button->bounds().x);r.w=std::min(r.w,std::max(0,edge-r.x));place(tab,r);}
    if(columnClose_[id])columnClose_[id]->setVisible((id==3||floating)&&columnShown(id));
  }
}

}

namespace moon::editor {
namespace {
constexpr const char* temporaryColumnKey="moonsprite.temporary-column";
struct ColumnPopupFilter final:ui::Widget {
 std::function<bool(ui::Message*)> process;
 bool enabled=false;
 void listen(bool value){if(enabled==value)return;enabled=value;for(auto type:{ui::kMouseDownMessage,ui::kKeyDownMessage,ui::kFocusLeaveMessage}){if(value)ui::Manager::getDefault()->addMessageFilter(type,this);else ui::Manager::getDefault()->removeMessageFilter(type,this);}}
 ~ColumnPopupFilter(){listen(false);}
 bool onProcessMessage(ui::Message* message)override{return process?process(message):false;}
};
struct TemporaryColumn final:ui::Property {
 int id=-1;panels::Model original;bool visible=false;gfx::Rect preview;std::string workspace;
 popup_sizes::Values sizes{};bool sizesReadable=true;ColumnPopupFilter filter;
 TemporaryColumn():ui::Property(temporaryColumnKey){}
};

auto temporaryColumn(const Editor& e){return std::dynamic_pointer_cast<TemporaryColumn>(e.getProperty(temporaryColumnKey));}
}
bool& popupVisibility(Editor& e,int id){switch(id){case 0:return e.palettePanelOpen_;case 1:return e.colorPickerOpen_;case 2:return e.layersPanelOpen_;case 3:return e.previewPanelOpen_;case 11:return e.tilesetPanelOpen_;default:return e.brushLibraryPanelOpen_;}}
bool processTemporaryColumn(Editor& e,ui::Message* message){const auto popup=temporaryColumn(e);return popup&&popup->id>=0&&popup->filter.process?popup->filter.process(message):false;}
std::optional<std::string> temporaryColumnWorkspace(const Editor& e){const auto popup=temporaryColumn(e);if(popup&&popup->id>=0)return popup->workspace;return {};}
void closeTemporaryColumn(Editor& e){
 const auto popup=temporaryColumn(e);if(!popup||popup->id<0)return;
 const auto id=popup->id;const auto r=e.columnGeometry(uiLogical(e.bounds())).panel[id];popup->sizes[id]={double(r.w),double(r.h)};
 if((!e.smoke_||!e.recentSettingsOverride_.empty())&&popup->sizesReadable)try{std::ostringstream text;popup_sizes::write(text,popup->sizes);const auto bytes=text.str();writeExportBytesAtomic((e.recentSettingsOverride_.empty()?e.palettePreferencePath().parent_path():e.recentSettingsOverride_)/"popup-panel-sizes.txt",{bytes.begin(),bytes.end()});}catch(const std::exception& error){e.status_=U"弹窗栏目尺寸保存失败："+unicodeText(error.what());}
 popup->filter.listen(false);popup->id=-1;e.removeProperty("moonsprite.temporary-column-active");
 if(e.panelGesture_.id>=0)e.finishPanelGesture(true);
 e.docking_=popup->original;popupVisibility(e,id)=popup->visible;if(e.previewPanel_)e.previewPanel_->setBounds(popup->preview);e.refresh();e.requestFocus();
}
bool toggleTemporaryColumn(Editor& e,int id){
 if(e.homeOpen_||!e.documentOpen_||e.pending_!=Editor::Pending::None)return true;
 auto popup=temporaryColumn(e);
 // A floating target is ignored before changing the existing popup, as legacy.
 const auto& stored=popup&&popup->id>=0?popup->original:e.docking_;
 if((stored.custom||id==3)&&stored.groups[stored.groupOf(id)].dock==panels::Dock::Floating)return true;
 const bool same=popup&&popup->id==id;closeTemporaryColumn(e);if(same)return true;
 if(!popup){popup=std::make_shared<TemporaryColumn>();e.setProperty(popup);if(!e.smoke_||!e.recentSettingsOverride_.empty())try{const auto file=(e.recentSettingsOverride_.empty()?e.palettePreferencePath().parent_path():e.recentSettingsOverride_)/"popup-panel-sizes.txt";if(std::filesystem::exists(file)){std::ifstream input(file);popup->sizes=popup_sizes::read(input);}}catch(const std::exception& error){popup->sizesReadable=false;e.status_=U"弹窗栏目尺寸读取失败，保留原文件："+unicodeText(error.what());}}
 popup->original=e.docking_;popup->visible=popupVisibility(e,id);popup->preview=e.previewPanel_?e.previewPanel_->bounds():gfx::Rect{};popup->workspace=e.captureWorkspacePreset();
 e.initializeDocking();e.docking_.custom=true;
 const auto rc=uiLogical(e.bounds());const auto area=e.floatingArea(rc);const auto resolved=popup_sizes::resolve(popup->sizes[id],id,rc.w,rc.h,area.w,area.h);const gfx::Size size(resolved.first,resolved.second);
 auto anchor=e.paletteMousePosition_.value_or(e.canvasViewport().center());const auto local=uiLocalPoint(anchor,e.bounds().origin());
 panels::Rect r{std::clamp(local.x-size.w/2,area.x,std::max(area.x,area.x+area.w-size.w)),std::clamp(local.y-size.h/2,area.y,std::max(area.y,area.y+area.h-size.h)),size.w,size.h};
 e.docking_.place(id,panels::Dock::Floating,-1,true,false,r);e.docking_.groups[e.docking_.groupOf(id)].floatingArea=area;popupVisibility(e,id)=true;
 popup->id=id;e.setProperty(std::make_shared<ui::Property>("moonsprite.temporary-column-active"));e.floatingFocus_[id]=++e.overlayClock_;
 popup->filter.process=[&e,weak=std::weak_ptr<TemporaryColumn>(popup)](ui::Message* message){const auto current=weak.lock();if(!current||current->id<0)return false;
  // Native menus and child editors own their input while they are open.
  if(e.pending_!=Editor::Pending::None)return false;
  const auto focus=ui::Manager::getDefault()->getFocus();
  if(focus&&focus->window()!=e.window())return false;
  if(auto mouse=dynamic_cast<ui::MouseMessage*>(message);mouse&&message->display()){
   const auto hit=ui::Manager::getDefault()->pickFromScreenPos(mouse->screenPosition());
   if(hit&&hit->window()!=e.window())return false;
  }
  if(message->type()==ui::kKeyDownMessage&&static_cast<ui::KeyMessage*>(message)->scancode()==ui::kKeyEsc){closeTemporaryColumn(e);return true;}
  if(message->type()==ui::kFocusLeaveMessage&&!static_cast<ui::FocusMessage*>(message)->newFocus()){closeTemporaryColumn(e);return false;}
  if(message->type()==ui::kMouseDownMessage){auto mouse=static_cast<ui::MouseMessage*>(message);const auto r=e.columnGeometry(uiLogical(e.bounds())).panel[current->id];const auto box=e.toDisplay({r.x,r.y,r.w,r.h});if(message->display()!=e.display()||!box.contains(mouse->position())){closeTemporaryColumn(e);return true;}}
  return false;
 };
 popup->filter.listen(true);e.refresh();return true;
}
}
