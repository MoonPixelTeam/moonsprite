#include "editor.h"
#include "preview_panel.h"

namespace moon::editor {
void Editor::smokeExtensionPanelSampling(const std::function<int()>& eventCount,const std::function<void(int)>& waitCount){
 auto require=[](bool ok,const char* why){if(!ok)throw std::runtime_error(why);};
 auto drain=[&]{for(int i=0;i<6;++i){pumpScripts();manager()->dispatchMessages();}};
 auto unchanged=[&](int before,const char* why){drain();require(eventCount()==before,why);};
 auto completed=[&](int before,const char* why){try{waitCount(before+1);}catch(const std::exception& e){throw std::runtime_error(std::string(why)+": "+e.what());}};
 auto send=[&](auto& target,ui::MessageType type,gfx::Point at,ui::MouseButton button=ui::kButtonLeft,ui::KeyModifiers modifiers=ui::kKeyNoneModifier){ui::MouseMessage message(type,os::PointerType::Mouse,button,modifiers,at);message.setDisplay(display());observeShortcutInputs(&message);syncShortcutTools(message);target.onProcessMessage(&message);};
 const auto savedDocking=docking_;const auto savedBindings=shortcutBindings_;const bool savedColor=colorPickerOpen_,savedPreview=previewPanelOpen_,savedReference=referencePanelOpen_,savedLocked=paletteLocked_;paletteLocked_=true;
 struct Restore{std::function<void()> run;~Restore(){run();}}restore{[&]{shortcutBindings_=savedBindings;paletteSamplingHeld_=false;paletteLocked_=savedLocked;docking_=savedDocking;colorPickerOpen_=savedColor;previewPanelOpen_=savedPreview;referencePanelOpen_=savedReference;runToolCommand("tool.pencil");refresh();}};

 // Palette sampling completes on press and keeps legacy role-selection semantics.
 runToolCommand("tool.eyedropper");refresh();require(!paletteButtonIds_.empty(),"Panel sampling fixture needs palette entries");
 const auto entry=currentDocument().paletteEntry(paletteButtonIds_.front());require(entry!=nullptr,"Palette sample entry missing");const auto color=entry->color;
 currentDocument().clearPaletteSelection();const auto order=currentDocument().palette().order();
 auto palettePress=[&](ui::MouseButton button,ui::KeyModifiers modifiers=ui::kKeyNoneModifier){ui::MouseMessage message(ui::kMouseDownMessage,os::PointerType::Mouse,button,modifiers,swatches_.front()->bounds().center());message.setDisplay(display());beginPalettePointer(0,message);};
 int before=eventCount();palettePress(ui::kButtonLeft);completed(before,"Palette foreground completion");require(!paletteGesture_&&currentDocument().palette().primary==color&&currentDocument().palette().selected==std::vector<int>{currentDocument().palette().primaryId}&&currentDocument().palette().order()==order,"Palette sample started selection/reorder gesture");
 before=eventCount();palettePress(ui::kButtonRight);completed(before,"Palette background completion");require(!paletteGesture_&&currentDocument().palette().secondary==color,"Palette right sample changed selection");
 before=eventCount();palettePress(ui::kButtonLeft);completed(before,"Same-color palette completion");
 runToolCommand("tool.pencil");before=eventCount();palettePress(ui::kButtonLeft);finishPalettePointer();unchanged(before,"Ordinary palette selection emitted sampling completion");

 // Color fields notify only at an actual pointer release while sampling is active.
 colorPickerOpen_=true;docking_.select(1);refresh();require(colorPicker_->isVisible(),"Sampling color field is hidden");
 auto pickerPoint=[&]{return colorPicker_->regionBounds(NativeColorPicker::Region::Hue).center();};
 before=eventCount();send(*colorPicker_,ui::kMouseDownMessage,pickerPoint());send(*colorPicker_,ui::kMouseUpMessage,pickerPoint());unchanged(before,"Ordinary color edit emitted sampling completion");
 runToolCommand("tool.eyedropper");before=eventCount();send(*colorPicker_,ui::kMouseDownMessage,pickerPoint());require(colorPicker_->hasCapture(),"Color field sampling press failed");send(*colorPicker_,ui::kMouseMoveMessage,pickerPoint());unchanged(before,"Color field movement completed sampling early");send(*colorPicker_,ui::kMouseUpMessage,pickerPoint());completed(before,"Color field foreground completion");
 before=eventCount();send(*colorPicker_,ui::kMouseUpMessage,pickerPoint());unchanged(before,"Repeated color field release completed twice");
 before=eventCount();send(*colorPicker_,ui::kMouseDownMessage,pickerPoint(),ui::kButtonRight);send(*colorPicker_,ui::kMouseUpMessage,pickerPoint(),ui::kButtonRight);completed(before,"Color field background completion");
 before=eventCount();send(*colorPicker_,ui::kMouseDownMessage,pickerPoint());ui::FocusMessage lost(ui::kFocusLeaveMessage,colorPicker_,nullptr);colorPicker_->onProcessMessage(&lost);send(*colorPicker_,ui::kMouseUpMessage,pickerPoint());unchanged(before,"Color field focus cancellation emitted completion");
 runToolCommand("tool.pencil");shortcuts::assign(shortcutBindings_,"tool.eyedropper.quick","Ctrl+Shift");
 const auto custom=ui::KeyModifiers(ui::kKeyCtrlModifier|ui::kKeyShiftModifier);before=eventCount();send(*colorPicker_,ui::kMouseDownMessage,pickerPoint(),ui::kButtonLeft,custom);send(*colorPicker_,ui::kMouseUpMessage,pickerPoint(),ui::kButtonLeft,custom);completed(before,"Custom modifier color field completion");
 before=eventCount();palettePress(ui::kButtonLeft,custom);completed(before,"Custom modifier palette completion");shortcutBindings_=savedBindings;

 // Preview uses raw document colors; pan, focus loss and capture loss do not complete.
 previewPanelOpen_=true;docking_.select(3);refresh();require(previewPanel_->isVisible(),"Sampling preview is hidden");
 const auto previewPoint=previewPanel_->bounds().center();const auto raw=currentDocument().pixels();const auto sourceHistory=currentDocument().historyPosition();
 before=eventCount();send(*previewPanel_,ui::kMouseDownMessage,previewPoint,ui::kButtonLeft,ui::kKeyAltModifier);require(previewPanel_->hasCapture(),"Preview sampling press failed");send(*previewPanel_,ui::kMouseMoveMessage,previewPoint,ui::kButtonLeft,ui::kKeyAltModifier);unchanged(before,"Preview movement completed sampling early");send(*previewPanel_,ui::kMouseUpMessage,previewPoint,ui::kButtonLeft,ui::kKeyAltModifier);completed(before,"Preview sample completion");require(currentDocument().palette().primary==raw.front(),"Preview sample lost original RGBA");
 before=eventCount();send(*previewPanel_,ui::kMouseUpMessage,previewPoint);unchanged(before,"Preview repeated release completed twice");
 before=eventCount();send(*previewPanel_,ui::kMouseDownMessage,previewPoint);send(*previewPanel_,ui::kMouseUpMessage,previewPoint);unchanged(before,"Preview pan emitted sampling completion");
 before=eventCount();send(*previewPanel_,ui::kMouseDownMessage,previewPoint,ui::kButtonRight,ui::kKeyAltModifier);ui::FocusMessage previewLost(ui::kFocusLeaveMessage,previewPanel_,nullptr);previewPanel_->onProcessMessage(&previewLost);send(*previewPanel_,ui::kMouseUpMessage,previewPoint,ui::kButtonRight,ui::kKeyAltModifier);unchanged(before,"Preview focus cancellation emitted completion");
 require(currentDocument().pixels()==raw&&currentDocument().historyPosition()==sourceHistory,"Preview sampling altered document pixels/history");

 // The production reference-panel callbacks also configure detached reference windows.
 if(!referencePanelOpen_)menuCommands_.invoke("panelReference");else{docking_.select(9);refresh();}
 const auto readClipboard=referencePanel_->readClipboard;referencePanel_->readClipboard=[]{SelectionClipboard data;data.width=data.height=2;data.pixels.assign(4,0x40112233u);return std::optional<SelectionClipboard>{std::move(data)};};referencePanel_->pasteReference();referencePanel_->readClipboard=readClipboard;refresh();require(referencePanel_->isVisible(),"Sampling reference panel is hidden");
 const auto referencePoint=referencePanel_->bounds().center();before=eventCount();send(*referencePanel_,ui::kMouseDownMessage,referencePoint,ui::kButtonLeft,ui::kKeyAltModifier);require(referencePanel_->hasCapture(),"Reference sampling press failed");send(*referencePanel_,ui::kMouseMoveMessage,referencePoint,ui::kButtonLeft,ui::kKeyAltModifier);unchanged(before,"Reference movement completed sampling early");send(*referencePanel_,ui::kMouseUpMessage,referencePoint,ui::kButtonLeft,ui::kKeyAltModifier);completed(before,"Reference sample completion");require(currentDocument().palette().primary==0x40112233u,"Reference sample lost original alpha");
 before=eventCount();send(*referencePanel_,ui::kMouseUpMessage,referencePoint);unchanged(before,"Reference repeated release completed twice");
 before=eventCount();send(*referencePanel_,ui::kMouseDownMessage,referencePoint);send(*referencePanel_,ui::kMouseUpMessage,referencePoint);unchanged(before,"Reference pan emitted sampling completion");
 before=eventCount();send(*referencePanel_,ui::kMouseDownMessage,referencePoint,ui::kButtonRight,ui::kKeyAltModifier);ui::FocusMessage referenceLost(ui::kFocusLeaveMessage,referencePanel_,nullptr);referencePanel_->onProcessMessage(&referenceLost);send(*referencePanel_,ui::kMouseUpMessage,referencePoint,ui::kButtonRight,ui::kKeyAltModifier);unchanged(before,"Reference focus cancellation emitted completion");
 before=eventCount();send(*referencePanel_,ui::kMouseDownMessage,referencePoint,ui::kButtonRight,ui::kKeyAltModifier);referencePanel_->releaseMouse();send(*referencePanel_,ui::kMouseUpMessage,referencePoint,ui::kButtonRight,ui::kKeyAltModifier);unchanged(before,"Reference capture loss emitted completion");
}
}
