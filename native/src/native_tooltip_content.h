#pragma once
#include "javascript_text.h"
#include "pixel_font.h"
#include "ui/property.h"
#include "ui/widget.h"
#include "ui/graphics.h"
namespace moon::tooltips {
// tooltip-content.ts: visible text excludes decorative imagery; preserve hints
// for clipped text. Record semantic layout, never the current dirty-paint clip.
struct VisibleText final:ui::Property {
 std::u32string text;bool clipped=false;gfx::Size size;
 VisibleText():ui::Property("moonsprite.tooltip-visible-text"){}
};
class PaintedText {
 const PixelFont& font_;std::shared_ptr<VisibleText> value_;gfx::Rect clip_;std::vector<gfx::Rect> clips_;
public:
 PaintedText(ui::Widget& owner,const PixelFont& font,gfx::Rect clip):font_(font),clip_(clip){value_=std::dynamic_pointer_cast<VisibleText>(owner.getProperty("moonsprite.tooltip-visible-text"));if(!value_){value_=std::make_shared<VisibleText>();owner.setProperty(value_);}value_->text.clear();value_->clipped=false;value_->size=owner.bounds().size();}
 void saveClip(){clips_.push_back(clip_);}
 void clipRect(gfx::Rect clip){clip_&=clip;}
 void restoreClip(){clip_=clips_.back();clips_.pop_back();}
 void draw(ui::Graphics& g,const std::u32string& text,int x,int y,gfx::Color color){
  font_.draw(g,text,x,y,color);value_->text+=text;
  if(text.empty())return;
  const auto ink=font_.inkBounds(text).offset(x,y);
  const auto extent=clip_.createUnion(ink);
  // Browser client/scroll sizes allow one CSS pixel of overflow. These are
  // logical pixel coordinates before the existing native2x transform.
  if(clip_.w>0&&clip_.h>0&&(extent.w>clip_.w+1||extent.h>clip_.h+1))value_->clipped=true;
 }
};
inline std::u32string normalized(std::u32string_view input){std::u32string text;bool space=false;for(auto c:input){if(javascriptWhitespace(c)){space=!text.empty();continue;}if(space)text+=U' ';space=false;text+=c;}return text;}
inline bool redundant(ui::Widget& anchor,const std::u32string& content){
 std::u32string visible;bool clipped=false;std::vector<ui::Widget*> pending{&anchor};
 while(!pending.empty()){auto widget=pending.back();pending.pop_back();if(!widget->isVisible())continue;
  if(auto text=std::dynamic_pointer_cast<VisibleText>(widget->getProperty("moonsprite.tooltip-visible-text"))){visible+=text->text;clipped=clipped||text->clipped||text->size!=widget->bounds().size();}
  const auto& children=widget->children();for(auto it=children.rbegin();it!=children.rend();++it)pending.push_back(*it);
 }
 const auto text=normalized(visible);return !text.empty()&&!clipped&&text==normalized(content);
}
}
