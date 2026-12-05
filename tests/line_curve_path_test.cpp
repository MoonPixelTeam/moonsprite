#define NOMINMAX
#include "document.h"
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <roapi.h>
#ifdef GetObject
#undef GetObject
#endif
#include <filesystem>
#include <fstream>
#include <iostream>
using namespace moon;
using namespace winrt::Windows::Data::Json;
namespace {
std::string context;
void check(bool ok,const std::string& why){if(!ok)throw std::runtime_error(context+": "+why);}
std::vector<Pixel> words(const JsonArray& a){std::vector<Pixel> out;for(auto v:a)out.push_back(Pixel(v.GetNumber()));return out;}
void equal(const std::vector<Pixel>& a,const JsonArray& b,const char* why){const auto expected=words(b);if(a==expected)return;for(std::size_t i=0;i<std::min(a.size(),expected.size());++i)if(a[i]!=expected[i])check(false,std::string(why)+" pixel "+std::to_string(i)+" got "+std::to_string(a[i])+" wanted "+std::to_string(expected[i]));check(false,std::string(why)+" length");}
}
namespace moon {struct RasterHistoryFixture {
 static std::unique_ptr<Document> make(const JsonObject& row){auto d=std::make_unique<Document>(int(row.GetNamedNumber(L"w")),int(row.GetNamedNumber(L"h")));auto state=d->timeline_.state();state.cels.front().surface->pixels=words(row.GetNamedArray(L"initial"));d->timeline_=timeline::Timeline(std::move(state));d->markSaved();return d;}
 static void run(const JsonObject& row){
  auto d=make(row);auto v=row.GetNamedObject(L"variant");BrushOptions brush;brush.size=int(v.GetNamedNumber(L"size"));brush.shape=v.GetNamedString(L"shape")==L"round"?BrushShape::Round:v.GetNamedString(L"shape")==L"line"?BrushShape::Line:BrushShape::Square;brush.opacity=int(row.GetNamedNumber(L"opacity"));brush.ink=InkMode(int(row.GetNamedNumber(L"ink")));
  std::optional<PatternBrush> image;if(v.HasKey(L"coverage")){image.emplace();image->width=int(v.GetNamedNumber(L"width"));image->height=int(v.GetNamedNumber(L"height"));image->intrinsicSize=v.GetNamedBoolean(L"intrinsicSize");for(auto n:words(v.GetNamedArray(L"coverage")))image->coverage.push_back(std::uint8_t(n));image->colors=words(v.GetNamedArray(L"colors"));}
  std::vector<SelectionPoint> points;for(auto p:row.GetNamedArray(L"points")){auto o=p.GetObject();points.push_back({int(o.GetNamedNumber(L"x")),int(o.GetNamedNumber(L"y"))});}
  const auto revision=d->revision(),history=d->historySize();
  auto preview=[&]{check(d->beginShapePreview(),"begin preview");check(d->updateGeometricBrushPreview(points,Pixel(row.GetNamedNumber(L"color")),brush,image?&*image:nullptr,v.GetNamedNumber(L"angle"),row.GetNamedBoolean(L"curve")),"update preview");const auto* pixels=d->gradientPreviewPixels();check(pixels!=nullptr,"display buffer");equal(*pixels,row.GetNamedArray(L"display"),"actual legacy preview");equal(d->canvasPixels(),row.GetNamedArray(L"before"),"preview authority");check(d->revision()==revision&&d->historySize()==history,"preview history");};
  preview();d->cancelShapePreview();equal(d->canvasPixels(),row.GetNamedArray(L"before"),"cancel");preview();const bool changed=row.GetNamedBoolean(L"changed");check(d->commitShapePreview()==changed,"commit result");equal(d->canvasPixels(),row.GetNamedArray(L"after"),"commit");check(d->activeSurfaceIfPresent()->format==timeline::RasterFormat::Rgba,"RGBA retained");if(changed){check(d->historySize()==1,"single history");d->undo();equal(d->canvasPixels(),row.GetNamedArray(L"undo"),"Undo");d->redo();equal(d->canvasPixels(),row.GetNamedArray(L"redo"),"Redo");}else check(d->historySize()==0,"no-op history");
 }
};}
int run(int argc,wchar_t** argv){check(argc==2,"oracle path");std::ifstream in(std::filesystem::path(argv[1]),std::ios::binary);check(bool(in),"oracle missing");const std::string data{std::istreambuf_iterator<char>(in),std::istreambuf_iterator<char>()};const auto cases=JsonObject::Parse(winrt::to_hstring(data)).GetNamedArray(L"cases");check(cases.Size()==42,"coverage");for(auto v:cases){auto row=v.GetObject();context=winrt::to_string(row.GetNamedString(L"name"));RasterHistoryFixture::run(row);}std::cout<<cases.Size()<<" actual legacy line/curve previews and transactions passed\n";return 0;}
int wmain(int argc,wchar_t** argv){const auto hr=RoInitialize(RO_INIT_MULTITHREADED);try{const auto result=run(argc,argv);if(hr==S_OK)winrt::clear_factory_cache();if(SUCCEEDED(hr))RoUninitialize();return result;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';if(hr==S_OK)winrt::clear_factory_cache();if(SUCCEEDED(hr))RoUninitialize();return 1;}}
