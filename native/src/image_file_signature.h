#pragma once
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
namespace moon {
// document-files.ts uses the final dot even for '.png'. filesystem::extension
// treats that valid legacy filename as extensionless. Supported suffixes are
// ASCII, so their locale-independent case fold is sufficient for dispatch.
inline std::wstring imageFileExtension(const std::filesystem::path& path){
 auto name=path.filename().wstring();const auto dot=name.rfind(L'.');if(dot==std::wstring::npos)return {};name.erase(0,dot);for(auto& c:name)if(c>=L'A'&&c<=L'Z')c+=L'a'-L'A';return name;
}
inline std::filesystem::path replaceImageFileExtension(std::filesystem::path path,const std::wstring& extension){
 auto name=path.filename().wstring();const auto dot=name.rfind(L'.');if(dot!=std::wstring::npos)name.erase(dot);return path.parent_path()/(name+extension);
}
// legacy document-files.ts::hasGifSignature: chat caches can use a static
// image suffix. Recognize the data before dispatching a static decoder.
inline bool hasGifSignature(const std::uint8_t* data,std::size_t size){
 return size>=6&&data[0]=='G'&&data[1]=='I'&&data[2]=='F'&&data[3]=='8'&&(data[4]=='7'||data[4]=='9')&&data[5]=='a';
}
inline bool hasGifFileSignature(const std::filesystem::path& path){
 std::ifstream file(path,std::ios::binary);std::uint8_t prefix[6]{};
 file.read(reinterpret_cast<char*>(prefix),sizeof(prefix));
 return hasGifSignature(prefix,std::size_t(file.gcount()));
}
}
