#pragma once
#include <windows.h>
#include <shobjidl.h>
#include <filesystem>
#include <optional>
#include <stdexcept>
namespace moon {
// Explorer-style Common Item Dialog, shared by every directory picker.
inline std::optional<std::filesystem::path> chooseNativeFolder(HWND owner,const wchar_t* title,const std::filesystem::path& initial={}){
 const HRESULT apartment=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
 struct Apartment{HRESULT hr;~Apartment(){if(SUCCEEDED(hr))CoUninitialize();}} scope{apartment};
 if(FAILED(apartment)&&apartment!=RPC_E_CHANGED_MODE)throw std::runtime_error("Cannot initialize folder picker");
 IFileOpenDialog* raw=nullptr;HRESULT hr=CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&raw));
 if(FAILED(hr))throw std::runtime_error("Cannot create folder picker");
 struct Dialog{IFileOpenDialog* value;~Dialog(){value->Release();}} dialog{raw};
 FILEOPENDIALOGOPTIONS options{};raw->GetOptions(&options);hr=raw->SetOptions(options|FOS_PICKFOLDERS|FOS_FORCEFILESYSTEM|FOS_PATHMUSTEXIST|FOS_NOCHANGEDIR);
 if(FAILED(hr))throw std::runtime_error("Cannot configure folder picker");raw->SetTitle(title);
 if(!initial.empty()){IShellItem* item=nullptr;if(SUCCEEDED(SHCreateItemFromParsingName(initial.c_str(),nullptr,IID_PPV_ARGS(&item)))){raw->SetFolder(item);item->Release();}}
 hr=raw->Show(owner);if(hr==HRESULT_FROM_WIN32(ERROR_CANCELLED))return {};if(FAILED(hr))throw std::runtime_error("Cannot show folder picker");
 IShellItem* item=nullptr;if(FAILED(raw->GetResult(&item)))throw std::runtime_error("Cannot read selected folder");
 PWSTR path=nullptr;hr=item->GetDisplayName(SIGDN_FILESYSPATH,&path);item->Release();if(FAILED(hr))throw std::runtime_error("Cannot resolve selected folder");
 const std::filesystem::path result(path);CoTaskMemFree(path);return result;
}
}
