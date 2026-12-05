#pragma once
#include <cstdint>
#include <stdexcept>
namespace moon {
// Native coordinate/storage adaptation of legacy document-model/png/gif-import.
// Preserve existing creation-dialog bounds separately from raster admission.
// Legacy automatic/fixed-column layouts can exceed the fixed-size input cap.
// With wide virtual view geometry, a thin raster is bounded by pixel storage.
// Individual codecs retain their own format limits and working-set budgets.
inline constexpr std::uint64_t importedImageMaxSide=32768;
inline constexpr std::uint64_t importedImageMaxPixels=64ull*1024*1024;
inline constexpr std::uint64_t editableRasterMaxSide=importedImageMaxPixels;
inline bool editableImageDimensions(std::uint64_t width,std::uint64_t height){
 return width&&height&&width<=editableRasterMaxSide&&height<=editableRasterMaxSide&&width<=importedImageMaxPixels/height;
}
inline void validateImportedImageDimensions(std::uint64_t width,std::uint64_t height){
 if(!editableImageDimensions(width,height))throw std::length_error("Image exceeds native coordinate or 256 MiB pixel budget");
}
}
