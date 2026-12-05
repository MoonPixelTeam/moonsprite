#pragma once
#include "timeline_model.h"

namespace moon {
// legacy workspace-layer-properties.ts::applyLayerName. Resource names follow
// each selected layer in transaction order, even when the resource is shared.
inline void applyLayerPropertyName(timeline::State& state,timeline::Layer& layer,const std::u32string& name){
 layer.name=name;
 if(layer.kind!="tilemap" || layer.tilemapTilesetId.empty())return;
 for(auto& tileset:state.tilesets)if(tileset.id==layer.tilemapTilesetId){tileset.name=name;break;}
}
inline void syncLayerPropertyNames(timeline::State& state,const std::vector<std::pair<std::string,std::u32string>>& targets){
 for(const auto& target:targets)for(auto& layer:state.layers)if(layer.id==target.first){applyLayerPropertyName(state,layer,layer.name);break;}
}
}
