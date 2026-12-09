#include "editor.h"
#include "tool_brush_profiles.h"
#include "legacy_tools.h"
#include "pixel_text_area.h"
#include "interaction_profile.h"
#include "shortcut_input.h"
#include "ui_frame_capture.h"
#include "tool_property_popup.h"
#include "ui/property.h"
namespace moon::editor {
namespace {
// The old brushSizingHeld reads storedSession, before a quick-tool overlay.
struct QuickToolSource final:ui::Property {std::string tool;QuickToolSource():ui::Property("moonsprite.quick-tool-source"){};};
std::shared_ptr<QuickToolSource> quickToolSource(ui::Widget& owner){auto state=std::dynamic_pointer_cast<QuickToolSource>(owner.getProperty("moonsprite.quick-tool-source"));if(!state){state=std::make_shared<QuickToolSource>();owner.setProperty(state);}return state;}
}
bool processTemporaryColumn(Editor&,ui::Message*);
std::string nextShortcutTool(const std::vector<std::string>&,const std::string&);
std::set<std::string> Editor::shortcutHeldParts(const ui::Message& event)const{auto held=moveHeldKeys_;if(!dynamic_cast<const ui::KeyMessage*>(&event)&&!dynamic_cast<const ui::MouseMessage*>(&event))return held;auto sync=[&](const char* part,bool down){if(down)held.insert(part);else held.erase(part);};sync("Ctrl",event.ctrlPressed());sync("Alt",event.altPressed());sync("Shift",event.shiftPressed());sync("Win",event.cmdPressed());return held;}
bool Editor::shortcutInputBlocked()const{auto focus=ui::Manager::getDefault()->getFocus();return shortcutDialogOpen_||pending_!=Pending::None||homeOpen_||!documentOpen_||dynamic_cast<ui::Entry*>(focus)||dynamic_cast<PixelTextArea*>(focus)||(focus&&focus->window()!=window())||(referencePanel_&&referencePanel_->owns(focus));}
void Editor::observeShortcutInputs(ui::Message* msg){if(msg->type()==ui::kFocusLeaveMessage||shortcutInputBlocked()){moveHeldKeys_.clear();shortcutPointerPresses_.clear();spaceHeld_=eyedropperHeld_=paletteSamplingHeld_=false;return;}
 if(dynamic_cast<ui::KeyMessage*>(msg)||dynamic_cast<ui::MouseMessage*>(msg)){
  auto remember=[&](const char* part,bool held){if(held)moveHeldKeys_.insert(part);else moveHeldKeys_.erase(part);};
  remember("Ctrl",msg->ctrlPressed());remember("Alt",msg->altPressed());remember("Shift",msg->shiftPressed());remember("Win",msg->cmdPressed());
 }
 if(auto key=dynamic_cast<ui::KeyMessage*>(msg)){const auto part=shortcuts::keyboardKey(*key);if(msg->type()==ui::kKeyUpMessage)moveHeldKeys_.erase(part);else if(msg->type()==ui::kKeyDownMessage){if(key->scancode()==ui::kKeyEsc)moveHeldKeys_.clear();else if(!part.empty())moveHeldKeys_.insert(part);}}if(auto mouse=dynamic_cast<ui::MouseMessage*>(msg)){const auto part=shortcuts::mouseKey(*mouse);if(part=="MouseMiddle"||part=="MouseBack"||part=="MouseForward"){if(msg->type()==ui::kMouseDownMessage)moveHeldKeys_.insert(part);if(msg->type()==ui::kMouseUpMessage)moveHeldKeys_.erase(part);}}}
void Editor::syncShortcutTools(const ui::Message& event){InteractionScope shortcutScope(11,"shortcut-sync");auto held=shortcutInputBlocked()?std::set<std::string>{}:shortcutHeldParts(event);if(event.type()==ui::kFocusLeaveMessage)held.clear();const auto source=quickToolSource(*this);const auto sizingTool=shortcutTemporaryRestore_&&shortcutTemporaryIdentity_==currentDocument().identity()?source->tool:activeRailTool();bool wheelSizing=false;for(const auto& binding:shortcuts::forId(shortcutBindings_,"brushSizeWheelAdjust"))if(shortcuts::heldPartsMatch(binding,held))wheelSizing=true;if(!wheelSizing||event.type()==ui::kMouseDownMessage)removeProperty("moonsprite.brush-wheel-sizing");bool brushSizing=wheelSizing&&bool(getProperty("moonsprite.brush-wheel-sizing"))&&legacyToolHasBrushSizing(sizingTool);for(const auto& binding:shortcuts::forId(shortcutBindings_,"brushSizeAdjust"))if(shortcuts::heldPartsMatch(binding,held)&&shortcuts::blockedBy(shortcutBindings_,"brushSizeAdjust",binding).empty()&&legacyToolHasBrushSizing(sizingTool))brushSizing=true;const auto quick=brushSizing?std::string{}:shortcuts::quickToolMatch(shortcutBindings_,held,[this](const std::string& id){return shortcutSupported(id);});const bool previousHand=spaceHeld_,previousEye=eyedropperHeld_;spaceHeld_=quick=="tool.hand.quick"&&!marqueeSpaceTarget_;eyedropperHeld_=quick=="tool.eyedropper.quick"||(tabletAssist_.owner==currentDocument().identity()&&tabletAssist_.sampling);if(previousHand!=spaceHeld_||previousEye!=eyedropperHeld_){if(previousEye!=eyedropperHeld_)refresh(RefreshScope::Reference);updateNavigationCursor();invalidateRect(canvasViewport());}paletteSamplingHeld_=false;for(const auto& binding:shortcuts::forId(shortcutBindings_,"addForegroundToPalette"))if(shortcuts::heldPartsMatch(binding,held)&&shortcuts::blockedBy(shortcutBindings_,"addForegroundToPalette",binding).empty())paletteSamplingHeld_=true;
if(brushFeedback_.modifierBrushSize_&&!brushFeedback_.modifierBrushSize_->pressed&&!brushSizing)finishModifierBrushSize();
// Keep the legacy selection/shape Ctrl gestures in their own tool context.
const bool sourceSelection=sizingTool.rfind("selection",0)==0||sizingTool=="lasso"||sizingTool=="polygonLasso"||sizingTool=="magic";
const bool sourceShape=sizingTool.rfind("shape.",0)==0;
const bool blockedEye=quick=="tool.eyedropper.quick"&&sizingTool.rfind("move.",0)==0;
const auto direct=blockedEye||(quick=="tool.move.quick"&&(sourceSelection||sourceShape||sizingTool=="move.move"||currentView().freeTransform))?std::string{}:quick;
if(shortcutTemporaryRestore_&&shortcutTemporaryIdentity_!=currentDocument().identity()){shortcutTemporaryRestore_();shortcutTemporaryRestore_={};shortcutTemporaryId_.clear();}
if(direct==shortcutTemporaryId_)return;if(historyGestureBusy()||moveDragging_||currentDocument().active())return;
flushBrushSizePreferences();
if(shortcutTemporaryRestore_){shortcutTemporaryRestore_();shortcutTemporaryRestore_={};shortcutTemporaryId_.clear();}
if(!direct.empty()){
source->tool=activeRailTool();
const std::array<bool,16> flags{currentTools().airbrushTool,currentTools().smoothTool,currentTools().liquifyTool,currentTools().magicEraserTool,currentTools().sliceMode,currentTools().rotateTool,currentTools().textTool,currentTools().moveTool,currentTools().selectionTool,currentTools().shapeTool,currentTools().eyedropperTool,currentTools().zoomTool,currentTools().gradientTool,currentTools().fillTool,currentTools().handTool,currentTools().eraser};
const auto selectionKind=currentTools().selectionKind;const auto shapeKind=currentTools().shapeKind;
const auto brushOverlay=workspace::beginQuickBrushProfileOverlay(currentTools());
const auto toolOwner=std::weak_ptr<ProjectSession>(activeSession_);const auto toolIdentity=currentDocument().identity();
shortcutTemporaryRestore_=[toolOwner,toolIdentity,flags,selectionKind,shapeKind,brushOverlay]{
 const auto session=toolOwner.lock();if(!session||!session->value||session->value->identity()!=toolIdentity)return;
 auto& tools=session->tools;workspace::restoreQuickBrushProfileOverlay(tools,brushOverlay);
 tools.airbrushTool=flags[0];tools.smoothTool=flags[1];tools.liquifyTool=flags[2];tools.magicEraserTool=flags[3];tools.sliceMode=flags[4];tools.rotateTool=flags[5];tools.textTool=flags[6];tools.moveTool=flags[7];tools.selectionTool=flags[8];tools.shapeTool=flags[9];tools.eyedropperTool=flags[10];tools.zoomTool=flags[11];tools.gradientTool=flags[12];tools.fillTool=flags[13];tools.handTool=flags[14];tools.eraser=flags[15];tools.selectionKind=selectionKind;tools.shapeKind=shapeKind;
};shortcutTemporaryIdentity_=currentDocument().identity();shortcutTemporaryId_=direct;const auto id=direct.substr(0,direct.size()-6);currentTools().rotateTool=currentTools().textTool=currentTools().moveTool=currentTools().selectionTool=currentTools().shapeTool=currentTools().eyedropperTool=currentTools().zoomTool=currentTools().gradientTool=currentTools().fillTool=currentTools().handTool=currentTools().eraser=currentTools().airbrushTool=currentTools().smoothTool=currentTools().liquifyTool=currentTools().magicEraserTool=currentTools().sliceMode=false;
if(id=="tool.pencil"||id=="tool.eraser")currentTools().eraser=id=="tool.eraser";
else if(id=="tool.selection"||id=="tool.selection.ellipse"||id=="lasso"||id=="polygonLasso"||id=="magic"){currentTools().selectionTool=true;currentTools().selectionKind=id=="tool.selection"?0:id=="tool.selection.ellipse"?1:id=="lasso"?2:id=="polygonLasso"?3:4;}
else if(id=="tool.airbrush")currentTools().airbrushTool=true;
else if(id=="tool.smooth")currentTools().smoothTool=true;
else if(id=="tool.liquify")currentTools().liquifyTool=true;
else if(id=="tool.magicEraser"){currentTools().fillTool=true;currentTools().magicEraserTool=true;}
else if(id=="tool.fill")currentTools().fillTool=true;
else if(id=="tool.fill.gradient")currentTools().gradientTool=true;
else if(id=="tool.move")currentTools().moveTool=true;
else if(id=="tool.hand")currentTools().handTool=true;
else if(id=="tool.eyedropper")currentTools().eyedropperTool=true;
else if(id=="tool.zoom")currentTools().zoomTool=true;
else if(id=="tool.slice"){currentTools().moveTool=true;currentTools().sliceMode=true;}
else if(id=="tool.rotate")currentTools().rotateTool=true;
else if(id=="tool.text"){
currentTools().textTool=true;
}
else {currentTools().shapeTool=true;if(id=="tool.shape")currentTools().shapeKind=currentTools().shapeToolKind;else if(id=="tool.line")currentTools().shapeKind=ShapeKind::Line;else if(id=="tool.curve")currentTools().shapeKind=ShapeKind::Curve;else if(id=="tool.shape.polygon")currentTools().shapeKind=ShapeKind::Polygon;else if(id=="tool.shape.freeform")currentTools().shapeKind=ShapeKind::Freeform;else if(id=="tool.shape.rectangleOutline")currentTools().shapeKind=ShapeKind::RectangleOutline;else if(id=="tool.shape.rectangle")currentTools().shapeKind=ShapeKind::Rectangle;else if(id=="tool.shape.ellipseOutline")currentTools().shapeKind=ShapeKind::EllipseOutline;else if(id=="tool.shape.ellipse")currentTools().shapeKind=ShapeKind::Ellipse;}}updateNavigationCursor();refresh(RefreshScope(unsigned(RefreshScope::Tools)|unsigned(RefreshScope::Commands)));invalidateRect(canvasViewport());}
bool Editor::routePointerShortcut(ui::Message* msg){auto mouse=dynamic_cast<ui::MouseMessage*>(msg);if(!mouse)return false;const auto button=int(mouse->button());if(msg->type()==ui::kMouseUpMessage&&shortcutPointerPresses_.erase(button))return true;const bool wheel=msg->type()==ui::kMouseWheelMessage,dbl=msg->type()==ui::kDoubleClickMessage,down=msg->type()==ui::kMouseDownMessage;if(!wheel&&!dbl&&!down)return false;if(shortcutInputBlocked()||hasCapture()||!canvasViewport().contains(mouse->position())||!canvasOwnsPointer(mouse->position()))return false;const auto chord=shortcuts::pointerText(*mouse,dbl,wheel,moveHeldKeys_.count("Space")!=0);if(chord.empty())return false;std::vector<std::string> owners;for(const auto& d:shortcuts::catalog())if(!d.held&&shortcutSupported(d.id)&&shortcuts::matches(shortcutBindings_,d.id,chord))owners.push_back(d.id);if(owners.empty())return false;if(down)shortcutPointerPresses_.insert(button);std::string id=owners.front();if(owners.size()>1&&std::all_of(owners.begin(),owners.end(),[](const auto& value){return shortcuts::find(value)->cycling;})){id=nextShortcutTool(owners,activeRailTool());}dispatchShortcutAction(id);return true;}

void Editor::smokeShortcutInputs(){
 if(std::wstring(GetCommandLineW()).find(L"--tool-popups-only")!=std::wstring::npos){
  smoke_=true;homeOpen_=false;documentOpen_=true;pending_=Pending::None;previewPanelOpen_=false;
  replaceDocumentForSmoke(Document(48,32));fitCanvas();refresh();
  runToolCommand("tool.pencil");
  setProperty(std::make_shared<ui::Property>("moonsprite.verify-brush-shape"));brushShapeMenu();
  {
    ToolPropertyPopup popup(skin_,font_,U"");
    popup.setDisplay(display(),false);
    auto anchor=canvasViewport();
    const bool nativeMenuCheck=std::wstring(GetCommandLineW()).find(L"--native-menu-pointer")!=std::wstring::npos;
    if(nativeMenuCheck){
      popup.useMenuFrame();
      popup.setProperty(std::make_shared<ui::Property>("moonsprite.dialog.fixed-size"));
      for(int y:{2,16}){
        auto* row=new PixelButton(font_,skin_,U"Menu row",[]{});
        row->skinStyle="menu-row";
        popup.place(row,{2,y,68,12});
      }
    }
    popup.setBounds({anchor.x+8,anchor.y+8,72*uiScale,30*uiScale});
    popup.openWindow();
    auto* native=popup.display()->nativeWindow();
    const auto inside=native->pointToScreen(popup.bounds().center());
    const auto outside=native->pointToScreen({popup.bounds().x2()+1,popup.bounds().y});
    bool owns=true;
    for(int y=popup.bounds().y;y<popup.bounds().y2();++y){
      for(int x:{popup.bounds().x,popup.bounds().center().x,popup.bounds().x2()-1}){
        const gfx::Point point(x,y);
        owns=owns&&canvasCursorPopup(*manager(),native->pointToScreen(point))==&popup&&!canvasOwnsPointer(point);
      }
    }
    if(nativeMenuCheck){
      auto hwnd=static_cast<HWND>(native->nativeHandle());
      POINT saved{};
      if(!GetCursorPos(&saved))throw std::runtime_error("Cannot read the native pointer");
      struct RestorePointer {
        POINT point;
        ~RestorePointer(){SetCursorPos(point.x,point.y);}
      } restore{saved};
      const auto canvas=canvasViewport();
      const auto stale=gfx::Point(canvas.x+canvas.w*2/3,canvas.y+canvas.h*2/3);
      const auto staleScreen=native->pointToScreen(stale);
      if(!canvasOwnsPointer(stale))throw std::runtime_error("Native menu cursor check needs an exposed canvas");
      const auto sendMove=[&](gfx::Point screen){
        POINT client{screen.x,screen.y};
        if(!ScreenToClient(hwnd,&client))throw std::runtime_error("Cannot map native test input");
        SendMessageW(hwnd,WM_MOUSEMOVE,0,MAKELPARAM(client.x,client.y));
      };
      const auto frame=popup.bounds();
      HCURSOR menuCursor=nullptr;
      for(const auto point:{gfx::Point(frame.center().x,frame.y+8*uiScale),frame.center(),
                            gfx::Point(frame.center().x,frame.y+20*uiScale),frame.origin(),
                            gfx::Point(frame.x+1,frame.y2()-1),gfx::Point(frame.x2()-1,frame.center().y)}){
        const auto screen=native->pointToScreen(point);
        if(!SetCursorPos(screen.x,screen.y))throw std::runtime_error("Cannot move the native pointer");
        sendMove(screen);
        SendMessageW(hwnd,WM_SETCURSOR,reinterpret_cast<WPARAM>(hwnd),MAKELPARAM(HTCLIENT,WM_MOUSEMOVE));
        if(!menuCursor)menuCursor=GetCursor();
        if(!menuCursor||GetCursor()!=menuCursor)throw std::runtime_error("Native menu edge lost its cursor");
        // The cursor request sees the new position first. A queued older canvas
        // move then updates the LAF position before the application refresh.
        sendMove(staleScreen);
        if(ui::get_mouse_position()!=staleScreen)throw std::runtime_error("Did not place stale canvas input in the native queue");
        refreshCursor_();
        if(GetCursor()!=menuCursor)throw std::runtime_error("Queued canvas movement replaced the visible menu cursor");
      }
      if(!SetCursorPos(staleScreen.x,staleScreen.y))throw std::runtime_error("Cannot leave the menu");
      sendMove(inside);
      if(ui::get_mouse_position()!=inside)throw std::runtime_error("Did not place stale menu input in the native queue");
      refreshCursor_();
      if(GetCursor()==menuCursor)throw std::runtime_error("Queued menu movement hid the canvas cursor after exit");
    }
    const bool clipped=canvasCursorPopup(*manager(),outside)!=&popup;
    ui::MouseMessage click(ui::kMouseUpMessage,os::PointerType::Mouse,ui::kButtonLeft,
                           ui::kKeyNoneModifier,popup.bounds().center());
    click.setDisplay(popup.display());
    click.setFromFilter(true);
    manager()->sendMessage(&click);
    popup.closeWindow(nullptr);
    const auto expected=display()->nativeWindow()->pointFromScreen(inside);
    const bool held=popupClickCursorPoint==expected&&!paintingPointerPlan(expected,"pencil-black").visible;
    popupClickCursorPoint.reset();
    if(!owns||!clipped||!held||canvasCursorPopup(*manager(),inside)==&popup)
      throw std::runtime_error("Tool popup cursor bounds/ownership");
  }
  showInkMenu(-2);showSymmetryMenu();
  if(std::wstring(GetCommandLineW()).find(L"--menus-only")!=std::wstring::npos)return;
  runToolCommand("tool.pencil");
  const auto width=lineStepInput_->bounds().w;
  showPropertyRange(lineStepInput_,1,16);
  if(!propertyRangePopup_||!propertyRangePopup_->isVisible()||propertyRangeSlider_->maximum!=16)
    throw std::runtime_error("Stair range did not open");
  propertyRangeSlider_->changed(1);
  const auto normal=resolveBrushLine({0,0},{13,7},true).second;
  propertyRangeSlider_->changed(2);
  const auto stair=resolveBrushLine({0,0},{13,7},true).second;
  if(normal.x==stair.x&&normal.y==stair.y||stair.x+1!=2*(stair.y+1)||lineStepInput_->bounds().w!=width)
    throw std::runtime_error("Stair input did not change the constrained endpoint at a stable width");
  propertyRangePopup_->closeWindow(nullptr);

  runToolCommand("tool.pencil");currentTools().brushDynamics={};
  showDynamicsOptions();
  manager()->dispatchMessages();
  if(!dynamicsPopup_||!dynamicsPopup_->isVisible())throw std::runtime_error("Pressure settings did not open");
  const auto collapsed=dynamicsPopup_->bounds();
  dynamicsMatrix_[0][0]->Click();
  const auto expanded=dynamicsPopup_->bounds();
  if(expanded.h<=collapsed.h||!expanded.contains(dynamicsFields_[0]->bounds()))
    throw std::runtime_error("Pressure details are outside the expanded panel");
  dynamicsMatrix_[0][0]->Click();
  if(dynamicsPopup_->bounds()!=collapsed)throw std::runtime_error("Pressure panel retained the hidden details space");
  dynamicsPopup_->closeWindow(nullptr);

  useGradientTool();showGradientStopsMenu(true);
  runToolCommand("tool.pencil");currentTools().pencilImageBrush.reset();showBrushDitherPopup();
  return;
 }
 smoke_=true;replaceDocumentForSmoke(Document(8,8));currentTools()=workspace::ToolSessionState{};workspace::initializeBrushToolProfiles(currentTools());documentOpen_=true;homeOpen_=false;pending_=Pending::None;refresh();requestFocus();const auto initial=shortcutBindings_;auto check=[](bool ok,const char* reason){if(!ok)throw std::runtime_error(reason);};auto key=[&](ui::MessageType type,ui::KeyScancode code,ui::KeyModifiers mods=ui::kKeyNoneModifier){ui::KeyMessage event(type,code,mods,0,0);observeShortcutInputs(&event);syncShortcutTools(event);};shortcutBindings_["tool.hand.quick"]={"F6"};shortcutBindings_["tool.eyedropper.quick"]={"F8"};key(ui::kKeyDownMessage,ui::kKeyF6);check(spaceHeld_,"Custom quick hand press");key(ui::kKeyUpMessage,ui::kKeyF6);check(!spaceHeld_,"Custom quick hand release");key(ui::kKeyDownMessage,ui::kKeyAlt,ui::kKeyAltModifier);check(!eyedropperHeld_,"Old Alt eyedropper disabled after remap");key(ui::kKeyDownMessage,ui::kKeyF8);check(eyedropperHeld_,"Custom quick eyedropper press");key(ui::kKeyUpMessage,ui::kKeyF8);check(!eyedropperHeld_,"Custom quick eyedropper release");runShortcutCommand("tool.pencil");shortcutBindings_["tool.eraser.quick"]={"F9"};key(ui::kKeyDownMessage,ui::kKeyF9);check(currentTools().eraser,"Temporary eraser activation");key(ui::kKeyUpMessage,ui::kKeyF9);check(!currentTools().eraser,"Temporary eraser restores pencil");
// Legacy modifier sizing admits both line subtools and rejects unrelated tools.
for(const char* target:{"tool.line","tool.curve","tool.smooth","tool.airbrush","tool.liquify"}){runShortcutCommand(target);check(modifierBrushSupported(),"Expected modifier size tool excluded");}
for(const char* target:{"tool.text","tool.rotate","tool.hand","tool.move","tool.fill","tool.fill.gradient","tool.shape.rectangle"}){runShortcutCommand(target);check(!modifierBrushSupported(),"Unrelated tool admitted modifier brush sizing");}
runShortcutCommand("tool.selection");useSelectionTool(5);selectionPropertiesActive_=true;check(modifierBrushSupported(),"Selection brush size hidden by selection properties");selectionPropertiesActive_=false;runShortcutCommand("tool.pencil");
// Size priority follows the stored source, not the changing effective tool.
for(bool brushSource:{false,true}){
 shortcutBindings_=initial;runShortcutCommand(brushSource?"tool.pencil":"tool.hand");shortcutBindings_[brushSource?"tool.eraser.quick":"tool.pencil.quick"]={"F9"};shortcutBindings_["brushSizeAdjust"]={"F10"};
 key(ui::kKeyDownMessage,ui::kKeyF9);check(activeRailTool()==(brushSource?"eraser":"pencil"),"Sizing priority quick fixture");
 key(ui::kKeyDownMessage,ui::kKeyF10);for(int n=0;n<4;++n){ui::Message idle(ui::kTimerMessage);syncShortcutTools(idle);check(activeRailTool()=="pencil","Sizing priority oscillated between stored and effective tools");}
 key(ui::kKeyUpMessage,ui::kKeyF10);check(activeRailTool()==(brushSource?"eraser":"pencil"),"Quick overlay did not resume after size modifier release");key(ui::kKeyUpMessage,ui::kKeyF9);check(activeRailTool()==(brushSource?"pencil":"hand"),"Sizing priority lost stored source tool");
}
shortcutBindings_=initial;runShortcutCommand("tool.pencil");
// Ctrl is also quick Move. Wheel sizing must edit the source brush and leave zoom alone.
{
 moveHeldKeys_.clear();requestFocus();currentTools().brushProfiles[0].size=8;
 runtimePreferences_.set("editing.brushSizeWheelReversed","false");
 shortcutBindings_["tool.move.quick"]={"Ctrl"};shortcutBindings_["brushSizeWheelAdjust"]={"Ctrl"};
 key(ui::kKeyDownMessage,ui::kKeyLControl,ui::kKeyCtrlModifier);
 check(currentTools().moveTool,"Ctrl quick Move fixture");const auto zoom=currentView().zoom;
 ui::MouseMessage wheel(ui::kMouseWheelMessage,os::PointerType::Mouse,ui::kButtonNone,ui::kKeyCtrlModifier,canvasViewport().center(),gfx::Point(0,-1));
 wheel.setDisplay(display());onProcessMessage(&wheel);
 check(!currentTools().moveTool&&currentView().zoom==zoom,"Brush wheel retained quick Move or changed canvas zoom");
 for(int n=0;n<3;++n){ui::Message idle(ui::kTimerMessage);syncShortcutTools(idle);check(!currentTools().moveTool,"Brush wheel cursor intent lost at idle");}
 key(ui::kKeyUpMessage,ui::kKeyLControl);
 check(!currentTools().moveTool&&currentTools().brushProfiles[0].size==9,"Ctrl wheel failed to resize source brush");
 shortcutBindings_=initial;
}
// Actual quick-tool overlay contract: every direct target, restoration from a
// non-pencil base, focus loss and no document/history mutation.
for(const char* base:{"tool.pencil","tool.airbrush"}){
 for(const char* target:{"tool.pencil","tool.airbrush","tool.magicEraser","tool.eraser","tool.selection","tool.selection.ellipse","lasso","polygonLasso","magic","tool.slice","tool.shape","tool.shape.rectangleOutline","tool.shape.rectangle","tool.shape.ellipseOutline","tool.shape.ellipse","tool.shape.freeform","tool.shape.polygon","tool.line","tool.curve","tool.text","tool.fill","tool.fill.gradient","tool.zoom","tool.rotate","tool.smooth","tool.liquify"}){
  shortcutBindings_=initial;moveHeldKeys_.clear();runShortcutCommand(target);const auto expected=activeRailTool();runShortcutCommand(base);const auto original=activeRailTool();const auto history=currentDocument().historyPosition();const auto pixels=currentDocument().pixels();
  const auto id=std::string(target)+".quick";shortcutBindings_[id]={"F9"};
  key(ui::kKeyDownMessage,ui::kKeyF9);check(activeRailTool()==expected,"Direct quick tool target mismatch");
  key(ui::kKeyUpMessage,ui::kKeyF9);check(activeRailTool()==original,"Direct quick tool release lost base tool");
  key(ui::kKeyDownMessage,ui::kKeyF9);ui::Message leave(ui::kFocusLeaveMessage);observeShortcutInputs(&leave);syncShortcutTools(leave);check(activeRailTool()==original,"Direct quick tool focus loss lost base tool");
  check(currentDocument().historyPosition()==history&&currentDocument().pixels()==pixels,"Quick tool switch changed document");
 }
}
// Legacy generic shape target leaves the independently stored shapeKind intact.
// Native active shapeKind also carries line/curve, so resolve from shapeToolKind.
for(const auto remembered:{ShapeKind::RectangleOutline,ShapeKind::Rectangle,ShapeKind::EllipseOutline,ShapeKind::Ellipse,ShapeKind::Freeform,ShapeKind::Polygon})for(const auto base:{"tool.line","tool.curve"}){
 shortcutBindings_=initial;useShapeTool(remembered);runShortcutCommand(base);const auto original=activeRailTool();const auto originalShape=currentTools().shapeKind;
 shortcutBindings_["tool.shape.quick"]={"F9"};key(ui::kKeyDownMessage,ui::kKeyF9);
 check(currentTools().shapeTool&&currentTools().shapeKind==remembered,"Generic quick shape used active line/curve instead of independent shape memory");
 check(currentTools().shapeToolKind==remembered,"Quick shape overwrote stored shape memory");
 key(ui::kKeyUpMessage,ui::kKeyF9);check(activeRailTool()==original&&currentTools().shapeKind==originalShape&&currentTools().shapeToolKind==remembered,"Quick shape release lost line/curve or shape memory");
}
shortcutBindings_=initial;runShortcutCommand("tool.pencil");
// Compare production pointer dispatch for persistent vs held targets. Release
// the quick key during the drag: the captured tool must finish the same edit.
for(const char* target:{"tool.eraser","tool.smooth","tool.liquify","tool.magicEraser","tool.airbrush","tool.fill","tool.line","tool.curve","tool.shape.rectangle"}){
 std::vector<Pixel> expected;
 for(bool quick:{false,true}){
  cancelStroke();disableFlags(ui::HAS_CAPTURE);shortcutBindings_=initial;moveHeldKeys_.clear();
  std::vector<Pixel> source(16*16);for(int y=3;y<13;++y)for(int x=3;x<13;++x)source[y*16+x]=x%2?0xffcc4422:0xff2288cc;
  if(std::string(target)=="tool.smooth"){std::fill(source.begin(),source.end(),0);source[5*16+5]=source[5*16+6]=0xffc86432;}
  replaceDocumentForSmoke(Document::fromImage(16,16,source,U"Quick tool gesture"));currentDocument().clearTimelineSelection();currentView().rotation={};currentView().freeTransform=false;currentView().drawFromCanvasCenter=false;currentView().drawingAnchor={};
  runShortcutCommand(quick?"tool.pencil":target);currentTools().brushProfiles[0]={std::string(target)=="tool.smooth"?3:1,100,BrushShape::Square};currentTools().brushProfiles[1]={1,100,BrushShape::Square};currentTools().pencilImageBrush.reset();currentTools().smoothBrush={3,100,BrushShape::Square};currentTools().smoothStrength=50;currentTools().smoothAngle=0;currentTools().liquifyOptions={liquify::Mode::Push,4,100,false,0};currentTools().magicEraserContiguous=false;currentTools().wandOptions={};currentTools().fillOptions={};currentTools().shapeRounded=false;currentTools().shapeRatio=false;
  currentTools().airbrushSettings.scatterRadius=3;currentTools().airbrushSettings.density=1;airbrushRandom_.seed(123);ink_=0xffaa1122;paletteFocused_=false;fitCanvas();refresh();requestFocus();
  auto inputKey=[&](ui::MessageType type){ui::KeyMessage event(type,ui::kKeyF9,ui::kKeyNoneModifier,0,0);onProcessMessage(&event);};
  if(quick){shortcutBindings_[std::string(target)+".quick"]={"F9"};inputKey(ui::kKeyDownMessage);}
  const auto tool=activeRailTool();const auto history=currentDocument().historyPosition();
  auto pointer=[&](ui::MessageType type,int x,int y){const auto at=canvasDocumentToDisplay({x+.5,y+.5});ui::MouseMessage event(type,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,at);event.setDisplay(display());onProcessMessage(&event);if(type==ui::kMouseDownMessage)enableFlags(ui::HAS_CAPTURE);};
  pointer(ui::kMouseDownMessage,5,5);
  if(quick){inputKey(ui::kKeyUpMessage);check(activeRailTool()==tool,"Quick key release interrupted captured tool");}
  pointer(ui::kMouseMoveMessage,9,7);pointer(ui::kMouseUpMessage,9,7);disableFlags(ui::HAS_CAPTURE);
  ui::MouseMessage idle(ui::kMouseMoveMessage,os::PointerType::Mouse,ui::kButtonNone,ui::kKeyNoneModifier,canvasViewport().center());syncShortcutTools(idle);
  const auto output=currentDocument().pixels();if(output==source)throw std::runtime_error(std::string("Quick gesture produced no edit: ")+target+(quick?" quick":" persistent")+" rail="+activeRailTool());check(currentDocument().historyPosition()==history+1,"Quick gesture must commit exactly once");
  if(quick){check(output==expected,"Quick gesture pixels differ from persistent tool");check(activeRailTool()=="pencil","Quick gesture did not restore pencil after release");}else expected=output;
  currentDocument().undo();check(currentDocument().pixels()==source,"Quick gesture Undo differs");currentDocument().redo();check(currentDocument().pixels()==output,"Quick gesture Redo differs");
 }
}
// Local hover sizing commits on input, but programmatic tool/session changes
// discard it before caches or another document can observe the preview.
const auto previewMode=runtimePreferences_.get("cursor.brushPreviewMode.Select");runtimePreferences_.set("cursor.brushPreviewMode.Select","1");
for(const char* target:{"tool.pencil","tool.eraser","tool.line","tool.curve","tool.smooth","tool.liquify"}){
 runShortcutCommand(target);auto size=[&]()->int{return currentTools().smoothTool?currentTools().smoothBrush.size:currentTools().liquifyTool?currentTools().liquifyOptions.radius:currentTools().brushProfiles[currentTools().eraser?1:0].size;};const int before=size(),next=before==64?63:before+1;
 brushFeedback_.modifierBrushSize_=ModifierBrushSize{canvasViewport().center(),before};setModifierBrushSize(next);check(size()==next&&brushFeedback_.brushPreferencesPending_,"Local size preview not visible/deferred");runToolCommand("tool.hand");runToolCommand(target);check(size()==before&&!brushFeedback_.modifierBrushSize_&&!brushFeedback_.brushPreferencesPending_,"Programmatic tool change committed local size preview");
 brushFeedback_.modifierBrushSize_=ModifierBrushSize{canvasViewport().center(),before};setModifierBrushSize(next);ui::KeyMessage release(ui::kKeyUpMessage,ui::kKeyF12,ui::kKeyNoneModifier,0,0);observeModifierRelease(&release);check(size()==next&&!brushFeedback_.modifierBrushSize_&&!brushFeedback_.brushPreferencesPending_,"Key release failed to commit local size before gesture cleanup");
}
runShortcutCommand("tool.pencil");{const int before=currentTools().brushProfiles[0].size,next=before==64?63:before+1;brushFeedback_.modifierBrushSize_=ModifierBrushSize{canvasViewport().center(),before};setModifierBrushSize(next);ui::Message leave(ui::kMouseLeaveMessage);onProcessMessage(&leave);check(currentTools().brushProfiles[0].size==next&&!brushFeedback_.modifierBrushSize_&&!brushFeedback_.brushPreferencesPending_,"Canvas leave did not commit local size preview");}
runShortcutCommand("tool.pencil");const auto sourceOwner=activeSession_;const int oldSize=currentTools().brushProfiles[0].size;brushFeedback_.modifierBrushSize_=ModifierBrushSize{canvasViewport().center(),oldSize};setModifierBrushSize(oldSize==64?63:oldSize+1);addProject(Document(8,8));check(sourceOwner->tools.brushProfiles[0].size==oldSize&&!brushFeedback_.modifierBrushSize_&&!brushFeedback_.brushPreferencesPending_,"Local size preview crossed active session identity");
runtimePreferences_.set("cursor.brushPreviewMode.Select",previewMode);shortcutBindings_=initial;moveHeldKeys_.clear();runShortcutCommand("tool.pencil");
// A held overlay follows the active stage without changing either stored tool.
ensureProjects();const auto firstProject=activeProject_;const auto firstOwner=activeSession_;
addProject(Document(8,8));const auto secondProject=activeProject_;runShortcutCommand("tool.smooth");const auto secondOwner=activeSession_;
activateProject(firstProject);runShortcutCommand("tool.airbrush");shortcutBindings_=initial;shortcutBindings_["tool.eraser.quick"]={"F9"};
key(ui::kKeyDownMessage,ui::kKeyF9);check(currentTools().eraser,"Cross-project quick eraser fixture");
activateProject(secondProject);ui::KeyMessage held(ui::kKeyDownMessage,ui::kKeyF9,ui::kKeyNoneModifier,0,0);syncShortcutTools(held);
check(firstOwner->tools.airbrushTool&&!firstOwner->tools.eraser,"Quick restore must target original project");
check(currentTools().eraser&&!currentTools().smoothTool,"Held quick target must overlay new project");
key(ui::kKeyUpMessage,ui::kKeyF9);check(currentTools().smoothTool&&!currentTools().airbrushTool&&!currentTools().eraser,"Quick release must preserve destination tool");
activateProject(firstProject);check(currentTools().airbrushTool&&!currentTools().smoothTool&&!currentTools().eraser,"Returning project must retain stored base tool");
check(!firstOwner->value->strokeActive()&&!secondOwner->value->strokeActive(),"Quick project switch left a stroke");
shortcutBindings_=initial;moveHeldKeys_.clear();runShortcutCommand("tool.pencil");
replaceDocumentForSmoke(Document(8,8));fitCanvas();refresh();requestFocus();
shortcutBindings_["undo"].clear();shortcuts::assign(shortcutBindings_,"undo","WheelUp");currentDocument().beginStroke({0,0},0xff123456);currentDocument().commitStroke();const auto at=canvasViewport().center();ui::MouseMessage wheel(ui::kMouseWheelMessage,os::PointerType::Mouse,ui::kButtonNone,ui::kKeyNoneModifier,at,gfx::Point(0,-1));check(routePointerShortcut(&wheel)&&!currentDocument().canUndo(),"Actual custom wheel undo");currentDocument().redo();shortcuts::assign(shortcutBindings_,"undo","MouseRight");ui::MouseMessage down(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonRight,ui::kKeyNoneModifier,at);ui::MouseMessage up(ui::kMouseUpMessage,os::PointerType::Mouse,ui::kButtonRight,ui::kKeyNoneModifier,at);check(routePointerShortcut(&down)&&!currentDocument().canUndo(),"Actual custom mouse undo");check(routePointerShortcut(&up)&&shortcutPointerPresses_.empty(),"Mouse shortcut release paired");
currentDocument().redo();currentDocument().beginStroke({1,1},0xffabcdef);
check(routePointerShortcut(&down)&&historyCommands_.next()&&historyCommands_.next()->document==currentDocument().identity()&&deferredShortcuts_.empty(),"Pointer history bypassed unified gesture queue");routePointerShortcut(&up);
currentDocument().cancelStroke();applyDeferredHistoryPosition();check(!currentDocument().canUndo()&&!historyCommands_.pending(),"Pointer undo did not settle after gesture");
currentDocument().redo();currentDocument().beginStroke({1,1},0xffabcdef);routePointerShortcut(&down);routePointerShortcut(&up);currentDocument().cancelStroke();replaceDocumentForSmoke(Document(8,8));applyDeferredHistoryPosition();check(!historyCommands_.pending()&&!currentDocument().canUndo(),"Pointer history crossed document identity");
shortcutBindings_=initial;moveHeldKeys_.clear();spaceHeld_=eyedropperHeld_=paletteSamplingHeld_=false;shortcutTemporaryId_.clear();shortcutTemporaryRestore_={};
  // A queued focus event must not reopen an old field's flyout after focus
  // moved elsewhere. Real focus still invokes the shared callback exactly once.
  {auto entry=std::make_unique<PixelEntry>(font_,skin_);addChild(entry.get());entry->setBounds(toDisplay({20,100,80,textControlHeight}));
   int entered=0;entry->focus=[&]{++entered;};entry->requestFocus();manager()->dispatchMessages();check(entered==1,"Live entry focus callback missing");
   requestFocus();manager()->dispatchMessages();ui::FocusMessage stale(ui::kFocusEnterMessage,this,entry.get());entry->onProcessMessage(&stale);check(entered==1,"Stale entry focus reopened a flyout");
  }
   // Legacy canvas keyboard input scales Paint arrows by the grid dimensions.
 replaceDocumentForSmoke(Document(8,9));currentDocument().beginStroke({0,0},0xff123456);currentDocument().commitStroke();check(currentDocument().convertLayerToTilemap(2,3,U"Arrow cells"),"Paint arrow fixture");currentDocument().setTilemapMode(tiles::Mode::Paint);currentDocument().previewSelection(SelectionMask{0,0,2,3,{}});currentDocument().clearTimelineSelection();currentView().frameSelection=false;currentView().freeTransform=false;paletteFocused_=false;runShortcutCommand("tool.selection");refresh();requestFocus();const auto refs=currentDocument().cel().tilemap->cells;const auto source=currentDocument().timeline().state().tilesets.front().pixels;const auto pixels=currentDocument().canvasPixels();const auto history=currentDocument().historyPosition();
 auto arrow=[&](ui::KeyScancode code){ui::KeyMessage event(ui::kKeyDownMessage,code,ui::kKeyNoneModifier,0,0);check(onProcessMessage(&event),"Paint arrow input routed");};
 arrow(ui::kKeyRight);check(currentDocument().selection()&&currentDocument().selection()->x==2&&currentDocument().cel().tilemap->cells[1]==refs[0]&&!currentDocument().cel().tilemap->cells[0]&&currentDocument().historyPosition()==history+1,"Right arrow moves one non-square tile and records one history");currentDocument().undo();check(currentDocument().canvasPixels()==pixels&&currentDocument().cel().tilemap->cells==refs&&currentDocument().selection()->x==0,"Paint arrow Undo restores refs pixels and selection");currentDocument().redo();check(currentDocument().selection()->x==2,"Paint arrow Redo restores destination");arrow(ui::kKeyDown);check(currentDocument().selection()->y==3&&currentDocument().cel().tilemap->cells[5]==refs[0],"Down arrow uses tile height");arrow(ui::kKeyLeft);check(currentDocument().selection()->x==0&&currentDocument().cel().tilemap->cells[4]==refs[0],"Left arrow uses complete negative tile step");arrow(ui::kKeyUp);check(currentDocument().selection()->y==0&&currentDocument().cel().tilemap->cells==refs&&currentDocument().canvasPixels()==pixels,"Up arrow returns exact source references");const auto edge=currentDocument().historyPosition();arrow(ui::kKeyLeft);arrow(ui::kKeyUp);check(currentDocument().historyPosition()==edge&&currentDocument().cel().tilemap->cells==refs,"Outward arrows at grid edge are no-op");currentView().freeTransform=true;arrow(ui::kKeyRight);check(currentDocument().historyPosition()==edge,"Paint free transform keeps arrow movement blocked");currentView().freeTransform=false;check(currentDocument().timeline().state().tilesets.front().pixels==source,"Paint arrows never alter tileset pixels");
 // Legacy text arrows move the resolved active Cel, leaving pixel selection intact.
 replaceDocumentForSmoke(Document(32,32));TextCelData text;text.text=u"Arrow";text.originX=3;text.originY=4;text.boxed=true;text.boxWidth=8;text.boxHeight=10;text.transforms.push_back({{3,4,8,10},{5,6,8,10},0,{}});timeline::Surface textSurface;textSurface.width=2;textSurface.height=2;textSurface.offsetX=3;textSurface.offsetY=4;textSurface.pixels={0xff123456,0,0,0xffabcdef};check(currentDocument().beginTextDraft(text,textSurface)&&currentDocument().commitTextDraft(),"Text arrow fixture");currentDocument().addLinkedFrame();const auto textFrame=currentDocument().frame().id;const auto owner=currentDocument().timeline().resolveSurface(currentDocument().cel().id).source->id;currentDocument().previewSelection(SelectionMask{10,11,2,2,{}});currentDocument().clearTimelineSelection();useTextTool();refresh();requestFocus();const auto textHistory=currentDocument().historyPosition();
 auto textAt=[&](int x,int y){const auto r=currentDocument().timeline().resolveSurface(currentDocument().cel().id);return r.source&&r.source->id==owner&&r.source->text&&r.surface->offsetX==x&&r.surface->offsetY==y&&r.source->text->originX==x&&r.source->text->originY==y&&r.source->text->transforms[0].source.x==x&&r.source->text->transforms[0].target.x==x+2&&r.surface->pixels==textSurface.pixels;};
 arrow(ui::kKeyRight);check(textAt(4,4)&&currentDocument().historyPosition()==textHistory+1&&currentDocument().selection()->x==10&&currentDocument().selection()->y==11&&currentDocument().frame().id==textFrame,"Text arrow updates linked owner metadata without moving selection or navigating frames");currentDocument().undo();check(textAt(3,4),"Text arrow Undo restores owner and transforms");currentDocument().redo();check(textAt(4,4),"Text arrow Redo restores owner and transforms");arrow(ui::kKeyDown);arrow(ui::kKeyLeft);arrow(ui::kKeyUp);check(textAt(3,4),"Text four directions return exact pixels and metadata");
 currentDocument().setLayerLocked(true);const auto lockedHistory=currentDocument().historyPosition();arrow(ui::kKeyRight);check(textAt(3,4)&&currentDocument().historyPosition()==lockedHistory,"Locked text arrows do not create history");currentDocument().setLayerLocked(false);currentDocument().setLayerVisible(false);arrow(ui::kKeyRight);check(textAt(4,4),"Legacy text nudge remains available for hidden layers");currentDocument().setLayerVisible(true);
 currentDocument().deselectPixels();refresh();requestFocus();arrow(ui::kKeyLeft);check(textAt(3,4)&&!currentDocument().selection(),"Text arrows work without a selection");
 const auto firstFrame=currentDocument().timeline().state().frames.front().id;currentDocument().selectFrame(firstFrame);currentDocument().undo();check(currentDocument().frame().id==textFrame&&textAt(4,4),"Text nudge Undo restores active animation context");currentDocument().redo();check(textAt(3,4),"Text context Redo");
 refresh();requestFocus();ui::KeyMessage shifted(ui::kKeyDownMessage,ui::kKeyRight,ui::kKeyShiftModifier,0,0);onProcessMessage(&shifted);check(textAt(4,4),"Shift text arrow remains one pixel");
 if(!frameCells_.empty()&&frameCells_.front()->isVisible()){frameCells_.front()->requestFocus();arrow(ui::kKeyLeft);check(textAt(3,4)&&currentDocument().frame().id==textFrame,"Text nudge takes priority over focused timeline navigation");}requestFocus();
 check(menuCommands_.invoke("centerContentHorizontal")&&textAt(12,4),"Text horizontal center uses editable box instead of glyph pixels");check(menuCommands_.invoke("centerContentVertical")&&textAt(12,11),"Text vertical center moves origin and transforms together");const auto centeredHistory=currentDocument().historyPosition();menuCommands_.invoke("centerContentBoth");check(currentDocument().historyPosition()==centeredHistory,"Already centered text creates no history");currentDocument().undo();currentDocument().undo();check(textAt(3,4),"Text center Undo restores position and metadata");
 text.boxed=false;check(currentDocument().beginTextDraft(text,textSurface,currentDocument().cel().id)&&currentDocument().commitTextDraft(),"Unboxed text center fixture");check(menuCommands_.invoke("centerContentBoth")&&textAt(15,15),"Unboxed text centers opaque glyph bounds");currentDocument().undo();check(textAt(3,4),"Unboxed center Undo");currentDocument().redo();check(textAt(15,15),"Unboxed center Redo");


 // Shared tool bindings use current tool state, never stale shortcut history.
 cancelStroke();replaceDocumentForSmoke(Document(8,8));currentDocument().clearTimelineSelection();homeOpen_=false;documentOpen_=true;refresh();requestFocus();
 const auto cyclePixels=currentDocument().pixels();const auto cycleHistory=currentDocument().historyPosition();
 for(const auto& family:std::vector<std::vector<std::string>>{{"tool.pencil","tool.eraser","tool.airbrush"},{"tool.selection","tool.selection.ellipse","lasso","polygonLasso","magic"},{"tool.shape.rectangleOutline","tool.shape.rectangle","tool.shape.ellipseOutline","tool.shape.ellipse","tool.shape.polygon","tool.shape.freeform"},{"tool.line","tool.curve"},{"tool.fill","tool.fill.gradient"},{"tool.move","tool.slice"}}){
  // Catalog ordering, not assignment ordering, controls shared tool keys.
  std::vector<std::string> ordered;for(const auto& def:shortcuts::catalog())if(std::find(family.begin(),family.end(),def.id)!=family.end())ordered.push_back(def.id);
  for(bool pointer:{false,true}){
   shortcutBindings_=initial;for(const auto& id:family)shortcutBindings_[id]={pointer?"WheelUp":"F7"};
   auto sendCycle=[&](int repeat=0){requestFocus();if(pointer){ui::MouseMessage wheel(ui::kMouseWheelMessage,os::PointerType::Mouse,ui::kButtonNone,ui::kKeyNoneModifier,canvasViewport().center(),gfx::Point(0,-1));wheel.setDisplay(display());check(routePointerShortcut(&wheel),"Pointer tool cycle not routed");}else{ui::KeyMessage event(ui::kKeyDownMessage,ui::kKeyF7,ui::kKeyNoneModifier,0,repeat);check(routeShortcutMessage(&event)==1,"Keyboard tool cycle not routed");}};
   for(std::size_t n=0;n<ordered.size();++n){
    runToolCommand(ordered[n]);sendCycle();const auto actual=activeRailTool();runToolCommand(ordered[(n+1)%ordered.size()]);check(actual==activeRailTool(),"Shared tool binding did not cycle from current rail state");
    if(!pointer){sendCycle(1);check(actual==activeRailTool(),"Repeated shared tool binding switched tool");}
   }
   runToolCommand("tool.zoom");sendCycle();const auto actual=activeRailTool();runToolCommand(ordered.front());check(actual==activeRailTool(),"Unrelated tool must start first catalog candidate");
  }
 }
 shortcutBindings_=initial;moveHeldKeys_.clear();runToolCommand("tool.pencil");check(currentDocument().pixels()==cyclePixels&&currentDocument().historyPosition()==cycleHistory,"Tool cycling changed artwork history");

 // Brush parameter shortcuts select the owning tool profile and preserve ink.
 auto brushKey=[&](const char* id,int repeat=0){shortcutBindings_=initial;shortcuts::assign(shortcutBindings_,id,"F8");requestFocus();ui::KeyMessage event(ui::kKeyDownMessage,ui::kKeyF8,ui::kKeyNoneModifier,0,repeat);check(routeShortcutMessage(&event)==1,"Brush shortcut route");};
 for(const char* tool:{"tool.pencil","tool.eraser","tool.smooth"}){
  runToolCommand(tool);currentTools().brushProfiles[0]={7,63,BrushShape::Line};currentTools().brushProfiles[1]={9,47,BrushShape::Square};currentTools().smoothBrush={5,100,BrushShape::Round};
  currentTools().brushProfiles[0].dither=true;currentTools().brushProfiles[0].ditherStage=3;currentTools().brushProfiles[1].dither=true;
  for(const auto& command:std::vector<std::pair<const char*,BrushShape>>{{"brushShapeRound",BrushShape::Round},{"brushShapeSquare",BrushShape::Square},{"brushShapeLine",BrushShape::Line}}){
   PatternBrush stamp;stamp.width=stamp.height=2;stamp.coverage={255,0,0,255};stamp.intrinsicSize=true;currentTools().pencilImageBrush=stamp;currentTools().pencilImageBrushId="test-owned-stamp";currentTools().temporaryBrushActive=true;currentTools().fillPattern.texture=FillTexture::Wood;
   const auto pencilShape=currentTools().brushProfiles[0].shape,eraserShape=currentTools().brushProfiles[1].shape;
   brushKey(command.first);check(!currentTools().pencilImageBrush&&currentTools().pencilImageBrushId.empty()&&!currentTools().temporaryBrushActive&&currentTools().fillPattern.texture==FillTexture::Solid,"Shape shortcut must exit image and texture");
   if(currentTools().smoothTool){check(currentTools().smoothBrush.shape==command.second&&currentTools().brushProfiles[0].shape==pencilShape&&currentTools().brushProfiles[1].shape==eraserShape,"Smooth shape shortcut changed another profile");}
   else check(currentTools().brushProfiles[currentTools().eraser?1:0].shape==command.second,"Brush shape wrong target");
   check(currentTools().brushProfiles[0].size==7&&currentTools().brushProfiles[0].opacity==63&&currentTools().brushProfiles[0].dither&&currentTools().brushProfiles[0].ditherStage==3&&currentTools().brushProfiles[1].size==9&&currentTools().brushProfiles[1].opacity==47&&currentTools().brushProfiles[1].dither,"Shape shortcut changed size opacity or dither");
  }
 }
 for(const char* tool:{"tool.pencil","tool.eraser","tool.smooth","tool.airbrush","tool.liquify","tool.shape.rectangle"}){
  runToolCommand(tool);currentTools().pencilImageBrush.reset();currentTools().brushProfiles[0].size=7;currentTools().brushProfiles[1].size=9;currentTools().smoothBrush.size=5;currentTools().airbrushSettings.scatterRadius=11;currentTools().liquifyOptions.radius=13;
  auto size=[&]()->int&{return currentTools().smoothTool?currentTools().smoothBrush.size:currentTools().airbrushTool?currentTools().airbrushSettings.scatterRadius:currentTools().liquifyTool?currentTools().liquifyOptions.radius:currentTools().brushProfiles[currentTools().eraser?1:0].size;};
  const auto startSize=size();brushKey("brushSizeIncrease");check(size()==startSize+1,"Size increase target");brushKey("brushSizeIncrease",1);check(size()==startSize+2,"Size shortcut must allow repeat");brushKey("brushSizeDecrease");check(size()==startSize+1,"Size decrease target");size()=64;brushKey("brushSizeIncrease");check(size()==64,"Size upper clamp");size()=1;brushKey("brushSizeDecrease");check(size()==1,"Size lower clamp");
  PatternBrush stamp;stamp.width=stamp.height=2;stamp.coverage={255,0,0,255};stamp.intrinsicSize=true;currentTools().pencilImageBrush=stamp;size()=7;brushKey("brushSizeIncrease");const bool intrinsicAllowed=currentTools().smoothTool||currentTools().airbrushTool||currentTools().liquifyTool||currentTools().shapeTool;check(size()==(intrinsicAllowed?8:7),"Intrinsic image size shortcut boundary");
 }
 currentTools().pencilImageBrush.reset();currentTools().pencilImageBrushId.clear();shortcutBindings_=initial;runToolCommand("tool.pencil");check(currentDocument().pixels()==cyclePixels&&currentDocument().historyPosition()==cycleHistory,"Brush parameter shortcuts changed artwork/history");
 setProperty(std::make_shared<ui::Property>("moonsprite.verify-brush-shape"));brushShapeMenu();
 useFillTool();refresh();showFillTexturePopup(true);runToolCommand("tool.pencil");
 // Actual remapped layer flag commands, mixed values and legacy edit order.
 cancelStroke();replaceDocumentForSmoke(Document(8,8));currentDocument().clearTimelineSelection();
 const auto low=currentDocument().layer().id;currentDocument().addLayer();const auto high=currentDocument().layer().id;
 currentDocument().setLayerVisible(false);currentDocument().setLayerLocked(true);
 currentDocument().restoreTimelineRowSelection({low,high},{});const auto active=currentDocument().layer().id;
 auto flagKey=[&](const char* id,int repeat=0){shortcutBindings_=initial;shortcuts::assign(shortcutBindings_,id,"F8");refresh();requestFocus();ui::KeyMessage event(ui::kKeyDownMessage,ui::kKeyF8,ui::kKeyNoneModifier,0,repeat);check(routeShortcutMessage(&event)==1,"Layer flag shortcut route");};
 auto layerFlag=[&](const std::string& id,bool visibility){const auto& layers=currentDocument().timeline().state().layers;const auto at=std::find_if(layers.begin(),layers.end(),[&](const auto& layer){return layer.id==id;});return visibility?at->visible:at->locked;};
 auto h=currentDocument().historyPosition();flagKey("toggleSelectedLayerVisibility");check(!layerFlag(low,true)&&layerFlag(high,true)&&currentDocument().historyPosition()==h+2,"Visibility shortcut inverts mixed targets independently");check(currentDocument().layer().id==active&&currentDocument().selectedDirectLayerIds()==std::vector<std::string>({low,high}),"Flag shortcut changed active layer or selection");
 flagKey("toggleSelectedLayerVisibility",1);check(currentDocument().historyPosition()==h+2,"Repeated flag shortcut changed state");currentDocument().undo();check(!layerFlag(low,true)&&!layerFlag(high,true),"Visibility Undo order differs");currentDocument().undo();check(layerFlag(low,true)&&!layerFlag(high,true),"Visibility Undo source");currentDocument().redo();currentDocument().redo();
 h=currentDocument().historyPosition();flagKey("toggleSelectedLayerLock");check(layerFlag(low,false)&&!layerFlag(high,false)&&currentDocument().historyPosition()==h+2,"Lock shortcut inverts mixed targets independently");currentDocument().undo();currentDocument().undo();check(!layerFlag(low,false)&&layerFlag(high,false),"Lock Undo source");
 currentDocument().selectTimelineLayer(high);currentDocument().setLayerVisible(false);check(currentDocument().createLayerGroup(),"Layer flag group fixture");const auto group=*currentDocument().selectedGroupId();currentDocument().setGroupVisible(group,false);currentDocument().setGroupLocked(group,true);currentDocument().restoreTimelineRowSelection({high},{});
 flagKey("toggleSelectedLayerVisibility");check(layerFlag(high,true)&&currentDocument().findGroup(group)->visible,"Showing hidden layer must reveal hidden ancestor");currentDocument().undo();check(!layerFlag(high,true)&&!currentDocument().findGroup(group)->visible,"Visibility Undo restores hidden ancestor");
 flagKey("toggleSelectedLayerLock");check(!layerFlag(high,false)&&currentDocument().findGroup(group)->locked,"Shortcut unlocking child must retain ancestor lock");currentDocument().undo();check(layerFlag(high,false)&&currentDocument().findGroup(group)->locked,"Lock Undo restores child without changing ancestor");
 currentDocument().restoreTimelineRowSelection({}, {group});const auto fallback=currentDocument().layer().id;const bool beforeLayer=layerFlag(fallback,false),beforeGroup=currentDocument().findGroup(group)->locked;h=currentDocument().historyPosition();flagKey("toggleSelectedLayerLock");check(layerFlag(fallback,false)!=beforeLayer&&currentDocument().findGroup(group)->locked!=beforeGroup&&currentDocument().historyPosition()==h+2,"Group-only selection must include active-layer fallback");currentDocument().undo();currentDocument().undo();check(layerFlag(fallback,false)==beforeLayer&&currentDocument().findGroup(group)->locked==beforeGroup,"Group and fallback Undo");
 shortcutBindings_=initial;moveHeldKeys_.clear();

 // Missing global commands reuse production actions and remapped key routing.
 cancelStroke();replaceDocumentForSmoke(Document::fromImage(2,1,{0xff123456,0xffabcdef},U"Global shortcut"));currentDocument().clearTimelineSelection();currentDocument().markSaved();refresh();requestFocus();
 auto globalKey=[&](const char* id,int repeat=0){shortcutBindings_=initial;shortcuts::assign(shortcutBindings_,id,"F8");requestFocus();ui::KeyMessage event(ui::kKeyDownMessage,ui::kKeyF8,ui::kKeyNoneModifier,0,repeat);check(shortcutSupported(id)&&routeShortcutMessage(&event)==1,"Global shortcut route");};
 const auto globalPixels=currentDocument().pixels();const auto globalHistory=currentDocument().historyPosition();const auto globalIdentity=currentDocument().identity();
 setSharedColor(0x80112233,false);setSharedColor(0xffabcdef,true);globalKey("swapForegroundBackground");check(currentDocument().palette().primary==0xffabcdef&&currentDocument().palette().secondary==0x80112233&&ink_==0xffabcdef,"Swap shortcut roles");globalKey("swapForegroundBackground",1);check(currentDocument().palette().primary==0xffabcdef,"Repeated swap shortcut");globalKey("swapForegroundBackground");check(currentDocument().palette().primary==0x80112233&&currentDocument().historyPosition()==globalHistory&&currentDocument().pixels()==globalPixels&&!currentDocument().dirty(),"Swap shortcut changed artwork");
 globalKey("openHome");check(homeOpen_&&currentDocument().identity()==globalIdentity,"Home shortcut changed document");globalKey("swapForegroundBackground");check(currentDocument().palette().primary==0xffabcdef&&homeOpen_,"Swap shortcut on home");globalKey("convertColorMode");check(currentDocument().colorMode()==color_mode::Mode::Rgba&&currentDocument().historyPosition()==globalHistory,"Mode shortcut must ignore home");showHome(false);
 for(const auto mode:{color_mode::Mode::Indexed,color_mode::Mode::Grayscale,color_mode::Mode::Rgba}){const auto before=currentDocument().colorMode();globalKey("convertColorMode");check(currentDocument().colorMode()==mode,"Mode cycle order");const auto converted=currentDocument().canvasPixels();const auto at=currentDocument().historyPosition();globalKey("convertColorMode",1);check(currentDocument().colorMode()==mode&&currentDocument().historyPosition()==at,"Repeated mode shortcut");currentDocument().undo();check(currentDocument().colorMode()==before,"Mode shortcut Undo");currentDocument().redo();check(currentDocument().colorMode()==mode&&currentDocument().canvasPixels()==converted,"Mode shortcut Redo");}
 for(const auto& command:std::vector<std::pair<const char*,color_mode::Mode>>{{"convertColorModeIndexed",color_mode::Mode::Indexed},{"convertColorModeGrayscale",color_mode::Mode::Grayscale},{"convertColorModeRgba",color_mode::Mode::Rgba}}){globalKey(command.first);check(currentDocument().colorMode()==command.second,"Explicit mode shortcut route");}
 shortcutBindings_=initial;moveHeldKeys_.clear();

 // Six temporary panels reuse native controls and restore their durable layout.
 showHome(false);replaceDocumentForSmoke(Document(8,8));currentDocument().clearTimelineSelection();
 for(int column:{0,1,2,3,11,12})dockColumn(column,panels::Dock::Right);
 const auto popupWorkspace=captureWorkspacePreset();const auto popupPixels=currentDocument().pixels();const auto popupHistory=currentDocument().historyPosition();
 const char* popupCommands[]={"popupPalettePanel","popupColorPanel","popupLayersPanel","popupPreviewPanel","popupTilesetPanel","popupBrushLibraryPanel"};const int popupColumns[]={0,1,2,3,11,12};
 for(int n=0;n<6;++n){
  globalKey(popupCommands[n]);check(getProperty("moonsprite.temporary-column-active")&&columnFloating(popupColumns[n])&&columnShown(popupColumns[n]),"Temporary panel not shown");check(captureWorkspacePreset()==popupWorkspace,"Temporary panel changed captured workspace");
  manager()->invalidate();manager()->flushRedraw();manager()->dispatchMessages();manager()->flipAllDisplays();writeSmokeFrame(display()->nativeSurface().get(),assets_.parent_path()/("popup-column-"+std::to_string(popupColumns[n])+".bmp"));
  globalKey(popupCommands[n],1);check(getProperty("moonsprite.temporary-column-active")!=nullptr,"Repeated popup command closed panel");
  globalKey(popupCommands[n]);check(!getProperty("moonsprite.temporary-column-active")&&captureWorkspacePreset()==popupWorkspace,"Popup toggle did not restore dock layout");
 }
 globalKey("popupPalettePanel");globalKey("popupColorPanel");check(columnFloating(1)&&!columnFloating(0),"Popup replacement left old column floating");
 auto popupEscape=new ui::KeyMessage(ui::kKeyDownMessage,ui::kKeyEsc,ui::kKeyNoneModifier,0,0);popupEscape->setRecipient(this);popupEscape->setDisplay(display());manager()->enqueueMessage(popupEscape);manager()->dispatchMessages();
 check(!getProperty("moonsprite.temporary-column-active"),"Popup Escape did not close");check(captureWorkspacePreset()==popupWorkspace,"Popup Escape layout differs");
 globalKey("popupPalettePanel");auto outside=new ui::MouseMessage(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,bounds().origin());outside->setDisplay(display());outside->setRecipient(this);manager()->enqueueMessage(outside);manager()->dispatchMessages();check(!getProperty("moonsprite.temporary-column-active")&&captureWorkspacePreset()==popupWorkspace,"Popup outside-click restore");
 globalKey("popupLayersPanel");auto blur=new ui::FocusMessage(ui::kFocusLeaveMessage,this,nullptr);blur->setRecipient(this);manager()->enqueueMessage(blur);manager()->dispatchMessages();check(!getProperty("moonsprite.temporary-column-active")&&captureWorkspacePreset()==popupWorkspace,"Popup blur restore");
 // Existing native move/resize geometry and independent disk settings.
 const auto popupTestRoot=assets_.parent_path()/"popup-panel-test-owned"/std::to_string(GetTickCount64());std::filesystem::create_directories(popupTestRoot);std::ofstream(popupTestRoot/"test-owned.marker")<<"popup";
 const auto oldRecentOverride=recentSettingsOverride_;recentSettingsOverride_=popupTestRoot;removeProperty("moonsprite.temporary-column");
 const auto sizeFile=popupTestRoot/"popup-panel-sizes.txt";
 auto readPopupSizes=[&]{std::ifstream input(sizeFile,std::ios::binary);return std::string(std::istreambuf_iterator<char>(input),{});};
 globalKey("popupPalettePanel");
 auto startRect=columnGeometry(uiLogical(bounds())).panel[0];
 auto dragPopup=[&](int edges,gfx::Point delta){const auto r=columnGeometry(uiLogical(bounds())).panel[0];const auto at=toDisplay(gfx::Rect(r.x,r.y,1,1)).origin()+gfx::Point(20,10);ui::MouseMessage down(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,at);down.setDisplay(display());beginPanelGesture(0,down,edges);check(panelGesture_.id==0,"Popup move/resize capture");enableFlags(ui::HAS_CAPTURE);updatePanelGesture(at+delta);finishPanelGesture();disableFlags(ui::HAS_CAPTURE);};
 dragPopup(0,{12*uiScale,8*uiScale});auto moved=columnGeometry(uiLogical(bounds())).panel[0];check(moved.x!=startRect.x||moved.y!=startRect.y,"Popup drag did not move");
 dragPopup(10,{18*uiScale,14*uiScale});auto resized=columnGeometry(uiLogical(bounds())).panel[0];check(resized.w>startRect.w&&resized.h>startRect.h,"Popup resize did not grow");check(captureWorkspacePreset()==popupWorkspace,"Popup geometry polluted durable workspace");
 // An embedded settings overlay and a native child window keep their input.
 const auto previousPending=pending_;pending_=Pending::Preferences;ui::MouseMessage modalClick(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,bounds().origin());modalClick.setDisplay(display());check(!processTemporaryColumn(*this,&modalClick)&&getProperty("moonsprite.temporary-column-active"),"Popup swallowed embedded settings input");pending_=previousPending;
 {ui::Window child(ui::Window::WithTitleBar);child.setDisplay(display(),false);child.setBounds({bounds().x+20,bounds().y+20,160,120});auto entry=new ui::Entry(10,"child");child.addChild(entry);child.openWindow();entry->requestFocus();ui::KeyMessage escape(ui::kKeyDownMessage,ui::kKeyEsc,ui::kKeyNoneModifier,0,0);check(!processTemporaryColumn(*this,&escape)&&getProperty("moonsprite.temporary-column-active"),"Popup swallowed child window Escape");child.closeWindow(nullptr);}requestFocus();
 globalKey("popupPalettePanel");const auto savedSizeBytes=readPopupSizes();check(!savedSizeBytes.empty(),"Popup sizes not saved");removeProperty("moonsprite.temporary-column");globalKey("popupPalettePanel");const auto reloaded=columnGeometry(uiLogical(bounds())).panel[0];check(reloaded.w==resized.w&&reloaded.h==resized.h,"Popup disk size reload differs");
 HANDLE lockedPopup=CreateFileW(sizeFile.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);check(lockedPopup!=INVALID_HANDLE_VALUE,"Popup size lock fixture");dragPopup(10,{4*uiScale,4*uiScale});globalKey("popupPalettePanel");CloseHandle(lockedPopup);check(readPopupSizes()==savedSizeBytes&&!getProperty("moonsprite.temporary-column-active"),"Popup save failure overwrote old size or blocked close");globalKey("popupPalettePanel");globalKey("popupPalettePanel");check(readPopupSizes()!=savedSizeBytes,"Popup save unlock retry failed");
 removeProperty("moonsprite.temporary-column");const std::string badPopupSizes="broken popup size data";{std::ofstream output(sizeFile,std::ios::binary);output<<badPopupSizes;}globalKey("popupPalettePanel");globalKey("popupPalettePanel");check(readPopupSizes()==badPopupSizes,"Popup corrupt size storage overwritten");removeProperty("moonsprite.temporary-column");recentSettingsOverride_=oldRecentOverride;
 dockColumn(3,panels::Dock::Floating);globalKey("popupPreviewPanel");check(!getProperty("moonsprite.temporary-column-active"),"Already floating panel must ignore popup command");globalKey("popupPalettePanel");globalKey("popupPreviewPanel");check(getProperty("moonsprite.temporary-column-active")&&columnFloating(0),"Floating popup shortcut replaced another popup");globalKey("popupPalettePanel");check(currentDocument().pixels()==popupPixels&&currentDocument().historyPosition()==popupHistory,"Popup changed artwork history");globalKey("popupPalettePanel");showHome(true);check(!getProperty("moonsprite.temporary-column-active")&&homeOpen_,"Home button left temporary popup active");showHome(false);globalKey("popupPalettePanel");settleProjectGesture();check(!getProperty("moonsprite.temporary-column-active"),"Project transition left temporary popup active");
 shortcutBindings_=initial;moveHeldKeys_.clear();
 runShortcutCommand("tool.pencil");currentTools().pencilImageBrush.reset();showBrushDitherPopup();
 showInkMenu(-2);
 showSymmetryMenu();
 syncShortcutLabels();replaceDocumentForSmoke(Document());refresh();}
}
