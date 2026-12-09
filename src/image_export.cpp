#include "atomic_file.h"
#include "image_export.h"
#include "image_export_prepare.h"
#include "layer_compositor.h"
#include "cel_properties.h"
#include "include/core/SkColorSpace.h"
#include "include/core/SkPixmap.h"
#include "include/core/SkStream.h"
#include "include/encode/SkJpegEncoder.h"
#include <zlib.h>
#include <cstring>
#include <fstream>
#include <limits>
#include <unordered_map>
namespace moon {namespace {
void be(std::vector<std::uint8_t>& out,std::uint32_t n){for(int i=3;i>=0;--i)out.push_back(std::uint8_t(n>>(i*8)));}
void chunk(std::vector<std::uint8_t>& out,const char* type,const std::vector<std::uint8_t>& data){be(out,std::uint32_t(data.size()));auto begin=out.size();out.insert(out.end(),type,type+4);out.insert(out.end(),data.begin(),data.end());be(out,std::uint32_t(crc32(0,out.data()+begin,uInt(data.size()+4))));}

}
std::u32string staticLayerExportStem(const Document& d,const std::string& layerId){
 // legacy document-files sanitizeFileStem + document-file-service layer stem.
 auto sanitize=[](std::u32string name,std::u32string fallback){auto dot=name.find_last_of(U'.');if(dot!=std::u32string::npos){auto ext=name.substr(dot+1);for(auto& c:ext)if(c>=U'A'&&c<=U'Z')c+=32;for(auto known:{U"moonsprite",U"aseprite",U"ase",U"png",U"jpg",U"jpeg",U"webp",U"bmp",U"svg",U"gif",U"ico",U"psd"})if(ext==known){name.resize(dot);break;}}for(auto& c:name)if(std::u32string(U"\\/:*?\"<>|").find(c)!=std::u32string::npos)c=U'_';auto space=[](char32_t c){return c==U' '||c>=9&&c<=13||c==0xa0||c==0x1680||c>=0x2000&&c<=0x200a||c==0x2028||c==0x2029||c==0x202f||c==0x205f||c==0x3000||c==0xfeff;};while(!name.empty()&&space(name.front()))name.erase(name.begin());while(!name.empty()&&space(name.back()))name.pop_back();return name.empty()?fallback:name;};
 const auto& layers=d.timeline().state().layers;auto it=std::find_if(layers.begin(),layers.end(),[&](const auto& l){return l.id==layerId;});
 if(it==layers.end())return sanitize(d.name(),U"MoonSprite-export");auto index=std::to_string(it-layers.begin()+1);
 return sanitize(d.name(),U"MoonSprite-export")+U"-"+sanitize(it->name,U"layer-"+std::u32string(index.begin(),index.end()));
}
static StaticImageExport compositeStaticImage(const Document& d,StaticImageExportOptions options,bool bmp){
 if(d.active())throw std::runtime_error("Commit or cancel the active operation before exporting");
 CompositeRegion r{0,0,d.width(),d.height()};if(options.selection){if(!d.selection())throw std::runtime_error("No pixel selection to export");const auto& s=*d.selection();r={s.x,s.y,s.width,s.height};}
 if(!options.sliceId.empty()){if(options.selection||!options.layerId.empty())throw std::invalid_argument("Slice and other export targets are exclusive");const auto it=std::find_if(d.slices().begin(),d.slices().end(),[&](const auto& s){return s.id==options.sliceId;});if(it==d.slices().end())throw std::invalid_argument("Slice export target unavailable");const auto s=clampSliceRect(it->rect,d.width(),d.height());r={s.x,s.y,s.width,s.height};}
 if(!options.sliceId.empty()&&options.trim){options.trim=false;options.trimCommon=true;}
 // Invalid/missing layerId follows legacy documentForLayerExport: whole document.
 const bool layerTarget=!options.layerId.empty()&&d.timeline().hasLayer(options.layerId);
 const RasterColorContext colors(d.palette().entries,d.palette().order(),d.colorMode(),d.pixelFormat());
 auto pixels=compositeNormalRegion(d.timeline(),d.frame().id,r,{},nullptr,0,0,0,false,layerTarget?options.layerId:std::string{},{},nullptr,nullptr,&colors);
 // Worker common mode uses original document visible bounds before target isolation.
 if(options.trimCommon){if(auto visible=d.visibleContentBounds(false)){const int l=std::max(r.x,visible->x),t=std::max(r.y,visible->y),right=std::min(r.x+r.width,visible->x+visible->w),bottom=std::min(r.y+r.height,visible->y+visible->h);if(right>l&&bottom>t){const int w=right-l,h=bottom-t;std::vector<Pixel> crop(std::size_t(w)*h);for(int y=0;y<h;++y)std::copy_n(pixels.begin()+std::size_t(y+t-r.y)*r.width+l-r.x,w,crop.begin()+std::size_t(y)*w);pixels=std::move(crop);r={l,t,w,h};}}}
 else{
 if(bmp&&options.trim&&!layerTarget){if(auto visible=d.visibleContentBounds(false)){const int l=std::max(r.x,visible->x),t=std::max(r.y,visible->y),right=std::min(r.x+r.width,visible->x+visible->w),bottom=std::min(r.y+r.height,visible->y+visible->h);if(right>l&&bottom>t){const int w=right-l,h=bottom-t;std::vector<Pixel> crop(std::size_t(w)*h);for(int y=0;y<h;++y)std::copy_n(pixels.begin()+std::size_t(y+t-r.y)*r.width+l-r.x,w,crop.begin()+std::size_t(y)*w);pixels=std::move(crop);r={l,t,w,h};}}}
 if((!bmp||layerTarget)&&options.trim){int l=r.width,t=r.height,right=-1,bottom=-1;for(int y=0;y<r.height;++y)for(int x=0;x<r.width;++x)if(pixels[std::size_t(y)*r.width+x]>>24){l=std::min(l,x);t=std::min(t,y);right=std::max(right,x);bottom=std::max(bottom,y);}if(right>=0){const int w=right-l+1,h=bottom-t+1;std::vector<Pixel> crop(std::size_t(w)*h);for(int y=0;y<h;++y)std::copy_n(pixels.begin()+std::size_t(y+t)*r.width+l,w,crop.begin()+std::size_t(y)*w);pixels=std::move(crop);r.x+=l;r.y+=t;r.width=w;r.height=h;}}
 }
 if(options.selection)for(int y=0;y<r.height;++y)for(int x=0;x<r.width;++x)if(!selectionContains(d.selection(),r.x+x,r.y+y))pixels[std::size_t(y)*r.width+x]=(bmp||options.trimCommon)?0:(pixels[std::size_t(y)*r.width+x]&0xffffff);
 return {r.width,r.height,std::move(pixels)};
}

static int scaledPngDimension(int length,int percent){
 const auto scaled=(std::int64_t(length)*percent+50)/100;
 if(length<1||scaled>std::numeric_limits<int>::max())throw std::length_error("Invalid export dimensions");
 return int(std::max<std::int64_t>(1,scaled));
}

StaticImageExport prepareStaticImage(const Document& d,StaticImageExportOptions options,bool bmp){
 auto source=compositeStaticImage(d,options,bmp);
 const auto& pixels=source.pixels;
 const int percent=std::clamp(options.scalePercent,1,6400);
 StaticImageExport out;
 out.width=scaledPngDimension(source.width,percent);
 out.height=scaledPngDimension(source.height,percent);
 if(std::uint64_t(out.width)*out.height>64*1024*1024)throw std::runtime_error("Image exceeds native export memory budget");
 out.pixels.resize(std::size_t(out.width)*out.height);
 for(int y=0;y<out.height;++y){const int sy=int(std::uint64_t(y)*source.height/out.height);for(int x=0;x<out.width;++x){const int sx=int(std::uint64_t(x)*source.width/out.width);const auto value=pixels[std::size_t(sy)*source.width+sx];out.pixels[std::size_t(y)*out.width+x]=value;}}
 protectExportPixels(out.pixels,out.width,out.height,percent,options.protection);return out;
}
// Legacy core/png.ts encodeScaledPixels: putImageData replaces its earlier white fill.
// Chromium exports the replaced alpha pixels against black at quality 0.92.
JpegImageExport encodeImageJpeg(int width,int height,const std::vector<Pixel>& pixels){
 if(width<1||height<1||std::uint64_t(width)*height!=pixels.size()||pixels.size()>64*1024*1024)throw std::runtime_error("Invalid JPEG pixels");
 const auto info=SkImageInfo::Make(width,height,kRGBA_8888_SkColorType,kUnpremul_SkAlphaType,SkColorSpace::MakeSRGB());SkPixmap source(info,pixels.data(),std::size_t(width)*4);SkJpegEncoder::Options options;options.fQuality=92;options.fDownsample=SkJpegEncoder::Downsample::k420;options.fAlphaOption=SkJpegEncoder::AlphaOption::kBlendOnBlack;SkDynamicMemoryWStream stream;
 if(!SkJpegEncoder::Encode(&stream,source,options))throw std::runtime_error("JPEG encoding failed");JpegImageExport output;output.width=width;output.height=height;output.bytes.resize(stream.bytesWritten());stream.copyTo(output.bytes.data());return output;
}
JpegImageExport encodeStaticImageJpeg(const Document& document,StaticImageExportOptions options){const auto prepared=prepareStaticImage(document,options);return encodeImageJpeg(prepared.width,prepared.height,prepared.pixels);}
// Actual legacy core/palette.ts encodePalettePng default16px tiles and at most8 columns.
StaticImageExport encodePaletteImagePng(const std::vector<Pixel>& colors){if(colors.empty())throw std::runtime_error("No palette colors to save");const int columns=std::min(8,int(colors.size())),rows=int((colors.size()+columns-1)/columns),width=columns*16,height=rows*16;std::vector<Pixel> pixels(std::size_t(width)*height);for(std::size_t i=0;i<colors.size();++i){const int left=int(i%columns)*16,top=int(i/columns)*16;for(int y=top;y<top+16;++y)std::fill_n(pixels.begin()+std::size_t(y)*width+left,16,colors[i]);}return encodeImagePng(width,height,std::move(pixels),true);}
StaticImageExport encodeStaticImagePng(const Document& d,StaticImageExportOptions options){auto raster=prepareStaticImage(d,options);return encodeImagePng(raster.width,raster.height,std::move(raster.pixels),options.automatic);}

namespace {
struct PngExportCancelled {};

// Native adaptation of legacy write_scaled_png_with_source. Cache the scaled
// source row and, with export protection enabled, the neighboring blur rows.
class ScaledPngRows {
 const Pixel* source_;
 int sourceWidth_,sourceHeight_,stride_,width_,height_;
 ExportProtection protection_;
 int radius_;
 std::vector<int> columns_;
 std::vector<Pixel> scaled_,protected_;
 int scaledY_=-1;
 std::array<std::vector<Pixel>,5> horizontal_;
 std::array<int,5> horizontalY_{-1,-1,-1,-1,-1};

 int sourceY(int y)const {return int(std::uint64_t(y)*sourceHeight_/height_);}
 static unsigned roundedByte(unsigned n,unsigned d){
  const auto q=n/d,r=n%d;
  return q+(2*r>d||(2*r==d&&(q&1)));
 }
 template<class Sample> Pixel blur(Sample sample)const {
  static constexpr int narrow[]{0,1,6,1,0},wide[]{1,6,18,6,1};
  const auto* weights=radius_==1?narrow:wide;
  unsigned red=0,green=0,blue=0,alpha=0;
  for(int tap=-radius_;tap<=radius_;++tap){
   const auto pixel=sample(tap);
   const unsigned a=(pixel>>24)*weights[tap+2];
   red+=(pixel&255)*a;
   green+=((pixel>>8)&255)*a;
   blue+=((pixel>>16)&255)*a;
   alpha+=a;
  }
  if(!alpha)return 0;
  return roundedByte(red,alpha)|(roundedByte(green,alpha)<<8)|
         (roundedByte(blue,alpha)<<16)|(roundedByte(alpha,radius_==1?8:32)<<24);
 }
 const Pixel* scaledRow(int y){
  const int sy=sourceY(y);
  const auto* row=source_+std::size_t(sy)*stride_;
  if(width_==sourceWidth_)return row;
  if(scaledY_!=sy){
   for(int x=0;x<width_;++x)scaled_[x]=row[columns_[x]];
   scaledY_=sy;
  }
  return scaled_.data();
 }
 const Pixel* blurredRow(int y){
  const int slot=y%int(horizontal_.size());
  auto& row=horizontal_[slot];
  if(horizontalY_[slot]!=y){
   const auto* input=scaledRow(y);
   row.resize(width_);
   for(int x=0;x<width_;++x)row[x]=blur([&](int tap){return input[std::clamp(x+tap,0,width_-1)];});
   horizontalY_[slot]=y;
  }
  return row.data();
 }
public:
 ScaledPngRows(const Pixel* source,int sw,int sh,int stride,int width,int height,
               int percent,ExportProtection protection)
  :source_(source),sourceWidth_(sw),sourceHeight_(sh),stride_(stride),width_(width),
   height_(height),protection_(percent>100?protection:ExportProtection::Off),
   radius_(percent<400?1:2){
  if(width_!=sourceWidth_){
   columns_.resize(width_);
   scaled_.resize(width_);
   for(int x=0;x<width_;++x)columns_[x]=int(std::uint64_t(x)*sourceWidth_/width_);
  }
  if(protection_!=ExportProtection::Off)protected_.resize(width_);
 }
 int rowKey(int y)const {return protection_==ExportProtection::Off?sourceY(y):y;}
 bool canAnalyzeSource()const {
  return protection_==ExportProtection::Off&&width_>=sourceWidth_&&height_>=sourceHeight_;
 }
 const Pixel* row(int y){
  if(protection_==ExportProtection::Off)return scaledRow(y);
  std::array<const Pixel*,5> taps{};
  for(int tap=-radius_;tap<=radius_;++tap)taps[tap+2]=blurredRow(std::clamp(y+tap,0,height_-1));
  for(int x=0;x<width_;++x){
   const auto pixel=blur([&](int tap){return taps[tap+2][x];});
   const auto alpha=pixel>>24;
   Pixel result=alpha<<24;
   if(alpha){
    const auto i=std::uint32_t(std::uint64_t(y)*width_+x);
    const int noise=protection_==ExportProtection::BlurNoise?int(((i^0x45d9f3bu)*0x45d9f3bu>>16)%3)-1:0;
    for(int c=0;c<3;++c)result|=Pixel(std::clamp(int((pixel>>(c*8))&255)+noise,0,255))<<(c*8);
   }
   protected_[x]=result;
  }
  return protected_.data();
 }
};

void streamScaledPng(const BinaryChunkWriter& write,const Pixel* source,int sw,int sh,
                     int stride,int percent,ExportProtection protection,bool automatic,
                     const std::function<bool()>& cancelled){
 auto checkCancel=[&]{if(cancelled&&cancelled())throw PngExportCancelled{};};
 checkCancel();
 percent=std::clamp(percent,1,6400);
 const int width=scaledPngDimension(sw,percent),height=scaledPngDimension(sh,percent);
 // zlib accepts at most uInt bytes per input call. Bound row working memory
 // independently of the number of output pixels.
 const auto rowBytes=std::uint64_t(width)*sizeof(Pixel)+1;
 const auto workingBytes=rowBytes*(protection!=ExportProtection::Off&&percent>100?9:3);
 if(stride<sw||rowBytes>std::numeric_limits<uInt>::max()||workingBytes>raster_memory::byteLimit())
  throw std::length_error("PNG row exceeds available export memory");
 ScaledPngRows rows(source,sw,sh,stride,width,height,percent,protection);
 std::vector<Pixel> colors;
 std::unordered_map<Pixel,unsigned> ids;
 if(automatic){
  const bool useSource=rows.canAnalyzeSource();
  const int scanWidth=useSource?sw:width,scanHeight=useSource?sh:height;
  int last=-1;
  for(int y=0;y<scanHeight&&colors.size()<=256;++y){
   checkCancel();
   const int key=useSource?y:rows.rowKey(y);
   if(key==last)continue;
   last=key;
   const auto* row=useSource?source+std::size_t(y)*stride:rows.row(y);
   for(int x=0;x<scanWidth;++x){
    const auto pixel=row[x];
    if(ids.emplace(pixel,unsigned(colors.size())).second)colors.push_back(pixel);
    if(colors.size()>256)break;
   }
  }
 }
 const bool indexed=automatic&&colors.size()<=256;
 const unsigned depth=!indexed?8:colors.size()<=2?1:colors.size()<=4?2:colors.size()<=16?4:8;
 std::vector<std::uint8_t> chunkBuffer;
 chunkBuffer.reserve(64*1024+12);
 auto emit=[&](const char* type,const std::uint8_t* data,std::size_t size){
  chunkBuffer.clear();
  be(chunkBuffer,std::uint32_t(size));
  chunkBuffer.insert(chunkBuffer.end(),type,type+4);
  if(size)chunkBuffer.insert(chunkBuffer.end(),data,data+size);
  be(chunkBuffer,std::uint32_t(crc32(0,chunkBuffer.data()+4,uInt(size+4))));
  write(chunkBuffer.data(),chunkBuffer.size());
 };
 const std::uint8_t signature[]{137,80,78,71,13,10,26,10};
 write(signature,sizeof(signature));
 std::vector<std::uint8_t> header;
 be(header,width);
 be(header,height);
 header.insert(header.end(),{std::uint8_t(depth),std::uint8_t(indexed?3:6),0,0,0});
 emit("IHDR",header.data(),header.size());
 if(indexed){
  std::vector<std::uint8_t> palette,alpha;
  for(auto pixel:colors){
   for(int c=0;c<3;++c)palette.push_back(std::uint8_t(pixel>>(8*c)));
   alpha.push_back(std::uint8_t(pixel>>24));
  }
  emit("PLTE",palette.data(),palette.size());
  emit("tRNS",alpha.data(),alpha.size());
 }

 z_stream stream{};
 if(deflateInit(&stream,6)!=Z_OK)throw std::runtime_error("Cannot initialize PNG compression");
 struct EndDeflate {z_stream& stream;~EndDeflate(){deflateEnd(&stream);}} cleanup{stream};
 std::vector<std::uint8_t> compressed(64*1024);
 stream.next_out=compressed.data();
 stream.avail_out=uInt(compressed.size());
 auto compress=[&](int flush){
  const int result=deflate(&stream,flush);
  if(result!=Z_OK&&result!=Z_STREAM_END)throw std::runtime_error("Cannot encode PNG");
  if(!stream.avail_out||result==Z_STREAM_END){
   const auto size=compressed.size()-stream.avail_out;
   if(size)emit("IDAT",compressed.data(),size);
   stream.next_out=compressed.data();
   stream.avail_out=uInt(compressed.size());
  }
  return result;
 };
 const auto pixelBytes=indexed?(std::uint64_t(width)*depth+7)/8:rowBytes-1;
 std::vector<std::uint8_t> scan(std::size_t(pixelBytes+1),0);
 int previousRow=-1;
 for(int y=0;y<height;++y){
  checkCancel();
  const int key=rows.rowKey(y);
  if(key!=previousRow){
   const auto* row=rows.row(y);
   if(indexed){
    std::fill(scan.begin()+1,scan.end(),0);
    for(int x=0;x<width;++x){
     const auto bit=std::size_t(x)*depth;
     scan[1+bit/8]|=std::uint8_t(ids.at(row[x])<<(8-depth-bit%8));
    }
   }else{
    // The native Windows pixel word stores straight RGBA in byte order.
    std::memcpy(scan.data()+1,row,std::size_t(pixelBytes));
   }
   previousRow=key;
  }
  stream.next_in=scan.data();
  stream.avail_in=uInt(scan.size());
  while(stream.avail_in)compress(Z_NO_FLUSH);
 }
 while(compress(Z_FINISH)!=Z_STREAM_END)checkCancel();
 checkCancel();
 emit("IEND",nullptr,0);
}
}

bool writeScaledPngAtomic(const std::filesystem::path& path,const Pixel* source,
                          int width,int height,int stride,int percent,
                          ExportProtection protection,bool automatic,
                          const std::function<bool()>& cancelled){
 try{
  if(cancelled&&cancelled())return false;
  writeGeneratedBinaryFileAtomic(path,[&](const BinaryChunkWriter& write){
   streamScaledPng(write,source,width,height,stride,percent,protection,automatic,cancelled);
   if(cancelled&&cancelled())throw PngExportCancelled{};
  });
  return true;
 }catch(const PngExportCancelled&){return false;}
}

bool writeStaticImagePngAtomic(const std::filesystem::path& path,const Document& d,
                               StaticImageExportOptions options,const std::function<bool()>& cancelled){
 if(cancelled&&cancelled())return false;
 auto image=compositeStaticImage(d,options,false);
 return writeScaledPngAtomic(path,image.pixels.data(),image.width,image.height,image.width,
                             options.scalePercent,options.protection,options.automatic,cancelled);
}
// Exact legacy core/bmp.ts BITMAPV4HEADER and bottom-up BGRA storage.
std::vector<std::uint8_t> encodeImageBmp(int width,int height,const std::vector<Pixel>& pixels){
 if(width<1||height<1||std::uint64_t(width)*height!=pixels.size())throw std::invalid_argument("Invalid BMP image data");
 const auto pixelBytes=std::uint64_t(width)*height*4,fileSize=122+pixelBytes;if(fileSize>0xffffffffull)throw std::invalid_argument("BMP image is too large");
 std::vector<std::uint8_t> bytes(std::size_t(fileSize),0);auto le=[&](std::size_t offset,std::uint32_t value,int count=4){for(int c=0;c<count;++c)bytes[offset+c]=std::uint8_t(value>>(c*8));};
 le(0,0x4d42,2);le(2,std::uint32_t(fileSize));le(10,122);le(14,108);le(18,width);le(22,height);le(26,1,2);le(28,32,2);le(30,3);le(34,std::uint32_t(pixelBytes));le(38,2835);le(42,2835);le(54,0x00ff0000);le(58,0x0000ff00);le(62,0x000000ff);le(66,0xff000000);le(70,0x73524742);
 for(int y=0;y<height;++y)for(int x=0;x<width;++x){const auto pixel=pixels[std::size_t(height-y-1)*width+x];const auto offset=122+(std::size_t(y)*width+x)*4;bytes[offset]=std::uint8_t(pixel>>16);bytes[offset+1]=std::uint8_t(pixel>>8);bytes[offset+2]=std::uint8_t(pixel);bytes[offset+3]=std::uint8_t(pixel>>24);}return bytes;
}
BmpImageExport encodeStaticImageBmp(const Document& d,StaticImageExportOptions options){auto raster=prepareStaticImage(d,options,true);return {raster.width,raster.height,encodeImageBmp(raster.width,raster.height,raster.pixels)};}
// Exact legacy png.ts encodeSvg: horizontal RGBA runs, transparent pixels omitted.
std::vector<std::uint8_t> encodeImageSvg(int width,int height,const std::vector<Pixel>& pixels){
 if(width<1||height<1||std::uint64_t(width)*height!=pixels.size()||pixels.size()>64*1024*1024)throw std::invalid_argument("Invalid SVG image data");
 std::string text="<svg xmlns=\"http://www.w3.org/2000/svg\" width=\""+std::to_string(width)+"\" height=\""+std::to_string(height)+"\" viewBox=\"0 0 "+std::to_string(width)+" "+std::to_string(height)+"\" shape-rendering=\"crispEdges\">";const char hex[]="0123456789abcdef";
 for(int y=0;y<height;++y){int x=0;while(x<width){auto pixel=pixels[std::size_t(y)*width+x];unsigned alpha=pixel>>24;if(!alpha){++x;continue;}int run=1;while(x+run<width&&pixels[std::size_t(y)*width+x+run]==pixel)++run;std::string color="#";for(int c=0;c<3;++c){auto value=(pixel>>(c*8))&255;color+=hex[value>>4];color+=hex[value&15];}std::string opacity;if(alpha<255){auto fraction=std::to_string((alpha*1000000+127)/255);fraction=std::string(6-fraction.size(),'0')+fraction;while(fraction.back()=='0')fraction.pop_back();opacity=" fill-opacity=\"0."+fraction+"\"";}text+="<path d=\"M"+std::to_string(x)+" "+std::to_string(y)+"h"+std::to_string(run)+"v1H"+std::to_string(x)+"z\" fill=\""+color+"\""+opacity+"/>";x+=run;}}
 text+="</svg>";return {text.begin(),text.end()};
}
SvgImageExport encodeStaticImageSvg(const Document& d,StaticImageExportOptions options){auto raster=prepareStaticImage(d,options,true);return {raster.width,raster.height,encodeImageSvg(raster.width,raster.height,raster.pixels)};}
// legacy core/ico.ts: one PNG-backed RGBA image, proportional 256px maximum.
IcoImageExport encodeImageIco(int width,int height,const std::vector<Pixel>& pixels){
 if(width<1||height<1||std::uint64_t(width)*height!=pixels.size()||pixels.size()>64*1024*1024)throw std::invalid_argument("Invalid ICO image data");
 const int largest=std::max(width,height);const double ratio=largest>256?256.0/largest:1.0;IcoImageExport out;out.width=std::max(1,int(std::floor(width*ratio+.5)));out.height=std::max(1,int(std::floor(height*ratio+.5)));std::vector<Pixel> scaled(std::size_t(out.width)*out.height);
 for(int y=0;y<out.height;++y)for(int x=0;x<out.width;++x)scaled[std::size_t(y)*out.width+x]=pixels[std::size_t(std::uint64_t(y)*height/out.height)*width+std::uint64_t(x)*width/out.width];
 auto png=encodeRgbaImagePng(out.width,out.height,std::move(scaled));out.bytes.resize(22+png.png.size(),0);auto le=[&](int offset,std::uint32_t value,int count){for(int c=0;c<count;++c)out.bytes[offset+c]=std::uint8_t(value>>(8*c));};le(2,1,2);le(4,1,2);out.bytes[6]=std::uint8_t(out.width==256?0:out.width);out.bytes[7]=std::uint8_t(out.height==256?0:out.height);le(10,1,2);le(12,32,2);le(14,std::uint32_t(png.png.size()),4);le(18,22,4);std::copy(png.png.begin(),png.png.end(),out.bytes.begin()+22);return out;
}
IcoImageExport encodeStaticImageIco(const Document& d,StaticImageExportOptions options){auto raster=prepareStaticImage(d,options,true);return encodeImageIco(raster.width,raster.height,raster.pixels);}
StaticImageExport encodeRgbaImagePng(int width,int height,std::vector<Pixel> pixels){return encodeImagePng(width,height,std::move(pixels),false);}
StaticImageExport encodeImagePng(int width,int height,std::vector<Pixel> pixels,bool automatic){
 if(width<1||height<1||std::uint64_t(width)*height>64*1024*1024||pixels.size()!=std::size_t(width)*height)throw std::invalid_argument("Invalid PNG raster");StaticImageExport out;out.width=width;out.height=height;out.pixels=std::move(pixels);
 // Exact legacy first-appearance order includes all four RGBA bytes.
 std::vector<Pixel> colors;std::unordered_map<Pixel,unsigned> ids;if(automatic)for(auto pixel:out.pixels)if(!ids.count(pixel)){ids.emplace(pixel,unsigned(colors.size()));colors.push_back(pixel);if(colors.size()>256)break;}
 out.indexed=automatic&&colors.size()<=256;const unsigned depth=colors.size()<=2?1:colors.size()<=4?2:colors.size()<=16?4:8;const std::size_t rowBytes=out.indexed?(std::size_t(width)*depth+7)/8:std::size_t(width)*4;std::vector<std::uint8_t> scan((rowBytes+1)*height,0);
 for(int y=0;y<height;++y)for(int x=0;x<width;++x){const auto pixel=out.pixels[std::size_t(y)*width+x];if(out.indexed){const auto bit=std::size_t(x)*depth;scan[std::size_t(y)*(rowBytes+1)+1+bit/8]|=std::uint8_t(ids.at(pixel)<<(8-depth-bit%8));}else for(int c=0;c<4;++c)scan[std::size_t(y)*(rowBytes+1)+1+x*4+c]=std::uint8_t(pixel>>(c*8));}
 uLongf length=compressBound(uLong(scan.size()));std::vector<std::uint8_t> compressed(length);if(compress2(compressed.data(),&length,scan.data(),uLong(scan.size()),6)!=Z_OK)throw std::runtime_error("Cannot encode PNG");compressed.resize(length);
 out.png={137,80,78,71,13,10,26,10};std::vector<std::uint8_t> header;be(header,out.width);be(header,out.height);header.insert(header.end(),{std::uint8_t(out.indexed?depth:8),std::uint8_t(out.indexed?3:6),0,0,0});chunk(out.png,"IHDR",header);
 if(out.indexed){std::vector<std::uint8_t> palette,alpha;for(auto color:colors){for(int c=0;c<3;++c)palette.push_back(std::uint8_t(color>>(c*8)));alpha.push_back(std::uint8_t(color>>24));}chunk(out.png,"PLTE",palette);chunk(out.png,"tRNS",alpha);}
 chunk(out.png,"IDAT",compressed);chunk(out.png,"IEND",{});return out;
}
void writeStaticImagePngAtomic(const std::filesystem::path& path,const StaticImageExport& image){writeExportBytesAtomic(path,image.png);}
void writeExportBytesAtomic(const std::filesystem::path& path,const std::vector<std::uint8_t>& bytes){
 if(path.empty()||bytes.empty())throw std::invalid_argument("Empty PNG output");
 writeBinaryFileAtomic(path,bytes);
}
}
