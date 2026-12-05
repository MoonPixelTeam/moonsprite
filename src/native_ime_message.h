#pragma once
#include "native_ime_result.h"
#include "ui/message.h"
#include "ui/register_message.h"
#include "ui/manager.h"
#include "ui/widget.h"
#include "ui/display.h"
#include "os/window.h"
namespace moon {
class ImeResultMessage final:public ui::Message {
public:
 std::u32string text;
 static ui::MessageType messageType(){static ui::RegisterMessage type;return type;}
 explicit ImeResultMessage(std::u32string value):ui::Message(messageType()),text(std::move(value)){}
};
inline ImeResultBinding bindNativeImeResults(ui::Manager& manager){
 return ImeResultBinding([&manager](void* native,std::u32string text){
  // Match Manager's ordinary key routing: mouse events update focus while
  // collecting OS events, so capture the recipient now, before later clicks.
  // Manager removes queued recipients when widgets are destroyed.
  auto focus=manager.getFocus();if(!focus||!focus->display()||!focus->display()->nativeWindow()||focus->display()->nativeWindow()->nativeHandle()!=native)return;
  auto result=new ImeResultMessage(std::move(text));result->setDisplay(focus->display());result->setRecipient(focus);manager.enqueueMessage(result);
 });
}
}
