#include "editor_key_display.h"
#pragma once
#include "editor.h"
#include "native_pointer_frame.h"
#include "native_ui_motion_layers.h"
#include "native_canvas_color_sampling.h"
#include "native_extension_bridge.h"

namespace moon::editor {
bool processTemporaryColumn(Editor&,ui::Message*);
class Desktop : public ui::Window {

public:

  Editor* editor=nullptr;

  bool approved=false;

  Desktop():ui::Window(ui::Window::DesktopWindow) {}

  void onBroadcastMouseMessage(const gfx::Point& screen,ui::WidgetsList& targets)override{

    const auto top=manager()->pickFromScreenPos(screen);

    if(editor && top && top->window()==this)

      if(auto hit=editor->frontWidgetAt(display()->nativeWindow()->pointFromScreen(screen)))targets.push_back(hit);

    if(!top||top->window()==this)ui::Window::onBroadcastMouseMessage(screen,targets);

  }

  void onBeforeClose(ui::CloseEvent& ev) override {

    if(!approved && editor) {ev.cancel(); editor->requestClose();}

  }

};

class Manager : public ui::Manager {

public:

  Desktop* desktop=nullptr;

  std::function<void()> refreshCursor;

private:
  class ExtensionDragTarget final:public os::DragTarget {
    os::DragTarget& fallback_;std::function<bool(os::DragEvent&,ui::MessageType)> route_;
  public:
    ExtensionDragTarget(os::DragTarget& fallback,std::function<bool(os::DragEvent&,ui::MessageType)> route):fallback_(fallback),route_(std::move(route)){}
    void dragEnter(os::DragEvent& event)override{if(route_(event,ui::kDragEnterMessage)){fallback_.dragLeave(event);return;}fallback_.dragEnter(event);}
    void drag(os::DragEvent& event)override{if(route_(event,ui::kDragMessage)){fallback_.dragLeave(event);return;}fallback_.drag(event);}
    void dragLeave(os::DragEvent& event)override{fallback_.dragLeave(event);}
    void drop(os::DragEvent& event)override{if(route_(event,ui::kDropMessage)){fallback_.dragLeave(event);return;}fallback_.drop(event);}
  };
  os::WindowRef extensionDropWindow_;std::shared_ptr<ExtensionDragTarget> extensionDrag_;
public:
  explicit Manager(const os::WindowRef& window):ui::Manager(window),extensionDropWindow_(window){
    extensionDrag_=std::make_shared<ExtensionDragTarget>(*static_cast<os::DragTarget*>(this),[this](auto& event,auto type){return desktop&&desktop->editor&&routeNativeExtensionDrop(*desktop->editor,event,type);});
    // Base Manager defers its native target setup. Attach this proxy afterwards.
    auto callback=new ui::CallbackMessage([window,weak=std::weak_ptr<ExtensionDragTarget>(extensionDrag_)]{if(auto target=weak.lock())window->setDragTarget(target.get());});callback->setRecipient(this);enqueueMessage(callback);
  }
  ~Manager()override{desktop=nullptr;if(extensionDropWindow_)extensionDropWindow_->setDragTarget(nullptr);extensionDrag_.reset();}

  void onNewDisplayConfiguration(ui::Display* display) override {

    ui::Manager::onNewDisplayConfiguration(display);

    // Activation/color-profile changes replace the native framebuffer even

    // when its size stays unchanged. Present the entire retained UI layer;

    // widget damage alone omits areas whose backing pixels are still valid.

    display->dirtyRect(display->bounds());

  }

  ui::Widget* pickFromScreenPos(const gfx::Point& screen)const override{

    auto hit=ui::Manager::pickFromScreenPos(screen);

    if(hit && desktop && desktop->editor && hit->window()==desktop)

      return desktop->editor->frontWidgetAt(desktop->display()->nativeWindow()->pointFromScreen(screen));

    return hit;

  }

  bool onProcessMessage(ui::Message* msg) override {
    // Global editor filters run before dialog filters. A foreground extension
    // dialog owns input; do not mutate background tools/palettes before native
    // Manager dispatch routes the event to the modal window or its child menu.
    if(msg->fromFilter()&&desktop&&desktop->editor){
      const auto kind=msg->type();
      const bool input=kind==ui::kKeyDownMessage||kind==ui::kKeyUpMessage||kind==ui::kMouseDownMessage||kind==ui::kMouseUpMessage||kind==ui::kDoubleClickMessage||kind==ui::kMouseMoveMessage||kind==ui::kMouseEnterMessage||kind==ui::kMouseLeaveMessage||kind==ui::kMouseWheelMessage;
      if(input&&!isWidgetClickable(desktop->editor))for(auto* child:children())if(auto* modal=dynamic_cast<ui::Window*>(child);modal&&modal->isVisible()&&modal->isForeground()&&modal->hasProperty(ui_motion::asyncModalKey))return false;
    }

    if(msg->type()==ui::kPaintMessage&&msg->fromFilter()){
      auto editor=desktop?desktop->editor:nullptr;
      auto recipient=msg->recipient();
      if(!editor||!recipient||!recipient->hasAncestor(editor)||
         !editor->getProperty("moonsprite.floating-document-paint-clip"))return false;
      auto clip=std::dynamic_pointer_cast<ui_motion::HostPaintClip>(editor->getProperty(ui_motion::HostPaintClip::key));
      if(!clip)return false;
      const auto paint=static_cast<ui::PaintMessage*>(msg);
      const auto visible=clip->clip(*recipient,gfx::Region(paint->rect()));
      if(visible.size()==1&&visible.bounds()==paint->rect())return false;
      if(!recipient->isVisible()||visible.isEmpty())return true;
      // The manager already restricted the backing surface to the original
      // paint message. Dispatch each visible subrectangle through the widget.
      for(const auto& rect:visible){
        ui::PaintMessage fragment(paint->count(),rect);
        fragment.setDisplay(paint->display());fragment.setRecipient(recipient);
        recipient->sendMessage(&fragment);
      }
      return true;
    }
    if(msg->fromFilter()&&desktop&&desktop->editor&&processTemporaryColumn(*desktop->editor,msg))return true;
    if(msg->fromFilter()&&desktop&&desktop->editor){observeKeyDisplay(*desktop->editor,msg);desktop->editor->observeDiagnosticInput(msg);}
    if(msg->fromFilter()&&desktop&&desktop->editor&&
       (msg->type()==ui::kKeyDownMessage||msg->type()==ui::kFocusLeaveMessage||msg->type()==ui::kFocusEnterMessage))
      desktop->editor->processQuickEyedropper(msg);

    if(msg->fromFilter() && msg->type()==ui::kFocusLeaveMessage && desktop && desktop->editor)desktop->editor->observeTabletInput(msg);
    if(msg->fromFilter() && msg->type()==ui::kMouseWheelMessage){

      if(!desktop || !desktop->editor || !msg->display())return false;

      const auto mouse=static_cast<ui::MouseMessage*>(msg);const auto target=desktop->editor->display();

      const auto picked=pickFromScreenPos(mouse->screenPosition());

      // Popup menus own their wheel; otherwise the preferences container

      // gets first refusal, even over disabled controls or numeric entries.

      if(!target || !picked || picked->window()!=desktop)return false;

      ui::MouseMessage translated(msg->type(),*mouse,mouse->positionForDisplay(target));

      return desktop->editor->processPreferencesWheel(translated);

    }

    if(msg->fromFilter() && (msg->type()==ui::kKeyDownMessage || msg->type()==ui::kKeyUpMessage)){if(desktop && desktop->editor)desktop->editor->observeScrollDragKey(msg);}

    if(msg->fromFilter() && msg->type()==ui::kKeyUpMessage){if(desktop && desktop->editor)desktop->editor->observeModifierRelease(msg);return false;}

    if(msg->fromFilter() && msg->type()==ui::kFocusEnterMessage){
      // LAF removes a deleted recipient, but retains FocusMessage::newFocus.
      // Filters still see that queued message. Only the current focus is live
      // and relevant to overlay order; never walk an obsolete target's parents.
      const auto focus=static_cast<ui::FocusMessage*>(msg)->newFocus();
      if(focus && focus==getFocus() && desktop && desktop->editor)desktop->editor->focusWidgetOverlay(focus);
      return false;
    }

    if(msg->fromFilter() && (msg->type()==ui::kMouseDownMessage||msg->type()==ui::kMouseUpMessage) &&
       msg->display()&&desktop&&desktop->editor&&desktop->editor->display()){
      const auto& mouse=*static_cast<ui::MouseMessage*>(msg);
      auto* popup=canvasCursorPopup(*this,mouse.screenPosition());
      if(popup)desktop->editor->popupClickCursorPoint=mouse.positionForDisplay(desktop->editor->display());
      else if(msg->type()==ui::kMouseDownMessage)desktop->editor->popupClickCursorPoint.reset();
    }

    if(msg->fromFilter() && msg->type()==ui::kMouseDownMessage){
      const auto mouse=static_cast<ui::MouseMessage*>(msg);
      // Legacy device router gives an active eyedropper intent first refusal
      // over another registered stage, before activating its document.
      if(msg->display()&&!getCapture()&&desktop&&desktop->editor&&desktop->editor->processCrossCanvasIntent(*mouse))return true;
      if(msg->display())if(auto picked=pickFromScreenPos(mouse->screenPosition()))if(auto popup=dynamic_cast<PixelPopupWindow*>(picked->window()))if(isWidgetClickable(popup)){
        ui::MouseMessage translated(msg->type(),*mouse,mouse->positionForDisplay(popup->display()));translated.setFromFilter(true);
        if(popup->processDialogGeometry(&translated))return true;
      }
      if(!desktop || !desktop->editor)return false;const auto target=desktop->editor->display();if(!msg->display() || !target)return false;const auto picked=pickFromScreenPos(mouse->screenPosition());if(!picked || picked->window()!=desktop || !isWidgetClickable(desktop->editor))return false;ui::MouseMessage translated(msg->type(),*mouse,mouse->positionForDisplay(target));desktop->editor->observeTabletInput(&translated);if(desktop->editor->dispatchPanelGesture(&translated))return true;if(picked==desktop->editor&&desktop->editor->canvasOwnsPointer(translated.position()))return false;if(desktop->editor->processScrollDrag(&translated))return true;return desktop->editor->beginTimelineOutline(translated);}

    if(msg->fromFilter() && (msg->type()==ui::kMouseMoveMessage || msg->type()==ui::kMouseEnterMessage || msg->type()==ui::kMouseLeaveMessage)) {

      const auto* capture=getCapture();
      if(msg->type()==ui::kMouseMoveMessage&&capture&&capture->getProperty("moonsprite.geometry-capture"))return false;
      if(msg->type()==ui::kMouseMoveMessage)
        if(const auto* slider=dynamic_cast<const PixelSlider*>(capture);slider&&slider->colorEditorInteraction)return false;
      if(desktop && desktop->editor) {

        std::optional<gfx::Point> position;

        // Manager::setMouse emits Leave as Message, not MouseMessage.

        // Only Enter/Move carry coordinates and a source display.

        if(msg->type()!=ui::kMouseLeaveMessage) {

          const auto source=msg->display();

          const auto target=desktop->editor->display();

          if(source && target && source->nativeWindow() && target->nativeWindow())

            position=static_cast<ui::MouseMessage*>(msg)->positionForDisplay(target);

        }

        if(msg->type()==ui::kMouseMoveMessage&&position&&desktop->editor->popupClickCursorPoint!=position)
          desktop->editor->popupClickCursorPoint.reset();
        desktop->editor->updatePaletteMouse(position);

      }

      // SetCursor runs once after the OS batch when the current hit and capture
      // are available. Enter/leave notifications may belong to the old owner.
      return false;

    }

    if(msg->type()==ui::kSetCursorMessage && refreshCursor) {

      // SetCursor terminates the OS mouse batch, before Manager paints it.
      // Present the current geometry in this paint; timers cover other input.
      auto* capture=getCapture();
      auto* editor=desktop?desktop->editor:nullptr;
      if(editor)NativePointerFrame::flush(*editor);
      if(capture&&capture!=editor&&capture==getCapture())NativePointerFrame::flush(*capture);
      if(capture&&capture==getCapture()&&capture->getProperty("moonsprite.geometry-capture")){
        if(capture==editor)editor->flushPanelGeometry();
      }

      refreshCursor();return true;

    }

    if(msg->type()==ui::kCloseDisplayMessage && desktop) {desktop->closeWindow(this);return true;}

    return ui::Manager::onProcessMessage(msg);

  }

};
}
