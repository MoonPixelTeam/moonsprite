#pragma once
#include "extension_image_codec.h"
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <algorithm>
#include <cmath>
namespace moon::extension {
// ExtensionDialogForm display box (default48, clamp16..512).
inline double formImageExtent(const winrt::Windows::Data::Json::JsonObject& node,const wchar_t* key){using namespace winrt::Windows::Data::Json;if(!node.HasKey(key)||node.GetNamedValue(key).ValueType()!=JsonValueType::Number)return 48;const auto n=node.GetNamedNumber(key);return std::isfinite(n)?std::clamp(n,16.,512.):48;}
}
