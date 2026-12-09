#pragma once
#include "native_widgets.h"
#include "ui/paint_event.h"
#include "ui/resize_event.h"
#include "os/system.h"
namespace moon::editor {
// PalettePanel's complete, gap-free color overview in a single native button.
// Only the visible preview strip is rasterized. Hover never rebuilds colors.
class StoredPaletteCard : public PixelButton {
 const PixelFont& font_;const Skin& skin_;std::vector<std::uint32_t> colors_;
 std::u32string title_,count_,visibleTitle_;os::SurfaceRef cache_;
 int columns_=1,size_=12,cacheFirst_=-1,cacheRows_=0,cacheWidth_=0;
 std::uint64_t theme_=0;std::size_t builds_=0;
public:
 // The shared button material has a two-pixel frame.
 static constexpr int inset=2+UiSpacing::related;
 static constexpr int gap=UiSpacing::related;
 static constexpr int previewTop=inset+UiSpacing::labelHeight+gap;
 StoredPaletteCard(const PixelFont& f,const Skin& s,std::function<void()> click):PixelButton(f,s,U"",std::move(click)),font_(f),skin_(s){}
 void receive(std::u32string title,std::u32string count,const std::vector<std::uint32_t>& colors){if(title_==title&&count_==count&&colors_==colors)return;title_=std::move(title);count_=std::move(count);caption=title_;if(colors_!=colors){colors_=colors;cache_.reset();}ui::ResizeEvent resize(this,bounds());onResize(resize);invalidate();}
 int heightForWidth(int width)const{const int n=colors_.size()>128?5:colors_.size()>64?7:colors_.size()>32?9:12;const int columns=std::max(1,(width-2*inset-UiSpacing::sharedBorder)/(n+1));return previewTop+int((colors_.size()+columns-1)/columns)*(n+1)+UiSpacing::sharedBorder+inset;}
 void onResize(ui::ResizeEvent& e)override{setBoundsQuietly(e.bounds());const int width=bounds().w/uiScale;size_=colors_.size()>128?5:colors_.size()>64?7:colors_.size()>32?9:12;columns_=std::max(1,(width-2*inset-UiSpacing::sharedBorder)/(size_+1));visibleTitle_=title_;const int available=std::max(0,width-2*inset-font_.measure(count_)-gap);while(!visibleTitle_.empty()&&font_.measure(visibleTitle_+(visibleTitle_==title_?U"":U"…"))>available)visibleTitle_.pop_back();if(visibleTitle_!=title_)visibleTitle_+=U"…";}
 void releasePreview(){cache_.reset();}
 std::size_t previewBuilds()const{return builds_;}
 std::size_t previewBytes()const{return cache_?std::size_t(cache_->width())*cache_->height()*4:0;}
 int previewColumns()const{return columns_;}
 int previewSize()const{return size_;}
 void onPaint(ui::PaintEvent& event)override{
  const auto label=caption;caption.clear();PixelButton::onPaint(event);caption=label;
  auto& g=*event.graphics();g.saveClip();if(paletteViewport)g.clipRect(paletteViewport().offset(-bounds().origin()));
  UiPaintScale scale(g);
  const auto r=uiLogical(clientBounds());
  const auto titleInk=font_.inkBounds(visibleTitle_), countInk=font_.inkBounds(count_);
  const int titleCenter=r.y+inset+UiSpacing::labelHeight/2;
  font_.draw(g,visibleTitle_,r.x+inset-titleInk.x,titleCenter-titleInk.h/2-titleInk.y,skin_[isEnabled()?"text":"muted"]);
  font_.draw(g,count_,r.x2()-inset-countInk.x2(),titleCenter-countInk.h/2-countInk.y,skin_["muted"]);
  const auto view=paletteViewport?paletteViewport():bounds();const int step=size_+1,total=int((colors_.size()+columns_-1)/columns_);
  const int first=std::clamp((view.y-bounds().y-(previewTop+UiSpacing::sharedBorder)*uiScale)/(step*uiScale),0,total),last=std::clamp((view.y2()-bounds().y-previewTop*uiScale+step*uiScale-1)/(step*uiScale),first,total);
  const int width=columns_*step+1,rows=last-first;
  // Skin token changes invalidate the preview checkerboard too.
  const auto signature=std::uint64_t(std::uint32_t(skin_["checkerA"]))|(std::uint64_t(std::uint32_t(skin_["checkerB"]))<<32);
  if(rows&&(!cache_||cacheFirst_!=first||cacheRows_!=rows||cacheWidth_!=width||theme_!=signature)){
   cache_=os::instance()->makeRgbaSurface(width,rows*step+1);cache_->clear();ui::Graphics pixels(cache_);
   for(int row=first;row<last;++row)for(int col=0;col<columns_;++col){const auto key=std::size_t(row)*columns_+col;if(key>=colors_.size())break;const int borderX=col*step,borderY=(row-first)*step;pixels.fillRect(gfx::rgba(0,0,0),{borderX,borderY,step+1,step+1});const int x=borderX+1,y=borderY+1;const auto value=colors_[key];if((value>>24)!=255)for(int cy=0;cy<size_;cy+=4)for(int cx=0;cx<size_;cx+=4)pixels.fillRect(skin_[((cx/4+cy/4)%2)?"checkerA":"checkerB"],{x+cx,y+cy,std::min(4,size_-cx),std::min(4,size_-cy)});pixels.fillRect(gfx::rgba(value&255,(value>>8)&255,(value>>16)&255,value>>24),{x,y,size_,size_});}
   cacheFirst_=first;cacheRows_=rows;cacheWidth_=width;theme_=signature;++builds_;
  }
  if(rows&&cache_)g.drawRgbaSurface(cache_.get(),r.x+inset,r.y+previewTop+first*step);
  g.restoreClip();
 }
};
}
