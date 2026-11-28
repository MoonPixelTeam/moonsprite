#include "background_preset_library.h"
#include "background_preset_load.h"
#include "canvas_reference_image.h"
#include "image_decode.h"
#include "image_file_signature.h"
#include "layer_compositor.h"
#include <fstream>
#include <atomic>
#include <future>
namespace moon {
timeline::Surface decodeBackgroundPresetTile(const std::filesystem::path& path){
 std::ifstream input(path,std::ios::binary|std::ios::ate);if(!input)throw std::runtime_error("Cannot read background preset");const auto n=input.tellg();if(n<=0||std::uint64_t(n)>32ULL*1024*1024)throw std::length_error("Background preset exceeds 32 MiB");
 timeline::Surface tile;const auto extension=imageFileExtension(path);
 if(extension==L".png"){
  // Preserve decodePng -> compositeDocument, including the user-approved
  // standard low-bit PNG semantics and transparent composite output.
  auto image=std::unique_ptr<Document>(new Document(openRasterImage(path)));tile.width=image->width();tile.height=image->height();
  if(tile.width>4096||tile.height>4096||std::uint64_t(tile.width)*tile.height>16777216)throw std::length_error("Background preset image is too large");
  const RasterColorContext colors(image->palette().entries,image->palette().order(),image->colorMode(),image->pixelFormat());tile.pixels=compositeNormalRegion(image->timeline(),image->frame().id,{0,0,tile.width,tile.height},{},nullptr,0,0,0,false,{},{},nullptr,nullptr,&colors);
 }else{
  const auto mime=extension==L".jpg"||extension==L".jpeg"?"image/jpeg":extension==L".webp"?"image/webp":extension==L".bmp"?"image/bmp":extension==L".gif"?"image/gif":nullptr;
  if(!mime)throw std::invalid_argument("Unsupported background preset extension");
  std::vector<std::uint8_t> bytes(static_cast<std::size_t>(n));input.seekg(0);if(!input.read(reinterpret_cast<char*>(bytes.data()),std::streamsize(bytes.size())))throw std::runtime_error("Incomplete background preset");
  auto image=decodeCanvasReferenceImage(canvasReferenceDataUrl(bytes,mime));tile.width=image.width;tile.height=image.height;
  if(tile.width>4096||tile.height>4096||std::uint64_t(tile.width)*tile.height>16777216)throw std::length_error("Background preset image is too large");
  tile.pixels=image.samplingPixels.empty()?std::move(image.pixels):std::move(image.samplingPixels);
 }
 tile.storageOriginX=tile.storageOriginY=0;return tile;
}
bool runBackgroundPresetLoad(BackgroundPresetLoad& task,const std::function<bool()>& cancelled){
 if(cancelled())return false;
 const auto listing=BackgroundPresetLibrary(task.directory).list();
 if(cancelled())return false;
 std::vector<std::optional<LoadedBackgroundPreset>> slots(listing.size());
 std::atomic<std::size_t> next{0},failed{0};
 auto decode=[&]{
  while(!cancelled()){
   const auto i=next.fetch_add(1);if(i>=listing.size())break;
   try{
    auto tile=decodeBackgroundPresetTile(std::filesystem::u8path(listing[i].filePath));
    if(!cancelled())slots[i]=LoadedBackgroundPreset{listing[i],std::move(tile)};
   }catch(...){++failed;}
  }
 };
 // Browser promises dispatch independent decoders; native codecs use a bounded
 // pool. The coordinator joins these workers off the UI thread, even on failure.
 std::vector<std::future<void>> workers;
 for(std::size_t i=1;i<std::min<std::size_t>(4,listing.size());++i)
  workers.push_back(std::async(std::launch::async,decode));
 decode();for(auto& worker:workers)worker.get();
 if(cancelled())return false;
 task.presets.clear();for(auto& slot:slots)if(slot)task.presets.push_back(std::move(*slot));
 task.failed=failed.load();return true;
}
}
