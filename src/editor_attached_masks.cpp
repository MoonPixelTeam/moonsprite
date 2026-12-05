#include "editor.h"
#include "ui/system.h"
#include "project_import.h"
#include "project_file.h"
#include "ui_frame_capture.h"
#include "raster_geometry.h"
namespace moon::editor {
std::string Editor::selectedMaskPropertyOwner()const{
 if(!currentView().maskSlots.empty()||!currentDocument().timelineSelection().maskRows.empty()||!currentDocument().activeMaskId().empty())return {};
 auto groups=currentDocument().selectedGroupIds();if(groups.empty()&&currentDocument().selectedGroupId())groups.push_back(*currentDocument().selectedGroupId());
 auto layers=currentDocument().selectedGroupId()&&groups.size()==1?std::vector<std::string>{}:currentDocument().timelineSelection().layers;
 if(groups.size()+layers.size()!=1)return {};
 return groups.empty()?layers.front():groups.front();
}
const timeline::MaskSlot* Editor::selectedOwnerMask()const{
 const auto owner=selectedMaskPropertyOwner();
 return owner.empty()?nullptr:timeline::directMask(currentDocument().timeline().state(),owner,currentDocument().frame().id);
}
bool Editor::attachedMaskRow(const std::string& id)const{for(const auto& m:currentDocument().timeline().state().masks)if(TimelineRows::maskRowId(m.ownerId)==id)return true;return false;}
bool Editor::selectMaskPanelRow(int row,int mode){
 if(timelineHidden_)return false;
 TimelineRows rows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),true);const auto* target=rows.at(row);if(!target)return false;
 const bool mask=rows.mask(row);auto previous=currentDocument().timelineSelection();
 if(!mask&&(mode==0||previous.maskRows.empty()))return false;
 const auto owner=rows.owner(row);auto masks=mode?previous.maskRows:std::vector<std::string>{};
 auto layers=mode?previous.layers:std::vector<std::string>{};auto groups=mode?currentDocument().selectedGroupIds():std::vector<std::string>{};
 if(mode==2){
  // Selection and display both follow animationLayerPanelSelectionRows:
  // mask before owner, at the same depth.
  std::vector<std::string> order;TimelineRows owners(currentDocument().timeline(),currentDocument().collapsedGroupIds(),false);
  for(int r=0;r<owners.size();++r){const auto id=owners.owner(r);if(rows.index(TimelineRows::maskRowId(id))>=0)order.push_back(TimelineRows::maskRowId(id));order.push_back(id);}
  const auto anchor=masks.empty()?previous.layerAnchor:TimelineRows::maskRowId(masks.back());
  const auto start=std::find(order.begin(),order.end(),anchor),end=std::find(order.begin(),order.end(),target->id);
  masks.clear();layers.clear();groups.clear();
  auto add=[&](const std::string& id){const int r=rows.index(id);if(rows.mask(r))masks.push_back(rows.owner(r));else if(currentDocument().findGroup(id))groups.push_back(id);else layers.push_back(id);};
  if(start==order.end()||end==order.end())add(target->id);else for(auto it=std::min(start,end);it<=std::max(start,end);++it)add(*it);
  if(!mask){
   auto descendant=[&](const std::string& id,const std::string& group){if(group.empty()||!currentDocument().findGroup(group))return false;std::optional<std::string> parent;if(const auto* g=currentDocument().findGroup(id))parent=g->parentGroupId;else if(currentDocument().timeline().hasLayer(id))parent=currentDocument().timeline().state().layers[currentDocument().timeline().layerIndex(id)].groupId;std::set<std::string> seen;while(parent&&seen.insert(*parent).second){if(*parent==group)return true;const auto* g=currentDocument().findGroup(*parent);parent=g?g->parentGroupId:std::nullopt;}return false;};
   const auto anchorOwner=previous.layerAnchor;const auto subtree=descendant(owner,anchorOwner)?anchorOwner:descendant(anchorOwner,owner)?owner:std::string{};
   if(!subtree.empty()){layers.clear();groups.clear();for(int r=0;r<owners.size();++r){const auto id=owners.owner(r);if(id==subtree||descendant(id,subtree)){if(currentDocument().findGroup(id))groups.push_back(id);else layers.push_back(id);}}}
  }
 }else{
  auto toggle=[&](auto& ids,const std::string& id){auto it=std::find(ids.begin(),ids.end(),id);if(mode==1&&it!=ids.end())ids.erase(it);else if(it==ids.end())ids.push_back(id);};
  if(mask)toggle(masks,owner);else if(target->kind==LayerPanelKind::Group)toggle(groups,target->id);else toggle(layers,target->id);
 }
 currentDocument().commitFloatingPaste();currentDocument().exitAttachedMask();
 if(currentDocument().timeline().hasLayer(owner))currentDocument().selectLayer(owner);
 currentDocument().clearTimelineSelection();currentDocument().clearFrameSelection();
 currentDocument().restoreTimelineRowSelection(std::move(layers),std::move(groups),owner);
 auto selection=currentDocument().timelineSelection();selection.maskRows=std::move(masks);currentDocument().restoreTimelineSelection(std::move(selection),{});
 // Keep whole-row selection for timeline commands, while making its current
 // mask the paint target. User correction: no extra cel click to start painting.
 if(mask&&std::find(currentDocument().timelineSelection().maskRows.begin(),currentDocument().timelineSelection().maskRows.end(),owner)!=currentDocument().timelineSelection().maskRows.end())
   currentDocument().selectAttachedMask(owner,currentDocument().frame().id,false);

 currentView().maskSlots.clear();currentView().maskAnchor.reset();currentView().virtualSlots.clear();currentView().virtualAnchor.reset();currentView().frameSelection=false;
 timelineSelectionIdentity_=currentDocument().identity();currentView().guides=true;paletteFocused_=false;refresh();return true;
}
std::string Editor::attachedMaskOwner(const std::string& id)const{return attachedMaskRow(id)?id.substr(10):std::string{};}
bool Editor::selectMaskTimelineRow(int row,int column,int mode,const std::vector<std::pair<std::string,std::string>>* replacement){
 if(timelineHidden_||currentDocument().timeline().state().masks.empty())return false;
 TimelineRows rows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_);const auto& frames=currentDocument().timeline().state().frames;
 if(!rows.mask(row)||column<0||column>=int(frames.size()))return false;
 const auto owner=rows.owner(row),frame=frames[column].id;return selectMaskSlot(owner,frame,mode,replacement);
}
bool Editor::maskLayerControlsAvailable(const std::string& owner,const std::string& frame)const{
 if(!currentDocument().timeline().hasLayer(owner)||!currentDocument().timeline().findCel(owner,frame))return false;const auto* mask=timeline::resolvedMask(currentDocument().timeline().state(),owner,frame);if(!mask)return false;
 const auto& masks=currentDocument().timeline().state().masks;return std::any_of(masks.begin(),masks.end(),[&](const auto& slot){return slot.mask.id==mask->id&&!slot.group;});
}
void Editor::toggleMaskIsolation(const std::string& owner,const std::string& frame,bool additive){
 const auto* mask=timeline::resolvedMask(currentDocument().timeline().state(),owner,frame);if(!mask)return;
 if(!additive&&currentDocument().maskIsolated()&&currentDocument().activeMaskId()==mask->id){selectMaskSlot(owner,frame);return;}
 auto keys=additive?currentView().maskSlots:std::vector<Document::MaskSlotKey>{};const auto key=std::make_pair(owner,frame);if(std::find(keys.begin(),keys.end(),key)==keys.end())keys.push_back(key);
 selectMaskSlot(owner,frame,0,&keys,true);
}
bool Editor::selectMaskSlot(const std::string& owner,const std::string& frame,int mode,const std::vector<Document::MaskSlotKey>* replacement,bool isolated){
 if(!currentDocument().timeline().hasFrame(frame)||(!currentDocument().timeline().hasLayer(owner)&&!currentDocument().findGroup(owner)))return false;
 const auto& frames=currentDocument().timeline().state().frames;const int column=int(currentDocument().timeline().frameIndex(frame));const auto key=std::make_pair(owner,frame);
 if(replacement)currentView().maskSlots=*replacement;
 else if(mode==1){auto it=std::find(currentView().maskSlots.begin(),currentView().maskSlots.end(),key);if(it==currentView().maskSlots.end())currentView().maskSlots.push_back(key);else currentView().maskSlots.erase(it);}
 else if(mode==2){
  const auto anchor=currentView().maskAnchor.value_or(currentView().maskSlots.empty()?key:currentView().maskSlots.back());
  // Legacy ranges use the full owner tree, including collapsed descendants.
  TimelineRows all(currentDocument().timeline(),{},true);const int first=all.index(TimelineRows::maskRowId(anchor.first)),last=all.index(TimelineRows::maskRowId(owner));const int anchorColumn=all.frameIndex(anchor.second);
  if(first>=0&&last>=0&&anchorColumn>=0){
   auto& slots=currentView().maskSlots;
   std::set<Document::MaskSlotKey> selected(slots.begin(),slots.end());
   for(int r=std::min(first,last);r<=std::max(first,last);++r){
    if(!all.mask(r))continue;
    const auto rowOwner=all.owner(r);
    for(int c=std::min(anchorColumn,column);c<=std::max(anchorColumn,column);++c){
     const auto [slot,inserted]=selected.emplace(rowOwner,frames[c].id);
     if(inserted)slots.push_back(*slot);
    }
   }
  }
  else currentView().maskSlots={key};
 }else currentView().maskSlots={key};
 currentView().maskAnchor=key;currentDocument().exitAttachedMask();currentDocument().clearTimelineSelection();currentDocument().selectFrame(frame);
 if(isolated&&currentDocument().findGroup(owner)){TimelineRows all(currentDocument().timeline(),{},false);if(const auto* row=all.at(all.index(owner)))currentDocument().selectTimelineRow(*row);}
 if(std::find(currentView().maskSlots.begin(),currentView().maskSlots.end(),key)!=currentView().maskSlots.end())currentDocument().selectAttachedMask(owner,frame,isolated);
 currentView().virtualSlots.clear();currentView().virtualAnchor.reset();currentView().frameSelection=false;currentView().guides=true;paletteFocused_=false;refresh();return true;
}
void Editor::reportMaskTransfer(Document::MaskTransferResult result){
 using R=Document::MaskTransferResult;
 if(result==R::LinkedSelection)status_=U"来源单元格与目标单元格必须使用相同的图层类型。";
 else if(result==R::EmptyCel)status_=U"图层单元格没有可见内容，无法创建或粘贴图层蒙版。";
 else if(result==R::Locked)status_=U"图层或图层组已锁定，无法修改结构。";
 else if(result==R::Done)status_.clear();
}
void Editor::copyMaskTimeline(bool cut){
 try{if(currentDocument().copyAttachedMasks(currentView().maskSlots,GetClipboardSequenceNumber())){layerClipboardSnapshot_.reset();celClipboardSnapshot_={};frameClipboardSnapshot_={};pixelClipboard_.clear();if(cut)deleteTimelineItems();}refresh();}catch(const std::exception& e){showSaveError(e);}
}
void Editor::pasteMaskTimeline(const std::string& owner,const std::string& frame){auto selectionHistory=currentDocument().trackAnimationSelectionHistory(true);
 try{reportMaskTransfer(currentDocument().pasteAttachedMasks(currentView().maskSlots,{owner,frame}));refresh();}catch(const std::exception& e){showSaveError(e);}
}
std::vector<Document::MaskSlotKey> Editor::maskTimelineVisualSlots()const{
 const auto& d=timelineGesture_;if(d.kind==4&&d.canMove&&d.moved&&!d.maskPlacements.empty()){std::vector<Document::MaskSlotKey> keys;for(const auto& p:d.maskPlacements)keys.push_back(p.target);return keys;}return currentView().maskSlots;
}
void Editor::buildAttachedMaskMenu(PixelMenu& menu,const std::string& owner,const std::string& frame){const auto* slot=timeline::directMask(currentDocument().timeline().state(),owner,frame);const auto* resolved=timeline::resolvedMask(currentDocument().timeline().state(),owner,frame);const bool group=currentDocument().findGroup(owner)!=nullptr;const auto* cel=currentDocument().timeline().findCel(owner,frame);const bool hasContent=group||(cel&&currentDocument().timeline().hasVisiblePixels(cel->id));auto add=[&](const char32_t* text,const char* icon,std::function<void()> action,bool enabled=true){auto item=new PixelMenuItem(font_,skin_,text);item->iconSkin=&toolIcons_;item->icon=icon;item->setEnabled(enabled);item->Click.connect([this,action]{action();refresh();});menu.addChild(item);};
 add(U"复制蒙版单元格","copy",[this]{copyMaskTimeline();},resolved!=nullptr);
 add(U"粘贴蒙版单元格","paste",[this,owner,frame]{pasteMaskTimeline(owner,frame);},currentDocument().hasMaskClipboard()&&hasContent);
 add(U"编辑蒙版","layerMask",[this,owner,frame]{selectMaskSlot(owner,frame,0,nullptr,true);},slot);if(slot){const auto m=*timeline::resolvedMask(currentDocument().timeline().state(),owner,frame);add(m.visible?U"隐藏蒙版":U"显示蒙版",m.visible?"eye":"eyeOff",[this,owner,frame,m]{currentDocument().setAttachedMaskFlags(owner,frame,!m.visible,m.locked,m.moveWithOwner,m.autoLinkAnimationCels);});add(m.locked?U"解锁蒙版":U"锁定蒙版",m.locked?"lock":"unlock",[this,owner,frame,m]{currentDocument().setAttachedMaskFlags(owner,frame,m.visible,!m.locked,m.moveWithOwner,m.autoLinkAnimationCels,&currentView().maskSlots);},maskLayerControlsAvailable(owner,frame));const auto* bound=timeline::resolvedMask(currentDocument().timeline().state(),owner,frame);add(bound&&bound->moveWithOwner?U"停用绑定移动":U"开启绑定移动","linkedLayer",[this,owner,frame]{if(const auto* mask=timeline::resolvedMask(currentDocument().timeline().state(),owner,frame))currentDocument().setMaskMoveWithOwner(owner,frame,!mask->moveWithOwner);});add(U"删除蒙版","delete",[this,owner,frame,group]{if(group){if(currentDocument().deleteAttachedMask(owner,frame))currentView().maskSlots.clear();else status_=U"所属图层或图层组已锁定，无法删除蒙版";}else deleteTimelineItems();});}else add(U"新建蒙版","layerMask",[this,owner,frame]{currentDocument().createAttachedMask(owner,frame,currentDocument().findGroup(owner)!=nullptr);},hasContent);auto keys=currentView().maskSlots;if(std::find(keys.begin(),keys.end(),std::make_pair(owner,frame))==keys.end())keys={{owner,frame}};
 std::map<std::string,std::set<std::string>> owners;for(const auto& key:keys)owners[key.first].insert(key.second);bool canLink=false;for(const auto& item:owners)if(item.second.size()>1){for(const auto& f:currentDocument().timeline().state().frames)if(item.second.count(f.id)&&timeline::resolvedMask(currentDocument().timeline().state(),item.first,f.id)){canLink=true;break;}}
 bool canUnlink=false;std::set<std::string> roots;for(const auto& key:keys)if(const auto* root=timeline::resolvedMask(currentDocument().timeline().state(),key.first,key.second))roots.insert(root->id);
 for(const auto& item:currentDocument().timeline().state().masks)if(!item.mask.linkedMaskId.empty())if(const auto* root=timeline::resolvedMask(currentDocument().timeline().state(),item.ownerId,item.frameId))canUnlink=canUnlink||roots.count(root->id);
 add(U"连接所选蒙版","animation-auto-link-on",[this,keys]{currentDocument().linkAttachedMasks(keys);},canLink);add(U"断开蒙版链接","animation-auto-link-off",[this,keys]{currentDocument().linkAttachedMasks(keys,true);},canUnlink);add(U"退出蒙版编辑","image",[this]{currentDocument().exitAttachedMask();currentView().maskSlots.clear();});}
void Editor::showAttachedMaskMenu(const std::string& owner,const std::string& frame){const auto key=std::make_pair(owner,frame);if(std::find(currentView().maskSlots.begin(),currentView().maskSlots.end(),key)==currentView().maskSlots.end())selectMaskSlot(owner,frame);PixelMenu menu(skin_);buildAttachedMaskMenu(menu,owner,frame);menu.showPopup(pointerMenuPosition(ui::get_mouse_position()),display());}
void Editor::smokeAttachedMasks(){smoke_=true;homeOpen_=false;documentOpen_=true;pending_=Pending::None;
 {replaceDocumentForSmoke(Document(2,1));currentDocument().fillSelectionOrCanvas(0xff123456);const auto owner=currentDocument().layer().id,frame=currentDocument().frame().id;
  currentDocument().setPaletteRole(0xff123456,false,true);currentDocument().setPaletteRole(0xffabcdef,true,true);refresh();
  currentDocument().createAttachedMask(owner,frame);refresh();if(currentDocument().palette().primary!=0xffffffff||currentDocument().palette().secondary!=0xff000000)throw std::runtime_error("Mask entry must use legacy white/black paint roles");
  currentDocument().setPaletteRole(0xff888888,false,true);refresh();if(currentDocument().palette().primary!=0xff888888)throw std::runtime_error("Same mask context reset paint color");
  currentDocument().exitAttachedMask();refresh();if(currentDocument().palette().primary!=0xff123456||currentDocument().palette().secondary!=0xffabcdef)throw std::runtime_error("Mask exit failed to restore artwork paint colors");
 }
 // User correction: selecting the independent row is enough to paint;
 // entering the grayscale mask view uses the same isolation action as Alt.
 for(bool group:{false,true}){
  replaceDocumentForSmoke(Document(8,8));currentDocument().fillSelectionOrCanvas(0xff123456);const auto layer=currentDocument().layer().id,frame=currentDocument().frame().id;
  if(group)currentDocument().createLayerGroup();const auto owner=group?*currentDocument().selectedGroupId():layer;
  currentDocument().createAttachedMask(owner,frame,group);currentDocument().exitAttachedMask();
  currentTools()=workspace::ToolSessionState{};timelineHidden_=false;currentView().layers=currentView().frames=0;setBounds({0,0,1280,960});fitCanvas();refresh();
  TimelineRows rows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),true);const int row=rows.index(TimelineRows::maskRowId(owner));
  ui::MouseMessage press(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,layerRows_[row]->bounds().center());layerRows_[row]->onProcessMessage(&press);
  if(currentDocument().activeMaskId().empty()||currentDocument().timelineSelection().maskRows!=std::vector<std::string>{owner}||!currentView().maskSlots.empty())throw std::runtime_error("Mask row failed to become paint target without cell selection");
  currentDocument().setPaletteRole(0xff000000,false,true);refresh();const auto original=currentDocument().pixels();const auto h=currentDocument().historyPosition();
  const gfx::Point point(int(currentView().canvas.x+2.5*canvasScale()),int(currentView().canvas.y+2.5*canvasScale()));
  ui::MouseMessage down(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,point);onProcessMessage(&down);
  ui::MouseMessage up(ui::kMouseUpMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,point);onProcessMessage(&up);
  const auto* mask=timeline::resolvedMask(currentDocument().timeline().state(),owner,frame);
  if(currentDocument().historyPosition()!=h+1||currentDocument().pixels()!=original||timeline::maskCoverage(raster::readWorld(mask->surface,2,2))!=0)throw std::runtime_error("Actual canvas brush after mask row selection did not affect mask only");
  currentDocument().undo();refresh();currentDocument().redo();refresh();
  openLayerContentIcon(row,"layerMask");if(!currentDocument().maskIsolated())throw std::runtime_error("Mask icon did not enter grayscale view");
  CanvasRenderer renderer;renderer.sync(currentDocument());const auto grayscale=renderer.contrastSource();if(!grayscale||gfx::getr(grayscale->getPixel(0,0))!=255||gfx::getr(grayscale->getPixel(2,2))!=0)throw std::runtime_error("Mask isolation did not render grayscale mask pixels");
  openLayerContentIcon(row,"layerMask");if(currentDocument().maskIsolated()||currentDocument().activeMaskId().empty())throw std::runtime_error("Mask icon did not return to composited mask painting");
  currentDocument().exitAttachedMask();refresh();
 }
 // Legacy paste selectInsertedItems clears mask cells/anchor instead of the
 // frame-header click behavior that promotes those cells into mask rows.
 for(bool group:{false,true})for(bool isolated:{false,true})for(bool header:{false,true}){
  currentView().maskSlots.clear();currentView().maskAnchor.reset();replaceDocumentForSmoke(Document(2,1));currentDocument().fillSelectionOrCanvas(0xff123456);
  if(group&&!currentDocument().createLayerGroup())throw std::runtime_error("Frame paste mask UI group fixture");
  const auto owner=group?*currentDocument().selectedGroupId():currentDocument().layer().id;const auto first=currentDocument().frame().id;
  if(!currentDocument().createAttachedMask(owner,first,group))throw std::runtime_error("Frame paste mask UI fixture");
  currentDocument().exitAttachedMask();currentDocument().selectFrameHeader(first);copyTimelineFrames();
  if(!selectMaskSlot(owner,first,0,nullptr,isolated)||currentView().maskSlots.empty()||!currentView().maskAnchor)throw std::runtime_error("Frame paste mask UI selection fixture");
  if(header)currentDocument().selectFrameHeader(first);else currentDocument().selectTimelineCel(currentDocument().cel().id);
  const auto h=currentDocument().historyPosition();pasteTimelineFrames();
  auto verify=[&]{if(!currentView().maskSlots.empty()||currentView().maskAnchor||!currentDocument().timelineSelection().maskRows.empty()||!currentDocument().activeMaskId().empty()||currentDocument().maskIsolated())throw std::runtime_error("Frame paste retained or promoted old mask selection");};
  verify();if(currentDocument().historyPosition()!=h+1||currentDocument().timeline().state().frames.size()!=2||currentView().frameSelection!=!currentDocument().selectedFrames().empty())throw std::runtime_error("Frame paste UI history or frame selection");
  currentDocument().undo();refresh();verify();currentDocument().redo();refresh();verify();
 }
 // Empty clipboard must not clear the current mask selection or its anchor.
 currentView().maskSlots.clear();currentView().maskAnchor.reset();replaceDocumentForSmoke(Document(2,1));currentDocument().fillSelectionOrCanvas(0xff123456);currentDocument().createAttachedMask(currentDocument().layer().id,currentDocument().frame().id);selectMaskSlot(currentDocument().layer().id,currentDocument().frame().id);
 frameClipboardSnapshot_={};const auto beforeSlots=currentView().maskSlots;const auto beforeAnchor=currentView().maskAnchor;const auto beforeMask=currentDocument().activeMaskId();const auto beforeHistory=currentDocument().historyPosition();pasteTimelineFrames();
 if(currentView().maskSlots!=beforeSlots||currentView().maskAnchor!=beforeAnchor||currentDocument().activeMaskId()!=beforeMask||currentDocument().historyPosition()!=beforeHistory)throw std::runtime_error("Rejected frame paste changed mask UI context");

 for(bool group:{false,true}){
  currentView().maskSlots.clear();currentView().maskAnchor.reset();replaceDocumentForSmoke(Document(2,1));currentDocument().fillSelectionOrCanvas(0xff123456);timelineHidden_=false;currentView().frames=currentView().layers=0;currentView().frameRemainder=currentView().layerRemainder=0;
  std::string owner=currentDocument().layer().id;if(group){if(!currentDocument().createLayerGroup()||!currentDocument().selectedGroupId())throw std::runtime_error("Mask selection group setup failed");owner=*currentDocument().selectedGroupId();}
  for(int i=0;i<4;++i)currentDocument().addFrame(true);
  const auto frames=currentDocument().timeline().state().frames;if(!currentDocument().createAttachedMask(owner,frames[1].id,group))throw std::runtime_error("Mask selection fixture creation failed");currentDocument().exitAttachedMask();refresh();
  TimelineRows visual(currentDocument().timeline(),currentDocument().collapsedGroupIds(),true);const int row=visual.index(TimelineRows::maskRowId(owner));if(row<0)throw std::runtime_error("Mask selection row missing");
  const int ownerRowIndex=visual.index(owner);
  if(row+1!=ownerRowIndex||visual.at(row)->depth!=visual.at(ownerRowIndex)->depth)throw std::runtime_error("Legacy mask must precede its owner at the same depth");
  if(!layerRows_[row]->icon.empty()||layerRows_[row]->caption!=(group?U"图层组蒙版":U"图层蒙版"))throw std::runtime_error("Mask row caption contains a centered utility icon");
  bool rightIcon=false;for(auto icon:layerContentIcons_)if(icon->timelineVisible&&icon->icon=="layerMask"&&icon->bounds().y==layerRows_[row]->bounds().y){rightIcon=icon->bounds().x2()==layerRows_[row]->bounds().x2();}
  if(!rightIcon)throw std::runtime_error("Mask utility icon must occupy the rightmost name slot even on empty frames");
  const int oldDensity=timelineDensity_;
  for(int density:{0,2}){timelineDensity_=density;refresh();const int cols=timelineColumns(columnLayout(uiLogical(bounds()),2));auto marker=frameCells_[(row-currentView().layers)*cols+1];
    if(!marker->timelineMaskCell||!marker->icon.empty()||marker->timelineCel!=(density==0))throw std::runtime_error("Mask slot duplicated ordinary ball/utility icon");
    if(density==2&&(!marker->timelineImage||marker->timelineImage->width()!=timelineThumbnailSize()*uiScale))throw std::runtime_error("Mask detailed slot must use grayscale canvas thumbnail");
    auto image=os::instance()->makeRgbaSurface(bounds().w,bounds().h);image->clear();{ui::Graphics g(image);paintTimelineGrid(g);}
    writeSmokeFrame(image.get(),assets_.parent_path()/(std::string("mask-row-")+(group?"group-":"layer-")+std::to_string(density)+".bmp"));

  }
  timelineDensity_=oldDensity;refresh();

  auto point=[&](int col){const auto l=columnLayout(uiLogical(bounds()),2);const int index=(row-currentView().layers)*timelineColumns(l)+col-currentView().frames;if(index<0||index>=int(frameCells_.size())||!frameCells_[index]->timelineVisible)throw std::runtime_error("Mask selection cell outside viewport");return frameCells_[index]->bounds().center();};
  auto down=[&](int col,decltype(ui::kKeyNoneModifier) mods=ui::kKeyNoneModifier){ui::MouseMessage m(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonLeft,mods,point(col));const auto l=columnLayout(uiLogical(bounds()),2);frameCells_[(row-currentView().layers)*timelineColumns(l)+col-currentView().frames]->pointerPress(m);};
  auto move=[&](int col){ui::MouseMessage m(ui::kMouseMoveMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,point(col));onProcessMessage(&m);};
  auto up=[&](int col){ui::MouseMessage m(ui::kMouseUpMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,point(col));onProcessMessage(&m);};
  const auto history=currentDocument().historyPosition();down(0);
  if(currentView().maskSlots.size()!=1||!currentDocument().activeMaskId().empty()||currentDocument().frame().id!=frames[0].id||!hasCapture()||!layerRows_[row-currentView().layers]->active)throw std::runtime_error("Empty mask press/capture failed: group="+std::to_string(group)+" keys="+std::to_string(currentView().maskSlots.size())+" active="+currentDocument().activeMaskId()+" frame="+std::to_string(currentDocument().frame().id==frames[0].id)+" capture="+std::to_string(hasCapture())+" gesture="+std::to_string(timelineGesture_.kind));
  for(int end:{1,2,3,4,3,2}){move(end);if(currentView().maskSlots.size()!=std::size_t(end+1)||currentDocument().frame().id!=frames[end].id)throw std::runtime_error("Mask drag range did not grow/shrink with pointer");
    const int cols=timelineColumns(columnLayout(uiLogical(bounds()),2));for(int c=0;c<5;++c){const auto slot=frameCells_[(row-currentView().layers)*cols+c];if(slot->active!=(c<=end))throw std::runtime_error("Empty mask slot activity must grow/shrink with selection");}
  }
  up(2);
  auto verifySelectionOutline=[&]{
  for(const auto& outline:timelineOutlines()){
   auto material=skin_.selectionMaterialBounds(uiPhysical(outline.border).offset(outline.offset));material.offset(bounds().origin());
   auto image=os::instance()->makeRgbaSurface(std::max(bounds().x2(),material.x2()+2),std::max(bounds().y2(),material.y2()+2));image->clear();
   {ui::Graphics g(image);UiPaintScale scale(g);auto box=uiPhysical(outline.border).offset(outline.offset);box.offset(bounds().origin());skin_.drawSelectionBorder(g,box,false);}
   os::SurfaceLock lock(image.get());for(int y=std::max(0,material.y-1);y<=material.y2();++y)for(int x=std::max(0,material.x-1);x<=material.x2();++x){const gfx::Point at(x,y);const bool painted=gfx::geta(image->getPixel(x,y))!=0;if(skin_.selectionContains(material,at)!=painted)throw std::runtime_error("Mask range outline alpha/hit mismatch");if(outline.clip.contains(at)&&timelineBorderHit(at)!=painted)throw std::runtime_error("Mask range display hit mismatch");}
  }
  };verifySelectionOutline();
  if(hasCapture()||currentDocument().historyPosition()!=history||currentDocument().maskIsolated())throw std::runtime_error("Mask selection changed history or retained capture/isolation");
  down(2,ui::kKeyCtrlModifier);up(2);if(currentView().maskSlots.size()!=2||currentDocument().frame().id!=frames[2].id)throw std::runtime_error("Mask Ctrl toggle failed");
  down(4,ui::kKeyShiftModifier);up(4);if(currentView().maskSlots.size()!=5||currentDocument().frame().id!=frames[4].id)throw std::runtime_error("Mask Shift range failed");
  down(1);up(1);const auto prior=currentView().maskSlots;const auto active=currentDocument().activeMaskId();down(0);move(4);ui::KeyMessage escape(ui::kKeyDownMessage,ui::kKeyEsc,ui::kKeyNoneModifier,0,0);onProcessMessage(&escape);
  if(currentView().maskSlots!=prior||currentDocument().activeMaskId()!=active||currentDocument().frame().id!=frames[1].id||hasCapture())throw std::runtime_error("Mask drag cancellation failed");
  down(0);move(2);up(2);PixelMenu menu(skin_);buildAttachedMaskMenu(menu,owner,frames[2].id);bool linked=false;
  for(auto child:menu.children())if(auto item=dynamic_cast<PixelMenuItem*>(child);item&&item->icon=="animation-auto-link-on"){if(!item->isEnabled())throw std::runtime_error("Empty mask endpoint cannot link range");item->Click();linked=true;break;}
  if(!linked||!timeline::directMask(currentDocument().timeline().state(),owner,frames[0].id)||!timeline::directMask(currentDocument().timeline().state(),owner,frames[2].id))throw std::runtime_error("Empty mask endpoint link did not fill range");
  currentDocument().undo();refresh();if(timeline::directMask(currentDocument().timeline().state(),owner,frames[0].id)||timeline::directMask(currentDocument().timeline().state(),owner,frames[2].id))throw std::runtime_error("Mask range link undo failed");
  down(3);up(3);down(4,ui::kKeyCtrlModifier);up(4);PixelMenu empty(skin_);buildAttachedMaskMenu(empty,owner,frames[4].id);
  for(auto child:empty.children())if(auto item=dynamic_cast<PixelMenuItem*>(child);item&&item->icon=="animation-auto-link-on"&&item->isEnabled())throw std::runtime_error("All-empty mask range must not link");
  down(1);up(1);currentDocument().beginStroke({0,0},0xff0c0c0c);if(!currentDocument().commitStroke())throw std::runtime_error("Mask move pixel fixture failed");const auto root=timeline::directMask(currentDocument().timeline().state(),owner,frames[1].id)->mask;refresh();
  auto borderDown=[&]{const auto outlines=timelineOutlines();if(outlines.empty())throw std::runtime_error("Mask move outline missing");const auto& o=outlines.front();auto material=skin_.selectionMaterialBounds(uiPhysical(o.border).offset(o.offset));material.offset(bounds().origin());for(int y=material.y;y<material.y2();++y)for(int x=material.x;x<material.x2();++x)if(o.clip.contains(gfx::Point(x,y))&&skin_.selectionContains(material,{x,y})){ui::MouseMessage m(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,{x,y});onProcessMessage(&m);if(timelineGesture_.kind!=4||!timelineGesture_.canMove)throw std::runtime_error("Mask outline failed to start move");return;}throw std::runtime_error("Mask outline has no hittable material");};
  const auto moveHistory=currentDocument().historyPosition();borderDown();move(3);if(currentDocument().historyPosition()!=moveHistory||timeline::directMask(currentDocument().timeline().state(),owner,frames[1].id)->mask.id!=root.id)throw std::runtime_error("Mask move preview changed document");ui::KeyMessage cancelMove(ui::kKeyDownMessage,ui::kKeyEsc,ui::kKeyNoneModifier,0,0);onProcessMessage(&cancelMove);
  borderDown();move(2);up(2);if(currentDocument().historyPosition()!=moveHistory+1||timeline::directMask(currentDocument().timeline().state(),owner,frames[2].id)->mask.id!=root.id||timeline::directMask(currentDocument().timeline().state(),owner,frames[1].id)->mask.surface.pixels[0]!=0xffffffff)throw std::runtime_error("Mask outline move did not transfer content/white source");currentDocument().undo();refresh();if(currentView().maskSlots!=std::vector<Document::MaskSlotKey>({{owner,frames[1].id}}))throw std::runtime_error("Mask move undo selection failed");currentDocument().redo();refresh();
  if(!menuCommands_.invoke("copy")||!currentDocument().hasMaskClipboard())throw std::runtime_error("Mask cell copy menu dispatch failed");down(4);up(4);const auto pasteHistory=currentDocument().historyPosition();if(!menuCommands_.invoke("paste")||currentDocument().historyPosition()!=pasteHistory+1)throw std::runtime_error("Mask cell paste menu dispatch failed");const auto* pasted=timeline::directMask(currentDocument().timeline().state(),owner,frames[4].id);if(!pasted||pasted->mask.id==root.id||pasted->mask.surface.pixels!=root.surface.pixels)throw std::runtime_error("Mask cell paste independent content failed");
  if(!menuCommands_.invoke("cut")||timeline::directMask(currentDocument().timeline().state(),owner,frames[4].id))throw std::runtime_error("Mask cut dispatch failed");down(3);up(3);if(!menuCommands_.invoke("paste")||!timeline::directMask(currentDocument().timeline().state(),owner,frames[3].id))throw std::runtime_error("Mask cut clipboard paste failed");
  const auto shortcutHistory=currentDocument().historyPosition();
  down(3,ui::kKeyAltModifier);up(3);if(!currentDocument().maskIsolated()||currentView().maskSlots!=std::vector<Document::MaskSlotKey>({{owner,frames[3].id}})||hasCapture())throw std::runtime_error("Alt mask isolation did not select target independently of dragging");
  down(3,ui::kKeyAltModifier);up(3);if(currentDocument().maskIsolated()||currentDocument().activeMaskId().empty())throw std::runtime_error("Repeated Alt mask click must return to composite edit");
  down(2,static_cast<decltype(ui::kKeyNoneModifier)>(ui::kKeyAltModifier|ui::kKeyShiftModifier));up(2);if(!currentDocument().maskIsolated()||currentView().maskSlots.size()!=2||currentDocument().frame().id!=frames[2].id)throw std::runtime_error("Alt Shift mask selection failed");
  const auto isolatedId=currentDocument().activeMaskId();const auto isolatedKeys=currentView().maskSlots;down(4,ui::kKeyAltModifier);up(4);if(currentDocument().activeMaskId()!=isolatedId||currentView().maskSlots!=isolatedKeys||currentDocument().frame().id!=frames[2].id)throw std::runtime_error("Alt empty mask slot changed edit target");
  {ui::MouseMessage m(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyAltModifier,layerRows_[row-currentView().layers]->bounds().center());layerRows_[row-currentView().layers]->pointerPress(m);if(currentDocument().maskIsolated())throw std::runtime_error("Mask row Alt shortcut differs from cell");}
  timelineHidden_=true;refresh();{const TimelineRows compact(currentDocument().timeline(),currentDocument().collapsedGroupIds(),false);const int index=compact.index(owner)-currentView().layers;if(index<0||index>=int(hiddenMaskThumbnails_.size())||!hiddenMaskThumbnails_[index]->isVisible())throw std::runtime_error("Compact mask shortcut thumbnail missing");auto button=hiddenMaskThumbnails_[index];auto click=[&](bool alt){ui::MouseMessage m(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonLeft,alt?ui::kKeyAltModifier:ui::kKeyNoneModifier,button->bounds().center());button->onProcessMessage(&m);ui::MouseMessage up(ui::kMouseUpMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,button->bounds().center());onProcessMessage(&up);};
   click(true);if(!currentDocument().maskIsolated()||!currentView().maskSlots.empty())throw std::runtime_error("Compact mask isolation failed to preserve context and clear timeline selection");click(true);if(currentDocument().maskIsolated())throw std::runtime_error("Compact repeated Alt did not exit isolation");click(true);click(false);if(currentDocument().maskIsolated()||currentDocument().activeMaskId().empty()||!currentView().maskSlots.empty())throw std::runtime_error("Compact ordinary mask click changed legacy semantics");}
  timelineHidden_=false;refresh();if(currentDocument().historyPosition()!=shortcutHistory)throw std::runtime_error("Mask isolation changed document history");
  // An alias must display and edit its resolved root flags, never local defaults.
  if(!currentDocument().linkAttachedMasks({{owner,frames[2].id},{owner,frames[4].id}}))throw std::runtime_error("Mask shared flag fixture failed");currentDocument().selectFrame(frames[4].id);refresh();const int controlRow=TimelineRows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),true).index(TimelineRows::maskRowId(owner))-currentView().layers;
  auto press=[&](TimelineButton* button){ui::MouseMessage m(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,button->bounds().center());button->onProcessMessage(&m);ui::MouseMessage up(ui::kMouseUpMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,button->bounds().center());onProcessMessage(&up);};
  if(!layerEyes_[controlRow]->isEnabled()||layerLocks_[controlRow]->isEnabled()==group||layerAutoLinks_[controlRow]->isEnabled()==group)throw std::runtime_error("Mask control availability differs from legacy");
  const auto flagHistory=currentDocument().historyPosition();press(layerEyes_[controlRow]);if(timeline::resolvedMask(currentDocument().timeline().state(),owner,frames[4].id)->visible||!timeline::directMask(currentDocument().timeline().state(),owner,frames[4].id)->mask.visible||layerEyes_[controlRow]->icon!="eyeOff"||currentDocument().historyPosition()!=flagHistory+1)throw std::runtime_error("Linked mask visibility edited local slot instead of resolved root: root="+std::to_string(timeline::resolvedMask(currentDocument().timeline().state(),owner,frames[4].id)->visible)+" alias="+std::to_string(timeline::directMask(currentDocument().timeline().state(),owner,frames[4].id)->mask.visible)+" history="+std::to_string(currentDocument().historyPosition()-flagHistory));currentDocument().undo();refresh();
  if(!group){selectMaskSlot(owner,frames[4].id,0,nullptr,true);press(layerLocks_[controlRow]);if(!currentDocument().activeMaskId().empty()||currentDocument().maskIsolated()||!timeline::resolvedMask(currentDocument().timeline().state(),owner,frames[2].id)->locked)throw std::runtime_error("Mask lock did not exit canonical editing target");currentDocument().undo();refresh();if(!currentDocument().maskIsolated()||currentDocument().activeMaskId()!=isolatedId)throw std::runtime_error("Mask lock undo failed to restore isolated edit");currentDocument().redo();refresh();press(layerLocks_[controlRow]);press(layerAutoLinks_[controlRow]);if(!timeline::resolvedMask(currentDocument().timeline().state(),owner,frames[2].id)->autoLinkAnimationCels||timeline::directMask(currentDocument().timeline().state(),owner,frames[4].id)->mask.autoLinkAnimationCels||layerAutoLinks_[controlRow]->icon!="animation-auto-link-on")throw std::runtime_error("Mask auto-link toggle did not resolve root");}
  currentDocument().exitAttachedMask();currentDocument().selectFrame(frames[0].id);refresh();if(layerEyes_[controlRow]->isEnabled()||layerLocks_[controlRow]->isEnabled()||layerAutoLinks_[controlRow]->isEnabled())throw std::runtime_error("Empty mask frame exposed unavailable controls");
  // Actual name presses must select rows without entering an empty/filled mask.
  auto rowPress=[&](int index,ui::KeyModifiers mods=ui::kKeyNoneModifier){ui::MouseMessage m(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonLeft,mods,layerRows_[index-currentView().layers]->bounds().center());layerRows_[index-currentView().layers]->pointerPress(m);};
  TimelineRows panel(currentDocument().timeline(),currentDocument().collapsedGroupIds(),true);const int maskRow=panel.index(TimelineRows::maskRowId(owner)),ownerRow=panel.index(owner);
  const auto rowHistory=currentDocument().historyPosition(),frameCount=currentDocument().timeline().state().frames.size();rowPress(maskRow);
  if(currentDocument().timelineSelection().maskRows!=std::vector<std::string>{owner}||!currentView().maskSlots.empty()||!currentDocument().activeMaskId().empty()||currentDocument().maskIsolated()||hasCapture()||currentDocument().historyPosition()!=rowHistory||!layerRows_[maskRow-currentView().layers]->timelineSelected)throw std::runtime_error("Mask row press must select whole row and current mask paint target");
  rowPress(ownerRow,ui::kKeyCtrlModifier);if(currentDocument().timelineSelection().maskRows.size()!=1||(group?currentDocument().selectedGroupIds().size():currentDocument().timelineSelection().layers.size())!=1)throw std::runtime_error("Normal row Ctrl did not preserve mask row selection");
  rowPress(maskRow,ui::kKeyCtrlModifier);if(!currentDocument().timelineSelection().maskRows.empty()||(group?currentDocument().selectedGroupIds().size():currentDocument().timelineSelection().layers.size())!=1)throw std::runtime_error("Mask row Ctrl did not preserve normal rows");
  rowPress(maskRow,ui::kKeyShiftModifier);if(currentDocument().timelineSelection().maskRows.size()!=1||(group?currentDocument().selectedGroupIds().size():currentDocument().timelineSelection().layers.size())!=1)throw std::runtime_error("Normal-to-mask row Shift range failed");
  rowPress(maskRow);rowPress(ownerRow,ui::kKeyShiftModifier);if(currentDocument().timelineSelection().maskRows.size()!=1||(group?currentDocument().selectedGroupIds().size():currentDocument().timelineSelection().layers.size())!=1)throw std::runtime_error("Mask-to-normal row Shift range failed");verifySelectionOutline();
  rowPress(maskRow);if(group)currentDocument().setGroupLocked(owner,false);else currentDocument().setLayerLocked(false);const auto deleteHistory=currentDocument().historyPosition();if(!currentDocument().deleteAttachedMasks({}))throw std::runtime_error("Mask row delete transaction was rejected");currentView().maskSlots.clear();refresh();
  if(!currentDocument().timeline().state().masks.empty()||currentDocument().timeline().state().frames.size()!=frameCount||currentDocument().historyPosition()!=deleteHistory+1||!currentDocument().timelineSelection().maskRows.empty())throw std::runtime_error("Mask row Delete did not atomically remove all frames without deleting frames: masks="+std::to_string(currentDocument().timeline().state().masks.size())+" frames="+std::to_string(currentDocument().timeline().state().frames.size())+" history="+std::to_string(currentDocument().historyPosition()-deleteHistory)+" rows="+std::to_string(currentDocument().timelineSelection().maskRows.size()));
  currentDocument().undo();refresh();if(currentDocument().timelineSelection().maskRows!=std::vector<std::string>{owner}||currentDocument().timeline().state().masks.empty()||!currentView().maskSlots.empty())throw std::runtime_error("Mask row undo did not restore row selection");currentDocument().redo();refresh();if(!currentDocument().timeline().state().masks.empty()||!currentDocument().timelineSelection().maskRows.empty())throw std::runtime_error("Mask row redo did not clear rows");currentDocument().undo();refresh();
  down(1);up(1);if(!currentDocument().timelineSelection().maskRows.empty())throw std::runtime_error("Mask cell selection retained row selection");
  down(2,ui::kKeyAltModifier);up(2);const auto frameMask=currentDocument().activeMaskId();const auto frameHistory=currentDocument().historyPosition();
  auto header=frameHeaders_[0];ui::MouseMessage headerDown(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,header->bounds().center());header->pointerPress(headerDown);ui::MouseMessage headerUp(ui::kMouseUpMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,header->bounds().center());onProcessMessage(&headerUp);
  if(currentDocument().frame().id!=frames[0].id||currentDocument().selectedFrames()!=std::vector<std::string>{frames[0].id}||currentDocument().timelineSelection().maskRows!=std::vector<std::string>{owner}||!currentView().maskSlots.empty()||currentDocument().activeMaskId()!=frameMask||!currentDocument().maskIsolated()||currentDocument().historyPosition()!=frameHistory||hasCapture())throw std::runtime_error("Frame header did not preserve mask edit and promote cells to owner row");
  rowPress(ownerRow);ui::MouseMessage ownerUp(ui::kMouseUpMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,layerRows_[ownerRow-currentView().layers]->bounds().center());onProcessMessage(&ownerUp);if(!currentDocument().timelineSelection().maskRows.empty()||!currentDocument().activeMaskId().empty()||currentDocument().maskIsolated())throw std::runtime_error("Normal row replace retained frame mask context");
  currentDocument().previewSelection({});paletteFocused_=false;requestFocus();const auto navigationHistory=currentDocument().historyPosition();
  navigateCel(ui::kKeyUp);
  if(currentView().maskSlots!=std::vector<Document::MaskSlotKey>{{owner,frames[0].id}}||!currentDocument().activeMaskId().empty())throw std::runtime_error("Up navigation skipped empty layer/group mask row");
  navigateCel(ui::kKeyRight);if(currentView().maskSlots!=std::vector<Document::MaskSlotKey>{{owner,frames[1].id}}||currentDocument().activeMaskId().empty()||currentDocument().maskIsolated())throw std::runtime_error("Right navigation lost mask row focus");
  navigateCel(ui::kKeyLeft);if(currentView().maskSlots!=std::vector<Document::MaskSlotKey>{{owner,frames[0].id}}||!currentDocument().activeMaskId().empty())throw std::runtime_error("Left navigation did not retain empty mask target");
  navigateCel(ui::kKeyRight);navigateCel(ui::kKeyDown);if(!currentView().maskSlots.empty()||!currentDocument().activeMaskId().empty()||currentDocument().timelineSelection().cels.empty())throw std::runtime_error("Down navigation did not exit mask to editable ordinary cel");
  if(currentDocument().historyPosition()!=navigationHistory)throw std::runtime_error("Mask keyboard navigation wrote history");stopCelNavigation();





 }
 {
  replaceDocumentForSmoke(Document(2,1));currentDocument().fillSelectionOrCanvas(0xff123456);const auto owner=currentDocument().layer().id,first=currentDocument().frame().id;currentDocument().createAttachedMask(owner,first);currentDocument().exitAttachedMask();currentDocument().addFrame(false);const auto empty=currentDocument().frame().id;currentDocument().addFrame(false);currentDocument().fillSelectionOrCanvas(0xffabcdef);const auto third=currentDocument().frame().id;currentDocument().createAttachedMask(owner,third);currentDocument().exitAttachedMask();currentView().maskSlots={{owner,first},{owner,third}};refresh();
  auto findItem=[&](PixelMenu& menu,const std::string& icon){for(auto child:menu.children())if(auto item=dynamic_cast<PixelMenuItem*>(child);item&&item->icon==icon)return item;throw std::runtime_error("Mask menu action missing");};
  copyMaskTimeline();PixelMenu emptyMenu(skin_);buildAttachedMaskMenu(emptyMenu,owner,empty);
  if(findItem(emptyMenu,"copy")->isEnabled()||findItem(emptyMenu,"paste")->isEnabled()||findItem(emptyMenu,"layerMask")->isEnabled())throw std::runtime_error("Empty mask/cel context menu must disable copy, paste and create");
  const auto before=currentDocument().historyPosition();PixelMenu menu(skin_);buildAttachedMaskMenu(menu,owner,first);auto remove=findItem(menu,"delete");if(!remove->isEnabled())throw std::runtime_error("Selected mask delete disabled");remove->Click();
  if(!currentDocument().timeline().state().masks.empty()||currentDocument().historyPosition()!=before+1||!currentView().maskSlots.empty())throw std::runtime_error("Layer mask context delete must delete full selected set once");currentDocument().undo();refresh();if(currentDocument().timeline().state().masks.size()!=2||currentView().maskSlots.size()!=2)throw std::runtime_error("Mask context batch delete undo lost selection");
  if(!currentDocument().createLayerGroup())throw std::runtime_error("Group mask menu setup");const auto group=*currentDocument().selectedGroupId();currentDocument().createAttachedMask(group,first,true);currentDocument().createAttachedMask(group,third,true);currentDocument().exitAttachedMask();currentView().maskSlots={{group,first},{group,third}};refresh();
  PixelMenu groupMenu(skin_);buildAttachedMaskMenu(groupMenu,group,first);findItem(groupMenu,"delete")->Click();if(timeline::directMask(currentDocument().timeline().state(),group,first)||!timeline::directMask(currentDocument().timeline().state(),group,third))throw std::runtime_error("Group mask context delete must affect only clicked slot");currentDocument().undo();
 }
 currentView().maskSlots.clear();currentView().maskAnchor.reset();
replaceDocumentForSmoke(Document(2,1));currentDocument().fillSelectionOrCanvas(0xff123456);const auto linkOwner=currentDocument().layer().id,linkFirst=currentDocument().frame().id;currentDocument().createAttachedMask(linkOwner,linkFirst);currentDocument().exitAttachedMask();currentDocument().addFrame(true);const auto linkLast=currentDocument().frame().id;currentView().maskSlots={{linkOwner,linkLast},{linkOwner,linkFirst}};refresh();
 auto clickMaskAction=[&](const char* icon){PixelMenu menu(skin_);buildAttachedMaskMenu(menu,linkOwner,linkFirst);for(auto child:menu.children())if(auto item=dynamic_cast<PixelMenuItem*>(child);item&&item->icon==icon){if(!item->isEnabled())throw std::runtime_error("Mask link context action disabled");item->Click();return;}throw std::runtime_error("Mask link context action missing");};
 clickMaskAction("animation-auto-link-on");if(timeline::resolvedMask(currentDocument().timeline().state(),linkOwner,linkFirst)!=timeline::resolvedMask(currentDocument().timeline().state(),linkOwner,linkLast))throw std::runtime_error("Mask context link did not share earliest source");
 clickMaskAction("animation-auto-link-off");if(!timeline::directMask(currentDocument().timeline().state(),linkOwner,linkLast)->mask.linkedMaskId.empty())throw std::runtime_error("Root context unlink did not detach dependents");currentDocument().undo();refresh();if(timeline::directMask(currentDocument().timeline().state(),linkOwner,linkLast)->mask.linkedMaskId.empty()||currentView().maskSlots.size()!=2)throw std::runtime_error("Mask link selection undo mismatch");currentView().maskSlots.clear();replaceDocumentForSmoke(Document(4,4));currentDocument().fillSelectionOrCanvas(0xff112233);const auto menuOwner=currentDocument().layer().id;currentDocument().addFrame(false);currentDocument().fillSelectionOrCanvas(0xff445566);currentDocument().selectTimelineLayer(menuOwner);refresh();
 if(!menuCommands_.enabled("toggleLayerMask")||!menuCommands_.invoke("toggleLayerMask")||currentDocument().timeline().state().masks.size()!=2||currentDocument().activeMaskId().empty())throw std::runtime_error("Layer menu must create all content-frame masks");
 const auto createdMask=currentDocument().activeMaskId();currentDocument().undo();if(!currentDocument().timeline().state().masks.empty())throw std::runtime_error("Bulk mask creation must undo once");currentDocument().redo();if(currentDocument().timeline().state().masks.size()!=2||currentDocument().activeMaskId()!=createdMask)throw std::runtime_error("Bulk mask creation redo/edit target failed");
 currentView().maskSlots.clear();for(const auto& f:currentDocument().timeline().state().frames)currentView().maskSlots.push_back({menuOwner,f.id});
 const auto beforeDeleteSelection=currentView().maskSlots;currentDocument().setLayerLocked(true);const auto beforeBlockedDelete=currentDocument().historyPosition();deleteTimelineItems();
 if(currentDocument().timeline().state().masks.size()!=2||currentView().maskSlots!=beforeDeleteSelection||currentDocument().historyPosition()!=beforeBlockedDelete)throw std::runtime_error("Locked mask deletion changed data or selection");
 currentDocument().setLayerLocked(false);const auto beforeDelete=currentDocument().historyPosition();deleteTimelineItems();if(!currentDocument().timeline().state().masks.empty()||!currentView().maskSlots.empty()||currentDocument().historyPosition()!=beforeDelete+1)throw std::runtime_error("Selected mask deletion must be one transaction");
 currentDocument().undo();refresh();if(currentDocument().timeline().state().masks.size()!=2||currentView().maskSlots!=beforeDeleteSelection||currentDocument().activeMaskId()!=createdMask)throw std::runtime_error("Mask delete undo did not restore selection/edit target");
 currentDocument().redo();refresh();if(!currentDocument().timeline().state().masks.empty()||!currentView().maskSlots.empty())throw std::runtime_error("Mask delete redo did not clear selection");currentDocument().undo();refresh();
 currentDocument().exitAttachedMask();currentView().maskSlots.clear();currentDocument().selectTimelineLayer(menuOwner);refresh();if(menuCommands_.enabled("toggleLayerMask"))throw std::runtime_error("Fully masked layer creation must be disabled");
 currentDocument().createLayerGroup();const auto menuGroup=*currentDocument().selectedGroupId();refresh();
 if(!menuCommands_.enabled("toggleGroupMask")||!menuCommands_.invoke("toggleGroupMask")||!timeline::directMask(currentDocument().timeline().state(),menuGroup,currentDocument().frame().id))throw std::runtime_error("Group menu creation failed");
 currentDocument().exitAttachedMask();currentView().maskSlots.clear();refresh();if(!menuCommands_.invoke("toggleGroupMask")||timeline::directMask(currentDocument().timeline().state(),menuGroup,currentDocument().frame().id))throw std::runtime_error("Group menu deletion failed");currentDocument().undo();if(!timeline::directMask(currentDocument().timeline().state(),menuGroup,currentDocument().frame().id))throw std::runtime_error("Group mask deletion undo failed");
 currentView().maskSlots.clear();replaceDocumentForSmoke(Document(8,8));currentDocument().beginStroke({1,1},0xff0000ff);currentDocument().commitStroke();const auto owner=currentDocument().layer().id,frame=currentDocument().frame().id;currentDocument().createAttachedMask(owner,frame);currentDocument().exitAttachedMask();currentDocument().selectTimelineLayer(owner);refresh();
 if(!menuCommands_.enabled("maskMoveBinding")||!menuCommands_.invoke("maskMoveBinding")||timeline::resolvedMask(currentDocument().timeline().state(),owner,frame)->moveWithOwner)throw std::runtime_error("Layer menu mask binding route failed");
 currentDocument().undo();if(!timeline::resolvedMask(currentDocument().timeline().state(),owner,frame)->moveWithOwner)throw std::runtime_error("Layer menu mask binding undo failed");
 currentDocument().redo();menuCommands_.invoke("maskMoveBinding");
 if(!currentDocument().createLayerGroup())throw std::runtime_error("Mask binding group fixture failed");
 const auto group=*currentDocument().selectedGroupId();currentDocument().createAttachedMask(group,frame,true);currentDocument().exitAttachedMask();refresh();
 if(!menuCommands_.enabled("maskMoveBinding")||!menuCommands_.invoke("maskMoveBinding")||timeline::resolvedMask(currentDocument().timeline().state(),group,frame)->moveWithOwner)throw std::runtime_error("Group menu mask binding route failed");
 currentDocument().deleteAttachedMask(group,frame);currentDocument().selectTimelineLayer(owner);currentDocument().selectAttachedMask(owner,frame);refresh();
 if(menuCommands_.enabled("maskMoveBinding"))throw std::runtime_error("Mask surface must not be a layer property target");
 TimelineRows rows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_);const auto row=rows.index(TimelineRows::maskRowId(owner));if(row<0||!selectMaskTimelineRow(row,0))throw std::runtime_error("Attached mask timeline row target unavailable");const auto before=currentDocument().pixels();currentDocument().beginStroke({1,1},0xff000000);if(!currentDocument().commitStroke()||currentDocument().pixels()!=before)throw std::runtime_error("Mask brush wrote ordinary cel");currentDocument().undo();currentDocument().redo();if(!currentDocument().selectAttachedMask(owner,frame))throw std::runtime_error("Mask reselection failed");const auto masked=currentDocument().timeline().state().masks;currentDocument().beginStroke({1,1},0xffffffff);currentDocument().cancelStroke();if(currentDocument().timeline().state().masks[0].mask.surface.pixels!=masked[0].mask.surface.pixels)throw std::runtime_error("Mask cancel changed raster");const auto archive=project::encodeEditableProject(currentDocument());auto imported=project::prepareEditableImport(project::readProjectManifest(archive.bytes));if(imported.timeline.masks.size()!=1||imported.timeline.masks[0].mask.surface.pixels!=masked[0].mask.surface.pixels)throw std::runtime_error("Mask save round trip mismatch");useFillTool();if(!currentDocument().fillPixels({0,0},0xff000000)||currentDocument().pixels()!=before)throw std::runtime_error("Mask fill route failed");currentDocument().undo();useGradientTool();GradientSpec g;g.start={0,0};g.end={7,0};if(!currentDocument().beginGradient({0,0},{})||!currentDocument().updateGradient(g,{}))throw std::runtime_error("Mask gradient route failed");const auto originalMask=currentDocument().timeline().state().masks[0].mask.surface.pixels;currentDocument().cancelGradient();if(currentDocument().timeline().state().masks[0].mask.surface.pixels!=originalMask)throw std::runtime_error("Mask gradient cancel changed owner");useShapeTool(ShapeKind::Rectangle);ShapeSpec shape;shape.bounds={2,2,3,3};if(!currentDocument().beginShapePreview()||!currentDocument().updateShapePreview(shape,0xff000000)||!currentDocument().commitShapePreview()||currentDocument().pixels()!=before)throw std::runtime_error("Mask shape route failed");currentDocument().undo();currentDocument().redo();currentDocument().exitAttachedMask();replaceDocumentForSmoke(Document());refresh();}
void Editor::smokeMaskResize(){
 smoke_=true;homeOpen_=false;documentOpen_=true;pending_=Pending::None;replaceDocumentForSmoke(Document(2,2));currentDocument().fillSelectionOrCanvas(0xffffffff);const auto owner=currentDocument().layer().id,frame=currentDocument().frame().id;currentDocument().createAttachedMask(owner,frame);currentDocument().beginStroke({1,1},0xff000000);currentDocument().commitStroke();currentDocument().markSaved();refresh();const auto before=currentDocument().timeline().state().masks[0].mask.surface.pixels;const auto history=currentDocument().historyPosition(),revision=currentDocument().revision();
 openCanvasResize(1);if(currentDocument().width()!=2||currentDocument().revision()!=revision||currentDocument().historyPosition()!=history||currentDocument().dirty()||currentDocument().timeline().state().masks[0].mask.surface.pixels!=before)throw std::runtime_error("Mask canvas resize cancel leaked draft");
 openCanvasResize(2);if(currentDocument().width()!=4||currentDocument().timeline().state().masks[0].mask.surface.offsetX!=1||currentDocument().timeline().state().masks[0].mask.surface.pixels!=before)throw std::runtime_error("Mask canvas resize anchor/bitmap mismatch");
 if(!currentDocument().resizeImage(8,8,ImageInterpolation::Smooth)||currentDocument().timeline().state().masks[0].mask.surface.offsetX!=2)throw std::runtime_error("Mask image resize world geometry");currentDocument().previewSelection(SelectionMask{2,2,4,4,{}});if(!currentDocument().cropCanvas()||currentDocument().timeline().state().masks[0].mask.surface.offsetX!=0)throw std::runtime_error("Mask crop route");
 const auto encoded=project::encodeEditableProject(currentDocument());const auto imported=project::prepareEditableImport(project::readProjectManifest(encoded.bytes));if(imported.width!=4||imported.timeline.masks[0].mask.surface.pixels!=currentDocument().timeline().state().masks[0].mask.surface.pixels)throw std::runtime_error("Mask resize save reopen");
 currentDocument().undo();currentDocument().undo();currentDocument().undo();if(currentDocument().width()!=2||currentDocument().timeline().state().masks[0].mask.surface.pixels!=before)throw std::runtime_error("Mask resize/crop undo");currentDocument().redo();currentDocument().redo();currentDocument().redo();refresh();
}

void Editor::smokeClippingMask(){
 smoke_=true;homeOpen_=false;documentOpen_=true;pending_=Pending::None;replaceDocumentForSmoke(Document(2,1));currentDocument().beginStroke({0,0},0xff0000ff);currentDocument().commitStroke();refresh();const auto position=currentDocument().historyPosition();
 if(!menuCommands_.enabled("toggleClippingMask")||!menuCommands_.invoke("toggleClippingMask")||!currentDocument().layer().clippingMask||currentDocument().historyPosition()!=position+1)throw std::runtime_error("Actual clipping command/history missing");
 currentDocument().undo();if(currentDocument().layer().clippingMask)throw std::runtime_error("Clipping undo failed");currentDocument().redo();
 const auto encoded=project::encodeEditableProject(currentDocument());const auto imported=project::prepareEditableImport(project::readProjectManifest(encoded.bytes));if(!imported.timeline.layers[0].clippingMask)throw std::runtime_error("Clipping project reopen/composite mismatch");
 currentDocument().setLayerLocked(true);if(menuCommands_.enabled("toggleClippingMask")||currentDocument().toggleClippingMask())throw std::runtime_error("Locked clipping target changed");
 // Exercise the actual editor canvas route with a ghost outside the current
 // base alpha. Rendering must leave the source/history untouched.
 const auto savedOnion=onion_;replaceDocumentForSmoke(Document(2,1));const auto base=currentDocument().layer().id;currentDocument().addLayer();const auto clip=currentDocument().layer().id;currentDocument().beginStroke({1,0},0xffffffff);currentDocument().commitStroke();currentDocument().toggleClippingMask();currentDocument().addFrame();currentDocument().selectLayer(base);currentDocument().beginStroke({0,0},0xff0000ff);currentDocument().commitStroke();currentDocument().selectLayer(clip);currentDocument().beginStroke({0,0},0xff00ff00);currentDocument().updateStroke({1,0});currentDocument().commitStroke();
 onion_.enabled=true;onion_.allLayers=false;onion_.previousFrames=1;onion_.nextFrames=0;onion_.previousOpacity=100;onion_.previousColor=0xffffffff;const auto history=currentDocument().historyPosition(),revision=currentDocument().revision();const auto layers=currentDocument().timeline().state().layers.size(),cels=currentDocument().timeline().state().cels.size();
 const auto expected=compositeOnionRegion(currentDocument().timeline(),currentDocument().frame().id,clip,{0,0,2,1},onion_);if(expected!=std::vector<timeline::Pixel>{0xff00ff00,0xffffffff})throw std::runtime_error("Clipped onion ghost insertion failed");ensureContentCache();if(currentDocument().historyPosition()!=history||currentDocument().revision()!=revision||currentDocument().timeline().state().layers.size()!=layers||currentDocument().timeline().state().cels.size()!=cels)throw std::runtime_error("Onion display mutated artwork");
 onion_=savedOnion;replaceDocumentForSmoke(Document());refresh();
}

}
