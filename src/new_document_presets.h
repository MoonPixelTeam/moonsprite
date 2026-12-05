#pragma once
#include "document_color_mode.h"
#include <cstdint>
#include <iomanip>
#include <istream>
#include <ostream>
#include <stdexcept>
#include <string>
#include <vector>
namespace moon {
// Actual legacy new-document-presets.ts admits any positive safe integer.
// A saved dimension is metadata; creation keeps its own allocation budget.
struct NewDocumentPreset {
 std::string name;std::int64_t width=0,height=0;bool record=false;color_mode::Mode mode=color_mode::Mode::Rgba;
};
inline std::int64_t newDocumentPresetDimension(const std::string& text){
 if(text.empty()||text.find_first_not_of("0123456789")!=std::string::npos)return 0;
 try{const auto value=std::stoll(text);return value>0&&value<=9007199254740991LL?value:0;}catch(...){return 0;}
}
inline std::vector<NewDocumentPreset> readNewDocumentPresets(std::istream& in){
 std::string header;std::getline(in,header);if(!header.empty()&&header.back()=='\r')header.pop_back();if(header!="MoonSprite new-document-presets 1")throw std::runtime_error("Preset version");
 std::vector<NewDocumentPreset> presets;
 while(in>>std::ws&&!in.eof()){
  NewDocumentPreset p;std::string mode;int record;
  if(!(in>>std::quoted(p.name)>>p.width>>p.height>>mode>>record)||p.name.empty()||p.width<1||p.height<1||p.width>9007199254740991LL||p.height>9007199254740991LL||!color_mode::supportedMode(mode)||(record!=0&&record!=1))throw std::runtime_error("Preset data");
  p.record=record!=0;p.mode=color_mode::editableMode(mode);presets.push_back(std::move(p));
 }
 return presets;
}
inline void writeNewDocumentPresets(std::ostream& out,const std::vector<NewDocumentPreset>& presets){
 out<<"MoonSprite new-document-presets 1\n";
 for(const auto& p:presets)out<<std::quoted(p.name)<<' '<<p.width<<' '<<p.height<<' '<<color_mode::name(p.mode)<<' '<<int(p.record)<<'\n';
}
inline const NewDocumentPreset* firstNewDocumentPreset(const std::vector<NewDocumentPreset>& presets,const std::string& name){
 for(const auto& p:presets)if(p.name==name)return &p;return nullptr;
}
}
