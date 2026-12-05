#pragma once
#include "native_widgets.h"
#include "native_control_motion.h"
#include <set>
#include "history_panel_model.h"
#include "ui/message.h"
#include "ui/resize_event.h"
#include <functional>
namespace moon {
struct HistoryListRow {std::size_t position=0;std::u32string label;bool current=false,future=false,checked=false;};
class HistoryList : public ui::Widget {
 const PixelFont& font_;const Skin& skin_;PixelScrollBar* bar_;std::vector<HistoryListRow> rows_;int scroll_=0,pressed_=-1,hover_=-1;bool checkbox_;
 using MotionKey=std::pair<std::size_t,std::u32string>;
 struct MotionRow{std::shared_ptr<ui_motion::WidgetState> state;gfx::Rect damage;};
 std::map<MotionKey,MotionRow> motion_;
 std::shared_ptr<ui_motion::WidgetState> rowMotion(const HistoryListRow& row,gfx::Rect rect){const MotionKey key{row.position,row.label};auto& entry=motion_[key];if(!entry.state){entry.state=ui_motion::WidgetState::create(*this);entry.state->repaint=[this,key]{if(auto found=motion_.find(key);found!=motion_.end())invalidateRect(found->second.damage);};}entry.damage=uiPhysical(rect).offset(bounds().origin());return entry.state;}
 int rowAt(gfx::Point p)const{const auto r=bounds();if(!r.contains(p)||p.x>=r.x2()-(bar_->isVisible()?7*uiScale:0))return -1;const int i=(p.y-r.y+scroll_)/rowHeight();return i>=0&&i<int(rows_.size())?i:-1;}
 void configure(){const auto r=bounds();scroll_=std::clamp(scroll_,0,maximumScroll());const bool show=int(rows_.size())*rowHeight()>r.h;bar_->setVisible(show);if(show){bar_->setBounds({r.x2()-8*uiScale,r.y+uiScale,7*uiScale,std::max(0,r.h-2*uiScale)});bar_->configure(int(rows_.size())*rowHeight(),r.h,scroll_);}}
public:
 std::function<void(std::size_t)> selected,checkboxActivated;std::function<void(int)> scrolled;std::u32string emptyText;
 HistoryList(const PixelFont& font,const Skin& skin,bool checkbox=false):ui::Widget(ui::kGenericWidget),font_(font),skin_(skin),checkbox_(checkbox){setTransparent(true);bar_=new PixelScrollBar(skin,true);addChild(bar_);bar_->changed=[this](int value){setScroll(value);};}
 int rowHeight()const{return 16*uiScale;}
 PixelScrollBar* scrollBar()const{return bar_;}
 const std::vector<HistoryListRow>& rows()const{return rows_;}
 int scroll()const{return scroll_;}
 int maximumScroll()const{return std::max(0,int(rows_.size())*rowHeight()-bounds().h);}
 void setScroll(int value){const int next=std::clamp(value,0,maximumScroll());if(next==scroll_)return;scroll_=next;configure();invalidate();if(scrolled)scrolled(scroll_);}
 void setRows(std::vector<HistoryListRow> rows,bool reveal=false){rows_=std::move(rows);std::set<MotionKey> live;for(const auto& row:rows_)live.insert({row.position,row.label});for(auto it=motion_.begin();it!=motion_.end();)if(!live.count(it->first))it=motion_.erase(it);else ++it;pressed_=-1;hover_=-1;if(reveal){for(std::size_t i=0;i<rows_.size();++i)if(rows_[i].current){scroll_=historyRevealScroll(int(i)*rowHeight(),int(i+1)*rowHeight(),scroll_,bounds().h,int(rows_.size())*rowHeight());break;}}configure();invalidate();}
 void choosePosition(std::size_t position){if(selected)selected(position);}
 void verifyMotionIdentity(){if(checkbox_)return;const auto prior=ui_motion::level;struct Restore{ui_motion::Level prior;~Restore(){ui_motion::configure(prior);}}restore{prior};ui_motion::configure(ui_motion::Level::Full);if(rows_.empty())throw std::runtime_error("History motion fixture has no rows");const auto saved=rows_;const auto key=MotionKey{rows_[0].position,rows_[0].label};auto first=rowMotion(rows_[0],{0,0,20,20});setRows(saved);if(rowMotion(rows_[0],{0,0,25,20})!=first)throw std::runtime_error("History stable key lost motion state");auto renamed=saved;renamed[0].label+=U" renamed";setRows(renamed);if(motion_.count(key))throw std::runtime_error("History replaced key retained old state");auto state=rowMotion(rows_[0],{0,0,20,20});const auto now=ui_motion::Clock::now();ui_motion::controlColor(*this,"identity-check",gfx::rgba(0,0,0),true,now,state);ui_motion::controlColor(*this,"identity-check",gfx::rgba(255,255,255),true,now,state);if(!state->timer.isRunning())throw std::runtime_error("History independent ink did not animate");ui_motion::configure(ui_motion::Level::Off);if(state->timer.isRunning())throw std::runtime_error("History Off retained Timer");setRows(saved);}

 void onResize(ui::ResizeEvent& ev)override{setBoundsQuietly(ev.bounds());configure();}
 bool onProcessMessage(ui::Message* msg)override{
  if(msg->type()==ui::kMouseWheelMessage){setScroll(scroll_+static_cast<ui::MouseMessage*>(msg)->wheelDelta().y*rowHeight()*3);return true;}
  if(msg->type()==ui::kMouseMoveMessage||msg->type()==ui::kMouseEnterMessage){const int i=rowAt(static_cast<ui::MouseMessage*>(msg)->position());if(i!=hover_){hover_=i;invalidate();}}
  if(msg->type()==ui::kMouseLeaveMessage){hover_=-1;invalidate();}
  if(msg->type()==ui::kMouseDownMessage){auto m=static_cast<ui::MouseMessage*>(msg);if(m->left()){pressed_=rowAt(m->position());if(pressed_>=0){captureMouse();invalidate();return true;}}}
  if(msg->type()==ui::kMouseUpMessage&&hasCapture()){releaseMouse();const int p=pressed_;pressed_=-1;const int next=rowAt(static_cast<ui::MouseMessage*>(msg)->position());invalidate();if(p>=0&&p==next){const auto key=rows_[p].position;if(checkboxActivated&&static_cast<ui::MouseMessage*>(msg)->position().x<bounds().x+17*uiScale)checkboxActivated(key);else if(selected)selected(key);}return true;}
  if(msg->type()==ui::kFocusLeaveMessage){pressed_=-1;hover_=-1;if(hasCapture())releaseMouse();invalidate();}
  return ui::Widget::onProcessMessage(msg);
 }
 void onPaint(ui::PaintEvent& ev)override{auto& g=*ev.graphics();UiPaintScale scale(g);const auto r=clientBounds();const auto logical=uiLogical(r);skin_.draw(g,"panel_content",logical);const int width=logical.w-(bar_->isVisible()?7:0);g.saveClip();g.clipRect({logical.x+1,logical.y+1,std::max(0,width-2),std::max(0,logical.h-2)});if(rows_.empty()&&!emptyText.empty())font_.draw(g,emptyText,logical.x+3,logical.y+3,skin_["muted"]);const int first=scroll_/rowHeight(),last=std::min(int(rows_.size()),(scroll_+r.h+rowHeight()-1)/rowHeight());const auto now=ui_motion::Clock::now();std::set<MotionKey> visibleKeys;for(int i=first;i<last;++i){const auto& row=rows_[i];visibleKeys.insert({row.position,row.label});const int y=logical.y+(i*rowHeight()-scroll_)/uiScale;gfx::Rect rr{logical.x,y,width,rowHeight()/uiScale};const auto state=!checkbox_&&g.display()?rowMotion(row,rr):std::shared_ptr<ui_motion::WidgetState>{};if(checkbox_){if(row.current)g.fillRect(skin_["panel"],rr);skin_.drawCheckbox(g,rr,row.checked,i==hover_,i==pressed_);}else ui_motion::stateMaterials(*this,g,"history-row",row.current?"selected":i==pressed_?"pressed":i==hover_?"hover":"normal",ui_motion::Channel::Fast,[&](const auto& visual){if(visual!="normal")skin_.draw(g,"button."+visual,rr);},now,state);const auto target=skin_[row.future?"muted":"text"];const auto ink=state?ui_motion::controlColor(*this,"history-ink",target,true,now,state):target;font_.draw(g,row.label,logical.x+(checkbox_?17:3),DialogLayout::centeredInkY(font_,row.label,y,rowHeight()/uiScale),ink);}if(g.display())for(auto it=motion_.begin();it!=motion_.end();)if(!visibleKeys.count(it->first))it=motion_.erase(it);else ++it;g.restoreClip();}
};
}
