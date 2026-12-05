#pragma once
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <functional>
namespace moon::ui_motion {
// Compatibility vocabulary for static UI. All transitions were retired by user request.
enum class Level { Off, Subtle, Normal, Full };
enum class Channel { Fast, Normal, Panel, HomeBanner };
enum class Ease { Linear, InOut, Out, Panel };
using Clock=std::chrono::steady_clock;
using Time=Clock::time_point;
inline constexpr Level level=Level::Off;
inline unsigned revision=0;
inline int duration(Channel channel,Level value=level){
 return 0;
}
inline std::function<void()> policyChanged;
inline void finishStyles(){++revision;if(policyChanged)policyChanged();}
inline void configure(Level){}
inline double easing(double progress,Ease){return std::clamp(progress,0.,1.);}
class Value {
 double to_=0;
public:
 explicit Value(double value=0):to_(value){}
 double target()const{return to_;}
 double progress(Time)const{return 1;}
 double sample(Time=Clock::now())const{return to_;}
 bool running(Time=Clock::now())const{return false;}
 void reset(double value){to_=value;}
 void retarget(double value,double milliseconds,Ease ease,Time now=Clock::now()){
  reset(value);
 }
};
}
