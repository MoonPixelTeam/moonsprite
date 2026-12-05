#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>
#include "include/codec/SkEncodedOrigin.h"
#include "include/codec/SkPixmapUtils.h"
#include "include/core/SkPixmap.h"
#include "include/core/SkColorSpace.h"
#include "include/core/SkData.h"
#include "include/private/SkExif.h"
#include <zlib.h>
#include <cstring>
#include <cstdint>
#include <stdexcept>
#include <vector>
namespace moon {
// Chromium accepts only the first CRC-valid eXIf before IDAT, even when its
// TIFF is unusable. UPNG document/brush import deliberately does not call this.
inline int browserPngOrientation(const std::uint8_t* bytes,std::size_t size){
 const std::uint8_t signature[]{137,80,78,71,13,10,26,10};if(size<8||std::memcmp(bytes,signature,8))return 1;
 auto be=[&](std::size_t at){return (std::uint32_t(bytes[at])<<24)|(std::uint32_t(bytes[at+1])<<16)|(std::uint32_t(bytes[at+2])<<8)|bytes[at+3];};
 for(std::size_t at=8;size-at>=8;){const auto n=be(at);if(!std::memcmp(bytes+at+4,"IDAT",4))break;if(std::uint64_t(n)+12>size-at)return 1;
  if(!std::memcmp(bytes+at+4,"eXIf",4)&&std::uint32_t(crc32(0,bytes+at+4,n+4))==be(at+8+n)){
   SkEncodedOrigin origin=kTopLeft_SkEncodedOrigin;SkExifMetadata metadata(SkData::MakeWithoutCopy(bytes+at+8,n));return metadata.getOrigin(&origin)?int(origin):1;
  }at+=std::size_t(n)+12;
 }return 1;
}
// JPEG createImageBitmap's default from-image behavior, using the decoder's EXIF
// metadata and Skia's existing exact integer orientation copy (no resampling).
inline int wicImageOrientation(IWICBitmapFrameDecode* frame){
 Microsoft::WRL::ComPtr<IWICMetadataQueryReader> metadata;if(!frame||FAILED(frame->GetMetadataQueryReader(&metadata)))return 1;
 for(const auto key:{L"/app1/ifd/{ushort=274}",L"/ifd/{ushort=274}"}){PROPVARIANT value{};const auto hr=metadata->GetMetadataByName(key,&value);unsigned orientation=0;if(SUCCEEDED(hr)){if(value.vt==VT_UI2)orientation=value.uiVal;}PropVariantClear(&value);if(orientation>=1&&orientation<=8)return int(orientation);}
 return 1;
}
// Chromium's legacy WebP ImageBitmap path ignores EXIF. SkAnimatedImage
// respects it, so remove only this ignored metadata in its private decode copy;
// retain the original persisted bytes and the existing animation/loop caches.
inline sk_sp<SkData> browserWebpData(const std::uint8_t* bytes,std::size_t size){
 auto copy=[&]{return SkData::MakeWithCopy(bytes,size);};if(size<12||std::memcmp(bytes,"RIFF",4)||std::memcmp(bytes+8,"WEBP",4))return copy();
 auto word=[&](std::size_t at){return std::uint32_t(bytes[at])|(std::uint32_t(bytes[at+1])<<8)|(std::uint32_t(bytes[at+2])<<16)|(std::uint32_t(bytes[at+3])<<24);};const auto end=std::uint64_t(word(4))+8;if(end<12||end>size)return copy();std::size_t removed=0;
 for(std::size_t at=12;at<end;){if(end-at<8)return copy();const auto n=word(at+4);const auto length=8+std::uint64_t(n)+(n&1);if(length>end-at)return copy();if(!std::memcmp(bytes+at,"EXIF",4))removed+=std::size_t(length);at+=std::size_t(length);}
 if(!removed)return copy();auto result=SkData::MakeUninitialized(size-removed);if(!result)throw std::bad_alloc();auto out=static_cast<std::uint8_t*>(result->writable_data());std::memcpy(out,bytes,12);const auto length=word(4)-std::uint32_t(removed);for(int n=0;n<4;++n)out[4+n]=std::uint8_t(length>>(n*8));std::size_t written=12;
 for(std::size_t at=12;at<end;){const auto n=word(at+4);const auto length=8+std::size_t(n)+(n&1);if(std::memcmp(bytes+at,"EXIF",4)){std::memcpy(out+written,bytes+at,length);if(n>=10&&!std::memcmp(bytes+at,"VP8X",4))out[written+8]&=~8u;written+=length;}at+=length;}
 if(end<size)std::memcpy(out+written,bytes+end,size-std::size_t(end));return result;
}
template<class Element> void orientImageRgba(std::vector<Element>& pixels,int& width,int& height,int orientation){
 if(orientation<=1||orientation>8)return;
 if(width<1||height<1||std::uint64_t(width)*height*4!=std::uint64_t(pixels.size())*sizeof(Element))throw std::invalid_argument("Invalid orientation raster");
 const auto origin=static_cast<SkEncodedOrigin>(orientation);const bool swap=SkEncodedOriginSwapsWidthHeight(origin);const int nextWidth=swap?height:width,nextHeight=swap?width:height;
 std::vector<Element> result(pixels.size());const auto source=SkImageInfo::Make(width,height,kRGBA_8888_SkColorType,kUnpremul_SkAlphaType,nullptr),target=SkImageInfo::Make(nextWidth,nextHeight,kRGBA_8888_SkColorType,kUnpremul_SkAlphaType,nullptr);
 if(!SkPixmapUtils::Orient(SkPixmap(target,result.data(),std::size_t(nextWidth)*4),SkPixmap(source,pixels.data(),std::size_t(width)*4),origin))throw std::runtime_error("Cannot orient image pixels");
 pixels.swap(result);width=nextWidth;height=nextHeight;
}
}
