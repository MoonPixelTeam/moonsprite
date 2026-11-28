#pragma once
#include "ui/graphics.h"
#include "gfx/path.h"
#include <vector>
#include <optional>
#include "include/core/SkRefCnt.h"
class SkImage;
namespace moon {
// canvas-adaptive-contrast.ts: filter the rendered backing pixel beneath each
// stroke fragment. Inputs and stroke width are display-relative physical pixels.
void drawCanvasAdaptiveContrast(ui::Graphics&,gfx::Path&,float strokeWidth);
void fillCanvasAdaptiveContrast(ui::Graphics&,gfx::Path&);
void fillCanvasAdaptiveContrast(ui::Graphics&,const std::vector<gfx::Rect>&);
void drawCanvasAdaptiveMask(ui::Graphics&,sk_sp<SkImage>,gfx::RectF,std::optional<gfx::Color> color={});
}
