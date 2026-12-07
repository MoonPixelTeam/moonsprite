#include "extension_settings_dialog.h"
#include "modal_shade.h"
#include "native_preferences_language.h"
#include "lua_script_service.h"
#include "ui_frame_capture.h"
#include "ui/close_event.h"
#include "ui/display.h"
#include "ui/manager.h"
#include "ui/message.h"
#include "ui/resize_event.h"
#include "ui/tooltips.h"
#include "extension_localization.h"
#include "extension_package.h"
#include "lua_script_numeric_widgets.h"
#include "modal_geometry_preferences.h"
#include <cfloat>
#include <algorithm>
#include <chrono>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <thread>
namespace moon::editor { namespace {
using namespace winrt::Windows::Data::Json;
constexpr const char* settingsLocales[]{"zh-CN","en-US","ja-JP","ko-KR","fr-FR","de-DE","es-ES","pt-BR","ru-RU"};
class SettingsText final:public PixelEntry {
 unsigned limit_;
public:
 SettingsText(const PixelFont& f,const Skin& s,unsigned limit,std::string placeholder):PixelEntry(f,s),limit_(limit){setMaxTextLength(int(limit));setPlaceholder(placeholder);}
 void onChange()override{auto value=unicodeText(text());std::size_t count=0,units=0;while(count<value.size()&&units+(value[count]>0xffff?2:1)<=limit_){units+=value[count]>0xffff?2:1;++count;}if(count<value.size()){value.resize(count);setText(utf8Text(value));setCaretPos(std::min(caretPos(),lastCaretPos()));}PixelEntry::onChange();}
};
class SettingsDialog final:public PixelDialog {
 const PixelFont& font_;const Skin& skin_;extension::RuntimeCandidate candidate_;extension::SettingsValues values_;
 struct Row{ui::Widget* control;std::vector<std::u32string> label,hint;int top=0,height=0,controlHeight=textControlHeight,controlX=0,controlWidth=0,hintX=0,hintY=0;bool shown=false,inlineField=false;};
 std::vector<Row> rows_;std::vector<std::u32string> errorLines_;std::u32string error_;bool syncing_=false,legacyLayout_=false;
 PixelButton *close_,*done_,*reset_;PixelScrollBar* bar_;ui::TooltipManager* tips_;int scroll_=0,total_=0,width_=-1;
 class Viewport final:public ui::Widget{public:Viewport():ui::Widget(ui::kGenericWidget){setTransparent(true);}void onResize(ui::ResizeEvent& e)override{setBoundsQuietly(e.bounds());}};
 Viewport* viewport_;
 std::unique_ptr<ModalGeometryPreferences> geometry_;gfx::Rect geometryArea_;bool placing_=false;ui::Timer geometryTimer_{30,this};std::string geometryError_;
 void rememberGeometry(){if(geometry_&&display()&&!bounds().isEmpty())geometry_->remember(bounds(),geometryArea_);}
 void fitHeight(){if(!geometry_||geometry_->explicitHeight()||placing_||!display())return;const int height=std::min({preferredDialogSize().h,340*uiScale,std::max(1,geometryArea_.h-24*uiScale)});auto box=bounds();if(box.h!=height){placing_=true;box.h=height;box.y=std::clamp(box.y,geometryArea_.y,std::max(geometryArea_.y,geometryArea_.y2()-height));setBounds(box);placing_=false;}}
 void pumpGeometry(){if(!geometry_)return;if(!display()){geometry_->pump();return;}const auto area=display()->bounds();if(area!=geometryArea_){auto b=bounds();auto remapped=panels::resizeFloatingPosition({b.x,b.y,b.w,b.h},{geometryArea_.x,geometryArea_.y,geometryArea_.w,geometryArea_.h},{area.x,area.y,area.w,area.h});geometryArea_=area;placing_=true;setBounds({remapped.x,remapped.y,std::min(remapped.w,std::max(1,area.w-24*uiScale)),std::min(remapped.h,std::max(1,area.h-24*uiScale))});placing_=false;fitHeight();}
  if(!manager()->getCapture()){auto b=bounds();b.w=std::min(b.w,std::min(720*uiScale,std::max(1,area.w-24*uiScale)));b.h=std::min(b.h,std::min(720*uiScale,std::max(1,area.h-24*uiScale)));b.x=std::clamp(b.x,area.x,std::max(area.x,area.x2()-b.w));b.y=std::clamp(b.y,area.y,std::max(area.y,area.y2()-b.h));if(b!=bounds()){placing_=true;setBounds(b);placing_=false;}rememberGeometry();}geometry_->pump();if(geometryError_!=geometry_->error()){geometryError_=geometry_->error();width_=-1;layout();fitHeight();}
 }
 gfx::Rect body()const{auto r=bounds();return {r.x+6*uiScale,r.y+DialogLayout::bodyTop*uiScale,std::max(1,r.w-22*uiScale),std::max(1,r.h-(DialogLayout::bodyTop+textControlHeight+12)*uiScale)};}
 std::vector<std::u32string> wrap(const std::u32string& value,int width)const{std::vector<std::u32string> result;std::u32string line;int advance=0;for(auto c:value){int step=font_.measure(std::u32string(1,c));if(c==U'\n'||(!line.empty()&&advance+step>width)){result.push_back(std::move(line));line.clear();advance=0;if(c==U'\n')continue;}line+=c;advance+=step;}if(!line.empty())result.push_back(std::move(line));return result;}
 void sync(){syncing_=true;auto state=values_.values();for(std::size_t i=0;i<rows_.size();++i){auto& c=candidate_.settings.controls[i];if(c.kind=="button")continue;auto value=state.GetNamedValue(winrt::to_hstring(c.id));auto* widget=rows_[i].control;
  if(c.kind=="checkbox")static_cast<PixelSwitch*>(widget)->setChecked(value.GetBoolean());
  else if(c.kind=="number"){auto entry=static_cast<ScriptNumberEntry*>(widget);if(entry->value()!=value.GetNumber())entry->sync(value.GetNumber());}
  else if(c.kind=="text"){auto entry=static_cast<SettingsText*>(widget);auto next=winrt::to_string(value.GetString());if(entry->text()!=next)entry->setText(next);}
  else {int index=0;for(;index<int(c.options.size());++index)if(winrt::to_hstring(c.options[index].value)==value.GetString())break;static_cast<PixelDropdown*>(widget)->setSelectedIndex(index);}
 }syncing_=false;width_=-1;layout();fitHeight();invalidate();}
 template<class Action>void perform(Action action){if(syncing_)return;try{action();error_.clear();}catch(const winrt::hresult_error& e){error_=unicodeText(winrt::to_string(e.message()));}catch(const std::exception& e){try{error_=unicodeText(e.what());}catch(...){error_=U"扩展设置保存失败。";}}sync();}
 void update(std::size_t i,IJsonValue value){perform([&]{values_.update(candidate_.settings.controls[i].id,value);});}
 void run(std::size_t i){bool close=false;perform([&]{close=values_.run(candidate_.settings.controls[i].id);});if(close)closeWindow(nullptr);}
 void measure(){
  const int width=body().w/uiScale;
  if(width_==width)return;
  width_=width;total_=0;
  for(std::size_t i=0;i<rows_.size();++i){
   auto& row=rows_[i];
   const auto& c=candidate_.settings.controls[i];
   row.shown=values_.visible(c.id);
   if(!row.shown)continue;
   row.top=total_;
   row.label.clear();row.hint.clear();
   row.controlX=row.hintX=0;
   row.controlWidth=width;
   const bool field=c.kind!="checkbox"&&c.kind!="button";
   // Legacy FormField uses a shared label column with a 110px minimum.
   const int labelWidth=std::max(110,width*7/17);
   row.inlineField=legacyLayout_&&field&&width-labelWidth-DialogLayout::gap>=72;
   if(row.inlineField){
    row.controlX=labelWidth+DialogLayout::gap;
    row.controlWidth=width-row.controlX;
   }
   if(field)row.label=wrap(unicodeText(c.label),row.inlineField?labelWidth:width);
   if(c.kind=="button"&&!c.fullWidth.value_or(false))
    row.controlWidth=std::min(width,std::max(60,font_.measure(unicodeText(c.label))+12));
   row.controlHeight=textControlHeight;
   if(c.kind=="checkbox"||c.kind=="button"){
    const int chrome=c.kind=="checkbox"?42:10;
    const int lines=int(preferenceLines(font_,unicodeText(c.label),std::max(1,row.controlWidth-chrome)).size());
    row.controlHeight=std::max(textControlHeight,lines*11+8);
   }
   const int labelHeight=int(row.label.size())*12;
   if(row.inlineField)row.controlHeight=std::max(row.controlHeight,labelHeight);
   row.height=row.controlHeight+(!row.inlineField&&labelHeight?labelHeight+DialogLayout::gap:0);
   row.hintY=row.height+DialogLayout::gap;
   if(!c.description.empty()&&c.kind!="checkbox"){
    if(legacyLayout_&&c.kind=="button"){
     int commandWidth=row.controlWidth;
     if(c.fullWidth.value_or(false))
      commandWidth=std::max(60,width-std::min(width/2,font_.measure(unicodeText(c.description)))-DialogLayout::gap);
     if(width-commandWidth-DialogLayout::gap>=55){
      row.controlWidth=commandWidth;
      row.hintX=commandWidth+DialogLayout::gap;
     }
    }
    row.hint=wrap(unicodeText(c.description),width-row.hintX);
    const int hintHeight=int(row.hint.size())*12;
    if(row.hintX){
     row.height=std::max(row.height,hintHeight);
     row.hintY=(row.height-hintHeight)/2;
    }else row.height=row.hintY+hintHeight;
   }
   total_+=row.height+(legacyLayout_?DialogLayout::gap:DialogLayout::group);
  }
  errorLines_=wrap(error_.empty()?unicodeText(geometryError_):error_,width);
  total_+=int(errorLines_.size())*12;
 }
 void layout(){
  measure();
  const auto b=body();viewport_->setBounds(b);
  const int view=b.h/uiScale;
  scroll_=std::clamp(scroll_,0,std::max(0,total_-view));
  bar_->configure(total_*uiScale,b.h,scroll_*uiScale);
  bar_->setVisible(total_>view);
  bar_->setBounds({b.x2()+2*uiScale,b.y,7*uiScale,b.h});
  for(auto& row:rows_){
   if(!row.shown){row.control->setVisible(false);continue;}
   int y=row.top-scroll_;
   if(row.hintX)y+=(row.height-row.controlHeight)/2;
   if(!row.inlineField&&!row.label.empty())y+=int(row.label.size())*12+DialogLayout::gap;
   row.control->setBounds({b.x+row.controlX*uiScale,b.y+y*uiScale,row.controlWidth*uiScale,row.controlHeight*uiScale});
   row.control->setVisible(b.intersects(row.control->bounds()));
  }
  invalidate();
 }
public:
 SettingsDialog(const PixelFont& font,const Skin& skin,const Skin& icons,extension::RuntimeCandidate candidate,extension::Storage& storage,extension::RuntimeRegistry& registry,int locale=0):PixelDialog(skin,"",ClickBehavior::DoNothingOnClick,EnterBehavior::DoNothingOnEnter),font_(font),skin_(skin),candidate_(extension::localizedCandidate(candidate,settingsLocales[std::clamp(locale,0,8)])),values_(storage,registry,candidate.extension.id,candidate.settings,candidate.commands){
  const auto schema=candidate_.manifest.GetNamedObject(L"settingsUi",JsonObject{nullptr});
  if(schema&&schema.HasKey(L"compact")){
   const auto mode=schema.GetNamedValue(L"compact");
   legacyLayout_=mode.ValueType()==JsonValueType::Boolean&&mode.GetBoolean();
  }
  configurePreferencesLanguage(*this,script::executableDirectory()/"assets",locale);setAutoRemap(false);setWantFocus(true);viewport_=new Viewport;addChild(viewport_);tips_=new ui::TooltipManager;addChild(tips_);bar_=new PixelScrollBar(skin,true);addChild(bar_);bar_->changed=[this](int y){scroll_=y/uiScale;layout();};
  close_=new PixelButton(font,skin,U"",[this]{closeWindow(nullptr);});close_->icon="close";close_->iconSkin=&icons;close_->skinStyle="icon_button";done_=new PixelButton(font,skin,preferenceMessage(*this,U"common.done"),[this]{closeWindow(nullptr);});reset_=new PixelButton(font,skin,preferenceMessage(*this,U"common.reset"),[this]{perform([this]{values_.reset();});});for(auto b:{close_,done_,reset_})addChild(b);
  for(std::size_t i=0;i<candidate_.settings.controls.size();++i){const auto& c=candidate_.settings.controls[i];ui::Widget* widget=nullptr;
   if(c.kind=="checkbox"){
    auto changed=[this,i](bool value){update(i,JsonValue::CreateBooleanValue(value));};
    widget=new PreferenceTextControl<PixelSwitch>(font,skin,unicodeText(c.label),false,changed);
   }
   else if(c.kind=="number"){auto entry=new ScriptNumberEntry(font,skin,0,c.min.value_or(-DBL_MAX),c.max.value_or(DBL_MAX),c.step.value_or(1));entry->suffix=unicodeText(c.suffix.value_or(""));entry->changed=[this,i](double value){update(i,JsonValue::CreateNumberValue(value));};widget=entry;}
   else if(c.kind=="text"){auto entry=new SettingsText(font,skin,c.maxLength.value_or(1024),c.placeholder.value_or(""));entry->Change.connect([this,i,entry]{update(i,JsonValue::CreateStringValue(winrt::to_hstring(entry->text())));});widget=entry;}
   else if(c.kind=="select"){auto select=new PixelDropdown(font,skin);std::vector<std::u32string> options;for(auto& o:c.options){options.push_back(unicodeText(o.label));select->optionTooltips.push_back(o.description.empty()?o.label:o.label+" — "+o.description);}select->setOptions(std::move(options));select->markSelectedOption=true;select->changed=[this,i](int n){const auto& choices=candidate_.settings.controls[i].options;if(n>=0&&n<int(choices.size()))update(i,JsonValue::CreateStringValue(winrt::to_hstring(choices[n].value)));};widget=select;}
   else {auto button=new PreferenceTextControl<PixelButton>(font,skin,unicodeText(c.label),[this,i]{run(i);});widget=button;}
   viewport_->addChild(widget);widget->setId(c.id.c_str());std::string tooltip=c.description;if(c.placeholder&&!c.placeholder->empty()){if(!tooltip.empty())tooltip+="\n";tooltip+=*c.placeholder;}if(!tooltip.empty())tips_->addTooltipFor(widget,tooltip);if(auto button=dynamic_cast<PixelButton*>(widget))button->paletteViewport=[this]{return body();};if(auto entry=dynamic_cast<PixelEntry*>(widget))entry->paletteViewport=[this]{return body();};rows_.push_back({widget});
  }sync();
 }
 ~SettingsDialog(){geometryTimer_.stop();if(!parent())setDisplay(nullptr,false);}
 void onBeforeClose(ui::CloseEvent& event)override{finishGeometry();PixelDialog::onBeforeClose(event);}
 void configureGeometry(std::filesystem::path path){geometry_=std::make_unique<ModalGeometryPreferences>(std::move(path),"extension-settings:"+candidate_.extension.id);geometryArea_=display()->bounds();placing_=true;setBounds(geometry_->restore(bounds(),geometryArea_,minimumDialogSize(0),{720*uiScale,720*uiScale}));placing_=false;fitHeight();rememberGeometry();geometryTimer_.Tick.connect([this]{pumpGeometry();});geometryTimer_.start();}
 void finishGeometry(){geometryTimer_.stop();rememberGeometry();if(geometry_)geometry_->flush();}
 bool geometryWriting()const{return geometry_&&geometry_->writing();}
 void tickGeometry(){pumpGeometry();}
 bool automaticHeight()const{return geometry_&&!geometry_->explicitHeight();}
 gfx::Size minimumDialogSize(int)const override{return {240*uiScale,(DialogLayout::bodyTop+textControlHeight*2+12)*uiScale};}
 gfx::Size preferredDialogSize(){measure();return {(legacyLayout_?294:360)*uiScale,std::max(minimumDialogSize(0).h,(DialogLayout::bodyTop+textControlHeight+12+total_)*uiScale)};}
 void onResize(ui::ResizeEvent& e)override{if(geometry_&&!placing_&&e.bounds().size()!=bounds().size())geometry_->resized();setBoundsQuietly(e.bounds());const auto r=bounds();layoutHeaderButton(close_);const int y=r.y+DialogLayout::footer(r.h/uiScale)*uiScale;
  const int doneWidth=std::max(58,font_.measure(done_->caption)+12)*uiScale,resetWidth=std::max(58,font_.measure(reset_->caption)+12)*uiScale;
  const int right=r.x2()-DialogLayout::inset*uiScale;
  done_->setBounds({right-doneWidth,y,doneWidth,textControlHeight*uiScale});
  const int resetX=r.x+DialogLayout::inset*uiScale;
  reset_->setBounds({resetX,y,resetWidth,textControlHeight*uiScale});layout();}
 void paintDialogContents(ui::PaintEvent& e)override{
  auto& g=*e.graphics();UiPaintScale scale(g);
  const auto r=uiLogical(clientBounds());drawDialogTitle(font_,g,r,unicodeText(candidate_.metadata.name));
  const auto b=body();
  const gfx::Rect clip{r.x+DialogLayout::inset,r.y+DialogLayout::bodyTop,b.w/uiScale,b.h/uiScale};
  g.saveClip();g.clipRect(clip);
  auto drawLines=[&](const auto& lines,int x,int y,gfx::Color color){
   for(const auto& line:lines){
    if(y+12>clip.y&&y<clip.y2())font_.draw(g,line,x,y,color);
    y+=12;
   }
  };
  for(const auto& row:rows_)if(row.shown){
   const int y=clip.y+row.top-scroll_;
   drawLines(row.label,clip.x,y+(row.inlineField?(row.controlHeight-int(row.label.size())*12)/2:0),skin_["text"]);
   drawLines(row.hint,clip.x+row.hintX,y+row.hintY,skin_["muted"]);
  }
  drawLines(errorLines_,clip.x,clip.y+total_-int(errorLines_.size())*12-scroll_,skin_["text"]);
  g.restoreClip();
 }
 bool onProcessMessage(ui::Message* message)override{if(message->type()==ui::kMouseWheelMessage){scroll_-=static_cast<ui::MouseMessage*>(message)->wheelDelta().y*36;layout();return true;}if(message->type()==ui::kKeyDownMessage&&static_cast<ui::KeyMessage*>(message)->scancode()==ui::kKeyEsc){closeWindow(nullptr);return true;}return PixelDialog::onProcessMessage(message);}
 ui::Widget* control(const char* id){for(auto& row:rows_)if(row.control->id()==id)return row.control;return nullptr;}
 bool shown(const char* id)const{for(auto& row:rows_)if(row.control->id()==id)return row.shown;return false;}
 std::string tooltip(const char* id){return tips_->getTooltipFor(control(id));}
 void checkLegacyPetLayout(){
  auto* toggle=dynamic_cast<PixelSwitch*>(control("remindersEnabled"));
  const auto number=control("unsavedMinutes")->bounds(),text=control("clockText")->bounds();
  const auto restore=control("restore-defaults")->bounds(),manage=control("manager")->bounds();
  const auto b=body();
  if(!toggle||toggle->bounds().x!=b.x||toggle->bounds().w!=b.w||
     toggle->switchToggleBounds().center().x<=b.center().x||
     number.x!=text.x||number.x<=b.x||restore.y>=manage.y||manage.w!=b.w||
     reset_->bounds().x>=done_->bounds().x||reset_->bounds().y!=done_->bounds().y)
   throw std::runtime_error("Packaged pet settings legacy layout differs");
 }
 void checkLanguage(int locale){auto expected=[&](const char* source){return std::string(settingsLocales[locale])+" "+source+(std::string(source)=="Master"?" "+std::string(90,'M'):std::string{});};if(candidate_.metadata.name!=expected("Settings"))throw std::runtime_error("Settings translated title missing");if(static_cast<PixelSwitch*>(control("master"))->caption!=unicodeText(expected("Master"))||static_cast<ScriptNumberEntry*>(control("minutes"))->suffix!=unicodeText(expected("min"))||tooltip("text")!=expected("Name hint"))throw std::runtime_error("Settings label/suffix/placeholder locale missing");const auto options=static_cast<PixelDropdown*>(control("mode"));if(options->optionTooltips!=std::vector<std::string>{expected("First"),expected("Second")+" — "+expected("Second mode details")})throw std::runtime_error("Settings option translation missing");if(done_->caption!=preferenceMessage(*this,U"common.done")||reset_->caption!=preferenceMessage(*this,U"common.reset")||done_->bounds().intersects(reset_->bounds()))throw std::runtime_error("Settings localized footer overlaps");for(std::size_t i=1;i<rows_.size();++i)if(rows_[i].shown&&rows_[i-1].shown&&rows_[i].top<rows_[i-1].top+rows_[i-1].height)throw std::runtime_error("Settings translated rows overlap");}
 bool hasError()const{return !error_.empty();}void reset(){reset_->Click();}bool scrolls()const{return bar_->isVisible();}
};
void place(SettingsDialog& dialog,ui::Display* display,gfx::Rect area){dialog.setDisplay(display,false);const int w=std::min(dialog.preferredDialogSize().w,area.w);auto c=area.center();dialog.setBounds({c.x-w/2,c.y,w,std::min(340*uiScale,area.h)});const int h=std::min({dialog.preferredDialogSize().h,340*uiScale,area.h});dialog.setBounds({c.x-w/2,c.y-h/2,w,h});}
}
void showExtensionSettings(const PixelFont& font,const Skin& skin,const Skin& icons,ui::Display* display,gfx::Rect area,const extension::RuntimeCandidate& candidate,extension::Storage& storage,extension::RuntimeRegistry& registry,const std::function<void(ui::Window*)>& onOpen,int locale){if(!candidate.settings.storageKey)throw std::runtime_error("HTML 扩展设置页尚未迁移为原生界面。");SettingsDialog dialog(font,skin,icons,candidate,storage,registry,locale);attachModalShade(dialog);dialog.setId(("extension-settings:"+candidate.extension.id).c_str());place(dialog,display,area);dialog.configureGeometry(storage.path().parent_path()/"extension-settings-geometry.json");if(onOpen)onOpen(&dialog);dialog.openWindowInForeground();dialog.finishGeometry();}
void checkExtensionSettings(const PixelFont& font,const Skin& skin,const Skin& icons,ui::Display* display,gfx::Rect area,const std::filesystem::path& directory)try{
 std::filesystem::create_directories(directory);std::ofstream(directory/"test-owned.marker")<<"extension settings UI fixture";
 auto manifest=JsonObject::Parse(LR"({"schemaVersion":2,"id":"settings-ui","name":"Settings","version":"1","apiVersion":"1.0.0","runtime":{"entry":"runtime.html","permissions":["runtime","commands"]},"commands":[{"id":"manage","name":"Manage","runtimeEvent":"manage"}],"settingsUi":{"storageKey":"preferences","controls":[{"id":"master","type":"checkbox","label":"Master","defaultValue":true},{"id":"first","type":"checkbox","label":"First","defaultValue":true,"visibleWhen":{"master":true}},{"id":"minutes","type":"number","label":"Minutes","defaultValue":15,"min":1,"max":60,"step":0.5,"suffix":"min","visibleWhen":{"master":true,"first":true}},{"id":"text","type":"text","label":"Name","defaultValue":"default","maxLength":128,"placeholder":"Name hint"},{"id":"mode","type":"select","label":"Mode","defaultValue":"one","options":[{"value":"one","label":"First"},{"value":"two","label":"Second","description":"Second mode details"}]},{"id":"manage","type":"button","label":"Manage","description":"Runtime command","commandId":"manage","variant":"primary","closeOnRun":true,"fullWidth":true}]}})");
 // A command with its caption already shown needs no extra description.
 auto controls=manifest.GetNamedObject(L"settingsUi").GetNamedArray(L"controls");
 auto plain=JsonObject::Parse(LR"({"id":"plain","type":"button","label":"Plain command","commandId":"manage"})");controls.Append(plain);
 auto candidate=extension::RuntimeDirectory::parseManifest(manifest,{},"settings-ui");extension::Storage storage(directory/"storage.json");extension::RuntimeRegistry registry;storage.setEncoded(u"settings-ui",u"preferences",R"({"unknown":99})");int changes=0,commands=0;auto stop=registry.registerRuntime("settings-ui",[&](const auto& event){if(event.type=="settings-changed")++changes;else if(event.type=="command")++commands;});
 const auto geometryPath=directory/"geometry.json";std::ofstream(geometryPath)<<R"({"unknown":"retained"})";
 SettingsDialog dialog(font,skin,icons,candidate,storage,registry);place(dialog,display,area);dialog.configureGeometry(geometryPath);ui::Timer driver(25,&dialog);int phase=0;HANDLE lock=INVALID_HANDLE_VALUE;int expandedHeight=0;gfx::Rect savedGeometry;
 auto check=[](bool ok,const char* text){if(!ok)throw std::runtime_error(text);};auto state=[&]{return storage.get(u"settings-ui",u"preferences").GetObject();};
 driver.Tick.connect([&]{if(phase++>20)throw std::runtime_error("Settings UI timeout");
  if(phase==1){auto* options=static_cast<PixelDropdown*>(dialog.control("mode"));check(options->optionTooltips==std::vector<std::string>{"First","Second — Second mode details"},"Settings option complete tooltips");check(dialog.tooltip("plain").empty()&&dialog.tooltip("manage")=="Runtime command","Settings commands only retain explanatory hints");check(dialog.automaticHeight(),"Settings initial height not automatic");expandedHeight=dialog.bounds().h;auto* number=static_cast<ScriptNumberEntry*>(dialog.control("minutes"));number->setText("37");number->Change();check(state().GetNamedNumber(L"minutes")==37&&changes==1,"Live number persistence");static_cast<PixelSwitch*>(dialog.control("first"))->Click();check(!dialog.shown("minutes"),"Conditional child not hidden");static_cast<PixelSwitch*>(dialog.control("master"))->Click();check(!dialog.shown("first")&&!dialog.shown("minutes"),"Multiple visibility conditions");check(dialog.bounds().h<=expandedHeight&&dialog.automaticHeight(),"Visibility broke automatic height");static_cast<PixelSwitch*>(dialog.control("master"))->Click();static_cast<PixelSwitch*>(dialog.control("first"))->Click();check(dialog.shown("minutes")&&number->value()==37,"Hidden value lost");return;}
  if(phase==2){auto* text=static_cast<SettingsText*>(dialog.control("text"));text->setText(std::string(100,'x'));text->onChange();check(state().GetNamedString(L"text").size()==100,"Settings text incorrectly capped at form 64");auto* select=static_cast<PixelDropdown*>(dialog.control("mode"));select->setSelectedIndex(1,true);check(state().GetNamedString(L"mode")==L"two","Select did not persist exact key");lock=CreateFileW((directory/"storage.json").c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);check(lock!=INVALID_HANDLE_VALUE,"Settings storage lock");const int before=changes;text->setText("blocked");text->onChange();check(dialog.hasError()&&text->text()==std::string(100,'x')&&changes==before,"Failed storage changed controlled draft/event");CloseHandle(lock);lock=INVALID_HANDLE_VALUE;dialog.reset();check(!dialog.hasError()&&state().GetNamedNumber(L"minutes")==15&&state().GetNamedNumber(L"unknown")==99,"Reset defaults/unknown keys");stop();static_cast<PixelButton*>(dialog.control("manage"))->Click();check(dialog.hasError()&&dialog.parent(),"Missing runtime command closed settings");return;}
  if(phase==3){stop=registry.registerRuntime("settings-ui",[&](const auto& event){if(event.type=="command")++commands;});dialog.setBounds({area.x+10,area.y+10,240*uiScale,160*uiScale});check(dialog.scrolls()&&!dialog.automaticHeight(),"Manual settings size/scroll not retained");savedGeometry=dialog.bounds();ui::Manager::getDefault()->flushRedraw();ui::Manager::getDefault()->dispatchMessages();ui::Manager::getDefault()->flipAllDisplays();writeSmokeFrame(display->nativeSurface().get(),directory/"settings.bmp");static_cast<PixelButton*>(dialog.control("manage"))->Click();}
 });driver.start();try{dialog.openWindowInForeground();}catch(...){if(lock!=INVALID_HANDLE_VALUE)CloseHandle(lock);throw;}driver.stop();check(phase==3&&commands==1,"Settings command closeOnRun");extension::Storage reopened(directory/"storage.json");check(reopened.get(u"settings-ui",u"preferences").GetObject().GetNamedNumber(L"minutes")==15,"Settings reopen persistence");stop();
 auto drain=[&](auto& model,auto pump,auto writing){const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(5);do{pump(model);if(!writing(model))return;std::this_thread::sleep_for(std::chrono::milliseconds(1));}while(std::chrono::steady_clock::now()<until);throw std::runtime_error("Settings geometry save timeout");};
 drain(dialog,[](auto& d){d.tickGeometry();},[](auto& d){return d.geometryWriting();});
 {SettingsDialog restored(font,skin,icons,candidate,storage,registry);place(restored,display,area);restored.configureGeometry(geometryPath);check(restored.bounds()==savedGeometry&&!restored.automaticHeight(),"Settings explicit geometry reopen");const int height=restored.bounds().h;static_cast<PixelSwitch*>(restored.control("master"))->Click();check(restored.bounds().h==height,"Conditional content discarded manual size");restored.finishGeometry();drain(restored,[](auto& d){d.tickGeometry();},[](auto& d){return d.geometryWriting();});}
 // Direct shared model checks use a nonzero display origin and another viewport.
 const auto modelPath=directory/"model-geometry.json";std::ofstream(modelPath)<<R"({"unknown":"retained"})";
 {ModalGeometryPreferences model(modelPath,"extension-settings:auto");model.remember({131,157,480,260},{101,107,1200,800});model.flush();drain(model,[](auto& m){m.pump();},[](auto& m){return m.writing();});}
 {ModalGeometryPreferences model(modelPath,"extension-settings:auto");auto box=model.restore({110,120,480,200},{101,107,1200,800},{480,158},{1440,1440});check(!model.explicitHeight()&&box.x==131&&box.y==157&&box.h==200,"Automatic geometry persisted height or lost relative origin");auto smaller=model.restore({10,20,240,100},{0,0,360,240},{480,158},{1440,1440});check(smaller.x>=0&&smaller.y>=0&&smaller.x2()<=360&&smaller.y2()<=240,"Settings small viewport bounds");model.resized();model.remember({121,137,480,260},{101,107,1200,800});HANDLE lock=CreateFileW(modelPath.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);check(lock!=INVALID_HANDLE_VALUE,"Settings geometry lock");model.flush();drain(model,[](auto& m){m.pump();},[](auto& m){return m.writing();});CloseHandle(lock);check(!model.error().empty()&&!model.writing(),"Settings geometry failure missing/retried");model.remember({123,139,480,260},{101,107,1200,800});drain(model,[](auto& m){m.pump();},[](auto& m){return m.writing();});check(model.error().empty(),"Settings geometry later mutation not saved");}
 {std::ifstream input(modelPath);std::string bytes((std::istreambuf_iterator<char>(input)),{});check(JsonObject::Parse(winrt::to_hstring(bytes)).GetNamedString(L"unknown")==L"retained","Settings geometry unknown key lost");}
 // Deterministically hold the shared writer; reopening must neither block nor
 // read stale disk geometry while the close snapshot is still queued.
 {std::promise<void> release;auto gate=release.get_future().share();bool released=false;auto unblock=std::unique_ptr<int,std::function<void(int*)>>(new int,[&](int* p){if(!released)release.set_value();delete p;});auto blocker=extension::startFormFileWrite(directory/"queue-gate",{},[gate](const auto&,const auto&){gate.wait();});const auto queuedPath=directory/"queued-geometry.json";ModalGeometryPreferences queued(queuedPath,"extension-settings:queued");queued.resized();queued.remember({131,157,480,260},{101,107,1200,800});queued.flush();ModalGeometryPreferences immediate(queuedPath,"extension-settings:queued");auto box=immediate.restore({101,107,480,200},{101,107,1200,800},{480,158},{1440,1440});check(immediate.explicitHeight()&&box==gfx::Rect(131,157,480,260),"Immediate settings reopen lost queued geometry");released=true;release.set_value();drain(queued,[](auto& m){m.pump();},[](auto& m){return m.writing();});blocker.get();}
 // Locale presentation must not rewrite any persisted values, including unknown keys.
 JsonObject translations;for(int locale=0;locale<9;++locale){JsonObject catalog;for(const char* source:{"Settings","Master","First","Minutes","min","Name","Name hint","Mode","Second","Second mode details","Manage","Runtime command","Plain command"})catalog.SetNamedValue(winrt::to_hstring(source),JsonValue::CreateStringValue(winrt::to_hstring(std::string(settingsLocales[locale])+" "+source+(std::string(source)=="Master"?" "+std::string(90,'M'):std::string{}))));translations.SetNamedValue(winrt::to_hstring(settingsLocales[locale]),catalog);}manifest.SetNamedValue(L"translations",translations);auto translated=extension::RuntimeDirectory::parseManifest(manifest,{},"settings-ui");const auto beforeLocales=storage.get(u"settings-ui",u"preferences").Stringify();
 for(int locale=0;locale<9;++locale){SettingsDialog localized(font,skin,icons,translated,storage,registry,locale);place(localized,display,area);localized.setBounds({localized.bounds().x,localized.bounds().y,280*uiScale,340*uiScale});ui::Timer capture(40,&localized);int stage=0;capture.Tick.connect([&]{if(++stage<3)return;localized.checkLanguage(locale);ui::Manager::getDefault()->flushRedraw();ui::Manager::getDefault()->dispatchMessages();ui::Manager::getDefault()->flipAllDisplays();writeSmokeFrame(display->nativeSurface().get(),directory/("settings-language-"+std::to_string(locale)+".bmp"));capture.stop();localized.closeWindow(nullptr);});capture.start();localized.openWindowInForeground();capture.stop();check(storage.get(u"settings-ui",u"preferences").Stringify()==beforeLocales,"Settings locale presentation rewrote values");}
 auto pet=extension::inspectPackage(script::executableDirectory()/"assets/bundled-extensions/pet-companion.msext").candidate;
 SettingsDialog petDialog(font,skin,icons,pet,storage,registry);
 place(petDialog,display,area);petDialog.checkLegacyPetLayout();
 ui::Timer capturePet(50,&petDialog);
 capturePet.Tick.connect([&]{
  ui::Manager::getDefault()->flushRedraw();ui::Manager::getDefault()->dispatchMessages();
  ui::Manager::getDefault()->flipAllDisplays();
  writeSmokeFrame(display->nativeSurface().get(),directory/"pet-settings.bmp");
  capturePet.stop();petDialog.closeWindow(nullptr);
 });
 capturePet.start();petDialog.openWindowInForeground();capturePet.stop();
 std::ofstream(directory/"geometry-passed.txt")<<"Actual settings auto/manual sizing, reopen, origin, viewport, async failure and retry passed";
}catch(const winrt::hresult_error& e){throw std::runtime_error("Extension settings fixture: "+winrt::to_string(e.message()));}
}
