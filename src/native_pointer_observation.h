#pragma once
#include "os/event.h"
#include "os/event_queue.h"
#include "os/window.h"
#include "ui/display.h"
#include "ui/manager.h"
#include "ui/message.h"
#include <functional>
#include <map>
#include <optional>
#include <vector>
namespace moon::pointer_observation {
enum class Phase {Down,Move,Up,Cancel,Leave};
struct Sample {
 Phase phase=Phase::Move;unsigned id=0;os::PointerType type=os::PointerType::Unknown;
 gfx::Point point;double time=0;std::optional<double> pressure;
};
// Observational side channel only. TouchController retains capture, gestures,
// drawing and its original return values. Prepare binds document/lifetime at
// receipt; delivery follows the existing native OS FIFO then UI FIFO.
struct Listener {ui::Display* display=nullptr;std::function<std::function<void()>(const std::vector<Sample>&)> prepare;};
inline std::map<const void*,Listener> listeners;
inline void enqueue(ui::Display* display,const std::vector<Sample>& samples){
 if(samples.empty())return;std::vector<std::function<void()>> callbacks;
 for(const auto& [key,listener]:listeners)if(listener.display==display)if(auto callback=listener.prepare(samples))callbacks.push_back(std::move(callback));
 if(callbacks.empty())return;
 os::Event event;event.setType(os::Event::Callback);event.setWindow(base::AddRef(display->nativeWindow()));
 event.setCallback([callbacks=std::move(callbacks)]{auto message=new ui::CallbackMessage([callbacks]{for(const auto& callback:callbacks)callback();});message->setRecipient(ui::Manager::getDefault());ui::Manager::getDefault()->enqueueMessage(message);});
 os::queue_event(event);
}
}
