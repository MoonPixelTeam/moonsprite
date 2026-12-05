#pragma once
#include "timeline_model.h"
#include <array>
namespace moon {
class RasterColorContext;
enum class CelThumbnailFraming { Content,Canvas };
enum class CelThumbnailBackground { Checkerboard,Transparent };
struct CelThumbnailOptions {double targetSize=46,opacity=1;CelThumbnailBackground background=CelThumbnailBackground::Checkerboard;CelThumbnailFraming framing=CelThumbnailFraming::Content;};
class CelThumbnailBoundsScan {
 int row_=0,column_=0,left_=0,top_=-1,right_=-1,bottom_=-1;
 bool scanningRight_=false,complete_=false;
public:
 bool advance(const timeline::Surface&,const RasterColorContext&,std::size_t sampleBudget);
 std::optional<std::array<int,4>> bounds()const;
};
// Caller resolves linked owners; renderer never caches or mutates input.
std::vector<timeline::Pixel> renderCelThumbnailPixels(int canvasWidth,int canvasHeight,const timeline::Surface& surface,const CelThumbnailOptions& options={},const RasterColorContext* colors=nullptr);
std::vector<timeline::Pixel> renderCelThumbnailPixels(int canvasWidth,int canvasHeight,const timeline::Surface& surface,const CelThumbnailOptions& options,const RasterColorContext* colors,const CelThumbnailBoundsScan* scan);
}
