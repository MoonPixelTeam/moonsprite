#pragma once
#include <atomic>
#include <future>
#include <memory>
#include <string>
namespace moon::extension {
// Pure data requests; workers never receive a window, path, or UI callback.
struct MediaTask {
 std::future<std::wstring> result;
 std::shared_ptr<std::atomic<bool>> cancelled;
 void cancel(){if(cancelled)cancelled->store(true);}
};
bool mediaMethod(const std::string&);
MediaTask startMediaRequest(std::string method,std::wstring params);
}
