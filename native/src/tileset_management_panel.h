#pragma once
#include "native_selection_interaction.h"
#include "document.h"
#include "free_tile_source_properties_dialog.h"
#include "native_widgets.h"
#include "canvas_renderer.h"
#include "os/system.h"
#include "os/surface.h"
#include "ui/message.h"
#include "ui/resize_event.h"
#include "ui/manager.h"
#include "ui/timer.h"
#include "ui/entry.h"
#include <map>
#include <limits>
#include <unordered_map>
#include <unordered_set>
namespace moon {
class TilesetPanel final:public ui::Widget {
 const PixelFont& font_;const Skin& skin_;const Skin& icons_;Document* doc_;PixelDropdown* sets_;std::array<PixelButton*,4> modes_{};std::vector<std::string> setIds_,freeLayerIds_;
 std::string displayedFreeLayer_;bool syncing_=false,showTileNumbers_=false;int scroll_=0;std::uint64_t identity_=0,revision_=0;
 struct ResourceView {
  std::size_t position=0;
  std::vector<std::string> ids;
  std::vector<std::optional<std::string>> sourceSlots,layout;
  std::unordered_map<std::string,std::size_t> tileIndex;
 };
 mutable std::unordered_map<std::string,ResourceView> resources_;
 mutable bool modelValid_=false;
 mutable std::uint64_t modelIdentity_=0,modelRevision_=0,modelMutation_=0,modelGeneration_=0;
 mutable std::string modelLayer_;
 mutable std::vector<std::string> modelSetIds_;
 mutable std::vector<std::u32string> modelSetNames_;
 mutable std::uint64_t indexBuilds_=0,layoutBuilds_=0,sourceCatalogBuilds_=0;
 using ImageKey=std::pair<std::string,std::string>;
 struct CachedImage {
  os::SurfaceRef surface;
  std::vector<Pixel> pixels;
  int width=0,height=0;
  std::uint64_t generation=0,used=0;
  std::size_t bytes=0;
 };
 std::map<ImageKey,CachedImage> images_;
 std::size_t imageBytes_=0;
 std::uint64_t imageClock_=0,imageUploads_=0;
 static constexpr std::size_t imageBudget_=16u*1024*1024,imageLimit_=1024;
 std::array<int,2> swatchSizes_{2,2};
 int cellSize()const{return std::array<int,5>{22,30,40,52,64}[swatchSizes_[freeActive()?1:0]];}
 int pitch()const{return cellSize()+2;} // User-confirmed 2px inter-component spacing.
 std::vector<std::string> selected_;std::string selectionSet_,anchor_;
 std::optional<gfx::Point> selectionPointer_;bool sourceDragRight_=true;
 enum class Gesture{None,PendingRange,Range,Move,SourcePending,SourceMove};Gesture gesture_=Gesture::None;
 gfx::Point start_,last_;std::size_t rangeStart_=0;std::string moveAnchor_;std::vector<std::optional<std::string>> preview_;std::vector<std::string> rangeBefore_;
 std::string sourceDragId_,sourceTargetId_,sourceDragLayer_,sourceDragFrame_;
 std::optional<std::size_t> rangeTarget_,moveTarget_;
 std::uint64_t rangeBuilds_=0,rangeVisits_=0,moveBuilds_=0;
 mutable std::vector<std::optional<std::string>> freeSlots_;
 mutable std::unordered_map<std::string,std::size_t> slotIndex_;
 mutable const void* slotLayout_=nullptr;
 mutable std::uint64_t slotGeneration_=0,previewGeneration_=0;
 mutable std::vector<std::string> borderSelection_;
 mutable bool borderValid_=false;
 mutable int borderColumns_=0;
 mutable gfx::Rect borderCells_;
 mutable std::uint64_t selectionBuilds_=0;
 struct FreeSourceView {std::string id,tilesetId,tileId;};
 mutable std::vector<FreeSourceView> freeCatalog_;
 void ensureModel()const {
  const auto& d=boundDocument();
  if(modelValid_&&modelIdentity_==d.identity()&&modelRevision_==d.revision()&&modelMutation_==d.contentMutationRevision()&&modelLayer_==d.layer().id)return;
  modelValid_=false;
  const auto& state=d.timeline().state();
  if(modelIdentity_!=d.identity())resources_.clear();
  std::unordered_set<std::string> present;
  for(std::size_t i=0;i<state.tilesets.size();++i){
   const auto& t=state.tilesets[i];present.insert(t.id);
   auto [it,inserted]=resources_.try_emplace(t.id);auto& view=it->second;view.position=i;
   const bool idsChanged=inserted||view.ids!=t.tileIds;
   if(idsChanged){
    std::unordered_map<std::string,std::size_t> index;index.reserve(t.tileIds.size());
    for(std::size_t n=0;n<t.tileIds.size();++n)index.emplace(t.tileIds[n],n);
    view.tileIndex=std::move(index);++indexBuilds_;
   }
   if(idsChanged||view.sourceSlots!=t.tileSlots){
    auto layout=tiles::normalizedSlots(t);
    view.ids=t.tileIds;view.sourceSlots=t.tileSlots;view.layout=std::move(layout);++layoutBuilds_;
   }
  }
  for(auto it=resources_.begin();it!=resources_.end();)if(!present.count(it->first))it=resources_.erase(it);else ++it;
  freeCatalog_.clear();freeSlots_.clear();
  if(freeActive()){
   const auto& data=*d.layer().freeTiles;
   auto append=[&](const std::string& id,const std::string& set,const std::string& tile){freeCatalog_.push_back({id,set,tile});freeSlots_.emplace_back(id);};
   if(!data.sources.empty()){
    for(const auto& source:data.sources){auto found=resources_.find(source.tilesetId);if(found!=resources_.end()&&!found->second.ids.empty())append(source.id,source.tilesetId,found->second.ids.front());}
   }else if(auto found=resources_.find(data.legacyTilesetId);found!=resources_.end())for(const auto& id:found->second.ids)append(id,found->first,id);
   ++sourceCatalogBuilds_;
  }
  modelSetIds_.clear();modelSetNames_.clear();std::unordered_set<std::string> listed;
  for(const auto& layer:state.layers)if(layer.kind=="tilemap"&&listed.insert(layer.tilemapTilesetId).second){
   auto found=resources_.find(layer.tilemapTilesetId);
   if(found!=resources_.end()){modelSetIds_.push_back(found->first);modelSetNames_.push_back(state.tilesets[found->second.position].name);}
  }
  modelIdentity_=d.identity();modelRevision_=d.revision();modelMutation_=d.contentMutationRevision();modelLayer_=d.layer().id;
  ++modelGeneration_;slotLayout_=nullptr;borderValid_=false;modelValid_=true;
 }
 const tiles::Tileset* resource(const std::string& id)const {
  ensureModel();auto found=resources_.find(id);
  return found==resources_.end()?nullptr:&boundDocument().timeline().state().tilesets[found->second.position];
 }
 void clearImages(){images_.clear();imageBytes_=0;}
 os::SurfaceRef tileImage(const tiles::Tileset& t,const std::string& id){
  ensureModel();const auto view=resources_.find(t.id);if(view==resources_.end())return {};
  const auto index=view->second.tileIndex.find(id);if(index==view->second.tileIndex.end())return {};
  const ImageKey key{t.id,id};auto found=images_.find(key);
  if(found!=images_.end()){
   auto& cached=found->second;cached.used=++imageClock_;
   if(cached.generation==modelGeneration_)return cached.surface;
   bool equal=cached.width==t.tileWidth&&cached.height==t.tileHeight;
   for(int y=0;equal&&y<t.tileHeight;++y){
    const auto offset=(index->second/t.columns*t.tileHeight+y)*t.columns*t.tileWidth+index->second%t.columns*t.tileWidth;
    equal=std::equal(cached.pixels.begin()+std::size_t(y)*t.tileWidth,cached.pixels.begin()+std::size_t(y+1)*t.tileWidth,t.pixels.begin()+offset);
   }
   if(equal){cached.generation=modelGeneration_;return cached.surface;}
  }
  auto pixels=tiles::readTile(t,index->second);auto surface=os::instance()->makeRgbaSurface(t.tileWidth,t.tileHeight);if(!surface)return {};
  uploadRgbaRegion(*surface,pixels.data(),t.tileWidth,t.tileHeight,t.tileWidth);++imageUploads_;
  if(found!=images_.end()){imageBytes_-=found->second.bytes;images_.erase(found);}
  const auto bytes=(pixels.capacity()+std::size_t(t.tileWidth)*t.tileHeight)*sizeof(Pixel);
  if(bytes<=imageBudget_){
   while(!images_.empty()&&(imageBytes_+bytes>imageBudget_||images_.size()>=imageLimit_)){
    auto oldest=std::min_element(images_.begin(),images_.end(),[](const auto& a,const auto& b){return a.second.used<b.second.used;});
    imageBytes_-=oldest->second.bytes;images_.erase(oldest);
   }
   images_.emplace(key,CachedImage{surface,std::move(pixels),t.tileWidth,t.tileHeight,modelGeneration_,++imageClock_,bytes});imageBytes_+=bytes;
  }
  return surface;
 }
 bool freeActive()const{return boundDocument().layer().kind=="free-tile"&&boundDocument().layer().freeTiles.has_value();}
 const std::vector<FreeSourceView>& freeSources()const{ensureModel();return freeCatalog_;}
 const tiles::Tileset* current()const{ensureModel();if(freeActive()){const auto& catalog=freeSources();if(catalog.empty())return nullptr;auto source=std::find_if(catalog.begin(),catalog.end(),[&](const auto& v){return v.tilesetId==boundDocument().tileSelection().tilesetId;});return resource(source==catalog.end()?catalog.front().tilesetId:source->tilesetId);}const auto index=sets_->selectedIndex();return index<0||std::size_t(index)>=setIds_.size()?nullptr:resource(setIds_[index]);}
 struct Grid final:ui::Widget {
  TilesetPanel& p;ui::Timer hold{360,this};
  Grid(TilesetPanel& panel):ui::Widget(ui::kGenericWidget),p(panel){bindSelectionCursor(*this,[this](gfx::Point at){return isEnabled()&&(p.gesture_==Gesture::Move||p.gesture_==Gesture::SourcePending||p.gesture_==Gesture::SourceMove||p.borderHit(at));});setTransparent(true);setFocusStop(true);hold.Tick.connect([this]{hold.stop();if(p.gesture_==Gesture::PendingRange&&hasCapture()){p.gesture_=Gesture::Range;p.updateRange(p.last_);}});}
  void onPaint(ui::PaintEvent& ev)override{p.paintGrid(*ev.graphics(),clientBounds());}
  bool onProcessMessage(ui::Message* msg)override{if(p.handleCommand(msg))return true;if(auto m=dynamic_cast<ui::MouseMessage*>(msg)){if(msg->type()==ui::kMouseMoveMessage||msg->type()==ui::kMouseLeaveMessage){const bool old=p.selectionPointer_&&p.borderHit(*p.selectionPointer_);p.selectionPointer_=msg->type()==ui::kMouseLeaveMessage?std::nullopt:std::optional<gfx::Point>{m->position()};if(old!=bool(p.selectionPointer_&&p.borderHit(*p.selectionPointer_)))invalidate();}if(msg->type()==ui::kMouseWheelMessage){const auto delta=m->wheelDelta();if(m->ctrlPressed()||m->cmdPressed()){const int step=std::abs(delta.y)>=std::abs(delta.x)?delta.y:delta.x;if(step)p.setSwatchSize(p.swatchSizeIndex(p.freeActive())+(step<0?1:-1));return true;}p.cancelGesture();p.scroll_=std::max(0,p.scroll_+delta.y);p.clampScroll();invalidate();return true;}if(msg->type()==ui::kDoubleClickMessage&&m->left()&&isEnabled()&&p.freeActive()){if(auto id=p.sourceAt(m->position()))p.showSourceProperties(*id);return true;}if(msg->type()==ui::kMouseDownMessage){if(!isEnabled())return true;requestFocus();return p.pointerDown(*m);}if(msg->type()==ui::kMouseMoveMessage)return p.pointerMove(*m);if(msg->type()==ui::kMouseUpMessage)return p.pointerUp(*m);}return ui::Widget::onProcessMessage(msg);}
 };Grid* grid_;
 PixelScrollBar* scrollbar_=nullptr;
 static constexpr int gridInset=UiSpacing::related;
 gfx::Point slotOrigin()const{return grid_->bounds().origin()+gfx::Point(gridInset*uiScale,gridInset*uiScale);}
 int columnsFor(int width)const{return std::max(1,(width/uiScale-2*gridInset+UiSpacing::related)/pitch());}
 int columns()const{return columnsFor(grid_->bounds().w);}
 int pageRows()const{return std::max(1,(grid_->bounds().h/uiScale-2*gridInset+UiSpacing::related)/pitch());}
 int totalRows(int columns)const{return int((slots().size()+columns-1)/columns);}
 void layoutGrid(gfx::Rect area){
  const int page=std::max(1,(area.h/uiScale-2*gridInset+UiSpacing::related)/pitch());
  const bool overflow=totalRows(columnsFor(area.w))>page;
  const int width=std::min(area.w,7*uiScale);
  if(overflow)area.w-=width;
  if(grid_->bounds()!=area)grid_->setBounds(area);
  scrollbar_->setDockBounds({area.x2(),area.y,width,area.h});
  scrollbar_->setVisible(overflow);
  clampScroll();
 }
 const std::vector<std::optional<std::string>>& slots()const{ensureModel();if(freeActive())return freeSlots_;auto t=current();if(!t){static const std::vector<std::optional<std::string>> empty;return empty;}return gesture_==Gesture::Move&&!preview_.empty()?preview_:resources_.at(t->id).layout;}
 const std::unordered_map<std::string,std::size_t>& slotIndex()const {
  const auto& layout=slots();const auto generation=gesture_==Gesture::Move?previewGeneration_:modelGeneration_;
  if(slotLayout_!=&layout||slotGeneration_!=generation){
   std::unordered_map<std::string,std::size_t> next;next.reserve(layout.size());
   for(std::size_t i=0;i<layout.size();++i)if(layout[i])next.emplace(*layout[i],i);
   slotIndex_=std::move(next);slotLayout_=&layout;slotGeneration_=generation;borderValid_=false;
  }
  return slotIndex_;
 }
 void clampScroll(){
  const int rows=totalRows(columns()),page=pageRows();
  scroll_=std::clamp(scroll_,0,std::max(0,rows-page));
  scrollbar_->configure(rows,page,scroll_);
 }
 std::optional<std::size_t> slotAt(gfx::Point p,bool clamp=false)const{const auto b=grid_->bounds();const auto origin=slotOrigin();if(!clamp&&(!b.contains(p)||p.x<origin.x||p.y<origin.y))return {};const auto delta=p-origin;int x=delta.x/uiScale,y=delta.y/uiScale;if(clamp){x=std::clamp(x,0,std::max(0,b.w/uiScale-1));y=std::clamp(y,0,std::max(0,b.h/uiScale-1));}if(x<0||y<0||x/pitch()>=columns())return {};const auto index=std::size_t(scroll_+y/pitch())*columns()+x/pitch();return index<tiles::MaxLayoutSlots?std::optional<std::size_t>(index):std::nullopt;}
 std::optional<std::string> sourceAt(gfx::Point point)const{const auto offset=point-slotOrigin();if(!grid_->bounds().contains(point)||offset.x<0||offset.y<0||offset.x%(pitch()*uiScale)>=cellSize()*uiScale||offset.y%(pitch()*uiScale)>=cellSize()*uiScale)return {};return idAt(point);}
 std::optional<std::string> idAt(gfx::Point point)const{const auto at=slotAt(point);const auto& layout=slots();return at&&*at<layout.size()?layout[*at]:std::nullopt;}
 bool isSelected(const std::string& id)const{return std::find(selected_.begin(),selected_.end(),id)!=selected_.end();}
 gfx::Rect selectionBorder()const {
  const auto& indexes=slotIndex();const int cols=columns();
  if(freeActive()){
   const auto& roles=boundDocument().tileSelection();
   for(const auto& source:freeSources())if(source.tilesetId==roles.tilesetId&&source.tileId==roles.primary){
    const auto position=indexes.find(source.id);
    if(position==indexes.end())return {};
    const auto index=int(position->second);
    return uiDisplayRect({(index%cols)*pitch(),(index/cols-scroll_)*pitch(),cellSize(),cellSize()},slotOrigin());
   }
   return {};
  }
  if(!borderValid_||borderColumns_!=cols||borderSelection_!=selected_){
   int minX=cols,minY=std::numeric_limits<int>::max(),maxX=-1,maxY=-1;
   for(const auto& id:selected_){auto found=indexes.find(id);if(found==indexes.end())continue;const int x=int(found->second%cols),y=int(found->second/cols);minX=std::min(minX,x);maxX=std::max(maxX,x);minY=std::min(minY,y);maxY=std::max(maxY,y);}
   borderCells_=maxX<0?gfx::Rect():gfx::Rect(minX,minY,maxX-minX+1,maxY-minY+1);
   borderColumns_=cols;borderSelection_=selected_;borderValid_=true;++selectionBuilds_;
  }
  if(borderCells_.isEmpty())return {};
  return uiDisplayRect({borderCells_.x*pitch(),(borderCells_.y-scroll_)*pitch(),(borderCells_.w-1)*pitch()+cellSize(),(borderCells_.h-1)*pitch()+cellSize()},slotOrigin());
 }
 bool borderHit(gfx::Point display)const{const auto border=selectionBorder();return !border.isEmpty()&&grid_->bounds().contains(display)&&skin_.selectionContains(skin_.selectionMaterialBounds(border),display);}
 void paintSelection(ui::Graphics& local){const auto border=selectionBorder();if(border.isEmpty())return;const auto clip=local.getClipBounds().offset(grid_->bounds().origin());ui::Graphics physical(local.display(),base::AddRef(local.getInternalSurface()),0,0);physical.saveClip();physical.clipRect(clip);physical.clipRect(grid_->bounds());{const auto material=skin_.selectionMaterialBounds(border);UiPaintScale scale(physical,{material.x%uiScale,material.y%uiScale});skin_.drawSelectionBorder(physical,border,selectionPointer_&&borderHit(*selectionPointer_));}physical.restoreClip();}
 void cancelGesture(bool restoreRange=true){if(restoreRange&&gesture_==Gesture::Range)selected_=rangeBefore_;grid_->hold.stop();gesture_=Gesture::None;sourceDragId_.clear();sourceTargetId_.clear();sourceDragLayer_.clear();sourceDragFrame_.clear();preview_.clear();++previewGeneration_;rangeTarget_.reset();moveTarget_.reset();rangeBefore_.clear();if(grid_->hasCapture())grid_->releaseMouse();grid_->invalidate();}
 void selectRectangle(std::size_t a,std::size_t b){
  if(!current())return;const auto& layout=slots();const auto cols=std::size_t(columns());
  const auto left=std::min(a%cols,b%cols),right=std::max(a%cols,b%cols),top=std::min(a/cols,b/cols),bottom=std::max(a/cols,b/cols);
  selected_.clear();++rangeBuilds_;
  if(!layout.empty())for(std::size_t row=top;row<=std::min(bottom,(layout.size()-1)/cols);++row)for(std::size_t col=left;col<=right;++col){const auto i=row*cols+col;++rangeVisits_;if(i<layout.size()&&layout[i])selected_.push_back(*layout[i]);}
  grid_->invalidate();
 }
 void updateRange(gfx::Point point){if(auto at=slotAt(point,true);at&&at!=rangeTarget_){selectRectangle(rangeStart_,*at);rangeTarget_=at;}}
 std::string nearestAnchor(gfx::Point point)const{const auto& indexes=slotIndex();double nearest=std::numeric_limits<double>::max();std::size_t nearestIndex=std::numeric_limits<std::size_t>::max();std::string id;for(const auto& selected:selected_){auto found=indexes.find(selected);if(found==indexes.end())continue;const auto i=found->second;const auto center=uiDisplayRect({int(i%columns())*pitch(),(int(i/columns())-scroll_)*pitch(),cellSize(),cellSize()},slotOrigin()).center();const double dx=center.x-point.x,dy=center.y-point.y,d=dx*dx+dy*dy;if(d<nearest||(d==nearest&&i<nearestIndex)){nearest=d;nearestIndex=i;id=selected;}}return id;}
 void buildSourceContext(PixelMenu& menu,const std::string& id){
  auto language=sourceLanguage?sourceLanguage():nullptr;auto properties=new PixelMenuItem(font_,skin_,language?language->text.at(U"freeTiles.sourceProperties")[std::clamp(language->locale,0,8)]:U"源瓦片属性");properties->iconSkin=&icons_;properties->icon="properties";properties->setEnabled(canAddSource());const auto propertyIdentity=boundDocument().identity();properties->Click.connect([this,id,propertyIdentity]{if(boundDocument().identity()==propertyIdentity)showSourceProperties(id);});menu.addChild(properties);menu.addChild(new PixelMenuSeparator(skin_));
  auto remove=new PixelMenuItem(font_,skin_,U"删除瓦片");remove->iconSkin=&icons_;remove->icon="delete";remove->setEnabled(canDelete());const auto identity=boundDocument().identity();remove->Click.connect([this,id,identity]{if(boundDocument().identity()==identity&&boundDocument().deleteFreeTileSource(id)){if(changed)changed();sync();}});menu.addChild(remove);
 }
 bool pointerDown(ui::MouseMessage& m){auto t=current();if(!t)return true;cancelGesture();if(freeActive()){const auto clicked=sourceAt(m.position());if(!clicked)return true;const auto& catalog=freeSources();auto found=std::find_if(catalog.begin(),catalog.end(),[&](const auto& v){return v.id==*clicked;});if(found==catalog.end()||!(m.left()||m.right()))return true;const auto source=*found;const auto sourceId=source.id;const bool selectedSource=boundDocument().tileSelection().tilesetId==source.tilesetId;if(selectionDragIntent(m.left(),m.right(),m.shiftPressed()||m.ctrlPressed()||m.cmdPressed(),borderHit(m.position()),selectedSource)){sourceDragRight_=m.right();gesture_=Gesture::SourcePending;sourceDragId_=sourceTargetId_=sourceId;sourceDragLayer_=boundDocument().layer().id;sourceDragFrame_=boundDocument().frame().id;start_=last_=m.position();grid_->captureMouse();return true;}boundDocument().setSelectedTile(source.tilesetId,source.tileId);if(m.left())boundDocument().setFreeTilePaintMode(true);selected_={sourceId};anchor_=sourceId;if(changed)changed();sync();if(m.right()){PixelMenu menu(skin_);buildSourceContext(menu,sourceId);menu.showPopup(m.position(),display());grid_->requestFocus();}return true;}selectionSet_=t->id;start_=last_=m.position();const bool modifier=m.shiftPressed()||m.ctrlPressed()||m.cmdPressed();const auto clicked=idAt(start_);const bool move=selectionDragIntent(m.left(),m.right(),modifier,borderHit(start_),selectionBorder().contains(start_));
  if(move){gesture_=Gesture::Move;moveAnchor_=nearestAnchor(start_);preview_=resources_.at(t->id).layout;++previewGeneration_;moveTarget_.reset();grid_->captureMouse();return true;}
  if(m.right()){if(clicked){boundDocument().setSelectedTile(t->id,*clicked,true);boundDocument().setTilemapMode(tiles::Mode::Paint);if(changed)changed();sync();}return true;}
  if(!m.left())return true;
  if(clicked){boundDocument().setSelectedTile(t->id,*clicked);boundDocument().setTilemapMode(tiles::Mode::Paint);}
  auto at=slotAt(start_);if(m.shiftPressed()&&clicked&&at){const auto& indexes=slotIndex();const auto origin=indexes.find(anchor_);selectRectangle(origin==indexes.end()?*at:origin->second,*at);anchor_=*clicked;}
  else if((m.ctrlPressed()||m.cmdPressed())&&clicked){if(isSelected(*clicked)){selected_.erase(std::remove(selected_.begin(),selected_.end(),*clicked),selected_.end());anchor_=selected_.empty()?std::string():selected_.back();}else{selected_.push_back(*clicked);anchor_=*clicked;}}
  else{selected_.clear();anchor_.clear();if(clicked){selected_.push_back(*clicked);anchor_=*clicked;}}
  if(!modifier&&at){rangeStart_=*at;rangeBefore_=selected_;gesture_=Gesture::PendingRange;grid_->captureMouse();grid_->hold.start();}
  if(changed)changed();sync();grid_->invalidate();return true;
 }
 bool pointerMove(ui::MouseMessage& m){if(gesture_==Gesture::None)return false;if(!grid_->hasCapture()||!grid_->isVisible()||!grid_->isEnabled()){cancelGesture();return true;}last_=m.position();if(gesture_==Gesture::SourcePending||gesture_==Gesture::SourceMove){
   if(!freeActive()||boundDocument().active()||identity_!=boundDocument().identity()||revision_!=boundDocument().revision()||sourceDragLayer_!=boundDocument().layer().id||sourceDragFrame_!=boundDocument().frame().id){cancelGesture();return true;}
   const double dx=double(last_.x)-start_.x,dy=double(last_.y)-start_.y;if(m.type()==ui::kMouseMoveMessage&&dx*dx+dy*dy>=9.0*uiScale*uiScale){gesture_=Gesture::SourceMove;if(auto target=sourceAt(last_))sourceTargetId_=*target;grid_->invalidate();}return true;
  }if(gesture_==Gesture::Range)updateRange(last_);else if(gesture_==Gesture::Move&&(std::abs(last_.x-start_.x)>=uiScale||std::abs(last_.y-start_.y)>=uiScale)){if(auto t=current())if(auto target=slotAt(last_,true);target&&target!=moveTarget_){auto next=tiles::repositionSlots(resources_.at(t->id).layout,selected_,*target,moveAnchor_,columns());moveTarget_=target;++moveBuilds_;if(next!=preview_){preview_=std::move(next);++previewGeneration_;grid_->invalidate();}}}return true;}
 bool pointerUp(ui::MouseMessage& m){if(gesture_==Gesture::None)return false;
  if(gesture_==Gesture::SourcePending||gesture_==Gesture::SourceMove){if(m.button()==ui::kButtonNone){cancelGesture();return true;}if(m.button()!=(sourceDragRight_?ui::kButtonRight:ui::kButtonLeft))return true;pointerMove(m);if(gesture_==Gesture::None)return true;const bool moved=gesture_==Gesture::SourceMove;const auto id=sourceDragId_,target=sourceTargetId_;cancelGesture();if(moved){if(boundDocument().reorderFreeTileSource(id,target)){if(changed)changed();sync();}}else if(m.right()){PixelMenu menu(skin_);buildSourceContext(menu,id);menu.showPopup(m.position(),display());grid_->requestFocus();}return true;}
  pointerMove(m);if(gesture_==Gesture::None)return true;if(gesture_==Gesture::Range){auto lastId=idAt(last_);anchor_=lastId?*lastId:(selected_.empty()?std::string():selected_.back());}const bool move=gesture_==Gesture::Move;const auto next=preview_;const auto id=selectedTilesetId();cancelGesture(false);if(move&&!next.empty()&&boundDocument().setTilesetTileSlots(id,next)){if(changed)changed();sync();}return true;}
 void paintSwatch(ui::Graphics& g,gfx::Rect cell,const tiles::Tileset& set,const std::string& id){
  constexpr int checkerSize=4;
  auto preview=cell;
  preview.shrink(UiSpacing::sharedBorder);
  g.fillRect(skin_["timelineGrid"],cell);
  g.fillRect(skin_["checkerA"],preview);
  for(int y=0;y<preview.h;y+=checkerSize)
   for(int x=((y/checkerSize)%2==0?checkerSize:0);x<preview.w;x+=2*checkerSize)
    g.fillRect(skin_["checkerB"],{preview.x+x,preview.y+y,std::min(checkerSize,preview.w-x),std::min(checkerSize,preview.h-y)});
  if(auto image=tileImage(set,id)){
   const double zoom=std::min(double(preview.w)/set.tileWidth,double(preview.h)/set.tileHeight);
   const int width=std::max(1,int(set.tileWidth*zoom)),height=std::max(1,int(set.tileHeight*zoom));
   ui::Paint paint;
   paint.blendMode(os::BlendMode::SrcOver);
   g.drawSurface(image.get(),{0,0,set.tileWidth,set.tileHeight},
     {preview.x+(preview.w-width)/2,preview.y+(preview.h-height)/2,width,height},
     os::Sampling(os::Sampling::Filter::Nearest),&paint);
  }
 }
 void syncFree(){
  syncing_=true;
  const auto& doc=boundDocument();
  const bool changedLayer=displayedFreeLayer_!=doc.layer().id||identity_!=doc.identity();
  if(changedLayer||revision_!=doc.revision()){
   cancelGesture();
   if(identity_!=doc.identity())clearImages();
   selected_.clear();
   anchor_.clear();
   identity_=doc.identity();
   revision_=doc.revision();
  }
  if(changedLayer)scroll_=0;
  displayedFreeLayer_=doc.layer().id;

  std::vector<std::u32string> names;
  int layerIndex=-1;
  freeLayerIds_.clear();
  for(const auto& layer:doc.timeline().state().layers){
   if(layer.kind!="free-tile")continue;
   if(layer.id==doc.layer().id)layerIndex=int(names.size());
   freeLayerIds_.push_back(layer.id);
   names.push_back(layer.name);
  }
  sets_->setOptions(std::move(names));
  sets_->setSelectedIndex(layerIndex);
  sets_->setEnabled(!doc.active()&&!freeLayerIds_.empty());

  const auto& sources=freeSources();
  if(!doc.active()&&!sources.empty()&&
     std::none_of(sources.begin(),sources.end(),[&](const auto& source){return source.tilesetId==doc.tileSelection().tilesetId;})){
   boundDocument().setSelectedTile(sources.front().tilesetId,sources.front().tileId);
  }
  for(int i=0;i<3;++i)modes_[i]->setVisible(i==0);
  modes_[0]->active=!doc.freeTilePaintMode();
  modes_[3]->active=doc.freeTilePaintMode();
  modes_[0]->setEnabled(!doc.active()&&!sources.empty());
  modes_[3]->setEnabled(!doc.active()&&!sources.empty());
  layoutPanel();
  grid_->setEnabled(!doc.active());
  clampScroll();
  syncing_=false;
  grid_->invalidate();
 }
 void paintGrid(ui::Graphics& g,gfx::Rect physical){
  const auto& layout=slots();
  const auto& roles=boundDocument().tileSelection();
  const bool free=freeActive();
  {
   UiPaintScale scale(g);
   const auto area=uiLogical(physical);
   skin_.draw(g,"panel_content",area);
   if(layout.empty()){
    const std::u32string label=free?U"暂无源瓦片":U"暂无瓦片集";
    g.saveClip();
    g.clipRect(area);
    font_.draw(g,label,area.x+std::max(0,(area.w-font_.measure(label))/2),area.y+std::max(0,(area.h-10)/2),skin_["muted"]);
    g.restoreClip();
    return;
   }
   const auto* selectedSet=current();
   const auto& sources=freeSources();
   const int cols=columns(),size=cellSize();
   for(int row=0;row<=pageRows();++row)for(int col=0;col<cols;++col){
    const auto index=std::size_t(row+scroll_)*cols+col;
    if(index>=layout.size()||!layout[index])continue;
    const auto* set=free?resource(sources[index].tilesetId):selectedSet;
    if(!set)continue;
    const auto& id=free?sources[index].tileId:*layout[index];
    const gfx::Rect cell(area.x+gridInset+col*pitch(),area.y+gridInset+row*pitch(),size,size);
    paintSwatch(g,cell,*set,id);
    if(showTileNumbers_){
     const auto number=std::to_string(free?index:resources_.at(set->id).tileIndex.at(id));
     const std::u32string label(number.begin(),number.end());
     const auto ink=font_.inkBounds(label);
     const int padding=UiSpacing::related;
     const int width=ink.w+2*padding,height=ink.h+2*padding;
     const gfx::Rect badge(cell.x2()-padding-width,cell.y2()-padding-height,width,height);
     g.saveClip();
     g.clipRect({cell.x+padding,cell.y+padding,cell.w-2*padding,cell.h-2*padding});
     g.fillRect(skin_["panel"],badge);
     font_.draw(g,label,badge.x+padding-ink.x,badge.y+padding-ink.y,skin_["text"]);
     g.restoreClip();
    }
    if(!free&&roles.tilesetId==set->id){
     if(roles.primary==id)g.drawRect(skin_["accent"],cell);
     else if(roles.secondary==id)g.drawRect(skin_["muted"],cell);
    }
    if(free&&gesture_==Gesture::SourceMove&&sourceTargetId_==*layout[index])g.drawRect(skin_["accent"],cell);
   }
  }
  paintSelection(g);
 }

public:
 void smokePerformance();
 void smokeSourceProperties(){
  auto require=[](bool ok,const char* text){if(!ok)throw std::runtime_error(text);};const auto before=boundDocument().layer().freeTiles->sources;const bool paint=boundDocument().freeTilePaintMode();const auto history=boundDocument().historyPosition();
  if(sourceLanguage){auto original=sourceLanguage;auto language=original();if(language){for(int locale=0;locale<9;++locale){auto translated=std::make_shared<PreferencesLanguage>();translated->text=language->text;translated->locale=locale;sourceLanguage=[translated]{return translated;};showSourceProperties(before.front().id,4);require(boundDocument().historyPosition()==history&&boundDocument().layer().freeTiles->sources==before,"Localized source property no-op history");}sourceLanguage=original;}}
  for(int close=0;close<4;++close){sourcePropertiesVerify=close;const auto savedStorage=sourceColorStorage;sourceColorStorage=std::filesystem::path("source-color-smoke-size.txt");
   if(close==0){PixelMenu menu(skin_);buildSourceContext(menu,before.front().id);auto item=dynamic_cast<PixelMenuItem*>(*menu.children().begin());require(item&&item->icon=="properties"&&item->isEnabled(),"Source context properties enabled");item->Click();}
   else if(close==1){const auto point=slotOrigin();require(sourceAt(point)==std::optional<std::string>{before.front().id},"Source double-click fixture hits first visible source");ui::MouseMessage twice(ui::kDoubleClickMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,point);grid_->onProcessMessage(&twice);}
   else showSourceProperties(before.front().id);
   sourceColorStorage=savedStorage;sourcePropertiesVerify=-1;
   require(!boundDocument().active()&&boundDocument().freeTilePaintMode()==paint,"Source popup close ends transaction and preserves mode");
   if(close==3)require(boundDocument().historyPosition()==history&&boundDocument().layer().freeTiles->sources==before,"Untouched source popup does not add history");
   else {const auto source=boundDocument().layer().freeTiles->sources.front();require(boundDocument().historyPosition()==history+1&&source.name=="Shared source"&&source.visible==!before.front().visible&&source.locked==!before.front().locked&&!source.displayColor,("Source UI close="+std::to_string(close)+" history="+std::to_string(boundDocument().historyPosition())+" expected="+std::to_string(history+1)+" name="+source.name+" visible="+std::to_string(source.visible)+" beforeVisible="+std::to_string(before.front().visible)+" locked="+std::to_string(source.locked)+" beforeLocked="+std::to_string(before.front().locked)+" color="+std::to_string(bool(source.displayColor))).c_str());boundDocument().undo();if(changed)changed();sync();require(boundDocument().layer().freeTiles->sources==before,"Source popup undo restores original metadata");}
  }
 }
 void smokeSwatchSizing(){
  auto require=[](bool ok,const char* text){if(!ok)throw std::runtime_error(text);};
  const auto sizes=swatchSizes_;const auto savedBounds=bounds();const auto savedSelection=selected_;const auto savedAnchor=anchor_;const int savedScroll=scroll_;const auto savedCallback=swatchSizeChanged;int writes=0;
  const auto history=boundDocument().historyPosition(),revision=boundDocument().revision();const auto pixels=boundDocument().canvasPixels();const auto roles=boundDocument().tileSelection();const bool free=freeActive();
  swatchSizeChanged=[&](bool kind,int index){require(kind==free&&index>=0&&index<5,"Correct swatch preference key and range");++writes;};setVisible(true);setBounds({23,31,336,300});sync();
  auto wheel=[&](gfx::Point delta,ui::KeyModifiers modifiers){ui::MouseMessage m(ui::kMouseWheelMessage,os::PointerType::Mouse,ui::kButtonNone,modifiers,grid_->bounds().center(),delta);grid_->onProcessMessage(&m);};
  for(int n=0;n<5;++n){setSwatchSize(n);require(cellSize()==std::array<int,5>{22,30,40,52,64}[n],"Legacy swatch size");const auto origin=slotOrigin();require(slotAt(origin+gfx::Point(cellSize()/2*uiScale,cellSize()/2*uiScale))==std::optional<std::size_t>{std::size_t(scroll_)*columns()},"Scaled tile hit matches layout");if(free)require(!sourceAt(origin+gfx::Point((cellSize()+1)*uiScale,cellSize()/2*uiScale)),"Resized source gap stays noninteractive");
   selected_={slots().front().value()};const auto box=grid_->bounds();auto surface=os::instance()->makeRgbaSurface(box.x2()+8,box.y2()+8);surface->clear();{ui::Graphics g(nullptr,surface,box.x,box.y);g.clipRect({0,0,box.w,box.h});paintSelection(g);}const auto area=skin_.selectionMaterialBounds(selectionBorder())&box;os::SurfaceLock lock(surface.get());int hits=0;for(int y=area.y;y<area.y2();++y)for(int x=area.x;x<area.x2();++x){const bool alpha=bool(surface->getPixel(x,y)>>24);require(alpha==borderHit({x,y}),"Resized tile selection rendered alpha and hit agree");hits+=alpha;}require(hits>0,"Resized selection has visible edge");
  }
  const int atMaximum=writes;wheel({0,-5},ui::kKeyCtrlModifier);require(swatchSizeIndex(free)==4&&writes==atMaximum,"Maximum swatch wheel does not write preference");
  wheel({0,1},ui::kKeyCtrlModifier);require(swatchSizeIndex(free)==3,"Ctrl wheel shrinks one step");wheel({-8,1},ui::kKeyCtrlModifier);require(swatchSizeIndex(free)==4,"Dominant horizontal wheel grows one step");wheel({0,0},ui::kKeyCtrlModifier);require(swatchSizeIndex(free)==4,"Zero wheel unchanged");setSwatchSize(0);const int atMinimum=writes;wheel({0,1},ui::kKeyCmdModifier);require(swatchSizeIndex(free)==0&&writes==atMinimum,"Meta wheel clamps at minimum");wheel({0,-1},ui::kKeyCmdModifier);require(swatchSizeIndex(free)==1,"Meta wheel grows one step");wheel({0,1},ui::kKeyNoneModifier);require(swatchSizeIndex(free)==1,"Plain wheel scrolls without resize");
  require(swatchSizeIndex(!free)==sizes[free?0:1],"Other tile kind preference independent");require(boundDocument().historyPosition()==history&&boundDocument().revision()==revision&&boundDocument().canvasPixels()==pixels&&boundDocument().tileSelection().tilesetId==roles.tilesetId&&boundDocument().tileSelection().primary==roles.primary&&boundDocument().tileSelection().secondary==roles.secondary&&boundDocument().freeTilePaintMode()==roles.freePaint,"Swatch resize preserves document history pixels roles and mode");
  swatchSizes_=sizes;swatchSizeChanged=savedCallback;selected_=savedSelection;anchor_=savedAnchor;scroll_=savedScroll;setBounds(savedBounds);sync();
 }
 void smokeSourceReordering(){
  auto require=[](bool ok,const char* text){if(!ok)throw std::runtime_error(text);};
  require(freeActive()&&!freeSources().empty(),"Source reorder UI fixture");const auto savedBounds=bounds();const auto savedChanged=changed;const auto history=boundDocument().historyPosition();const auto savedLayer=boundDocument().layer().id,savedFrame=boundDocument().frame().id;const bool paint=boundDocument().freeTilePaintMode();changed={};
  require(boundDocument().addFreeTileSource()&&boundDocument().addFreeTileSource(),"Source reorder UI create resources");setVisible(true);setBounds({23,31,336,300});sync();const auto before=boundDocument().layer().freeTiles->sources;const auto catalog=freeSources();boundDocument().setFreeTilePaintMode(true);boundDocument().setSelectedTile(catalog[0].tilesetId,catalog[0].tileId);boundDocument().setFreeTilePaintMode(false);const auto baseline=boundDocument().historyPosition();
  auto point=[&](int index){return uiDisplayRect({index%columns()*pitch(),(index/columns()-scroll_)*pitch(),cellSize(),cellSize()},slotOrigin()).center();};
  auto send=[&](ui::MessageType type,gfx::Point at){ui::MouseMessage message(type,os::PointerType::Mouse,ui::kButtonRight,ui::kKeyNoneModifier,at);return grid_->onProcessMessage(&message);};
  auto escape=[&]{ui::KeyMessage key(ui::kKeyDownMessage,ui::kKeyEsc,ui::kKeyNoneModifier,0,0);handleCommand(&key);};
  send(ui::kMouseDownMessage,point(0));require(gesture_==Gesture::SourcePending&&grid_->hasCapture(),"Right down on selected source starts captured reorder");send(ui::kMouseMoveMessage,point(2));require(gesture_==Gesture::SourceMove&&sourceTargetId_==catalog[2].id&&boundDocument().layer().freeTiles->sources==before&&boundDocument().historyPosition()==baseline,"Source drag only previews target without document mutation");send(ui::kMouseUpMessage,point(2));require(boundDocument().layer().freeTiles->sources[2].id==catalog[0].id&&boundDocument().historyPosition()==baseline+1&&!grid_->hasCapture()&&!boundDocument().freeTilePaintMode(),"Actual right drag commits exactly one source reorder and preserves Edit");boundDocument().undo();sync();require(boundDocument().layer().freeTiles->sources==before,"Source drag undo restores order");
  send(ui::kMouseDownMessage,point(0));send(ui::kMouseMoveMessage,point(0)+gfx::Point(2*uiScale,0));require(gesture_==Gesture::SourcePending,"Source drag threshold rejects short movement");escape();require(!grid_->hasCapture()&&boundDocument().canRedo(),"Escape cancels pending source drag without changing redo");
  send(ui::kMouseDownMessage,point(0));send(ui::kMouseMoveMessage,point(2));escape();require(boundDocument().layer().freeTiles->sources==before&&boundDocument().historyPosition()==baseline&&boundDocument().canRedo(),"Escape cancels source target preview");
  send(ui::kMouseDownMessage,point(0));send(ui::kMouseMoveMessage,point(2));grid_->releaseMouse();send(ui::kMouseUpMessage,point(2));require(boundDocument().layer().freeTiles->sources==before&&gesture_==Gesture::None,"Lost source capture never commits reorder");
  send(ui::kMouseDownMessage,point(0));send(ui::kMouseMoveMessage,point(2));ui::FocusMessage blur(ui::kFocusLeaveMessage,grid_,nullptr);handleCommand(&blur);require(!grid_->hasCapture()&&gesture_==Gesture::None&&boundDocument().layer().freeTiles->sources==before,"Source focus loss cancels drag");
  const auto gap=slotOrigin()+gfx::Point((cellSize()+1)*uiScale,cellSize()/2*uiScale);require(!sourceAt(gap),"Source grid gaps are not drop targets");
  send(ui::kMouseDownMessage,point(0));send(ui::kMouseMoveMessage,point(2));send(ui::kMouseMoveMessage,grid_->bounds().origin()-gfx::Point(20,20));require(sourceTargetId_==catalog[2].id,"Outside drag retains last valid source target");send(ui::kMouseUpMessage,grid_->bounds().origin()-gfx::Point(20,20));require(boundDocument().layer().freeTiles->sources[2].id==catalog[0].id,"Outside release commits last valid legacy target");boundDocument().undo();sync();
  send(ui::kMouseDownMessage,point(0));const auto dragLayer=boundDocument().layer().id;for(const auto& layer:boundDocument().timeline().state().layers)if(layer.kind=="free-tile"&&layer.id!=dragLayer){boundDocument().selectLayer(layer.id);break;}sync();require(boundDocument().layer().id!=dragLayer&&gesture_==Gesture::None&&!grid_->hasCapture(),"Source layer change cancels stale reorder");cancelGesture();
  while(boundDocument().historyPosition()>history)boundDocument().undo();boundDocument().selectLayer(savedLayer);boundDocument().selectFrame(savedFrame);boundDocument().setFreeTilePaintMode(paint);changed=savedChanged;setBounds(savedBounds);sync();
 }
 void smokeSourceContext(){
  if(!freeActive()||freeSources().empty())throw std::runtime_error("Source context fixture missing");const auto set=selectedTilesetId();const auto sources=freeSources();const auto at=std::find_if(sources.begin(),sources.end(),[&](const auto& s){return s.tilesetId==set;});if(at==sources.end())throw std::runtime_error("Source context selected resource missing");
  PixelMenu menu(skin_);buildSourceContext(menu,at->id);PixelMenuItem* remove=nullptr;for(auto child:menu.children())if(auto item=dynamic_cast<PixelMenuItem*>(child)){if(item->icon=="properties"&&item->isEnabled()!=canAddSource())throw std::runtime_error("Source properties availability");if(item->icon=="delete")remove=item;}
  if(!remove||remove->isEnabled()!=canDelete())throw std::runtime_error("Source context delete availability");if(remove->isEnabled())remove->Click();
 }

 void smokeFreePlacement(){
  if(!freeActive()||freeSources().empty())throw std::runtime_error("Free source panel fixture missing");const auto savedBounds=bounds();setVisible(true);setBounds({23,31,336,300});sync();boundDocument().setFreeTilePaintMode(false);const auto box=grid_->bounds();ui::MouseMessage click(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,{box.x+20*uiScale,box.y+20*uiScale});grid_->onProcessMessage(&click);if(!boundDocument().freeTilePaintMode()||boundDocument().tileSelection().tilesetId!=freeSources().front().tilesetId||modes_[1]->isVisible()||modes_[2]->isVisible()||!modes_[0]->isEnabled())throw std::runtime_error("Free source click mode or unported mode visibility");modes_[0]->Click();if(boundDocument().freeTilePaintMode())throw std::runtime_error("Free source Edit mode button");modes_[3]->Click();setBounds(savedBounds);sync();
  // Exercise the existing buttons after placement as well as on a blank source.
  const auto history=boundDocument().historyPosition(),revision=boundDocument().revision();const auto view=boundDocument().freeTileInstanceView();
  modes_[3]->Click();if(!boundDocument().selectedFreeTileInstances().empty())throw std::runtime_error("Paint button retains edit target");
  modes_[0]->Click();
  const auto& data=*boundDocument().layer().freeTiles;const auto& instances=boundDocument().freeTileCel().freeTiles->instances;
  const auto eligible=std::find_if(instances.begin(),instances.end(),[&](const auto& i){const auto s=std::find_if(data.sources.begin(),data.sources.end(),[&](const auto& v){return v.id==i.sourceId||v.tilesetId==i.sourceId;});return i.visible&&!i.locked&&s!=data.sources.end()&&s->visible&&!s->locked;});
  if((eligible!=instances.end()&&boundDocument().primaryFreeTileInstance().empty())||boundDocument().freeTileInstanceView()!=view||boundDocument().historyPosition()!=history||boundDocument().revision()!=revision)throw std::runtime_error("Actual Edit button selection/session semantics");
  modes_[3]->Click();
 }
 void smokeManagement(){
  auto require=[](bool v,const char* m){if(!v)throw std::runtime_error(m);};auto t=current();require(t&&t->tileIds.size()>=3,"tileset smoke requires three tiles");const auto ids=t->tileIds;const auto savedBounds=bounds();auto savedChanged=changed;changed={};setVisible(true);setBounds({23,31,336,300});sync();
  auto center=[&](int i){return uiDisplayRect({i%columns()*pitch(),(i/columns()-scroll_)*pitch(),cellSize(),cellSize()},slotOrigin()).center();};
  auto pointer=[&](ui::MessageType type,gfx::Point point,ui::MouseButton buttons=ui::kButtonLeft,ui::KeyModifiers mods=ui::kKeyNoneModifier){ui::MouseMessage m(type,os::PointerType::Mouse,buttons,mods,point);grid_->onProcessMessage(&m);};
  auto click=[&](int i,ui::KeyModifiers mods=ui::kKeyNoneModifier){pointer(ui::kMouseDownMessage,center(i),ui::kButtonLeft,mods);pointer(ui::kMouseUpMessage,center(i),ui::kButtonLeft,mods);};
  auto escape=[&]{ui::KeyMessage key(ui::kKeyDownMessage,ui::kKeyEsc,ui::kKeyNoneModifier,0,0);handleCommand(&key);};
  click(0);require(selected_==std::vector<std::string>{ids[0]}&&boundDocument().tilemapMode()==tiles::Mode::Paint,"plain tile primary and paint");click(1,ui::kKeyShiftModifier);require(selected_.size()==2,"Shift rectangle");click(1,ui::kKeyCtrlModifier);require(selected_==std::vector<std::string>{ids[0]},"Ctrl toggle");
  pointer(ui::kMouseDownMessage,center(0));require(grid_->hold.interval()==360&&grid_->hold.isRunning(),"long press duration");grid_->hold.tick();pointer(ui::kMouseMoveMessage,center(2));require(selected_.size()==3,"long press rectangle");escape();require(selected_==std::vector<std::string>{ids[0]}&&!grid_->hasCapture(),"Escape cancels range");click(2,ui::kKeyShiftModifier);
  auto alphaCheck=[&]{const auto box=grid_->bounds();auto surface=os::instance()->makeRgbaSurface(std::max(1,box.x2()+8),std::max(1,box.y2()+8));surface->clear();{ui::Graphics g(nullptr,surface,box.x,box.y);g.clipRect({0,0,box.w,box.h});paintSelection(g);}const auto area=skin_.selectionMaterialBounds(selectionBorder())&box;os::SurfaceLock lock(surface.get());int hits=0;for(int y=area.y;y<area.y2();++y)for(int x=area.x;x<area.x2();++x){const bool alpha=bool(surface->getPixel(x,y)>>24);require(alpha==borderHit({x,y}),"tileset border alpha/hit mismatch");if(alpha)++hits;}require(hits>0&&!borderHit(selectionBorder().center()),"tileset transparent center");};
  alphaCheck();setBounds({29,41,168,300});alphaCheck();setBounds({23,31,336,300});click(0);
  auto edge=[&]{const auto area=skin_.selectionMaterialBounds(selectionBorder())&grid_->bounds();for(int y=area.y;y<area.y2();++y)for(int x=area.x;x<area.x2();++x)if(borderHit({x,y}))return gfx::Point(x,y);throw std::runtime_error("tileset visible edge missing");};
  const auto original=boundDocument().timeline().state().tilesets.front().tileSlots;const auto history=boundDocument().historySize();const auto revision=boundDocument().revision();auto origin=edge();pointer(ui::kMouseDownMessage,origin);pointer(ui::kMouseMoveMessage,center(3));require(gesture_==Gesture::Move&&boundDocument().revision()==revision,"layout preview immutable");escape();require(boundDocument().timeline().state().tilesets.front().tileSlots==original&&boundDocument().historySize()==history,"drag Escape no history");
  origin=edge();pointer(ui::kMouseDownMessage,origin);pointer(ui::kMouseMoveMessage,center(3));pointer(ui::kMouseUpMessage,center(3));require(boundDocument().historySize()==history+1&&boundDocument().timeline().state().tilesets.front().tileIds==ids,"drag commits only layout");boundDocument().undo();sync();
  pointer(ui::kMouseDownMessage,center(0),ui::kButtonRight);pointer(ui::kMouseMoveMessage,center(2),ui::kButtonRight);pointer(ui::kMouseUpMessage,center(2),ui::kButtonRight);require(boundDocument().timeline().state().tilesets.front().tileSlots!=original,"right selected drag");boundDocument().undo();sync();
  origin=edge();pointer(ui::kMouseDownMessage,origin);grid_->releaseMouse();pointer(ui::kMouseMoveMessage,center(2));require(gesture_==Gesture::None&&boundDocument().timeline().state().tilesets.front().tileSlots==original,"capture loss cancellation");ui::FocusMessage blur(ui::kFocusLeaveMessage,grid_,nullptr);handleCommand(&blur);require(selected_.empty()&&anchor_.empty(),"outside blur clears selection");setBounds(savedBounds);changed=std::move(savedChanged);sync();
 }

 std::function<void(bool,ColorEditorPopup*)> sourceSamplingChanged;std::function<bool(ui::Message*)> sourceSamplingInput;
 int sourcePropertiesVerify=-1;std::function<std::vector<Pixel>()> sourceColors;std::function<std::shared_ptr<PreferencesLanguage>()> sourceLanguage;
 std::vector<Pixel> sourceColorPresets=defaultLayerDisplayColors();std::filesystem::path sourceColorStorage;
 bool openSelectedSourceProperties(){if(!canAddSource())return false;const auto all=freeSources();const auto id=selectedTilesetId();const auto at=std::find_if(all.begin(),all.end(),[&](const auto& source){return source.tilesetId==id;});if(at==all.end())return false;showSourceProperties(at->id);return true;}
 void showSourceProperties(const std::string& id,int verify=-1){
  if(!canAddSource())return;if(verify<0)verify=sourcePropertiesVerify;cancelGesture();const auto& sources=boundDocument().layer().freeTiles->sources;const auto found=std::find_if(sources.begin(),sources.end(),[&](const auto& s){return s.id==id;});if(found==sources.end())return;const auto source=*found;boundDocument().setSelectedTileset(source.tilesetId);const auto identity=boundDocument().identity();if(!boundDocument().beginFreeTileSourceProperties(id))return;
  try{FreeTileSourcePropertiesDialog popup(font_,skin_,icons_,source,sourceColors?sourceColors():sourceColorPresets,sourceColorStorage,[this,identity](const auto& patch){if(boundDocument().identity()==identity&&boundDocument().previewFreeTileSourceProperties(patch)){if(changed)changed();}},sourceLanguage?sourceLanguage():nullptr);popup.samplingChanged=sourceSamplingChanged;popup.samplingInput=sourceSamplingInput;for(const auto& color:boundDocument().palette().entries)if(color.id)popup.paletteColors.push_back(color.color);popup.setDisplay(display(),false);const auto size=popup.minimumDialogSize(264*uiScale);const auto center=bounds().center();popup.setBounds({center.x-size.w/2,center.y-size.h/2,size.w,size.h});ui::Timer timer(50,&popup);if(verify>=0){timer.Tick.connect([&]{timer.stop();popup.smoke(verify);});timer.start();}else{timer.Tick.connect([&]{timer.stop();popup.focusName();});timer.start();}popup.openWindowInForeground();timer.stop();if(boundDocument().identity()==identity&&boundDocument().freeTileSourcePropertiesActive())boundDocument().commitFreeTileSourceProperties(popup.changes());}
  catch(...){if(boundDocument().identity()==identity)boundDocument().cancelFreeTileSourceProperties();if(changed)changed();throw;}
  if(changed)changed();sync();grid_->requestFocus();
 }
 // Legacy TilesetPanel.handleTileWheel/handleWheel: independent five-step
 // panel preferences, dominant wheel axis, one step per event, no document edit.
 static constexpr std::array<const char*,5> swatchSizeKeys{"tiny","small","medium","large","huge"};
 std::function<void(bool,int)> swatchSizeChanged;
 int swatchSizeIndex(bool free)const{return swatchSizes_[free?1:0];}
 void restoreSwatchSizes(const std::array<int,2>& sizes){for(int i=0;i<2;++i)swatchSizes_[i]=std::clamp(sizes[i],0,4);}
 void setSwatchSize(int size){size=std::clamp(size,0,4);auto& current=swatchSizes_[freeActive()?1:0];if(size==current)return;cancelGesture();current=size;layoutPanel();grid_->invalidate();invalidate();if(swatchSizeChanged)swatchSizeChanged(freeActive(),size);}
 std::function<void()> changed,context;
 TilesetPanel(const PixelFont& font,const Skin& skin,const Skin& icons,Document& doc,ui::Widget& headerHost):ui::Widget(ui::kGenericWidget),font_(font),skin_(skin),icons_(icons),doc_(&doc){setTransparent(true);sets_=new PixelDropdown(font,skin);addChild(sets_);sets_->changed=[this](int i){
  if(syncing_||i<0)return;
  if(freeActive()){
   if(std::size_t(i)>=freeLayerIds_.size())return;
   cancelGesture();
   const auto layerId=freeLayerIds_[i];
   boundDocument().selectTimelineLayer(layerId);
   if(changed)changed();
   sync();
   return;
  }
  if(std::size_t(i)>=setIds_.size())return;cancelGesture();selected_.clear();anchor_.clear();auto t=current();if(t)boundDocument().setSelectedTileset(t->id);scroll_=0;if(changed)changed();sync();};const char* artwork[]{"tileModeEdit","tileModeCreate","tileModeHybrid","tilePaint"};const tiles::Mode modes[]{tiles::Mode::Edit,tiles::Mode::Create,tiles::Mode::Hybrid,tiles::Mode::Paint};for(int i=0;i<4;++i){modes_[i]=new PixelButton(font,skin,U"",[this,i,modes]{cancelGesture();if(freeActive())boundDocument().setFreeTilePaintMode(i==3);else boundDocument().setTilemapMode(modes[i]);if(changed)changed();sync();});modes_[i]->iconSkin=&icons;modes_[i]->icon=artwork[i];if(i==3)headerHost.addChild(modes_[i]);else addChild(modes_[i]);}grid_=new Grid(*this);addChild(grid_);
  scrollbar_=new PixelScrollBar(skin,true);addChild(scrollbar_);
  scrollbar_->wheelStep=1;
  scrollbar_->changed=[this](int value){cancelGesture();scroll_=value;grid_->invalidate();};
 }
 PixelButton* paintAction()const{return modes_[3];}
 bool owns(ui::Widget* w)const{if(w==paintAction())return true;for(;w;w=w->parent())if(w==this)return true;return false;}
 std::string selectedTilesetId()const{auto t=current();return t?t->id:std::string();}
 bool canManage()const{if(boundDocument().active()||!current())return false;if(freeActive())return true;const auto id=selectedTilesetId();for(const auto& l:boundDocument().timeline().state().layers)if(l.freeTiles&&(l.freeTiles->legacyTilesetId==id||std::any_of(l.freeTiles->sources.begin(),l.freeTiles->sources.end(),[&](const auto& s){return s.tilesetId==id;})))return false;return true;}
 bool canAddSource()const{return freeActive()&&!boundDocument().active()&&!boundDocument().layer().freeTiles->sources.empty();}
 bool addSource(){if(!canAddSource())return false;cancelGesture();const bool result=boundDocument().addFreeTileSource();if(result){if(changed)changed();sync();}return result;}
 bool canDelete()const{if(freeActive())return canAddSource()&&boundDocument().layer().freeTiles->sources.size()>1&&current();auto t=current();return canManage()&&t&&t->tileIds.size()>1&&(!selected_.empty()||(boundDocument().tileSelection().tilesetId==t->id&&!boundDocument().tileSelection().primary.empty()));}
 bool deleteSelection(){if(!canDelete())return false;if(freeActive()){const auto catalog=freeSources();const auto set=selectedTilesetId();auto at=std::find_if(catalog.begin(),catalog.end(),[&](const auto& s){return s.tilesetId==set;});if(at==catalog.end())return false;cancelGesture();const bool result=boundDocument().deleteFreeTileSource(at->id);if(result){if(changed)changed();sync();}return result;}const auto id=selectedTilesetId();auto selected=selected_;if(selected.empty())selected.push_back(boundDocument().tileSelection().primary);cancelGesture();const bool result=boundDocument().deleteTilesetTiles(id,selected);if(result){selected_.clear();anchor_.clear();if(changed)changed();sync();}return result;}
 bool clearUnused(){if(!canManage())return false;const auto id=selectedTilesetId();cancelGesture();const bool result=boundDocument().clearUnusedTilesetTiles(id);if(result){if(changed)changed();sync();}return result;}
 Document& boundDocument()const{return *doc_;}
 void bindDocument(Document& value){if(doc_==&value)return;cancelGesture();showTileNumbers_=false;doc_=&value;identity_=0;modelValid_=false;clearImages();selected_.clear();anchor_.clear();selectionSet_.clear();scroll_=0;}
 void cancelPending(){cancelGesture();}
 bool handleCommand(ui::Message* msg){
  const auto type=msg->type();
  if(type==ui::kKeyDownMessage||type==ui::kKeyUpMessage){
   const auto key=static_cast<ui::KeyMessage*>(msg);
   const bool controlKey=key->scancode()==ui::kKeyLControl||key->scancode()==ui::kKeyRControl;
   const bool show=controlKey?type==ui::kKeyDownMessage:msg->ctrlPressed();
   if(show!=showTileNumbers_){showTileNumbers_=show;grid_->invalidate();}
  }
  if(type==ui::kFocusLeaveMessage){auto f=dynamic_cast<ui::FocusMessage*>(msg);if(!f||!owns(f->newFocus())){cancelGesture();selected_.clear();anchor_.clear();grid_->invalidate();}return false;}if(type!=ui::kKeyDownMessage||!isVisible())return false;auto key=static_cast<ui::KeyMessage*>(msg);if(key->scancode()==ui::kKeyEsc&&gesture_!=Gesture::None){cancelGesture();return true;}if(!owns(ui::Manager::getDefault()->getFocus())||dynamic_cast<ui::Entry*>(ui::Manager::getDefault()->getFocus()))return false;if(key->scancode()==ui::kKeyDel||key->scancode()==ui::kKeyBackspace){deleteSelection();return true;}return false;}
 void sync(){if((gesture_==Gesture::SourcePending||gesture_==Gesture::SourceMove)&&(sourceDragLayer_!=boundDocument().layer().id||sourceDragFrame_!=boundDocument().frame().id))cancelGesture();if(freeActive()){syncFree();return;}for(int i=0;i<3;++i)modes_[i]->setVisible(true);syncing_=true;const bool identityChanged=identity_!=boundDocument().identity();if(identityChanged||revision_!=boundDocument().revision()){cancelGesture();identity_=boundDocument().identity();revision_=boundDocument().revision();if(identityChanged)clearImages();if(identityChanged){selected_.clear();anchor_.clear();selectionSet_.clear();scroll_=0;}}ensureModel();const auto& names=modelSetNames_;if(setIds_!=modelSetIds_)setIds_=modelSetIds_;int selected=-1;for(std::size_t i=0;i<setIds_.size();++i)if(setIds_[i]==boundDocument().tileSelection().tilesetId){selected=int(i);break;}sets_->setOptions(names);if(selected<0&&!setIds_.empty())selected=0;sets_->setSelectedIndex(selected);if(auto t=current()){if(selectionSet_!=t->id){cancelGesture();selected_.clear();anchor_.clear();selectionSet_=t->id;scroll_=0;}const auto& valid=resources_.at(t->id).tileIndex;selected_.erase(std::remove_if(selected_.begin(),selected_.end(),[&](const auto& id){return !valid.count(id);}),selected_.end());if(!valid.count(anchor_))anchor_=selected_.empty()?std::string():selected_.back();}else{selected_.clear();anchor_.clear();}sets_->setEnabled(!boundDocument().active()&&!names.empty());const tiles::Mode modes[]{tiles::Mode::Edit,tiles::Mode::Create,tiles::Mode::Hybrid,tiles::Mode::Paint};for(int i=0;i<4;++i){modes_[i]->active=boundDocument().tilemapMode()==modes[i];modes_[i]->setEnabled(!boundDocument().active()&&selected>=0);}grid_->setEnabled(!boundDocument().active());if(!grid_->isEnabled())cancelGesture();syncing_=false;layoutPanel();invalidate();grid_->invalidate();}
 void layoutPanel(){
  const auto body=bounds();
  const int gap=UiSpacing::related*uiScale, field=textControlHeight*uiScale;
  const int inset=0;
  const int verticalInset=0;
  const gfx::Rect r(body.x+inset,body.y+verticalInset,body.w-2*inset,body.h-2*verticalInset);
  const int step=field-uiScale;
  const int count=freeActive()?1:3;
  const int modesWidth=field+(count-1)*step;
  // Keep the selector beside the mode group while a short layer name fits.
  const int selectorMinimum=(font_.measure(U"瓦片集")+18)*uiScale;
  const bool alongside=r.w>=modesWidth+gap+selectorMinimum;
  const int selectorWidth=alongside?r.w-modesWidth-gap:r.w;
  const int selectorHeight=std::min(field,std::max(0,r.h));
  sets_->setBounds({r.x,r.y,selectorWidth,selectorHeight});
  const int x=std::max(r.x,r.x2()-modesWidth);
  const int y=alongside?r.y:r.y+selectorHeight+gap;
  const int modeHeight=std::min(field,std::max(0,r.y2()-y));
  for(int i=0;i<count;++i){
   const int left=x+i*step;
   modes_[i]->setBounds({left,y,std::clamp(r.x2()-left,0,field),modeHeight});
  }
  const int top=std::min(r.y2(),y+modeHeight+gap);
  const gfx::Rect next(body.x,top,body.w,std::max(0,r.y2()-top));
  layoutGrid(next);
 }
 void onResize(ui::ResizeEvent& ev)override{
  if(ev.bounds()==bounds())return;
  if(bounds().size()!=ev.bounds().size())cancelGesture();
  setBoundsQuietly(ev.bounds());layoutPanel();
 }
 bool onProcessMessage(ui::Message* msg)override{if(handleCommand(msg))return true;if(auto m=dynamic_cast<ui::MouseMessage*>(msg);m&&msg->type()==ui::kMouseDownMessage&&m->right()){if(context)context();return true;}return ui::Widget::onProcessMessage(msg);}
};
}
