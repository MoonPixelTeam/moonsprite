#pragma once
#include "layer_compositor.h"
#include <optional>
#include <memory>
#include <unordered_map>
#include <cstdlib>
#include <string>
#include <vector>
namespace moon {
// Native counterpart of CanvasMovePreviewRenderer's stationary backdrop.
// Backdrops belong to one renderer. Source row metadata is shared by GUI
// renderers, contains no pixel buffers, and never dereferences stored identities.
struct LayerMoveCompositeCache {
 std::uint64_t identity=0,revision=0;
 std::string frame;std::vector<std::string> owners;
 std::vector<std::uint64_t> signature;
 CompositeRegion region{};std::vector<timeline::Pixel> base;
 std::vector<timeline::Pixel> suffix;
 std::vector<std::uint8_t> suffixDependent;
 // Row-indexed runs avoid re-scanning the same dependency mask for each
 // stationary upper layer. Highly fragmented masks retain the bounded scan.
 std::vector<std::pair<int,int>> replayRuns;
 std::vector<std::size_t> replayRows;
 struct Rows {
  const void* storage=nullptr;std::uint64_t revision=0,used=0;int width=0,height=0;
  mutable std::vector<std::pair<int,int>> spans;
  std::pair<int,int> range(const timeline::Surface& surface,int y)const{
   auto& span=spans[std::size_t(y)];if(span.first>=0)return span;
   const auto* pixels=surface.pixels.data()+std::size_t(y)*width;int left=0,right=width;
   while(left<right&&!(pixels[left]>>24))++left;while(right>left&&!(pixels[right-1]>>24))--right;
   span={left,right};++rowScans;return span;
  }
 };
 inline static thread_local std::uint64_t rowScans=0,rowHits=0,rowBuilds=0;
 struct RowStore{std::unordered_map<const void*,std::shared_ptr<Rows>> values;std::size_t bytes=0;std::uint64_t clock=0;};
 static RowStore& rowStore(){static thread_local RowStore store;return store;}
 static std::shared_ptr<Rows> sourceRows(const timeline::Surface& surface){
  // Only metadata is retained. The key is opaque and is never dereferenced;
  // pixel revision and dimensions guard recycled/replaced storage identities.
  auto& store=rowStore();const auto key=surface.pixels.identity();auto found=store.values.find(key);
  if(found!=store.values.end()){auto& row=found->second;if(row->revision==surface.pixels.revision()&&row->width==surface.width&&row->height==surface.height){row->used=++store.clock;++rowHits;return row;}
   store.bytes-=sizeof(Rows)+found->second->spans.size()*sizeof(std::pair<int,int>)+64;store.values.erase(found);
  }
  const auto cost=sizeof(Rows)+std::size_t(surface.height)*sizeof(std::pair<int,int>)+64,limit=raster_memory::byteLimit()/128;
  if(cost>limit)return {};
  while(store.bytes>limit-cost&&!store.values.empty()){auto oldest=std::min_element(store.values.begin(),store.values.end(),[](const auto& a,const auto& b){return a.second->used<b.second->used;});store.bytes-=sizeof(Rows)+oldest->second->spans.size()*sizeof(std::pair<int,int>)+64;store.values.erase(oldest);}
  auto row=std::make_shared<Rows>();row->storage=key;row->revision=surface.pixels.revision();row->width=surface.width;row->height=surface.height;row->used=++store.clock;row->spans.assign(surface.height,{-1,-1});
  store.values.emplace(key,row);store.bytes+=cost;++rowBuilds;return row;
 }
 std::vector<std::shared_ptr<Rows>> rows;
 std::shared_ptr<Rows> rowsFor(const timeline::Surface& surface){
  if(!std::getenv("MOONSPRITE_FIRST_DRAG_REFERENCE"))return sourceRows(surface);
  // Keep the previous per-renderer, all-row admission for paired benchmarks.
  for(const auto& row:rows)if(row->storage==surface.pixels.identity()&&row->revision==surface.pixels.revision()&&row->width==surface.width&&row->height==surface.height)return row;
  auto row=std::make_shared<Rows>();row->storage=surface.pixels.identity();row->revision=surface.pixels.revision();row->width=surface.width;row->height=surface.height;row->spans.assign(surface.height,{-1,-1});
  for(int y=0;y<surface.height;++y)row->range(surface,y);rows.push_back(row);return row;
 }

 bool dynamicProperties=false;
 bool valid=false;
 void reset(){valid=false;rows.clear();signature.clear();std::vector<timeline::Pixel>().swap(base);std::vector<timeline::Pixel>().swap(suffix);std::vector<std::uint8_t>().swap(suffixDependent);decltype(replayRuns)().swap(replayRuns);decltype(replayRows)().swap(replayRows);}
};
inline thread_local std::uint64_t layerMoveCacheBuilds=0,layerMoveCacheHits=0,layerMoveCacheScopes=0,layerMoveCacheEligible=0,layerMoveCacheFirst=0;
class LayerMoveCompositeScope {
 inline static thread_local LayerMoveCompositeCache* active_=nullptr;
 LayerMoveCompositeCache* previous_;
public:
 explicit LayerMoveCompositeScope(LayerMoveCompositeCache* cache):previous_(active_){active_=cache;}
 ~LayerMoveCompositeScope(){active_=previous_;}
 static LayerMoveCompositeCache* current(){return active_;}
};
}
