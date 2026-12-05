#pragma once
#include "extension_js_forms.h"
namespace ui {class Widget;class MouseMessage;}
namespace moon {
class PixelFont;struct Skin;
bool nativeJsSpritesVisible();
bool nativeJsSpritesHandleMouse(const ui::MouseMessage&);
void checkNativeJsSprites(const PixelFont&,const Skin&,ui::Widget&,const std::filesystem::path&);
std::unique_ptr<extension::JsFormPresentation> makeNativeJsSprite(const PixelFont&,const Skin&,ui::Widget&,const extension::WindowDefinition&,extension::JsFormCallbacks);
}
