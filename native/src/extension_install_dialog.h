#pragma once
#include <filesystem>
#include <functional>
#include <string>
#include "gfx/rect.h"
namespace ui { class Display; }
namespace moon { class PixelFont; struct Skin; }
namespace moon::editor {
// Legacy useAppExtensions installer, hosted by the native shared dialog shell.
bool installExtensionPackage(const PixelFont&,const Skin&,const Skin&,ui::Display*,const gfx::Rect&,const std::filesystem::path&,const std::filesystem::path&,std::function<void(std::u32string)> installed={},int locale=0);
void checkExtensionInstallDialog(const PixelFont&,const Skin&,const Skin&,ui::Display*,const gfx::Rect&,const std::filesystem::path&);
}
