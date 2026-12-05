#pragma once
#include "shortcut_model.h"
#include <array>
namespace moon::shortcuts {
// ShortcutDialog.tsx: keyboard draft and mouse choice remain independent.
struct RecorderState {
 static constexpr std::array<const char*,5> modifiers{{"Ctrl","Alt","Shift","Space","Win"}};
 static constexpr std::array<const char*,8> actions{{"MouseLeft","MouseRight","MouseMiddle","MouseBack","MouseForward","MouseDoubleLeft","WheelUp","WheelDown"}};
 std::string keyboard,mouse;
 std::set<std::string> checked;
 bool expanded=false;
 explicit RecorderState(const std::string& original={}){std::istringstream in(original);std::string part;while(std::getline(in,part,'+')){if(std::find(modifiers.begin(),modifiers.end(),part)!=modifiers.end())checked.insert(part);if(std::find(actions.begin(),actions.end(),part)!=actions.end())mouse=part;}if(mouse.empty())keyboard=original;expanded=!mouse.empty();}
 std::string candidate()const{if(mouse.empty())return keyboard;std::string value;for(auto modifier:modifiers)if(checked.count(modifier)){if(!value.empty())value+='+';value+=modifier;}if(!value.empty())value+='+';return value+mouse;}
 void record(std::string value){keyboard=std::move(value);mouse.clear();checked.clear();std::istringstream in(keyboard);std::string part;while(std::getline(in,part,'+'))if(std::find(modifiers.begin(),modifiers.end(),part)!=modifiers.end())checked.insert(part);}
 void modifier(const std::string& key,bool on){if(on)checked.insert(key);else checked.erase(key);if(!mouse.empty())return;std::string value;for(auto mod:modifiers)if(checked.count(mod)){if(!value.empty())value+='+';value+=mod;}std::istringstream in(keyboard);std::string part;while(std::getline(in,part,'+'))if(std::find(modifiers.begin(),modifiers.end(),part)==modifiers.end()&&!part.empty()){if(!value.empty())value+='+';value+=part;}keyboard=std::move(value);}
 void choose(const std::string& action,bool on){mouse=on?action:std::string{};}
 void clear(){keyboard.clear();mouse.clear();checked.clear();}
 bool canApply(const std::string& id,int index)const{const auto value=candidate();return supportedBinding(id,value)&&(!trim(value).empty()||index>=0);}
};
}
