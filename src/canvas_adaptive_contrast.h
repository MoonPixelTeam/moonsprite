#pragma once
#include "ui/graphics.h"
#include "gfx/path.h"
#include <vector>
#include <optional>
#include <utility>
#include "include/core/SkRefCnt.h"
#include "include/core/SkShader.h"
class SkImage;
class SkShader;
class SkShader;
namespace moon {
// canvas-adaptive-contrast.ts: filter the rendered backing pixel beneath each
// stroke fragment. Inputs and stroke width are display-relative physical pixels.
void drawBrushPreviewOutline(ui::Graphics&,gfx::Path&,float strokeWidth,std::optional<gfx::Color> color={},sk_sp<SkShader> artwork={},std::optional<std::pair<gfx::Color,gfx::Color>> checker={});
void drawCanvasAdaptiveContrast(ui::Graphics&,gfx::Path&,float strokeWidth,sk_sp<SkShader> artwork={});
void fillCanvasAdaptiveContrast(ui::Graphics&,gfx::Path&,sk_sp<SkShader> artwork={});
void fillCanvasAdaptiveContrast(ui::Graphics&,const std::vector<gfx::Rect>&,sk_sp<SkShader> artwork={});
void drawCanvasAdaptiveMask(ui::Graphics&,sk_sp<SkImage>,gfx::RectF,std::optional<gfx::Color> color={},sk_sp<SkShader> artwork={},std::optional<std::pair<gfx::Color,gfx::Color>> checker={});
}
