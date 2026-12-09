#pragma once
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Web.Http.h>
#include <winrt/Windows.Web.Http.Headers.h>
#include <winrt/Windows.Web.Http.Filters.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.Security.Cryptography.h>
#include <atomic>
#include <vector>
#include <cwctype>
#include <stdexcept>
#include <memory>
#include <chrono>
#include <future>
#include <thread>
#include <array>
#include <mutex>
#include <condition_variable>
#include <deque>
#include <functional>
#include <algorithm>
#include <optional>
#include <cmath>

namespace moon::extension {
// Fetch converts string URL/body inputs to WebIDL USVString before UTF-8.
// Preserve valid pairs and replace each unpaired UTF-16 surrogate once.
inline std::wstring networkScalarString(std::wstring text){
 for(std::size_t i=0;i<text.size();++i){const auto c=text[i];if(c>=0xd800&&c<=0xdbff){if(i+1<text.size()&&text[i+1]>=0xdc00&&text[i+1]<=0xdfff)++i;else text[i]=0xfffd;}else if(c>=0xdc00&&c<=0xdfff)text[i]=0xfffd;}return text;
}
// Windows Uri already handles host/path encoding. Adapt the WHATWG absolute
// special-scheme entry spelling that it rejects (http:host and http:/host).
inline std::wstring networkUrlText(std::wstring text){
 text=networkScalarString(std::move(text));text.erase(std::remove_if(text.begin(),text.end(),[](wchar_t c){return c==L'\t'||c==L'\r'||c==L'\n';}),text.end());
 // Use code-unit predicates so embedded NUL is retained outside the trim ends.
 const auto begin=std::find_if(text.begin(),text.end(),[](wchar_t c){return c>0x20;});const auto end=std::find_if(text.rbegin(),text.rend(),[](wchar_t c){return c>0x20;}).base();text=begin<end?std::wstring(begin,end):std::wstring{};
 // Uri's underlying parser treats embedded NUL as a terminator. URL encodes
 // retained C0 controls instead, after trimming ends and removing TAB/CR/LF.
 constexpr wchar_t hex[]=L"0123456789ABCDEF";for(std::size_t i=0;i<text.size();++i)if(text[i]<=0x20||text[i]==0x7f){const auto c=text[i];const wchar_t escape[]={L'%',hex[(c>>4)&15],hex[c&15]};text.replace(i,1,escape,3);i+=2;}
 const auto colon=text.find(L':');if(colon==std::wstring::npos)return text;auto scheme=text.substr(0,colon);for(auto& c:scheme)if(c>=L'A'&&c<=L'Z')c+=L'a'-L'A';
 if(scheme==L"http"||scheme==L"https"){auto endSlashes=colon+1;while(endSlashes<text.size()&&(text[endSlashes]==L'/'||text[endSlashes]==L'\\'))++endSlashes;if(endSlashes-colon-1<2)text.replace(colon+1,endSlashes-colon-1,L"//");}return text;
}

inline void checkNetworkCancelled(const std::shared_ptr<std::atomic<bool>>& cancelled){if(cancelled&&cancelled->load())throw std::runtime_error("扩展网络请求已取消。");}
inline winrt::Windows::Data::Json::JsonArray networkBytes(const std::vector<std::uint8_t>& bytes,const std::shared_ptr<std::atomic<bool>>& cancelled){
 using namespace winrt::Windows::Data::Json;
 JsonArray data;std::array<IJsonValue,256> values{};std::size_t count=0;checkNetworkCancelled(cancelled);
 for(const auto byte:bytes){if((count++&4095)==0)checkNetworkCancelled(cancelled);auto& value=values[byte];if(!value)value=JsonValue::CreateNumberValue(byte);data.Append(value);}
 checkNetworkCancelled(cancelled);return data;
}
// Worker owns every WinRT object. Only UTF-16 JSON crosses the event-thread boundary.
// Promise futures never join on destruction; queued cancellation removes work immediately.
struct NetworkTask {
 std::shared_ptr<std::atomic<bool>> cancelled;
 std::future<std::wstring> response;
 std::wstring requestId;
 std::function<void()> removeQueued;
 void cancel(){if(cancelled)cancelled->store(true);if(removeQueued)removeQueued();}
};
namespace detail {
class NetworkQueue {
 struct Job{std::shared_ptr<std::atomic<bool>> cancelled;std::function<void()> run,reject;};
 struct State{std::mutex mutex;std::condition_variable ready;bool stopping=false;std::deque<Job> jobs;};
 std::shared_ptr<State> state_=std::make_shared<State>();
public:
 static constexpr int workerCount=3;
 NetworkQueue(){for(int i=0;i<workerCount;++i)std::thread([state=state_]{for(;;){Job job;{std::unique_lock<std::mutex> lock(state->mutex);state->ready.wait(lock,[&]{return state->stopping||!state->jobs.empty();});if(state->stopping)return;job=std::move(state->jobs.front());state->jobs.pop_front();}job.run();}}).detach();}
 ~NetworkQueue(){std::deque<Job> jobs;{std::lock_guard<std::mutex> lock(state_->mutex);state_->stopping=true;jobs.swap(state_->jobs);}state_->ready.notify_all();for(auto& job:jobs)job.reject();}
 NetworkTask submit(std::wstring identity,std::function<std::wstring(const std::shared_ptr<std::atomic<bool>>&)> work){
  auto cancelled=std::make_shared<std::atomic<bool>>(false);auto promise=std::make_shared<std::promise<std::wstring>>();auto future=promise->get_future();
  auto reject=[promise]{try{throw std::runtime_error("扩展网络请求已取消。");}catch(...){promise->set_exception(std::current_exception());}};
  auto run=[cancelled,promise,work=std::move(work)]{try{checkNetworkCancelled(cancelled);auto value=work(cancelled);checkNetworkCancelled(cancelled);promise->set_value(std::move(value));}catch(...){promise->set_exception(std::current_exception());}};
  {std::lock_guard<std::mutex> lock(state_->mutex);state_->jobs.push_back({cancelled,std::move(run),std::move(reject)});}state_->ready.notify_one();
  auto remove=[weak=std::weak_ptr<State>(state_),cancelled]{auto state=weak.lock();if(!state)return;std::function<void()> reject;{std::lock_guard<std::mutex> lock(state->mutex);const auto found=std::find_if(state->jobs.begin(),state->jobs.end(),[&](const Job& job){return job.cancelled==cancelled;});if(found==state->jobs.end())return;reject=std::move(found->reject);state->jobs.erase(found);}reject();};
  return {cancelled,std::move(future),std::move(identity),std::move(remove)};
 }
};
}
inline int networkTimeoutMilliseconds(const winrt::Windows::Data::Json::JsonObject& params){
 if(!params.HasKey(L"timeoutMs"))return 15000;
 const auto value=params.GetNamedValue(L"timeoutMs");if(value.ValueType()!=winrt::Windows::Data::Json::JsonValueType::Number)throw std::invalid_argument("Network timeout must be a number");
 const double timeout=value.GetNumber();if(!std::isfinite(timeout)||timeout<1000||timeout>60000||std::floor(timeout)!=timeout)throw std::invalid_argument("Network timeout must be 1000..60000 ms");return int(timeout);
}
inline NetworkTask startNetworkRequest(std::wstring requestId,std::wstring encodedParams){
 static detail::NetworkQueue queue;
 auto identity=requestId;const auto started=std::chrono::steady_clock::now();
 return queue.submit(std::move(identity),[requestId=std::move(requestId),encodedParams=std::move(encodedParams),started](const std::shared_ptr<std::atomic<bool>>& cancelled){
  winrt::init_apartment(winrt::apartment_type::multi_threaded);
  struct Apartment{~Apartment(){winrt::uninit_apartment();}} apartment;
  using namespace winrt::Windows::Data::Json;
  JsonObject envelope;envelope.Insert(L"type",JsonValue::CreateStringValue(L"moonsprite-extension-response"));envelope.Insert(L"requestId",JsonValue::CreateStringValue(requestId));
  try{
   checkNetworkCancelled(cancelled);
   const auto params=JsonObject::Parse(encodedParams);const auto deadline=started+std::chrono::milliseconds(networkTimeoutMilliseconds(params));if(std::chrono::steady_clock::now()>=deadline)throw std::runtime_error("扩展网络请求超时。");
   if(!params.HasKey(L"url")||params.GetNamedValue(L"url").ValueType()!=JsonValueType::String)throw std::invalid_argument("参数 url 必须是字符串。");
   winrt::Windows::Foundation::Uri uri(networkUrlText(std::wstring(params.GetNamedString(L"url"))));
   if(uri.SchemeName()!=L"http"&&uri.SchemeName()!=L"https")throw std::invalid_argument("扩展网络请求仅支持 HTTP(S)。");
   if(!uri.UserName().empty()||!uri.Password().empty())throw std::invalid_argument("扩展网络请求 URL 不能包含凭据。");
   using namespace winrt::Windows::Web::Http;using namespace winrt::Windows::Web::Http::Filters;
   HttpBaseProtocolFilter filter;filter.CookieUsageBehavior(HttpCookieUsageBehavior::NoCookies);filter.AllowUI(false);filter.AllowAutoRedirect(false);
   HttpClient client(filter);
   std::wstring method=params.HasKey(L"method")&&params.GetNamedValue(L"method").ValueType()==JsonValueType::String?std::wstring(params.GetNamedString(L"method")):std::wstring(L"GET");
   // Legacy fetch validates HTTP tokens, rejects forbidden methods, and only
   // normalizes the six standard methods (custom method casing is significant).
   const std::wstring punctuation=L"!#$%&'*+-.^_`|~";
   if(method.empty()||!std::all_of(method.begin(),method.end(),[&](wchar_t c){return (c>=L'A'&&c<=L'Z')||(c>=L'a'&&c<=L'z')||(c>=L'0'&&c<=L'9')||punctuation.find(c)!=std::wstring::npos;}))throw std::invalid_argument("扩展网络请求方法无效。");
   auto upper=method;for(auto& c:upper)if(c>=L'a'&&c<=L'z')c-=L'a'-L'A';
   if(upper==L"CONNECT"||upper==L"TRACE"||upper==L"TRACK")throw std::invalid_argument("扩展网络请求方法不受支持。");
   if(upper==L"DELETE"||upper==L"GET"||upper==L"HEAD"||upper==L"OPTIONS"||upper==L"POST"||upper==L"PUT")method=std::move(upper);
   std::optional<winrt::hstring> body;
   if(params.HasKey(L"body")&&params.GetNamedValue(L"body").ValueType()==JsonValueType::String){
    if(method==L"GET"||method==L"HEAD")throw std::invalid_argument("GET/HEAD 请求不能包含 body。");
    body=winrt::hstring(networkScalarString(std::wstring(params.GetNamedString(L"body"))));
   }
   JsonObject customHeaders;if(params.HasKey(L"headers"))customHeaders=params.GetNamedObject(L"headers");
   for(const auto& item:customHeaders){auto key=std::wstring(item.Key());for(auto& c:key)c=std::towlower(c);if(key!=L"authorization"&&key!=L"idempotency-key"&&key!=L"content-type")throw std::invalid_argument("不支持的自定义请求头。");const auto text=item.Value().GetString();if(text.size()>8192||std::wstring(text).find_first_of(L"\r\n")!=std::wstring::npos)throw std::invalid_argument("请求头无效。");}
   for(const auto& item:customHeaders){auto key=std::wstring(item.Key());for(auto& c:key)c=std::towlower(c);if(key==L"authorization"&&uri.SchemeName()!=L"https")throw std::invalid_argument("授权请求必须使用HTTPS。");}
   auto wait=[&](const auto& operation){
    while(operation.Status()==winrt::Windows::Foundation::AsyncStatus::Started){
     if(*cancelled||std::chrono::steady_clock::now()>=deadline){operation.Cancel();throw std::runtime_error(*cancelled?"扩展网络请求已取消。":"扩展网络请求超时。");}
     std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    if(*cancelled)throw std::runtime_error("扩展网络请求已取消。");
    return operation.GetResults();
   };
   HttpResponseMessage response{nullptr};
   for(unsigned redirects=0;;++redirects){
    checkNetworkCancelled(cancelled);if(std::chrono::steady_clock::now()>=deadline)throw std::runtime_error("扩展网络请求超时。");
    HttpRequestMessage request(HttpMethod(method),uri);
    if(body)request.Content(HttpStringContent(*body,winrt::Windows::Storage::Streams::UnicodeEncoding::Utf8,L"text/plain"));
    if(params.HasKey(L"file")){
     if(method!=L"POST"||uri.SchemeName()!=L"https")throw std::invalid_argument("文件上传必须使用HTTPS POST。");
     const auto file=params.GetNamedObject(L"file");const auto encoded=file.GetNamedString(L"base64");if(encoded.size()>13333336)throw std::invalid_argument("上传文件超限。");auto data=winrt::Windows::Security::Cryptography::CryptographicBuffer::DecodeFromBase64String(encoded);if(!data.Length()||data.Length()>10000000)throw std::invalid_argument("上传文件超限。");
     auto type=file.GetNamedString(L"mimeType",L"image/png");if(type!=L"image/png"&&type!=L"image/gif")throw std::invalid_argument("上传格式不支持。");
     HttpBufferContent content(data);content.Headers().ContentType(winrt::Windows::Web::Http::Headers::HttpMediaTypeHeaderValue(type));HttpMultipartFormDataContent multipart;multipart.Add(content,L"file",type==L"image/gif"?L"artwork.gif":L"artwork.png");request.Content(multipart);
    }
    for(const auto& item:customHeaders){auto key=std::wstring(item.Key());for(auto& c:key)c=std::towlower(c);if(key==L"content-type"){if(!request.Content()||params.HasKey(L"file"))throw std::invalid_argument("Content-Type与请求内容不匹配。");request.Content().Headers().ContentType(winrt::Windows::Web::Http::Headers::HttpMediaTypeHeaderValue(item.Value().GetString()));}else if(!request.Headers().TryAppendWithoutValidation(item.Key(),item.Value().GetString()))throw std::invalid_argument("请求头无效。");}
    response=wait(client.SendRequestAsync(request,HttpCompletionOption::ResponseHeadersRead));
    const auto status=unsigned(response.StatusCode());
    if((status!=301&&status!=302&&status!=303&&status!=307&&status!=308)||!response.Headers().HasKey(L"Location"))break;
    if(customHeaders.Size()||params.HasKey(L"file"))throw std::runtime_error("授权或上传请求不允许重定向。");
    if(redirects==20)throw std::runtime_error("扩展网络请求重定向次数超过限制。");
    winrt::Windows::Foundation::Uri next(uri.AbsoluteUri(),response.Headers().Lookup(L"Location"));
    if(next.SchemeName()!=L"http"&&next.SchemeName()!=L"https")throw std::invalid_argument("扩展网络请求仅支持 HTTP(S)。");
    if(!next.UserName().empty()||!next.Password().empty())throw std::invalid_argument("扩展网络请求 URL 不能包含凭据。");
    // Fetch rewrites POST on 301/302 and any non-GET/HEAD on 303. 307/308
    // replay the exact string body; all hops share one cancellation/deadline.
    if(((status==301||status==302)&&method==L"POST")||(status==303&&method!=L"GET"&&method!=L"HEAD")){method=L"GET";body.reset();}
    uri=std::move(next);response=nullptr;
   }
   const auto stream=wait(response.Content().ReadAsInputStreamAsync());
   constexpr std::size_t limit=2*1024*1024;std::vector<std::uint8_t> bytes;
   // Stream to enforce the response limit before allocating an unbounded body.
   for(;;){using namespace winrt::Windows::Storage::Streams;
    const auto chunk=wait(stream.ReadAsync(Buffer(65536),65536,InputStreamOptions::Partial));
    if(!chunk.Length())break;if(chunk.Length()>limit-bytes.size())throw std::length_error("扩展网络响应超过 2 MiB 限制。");
    const auto reader=DataReader::FromBuffer(chunk);const auto offset=bytes.size();bytes.resize(offset+chunk.Length());reader.ReadBytes(winrt::array_view<std::uint8_t>(bytes.data()+offset,bytes.data()+bytes.size()));
   }
   JsonObject result,headers;const auto status=unsigned(response.StatusCode());result.Insert(L"status",JsonValue::CreateNumberValue(status));result.Insert(L"ok",JsonValue::CreateBooleanValue(status>=200&&status<300));
   auto appendHeaders=[&](const auto& collection){for(const auto& pair:collection){std::wstring key(pair.Key());for(auto& ch:key)ch=std::towlower(ch);if(key!=L"set-cookie"&&key!=L"set-cookie2")headers.Insert(key,JsonValue::CreateStringValue(pair.Value()));}};
   appendHeaders(response.Headers());appendHeaders(response.Content().Headers());result.Insert(L"headers",headers);
   result.Insert(L"bytes",networkBytes(bytes,cancelled));
   envelope.Insert(L"ok",JsonValue::CreateBooleanValue(true));envelope.Insert(L"result",result);
  }catch(const winrt::hresult_error& e){envelope.Insert(L"ok",JsonValue::CreateBooleanValue(false));envelope.Insert(L"error",JsonValue::CreateStringValue(e.message()));}
  catch(const std::exception& e){envelope.Insert(L"ok",JsonValue::CreateBooleanValue(false));envelope.Insert(L"error",JsonValue::CreateStringValue(winrt::to_hstring(e.what())));}
  return std::wstring(envelope.Stringify());
 });

}
}
