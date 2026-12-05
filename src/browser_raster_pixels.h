#pragma once
#include "include/core/SkPixmap.h"
#include "include/core/SkColorSpace.h"
#include <cstdint>
#include <stdexcept>
#include <vector>
namespace moon {
// raster-image.ts reads browser ImageBitmap pixels through an 8-bit Canvas.
// Reuse Skia's channel conversion, including both premultiplication roundings;
// UPNG document import does not use this browser pixel boundary.
template<class Element> void browserRasterCanvasRgba(std::vector<Element>& pixels,int width,int height,bool alreadyPremultiplied=false){
 if(width<1||height<1||std::uint64_t(width)*height*4!=std::uint64_t(pixels.size())*sizeof(Element))throw std::invalid_argument("Invalid browser raster pixels");
 const auto* bytes=reinterpret_cast<const std::uint8_t*>(pixels.data());bool transparent=false;
 for(std::size_t at=3;at<pixels.size()*sizeof(Element);at+=4)if(bytes[at]!=255){transparent=true;break;}if(!transparent)return;
 const auto straight=SkImageInfo::Make(width,height,kRGBA_8888_SkColorType,kUnpremul_SkAlphaType,nullptr),premul=straight.makeAlphaType(kPremul_SkAlphaType);const auto row=std::size_t(width)*4;
 std::vector<Element> canvas(pixels.size());if(alreadyPremultiplied)canvas.swap(pixels);else if(!SkPixmap(straight,pixels.data(),row).readPixels(premul,canvas.data(),row))throw std::runtime_error("Cannot draw browser raster pixels");
 if(!SkPixmap(premul,canvas.data(),row).readPixels(straight,pixels.data(),row))throw std::runtime_error("Cannot read browser raster pixels");
}
}
