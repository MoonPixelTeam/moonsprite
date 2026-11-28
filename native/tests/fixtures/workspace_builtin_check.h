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
 const auto professional=NativeWorkspaceState::baseline({0,0,1280,960});const auto normal=NativeWorkspaceState::normal({0,0,1280,960});
 check(professional.timelineHidden==false&&professional.railSide==1,"Professional timeline/rail defaults");
 check(professional.model.leftWidth==280&&professional.model.rightWidth==300&&professional.model.bottomHeight==220,"Professional legacy dock dimensions");
 for(int id:{0,9,1})check(professional.model.groups[professional.model.groupOf(id)].dock==panels::Dock::Left&&professional.visible[id],"Professional left dock panels");
 for(int id:{8,3})check(professional.model.groups[professional.model.groupOf(id)].dock==panels::Dock::Right&&professional.visible[id],"Professional right dock panels");
 check(professional.model.groups[professional.model.groupOf(2)].dock==panels::Dock::Bottom&&professional.visible[2],"Professional bottom layers");
 check(professional.model.groups[professional.model.groupOf(0)].weight==280&&professional.model.groups[professional.model.groupOf(9)].weight==280&&professional.model.groups[professional.model.groupOf(1)].weight==330,"Professional legacy left weights");
 check(professional.model.groups[professional.model.groupOf(8)].weight==220&&professional.model.groups[professional.model.groupOf(3)].weight==300,"Professional legacy right weights");
 check(NativeWorkspaceState::decode(professional.encode()).encode()==professional.encode(),"Professional model roundtrip");
 check(normal.timelineHidden==true&&normal.railSide==1&&normal.model.custom,"Normal timeline/rail defaults");
 check(normal.model.leftWidth==240&&normal.model.rightWidth==280&&normal.model.bottomHeight==220,"Actual legacy normal dock dimensions");
 for(int id:{0,1,3})check(normal.model.groups[normal.model.groupOf(id)].dock==panels::Dock::Left&&normal.visible[id],"Normal left dock visibility");
 for(int id:{8,2,13,9,11,12})check(normal.model.groups[normal.model.groupOf(id)].dock==panels::Dock::Right,"Normal right dock placement");
 for(int id:{0,1,2,3,8})check(normal.visible[id],"Normal required visible panels");
 for(int id:{9,10,11,12,13})check(!normal.visible[id],"Normal hidden panels");
 const auto& color=normal.model.groups[normal.model.groupOf(1)];check(color.tabs==std::vector<int>({1,4,5,6,7}),"Native color models share one host");
 auto priorVersion=normal.encode();priorVersion.replace(0,std::string("moonsprite-native-workspace-layout-v5").size(),"moonsprite-native-workspace-layout-v4");const auto squareMarker=priorVersion.find("\n0\npanels-v5 ");check(squareMarker!=std::string::npos,"v4 compatibility fixture marker");priorVersion.erase(squareMarker+1,2);check(NativeWorkspaceState::decode(priorVersion).encode()==normal.encode(),"Existing native v4 workspace backward read");
 auto decoded=NativeWorkspaceState::decode(normal.encode());check(decoded.encode()==normal.encode(),"Complete normal layout roundtrip");
 const auto geometry=decoded.model.layout({0,0,1280,960},decoded.visible);check(geometry.shown[2]&&geometry.panel[2].x>geometry.canvas.x,"Normal layer panel in right dock");
 WorkspacePresetLibrary library(owned,professional.encode(),normal.encode());const auto rows=library.list();
 check(rows.size()==2&&rows[0].id=="builtin-default"&&rows[1].id=="builtin-normal"&&rows[0].builtIn&&rows[1].builtIn,"Two builtin IDs and original name sort");
 check(rows[0].name==u8"默认工作区（专业）"&&rows[1].name==u8"默认工作区（普通）","Stable old builtin names");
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
 auto modified=normal;modified.timelineHidden=false;modified.railSide=3;modified.visible[13]=true;
 library.save("builtin-normal","User supplied name",modified.encode());library.remember("builtin-normal");
 auto saved=library.read("builtin-normal");check(saved.layout==modified.encode()&&saved.initial==normal.encode()&&saved.name==rows[1].name,"Builtin current editable, original initial/name stable");
 WorkspacePresetLibrary reopened(owned,professional.encode(),normal.encode());check(reopened.remembered()=="builtin-normal"&&reopened.read("builtin-normal").layout==modified.encode(),"Builtin active/current disk reopen");
 reopened.save("builtin-normal",saved.name,saved.initial);check(reopened.read("builtin-normal").layout==normal.encode(),"Reset returns canonical normal baseline");
 for(const auto* id:{"builtin-default","builtin-normal"}){bool rejected=false;try{reopened.remove(id);}catch(...){rejected=true;}check(rejected,"Both builtins reject removal");}
 check(WorkspacePresetLibrary::cleanName("\v\fTest\v\f")=="Test","Rust workspace trimming includes vertical tab/form feed");
 auto unicodeSlug=reopened.save({},u8"A\u3000B_中",normal.encode());check(unicodeSlug.id=="a-b","Workspace slug uses Unicode whitespace and skips nonASCII letters");reopened.remove(unicodeSlug.id);
 auto custom=reopened.save({},"Custom",modified.encode());reopened.save(custom.id,"Custom changed",normal.encode());check(reopened.read(custom.id).initial==modified.encode(),"Custom initial preserved across autosave");
 reopened.remove(custom.id);check(reopened.list().size()==2,"Custom removal retains builtins");
 // Maximum admitted payloads must remain readable after native quoting.
 const std::string escaped(256*1024,'\\');auto large=reopened.save({},"Escaped limit",escaped);check(large.layout==escaped&&large.initial==escaped,"Max-size escaped layout save must reopen");
 check(std::filesystem::file_size(owned/(large.id+".workspace.native"))>600*1024,"Regression must exceed the previous read envelope");
 reopened.save(large.id,large.name,normal.encode());check(reopened.read(large.id).initial==escaped,"Escaped initial layout survives later autosave");reopened.remove(large.id);
 WorkspacePresetLibrary incomplete(owned/"missing-baseline",professional.encode());bool refused=false;try{incomplete.save("builtin-normal","Normal",normal.encode());}catch(...){refused=true;}check(refused&&!std::filesystem::exists(owned/"missing-baseline"),"Missing builtin baseline must fail before writing a broken file");
 const auto file=owned/"builtin-normal.workspace.native";std::ofstream(file,std::ios::trunc)<<"corrupt owned preset";
 bool failed=false;try{reopened.list();}catch(...){failed=true;}check(failed,"Legacy corrupted normal builtin propagates read error");
 {
  platform::RuntimeApartment apartment("Workspace JSON check");
  const auto old=owned/"old-json",destination=owned/"json-native";std::filesystem::create_directories(old);
  const std::string legacy=R"({"schemaVersion":1,"id":"custom","name":"Old JSON","updatedAt":"1","layout":{"panelDocks":{"palette":"right","color":"left","layers":"bottom","reference":"floating"},"panelVisibility":{"reference":true,"palette":true},"leftDockWidth":260,"inspectorWidth":310,"bottomDockHeight":230,"bottomDockHeightRatio":0.3,"toolRailSide":"bottom","timelineHidden":true,"inspectorLayout":"{\"order\":[\"reference\",\"color\",\"palette\"],\"verticalWeights\":{\"color\":120,\"reference\":300},\"squarePanels\":[\"color\"],\"bottomWeights\":{\"layers\":600}}","floatingPanels":{"reference":{"x":30,"y":40,"width":200,"height":220,"viewportWidth":1000,"viewportHeight":700}},"mainWindow":{"x":10,"y":20,"width":1200,"height":900,"maximized":false}},"initialLayout":{"leftDockWidth":220,"timelineHidden":false,"toolRailSide":"right"}})";
  std::ofstream(old/"custom.workspace.json",std::ios::binary)<<legacy;
  migration::Options options;options.destination=destination;options.workspaceSources={old};options.convertWorkspace=convertLegacyWorkspace;
  auto imported=migration::importLegacyData(options);check(imported.errors.empty()&&imported.workspaces==1,"Legacy workspace JSON import");
  WorkspacePresetLibrary converted(destination/"workspaces",professional.encode(),normal.encode());const auto listed=converted.list();auto item=std::find_if(listed.begin(),listed.end(),[](const auto& row){return !row.builtIn;});check(item!=listed.end(),"Converted workspace not listed");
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
 std::ofstream(owned/"result.json")<<"{\"builtins\":2,\"normalLayoutRoundtrip\":true,\"currentInitialReset\":true,\"bothDeleteProtected\":true,\"activeDiskReopen\":true,\"corruptNormalFails\":true,\"nativeWindowsCreated\":0}\n";
}
}
