#pragma once
#include "ui/property.h"
#include "os/surface.h"
#include "os/cursor.h"
#include "painting_cursor.h"
#include <map>
#include "gfx/point.h"
namespace os {class Window;}
namespace moon {
namespace editor {class Editor;}
bool applyNativePaintingPointer(editor::Editor&,os::Window&,gfx::Point,const char*);
// Reuse the exact material and focus already resolved by --cursors/theme.
struct PaintingCursorMaterials final:ui::Property {
 os::SurfaceRef cross,pixel;gfx::Point crossFocus,pixelFocus;bool nativeMovement=true;
 std::map<std::pair<int,int>,os::SurfaceRef> nativeImages;std::map<std::string,os::CursorRef> nativeCursors;
 PaintingCursorMaterials(os::SurfaceRef c,os::SurfaceRef p,gfx::Point cf,gfx::Point pf):ui::Property("moonsprite.painting-cursor-materials"),cross(std::move(c)),pixel(std::move(p)),crossFocus(cf),pixelFocus(pf){}
};
}
