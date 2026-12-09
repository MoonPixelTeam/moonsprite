#include "raster_memory.h"
#include "document.h"
#include "raster_color_context.h"
#include <algorithm>
#include <stdexcept>
namespace moon {
std::vector<Pixel> Document::crossfadeTweenPreview(const std::string &start, const std::string &layerId,
                                                   const CrossfadeTweenOptions &options, int step,
                                                   const std::vector<std::string> &selected) const {
  const RasterColorContext colors(palette_.entries, palette_.order(), colorMode_, pixelFormat_);
  const auto source = prepareCrossfadeTweenSource(timeline_, start, layerId, options.layerScope, selected,
                                                  options.betweenMode, &colors);
  return compositeCrossfadeTweenPreview(timeline_, width_, height_, source, options, step, {}, &colors,
                                        [&](Pixel color) { return colors.colorId(color); });
}

bool Document::generateCrossfadeTween(const std::string &start, const std::string &layerId,
                                      const CrossfadeTweenOptions &options,
                                      const std::vector<std::string> &selected,
                                      std::optional<TransformPoint> pivot) {
  auto selectionOperation = animationChangeBinding_.selectionOperation(*this, selectionRevision_);
  const bool resizeResources = prepareTweenInsertion();
  validateCrossfadeTweenOptions(options);
  const auto workingBytes = tweenWorkingBytes(options.frameCount);
  const RasterColorContext colors(palette_.entries, palette_.order(), colorMode_, pixelFormat_);
  const auto source = prepareCrossfadeTweenSource(timeline_, start, layerId, options.layerScope, selected,
                                                  options.betweenMode, &colors);
  std::uint64_t shapeBytes = 0;
  for (const auto &part : source.layers)
    if (part.morph)
      shapeBytes += part.morph->byteLength();
  if (shapeBytes > workingBytes)
    throw std::length_error("Tween exceeds native working budget");
  const auto remaining = (workingBytes - shapeBytes) / 3;
  const TweenInsertion insertion{layerId,
                                 start,
                                 options.frameCount,
                                 options.duration,
                                 options.autoCropCanvas,
                                 resizeResources,
                                 true,
                                 "cel-tween-native-",
                                 U"交叉淡化补间",
                                 std::make_pair(start, source.endFrameId)};
  return insertTweenFrames(insertion, pivot, colors, std::size_t(remaining),
                           [&](int step, std::size_t &bytes) {
                             return prepareCrossfadeTweenFrame(
                                 timeline_, width_, height_, source, options, step, &bytes,
                                 std::min<std::size_t>(raster_memory::pixelLimit(), bytes / sizeof(Pixel)),
                                 &colors, [&](Pixel color) { return colors.colorId(color); });
                           });
}
} // namespace moon
