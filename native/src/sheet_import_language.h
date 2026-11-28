#pragma once
#include "native_preferences_language.h"
namespace moon {
inline std::u32string sheetImportText(ui::Widget& owner,const char* key){return preferenceMessage(owner,unicodeText(key));}
inline std::u32string sheetImportFailure(ui::Widget& owner,const std::string& error){const char* key=error=="Document changed during sprite sheet import"?"spriteSheetImport.changed":error=="Sprite sheet exceeds 10000 frames"?"spriteSheetImport.tooMany":error=="No complete sprite sheet tiles"?"spriteSheetImport.empty":nullptr;auto text=sheetImportText(owner,"spriteSheetImport.invalid");if(key)text+=U" "+sheetImportText(owner,key);else if(error!="Invalid native sprite sheet import parameters")text+=U" "+unicodeText(error);return text;}
inline const char* sheetImportFieldKey(int i){static const char* keys[]{"spriteSheetImport.x","spriteSheetImport.y","spriteSheetImport.width","spriteSheetImport.height","spriteSheetImport.paddingX","spriteSheetImport.paddingY","spriteSheetImport.columns","spriteSheetImport.rows"};return keys[i];}
inline int sheetImportSide(ui::Widget& owner,const PixelFont& font){int width=300;for(int i=0;i<8;++i)width=std::max(width,2*(font.measure(sheetImportText(owner,sheetImportFieldKey(i)))+8));for(auto key:{"spriteSheetImport.partialTiles","spriteSheetImport.choose"})width=std::max(width,font.measure(sheetImportText(owner,key))+30);return std::min(width,380);}
inline int sheetImportFormHeight(ui::Widget& owner,const PixelFont& font){return 330+12*int(preferenceLines(font,sheetImportText(owner,"spriteSheetImport.hint"),sheetImportSide(owner,font)).size());}
}
