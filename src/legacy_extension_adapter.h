#pragma once
#include "legacy_data_handoff.h"
#include "extension_runtime_directory.h"
namespace moon::migration {
// Reuse the installed-package inspector and exact Rust-compatible state codec.
inline void configureLegacyExtensionImport(Options& options){
 options.validateExtension=[](const std::filesystem::path& root,const std::string& id){try{auto path=std::filesystem::absolute(root).lexically_normal().wstring();if(path.rfind(L"\\\\?\\",0)!=0)path=path.rfind(L"\\\\",0)==0?L"\\\\?\\UNC\\"+path.substr(2):L"\\\\?\\"+path;extension::RuntimeDirectory::inspect(std::filesystem::path(path),id,false);}catch(const winrt::hresult_error& e){throw std::runtime_error(winrt::to_string(e.message()));}};
 options.mergeExtensionState=[](const std::string& source,const std::string& current,const std::string& id){try{const auto old=extension::ExtensionState::parse(source);auto next=extension::ExtensionState::parse(current);if(!next.enabled.count(id)){const auto at=old.enabled.find(id);next.enabled[id]=at==old.enabled.end()?true:at->second;}if(old.seededBuiltin.count(id))next.seededBuiltin.insert(id);if(!next.builtinRevisions.count(id)){const auto at=old.builtinRevisions.find(id);if(at!=old.builtinRevisions.end())next.builtinRevisions[id]=at->second;}return next.encode();}catch(const winrt::hresult_error& e){throw std::runtime_error(winrt::to_string(e.message()));}};
}
}
