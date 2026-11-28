#include "native_window_state.h"
#include "system_atomic_file.h"
#include "system_winrt_apartment.h"
#include "os/window.h"
#include <winrt/Windows.Data.Json.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <limits>
#include <sstream>
namespace moon {
namespace {
NativeWindowState* active=nullptr;
constexpr UINT_PTR geometryId=0x4d535747;
void report(const std::exception& e){std::fprintf(stderr,"Window state unavailable; continuing: %s\n",e.what());}
BOOL CALLBACK visibleOnMonitor(HMONITOR monitor,HDC,LPRECT,LPARAM parameter){
 auto& data=*reinterpret_cast<std::pair<const NativeWindowLayout*,bool>*>(parameter);
 MONITORINFO info{sizeof(info)};if(!GetMonitorInfoW(monitor,&info))return TRUE;
 const auto& r=*data.first;const auto& a=info.rcWork;
 if(std::min(r.x+r.width,double(a.right))-std::max(r.x,double(a.left))>=80 &&
    std::min(r.y+r.height,double(a.bottom))-std::max(r.y,double(a.top))>=48)data.second=true;
 return TRUE;
}
}
bool NativeWindowLayout::valid()const{return std::isfinite(x)&&std::isfinite(y)&&std::isfinite(width)&&std::isfinite(height)&&width>=640&&height>=400&&width<=32768&&height<=32768;}
std::string NativeWindowLayout::json()const{std::ostringstream out;out<<std::setprecision(17)<<"{\"x\":"<<x<<",\"y\":"<<y<<",\"width\":"<<width<<",\"height\":"<<height<<",\"maximized\":"<<(maximized?"true":"false")<<"}";return out.str();}
std::optional<NativeWindowLayout> NativeWindowLayout::parse(const std::string& text){
 try{
  platform::RuntimeApartment apartment("Cannot read window state");
  using namespace winrt::Windows::Data::Json;const auto object=JsonObject::Parse(winrt::to_hstring(text));NativeWindowLayout value;
  auto number=[&](const wchar_t* key){const auto item=object.GetNamedValue(key);if(item.ValueType()!=JsonValueType::Number)throw std::runtime_error("Invalid window geometry");return item.GetNumber();};
  value.x=number(L"x");value.y=number(L"y");value.width=number(L"width");value.height=number(L"height");
  const auto maximized=object.GetNamedValue(L"maximized",JsonValue::CreateNullValue());value.maximized=maximized.ValueType()==JsonValueType::Boolean&&maximized.GetBoolean();
  if(value.valid())return value;
 }catch(...){}
 return {};
}
NativeWindowState* NativeWindowState::current(){return active;}
NativeWindowState::NativeWindowState(os::Window& window,std::filesystem::path root)
 :window_(window),hwnd_(static_cast<HWND>(window.nativeHandle())),path_(std::move(root)/"main-window-state-v2.json"){
 if(active)throw std::runtime_error("Only the main window owns persisted geometry");
 try{if(std::filesystem::exists(path_)&&std::filesystem::file_size(path_)<=4096){std::ifstream in(path_,std::ios::binary);stored_=NativeWindowLayout::parse({std::istreambuf_iterator<char>(in),std::istreambuf_iterator<char>()});}}catch(const std::exception& e){report(e);}
 active=this;
}
NativeWindowState::~NativeWindowState(){changed={};if(hwnd_){KillTimer(hwnd_,geometryId);RemoveWindowSubclass(hwnd_,geometry,geometryId);}if(active==this)active=nullptr;}
void NativeWindowState::save(const NativeWindowLayout& value){
 const auto text=value.json();std::filesystem::create_directories(path_.parent_path());io::AtomicWritePolicy policy;policy.domain="main-window-state";
 io::commitAtomicBytes(path_,{text.begin(),text.end()},policy);stored_=value;
}
void NativeWindowState::persist(bool notify)noexcept{
 try{
  if(!hwnd_)return;
  RECT frame{},client{};if(!GetWindowRect(hwnd_,&frame)||!GetClientRect(hwnd_,&client))return;
  NativeWindowLayout value{double(frame.left),double(frame.top),double(client.right),double(client.bottom),window_.isMaximized()};
  // Same loader boundary as legacy: minimized zero-sized client areas cannot
  // replace a usable normal window record in this Win32 backend.
  if(value.maximized){if(stored_){value=*stored_;value.maximized=true;save(value);}}
  else if(value.valid())save(value);
  if(notify&&changed)changed();
 }catch(const std::exception& e){report(e);}
}
void NativeWindowState::apply(const NativeWindowLayout& value,bool startup){
 if(!value.valid())throw std::runtime_error("Invalid saved main window geometry");
 if(!startup){try{save(value);}catch(const std::exception& e){report(e);}if(value.maximized&&window_.isMaximized())return;}
 applying_=true;struct Reset{bool& value;~Reset(){value=false;}}reset{applying_};
 if(window_.isMaximized()&&(startup||!value.maximized))window_.maximize();
 RECT frame{},client{};GetWindowRect(hwnd_,&frame);GetClientRect(hwnd_,&client);
 const int width=int(std::lround(value.width)),height=int(std::lround(value.height));
 // Preserve native nonclient borders while applying legacy inner dimensions.
 if(std::abs(client.right-value.width)>1||std::abs(client.bottom-value.height)>1){
  if(!SetWindowPos(hwnd_,nullptr,0,0,width+(frame.right-frame.left-client.right),height+(frame.bottom-frame.top-client.bottom),SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE))throw std::runtime_error("Cannot restore window size");
 }
 std::pair<const NativeWindowLayout*,bool> visible{&value,false};
 if(!EnumDisplayMonitors(nullptr,nullptr,visibleOnMonitor,reinterpret_cast<LPARAM>(&visible)))visible.second=true;
 GetWindowRect(hwnd_,&frame);
 int x=frame.left,y=frame.top;
 if(!visible.second){MONITORINFO monitor{sizeof(monitor)};if(GetMonitorInfoW(MonitorFromWindow(hwnd_,MONITOR_DEFAULTTONEAREST),&monitor)){x=monitor.rcWork.left+((monitor.rcWork.right-monitor.rcWork.left)-(frame.right-frame.left))/2;y=monitor.rcWork.top+((monitor.rcWork.bottom-monitor.rcWork.top)-(frame.bottom-frame.top))/2;}}
 else {x=int(std::clamp(std::round(value.x),double(std::numeric_limits<int>::min()),double(std::numeric_limits<int>::max())));y=int(std::clamp(std::round(value.y),double(std::numeric_limits<int>::min()),double(std::numeric_limits<int>::max())));}
 if(!visible.second||std::abs(frame.left-value.x)>1||std::abs(frame.top-value.y)>1)if(!SetWindowPos(hwnd_,nullptr,x,y,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE))throw std::runtime_error("Cannot restore window position");
 if(!window_.isVisible())pendingMaximized_=value.maximized;
 else if(value.maximized&&!window_.isMaximized())window_.maximize();
}
LRESULT CALLBACK NativeWindowState::geometry(HWND hwnd,UINT message,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR data){
 auto& self=*reinterpret_cast<NativeWindowState*>(data);
 if((message==WM_MOVE||message==WM_SIZE)&&!self.applying_)SetTimer(hwnd,geometryId,220,nullptr);
 if(message==WM_TIMER&&wp==geometryId){KillTimer(hwnd,geometryId);self.persist();return 0;}
 if(message==WM_CLOSE)self.persist();
 if(message==WM_NCDESTROY){KillTimer(hwnd,geometryId);RemoveWindowSubclass(hwnd,geometry,geometryId);self.hwnd_=nullptr;}
 return DefSubclassProc(hwnd,message,wp,lp);
}
void NativeWindowState::prepareShow(){if(pendingMaximized_.value_or(false))window_.maximize();pendingMaximized_.reset();}
void NativeWindowState::observe(){if(!SetWindowSubclass(hwnd_,geometry,geometryId,reinterpret_cast<DWORD_PTR>(this)))throw std::runtime_error("Cannot observe main window geometry");persist(false);}
}
