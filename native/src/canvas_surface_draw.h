#pragma once
#include "gfx/rect.h"
#include "os/surface.h"
#include "ui/graphics.h"
namespace moon {
// Existing native canvas cache blit, shared with import previews. Retains the
// ordinary cached path; clips/rebases only oversized virtual image bounds.
void drawVirtualRgbaSurface(ui::Graphics&,os::Surface&,const gfx::RectT<double>&,const os::Paint&);
}
