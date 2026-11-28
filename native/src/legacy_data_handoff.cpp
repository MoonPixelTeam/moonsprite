#include "legacy_data_handoff.h"
#include "document.h"
#include "gallery_projects.h"
#include "background_preset_library.h"
#include "palette_library.h"
#include "palette_import.h"
#include "project_import.h"
#include "project_encode.h"
#include "project_backup.h"
#include "project_restore_report.h"
#include "recovery_store.h"
#include "system_atomic_file.h"
#include "system_winrt_apartment.h"
#include "timelapse_library.h"
#include <windows.h>
#include <bcrypt.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <algorithm>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <set>
#include <map>
#include <cctype>
#include <cstdio>
#include <limits>
namespace moon::migration {
namespace {
using namespace winrt::Windows::Data::Json;
using project::Bytes;
[[noreturn]] void fail(const char* what){throw std::runtime_error(std::string(what)+"; Windows="+std::to_string(GetLastError()));}
struct Handle {HANDLE value=INVALID_HANDLE_VALUE;explicit Handle(HANDLE v):value(v){}~Handle(){if(value&&value!=INVALID_HANDLE_VALUE)CloseHandle(value);}Handle(const Handle&)=delete;};
std::filesystem::path resolved(const std::filesystem::path& p){auto value=p.wstring();if(value.rfind(LR"(\\?\UNC\)",0)==0)value=LR"(\\)"+value.substr(8);else if(value.rfind(LR"(\\?\)",0)==0)value=value.substr(4);return std::filesystem::absolute(std::filesystem::path(value)).lexically_normal();}
std::filesystem::path apiPath(const std::filesystem::path& p){const auto value=resolved(p).wstring();if(value.rfind(L"\\\\?\\",0)==0)return value;if(value.rfind(L"\\\\",0)==0)return L"\\\\?\\UNC\\"+value.substr(2);return L"\\\\?\\"+value;}
bool inside(const std::filesystem::path& child,const std::filesystem::path& parent){auto a=child.begin(),b=parent.begin();for(;b!=parent.end();++a,++b)if(a==child.end()||_wcsicmp(a->c_str(),b->c_str()))return false;return true;}
void plain(const std::filesystem::path& p){
 const auto attrs=GetFileAttributesW(apiPath(p).c_str());if(attrs==INVALID_FILE_ATTRIBUTES)fail("Cannot inspect migration path");
 if(attrs&FILE_ATTRIBUTE_REPARSE_POINT)throw std::runtime_error("Migration source/destination cannot be a link: "+p.u8string());
}
void plainChain(const std::filesystem::path& p){for(auto next=resolved(p);!next.empty();){plain(next);const auto parent=next.parent_path();if(parent==next)break;next=parent;}}
bool present(const std::filesystem::path& p){std::error_code e;const auto v=std::filesystem::exists(p,e);if(e)throw std::filesystem::filesystem_error("Cannot inspect migration input",p,e);return v;}
std::string digest(const Bytes& bytes){
 BCRYPT_ALG_HANDLE algorithm=nullptr;if(BCryptOpenAlgorithmProvider(&algorithm,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0)throw std::runtime_error("Cannot initialize migration SHA256");
 struct Close{BCRYPT_ALG_HANDLE h;~Close(){BCryptCloseAlgorithmProvider(h,0);}}close{algorithm};unsigned char hash[32];
 if(bytes.size()>ULONG_MAX||BCryptHash(algorithm,nullptr,0,const_cast<PUCHAR>(bytes.data()),ULONG(bytes.size()),hash,32)<0)throw std::runtime_error("Cannot hash migration input");
 std::ostringstream out;for(auto c:hash)out<<std::hex<<std::setw(2)<<std::setfill('0')<<unsigned(c);return out.str();
}
std::string digest(const std::string& value){return digest(Bytes(value.begin(),value.end()));}
struct Frozen {
 Handle handle;Bytes bytes;FILETIME time{};std::string identityPath,contentHash;std::uint64_t size=0;
 Frozen(const std::filesystem::path& path,std::size_t limit,bool allowEmpty=false,bool preload=true):handle(CreateFileW(apiPath(path).c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL|FILE_FLAG_OPEN_REPARSE_POINT,nullptr)){
  if(handle.value==INVALID_HANDLE_VALUE)fail("Cannot freeze legacy file");
  BY_HANDLE_FILE_INFORMATION info{};if(!GetFileInformationByHandle(handle.value,&info))fail("Cannot inspect frozen legacy file");
  if(info.dwFileAttributes&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY))throw std::runtime_error("Legacy input must be an ordinary file");
  wchar_t finalPath[32768]{};const auto length=GetFinalPathNameByHandleW(handle.value,finalPath,32768,FILE_NAME_NORMALIZED|VOLUME_NAME_DOS);if(!length||length>=32768)fail("Cannot identify frozen legacy path");identityPath=std::filesystem::path(finalPath).u8string();
  size=(std::uint64_t(info.nFileSizeHigh)<<32)|info.nFileSizeLow;if((!size&&!allowEmpty)||size>limit)throw std::runtime_error("Legacy file is empty or exceeds read budget");
  time=info.ftLastWriteTime;if(!preload)return;bytes.resize(std::size_t(size));std::size_t offset=0;
  while(offset<bytes.size()){DWORD got=0;const auto n=DWORD(std::min<std::size_t>(65536,bytes.size()-offset));if(!ReadFile(handle.value,bytes.data()+offset,n,&got,nullptr)||got!=n)fail("Cannot read frozen legacy file");offset+=got;}
 }
};
void readFrozenChunk(Frozen& source,std::uint64_t offset,std::uint8_t* output,std::size_t count){LARGE_INTEGER at{};at.QuadPart=LONGLONG(offset);if(!SetFilePointerEx(source.handle.value,at,nullptr,FILE_BEGIN))fail("Cannot seek frozen extension resource");DWORD got=0;if(!ReadFile(source.handle.value,output,DWORD(count),&got,nullptr)||got!=count)fail("Cannot read frozen extension resource");}
std::string hashFrozen(Frozen& source){BCRYPT_ALG_HANDLE algorithm=nullptr;BCRYPT_HASH_HANDLE hash=nullptr;if(BCryptOpenAlgorithmProvider(&algorithm,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0)throw std::runtime_error("Cannot initialize streaming migration SHA256");struct Close{BCRYPT_ALG_HANDLE algorithm;BCRYPT_HASH_HANDLE& hash;~Close(){if(hash)BCryptDestroyHash(hash);BCryptCloseAlgorithmProvider(algorithm,0);}}close{algorithm,hash};if(BCryptCreateHash(algorithm,&hash,nullptr,0,nullptr,0,0)<0)throw std::runtime_error("Cannot create migration hash");Bytes buffer(std::size_t(std::min<std::uint64_t>(source.size,1024*1024)));for(std::uint64_t offset=0;offset<source.size;){const auto n=std::size_t(std::min<std::uint64_t>(buffer.size(),source.size-offset));readFrozenChunk(source,offset,buffer.data(),n);if(BCryptHashData(hash,buffer.data(),ULONG(n),0)<0)throw std::runtime_error("Cannot hash extension resource chunk");offset+=n;}unsigned char bytes[32];if(BCryptFinishHash(hash,bytes,32,0)<0)throw std::runtime_error("Cannot finish extension resource hash");std::ostringstream out;for(auto c:bytes)out<<std::hex<<std::setw(2)<<std::setfill('0')<<unsigned(c);return out.str();}
std::string stamp(FILETIME time){ULARGE_INTEGER n;n.LowPart=time.dwLowDateTime;n.HighPart=time.dwHighDateTime;return std::to_string(n.QuadPart<116444736000000000ULL?0:(n.QuadPart-116444736000000000ULL)/10000);}
void atomicText(const std::filesystem::path& p,const std::string& text){io::AtomicWritePolicy policy;policy.domain="legacy-handoff";io::commitAtomicBytes(apiPath(p),Bytes(text.begin(),text.end()),policy);}
// One cooperating importer per native root, without creating locks in old data.
struct Guard {
 static std::wstring key(const std::filesystem::path& p){Handle directory(CreateFileW(p.c_str(),FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS,nullptr));BY_HANDLE_FILE_INFORMATION info{};if(directory.value==INVALID_HANDLE_VALUE||!GetFileInformationByHandle(directory.value,&info))fail("Cannot identify native migration root");return L"Local\\MoonSprite.LegacyHandoff."+std::to_wstring(info.dwVolumeSerialNumber)+L"-"+std::to_wstring(info.nFileIndexHigh)+L"-"+std::to_wstring(info.nFileIndexLow);}
 Handle mutex;explicit Guard(const std::filesystem::path& p):mutex(CreateMutexW(nullptr,FALSE,key(p).c_str())){
  if(!mutex.value)fail("Cannot create migration lock");const auto result=WaitForSingleObject(mutex.value,30000);if(result!=WAIT_OBJECT_0&&result!=WAIT_ABANDONED)throw std::runtime_error("Another legacy import is running; retry later");
 }~Guard(){if(mutex.value)ReleaseMutex(mutex.value);}
};
std::string readText(const std::filesystem::path& path){Frozen f(path,1024*1024);return {f.bytes.begin(),f.bytes.end()};}
bool groupName(const std::filesystem::path& path){const auto name=path.filename().u8string();if(name.size()<18||name[name.size()-17]!='-')return false;return std::all_of(name.end()-16,name.end(),[](char c){return (c>='0'&&c<='9')||(c>='a'&&c<='f');});}
bool backupName(const std::filesystem::path& p,bool group){auto name=p.filename().u8string();std::transform(name.begin(),name.end(),name.begin(),[](unsigned char c){return char(std::tolower(c));});const std::string projectSuffix=".moonsprite";if(group)return name.size()>projectSuffix.size()&&name.substr(name.size()-projectSuffix.size())==projectSuffix;const std::string suffix=".moonsprite.bak";return name.size()>16&&name.substr(name.size()-suffix.size())==suffix&&(name.substr(16)==suffix||name[16]=='-')&&std::all_of(name.begin(),name.begin()+16,[](char c){return (c>='0'&&c<='9')||(c>='a'&&c<='f');});}
__declspec(noinline) Bytes prepareCopy(const Bytes& bytes,const Source& source,FILETIME sourceTime){
 auto storage=std::make_shared<const Bytes>(bytes);project::TimelapseRestoreReport report;
 SYSTEMTIME date{};if(!FileTimeToSystemTime(&sourceTime,&date))fail("Cannot decode legacy file timestamp");char iso[40];std::snprintf(iso,sizeof(iso),"%04d-%02d-%02dT%02d:%02d:%02d.%03dZ",date.wYear,date.wMonth,date.wDay,date.wHour,date.wMinute,date.wSecond,date.wMilliseconds);
 auto imported=project::prepareEditableImport(project::readProjectManifestWithClock(storage,{},[fixed=std::string(iso)]{return fixed;},&report));
 if(report.droppedTimelapseFrames)throw std::runtime_error("Legacy recording metadata is incomplete; original retained");
 bool converted=false;
 for(auto& frame:imported.timelapse.snapshots)if(frame.local&&frame.data.empty()){
  const auto fallback=source.fallbackRecordings.empty()?source.data/"timelapse-v1":source.fallbackRecordings;
  frame.data=source.recordings.empty()?timelapse::readLibraryFrame(fallback,*frame.local):timelapse::readLibraryFrameWithLegacy(source.recordings,fallback,*frame.local);
  frame.local.reset();frame.historyDataBacking.reset();converted=true;
 }
 if(!converted)return bytes;
 auto document=std::unique_ptr<Document>(new Document(project::createEditableDocument(std::move(imported))));
 auto encoded=project::encodeEditableProject(*document);project::prepareEditableImport(project::readProjectManifest(encoded.bytes));return *encoded.bytes;
}
void checkpoint(const Options& options,const char* point){if(options.checkpoint)options.checkpoint(point);}
void importFile(const Options& options,const Source& source,const std::filesystem::path& file,const std::filesystem::path& relative,bool recovery,Result& result){
 plainChain(file.parent_path());Frozen payload(file,project::Limits{}.archiveBytes);
 std::string metadata;std::unique_ptr<Frozen> sidecar;
 const auto oldId=file.stem().u8string();
 if(recovery&&present(file.parent_path()/(oldId+".json"))){sidecar=std::make_unique<Frozen>(file.parent_path()/(oldId+".json"),1024*1024,true);metadata.assign(sidecar->bytes.begin(),sidecar->bytes.end());}
 const auto key=digest(payload.identityPath+"\n"+digest(payload.bytes)+"\n"+metadata);
 const auto shortKey=key.substr(0,20); // Full SHA remains the durable ledger identity.
 const auto state=options.destination/"legacy-handoff-v1"/(key+".json");
 JsonObject ledger;
 if(present(state)){
  ledger=JsonObject::Parse(winrt::to_hstring(readText(state)));
  if(ledger.GetNamedString(L"source")!=winrt::to_hstring(payload.identityPath))throw std::runtime_error("Legacy migration identity conflict");
  if(ledger.GetNamedBoolean(L"done")){++result.skipped;return;}
 }
 // Preparation completes before any public recovery/backup file is published.
 const auto bytes=prepareCopy(payload.bytes,source,payload.time);checkpoint(options,"prepared");
 std::filesystem::path target;
 if(ledger.HasKey(L"target"))target=options.destination/std::filesystem::u8path(winrt::to_string(ledger.GetNamedString(L"target")));
 else{
  if(recovery)target=options.destination/"recovery"/("legacy-"+shortKey+".moonsprite");
  else{
   const bool flat=_wcsicmp(relative.extension().c_str(),L".bak")==0;const auto name=flat?relative.filename().u8string().substr(0,16)+"-legacy-"+shortKey+".moonsprite.bak":"backup-legacy-"+shortKey+".moonsprite";
   target=options.destination/"project-backups"/relative.parent_path()/std::filesystem::u8path(name);
  }
  // Never overwrite a pre-existing native copy, even if it occupies our name.
  unsigned collision=0;const auto base=target;const std::string suffix=_wcsicmp(base.extension().c_str(),L".bak")==0?".moonsprite.bak":".moonsprite";auto stem=base.filename().u8string();stem.resize(stem.size()-suffix.size());while(present(target)||present(target.parent_path()/(target.stem().u8string()+".json"))){if(++collision>1000)throw std::runtime_error("Too many migration destination conflicts");target=base.parent_path()/(stem+"-"+std::to_string(collision)+suffix);}
  ledger.SetNamedValue(L"source",JsonValue::CreateStringValue(winrt::to_hstring(payload.identityPath)));
  ledger.SetNamedValue(L"target",JsonValue::CreateStringValue(winrt::to_hstring(target.lexically_relative(options.destination).u8string())));
  ledger.SetNamedValue(L"hash",JsonValue::CreateStringValue(winrt::to_hstring(digest(bytes))));ledger.SetNamedValue(L"done",JsonValue::CreateBooleanValue(false));
  atomicText(state,winrt::to_string(ledger.Stringify()));
 }
 const auto normalized=resolved(target),root=resolved(options.destination);const auto within=normalized.lexically_relative(root);if(within.empty()||*within.begin()==L"..")throw std::runtime_error("Invalid migration ledger target");
 if(*within.begin()!=(recovery?L"recovery":L"project-backups")||target.filename().u8string().find(shortKey)==std::string::npos||digest(bytes)!=winrt::to_string(ledger.GetNamedString(L"hash")))throw std::runtime_error("Migration ledger does not match prepared content");
 std::filesystem::create_directories(target.parent_path());plainChain(target.parent_path());
 if(present(target)){
  Frozen prior(target,project::Limits{}.archiveBytes);if(digest(prior.bytes)!=winrt::to_string(ledger.GetNamedString(L"hash")))throw std::runtime_error("Migration destination changed; retained without overwrite");
 }
 if(recovery){
  auto manifest=project::readProjectManifest(std::make_shared<const Bytes>(bytes));project::RecoveryRecord record{target.stem().u8string(),manifest.name,stamp(payload.time)};
  // Legacy sidecars do not bind to a payload revision. Derive the complete
  // description from this frozen payload, including its own write timestamp;
  // never make fresh artwork expire because an interrupted old sidecar is stale.
  project::writeRecoveryFiles(target.parent_path(),record,bytes);
 }else if(!present(target)){
  io::AtomicWritePolicy policy;policy.domain="legacy-backup";io::commitAtomicBytes(target,bytes,policy);
 }
 if(!recovery){
  checkpoint(options,"backup-time");
  Handle copied(CreateFileW(target.c_str(),FILE_WRITE_ATTRIBUTES,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr));if(copied.value==INVALID_HANDLE_VALUE||!SetFileTime(copied.value,nullptr,nullptr,&payload.time))fail("Cannot retain legacy backup time");
 }
 checkpoint(options,"published");ledger.SetNamedValue(L"done",JsonValue::CreateBooleanValue(true));atomicText(state,winrt::to_string(ledger.Stringify()));
 if(recovery)++result.recovered;else ++result.backups;
}
// Preserve supported library files, with native palette identity adaptation.
// Malformed files remain isolated by existing catalog/decoder behavior.
void importResourceLibrary(const Options& options,Result& result,bool palettes,std::map<std::string,std::string>& paletteIds){
 const auto& sources=palettes?options.paletteSources:options.backgroundPresetSources;
 const auto& output=palettes?options.paletteDestination:options.backgroundPresetDestination;
 const std::size_t limit=(palettes?64ULL:32ULL)*1024*1024;
 const std::string kind=palettes?"palette":"background";
 if(sources.empty()||output.empty())return;
 const auto destination=resolved(output);
 std::set<std::filesystem::path> visited;
 std::set<std::string> reserved;
 try{if(palettes&&!options.paletteBuiltins.empty()&&present(options.paletteBuiltins))for(const auto& entry:std::filesystem::directory_iterator(options.paletteBuiltins))if(entry.is_regular_file()&&nativePalettePath(entry.path())){auto name=entry.path().filename().u8string();name.resize(name.size()-13);reserved.insert(std::move(name));}}catch(const std::exception& e){result.errors.push_back(e.what());return;}
 for(const auto& source:sources)try{
  if(source.empty()||!present(source))continue;const auto origin=resolved(source);
  if(!visited.insert(origin).second)continue;plainChain(origin);
  if(inside(origin,destination)||inside(destination,origin)||inside(origin,options.destination)||inside(options.destination,origin))throw std::runtime_error("Background resource roots must be separate");
  // Seed the native defaults first; a later seed pass cannot overwrite imports.
  std::filesystem::create_directories(destination);plainChain(destination);if(!palettes)BackgroundPresetLibrary library(destination);
  std::set<std::string> sourceIds=reserved;auto used=palettes?PaletteLibrary(destination,options.paletteBuiltins).list():std::vector<StoredPalette>{};
  std::vector<std::filesystem::path> files;
  for(const auto& entry:std::filesystem::directory_iterator(origin)){
   if(files.size()>=10000)throw std::runtime_error("Background import exceeds file count budget");
   plain(entry.path());if(!entry.is_regular_file())continue;auto ext=entry.path().extension().wstring();for(auto& c:ext)if(c>=L'A'&&c<=L'Z')c+=32;
   if(palettes){if(!nativePalettePath(entry.path())&&!supportedPaletteImportPath(entry.path()))continue;}else if(ext!=L".png"&&ext!=L".jpg"&&ext!=L".jpeg"&&ext!=L".webp"&&ext!=L".bmp"&&ext!=L".gif")continue;
   if(entry.file_size()>limit)continue;files.push_back(entry.path());
  }
  std::sort(files.begin(),files.end());
  for(const auto& file:files)try{
   Frozen payload(file,limit,true);const auto hash=digest(payload.bytes);auto bytes=payload.bytes;
   std::optional<StoredPalette> palette;
   if(palettes&&nativePalettePath(file))try{palette=decodeStoredPalette(std::string(bytes.begin(),bytes.end()));}catch(const std::exception&){} // Keep malformed originals; existing list isolates them.
   if(palette&&!sourceIds.insert(palette->id).second){++result.skipped;continue;}
   const auto key=digest((palettes?std::string("palette-resource"):std::string("background-preset"))+"\n"+destination.u8string()+"\n"+payload.identityPath+"\n"+hash);
   const auto state=options.destination/"legacy-handoff-v1"/(key+".json");JsonObject ledger;
   if(present(state)){ledger=JsonObject::Parse(winrt::to_hstring(readText(state)));if(ledger.GetNamedString(L"source")!=winrt::to_hstring(payload.identityPath)||ledger.GetNamedString(L"hash")!=winrt::to_hstring(hash))throw std::runtime_error("Background migration identity conflict");if(ledger.GetNamedBoolean(L"done")){if(palettes){const auto target=std::filesystem::u8path(winrt::to_string(ledger.GetNamedString(L"target")));if(resolved(target).parent_path()!=destination)throw std::runtime_error("Palette target outside library");paletteIds.emplace(palette?palette->id:externalPaletteId(file),palette?winrt::to_string(ledger.GetNamedString(L"paletteId")):externalPaletteId(target));}++result.skipped;continue;}}
   checkpoint(options,(kind+"-prepared").c_str());std::filesystem::path target;std::string mappedId=palette?palette->id:std::string{};
   if(ledger.HasKey(L"target"))target=std::filesystem::u8path(winrt::to_string(ledger.GetNamedString(L"target")));
   else{
    target=destination/(palette?palette->id+".palette.json":file.filename().u8string());unsigned collision=0;
    // A native palette's identity is inside JSON, independent of the filename.
    // Resolve conflicting IDs before publishing so both variants stay visible.
    if(palette){const auto existing=std::find_if(used.begin(),used.end(),[&](const auto& item){return item.id==palette->id;});if(existing!=used.end()&&!existing->builtIn){Frozen prior(existing->path,limit,true);if(prior.bytes==bytes)target=existing->path;else collision=1;}}
    auto remap=[&]{if(!palette)return;mappedId=target.filename().u8string().substr(0,target.filename().u8string().size()-13);auto object=JsonObject::Parse(winrt::to_hstring(std::string(payload.bytes.begin(),payload.bytes.end())));object.SetNamedValue(L"id",JsonValue::CreateStringValue(winrt::to_hstring(mappedId)));const auto text=winrt::to_string(object.Stringify());bytes.assign(text.begin(),text.end());};
    if(collision){target=destination/("legacy-"+key.substr(0,20)+".palette.json");remap();}
    while(present(target)){
     plainChain(target);Frozen current(target,limit,true);if(current.bytes==bytes)break;
     if(++collision>1000)throw std::runtime_error("Too many background preset conflicts");
     // Short basename avoids extending an already long legacy filename.
     target=destination/("legacy-"+key.substr(0,20)+(collision>1?"-"+std::to_string(collision):std::string{})+(palette?std::string(".palette.json"):file.extension().u8string()));remap();
    }
    ledger.SetNamedValue(L"source",JsonValue::CreateStringValue(winrt::to_hstring(payload.identityPath)));ledger.SetNamedValue(L"hash",JsonValue::CreateStringValue(winrt::to_hstring(hash)));ledger.SetNamedValue(L"target",JsonValue::CreateStringValue(winrt::to_hstring(target.u8string())));if(palette)ledger.SetNamedValue(L"paletteId",JsonValue::CreateStringValue(winrt::to_hstring(mappedId)));ledger.SetNamedValue(L"outputHash",JsonValue::CreateStringValue(winrt::to_hstring(digest(bytes))));ledger.SetNamedValue(L"done",JsonValue::CreateBooleanValue(false));atomicText(state,winrt::to_string(ledger.Stringify()));
   }
   if(palette&&ledger.HasKey(L"paletteId")){mappedId=winrt::to_string(ledger.GetNamedString(L"paletteId"));if(mappedId!=palette->id){auto object=JsonObject::Parse(winrt::to_hstring(std::string(payload.bytes.begin(),payload.bytes.end())));object.SetNamedValue(L"id",JsonValue::CreateStringValue(winrt::to_hstring(mappedId)));const auto text=winrt::to_string(object.Stringify());bytes.assign(text.begin(),text.end());}}
   if(ledger.HasKey(L"outputHash")&&ledger.GetNamedString(L"outputHash")!=winrt::to_hstring(digest(bytes)))throw std::runtime_error("Resource prepared output changed");
   if(resolved(target).parent_path()!=destination)throw std::runtime_error("Background ledger target is outside library");
   if(present(target)){plainChain(target);Frozen current(target,limit,true);if(current.bytes!=bytes)throw std::runtime_error("Background destination changed; retained without overwrite");}
   else{plainChain(destination);io::AtomicWritePolicy policy;const auto domain="legacy-"+kind;policy.domain=domain.c_str();io::commitAtomicBytes(target,bytes,policy);}
   checkpoint(options,(kind+"-published").c_str());ledger.SetNamedValue(L"done",JsonValue::CreateBooleanValue(true));atomicText(state,winrt::to_string(ledger.Stringify()));if(palettes){++result.palettes;StoredPalette published;if(palette)published=*palette;published.id=palette?mappedId:externalPaletteId(target);published.path=target;paletteIds.emplace(palette?palette->id:externalPaletteId(file),published.id);used.push_back(std::move(published));}else ++result.backgroundPresets;
  }catch(const std::exception& e){result.errors.push_back(file.u8string()+": "+e.what());}
 }catch(const std::exception& e){result.errors.push_back(source.u8string()+": "+e.what());}
}
bool brushPng(const std::filesystem::path& file){auto ext=file.extension().wstring();for(auto& c:ext)if(c>=L'A'&&c<=L'Z')c+=32;const auto name=file.filename().u8string();return ext==L".png"&&name.find("..")==std::string::npos;}
std::vector<std::string> brushOrder(const Bytes& bytes){std::vector<std::string> result;try{for(auto v:JsonArray::Parse(winrt::to_hstring(std::string(bytes.begin(),bytes.end())))){if(v.ValueType()!=JsonValueType::String)return {};result.push_back(winrt::to_string(v.GetString()));}}catch(...){return {};}return result;}
void collectBrushPaths(const std::filesystem::path& root,std::vector<std::filesystem::path>& files,std::vector<std::filesystem::path>& folders){
 if(!present(root))return;plainChain(root);
 for(const auto& entry:std::filesystem::recursive_directory_iterator(root)){
  plain(entry.path());if(files.size()+folders.size()>=10000)throw std::runtime_error("Brush migration exceeds entry budget");
  if(entry.is_directory())folders.push_back(entry.path());else if(entry.is_regular_file()&&brushPng(entry.path()))files.push_back(entry.path());
 }
}
void importBrushLibrary(const Options& options,Result& result,std::map<std::string,std::string>& identities){
 if(options.brushSources.empty()||options.brushDestination.empty())return;const auto errorsBefore=result.errors.size();identities[""]="complete";const auto destination=resolved(options.brushDestination);std::set<std::filesystem::path> visited;std::set<std::string> reservedIds;
 // Historical target identities remain reserved after an imported PNG is deleted.
 // Otherwise a later resource/version could silently reuse its ID and selection.
 try{const auto states=options.destination/"legacy-handoff-v1";if(present(states))for(const auto& entry:std::filesystem::directory_iterator(states)){if(entry.path().extension()!=L".json")continue;plain(entry.path());if(!entry.is_regular_file())continue;const auto bytes=readText(entry.path());if(bytes.find("\"metadataHash\"")==std::string::npos)continue;const auto prior=JsonObject::Parse(winrt::to_hstring(bytes));if(!prior.HasKey(L"metadataHash")||!prior.HasKey(L"target"))continue;const auto target=std::filesystem::u8path(winrt::to_string(prior.GetNamedString(L"target")));const auto relative=resolved(target).lexically_relative(destination);if(!relative.empty()&&*relative.begin()!=L".."&&brushPng(target))reservedIds.insert(target.filename().u8string());}}catch(const std::exception& e){result.errors.push_back(std::string("Cannot recover brush identity reservations: ")+e.what());identities[""]="incomplete";return;}

 for(const auto& source:options.brushSources)try{
  if(source.empty()||!present(source))continue;const auto origin=resolved(source);if(!visited.insert(origin).second)continue;plainChain(origin);
  if(inside(origin,destination)||inside(destination,origin)||inside(origin,options.destination)||inside(options.destination,origin))throw std::runtime_error("Brush source/destination must be separate");
  std::vector<std::filesystem::path> files,folders;collectBrushPaths(origin,files,folders);
  std::unique_ptr<Frozen> sourceOrder;std::vector<std::string> oldOrder;
  if(present(origin/".brush-order.json")){sourceOrder=std::make_unique<Frozen>(origin/".brush-order.json",1024*1024,true);oldOrder=brushOrder(sourceOrder->bytes);}
  auto rank=[&](const auto& path){const auto at=std::find(oldOrder.begin(),oldOrder.end(),path.filename().u8string());return std::size_t(at-oldOrder.begin());};
  std::stable_sort(files.begin(),files.end(),[&](const auto& a,const auto& b){if(rank(a)!=rank(b))return rank(a)<rank(b);if(a.stem()!=b.stem())return a.stem().u8string()<b.stem().u8string();return a.filename().u8string()<b.filename().u8string();});
  std::filesystem::create_directories(destination);plainChain(destination);
  // Persist folder mapping too: a native file occupying an old folder name
  // must retain both entries, including all descendants and empty folders.
  std::map<std::filesystem::path,std::filesystem::path> folderTargets;folderTargets[{}]=destination;
  std::sort(folders.begin(),folders.end());for(const auto& folder:folders){
   const auto relative=folder.lexically_relative(origin);const auto key=digest("brush-folder\n"+folder.u8string()+"\n"+destination.u8string());const auto state=options.destination/"legacy-handoff-v1"/(key+".folder.json");
   const auto parent=folderTargets.at(relative.parent_path());auto target=parent/folder.filename();
   if(present(state)){const auto ledger=JsonObject::Parse(winrt::to_hstring(readText(state)));target=std::filesystem::u8path(winrt::to_string(ledger.GetNamedString(L"target")));const auto mapped=resolved(target).lexically_relative(destination);if(mapped.empty()||*mapped.begin()==L"..")throw std::runtime_error("Brush folder ledger outside library");folderTargets[relative]=target;continue;}
   if(present(target)){plainChain(target);if(!std::filesystem::is_directory(target)){unsigned collision=0;do{target=parent/("legacy-folder-"+key.substr(0,20)+(collision?"-"+std::to_string(collision):std::string{}));if(++collision>1000)throw std::runtime_error("Too many brush folder conflicts");}while(present(target));}}
   std::filesystem::create_directories(target);plainChain(target);JsonObject ledger;ledger.SetNamedValue(L"target",JsonValue::CreateStringValue(winrt::to_hstring(target.u8string())));atomicText(state,winrt::to_string(ledger.Stringify()));folderTargets[relative]=target;
  }
  std::vector<std::filesystem::path> currentFiles,currentFolders;collectBrushPaths(destination,currentFiles,currentFolders);std::set<std::string> usedIds=reservedIds;for(const auto& file:currentFiles)usedIds.insert(file.filename().u8string());
  std::unique_ptr<Frozen> currentOrder;std::vector<std::string> nextOrder;
  if(present(destination/".brush-order.json")){currentOrder=std::make_unique<Frozen>(destination/".brush-order.json",1024*1024,true);nextOrder=brushOrder(currentOrder->bytes);}
  const bool hadOrder=bool(currentOrder);const auto orderBefore=currentOrder?currentOrder->bytes:Bytes{};
  // Read guard is released before the atomic replacement of this native file.
  currentOrder.reset();std::sort(currentFiles.begin(),currentFiles.end(),[](const auto& a,const auto& b){return std::make_pair(a.stem().u8string(),a.filename().u8string())<std::make_pair(b.stem().u8string(),b.filename().u8string());});
  for(const auto& file:currentFiles){const auto id=file.filename().u8string();if(std::find(nextOrder.begin(),nextOrder.end(),id)==nextOrder.end())nextOrder.push_back(id);}
  std::vector<std::pair<std::filesystem::path,JsonObject>> pending;
  for(const auto& file:files)try{
   Frozen png(file,64ULL*1024*1024,true);auto metadataPath=file;metadataPath.replace_extension(L".meta.json");std::unique_ptr<Frozen> metadata;if(present(metadataPath))metadata=std::make_unique<Frozen>(metadataPath,1024*1024,true);
   const auto metadataHash=metadata?digest(metadata->bytes):std::string("absent");const auto key=digest("brush-resource\n"+destination.u8string()+"\n"+png.identityPath+"\n"+digest(png.bytes)+"\n"+metadataHash);const auto state=options.destination/"legacy-handoff-v1"/(key+".json");JsonObject ledger;
   if(present(state)){ledger=JsonObject::Parse(winrt::to_hstring(readText(state)));if(ledger.GetNamedString(L"source")!=winrt::to_hstring(png.identityPath)||ledger.GetNamedString(L"hash")!=winrt::to_hstring(digest(png.bytes))||ledger.GetNamedString(L"metadataHash")!=winrt::to_hstring(metadataHash))throw std::runtime_error("Brush migration identity conflict");if(ledger.GetNamedBoolean(L"done")){const auto prior=std::filesystem::u8path(winrt::to_string(ledger.GetNamedString(L"target")));const auto relative=resolved(prior).lexically_relative(destination);if(relative.empty()||*relative.begin()==L".."||!brushPng(prior))throw std::runtime_error("Brush identity ledger target is outside library");identities.emplace(file.filename().u8string(),prior.filename().u8string());++result.skipped;continue;}}
   checkpoint(options,"brush-prepared");std::filesystem::path target;
   if(ledger.HasKey(L"target"))target=std::filesystem::u8path(winrt::to_string(ledger.GetNamedString(L"target")));
   else{
    target=folderTargets.at(file.lexically_relative(origin).parent_path())/file.filename();auto side=target;side.replace_extension(L".meta.json");bool same=false;
    if(present(target)){plainChain(target);Frozen prior(target,64ULL*1024*1024,true);if(prior.bytes==png.bytes){if(metadata&&present(side)){Frozen priorMeta(side,1024*1024,true);same=priorMeta.bytes==metadata->bytes;}else same=!metadata&&!present(side);}}
    if(!same&&(usedIds.count(target.filename().u8string())||present(target)||present(side))){unsigned collision=0;do{target=folderTargets.at(file.lexically_relative(origin).parent_path())/("legacy-"+key.substr(0,20)+(collision?"-"+std::to_string(collision):std::string{})+file.extension().u8string());side=target;side.replace_extension(L".meta.json");if(++collision>1000)throw std::runtime_error("Too many brush conflicts");}while(usedIds.count(target.filename().u8string())||present(target)||present(side));}
    ledger.SetNamedValue(L"source",JsonValue::CreateStringValue(winrt::to_hstring(png.identityPath)));ledger.SetNamedValue(L"hash",JsonValue::CreateStringValue(winrt::to_hstring(digest(png.bytes))));ledger.SetNamedValue(L"metadataHash",JsonValue::CreateStringValue(winrt::to_hstring(metadataHash)));ledger.SetNamedValue(L"target",JsonValue::CreateStringValue(winrt::to_hstring(target.u8string())));ledger.SetNamedValue(L"done",JsonValue::CreateBooleanValue(false));atomicText(state,winrt::to_string(ledger.Stringify()));
   }
   const auto relative=resolved(target).lexically_relative(destination);if(relative.empty()||*relative.begin()==L".."||!brushPng(target))throw std::runtime_error("Brush ledger target is outside library");
   std::filesystem::create_directories(target.parent_path());plainChain(target.parent_path());auto side=target;side.replace_extension(L".meta.json");
   auto publish=[&](const auto& path,const Bytes& data){if(present(path)){plainChain(path);Frozen prior(path,64ULL*1024*1024,true);if(prior.bytes!=data)throw std::runtime_error("Brush destination changed; retained without overwrite");}else{io::AtomicWritePolicy policy;policy.domain="legacy-brush";io::commitAtomicBytes(path,data,policy);}};
   if(metadata)publish(side,metadata->bytes);else if(present(side))throw std::runtime_error("Unexpected brush metadata; retained without overwrite");checkpoint(options,"brush-metadata");publish(target,png.bytes);checkpoint(options,"brush-published");
   const auto id=target.filename().u8string();identities.emplace(file.filename().u8string(),id);usedIds.insert(id);nextOrder.erase(std::remove(nextOrder.begin(),nextOrder.end(),id),nextOrder.end());nextOrder.push_back(id);pending.emplace_back(state,std::move(ledger));
  }catch(const std::exception& e){result.errors.push_back(file.u8string()+": "+e.what());}
  if(!pending.empty()){
   if(present(destination/".brush-order.json")!=hadOrder)throw std::runtime_error("Native brush order changed during migration; retry preserves new order");
   if(hadOrder){Frozen current(destination/".brush-order.json",1024*1024,true);if(current.bytes!=orderBefore)throw std::runtime_error("Native brush order changed during migration; retry preserves new order");}
   JsonArray order;for(const auto& id:nextOrder)order.Append(JsonValue::CreateStringValue(winrt::to_hstring(id)));atomicText(destination/".brush-order.json",winrt::to_string(order.Stringify()));checkpoint(options,"brush-order");
   for(auto& [state,ledger]:pending){ledger.SetNamedValue(L"done",JsonValue::CreateBooleanValue(true));atomicText(state,winrt::to_string(ledger.Stringify()));++result.brushes;}
  }
 }catch(const std::exception& e){result.errors.push_back(source.u8string()+": "+e.what());}
 if(result.errors.size()!=errorsBefore)identities[""]="incomplete";
}
void importWorkspaces(const Options& options,Result& result,std::map<std::string,std::string>& workspaceIds){
 const auto errorsBefore=result.errors.size();
 auto remember=[&](const Frozen& payload,const JsonObject& ledger){const auto old=JsonObject::Parse(winrt::to_hstring(std::string(payload.bytes.begin(),payload.bytes.end())));const auto id=winrt::to_string(old.GetNamedString(L"id")),mapped=winrt::to_string(ledger.GetNamedString(L"id"));if(mapped.rfind("legacy-",0)!=0||mapped.size()>96||mapped.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_")!=std::string::npos)throw std::runtime_error("Invalid imported workspace identity");auto [at,inserted]=workspaceIds.emplace(id,mapped);if(!inserted&&at->second!=mapped)at->second.clear();};
 if(options.workspaceSources.empty())return;
 for(const auto& source:options.workspaceSources)try{
  if(source.empty()||!present(source))continue;const auto origin=resolved(source);plainChain(origin);const auto destination=resolved(options.destination/"workspaces");
  if(inside(origin,options.destination)||inside(options.destination,origin))throw std::runtime_error("Workspace roots must be separate");
  std::vector<std::filesystem::path> files;for(const auto& entry:std::filesystem::directory_iterator(origin)){plain(entry.path());const auto name=entry.path().filename().u8string();if(entry.is_regular_file()&&name.size()>15&&name.substr(name.size()-15)==".workspace.json")files.push_back(entry.path());if(files.size()>10000)throw std::runtime_error("Workspace import exceeds entry budget");}
  std::sort(files.begin(),files.end());for(const auto& file:files)try{
   Frozen payload(file,2*1024*1024);const auto key=digest("workspace-json\n"+destination.u8string()+"\n"+payload.identityPath+"\n"+digest(payload.bytes));const auto state=options.destination/"legacy-handoff-v1"/(key+".json");JsonObject ledger;
   if(present(state)){ledger=JsonObject::Parse(winrt::to_hstring(readText(state)));if(ledger.GetNamedString(L"source")!=winrt::to_hstring(payload.identityPath))throw std::runtime_error("Workspace source identity conflict");if(ledger.GetNamedBoolean(L"done")){remember(payload,ledger);++result.skipped;continue;}}
   if(!options.convertWorkspace)throw std::runtime_error("Native workspace converter unavailable; source retained");
   std::string id="legacy-"+key.substr(0,20);std::filesystem::path target;
   if(ledger.HasKey(L"target")){target=std::filesystem::u8path(winrt::to_string(ledger.GetNamedString(L"target")));id=winrt::to_string(ledger.GetNamedString(L"id"));}
   else{target=destination/(id+".workspace.native");unsigned collision=0;while(present(target)){if(++collision>1000)throw std::runtime_error("Too many workspace conflicts");id="legacy-"+key.substr(0,20)+"-"+std::to_string(collision);target=destination/(id+".workspace.native");}}
   const auto converted=options.convertWorkspace(std::string(payload.bytes.begin(),payload.bytes.end()),id);const Bytes bytes(converted.begin(),converted.end());checkpoint(options,"workspace-prepared");
   if(!ledger.HasKey(L"target")){ledger.SetNamedValue(L"source",JsonValue::CreateStringValue(winrt::to_hstring(payload.identityPath)));ledger.SetNamedValue(L"target",JsonValue::CreateStringValue(winrt::to_hstring(target.u8string())));ledger.SetNamedValue(L"id",JsonValue::CreateStringValue(winrt::to_hstring(id)));ledger.SetNamedValue(L"hash",JsonValue::CreateStringValue(winrt::to_hstring(digest(bytes))));ledger.SetNamedValue(L"done",JsonValue::CreateBooleanValue(false));atomicText(state,winrt::to_string(ledger.Stringify()));}
   if(resolved(target).parent_path()!=destination||target.filename()!=std::filesystem::path(id+".workspace.native")||ledger.GetNamedString(L"hash")!=winrt::to_hstring(digest(bytes)))throw std::runtime_error("Workspace ledger/prepared layout changed");
   std::filesystem::create_directories(destination);plainChain(destination);if(present(target)){Frozen prior(target,2*1024*1024);if(prior.bytes!=bytes)throw std::runtime_error("Native workspace changed; retained without overwrite");}else{io::AtomicWritePolicy policy;policy.domain="legacy-workspace";io::commitAtomicBytes(target,bytes,policy);}
   checkpoint(options,"workspace-published");ledger.SetNamedValue(L"done",JsonValue::CreateBooleanValue(true));atomicText(state,winrt::to_string(ledger.Stringify()));remember(payload,ledger);++result.workspaces;
  }catch(const std::exception& e){result.errors.push_back(file.u8string()+": "+e.what());}
 }catch(const std::exception& e){result.errors.push_back(source.u8string()+": "+e.what());}
 if(result.errors.size()!=errorsBefore)workspaceIds[""]="incomplete";
}
// Legacy script/font catalogs list top-level resources. Reuse the same frozen
// byte-preserving handoff; runtime decoding budgets remain in their loaders.
void importFlatLibrary(const Options& options,Result& result,bool fonts){
 const auto& sources=fonts?options.fontSources:options.scriptSources;const auto& output=fonts?options.fontDestination:options.scriptDestination;const std::string kind=fonts?"font":"script";
 if(sources.empty()||output.empty())return;
 const auto destination=resolved(output);std::set<std::filesystem::path> visited;
 for(const auto& source:sources)try{
  if(source.empty()||!present(source))continue;const auto origin=resolved(source);if(!visited.insert(origin).second)continue;plainChain(origin);
  if(inside(origin,destination)||inside(destination,origin)||inside(origin,options.destination)||inside(options.destination,origin))throw std::runtime_error("Resource roots must be separate");
  std::filesystem::create_directories(destination);plainChain(destination);
  std::vector<std::filesystem::path> files;for(const auto& entry:std::filesystem::directory_iterator(origin)){auto ext=entry.path().extension().wstring();for(auto& c:ext)if(c>=L'A'&&c<=L'Z')c+=32;if(fonts?(ext!=L".ttf"&&ext!=L".ttc"&&ext!=L".otf"&&ext!=L".woff"&&ext!=L".woff2"):ext!=L".lua")continue;plain(entry.path());if(entry.is_regular_file())files.push_back(entry.path());}std::sort(files.begin(),files.end());
  for(const auto& file:files)try{
   Frozen payload(file,std::numeric_limits<std::size_t>::max(),true,false);const auto hash=hashFrozen(payload);const auto key=digest((fonts?std::string("text-font\n"):std::string("lua-script\n"))+destination.u8string()+"\n"+payload.identityPath+"\n"+hash);const auto state=options.destination/"legacy-handoff-v1"/(key+".json");JsonObject ledger;
   if(present(state)){ledger=JsonObject::Parse(winrt::to_hstring(readText(state)));if(ledger.GetNamedString(L"source")!=winrt::to_hstring(payload.identityPath)||ledger.GetNamedString(L"hash")!=winrt::to_hstring(hash))throw std::runtime_error("Resource migration identity conflict");if(ledger.GetNamedBoolean(L"done")){++result.skipped;continue;}}
   checkpoint(options,(kind+"-prepared").c_str());std::filesystem::path target;
   auto matches=[&](const std::filesystem::path& path){plainChain(path);if(!std::filesystem::is_regular_file(path))return false;Frozen prior(path,std::numeric_limits<std::size_t>::max(),true,false);return prior.size==payload.size&&hashFrozen(prior)==hash;};
   if(ledger.HasKey(L"target"))target=std::filesystem::u8path(winrt::to_string(ledger.GetNamedString(L"target")));
   else{
    target=destination/file.filename();unsigned collision=0;while(present(target)&&!matches(target)){if(++collision>1000)throw std::runtime_error("Too many resource conflicts");target=destination/("legacy-"+key.substr(0,20)+(collision>1?"-"+std::to_string(collision):std::string{})+file.extension().u8string());}
    ledger.SetNamedValue(L"source",JsonValue::CreateStringValue(winrt::to_hstring(payload.identityPath)));ledger.SetNamedValue(L"hash",JsonValue::CreateStringValue(winrt::to_hstring(hash)));ledger.SetNamedValue(L"target",JsonValue::CreateStringValue(winrt::to_hstring(target.u8string())));ledger.SetNamedValue(L"done",JsonValue::CreateBooleanValue(false));atomicText(state,winrt::to_string(ledger.Stringify()));
   }
   if(resolved(target).parent_path()!=destination)throw std::runtime_error("Resource ledger target outside library");
   if(present(target)){if(!matches(target))throw std::runtime_error("Native resource changed; retained without overwrite");}
   else{plainChain(destination);io::AtomicWritePolicy policy;const auto domain="legacy-"+kind;policy.domain=domain.c_str();io::commitAtomicStream(apiPath(target),payload.size,[&](std::uint64_t offset,std::uint8_t* buffer,std::size_t count){readFrozenChunk(payload,offset,buffer,count);},policy);}
   checkpoint(options,(kind+"-published").c_str());ledger.SetNamedValue(L"done",JsonValue::CreateBooleanValue(true));atomicText(state,winrt::to_string(ledger.Stringify()));if(fonts)++result.fonts;else ++result.scripts;
  }catch(const std::exception& e){result.errors.push_back(file.u8string()+": "+e.what());}
 }catch(const std::exception& e){result.errors.push_back(source.u8string()+": "+e.what());}
}
// Gallery projects require the existing portability conversion, unlike raw libraries.
void importGallery(const Options& options,Result& result,std::map<std::string,std::string>& paths){
 if(options.gallerySources.empty()||options.galleryDestination.empty())return;
 const auto destination=resolved(options.galleryDestination);std::set<std::filesystem::path> visited;
 for(const auto& source:options.gallerySources)if(!source.data.empty()){const auto origin=resolved(source.data);if(inside(origin,destination)||inside(destination,origin)||inside(origin,options.destination)||inside(options.destination,origin)){result.errors.push_back("Gallery roots must be separate");return;}}
 try{
  const auto marker=options.destination/"builtin-example-installed.v1";
  if(present(marker))plainChain(marker);if(present(destination))plainChain(destination);if(!present(marker))for(const auto& source:options.sources){const auto old=source.data/"builtin-example-installed.v1";if(present(old)&&gallery::read(old).find("deleted")==0){atomicText(marker,"deleted");break;}}
  if(!options.galleryBuiltin.empty())gallery::ensureExample(destination,marker,options.galleryBuiltin,[](const auto& p,const auto& bytes){io::commitAtomicBytes(p,bytes);});
 }catch(const std::exception& e){result.errors.push_back(e.what());return;}
 for(const auto& source:options.gallerySources)try{
  if(source.data.empty()||!present(source.data))continue;const auto origin=resolved(source.data);if(!visited.insert(origin).second)continue;plainChain(origin);
  if(inside(origin,destination)||inside(destination,origin)||inside(origin,options.destination)||inside(options.destination,origin))throw std::runtime_error("Gallery roots must be separate");std::filesystem::create_directories(destination);plainChain(destination);
  std::vector<std::filesystem::path> files;for(const auto& entry:std::filesystem::directory_iterator(origin))if(gallery::projectFile(entry.path())){plain(entry.path());if(entry.is_regular_file())files.push_back(entry.path());}std::sort(files.begin(),files.end());
  for(const auto& file:files)try{
   Frozen payload(file,project::Limits{}.archiveBytes);const auto hash=digest(payload.bytes);const auto key=digest("gallery-project\n"+destination.u8string()+"\n"+payload.identityPath+"\n"+hash);const auto state=options.destination/"legacy-handoff-v1"/(key+".json");JsonObject ledger;
   if(present(state)){ledger=JsonObject::Parse(winrt::to_hstring(readText(state)));if(ledger.GetNamedString(L"source")!=winrt::to_hstring(payload.identityPath)||ledger.GetNamedString(L"hash")!=winrt::to_hstring(hash))throw std::runtime_error("Gallery identity conflict");if(ledger.GetNamedBoolean(L"done")){const auto target=resolved(std::filesystem::u8path(winrt::to_string(ledger.GetNamedString(L"target"))));if(target.parent_path()!=destination)throw std::runtime_error("Gallery ledger target outside library");paths[resolved(file).u8string()]=target.u8string();++result.skipped;continue;}}
   const auto bytes=prepareCopy(payload.bytes,source,payload.time);const auto outputHash=digest(bytes);checkpoint(options,"gallery-prepared");std::filesystem::path target;
   auto matches=[&](const auto& p){plainChain(p);if(!std::filesystem::is_regular_file(p))return false;Frozen prior(p,project::Limits{}.archiveBytes);return prior.bytes==bytes;};
   if(ledger.HasKey(L"target"))target=std::filesystem::u8path(winrt::to_string(ledger.GetNamedString(L"target")));
   else{target=destination/file.filename();unsigned collision=0;while(present(target)&&!matches(target)){if(++collision>1000)throw std::runtime_error("Too many gallery conflicts");target=destination/("legacy-"+key.substr(0,20)+(collision>1?"-"+std::to_string(collision):std::string{})+".moonsprite");}ledger.SetNamedValue(L"source",JsonValue::CreateStringValue(winrt::to_hstring(payload.identityPath)));ledger.SetNamedValue(L"hash",JsonValue::CreateStringValue(winrt::to_hstring(hash)));ledger.SetNamedValue(L"outputHash",JsonValue::CreateStringValue(winrt::to_hstring(outputHash)));ledger.SetNamedValue(L"retainTime",JsonValue::CreateBooleanValue(!present(target)));ledger.SetNamedValue(L"target",JsonValue::CreateStringValue(winrt::to_hstring(target.u8string())));ledger.SetNamedValue(L"done",JsonValue::CreateBooleanValue(false));atomicText(state,winrt::to_string(ledger.Stringify()));}
   if(resolved(target).parent_path()!=destination||ledger.GetNamedString(L"outputHash")!=winrt::to_hstring(outputHash))throw std::runtime_error("Gallery prepared output changed");
   if(present(target)){if(!matches(target))throw std::runtime_error("Native gallery project changed; retained");}else{io::AtomicWritePolicy policy;policy.domain="legacy-gallery";io::commitAtomicBytes(apiPath(target),bytes,policy);}
   if(ledger.GetNamedBoolean(L"retainTime")){checkpoint(options,"gallery-time");Handle copied(CreateFileW(apiPath(target).c_str(),FILE_WRITE_ATTRIBUTES,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr));if(copied.value==INVALID_HANDLE_VALUE||!SetFileTime(copied.value,nullptr,nullptr,&payload.time))fail("Cannot retain gallery time");}
   checkpoint(options,"gallery-published");ledger.SetNamedValue(L"done",JsonValue::CreateBooleanValue(true));atomicText(state,winrt::to_string(ledger.Stringify()));paths[resolved(file).u8string()]=resolved(target).u8string();++result.galleryProjects;
  }catch(const std::exception& e){result.errors.push_back(file.u8string()+": "+e.what());}
 }catch(const std::exception& e){result.errors.push_back(source.data.u8string()+": "+e.what());}
}
// Frozen installed-directory handoff. Package bytes are never executed here.
void importExtensions(const Options& options,Result& result){
 if(options.extensionSources.empty()||options.extensionDestination.empty())return;
 for(const auto& source:options.extensionSources)try{
  if(!present(source))continue;const auto origin=apiPath(source),destination=apiPath(options.extensionDestination);plainChain(origin);if(inside(origin,destination)||inside(destination,origin))throw std::runtime_error("Legacy/native extension roots must be separate");if(!options.validateExtension||!options.mergeExtensionState)throw std::runtime_error("Native extension inspector unavailable");
  std::unique_ptr<Frozen> state;std::string sourceState="{}";if(present(origin/".state.json")){state=std::make_unique<Frozen>(origin/".state.json",std::numeric_limits<std::size_t>::max());sourceState.assign(state->bytes.begin(),state->bytes.end());}
  for(const auto& directory:std::filesystem::directory_iterator(origin))try{
   plain(directory.path());if(!directory.is_directory()||directory.path().filename().wstring().front()==L'.')continue;const auto id=directory.path().filename().u8string();const auto package=directory.path();
   // Freeze undeclared files too: legacy sideload directories can contain resources.
   auto names=[&]{std::set<std::filesystem::path> result;for(const auto& entry:std::filesystem::recursive_directory_iterator(package)){plain(entry.path());if(!entry.is_directory()&&!entry.is_regular_file())throw std::runtime_error("Extension entry must be an ordinary file/directory");result.insert(entry.path().lexically_relative(package));}return result;};
   const auto before=names();std::map<std::filesystem::path,std::unique_ptr<Frozen>> files;std::string identity=origin.u8string()+"\n"+id+"\n"+sourceState+"\n";
   for(const auto& relative:before){if(!std::filesystem::is_regular_file(package/relative)){identity+="directory:"+relative.u8string()+"\n";continue;}auto frozen=std::make_unique<Frozen>(package/relative,std::numeric_limits<std::size_t>::max(),true,false);frozen->contentHash=hashFrozen(*frozen);identity+=relative.u8string()+":"+frozen->contentHash+"\n";files.emplace(relative,std::move(frozen));}
   if(names()!=before)throw std::runtime_error("Legacy extension changed during snapshot");options.validateExtension(origin,id);if(names()!=before)throw std::runtime_error("Legacy extension changed during validation");const auto key=digest("extension-installed-v1\n"+destination.u8string()+"\n"+identity);const auto ledgerPath=options.destination/"legacy-handoff-v1"/(key+".json");JsonObject ledger;
   if(present(ledgerPath)){ledger=JsonObject::Parse(winrt::to_hstring(readText(ledgerPath)));if(ledger.GetNamedBoolean(L"done")){++result.skipped;continue;}}
   const auto stageRoot=destination/(".legacy-handoff-"+key),staged=stageRoot/directory.path().filename(),prepared=stageRoot/"prepared.json";
   if(present(prepared)&&!present(staged)){ledger.SetNamedValue(L"done",JsonValue::CreateBooleanValue(true));atomicText(ledgerPath,winrt::to_string(ledger.Stringify()));++result.skipped;continue;}
   const auto target=destination/directory.path().filename();const auto reservation=options.destination/"legacy-handoff-v1"/(digest("extension-id-v1\n"+destination.u8string()+"\n"+id)+".extension-id.json");if(!ledger.HasKey(L"done")){const bool reserved=present(reservation)&&readText(reservation)!=key;ledger.SetNamedValue(L"seed",JsonValue::CreateBooleanValue(!present(target)&&!reserved));if(!present(reservation))atomicText(reservation,key);ledger.SetNamedValue(L"done",JsonValue::CreateBooleanValue(false));atomicText(ledgerPath,winrt::to_string(ledger.Stringify()));}
   auto populate=[&](const std::filesystem::path& requestedRoot){const auto root=apiPath(requestedRoot);std::filesystem::create_directories(root);plainChain(root);for(const auto& relative:before){const auto at=files.find(relative);if(at==files.end()){std::filesystem::create_directories(root/relative);plainChain(root/relative);continue;}const auto path=root/relative;std::filesystem::create_directories(path.parent_path());plainChain(path.parent_path());if(present(path)){plain(path);Frozen existing(path,std::numeric_limits<std::size_t>::max(),true,false);if(existing.size!=at->second->size||hashFrozen(existing)!=at->second->contentHash)throw std::runtime_error("Extension staging/archive changed; retained");}else{io::AtomicWritePolicy policy;policy.domain="legacy-extension";io::commitAtomicStream(apiPath(path),at->second->size,[&](std::uint64_t offset,std::uint8_t* buffer,std::size_t count){readFrozenChunk(*at->second,offset,buffer,count);},policy);}}};
   const auto archive=options.destination/"legacy-handoff-v1"/"extension-imports"/key/directory.path().filename();populate(archive);checkpoint(options,"extension-archived");
   if(ledger.GetNamedBoolean(L"seed")&&present(target)){plainChain(target);bool same=true;std::size_t count=0;for(const auto& entry:std::filesystem::recursive_directory_iterator(target)){plain(entry.path());if(entry.is_directory())continue;const auto found=files.find(entry.path().lexically_relative(target));if(found==files.end()){same=false;break;}Frozen current(entry.path(),std::numeric_limits<std::size_t>::max(),true,false);if(current.size!=found->second->size||hashFrozen(current)!=found->second->contentHash){same=false;break;}++count;}if(!same||count!=files.size())ledger.SetNamedValue(L"seed",JsonValue::CreateBooleanValue(false));}
   if(ledger.GetNamedBoolean(L"seed")){
    std::filesystem::create_directories(destination);plainChain(destination);populate(staged);options.validateExtension(stageRoot,id);atomicText(prepared,"{}");
    // Publish disabled/enabled state before making the package discoverable.
    const auto statePath=destination/".state.json";std::string current="{}";if(present(statePath)){Frozen currentState(statePath,std::numeric_limits<std::size_t>::max());current.assign(currentState.bytes.begin(),currentState.bytes.end());}const auto merged=options.mergeExtensionState(sourceState,current,id);if(current!=merged)atomicText(statePath,merged);checkpoint(options,"extension-state-published");
    if(!present(target)&&!MoveFileExW(apiPath(staged).c_str(),apiPath(target).c_str(),MOVEFILE_WRITE_THROUGH))fail("Cannot publish imported extension directory");checkpoint(options,"extension-published");++result.extensions;
   }else ++result.extensionArchives;
   ledger.SetNamedValue(L"done",JsonValue::CreateBooleanValue(true));atomicText(ledgerPath,winrt::to_string(ledger.Stringify()));
  }catch(const std::exception& e){result.errors.push_back(directory.path().u8string()+": "+e.what());}
 }catch(const std::exception& e){result.errors.push_back(source.u8string()+": "+e.what());}
}
void importBrowser(const Options& options,Result& result,const std::map<std::string,std::string>& identities,const std::map<std::string,std::string>& galleryPaths,const std::map<std::string,std::string>& paletteIds,const std::map<std::string,std::string>& workspaceIds){
 std::vector<std::pair<std::filesystem::path,bool>> sources;for(const auto& source:options.sources)sources.push_back({source.data,true});for(const auto& source:options.browserStorageSources)sources.push_back({source,false});
 for(const auto& [source,desktop]:sources)try{
  if(!present(source))continue;const auto origin=resolved(source);if(desktop&&!present(origin/"usage-statistics.json"))continue;plainChain(origin);if(inside(origin,options.destination)||inside(options.destination,origin)){if(desktop)continue;throw std::runtime_error("Browser/native roots must be separate");}
  std::unique_ptr<Frozen> statistics;std::vector<BrowserRecord> records;
  if(desktop){const auto file=origin/"usage-statistics.json";if(!present(file))continue;statistics=std::make_unique<Frozen>(file,16*1024*1024,true);records.push_back({"usage-statistics.json",std::string(statistics->bytes.begin(),statistics->bytes.end())});}
  else{if(!options.convertBrowser)throw std::runtime_error("Native browser converter unavailable; source retained");const auto values=readLegacyBrowserStorage(origin);records=options.convertBrowser(values);if(const auto active=values.find("moonsprite.active-workspace.v1");active!=values.end()){if(workspaceIds.count(""))throw std::runtime_error("Workspace handoff incomplete; active selection retained for retry");auto id=active->second;const auto mapped=workspaceIds.find(id);if(mapped!=workspaceIds.end()){if(mapped->second.empty())throw std::runtime_error("Ambiguous legacy workspace ID; active selection retained");id=mapped->second;if(!present(options.destination/"workspaces"/(id+".workspace.native")))id="builtin-default";}else if(id!="builtin-default"&&id!="builtin-normal")id="builtin-default";records.push_back({"legacy-workspace-active-v1.txt",id+"\n"});}if(options.remapBrowserBrushes)options.remapBrowserBrushes(records,identities);}
  for(auto& record:records){if(record.name=="palette-library.txt"){if(paletteIds.count(""))throw std::runtime_error("Palette import incomplete; library preferences retained for retry");std::istringstream input(record.bytes);std::string active;std::getline(input,active);const auto found=paletteIds.find(active);if(found!=paletteIds.end())active=found->second;record.bytes=active+"\n"+std::string(std::istreambuf_iterator<char>(input),{});}const auto originalPins=record.bytes;bool pinsPreviouslyHandled=false;std::optional<std::string> pinsBaseline;if(record.name=="moonsprite.gallery-pins.v1"&&!galleryPaths.empty()){if(galleryPaths.count(""))throw std::runtime_error("Gallery migration incomplete; pins retained for retry");auto pins=gallery::decodePins(record.bytes);const auto prior=pins;for(const auto& pin:prior){const auto file=resolved(std::filesystem::u8path(pin));for(const auto& [old,mapped]:galleryPaths)if(_wcsicmp(file.c_str(),std::filesystem::u8path(old).c_str())==0&&std::find(pins.begin(),pins.end(),mapped)==pins.end())pins.push_back(mapped);}record.bytes=gallery::encodePins(pins);if(record.bytes!=originalPins){const auto oldKey=digest("browser-home-v1\n"+origin.u8string()+"\n"+record.name+"\n"+originalPins);const auto oldIntent=options.destination/"legacy-handoff-v1"/(oldKey+".json");if(present(oldIntent)&&JsonObject::Parse(winrt::to_hstring(readText(oldIntent))).GetNamedBoolean(L"done")){pinsPreviouslyHandled=true;const auto current=options.destination/record.name;if(present(current)){plainChain(current);if(readText(current)==originalPins)pinsBaseline=originalPins;}}}}if(record.name.empty()||record.name.find_first_of("/\\:")!=std::string::npos)throw std::runtime_error("Invalid converted browser record");const auto key=digest("browser-home-v1\n"+origin.u8string()+"\n"+record.name+"\n"+record.bytes);const auto ledgerPath=options.destination/"legacy-handoff-v1"/(key+".json");JsonObject ledger;
   if(present(ledgerPath)){ledger=JsonObject::Parse(winrt::to_hstring(readText(ledgerPath)));if(ledger.GetNamedBoolean(L"done")){++result.skipped;continue;}}
   const auto target=record.name=="legacy-workspace-active-v1.txt"?options.destination/"workspaces"/"active.txt":options.destination/record.name,archiveRoot=options.destination/"legacy-handoff-v1"/"browser-imports";const Bytes bytes(record.bytes.begin(),record.bytes.end());
   auto nativeWorkspaceConflict=[&]{return record.name=="legacy-workspace-active-v1.txt"&&(present(options.destination/"workspace-panels.txt")||present(options.destination/"workspace-sizes.txt")||present(options.destination/"tool-rail-side.txt"));};
   auto nativeToolProfileConflict=[&]{if(record.name!="tool-brush-profiles-v1.txt")return false;for(const auto* name:{"brush-profiles.txt","image-brush-modes.txt","brush-dither-options.txt","fill-pattern-options.txt","image-brush-selection-v1.txt","brush-dynamics-v6.txt","smooth-brush-v1.txt"}){const auto peer=options.destination/name;const auto expected=std::find_if(records.begin(),records.end(),[&](const auto& r){return r.name==name;});if(expected==records.end()){if(present(peer))return true;continue;}const auto peerKey=digest("browser-home-v1\n"+origin.u8string()+"\n"+expected->name+"\n"+expected->bytes);const auto intent=options.destination/"legacy-handoff-v1"/(peerKey+".json");if(!present(intent)){if(present(peer))return true;continue;}const auto prior=JsonObject::Parse(winrt::to_hstring(readText(intent)));if(!prior.GetNamedBoolean(L"seed")||!present(peer))return true;Frozen existing(peer,16*1024*1024,true);if(existing.bytes!=Bytes(expected->bytes.begin(),expected->bytes.end()))return true;}return false;};
   if(!ledger.HasKey(L"done")){bool seed=!present(target)&&!nativeToolProfileConflict()&&!nativeWorkspaceConflict();if(pinsPreviouslyHandled)seed=pinsBaseline.has_value();if(record.name=="home-recent-v2.txt"&&present(options.destination/"home-recent.txt"))seed=false;if(record.name=="animation-settings.json"&&present(options.destination/"onion-skin.txt"))seed=false;ledger.SetNamedValue(L"seed",JsonValue::CreateBooleanValue(seed));ledger.SetNamedValue(L"done",JsonValue::CreateBooleanValue(false));}
   if(!ledger.HasKey(L"archive")){std::string id=key.substr(0,20);unsigned collision=0;while(present(archiveRoot/id/record.name)){plainChain(archiveRoot/id/record.name);Frozen existing(archiveRoot/id/record.name,16*1024*1024,true);if(existing.bytes==bytes)break;if(++collision>1000)throw std::runtime_error("Too many browser archive conflicts");id=key.substr(0,20)+"-"+std::to_string(collision);}ledger.SetNamedValue(L"archive",JsonValue::CreateStringValue(winrt::to_hstring(id)));ledger.SetNamedValue(L"record",JsonValue::CreateStringValue(winrt::to_hstring(record.name)));atomicText(ledgerPath,winrt::to_string(ledger.Stringify()));}
   const auto archiveId=winrt::to_string(ledger.GetNamedString(L"archive"));if(archiveId.empty()||archiveId.find_first_not_of("0123456789abcdef-")!=std::string::npos||ledger.GetNamedString(L"record")!=winrt::to_hstring(record.name))throw std::runtime_error("Invalid browser archive ledger");const auto archive=archiveRoot/archiveId/record.name;
   auto publish=[&](const auto& file){if(present(file)){plainChain(file);const auto priorBytes=[&]{Frozen prior(file,16*1024*1024,true);return prior.bytes;}();if(priorBytes!=bytes){if(file==target&&pinsBaseline&&priorBytes==Bytes(pinsBaseline->begin(),pinsBaseline->end())){io::AtomicWritePolicy policy;policy.domain="legacy-gallery-pins";io::commitAtomicBytes(file,bytes,policy);}else throw std::runtime_error("Browser destination changed; retained without overwrite");}}else{std::filesystem::create_directories(file.parent_path());plainChain(file.parent_path());io::AtomicWritePolicy policy;policy.domain="legacy-browser";io::commitAtomicBytes(file,bytes,policy);}};
   publish(archive);checkpoint(options,"browser-archived");if(record.name=="animation-settings.json"&&present(options.destination/"onion-skin.txt"))ledger.SetNamedValue(L"seed",JsonValue::CreateBooleanValue(false));if(nativeToolProfileConflict()||nativeWorkspaceConflict())ledger.SetNamedValue(L"seed",JsonValue::CreateBooleanValue(false));if(ledger.GetNamedBoolean(L"seed"))publish(target);checkpoint(options,"browser-published");ledger.SetNamedValue(L"done",JsonValue::CreateBooleanValue(true));atomicText(ledgerPath,winrt::to_string(ledger.Stringify()));++result.browserRecords;
  }
 }catch(const std::exception& e){result.errors.push_back(source.u8string()+": "+e.what());}
}
std::wstring registryText(HKEY root,const std::wstring& key,const wchar_t* name){wchar_t value[32768]{};DWORD size=sizeof(value);if(RegGetValueW(root,key.c_str(),name,RRF_RT_REG_SZ,nullptr,value,&size)!=ERROR_SUCCESS)return {};return value;}
std::filesystem::path registeredExecutable(){
 const std::wstring root=L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall";
 for(auto hive:{HKEY_CURRENT_USER,HKEY_LOCAL_MACHINE}){HKEY key=nullptr;if(RegOpenKeyExW(hive,root.c_str(),0,KEY_READ,&key)!=ERROR_SUCCESS)continue;
  struct Close{HKEY h;~Close(){RegCloseKey(h);}}close{key};wchar_t name[512];DWORD length=512;
  for(DWORD i=0;RegEnumKeyExW(key,i,name,&length,nullptr,nullptr,nullptr,nullptr)==ERROR_SUCCESS;++i,length=512){const auto entry=root+L"\\"+name;const auto display=registryText(hive,entry,L"DisplayName");if(_wcsicmp(display.c_str(),L"MoonSprite"))continue;const auto location=registryText(hive,entry,L"InstallLocation");if(!location.empty()){const auto executable=std::filesystem::path(location)/L"MoonSprite.exe";if(present(executable))return executable;}}
 }return {};
}
}
Result importLegacyData(const Options& raw){
 if(raw.destination.empty())throw std::invalid_argument("Empty native migration destination");Options options=raw;options.destination=resolved(options.destination);
 std::filesystem::create_directories(options.destination);plainChain(options.destination);Guard guard(options.destination);
 std::filesystem::create_directories(options.destination/"legacy-handoff-v1");plainChain(options.destination/"legacy-handoff-v1");
 platform::RuntimeApartment apartment("Cannot initialize migration JSON");Result result;result.errors=options.discoveryErrors;std::set<std::filesystem::path> visited;
 for(const auto& source:options.sources){
  try{
   if(source.data.empty()||!present(source.data))continue;const auto origin=resolved(source.data);if(!visited.insert(origin).second)continue;plainChain(origin);
   if(inside(origin,options.destination)||inside(options.destination,origin))throw std::runtime_error("Legacy and native roots must be separate");
   std::vector<std::pair<std::filesystem::path,std::filesystem::path>> files;
   auto collect=[&](const auto& directory,bool recovery,const std::filesystem::path& relative,bool group){if(!present(directory))return;plainChain(directory);for(const auto& entry:std::filesystem::directory_iterator(directory)){if(files.size()>=10000){result.errors.push_back(directory.u8string()+": Legacy migration exceeds file count budget");break;}try{plain(entry.path());if(!entry.is_regular_file())continue;if(recovery?entry.path().extension()!=L".moonsprite":!backupName(entry.path(),group))continue;files.emplace_back(entry.path(),recovery?std::filesystem::path{}:relative/entry.path().filename());}catch(const std::exception& e){result.errors.push_back(entry.path().u8string()+": "+e.what());}}};
   auto publish=[&]{std::sort(files.begin(),files.end());for(const auto& [file,relative]:files)try{importFile(options,source,file,relative,relative.empty(),result);}catch(const std::exception& e){result.errors.push_back(file.u8string()+": "+e.what());}files.clear();};
   collect(origin/"recovery",true,{},false);
   publish(); // A separate backup-directory failure must not discard recoveries.
   const auto backup=origin/"project-backups";collect(backup,false,{},false);
   if(present(backup))for(const auto& entry:std::filesystem::directory_iterator(backup)){plain(entry.path());if(!entry.is_directory())continue;if(groupName(entry.path()))collect(entry.path(),false,entry.path().filename(),true);else if(entry.path().filename()==L"native-v1")for(const auto& group:std::filesystem::directory_iterator(entry.path())){plain(group.path());if(group.is_directory()&&groupName(group.path()))collect(group.path(),false,std::filesystem::path("native-v1")/group.path().filename(),true);}}
   publish();
  }catch(const std::exception& e){result.errors.push_back(source.data.u8string()+": "+e.what());}
 }std::map<std::string,std::string> paletteIds;importResourceLibrary(options,result,false,paletteIds);const auto paletteErrors=result.errors.size();importResourceLibrary(options,result,true,paletteIds);if(result.errors.size()!=paletteErrors)paletteIds[""]="incomplete";std::map<std::string,std::string> brushIdentities;importBrushLibrary(options,result,brushIdentities);std::map<std::string,std::string> workspaceIds;importWorkspaces(options,result,workspaceIds);importFlatLibrary(options,result,false);importFlatLibrary(options,result,true);importExtensions(options,result);std::map<std::string,std::string> galleryPaths;const auto galleryErrors=result.errors.size();importGallery(options,result,galleryPaths);if(result.errors.size()!=galleryErrors)galleryPaths[""]="incomplete";importBrowser(options,result,brushIdentities,galleryPaths,paletteIds,workspaceIds);return result;
}
void configureLegacyExecutable(const std::filesystem::path& destination,const std::filesystem::path& executable){
 const auto source=resolved(executable);plainChain(source);if(!std::filesystem::is_regular_file(source)||_wcsicmp(source.extension().c_str(),L".exe"))throw std::invalid_argument("Select the old MoonSprite executable");
 const auto library=source.parent_path()/"timelapse-v1";if(present(library))plainChain(library);
 std::filesystem::create_directories(destination);plainChain(destination);atomicText(destination/"legacy-executable-v1.txt",source.u8string());
}
Options legacyDataOptions(const std::filesystem::path& destination){
 Options options;options.destination=destination;options.fontDestination=destination/"text-fonts";std::filesystem::path executable;
 const auto configuration=destination/"legacy-executable-v1.txt";
 try{if(present(configuration))executable=std::filesystem::u8path(readText(configuration));else executable=registeredExecutable();}
 catch(const std::exception& e){options.discoveryErrors.push_back(std::string("Cannot resolve old executable; AppData import continues: ")+e.what());}
 if(!executable.empty()){options.backgroundPresetSources.push_back(executable.parent_path()/"BackgroundPresets");options.paletteSources.push_back(executable.parent_path()/"palettes");options.brushSources.push_back(executable.parent_path()/"brushes");options.workspaceSources.push_back(executable.parent_path()/"workspaces");options.extensionSources.push_back(executable.parent_path()/"extensions");options.scriptSources.push_back(executable.parent_path()/"scripts");options.gallerySources.push_back({executable.parent_path()/"gallery",executable.parent_path()/"timelapse-v1",{}});options.fontSources.push_back(executable.parent_path()/"Font");options.fontSources.push_back(executable.parent_path()/"fonts");wchar_t current[32768]{};const auto size=GetModuleFileNameW(nullptr,current,32768);if(size&&size<32768){const auto program=std::filesystem::path(current).parent_path();options.backgroundPresetDestination=program/"BackgroundPresets";options.paletteDestination=program/"palettes";options.brushDestination=program/"brushes";options.extensionDestination=program/"extensions";options.scriptDestination=program/"scripts";options.galleryDestination=program/"gallery";options.galleryBuiltin=program/"assets/home"/gallery::exampleName;options.paletteBuiltins=program/"assets/palettes";}else options.discoveryErrors.push_back("Cannot resolve native background library");}
 const auto library=executable.empty()?std::filesystem::path{}:executable.parent_path()/"timelapse-v1";
 wchar_t appdata[32768]{};const auto n=GetEnvironmentVariableW(L"APPDATA",appdata,32768);if(n&&n<32768){const std::filesystem::path base(appdata);const auto fallback=base/L"art.moonpx.moonsprite"/"timelapse-v1";options.sources.push_back({base/L"art.moonpx.moonsprite",library,fallback});options.sources.push_back({base/L"moonsprite",library,fallback});for(auto& source:options.gallerySources)source.fallbackRecordings=fallback;}
 wchar_t local[32768]{};const auto localSize=GetEnvironmentVariableW(L"LOCALAPPDATA",local,32768);if(localSize&&localSize<32768)for(const auto* id:{L"art.moonpx.moonsprite",L"moonsprite"})options.browserStorageSources.push_back(std::filesystem::path(local)/id/L"EBWebView"/L"Default"/L"Local Storage"/L"leveldb");
 return options;
}
std::string describe(const Result& result){std::ostringstream out;out<<"Imported recoveries="<<result.recovered<<", backgroundPresets="<<result.backgroundPresets<<", palettes="<<result.palettes<<", brushes="<<result.brushes<<", workspaces="<<result.workspaces<<", browserRecords="<<result.browserRecords<<", extensions="<<result.extensions<<", galleryProjects="<<result.galleryProjects<<", fonts="<<result.fonts<<", scripts="<<result.scripts<<", extensionArchives="<<result.extensionArchives<<", backups="<<result.backups<<", already handled="<<result.skipped<<"\n";for(const auto& error:result.errors)out<<error<<"\n";return out.str();}
}
