#pragma once
#include "native_widgets.h"
#include "native_preferences_language.h"
#include "project_information_format.h"
#include "canvas_renderer.h"
#include "timelapse_images.h"
#include "ui/resize_event.h"
#include "ui/message.h"
#include "ui/timer.h"
#include "ui/tooltips.h"
#include <future>
#include <list>
namespace moon {
inline std::u32string timelapseMessage(ui::Widget& owner,const char* key){const auto id=unicodeText(key);if(auto language=preferencesLanguage(owner);language&&language->text.count(id))return preferenceMessage(owner,id);
 if(id==U"timelapse.title")return U"缩时视频";
 if(id==U"timelapse.previewUnavailable")return U"无法预览缩时记录。请确认本机录像数据可用；若工程来自其他电脑，请在原电脑另存为时勾选“携带缩时录像”后重新打开。";
 if(id==U"timelapse.storageHint")return U"录像统一以 PNG 帧格式保存在本机录像库，日常保存无需重复打包。要在其他电脑查看或导出，请在“另存为”中勾选“携带缩时录像”。";
 if(id==U"timelapse.recording")return U"记录绘画过程";
 if(id==U"timelapse.recordUndoSteps")return U"记录撤销步骤";
 if(id==U"timelapse.recordUndoStepsHint")return U"开启后，撤销、重做和历史记录跳转也会加入缩时视频；关闭时不额外录制这些操作。已录制的绘制过程不会因撤销而删除。";
 if(id==U"timelapse.recordingMode")return U"录制方式";
 if(id==U"timelapse.recordingModeFull")return U"全程录制";
 if(id==U"timelapse.recordingModeSmart")return U"智能采样";
 if(id==U"timelapse.recordingModeFullHint")return U"保留每次已提交操作的画面，适合完整回顾创作过程；记录越多，占用的存储空间越大。";
 if(id==U"timelapse.recordingModeSmartHint")return U"保留近期操作，定期精简较早的记录，并优先保留变化较大的画面。适合长时间绘制；不裁剪画布，也不会自动清理已写入本地库的数据。";
 if(id==U"timelapse.clear")return U"清空当前工程记录";
 if(id==U"timelapse.clearConfirm")return U"清空当前工程的全部缩时记录？此操作不能撤销，不影响画作，也不会删除本地录像库中的数据或释放其磁盘空间。";
 if(id==U"timelapse.confirmClear")return U"确认清空";
 if(id==U"timelapse.playPreview")return U"播放缩时预览";
 if(id==U"timelapse.pausePreview")return U"暂停缩时预览";
 if(id==U"timelapse.previewPosition")return U"预览位置";
 if(id==U"timelapse.capturedFrames")return U"已记录帧";
 if(id==U"timelapse.exportVideo")return U"导出视频";
 if(id==U"common.close")return U"关闭";
 if(id==U"common.cancel")return U"取消";
 return id;
}

// Native text wrapping for the actual legacy paragraphs (CSS wraps at field width).
inline std::vector<std::u32string> timelapseTextLines(const PixelFont& font,const std::u32string& text,int width){
 std::vector<std::u32string> lines;std::u32string line;
 for(auto c:text){if(c==U'\n'){lines.push_back(line);line.clear();continue;}if(!line.empty()&&font.measure(line+c)>std::max(1,width)){lines.push_back(line);line.clear();}line+=c;}
 if(!line.empty())lines.push_back(line);return lines;
}
class TimelapsePreview final:public ui::Widget {
 std::u32string text(const char* key)const{return timelapseMessage(const_cast<TimelapsePreview&>(*this),key);}
 friend struct TimelapsePreviewCheck;
 const PixelFont& font_;const Skin& skin_;os::SurfaceRef surface_,canvas_;int w_=0,h_=0;std::uint32_t canvasLight_=0,canvasDark_=0;std::u32string error_;
 void renderCanvas(){
  if(!canvas_)canvas_=os::instance()->makeRgbaSurface(480,270);if(!canvas_)throw std::runtime_error("Cannot allocate recording preview canvas");
  ui::Graphics target(canvas_);for(int y=0;y<270;y+=8)for(int x=0;x<480;x+=8)target.fillRect((x/8+y/8)%2?checkerboard.dark:checkerboard.light,{x,y,8,std::min(8,270-y)});
  const double scale=std::min(480./w_,270./h_);const int width=std::max(1,int(std::floor(w_*scale+.5))),height=std::max(1,int(std::floor(h_*scale+.5)));
  ui::Paint over;over.blendMode(os::BlendMode::SrcOver);target.drawSurface(surface_.get(),{0,0,w_,h_},{(480-width)/2,(270-height)/2,width,height},os::Sampling(os::Sampling::Filter::Nearest),&over);
  canvasLight_=checkerboard.light;canvasDark_=checkerboard.dark;
 }
public:
 CheckerboardSettings checkerboard;
 explicit TimelapsePreview(const PixelFont& f,const Skin& s):ui::Widget(ui::kGenericWidget),font_(f),skin_(s){setTransparent(false);}
 void show(const timelapse::Image& image){w_=image.width;h_=image.height;surface_=os::instance()->makeRgbaSurface(w_,h_);if(!surface_)throw std::runtime_error("Cannot allocate recording preview");uploadRgbaRegion(*surface_,image.pixels.data(),w_,h_,w_);canvas_.reset();error_.clear();invalidate();}
 void clear(){surface_.reset();canvas_.reset();w_=h_=0;error_.clear();invalidate();}
 void setError(std::u32string text){if(error_!=text){error_=std::move(text);invalidate();}}
 void onPaint(ui::PaintEvent& ev)override{
  auto& g=*ev.graphics();auto r=clientBounds();g.fillRect(skin_["background"],r);
  if(!error_.empty()){
   int used=0;{UiPaintScale scale(g);const auto logical=uiLogical(r);int y=logical.y;
   const auto message=text("timelapse.previewUnavailable")+U"\n"+error_;
   for(const auto& line:timelapseTextLines(font_,message,logical.w)){font_.draw(g,line,logical.x,y,skin_["text"]);y+=UiSpacing::labelHeight+DialogLayout::gap;}used=(y-logical.y+DialogLayout::group)*uiScale;}
   r.y+=used;r.h=std::max(0,r.h-used);
  }
  if(!surface_||r.w<=0||r.h<=0)return;if(!canvas_||canvasLight_!=checkerboard.light||canvasDark_!=checkerboard.dark)renderCanvas();
  const double scale=std::min({double(uiScale),double(r.w)/480,double(r.h)/270});const int width=std::max(1,int(std::floor(480*scale+.5))),height=std::max(1,int(std::floor(270*scale+.5)));
  ui::Paint over;over.blendMode(os::BlendMode::SrcOver);g.drawSurface(canvas_.get(),{0,0,480,270},{r.x+(r.w-width)/2,r.y+(r.h-height)/2,width,height},os::Sampling(os::Sampling::Filter::Nearest),&over);
 }
};
struct TimelapsePreviewCheck;
class TimelapseClearDialog final:public PixelDialog {
 friend struct TimelapsePreviewCheck;
 std::u32string text(const char* key)const{return timelapseMessage(const_cast<TimelapseClearDialog&>(*this),key);}
 const PixelFont& font_;const Skin& skin_;PixelButton *cancel_,*clear_,*close_;
 std::vector<std::u32string> lines(int width)const{const std::u32string message=text("timelapse.clearConfirm");std::vector<std::u32string> out;std::u32string line;for(auto c:message){if(!line.empty()&&font_.measure(line+c)>std::max(1,width-2*DialogLayout::inset)){out.push_back(line);line.clear();}line+=c;}if(!line.empty())out.push_back(line);return out;}
public:
 bool confirmed=false;
 TimelapseClearDialog(const PixelFont& f,const Skin& s,const Skin& icons,std::shared_ptr<PreferencesLanguage> language={}):PixelDialog(s,"",ui::PopupWindow::ClickBehavior::DoNothingOnClick),font_(f),skin_(s){if(language)setProperty(language);setAutoRemap(false);setWantFocus(true);setEnterBehavior(ui::PopupWindow::EnterBehavior::DoNothingOnEnter);cancel_=new PixelButton(f,s,text("common.cancel"),[this]{closeWindow(nullptr);});clear_=new PixelButton(f,s,text("timelapse.confirmClear"),[this]{confirmed=true;closeWindow(nullptr);});close_=new PixelButton(f,s,U"",[this]{closeWindow(nullptr);});close_->iconSkin=&icons;close_->icon="close";close_->skinStyle="icon_button";for(auto w:{cancel_,clear_,close_})addChild(w);}
 int preferredWidth()const{return std::max({360,font_.measure(clear_->caption)+font_.measure(cancel_->caption)+32,font_.measure(text("timelapse.clear"))+38});}
 gfx::Size minimumDialogSize(int width)const override{const int w=std::max(preferredWidth(),width/uiScale);return {preferredWidth()*uiScale,DialogLayout::fit(DialogLayout::bodyTop+int(lines(w).size())*(UiSpacing::labelHeight+DialogLayout::gap)-DialogLayout::gap)*uiScale};}
 void onResize(ui::ResizeEvent& ev)override{setBoundsQuietly(ev.bounds());const auto r=bounds();layoutHeaderButton(close_);const int cw=font_.measure(clear_->caption)+16,bw=font_.measure(cancel_->caption)+16;clear_->setBounds({r.x2()-(6+cw)*uiScale,r.y+DialogLayout::footer(r.h/uiScale)*uiScale,cw*uiScale,textControlHeight*uiScale});cancel_->setBounds({clear_->bounds().x-(2+bw)*uiScale,clear_->bounds().y,bw*uiScale,textControlHeight*uiScale});}
 void paintDialogContents(ui::PaintEvent& ev)override{auto& g=*ev.graphics();UiPaintScale scale(g);const auto r=uiLogical(clientBounds());drawDialogTitle(font_,g,r,text("timelapse.clear"));int y=DialogLayout::bodyTop;for(const auto& line:lines(r.w)){font_.draw(g,line,DialogLayout::inset,y,skin_["text"]);y+=UiSpacing::labelHeight+DialogLayout::gap;}}
 bool onProcessMessage(ui::Message* msg)override{if(processDialogGeometry(msg))return true;if(msg->type()==ui::kKeyDownMessage&&static_cast<ui::KeyMessage*>(msg)->scancode()==ui::kKeyEsc){closeWindow(nullptr);return true;}return PixelPopupWindow::onProcessMessage(msg);}
};
class TimelapseDialog final:public PixelDialog {
 std::u32string text(const char* key)const{return timelapseMessage(const_cast<TimelapseDialog&>(*this),key);}
 friend struct TimelapsePreviewCheck;
 const PixelFont& font_;const Skin& skin_;const Skin& icons_;timelapse::Settings& settings_;timelapse::Reader read_;std::function<void()> changed_,clear_,export_;PixelSwitch *enabled_,*undo_;PixelDropdown* mode_;PixelButton *close_,*done_,*clearButton_,*exportButton_,*play_;PixelSlider* seek_;TimelapsePreview* preview_;ui::Timer timer_{16,this};ui::TooltipManager tips_;bool exportOpen_=false;std::future<timelapse::Image> loading_;std::string requested_,shown_;std::size_t frame_=0,start_=0;bool playing_=false;std::chrono::steady_clock::time_point started_;std::u32string error_,countText_;
 struct Cached {std::string id;timelapse::Image image;};std::list<Cached> cache_;std::uint64_t loadGeneration_=0,requestedGeneration_=0;std::size_t observedCount_=0;int observedFps_=0,observedSpeed_=0;std::string selectedId_,observedLast_;
 void stopPlayback(){playing_=false;play_->icon="playback-play";tips_.addTooltipFor(play_,utf8Text(text("timelapse.playPreview")));play_->invalidate();}
 void clearAccepted(){++loadGeneration_;cache_.clear();if(clear_)clear_();preview_->clear();shown_.clear();error_.clear();sync();}
 void requestClear(){stopPlayback();select(0);TimelapseClearDialog popup(font_,skin_,icons_,preferencesLanguage(*this));popup.setDisplay(display(),false);const auto size=popup.minimumDialogSize(0);const auto r=bounds();popup.setBounds({r.center().x-size.w/2,r.center().y-size.h/2,size.w,size.h});popup.openWindowInForeground();if(popup.confirmed)clearAccepted();requestFocus();}
 void select(std::size_t n){const auto next=settings_.snapshots.empty()?0:std::min(n,settings_.snapshots.size()-1);const auto id=settings_.snapshots.empty()?std::string{}:settings_.snapshots[next].id;if(next!=frame_||id!=selectedId_){++loadGeneration_;error_.clear();preview_->setError(U"");}frame_=next;selectedId_=id;seek_->value=int(frame_);seek_->invalidate();invalidate();}
 void toggle(){if(settings_.snapshots.size()<2)return;playing_=!playing_;if(playing_){if(frame_+1>=settings_.snapshots.size())select(0);start_=frame_;started_=std::chrono::steady_clock::now();}play_->icon=playing_?"playback-pause":"playback-play";tips_.addTooltipFor(play_,playing_?utf8Text(text("timelapse.pausePreview")):utf8Text(text("timelapse.playPreview")));play_->invalidate();}
 void tick(){
  if(exportOpen_)return;
  if(observedCount_!=settings_.snapshots.size()||observedFps_!=settings_.fps||observedSpeed_!=settings_.speed||observedLast_!=(settings_.snapshots.empty()?std::string{}:settings_.snapshots.back().id))sync();
  const auto selected=settings_.snapshots.empty()?std::string{}:settings_.snapshots[std::min(frame_,settings_.snapshots.size()-1)].id;
  if(selected!=selectedId_){selectedId_=selected;++loadGeneration_;error_.clear();preview_->setError(U"");}
  if(loading_.valid()&&loading_.wait_for(std::chrono::milliseconds(0))==std::future_status::ready){
   try{
    auto image=loading_.get();
    if(requestedGeneration_==loadGeneration_){
     cache_.remove_if([&](const auto& c){return c.id==requested_;});cache_.push_front({requested_,std::move(image)});while(cache_.size()>8)cache_.pop_back();
     if(frame_<settings_.snapshots.size()&&requested_==settings_.snapshots[frame_].id){preview_->show(cache_.front().image);shown_=requested_;error_.clear();}
    }
   }catch(const std::exception& e){if(requestedGeneration_==loadGeneration_){stopPlayback();shown_=requested_;error_=unicodeText(e.what());preview_->setError(error_);}}
   invalidate();
  }
  if(settings_.snapshots.empty()){stopPlayback();shown_.clear();error_.clear();preview_->clear();return;}
  if(playing_){const double elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started_).count();const auto next=start_+std::size_t(elapsed/timelapse::previewHoldMs(settings_));select(std::min(next,settings_.snapshots.size()-1));if(next>=settings_.snapshots.size())stopPlayback();}
  const auto next=std::min(frame_,settings_.snapshots.size()-1);if(next!=frame_)select(next);
  const auto& f=settings_.snapshots[frame_];
  if(shown_==f.id)return;
  auto cached=std::find_if(cache_.begin(),cache_.end(),[&](const auto& c){return c.id==f.id;});
  if(cached!=cache_.end()){preview_->show(cached->image);shown_=f.id;error_.clear();cache_.splice(cache_.begin(),cache_,cached);return;}
  if(!loading_.valid()){requested_=f.id;requestedGeneration_=loadGeneration_;auto frame=f;auto reader=read_;loading_=std::async(std::launch::async,[frame=std::move(frame),reader]{auto image=timelapse::decodeRecordingPng(reader(frame));if(image.width!=frame.width||image.height!=frame.height)throw std::runtime_error("Recording dimensions mismatch");return image;});}
 }
public:
 TimelapseDialog(const PixelFont& f,const Skin& s,const Skin& icons,timelapse::Settings& settings,timelapse::Reader reader,std::function<void()> changed,std::function<void()> clear,std::function<void()> exportAction,std::shared_ptr<PreferencesLanguage> language={}):PixelDialog(s,"",ui::PopupWindow::ClickBehavior::CloseOnClickInOtherWindow),font_(f),skin_(s),icons_(icons),settings_(settings),read_(std::move(reader)),changed_(std::move(changed)),clear_(std::move(clear)),export_(std::move(exportAction)){
  if(language)setProperty(language);setAutoRemap(false);setWantFocus(true);setEnterBehavior(ui::PopupWindow::EnterBehavior::DoNothingOnEnter);auto button=[&](std::u32string label,std::function<void()> cb){auto b=new PixelButton(f,s,std::move(label),std::move(cb));addChild(b);return b;};
  preview_=new TimelapsePreview(f,s);if(language)preview_->setProperty(language);addChild(preview_);play_=button(U"",[this]{toggle();});play_->iconSkin=&icons;play_->icon="playback-play";play_->skinStyle="icon_button";seek_=new PixelSlider(f,s);seek_->percentage=false;seek_->numberSuffix=U"";seek_->valueLabel=[this](int n){return settings_.snapshots.empty()?U"0 / 0":unicodeText(std::to_string(std::clamp(n,0,int(settings_.snapshots.size())-1)+1))+U" / "+unicodeText(std::to_string(settings_.snapshots.size()));};seek_->minimum=0;seek_->maximum=std::max(0,int(settings.snapshots.size())-1);seek_->changed=[this](int n){stopPlayback();select(std::size_t(n));};addChild(seek_);
  enabled_=new PixelSwitch(f,s,text("timelapse.recording"),settings.enabled,[this](bool v){settings_.enabled=v;if(changed_)changed_();});addChild(enabled_);undo_=new PixelSwitch(f,s,text("timelapse.recordUndoSteps"),settings.recordUndoSteps,[this](bool v){settings_.recordUndoSteps=v;if(changed_)changed_();});addChild(undo_);mode_=new PixelDropdown(f,s);mode_->setOptions({text("timelapse.recordingModeFull"),text("timelapse.recordingModeSmart")});mode_->setSelectedIndex(settings.mode==timelapse::Mode::Full?0:1);mode_->changed=[this](int i){settings_.mode=i?timelapse::Mode::Smart:timelapse::Mode::Full;if(changed_)changed_();};addChild(mode_);
  clearButton_=button(text("timelapse.clear"),[this]{requestClear();});clearButton_->iconSkin=&icons;clearButton_->icon="clearRecords";clearButton_->iconWithCaption=true;
  exportButton_=button(text("timelapse.exportVideo"),[this]{stopPlayback();if(export_)export_();});exportButton_->iconSkin=&icons;exportButton_->icon="export";exportButton_->iconWithCaption=true;done_=button(text("common.close"),[this]{closeWindow(nullptr);});close_=button(U"",[this]{closeWindow(nullptr);});close_->iconSkin=&icons;close_->icon="close";close_->skinStyle="icon_button";mode_->optionTooltips={utf8Text(text("timelapse.recordingModeFullHint")),utf8Text(text("timelapse.recordingModeSmartHint"))};
  tips_.addTooltipFor(undo_,utf8Text(text("timelapse.recordUndoStepsHint")));tips_.addTooltipFor(play_,utf8Text(text("timelapse.playPreview")));tips_.addTooltipFor(seek_,utf8Text(text("timelapse.previewPosition")));
  timer_.Tick.connect([this]{tick();});timer_.start();sync();
 }
 ~TimelapseDialog(){timer_.stop();if(loading_.valid())loading_.wait();}
 void sync(){countText_=unicodeText(ProjectInformationFormat().number(settings_.snapshots.size()));if(playing_)started_=std::chrono::steady_clock::now();observedCount_=settings_.snapshots.size();observedFps_=settings_.fps;observedSpeed_=settings_.speed;observedLast_=settings_.snapshots.empty()?std::string{}:settings_.snapshots.back().id;enabled_->setChecked(settings_.enabled);undo_->setChecked(settings_.recordUndoSteps);mode_->setSelectedIndex(settings_.mode==timelapse::Mode::Full?0:1);play_->setEnabled(settings_.snapshots.size()>1);clearButton_->setEnabled(!settings_.snapshots.empty());exportButton_->setEnabled(!settings_.snapshots.empty());seek_->maximum=std::max(0,int(settings_.snapshots.size())-1);seek_->setEnabled(!settings_.snapshots.empty());invalidate();}
 void setPreviewCheckerboard(const CheckerboardSettings& value){preview_->checkerboard=value;preview_->invalidate();}
 void setError(std::u32string value){error_=std::move(value);preview_->setError(error_);invalidate();}
 void beginExport(){stopPlayback();exportOpen_=true;++loadGeneration_;setVisible(false);}
 void finishExport(bool completed){exportOpen_=false;if(completed)closeWindow(nullptr);else{setVisible(true);requestFocus();invalidate();}}
 std::vector<std::u32string> storageLines(int w)const{return timelapseTextLines(font_,text("timelapse.storageHint"),w-2*DialogLayout::inset);}
 struct Layout {int previewHeight,controls,enabled,storage,mode,undo,summary;};
 Layout layout(int w,int h)const{
  const int storageHeight=int(storageLines(w).size())*(UiSpacing::labelHeight+DialogLayout::gap)-DialogLayout::gap;
  const int fixed=DialogLayout::bodyTop+DialogLayout::gap+textControlHeight+DialogLayout::group+textControlHeight+DialogLayout::gap+storageHeight+DialogLayout::group+textControlHeight+DialogLayout::gap+textControlHeight+DialogLayout::group+UiSpacing::labelHeight+DialogLayout::group+(h-DialogLayout::footer(h));
  Layout result{};result.previewHeight=std::clamp(h-fixed,80,260);result.controls=DialogLayout::bodyTop+result.previewHeight+DialogLayout::gap;result.enabled=result.controls+textControlHeight+DialogLayout::group;result.storage=result.enabled+textControlHeight+DialogLayout::gap;result.mode=result.storage+storageHeight+DialogLayout::group;result.undo=result.mode+textControlHeight+DialogLayout::gap;result.summary=result.undo+textControlHeight+DialogLayout::group;return result;
 }
 int preferredWidth()const{return std::max({420,font_.measure(clearButton_->caption)+30+font_.measure(done_->caption)+16+font_.measure(exportButton_->caption)+30+20,font_.measure(enabled_->caption)+36,font_.measure(undo_->caption)+36,font_.measure(text("timelapse.title"))+38,font_.measure(text("timelapse.recordingMode"))+24+std::max(font_.measure(text("timelapse.recordingModeFull")),font_.measure(text("timelapse.recordingModeSmart"))) });}
 gfx::Size minimumDialogSize(int physicalWidth)const override{const int w=std::max(preferredWidth(),physicalWidth/uiScale);const int h=420+std::max(0,int(storageLines(w).size())-3)*(UiSpacing::labelHeight+DialogLayout::gap);return {preferredWidth()*uiScale,h*uiScale};}
 void onResize(ui::ResizeEvent& ev)override{setBoundsQuietly(ev.bounds());const auto r=bounds();const int w=r.w/uiScale,h=r.h/uiScale;const auto rows=layout(w,h);auto place=[&](ui::Widget* c,gfx::Rect box){c->setBounds(uiPhysical(box).offset(r.origin()));};layoutHeaderButton(close_);place(preview_,{DialogLayout::inset,DialogLayout::bodyTop,w-2*DialogLayout::inset,rows.previewHeight});place(play_,{DialogLayout::inset,rows.controls+(textControlHeight-15)/2,15,15});place(seek_,{DialogLayout::inset+15+DialogLayout::gap,rows.controls,w-2*DialogLayout::inset-15-DialogLayout::gap,textControlHeight});place(enabled_,{DialogLayout::inset,rows.enabled,w-2*DialogLayout::inset,textControlHeight});const int labelWidth=font_.measure(text("timelapse.recordingMode"))+12;place(mode_,{labelWidth,rows.mode,w-labelWidth-6,textControlHeight});place(undo_,{DialogLayout::inset,rows.undo,w-2*DialogLayout::inset,textControlHeight});const int footer=DialogLayout::footer(h);place(clearButton_,{DialogLayout::inset,footer,std::max(86,font_.measure(clearButton_->caption)+30),textControlHeight});const int dw=font_.measure(done_->caption)+16,ew=font_.measure(exportButton_->caption)+30;place(done_,{w-6-ew-2-dw,footer,dw,textControlHeight});place(exportButton_,{w-6-ew,footer,ew,textControlHeight});}
 void paintDialogContents(ui::PaintEvent& ev)override{auto& g=*ev.graphics();UiPaintScale scale(g);const auto r=uiLogical(clientBounds());const auto rows=layout(r.w,r.h);drawDialogTitle(font_,g,r,text("timelapse.title"));int y=rows.storage;for(const auto& line:storageLines(r.w)){font_.draw(g,line,DialogLayout::inset,y,skin_["muted"]);y+=UiSpacing::labelHeight+DialogLayout::gap;}font_.draw(g,text("timelapse.recordingMode"),DialogLayout::inset,rows.mode+5,skin_["text"]);font_.draw(g,text("timelapse.capturedFrames")+U"  "+countText_,DialogLayout::inset,rows.summary,skin_["text"]);}
 bool onProcessMessage(ui::Message* msg)override{if(processDialogGeometry(msg))return true;if(msg->type()==ui::kKeyDownMessage&&static_cast<ui::KeyMessage*>(msg)->scancode()==ui::kKeyEsc){closeWindow(nullptr);return true;}return PixelPopupWindow::onProcessMessage(msg);}
};
}
