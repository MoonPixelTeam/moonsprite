#pragma once
#include "skin_assets.h"
#include "os/os.h"
#include "gfx/point.h"
#include <map>

namespace os {class Window;}
namespace moon {
class LegacyCursors {
  std::map<std::string,os::CursorRef> cursors_;
  struct Source{os::SurfaceRef surface;gfx::Point hotspot;};mutable std::map<std::string,Source> sources_;
  mutable std::map<std::pair<std::string,int>,os::CursorRef> scaled_;
  mutable os::CursorRef custom_;mutable std::uint32_t customColor_=0;
public:
  explicit LegacyCursors(const std::filesystem::path& directory,const SkinAssets* atlas=nullptr);
  const os::CursorRef& get(const std::string& id) const;
  const os::CursorRef& preferred(const std::string&,double scale,bool local)const;
  os::SurfaceRef source(const std::string& id)const{const auto it=sources_.find(id);return it==sources_.end()?os::SurfaceRef{}:it->second.surface;}
  gfx::Point focus(const std::string& id)const{const auto it=sources_.find(id);return it==sources_.end()?gfx::Point{15,15}:it->second.hotspot;}
  std::size_t size() const {return cursors_.size();}
};
SkinBitmap legacyCustomCrosshairBitmap(std::uint32_t color);
const char* legacyCustomCrosshairId(std::uint32_t color);
void applyLegacyCursor(os::Window& window,const LegacyCursors& cursors,const char* id,double scale=1,bool local=false);
inline const char* legacyPaintCursor(int r,int g,int b) {
  // legacy/core/canvas-visuals.ts: colorLuminance + canvasToolCursor.
  return r*0.2126+g*0.7152+b*0.0722<145?"pencil-white":"pencil-black";
}
}
