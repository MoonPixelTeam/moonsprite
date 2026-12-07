#pragma once
#include "raster_memory.h"
#include "animation_crossfade.h"
namespace moon {
enum class TransformTweenScope{Frame,Loop};
struct TweenPathPoint{double x=0,y=0;};
struct TransformTweenOptions:CrossfadeTweenOptions {
 TransformTweenOptions(){layerScope=TweenLayerScope::Current;}
 TransformTweenScope scope=TransformTweenScope::Frame;std::string loopSectionId;
 std::optional<std::vector<TweenPathPoint>> path;std::optional<TweenPathPoint> pathAnchor;
 double offsetX=16,offsetY=0,rotation=0,scale=100,opacity=100;
};
struct TransformTweenSource {std::vector<std::string> frameIds,layerIds;std::string insertionFrameId;TweenRegion pivot;};
std::optional<timeline::Surface> transformTweenPathArtwork(const timeline::Timeline&,const TransformTweenSource&,const std::string& layerId,const RasterColorContext* colors=nullptr);
std::optional<timeline::Surface> transformTweenEndpointPreview(const timeline::Timeline&,const TransformTweenSource&,const TransformTweenOptions&,const RasterColorContext* colors=nullptr);
TweenPathPoint tweenTranslation(const TransformTweenOptions&,double progress);
void validateTransformTweenOptions(const TransformTweenOptions&);
TransformTweenSource prepareTransformTweenSource(const timeline::Timeline&,const std::string&,const std::string&,const TransformTweenOptions&,const std::vector<std::string>& selected={},const RasterColorContext* colors=nullptr);
std::string transformTweenSourceFrameId(const TransformTweenSource&,const TransformTweenOptions&,int);
timeline::Surface transformTweenSurface(const timeline::Surface&,TweenRegion,const TransformTweenOptions&,double,std::size_t&,std::size_t maxPixels=raster_memory::pixelLimit());
CrossfadeTweenFrame prepareTransformTweenFrame(const timeline::Timeline&,const TransformTweenSource&,const TransformTweenOptions&,int,std::size_t&,std::size_t maxPixels=raster_memory::pixelLimit(),const RasterColorContext* colors=nullptr);
TweenRegion transformTweenPreviewBounds(const timeline::Timeline&,const TransformTweenSource&,const TransformTweenOptions&,const RasterColorContext* colors=nullptr);
TweenRegion transformTweenCanvasBounds(const timeline::Timeline&,const std::vector<timeline::Cel>&,int,int,const RasterColorContext* colors=nullptr);
std::vector<timeline::Pixel> compositeTransformTweenPreview(const timeline::Timeline&,const TransformTweenSource&,const TransformTweenOptions&,int,TweenRegion,const RasterColorContext* colors=nullptr);
}
