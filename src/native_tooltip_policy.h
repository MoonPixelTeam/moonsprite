#pragma once
#include <functional>
#include <map>
#include <string>
#include <utility>
namespace ui{class Widget;}
namespace moon::tooltips {
// Shared by every upstream TooltipManager, including stack-owned dropdown
// menus and extension windows created after the preference was changed.
struct Policy {
 bool enabled=true;
 std::function<std::pair<int,int>(const std::string&,int)> measure;
 std::function<bool(ui::Widget*,const std::string&)> redundant;
 std::map<const void*,std::function<void()>> cancel;
};
inline Policy& policy(){static Policy value;return value;}
inline bool enabled(){return policy().enabled;}
inline void setEnabled(bool value){auto& state=policy();if(state.enabled==value)return;state.enabled=value;if(!value)for(const auto& entry:state.cancel)entry.second();}
}
