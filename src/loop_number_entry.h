#pragma once
#include "native_widgets.h"
namespace moon::editor {
class LoopNumberLabel;
struct LoopFormLayout {static constexpr int rangeTitle=53,rangeBar=139,rangeLabel=53,rangeField=65,playTitle=91,direction=91,repeat=113,summary=145,height=187;};
class LoopNumberEntry final:public PixelEntry {
 LoopNumberLabel* label_=nullptr;
 void onVisible(bool)override;

public:

  double minimum=1,maximum=9999,value=1;

  std::function<void()> committed;

  LoopNumberEntry(const PixelFont&,const Skin&);
  ui::Widget* scrubLabel();
  void cancelLabelDrag();
  void setValue(double next);
  void updateLiveValue();
  bool commitValue();
  bool onProcessMessage(ui::Message* msg)override;

};
}
