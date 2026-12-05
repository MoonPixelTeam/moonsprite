#include "legacy_browser_storage.h"
#include <windows.h>
#include <leveldb/db.h>
#include <leveldb/env.h>
#include <helpers/memenv/memenv.h>
#include <algorithm>
#include <memory>
#include <set>
#include <stdexcept>
#include <vector>
namespace moon::migration {
namespace {
struct Handle {HANDLE h;explicit Handle(HANDLE value):h(value){if(h==INVALID_HANDLE_VALUE)throw std::runtime_error("Cannot freeze old browser storage; close old MoonSprite, Windows="+std::to_string(GetLastError()));}~Handle(){CloseHandle(h);}};
void plain(const std::filesystem::path& p){for(auto v=std::filesystem::absolute(p);;v=v.parent_path()){const auto a=GetFileAttributesW(v.c_str());if(a==INVALID_FILE_ATTRIBUTES||(a&FILE_ATTRIBUTE_REPARSE_POINT))throw std::runtime_error("Invalid/linked browser storage path");if(v==v.parent_path())break;}}
std::set<std::filesystem::path> files(const std::filesystem::path& root){std::set<std::filesystem::path> out;for(const auto& e:std::filesystem::directory_iterator(root)){plain(e.path());if(!e.is_regular_file())throw std::runtime_error("Unexpected browser storage subdirectory");out.insert(e.path());if(out.size()>1024)throw std::runtime_error("Browser storage file budget exceeded");}return out;}
void okay(const leveldb::Status& s){if(!s.ok())throw std::runtime_error("Old browser database: "+s.ToString());}
std::string decode(const std::string& value){if(value.empty())throw std::runtime_error("Missing browser string encoding");if(value[0]==1){std::string out;for(unsigned char c:value.substr(1)){if(c<128)out+=char(c);else{out+=char(0xc0|(c>>6));out+=char(0x80|(c&63));}}return out;}if(value[0]!=0||(value.size()-1)%2)throw std::runtime_error("Unsupported browser string encoding");std::wstring w;for(size_t i=1;i<value.size();i+=2)w+=wchar_t(static_cast<unsigned char>(value[i])|(unsigned(static_cast<unsigned char>(value[i+1]))<<8));const auto n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,w.data(),int(w.size()),nullptr,0,nullptr,nullptr);if(!n&&!w.empty())throw std::runtime_error("Invalid browser UTF16 string");std::string out(n,'\0');WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,w.data(),int(w.size()),out.data(),n,nullptr,nullptr);return out;}
}
BrowserValues readLegacyBrowserStorage(const std::filesystem::path& root){
 plain(root);const auto before=files(root);if(!before.count(root/"CURRENT")||!before.count(root/"LOCK"))throw std::runtime_error("Incomplete old browser database");
 // Freeze every file before reading any bytes, so manifest/log/table are one revision.
 std::vector<std::unique_ptr<Handle>> held;for(const auto& p:before)held.push_back(std::make_unique<Handle>(CreateFileW(p.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr)));
 OVERLAPPED lockOffset{};for(size_t i=0;i<held.size();++i)if(*std::next(before.begin(),i)==root/"LOCK")if(!LockFileEx(held[i]->h,LOCKFILE_EXCLUSIVE_LOCK|LOCKFILE_FAIL_IMMEDIATELY,0,1,0,&lockOffset))throw std::runtime_error("Old browser database is in use; source retained");
 std::unique_ptr<leveldb::Env> env(leveldb::NewMemEnv(leveldb::Env::Default()));okay(env->CreateDir("snapshot"));size_t total=0,index=0;
 for(const auto& p:before){LARGE_INTEGER size{};if(!GetFileSizeEx(held[index]->h,&size)||size.QuadPart<0||size.QuadPart>256*1024*1024||total+size.QuadPart>256*1024*1024)throw std::runtime_error("Browser storage byte budget exceeded");total+=size_t(size.QuadPart);std::string bytes(size_t(size.QuadPart),'\0');DWORD count=0;if(!bytes.empty()&&(!ReadFile(held[index]->h,bytes.data(),DWORD(bytes.size()),&count,nullptr)||count!=bytes.size()))throw std::runtime_error("Cannot read frozen browser storage");++index;leveldb::WritableFile* raw=nullptr;okay(env->NewWritableFile("snapshot/"+p.filename().u8string(),&raw));std::unique_ptr<leveldb::WritableFile> output(raw);okay(output->Append(bytes));okay(output->Close());}
 if(files(root)!=before)throw std::runtime_error("Old browser storage changed during freeze");
 leveldb::Options options;options.env=env.get();options.create_if_missing=false;options.paranoid_checks=true;options.write_buffer_size=4*1024*1024;leveldb::DB* raw=nullptr;okay(leveldb::DB::Open(options,"snapshot",&raw));std::unique_ptr<leveldb::DB> db(raw);leveldb::ReadOptions read;read.verify_checksums=true;std::unique_ptr<leveldb::Iterator> it(db->NewIterator(read));BrowserValues result;std::string selectedOrigin;
 for(it->SeekToFirst();it->Valid();it->Next()){const auto key=it->key().ToString();if(key.empty()||key[0]!='_')continue;const auto split=key.find('\0',1);if(split==std::string::npos)continue;const auto origin=key.substr(1,split-1);if(origin!="http://tauri.localhost"&&origin!="https://tauri.localhost"&&origin!="tauri://localhost")continue;const auto name=decode(key.substr(split+1));if(name.rfind("moonsprite.",0)!=0&&name!="moonsprite:text-font-size:v1"&&name!="moonsprite:text-font-usage:v1")continue;if(!selectedOrigin.empty()&&selectedOrigin!=origin)throw std::runtime_error("Multiple production browser origins; retained for explicit resolution");selectedOrigin=origin;auto value=decode(it->value().ToString());if(value.size()>16*1024*1024)throw std::runtime_error("Browser value budget exceeded");result.emplace(name,std::move(value));}
 okay(it->status());return result;
}
}
