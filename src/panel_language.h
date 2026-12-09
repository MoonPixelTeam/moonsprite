#pragma once
#include "native_preferences_language.h"
namespace moon {
inline std::u32string panelLanguageName(ui::Widget& owner,int id){
 if(id==14){static const char32_t* names[]{U"资源管理器",U"Explorer",U"エクスプローラー",U"탐색기",U"Explorateur",U"Explorer",U"Explorador",U"Explorador",U"Проводник"};const auto language=preferencesLanguage(owner);return names[language?std::clamp(language->locale,0,8):0];}
 static const char32_t* keys[]{U"panel.palette",U"native.panel.sv",U"panel.layers",U"panel.preview",U"native.panel.moon",U"native.panel.hs",U"native.panel.wheel",U"native.panel.normal",U"panel.history",U"panel.reference",U"tablet.assist",U"panel.tileset",U"panel.brushes",U"panel.freeTileInstances"};
 return id>=0&&id<14?preferenceMessage(owner,keys[id]):std::u32string{};
}
inline std::u32string panelLanguageFormat(std::u32string text,const std::u32string& name){if(auto at=text.find(U"{panel}");at!=std::u32string::npos)text.replace(at,7,name);return text;}
}
