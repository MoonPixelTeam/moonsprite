#pragma once
#include "ui/property.h"
#include "ui/widget.h"
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>
namespace moon::editor {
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
