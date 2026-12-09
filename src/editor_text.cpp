#include "editor.h"
#include "ui_frame_capture.h"
#include "text_tool_dialog.h"
#include "ui/message_loop.h"
#include "canvas_feedback_composite.h"
namespace moon::editor {
timeline::Surface Editor::rasterizeDocumentText(const TextCelData& data,int x,int y){
 if(!textFonts_)textFonts_=std::make_unique<TextFontService>(palettePreferencePath().parent_path()/"text-fonts",assets_/"text-fonts",palettePreferencePath().parent_path()/"text-font-usage.txt");
 return rasterizeText(data,x,y,textFonts_->provider());
}
namespace {
// canvas-box-preview.ts: compare the requested box, not adjusted raster metadata.
bool sameTextBoxPreview(const SelectionTransform& left,const SelectionTransform& right){
 return left.x==right.x&&left.y==right.y&&left.width==right.width&&left.height==right.height;
}
bool selectedTextBoxLayer(const Document& value,const std::string& id){
 if(id!=value.layer().id||value.hasSelectedGroups())return false;
 const auto layers=value.selectedLayerIdsWithGroups();return layers.empty()||(layers.size()==1&&layers.front()==id);
}
// Legacy text boxes share the outline color for the solid line and eight handles.
gfx::Rect textBoxRect(const VirtualCanvasRect& canvas,double scale,const SelectionTransform& box){
 return {int(std::round(canvas.x+box.x*scale)),int(std::round(canvas.y+box.y*scale)),
         std::max(1,int(std::round(box.width*scale))),std::max(1,int(std::round(box.height*scale)))};
}
SelectionTransform textBox(const TextCelData& text,const timeline::Surface& surface){
 return {double(text.originX.value_or(surface.offsetX)),double(text.originY.value_or(surface.offsetY)),
         double(text.boxWidth),double(text.boxHeight)};
}
auto textBoxHandles(const gfx::Rect& box){
 const int x=box.x,x2=box.x2(),y=box.y,y2=box.y2(),mx=box.center().x,my=box.center().y;
 return std::array<std::pair<const char*,gfx::Point>,8>{{
  {"nw",{x,y}},{"ne",{x2,y}},{"sw",{x,y2}},{"se",{x2,y2}},
  {"n",{mx,y}},{"s",{mx,y2}},{"w",{x,my}},{"e",{x2,my}}
 }};
}
std::string textBoxResizeHandle(const gfx::Rect& border,gfx::Point point){
 const int radius=5;
 const char* closest=nullptr;
 int best=2*radius*radius+1;
 for(const auto& [name,center]:textBoxHandles(border)){
  const int x=std::abs(point.x-center.x),y=std::abs(point.y-center.y);
  if(x>radius||y>radius)continue;
  const int distance=x*x+y*y;
  if(distance<best){closest=name;best=distance;}
 }
 if(closest)return closest;
 return border.contains(point)?"inside":"";
}
void drawTextBoxOutline(ui::Graphics& g,const gfx::Rect& box,gfx::Color color,bool handles){
 ui::Paint paint(color);paint.style(ui::Paint::Stroke);paint.strokeWidth(1);paint.antialias(true);
 g.drawRect(gfx::RectF(box.x+.5f,box.y+.5f,float(box.w),float(box.h)),paint);
 if(handles)for(const auto& handle:textBoxHandles(box))g.fillRect(color,{handle.second.x-5,handle.second.y-5,10,10});
}
// useCanvasTextPreview.ts: unboxed editing region includes half-em padding.
bool textEditingRegionContains(const TextCelData& text,const timeline::Surface& surface,Point p){
 const int padding=text.boxed?0:std::max(2,(text.fontSize+1)/2);
 const auto left=std::int64_t(surface.offsetX)-padding,top=std::int64_t(surface.offsetY)-padding;
 const auto width=std::int64_t(text.boxed?text.boxWidth:surface.width)+padding*2,height=std::int64_t(text.boxed?text.boxHeight:surface.height)+padding*2;
 return p.x>=left&&p.y>=top&&p.x<left+width&&p.y<top+height;
}
// workspace-text-surface.ts renderTextAtCurrentSurface: transforms can move the
// raster bounds away from the requested placement; translate metadata and render
// again rather than shifting only the cache and breaking the next edit.
std::pair<TextCelData,timeline::Surface> renderPlacedText(TextCelData data,int x,int y,const TextGlyphProvider& provider){
 data=normalizeTextCelData(data);auto surface=rasterizeText(data,x,y,provider);
 const int dx=x-surface.offsetX,dy=y-surface.offsetY;
 if(dx||dy){translateTextCelData(data,dx,dy);surface=rasterizeText(data,x,y,provider);}
 return {std::move(data),std::move(surface)};
}
}
std::string textBoxPointerHit(const Document& value,const VirtualCanvasRect& canvas,double scale,gfx::Point unrotated){
 if(!selectedTextBoxLayer(value,value.layer().id)||!value.layerEffectivelyVisible(value.layer())||value.layerEffectivelyLocked(value.layer()))return {};
 const auto* slot=value.timeline().findCel(value.layer().id,value.frame().id);if(!slot)return {};
 const auto resolved=value.timeline().resolveSurface(slot->id);
 if(!resolved.source||!resolved.surface||!resolved.source->text||!resolved.source->text->boxed)return {};
 return textBoxResizeHandle(textBoxRect(canvas,scale,textBox(*resolved.source->text,*resolved.surface)),unrotated);
}
// Shared legacy textLayerAt target for ordinary editing and Alt copy dragging.
std::string textLayerAtPoint(const Document& value,Point p){
 const auto order=timeline::compositeLayerOrder(value.timeline(),value.frame().id);
 for(auto it=order.rbegin();it!=order.rend();++it){const auto& layer=value.timeline().state().layers[*it];if(!value.layerEffectivelyVisible(layer)||value.layerEffectivelyLocked(layer))continue;const auto* cel=value.timeline().findCel(layer.id,value.frame().id);if(!cel)continue;const auto resolved=value.timeline().resolveSurface(cel->id);if(!resolved.surface||!resolved.source)continue;
  if(layer.kind!="text"){const RasterColorContext colors(value.palette().entries,value.palette().order(),value.colorMode(),value.pixelFormat());auto alpha=layerToolColorAt(value,layer,*resolved.surface,p.x,p.y,colors)>>24;if(alpha)return {};continue;}
  if(resolved.source->text&&textEditingRegionContains(*resolved.source->text,*resolved.surface,p))return layer.id;
 }return {};
}
void Editor::useTextTool(){if(currentDocument().active()||hasCapture())return;currentDocument().commitFloatingPaste();cancelStroke();currentTools().liquifyTool=false;currentTools().liquifyReset.position.reset();currentTools().smoothTool=false;currentTools().airbrushTool=false;currentTools().rotateTool=false;currentTools().moveTool=currentTools().selectionTool=currentTools().shapeTool=currentTools().gradientTool=currentTools().fillTool=currentTools().handTool=currentTools().eraser=currentTools().zoomTool=currentTools().eyedropperTool=false;currentTools().textTool=true;currentPlayback().playing=false;refresh();}
void Editor::editText(TextCelData data,const std::string& id,bool smokeAccept){
 if(smoke_&&GetEnvironmentVariableW(L"MOONSPRITE_TEXT_CREATION_ACCEPT_SMOKE",nullptr,0)>0)smokeAccept=true;
 if(!textFonts_)textFonts_=std::make_unique<TextFontService>(palettePreferencePath().parent_path()/"text-fonts",assets_/"text-fonts",palettePreferencePath().parent_path()/"text-font-usage.txt");
 const bool existing=!id.empty();
 if(hasProperty("moonsprite.text-dialog-open"))return;
 setProperty(std::make_shared<ui::Property>("moonsprite.text-dialog-open"));
 struct ResetDialogFlag {
  Editor& editor;
  ~ResetDialogFlag(){editor.textPlacementPreview_.reset();editor.removeProperty("moonsprite.text-dialog-open");}
 } resetDialogFlag{*this};
 const auto owner=activeDocument_;
 auto& document=*owner;
 const auto targetFrame=document.frame().id;
 const auto targetLayer=document.layer().id;
 const bool canInsert=!existing&&document.canInsertTextInCurrentCel();
 const auto resolved=existing?document.timeline().resolveSurface(id):timeline::Resolution{};
 if(resolved.surface){
  data.originX=resolved.surface->offsetX;
  data.originY=resolved.surface->offsetY;
 }
 std::string editingLayer;
 auto retired=[&]{return !editingLayer.empty()&&document.timeline().hasLayer(editingLayer)&&
  document.timeline().state().layers[document.timeline().layerIndex(editingLayer)].kind!="text";};
 auto render=[&](const TextCelData& value){
  return renderPlacedText(value,value.originX.value_or(0),value.originY.value_or(0),textFonts_->provider());
 };
 std::optional<gfx::Rect> draftRegion;
 auto preview=[&](const TextCelData& d,bool live){
  if(retired())return;
  draftRegion.reset();
  if(!live&&existing){document.cancelTextDraft();refresh();return;}
  if(d.text.empty()&&!d.boxed&&!document.textDraftActive()){
   textPlacementPreview_.reset();refresh(RefreshScope::Canvas);return;
  }
  auto show=d;
  if(!live)show.text.clear();
  auto [value,surface]=render(show);
  draftRegion=gfx::Rect(surface.offsetX,surface.offsetY,surface.width,surface.height);
  if(existing){
   if(document.textDraftActive())document.previewTextDraft(value,std::move(surface));
   else if(!document.beginTextDraft(value,std::move(surface),id))throw std::runtime_error("Cannot preview text in this layer");
   editingLayer=document.layer().id;
  }else{
   TextPlacementPreview placement{document.identity(),targetFrame,{surface.offsetX,surface.offsetY}};
   if(value.boxed)placement.box=textBox(value,surface);
   if(live&&!value.text.empty()){
    placement.image=os::instance()->makeRgbaSurface(surface.width,surface.height);
    uploadRgbaRegion(*placement.image,surface.pixels.data(),surface.width,surface.height,surface.width);
    placement.image->setImmutable();
   }
   textPlacementPreview_=std::move(placement);
  }
  refresh(RefreshScope::Canvas);
 };
 configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));
 TextToolDialog dialog(font_,skin_,toolIcons_,*textFonts_,data,preview,
  palettePreferencePath().parent_path()/"text-color-editor-size.txt",existing,preferencesLanguage(*this),canInsert);
 dialog.setDisplay(display(),false);
 const auto size=dialog.minimumDialogSize(0);
 const auto cv=canvasViewport();
 const auto position=canvasDocumentToDisplay({double(data.originX.value_or(0)),double(data.originY.value_or(0))});
 // Start on the side farther from the text being edited.
 const int x=position.x<cv.center().x?bounds().x2()-size.w:bounds().x;
 dialog.setBounds({std::clamp(x,bounds().x,std::max(bounds().x,bounds().x2()-size.w)),
                   bounds().y+std::max(0,(bounds().h-size.h)/2),size.w,size.h});
 if(!smoke_)dialog.configureGeometry(palettePreferencePath().parent_path()/"text-tool-geometry.json");

 struct DraftDrag {SelectionTransform box;Point start;std::string handle;};
 std::optional<DraftDrag> drag;
 auto draftHit=[&](gfx::Point point){
  if(activeDocument_!=owner||homeOpen_||!documentOpen_||document.frame().id!=targetFrame||pending_!=Pending::None||!canvasViewport().contains(point)||dialog.bounds().contains(point)||!draftRegion||frontWidgetAt(point,false)!=this)return std::string{};
  const auto& value=dialog.value();
  if(value.boxed){
   const SelectionTransform box{double(value.originX.value_or(0)),double(value.originY.value_or(0)),
                                double(value.boxWidth),double(value.boxHeight)};
   return textBoxResizeHandle(textBoxRect(currentView().canvas,canvasScale(),box),textBoxDisplayPoint(point));
  }
  if(value.text.empty())return std::string{};
  const int padding=std::max(2,(value.fontSize+1)/2);
  auto region=*draftRegion;region.enlarge(padding);
  const auto at=canvasPoint(point);
  return region.contains(at.x,at.y)?std::string("inside"):std::string{};
 };
 dialog.canvasTextCursor=[&](gfx::Point point){
  const auto hit=drag?drag->handle:draftHit(point);
  if(hit=="inside")return "move";
  if(hit.empty())return "default";
  auto direction=currentView().rotation.forward({hit.find('w')!=std::string::npos?-1.:hit.find('e')!=std::string::npos?1.:0.,
   hit.find('n')!=std::string::npos?-1.:hit.find('s')!=std::string::npos?1.:0.},{0,0});
  switch((int(std::floor(std::atan2(direction.y,direction.x)*4/3.141592653589793+.5))%4+4)%4){
   case 0:return "ew-resize";case 1:return "nwse-resize";case 2:return "ns-resize";default:return "nesw-resize";
  }
 };
 dialog.canvasTextInput=[&](ui::MouseMessage& mouse){
  if(drag&&!dialog.hasCapture())drag.reset();
  const auto screen=mouse.screenPosition();
  const auto point=mouse.positionForDisplay(display());
  const auto at=canvasPoint(point);
  if(mouse.type()==ui::kMouseDownMessage){
   if(!mouse.left()||spaceHeld_||currentTools().handTool||currentTools().zoomTool||currentTools().rotateTool||manager()->getCapture()||canvasCursorPopup(*manager(),screen))return false;
   auto hit=draftHit(point);
   if(hit.empty())return false;
   const auto& value=dialog.value();
   drag=DraftDrag{{double(value.originX.value_or(0)),double(value.originY.value_or(0)),
                   double(value.boxWidth),double(value.boxHeight)},at,std::move(hit)};
   dialog.captureMouse();
   updateNavigationCursor();
   return true;
  }
  if(!drag)return false;
  const TransformPoint delta{double(at.x-drag->start.x),double(at.y-drag->start.y)};
  auto next=drag->box;
  if(drag->handle=="inside"){next.x+=delta.x;next.y+=delta.y;}
  else next=resizeSelectionTransform(next,delta,drag->handle,moveModifierHeld("proportionalSelectionTransform",mouse),false,mouse.altPressed());
  const auto& current=dialog.value();
  const SelectionTransform currentBox{double(current.originX.value_or(0)),double(current.originY.value_or(0)),
                                      double(current.boxWidth),double(current.boxHeight)};
  if(!sameTextBoxPreview(currentBox,next))dialog.placeText(next);
  if(mouse.type()==ui::kMouseUpMessage){drag.reset();dialog.releaseMouse();updateNavigationCursor();}
  return true;
 };
 ui::Timer verifyTimer(180,&dialog);std::exception_ptr interactionError;
 if(smoke_){verifyTimer.Tick.connect([&]{verifyTimer.stop();
 if(GetEnvironmentVariableW(L"MOONSPRITE_TEXT_PLACEMENT_SMOKE",nullptr,0)>0){
  try{
   if(!manager()->isWidgetClickable(this)||dialog.isForeground())throw std::runtime_error("Text dialog blocked the canvas");
   if(!textPlacementPreview_||!textPlacementPreview_->image||document.textDraftActive()||document.layer().id!=targetLayer)throw std::runtime_error("Initial text preview modified the timeline");
   const auto initial=textPlacementPreview_->image;
   bool visible=false;
   {os::SurfaceLock lock(initial.get());
    for(int y=0;y<initial->height()&&!visible;++y)for(int x=0;x<initial->width()&&!visible;++x)
     visible=gfx::geta(initial->getPixel(x,y))!=0;}
   if(!visible)throw std::runtime_error("Text is missing before the first edit");
   const auto viewBeforeNavigation=currentView();
   const auto canvasPointBeforeNavigation=canvasDocumentToDisplay({8,12});
   auto dispatchCanvas=[&](ui::MessageType type,ui::MouseButton button,gfx::Point point,gfx::Point wheel={}){
    auto* event=new ui::MouseMessage(type,os::PointerType::Mouse,button,ui::kKeyNoneModifier,point,wheel);
    event->setDisplay(display());event->setRecipient(this);
    manager()->enqueueMessage(event);manager()->dispatchMessages();
   };
   dispatchCanvas(ui::kMouseWheelMessage,ui::kButtonNone,canvasPointBeforeNavigation,{0,-1});
   if(currentView().zoom==viewBeforeNavigation.zoom)throw std::runtime_error("Text draft blocked canvas wheel zoom");
   dispatchCanvas(ui::kMouseDownMessage,ui::kButtonMiddle,canvasPointBeforeNavigation);
   if(!navigation_.pan_.active||!hasCapture())throw std::runtime_error("Text draft blocked middle-button pan");
   dispatchCanvas(ui::kMouseUpMessage,ui::kButtonMiddle,canvasPointBeforeNavigation+gfx::Point(10,6));
   if(navigation_.pan_.active||hasCapture())throw std::runtime_error("Canvas did not release the pan while editing text");
   currentView()=viewBeforeNavigation;
   refresh();
   const auto old=dialog.value();
   const auto history=document.historyPosition();
   const auto at=canvasDocumentToDisplay({double(old.originX.value_or(0))+old.boxWidth/2.,double(old.originY.value_or(0))+old.boxHeight/2.});
   const auto target=at+gfx::Point(int(3*canvasScale()),int(2*canvasScale()));
   auto send=[&](auto type,gfx::Point point){
    auto* event=new ui::MouseMessage(type,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,point);
    event->setDisplay(display());event->setRecipient(&dialog);
    manager()->enqueueMessage(event);manager()->dispatchMessages();
   };
   if(std::string(dialog.geometryCursor(at))!="move")throw std::runtime_error("Text dialog draft lacks its move cursor");
   send(ui::kMouseDownMessage,at);
   if(!dialog.hasCapture())throw std::runtime_error("Text dialog canvas filter did not capture the draft");
   send(ui::kMouseMoveMessage,target);send(ui::kMouseUpMessage,target);
   if(dialog.value().originX!=old.originX.value_or(0)+3||dialog.value().originY!=old.originY.value_or(0)+2||
      dialog.hasCapture()||document.historyPosition()!=history)throw std::runtime_error("Text draft movement lost placement or created history");
   const auto moved=dialog.value();
   const auto edge=canvasDocumentToDisplay({double(moved.originX.value_or(0)+moved.boxWidth),
                                            double(moved.originY.value_or(0))+moved.boxHeight/2.});
   const auto wider=edge+gfx::Point(int(2*canvasScale()),0);
   if(std::string(dialog.geometryCursor(edge))!="ew-resize")throw std::runtime_error("Text draft handle lacks its resize cursor");
   send(ui::kMouseDownMessage,edge);send(ui::kMouseMoveMessage,wider);send(ui::kMouseUpMessage,wider);
   if(dialog.value().boxWidth!=moved.boxWidth+2||dialog.hasCapture()||document.historyPosition()!=history)
    throw std::runtime_error("Text draft resize lost dimensions or created history");
   if(smokeAccept){
    manager()->invalidate();manager()->flushRedraw();manager()->dispatchMessages();manager()->flipAllDisplays();
    writeSmokeFrame(display()->nativeSurface().get(),assets_.parent_path()/"text-draft-placement.bmp");
    dialog.smokeAccept(GetEnvironmentVariableW(L"MOONSPRITE_TEXT_INSERT_SMOKE",nullptr,0)>0);
   }
   else dialog.closeWindow(nullptr);
  }catch(...){interactionError=std::current_exception();dialog.closeWindow(nullptr);}
  return;
 }
 const auto localHistory=currentDocument().historySize();dialog.smokeEditing();if(!existing){
 const auto draftId=document.cel().id;
 const auto layerCount=document.timeline().state().layers.size();
 dialog.smokeClearAndRestore([&](bool empty){
  const bool hasPreview=textPlacementPreview_&&bool(textPlacementPreview_->image);
  if(document.textDraftActive()||document.cel().id!=draftId||
     document.timeline().state().layers.size()!=layerCount||document.historySize()!=localHistory||hasPreview==empty)
   throw std::runtime_error("Standalone text preview changed the timeline or failed to clear and restore");
 });
 }if(currentDocument().historySize()!=localHistory)throw std::runtime_error("Textarea local history changed document history");if(GetEnvironmentVariableW(L"MOONSPRITE_TEXT_RASTER_SMOKE",nullptr,0)==0){auto frame=dialog.smokeFrame();writeSmokeFrame(frame.get(),assets_.parent_path()/"text-tool-smoke.bmp");}if(GetEnvironmentVariableW(L"MOONSPRITE_TEXT_RASTER_SMOKE",nullptr,0)>0){const auto before=*currentDocument().timeline().resolveSurface(currentDocument().cel().id).surface;const auto layer=currentDocument().layer().id;if(!menuCommands_.enabled("convertLayerToRaster")||!menuCommands_.invoke("convertLayerToRaster"))throw std::runtime_error("Actual text conversion menu unavailable: open="+std::to_string(documentOpen_)+" home="+std::to_string(homeOpen_)+" pending="+std::to_string(int(pending_))+" busy="+std::to_string(historyGestureBusy())+" groups="+std::to_string(currentDocument().hasSelectedGroups())+" layers="+std::to_string(currentDocument().timelineSelection().layers.size())+" kind="+currentDocument().layer().kind);const auto after=currentDocument().timeline().resolveSurface(currentDocument().cel().id).surface;if(currentDocument().layer().id!=layer||!currentDocument().layer().kind.empty()||currentDocument().cel().text||!after||after->pixels!=before.pixels||after->offsetX!=before.offsetX||after->offsetY!=before.offsetY)throw std::runtime_error("Actual text conversion lost raster pixels or position");currentDocument().cancelTextDraft();}if(smokeAccept)dialog.smokeAccept();else dialog.closeWindow(nullptr);});verifyTimer.start();}
 try{
  dialog.startCanvasInteraction();
  dialog.setOnTop(true);
  preview(dialog.value(),true);
  dialog.openWindow();
  refresh(RefreshScope::Canvas);
  ui::MessageLoop loop(manager());
  while(dialog.isVisible()&&activeDocument_==owner&&documentOpen_&&!homeOpen_&&document.frame().id==targetFrame)
   loop.pumpMessages();
  if(dialog.isVisible())dialog.closeWindow(nullptr);
  verifyTimer.stop();
  if(interactionError)std::rethrow_exception(interactionError);
  if(dialog.accepted()&&activeDocument_==owner&&document.frame().id==targetFrame&&!retired()){
   auto [value,surface]=render(dialog.value());
   if(dialog.insertsIntoLayer()){
    if(document.layer().id!=targetLayer||!document.insertTextInCurrentCel(value,std::move(surface)))status_=U"无法插入当前单元格。";
   }else{
    if(document.textDraftActive())document.previewTextDraft(value,std::move(surface));
    else if(!document.beginTextDraft(value,std::move(surface),id))throw std::runtime_error("Cannot create or edit a text layer here");
    document.commitTextDraft();
   }
   textFonts_->recordUsage(value.fontFamily);
  }else document.cancelTextDraft();
 }catch(...){document.cancelTextDraft();textPlacementPreview_.reset();refresh();throw;}
 textPlacementPreview_.reset();refresh();requestFocus();
}
// Map to the same physical coordinates used by the painted outline and handles.
gfx::Point Editor::textBoxDisplayPoint(gfx::Point pointer)const{
 auto at=currentView().rotation.inverse({pointer.x+.5,pointer.y+.5},canvasRotationPivot());
 if(tileRepeatIdentity_==currentDocument().identity()&&currentView().tileRepeat!=repeat::Mode::Off){
  const auto mapped=repeat::map({(at.x-currentView().canvas.x)/canvasScale(),(at.y-currentView().canvas.y)/canvasScale()},currentDocument().width(),currentDocument().height(),currentView().tileRepeat);
  if(mapped){at.x-=mapped->offset.x*currentView().canvas.w;at.y-=mapped->offset.y*currentView().canvas.h;}
 }
 return {int(std::floor(at.x)),int(std::floor(at.y))};
}
bool Editor::processTextInput(ui::Message* msg){
 auto textPoint=[&](gfx::Point pointer,bool outside){auto at=canvasPoint(pointer);if(tileRepeatIdentity_==currentDocument().identity()&&currentView().tileRepeat!=repeat::Mode::Off){const auto mapped=repeat::map({double(at.x),double(at.y)},currentDocument().width(),currentDocument().height(),currentView().tileRepeat);if(mapped)return std::optional<Point>{{int(mapped->local.x),int(mapped->local.y)}};if(!outside)return std::optional<Point>{};}return std::optional<Point>{at};};
 auto textDisplayPoint=[&](gfx::Point pointer){return textBoxDisplayPoint(pointer);};
 if(textTransforming_){
  auto mouse=dynamic_cast<ui::MouseMessage*>(msg);
  const bool cancel=msg->type()==ui::kFocusLeaveMessage||!hasCapture()||(msg->type()==ui::kKeyDownMessage&&static_cast<ui::KeyMessage*>(msg)->scancode()==ui::kKeyEsc);
  if(cancel){if(textHandle_.empty())currentDocument().cancelLayerMove();else currentDocument().cancelTextDraft();textTransforming_=false;if(hasCapture())releaseMouse();refresh();return true;}
  if(mouse&&(msg->type()==ui::kMouseMoveMessage||msg->type()==ui::kMouseUpMessage)){
   const auto p=*textPoint(mouse->position(),true);
   textTransformMoved_|=std::abs(mouse->position().x-textPointer_.x)>3||std::abs(mouse->position().y-textPointer_.y)>3;
   bool changed=false;
   if(textTransformMoved_||!textHandle_.empty()){
    auto target=textTransformStart_;
    if(textHandle_.empty()){target.x+=p.x-textStart_.x;target.y+=p.y-textStart_.y;}
    else target=resizeSelectionTransform(textTransformStart_,{double(p.x-textStart_.x),double(p.y-textStart_.y)},textHandle_,moveModifierHeld("proportionalSelectionTransform",*mouse),false,mouse->altPressed()||tabletAssist_.modifier(currentDocument().identity(),1));
    if(!sameTextBoxPreview(textTransformPreview_,target)){
     if(textHandle_.empty())changed=currentDocument().previewLayerMove(p.x-textStart_.x,p.y-textStart_.y);
     else{
      auto d=textTransformData_;d.originX=int(std::floor(target.x+.5));d.originY=int(std::floor(target.y+.5));d.boxWidth=std::clamp(int(std::floor(target.width+.5)),1,16384);d.boxHeight=std::clamp(int(std::floor(target.height+.5)),1,16384);
      auto [data,surface]=renderPlacedText(d,*d.originX,*d.originY,textFonts_->provider());changed=currentDocument().previewTextDraft(data,std::move(surface));
     }
     if(changed)textTransformPreview_=target;
    }
   }
   if(msg->type()==ui::kMouseUpMessage){
    textTransforming_=false;if(hasCapture())releaseMouse();
    if(textTransformMoved_||!textHandle_.empty()){if(textHandle_.empty())currentDocument().commitLayerMove();else currentDocument().commitTextDraft();}
    else{if(textHandle_.empty())currentDocument().cancelLayerMove();else currentDocument().cancelTextDraft();editText(textTransformData_,textTransformId_);}
    refresh();
   }else if(changed)refresh(RefreshScope::Canvas);
   return true;
  }
  return true;
 }
 if(textCreating_){
  const bool cancel=msg->type()==ui::kFocusLeaveMessage||!hasCapture()||(msg->type()==ui::kKeyDownMessage&&static_cast<ui::KeyMessage*>(msg)->scancode()==ui::kKeyEsc);
  if(cancel){textCreating_=false;if(hasCapture())releaseMouse();invalidateRect(canvasViewport());return true;}
  auto mouse=dynamic_cast<ui::MouseMessage*>(msg);if(!mouse)return true;
  if(msg->type()==ui::kMouseMoveMessage||msg->type()==ui::kMouseUpMessage){
   const auto p=*textPoint(mouse->position(),true);textTransformMoved_|=std::abs(mouse->position().x-textPointer_.x)>3||std::abs(mouse->position().y-textPointer_.y)>3;
   // Shared storage with text-transform gestures: these states are mutually exclusive.
   const SelectionTransform target{double(std::min(p.x,textStart_.x)),double(std::min(p.y,textStart_.y)),double(std::abs(p.x-textStart_.x)+1),double(std::abs(p.y-textStart_.y)+1)};
   if(!sameTextBoxPreview(textTransformStart_,target)){textTransformStart_=target;invalidateRect(canvasViewport());}
   if(msg->type()==ui::kMouseUpMessage){textCreating_=false;if(hasCapture())releaseMouse();try{if(!textFonts_)textFonts_=std::make_unique<TextFontService>(palettePreferencePath().parent_path()/"text-fonts",assets_/"text-fonts",palettePreferencePath().parent_path()/"text-font-usage.txt");auto d=newTextToolData(currentDocument().palette().primary,textFonts_->lastSize());d.originX=textTransformMoved_?int(textTransformStart_.x):textStart_.x;d.originY=textTransformMoved_?int(textTransformStart_.y):textStart_.y;d.boxed=textTransformMoved_;if(d.boxed){d.boxWidth=int(textTransformStart_.width);d.boxHeight=int(textTransformStart_.height);}editText(d);}catch(const std::exception& e){status_=unicodeText(e.what());}}
  }return true;
 }
 auto mouse=dynamic_cast<ui::MouseMessage*>(msg);if(!mouse)return false;
 // Legacy temporary movement precedes text edit/create and owns its continuation.
 if(moveDragging_||(currentTools().textTool&&moveModifierHeld("tool.move.quick",*mouse)))return false;
 if(currentTools().textTool&&mouse->altPressed()&&mouse->left()&&msg->type()==ui::kMouseDownMessage&&!spaceHeld_&&!moveModifierHeld("tool.move.quick",*mouse)&&textPoint(mouse->position(),false)&&!textLayerAtPoint(currentDocument(),*textPoint(mouse->position(),false)).empty())return false;
 if(hasProperty("moonsprite.text-dialog-open")||!currentTools().textTool||spaceHeld_||pending_!=Pending::None||homeOpen_||!documentOpen_||msg->type()!=ui::kMouseDownMessage||!mouse->left()||!canvasOwnsPointer(mouse->position())||!canvasViewport().contains(mouse->position())||currentDocument().active())return false;const auto mappedPoint=textPoint(mouse->position(),false);if(!mappedPoint)return true;auto p=*mappedPoint;const auto editHit=textLayerAtPoint(currentDocument(),p);auto order=timeline::compositeLayerOrder(currentDocument().timeline(),currentDocument().frame().id);
 // The selected box gesture precedes stack hit testing in canvas-pointer-down.ts.
 const auto& document=currentDocument();
 const auto* selectedSlot=document.timeline().findCel(document.layer().id,document.frame().id);
 const auto selectedSource=selectedSlot?document.timeline().resolveSurface(selectedSlot->id):timeline::Resolution{};
 if(selectedTextBoxLayer(currentDocument(),currentDocument().layer().id)&&selectedSource.source&&selectedSource.source->text&&selectedSource.source->text->boxed){const auto index=currentDocument().timeline().layerIndex(currentDocument().layer().id);order.erase(std::remove(order.begin(),order.end(),index),order.end());order.push_back(index);}
 for(auto it=order.rbegin();it!=order.rend();++it){const auto& l=currentDocument().timeline().state().layers[*it];if(!currentDocument().layerEffectivelyVisible(l)||currentDocument().layerEffectivelyLocked(l))continue;const auto* c=currentDocument().timeline().findCel(l.id,currentDocument().frame().id);if(!c)continue;const auto r=currentDocument().timeline().resolveSurface(c->id);if(!r.source||!r.surface)continue;if(l.kind!="text"){const RasterColorContext colors(currentDocument().palette().entries,currentDocument().palette().order(),currentDocument().colorMode(),currentDocument().pixelFormat());auto alpha=layerToolColorAt(currentDocument(),l,*r.surface,p.x,p.y,colors)>>24;if(alpha)break;continue;}if(!r.source->text)continue;const auto& d=*r.source->text;const bool hit=editHit==l.id;const bool selected=selectedTextBoxLayer(currentDocument(),l.id)&&d.boxed;const auto handle=selected?textBoxResizeHandle(textBoxRect(currentView().canvas,canvasScale(),textBox(d,*r.surface)),textDisplayPoint(mouse->position())):std::string{};if(!handle.empty()){if(!textFonts_)textFonts_=std::make_unique<TextFontService>(palettePreferencePath().parent_path()/"text-fonts",assets_/"text-fonts",palettePreferencePath().parent_path()/"text-font-usage.txt");textTransformData_=d;textTransformId_=c->id;textTransformStart_.x=d.originX.value_or(r.surface->offsetX);textTransformStart_.y=d.originY.value_or(r.surface->offsetY);textTransformStart_.width=d.boxWidth;textTransformStart_.height=d.boxHeight;textStart_=p;textPointer_=mouse->position();textHandle_=handle=="inside"?std::string{}:handle;bool started=textHandle_.empty()?currentDocument().beginLayerMove({c->id},false,{},Document::LayerMoveScope::TextBox):currentDocument().beginTextDraft(d,*r.surface,c->id);if(started){textTransformPreview_=textTransformStart_;textTransforming_=true;textTransformMoved_=false;captureMouse();}return true;}if(hit){try{currentDocument().selectLayer(l.id);editText(d,c->id);}catch(const std::exception& e){status_=unicodeText(e.what());}return true;}}
 textStart_=p;textPointer_=mouse->position();textTransformMoved_=false;textTransformStart_={double(p.x),double(p.y),1,1};textCreating_=true;captureMouse();invalidateRect(canvasViewport());return true;
}
}

namespace moon::editor {
void Editor::paintTextPlacement(ui::Graphics& g,const VirtualCanvasRect& cv){
 if(!textPlacementPreview_||textPlacementPreview_->document!=currentDocument().identity()||
    textPlacementPreview_->frame!=currentDocument().frame().id||!textPlacementPreview_->image)return;
 const auto& preview=*textPlacementPreview_;
 const auto& image=preview.image;
 const double zoom=canvasScale();
 const auto x=[&](int n){return canvasDrawingCoordinate(std::round(cv.x+n*zoom));};
 const auto y=[&](int n){return canvasDrawingCoordinate(std::round(cv.y+n*zoom));};
 const int left=x(preview.origin.x),top=y(preview.origin.y);
 const gfx::Rect target(left,top,std::max(1,x(preview.origin.x+image->width())-left),
                                 std::max(1,y(preview.origin.y+image->height())-top));
 g.saveClip();
 g.clipRect(projectCanvasDrawingBounds(cv));
 ui::Paint paint;
 paint.blendMode(os::BlendMode::SrcOver);
 g.drawSurface(image.get(),{0,0,image->width(),image->height()},target,
               os::Sampling(currentView().zoom<1?os::Sampling::Filter::Linear:os::Sampling::Filter::Nearest),&paint);
 g.restoreClip();
}
void Editor::paintTextBox(ui::Graphics& g,const VirtualCanvasRect& cv){
 if(homeOpen_||(!currentTools().textTool&&!currentView().showSelectionOutline))return;
 SelectionTransform box;
 if(textCreating_)box=textTransformStart_;
 else if(textPlacementPreview_&&textPlacementPreview_->document==currentDocument().identity()&&
         textPlacementPreview_->frame==currentDocument().frame().id&&textPlacementPreview_->box)
  box=*textPlacementPreview_->box;
 else{
  if(currentDocument().layer().kind!="text"||!selectedTextBoxLayer(currentDocument(),currentDocument().layer().id))return;
  const auto* slot=currentDocument().timeline().findCel(currentDocument().layer().id,currentDocument().frame().id);if(!slot)return;
  const auto r=currentDocument().timeline().resolveSurface(slot->id);if(!r.source||!r.source->text||!r.source->text->boxed)return;
  if(!r.surface)return;
  box=textBox(*r.source->text,*r.surface);
 }
 const auto mode=tileRepeatIdentity_==currentDocument().identity()?currentView().tileRepeat:repeat::Mode::Off;
 Pixel packed=0xffff0000;parsePaletteHex(runtimePreferences_.get("appearance.textBoxColor"),packed);
 const auto color=gfx::rgba(packed&255,(packed>>8)&255,(packed>>16)&255,packed>>24);
 for(const auto copy:repeat::offsets(mode)){
  auto border=textBoxRect(cv,canvasScale(),box);
  border.offset(copy.x*cv.w,copy.y*cv.h);
  drawTextBoxOutline(g,border,color,currentTools().textTool&&!textCreating_);
 }
}}

namespace moon::editor {void Editor::smokeTextTool(){
 if(GetEnvironmentVariableW(L"MOONSPRITE_TEXT_PLACEMENT_SMOKE",nullptr,0)>0){
  smoke_=true;homeOpen_=false;documentOpen_=true;pending_=Pending::None;
  previewPanelOpen_=false;replaceDocumentForSmoke(Document(64,48));
  currentDocument().addFrame(false);currentDocument().clearTimelineSelection();
  fitCanvas();refresh();useTextTool();
  auto data=newTextToolData(0xff123456,10);data.text=u"A";data.boxed=true;
  data.originX=2;data.originY=5;data.boxWidth=14;data.boxHeight=16;
  auto& doc=currentDocument();
  const auto originalSelection=SelectionMask{0,0,2,2,{}};
  doc.previewSelection(originalSelection);
  const auto layer=doc.layer().id,frame=doc.frame().id;
  const auto history=doc.historyPosition(),count=doc.timeline().state().layers.size();
  editText(data);
  if(doc.textDraftActive()||doc.historyPosition()!=history||doc.layer().id!=layer||doc.frame().id!=frame)
   throw std::runtime_error("Cancel retained the moved text draft");
  editText(data,{},true);
  const bool inserted=GetEnvironmentVariableW(L"MOONSPRITE_TEXT_INSERT_SMOKE",nullptr,0)>0;
  if(doc.historyPosition()!=history+1||doc.frame().id!=frame||!selectionEqual(doc.selection(),originalSelection)||
     doc.timeline().state().layers.size()!=count+(inserted?0:1))
   throw std::runtime_error("Text acceptance target mismatch: history="+std::to_string(doc.historyPosition()-history)+
     " frame="+std::to_string(doc.frame().id==frame)+" selection="+std::to_string(selectionEqual(doc.selection(),originalSelection))+
     " layers="+std::to_string(doc.timeline().state().layers.size())+" status="+utf8Text(status_));
  if(inserted){
   const auto pixels=doc.canvasPixels();
   if(doc.layer().id!=layer||doc.cel().text||std::none_of(pixels.begin(),pixels.end(),[](Pixel p){return p>>24;}))
    throw std::runtime_error("Insert did not write raster text to the current cel");
  }else{
   if(doc.layer().kind!="text"||!doc.cel().text||doc.cel().text->originX!=5||doc.cel().text->originY!=7)
    throw std::runtime_error("Created text cel lost the moved draft");
   for(const auto& other:doc.timeline().state().frames)if(other.id!=frame)
    if(const auto* cel=doc.timeline().findCel(doc.layer().id,other.id);cel&&cel->text)
     throw std::runtime_error("New text leaked into another frame");
  }
  doc.undo();if(doc.timeline().state().layers.size()!=count||doc.layer().id!=layer)
   throw std::runtime_error("Text confirmation undo did not restore the original layer");
  doc.redo();if(doc.historyPosition()!=history+1)
   throw std::runtime_error("Text confirmation redo failed");
  if(!inserted){
   const auto textLayer=doc.layer().id;
   const auto other=std::find_if(doc.timeline().state().frames.begin(),doc.timeline().state().frames.end(),
                                [&](const auto& f){return f.id!=frame;})->id;
   doc.selectFrame(other);
   if(!doc.canInsertTextInCurrentCel())throw std::runtime_error("Empty text cel rejected insertion");
   auto pixels=rasterizeText(data,2,5,textFonts_->provider());
   if(!doc.insertTextInCurrentCel(data,pixels)||!doc.cel().text||doc.layer().id!=textLayer||
      doc.timeline().state().layers.size()!=count+1||doc.canInsertTextInCurrentCel()||
      doc.insertTextInCurrentCel(data,pixels))
    throw std::runtime_error("Text cel insertion or protection failed");
   const auto first=doc.timeline().findCel(textLayer,frame);
   if(!first||!first->text||first->text->originX!=5)throw std::runtime_error("Text insertion changed another frame");
   doc.undo();if(!doc.canInsertTextInCurrentCel())throw std::runtime_error("Text cel insertion undo failed");
   doc.redo();if(!doc.cel().text)throw std::runtime_error("Text cel insertion redo failed");
  }
  return;
 }
 std::ofstream(assets_.parent_path()/"floating-text-ui-progress.txt")<<"start\n";smoke_=true;const bool priorPreview=previewPanelOpen_;previewPanelOpen_=false;struct RestorePreview{std::function<void()> done;~RestorePreview(){done();}}restorePreview{[&]{previewPanelOpen_=priorPreview;refresh();}};homeOpen_=false;documentOpen_=true;pending_=Pending::None;replaceDocumentForSmoke(Document(32,32));currentView().zoom=5;refresh();useTextTool();auto d=newTextToolData(0xff113355);d.text=u"MoonSprite 文字😀";d.boxed=true;d.originX=2;d.originY=3;d.boxWidth=20;d.boxHeight=16;editText(d);if(currentDocument().textDraftActive()||currentDocument().timeline().state().layers.size()!=1||currentDocument().dirty())throw std::runtime_error("Text dialog cancel restores document");if(!textFonts_)throw std::runtime_error("Text font service not initialized");{const int previous=runtimePreferences_.index("general.language.Select");for(int locale=0;locale<9;++locale){runtimePreferences_.set("general.language.Select",std::to_string(locale));configurePreferencesLanguage(*this,assets_,locale);for(bool editing:{false,true}){TextToolDialog translated(font_,skin_,toolIcons_,*textFonts_,d,[](const auto&,bool){},assets_.parent_path()/"text-language-color.txt",editing,preferencesLanguage(*this));translated.setDisplay(display(),false);const auto size=translated.minimumDialogSize(0);translated.setBounds({bounds().center().x-size.w/2,bounds().center().y-size.h/2,size.w,size.h});std::exception_ptr error;ui::Timer timer(40,&translated);timer.Tick.connect([&]{timer.stop();try{translated.smokeLanguage();}catch(...){error=std::current_exception();}translated.closeWindow(nullptr);});timer.start();translated.openWindowInForeground();if(error)std::rethrow_exception(error);}}runtimePreferences_.set("general.language.Select",std::to_string(previous));configurePreferencesLanguage(*this,assets_,previous);}
const auto beforeConfirm=currentDocument().historySize();editText(d,{},true);if(currentDocument().textDraftActive()||currentDocument().timeline().state().layers.size()!=2||currentDocument().historySize()!=beforeConfirm+1||!currentDocument().cel().text)throw std::runtime_error("Text actual dialog confirm commits one history entry");refresh();const auto rect=gfx::Rect(currentView().canvas.x+int(2*canvasScale()),currentView().canvas.y+int(3*canvasScale()),int(20*canvasScale()),int(16*canvasScale()));
 // Real installed font provider and linked text owner exercise the same
 // selection entry/commit path used by the main canvas.
 {Document doc(48,32);doc.setTextRasterizer([this](const TextCelData& data,int x,int y){return rasterizeDocumentText(data,x,y);});auto text=newTextToolData(0xff113355);text.text=u"Text";text.boxed=true;text.originX=2;text.originY=3;text.boxWidth=24;text.boxHeight=16;auto surface=rasterizeDocumentText(text,2,3);if(!doc.beginTextDraft(text,surface)||!doc.commitTextDraft())throw std::runtime_error("Text floating fixture");doc.addLinkedFrame();doc.clearTimelineSelection();doc.previewSelection(SelectionMask{2,3,24,16,{}});const auto h=doc.historyPosition();if(!doc.beginSelectionContentMove(false,false,3,0)||!doc.commitFloatingPaste())throw std::runtime_error("Text floating real entry");const auto result=doc.timeline().resolveSurface(doc.cel().id);if(!result.source->text||result.source->text->transforms.size()!=1||doc.historyPosition()!=h+1||!doc.cel().linkedCelId)throw std::runtime_error("Text floating editable/link/history");const auto pixels=result.surface->pixels;doc.undo();if(!doc.timeline().resolveSurface(doc.cel().id).source->text->transforms.empty())throw std::runtime_error("Text floating undo");doc.redo();if(doc.timeline().resolveSurface(doc.cel().id).surface->pixels!=pixels)throw std::runtime_error("Text floating redo");}
 const auto at=gfx::Point(rect.x2()-1,rect.center().y);
 if(std::string(cursorAt(at))!="ew-resize"||std::string(cursorAt(rect.center()))!="move")throw std::runtime_error("Text box hover uses resize and move cursors: edge="+std::string(cursorAt(at))+" center="+std::string(cursorAt(rect.center()))+" edgeOwned="+std::to_string(canvasOwnsPointer(at))+" centerOwned="+std::to_string(canvasOwnsPointer(rect.center()))+" preview="+std::to_string(previewPanelOpen_));
 for(const auto& sample:std::vector<std::pair<gfx::Point,const char*>>{{{rect.x,rect.y},"nwse-resize"},{{rect.x2()-1,rect.y},"nesw-resize"},{{rect.x,rect.y2()-1},"nesw-resize"},{{rect.x2()-1,rect.y2()-1},"nwse-resize"},{{rect.center().x,rect.y},"ns-resize"},{{rect.center().x,rect.y2()-1},"ns-resize"}})if(std::string(cursorAt(sample.first))!=sample.second)throw std::runtime_error("Text box directional hover cursor");
 const auto oldView=currentView().rotation;currentView().rotation={90,false,false};if(std::string(cursorAt(canvasDocumentToDisplay({21.9,11})))!="ns-resize")throw std::runtime_error("Text resize cursor follows rotated view");currentView().rotation={0,true,false};if(std::string(cursorAt(canvasDocumentToDisplay({2,3})))!="nesw-resize")throw std::runtime_error("Text corner cursor follows mirrored view");currentView().rotation=oldView;
 if(std::string(cursorAt(gfx::Point(currentView().canvas.x+int(28*canvasScale()),currentView().canvas.y+int(28*canvasScale()))))!="text")throw std::runtime_error("Text tool does not use raster unavailable cursor");
ui::MouseMessage down(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,at);processTextInput(&down);if(!textTransforming_||textHandle_.empty())throw std::runtime_error("Text box border begins resize");if(std::string(cursorAt(bounds().origin()))!="ew-resize")throw std::runtime_error("Captured text resize keeps directional cursor outside canvas");ui::MouseMessage move(ui::kMouseMoveMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,at+gfx::Point(int(4*canvasScale()),0));processTextInput(&move);ui::MouseMessage up(ui::kMouseUpMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,at+gfx::Point(int(4*canvasScale()),0));processTextInput(&up);if(textTransforming_||currentDocument().cel().text->boxWidth<=20)throw std::runtime_error("Text box resize commits reflow");currentDocument().undo();if(currentDocument().cel().text->boxWidth!=20)throw std::runtime_error("Text resize undo");currentDocument().redo();
 std::string lastTextCheck;auto require=[&](bool ok,const char* why){if(!ok||lastTextCheck!=why){std::ofstream(assets_.parent_path()/"floating-text-ui-progress.txt",std::ios::app)<<why<<": "<<(ok?"pass":"FAIL")<<"\n";lastTextCheck=why;}if(!ok)throw std::runtime_error(why);};
 currentDocument().deselectPixels();currentDocument().clearTimelineSelection();useTextTool();refresh();requestFocus();const auto guardHistory=currentDocument().historyPosition();
 ui::KeyMessage transformKey(ui::kKeyDownMessage,ui::kKeyT,ui::kKeyCtrlModifier,0,0);onProcessMessage(&transformKey);require(currentTools().textTool&&!currentDocument().selection()&&!currentDocument().floating()&&currentDocument().historyPosition()==guardHistory,"Boxed text Ctrl+T preserves existing box mode");require(!currentDocument().beginLayerTransform()&&!currentDocument().selection(),"Boxed text core transform does not create raster selection");
 d.transforms={{{2,3,20,16},{4,5,20,16},90,{}}};auto transformed=rasterizeText(d,2,3,textFonts_->provider());require(currentDocument().beginTextDraft(d,transformed,currentDocument().cel().id)&&currentDocument().commitTextDraft(),"Transformed text resize fixture");currentDocument().addLinkedFrame();const auto linkedOwner=currentDocument().timeline().resolveSurface(currentDocument().cel().id).source->id;refresh();
 const auto original=*currentDocument().timeline().resolveSurface(currentDocument().cel().id).surface;const auto baseline=*currentDocument().timeline().resolveSurface(currentDocument().cel().id).source->text;const auto resizeHistory=currentDocument().historyPosition();
 auto pointer=[&](ui::MessageType type,int delta){ui::MouseMessage event(type,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,at+gfx::Point(int(delta*canvasScale()),0));return processTextInput(&event);};
 require(pointer(ui::kMouseDownMessage,0)&&textTransforming_&&!textHandle_.empty(),"Linked transformed text begins edge resize");const auto resizeLayouts=panelFullRefreshes_;pointer(ui::kMouseMoveMessage,4);require(panelFullRefreshes_==resizeLayouts,"Text resize preview does not re-layout the workspace");const auto preview=currentDocument().timeline().resolveSurface(currentDocument().cel().id);require(preview.source->id==linkedOwner&&preview.surface->offsetX==2&&preview.surface->offsetY==3&&preview.source->text->boxWidth>20,"Resize reflow retains requested world placement and shared owner");const auto previewPixels=preview.surface->pixels;const auto previewOrigin=preview.source->text->originX;const auto previewRevision=currentDocument().revision();const auto* previewStorage=preview.surface->pixels.data();pointer(ui::kMouseMoveMessage,4);require(currentDocument().revision()==previewRevision&&currentDocument().timeline().resolveSurface(currentDocument().cel().id).surface->pixels.data()==previewStorage,"Unchanged transformed linked text preview skips raster and document publication");require(currentDocument().timeline().resolveSurface(currentDocument().cel().id).surface->pixels==previewPixels&&currentDocument().timeline().resolveSurface(currentDocument().cel().id).source->text->originX==previewOrigin&&currentDocument().historyPosition()==resizeHistory,"Repeated preview does not accumulate placement correction or history");
 ui::KeyMessage cancel(ui::kKeyDownMessage,ui::kKeyEsc,ui::kKeyNoneModifier,0,0);processTextInput(&cancel);auto restored=currentDocument().timeline().resolveSurface(currentDocument().cel().id);require(!textTransforming_&&!hasCapture()&&restored.surface->pixels==original.pixels&&restored.surface->offsetX==original.offsetX&&restored.surface->offsetY==original.offsetY&&restored.source->text->originX==baseline.originX&&currentDocument().historyPosition()==resizeHistory,"Escape restores transformed text without history");
 pointer(ui::kMouseDownMessage,0);pointer(ui::kMouseMoveMessage,4);pointer(ui::kMouseUpMessage,4);require(!textTransforming_&&currentDocument().historyPosition()==resizeHistory+1,"Linked transformed resize commits once");currentDocument().undo();restored=currentDocument().timeline().resolveSurface(currentDocument().cel().id);require(restored.surface->pixels==original.pixels&&restored.surface->offsetX==original.offsetX&&restored.source->text->boxWidth==20,"Transformed resize Undo restores raster and editable data");currentDocument().redo();restored=currentDocument().timeline().resolveSurface(currentDocument().cel().id);require(restored.surface->offsetX==2&&restored.surface->offsetY==3&&restored.surface->pixels==previewPixels,"Transformed resize Redo restores corrected placement");

 replaceDocumentForSmoke(Document(32,32));auto moveText=newTextToolData(0xff113355);moveText.text=u"Move";moveText.boxed=true;moveText.originX=2;moveText.originY=3;moveText.boxWidth=20;moveText.boxHeight=16;auto moveSurface=rasterizeText(moveText,2,3,textFonts_->provider());require(currentDocument().beginTextDraft(moveText,moveSurface)&&currentDocument().commitTextDraft(),"Text interior drag fixture");currentDocument().addLinkedFrame();const auto moveLayer=currentDocument().layer().id,moveFrame=currentDocument().frame().id;require(currentDocument().createAttachedMask(moveLayer,moveFrame),"Text drag mask fixture");currentDocument().exitAttachedMask();require(timeline::resolvedMask(currentDocument().timeline().state(),moveLayer,moveFrame)->moveWithOwner,"Text drag attached mask follows ordinary move tool");currentDocument().previewSelection(SelectionMask{25,25,2,2,{}});useTextTool();refresh();
 const auto moveHistory=currentDocument().historyPosition();const auto* movePixels=currentDocument().timeline().resolveSurface(currentDocument().cel().id).surface->pixels.data();const auto inside=gfx::Point(currentView().canvas.x+int(10*canvasScale()),currentView().canvas.y+int(10*canvasScale()));
 auto movePointer=[&](ui::MessageType type,int dx){ui::MouseMessage event(type,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,inside+gfx::Point(int(dx*canvasScale()),0));return processTextInput(&event);};
 auto unrelatedIntact=[&]{const auto* mask=timeline::directMask(currentDocument().timeline().state(),moveLayer,moveFrame);return currentDocument().selection()&&currentDocument().selection()->x==25&&currentDocument().selection()->y==25&&mask&&mask->mask.surface.offsetX==0&&mask->mask.surface.offsetY==0;};
 require(movePointer(ui::kMouseDownMessage,0)&&textTransforming_&&textHandle_.empty(),"Text interior begins scoped move");require(std::string(cursorAt(bounds().origin()))=="move","Captured text interior keeps move cursor outside canvas");const auto moveLayouts=panelFullRefreshes_;movePointer(ui::kMouseMoveMessage,5);require(panelFullRefreshes_==moveLayouts,"Text interior preview does not re-layout the workspace");require(currentDocument().timeline().resolveSurface(currentDocument().cel().id).surface->offsetX==7&&currentDocument().timeline().resolveSurface(currentDocument().cel().id).surface->pixels.data()==movePixels&&unrelatedIntact(),"Text drag moves only owner offsets, not selection or attached mask");const auto movePreviewRevision=currentDocument().revision();movePointer(ui::kMouseMoveMessage,5);require(currentDocument().revision()==movePreviewRevision&&currentDocument().timeline().resolveSurface(currentDocument().cel().id).surface->pixels.data()==movePixels,"Unchanged interior text move skips document publication");processTextInput(&cancel);require(!textTransforming_&&!hasCapture()&&currentDocument().timeline().resolveSurface(currentDocument().cel().id).surface->offsetX==2&&unrelatedIntact()&&currentDocument().historyPosition()==moveHistory,"Text drag Escape restores content without touching other state");
 movePointer(ui::kMouseDownMessage,0);movePointer(ui::kMouseMoveMessage,5);movePointer(ui::kMouseUpMessage,5);require(currentDocument().historyPosition()==moveHistory+1&&unrelatedIntact(),"Text drag commits one scoped history");currentDocument().undo();require(currentDocument().timeline().resolveSurface(currentDocument().cel().id).surface->offsetX==2&&unrelatedIntact(),"Text drag Undo preserves selection and mask");currentDocument().redo();require(currentDocument().timeline().resolveSurface(currentDocument().cel().id).surface->offsetX==7&&unrelatedIntact(),"Text drag Redo preserves selection and mask");

 // Edge handles do not use the interior-move threshold (legacy moveTextTransform).
 replaceDocumentForSmoke(Document(64,64));auto edgeText=newTextToolData(0xff113355);edgeText.text=u"Resize";edgeText.boxed=true;edgeText.originX=4;edgeText.originY=4;edgeText.boxWidth=24;edgeText.boxHeight=24;auto edgeSurface=rasterizeText(edgeText,4,4,textFonts_->provider());require(currentDocument().beginTextDraft(edgeText,edgeSurface)&&currentDocument().commitTextDraft(),"Low zoom edge fixture");currentView().zoom=0.5;useTextTool();refresh();
 const auto edgeAt=gfx::Point(currentView().canvas.x+int(28*canvasScale())-1,currentView().canvas.y+int(16*canvasScale()));
 auto edgePointer=[&](ui::MessageType type,int dx){ui::MouseMessage event(type,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,edgeAt+gfx::Point(dx,0));return processTextInput(&event);};
 const auto edgeHistory=currentDocument().historyPosition();require(edgePointer(ui::kMouseDownMessage,0)&&textTransforming_&&!textHandle_.empty(),"Low zoom edge hit");edgePointer(ui::kMouseMoveMessage,2);require(!textTransformMoved_&&currentDocument().cel().text->boxWidth==26&&currentDocument().historyPosition()==edgeHistory,"Two physical pixel edge motion previews without interior threshold");edgePointer(ui::kMouseUpMessage,2);require(!textTransforming_&&!currentDocument().textDraftActive()&&currentDocument().cel().text->boxWidth==26&&currentDocument().historyPosition()==edgeHistory+1,"Small edge resize commits without opening text dialog");currentDocument().undo();require(currentDocument().cel().text->boxWidth==24,"Small edge resize Undo");currentDocument().redo();require(currentDocument().cel().text->boxWidth==26,"Small edge resize Redo");currentDocument().undo();refresh();
 require(edgePointer(ui::kMouseDownMessage,0)&&textTransforming_,"Edge click begins resize");const auto clickHistory=currentDocument().historyPosition();edgePointer(ui::kMouseUpMessage,0);require(!textTransforming_&&!currentDocument().textDraftActive()&&currentDocument().cel().text->boxWidth==24&&currentDocument().historyPosition()==clickHistory+1,"Stationary handle release follows legacy transform commit instead of opening editor");
 require(edgePointer(ui::kMouseDownMessage,0)&&textTransforming_,"Small edge cancel begins");edgePointer(ui::kMouseMoveMessage,2);const auto cancelHistory=currentDocument().historyPosition();processTextInput(&cancel);require(!textTransforming_&&!hasCapture()&&currentDocument().cel().text->boxWidth==24&&currentDocument().historyPosition()==cancelHistory,"Small edge Escape restores dimensions without history");


 // Legacy text resize reads configured proportional modifier and tablet helpers.
 const auto resizeBindings=shortcutBindings_;shortcuts::assign(shortcutBindings_,"proportionalSelectionTransform","Ctrl+Shift",0);
 auto modifiedEdge=[&](ui::MessageType type,int dx,ui::KeyModifiers modifiers){ui::MouseMessage event(type,os::PointerType::Mouse,ui::kButtonLeft,modifiers,edgeAt+gfx::Point(dx,0));return processTextInput(&event);};
 const auto modifierHistory=currentDocument().historyPosition();
 edgePointer(ui::kMouseDownMessage,0);const auto initialPreviewRevision=currentDocument().revision();const auto* initialPreviewStorage=currentDocument().timeline().resolveSurface(currentDocument().cel().id).surface->pixels.data();edgePointer(ui::kMouseMoveMessage,0);require(currentDocument().revision()==initialPreviewRevision&&currentDocument().timeline().resolveSurface(currentDocument().cel().id).surface->pixels.data()==initialPreviewStorage,"Stationary text handle skips preview computation");modifiedEdge(ui::kMouseMoveMessage,4,ui::kKeyShiftModifier);require(currentDocument().cel().text->boxWidth==28&&currentDocument().cel().text->boxHeight==24,("Rebound text resize dimensions: "+std::to_string(currentDocument().cel().text->boxWidth)+","+std::to_string(currentDocument().cel().text->boxHeight)+" handle="+textHandle_).c_str());processTextInput(&cancel);
 edgePointer(ui::kMouseDownMessage,0);const auto chord=ui::KeyModifiers(ui::kKeyCtrlModifier|ui::kKeyShiftModifier);modifiedEdge(ui::kMouseMoveMessage,4,chord);require(currentDocument().cel().text->boxWidth==28&&currentDocument().cel().text->boxHeight==28,"Text resize honors configured proportional chord");
 const auto proportionalRevision=currentDocument().revision();modifiedEdge(ui::kMouseMoveMessage,4,chord);require(currentDocument().revision()==proportionalRevision,"Same proportional target skips duplicate preview");modifiedEdge(ui::kMouseMoveMessage,4,ui::kKeyNoneModifier);require(currentDocument().cel().text->boxHeight==24,"Same pointer recomputes changed modifier target");modifiedEdge(ui::kMouseMoveMessage,4,chord);require(currentDocument().cel().text->boxHeight==28,"Proportional target resumes at same pointer");modifiedEdge(ui::kMouseUpMessage,4,chord);require(currentDocument().historyPosition()==modifierHistory+1,"Configured resize commits once");currentDocument().undo();require(currentDocument().cel().text->boxWidth==24&&currentDocument().cel().text->boxHeight==24,"Configured resize Undo");currentDocument().redo();require(currentDocument().cel().text->boxHeight==28,"Configured resize Redo");currentDocument().undo();
 edgePointer(ui::kMouseDownMessage,0);tabletPanel_->modifier(0,true);edgePointer(ui::kMouseMoveMessage,4);require(currentDocument().cel().text->boxWidth==28&&currentDocument().cel().text->boxHeight==28,"Tablet constrain applies to text resize");tabletPanel_->modifier(0,false);processTextInput(&cancel);
 edgePointer(ui::kMouseDownMessage,0);tabletPanel_->modifier(1,true);edgePointer(ui::kMouseMoveMessage,4);require(currentDocument().cel().text->boxWidth==32&&currentDocument().cel().text->originX==0&&currentDocument().cel().text->boxHeight==24,"Tablet center applies to text resize");tabletPanel_->modifier(1,false);processTextInput(&cancel);require(currentDocument().cel().text->boxWidth==24&&currentDocument().cel().text->originX==4&&currentDocument().historyPosition()==modifierHistory,"Modifier resize cancellation restores data and history");shortcutBindings_=resizeBindings;

 replaceDocumentForSmoke(Document(64,64));currentView().zoom=1;useTextTool();refresh();const auto creationHistory=currentDocument().historyPosition();const auto creationLayers=currentDocument().timeline().state().layers.size();
 auto createPointer=[&](ui::MessageType type,int x,int y){ui::MouseMessage event(type,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,gfx::Point(currentView().canvas.x+int(x*canvasScale()),currentView().canvas.y+int(y*canvasScale())));return processTextInput(&event);};
 require(createPointer(ui::kMouseDownMessage,20,20)&&textCreating_&&hasCapture(),"Text creation captures pointer");createPointer(ui::kMouseMoveMessage,8,11);const auto creationLayouts=panelFullRefreshes_;const auto creationRevision=currentDocument().contentRevision();createPointer(ui::kMouseMoveMessage,8,11);require(panelFullRefreshes_==creationLayouts&&currentDocument().contentRevision()==creationRevision,"Repeated text creation preview keeps layout and content unchanged");require(textTransformMoved_&&textTransformStart_.x==8&&textTransformStart_.y==11&&textTransformStart_.width==13&&textTransformStart_.height==10,"Reverse text creation tracks inclusive preview bounds");
 auto creationImage=os::instance()->makeRgbaSurface(bounds().w,bounds().h);creationImage->clear();
 {ui::Graphics graphics(creationImage);paintTextBox(graphics,currentView().canvas);}
 const auto creationBox=textBoxRect(currentView().canvas,canvasScale(),textTransformStart_);
 {os::SurfaceLock lock(creationImage.get());
  Pixel packed=0xffff0000;parsePaletteHex(runtimePreferences_.get("appearance.textBoxColor"),packed);
  const auto top=creationImage->getPixel(creationBox.center().x,creationBox.y);
  require(top==gfx::rgba(packed&255,(packed>>8)&255,(packed>>16)&255,packed>>24),"Text creation uses the configured solid outline");
  require(!gfx::geta(creationImage->getPixel(creationBox.x+2,creationBox.y+2)),"Text creation has no resize controls before release");
 }

 createPointer(ui::kMouseMoveMessage,20,20);require(textTransformMoved_&&textTransformStart_.width==1&&textTransformStart_.height==1,"Out-and-back text gesture retains boxed creation intent");processTextInput(&cancel);require(!textCreating_&&!hasCapture()&&currentDocument().historyPosition()==creationHistory&&currentDocument().timeline().state().layers.size()==creationLayers,"Text creation Escape leaves document untouched");
 createPointer(ui::kMouseDownMessage,20,20);createPointer(ui::kMouseMoveMessage,8,11);ui::Message creationBlur(ui::kFocusLeaveMessage);processTextInput(&creationBlur);require(!textCreating_&&!hasCapture()&&!currentDocument().active(),"Text creation blur clears preview and capture");
 createPointer(ui::kMouseDownMessage,20,20);releaseMouse();ui::MouseMessage lost(ui::kMouseMoveMessage,os::PointerType::Mouse,ui::kButtonNone,ui::kKeyNoneModifier,gfx::Point(currentView().canvas.x,currentView().canvas.y));processTextInput(&lost);require(!textCreating_&&!currentDocument().active(),"Text creation capture loss cancels gesture");
 createPointer(ui::kMouseDownMessage,20,20);createPointer(ui::kMouseMoveMessage,8,11);createPointer(ui::kMouseMoveMessage,20,20);createPointer(ui::kMouseUpMessage,20,20);require(!textCreating_&&!hasCapture()&&!currentDocument().textDraftActive()&&currentDocument().historyPosition()==creationHistory&&currentDocument().timeline().state().layers.size()==creationLayers,"Text creation release opens cancellable editor without document residue");

 replaceDocumentForSmoke(Document(64,64));currentView().zoom=2;auto hitText=newTextToolData(0xff123456);hitText.text=u"Hit";hitText.originX=20;hitText.originY=20;hitText.boxed=false;timeline::Surface hitSurface;hitSurface.width=hitSurface.height=8;hitSurface.offsetX=hitSurface.offsetY=20;hitSurface.pixels.resize(64);std::fill(hitSurface.pixels.begin(),hitSurface.pixels.end(),0xff123456);
 require(textEditingRegionContains(hitText,hitSurface,{15,15})&&!textEditingRegionContains(hitText,hitSurface,{14,15})&&textEditingRegionContains(hitText,hitSurface,{32,32})&&!textEditingRegionContains(hitText,hitSurface,{33,32}),"Unboxed text half-em region has exclusive outer bounds");hitText.fontSize=3;require(textEditingRegionContains(hitText,hitSurface,{18,18})&&!textEditingRegionContains(hitText,hitSurface,{17,18}),"Small text retains minimum two-pixel padding");hitText.fontSize=10;require(currentDocument().beginTextDraft(hitText,hitSurface)&&currentDocument().commitTextDraft(),"Text hit fixture");const auto hitLayer=currentDocument().layer().id;currentDocument().addLayer();const auto overlay=currentDocument().layer().id;currentDocument().beginStroke({16,20},0xffabcdef);currentDocument().commitStroke();useTextTool();refresh();
 auto hitPointer=[&](int x,int y){ui::MouseMessage event(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,gfx::Point(currentView().canvas.x+int((x+.5)*canvasScale()),currentView().canvas.y+int((y+.5)*canvasScale())));return processTextInput(&event);};
 require(hitPointer(16,20)&&textCreating_&&currentDocument().layer().id==overlay,"Opaque upper raster blocks underlying unboxed text editing");processTextInput(&cancel);require(hitPointer(17,20)&&!textCreating_&&currentDocument().layer().id==hitLayer&&!currentDocument().textDraftActive(),"Transparent upper raster permits padded text edit and dialog cancel");
 currentDocument().selectLayer(overlay);currentDocument().setLayerVisible(false);hitPointer(16,20);require(!textCreating_&&currentDocument().layer().id==hitLayer,"Hidden overlay does not block text hit");currentDocument().selectLayer(overlay);currentDocument().setLayerVisible(true);currentDocument().setLayerLocked(true);hitPointer(16,20);require(!textCreating_&&currentDocument().layer().id==hitLayer,"Locked overlay is skipped like legacy editable hit test");

 replaceDocumentForSmoke(Document(64,64));auto quickText=newTextToolData(0xff123456);quickText.text=u"Quick";quickText.boxed=true;quickText.originX=4;quickText.originY=4;quickText.boxWidth=24;quickText.boxHeight=24;auto quickSurface=rasterizeText(quickText,4,4,textFonts_->provider());require(currentDocument().beginTextDraft(quickText,quickSurface)&&currentDocument().commitTextDraft(),"Temporary text move fixture");const auto quickLayer=currentDocument().layer().id,quickFrame=currentDocument().frame().id;require(currentDocument().createAttachedMask(quickLayer,quickFrame),"Quick text mask fixture");currentDocument().exitAttachedMask();currentDocument().previewSelection(SelectionMask{40,40,2,2,{}});const auto quickBindings=shortcutBindings_;shortcutBindings_["tool.move.quick"]={"Ctrl"};const bool quickAuto=currentTools().moveAutoSelect;currentTools().moveAutoSelect=false;currentView().zoom=2;useTextTool();refresh();requestFocus();const auto quickHistory=currentDocument().historyPosition();
 auto quickPointer=[&](ui::MessageType type,int dx){ui::MouseMessage event(type,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyCtrlModifier,gfx::Point(currentView().canvas.x+int((12+dx)*canvasScale()),currentView().canvas.y+int(12*canvasScale())));return onProcessMessage(&event);};
 require(quickPointer(ui::kMouseDownMessage,0)&&moveDragging_&&!textTransforming_&&!textCreating_&&currentTools().textTool,"Text quick move enters existing move tool without replacing text tool");quickPointer(ui::kMouseMoveMessage,5);require(currentDocument().timeline().resolveSurface(currentDocument().cel().id).surface->offsetX==9&&currentDocument().selection()->x==45&&timeline::directMask(currentDocument().timeline().state(),quickLayer,quickFrame)->mask.surface.offsetX==5,"Quick text movement uses ordinary selection and mask scope");ui::KeyMessage quickCancel(ui::kKeyDownMessage,ui::kKeyEsc,ui::kKeyCtrlModifier,0,0);onProcessMessage(&quickCancel);require(!moveDragging_&&!hasCapture()&&currentDocument().timeline().resolveSurface(currentDocument().cel().id).surface->offsetX==4&&currentDocument().selection()->x==40&&currentDocument().historyPosition()==quickHistory,"Quick text Escape restores content and selection");
 quickPointer(ui::kMouseDownMessage,0);quickPointer(ui::kMouseMoveMessage,5);quickPointer(ui::kMouseUpMessage,5);require(!moveDragging_&&currentTools().textTool&&currentDocument().historyPosition()==quickHistory+1,"Quick text movement commits once and retains text tool");currentDocument().undo();require(currentDocument().timeline().resolveSurface(currentDocument().cel().id).surface->offsetX==4&&currentDocument().selection()->x==40,"Quick text move Undo");currentDocument().redo();require(currentDocument().timeline().resolveSurface(currentDocument().cel().id).source->text->originX==9&&currentDocument().selection()->x==45,"Quick text move Redo preserves editable text");shortcutBindings_=quickBindings;currentTools().moveAutoSelect=quickAuto;moveHeldKeys_.clear();moveFlashTimer_.stop();

 replaceDocumentForSmoke(Document(64,64));auto copyText=newTextToolData(0xff123456);copyText.text=u"Alt copy";copyText.boxed=true;copyText.originX=4;copyText.originY=4;copyText.boxWidth=24;copyText.boxHeight=24;auto copySurface=rasterizeText(copyText,4,4,textFonts_->provider());require(currentDocument().beginTextDraft(copyText,copySurface)&&currentDocument().commitTextDraft(),"Alt text copy fixture");currentDocument().addLinkedFrame();const auto sourceLayer=currentDocument().layer().id,sourceCel=currentDocument().cel().id;const auto sourceOwner=currentDocument().timeline().resolveSurface(sourceCel).source->id;currentDocument().addLayer();currentDocument().clearTimelineSelection();const auto unrelated=currentDocument().layer().id;const auto copyCount=currentDocument().timeline().state().layers.size();const auto copyHistory=currentDocument().historyPosition();const bool copyAuto=currentTools().moveAutoSelect;currentTools().moveAutoSelect=false;useTextTool();currentView().zoom=2;refresh();requestFocus();
 auto copyPointer=[&](ui::MessageType type,int dx){ui::MouseMessage event(type,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyAltModifier,gfx::Point(currentView().canvas.x+int((12+dx)*canvasScale()),currentView().canvas.y+int(12*canvasScale())));return onProcessMessage(&event);};
 require(copyPointer(ui::kMouseDownMessage,0)&&moveDragging_&&!textCreating_&&!textTransforming_&&currentDocument().layerMoveTargets()==std::vector<std::string>{sourceCel},"Alt text targets hit layer despite unrelated active layer and disabled auto-select");copyPointer(ui::kMouseMoveMessage,5);require(currentDocument().timeline().state().layers.size()==copyCount+1&&currentDocument().layer().kind=="text"&&currentDocument().timeline().resolveSurface(currentDocument().cel().id).surface->offsetX==9&&currentDocument().timeline().resolveSurface(sourceCel).surface->offsetX==4,"Alt text lazily copies complete editable layer without moving source");ui::KeyMessage copyCancel(ui::kKeyDownMessage,ui::kKeyEsc,ui::kKeyAltModifier,0,0);onProcessMessage(&copyCancel);require(!moveDragging_&&currentDocument().timeline().state().layers.size()==copyCount&&currentDocument().historyPosition()==copyHistory&&currentDocument().layer().id==unrelated,"Alt text Escape removes only preview copy");
 copyPointer(ui::kMouseDownMessage,0);copyPointer(ui::kMouseUpMessage,0);require(currentDocument().timeline().state().layers.size()==copyCount&&currentDocument().historyPosition()==copyHistory,"Alt text click without movement does not duplicate");copyPointer(ui::kMouseDownMessage,0);copyPointer(ui::kMouseMoveMessage,5);copyPointer(ui::kMouseUpMessage,5);const auto copied=currentDocument().layer().id;require(copied!=sourceLayer&&currentDocument().layer().kind=="text"&&currentDocument().historyPosition()==copyHistory+1&&currentTools().textTool,"Alt text commit selects editable copy once and keeps text tool");const auto result=currentDocument().timeline().resolveSurface(currentDocument().cel().id);require(result.surface->offsetX==9&&result.source->text->originX==9&&currentDocument().timeline().resolveSurface(sourceCel).source->id==sourceOwner&&currentDocument().timeline().resolveSurface(sourceCel).source->text->originX==4,"Alt text metadata moves only in copied linked owner");currentDocument().undo();require(currentDocument().timeline().state().layers.size()==copyCount&&currentDocument().timeline().hasLayer(sourceLayer),"Alt text copy Undo");currentDocument().redo();require(currentDocument().timeline().hasLayer(copied)&&currentDocument().timeline().resolveSurface(currentDocument().cel().id).source->text->originX==9,"Alt text copy Redo");currentTools().moveAutoSelect=copyAuto;moveHeldKeys_.clear();moveFlashTimer_.stop();
 // Hover modifiers use the same configurable temporary tools and text hit target.
 replaceDocumentForSmoke(Document(64,64));currentView().zoom=2;useTextTool();auto cursorText=newTextToolData(0xff123456);cursorText.text=u"Cursor";cursorText.boxed=true;cursorText.originX=12;cursorText.originY=12;cursorText.boxWidth=20;cursorText.boxHeight=20;auto cursorSurface=rasterizeText(cursorText,12,12,textFonts_->provider());require(currentDocument().beginTextDraft(cursorText,cursorSurface)&&currentDocument().commitTextDraft(),"Text modifier cursor fixture");refresh();
 const auto cursorPoint=canvasDocumentToDisplay({20,20});const auto savedCursorBindings=shortcutBindings_;const auto savedHeld=moveHeldKeys_;const bool savedAlt=brushFeedback_.modifierAlt_,savedCtrl=brushFeedback_.modifierCtrl_,savedShift=selectionShift_,savedEye=eyedropperHeld_;
 auto clearCursorModifiers=[&]{moveHeldKeys_.clear();brushFeedback_.modifierAlt_=brushFeedback_.modifierCtrl_=selectionShift_=false;eyedropperHeld_=false;};clearCursorModifiers();
 require(std::string(cursorAt(cursorPoint))=="move","Unmodified boxed text hover");
 moveHeldKeys_.insert("Alt");brushFeedback_.modifierAlt_=true;eyedropperHeld_=true;require(std::string(cursorAt(cursorPoint))=="copy","Alt text copy cursor precedes temporary sampling and box movement");
 currentDocument().setLayerLocked(true);require(std::string(cursorAt(cursorPoint))!="copy","Locked text is excluded from copy cursor hit");currentDocument().setLayerLocked(false);currentDocument().setLayerVisible(false);require(std::string(cursorAt(cursorPoint))!="copy","Hidden text is excluded from copy cursor hit");currentDocument().setLayerVisible(true);
 clearCursorModifiers();shortcuts::assign(shortcutBindings_,"tool.move.quick","Ctrl+Shift",0);moveHeldKeys_={"Ctrl","Shift"};brushFeedback_.modifierCtrl_=true;selectionShift_=true;const auto edgePoint=canvasDocumentToDisplay({31.9,22});require(std::string(cursorAt(edgePoint))=="move","Configured temporary move cursor overrides text resize hover");
 currentDocument().setLayerLocked(true);require(std::string(cursorAt(edgePoint))=="unavailable","Temporary text move signals no movable selected layer");currentDocument().setLayerLocked(false);
 clearCursorModifiers();require(std::string(cursorAt(edgePoint))=="ew-resize","Releasing temporary move restores text resize cursor");
 shortcutBindings_=savedCursorBindings;moveHeldKeys_=savedHeld;brushFeedback_.modifierAlt_=savedAlt;brushFeedback_.modifierCtrl_=savedCtrl;selectionShift_=savedShift;eyedropperHeld_=savedEye;
 replaceDocumentForSmoke(Document());currentView().zoom=5;refresh();}}

namespace moon::editor {
void Editor::smokeTextRasterization(){smoke_=true;homeOpen_=false;documentOpen_=true;pending_=Pending::None;replaceDocumentForSmoke(Document(32,32));refresh();useTextTool();auto data=newTextToolData(0xff113355);data.text=u"MoonSprite 文字😀";data.boxed=true;data.originX=2;data.originY=3;data.boxWidth=20;data.boxHeight=16;const auto history=currentDocument().historySize();editText(data,{},true);SetEnvironmentVariableW(L"MOONSPRITE_TEXT_RASTER_SMOKE",L"1");try{editText(data,currentDocument().cel().id,false);}catch(...){SetEnvironmentVariableW(L"MOONSPRITE_TEXT_RASTER_SMOKE",nullptr);throw;}SetEnvironmentVariableW(L"MOONSPRITE_TEXT_RASTER_SMOKE",nullptr);if(currentDocument().textDraftActive()||currentDocument().timeline().state().layers.size()!=2||!currentDocument().layer().kind.empty()||currentDocument().cel().text||currentDocument().historySize()!=history+3)throw std::runtime_error("Text dialog stale cancellation restored converted draft");const auto layer=currentDocument().layer().id;currentDocument().undo();if(currentDocument().layer().kind!="text"||!currentDocument().cel().text)throw std::runtime_error("Text conversion menu undo failed");currentDocument().redo();if(currentDocument().layer().id!=layer||!currentDocument().layer().kind.empty()||currentDocument().cel().text)throw std::runtime_error("Text conversion menu redo failed");replaceDocumentForSmoke(Document());refresh();}
}

namespace moon::editor {
// useCanvasSelectionOverlay: a visible selected text box takes precedence over
// a pixel-selection outline. Query only; never create missing animation slots.
bool textBoxGuideVisible(const Document& document){
 if(document.layer().kind!="text"||!selectedTextBoxLayer(document,document.layer().id))return false;const auto* slot=document.timeline().findCel(document.layer().id,document.frame().id);if(!slot)return false;const auto resolved=document.timeline().resolveSurface(slot->id);return resolved.source&&resolved.source->text&&resolved.source->text->boxed;
}
}
