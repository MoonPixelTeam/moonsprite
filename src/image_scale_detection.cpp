#include "image_scale_detection.h"
#include "image_resize.h"
#include <array>
#include <numeric>
namespace moon {namespace {
constexpr int maxScale=512;
struct Detection {
 bool sawBoundary=false;double totalBoundaries=0,runEvidenceWeight=0;int scannedRows=0;
 std::vector<std::uint32_t> horizontal,vertical,values,lengths,longest,previous,row;
 std::array<double,maxScale+1> votes{};
 Detection(int w,int h):horizontal(w),vertical(h),values(w),lengths(w),longest(w),row(w){}
 void evidence(int length,int direction){if(length<1)return;const double weight=std::min(length,32)*direction;runEvidenceWeight+=weight;if(length<=maxScale&&length>1)votes[length]+=weight;for(int divisor=2;divisor*divisor<=length;++divisor)if(length%divisor==0){if(divisor<=maxScale)votes[divisor]+=weight;const int paired=length/divisor;if(paired!=divisor&&paired<=maxScale)votes[paired]+=weight;}}
 void scan(const std::vector<timeline::Pixel>& pixels,int width,int rows,int startY){
  for(int localY=0;localY<rows;++localY){checkImageResizeCancellation();const int globalY=startY+localY;std::uint32_t left=0;int run=0,horizontalLongest=0;
   for(int x=0;x<width;++x){const auto raw=pixels[std::size_t(localY)*width+x],value=(raw>>24)?raw:0;row[x]=value;
    if(x>0&&value!=left){evidence(run,1);horizontalLongest=std::max(horizontalLongest,run);run=0;sawBoundary=true;++totalBoundaries;++horizontal[x];}
    if(!previous.empty()&&value!=previous[x]){sawBoundary=true;++totalBoundaries;++vertical[globalY];}
    if(scannedRows==0){values[x]=value;lengths[x]=1;}else if(value==values[x])++lengths[x];else{evidence(lengths[x],1);longest[x]=std::max(longest[x],lengths[x]);values[x]=value;lengths[x]=1;}
    ++run;left=value;
   }
   evidence(run,1);horizontalLongest=std::max(horizontalLongest,run);evidence(horizontalLongest,-1);if(previous.empty())previous.resize(width);previous.swap(row);++scannedRows;
  }
 }
 int result(int width,int height){
  if(!sawBoundary||totalBoundaries==0)return 0;
  for(std::size_t x=0;x<lengths.size();++x){evidence(lengths[x],1);evidence(std::max(longest[x],lengths[x]),-1);}
  int best=0;double bestScore=0;const int maximum=std::min(maxScale,std::max(width,height)-1);
  for(int factor=2;factor<=maximum;++factor){checkImageResizeCancellation();std::vector<double> hr(factor),vr(factor);
   for(int x=1;x<width;++x)if(horizontal[x])hr[x%factor]+=horizontal[x];for(int y=1;y<height;++y)if(vertical[y])vr[y%factor]+=vertical[y];int hp=0,vp=0;
   for(int residue=1;residue<factor;++residue){if(hr[residue]>hr[hp])hp=residue;if(vr[residue]>vr[vp])vp=residue;}
   int hc=0,vc=0;for(int x=1;x<width;++x)if(horizontal[x]&&x%factor==hp)++hc;for(int y=1;y<height;++y)if(vertical[y]&&y%factor==vp)++vc;if(std::max(hc,vc)<2)continue;
   const double support=(hr[hp]+vr[vp])/totalBoundaries,random=1./factor,score=(support-random)/(1-random);if(support<.8||score<.7)continue;
   if(score>bestScore+1e-6||(std::abs(score-bestScore)<=1e-6&&factor>(best?best:1))){best=factor;bestScore=score;}
  }
  int runFactor=0;if(runEvidenceWeight>=24)for(int factor=2;factor<=maxScale;++factor)if(votes[factor]/runEvidenceWeight>=.68)runFactor=factor;
  if(runFactor&&(!best||runFactor%best==0))return runFactor;if(best)return best;if(runFactor)return runFactor;
  int exact=std::gcd(width,height);for(int x=1;x<width&&exact>1;++x)if(horizontal[x])exact=std::gcd(exact,x);for(int y=1;y<height&&exact>1;++y)if(vertical[y])exact=std::gcd(exact,y);return exact>1?exact:0;
 }
};

timeline::Pixel premultiplied(timeline::Pixel pixel){
 const unsigned alpha=pixel>>24;
 if(alpha==255)return pixel;
 const auto channel=[&](int shift){return (((pixel>>shift)&255)*alpha+127)/255;};
 return (alpha<<24)|(channel(16)<<16)|(channel(8)<<8)|channel(0);
}

struct Gradient {
 std::array<int,4> delta{};
 int level=0,lengthSquared=0;
 bool agrees(const Gradient& other)const{
  int dot=0;
  for(int n=0;n<4;++n)dot+=delta[n]*other.delta[n];
  return dot>0&&2.*dot*dot>double(lengthSquared)*other.lengthSquared;
 }
};

Gradient gradient(timeline::Pixel a,timeline::Pixel b){
 Gradient result;
 if(a==b)return result;
 int largest=0;
 for(int n=0;n<4;++n){
  const int shift=n*8;
  const int step=int((b>>shift)&255)-int((a>>shift)&255);
  result.delta[n]=step;
  result.lengthSquared+=step*step;
  largest=std::max(largest,std::abs(step));
 }
 // Quantization keeps interpolation plateaus together despite byte rounding.
 result.level=(largest+2)/4;
 return result;
}

// Blur spreads one color transition over multiple pixels. Consecutive steps
// must point in the same color direction, including at a gradient shoulder.
struct GradientPeak {
 Gradient peak;
 int start=0,left=0;
 bool rising=false;
 void sample(const Gradient& next,int at,std::vector<double>& projection,double& sharp){
  if(!next.level&&!peak.level)return;
  const bool sameDirection=peak.agrees(next);
  if(next.level==peak.level&&sameDirection)return;
  const bool falling=!sameDirection||next.level<peak.level;
  const bool spread=at-start>1||left*4>=peak.level||
                    (sameDirection&&next.level*4>=peak.level);
  if(peak.level>=2&&rising&&falling){
   const double weight=double(peak.level)*peak.level;
   if(spread)projection[start+(at-start)/2]+=weight;
   else sharp+=weight;
  }
  rising=!sameDirection||next.level>peak.level;
  left=sameDirection?peak.level:0;
  peak=next;
  start=at;
 }
};

class BlurredDetection {
 std::vector<double> horizontal_,vertical_;
 std::vector<timeline::Pixel> previous_;
 std::vector<GradientPeak> columns_;
 double sharp_=0;

 struct Fit {double weight=0;int lines=0;};
 static Fit fitAxis(const std::vector<double>& projection,double lineThreshold,int factor){
  std::array<double,maxScale> phases{};
  std::array<int,maxScale> lines{};
  for(std::size_t i=1;i<projection.size();++i)if(projection[i]>0){
   phases[i%factor]+=projection[i];
   if(projection[i]>=lineThreshold)++lines[i%factor];
  }
  Fit best;
  for(int i=0;i<factor;++i){
   double weight=phases[i];
   if(factor>=4)weight+=.35*(phases[(i+factor-1)%factor]+phases[(i+1)%factor]);
   if(weight>best.weight)best={weight,lines[i]};
  }
  return best;
 }
public:
 BlurredDetection(int width,int height):horizontal_(width),vertical_(height),previous_(width),columns_(width){}
 void scan(const std::vector<timeline::Pixel>& pixels,int width,int rows,int startY){
  for(int y=0;y<rows;++y){
   checkImageResizeCancellation();
   const int globalY=startY+y;
   GradientPeak horizontal;
   timeline::Pixel left=0;
   for(int x=0;x<width;++x){
    const auto pixel=premultiplied(pixels[std::size_t(y)*width+x]);
    if(x)horizontal.sample(gradient(left,pixel),x,horizontal_,sharp_);
    if(globalY)columns_[x].sample(gradient(previous_[x],pixel),globalY,vertical_,sharp_);
    previous_[x]=left=pixel;
   }
  }
 }
 int result(const std::function<bool()>& cancelled={}){
  const double horizontal=std::accumulate(horizontal_.begin(),horizontal_.end(),0.);
  const double vertical=std::accumulate(vertical_.begin(),vertical_.end(),0.);
  const double total=horizontal+vertical;
  // Hard edges that dominate the image belong to the exact detector.
  if(total==0||total<sharp_)return 0;
  const double horizontalLine=*std::max_element(horizontal_.begin(),horizontal_.end())*.04;
  const double verticalLine=*std::max_element(vertical_.begin(),vertical_.end())*.04;
  int best=0;
  double bestScore=0;
  const int maximum=std::min(maxScale,int(std::max(horizontal_.size(),vertical_.size()))-1);
  for(int factor=2;factor<=maximum;++factor){
   checkImageResizeCancellation();
   if(cancelled&&cancelled())throw ImageResizeCancelled{};
   const auto h=fitAxis(horizontal_,horizontalLine,factor),v=fitAxis(vertical_,verticalLine,factor);
   if(std::max(h.lines,v.lines)<3&&!(h.lines>=2&&v.lines>=2))continue;
   if((horizontal>total*.15&&h.weight<horizontal*.58)||(vertical>total*.15&&v.weight<vertical*.58))continue;
   const double support=(h.weight+v.weight)/total;
   // Discount the support expected by chance, including the neighbor bins.
   const double chance=(factor>=4?1.7:1.)/factor;
   const double score=(support-chance)/(1-chance);
   if(support<.68||score<.60)continue;
   if(score>bestScore+1e-6||(std::abs(score-bestScore)<=1e-6&&factor>best)){
    best=factor;
    bestScore=score;
   }
  }
  return best;
 }
};
}
int detectRepeatedPixelScale(const std::vector<timeline::Pixel>& pixels,int width,int height){
 if(width<1||height<1||pixels.size()<std::uint64_t(width)*height)return 0;
 {
  Detection exact(width,height);
  exact.scan(pixels,width,height,0);
  if(const int scale=exact.result(width,height))return scale;
  if(!exact.sawBoundary)return 0;
 }
 BlurredDetection blurred(width,height);
 blurred.scan(pixels,width,height,0);
 return blurred.result();
}
int detectDocumentPixelScale(const timeline::Timeline& timeline,const std::string& frame,int width,int height,const std::function<bool()>& cancelled,const RasterColorContext& colors){
 if(width<1||height<1)return 0;
 const auto scan=[&](auto& detection){
  for(int y=0;y<height;y+=64){
   if(cancelled&&cancelled())throw ImageResizeCancelled{};
   const int rows=std::min(64,height-y);
   auto pixels=compositeNormalRegion(timeline,frame,{0,y,width,rows},{},nullptr,0,0,0,false,{},{},nullptr,nullptr,&colors);
   detection.scan(pixels,width,rows,y);
  }
  if(cancelled&&cancelled())throw ImageResizeCancelled{};
 };
 {
  Detection exact(width,height);
  scan(exact);
  if(const int scale=exact.result(width,height))return scale;
  if(!exact.sawBoundary)return 0;
 }
 BlurredDetection blurred(width,height);
 scan(blurred);
 return blurred.result(cancelled);
}
}
