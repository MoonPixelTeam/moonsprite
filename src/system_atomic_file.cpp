#include "system_atomic_file.h"
#include "atomic_file.h"
#include <windows.h>
#include <atomic>
#include <cstring>

namespace moon::io {
namespace {
[[noreturn]] void failed(){const auto code=GetLastError();throw std::system_error(std::error_code(int(code),std::system_category()));}
struct WindowsFileOperations {
 using Handle=HANDLE;
 bool snapshot=false;
 Handle create(const std::filesystem::path& path){auto file=CreateFileW(path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);if(file==INVALID_HANDLE_VALUE)failed();return file;}
 std::size_t write(Handle file,const std::uint8_t* bytes,std::size_t count){DWORD written=0;if(!WriteFile(file,bytes,DWORD(count),&written,nullptr))failed();return written;}
 void flush(Handle file){if(!FlushFileBuffers(file))failed();}
 void close(Handle file)noexcept{CloseHandle(file);}
 void replace(const std::filesystem::path& temporary,const std::filesystem::path& target){
  if(snapshot){
   // ReplaceFileW can fail with ERROR_UNABLE_TO_REMOVE_REPLACED even for a
   // single flushed staging file. POSIX rename publishes one new directory
   // entry while delete-sharing readers retain the displaced file object.
   // Do not ignore readonly or non-delete-sharing handles, or retry failures.
   const auto attributes=GetFileAttributesW(target.c_str());
   if(attributes==INVALID_FILE_ATTRIBUTES){
    if(GetLastError()!=ERROR_FILE_NOT_FOUND)failed();
    // Preserve first publication's write-through and refusal to overwrite a
    // target created by another writer after the missing-file observation.
    if(!MoveFileExW(temporary.c_str(),target.c_str(),MOVEFILE_WRITE_THROUGH))failed();
    return;
   }
   const auto name=std::filesystem::absolute(target).wstring();
   const auto size=offsetof(FILE_RENAME_INFO,FileName)+(name.size()+1)*sizeof(wchar_t);
   std::vector<std::uint8_t> buffer(std::max(size,sizeof(FILE_RENAME_INFO)),0);
   auto& info=*reinterpret_cast<FILE_RENAME_INFO*>(buffer.data());
   info.Flags=FILE_RENAME_FLAG_POSIX_SEMANTICS|FILE_RENAME_FLAG_REPLACE_IF_EXISTS;
   info.RootDirectory=nullptr;info.FileNameLength=DWORD(name.size()*sizeof(wchar_t));
   std::memcpy(info.FileName,name.c_str(),(name.size()+1)*sizeof(wchar_t));
   const auto file=CreateFileW(temporary.c_str(),DELETE,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
   if(file==INVALID_HANDLE_VALUE)failed();
   struct Close{HANDLE value;~Close(){CloseHandle(value);}} close{file};
   if(!SetFileInformationByHandle(file,FileRenameInfoEx,&info,DWORD(buffer.size())))failed();
  }else if(!MoveFileExW(temporary.c_str(),target.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))failed();
 }
 void remove(const std::filesystem::path& path)noexcept{DeleteFileW(path.c_str());}
};
std::filesystem::path temporaryPath(const std::filesystem::path& target){
 static std::atomic<std::uint64_t> serial{0};
 auto temporary=target;temporary+=L"."+std::to_wstring(GetCurrentProcessId())+L"."+std::to_wstring(GetTickCount64())+L"."+std::to_wstring(++serial)+L".tmp";
 return temporary;
}
void commit(const std::filesystem::path& target,const std::uint8_t* bytes,std::size_t size,AtomicWritePolicy policy,bool snapshot){
 const auto temporary=temporaryPath(target);policy.processId=GetCurrentProcessId();WindowsFileOperations ops;ops.snapshot=snapshot;
 writeAtomicBytes(ops,target,temporary,bytes,size,policy);
}
}
void commitAtomicStream(const std::filesystem::path& target,std::uint64_t size,const std::function<void(std::uint64_t,std::uint8_t*,std::size_t)>& read,AtomicWritePolicy policy){
 const auto temporary=temporaryPath(target);policy.processId=GetCurrentProcessId();WindowsFileOperations ops;std::vector<std::uint8_t> buffer(std::size_t(std::min<std::uint64_t>(size,1024*1024)));
 writeAtomicChunks(ops,target,temporary,[&](std::uint64_t offset,std::size_t count){read(offset,buffer.data(),count);return buffer.data();},size,policy);
}
void commitAtomicBytes(const std::filesystem::path& target,const std::vector<std::uint8_t>& bytes,AtomicWritePolicy policy){commit(target,bytes.data(),bytes.size(),std::move(policy),false);}
void commitAtomicSnapshotBytes(const std::filesystem::path& target,const std::vector<std::uint8_t>& bytes,AtomicWritePolicy policy){commit(target,bytes.data(),bytes.size(),std::move(policy),true);}
}
namespace moon {
void writeBinaryFileAtomic(const std::filesystem::path& path,const std::vector<std::uint8_t>& bytes){
 if(path.empty())throw std::invalid_argument("Empty binary output path");
 io::commitAtomicBytes(path,bytes);
}
void writeTextFileAtomic(const std::filesystem::path& path,std::string_view text){
 if(path.empty())throw std::invalid_argument("Empty text output path");
 const auto parent=path.parent_path();
 if(!parent.empty())std::filesystem::create_directories(parent);
 io::commit(path,reinterpret_cast<const std::uint8_t*>(text.data()),text.size(),{},false);
}
void writeGeneratedBinaryFileAtomic(const std::filesystem::path& path,
                                    const std::function<void(const BinaryChunkWriter&)>& produce){
 if(path.empty())throw std::invalid_argument("Empty binary output path");
 io::WindowsFileOperations ops;
 io::AtomicWritePolicy policy;
 policy.processId=GetCurrentProcessId();
 io::writeAtomicGenerated(ops,path,io::temporaryPath(path),produce,policy);
}
}
