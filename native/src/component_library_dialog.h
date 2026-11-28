#pragma once
#include "native_widgets.h"
#include <filesystem>
namespace moon {
void showComponentLibrary(const PixelFont&,const Skin&,const Skin&,
                          const std::filesystem::path& assets,ui::Display*,gfx::Rect,bool verify=false);
}
