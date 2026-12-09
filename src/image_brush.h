// Copyright (c) 2026 MoonSprite contributors; legacy/LICENSE.
// Native adaptation of tools-brush.ts brushMaskOffsets / paintBrush.
#pragma once
#include "pattern_fill.h"
#include <cstdlib>
#include <memory>
#include <numeric>
namespace moon {
struct ImageBrushSample {int x,y,coverage;std::optional<std::uint32_t> color;};
struct ImageBrushStamp {int width,height;std::vector<ImageBrushSample> samples;bool intrinsicSize=true;};
struct ImageBrushGeometry {
 int width,height,sourceWidth,sourceHeight;
 double cosine,sine;
 bool axisAligned;
 int extent()const{return std::max(width,height);}
};

inline ImageBrushGeometry imageBrushGeometry(const PatternBrush& image,int size,double angle){
 if(!std::isfinite(angle))throw std::invalid_argument("Invalid image brush angle");
 const int width=image.intrinsicSize?image.width:std::max(1,size);
 const int height=image.intrinsicSize?image.height:std::max(1,size);
 const double degrees=std::fmod(angle,360);
 const double radians=degrees*3.14159265358979323846/180;
 const double c=std::cos(radians),s=std::sin(radians);
 if(std::abs(degrees)<.0001)return {width,height,width,height,c,s,degrees==0};
 return {std::max(1,int(std::ceil(width*std::abs(c)+height*std::abs(s)-1e-9))),
         std::max(1,int(std::ceil(width*std::abs(s)+height*std::abs(c)-1e-9))),width,height,c,s,false};
}

inline ImageBrushStamp prepareImageBrushStamp(const PatternBrush& image,int size,double angle,PatternPaintMode mode=PatternPaintMode::Paint,int centerX=0,int centerY=0,int patternOriginX=0,int patternOriginY=0){
 const auto count=std::uint64_t(image.width)*image.height;
 if(image.width<1||image.height<1||count>16*1024*1024||image.coverage.size()!=count||
    (!image.colors.empty()&&image.colors.size()!=count)||(!image.paintColors.empty()&&image.paintColors.size()!=count))
  throw std::invalid_argument("Invalid image brush pixels");
 const auto geometry=imageBrushGeometry(image,size,angle);
 const auto [width,height,sourceWidth,sourceHeight,c,s,axisAligned]=geometry;
 const bool patterned=mode!=PatternPaintMode::Paint;
 ImageBrushStamp out{width,height,{},image.intrinsicSize&&!patterned};
 const auto& colors=image.paintColors.empty()?image.colors:image.paintColors;
 static constexpr int bayer[16]={0,8,2,10,12,4,14,6,3,11,1,9,15,7,13,5};
 const auto offsetX=std::int64_t(centerX)-width/2-(mode==PatternPaintMode::Source?image.sourceX:patternOriginX);
 const auto offsetY=std::int64_t(centerY)-height/2-(mode==PatternPaintMode::Source?image.sourceY:patternOriginY);
 const auto wrapped=[](std::int64_t value,int size){
  const auto remainder=value%size;
  return int(remainder<0?remainder+size:remainder);
 };
 auto add=[&](int x,int y,std::size_t i,int dither){
  if(colors.empty()){
   const int coverage=image.intrinsicSize?image.coverage[i]:(image.coverage[i]>dither?255:0);
   if(coverage)out.samples.push_back({x,y,coverage,{}});
  }else if(colors[i]>>24)out.samples.push_back({x,y,255,colors[i]});
 };
 // The unrotated intrinsic image already has the exact destination geometry.
 if(axisAligned&&out.intrinsicSize){
  std::size_t i=0;
  for(int y=0;y<height;++y)for(int x=0;x<width;++x,++i)add(x,y,i,0);
  return out;
 }
 for(int y=0;y<height;++y)for(int x=0;x<width;++x){
  const double ox=x-(width-1)/2.0,oy=y-(height-1)/2.0;
  const int sx=axisAligned?x:int(std::floor(c*ox+s*oy+(sourceWidth-1)/2.0+.5));
  const int sy=axisAligned?y:int(std::floor(-s*ox+c*oy+(sourceHeight-1)/2.0+.5));
  if(sx<0||sy<0||sx>=sourceWidth||sy>=sourceHeight)continue;
  const auto sampleX=patterned?offsetX+sx:sx,sampleY=patterned?offsetY+sy:sy;
  const int imageX=patterned?wrapped(sampleX,image.width):image.intrinsicSize?sx:std::min(image.width-1,sx*image.width/sourceWidth);
  const int imageY=patterned?wrapped(sampleY,image.height):image.intrinsicSize?sy:std::min(image.height-1,sy*image.height/sourceHeight);
  add(x,y,std::size_t(imageY)*image.width+imageX,bayer[(sampleY&3)*4+(sampleX&3)]*16);
 }
 return out;
}

// The decoded asset is mutable and may be replaced at the same address. Keep
// one bounded snapshot of its effective inputs, including the pattern phase.
inline std::shared_ptr<const ImageBrushStamp> cachedImageBrushStamp(const PatternBrush& image,int size,double angle,PatternPaintMode mode=PatternPaintMode::Paint,int centerX=0,int centerY=0,int patternOriginX=0,int patternOriginY=0){
 struct Cache{
  int width=0,height=0,size=0,phaseX=0,phaseY=0;
  double angle=0;
  bool intrinsic=false;
  PatternPaintMode mode=PatternPaintMode::Paint;
  std::vector<std::uint8_t> coverage;
  std::vector<std::uint32_t> colors;
  std::shared_ptr<const ImageBrushStamp> stamp;
 };
 static thread_local Cache cache;
 const auto build=[&]{return std::make_shared<const ImageBrushStamp>(prepareImageBrushStamp(image,size,angle,mode,centerX,centerY,patternOriginX,patternOriginY));};
 const auto sourcePixels=std::uint64_t(image.width)*image.height;
 if(image.width<=0||image.height<=0||sourcePixels>1024*1024||
    image.coverage.size()!=sourcePixels||
    (!image.colors.empty()&&image.colors.size()!=sourcePixels)||
    (!image.paintColors.empty()&&image.paintColors.size()!=sourcePixels)||
    std::getenv("MOONSPRITE_PATTERN_STAMP_REFERENCE"))return build();
 const auto geometry=imageBrushGeometry(image,size,angle);
 if(std::uint64_t(geometry.width)*geometry.height>1024*1024)return build();
 const auto& colors=image.paintColors.empty()?image.colors:image.paintColors;
 const auto phase=[](std::int64_t coordinate,int limit){
  const auto remainder=coordinate%limit;return int(remainder<0?remainder+limit:remainder);
 };
 const bool patterned=mode!=PatternPaintMode::Paint;
 const bool dither=patterned&&colors.empty()&&!image.intrinsicSize;
 const auto offsetX=std::int64_t(centerX)-(mode==PatternPaintMode::Source?image.sourceX:patternOriginX);
 const auto offsetY=std::int64_t(centerY)-(mode==PatternPaintMode::Source?image.sourceY:patternOriginY);
 const int px=patterned?phase(offsetX,dither?std::lcm(image.width,4):image.width):0;
 const int py=patterned?phase(offsetY,dither?std::lcm(image.height,4):image.height):0;
 const int stampSize=image.intrinsicSize?0:size;
 if(cache.stamp&&cache.width==image.width&&cache.height==image.height&&cache.intrinsic==image.intrinsicSize&&
    cache.size==stampSize&&cache.angle==angle&&cache.mode==mode&&cache.phaseX==px&&cache.phaseY==py&&
    cache.coverage.size()==image.coverage.size()&&
    (colors.empty()?cache.colors.empty()&&cache.coverage==image.coverage:cache.colors==colors))
  return cache.stamp;
 auto stamp=build();
 cache={image.width,image.height,stampSize,px,py,angle,image.intrinsicSize,mode,image.coverage,colors,stamp};
 return stamp;
}

// Legacy imageBrushMaskCache keeps at most four coordinate phases, FIFO.
// Target origin is the first center minus the UNROTATED brush anchor.
class ImageBrushPatternSampler {
 PatternBrush image_;PatternPaintMode mode_;int targetX_,targetY_;
 struct Cached{int phaseX,phaseY,size;double angle;ImageBrushStamp stamp;};
 std::vector<Cached> cached_;
public:
 ImageBrushPatternSampler(const PatternBrush& image,PatternPaintMode mode,int firstX,int firstY,int firstSize=1):image_(image),mode_(mode),targetX_(firstX-(image.intrinsicSize?image.width:std::max(1,firstSize))/2),targetY_(firstY-(image.intrinsicSize?image.height:std::max(1,firstSize))/2){}
 const ImageBrushStamp& at(int centerX,int centerY,int size,double angle){const int x=patternWrapped(centerX,image_.width),y=patternWrapped(centerY,image_.height);for(const auto& p:cached_)if(p.phaseX==x&&p.phaseY==y&&p.size==size&&p.angle==angle)return p.stamp;if(cached_.size()>=4)cached_.erase(cached_.begin());cached_.push_back({x,y,size,angle,prepareImageBrushStamp(image_,size,angle,mode_,centerX,centerY,targetX_,targetY_)});return cached_.back().stamp;}
};
inline std::uint32_t imageBrushDirectPixel(std::uint32_t source,int coverage,int opacity){const int scaled=(coverage*std::clamp(opacity,0,100)+50)/100;return (source&0xffffff)|(((source>>24)*scaled+127)/255<<24);}
}
