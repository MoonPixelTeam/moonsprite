#pragma once
#include "ui/property.h"
#include "ui/widget.h"
#include <cstdint>
#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <string>
#include <utility>
namespace moon::editor {
// User-requested Aseprite interaction: default drag vector is 4 physical pixels.
// Truncate the complete size, rather than rounding a UI-scaled delta.
inline int modifierBrushDragSize(int initial,int deltaX){return int(std::clamp(double(initial)+double(deltaX)/4.,1.,64.));}

// Saturation consumes excess travel instead of retaining an off-range anchor.
// Every event updates this state before frame coalescing, including at the caps.
template<class Drag> inline int modifierBrushDragSize(Drag& drag,int pointerX){
 const double raw=double(drag.size)+(double(pointerX)-drag.start.x)/4.;
 const int value=int(std::clamp(raw,1.,64.));
 if(raw<=1.||raw>=64.){drag.start.x=pointerX;drag.size=value;}
 return value;
}

// canvas-brush-size-update PendingSize: a local preview belongs to one
// document/tool; invalidation discards it, input boundaries commit it.
struct ModifierBrushPreview final:ui::Property {
 std::uint64_t identity=0;std::string tool;std::function<void()> rollback;
 ModifierBrushPreview():ui::Property("moonsprite.modifier-brush-preview"){}
 bool valid(std::uint64_t owner,const std::string& target)const{return identity==owner&&tool==target;}
 void commit(){rollback={};}
 void discard(){auto restore=std::move(rollback);rollback={};if(restore)restore();}
};
inline std::shared_ptr<ModifierBrushPreview> modifierBrushPreview(ui::Widget& owner,bool create=false){auto value=std::dynamic_pointer_cast<ModifierBrushPreview>(owner.getProperty("moonsprite.modifier-brush-preview"));if(!value&&create){value=std::make_shared<ModifierBrushPreview>();owner.setProperty(value);}return value;}
}
