#include "usage_statistics.h"
#include "javascript_json_numbers.h"
#include <windows.h>
#include <roapi.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <algorithm>
#include <chrono>
#include <charconv>
#include <cmath>
#include <ctime>
#include <iomanip>
#include <regex>
#include <sstream>
namespace moon::usage {
namespace {
using namespace winrt::Windows::Data::Json;
struct Apartment{HRESULT hr=RoInitialize(RO_INIT_MULTITHREADED);Apartment(){if(FAILED(hr)&&hr!=RPC_E_CHANGED_MODE)throw std::runtime_error("Cannot initialize usage statistics JSON");}~Apartment(){if(hr==S_OK)winrt::clear_factory_cache();if(SUCCEEDED(hr))RoUninitialize();}};
std::tm local(Milliseconds ms){std::time_t t=ms/1000;std::tm out{};localtime_s(&out,&t);return out;}
std::string formatted(const std::tm& date,const char* format){std::ostringstream out;out<<std::put_time(&date,format);return out.str();}
// Math.round compares the fractional part before adding: n+.5 can itself
// round up at the representable value immediately below a half-integer.
double roundedCount(double n){if(!std::isfinite(n)||n<=0)return 0;const double integral=std::floor(n);return n-integral>=.5?integral+1:integral;}
double count(const IJsonValue& v){return v&&v.ValueType()==JsonValueType::Number?roundedCount(v.GetNumber()):0;}
IJsonValue jsonCount(double value){return std::isfinite(value)?IJsonValue(JsonValue::CreateNumberValue(value)):IJsonValue(JsonValue::CreateNullValue());}
IJsonValue get(const JsonObject& o,const char* name){const auto k=winrt::to_hstring(name);return o.HasKey(k)?o.GetNamedValue(k):nullptr;}
std::string string(const IJsonValue& v){return v&&v.ValueType()==JsonValueType::String?winrt::to_string(v.GetString()):std::string{};}
std::string monday(Milliseconds at){auto d=local(at);d.tm_mday-=(d.tm_wday+6)%7;d.tm_hour=d.tm_min=d.tm_sec=0;d.tm_isdst=-1;return dateKey(std::mktime(&d)*1000LL);}
Milliseconds dateAt(const std::string& key){int y=0,m=0,d=0;std::sscanf(key.c_str(),"%d-%d-%d",&y,&m,&d);return localTime(y,m,d);}
}
// Reuse the existing native ECMAScript spelling adaptation from isometric.h.
std::string displayNumber(double n){
 if(n==0)return "0";if(std::isnan(n))return "NaN";if(std::isinf(n))return n<0?"-Infinity":"Infinity";
 char buffer[64];const auto encoded=std::to_chars(buffer,buffer+64,std::abs(n),std::chars_format::general);std::string raw(buffer,encoded.ptr);
 const auto e=raw.find('e');const int exponent=e==std::string::npos?0:std::stoi(raw.substr(e+1));const auto mantissa=raw.substr(0,e);const auto dot=mantissa.find('.');std::string digits=mantissa;if(dot!=std::string::npos)digits.erase(dot,1);
 int decimal=int(dot==std::string::npos?mantissa.size():dot)+exponent;while(digits.size()>1&&digits.front()=='0'){digits.erase(digits.begin());--decimal;}while(digits.size()>1&&digits.back()=='0')digits.pop_back();
 std::string out=n<0?"-":"";
 if(std::abs(n)>=1e-6&&std::abs(n)<1e21){if(decimal<=0)return out+"0."+std::string(-decimal,'0')+digits;if(decimal>=int(digits.size()))return out+digits+std::string(decimal-int(digits.size()),'0');return out+digits.substr(0,decimal)+"."+digits.substr(decimal);}
 out+=digits[0];if(digits.size()>1)out+="."+digits.substr(1);const auto scientific=decimal-1;return out+"e"+(scientific>=0?"+":"-")+std::to_string(std::abs(scientific));
}
Milliseconds now(){return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();}
Milliseconds localTime(int year,int month,int day,int hour,int minute,int second){std::tm d{};d.tm_year=year-1900;d.tm_mon=month-1;d.tm_mday=day;d.tm_hour=hour;d.tm_min=minute;d.tm_sec=second;d.tm_isdst=-1;return std::mktime(&d)*1000LL;}
std::string isoTime(Milliseconds ms){std::time_t t=ms/1000;std::tm d{};gmtime_s(&d,&t);std::ostringstream out;out<<std::put_time(&d,"%Y-%m-%dT%H:%M:%S")<<'.'<<std::setfill('0')<<std::setw(3)<<((ms%1000+1000)%1000)<<'Z';return out.str();}
std::string dateKey(Milliseconds at){return formatted(local(at),"%Y-%m-%d");}
std::string shiftedDateKey(Milliseconds at,int days){auto d=local(at);d.tm_mday+=days;d.tm_hour=d.tm_min=d.tm_sec=0;d.tm_isdst=-1;return dateKey(std::mktime(&d)*1000LL);}
Data empty(bool enabled,Milliseconds at){Data d;d.enabled=enabled;d.updatedAt=isoTime(at);return d;}
Data parse(const std::string& text,Milliseconds at){auto d=empty(true,at);if(text.empty())return d;try{Apartment apartment;const auto o=JsonObject::Parse(winrt::to_hstring(finiteJavaScriptJsonNumbers(text)));auto enabled=get(o,"enabled");d.enabled=!(enabled&&enabled.ValueType()==JsonValueType::Boolean&&!enabled.GetBoolean());const auto first=get(o,"firstUsedAt");if(first&&first.ValueType()==JsonValueType::String)d.firstUsedAt=winrt::to_string(first.GetString());const auto updated=get(o,"updatedAt");if(updated&&updated.ValueType()==JsonValueType::String)d.updatedAt=winrt::to_string(updated.GetString());
#define READ(name) d.name=count(get(o,#name))
 READ(launchCount);READ(totalUsageMs);READ(longestSessionMs);READ(completedSessionCount);READ(newProjectCount);READ(saveCount);READ(exportCount);READ(drawingTimeMs);READ(drawingStrokeCount);
#undef READ
 auto map=[&](const char* key,auto& dest,bool dates){const auto v=get(o,key);if(!v)return;auto add=[&](const std::string& k,const IJsonValue& value){if(!k.empty()&&(!dates||std::regex_match(k,std::regex("[0-9]{4}-[0-9]{2}-[0-9]{2}"))))dest[k]=count(value);};if(v.ValueType()==JsonValueType::Object){for(const auto& pair:v.GetObject())add(winrt::to_string(pair.Key()),pair.Value());}else if(v.ValueType()==JsonValueType::Array){const auto array=v.GetArray();for(unsigned i=0;i<array.Size();++i)add(std::to_string(i),array.GetAt(i));}};map("exportFormats",d.exportFormats,false);map("dailyUsageMs",d.dailyUsageMs,true);const auto hours=get(o,"hourlyUsageMs");if(hours&&hours.ValueType()==JsonValueType::Array){const auto a=hours.GetArray();for(unsigned i=0;i<std::min(24u,a.Size());++i)d.hourlyUsageMs[i]=count(a.GetAt(i));}return d;}catch(...){return empty(true,at);}}
std::string encode(const Data& d){Apartment apartment;JsonObject o;o.SetNamedValue(L"version",JsonValue::CreateNumberValue(1));o.SetNamedValue(L"enabled",JsonValue::CreateBooleanValue(d.enabled));o.SetNamedValue(L"firstUsedAt",!d.firstUsedAt?JsonValue::CreateNullValue():JsonValue::CreateStringValue(winrt::to_hstring(*d.firstUsedAt)));o.SetNamedValue(L"updatedAt",JsonValue::CreateStringValue(winrt::to_hstring(d.updatedAt)));
#define WRITE(name) o.SetNamedValue(L ## #name,jsonCount(d.name))
 WRITE(launchCount);WRITE(totalUsageMs);WRITE(longestSessionMs);WRITE(completedSessionCount);WRITE(newProjectCount);WRITE(saveCount);WRITE(exportCount);WRITE(drawingTimeMs);WRITE(drawingStrokeCount);
#undef WRITE
 auto map=[&](const wchar_t* key,const auto& source){JsonObject values;for(const auto& [k,v]:source)values.SetNamedValue(winrt::to_hstring(k),jsonCount(v));o.SetNamedValue(key,values);};map(L"exportFormats",d.exportFormats);map(L"dailyUsageMs",d.dailyUsageMs);JsonArray hours;for(auto n:d.hourlyUsageMs)hours.Append(jsonCount(n));o.SetNamedValue(L"hourlyUsageMs",hours);return winrt::to_string(o.Stringify());}
void addInterval(Data& d,Milliseconds start,Milliseconds end){if(end<=start)return;while(start<end){auto date=local(start);const auto day=dateKey(start);const auto hour=date.tm_hour;date.tm_hour+=1;date.tm_min=date.tm_sec=0;date.tm_isdst=-1;auto boundary=std::mktime(&date)*1000LL;if(boundary<=start)boundary=start+3600000;const auto stop=std::min<Milliseconds>(boundary,end);const auto duration=std::uint64_t(stop-start);d.dailyUsageMs[day]+=duration;d.hourlyUsageMs[hour]+=duration;d.totalUsageMs+=duration;start=stop;}d.updatedAt=isoTime(end);}
Summary summarize(Data data,Milliseconds at){Summary s;s.data=std::move(data);for(const auto& [key,duration]:s.data.dailyUsageMs)if(duration>0)++s.totalUsageDays;int cursor=s.data.dailyUsageMs.count(dateKey(at))&&s.data.dailyUsageMs.at(dateKey(at))>0?0:-1;while(true){const auto found=s.data.dailyUsageMs.find(shiftedDateKey(at,cursor));if(found==s.data.dailyUsageMs.end()||found->second==0)break;++s.consecutiveUsageDays;--cursor;}for(int i=0;i<30;++i){const auto key=shiftedDateKey(at,i-29);const auto found=s.data.dailyUsageMs.find(key);const auto value=found==s.data.dailyUsageMs.end()?0:found->second;s.dailyTrend.push_back({key,value});s.last30DaysMs+=value;if(i>=23)s.last7DaysMs+=value;}std::map<std::string,double> weeks;for(const auto& [key,value]:s.data.dailyUsageMs)weeks[monday(dateAt(key))]+=value;const auto first=dateAt(monday(at));for(int i=0;i<12;++i){const auto key=shiftedDateKey(first,(i-11)*7);s.weeklyTrend.push_back({key,weeks[key]});}double maximum=0;for(int h=0;h<24;++h)if(s.data.hourlyUsageMs[h]>maximum){maximum=s.data.hourlyUsageMs[h];s.mostActiveHour=h;}s.averageSessionMs=s.data.launchCount?roundedCount(s.data.totalUsageMs/s.data.launchCount):0;return s;}
void Tracker::changed(Milliseconds at){dirty_=true;data_.updatedAt=isoTime(at);if(!persistAt_)persistAt_=at+2000;}
void Tracker::account(Milliseconds at){if(!data_.enabled||!accounted_)return;addInterval(data_,*accounted_,at);if(session_&&at>=*session_)data_.longestSessionMs=std::max(data_.longestSessionMs,double(at-*session_));accounted_=at;}
void Tracker::initialize(const std::string& source,Milliseconds at){if(initialized_)return;data_=parse(source,at);initialized_=true;lastPeriodic_=at;if(data_.enabled){if(!data_.firstUsedAt)data_.firstUsedAt=isoTime(at);++data_.launchCount;session_=accounted_=at;changed(at);persistAt_=at;}}
void Tracker::setEnabled(bool enabled,Milliseconds at){if(!initialized_||data_.enabled==enabled)return;if(!enabled){account(at);if(session_)++data_.completedSessionCount;session_.reset();accounted_.reset();}else{if(!data_.firstUsedAt)data_.firstUsedAt=isoTime(at);session_=accounted_=at;}data_.enabled=enabled;changed(at);persistAt_=at;}
void Tracker::reset(Milliseconds at){if(!initialized_)return;const auto enabled=data_.enabled;data_=empty(enabled,at);session_.reset();accounted_.reset();if(enabled){data_.firstUsedAt=isoTime(at);data_.launchCount=1;session_=accounted_=at;}changed(at);persistAt_=at;}
void Tracker::recordEvent(const std::string& event,Milliseconds at){if(!initialized_||!data_.enabled)return;if(event=="newProject")++data_.newProjectCount;else if(event=="save")++data_.saveCount;else if(event=="drawingStroke")++data_.drawingStrokeCount;else return;changed(at);}
void Tracker::recordDrawing(bool stroke,Milliseconds duration,Milliseconds at){if(!initialized_||!data_.enabled||(!stroke&&duration<=0))return;if(stroke)++data_.drawingStrokeCount;data_.drawingTimeMs+=std::uint64_t(std::max<Milliseconds>(0,duration));changed(at);}
void Tracker::recordExport(const std::string& format,Milliseconds at){if(!initialized_||!data_.enabled)return;++data_.exportCount;++data_.exportFormats[format];changed(at);}
Summary Tracker::snapshot(Milliseconds at)const{auto copy=parse(encode(data_),at);if(initialized_&&copy.enabled&&accounted_){addInterval(copy,*accounted_,at);if(session_&&at>=*session_)copy.longestSessionMs=std::max(copy.longestSessionMs,double(at-*session_));}return summarize(std::move(copy),at);}
void Tracker::flush(Milliseconds at){if(initialized_&&data_.enabled){account(at);changed(at);persistAt_=at;}}
bool Tracker::tick(Milliseconds at){if(!initialized_)return false;if(data_.enabled&&at-lastPeriodic_>=60000){account(at);changed(at);lastPeriodic_=at;persistAt_=at;}return dirty_&&persistAt_&&at>=*persistAt_;}
}
