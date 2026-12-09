#pragma once
#include "extension_form_state.h"
#include "modal_shade.h"
#include "native_ui_motion_layers.h"
#include "pixel_text_area.h"
#include "extension_form_files.h"
#include "extension_form_image.h"
#include "canvas_renderer.h"
#include "panel_docking.h"
#include "lua_script_numeric_widgets.h"
#include "ui/resize_event.h"
#include "ui/close_event.h"
#include "ui/tooltips.h"
#include "ui/manager.h"
#include <deque>
#include <set>
namespace moon::extension {
inline std::u32string fitControlCopy(const PixelFont& font,const std::u32string& text,int width){if(width<=0)return {};if(font.measure(text)<=width)return text;const std::u32string dots=U"…";const int budget=width-font.measure(dots);if(budget<0)return {};int used=0;std::size_t count=0;for(auto code:text){const int advance=font.measure(std::u32string(1,code));if(used+advance>budget)break;used+=advance;++count;}return text.substr(0,count)+dots;}

// Shared choice row for extension forms and the preferences list.
class PixelChoiceButton final:public PixelButton {
  std::u32string description_,titleSource_;
public:
  PixelChoiceButton(const PixelFont&,const Skin&,std::u32string label,std::u32string description,std::function<void()> click);
  void onPaint(ui::PaintEvent&) override;
};
inline PixelChoiceButton::PixelChoiceButton(const PixelFont& font,const Skin& skin,std::u32string label,
                                   std::u32string description,std::function<void()> click)
  :PixelButton(font,skin,std::move(label),std::move(click)),description_(std::move(description)),titleSource_(caption){}

inline void PixelChoiceButton::onPaint(ui::PaintEvent& event){
  const bool menuRow=skinStyle=="menu-row";
  if(!menuRow){
    auto title=std::move(caption);caption.clear();PixelButton::onPaint(event);caption=std::move(title);
  }
  auto& g=*event.graphics();
  PhysicalViewportClip viewport(g,paletteViewport?std::optional<gfx::Rect>(paletteViewport().offset(-bounds().origin())):std::nullopt);
  UiPaintScale scale(g);
  const auto r=uiLogical(clientBounds());
  if(menuRow){
    g.fillRect(skin_["background"],r);
    drawMenuRowMaterial(*this,g,skin_,r,isEnabled()&&(active||hasMouse()||isSelected()));
  }
  const int inset=UiSpacing::related;
  const int width=std::max(0,r.w-2*inset);
  const int detailWidth=std::min(font_.measure(description_),width*45/100);
  const auto detail=fitControlCopy(font_,description_,detailWidth);
  const auto title=fitControlCopy(font_,titleSource_,width-detailWidth-(detailWidth?inset:0));
  const auto titleInk=font_.inkBounds(title),detailInk=font_.inkBounds(detail);
  g.saveClip();g.clipRect({r.x+inset,r.y,width,r.h});
  font_.draw(g,title,r.x+inset-titleInk.x,DialogLayout::centeredInkY(font_,title,r.y,r.h),skin_[isEnabled()?"text":"muted"]);
  font_.draw(g,detail,r.x2()-inset-detailInk.x2(),DialogLayout::centeredInkY(font_,detail,r.y,r.h),skin_["muted"]);
  g.restoreClip();
}

// Native controls own no extension execution. Messages are queued until pump,
// preventing returned models from destroying widgets inside their callbacks.
class FormWindow final:public PixelDialog {
 using Object=winrt::Windows::Data::Json::JsonObject;using Array=winrt::Windows::Data::Json::JsonArray;using Value=winrt::Windows::Data::Json::IJsonValue;using Json=winrt::Windows::Data::Json::JsonValue;using Type=winrt::Windows::Data::Json::JsonValueType;
 struct ImageEntry{std::shared_ptr<FormImageMemory> memory;os::SurfaceRef surface;int width=0,height=0;bool failed=false;};
 std::map<std::wstring,ImageEntry> images_;bool imageError_=false;std::optional<FormImageTask> imageTask_;std::wstring decodingImage_;
 struct ImageUpload{std::wstring source;FormImage image;os::SurfaceRef surface;int row=0;};std::optional<ImageUpload> imageUpload_;std::uint64_t imageUploadPumps_=0;
 struct FileRead{FormState::ImportTicket ticket;FormFileReadTask task;};std::optional<FileRead> fileRead_;std::optional<FormState::ImportEncoding> fileEncoding_;
 struct FileWrite{FormState::ExportTicket ticket;std::future<void> task;};
 std::optional<FormState::ExportDecoding> fileDecoding_;std::optional<FileWrite> fileWrite_;
 void pumpFileExport(){
  if(fileWrite_){if(fileWrite_->task.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;auto write=std::move(*fileWrite_);fileWrite_.reset();try{write.task.get();state().completeExport(write.ticket,L"文件已导出");}catch(const std::exception& error){state().completeExport(write.ticket,winrt::to_hstring(error.what()));}catch(const winrt::hresult_error& error){state().completeExport(write.ticket,error.message());}sync();}
  if(!fileDecoding_)fileDecoding_=state().takeExport();if(!fileDecoding_)return;
  const auto ticket=fileDecoding_->ticket;if(!state().ownsExport(ticket)){fileDecoding_.reset();return;}
  try{
   if(!fileDecoding_->advance())return;auto file=std::move(fileDecoding_->file);fileDecoding_.reset();
   if(save_){ModalCall modal(*this);const auto saved=save_(file);state().completeExport(ticket,saved?L"文件已导出":L"已取消导出");}
   else{std::optional<std::filesystem::path> path;{ModalCall modal(*this);path=chooseSavePath?chooseSavePath(file):FormFiles(GetActiveWindow()).chooseSavePath(file);}
    if(path){fileWrite_=FileWrite{ticket,startFormFileWrite(std::move(*path),std::move(file.bytes),writeFile?writeFile:writeBinaryFileAtomic)};}
    else state().completeExport(ticket,L"已取消导出");
   }
  }catch(const std::exception& error){fileDecoding_.reset();state().completeExport(ticket,winrt::to_hstring(error.what()));}catch(const winrt::hresult_error& error){fileDecoding_.reset();state().completeExport(ticket,error.message());}sync();
 }
 void cancelFileRead(){if(fileRead_)fileRead_->task.cancel();fileRead_.reset();fileEncoding_.reset();}
 void pumpFileRead(){
  if(fileEncoding_&&!state().continueImport(fileEncoding_->ticket)){fileEncoding_.reset();sync();}
  if(fileRead_){if(!state().continueImport(fileRead_->ticket)){cancelFileRead();sync();return;}if(fileRead_->task.result.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;auto read=std::move(*fileRead_);fileRead_.reset();try{fileEncoding_=state().encodeImport(read.ticket,read.task.result.get());sync();}catch(const std::exception& error){state().failImport(read.ticket,winrt::to_hstring(error.what()).c_str());sync();}catch(const winrt::hresult_error& error){state().failImport(read.ticket,error.message().c_str());sync();}}
  if(fileEncoding_){const auto ticket=fileEncoding_->ticket;try{if(fileEncoding_->advance()){queue(state().finishImport(*fileEncoding_));fileEncoding_.reset();}}catch(const std::exception& error){fileEncoding_.reset();state().failImport(ticket,winrt::to_hstring(error.what()).c_str());sync();}catch(const winrt::hresult_error& error){fileEncoding_.reset();state().failImport(ticket,error.message().c_str());sync();}}
 }
 // CSS pre-wrap uses eight-space tab stops relative to the start of a line.
 static int messageAdvance(const PixelFont& font,char32_t code,int x){const int tab=std::max(1,font.measure(U" ")*8);return code==U'\t'?tab-x%tab:font.measure(std::u32string(1,code));}
 static int messageWidth(const PixelFont& font,const std::u32string& text){int x=0;for(auto code:text)x+=messageAdvance(font,code,x);return x;}
 static std::vector<std::u32string> messageLines(const PixelFont& font,const std::u32string& text,int width){
  std::vector<std::u32string> lines;std::u32string line;int used=0;std::size_t lastSpace=std::u32string::npos;
  for(std::size_t i=0;i<text.size();++i){const auto code=text[i];
   if(code==U'\r'||code==U'\n'){if(code==U'\r'&&i+1<text.size()&&text[i+1]==U'\n')++i;lines.push_back(std::move(line));line.clear();used=0;lastSpace=std::u32string::npos;continue;}
   while(!line.empty()&&used+messageAdvance(font,code,used)>width){
    if(lastSpace!=std::u32string::npos&&lastSpace+1<line.size()){auto tail=line.substr(lastSpace+1);line.resize(lastSpace+1);lines.push_back(std::move(line));line=std::move(tail);used=messageWidth(font,line);}
    else{lines.push_back(std::move(line));line.clear();used=0;}
    lastSpace=std::u32string::npos;for(std::size_t j=0;j<line.size();++j)if(line[j]==U' '||line[j]==U'\t')lastSpace=j;
   }
   used+=messageAdvance(font,code,used);line+=code;if(code==U' '||code==U'\t')lastSpace=line.size()-1;
  }
  lines.push_back(std::move(line));return lines;
 }

 class FormButton:public PixelButton{std::u32string visible_;public:FormButton(const PixelFont& font,const Skin& skin,std::u32string label,std::function<void()> click):PixelButton(font,skin,std::move(label),std::move(click)){}void onResize(ui::ResizeEvent& event)override{PixelButton::onResize(event);visible_=fitControlCopy(font_,caption,std::max(0,bounds().w/uiScale-6));}void onPaint(ui::PaintEvent& event)override{auto full=std::move(caption);caption=visible_;PixelButton::onPaint(event);caption=std::move(full);}const std::u32string& visibleCopy()const{return visible_;}};
 class FormCheckbox final:public PixelCheckbox{std::u32string visible_;public:using PixelCheckbox::PixelCheckbox;void onResize(ui::ResizeEvent& event)override{PixelCheckbox::onResize(event);visible_=fitControlCopy(font_,caption,std::max(0,bounds().w/uiScale-15));}void onPaint(ui::PaintEvent& event)override{auto full=std::move(caption);caption=visible_;PixelCheckbox::onPaint(event);caption=std::move(full);}const std::u32string& visibleCopy()const{return visible_;}};
 class FormDropdown final:public PixelDropdown{mutable std::u32string full_,visible_;mutable int width_=-1;std::vector<std::wstring> keys_;std::wstring key_;bool menuOpen_=false;public:using PixelDropdown::PixelDropdown;void configureKeys(std::vector<std::wstring> keys,std::wstring key){keys_=std::move(keys);key_=std::move(key);}void showFormOptions(){if(!isEnabled()||menuOpen_)return;PixelMenu menu(skin_);ui::TooltipManager tips;for(int i=0;i<int(keys_.size());++i){auto item=new PixelMenuItem(font_,skin_,optionLabels_[i]);item->menuMarks=menuMarks;item->checked=[this,i]{return keys_[i]==key_;};if(i<int(optionTooltips.size()))tips.addTooltipFor(item,optionTooltips[i]);item->Click.connect([this,i]{selectKey(i);if(changed)changed(i);});menu.addChild(item);}if(keys_.empty())return;menu.setMinSize({bounds().w,0});menuOpen_=true;if(popupStateChanged)popupStateChanged(true);try{menu.showPopup({bounds().x,bounds().y2()+2*uiScale},display());}catch(...){menuOpen_=false;if(popupStateChanged)popupStateChanged(false);throw;}menuOpen_=false;if(popupStateChanged)popupStateChanged(false);requestFocus();}std::vector<std::u32string> optionLabels_;void configureLabels(std::vector<std::u32string> labels){optionLabels_=std::move(labels);}void onClick()override{showFormOptions();}bool keyMarked(int index)const{return index>=0&&index<int(keys_.size())&&keys_[index]==key_;}void selectKey(int index){if(index<0||index>=int(keys_.size()))return;key_=keys_[index];const auto first=std::find(keys_.begin(),keys_.end(),key_);setSelectedIndex(int(first-keys_.begin()));}bool onProcessMessage(ui::Message* message)override{if(isEnabled()&&message->type()==ui::kKeyDownMessage){const auto code=static_cast<ui::KeyMessage*>(message)->scancode();if((code==ui::kKeyDown||code==ui::kKeyUp)&&!keys_.empty()){const auto found=std::find(keys_.begin(),keys_.end(),key_);const auto current=found==keys_.end()?0:int(found-keys_.begin());const auto next=(current+(code==ui::kKeyDown?1:int(keys_.size())-1))%int(keys_.size());selectKey(next);if(changed)changed(next);return true;}}return PixelDropdown::onProcessMessage(message);}std::u32string visibleCopy()const{const int width=std::max(0,bounds().w/uiScale-18);if(width!=width_||full_!=caption){width_=width;full_=caption;visible_=fitControlCopy(font_,caption,width);}return visible_;}void onPaint(ui::PaintEvent& event)override{auto copy=visibleCopy();auto full=std::move(caption);caption=std::move(copy);PixelDropdown::onPaint(event);caption=std::move(full);}};
 // Browser maxlength counts UTF-16 units; ui::Entry counts glyph boxes.
 class TextEntry final:public PixelEntry{int limit_=64;public:TextEntry(const PixelFont& font,const Skin& skin,int limit=64):PixelEntry(font,skin),limit_(std::clamp(limit,1,1000)){setMaxTextLength(limit_);}void onChange()override{if(hasProperty("moonsprite.ime-result-inserting"))return;auto value=unicodeText(text());std::size_t count=0,units=0;while(count<value.size()&&units+(value[count]>0xffff?2:1)<=limit_){units+=value[count]>0xffff?2:1;++count;}if(count<value.size()){const int caret=caretPos();value.resize(count);std::wstring wide;for(auto code:value){if(code>0xffff){code-=0x10000;wide.push_back(wchar_t(0xd800+(code>>10)));wide.push_back(wchar_t(0xdc00+(code&1023)));}else wide.push_back(wchar_t(code));}setText(winrt::to_string(wide));setCaretPos(std::min(caret,lastCaretPos()));}PixelEntry::onChange();}};
 using NumberLabel=ScriptNumberLabel;
 struct Row{Object node;ui::Widget* widget=nullptr;gfx::Rect logical;gfx::Rect label;std::u32string copy;std::vector<std::u32string> lines;};
 struct Slot{std::wstring id;gfx::Rect logical;};
 std::vector<Slot> slots_;std::vector<std::pair<ui::Widget*,gfx::Rect>> labels_;ui::TooltipManager* tips_=nullptr;

 const PixelFont& font_;const Skin &skin_,&icons_;std::u32string title_;FormState state_;FormWindow* owner_=nullptr;Object prompt_;int promptDepth_=0;std::map<std::wstring,std::unique_ptr<FormWindow>> prompts_;std::set<std::wstring> retainedPrompts_;std::vector<std::wstring> promptOrder_;
 std::filesystem::path geometryPath_;std::wstring extensionId_;Object geometry_;bool geometryDirty_=false;std::string geometryError_;bool autoHeight_=true,autoWidth_=true,placing_=false,centeredOnOpen_=false;std::wstring fitKey_;gfx::Rect geometryArea_;
 std::wstring geometryKey(const Object& prompt)const{auto compact=field(prompt,L"compact");return L"extension-prompt:"+this->rootConst().extensionId_+L":"+text(prompt,L"id")+(compact&&compact.ValueType()==Type::Boolean&&compact.GetBoolean()?L":compact":L"");}
 const FormWindow& rootConst()const{return owner_?owner_->rootConst():*this;}
 void rememberGeometry(){if(!owner_||!display()||bounds().isEmpty())return;auto& host=root();if(host.geometryPath_.empty())return;const auto area=display()->bounds(),box=bounds();Object value;value.Insert(L"x",Json::CreateNumberValue(double(box.x-area.x)/uiScale));value.Insert(L"y",Json::CreateNumberValue(double(box.y-area.y)/uiScale));value.Insert(L"width",Json::CreateNumberValue(double(box.w)/uiScale));if(!autoHeight_)value.Insert(L"height",Json::CreateNumberValue(double(box.h)/uiScale));value.Insert(L"viewportWidth",Json::CreateNumberValue(double(area.w)/uiScale));value.Insert(L"viewportHeight",Json::CreateNumberValue(double(area.h)/uiScale));const auto key=geometryKey(prompt_);if(!host.geometry_.HasKey(key)||host.geometry_.GetNamedValue(key).Stringify()!=value.Stringify()){host.geometry_.Insert(key,value);host.geometryDirty_=true;}}
 void flushGeometry(bool force=false){if(!force&&ui::Manager::getDefault()->getCapture())return;if(owner_){root().flushGeometry(force);return;}if(!geometryDirty_||geometryPath_.empty())return;geometryDirty_=false;try{auto encoded=winrt::to_string(geometry_.Stringify());if(!geometryPath_.parent_path().empty())std::filesystem::create_directories(geometryPath_.parent_path());writeBinaryFileAtomic(geometryPath_,{encoded.begin(),encoded.end()});geometryError_.clear();}catch(const std::exception& error){geometryError_=error.what();}}
 gfx::Rect restorePromptGeometry(const Object& prompt,gfx::Rect fallback){const auto& host=root();const auto key=geometryKey(prompt);if(host.geometryPath_.empty()||!host.geometry_.HasKey(key))return fallback;try{const auto saved=host.geometry_.GetNamedObject(key);autoHeight_=!saved.HasKey(L"height");const auto area=display()->bounds();const int vw=std::max(1,area.w/uiScale),vh=std::max(1,area.h/uiScale);auto valid=[&](const wchar_t* key,double fallback){return std::clamp(number(saved,key,fallback),-1000000.,1000000.);};int w=int(valid(L"width",fallback.w/uiScale)),h=int(valid(L"height",fallback.h/uiScale));w=w>vw*1.25?fallback.w/uiScale:std::max(180,std::min(vw-12,w));h=h>vh*1.25?fallback.h/uiScale:std::max(120,std::min(vh-12,h));const auto floor=minimumDialogSize(w*uiScale);w=std::min(std::max(1,vw-24),std::max(w,floor.w/uiScale));h=std::min(std::max(1,vh-24),std::max(h,floor.h/uiScale));auto remapped=panels::resizeFloatingPosition({int(valid(L"x",0)),int(valid(L"y",0)),w,h},{0,0,std::max(1,int(valid(L"viewportWidth",vw))),std::max(1,int(valid(L"viewportHeight",vh)))},{0,0,vw,vh});return {area.x+remapped.x*uiScale,area.y+remapped.y*uiScale,w*uiScale,h*uiScale};}catch(...){return fallback;}}
 FormState& state(){return owner_?owner_->state():state_;}
 const FormState& state()const{return owner_?owner_->state():state_;}
std::map<std::wstring,PixelTextArea*> retainedTextAreas_;std::map<std::wstring,int> textHeights_,textResizeRemainder_;bool resizingText_=false;
std::vector<Row> rows_;PixelViewport* viewport_=nullptr;PixelScrollBar* bar_=nullptr;PixelButton *close_=nullptr,*done_=nullptr,*retry_=nullptr;std::deque<Object> actions_;bool closing_=false,dirty_=false;int scroll_=0,total_=0;int modalCalls_=0;bool pumping_=false,hostClosePending_=false,userClosePending_=false,restartPending_=false;
 FormWindow& root(){return owner_?owner_->root():*this;}
 struct ModalCall{FormWindow& root;explicit ModalCall(FormWindow& window):root(window.root()){++root.modalCalls_;}~ModalCall(){--root.modalCalls_;}};
 std::function<void(Object)> send_;std::function<void()> closed_,restart_;FormState::Save save_;
 static Value field(const Object& node,const wchar_t* key){return node.HasKey(key)?node.GetNamedValue(key):Value{nullptr};}
 static bool compactLayout(const Object& node){
  const auto value=field(node,L"compact");
  return value&&value.ValueType()==Type::Boolean&&value.GetBoolean();
 }
 static std::wstring text(const Object& node,const wchar_t* key){auto v=field(node,key);return v&&v.ValueType()==Type::String?std::wstring(v.GetString()):std::wstring{};}
 static double number(const Object& node,const wchar_t* key,double fallback){auto v=field(node,key);return v&&v.ValueType()==Type::Number&&std::isfinite(v.GetNumber())?v.GetNumber():fallback;}
 void resizeTextArea(const std::wstring& id,int physicalDelta){
  auto found=std::find_if(rows_.begin(),rows_.end(),[&](const Row& row){return text(row.node,L"id")==id&&dynamic_cast<PixelTextArea*>(row.widget);});if(found==rows_.end())return;
  auto& remainder=textResizeRemainder_[id];const int amount=remainder+physicalDelta;remainder=amount%uiScale;const int oldHeight=found->logical.h,newHeight=std::clamp(oldHeight+amount/uiScale,32,180),delta=newHeight-oldHeight;if(!delta)return;
  const int edge=found->logical.y2();found->logical.h=newHeight;textHeights_[id]=newHeight;
  for(auto& row:rows_){if(&row==&*found)continue;if(row.logical.y>=edge-2)row.logical.y+=delta;if(!row.label.isEmpty()&&row.label.y>=edge)row.label.y+=delta;if(text(row.node,L"type")==L"slot-frame"&&row.logical.y<edge&&row.logical.y2()>=edge)row.logical.h+=delta;}
  for(auto& label:labels_)if(label.second.y>=edge)label.second.y+=delta;
  for(auto& slot:slots_){if(slot.logical.y>=edge)slot.logical.y+=delta;else if(slot.logical.y2()>=edge)slot.logical.h+=delta;}
  total_+=delta;auto box=bounds();box.h+=delta*uiScale;if(display())box.h=std::min(box.h,display()->bounds().h);resizingText_=true;setBounds(box);resizingText_=false;layout();invalidate();
 }
 void editDraft(const std::wstring& id,const Value& value){const auto before=state().renderedIds();if(!state().edit(id,value))return;if(before!=state().renderedIds()){auto* root=this;while(root->owner_)root=root->owner_;root->dirty_=true;}}
 void retrySession(){if(owner_||closing_||!state().active()||restartPending_)return;cancelFileRead();fileDecoding_.reset();fileWrite_.reset();state().retry();actions_.clear();restartPending_=true;dirty_=true;sync();}
 void queue(std::optional<Object> message){if(owner_){owner_->queue(message);return;}if(message)actions_.push_back(*message);sync();}
 void requestClose(){if(closing_||!prompts_.empty())return;if(owner_){queue(state().click(text(prompt_,L"id")));return;}if(state().busy())return;userClosePending_=true;closeFromHost();}
 void sync(){const bool blocked=!prompts_.empty();close_->setEnabled(!blocked&&!state().busy());done_->setEnabled(!blocked&&!state().busy());for(auto& row:rows_)if(row.widget){auto disabled=field(row.node,L"disabled");row.widget->setEnabled(!blocked&&!state().busy()&&!FormState::displayBoolean(disabled));}for(auto& prompt:prompts_)prompt.second->sync();invalidate();}
 void hint(ui::Widget* widget,const Object& node){const auto enabled=field(node,L"tooltip");if(enabled&&enabled.ValueType()==Type::Boolean&&!enabled.GetBoolean())return;auto label=text(node,L"label"),description=text(node,L"tooltip");if(!description.empty())label+=L" — "+description;if(!label.empty())tips_->addTooltipFor(widget,winrt::to_string(label));}
 void description(const Object& node,int x,int& y,int width){const auto value=text(node,L"description");if(value.empty())return;Object copy;copy.Insert(L"id",Json::CreateStringValue(text(node,L"id")+L":description"));copy.Insert(L"type",Json::CreateStringValue(L"text"));copy.Insert(L"label",Json::CreateStringValue(value));rows_.push_back({copy,nullptr,{x,y,width,10}});labelHint(copy,{x,y,width,10});y+=16;}
 void labelHint(const Object& node,const gfx::Rect& box){if(text(node,L"label").empty())return;ui::Widget* target;if(text(node,L"type")==L"number"){const auto id=text(node,L"id");target=new NumberLabel([this,id]{return dynamic_cast<ScriptNumberEntry*>(controlForCheck(id));});}else target=new ui::Widget(ui::kGenericWidget);target->setTransparent(true);viewport_->addChild(target);labels_.push_back({target,box});hint(target,node);}
 static bool inside(ui::Widget* target,const ui::Widget* parent){for(;target;target=target->parent())if(target==parent)return true;return false;}
 FormWindow* activePrompt(){for(auto it=promptOrder_.rbegin();it!=promptOrder_.rend();++it){auto found=prompts_.find(*it);if(found!=prompts_.end()){auto* nested=found->second->activePrompt();return nested?nested:found->second.get();}}return nullptr;}
 bool containsFormTarget(ui::Widget* target)const{if(inside(target,this))return true;for(const auto& entry:prompts_)if(entry.second->containsFormTarget(target))return true;return false;}
 std::wstring focusedControl()const{auto* focus=ui::Manager::getDefault()->getFocus();for(const auto& row:rows_)if(row.widget&&inside(focus,row.widget))return text(row.node,L"id");return {};}
 void focusBody(){ui::Manager::getDefault()->focusFirstChild(viewport_);}
 int compactMessageWidth(const Array& nodes,int maximum)const{int result=std::max(100,font_.measure(title_)+28-2*contentSideInset());auto lineWidth=[&](const std::wstring& copy){const auto content=unicodeText(winrt::to_string(copy));std::u32string line;int width=0;for(auto ch:content){if(ch==U'\n'){width=std::max(width,font_.measure(line));line.clear();}else line+=ch;}return std::max(width,font_.measure(line));};for(const auto& value:nodes)if(value.ValueType()==Type::Object){const auto node=value.GetObject();if(text(node,L"type")==L"row"){auto children=field(node,L"children");int width=0;if(children&&children.ValueType()==Type::Array)for(const auto& child:children.GetArray())if(child.ValueType()==Type::Object){const auto button=child.GetObject();width+=(width?UiSpacing::related:0)+lineWidth(text(button,L"label"))+12;}result=std::max(result,width);}else result=std::max(result,lineWidth(text(node,L"label")));}return std::clamp(result,100,std::max(100,maximum));}
 int contentPadding()const{return !owner_&&FormState::displayBoolean(field(state().view(),L"fitContent"))?int(std::clamp(number(state().view(),L"padding",DialogLayout::inset),double(UiSpacing::related),double(DialogLayout::inset))):DialogLayout::inset;}
 // Compact padding is measured inside the actual dialog material, not its outer rectangle.
 int contentSideInset()const{const auto it=skin_.assets.patches.find("dialog_frame");const int border=it==skin_.assets.patches.end()?0:std::max(it->second.left,it->second.right);return border+contentPadding();}
 int contentBottomInset()const{return DialogLayout::footerInset;}
 int contentTop()const{return FloatingColumnChrome::headerHeight+contentPadding();}
 void build(){const auto layoutKey=text(state().view(),L"layoutKey");if(!owner_&&!layoutKey.empty()&&layoutKey!=fitKey_){fitKey_=layoutKey;autoWidth_=autoHeight_=true;}const auto focused=focusedControl();int caret=-1;ui::Entry::Range selection;std::string entryDraft;if(auto* entry=dynamic_cast<PixelEntry*>(controlForCheck(focused))){caret=entry->caretPos();selection=entry->selectedRange();entryDraft=entry->text();}const bool hadPrompts=!prompts_.empty();retainedPrompts_.clear();promptOrder_.clear();if(tips_){removeChild(tips_);delete tips_;}tips_=new ui::TooltipManager;addChild(tips_);for(auto& label:labels_){viewport_->removeChild(label.first);delete label.first;}labels_.clear();slots_.clear();imageError_=false;unsupported_.clear();std::set<std::wstring> retained;for(auto& row:rows_)if(row.widget){viewport_->removeChild(row.widget);if(auto* area=dynamic_cast<PixelTextArea*>(row.widget))retainedTextAreas_[text(row.node,L"id")]=area;else delete row.widget;}rows_.clear();const auto ids=state().renderedIds();const std::set<std::wstring> shown(ids.begin(),ids.end());const bool fitted=!owner_&&FormState::displayBoolean(field(state().view(),L"fitContent"));if(fitted&&FormState::displayBoolean(field(state().view(),L"autoContentWidth")))state().view().Insert(L"contentWidth",Json::CreateNumberValue(compactMessageWidth(state().view().GetNamedArray(L"nodes"),int(number(state().view(),L"contentWidth",256)))));if(fitted&&autoWidth_){const int requested=int(std::clamp(number(state().view(),L"contentWidth",bounds().w/uiScale-2*contentSideInset()),100.,1000.))+2*contentSideInset();const int desired=display()?std::min(requested,std::max(1,display()->bounds().w/uiScale)):requested;if(bounds().w!=desired*uiScale){auto box=bounds();box.x+=(box.w-desired*uiScale)/2;box.w=desired*uiScale;if(display()){const auto area=display()->bounds();box.x=std::clamp(box.x,area.x,std::max(area.x,area.x2()-box.w));}placing_=true;setBounds(box);placing_=false;dirty_=false;}}const auto width=std::max(fitted?1:100,bounds().w/uiScale-(fitted?2*contentSideInset():27));const auto children=owner_?field(prompt_,L"children"):field(state().view(),L"nodes");total_=children&&children.ValueType()==Type::Array?append(children.GetArray(),fitted?contentSideInset():6,0,width,owner_?promptDepth_+1:0,shown,!owner_):0;
 for(auto it=prompts_.begin();it!=prompts_.end();)if(!retainedPrompts_.count(it->first)){it->second->closeFromHost();it=prompts_.erase(it);}else ++it;for(auto& item:retainedTextAreas_)delete item.second;retainedTextAreas_.clear();for(const auto& row:rows_)if(text(row.node,L"type")==L"image")retained.insert(text(row.node,L"src"));for(auto it=images_.begin();it!=images_.end();)if(!retained.count(it->first))it=images_.erase(it);else ++it;if(imageTask_&&!images_.count(decodingImage_))imageTask_->cancel();if(imageUpload_&&!images_.count(imageUpload_->source))imageUpload_.reset();for(auto& row:rows_)row.copy=fitControlCopy(font_,unicodeText(winrt::to_string(text(row.node,L"label"))),row.label.isEmpty()?row.logical.w:row.label.w);fitHeight();if(!owner_&&FormState::displayBoolean(field(state().view(),L"minimumContentSize"))){auto box=bounds();const auto floor=minimumDialogSize(box.w);if(box.w<floor.w||box.h<floor.h){box.w=std::max(box.w,floor.w);box.h=std::max(box.h,floor.h);placing_=true;setBounds(box);placing_=false;}}centerOpening();layout();sync();if(auto* prompt=activePrompt()){if(!inside(ui::Manager::getDefault()->getFocus(),prompt))prompt->focusBody();}else if(isVisible()){auto* target=focused.empty()?nullptr:controlForCheck(focused);if(target&&target->isVisible()&&target->isEnabled()){target->requestFocus();if(auto* entry=dynamic_cast<PixelEntry*>(target);entry&&caret>=0&&entry->text()==entryDraft){if(!selection.isEmpty())entry->selectText(caret==selection.from?selection.to:selection.from,caret);else{entry->deselectText();entry->setCaretPos(caret);}}}else if(hadPrompts)focusBody();}}
 int append(const Array& nodes,int x,int y,int width,int depth,const std::set<std::wstring>& shown,bool root=false){if(depth>8)return y;for(std::uint32_t i=0;i<std::min(root?200u:100u,nodes.Size());++i){const auto item=nodes.GetAt(i);if(item.ValueType()!=Type::Object)continue;auto node=item.GetObject();const auto id=text(node,L"id"),type=text(node,L"type");if(id.empty()||!shown.count(id))continue;
  const auto children=field(node,L"children");
  if(type==L"dialog"){retainedPrompts_.insert(id);promptOrder_.push_back(id);auto& prompt=prompts_[id];const bool fresh=!prompt;if(fresh){prompt=std::make_unique<FormWindow>(font_,skin_,icons_,unicodeText(winrt::to_string(text(node,L"label"))),nullptr,nullptr);prompt->owner_=this;prompt->setDisplay(display(),false);}auto compact=field(node,L"compact");const bool compactPrompt=compact&&compact.ValueType()==Type::Boolean&&compact.GetBoolean();const auto nextKey=children?std::wstring(children.Stringify()):std::wstring{};if(compactPrompt&&(fresh||prompt->fitKey_!=nextKey))prompt->autoHeight_=true;prompt->fitKey_=nextKey;prompt->prompt_=node;prompt->promptDepth_=depth;prompt->title_=unicodeText(winrt::to_string(text(node,L"label")));prompt->chooseFiles=chooseFiles;prompt->choosePaths=choosePaths;if(fresh){auto area=display()->bounds();const int w=std::min(int(std::clamp(number(node,L"width",387),280.,600.))*uiScale,std::max(1,area.w-24*uiScale)),h=std::min((compactPrompt?180:440)*uiScale,std::max(1,area.h-24*uiScale));prompt->placing_=true;auto initial=prompt->restorePromptGeometry(node,{area.x+(area.w-w)/2,area.y+(area.h-h)/2,w,h});if(compactPrompt)prompt->autoHeight_=true;prompt->setBounds(initial);prompt->geometryArea_=area;prompt->placing_=false;}prompt->build();prompt->dirty_=false;if(fresh){prompt->openWindow();if(auto* nested=prompt->activePrompt())nested->focusBody();else prompt->focusBody();}continue;}

  if(type==L"split"||type==L"row"){
   if(children&&children.ValueType()==Type::Array){
    std::vector<Object> visible;const auto array=children.GetArray();
    for(std::uint32_t j=0;j<std::min(type==L"split"?2u:100u,array.Size());++j){auto child=array.GetAt(j);if(child.ValueType()!=Type::Object)continue;auto object=child.GetObject();const auto childId=text(object,L"id");if(!childId.empty()&&shown.count(childId))visible.push_back(object);}
    if(type==L"split"){
     const bool compact=compactLayout(node);
     if((compact?width<=400:bounds().w/uiScale-27<=480)||visible.size()<2){for(auto& child:visible){Array one;one.Append(child);y=append(one,x,y,width,depth+1,shown);}}
     else{const int left=compact?142:std::max(140,(width-6)/3);Array one,two;one.Append(visible[0]);two.Append(visible[1]);const int bottom=append(one,x,y,left,depth+1,shown);y=std::max(bottom,append(two,x+left+6,y,width-left-6,depth+1,shown));}
    }else if(!visible.empty()){
     const auto alignment=text(node,L"align");
     const bool end=alignment==L"end",center=alignment==L"center";
     const bool compact=compactLayout(node);
     const auto flexibleKind=[&](const std::wstring& kind){
      if(center)return false;if(compact)return kind==L"text"||kind==L"heading"||kind==L"column";
      return !end||(kind!=L"button"&&kind!=L"file"&&kind!=L"choice");
     };
     const bool toggles=std::any_of(visible.begin(),visible.end(),[](const Object& child){return text(child,L"type")==L"toggle";});
     // The legacy toggle row is an auto-fit grid. Other rows flex; end
     // buttons keep their measured width. Native narrow rows wrap whole items.
     std::vector<int> minimum;
     for(const auto& child:visible){const auto kind=text(child,L"type");const int label=font_.measure(unicodeText(winrt::to_string(text(child,L"label"))));if(compact){
      int natural=label+12;
      if(kind==L"image")natural=int(std::ceil(formImageExtent(child,L"width")));
      else if(kind==L"number")natural=label+48;
      else if(kind==L"column")natural=std::min(width,110);
      else if(kind==L"toggle")natural=label+18;
      else if(kind==L"input")natural=std::max(80,label+4);
      else if(kind==L"text"||kind==L"heading")natural=std::min(100,label+4);
      minimum.push_back(std::clamp(natural,1,width));
     }else minimum.push_back(toggles?std::min(width,180):std::min(width,(kind==L"button"||kind==L"file"||kind==L"choice")?std::max(40,label+12):120));}
     std::size_t first=0;
     while(first<visible.size()){
      std::size_t last=first;int used=0;while(last<visible.size()&&(last==first||used+2+minimum[last]<=width)){used+=(last==first?0:2)+minimum[last];++last;}
      int flexible=0;for(auto j=first;j<last;++j){const auto kind=text(visible[j],L"type");if((toggles&&!compact)||flexibleKind(kind))++flexible;}
      struct Span{std::size_t row,label,slot;int bottom;};std::vector<Span> spans;int px=x,bottom=y,extra=std::max(0,width-used);if(compact&&(end||center)&&!flexible)px+=center?extra/2:extra;
      for(auto j=first;j<last;++j){const auto kind=text(visible[j],L"type");const bool flex=(toggles&&!compact)||flexibleKind(kind);int w=minimum[j];if(flex&&flexible){const int share=extra/flexible;w+=share;extra-=share;--flexible;}Span span{rows_.size(),labels_.size(),slots_.size(),y};Array one;one.Append(visible[j]);span.bottom=append(one,px,y,w,depth+1,shown);bottom=std::max(bottom,span.bottom);spans.push_back(span);px+=w+2;}
      for(std::size_t j=0;j<spans.size();++j){const auto& span=spans[j];const int offset=end||alignment==L"bottom"?bottom-span.bottom:(bottom-span.bottom)/2;const auto rowEnd=j+1<spans.size()?spans[j+1].row:rows_.size(),labelEnd=j+1<spans.size()?spans[j+1].label:labels_.size(),slotEnd=j+1<spans.size()?spans[j+1].slot:slots_.size();for(auto k=span.row;k<rowEnd;++k){rows_[k].logical.y+=offset;if(!rows_[k].label.isEmpty())rows_[k].label.y+=offset;}for(auto k=span.label;k<labelEnd;++k)labels_[k].second.y+=offset;for(auto k=span.slot;k<slotEnd;++k)slots_[k].logical.y+=offset;}
      y=bottom;first=last;
     }
    }
   }continue;
  }
  if(type==L"column"||type==L"sidebar"||type==L"slot"){
   const int start=y;Array limited;if(children&&children.ValueType()==Type::Array){auto array=children.GetArray();for(std::uint32_t j=0;j<std::min(type==L"slot"?16u:100u,array.Size());++j)limited.Append(array.GetAt(j));}
   if(type==L"slot"&&compactLayout(node)){
    Object title=Object::Parse(node.Stringify());
    title.Insert(L"type",Json::CreateStringValue(L"text"));
    const auto label=text(node,L"label"),detail=text(node,L"description");
    title.Insert(L"label",Json::CreateStringValue(detail.empty()?label:label+L" · "+detail));
    Array items;items.Append(title);for(const auto& item:limited)items.Append(item);
    Object line;line.Insert(L"id",Json::CreateStringValue(id));line.Insert(L"type",Json::CreateStringValue(L"row"));
    line.Insert(L"compact",Json::CreateBooleanValue(true));line.Insert(L"children",items);
    Array one;one.Append(line);y=append(one,x,y,width,depth,shown);
    slots_.push_back({id,{x,start,width,y-start}});
   }else if(type==L"slot"){
    Object frame;frame.Insert(L"type",Json::CreateStringValue(L"slot-frame"));const auto frameIndex=rows_.size();rows_.push_back({frame,nullptr,{x,y,width,1}});
    const int innerX=x+6,innerWidth=std::max(1,width-12);y+=6;
    const auto title=text(node,L"label"),detail=text(node,L"description");
    if(!title.empty()||!detail.empty()){
     const int detailWidth=detail.empty()?0:innerWidth*35/100;const int titleWidth=std::max(0,innerWidth-detailWidth-(detail.empty()?0:2));
     if(!title.empty()){rows_.push_back({node,nullptr,{innerX,y,titleWidth,10}});labelHint(node,{innerX,y,titleWidth,10});}
     if(!detail.empty()){Object copy;copy.Insert(L"type",Json::CreateStringValue(L"slot-detail"));copy.Insert(L"label",Json::CreateStringValue(detail));const gfx::Rect box{innerX+innerWidth-detailWidth,y,detailWidth,10};rows_.push_back({copy,nullptr,box});labelHint(copy,box);}y+=12;
    }
    Object actions;actions.Insert(L"id",Json::CreateStringValue(id));actions.Insert(L"type",Json::CreateStringValue(L"row"));actions.Insert(L"children",limited);Array one;one.Append(actions);y=append(one,innerX,y,innerWidth,depth,shown);
    y+=6;rows_[frameIndex].logical.h=std::max(20,y-start);slots_.push_back({id,rows_[frameIndex].logical});y+=6;
   }else if(type==L"sidebar"){
    const bool narrow=compactLayout(node)?width>=bounds().w/uiScale-27:bounds().w/uiScale-27<=480;const int contentWidth=std::max(1,width-(narrow?0:7));
    std::vector<Object> visible;for(auto child:limited)if(child.ValueType()==Type::Object){auto object=child.GetObject();if(shown.count(text(object,L"id")))visible.push_back(object);}
    for(std::size_t j=0;j<visible.size();){Array one;one.Append(visible[j]);if(narrow&&text(visible[j],L"type")==L"choice"){
      const int column=std::max(1,(contentWidth-2)/2);const int top=y;int bottom=append(one,x,top,column,depth+1,shown);++j;
      if(j<visible.size()&&text(visible[j],L"type")==L"choice"){Array two;two.Append(visible[j++]);bottom=std::max(bottom,append(two,x+column+2,top,contentWidth-column-2,depth+1,shown));}y=bottom;
     }else{y=append(one,x,y,contentWidth,depth+1,shown);++j;}}
    Object rule;rule.Insert(L"type",Json::CreateStringValue(L"sidebar-rule"));rows_.push_back({rule,nullptr,narrow?gfx::Rect{x,y,width,1}:gfx::Rect{x+width-1,start,1,std::max(1,y-start)}});if(narrow)y+=7;
   }else y=append(limited,x,y,width,depth+1,shown);
   continue;
  }
  auto value=state().effectiveValue(id);const auto label=unicodeText(winrt::to_string(text(node,L"label")));Row row{node,nullptr,{x,y,width,20}};
  if(compactLayout(node)&&(type==L"heading"||type==L"text"||type==L"separator"))row.logical.h=type==L"separator"?4:12;
  if(type==L"message"){row.lines=messageLines(font_,label,std::max(1,width));row.logical.h=std::max(16,int(row.lines.size())*16);rows_.push_back(std::move(row));y+=rows_.back().logical.h+6;continue;}
  if(type==L"image"){
   const auto source=text(node,L"src");if(source.rfind(L"data:image/png;base64,",0)!=0)continue;
   if(!images_.count(source))images_.emplace(source,ImageEntry{});if(images_.at(source).failed)imageError_=true;
   const bool fitted=!owner_&&FormState::displayBoolean(field(state().view(),L"fitContent"));
   const auto extent=[&](const wchar_t* axis){return fitted?std::clamp(number(node,axis,48),1.,512.):formImageExtent(node,axis);};
   const double imageWidth=extent(L"width"),imageHeight=extent(L"height");
   const double scale=fitted?std::min({1.,double(width)/imageWidth,
    display()?std::max(1.,double(display()->bounds().h/uiScale-contentTop()-contentBottomInset()-64))/imageHeight:1.}):1.;
   row.logical.w=int(std::ceil(imageWidth*scale));row.logical.h=int(std::ceil(imageHeight*scale));
   if(fitted)row.logical.x+=(width-row.logical.w)/2;rows_.push_back(row);y+=row.logical.h+int(std::clamp(number(node,L"gapAfter",4),0.,double(UiSpacing::group)));continue;
  }
  if(type==L"input"&&FormState::displayBoolean(field(node,L"multiline"))){
   PixelTextArea* entry;auto saved=retainedTextAreas_.find(id);if(saved!=retainedTextAreas_.end()){entry=saved->second;retainedTextAreas_.erase(saved);}else entry=new PixelTextArea(font_,skin_);
   entry->setTransparent(false);entry->setMaxLength(std::size_t(std::clamp(number(node,L"maxLength",1000),1.,1000.)));const auto copy=unicodeText(value&&value.ValueType()!=Type::Null?winrt::to_string(diagnosticString(value)):"");if(entry->value()!=copy)entry->setValue(copy);
   entry->changed=[this,id](const auto& value){editDraft(id,Json::CreateStringValue(winrt::to_hstring(utf8Text(value))));};entry->cancel=[this]{requestClose();};row.widget=entry;if(!textHeights_.count(id))textHeights_[id]=int(std::clamp(number(node,L"height",48),32.,180.));row.logical.h=textHeights_[id];
  }else if(type==L"input"){auto entry=new TextEntry(font_,skin_,int(std::clamp(number(node,L"maxLength",64),1.,1000.)));entry->setText(value&&value.ValueType()!=Type::Null?winrt::to_string(diagnosticString(value)):"");entry->Change.connect([this,id,entry]{editDraft(id,Json::CreateStringValue(winrt::to_hstring(entry->text())));});row.widget=entry;}
  else if(type==L"number"){const auto n=FormState::displayNumber(value);auto entry=new ScriptNumberEntry(font_,skin_,n,number(node,L"min",-1e100),number(node,L"max",1e100),1);entry->changed=[this,id](double v){editDraft(id,Json::CreateNumberValue(v));};row.widget=entry;}
  else if(type==L"select"){auto dropdown=new FormDropdown(font_,skin_);std::vector<std::u32string> labels;std::vector<winrt::hstring> values;std::vector<std::wstring> keys;const auto selectedKey=value&&value.ValueType()!=Type::Null?diagnosticString(value):L"";const auto options=field(node,L"options");int selected=-1;if(options&&options.ValueType()==Type::Array)for(const auto& option:options.GetArray()){if(option.ValueType()!=Type::Object)continue;const auto object=option.GetObject();const auto key=field(object,L"value"),name=field(object,L"label"),description=field(object,L"description");if(!key||!name||key.ValueType()!=Type::String||name.ValueType()!=Type::String||(description&&description.ValueType()!=Type::String))continue;if(labels.size()>=100)break;if(selected<0&&selectedKey==std::wstring(key.GetString()))selected=int(labels.size());auto hint=std::wstring(name.GetString());if(description&&!description.GetString().empty())hint+=L" — "+std::wstring(description.GetString());dropdown->optionTooltips.push_back(winrt::to_string(hint));labels.push_back(unicodeText(winrt::to_string(name.GetString())));values.push_back(key.GetString());keys.emplace_back(key.GetString());}dropdown->configureKeys(std::move(keys),selectedKey);dropdown->popupStateChanged=[this](bool open){this->root().modalCalls_+=open?1:-1;};dropdown->markSelectedOption=true;dropdown->menuMarks=&icons_;dropdown->setOptions(labels);dropdown->configureLabels(labels);dropdown->setSelectedIndex(selected);if(labels.empty())dropdown->caption=unicodeText(winrt::to_string(value&&value.ValueType()!=Type::Null?diagnosticString(value):L""));dropdown->changed=[this,id,values,dropdown](int index){if(index>=0&&index<int(values.size())){dropdown->selectKey(index);editDraft(id,Json::CreateStringValue(values[index]));}};row.widget=dropdown;}
  else if(type==L"toggle"){const bool checked=FormState::displayBoolean(value);if(text(node,L"style")==L"switch"){auto control=new PixelSwitch(font_,skin_,label,checked,[this,id](bool v){queue(state().click(id,v));});row.widget=control;}else row.widget=new FormCheckbox(font_,skin_,label,checked,[this,id](bool v){queue(state().click(id,v));});}
  else if(type==L"button"||type==L"choice"){PixelButton* button;if(type==L"choice"&&!text(node,L"description").empty()){button=new PixelChoiceButton(font_,skin_,label,unicodeText(winrt::to_string(text(node,L"description"))),[this,id]{queue(state().click(id));});}else button=new FormButton(font_,skin_,label,[this,id]{queue(state().click(id));});auto selected=field(node,L"selected");button->active=selected&&selected.ValueType()==Type::Boolean&&selected.GetBoolean();row.widget=button;}
  else if(type==L"file"){row.widget=new FormButton(font_,skin_,label.empty()?U"选择文件":label,[this,id,node]{ModalCall modal(*this);queue(state().importFiles(id,[&]()->std::optional<std::vector<FormState::File>>{try{if(chooseFiles){auto selected=chooseFiles(node);if(this->root().hostClosePending_)return {};return selected;}const auto generation=state().generation();auto paths=choosePaths?choosePaths(node):FormFiles(GetActiveWindow()).choosePaths(node);if(!paths||this->root().hostClosePending_||state().generation()!=generation)return {};auto ticket=state().beginImport(id);if(ticket){try{auto task=startFormFileRead(std::move(*paths));this->root().fileRead_.emplace(FileRead{*ticket,std::move(task)});}catch(const std::exception& error){state().failImport(*ticket,winrt::to_hstring(error.what()).c_str());}catch(const winrt::hresult_error& error){state().failImport(*ticket,error.message().c_str());}}return {};}catch(...){if(this->root().hostClosePending_)return {};throw;}}));});}
  else if(type!=L"message"&&type!=L"text"&&type!=L"heading"&&type!=L"separator"){unsupported_.insert(type);continue;}
  if(row.widget){viewport_->addChild(row.widget);hint(row.widget,node);if(type==L"choice"&&!text(node,L"description").empty())tips_->addTooltipFor(row.widget,winrt::to_string(text(node,L"label")+L" — "+text(node,L"description")));if(type==L"input"||type==L"number"||type==L"select"){const bool inlineNumber=type==L"number"&&compactLayout(node)&&width>=font_.measure(label)+48;if(inlineNumber){row.label={x,y+5,width-46,10};row.logical.x+=width-44;row.logical.w=44;}else{row.label={x,y,width,10};row.logical.y+=12;}labelHint(node,row.label);}}else labelHint(node,row.logical);
  rows_.push_back(row);if(dynamic_cast<PixelTextArea*>(row.widget)){auto* grip=new TextAreaResizeGrip(skin_,[this,id](int delta){resizeTextArea(id,delta);});viewport_->addChild(grip);Object material;material.Insert(L"id",Json::CreateStringValue(id+L"-resize"));material.Insert(L"type",Json::CreateStringValue(L"resize-grip"));rows_.push_back({material,grip,{row.logical.x,row.logical.y2()-2,row.logical.w,4}});}y=row.logical.y+row.logical.h+int(std::clamp(number(node,L"gapAfter",compactLayout(node)?2:6),0.,double(UiSpacing::group)));
 }return y;}
 void pumpImages(){
  if(closing_||!state().active())return;
  if(imageTask_&&imageTask_->result.wait_for(std::chrono::seconds(0))==std::future_status::ready){
   const bool cancelled=imageTask_->cancelled->load();auto found=images_.find(decodingImage_);
   try{auto image=imageTask_->result.get();if(found!=images_.end()&&!cancelled){ImageUpload upload;upload.source=decodingImage_;upload.image=std::move(image);imageUpload_=std::move(upload);}}
   catch(...){if(found!=images_.end()&&!cancelled){found->second.failed=true;imageError_=true;invalidate();}}
   imageTask_.reset();decodingImage_.clear();
  }
  if(imageUpload_){auto& upload=*imageUpload_;auto found=images_.find(upload.source);if(found==images_.end())imageUpload_.reset();else try{
   if(!upload.surface)upload.surface=os::instance()->makeRgbaSurface(upload.image.width,upload.image.height);
   if(!upload.surface)throw std::runtime_error("Image surface unavailable");
   // Upload at most 256K pixels per event-loop pump. Keep partial surfaces private.
   const int count=std::min(upload.image.height-upload.row,std::max(1,262144/upload.image.width));
   uploadRgbaRegion(*upload.surface,upload.image.pixels.data()+std::size_t(upload.row)*upload.image.width,upload.image.width,count,upload.image.width,0,upload.row);upload.row+=count;++imageUploadPumps_;
   if(upload.row==upload.image.height){found->second.width=upload.image.width;found->second.height=upload.image.height;found->second.surface=std::move(upload.surface);found->second.memory=std::move(upload.image.memory);imageUpload_.reset();found->second.memory->shrink(std::size_t(found->second.width)*found->second.height*4);invalidate();}
  }catch(...){found->second.failed=true;imageError_=true;imageUpload_.reset();invalidate();}}
  if(!imageTask_&&!imageUpload_)for(auto& entry:images_)if(!entry.second.surface&&!entry.second.failed){decodingImage_=entry.first;try{imageTask_=startFormImage(entry.first);}catch(...){entry.second.failed=true;imageError_=true;invalidate();}break;}
 }

 void syncViewport(gfx::Rect area={}){if(!display())return;if(area.isEmpty())area=display()->bounds();if(area==geometryArea_)return;const auto previous=geometryArea_;geometryArea_=area;if(previous.isEmpty())return;auto box=bounds();
  // Manager::onResize has already preserved the window's center/edge anchor.
  // Only clamp its current bounds, for root forms and nested prompts alike.
  box.w=std::min(box.w,std::max(1,area.w-12*uiScale));box.h=std::min(box.h,std::max(1,area.h-24*uiScale));box.x=std::clamp(box.x,area.x,std::max(area.x,area.x2()-box.w));box.y=std::clamp(box.y,area.y,std::max(area.y,area.y2()-box.h));placing_=true;setBounds(box);placing_=false;}
 // Center once after fitting the first model, preserving later user dragging.
 void centerOpening(){if(owner_||centeredOnOpen_||!display()||!FormState::displayBoolean(field(state().view(),L"centerOnOpen")))return;const auto area=display()->bounds();auto box=bounds();box.x=area.x+std::max(0,(area.w-box.w)/2);box.y=area.y+std::max(0,(area.h-box.h)/2);placing_=true;setBounds(box);placing_=false;centeredOnOpen_=true;}
 void fitHeight(){const bool fitted=!owner_&&FormState::displayBoolean(field(state().view(),L"fitContent"));if(!autoHeight_||(!fitted&&!owner_)||!display())return;auto box=bounds();const auto area=display()->bounds();const int desired=std::min(std::max(1,area.h-(fitted?0:24)*uiScale),std::max(minimumDialogSize(box.w).h,(contentTop()+total_+contentBottomInset())*uiScale));if(box.h!=desired){if(fitted)box.y+=(box.h-desired)/2;box.h=desired;box.y=std::clamp(box.y,area.y,std::max(area.y,area.y2()-box.h));placing_=true;setBounds(box);placing_=false;}rememberGeometry();}
 void layout(){if(!viewport_||!bar_||!close_||!done_||!retry_||bounds().isEmpty())return;const auto r=bounds();layoutHeaderButton(close_);const bool customFooter=!owner_&&FormState::displayBoolean(field(state().view(),L"customFooter"));const int footer=(owner_||customFooter)?contentBottomInset():DialogLayout::footerInset+textControlHeight+DialogLayout::group;viewport_->setBounds({r.x,r.y+contentTop()*uiScale,r.w,std::max(1,r.h-(contentTop()+footer)*uiScale)});const auto area=viewport_->bounds();const int page=area.h/uiScale;scroll_=std::clamp(scroll_,0,std::max(0,total_-page));bar_->setBounds({area.x2()-9*uiScale,area.y,7*uiScale,area.h});bar_->setVisible(total_>page);bar_->configure(total_,page,scroll_);for(auto& row:rows_)if(row.widget){const auto box=uiPhysical(row.logical).offset(gfx::Point(area.x,area.y-scroll_*uiScale));const bool visible=box.y>=area.y&&box.y2()<=area.y2();if(visible&&row.widget->bounds()!=box)row.widget->setBounds(box);row.widget->setVisible(visible);}for(auto& label:labels_){const auto box=uiPhysical(label.second).offset(gfx::Point(area.x,area.y-scroll_*uiScale));const bool visible=box.y>=area.y&&box.y2()<=area.y2();if(visible&&label.first->bounds()!=box)label.first->setBounds(box);label.first->setVisible(visible);}done_->setVisible(!owner_&&!customFooter);const int y=r.y+DialogLayout::footer(r.h/uiScale)*uiScale;constexpr int width=58;done_->setBounds({r.x2()-(DialogLayout::inset+width)*uiScale,y,width*uiScale,textControlHeight*uiScale});retry_->setBounds({r.x+DialogLayout::inset*uiScale,y,width*uiScale,textControlHeight*uiScale});retry_->setVisible(!owner_&&!state().loadError().empty());invalidate();}
 std::set<std::wstring> unsupported_;
public:
 static void drawMessageLine(const PixelFont& font,ui::Graphics& graphics,const std::u32string& line,int x,int y,gfx::Color color){int used=0;std::size_t start=0;for(std::size_t i=0;i<=line.size();++i)if(i==line.size()||line[i]==U'\t'){auto run=line.substr(start,i-start);font.draw(graphics,run,x+used,y,color);used+=font.measure(run);if(i<line.size())used+=messageAdvance(font,U'\t',used);start=i+1;}}
 static std::vector<std::u32string> layoutMessageLines(const PixelFont& font,const std::u32string& text,int width){return messageLines(font,text,width);}
 static int layoutMessageWidth(const PixelFont& font,const std::u32string& text){return messageWidth(font,text);}
 static int layoutMessageAdvance(const PixelFont& font,char32_t code,int x){return messageAdvance(font,code,x);}
 static const char* controlCursor(ui::Widget* widget){auto* label=dynamic_cast<NumberLabel*>(widget);return label&&label->scrubbable()?"ew-resize":nullptr;}
 void configurePromptGeometry(std::filesystem::path path,std::wstring extensionId){if(owner_)throw std::logic_error("Configure geometry on root form");geometryPath_=std::move(path);extensionId_=std::move(extensionId);geometry_=Object{};geometryDirty_=false;try{std::ifstream in(geometryPath_,std::ios::binary|std::ios::ate);if(!in)return;auto length=in.tellg();if(length<0||length>1024*1024)return;std::string bytes(std::size_t(length),'\0');in.seekg(0);if(in.read(bytes.data(),bytes.size()))geometry_=Object::Parse(winrt::to_hstring(bytes));}catch(...){geometry_=Object{};}}
 const std::string& geometryErrorForCheck()const{return rootConst().geometryError_;}
 std::function<std::optional<std::filesystem::path>(const FormState::File&)> chooseSavePath;
 std::function<void(const std::filesystem::path&,const std::vector<std::uint8_t>&)> writeFile;
 std::function<std::optional<std::vector<FormState::File>>(const Object&)> chooseFiles;
 std::function<std::optional<std::vector<std::filesystem::path>>(const Object&)> choosePaths;
 FormWindow(const PixelFont& font,const Skin& skin,const Skin& icons,std::u32string title,std::function<void(Object)> send,std::function<void()> close,std::function<void()> restart={},FormState::Save save={}):PixelDialog(skin,""),font_(font),skin_(skin),icons_(icons),title_(std::move(title)),send_(std::move(send)),closed_(std::move(close)),restart_(std::move(restart)),save_(std::move(save)){setProperty(std::make_shared<ui::Property>(ui_motion::asyncModalKey));attachModalShade(*this);
  for(auto type:{ui::kMouseDownMessage,ui::kMouseUpMessage,ui::kDoubleClickMessage,ui::kMouseWheelMessage,ui::kKeyDownMessage,ui::kKeyUpMessage})ui::Manager::getDefault()->addMessageFilter(type,this);
  setAutoRemap(false);setWantFocus(true);viewport_=new PixelViewport;addChild(viewport_);bar_=new PixelScrollBar(skin,true);bar_->wheelStep=66;addChild(bar_);bar_->changed=[this](int n){scroll_=n;layout();};close_=new PixelButton(font,skin,U"",[this]{requestClose();});close_->iconSkin=&icons;close_->icon="close";close_->skinStyle="icon_button";addChild(close_);done_=new PixelButton(font,skin,U"完成",[this]{requestClose();});addChild(done_);retry_=new PixelButton(font,skin,U"重试",[this]{retrySession();});addChild(retry_);layout();}
 // Keep native foreground ownership while the host pumps this form asynchronously.
 void openWindow(){ui::Window::openWindowInForeground();}
 ~FormWindow(){for(auto& item:retainedTextAreas_)delete item.second;retainedTextAreas_.clear();cancelFileRead();if(imageTask_)imageTask_->cancel();for(auto& prompt:prompts_)prompt.second->closeFromHost();prompts_.clear();ui::Manager::getDefault()->removeMessageFilterFor(this);if(tips_){removeChild(tips_);delete tips_;tips_=nullptr;}if(!parent())setDisplay(nullptr,false);}
 std::uint64_t sessionGeneration()const{return state().generation();}
 void loadFailed(std::wstring error){state().loadFailed(std::move(error));dirty_=true;}
 void receive(const Value& view,std::uint64_t generation){ModalCall modal(*this);if(!this->root().hostClosePending_&&state().receive(view,generation,{},true))dirty_=true;}
 void pump(){if(auto* grip=dynamic_cast<TextAreaResizeGrip*>(ui::Manager::getDefault()->getCapture());grip&&root().containsFormTarget(grip))return;if(auto* capture=dynamic_cast<NumberLabel*>(ui::Manager::getDefault()->getCapture());capture&&root().containsFormTarget(capture))return;if(this->root().modalCalls_||(!owner_&&pumping_)||closing_)return;if(!owner_&&hostClosePending_){hostClosePending_=false;closeFromHost();return;}if(!owner_)syncViewport();if(owner_){syncViewport();if(dirty_){dirty_=false;build();}pumpImages();for(auto& prompt:prompts_)prompt.second->pump();return;}struct PumpGuard{bool& value;PumpGuard(bool& flag):value(flag){value=true;}~PumpGuard(){value=false;}}guard(pumping_);if(restartPending_){restartPending_=false;try{ModalCall modal(*this);if(restart_)restart_();}catch(const std::exception& error){state().loadFailed(winrt::to_hstring(error.what()).c_str());}catch(...){state().loadFailed(L"Extension form restart failed.");}if(hostClosePending_)return;}pumpFileRead();pumpFileExport();const auto priorError=state().loadError();if(dirty_){dirty_=false;build();}state().tick(std::chrono::steady_clock::now());if(priorError!=state().loadError())layout();pumpImages();auto messages=std::move(actions_);actions_.clear();for(auto& message:messages)if(state().active()&&send_)send_(message);for(auto& prompt:prompts_)prompt.second->pump();flushGeometry();}
 void closeFromHost(){if(closing_)return;if(auto* capture=dynamic_cast<NumberLabel*>(ui::Manager::getDefault()->getCapture());capture&&containsFormTarget(capture))capture->cancelDrag();rememberGeometry();flushGeometry(true);if(this->root().modalCalls_||(!owner_&&pumping_)){this->root().hostClosePending_=true;return;}cancelFileRead();fileDecoding_.reset();fileWrite_.reset();if(imageTask_)imageTask_->cancel();imageTask_.reset();decodingImage_.clear();imageUpload_.reset();images_.clear();for(auto& prompt:prompts_)prompt.second->closeFromHost();prompts_.clear();closing_=true;restartPending_=false;actions_.clear();if(!owner_)state().close();closeWindow(nullptr);if(userClosePending_){userClosePending_=false;auto closed=closed_;if(closed)closed();}}
 void onBeforeClose(ui::CloseEvent& event)override{if(!closing_){event.cancel();requestClose();}}
 gfx::Size minimumDialogSize(int)const override{const bool compact=owner_&&field(prompt_,L"compact")&&field(prompt_,L"compact").ValueType()==Type::Boolean&&field(prompt_,L"compact").GetBoolean();const bool fitted=!owner_&&FormState::displayBoolean(field(state().view(),L"fitContent"));gfx::Size result{(fitted?100:owner_?280:360)*uiScale,(fitted?60:owner_?(compact?120:240):180)*uiScale};if(fitted&&FormState::displayBoolean(field(state().view(),L"minimumContentSize"))){result.w=std::max(result.w,(int(std::clamp(number(state().view(),L"contentWidth",100),100.,1000.))+2*contentSideInset())*uiScale);const bool custom=FormState::displayBoolean(field(state().view(),L"customFooter"));const int footer=custom?contentBottomInset():DialogLayout::footerInset+textControlHeight+DialogLayout::group;result.h=std::max(result.h,(contentTop()+total_+footer)*uiScale);}if(!geometryArea_.isEmpty()){result.w=std::min(result.w,std::max(1,geometryArea_.w-12*uiScale));result.h=std::min(result.h,std::max(1,geometryArea_.h-24*uiScale));}return result;}
 const char* geometryCursor(gfx::Point point)const override{for(const auto& row:rows_)if(auto* grip=dynamic_cast<TextAreaResizeGrip*>(row.widget);grip&&(grip->hasCapture()||grip->bounds().contains(point)))return "ns-resize";return PixelDialog::geometryCursor(point);}
 void onResize(ui::ResizeEvent& event)override{const auto previous=bounds();setBoundsQuietly(event.bounds());if(!resizingText_&&!placing_&&(owner_||isVisible())&&!previous.isEmpty()){if(previous.h!=event.bounds().h)autoHeight_=false;if(previous.w!=event.bounds().w)autoWidth_=false;}rememberGeometry();if(!resizingText_&&previous.w!=event.bounds().w)dirty_=true;layout();}
 void paintDialogContents(ui::PaintEvent& event)override{auto& g=*event.graphics();UiPaintScale scale(g);const auto r=uiLogical(clientBounds());drawDialogTitle(font_,g,r,title_);const int top=contentTop();g.saveClip();const bool fitted=!owner_&&FormState::displayBoolean(field(state().view(),L"fitContent"));const int inset=fitted?contentSideInset():0;g.clipRect({r.x+inset,r.y+top,std::max(0,r.w-(fitted?2*inset:12)),viewport_->bounds().h/uiScale});
  const auto damage=g.getClipBounds();
  for(const auto& row:rows_){
   const auto origin=gfx::Point(r.x,r.y+top-scroll_);
   const auto rowBounds=gfx::Rect(row.logical).offset(origin);
   if(!uiPhysical(rowBounds).intersects(damage)&&(row.label.isEmpty()||!uiPhysical(gfx::Rect(row.label).offset(origin)).intersects(damage)))continue;
   const auto type=text(row.node,L"type");const auto& label=row.copy;const int x=rowBounds.x,y=rowBounds.y;if(type==L"message"){g.saveClip();g.clipRect({x,y,row.logical.w,row.logical.h});for(std::size_t i=0;i<row.lines.size();++i)drawMessageLine(font_,g,row.lines[i],x,y+int(i)*16+3,skin_["text"]);g.restoreClip();}else if(type==L"slot-frame"){g.fillRect(skin_["panel"],{x,y,row.logical.w,row.logical.h});g.drawRect(skin_["border"],{x,y,row.logical.w,row.logical.h});}else if(type==L"sidebar-rule")g.fillRect(skin_["border"],{x,y,row.logical.w,row.logical.h});else if(type==L"image"){const auto found=images_.find(text(row.node,L"src"));if(found!=images_.end()&&found->second.surface){const auto& image=found->second;const double scale=std::min(double(row.logical.w)/image.width,double(row.logical.h)/image.height);const int w=std::max(1,int(image.width*scale)),h=std::max(1,int(image.height*scale));ui::Paint paint;paint.blendMode(os::BlendMode::SrcOver);g.drawSurface(image.surface.get(),{0,0,image.width,image.height},{x+(row.logical.w-w)/2,y+(row.logical.h-h)/2,w,h},os::Sampling(os::Sampling::Filter::Nearest),&paint);}else font_.draw(g,label,x,y+5,skin_["text"]);}else if(type==L"separator")g.fillRect(skin_["border"],{x,y+row.logical.h/2,row.logical.w,1});else if(!row.widget){g.saveClip();g.clipRect({x,y,row.logical.w,row.logical.h});font_.draw(g,label,text(row.node,L"align")==L"center"?x+std::max(0,(row.logical.w-font_.measure(label))/2):type==L"slot-detail"?x+std::max(0,row.logical.w-font_.measure(label)):x,y+(row.logical.h-10)/2,skin_[FormState::displayBoolean(field(row.node,L"muted"))?"muted":"text"]);g.restoreClip();}else if(!row.label.isEmpty()){const int lx=r.x+row.label.x,ly=r.y+top+row.label.y-scroll_;g.saveClip();g.clipRect({lx,ly,row.label.w,row.label.h});font_.draw(g,label,lx,ly,skin_["text"]);g.restoreClip();}}g.restoreClip();if(owner_||FormState::displayBoolean(field(state().view(),L"customFooter")))return;std::u32string status;if(!state().loadError().empty())status=unicodeText(winrt::to_string(state().loadError()));else if(state().busy()||!state().loaded())status=U"处理中…";else status=unicodeText(winrt::to_string(text(state().view(),L"status")));if(imageError_)status=U"扩展表单图片无法显示。";if(!unsupported_.empty())status=U"表单包含尚未迁移的控件";const int statusX=r.x+(retry_->isVisible()?DialogLayout::inset+58+DialogLayout::gap:DialogLayout::inset);const int statusWidth=std::max(0,r.x2()-DialogLayout::inset-58-DialogLayout::gap-statusX);font_.draw(g,fitControlCopy(font_,status,statusWidth),statusX,r.y+DialogLayout::footer(r.h)+(textControlHeight-PixelFont::cell)/2,skin_["text"]);}
 bool onProcessMessage(ui::Message* message)override{if(message->fromFilter()){if(!isVisible()||!state().active())return false;if(!owner_){if(auto* prompt=activePrompt()){auto* target=message->recipient();if(!inside(target,prompt)){
  const auto dismiss=field(prompt->prompt_,L"dismissOutside");
  const auto* targetWindow=target?target->window():nullptr;
  const bool overBackground=!targetWindow||targetWindow->isDesktop()||containsFormTarget(target);
  const bool press=message->type()==ui::kMouseDownMessage||message->type()==ui::kDoubleClickMessage;
  const bool outside=press&&message->display()&&overBackground&&
      !prompt->bounds().contains(static_cast<ui::MouseMessage*>(message)->positionForDisplay(prompt->display()));
  if(outside&&dismiss&&dismiss.ValueType()==Type::Boolean&&dismiss.GetBoolean()){
   prompt->requestClose();return true;
  }
  if(containsFormTarget(target)){prompt->focusBody();return true;}
 }}}if(message->type()!=ui::kMouseDownMessage)return false;auto* mouse=static_cast<ui::MouseMessage*>(message);if(!prompts_.empty())return false;if(!mouse->right())return false;auto* target=message->recipient();while(target&&target!=this)target=target->parent();if(target!=this)return false;const auto point=mouse->positionForDisplay(display());const auto area=viewport_->bounds();if(!area.contains(point))return false;for(const auto& slot:slots_){const auto box=uiPhysical(slot.logical).offset(gfx::Point(area.x,area.y-scroll_*uiScale));if(box.contains(point)){auto action=state().context(slot.id);if(action){queue(action);return true;}}}return false;}if(message->type()==ui::kMouseWheelMessage){bar_->scrollWheelBy(static_cast<ui::MouseMessage*>(message)->wheelDelta().y);return true;}if(message->type()==ui::kKeyDownMessage&&static_cast<ui::KeyMessage*>(message)->scancode()==ui::kKeyEsc){requestClose();return true;}return PixelDialog::onProcessMessage(message);}
 std::string tooltipForCheck(const std::wstring& id){auto* control=controlForCheck(id);return tips_&&control?tips_->getTooltipFor(control):std::string{};}
 void viewportForCheck(gfx::Rect area){syncViewport(area);}
 ui::Widget* labelForCheck(const std::wstring& id){const auto box=labelBoundsForCheck(id);for(auto& label:labels_)if(label.first->bounds()==box)return label.first;return nullptr;}
 gfx::Rect labelBoundsForCheck(const std::wstring& id)const{for(const auto& row:rows_)if(text(row.node,L"id")==id)return uiPhysical(row.label).offset(gfx::Point(viewport_->bounds().x,viewport_->bounds().y-scroll_*uiScale));return {};}
 std::u32string visibleCopyForCheck(const std::wstring& id)const{for(const auto& row:rows_)if(text(row.node,L"id")==id){if(auto* button=dynamic_cast<FormButton*>(row.widget))return button->visibleCopy();if(auto* toggle=dynamic_cast<FormCheckbox*>(row.widget))return toggle->visibleCopy();if(auto* select=dynamic_cast<FormDropdown*>(row.widget))return select->visibleCopy();return row.copy;}return {};}
 int messageWidthForCheck(const std::u32string& line)const{return messageWidth(font_,line);}
 std::vector<std::u32string> messageLinesForCheck(const std::wstring& id)const{for(const auto& row:rows_)if(text(row.node,L"id")==id)return row.lines;return {};}
 bool renderedForCheck(const std::wstring& id)const{for(const auto& row:rows_)if(text(row.node,L"id")==id)return true;return false;}
 std::uint64_t imageUploadPumpsForCheck()const{return imageUploadPumps_;}
 void openSelectForCheck(const std::wstring& id){if(auto* select=dynamic_cast<FormDropdown*>(controlForCheck(id)))select->onClick();}
 bool selectMarkedForCheck(const std::wstring& id,int index){auto* select=dynamic_cast<FormDropdown*>(controlForCheck(id));return select&&select->keyMarked(index);}
 bool encodingImportForCheck()const{return fileEncoding_.has_value();}
 PixelButton* retryForCheck()const{return retry_;}
 bool imagePendingForCheck()const{return imageTask_.has_value()||imageUpload_.has_value();}
 std::size_t imageCountForCheck()const{std::size_t count=0;for(const auto& image:images_)if(image.second.surface)++count;return count;}
 FormWindow* promptForCheck(const std::wstring& id){auto it=prompts_.find(id);return it==prompts_.end()?nullptr:it->second.get();}
 FormState& stateForCheck(){return state();}ui::Widget* controlForCheck(const std::wstring& id){for(auto& row:rows_)if(text(row.node,L"id")==id)return row.widget;return nullptr;}
};
}
