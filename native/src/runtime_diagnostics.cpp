#include "runtime_diagnostics.h"
#include <windows.h>
#include <psapi.h>
#include <ctime>
#include <type_traits>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <fstream>
#include <iomanip>
#include <random>
#include <regex>
#include <set>
#include <sstream>
#include <stdexcept>
namespace moon::diagnostics {
namespace {
constexpr std::uint64_t maxLog=4*1024*1024,maxEvent=64*1024;constexpr std::size_t maxFiles=8;
std::mutex globalMutex;std::weak_ptr<Recorder> currentGlobal;std::atomic<std::uint64_t> sessionSequence{0};
constexpr DWORD terminateException=0xe04d5301;
constexpr std::size_t fatalPathCapacity=32768;
wchar_t fatalPath[fatalPathCapacity]{};
volatile LONG recordingFatal=0;
DWORD executableTimestamp=0;

void writeFatalLine(HANDLE file,const char* line,int length) noexcept {
 if(length<=0)return;
 DWORD written;
 WriteFile(file,line,static_cast<DWORD>(length),&written,nullptr);
}

void writeFatalAddress(HANDLE file,const char* label,DWORD64 address) noexcept {
 MEMORY_BASIC_INFORMATION memory{};
 wchar_t path[MAX_PATH]{};
 char module[MAX_PATH]="unknown";
 DWORD64 base=0;
 if(VirtualQuery(reinterpret_cast<const void*>(address),&memory,sizeof(memory))&&memory.Type==MEM_IMAGE){
  base=reinterpret_cast<DWORD64>(memory.AllocationBase);
  const auto size=GetModuleFileNameW(static_cast<HMODULE>(memory.AllocationBase),path,MAX_PATH);
  if(size&&size<MAX_PATH){
   const wchar_t* name=path;
   for(const wchar_t* p=path;*p;++p)if(*p==L'\\'||*p==L'/')name=p+1;
   if(!WideCharToMultiByte(CP_UTF8,0,name,-1,module,MAX_PATH,nullptr,nullptr))
    strcpy_s(module,"unknown");
  }
 }
 char line[512];
 if(base)writeFatalLine(file,line,_snprintf_s(line,_TRUNCATE,"%s %s+0x%llX\r\n",label,module,address-base));
 else writeFatalLine(file,line,_snprintf_s(line,_TRUNCATE,"%s 0x%llX\r\n",label,address));
}

#if defined(_M_X64)
bool unwindFatalFrame(CONTEXT* context,ULONG_PTR low,ULONG_PTR high) noexcept {
 const auto previous=context->Rsp;
 if(previous<low||previous>high-sizeof(DWORD64))return false;
 // Even valid exception contexts can point at damaged stack data.
 __try {
  DWORD64 imageBase=0,establisher=0;
  PVOID handlerData=nullptr;
  if(auto* function=RtlLookupFunctionEntry(context->Rip,&imageBase,nullptr)){
   RtlVirtualUnwind(UNW_FLAG_NHANDLER,imageBase,context->Rip,function,context,
                    &handlerData,&establisher,nullptr);
  }else{
   context->Rip=*reinterpret_cast<const DWORD64*>(previous);
   context->Rsp+=sizeof(DWORD64);
  }
 }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
 return context->Rip&&context->Rsp>=previous&&context->Rsp<=high;
}
#endif

LONG WINAPI recordFatalException(EXCEPTION_POINTERS* fault) noexcept {
 if(InterlockedCompareExchange(&recordingFatal,1,0)!=0)return EXCEPTION_CONTINUE_SEARCH;
 const auto file=CreateFileW(fatalPath,GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
 if(file==INVALID_HANDLE_VALUE)return EXCEPTION_CONTINUE_SEARCH;
 SYSTEMTIME utc{};
 GetSystemTime(&utc);
 const auto& exception=*fault->ExceptionRecord;
 char line[240];
 writeFatalLine(file,line,_snprintf_s(line,_TRUNCATE,
   "MoonSprite fatal v1\r\nutc=%04u-%02u-%02uT%02u:%02u:%02u.%03uZ\r\npid=%lu tid=%lu image_timestamp=0x%08lX exception=0x%08lX\r\n",
   unsigned(utc.wYear),unsigned(utc.wMonth),unsigned(utc.wDay),unsigned(utc.wHour),unsigned(utc.wMinute),
   unsigned(utc.wSecond),unsigned(utc.wMilliseconds),GetCurrentProcessId(),GetCurrentThreadId(),
   executableTimestamp,exception.ExceptionCode));
 if((exception.ExceptionCode==EXCEPTION_ACCESS_VIOLATION||exception.ExceptionCode==EXCEPTION_IN_PAGE_ERROR)&&exception.NumberParameters>=2){
  writeFatalLine(file,line,_snprintf_s(line,_TRUNCATE,"access=%llu address=0x%llX\r\n",
    static_cast<unsigned long long>(exception.ExceptionInformation[0]),static_cast<unsigned long long>(exception.ExceptionInformation[1])));
 }
 writeFatalAddress(file,"fault",reinterpret_cast<DWORD64>(exception.ExceptionAddress));
#if defined(_M_X64)
 auto context=*fault->ContextRecord;
 ULONG_PTR low=0,high=0;
 GetCurrentThreadStackLimits(&low,&high);
 for(int frame=0;frame<32&&context.Rip;++frame){
  writeFatalAddress(file,"frame",context.Rip);
  const auto pc=context.Rip,sp=context.Rsp;
  if(!unwindFatalFrame(&context,low,high)||(context.Rip==pc&&context.Rsp==sp))break;
 }
#endif
 FlushFileBuffers(file);
 CloseHandle(file);
 return EXCEPTION_CONTINUE_SEARCH;
}
std::string clipped(std::string s,std::size_t limit){if(s.size()<=limit)return s;while(limit&&limit<s.size()&&(static_cast<unsigned char>(s[limit])&0xc0)==0x80)--limit;s.resize(limit);return s+"...";}
std::int64_t wallMs(){return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();}
std::string timestamp(){auto ms=wallMs();std::time_t seconds=ms/1000;std::tm t{};gmtime_s(&t,&seconds);std::ostringstream out;out<<std::put_time(&t,"%Y-%m-%dT%H:%M:%S")<<'.'<<std::setw(3)<<std::setfill('0')<<ms%1000<<'Z';return out.str();}
std::string scalar(const Scalar& value){return std::visit([](const auto& item)->std::string{using T=std::decay_t<decltype(item)>;if constexpr(std::is_same_v<T,std::nullptr_t>)return "null";else if constexpr(std::is_same_v<T,bool>)return item?"true":"false";else if constexpr(std::is_same_v<T,std::string>)return jsonString(item);else if constexpr(std::is_same_v<T,double>){if(!std::isfinite(item))return "null";std::ostringstream out;out<<std::setprecision(15)<<item;return out.str();}else return std::to_string(item);},value);}
void detailField(std::string& event,const std::string& key,const Scalar& value){if(event.size()<2)return;const auto at=event.size()-2;const bool empty=at&&event[at-1]=='{';event.insert(at,std::string(empty?"":",")+jsonString(key)+":"+scalar(value));}
bool important(const std::string& kind,const std::string& name,const Detail& detail){if(kind=="error"||kind=="operation-slow"||kind=="main-thread-stall"||kind=="long-task"||name=="lag.incident"||name=="lag.attribution")return true;auto it=detail.find("outcome");return kind=="operation-end"&&it!=detail.end()&&std::get_if<std::string>(&it->second)&&std::get<std::string>(it->second)=="error";}
}
void installFatalRecorder(const std::filesystem::path& directory){
 std::error_code error;
 std::filesystem::create_directories(directory,error);
 if(error)return;
 FILETIME started{},exited{},kernel{},user{};
 if(!GetProcessTimes(GetCurrentProcess(),&started,&exited,&kernel,&user))GetSystemTimeAsFileTime(&started);
 const auto stamp=(std::uint64_t(started.dwHighDateTime)<<32)|started.dwLowDateTime;
 const auto path=directory/(L"native-fatal-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(stamp)+L".txt");
 if(path.native().size()>=fatalPathCapacity)return;
 wcscpy_s(fatalPath,path.c_str());
 const auto* image=reinterpret_cast<const BYTE*>(GetModuleHandleW(nullptr));
 const auto* dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(image);
 executableTimestamp=reinterpret_cast<const IMAGE_NT_HEADERS*>(image+dos->e_lfanew)->FileHeader.TimeDateStamp;
 ULONG stackReserve=32*1024;
 SetThreadStackGuarantee(&stackReserve);
 SetUnhandledExceptionFilter(recordFatalException);
 std::set_terminate([]{
  RaiseException(terminateException,EXCEPTION_NONCONTINUABLE,0,nullptr);
  std::abort();
 });
}
std::string jsonString(const std::string& input){std::string out="\"";const char* hex="0123456789abcdef";for(unsigned char c:input){if(c=='"'||c=='\\'){out+='\\';out+=char(c);}else if(c<32){out+="\\u00";out+=hex[c>>4];out+=hex[c&15];}else out+=char(c);}return out+'"';}
bool ownLogName(const std::string& value){static const std::regex pattern("native-session-[0-9]+-[0-9]+-[0-9]+\\.jsonl");return std::regex_match(value,pattern);}
Recorder::Recorder(std::filesystem::path directory,std::filesystem::path fallback,int mode):directory_(std::move(directory)),fallbackPath_(std::move(fallback)),mode_(std::clamp(mode,0,3)){
 std::random_device random;session_=std::to_string(wallMs())+"-"+std::to_string(GetCurrentProcessId())+"-"+std::to_string(random())+"-"+std::to_string(sessionSequence++);fileSequence_=sessionSequence.fetch_add(1)*1000000;
 try{if(std::filesystem::exists(fallbackPath_)){if(std::filesystem::file_size(fallbackPath_)>100*(maxEvent+1))throw std::runtime_error("Diagnostic fallback exceeds size limit");std::ifstream in(fallbackPath_,std::ios::binary);if(!in)throw std::runtime_error("Cannot read diagnostic fallback");std::string line;while(std::getline(in,line)){if(line.size()>maxEvent||line.empty()||line.front()!='{'||line.back()!='}')throw std::runtime_error("Invalid diagnostic fallback record");fallback_.push_back(line);if(fallback_.size()>100)fallback_.pop_front();}}}catch(const std::exception& e){error_=e.what();fallbackReadable_=false;}
 worker_=std::thread([this]{work();});
}
Recorder::~Recorder(){try{{std::lock_guard lock(mutex_);stopping_=true;flushRequested_=true;}wake_.notify_all();if(worker_.joinable())worker_.join();}catch(...){OutputDebugStringA("MoonSprite diagnostic writer shutdown failed\n");}}
int Recorder::mode()const{std::lock_guard lock(mutex_);return mode_;}
void Recorder::mode(int next){next=std::clamp(next,0,3);if(mode()==next)return;if(mode()==3)flush();{std::lock_guard lock(mutex_);mode_=next;if(next==3){lastResource_={};resourcesFailed_=false;}++generation_;pending_.clear();dropped_=0;if(!next)recent_.clear();urgent_=false;}wake_.notify_all();record("session","diagnostic.mode",{{"mode",std::string(next==0?"off":next==1?"memory":next==2?"full":"lag")}});}
void Recorder::record(const std::string& kind,const std::string& name,Detail detail)noexcept{try{std::lock_guard lock(mutex_);if(!mode_||stopping_)return;std::string fields;std::size_t count=0;for(const auto& [key,value]:detail){if(count++>=48)break;auto normalized=value;if(auto text=std::get_if<std::string>(&normalized))*text=clipped(*text,key=="stack"?4000:500);if(!fields.empty())fields+=',';fields+=jsonString(clipped(key,128))+":"+scalar(normalized);}const auto elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-origin_).count();Event event;event.important=important(kind,name,detail);event.json="{\"version\":1,\"sessionId\":"+jsonString(session_)+",\"sequence\":"+std::to_string(++sequence_)+",\"timestamp\":"+jsonString(timestamp())+",\"monotonicMs\":"+std::to_string(elapsed)+",\"kind\":"+jsonString(clipped(kind,500))+",\"name\":"+jsonString(clipped(name,500))+",\"detail\":{"+fields+"}}";if(event.json.size()>maxEvent){detailField(event.json,"oversize",true);error_="Diagnostic event exceeds64KiB";return;}recent_.push_back(event);if(recent_.size()>200)recent_.pop_front();if(mode_<2)return;if(pending_.size()>=500){if(!event.important){++dropped_;return;}auto at=std::find_if(pending_.begin(),pending_.end(),[](const Event& item){return !item.important;});if(at!=pending_.end())pending_.erase(at);else pending_.pop_front();++dropped_;}urgent_|=event.important;pending_.push_back(std::move(event));wake_.notify_one();}catch(...){OutputDebugStringA("MoonSprite diagnostic capture failed; original operation preserved\n");}}
bool Recorder::flush(std::chrono::milliseconds limit)noexcept{try{std::unique_lock lock(mutex_);flushRequested_=true;wake_.notify_one();return settled_.wait_for(lock,limit,[this]{return pending_.empty()&&!writing_;});}catch(...){return false;}}
std::string Recorder::snapshotJson(bool includeFallback)const{std::lock_guard lock(mutex_);std::set<std::string> seen;std::string out="[";auto add=[&](const std::string& row){auto sid=row.find("\"sessionId\":");auto seq=row.find("\"sequence\":");const auto key=sid!=std::string::npos&&seq!=std::string::npos?row.substr(sid,row.find(',',sid)-sid)+row.substr(seq,row.find(',',seq)-seq):row;if(!seen.insert(key).second)return;if(out.size()>1)out+=",\n";out+=row;};if(includeFallback)for(const auto& row:fallback_)add(row);for(const auto& row:recent_)add(row.json);return out+"]\n";}
std::string Recorder::lastError()const{std::lock_guard lock(mutex_);return error_;}
bool Recorder::hasFallback()const{std::lock_guard lock(mutex_);return !fallback_.empty();}
std::size_t Recorder::recentSize()const{std::lock_guard lock(mutex_);return recent_.size();}
std::size_t Recorder::pendingSize()const{std::lock_guard lock(mutex_);return pending_.size();}
void Recorder::exportSnapshot(const std::filesystem::path& path,bool fallback)const{const auto json=snapshotJson(fallback);std::ofstream out(path,std::ios::binary|std::ios::trunc);out.exceptions(std::ios::failbit|std::ios::badbit);out.write(json.data(),std::streamsize(json.size()));out.flush();}
std::shared_ptr<Recorder> global(){std::lock_guard lock(globalMutex);return currentGlobal.lock();}
void installGlobal(const std::shared_ptr<Recorder>& recorder){std::lock_guard lock(globalMutex);currentGlobal=recorder;}
void recordGlobal(const std::string& kind,const std::string& name,Detail detail)noexcept{try{if(auto recorder=global())recorder->record(kind,name,std::move(detail));}catch(...){OutputDebugStringA("Diagnostic unavailable; original error preserved\n");}}
void Recorder::retainOwnLogs(){std::vector<std::filesystem::path> files;for(const auto& item:std::filesystem::directory_iterator(directory_)){const auto status=item.symlink_status();if(std::filesystem::is_regular_file(status)&&ownLogName(item.path().filename().u8string()))files.push_back(item.path());}std::sort(files.begin(),files.end(),[this](const auto& a,const auto& b){if(a==current_)return b!=current_;if(b==current_)return false;const auto aa=std::filesystem::last_write_time(a),bb=std::filesystem::last_write_time(b);return aa!=bb?aa>bb:a.filename()>b.filename();});for(std::size_t i=maxFiles;i<files.size();++i)std::filesystem::remove(files[i]);}
void Recorder::nextFile(){std::filesystem::create_directories(directory_);current_=directory_/("native-session-"+std::to_string(wallMs())+"-"+std::to_string(GetCurrentProcessId())+"-"+std::to_string(++fileSequence_)+".jsonl");std::ofstream out(current_,std::ios::binary|std::ios::app);out.exceptions(std::ios::failbit|std::ios::badbit);currentBytes_=std::filesystem::file_size(current_);out.flush();retainOwnLogs();}
void Recorder::appendBatch(const std::vector<Event>& batch){if(current_.empty())nextFile();std::ofstream out;auto open=[&]{out.open(current_,std::ios::binary|std::ios::app);out.exceptions(std::ios::failbit|std::ios::badbit);};open();for(const auto& event:batch){if(event.json.size()>maxEvent)throw std::runtime_error("Diagnostic event exceeds64KiB");const auto bytes=event.json.size()+1;if(currentBytes_&&currentBytes_+bytes>maxLog){out.flush();out.close();nextFile();open();}out.write(event.json.data(),std::streamsize(event.json.size()));out.put('\n');currentBytes_+=bytes;}out.flush();}
void Recorder::persistFallback(const std::vector<Event>& events,const std::string& message)noexcept{try{std::string encoded;{std::lock_guard lock(mutex_);for(const auto& event:events){auto json=event.json;detailField(json,"diagnosticPersistenceError",clipped(message,500));fallback_.push_back(std::move(json));while(fallback_.size()>100)fallback_.pop_front();}for(const auto& line:fallback_)encoded+=line+'\n';}if(!fallbackReadable_)throw std::runtime_error("Existing diagnostic emergency copy unreadable; preserved without overwrite");if(!fallbackPath_.parent_path().empty())std::filesystem::create_directories(fallbackPath_.parent_path());const auto temporary=fallbackPath_.wstring()+L".pending";{std::ofstream out(temporary,std::ios::binary|std::ios::trunc);out.exceptions(std::ios::failbit|std::ios::badbit);out.write(encoded.data(),std::streamsize(encoded.size()));out.flush();}if(!MoveFileExW(temporary.c_str(),fallbackPath_.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))throw std::runtime_error("Cannot replace diagnostic emergency copy");}catch(const std::exception& e){std::lock_guard lock(mutex_);error_+="; emergency copy: "+std::string(e.what());OutputDebugStringA(error_.c_str());}catch(...){OutputDebugStringA("Diagnostic emergency copy unavailable; recent records retained in memory\n");}}

void Recorder::sampleResources()noexcept{try{PROCESS_MEMORY_COUNTERS_EX memory{};memory.cb=sizeof(memory);using Query=BOOL(WINAPI*)(HANDLE,PPROCESS_MEMORY_COUNTERS,DWORD);const auto query=reinterpret_cast<Query>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"),"K32GetProcessMemoryInfo"));FILETIME created{},exited{},kernel{},user{};if(!query||!query(GetCurrentProcess(),reinterpret_cast<PPROCESS_MEMORY_COUNTERS>(&memory),sizeof(memory))||!GetProcessTimes(GetCurrentProcess(),&created,&exited,&kernel,&user))throw std::runtime_error("Cannot sample native process resources");auto ticks=[](const FILETIME& t){ULARGE_INTEGER n{};n.LowPart=t.dwLowDateTime;n.HighPart=t.dwHighDateTime;return n.QuadPart;};const auto cpu=ticks(kernel)+ticks(user);const auto wall=std::uint64_t(wallMs());double cpuPercent=0;SYSTEM_INFO system{};GetSystemInfo(&system);if(lastCpuWall_&&wall>lastCpuWall_)cpuPercent=100.0*(cpu-lastCpu_)/10000.0/(wall-lastCpuWall_)/std::max<DWORD>(1,system.dwNumberOfProcessors);lastCpu_=cpu;lastCpuWall_=wall;MEMORYSTATUSEX global{};global.dwLength=sizeof(global);if(!GlobalMemoryStatusEx(&global))throw std::runtime_error("Cannot sample native memory status");record("operation-stage","lag.resources",{{"pid",std::int64_t(GetCurrentProcessId())},{"cpuPercent",cpuPercent},{"residentBytes",std::int64_t(memory.WorkingSetSize)},{"privateBytes",std::int64_t(memory.PrivateUsage)},{"availablePhysicalBytes",std::int64_t(global.ullAvailPhys)},{"availableCommitBytes",std::int64_t(global.ullAvailPageFile)},{"processScope",std::string("native-current-process")}});}catch(const std::exception& e){record("error","lag.resources-error",{{"message",std::string(e.what())},{"retry",std::string("re-enable-capture")}});{std::lock_guard lock(mutex_);resourcesFailed_=true;}}catch(...){OutputDebugStringA("Native resource sample failed\n");}}
void Recorder::work()noexcept{try{for(;;){std::vector<Event> batch;std::uint64_t generation=0;{std::unique_lock lock(mutex_);wake_.wait_for(lock,std::chrono::seconds(1),[this]{return stopping_||!pending_.empty()||flushRequested_;});if(!stopping_&&mode_==3&&!resourcesFailed_&&std::chrono::steady_clock::now()-lastResource_>=std::chrono::seconds(10)){lastResource_=std::chrono::steady_clock::now();lock.unlock();sampleResources();lock.lock();}if(!stopping_&&!urgent_&&!flushRequested_)wake_.wait_for(lock,std::chrono::milliseconds(250),[this]{return stopping_||urgent_||flushRequested_;});if(pending_.empty()){flushRequested_=false;settled_.notify_all();if(stopping_)break;continue;}generation=generation_;for(int i=0;i<100&&!pending_.empty();++i){batch.push_back(std::move(pending_.front()));pending_.pop_front();}if(dropped_){detailField(batch.front().json,"diagnosticWriterDroppedEvents",std::int64_t(dropped_));detailField(batch.front().json,"diagnosticWriterPendingLimit",std::int64_t(500));dropped_=0;}writing_=true;urgent_=false;}
 try{appendBatch(batch);}catch(const std::exception& e){bool keep;{std::lock_guard lock(mutex_);error_=e.what();keep=generation==generation_;}if(keep)persistFallback(batch,e.what());OutputDebugStringA((std::string("Diagnostic persistence failed: ")+e.what()+"\n").c_str());}catch(...){std::lock_guard lock(mutex_);error_="Unknown diagnostic persistence failure";}
 {std::lock_guard lock(mutex_);writing_=false;if(pending_.empty()){flushRequested_=false;settled_.notify_all();}if(stopping_&&pending_.empty())break;}std::this_thread::yield();}}
 catch(const std::exception& e){std::lock_guard lock(mutex_);error_=e.what();writing_=false;pending_.clear();settled_.notify_all();OutputDebugStringA(error_.c_str());}catch(...){OutputDebugStringA("Diagnostic writer stopped unexpectedly\n");}}
}
