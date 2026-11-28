#include "native_workspace_import.h"
#include "native_workspace_state.h"
#include "workspace_preset_library.h"
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <set>
namespace moon::editor {namespace {
using namespace winrt::Windows::Data::Json;
struct Panel {const wchar_t* name;int id;panels::Dock dock;bool shown;};
const Panel panelsList[]={{L"palette",0,panels::Dock::Left,true},{L"reference",9,panels::Dock::Right,false},{L"color",1,panels::Dock::Left,true},{L"layers",2,panels::Dock::Bottom,true},{L"freeTileInstances",13,panels::Dock::Bottom,false},{L"history",8,panels::Dock::Right,true},{L"preview",3,panels::Dock::Right,true},{L"tileset",11,panels::Dock::Right,false},{L"brushes",12,panels::Dock::Right,false},{L"tabletAssist",10,panels::Dock::Floating,false}};
JsonObject object(const JsonObject& parent,const wchar_t* key){if(!parent.HasKey(key)||parent.GetNamedValue(key).ValueType()==JsonValueType::Null)return {};return parent.GetNamedObject(key);}
double number(const JsonObject& o,const wchar_t* key,double fallback){if(!o.HasKey(key)||o.GetNamedValue(key).ValueType()!=JsonValueType::Number)return fallback;const auto n=o.GetNamedNumber(key);return std::isfinite(n)?n:fallback;}
bool flag(const JsonObject& o,const wchar_t* key,bool fallback){return o.HasKey(key)&&o.GetNamedValue(key).ValueType()==JsonValueType::Boolean?o.GetNamedBoolean(key):fallback;}
int bounded(double n,int low,int high){return int(std::floor(std::clamp(n,double(low),double(high))+.5));}
NativeWorkspaceState layout(const JsonObject& root){
 if(winrt::to_string(root.Stringify()).size()>256*1024)throw std::runtime_error("Legacy workspace layout exceeds256KiB");
 auto state=NativeWorkspaceState::baseline({0,0,1440,800});state.model.groups.clear();state.visible.fill(false);state.railSide=1;
 if(root.HasKey(L"mainWindow")&&root.GetNamedValue(L"mainWindow").ValueType()!=JsonValueType::Null){state.mainWindow=NativeWindowLayout::parse(winrt::to_string(root.GetNamedObject(L"mainWindow").Stringify()));if(!state.mainWindow)throw std::runtime_error("Invalid legacy workspace window");state.viewport.w=int(state.mainWindow->width);state.viewport.h=int(state.mainWindow->height);}
 state.timelineHidden=flag(root,L"timelineHidden",false);const auto side=root.GetNamedString(L"toolRailSide",L"right");state.railSide=side==L"left"?0:side==L"top"?2:side==L"bottom"?3:1;
 const auto ratio=[&](const wchar_t* key,double size,int parent){return std::clamp(number(root,key,size/std::max(1,parent)),0.,1.);};
 state.model.leftWidth=bounded(number(root,L"leftDockWidth",ratio(L"leftDockWidthRatio",280,state.viewport.w)*state.viewport.w),96,4096);
 state.model.rightWidth=bounded(number(root,L"inspectorWidth",ratio(L"inspectorWidthRatio",300,state.viewport.w)*state.viewport.w),96,4096);
 state.model.bottomHeight=bounded(number(root,L"bottomDockHeight",220),65,4096);state.model.bottomShare=ratio(L"bottomDockHeightRatio",state.model.bottomHeight,state.viewport.h);
 const auto docks=object(root,L"panelDocks"),visibility=object(root,L"panelVisibility"),floating=object(root,L"floatingPanels");JsonObject inspector;
 if(root.HasKey(L"inspectorLayout")&&root.GetNamedValue(L"inspectorLayout").ValueType()!=JsonValueType::Null)inspector=JsonObject::Parse(root.GetNamedString(L"inspectorLayout"));
 const auto vertical=object(inspector,L"verticalWeights"),bottom=object(inspector,L"bottomWeights");std::vector<std::wstring> order;std::set<std::wstring> seen;
 if(inspector.HasKey(L"order"))for(const auto& entry:inspector.GetNamedArray(L"order")){const auto name=std::wstring(entry.GetString());if(seen.insert(name).second)order.push_back(name);}
 for(const auto& entry:panelsList)if(seen.insert(entry.name).second)order.push_back(entry.name);
 for(const auto& name:order){const auto found=std::find_if(std::begin(panelsList),std::end(panelsList),[&](const auto& item){return name==item.name;});if(found==std::end(panelsList))continue;const auto& panel=*found;
  panels::Group group;group.tabs={panel.id};group.active=panel.id;group.dock=panel.dock;if(panel.id==1)group.tabs={1,4,5,6,7};
  const auto dock=docks.GetNamedString(panel.name,L"");if(dock==L"left")group.dock=panels::Dock::Left;else if(dock==L"right")group.dock=panels::Dock::Right;else if(dock==L"bottom")group.dock=panels::Dock::Bottom;else if(dock==L"floating")group.dock=panels::Dock::Floating;
  const bool shown=flag(visibility,panel.name,panel.id==3?flag(root,L"previewOpen",true):panel.shown);for(int tab:group.tabs)state.visible[tab]=shown;
  group.weight=std::clamp(number(vertical,panel.name,1),1.,8192.);group.width=bounded(number(bottom,panel.name,280),50,4096);
  const auto position=object(floating,panel.name);group.floating={bounded(number(position,L"x",200),-16384,16384),bounded(number(position,L"y",90),-16384,16384),bounded(number(position,L"width",280),1,4096),bounded(number(position,L"height",280),1,4096)};
  group.floatingArea={0,0,bounded(number(position,L"viewportWidth",state.viewport.w),1,8192),bounded(number(position,L"viewportHeight",state.viewport.h),1,8192)};
  if(panel.id==3)state.preview=group.floating;state.model.groups.push_back(std::move(group));
 }
 // Legacy anchor records the boundary of a resize command; panel order is
 // unchanged. Only the matching dock locks its saved measured extent.
 const auto squareDock=(root.HasKey(L"colorSquareDock")&&root.GetNamedValue(L"colorSquareDock").ValueType()==JsonValueType::String?root.GetNamedString(L"colorSquareDock"):winrt::hstring{});const auto color=state.model.groupOf(1);auto& colorGroup=state.model.groups[color];
 const bool matching=(squareDock==L"left"&&colorGroup.dock==panels::Dock::Left)||(squareDock==L"right"&&colorGroup.dock==panels::Dock::Right)||(squareDock==L"bottom"&&colorGroup.dock==panels::Dock::Bottom);
 if(matching)colorGroup.lockedExtent=colorGroup.dock==panels::Dock::Bottom?colorGroup.width:bounded(colorGroup.weight,1,8192);
 if(inspector.HasKey(L"squarePanels"))for(const auto& name:inspector.GetNamedArray(L"squarePanels")){const auto panel=std::find_if(std::begin(panelsList),std::end(panelsList),[&](const auto& p){return name.GetString()==p.name;});if(panel!=std::end(panelsList))state.initialSquarePanels.push_back(panel->id);}
 return NativeWorkspaceState::decode(state.encode());
}
}
std::string convertLegacyWorkspace(const std::string& text,const std::string& id){
 const auto root=JsonObject::Parse(winrt::to_hstring(text));if(root.GetNamedNumber(L"schemaVersion")!=1)throw std::runtime_error("Unsupported legacy workspace schema");
 const auto name=WorkspacePresetLibrary::cleanName(winrt::to_string(root.GetNamedString(L"name")));const auto legacyId=winrt::to_string(root.GetNamedString(L"id"));if(legacyId.empty()||legacyId.size()>96||legacyId.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_")!=std::string::npos)throw std::runtime_error("Invalid legacy workspace ID");
 const auto current=layout(root.GetNamedObject(L"layout"));const auto initial=root.HasKey(L"initialLayout")&&root.GetNamedValue(L"initialLayout").ValueType()!=JsonValueType::Null?layout(root.GetNamedObject(L"initialLayout")):current;
 std::ostringstream out;out<<"moonsprite-workspace-preset-v1\n"<<std::quoted(name)<<'\n'<<std::quoted(current.encode())<<'\n'<<std::quoted(initial.encode())<<'\n';return out.str();
}
}
