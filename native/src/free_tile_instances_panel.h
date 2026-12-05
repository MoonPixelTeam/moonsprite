#pragma once
#include "native_selection_interaction.h"
#include <array>
#include "document.h"
#include "free_tile_instance_properties_dialog.h"
#include "timeline_button.h"
#include "ui/resize_event.h"
#include "ui/paint_event.h"
#include "ui/message.h"
#include "ui/manager.h"
#include "ui/graphics.h"
#include "ui/timer.h"
#include "ui_scale.h"
#include "os/system.h"
#include "os/surface.h"
namespace moon {
// Legacy FreeTileInstancePanelSettings: changes apply immediately, including Esc.
class FreeTileInstancePanelSettingsDialog final:public PixelDialog {
 const PixelFont& font_;const Skin& skin_;PixelDropdown* layout_;PixelButton* close_;
public:
 FreeTileInstancePanelSettingsDialog(const PixelFont& font,const Skin& skin,const Skin& icons,bool separate,std::function<void(bool)> change)
  :PixelDialog(skin,"",ui::PopupWindow::ClickBehavior::CloseOnClickInOtherWindow),font_(font),skin_(skin){
  setAutoRemap(false);setWantFocus(true);
  layout_=new PixelDropdown(font,skin);layout_->setOptions({U"独立栏目",U"合并到图层栏目"});layout_->setSelectedIndex(separate?0:1);layout_->changed=[change=std::move(change)](int index){change(index==0);};addChild(layout_);
  close_=new PixelButton(font,skin,U"",[this]{closeWindow(nullptr);});close_->iconSkin=&icons;close_->icon="close";close_->skinStyle="icon_button";addChild(close_);
 }
 void onResize(ui::ResizeEvent& ev)override{setBoundsQuietly(ev.bounds());const auto r=bounds();layout_->setBounds({r.x+6*uiScale,r.y+(DialogLayout::bodyTop+12)*uiScale,r.w-12*uiScale,textControlHeight*uiScale});layoutHeaderButton(close_);}
 gfx::Size minimumDialogSize(int)const override{return {220*uiScale,(DialogLayout::bodyTop+12+textControlHeight+6)*uiScale};}
 void paintDialogContents(ui::PaintEvent& ev)override{auto& g=*ev.graphics();UiPaintScale scale(g);const auto r=uiLogical(clientBounds());drawDialogTitle(font_,g,r,U"实例图层设置");font_.draw(g,U"栏目布局",r.x+6,r.y+DialogLayout::bodyTop,skin_["text"]);}
 void smokeChange(){layout_->setSelectedIndex(layout_->selectedIndex()==0?1:0,true);closeWindow(nullptr);}
 bool onProcessMessage(ui::Message* msg)override{if(msg->type()==ui::kKeyDownMessage&&static_cast<ui::KeyMessage*>(msg)->scancode()==ui::kKeyEsc){closeWindow(nullptr);return true;}return PixelPopupWindow::onProcessMessage(msg);}
};
// Legacy LayersPanel integrated instance view and FreeTileInstanceLayers row
// selection. Native timeline skin/font/icons remain shared with ordinary rows.
class FreeTileInstancesPanel final:public ui::Widget {
 const PixelFont& font_;const Skin& skin_;const Skin& icons_;Document* doc_;
 TimelineButton painter_;
 bool separate_=false,sideDocked_=false,clipboardScope_=false;
 int density_=0;
 int verifyDoubleClick_=0;
 // Legacy styles.css: instance row heights 26/42/54/72/96/128 at 2x.
 int rowHeight()const{return std::array<int,6>{13,21,27,36,48,64}[density_];}
 std::optional<gfx::Point> hoverPoint_;
 bool available()const{return boundDocument().layer().kind=="free-tile"&&boundDocument().activeMaskId().empty()&&boundDocument().layer().freeTiles&&boundDocument().freeTileCel().freeTiles&&!boundDocument().layer().freeTiles->sources.empty();}
 bool activate(){return available()&&(boundDocument().freeTileInstanceView()||boundDocument().setFreeTileInstanceView(true));}
 PixelButton* back_;PixelScrollBar* bar_;int scroll_=0;std::string target_;
 struct Toggle {int control,start;bool value;std::uint64_t identity;std::string cel;};
 std::optional<Toggle> toggle_;
 struct Drag {std::string id,target;gfx::Point start;std::uint64_t identity;std::string cel;bool moved=false,before=true,flashOnClick=false,right=false;};
 std::optional<Drag> drag_;
 void cancelDrag(){if(!drag_)return;drag_.reset();if(hasCapture())releaseMouse();invalidate();}
 void updateDrag(gfx::Point point){
  if(!drag_)return;const auto delta=point-drag_->start;if(!drag_->moved&&double(delta.x)*delta.x+double(delta.y)*delta.y<16*uiScale*uiScale)return;
  drag_->moved=true;const auto order=ids();if(order.empty()){drag_->target.clear();return;}
  const int row=std::clamp((std::max(point.y,rowBounds(0).y)-rowBounds(0).y)/(rowHeight()*uiScale),0,int(order.size())-1);
  drag_->target=order[row];drag_->before=point.y<rowBounds(row).center().y;invalidate();
 }
 void finishDrag(){
  if(!drag_)return;const auto d=*drag_;cancelDrag();
  if(d.identity!=boundDocument().identity()||d.cel!=boundDocument().cel().id||boundDocument().active())return;
  if(d.moved){if(!d.target.empty()&&d.target!=d.id)boundDocument().reorderFreeTileInstance(d.id,d.target,d.before);}
  else if(d.right){showContext(d.id,d.start);}else {boundDocument().selectFreeTileInstance(d.id);if(d.flashOnClick&&flashInstance)flashInstance(d.id);}
  notify();
 }

 std::vector<TimelineButton*> properties_;
 std::vector<std::string> ids()const{std::vector<std::string> out;if(available()&&(separate_||boundDocument().freeTileInstanceView()))for(auto i=boundDocument().freeTileCel().freeTiles->instances.rbegin();i!=boundDocument().freeTileCel().freeTiles->instances.rend();++i)out.push_back(i->id);return out;}
 gfx::Rect contentBounds_,actionBounds_;
 gfx::Rect listBounds()const{return contentBounds_;}
 int scrollPage()const{return std::max(0,listBounds().h-UiSpacing::related*uiScale);}
 int rowExtent()const{
  return available()&&(separate_||boundDocument().freeTileInstanceView())
    ?int(boundDocument().freeTileCel().freeTiles->instances.size())*rowHeight()*uiScale:0;
 }
 gfx::Rect viewport()const{
  auto area=listBounds();
  if(rowExtent()>scrollPage())area.w=std::max(0,area.w-7*uiScale);
  return area;
 }
 gfx::Rect rowBounds(int row)const{
  const auto area=viewport();
  // The shared timeline painter adds the closing grid line to the cell bounds.
  const int gridWidth=std::max(0,area.w/uiScale)*uiScale;
  const int width=std::max(0,gridWidth-uiScale);
  const int left=area.x+std::max(0,(area.w-gridWidth)/2);
  return {left,area.y+row*rowHeight()*uiScale-scroll_,width,rowHeight()*uiScale};
 }
 gfx::Rect paintViewport()const{
  auto area=viewport();
  const int outset=UiSpacing::related*uiScale;
  const bool fullWidth=area.x2()==contentBounds_.x2();
  area.x-=outset;
  area.w+=fullWidth?2*outset:outset;
  if(scroll_==0){area.y-=outset;area.h+=outset;}
  return area&bounds();
 }
 int rowAt(gfx::Point p)const{
  if(!viewport().contains(p))return -1;
  const auto first=rowBounds(0);
  const int offset=p.y-first.y;
  if(offset<0)return -1;
  const int row=offset/first.h;
  return row<rowExtent()/first.h&&rowBounds(row).contains(p)?row:-1;
 }
 int controlAt(gfx::Point p,int row)const{
  for(int c=0;c<2;++c)if(TimelineButton::leadingControl(rowBounds(row),c,uiScale).contains(p))return c;
  return -1;
 }
 void setHoverPoint(std::optional<gfx::Point> point){
  const int oldRow=hoverPoint_?rowAt(*hoverPoint_):-1;
  const int nextRow=point?rowAt(*point):-1;
  if(hoverPoint_==point)return;
  hoverPoint_=point;
  if(oldRow>=0)invalidateRect(rowBounds(oldRow));
  if(nextRow>=0)invalidateRect(rowBounds(nextRow));
 }
 void notify(){if(changed)changed();invalidate();}
 void finishToggle(){if(!toggle_)return;const auto gesture=*toggle_;toggle_.reset();if(hasCapture())releaseMouse();if(gesture.identity==boundDocument().identity()&&gesture.cel==boundDocument().cel().id&&boundDocument().freeTileInstanceFlagsActive())boundDocument().commitFreeTilePlacement();notify();}
 void updateToggle(int row){if(!toggle_)return;const auto order=ids();std::vector<std::string> range;for(int n=std::min(row,toggle_->start);n<=std::max(row,toggle_->start)&&n<int(order.size());++n)range.push_back(order[n]);boundDocument().previewFreeTileInstanceFlags(range,toggle_->value);notify();}
 std::vector<std::string> deleteTargets(const std::string& id)const{auto selected=boundDocument().selectedFreeTileInstances();return std::find(selected.begin(),selected.end(),id)!=selected.end()?selected:std::vector<std::string>{id};}
 void deleteSelection(){if(boundDocument().deleteFreeTileInstances(boundDocument().selectedFreeTileInstances()))notify();}
 void showOnly(const std::string& id){if(boundDocument().showOnlyFreeTileInstance(id))notify();}
 void rotateClockwise(const std::string& id){const auto& all=boundDocument().freeTileCel().freeTiles->instances;const auto it=std::find_if(all.begin(),all.end(),[&](const auto& instance){return instance.id==id;});if(it==all.end()||it->locked)return;Document::FreeTileInstanceChanges changes;changes.rotation=(it->rotation+1)%4;if(boundDocument().setFreeTileInstanceProperties(id,changes))notify();}
 void mirror(const std::string& id,bool horizontal){const auto& all=boundDocument().freeTileCel().freeTiles->instances;const auto it=std::find_if(all.begin(),all.end(),[&](const auto& instance){return instance.id==id;});if(it==all.end()||it->locked)return;Document::FreeTileInstanceChanges changes;if(horizontal)changes.flipHorizontal=!it->flipHorizontal;else changes.flipVertical=!it->flipVertical;if(boundDocument().setFreeTileInstanceProperties(id,changes))notify();}
 void showProperties(const std::string& id,int verify=0){
  if(!activate())return;
  const auto& instances=boundDocument().freeTileCel().freeTiles->instances;const auto found=std::find_if(instances.begin(),instances.end(),[&](const auto& i){return i.id==id;});
  if(found==instances.end())return;const auto instance=*found;const auto& sources=boundDocument().layer().freeTiles->sources;const auto sourceId=instance.sourceId.empty()?instance.tileId:instance.sourceId;
  const auto source=std::find_if(sources.begin(),sources.end(),[&](const auto& s){return s.id==sourceId||s.tilesetId==sourceId;});const auto rect=boundDocument().freeTileInstanceBounds(id);if(source==sources.end()||!rect)return;
  const auto initialSource=*source;const auto targets=deleteTargets(id);if(targets.size()==1&&boundDocument().selectedFreeTileInstances()!=targets){boundDocument().selectFreeTileInstance(id);if(flashInstance)flashInstance(id);notify();}const auto identity=boundDocument().identity();
  if(!boundDocument().beginFreeTileInstanceProperties(targets))return;
  try{
   const auto area=editorBounds?editorBounds():bounds();
   std::vector<Pixel> palette;
   for(const auto& entry:boundDocument().palette().entries)if(entry.id)palette.push_back(entry.color);
   FreeTileInstancePropertiesDialog popup(font_,skin_,icons_,instance,initialSource,*rect,targets.size()>1,
    caption?caption(initialSource.name):U"",[this,identity](const auto& changes){
     if(boundDocument().identity()==identity&&boundDocument().previewFreeTileInstanceProperties(changes))notify();
    },propertyLanguage?propertyLanguage():nullptr,area,displayColorPresets?displayColorPresets():std::vector<Pixel>{},
    palette,displayColorStorage);
   popup.setDisplay(display(),false);
   const auto size=popup.minimumDialogSize(0);
   const auto center=area.center();
   popup.setBounds({center.x-size.w/2,center.y-size.h/2,size.w,size.h});
   ui::Timer timer(50,&popup);
   if(verify){timer.Tick.connect([&]{timer.stop();popup.smoke(verify);});timer.start();}
   popup.openWindowInForeground();
   if(boundDocument().identity()==identity&&boundDocument().freeTileInstancePropertiesActive()){
    boundDocument().commitFreeTilePlacement();
    if(popup.sourceColor()){
     Document::FreeTileSourceChanges changes;
     changes.displayColor=popup.sourceColor();
     boundDocument().setFreeTileSourceProperties(initialSource.id,changes);
    }
   }
  }
  catch(...){if(boundDocument().identity()==identity&&boundDocument().freeTileInstancePropertiesActive())boundDocument().cancelFreeTilePlacement();notify();throw;}
  notify();requestFocus();
 }
 void buildContextMenu(PixelMenu& menu,const std::string& id){
  if(!activate())return;
  const auto selected=boundDocument().selectedFreeTileInstances();if(std::find(selected.begin(),selected.end(),id)==selected.end()){boundDocument().selectFreeTileInstance(id);if(flashInstance)flashInstance(id);notify();}
  const auto targets=deleteTargets(id);const auto& all=boundDocument().freeTileCel().freeTiles->instances;const auto instance=std::find_if(all.begin(),all.end(),[&](const auto& value){return value.id==id;});if(instance==all.end())return;const bool transformable=!instance->locked;
  auto add=[&](std::u32string label,const char* icon,std::function<void()> action,bool enabled=true){auto item=new PixelMenuItem(font_,skin_,std::move(label));item->iconSkin=&icons_;item->icon=icon;item->setEnabled(enabled);item->Click.connect(std::move(action));menu.addChild(item);return item;};
  add(U"仅显示此实例","eye",[this,id]{showOnly(id);});
  add(U"属性","properties",[this,id]{showProperties(id);});menu.addChild(new PixelMenuSeparator(skin_));
  add(U"顺时针旋转 90°","rotateClockwise90",[this,id]{rotateClockwise(id);},transformable);
  add(U"水平镜像","selectionFlipHorizontal",[this,id]{mirror(id,true);},transformable);
  add(U"垂直镜像","selectionFlipVertical",[this,id]{mirror(id,false);},transformable);menu.addChild(new PixelMenuSeparator(skin_));
  add(U"删除","delete",[this,targets]{if(boundDocument().deleteFreeTileInstances(targets))notify();},boundDocument().canDeleteFreeTileInstances(targets));
 }
 void showContext(const std::string& id,gfx::Point at){PixelMenu menu(skin_);buildContextMenu(menu,id);menu.showPopup(at,display());requestFocus();
 }
 std::vector<gfx::Rect> selectionBorders()const{
  const auto order=ids(),selected=boundDocument().selectedFreeTileInstances();std::vector<gfx::Rect> result;
  for(int i=0;i<int(order.size());++i)if(std::find(selected.begin(),selected.end(),order[i])!=selected.end()){
   auto b=rowBounds(i);const int controls=std::min(b.w,2*TimelineButton::controlWidth*uiScale);b.x+=controls;b.w-=controls;if(b.isEmpty())continue;if(!result.empty()&&result.back().y2()==b.y)result.back().h+=b.h;else result.push_back(b);
  }for(auto& border:result)border.shrink(uiScale);return result;
 }
 void layout(){
  back_->setBounds({actionBounds_.x,actionBounds_.y,15*uiScale,15*uiScale});
  const auto v=viewport();
  const int total=rowExtent(),page=scrollPage();
  scroll_=std::clamp(scroll_,0,std::max(0,total-page));
  bar_->setDockBounds(PixelScrollBar::gridBounds({v.x,v.y+uiScale,v.w,std::max(0,v.h-2*uiScale)},true));
  bar_->configure(total,page,scroll_);
  bar_->setVisible(total>page);
  const int count=total/(rowHeight()*uiScale);
  while(int(properties_.size())<count){
   const auto n=properties_.size();
   auto button=new TimelineButton(font_,skin_,U"",[this,n]{
    const auto current=ids();
    if(n<current.size())showProperties(current[n],verifyDoubleClick_);
   });
   button->iconSkin=&icons_;
   button->icon="properties";
   button->skinStyle="timeline-row";
   button->timelineImmediate=true;
   button->setParentPainted();
   button->setTransparent(true);
   button->paletteViewport=[this]{return viewport();};
   button->hoverRepaint=[this]{invalidate();};
   button->doubleClick=[]{};
   button->doubleClickLeftOnly=true;
   addChild(button);
   properties_.push_back(button);
  }
  for(std::size_t n=0;n<properties_.size();++n){
   const auto row=rowBounds(int(n));
   const auto hit=TimelineButton::trailingControl(row,0,uiScale);
   properties_[n]->setBounds(hit&v);
   properties_[n]->setVisible(int(n)<count&&row.w>=3*TimelineButton::controlWidth*uiScale&&hit.intersects(v));
  }
 }

public:
 const gfx::Rect& contentBounds()const{return contentBounds_;}
 void setChromeBounds(gfx::Rect actions,gfx::Rect content){
  actionBounds_=actions;
  contentBounds_=content;
  const auto area=separate_?content:(actions|content);
  const int outset=UiSpacing::related*uiScale;
  setBounds({area.x-outset,area.y-(separate_?outset:0),area.w+2*outset,area.h+(separate_?outset:0)});
  layout();
 }
 bool keyDisplayInstanceRowAt(gfx::Point point)const{return rowAt(point)>=0;}
 bool clipboardScope()const{return clipboardScope_;}
 void rememberClipboardScope(bool value){clipboardScope_=value;}
 bool owns(ui::Widget* w)const{if(w==this||w==back_||w==bar_)return true;return std::find(properties_.begin(),properties_.end(),w)!=properties_.end();}
 void setSideDocked(bool value){if(sideDocked_==value)return;sideDocked_=value;invalidate();}
 void setDensity(int value){value=std::clamp(value,0,5);if(value==density_)return;finishToggle();cancelDrag();density_=value;bar_->wheelStep=rowHeight()*uiScale;layout();invalidate();}
 void setSeparate(bool value){separate_=value;back_->setVisible(!value);layout();}
 void updatePointer(std::optional<gfx::Point> point){setHoverPoint(isVisible()?point:std::nullopt);}
 std::function<void()> changed;
 std::function<gfx::Rect()> editorBounds;
 std::function<std::vector<Pixel>()> displayColorPresets;
 std::filesystem::path displayColorStorage;
 std::function<void(const std::string&)> flashInstance;
 void openSelectedProperties(){if(!isVisible()||boundDocument().active()||!boundDocument().freeTileInstanceView())return;auto id=boundDocument().primaryFreeTileInstance();const auto selected=boundDocument().selectedFreeTileInstances();if(id.empty()&&!selected.empty())id=selected.front();if(!id.empty())showProperties(id); }
 FreeTileInstancesPanel(const PixelFont& font,const Skin& skin,const Skin& icons,Document& doc):ui::Widget(ui::kGenericWidget),font_(font),skin_(skin),icons_(icons),doc_(&doc),painter_(font,skin,U"",{}){
  setTransparent(false);setFocusStop(true);
  bindSelectionCursor(*this,[this](gfx::Point at){return isEnabled()&&(drag_.has_value()||borderHit(at));});
  painter_.skinStyle="timeline-row";painter_.timelineImmediate=true;
  back_=new PixelButton(font,skin,U"",[this]{boundDocument().setFreeTileInstanceView(false);if(changed)changed();});back_->iconSkin=&icons;back_->icon="left";addChild(back_);
  bar_=new PixelScrollBar(skin,true);addChild(bar_);bar_->wheelStep=rowHeight()*uiScale;bar_->changed=[this](int v){scroll_=v;layout();invalidate();};
 }
 Document& boundDocument()const{return *doc_;}
 void bindDocument(Document& value){if(doc_==&value)return;toggle_.reset();cancelDrag();if(hasCapture())releaseMouse();clipboardScope_=false;doc_=&value;target_.clear();}
 void sync(bool enabled=true){const auto key=std::to_string(boundDocument().identity())+"/"+boundDocument().layer().id+"/"+boundDocument().frame().id;if(target_!=key){target_=key;scroll_=0;toggle_.reset();cancelDrag();if(hasCapture())releaseMouse();}layout();setEnabled(enabled&&(!boundDocument().active()||(toggle_&&boundDocument().freeTileInstanceFlagsActive())));invalidate();}
 bool borderHit(gfx::Point p)const{if(!paintViewport().contains(p))return false;for(const auto& b:selectionBorders())if(skin_.selectionContains(skin_.selectionMaterialBounds(b),p))return true;return false;}
 void onResize(ui::ResizeEvent& ev)override{setBoundsQuietly(ev.bounds());layout();}
 bool onProcessMessage(ui::Message* msg)override{
  if(msg->type()==ui::kFocusEnterMessage||msg->type()==ui::kMouseDownMessage)clipboardScope_=true;
  if(drag_){
   if(drag_->identity!=boundDocument().identity()||drag_->cel!=boundDocument().cel().id||boundDocument().active()||!boundDocument().freeTileInstanceView()||!hasCapture()||msg->type()==ui::kFocusLeaveMessage)cancelDrag();
   else if(msg->type()==ui::kMouseUpMessage){finishDrag();return true;}
   else if(msg->type()==ui::kMouseMoveMessage){auto m=static_cast<ui::MouseMessage*>(msg);if(drag_->right?!m->right():!m->left())cancelDrag();else updateDrag(m->position());return true;}
  }

  if(toggle_){
   if(toggle_->identity!=boundDocument().identity()||toggle_->cel!=boundDocument().cel().id||!boundDocument().freeTileInstanceFlagsActive()){toggle_.reset();if(hasCapture())releaseMouse();}
   else if(!hasCapture()||msg->type()==ui::kFocusLeaveMessage)finishToggle();
   else if(msg->type()==ui::kMouseUpMessage){finishToggle();return true;}
   else if(msg->type()==ui::kMouseMoveMessage){auto m=static_cast<ui::MouseMessage*>(msg);if(!m->left())finishToggle();else {const int row=rowAt(m->position());if(row>=0&&controlAt(m->position(),row)==toggle_->control)updateToggle(row);}return true;}
  }
  if(handleCommand(msg))return true;
  if(auto m=dynamic_cast<ui::MouseMessage*>(msg)){
   if(msg->type()==ui::kDoubleClickMessage&&m->left()){
    if(!isEnabled()||boundDocument().active())return true;
    const int index=rowAt(m->position());const auto order=ids();
    if(index<0||controlAt(m->position(),index)>=0||TimelineButton::trailingControl(rowBounds(index),0,uiScale).contains(m->position()))return true;
    const auto& all=boundDocument().freeTileCel().freeTiles->instances;const auto instance=std::find_if(all.begin(),all.end(),[&](const auto& i){return i.id==order[index];});
    if(instance==all.end())return true;
    const auto id=instance->id;cancelDrag();showProperties(id,verifyDoubleClick_);return true;
   }
   if(msg->type()==ui::kMouseWheelMessage){scroll_+=m->wheelDelta().y*rowHeight()*uiScale;layout();invalidate();return true;}
   if(msg->type()==ui::kMouseDownMessage){if(!isEnabled())return true;requestFocus();const int index=rowAt(m->position());const auto order=ids();if(index>=0){if(!activate())return true;if(m->right()){const auto selected=boundDocument().selectedFreeTileInstances();if(std::find(selected.begin(),selected.end(),order[index])!=selected.end()){drag_=Drag{order[index],{},m->position(),boundDocument().identity(),boundDocument().cel().id};drag_->right=true;manager()->setCapture(this,true);}else showContext(order[index],m->position());return true;}if(m->left()){const int control=controlAt(m->position(),index);if(control>=0){const auto& all=boundDocument().freeTileCel().freeTiles->instances;const auto it=std::find_if(all.begin(),all.end(),[&](const auto& i){return i.id==order[index];});const bool value=!(control==1?it->locked:it->visible);if(boundDocument().beginFreeTileInstanceFlags(control==1)){toggle_=Toggle{control,index,value,boundDocument().identity(),boundDocument().cel().id};manager()->setCapture(this,true);updateToggle(index);}return true;}const auto id=order[index];const auto selected=boundDocument().selectedFreeTileInstances();const bool modified=m->shiftPressed()||m->ctrlPressed()||m->cmdPressed();
   const bool alreadySelected=std::find(selected.begin(),selected.end(),id)!=selected.end();
   if(modified||!alreadySelected){boundDocument().selectFreeTileInstance(id,(m->ctrlPressed()||m->cmdPressed())?1:m->shiftPressed()?2:0);if(flashInstance)flashInstance(id);}
   if(!modified&&borderHit(m->position())){const auto& all=boundDocument().freeTileCel().freeTiles->instances;const auto it=std::find_if(all.begin(),all.end(),[&](const auto& i){return i.id==id;});if(it!=all.end()&&!it->locked){drag_=Drag{id,{},m->position(),boundDocument().identity(),boundDocument().cel().id};drag_->flashOnClick=alreadySelected;manager()->setCapture(this,true);}else if(alreadySelected&&flashInstance)flashInstance(id);}
   notify();}}return true;}
  }return ui::Widget::onProcessMessage(msg);
 }
 bool handleCommand(ui::Message* msg){if(msg->type()!=ui::kKeyDownMessage||!isVisible()||!boundDocument().freeTileInstanceView()||ui::Manager::getDefault()->getFocus()!=this)return false;const auto key=static_cast<ui::KeyMessage*>(msg)->scancode();if(drag_&&key==ui::kKeyEsc){cancelDrag();return true;}if(drag_&&(key==ui::kKeyDel||key==ui::kKeyBackspace))cancelDrag();if(key==ui::kKeyDel||key==ui::kKeyBackspace){finishToggle();deleteSelection();return true;}return false;}
 void onPaint(ui::PaintEvent& ev)override{
  auto& g=*ev.graphics();{UiPaintScale scale(g);g.fillRect(skin_["panel"],uiLogical(clientBounds()));if(!separate_){const auto r=uiLogical(gfx::Rect(actionBounds_).offset(-bounds().origin()));g.saveClip();g.clipRect({r.x+17,r.y,std::max(0,r.w-36),20});font_.draw(g,U"实例图层 · "+boundDocument().layer().name,r.x+17,r.y+3,skin_["text"]);g.restoreClip();}}
  if(!available()||(!separate_&&!boundDocument().freeTileInstanceView()))return;
  const auto order=ids();const auto v=viewport().offset(-bounds().origin());g.saveClip();g.clipRect(v);
  if(order.empty()){UiPaintScale scale(g);const auto area=uiLogical(v);font_.draw(g,U"暂无实例",area.x,area.y+UiSpacing::related,skin_["text"]);}
  for(int n=0;n<int(order.size());++n){const auto physical=rowBounds(n).offset(-bounds().origin());auto material=physical;material.w+=uiScale;material.h+=uiScale;if(!material.intersects(v))continue;
   const auto& instances=boundDocument().freeTileCel().freeTiles->instances;const auto it=instances.begin()+std::ptrdiff_t(instances.size()-1-std::size_t(n));
   const auto& sources=boundDocument().layer().freeTiles->sources;const auto source=std::find_if(sources.begin(),sources.end(),[&](const auto& s){return s.id==(it->sourceId.empty()?it->tileId:it->sourceId)||s.tilesetId==(it->sourceId.empty()?it->tileId:it->sourceId);});
   auto& row=painter_;
   const bool active=it->id==boundDocument().primaryFreeTileInstance();
   const auto paintCell=[&](gfx::Rect cell){
    if(cell.w>0)row.paintTimelineContent(g,{0,0,cell.w/uiScale,cell.h/uiScale},cell.origin());
   };
   const auto localPointer=hoverPoint_&&!(drag_&&drag_->moved)?std::optional<gfx::Point>(*hoverPoint_-bounds().origin()):std::nullopt;
   const bool hidden=!boundDocument().layerEffectivelyVisible(boundDocument().layer())||(source!=sources.end()&&!source->visible);
   const bool locked=boundDocument().layerEffectivelyLocked(boundDocument().layer())||(source!=sources.end()&&source->locked);
   row.active=active;
   row.caption.clear();
   row.timelineSubtitle.clear();
   row.timelineDisplayColor.reset();
   row.iconSkin=&icons_;
   for(int column=0;column<2;++column){
    const auto cell=TimelineButton::leadingControl(physical,column,uiScale);
    if(!physical.contains(cell))continue;
    row.timelineBackgroundHover=localPointer&&cell.contains(*localPointer);
    row.icon=column?std::string(it->locked?"lock":"unlock")+(locked?"-disabled":""):
      std::string(it->visible?"eye":"eyeOff")+(hidden?"-disabled":"");
    paintCell(cell);
   }
   const int controls=2*TimelineButton::controlWidth*uiScale;
   const auto settings=TimelineButton::trailingControl(physical,0,uiScale);
   const bool showSettings=physical.w>=3*TimelineButton::controlWidth*uiScale;
   const int nameRight=showSettings?settings.x:physical.x2();
   const gfx::Rect nameCell(physical.x+controls,physical.y,std::max(0,nameRight-physical.x-controls),physical.h);
   row.icon.clear();
   row.timelineBackgroundHover=localPointer&&nameCell.contains(*localPointer);
   row.timelineDisplayColor=source==sources.end()?std::nullopt:source->displayColor;
   row.timelineCaptionPadding=2;
   const auto name=source==sources.end()?std::string{}:source->name;
   row.caption=caption?caption(name):U"";
   const auto number=std::to_string(instances.size()-std::size_t(n));
   row.caption+=U" 实例"+std::u32string(number.begin(),number.end());
   if(density_!=0&&!sideDocked_)if(const auto box=boundDocument().freeTileInstanceBounds(it->id)){
    const auto position=std::to_string(box->x)+", "+std::to_string(box->y);
    row.timelineSubtitle=U"("+std::u32string(position.begin(),position.end())+U")";
   }
   paintCell(nameCell);
   if(showSettings){
    auto button=properties_[n];
    button->active=active;
    button->timelineBackgroundHover=localPointer&&settings.contains(*localPointer);
    button->paintTimelineContent(g,{0,0,settings.w/uiScale,rowHeight()},settings.origin());
   }

  }
  g.restoreClip();
  g.saveClip();g.clipRect(paintViewport().offset(-bounds().origin()));
  for(const auto& border:selectionBorders()){const auto local=gfx::Rect(border).offset(-bounds().origin());const auto material=skin_.selectionMaterialBounds(local);UiPaintScale scale(g,{material.x%uiScale,material.y%uiScale});skin_.drawSelectionBorder(g,local,false);}
  if(drag_&&drag_->moved&&drag_->target!=drag_->id){const auto it=std::find(order.begin(),order.end(),drag_->target);if(it!=order.end()){const auto b=rowBounds(int(it-order.begin())).offset(-bounds().origin());const int y=(drag_->before?b.y:b.y2())/uiScale;UiPaintScale scale(g);const auto color=skin_["accent"];g.fillRect(color,{b.x/uiScale+8,y-1,std::max(1,b.w/uiScale-12),2});g.fillRect(color,{b.x/uiScale+3,y-3,2,6});g.fillRect(color,{b.x/uiScale+5,y-2,2,4});g.fillRect(color,{b.x2()/uiScale-7,y-3,2,6});g.fillRect(color,{b.x2()/uiScale-9,y-2,2,4});}}
  g.restoreClip();
 }
 // The application uses its common UTF-8 decoder rather than a second codec.
 std::function<std::u32string(const std::string&)> caption;std::function<std::shared_ptr<PreferencesLanguage>()> propertyLanguage;
 void smokeDensity(int expected){
  if(density_!=expected||rowHeight()!=std::array<int,6>{13,21,27,36,48,64}[expected])throw std::runtime_error("Instance density preference not connected");
  scroll_=0;layout();const auto order=ids();if(order.empty())throw std::runtime_error("Instance density fixture");const auto v=viewport(),first=rowBounds(0);
  const int leftMargin=first.x-v.x,rightMargin=v.x2()-first.x2()-uiScale;
  if(leftMargin!=0||rightMargin>=uiScale||first.y!=v.y)throw std::runtime_error("Instance grid does not align to the column content");
  if(first.h!=rowHeight()*uiScale||rowAt({first.x+26*uiScale,first.y})!=0||controlAt({first.x+6*uiScale,first.center().y},0)!=0||!first.contains(properties_.front()->bounds()))throw std::runtime_error("Instance density row/control geometry");
  if(order.size()>1&&v.contains(gfx::Point(first.x+26*uiScale,first.y2()))&&rowAt({first.x+26*uiScale,first.y2()})!=1)throw std::runtime_error("Instance density boundary hit");
  boundDocument().selectFreeTileInstance(order.front());smokeSelectionMaterial();
  // Scrollbar callbacks share the same physical scroll units as row hit tests.
  scroll_=std::max(0,rowExtent()-scrollPage());layout();
  const auto last=rowBounds(int(order.size())-1);if(last.y2()>v.y2()&&int(order.size())*rowHeight()*uiScale>v.h)throw std::runtime_error("Instance density scroll extent");
  scroll_=0;layout();
 }
 void smokeReorder(){
  const auto order=ids();if(order.size()<3)throw std::runtime_error("Reorder fixture");const auto before=*boundDocument().freeTileCel().freeTiles;const auto history=boundDocument().historyPosition();boundDocument().selectFreeTileInstance(order.front());const auto from=rowBounds(0).center(),to=rowBounds(2).center();
  ui::MouseMessage down(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonRight,ui::kKeyNoneModifier,from);onProcessMessage(&down);
  ui::MouseMessage move(ui::kMouseMoveMessage,os::PointerType::Mouse,ui::kButtonRight,ui::kKeyNoneModifier,to);onProcessMessage(&move);
  if(!selectionMoveCursor(this,to))throw std::runtime_error("Instance drag cursor lost ownership");
  if(!drag_||!drag_->moved||drag_->target!=order[2])throw std::runtime_error("Actual instance drag target");
  ui::MouseMessage up(ui::kMouseUpMessage,os::PointerType::Mouse,ui::kButtonRight,ui::kKeyNoneModifier,to);onProcessMessage(&up);
  const auto after=ids();if(boundDocument().historyPosition()!=history+1||after.size()!=order.size()||after[0]!=order[1]||after[1]!=order[2]||after[2]!=order[0])throw std::runtime_error("Actual instance row reorder");boundDocument().undo();if(*boundDocument().freeTileCel().freeTiles!=before)throw std::runtime_error("Actual instance row reorder Undo");notify();
 }
 void smokeContext(){
  const auto order=ids();if(order.empty())throw std::runtime_error("Context menu fixture");const auto before=*boundDocument().freeTileCel().freeTiles;
  for(const auto icon:{"eye","rotateClockwise90","selectionFlipHorizontal","selectionFlipVertical"}){
   PixelMenu menu(skin_);buildContextMenu(menu,order.front());PixelMenuItem* action=nullptr;for(auto child:menu.children())if(auto item=dynamic_cast<PixelMenuItem*>(child);item&&item->icon==icon)action=item;
   if(!action||!action->isEnabled())throw std::runtime_error("Instance context action absent or disabled");const auto h=boundDocument().historyPosition();action->Click();if(boundDocument().historyPosition()!=h+1)throw std::runtime_error("Instance context action disconnected");boundDocument().undo();if(*boundDocument().freeTileCel().freeTiles!=before)throw std::runtime_error("Instance context action undo");notify();
  }
 }
 void smokeProperties(){const auto order=ids();if(order.empty())throw std::runtime_error("Instance properties fixture");const auto before=*boundDocument().freeTileCel().freeTiles;const auto h=boundDocument().historyPosition();boundDocument().selectFreeTileInstance(order.front());if(propertyLanguage){auto original=propertyLanguage;auto language=original();if(language){for(int locale=0;locale<9;++locale){auto translated=std::make_shared<PreferencesLanguage>();translated->text=language->text;translated->locale=locale;propertyLanguage=[translated]{return translated;};showProperties(order.front(),2);if(boundDocument().historyPosition()!=h||*boundDocument().freeTileCel().freeTiles!=before)throw std::runtime_error("Instance language no-op history");}propertyLanguage=original;}}showProperties(order.front(),1);if(boundDocument().active()||boundDocument().historyPosition()!=h+1)throw std::runtime_error("Instance properties Esc commits once");const auto& all=boundDocument().freeTileCel().freeTiles->instances;const auto it=std::find_if(all.begin(),all.end(),[&](const auto& i){return i.id==order.front();});if(it==all.end()||it->opacity!=.37||it->rotation!=1||!it->flipHorizontal||it->blendMode!=std::optional<std::string>{"multiply"}||boundDocument().freeTileInstanceBounds(it->id)->x!=3)throw std::runtime_error("Instance properties controls not connected");boundDocument().undo();if(*boundDocument().freeTileCel().freeTiles!=before)throw std::runtime_error("Instance properties Undo");notify();}
 void smokeFlagsAndDelete(const std::function<void(ui::Message*)>& route){
  const auto order=ids();if(order.size()<3)throw std::runtime_error("Free instance flags fixture needs three rows");
  const auto before=*boundDocument().freeTileCel().freeTiles;const auto selection=boundDocument().selectedFreeTileInstances();const auto h=boundDocument().historyPosition();
  const auto send=[&](ui::MessageType type,int row,int control){auto b=rowBounds(row);ui::MouseMessage m(type,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,{b.x+(6+control*12)*uiScale,b.center().y});onProcessMessage(&m);};
  const auto flag=[&](const std::string& id,bool lock){const auto& all=boundDocument().freeTileCel().freeTiles->instances;const auto it=std::find_if(all.begin(),all.end(),[&](const auto& i){return i.id==id;});return lock?it->locked:it->visible;};
  send(ui::kMouseDownMessage,0,0);if(!hasCapture()||!boundDocument().freeTileInstanceFlagsActive())throw std::runtime_error("Instance eye captures gesture");
  ui::MouseMessage observed(ui::kMouseMoveMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,rowBounds(0).center());route(&observed);if(!boundDocument().freeTileInstanceFlagsActive())throw std::runtime_error("Editor stole panel flag gesture");
  send(ui::kMouseMoveMessage,2,0);if(flag(order[0],false)||flag(order[1],false)||flag(order[2],false))throw std::runtime_error("Actual eye range sweep");
  send(ui::kMouseMoveMessage,0,0);if(!flag(order[1],false)||!flag(order[2],false))throw std::runtime_error("Actual eye range shrink");send(ui::kMouseUpMessage,0,0);
  if(boundDocument().active()||hasCapture()||boundDocument().historyPosition()!=h+1||boundDocument().selectedFreeTileInstances()!=selection)throw std::runtime_error("Actual eye commit history and selection");boundDocument().undo();notify();
  send(ui::kMouseDownMessage,0,1);send(ui::kMouseMoveMessage,1,1);ui::Message blur(ui::kFocusLeaveMessage);onProcessMessage(&blur);if(boundDocument().active()||!flag(order[0],true)||!flag(order[1],true))throw std::runtime_error("Flag focus loss commits once");boundDocument().undo();notify();
  boundDocument().selectFreeTileInstance(order[0]);notify();requestFocus();ui::KeyMessage del(ui::kKeyDownMessage,ui::kKeyDel,ui::kKeyNoneModifier,0,0);route(&del);
  if(boundDocument().freeTileCel().freeTiles->instances.size()+1!=before.instances.size())throw std::runtime_error("Focused instance Delete routes before canvas shortcuts");boundDocument().undo();notify();
  if(*boundDocument().freeTileCel().freeTiles!=before)throw std::runtime_error("Actual panel flags delete Undo restores content");
 }
 void smokeRowSelection(){
  const auto order=ids();if(order.size()<3)throw std::runtime_error("Free instance selection fixture needs three rows");
  const auto click=[&](int n,ui::KeyModifiers mods){const auto point=rowBounds(n).center();ui::MouseMessage down(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonLeft,mods,point);onProcessMessage(&down);ui::MouseMessage up(ui::kMouseUpMessage,os::PointerType::Mouse,ui::kButtonLeft,mods,point);onProcessMessage(&up);};
  click(0,ui::kKeyNoneModifier);click(2,ui::kKeyShiftModifier);if(boundDocument().selectedFreeTileInstances()!=std::vector<std::string>({order[0],order[1],order[2]}))throw std::runtime_error("Free instance actual Shift row range");smokeSelectionMaterial();
  click(1,ui::kKeyCtrlModifier);if(boundDocument().selectedFreeTileInstances()!=std::vector<std::string>({order[0],order[2]}))throw std::runtime_error("Free instance actual Ctrl row toggle");smokeSelectionMaterial();
  const auto history=boundDocument().historyPosition(),revision=boundDocument().revision();const auto before=*boundDocument().freeTileCel().freeTiles;
  const auto twice=[&](int row,int x){const auto b=rowBounds(row);ui::MouseMessage message(ui::kDoubleClickMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,{b.x+x*uiScale,b.center().y});onProcessMessage(&message);};
  twice(1,6);if(boundDocument().selectedFreeTileInstances()!=std::vector<std::string>({order[0],order[2]}))throw std::runtime_error("Double-click eye must not enter source editing");
  verifyDoubleClick_=2;
  twice(1,28);if(boundDocument().selectedFreeTileInstances()!=std::vector<std::string>{order[1]}||boundDocument().primaryFreeTileInstance()!=order[1]||boundDocument().freeTilePaintMode()||hasCapture()||boundDocument().historyPosition()!=history||boundDocument().revision()!=revision||*boundDocument().freeTileCel().freeTiles!=before)throw std::runtime_error("Double-click selects one source-edit target without document history");
  if(!boundDocument().beginFreeTileInstanceFlags(true)||!boundDocument().previewFreeTileInstanceFlags({order[2]},true)||!boundDocument().commitFreeTilePlacement())throw std::runtime_error("Locked source entry fixture");notify();
  twice(2,28);verifyDoubleClick_=0;if(boundDocument().primaryFreeTileInstance()!=order[2])throw std::runtime_error("Locked instance properties must target its own row");boundDocument().undo();notify();
 }
 void smokeSelectionMaterial(){
  const auto v=paintViewport();auto surface=os::instance()->makeRgbaSurface(std::max(1,bounds().x2()+8),std::max(1,bounds().y2()+8));surface->clear();
  {ui::Graphics g(nullptr,surface,0,0);g.clipRect(v);for(const auto& border:selectionBorders()){const auto material=skin_.selectionMaterialBounds(border);UiPaintScale scale(g,{material.x%uiScale,material.y%uiScale});skin_.drawSelectionBorder(g,border,false);}}
  os::SurfaceLock lock(surface.get());int visible=0;for(int y=v.y;y<v.y2();++y)for(int x=v.x;x<v.x2();++x){const bool alpha=bool(surface->getPixel(x,y)>>24);if(alpha!=borderHit({x,y}))throw std::runtime_error("Free instance selection alpha/hit mismatch");visible+=alpha;}if(!visible)throw std::runtime_error("Free instance selection border missing");
 }
};
}
