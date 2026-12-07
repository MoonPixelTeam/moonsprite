#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include "extension_session_host.h"
#include <iostream>
#include <fstream>
using namespace moon::extension;using namespace winrt::Windows::Data::Json;
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
struct Server {
 SOCKET listener=INVALID_SOCKET;unsigned short port=0;std::thread thread;std::atomic<int> count{0};
 Server(){listener=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);sockaddr_in address{};address.sin_family=AF_INET;address.sin_addr.s_addr=htonl(INADDR_LOOPBACK);check(bind(listener,reinterpret_cast<sockaddr*>(&address),sizeof(address))==0,"bind");int length=sizeof(address);getsockname(listener,reinterpret_cast<sockaddr*>(&address),&length);port=ntohs(address.sin_port);listen(listener,8);
  thread=std::thread([this]{for(;;){auto peer=accept(listener,nullptr,nullptr);if(peer==INVALID_SOCKET)break;++count;std::string request;char buffer[4096];while(request.find("\r\n\r\n")==std::string::npos){auto n=recv(peer,buffer,sizeof(buffer),0);if(n<=0)break;request.append(buffer,n);}const auto headerEnd=request.find("\r\n\r\n");if(headerEnd==std::string::npos){closesocket(peer);continue;}
   std::string lower=request.substr(0,headerEnd);std::transform(lower.begin(),lower.end(),lower.begin(),[](unsigned char c){return char(std::tolower(c));});const auto lengthHeader=lower.find("\r\ncontent-length:");const auto expected=lengthHeader==std::string::npos?0u:std::stoul(lower.substr(lengthHeader+17));while(request.size()-headerEnd-4<expected){auto n=recv(peer,buffer,sizeof(buffer),0);if(n<=0)break;request.append(buffer,n);}
   const auto space=request.find(' '),end=request.find(' ',space+1);const auto path=request.substr(space+1,end-space-1),method=request.substr(0,space),payload=request.substr(headerEnd+4);
   std::string body="hello",extraHeaders;int status=200;
   if(request.find("/large ")!=std::string::npos)body.assign(2*1024*1024+1,'x');
   if(request.find("/exact ")!=std::string::npos)body.assign(2*1024*1024,'y');
   if(request.find("/missing ")!=std::string::npos){status=404;body="missing";}
   if(request.find("/timeout ")!=std::string::npos)std::this_thread::sleep_for(std::chrono::seconds(16));
   if(request.find("/slow ")!=std::string::npos)std::this_thread::sleep_for(std::chrono::milliseconds(300));
   if(path=="/post"||path=="/body")body=payload;
   if(path.rfind("/probe",0)==0)body=method+"|"+path+"|"+payload;
   if(path=="/body-type"){const auto from=lower.find("\r\ncontent-type:");body=from==std::string::npos?"":lower.substr(from+15,lower.find("\r\n",from+2)-from-15);while(!body.empty()&&body.front()==' ')body.erase(body.begin());}
   if(path=="/redirect-target")body=method+"|"+payload;
   if(path.rfind("/redirect/",0)==0){status=std::stoi(path.substr(10));extraHeaders="Location: /redirect-target\r\n";body.clear();}
   if(path.rfind("/chain/",0)==0){const auto left=std::stoi(path.substr(7));if(left){status=302;extraHeaders="Location: /chain/"+std::to_string(left-1)+"\r\n";body.clear();}}
   if(path=="/redirect-cookie"){status=302;extraHeaders="Location: /\r\n";body.clear();}
   if(path=="/empty"){status=204;body.clear();}
   if(request.find("/method ")!=std::string::npos)body=request.substr(0,request.find(' '));
   if(request.find("Cookie:")!=std::string::npos)body="cookie leaked";
   const auto message="HTTP/1.1 "+std::to_string(status)+" Test\r\n"+extraHeaders+"Content-Length: "+std::to_string(body.size())+"\r\nX-Test: native\r\nSet-Cookie: secret=1\r\nConnection: close\r\n\r\n"+(method=="HEAD"?std::string{}:body);
   std::size_t sent=0;while(sent<message.size()){auto n=send(peer,message.data()+sent,int(std::min<std::size_t>(65536,message.size()-sent)),0);if(n<=0)break;sent+=n;}closesocket(peer);
  }});
 }
 ~Server(){closesocket(listener);thread.join();}
};
int main(int argc,char** argv){WSADATA data;WSAStartup(MAKEWORD(2,2),&data);winrt::init_apartment(winrt::apartment_type::multi_threaded);try{
 {auto cancelled=std::make_shared<std::atomic<bool>>(false);std::vector<std::uint8_t> input(65539);for(std::size_t i=0;i<input.size();++i)input[i]=std::uint8_t(i);auto encoded=networkBytes(input,cancelled);check(encoded.Size()==input.size(),"network byte count");for(std::uint32_t i=0;i<encoded.Size();++i)check(encoded.GetNumberAt(i)==input[i],"network exact bytes");check(encoded.GetAt(0)==encoded.GetAt(256),"network repeated bytes reuse JSON scalar");encoded.SetAt(0,JsonValue::CreateNumberValue(7));check(encoded.GetNumberAt(256)==0,"network shared scalar independent array replacement");cancelled->store(true);bool rejected=false;try{networkBytes(input,cancelled);}catch(const std::runtime_error&){rejected=true;}check(rejected,"network encoding pre-cancelled");rejected=false;try{networkBytes({},cancelled);}catch(const std::runtime_error&){rejected=true;}check(rejected,"empty encoding respects cancellation");}
 // Saturate all workers deterministically; queued cancellation cannot wait
 // for an unrelated HTTP request and never invokes the canceled callback.
 {detail::NetworkQueue queue;auto release=std::make_shared<std::promise<void>>();auto gate=release->get_future().share();std::atomic<int> running{0},maximum{0},entered{0},executed{0};std::vector<NetworkTask> blockers;
  struct Release{std::shared_ptr<std::promise<void>> value;~Release(){value->set_value();}}releaseOnExit{release};
  for(int i=0;i<detail::NetworkQueue::workerCount;++i)blockers.push_back(queue.submit(L"held",[&](const auto&){const auto n=++running;int old=maximum;while(old<n&&!maximum.compare_exchange_weak(old,n)){}++entered;gate.wait();--running;return std::wstring(L"held");}));
  const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(5);while(entered!=detail::NetworkQueue::workerCount){check(std::chrono::steady_clock::now()<until,"network pool workers started");std::this_thread::yield();}
  for(int i=0;i<128;++i){auto task=queue.submit(L"cancel",[&](const auto&){++executed;return std::wstring{};});task.cancel();task.cancel();check(task.response.wait_for(std::chrono::seconds(0))==std::future_status::ready,"queued network cancellation completes immediately");bool rejected=false;try{task.response.get();}catch(const std::runtime_error&){rejected=true;}check(rejected,"queued network cancellation rejects future");}
  check(!executed&&maximum==detail::NetworkQueue::workerCount,"bounded workers and canceled callbacks absent");
  auto failure=queue.submit(L"failure",[](const auto&)->std::wstring{throw std::runtime_error("worker failure");});auto recovered=queue.submit(L"next",[](const auto&){return std::wstring(L"recovered");});
  release->set_value();releaseOnExit.value=std::make_shared<std::promise<void>>();for(auto& task:blockers)check(task.response.get()==L"held","pool held response");bool rejected=false;try{failure.response.get();}catch(const std::runtime_error&){rejected=true;}check(rejected&&recovered.response.get()==L"recovered","pool continues after worker failure");
 }
 {auto queue=std::make_unique<detail::NetworkQueue>();auto release=std::make_shared<std::promise<void>>();auto gate=release->get_future().share();std::atomic<int> entered{0};std::vector<NetworkTask> held;
  struct Release{std::shared_ptr<std::promise<void>> value;~Release(){value->set_value();}}releaseOnExit{release};
  for(int i=0;i<detail::NetworkQueue::workerCount;++i)held.push_back(queue->submit(L"shutdown",[&](const auto&){++entered;gate.wait();return std::wstring{};}));const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(5);while(entered!=detail::NetworkQueue::workerCount){check(std::chrono::steady_clock::now()<until,"shutdown workers started");std::this_thread::yield();}
  auto queued=queue->submit(L"queued",[](const auto&){return std::wstring{};});queue.reset();check(queued.response.wait_for(std::chrono::seconds(0))==std::future_status::ready,"pool shutdown rejects pending without joining running workers");bool rejected=false;try{queued.response.get();}catch(const std::runtime_error&){rejected=true;}check(rejected,"shutdown pending rejection");queued.cancel();release->set_value();releaseOnExit.value=std::make_shared<std::promise<void>>();for(auto& task:held)task.response.get();
 }
 Server server;Storage storage(std::filesystem::path(argv[1])/("network-"+std::to_string(GetCurrentProcessId())+".json"));FileDropRouter drops;RuntimeRegistry registry;SessionHost host(storage,drops,registry);
 auto session=host.open({"net",true,false},{"network"},"en-US",[](const auto&){});auto denied=host.open({"denied",true,false},{},"en-US",[](const auto&){});
 auto raw=[&](const std::string& path,const std::string& extra=""){JsonObject request,params;request.Insert(L"type",JsonValue::CreateStringValue(L"moonsprite-extension-request"));request.Insert(L"requestId",JsonValue::CreateStringValue(L"network-id"));request.Insert(L"method",JsonValue::CreateStringValue(L"network.fetch"));params.Insert(L"url",JsonValue::CreateStringValue(winrt::to_hstring("http://127.0.0.1:"+std::to_string(server.port)+path)));if(!extra.empty()){auto fields=JsonObject::Parse(winrt::to_hstring(extra));for(const auto& field:fields)params.Insert(field.Key(),field.Value());}request.Insert(L"params",params);return request;};
 auto receive=[&](const auto& token){const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(25);for(;;){auto responses=host.pollResponses(token);if(!responses.empty()){check(responses.size()==1,"response count");return responses.front();}check(std::chrono::steady_clock::now()<deadline,"response deadline");std::this_thread::sleep_for(std::chrono::milliseconds(2));}};
 auto fetch=[&](const std::string& path,const std::string& extra=""){check(!host.request(session,raw(path,extra)),"network blocked instead of deferred");return receive(session);};

 if(argc==3){
  std::ifstream input(std::filesystem::u8path(argv[2]),std::ios::binary);const std::string encoded((std::istreambuf_iterator<char>(input)),{});check(bool(input),"Network oracle missing");const auto oracle=JsonObject::Parse(winrt::to_hstring(encoded));unsigned index=0,failures=0;
  for(const auto& item:oracle.GetNamedArray(L"cases")){const auto sample=item.GetObject(),params=sample.GetNamedObject(L"params");auto url=std::wstring(params.GetNamedString(L"url"));const auto at=url.find(L"{port}");check(at!=std::wstring::npos,"Network fixture port missing");url.replace(at,6,std::to_wstring(server.port));params.Insert(L"url",JsonValue::CreateStringValue(url));const auto response=fetch("/probe",moon::javascriptJsonUtf8(params.Stringify().c_str()));if(!response.GetNamedBoolean(L"ok")){std::cerr<<"Network oracle "<<index<<": "<<winrt::to_string(response.Stringify())<<'\n';++failures;++index;continue;}const auto bytes=response.GetNamedObject(L"result").GetNamedArray(L"bytes"),expected=sample.GetNamedArray(L"expected");bool same=bytes.Size()==expected.Size();for(unsigned i=0;same&&i<bytes.Size();++i)same=bytes.GetNumberAt(i)==expected.GetNumberAt(i);if(!same){std::cerr<<"Network oracle byte mismatch "<<index<<" actual="<<winrt::to_string(bytes.Stringify())<<" expected="<<winrt::to_string(expected.Stringify())<<'\n';++failures;}++index;
  }
  check(failures==0,"Legacy network input mismatches");std::cout<<index<<" actual legacy handler HTTP URL/body byte cases passed\n";return 0;
 }
 check(!host.request(denied,raw("/"))->GetNamedBoolean(L"ok")&&server.count==0,"permission before IO");
 for(const auto& params:{R"({"headers":{"authorization":"Bearer test"}})",R"({"headers":{"AUTHORIZATION":"Bearer test"}})",R"({"headers":{"Cookie":"secret"}})",R"({"headers":{"Idempotency-Key":"bad\r\ninjected"}})",R"({"method":"POST","file":{"base64":"YQ==","mimeType":"image/png"}})"}){const auto count=server.count.load();check(!fetch("/",params).GetNamedBoolean(L"ok")&&server.count==count,"Unsafe headers/upload rejected before IO");}
 auto response=fetch("/");check(response.GetNamedBoolean(L"ok")&&response.GetNamedString(L"requestId")==L"network-id","GET envelope");auto result=response.GetNamedObject(L"result");check(result.GetNamedNumber(L"status")==200&&result.GetNamedBoolean(L"ok")&&result.GetNamedArray(L"bytes").Size()==5,"GET bytes/status");auto headers=result.GetNamedObject(L"headers");check(headers.GetNamedString(L"x-test")==L"native"&&!headers.HasKey(L"set-cookie"),"fetch response headers");
 result=fetch("/missing").GetNamedObject(L"result");check(result.GetNamedNumber(L"status")==404&&!result.GetNamedBoolean(L"ok"),"HTTP errors must return response");
 result=fetch("/post",R"({"method":"POST","body":"payload"})").GetNamedObject(L"result");check(result.GetNamedArray(L"bytes").Size()==7&&result.GetNamedArray(L"bytes").GetNumberAt(0)=='p',"POST body");
 check(!fetch("/",R"({"body":""})").GetNamedBoolean(L"ok"),"GET body rejected");check(!fetch("/",R"({"url":"file:///C:/test"})").GetNamedBoolean(L"ok"),"protocol gate");check(!fetch("/",R"({"url":5})").GetNamedBoolean(L"ok"),"url type gate");
 for(const auto& method:{"get","hEaD","connect","TRACE","tRaCk","bad method","","get\r\nX-Test: injected"}){const auto before=server.count.load();JsonObject params;params.Insert(L"method",JsonValue::CreateStringValue(winrt::to_hstring(method)));params.Insert(L"body",JsonValue::CreateStringValue(L""));check(!fetch("/",winrt::to_string(params.Stringify())).GetNamedBoolean(L"ok")&&server.count==before,"Invalid method/body reached network");}
 for(const auto& sample:{std::pair{"gEt","GET"},std::pair{"pOsT","POST"},std::pair{"pUt","PUT"},std::pair{"delete","DELETE"},std::pair{"options","OPTIONS"},std::pair{"pAtCh","pAtCh"}}){JsonObject params;params.Insert(L"method",JsonValue::CreateStringValue(winrt::to_hstring(sample.first)));const auto reply=fetch("/method",winrt::to_string(params.Stringify()));check(reply.GetNamedBoolean(L"ok"),"Valid method rejected");std::string method;for(const auto& byte:reply.GetNamedObject(L"result").GetNamedArray(L"bytes"))method+=char(byte.GetNumber());check(method==sample.second,"HTTP method normalization/custom casing");}
 result=fetch("/post",R"({"method":"post","body":"payload"})").GetNamedObject(L"result");check(result.GetNamedArray(L"bytes").Size()==7&&result.GetNamedArray(L"bytes").GetNumberAt(0)=='p',"Lowercase POST body");
 check(!fetch("/large").GetNamedBoolean(L"ok"),"response limit");check(fetch("/exact").GetNamedObject(L"result").GetNamedArray(L"bytes").Size()==2*1024*1024,"exact limit");
 auto decoded=[](const JsonObject& response){if(!response.GetNamedBoolean(L"ok"))throw std::runtime_error("Expected successful network response: "+winrt::to_string(response.Stringify()));std::string bytes;for(const auto& byte:response.GetNamedObject(L"result").GetNamedArray(L"bytes"))bytes+=char(byte.GetNumber());return bytes;};
 check(decoded(fetch("/body",R"({"method":"POST","body":"Moon🌙\u0000漢字"})"))==std::string(u8"Moon🌙\0漢字",15),"UTF8/NUL request body bytes");
 {auto contentType=decoded(fetch("/body-type",R"({"method":"POST","body":""})"));contentType.erase(std::remove(contentType.begin(),contentType.end(),' '),contentType.end());check(contentType=="text/plain;charset=utf-8",("Fetch string body content type: "+contentType).c_str());}
 {auto type=decoded(fetch("/body-type",R"({"method":"POST","body":"{}","headers":{"content-type":"application/json"}})"));check(type=="application/json","Custom content-type is case insensitive");}
 check(!fetch("/redirect/302",R"({"headers":{"Idempotency-Key":"test"}})").GetNamedBoolean(L"ok"),"Custom headers never forwarded on redirect");
 for(const int status:{301,302,303,307,308}){const auto path="/redirect/"+std::to_string(status);check(decoded(fetch(path,R"({"method":"POST","body":"payload"})"))==(status==307||status==308?"POST|payload":"GET|"),"Redirect POST method/body semantics");check(decoded(fetch(path,R"({"method":"PUT","body":"payload"})"))==(status==303?"GET|":"PUT|payload"),"Redirect PUT method/body semantics");}
 check(decoded(fetch("/chain/20"))=="hello"&&!fetch("/chain/21").GetNamedBoolean(L"ok"),"Fetch twenty redirect limit");
 check(decoded(fetch("/redirect-cookie"))=="hello","Redirect credentials omit");
 check(decoded(fetch("/",R"({"method":"HEAD"})")).empty()&&fetch("/empty").GetNamedObject(L"result").GetNamedNumber(L"status")==204,"HEAD/204 empty body");
 {const auto count=server.count.load();JsonObject params;params.Insert(L"url",JsonValue::CreateStringValue(winrt::to_hstring("http://user:pass@127.0.0.1:"+std::to_string(server.port)+"/")));check(!fetch("/",winrt::to_string(params.Stringify())).GetNamedBoolean(L"ok")&&server.count==count,"URL credentials must reject before IO");}
 const auto timeoutStart=std::chrono::steady_clock::now();check(!fetch("/timeout").GetNamedBoolean(L"ok"),"timeout failure");check(std::chrono::steady_clock::now()-timeoutStart>=std::chrono::seconds(14)&&std::chrono::steady_clock::now()-timeoutStart<std::chrono::seconds(18),"15 second timeout");
 const auto previousRequests=server.count.load();check(!host.request(session,raw("/slow")),"slow response not deferred");
 const auto arrivalDeadline=std::chrono::steady_clock::now()+std::chrono::seconds(3);while(server.count==previousRequests){check(std::chrono::steady_clock::now()<arrivalDeadline,"slow request never arrived");std::this_thread::sleep_for(std::chrono::milliseconds(2));}
 const auto before=std::chrono::steady_clock::now();host.close(session);check(std::chrono::steady_clock::now()-before<std::chrono::milliseconds(100),"close joined worker");auto replacement=host.open({"net",true,false},{"network"},"en-US",[](const auto&){});std::this_thread::sleep_for(std::chrono::milliseconds(400));check(host.pollResponses(session).empty()&&host.pollResponses(replacement).empty(),"stale response reached replacement");session=replacement;
 check(fetch("/").GetNamedObject(L"result").GetNamedArray(L"bytes").Size()==5,"cookie persisted across requests");
 auto peer=host.open({"peer",true,false},{"network"},"en-US",[](const auto&){});check(!host.request(session,raw("/"))&&!host.request(peer,raw("/missing")),"concurrent requests not deferred");check(receive(session).GetNamedObject(L"result").GetNamedNumber(L"status")==200&&receive(peer).GetNamedObject(L"result").GetNamedNumber(L"status")==404,"cross-extension response isolation");

 std::cout<<"Actual HTTP GET/POST/status/headers/2MiB/permission/session cancellation passed\n";return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}catch(const winrt::hresult_error& e){std::cerr<<winrt::to_string(e.message())<<'\n';return 1;}}
