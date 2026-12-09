
#include "document.h"
#include <memory>
using namespace moon;
void imageBrushModesRegression(){
 auto require=[](bool ok){if(!ok)throw std::runtime_error("Image brush paint-mode regression");};
 PatternBrush image;image.width=2;image.height=1;image.coverage={255,255};image.colors={0x800000ff,0xff00ff00};image.sourceX=1;
 const auto original=std::vector<Pixel>(24,0xffff0000);
 // Cached stamps remain exact across phases and after replacing an asset
 // in place. The scaled 3x5 mask also exercises Bayer's four-pixel period.
 PatternBrush mask;mask.width=3;mask.height=5;mask.intrinsicSize=false;
 mask.coverage={0,65,255,120,250,160,3,255,160,200,1,70,80,150,220};
 for(auto mode:{PatternPaintMode::Paint,PatternPaintMode::Source,PatternPaintMode::Target}){
  for(int x=-8;x<8;++x){
   const auto expected=prepareImageBrushStamp(mask,9,31,mode,x,x+1,-4,3);
   const auto cached=cachedImageBrushStamp(mask,9,31,mode,x,x+1,-4,3);
   require(cached->width==expected.width&&cached->height==expected.height&&cached->samples.size()==expected.samples.size());
   for(std::size_t i=0;i<expected.samples.size();++i){
    const auto& a=cached->samples[i];const auto& b=expected.samples[i];
    require(a.x==b.x&&a.y==b.y&&a.coverage==b.coverage&&a.color==b.color);
   }
  }
 }
 const auto prior=cachedImageBrushStamp(image,1,0);
 image.colors[0]=0xff778899;
 const auto edited=cachedImageBrushStamp(image,1,0);
 require(edited!=prior&&edited->samples[0].color==0xff778899&&prior->samples[0].color==0x800000ff);
 image.colors[0]=0x800000ff;
 for(auto mode:{PatternPaintMode::Source,PatternPaintMode::Target}){
  auto doc=std::make_unique<Document>(Document::fromImage(8,3,original,U"Pattern modes"));BrushOptions b;b.imagePaintMode=mode;
  const auto preview=doc->brushPreview({3,1},{4,1},0xffffffff,b,&image,0);doc->beginStroke({3,1},0xffffffff,b,&image);doc->updateStroke({4,1});const auto expected=doc->canvasPixels();
  require(expected[10]==(mode==PatternPaintMode::Source?0xff00ff00:0xff7f0080)&&expected[11]==(mode==PatternPaintMode::Source?0xff7f0080:0xff00ff00)&&expected[12]==(mode==PatternPaintMode::Source?0xff00ff00:0xff7f0080));
  auto projected=original;for(auto [i,v]:preview)projected[i]=v;require(projected==expected);doc->cancelStroke();require(doc->canvasPixels()==original&&doc->historyPosition()==0);
  doc->beginStroke({3,1},0xffffffff,b,&image,0,nullptr,false);doc->configureStrokeDynamics(b,&image,0xffffffff,0xff000000,0);doc->updateDynamicStroke({3,1},{3,1,1,100,0,{}},true);doc->updateDynamicStroke({4,1},{4,1,1,100,0,{}});require(doc->canvasPixels()==expected);doc->cancelStroke();require(doc->canvasPixels()==original&&doc->historyPosition()==0);
  doc->beginStroke({3,1},0xffffffff,b,&image);doc->updateStroke({4,1});require(doc->commitStroke()&&doc->historyPosition()==1);doc->undo();require(doc->canvasPixels()==original);doc->redo();require(doc->canvasPixels()==expected);
 }
 auto doc=std::make_unique<Document>(Document::fromImage(8,3,original,U"Paint default"));doc->beginStroke({3,1},0xffffffff,{},&image);require(doc->canvasPixels()[10]==0x800000ff);doc->cancelStroke();
#ifdef _WIN32
 // Path order, overlap, clipping and transparent RGBA stay identical to
 // the general painter. Replay the same gesture on the same baseline.
 auto direct=std::make_unique<Document>(Document::fromImage(160,120,std::vector<Pixel>(160*120,0x60442617),U"Pattern overwrite"));
 PatternBrush large;large.width=47;large.height=39;
 large.coverage.assign(47*39,255);large.colors.resize(47*39);
 const auto baseline=direct->canvasPixels();
 for(unsigned i=0;i<large.colors.size();++i)large.colors[i]=(i%7==0)?0:(0x24000000u|(i*0x914du&0xffffffu));
 for(const int opacity:{1,47,100})for(const double angle:{0.,38.}){
  const BrushOptions brush{1,opacity,BrushShape::Square};
  const auto paint=[&](bool reference){
   _putenv_s("MOONSPRITE_PATTERN_WRITE_REFERENCE",reference?"1":"");
   direct->beginStroke({-3,3},0xffffffff,brush,&large,angle);
   for(const auto p:{Point{53,12},Point{101,82},Point{135,112},Point{64,62},Point{12,2}})direct->updateStroke(p);
   auto result=direct->canvasPixels();require(direct->commitStroke());direct->undo();
   require(direct->canvasPixels()==baseline);
   direct->redo();require(direct->canvasPixels()==result);direct->undo();
   return result;
  };
  require(paint(true)==paint(false));
 }
#endif
 const auto rotated=prepareImageBrushStamp(image,1,90,PatternPaintMode::Source,3,1,2,1);require(rotated.width==1&&rotated.height==2&&rotated.samples.size()==2&&rotated.samples[0].color==0x800000ff&&rotated.samples[1].color==0xff00ff00);
}
