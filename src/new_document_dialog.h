#pragma once
#include "native_widgets.h"
#include "native_preferences_language.h"
#include "lua_script_service.h"
#include "javascript_text.h"
#include "ui/tooltips.h"
#include "ui_scale.h"
#include "image_export.h"
#include "document_color_mode.h"
#include "image_import_limits.h"
#include "new_document_clipboard.h"
#include "new_document_presets.h"
#include "ui/timer.h"
#include "ui/popup_window.h"
#include "ui/message.h"
#include "ui/resize_event.h"
#include <fstream>
#include <iomanip>
#include <charconv>

namespace moon {
// NewDocumentDialog.tsx / new-document-presets.ts: native controls and storage.
class NewDocumentDialog final : public PixelDialog {
  class Segment final : public PixelButton {
    const PixelFont& font_;const Skin& skin_;std::string artwork_;
  public:
    int minimumWidth()const {return font_.measure(caption)+8+(artwork_.empty()?0:skin_.assets.patches.at(artwork_).bitmap->width+2);}
    Segment(const PixelFont& f,const Skin& s,std::u32string text,std::string art,std::function<void()> click)
      :PixelButton(f,s,std::move(text),std::move(click)),font_(f),skin_(s),artwork_(std::move(art)){}
    void onPaint(ui::PaintEvent& ev)override {
      auto& g=*ev.graphics();PhysicalViewportClip viewportClip(g,paletteViewport?std::optional<gfx::Rect>(paletteViewport().offset(-bounds().origin())):std::nullopt);UiPaintScale scale(g);const auto r=uiLogical(clientBounds());
      const char* state=!isEnabled()?"disabled":isSelected()?"pressed":active?"selected":hasMouse()?"hover":"normal";
      skin_.draw(g,std::string("icon_button.")+state,r);
      int width=font_.measure(caption),iw=0,ih=0;
      if(!artwork_.empty()){const auto& b=*skin_.assets.patches.at(artwork_).bitmap;iw=b.width;ih=b.height;width+=iw+2;}
      const int x=r.x+(r.w-width)/2;
      if(iw)skin_.draw(g,artwork_,{x,r.y+(r.h-ih)/2,iw,ih},false,isEnabled()?255:102);
      font_.draw(g,caption,x+(iw?iw+2:0),r.y+(r.h-10)/2,skin_[isEnabled()?"text":"muted"]);
    }
  };
  const PixelFont& font_;const Skin& skin_;const Skin& icons_;ui::TooltipManager tips_;
  std::u32string t(const char* key)const{return preferenceMessage(*const_cast<NewDocumentDialog*>(this),unicodeText(key));}
  std::u32string message(const char* key,const std::u32string& argument,const std::u32string& value)const{auto result=t(key);if(const auto at=result.find(argument);at!=std::u32string::npos)result.replace(at,argument.size(),value);return result;}
  PixelEntry *name_,*width_,*height_,*presetName_;
  PixelButton *close_,*cancel_,*create_,*save_,*remove_;
  PixelDropdown* presets_;PixelSwitch* recording_;
  PixelPresetControls presetControls_;
  std::array<Segment*,3> modes_{};std::vector<Segment*> sizes_;
  PixelScrollBar* sizeBar_=nullptr;int sizeScroll_=0;gfx::Rect sizeViewport_;
  gfx::Rect sizeViewport()const{return gfx::Rect(sizeViewport_).offset(bounds().origin());}
  std::vector<std::array<int,2>> dimensions_{{16,16},{32,32},{64,64},{128,128},{256,256},{320,180}};
  color_mode::Mode mode_=color_mode::Mode::Rgba;
  void setMode(color_mode::Mode mode){mode_=mode;for(int i=0;i<3;++i){modes_[i]->active=int(mode)==i;modes_[i]->invalidate();}}
  using Preset=NewDocumentPreset;std::vector<Preset> saved_;
  std::filesystem::path storage_;bool readable_=true,accepted_=false;std::u32string error_;
  std::function<bool(std::u32string,int,int)> createDocument_;
  bool manualSizeChanged_=false,nameError_=false;
  std::future<std::optional<new_document::Size>> clipboardProbe_;
  std::unique_ptr<ui::Timer> clipboardTimer_;
  int sizeColumns(int width)const {int cell=0;for(auto b:sizes_)cell=std::max(cell,b->minimumWidth());return std::clamp((width-13)/(cell-1),1,6);}
  static constexpr int sizeY(){return DialogLayout::field(1)+textControlHeight+DialogLayout::gap;}
  int colorY(int width)const {const int rows=std::min(3,(int(sizes_.size())+sizeColumns(width)-1)/sizeColumns(width));return sizeY()+rows*textControlHeight+(rows-1)*DialogLayout::gap+DialogLayout::group;}
  int presetY(int width)const {return colorY(width)+34+textControlHeight+6;}
  void relayout(){if(!bounds().isEmpty()){setBounds(bounds());onLayout();}invalidate();}
  PixelButton* button(std::u32string text,std::function<void()> click){auto b=new PixelButton(font_,skin_,std::move(text),std::move(click));addChild(b);return b;}
  PixelEntry* entry(){auto e=new PixelEntry(font_,skin_);addChild(e);return e;}
  int number(PixelEntry* entry)const {
    const auto& text=entry->text();
    unsigned value=0;
    const auto end=text.data()+text.size();
    const auto result=std::from_chars(text.data(),end,value);
    return result.ec==std::errc{}&&result.ptr==end&&value>=1&&value<=importedImageMaxSide?int(value):0;
  }
  void setSize(std::int64_t w,std::int64_t h){width_->setText(std::to_string(w));height_->setText(std::to_string(h));sync();}
  void sync(){const int width=number(width_),height=number(height_);for(std::size_t i=0;i<sizes_.size();++i){
    const bool active=width==dimensions_[i][0]&&height==dimensions_[i][1];
    if(sizes_[i]->active!=active){sizes_[i]->active=active;sizes_[i]->invalidate();}
  }remove_->setEnabled(readable_&&std::any_of(saved_.begin(),saved_.end(),[&](auto& p){return p.name==presetName_->text();}));}
  void updateOptions(){std::vector<std::u32string> options{t("app.export.choosePreset")};for(auto& p:saved_)options.push_back(unicodeText(p.name+" · "+std::to_string(p.width)+"×"+std::to_string(p.height)));presets_->setOptions(std::move(options));presets_->setSelectedIndex(0);sync();}
  bool persist(const std::vector<Preset>& next){try{std::ostringstream out;writeNewDocumentPresets(out,next);auto text=out.str();std::filesystem::create_directories(storage_.parent_path());writeExportBytesAtomic(storage_,std::vector<std::uint8_t>(text.begin(),text.end()));return true;}catch(...){error_=U"预设保存失败，请重试";invalidate();return false;}}
  void savePreset(){nameError_=false;auto name=utf8Text(std::u32string(javascriptTrim(unicodeText(presetName_->text()))));if(name.empty()){error_=U"请输入预设名称";relayout();return;}const auto w=newDocumentPresetDimension(width_->text()),h=newDocumentPresetDimension(height_->text());if(!w||!h){error_=U"画布尺寸或像素预算超限";relayout();return;}auto next=saved_;next.erase(std::remove_if(next.begin(),next.end(),[&](auto& p){return p.name==name;}),next.end());next.push_back({name,w,h,recording_->checked(),mode_});if(persist(next)){saved_=std::move(next);presetName_->setText(name);error_=U"预设已保存";updateOptions();relayout();}}
  void deletePreset(){nameError_=false;auto next=saved_;const auto name=presetName_->text();next.erase(std::remove_if(next.begin(),next.end(),[&](auto& p){return p.name==name;}),next.end());if(persist(next)){saved_=std::move(next);presetName_->setText("");error_.clear();updateOptions();relayout();}}
  std::u32string fileNameError(const std::u32string& name)const{
    if(javascriptTrim(name).empty())return t("newDocument.error.required");std::size_t units=0;for(auto c:name)units+=c>0xffff?2:1;if(units>255)return t("newDocument.error.tooLong");
    for(auto c:name)if(c<32||std::u32string(U"<>:\"/\\|?*").find(c)!=std::u32string::npos)return message("newDocument.error.invalidCharacter",U"{character}",std::u32string(1,c));
    if(name.back()==U'.'||name.back()==U' ')return t("newDocument.error.trailing");auto stem=utf8Text(name.substr(0,name.find(U'.')));std::transform(stem.begin(),stem.end(),stem.begin(),[](unsigned char c){return char(std::toupper(c));});if(stem=="CON"||stem=="PRN"||stem=="AUX"||stem=="NUL"||(stem.size()==4&&(stem.compare(0,3,"COM")==0||stem.compare(0,3,"LPT")==0)&&stem[3]>='1'&&stem[3]<='9'))return t("newDocument.error.reserved");return {};
  }
  void submit(){auto name=name_->text();if(name.empty())name=utf8Text(t("newDocument.untitled"));const auto u=unicodeText(name);if(auto invalid=fileNameError(u);!invalid.empty()){nameError_=true;error_=std::move(invalid);relayout();return;}nameError_=false;
    const int w=number(width_),h=number(height_);if(!editableImageDimensions(w,h)){error_=U"画布尺寸或像素预算超限";relayout();return;}
    if(createWithMode?createWithMode(u,w,h,recording_->checked(),mode_):(createWithRecording?createWithRecording(u,w,h,recording_->checked()):createDocument_(u,w,h))){accepted_=true;closeWindow(nullptr);}else{error_=U"创建画布失败";relayout();}
  }
public:
  void applyClipboardSize(std::optional<new_document::Size> size){if(manualSizeChanged_||!size||size->width<1||size->height<1)return;setSize(size->width,size->height);}
  void probeClipboard(new_document::SizeReader reader){
    try{clipboardProbe_=new_document::probe(std::move(reader));clipboardTimer_=std::make_unique<ui::Timer>(25,this);
    clipboardTimer_->Tick.connect([this]{if(!clipboardProbe_.valid()||clipboardProbe_.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;clipboardTimer_->stop();try{applyClipboardSize(clipboardProbe_.get());}catch(...){}});clipboardTimer_->start();}catch(...){/* Optional clipboard access retains normal defaults. */}
  }
  std::function<bool(std::u32string,int,int,bool)> createWithRecording;
  std::function<bool(std::u32string,int,int,bool,color_mode::Mode)> createWithMode;
  void setSizePresets(const std::vector<std::array<int,2>>& values){
    if(values.empty())throw std::invalid_argument("Size presets cannot be empty");
    if(values==dimensions_)return;
    for(auto button:sizes_){removeChild(button);delete button;}sizes_.clear();dimensions_=values;sizeScroll_=0;
    for(const auto d:dimensions_){auto button=new Segment(font_,skin_,unicodeText(std::to_string(d[0])+"x"+std::to_string(d[1])),"",[this,d]{manualSizeChanged_=true;setSize(d[0],d[1]);});button->paletteViewport=[this]{return sizeViewport();};sizes_.push_back(button);addChild(button);}
    if(width_)sync();relayout();
  }
  void setRecordingDefault(bool value){recording_->setChecked(value);}
  bool recordingEnabled()const{return recording_->checked();}
  NewDocumentDialog(const PixelFont& f,const Skin& s,const Skin& icons,std::filesystem::path storage,std::function<bool(std::u32string,int,int)> create,std::shared_ptr<PreferencesLanguage> language={})
    :PixelDialog(s,"",ClickBehavior::DoNothingOnClick,EnterBehavior::DoNothingOnEnter),font_(f),skin_(s),icons_(icons),storage_(std::move(storage)),createDocument_(std::move(create)) {
    if(language)setProperty(language);
    else configurePreferencesLanguage(*this,script::executableDirectory()/"assets",0);
    setAutoRemap(false);setWantFocus(true);name_=entry();width_=entry();height_=entry();name_->setText(utf8Text(U"未命名作品"));
    close_=button(U"",[this]{closeWindow(nullptr);});close_->iconSkin=&icons_;close_->icon="close";close_->skinStyle="icon_button";
    cancel_=button(U"取消",[this]{closeWindow(nullptr);});create_=button(U"创建画布",[this]{submit();});
    presetControls_=PixelPresetControls::create([this]{return entry();},[this](std::u32string label,std::function<void()> action){return button(std::move(label),std::move(action));},
      [this,&f,&s]{auto dropdown=new PixelDropdown(f,s);addChild(dropdown);return dropdown;},icons_,
      [this](int i){if(i>0&&i<=int(saved_.size())){manualSizeChanged_=true;const auto* first=firstNewDocumentPreset(saved_,saved_[i-1].name);const auto p=*first;presets_->setSelectedIndex(int(first-saved_.data())+1);presetName_->setText(p.name);setSize(p.width,p.height);recording_->setChecked(p.record);setMode(p.mode);error_.clear();relayout();}},
      [this]{savePreset();},[this]{deletePreset();});
    presets_=presetControls_.choices;presetName_=presetControls_.name;save_=presetControls_.save;remove_=presetControls_.remove;
    const char32_t* labels[]{U"RGBA",U"索引",U"灰度"};const char* artwork[]{"rgba","indexed","grayscale"};
    for(int i=0;i<3;++i){modes_[i]=new Segment(f,s,labels[i],std::string("new_document.color-mode-")+artwork[i],[this,i]{setMode(color_mode::Mode(i));});addChild(modes_[i]);modes_[i]->active=i==0;modes_[i]->setEnabled(true);}
    sizeBar_=new PixelScrollBar(skin_,true);addChild(sizeBar_);sizeBar_->changed=[this](int value){sizeScroll_=value;onLayout();invalidate();};
    // Segment construction does not dispatch input before all controls exist.
    for(const auto d:dimensions_){auto button=new Segment(f,s,unicodeText(std::to_string(d[0])+"x"+std::to_string(d[1])),"",[this,d]{manualSizeChanged_=true;setSize(d[0],d[1]);});button->paletteViewport=[this]{return sizeViewport();};sizes_.push_back(button);addChild(button);}

    recording_=new PixelSwitch(f,s,U"记录绘画过程",false,std::function<void(bool)>{});addChild(recording_);recording_->setEnabled(true);recording_->iconSkin=&skin_;recording_->icon="new_document.record-drawing";
    // Keep original colored record artwork and its native pixel dimensions.
    for(auto e:{width_,height_}){e->numeric=true;e->Change.connect([this]{manualSizeChanged_=true;sync();});}
    presetName_->Change.connect([this]{sync();});for(auto e:{name_,width_,height_})e->accept=[this]{submit();};setSize(64,64);
    try{if(std::filesystem::exists(storage_)){std::ifstream in(storage_,std::ios::binary);saved_=readNewDocumentPresets(in);}}catch(...){saved_.clear();readable_=false;error_=U"预设文件损坏，保存已禁用";}
    save_->setEnabled(readable_);setLanguage(language?language->locale:0);name_->Change.connect([this]{error_=fileNameError(unicodeText(name_->text()));nameError_=!error_.empty();relayout();});
  }
  void setLanguage(int locale){configurePreferencesLanguage(*this,script::executableDirectory()/"assets",locale);auto language=preferencesLanguage(*this);const auto old=unicodeText(name_->text());if(auto found=language->text.find(U"newDocument.untitled");found!=language->text.end()&&std::find(found->second.begin(),found->second.end(),old)!=found->second.end())name_->setText(utf8Text(t("newDocument.untitled")));cancel_->caption=t("common.cancel");create_->caption=t("newDocument.create");save_->caption=t("app.export.savePreset");presetName_->setPlaceholder(utf8Text(t("app.export.presetName")));recording_->caption=t("newDocument.recordDrawing");const char* kinds[]{"rgba","indexed","grayscale"};for(int i=0;i<3;++i){modes_[i]->caption=t((std::string("colorMode.")+kinds[i]).c_str());tips_.addTooltipFor(modes_[i],utf8Text(t((std::string("colorMode.")+kinds[i]+"Description").c_str())));}tips_.addTooltipFor(recording_,utf8Text(t("newDocument.recordDrawingHint")));tips_.addTooltipFor(remove_,utf8Text(t("app.export.deletePreset")));if(nameError_)error_=fileNameError(unicodeText(name_->text()));updateOptions();relayout();}
  std::u32string displayedError()const{if(error_==U"预设保存失败，请重试")return t("app.export.presetSaveFailed");if(error_==U"请输入预设名称")return t("app.export.presetNameRequired");if(error_==U"预设已保存")return message("app.export.presetSaved",U"{name}",unicodeText(presetName_->text()));if(error_==U"画布尺寸或像素预算超限")return t("native.newDocument.sizeError");if(error_==U"创建画布失败")return t("native.newDocument.failed");if(error_==U"预设文件损坏，保存已禁用")return t("native.newDocument.corruptPresets");return error_;}
  std::vector<std::u32string> footerNotes(int width)const{auto text=displayedError();std::vector<std::u32string> lines;std::u32string line;for(auto c:text){if(c==U'\n'||(!line.empty()&&font_.measure(line+std::u32string(1,c))>std::max(1,width-12))){lines.push_back(line);line.clear();if(c==U'\n')continue;}line+=c;}if(!line.empty())lines.push_back(line);return lines;}
  bool accepted()const{return accepted_;}
  ~NewDocumentDialog(){if(clipboardTimer_)clipboardTimer_->stop();}
  void stopClipboardProbe(){if(clipboardTimer_)clipboardTimer_->stop();}
  void smokeLanguages(const std::function<void(int)>& capture){const auto oldName=name_->text();const auto oldBounds=bounds();for(int locale=0;locale<9;++locale){setLanguage(locale);if(fileNameError(U"　").empty()||fileNameError(U"Con.txt").empty()||fileNameError(std::u32string(128,U'🌙')).empty()||!fileNameError(std::u32string(127,U'🌙')+U"a").empty())throw std::runtime_error("New document UTF-16/whitespace/reserved filename contract");for(const auto& name:{U"a/b",U"bad.",U"bad ",U"LPT9"})if(fileNameError(name).empty())throw std::runtime_error("Invalid filename accepted");if(!fileNameError(U"valid name").empty())throw std::runtime_error("Valid filename rejected");const int width=std::max(210*uiScale,minimumDialogSize(210*uiScale).w);setBounds({oldBounds.x,oldBounds.y,width,preferredHeight(width/uiScale)*uiScale});if(bounds().y2()-create_->bounds().y2()!=DialogLayout::footerInset*uiScale||create_->bounds().y!=cancel_->bounds().y||bounds().x2()-create_->bounds().x2()!=DialogLayout::inset*uiScale)throw std::runtime_error("New document footer must use shared native layout");if(create_->bounds().intersects(cancel_->bounds())||save_->bounds().intersects(presetName_->bounds()))throw std::runtime_error("Localized new document controls overlap");capture(locale);}setLanguage(0);name_->setText(oldName);error_.clear();setBounds({oldBounds.x,oldBounds.y,oldBounds.w,preferredHeight(oldBounds.w/uiScale)*uiScale});}
  void smokeClipboard(){
    if(number(width_)!=23||number(height_)!=17)throw std::runtime_error("Asynchronous clipboard timer did not apply initial size");
    auto check=[](bool value,const char* why){if(!value)throw std::runtime_error(why);};
    manualSizeChanged_=false;applyClipboardSize(new_document::Size{32768,1});check(number(width_)==32768&&number(height_)==1,"Clipboard metadata dimensions");
    manualSizeChanged_=false;applyClipboardSize({});check(number(width_)==32768,"Missing clipboard retains dimensions");
    width_->setText("71");width_->Change();applyClipboardSize(new_document::Size{12,13});check(number(width_)==71&&number(height_)==1,"Late clipboard overwrote width edit");
    manualSizeChanged_=false;height_->setText("19");height_->Change();applyClipboardSize(new_document::Size{12,13});check(number(height_)==19,"Late clipboard overwrote height edit");
    manualSizeChanged_=false;sizes_[0]->Click();applyClipboardSize(new_document::Size{12,13});check(number(width_)==16&&number(height_)==16,"Late clipboard overwrote size preset");
    presetName_->setText("clipboard-race-owned");savePreset();manualSizeChanged_=false;presets_->setSelectedIndex(int(saved_.size()),true);applyClipboardSize(new_document::Size{12,13});check(number(width_)==16&&number(height_)==16,"Late clipboard overwrote saved preset");deletePreset();
    manualSizeChanged_=false;applyClipboardSize(new_document::Size{16777216,1});check(width_->text()=="16777216"&&number(width_)==0,"Metadata limit must not silently clamp draft");
    manualSizeChanged_=false;applyClipboardSize(new_document::Size{4294967296ll,1});check(width_->text()=="4294967296"&&number(width_)==0,"Distant layer union must preserve wide draft");submit();check(!accepted_&&!error_.empty(),"Wide layer union must reject creation");
    setSize(64,64);manualSizeChanged_=false;error_.clear();relayout();
  }
  int preferredHeight(int width)const{return DialogLayout::fit(presetY(width)+56+int(footerNotes(width).size())*11);}
  void onResize(ui::ResizeEvent& ev)override {
    setBoundsQuietly(ev.bounds());onLayout();
  }
  void onLayout(){const auto r=bounds();const int w=r.w/uiScale,body=w-12,half=(body-2)/2;
    auto place=[&](ui::Widget* b,int x,int y,int width,int height){b->setBounds({r.x+x*uiScale,r.y+y*uiScale,width*uiScale,height*uiScale});};
    layoutHeaderButton(close_);place(name_,6,DialogLayout::field(),body,textControlHeight);place(width_,6,DialogLayout::field(1),half,textControlHeight);place(height_,6+half+2,DialogLayout::field(1),body-half-2,textControlHeight);
    const int columns=sizeColumns(w),cy=colorY(w),py=presetY(w);
    const int rows=(int(sizes_.size())+columns-1)/columns,shown=std::min(3,rows),sizeTotal=rows*(textControlHeight+2)-2;
    sizeViewport_={6*uiScale,sizeY()*uiScale,body*uiScale,(shown*(textControlHeight+2)-2)*uiScale};
    const bool overflow=rows>shown;sizeScroll_=std::clamp(sizeScroll_,0,std::max(0,sizeTotal*uiScale-sizeViewport_.h));
    sizeBar_->setDockBounds(PixelScrollBar::edgeBounds(sizeViewport(),true));sizeBar_->configure(sizeTotal*uiScale,sizeViewport_.h,sizeScroll_);sizeBar_->wheelStep=(textControlHeight+2)*uiScale;sizeBar_->setVisible(overflow);sizeBar_->setEnabled(overflow);
    if(overflow)sizeViewport_.w-=8*uiScale;const int sizeWidth=sizeViewport_.w/uiScale;
    for(int row=0;row*columns<int(sizes_.size());++row){const int count=std::min(columns,int(sizes_.size())-row*columns);int x=6;for(int col=0;col<count;++col){const int right=6+sizeWidth*(col+1)/count;auto button=sizes_[row*columns+col];place(button,x,sizeY()+row*(textControlHeight+2)-sizeScroll_/uiScale,right-x,textControlHeight);button->setVisible(sizeViewport().intersects(button->bounds()));x=right-1;}}

    int total=-2;for(auto b:modes_)total+=b->minimumWidth();const int extra=body-total;
    int x=6;for(int i=0;i<3;++i){const int width=modes_[i]->minimumWidth()+extra*(i+1)/3-extra*i/3;place(modes_[i],x,cy+12,width,textControlHeight);x+=width-1;}
    place(recording_,6,cy+34,body,textControlHeight);presetControls_.layout(uiPhysical(gfx::Rect(6,py+12,body,42)).offset(bounds().origin()),font_);
    const int createWidth=std::max(66,font_.measure(create_->caption)+14),cancelWidth=std::max(66,font_.measure(cancel_->caption)+14),left=w-6-createWidth-cancelWidth-2;place(cancel_,left,DialogLayout::footer(r.h/uiScale),cancelWidth,textControlHeight);place(create_,left+cancelWidth+2,DialogLayout::footer(r.h/uiScale),createWidth,textControlHeight);
  }
  gfx::Size minimumDialogSize(int width)const override {
    int modes=-2;for(auto b:modes_)modes+=b->minimumWidth();
    const int w=std::max({146,modes+12,2*width_->widthForValue(U"32768")+14,font_.measure(recording_->caption)+44,font_.measure(save_->caption)+100,font_.measure(create_->caption)+font_.measure(cancel_->caption)+44});
    return {w*uiScale,preferredHeight(std::max(w,width/uiScale))*uiScale};
  }
  void paintDialogContents(ui::PaintEvent& ev)override {
    auto& g=*ev.graphics();UiPaintScale scale(g);const auto r=uiLogical(clientBounds());
    auto text=[&](const std::u32string& s,int x,int y){font_.draw(g,s,r.x+x,r.y+y,skin_["text"]);};
    drawDialogTitle(font_,g,r,t("newDocument.title"));text(t("newDocument.name"),6,DialogLayout::label());text(t("common.width"),6,DialogLayout::label(1));text(t("common.height"),6+(r.w-14)/2+2,DialogLayout::label(1));text(t("newDocument.colorMode"),6,colorY(r.w));text(t("newDocument.preset"),6,presetY(r.w));
    int y=presetY(r.w)+60;g.saveClip();g.clipRect({r.x+6,r.y+y,r.w-12,std::max(0,uiLogical(create_->bounds()).y-uiLogical(bounds()).y-y-4)});for(const auto& line:footerNotes(r.w)){font_.draw(g,line,r.x+6,r.y+y,skin_["text"]);y+=11;}g.restoreClip();
  }
  bool onProcessMessage(ui::Message* msg)override {
    if(msg->type()==ui::kMouseWheelMessage){auto mouse=static_cast<ui::MouseMessage*>(msg);if(sizeBar_&&sizeBar_->isVisible()&&sizeViewport().contains(mouse->position())){sizeScroll_+=mouse->wheelDelta().y*(textControlHeight+2)*uiScale;onLayout();invalidate();return true;}}
    if(msg->type()==ui::kKeyDownMessage){const auto key=static_cast<ui::KeyMessage*>(msg);if(key->scancode()==ui::kKeyEsc){closeWindow(nullptr);return true;}if(key->scancode()==ui::kKeyEnter){submit();return true;}}
    return PixelPopupWindow::onProcessMessage(msg);
  }
  void smokeGeometryStep(int step){
    cancel_->requestFocus();const auto r=bounds();gfx::Point from(r.x+r.w/2,r.y+8*uiScale),delta;
    auto presetPixels=[this]{
      auto image=os::instance()->makeRgbaSurface(bounds().w,bounds().h);image->clear();
      for(auto button:sizes_)if(button->isVisible()){
        const auto origin=button->bounds().origin()-bounds().origin();ui::Graphics g(nullptr,image,origin.x,origin.y);
        g.saveClip();g.clipRect(button->clientBounds());ui::PaintEvent event(button,&g);button->onPaint(event);g.restoreClip();
      }
      os::SurfaceLock lock(image.get());std::vector<gfx::Color> pixels;for(int y=0;y<image->height();++y)for(int x=0;x<image->width();++x)pixels.push_back(image->getPixel(x,y));return pixels;
    };
    const auto beforePresets=step<2?presetPixels():std::vector<gfx::Color>{};
    switch(step){case 0:delta={74,-36};break;case 1:delta={-131,89};break;case 2:from={r.x2()-1,r.y+r.h/2};delta={40*uiScale-r.w,0};break;case 3:from={r.x+r.w/2,r.y2()-1};delta={0,40*uiScale-r.h};break;case 4:from={r.x+1,r.y+1};delta={-30,-20};break;default:from={r.x2()-1,r.y2()-1};delta={400,40};break;}
    auto send=[&](ui::MessageType type,gfx::Point p){ui::MouseMessage m(type,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,p);onProcessMessage(&m);};
    send(ui::kMouseDownMessage,from);if(!hasCapture())throw std::runtime_error("Popup geometry capture");
    for(int sample=1;sample<=200;++sample)send(ui::kMouseMoveMessage,from+gfx::Point(delta.x*sample/200,delta.y*sample/200));
    if(bounds()!=r)throw std::runtime_error("Popup pointer burst performed eager geometry work");
    send(ui::kMouseUpMessage,from+delta);
    if(step<2 && presetPixels()!=beforePresets)throw std::runtime_error("Moved size presets changed rendered pixels/clipping");
    if(hasCapture()||bounds().y2()-create_->bounds().y2()!=DialogLayout::footerInset*uiScale||cancel_->bounds().x>=create_->bounds().x)throw std::runtime_error("Popup footer/capture invariant");

    if(step==2&&bounds().w!=minimumDialogSize(bounds().w).w)throw std::runtime_error("Popup content width floor");
    if(step==3&&bounds().h!=minimumDialogSize(bounds().w).h)throw std::runtime_error("Popup responsive height floor");
  }
  void smoke(bool create=true){
    auto check=[](bool b,const char* why){if(!b)throw std::runtime_error(why);};check(close_->columnHeaderAction && close_->bounds().size()==gfx::Size(15*uiScale,15*uiScale),"New dialog must use shared 15px header button");check(number(width_)==64&&number(height_)==64,"New dialog defaults");check(modes_[0]->active&&!recording_->checked(),"RGBA/recording defaults");
    const auto restored=bounds();
    check(name_->bounds().y-bounds().y==(DialogLayout::bodyTop+12)*uiScale,"New canvas body boundary");
    check(sizes_[0]->bounds().y-width_->bounds().y2()==UiSpacing::related*uiScale,"Size presets related spacing");
    check(modes_[0]->bounds().y-(bounds().y+colorY(bounds().w/uiScale)*uiScale)==12*uiScale,"Color group label spacing");
    for(int width:{minimumDialogSize(bounds().w).w,280*uiScale,400*uiScale}){
      const auto floor=minimumDialogSize(width);setBounds({restored.x,restored.y,width,floor.h});
      for(auto child:children())if(!child->hasFlags(ui::HIDDEN) && !bounds().contains(child->bounds()))throw std::runtime_error("New dialog child escaped responsive content floor");
      if(presetControls_.name->bounds().y2()+6*uiScale>create_->bounds().y)throw std::runtime_error("New dialog preset/footer overlap");
    }
    setBounds(restored);
    const auto origin=bounds().origin();check(name_->bounds().x==origin.x+6*uiScale&&name_->bounds().x2()==bounds().x2()-6*uiScale,"Dialog padding");check(width_->bounds().y-name_->bounds().y2()==18*uiScale,"Name/size label spacing");check(sizes_[0]->bounds().x2()-sizes_[1]->bounds().x==uiScale&&modes_[0]->bounds().x2()-modes_[1]->bounds().x==uiScale,"Segments share black border");
    sizes_[5]->Click();check(number(width_)==320&&number(height_)==180,"Legacy size preset");
    presetName_->setText("smoke-layout-owned");savePreset();check(std::any_of(saved_.begin(),saved_.end(),[](auto& p){return p.name=="smoke-layout-owned"&&p.width==320&&p.height==180;}),"Preset save");
    {NewDocumentDialog loaded(font_,skin_,icons_,storage_,createDocument_);check(std::any_of(loaded.saved_.begin(),loaded.saved_.end(),[](auto& p){return p.name=="smoke-layout-owned";}),"Preset reload");}
    deletePreset();check(std::none_of(saved_.begin(),saved_.end(),[](auto& p){return p.name=="smoke-layout-owned";}),"Preset delete");name_->setText("CON");submit();check(!accepted_,"Invalid filename accepted");name_->setText(utf8Text(U"布局测试"));setSize(72,48);if(create){submit();check(accepted_,"Create callback failed");}else setSize(64,64);
  }
  void smokeSizePresets(const std::vector<std::array<int,2>>& values){
    auto check=[](bool value,const char* why){if(!value)throw std::runtime_error(why);};setSizePresets(values);check(sizes_.size()==values.size(),"Custom dimensions absent in new dialog");
    for(std::size_t i=0;i<values.size();++i){sizes_[i]->Click();check(number(width_)==values[i][0]&&number(height_)==values[i][1]&&sizes_[i]->active,"Custom size segment mismatch");applyClipboardSize(new_document::Size{5,7});check(number(width_)==values[i][0],"Clipboard replaced chosen custom dimensions");}
    if(values.size()>18){check(sizeBar_->isVisible(),"Size presets overflow missing scrollbar");sizeScroll_=1000000;onLayout();check(sizes_.back()->isVisible()&&sizeViewport().intersects(sizes_.back()->bounds()),"Last custom size unreachable");sizes_.back()->Click();check(number(width_)==values.back()[0],"Last custom size click failed");}
  }
  void smokeGrayscale(){
    auto check=[](bool ok,const char* why){if(!ok)throw std::runtime_error(why);};
    check(modes_[0]->isEnabled()&&modes_[2]->isEnabled()&&modes_[1]->isEnabled(),"Gray creation availability");modes_[2]->Click();check(mode_==color_mode::Mode::Grayscale&&modes_[2]->active,"Gray segment selection");setSize(9,7);recording_->setChecked(true);presetName_->setText("grayscale-owned");savePreset();check(error_==U"预设已保存","Gray preset persisted");
    {NewDocumentDialog loaded(font_,skin_,icons_,storage_,createDocument_);auto found=std::find_if(loaded.saved_.begin(),loaded.saved_.end(),[](const auto& p){return p.name=="grayscale-owned";});check(found!=loaded.saved_.end()&&found->mode==color_mode::Mode::Grayscale&&found->record,"Gray preset reload");loaded.presets_->setSelectedIndex(int(found-loaded.saved_.begin())+1,true);check(loaded.mode_==color_mode::Mode::Grayscale&&loaded.recording_->checked()&&loaded.number(loaded.width_)==9&&loaded.number(loaded.height_)==7,"Gray preset applies mode/size/recording");}
    deletePreset();name_->setText("Gray UI");submit();check(accepted_,"Gray submit callback");
  }
  void smokeIndexed(){
    auto check=[](bool ok,const char* why){if(!ok)throw std::runtime_error(why);};
    check(modes_[0]->isEnabled()&&modes_[2]->isEnabled()&&modes_[1]->isEnabled(),"Indexed creation availability");modes_[1]->Click();check(mode_==color_mode::Mode::Indexed&&modes_[1]->active,"Indexed segment selection");setSize(9,7);recording_->setChecked(true);presetName_->setText("indexed-owned");savePreset();check(error_==U"预设已保存","Indexed preset persisted");
    {NewDocumentDialog loaded(font_,skin_,icons_,storage_,createDocument_);auto found=std::find_if(loaded.saved_.begin(),loaded.saved_.end(),[](const auto& p){return p.name=="indexed-owned";});check(found!=loaded.saved_.end()&&found->mode==color_mode::Mode::Indexed&&found->record,"Indexed preset reload");loaded.presets_->setSelectedIndex(int(found-loaded.saved_.begin())+1,true);check(loaded.mode_==color_mode::Mode::Indexed&&loaded.recording_->checked()&&loaded.number(loaded.width_)==9&&loaded.number(loaded.height_)==7,"Indexed preset applies mode/size/recording");}
    deletePreset();name_->setText("Indexed UI");submit();check(accepted_,"Indexed submit callback");
  }
  void smokeLarge(int phase){
    auto check=[](bool value,const char* why){if(!value)throw std::runtime_error(why);};
    if(phase==0){
      check(number(width_)==64&&number(height_)==64,"Large creation defaults changed");
      for(auto size:{std::pair<int,int>{1025,3},{3,1031},{32768,1},{1,32768}}){setSize(size.first,size.second);presetName_->setText("large-"+std::to_string(size.first)+"x"+std::to_string(size.second));savePreset();check(error_==U"预设已保存","Large preset save");NewDocumentDialog loaded(font_,skin_,icons_,storage_,createDocument_);check(loaded.readable_&&std::any_of(loaded.saved_.begin(),loaded.saved_.end(),[&](const auto& p){return p.name==presetName_->text()&&p.width==size.first&&p.height==size.second;}),"Large preset reload");deletePreset();}
      for(auto size:{std::pair<int,int>{65536,65536},{0,1}}){setSize(size.first,size.second);submit();check(!accepted_&&!error_.empty(),"Invalid large creation accepted");}
      setSize(65536,65536);submit();
    }else{setSize(1025,3);name_->setText(utf8Text(U"大画布创建"));recording_->setChecked(false);error_.clear();relayout();if(phase==2){submit();check(accepted_,"Large creation callback failed");}}
  }
};
}
