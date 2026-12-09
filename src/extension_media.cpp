#include "extension_media.h"
#include "extension_image_codec.h"
#include "gif_import.h"
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Security.Cryptography.h>
#include <winrt/Windows.Security.Cryptography.Core.h>
#include <winrt/Windows.Storage.Streams.h>
#include "include/core/SkCanvas.h"
#include "include/core/SkData.h"
#include "include/core/SkImage.h"
#include "include/core/SkSurface.h"
#include "include/encode/SkPngEncoder.h"
#include "include/codec/SkGifDecoder.h"
#include "include/codec/SkPngDecoder.h"
#include "include/codec/SkWebpDecoder.h"
#include "include/codec/SkJpegDecoder.h"
#include "include/codec/SkBmpDecoder.h"
#include "include/codec/SkIcoDecoder.h"
#include "include/codec/SkCodecAnimation.h"
#include <algorithm>
#include <cmath>
#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>
namespace moon::extension {
namespace {
using namespace winrt::Windows::Data::Json;
using namespace winrt::Windows::Security::Cryptography;
using namespace winrt::Windows::Security::Cryptography::Core;
using winrt::Windows::Storage::Streams::IBuffer;
constexpr std::size_t dataLimit=8u*1024u*1024u;
void require(bool condition,const char* message){if(!condition)throw std::invalid_argument(message);}
std::wstring string(const JsonObject& p,const wchar_t* key){require(p.HasKey(key)&&p.GetNamedValue(key).ValueType()==JsonValueType::String,"Media parameter must be a string");return std::wstring(p.GetNamedString(key));}
int integer(const JsonObject& p,const wchar_t* key,int low,int high){require(p.HasKey(key)&&p.GetNamedValue(key).ValueType()==JsonValueType::Number,"Media parameter must be a number");const auto n=p.GetNamedNumber(key);require(std::isfinite(n)&&std::floor(n)==n&&n>=low&&n<=high,"Media integer outside supported range");return int(n);}
void check(const std::shared_ptr<std::atomic<bool>>& token){if(token->load())throw std::runtime_error("Extension media request cancelled");}
IBuffer binary(const JsonObject& p,const wchar_t* key){auto value=string(p,key);require(value.size()<=dataLimit+64,"Extension media input exceeds PNG plus authentication-tag budget");return CryptographicBuffer::DecodeFromBase64String(value);}
JsonValue encoded(const IBuffer& buffer){return JsonValue::CreateStringValue(CryptographicBuffer::EncodeToBase64String(buffer));}
IJsonValue crypto(const std::string& method,const JsonObject& p){
 if(method=="crypto.randomBytes")return encoded(CryptographicBuffer::GenerateRandom(integer(p,L"length",1,65536)));
 const auto key=binary(p,L"key"),iv=binary(p,L"iv"),data=binary(p,L"data");
 require(key.Length()==16||key.Length()==24||key.Length()==32,"AES key must contain 16, 24 or 32 bytes");
 // Existing pet packages use a 12-byte IV and WebCrypto's default 128-bit tag.
 require(iv.Length()==12,"AES-GCM IV must contain 12 bytes");
 auto algorithm=SymmetricKeyAlgorithmProvider::OpenAlgorithm(SymmetricAlgorithmNames::AesGcm());auto imported=algorithm.CreateSymmetricKey(key);
 if(method=="crypto.aesGcmEncrypt"){
  auto output=CryptographicEngine::EncryptAndAuthenticate(imported,data,iv,nullptr);
  winrt::com_array<std::uint8_t> body,tag;CryptographicBuffer::CopyToByteArray(output.EncryptedData(),body);CryptographicBuffer::CopyToByteArray(output.AuthenticationTag(),tag);
  std::vector<std::uint8_t> combined(body.begin(),body.end());combined.insert(combined.end(),tag.begin(),tag.end());return encoded(CryptographicBuffer::CreateFromByteArray(combined));
 }
 require(data.Length()>=16,"AES-GCM ciphertext lacks an authentication tag");winrt::com_array<std::uint8_t> bytes;CryptographicBuffer::CopyToByteArray(data,bytes);
 auto body=CryptographicBuffer::CreateFromByteArray(winrt::array_view<const std::uint8_t>(bytes.data(),bytes.data()+bytes.size()-16));auto tag=CryptographicBuffer::CreateFromByteArray(winrt::array_view<const std::uint8_t>(bytes.data()+bytes.size()-16,bytes.data()+bytes.size()));
 return encoded(CryptographicEngine::DecryptAndAuthenticate(imported,body,iv,tag,nullptr));
}
std::wstring png(const sk_sp<SkSurface>& surface){auto data=SkPngEncoder::Encode(nullptr,surface->makeImageSnapshot().get(),{});if(!data)throw std::runtime_error("Cannot encode extension PNG");auto buffer=CryptographicBuffer::CreateFromByteArray(winrt::array_view<const std::uint8_t>(data->bytes(),data->bytes()+data->size()));auto result=L"data:image/png;base64,"+std::wstring(CryptographicBuffer::EncodeToBase64String(buffer));require(result.size()<=dataLimit,"Converted image exceeds 8 MiB");return result;}
sk_sp<SkImage> image(const FormImage& source){auto info=SkImageInfo::Make(source.width,source.height,kRGBA_8888_SkColorType,kUnpremul_SkAlphaType);return SkImages::RasterFromPixmapCopy(SkPixmap(info,source.pixels.data(),std::size_t(source.width)*4));}
std::vector<int> indices(const JsonArray& frames,int count){require(frames.Size()<=1024,"Too many sprite frame indices");std::vector<int> result;for(const auto& value:frames){require(value.ValueType()==JsonValueType::Number,"Sprite frame index must be an integer");const auto n=value.GetNumber();require(std::isfinite(n)&&std::floor(n)==n&&n>=0&&n<count,"Sprite frame index outside image");result.push_back(int(n));}return result;}
std::wstring partSource(const JsonObject& request,const JsonObject& part){if(part.HasKey(L"src"))return string(part,L"src");require(request.HasKey(L"sources")&&request.GetNamedValue(L"sources").ValueType()==JsonValueType::Array,"Animation source table missing");auto sources=request.GetNamedArray(L"sources");require(sources.Size()>0&&sources.Size()<=32,"Expected 1 to 32 image sources");const auto index=integer(part,L"source",0,int(sources.Size())-1);require(sources.GetAt(index).ValueType()==JsonValueType::String,"Animation source must be a PNG data URL");return std::wstring(sources.GetStringAt(index));}
IJsonValue compose(const JsonObject& p,const std::shared_ptr<std::atomic<bool>>& token){
 require(p.HasKey(L"parts")&&p.GetNamedValue(L"parts").ValueType()==JsonValueType::Array,"Animation parts must be an array");auto parts=p.GetNamedArray(L"parts");require(parts.Size()>0&&parts.Size()<=32,"Expected 1 to 32 animation parts");int width=0,height=0,count=0;std::size_t sourceBudget=0;
 for(const auto& value:parts){require(value.ValueType()==JsonValueType::Object,"Animation part must be an object");auto part=value.GetObject();const auto src=partSource(p,part);require(src.size()<=dataLimit,"Image source exceeds 8 MiB");sourceBudget=std::max<std::size_t>(sourceBudget,src.size()*8ull+16ull*1024*1024*8);width=std::max(width,integer(part,L"frameWidth",1,512));height=std::max(height,integer(part,L"frameHeight",1,512));require(part.HasKey(L"frames")&&part.GetNamedValue(L"frames").ValueType()==JsonValueType::Array,"Animation frames must be an array");count+=int(part.GetNamedArray(L"frames").Size());require(count<=1024,"One sprite can contain at most 1024 frames");}
 require(count>0&&std::uint64_t(width)*height*count<=16000000,"Animation exceeds 16000000 pixels");
 // Reserve surface, encoder and PNG buffers together before any decode. Each
 // source is decoded and released in turn; never retain all source sheets.
 auto memory=reserveFormImageMemory(std::size_t(width)*height*count*12+dataLimit*4+sourceBudget,token);auto surface=SkSurfaces::Raster(SkImageInfo::MakeN32Premul(width,height*count));if(!surface)throw std::bad_alloc();auto canvas=surface->getCanvas();canvas->clear(SK_ColorTRANSPARENT);int offset=0;
 for(const auto& value:parts){check(token);auto part=value.GetObject();const int w=integer(part,L"frameWidth",1,512),h=integer(part,L"frameHeight",1,512);auto src=partSource(p,part);require(src.size()<=dataLimit,"Image source exceeds 8 MiB");auto source=decodeFormImage(src,token,memory);require(source.width==w&&source.height%h==0,"Animation frame size differs from image");auto frames=indices(part.GetNamedArray(L"frames"),source.height/h);auto sheet=image(source);for(int index:frames){check(token);canvas->drawImageRect(sheet,SkRect::MakeXYWH(0,float(index*h),float(w),float(h)),SkRect::MakeXYWH(float((width-w)/2),float(offset*height+height-h),float(w),float(h)),SkSamplingOptions(),nullptr,SkCanvas::kStrict_SrcRectConstraint);++offset;}}
 check(token);JsonObject result;result.Insert(L"src",JsonValue::CreateStringValue(png(surface)));result.Insert(L"frameWidth",JsonValue::CreateNumberValue(width));result.Insert(L"frameHeight",JsonValue::CreateNumberValue(height));result.Insert(L"frameCount",JsonValue::CreateNumberValue(count));return result;
}
IJsonValue decodeUpload(const JsonObject& p,const std::shared_ptr<std::atomic<bool>>& token){
 check(token);const auto base64=string(p,L"data");require(base64.size()<=24u*1024*1024,"Animation upload exceeds 16 MiB");auto inputMemory=reserveFormImageMemory(base64.size()*8ull,token);auto buffer=CryptographicBuffer::DecodeFromBase64String(base64);require(buffer.Length()<=16u*1024*1024,"Animation upload exceeds 16 MiB");winrt::com_array<std::uint8_t> bytes;CryptographicBuffer::CopyToByteArray(buffer,bytes);auto data=SkData::MakeWithCopy(bytes.data(),bytes.size());inputMemory.reset();SkCodec::Result status;std::unique_ptr<SkCodec> codec;
 const bool gif=bytes.size()>=6&&std::string(reinterpret_cast<const char*>(bytes.data()),3)=="GIF";
 if(gif)codec=SkGifDecoder::Decode(data,&status);
 else if(bytes.size()>=8&&bytes[0]==137&&bytes[1]==80)codec=SkPngDecoder::Decode(data,&status);
 else if(bytes.size()>=12&&std::string(reinterpret_cast<const char*>(bytes.data()),4)=="RIFF")codec=SkWebpDecoder::Decode(data,&status);
 else if(bytes.size()>=2&&bytes[0]==255&&bytes[1]==216)codec=SkJpegDecoder::Decode(data,&status);
 else if(bytes.size()>=2&&bytes[0]=='B'&&bytes[1]=='M')codec=SkBmpDecoder::Decode(data,&status);
 else if(SkIcoDecoder::IsIco(bytes.data(),bytes.size()))codec=SkIcoDecoder::Decode(data,&status);
 require(bool(codec),"Animation image cannot be decoded");const auto size=codec->dimensions();require(size.width()>0&&size.height()>0&&size.width()<=32768&&size.height()<=32768&&std::uint64_t(size.width())*size.height()<=64ull*1024*1024,"Animation source exceeds native decode budget");
 const bool animated=!p.HasKey(L"animated")||p.GetNamedBoolean(L"animated");const int count=gif&&animated?std::max(1,codec->getFrameCount()):1;require(count<=512,"单个动画最多 512 帧，请缩短素材。");const bool originalSize=p.HasKey(L"originalSize")&&p.GetNamedBoolean(L"originalSize");const double factor=originalSize?1.:std::min(1.,192./std::max(size.width(),size.height()));const int width=std::max(1,int(std::floor(size.width()*factor+.5))),height=std::max(1,int(std::floor(size.height()*factor+.5)));require(std::uint64_t(width)*height*count<=16000000,"动画尺寸或帧数无效。");
 // Admit all decoded/disposal buffers and output together, avoiding a partial
 // reservation while another image operation is waiting for the shared budget.
 auto memory=reserveFormImageMemory(std::uint64_t(size.width())*size.height()*12+std::uint64_t(width)*height*count*12+bytes.size()*4+dataLimit*4,token);check(token);
 auto details=gif?gif_import::metadata(std::vector<std::uint8_t>(bytes.begin(),bytes.end())).frames:std::vector<gif_import::Descriptor>{};auto dependencies=gif?codec->getFrameInfo():std::vector<SkCodec::FrameInfo>{};auto output=SkSurfaces::Raster(SkImageInfo::MakeN32Premul(width,height*count));if(!output)throw std::bad_alloc();auto canvas=output->getCanvas();canvas->clear(SK_ColorTRANSPARENT);JsonArray durations;FormImage decoded;decoded.width=size.width();decoded.height=size.height();decoded.pixels.resize(std::size_t(size.width())*size.height());const auto pixelInfo=SkImageInfo::Make(size.width(),size.height(),kRGBA_8888_SkColorType,kUnpremul_SkAlphaType);
 for(int index=0;index<count;++index){check(token);SkCodec::Options options;options.fFrameIndex=index;options.fPriorFrame=SkCodec::kNoFrame;options.fZeroInitialized=SkCodec::kYes_ZeroInitialized;if(index>0&&index<int(dependencies.size())&&dependencies[index].fRequiredFrame!=SkCodec::kNoFrame&&dependencies[index-1].fDisposalMethod!=SkCodecAnimation::DisposalMethod::kRestorePrevious){options.fPriorFrame=index-1;}else std::fill(decoded.pixels.begin(),decoded.pixels.end(),0);require(codec->getPixels(pixelInfo,decoded.pixels.data(),std::size_t(size.width())*4,&options)==SkCodec::kSuccess,"Animation frame pixels are incomplete");auto frame=image(decoded);canvas->drawImageRect(frame,SkRect::MakeWH(float(width),float(height)).makeOffset(0,float(index*height)),SkSamplingOptions(),nullptr);const int duration=gif&&count>1?std::clamp(index<int(details.size())?(details[index].duration?details[index].duration:100):100,40,1000):125;durations.Append(JsonValue::CreateNumberValue(duration));}

 check(token);JsonObject result;result.Insert(L"src",JsonValue::CreateStringValue(png(output)));result.Insert(L"frameWidth",JsonValue::CreateNumberValue(width));result.Insert(L"frameHeight",JsonValue::CreateNumberValue(height));result.Insert(L"frameCount",JsonValue::CreateNumberValue(count));result.Insert(L"durations",durations);return result;
}
IJsonValue images(const std::string& method,const JsonObject& p,const std::shared_ptr<std::atomic<bool>>& token){
 if(method=="images.decode")return decodeUpload(p,token);
 if(method=="images.compose")return compose(p,token);
 check(token);const auto src=string(p,L"src");require(src.size()<=dataLimit,"Image source exceeds 8 MiB");auto source=decodeFormImage(src,token);check(token);
 if(method=="images.cover"){
  const int size=integer(p,L"size",16,512);const bool contain=p.GetNamedString(L"fit",L"cover")==L"contain";
  const int side=std::min(source.width,source.height);const double scale=double(size)/(contain?std::max(source.width,source.height):side);
  auto surface=SkSurfaces::Raster(SkImageInfo::MakeN32Premul(size,size));if(!surface)throw std::bad_alloc();auto canvas=surface->getCanvas();canvas->clear(SK_ColorTRANSPARENT);
  const auto srcRect=contain?SkRect::MakeWH(float(source.width),float(source.height)):SkRect::MakeXYWH(float(source.width-side)/2,float(source.height-side)/2,float(side),float(side));
  const float width=contain?float(source.width*scale):float(size),height=contain?float(source.height*scale):float(size);
  canvas->drawImageRect(image(source),srcRect,SkRect::MakeXYWH((size-width)/2,(size-height)/2,width,height),scale<1?SkSamplingOptions(SkFilterMode::kLinear,SkMipmapMode::kLinear):SkSamplingOptions(),nullptr,SkCanvas::kStrict_SrcRectConstraint);check(token);return JsonValue::CreateStringValue(png(surface));
 }
 if(method=="images.inspect"){JsonObject result;result.Insert(L"width",JsonValue::CreateNumberValue(source.width));result.Insert(L"height",JsonValue::CreateNumberValue(source.height));return result;}
 const auto w=integer(p,L"frameWidth",1,512),h=integer(p,L"frameHeight",1,512);require(source.width==w&&source.height%h==0,"Sprite dimensions do not match its frame size");const int count=source.height/h;require(count<=1024&&std::uint64_t(source.width)*source.height<=16000000,"Sprite exceeds legacy pixel/frame limits");
 require(p.HasKey(L"frames")&&p.GetNamedValue(L"frames").ValueType()==JsonValueType::Array,"Sprite frame indices must be an array");auto frames=p.GetNamedArray(L"frames");require(frames.Size()<=1024,"Too many sprite frame indices");
 int best=-1,left=0,top=0,right=0,bottom=0;std::size_t bestCount=0;
 for(const auto& value:frames){check(token);require(value.ValueType()==JsonValueType::Number,"Sprite frame index must be an integer");const auto n=value.GetNumber();require(std::isfinite(n)&&std::floor(n)==n&&n>=0&&n<count,"Sprite frame index outside image");int l=w,t=h,r=-1,b=-1;std::size_t opaque=0;
  for(int y=0;y<h;++y)for(int x=0;x<w;++x)if(source.pixels[std::size_t(int(n)*h+y)*w+x]>>24){++opaque;l=std::min(l,x);t=std::min(t,y);r=std::max(r,x);b=std::max(b,y);}
  if(opaque>bestCount){best=int(n);bestCount=opaque;left=l;top=t;right=r+1;bottom=b+1;}
 }
 // Legacy previewSprite: most opaque IDLE frame, first tie wins, 88px content
 // in a transparent 96px box; nearest-neighbour scaling and optional mirror.
 auto surface=SkSurfaces::Raster(SkImageInfo::MakeN32Premul(96,96));if(!surface)throw std::bad_alloc();auto canvas=surface->getCanvas();canvas->clear(SK_ColorTRANSPARENT);
 if(best>=0){const double scale=std::min(88./(right-left),88./(bottom-top));const float dw=float((right-left)*scale),dh=float((bottom-top)*scale);if(p.HasKey(L"mirrored")){require(p.GetNamedValue(L"mirrored").ValueType()==JsonValueType::Boolean,"mirrored must be boolean");if(p.GetNamedBoolean(L"mirrored")){canvas->translate(96,0);canvas->scale(-1,1);}}
  canvas->drawImageRect(image(source),SkRect::MakeXYWH(float(left),float(best*h+top),float(right-left),float(bottom-top)),SkRect::MakeXYWH((96-dw)/2,(96-dh)/2,dw,dh),SkSamplingOptions(),nullptr,SkCanvas::kStrict_SrcRectConstraint);
 }
 check(token);return JsonValue::CreateStringValue(png(surface));
}
struct Queue {
 struct Job{std::function<void()> run;std::size_t weight;};std::mutex mutex;std::condition_variable ready;std::deque<Job> jobs;std::size_t bytes=0,count=0;
 Queue(){std::thread([this]{for(;;){Job job;{std::unique_lock<std::mutex> lock(mutex);ready.wait(lock,[&]{return !jobs.empty();});job=std::move(jobs.front());jobs.pop_front();}job.run();{std::lock_guard<std::mutex> lock(mutex);bytes-=job.weight;--count;}}}).detach();}
};
Queue& queue(){static auto* value=new Queue;return *value;}
}
bool mediaMethod(const std::string& method){return method=="crypto.randomBytes"||method=="crypto.aesGcmEncrypt"||method=="crypto.aesGcmDecrypt"||method=="images.cover"||method=="images.inspect"||method=="images.preview"||method=="images.compose"||method=="images.decode";}
MediaTask startMediaRequest(std::string method,std::wstring params){
 require(mediaMethod(method),"Unknown extension media method");require(params.size()<=24u*1024u*1024u,"Extension media request exceeds transport budget");auto promise=std::make_shared<std::promise<std::wstring>>();MediaTask task{promise->get_future(),std::make_shared<std::atomic<bool>>(false)};auto token=task.cancelled;const auto weight=params.size()*sizeof(wchar_t);
 auto run=[promise,token,method=std::move(method),params=std::move(params)]{try{check(token);winrt::init_apartment(winrt::apartment_type::multi_threaded);struct Apartment{~Apartment(){winrt::uninit_apartment();}}apartment;auto p=JsonObject::Parse(params);auto result=method.rfind("crypto.",0)==0?crypto(method,p):images(method,p,token);check(token);promise->set_value(std::wstring(result.Stringify()));}catch(...){promise->set_exception(std::current_exception());}};
 auto& q=queue();{std::lock_guard<std::mutex> lock(q.mutex);if(q.count>=256||weight>128u*1024u*1024u-q.bytes)throw std::length_error("Extension media queue is full");q.jobs.push_back({std::move(run),weight});q.bytes+=weight;++q.count;}q.ready.notify_one();return task;
}
}
