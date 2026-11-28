#include "extension_image_codec.h"
#include <winrt/Windows.Security.Cryptography.h>
#include <winrt/Windows.Storage.Streams.h>
#include "include/codec/SkPngDecoder.h"
#include "include/core/SkData.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <deque>
#include <functional>
namespace moon::extension {
// Detached workers can outlive windows and static teardown.
namespace {struct ImageMemoryState{std::mutex mutex;std::condition_variable changed;std::size_t bytes=0;};ImageMemoryState& imageMemory(){static auto* state=new ImageMemoryState;return *state;}}
FormImageMemory::~FormImageMemory(){shrink(0);}
void FormImageMemory::shrink(std::size_t bytes){std::lock_guard<std::mutex> lock(imageMemory().mutex);if(bytes>bytes_)throw std::logic_error("Image memory lease cannot grow");imageMemory().bytes-=bytes_-bytes;bytes_=bytes;imageMemory().changed.notify_all();}
std::size_t formImageMemoryUsed(){std::lock_guard<std::mutex> lock(imageMemory().mutex);return imageMemory().bytes;}
std::shared_ptr<FormImageMemory> reserveFormImageMemory(std::size_t bytes,const std::shared_ptr<std::atomic<bool>>& cancelled){
 if(bytes>formImageMemoryLimit)throw std::length_error("Image exceeds global memory budget");
 std::unique_lock<std::mutex> lock(imageMemory().mutex);
 while(bytes>formImageMemoryLimit-imageMemory().bytes){if(cancelled&&cancelled->load())throw std::runtime_error("Image decode cancelled");imageMemory().changed.wait_for(lock,std::chrono::milliseconds(20));}
 if(cancelled&&cancelled->load())throw std::runtime_error("Image decode cancelled");
 auto lease=std::make_shared<FormImageMemory>(bytes);imageMemory().bytes+=bytes;return lease;
}
static FormImage decode(const std::wstring& source,const std::shared_ptr<std::atomic<bool>>& cancelled,const std::shared_ptr<FormImageMemory>& reserved={}){
 auto check=[&]{if(cancelled&&cancelled->load())throw std::runtime_error("Image decode cancelled");};check();
 const std::wstring prefix=L"data:image/png;base64,";if(source.compare(0,prefix.size(),prefix)!=0)throw std::invalid_argument("扩展表单仅支持 PNG data URL。");
 // Native working-memory admission; no disk files or network reads for previews.
 constexpr std::size_t encodedLimit=32u*1024*1024,pixelLimit=16u*1024*1024;
 if(source.size()-prefix.size()>encodedLimit)throw std::length_error("扩展表单图片超过原生内存预算。");
 // Reserve worst-case source/base64/codec copies and both CPU/upload pixel buffers
 // together before decoding. Concurrent jobs never hold a partial reservation.
 auto memory=reserved?reserved:reserveFormImageMemory(source.size()*8ull+pixelLimit*8ull,cancelled);
 const auto buffer=winrt::Windows::Security::Cryptography::CryptographicBuffer::DecodeFromBase64String(source.substr(prefix.size()));
 check();winrt::com_array<std::uint8_t> bytes;winrt::Windows::Security::Cryptography::CryptographicBuffer::CopyToByteArray(buffer,bytes);
 auto data=SkData::MakeWithCopy(bytes.data(),bytes.size());SkCodec::Result status;auto codec=SkPngDecoder::Decode(std::move(data),&status);if(!codec)throw std::invalid_argument("扩展表单 PNG 图片无效。");const auto size=codec->dimensions();if(size.width()<=0||size.height()<=0||std::uint64_t(size.width())*size.height()>pixelLimit)throw std::length_error("扩展表单图片超过原生像素预算。");
 check();FormImage image;image.width=size.width();image.height=size.height();image.pixels.resize(std::size_t(image.width)*image.height);const auto info=SkImageInfo::Make(image.width,image.height,kRGBA_8888_SkColorType,kUnpremul_SkAlphaType,nullptr);if(codec->getPixels(info,image.pixels.data(),std::size_t(image.width)*4)!=SkCodec::kSuccess)throw std::invalid_argument("扩展表单 PNG 像素无效。");check();image.memory=std::move(memory);return image;
}
FormImage decodeFormImage(const std::wstring& source){return decode(source,{});}
FormImage decodeFormImage(const std::wstring& source,const std::shared_ptr<std::atomic<bool>>& cancelled){return decode(source,cancelled);}
FormImage decodeFormImage(const std::wstring& source,const std::shared_ptr<std::atomic<bool>>& cancelled,const std::shared_ptr<FormImageMemory>& reserved){return decode(source,cancelled,reserved);}
namespace {
// The process owns two workers. No worker or queued job contains UI pointers.
// Leaked process-lifetime state avoids joining a decoder from window teardown.
struct ImageQueue {
 std::mutex mutex;std::condition_variable ready;struct Job{std::shared_ptr<std::atomic<bool>> token;std::function<void()> run,reject;};std::deque<Job> jobs;int workers=0;
 void start(){for(;workers<2;++workers)std::thread([this]{for(;;){Job job;{std::unique_lock<std::mutex> lock(mutex);ready.wait(lock,[this]{return !jobs.empty();});job=std::move(jobs.front());jobs.pop_front();}job.run();}}).detach();}
 void push(Job job){{std::lock_guard<std::mutex> lock(mutex);jobs.push_back(std::move(job));}ready.notify_one();}
 void cancel(const std::shared_ptr<std::atomic<bool>>& token){std::function<void()> reject;{std::lock_guard<std::mutex> lock(mutex);auto found=std::find_if(jobs.begin(),jobs.end(),[&](const Job& job){return job.token==token;});if(found!=jobs.end()){reject=std::move(found->reject);jobs.erase(found);}}if(reject)reject();}
};
ImageQueue& imageQueue(){static auto* queue=new ImageQueue;static std::once_flag started;std::call_once(started,[&]{queue->start();});return *queue;}
}
void FormImageTask::cancel(){if(!cancelled)return;cancelled->store(true);imageQueue().cancel(cancelled);imageMemory().changed.notify_all();}
FormImageTask startFormImage(std::wstring source){
 auto promise=std::make_shared<std::promise<FormImage>>();FormImageTask task{promise->get_future(),std::make_shared<std::atomic<bool>>(false)};auto cancelled=task.cancelled;
 imageQueue().push({cancelled,[source=std::move(source),promise,cancelled]{try{if(cancelled->load())throw std::runtime_error("Image decode cancelled");winrt::init_apartment(winrt::apartment_type::multi_threaded);struct Apartment{~Apartment(){winrt::uninit_apartment();}}apartment;promise->set_value(decode(source,cancelled));}catch(...){promise->set_exception(std::current_exception());}},[promise]{try{throw std::runtime_error("Image decode cancelled");}catch(...){promise->set_exception(std::current_exception());}}});return task;
}
FormImageTask startSpriteImage(std::wstring source,int width,int height,int count,int pixelScale){
 if(width<1||height<1||width>512||height>512||count<1||count>1024||std::uint64_t(width)*height*count>16000000||pixelScale<1||pixelScale>32)throw std::invalid_argument("Invalid sprite dimensions");
 auto promise=std::make_shared<std::promise<FormImage>>();FormImageTask task{promise->get_future(),std::make_shared<std::atomic<bool>>(false)};auto cancelled=task.cancelled;
 imageQueue().push({cancelled,[source=std::move(source),width,height,count,pixelScale,promise,cancelled]{try{winrt::init_apartment(winrt::apartment_type::multi_threaded);struct Apartment{~Apartment(){winrt::uninit_apartment();}}apartment;auto check=[&]{if(cancelled->load())throw std::runtime_error("Sprite decode cancelled");};check();if(source.size()>8u*1024u*1024u)throw std::length_error("Sprite exceeds 8 MiB");const auto render=std::size_t(width)*height*pixelScale*pixelScale*4;auto memory=reserveFormImageMemory(source.size()*8ull+16ull*1024*1024*8+render,cancelled);auto image=decode(source,cancelled,memory);if(image.width!=width||image.height!=height*count)throw std::invalid_argument("Sprite sheet dimensions do not match metadata");image.unionAlpha.resize(std::size_t(width)*height);int left=width,top=height,right=0,bottom=0;
 for(int frame=0;frame<count;++frame){check();int l=width,t=height,r=0,b=0;for(int y=0;y<height;++y)for(int x=0;x<width;++x)if(image.pixels[(std::size_t(frame)*height+y)*width+x]>>24){image.unionAlpha[std::size_t(y)*width+x]=255;l=std::min(l,x);t=std::min(t,y);r=std::max(r,x+1);b=std::max(b,y+1);}image.frames.push_back(r>l&&b>t?ImageFrameBounds{l,t,r-l,b-t}:ImageFrameBounds{});if(r>l&&b>t){left=std::min(left,l);top=std::min(top,t);right=std::max(right,r);bottom=std::max(bottom,b);}}
 image.silhouette=right>left&&bottom>top?ImageFrameBounds{left,top,right-left,bottom-top}:ImageFrameBounds{0,0,width,height};memory->shrink(image.pixels.size()*4+render+std::size_t(width)*height*5+count*sizeof(ImageFrameBounds)+2u*1024u*1024u);check();promise->set_value(std::move(image));}catch(...){promise->set_exception(std::current_exception());}},[promise]{try{throw std::runtime_error("Sprite decode cancelled");}catch(...){promise->set_exception(std::current_exception());}}});return task;
}

}
