#include "recent_projects.h"
#include "fixtures/recent_history_legacy.h"
#include <iostream>
#include <stdexcept>
using namespace moon::recent;
void check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
int main(){try{check(supported("C:/layer.PSD"),"PSD source files participate in legacy recent projects");std::vector<Project> values;record(values,"C:/A.PNG",1);record(values,"C:/b.moonsprite",2);togglePin(values,"C:/A.PNG");check(values[0].path=="C:/A.PNG"&&values[0].pinned,"Pin-first stable order");record(values,"C:/c.aseprite",3);check(values[0].path=="C:/A.PNG"&&values[1].path=="C:/c.aseprite","Reopen/new enters front of own partition");record(values,"C:/a.png",4);check(values.size()==4,"Exact original path string identity, no Windows normalization");record(values,"C:/A.PNG",5);check(values[0].pinned&&values[0].lastOpened==5&&values.size()==4,"Reopen retains pin and updates time");auto copy=decode(encode(values));check(copy.size()==4&&copy[0].pinned&&copy[0].lastOpened==5,"Metadata codec roundtrip");reorder(values,{"C:/b.moonsprite","C:/A.PNG","C:/b.moonsprite"});check(values[0].path=="C:/A.PNG"&&values[1].path=="C:/b.moonsprite","Legacy reordered paths dedupe and pinned partition");clear(values);check(values.size()==1&&values[0].pinned,"Clear keeps pinned metadata");remove(values,"C:/A.PNG");check(values.empty(),"Explicit removal can remove pinned metadata");check(!record(values,"C:/script.lua",5)&&values.empty(),"Only legacy admitted file types");for(int i=0;i<30;++i)record(values,"C:/"+std::to_string(i)+".png",i);check(values.size()==24&&values.front().path=="C:/29.png","Legacy 24 record cap");auto old=decode("\"D:/old work/a.png\"\n\"D:/b.moonsprite\"\n",true);check(old.size()==2&&old[0].path=="D:/old work/a.png"&&!old[0].pinned,"Preserve old native home-recent.txt order/paths");{
 std::vector<Project> duplicates{{"A.png",3,true},{"A.png",1,false},{"B.png",2,false}};
 reorder(duplicates,{"A.png","B.png","A.png","missing.png"});
 check(duplicates.size()==2&&duplicates[0].path=="A.png"&&duplicates[0].lastOpened==1&&!duplicates[0].pinned&&duplicates[1].path=="B.png","Legacy Map last record wins for explicitly reordered duplicate path");
 duplicates={{"A.png",3,true},{"A.png",1,false},{"B.png",2,false},{"B.png",4,false}};
 reorder(duplicates,{"A.png"});
 check(duplicates.size()==3&&duplicates[0].path=="A.png"&&duplicates[0].lastOpened==1&&duplicates[1].lastOpened==2&&duplicates[2].lastOpened==4,"Unrequested duplicates retain legacy order and values");
 auto persisted=decode(encode(duplicates));reorder(persisted,{});
 check(persisted.size()==3&&persisted[1].lastOpened==2&&persisted[2].lastOpened==4,"No-op reorder preserves persisted duplicates");
 record(persisted,"B.png",5);check(persisted.size()==2&&persisted[0].path=="B.png"&&persisted[0].lastOpened==5,"Explicit reopen still removes duplicate path records");
 }
std::string oracleText;for(const auto* chunk:recentHistoryChunks)oracleText+=chunk;std::istringstream oracle(oracleText);std::size_t index=0;std::string operation;
 auto readProjects=[&]{std::size_t count;check(bool(oracle>>count),"Oracle project count");std::vector<Project> result(count);for(auto& project:result)check(bool(oracle>>std::quoted(project.path)>>project.lastOpened>>project.pinned),"Oracle project data");return result;};
 while(oracle>>std::quoted(operation)){
 std::int64_t stamp;std::size_t count;check(bool(oracle>>stamp>>count),"Oracle operation data");std::vector<std::string> paths(count);for(auto& path:paths)check(bool(oracle>>std::quoted(path)),"Oracle path");
 auto actual=readProjects();const auto expected=readProjects();
 if(operation=="record")record(actual,paths.front(),stamp);
 else if(operation=="pin")togglePin(actual,paths.front());
 else if(operation=="remove")remove(actual,paths.front());
 else if(operation=="clear")clear(actual);
 else if(operation=="reorder")reorder(actual,paths);
 else throw std::runtime_error("Unknown oracle operation");
 if(encode(actual)!=encode(expected))throw std::runtime_error("Actual legacy recent history mismatch at transition "+std::to_string(index)+" "+operation);
 if(encode(decode(encode(actual)))!=encode(expected))throw std::runtime_error("Recent history persisted transition mismatch");
 ++index;
 }
 check(index==486&&oracle.eof(),"Complete recent history oracle parsed");
 std::cout<<index<<" actual legacy recent-history transitions and native persistence passed\n";
std::cout<<"Recent project checks passed\n";return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
