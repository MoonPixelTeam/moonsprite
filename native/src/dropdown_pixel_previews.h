#pragma once
#include "ui/property.h"
#include "ui/graphics.h"
#include <cstdint>
#include <functional>
#include <vector>
namespace ui { class Menu; }
namespace moon {
// Custom row content keeps the common dropdown's scrolling, hit testing and frame.
struct DropdownOptionContent final:ui::Property {
 static constexpr const char* key="moonsprite.dropdown-option-content";
 std::function<void(ui::Graphics&,gfx::Rect,int,gfx::Color)> paint;
 DropdownOptionContent():ui::Property(key){}
};
// The caller supplies raster content; the native dropdown owns menu interaction.
struct DropdownPixelPreviews final:ui::Property {
 static constexpr const char* key="moonsprite.dropdown-pixel-previews";
 int width=0,height=0;
 std::vector<std::vector<std::uint32_t>> rows;
 std::vector<int> separators;
 std::function<void(ui::Menu&)> opened;
 DropdownPixelPreviews():ui::Property(key){}
};
}
