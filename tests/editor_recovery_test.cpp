#include "recent_project_preview.h"
#include "recovery_commit.h"
#include "project_file.h"
#include "raster_geometry.h"
#include <algorithm>
#include "editor_recovery.h"
#include "editor_recovery_discard.h"
#include "recovery_store.h"
#include "recovery_retention.h"
#include "project_manifest.h"
#include "project_import.h"
#include "project_encode.h"
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <system_error>
#include <thread>
#include <windows.h>
namespace moon {struct RasterHistoryFixture {
 static void noise(Document& d){auto state=d.timeline_.state();std::uint32_t value=0x12345678;for(auto& pixel:state.cels.front().surface->pixels){value^=value<<13;value^=value>>17;value^=value<<5;pixel=value;}d.timeline_=timeline::Timeline(std::move(state));}
 static void local(Document& d){auto state=d.timeline_.state();auto& s=*state.cels.front().surface;s.width=2;s.height=1;s.offsetX=-1;s.offsetY=2;s.storageOriginX=9;s.storageOriginY=-7;s.pixels={0x00030201,0xff123456};d.timeline_=timeline::Timeline(std::move(state));}
};}
using namespace moon;
#define CHECK(x) do{if(!(x))throw std::runtime_error(#x);}while(false)

namespace moon::project {
std::string crashCommitStage;
void commitCheckpoint(const char* stage){if(crashCommitStage==stage)ExitProcess(73);}
}
namespace {
std::wstring storeLockName(const std::filesystem::path& directory){
 HANDLE dir=CreateFileW(directory.c_str(),FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS,nullptr);CHECK(dir!=INVALID_HANDLE_VALUE);
 BY_HANDLE_FILE_INFORMATION info{};const auto ok=GetFileInformationByHandle(dir,&info);CloseHandle(dir);CHECK(ok);
 return L"Local\\MoonSprite.Recovery.v1-"+std::to_wstring(info.dwVolumeSerialNumber)+L"-"+std::to_wstring(info.nFileIndexHigh)+L"-"+std::to_wstring(info.nFileIndexLow);
}
struct Child {
 HANDLE process=nullptr;
 DWORD pid=0;
 Child(const std::wstring& exe,const std::wstring& arguments){
  auto command=L"\""+exe+L"\" "+arguments;STARTUPINFOW startup{};startup.cb=sizeof(startup);PROCESS_INFORMATION info{};
  CHECK(CreateProcessW(exe.c_str(),command.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&startup,&info));process=info.hProcess;pid=info.dwProcessId;CloseHandle(info.hThread);
 }
 Child(const Child&)=delete;Child& operator=(const Child&)=delete;
 Child(Child&& other)noexcept:process(other.process),pid(other.pid){other.process=nullptr;}
 ~Child(){if(process){if(WaitForSingleObject(process,0)==WAIT_TIMEOUT){TerminateProcess(process,91);WaitForSingleObject(process,5000);}CloseHandle(process);}}
 void completed(DWORD expected=0){CHECK(WaitForSingleObject(process,15000)==WAIT_OBJECT_0);DWORD status=0;CHECK(GetExitCodeProcess(process,&status));if(status!=expected)throw std::runtime_error("Recovery child "+std::to_string(pid)+" exited "+std::to_string(status)+"; expected "+std::to_string(expected));}
};
int storeChild(int argc,wchar_t** argv){
 if(argc==4&&std::wstring(argv[1])==L"--abandon-store"){
  HANDLE mutex=CreateMutexW(nullptr,FALSE,argv[2]);CHECK(mutex&&WaitForSingleObject(mutex,5000)==WAIT_OBJECT_0);
  HANDLE ready=OpenEventW(EVENT_MODIFY_STATE,FALSE,argv[3]);CHECK(ready&&SetEvent(ready));ExitProcess(0); // Intentionally abandon this test-owned lock.
 }
 if(argc==4&&std::wstring(argv[1])==L"--crash-commit"){
  const std::filesystem::path directory=argv[2];const std::wstring stage=argv[3];project::crashCommitStage=std::string(stage.begin(),stage.end());
  std::ifstream in(directory/"next.bin",std::ios::binary);project::Bytes bytes(std::istreambuf_iterator<char>(in),{});CHECK(!bytes.empty());project::writeRecoveryFiles(directory,{"crash","new name","1900000000000"},bytes);throw std::runtime_error("Crash checkpoint not reached");
 }
 if(argc!=5||std::wstring(argv[1])!=L"--store-child")return -1;
 const std::filesystem::path directory=argv[2];const std::wstring action=argv[4];
 HANDLE ready=OpenEventW(EVENT_MODIFY_STATE,FALSE,argv[3]);CHECK(ready&&SetEvent(ready));CloseHandle(ready);
 if(action==L"write")project::writeRecoveryFiles(directory,{"shared","child","1"},{1,2,3});
 else if(action==L"remove")project::removeOwnedRecovery(directory,"shared");
 else if(action==L"list"){const auto rows=project::listRecoveryRecords(directory);CHECK(rows.size()==1&&rows.front().name=="parent");}
 else {
  const auto worker=std::stoi(action);for(int i=0;i<8;++i){const auto name="worker-"+std::to_string(worker)+"-"+std::to_string(i);project::Bytes data(256*1024);for(std::size_t j=0;j<data.size();++j)data[j]=name[j%name.size()];project::writeRecoveryFiles(directory,{"shared",name,std::to_string(i)},data);}
 }
 return 0;
}
void storeProcesses(const std::filesystem::path& root,const std::wstring& exe){
 const auto directory=std::filesystem::absolute(root/"cross-process");std::filesystem::create_directories(directory);
 const auto mutexName=storeLockName(directory);HANDLE mutex=CreateMutexW(nullptr,FALSE,mutexName.c_str());CHECK(mutex);
 struct Close {HANDLE value;~Close(){CloseHandle(value);}} closeMutex{mutex};
 const auto eventName=L"Local\\MoonSprite.Recovery.Test-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64());
 HANDLE ready=CreateEventW(nullptr,TRUE,FALSE,eventName.c_str());CHECK(ready);Close closeEvent{ready};
 auto arguments=[&](const wchar_t* action){return L"--store-child \""+(directory/L".").wstring()+L"\" \""+eventName+L"\" "+action;};
 // Hold the exact production directory lock; each independent API must wait.
 for(const auto action:{L"write",L"remove",L"list"}){
  project::writeRecoveryFiles(directory,{"shared","parent","0"},{4,5,6});CHECK(WaitForSingleObject(mutex,5000)==WAIT_OBJECT_0);ResetEvent(ready);
  Child child(exe,arguments(action));CHECK(WaitForSingleObject(ready,5000)==WAIT_OBJECT_0);
  const auto blocked=WaitForSingleObject(child.process,120);ReleaseMutex(mutex);CHECK(blocked==WAIT_TIMEOUT);child.completed();
 }
 // Separate directories are independent, even while the original lock is held.
 CHECK(WaitForSingleObject(mutex,5000)==WAIT_OBJECT_0);auto independent=std::async(std::launch::async,[&]{project::writeRecoveryFiles(root/"independent-root",{"other","other","1"},{7});});const auto independentStatus=independent.wait_for(std::chrono::seconds(2));ReleaseMutex(mutex);independent.get();CHECK(independentStatus==std::future_status::ready);
 // Exiting process abandons ownership. Keep our handle alive so the next real
 // production operation observes WAIT_ABANDONED instead of a newly created lock.
 ResetEvent(ready);{Child child(exe,L"--abandon-store \""+mutexName+L"\" \""+eventName+L"\"");CHECK(WaitForSingleObject(ready,5000)==WAIT_OBJECT_0);child.completed();}
 project::writeRecoveryFiles(directory,{"shared","after-abandon","1"},{8,9});
 std::vector<Child> children;for(int i=0;i<4;++i)children.emplace_back(exe,arguments(std::to_wstring(i).c_str()));for(auto& child:children)child.completed();
 const auto rows=project::listRecoveryRecords(directory);CHECK(rows.size()==1);std::ifstream input(directory/"shared.moonsprite",std::ios::binary);project::Bytes data(std::istreambuf_iterator<char>(input),{});CHECK(data.size()==256*1024);for(std::size_t i=0;i<data.size();++i)CHECK(data[i]==rows.front().name[i%rows.front().name.size()]);
 // Old PID-only crash leftovers never block retry and must remain untouched.
 const auto leftover=directory/(L"retry.moonsprite."+std::to_wstring(GetCurrentProcessId())+L".tmp");{std::ofstream file(leftover,std::ios::binary);file<<"user evidence";}
 project::writeRecoveryFiles(directory,{"retry","retry","2"},{3,2,1});std::ifstream old(leftover,std::ios::binary);CHECK(std::string(std::istreambuf_iterator<char>(old),{})=="user evidence");
 // Actual sharing violation must keep the old committed pair and release the
 // process lock. Retrying after releasing the file uses a new private temp.
 HANDLE locked=CreateFileW((directory/"retry.moonsprite").c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);CHECK(locked!=INVALID_HANDLE_VALUE);
 bool rejected=false;try{project::writeRecoveryFiles(directory,{"retry","replacement","3"},{9,8,7});}catch(const std::exception&){rejected=true;}CloseHandle(locked);CHECK(rejected);
 const auto failed=project::listRecoveryRecords(directory);CHECK(std::any_of(failed.begin(),failed.end(),[](const auto& row){return row.id=="retry"&&row.name=="retry";}));
 {std::ifstream file(directory/"retry.moonsprite",std::ios::binary);CHECK(project::Bytes(std::istreambuf_iterator<char>(file),{})==project::Bytes({3,2,1}));}
 project::writeRecoveryFiles(directory,{"retry","replacement","3"},{9,8,7});const auto retried=project::listRecoveryRecords(directory);CHECK(std::any_of(retried.begin(),retried.end(),[](const auto& row){return row.id=="retry"&&row.name=="replacement";}));
 for(const auto& file:std::filesystem::directory_iterator(directory))if(file.path().extension()==L".tmp")CHECK(file.path()==leftover);
 std::cout<<"Cross-process write/delete/list serialization, independent roots, abandoned lock,32 paired commits and stale-temp retry passed\n";
 }
// Real Windows sharing failures at every public-file commit boundary. Keep
// a new descriptor after payload failure, and a matching new payload after
// metadata failure: discovery must apply the existing CRC protocol.
void storeCommitFailures(const std::filesystem::path& root){
 auto read=[](const auto& path){std::ifstream file(path,std::ios::binary);return project::Bytes(std::istreambuf_iterator<char>(file),{});};
 for(const auto& stage:std::vector<std::pair<std::string,std::wstring>>{{"descriptor",L".recovery-pending"},{"payload",L".moonsprite"},{"metadata",L".json"}}){
  const auto directory=std::filesystem::absolute(root/std::filesystem::u8path("提交失败-"+stage.first));std::filesystem::create_directories(directory);
  const project::Bytes old{1,2,3},next{7,8,9};project::writeRecoveryFiles(directory,{"case","before","1"},old);
  const auto target=directory/(L"case"+stage.second);
  if(stage.first=="descriptor"){std::ofstream file(target,std::ios::binary);file<<"unrelated descriptor evidence";}
  const auto lockedBytes=read(target);const auto oldMetadata=read(directory/"case.json");
  HANDLE handle=CreateFileW(target.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);CHECK(handle!=INVALID_HANDLE_VALUE);
  struct Close {HANDLE value;~Close(){if(value!=INVALID_HANDLE_VALUE)CloseHandle(value);}} lock{handle};
  std::string error;try{project::writeRecoveryFiles(directory,{"case","after","2"},next);}catch(const std::exception& failure){error=failure.what();}
  CHECK(error.find("Cannot commit recovery (Windows ")==0);
  CHECK(error.find("Windows 5)")!=std::string::npos||error.find("Windows 32)")!=std::string::npos);
  CHECK(error.find("stage="+stage.first+";")!=std::string::npos&&error.find("target="+target.u8string()+";")!=std::string::npos&&error.find("temporary="+target.u8string()+".")!=std::string::npos&&error.find("pid="+std::to_string(GetCurrentProcessId()))!=std::string::npos);
  CHECK(read(target)==lockedBytes&&read(directory/"case.json")==oldMetadata);
  const auto payload=read(directory/"case.moonsprite");CHECK(payload==(stage.first=="metadata"?next:old));
  const auto rows=project::listRecoveryRecords(directory);CHECK(rows.size()==1&&rows.front().name==(stage.first=="metadata"?"after":"before"));
  for(const auto& file:std::filesystem::directory_iterator(directory))CHECK(file.path().extension()!=L".tmp");
  // Release only our fixture handle. Production must already have released its
  // directory lock and kept enough on-disk context for an explicit retry.
  CloseHandle(lock.value);lock.value=INVALID_HANDLE_VALUE;
  project::writeRecoveryFiles(directory,{"case","after","2"},next);
  CHECK(read(directory/"case.moonsprite")==next&&!std::filesystem::exists(directory/"case.recovery-pending"));
  const auto retried=project::listRecoveryRecords(directory);CHECK(retried.size()==1&&retried.front().name=="after");
  project::removeOwnedRecovery(directory,"case");CHECK(project::listRecoveryRecords(directory).empty());
 }
 std::cout<<"Descriptor/payload/metadata real commit rejection: UTF-8 target/stage/OS error, preserved locked bytes, CRC discovery and explicit retry passed\n";
}
void storeCrashes(const std::filesystem::path& root,const std::wstring& exe){
 auto read=[](const std::filesystem::path& path){std::ifstream file(path,std::ios::binary);return project::Bytes(std::istreambuf_iterator<char>(file),{});};
 auto write=[](const std::filesystem::path& path,const project::Bytes& bytes){std::ofstream file(path,std::ios::binary);file.write(reinterpret_cast<const char*>(bytes.data()),std::streamsize(bytes.size()));CHECK(bool(file));};
 Document before(3,2),after(3,2);before.beginStroke({0,0},0xff0000ff);before.commitStroke();after.beginStroke({2,1},0xff00ff00);after.commitStroke();const auto oldBytes=project::encodeRecoveryProject(before).bytes,newBytes=project::encodeRecoveryProject(after).bytes;
 for(const auto stage:{L"descriptor",L"payload",L"metadata"})for(const bool existing:{false,true}){
  const auto directory=std::filesystem::absolute(root/(std::wstring(stage)+(existing?L"-existing":L"-new")));std::filesystem::create_directories(directory);
  if(existing)project::writeRecoveryFiles(directory,{"crash","old name","1700000000000"},*oldBytes);write(directory/"next.bin",*newBytes);
  {Child child(exe,L"--crash-commit \""+directory.wstring()+L"\" "+stage);child.completed(73);}
  const auto descriptor=read(directory/"crash.recovery-pending");CHECK(!descriptor.empty());const auto rows=project::listRecoveryRecords(directory);CHECK(read(directory/"crash.recovery-pending")==descriptor);
  if(std::wstring(stage)==L"descriptor"){
   CHECK(rows.size()==(existing?1:0));if(existing)CHECK(rows.front().name=="old name"&&read(directory/"crash.moonsprite")==*oldBytes);CHECK(!project::readPendingRecoveryRecord(directory/"crash.moonsprite","crash"));
  }else{
   CHECK(rows.size()==1&&rows.front().name=="new name"&&rows.front().updatedAt=="1900000000000");CHECK(read(directory/"crash.moonsprite")==*newBytes);
   const auto imported=project::prepareEditableImport(project::readProjectManifest(std::make_shared<const project::Bytes>(read(directory/"crash.moonsprite"))));CHECK(imported.timeline.cels[0].surface->pixels[5]==0xff00ff00);
   CHECK(project::readPendingRecoveryRecord(directory/"crash.moonsprite","crash")->name=="new name");
   auto invalid=descriptor;invalid[16]^=1;write(directory/"crash.recovery-pending",invalid);CHECK(!project::readPendingRecoveryRecord(directory/"crash.moonsprite","crash"));CHECK(read(directory/"crash.recovery-pending")==invalid);write(directory/"crash.recovery-pending",descriptor);
  }
  if(existing&&std::wstring(stage)==L"payload"){
   // A second crash before the next payload must not erase the first crash's
   // only matching new description. Replay reconciles it before replacing it.
   write(directory/"next.bin",*oldBytes);{Child child(exe,L"--crash-commit \""+directory.wstring()+L"\" descriptor");child.completed(73);}
   const auto again=project::listRecoveryRecords(directory);CHECK(again.size()==1&&again.front().name=="new name"&&read(directory/"crash.moonsprite")==*newBytes);CHECK(!project::readPendingRecoveryRecord(directory/"crash.moonsprite","crash"));
   const auto metadata=read(directory/"crash.json");CHECK(project::decodeRecoveryRecord(std::string(metadata.begin(),metadata.end())).name=="new name");
  }
  project::writeRecoveryFiles(directory,{"crash","retry","2000000000000"},*newBytes);CHECK(!std::filesystem::exists(directory/"crash.recovery-pending"));CHECK(project::listRecoveryRecords(directory).front().name=="retry");project::removeOwnedRecovery(directory,"crash");CHECK(project::listRecoveryRecords(directory).empty());
 }
 std::cout<<"Six real process exits at descriptor/payload/metadata commits, byte-preserving discovery, mismatch rejection, reopen/retry/discard passed\n";

}
void storeTemporaryCrashes(const std::filesystem::path& root,const std::wstring& exe){
 auto read=[](const std::filesystem::path& path){std::ifstream file(path,std::ios::binary);return project::Bytes(std::istreambuf_iterator<char>(file),{});};
 auto write=[](const std::filesystem::path& path,const project::Bytes& bytes){std::ofstream file(path,std::ios::binary);file.write(reinterpret_cast<const char*>(bytes.data()),std::streamsize(bytes.size()));CHECK(bool(file));};
 Document before(3,2),after(768,512);before.beginStroke({0,0},0xff0000ff);before.commitStroke();RasterHistoryFixture::noise(after);const auto oldBytes=project::encodeRecoveryProject(before).bytes,newBytes=project::encodeRecoveryProject(after).bytes;CHECK(newBytes->size()>1024*1024);
 const auto expectedPath=root/"expected-preview"/"new.moonsprite";std::filesystem::create_directories(expectedPath.parent_path());write(expectedPath,*newBytes);const auto expectedPreview=recent::readPreview({expectedPath.u8string(),0,false},{},[]{return false;});
 for(const auto stage:{L"payload-partial",L"payload-temp"})for(const bool existing:{false,true}){
  const auto directory=std::filesystem::absolute(root/(std::wstring(stage)+(existing?L"-existing":L"-new")));std::filesystem::create_directories(directory);const auto logical=directory/"crash.moonsprite";
  if(existing)project::writeRecoveryFiles(directory,{"crash","old name","1700000000000"},*oldBytes);write(directory/"next.bin",*newBytes);
  {Child child(exe,L"--crash-commit \""+directory.wstring()+L"\" "+stage);child.completed(73);}
  std::filesystem::path temporary;for(const auto& file:std::filesystem::directory_iterator(directory))if(file.path().extension()==L".tmp")temporary=file.path();CHECK(!temporary.empty());
  const auto originalTemp=read(temporary),descriptor=read(directory/"crash.recovery-pending");const bool complete=std::wstring(stage)==L"payload-temp";
  CHECK(complete?originalTemp==*newBytes:originalTemp.size()==1024*1024);CHECK(existing?read(logical)==*oldBytes:!std::filesystem::exists(logical));
  auto wrong=*newBytes;wrong[0]^=1;const auto unrelated=directory/"crash.moonsprite.9.9.9.tmp",oldPid=directory/"crash.moonsprite.99.tmp",other=directory/"crash-extra.moonsprite.1.2.3.tmp",malformed=directory/"crash.moonsprite.a.2.3.tmp";
  write(unrelated,wrong);write(oldPid,*newBytes);write(other,*newBytes);write(malformed,*newBytes);
  auto rows=project::listRecoveryRecords(directory);CHECK(rows.size()==(complete||existing?1:0));const auto resolved=project::resolveRecoveryPayload(directory,"crash");CHECK(resolved==(complete?temporary:logical));CHECK(read(temporary)==originalTemp&&read(directory/"crash.recovery-pending")==descriptor);
  if(complete){
   CHECK(rows.front().name=="new name"&&project::readPendingRecoveryRecord(resolved,"crash")->name=="new name");auto imported=project::prepareEditableImport(project::readProjectManifest(std::make_shared<const project::Bytes>(read(resolved))));CHECK(imported.width==768&&imported.height==512);
   recent::Project record{logical.u8string(),0,false,std::string("recovery\0",9)+"crash"};const auto preview=recent::readPreview(record,{},[]{return false;});CHECK(preview.pixels==expectedPreview.pixels&&preview.width==768&&preview.height==512);
   HANDLE locked=CreateFileW(temporary.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);CHECK(locked!=INVALID_HANDLE_VALUE);bool deleteFailed=false,writeFailed=false;
   try{project::removeOwnedRecovery(directory,"crash");}catch(const std::exception&){deleteFailed=true;}try{project::writeRecoveryFiles(directory,{"crash","retry","2000000000000"},*newBytes);}catch(const std::exception&){writeFailed=true;}CloseHandle(locked);CHECK(deleteFailed&&writeFailed&&read(temporary)==originalTemp&&read(directory/"crash.recovery-pending")==descriptor);
   if(existing){
    write(directory/"next.bin",*oldBytes);{Child child(exe,L"--crash-commit \""+directory.wstring()+L"\" descriptor");child.completed(73);}
    CHECK(!std::filesystem::exists(temporary)&&read(logical)==*newBytes&&project::listRecoveryRecords(directory).front().name=="new name");
    project::writeRecoveryFiles(directory,{"crash","retry","2000000000000"},*newBytes);CHECK(project::resolveRecoveryPayload(directory,"crash")==logical&&!std::filesystem::exists(directory/"crash.recovery-pending"));
   }
  }else if(existing)CHECK(rows.front().name=="old name");
  project::removeOwnedRecovery(directory,"crash");CHECK(project::listRecoveryRecords(directory).empty());CHECK(complete?!std::filesystem::exists(temporary):read(temporary)==originalTemp);
  CHECK(read(unrelated)==wrong&&read(oldPid)==*newBytes&&read(other)==*newBytes&&read(malformed)==*newBytes);
 }
 std::cout<<"Four partial/full-temp process exits, read-only discovery/preview, locked retry/discard, repeated-exit preservation and unrelated evidence passed\n";
}
}


void retentionCheck(const std::filesystem::path& root){
 constexpr std::uint64_t now=1800000000000ULL,day=86400000ULL;
 for(const auto& text:{"1700000000","1700000000000","1700000000000000","1700000000000000000"," +001700000000 "})CHECK(project::recoveryRetentionTimestamp(text)==1700000000000ULL);
 CHECK(project::recoveryRetentionTimestamp("\xc2\xa0+1700000000\xe3\x80\x80")==1700000000000ULL);
 CHECK(project::recoveryRetentionTimestamp("0")==0&&project::recoveryRetentionTimestamp("99999999999")==99999999999000ULL&&project::recoveryRetentionTimestamp("100000000000")==100000000000ULL);
 CHECK(project::recoveryRetentionTimestamp("340282366920938463463374607431768211455")==UINT64_MAX);
 for(const auto& text:{"","-1","1.5","1e3","0x10","2023-11-14","340282366920938463463374607431768211456"})CHECK(!project::recoveryRetentionTimestamp(text));
 Document document(2,2);document.beginStroke({0,0},0xff123456);document.commitStroke();const auto bytes=project::encodeRecoveryProject(document).bytes;
 const auto directory=root/"retention";
 auto write=[&](const std::string& id,std::uint64_t stamp){project::writeRecoveryFiles(directory,{id,id,std::to_string(stamp)},*bytes);};
 write("expired",now-8*day);write("recent",now-6*day);write("boundary",now-7*day);write("one-ms-old",now-7*day-1);write("future",now+day);
 write("seconds",(now-8*day)/1000);write("micros",(now-8*day)*1000);write("nanos",(now-8*day)*1000000);
 write("badtime",now);{std::ofstream file(directory/"badtime.json");file<<"bad JSON";}
 auto mtime=[&](const auto& path,std::uint64_t stamp){HANDLE h=CreateFileW(path.c_str(),FILE_WRITE_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,0,nullptr);CHECK(h!=INVALID_HANDLE_VALUE);const auto ticks=stamp*10000+116444736000000000ULL;FILETIME ft{DWORD(ticks),DWORD(ticks>>32)};const bool ok=SetFileTime(h,nullptr,nullptr,&ft)!=0;CloseHandle(h);CHECK(ok);};
 mtime(directory/"badtime.json",now-8*day);
 {std::ofstream file(directory/"orphan.moonsprite");file<<"preserved orphan";}mtime(directory/"orphan.moonsprite",now-100*day);
 {std::ofstream file(directory/"unmatched.moonsprite.1.2.3.tmp");file<<"preserved unmatched temp";}
 // A matching recent pending commit must beat the old public JSON timestamp.
 auto pending=[&](const std::string& id,const std::string& stamp,bool temporary){
  write(id,now-9*day);const auto json=project::encodeRecoveryRecord({id,"pending",stamp});
  project::Bytes descriptor{'M','S','R','E','C','0','1','\n'};const auto size=std::uint64_t(bytes->size());for(int i=0;i<8;++i)descriptor.push_back(std::uint8_t(size>>(8*i)));
  std::uint32_t crc=~0u;for(auto byte:*bytes){crc^=byte;for(int bit=0;bit<8;++bit)crc=(crc>>1)^(0xedb88320u&(0u-(crc&1u)));}crc=~crc;for(int i=0;i<4;++i)descriptor.push_back(std::uint8_t(crc>>(8*i)));descriptor.insert(descriptor.end(),json.begin(),json.end());
  {std::ofstream file(directory/(id+".recovery-pending"),std::ios::binary);file.write(reinterpret_cast<const char*>(descriptor.data()),std::streamsize(descriptor.size()));}
  if(temporary)std::filesystem::rename(directory/(id+".moonsprite"),directory/(id+".moonsprite.1.2.3.tmp"));
 };
 pending("pending-recent",std::to_string(now),true);pending("pending-expired",std::to_string(now-8*day),true);
 pending("pending-invalid","invalid",true);mtime(directory/"pending-invalid.moonsprite.1.2.3.tmp",now);mtime(directory/"pending-invalid.json",now-10*day);
 const auto rows=project::listRetainedRecoveryRecords(directory,7,now);
 for(const auto id:{"expired","one-ms-old","seconds","micros","nanos","badtime","pending-expired"})CHECK(!std::filesystem::exists(directory/(std::string(id)+".json"))&&!std::filesystem::exists(directory/(std::string(id)+".moonsprite")));
 for(const auto id:{"recent","boundary","future","pending-recent","pending-invalid","orphan"})CHECK(std::any_of(rows.begin(),rows.end(),[&](const auto& row){return row.id==id;}));
 CHECK(std::filesystem::exists(directory/"pending-recent.moonsprite.1.2.3.tmp")&&!std::filesystem::exists(directory/"pending-expired.moonsprite.1.2.3.tmp")&&std::filesystem::exists(directory/"unmatched.moonsprite.1.2.3.tmp"));
 // Real deletion refusal must preserve both files and be explicitly retryable.
 for(const bool readOnly:{false,true}){
  const auto lockedDir=root/(readOnly?"retention-readonly":"retention-locked");project::writeRecoveryFiles(lockedDir,{"locked","Locked",std::to_string(now-8*day)},*bytes);
  const auto meta=lockedDir/"locked.json";HANDLE h=INVALID_HANDLE_VALUE;const auto attributes=GetFileAttributesW(meta.c_str());
  if(readOnly)CHECK(SetFileAttributesW(meta.c_str(),attributes|FILE_ATTRIBUTE_READONLY));else {h=CreateFileW(meta.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);CHECK(h!=INVALID_HANDLE_VALUE);}
  bool rejected=false;try{project::listRetainedRecoveryRecords(lockedDir,7,now);}catch(const std::exception&){rejected=true;}
  CHECK(rejected&&std::filesystem::exists(meta)&&std::filesystem::file_size(lockedDir/"locked.moonsprite")==bytes->size());
  if(readOnly)CHECK(SetFileAttributesW(meta.c_str(),attributes));else CloseHandle(h);
  CHECK(project::listRetainedRecoveryRecords(lockedDir,7,now).empty());
 }
 write("clamp-one",now-2*day);project::listRetainedRecoveryRecords(directory,0,now);CHECK(!std::filesystem::exists(directory/"clamp-one.json"));
 write("clamp-max",now-365*day);project::listRetainedRecoveryRecords(directory,999,now);CHECK(std::filesystem::exists(directory/"clamp-max.json"));
}
void discardDispatchCheck(const std::filesystem::path& root){
 for(int failure=0;failure<4;++failure){
  const auto directory=root/("discard-dispatch-"+std::to_string(failure));
  Document document(3,2);document.beginStroke({1,1},0xff123456);document.commitStroke();
  const auto encoded=project::encodeRecoveryProject(document);
  project::writeRecoveryFiles(directory,{"discard","Previous draft","1"},*encoded.bytes);
  editor::RecoverySession first,second,foreign;
  first.ownedId=first.originId=second.ownedId=second.originId="discard";foreign.ownedId="other";
  first.discardedRevision=second.discardedRevision=std::make_pair(document.identity(),document.revision());
  std::promise<void> one,two,other;first.worker=one.get_future();second.worker=two.get_future();foreign.worker=other.get_future();
  first.queue.request({"discard","",1,1,true,true});first.ticket=first.queue.next();first.snapshot.emplace(document);
  std::future<void> discard;
  auto reject=[&](std::function<void()>)->std::future<void>{if(failure==0)throw std::bad_alloc();if(failure==1)throw std::system_error(std::make_error_code(std::errc::resource_unavailable_try_again));if(failure==2)return {};throw 7;};
  const auto result=editor::dispatchRecoveryDiscard({&first,&second,&foreign,&first},directory,"discard",discard,reject);
  CHECK(!result.error.empty()&&!discard.valid()&&first.worker.valid()&&second.worker.valid()&&foreign.worker.valid());
  CHECK(first.worker.wait_for(std::chrono::milliseconds(0))==std::future_status::timeout&&second.worker.wait_for(std::chrono::milliseconds(0))==std::future_status::timeout);
  CHECK(first.suppressed&&second.suppressed&&!foreign.suppressed&&!first.ticket&&!first.snapshot&&!first.queue.busy());
  CHECK(!first.discardedRevision&&!second.discardedRevision);
  CHECK(first.originId=="discard"&&second.originId=="discard"&&project::listRecoveryRecords(directory).size()==1);
  // Actual retry must wait for both predecessors, including a failed writer.
  CHECK(editor::dispatchRecoveryDiscard({&first,&second,&foreign},directory,"discard",discard).error.empty());
  CHECK(discard.valid()&&!first.worker.valid()&&!second.worker.valid()&&foreign.worker.valid());
  one.set_exception(std::make_exception_ptr(std::runtime_error("previous save failed")));
  CHECK(discard.wait_for(std::chrono::milliseconds(10))==std::future_status::timeout&&std::filesystem::exists(directory/"discard.moonsprite"));
  two.set_value();discard.get();other.set_value();foreign.worker.get();
  CHECK(project::listRecoveryRecords(directory).empty()&&document.dirty()&&document.pixels()[4]==0xff123456&&document.historyPosition()==1);
 }
}
void autosaveDispatchCheck(const std::filesystem::path& root){
 for(int failure=0;failure<3;++failure){
  const auto directory=root/("autosave-dispatch-"+std::to_string(failure));
  Document document(3,2);document.beginStroke({1,1},0xff123456);document.commitStroke();
  editor::RecoverySession session;session.ownedIdentity=document.identity();session.ownedId=session.originId="dispatch-autosave";
  project::writeRecoveryFiles(directory,{session.ownedId,"previous recovery","1"},*project::encodeRecoveryProject(document).bytes);
  const auto payload=directory/"dispatch-autosave.moonsprite",metadata=directory/"dispatch-autosave.json";
  auto read=[](const auto& path){std::ifstream file(path,std::ios::binary);return project::Bytes(std::istreambuf_iterator<char>(file),{});};
  const auto previous=read(payload),previousMetadata=read(metadata);
  document.beginStroke({2,0},0xffabcdef);document.commitStroke();
  const auto pixels=document.pixels();const auto identity=document.identity(),revision=document.revision(),content=document.contentRevision(),history=document.historyPosition();
  const recovery::Target target{session.ownedId,"",revision,content,true,true};
  recovery::Preferences preferences;int attempts=0;
  auto reject=[&](std::function<void()>)->std::future<void>{++attempts;if(failure==0)throw std::bad_alloc();if(failure==1)throw std::system_error(std::make_error_code(std::errc::resource_unavailable_try_again));return {};};
  editor::RecoverySession::Result rejected;bool escaped=false;
  try{rejected=session.tick(document,preferences,directory,true,reject);}catch(const std::exception&){escaped=true;}
  CHECK(!escaped&&attempts==1&&!rejected.error.empty()&&!rejected.cleanupFailure);
  CHECK(!session.worker.valid()&&!session.ticket&&!session.snapshot&&!session.queue.busy()&&!session.queue.hasSavedRevision(target));
  CHECK(session.ownedId==target.id&&session.originId==target.id&&read(payload)==previous&&read(metadata)==previousMetadata);
  CHECK(document.pixels()==pixels&&document.identity()==identity&&document.revision()==revision&&document.contentRevision()==content&&document.historyPosition()==history&&document.dirty());
  // No immediate automatic retry: the next normal tick waits for the interval.
  CHECK(session.tick(document,preferences,directory,false,reject).error.empty()&&attempts==1&&!session.worker.valid()&&!session.ticket);
  // An explicit retry uses the production worker, encoder and disk commit.
  const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(10);
  do{
   CHECK(session.tick(document,preferences,directory,true).error.empty());
   if(session.worker.valid())session.worker.wait();
   CHECK(std::chrono::steady_clock::now()<deadline);
  }while(session.worker.valid()||session.ticket||session.snapshot);
  CHECK(session.queue.hasSavedRevision(target));
  const auto reopened=project::prepareEditableImport(project::readProjectManifest(std::make_shared<const project::Bytes>(read(payload))));
  CHECK(reopened.timeline.cels.front().surface->pixels==pixels&&document.historyPosition()==history&&document.dirty());
  CHECK(project::listRecoveryRecords(directory).size()==1&&session.ownedId==target.id);
 }
}
void cleanupDispatchCheck(const std::filesystem::path& root){
 recovery::Preferences disabled;disabled.enabled=false;
 for(int failure=0;failure<2;++failure){
  Document document(2,2);editor::RecoverySession session;session.ownedIdentity=document.identity();session.ownedId=session.originId="dispatch-cleanup";
  const auto directory=root/("cleanup-dispatch-"+std::to_string(failure));project::writeRecoveryFiles(directory,{session.ownedId,"cleanup dispatch","1"},*project::encodeRecoveryProject(document).bytes);
  const auto payload=directory/"dispatch-cleanup.moonsprite";
  std::promise<void> previous;session.worker=previous.get_future();session.snapshot.emplace(document);
  bool called=false;
  auto reject=[&](std::function<void()>)->std::future<void>{called=true;if(failure==0)throw std::bad_alloc();return {};};
  const auto rejected=session.scheduleSavedCleanup(directory,document.identity(),reject);
  CHECK(called&&rejected.cleanupFailure&&!rejected.error.empty()&&session.cleanupError&&session.cleanupError->first==document.identity());
  CHECK(session.worker.valid()&&session.worker.wait_for(std::chrono::milliseconds(0))==std::future_status::timeout&&session.snapshot&&!session.cleanup&&session.ownedId=="dispatch-cleanup"&&session.originId==session.ownedId&&std::filesystem::exists(payload));
  std::function<void()> operation;std::promise<void> completed;
  const auto accepted=session.scheduleSavedCleanup(directory,document.identity(),[&](std::function<void()> task){operation=std::move(task);return completed.get_future();});
  CHECK(!accepted.cleanupFailure&&accepted.error.empty()&&operation&&session.worker.valid()&&!session.cleanupError&&!session.snapshot&&session.cleanup&&std::filesystem::exists(payload));
  previous.set_value();operation();completed.set_value();
  const auto result=session.tick(document,disabled,directory,false);
  CHECK(result.error.empty()&&!result.cleanupFailure&&!session.worker.valid()&&!session.cleanup&&!session.cleanupError&&session.ownedId.empty()&&session.originId.empty()&&!std::filesystem::exists(payload));
 }
}
void cleanupPredecessorFailureCheck(const std::filesystem::path& root){
 recovery::Preferences disabled;disabled.enabled=false;
 for(const bool locked:{false,true}){
  Document document(2,2);editor::RecoverySession session;
  session.ownedIdentity=document.identity();session.ownedId=session.originId="predecessor-cleanup";
  const auto directory=root/(locked?"predecessor-and-cleanup-failure":"predecessor-failure");
  project::writeRecoveryFiles(directory,{session.ownedId,"predecessor cleanup","1"},*project::encodeRecoveryProject(document).bytes);
  const auto payload=directory/"predecessor-cleanup.moonsprite";
  struct Lock {HANDLE value=INVALID_HANDLE_VALUE;~Lock(){if(value!=INVALID_HANDLE_VALUE)CloseHandle(value);}} lock;
  if(locked){lock.value=CreateFileW(payload.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);CHECK(lock.value!=INVALID_HANDLE_VALUE);}
  const recovery::Target target{session.ownedId,"",document.revision(),document.contentRevision(),true,true};
  session.queue.request(target);session.ticket=session.queue.next();CHECK(session.ticket);
  std::promise<void> previous,completed;session.worker=previous.get_future();
  std::function<void()> operation;
  const auto accepted=session.scheduleSavedCleanup(directory,document.identity(),[&](std::function<void()> task){operation=std::move(task);return completed.get_future();});
  CHECK(accepted.error.empty()&&operation);
  previous.set_exception(std::make_exception_ptr(std::runtime_error("previous autosave failed")));
  try{operation();completed.set_value();}catch(...){completed.set_exception(std::current_exception());}
  const auto result=session.tick(document,disabled,directory,false);
  CHECK(result.error.find("previous autosave failed")!=std::string::npos&&result.cleanupFailure==locked);
  CHECK(!session.queue.hasSavedRevision(target)&&!session.ticket&&!session.queue.busy()&&!session.cleanupOutcome);
  if(locked){
   CHECK(result.error.find("; previous recovery: ")!=std::string::npos&&session.cleanupError&&session.cleanupError->first==document.identity());
   CHECK(session.ownedId==target.id&&session.originId==target.id&&std::filesystem::exists(payload));
   CloseHandle(lock.value);lock.value=INVALID_HANDLE_VALUE;
   std::promise<void> retried;operation={};
   CHECK(session.scheduleSavedCleanup(directory,document.identity(),[&](std::function<void()> task){operation=std::move(task);return retried.get_future();}).error.empty());
   operation();retried.set_value();CHECK(session.tick(document,disabled,directory,false).error.empty());
  }
  CHECK(!session.cleanupError&&session.ownedId.empty()&&session.originId.empty()&&!std::filesystem::exists(payload));
 }
}
void savedCleanupCheck(const std::filesystem::path& root){
 recovery::Preferences disabled;disabled.enabled=false;
 // Save cleanup has its own identity and acknowledgement. A later UI close
 // must still see failure after a recovery tick consumes the failed future.
 Document clean(2,2),second(2,2);editor::RecoverySession session;session.ownedId=session.originId="saved-cleanup";session.ownedIdentity=clean.identity();
  project::writeRecoveryFiles(root,{session.ownedId,"saved cleanup","1"},*project::encodeRecoveryProject(clean).bytes);
  const auto payload=root/"saved-cleanup.moonsprite";
  HANDLE handle=CreateFileW(payload.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);CHECK(handle!=INVALID_HANDLE_VALUE);
  struct Lock {HANDLE value;~Lock(){if(value!=INVALID_HANDLE_VALUE)CloseHandle(value);}} lock{handle};
  session.scheduleSavedCleanup(root,second.identity());CHECK(!session.worker.valid());
  session.scheduleSavedCleanup(root,clean.identity());session.worker.wait();
  auto failed=session.tick(clean,disabled,root,false);CHECK(failed.cleanupFailure&&!failed.error.empty()&&session.cleanupError&&session.cleanupError->first==clean.identity()&&!session.worker.valid()&&session.ownedId=="saved-cleanup"&&session.originId=="saved-cleanup"&&std::filesystem::exists(payload));
  auto observed=session.tick(clean,disabled,root,false);CHECK(observed.error.empty()&&session.cleanupError&&session.ownedId=="saved-cleanup");
  CloseHandle(lock.value);lock.value=INVALID_HANDLE_VALUE;
  session.scheduleSavedCleanup(root,clean.identity());CHECK(!session.cleanupError);session.worker.wait();
  auto retried=session.tick(clean,disabled,root,false);CHECK(retried.error.empty()&&!session.cleanupError&&session.ownedId.empty()&&session.originId.empty()&&!std::filesystem::exists(payload));
}
void discardFailureCheck(const std::filesystem::path& root){
 const auto directory=root/"discard-failures";Document document(3,2);document.beginStroke({1,1},0xff123456);document.commitStroke();const auto bytes=project::encodeRecoveryProject(document);
 auto read=[](const auto& path){std::ifstream in(path,std::ios::binary);return project::Bytes(std::istreambuf_iterator<char>(in),{});};
 for(const auto suffix:{".moonsprite",".json"})for(const bool readOnly:{false,true}){
  project::writeRecoveryFiles(directory,{"draft","Recoverable draft","1"},*bytes.bytes);const auto payload=directory/"draft.moonsprite",metadata=directory/"draft.json",blocked=directory/(std::string("draft")+suffix);const auto original=read(payload),sidecar=read(metadata);
  struct Protection {std::filesystem::path path;DWORD attributes=INVALID_FILE_ATTRIBUTES;HANDLE handle=INVALID_HANDLE_VALUE;~Protection(){if(handle!=INVALID_HANDLE_VALUE)CloseHandle(handle);if(attributes!=INVALID_FILE_ATTRIBUTES)SetFileAttributesW(path.c_str(),attributes);}} protection;protection.path=blocked;
  if(readOnly){protection.attributes=GetFileAttributesW(blocked.c_str());CHECK(protection.attributes!=INVALID_FILE_ATTRIBUTES&&SetFileAttributesW(blocked.c_str(),protection.attributes|FILE_ATTRIBUTE_READONLY));}
  else {protection.handle=CreateFileW(blocked.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);CHECK(protection.handle!=INVALID_HANDLE_VALUE);}
  bool failed=false;try{project::removeOwnedRecovery(directory,"draft");}catch(const std::exception& e){failed=std::string(e.what()).find("Windows")!=std::string::npos;}CHECK(failed&&read(payload)==original&&read(metadata)==sidecar);const auto rows=project::listRecoveryRecords(directory);CHECK(rows.size()==1&&rows.front().id=="draft");CHECK(project::prepareEditableImport(project::readProjectManifest(std::make_shared<const project::Bytes>(read(payload)))).width==3);
  if(protection.handle!=INVALID_HANDLE_VALUE){CloseHandle(protection.handle);protection.handle=INVALID_HANDLE_VALUE;}if(protection.attributes!=INVALID_FILE_ATTRIBUTES){CHECK(SetFileAttributesW(blocked.c_str(),protection.attributes));protection.attributes=INVALID_FILE_ATTRIBUTES;}
  project::removeOwnedRecovery(directory,"draft");project::removeOwnedRecovery(directory,"draft");CHECK(project::listRecoveryRecords(directory).empty()&&!std::filesystem::exists(payload)&&!std::filesystem::exists(metadata));
 }
}
int wmain(int argc,wchar_t** argv){try{
 const auto childResult=storeChild(argc,argv);if(childResult>=0)return childResult;
 if(argc!=2&&!(argc==3&&(std::wstring(argv[2])==L"--saved-cleanup-only"||std::wstring(argv[2])==L"--autosave-dispatch-only"||std::wstring(argv[2])==L"--discard-dispatch-only"||std::wstring(argv[2])==L"--retention-only")))throw std::runtime_error("Owned fixture directory required");
 const std::filesystem::path root=std::filesystem::path(argv[1])/("run-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));std::filesystem::create_directories(root);
 if(argc==3&&std::wstring(argv[2])==L"--retention-only"){retentionCheck(root);std::cout<<"Recovery retention units, exact expiry, pending protection and real refusal/retry passed\n";return 0;}
 if(argc==3&&std::wstring(argv[2])==L"--discard-dispatch-only"){discardDispatchCheck(root);std::cout<<"Discard rejection ownership, predecessor order and real retry passed\n";return 0;}
 if(argc==3&&std::wstring(argv[2])==L"--autosave-dispatch-only"){autosaveDispatchCheck(root);std::cout<<"Autosave dispatch rejection, state release, previous recovery preservation and real retry passed\n";return 0;}
 if(argc==3){cleanupDispatchCheck(root);cleanupPredecessorFailureCheck(root);savedCleanupCheck(root);std::cout<<"Saved recovery cleanup identity, persistent failure acknowledgement and retry passed\n";return 0;}
 retentionCheck(root);
 discardDispatchCheck(root);
 autosaveDispatchCheck(root);
 discardFailureCheck(root);
 storeProcesses(root,std::filesystem::absolute(argv[0]).wstring());
 storeCommitFailures(root);
 storeCrashes(root,std::filesystem::absolute(argv[0]).wstring());
 storeTemporaryCrashes(root,std::filesystem::absolute(argv[0]).wstring());
 Document first(3,2),second(2,3);first.beginStroke({1,1},0xff123456);first.commitStroke();second.beginStroke({0,2},0xff654321);second.commitStroke();
 const auto identity=first.identity(),revision=first.revision(),history=first.historySize();const auto pixels=first.pixels();
 editor::RecoverySession a,b;recovery::Preferences settings;
 a.ownedId="first";a.ownedIdentity=first.identity();b.ownedId="second";b.ownedIdentity=second.identity();
 auto settle=[&](editor::RecoverySession& session,Document& d){
  const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(10);
  do{const auto result=session.tick(d,settings,root,true);CHECK(result.error.empty());if(session.worker.valid())session.worker.wait();
   if(!session.worker.valid()&&!session.snapshot&&!session.ticket)return;
  }while(std::chrono::steady_clock::now()<deadline);
  throw std::runtime_error("Recovery did not settle");
 };
 settle(a,first);settle(b,second);
 CHECK(first.identity()==identity&&first.revision()==revision&&first.historySize()==history&&first.pixels()==pixels);
 auto records=project::listRecoveryRecords(root);CHECK(records.size()==2);
 {const auto payload=project::encodeRecoveryProject(first);std::vector<std::future<void>> writers;for(int i=0;i<8;++i)writers.push_back(std::async(std::launch::async,[&,i]{project::writeRecoveryFiles(root,{"shared-origin","shared",std::to_string(i)},*payload.bytes);}));for(auto& writer:writers)writer.get();CHECK(std::filesystem::exists(root/"shared-origin.moonsprite")&&std::filesystem::exists(root/"shared-origin.json"));project::removeOwnedRecovery(root,"shared-origin");}
 auto read=[&](const char* name){std::ifstream in(root/name,std::ios::binary);auto bytes=std::make_shared<project::Bytes>(std::istreambuf_iterator<char>(in),std::istreambuf_iterator<char>());return project::prepareEditableImport(project::readProjectManifest(bytes));};
 const auto savedFirst=read("first.moonsprite"),savedSecond=read("second.moonsprite");
 CHECK(savedFirst.width==3&&savedFirst.height==2&&savedFirst.timeline.cels[0].surface->pixels[4]==0xff123456);
 CHECK(savedSecond.width==2&&savedSecond.height==3&&savedSecond.timeline.cels[0].surface->pixels[4]==0xff654321);
 editor::RecoverySession restored;restored.originId="source-recovery";restored.ownedId="source-recovery";restored.ownedIdentity=first.identity();settle(restored,first);CHECK(project::listRecoveryRecords(root).size()==3&&std::filesystem::exists(root/"source-recovery.moonsprite"));restored.suppressed=true;project::removeOwnedRecovery(root,"source-recovery");first.beginStroke({0,0},0xffabcdef);first.commitStroke();settle(restored,first);CHECK(!std::filesystem::exists(root/"source-recovery.moonsprite")&&!restored.worker.valid());
 // Production recovery round trip retains local owners and links before editing.
 Document sparse(3,3);sparse.beginStroke({0,0},0xffabcdef);sparse.commitStroke();const auto sparseOwner=sparse.cel().id;sparse.addLinkedFrame(true);const auto sparseAlias=sparse.cel().id,sparseFrame=sparse.frame().id,sparseLayer=sparse.layer().id;RasterHistoryFixture::local(sparse);
 const auto sparseRevision=sparse.revision(),sparseContent=sparse.contentRevision(),sparseHistory=sparse.historySize();const auto sparsePixels=sparse.pixels();
 editor::RecoverySession local;local.ownedId="local-owner";local.ownedIdentity=sparse.identity();settle(local,sparse);
 CHECK(sparse.revision()==sparseRevision&&sparse.contentRevision()==sparseContent&&sparse.historySize()==sparseHistory&&sparse.pixels()==sparsePixels&&sparse.dirty());
 auto reopen=[&](const char* filename){
  std::ifstream in(root/filename,std::ios::binary);CHECK(bool(in));auto bytes=std::make_shared<project::Bytes>(std::istreambuf_iterator<char>(in),std::istreambuf_iterator<char>());auto imported=project::prepareEditableImport(project::readProjectManifest(bytes));PaletteState palette;palette.entries.clear();palette.slots=imported.palette.slots;palette.nextId=imported.palette.nextId;palette.columns=imported.palette.columns;for(auto& entry:imported.palette.entries)palette.entries.push_back({entry.id,std::move(entry.name),entry.color});
  auto d=Document::fromImported(imported.width,imported.height,std::move(imported.timeline),std::move(palette),std::move(imported.id),std::move(imported.name),imported.sourceArchive);d.setImportedProjectBrushes(std::move(imported.customBrushes));d.selectLayer(imported.activeLayerId);d.selectFrame(imported.activeFrameId);d.setImportedLoop(imported.loop);d.setPixelGrid(imported.showPixelGrid,false);d.setCustomGrid(imported.showCustomGrid,imported.customGrid,false);if(imported.symmetryCenter)d.setSymmetryCenter({imported.symmetryCenter->first,imported.symmetryCenter->second},false);return d;
 };
 auto recovered=reopen("local-owner.moonsprite");
 auto checkOwner=[&](const Document& d,Pixel ink,int geometry){
  const auto owner=d.timeline().resolveSurface(sparseOwner),alias=d.timeline().resolveSurface(sparseAlias);CHECK(owner.issue==timeline::LinkIssue::None&&alias.issue==timeline::LinkIssue::None&&owner.source&&alias.source&&owner.surface&&alias.surface);CHECK(owner.source->id==sparseOwner&&alias.source->id==sparseOwner&&owner.surface==alias.surface);CHECK(d.timeline().findCelById(sparseAlias)->linkedCelId==std::optional<std::string>{sparseOwner});const auto& s=*owner.surface;
  CHECK(s.offsetX==-1&&s.storageOriginX.value_or(0)==0);std::vector<Pixel> expected;
  if(geometry==0){CHECK(s.width==2&&s.height==1&&s.offsetY==2&&s.storageOriginY.value_or(0)==0);expected={0x00030201,ink};}
  else{CHECK(s.width==4&&s.height==3&&s.offsetY==0&&s.storageOriginY.value_or(0)==(geometry==1?-2:0));expected.assign(12,0);expected[8]=0x00030201;expected[9]=ink;}
  CHECK(s.pixels==expected&&raster::readWorld(s,-1,2)==0x00030201&&raster::readWorld(s,0,2)==ink);CHECK(d.layer().id==sparseLayer&&d.frame().id==sparseFrame&&d.width()==3&&d.height()==3);
 };
 checkOwner(recovered,0xff123456,0);CHECK(!recovered.dirty()&&recovered.historySize()==0&&!recovered.projectId().empty()&&recovered.sourceArchive());const auto recoveredName=recovered.name()+U"（恢复）";const auto recoveredRevision=recovered.revision(),recoveredContent=recovered.contentRevision();recovered.markRecovered(recoveredName);CHECK(recovered.dirty()&&recovered.name()==recoveredName&&recovered.historySize()==0&&recovered.revision()==recoveredRevision&&recovered.contentRevision()==recoveredContent);
 recovered.beginStroke({0,2},0xff654321);CHECK(recovered.commitStroke());CHECK(recovered.historySize()==1&&recovered.dirty());checkOwner(recovered,0xff654321,1);recovered.undo();checkOwner(recovered,0xff123456,1);CHECK(recovered.dirty());recovered.redo();checkOwner(recovered,0xff654321,1);
 const auto recoveredHistory=recovered.historySize();project::saveDocumentAtomic(recovered,root/"local-owner-resaved.moonsprite");CHECK(!recovered.dirty()&&recovered.historySize()==recoveredHistory);auto savedRecovery=reopen("local-owner-resaved.moonsprite");checkOwner(savedRecovery,0xff654321,2);CHECK(!savedRecovery.dirty()&&savedRecovery.historySize()==0&&savedRecovery.name()==recoveredName&&savedRecovery.projectId()==recovered.projectId());
 const auto preserved=project::listRecoveryRecords(root);CHECK(std::any_of(preserved.begin(),preserved.end(),[](const auto& r){return r.id=="local-owner";}));CHECK(std::filesystem::exists(root/"local-owner.moonsprite"));
 // GAP-015: payload commit survives missing, corrupt or mismatched sidecars.
 const auto orphans=root/"orphan-discovery";std::filesystem::create_directories(orphans);
 const auto archive=project::encodeRecoveryProject(first);
 auto write=[&](const std::filesystem::path& file,const project::Bytes& data){std::ofstream out(file,std::ios::binary);out.write(reinterpret_cast<const char*>(data.data()),std::streamsize(data.size()));CHECK(bool(out));};
 auto readBytes=[&](const std::filesystem::path& file){std::ifstream in(file,std::ios::binary);return project::Bytes(std::istreambuf_iterator<char>(in),{});};
 for(const auto id:{"missing","corrupt","mismatch","valid","truncated"})write(orphans/(std::string(id)+".moonsprite"),std::string(id)=="truncated"?project::Bytes{1,2,3}:*archive.bytes);
 const auto metadata=project::encodeRecoveryRecord({"valid","original name","1700000000000"});
 write(orphans/"valid.json",project::Bytes(metadata.begin(),metadata.end()));
 write(orphans/"corrupt.json",{1,2,3});write(orphans/"mismatch.json",project::Bytes(metadata.begin(),metadata.end()));
 write(orphans/"unsafe name.moonsprite",*archive.bytes);write(orphans/"ignored.moonsprite.tmp",*archive.bytes);std::filesystem::create_directory(orphans/"directory.json");
 const auto absent=project::encodeRecoveryRecord({"absent","missing payload","1800000000000"});write(orphans/"absent.json",project::Bytes(absent.begin(),absent.end()));
 const auto rows=project::listRecoveryRecords(orphans);CHECK(rows.size()==6);
 for(const auto id:{"missing","corrupt","mismatch","valid","truncated","absent"}){
  const auto row=std::find_if(rows.begin(),rows.end(),[&](const auto& r){return r.id==id;});CHECK(row!=rows.end());
  if(std::string(id)=="valid"){CHECK(row->name=="original name"&&row->updatedAt=="1700000000000");}
  else if(std::string(id)!="absent"){CHECK(row->name==id&&std::stoull(row->updatedAt)>1700000000000ULL);}
 }
 CHECK(!std::filesystem::exists(orphans/"missing.json")&&readBytes(orphans/"corrupt.json")==project::Bytes({1,2,3})&&readBytes(orphans/"mismatch.json")==project::Bytes(metadata.begin(),metadata.end()));
 CHECK(readBytes(orphans/"missing.moonsprite")==*archive.bytes);
 // Normal decoder can reopen the discovered payload, with no synthetic archive.
 CHECK(project::prepareEditableImport(project::readProjectManifest(std::make_shared<const project::Bytes>(readBytes(orphans/"missing.moonsprite")))).width==first.width());
 // Force a real second-stage commit failure after the payload is flushed.
 std::filesystem::create_directory(orphans/"interrupted.json");
 bool commitFailed=false;try{project::writeRecoveryFiles(orphans,{"interrupted","draft","1900000000000"},*archive.bytes);}catch(const std::exception&){commitFailed=true;}
 CHECK(commitFailed&&readBytes(orphans/"interrupted.moonsprite")==*archive.bytes);
 auto interrupted=project::listRecoveryRecords(orphans);CHECK(interrupted.size()==7&&std::any_of(interrupted.begin(),interrupted.end(),[](const auto& r){return r.id=="interrupted";}));
 std::filesystem::remove(orphans/"interrupted.json");project::removeOwnedRecovery(orphans,"interrupted");
 project::removeOwnedRecovery(orphans,"missing");CHECK(!std::filesystem::exists(orphans/"missing.moonsprite")&&project::listRecoveryRecords(orphans).size()==5);
 project::writeRecoveryFiles(orphans,{"corrupt","repaired by autosave","1900000000000"},*archive.bytes);const auto repaired=project::listRecoveryRecords(orphans);CHECK(repaired.size()==5&&std::any_of(repaired.begin(),repaired.end(),[](const auto& r){return r.id=="corrupt"&&r.name=="repaired by autosave";}));
 // A cancelled application exit retains discarded sessions. New pixel and
 // metadata edits must regain recovery, while unchanged sessions stay suppressed.
 for(bool metadata:{false,true}){
  Document resumed(4,2);resumed.beginStroke({0,0},0xff123456);resumed.commitStroke();editor::RecoverySession session;
  session.ownedId=metadata?"exit-resume-metadata":"exit-resume-pixels";session.ownedIdentity=resumed.identity();
  session.suppressed=true;session.discardedRevision=std::make_pair(resumed.identity(),resumed.revision());
  settle(session,resumed);CHECK(session.suppressed&&!session.worker.valid()&&!std::filesystem::exists(root/(session.ownedId+".moonsprite")));
  if(metadata)resumed.setSymmetryCenter({3,.5});else{resumed.beginStroke({1,0},0xffabcdef);resumed.commitStroke();}
  settle(session,resumed);CHECK(!session.suppressed&&!session.discardedRevision&&std::filesystem::exists(root/(session.ownedId+".moonsprite")));
  const auto output=read((session.ownedId+".moonsprite").c_str());
  CHECK(output.timeline.cels[0].surface->pixels==resumed.pixels());
  if(metadata)CHECK(output.symmetryCenter&&output.symmetryCenter->first==3&&output.symmetryCenter->second==.5);
  project::removeOwnedRecovery(root,session.ownedId);
 }
 // Metadata-only symmetry commits must invalidate the recovery dedup baseline.
 {Document symmetry(4,2);symmetry.setImportedSymmetryCenter({1.25,-2.75});symmetry.beginStroke({0,0},0xff123456);symmetry.commitStroke();editor::RecoverySession session;session.ownedId="symmetry-metadata";session.ownedIdentity=symmetry.identity();settle(session,symmetry);
  auto before=read("symmetry-metadata.moonsprite");CHECK(before.symmetryCenter&&before.symmetryCenter->first==1.25&&before.symmetryCenter->second==-2.75);
  const auto content=symmetry.contentRevision(),h=symmetry.historySize(),r=symmetry.revision();symmetry.setSymmetryCenter({3,.5});CHECK(symmetry.revision()==r+1&&symmetry.contentRevision()==content&&symmetry.historySize()==h);settle(session,symmetry);
  auto after=read("symmetry-metadata.moonsprite");CHECK(after.symmetryCenter&&after.symmetryCenter->first==3&&after.symmetryCenter->second==.5&&after.timeline.cels[0].surface->pixels==before.timeline.cels[0].surface->pixels);CHECK(session.queue.hasSavedRevision({session.ownedId,"",symmetry.revision(),symmetry.contentRevision(),true,true}));project::removeOwnedRecovery(root,session.ownedId);
 }
 // A stale partial capture remains eligible while input is active and then
 // writes the newer revision without waiting for another full interval.
 {
  using namespace std::chrono;
  Document edited(1024,1024);
  edited.beginStroke({1,1},0xff123456);CHECK(edited.commitStroke());
  editor::RecoverySession retry;retry.ownedId="retry-capture";retry.ownedIdentity=edited.identity();
  CHECK(retry.tick(edited,settings,root,true).error.empty()&&retry.snapshot&&retry.ticket&&!retry.worker.valid());
  const auto oldDue=retry.due;
  edited.beginStroke({2,2},0xffaabbcc);
  CHECK(retry.tick(edited,settings,root,false).error.empty()&&!retry.ticket&&!retry.snapshot&&retry.due<oldDue);
  retry.due=steady_clock::time_point{};
  CHECK(retry.tick(edited,settings,root,false).error.empty()&&retry.due<oldDue&&!retry.ticket);
  CHECK(edited.commitStroke());retry.due=steady_clock::time_point{};
  CHECK(retry.tick(edited,settings,root,false).error.empty()&&retry.ticket&&retry.ticket->target.revision==edited.revision());
  settle(retry,edited);
  const auto output=read("retry-capture.moonsprite");
  CHECK(output.timeline.cels.front().surface->pixels==edited.pixels());
 }
 // Snapshot identity mismatch cancels before a ticket can write a new document.
 editor::RecoverySession stale;stale.identity=first.identity();stale.ownedId="stale";stale.snapshot.emplace(first,"stale");stale.queue.request({"stale","",first.revision(),first.contentRevision(),true,true});stale.ticket=stale.queue.next();settings.enabled=false;
 stale.tick(second,settings,root,false);CHECK(!stale.ticket&&!stale.snapshot&&!stale.worker.valid());
 cleanupDispatchCheck(root);cleanupPredecessorFailureCheck(root);savedCleanupCheck(root);
 std::cout<<"Independent document recovery, persisted pixels, stale snapshot cancellation and saved-cleanup failure acknowledgement/retry passed\n";return 0;
}catch(const std::exception& e){if(argc>=3&&(std::wstring(argv[1])==L"--store-child"||std::wstring(argv[1])==L"--crash-commit")){try{std::ofstream(std::filesystem::path(argv[2])/("child-error-"+std::to_string(GetCurrentProcessId())+".txt"))<<e.what();}catch(...) {}}std::cerr<<e.what()<<'\n';return 1;}}
