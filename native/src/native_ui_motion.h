#pragma once
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <functional>
namespace moon::ui_motion {
// Actual styles.css :root[data-ui-motion] duration table. Time is independent
// of interface scale, document playback, input events and artwork revisions.
enum class Level { Off, Subtle, Normal, Full };
enum class Channel { Fast, Normal, Panel, HomeBanner };
enum class Ease { Linear, InOut, Out, Panel };
using Clock=std::chrono::steady_clock;
using Time=Clock::time_point;
inline Level level=Level::Subtle;
inline unsigned revision=0;
inline int duration(Channel channel,Level value=level){
 constexpr int values[4][4]={{0,0,0,0},{20,40,0,180},{40,80,80,260},{60,120,120,360}};
 return values[std::clamp(int(value),0,3)][int(channel)];
}
inline std::function<void()> policyChanged;
inline void finishStyles(){++revision;if(policyChanged)policyChanged();}
inline void configure(Level value){if(level!=value){level=value;finishStyles();}}
inline double easing(double progress,Ease ease){
 progress=std::clamp(progress,0.,1.);if(ease==Ease::Linear||progress==0||progress==1)return progress;
 // CSS ease-in-out(.42,0,.58,1), ease-out(0,0,.58,1), panel(.2,.8,.2,1).
 const double x1=ease==Ease::InOut?.42:ease==Ease::Out?0:.2;
 const double y1=ease==Ease::Panel?.8:0,x2=ease==Ease::Panel?.2:.58,y2=1;
 auto bezier=[](double t,double first,double second){const double u=1-t;return 3*u*u*t*first+3*u*t*t*second+t*t*t;};
 double lo=0,hi=1;for(int i=0;i<24;++i){const double middle=(lo+hi)*.5;if(bezier(middle,x1,x2)<progress)lo=middle;else hi=middle;}
 return bezier((lo+hi)*.5,y1,y2);
}
class Value {
 double from_=0,to_=0,reversingStart_=0,factor_=1;
 double milliseconds_=0;Time began_{};Ease ease_=Ease::Linear;
public:
 explicit Value(double value=0):from_(value),to_(value),reversingStart_(value){}
 double target()const{return to_;}
 double progress(Time now)const{return milliseconds_<=0?1:std::clamp(std::chrono::duration<double,std::milli>(now-began_).count()/milliseconds_,0.,1.);}
 double sample(Time now=Clock::now())const{return from_+(to_-from_)*easing(progress(now),ease_);}
 bool running(Time now=Clock::now())const{return from_!=to_&&progress(now)<1;}
 void reset(double value){from_=to_=reversingStart_=value;milliseconds_=0;factor_=1;}
 void retarget(double value,double milliseconds,Ease ease,Time now=Clock::now()){
  if(value==to_)return;
  const double current=sample(now);double factor=1;
  // CSS Transitions reversing-adjusted start/reversing shortening factor.
  if(running(now)&&value==reversingStart_)factor=std::clamp(std::abs(easing(progress(now),ease_)*factor_+(1-factor_)),0.,1.);
  reversingStart_=running(now)&&value==reversingStart_?to_:current;
  from_=current;to_=value;factor_=factor;milliseconds_=std::max(0.,milliseconds)*factor;began_=now;ease_=ease;
  if(!milliseconds_)reset(value);
 }
};
}
