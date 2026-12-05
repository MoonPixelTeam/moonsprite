#pragma once
#include "image_import_limits.h"
#include "gif_import.h"
#include "png_animation.h"
#include "include/codec/SkPngDecoder.h"
#include "include/core/SkData.h"
#include "include/core/SkColorSpace.h"
#include <filesystem>
#include <fstream>
#include <csetjmp>
#include <cstring>
#include <memory>
#include <algorithm>
#include <vector>
// Exact opaque libpng1.6 ABI declarations from the already-linked Skia
// dependency third_party/externals/libpng/png.h (PNG Reference Library License2).
// Its generated pnglibconf.h is not shipped with the bundled binary; no private
// struct layout or replacement PNG algorithm is used here.
extern "C" {
 struct png_struct_def;struct png_info_def;
 const char* png_get_libpng_ver(const png_struct_def*);
 png_struct_def* png_create_read_struct(const char*,void*,void (*)(png_struct_def*,const char*),void (*)(png_struct_def*,const char*));
 png_info_def* png_create_info_struct(const png_struct_def*);
 void png_destroy_read_struct(png_struct_def**,png_info_def**,png_info_def**);
 void* png_get_error_ptr(const png_struct_def*);void* png_get_io_ptr(const png_struct_def*);
 void png_set_read_fn(png_struct_def*,void*,void (*)(png_struct_def*,unsigned char*,std::size_t));
 void png_set_user_limits(png_struct_def*,std::uint32_t,std::uint32_t);
 void png_read_info(png_struct_def*,png_info_def*);
 std::uint32_t png_get_valid(const png_struct_def*,const png_info_def*,std::uint32_t);
 void png_set_strip_16(png_struct_def*);void png_set_palette_to_rgb(png_struct_def*);
 void png_set_expand_gray_1_2_4_to_8(png_struct_def*);void png_set_tRNS_to_alpha(png_struct_def*);
 void png_set_gray_to_rgb(png_struct_def*);void png_set_add_alpha(png_struct_def*,std::uint32_t,int);
 int png_set_interlace_handling(png_struct_def*);void png_read_update_info(png_struct_def*,png_info_def*);
 std::size_t png_get_rowbytes(const png_struct_def*,const png_info_def*);
 void png_read_row(png_struct_def*,unsigned char*,unsigned char*);void png_read_end(png_struct_def*,png_info_def*);
}
namespace moon {
// libpng handles the full native raster budget when SkCodec rejects a long
// dimension. All C++ ownership exists before setjmp; callbacks never jump across
// an allocated automatic C++ object, and the owner frees partially read state.
struct WidePngReader {
 png_struct_def* png=nullptr;png_info_def* info=nullptr;
 const unsigned char* bytes=nullptr;std::size_t size=0,at=0;
 std::jmp_buf jump;char message[192]{};
 ~WidePngReader(){if(png)png_destroy_read_struct(&png,&info,nullptr);}
 static void fail(png_struct_def* png,const char* message){auto& state=*static_cast<WidePngReader*>(png_get_error_ptr(png));std::strncpy(state.message,message?message:"Invalid PNG",sizeof(state.message)-1);std::longjmp(state.jump,1);}
 static void warning(png_struct_def*,const char*){}
 static void read(png_struct_def* png,unsigned char* output,std::size_t count){auto& state=*static_cast<WidePngReader*>(png_get_io_ptr(png));if(count>state.size-state.at)fail(png,"Truncated PNG data");std::memcpy(output,state.bytes+state.at,count);state.at+=count;}
};
inline void decodeNativePngRows(const SkData& data,std::vector<std::uint32_t>& pixels,int width,int height){
 if(data.size()<26)throw std::runtime_error("Truncated PNG header");
 auto owner=std::make_unique<WidePngReader>();auto& state=*owner;state.bytes=data.bytes();state.size=data.size();
 state.png=png_create_read_struct(png_get_libpng_ver(nullptr),&state,&WidePngReader::fail,&WidePngReader::warning);
 if(!state.png)throw std::bad_alloc();state.info=png_create_info_struct(state.png);if(!state.info)throw std::bad_alloc();
 pixels.assign(std::size_t(width)*height,0);
 if(setjmp(state.jump))throw std::runtime_error(std::string("Cannot decode PNG image: ")+state.message);
 png_set_read_fn(state.png,&state,&WidePngReader::read);
 png_set_user_limits(state.png,std::uint32_t(editableRasterMaxSide),std::uint32_t(editableRasterMaxSide));
 png_read_info(state.png,state.info);
 const unsigned depth=state.bytes[24],color=state.bytes[25];
 const bool transparency=png_get_valid(state.png,state.info,0x0010)!=0;
 if(depth==16)png_set_strip_16(state.png);
 if(color==3)png_set_palette_to_rgb(state.png);
 if(color==0&&depth<8)png_set_expand_gray_1_2_4_to_8(state.png);
 if(transparency)png_set_tRNS_to_alpha(state.png);
 if(color==0||color==4)png_set_gray_to_rgb(state.png);
 if(!(color&4)&&!transparency)png_set_add_alpha(state.png,255,1);
 const int passes=png_set_interlace_handling(state.png);png_read_update_info(state.png,state.info);
 if(png_get_rowbytes(state.png,state.info)!=std::size_t(width)*4)throw std::runtime_error("PNG expansion did not produce RGBA");
 for(int pass=0;pass<passes;++pass)for(int row=0;row<height;++row)png_read_row(state.png,reinterpret_cast<unsigned char*>(pixels.data()+std::size_t(row)*width),nullptr);
 png_read_end(state.png,state.info);
}
// Legacy png.ts::decodePng expands PNG storage to straight RGBA via UPNG.
// WIC scales opaque16-bit gray and drops gray tRNS RGB. Use the existing
// libpng row path for gray and1bit indexed to preserve hidden colors.
// User2026-11-26: standard-correct low-bit rows and indexed Adam7, rather
// than inherited UPNG defects; gray16 retains high-byte conversion.
// Wide rasters retain the existing Skia/libpng fallback and input budget.
inline bool readPngStorageRgba(const std::filesystem::path& path,std::vector<std::uint32_t>& pixels,int& w,int& h,unsigned maxSide=0){
 std::ifstream input(path,std::ios::binary);std::uint8_t header[26]{};
 if(!input.read(reinterpret_cast<char*>(header),sizeof(header)))return false;
 const std::uint8_t signature[]{137,80,78,71,13,10,26,10};
 if(!std::equal(std::begin(signature),std::end(signature),header)||header[8]||header[9]||header[10]||header[11]!=13||header[12]!='I'||header[13]!='H'||header[14]!='D'||header[15]!='R')return false;
 const auto be=[&](int at){return (std::uint32_t(header[at])<<24)|(std::uint32_t(header[at+1])<<16)|(std::uint32_t(header[at+2])<<8)|header[at+3];};
 const auto width=be(16),height=be(20);validateImportedImageDimensions(width,height);
 const bool gray=header[25]==0;const bool indexedOne=header[25]==3&&header[24]==1;const bool animated=pngFileHasAnimationControl(input);input.clear();
 if(width<=262144&&height<=262144&&!gray&&!indexedOne&&!animated)return false;
 if(maxSide&&(width>maxSide||height>maxSide))throw std::length_error("Image brushes must be 1..64 pixels");
 input.seekg(0,std::ios::end);const auto size=input.tellg();
 if(size<=0||std::uint64_t(size)>gif_import::workingBudget)throw std::length_error("PNG exceeds the native read budget");
 auto data=SkData::MakeUninitialized(std::size_t(size));if(!data)throw std::bad_alloc();input.seekg(0);
 if(!input.read(static_cast<char*>(data->writable_data()),std::streamsize(size)))throw std::runtime_error("Incomplete PNG file");
 if(data->size()<sizeof(header)||std::memcmp(data->bytes(),header,sizeof(header)))throw std::runtime_error("PNG changed during decode");
 if(animated){auto animation=readPngAnimation(data,true);if(!animation)throw std::runtime_error("Invalid APNG control");if(animation->frames.front().dispose==2)throw std::runtime_error("Legacy APNG cannot restore previous on first frame");w=int(width);h=int(height);pixels.assign(std::size_t(w)*h,0);for(std::size_t i=0;i<animation->frames.size();++i){const auto bytes=animation->framePng(i);const auto& frame=animation->frames[i];std::vector<std::uint32_t> patch;decodeNativePngRows(*SkData::MakeWithoutCopy(bytes.data(),bytes.size()),patch,int(frame.width),int(frame.height));if(!i)std::copy(patch.begin(),patch.end(),pixels.begin());}return true;}
 if(gray||indexedOne){w=int(width);h=int(height);decodeNativePngRows(*data,pixels,w,h);return true;}
 SkCodec::Result status;auto codec=SkPngDecoder::Decode(data,&status);
 if(!codec){w=int(width);h=int(height);decodeNativePngRows(*data,pixels,w,h);return true;}
 if(codec->dimensions().width()!=width||codec->dimensions().height()!=height)throw std::runtime_error("Cannot decode PNG image");
 if(codec->getFrameCount()!=1)throw std::runtime_error("Animated document import not migrated");
 w=int(width);h=int(height);pixels.resize(std::size_t(w)*h);
 const auto info=SkImageInfo::Make(w,h,kRGBA_8888_SkColorType,kUnpremul_SkAlphaType,nullptr);
 if(codec->getPixels(info,pixels.data(),std::size_t(w)*4)!=SkCodec::kSuccess)throw std::runtime_error("Invalid PNG image pixels");
 return true;
}
}
