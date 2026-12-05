#include "legacy_cursors.h"
#include "painting_cursor.h"
#include "os/window.h"
#include "canvas_reference_image.h"
#include <iomanip>
#include <cmath>
#include <fstream>
#include <algorithm>
#include <sstream>
#include <stdexcept>

namespace moon {
SkinBitmap legacyCustomCrosshairBitmap(std::uint32_t color){
 // Edge rasterizes the legacy 1px SVG hairline with half-covered endpoint
 // pixels. SkSVG square caps extend them to full coverage; butt preserves the
 // actual legacy bitmap (all 961 pixels checked against real Edge). The 3px
 // black keyline retains square caps. This is a renderer format adaptation.
 std::ostringstream svg;svg<<std::setprecision(17)<<"<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"31\" height=\"31\" viewBox=\"0 0 31 31\"><path d=\"M15.5 1.5v8M15.5 21.5v8M1.5 15.5h8M21.5 15.5h8\" stroke=\"#000\" stroke-width=\"3\" stroke-linecap=\"square\"/><path d=\"M15.5 1.5v8M15.5 21.5v8M1.5 15.5h8M21.5 15.5h8\" stroke=\"rgb("<<(color&255)<<","<<((color>>8)&255)<<","<<((color>>16)&255)<<")\" stroke-opacity=\""<<((color>>24)/255.)<<"\" stroke-width=\"1\" stroke-linecap=\"butt\"/></svg>";
 const auto text=svg.str();std::vector<std::uint8_t> bytes(text.begin(),text.end());auto image=decodeCanvasReferenceImage(canvasReferenceDataUrl(bytes,"image/svg+xml"));return {image.width,image.height,std::move(image.pixels)};
}
const char* legacyCustomCrosshairId(std::uint32_t color){thread_local std::string id;thread_local std::uint32_t previous=0;if(id.empty()||previous!=color){previous=color;id="custom-crosshair:"+std::to_string(color);}return id.c_str();}
const os::CursorRef& LegacyCursors::get(const std::string& id)const{
 constexpr const char* prefix="custom-crosshair:";
 if(id.rfind(prefix,0)!=0)return cursors_.at(id);
 const auto text=id.substr(std::char_traits<char>::length(prefix));std::size_t used=0;const auto number=std::stoull(text,&used);if(used!=text.size()||number>0xffffffffull)throw std::invalid_argument("Invalid legacy custom cursor color");const auto color=std::uint32_t(number);
 if(!custom_||customColor_!=color){auto bitmap=legacyCustomCrosshairBitmap(color);auto surface=os::instance()->makeRgbaSurface(bitmap.width,bitmap.height);if(!surface)throw std::bad_alloc();{os::SurfaceLock lock(surface.get());for(int y=0;y<bitmap.height;++y)for(int x=0;x<bitmap.width;++x){const auto p=bitmap.pixels[std::size_t(y)*bitmap.width+x];surface->putPixel(gfx::rgba(p&255,(p>>8)&255,(p>>16)&255,p>>24),x,y);}}auto cursor=os::instance()->makeCursor(surface.get(),{15,15},1);if(!cursor)throw std::runtime_error("Cannot create custom legacy crosshair");custom_=std::move(cursor);customColor_=color;sources_["custom"]={surface,{15,15}};for(auto it=scaled_.begin();it!=scaled_.end();)if(it->first.first=="custom")it=scaled_.erase(it);else ++it;}
 return custom_;
}
const os::CursorRef& LegacyCursors::preferred(const std::string& id,double scale,bool local)const {
 scale=std::clamp(scale,1.,4.);std::string source=id;if(local){const std::map<std::string,std::string> builtin={{"rotate","cursor-rotate.png"},{"selection-rotate-ne","cursor-selection-rotate-ne.png"},{"selection-rotate-se","cursor-selection-rotate-se.png"},{"selection-rotate-sw","cursor-selection-rotate-sw.png"},{"selection-rotate-nw","cursor-selection-rotate-nw.png"}};if(auto it=builtin.find(id);it!=builtin.end())if(sources_.count(it->second))source=it->second;}
 if(source==id&&scale==1)return get(id);if(id.rfind("custom-crosshair:",0)==0){get(id);source="custom";}const auto key=std::make_pair(source,int(std::round(scale*100)));if(auto it=scaled_.find(key);it!=scaled_.end())return it->second;const auto& input=sources_.at(source);auto surface=os::instance()->makeRgbaSurface(int(std::round(input.surface->width()*scale)),int(std::round(input.surface->height()*scale)));if(!surface)throw std::bad_alloc();{os::SurfaceLock lock(surface.get());os::SurfaceLock src(input.surface.get());for(int y=0;y<surface->height();++y)for(int x=0;x<surface->width();++x)surface->putPixel(input.surface->getPixel(cursorSourceCoordinate(x,input.surface->width(),surface->width()),cursorSourceCoordinate(y,input.surface->height(),surface->height())),x,y);}surface->setImmutable();auto cursor=os::instance()->makeCursor(surface.get(),{int(std::round(input.hotspot.x*scale)),int(std::round(input.hotspot.y*scale))},1);if(!cursor)throw std::runtime_error("Cannot create scaled legacy cursor");if(scaled_.size()>=64)scaled_.erase(scaled_.begin());return scaled_.emplace(key,std::move(cursor)).first->second;
}
void applyLegacyCursor(os::Window& window,const LegacyCursors& cursors,const char* id,double scale,bool local) {
 if(local&&(std::string(id)=="pencil-black"||std::string(id)=="pencil-white")){window.setCursor(os::NativeCursor::Crosshair);return;}
 const std::string role(id);if(role=="system-crosshair"||(local&&role.rfind("custom-crosshair:",0)==0)){window.setCursor(os::NativeCursor::Crosshair);return;}
 if(local){const std::map<std::string,os::NativeCursor> native={{"default",os::NativeCursor::Arrow},{"help",os::NativeCursor::Help},{"wait",os::NativeCursor::Wait},{"project",os::NativeCursor::Link},{"crosshair",os::NativeCursor::Crosshair},{"pixel-cross",os::NativeCursor::Crosshair},{"text",os::NativeCursor::IBeam},{"pointer",os::NativeCursor::Link},{"selection-black",os::NativeCursor::Crosshair},{"selection-white",os::NativeCursor::Crosshair},{"unavailable",os::NativeCursor::Forbidden},{"move",os::NativeCursor::Move},{"swatch-edge",os::NativeCursor::Arrow},{"selection-move",os::NativeCursor::Move},{"ew-resize",os::NativeCursor::SizeWE},{"ns-resize",os::NativeCursor::SizeNS},{"n-resize",os::NativeCursor::SizeNS},{"nwse-resize",os::NativeCursor::SizeNW},{"nesw-resize",os::NativeCursor::SizeNE}};if(auto it=native.find(role);it!=native.end()){window.setCursor(it->second);return;}}


  if(std::string(id)=="none") {

    // laf WindowWin stores a null HCURSOR to hide successfully, but its

    // boolean reports whether the handle is non-null, not operation success.

    window.setCursor(os::NativeCursor::Hidden);

    return;

  }

  if(!window.setCursor(cursors.preferred(id,scale,local)))throw std::runtime_error("Cannot apply legacy cursor");

}

LegacyCursors::LegacyCursors(const std::filesystem::path& directory,const SkinAssets* atlas) {
  std::ifstream input(directory/"cursors.txt");
  if(!input) throw std::runtime_error("Cannot load legacy cursor definitions");
  std::map<std::string,os::SurfaceRef> surfaces;
  std::map<std::string,os::CursorRef> handles;
  std::string line;
  while(std::getline(input,line)) {
    if(line.empty() || line[0]=='#') continue;
    std::istringstream row(line);std::string id,filename,extra;int x,y;
    if(!(row>>id>>filename>>x>>y) || row>>extra || cursors_.size()>=64 ||
       std::filesystem::path(filename).filename()!=std::filesystem::path(filename) ||
       std::filesystem::path(filename).extension()!=".png")
      throw std::runtime_error("Invalid legacy cursor definition");
    auto& surface=surfaces[filename];
    if(!surface) {
      auto key=std::filesystem::path(filename).stem().string();std::transform(key.begin(),key.end(),key.begin(),[](unsigned char c){return char(std::tolower(c));});
      const auto patch=atlas && atlas->patches.count("cursor."+key)?atlas->patches.at("cursor."+key):importSkinPng(directory/filename,64);const auto& bitmap=*patch.bitmap;
      if(bitmap.width!=32 || bitmap.height!=32) throw std::runtime_error("Legacy cursor must be 32 by 32 pixels");
      surface=os::instance()->makeRgbaSurface(bitmap.width,bitmap.height);
      if(!surface) throw std::runtime_error("Cannot allocate cursor surface");
      {os::SurfaceLock lock(surface.get());
        for(int py=0;py<bitmap.height;++py) for(int px=0;px<bitmap.width;++px) {
          const auto p=bitmap.pixels[py*bitmap.width+px];
          surface->putPixel(gfx::rgba(p&255,(p>>8)&255,(p>>16)&255,p>>24),px,py);
        }
      }
      surface->setImmutable();
    }
    if(x<0 || y<0 || x>=surface->width() || y>=surface->height()) throw std::runtime_error("Cursor hotspot outside image");
    const auto key=filename+":"+std::to_string(x)+":"+std::to_string(y);
    auto& handle=handles[key];
    // Legacy's default cursorScale=1 is independent of the interface scale.
    // Use OS cursors directly so laf's 2x UI scale doesn't double them again.
    if(!handle) handle=os::instance()->makeCursor(surface.get(),gfx::Point(x,y),1);
    if(!handle) throw std::runtime_error("Cannot create native legacy cursor");
    sources_.emplace(id,Source{surface,{x,y}});
    if(!cursors_.emplace(id,handle).second) throw std::runtime_error("Duplicate cursor definition");
  }
  // Native fallback artwork is explicitly registered by the real legacy table.
  for(const auto& item:std::vector<std::pair<const char*,gfx::Point>>{{"cursor-rotate.png",{12,22}},{"cursor-selection-rotate-ne.png",{16,16}},{"cursor-selection-rotate-se.png",{16,16}},{"cursor-selection-rotate-sw.png",{16,16}},{"cursor-selection-rotate-nw.png",{16,16}}}){if(!std::filesystem::is_regular_file(directory/item.first))continue;auto bitmap=importSkinPng(directory/item.first,32).bitmap;auto surface=os::instance()->makeRgbaSurface(bitmap->width,bitmap->height);if(!surface)throw std::bad_alloc();{os::SurfaceLock lock(surface.get());for(int y=0;y<bitmap->height;++y)for(int x=0;x<bitmap->width;++x){const auto p=bitmap->pixels[std::size_t(y)*bitmap->width+x];surface->putPixel(gfx::rgba(p&255,(p>>8)&255,(p>>16)&255,p>>24),x,y);}}surface->setImmutable();sources_.emplace(item.first,Source{surface,item.second});}
  if(input.bad()) throw std::runtime_error("Cannot read legacy cursor definitions");
  for(const auto* id:{"default","pencil-black","pencil-white","grab","grabbing"})
    if(!cursors_.count(id)) throw std::runtime_error("Required legacy cursor is missing");
}
}
