#pragma once
#include "shortcut_recorder_state.h"
#include "shortcut_input.h"
#include "shortcut_language.h"
#include "history_display_dialog.h"
namespace moon {
class ShortcutCaptureEntry final:public PixelEntry {
public:
 std::function<void(ui::KeyMessage&)> keyDown,keyUp;
 std::function<void()> lostFocus;
 ShortcutCaptureEntry(const PixelFont& font,const Skin& skin):PixelEntry(font,skin){setReadOnly(true);}
 bool onProcessMessage(ui::Message* message)override{if(message->type()==ui::kKeyDownMessage){if(keyDown)keyDown(*static_cast<ui::KeyMessage*>(message));return true;}if(message->type()==ui::kKeyUpMessage){if(keyUp)keyUp(*static_cast<ui::KeyMessage*>(message));return true;}if(message->type()==ui::kFocusLeaveMessage&&lostFocus)lostFocus();return PixelEntry::onProcessMessage(message);}
};
class ShortcutRecorder final:public PixelDialog {
 const PixelFont& font_;const Skin& skin_;const ShortcutLanguage& language_;shortcuts::Bindings& draft_;std::string id_;int index_;shortcuts::RecorderState state_;
 PixelButton *apply_,*cancel_,*close_,*clear_,*mouseToggle_;ShortcutCaptureEntry* capture_;
 std::array<PixelCheckbox*,5> modifiers_{};std::array<PixelCheckbox*,8> actions_{};
 std::function<void()> changed_;bool spaceHeld_=false;
 std::vector<std::string> displaced_;
 int expandedHeight()const{int count=0;for(auto action:shortcuts::RecorderState::actions)if(shortcuts::supportedBinding(id_,action))++count;return ((count+1)/2)*22+4;}
 std::vector<std::u32string> hintLines()const{std::u32string text;const auto* def=shortcuts::find(id_);if(!def||!def->held)return {};
 text=language_.locale()?U"Hold the assigned keys while interacting. Use keyboard keys, middle or side buttons; wheel and double-click cannot be held.":U"按住所设按键后操作。可用键盘、中键或侧键；滚轮、双击不能用于持续按住的手势。";
 if(id_=="brushSizeAdjust")text+=language_.locale()?U"\nHold and move horizontally over the canvas to resize; no left click is needed.":U"\n按住后在画布内左右移动鼠标调整尺寸，无需按下左键。";
 if(id_=="brushSizeWheelAdjust")text+=language_.locale()?U"\nAssign the held keys here, then hold them and scroll to resize.":U"\n这里只设置需要按住的键；按住后滚动滚轮调整尺寸。";
 std::vector<std::u32string> result(1);const int width=(language_.locale()?440:380)-12;for(auto c:text){if(c==U'\n'){result.emplace_back();continue;}auto next=result.back()+c;if(!result.back().empty()&&font_.measure(next)>width)result.emplace_back(1,c);else result.back()=std::move(next);}return result;}
 int height()const{return 200+(state_.expanded?expandedHeight():0)+int(hintLines().size())*12;}
 void toggleExpanded(){state_.expanded=!state_.expanded;sync();auto r=bounds();r.h=height()*uiScale;setBounds(r);}
 void key(ui::KeyMessage& event){if(event.scancode()==ui::kKeyEsc){closeWindow(nullptr);return;}if(event.repeat())return;if(event.scancode()==ui::kKeySpace)spaceHeld_=true;state_.record(shortcuts::eventText(event,shortcuts::keyboardKey(event),spaceHeld_));sync();}
public:
 ShortcutRecorder(const PixelFont& font,const Skin& skin,const Skin& icons,const ShortcutLanguage& language,shortcuts::Bindings& draft,std::string id,int index,std::function<void()> changed):PixelDialog(skin,"",ui::PopupWindow::ClickBehavior::CloseOnClickInOtherWindow),font_(font),skin_(skin),language_(language),draft_(draft),id_(std::move(id)),index_(index),state_(index>=0&&std::size_t(index)<shortcuts::forId(draft,id_).size()?shortcuts::forId(draft,id_)[index]:std::string{}),changed_(std::move(changed)){
  setAutoRemap(false);setWantFocus(false);setEnterBehavior(ui::PopupWindow::EnterBehavior::DoNothingOnEnter);
  capture_=new ShortcutCaptureEntry(font,skin);capture_->keyDown=[this](auto& e){key(e);};capture_->keyUp=[this](auto& e){if(e.scancode()==ui::kKeySpace)spaceHeld_=false;};capture_->lostFocus=[this]{spaceHeld_=false;};capture_->setFocusMagnet(true);addChild(capture_);
  apply_=new PixelButton(font,skin,index<0?language_.text("shortcuts.add",U"添加"):language_.text("shortcuts.change",U"修改"),[this]{apply();});cancel_=new PixelButton(font,skin,language_.text("common.cancel",U"取消"),[this]{closeWindow(nullptr);});clear_=new PixelButton(font,skin,language_.text("shortcuts.clear",U"清除快捷键"),[this]{state_.clear();sync();});close_=new PixelButton(font,skin,U"",[this]{closeWindow(nullptr);});close_->iconSkin=&icons;close_->icon="close";close_->skinStyle="icon_button";
  mouseToggle_=new PixelButton(font,skin,language_.locale()?U"Mouse actions":U"鼠标操作",[this]{toggleExpanded();});mouseToggle_->iconSkin=&icons;mouseToggle_->iconWithCaption=true;
  for(auto child:{apply_,cancel_,clear_,close_,mouseToggle_})addChild(child);
  for(unsigned i=0;i<modifiers_.size();++i){auto name=shortcuts::RecorderState::modifiers[i];modifiers_[i]=new PixelCheckbox(font,skin,unicodeText(name),state_.checked.count(name)!=0,[this,name](bool checked){state_.modifier(name,checked);sync();});addChild(modifiers_[i]);}
  for(unsigned i=0;i<actions_.size();++i){auto action=shortcuts::RecorderState::actions[i];actions_[i]=new PixelCheckbox(font,skin,language_.binding(action),state_.mouse==action,[this,action](bool checked){state_.choose(action,checked);sync();});addChild(actions_[i]);}
  sync();
 }
 bool validCandidate()const{return state_.canApply(id_,index_);}
 void sync(){const auto value=state_.candidate();capture_->setText(value.empty()?utf8Text(language_.text("shortcuts.unset",U"未设置")):utf8Text(language_.binding(value)));apply_->setEnabled(validCandidate());mouseToggle_->icon=state_.expanded?"up":"down";for(unsigned i=0;i<modifiers_.size();++i)modifiers_[i]->setChecked(state_.checked.count(shortcuts::RecorderState::modifiers[i])!=0);for(unsigned i=0;i<actions_.size();++i){actions_[i]->setVisible(state_.expanded&&shortcuts::supportedBinding(id_,shortcuts::RecorderState::actions[i]));actions_[i]->setEnabled(shortcuts::supportedBinding(id_,shortcuts::RecorderState::actions[i]));actions_[i]->setChecked(state_.mouse==shortcuts::RecorderState::actions[i]);}invalidate();}
 std::string candidate()const{return state_.candidate();}
 const std::vector<std::string>& displaced()const{return displaced_;}
 void apply(){if(!validCandidate())return;displaced_=shortcuts::assign(draft_,id_,state_.candidate(),index_);changed_();closeWindow(nullptr);}
 void smokeCandidate(std::string value){clear_->Click();if(index_<0&&validCandidate())throw std::runtime_error("New empty recorder accepted");mouseToggle_->Click();actions_[2]->Click();modifiers_[3]->Click();if(state_.candidate()!="Space+MouseMiddle")throw std::runtime_error("Mouse/modifier controls not wired");modifiers_[0]->Click();if(state_.candidate()!="Ctrl+Space+MouseMiddle")throw std::runtime_error("Modifier selection order");state_.record("Ctrl+F8");sync();if(!state_.mouse.empty()||!modifiers_[0]->checked()||modifiers_[3]->checked())throw std::runtime_error("Keyboard input retained mouse choice");ui::KeyMessage space(ui::kKeyDownMessage,ui::kKeySpace,ui::kKeyNoneModifier,' ',0);capture_->onProcessMessage(&space);ui::KeyMessage letter(ui::kKeyDownMessage,ui::kKeyA,ui::kKeyCtrlModifier,'a',0);capture_->onProcessMessage(&letter);if(state_.candidate()!="Ctrl+Space+A")throw std::runtime_error("Held Space missing from recorded chord");capture_->lostFocus();capture_->onProcessMessage(&letter);if(state_.candidate()!="Ctrl+A")throw std::runtime_error("Blur retained held Space");state_.record(std::move(value));sync();}
 gfx::Size minimumDialogSize(int)const override{return {(language_.locale()?440:380)*uiScale,height()*uiScale};}
 void onResize(ui::ResizeEvent& event)override{setBoundsQuietly(event.bounds());const auto r=bounds();int w=r.w/uiScale,h=r.h/uiScale;auto place=[&](ui::Widget* c,gfx::Rect b){c->setBounds(uiPhysical(b).offset(r.origin()));};layoutHeaderButton(close_);place(capture_,{6,DialogLayout::bodyTop,w-12,textControlHeight});for(unsigned i=0;i<modifiers_.size();++i)place(modifiers_[i],{6+int(i)*(w-12)/5,DialogLayout::bodyTop+28,(w-12)/5,20});place(mouseToggle_,{6,DialogLayout::bodyTop+54,w-12,20});unsigned slot=0;for(unsigned i=0;i<actions_.size();++i)if(shortcuts::supportedBinding(id_,shortcuts::RecorderState::actions[i])){place(actions_[i],{6+int(slot%2)*(w-12)/2,DialogLayout::bodyTop+80+int(slot/2)*22,(w-12)/2,20});++slot;}const int cw=std::max(86,font_.measure(clear_->caption)+14),bw=std::max(55,font_.measure(cancel_->caption)+14),aw=std::max(55,font_.measure(apply_->caption)+14);place(clear_,{6,DialogLayout::footer(h),cw,textControlHeight});place(cancel_,{w-8-aw-bw,DialogLayout::footer(h),bw,textControlHeight});place(apply_,{w-6-aw,DialogLayout::footer(h),aw,textControlHeight});}
 void paintDialogContents(ui::PaintEvent& event)override{auto& g=*event.graphics();UiPaintScale scale(g);const auto r=uiLogical(clientBounds());const auto* definition=shortcuts::find(id_);drawDialogTitle(font_,g,r,definition?language_.command(id_,definition->label):language_.text("shortcuts.addTitle",U"录入快捷键"));int y=DialogLayout::bodyTop+80+(state_.expanded?expandedHeight():0);for(const auto& line:hintLines()){font_.draw(g,line,r.x+6,r.y+y,skin_["muted"]);y+=12;}if(!hintLines().empty())y+=6;
  std::u32string owners,shared;for(const auto& owner:shortcuts::owners(draft_,state_.candidate(),id_)){const auto* other=shortcuts::find(owner);auto& out=shortcuts::mayShare(id_,owner)?shared:owners;if(!out.empty())out+=language_.text("shortcuts.labelSeparator",U"、");out+=other?language_.command(owner,other->label):unicodeText(owner);}std::u32string hint=!owners.empty()?language_.format("shortcuts.assignedTo",U"已分配给：{commands}",{{U"commands",owners}}):!shared.empty()?language_.format("shortcuts.sharedWith",U"与 {commands} 共享并循环切换",{{U"commands",shared}}):language_.text("shortcuts.available",U"未分配");if(!shortcuts::supportedBinding(id_,state_.candidate()))hint=language_.locale()?U"This binding is not supported for this action.":U"此操作不支持该组合，请重新录入。";hint=language_.text("shortcuts.currentAssignment",U"当前分配")+U" "+hint;g.saveClip();g.clipRect({r.x+6,r.y+y,r.w-12,18});font_.draw(g,hint,r.x+6,r.y+y,skin_["muted"]);g.restoreClip();}
 bool onProcessMessage(ui::Message* message)override{if(processDialogGeometry(message))return true;if(message->type()==ui::kKeyDownMessage&&static_cast<ui::KeyMessage*>(message)->scancode()==ui::kKeyEsc){closeWindow(nullptr);return true;}return PixelPopupWindow::onProcessMessage(message);}
};
}
