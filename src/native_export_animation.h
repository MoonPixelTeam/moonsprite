#pragma once
#include "ui/property.h"
#include "ui/widget.h"
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <vector>
#include <memory>
#include <string>
#include <stdexcept>
namespace moon {
// The extension reads the successful local GIF, preserving export range,
// direction, scale, trimming and encoder timing instead of re-encoding defaults.
struct NativeExportAnimation final:ui::Property {
 static constexpr const char* key="moonsprite.export-animation";
 std::uint64_t identity=0,revision=0;std::vector<std::uint8_t> bytes;std::string error;
 NativeExportAnimation():ui::Property(key){}
};
inline void rememberNativeExportAnimation(ui::Widget& owner,std::uint64_t identity,std::uint64_t revision,const std::filesystem::path& path){
 auto data=std::make_shared<NativeExportAnimation>();data->identity=identity;data->revision=revision;
 try{const auto size=std::filesystem::file_size(path);if(size>10000000)throw std::runtime_error("GIF超过10MB发布上限。");std::ifstream stream(path,std::ios::binary);data->bytes.resize(std::size_t(size));if(!stream.read(reinterpret_cast<char*>(data->bytes.data()),std::streamsize(size)))throw std::runtime_error("无法读取已导出的GIF。");}catch(const std::exception& e){data->bytes.clear();data->error=e.what();}
 owner.setProperty(data);
}
}
