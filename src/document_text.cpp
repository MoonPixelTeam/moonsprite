#include "raster_memory.h"
#include "document.h"
#include "raster_geometry.h"
#include "layer_compositor.h"
#include "raster_color_context.h"
#include <algorithm>
#include <set>
namespace moon {
namespace {
// layer-styles.ts layerStyleAffectedRect, with wide coordinates until clipping.
struct TextDamageRect {std::int64_t left,top,right,bottom;};
TextDamageRect mergeTextDamage(TextDamageRect a,TextDamageRect b){return {std::min(a.left,b.left),std::min(a.top,b.top),std::max(a.right,b.right),std::max(a.bottom,b.bottom)};}
TextDamageRect styledTextDamage(TextDamageRect rect,const std::optional<timeline::ColorOverlayStyle>& style){
 if(!timeline::styleVisible(style))return rect;
 auto affected=rect;
 const int radius=std::max(style->stroke.enabled?style->stroke.size:0,style->innerGlow.enabled?style->innerGlow.size:0);
 if(radius)affected=mergeTextDamage(affected,{rect.left-radius,rect.top-radius,rect.right+radius,rect.bottom+radius});
 if(style->shadow.enabled){const auto& shadow=style->shadow;affected=mergeTextDamage(affected,{rect.left+shadow.offsetX-shadow.blur,rect.top+shadow.offsetY-shadow.blur,rect.right+shadow.offsetX+shadow.blur,rect.bottom+shadow.offsetY+shadow.blur});}
 return affected;
}
PixelRegion textPreviewDamage(const timeline::State& state,const timeline::Surface* before,const timeline::Surface& after,int width,int height){
 for(const auto& layer:state.layers)if(layer.kind=="adjustment")return {0,0,width,height};
 // A group gradient depends on geometry of other children as well as the edit.
 for(const auto& group:state.groups)if(timeline::styleVisible(group.layerStyles)&&group.layerStyles->gradientEnabled)return {0,0,width,height};
 PixelRegion result;
 auto include=[&](const timeline::Surface& surface){
  const TextDamageRect raw{surface.offsetX,surface.offsetY,std::int64_t(surface.offsetX)+surface.width,std::int64_t(surface.offsetY)+surface.height};
  auto affected=raw;
  // document-composite-plan.ts without affectedOwnerIds: visit every branch.
  for(const auto& layer:state.layers){
   auto branch=styledTextDamage(raw,layer.layerStyles);auto groupId=layer.groupId;std::set<std::string> visited;
   while(groupId&&visited.insert(*groupId).second){const auto group=std::find_if(state.groups.begin(),state.groups.end(),[&](const auto& g){return g.id==*groupId;});if(group==state.groups.end())break;branch=styledTextDamage(branch,group->layerStyles);groupId=group->parentGroupId;}
   affected=mergeTextDamage(affected,branch);
  }
  const auto left=std::max<std::int64_t>(0,affected.left),top=std::max<std::int64_t>(0,affected.top),right=std::min<std::int64_t>(width,affected.right),bottom=std::min<std::int64_t>(height,affected.bottom);
  if(right>left&&bottom>top){result.include(int(left),int(top));result.include(int(right-1),int(bottom-1));}
 };
 if(before)include(*before);include(after);return result;
}
}
namespace {
// Legacy denseRegion restoration uses stored x/y with the current stride;
// translation point/runs restoration intentionally retains its raw indices.
template<class Target> timeline::Surface restoredTextPreview(const timeline::Surface& current,const Target& target,bool coordinates,bool deferred){
 auto result=current;if(deferred)return result;for(const auto& [unused,delta]:target.preview){auto index=delta.index;if(coordinates&&target.previewWidth>0){const auto x=index%target.previewWidth,y=index/target.previewWidth;if(x>=std::size_t(result.width)||y>=std::size_t(result.height))continue;index=y*result.width+x;}if(index<result.pixels.size())result.pixels[index]=delta.before;}return result;
}
bool textCoordinatePreview(const SelectionTransform& t,int width,int height){return t.width!=width||t.height!=height||std::fmod(std::fmod(t.angle,360.)+360.,360.)!=0||t.shearX!=0||t.shearY!=0||bool(t.quad)||t.flipHorizontal||t.flipVertical;}
}
void Document::cancelTextFloating(){
 auto& f=*floating_;const auto resolved=timeline_.resolveSurface(f.targets.front().celId);if(!resolved.source||!resolved.surface)throw std::logic_error("Missing floating text owner");checkFloatingBudget(f,convolutionSurfaceBytes(*resolved.surface));auto restored=restoredTextPreview(*resolved.surface,f.targets.front(),textCoordinatePreview(f.transform,f.source.width,f.source.height),f.deferred);auto* live=timeline_.mutableOwnedSurface(resolved.source->id);std::copy(restored.pixels.begin(),restored.pixels.end(),live->pixels.begin());setSelectionValue(std::move(f.beforeSelection));floating_.reset();change_={0,0,width_,height_};publishChange();
}
// workspace-commands-selection-floating: text confirmation records a text
// transform and rerenders the editable source; pixel previews are rolled back.
bool Document::commitTextFloating(){
 auto& f=*floating_;const auto resolved=timeline_.resolveSurface(f.targets.front().celId);if(!resolved.source||!resolved.surface||!resolved.source->text)throw std::logic_error("Missing floating text owner");
 const auto ownerId=resolved.source->id;const auto& target=f.targets.front();const bool changed=!target.preview.empty()||!selectionEqual(f.beforeSelection,selection_);if(!changed){floating_.reset();return false;}if(!textRasterizer_)throw std::logic_error("Text rasterizer is not configured");
 checkFloatingBudget(f,convolutionSurfaceBytes(*resolved.surface)*3);auto previous=*resolved.surface;auto restoredPreview=restoredTextPreview(*resolved.surface,target,textCoordinatePreview(f.transform,f.source.width,f.source.height),f.deferred);const auto& source=target.resizedTextSource;const bool separateSource=source&&(source->width!=resolved.surface->width||source->height!=resolved.surface->height||source->offsetX!=resolved.surface->offsetX||source->offsetY!=resolved.surface->offsetY);auto before=separateSource?*source:restoredPreview;
 auto text=*resolved.source->text;TextTransform operation;operation.source={double(f.sourceX),double(f.sourceY),double(f.source.width),double(f.source.height)};operation.target={f.transform.x,f.transform.y,f.transform.width,f.transform.height};operation.angle=f.transform.angle;
 if(f.transform.shearX||f.transform.shearY){const auto radians=f.transform.angle*3.141592653589793/180.;const double c=std::cos(radians),sn=std::sin(radians);if(f.transform.shearX){operation.shear=TextShear{'x','s',f.transform.shearX};operation.target.x-=f.transform.shearX*c/2;operation.target.y-=f.transform.shearX*sn/2;}else{operation.shear=TextShear{'y','e',f.transform.shearY};operation.target.x+=f.transform.shearY*sn/2;operation.target.y-=f.transform.shearY*c/2;}}
 text.transforms.push_back(operation);text=normalizeTextCelData(text);auto after=textRasterizer_(text,text.originX.value_or(f.sourceX),text.originY.value_or(f.sourceY));raster::validate(after);
 const RasterColorContext colors(palette_.entries,palette_.order(),colorMode_,pixelFormat_);after.format=colorMode_==color_mode::Mode::Indexed?timeline::RasterFormat::Indexed:timeline::RasterFormat::Rgba;for(auto& pixel:after.pixels)pixel=colors.colorValue(after.format,pixel);
 checkFloatingBudget(f,convolutionSurfaceBytes(previous)+convolutionSurfaceBytes(before)+convolutionSurfaceBytes(after));Edit edit{{},state_,nextState_};edit.beforeActive=edit.afterActive=f.layerId;edit.beforeFrame=edit.afterFrame=f.frameId;edit.pixelSelectionHistory.pixelSelectionEdit=true;edit.pixelSelectionHistory.beforePixelsSelection=f.beforeSelection;edit.pixelSelectionHistory.afterPixelsSelection=selection_;edit.contentHistory.surfaceChanges.push_back({resolved.source->id,std::move(before),std::move(after)});edit.contentHistory.textChanges.push_back({resolved.source->id,resolved.source->text,std::move(text)});
 reserveHistoryEntries();auto* live=timeline_.mutableOwnedSurface(ownerId);std::copy(restoredPreview.pixels.begin(),restoredPreview.pixels.end(),live->pixels.begin());try{applyEdit(edit,true);}catch(...){auto* rollback=timeline_.mutableOwnedSurface(ownerId);std::copy(previous.pixels.begin(),previous.pixels.end(),rollback->pixels.begin());throw;}floating_.reset();change_={0,0,width_,height_};publishChange();pushEdit(std::move(edit),U"变换选区内容");return true;
}
bool Document::canInsertTextInCurrentCel() const {
 if(active()||!activeMaskId_.empty()||hasSelectedGroups()||
    layerEffectivelyLocked(layer())||!layerEffectivelyVisible(layer()))return false;
 if(layer().kind.empty())return rasterToolsAvailable();
 if(layer().kind!="text")return false;
 const auto* slot=timeline_.findCel(layer().id,frame().id);
 if(!slot)return false;
 const auto resolved=timeline_.resolveSurface(slot->id);
 return resolved.source&&!resolved.source->text;
}
bool Document::insertTextInCurrentCel(const TextCelData& data,timeline::Surface surface){
 if(!canInsertTextInCurrentCel())return false;
 if(layer().kind.empty())return insertRasterizedText(std::move(surface));
 raster::validate(surface);
 auto after=cel();
 after.linkedCelId.reset();
 after.runtimeSharedCelId.reset();
 after.text=normalizeTextCelData(data);
 after.surface=std::move(surface);
 Edit edit{{},state_,nextState_};
 edit.beforeFrame=edit.afterFrame=frame().id;
 edit.beforeActive=edit.afterActive=layer().id;
 edit.contentHistory.beforeCels.push_back(cel());
 edit.contentHistory.afterCels.push_back(std::move(after));
 reserveHistoryEntries();
 applyCelEdit(edit,true);
 publishChange();
 pushEdit(std::move(edit),U"插入文本");
 return true;
}

bool Document::insertRasterizedText(timeline::Surface surface){
 if(active()||!rasterToolsAvailable()||!layer().kind.empty())return false;
 raster::validate(surface);
 SelectionClipboard clip;
 clip.width=surface.width;clip.height=surface.height;
 surface.pixels.swap(clip.pixels);
 if(!beginFloatingPaste(clip,surface.offsetX,surface.offsetY))return false;
 floating_->preserveSelection=true;
 const auto previousSelection=floating_->beforeSelection;
 try{
  const bool changed=commitFloatingPaste();
  if(!selectionEqual(selection_,previousSelection))previewSelection(previousSelection);
  return changed;
 }catch(...){cancelFloatingPaste();throw;}
}

bool Document::beginTextDraft(const TextCelData& raw,timeline::Surface surface,const std::string& id){if(layer().kind=="tilemap"||layer().kind=="free-tile")return false;
 if(textDraft_)cancelTextDraft();commitFloatingPaste();if(active())return false;raster::validate(surface);TextDraft draft;auto& e=draft.edit;e=Edit{{},state_,nextState_};if(id.empty())e.snapshotHistory.beforeTimeline=timeline_.state();e.beforeActive=activeLayerId_;e.beforeFrame=activeFrameId_;e.beforeTimelineSelection=timelineSelection_;e.beforeSelection=selectedFrames_;e.paletteHistory.beforePalette=palette_;e.layerHistory.beforeGroupUi=GroupUiSnapshot{selectedGroupIds_,collapsedGroupIds_,selectedGroupId_};
 if(id.empty()){
  if(timeline_.state().layers.size()>=256)return false;DocumentLayer l;l.id="text-native-"+std::to_string(identity_)+"-"+std::to_string(++nextLayerId_);l.kind="text";l.name=U"文字";l.groupId=layer().groupId;auto& state=timeline_.state_;const auto at=timeline_.layerIndex(activeLayerId_);state.layers.insert(state.layers.begin()+at,l);for(const auto& frame:state.frames){DocumentCel c;c.id=l.id+"-"+frame.id;c.layerId=l.id;c.frameId=frame.id;c.surface=timeline::Surface{1,1,0,0,{},{},{0}};state.cels.push_back(std::move(c));}timeline_.buildIndex();activeLayerId_=l.id;draft.owner=timeline_.findCel(l.id,activeFrameId_)->id;draft.created=true;timelineSelection_.layers={l.id};timelineSelection_.cels={draft.owner};timelineSelection_.layerAnchor=l.id;selectedFrames_.clear();selectedGroupIds_.clear();selectedGroupId_.reset();
 }else{const auto* c=timeline_.findCelById(id);if(!c||timeline_.state().layers[timeline_.layerIndex(c->layerId)].kind!="text")return false;const auto& l=timeline_.state().layers[timeline_.layerIndex(c->layerId)];if(layerEffectivelyLocked(l)||!layerEffectivelyVisible(l))return false;const auto r=timeline_.resolveSurface(id);if(!r.source)return false;draft.owner=r.source->id;draft.originalSurface=*r.surface;draft.originalText=r.source->text;e.snapshotHistory.beforeTimeline.reset();activeLayerId_=c->layerId;activeFrameId_=c->frameId;}
 textDraft_=std::move(draft);try{return previewTextDraft(raw,std::move(surface));}catch(...){cancelTextDraft();throw;}
}
bool Document::previewTextDraft(const TextCelData& raw,timeline::Surface surface){
 if(!textDraft_)return false;raster::validate(surface);std::uint64_t bytes=surface.pixels.size()*4;for(const auto& c:timeline_.state().cels)if(c.surface)bytes+=c.surface->pixels.size()*4;if(textDraft_->edit.snapshotHistory.beforeTimeline)for(const auto& c:textDraft_->edit.snapshotHistory.beforeTimeline->cels)if(c.surface)bytes+=c.surface->pixels.size()*4;if(textDraft_->originalSurface)bytes+=textDraft_->originalSurface->pixels.size()*4;if(bytes>raster_memory::byteLimit())throw std::length_error("Text preview exceeds document pixel budget");auto data=normalizeTextCelData(raw);auto& owner=timeline_.state_.cels[timeline_.cels_.at(textDraft_->owner)];const auto damage=textPreviewDamage(timeline_.state(),owner.surface?&*owner.surface:nullptr,surface,width_,height_);owner.text=std::move(data);owner.surface=std::move(surface);if(textDraft_->created){auto units=owner.text->text;auto endLine=units.find(u'\n');if(endLine!=std::u16string::npos)units.resize(endLine);while(!units.empty()&&javascriptWhitespace(units.front()))units.erase(units.begin());while(!units.empty()&&javascriptWhitespace(units.back()))units.pop_back();if(units.size()>32)units.resize(32);auto name=textUtf32(units);const auto end=name.find(U'\n');if(end!=std::u32string::npos)name.resize(end);while(!name.empty()&&javascriptWhitespace(name.front()))name.erase(name.begin());while(!name.empty()&&javascriptWhitespace(name.back()))name.pop_back();if(name.size()>32)name.resize(32);timeline_.state_.layers[timeline_.layerIndex(owner.layerId)].name=name.empty()?U"文字":name;}timeline_.buildIndex();change_=damage.empty()?PixelRegion{0,0,width_,height_}:damage;publishChange();return true;
}
void Document::cancelTextDraft(){if(!textDraft_)return;auto draft=std::move(*textDraft_);auto e=std::move(draft.edit);textDraft_.reset();if(e.snapshotHistory.beforeTimeline)timeline_=timeline::Timeline(std::move(*e.snapshotHistory.beforeTimeline));else{auto& owner=timeline_.state_.cels[timeline_.cels_.at(draft.owner)];owner.surface=std::move(draft.originalSurface);owner.text=std::move(draft.originalText);timeline_.buildIndex();}activeLayerId_=e.beforeActive;activeFrameId_=e.beforeFrame;timelineSelection_=*e.beforeTimelineSelection;selectedFrames_=*e.beforeSelection;palette_=*e.paletteHistory.beforePalette;applyGroupUi(e,false);change_={0,0,width_,height_};publishChange();}
bool Document::commitTextDraft(){if(!textDraft_)return false;auto draft=std::move(*textDraft_);textDraft_.reset();auto& e=draft.edit;if(draft.created)e.snapshotHistory.afterTimeline=timeline_.state();else{const auto* owner=timeline_.findCelById(draft.owner);e.contentHistory.surfaceChanges.push_back({draft.owner,std::move(*draft.originalSurface),*owner->surface});e.contentHistory.textChanges.push_back({draft.owner,std::move(draft.originalText),owner->text});}e.afterActive=activeLayerId_;e.afterFrame=activeFrameId_;e.afterTimelineSelection=timelineSelection_;e.afterSelection=selectedFrames_;e.paletteHistory.afterPalette=palette_;e.layerHistory.afterGroupUi=GroupUiSnapshot{selectedGroupIds_,collapsedGroupIds_,selectedGroupId_};pushEdit(std::move(e),draft.created?U"创建文字":U"编辑文字");return true;}
}
namespace moon {
bool Document::canRasterizeLayer(const std::string& id)const{
 if(!timeline_.hasLayer(id))return false;const auto& l=timeline_.state().layers[timeline_.layerIndex(id)];if(l.clippingMask)return !layerEffectivelyLocked(l);if(!l.kind.empty()&&l.kind!="text"&&l.kind!="free-tile")return false;
 const auto& s=l.layerStyles;const bool configured=s&&(s->gradientMapEnabled||s->overlayEnabled||s->gradientEnabled||s->stroke.enabled||s->shadow.enabled||s->innerGlow.enabled);
 return l.clippingMask||l.kind=="free-tile"||l.kind=="text"||l.background||!l.linkedContentId.empty()||configured;
}
bool Document::rasterizeLayer(const std::string& id){
 if(!canRasterizeLayer(id))return false;
 // Legacy retires a pending text creation/edit before conversion. Later cancel is a no-op.
 if(textDraft_){const auto* owner=timeline_.findCelById(textDraft_->owner);if(!owner||owner->layerId!=id)return false;commitTextDraft();}
 if(timeline_.state().layers[timeline_.layerIndex(id)].clippingMask){selectTimelineLayer(id);return convertClippingMaskToLayer();}
 commitFloatingPaste();cancelStroke();cancelLayerOpacity();if(active())return false;
 if(timeline_.state().layers[timeline_.layerIndex(id)].kind=="free-tile"){
  const std::size_t limit=raster_memory::byteLimit();std::size_t used=0;auto charge=[&](std::size_t n){if(n>(limit-used)/sizeof(Pixel))throw std::length_error("Free tile rasterization exceeds document pixel budget");used+=n*sizeof(Pixel);};for(const auto& c:timeline_.state().cels)if(c.surface)charge(c.surface->pixels.size()*3);for(const auto& m:timeline_.state().masks)charge(m.mask.surface.pixels.size()*3);for(const auto& set:timeline_.state().tilesets)charge(set.pixels.size()*3);
  auto next=timeline_.state();auto& owner=next.layers[timeline_.layerIndex(id)];const auto sources=*owner.freeTiles;owner.kind.clear();owner.freeTiles.reset();owner.autoLinkAnimationCels=false;
  for(auto& c:next.cels)if(c.layerId==id)c.freeTiles.reset();
  std::set<std::string> candidates;for(const auto& s:sources.sources)candidates.insert(s.tilesetId);if(!sources.legacyTilesetId.empty())candidates.insert(sources.legacyTilesetId);
  for(const auto& l:next.layers){candidates.erase(l.tilemapTilesetId);if(l.freeTiles){candidates.erase(l.freeTiles->legacyTilesetId);for(const auto& s:l.freeTiles->sources)candidates.erase(s.tilesetId);}}
  for(const auto& c:next.cels)if(c.tilemap)for(const auto& cell:c.tilemap->cells)if(cell)candidates.erase(cell->tilesetId);
  next.tilesets.erase(std::remove_if(next.tilesets.begin(),next.tilesets.end(),[&](const auto& s){return candidates.count(s.id);}),next.tilesets.end());
  Document staged(width_,height_);staged.timeline_=timeline::Timeline(std::move(next));staged.activeLayerId_=id;staged.activeFrameId_=activeFrameId_;staged.palette_=palette_;staged.colorMode_=colorMode_;staged.pixelFormat_=pixelFormat_;
  if(staged.canRasterizeLayer(id))staged.rasterizeLayer(id);
  Edit e{{},state_,nextState_};e.snapshotHistory.beforeTimeline=timeline_.state();e.snapshotHistory.afterTimeline=std::move(staged.timeline_.state_);e.beforeActive=e.afterActive=activeLayerId_;e.beforeFrame=e.afterFrame=activeFrameId_;e.beforeTimelineSelection=e.afterTimelineSelection=timelineSelection_;e.beforeSelection=e.afterSelection=selectedFrames_;e.layerHistory.beforeGroupUi=e.layerHistory.afterGroupUi=GroupUiSnapshot{selectedGroupIds_,collapsedGroupIds_,selectedGroupId_};e.tileHistory.beforeTileSelection=tileSelection_;auto selected=tileSelection_;if(candidates.count(selected.tilesetId))selected={};e.tileHistory.afterTileSelection=selected;
  const auto afterMaskId=std::any_of(e.snapshotHistory.afterTimeline->masks.begin(),e.snapshotHistory.afterTimeline->masks.end(),[&](const auto& m){return m.mask.id==activeMaskId_;})?activeMaskId_:std::string{};
  e.maskHistory.maskContext=std::make_shared<MaskHistory::MaskContextHistory>(MaskHistory::MaskContextHistory{activeMaskId_,afterMaskId,maskIsolated_,!afterMaskId.empty()&&maskIsolated_});
  reserveHistoryEntries();applyEdit(e,true);publishChange();pushEdit(std::move(e),U"转换为普通图层");return true;
 }
 Edit e{{},state_,nextState_};captureGroupEdit(e,false);captureGroupEdit(e,true);
 const auto original=timeline_.state().layers[timeline_.layerIndex(id)];
 const bool bake=timeline::styleVisible(original.layerStyles);
 if(bake){
  const RasterColorContext colors(palette_.entries,palette_.order(),colorMode_,pixelFormat_);
  std::size_t used=0;const std::size_t limit=raster_memory::pixelLimit();auto charge=[&](std::size_t n){if(n>limit-used)throw std::length_error("Rasterized layer exceeds pixel memory budget");used+=n;};for(const auto& c:timeline_.state().cels)if(c.surface)charge(c.surface->pixels.size());for(const auto& m:timeline_.state().masks)charge(m.mask.surface.pixels.size());
  for(const auto& frame:timeline_.state().frames){const auto* slot=timeline_.findCel(id,frame.id);if(!slot)continue;const auto resolved=timeline_.resolveSurface(slot->id);if(resolved.issue!=timeline::LinkIssue::None||!resolved.surface)throw std::invalid_argument("Cannot rasterize invalid cel link");const auto& source=*resolved.surface;
   int left=source.width,top=source.height,right=0,bottom=0;for(int y=0;y<source.height;++y)for(int x=0;x<source.width;++x)if(colors.visible(source.format,source.pixels[std::size_t(y)*source.width+x])){left=std::min(left,x);top=std::min(top,y);right=std::max(right,x+1);bottom=std::max(bottom,y+1);}
   auto bounds=layerStyleOutputBounds(right>left?CompositeRegion{source.offsetX+left,source.offsetY+top,right-left,bottom-top}:CompositeRegion{source.offsetX,source.offsetY,1,1},original.layerStyles);
   const auto count=std::uint64_t(bounds.width)*bounds.height;if(count>limit)throw std::length_error("Rasterized layer bounds exceed pixel memory budget");charge(std::size_t(count));
   timeline::State isolated;isolated.canvasWidth=width_;isolated.canvasHeight=height_;auto metadata=original;metadata.visible=true;metadata.opacity=1;metadata.blendMode="normal";metadata.groupId.reset();metadata.clippingMask=false;metadata.linkedContentId.clear();isolated.layers={metadata};isolated.frames={frame};auto cel=*slot;cel.surface=source;cel.linkedCelId.reset();cel.runtimeSharedCelId.reset();cel.opacity=1;isolated.cels={cel};
   if(const auto* mask=timeline::resolvedMask(timeline_.state(),id,frame.id)){timeline::MaskSlot m;m.ownerId=id;m.frameId=frame.id;m.mask=*mask;m.mask.linkedMaskId.clear();isolated.masks.push_back(std::move(m));}
   timeline::Timeline preview(std::move(isolated));timeline::Surface out;out.width=bounds.width;out.height=bounds.height;out.offsetX=bounds.x;out.offsetY=bounds.y;out.pixels=compositeNormalRegion(preview,frame.id,bounds,{},nullptr,0,0,0,false,{},{},nullptr,nullptr,&colors);out.format=source.format;for(auto& pixel:out.pixels)pixel=colors.colorValue(out.format,pixel);auto after=*slot;after.surface=std::move(out);after.linkedCelId.reset();after.runtimeSharedCelId.reset();after.text.reset();e.contentHistory.beforeCels.push_back(*slot);e.contentHistory.afterCels.push_back(std::move(after));
  }
  auto& masks=e.layerHistory.afterLayerStructure->masks;masks.erase(std::remove_if(masks.begin(),masks.end(),[&](const auto& m){return !m.group&&m.ownerId==id;}),masks.end());
  if(std::any_of(e.layerHistory.beforeLayerStructure->masks.begin(),e.layerHistory.beforeLayerStructure->masks.end(),[&](const auto& m){return !m.group&&m.ownerId==id&&m.mask.id==activeMaskId_;}))e.maskHistory.maskContext=std::make_shared<MaskHistory::MaskContextHistory>(MaskHistory::MaskContextHistory{activeMaskId_,{},maskIsolated_,false});
 }else appendDetachLinkedLayer(e,id);
 for(auto& layer:e.layerHistory.afterLayerStructure->layers)if(layer.id==id){layer.kind.clear();layer.background.reset();layer.layerStyles.reset();layer.linkedContentId.clear();}
 for(const auto& cel:timeline_.state().cels)if(!bake&&cel.layerId==id&&cel.text)e.contentHistory.textChanges.push_back({cel.id,cel.text,{}});
 return commitGroupEdit(std::move(e),U"转换为普通图层");
}
}
