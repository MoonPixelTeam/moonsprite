#include "shell_thumbnail_check.h"
#include "document.h"
#include "project_encode.h"
#include "project_file.h"
#include <windows.h>
#include <thumbcache.h>
#include <propsys.h>
#include <shlwapi.h>
#include <wrl/client.h>
#include <fstream>
#include <iostream>
#include <vector>
#include <stdexcept>
namespace {
using Microsoft::WRL::ComPtr;
const CLSID providerId={0x1a7c2847,0x2cd7,0x4d31,{0x98,0xf0,0x4d,0x84,0x48,0x40,0xe2,0xb7}};
using GetClass=HRESULT(WINAPI*)(REFCLSID,REFIID,void**);
using CanUnload=HRESULT(WINAPI*)();
void require(bool value,const char* why){if(!value)throw std::runtime_error(why);}
struct Dll{HMODULE handle;~Dll(){if(handle)FreeLibrary(handle);}};
struct Bitmap{HBITMAP value=nullptr;~Bitmap(){if(value)DeleteObject(value);}};
struct Apartment{HRESULT result=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);~Apartment(){if(SUCCEEDED(result))CoUninitialize();}};
struct Image{int width,height;std::vector<unsigned char> pixels;};
Image render(IClassFactory* factory,const moon::project::Bytes& bytes,unsigned size){
 ComPtr<IInitializeWithStream> init;require(SUCCEEDED(factory->CreateInstance(nullptr,IID_PPV_ARGS(&init))),"DLL class factory cannot create stream provider");
 ComPtr<IThumbnailProvider> thumbnail;require(SUCCEEDED(init.As(&thumbnail)),"DLL lacks IThumbnailProvider");
 require(thumbnail->GetThumbnail(size,nullptr,nullptr)==E_POINTER,"DLL null output contract");
 ComPtr<IStream> stream;stream.Attach(SHCreateMemStream(bytes.data(),UINT(bytes.size())));require(bool(stream),"Cannot create Shell memory stream");
 require(SUCCEEDED(init->Initialize(stream.Get(),STGM_READ)),"DLL Initialize rejected valid stream");require(FAILED(init->Initialize(stream.Get(),STGM_READ)),"DLL allowed repeated stream Initialize");
 Bitmap bitmap;WTS_ALPHATYPE alpha=WTSAT_UNKNOWN;
 if(!size){require(thumbnail->GetThumbnail(0,&bitmap.value,&alpha)==E_INVALIDARG&&!bitmap.value,"DLL zero-size contract");return {};}
 const auto result=thumbnail->GetThumbnail(size,&bitmap.value,&alpha);require(SUCCEEDED(result)&&bitmap.value&&alpha==WTSAT_ARGB,"DLL failed to render native project preview");
 BITMAP details{};require(GetObjectW(bitmap.value,sizeof(details),&details)==sizeof(details)&&details.bmBits&&details.bmBitsPixel==32,"DLL returned invalid DIB");
 Image image{details.bmWidth,details.bmHeight,{}};const auto* data=static_cast<const unsigned char*>(details.bmBits);image.pixels.assign(data,data+std::size_t(details.bmWidthBytes)*details.bmHeight);return image;
}
void rejects(IClassFactory* factory,const moon::project::Bytes& bytes){
 ComPtr<IInitializeWithStream> init;require(SUCCEEDED(factory->CreateInstance(nullptr,IID_PPV_ARGS(&init))),"Cannot create failing provider fixture");
 ComPtr<IThumbnailProvider> provider;require(SUCCEEDED(init.As(&provider)),"Cannot query failing thumbnail fixture");
 ComPtr<IStream> stream;stream.Attach(SHCreateMemStream(bytes.data(),UINT(bytes.size())));require(SUCCEEDED(init->Initialize(stream.Get(),STGM_READ)),"Cannot initialize failing stream fixture");
 Bitmap bitmap;WTS_ALPHATYPE alpha=WTSAT_UNKNOWN;require(FAILED(provider->GetThumbnail(64,&bitmap.value,&alpha))&&!bitmap.value,"DLL accepted malformed/missing preview");
}
void saveBitmap(const Image& image,const std::filesystem::path& path){
 BITMAPFILEHEADER file{};file.bfType=0x4d42;file.bfOffBits=sizeof(file)+sizeof(BITMAPINFOHEADER);file.bfSize=file.bfOffBits+DWORD(image.pixels.size());
 BITMAPINFOHEADER info{};info.biSize=sizeof(info);info.biWidth=image.width;info.biHeight=-image.height;info.biPlanes=1;info.biBitCount=32;info.biSizeImage=DWORD(image.pixels.size());
 std::ofstream out(path,std::ios::binary);out.write(reinterpret_cast<const char*>(&file),sizeof(file));out.write(reinterpret_cast<const char*>(&info),sizeof(info));out.write(reinterpret_cast<const char*>(image.pixels.data()),image.pixels.size());require(bool(out),"Cannot write thumbnail diagnostic image");
}
}
void checkShellThumbnailDll(const std::filesystem::path& dll,const std::filesystem::path& output){
 Apartment apartment;require(SUCCEEDED(apartment.result),"Cannot initialize Shell COM apartment");
 Dll module{LoadLibraryExW(std::filesystem::absolute(dll).c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32)};require(bool(module.handle),"Cannot load actual formal thumbnail DLL");
 const auto get=reinterpret_cast<GetClass>(GetProcAddress(module.handle,"DllGetClassObject"));const auto unload=reinterpret_cast<CanUnload>(GetProcAddress(module.handle,"DllCanUnloadNow"));require(get&&unload&&unload()==S_OK,"Actual DLL exports/lifetime incorrect");
 ComPtr<IClassFactory> factory;require(SUCCEEDED(get(providerId,IID_PPV_ARGS(&factory)))&&unload()==S_FALSE,"Actual DLL class factory/lifetime failed");
 CLSID wrong=providerId;wrong.Data1=0;void* unknown=reinterpret_cast<void*>(1);require(get(wrong,__uuidof(IClassFactory),&unknown)==CLASS_E_CLASSNOTAVAILABLE&&!unknown,"DLL wrong-CLSID contract");
 require(factory->CreateInstance(factory.Get(),__uuidof(IThumbnailProvider),&unknown)==CLASS_E_NOAGGREGATION,"DLL aggregation contract");
 moon::Document doc(16,8);require(doc.fillSelectionOrCanvas(0x80112233u),"Native project fixture fill");const auto pixels=doc.canvasPixels();const auto history=doc.historyPosition();
 const auto first=moon::project::encodeEditableProject(doc).bytes;std::filesystem::create_directories(output);std::ofstream(output/"test-owned.marker")<<"Shell thumbnail formal-DLL diagnostic";
 moon::project::saveDocumentAtomic(doc,output/L"原生缩略图 sample.moonsprite");
 for(unsigned size:{16u,64u,256u}){
  const auto image=render(factory.Get(),*first,size);require(image.width==int(size)&&image.height==int(size/2),"DLL aspect ratio/size differs from actual legacy");
  for(std::size_t i=0;i<image.pixels.size();i+=4)require(image.pixels[i]<=image.pixels[i+3]&&image.pixels[i+1]<=image.pixels[i+3]&&image.pixels[i+2]<=image.pixels[i+3],"DLL did not return premultiplied BGRA");
  if(size==64){require(image.pixels[0]==9&&image.pixels[1]==17&&image.pixels[2]==26&&image.pixels[3]==128,"DLL native half-alpha preview pixel changed");saveBitmap(image,output/"half-alpha.bmp");}
 }
 auto empty=render(factory.Get(),*first,0);(void)empty;
 rejects(factory.Get(),moon::project::Bytes{'n','o','t',' ','z','i','p'});
 rejects(factory.Get(),moon::project::Bytes(first->begin(),first->begin()+first->size()/2));
 rejects(factory.Get(),*moon::project::encodeRecoveryProject(doc).bytes);
 require(doc.canvasPixels()==pixels&&doc.historyPosition()==history,"Thumbnail/encode changed native artwork/history");
 const auto a=render(factory.Get(),*first,64);require(doc.fillSelectionOrCanvas(0xff28cc5fu),"Second native preview fixture");const auto second=moon::project::encodeEditableProject(doc).bytes;const auto b=render(factory.Get(),*second,64);require(a.pixels!=b.pixels,"DLL returned a generic project-independent thumbnail");saveBitmap(b,output/"opaque.bmp");
 require(SUCCEEDED(factory->LockServer(TRUE)),"DLL LockServer failed");factory.Reset();require(unload()==S_FALSE,"Locked DLL reported unloadable");
 require(SUCCEEDED(get(providerId,IID_PPV_ARGS(&factory)))&&SUCCEEDED(factory->LockServer(FALSE)),"DLL UnlockServer failed");factory.Reset();require(unload()==S_OK,"Actual COM objects leaked across checks");
 std::cout<<"Actual formal DLL COM exports/factory/ownership, native save previews, sizes16/64/256, aspect/premultiplied alpha/badge, project-specific pixels and invalid/missing preview checks passed\n";
}
