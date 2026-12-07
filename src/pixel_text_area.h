#pragma once
#include "native_widgets.h"
#include "ui/message.h"
#include "ui/resize_event.h"
#include "ui/system.h"
#include <limits>
namespace moon {
// Native adapter for legacy LayerPropertyEditor's textarea; shares pixel input skin.
class PixelTextArea : public ui::Widget {
 const PixelFont& font_;const Skin& skin_;std::u32string value_;int caret_=0,anchor_=0,scroll_=0,preferredX_=-1;bool dragging_=false,caretUpstream_=false;std::size_t maxLength_=std::numeric_limits<std::size_t>::max();
 struct WordDrag {int from,to;gfx::Point origin;bool moved=false;};
 std::optional<WordDrag> wordDrag_;
 struct InputState {std::u32string text;int caret,anchor,scroll;bool upstream;};
 struct LocalEdit {InputState before,after;int kind=0;};
 std::vector<LocalEdit> undo_,redo_;int editGroup_=0;
 InputState inputState()const{return {value_,caret_,anchor_,scroll_,caretUpstream_};}
 void notifySelection(){if(selectionChanged)selectionChanged();}
 void restoreInput(const InputState& state){preferredX_=-1;value_=state.text;caret_=state.caret;anchor_=state.anchor;scroll_=state.scroll;caretUpstream_=state.upstream;reveal();if(changed)changed(value_);notifySelection();}
 std::vector<gfx::Point> positions()const;
 // A soft-wrap offset has two visual positions: the preceding row's end
 // and the following row's start. It remains one logical text offset.
 struct CaretStop {int index;bool upstream;gfx::Point point;};
 bool softWrapAt(const std::vector<gfx::Point>& all,int index)const;
 gfx::Point caretPoint(const std::vector<gfx::Point>& all)const;
 std::vector<CaretStop> caretStops(const std::vector<gfx::Point>& all)const;
 void reveal(){auto p=caretPoint(positions());int h=std::max(12,bounds().h/uiScale-8);if(p.y<scroll_)scroll_=p.y;if(p.y+10>scroll_+h)scroll_=p.y+10-h;invalidate();}
 CaretStop at(gfx::Point physical)const;
 void move(int to,bool shift,bool vertical=false,bool upstream=false){caretUpstream_=upstream;editGroup_=0;if(!vertical)preferredX_=-1;caret_=std::clamp(to,0,int(value_.size()));if(!shift)anchor_=caret_;reveal();notifySelection();}
 void replace(std::u32string text,int kind=0,int from=-1,int to=-1){preferredX_=-1;const auto before=inputState();int lo=from>=0?from:std::min(caret_,anchor_),hi=to>=0?to:std::max(caret_,anchor_);if(lo==hi&&text.empty())return;if(caret_!=anchor_)kind=0;caretUpstream_=false;const auto kept=value_.size()-std::size_t(hi-lo);const auto remaining=maxLength_>kept?maxLength_-kept:0;if(text.size()>remaining)text.resize(remaining);value_.replace(lo,hi-lo,text);caret_=anchor_=lo+int(text.size());const auto after=inputState();if(kind&&kind==editGroup_&&!undo_.empty()&&undo_.back().kind==kind&&undo_.back().after.text==before.text&&undo_.back().after.caret==before.caret&&before.caret==before.anchor)undo_.back().after=after;else undo_.push_back({before,after,kind});redo_.clear();editGroup_=kind;reveal();if(changed)changed(value_);notifySelection();}

public:
 std::function<void(const std::u32string&)> changed;std::function<void()> cancel,selectionChanged;
 PixelTextArea(const PixelFont& f,const Skin& s):ui::Widget(ui::kGenericWidget),font_(f),skin_(s){setFocusStop(true);setTransparent(true);}
 void setMaxLength(std::size_t limit){maxLength_=limit;}
 void setValue(const std::u32string& value){wordDrag_.reset();dragging_=false;if(hasCapture())releaseMouse();caretUpstream_=false;preferredX_=-1;value_=value.substr(0,maxLength_);caret_=anchor_=int(value_.size());scroll_=0;undo_.clear();redo_.clear();editGroup_=0;invalidate();notifySelection();}
 const std::u32string& value()const{return value_;}
 std::pair<int,int> selectionRange()const{return {std::min(caret_,anchor_),std::max(caret_,anchor_)};}
 void setSelectionRange(int from,int to){caretUpstream_=false;preferredX_=-1;editGroup_=0;anchor_=std::clamp(from,0,int(value_.size()));caret_=std::clamp(to,0,int(value_.size()));reveal();notifySelection();}
 bool undoLocal(){editGroup_=0;if(undo_.empty())return false;auto edit=std::move(undo_.back());undo_.pop_back();restoreInput(edit.before);redo_.push_back(std::move(edit));return true;}
 bool redoLocal(){editGroup_=0;if(redo_.empty())return false;auto edit=std::move(redo_.back());redo_.pop_back();restoreInput(edit.after);undo_.push_back(std::move(edit));return true;}
 bool onProcessMessage(ui::Message* msg)override;
 void onPaint(ui::PaintEvent& ev)override;
};
// Shared verbatim with TextToolDialog: physical delta, bottom grip and capture.
class TextAreaResizeGrip final:public ui::Widget {
 const Skin& skin_;std::function<void(int)> drag_;bool held_=false;int startY_=0,lastDelta_=0;
public:
 TextAreaResizeGrip(const Skin& skin,std::function<void(int)> drag):ui::Widget(ui::kGenericWidget),skin_(skin),drag_(std::move(drag)){setTransparent(true);setFocusStop(false);}
 void onResize(ui::ResizeEvent& event)override{setBoundsQuietly(event.bounds());}
 void onPaint(ui::PaintEvent& event)override{auto& g=*event.graphics();PhysicalViewportClip clip(g,clientBounds());UiPaintScale scale(g);const auto r=uiLogical(clientBounds());g.fillRect(skin_["background"],{r.x,r.y+2,r.w,std::max(0,r.h-2)});}
 bool onProcessMessage(ui::Message* message)override{auto mouse=dynamic_cast<ui::MouseMessage*>(message);if(!mouse)return ui::Widget::onProcessMessage(message);if(message->type()==ui::kMouseDownMessage&&mouse->left()){held_=true;startY_=mouse->position().y;lastDelta_=0;captureMouse();return true;}if(held_&&message->type()==ui::kMouseMoveMessage){const int delta=mouse->position().y-startY_;drag_(delta-lastDelta_);lastDelta_=delta;return true;}if(held_&&message->type()==ui::kMouseUpMessage){held_=false;releaseMouse();return true;}if(held_&&message->type()==ui::kFocusLeaveMessage){held_=false;releaseMouse();return true;}return ui::Widget::onProcessMessage(message);}
};

}
