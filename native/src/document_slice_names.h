#pragma once
#include <functional>
#include <string>
#include <utility>
namespace moon {
// The legacy slice command formats metadata with the current UI locale.
// Keep localization at the host boundary, like the existing history translator.
using SliceNameFormatter=std::function<std::u32string(std::size_t)>;
namespace slice_names {
inline thread_local const void* owner=nullptr;
inline thread_local SliceNameFormatter formatter;
}
inline void setSliceNameFormatter(const void* owner,SliceNameFormatter formatter){slice_names::owner=owner;slice_names::formatter=std::move(formatter);}
inline void clearSliceNameFormatter(const void* owner){if(slice_names::owner==owner){slice_names::formatter={};slice_names::owner=nullptr;}}
inline std::u32string defaultSliceName(std::size_t index){
 if(slice_names::formatter){auto value=slice_names::formatter(index);if(!value.empty())return value;}
 const auto number=std::to_string(index);return U"切片 "+std::u32string(number.begin(),number.end());
}
}
