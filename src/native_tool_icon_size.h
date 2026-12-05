#pragma once
#include <map>
#include <string>
#include <stdexcept>
namespace moon::tool_icon_size {
// Legacy ui-scale.ts + editor-tools.tsx. Geometry is adapted to the established
// native material; default 15x16 and 11px artwork remain exactly unchanged.
inline bool largeMode=false;
inline std::map<std::string,std::string> variants,shortcuts;
inline bool large(){return largeMode;}
inline bool setLarge(bool value){if(largeMode==value)return false;largeMode=value;return true;}
inline int width(){return large()?22:15;}
inline int height(){return large()?22:15;}
inline const std::string& effective(const std::string& normal){if(!large())return normal;const auto found=variants.find(normal);if(found==variants.end())throw std::runtime_error("Missing legacy large tool icon: "+normal);return found->second;}
}
