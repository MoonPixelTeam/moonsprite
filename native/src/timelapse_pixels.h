#pragma once
#include "timelapse.h"
#include "document.h"
#include "layer_compositor.h"
#include "layer_style_sampler.h"
#include "image_export.h"
#include <chrono>
#include <memory>
namespace moon::timelapse {
struct PixelTile {int x=0,y=0,width=0,height=0;std::vector<Pixel> pixels;};
struct FrozenPixels {int width=0,height=0;std::vector<std::shared_ptr<const PixelTile>> tiles;};
struct Prepared {Mode mode=Mode::Smart;double capturedAt=0,changeScore=1;std::uint64_t generation=0,undoGeneration=0;bool undoStep=false;std::shared_ptr<const FrozenPixels> pixels;};
// Caller supplies dirty ONLY when the previous frozen revision, source geometry,
// and active frame match the invalidation's fromRevision. Otherwise pass nullopt.
class PixelPreparation {
 std::uint64_t identity_,revision_,contentRevision_;int sourceWidth_,sourceHeight_;std::string frame_;std::size_t next_=0;
 std::shared_ptr<FrozenPixels> result_;std::shared_ptr<const FrozenPixels> previous_;std::optional<PixelRegion> dirty_;bool committedBoundary_=false;RasterColorContext colors_;
public:
 PixelPreparation(const Document& d,Quality quality,std::shared_ptr<const FrozenPixels> previous={},std::optional<PixelRegion> dirty={},bool committedBoundary=false):identity_(d.identity()),revision_(d.revision()),contentRevision_(d.contentRevision()),sourceWidth_(d.width()),sourceHeight_(d.height()),frame_(d.frame().id),previous_(std::move(previous)),dirty_(dirty),committedBoundary_(committedBoundary),colors_(d.palette().entries,d.palette().order(),d.colorMode(),d.pixelFormat()){
  if(d.active()&&!committedBoundary_)throw std::logic_error("Recording requires a committed edit boundary");
  const auto size=captureDimensions(sourceWidth_,sourceHeight_,quality);
  result_=std::make_shared<FrozenPixels>();result_->width=size.width;result_->height=size.height;
  result_->tiles.reserve(std::size_t((size.width+63)/64)*((size.height+63)/64));
  if(!previous_||previous_->width!=size.width||previous_->height!=size.height)dirty_.reset();
  if(dirty_&&dirty_->empty())dirty_=PixelRegion{};
  if(dirty_&&!dirty_->empty()){
   const auto damage=layerStyleDamageBounds(d.timeline().state(),*dirty_,sourceWidth_,sourceHeight_);
   // Output pixels read floor(output * source / destination). Map both
   // ends of the changed source range with the inverse ceiling operation.
   auto outputEdge=[](std::int64_t edge,int source,int destination){
    const auto clamped=std::clamp<std::int64_t>(edge,0,source);
    return int((clamped*destination+source-1)/source);
   };
   const int x=outputEdge(damage.x,sourceWidth_,size.width),y=outputEdge(damage.y,sourceHeight_,size.height);
   const int right=outputEdge(std::int64_t(damage.x)+damage.w,sourceWidth_,size.width);
   const int bottom=outputEdge(std::int64_t(damage.y)+damage.h,sourceHeight_,size.height);
   dirty_=PixelRegion{x,y,std::max(0,right-x),std::max(0,bottom-y)};
  }
 }
 bool matches(const Document& d)const{return (!d.active()||committedBoundary_)&&identity_==d.identity()&&revision_==d.revision()&&contentRevision_==d.contentRevision()&&frame_==d.frame().id&&sourceWidth_==d.width()&&sourceHeight_==d.height();}
 bool advance(const Document& d,std::chrono::steady_clock::time_point deadline){
  if(!matches(d))return false;const int columns=(result_->width+63)/64,rows=(result_->height+63)/64;const auto total=std::size_t(columns)*rows;
  do{
   if(next_==total)return true;
   const int x=int(next_%columns)*64,y=int(next_/columns)*64,w=std::min(64,result_->width-x),h=std::min(64,result_->height-y);
   int left=x,top=y,right=x+w,bottom=y+h;
   std::shared_ptr<const PixelTile> old;
   if(dirty_){
    if(next_>=previous_->tiles.size())throw std::logic_error("Invalid previous recording tiles");
    old=previous_->tiles[next_];
    left=std::max(x,dirty_->x);top=std::max(y,dirty_->y);
    right=std::min(right,dirty_->x+dirty_->w);bottom=std::min(bottom,dirty_->y+dirty_->h);
    if(left>=right||top>=bottom){result_->tiles.push_back(std::move(old));++next_;continue;}
   }
   auto sourceX=[&](int px){return int(std::int64_t(px)*sourceWidth_/result_->width);};
   auto sourceY=[&](int py){return int(std::int64_t(py)*sourceHeight_/result_->height);};
   const int sx=sourceX(left),sy=sourceY(top),sw=sourceX(right-1)-sx+1,sh=sourceY(bottom-1)-sy+1;
   const auto source=compositeNormalRegion(d.timeline(),frame_,{sx,sy,sw,sh},{},nullptr,0,0,0,false,{},{},nullptr,nullptr,&colors_);
   auto tile=std::make_shared<PixelTile>();tile->x=x;tile->y=y;tile->width=w;tile->height=h;
   if(dirty_&&(left!=x||top!=y||right!=x+w||bottom!=y+h)){
    if(!old||old->x!=x||old->y!=y||old->width!=w||old->height!=h||old->pixels.size()!=std::size_t(w)*h)
     throw std::logic_error("Invalid previous recording tile");
    tile->pixels=old->pixels;
   }
   else tile->pixels.resize(std::size_t(w)*h);
   for(int py=top;py<bottom;++py)for(int px=left;px<right;++px){
    tile->pixels[std::size_t(py-y)*w+px-x]=source[std::size_t(sourceY(py)-sy)*sw+sourceX(px)-sx];
   }
   result_->tiles.push_back(std::move(tile));++next_;
  }while(std::chrono::steady_clock::now()<deadline);return next_==total;
 }
 bool complete()const{return result_->tiles.size()==std::size_t((result_->width+63)/64)*((result_->height+63)/64);}
 std::shared_ptr<const FrozenPixels> finish(){if(!complete())throw std::logic_error("Recording preparation incomplete");return result_;}
};
inline std::vector<Pixel> materialize(const FrozenPixels& f){if(f.width<1||f.height<1)throw std::invalid_argument("Invalid recording pixels");std::vector<Pixel> pixels(std::size_t(f.width)*f.height);for(const auto& t:f.tiles){if(!t||t->x<0||t->y<0||t->width<1||t->height<1||t->x+t->width>f.width||t->y+t->height>f.height||t->pixels.size()!=std::size_t(t->width)*t->height)throw std::invalid_argument("Invalid recording tile");for(int y=0;y<t->height;++y)std::copy_n(t->pixels.begin()+std::size_t(y)*t->width,t->width,pixels.begin()+std::size_t(t->y+y)*f.width+t->x);}return pixels;}
// Invoke on encoder worker. It never retains document, UI or mutable buffers.
inline Bytes encodePreparedPng(const Prepared& p){if(!p.pixels)throw std::invalid_argument("Missing frozen recording");return encodeRgbaImagePng(p.pixels->width,p.pixels->height,materialize(*p.pixels)).png;}
}
