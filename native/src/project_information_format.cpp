#include "project_information_format.h"
#include "system_locale.h"
#include "quickjs.h"
#include <winrt/base.h>
#include <cmath>
#include <limits>
namespace moon {
struct ProjectInformationFormat::Impl {
 const locale_detail::SystemIcu& api=locale_detail::system();
 bool normalizeDayPeriod=true;JSRuntime* runtime=nullptr;JSContext* context=nullptr;UDateFormat* date=nullptr;UNumberFormat* number=nullptr;
 decltype(&unum_close) closeNumber=api.symbol<decltype(closeNumber)>("unum_close");
 decltype(&unum_formatInt64) formatNumber=api.symbol<decltype(formatNumber)>("unum_formatInt64");
 ~Impl(){if(date)api.closeDate(date);if(number)closeNumber(number);if(context)JS_FreeContext(context);if(runtime)JS_FreeRuntime(runtime);}
};
ProjectInformationFormat::ProjectInformationFormat(std::string tag,std::string timeZone,std::string dateSkeleton):impl_(std::make_unique<Impl>()){
 auto& s=*impl_;if(tag.empty()){wchar_t name[LOCALE_NAME_MAX_LENGTH]{};if(!GetUserDefaultLocaleName(name,LOCALE_NAME_MAX_LENGTH))throw std::runtime_error("Cannot read system locale");tag=winrt::to_string(name);}
 char locale[ULOC_FULLNAME_CAPACITY];UErrorCode status=U_ZERO_ERROR;int32_t parsed=0;s.api.language(tag.c_str(),locale,sizeof(locale),&parsed,&status);if(U_FAILURE(status)||parsed!=int32_t(tag.size()))throw std::runtime_error("Invalid project information locale");
 std::unique_ptr<UDateTimePatternGenerator,decltype(s.api.closePattern)> generator(s.api.openPattern(locale,&status),s.api.closePattern);if(U_FAILURE(status)||!generator)throw std::runtime_error("Cannot open date pattern");
 const auto skeleton=winrt::to_hstring(dateSkeleton);s.normalizeDayPeriod=dateSkeleton=="yMdjms";UChar pattern[256];const auto size=s.api.bestPattern(generator.get(),reinterpret_cast<const UChar*>(skeleton.c_str()),int(skeleton.size()),s.normalizeDayPeriod?UDATPG_MATCH_NO_OPTIONS:UDATPG_MATCH_ALL_FIELDS_LENGTH,pattern,256,&status);if(U_FAILURE(status))throw std::runtime_error("Cannot resolve date pattern");
 const auto zone=winrt::to_hstring(timeZone);s.date=s.api.openDate(UDAT_PATTERN,UDAT_PATTERN,locale,timeZone.empty()?nullptr:reinterpret_cast<const UChar*>(zone.c_str()),int(zone.size()),pattern,size,&status);if(U_FAILURE(status)||!s.date)throw std::runtime_error("Cannot open project date formatter");
 // Intl Gregorian dates use the proleptic calendar, with no 1582 Julian cutover.
 const auto getCalendar=s.api.symbol<decltype(&udat_getCalendar)>("udat_getCalendar");const auto cloneCalendar=s.api.symbol<decltype(&ucal_clone)>("ucal_clone");const auto closeCalendar=s.api.symbol<decltype(&ucal_close)>("ucal_close");const auto setCutover=s.api.symbol<decltype(&ucal_setGregorianChange)>("ucal_setGregorianChange");const auto setCalendar=s.api.symbol<decltype(&udat_setCalendar)>("udat_setCalendar");std::unique_ptr<UCalendar,decltype(closeCalendar)> calendar(cloneCalendar(getCalendar(s.date),&status),closeCalendar);if(U_FAILURE(status)||!calendar)throw std::runtime_error("Cannot prepare Gregorian calendar");setCutover(calendar.get(),-8640000000000000.,&status);if(U_FAILURE(status))throw std::runtime_error("Cannot configure Gregorian calendar");setCalendar(s.date,calendar.get());
 const auto openNumber=s.api.symbol<decltype(&unum_open)>("unum_open");s.number=openNumber(UNUM_DECIMAL,nullptr,0,locale,nullptr,&status);if(U_FAILURE(status)||!s.number)throw std::runtime_error("Cannot open project number formatter");
 s.runtime=JS_NewRuntime();if(!s.runtime)throw std::runtime_error("Cannot allocate project date runtime");JS_SetMemoryLimit(s.runtime,64u*1024u*1024u);JS_SetMaxStackSize(s.runtime,512u*1024u);s.context=JS_NewContext(s.runtime);if(!s.context)throw std::runtime_error("Cannot allocate project date context");
}
ProjectInformationFormat::~ProjectInformationFormat()=default;
std::string ProjectInformationFormat::storage(std::uint64_t bytes)const{
 if(bytes<1024)return std::to_string(bytes)+" B";
 const char* units[]{"KB","MB","GB"};double value=double(bytes);const char* unit=units[0];
 for(int i=0;i<3&&value>=1024;++i){value/=1024;unit=units[i];}
 // ProjectInfoDialog.formatBytes uses Number.toFixed, whose exact halfway
 // cases round away from zero rather than the C++ formatter's ties-to-even.
 // Reuse this formatter's isolated JS runtime, also used for Date.parse.
 auto* ctx=impl_->context;const auto global=JS_GetGlobalObject(ctx),number=JS_GetPropertyStr(ctx,global,"Number"),prototype=JS_GetPropertyStr(ctx,number,"prototype"),fixed=JS_GetPropertyStr(ctx,prototype,"toFixed");
 auto receiver=JS_NewFloat64(ctx,value),digits=JS_NewInt32(ctx,value>=100?0:1);const auto output=JS_Call(ctx,fixed,receiver,1,&digits);const char* raw=JS_IsException(output)?nullptr:JS_ToCString(ctx,output);std::string result;if(raw){result=raw;JS_FreeCString(ctx,raw);}
 JS_FreeValue(ctx,output);JS_FreeValue(ctx,digits);JS_FreeValue(ctx,receiver);JS_FreeValue(ctx,fixed);JS_FreeValue(ctx,prototype);JS_FreeValue(ctx,number);JS_FreeValue(ctx,global);
 if(result.empty())throw std::runtime_error("Cannot format project storage");return result+" "+unit;
}
double ProjectInformationFormat::timestamp(const std::string& value)const{
 auto* ctx=impl_->context;auto global=JS_GetGlobalObject(ctx),date=JS_GetPropertyStr(ctx,global,"Date"),parse=JS_GetPropertyStr(ctx,date,"parse"),input=JS_NewStringLen(ctx,value.data(),value.size());auto output=JS_Call(ctx,parse,date,1,&input);double result=std::numeric_limits<double>::quiet_NaN();const bool failed=JS_IsException(output)||JS_ToFloat64(ctx,&result,output)<0;JS_FreeValue(ctx,output);JS_FreeValue(ctx,input);JS_FreeValue(ctx,parse);JS_FreeValue(ctx,date);JS_FreeValue(ctx,global);if(failed)throw std::runtime_error("Project date parser failed");return result;
}
std::string ProjectInformationFormat::date(const std::string& value)const{
 return dateMilliseconds(timestamp(value));
}
std::string ProjectInformationFormat::dateMilliseconds(double time)const{
 if(!std::isfinite(time)||std::abs(time)>8640000000000000.)return "-";time=std::trunc(time);UErrorCode status=U_ZERO_ERROR;UChar output[512];const auto count=impl_->api.formatDate(impl_->date,time,output,512,nullptr,&status);if(U_FAILURE(status))throw std::runtime_error("Cannot format project date");/* V8 Date/Intl formatting uses a regular space for the day-period separator. Keep number grouping untouched. */for(int i=0;i<count;++i)if(impl_->normalizeDayPeriod&&output[i]==0x202f)output[i]=0x20;return winrt::to_string(std::wstring(reinterpret_cast<const wchar_t*>(output),count));
}
std::string ProjectInformationFormat::number(std::uint64_t value)const{
 if(value>std::uint64_t(std::numeric_limits<std::int64_t>::max()))throw std::runtime_error("Project count exceeds signed formatter range");UErrorCode status=U_ZERO_ERROR;UChar output[128];const auto count=impl_->formatNumber(impl_->number,std::int64_t(value),output,128,nullptr,&status);if(U_FAILURE(status))throw std::runtime_error("Cannot format project count");return winrt::to_string(std::wstring(reinterpret_cast<const wchar_t*>(output),count));
}
}
