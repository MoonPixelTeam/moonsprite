#include "document.h"
#include "pattern_brush_import.h"
#include <iostream>
#include <stdexcept>
#define CHECK(x) do{if(!(x))throw std::runtime_error(#x);}while(false)
int wmain(int argc,wchar_t** argv){try{
 using namespace moon;
 for(const char32_t c:std::u32string(U" \t\n\v\f\r\u00a0\u1680\u2000\u2001\u2002\u2003\u2004\u2005\u2006\u2007\u2008\u2009\u200a\u2028\u2029\u202f\u205f\u3000\ufeff")){const auto filename=std::u32string(1,c)+U"名前  brush"+std::u32string(1,c)+U".PNG";CHECK(importedBrushName(std::filesystem::path(filename))==U"名前  brush");CHECK(importedBrushName(std::filesystem::path(std::u32string(1,c)+U".png"),U"Fallback")==U"Fallback");}
 CHECK(importedBrushName(L".png",U"Default")==U"Default");CHECK(importedBrushName(L"a.b.png")==U"a.b");CHECK(importedBrushName(L"name.")==U"name.");CHECK(importedBrushName(L"\u200bname\u200b.png")==U"\u200bname\u200b");CHECK(importedBrushName(L"\u0085name\u0085.png")==U"\u0085name\u0085");
auto rgba=createPatternBrushFromRgba(2,1,{1,2,3,0,4,5,6,128});CHECK(rgba.colors==std::vector<std::uint32_t>({0x00030201,0x80060504}));CHECK(rgba.coverage==std::vector<std::uint8_t>({0,128}));CHECK(rgba.intrinsicSize);
 bool bad=false;try{createPatternBrushFromRgba(65,1,{});}catch(const std::invalid_argument&){bad=true;}CHECK(bad);
 CHECK(argc==2);auto imported=importPatternBrush(argv[1]);CHECK(!imported.name.empty()&&imported.id.rfind("import:",0)==0);CHECK(imported.brush.width>0&&imported.brush.height>0);
 const auto owned=std::filesystem::absolute("brush-import-name-owned");std::filesystem::create_directories(owned);
 for(const auto filename:{L"\u00a0名前  brush\u3000.PNG",L".png"}){const auto file=owned/filename;std::filesystem::copy_file(argv[1],file,std::filesystem::copy_options::overwrite_existing);const auto named=importPatternBrush(file);CHECK(named.name==importedBrushName(file)&&named.brush.colors==imported.brush.colors);CHECK(named.id=="import:"+file.u8string());}
 auto& b=imported.brush;for(std::size_t i=0;i<b.colors.size();++i)CHECK(b.coverage[i]==b.colors[i]>>24);
 PatternFillOptions options;options.brushes={b};Document d(b.width,b.height);CHECK(d.fillPatternPixels({0,0},0,options));for(std::size_t i=0;i<b.colors.size();++i)CHECK(d.pixels()[i]==((b.colors[i]>>24)?b.colors[i]:0));d.undo();CHECK(!d.canUndo());d.redo();
 bad=false;try{importPatternBrush(L"not-present.png");}catch(const std::runtime_error&){bad=true;}CHECK(bad);
 std::cout<<"pattern image import checks passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
