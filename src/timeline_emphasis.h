#pragma once
#include "native_widgets.h"
namespace moon {
// User-defined timeline emphasis: opaque white focus, subdued opaque context.
inline gfx::Color timelineEmphasisInk(const Skin& skin,bool focused){
 const auto background=skin["timelineBackground"];
 const bool light=.2126*gfx::getr(background)+.7152*gfx::getg(background)+.0722*gfx::getb(background)>128;
 if(light)return skin[focused?"text":"muted"];
 if(focused)return gfx::rgba(255,255,255);
 return gfx::rgba(124,130,143);
}
}
