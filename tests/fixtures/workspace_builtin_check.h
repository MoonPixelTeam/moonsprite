#pragma once
#include "native_workspace_state.h"
#include "workspace_preset_library.h"
#include "native_workspace_import.h"
#include "legacy_data_handoff.h"
#include "system_winrt_apartment.h"
#include <fstream>
namespace moon::editor {
inline void checkWorkspaceBuiltins(const std::filesystem::path& owned){
 auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
 if(std::filesystem::exists(owned))throw std::runtime_error("Workspace check requires a new owned directory");
 std::filesystem::create_directories(owned);std::ofstream(owned/"test-owned.marker")<<"Builtin workspace native model/storage only";
 const auto professional=NativeWorkspaceState::baseline({0,0,1280,960});
 check(professional.timelineHidden==false&&professional.railSide==1,"Professional timeline/rail defaults");
 check(professional.model.leftWidth==280&&professional.model.rightWidth==300&&professional.model.bottomHeight==220,"Professional legacy dock dimensions");
 for(int id:{0,9,1})check(professional.model.groups[professional.model.groupOf(id)].dock==panels::Dock::Left&&professional.visible[id],"Professional left dock panels");
 for(int id:{8,3})check(professional.model.groups[professional.model.groupOf(id)].dock==panels::Dock::Right&&professional.visible[id],"Professional right dock panels");
 check(professional.model.groups[professional.model.groupOf(2)].dock==panels::Dock::Bottom&&professional.visible[2],"Professional bottom layers");
 check(professional.model.groups[professional.model.groupOf(0)].weight==280&&professional.model.groups[professional.model.groupOf(9)].weight==280&&professional.model.groups[professional.model.groupOf(1)].weight==330,"Professional legacy left weights");
 check(professional.model.groups[professional.model.groupOf(8)].weight==220&&professional.model.groups[professional.model.groupOf(3)].weight==300,"Professional legacy right weights");
 check(NativeWorkspaceState::decode(professional.encode()).encode()==professional.encode(),"Professional model roundtrip");
 WorkspacePresetLibrary library(owned,professional.encode());const auto rows=library.list();
 check(rows.size()==1&&rows[0].id=="builtin-default"&&rows[0].builtIn,"One builtin workspace remains");
 check(rows[0].name==u8"默认工作区","Default workspace name");
 check(professional.model.bottomShare==.275,"Professional original bottom ratio");
 auto measured=professional;measured.initializeSquares({0,0,1280,960},{9,1,3},60);auto beforeResize=measured.model.layout({0,0,1280,960},measured.visible);
 check(std::abs(beforeResize.panel[9].h-beforeResize.panel[9].w)<=2&&std::abs(beforeResize.panel[3].h-beforeResize.panel[3].w)<=2,"Initial reference/preview square geometry");
 check(std::abs(beforeResize.panel[1].h-beforeResize.panel[1].w-60)<=2,"Color initial square retains measured extra controls");
 auto larger=measured.model.layout({0,0,1600,1200},measured.visible);check(larger.panel[0].w==beforeResize.panel[0].w&&larger.panel[8].w==beforeResize.panel[8].w,"Legacy resizing keeps preferred side widths");
 check(larger.panel[2].h>beforeResize.panel[2].h&&larger.panel[9].h!=larger.panel[9].w,"Bottom ratio responds; initial square becomes freely proportional");
 check(NativeWorkspaceState::decode(measured.encode()).model.groups[measured.model.groupOf(9)].weight==measured.model.groups[measured.model.groupOf(9)].weight,"Measured square weights persist without locks");
 auto editedProfessional=professional;editedProfessional.railSide=0;editedProfessional.visible[9]=false;
 library.save("builtin-default","custom name",editedProfessional.encode());
 check(library.read("builtin-default").layout==editedProfessional.encode()&&library.read("builtin-default").initial==professional.encode(),"Professional user current layout preserved, reset baseline updated");
 WorkspacePresetLibrary reopened(owned,professional.encode());
 std::ofstream(owned/"active.txt")<<"builtin-normal\n";
 check(reopened.remembered()=="builtin-default","Retired saved active ID migrates to default");
 check(reopened.list().size()==1,"Retired builtin is not listed");
 {
  platform::RuntimeApartment apartment("Workspace JSON check");
  const auto old=owned/"old-json",destination=owned/"json-native";std::filesystem::create_directories(old);
  const std::string legacy=R"({"schemaVersion":1,"id":"custom","name":"Old JSON","updatedAt":"1","layout":{"panelDocks":{"palette":"right","color":"left","layers":"bottom","reference":"floating"},"panelVisibility":{"reference":true,"palette":true},"leftDockWidth":260,"inspectorWidth":310,"bottomDockHeight":230,"bottomDockHeightRatio":0.3,"toolRailSide":"bottom","timelineHidden":true,"inspectorLayout":"{\"order\":[\"reference\",\"color\",\"palette\"],\"verticalWeights\":{\"color\":120,\"reference\":300},\"squarePanels\":[\"color\"],\"bottomWeights\":{\"layers\":600}}","floatingPanels":{"reference":{"x":30,"y":40,"width":200,"height":220,"viewportWidth":1000,"viewportHeight":700}},"mainWindow":{"x":10,"y":20,"width":1200,"height":900,"maximized":false}},"initialLayout":{"leftDockWidth":220,"timelineHidden":false,"toolRailSide":"right"}})";
  std::ofstream(old/"custom.workspace.json",std::ios::binary)<<legacy;
  migration::Options options;options.destination=destination;options.workspaceSources={old};options.convertWorkspace=convertLegacyWorkspace;
  auto imported=migration::importLegacyData(options);check(imported.errors.empty()&&imported.workspaces==1,"Legacy workspace JSON import");
  WorkspacePresetLibrary converted(destination/"workspaces",professional.encode());const auto listed=converted.list();auto item=std::find_if(listed.begin(),listed.end(),[](const auto& row){return !row.builtIn;});check(item!=listed.end(),"Converted workspace not listed");
  const auto current=NativeWorkspaceState::decode(item->layout),initial=NativeWorkspaceState::decode(item->initial);
  check(current.timelineHidden==true&&current.railSide==3&&initial.timelineHidden==false&&initial.railSide==1,"Current/initial JSON state distinction");
  check(current.model.leftWidth==260&&current.model.rightWidth==310&&current.model.bottomShare==.3&&initial.model.leftWidth==220,"Legacy JSON dimensions/ratio");
  check(current.model.groups[current.model.groupOf(0)].dock==panels::Dock::Right&&current.visible[9]&&current.model.groups.front().active==9,"Legacy JSON docks/order/visibility");
  check(current.model.groups[current.model.groupOf(9)].floating==panels::Rect{30,40,200,220}&&current.mainWindow&&current.mainWindow->width==1200,"Legacy JSON floating/main window");
  check(current.initialSquarePanels==std::vector<int>{1},"Unmeasured imported square geometry retained for actual native field initialization");
  const auto importedPath=destination/"workspaces"/(item->id+".workspace.native");std::filesystem::remove(importedPath);imported=migration::importLegacyData(options);check(!imported.workspaces&&imported.errors.empty()&&!std::filesystem::exists(importedPath),"Imported workspace deletion resurrected");
  std::ofstream(old/"custom.workspace.json",std::ios::binary)<<legacy<<" ";options.checkpoint=[](const char* point){if(std::string(point)=="workspace-published")throw std::runtime_error("Owned workspace interruption");};imported=migration::importLegacyData(options);check(!imported.workspaces&&imported.errors.size()==1,"Workspace publication interruption");options.checkpoint={};imported=migration::importLegacyData(options);check(imported.workspaces==1&&imported.errors.empty(),"Workspace intent resume");
  std::ofstream(old/"anchored.workspace.json",std::ios::binary)<<R"({"schemaVersion":1,"id":"anchored","name":"Anchored","updatedAt":"1","layout":{"colorSquareDock":"left","colorSquareAnchor":"end","inspectorLayout":"{\"verticalWeights\":{\"color\":180}}"}})";
  const auto beforeAnchored=converted.list().size();imported=migration::importLegacyData(options);check(imported.workspaces==1&&imported.errors.empty()&&converted.list().size()==beforeAnchored+1,"Anchored old layout failed import");auto anchored=converted.list();auto lock=std::find_if(anchored.begin(),anchored.end(),[](const auto& item){return item.name=="Anchored";});check(lock!=anchored.end(),"Anchored imported item missing");auto locked=NativeWorkspaceState::decode(lock->layout);check(locked.model.groups[locked.model.groupOf(1)].lockedExtent==180,"Anchored old measured lock not retained");
  std::ifstream original(old/"custom.workspace.json",std::ios::binary);check(std::string(std::istreambuf_iterator<char>(original),{})==legacy+" ","Legacy workspace source modified");
 }
 std::ofstream(owned/"result.json")<<"{\"builtins\":1,\"normalRetired\":true,\"nativeWindowsCreated\":0}\n";
}
}
