#pragma once
#include "native_widgets.h"
namespace moon {
// View-only timeline state. Shared buttons know neither Cel metadata nor the
// timeline parent paint cache. Input continues through generic pointer hooks.
class TimelineButton : public PixelButton {
public:
  std::optional<std::uint32_t> timelineDisplayColor;
  std::vector<std::optional<std::uint32_t>> timelineAncestorColors;
  inline static constexpr int timelineIndentWidth=12;
  inline static constexpr int controlWidth=12;
  static gfx::Rect leadingControl(gfx::Rect row,int index,int scale);
  static gfx::Rect trailingControl(gfx::Rect row,int index,int scale);
  bool timelineCel=false;
  // LayerTimelineCells: masks have square slot markers, never utility icons
  // or ordinary cel balls. Activity and marker selection are independent.
  bool timelineMaskCell=false,timelineMaskMarkerSelected=false;
  bool timelineSelected=false;
  bool timelineBackgroundHover=false;
  bool timelineImmediate=false;
  std::u32string timelineSubtitle;
  bool timelineParentPainted=false,timelineVisible=false;
  void setParentPainted();
  void onInvalidateRegion(const gfx::Region& region) override;
  int timelineCaptionPadding=0,timelineCaptionRightPadding=0;
  os::SurfaceRef timelineImage;
  std::string timelineImageKey;
  std::function<void()> cancelTimelineImage;
  ~TimelineButton(){if(cancelTimelineImage)cancelTimelineImage();}
  // Visible next row closes only the colored ancestor bands that end here.
  int timelineNextRowDepth=0;
  using PixelButton::PixelButton;
  void paintTimelineContent(ui::Graphics& g,gfx::Rect rc,gfx::Point physicalOffset={},int celOpacity=255,bool gridBorder=true,bool backgroundProvided=false);
  void onPaint(ui::PaintEvent& ev) override;
};
}
