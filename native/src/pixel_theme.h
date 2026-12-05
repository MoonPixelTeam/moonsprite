#pragma once
#include "ui/theme.h"
#include "theme_atlas.h"
#include "text/font.h"
#include <string>
namespace moon {struct Skin;class PixelFont;}
namespace moon::editor {
class PixelTheme : public ui::Theme {

  text::FontRef font_;
  const PixelFont* tooltipFont_=nullptr;

public:
  explicit PixelTheme(const std::string& path);
  ~PixelTheme() override;
  void setTooltipFont(const PixelFont&);

  const Skin* skin=nullptr;
  int getScrollbarSize() override;
  gfx::Size getCaretSize(ui::Widget*) override;
  text::FontRef getDefaultFont() const override;
  void paintScrollBar(ui::Graphics* g,const ui::Widget* widget,const ui::Style*,const ui::Style*,const gfx::Rect& track,const gfx::Rect& thumb) override;
  void getWindowMask(ui::Widget* widget,gfx::Region& region) override;
  void paintTooltip(ui::Graphics*,const ui::Widget*,const ui::Style*,const ui::Style*,const gfx::Rect&,int,const gfx::Rect&) override;
  void paintTextBox(ui::PaintEvent&) override;

};
}
