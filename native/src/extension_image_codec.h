#pragma once
#include <cstdint>
#include <vector>
#include <string>
#include <future>
#include <memory>
#include <atomic>
namespace moon::extension {
// Shared across independent hosts, prompts and detached decoders.
inline constexpr std::size_t formImageMemoryLimit=512ull*1024*1024;
class FormImageMemory {
 std::size_t bytes_;
 public:
 explicit FormImageMemory(std::size_t bytes):bytes_(bytes){}
 ~FormImageMemory();
 FormImageMemory(const FormImageMemory&)=delete;
 FormImageMemory& operator=(const FormImageMemory&)=delete;
 void shrink(std::size_t bytes);
};
std::shared_ptr<FormImageMemory> reserveFormImageMemory(std::size_t,const std::shared_ptr<std::atomic<bool>>& cancelled={});
std::size_t formImageMemoryUsed();
struct ImageFrameBounds {int x=0,y=0,width=0,height=0;};
struct FormImage {std::shared_ptr<FormImageMemory> memory;int width=0,height=0;std::vector<std::uint32_t> pixels;std::vector<ImageFrameBounds> frames;ImageFrameBounds silhouette;std::vector<std::uint8_t> unionAlpha;};
// Promise-backed future destruction never joins a decoder on the UI thread.
struct FormImageTask{std::future<FormImage> result;std::shared_ptr<std::atomic<bool>> cancelled;void cancel(); };
FormImageTask startFormImage(std::wstring);
FormImageTask startSpriteImage(std::wstring,int frameWidth,int frameHeight,int frameCount,int maximumPixelScale);
FormImage decodeFormImage(const std::wstring&);
FormImage decodeFormImage(const std::wstring&,const std::shared_ptr<std::atomic<bool>>&);
// Caller reserves the combined operation before any constituent decode.
FormImage decodeFormImage(const std::wstring&,const std::shared_ptr<std::atomic<bool>>&,const std::shared_ptr<FormImageMemory>&);
}
