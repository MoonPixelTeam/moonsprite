#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#ifdef GetObject
#undef GetObject
#endif
#include "quickjs.h"
#include "system_locale.h"
#include <winrt/base.h>
#include <cmath>
#include <cstring>
#include <memory>
#include <string>
#include <stdexcept>
#include <type_traits>
namespace moon::extension {
namespace locale_detail=moon::locale_detail;
// Native equivalent of the legacy clock's Intl hour/minute formatting. The
// system ICU chooses the locale's hour cycle and uses the local time zone.
// This is a pure host operation; no browser/Intl environment is emulated.
inline JSValue localeTime(JSContext* ctx,JSValueConst,int argc,JSValueConst* argv){
 if(argc!=2||!JS_IsNumber(argv[0])||!JS_IsString(argv[1]))return JS_ThrowTypeError(ctx,"Expected timestamp and BCP47 locale");
 double timestamp=0;if(JS_ToFloat64(ctx,&timestamp,argv[0])<0)return JS_EXCEPTION;
 if(!std::isfinite(timestamp)||std::abs(timestamp)>8640000000000000.)return JS_ThrowRangeError(ctx,"Invalid time value");
 std::size_t length=0;const char* text=JS_ToCStringLen(ctx,&length,argv[1]);if(!text)return JS_EXCEPTION;
 if(!length||length>128||std::memchr(text,0,length)){JS_FreeCString(ctx,text);return JS_ThrowRangeError(ctx,"Invalid BCP47 locale");}
 char tag[129];std::memcpy(tag,text,length);tag[length]=0;JS_FreeCString(ctx,text);
 try{
  const auto& api=locale_detail::system();
  UErrorCode status=U_ZERO_ERROR;char locale[ULOC_FULLNAME_CAPACITY];int32_t parsed=0;
  api.language(tag,locale,sizeof(locale),&parsed,&status);
  if(U_FAILURE(status)||parsed!=int32_t(length))return JS_ThrowRangeError(ctx,"Invalid BCP47 locale");
  std::unique_ptr<UDateTimePatternGenerator,decltype(api.closePattern)> generator(api.openPattern(locale,&status),api.closePattern);
  if(U_FAILURE(status)||!generator)return JS_ThrowInternalError(ctx,"Cannot create locale time pattern");
  const UChar skeleton[]={'j','j','m','m'};UChar pattern[128];
  const auto size=api.bestPattern(generator.get(),skeleton,4,UDATPG_MATCH_ALL_FIELDS_LENGTH,pattern,128,&status);
  if(U_FAILURE(status))return JS_ThrowInternalError(ctx,"Cannot resolve locale time pattern");
  std::unique_ptr<UDateFormat,decltype(api.closeDate)> formatter(api.openDate(UDAT_PATTERN,UDAT_PATTERN,locale,nullptr,0,pattern,size,&status),api.closeDate);
  if(U_FAILURE(status)||!formatter)return JS_ThrowInternalError(ctx,"Cannot create locale time formatter");
  UChar output[128];const auto count=api.formatDate(formatter.get(),timestamp,output,128,nullptr,&status);
  if(U_FAILURE(status))return JS_ThrowRangeError(ctx,"Formatted time exceeds native output limit");
  static_assert(sizeof(UChar)==sizeof(wchar_t));const auto utf8=winrt::to_string(std::wstring(reinterpret_cast<const wchar_t*>(output),count));
  return JS_NewStringLen(ctx,utf8.data(),utf8.size());
 }catch(const std::exception& error){return JS_ThrowInternalError(ctx,"%s",error.what());}
}
inline void installLocale(JSContext* ctx,JSValueConst global){auto api=JS_NewObject(ctx);JS_SetPropertyStr(ctx,api,"formatTime",JS_NewCFunction(ctx,localeTime,"formatTime",2));JS_SetPropertyStr(ctx,global,"__moonLocale",api);}
}
