#include "gradient_row_sampler.h"
#include "selection_region_fast.h"
#include "raster_memory.h"
#include "basic_brush_stamp.h"
#include "free_tile_selection_target.h"
#include "document.h"
#include "layer_metadata.h"
#include "raster_geometry.h"
#include "layer_compositor.h"
#include <algorithm>
#include <cmath>
#include <set>
#include <map>
#include <unordered_set>
#include <codecvt>
#include <locale>
namespace moon {
namespace {
void rebuildTilemapCaches(timeline::State& s,bool grayscale){
 for(auto& c:s.cels)if(c.tilemap){timeline::Surface r;r.width=c.tilemap->columns*c.tilemap->tileWidth;r.height=c.tilemap->rows*c.tilemap->tileHeight;r.pixels=tiles::render(*c.tilemap,s.tilesets,grayscale);c.surface=std::move(r);c.linkedCelId.reset();c.runtimeSharedCelId.reset();}
}
}
bool Document::hasTilemapContent()const{return std::any_of(timeline_.state().layers.begin(),timeline_.state().layers.end(),[](const auto& l){return l.kind=="tilemap";});}
bool Document::createFreeTileLayer(std::u32string name,const std::string& shared){
 commitFloatingPaste();cancelStroke();cancelLayerOpacity();if(active()||timeline_.state().layers.size()>=256)return false;
 while(!name.empty()&&javascriptWhitespace(name.front()))name.erase(name.begin());while(!name.empty()&&javascriptWhitespace(name.back()))name.pop_back();if(name.empty())name=U"自由瓦片图层";
 auto next=timeline_.state();free_tiles::LayerData data;
 if(!shared.empty())for(const auto& l:next.layers)if(l.kind=="free-tile"&&l.freeTiles&&l.freeTiles->setId==shared&&!l.freeTiles->sources.empty()){data=*l.freeTiles;break;}
 if(data.sources.empty()){
  data.setId=uniqueTileId("free-tile-set");auto set=tiles::blankTileset(uniqueTileId("tileset"),U"自由瓦片1",1,1,uniqueTileId("tile"),1);
  free_tiles::Source source;source.id=uniqueTileId("free-tile-source");source.name="自由瓦片1";source.tilesetId=set.id;source.displayColor=layerDisplayColors_.front();data.sources.push_back(std::move(source));next.tilesets.push_back(std::move(set));
 }
 Document placement(width_,height_);placement.timeline_=timeline_;placement.activeLayerId_=activeLayerId_;placement.activeFrameId_=activeFrameId_;placement.timelineSelection_=timelineSelection_;placement.selectedFrames_=selectedFrames_;placement.selectedGroupIds_=selectedGroupIds_;placement.selectedGroupId_=selectedGroupId_;placement.collapsedGroupIds_=collapsedGroupIds_;placement.nextLayerId_=nextLayerId_;placement.addLayer();nextLayerId_=placement.nextLayerId_;
 const auto id=placement.activeLayerId_;next.layers=placement.timeline_.state().layers;next.groups=placement.timeline_.state().groups;next.cels=placement.timeline_.state().cels;
 for(auto& l:next.layers)if(l.id==id){l.kind="free-tile";l.name=name;l.freeTiles=data;l.autoLinkAnimationCels=false;}
 for(auto& c:next.cels)if(c.layerId==id){c.freeTiles=free_tiles::CelData{};c.tilemap.reset();c.text.reset();c.linkedCelId.reset();c.runtimeSharedCelId.reset();timeline::Surface surface;surface.width=width_;surface.height=height_;surface.pixels=free_tiles::render(data,*c.freeTiles,next.tilesets,width_,height_,colorMode_==color_mode::Mode::Grayscale);c.surface=std::move(surface);}
 TilemapSelection selected;selected.mode=tiles::Mode::Edit;selected.tilesetId=data.sources.front().tilesetId;const auto& set=*std::find_if(next.tilesets.begin(),next.tilesets.end(),[&](const auto& s){return s.id==selected.tilesetId;});selected.primary=selected.secondary=set.tileIds.front();
 Edit e{{},state_,nextState_};e.snapshotHistory.beforeTimeline=timeline_.state();e.snapshotHistory.afterTimeline=std::move(next);e.beforeActive=activeLayerId_;e.afterActive=id;e.beforeFrame=e.afterFrame=activeFrameId_;e.beforeSelection=selectedFrames_;e.afterSelection=std::vector<std::string>{};e.beforeTimelineSelection=timelineSelection_;e.afterTimelineSelection=placement.timelineSelection_;e.beforeFrameAnchor=frameAnchor_;e.afterFrameAnchor=placement.frameAnchor_;e.paletteHistory.beforePalette=palette_;e.paletteHistory.afterPalette=palette_;e.maskHistory.maskContext=std::make_shared<MaskHistory::MaskContextHistory>(MaskHistory::MaskContextHistory{activeMaskId_,{},maskIsolated_,false});e.tileHistory.beforeTileSelection=tileSelection_;e.tileHistory.afterTileSelection=selected;e.layerHistory.beforeGroupUi=GroupUiSnapshot{selectedGroupIds_,collapsedGroupIds_,selectedGroupId_};e.layerHistory.afterGroupUi=GroupUiSnapshot{placement.selectedGroupIds_,placement.collapsedGroupIds_,placement.selectedGroupId_};reserveHistoryEntries();applyEdit(e,true);change_={0,0,width_,height_};publishChange();pushEdit(std::move(e),U"新建自由瓦片图层");return true;
}
// Legacy workspace-commands-free-tile add/delete source: collection metadata
// is shared across layers, but each cel owns its ordered instance references.
// Legacy workspace-free-tile-properties: source metadata snapshots, cumulative
// preview from baseline, trim only at commit, one shared-source history entry.
bool Document::beginFreeTileSourceProperties(const std::string& id){
 cancelFreeTileSourceProperties();if(active())return false;
 for(const auto& l:timeline_.state().layers)if(l.kind=="free-tile"&&l.freeTiles)for(const auto& source:l.freeTiles->sources)if(source.id==id){
  const auto& sets=timeline_.state().tilesets;const auto set=std::find_if(sets.begin(),sets.end(),[&](const auto& t){return t.id==source.tilesetId;});if(set==sets.end())return false;
  freeSourceProperties_=std::make_shared<FreeTileSourceSnapshot>(FreeTileSourceSnapshot{source,set->name});return true;
 }return false;
}
Document::FreeTileSourceSnapshot Document::freeTileSourceAfterChanges(const FreeTileSourceChanges& patch,bool commit)const{
 auto out=*freeSourceProperties_;auto& source=out.source;std::wstring_convert<std::codecvt_utf8<char32_t>,char32_t> utf;
 if(patch.name){const auto name=commit?std::u32string(javascriptTrim(*patch.name)):*patch.name;if(!commit||!name.empty())source.name=utf.to_bytes(name);}
 if(patch.description)source.description=*patch.description;if(patch.displayColor)source.displayColor=*patch.displayColor;if(patch.visible)source.visible=*patch.visible;if(patch.locked)source.locked=*patch.locked;
 if(patch.offsetX&&std::isfinite(*patch.offsetX)&&std::abs(std::trunc(*patch.offsetX))<=free_tiles::MaxCoordinate)source.offsetX=int(std::trunc(*patch.offsetX));
 if(patch.offsetY&&std::isfinite(*patch.offsetY)&&std::abs(std::trunc(*patch.offsetY))<=free_tiles::MaxCoordinate)source.offsetY=int(std::trunc(*patch.offsetY));
 out.tilesetName=utf.from_bytes(source.name);return out;
}
bool Document::applyFreeTileSourceSnapshot(const FreeTileSourceSnapshot& value){
 auto next=timeline_.state();std::set<std::string> owners;bool changed=false;
 for(auto& l:next.layers)if(l.kind=="free-tile"&&l.freeTiles)for(auto& source:l.freeTiles->sources)if(source.id==value.source.id){owners.insert(l.id);if(source!=value.source)changed=true;source=value.source;for(auto& t:next.tilesets)if(t.id==source.tilesetId){if(t.name!=value.tilesetName)changed=true;t.name=value.tilesetName;}}
 if(!changed)return false;
 for(auto& c:next.cels)if(owners.count(c.layerId)&&c.freeTiles&&c.surface){const auto l=std::find_if(next.layers.begin(),next.layers.end(),[&](const auto& layer){return layer.id==c.layerId;});const auto& data=*l->freeTiles;const auto& source=value.source;
  const auto set=std::find_if(next.tilesets.begin(),next.tilesets.end(),[&](const auto& t){return t.id==source.tilesetId;});
  const bool referenced=std::any_of(c.freeTiles->instances.begin(),c.freeTiles->instances.end(),[&](const auto& i){const auto& id=i.sourceId.empty()?i.tileId:i.sourceId;return id==source.id||id==source.tilesetId||(set!=next.tilesets.end()&&std::find(set->tileIds.begin(),set->tileIds.end(),i.tileId)!=set->tileIds.end());});
  if(referenced)c.surface->pixels=free_tiles::render(data,*c.freeTiles,next.tilesets,c.surface->width,c.surface->height,colorMode_==color_mode::Mode::Grayscale);
 }
 timeline::Timeline prepared;prepared.state_=std::move(next);prepared.linkedDirtyOwner_=timeline_.linkedDirtyOwner_;prepared.contentScans_=timeline_.contentScans_;prepared.buildIndex();timeline_=std::move(prepared);return true;
}
bool Document::previewFreeTileSourceProperties(const FreeTileSourceChanges& patch){
 if(!freeSourceProperties_)return false;const auto after=freeTileSourceAfterChanges(patch,false);if(!applyFreeTileSourceSnapshot(after))return false;change_={0,0,width_,height_};publishChange();return true;
}
bool Document::commitFreeTileSourceProperties(const FreeTileSourceChanges& patch){
 if(!freeSourceProperties_)return false;const auto before=freeSourceProperties_;const auto after=std::make_shared<FreeTileSourceSnapshot>(freeTileSourceAfterChanges(patch,true));
 if(before->source==after->source&&before->tilesetName==after->tilesetName){cancelFreeTileSourceProperties();return false;}
 Edit edit{{},state_,nextState_};edit.terminalHistory=SourcePropertiesHistory{before,after};reserveHistoryEntries();applyFreeTileSourceSnapshot(*after);freeSourceProperties_.reset();change_={0,0,width_,height_};publishChange();pushEdit(std::move(edit),U"图层属性");return true;
}
void Document::cancelFreeTileSourceProperties(){if(!freeSourceProperties_)return;const auto before=freeSourceProperties_;const bool changed=applyFreeTileSourceSnapshot(*before);freeSourceProperties_.reset();if(changed){change_={0,0,width_,height_};publishChange();}}
bool Document::setFreeTileSourceProperties(const std::string& id,const FreeTileSourceChanges& patch){if(!beginFreeTileSourceProperties(id))return false;try{return commitFreeTileSourceProperties(patch);}catch(...){cancelFreeTileSourceProperties();throw;}}
bool Document::reorderFreeTileSource(const std::string& id,const std::string& target){
 if(active()||id==target)return false;
 const auto& layers=timeline_.state().layers;
 const auto owner=std::find_if(layers.begin(),layers.end(),[&](const auto& l){return l.kind=="free-tile"&&l.freeTiles&&std::any_of(l.freeTiles->sources.begin(),l.freeTiles->sources.end(),[&](const auto& s){return s.id==id;});});
 if(owner==layers.end())return false;
 auto sources=owner->freeTiles->sources;const auto destination=std::find_if(sources.begin(),sources.end(),[&](const auto& s){return s.id==target;});if(destination==sources.end())return false;
 // Legacy inserts at the target's original index: forward drops go after it,
 // backward drops before it. This is not instance stacking or pixel editing.
 const auto index=std::size_t(destination-sources.begin());const auto moving=std::find_if(sources.begin(),sources.end(),[&](const auto& s){return s.id==id;});const auto source=*moving;sources.erase(moving);sources.insert(sources.begin()+index,source);
 auto next=timeline_.state();for(auto& l:next.layers)if(l.kind=="free-tile"&&l.freeTiles&&(l.id==owner->id||(!owner->freeTiles->setId.empty()&&l.freeTiles->setId==owner->freeTiles->setId)))l.freeTiles->sources=sources;
 Edit edit{{},state_,nextState_};edit.snapshotHistory.beforeTimeline=timeline_.state();edit.snapshotHistory.afterTimeline=std::move(next);edit.beforeActive=edit.afterActive=activeLayerId_;edit.beforeFrame=edit.afterFrame=activeFrameId_;edit.tileHistory.freeTileSourceReorder=true;
 reserveHistoryEntries();applyEdit(edit,true);change_={0,0,width_,height_};publishChange();pushEdit(std::move(edit),U"源瓦片");return true;
}
bool Document::addFreeTileSource(){
 if(active()||layer().kind!="free-tile"||!layer().freeTiles||layer().freeTiles->sources.empty())return false;
 const auto& original=*layer().freeTiles;int index=1;
 while(std::any_of(original.sources.begin(),original.sources.end(),[&](const auto& s){return s.name=="自由瓦片"+std::to_string(index);}))++index;
 const auto digits=std::to_string(index);std::u32string name=U"自由瓦片";for(char digit:digits)name+=char32_t(digit);
 auto set=tiles::blankTileset(uniqueTileId("tileset"),name,1,1,uniqueTileId("tile"),1);
 free_tiles::Source source;source.id=uniqueTileId("free-tile-source");source.name="自由瓦片"+digits;source.tilesetId=set.id;source.displayColor=layerDisplayColors_[original.sources.size()%layerDisplayColors_.size()];
 auto next=timeline_.state();for(auto& l:next.layers)if(l.kind=="free-tile"&&l.freeTiles&&(l.id==activeLayerId_||(!original.setId.empty()&&l.freeTiles->setId==original.setId)))l.freeTiles->sources.push_back(source);
 next.tilesets.push_back(set);timeline::Timeline checked(next);
 auto selection=tileSelection_;selection.tilesetId=set.id;selection.primary=selection.secondary=set.tileIds.front();selection.freePaint=false;
 Edit edit{{},state_,nextState_};edit.snapshotHistory.beforeTimeline=timeline_.state();edit.snapshotHistory.afterTimeline=std::move(next);edit.beforeActive=edit.afterActive=activeLayerId_;edit.beforeFrame=edit.afterFrame=activeFrameId_;edit.tileHistory.beforeTileSelection=tileSelection_;edit.tileHistory.afterTileSelection=selection;edit.tileHistory.freeTileSourceAddition=true;
 reserveHistoryEntries();applyEdit(edit,true);change_={0,0,width_,height_};publishChange();pushEdit(std::move(edit),U"新增瓦片");return true;
}
bool Document::deleteFreeTileSource(const std::string& id){
 if(active()||layer().kind!="free-tile"||!layer().freeTiles||layer().freeTiles->sources.size()<=1)return false;
 const auto& original=*layer().freeTiles;const auto at=std::find_if(original.sources.begin(),original.sources.end(),[&](const auto& s){return s.id==id;});if(at==original.sources.end())return false;
 const auto source=*at;const auto set=std::find_if(timeline_.state().tilesets.begin(),timeline_.state().tilesets.end(),[&](const auto& s){return s.id==source.tilesetId;});if(set==timeline_.state().tilesets.end())return false;
 const auto tileId=set->tileIds.empty()?std::string{}:set->tileIds.front();auto sources=original.sources;const auto index=std::size_t(at-original.sources.begin());sources.erase(sources.begin()+index);
 auto next=timeline_.state();std::unordered_map<std::string,std::string> sourceForLayer;
 for(auto& l:next.layers)if(l.kind=="free-tile"&&l.freeTiles){const auto ref=std::find_if(l.freeTiles->sources.begin(),l.freeTiles->sources.end(),[&](const auto& s){return s.tilesetId==source.tilesetId;});if(ref!=l.freeTiles->sources.end())sourceForLayer[l.id]=ref->id;if(l.id==activeLayerId_||(!original.setId.empty()&&l.freeTiles->setId==original.setId))l.freeTiles->sources=sources;}
 next.tilesets.erase(std::remove_if(next.tilesets.begin(),next.tilesets.end(),[&](const auto& s){return s.id==source.tilesetId;}),next.tilesets.end());
 for(auto& c:next.cels){const auto owner=sourceForLayer.find(c.layerId);if(owner==sourceForLayer.end()||!c.freeTiles)continue;auto& instances=c.freeTiles->instances;const auto before=instances.size();instances.erase(std::remove_if(instances.begin(),instances.end(),[&](const auto& i){return i.sourceId==owner->second||i.sourceId==source.tilesetId||(!tileId.empty()&&i.tileId==tileId);}),instances.end());if(instances.size()!=before&&c.surface){const auto l=std::find_if(next.layers.begin(),next.layers.end(),[&](const auto& v){return v.id==c.layerId;});c.surface->pixels=free_tiles::render(*l->freeTiles,*c.freeTiles,next.tilesets,c.surface->width,c.surface->height,colorMode_==color_mode::Mode::Grayscale);}}
 auto selection=tileSelection_;if(selection.tilesetId==source.tilesetId){const auto& fallback=sources[std::min(index,sources.size()-1)];const auto resource=std::find_if(next.tilesets.begin(),next.tilesets.end(),[&](const auto& s){return s.id==fallback.tilesetId;});if(resource==next.tilesets.end()||resource->tileIds.empty())return false;selection.tilesetId=resource->id;selection.primary=selection.secondary=resource->tileIds.front();}
 timeline::Timeline checked(next);Edit edit{{},state_,nextState_};edit.snapshotHistory.beforeTimeline=timeline_.state();edit.snapshotHistory.afterTimeline=std::move(next);edit.beforeActive=edit.afterActive=activeLayerId_;edit.beforeFrame=edit.afterFrame=activeFrameId_;edit.tileHistory.beforeTileSelection=tileSelection_;edit.tileHistory.afterTileSelection=selection;edit.tileHistory.freeTileSourceDeletion=true;
 reserveHistoryEntries();applyEdit(edit,true);change_={0,0,width_,height_};publishChange();pushEdit(std::move(edit),U"删除瓦片");return true;
}
bool Document::beginFreeTilePlacement(Point point,bool erase,bool secondary){
 commitFloatingPaste();cancelStroke();cancelLayerOpacity();
 if(active()||!timeline_.hasLayer(activeLayerId_)||!free_tiles::coordinate(point.x)||!free_tiles::coordinate(point.y))return false;
 const auto& owner=layer();
 if(owner.kind!="free-tile"||!owner.freeTiles||layerEffectivelyLocked(owner)||!layerEffectivelyVisible(owner)||hasSelectedGroups()||!activeMaskId_.empty())return false;
 if(!erase&&selection_&&!selectionContains(selection_,point.x,point.y))return false;
 const auto* slot=timeline_.resolveSurface(cel().id).source;
 if(!slot||!slot->freeTiles||!slot->surface)return false;
 FreeTilePlacement draft{*slot,point,erase};
 if(erase){freeTilePlacement_=std::move(draft);try{updateFreeTilePlacement(point);}catch(...){cancelFreeTilePlacement();throw;}return true;}
 const free_tiles::Source* source=nullptr;const tiles::Tileset* resource=nullptr;std::string tile;
 if(!owner.freeTiles->sources.empty()){
  auto found=std::find_if(owner.freeTiles->sources.begin(),owner.freeTiles->sources.end(),[&](const auto& v){return v.id==tileSelection_.tilesetId||v.tilesetId==tileSelection_.tilesetId;});
  source=found==owner.freeTiles->sources.end()?&owner.freeTiles->sources.front():&*found;
  auto set=std::find_if(timeline_.state().tilesets.begin(),timeline_.state().tilesets.end(),[&](const auto& v){return v.id==source->tilesetId;});
  if(set!=timeline_.state().tilesets.end())resource=&*set;
 }else{
  auto set=std::find_if(timeline_.state().tilesets.begin(),timeline_.state().tilesets.end(),[&](const auto& v){return v.id==owner.freeTiles->legacyTilesetId;});
  if(set!=timeline_.state().tilesets.end())resource=&*set;
 }
 if(!resource||resource->tileIds.empty())return false;
 // Legacy free-tile-draw captures the source for the lifetime of the gesture.
 draft.sourceId=source?source->id:resource->id;
 tile=secondary?tileSelection_.secondary:tileSelection_.primary;
 if(source||!tiles::Index(*resource).find(tile))tile=resource->tileIds.front();
 auto after=*slot;
 for(auto p:symmetryPoints({point.x,point.y},width_,height_,symmetryAxes,symmetryCenter(),false)){
  if(selection_&&!selectionContains(selection_,p.x,p.y))continue;
  free_tiles::Instance instance;instance.id=uniqueTileId("free-tile-instance");
  if(source)instance.sourceId=source->id;else instance.tileId=tile;
  instance.x=p.x-slot->surface->offsetX-resource->tileWidth/2-(source?source->offsetX:0);
  instance.y=p.y-slot->surface->offsetY-resource->tileHeight/2-(source?source->offsetY:0);
  instance.opacity=source?source->opacity:1;instance.blendMode=source?source->blendMode:"normal";
  after.freeTiles->instances.push_back(std::move(instance));
 }
 if(after.freeTiles==slot->freeTiles)return false;
 after.surface->pixels=free_tiles::render(*owner.freeTiles,*after.freeTiles,timeline_.state().tilesets,after.surface->width,after.surface->height,colorMode_==color_mode::Mode::Grayscale);
 freeTilePlacement_=std::move(draft);timeline_.state_.cels[timeline_.cels_.at(after.id)]=std::move(after);
 change_={0,0,width_,height_};publishChange();return true;
}
bool Document::updateFreeTilePlacement(Point point){
 if(!freeTilePlacement_)return false;auto& draft=*freeTilePlacement_;
 // Legacy placement is a click action; only erasing interpolates a drag path.
 if(!draft.erase)return false;
 if(draft.sampled&&point.x==draft.last.x&&point.y==draft.last.y)return false;
 if(activeLayerId_!=draft.before.layerId||freeTileCel().id!=draft.before.id||!free_tiles::coordinate(point.x)||!free_tiles::coordinate(point.y))return false;
 const auto* slot=timeline_.findCelById(draft.before.id);if(!slot||!slot->freeTiles||!slot->surface)return false;
 auto after=*slot;const auto& data=*layer().freeTiles;bool changed=false;
 auto eraseAt=[&](Point at){
  for(auto p:symmetryPoints({at.x,at.y},width_,height_,symmetryAxes,symmetryCenter(),false)){
   if(selection_&&!selectionContains(selection_,p.x,p.y))continue;
   for(std::size_t n=after.freeTiles->instances.size();n>0;--n){
    const auto& i=after.freeTiles->instances[n-1];if(!i.visible)continue;
    const free_tiles::Source* source=nullptr;std::string setId=data.legacyTilesetId;
    if(!data.sources.empty()){auto found=std::find_if(data.sources.begin(),data.sources.end(),[&](const auto& v){const auto& id=i.sourceId.empty()?i.tileId:i.sourceId;return v.id==id||v.tilesetId==id;});if(found==data.sources.end())continue;source=&*found;setId=source->tilesetId;}
    auto set=std::find_if(timeline_.state().tilesets.begin(),timeline_.state().tilesets.end(),[&](const auto& v){return v.id==setId;});if(set==timeline_.state().tilesets.end())continue;
    int x=p.x-after.surface->offsetX-i.x,y=p.y-after.surface->offsetY-i.y;
    if(i.flipHorizontal)x=-x-1;if(i.flipVertical)y=-y-1;
    const int tx=x,ty=y;switch(i.rotation){case 1:x=ty;y=-tx-1;break;case 2:x=-tx-1;y=-ty-1;break;case 3:x=-ty-1;y=tx;break;}
    x-=source?source->offsetX:0;y-=source?source->offsetY:0;
    if(x<0||y<0||x>=set->tileWidth||y>=set->tileHeight)continue;
    // A locked top instance blocks the hit; do not erase an instance below it.
    if(!i.locked){after.freeTiles->instances.erase(after.freeTiles->instances.begin()+std::ptrdiff_t(n-1));changed=true;}
    break;
   }
  }
 };
 int x=draft.last.x,y=draft.last.y;const int dx=std::abs(point.x-x),dy=std::abs(point.y-y),sx=x<point.x?1:-1,sy=y<point.y?1:-1;int error=dx-dy;
 // Match rasterLinePoints: the initial event samples itself; later events skip
 // the shared path endpoint, preventing repeat deletion on stationary moves.
 bool first=true;for(;;){if(!first||!draft.sampled)eraseAt({x,y});first=false;if(x==point.x&&y==point.y)break;const int twice=2*error;if(twice>-dy){error-=dy;x+=sx;}if(twice<dx){error+=dx;y+=sy;}}
 if(changed){after.surface->pixels=free_tiles::render(data,*after.freeTiles,timeline_.state().tilesets,after.surface->width,after.surface->height,colorMode_==color_mode::Mode::Grayscale);timeline_.state_.cels[timeline_.cels_.at(after.id)]=std::move(after);change_={0,0,width_,height_};publishChange();}
 draft.last=point;draft.sampled=true;return changed;
}
bool Document::commitFreeTilePlacement(){
 if(!freeTilePlacement_)return false;const auto& draft=*freeTilePlacement_;const auto* after=timeline_.findCelById(draft.before.id);
 if(!after||after->freeTiles==draft.before.freeTiles){freeTilePlacement_.reset();return false;}
 Edit e{{},state_,nextState_};e.contentHistory.beforeCels.push_back(draft.before);e.contentHistory.afterCels.push_back(*after);e.beforeActive=e.afterActive=activeLayerId_;e.beforeFrame=e.afterFrame=activeFrameId_;const bool erase=draft.erase,moving=draft.moving;const int flag=draft.flagControl;reserveHistoryEntries();freeTilePlacement_.reset();pushEdit(std::move(e),flag==0?U"显示图层":flag==1?U"图层属性":flag==2?U"自由瓦片实例属性":moving?U"移动自由瓦片实例":erase?U"擦除自由瓦片":U"放置自由瓦片");return true;
}
void Document::cancelFreeTilePlacement(){
 if(!freeTilePlacement_)return;auto draft=std::move(*freeTilePlacement_);freeTilePlacement_.reset();auto found=timeline_.cels_.find(draft.before.id);if(found==timeline_.cels_.end())return;timeline_.state_.cels[found->second]=std::move(draft.before);change_={0,0,width_,height_};publishChange();
}
std::string Document::uniqueTileId(const std::string& prefix){std::string id;do{id=prefix+"-native-"+std::to_string(identity_)+"-"+std::to_string(++nextTileId_);}while(std::any_of(timeline_.state().tilesets.begin(),timeline_.state().tilesets.end(),[&](const auto& s){return s.id==id||std::find(s.tileIds.begin(),s.tileIds.end(),id)!=s.tileIds.end();}));return id;}
void Document::setSelectedTileset(const std::string& set){if(active())return;const auto& all=timeline_.state().tilesets;auto t=std::find_if(all.begin(),all.end(),[&](const auto& v){return v.id==set;});if(t==all.end())return;tileSelection_.tilesetId=set;tiles::Index index(*t);if(!index.find(tileSelection_.primary))tileSelection_.primary=t->tileIds.front();if(!index.find(tileSelection_.secondary))tileSelection_.secondary=t->tileIds.front();}
void Document::setSelectedTile(const std::string& set,const std::string& tile,bool secondary){if(active())return;const auto& all=timeline_.state().tilesets;auto t=std::find_if(all.begin(),all.end(),[&](const auto& v){return v.id==set;});if(t==all.end()||tile.empty()||!tiles::Index(*t).find(tile))return;setSelectedTileset(set);(secondary?tileSelection_.secondary:tileSelection_.primary)=tile;}
bool Document::commitTilemapState(timeline::State next,const TilemapSelection& selection,std::u32string label,const std::string& active,bool clearPixelSelection,bool preserveTilemapOwners){
 if(preserveTilemapOwners){
  std::set<std::string> changedSets;for(const auto& set:next.tilesets){const auto prior=std::find_if(timeline_.state().tilesets.begin(),timeline_.state().tilesets.end(),[&](const auto& t){return t.id==set.id;});if(prior==timeline_.state().tilesets.end()||prior->pixels!=set.pixels||prior->tileIds!=set.tileIds||prior->columns!=set.columns||prior->rows!=set.rows)changedSets.insert(set.id);}
  for(auto& c:next.cels){if(c.linkedCelId||c.runtimeSharedCelId)continue;if(c.tilemap&&c.surface){const auto* prior=timeline_.findCelById(c.id);const bool affected=!prior||!prior->tilemap||prior->tilemap->cells!=c.tilemap->cells||std::any_of(c.tilemap->cells.begin(),c.tilemap->cells.end(),[&](const auto& cell){return cell&&changedSets.count(cell->tilesetId);});if(!affected)continue;const auto& grid=*c.tilemap;const auto rendered=tiles::render(grid,next.tilesets,colorMode_==color_mode::Mode::Grayscale);auto& surface=*c.surface;for(int y=0;y<std::min(surface.height,grid.rows*grid.tileHeight);++y)std::copy_n(rendered.begin()+std::size_t(y)*grid.columns*grid.tileWidth,std::min(surface.width,grid.columns*grid.tileWidth),surface.pixels.begin()+std::size_t(y)*surface.width);}
   if(c.freeTiles&&c.surface){const auto l=std::find_if(next.layers.begin(),next.layers.end(),[&](const auto& l){return l.id==c.layerId;});if(l!=next.layers.end()&&l->freeTiles&&(changedSets.count(l->freeTiles->legacyTilesetId)||std::any_of(l->freeTiles->sources.begin(),l->freeTiles->sources.end(),[&](const auto& source){return changedSets.count(source.tilesetId);})))c.surface->pixels=free_tiles::render(*l->freeTiles,*c.freeTiles,next.tilesets,c.surface->width,c.surface->height,colorMode_==color_mode::Mode::Grayscale);}
  }
 }else rebuildTilemapCaches(next,colorMode_==color_mode::Mode::Grayscale);timeline::Timeline checked(next);
 Edit e{{},state_,nextState_};e.snapshotHistory.beforeTimeline=timeline_.state();e.snapshotHistory.afterTimeline=std::move(next);e.beforeActive=activeLayerId_;e.afterActive=active.empty()?activeLayerId_:active;e.beforeFrame=e.afterFrame=activeFrameId_;
 e.beforeSelection=e.afterSelection=selectedFrames_;e.beforeTimelineSelection=e.afterTimelineSelection=timelineSelection_;e.beforeFrameAnchor=e.afterFrameAnchor=frameAnchor_;e.layerHistory.beforeGroupUi=e.layerHistory.afterGroupUi=GroupUiSnapshot{selectedGroupIds_,collapsedGroupIds_,selectedGroupId_};
 if(!active.empty()){e.afterTimelineSelection=TimelineSelection{};e.afterTimelineSelection->layerAnchor=active;e.afterSelection=std::vector<std::string>{};e.afterFrameAnchor=std::string{};}
 e.tileHistory.beforeTileSelection=tileSelection_;e.tileHistory.afterTileSelection=selection;if(clearPixelSelection){e.pixelSelectionHistory.pixelSelectionEdit=true;e.pixelSelectionHistory.beforePixelsSelection=selection_;e.pixelSelectionHistory.afterPixelsSelection.reset();}reserveHistoryEntries();applyEdit(e,true);change_={0,0,width_,height_};publishChange();pushEdit(std::move(e),std::move(label));return true;
}
bool Document::createTilemapLayer(int tw,int th,std::u32string name,const std::string& shared){
 commitFloatingPaste();cancelStroke();cancelLayerOpacity();
 tiles::Tileset set;auto next=timeline_.state();
 if(shared.empty()){set=tiles::blankTileset(uniqueTileId("tileset"),name,tw,th,uniqueTileId("tile"));next.tilesets.push_back(set);}else{auto i=std::find_if(next.tilesets.begin(),next.tilesets.end(),[&](const auto& t){return t.id==shared;});if(i==next.tilesets.end()||std::none_of(next.layers.begin(),next.layers.end(),[&](const auto& l){return l.kind=="tilemap"&&l.tilemapTilesetId==shared;}))return false;set=*i;tw=set.tileWidth;th=set.tileHeight;}
 // Reuse the existing placement/group command on a detached document.
 Document placement(width_,height_);placement.timeline_=timeline_;placement.activeLayerId_=activeLayerId_;placement.activeFrameId_=activeFrameId_;placement.timelineSelection_=timelineSelection_;placement.selectedFrames_=selectedFrames_;placement.selectedGroupIds_=selectedGroupIds_;placement.selectedGroupId_=selectedGroupId_;placement.collapsedGroupIds_=collapsedGroupIds_;placement.nextLayerId_=nextLayerId_;placement.addLayer();nextLayerId_=placement.nextLayerId_;
 const auto id=placement.activeLayerId_;next.layers=placement.timeline_.state().layers;next.groups=placement.timeline_.state().groups;next.cels=placement.timeline_.state().cels;
 for(auto& l:next.layers)if(l.id==id){l.kind="tilemap";l.tilemapTilesetId=set.id;l.name=name.empty()?U"瓦片图层":name;l.autoLinkAnimationCels=false;}
 for(auto& c:next.cels)if(c.layerId==id){c.tilemap=tiles::blankCel(width_,height_,tw,th);c.text.reset();c.linkedCelId.reset();c.runtimeSharedCelId.reset();}
 TilemapSelection selected;selected.mode=tiles::Mode::Hybrid;selected.tilesetId=set.id;selected.primary=selected.secondary=set.tileIds.front();return commitTilemapState(std::move(next),selected,U"新建瓦片图层",id);
}
bool Document::convertLayerToTilemap(int tw,int th,std::u32string name){
 if(!layer().kind.empty()||layerEffectivelyLocked(layer()))return false;name=trimLayerDescription(name);if(name.empty())name=layer().name;commitFloatingPaste();cancelStroke();cancelLayerOpacity();auto next=timeline_.state();auto set=tiles::blankTileset(uniqueTileId("tileset"),name,tw,th,uniqueTileId("tile"));
 for(auto& c:next.cels)if(c.layerId==activeLayerId_){const auto resolved=timeline_.resolveSurface(c.id);if(!resolved.surface)throw std::logic_error("Missing raster owner");const auto& r=*resolved.surface;c.tilemap=tiles::sliceRaster(width_,height_,set,[&](int x,int y){return raster::readWorld(r,x,y);},[&]{return uniqueTileId("tile");});c.text.reset();c.linkedCelId.reset();c.runtimeSharedCelId.reset();}
 for(auto& l:next.layers)if(l.id==activeLayerId_){l.name=name;l.kind="tilemap";l.tilemapTilesetId=set.id;l.background.reset();l.linkedContentId.clear();l.autoLinkAnimationCels=false;}
 TilemapSelection selected;selected.mode=tiles::Mode::Hybrid;selected.tilesetId=set.id;selected.primary=selected.secondary=set.tileIds.front();next.tilesets.push_back(std::move(set));return commitTilemapState(std::move(next),selected,U"转换为瓦片图层");
}
void Document::startTilemapStroke(Point p,bool secondary){
 if(strokeRepeat_!=repeat::Mode::Off){const auto local=repeat::wrap({double(p.x),double(p.y)},width_,height_,strokeRepeat_);p={int(local.x),int(local.y)};}
 tileStrokeCells_.clear();tileStrokeLinked_=(tileSelection_.mode==tiles::Mode::Paint&&tilemapCellOwnerSupported(cel().id,true,true))||linkedCreateSelectionAvailable(false)||linkedEditSelectionAvailable(false)||linkedHybridSelectionAvailable(false);tileStrokeIncremental_=tileStrokeLinked_||tilemapDeltaSupported();tileStrokeBefore_.reset();if(!tileStrokeIncremental_)tileStrokeBefore_=timeline_.state();tileStrokeCel_=tileStrokeLinked_?timeline_.resolveSurface(cel().id).source->id:cel().id;tileStrokePoint_=p;const auto& c=tileStrokeLinked_?*timeline_.resolveSurface(cel().id).source:cel();tileEditCell_.reset();const auto lx=std::int64_t(p.x)-c.surface->offsetX,ly=std::int64_t(p.y)-c.surface->offsetY;if(c.tilemap&&lx>=0&&ly>=0&&lx<std::int64_t(c.tilemap->columns)*c.tilemap->tileWidth&&ly<std::int64_t(c.tilemap->rows)*c.tilemap->tileHeight)tileEditCell_=std::size_t(ly/c.tilemap->tileHeight)*c.tilemap->columns+std::size_t(lx/c.tilemap->tileWidth);
 tilePaintValue_.reset();const auto& id=secondary?tileSelection_.secondary:tileSelection_.primary;if(!id.empty()){auto t=std::find_if(timeline_.state().tilesets.begin(),timeline_.state().tilesets.end(),[&](const auto& s){return s.id==tileSelection_.tilesetId;});if(t!=timeline_.state().tilesets.end()&&t->tileWidth==c.tilemap->tileWidth&&t->tileHeight==c.tilemap->tileHeight&&tiles::Index(*t).find(id))tilePaintValue_=tiles::Cell{t->id,id};}
}
void Document::paintTilemapLine(Point p){
 auto& state=timeline_.state_;auto c=std::find_if(state.cels.begin(),state.cels.end(),[&](const auto& v){return v.id==tileStrokeCel_;});if(c==state.cels.end()||!c->tilemap)return;auto& grid=*c->tilemap;
 const int ox=c->surface?c->surface->offsetX:0,oy=c->surface?c->surface->offsetY:0;if(strokeRepeat_!=repeat::Mode::Off){const auto local=repeat::wrap({double(p.x),double(p.y)},width_,height_,strokeRepeat_);p={int(local.x),int(local.y)};if(p.x<0||p.y<0||p.x>=width_||p.y>=height_)return;}
 auto floorCell=[](double v,int size){return int(std::floor(v/size));};int x=floorCell(double(tileStrokePoint_.x)-ox,grid.tileWidth),y=floorCell(double(tileStrokePoint_.y)-oy,grid.tileHeight),endX=floorCell(double(p.x)-ox,grid.tileWidth),endY=floorCell(double(p.y)-oy,grid.tileHeight);
 if(strokeRepeat_!=repeat::Mode::Off){if(x<0||y<0||endX<0||endY<0||x>=grid.columns||endX>=grid.columns||y>=grid.rows||endY>=grid.rows)return;
  if(repeat::includesX(strokeRepeat_)&&std::abs(endX-x)>grid.columns/2.0)endX+=endX>x?-grid.columns:grid.columns;
  if(repeat::includesY(strokeRepeat_)&&std::abs(endY-y)>grid.rows/2.0)endY+=endY>y?-grid.rows:grid.rows;
 }
 const int dx=std::abs(endX-x),dy=std::abs(endY-y),sx=x<endX?1:-1,sy=y<endY?1:-1;int err=dx-dy;
 std::vector<std::size_t> indexes;auto paint=[&](int cx,int cy){if(cx<0||cy<0||cx>=grid.columns||cy>=grid.rows)return;bool allowed=!selection_;if(selection_)for(int py=std::max(0,oy+cy*grid.tileHeight);py<std::min(height_,oy+(cy+1)*grid.tileHeight)&&!allowed;++py)for(int px=std::max(0,ox+cx*grid.tileWidth);px<std::min(width_,ox+(cx+1)*grid.tileWidth);++px)if(selectionContains(selection_,px,py)){allowed=true;break;}if(allowed){const auto index=std::size_t(cy)*grid.columns+cx;if(tileStrokeIncremental_)indexes.push_back(index);else grid.cells[index]=tilePaintValue_;}};
 for(;;){const int localX=repeat::includesX(strokeRepeat_)?int(repeat::modulo(x,grid.columns)):x,localY=repeat::includesY(strokeRepeat_)?int(repeat::modulo(y,grid.rows)):y;const auto center=symmetryCenter();const double px=ox+(localX+.5)*grid.tileWidth-center.x,py=oy+(localY+.5)*grid.tileHeight-center.y;for(auto m:symmetryMatrices(symmetryAxes)){const double wx=m.xx*px+m.xy*py+center.x,wy=m.yx*px+m.yy*py+center.y;paint(int(std::floor((wx-ox)/grid.tileWidth)),int(std::floor((wy-oy)/grid.tileHeight)));}if(x==endX&&y==endY)break;const int twice=2*err;if(twice>-dy){err-=dy;x+=sx;}if(twice<dx){err+=dx;y+=sy;}}
 if(tileStrokeIncremental_){
  std::sort(indexes.begin(),indexes.end());indexes.erase(std::unique(indexes.begin(),indexes.end()),indexes.end());
  struct Prepared{std::size_t index;std::optional<tiles::Cell> value;std::vector<Pixel> pixels;};std::vector<Prepared> prepared;prepared.reserve(indexes.size());tiles::Catalog catalog(state.tilesets);
  for(const auto index:indexes){if(grid.cells[index]==tilePaintValue_)continue;
   if(!tileStrokeCells_.count(index))tileStrokeCells_.emplace(index,TilemapStrokeCell{grid.cells[index],tiles::cellPixels(grid.cells[index],grid.tileWidth,grid.tileHeight,catalog,colorMode_==color_mode::Mode::Grayscale)});
   prepared.push_back({index,tilePaintValue_,tiles::cellPixels(tilePaintValue_,grid.tileWidth,grid.tileHeight,catalog,colorMode_==color_mode::Mode::Grayscale)});
  }
  // All allocations (including the stamp) precede authority writes.
  if(!prepared.empty())timeline_.thumbnailStorage(c->id);
  for(auto& patch:prepared){grid.cells[patch.index].swap(patch.value);const auto left=patch.index%grid.columns*grid.tileWidth,top=patch.index/grid.columns*grid.tileHeight;auto& pixels=static_cast<std::vector<Pixel>&>(c->surface->pixels);for(int py=0;py<grid.tileHeight;++py)std::copy_n(patch.pixels.begin()+std::size_t(py)*grid.tileWidth,grid.tileWidth,pixels.begin()+(top+py)*c->surface->width+left);++tilemapCacheCellWrites_;}
  if(!prepared.empty()){timeline_.selectionContent_.erase(c->id);timeline_.visibleContent_.erase(c->id);++timeline_.thumbnailStorage_.at(c->id).revision;}
 }else rebuildTilemapCaches(state,colorMode_==color_mode::Mode::Grayscale);
 tileStrokePoint_=p;change_={0,0,width_,height_};publishChange();
}
bool Document::commitTilemapStroke(){
 if(tileStrokeIncremental_){
  try{
   if(tileSelection_.mode==tiles::Mode::Paint){
    const auto* live=timeline_.findCelById(tileStrokeCel_);if(!live||!live->tilemap)throw std::logic_error("Missing incremental Paint owner");
    TilemapPixelHistory payload;payload.celId=tileStrokeCel_;payload.tilesetEdit=false;payload.independentCellOwner=tileStrokeLinked_;payload.linkedCellOwner=tileStrokeLinked_;payload.cellOffsetLayout=tileStrokeLinked_;payload.beforeSet.id=layer().tilemapTilesetId;
    for(const auto& item:tileStrokeCells_)if(item.second.before!=live->tilemap->cells[item.first])payload.cells.push_back({item.first,item.second.before,live->tilemap->cells[item.first]});
    if(payload.cells.empty()){cancelTilemapStroke();return false;}
    Edit edit{{},state_,nextState_};edit.terminalHistory=std::make_shared<const TilemapPixelHistory>(std::move(payload));
    edit.tileHistory.beforeTileSelection=edit.tileHistory.afterTileSelection=tileSelection_;edit.beforeActive=edit.afterActive=activeLayerId_;edit.beforeFrame=edit.afterFrame=activeFrameId_;edit.beforeSelection=edit.afterSelection=selectedFrames_;edit.beforeTimelineSelection=edit.afterTimelineSelection=timelineSelection_;edit.beforeFrameAnchor=edit.afterFrameAnchor=frameAnchor_;edit.layerHistory.beforeGroupUi=edit.layerHistory.afterGroupUi=GroupUiSnapshot{selectedGroupIds_,collapsedGroupIds_,selectedGroupId_};
    std::u32string label=U"绘制瓦片";reserveHistoryEntries();edit.label.reserve(std::max(label.size(),historyLabelOverride_.size()));applyEdit(edit,true);
    tileStrokeIncremental_=false;tileStrokeLinked_=false;tileStrokeCells_.clear();active_=false;strokePixels_=nullptr;clearPendingStroke();publishChange();pushEdit(std::move(edit),std::move(label));return true;
   }
   auto canvas=canvasPixels();auto baseline=canvas;for(const auto& delta:pending_)baseline[delta.index]=delta.before;const auto hint=tileEditCell_;
   // Revert only raster preview pixels; source tile authority has not changed.
   for(const auto& delta:pending_)strokePixel(delta.index)=delta.before;
   absentStrokeSurface_.reset();
   tileStrokeIncremental_=false;tileStrokeCells_.clear();active_=false;strokePixels_=nullptr;clearPendingStroke();
   const bool linked=tileStrokeLinked_;tileStrokeLinked_=false;
   const bool committed=linked?commitTilemapPixelCanvas(baseline,canvas,U"绘制瓦片",hint,false,&selection_,&selection_,false,false,false,tileSelection_.mode==tiles::Mode::Create,tileSelection_.mode==tiles::Mode::Edit,tileSelection_.mode==tiles::Mode::Hybrid):commitTilemapPixelCanvas(baseline,canvas,U"绘制瓦片",hint);if(!committed){change_={0,0,width_,height_};publishChange();}return committed;
  }catch(...){if(tileStrokeIncremental_)cancelTilemapStroke();else{change_={0,0,width_,height_};publishChange();}throw;}
 }
 if(!tileStrokeBefore_)return false;auto before=*tileStrokeBefore_;auto next=before;const auto* live=timeline_.findCelById(tileStrokeCel_);auto target=std::find_if(next.cels.begin(),next.cels.end(),[&](const auto& c){return c.id==tileStrokeCel_;});bool changed=false;
 if(live&&target!=next.cels.end()&&target->tilemap){if(tileSelection_.mode==tiles::Mode::Paint){changed=target->tilemap->cells!=live->tilemap->cells;target->tilemap=live->tilemap;}else{auto layer=std::find_if(next.layers.begin(),next.layers.end(),[&](const auto& l){return l.id==target->layerId;});auto set=std::find_if(next.tilesets.begin(),next.tilesets.end(),[&](const auto& t){return layer!=next.layers.end()&&t.id==layer->tilemapTilesetId;});if(set!=next.tilesets.end()){auto old=tiles::render(*target->tilemap,before.tilesets,colorMode_==color_mode::Mode::Grayscale);auto after=old;std::vector<std::size_t> cells;for(const auto& d:pending_)if(d.before!=d.after){int x=int(d.index%width_),y=int(d.index/width_);if(x>=target->tilemap->columns*target->tilemap->tileWidth||y>=target->tilemap->rows*target->tilemap->tileHeight)continue;after[std::size_t(y)*target->surface->width+x]=d.after;cells.push_back(std::size_t(y/target->tilemap->tileHeight)*target->tilemap->columns+x/target->tilemap->tileWidth);}changed=tiles::applyPixelEdit(*target->tilemap,*set,old,after,tileSelection_.mode,cells,[&]{return uniqueTileId("tile");},tileEditCell_);}}}
 tileStrokeBefore_.reset();active_=false;strokePixels_=nullptr;clearPendingStroke();timeline_=timeline::Timeline(std::move(before));if(!changed){change_={0,0,width_,height_};publishChange();return false;}return commitTilemapState(std::move(next),tileSelection_,U"绘制瓦片");
}
void Document::cancelTilemapStroke(){
 tileStrokeLinked_=false;
 if(tileStrokeIncremental_){
  if(tileSelection_.mode==tiles::Mode::Paint){
   auto found=timeline_.cels_.find(tileStrokeCel_);if(found!=timeline_.cels_.end()){auto& c=timeline_.state_.cels[found->second];if(c.tilemap&&c.surface){auto& grid=*c.tilemap;
    for(auto& item:tileStrokeCells_){const auto index=item.first;grid.cells[index].swap(item.second.before);const auto left=index%grid.columns*grid.tileWidth,top=index/grid.columns*grid.tileHeight;auto& pixels=static_cast<std::vector<Pixel>&>(c.surface->pixels);for(int py=0;py<grid.tileHeight;++py)std::copy_n(item.second.beforePixels.begin()+std::size_t(py)*grid.tileWidth,grid.tileWidth,pixels.begin()+(top+py)*c.surface->width+left);++tilemapCacheCellWrites_;}
    if(!tileStrokeCells_.empty()){timeline_.selectionContent_.erase(c.id);timeline_.visibleContent_.erase(c.id);auto stamp=timeline_.thumbnailStorage_.find(c.id);if(stamp!=timeline_.thumbnailStorage_.end())++stamp->second.revision;}
   }}
  }else if(strokePixels_)for(const auto& delta:pending_)strokePixel(delta.index)=delta.before;
  absentStrokeSurface_.reset();
  tileStrokeIncremental_=false;tileStrokeCells_.clear();active_=false;strokePixels_=nullptr;clearPendingStroke();change_={0,0,width_,height_};publishChange();return;
 }
if(!tileStrokeBefore_)return;auto before=std::move(*tileStrokeBefore_);tileStrokeBefore_.reset();active_=false;strokePixels_=nullptr;clearPendingStroke();timeline_=timeline::Timeline(std::move(before));change_={0,0,width_,height_};publishChange();}
}

namespace moon {
namespace {
auto findManagedSet(timeline::State& state,const std::string& id){return std::find_if(state.tilesets.begin(),state.tilesets.end(),[&](const auto& t){return t.id==id;});}
bool managementSupported(const timeline::State& state,const std::string& id){for(const auto& layer:state.layers)if(layer.freeTiles&&(layer.freeTiles->legacyTilesetId==id||std::any_of(layer.freeTiles->sources.begin(),layer.freeTiles->sources.end(),[&](const auto& source){return source.tilesetId==id;})))return false;return true;}
bool managedFreeReference(const timeline::State& state,const timeline::Cel& cel,const std::string& set,const std::string& tile,const free_tiles::Instance& instance){
 const auto layer=std::find_if(state.layers.begin(),state.layers.end(),[&](const auto& l){return l.id==cel.layerId;});if(layer==state.layers.end()||!layer->freeTiles)return false;
 const auto source=std::find_if(layer->freeTiles->sources.begin(),layer->freeTiles->sources.end(),[&](const auto& s){return s.tilesetId==set;});return source!=layer->freeTiles->sources.end()&&(instance.sourceId==source->id||instance.tileId==tile);
}
}
std::string Document::addTilesetTile(const std::string& id){if(active()||!managementSupported(timeline_.state(),id))return {};auto next=timeline_.state();auto t=findManagedSet(next,id);if(t==next.tilesets.end())return {};const auto tile=uniqueTileId("tile");tiles::appendTile(*t,tile,std::vector<Pixel>(std::size_t(t->tileWidth)*t->tileHeight));auto selected=tileSelection_;selected.tilesetId=id;selected.primary=tile;commitTilemapState(std::move(next),selected,U"新增瓦片",{},false,true);return tile;}
bool Document::reorderTilesetTiles(const std::string& id,const std::vector<std::string>& ordered){if(active()||!managementSupported(timeline_.state(),id))return false;auto next=timeline_.state();auto t=findManagedSet(next,id);if(t==next.tilesets.end()||!tiles::reorder(*t,ordered))return false;return commitTilemapState(std::move(next),tileSelection_,U"调整瓦片顺序",{},false,true);}
bool Document::setTilesetTileSlots(const std::string& id,const std::vector<std::optional<std::string>>& slots){if(active()||!managementSupported(timeline_.state(),id))return false;auto t=findManagedSet(timeline_.state_,id);if(t==timeline_.state_.tilesets.end())return false;tiles::Tileset metadata;metadata.id=t->id;metadata.tileIds=t->tileIds;metadata.tileSlots=t->tileSlots;if(!tiles::setSlots(metadata,slots))return false;Edit e{{},state_,nextState_};e.tileHistory.tilesetSlotsId=id;e.tileHistory.beforeTilesetSlots=tiles::compactSlots(*t);e.tileHistory.afterTilesetSlots=metadata.tileSlots;reserveHistoryEntries();applyEdit(e,true);publishChange();pushEdit(std::move(e),U"调整瓦片顺序");return true;}
bool Document::deleteTilesetTiles(const std::string& id,const std::vector<std::string>& ids){
 if(active()||!managementSupported(timeline_.state(),id))return false;auto next=timeline_.state();auto t=findManagedSet(next,id);if(t==next.tilesets.end())return false;const auto original=t->tileIds;if(!tiles::removeTiles(*t,ids))return false;tiles::Index retained(*t);std::set<std::string> deleted;std::size_t first=original.size();for(std::size_t i=0;i<original.size();++i)if(!retained.find(original[i])){deleted.insert(original[i]);first=std::min(first,i);}
 for(auto& c:next.cels)if(c.tilemap)for(auto& cell:c.tilemap->cells)if(cell&&cell->tilesetId==id&&deleted.count(cell->tileId))cell.reset();
 for(auto& c:next.cels)if(c.freeTiles){auto& instances=c.freeTiles->instances;instances.erase(std::remove_if(instances.begin(),instances.end(),[&](const auto& instance){return std::any_of(deleted.begin(),deleted.end(),[&](const auto& tile){return managedFreeReference(next,c,id,tile,instance);});}),instances.end());}
 auto selected=tileSelection_;selected.tilesetId=id;const auto fallback=t->tileIds[std::min(first,t->tileIds.size()-1)];if(!retained.find(selected.primary))selected.primary=fallback;if(!retained.find(selected.secondary))selected.secondary=fallback;return commitTilemapState(std::move(next),selected,U"删除瓦片",{},false,true);
}
bool Document::clearUnusedTilesetTiles(const std::string& id){
 // Legacy workspace-unused-tiles.clearUnusedFreeTileSources: the free source
 // panel cleans its displayed collection, not just the selected resource.
 if(layer().kind=="free-tile"&&layer().freeTiles){
  if(active())return false;const auto& state=timeline_.state();const auto& data=*layer().freeTiles;const auto original=data.sources;
  if(original.empty()||std::none_of(original.begin(),original.end(),[&](const auto& source){return source.tilesetId==id;}))return false;
  std::set<std::string> unused,originalIds;
  for(const auto& source:original){originalIds.insert(source.id);const auto resource=std::find_if(state.tilesets.begin(),state.tilesets.end(),[&](const auto& t){return t.id==source.tilesetId;});if(resource==state.tilesets.end())continue;
   bool used=false;for(const auto& c:state.cels){
    if(c.tilemap)for(const auto& cell:c.tilemap->cells)if(cell&&cell->tilesetId==resource->id&&std::find(resource->tileIds.begin(),resource->tileIds.end(),cell->tileId)!=resource->tileIds.end()){used=true;break;}
    if(!used&&c.freeTiles){const auto owner=std::find_if(state.layers.begin(),state.layers.end(),[&](const auto& l){return l.id==c.layerId;});if(owner!=state.layers.end()&&owner->kind=="free-tile"&&owner->freeTiles){std::set<std::string> aliases;for(const auto& candidate:owner->freeTiles->sources)if(candidate.tilesetId==resource->id){aliases.insert(candidate.id);aliases.insert(resource->id);}const bool legacyOwner=owner->freeTiles->sources.empty()&&owner->freeTiles->legacyTilesetId==resource->id;for(const auto& instance:c.freeTiles->instances){const auto& reference=instance.sourceId.empty()?instance.tileId:instance.sourceId;if(legacyOwner||(!aliases.empty()&&(aliases.count(reference)||std::find(resource->tileIds.begin(),resource->tileIds.end(),instance.tileId)!=resource->tileIds.end()))){used=true;break;}}}}
    if(used)break;
   }if(!used)unused.insert(source.id);
  }
  if(unused.empty())return false;const bool allUnused=unused.size()==original.size();if(allUnused)unused.erase(original.front().id);
  auto sources=original;sources.erase(std::remove_if(sources.begin(),sources.end(),[&](const auto& source){return unused.count(source.id);}),sources.end());
  std::set<std::string> removedResources;for(const auto& source:original)if(unused.count(source.id))removedResources.insert(source.tilesetId);for(const auto& source:sources)removedResources.erase(source.tilesetId);
  for(const auto& l:state.layers){if(l.kind=="tilemap")removedResources.erase(l.tilemapTilesetId);if(l.freeTiles){removedResources.erase(l.freeTiles->legacyTilesetId);for(const auto& source:l.freeTiles->sources)if(!originalIds.count(source.id))removedResources.erase(source.tilesetId);}}
  const auto blank=allUnused?sources.front().tilesetId:std::string{};const auto blankResource=std::find_if(state.tilesets.begin(),state.tilesets.end(),[&](const auto& t){return t.id==blank;});
  const bool pixelsChanged=blankResource!=state.tilesets.end()&&std::any_of(blankResource->pixels.begin(),blankResource->pixels.end(),[](Pixel value){return value!=0;});if(unused.empty()&&!pixelsChanged)return false;
  auto next=state;for(auto& l:next.layers)if(l.kind=="free-tile"&&l.freeTiles&&(l.id==activeLayerId_||(!data.setId.empty()&&l.freeTiles->setId==data.setId)))l.freeTiles->sources=sources;
  next.tilesets.erase(std::remove_if(next.tilesets.begin(),next.tilesets.end(),[&](const auto& t){return removedResources.count(t.id);}),next.tilesets.end());for(auto& t:next.tilesets)if(t.id==blank)std::fill(t.pixels.begin(),t.pixels.end(),0);
  auto selection=tileSelection_;if(removedResources.count(selection.tilesetId)){const auto fallback=std::find_if(next.tilesets.begin(),next.tilesets.end(),[&](const auto& t){return t.id==sources.front().tilesetId;});if(fallback==next.tilesets.end()||fallback->tileIds.empty())return false;selection.tilesetId=fallback->id;selection.primary=selection.secondary=fallback->tileIds.front();}
  Edit edit{{},state_,nextState_};edit.snapshotHistory.beforeTimeline=state;edit.snapshotHistory.afterTimeline=std::move(next);edit.beforeActive=edit.afterActive=activeLayerId_;edit.beforeFrame=edit.afterFrame=activeFrameId_;edit.tileHistory.beforeTileSelection=tileSelection_;edit.tileHistory.afterTileSelection=selection;edit.tileHistory.freeTileSourceReorder=true;
  reserveHistoryEntries();applyEdit(edit,true);change_={0,0,width_,height_};publishChange();pushEdit(std::move(edit),U"清空未使用瓦片");return true;
 }
 if(active()||!managementSupported(timeline_.state(),id))return false;auto next=timeline_.state();auto t=findManagedSet(next,id);if(t==next.tilesets.end())return false;std::set<std::string> used;for(const auto& c:next.cels)if(c.tilemap)for(const auto& v:c.tilemap->cells)if(v&&v->tilesetId==id)used.insert(v->tileId);for(const auto& c:next.cels)if(c.freeTiles)for(const auto& instance:c.freeTiles->instances)for(const auto& tile:t->tileIds)if(managedFreeReference(next,c,id,tile,instance))used.insert(tile);std::vector<std::string> unused;for(const auto& tile:t->tileIds)if(!used.count(tile))unused.push_back(tile);if(unused.empty())return false;const auto original=*t;tiles::removeTiles(*t,unused);if(unused.size()==original.tileIds.size())std::fill(t->pixels.begin(),t->pixels.end(),0);if(t->tileIds==original.tileIds&&t->pixels==original.pixels)return false;auto selected=tileSelection_;if(selected.tilesetId==id){tiles::Index retained(*t);if(!retained.find(selected.primary))selected.primary=t->tileIds.front();if(!retained.find(selected.secondary))selected.secondary=t->tileIds.front();}return commitTilemapState(std::move(next),selected,U"清空未使用瓦片",{},false,true);
}
bool Document::writeTilesetTilePixels(const std::string& id,const std::string& tile,const std::vector<Pixel>& pixels){if(active()||!managementSupported(timeline_.state(),id))return false;auto next=timeline_.state();auto t=findManagedSet(next,id);if(t==next.tilesets.end())return false;auto index=tiles::Index(*t).find(tile);if(!index||pixels.size()!=std::size_t(t->tileWidth)*t->tileHeight||tiles::readTile(*t,*index)==pixels)return false;if(!tiles::writeTile(*t,tile,pixels))return false;return commitTilemapState(std::move(next),tileSelection_,U"编辑瓦片",{},false,true);}
}

namespace moon {
bool Document::tilemapPreviewValid()const{
 if(!gradient_||!gradient_->tilemap||!activeMaskId_.empty()||layer().kind!="tilemap"||tileSelection_.mode==tiles::Mode::Paint||tileSelection_.mode!=gradient_->tilemapMode||hasSelectedGroups()||layerEffectivelyLocked(layer())||!layerEffectivelyVisible(layer())||!tilemapCellOwnerSupported(cel().id,true,true))return false;
 const auto r=timeline_.resolveSurface(cel().id);return r.source&&r.source->id==gradient_->celId&&(tileSelection_.mode==tiles::Mode::Create||tilemapPixelReferenceOwnersSupported(layer().tilemapTilesetId));
}
bool Document::beginTilemapPreview(Point seed,WandOptions options,bool shape){
 if(active()||!activeMaskId_.empty()||layer().kind!="tilemap"||tileSelection_.mode==tiles::Mode::Paint||hasSelectedGroups()||!tilemapCellOwnerSupported(cel().id,true,true)||layerEffectivelyLocked(layer())||!layerEffectivelyVisible(layer())||(tileSelection_.mode!=tiles::Mode::Create&&!tilemapPixelReferenceOwnersSupported(layer().tilemapTilesetId)))return false;
 if(!shape&&(seed.x<0||seed.y<0||seed.x>=width_||seed.y>=height_||(selection_&&!selectionContains(selection_,seed.x,seed.y))))return false;
 const auto& state=timeline_.state();const auto set=std::find_if(state.tilesets.begin(),state.tilesets.end(),[&](const auto& t){return t.id==layer().tilemapTilesetId;});if(set==state.tilesets.end())return false;
 const auto resolved=timeline_.resolveSurface(cel().id);if(resolved.issue!=timeline::LinkIssue::None||!resolved.surface)return false;
 // sparseFillCanvas already enforces document staging limits. Account the second
 // canvas and one-time detached display before creating any persistent preview.
 const std::size_t limit=raster_memory::byteLimit();std::size_t used=0;auto account=[&](std::size_t count){if(count>(limit-used)/sizeof(Pixel))throw std::length_error("Tilemap preview exceeds document pixel budget");used+=count*sizeof(Pixel);};
 for(const auto& c:state.cels)if(c.surface)account(c.surface->pixels.size());for(const auto& t:state.tilesets)account(t.pixels.size());const auto count=std::size_t(width_)*height_;account(count);account(count);
 const bool shared=(tileSelection_.mode==tiles::Mode::Hybrid||tileSelection_.mode==tiles::Mode::Edit)&&!tiles::transparentPlaceholder(*set);
 if(shared){for(const auto& c:state.cels)if(c.surface)account(c.surface->pixels.size());for(const auto& t:state.tilesets)account(t.pixels.size());}
 auto baseline=sparseFillCanvas(*resolved.surface);options.gapClosing=false;std::optional<SelectionMask> region;
 if(!shape){const auto reference=options.visibleLayers?[&]{const RasterColorContext colors(palette_.entries,palette_.order(),colorMode_,pixelFormat_);return compositeNormalRegion(timeline_,frame().id,{0,0,width_,height_},{},nullptr,0,0,0,false,{},{},nullptr,nullptr,&colors);}():std::vector<Pixel>{};region=fastRegionSelection(options.visibleLayers?reference:baseline,width_,height_,seed.x,seed.y,options);if(!region)return false;}
 GradientPreview pending{seed,resolved.source->id,layer().id,frame().id,baseline,selection_,std::move(region),options,contentRevision_,shape};pending.tilemap=true;pending.tilemapMode=tileSelection_.mode;pending.tilemapBaseline=std::move(baseline);if(shared){
  // Native gesture-local cache of legacy captureTilesetTileReferences semantics.
  std::size_t references=0;for(const auto& c:state.cels)if(c.tilemap)for(const auto& cell:c.tilemap->cells)if(cell&&cell->tilesetId==set->id)++references;
  account(references*16);
  pending.tilemapDisplay=timeline::Timeline(state);
  for(std::size_t ci=0;ci<state.cels.size();++ci){const auto& c=state.cels[ci];if(c.tilemap&&c.surface)for(std::size_t i=0;i<c.tilemap->cells.size();++i){const auto& cell=c.tilemap->cells[i];if(cell&&cell->tilesetId==set->id)pending.tilemapReferences[cell->tileId].push_back({ci,i});}}
 }
 // Actual brush-path preview falls back for transparent placeholders only in
 // Edit. Hybrid still needs shared references, without changing the existing
 // gradient/shape publication path's placeholder handling.
 if(!shared&&shape&&tileSelection_.mode==tiles::Mode::Hybrid){
  std::size_t references=0;for(const auto& c:state.cels)if(c.tilemap&&c.surface)for(const auto& cell:c.tilemap->cells)if(cell&&cell->tilesetId==set->id)++references;account(references*16);
  for(std::size_t ci=0;ci<state.cels.size();++ci){const auto& c=state.cels[ci];if(c.tilemap&&c.surface)for(std::size_t i=0;i<c.tilemap->cells.size();++i){const auto& cell=c.tilemap->cells[i];if(cell&&cell->tilesetId==set->id)pending.tilemapReferences[cell->tileId].push_back({ci,i});}}
 }
 gradient_=std::move(pending);++gradientRevision_;return true;
}
void Document::publishTilemapPreview(){if(gradient_)publishTilemapPreview(*gradient_);}
void Document::publishTilemapPreview(GradientPreview& g){
 if(!g.tilemapDisplay)return;auto display=*g.tilemapDisplay;auto previewTileIds=g.previewTileIds;auto tilemapRegions=g.tilemapRegions;auto tilemapRawRegion=g.tilemapRawRegion;auto& state=display.state_;const auto& sourceState=timeline_.state();
 const auto& original=*std::find_if(sourceState.tilesets.begin(),sourceState.tilesets.end(),[&](const auto& t){return t.id==layer().tilemapTilesetId;});auto& target=*std::find_if(state.tilesets.begin(),state.tilesets.end(),[&](const auto& t){return t.id==original.id;});
 const auto resolved=timeline_.resolveSurface(g.celId);const auto& grid=*resolved.source->tilemap;const int originX=resolved.surface->offsetX,originY=resolved.surface->offsetY;const tiles::Index sourceIndex(original);std::map<std::string,std::vector<Pixel>> originals,modified;
 const PixelRegion current=g.region?PixelRegion{g.region->x,g.region->y,g.region->width,g.region->height}:PixelRegion{};
 auto visitCells=[&](PixelRegion r,const auto& visit){if(r.empty())return;const auto left=std::max<std::int64_t>(0,std::max<std::int64_t>(0,r.x)-originX),top=std::max<std::int64_t>(0,std::max<std::int64_t>(0,r.y)-originY),right=std::min<std::int64_t>(std::int64_t(grid.columns)*grid.tileWidth,std::min<std::int64_t>(width_,std::int64_t(r.x)+r.w)-originX),bottom=std::min<std::int64_t>(std::int64_t(grid.rows)*grid.tileHeight,std::min<std::int64_t>(height_,std::int64_t(r.y)+r.h)-originY);if(right<=left||bottom<=top)return;for(auto y=top/grid.tileHeight;y<(bottom+grid.tileHeight-1)/grid.tileHeight;++y)for(auto x=left/grid.tileWidth;x<(right+grid.tileWidth-1)/grid.tileWidth;++x)visit(std::size_t(y)*grid.columns+std::size_t(x));};
 visitCells(current,[&](std::size_t index){const auto& cell=grid.cells[index];if(!cell||cell->tilesetId!=original.id)return;const auto source=sourceIndex.find(cell->tileId);if(!source)return;const auto left=std::int64_t(originX)+int(index%grid.columns)*grid.tileWidth,top=std::int64_t(originY)+int(index/grid.columns)*grid.tileHeight;
  for(int y=0;y<grid.tileHeight;++y)for(int x=0;x<grid.tileWidth;++x){if(left+x<0||top+y<0||left+x>=width_||top+y>=height_)continue;const auto at=std::size_t(top+y)*width_+std::size_t(left+x);if(g.preview[at]==g.tilemapBaseline[at])continue;auto it=originals.find(cell->tileId);if(it==originals.end())it=originals.emplace(cell->tileId,tiles::readTile(original,*source)).first;auto mapped=tiles::sourcePoint(x,y,grid.tileWidth,grid.tileHeight,*cell);auto edit=modified.find(cell->tileId);if(edit==modified.end())edit=modified.emplace(cell->tileId,it->second).first;edit->second[std::size_t(mapped.second)*grid.tileWidth+mapped.first]=g.preview[at];}
 });
 std::set<std::string> affected(previewTileIds.begin(),previewTileIds.end());for(const auto& entry:modified)affected.insert(entry.first);
 for(const auto& id:affected){auto edit=modified.find(id);if(edit!=modified.end())tiles::writeTile(target,id,edit->second);else if(auto index=sourceIndex.find(id))tiles::writeTile(target,id,tiles::readTile(original,*index));}
 previewTileIds.clear();tilemapRegions.clear();for(const auto& entry:modified)previewTileIds.push_back(entry.first);
 auto addRegion=[&](PixelRegion r){const int left=std::clamp(r.x,0,width_),top=std::clamp(r.y,0,height_),right=std::clamp(r.x+r.w,0,width_),bottom=std::clamp(r.y+r.h,0,height_);if(right<=left||bottom<=top)return;r={left,top,right-left,bottom-top};for(const auto& old:tilemapRegions)if(old.x==r.x&&old.y==r.y&&old.w==r.w&&old.h==r.h)return;if(tilemapRegions.size()<256)tilemapRegions.push_back(r);else{auto& bounds=tilemapRegions.front();bounds.include(r.x,r.y);bounds.include(r.x+r.w-1,r.y+r.h-1);for(std::size_t i=1;i<tilemapRegions.size();++i){const auto old=tilemapRegions[i];bounds.include(old.x,old.y);bounds.include(old.x+old.w-1,old.y+old.h-1);}tilemapRegions.resize(1);}};
 tiles::Catalog catalog(state.tilesets);std::set<std::size_t> changedCels;
 for(const auto& id:affected){const auto references=g.tilemapReferences.find(id);if(references==g.tilemapReferences.end())continue;for(const auto& ref:references->second){auto& c=state.cels[ref.first];const auto& map=*c.tilemap;const auto index=ref.second;const auto& cell=map.cells[index];const auto pixels=tiles::cellPixels(cell,map.tileWidth,map.tileHeight,catalog,colorMode_==color_mode::Mode::Grayscale);const int left=int(index%map.columns)*map.tileWidth,top=int(index/map.columns)*map.tileHeight;for(int y=0;y<map.tileHeight;++y)std::copy_n(pixels.begin()+std::size_t(y)*map.tileWidth,map.tileWidth,c.surface->pixels.begin()+std::size_t(top+y)*c.surface->width+left);changedCels.insert(ref.first);if(modified.count(id))addRegion({c.surface->offsetX+left,c.surface->offsetY+top,map.tileWidth,map.tileHeight});}}
 if(g.tilemapMode==tiles::Mode::Hybrid){std::set<std::size_t> rawCells;visitCells(current,[&](std::size_t i){rawCells.insert(i);});visitCells(tilemapRawRegion,[&](std::size_t i){rawCells.insert(i);});const auto rawCel=display.cels_.at(g.celId);auto* surface=state.cels[rawCel].surface?&*state.cels[rawCel].surface:nullptr;if(surface)changedCels.insert(rawCel);if(surface)for(const auto index:rawCells){if(grid.cells[index]&&grid.cells[index]->tilesetId==original.id)continue;const int left=int(index%grid.columns)*grid.tileWidth,top=int(index/grid.columns)*grid.tileHeight;bool changed=false;for(int y=0;y<grid.tileHeight;++y)for(int x=0;x<grid.tileWidth;++x){const auto wx=std::int64_t(originX)+left+x,wy=std::int64_t(originY)+top+y;if(wx<0||wy<0||wx>=width_||wy>=height_)continue;const auto at=std::size_t(wy)*width_+std::size_t(wx);surface->pixels[std::size_t(top+y)*surface->width+left+x]=g.preview[at];changed|=g.preview[at]!=g.tilemapBaseline[at];}if(changed)addRegion({originX+left,originY+top,grid.tileWidth,grid.tileHeight});}tilemapRawRegion=current;}
 for(const auto ci:changedCels){const auto& id=state.cels[ci].id;display.selectionContent_.erase(id);display.visibleContent_.erase(id);++display.thumbnailStorage_[id].revision;}display.invalidateCompositeOrder();g.tilemapDisplay=std::move(display);g.previewTileIds.swap(previewTileIds);g.tilemapRegions.swap(tilemapRegions);g.tilemapRawRegion=tilemapRawRegion;
}
bool Document::commitTilemapPreview(){
 if(!gradient_||!tilemapPreviewValid()){cancelGradient();return false;}const auto& g=*gradient_;if(g.contentRevision!=contentRevision_||g.layerId!=layer().id||g.frameId!=frame().id||!selectionEqual(g.selection,selection_)){cancelGradient();return false;}
 // Suspend the preview while admitting the same frozen canonical transaction.
 auto pending=std::move(gradient_);gradient_.reset();++gradientRevision_;
 try{const auto mode=pending->tilemapMode;const auto result=commitTilemapPixelCanvas(pending->tilemapBaseline,pending->preview,pending->shape?U"绘制形状":U"渐变",{},false,nullptr,nullptr,mode==tiles::Mode::Create&&linkedCreateSelectionAvailable(false),mode==tiles::Mode::Edit&&linkedEditSelectionAvailable(false),mode==tiles::Mode::Hybrid&&linkedHybridSelectionAvailable(false));if(!result)cancelGradient();return result;}
 catch(...){gradient_=std::move(pending);++gradientRevision_;throw;}
}
}

namespace moon {
bool Document::tilemapCellOwnerSupported(const std::string& celId,bool allowOffset,bool allowLinkedCels)const{
 const auto* selected=timeline_.findCelById(celId);if(!selected)return false;
 const auto resolved=timeline_.resolveSurface(celId);if(resolved.issue!=timeline::LinkIssue::None||!resolved.source||!resolved.surface)return false;
 const auto* owner=allowLinkedCels?resolved.source:selected;
 if(!owner->tilemap||!owner->surface||owner->linkedCelId||owner->runtimeSharedCelId)return false;
 if(selected->layerId!=owner->layerId)return false;
 const auto& l=timeline_.state().layers[timeline_.layerIndex(owner->layerId)];if(l.kind!="tilemap"||!l.linkedContentId.empty())return false;
 const auto& g=*owner->tilemap;const auto& surface=*owner->surface;
 if((!allowOffset&&(surface.offsetX||surface.offsetY))||surface.width!=g.columns*g.tileWidth||surface.height!=g.rows*g.tileHeight||surface.pixels.size()!=std::size_t(surface.width)*surface.height)return false;
 for(const auto& other:timeline_.state().cels)if(other.id!=owner->id){const auto r=timeline_.resolveSurface(other.id);if(r.source&&r.source->id==owner->id){
  // Same-layer explicit and runtime links resolve one canonical grid.
  // Runtime links are serialized as independent snapshots by the existing encoder.
  if(!allowLinkedCels||r.issue!=timeline::LinkIssue::None||other.layerId!=owner->layerId||(!other.linkedCelId&&!other.runtimeSharedCelId)||other.surface||(other.linkedCelId&&other.runtimeSharedCelId))return false;
  auto* cursor=&other;std::size_t steps=0;while(cursor->id!=owner->id){if(++steps>timeline_.state().cels.size()||cursor->layerId!=owner->layerId||(!cursor->linkedCelId&&!cursor->runtimeSharedCelId)||(cursor->linkedCelId&&cursor->runtimeSharedCelId)||cursor->surface)return false;cursor=timeline_.findCelById(cursor->runtimeSharedCelId?*cursor->runtimeSharedCelId:*cursor->linkedCelId);if(!cursor)return false;}
 }else if(r.surface&&r.surface->pixels.identity()==surface.pixels.identity())return false;}
 return true;
}

bool Document::tilemapDeltaSupported()const{
 // Preserve the old normalization behavior for unusual imported cache/link
 // layouts. Ordinary native create/convert grids use this incremental path.
 if(timeline_.hasLinkedLayers())return false;
 std::set<const void*> owners;
 for(const auto& c:timeline_.state().cels){const auto& l=timeline_.state().layers[timeline_.layerIndex(c.layerId)];if(l.kind!="tilemap")continue;if(!c.tilemap||!c.surface||c.linkedCelId||c.runtimeSharedCelId)return false;const auto& g=*c.tilemap;const auto& r=*c.surface;if(r.offsetX||r.offsetY||r.width!=g.columns*g.tileWidth||r.height!=g.rows*g.tileHeight||r.pixels.size()!=std::size_t(r.width)*r.height||!owners.insert(r.pixels.identity()).second)return false;}
 return true;
}
std::size_t Document::TilemapPixelHistory::bytes()const{
 // Native owned representations of legacy tilemapTilesetEditBytes.
 std::size_t size=sizeof(TilemapPixelHistory)+celId.size();
 for(const auto* set:{&beforeSet,&afterSet}){size+=sizeof(tiles::Tileset)+set->id.size()+set->name.size()*sizeof(char32_t)+set->pixels.size()*sizeof(Pixel);for(const auto& id:set->tileIds)size+=sizeof(std::string)+id.size();for(const auto& slot:set->tileSlots)size+=sizeof(slot)+(slot?slot->size():0);}
 for(const auto& c:cells){size+=sizeof(CellChange);for(const auto* cell:{&c.before,&c.after})if(*cell)size+=(*cell)->tilesetId.size()+(*cell)->tileId.size();}
 for(const auto& id:changedTileIds)size+=sizeof(std::string)+id.size();return size;
}
void Document::applyTilemapPixelHistory(const Edit& edit,bool forward){
 if(!edit.tilemapPixels()||!edit.tileHistory.beforeTileSelection||!edit.tileHistory.afterTileSelection||!edit.beforeSelection||!edit.afterSelection||!edit.beforeTimelineSelection||!edit.afterTimelineSelection||!edit.beforeFrameAnchor||!edit.afterFrameAnchor||!edit.layerHistory.beforeGroupUi||!edit.layerHistory.afterGroupUi)throw std::logic_error("Incomplete incremental tilemap history context");
 const auto& h=*edit.tilemapPixels();auto& state=timeline_.state_;auto set=std::find_if(state.tilesets.begin(),state.tilesets.end(),[&](const auto& value){return value.id==h.beforeSet.id;});const auto owner=timeline_.cels_.find(h.celId);
 if(set==state.tilesets.end()||owner==timeline_.cels_.end()||!state.cels[owner->second].tilemap||!((h.linkedEditSelection||h.linkedHybridSelection)?(h.tilesetEdit&&tilemapCellOwnerSupported(h.celId,true,true)&&tilemapPixelReferenceOwnersSupported(h.beforeSet.id)):(h.linkedCreateSelection?(h.tilesetEdit&&tilemapCellOwnerSupported(h.celId,h.cellOffsetLayout,true)&&(h.cellOffsetLayout||raster::fullCanvas(*state.cels[owner->second].surface,width_,height_))):(h.independentCellOwner&&!h.tilesetEdit?tilemapCellOwnerSupported(h.celId,h.cellOffsetLayout,h.linkedCellOwner):tilemapDeltaSupported()))))throw std::logic_error("Invalid incremental tilemap history target");
 const auto ownerIndex=owner->second;auto& grid=*state.cels[ownerIndex].tilemap;
 // Every allocation and validation precedes the first authority mutation.
 std::optional<tiles::Tileset> stagedSet;if(h.tilesetEdit)stagedSet=forward?h.afterSet:h.beforeSet;
 struct CellValue{std::size_t index;std::optional<tiles::Cell> value;};std::vector<CellValue> cells;cells.reserve(h.cells.size());
 for(const auto& c:h.cells){if(c.index>=grid.cells.size())throw std::logic_error("Invalid incremental tile cell index");cells.push_back({c.index,forward?c.after:c.before});}
 std::sort(cells.begin(),cells.end(),[](const auto& a,const auto& b){return a.index<b.index;});
 auto cellValue=[&](std::size_t ci,std::size_t index)->const std::optional<tiles::Cell>&{if(ci==ownerIndex){const auto found=std::lower_bound(cells.begin(),cells.end(),index,[](const auto& a,std::size_t i){return a.index<i;});if(found!=cells.end()&&found->index==index)return found->value;}return state.cels[ci].tilemap->cells[index];};
 tiles::Catalog catalog(state.tilesets);if(stagedSet){catalog.sets[stagedSet->id]=&*stagedSet;catalog.indexes.insert_or_assign(stagedSet->id,tiles::Index(*stagedSet));}
 const std::set<std::string> changedIds(h.changedTileIds.begin(),h.changedTileIds.end());
 struct CachePatch{std::size_t cel,index;std::vector<Pixel> pixels;};std::vector<CachePatch> patches;std::set<std::size_t> changedCels;
 for(std::size_t ci=0;ci<state.cels.size();++ci){const auto& c=state.cels[ci];if(!c.tilemap||!c.surface)continue;std::set<std::size_t> indexes;if(ci==ownerIndex)for(const auto& value:cells)indexes.insert(value.index);
  if(!changedIds.empty())for(std::size_t index=0;index<c.tilemap->cells.size();++index){const auto& value=cellValue(ci,index);if(value&&value->tilesetId==h.beforeSet.id&&changedIds.count(value->tileId))indexes.insert(index);}
  for(const auto index:indexes){const auto& value=cellValue(ci,index);if(value){const auto entry=catalog.sets.find(value->tilesetId);if(entry==catalog.sets.end()||entry->second->tileWidth!=c.tilemap->tileWidth||entry->second->tileHeight!=c.tilemap->tileHeight||!catalog.indexes.at(value->tilesetId).find(value->tileId))throw std::logic_error("Invalid incremental tile reference");}patches.push_back({ci,index,tiles::cellPixels(value,c.tilemap->tileWidth,c.tilemap->tileHeight,catalog,colorMode_==color_mode::Mode::Grayscale)});changedCels.insert(ci);}
 }
 auto pixelsSelection=edit.pixelSelectionHistory.pixelSelectionEdit?(forward?edit.pixelSelectionHistory.afterPixelsSelection:edit.pixelSelectionHistory.beforePixelsSelection):std::optional<SelectionMask>{};
 auto selected=forward?*edit.tileHistory.afterTileSelection:*edit.tileHistory.beforeTileSelection;auto active=forward?edit.afterActive:edit.beforeActive;auto frame=forward?edit.afterFrame:edit.beforeFrame;auto frames=forward?*edit.afterSelection:*edit.beforeSelection;auto selection=forward?*edit.afterTimelineSelection:*edit.beforeTimelineSelection;auto anchor=forward?*edit.afterFrameAnchor:*edit.beforeFrameAnchor;auto groupUi=forward?*edit.layerHistory.afterGroupUi:*edit.layerHistory.beforeGroupUi;
 if(!timeline_.hasLayer(active)||!timeline_.hasFrame(frame))throw std::logic_error("Missing tilemap history activity");
 const bool sameView=activeLayerId_==active&&activeFrameId_==frame;
 std::vector<double> opacities;opacities.reserve(state.layers.size());for(const auto& layer:state.layers)opacities.push_back(frameCelOpacity(timeline_,layer,frame));
 // Prime only affected cache stamps before the nonthrowing apply phase.
 for(const auto ci:changedCels)timeline_.thumbnailStorage(state.cels[ci].id);
 if(stagedSet)*set=std::move(*stagedSet);for(auto& value:cells)grid.cells[value.index].swap(value.value);
 for(const auto& patch:patches){auto& c=state.cels[patch.cel];const auto& map=*c.tilemap;const auto left=patch.index%map.columns*map.tileWidth,top=patch.index/map.columns*map.tileHeight;auto& pixels=static_cast<std::vector<Pixel>&>(c.surface->pixels);for(int y=0;y<map.tileHeight;++y)std::copy_n(patch.pixels.begin()+std::size_t(y)*map.tileWidth,map.tileWidth,pixels.begin()+(top+y)*c.surface->width+left);++tilemapCacheCellWrites_;}
 for(const auto ci:changedCels){const auto& id=state.cels[ci].id;timeline_.selectionContent_.erase(id);timeline_.visibleContent_.erase(id);++timeline_.thumbnailStorage_.at(id).revision;}
 tileSelection_=std::move(selected);activeLayerId_=std::move(active);activeFrameId_=std::move(frame);selectedFrames_=std::move(frames);timelineSelection_=std::move(selection);frameAnchor_=std::move(anchor);selectedGroupIds_=std::move(groupUi.selected);collapsedGroupIds_=std::move(groupUi.collapsed);selectedGroupId_=std::move(groupUi.focus);for(std::size_t i=0;i<state.layers.size();++i)state.layers[i].opacity=opacities[i];
 if(edit.pixelSelectionHistory.pixelSelectionEdit)setSelectionValue(std::move(pixelsSelection));
 // Reference-only edits affect complete patched cells. Resource edits and
 // activity changes retain the full-view invalidation contract.
 if(h.tilesetEdit||!sameView)change_={0,0,width_,height_};
 else for(const auto& patch:patches){const auto& c=state.cels[patch.cel];const auto& map=*c.tilemap;const auto left=std::max<std::int64_t>(0,std::int64_t(c.surface->offsetX)+std::int64_t(patch.index%map.columns)*map.tileWidth),top=std::max<std::int64_t>(0,std::int64_t(c.surface->offsetY)+std::int64_t(patch.index/map.columns)*map.tileHeight);const auto right=std::min<std::int64_t>(width_,std::int64_t(c.surface->offsetX)+std::int64_t(patch.index%map.columns+1)*map.tileWidth),bottom=std::min<std::int64_t>(height_,std::int64_t(c.surface->offsetY)+std::int64_t(patch.index/map.columns+1)*map.tileHeight);if(right>left&&bottom>top){change_.include(int(left),int(top));change_.include(int(right-1),int(bottom-1));}}

}
bool Document::commitTilemapPixelCanvas(const std::vector<Pixel>& baseline,const std::vector<Pixel>& canvas,std::u32string label,std::optional<std::size_t> editCell,bool clearPixelSelection,const std::optional<SelectionMask>* beforePixels,const std::optional<SelectionMask>* afterPixels,bool linkedCreateSelection,bool linkedEditSelection,bool linkedHybridSelection,bool linkedCreateFloating,bool linkedEditFloating,bool linkedHybridFloating,bool paintFloating,const tiles::CellPixelEdits* regional){
 struct TileIdGuard{std::uint64_t& value;std::uint64_t before;bool applied=false;~TileIdGuard(){if(!applied)value=before;}} ids{nextTileId_,nextTileId_};
 if((linkedCreateSelection&&!linkedCreateSelectionAvailable(false))||(linkedEditSelection&&!linkedEditSelectionAvailable(false))||(linkedHybridSelection&&!linkedHybridSelectionAvailable(false))||(linkedCreateFloating&&(!beforePixels||!afterPixels||!linkedCreateSelectionAvailable(false,paintFloating)))||(linkedEditFloating&&(!beforePixels||!afterPixels||!editCell||!linkedEditSelectionAvailable(false)))||(linkedHybridFloating&&(!beforePixels||!afterPixels||!linkedHybridSelectionAvailable(false)))||(int(linkedCreateSelection)+int(linkedEditSelection)+int(linkedHybridSelection)+int(linkedCreateFloating)+int(linkedEditFloating)+int(linkedHybridFloating)>1))return false;const bool linkedPixelSelection=linkedCreateSelection||linkedEditSelection||linkedHybridSelection||linkedCreateFloating||linkedEditFloating||linkedHybridFloating;const auto* target=linkedPixelSelection?timeline_.resolveSurface(cel().id).source:&cel();const auto count=std::size_t(width_)*height_;if((!regional&&(baseline.size()!=count||canvas.size()!=count))||!target||!target->tilemap)return false;
 const auto& state=timeline_.state();const auto set=std::find_if(state.tilesets.begin(),state.tilesets.end(),[&](const auto& t){return t.id==layer().tilemapTilesetId;});if(set==state.tilesets.end())return false;
 const auto& sourceGrid=*target->tilemap;auto nextGrid=sourceGrid;auto nextSet=*set;std::vector<Pixel> before,after;if(!regional){before=tiles::render(sourceGrid,state.tilesets,colorMode_==color_mode::Mode::Grayscale);after=before;}const auto stride=std::size_t(sourceGrid.columns)*sourceGrid.tileWidth;std::vector<std::size_t> indexes;
 const int originX=target->surface->offsetX,originY=target->surface->offsetY;
 if(regional){for(const auto& item:*regional)indexes.push_back(item.first);}else for(int y=0;y<height_;++y)for(int x=0;x<width_;++x){const auto lx=std::int64_t(x)-originX,ly=std::int64_t(y)-originY;if(lx<0||ly<0||lx>=stride||ly>=sourceGrid.rows*sourceGrid.tileHeight)continue;const auto at=std::size_t(y)*width_+x;if(canvas[at]==baseline[at])continue;after[std::size_t(ly)*stride+std::size_t(lx)]=canvas[at];indexes.push_back(std::size_t(ly/sourceGrid.tileHeight)*sourceGrid.columns+std::size_t(lx/sourceGrid.tileWidth));}
 if(indexes.empty())return false;std::sort(indexes.begin(),indexes.end());indexes.erase(std::unique(indexes.begin(),indexes.end()),indexes.end());std::vector<std::string> changed;
 if(regional){if(!tiles::applyCellPixelEdits(nextGrid,nextSet,tileSelection_.mode,indexes,[&](std::size_t i){return regional->at(i);},[&]{return uniqueTileId("tile");},&changed))return false;}else if(!tiles::applyPixelEdit(nextGrid,nextSet,before,after,paintFloating?tiles::Mode::Create:tileSelection_.mode,indexes,[&]{return uniqueTileId("tile");},editCell,&changed))return false;
 auto selected=tileSelection_;if(!changed.empty()){selected.tilesetId=nextSet.id;selected.primary=changed.back();if(!tiles::Index(nextSet).find(selected.secondary))selected.secondary=selected.primary;}
 if(!tilemapDeltaSupported()&&!linkedPixelSelection){auto next=state;next.cels[timeline_.cels_.at(cel().id)].tilemap=std::move(nextGrid);*std::find_if(next.tilesets.begin(),next.tilesets.end(),[&](const auto& t){return t.id==nextSet.id;})=std::move(nextSet);ids.applied=true;cancelGradient();return commitTilemapState(std::move(next),selected,std::move(label),{},clearPixelSelection);}
 Edit edit{{},state_,nextState_};TilemapPixelHistory payload;payload.celId=target->id;payload.cellOffsetLayout=paintFloating||linkedCreateSelection||linkedCreateFloating;payload.linkedCreateSelection=linkedCreateSelection||linkedCreateFloating;payload.linkedEditSelection=linkedEditSelection||linkedEditFloating;payload.linkedHybridSelection=linkedHybridSelection||linkedHybridFloating;payload.beforeSet=*set;payload.afterSet=std::move(nextSet);payload.changedTileIds=std::move(changed);for(const auto i:indexes)if(sourceGrid.cells[i]!=nextGrid.cells[i])payload.cells.push_back({i,sourceGrid.cells[i],std::move(nextGrid.cells[i])});edit.terminalHistory=std::make_shared<const TilemapPixelHistory>(std::move(payload));
 edit.tileHistory.beforeTileSelection=tileSelection_;edit.tileHistory.afterTileSelection=std::move(selected);edit.beforeActive=edit.afterActive=activeLayerId_;edit.beforeFrame=edit.afterFrame=activeFrameId_;edit.beforeSelection=edit.afterSelection=selectedFrames_;edit.beforeTimelineSelection=edit.afterTimelineSelection=timelineSelection_;edit.beforeFrameAnchor=edit.afterFrameAnchor=frameAnchor_;edit.layerHistory.beforeGroupUi=edit.layerHistory.afterGroupUi=GroupUiSnapshot{selectedGroupIds_,collapsedGroupIds_,selectedGroupId_};
 if(beforePixels&&afterPixels){edit.pixelSelectionHistory.pixelSelectionEdit=true;edit.pixelSelectionHistory.beforePixelsSelection=*beforePixels;edit.pixelSelectionHistory.afterPixelsSelection=*afterPixels;}else if(clearPixelSelection){edit.pixelSelectionHistory.pixelSelectionEdit=true;edit.pixelSelectionHistory.beforePixelsSelection=selection_;edit.pixelSelectionHistory.afterPixelsSelection.reset();}
 reserveHistoryEntries();edit.label.reserve(std::max(label.size(),historyLabelOverride_.size()));applyEdit(edit,true);ids.applied=true;cancelGradient();publishChange();pushEdit(std::move(edit),std::move(label));return true;
}
bool Document::tilemapPixelReferenceOwnersSupported(const std::string& tilesetId)const{
 // Preflight every reference before publishing an Edit source tile. No cache normalization.
 for(const auto& c:timeline_.state().cels){const auto r=timeline_.resolveSurface(c.id);if(!r.source||!r.source->tilemap)continue;bool affected=false;for(const auto& cell:r.source->tilemap->cells)if(cell&&cell->tilesetId==tilesetId){affected=true;break;}if(affected&&!tilemapCellOwnerSupported(c.id,true,true))return false;}
 return true;
}
bool Document::linkedHybridSelectionAvailable(bool requireSelection)const{
 // Hybrid source edits preflight every reference owner before the gesture and publication.
 if((requireSelection&&!selection_)||active()||!activeMaskId_.empty()||layer().kind!="tilemap"||tileSelection_.mode!=tiles::Mode::Hybrid||hasSelectedGroups()||!tilemapCellOwnerSupported(cel().id,true,true)||!tilemapPixelReferenceOwnersSupported(layer().tilemapTilesetId))return false;
 const auto layers=selectedLayerIdsWithGroups();if(layers.size()>1||(!layers.empty()&&layers.front()!=activeLayerId_)||!selectedFrames_.empty()||timelineSelection_.cels.size()>1||(!timelineSelection_.cels.empty()&&timelineSelection_.cels.front()!=cel().id))return false;
 return true;
}
bool Document::linkedEditSelectionAvailable(bool requireSelection)const{
 // Static Delete/Cut use all changed cells; the pointer Edit anchor is not involved.
 if((requireSelection&&!selection_)||active()||!activeMaskId_.empty()||layer().kind!="tilemap"||tileSelection_.mode!=tiles::Mode::Edit||hasSelectedGroups()||!tilemapCellOwnerSupported(cel().id,true,true)||!tilemapPixelReferenceOwnersSupported(layer().tilemapTilesetId))return false;
 const auto layers=selectedLayerIdsWithGroups();if(layers.size()>1||(!layers.empty()&&layers.front()!=activeLayerId_)||!selectedFrames_.empty()||timelineSelection_.cels.size()>1||(!timelineSelection_.cels.empty()&&timelineSelection_.cels.front()!=cel().id))return false;
 return true;
}
bool Document::linkedCreateSelectionAvailable(bool requireSelection,bool paintTransform)const{
 // Create and approved Paint transforms retain fixed grids with world offsets/padding.
 if((requireSelection&&!selection_)||active()||!activeMaskId_.empty()||layer().kind!="tilemap"||tileSelection_.mode!=(paintTransform?tiles::Mode::Paint:tiles::Mode::Create)||hasSelectedGroups()||!tilemapCellOwnerSupported(cel().id,true,true))return false;
 const auto layers=selectedLayerIdsWithGroups();if(layers.size()>1||(!layers.empty()&&layers.front()!=activeLayerId_)||!selectedFrames_.empty()||timelineSelection_.cels.size()>1||(!timelineSelection_.cels.empty()&&timelineSelection_.cels.front()!=cel().id))return false;
 return true;
}
bool Document::tilemapSelectionTransformAvailable()const{
 // Paint transforms use the user-approved Create resource transaction.
 return ((tilemapDeltaSupported()&&tilemapSelectionCutAvailable())||linkedCreateSelectionAvailable()||linkedEditSelectionAvailable()||linkedHybridSelectionAvailable()||linkedCreateSelectionAvailable(true,true))&&(tileSelection_.mode==tiles::Mode::Create||tileSelection_.mode==tiles::Mode::Edit||tileSelection_.mode==tiles::Mode::Hybrid||tileSelection_.mode==tiles::Mode::Paint)&&!layerEffectivelyLocked(layer())&&layerEffectivelyVisible(layer());
}
bool Document::tilemapSelectionCutAvailable()const{
 // Already supported mixed-document clipboard paste keeps legacy copy/cancel-only Cut.
 if(selection_&&activeMaskId_.empty()&&floating_&&floating_->clipboard&&!floating_->tilemap&&floating_->maskId.empty()&&layer().kind.empty())return true;
 const bool createPending=floating_&&floating_->tilemap&&tileSelection_.mode==floating_->tilemapMode&&(floating_->tilemapMode==tiles::Mode::Create||floating_->tilemapMode==tiles::Mode::Edit||floating_->tilemapMode==tiles::Mode::Hybrid||floating_->tilemapMode==tiles::Mode::Paint);
 // Paint Cut only copies the resolved source and completes selection; its
 // pixel deletion is rejected by legacy. Explicit same-layer chains are read-only here.
 const bool paintCopyOnly=tileSelection_.mode==tiles::Mode::Paint&&!active()&&tilemapCellOwnerSupported(cel().id,true,true);
 if(selection_&&activeMaskId_.empty()&&layer().kind=="tilemap"&&paintCopyOnly)return true;
 if(!selection_||(active()&&!createPending)||!activeMaskId_.empty()||layer().kind!="tilemap"||hasSelectedGroups()||!(paintCopyOnly||(floating_&&(linkedCreateFloatingSupported(*floating_)||linkedEditFloatingSupported(*floating_)||linkedHybridFloatingSupported(*floating_)))||linkedCreateSelectionAvailable()||linkedEditSelectionAvailable()||linkedHybridSelectionAvailable()||tilemapDeltaSupported()))return false;
 const auto layers=selectedLayerIdsWithGroups();if(layers.size()>1||(!layers.empty()&&layers.front()!=activeLayerId_))return false;
 if(!selectedFrames_.empty())return false;
 if(timelineSelection_.cels.size()>1||(!timelineSelection_.cels.empty()&&timelineSelection_.cels.front()!=cel().id))return false;
 return true;
}
bool Document::tilemapPaintSelectionDeleteBlocked()const{
 // legacy tools-fill.clearSelection first tests lock/content intersection; only
 // an edit reaching commitPixelEdit produces Paint's rasterization message.
 if(tileSelection_.mode!=tiles::Mode::Paint||!tilemapSelectionCutAvailable()||layerEffectivelyLocked(layer()))return false;
 // Legacy multi-target delete filters special layers rather than attempting a Paint pixel edit.
 const auto layers=selectedLayerIdsWithGroups();if(layers.size()>1||selectedFrames_.size()>1||timelineSelection_.cels.size()>1)return false;
 if(!selectedFrames_.empty()&&layers.empty()){int editable=0;for(const auto& l:timeline_.state().layers)if(l.kind.empty()&&layerEffectivelyVisible(l)&&!layerEffectivelyLocked(l))++editable;if(editable>1)return false;}

 const auto clamped=rectangleSelection(selection_->x,selection_->y,selection_->width,selection_->height,width_,height_);if(!clamped)return false;
 const auto pixels=canvasPixels();int left=width_,top=height_,right=-1,bottom=-1;
 for(int y=0;y<height_;++y)for(int x=0;x<width_;++x)if(pixels[std::size_t(y)*width_+x]>>24){left=std::min(left,x);top=std::min(top,y);right=std::max(right,x);bottom=std::max(bottom,y);}
 if(right<left)return false;left=std::max(left,clamped->x);top=std::max(top,clamped->y);right=std::min(right,clamped->x+clamped->width-1);bottom=std::min(bottom,clamped->y+clamped->height-1);if(right<left||bottom<top)return false;
 if(!selection_->mask.empty())return true;
 for(int y=top;y<=bottom;++y)for(int x=left;x<=right;++x)if(pixels[std::size_t(y)*width_+x]!=0)return true;
 return false;
}
bool Document::deleteTilemapSelectionPixels(){
 if(!selection_||active()||!activeMaskId_.empty()||layer().kind!="tilemap"||tileSelection_.mode==tiles::Mode::Paint||layerEffectivelyLocked(layer()))return false;
 const bool linkedCreate=linkedCreateSelectionAvailable(),linkedEdit=linkedEditSelectionAvailable(),linkedHybrid=linkedHybridSelectionAvailable();if(!tilemapDeltaSupported()&&!linkedCreate&&!linkedEdit&&!linkedHybrid)return false;
 const auto clamped=rectangleSelection(selection_->x,selection_->y,selection_->width,selection_->height,width_,height_);if(!clamped)return false;
 const auto baseline=canvasPixels();auto canvas=baseline;int left=width_,top=height_,right=-1,bottom=-1;
 for(int y=0;y<height_;++y)for(int x=0;x<width_;++x)if(baseline[std::size_t(y)*width_+x]>>24){left=std::min(left,x);top=std::min(top,y);right=std::max(right,x);bottom=std::max(bottom,y);}
 if(right<left)return false;left=std::max(left,clamped->x);top=std::max(top,clamped->y);right=std::min(right,clamped->x+clamped->width-1);bottom=std::min(bottom,clamped->y+clamped->height-1);
 for(int y=top;y<=bottom;++y)for(int x=left;x<=right;++x)if(selectionContains(selection_,x,y))canvas[std::size_t(y)*width_+x]=0;
 return commitTilemapPixelCanvas(baseline,canvas,U"删除选区",{},true,nullptr,nullptr,linkedCreate,linkedEdit,linkedHybrid);
}

}


namespace moon {
namespace {
Point freeSourceInverse(const free_tiles::Instance& i,int x,int y){
 if(i.flipHorizontal)x=-x-1;if(i.flipVertical)y=-y-1;
 const int a=x,b=y;switch(i.rotation){case 1:x=b;y=-a-1;break;case 2:x=-a-1;y=-b-1;break;case 3:x=-b-1;y=a;break;}return {x,y};
}
std::vector<Point> freeSourceLinePoints(Point from,Point to,bool balanced){
 if(!balanced){std::vector<Point> points;int x=from.x,y=from.y;const int dx=std::abs(to.x-from.x),dy=std::abs(to.y-from.y),sx=from.x<to.x?1:-1,sy=from.y<to.y?1:-1;int error=dx-dy;for(;;){points.push_back({x,y});if(x==to.x&&y==to.y)break;const int twice=2*error;if(twice>-dy){error-=dy;x+=sx;}if(twice<dx){error+=dx;y+=sy;}}return points;}
 const int deltaX=std::abs(to.x-from.x),deltaY=std::abs(to.y-from.y);const bool xMajor=deltaX>=deltaY,reverse=xMajor?from.x>to.x:from.y>to.y;const Point start=reverse?to:from,end=reverse?from:to;const int majorLength=(xMajor?std::abs(end.x-start.x):std::abs(end.y-start.y))+1,minorSteps=xMajor?std::abs(end.y-start.y):std::abs(end.x-start.x),stairCount=minorSteps+1,minorDirection=xMajor?(end.y>=start.y?1:-1):(end.x>=start.x?1:-1);std::vector<Point> points;points.reserve(std::size_t(majorLength));int majorOffset=0;
 for(int stair=0;stair<stairCount;++stair){const int stairEnd=int(std::floor(double((stair+1)*majorLength)/stairCount));while(majorOffset<stairEnd){points.push_back(xMajor?Point{start.x+majorOffset,start.y+stair*minorDirection}:Point{start.x+stair*minorDirection,start.y+majorOffset});++majorOffset;}}
 if(reverse)std::reverse(points.begin(),points.end());return points;
}
const free_tiles::Source* freeSourceFor(const free_tiles::LayerData& data,const free_tiles::Instance& i){
 const auto& id=i.sourceId.empty()?i.tileId:i.sourceId;auto at=std::find_if(data.sources.begin(),data.sources.end(),[&](const auto& source){return source.id==id||source.tilesetId==id;});return at==data.sources.end()?nullptr:&*at;
}
const tiles::Tileset* freeSourceSet(const timeline::State& state,const std::string& id){auto it=std::find_if(state.tilesets.begin(),state.tilesets.end(),[&](const auto& t){return t.id==id;});return it==state.tilesets.end()?nullptr:&*it;}
const free_tiles::Instance* freeSourceHit(const timeline::State& state,const DocumentLayer& layer,const DocumentCel& cel,Point point){
 if(!layer.freeTiles||!cel.freeTiles||!cel.surface)return nullptr;
 for(auto it=cel.freeTiles->instances.rbegin();it!=cel.freeTiles->instances.rend();++it){if(!it->visible)continue;const auto source=freeSourceFor(*layer.freeTiles,*it);if(!source)continue;const auto set=freeSourceSet(state,source->tilesetId);if(!set)continue;const auto p=freeSourceInverse(*it,point.x-cel.surface->offsetX-it->x,point.y-cel.surface->offsetY-it->y);if(p.x>=source->offsetX&&p.y>=source->offsetY&&p.x<source->offsetX+set->tileWidth&&p.y<source->offsetY+set->tileHeight)return &*it;}
 return nullptr;
}
}
// Legacy workspace-free-tile-selection + canvas-input-free-tile. Selection is
// session state; placement history contains the target cel, never source pixels.
void Document::setFreeTilePaintMode(bool paint){
 if(active())return;
 tileSelection_.freePaint=paint;
 const auto clear=[&]{freeInstanceSelected_.clear();freeInstancePrimary_.clear();freeInstanceAnchor_.clear();freeInstanceSelectionFrame_=activeFrameId_;};
 if(paint){clear();return;}
 // workspace-commands-free-tile.setFreeTileMode: retain an editable primary,
 // then prefer the selected source, then the first editable stored instance.
 const auto* slot=timeline_.resolveSurface(cel().id).source;
 if(!activeMaskId_.empty()||layer().kind!="free-tile"||!layer().freeTiles||!slot||!slot->freeTiles){clear();return;}
 const auto& data=*layer().freeTiles;const auto& instances=slot->freeTiles->instances;
 const auto editable=[&](const auto& i){const auto* s=freeSourceFor(data,i);return i.visible&&!i.locked&&s&&s->visible&&!s->locked;};
 auto chosen=std::find_if(instances.begin(),instances.end(),[&](const auto& i){return editable(i)&&freeInstanceSelectionFrame_==activeFrameId_&&i.id==freeInstancePrimary_;});
 if(chosen==instances.end())chosen=std::find_if(instances.begin(),instances.end(),[&](const auto& i){const auto* s=freeSourceFor(data,i);return editable(i)&&(i.sourceId==tileSelection_.tilesetId||s->tilesetId==tileSelection_.tilesetId);});
 if(chosen==instances.end())chosen=std::find_if(instances.begin(),instances.end(),editable);
 if(chosen==instances.end()){clear();return;}
 const auto* source=freeSourceFor(data,*chosen);const auto* set=freeSourceSet(timeline_.state(),source->tilesetId);
 if(!set||set->tileIds.empty()){clear();return;}
 setSelectedTile(set->id,set->tileIds.front());
 freeInstanceSelected_={chosen->id};freeInstancePrimary_=freeInstanceAnchor_=chosen->id;freeInstanceSelectionFrame_=activeFrameId_;
}
bool Document::freeTileInstanceView()const{
 return freeInstanceViewLayer_==activeLayerId_&&activeMaskId_.empty()&&layer().kind=="free-tile"&&layer().freeTiles&&!layer().freeTiles->sources.empty();
}
bool Document::setFreeTileInstanceView(bool open){
 cancelStroke();
 if(open&&(layer().kind!="free-tile"||!layer().freeTiles||layer().freeTiles->sources.empty()||!freeTileCel().freeTiles))return false;
 freeInstanceViewLayer_=open?activeLayerId_:std::string{};
 freeInstanceSelected_.clear();freeInstancePrimary_.clear();freeInstanceAnchor_.clear();freeInstanceSelectionFrame_=activeFrameId_;
 if(open){exitAttachedMask();clearTimelineSelection();selectedGroupIds_.clear();selectedGroupId_.reset();}
 return true;
}
std::vector<std::string> Document::selectedFreeTileInstances()const{
 // Source Edit mode also owns a selection without opening the instance list.
 std::vector<std::string> result;if(!activeMaskId_.empty()||layer().kind!="free-tile"||!layer().freeTiles||freeInstanceSelectionFrame_!=activeFrameId_||!freeTileCel().freeTiles)return result;
 std::unordered_set<std::string> valid;for(const auto& i:freeTileCel().freeTiles->instances)valid.insert(i.id);
 for(const auto& id:freeInstanceSelected_)if(valid.count(id))result.push_back(id);
 return result;
}
std::string Document::primaryFreeTileInstance()const{
 const auto ids=selectedFreeTileInstances();return std::find(ids.begin(),ids.end(),freeInstancePrimary_)!=ids.end()?freeInstancePrimary_:ids.empty()?std::string{}:ids.back();
}
bool Document::selectFreeTileInstance(const std::string& id,int mode){
 if(active()||!freeTileInstanceView()||!freeTileCel().freeTiles)return false;
 const auto& instances=freeTileCel().freeTiles->instances;auto item=std::find_if(instances.begin(),instances.end(),[&](const auto& i){return i.id==id;});if(item==instances.end())return false;
 auto selected=selectedFreeTileInstances();std::string primary=id,anchor=id;
 if(mode==2){
  anchor=freeInstanceSelectionFrame_==activeFrameId_?freeInstanceAnchor_:std::string{};
  auto from=std::find_if(instances.begin(),instances.end(),[&](const auto& i){return i.id==anchor;});if(from==instances.end()){anchor=selected.empty()?id:selected.front();from=std::find_if(instances.begin(),instances.end(),[&](const auto& i){return i.id==anchor;});}
  selected.clear();const auto a=std::min(from,item),b=std::max(from,item);for(auto it=b;;--it){selected.push_back(it->id);if(it==a)break;}
 }else if(mode==1){auto found=std::find(selected.begin(),selected.end(),id);if(found==selected.end())selected.push_back(id);else selected.erase(found);if(selected.empty())selected.push_back(id);if(std::find(selected.begin(),selected.end(),id)==selected.end())primary=selected.back();}
 else selected={id};
 freeInstanceSelected_=std::move(selected);freeInstancePrimary_=primary;freeInstanceAnchor_=anchor;freeInstanceSelectionFrame_=activeFrameId_;
 const auto chosen=std::find_if(instances.begin(),instances.end(),[&](const auto& i){return i.id==primary;});const auto source=freeSourceFor(*layer().freeTiles,*chosen);if(source)setSelectedTileset(source->tilesetId);tileSelection_.freePaint=false;return true;
}
bool Document::beginFreeTileInstanceFlags(bool locked){
 if(active()||!freeTileInstanceView()||!freeTileCel().freeTiles||!freeTileCel().surface)return false;
 FreeTilePlacement draft{freeTileCel(),{}};draft.flagControl=locked?1:0;freeTilePlacement_=std::move(draft);return true;
}
bool Document::beginFreeTileInstanceProperties(const std::vector<std::string>& ids){
 if(active()||!freeTileInstanceView()||!freeTileCel().freeTiles||!freeTileCel().surface)return false;
 FreeTilePlacement draft{freeTileCel(),{}};draft.flagControl=2;
 for(const auto& id:ids)if(std::find(draft.movingIds.begin(),draft.movingIds.end(),id)==draft.movingIds.end()&&std::any_of(draft.before.freeTiles->instances.begin(),draft.before.freeTiles->instances.end(),[&](const auto& i){return i.id==id;}))draft.movingIds.push_back(id);
 if(draft.movingIds.empty())return false;freeTilePlacement_=std::move(draft);return true;
}
bool Document::previewFreeTileInstanceProperties(const FreeTileInstanceChanges& changes){
 if(!freeTileInstancePropertiesActive())return false;const auto& draft=*freeTilePlacement_;
 if(activeLayerId_!=draft.before.layerId||freeTileCel().id!=draft.before.id)return false;
 auto after=draft.before;const auto& data=*layer().freeTiles;
 // Legacy instanceAfterChanges always rebuilds the cumulative patch from the
 // transaction baseline. Position fields refer to transformed world bounds,
 // not the stored instance origin; rotation/mirror alone preserve that corner.
 const auto bounds=[&](const free_tiles::Instance& i,const free_tiles::Source& source,const tiles::Tileset& set){PixelRegion r;for(int y:{source.offsetY,source.offsetY+set.tileHeight-1})for(int x:{source.offsetX,source.offsetX+set.tileWidth-1}){const auto p=free_tiles::transform(i,x,y);r.include(after.surface->offsetX+i.x+p.first,after.surface->offsetY+i.y+p.second);}return r;};
 for(auto& i:after.freeTiles->instances){
  if(std::find(draft.movingIds.begin(),draft.movingIds.end(),i.id)==draft.movingIds.end())continue;
  const auto source=freeSourceFor(data,i);if(!source)continue;
  if(!i.locked){const auto set=freeSourceSet(timeline_.state(),source->tilesetId);if(!set)continue;const auto before=bounds(i,*source,*set);
   if(changes.rotation&&*changes.rotation>=0&&*changes.rotation<=3)i.rotation=*changes.rotation;
   if(changes.flipHorizontal)i.flipHorizontal=*changes.flipHorizontal;if(changes.flipVertical)i.flipVertical=*changes.flipVertical;
   const auto transformed=bounds(i,*source,*set);const auto x=std::int64_t(i.x)+changes.x.value_or(before.x)-transformed.x,y=std::int64_t(i.y)+changes.y.value_or(before.y)-transformed.y;
   if(std::abs(x)>free_tiles::MaxCoordinate||std::abs(y)>free_tiles::MaxCoordinate)return false;i.x=int(x);i.y=int(y);
  }
  // Own lock protects geometry only. Source/layer locks do not block these
  // properties; inherited opacity/blend stay absent when set to source values.
  if(changes.opacity&&std::isfinite(*changes.opacity)){const double value=std::clamp(*changes.opacity,0.,1.);if(i.opacity||value!=source->opacity)i.opacity=value;}
  if(changes.blendMode&&parseLayerBlendMode(*changes.blendMode)){if(i.blendMode||*changes.blendMode!=source->blendMode)i.blendMode=*changes.blendMode;}
 }
 const auto live=timeline_.findCelById(after.id);if(!live||live->freeTiles==after.freeTiles)return false;
 after.surface->pixels=free_tiles::render(data,*after.freeTiles,timeline_.state().tilesets,after.surface->width,after.surface->height,colorMode_==color_mode::Mode::Grayscale);
 timeline_.state_.cels[timeline_.cels_.at(after.id)]=std::move(after);change_={0,0,width_,height_};publishChange();return true;
}
bool Document::setFreeTileInstanceProperties(const std::string& id,const FreeTileInstanceChanges& changes){
 if(!beginFreeTileInstanceProperties({id}))return false;
 previewFreeTileInstanceProperties(changes);
 const bool committed=commitFreeTilePlacement();
 if(committed)selectFreeTileInstance(id);
 return committed;
}
// Legacy workspace-commands-free-tile.reorderFreeTileInstance: display order
// is the reverse of the authoritative back-to-front instance array.
bool Document::reorderFreeTileInstance(const std::string& id,const std::string& target,bool beforeTarget){
 if(active()||!freeTileInstanceView()||!freeTileCel().freeTiles||!freeTileCel().surface||id==target)return false;
 const auto before=freeTileCel();auto after=before;auto& instances=after.freeTiles->instances;
 const auto from=std::find_if(instances.begin(),instances.end(),[&](const auto& i){return i.id==id;});
 if(from==instances.end()||from->locked||std::none_of(instances.begin(),instances.end(),[&](const auto& i){return i.id==target;}))return false;
 const auto moved=*from;instances.erase(from);
 auto to=std::find_if(instances.begin(),instances.end(),[&](const auto& i){return i.id==target;});if(beforeTarget)++to;instances.insert(to,moved);
 if(after.freeTiles==before.freeTiles)return false;
 after.surface->pixels=free_tiles::render(*layer().freeTiles,*after.freeTiles,timeline_.state().tilesets,after.surface->width,after.surface->height,colorMode_==color_mode::Mode::Grayscale);
 Edit edit{{},state_,nextState_};edit.contentHistory.beforeCels.push_back(before);edit.contentHistory.afterCels.push_back(std::move(after));edit.beforeActive=edit.afterActive=activeLayerId_;edit.beforeFrame=edit.afterFrame=activeFrameId_;
 reserveHistoryEntries();applyEdit(edit,true);change_={0,0,width_,height_};publishChange();pushEdit(std::move(edit),U"调整自由瓦片实例顺序");
 const auto selected=selectedFreeTileInstances();if(std::find(selected.begin(),selected.end(),id)==selected.end())selectFreeTileInstance(id);else freeInstancePrimary_=id;
 return true;
}
// Legacy workspace-free-tile-instance-clipboard.ts capture/paste semantics.
std::optional<Document::FreeTileInstanceClipboardSnapshot> Document::copyFreeTileInstances()const{
 if(active()||!freeTileInstanceView()||!freeTileCel().surface||!freeTileCel().freeTiles||!layer().freeTiles)return {};
 const auto selected=selectedFreeTileInstances();if(selected.empty())return {};
 FreeTileInstanceClipboardSnapshot clip;clip.sourceProjectId=projectId_;clip.sourceIdentity=identity_;clip.setId=layer().freeTiles->setId;clip.offsetX=freeTileCel().surface->offsetX;clip.offsetY=freeTileCel().surface->offsetY;
 std::unordered_set<std::string> sourceIds;
 for(const auto& instance:freeTileCel().freeTiles->instances)if(std::find(selected.begin(),selected.end(),instance.id)!=selected.end()){
  const auto* source=freeSourceFor(*layer().freeTiles,instance);if(!source)return {};
  auto copy=instance;copy.sourceId=source->id;clip.instances.push_back(std::move(copy));sourceIds.insert(source->id);
 }
 for(const auto& source:layer().freeTiles->sources)if(sourceIds.count(source.id)){
  clip.sources.push_back(source);const auto& sets=timeline_.state().tilesets;const auto set=std::find_if(sets.begin(),sets.end(),[&](const auto& item){return item.id==source.tilesetId;});
  if(set==sets.end())return {};if(std::none_of(clip.tilesets.begin(),clip.tilesets.end(),[&](const auto& item){return item.id==set->id;}))clip.tilesets.push_back(*set);
 }
 return clip.instances.empty()?std::nullopt:std::optional<FreeTileInstanceClipboardSnapshot>{std::move(clip)};
}
// Legacy workspace-commands-clipboard: selected-instance overwrite or raster chunks.
bool Document::pasteFreeTilePixels(const SelectionClipboard& image,Point at){
 if(active()||!activeMaskId_.empty()||layer().kind!="free-tile"||!layer().freeTiles||!freeTileCel().freeTiles||!freeTileCel().surface||layerEffectivelyLocked(layer()))return false;
 if(!free_tiles::coordinate(at.x)||!free_tiles::coordinate(at.y)||image.width<1||image.height<1||image.width>8192||image.height>8192||std::uint64_t(image.width)*image.height>raster_memory::pixelLimit()||image.pixels.size()!=std::size_t(image.width)*image.height||(!image.mask.empty()&&image.mask.size()!=image.pixels.size()))throw std::invalid_argument("Invalid free-tile clipboard image");
 const auto selected=primaryFreeTileInstance();const auto& instances=freeTileCel().freeTiles->instances;const auto chosen=std::find_if(instances.begin(),instances.end(),[&](const auto& i){return i.id==selected;});
 auto next=timeline_.state();auto tileSelection=tileSelection_;auto counter=nextTileId_;std::vector<std::string> added;std::string primary;
 std::set<std::string> affectedOwners,used;for(const auto& set:next.tilesets)used.insert(set.id);for(const auto& l:next.layers)if(l.freeTiles)for(const auto& source:l.freeTiles->sources)used.insert(source.id);for(const auto& c:next.cels)if(c.freeTiles)for(const auto& i:c.freeTiles->instances)used.insert(i.id);
 auto newId=[&](const char* prefix){std::string id;do{id=std::string(prefix)+"-native-"+std::to_string(identity_)+"-"+std::to_string(++counter);}while(!used.insert(id).second);return id;};
 auto selectedPixel=[&](int x,int y){const auto i=std::size_t(y)*image.width+x;return image.mask.empty()||image.mask[i]==1;};
 auto target=std::find_if(next.cels.begin(),next.cels.end(),[&](const auto& c){return c.id==freeTileCel().id;});
 if(chosen!=instances.end()){
  const auto* source=freeSourceFor(*layer().freeTiles,*chosen);if(!source||!source->visible||source->locked||!chosen->visible||chosen->locked)return false;
  auto resource=std::find_if(next.tilesets.begin(),next.tilesets.end(),[&](const auto& t){return t.id==source->tilesetId;});if(resource==next.tilesets.end())return false;
  const auto old=tiles::readTile(*resource,0);const Point anchor{freeTileCel().surface->offsetX+chosen->x,freeTileCel().surface->offsetY+chosen->y};PixelRegion world;
  for(int y:{0,resource->tileHeight-1})for(int x:{0,resource->tileWidth-1}){auto q=free_tiles::transform(*chosen,x+source->offsetX,y+source->offsetY);world.include(q.first+anchor.x,q.second+anchor.y);}
  const int padding=std::clamp(std::max(width_,height_),16,128);const int left=std::min({0,world.x,at.x})-padding,top=std::min({0,world.y,at.y})-padding;
  const int right=std::max({width_,world.x+world.w,at.x+1})+padding,bottom=std::max({height_,world.y+world.h,at.y+1})+padding,w=right-left,h=bottom-top;
  if(std::uint64_t(w)*h>raster_memory::pixelLimit())throw std::length_error("自由瓦片源临时画布超出原生内存预算");
  std::vector<Pixel> raster(std::size_t(w)*h);for(int y=0;y<resource->tileHeight;++y)for(int x=0;x<resource->tileWidth;++x){auto q=free_tiles::transform(*chosen,x+source->offsetX,y+source->offsetY);raster[std::size_t(q.second+anchor.y-top)*w+q.first+anchor.x-left]=old[std::size_t(y)*resource->tileWidth+x];}
  bool wrote=false;for(int y=0;y<image.height;++y)for(int x=0;x<image.width;++x){const auto px=std::int64_t(at.x)+x,py=std::int64_t(at.y)+y;if(!selectedPixel(x,y)||px<left||py<top||px>=right||py>=bottom)continue;raster[std::size_t(py-top)*w+std::size_t(px-left)]=image.pixels[std::size_t(y)*image.width+x];wrote=true;}
  if(!wrote)return false;PixelRegion canonical;for(int y=0;y<h;++y)for(int x=0;x<w;++x)if(raster[std::size_t(y)*w+x]>>24){const auto q=freeSourceInverse(*chosen,x+left-anchor.x,y+top-anchor.y);canonical.include(q.x,q.y);}
  const bool empty=canonical.empty();if(empty)canonical={0,0,1,1};if(std::uint64_t(canonical.w)*canonical.h>tiles::MaxTilesetPixels)throw std::length_error("自由瓦片源超出资源像素预算，粘贴未修改作品");
  std::vector<Pixel> pixels(std::size_t(canonical.w)*canonical.h);for(int y=0;y<canonical.h;++y)for(int x=0;x<canonical.w&&!empty;++x){auto q=free_tiles::transform(*chosen,x+canonical.x,y+canonical.y);const int px=q.first+anchor.x-left,py=q.second+anchor.y-top;if(px>=0&&py>=0&&px<w&&py<h)pixels[std::size_t(y)*canonical.w+x]=raster[std::size_t(py)*w+px];}
  if(resource->tileWidth==canonical.w&&resource->tileHeight==canonical.h&&old==pixels&&source->offsetX==canonical.x&&source->offsetY==canonical.y){tileSelection_.tilesetId=resource->id;tileSelection_.primary=tileSelection_.secondary=resource->tileIds.front();tileSelection_.freePaint=false;freeInstanceSelected_={chosen->id};freeInstancePrimary_=freeInstanceAnchor_=chosen->id;freeInstanceSelectionFrame_=activeFrameId_;return true;}
  resource->tileWidth=canonical.w;resource->tileHeight=canonical.h;resource->columns=resource->rows=1;resource->tileIds={resource->tileIds.front()};resource->tileSlots={resource->tileIds.front()};resource->pixels=std::move(pixels);
  for(auto& l:next.layers)if(l.freeTiles)for(auto& s:l.freeTiles->sources)if(s.id==source->id){s.offsetX=canonical.x;s.offsetY=canonical.y;affectedOwners.insert(l.id);}
  tileSelection.tilesetId=resource->id;tileSelection.primary=tileSelection.secondary=resource->tileIds.front();primary=chosen->id;
 }else{
  PixelRegion bounds;for(int y=0;y<image.height;++y)for(int x=0;x<image.width;++x)if(selectedPixel(x,y)&&(image.pixels[std::size_t(y)*image.width+x]>>24))bounds.include(x,y);if(bounds.empty())return false;
  auto sources=layer().freeTiles->sources;std::set<std::string> names;for(const auto& s:sources)names.insert(s.name);int number=1;
  for(int cy=bounds.y;cy<bounds.y+bounds.h;cy+=256)for(int cx=bounds.x;cx<bounds.x+bounds.w;cx+=256){PixelRegion chunk;
   for(int y=cy;y<std::min(cy+256,bounds.y+bounds.h);++y)for(int x=cx;x<std::min(cx+256,bounds.x+bounds.w);++x)if(selectedPixel(x,y)&&(image.pixels[std::size_t(y)*image.width+x]>>24))chunk.include(x,y);if(chunk.empty())continue;
   if(target->freeTiles->instances.size()>=free_tiles::MaxInstances)throw std::length_error("自由瓦片实例数量超出限制，粘贴未修改作品");
   std::string name;do{name="自由瓦片"+std::to_string(number++);}while(names.count(name));names.insert(name);std::u32string title=U"自由瓦片";for(char digit:std::to_string(number-1))title.push_back(digit);
   auto set=tiles::blankTileset(newId("tileset"),title,chunk.w,chunk.h,newId("tile"),1);std::vector<Pixel> pixels(std::size_t(chunk.w)*chunk.h);for(int y=0;y<chunk.h;++y)for(int x=0;x<chunk.w;++x)if(selectedPixel(x+chunk.x,y+chunk.y))pixels[std::size_t(y)*chunk.w+x]=image.pixels[std::size_t(y+chunk.y)*image.width+x+chunk.x];tiles::writeTile(set,set.tileIds.front(),pixels);
   free_tiles::Source source;source.id=newId("free-tile-source");source.name=name;source.tilesetId=set.id;source.displayColor=layerDisplayColors_[sources.size()%layerDisplayColors_.size()];
   free_tiles::Instance instance;instance.id=newId("free-tile-instance");instance.sourceId=source.id;const auto x=std::int64_t(at.x)+chunk.x-target->surface->offsetX,y=std::int64_t(at.y)+chunk.y-target->surface->offsetY;if(std::abs(x)>free_tiles::MaxCoordinate||std::abs(y)>free_tiles::MaxCoordinate)throw std::length_error("自由瓦片粘贴位置超出限制");instance.x=int(x);instance.y=int(y);instance.opacity=1;instance.blendMode="normal";
   primary=instance.id;added.push_back(primary);target->freeTiles->instances.push_back(std::move(instance));sources.push_back(source);tileSelection.tilesetId=set.id;tileSelection.primary=tileSelection.secondary=set.tileIds.front();next.tilesets.push_back(std::move(set));
  }
  for(auto& l:next.layers)if(l.freeTiles&&(l.id==layer().id||(!layer().freeTiles->setId.empty()&&l.freeTiles->setId==layer().freeTiles->setId))){l.freeTiles->sources=sources;affectedOwners.insert(l.id);}
 }
 // Reuse the existing authoritative source/instance render and atomic timeline history.
 for(auto& c:next.cels)if(affectedOwners.count(c.layerId)&&c.freeTiles&&c.surface){const auto l=std::find_if(next.layers.begin(),next.layers.end(),[&](const auto& l){return l.id==c.layerId;});free_tiles::validate(*l->freeTiles,*c.freeTiles,next.tilesets);c.surface->pixels=free_tiles::render(*l->freeTiles,*c.freeTiles,next.tilesets,c.surface->width,c.surface->height,colorMode_==color_mode::Mode::Grayscale);}
 timeline::Timeline checked(next);tileSelection.freePaint=false;
 Edit edit{{},state_,nextState_};edit.snapshotHistory.beforeTimeline=timeline_.state();edit.snapshotHistory.afterTimeline=std::move(next);edit.beforeActive=edit.afterActive=activeLayerId_;edit.beforeFrame=edit.afterFrame=activeFrameId_;
 edit.tileHistory.beforeTileSelection=tileSelection_;edit.tileHistory.afterTileSelection=tileSelection;edit.tileHistory.beforeFreeTileSelection=FreeTileSelectionSnapshot{freeInstanceSelected_,freeInstancePrimary_,freeInstanceAnchor_,freeInstanceSelectionFrame_,freeInstanceViewLayer_};edit.tileHistory.afterFreeTileSelection=FreeTileSelectionSnapshot{{primary},primary,primary,activeFrameId_,freeInstanceViewLayer_};
 reserveHistoryEntries();applyEdit(edit,true);nextTileId_=counter;change_={0,0,width_,height_};publishChange();pushEdit(std::move(edit),U"粘贴到图层");return true;
}
bool Document::pasteFreeTileInstances(const FreeTileInstanceClipboardSnapshot& clip){
 // Legacy activeFreeTileCelTarget accepts an ordinary free-tile layer view too.
 if(active()||layer().kind!="free-tile"||!layer().freeTiles||!freeTileCel().freeTiles||!freeTileCel().surface||layerEffectivelyLocked(layer())||!activeMaskId_.empty()||clip.instances.empty())return false;
 if(clip.instances.size()>free_tiles::MaxInstances-freeTileCel().freeTiles->instances.size())return false;
 auto next=timeline_.state();const auto original=*layer().freeTiles;auto sources=original.sources;std::unordered_map<std::string,std::string> sourceIds;
 const bool shared=clip.sourceIdentity==identity_&&clip.setId==original.setId;
 auto counter=nextTileId_;std::unordered_set<std::string> used;
 for(const auto& set:next.tilesets)used.insert(set.id);
 for(const auto& item:next.layers)if(item.freeTiles)for(const auto& source:item.freeTiles->sources)used.insert(source.id);
 for(const auto& item:next.cels)if(item.freeTiles)for(const auto& instance:item.freeTiles->instances)used.insert(instance.id);
 auto newId=[&](const char* prefix){std::string id;do{id=std::string(prefix)+"-native-"+std::to_string(identity_)+"-"+std::to_string(++counter);}while(!used.insert(id).second);return id;};
 for(const auto& source:clip.sources){
  if(sourceIds.count(source.id))return false;const auto existing=std::find_if(sources.begin(),sources.end(),[&](const auto& item){return item.id==source.id;});
  if(shared&&existing!=sources.end()){sourceIds.emplace(source.id,source.id);continue;}
  const auto sourceSet=std::find_if(clip.tilesets.begin(),clip.tilesets.end(),[&](const auto& set){return set.id==source.tilesetId;});if(sourceSet==clip.tilesets.end())return false;
  auto set=*sourceSet;set.id=newId("tileset");auto imported=source;imported.id=newId("free-tile-source");imported.tilesetId=set.id;
  sourceIds.emplace(source.id,imported.id);sources.push_back(std::move(imported));next.tilesets.push_back(std::move(set));
 }
 auto target=std::find_if(next.cels.begin(),next.cels.end(),[&](const auto& item){return item.id==freeTileCel().id;});if(target==next.cels.end())return false;
 std::vector<std::string> added;added.reserve(clip.instances.size());
 for(const auto& instance:clip.instances){
  const auto source=sourceIds.find(instance.sourceId);if(source==sourceIds.end())return false;
  const auto x=std::int64_t(instance.x)+clip.offsetX-target->surface->offsetX,y=std::int64_t(instance.y)+clip.offsetY-target->surface->offsetY;
  if(std::abs(x)>free_tiles::MaxCoordinate||std::abs(y)>free_tiles::MaxCoordinate)return false;
  auto copy=instance;copy.id=newId("free-tile-instance");copy.sourceId=source->second;copy.x=int(x);copy.y=int(y);added.push_back(copy.id);target->freeTiles->instances.push_back(std::move(copy));
 }
 for(auto& item:next.layers)if(item.freeTiles&&(item.id==activeLayerId_||(!original.setId.empty()&&item.freeTiles->setId==original.setId)))item.freeTiles->sources=sources;
 const auto targetLayer=std::find_if(next.layers.begin(),next.layers.end(),[&](const auto& item){return item.id==activeLayerId_;});if(targetLayer==next.layers.end()||!target->surface)return false;
 free_tiles::validate(*targetLayer->freeTiles,*target->freeTiles,next.tilesets);
 target->surface->pixels=free_tiles::render(*targetLayer->freeTiles,*target->freeTiles,next.tilesets,target->surface->width,target->surface->height,colorMode_==color_mode::Mode::Grayscale);
 timeline::Timeline checked(next);
 Edit edit{{},state_,nextState_};edit.snapshotHistory.beforeTimeline=timeline_.state();edit.snapshotHistory.afterTimeline=std::move(next);edit.beforeActive=edit.afterActive=activeLayerId_;edit.beforeFrame=edit.afterFrame=activeFrameId_;
 edit.tileHistory.beforeFreeTileSelection=FreeTileSelectionSnapshot{freeInstanceSelected_,freeInstancePrimary_,freeInstanceAnchor_,freeInstanceSelectionFrame_,freeInstanceViewLayer_};
 edit.tileHistory.afterFreeTileSelection=FreeTileSelectionSnapshot{added,added.back(),added.back(),activeFrameId_,freeInstanceViewLayer_};
 edit.pixelSelectionHistory.pixelSelectionEdit=true;edit.pixelSelectionHistory.beforePixelsSelection=selection_;edit.pixelSelectionHistory.afterPixelsSelection.reset();edit.pixelSelectionHistory.beforeTrimPivot.emplace(selectionPivotHistory_.pivot);edit.pixelSelectionHistory.afterTrimPivot.emplace(std::nullopt);
 reserveHistoryEntries();applyEdit(edit,true);nextTileId_=counter;change_={0,0,width_,height_};publishChange();pushEdit(std::move(edit),U"粘贴到图层");return true;
}
bool Document::showOnlyFreeTileInstance(const std::string& id){
 if(active()||!freeTileInstanceView()||!freeTileCel().freeTiles||!freeTileCel().surface)return false;
 const auto& instances=freeTileCel().freeTiles->instances;
 if(std::none_of(instances.begin(),instances.end(),[&](const auto& instance){return instance.id==id;}))return false;
 const auto before=freeTileCel();auto after=before;
 for(auto& instance:after.freeTiles->instances)instance.visible=instance.id==id;
 if(after.freeTiles==before.freeTiles)return false;
 after.surface->pixels=free_tiles::render(*layer().freeTiles,*after.freeTiles,timeline_.state().tilesets,after.surface->width,after.surface->height,colorMode_==color_mode::Mode::Grayscale);
 Edit edit{{},state_,nextState_};edit.contentHistory.beforeCels.push_back(before);edit.contentHistory.afterCels.push_back(std::move(after));edit.beforeActive=edit.afterActive=activeLayerId_;edit.beforeFrame=edit.afterFrame=activeFrameId_;
 reserveHistoryEntries();applyEdit(edit,true);change_={0,0,width_,height_};publishChange();pushEdit(std::move(edit),U"仅显示自由瓦片实例");
 selectFreeTileInstance(id);return true;
}
bool Document::previewFreeTileInstanceFlags(const std::vector<std::string>& ids,bool value){
 if(!freeTileInstanceFlagsActive())return false;const auto& draft=*freeTilePlacement_;
 if(activeLayerId_!=draft.before.layerId||freeTileCel().id!=draft.before.id)return false;
 // Legacy useLayerRowToggleGesture restores every row outside the current
 // inclusive range to its original value when the pointer sweeps back.
 const std::unordered_set<std::string> targets(ids.begin(),ids.end());auto after=draft.before;
 for(auto& i:after.freeTiles->instances)if(targets.count(i.id)&&freeSourceFor(*layer().freeTiles,i)){
  (draft.flagControl==1?i.locked:i.visible)=value;
 }
 const auto* live=timeline_.findCelById(after.id);if(!live||live->freeTiles==after.freeTiles)return false;
 if(draft.flagControl==0)after.surface->pixels=free_tiles::render(*layer().freeTiles,*after.freeTiles,timeline_.state().tilesets,after.surface->width,after.surface->height,colorMode_==color_mode::Mode::Grayscale);
 timeline_.state_.cels[timeline_.cels_.at(after.id)]=std::move(after);change_={0,0,width_,height_};publishChange();return true;
}
bool Document::canDeleteFreeTileInstances(const std::vector<std::string>& ids)const{
 if(active()||!freeTileInstanceView()||!freeTileCel().freeTiles||!freeTileCel().surface)return false;
 const std::unordered_set<std::string> requested(ids.begin(),ids.end());bool found=false;
 for(const auto& i:freeTileCel().freeTiles->instances)if(requested.count(i.id)){if(i.locked)return false;found=true;}
 return found;
}
bool Document::deleteFreeTileInstances(const std::vector<std::string>& ids){
 if(!canDeleteFreeTileInstances(ids))return false;
 const auto before=freeTileCel();auto after=before;const std::unordered_set<std::string> requested(ids.begin(),ids.end());
 const auto selected=selectedFreeTileInstances();const auto primary=primaryFreeTileInstance();
 const auto firstRemoved=std::find_if(before.freeTiles->instances.begin(),before.freeTiles->instances.end(),[&](const auto& i){return requested.count(i.id);});
 const auto removedPrimary=requested.count(primary)?primary:firstRemoved->id;
 const auto& original=before.freeTiles->instances;const auto index=std::find_if(original.rbegin(),original.rend(),[&](const auto& i){return i.id==removedPrimary;})-original.rbegin();
 auto& remaining=after.freeTiles->instances;remaining.erase(std::remove_if(remaining.begin(),remaining.end(),[&](const auto& i){return requested.count(i.id);}),remaining.end());
 const std::string fallback=remaining.empty()?std::string{}:remaining[remaining.size()-1-std::min(std::size_t(index),remaining.size()-1)].id;
 const auto nextPrimary=!primary.empty()&&!requested.count(primary)?primary:fallback;
 after.surface->pixels=free_tiles::render(*layer().freeTiles,*after.freeTiles,timeline_.state().tilesets,after.surface->width,after.surface->height,colorMode_==color_mode::Mode::Grayscale);
 Edit e{{},state_,nextState_};e.contentHistory.beforeCels.push_back(before);e.contentHistory.afterCels.push_back(std::move(after));e.beforeActive=e.afterActive=activeLayerId_;e.beforeFrame=e.afterFrame=activeFrameId_;
 reserveHistoryEntries();applyEdit(e,true);change_={0,0,width_,height_};publishChange();pushEdit(std::move(e),U"擦除自由瓦片");
 freeInstanceSelected_.clear();for(const auto& id:selected)if(!requested.count(id))freeInstanceSelected_.push_back(id);
 if(!nextPrimary.empty()&&std::find(freeInstanceSelected_.begin(),freeInstanceSelected_.end(),nextPrimary)==freeInstanceSelected_.end())freeInstanceSelected_.push_back(nextPrimary);
 freeInstancePrimary_=nextPrimary;freeInstanceAnchor_=nextPrimary;freeInstanceSelectionFrame_=activeFrameId_;
 if(!nextPrimary.empty()){const auto& all=freeTileCel().freeTiles->instances;const auto at=std::find_if(all.begin(),all.end(),[&](const auto& i){return i.id==nextPrimary;});if(at!=all.end())if(const auto source=freeSourceFor(*layer().freeTiles,*at))setSelectedTileset(source->tilesetId);}
 else if(freeTileCel().freeTiles->instances.empty())tileSelection_.freePaint=true;
 return true;
}
std::optional<PixelRegion> Document::freeTileInstanceBounds(const std::string& id)const{
 if(layer().kind!="free-tile"||!layer().freeTiles||!freeTileCel().freeTiles||!freeTileCel().surface)return {};
 const auto& instances=freeTileCel().freeTiles->instances;const auto it=std::find_if(instances.begin(),instances.end(),[&](const auto& i){return i.id==id;});if(it==instances.end())return {};
 const auto source=freeSourceFor(*layer().freeTiles,*it);const auto set=source?freeSourceSet(timeline_.state(),source->tilesetId):nullptr;if(!set)return {};
 PixelRegion result;for(const int y:{source->offsetY,source->offsetY+set->tileHeight-1})for(const int x:{source->offsetX,source->offsetX+set->tileWidth-1}){const auto p=free_tiles::transform(*it,x,y);result.include(freeTileCel().surface->offsetX+it->x+p.first,freeTileCel().surface->offsetY+it->y+p.second);}return result;
}
bool Document::beginFreeTileInstanceMove(Point point){
 commitFloatingPaste();cancelStroke();cancelLayerOpacity();
 if(active()||!freeTileInstanceView()||layerEffectivelyLocked(layer())||!layerEffectivelyVisible(layer())||hasSelectedGroups()||!free_tiles::coordinate(point.x)||!free_tiles::coordinate(point.y))return false;
 const auto& slot=freeTileCel();if(!slot.freeTiles||!slot.surface)return false;const auto& instances=slot.freeTiles->instances;
 const auto primary=primaryFreeTileInstance();const auto* hit=freeSourceHit(timeline_.state(),layer(),slot,point);
 // The selected primary rectangle wins over a later overlapping instance.
 if(const auto bounds=freeTileInstanceBounds(primary);bounds&&point.x>=bounds->x&&point.y>=bounds->y&&point.x<bounds->x+bounds->w&&point.y<bounds->y+bounds->h){const auto selected=std::find_if(instances.begin(),instances.end(),[&](const auto& i){return i.id==primary&&i.visible;});if(selected!=instances.end())hit=&*selected;}
 const auto source=hit?freeSourceFor(*layer().freeTiles,*hit):nullptr;if(!hit||hit->locked||!source||source->locked)return false;
 auto selected=selectedFreeTileInstances();if(std::find(selected.begin(),selected.end(),hit->id)==selected.end()){selectFreeTileInstance(hit->id);selected={hit->id};}
 FreeTilePlacement draft{slot,point};draft.moving=true;draft.initiatingInstance=hit->id;
 // Legacy filters hidden/instance-locked companions, but tests the source lock
 // of the initiating instance only. Do not silently change its multi-move rule.
 for(const auto& i:instances)if(i.visible&&!i.locked&&std::find(selected.begin(),selected.end(),i.id)!=selected.end())draft.movingIds.push_back(i.id);
 if(draft.movingIds.empty())return false;freeTilePlacement_=std::move(draft);return true;
}
bool Document::previewFreeTileInstanceMove(int dx,int dy){
 if(!freeTileInstanceMoving())return false;const auto& draft=*freeTilePlacement_;
 if(activeLayerId_!=draft.before.layerId||freeTileCel().id!=draft.before.id){cancelFreeTilePlacement();return false;}
 auto after=draft.before;for(auto& i:after.freeTiles->instances)if(std::find(draft.movingIds.begin(),draft.movingIds.end(),i.id)!=draft.movingIds.end()){
  const auto x=std::int64_t(i.x)+dx,y=std::int64_t(i.y)+dy;if(std::abs(x)>free_tiles::MaxCoordinate||std::abs(y)>free_tiles::MaxCoordinate)throw std::out_of_range("Free tile instance move exceeds coordinate limit");i.x=int(x);i.y=int(y);
 }
 const auto* live=timeline_.findCelById(after.id);if(!live||after.freeTiles==live->freeTiles)return false;
 after.surface->pixels=free_tiles::render(*layer().freeTiles,*after.freeTiles,timeline_.state().tilesets,after.surface->width,after.surface->height,colorMode_==color_mode::Mode::Grayscale);
 timeline_.state_.cels[timeline_.cels_.at(after.id)]=std::move(after);change_={0,0,width_,height_};publishChange();return true;
}
struct Document::FreeTileSourceStroke {
 timeline::Timeline before;
 std::unique_ptr<Document> raster;
 std::string sourceId,tilesetId,targetCel;
 free_tiles::Instance instance;
 Point origin,anchor,start;
 repeat::Mode repeatMode=repeat::Mode::Off;
 int baseSize=1;std::optional<PatternBrush> image;
 Point local(Point);
 PixelRegion scan;
 std::vector<Pixel> beforePixels,lastPixels;
 int beforeWidth=1,beforeHeight=1,beforeX=0,beforeY=0,lastWidth=0,lastHeight=0,lastX=0,lastY=0;
 bool placement=false,published=false,mutated=false,gradientPreview=false,gradientMoved=false;
};
Document* Document::freeTileSourceStrokeDocument()const{return freeSourceStroke_?freeSourceStroke_->raster.get():nullptr;}
Point Document::FreeTileSourceStroke::local(Point point){
 auto& edit=*raster;const Point from=edit.active_?Point{edit.last_.x+origin.x,edit.last_.y+origin.y}:point;
 // Legacy growFreeTileStrokeRaster: diagonal margin and spare quarter-size
 // capacity; remap pixel-history indices and local geometry when stride changes.
 const int margin=int(std::ceil(image&&image->intrinsicSize?std::hypot(image->width,image->height):std::sqrt(2.)*std::max(baseSize,edit.dynamicBase_.size)))+2;
 const int minX=std::min(from.x,point.x)-origin.x-margin,minY=std::min(from.y,point.y)-origin.y-margin;
 const int maxX=std::max(from.x,point.x)-origin.x+margin+1,maxY=std::max(from.y,point.y)-origin.y+margin+1;
 if(minX<0||minY<0||maxX>edit.width_||maxY>edit.height_){
  const int oldWidth=edit.width_,oldHeight=edit.height_,padX=std::max(128,(oldWidth+3)/4),padY=std::max(128,(oldHeight+3)/4);
  const int left=minX<0?minX-padX:0,top=minY<0?minY-padY:0,right=maxX>oldWidth?maxX+padX:oldWidth,bottom=maxY>oldHeight?maxY+padY:oldHeight;
  const int width=right-left,height=bottom-top,dx=-left,dy=-top;const auto count=std::uint64_t(width)*height;if(count>raster_memory::pixelLimit())throw std::length_error("自由瓦片源临时画布超出原生内存预算，操作已取消");
  std::vector<Pixel> pixels(std::size_t(count),Pixel{});const auto& old=edit.pixels();for(int y=0;y<oldHeight;++y)std::copy_n(old.begin()+std::size_t(y)*oldWidth,oldWidth,pixels.begin()+std::size_t(y+dy)*width+dx);
  auto remap=[&](std::size_t index){return (index/oldWidth+dy)*width+index%oldWidth+dx;};
  auto remapMap=[&](auto& values){auto copy=values;values.clear();for(const auto& entry:copy)values.emplace(remap(entry.first),entry.second);};
  auto remapInk=[&](auto& values){auto copy=values;values.clear();for(const auto& entry:copy)values.emplace((std::uint64_t(remap(std::size_t(entry.first>>32)))<<32)|std::uint32_t(entry.first),entry.second);};
  remapMap(edit.inheritedStrokeBaseline_);remapMap(edit.imageEraseCoverage_);remapMap(edit.perfectTailPixels_);remapMap(edit.perfectTailErase_);remapInk(edit.inkStampCoverage_);remapInk(edit.perfectTailInk_);
  StrokePixelLookup lookup;lookup.reset(width,height);for(std::size_t i=0;i<edit.pending_.size();++i){auto& delta=edit.pending_[i];delta.index=remap(delta.index);lookup.set(delta.index,int(i));}edit.pendingLookup_.swap(lookup);
  auto shift=[&](auto& p){p.x+=dx;p.y+=dy;};shift(edit.last_);shift(edit.dynamicLast_);shift(edit.previousStamp_);for(auto& p:edit.perfectPath_)shift(p);if(edit.selection_)shift(*edit.selection_);if(!edit.change_.empty())shift(edit.change_);shift(scan);
  origin.x-=dx;origin.y-=dy;edit.width_=width;edit.height_=height;auto& surface=*edit.timeline_.state_.cels.front().surface;surface.width=width;surface.height=height;surface.pixels=std::move(pixels);edit.timeline_.state_.canvasWidth=width;edit.timeline_.state_.canvasHeight=height;edit.timeline_.buildIndex();
  if(edit.active_){edit.strokePixels_=&static_cast<std::vector<Pixel>&>(surface.pixels);edit.strokeCanvasStorage_=true;edit.strokeStride_=width;edit.strokeOffsetX_=edit.strokeOffsetY_=0;edit.strokeAddress_={width,height,0,0};}edit.hasPreviousStamp_=false;
  if(image&&edit.brush_.imagePaintMode!=PatternPaintMode::Paint)edit.imagePattern_.emplace(*image,edit.brush_.imagePaintMode,start.x-origin.x,start.y-origin.y,baseSize);
 }
 return {point.x-origin.x,point.y-origin.y};
}
Point Document::freeTileSourceStrokePoint(Point point,bool pointerSample)const{
 // Legacy localPointAt maps each pointer sample, never the brush footprint or
 // temporary raster. A seam therefore connects the two local endpoints.
 const auto p=repeat::wrap({double(point.x),double(point.y)},width_,height_,pointerSample?freeSourceStroke_->repeatMode:repeat::Mode::Off);
 return freeSourceStroke_->local({int(p.x),int(p.y)});
}
bool Document::beginFreeTileSourceStroke(Point point,Pixel color,BrushOptions brush,const PatternBrush* image,double angle,const std::unordered_map<std::size_t,Pixel>* baseline,bool initial,bool replaceColor,repeat::Mode repeatMode,bool selectionCommand){
 commitFloatingPaste();cancelStroke();cancelLayerOpacity();
 const auto mapped=repeat::wrap({double(point.x),double(point.y)},width_,height_,repeatMode);point={int(mapped.x),int(mapped.y)};
 if(active()||freeTilePaintMode()||!activeMaskId_.empty()||layer().kind!="free-tile"||!layer().freeTiles||layer().freeTiles->sources.empty()||(!selectionCommand&&(hasSelectedGroups()||layerEffectivelyLocked(layer())||!layerEffectivelyVisible(layer()))))return false;
 const auto& state=timeline_.state();const DocumentLayer* target=&layer();const DocumentCel* slot=timeline_.resolveSurface(cel().id).source;
 // Legacy checks other free layers first, without changing the active drawing layer.
 for(const auto& candidate:state.layers)if(!selectionCommand&&candidate.kind=="free-tile"&&candidate.id!=activeLayerId_){const auto* candidateSlot=timeline_.findCel(candidate.id,activeFrameId_);const auto* c=candidateSlot?timeline_.resolveSurface(candidateSlot->id).source:nullptr;if(c&&freeSourceHit(state,candidate,*c,point)){target=&candidate;slot=c;break;}}
 if(!slot||!slot->freeTiles||!slot->surface||!target->freeTiles||target->freeTiles->sources.empty()||(!selectionCommand&&(layerEffectivelyLocked(*target)||!layerEffectivelyVisible(*target))))return false;
 const auto* hit=freeSourceHit(state,*target,*slot,point);const auto& data=*target->freeTiles;
 if(selectionCommand){const auto primary=primaryFreeTileInstance();const auto chosen=std::find_if(slot->freeTiles->instances.begin(),slot->freeTiles->instances.end(),[&](const auto& i){return i.id==primary;});if(chosen==slot->freeTiles->instances.end())return false;hit=&*chosen;}
 const free_tiles::Source* source=hit?freeSourceFor(data,*hit):nullptr;
 if(!source){auto selected=std::find_if(data.sources.begin(),data.sources.end(),[&](const auto& s){return s.id==tileSelection_.tilesetId||s.tilesetId==tileSelection_.tilesetId;});source=selected==data.sources.end()?&data.sources.front():&*selected;}
 if(!source->visible||source->locked)return false;
 const auto* set=freeSourceSet(state,source->tilesetId);if(!set||set->tileIds.empty())return false;
 // Legacy freeTileSourceEditTargetAtPoint prefers the selected instance of the
 // resolved source even when another copy is under the pointer. Its transform
 // and origin remain the edit anchor; hidden/locked preferences block below.
 const auto preferred=primaryFreeTileInstance();
 if(!preferred.empty()){const auto chosen=std::find_if(slot->freeTiles->instances.begin(),slot->freeTiles->instances.end(),[&](const auto& i){return i.id==preferred;});if(chosen!=slot->freeTiles->instances.end()){const auto* selected=freeSourceFor(data,*chosen);if(selected&&selected->id==source->id)hit=&*chosen;}}
 if(!hit)for(auto it=slot->freeTiles->instances.rbegin();it!=slot->freeTiles->instances.rend();++it){const auto* s=freeSourceFor(data,*it);if(it->visible&&s&&s->id==source->id){hit=&*it;break;}}
 if(hit&&(!hit->visible||hit->locked))return false;
 auto d=std::make_shared<FreeTileSourceStroke>();d->before=timeline_;d->sourceId=source->id;d->tilesetId=set->id;d->targetCel=slot->id;
 d->repeatMode=repeatMode;d->start=point;d->baseSize=brush.size;if(image)d->image=*image;d->beforeWidth=set->tileWidth;d->beforeHeight=set->tileHeight;d->beforeX=source->offsetX;d->beforeY=source->offsetY;d->beforePixels=tiles::readTile(*set,0);
 if(hit)d->instance=*hit;else {d->placement=true;d->instance.id=uniqueTileId("free-tile-instance");d->instance.sourceId=source->id;d->instance.x=point.x-slot->surface->offsetX-set->tileWidth/2-source->offsetX;d->instance.y=point.y-slot->surface->offsetY-set->tileHeight/2-source->offsetY;d->instance.opacity=source->opacity;d->instance.blendMode=source->blendMode;}
 d->anchor={slot->surface->offsetX+d->instance.x,slot->surface->offsetY+d->instance.y};
 PixelRegion transformed;for(int y:{0,set->tileHeight-1})for(int x:{0,set->tileWidth-1}){const auto p=free_tiles::transform(d->instance,source->offsetX+x,source->offsetY+y);transformed.include(p.first+d->anchor.x,p.second+d->anchor.y);}
 // Legacy compact source-edit raster and document-size padding.
 const int padding=std::clamp(std::max(width_,height_),16,128);const int left=std::min({point.x,transformed.x,selectionCommand?0:transformed.x})-padding,top=std::min({point.y,transformed.y,selectionCommand?0:transformed.y})-padding;
 const int right=std::max({point.x+1,transformed.x+transformed.w,selectionCommand?width_:transformed.x})+padding,bottom=std::max({point.y+1,transformed.y+transformed.h,selectionCommand?height_:transformed.y})+padding;
 const auto count=std::uint64_t(right-left)*std::uint64_t(bottom-top);if(count>raster_memory::pixelLimit())throw std::length_error("自由瓦片源临时画布超出原生内存预算");
 d->scan={transformed.x-left,transformed.y-top,transformed.w,transformed.h};d->origin={left,top};d->raster=std::make_unique<Document>(1,1);auto& edit=*d->raster;edit.pixelFormat_=pixelFormat_;edit.colorMode_=colorMode_;edit.width_=right-left;edit.height_=bottom-top;
 auto rasterState=edit.timeline_.state();auto& surface=*rasterState.cels.front().surface;surface.width=edit.width_;surface.height=edit.height_;surface.pixels=std::vector<Pixel>(std::size_t(count));rasterState.canvasWidth=edit.width_;rasterState.canvasHeight=edit.height_;
 for(int y=0;y<set->tileHeight;++y)for(int x=0;x<set->tileWidth;++x){const auto p=free_tiles::transform(d->instance,source->offsetX+x,source->offsetY+y);surface.pixels[std::size_t(p.second+d->anchor.y-top)*edit.width_+p.first+d->anchor.x-left]=d->beforePixels[std::size_t(y)*set->tileWidth+x];}
 edit.timeline_=timeline::Timeline(std::move(rasterState));edit.palette_=palette_;auto localSelection=selection_;if(localSelection){localSelection->x-=left;localSelection->y-=top;}edit.setSelectionValue(std::move(localSelection));
 // Reuse the ordinary brush/dynamics implementation on the temporary raster.
 const auto local=d->local(point);std::unordered_map<std::size_t,Pixel> localBaseline;if(baseline)for(const auto& entry:*baseline){const int x=int(entry.first%width_)-d->origin.x,y=int(entry.first/width_)-d->origin.y;if(x>=0&&y>=0&&x<edit.width_&&y<edit.height_)localBaseline.emplace(std::size_t(y)*edit.width_+x,entry.second);}
 if(replaceColor)brush.ink=InkMode::Simple;
 edit.beginStroke(local,color,brush,image,angle,baseline?&localBaseline:nullptr,false);
 if(!edit.strokeActive())return false;
 if(replaceColor)edit.strokeColorReplacement_=std::make_pair(palette_.primary,palette_.secondary);
 if(initial)edit.stamp(local.x,local.y);projectStrokeStarted_=std::chrono::steady_clock::now();freeSourceStroke_=std::move(d);
 try{publishFreeTileSourceStroke();}catch(...){cancelFreeTileSourceStroke();throw;}return true;
}
// Legacy beginFreeTileEdit(fill): selection ?? transformed sourceRegion,
// fill immediately, then publish and commit the existing shared-source edit.
// Legacy fillForeground addresses the selected source, never the source under a pointer.
bool Document::fillFreeTileSourceSelection(Pixel color){
 if(active()||freeTilePaintMode()||!activeMaskId_.empty())return false;
 const auto bounds=freeTileInstanceBounds(primaryFreeTileInstance());if(!bounds)return false;
 HistoryLabelScope label(*this,selection_?U"填充选区前景色":U"填充画布前景色");
 const Point seed=selection_?Point{selection_->x,selection_->y}:Point{bounds->x,bounds->y};
 try{
  if(!beginFreeTileSourceStroke(seed,color,{},nullptr,0,nullptr,false,false,repeat::Mode::Off,true))return false;
  auto& d=*freeSourceStroke_;auto& raster=*d.raster;raster.cancelStroke();
  auto selected=raster.selection_;if(selected){
   const auto original=*selected;selected=rectangleSelection(original.x,original.y,original.width,original.height,raster.width_,raster.height_);
   if(selected&&!original.mask.empty()){selected->mask.resize(std::size_t(selected->width)*selected->height);for(int y=0;y<selected->height;++y)for(int x=0;x<selected->width;++x)selected->mask[std::size_t(y)*selected->width+x]=original.mask[std::size_t(y+selected->y-original.y)*original.width+x+selected->x-original.x];}
  }
  if(!selected)selected=SelectionMask{d.scan.x,d.scan.y,d.scan.w,d.scan.h,{}};
  raster.setSelectionValue(std::move(selected));
  if(!raster.fillSelectionOrCanvas(color)){cancelFreeTileSourceStroke();return false;}
  publishFreeTileSourceStroke();return commitFreeTileSourceStroke();
 }catch(...){cancelFreeTileSourceStroke();throw;}
}
bool Document::fillFreeTileSourcePixels(Point point,Pixel color,WandOptions options,const PatternFillOptions* pattern){
 if(active()||freeTilePaintMode()||!activeMaskId_.empty()||layer().kind!="free-tile")return false;
 const bool patterned=pattern&&(!pattern->brushes.empty()||pattern->texture!=FillTexture::Solid);
 HistoryLabelScope label(*this,patterned?U"笔刷填充":options.contiguous?U"连续填充":U"不连续填充");
 try{
  if(!beginFreeTileSourceStroke(point,color,{},nullptr,0,nullptr,false))return false;
  auto& d=*freeSourceStroke_;auto& raster=*d.raster;
  const auto local=freeTileSourceStrokePoint(point);raster.cancelStroke();
  if(!raster.selection_)raster.setSelectionValue(SelectionMask{d.scan.x,d.scan.y,d.scan.w,d.scan.h,{}});
  // The legacy source fill passes no symmetry axes; the temporary source is
  // also its visible-layer reference. Reuse the existing fill implementation.
  const bool changed=pattern?raster.fillPatternPixels(local,color,*pattern,options):raster.fillPixels(local,color,options);
  if(!changed){cancelFreeTileSourceStroke();return false;}
  publishFreeTileSourceStroke();return commitFreeTileSourceStroke();
 }catch(...){cancelFreeTileSourceStroke();throw;}
}
bool Document::paintFreeTileSourceLine(Point from,Point to,Pixel color,BrushOptions brush,const PatternBrush* image,double angle,std::optional<BrushPathPoint> dynamics,Pixel gradientStart,int gradientDither,bool balanced,repeat::Mode repeatMode){
 if(active()||!activeMaskId_.empty()||layer().kind!="free-tile"||freeTilePaintMode())return false;
 // Legacy beginLineConnection prepares the source at the clicked endpoint,
 // starts a fresh source edit (no inherited anchor baseline), then commits once.
 brush.perfectPixels=false;
 try{
  if(!beginFreeTileSourceStroke(to,color,brush,image,angle,nullptr,false,false,repeatMode))return false;
  auto& d=*freeSourceStroke_;auto& edit=*d.raster;
  if(dynamics)d.baseSize=std::max(d.baseSize,dynamics->size);
  const int size=dynamics?dynamics->size:brush.size;const double rotation=dynamics?dynamics->angle:angle;const bool bridge=brush.shape==BrushShape::Line&&size>1&&std::abs(std::fmod(rotation,180))>=.0001;
  const auto stamp=image?std::optional<ImageBrushStamp>{prepareImageBrushStamp(*image,size,rotation)}:std::nullopt;const auto footprint=selectionBrushFootprint(brush,rotation);const int reach=stamp?std::max(stamp->width,stamp->height):std::max(footprint.width,footprint.height),spacing=brush.shape==BrushShape::Line?1:std::max(1,reach/16);
  if(dynamics)edit.configureStrokeDynamics(brush,image,gradientStart,color,gradientDither);
  for(const auto& segment:repeat::lineSegments(freeSourceLinePoints(from,to,balanced),width_,height_,repeatMode)){
   // Growing may shift the temporary origin. Resolve both endpoints before
   // deriving the path, and preserve the unwrapped pattern anchor from legacy.
   edit.last_=d.local({int(segment.from.x),int(segment.from.y)});const Point end=d.local({int(segment.to.x),int(segment.to.y)}),start=edit.last_;
   if(edit.imagePattern_&&image)edit.imagePattern_.emplace(*image,brush.imagePaintMode,from.x-d.origin.x,from.y-d.origin.y,brush.size);
   auto points=freeSourceLinePoints(start,end,balanced);if(bridge){const auto continuous=selectionContinuousLine({start.x,start.y},{end.x,end.y},true);points.clear();for(auto p:continuous)points.push_back({p.x,p.y});}
   int since=0;edit.hasPreviousStamp_=false;for(std::size_t i=0;i<points.size();++i){if(i)++since;if(i&&i+1<points.size()&&since<spacing)continue;if(dynamics){auto sample=*dynamics;sample.x=points[i].x;sample.y=points[i].y;edit.dynamicStamp(sample);}else edit.stamp(points[i].x,points[i].y);since=0;}
   if(dynamics){edit.dynamicLast_=*dynamics;edit.dynamicLast_.x=end.x;edit.dynamicLast_.y=end.y;}edit.last_=end;
  }
  publishFreeTileSourceStroke();return commitFreeTileSourceStroke();
 }catch(...){cancelFreeTileSourceStroke();throw;}
}
void Document::publishFreeTileSourceStroke(){
 if(freeSourceStroke_)publishFreeTileSourceStroke(*freeSourceStroke_);
}
void Document::publishFreeTileSourceStroke(FreeTileSourceStroke& d){
 const auto& edit=*d.raster;const auto& pixels=edit.pixels();
 if(!edit.change_.empty()){d.scan.include(edit.change_.x,edit.change_.y);d.scan.include(edit.change_.x+edit.change_.w-1,edit.change_.y+edit.change_.h-1);}
 int left=edit.width_,top=edit.height_,right=-1,bottom=-1;for(int y=std::max(0,d.scan.y);y<std::min(edit.height_,d.scan.y+d.scan.h);++y)for(int x=std::max(0,d.scan.x);x<std::min(edit.width_,d.scan.x+d.scan.w);++x)if(pixels[std::size_t(y)*edit.width_+x]>>24){left=std::min(left,x);top=std::min(top,y);right=std::max(right,x);bottom=std::max(bottom,y);}
 std::vector<Pixel> source;int width=1,height=1,offsetX=0,offsetY=0;
 if(right>=left){PixelRegion canonical;for(int y:{top,bottom})for(int x:{left,right}){const auto p=freeSourceInverse(d.instance,x+d.origin.x-d.anchor.x,y+d.origin.y-d.anchor.y);canonical.include(p.x,p.y);}width=canonical.w;height=canonical.h;offsetX=canonical.x;offsetY=canonical.y;if(std::uint64_t(width)*height>tiles::MaxTilesetPixels)throw std::length_error("自由瓦片源超出资源像素预算，操作已取消");source.resize(std::size_t(width)*height);
 for(int y=top;y<=bottom;++y)for(int x=left;x<=right;++x){const auto p=freeSourceInverse(d.instance,x+d.origin.x-d.anchor.x,y+d.origin.y-d.anchor.y);source[std::size_t(p.y-offsetY)*width+p.x-offsetX]=pixels[std::size_t(y)*edit.width_+x];}
 }else source={0};
 if(d.published&&width==d.lastWidth&&height==d.lastHeight&&offsetX==d.lastX&&offsetY==d.lastY&&source==d.lastPixels)return;
 const auto* current=freeSourceSet(timeline_.state(),d.tilesetId);
 if(!d.placement&&current->columns==1&&current->rows==1&&width==d.beforeWidth&&height==d.beforeHeight&&offsetX==d.beforeX&&offsetY==d.beforeY&&source==d.beforePixels&&!d.mutated){d.lastPixels=std::move(source);d.lastWidth=width;d.lastHeight=height;d.lastX=offsetX;d.lastY=offsetY;d.published=true;return;}
 auto resource=*current;resource.tileWidth=width;resource.tileHeight=height;resource.columns=resource.rows=1;resource.tileIds={resource.tileIds.front()};resource.tileSlots={resource.tileIds.front()};resource.pixels=source;
 // Stage all affected references before publishing, so failure can restore the
 // gesture baseline without leaving half-updated shared sources or frame caches.
 std::set<std::string> needed;for(const auto& owner:timeline_.state().layers)if(owner.freeTiles){const auto& data=*owner.freeTiles;const bool affected=data.legacyTilesetId==d.tilesetId||std::any_of(data.sources.begin(),data.sources.end(),[&](const auto& s){return s.tilesetId==d.tilesetId;});if(affected){if(!data.legacyTilesetId.empty())needed.insert(data.legacyTilesetId);for(const auto& s:data.sources)needed.insert(s.tilesetId);}}
 std::vector<tiles::Tileset> resources;for(const auto& set:timeline_.state().tilesets)if(needed.count(set.id))resources.push_back(set.id==d.tilesetId?resource:set);
 std::vector<DocumentCel> changed;
 for(const auto& owner:timeline_.state().layers)if(owner.freeTiles){auto data=*owner.freeTiles;bool affected=data.legacyTilesetId==d.tilesetId;for(auto& s:data.sources){if(s.id==d.sourceId){s.offsetX=offsetX;s.offsetY=offsetY;}if(s.tilesetId==d.tilesetId)affected=true;}
 if(!affected)continue;for(const auto& c:timeline_.state().cels)if(c.layerId==owner.id&&c.freeTiles&&c.surface){auto next=c;if(d.placement&&c.id==d.targetCel&&std::none_of(next.freeTiles->instances.begin(),next.freeTiles->instances.end(),[&](const auto& i){return i.id==d.instance.id;}))next.freeTiles->instances.push_back(d.instance);next.surface->pixels=free_tiles::render(data,*next.freeTiles,resources,next.surface->width,next.surface->height,colorMode_==color_mode::Mode::Grayscale);changed.push_back(std::move(next));}}
 // Allocate last-preview state first; mutations below are moves/scalar writes.
 d.lastPixels=std::move(source);d.lastWidth=width;d.lastHeight=height;d.lastX=offsetX;d.lastY=offsetY;
 auto& state=timeline_.state_;*std::find_if(state.tilesets.begin(),state.tilesets.end(),[&](const auto& t){return t.id==d.tilesetId;})=std::move(resource);
 for(auto& owner:state.layers)if(owner.freeTiles)for(auto& s:owner.freeTiles->sources)if(s.id==d.sourceId){s.offsetX=offsetX;s.offsetY=offsetY;}
 for(auto& c:changed){const auto id=c.id;state.cels[timeline_.cels_.at(id)]=std::move(c);timeline_.selectionContent_.erase(id);timeline_.visibleContent_.erase(id);++timeline_.thumbnailStorage_[id].revision;}
 timeline_.invalidateCompositeOrder();d.published=true;d.mutated=true;if(!d.gradientPreview){change_={0,0,width_,height_};publishChange();}
}
// Legacy canvas-input-selection-begin: whole selected instances move by
// placement; partial selections and copy drags edit the primary shared source.
struct Document::FreeTileSelectionMove {
 std::shared_ptr<FreeTileSourceStroke> source;
 std::vector<std::string> instances;
 std::shared_ptr<SelectionRotSpriteSource> sampler;
 std::optional<SelectionMask> targetSelection;
 bool placement=false,changed=false,directFlip=false,sourceFlipped=false;
};
namespace {
// Legacy applyFreeTileSourceSnapshot: restore just this source and rerender its
// current references. Canvas geometry, instance placement and other sources
// belong to any intervening document commands, not to the floating gesture.
void applyFloatingFreeSource(timeline::State& state,const std::string& sourceId,const std::string& setId,int width,int height,int x,int y,const std::vector<Pixel>& pixels,bool grayscale){
 auto set=std::find_if(state.tilesets.begin(),state.tilesets.end(),[&](const auto& value){return value.id==setId;});if(set==state.tilesets.end()||set->tileIds.empty())throw std::logic_error("Missing floating free source");
 set->tileWidth=width;set->tileHeight=height;set->columns=set->rows=1;set->tileIds.resize(1);set->tileSlots={set->tileIds.front()};set->pixels=pixels;
 for(auto& owner:state.layers)if(owner.freeTiles){auto& data=*owner.freeTiles;bool affected=data.legacyTilesetId==setId;for(auto& source:data.sources){if(source.id==sourceId){source.offsetX=x;source.offsetY=y;}if(source.tilesetId==setId)affected=true;}if(!affected)continue;
  for(auto& cel:state.cels)if(cel.layerId==owner.id&&cel.freeTiles&&cel.surface)cel.surface->pixels=free_tiles::render(data,*cel.freeTiles,state.tilesets,cel.surface->width,cel.surface->height,grayscale);
 }
}
}
void Document::cancelFreeTileSelectionMove(){
 auto& f=*floating_;std::size_t extra=0;for(const auto& cel:timeline_.state().cels)if(cel.surface){const auto bytes=convolutionSurfaceBytes(*cel.surface);if(bytes>(std::numeric_limits<std::size_t>::max)()-extra)throw std::length_error("Floating cancel exceeds pixel budget");extra+=bytes;}checkFloatingBudget(f,extra);auto& move=*f.freeTile;auto state=timeline_.state();
 if(move.placement){const auto& before=f.beforeCelTimeline->cels;const auto original=std::find_if(before.begin(),before.end(),[&](const auto& cel){return cel.id==freeTileCel().id;});auto& cel=state.cels[timeline_.cels_.at(original->id)];cel.freeTiles=original->freeTiles;cel.surface->pixels=free_tiles::render(*layer().freeTiles,*cel.freeTiles,state.tilesets,cel.surface->width,cel.surface->height,colorMode_==color_mode::Mode::Grayscale);}
 else{const auto& source=*move.source;applyFloatingFreeSource(state,source.sourceId,source.tilesetId,source.beforeWidth,source.beforeHeight,source.beforeX,source.beforeY,source.beforePixels,colorMode_==color_mode::Mode::Grayscale);}
 timeline::Timeline restored(std::move(state));timeline_=std::move(restored);setSelectionValue(std::move(f.beforeSelection));floating_.reset();change_={0,0,width_,height_};publishChange();
}
// Legacy workspace-commands-selection-flip and workspace-free-tile-selection-flip.
bool Document::flipFreeTileContent(bool horizontal){auto selectionOperation=animationChangeBinding_.selectionOperation(*this,selectionRevision_);
 if(layer().kind!="free-tile"||!activeMaskId_.empty()||layerEffectivelyLocked(layer())||!layerEffectivelyVisible(layer())||hasSelectedGroups())return false;
 if(floating_){
  if(!floating_->freeTile||floating_->transform.quad||!freeTileSelectionTargetBounds(*this))return false;
  auto& f=*floating_;auto& move=*f.freeTile;auto next=f.source;
  for(int y=0;y<next.height;++y)for(int x=0;x<next.width;++x){const auto to=std::size_t(y)*next.width+x,from=std::size_t(horizontal?y:next.height-1-y)*next.width+(horizontal?next.width-1-x:x);next.pixels[to]=f.source.pixels[from];next.mask[to]=f.source.mask[from];}
  auto sampler=std::move(move.sampler);const bool placement=move.placement,flipped=move.sourceFlipped;std::swap(next,f.source);move.placement=false;move.sourceFlipped=true;
  try{transformFreeTileSelectionMove(f.transform);}catch(...){std::swap(next,f.source);move.sampler=std::move(sampler);move.placement=placement;move.sourceFlipped=flipped;throw;}return true;
 }
 if(active())return false;
 // Pixel selection has precedence over timeline scope, as in legacy.
 if(selection_){
  if(!freeTileSelectionTargetBounds(*this)||!beginFreeTileSelectionMove(false,false,0,0))return false;
  auto& f=*floating_;f.freeTile->directFlip=true;auto target=f.transform;target.flipHorizontal=horizontal;target.flipVertical=!horizontal;
  auto after=f.beforeSelection;if(!after->mask.empty()){const auto mask=after->mask;for(int y=0;y<after->height;++y)for(int x=0;x<after->width;++x)after->mask[std::size_t(y)*after->width+x]=mask[std::size_t(horizontal?y:after->height-1-y)*after->width+(horizontal?after->width-1-x:x)];}
  try{transformFreeTileSelectionMove(target);setSelectionValue(std::move(after));HistoryLabelScope label(*this,horizontal?U"水平翻转选区":U"垂直翻转选区");return commitFreeTileSelectionMove();}catch(...){cancelFloatingPaste();throw;}
 }
 // Instance picks are more specific than a lingering Cel selection. Frame
 // selection clears picks in the existing selection model; batch timeline
 // flipping is left to its separate migration.
 const auto ids=selectedFreeTileInstances();if(ids.empty()||!freeTileCel().freeTiles||!freeTileCel().surface)return false;
 auto after=freeTileCel();for(auto& i:after.freeTiles->instances)if(!i.locked&&std::find(ids.begin(),ids.end(),i.id)!=ids.end()){if(horizontal)i.flipHorizontal=!i.flipHorizontal;else i.flipVertical=!i.flipVertical;}
 if(after.freeTiles==freeTileCel().freeTiles)return false;
 after.surface->pixels=free_tiles::render(*layer().freeTiles,*after.freeTiles,timeline_.state().tilesets,after.surface->width,after.surface->height,colorMode_==color_mode::Mode::Grayscale);
 Edit edit{{},state_,nextState_};edit.contentHistory.beforeCels={freeTileCel()};edit.contentHistory.afterCels={after};edit.beforeActive=edit.afterActive=activeLayerId_;edit.beforeFrame=edit.afterFrame=activeFrameId_;reserveHistoryEntries();timeline_.state_.cels[timeline_.cels_.at(after.id)]=std::move(after);change_={0,0,width_,height_};publishChange();pushEdit(std::move(edit),horizontal?U"水平翻转选区":U"垂直翻转选区");return true;
}
bool Document::freeTileSelectionPlacementMoving()const{return floating_&&floating_->freeTile&&floating_->freeTile->placement;}
bool Document::beginFreeTileSelectionMove(bool copy,bool allFrames,int dx,int dy){
 if(floating_){if(!floating_->freeTile)return false;if(copy&&!floating_->copy)commitFloatingPaste();else return true;}
 if(active()||allFrames||!selection_||!freeTileSelectionTargetBounds(*this))return false;
 auto state=std::make_shared<FreeTileSelectionMove>();FloatingPaste f;f.freeTile=state;f.clipboard=false;f.copy=copy;f.beforeSelection=selection_;f.sourceX=selection_->x;f.sourceY=selection_->y;f.layerId=activeLayerId_;f.frameId=activeFrameId_;f.beforeCelTimeline=timeline_.state();f.beforeTimelineSelection=timelineSelection_;f.beforeSelectedFrames=selectedFrames_;
 const auto bounds=*freeTileSelectionTargetBounds(*this);const auto primary=primaryFreeTileInstance();const auto& instances=freeTileCel().freeTiles->instances;const auto& chosen=*std::find_if(instances.begin(),instances.end(),[&](const auto& i){return i.id==primary;});
 auto selected=selectedFreeTileInstances();if(selected.empty())selected={primary};PixelRegion unionBounds;
 for(const auto& id:selected){const auto i=std::find_if(instances.begin(),instances.end(),[&](const auto& v){return v.id==id&&v.visible&&!v.locked;});if(i==instances.end())continue;const auto b=freeTileInstanceBounds(id);if(!b)continue;state->instances.push_back(id);unionBounds.include(b->x,b->y);unionBounds.include(b->x+b->w-1,b->y+b->h-1);}
 bool covers=!copy&&!state->instances.empty()&&std::find(selected.begin(),selected.end(),primary)!=selected.end()&&selection_->x<=unionBounds.x&&selection_->y<=unionBounds.y&&selection_->x+selection_->width>=unionBounds.x+unionBounds.w&&selection_->y+selection_->height>=unionBounds.y+unionBounds.h;
 if(covers&&!selection_->mask.empty())for(int y=unionBounds.y;covers&&y<unionBounds.y+unionBounds.h;++y)for(int x=unionBounds.x;x<unionBounds.x+unionBounds.w;++x)if(!selectionContains(selection_,x,y)){covers=false;break;}
 if(!covers){bool intersects=false;for(int y=std::max(selection_->y,bounds.y);!intersects&&y<std::min(selection_->y+selection_->height,bounds.y+bounds.h);++y)for(int x=std::max(selection_->x,bounds.x);x<std::min(selection_->x+selection_->width,bounds.x+bounds.w);++x)if(selectionContains(selection_,x,y)){intersects=true;break;}if(!intersects)return false;}
 state->placement=covers;
 const auto count=std::uint64_t(selection_->width)*selection_->height;if(selection_->width<1||selection_->height<1||count>raster_memory::pixelLimit())throw std::length_error("自由瓦片选区超出原生内存预算");
 f.source.width=selection_->width;f.source.height=selection_->height;f.source.mask=selection_->mask;if(f.source.mask.empty())f.source.mask.assign(std::size_t(count),1);f.source.pixels.resize(std::size_t(count));
 {
  const auto& source=*freeSourceFor(*layer().freeTiles,chosen);const auto& set=*freeSourceSet(timeline_.state(),source.tilesetId);auto d=std::make_shared<FreeTileSourceStroke>();d->sourceId=source.id;d->tilesetId=set.id;d->targetCel=freeTileCel().id;d->instance=chosen;d->anchor={freeTileCel().surface->offsetX+chosen.x,freeTileCel().surface->offsetY+chosen.y};d->beforeWidth=set.tileWidth;d->beforeHeight=set.tileHeight;d->beforeX=source.offsetX;d->beforeY=source.offsetY;d->beforePixels=tiles::readTile(set,0);state->source=d;
  for(int y=0;y<set.tileHeight;++y)for(int x=0;x<set.tileWidth;++x){const auto q=free_tiles::transform(chosen,source.offsetX+x,source.offsetY+y);const int px=q.first+d->anchor.x-selection_->x,py=q.second+d->anchor.y-selection_->y;if(px>=0&&py>=0&&px<selection_->width&&py<selection_->height)f.source.pixels[std::size_t(py)*selection_->width+px]=d->beforePixels[std::size_t(y)*set.tileWidth+x];}
 }
 f.transform={double(selection_->x),double(selection_->y),double(selection_->width),double(selection_->height)};f.x=selection_->x;f.y=selection_->y;floating_=std::move(f);
 try{if(dx||dy){auto target=floating_->transform;target.x+=dx;target.y+=dy;transformFreeTileSelectionMove(target);}}catch(...){cancelFloatingPaste();throw;}return true;
}
void Document::transformFreeTileSelectionMove(const SelectionTransform& transform){auto selectionOperation=animationChangeBinding_.selectionOperation(*this,selectionRevision_);
 if(!floating_||!floating_->freeTile)return;auto& f=*floating_;auto& move=*f.freeTile;
 const bool translation=transform.x==std::floor(transform.x)&&transform.y==std::floor(transform.y)&&transform.width==f.source.width&&transform.height==f.source.height&&transform.angle==0&&transform.shearX==0&&transform.shearY==0&&!transform.flipHorizontal&&!transform.flipVertical&&!transform.quad;
 // Validate before transformBounds converts floating coordinates to integers.
 for(double value:{transform.x,transform.y,transform.width,transform.height,transform.angle,transform.shearX,transform.shearY})if(!std::isfinite(value)||std::abs(value)>free_tiles::MaxCoordinate)throw std::length_error("自由瓦片选区变换超出限制");
 if(transform.width<1||transform.height<1)throw std::length_error("自由瓦片选区尺寸无效");
 for(auto uv:std::array<TransformPoint,4>{{{0,0},{1,0},{1,1},{0,1}}}){const auto point=transformPoint(transform,uv.x,uv.y);if(!std::isfinite(point.x)||!std::isfinite(point.y)||std::abs(point.x)>free_tiles::MaxCoordinate||std::abs(point.y)>free_tiles::MaxCoordinate)throw std::length_error("自由瓦片选区边界超出限制");}
 const auto destination=transformBounds(transform);if(std::uint64_t(destination.width)*destination.height>raster_memory::pixelLimit())throw std::length_error("自由瓦片变换超出原生内存预算");
 if(layer().id!=f.layerId||frame().id!=f.frameId||!freeTileSelectionTargetBounds(*this))throw std::logic_error("自由瓦片选区目标已改变");
 // Legacy beginFreeTransform changes session geometry only. Installing the
 // initial rectangle must not crop transparent source margins or edit caches.
 if(transform.quad&&!move.source->published){
  const std::array<TransformPoint,4> original{{{double(f.sourceX),double(f.sourceY)},{double(f.sourceX+f.source.width),double(f.sourceY)},{double(f.sourceX+f.source.width),double(f.sourceY+f.source.height)},{double(f.sourceX),double(f.sourceY+f.source.height)}}};bool identity=true;
  for(int i=0;i<4;++i)identity=identity&&(*transform.quad)[i].x==original[i].x&&(*transform.quad)[i].y==original[i].y;
  if(identity){move.placement=false;f.transform=transform;return;}
 }
 const auto tx=std::floor(transform.x),ty=std::floor(transform.y);if(!std::isfinite(tx)||!std::isfinite(ty)||std::abs(tx)>free_tiles::MaxCoordinate||std::abs(ty)>free_tiles::MaxCoordinate)throw std::length_error("自由瓦片选区位置超出限制");const int dx=int(tx)-f.sourceX,dy=int(ty)-f.sourceY;
 auto selected=f.beforeSelection;
 if(translation){if(move.sourceFlipped)selected=SelectionMask{f.sourceX,f.sourceY,f.source.width,f.source.height,f.source.mask};selected->x+=dx;selected->y+=dy;}else selected=transformedSelectionMask(f.source,transform);
 selected=combineSelection(selected,SelectionMask{0,0,width_,height_,{}},3);
 if(move.placement&&translation){
  // Same single-Cel preview strategy as previewFreeTileInstanceMove.
  const auto& original=f.beforeCelTimeline->cels;auto after=*std::find_if(original.begin(),original.end(),[&](const auto& c){return c.id==freeTileCel().id;});
  for(auto& instance:after.freeTiles->instances)if(std::find(move.instances.begin(),move.instances.end(),instance.id)!=move.instances.end()){const auto x=std::int64_t(instance.x)+dx,y=std::int64_t(instance.y)+dy;if(std::abs(x)>free_tiles::MaxCoordinate||std::abs(y)>free_tiles::MaxCoordinate)throw std::length_error("自由瓦片实例位置超出限制");instance.x=int(x);instance.y=int(y);}
  if(after.freeTiles!=freeTileCel().freeTiles){after.surface->pixels=free_tiles::render(*layer().freeTiles,*after.freeTiles,timeline_.state().tilesets,after.surface->width,after.surface->height,colorMode_==color_mode::Mode::Grayscale);timeline_.state_.cels[timeline_.cels_.at(after.id)]=std::move(after);}move.changed=dx||dy;
 }else{
  auto& d=*move.source;PixelRegion sourceBounds;for(int y:{0,d.beforeHeight-1})for(int x:{0,d.beforeWidth-1}){const auto q=free_tiles::transform(d.instance,d.beforeX+x,d.beforeY+y);sourceBounds.include(q.first+d.anchor.x,q.second+d.anchor.y);}
  const int padding=std::clamp(std::max(width_,height_),16,128),left=std::min({0,sourceBounds.x,destination.x,f.sourceX})-padding,top=std::min({0,sourceBounds.y,destination.y,f.sourceY})-padding;
  const auto right=std::max({std::int64_t(width_),std::int64_t(sourceBounds.x)+sourceBounds.w,std::int64_t(destination.x)+destination.width,std::int64_t(f.sourceX)+f.source.width})+padding,bottom=std::max({std::int64_t(height_),std::int64_t(sourceBounds.y)+sourceBounds.h,std::int64_t(destination.y)+destination.height,std::int64_t(f.sourceY)+f.source.height})+padding;
  const auto w=right-left,h=bottom-top;if(w<1||h<1||w*h>raster_memory::pixelLimit())throw std::length_error("自由瓦片源临时画布超出原生内存预算");
  auto raster=std::make_unique<Document>(1,1);raster->width_=int(w);raster->height_=int(h);auto data=raster->timeline_.state();data.canvasWidth=int(w);data.canvasHeight=int(h);auto& surface=*data.cels.front().surface;surface.width=int(w);surface.height=int(h);surface.pixels=std::vector<Pixel>(std::size_t(w*h));auto& pixels=surface.pixels;
  for(int y=0;y<d.beforeHeight;++y)for(int x=0;x<d.beforeWidth;++x){const auto q=free_tiles::transform(d.instance,d.beforeX+x,d.beforeY+y);pixels[std::size_t(q.second+d.anchor.y-top)*w+q.first+d.anchor.x-left]=d.beforePixels[std::size_t(y)*d.beforeWidth+x];}
  if(!f.copy)for(int y=0;y<f.source.height;++y)for(int x=0;x<f.source.width;++x)if(selectionContains(f.beforeSelection,f.sourceX+x,f.sourceY+y))pixels[std::size_t(f.sourceY+y-top)*w+f.sourceX+x-left]=0;
  if(!translation){
   auto local=transform;local.x-=left;local.y-=top;if(local.flipOriginX)*local.flipOriginX-=left;if(local.flipOriginY)*local.flipOriginY-=top;
   if(local.quad){auto quad=*local.quad;for(auto& point:quad){point.x-=left;point.y-=top;}local.quad=quad;}
   if(f.rotSprite&&!move.sampler)move.sampler=std::make_shared<SelectionRotSpriteSource>(f.source);
   const auto cells=f.rotSprite?rotSpriteSelectionCells(f.source,local,int(w),int(h),*move.sampler):fastSelectionTransformCells(f.source,local,int(w),int(h),move.directFlip);
   for(const auto& cell:cells){const auto at=std::size_t(cell.y)*w+cell.x;pixels[at]=move.directFlip?cell.value:brushComposite(pixels[at],cell.value,100);}
  }else if(f.copy||dx||dy||move.sourceFlipped)for(int y=0;y<f.source.height;++y)for(int x=0;x<f.source.width;++x){const auto i=std::size_t(y)*f.source.width+x;if(f.source.mask[i]&&(f.source.pixels[i]>>24)){const auto at=std::size_t(int(ty)+y-top)*w+int(tx)+x-left;pixels[at]=brushComposite(pixels[at],f.source.pixels[i],100);}}
  else {for(int y=0;y<f.source.height;++y)for(int x=0;x<f.source.width;++x){const auto i=std::size_t(y)*f.source.width+x;if(f.source.mask[i])pixels[std::size_t(f.sourceY+y-top)*w+f.sourceX+x-left]=f.source.pixels[i];}}
  raster->timeline_=timeline::Timeline(std::move(data));d.raster=std::move(raster);d.origin={left,top};d.scan={0,0,int(w),int(h)};// A handle transform edits the primary source even when the mask covers whole instances.
  // Restore a preceding placement preview only for this Cel; failed publication is atomic.
  std::optional<DocumentCel> previous;if(move.placement){previous=freeTileCel();const auto& original=f.beforeCelTimeline->cels;timeline_.state_.cels[timeline_.cels_.at(previous->id)]=*std::find_if(original.begin(),original.end(),[&](const auto& c){return c.id==previous->id;});}
  try{publishFreeTileSourceStroke(d);}catch(...){if(previous)timeline_.state_.cels[timeline_.cels_.at(previous->id)]=std::move(*previous);throw;}
  move.placement=false;move.changed=d.beforeWidth!=d.lastWidth||d.beforeHeight!=d.lastHeight||d.beforeX!=d.lastX||d.beforeY!=d.lastY||d.beforePixels!=d.lastPixels;
 }
 f.transform=transform;if(translation){f.transform.x=tx;f.transform.y=ty;}f.x=int(tx);f.y=int(ty);setSelectionValue(std::move(selected));move.targetSelection=selection_;change_={0,0,width_,height_};publishChange();
}
bool Document::commitFreeTileSelectionMove(){auto selectionOperation=animationChangeBinding_.selectionOperation(*this,selectionRevision_,bool(floating_));
 if(!floating_||!floating_->freeTile)return false;auto& f=*floating_;if(!f.freeTile->directFlip&&f.freeTile->targetSelection)setSelectionValue(f.freeTile->targetSelection);const bool changed=f.freeTile->changed,selectionChanged=!selectionEqual(f.beforeSelection,selection_);if(!changed&&!selectionChanged){floating_.reset();return false;}
 reserveHistoryEntries();Edit e{{},state_,changed?nextState_:state_};e.documentChanged=changed;e.beforeActive=e.afterActive=f.layerId;e.beforeFrame=e.afterFrame=f.frameId;e.pixelSelectionHistory.pixelSelectionEdit=true;e.pixelSelectionHistory.beforePixelsSelection=f.beforeSelection;e.pixelSelectionHistory.afterPixelsSelection=selection_;
 if(changed&&f.freeTile->placement){const auto& original=f.beforeCelTimeline->cels;e.contentHistory.beforeCels.push_back(*std::find_if(original.begin(),original.end(),[&](const auto& c){return c.id==freeTileCel().id;}));e.contentHistory.afterCels.push_back(freeTileCel());}
 else if(changed){
  const auto& source=*f.freeTile->source;auto before=timeline_.state(),after=before;const bool grayscale=colorMode_==color_mode::Mode::Grayscale;
  applyFloatingFreeSource(before,source.sourceId,source.tilesetId,source.beforeWidth,source.beforeHeight,source.beforeX,source.beforeY,source.beforePixels,grayscale);
  applyFloatingFreeSource(after,source.sourceId,source.tilesetId,source.lastWidth,source.lastHeight,source.lastX,source.lastY,source.lastPixels,grayscale);
  e.snapshotHistory.beforeTimeline=std::move(before);e.snapshotHistory.afterTimeline=after;e.beforeTimelineSelection=e.afterTimelineSelection=timelineSelection_;e.beforeSelection=e.afterSelection=selectedFrames_;timeline_=timeline::Timeline(std::move(after));
 }
 const auto label=f.copy?U"复制选区内容":f.transform.angle!=0?U"旋转选区内容":f.transform.width!=f.source.width||f.transform.height!=f.source.height||f.transform.shearX!=0||f.transform.shearY!=0||f.transform.flipHorizontal||f.transform.flipVertical||f.transform.quad?U"变换选区内容":U"移动选区内容";floating_.reset();pushEdit(std::move(e),label);return changed;
}
bool Document::commitFreeTileSourceStroke(){
 if(!freeSourceStroke_)return false;auto& d=*freeSourceStroke_;const bool sourceChanged=d.beforeWidth!=d.lastWidth||d.beforeHeight!=d.lastHeight||d.beforeX!=d.lastX||d.beforeY!=d.lastY||d.beforePixels!=d.lastPixels;
 if(!sourceChanged&&!d.placement){cancelFreeTileSourceStroke();return false;}
 Edit e{{},state_,nextState_};e.snapshotHistory.beforeTimeline=d.before.state();e.snapshotHistory.afterTimeline=timeline_.state();e.beforeActive=e.afterActive=activeLayerId_;e.beforeFrame=e.afterFrame=activeFrameId_;reserveHistoryEntries();freeSourceStroke_.reset();pushEdit(std::move(e),U"绘制自由瓦片源");projectInformation_.drawing(std::max<std::int64_t>(1,std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-projectStrokeStarted_).count()));return true;
}
void Document::cancelFreeTileSourceStroke(){if(!freeSourceStroke_)return;auto d=std::move(freeSourceStroke_);if(d->gradientPreview&&gradient_){gradient_.reset();++gradientRevision_;}if(d->mutated){timeline_=d->before;change_={0,0,width_,height_};publishChange();}}

// Gradient dispatch lives with the shared-source transaction adapter.
bool Document::beginGradient(Point seed,WandOptions options){commitFloatingPaste();cancelStroke();if(!activeMaskId_.empty())return beginMaskPreview(seed,options,false);if(layer().kind=="tilemap")return beginTilemapPreview(seed,options,false);if(layer().kind=="free-tile"){
 if(active()||freeTilePaintMode())return false;
 try{
  if(!beginFreeTileSourceStroke(seed,0,{},nullptr,0,nullptr,false))return false;
  auto& d=*freeSourceStroke_;auto& raster=*d.raster;raster.cancelStroke();
  timeline_=d.before;d.mutated=false;d.gradientPreview=true;
  const Point local{seed.x-d.origin.x,seed.y-d.origin.y};
  if(!raster.beginGradient(local,options)){cancelFreeTileSourceStroke();return false;}
  gradient_=GradientPreview{seed,cel().id,layer().id,frame().id,{},selection_,{},options,contentRevision_};
  gradient_->tilemapDisplay=timeline_;gradient_->tilemapRegions={{0,0,width_,height_}};++gradientRevision_;return true;
 }catch(...){cancelGradient();cancelFreeTileSourceStroke();throw;}
}if(!rasterToolsAvailable() || seed.x<0 || seed.y<0 || seed.x>=width_ || seed.y>=height_ || (selection_ && !selectionContains(selection_,seed.x,seed.y)))return false;if(indexedGradientAvailable())return beginIndexedGradient(seed,options);if(!timeline_.findCel(layer().id,frame().id)){
 const std::size_t limit=raster_memory::byteLimit();std::size_t used=0;
 auto account=[&](std::size_t count){if(count>(limit-used)/sizeof(Pixel))throw std::length_error("Gradient preview exceeds document pixel budget");used+=count*sizeof(Pixel);};
 for(const auto& c:timeline_.state().cels)if(c.surface)account(c.surface->pixels.size());
 const auto count=std::size_t(width_)*height_;account(count);account(count);if(options.visibleLayers)account(count);
 std::vector<Pixel> baseline(count);options.gapClosing=false;const auto source=options.visibleLayers?[&]{const RasterColorContext colors(palette_.entries,palette_.order(),colorMode_,pixelFormat_);return compositeNormalRegion(timeline_,frame().id,{0,0,width_,height_},{},nullptr,0,0,0,false,{},{},nullptr,nullptr,&colors);}():std::vector<Pixel>{};auto region=fastRegionSelection(options.visibleLayers?source:baseline,width_,height_,seed.x,seed.y,options);if(!region)return false;GradientPreview pending{seed,{},layer().id,frame().id,baseline,selection_,std::move(region),options,contentRevision_};pending.absentRaster=true;pending.absentRasterBaseline=std::move(baseline);gradient_=std::move(pending);++gradientRevision_;return true;
 }{const auto r=timeline_.resolveSurface(cel().id);if(r.issue!=timeline::LinkIssue::None||!r.source||!r.surface)throw std::logic_error("Invalid gradient owner");if(!raster::fullCanvas(*r.surface,width_,height_))return beginSparseGradient(seed,options);}options.gapClosing=false;const auto source=options.visibleLayers?[&]{const RasterColorContext colors(palette_.entries,palette_.order(),colorMode_,pixelFormat_);return compositeNormalRegion(timeline_,frame().id,{0,0,width_,height_},{},nullptr,0,0,0,false,{},{},nullptr,nullptr,&colors);}():std::vector<Pixel>{};auto region=fastRegionSelection(options.visibleLayers?source:pixels(),width_,height_,seed.x,seed.y,options);if(!region)return false;gradient_=GradientPreview{seed,cel().id,layer().id,frame().id,pixels(),selection_,std::move(region),options,contentRevision_};++gradientRevision_;return true;}
bool Document::updateGradient(const GradientSpec& spec,WandOptions options){if(!gradient_)return false;auto& g=*gradient_;if(freeSourceStroke_&&freeSourceStroke_->gradientPreview){
 auto& d=*freeSourceStroke_;auto& raster=*d.raster;
 if(g.contentRevision!=contentRevision_||!selectionEqual(g.selection,selection_)||g.layerId!=layer().id||g.frameId!=frame().id||freeTilePaintMode()||layerEffectivelyLocked(layer())||!layerEffectivelyVisible(layer())){cancelGradient();return false;}
 try{
  auto local=spec;local.start.x-=d.origin.x;local.start.y-=d.origin.y;local.end.x-=d.origin.x;local.end.y-=d.origin.y;
  if(local.geometry){local.geometry->center.x-=d.origin.x;local.geometry->center.y-=d.origin.y;}
  if(!raster.updateGradient(local,options)){cancelGradient();return false;}
  d.gradientMoved=spec.start.x!=spec.end.x||spec.start.y!=spec.end.y;
  // Present canonical source pixels through the existing timeline preview,
  // while keeping authoritative resources and save output at their baseline.
  if(raster.gradient_->region){const auto& r=*raster.gradient_->region;d.scan.include(r.x,r.y);d.scan.include(r.x+r.width-1,r.y+r.height-1);}
  auto& storage=raster.pixelStorage();storage.swap(raster.gradient_->preview);
  try{d.published=false;publishFreeTileSourceStroke();g.tilemapDisplay=timeline_;timeline_=d.before;d.mutated=false;storage.swap(raster.gradient_->preview);}
  catch(...){storage.swap(raster.gradient_->preview);throw;}
  g.options=options;++gradientRevision_;return true;
 }catch(...){cancelGradient();throw;}
}if(g.contentRevision!=contentRevision_ || !selectionEqual(g.selection,selection_) || g.layerId!=layer().id || g.frameId!=frame().id || !(g.mask?maskPreviewValid():g.tilemap?tilemapPreviewValid():rasterToolsAvailable())){cancelGradient();return false;}if(g.indexedDisplay)return updateIndexedGradient(spec,options);if(g.sparse)return updateSparseGradient(spec,options);options.gapClosing=false;const bool regionChanged=options.tolerance!=g.options.tolerance || options.contiguous!=g.options.contiguous || options.connectivity!=g.options.connectivity || options.visibleLayers!=g.options.visibleLayers;const auto& baseline=previewBaseline();const auto previousRegion=(regionChanged||std::getenv("MOONSPRITE_TOOL_REFERENCE"))?g.region:std::optional<SelectionMask>{};if(regionChanged){const auto source=options.visibleLayers?[&]{const RasterColorContext colors(palette_.entries,palette_.order(),colorMode_,pixelFormat_);return compositeNormalRegion(timeline_,frame().id,{0,0,width_,height_},{},nullptr,0,0,0,false,{},{},nullptr,nullptr,&colors);}():std::vector<Pixel>{};g.region=fastRegionSelection(options.visibleLayers?source:previewBaseline(),width_,height_,g.seed.x,g.seed.y,options);g.options=options;}
 if(previousRegion){const auto& r=*previousRegion;for(int y=r.y;y<r.y+r.height;++y)std::copy_n(baseline.begin()+std::size_t(y)*width_+r.x,r.width,g.preview.begin()+std::size_t(y)*width_+r.x);}if(g.region){const auto& r=*g.region;PreparedGradientSampler sample(spec);std::vector<Pixel> row(r.width);if(std::getenv("MOONSPRITE_TOOL_REFERENCE")){for(int y=r.y;y<r.y+r.height;++y){sample.row(y,r.x,r.x+r.width,row.data());for(int x=r.x;x<r.x+r.width;++x){const auto i=std::size_t(y)*width_+x;const auto current=baseline[i];const auto source=row[x-r.x];{const auto painted=selectionContains(g.region,x,y) && (!g.selection || selectionContains(g.selection,x,y)) && (source>>24)?brushComposite(current,source,100):current;g.preview[i]=painted!=current?normalizeCanvasPacked(painted,bool(g.mask)):painted;}}}}
 else if(!g.mask&&colorMode_==color_mode::Mode::Rgba&&pixelFormat_==color_mode::PixelFormat::Rgba32&&!std::getenv("MOONSPRITE_INTERACTION_V2_REFERENCE")&&!std::getenv("MOONSPRITE_INTERACTION_V3_REFERENCE"))paintGradientRgbaPreview(spec,r,g.selection,baseline.data(),g.preview.data(),width_);else visitGradientRuns(r,g.selection,[&](int y,int left,int right){sample.row(y,left,right,row.data());if(!g.mask&&colorMode_==color_mode::Mode::Rgba&&pixelFormat_==color_mode::PixelFormat::Rgba32&&!std::getenv("MOONSPRITE_INTERACTION_V2_REFERENCE")){const auto offset=std::size_t(y)*width_+left;gradientPreviewRow(g.preview.data()+offset,baseline.data()+offset,row.data(),right-left);return;}for(int x=left;x<right;++x){const auto i=std::size_t(y)*width_+x;const auto current=baseline[i],source=row[x-left];const auto painted=(source>>24)?gradientPreviewOver(current,source):current;g.preview[i]=painted!=current?normalizeCanvasPacked(painted,bool(g.mask)):painted;}});}if(g.tilemap)publishTilemapPreview();publishMaskPreview();++gradientRevision_;return true;}
void Document::cancelGradient(){if(freeSourceStroke_&&freeSourceStroke_->gradientPreview)cancelFreeTileSourceStroke();if(gradient_){gradient_.reset();++gradientRevision_;}}
bool Document::commitGradient(){if(!gradient_)return false;const auto& g=*gradient_;if(g.shape&&!g.mask&&layer().kind=="free-tile"){
 if(g.contentRevision!=contentRevision_||!selectionEqual(g.selection,selection_)||g.layerId!=layer().id||g.frameId!=frame().id||freeTilePaintMode()||layerEffectivelyLocked(layer())||!layerEffectivelyVisible(layer())||!g.region||!g.tilemapDisplay){cancelGradient();return false;}
 Edit edit{{},state_,nextState_};edit.snapshotHistory.beforeTimeline=timeline_.state();edit.snapshotHistory.afterTimeline=g.tilemapDisplay->state();edit.beforeActive=edit.afterActive=activeLayerId_;edit.beforeFrame=edit.afterFrame=activeFrameId_;reserveHistoryEntries();
 timeline_=std::move(*gradient_->tilemapDisplay);gradient_.reset();++gradientRevision_;change_={0,0,width_,height_};publishChange();pushEdit(std::move(edit),U"绘制自由瓦片源");projectInformation_.drawing(std::max<std::int64_t>(1,std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-projectStrokeStarted_).count()));return true;
}if(freeSourceStroke_&&freeSourceStroke_->gradientPreview){
 auto& d=*freeSourceStroke_;
 if(g.contentRevision!=contentRevision_||!selectionEqual(g.selection,selection_)||g.layerId!=layer().id||g.frameId!=frame().id||!d.gradientMoved||freeTilePaintMode()||layerEffectivelyLocked(layer())||!layerEffectivelyVisible(layer())){cancelGradient();return false;}
 try{
  if(!d.raster->commitGradient()){cancelGradient();return false;}
  gradient_.reset();++gradientRevision_;d.gradientPreview=false;d.published=false;
  HistoryLabelScope label(*this,U"渐变");publishFreeTileSourceStroke();return commitFreeTileSourceStroke();
 }catch(...){cancelGradient();cancelFreeTileSourceStroke();throw;}
}if(g.contentRevision!=contentRevision_ || !selectionEqual(g.selection,selection_) || g.layerId!=layer().id || g.frameId!=frame().id || !(g.mask?maskPreviewValid():g.tilemap?tilemapPreviewValid():rasterToolsAvailable())){cancelGradient();return false;}if(g.absentRaster){
 if(timeline_.findCel(layer().id,frame().id)){cancelGradient();return false;}
 const auto& baseline=*g.absentRasterBaseline;Edit edit{{},state_,nextState_};edit.beforeSelection=edit.afterSelection=selectedFrames_;PixelRegion dirty;std::size_t changedCount=0;for(std::size_t i=0;i<baseline.size();++i)if(g.preview[i]!=baseline[i]){dirty.include(int(i%width_),int(i/width_));++changedCount;}if(dirty.empty()){cancelGradient();return false;}
 // legacy gradient.ts DENSE_GRADIENT_MIN_PIXELS / applyDenseGradient:
 // large rectangular edits retain two packed buffers instead of per-point records.
 const int paintLeft=g.shape?dirty.x:std::max({0,g.selection?g.selection->x:0,g.region?g.region->x:0}),paintTop=g.shape?dirty.y:std::max({0,g.selection?g.selection->y:0,g.region?g.region->y:0});
 const int paintRight=g.shape?dirty.x+dirty.w:int(std::min<std::int64_t>({width_,g.selection?std::int64_t(g.selection->x)+g.selection->width:width_,g.region?std::int64_t(g.region->x)+g.region->width:width_})),paintBottom=g.shape?dirty.y+dirty.h:int(std::min<std::int64_t>({height_,g.selection?std::int64_t(g.selection->y)+g.selection->height:height_,g.region?std::int64_t(g.region->y)+g.region->height:height_}));
 if(g.shape&&g.indexedDisplay?(changedCount>=256&&std::size_t(dirty.w)*dirty.h<=changedCount*3):(paintRight>paintLeft&&paintBottom>paintTop&&std::size_t(paintRight-paintLeft)*(paintBottom-paintTop)>=512*512)){DensePixels dense{paintLeft,paintTop,paintRight-paintLeft,paintBottom-paintTop,{},{}};const auto count=std::size_t(dense.width)*dense.height;dense.before.reserve(count);dense.after.reserve(count);for(int y=paintTop;y<paintBottom;++y){const auto start=std::size_t(y)*width_+paintLeft;dense.before.insert(dense.before.end(),baseline.begin()+start,baseline.begin()+start+dense.width);dense.after.insert(dense.after.end(),g.preview.begin()+start,g.preview.begin()+start+dense.width);}edit.contentHistory.dense=std::move(dense);}
 else for(int y=dirty.y;y<dirty.y+dirty.h;++y)for(int x=dirty.x;x<dirty.x+dirty.w;++x){const auto i=std::size_t(y)*width_+x;if(g.preview[i]!=baseline[i])edit.pixels.push_back({i,baseline[i],g.preview[i]});}
 auto candidate=timeline_.state();timeline::Cel created;created.id="cel-"+layer().id+"-"+frame().id;for(std::size_t suffix=1;timeline_.findCelById(created.id);++suffix)created.id="cel-"+layer().id+"-"+frame().id+"-"+std::to_string(suffix);created.layerId=layer().id;created.frameId=frame().id;created.opacity=layer().opacity;created.surface=timeline::Surface{width_,height_,0,0,{},{},timeline::LinkedPixelStorage(g.preview)};if(indexedGradientAvailable())created.surface->format=timeline::RasterFormat::Indexed;edit.contentHistory.targetCelId=created.id;edit.contentHistory.pixelAddress=PixelAddressSpace{width_,height_,0,0};const auto preferredOwner=created.id;candidate.cels.push_back(std::move(created));timeline::Timeline prepared(std::move(candidate),preferredOwner);reserveHistoryEntries();auto previous=std::move(timeline_);timeline_=std::move(prepared);try{pushEdit(std::move(edit),U"渐变");}catch(...){timeline_=std::move(previous);throw;}gradient_.reset();++gradientRevision_;change_=dirty;publishChange();return true;
 }if(g.mask)return commitMaskPreview();if(g.tilemap)return commitTilemapPreview();if(g.sparse)return g.shape?commitSparseShape():commitSparseGradient();Edit edit{{},state_,nextState_};edit.contentHistory.targetCelId=g.celId;edit.beforeSelection=edit.afterSelection=selectedFrames_;if(g.indexedDisplay){const auto& s=*activeSurfaceIfPresent();edit.contentHistory.pixelAddress=PixelAddressSpace{width_,height_,raster::coordinate(std::int64_t(s.storageOriginX.value_or(0))-s.offsetX),raster::coordinate(std::int64_t(s.storageOriginY.value_or(0))-s.offsetY)};}int left=width_,top=height_,right=0,bottom=0;for(int y=0;y<height_;++y)for(int x=0;x<width_;++x){const auto i=std::size_t(y)*width_+x;if(pixels()[i]!=g.preview[i]){left=std::min(left,x);right=std::max(right,x+1);top=std::min(top,y);bottom=std::max(bottom,y+1);}}if(right<=left){cancelGradient();return false;}reserveHistoryEntries();
 // Gradient dense admission follows legacy paint bounds, independently of
 // changed pixels. Shape preview retains its existing dirty-bounds policy.
 const int denseLeft=g.shape?left:std::max({0,g.selection?g.selection->x:0,g.region?g.region->x:0}),denseTop=g.shape?top:std::max({0,g.selection?g.selection->y:0,g.region?g.region->y:0});
 const int denseRight=g.shape?right:int(std::min<std::int64_t>({width_,g.selection?std::int64_t(g.selection->x)+g.selection->width:width_,g.region?std::int64_t(g.region->x)+g.region->width:width_})),denseBottom=g.shape?bottom:int(std::min<std::int64_t>({height_,g.selection?std::int64_t(g.selection->y)+g.selection->height:height_,g.region?std::int64_t(g.region->y)+g.region->height:height_}));
 if(!(g.shape&&g.indexedDisplay)&&denseRight>denseLeft&&denseBottom>denseTop&&std::size_t(denseRight-denseLeft)*(denseBottom-denseTop)>=512*512){DensePixels dense{denseLeft,denseTop,denseRight-denseLeft,denseBottom-denseTop,{},{}};dense.before.reserve(std::size_t(dense.width)*dense.height);dense.after.reserve(std::size_t(dense.width)*dense.height);for(int y=denseTop;y<denseBottom;++y){dense.before.insert(dense.before.end(),pixels().begin()+std::size_t(y)*width_+denseLeft,pixels().begin()+std::size_t(y)*width_+denseRight);dense.after.insert(dense.after.end(),g.preview.begin()+std::size_t(y)*width_+denseLeft,g.preview.begin()+std::size_t(y)*width_+denseRight);}edit.contentHistory.dense=std::move(dense);}else{for(int y=top;y<bottom;++y)for(int x=left;x<right;++x){const auto i=std::size_t(y)*width_+x;if(pixels()[i]!=g.preview[i])edit.pixels.push_back({i,pixels()[i],g.preview[i]});}}
 auto result=std::move(gradient_->preview);gradient_.reset();++gradientRevision_;auto& storage=pixelStorage();for(int y=top;y<bottom;++y)std::copy_n(result.begin()+std::size_t(y)*width_+left,right-left,storage.begin()+std::size_t(y)*width_+left);change_={left,top,right-left,bottom-top};publishChange();pushEdit(std::move(edit),U"渐变");return true;
}


bool Document::paintGeometricBrushPath(const std::vector<SelectionPoint>& points,Pixel color,BrushOptions brush,const PatternBrush* image,double angle,std::optional<Point> sourceSeed,repeat::Mode repeatMode){
 if(points.empty())return false;brush.opacity=100;brush.perfectPixels=false;
 if(indexedGradientAvailable()){
  if(active()||!beginShapePreview())return false;
  try{if(!updateIndexedBrushPath(points,color,brush,image,angle,false,repeatMode)){cancelShapePreview();return false;}return commitShapePreview();}
  catch(...){cancelShapePreview();throw;}
 }
 if(activeMaskId_.empty()&&layer().kind=="free-tile"){
  if(active()||freeTilePaintMode())return false;
  try{
   if(!beginFreeTileSourceStroke(sourceSeed.value_or(Point{points.front().x,points.front().y}),color,brush,image,angle,nullptr,false))return false;
   auto& d=*freeSourceStroke_;auto& raster=*d.raster;raster.cancelStroke();for(const auto& p:points)d.local({p.x,p.y});
   std::vector<SelectionPoint> local;local.reserve(points.size());for(const auto& p:points)local.push_back({p.x-d.origin.x,p.y-d.origin.y});
   if(!raster.paintGeometricBrushPath(local,color,brush,image,angle)){cancelFreeTileSourceStroke();return false;}
   publishFreeTileSourceStroke();return commitFreeTileSourceStroke();
  }catch(...){cancelFreeTileSourceStroke();throw;}
 }
 try{beginStroke({points.front().x,points.front().y},color,brush,image,angle,nullptr,false);if(!active_)return false;
  const int dimension=imageStamp_?std::max(imageStamp_->width,imageStamp_->height):basicBrushExtent(brush_,angle),spacing=brush_.shape==BrushShape::Line?1:std::max(1,dimension/16);int since=0;
  for(std::size_t i=0;i<points.size();++i){if(i)++since;if(i&&i+1<points.size()&&since<spacing)continue;stamp(points[i].x,points[i].y);since=0;}
  publishChange();return commitStroke();
 }catch(...){cancelStroke();throw;}
}

bool Document::beginShapePreview(std::optional<Point> sourceSeed){commitFloatingPaste();cancelStroke();if(!activeMaskId_.empty())return beginMaskPreview({}, {},true);if(layer().kind=="tilemap")return beginTilemapPreview({}, {},true);if(layer().kind=="free-tile"){
 if(active()||freeTilePaintMode()||!layer().freeTiles||layer().freeTiles->sources.empty()||hasSelectedGroups()||layerEffectivelyLocked(layer())||!layerEffectivelyVisible(layer()))return false;
 gradient_=GradientPreview{{},cel().id,layer().id,frame().id,{},selection_,{},{},contentRevision_,true};gradient_->sourceShapeSeed=sourceSeed;gradient_->tilemapDisplay=timeline_;gradient_->tilemapRegions={{0,0,width_,height_}};projectStrokeStarted_=std::chrono::steady_clock::now();++gradientRevision_;return true;
}if(!rasterToolsAvailable())return false;if(indexedGradientAvailable())return beginIndexedShape();if(!timeline_.findCel(layer().id,frame().id)){

 const std::size_t limit=raster_memory::byteLimit();std::size_t used=0;auto account=[&](std::size_t count){if(count>(limit-used)/sizeof(Pixel))throw std::length_error("Shape preview exceeds document pixel budget");used+=count*sizeof(Pixel);};for(const auto& c:timeline_.state().cels)if(c.surface)account(c.surface->pixels.size());const auto count=std::size_t(width_)*height_;account(count);account(count);if(gradient_){account(gradient_->preview.size());if(gradient_->absentRasterBaseline)account(gradient_->absentRasterBaseline->size());if(gradient_->sparse)account(gradient_->sparse->canvas.size());}
 std::vector<Pixel> baseline(count);GradientPreview pending{{},{},layer().id,frame().id,baseline,selection_,{},{},contentRevision_,true};pending.absentRaster=true;pending.absentRasterBaseline=std::move(baseline);gradient_=std::move(pending);++gradientRevision_;return true;
 }{const auto r=timeline_.resolveSurface(cel().id);if(r.issue!=timeline::LinkIssue::None||!r.source||!r.surface)throw std::logic_error("Invalid shape owner");if(!raster::fullCanvas(*r.surface,width_,height_))return beginSparseShape();}gradient_=GradientPreview{{},cel().id,layer().id,frame().id,pixels(),selection_,{},{},contentRevision_,true};++gradientRevision_;return true;}
bool Document::updateShapePreview(const ShapeSpec& input,Pixel color){if(!shapeActive())return false;auto spec=input;const bool regular=spec.kind==ShapeKind::Rectangle||spec.kind==ShapeKind::RectangleOutline||spec.kind==ShapeKind::Ellipse||spec.kind==ShapeKind::EllipseOutline;
 // User-approved integer placement for zero-rotation regular primitives.
 if(regular&&std::abs(std::fmod(spec.bounds.angle,360.))<1e-9){spec.bounds.x=std::floor(spec.bounds.x+.5);spec.bounds.y=std::floor(spec.bounds.y+.5);}
 const bool pathShape=spec.kind==ShapeKind::Polygon||spec.kind==ShapeKind::Freeform;auto& g=*gradient_;if(!g.mask&&layer().kind=="free-tile"){
 if(g.contentRevision!=contentRevision_||!selectionEqual(g.selection,selection_)||g.layerId!=layer().id||g.frameId!=frame().id||freeTilePaintMode()||layerEffectivelyLocked(layer())||!layerEffectivelyVisible(layer())){cancelGradient();return false;}
 if(spec.kind==ShapeKind::Curve){cancelGradient();return false;}
 try{
  // Existing isolated preview pattern: run the actual source transaction on a
  // COW draft and keep the authoritative timeline untouched until confirmation.
  auto draft=std::make_unique<Document>(width_,height_);draft->pixelFormat_=pixelFormat_;draft->colorMode_=colorMode_;draft->timeline_=timeline_;draft->activeLayerId_=activeLayerId_;draft->activeFrameId_=activeFrameId_;draft->setSelectionValue(selection_);draft->tileSelection_=tileSelection_;draft->freeInstanceSelected_=freeInstanceSelected_;draft->freeInstancePrimary_=freeInstancePrimary_;draft->freeInstanceSelectionFrame_=freeInstanceSelectionFrame_;
  bool changed=false;
  if(!g.sourceShapeSeed)g.sourceShapeSeed=Point{int(spec.start.x),int(spec.start.y)};
  if(draft->beginFreeTileSourceStroke(*g.sourceShapeSeed,color,spec.brush,nullptr,0,nullptr,false)){
   auto& d=*draft->freeSourceStroke_;auto& raster=*d.raster;raster.cancelStroke();
   const auto bounds=transformBounds(spec.bounds);d.local({bounds.x,bounds.y});d.local({bounds.x+bounds.width-1,bounds.y+bounds.height-1});d.local({int(spec.start.x),int(spec.start.y)});d.local({int(spec.end.x),int(spec.end.y)});
   for(const auto& point:spec.polygonPath)d.local({point.x,point.y});for(const auto& point:spec.polygonContour)d.local({point.x,point.y});
   auto local=spec;if(local.kind!=ShapeKind::Line)local.brush.ink=InkMode::Simple;local.start.x-=d.origin.x;local.start.y-=d.origin.y;local.end.x-=d.origin.x;local.end.y-=d.origin.y;local.bounds.x-=d.origin.x;local.bounds.y-=d.origin.y;
   if(local.bounds.flipOriginX)*local.bounds.flipOriginX-=d.origin.x;if(local.bounds.flipOriginY)*local.bounds.flipOriginY-=d.origin.y;if(local.bounds.quad)for(auto& point:*local.bounds.quad){point.x-=d.origin.x;point.y-=d.origin.y;}
   for(auto& point:local.polygonPath){point.x-=d.origin.x;point.y-=d.origin.y;}for(auto& point:local.polygonContour){point.x-=d.origin.x;point.y-=d.origin.y;}
   // Legacy commitShapePoints receives points clipped by the main document's
   // filledPolygonPathPixelPoints/filledShapePathPixelPoints before local mapping.
   if((spec.kind==ShapeKind::Polygon||spec.kind==ShapeKind::Freeform)&&spec.polygonFilled){local.polygonFilled=false;local.polygonContour.clear();if(auto mask=shapeMask(spec,width_,height_))for(int y=mask->y;y<mask->y+mask->height;++y)for(int x=mask->x;x<mask->x+mask->width;++x)if(selectionContains(mask,x,y))local.polygonContour.push_back({x-d.origin.x,y-d.origin.y});}
   if(raster.beginShapePreview()&&raster.updateShapePreview(local,color)&&raster.commitShapePreview()){draft->publishFreeTileSourceStroke();changed=draft->commitFreeTileSourceStroke();}else draft->cancelFreeTileSourceStroke();
  }
  g.tilemapDisplay=std::move(draft->timeline_);g.tilemapRegions={{0,0,width_,height_}};g.region=changed?std::optional<SelectionMask>{SelectionMask{0,0,width_,height_,{}}}:std::optional<SelectionMask>{};if(regular||pathShape)return updateIndexedShape(spec,color);++gradientRevision_;return true;
 }catch(...){cancelGradient();throw;}
}if(g.contentRevision!=contentRevision_ || !selectionEqual(g.selection,selection_) || g.layerId!=layer().id || g.frameId!=frame().id || !(g.mask?maskPreviewValid():g.tilemap?tilemapPreviewValid():rasterToolsAvailable())){cancelGradient();return false;}if(((regular||pathShape)&&!g.tilemap)||indexedGradientAvailable())return updateIndexedShape(spec,color);if(g.sparse)return updateSparseShape(spec,color);const auto reset=g.tilemap&&g.indexedDisplay?g.shapePaintMask:g.region;if(reset){const auto& r=*reset;for(int y=r.y;y<r.y+r.height;++y)std::copy_n(previewBaseline().begin()+std::size_t(y)*width_+r.x,r.width,g.preview.begin()+std::size_t(y)*width_+r.x);}PixelRegion touched;auto write=[&](int x,int y){for(auto p:symmetryPoints({x,y},width_,height_,symmetryAxes,symmetryCenter())){if(g.selection && !selectionContains(g.selection,p.x,p.y))continue;const auto i=std::size_t(p.y)*width_+p.x;{const auto painted=((((spec.kind!=ShapeKind::Line)||spec.brush.ink==InkMode::Simple)&&!(color>>24))?color:inkBrushComposite(previewBaseline()[i],color,100,spec.kind!=ShapeKind::Line?InkMode::Simple:spec.brush.ink));g.preview[i]=normalizeCanvasPacked(painted,bool(g.mask));}touched.include(p.x,p.y);}};if(spec.kind==ShapeKind::Line){const auto spans=brushSpans(spec.brush);const int anchor=spec.brush.size/2;shapeLineCenters(spec.start,spec.end,width_,height_,spec.brush.size,[&](int x,int y){for(const auto& span:spans)for(int px=std::max(0,x-anchor+span.left);px<=std::min(width_-1,x-anchor+span.right);++px)write(px,y-anchor+span.y);},spec.brush.shape==BrushShape::Line);}else if(auto mask=shapeMask(spec,width_,height_)){for(int y=mask->y;y<mask->y+mask->height;++y)for(int x=mask->x;x<mask->x+mask->width;++x)if(selectionContains(mask,x,y))write(x,y);}g.region=touched.empty()?std::optional<SelectionMask>{}:std::optional<SelectionMask>{SelectionMask{touched.x,touched.y,touched.w,touched.h,{}}};if(g.tilemap){if(regular||pathShape)return updateIndexedShape(spec,color);publishTilemapPreview();}publishMaskPreview();++gradientRevision_;return true;}

}
