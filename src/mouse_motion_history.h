#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <vector>
#ifdef _WIN32
#include <windows.h>
#include <windowsx.h>
#endif
namespace moon::mouse_history {
struct Point {int x=0,y=0;std::uint32_t time=0;};
// Windows returns newest first. Keep only genuine points between the previous
// delivered message and this one, then restore chronological order.
inline std::vector<Point> between(const Point* values,int count,Point previous,Point current){
 std::vector<Point> result;
 if(std::int32_t(current.time-previous.time)<0)return result;
 for(int i=count-1;i>=0;--i){const auto p=values[i];
  if(std::int32_t(p.time-previous.time)<=0||std::int32_t(current.time-p.time)<0)continue;
  if(p.time==current.time&&p.x==current.x&&p.y==current.y)continue;
  if(!result.empty()&&result.back().x==p.x&&result.back().y==p.y)continue;
  result.push_back(p);
 }
 return result;
}
inline std::atomic<void*> target{nullptr};
inline std::atomic<std::uint64_t> recovered{0};
#ifdef _WIN32
struct State {HWND window=nullptr;Point previous;bool valid=false;};
inline thread_local State state;
template<class Emit>
void observe(HWND window,UINT message,WPARAM buttons,LPARAM coordinates,int scale,bool mouse,Emit emit){
 if(message!=WM_MOUSEMOVE&&message!=WM_LBUTTONDOWN&&message!=WM_RBUTTONDOWN&&message!=WM_LBUTTONUP&&message!=WM_RBUTTONUP)return;
 POINT screen{GET_X_LPARAM(coordinates),GET_Y_LPARAM(coordinates)};
 if(!ClientToScreen(window,&screen))return;
 const Point current{screen.x,screen.y,std::uint32_t(GetMessageTime())};
 if(message==WM_LBUTTONDOWN||message==WM_RBUTTONDOWN){state={window,current,true};return;}
 const bool release=message==WM_LBUTTONUP||message==WM_RBUTTONUP;
 if(mouse&&state.valid&&state.window==window&&target.load(std::memory_order_relaxed)==window&&
    GetCapture()==window&&((buttons&(MK_LBUTTON|MK_RBUTTON))||release)&&!std::getenv("MOONSPRITE_MOUSE_HISTORY_REFERENCE")){
  // DISPLAY_POINTS uses 16-bit screen coordinates, including on negative-origin
  // monitors. Query the message timestamp rather than the newer live cursor.
  MOUSEMOVEPOINT query{current.x&0xffff,current.y&0xffff,current.time,0};
  std::array<MOUSEMOVEPOINT,64> history{};const int count=GetMouseMovePointsEx(sizeof(query),&query,history.data(),int(history.size()),GMMP_USE_DISPLAY_POINTS);
  std::array<Point,64> points{};
  for(int i=0;i<count;++i)points[i]={int(short(history[i].x&0xffff)),int(short(history[i].y&0xffff)),history[i].time};
  if(count>0)for(const auto p:between(points.data(),count,state.previous,current)){
   POINT client{p.x,p.y};if(!ScreenToClient(window,&client))continue;
   emit(client.x/std::max(1,scale),client.y/std::max(1,scale));++recovered;
  }
 }
 state={window,current,!release};
}
#endif
}
