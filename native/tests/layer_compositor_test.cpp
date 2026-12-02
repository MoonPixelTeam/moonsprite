#include "layer_compositor.h"
#include <iostream>
#include <fstream>
#include <cmath>
#include <stdexcept>
using namespace moon;using namespace moon::timeline;
#define CHECK(v) do{if(!(v))throw std::runtime_error(#v);}while(false)
State scene(){State s;s.layers={{"top",U"上"},{"bottom",U"下"}};s.frames={{"a",100},{"b",100}};Cel c;c.id="bottom-a";c.layerId="bottom";c.frameId="a";c.surface=Surface{3,2,0,0,{},{},{0xffff0000,0xffff0000,0xffff0000,0xffff0000,0xffff0000,0xffff0000}};s.cels.push_back(c);c.id="top-a";c.layerId="top";c.surface=Surface{2,1,1,0,{},{},{0x800000ff,0xff00ff00}};s.cels.push_back(c);return s;}
int main(int argc,char**argv){try{
 // Compare the opacity row fast path to the original scalar source-over:
 // all source alpha/channel bytes, every UI percentage, sub-byte alpha,
 // transparent RGB, and a mixed opaque/translucent destination row.
 {
  auto scalar=[](Pixel bottom,Pixel top,double opacity){const unsigned sa=top>>24,ba=bottom>>24;if(!sa||opacity<=0)return bottom;if(opacity==1&&(!ba||sa==255))return top;const double a=sa/255.0*opacity,b=ba/255.0,total=a+b*(1-a);if(total<=0)return bottom;Pixel p=Pixel(std::floor(total*255+.5))<<24;for(int shift:{0,8,16})p|=Pixel(std::floor((((top>>shift)&255)*a+((bottom>>shift)&255)*b*(1-a))/total+.5))<<shift;return p;};
  State s;s.layers={{"top",U"Top"},{"bottom",U"Bottom"}};s.frames={{"a",100}};
  std::vector<Pixel> pixels(65536),base(65536);
  for(unsigned a=0;a<256;++a)for(unsigned c=0;c<256;++c){const auto i=a*256+c;pixels[i]=(a<<24)|(c<<16)|((255-c)<<8)|c;base[i]=(c%3==0?0u:c%3==1?0xff000000u:0x80000000u)|0x123456;}
  Cel cel;cel.id="top-a";cel.layerId="top";cel.frameId="a";cel.surface=Surface{256,256,0,0,{},{},LinkedPixelStorage(pixels)};s.cels.push_back(cel);cel.id="bottom-a";cel.layerId="bottom";cel.surface->pixels=LinkedPixelStorage(base);s.cels.push_back(cel);
  for(int mixed=0;mixed<2;++mixed){s.layers[1].visible=bool(mixed);for(int percent=0;percent<=101;++percent){const double opacity=percent==101?1e-9:percent/100.;s.layers[0].opacity=opacity;const auto actual=compositeNormalRegion(Timeline(s),"a",{0,0,256,256});for(std::size_t i=0;i<pixels.size();++i)CHECK(actual[i]==scalar(mixed?scalar(0,base[i],1):0,pixels[i],opacity));}}
 }
 auto state=scene();auto result=compositeNormalRegion(Timeline(state),"a",{0,0,3,2});CHECK(result[0]==0xffff0000 && result[1]==0xff7f0080 && result[2]==0xff00ff00);CHECK(result[4]==0xffff0000);
 CHECK(compositeNormalRegion(Timeline(state),"b",{0,0,3,2})==std::vector<Pixel>(6,0));
 auto partial=compositeNormalRegion(Timeline(state),"a",{1,0,1,1});CHECK(partial.size()==1 && partial[0]==result[1]);
 // Actual legacy single-RGBA row-copy path retains transparent RGB, offsets,
 // linked owners and zero padding. Multi-layer/effect paths still composite.
 {State s;s.layers={{"only",U"Only"}};s.frames={{"a",100},{"b",100}};Cel c;c.id="owner";c.layerId="only";c.frameId="a";c.surface=Surface{3,1,-1,2,{},{},{0x00112233,0x80776655,0xffabcdef}};s.cels.push_back(c);c.id="linked";c.frameId="b";c.surface.reset();c.linkedCelId="owner";s.cels.push_back(c);
  const std::vector<Pixel> expected{0,0x00112233,0x80776655,0xffabcdef,0};CHECK(compositeNormalRegion(Timeline(s),"a",{-2,2,5,1})==expected);CHECK(compositeNormalRegion(Timeline(s),"b",{-2,2,5,1})==expected);CHECK(compositeNormalRegion(Timeline(s),"a",{-2,1,5,1})==std::vector<Pixel>(5));CHECK(compositeNormalRegion(Timeline(s),"a",{-2,2,0,0}).empty());
  s.layers[0].visible=false;CHECK(compositeNormalRegion(Timeline(s),"a",{-2,2,5,1})==std::vector<Pixel>(5));s.layers[0].visible=true;s.cels[0].opacity=.5;CHECK(compositeNormalRegion(Timeline(s),"a",{-1,2,1,1})[0]==0);s.cels[0].opacity=1;s.layers.push_back({"empty",U"Empty"});CHECK(compositeNormalRegion(Timeline(s),"a",{-1,2,1,1})[0]==0);
 }
 // A staged owner in another frame is visible through its linked active Cel before installation.
 {auto linked=state;auto owner=linked.cels[1];owner.id="top-b";owner.frameId="b";linked.cels.push_back(owner);linked.cels[1].surface.reset();linked.cels[1].linkedCelId="top-b";linked.layers[1].visible=false;std::vector<Pixel> staged(6,0x800000ff);CHECK(compositeNormalRegion(Timeline(linked),"a",{0,0,1,1},{},&staged,3,0,0,false,{},"top-b")[0]==0x800000ff);}
 // Legacy storage-origin metadata is independent from world-space rendering.
 {auto shifted=state;shifted.cels[0].surface->storageOriginX=-8;shifted.cels[0].surface->storageOriginY=-6;shifted.cels[1].surface->storageOriginX=123;shifted.cels[1].surface->storageOriginY=-456;CHECK(compositeNormalRegion(Timeline(shifted),"a",{0,0,3,2})==result);CHECK(compositeNormalRegion(Timeline(shifted),"a",{1,0,1,1})==partial);}
 std::vector<Pixel> replacement{0xff123456};CHECK(compositeNormalRegion(Timeline(state),"a",{2,1,1,1},"bottom",&replacement,1,2,1)[0]==replacement[0]);
 replacement[0]=0xffffffff;CHECK(compositeNormalRegion(Timeline(state),"a",{1,0,1,1},"bottom",&replacement,1,1,0)[0]==0xff7f7fff);
 state.layers[0].visible=false;CHECK(compositeNormalRegion(Timeline(state),"a",{0,0,3,2})[1]==0xffff0000);
 state.layers[0].visible=true;state.layers[0].opacity=.5;CHECK(compositeNormalRegion(Timeline(state),"a",{2,0,1,1})[0]==0xff808000);
 state.cels[1].surface->offsetX=-1;CHECK(compositeNormalRegion(Timeline(state),"a",{-1,0,1,1})[0]==0x400000ff);
 state.cels[1].linkedCelId="bottom-a";bool rejected=false;try{compositeNormalRegion(Timeline(state),"a",{0,0,1,1});}catch(const std::invalid_argument&){rejected=true;}CHECK(rejected);
 Pixel unchanged=0x00112233,source=0x00010203;compositeOpaqueRgbaRow(&unchanged,&source,1);CHECK(unchanged==0x00112233);
 if(argc>1){std::ifstream f(argv[1]);unsigned a,b,expected;int count=0;while(f>>a>>b>>expected){auto actual=a;compositeOpaqueRgbaRow(&actual,&b,1);CHECK(actual==expected);++count;}CHECK(count>=10000);}
 std::cout<<"Normal layers, region clipping, frame isolation, opacity and legacy RGBA row oracle passed\n";return 0;
 }catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
