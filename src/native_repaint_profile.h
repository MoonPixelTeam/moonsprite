#pragma once
#include "gfx/rect.h"
#include "gfx/region.h"
#include "ui/property.h"
#include <functional>
#include <utility>
#include <array>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
namespace ui {class Display;class Graphics;class Widget;}
namespace moon {
struct Skin;
struct ControlUnderlay final:ui::Property {
 static constexpr const char* key="moonsprite.control-underlay";
 std::function<bool(ui::Graphics&)> paint;
 explicit ControlUnderlay(decltype(paint) value):ui::Property(key),paint(std::move(value)){}
};
gfx::Region dialogFrameUnderlay(const Skin& skin,const gfx::Rect& frame,const gfx::Region& damage);
gfx::Region dialogFrameUnderlay(const Skin& skin,const gfx::Rect& frame,const gfx::Region& damage,const char* material);

// The frame material supplies its alpha coverage. Other windows retain the
// LAF transparent replay, including windows whose contents paint their shell.
struct WindowUnderlay final:ui::Property {
 static constexpr auto key="moonsprite.window-underlay";
 std::function<gfx::Region(const gfx::Rect&,const gfx::Region&)> damage;
 explicit WindowUnderlay(decltype(damage) map):ui::Property(key),damage(std::move(map)){}
};
// Geometry updates invalidate the complete frame after all bounds are settled.
// Skip intermediate bounds invalidations only for widgets inside that damage.
class ScopedGeometryDamage {
 const gfx::Rect& area_;
 const ScopedGeometryDamage* previous_;
 static const ScopedGeometryDamage*& current(){static thread_local const ScopedGeometryDamage* scope=nullptr;return scope;}
public:
 explicit ScopedGeometryDamage(const gfx::Rect& area):area_(area),previous_(current()){
   static const bool reference=std::getenv("MOONSPRITE_GEOMETRY_DAMAGE_REFERENCE")!=nullptr;
   if(!reference)current()=this;
 }
 ~ScopedGeometryDamage(){current()=previous_;}
 static bool covers(const gfx::Rect& rect){const auto* scope=current();return scope&&scope->area_.contains(rect);}
};
// Shared by native windows and editor-hosted modal/column surfaces. The
// caller supplies the visible regions in display coordinates before and after.
class SurfaceTranslation {
 ui::Display* display_;
 gfx::Region reusable_;
public:
 SurfaceTranslation(ui::Display* display,gfx::Region before,bool reuse=true);
 void exclude(const gfx::Region& region){reusable_-=region;}
 void excludeDirty(ui::Widget& widget);
 gfx::Region repaint(const gfx::Region& after,gfx::Point movement,bool* copied=nullptr);
};
struct NativeRepaintProfile {
 struct Entry {unsigned long long calls=0;double total=0,self=0,max=0;};
 std::array<Entry,5> entries{};std::filesystem::path path;
 NativeRepaintProfile(){if(const auto p=_wgetenv(L"MOONSPRITE_INTERACTION_PROFILE")){path=p;path+=L".replay.tsv";}}
 ~NativeRepaintProfile(){if(path.empty())return;std::ofstream out(path);out<<"phase\tcalls\ttotal_ms\tself_ms\tmax_ms\n";const char* names[]={"region","tree-paint","widget-paint","invalidate","graphics"};for(int i=0;i<5;++i){const auto& e=entries[i];out<<names[i]<<'\t'<<e.calls<<'\t'<<e.total<<'\t'<<e.self<<'\t'<<e.max<<'\n';}}
 static NativeRepaintProfile& get(){static NativeRepaintProfile p;return p;}
};
struct NativeRepaintScope {
 NativeRepaintProfile::Entry* entry=nullptr;NativeRepaintScope* parent=nullptr;std::chrono::steady_clock::time_point start;double children=0;
 static NativeRepaintScope*& current(){static thread_local NativeRepaintScope* p=nullptr;return p;}
 explicit NativeRepaintScope(int index){auto& p=NativeRepaintProfile::get();if(p.path.empty())return;entry=&p.entries[index];parent=current();current()=this;start=std::chrono::steady_clock::now();}
 ~NativeRepaintScope(){if(!entry)return;const double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();++entry->calls;entry->total+=ms;entry->self+=ms-children;entry->max=entry->max>ms?entry->max:ms;current()=parent;if(parent)parent->children+=ms;}
};
}
