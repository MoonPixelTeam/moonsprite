#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <icu.h>
#include <memory>
#include <string>
#include <stdexcept>
#include <type_traits>
namespace moon::locale_detail {
// Skia also ships a static icu.lib. Resolve the Windows C API explicitly so
// the linker cannot bind these calls to Skia's private ICU build.
struct SystemIcu {
 std::unique_ptr<std::remove_pointer_t<HMODULE>,decltype(&FreeLibrary)> library;
 template<class T>T symbol(const char* name)const{const auto proc=library?GetProcAddress(library.get(),name):nullptr;if(!proc)throw std::runtime_error("Windows locale formatter is unavailable");return reinterpret_cast<T>(proc);}
 decltype(&uloc_forLanguageTag) language;
 decltype(&udatpg_open) openPattern;
 decltype(&udatpg_close) closePattern;
 decltype(&udatpg_getBestPatternWithOptions) bestPattern;
 decltype(&udat_open) openDate;
 decltype(&udat_close) closeDate;
 decltype(&udat_format) formatDate;
 SystemIcu():library(LoadLibraryExW(L"icu.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32),FreeLibrary),
  language(symbol<decltype(language)>("uloc_forLanguageTag")),openPattern(symbol<decltype(openPattern)>("udatpg_open")),closePattern(symbol<decltype(closePattern)>("udatpg_close")),bestPattern(symbol<decltype(bestPattern)>("udatpg_getBestPatternWithOptions")),openDate(symbol<decltype(openDate)>("udat_open")),closeDate(symbol<decltype(closeDate)>("udat_close")),formatDate(symbol<decltype(formatDate)>("udat_format")){}
};
inline const SystemIcu& system(){static const SystemIcu value;return value;}
}
