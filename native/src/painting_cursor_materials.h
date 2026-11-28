#pragma once
#include "ui/property.h"
#include "os/surface.h"
#include "gfx/point.h"
namespace moon {
// Reuse the exact material and focus already resolved by --cursors/theme.
struct PaintingCursorMaterials final:ui::Property {
 os::SurfaceRef cross,pixel;gfx::Point crossFocus,pixelFocus;
 PaintingCursorMaterials(os::SurfaceRef c,os::SurfaceRef p,gfx::Point cf,gfx::Point pf):ui::Property("moonsprite.painting-cursor-materials"),cross(std::move(c)),pixel(std::move(p)),crossFocus(cf),pixelFocus(pf){}
};
}
