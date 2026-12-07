#pragma once
#include "alignment.h"
#include "layer_move_composite_cache.h"
namespace moon {
// Same full-storage alpha bounds as AlignmentBoundsCache, using already
// computed row ranges instead of scanning every interior pixel again.
inline std::optional<GridRect> moveInputBounds(AlignmentBoundsCache& cache,const timeline::Surface& surface,const timeline::Timeline::StorageStamp& stamp,const RasterColorContext& colors){
 if(std::getenv("MOONSPRITE_MOVE_INPUT_REFERENCE")||surface.format!=timeline::RasterFormat::Rgba)return cache.bounds(surface,stamp,&colors);
 std::optional<GridRect> result;if(cache.cachedBounds(surface,stamp,result,&colors))return result;
 const auto rows=LayerMoveCompositeCache::sourceRows(surface);if(!rows)return cache.bounds(surface,stamp,&colors);
 ++cache.scans;int left=surface.width,top=surface.height,right=0,bottom=0;
 for(int y=0;y<surface.height;++y){const auto span=rows->range(surface,y);if(span.second<=span.first)continue;left=std::min(left,span.first);right=std::max(right,span.second);top=std::min(top,y);bottom=std::max(bottom,y+1);}
 std::optional<GridRect> local;if(right>left)local=GridRect{double(left),double(top),double(right-left),double(bottom-top)};
 cache.entries.erase(std::remove_if(cache.entries.begin(),cache.entries.end(),[](const auto& e){return e.owner.expired();}),cache.entries.end());
 if(stamp.owner){if(cache.entries.size()>=256)cache.entries.erase(cache.entries.begin());cache.entries.push_back({stamp.owner,stamp.revision,surface.width,surface.height,local,colors.visibilityKey(surface.format)});}
 if(local){local->x+=surface.offsetX;local->y+=surface.offsetY;}return local;
}
inline std::vector<GridRect> moveInputAlignmentTargets(const timeline::Timeline& timeline,const std::string& frame,const std::vector<std::string>& excluded,AlignmentBoundsCache& cache,const RasterColorContext& colors){
 std::vector<GridRect> result;
 for(const auto& layer:timeline.state().layers){if(!timeline::isLayerEffectivelyVisible(timeline.state(),layer)||std::find(excluded.begin(),excluded.end(),layer.id)!=excluded.end())continue;const auto* cel=timeline.findCel(layer.id,frame);if(!cel)continue;const auto* surface=timeline.resolveSurface(cel->id).surface;if(!surface)continue;const auto bounds=moveInputBounds(cache,*surface,timeline.thumbnailStorage(cel->id),colors);if(bounds)result.push_back(*bounds);}
 return result;
}
inline thread_local std::uint64_t moveInputReceived=0,moveInputApplied=0;
}
