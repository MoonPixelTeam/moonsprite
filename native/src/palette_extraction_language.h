#pragma once
#include "native_preferences_language.h"
namespace moon {
inline std::u32string extractionText(ui::Widget& owner,const char* key){return preferenceMessage(owner,unicodeText(key));}
inline std::u32string extractionFormat(std::u32string text,const std::u32string& name,std::size_t count=0){if(auto at=text.find(U"{name}");at!=std::u32string::npos)text.replace(at,6,name);if(auto at=text.find(U"{count}");at!=std::u32string::npos)text.replace(at,7,unicodeText(std::to_string(count)));return text;}
inline std::u32string extractionModeText(ui::Widget& owner,int mode,const std::u32string& activeName){const char* keys[]{"palette.extract.create","palette.extract.replace","palette.extract.append"};return extractionFormat(extractionText(owner,keys[std::clamp(mode,0,2)]),activeName.empty()?U"":U"“"+activeName+U"”");}
inline std::u32string extractionHint(ui::Widget& owner,int mode){const char* keys[]{"palette.extract.createHint","palette.extract.replaceHint","palette.extract.appendHint"};return extractionText(owner,keys[std::clamp(mode,0,2)]);}
inline int extractionWidth(ui::Widget& owner,const PixelFont& font){int width=360;for(auto key:{"palette.extractTitle","palette.extract.create","palette.extract.append"})width=std::max(width,font.measure(extractionText(owner,key))+40);return width;}
inline int extractionHintHeight(ui::Widget& owner,const PixelFont& font,int mode,int width){return 12*int(preferenceLines(font,extractionHint(owner,mode),width-12).size());}
}
