#pragma once
#include "native_widgets.h"
#include "ui/property.h"
#include "native_preference_search.h"
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <filesystem>
#include <fstream>
namespace moon {
struct PreferencesLanguage final:ui::Property {
 int locale=-1;std::map<std::u32string,std::array<std::u32string,9>> text;
 PreferencesLanguage():ui::Property("moonsprite.preferences-language"){}
};
inline std::shared_ptr<PreferencesLanguage> preferencesLanguage(ui::Widget& owner){return std::dynamic_pointer_cast<PreferencesLanguage>(owner.getProperty("moonsprite.preferences-language"));}
inline bool configurePreferencesLanguage(ui::Widget& owner,const std::filesystem::path& assets,int locale){auto data=preferencesLanguage(owner);if(!data){data=std::make_shared<PreferencesLanguage>();std::ifstream input(assets/"preferences-language.json",std::ios::binary);if(!input)throw std::runtime_error("Missing preference translations");std::string bytes((std::istreambuf_iterator<char>(input)),{});auto root=winrt::Windows::Data::Json::JsonObject::Parse(winrt::to_hstring(bytes));for(auto v:root.GetNamedArray(L"rows")){auto row=v.GetObject();auto values=row.GetNamedArray(L"values");if(values.Size()!=9)throw std::runtime_error("Invalid preference translation");std::array<std::u32string,9> text;for(unsigned i=0;i<9;++i)text[i]=unicodeText(winrt::to_string(values.GetStringAt(i)));data->text.emplace(unicodeText(winrt::to_string(row.GetNamedString(L"source"))),std::move(text));}owner.setProperty(data);}const int next=std::clamp(locale,0,8);const bool changed=data->locale!=next;data->locale=next;return changed;}
inline std::u32string preferenceText(ui::Widget& owner,const std::u32string& source){auto data=preferencesLanguage(owner);if(!data||data->locale<=0)return source;auto found=data->text.find(source);return found==data->text.end()?source:found->second[data->locale];}
// Keyed legacy messages include their Chinese translation at locale zero.
inline std::u32string preferenceMessage(ui::Widget& owner,const std::u32string& key){auto data=preferencesLanguage(owner);if(!data)return key;auto found=data->text.find(key);return found==data->text.end()?key:found->second[std::clamp(data->locale,0,8)];}
inline std::vector<std::u32string> preferenceLines(const PixelFont& font,const std::u32string& text,int width){std::vector<std::u32string> lines(1);for(auto c:text){auto next=lines.back()+c;if(!lines.back().empty()&&font.measure(next)>width)lines.emplace_back(1,c);else lines.back()=std::move(next);}return lines;}
template<class Base> class PreferenceTextControl:public Base {
public:using Base::Base;
 void onPaint(ui::PaintEvent& event)override{auto text=this->caption;this->caption=text.empty()?std::u32string{}:U" ";Base::onPaint(event);this->caption=text;auto& g=*event.graphics();PreferenceSearchPaint faded(g,*this);PhysicalViewportClip clip(g,this->paletteViewport?std::optional<gfx::Rect>(this->paletteViewport().offset(-this->bounds().origin())):std::nullopt);UiPaintScale scale(g);const auto r=uiLogical(this->clientBounds());int right=r.x2()-6;int x=r.x+4;if(this->skinStyle=="switch"){x=r.x+(r.h-9)/2;right=uiLogical(this->switchToggleBounds().offset(-this->bounds().origin())).x-UiSpacing::related;}if(this->iconWithCaption&&!this->icon.empty())x+=18;auto lines=preferenceLines(this->font_,text,std::max(1,right-x));int y=r.y+(r.h-int(lines.size())*11)/2;g.saveClip();g.clipRect(r);for(auto& line:lines){this->font_.draw(g,line,x,y,this->skin_[this->isEnabled()?"text":"muted"]);y+=11;}g.restoreClip();}
};
inline int preferenceNavWidth(ui::Widget& owner,const PixelFont& font){int width=100;for(auto title:{U"常规",U"快捷命令",U"外观",U"主题",U"指针",U"编辑",U"工具",U"撤销",U"文件",U"颜色与图层",U"预设",U"扩展",U"数位板",U"重置"})width=std::max(width,font.measure(preferenceText(owner,title))+12);return std::min(width,160);}
}
