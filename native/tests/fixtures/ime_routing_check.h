#pragma once
#include "native_ime_message.h"
#include "native_widgets.h"
#include "pixel_text_area.h"
#include "entry_edit_history.h"
#include "extension_form_window.h"
#include "ui/window.h"
namespace moon {
inline void checkImeRouting(const PixelFont& font,const Skin& skin,ui::Widget& root){
 auto check=[](bool value,const char* message){if(!value)throw std::runtime_error(message);};
 auto manager=root.manager();check(manager&&bool(nativeImeResultSink),"IME routing owner unavailable");
 ui::Window window(ui::Window::WithTitleBar);window.setDisplay(root.display(),false);window.setBounds({root.bounds().x+40,root.bounds().y+40,420,240});
 auto first=std::make_unique<PixelEntry>(font,skin),second=std::make_unique<PixelEntry>(font,skin);
 PixelTextArea area(font,skin);window.addChild(first.get());window.addChild(second.get());window.addChild(&area);
 first->setBounds({window.bounds().x+10,window.bounds().y+25,380,40});second->setBounds({window.bounds().x+10,window.bounds().y+75,380,40});area.setBounds({window.bounds().x+10,window.bounds().y+125,380,70});
 window.openWindow();manager->dispatchMessages();
 const auto native=root.display()->nativeWindow()->nativeHandle();int changes=0;first->Change.connect([&]{++changes;});
 first->setText("old");second->setText("other");first->requestFocus();first->selectAllText();changes=0;
 nativeImeResultSink(native,U"你好");second->requestFocus();manager->dispatchMessages();
 check(first->text()==utf8Text(U"你好")&&second->text()=="other"&&changes==1,"Queued composition retargeted after focus change or split Change callbacks");
 auto history=EntryEditHistory::get(*first);check(history->undo.size()==1&&history->restore(*first,false,[]{})&&first->text()=="old","Queued whole commit lost local history");
 // Whole-result delivery must retain Entry's existing admission rules and
 // numeric filtering, rather than publishing intermediate unfiltered values.
 first->setMaxTextLength(4);first->setText("AB");first->selectAllText();first->requestFocus();changes=0;
 nativeImeResultSink(native,U"123456");manager->dispatchMessages();
 check(first->text()=="1234"&&changes==1,"IME result bypassed Entry length limit or split notification");
 history=EntryEditHistory::get(*first);check(history->restore(*first,false,[]{})&&first->text()=="AB","Length-limited IME Undo lost original selection text");
 first->setMaxTextLength(64);first->numericExpressionFilter=true;first->setText("7");first->selectAllText();changes=0;
 nativeImeResultSink(native,U"你12+好3");manager->dispatchMessages();
 check(first->text()=="12+3"&&changes==1,"IME result bypassed numeric filter or exposed intermediate text");
 history=EntryEditHistory::get(*first);check(history->restore(*first,false,[]{})&&first->text()=="7","Filtered IME edit was not one local Undo");first->numericExpressionFilter=false;
 area.setValue(U"before");area.setSelectionRange(0,6);area.requestFocus();nativeImeResultSink(native,U"多行\n你好");second->requestFocus();manager->dispatchMessages();
 check(area.value()==U"多行\n你好"&&second->text()=="other"&&area.undoLocal()&&area.value()==U"before","Queued textarea commit retargeted or split Undo");
 first->requestFocus();nativeImeResultSink(native,U"discarded");first.reset();second->requestFocus();manager->dispatchMessages();check(second->text()=="other","Destroyed recipient leaked commit into new focus");
 second->requestFocus();nativeImeResultSink(nullptr,U"wrong window");manager->dispatchMessages();check(second->text()=="other","Foreign window result reached input");
 nativeImeResultSink(native,U"read only");second->setReadOnly(true);manager->dispatchMessages();check(second->text()=="other","Read-only transition accepted queued result");second->setReadOnly(false);
 nativeImeResultSink(native,U"disabled");second->setEnabled(false);manager->dispatchMessages();check(second->text()=="other","Disabled transition accepted queued result");second->setEnabled(true);
 second->requestFocus();nativeImeResultSink(native,U"closed");window.closeWindow(nullptr);manager->dispatchMessages();check(second->text()=="other","Closed window accepted queued result");
 {
  extension::FormWindow form(font,skin,skin,U"IME length",nullptr,nullptr);form.setDisplay(root.display(),false);form.setBounds({root.bounds().x+40,root.bounds().y+40,720,400});
  form.receive(winrt::Windows::Data::Json::JsonObject::Parse(LR"({"nodes":[{"id":"name","type":"input","label":"Name","value":""}]})"),0);form.pump();form.openWindow();
  auto input=dynamic_cast<PixelEntry*>(form.controlForCheck(L"name"));check(input!=nullptr,"Actual form IME input missing");
  for(int prefix:{62,63}){input->setText(std::string(prefix,'a'));input->deselectText();input->setCaretPos(input->lastCaretPos());input->requestFocus();int notifications=0;auto connection=input->Change.connect([&]{++notifications;});nativeImeResultSink(native,U"\U0001f600b");manager->dispatchMessages();
   const auto expected=std::string(prefix,'a')+(prefix==62?utf8Text(U"\U0001f600"):std::string{});
   check(input->text()==expected&&notifications==1,"Whole form IME result violated UTF16 prefix limit");
   auto edits=EntryEditHistory::get(*input);if(prefix==62)check(edits->undo.size()==1&&edits->restore(*input,false,[]{})&&input->text()==std::string(prefix,'a'),"Limited form IME whole Undo");else check(edits->undo.empty(),"Rejected form IME created history");connection.disconnect();
  }form.closeFromHost();
 }
}
}
