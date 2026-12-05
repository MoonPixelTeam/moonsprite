#pragma once
#include "native_widgets.h"
#include <windows.h>
#include <winrt/base.h>
#include <icu.h>
#include <memory>
#include <type_traits>
namespace moon {
inline std::u32string nativeUnicodeLower(std::u32string value){
 const auto input=winrt::to_hstring(utf8Text(value));
 static const auto library=std::unique_ptr<std::remove_pointer_t<HMODULE>,decltype(&FreeLibrary)>(LoadLibraryExW(L"icu.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32),FreeLibrary);
 static const auto lower=library?reinterpret_cast<decltype(&u_strToLower)>(GetProcAddress(library.get(),"u_strToLower")):nullptr;
 if(!lower)throw std::runtime_error("Native preference search Unicode service unavailable");
 UErrorCode error=U_ZERO_ERROR;const auto needed=lower(nullptr,0,reinterpret_cast<const UChar*>(input.c_str()),int(input.size()),"zh-CN",&error);
 if(error!=U_BUFFER_OVERFLOW_ERROR&&U_FAILURE(error))throw std::runtime_error("Cannot measure native search text");
 std::wstring out(needed,L'\0');error=U_ZERO_ERROR;lower(reinterpret_cast<UChar*>(out.data()),needed,reinterpret_cast<const UChar*>(input.c_str()),int(input.size()),"zh-CN",&error);
 if(U_FAILURE(error))throw std::runtime_error("Cannot normalize native search text");return unicodeText(winrt::to_string(out));
}
}
