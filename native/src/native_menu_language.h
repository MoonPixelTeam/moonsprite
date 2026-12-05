#pragma once
#include "native_widgets.h"
#include "ui/property.h"
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <filesystem>
#include <fstream>
#include <map>
#include <array>
namespace moon {
struct MenuLanguageState final:ui::Property {
 struct Item {PixelMenuItem* widget;std::u32string source;};
 std::map<std::string,Item> items;
 std::map<std::string,std::array<std::u32string,9>> translations;
 int locale=-1;bool loaded=false;
 MenuLanguageState():ui::Property("moonsprite.menu-language"){}
};
inline std::shared_ptr<MenuLanguageState> menuLanguageState(ui::Widget& owner){auto state=std::dynamic_pointer_cast<MenuLanguageState>(owner.getProperty("moonsprite.menu-language"));if(!state){state=std::make_shared<MenuLanguageState>();owner.setProperty(state);}return state;}
inline void registerMenuLanguage(ui::Widget& owner,PixelMenuItem& item,const std::string& id,const std::u32string& source){auto state=menuLanguageState(owner);state->items.insert_or_assign(id,MenuLanguageState::Item{&item,source});if(state->loaded&&state->locale>=0){auto found=state->translations.find(id);if(found!=state->translations.end())item.setCaption(found->second[state->locale]);}else state->locale=-1;}
inline std::u32string menuLanguageCaption(ui::Widget& owner,const std::filesystem::path& assets,int locale,const std::string& id,const std::u32string& source){
 auto state=menuLanguageState(owner);if(!state->loaded){
  const auto path=assets/"menu-language.json";std::ifstream input(path,std::ios::binary);if(!input||std::filesystem::file_size(path)>2*1024*1024)throw std::runtime_error("Cannot read native menu translations");std::string bytes((std::istreambuf_iterator<char>(input)),{});auto data=winrt::Windows::Data::Json::JsonObject::Parse(winrt::to_hstring(bytes));if(data.GetNamedArray(L"locales").Size()!=9)throw std::runtime_error("Invalid native menu locales");
  std::map<std::string,std::array<std::u32string,9>> next;for(auto value:data.GetNamedArray(L"rows")){auto row=value.GetObject();auto values=row.GetNamedArray(L"values");if(values.Size()!=9)throw std::runtime_error("Invalid native menu translation");std::array<std::u32string,9> labels;for(unsigned i=0;i<9;++i)labels[i]=unicodeText(winrt::to_string(values.GetStringAt(i)));if(!next.emplace(winrt::to_string(row.GetNamedString(L"id")),std::move(labels)).second)throw std::runtime_error("Duplicate native menu translation");}state->translations=std::move(next);state->loaded=true;
 }
 auto found=state->translations.find(id);return found==state->translations.end()?source:found->second[std::clamp(locale,0,8)];
}
inline bool syncMenuLanguage(ui::Widget& owner,const std::filesystem::path& assets,int locale){auto state=menuLanguageState(owner);locale=std::clamp(locale,0,8);if(state->locale==locale)return false;for(const auto& [id,item]:state->items){if(id=="toggleGroupMask"||id=="maskMoveBinding"||id=="toggleSelectionOutline")continue;item.widget->setCaption(menuLanguageCaption(owner,assets,locale,id,item.source));}state->locale=locale;return true;}
}
