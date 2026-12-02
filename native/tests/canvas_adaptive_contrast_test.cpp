#include "canvas_adaptive_contrast.h"
#include "os/system.h"
#include "os/surface.h"
#include "ui/paint.h"
#include "os/skia/skia_surface.h"
#include "include/core/SkImage.h"
#include "include/core/SkSurface.h"
#include "include/core/SkCanvas.h"
#include "include/core/SkPaint.h"
#include "include/core/SkShader.h"
#include "include/core/SkTileMode.h"
#include "include/core/SkSamplingOptions.h"
#include "include/core/SkData.h"
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>
#include <array>
#include <cmath>
#include <cstdlib>
using namespace moon;
int main(int argc,char** argv){try{
 if(argc!=2)throw std::runtime_error("Expected actual legacy oracle path");std::ifstream input(argv[1]);int count;if(!(input>>count)||count<1)throw std::runtime_error("Missing legacy adaptive contrast oracle");
 auto system=os::System::make();system->setAppMode(os::AppMode::GUI);
 {auto surface=os::instance()->makeRgbaSurface(12,4);surface->clear();ui::Graphics g(surface);g.fillRect(gfx::rgba(128,128,128),{0,0,4,4});g.fillRect(gfx::rgba(192,192,192),{4,0,4,4});g.fillRect(gfx::rgba(128,128,128),{8,0,4,4});
  auto pixels=SkSurfaces::Raster(SkImageInfo::MakeN32Premul(12,4));pixels->getCanvas()->clear(SK_ColorTRANSPARENT);SkPaint dark;dark.setColor(SK_ColorBLACK);pixels->getCanvas()->drawRect(SkRect::MakeXYWH(8,0,4,4),dark);auto image=pixels->makeImageSnapshot();auto shader=image->makeShader(SkTileMode::kDecal,SkTileMode::kDecal,SkSamplingOptions(SkFilterMode::kNearest));
  std::vector<gfx::Rect> marks{{1,1,2,2},{5,1,2,2},{9,1,2,2}};fillCanvasAdaptiveContrast(g,marks,shader);
  if(surface->getPixel(2,2)!=gfx::rgba(0,0,0)||surface->getPixel(6,2)!=gfx::rgba(0,0,0)||surface->getPixel(10,2)!=gfx::rgba(255,255,255))throw std::runtime_error("Artwork contrast depends on checker color or ignores opaque dark artwork");
  g.fillRect(gfx::rgba(0,0,0),{4,0,4,4});const std::uint8_t one=255;auto cross=SkImages::RasterFromData(SkImageInfo::MakeA8(1,1),SkData::MakeWithCopy(&one,1),1);
  drawCanvasAdaptiveMask(g,cross,{5,1,2,2},{},shader,std::make_pair(gfx::rgba(192,192,192),gfx::rgba(128,128,128)));
  if(surface->getPixel(6,2)!=gfx::rgba(255,255,255))throw std::runtime_error("Pointer failed to contrast black hover brush preview");

 }
if(std::getenv("MOONSPRITE_ARTWORK_CONTRAST_ONLY")){std::cout<<"Artwork contrast checker independence passed\n";return 0;}
int maximum=0,coverageDelta=0,browserDelta=0;
 for(int sample=0;sample<count;++sample){int w,h,dx,dy,cx,cy,cw,ch,segments;float width;std::array<float,6> matrix;input>>w>>h>>width;for(auto& value:matrix)input>>value;input>>dx>>dy>>cx>>cy>>cw>>ch>>segments;
  gfx::Path path;for(int i=0;i<segments;++i){float x,y,a,b;input>>x>>y>>a>>b;path.moveTo(x,y).lineTo(a,b);}auto surface=os::instance()->makeRgbaSurface(w,h);surface->clear();std::vector<unsigned> base(std::size_t(w)*h),filtered(base.size()),browserMask(base.size()),expected(base.size());
  {ui::Graphics g(surface);for(int y=0;y<h;++y)for(int x=0;x<w;++x){unsigned value;input>>value;base[std::size_t(y)*w+x]=value;g.putPixel(gfx::rgba(value&255,(value>>8)&255,(value>>16)&255,value>>24),x,y);}}
  for(auto* words:{&filtered,&browserMask,&expected})for(auto& value:*words)input>>value;if(!input)throw std::runtime_error("Truncated legacy oracle");
  {ui::Graphics g(nullptr,surface,dx,dy);g.saveClip();g.clipRect({cx,cy,cw,ch});g.setMatrix(gfx::Matrix::MakeAll(matrix[0],matrix[2],matrix[4],matrix[1],matrix[3],matrix[5],0,0,1));drawCanvasAdaptiveContrast(g,path,width);g.restoreClip();}
  // Independent reference: browser-filtered backing as a full immutable image,
  // drawn through a path transformed into device coordinates. Production uses
  // a reusable cropped snapshot/local shader; this reference has no crop.
  auto reference=os::instance()->makeRgbaSurface(w,h),filteredSurface=os::instance()->makeRgbaSurface(w,h);reference->clear();filteredSurface->clear();
  {ui::Graphics r(reference),f(filteredSurface);for(int y=0;y<h;++y)for(int x=0;x<w;++x){const auto b=base[std::size_t(y)*w+x],v=filtered[std::size_t(y)*w+x];r.putPixel(gfx::rgba(b&255,(b>>8)&255,(b>>16)&255,b>>24),x,y);f.putPixel(gfx::rgba(v&255,(v>>8)&255,(v>>16)&255,v>>24),x,y);}}
  {os::SurfaceLock lock(reference.get());auto* native=static_cast<os::SkiaSurface*>(reference.get());auto image=SkImages::RasterFromBitmap(static_cast<os::SkiaSurface*>(filteredSurface.get())->bitmap());SkPaint paint;paint.setStyle(SkPaint::kStroke_Style);paint.setStrokeWidth(width*std::hypot(matrix[0],matrix[1]));paint.setAntiAlias(true);paint.setShader(image->makeShader(SkTileMode::kDecal,SkTileMode::kDecal,SkSamplingOptions(SkFilterMode::kNearest)));auto device=path;device.transform(gfx::Matrix::MakeAll(matrix[0],matrix[2],matrix[4]+dx,matrix[1],matrix[3],matrix[5]+dy,0,0,1));native->canvas().save();native->canvas().clipRect(SkRect::MakeXYWH(float(cx+dx),float(cy+dy),float(cw),float(ch)));native->canvas().drawPath(device.skPath(),paint);native->canvas().restore();}
  auto coverage=os::instance()->makeRgbaSurface(w,h);coverage->clear();{ui::Graphics g(nullptr,coverage,dx,dy);g.saveClip();g.clipRect({cx,cy,cw,ch});g.setMatrix(gfx::Matrix::MakeAll(matrix[0],matrix[2],matrix[4],matrix[1],matrix[3],matrix[5],0,0,1));ui::Paint paint(gfx::rgba(255,255,255,255));paint.style(ui::Paint::Stroke);paint.strokeWidth(width);paint.antialias(true);g.drawPath(path,paint);g.restoreClip();}
  for(int y=0;y<h;++y)for(int x=0;x<w;++x){const auto index=std::size_t(y)*w+x;const int nativeCoverage=gfx::geta(coverage->getPixel(x,y)),legacyCoverage=browserMask[index]>>24;coverageDelta=std::max(coverageDelta,std::abs(nativeCoverage-legacyCoverage));if((nativeCoverage==255&&legacyCoverage==0)||(legacyCoverage==255&&nativeCoverage==0))throw std::runtime_error("Transformed native/browser path interiors differ");
   const auto target=reference->getPixel(x,y);const unsigned value=gfx::getr(target)|(gfx::getg(target)<<8)|(gfx::getb(target)<<16)|(unsigned(gfx::geta(target))<<24);
   const auto actual=surface->getPixel(x,y);const int channels[]={gfx::getr(actual),gfx::getg(actual),gfx::getb(actual),gfx::geta(actual)};for(int channel=0;channel<4;++channel){const int difference=std::abs(channels[channel]-int((value>>(channel*8))&255));browserDelta=std::max(browserDelta,std::abs(channels[channel]-int((expected[index]>>(channel*8))&255)));maximum=std::max(maximum,difference);if((sample%6==0||sample%6==2||sample%6==3)&&std::abs(channels[channel]-int((expected[index]>>(channel*8))&255))>2)throw std::runtime_error("Integer native/browser pixel mismatch sample="+std::to_string(sample)+" x="+std::to_string(x)+" y="+std::to_string(y));if(difference>2)throw std::runtime_error("Adaptive contrast browser mismatch sample="+std::to_string(sample)+" x="+std::to_string(x)+" y="+std::to_string(y)+" channel="+std::to_string(channel)+" actual="+std::to_string(channels[channel])+" expected="+std::to_string((value>>(channel*8))&255));}}
  // The new fill/batch/mask entry points share the same real-browser
  // filtered backing, with independent ordinary Skia draws as reference.
  for(int operation=0;operation<4;++operation){
   auto actual=os::instance()->makeRgbaSurface(w,h),ref=os::instance()->makeRgbaSurface(w,h);actual->clear();ref->clear();
   for(auto dst:{actual,ref}){ui::Graphics g(dst);for(int y=0;y<h;++y)for(int x=0;x<w;++x){const auto v=base[std::size_t(y)*w+x];g.putPixel(gfx::rgba(v&255,(v>>8)&255,(v>>16)&255,v>>24),x,y);}}
   const std::vector<gfx::Rect> rectangles={{4,3,12,9},{9,7,14,8},{4,3,12,9}};gfx::Path filled;for(const auto& r:rectangles)filled.rect(r);
   const std::uint8_t maskBytes[]={0,255,255,0,255,0,255,255,0,255,255,0};auto mask=SkImages::RasterFromData(SkImageInfo::MakeA8(4,3),SkData::MakeWithCopy(maskBytes,sizeof(maskBytes)),4);
   const gfx::RectF target(3,4,24,18);const auto custom=gfx::rgba(38,117,201,93);
   {ui::Graphics g(nullptr,actual,dx,dy);g.saveClip();g.clipRect({cx,cy,cw,ch});g.setMatrix(gfx::Matrix::MakeAll(matrix[0],matrix[2],matrix[4],matrix[1],matrix[3],matrix[5],0,0,1));if(operation==0)fillCanvasAdaptiveContrast(g,filled);else if(operation==1)fillCanvasAdaptiveContrast(g,rectangles);else drawCanvasAdaptiveMask(g,mask,target,operation==3?std::optional<gfx::Color>{custom}:std::optional<gfx::Color>{});g.restoreClip();}
   {auto* native=static_cast<os::SkiaSurface*>(ref.get());os::SurfaceLock lock(ref.get());auto& canvas=native->canvas();canvas.save();canvas.clipRect(SkRect::MakeXYWH(float(cx+dx),float(cy+dy),float(cw),float(ch)));canvas.concat(SkMatrix::MakeAll(matrix[0],matrix[2],matrix[4]+dx,matrix[1],matrix[3],matrix[5]+dy,0,0,1));SkPaint paint;paint.setAntiAlias(true);SkMatrix inverse;canvas.getTotalMatrix().invert(&inverse);auto image=SkImages::RasterFromBitmap(static_cast<os::SkiaSurface*>(filteredSurface.get())->bitmap());paint.setShader(image->makeShader(SkTileMode::kDecal,SkTileMode::kDecal,SkSamplingOptions(SkFilterMode::kNearest),&inverse));
    if(operation==0)canvas.drawPath(filled.skPath(),paint);else if(operation==1){for(const auto& r:rectangles)canvas.drawRect(SkRect::MakeXYWH(float(r.x),float(r.y),float(r.w),float(r.h)),paint);}else{std::uint8_t normalized[12];for(int i=0;i<12;++i)normalized[i]=maskBytes[i]?255:0;auto fullMask=SkImages::RasterFromData(SkImageInfo::MakeA8(4,3),SkData::MakeWithCopy(normalized,sizeof(normalized)),4);const auto local=SkMatrix::MakeAll(6,0,target.x,0,6,target.y,0,0,1);auto maskShader=fullMask->makeShader(SkTileMode::kClamp,SkTileMode::kClamp,SkSamplingOptions(SkFilterMode::kNearest),&local);auto color=operation==3?SkShaders::Color(SkColorSetARGB(93,38,117,201)):paint.refShader();paint.setShader(SkShaders::Blend(SkBlendMode::kDstIn,color,maskShader));gfx::Path bounds;bounds.skPath().addRect(SkRect::MakeXYWH(target.x,target.y,target.w,target.h));canvas.drawPath(bounds.skPath(),paint);}canvas.restore();}
   for(int y=0;y<h;++y)for(int x=0;x<w;++x){const auto a=actual->getPixel(x,y),b=ref->getPixel(x,y);const int diffs[]={std::abs(gfx::getr(a)-gfx::getr(b)),std::abs(gfx::getg(a)-gfx::getg(b)),std::abs(gfx::getb(a)-gfx::getb(b)),std::abs(gfx::geta(a)-gfx::geta(b))};for(auto diff:diffs)if(diff>2)throw std::runtime_error("Adaptive fill/mask mismatch operation="+std::to_string(operation)+" sample="+std::to_string(sample)+" x="+std::to_string(x)+" y="+std::to_string(y)+" delta="+std::to_string(diff));}
  }
 }
 std::cout<<count<<" browser filter/native coverage cases passed; max 8-bit channel delta "<<maximum<<" (rounding tolerance 2); separate browser/native AA coverage delta "<<coverageDelta<<", rendered delta "<<browserDelta<<".\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
