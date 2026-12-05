#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <istream>
#include <ostream>
namespace moon::procedural {
// Direct native port: legacy core/brushes.ts proceduralBrushDefaults,
// normalizeProceduralBrushSettings, hashNoise and proceduralCoverage.
struct Settings {int seed=17,scale=1,detail=50,variation=50,angle=0;};
inline std::array<Settings,4> defaults(){return {{{17,1,50,50,0},{31,18,3,45,0},{71,12,38,70,0},{103,9,35,28,90}}};}
inline const char* id(int kind){static const char* ids[]{"procedural:noise","procedural:clouds","procedural:cells","procedural:fibers"};return kind>=0&&kind<4?ids[kind]:"";}
inline int kind(const std::string& id){for(int n=0;n<4;++n)if(id==procedural::id(n))return n;return -1;}
inline int minimum(int k,int field){if(field==1)return k==0?1:k==3?2:4;if(field==2)return k==0?5:k==1?1:0;return 0;}
inline int maximum(int k,int field){if(field==0)return 9999;if(field==1)return k==0?12:k==1?64:k==2?40:32;if(field==2)return k==0?95:k==1?5:100;return field==4?180:100;}
inline std::array<int*,5> fields(Settings& s){return {{&s.seed,&s.scale,&s.detail,&s.variation,&s.angle}};}
inline Settings normalize(int k,Settings value){if(k<0||k>3)k=0;auto f=fields(value);for(int i=0;i<5;++i)*f[i]=std::clamp(*f[i],minimum(k,i),maximum(k,i));return value;}
inline double noise(int x,int y,int seed){std::uint32_t v=std::uint32_t(x)*374761393u+std::uint32_t(y)*668265263u+std::uint32_t(seed)*1442695041u;v=(v^(v>>13))*1274126177u;return double(v^(v>>16))/4294967295.;}
inline double smooth(double v){return v*v*(3-2*v);}
inline double valueNoise(double x,double y,double scale,int seed){const int cx=int(std::floor(x/scale)),cy=int(std::floor(y/scale));const double tx=smooth(x/scale-cx),ty=smooth(y/scale-cy);const double top=noise(cx,cy,seed)*(1-tx)+noise(cx+1,cy,seed)*tx,bottom=noise(cx,cy+1,seed)*(1-tx)+noise(cx+1,cy+1,seed)*tx;return top*(1-ty)+bottom*ty;}
inline int byte(double v){return int(std::clamp(std::floor(v+.5),0.,255.));}
inline int coverage(int k,double x,double y,const Settings& s){
 if(k<0||k>3)return 255;
 if(k==0){const double raw=noise(int(std::floor(x/s.scale)),int(std::floor(y/s.scale)),s.seed);return byte(((raw-(1-s.detail/100.))*(.55+s.variation/100.*1.3)+.5)*255);}
 if(k==1){double v=0,w=0;for(int octave=0;octave<s.detail;++octave){const double weight=1/std::pow(2.,octave);v+=valueNoise(x,y,std::max(2.,s.scale/std::pow(2.,octave)),s.seed+octave*17)*weight;w+=weight;}return byte(((v/w-.5)*(.55+s.variation/100.*1.5)+.5)*255);}
 if(k==2){const int cx=int(std::floor(x/s.scale)),cy=int(std::floor(y/s.scale));double nearest=INFINITY,second=INFINITY;const double jitter=.05+s.variation/100.*.45;for(int oy=-1;oy<=1;++oy)for(int ox=-1;ox<=1;++ox){const int gx=cx+ox,gy=cy+oy;const double px=(gx+.5+(noise(gx,gy,s.seed)-.5)*jitter*2)*s.scale,py=(gy+.5+(noise(gx,gy,s.seed+19)-.5)*jitter*2)*s.scale,d=std::hypot(x-px,y-py);if(d<nearest){second=nearest;nearest=d;}else if(d<second)second=d;}return byte((1-(second-nearest)/(.35+s.detail/100.*s.scale*.35))*255);}
 const double radians=s.angle*3.141592653589793/180,along=x*std::cos(radians)+y*std::sin(radians),across=-x*std::sin(radians)+y*std::cos(radians);const double bend=(valueNoise(x,y,std::max(4,s.scale*2),s.seed)-.5)*s.scale*2*s.detail/100.,strand=(std::cos((across+bend)*3.141592653589793*2/s.scale)+1)*.5,amount=s.variation/100.*.45,grain=valueNoise(along,across,std::max(2.,s.scale/2.),s.seed+29);return byte((strand*(1-amount)+grain*amount)*255);
}
// Coordinate scale is fixed at 64 for procedural bucket fills, not brushSize.
inline int at(int k,double x,double y,double scale,const Settings& s){const double ratio=64/std::max(1.,scale);return coverage(k,x*ratio,y*ratio,s);}
}
