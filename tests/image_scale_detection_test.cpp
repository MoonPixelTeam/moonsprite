#include "image_scale_detection.h"
#include "image_resize.h"
#include "image_resize_task.h"
#include "fixtures/image_scale_legacy.h"
#include <iostream>
using namespace moon;
void check(bool value){if(!value)throw std::runtime_error("Image scale regression");}
namespace {
std::vector<Pixel> blur(const std::vector<Pixel>& pixels,int width,int height){
 auto output=pixels;
 const int weights[]{1,4,6,4,1};
 for(int y=0;y<height;++y)for(int x=0;x<width;++x){
  int channels[3]{};
  for(int dy=-2;dy<=2;++dy)for(int dx=-2;dx<=2;++dx){
   const auto pixel=pixels[std::clamp(y+dy,0,height-1)*width+std::clamp(x+dx,0,width-1)];
   for(int c=0;c<3;++c)channels[c]+=int((pixel>>(c*8))&255)*weights[dy+2]*weights[dx+2];
  }
  Pixel pixel=0xff000000;
  for(int c=0;c<3;++c)pixel|=Pixel((channels[c]+128)/256)<<(c*8);
  output[y*width+x]=pixel;
 }
 return output;
}
void blurredFixtures(){
 constexpr int baseWidth=17,baseHeight=15;
 constexpr Pixel colors[]{0xff132a70,0xfffabe22,0xff33a13d,0xffef5f90,0xff23312b,0xffb527ed};
 std::vector<Pixel> source(baseWidth*baseHeight);
 std::uint32_t random=0x57123d17;
 const auto next=[&]{random=random*1664525u+1013904223u;return random>>24;};
 for(auto& pixel:source)pixel=colors[next()%std::size(colors)];
 const auto expect=[](const auto& image,int w,int h,int scale,const char* name){
  const auto actual=detectRepeatedPixelScale(image,w,h);
  if(actual!=scale)throw std::runtime_error(std::string(name)+": expected "+std::to_string(scale)+", got "+std::to_string(actual));
 };
 for(int scale:{2,3,4,5,7,8}){
  const int w=baseWidth*scale,h=baseHeight*scale;
  auto smooth=resizeImagePixels(source,baseWidth,baseHeight,w,h,ImageInterpolation::Smooth);
  expect(smooth,w,h,scale,"Bilinear enlargement");
  if(scale<3)continue;
  auto softened=blur(resizeImagePixels(source,baseWidth,baseHeight,w,h,ImageInterpolation::Nearest),w,h);
  expect(softened,w,h,scale,"Blurred nearest enlargement");
  for(auto& pixel:softened){
   Pixel perturbed=0xff000000u;
   for(int c=0;c<3;++c)perturbed|=Pixel(std::clamp(int((pixel>>(c*8))&255)+int(next()%5)-2,0,255))<<(c*8);
   pixel=perturbed;
  }
  expect(softened,w,h,scale,"Blur with color noise");
  // Crop at a nonzero grid phase and exercise the 64-row composite chunks.
  std::vector<Pixel> crop;
  for(int y=2;y<h-1;++y)crop.insert(crop.end(),softened.begin()+y*w+1,softened.begin()+y*w+w-2);
  expect(crop,w-3,h-3,scale,"Cropped blurred enlargement");
  if(scale==5){
   auto d=Document::fromImage(w-3,h-3,crop,U"Blurred");
   check(detectDocumentPixelScale(d.timeline(),d.frame().id,w-3,h-3)==scale);
  }
 }
 auto transparent=source;
 for(auto& pixel:transparent)if((next()&3)==0)pixel&=0x00ffffff;
 expect(resizeFreeTileImagePixels(transparent,baseWidth,baseHeight,68,60,ImageInterpolation::Smooth),68,60,4,"Interpolated alpha edges");
 std::vector<Pixel> ramp(79*73),texture(ramp.size());
 for(int y=0;y<73;++y)for(int x=0;x<79;++x){
  ramp[y*79+x]=0xff000000u|Pixel(x*3)|(Pixel(y*3)<<8);
  texture[y*79+x]=0xff000000u|next()|(next()<<8)|(next()<<16);
 }
 expect(ramp,79,73,0,"Continuous gradient");
 expect(blur(texture,79,73),79,73,0,"Blurred non-grid texture");
}
}
int main(){try{
 int oracleIndex=0;
 for(const auto& c:imageScaleOracle){
  std::vector<Pixel> input(c.pixels,c.pixels+std::size_t(c.width)*c.height);
  const auto actual=detectRepeatedPixelScale(input,c.width,c.height);
  if(actual!=c.scale)throw std::runtime_error("Legacy input "+std::to_string(oracleIndex)+": expected "+std::to_string(c.scale)+", got "+std::to_string(actual));
  auto d=Document::fromImage(c.width,c.height,std::move(input),U"Oracle");
  check(detectDocumentPixelScale(d.timeline(),d.frame().id,c.width,c.height)==c.scale);
  ++oracleIndex;
 }
 check(detectRepeatedPixelScale({},0,0)==0);check(detectRepeatedPixelScale({0},2,2)==0);
 blurredFixtures();
 std::vector<Pixel> pixels(24*16);for(int y=0;y<16;++y)for(int x=0;x<24;++x)pixels[y*24+x]=((x/4+y/4)%2)?0xff0000ff:0xff00ff00;
 auto d=Document::fromImage(24,16,pixels,U"Detect");const auto h=d.historySize();std::function<void()> job;ImageResizeTask task(d,24,16,ImageInterpolation::Nearest,[&](std::function<void()> next){job=std::move(next);},true);while(task.phase()==ImageResizeTask::Phase::Capturing)task.tick(d);check(bool(job));job();task.tick(d);check(task.phase()==ImageResizeTask::Phase::Ready&&task.detectedScale()==4&&!task.commit(d)&&d.width()==24&&d.historySize()==h);
 // Cancel/stale detection must never populate a result into a new source.
 for(bool stale:{false,true}){std::function<void()> held;ImageResizeTask pending(d,24,16,ImageInterpolation::Nearest,[&](std::function<void()> next){held=std::move(next);},true);while(pending.phase()==ImageResizeTask::Phase::Capturing)pending.tick(d);if(stale){d.beginStroke({0,0},0xff123456);d.commitStroke();pending.tick(d);check(pending.phase()==ImageResizeTask::Phase::Failed);}else pending.cancel();held();pending.tick(d);check(!pending.commit(d)&&d.width()==24);}
 std::cout<<"Legacy RGBA/composite oracles, blurred pixel grids, non-grid inputs and async history guard passed\n";
 return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
