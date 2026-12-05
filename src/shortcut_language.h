#pragma once
#include "native_widgets.h"
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <filesystem>
#include <fstream>
namespace moon {
class ShortcutLanguage {
 std::map<std::string,std::u32string> keys_,commands_,groups_;
 int locale_=0;
public:
 ShortcutLanguage()=default;
 ShortcutLanguage(const std::filesystem::path& assets,int locale):locale_(std::clamp(locale,0,8)){
  const auto path=assets/"shortcut-language.json";std::ifstream input(path,std::ios::binary);if(!input||std::filesystem::file_size(path)>8*1024*1024)throw std::runtime_error("Cannot load shortcut translations");std::string source((std::istreambuf_iterator<char>(input)),{});auto root=winrt::Windows::Data::Json::JsonObject::Parse(winrt::to_hstring(source));auto languages=root.GetNamedArray(L"translations");if(languages.Size()!=9)throw std::runtime_error("Invalid shortcut translations");auto selected=languages.GetObjectAt(locale_);auto read=[](const auto& object,auto& output){for(auto& pair:object)output.emplace(winrt::to_string(pair.Key()),unicodeText(winrt::to_string(pair.Value().GetString())));};read(selected.GetNamedObject(L"keys"),keys_);read(selected.GetNamedObject(L"commands"),commands_);read(selected.GetNamedObject(L"groups"),groups_);
 }
 int locale()const{return locale_;}
 std::u32string text(const std::string& key,const std::u32string& fallback)const{auto found=keys_.find(key);return found==keys_.end()?fallback:found->second;}
 std::u32string command(const std::string& id,const std::u32string& fallback)const{auto found=commands_.find(id);return found==commands_.end()?fallback:found->second;}
 std::u32string group(const std::string& id,const std::u32string& fallback)const{auto found=groups_.find(id);return found==groups_.end()?fallback:found->second;}
 std::u32string format(const std::string& key,const std::u32string& fallback,const std::map<std::u32string,std::u32string>& values)const{auto result=text(key,fallback);for(auto& [name,value]:values){auto marker=U"{"+name+U"}";std::size_t from=0;while((from=result.find(marker,from))!=std::u32string::npos){result.replace(from,marker.size(),value);from+=value.size();}}return result;}
 std::u32string binding(const std::string& value)const{static const std::map<std::string,std::pair<const char32_t*,const char32_t*>> names{{"MouseLeft",{U"鼠标左键",U"Left Mouse"}},{"MouseRight",{U"鼠标右键",U"Right Mouse"}},{"MouseMiddle",{U"鼠标中键",U"Middle Mouse"}},{"MouseBack",{U"鼠标侧键 1",U"Mouse Button 4"}},{"MouseForward",{U"鼠标侧键 2",U"Mouse Button 5"}},{"MouseDoubleLeft",{U"鼠标左键双击",U"Double Left Mouse"}},{"WheelUp",{U"滚轮向上",U"Wheel Up"}},{"WheelDown",{U"滚轮向下",U"Wheel Down"}}};std::istringstream in(value);std::string part;std::u32string result;while(std::getline(in,part,'+')){if(!result.empty())result+=U"+";auto found=names.find(part);result+=found==names.end()?unicodeText(part):locale_?found->second.second:found->second.first;}return result;}
};
}
