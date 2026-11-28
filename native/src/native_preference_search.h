#pragma once
#include "ui/property.h"
#include "ui/widget.h"
#include "ui/graphics.h"
#include "os/skia/skia_surface.h"
#include <array>
#include <functional>
#include <map>
#include <string>
#include <vector>
namespace moon {
class PixelEntry;
// PreferenceSearchContext + CSS search-unmatched: presentation never disables,
// hides, reorders or changes the control's interaction/accepted value.
struct PreferenceSearchVisual final:ui::Property {
 bool unmatched=false,navigation=false,originalTransparent=false;
 PreferenceSearchVisual():ui::Property("moonsprite.preference-search-visual"){}
};
inline void searchVisual(ui::Widget& widget,bool unmatched,bool navigation=false){
 auto value=std::dynamic_pointer_cast<PreferenceSearchVisual>(widget.getProperty("moonsprite.preference-search-visual"));
 if(!value){value=std::make_shared<PreferenceSearchVisual>();value->originalTransparent=widget.isTransparent();widget.setProperty(value);}
 if(value->unmatched!=unmatched||value->navigation!=navigation){value->unmatched=unmatched;value->navigation=navigation;widget.setTransparent(unmatched||value->originalTransparent);widget.invalidate();}
}
class PreferenceSearchPaint final {
 SkCanvas* canvas_=nullptr;int count_=0;
 void begin(ui::Graphics& graphics,float alpha){auto surface=dynamic_cast<os::SkiaSurface*>(graphics.getInternalSurface());if(!surface)return;canvas_=&surface->canvas();count_=canvas_->getSaveCount();SkPaint paint;paint.setAlphaf(alpha);canvas_->saveLayer(nullptr,&paint);}
public:
 PreferenceSearchPaint(ui::Graphics& graphics,bool unmatched){if(unmatched)begin(graphics,.58f);}
 PreferenceSearchPaint(ui::Graphics& graphics,ui::Widget& widget,bool hover=false,bool selected=false){
  const auto value=std::dynamic_pointer_cast<PreferenceSearchVisual>(widget.getProperty("moonsprite.preference-search-visual"));
  if(!value||!value->unmatched)return;
  auto surface=dynamic_cast<os::SkiaSurface*>(graphics.getInternalSurface());if(!surface)return;
  canvas_=&surface->canvas();count_=canvas_->getSaveCount();SkPaint paint;
  paint.setAlphaf(value->navigation?(selected?.78f:hover?.86f:.62f):.58f);canvas_->saveLayer(nullptr,&paint);
 }
 ~PreferenceSearchPaint(){if(canvas_)canvas_->restoreToCount(count_);}
 PreferenceSearchPaint(const PreferenceSearchPaint&)=delete;
};
struct PreferenceSearchState final:ui::Property {
 PixelEntry* field=nullptr;
 int locale=-1;
 std::u32string query;
 std::function<std::u32string(std::u32string)> normalize;
 std::array<std::vector<std::u32string>,14> sections;
 mutable std::map<std::u32string,std::u32string> folded;
 std::array<std::map<std::u32string,std::u32string>,14> fields;
 std::array<bool,14> dimSections{};
 PreferenceSearchState():ui::Property("moonsprite.preference-search"){}
 bool matches(std::u32string text)const{if(query.empty())return true;auto it=folded.find(text);if(it==folded.end())it=folded.emplace(text,normalize(text)).first;return it->second.find(query)!=std::u32string::npos;}
};
}
