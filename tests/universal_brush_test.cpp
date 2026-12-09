#define NOMINMAX
#include "document.h"
#include <iostream>
#include <stdexcept>
using namespace moon;
#define CHECK(value) do{if(!(value))throw std::runtime_error(#value);}while(false)
void point(Document& d,int x,int y,Pixel color){d.beginStroke({x,y},color);d.commitStroke();}
int main(){try{
 const Pixel red=0xff0000ff,blue=0xffff0000;std::vector<std::size_t> all;for(int i=0;i<81;++i)all.push_back(i);
 Document outline(9,9);point(outline,4,4,blue);outline.clearHistory();const auto original=outline.pixels();
 CHECK(outline.applyUniversalBrush(all,{UniversalBrushMode::Outline,1,100},red));CHECK(outline.pixels()[4*9+4]==blue);CHECK(outline.pixels()[4*9+3]==red);CHECK(outline.pixels()[3*9+3]==0);CHECK(outline.historySize()==1);const auto result=outline.pixels();outline.undo();CHECK(outline.pixels()==original);outline.redo();CHECK(outline.pixels()==result);
 Document configured(9,9);point(configured,4,4,blue);UniversalBrushOptions custom{UniversalBrushMode::Outline,1,100};custom.outline=OutlineSettings{};custom.outline->sampling.kernel=1;custom.outline->sampling.directions=255;custom.outline->sampling.thickness=2;custom.outline->color=0xff00ff00;custom.rememberOutlineColor=true;CHECK(configured.applyUniversalBrush(all,custom,red));CHECK(configured.pixels()[2*9+2]==0xff00ff00&&configured.pixels()[40]==blue);configured.undo();custom.outline->sampling.position=0;custom.outline->sampling.thickness=1;custom.rememberOutlineColor=false;custom.outline->color=red;CHECK(configured.applyUniversalBrush(all,custom,red));CHECK(configured.pixels()[40]==red&&configured.pixels()[39]==0);
 // A stroke over blank space never outlines its own swept shape. Partial
 // coverage paints only the intersecting real-image contour, not a full ring.
 Document partial(9,9);CHECK(!partial.applyUniversalBrush(all,{UniversalBrushMode::Outline,1,100},red));point(partial,4,4,blue);partial.clearHistory();CHECK(!partial.applyUniversalBrush({40},{UniversalBrushMode::Outline,1,100},red));CHECK(partial.applyUniversalBrush({39},{UniversalBrushMode::Outline,1,100},red));CHECK(partial.pixels()[39]==red&&partial.pixels()[41]==0&&partial.pixels()[40]==blue);
 Document standalone(9,9);point(standalone,4,4,blue);OutlineSettings settings;settings.color=red;CHECK(standalone.applyOutline(settings));CHECK(standalone.pixels()==result);
 Document dilate(9,9);point(dilate,4,4,blue);CHECK(dilate.applyUniversalBrush(all,{UniversalBrushMode::Dilate,1,100},red));CHECK(dilate.pixels()[4*9+3]==blue);CHECK(dilate.applyUniversalBrush(all,{UniversalBrushMode::Erode,1,100},red));CHECK(dilate.pixels()[4*9+3]==0);
 Document fill(9,9);for(int i=2;i<=6;++i){point(fill,i,2,blue);point(fill,i,6,blue);point(fill,2,i,blue);point(fill,6,i,blue);}fill.clearHistory();CHECK(fill.applyUniversalBrush(all,{UniversalBrushMode::Fill,1,100},red));CHECK(fill.pixels()[4*9+4]==red);CHECK(fill.pixels()[2*9+4]==blue);CHECK(fill.pixels()[0]==0);CHECK(fill.historySize()==1);fill.undo();CHECK(fill.pixels()[4*9+4]==0);
 Document sampled(9,9);for(int i=2;i<=6;++i){point(sampled,i,2,blue);point(sampled,i,6,blue);point(sampled,2,i,blue);point(sampled,6,i,blue);}sampled.addLayer();sampled.clearHistory();CHECK(!sampled.applyUniversalBrush(all,{UniversalBrushMode::Fill,1,100,false},red));CHECK(sampled.applyUniversalBrush(all,{UniversalBrushMode::Fill,1,100,true},red));CHECK(sampled.pixels()[40]==red&&sampled.pixels()[22]==0);sampled.undo();CHECK(sampled.pixels()[40]==0);sampled.redo();CHECK(sampled.pixels()[40]==red);
 // Closed-loop filling must use the same gap barrier as bucket filling.
 std::vector<Pixel> input(81);for(int i=2;i<=6;++i){input[2*9+i]=input[6*9+i]=input[i*9+2]=input[i*9+6]=blue;}input[2*9+4]=0;
 auto changes=universalBrushPixels(9,9,all,{}, {UniversalBrushMode::Fill,2,100},red,[&](int x,int y){return input[y*9+x];},[](Pixel c){return c;});CHECK(changes.count(4*9+4));CHECK(!changes.count(0));
 Document noise(9,9);for(int y=3;y<=5;++y)for(int x=3;x<=5;++x)point(noise,x,y,blue);point(noise,4,4,red);CHECK(noise.applyUniversalBrush({40},{UniversalBrushMode::Denoise,1,100},red));CHECK(noise.pixels()[40]==blue);
 // Quantization delegates the closest-color decision, retaining transparent pixels.
 changes=universalBrushPixels(9,9,all,SelectionMask{4,4,1,1,{}},{UniversalBrushMode::Palette,1,100},red,[](int,int){return 0xff343434u;},[&](Pixel){return blue;});CHECK(changes.size()==1&&changes.at(40)==blue);
 Document clipped(9,9);point(clipped,4,4,blue);CHECK(!clipped.applyUniversalBrush({0},{UniversalBrushMode::Outline,1,100},red));clipped.setLayerLocked(true);CHECK(!clipped.applyUniversalBrush(all,{UniversalBrushMode::Outline,1,100},red));
 // Clipping the shared outline kernel must preserve competing source colors,
 // selection rules and the inner/outer results of the full sampler.
 timeline::Surface outlineSource;
 outlineSource.width=31;outlineSource.height=23;outlineSource.offsetX=-2;outlineSource.offsetY=3;
 outlineSource.pixels.resize(31*23);
 for(int y=2;y<21;++y)for(int x=4;x<28;++x)
  if((x/4+y/4)%3)outlineSource.pixels[y*31+x]=x%2?red:blue;
 const raster::Rect64 destination{10,7,17,14};
 for(int position:{0,1,2})for(int kernel:{0,1,2,3})for(bool selected:{false,true}){
  const OutlineSampling options{4,position,kernel,255};
  std::optional<SelectionMask> mask;
  if(selected){
   mask=SelectionMask{7,5,16,17,std::vector<unsigned char>(16*17)};
   for(std::size_t i=0;i<mask->mask.size();++i)mask->mask[i]=i%9!=0;
  }
  auto relevant=[&](std::size_t index){
   const auto x=int(index%60),y=int(index/60);
   return x>=destination.left&&x<destination.right&&y>=destination.top&&y<destination.bottom&&(!mask||selectionContains(*mask,x,y));
  };
  std::unordered_map<std::size_t,Pixel> expected,actual;
  for(auto sample:outlineSamples(outlineSource,60,52,mask,options))if(relevant(sample.index))expected.emplace(sample.index,sample.reference);
  for(auto sample:outlineSamples(outlineSource,60,52,mask,options,{},nullptr,destination))if(relevant(sample.index))actual.emplace(sample.index,sample.reference);
  CHECK(actual==expected);
 }
 // Compare retained coverage with the shared stamp geometry and exact
 // first-visit order, including a nonrectangular selection and retracing.
 for(auto shape:{BrushShape::Round,BrushShape::Square,BrushShape::Line}){
  constexpr int width=512,height=256;
  const BrushOptions brush{64,100,shape};
  std::optional<SelectionMask> mask=SelectionMask{4,5,400,200,std::vector<unsigned char>(400*200)};
  for(std::size_t i=0;i<mask->mask.size();++i)mask->mask[i]=i%7!=0;
  SmoothBrushArea coverage;
  std::vector<std::size_t> expected;
  std::unordered_set<std::size_t> seen;
  constexpr double angle=29;
  const auto footprint=selectionBrushFootprint(brush,angle);
  for(const auto segment:{std::pair<SelectionPoint,SelectionPoint>{{2,12},{380,170}},{{380,170},{2,12}},{{380,170},{190,31}}}){
   const auto before=expected.size();
   visitCoverageBrushLine(segment.first,segment.second,brush,angle,[&](SelectionPoint p){
    for(auto row:footprint.spans){
     const int y=p.y-footprint.height/2+row.y;
     for(int x=p.x-footprint.width/2+row.left;x<=p.x-footprint.width/2+row.right;++x){
      if(!selectionContains(*mask,x,y))continue;
      const auto key=std::size_t(y)*width+x;
      if(seen.insert(key).second)expected.push_back(key);
     }
    }
   });
   const auto damage=coverage.collect(width,height,segment.first,segment.second,brush,angle,mask);
   CHECK(coverage.visited==expected);
   CHECK((damage.left<damage.right)==(before!=expected.size()));
  }
  const raster::Rect64 clip{170,70,211,104};
  std::unordered_set<std::size_t> visible;
  coverage.visit(clip,[&](int y,int left,int right){
   for(int x=left;x<right;++x)CHECK(visible.insert(std::size_t(y)*width+x).second);
  });
  for(auto key:expected){
   const auto x=std::int64_t(key%width),y=std::int64_t(key/width);
   CHECK(bool(visible.count(key))==(x>=clip.left&&x<clip.right&&y>=clip.top&&y<clip.bottom));
  }
 }
 std::cout<<"Universal brush: coverage, smart closure, outline, denoise, palette, morphology, undo/redo and locked targets passed\n";
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
