#include "loop_number_entry.h"
#include "ui/message.h"
#include <algorithm>
#include <cmath>
#include <regex>
#include <sstream>
namespace moon::editor {
class LoopNumberLabel final:public ui::Widget {
 LoopNumberEntry& input_;bool dragging_=false;int lastX_=0;
public:
 explicit LoopNumberLabel(LoopNumberEntry& input):ui::Widget(ui::kGenericWidget),input_(input){setId("loop-number-label");setTransparent(true);}
 void cancel(){dragging_=false;if(hasCapture())releaseMouse();}
 bool onProcessMessage(ui::Message* msg)override{
  if(dragging_&&!hasCapture())dragging_=false;
  const bool enabled=input_.isEnabled()&&!input_.isReadOnly();
  if(msg->type()==ui::kMouseDownMessage&&enabled){auto m=static_cast<ui::MouseMessage*>(msg);if(m->left()){dragging_=true;lastX_=m->position().x;captureMouse();return true;}}
  if(msg->type()==ui::kMouseMoveMessage&&dragging_){auto m=static_cast<ui::MouseMessage*>(msg);const double pixels=double(m->position().x-lastX_)/uiScale;lastX_=m->position().x;if(enabled&&pixels){input_.setValue(std::clamp(input_.value+pixels*(m->shiftPressed()?10:1),input_.minimum,input_.maximum));if(input_.committed)input_.committed();}return true;}
  if(msg->type()==ui::kMouseUpMessage&&dragging_&&static_cast<ui::MouseMessage*>(msg)->left()){cancel();return true;}
  if(msg->type()==ui::kFocusLeaveMessage)cancel();return ui::Widget::onProcessMessage(msg);
 }
};
ui::Widget* LoopNumberEntry::scrubLabel(){if(!label_&&parent()){label_=new LoopNumberLabel(*this);parent()->addChild(label_);label_->setVisible(isVisible());}return label_;}
void LoopNumberEntry::cancelLabelDrag(){if(label_)label_->cancel();}
void LoopNumberEntry::onVisible(bool visible){PixelEntry::onVisible(visible);if(label_){label_->setVisible(visible);if(!visible)label_->cancel();}}

LoopNumberEntry::LoopNumberEntry(const PixelFont& font,const Skin& skin):PixelEntry(font,skin){
 numeric=true;numericSteppers=true;numericExpressionFilter=true;numericStep=1;
 numericValue=[this]{return value;};
 wheel=[this](int delta){if(!isEnabled()||isReadOnly())return;const auto next=std::clamp(value+delta*numericStep,minimum,maximum);setValue(next);if(committed)committed();};
}
void LoopNumberEntry::setValue(double next) {numericMinimum=minimum;numericMaximum=maximum;value=next;std::ostringstream out;out.precision(12);out<<next;setText(out.str());}

// Legacy AnimationLoopSectionDialog uses NumberInput's default live=false.
// Text is a draft; steppers/wheel use the accepted value immediately.
void LoopNumberEntry::updateLiveValue() {}

bool LoopNumberEntry::commitValue() {

    const auto source=text();static const std::regex token(R"((\s+|[+*/()\-]|(?:[0-9]+(?:\.[0-9]*)?|\.[0-9]+)(?:[eE][+\-]?[0-9]+)?))");

    std::size_t offset=0;std::smatch match;while(offset<source.size()){const auto tail=source.substr(offset);if(!std::regex_search(tail,match,token,std::regex_constants::match_continuous)){setValue(value);return false;}offset+=match.length();}

    if(source.empty() || !commitExpression()){setValue(value);return false;}try{setValue(std::clamp(std::stod(text()),minimum,maximum));}catch(...){setValue(value);return false;}if(committed)committed();return true;

  }

bool LoopNumberEntry::onProcessMessage(ui::Message* msg) {

    if(isEnabled()&&!isReadOnly()&&msg->type()==ui::kKeyDownMessage && (static_cast<ui::KeyMessage*>(msg)->scancode()==ui::kKeyEnter||static_cast<ui::KeyMessage*>(msg)->scancode()==ui::kKeyEnterPad)){const auto source=text();const bool expression=source.size()>1 && source.find_first_of("+-*/()",1)!=std::string::npos;commitValue();if(!expression && accept)accept();return true;}

    if(isEnabled() && msg->type()==ui::kFocusLeaveMessage)commitValue();return PixelEntry::onProcessMessage(msg);

  }
}
