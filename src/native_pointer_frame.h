#pragma once
#include "ui/property.h"
#include "ui/widget.h"
#include "ui/timer.h"
#include <functional>
#include <cstdlib>
#include <memory>
#include <utility>

namespace moon {
// Native equivalent of legacy schedulePanPreview/requestAnimationFrame and
// the existing PreviewPanel pendingPointer/flushGeometry adapter. Manager's
// final SetCursor flushes the OS batch; the timer covers synthetic/no-cursor input.
class NativePointerFrame final:public ui::Property {
  ui::Timer timer_;
  std::function<void()> pending_;
public:
  static constexpr const char* key="moonsprite.pointer-frame";
  explicit NativePointerFrame(ui::Widget& owner):ui::Property(key),timer_(8,&owner){timer_.Tick.connect([this]{flush();});}
  ~NativePointerFrame(){timer_.stop();}
  void flush(){timer_.stop();auto action=std::move(pending_);pending_={};if(action)action();}
  static std::shared_ptr<NativePointerFrame> find(ui::Widget& owner){return std::dynamic_pointer_cast<NativePointerFrame>(owner.getProperty(key));}
  static void queue(ui::Widget& owner,std::function<void()> action){static const bool reference=std::getenv("MOONSPRITE_POINTER_FRAME_REFERENCE")!=nullptr;if(reference){action();return;}auto frame=find(owner);if(!frame){frame=std::make_shared<NativePointerFrame>(owner);owner.setProperty(frame);}frame->pending_=std::move(action);if(!frame->timer_.isRunning())frame->timer_.start();}
  static void flush(ui::Widget& owner){if(auto frame=find(owner))frame->flush();}
  static void cancel(ui::Widget& owner){if(auto frame=find(owner)){frame->timer_.stop();frame->pending_={};}}
};
}
