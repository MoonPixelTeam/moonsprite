#include "document.h"
#include "brush_dynamics.h"
#include "basic_brush_stamp.h"
#include "solid_brush_ink.h"
#include "stroke_coverage_cache.h"
#include "brush_pixel_orbit.h"
#include "raster_pixel_edit.h"
namespace moon {
namespace {
struct DynamicCoverageScope;
thread_local DynamicCoverageScope* dynamicCoverageScope=nullptr;
struct DynamicCoverageScope {
 const Document* owner;std::optional<StrokeCoverageCache> cache;DynamicCoverageScope* previous;std::optional<BrushPathPoint> lastStamp;
 DynamicCoverageScope(const Document* document,std::unordered_map<std::uint64_t,int>& coverage,Pixel color,bool active):owner(document),previous(dynamicCoverageScope){
  if(active)cache.emplace(coverage,(color>>24)?color:0);
  for(auto scope=previous;scope;scope=scope->previous)if(scope->owner==document){if(scope->cache)scope->cache->clear();scope->lastStamp.reset();}
  dynamicCoverageScope=this;
 }
 ~DynamicCoverageScope(){dynamicCoverageScope=previous;}
 DynamicCoverageScope(const DynamicCoverageScope&)=delete;
};
}
void Document::paintAlignedStrokePath(const std::vector<BrushPathPoint>& path,bool reset){
 if(auto edit=freeTileSourceStrokeDocument()){
  try{
   // Grow first: a later point can move the temporary raster origin.
   for(const auto& p:path)freeTileSourceStrokePoint({p.x,p.y},false);
   auto local=path;for(auto& p:local){const auto q=freeTileSourceStrokePoint({p.x,p.y},false);p.x=q.x;p.y=q.y;}
   edit->paintAlignedStrokePath(local,reset);publishFreeTileSourceStroke();
  }catch(...){cancelFreeTileSourceStroke();throw;}return;
 }
 if(!active_||((tileStrokeIncremental_||tileStrokeBefore_)&&tileSelection_.mode==tiles::Mode::Paint))return;
 change_={};
 try{
  DynamicCoverageScope coverageScope(this,inkStampCoverage_,color_,dynamicStroke_&&!dynamicImage_&&!dynamicBase_.perfectPixels&&dynamicBase_.shape!=BrushShape::Line&&!strokeColorReplacement_&&!std::getenv("MOONSPRITE_DYNAMIC_CACHE_REFERENCE"));
  if(reset){
   for(const auto& delta:pending_){strokePixel(delta.index)=strokeColors_?strokeColors_->packedValue(timeline::RasterFormat::Indexed,delta.before):delta.before;change_.include(int(delta.index%width_),int(delta.index/width_));}
   // Keep the transaction, inherited baseline, image origin and source target.
   pending_.clear();pendingLookup_.clear();imageEraseCoverage_.clear();inkStampCoverage_.clear();perfectPath_.clear();perfectTailPixels_.clear();perfectTailErase_.clear();perfectTailInk_.clear();perfectStable_=perfectPendingStart_=0;capturingPerfectTail_=false;hasPreviousStamp_=false;
  }
  auto paint=[&](BrushPathPoint p){if(dynamicStroke_)dynamicStamp(p);else stamp(p.x,p.y);};
  if(path.size()==1)paint(path.front());
  for(std::size_t segment=1;segment<path.size();++segment){
   const auto from=path[segment-1],to=path[segment];const auto& base=dynamicStroke_?dynamicBase_:brush_;
   const bool bridge=base.shape==BrushShape::Line&&std::max(from.size,to.size)>1&&(std::abs(std::fmod(from.angle,180))>=.0001||std::abs(std::fmod(to.angle,180))>=.0001);
   const auto points=bridge?selectionContinuousLine({from.x,from.y},{to.x,to.y},true):selectionLine({from.x,from.y},{to.x,to.y},true);
   int since=0,previousSize=-1;hasPreviousStamp_=false;
   for(std::size_t i=0;i<points.size();++i){const double t=points.size()<=1?1:double(i)/(points.size()-1);
    BrushPathPoint p{points[i].x,points[i].y,dynamics::rounded(from.size+(to.size-from.size)*t),dynamics::rounded(from.opacity+(to.opacity-from.opacity)*t),dynamics::interpolateAngle(from.angle,to.angle,t),from.gradient&&to.gradient?std::optional<double>{*from.gradient+(*to.gradient-*from.gradient)*t}:to.gradient};
    int reach=p.size;if(dynamicStroke_){if(dynamicImage_)reach=imageBrushGeometry(*dynamicImage_,p.size,p.angle).extent();else{auto brush=base;brush.size=p.size;const auto footprint=selectionBrushFootprint(brush,p.angle);reach=std::max(footprint.width,footprint.height);}}else if(imageStamp_)reach=std::max(imageStamp_->width,imageStamp_->height);else reach=basicBrushExtent(base,strokeImageAngle_);
    const int spacing=base.shape==BrushShape::Line?1:std::max(1,reach/16);if(i)++since;
    if(!i||i+1==points.size()||p.size!=previousSize||since>=spacing){paint(p);since=0;previousSize=p.size;}
   }
  }
  if(!path.empty()){dynamicLast_=path.back();last_={path.back().x,path.back().y};}publishChange();
 }catch(...){cancelStroke();throw;}
}
void Document::configureStrokeDynamics(BrushOptions base,const PatternBrush* image,Pixel start,Pixel end,int dither){if(auto edit=freeTileSourceStrokeDocument()){edit->configureStrokeDynamics(base,image,start,end,dither);return;}if(!active_)return;dynamicStroke_=true;dynamicBase_=base;dynamicImage_=image?std::optional<PatternBrush>{*image}:std::nullopt;dynamicGradientStart_=start;dynamicGradientEnd_=end;dynamicDither_=dither;perfectPath_.clear();hasPreviousStamp_=false;}
void Document::dynamicStamp(BrushPathPoint sample){
 if(strokeRepeat_!=repeat::Mode::Off){const auto local=repeat::wrap({double(sample.x),double(sample.y)},width_,height_,strokeRepeat_);sample.x=int(local.x);sample.y=int(local.y);}

 BrushOptions b=dynamicBase_;b.size=std::clamp(sample.size,1,64);b.opacity=std::clamp(sample.opacity,0,100);const auto footprint=dynamicImage_||imagePattern_?SelectionBrushFootprint{}:selectionBrushFootprint(b,sample.angle);
 const bool directOrbit=!symmetryHas(symmetryAxes)&&strokeRepeat_==repeat::Mode::Off&&!std::getenv("MOONSPRITE_DYNAMIC_ORBIT_REFERENCE");
 const auto fallback=dynamicImage_&&!imagePattern_?cachedImageBrushStamp(*dynamicImage_,b.size,sample.angle):nullptr;const ImageBrushStamp* image=imagePattern_?&imagePattern_->at(sample.x,sample.y,b.size,sample.angle):fallback?&*fallback:nullptr;
 std::optional<GradientSampler> sampler;
 if(sample.gradient){GradientSpec gradient;gradient.first=dynamicGradientStart_;gradient.last=dynamicGradientEnd_;gradient.dither=dynamicDither_;sampler.emplace(std::move(gradient));}
 const SolidBrushInk preparedInk(color_,b.opacity,b.ink);
 const bool solidInk=!image&&!sample.gradient&&!strokeColors_&&!std::getenv("MOONSPRITE_BRUSH_PREPARED_REFERENCE");
 const bool earlyCoverage=!std::getenv("MOONSPRITE_DYNAMIC_COVERAGE_REFERENCE");
 auto* scope=dynamicCoverageScope&&dynamicCoverageScope->owner==this&&dynamicCoverageScope->cache?dynamicCoverageScope:nullptr;
 const bool cachedCoverage=scope&&earlyCoverage&&!image&&!sample.gradient&&!b.perfectPixels&&!capturingPerfectTail_&&!strokeColorReplacement_&&b.size>=16;
 if(scope&&!cachedCoverage)scope->cache->clear();
 // Reuse the ordinary brush's legacy preceding-row subtraction. A previous
 // solid stamp already claimed at least this coverage everywhere it touched.
 const bool reuseOrbitOverlap=directOrbit||!std::getenv("MOONSPRITE_COMPLEX_SPAN_REFERENCE");
 const bool spanReuse=cachedCoverage&&reuseOrbitOverlap&&b.ink!=InkMode::LockAlpha&&
  (b.opacity>0||b.ink==InkMode::CopyAlphaColor)&&!std::getenv("MOONSPRITE_DYNAMIC_SPAN_REFERENCE");
 const auto previous=spanReuse?scope->lastStamp:std::optional<BrushPathPoint>{};
 const bool subtractPrevious=previous&&previous->size==b.size&&
  basicBrushGeometryAngle(b,previous->angle)==basicBrushGeometryAngle(b,sample.angle)&&
  (b.ink==InkMode::CopyAlphaColor||previous->opacity>=b.opacity);
 if(scope)scope->lastStamp.reset();
 const bool solidRows=solidInk&&directOrbit&&earlyCoverage&&!selection_&&!b.dither&&!b.perfectPixels&&
  !capturingPerfectTail_&&!maskStroke_&&!strokeColorReplacement_&&inheritedStrokeBaseline_.empty()&&
  colorMode_==color_mode::Mode::Rgba&&pixelFormat_==color_mode::PixelFormat::Rgba32&&
  !std::getenv("MOONSPRITE_DYNAMIC_ROWS_REFERENCE");
 const int solidAmount=b.ink==InkMode::CopyAlphaColor?255:dynamics::rounded(255*b.opacity/100.);
 auto paint=[&](int x,int y,int coverage,std::optional<Pixel> imageColor){if(x<0||y<0||x>=width_||y>=height_||(selection_&&!selectionContains(selection_,x,y)))return;
  Pixel source=sample.gradient?sampler->forAmount(*sample.gradient,x,y):imageColor.value_or(color_);if(sample.gradient&&imageColor)source=(source&0xffffff)|(Pixel(dynamics::rounded((source>>24)*(*imageColor>>24)/255.))<<24);
  const int amount=b.ink==InkMode::CopyAlphaColor?coverage:dynamics::rounded(coverage*b.opacity/100.);if(!amount)return;
  const auto index=std::size_t(y)*width_+x;if(plotStrokeColorReplacement(index,dynamics::rounded(coverage*b.opacity/100.)))return;capturePerfectPixel(index);
  const bool intrinsic=dynamicImage_&&dynamicImage_->intrinsicSize;const bool transparentGradient=sample.gradient&&(!(dynamicGradientStart_>>24)||!(dynamicGradientEnd_>>24)||!(source>>24));
  const bool direct=intrinsic&&b.imagePaintMode==PatternPaintMode::Paint&&b.ink==InkMode::Simple&&(color_>>24)&&!transparentGradient;
  const std::uint64_t key=(std::uint64_t(index)<<32)|(sample.gradient||!(color_>>24)?0u:source);
  auto claimCoverage=[&]{if(cachedCoverage)return scope->cache->claim(index,amount,b.ink==InkMode::LockAlpha);
   auto seen=inkStampCoverage_.find(key);if(!direct&&seen!=inkStampCoverage_.end()&&(seen->second>amount||(seen->second==amount&&!sample.gradient&&b.ink!=InkMode::LockAlpha)))return false;
   capturePerfectInkCoverage(key);if(earlyCoverage&&seen!=inkStampCoverage_.end())seen->second=amount;else inkStampCoverage_[key]=amount;return true;};
  // Overlapping stamps commonly add no coverage. Reject those before loading
  // sparse pixels, history pages and inherited baselines; retain perfect-tail capture.
  if(earlyCoverage&&!claimCoverage())return;
  const auto found=pendingLookup_[index];const Pixel current=readStrokePixel(index);auto inherited=inheritedStrokeBaseline_.find(index);const Pixel before=inherited!=inheritedStrokeBaseline_.end()?inherited->second:found<0?current:pending_[found].before;
  if(!earlyCoverage&&!claimCoverage())return;
  Pixel value;
  if(strokeColors_){const auto next=raster::indexedBrushValue(current,before,source,coverage,b.opacity,b.ink,*strokeColors_,!sample.gradient&&!(color_>>24),direct,bool(sample.gradient),transparentGradient,imageColor?*imageColor>>24:255);if(!next)return;value=*next;}
  else if(solidInk)value=preparedInk(b.ink==InkMode::CopyAlphaColor?current:before);
  else if(b.ink==InkMode::Simple&&!sample.gradient&&!(color_>>24)){int erase=amount;if(imageColor)erase=dynamics::rounded(erase*(*imageColor>>24)/255.);value=erase==255?0:(before&0xffffff)|(Pixel(dynamics::rounded((before>>24)*(1-erase/255.)))<<24);}
  else if(direct)value=imageBrushDirectPixel(source,coverage,b.opacity);
  else if(sample.gradient&&!(source>>24))value=current;
  else {const auto destination=b.ink==InkMode::LockAlpha?before:transparentGradient||b.ink==InkMode::CopyAlphaColor?current:before;const auto stamped=resolveInkStampColor(b.ink,source,coverage,b.opacity);value=b.ink==InkMode::Simple&&!(stamped>>24)?sample.gradient?destination:stamped:applyInkColor(b.ink,destination,stamped);}
  if(!strokeColors_)value=normalizeCanvasPacked(value,bool(maskStroke_));if(current==value)return;if(strokeGrowthSurface_)ensureStrokePixel(index);if(found<0){pending_.push_back({index,current,value});pendingLookup_.set(index,int(pending_.size()-1));}else pending_[found].after=value;strokePixel(index)=value;change_.include(x,y);
 };
 std::optional<BrushPixelOrbit> orbit;if(!directOrbit)orbit.emplace(width_,height_,symmetryAxes,symmetryCenter(),strokeRepeat_);
 auto point=[&](int x,int y,int coverage,std::optional<Pixel> color){if(directOrbit)paint(x,y,coverage,color);else orbit->visit({x,y},[&](auto q){paint(q.x,q.y,coverage,color);});};
 if(image){for(const auto& offset:image->samples)point(sample.x-image->width/2+offset.x,sample.y-image->height/2+offset.y,offset.coverage,offset.color);}
 else for(const auto& row:footprint.spans){const int y=sample.y-footprint.height/2+row.y;
  if(directOrbit&&(y<0||y>=height_))continue;
  const int left=sample.x-footprint.width/2+row.left,right=sample.x-footprint.width/2+row.right;
  auto paintRange=[&](int from,int to){
   const int left=directOrbit?std::max(0,from):from,right=directOrbit?std::min(width_-1,to):to;
   if(right<left)return;
   const bool covered=strokeCanvasStorage_||(y>=strokeOffsetY_&&std::int64_t(y)<std::int64_t(strokeOffsetY_)+std::int64_t(strokePixels_->size()/std::max(1,strokeStride_))&&
    left>=strokeOffsetX_&&std::int64_t(right)<std::int64_t(strokeOffsetX_)+strokeStride_);
   if(!solidRows||!covered){for(int x=left;x<=right;++x){if(!brushDitherContains(b,x,y))continue;point(x,y,255,{});}return;}
   if(!solidAmount)return;
   auto index=std::size_t(y)*width_+left;
   auto* pixel=strokePixels_->data()+(strokeCanvasStorage_?index:std::size_t(y-strokeOffsetY_)*strokeStride_+left-strokeOffsetX_);
   int changedLeft=right+1,changedRight=left;
   for(int x=left;x<=right;){int count=right-x+1;auto* slots=pendingLookup_.rowSlots(x,y,count);
    for(int i=0;i<count;++i,++index,++pixel){
     if(cachedCoverage){if(!scope->cache->claim(index,solidAmount,b.ink==InkMode::LockAlpha))continue;}
     else{const auto key=(std::uint64_t(index)<<32)|((color_>>24)?color_:0u);auto seen=inkStampCoverage_.find(key);
      if(seen!=inkStampCoverage_.end()){if(seen->second>solidAmount||(seen->second==solidAmount&&b.ink!=InkMode::LockAlpha))continue;seen->second=solidAmount;}
      else inkStampCoverage_.emplace(key,solidAmount);
     }
     const int found=slots[i];const Pixel current=*pixel,before=found<0?current:pending_[found].before;
     const Pixel value=preparedInk(b.ink==InkMode::CopyAlphaColor?current:before);
     if(current==value)continue;
     if(found<0){pending_.push_back({index,current,value});slots[i]=int(pending_.size()-1);}else pending_[found].after=value;
     *pixel=value;changedLeft=std::min(changedLeft,x+i);changedRight=x+i;
    }
    x+=count;
   }
   if(changedRight>=changedLeft){change_.include(changedLeft,y);change_.include(changedRight,y);}
  };
  const BrushSpan* priorRow=nullptr;
  if(subtractPrevious){const auto localY=std::int64_t(y)-previous->y+footprint.height/2;
   const auto index=footprint.spans.empty()?-1:localY-footprint.spans.front().y;
   if(index>=0&&index<std::int64_t(footprint.spans.size())){const auto& candidate=footprint.spans[std::size_t(index)];if(candidate.y==localY&&candidate.right>=candidate.left)priorRow=&candidate;}
  }
  if(priorRow){const auto priorLeft=std::int64_t(previous->x)-footprint.width/2+priorRow->left,priorRight=std::int64_t(previous->x)-footprint.width/2+priorRow->right;
   if(priorRight<left||priorLeft>right)paintRange(left,right);
   else{if(priorLeft>left)paintRange(left,int(priorLeft-1));if(priorRight<right)paintRange(int(priorRight+1),right);}
  }else paintRange(left,right);
 }
 if(spanReuse){scope->lastStamp=sample;scope->lastStamp->size=b.size;scope->lastStamp->opacity=b.opacity;}
}
void Document::updateDynamicStroke(Point point,BrushPathPoint sample,bool initial){
 if(auto edit=freeTileSourceStrokeDocument()){try{edit->updateDynamicStroke(freeTileSourceStrokePoint(point,true),sample,initial);publishFreeTileSourceStroke();}catch(...){cancelFreeTileSourceStroke();throw;}return;}
 if(!active_||!dynamicStroke_)return;change_={};sample.x=point.x;sample.y=point.y;
 // Short moves do not contain enough overlapping stamps to amortize pages.
 const bool longMove=!initial&&std::max(std::abs(std::int64_t(point.x)-dynamicLast_.x),std::abs(std::int64_t(point.y)-dynamicLast_.y))>=16;
 try{
 DynamicCoverageScope coverageScope(this,inkStampCoverage_,color_,longMove&&std::max(sample.size,dynamicLast_.size)>=16&&!sample.gradient&&!dynamicImage_&&!dynamicBase_.perfectPixels&&dynamicBase_.shape!=BrushShape::Line&&!strokeColorReplacement_&&!std::getenv("MOONSPRITE_DYNAMIC_CACHE_REFERENCE"));
 if(initial){dynamicLast_=sample;perfectPath_.clear();if(dynamicBase_.perfectPixels){perfectPath_.push_back(sample);perfectPendingStart_=pending_.size();capturingPerfectTail_=true;}dynamicStamp(sample);}
 else if(dynamicBase_.perfectPixels){rollbackPerfectTail();if(perfectPath_.empty())perfectPath_.push_back(dynamicLast_);if(point.x==dynamicLast_.x&&point.y==dynamicLast_.y){sample.opacity=std::max(sample.opacity,perfectPath_.back().opacity);perfectPath_.back()=sample;}else appendPerfectPixelSegment(perfectPath_,sample);const auto end=perfectPath_.size()>2?perfectPath_.size()-2:0;for(auto i=perfectStable_;i<end;++i)dynamicStamp(perfectPath_[i]);perfectStable_=end;perfectPendingStart_=pending_.size();capturingPerfectTail_=true;for(auto i=end;i<perfectPath_.size();++i)dynamicStamp(perfectPath_[i]);}
 else {const auto from=dynamicLast_;const bool bridge=dynamicBase_.shape==BrushShape::Line&&std::max(from.size,sample.size)>1&&(std::abs(std::fmod(from.angle,180))>=.0001||std::abs(std::fmod(sample.angle,180))>=.0001);const auto points=bridge?selectionContinuousLine({from.x,from.y},{point.x,point.y},true):selectionLine({from.x,from.y},{point.x,point.y});int since=0,previousSize=-1;for(std::size_t i=0;i<points.size();++i){const double t=points.size()<=1?1:double(i)/(points.size()-1);BrushPathPoint value{points[i].x,points[i].y,dynamics::rounded(from.size+(sample.size-from.size)*t),dynamics::rounded(from.opacity+(sample.opacity-from.opacity)*t),dynamics::interpolateAngle(from.angle,sample.angle,t),from.gradient&&sample.gradient?std::optional<double>{*from.gradient+(*sample.gradient-*from.gradient)*t}:sample.gradient};const int extent=dynamicImage_?imageBrushGeometry(*dynamicImage_,value.size,value.angle).extent():basicBrushExtent(BrushOptions{value.size,100,dynamicBase_.shape},value.angle);const int spacing=dynamicBase_.shape==BrushShape::Line?1:std::max(1,extent/16);if(i)++since;if(!i||i+1==points.size()||value.size!=previousSize||since>=spacing){dynamicStamp(value);since=0;previousSize=value.size;}}}
 dynamicLast_=sample;last_=point;publishChange();
 }catch(...){cancelStroke();throw;}
}
}
