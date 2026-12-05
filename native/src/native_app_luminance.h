#pragma once
#include "os/skia/skia_surface.h"
#include "gfx/region.h"
#include "include/core/SkColorFilter.h"
#include "include/core/SkColorSpace.h"
#include <cstdint>
#include <functional>
#include <stdexcept>
namespace moon::app_luminance {
// Legacy styles.css body.relative-luminance-app filter:grayscale(1).
// The compositor keeps its original layers, dirty regions and blend modes.
inline bool active=false;
inline std::uint64_t compositions=0;
// Optional diagnostic snapshot runs while the completed backbuffer is valid,
// before the native window swaps it. No observer is installed in normal use.
inline std::function<void(os::Surface*)> compositionObserver;
inline void observe(os::Surface* surface){if(compositionObserver)compositionObserver(surface);}
inline bool enabled(){return active;}
inline bool setEnabled(bool value){if(active==value)return false;active=value;return true;}
class Composition final {
 SkCanvas* canvas_=nullptr;int saves_=0;
public:
 Composition(os::Surface* surface,const gfx::Region& dirty){
  if(!enabled())return;
  auto skia=dynamic_cast<os::SkiaSurface*>(surface);if(!skia)throw std::runtime_error("App luminance requires the configured Skia backend");
  canvas_=&skia->canvas();saves_=canvas_->getSaveCount();canvas_->save();surface->clipRegion(dirty);
  // CSS grayscale uses gamma-encoded sRGB, unlike the existing linear-light
  // relative-luminance canvas algorithm. Filter the completed layer group.
  static const auto filter=[] {const float matrix[20]={.2126f,.7152f,.0722f,0,0,.2126f,.7152f,.0722f,0,0,.2126f,.7152f,.0722f,0,0,0,0,0,1,0};return SkColorFilters::Matrix(matrix)->makeWithWorkingColorSpace(SkColorSpace::MakeSRGB());}();
  SkPaint paint;paint.setColorFilter(filter);paint.setBlendMode(SkBlendMode::kSrc);canvas_->saveLayer(nullptr,&paint);++compositions;
 }
 ~Composition(){if(canvas_)canvas_->restoreToCount(saves_);}
 Composition(const Composition&)=delete;Composition& operator=(const Composition&)=delete;
};
}
