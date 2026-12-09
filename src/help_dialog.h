#pragma once
#include "native_widgets.h"
#include "ui/message.h"
#include "ui/resize_event.h"
#include <cwctype>
namespace moon {
class HelpPane final:public ui::Widget {
 const PixelFont& font_;const Skin& skin_;const bool framed_;PixelScrollBar* bar_;int offset_=0,total_=0,hover_=-1,pressed_=-1;
public:
 struct Block {std::u32string text;int target=-1;bool heading=false;};
private:
 struct Row {Block block;std::vector<std::u32string> lines;int y=0,h=0;};std::vector<Block> blocks_;std::vector<Row> rows_;
 std::vector<std::u32string> wrap(const std::u32string& text,int width)const{std::vector<std::u32string> result;std::u32string line;for(auto ch:text){if(ch==U'\n'){result.push_back(line);line.clear();continue;}if(!line.empty()&&font_.measure(line+ch)>width){result.push_back(line);line.clear();}line+=ch;}if(!line.empty()||result.empty())result.push_back(line);return result;}
 int rowAt(gfx::Point p)const{const auto r=bounds();if(!r.contains(p)||p.x>=r.x2()-9*uiScale)return -1;const int y=(p.y-r.y)/uiScale+offset_;for(int i=0;i<int(rows_.size());++i)if(rows_[i].block.target>=0&&y>=rows_[i].y&&y<rows_[i].y+rows_[i].h)return i;return -1;}
 void scrollTo(int value){offset_=std::clamp(value,0,std::max(0,total_-bounds().h/uiScale));bar_->configure(total_,std::max(1,bounds().h/uiScale),offset_);invalidate();}
 void reflow(){
  rows_.clear();
  const auto r=bounds();
  const int inset=framed_?3:0;
  int y=inset;
  const int width=std::max(1,r.w/uiScale-(framed_?15:9));
  for(const auto& block:blocks_){
   Row row;row.block=block;row.lines=wrap(block.text,width);row.y=y;
   const int linesHeight=int(row.lines.size())*12;
   row.h=framed_?std::max(textControlHeight,linesHeight+6):linesHeight;
   y+=row.h;
   if(framed_||&block!=&blocks_.back())y+=block.target>=0||(!framed_&&block.heading)?UiSpacing::related:UiSpacing::group;
   rows_.push_back(std::move(row));
  }
  total_=y+inset;
  bar_->setBounds({r.x2()-7*uiScale,r.y,7*uiScale,r.h});
  bar_->setVisible(total_>r.h/uiScale);
  scrollTo(offset_);
 }
public:
 int active=-1;std::function<void(int)> selected;
 HelpPane(const PixelFont& f,const Skin& s,bool framed=true):ui::Widget(ui::kGenericWidget),font_(f),skin_(s),framed_(framed){setTransparent(true);setFocusStop(true);bar_=new PixelScrollBar(s,true);addChild(bar_);bar_->wheelStep=36;bar_->changed=[this](int v){scrollTo(v);};}
 void setBlocks(std::vector<Block> blocks,bool reset=true){blocks_=std::move(blocks);if(reset)offset_=0;reflow();}
 void setActive(int target){active=target;invalidate();}
 int scroll()const{return offset_;}
 void onResize(ui::ResizeEvent& ev)override{setBoundsQuietly(ev.bounds());reflow();}
 bool onProcessMessage(ui::Message* msg)override{if(msg->type()==ui::kMouseWheelMessage){scrollTo(offset_+static_cast<ui::MouseMessage*>(msg)->wheelDelta().y*36);return true;}if(auto m=dynamic_cast<ui::MouseMessage*>(msg)){if(msg->type()==ui::kMouseMoveMessage){hover_=rowAt(m->position());invalidate();}if(msg->type()==ui::kMouseLeaveMessage){hover_=-1;invalidate();}if(msg->type()==ui::kMouseDownMessage&&m->left()){requestFocus();pressed_=rowAt(m->position());if(pressed_>=0){captureMouse();return true;}}if(msg->type()==ui::kMouseUpMessage&&hasCapture()){releaseMouse();const int previous=pressed_;pressed_=-1;if(previous>=0&&previous==rowAt(m->position())&&selected)selected(rows_[previous].block.target);invalidate();return true;}}
 if(msg->type()==ui::kKeyDownMessage){const auto k=static_cast<ui::KeyMessage*>(msg);const auto code=k->scancode();if(code==ui::kKeyUp||code==ui::kKeyDown){std::vector<int> keys;for(const auto& row:rows_)if(row.block.target>=0)keys.push_back(row.block.target);if(!keys.empty()&&selected){auto at=std::find(keys.begin(),keys.end(),active);int n=at==keys.end()?0:int(at-keys.begin());n=std::clamp(n+(code==ui::kKeyUp?-1:1),0,int(keys.size())-1);selected(keys[n]);for(const auto& row:rows_)if(row.block.target==keys[n]){if(row.y<offset_)scrollTo(row.y);else if(row.y+row.h>offset_+bounds().h/uiScale)scrollTo(row.y+row.h-bounds().h/uiScale);break;}}else scrollTo(offset_+(code==ui::kKeyUp?-36:36));return true;}if(code==ui::kKeyPageUp||code==ui::kKeyPageDown){scrollTo(offset_+(code==ui::kKeyPageUp?-1:1)*bounds().h/uiScale);return true;}}
 if(msg->type()==ui::kFocusLeaveMessage){pressed_=-1;if(hasCapture())releaseMouse();}return ui::Widget::onProcessMessage(msg);}
 void onPaint(ui::PaintEvent& ev)override{auto& g=*ev.graphics();UiPaintScale scale(g);const auto r=uiLogical(clientBounds());if(framed_)skin_.draw(g,"panel_content",r);
  const int edge=framed_?2:0;
  g.saveClip();g.clipRect({r.x+edge,r.y+edge,std::max(0,r.w-edge-9),std::max(0,r.h-2*edge)});for(int i=0;i<int(rows_.size());++i){const auto& row=rows_[i];const int y=r.y+row.y-offset_;if(y+row.h<r.y||y>=r.y2())continue;if(row.block.target>=0&&(row.block.target==active||i==hover_||i==pressed_))skin_.draw(g,row.block.target==active?"button.selected":i==pressed_?"button.pressed":"button.hover",{r.x+2,y,r.w-11,row.h});int yy=y+(framed_?3:0);for(const auto& text:row.lines){font_.draw(g,text,r.x+(framed_?4:0),yy,skin_[row.block.heading?"muted":"text"]);yy+=12;}}g.restoreClip();}
};

}
