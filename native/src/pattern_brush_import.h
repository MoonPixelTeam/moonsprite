#pragma once
#include "pattern_fill.h"
#include <filesystem>
#include <string>
namespace moon {
struct ImportedPatternBrush {std::string id;std::u32string name;PatternBrush brush;};
// brush-library-service.ts: filename.replace(/\.[^.]+$/u, '').trim().
// Match JS whitespace, including BOM/NBSP, while retaining internal spacing.
inline std::u32string importedBrushName(const std::filesystem::path& path,std::u32string fallback=U"笔刷"){
 auto name=path.filename().u32string();const auto dot=name.rfind(U'.');if(dot!=std::u32string::npos&&dot+1<name.size())name.erase(dot);
 const auto space=[](char32_t c){return (c>=9&&c<=13)||c==32||c==0xa0||c==0x1680||(c>=0x2000&&c<=0x200a)||c==0x2028||c==0x2029||c==0x202f||c==0x205f||c==0x3000||c==0xfeff;};
 const auto first=std::find_if_not(name.begin(),name.end(),space),last=std::find_if_not(name.rbegin(),name.rend(),space).base();return first<last?std::u32string(first,last):fallback;
}
// Port of brushes.ts createImageBrushFromRgba; source alpha is coverage and colors retain RGBA.
inline PatternBrush createPatternBrushFromRgba(int width,int height,const std::vector<std::uint8_t>& rgba){
 if(width<1||height<1||width>64||height>64)throw std::invalid_argument("Image brushes must be 1..64 pixels");
 if(rgba.size()!=std::size_t(width)*height*4)throw std::invalid_argument("Invalid image brush pixels");
 PatternBrush brush;brush.width=width;brush.height=height;brush.coverage.resize(std::size_t(width)*height);brush.colors.resize(brush.coverage.size());
 for(std::size_t i=0;i<brush.coverage.size();++i){brush.coverage[i]=rgba[i*4+3];brush.colors[i]=std::uint32_t(rgba[i*4])|(std::uint32_t(rgba[i*4+1])<<8)|(std::uint32_t(rgba[i*4+2])<<16)|(std::uint32_t(rgba[i*4+3])<<24);}return brush;
}
// Native raster adapter; format-specific decoding retains each legacy entry's
// pixel semantics, while imported file names share the same JS normalization.
ImportedPatternBrush importPatternBrush(const std::filesystem::path& path);
std::vector<std::uint8_t> encodePatternBrushPng(const PatternBrush& brush);
}
