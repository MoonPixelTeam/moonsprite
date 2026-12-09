#pragma once
#include "extension_request_host.h"
#include "clip/clip.h"
#include <shellapi.h>
#include <algorithm>
#include <vector>

namespace moon::extension {
// clip's Windows writer declines a zero-byte UTF-8 buffer. A single NUL
// produces the valid empty CF_UNICODETEXT value required by writeText("").
inline bool writeNativeExtensionClipboard(const std::string& value,
 const std::function<bool(const std::string&)>& write=clip::set_text){
 return write(value.empty()?std::string(1,'\0'):value);
}
template<class Clipboard>bool readNativeExtensionClipboardData(Clipboard& clipboard,std::string& value){
 if(!clipboard.locked())return false;
 const auto format=clip::text_format();
 // Browser readText resolves empty when the clipboard has no text; failure
 // to acquire the clipboard must still reject instead of pretending success.
 if(!clipboard.is_convertible(format)){value.clear();return true;}
 const auto size=clipboard.get_data_length(format);if(!size){value.clear();return true;}
 std::vector<char> bytes(size);if(!clipboard.get_data(format,bytes.data(),bytes.size()))return false;
 value.assign(bytes.data(),std::find(bytes.begin(),bytes.end(),'\0')-bytes.begin());return true;
}
inline bool readNativeExtensionClipboard(std::string& value){
 clip::lock clipboard;return readNativeExtensionClipboardData(clipboard,value);
}
// Bind these callbacks on the editor event thread. The status callback owns
// presentation; no extension-controlled owner is read from request parameters.
inline HostServices nativeHostServices(std::function<void(const winrt::hstring&)> status,
 std::function<bool(std::string&)> read=readNativeExtensionClipboard,
 std::function<bool(const std::string&)> write=[](const std::string& value){return writeNativeExtensionClipboard(value);}){
 return {std::move(status),[read=std::move(read)]{
  std::string value;if(!read(value))throw std::runtime_error("无法读取系统文本剪贴板。");
  return winrt::to_hstring(value);
 },[write=std::move(write)](const winrt::hstring& value){
  if(!write(winrt::to_string(value)))throw std::runtime_error("无法写入系统文本剪贴板。");
 },[](const winrt::hstring& url){if(reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr,L"open",url.c_str(),nullptr,nullptr,SW_SHOWNORMAL))<=32)throw std::runtime_error("无法打开链接。");}};
}
inline DiagnosticServices nativeDiagnosticServices(std::shared_ptr<diagnostics::Recorder> recorder,
 std::string extensionId,std::function<void(const winrt::hstring&)> status){
 return recorderDiagnosticServices(std::move(recorder),std::move(extensionId),std::move(status),
  [](const std::string& level,const winrt::hstring& message){
   const auto line=winrt::to_hstring("["+level+"] ")+message+L"\n";
   OutputDebugStringW(line.c_str());
  });
}
}
