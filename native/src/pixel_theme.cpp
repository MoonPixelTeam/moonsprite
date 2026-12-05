#include "pixel_theme.h"
#include "native_tooltip_policy.h"
#include "native_tooltip_content.h"
#include "pixel_font.h"
#include "ui/property.h"
#include "native_widgets.h"
#include "ui/graphics.h"
#include "ui/widget.h"
#include "ui/paint_event.h"
#include "ui/tooltips.h"
#include "ui_scale.h"
#include "text/font_mgr.h"
#include <stdexcept>
namespace moon::editor {
namespace {
struct TooltipLines {std::vector<std::u32string> rows;int width=0;};
TooltipLines tooltipLines(const PixelFont& font,const std::string& input,int width){
 TooltipLines out;std::u32string row;int advance=0;const auto text=unicodeText(input);auto flush=[&]{out.width=std::max(out.width,advance);out.rows.push_back(std::move(row));row.clear();advance=0;};
 // Existing native pixel glyph advances; wrap overflow-anywhere as the legacy
 // CSS does for long paths and CJK labels. Preserve explicit native line breaks.
 for(char32_t ch:text){if(ch==U'\r')continue;if(ch==U'\n'){flush();continue;}if(ch==U'\t')ch=U' ';const int n=font.measure(std::u32string(1,ch));if(advance&&advance+n>width)flush();row+=ch;advance+=n;}
 if(!row.empty()||out.rows.empty())flush();return out;
}
struct TooltipTextCache:ui::Property {std::string text;int width=-1;TooltipLines layout;TooltipTextCache():ui::Property("moonsprite.tooltip-lines"){};};
}
PixelTheme::~PixelTheme(){tooltips::policy().measure={};tooltips::policy().redundant={};}
void PixelTheme::setTooltipFont(const PixelFont& font){tooltipFont_=&font;tooltips::policy().redundant=[](ui::Widget* widget,const std::string& text){return widget&&tooltips::redundant(*widget,unicodeText(text));};tooltips::policy().measure=[&font](const std::string& text,int width){const auto layout=tooltipLines(font,text,std::max(1,width/uiScale));return std::pair<int,int>{layout.width*uiScale,(int(layout.rows.size())*12-2)*uiScale};};}
PixelTheme::PixelTheme(const std::string& path) {

    font_=fontMgr()->loadSpriteSheetFont(path.c_str(),10);

    if(!font_) throw std::runtime_error("Cannot load Fusion sprite font");

  }

int PixelTheme::getScrollbarSize() {return 7*uiScale;}

gfx::Size PixelTheme::getCaretSize(ui::Widget*) {return {uiScale,10*uiScale};}

text::FontRef PixelTheme::getDefaultFont() const { return font_; }

void PixelTheme::paintTooltip(ui::Graphics* g,const ui::Widget*,const ui::Style*,const ui::Style*,const gfx::Rect& bounds,int,const gfx::Rect&){
    if(!skin)return;
    UiPaintScale scale(*g);const auto r=uiLogical(bounds);
    skin->draw(*g,"tooltip",r);
}
void PixelTheme::paintTextBox(ui::PaintEvent& event){
    // Other native text surfaces own their paint. This is the existing MIT
    // tooltip TextBox using our loaded Fusion sprite font and theme colors.
    if(auto widget=dynamic_cast<ui::Widget*>(event.getSource());skin&&tooltipFont_&&widget&&dynamic_cast<ui::TipWindow*>(widget->parent())){
      const int width=std::max(1,widget->bounds().w/uiScale);auto cached=std::dynamic_pointer_cast<TooltipTextCache>(widget->getProperty("moonsprite.tooltip-lines"));if(!cached){cached=std::make_shared<TooltipTextCache>();widget->setProperty(cached);}if(cached->text!=widget->text()||cached->width!=width){cached->text=widget->text();cached->width=width;cached->layout=tooltipLines(*tooltipFont_,cached->text,width);}
      auto& g=*event.graphics();UiPaintScale scale(g);g.fillRect(gfx::rgba(41,121,255),uiLogical(widget->clientBounds()));int y=0;for(const auto& row:cached->layout.rows){tooltipFont_->draw(g,row,0,y,gfx::rgba(255,255,255));y+=12;}
    }else ui::Theme::paintTextBox(event);
}

void PixelTheme::paintScrollBar(ui::Graphics* g,const ui::Widget* widget,const ui::Style*,const ui::Style*,const gfx::Rect& track,const gfx::Rect& thumb) {

    if(!skin)return;const bool vertical=widget->align() & ui::VERTICAL;const std::string id=vertical?"scrollbar.vertical.":"scrollbar.horizontal.";

    {UiPaintScale scale(*g);skin->draw(*g,id+"track",uiLogical(track));}

    UiPaintScale scale(*g,thumb.origin());skin->draw(*g,id+(widget->hasMouse() || widget->isSelected()?"hover":"normal"),uiLogical(gfx::Rect(0,0,thumb.w,thumb.h)));

  }

void PixelTheme::getWindowMask(ui::Widget* widget,gfx::Region& region) {

    // laf subtracts this region when repainting widgets below popup windows.

    // Our native windows are rectangular; an empty mask leaves menus uncovered.

    // The complete rectangle must be painted; alpha corners reveal a freshly
    // restored host, rather than uninitialized native-window pixels.
    if(dynamic_cast<ui::PopupWindow*>(widget))widget->setTransparent(true);
    region=widget->bounds();


  }
}
