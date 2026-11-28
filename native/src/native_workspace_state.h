#pragma once
#include "panel_docking.h"
#include "native_window_state.h"
#include <optional>
#include <utility>
#include <sstream>
#include <iomanip>
#include <stdexcept>
namespace moon::editor {
struct NativeWorkspaceState {
 std::optional<NativeWindowLayout> mainWindow;
 std::vector<int> initialSquarePanels;

 std::optional<bool> timelineHidden;std::optional<int> railSide;panels::Model model;panels::Visibility visible{true,true,true,true,true,true,false,false,true,false,false,false,false};int dockWidth=0,timelineHeight=109;double paletteShare=0;panels::Rect viewport{0,0,1280,960},preview{280,90,180,150};
 std::string encode()const{std::ostringstream out;out.precision(17);out<<"moonsprite-native-workspace-layout-v5\n"<<int(timelineHidden.value_or(false))<<'\n'<<railSide.value_or(0)<<'\n'<<std::quoted(mainWindow?mainWindow->json():std::string{})<<'\n'<<dockWidth<<' '<<paletteShare<<' '<<timelineHeight<<'\n'<<viewport.w<<' '<<viewport.h<<'\n'<<preview.x<<' '<<preview.y<<' '<<preview.w<<' '<<preview.h<<'\n';for(bool value:visible)out<<int(value)<<' ';out<<'\n'<<initialSquarePanels.size();for(int id:initialSquarePanels)out<<' '<<id;out<<'\n';model.write(out);return out.str();}
 static NativeWorkspaceState decode(const std::string& text){NativeWorkspaceState value;std::istringstream in(text);std::string header;if(!std::getline(in,header)||(header!="moonsprite-native-workspace-layout-v1"&&header!="moonsprite-native-workspace-layout-v2"&&header!="moonsprite-native-workspace-layout-v3"&&header!="moonsprite-native-workspace-layout-v4"&&header!="moonsprite-native-workspace-layout-v5"))throw std::runtime_error("工作区布局版本不兼容。");if(header!="moonsprite-native-workspace-layout-v1"){int hidden;if(!(in>>hidden)||(hidden!=0&&hidden!=1))throw std::runtime_error("工作区时间轴状态无效。");value.timelineHidden=hidden!=0;}if(header=="moonsprite-native-workspace-layout-v3"||(header=="moonsprite-native-workspace-layout-v4"||header=="moonsprite-native-workspace-layout-v5")){int side;if(!(in>>side)||side<0||side>3)throw std::runtime_error("工作区工具栏位置无效。");value.railSide=side;}if((header=="moonsprite-native-workspace-layout-v4"||header=="moonsprite-native-workspace-layout-v5")){std::string json;if(!(in>>std::quoted(json)))throw std::runtime_error("工作区窗口状态无效。");if(!json.empty()){value.mainWindow=NativeWindowLayout::parse(json);if(!value.mainWindow)throw std::runtime_error("工作区窗口状态无效。");}}if(!(in>>value.dockWidth>>value.paletteShare>>value.timelineHeight>>value.viewport.w>>value.viewport.h>>value.preview.x>>value.preview.y>>value.preview.w>>value.preview.h)||value.dockWidth<0||value.dockWidth>8192||!std::isfinite(value.paletteShare)||value.paletteShare<0||value.paletteShare>1||value.timelineHeight<65||value.timelineHeight>8192||value.viewport.w<1||value.viewport.h<1||value.viewport.w>32768||value.viewport.h>32768||value.preview.w<1||value.preview.h<1||value.preview.w>8192||value.preview.h>8192||std::abs(double(value.preview.x))>32768||std::abs(double(value.preview.y))>32768)throw std::runtime_error("工作区布局无效或格式不兼容。");for(auto& item:value.visible){int flag;if(!(in>>flag)||(flag!=0&&flag!=1))throw std::runtime_error("工作区栏目状态无效。");item=flag!=0;}if(header=="moonsprite-native-workspace-layout-v5"){int n;if(!(in>>n)||n<0||n>panels::columnCount)throw std::runtime_error("Invalid initial square panel count");for(int i=0;i<n;++i){int id;if(!(in>>id)||id<0||id>=panels::columnCount)throw std::runtime_error("Invalid initial square panel");value.initialSquarePanels.push_back(id);}}if(!value.model.read(in)||!(in>>std::ws).eof())throw std::runtime_error("工作区停靠布局无效或格式不兼容。");return value;}
 // WorkspacePanels useLayoutEffect: resolve the preset's initial square
 // geometry once, then keep ordinary proportional weights (never square locks).
 void initializeSquares(panels::Rect area,const std::vector<int>& squareIds,int colorExtra){
  const auto geometry=model.layout(area,visible);std::vector<std::pair<int,int>> wanted;
  for(int id:squareIds){const int group=model.groupOf(id);if(group<0||!geometry.shown[id])continue;const auto r=geometry.panel[id];if(r.w<1||r.h<1)continue;wanted.push_back({group,r.w+(panels::isPicker(id)?colorExtra:0)});}
  for(auto dock:{panels::Dock::Left,panels::Dock::Right}){
   std::vector<int> groups;int available=0,squares=0,otherHeight=0;
   for(int i=0;i<int(model.groups.size());++i)if(model.groups[i].dock==dock){int active=-1;for(int id:model.groups[i].tabs)if(geometry.shown[id])active=id;if(active<0)continue;groups.push_back(i);available+=geometry.panel[active].h;const auto found=std::find_if(wanted.begin(),wanted.end(),[i](auto value){return value.first==i;});if(found!=wanted.end())squares+=found->second;else otherHeight+=geometry.panel[active].h;}
   for(int i:groups){const auto found=std::find_if(wanted.begin(),wanted.end(),[i](auto value){return value.first==i;});if(found!=wanted.end())model.groups[i].weight=std::clamp(found->second,1,8192);else{int active=-1;for(int id:model.groups[i].tabs)if(geometry.shown[id])active=id;model.groups[i].weight=std::max(1,int(std::round(double(geometry.panel[active].h)*std::max(1,available-squares)/std::max(1,otherHeight))));}}
  }
 }
 // platform_workspaces.rs::built_in_workspace: professional preset.
 // Native color models remain tabs in the one legacy color host.
 static NativeWorkspaceState baseline(panels::Rect area){
  NativeWorkspaceState value;value.timelineHidden=false;value.railSide=1;
  if(area.w>0&&area.h>0)value.viewport=area;
  value.visible.fill(false);for(int id:{0,1,2,3,4,5,6,7,8,9})value.visible[id]=true;
  value.model.custom=true;value.model.leftWidth=280;value.model.rightWidth=300;value.model.bottomHeight=220;value.model.bottomShare=220.0/800.0;
  value.model.groups.clear();
  auto group=[&](std::vector<int> tabs,int active,panels::Dock dock,double weight,int width){panels::Group g;g.tabs=std::move(tabs);g.active=active;g.dock=dock;g.weight=weight;g.width=width;value.model.groups.push_back(std::move(g));};
  group({0},0,panels::Dock::Left,280,280);group({9},9,panels::Dock::Left,280,280);group({1,4,5,6,7},1,panels::Dock::Left,330,280);
  group({2},2,panels::Dock::Bottom,560,720);group({13},13,panels::Dock::Bottom,180,300);
  group({8},8,panels::Dock::Right,220,320);group({3},3,panels::Dock::Right,300,280);group({11},11,panels::Dock::Right,280,360);group({12},12,panels::Dock::Right,240,320);
  group({10},10,panels::Dock::Floating,1,260);
  return value;
 }
 // legacy/src/shared/workspace-normal.json. Legacy color is one panel while
 // native color models are tabs in one host; other registered panels stay
 // hidden, independently dockable, and present in the native model.
 static NativeWorkspaceState normal(panels::Rect area){
  auto value=baseline(area);value.timelineHidden=true;value.railSide=1;value.visible.fill(false);
  for(int id:{0,1,2,3,4,5,6,7,8})value.visible[id]=true;
  value.model.groups.clear();value.model.leftWidth=240;value.model.rightWidth=280;value.model.bottomHeight=220;value.model.bottomShare=220.0/std::max(1,value.viewport.h);
  auto group=[&](std::vector<int> tabs,int active,panels::Dock dock,double weight,int width){panels::Group g;g.tabs=std::move(tabs);g.active=active;g.dock=dock;g.weight=weight;g.width=width;value.model.groups.push_back(std::move(g));};
  group({0},0,panels::Dock::Left,1,240);group({1,4,5,6,7},1,panels::Dock::Left,1,240);group({3},3,panels::Dock::Left,1,240);
  group({8},8,panels::Dock::Right,1,280);group({2},2,panels::Dock::Right,1,280);group({13},13,panels::Dock::Right,1,280);group({9},9,panels::Dock::Right,1,280);group({11},11,panels::Dock::Right,1,280);group({12},12,panels::Dock::Right,1,280);group({10},10,panels::Dock::Floating,1,260);
  return value;
 }
};
}
