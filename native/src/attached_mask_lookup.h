#pragma once
#include "timeline_model.h"
#include <string_view>

namespace moon::timeline {
// Scope this lookup to one synchronous pass over an unchanged mask collection.
// The views and pointers borrow the State's slot storage.
class AttachedMaskLookup {
public:
  explicit AttachedMaskLookup(const State& state):state_(state){}
  const AttachedMask* resolve(std::string_view owner,std::string_view frame);

private:
  const State& state_;
  using FrameSlots=std::unordered_map<std::string_view,const AttachedMask*>;
  std::optional<std::unordered_map<std::string_view,FrameSlots>> slots_;
  std::optional<std::unordered_map<std::string_view,const AttachedMask*>> ids_;
};
}
