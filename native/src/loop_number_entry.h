#pragma once
#include "native_widgets.h"
namespace moon::editor {
class LoopNumberLabel;
struct LoopFormLayout {static constexpr int rangeTitle=54,rangeBar=68,rangeLabel=81,rangeField=93,playTitle=123,direction=139,repeat=163,summary=191,height=250;};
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
