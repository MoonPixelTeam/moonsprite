#pragma once
#include "native_ui_motion.h"
#include "shortcut_model.h"
#include <cstdint>
namespace moon::key_display {
using Time=std::int64_t;
inline bool modifier(const std::string& key){return key=="Ctrl"||key=="Win"||key=="Shift"||key=="Alt";}
inline int rank(const std::string& key){return key=="Ctrl"||key=="Win"?0:key=="Shift"?1:key=="Alt"?2:3;}
inline std::u32string label(const std::string& key,bool chinese=true){
 const std::map<std::string,std::u32string> labels{{"Ctrl",U"Ctrl"},{"Win",U"Win"},{"Escape",U"Esc"},{"Space",U"Space"},{"Delete",U"Del"},{"Insert",U"Ins"},{"ArrowUp",U"↑"},{"ArrowDown",U"↓"},{"ArrowLeft",U"←"},{"ArrowRight",U"→"}};
 if(auto at=labels.find(key);at!=labels.end())return at->second;
 const std::vector<std::string> mouse{"MouseLeft","MouseRight","MouseMiddle","MouseBack","MouseForward"};
 const std::u32string zh[]{U"鼠标左键",U"鼠标右键",U"鼠标中键",U"鼠标侧键 1",U"鼠标侧键 2"},en[]{U"Left Mouse",U"Right Mouse",U"Middle Mouse",U"Mouse Button 4",U"Mouse Button 5"};
 for(std::size_t i=0;i<mouse.size();++i)if(key==mouse[i])return chinese?zh[i]:en[i];
 std::u32string out;for(unsigned char c:key)out+=char32_t(key.size()==1?std::toupper(c):c);return out;
}
inline std::string action(const std::vector<std::string>& keys,const shortcuts::Bindings& bindings){
 int ordinary=0;std::string chord;for(const auto& key:keys){if(!modifier(key)&&key!="Space")++ordinary;if(!chord.empty())chord+='+';chord+=key;}
 if(ordinary>1||chord.empty())return {};for(const auto& item:shortcuts::catalog())if(shortcuts::matches(bindings,item.id,chord))return item.id;return {};
}
struct Entry {std::uint64_t id;std::u32string label,function;Time started,duration;};
enum class Target {Other,Canvas,Layer,Cel,Instance};
struct MouseChord {std::vector<std::string> keys;Target target;};
struct State {
 std::vector<Entry> entries;std::set<int> held;std::vector<std::string> gesture;std::map<int,MouseChord> mouse;bool wheel=false;std::uint64_t next=0;
 void blur(){held.clear();gesture.clear();mouse.clear();wheel=false;}
 void clear(){blur();entries.clear();}
 void add(const std::string& key){if(!key.empty()&&std::find(gesture.begin(),gesture.end(),key)==gesture.end())gesture.push_back(key);}
 void emit(std::vector<std::string> keys,const shortcuts::Bindings& bindings,bool functions,Time now,Time duration,std::u32string context={}){
  if(keys.empty())return;std::stable_sort(keys.begin(),keys.end(),[](const auto& a,const auto& b){return rank(a)<rank(b);});std::u32string text;for(const auto& key:keys){if(!text.empty())text+=U"+";text+=label(key);}std::u32string fn;
  if(functions){fn=std::move(context);if(fn.empty())if(const auto* definition=shortcuts::find(action(keys,bindings)))fn=definition->label;}
  entries.push_back({++next,std::move(text),std::move(fn),now,duration});if(entries.size()>10)entries.erase(entries.begin(),entries.end()-10);
 }
 void down(int physical,const std::string& key,const std::vector<std::string>& mods,bool repeat,bool accepted,const shortcuts::Bindings& bindings,bool functions,Time now,Time duration){
  auto chord=mods;chord.push_back(key);const auto command=repeat?action(chord,bindings):std::string{};
  if(!accepted||(repeat&&command!="undo"&&command!="redo")||key.empty())return;
  if(gesture.empty())wheel=false;held.insert(physical);add(key);for(const auto& mod:mods)add(mod);
  if(!modifier(key)){emit(gesture,bindings,functions,now,duration);gesture.clear();}
 }
 void up(int physical,const std::string& key,const shortcuts::Bindings& bindings,bool functions,Time now,Time duration,bool accepted){
  held.erase(physical);const bool onlyWheel=wheel&&std::all_of(gesture.begin(),gesture.end(),modifier);
  if(!gesture.empty()&&!onlyWheel&&(!modifier(key)||held.empty())){if(accepted)emit(gesture,bindings,functions,now,duration);gesture.clear();}if(held.empty())wheel=false;
 }
 void pointerDown(int button,std::string key,std::vector<std::string> mods,Target target){if(key.empty()||mods.empty())return;mods.push_back(std::move(key));mouse[button]={std::move(mods),target};}
 void pointerUp(int button,const shortcuts::Bindings& bindings,bool functions,Time now,Time duration,bool accepted,bool canvasSelects){
  auto at=mouse.find(button);if(at==mouse.end())return;auto chord=std::move(at->second);mouse.erase(at);std::u32string context;
  auto has=[&](const char* key){return std::find(chord.keys.begin(),chord.keys.end(),key)!=chord.keys.end();};
  if(has("MouseLeft")&&(has("Ctrl")||has("Shift"))){if(chord.target==Target::Cel)context=U"选择动画单元格";else if(chord.target==Target::Instance)context=U"选择实例";else if(chord.target==Target::Layer||(chord.target==Target::Canvas&&has("Ctrl")&&canvasSelects))context=U"选择图层";}
  if(accepted)emit(std::move(chord.keys),bindings,functions,now,duration,std::move(context));gesture.clear();
 }
 void expire(Time now){entries.erase(std::remove_if(entries.begin(),entries.end(),[&](const auto& e){return now-e.started>=e.duration;}),entries.end());}
};
// CSS ease-out cubic-bezier(0,0,.58,1), applied to each life keyframe segment.
inline double ease(double x){return ui_motion::easing(x,ui_motion::Ease::Out);}

inline std::pair<double,double> life(const Entry& e,Time now){const double p=double(now-e.started)/e.duration;if(p<0||p>=1)return {0,0};if(p<.1){const auto t=ease(p/.1);return {t,5*(1-t)};}if(p<=.78)return {1,0};const auto t=ease((p-.78)/.22);return {1-t,-3*t};}
}
