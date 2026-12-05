#pragma once
#include "ui/widget.h"
#include "ui/property.h"
#include "ui/message.h"
#include "os/dnd.h"
#include "os/window.h"
namespace moon {
// Bind source metadata to this exact message, including across nested modal loops.
struct NativeDocumentDelivery final:ui::Property {
 static constexpr const char* name="moonsprite.native-document-delivery";
 const ui::Message* message;bool startup;
 NativeDocumentDelivery(const ui::Message* message,bool startup):ui::Property(name),message(message),startup(startup){}
};
// Legacy useAppDocumentIO sends second-instance files through its shared drop
// service without a physical drop position. Reuse the native document router.
inline bool dispatchNativeDocumentPaths(ui::Widget& editor,os::Window* window,const std::vector<std::string>& paths,bool startup=false){
 class Paths final:public os::DragDataProvider{
  base::paths paths_;
 public:explicit Paths(base::paths paths):paths_(std::move(paths)){}base::paths getPaths()override{return paths_;}os::SurfaceRef getImage()override{return {};}std::string getUrl()override{return {};}bool contains(os::DragDataItemType type)override{return type==os::DragDataItemType::Paths;}
 };
 os::DragEvent event(window,os::DropOperation::Copy,{-1,-1},std::make_unique<Paths>(paths));ui::DropMessage message(event);
 const auto previous=editor.getProperty(NativeDocumentDelivery::name);
 struct Restore{ui::Widget& editor;std::shared_ptr<ui::Property> previous;~Restore(){if(previous)editor.setProperty(previous);else editor.removeProperty(NativeDocumentDelivery::name);}}restore{editor,previous};
 editor.setProperty(std::make_shared<NativeDocumentDelivery>(&message,startup));
 editor.sendMessage(&message);return event.acceptDrop();
}
}
