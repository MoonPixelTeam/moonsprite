// Dense raster adaptation of legacy/core/animation-thumbnail.ts and raster bounds/read.
#include "cel_thumbnail.h"
#include "raster_color_context.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <stdexcept>
namespace moon {namespace {
using Pixel=timeline::Pixel;
struct Rect {double x,y,width,height;};
double pixelPerfectScale(double scale){if(!std::isfinite(scale)||scale<=0)return 1;return scale>=1?std::max(1.0,std::floor(scale)):1/std::ceil(1/scale);}
Pixel readLocal(const timeline::Surface& s,int x,int y){if(x<0||y<0||x>=s.width||y>=s.height)return 0;auto index=std::size_t(y)*s.width+x;return index<s.pixels.size()?s.pixels[index]:0;}
Rect canvasLayout(int documentWidth,int documentHeight,int size,const timeline::Surface& s,const std::optional<Rect>& content){double width=std::max(1,documentWidth),height=std::max(1,documentHeight),safeSize=std::max(1,size),fit=std::min(safeSize/width,safeSize/height),padding=std::min(6.0,std::max(2.0,safeSize/10));double contentScale=content?std::min((safeSize-padding*2)/std::max(1.0,content->width),(safeSize-padding*2)/std::max(1.0,content->height)):fit;double scale=pixelPerfectScale(std::max(fit,contentScale)),centerX=content?double(s.offsetX)+content->x+content->width/2:width/2,centerY=content?double(s.offsetY)+content->y+content->height/2:height/2;return {safeSize/2-centerX*scale,safeSize/2-centerY*scale,width*scale,height*scale};}
unsigned roundedByte(double value){return unsigned(std::floor(value+.5));}
Pixel blendChecker(Pixel bottom,Pixel source,double alpha){alpha=std::clamp(alpha,0.0,1.0);if(alpha<=0)return bottom;if(alpha>=1)return source|0xff000000u;Pixel result=0xff000000u;for(int shift:{0,8,16})result|=Pixel(roundedByte(((source>>shift)&255)*alpha+((bottom>>shift)&255)*(1-alpha)))<<shift;return result;}
}
bool CelThumbnailBoundsScan::advance(const timeline::Surface& surface,const RasterColorContext& colors,std::size_t budget){
 if(complete_)return true;
 auto nextRow=[&]{++row_;column_=0;scanningRight_=false;};
 while(row_<surface.height&&surface.width>0&&budget>0){
  if(!scanningRight_){
   if(column_==surface.width){nextRow();continue;}
   --budget;
   if(!colors.visible(surface.format,readLocal(surface,column_,row_))){++column_;continue;}
   if(top_<0){top_=row_;left_=column_;}
   left_=std::min(left_,column_);bottom_=row_;
   right_=std::max(right_,column_);
   column_=surface.width-1;scanningRight_=true;
  }else{
   if(column_<=right_){nextRow();continue;}
   --budget;
   if(colors.visible(surface.format,readLocal(surface,column_,row_))){right_=column_;nextRow();}
   else --column_;
  }
 }
 complete_=row_>=surface.height||surface.width<=0;
 return complete_;
}
std::optional<std::array<int,4>> CelThumbnailBoundsScan::bounds()const{
 if(!complete_)throw std::logic_error("Thumbnail bounds scan incomplete");
 if(top_<0)return {};
 return std::array<int,4>{left_,top_,right_-left_+1,bottom_-top_+1};
}
std::vector<timeline::Pixel> renderCelThumbnailPixels(int canvasWidth,int canvasHeight,const timeline::Surface& surface,const CelThumbnailOptions& options,const RasterColorContext* colors){
 return renderCelThumbnailPixels(canvasWidth,canvasHeight,surface,options,colors,nullptr);
}
std::vector<timeline::Pixel> renderCelThumbnailPixels(int canvasWidth,int canvasHeight,const timeline::Surface& surface,const CelThumbnailOptions& options,const RasterColorContext* paletteColors,const CelThumbnailBoundsScan* scan){
 const RasterColorContext emptyColors;
 const auto& colors=paletteColors?*paletteColors:emptyColors;
 if(!std::isfinite(options.targetSize))throw std::invalid_argument("Invalid thumbnail size");
 const double truncated=std::max(1.0,std::trunc(options.targetSize));
 if(truncated>std::numeric_limits<int>::max())throw std::length_error("Thumbnail too large");
 const int size=int(truncated);
 const auto count=std::uint64_t(size)*size;
 if(count>std::vector<Pixel>().max_size())throw std::length_error("Thumbnail too large");
 std::vector<Pixel> output(std::size_t(count),0);
 const bool transparent=options.background==CelThumbnailBackground::Transparent;
 if(!transparent){
  const int checkerSize=std::max(2,int(std::floor(double(size)/8+.5)));
  for(int y=0;y<size;++y)for(int x=0;x<size;++x)
   output[std::size_t(y)*size+x]=(x/checkerSize+y/checkerSize)%2==0?0xffa1968fu:0xffd6cec9u;
 }
 if(surface.width<1||surface.height<1||std::uint64_t(surface.width)*surface.height>9007199254740991ULL/4)return output;
 std::optional<Rect> content;
 if(options.framing==CelThumbnailFraming::Content){
  CelThumbnailBoundsScan local;
  if(!scan){local.advance(surface,colors,std::numeric_limits<std::size_t>::max());scan=&local;}
  if(const auto box=scan->bounds())content=Rect{double((*box)[0]),double((*box)[1]),double((*box)[2]),double((*box)[3])};
 }
 const auto layout=canvasLayout(canvasWidth,canvasHeight,size,surface,content);
 const int width=std::max(1,canvasWidth),height=std::max(1,canvasHeight);
 const double scale=layout.width/width;
 if(!std::isfinite(scale)||scale<=0)return output;
 const double opacity=std::clamp(std::isfinite(options.opacity)?options.opacity:1.0,0.0,1.0);
 for(int y=0;y<size;++y)for(int x=0;x<size;++x){
  const double canvasX=(x+.5-layout.x)/scale,canvasY=(y+.5-layout.y)/scale;
  if(canvasX<0||canvasY<0||canvasX>=width||canvasY>=height)continue;
  const double sourceX=std::floor(canvasX-double(surface.offsetX)),sourceY=std::floor(canvasY-double(surface.offsetY));
  if(sourceX<0||sourceY<0||sourceX>=surface.width||sourceY>=surface.height)continue;
  const auto source=colors.rgba(surface.format,readLocal(surface,int(sourceX),int(sourceY)));
  const double alpha=double(source>>24)/255;
  auto& pixel=output[std::size_t(y)*size+x];
  pixel=transparent?(source&0x00ffffffu)|(Pixel(roundedByte(alpha*opacity*255))<<24):blendChecker(pixel,source,alpha*opacity);
 }
 return output;
}
}
