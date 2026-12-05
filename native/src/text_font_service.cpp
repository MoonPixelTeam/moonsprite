#include "text_font_service.h"
#include "javascript_text.h"
#include "include/core/SkBitmap.h"
#include "include/core/SkCanvas.h"
#include "include/core/SkData.h"
#include "include/core/SkFont.h"
#include "include/core/SkFontMgr.h"
#include "include/core/SkFontStyle.h"
#include "include/core/SkPaint.h"
#include "include/core/SkStream.h"
#include "include/core/SkString.h"
#include "include/ports/SkTypeface_win.h"
#include <windows.h>
#include <cctype>
#include <cmath>
#include <dwrite_3.h>
#include <wrl/client.h>
#include <wrl/implements.h>
#include <fstream>
#include <iomanip>
#include <map>
#include <mutex>
#include <set>
#include <sstream>
#include <tuple>
#include <stdexcept>
namespace moon {
namespace {
using Microsoft::WRL::ComPtr;
// font-service.ts keeps whitespace for directory identity, but trims usage keys.
std::string familyKey(const std::string& family,bool trim=false){
 auto wide=std::filesystem::u8path(family).wstring();
 if(trim){auto first=std::find_if_not(wide.begin(),wide.end(),[](wchar_t c){return javascriptWhitespace(c);});auto last=std::find_if_not(wide.rbegin(),wide.rend(),[](wchar_t c){return javascriptWhitespace(c);}).base();wide=first<last?std::wstring(first,last):std::wstring{};}
 if(wide.empty())return {};
 const int count=LCMapStringEx(LOCALE_NAME_USER_DEFAULT,LCMAP_LOWERCASE,wide.data(),int(wide.size()),nullptr,0,nullptr,nullptr,0);
 if(!count)throw std::runtime_error("Cannot normalize font family");std::wstring lower(count,L'\0');
 if(!LCMapStringEx(LOCALE_NAME_USER_DEFAULT,LCMAP_LOWERCASE,wide.data(),int(wide.size()),lower.data(),count,nullptr,nullptr,0))throw std::runtime_error("Cannot normalize font family");
 return std::filesystem::path(lower).u8string();
}
std::string usageKey(const std::string& family){return familyKey(family,true);}

std::vector<char> fontBytes(const std::filesystem::path& p){std::ifstream in(p,std::ios::binary);if(!in)throw std::runtime_error("Cannot read text font");return {(std::istreambuf_iterator<char>(in)),{}};}
sk_sp<SkData> fontData(const std::vector<char>& bytes){
 if(bytes.size()>128*1024*1024)throw std::length_error("Font exceeds memory limit");
 if(bytes.size()>=4&&bytes[0]=='w'&&bytes[1]=='O'&&bytes[2]=='F'&&(bytes[3]=='F'||bytes[3]=='2')){ComPtr<IDWriteFactory5> factory;const auto hr=DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory5),reinterpret_cast<IUnknown**>(factory.GetAddressOf()));if(FAILED(hr))throw std::runtime_error("Windows font unpacker unavailable");ComPtr<IDWriteFontFileStream> stream;if(FAILED(factory->UnpackFontFile(bytes[3]=='2'?DWRITE_CONTAINER_TYPE_WOFF2:DWRITE_CONTAINER_TYPE_WOFF,bytes.data(),UINT32(bytes.size()),&stream)))throw std::runtime_error("Invalid WOFF font");UINT64 size=0;if(FAILED(stream->GetFileSize(&size))||size>128*1024*1024)throw std::runtime_error("Unpacked font exceeds memory limit");const void* fragment=nullptr;void* context=nullptr;if(FAILED(stream->ReadFileFragment(&fragment,0,size,&context)))throw std::runtime_error("Cannot unpack font");auto data=SkData::MakeWithCopy(fragment,std::size_t(size));stream->ReleaseFileFragment(context);return data;}return SkData::MakeWithCopy(bytes.data(),bytes.size());
}
// Use DirectWrite layout for font-name shaping, fallback and CSS-style ellipsis.
class FontNameRenderer final:public Microsoft::WRL::RuntimeClass<Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>,IDWriteTextRenderer> {
public:
 ComPtr<IDWriteBitmapRenderTarget> target;ComPtr<IDWriteRenderingParams> parameters;
 HRESULT STDMETHODCALLTYPE IsPixelSnappingDisabled(void*,BOOL* value)override{*value=FALSE;return S_OK;}
 HRESULT STDMETHODCALLTYPE GetCurrentTransform(void*,DWRITE_MATRIX* value)override{return target->GetCurrentTransform(value);}
 HRESULT STDMETHODCALLTYPE GetPixelsPerDip(void*,FLOAT* value)override{*value=target->GetPixelsPerDip();return S_OK;}
 HRESULT STDMETHODCALLTYPE DrawGlyphRun(void*,FLOAT x,FLOAT y,DWRITE_MEASURING_MODE mode,const DWRITE_GLYPH_RUN* run,const DWRITE_GLYPH_RUN_DESCRIPTION*,IUnknown*)override{return target->DrawGlyphRun(x,y,mode,run,parameters.Get(),RGB(255,255,255),nullptr);}
 HRESULT STDMETHODCALLTYPE DrawUnderline(void*,FLOAT,FLOAT,const DWRITE_UNDERLINE*,IUnknown*)override{return S_OK;}
 HRESULT STDMETHODCALLTYPE DrawStrikethrough(void*,FLOAT,FLOAT,const DWRITE_STRIKETHROUGH*,IUnknown*)override{return S_OK;}
 HRESULT STDMETHODCALLTYPE DrawInlineObject(void* context,FLOAT x,FLOAT y,IDWriteInlineObject* value,BOOL sideways,BOOL rtl,IUnknown* effect)override{return value->Draw(context,this,x,y,sideways,rtl,effect);}
};
const char* builtinFiles[]{"moonsprite-builtin-fusion-pixel-10px-prop-zh-hans.woff2","moonsprite-builtin-silkscreen-regular.ttf","moonsprite-builtin-tiny5-regular.ttf"};
const char* builtinFamilies[]{defaultTextFontFamily,"Silkscreen","Tiny5"};
}
struct TextFontService::Impl {
 mutable std::recursive_mutex mutex;
 std::filesystem::path library,settings;sk_sp<SkFontMgr> manager=SkFontMgr_New_DirectWrite();std::vector<TextFontOption> fonts;std::map<std::string,double> usage,recent;int size=10;std::map<std::string,sk_sp<SkTypeface>> faces;
 void save(){std::filesystem::create_directories(settings.parent_path());auto temp=settings;temp+=L".tmp";{std::ofstream out(temp);out<<std::setprecision(17)<<"MoonSprite text-font-usage 1\n"<<size<<'\n';for(const auto& [family,count]:usage)out<<std::quoted(family)<<' '<<count<<'\n';out<<"# recent-fonts\n";for(const auto& [family,order]:recent)out<<std::quoted(family)<<' '<<order<<'\n';out.close();if(!out)throw std::runtime_error("Text font preference save failed");}if(!MoveFileExW(temp.c_str(),settings.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))throw std::runtime_error("Text font preference replace failed");}
 sk_sp<SkTypeface> face(const std::string& family){auto cached=faces.find(family);if(cached!=faces.end())return cached->second;sk_sp<SkTypeface> result;for(const auto& font:fonts)if(font.family==family){result=manager->makeFromData(fontData(fontBytes(font.file)),font.faceIndex);break;}if(!result)result=manager->matchFamilyStyle(family.c_str(),SkFontStyle());faces[family]=result;return result;}
 TextFontOption option(const std::filesystem::path& p){int index=0;auto sidecar=p;sidecar+=L".face";{std::ifstream in(sidecar);if(!(in>>index)||index<0)index=0;}auto face=manager->makeFromData(fontData(fontBytes(p)),index);if(!face)throw std::runtime_error("Cannot decode text font");SkString family;face->getFamilyName(&family);TextFontOption result{family.c_str(),p,true,false,index,p.filename().u8string()};for(int i=0;i<3;++i)if(p.filename()==builtinFiles[i]){result.family=builtinFamilies[i];result.builtIn=true;result.imported=false;}return result;}
};
TextFontService::TextFontService(std::filesystem::path library,std::filesystem::path bundled,std::filesystem::path settings):impl_(std::make_shared<Impl>()){
 auto& p=*impl_;if(!p.manager)throw std::runtime_error("Windows font service unavailable");p.library=std::move(library);p.settings=std::move(settings);std::filesystem::create_directories(p.library);
 for(const auto* file:builtinFiles){const auto target=p.library/file;if(!std::filesystem::exists(target))std::filesystem::copy_file(bundled/file,target);}
 std::filesystem::create_directories(p.library/"licenses");for(const auto& entry:std::filesystem::directory_iterator(bundled/"licenses"))if(entry.is_regular_file()&&!std::filesystem::exists(p.library/"licenses"/entry.path().filename()))std::filesystem::copy_file(entry.path(),p.library/"licenses"/entry.path().filename());
 for(const auto& entry:std::filesystem::directory_iterator(p.library)){if(!entry.is_regular_file())continue;auto ext=entry.path().extension().string();std::transform(ext.begin(),ext.end(),ext.begin(),[](unsigned char c){return char(std::tolower(c));});if(ext!=".ttf"&&ext!=".ttc"&&ext!=".otf"&&ext!=".woff"&&ext!=".woff2")continue;try{p.fonts.push_back(p.option(entry.path()));}catch(...){}}
 std::ifstream in(p.settings);std::string header;if(std::getline(in,header)&&header=="MoonSprite text-font-usage 1"){int size;if(in>>size)p.size=std::clamp(size,1,512);std::string row;bool recency=false;while(std::getline(in,row)){if(row=="# recent-fonts"){recency=true;continue;}std::istringstream fields(row);std::string family;double count;if(fields>>std::quoted(family)>>count)if(std::isfinite(count)&&count>=0)(recency?p.recent:p.usage)[family]=std::floor(count);}}
}
std::vector<TextFontOption> TextFontService::catalog()const{std::lock_guard<std::recursive_mutex> lock(impl_->mutex);
 auto files=impl_->fonts;std::sort(files.begin(),files.end(),[](const auto& a,const auto& b){return std::tie(a.family,a.id)<std::tie(b.family,b.id);});std::vector<TextFontOption> result;std::set<std::string> seen;for(const auto& f:files)if(seen.insert(familyKey(f.family)).second)result.push_back(f);if(seen.insert(familyKey("Noto Sans SC")).second)result.push_back({"Noto Sans SC",{},false,true,0,{}});
 for(const auto& family:systemFamilies())if(seen.insert(familyKey(family)).second)result.push_back({family,{},false,false,0,{}});
 std::stable_sort(result.begin(),result.end(),[&](const auto& a,const auto& b){const auto ua=impl_->recent.find(usageKey(a.family)),ub=impl_->recent.find(usageKey(b.family));const double ca=ua==impl_->recent.end()?0:ua->second,cb=ub==impl_->recent.end()?0:ub->second;if(ca!=cb)return ca>cb;return usageKey(a.family)<usageKey(b.family);});return result;
}
std::vector<std::string> TextFontService::systemFamilies()const{std::lock_guard<std::recursive_mutex> lock(impl_->mutex);std::vector<std::string> result;for(int i=0;i<impl_->manager->countFamilies();++i){SkString name;impl_->manager->getFamilyName(i,&name);if(name.size())result.emplace_back(name.c_str());}// platform_fonts.rs sorts Unicode lowercase; font-service.ts then applies
 // locale lowercase uniqueOptions without trimming family names.
 auto sortKey=[](const std::string& name){auto wide=std::filesystem::u8path(name).wstring();const int count=LCMapStringEx(LOCALE_NAME_INVARIANT,LCMAP_LOWERCASE,wide.data(),int(wide.size()),nullptr,0,nullptr,nullptr,0);if(!count)throw std::runtime_error("Cannot sort system fonts");std::wstring lower(count,L'\0');if(!LCMapStringEx(LOCALE_NAME_INVARIANT,LCMAP_LOWERCASE,wide.data(),int(wide.size()),lower.data(),count,nullptr,nullptr,0))throw std::runtime_error("Cannot sort system fonts");return std::filesystem::path(lower).u8string();};
 std::stable_sort(result.begin(),result.end(),[&](const auto& a,const auto& b){return sortKey(a)<sortKey(b);});std::set<std::string> seen;result.erase(std::remove_if(result.begin(),result.end(),[&](const auto& name){return !seen.insert(familyKey(name)).second;}),result.end());return result;}
TextFontOption TextFontService::importFile(const std::filesystem::path& source){std::lock_guard<std::recursive_mutex> lock(impl_->mutex);
 auto ext=source.extension().string();std::transform(ext.begin(),ext.end(),ext.begin(),[](unsigned char c){return char(std::tolower(c));});if(ext!=".ttf"&&ext!=".ttc"&&ext!=".otf"&&ext!=".woff"&&ext!=".woff2")throw std::runtime_error("Select TTF, TTC, OTF, WOFF or WOFF2");auto result=impl_->option(source);const auto bytes=fontBytes(source);auto target=impl_->library/source.filename();if(std::filesystem::exists(target)&&fontBytes(target)!=bytes)target=impl_->library/(source.stem().wstring()+L"-"+std::to_wstring(GetTickCount64())+source.extension().wstring());if(!std::filesystem::exists(target)){auto temporary=target;temporary+=L".tmp";std::ofstream out(temporary,std::ios::binary);out.write(bytes.data(),std::streamsize(bytes.size()));out.close();if(!out||!MoveFileExW(temporary.c_str(),target.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))throw std::runtime_error("Cannot import text font");}result=impl_->option(target);impl_->fonts.erase(std::remove_if(impl_->fonts.begin(),impl_->fonts.end(),[&](const auto& option){return option.id==result.id;}),impl_->fonts.end());impl_->fonts.push_back(result);impl_->faces.erase(result.family);return result;
}
TextFontOption TextFontService::importSystem(const std::string& family){std::lock_guard<std::recursive_mutex> lock(impl_->mutex);
 auto face=impl_->manager->matchFamilyStyle(family.c_str(),SkFontStyle());if(!face)throw std::runtime_error("System font unavailable");int index=0;auto stream=face->openStream(&index);if(!stream||!stream->getLength()||stream->getLength()>128*1024*1024)throw std::runtime_error("System font cannot be imported");std::vector<char> bytes(stream->getLength());if(stream->read(bytes.data(),bytes.size())!=bytes.size())throw std::runtime_error("Cannot read system font");
 // Legacy copy_font_into_library reuses identical imported bytes. The native
 // DirectWrite stream also requires its collection face index to match.
 for(const auto& existing:impl_->fonts)if(existing.imported&&existing.faceIndex==index&&std::filesystem::is_regular_file(existing.file)&&fontBytes(existing.file)==bytes)return existing;
 auto target=impl_->library/(L"system-"+std::to_wstring(GetTickCount64())+L".ttc");auto temporary=target;temporary+=L".tmp";{std::ofstream out(temporary,std::ios::binary);out.write(bytes.data(),std::streamsize(bytes.size()));out.close();if(!out)throw std::runtime_error("Cannot write system font");}if(!MoveFileExW(temporary.c_str(),target.c_str(),MOVEFILE_WRITE_THROUGH))throw std::runtime_error("Cannot import system font");auto sidecar=target;sidecar+=L".face";{std::ofstream out(sidecar);out<<index;if(!out)throw std::runtime_error("Cannot save system font face");}auto result=impl_->option(target);impl_->fonts.erase(std::remove_if(impl_->fonts.begin(),impl_->fonts.end(),[&](const auto& f){return f.id==result.id;}),impl_->fonts.end());impl_->fonts.push_back(result);impl_->faces.erase(result.family);return result;
}
void TextFontService::erase(const std::string& id){std::lock_guard<std::recursive_mutex> lock(impl_->mutex);auto it=std::find_if(impl_->fonts.begin(),impl_->fonts.end(),[&](const auto& f){return f.id==id;});if(it==impl_->fonts.end()||!it->imported||it->builtIn)throw std::runtime_error("Only imported fonts can be deleted");const auto family=it->family;if(!std::filesystem::remove(it->file))throw std::runtime_error("Font file does not exist");auto sidecar=it->file;sidecar+=L".face";std::error_code error;std::filesystem::remove(sidecar,error);impl_->fonts.erase(it);impl_->faces.erase(family);}
int TextFontService::lastSize()const{std::lock_guard<std::recursive_mutex> lock(impl_->mutex);return impl_->size;}
void TextFontService::recordSize(int value){std::lock_guard<std::recursive_mutex> lock(impl_->mutex);impl_->size=std::clamp(value,1,512);impl_->save();}
void TextFontService::recordUsage(const std::string& family){std::lock_guard<std::recursive_mutex> lock(impl_->mutex);double newest=0;for(const auto& item:impl_->recent)newest=std::max(newest,item.second);const auto key=usageKey(family);impl_->recent[key]=newest+1;++impl_->usage[key];impl_->save();}
TextGlyphProvider TextFontService::provider()const{return [p=impl_](const std::string& family,int size,char32_t code,int threshold)->std::optional<TextGlyph>{
 std::lock_guard<std::recursive_mutex> lock(p->mutex);
 auto face=p->face(family);if(!face||!face->unicharToGlyph(SkUnichar(code))){const char* languages[]={"zh-Hans"};auto fallback=p->manager->matchFamilyStyleCharacter(family.c_str(),SkFontStyle(),languages,1,SkUnichar(code));if(fallback)face=std::move(fallback);}if(!face)return {};
 SkFont font(face,SkScalar(size));font.setEdging(SkFont::Edging::kAntiAlias);SkRect bounds;const auto advance=font.measureText(&code,sizeof(code),SkTextEncoding::kUTF32,&bounds);const int origin=int(std::ceil(size*2+std::max(0.f,-bounds.left()))),baseline=int(std::ceil(size*2+std::max(1.f,-bounds.top())));const int width=std::max(size*4+16,origin+int(std::ceil(bounds.right()))+size*2+8),height=std::max(size*4+16,baseline+int(std::ceil(bounds.bottom()))+size*2+8);if(width<1||height<1||double(width)*height>64.*1024*1024)throw std::length_error("Glyph exceeds memory limit");SkBitmap bitmap;if(!bitmap.tryAllocN32Pixels(width,height))throw std::bad_alloc();bitmap.eraseColor(SK_ColorTRANSPARENT);SkCanvas canvas(bitmap);SkPaint paint;paint.setColor(SK_ColorWHITE);canvas.drawSimpleText(&code,sizeof(code),SkTextEncoding::kUTF32,SkScalar(origin),SkScalar(baseline),font,paint);
 int left=width,top=height,right=-1,bottom=-1;for(int y=0;y<height;++y)for(int x=0;x<width;++x)if(SkColorGetA(bitmap.getColor(x,y))>=threshold){left=std::min(left,x);top=std::min(top,y);right=std::max(right,x);bottom=std::max(bottom,y);}if(right<left)return {};TextGlyph out;out.left=left-origin;out.top=top-baseline;out.width=right-left+1;out.height=bottom-top+1;out.advance=advance;out.alpha.resize(std::size_t(out.width)*out.height);for(int y=0;y<out.height;++y)for(int x=0;x<out.width;++x){const auto alpha=SkColorGetA(bitmap.getColor(left+x,top+y));out.alpha[std::size_t(y)*out.width+x]=alpha<threshold?0:threshold==192?255:alpha;}return out;
};}
// TextToolDialog renderOption uses the system face for its own family name.
// Preview never imports a face into the user's library or usage preferences.
TextGlyph TextFontService::systemPreview(const std::string& family,int maximumWidth,int scale)const{
 auto require=[](HRESULT result){if(FAILED(result))throw std::runtime_error("Cannot render system font preview");};TextGlyph out;scale=std::clamp(scale,1,4);out.width=std::clamp(maximumWidth,1,2048)*scale;out.height=14*scale;out.alpha.resize(std::size_t(out.width)*out.height);auto name=std::filesystem::u8path(family).wstring(),requested=name;requested.erase(std::remove(requested.begin(),requested.end(),L'"'),requested.end());
 ComPtr<IDWriteFactory> factory;require(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),reinterpret_cast<IUnknown**>(factory.GetAddressOf())));wchar_t locale[LOCALE_NAME_MAX_LENGTH]{};GetUserDefaultLocaleName(locale,LOCALE_NAME_MAX_LENGTH);ComPtr<IDWriteTextFormat> format;require(factory->CreateTextFormat(requested.c_str(),nullptr,DWRITE_FONT_WEIGHT_NORMAL,DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,10,locale,&format));require(format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP));ComPtr<IDWriteTextLayout> layout;require(factory->CreateTextLayout(name.data(),UINT32(name.size()),format.Get(),FLOAT(out.width)/scale,FLOAT(out.height)/scale,&layout));ComPtr<IDWriteInlineObject> ellipsis;require(factory->CreateEllipsisTrimmingSign(format.Get(),&ellipsis));DWRITE_TRIMMING trimming{DWRITE_TRIMMING_GRANULARITY_CHARACTER,0,0};require(layout->SetTrimming(&trimming,ellipsis.Get()));DWRITE_TEXT_METRICS metrics{};require(layout->GetMetrics(&metrics));out.advance=metrics.widthIncludingTrailingWhitespace;
 ComPtr<IDWriteGdiInterop> interop;require(factory->GetGdiInterop(&interop));auto renderer=Microsoft::WRL::Make<FontNameRenderer>();require(interop->CreateBitmapRenderTarget(nullptr,UINT32(out.width),UINT32(out.height),&renderer->target));require(factory->CreateRenderingParams(&renderer->parameters));ComPtr<IDWriteBitmapRenderTarget1> grayscale;require(renderer->target.As(&grayscale));require(grayscale->SetTextAntialiasMode(DWRITE_TEXT_ANTIALIAS_MODE_GRAYSCALE));require(renderer->target->SetPixelsPerDip(FLOAT(scale)));const auto dc=renderer->target->GetMemoryDC();PatBlt(dc,0,0,out.width,out.height,BLACKNESS);require(layout->Draw(nullptr,renderer.Get(),0,std::max(0.f,(float(out.height)/scale-metrics.height)/2)));
 // Ask GDI for an explicitly top-down DIB: the interop target's native
 // storage orientation is not a reliable description of its logical DC rows.
 GdiFlush();const auto bitmap=static_cast<HBITMAP>(GetCurrentObject(dc,OBJ_BITMAP));
 BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=out.width;info.bmiHeader.biHeight=-out.height;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
 std::vector<unsigned char> pixels(std::size_t(out.width)*out.height*4);
 if(GetDIBits(dc,bitmap,0,out.height,pixels.data(),&info,DIB_RGB_COLORS)!=out.height)throw std::runtime_error("System font preview bitmap is unavailable");
 for(int y=0;y<out.height;++y)for(int x=0;x<out.width;++x){const auto* pixel=pixels.data()+(std::size_t(y)*out.width+x)*4;out.alpha[std::size_t(y)*out.width+x]=std::max({pixel[0],pixel[1],pixel[2]});}return out;
}

}
