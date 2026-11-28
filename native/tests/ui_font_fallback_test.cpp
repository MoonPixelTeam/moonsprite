#include "pixel_font.h"
#include "ui_scale.h"
#include "os/system.h"
#include "ui/graphics.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
using namespace moon;
static void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
static void writeBmp(const os::SurfaceRef& s,const std::filesystem::path& path){
 std::ofstream out(path,std::ios::binary);const auto put=[&](unsigned n,int bytes){for(int i=0;i<bytes;++i)out.put(char(n>>(8*i)));};
 out.write("BM",2);put(54+s->width()*s->height()*4,4);put(0,4);put(54,4);put(40,4);put(s->width(),4);put(s->height(),4);put(1,2);put(32,2);put(0,4);put(s->width()*s->height()*4,4);for(int i=0;i<4;++i)put(0,4);
 for(int y=s->height()-1;y>=0;--y)for(int x=0;x<s->width();++x){const auto c=s->getPixel(x,y);out.put(char(gfx::getb(c)));out.put(char(gfx::getg(c)));out.put(char(gfx::getr(c)));out.put(char(255));}check(bool(out),"Cannot write owned specimen");
}
int wmain(int argc,wchar_t** argv){try{
 check(argc==3,"Expected assets and owned output paths");const std::filesystem::path assets=argv[1],output=argv[2];std::filesystem::create_directories(output);
 auto system=os::System::make();system->setAppMode(os::AppMode::GUI); // Surfaces only; no windows or input.
 PixelFont font((assets/"fusion-pixel-10px-monospaced-zh_hans.bdf").u8string());
 check(font.measure(U"Aa09 中文")==45,"Primary Fusion advances changed");
 for(char32_t c=0x410;c<=0x44f;++c)check(font.hasGlyph(c),"Missing Russian alphabet");
 check(font.hasGlyph(0x401)&&font.hasGlyph(0x451)&&font.hasGlyph(0x2047)&&!font.hasGlyph(0x1ffff),"Fallback coverage/unknown marker");
 // Independent BDF row reference for both primary and fallback glyphs.
 unsigned checked=0;
 for(const auto& file:{assets/"fusion-pixel-10px-monospaced-zh_hans.bdf",assets/"moonsprite-ui-fallback-10px.bdf"}){
  std::ifstream in(file);std::string line;char32_t code=0;int w=0,h=0,xoff=0,yoff=0,advance=0;bool bitmap=false;std::vector<unsigned> rows;
  while(std::getline(in,line)){
   if(!line.empty()&&line.back()=='\r')line.pop_back();
   if(line.rfind("STARTCHAR ",0)==0){rows.clear();bitmap=false;}
   else if(line.rfind("ENCODING ",0)==0)code=std::stoul(line.substr(9));
   else if(line.rfind("DWIDTH ",0)==0)advance=std::stoi(line.substr(7));
   else if(line.rfind("BBX ",0)==0){std::istringstream parse(line.substr(4));parse>>w>>h>>xoff>>yoff;}
   else if(line=="BITMAP")bitmap=true;
   else if(line=="ENDCHAR"){
    bitmap=false;const bool fallback=file.filename()=="moonsprite-ui-fallback-10px.bdf";
    if(!fallback&&code!=U'A'&&code!=U'中'&&code!=65534)continue;
    const std::u32string text(1,code);check(font.measure(text)==advance,"Glyph advance changed");
    for(int scale:{1,2}){
     uiScale=scale;auto image=os::instance()->makeRgbaSurface(40*scale,24*scale);image->clear();
     {ui::Graphics g(image);UiPaintScale scaling(g);font.draw(g,text,4,4,gfx::rgba(255,255,255));}
     for(int y=0;y<24*scale;++y)for(int x=0;x<40*scale;++x){const int gx=x/scale-4-xoff,gy=y/scale-4-(9-h-yoff);const bool ink=gx>=0&&gx<w&&gy>=0&&gy<h&&(rows[gy]&(1u<<(w-1-gx)));check((gfx::geta(image->getPixel(x,y))!=0)==ink,"Native raster differs from source BDF pixels");}
    }++checked;
   }else if(bitmap)rows.push_back(std::stoul(line,nullptr,16)>>(((w+7)/8)*8-w));
  }
 }
 check(checked==70,"Expected 67 fallback plus three primary glyph checks");
 font.smokeRasterEquivalent();
 const std::vector<std::u32string> samples={U"中文 English 日本語 한국어 Français",U"Deutsch Español Português Русский",U"АБВГДЕЁЖЗИЙКЛМНОПРСТУФХЦЧШЩЪЫЬЭЮЯ",U"абвгдеёжзийклмнопрстуфхцчшщъыьэюя",U"Сохранить Отмена Русский ⁇ 你好"};
 for(int scale:{1,2}){uiScale=scale;auto image=os::instance()->makeRgbaSurface(360*scale,80*scale);image->clear();{ui::Graphics g(image);UiPaintScale scaling(g);g.fillRect(gfx::rgba(23,26,33),{0,0,360,80});for(int i=0;i<int(samples.size());++i)font.draw(g,samples[i],6,5+i*14,gfx::rgba(225,229,238));}writeBmp(image,output/("font-"+std::to_string(scale)+"x.bmp"));}
 std::cout<<"Nine-language missing glyph coverage, 70 source glyph raster/advance checks at 1x/2x, full raster cache/alpha equivalence and specimens passed\n";return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
