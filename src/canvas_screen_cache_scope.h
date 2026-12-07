#pragma once
namespace moon {
// A view owns the decision to retain its presentation during pointer interaction.
// Rendering outside that scope uses the existing direct scene path.
class CanvasScreenCacheScope {
  bool previous_;
  bool previousPan_;
  static bool& flag(){static thread_local bool value=false;return value;}
  static bool& panFlag(){static thread_local bool value=false;return value;}
public:
  explicit CanvasScreenCacheScope(bool value,bool pan=false):previous_(flag()),previousPan_(panFlag()){flag()=value;panFlag()=pan;}
  ~CanvasScreenCacheScope(){flag()=previous_;panFlag()=previousPan_;}
  static bool enabled(){return flag();}
  static bool panning(){return panFlag();}
};
}
