#pragma once
#include "ui/widget.h"
#include <functional>
#include <memory>
namespace moon {
// Selection visuals and their collection model remain separate. Every movable
// collection supplies the same border/inside/capture contract to the UI host.
inline bool selectionDragIntent(bool left,bool right,bool modified,bool edge,bool inside){return !modified&&((left&&edge)||(right&&inside));}
struct SelectionCursor final:ui::Property {
 std::function<bool(gfx::Point)> moving;
 explicit SelectionCursor(std::function<bool(gfx::Point)> value):ui::Property("moonsprite.selection-cursor"),moving(std::move(value)){}
};
inline void bindSelectionCursor(ui::Widget& widget,std::function<bool(gfx::Point)> moving){widget.setProperty(std::make_shared<SelectionCursor>(std::move(moving)));}
inline bool selectionMoveCursor(ui::Widget* widget,gfx::Point point){for(auto at=widget;at;at=at->parent())if(auto state=std::dynamic_pointer_cast<SelectionCursor>(at->getProperty("moonsprite.selection-cursor"));state&&state->moving(point))return true;return false;}
}
