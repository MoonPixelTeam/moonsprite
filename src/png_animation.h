#pragma once
#include "gif_import.h"
#include "browser_raster_pixels.h"
#include "image_import_limits.h"
#include "layer_blend.h"
#include "include/codec/SkPngDecoder.h"
#include "include/core/SkColorSpace.h"
#include "include/core/SkData.h"
#include "include/core/SkPixmap.h"
#include <zlib.h>
#include <optional>
#include <cstring>
#include <limits>
#include <fstream>
#include <algorithm>
#include <vector>
namespace moon {
struct PngAnimation {
 struct Piece {std::size_t offset=0,count=0;};
 struct Frame {unsigned width=0,height=0,x=0,y=0,numerator=0,denominator=0,dispose=0,blend=0;std::vector<Piece> data;};
 sk_sp<SkData> source;unsigned width=0,height=0,plays=0;std::vector<Piece> shared;std::vector<Frame> frames;
 static std::uint32_t word(const std::uint8_t* p){return (std::uint32_t(p[0])<<24)|(std::uint32_t(p[1])<<16)|(std::uint32_t(p[2])<<8)|p[3];}
 static void write(std::uint8_t* p,std::uint32_t n){for(unsigned i=0;i<4;++i)p[i]=std::uint8_t(n>>(24-i*8));}
 static void chunk(std::vector<std::uint8_t>& out,const char* type,const std::uint8_t* data,std::size_t size){const auto at=out.size();out.resize(at+size+12);write(out.data()+at,unsigned(size));std::memcpy(out.data()+at+4,type,4);if(size)std::memcpy(out.data()+at+8,data,size);write(out.data()+at+8+size,std::uint32_t(crc32(0,out.data()+at+4,unsigned(size+4))));}
 std::vector<std::uint8_t> framePng(std::size_t index)const{const auto& f=frames.at(index);std::vector<std::uint8_t> bytes(source->bytes(),source->bytes()+8);std::uint8_t header[13];std::memcpy(header,source->bytes()+16,13);write(header,f.width);write(header+4,f.height);chunk(bytes,"IHDR",header,13);for(const auto& p:shared)bytes.insert(bytes.end(),source->bytes()+p.offset,source->bytes()+p.offset+p.count);for(const auto& p:f.data)chunk(bytes,"IDAT",source->bytes()+p.offset,p.count);chunk(bytes,"IEND",nullptr,0);return bytes;}
};
inline bool pngHasAnimationControl(const std::uint8_t* bytes,std::size_t size){if(!SkPngDecoder::IsPng(bytes,size))return false;for(std::size_t at=8;at<=size&&size-at>=8;){const auto n=PngAnimation::word(bytes+at);if(!std::memcmp(bytes+at+4,"acTL",4))return true;if(!std::memcmp(bytes+at+4,"IDAT",4))return false;if(std::uint64_t(n)+12>size-at)return false;at+=std::size_t(n)+12;}return false;}
inline bool pngFileHasAnimationControl(std::ifstream& input){input.seekg(8);std::uint64_t at=8;std::uint8_t header[8];while(at<gif_import::workingBudget&&input.read(reinterpret_cast<char*>(header),8)){const auto n=PngAnimation::word(header);if(!std::memcmp(header+4,"acTL",4))return true;if(!std::memcmp(header+4,"IDAT",4)||std::uint64_t(n)+12>gif_import::workingBudget-at)return false;input.seekg(std::streamoff(n)+4,std::ios::cur);at+=std::uint64_t(n)+12;}return false;}
inline std::optional<PngAnimation> readPngAnimation(sk_sp<SkData> source,bool storage=false){
 if(!source||!pngHasAnimationControl(source->bytes(),source->size()))return {};auto need=[](bool b){if(!b)throw std::runtime_error("Invalid APNG animation");};need(source->size()<=gif_import::workingBudget);const auto* bytes=source->bytes();const auto size=source->size();need(size>=33&&PngAnimation::word(bytes+8)==13&&!std::memcmp(bytes+12,"IHDR",4));PngAnimation result;result.source=std::move(source);result.width=PngAnimation::word(bytes+16);result.height=PngAnimation::word(bytes+20);validateImportedImageDimensions(result.width,result.height);if(std::uint64_t(result.width)*result.height*20>gif_import::workingBudget)throw std::length_error("APNG exceeds native animation working budget");unsigned declared=0,sequence=0;bool idat=false,control=false,ended=false;
 auto truncate=[&]{while(!result.frames.empty()&&result.frames.back().data.empty())result.frames.pop_back();need(!result.frames.empty());ended=true;};
 for(std::size_t at=8;at<size;){need(size-at>=12);const auto n=PngAnimation::word(bytes+at);need(std::uint64_t(n)+12<=size-at);const auto* tag=bytes+at+4;const auto* data=bytes+at+8;const bool valid=std::uint32_t(crc32(0,tag,n+4))==PngAnimation::word(data+n);if(!storage&&!valid&&std::memcmp(tag,"eXIf",4)){if(!std::memcmp(tag,"acTL",4))return {};if(!std::memcmp(tag,"fcTL",4)||!std::memcmp(tag,"fdAT",4)){truncate();break;}need(false);}
  if(!std::memcmp(tag,"acTL",4)){need(!control&&!idat&&n==8);declared=PngAnimation::word(data);result.plays=PngAnimation::word(data+4);if(!storage&&!declared)return {};control=true;}
  else if(!std::memcmp(tag,"fcTL",4)){need(control&&n==26);if(!storage&&result.frames.size()>=declared){truncate();break;}if(!storage&&PngAnimation::word(data)!=sequence){truncate();break;}++sequence;PngAnimation::Frame frame;frame.width=PngAnimation::word(data+4);frame.height=PngAnimation::word(data+8);frame.x=PngAnimation::word(data+12);frame.y=PngAnimation::word(data+16);frame.numerator=(unsigned(data[20])<<8)|data[21];frame.denominator=(unsigned(data[22])<<8)|data[23];frame.dispose=data[24];frame.blend=data[25];need(frame.width&&frame.height&&std::uint64_t(frame.x)+frame.width<=result.width&&std::uint64_t(frame.y)+frame.height<=result.height&&frame.dispose<=2&&frame.blend<=1&&result.frames.size()<10000);if(!idat)need(result.frames.empty()&&frame.width==result.width&&frame.height==result.height&&!frame.x&&!frame.y);if(!result.frames.empty())need(!result.frames.back().data.empty());result.frames.push_back(std::move(frame));}
  else if(!std::memcmp(tag,"IDAT",4)){need(control);if(!result.frames.empty()){need(result.frames.size()==1);result.frames.back().data.push_back({at+8,n});}idat=true;}
  else if(!std::memcmp(tag,"fdAT",4)){need(idat&&!result.frames.empty()&&n>=4);if(!storage&&PngAnimation::word(data)!=sequence){truncate();break;}++sequence;result.frames.back().data.push_back({at+12,n-4});}
  else if(!std::memcmp(tag,"IEND",4)){need(n==0);ended=true;break;}
  else if(!idat&&std::memcmp(tag,"IHDR",4)&&std::memcmp(tag,"eXIf",4))result.shared.push_back({at,std::size_t(n)+12});
  at+=std::size_t(n)+12;
 }need(control&&idat&&ended&&!result.frames.empty()&&!result.frames.back().data.empty());return result;
}
// Keep patches in straight RGBA. Reuse the existing legacy-derived normal
// layer compositor and native Canvas channel conversion, validated against
// browser PNG animation frames; premultiplied SrcOver rounds differently.
class PngAnimationPlayer {
 PngAnimation data_;std::vector<std::uint32_t> canvas_,previous_;std::size_t index_=0;std::uint64_t iteration_=0,due_=0,cycle_=0;bool finished_=false;
 std::uint64_t delay(std::size_t index)const{const auto& f=data_.frames[index];const auto milliseconds=std::uint64_t(f.numerator)*1000/(f.denominator?f.denominator:100);return milliseconds<=10?100000:milliseconds*1000;}
 void draw(std::size_t index){const auto& f=data_.frames[index];if(f.dispose==2)previous_=canvas_;else previous_.clear();const auto png=data_.framePng(index);SkCodec::Result status;auto codec=SkPngDecoder::Decode(SkData::MakeWithCopy(png.data(),png.size()),&status);if(!codec)throw std::runtime_error("Cannot decode APNG patch");std::vector<std::uint32_t> pixels(std::size_t(f.width)*f.height);const auto info=SkImageInfo::Make(int(f.width),int(f.height),kRGBA_8888_SkColorType,kUnpremul_SkAlphaType,nullptr);if(codec->getPixels(info,pixels.data(),f.width*4)!=SkCodec::kSuccess)throw std::runtime_error("Invalid APNG patch pixels");
  for(unsigned y=0;y<f.height;++y){const auto* source=pixels.data()+std::size_t(y)*f.width;auto* target=canvas_.data()+std::size_t(y+f.y)*data_.width+f.x;if(f.blend)blendLayerRow(target,source,f.width,1.0,LayerBlendMode::Normal);else std::copy_n(source,f.width,target);}index_=index;
 }
 void dispose(){const auto& f=data_.frames[index_];if(f.dispose==1){for(unsigned y=0;y<f.height;++y)std::fill_n(canvas_.begin()+std::size_t(y+f.y)*data_.width+f.x,f.width,0);}else if(f.dispose==2)canvas_=previous_;previous_.clear();}

 public:
 explicit PngAnimationPlayer(PngAnimation data):data_(std::move(data)){canvas_.resize(std::size_t(data_.width)*data_.height);for(std::size_t i=0;i<data_.frames.size();++i)cycle_+=delay(i);std::fill(canvas_.begin(),canvas_.end(),0);draw(0);due_=delay(0);}
 bool advance(std::uint64_t elapsed){if(finished_)return false;const auto ceiling=std::numeric_limits<std::uint64_t>::max()-cycle_;const auto micros=elapsed>ceiling/1000?ceiling:elapsed*1000;bool changed=false;const auto target=data_.plays?std::min<std::uint64_t>(micros/cycle_,data_.plays-1):micros/cycle_;if(target>iteration_){std::fill(canvas_.begin(),canvas_.end(),0);draw(0);iteration_=target;due_=target*cycle_+delay(0);changed=true;}while(micros>=due_){if(index_+1==data_.frames.size()){if(data_.plays&&iteration_+1>=data_.plays){finished_=true;break;}std::fill(canvas_.begin(),canvas_.end(),0);draw(0);++iteration_;}else{dispose();draw(index_+1);}due_+=delay(index_);changed=true;}return changed;}
 bool finished()const{return finished_;}
 unsigned width()const{return data_.width;}unsigned height()const{return data_.height;}
 void pixels(std::vector<std::uint32_t>& output)const{output=canvas_;browserRasterCanvasRgba(output,int(data_.width),int(data_.height));}

};
}
