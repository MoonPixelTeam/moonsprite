#pragma once
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <windows.h>
#include <commctrl.h>
namespace os {class Window;}
namespace moon {
// app-window.ts uses outer position and inner size, all in physical pixels.
struct NativeWindowLayout {
 double x=0,y=0,width=0,height=0;bool maximized=false;
 bool valid()const;
 std::string json()const;
 static std::optional<NativeWindowLayout> parse(const std::string&);
};
class NativeWindowState {
 os::Window& window_;HWND hwnd_;std::filesystem::path path_;
 std::optional<NativeWindowLayout> stored_;bool applying_=false;std::optional<bool> pendingMaximized_;
 static LRESULT CALLBACK geometry(HWND,UINT,WPARAM,LPARAM,UINT_PTR,DWORD_PTR);
 void save(const NativeWindowLayout&);
public:
 std::function<void()> changed;
 NativeWindowState(os::Window&,std::filesystem::path root);
 ~NativeWindowState();
 NativeWindowState(const NativeWindowState&)=delete;
 NativeWindowState& operator=(const NativeWindowState&)=delete;
 static NativeWindowState* current();
 std::optional<NativeWindowLayout> stored()const{return stored_;}
 void persist(bool notify=true)noexcept;
 void apply(const NativeWindowLayout&,bool startup=false);
 void prepareShow();
 void observe();
};
}
