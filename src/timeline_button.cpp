#include "timeline_emphasis.h"
#include "timeline_button.h"
#include "native_ui_motion_widgets.h"
#include "ui_scale.h"
#include "color_picker_layout.h"
#include "ui/paint_event.h"
#include "ui/graphics.h"
#include <cstdlib>
#include "os/skia/skia_surface.h"
#include "include/core/SkColorFilter.h"
namespace moon {
void TimelineButton::setParentPainted(){
  timelineParentPainted=true;
  static const bool reference=std::getenv("MOONSPRITE_TIMELINE_REPLAY_REFERENCE")!=nullptr;
  if(reference)return;
  static const auto marker=std::make_shared<ui::Property>("moonsprite.parent-painted");
  if(!hasProperty("moonsprite.parent-painted"))setProperty(marker);
}
void TimelineButton::onInvalidateRegion(const gfx::Region& region){
  if(region.isEmpty()||!isVisible())return;
  if(!hasProperty("moonsprite.parent-painted")||!parent()){
    PixelButton::onInvalidateRegion(region);
    return;
  }
  // The host already draws every timeline cell in one cached composition.
  // Forward damage once instead of queuing one paint per invisible hit widget.
  static thread_local bool forwarding=false;
  if(forwarding)return;
  auto damage=region;
  damage&=gfx::Region(bounds());
  damage-=parent()->getUpdateRegion();
  if(damage.isEmpty())return;
  forwarding=true;
  struct Reset {bool& value;~Reset(){value=false;}} reset{forwarding};
  parent()->invalidateRegion(damage);
}
gfx::Rect TimelineButton::leadingControl(gfx::Rect row,int index,int scale){
  const int width=controlWidth*scale;
  return {row.x+index*width,row.y,width,row.h};
}
gfx::Rect TimelineButton::trailingControl(gfx::Rect row,int index,int scale){
  const int width=controlWidth*scale;
  return {row.x2()-(index+1)*width,row.y,width,row.h};
}
void TimelineButton::paintTimelineContent(ui::Graphics& g,gfx::Rect rc,gfx::Point physicalOffset,int celOpacity,bool gridBorder,bool backgroundProvided) {
  // The parent supplies the exact opaque base and one shared grid. Empty
  // inactive cells have no remaining primitives or animation state to paint.
  if(backgroundProvided&&!active&&!timelineSelected&&!timelineBackgroundHover&&!hasMouse()&&!isSelected()&&icon.empty()&&caption.empty()&&!timelineImage&&(!timelineCel||celOpacity==0)&&!timelineDisplayColor&&!timelineMaskCell)return;
  UiPaintScale scale(g,physicalOffset);
    const bool row=skinStyle=="timeline-row";g.saveClip();if(!gridBorder){auto inside=rc;inside.x+=1;inside.y+=1;inside.w=std::max(0,inside.w-1);inside.h=std::max(0,inside.h-1);g.clipRect(inside);}const auto materialBounds=gridBorder?rc:gfx::Rect(rc.x,rc.y,rc.w+1,rc.h+1);const bool material=backgroundProvided||skin_.draw(g,row?"timeline.row":"timeline.button",materialBounds);g.restoreClip();if(!material)g.fillRect(skin_[row?"timelineBackground":"panel"],rc);
    // Timeline states tint only the cell interior; grid and glyphs stay intact.
    if(row){
      const auto target=isSelected()?"active":(timelineBackgroundHover||hasMouse())?"hover":active?"active":"normal";
      const auto paintState=[&](const std::string& visual){
        if(visual!="normal")skin_.draw(g,"timeline."+visual,{rc.x+1,rc.y+1,rc.w-1,rc.h-1});
      };
      if(timelineImmediate)paintState(target);
      else{
        if(g.display()&&timelineParentPainted){
          auto state=ui_motion::WidgetState::get(*this);
          state->repaint=[this]{if(parent())parent()->invalidateRect(bounds());};
        }
        ui_motion::stateMaterials(*this,g,"timeline-row-background",target,ui_motion::Channel::Fast,paintState);
      }
    }
    auto textBounds=rc;
    const auto displayColor=timelineDisplayColor.value_or(0);
    const int displayAlpha=(displayColor>>24)*(timelineBackgroundHover?65:100)/100;
    if(row){
      // Fill all ancestor bands before painting any shared grid borders.
      for(const auto& color:timelineAncestorColors){
        const int width=std::min(timelineIndentWidth,std::max(0,textBounds.w));
        if(color&&(*color>>24)){auto c=*color;g.fillRect(gfx::rgba(c&255,(c>>8)&255,(c>>16)&255,c>>24),{textBounds.x,textBounds.y,width,textBounds.h});}
        textBounds.x+=width;textBounds.w-=width;
      }
      if(displayAlpha)g.fillRect(gfx::rgba(displayColor&255,(displayColor>>8)&255,(displayColor>>16)&255,displayAlpha),textBounds);
    }
    if(!row && !material){g.drawRect(skin_["timelineGrid"],rc);g.drawRect(skin_["timelineEdge"],gfx::Rect(rc.x+1,rc.y+1,rc.w-2,rc.h-2));}
    if(iconSkin && !icon.empty()){
      const bool inherited=(hasProperty("moonsprite.inherited-hidden-eye")||hasProperty("moonsprite.inherited-locked-control"));
      const auto ink=inherited?skin_["muted"]:timelineEmphasisInk(skin_,active||timelineSelected);
      const gfx::Rect glyph(rc.x+1+(rc.w-12)/2,rc.y+1+(rc.h-12)/2,11,11);
      // Reuse the sheet alpha and the same emphasis ink as the adjacent name.
      const bool leading=row||icon=="eye"||icon=="eyeOff"||icon=="lock"||icon=="unlock"||icon=="animation-auto-link-on"||icon=="animation-auto-link-off"||icon=="folder"||icon=="folderOpen";
      if(auto surface=dynamic_cast<os::SkiaSurface*>(g.getInternalSurface());surface&&leading){
        g.saveClip();g.clipRect(glyph);
        auto& canvas=surface->canvas();const int saved=canvas.getSaveCount();SkPaint tint;
        tint.setAlphaf((isEnabled()?1.f:.42f)*(inherited?.25f:1.f));
        tint.setColorFilter(SkColorFilters::Blend(SkColorSetARGB(gfx::geta(ink),gfx::getr(ink),gfx::getg(ink),gfx::getb(ink)),SkBlendMode::kSrcIn));
        canvas.saveLayer(nullptr,&tint);iconSkin->draw(g,icon,glyph,true);canvas.restoreToCount(saved);g.restoreClip();
      }else iconSkin->draw(g,icon+(isEnabled()&&(active||timelineSelected||timelineBackgroundHover||isSelected())?"":"-disabled"),glyph,true);
    }
    if(timelineCel&&celOpacity>0){
      const gfx::Rect marker(rc.x+(rc.w-7)/2+1,rc.y+(rc.h-7)/2+1,7,7);
      skin_.draw(g,"timeline.dot",marker,true,celOpacity);
    }
    if(active && !row)g.drawRect(skin_["accent"],gfx::Rect(rc.x+1,rc.y+1,rc.w-2,rc.h-2));
    if(row && gridBorder){
      auto band=rc;
      for(std::size_t level=0;level<timelineAncestorColors.size()&&band.w>0;++level){
        const int width=std::min(timelineIndentWidth,band.w);
        const auto color=timelineAncestorColors[level];
        if(color&&(*color>>24)){
          // Colored ancestors remain continuous; only close a finished group.
          g.fillRect(skin_["timelineGrid"],{band.x,band.y,1,band.h});
          if(timelineNextRowDepth<=int(level))g.fillRect(skin_["timelineGrid"],{band.x,band.y2(),width+1,1});
        }else skin_.draw(g,"timeline.cell",gfx::Rect(band.x,band.y,width+1,band.h+1));
        band.x+=width;band.w-=width;
      }
    }
    if(row && gridBorder && textBounds.w>0)skin_.draw(g,"timeline.cell",gfx::Rect(textBounds.x,textBounds.y,textBounds.w+1,textBounds.h+1));
    if(timelineImage){ui::Paint imagePaint;imagePaint.blendMode(os::BlendMode::SrcOver);imagePaint.skPaint().setAlpha(celOpacity);const int side=std::min({rc.w-2,rc.h-2,timelineImage->width()/uiScale});const gfx::Rect target(rc.x+(rc.w-side)/2,rc.y+(rc.h-side)/2,side,side);g.drawSurface(timelineImage.get(),gfx::Rect(0,0,timelineImage->width(),timelineImage->height()),target,os::Sampling(),&imagePaint);}
    if(!caption.empty()){
      g.saveClip();auto captionBounds=textBounds;captionBounds.w=std::max(0,captionBounds.w-timelineCaptionRightPadding);g.clipRect(captionBounds);
      const auto ink=font_.inkBounds(caption);
      const int x=centerCaption?rc.x+1+(rc.w-1-ink.w)/2-ink.x:rc.x+1+timelineCaptionPadding-(timelineCaptionPadding?ink.x:0);
      const int y=centerCaption?rc.y+1+(rc.h-1-ink.h)/2-ink.y:rc.y+(rc.h-(timelineSubtitle.empty()?10:20))/2;
      auto inkColor=timelineEmphasisInk(skin_,active||timelineSelected);
      if(row&&displayAlpha&&(active||timelineSelected)){
        const auto c=displayColor;const int alpha=displayAlpha;const auto base=skin_[active||timelineBackgroundHover?"background":"timelineBackground"];
        auto blend=[&](int foreground,int background){return (foreground*alpha+background*(255-alpha)+127)/255;};
        inkColor=pickerLightMarker(blend(c&255,gfx::getr(base)),blend((c>>8)&255,gfx::getg(base)),blend((c>>16)&255,gfx::getb(base)))?gfx::rgba(255,255,255):gfx::rgba(0,0,0);
      }
      font_.draw(g,caption,x,y,inkColor);
      if(!timelineSubtitle.empty())font_.draw(g,timelineSubtitle,x,y+10,inkColor);
      g.restoreClip();
    }return;
  }

void TimelineButton::onPaint(ui::PaintEvent& ev){
  if(skinStyle!="timeline" && skinStyle!="timeline-row"){PixelButton::onPaint(ev);return;}
  if(timelineParentPainted)return;
  auto& g=*ev.graphics();
  const auto viewport=paletteViewport?std::optional<gfx::Rect>(paletteViewport().offset(-bounds().origin())):std::nullopt;
  g.saveClip();if(viewport)g.clipRect(*viewport);
  paintTimelineContent(g,uiLogical(clientBounds()));g.restoreClip();
}
}
