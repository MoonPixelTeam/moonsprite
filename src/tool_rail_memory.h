#pragma once
#include "legacy_tools.h"
#include <algorithm>
#include <map>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <functional>
namespace moon::rail {
using Memory=std::map<std::string,std::string>;
inline const char* groupKey(std::size_t i){static const char* keys[]{"group:pencil","group:eraser","group:liquify","group:selection","group:shape","group:line","group:fill","group:text","group:move","group:eyedropper","group:hand","group:zoom","group:rotate"};return keys[i];}
inline bool validTool(const std::string& id){for(const auto& group:legacyToolGroups())for(const auto& tool:group)if(id==tool.id)return true;return false;}
inline bool validEntry(const std::string& key,const std::string& id){return key.rfind("group:",0)==0&&validTool(id);}
inline Memory decode(std::istream& in){std::string tag;if(!(in>>tag)||tag!="tool-rail-memory-v1")throw std::runtime_error("Invalid tool rail memory");Memory out;std::string key,id;while(in>>std::ws&&!in.eof()){if(!(in>>std::quoted(key)>>std::quoted(id))||!validEntry(key,id))throw std::runtime_error("Invalid tool rail memory entry");out[key]=id;}return out;}
inline std::string encode(const Memory& values){std::ostringstream out;out<<"tool-rail-memory-v1\n";for(const auto& [key,id]:values)if(validEntry(key,id))out<<std::quoted(key)<<' '<<std::quoted(id)<<'\n';return out.str();}
// EditorToolRail effect records actual session tool; temporary display tool never persists.
inline bool remember(Memory& values,const std::string& actual){for(std::size_t i=0;i<legacyToolGroups().size();++i){const auto& group=legacyToolGroups()[i];if(group.size()<2)continue;for(const auto& tool:group)if(actual==tool.id){auto& previous=values[groupKey(i)];if(previous==actual)return false;previous=actual;return true;}}return false;}
// ToolRailSlots: active display wins, then independent memory, then first available.
inline const LegacyTool& primary(std::size_t i,const Memory& values,const std::string& active,const std::function<bool(const char*)>& available){const auto& group=legacyToolGroups().at(i);const LegacyTool* result=&group.front();const auto at=values.find(groupKey(i));if(at!=values.end())for(const auto& tool:group)if(at->second==tool.id)result=&tool;for(const auto& tool:group)if(active==tool.id)result=&tool;if(!available(result->id))for(const auto& tool:group)if(available(tool.id)){result=&tool;break;}return *result;}
}
