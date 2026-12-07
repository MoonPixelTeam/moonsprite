#pragma once
#include "document.h"
#include "ui/property.h"
#include <utility>
#include <fstream>
#include <filesystem>
#include <optional>
namespace moon {
// Read only GIF block structure once per drag source; no raster decode on hover.
struct TimelineGifSource final:ui::Property {
  static constexpr const char* key="moonsprite.timeline-gif-source";
  std::filesystem::path path;std::optional<int> frames;
  explicit TimelineGifSource(std::filesystem::path value):ui::Property(key),path(std::move(value)){
    try{
      std::ifstream in(path,std::ios::binary);if(!in)return;
      const auto byte=[&](){const auto v=in.get();if(v==EOF)throw std::runtime_error("Truncated GIF");return v;};
      const auto skip=[&](std::streamoff size){in.seekg(size,std::ios::cur);if(!in)throw std::runtime_error("Invalid GIF block");};
      char signature[6];if(!in.read(signature,6)||(std::string(signature,6)!="GIF87a"&&std::string(signature,6)!="GIF89a"))return;
      skip(4);const int packed=byte();skip(2);if(packed&128)skip(3*(1<<((packed&7)+1)));
      const auto blocks=[&](){for(int size=byte();size;size=byte())skip(size);};
      int count=0;for(;;){const int kind=byte();if(kind==0x3b){if(count)frames=count;break;}if(kind==0x21){byte();blocks();}else if(kind==0x2c){skip(8);const int flags=byte();if(flags&128)skip(3*(1<<((flags&7)+1)));byte();blocks();if(++count>10000)break;}else break;}
    }catch(const std::exception&){}
  }
};
// User-specified two-axis GIF placement; stable row IDs survive a layout pass.
struct TimelineGifPlacement final:ui::Property {
  static constexpr const char* key="moonsprite.timeline-gif-placement";
  int row=0;
  LayerPanelDropTarget target;
  bool intoLayer()const{return target.kind==LayerPanelDropTarget::Kind::Inside&&target.rowKind==LayerPanelKind::Layer;}
  TimelineGifPlacement(int row,LayerPanelDropTarget target):ui::Property(key),row(row),target(std::move(target)){}
};
}
