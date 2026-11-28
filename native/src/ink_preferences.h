#pragma once
#include "brush.h"
#include <array>
#include <optional>
#include <sstream>
#include <stdexcept>
namespace moon::workspace {
// Legacy tool-settings has a live global ink plus eight inactive cached inks.
// Native v1 stored only the cache. v2 preserves both and still reads v1.
struct InkPreferences {bool sync=false;std::array<InkMode,8> modes{};std::optional<InkMode> root;};
inline InkPreferences readInkPreferences(std::istream& in){InkPreferences out;std::string tag;int sync,root;if(!(in>>tag))throw std::runtime_error("Invalid ink preferences");if(tag=="ink-v2"){if(!(in>>root)||root<0||root>2)throw std::runtime_error("Invalid live ink mode");out.root=InkMode(root);}else if(tag!="ink-v1")throw std::runtime_error("Unsupported ink preferences version");if(!(in>>sync)||sync<0||sync>1)throw std::runtime_error("Invalid ink synchronization");out.sync=sync!=0;for(auto& mode:out.modes){int value;if(!(in>>value)||value<0||value>2)throw std::runtime_error("Invalid cached ink mode");mode=InkMode(value);}if(!(in>>std::ws).eof())throw std::runtime_error("Trailing ink preferences");return out;}
inline std::string writeInkPreferences(const InkPreferences& value){std::ostringstream out;if(value.root)out<<"ink-v2 "<<int(*value.root)<<' ';else out<<"ink-v1 ";out<<value.sync;for(auto mode:value.modes)out<<' '<<int(mode);out<<'\n';return out.str();}
}
