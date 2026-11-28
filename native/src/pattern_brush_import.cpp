#include "pattern_brush_import.h"
#include "image_orientation.h"
#include "png_storage_decode.h"
#include "browser_raster_pixels.h"
#include "pattern_webp_import.h"
#include "image_decode.h"
#include "image_file_signature.h"
#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <cwctype>
namespace moon { namespace {
void requireImport(HRESULT value,const char* text){if(FAILED(value))throw std::runtime_error(text);}
struct ComScope {HRESULT status=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);ComScope(){if(status!=RPC_E_CHANGED_MODE)requireImport(status,"Cannot initialize image brush decoder");}~ComScope(){if(SUCCEEDED(status))CoUninitialize();}};
std::string utf8Path(const std::wstring& text){if(text.empty())return {};int size=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,text.data(),int(text.size()),nullptr,0,nullptr,nullptr);if(!size)throw std::runtime_error("Invalid image brush path");std::string result(size,0);if(!WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,text.data(),int(text.size()),result.data(),size,nullptr,nullptr))throw std::runtime_error("Cannot convert image brush path");return result;}
}
std::vector<std::uint8_t> encodePatternBrushPng(const PatternBrush& brush){
 if(brush.width<1||brush.height<1||brush.width>64||brush.height>64||brush.colors.size()!=std::size_t(brush.width)*brush.height)throw std::invalid_argument("Invalid image brush pixels");
 ComScope com;Microsoft::WRL::ComPtr<IWICImagingFactory> factory;requireImport(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory)),"Cannot create brush PNG encoder");
 Microsoft::WRL::ComPtr<IStream> stream;requireImport(CreateStreamOnHGlobal(nullptr,TRUE,&stream),"Cannot create brush PNG stream");Microsoft::WRL::ComPtr<IWICBitmapEncoder> encoder;requireImport(factory->CreateEncoder(GUID_ContainerFormatPng,nullptr,&encoder),"Cannot create brush PNG encoder");requireImport(encoder->Initialize(stream.Get(),WICBitmapEncoderNoCache),"Cannot initialize brush PNG encoder");Microsoft::WRL::ComPtr<IWICBitmapFrameEncode> frame;Microsoft::WRL::ComPtr<IPropertyBag2> properties;requireImport(encoder->CreateNewFrame(&frame,&properties),"Cannot create brush PNG frame");requireImport(frame->Initialize(properties.Get()),"Cannot initialize brush PNG frame");requireImport(frame->SetSize(brush.width,brush.height),"Cannot set brush PNG dimensions");GUID format=GUID_WICPixelFormat32bppBGRA;requireImport(frame->SetPixelFormat(&format),"Cannot set brush PNG RGBA format");if(!IsEqualGUID(format,GUID_WICPixelFormat32bppBGRA))throw std::runtime_error("Brush PNG encoder cannot preserve RGBA");auto bgra=brush.colors;for(auto& pixel:bgra)pixel=(pixel&0xff00ff00)|((pixel&255)<<16)|((pixel>>16)&255);requireImport(frame->WritePixels(brush.height,brush.width*4,UINT(brush.colors.size()*4),(BYTE*)bgra.data()),"Cannot encode brush PNG pixels");requireImport(frame->Commit(),"Cannot commit brush PNG frame");requireImport(encoder->Commit(),"Cannot commit brush PNG");STATSTG stat{};requireImport(stream->Stat(&stat,STATFLAG_NONAME),"Cannot inspect brush PNG stream");if(stat.cbSize.QuadPart>1024*1024)throw std::runtime_error("Brush PNG output too large");LARGE_INTEGER zero{};requireImport(stream->Seek(zero,STREAM_SEEK_SET,nullptr),"Cannot read brush PNG stream");std::vector<std::uint8_t> bytes(std::size_t(stat.cbSize.QuadPart));ULONG read=0;requireImport(stream->Read(bytes.data(),ULONG(bytes.size()),&read),"Cannot read encoded brush PNG");if(read!=bytes.size())throw std::runtime_error("Incomplete brush PNG output");return bytes;
}
ImportedPatternBrush importPatternBrush(const std::filesystem::path& path){
 const auto extension=imageFileExtension(path);
 if(extension!=L".png"&&extension!=L".jpg"&&extension!=L".jpeg"&&extension!=L".bmp"&&extension!=L".gif"&&extension!=L".webp")throw std::runtime_error("Unsupported image brush format");
 // brush-library-service decodes the entire GIF document before creating its
 // first-frame brush. Reuse that production decoder, including later-frame
 // validation, instead of accepting a readable first patch of a broken file.
 if(extension==L".gif"||(extension==L".png"&&hasGifFileSignature(path))){
  std::ifstream input(path,std::ios::binary);std::uint8_t header[10]{};if(input.read(reinterpret_cast<char*>(header),10)&&hasGifSignature(header,10)){const unsigned width=header[6]|(unsigned(header[7])<<8),height=header[8]|(unsigned(header[9])<<8);if(width>64||height>64)throw std::runtime_error("Image brushes must be 1..64 pixels");}
  auto document=openGifAnimation(path);const auto& pixels=document.pixels();std::vector<std::uint8_t> rgba(pixels.size()*4);std::memcpy(rgba.data(),pixels.data(),rgba.size());return {"import:"+utf8Path(path.wstring()),importedBrushName(path),createPatternBrushFromRgba(document.width(),document.height(),rgba)};
 }
 if(extension==L".webp"){auto brush=decodeWebpPatternBrush(path);auto name=importedBrushName(path);return {"import:"+utf8Path(path.wstring()),std::move(name),std::move(brush)};}
 if(extension==L".png"){std::vector<std::uint32_t> pixels;int w=0,h=0;if(readPngStorageRgba(path,pixels,w,h,64)){std::vector<std::uint8_t> rgba(pixels.size()*4);std::memcpy(rgba.data(),pixels.data(),rgba.size());auto name=importedBrushName(path);return {"import:"+utf8Path(path.wstring()),std::move(name),createPatternBrushFromRgba(w,h,rgba)};}}
 ComScope com;Microsoft::WRL::ComPtr<IWICImagingFactory> factory;requireImport(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory)),"Cannot create image brush decoder");
 Microsoft::WRL::ComPtr<IWICBitmapDecoder> decoder;requireImport(factory->CreateDecoderFromFilename(path.c_str(),nullptr,GENERIC_READ,WICDecodeMetadataCacheOnDemand,&decoder),"Cannot read image brush file");
 GUID format{};requireImport(decoder->GetContainerFormat(&format),"Cannot inspect image brush format");if(!IsEqualGUID(format,GUID_ContainerFormatPng)&&!IsEqualGUID(format,GUID_ContainerFormatJpeg)&&!IsEqualGUID(format,GUID_ContainerFormatBmp)&&!IsEqualGUID(format,GUID_ContainerFormatGif))throw std::runtime_error("Unsupported image brush container");
 UINT frames=0;requireImport(decoder->GetFrameCount(&frames),"Cannot inspect image brush frames");if(!frames || (frames!=1&&!IsEqualGUID(format,GUID_ContainerFormatGif)))throw std::runtime_error("Invalid image brush frame count");
 Microsoft::WRL::ComPtr<IWICBitmapFrameDecode> frame;requireImport(decoder->GetFrame(0,&frame),"Cannot read image brush frame");UINT width=0,height=0;requireImport(frame->GetSize(&width,&height),"Cannot inspect image brush dimensions");if(width<1||height<1||width>64||height>64)throw std::runtime_error("Image brushes must be 1..64 pixels");
 Microsoft::WRL::ComPtr<IWICFormatConverter> converter;requireImport(factory->CreateFormatConverter(&converter),"Cannot create image brush RGBA converter");requireImport(converter->Initialize(frame.Get(),GUID_WICPixelFormat32bppRGBA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom),"Cannot convert image brush to RGBA");
 UINT canvasWidth=width,canvasHeight=height,left=0,top=0;
 if(IsEqualGUID(format,GUID_ContainerFormatGif)){
  auto metadataUInt=[](IWICMetadataQueryReader* reader,const wchar_t* key)->UINT{PROPVARIANT value{};auto hr=reader->GetMetadataByName(key,&value);if(FAILED(hr))throw std::runtime_error("Invalid GIF brush metadata");UINT result=0;if(value.vt==VT_UI2)result=value.uiVal;else if(value.vt==VT_UI4)result=value.ulVal;else {PropVariantClear(&value);throw std::runtime_error("Invalid GIF brush metadata type");}PropVariantClear(&value);return result;};
  Microsoft::WRL::ComPtr<IWICMetadataQueryReader> logical,patch;requireImport(decoder->GetMetadataQueryReader(&logical),"Cannot read GIF logical screen");requireImport(frame->GetMetadataQueryReader(&patch),"Cannot read GIF first patch");canvasWidth=metadataUInt(logical.Get(),L"/logscrdesc/Width");canvasHeight=metadataUInt(logical.Get(),L"/logscrdesc/Height");left=metadataUInt(patch.Get(),L"/imgdesc/Left");top=metadataUInt(patch.Get(),L"/imgdesc/Top");if(canvasWidth<1||canvasHeight<1||canvasWidth>64||canvasHeight>64)throw std::runtime_error("Image brushes must be 1..64 pixels");
 }
 std::vector<std::uint8_t> rgba(std::size_t(width)*height*4);requireImport(converter->CopyPixels(nullptr,width*4,UINT(rgba.size()),rgba.data()),"Cannot read image brush pixels");
 if(IsEqualGUID(format,GUID_ContainerFormatGif)){std::vector<std::uint8_t> canvas(std::size_t(canvasWidth)*canvasHeight*4,0);for(UINT y=0;y<height&&top+y<canvasHeight;++y)for(UINT x=0;x<width&&left+x<canvasWidth;++x){auto source=(std::size_t(y)*width+x)*4;if(!rgba[source+3])continue;auto destination=(std::size_t(top+y)*canvasWidth+left+x)*4;std::copy_n(rgba.begin()+source,4,canvas.begin()+destination);}rgba=std::move(canvas);width=canvasWidth;height=canvasHeight;}
 if(IsEqualGUID(format,GUID_ContainerFormatJpeg)){int w=int(width),h=int(height);orientImageRgba(rgba,w,h,wicImageOrientation(frame.Get()));width=UINT(w);height=UINT(h);}
 if(extension!=L".png")browserRasterCanvasRgba(rgba,int(width),int(height));
 auto name=importedBrushName(path);
 return {"import:"+utf8Path(path.wstring()),std::move(name),createPatternBrushFromRgba(int(width),int(height),rgba)};
}
}
