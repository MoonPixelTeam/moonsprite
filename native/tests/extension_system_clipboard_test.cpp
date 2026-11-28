#include "extension_js_session.h"
#include "extension_native_services.h"
#include <windows.h>
#include <fstream>
#include <iostream>
#include <thread>
using namespace moon::extension;
using namespace winrt::Windows::Data::Json;
namespace {
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
struct PrivateClipboard {
 HWINSTA previous=GetProcessWindowStation(),station=nullptr;
 HDESK previousDesktop=GetThreadDesktop(GetCurrentThreadId()),desktop=nullptr;
 std::wstring name=L"MoonSpriteClipboardTest-"+std::to_wstring(GetCurrentProcessId());
 PrivateClipboard(){
  station=CreateWindowStationW(name.c_str(),0,WINSTA_ALL_ACCESS,nullptr);
  if(!station)throw std::runtime_error("Private window station creation failed (Windows "+std::to_string(GetLastError())+"); interactive clipboard untouched");
  if(!SetProcessWindowStation(station)){CloseWindowStation(station);station=nullptr;throw std::runtime_error("Private window station selection failed");}
  desktop=CreateDesktopW(L"clipboard",nullptr,nullptr,0,GENERIC_ALL,nullptr);
  if(!desktop||!SetThreadDesktop(desktop)){if(desktop)CloseDesktop(desktop);SetProcessWindowStation(previous);CloseWindowStation(station);station=nullptr;throw std::runtime_error("Private clipboard desktop selection failed");}
 }
 ~PrivateClipboard(){SetThreadDesktop(previousDesktop);SetProcessWindowStation(previous);if(desktop)CloseDesktop(desktop);if(station)CloseWindowStation(station);}
};
// A different process reads Windows CF_UNICODETEXT directly, without clip or
// the extension's read callback. It shares only the private test station.
int externalReader(const std::filesystem::path& expected){
 std::ifstream input(expected,std::ios::binary);check(bool(input),"Expected fixture missing");
 const std::string bytes{std::istreambuf_iterator<char>(input),{}};
 check(OpenClipboard(nullptr)!=FALSE,"External reader could not open private clipboard");
 struct Close{~Close(){CloseClipboard();}} close;
 auto handle=GetClipboardData(CF_UNICODETEXT);check(handle!=nullptr,"External reader missing Unicode text format");
 const auto text=static_cast<const wchar_t*>(GlobalLock(handle));check(text!=nullptr,"External reader could not lock text");
 std::wstring actual(text);GlobalUnlock(handle);
 check(winrt::to_string(actual)==bytes,"External process text mismatch");return 0;
}
void verifyExternal(const PrivateClipboard& station,const std::filesystem::path& expected){
 wchar_t module[32768];const auto length=GetModuleFileNameW(nullptr,module,std::size(module));check(length&&length<std::size(module),"Test module path unavailable");
 std::wstring command=L"\""+std::wstring(module,length)+L"\" --read \""+expected.wstring()+L"\"";
 std::wstring desktop=station.name+L"\\clipboard";
 STARTUPINFOW startup{};startup.cb=sizeof(startup);startup.lpDesktop=desktop.data();PROCESS_INFORMATION process{};
 check(CreateProcessW(module,command.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&startup,&process)!=FALSE,"Private external reader creation failed");
 struct Handles{PROCESS_INFORMATION value;~Handles(){CloseHandle(value.hThread);CloseHandle(value.hProcess);}} handles{process};
 if(WaitForSingleObject(process.hProcess,5000)!=WAIT_OBJECT_0){TerminateProcess(process.hProcess,124);WaitForSingleObject(process.hProcess,5000);throw std::runtime_error("Owned external reader timed out");}
 DWORD result=1;check(GetExitCodeProcess(process.hProcess,&result)&&result==0,"Private external reader failed");
}
}
int wmain(int argc,wchar_t** argv){try{
 if(argc==2&&std::wstring(argv[1])==L"--adapter-only"){
  struct Data {bool acquired=true,text=true,read=true;std::string bytes=std::string("text\0",5);bool locked(){return acquired;}bool is_convertible(clip::format){return text;}std::size_t get_data_length(clip::format){return bytes.size();}bool get_data(clip::format,char* out,std::size_t size){if(!read)return false;std::copy_n(bytes.data(),size,out);return true;}} data;
  std::string value="preserved";data.acquired=false;check(!readNativeExtensionClipboardData(data,value)&&value=="preserved","Locked read changed destination");data.acquired=true;data.text=false;check(readNativeExtensionClipboardData(data,value)&&value.empty(),"No-text read not empty");data.text=true;data.bytes.clear();value="old";check(readNativeExtensionClipboardData(data,value)&&value.empty(),"Zero bytes read");data.bytes=std::string("a\0tail",6);check(readNativeExtensionClipboardData(data,value)&&value=="a","CF text termination");data.read=false;value="old";check(!readNativeExtensionClipboardData(data,value)&&value=="old","Data failure changed destination");
  std::string written;auto writer=[&](const auto& bytes){written=bytes;return true;};check(writeNativeExtensionClipboard("",writer)&&written==std::string(1,'\0'),"Empty text needs a valid terminator");check(writeNativeExtensionClipboard("unchanged",writer)&&written=="unchanged","Nonempty text changed");check(!writeNativeExtensionClipboard("",[](const auto&){return false;}),"Writer failure falsely succeeded");
  std::cout<<"Native clipboard empty/non-text/lock/data failure adapter checks passed without opening system clipboard\n";return 0;
 }
 if(argc==3&&std::wstring(argv[1])==L"--read")return externalReader(argv[2]);
 check(argc==2,"Test-owned output directory required");
 // This must precede WinRT/VM/window creation. No interactive clipboard is
 // read, copied, cleared, restored or printed by either test process.
 PrivateClipboard station;winrt::init_apartment();
 const auto root=std::filesystem::path(argv[1])/(L"run-"+std::to_wstring(GetCurrentProcessId()));std::filesystem::create_directories(root);
 Storage storage(root/"storage.json");FileDropRouter drops;RuntimeRegistry registry;auto host=std::make_shared<SessionHost>(storage,drops,registry);
 const auto manifest=JsonObject::Parse(LR"({"schemaVersion":2,"id":"system-clipboard","name":"Clipboard","version":"1","apiVersion":"1.0.0","runtime":{"entry":"runtime.html","permissions":["clipboard"]}})");
 auto candidate=RuntimeDirectory::parseManifest(manifest,root,"system-clipboard");
 const auto services=nativeHostServices({});
 check(clip::clear(),"Private clipboard clear failed");check(services.readClipboard().empty(),"No-text clipboard should resolve empty");
 const auto custom=clip::register_format("MoonSprite-private-clipboard-fixture");
 {clip::lock data;check(data.locked()&&data.clear()&&data.set_data(custom,"owned",5),"Private non-text clipboard fixture failed");}
 check(services.readClipboard().empty(),"Non-text clipboard should resolve empty");
 const std::vector<std::wstring> cases={L"",L"MoonSprite 中文 🌙",L"LF\ntext",L"CRLF\r\ntext",std::wstring(65536,L'月')};
 RuntimeEvent project;project.type="project";project.payload="null";
 int index=0;for(const auto& text:cases){
  std::vector<std::string> lines;JsSession session(host,candidate,"en-US",{},services,{},[&](const auto& line){lines.push_back(line);});
  const auto encoded=moon::javascriptJsonUtf8(JsonValue::CreateStringValue(text).Stringify());
  session.start("<script>moonsprite.on('activate',async()=>{const value="+encoded+";await moonsprite.clipboard.writeText({text:value});if(await moonsprite.clipboard.readText()!==value)throw Error('actual system roundtrip');console.log('done');});</script>",project);
  const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
  while(lines.empty()&&std::chrono::steady_clock::now()<deadline){session.pump(std::chrono::steady_clock::now()+std::chrono::milliseconds(20));std::this_thread::yield();}
  check(lines==std::vector<std::string>{"done"},"Actual VM system clipboard roundtrip failed");session.stop();
  const auto expected=root/("expected-"+std::to_string(index++)+".txt");{std::ofstream output(expected,std::ios::binary);output<<winrt::to_string(text);check(bool(output),"Expected text fixture write failed");}
  verifyExternal(station,expected);
 }
 // Real acquisition failure must reject both methods, without changing data.
 std::promise<void> acquired,release;auto releaseFuture=release.get_future();
 auto busy=std::async(std::launch::async,[&]{check(SetThreadDesktop(station.desktop)!=FALSE,"Busy private desktop selection failed");auto window=CreateWindowExW(0,L"STATIC",L"owned-clipboard-lock",WS_POPUP,0,0,1,1,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);check(window!=nullptr,"Busy owner creation failed");if(!OpenClipboard(window)){DestroyWindow(window);throw std::runtime_error("Busy owner lock failed");}acquired.set_value();releaseFuture.wait();CloseClipboard();DestroyWindow(window);});
 if(acquired.get_future().wait_for(std::chrono::seconds(5))!=std::future_status::ready){release.set_value();busy.get();throw std::runtime_error("Private busy owner unavailable");}
 bool readFailed=false,writeFailed=false;try{services.readClipboard();}catch(...){readFailed=true;}try{services.writeClipboard(L"blocked");}catch(...){writeFailed=true;}
 release.set_value();busy.get();check(readFailed&&writeFailed,"Clipboard lock failure falsely succeeded");check(services.readClipboard()==cases.back(),"Failed clipboard write changed content");
 std::cout<<"Private Windows clipboard: no-text/non-text/empty/Unicode/LF/CRLF/64K, actual JS and external process reads, busy rejection passed; interactive clipboard untouched\n";return 0;
 }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return std::string(error.what())=="Private window station creation failed (Windows 5); interactive clipboard untouched"?77:1;}catch(const winrt::hresult_error& error){std::cerr<<winrt::to_string(error.message())<<'\n';return 1;}}
