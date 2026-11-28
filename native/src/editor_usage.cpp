#include "editor.h"
#include "ui_frame_capture.h"
#include "ui/resize_event.h"
#include <sstream>
#include <iomanip>
#include <cmath>
#include "latest_task_queue.h"
#include "ui/property.h"
namespace moon::editor {
namespace {
struct UsageWrite {std::filesystem::path path;usage::Data data;};
void writeUsage(const UsageWrite& value){std::filesystem::create_directories(value.path.parent_path());const auto json=usage::encode(value.data);writeExportBytesAtomic(value.path,{json.begin(),json.end()});}
struct UsageWrites final:ui::Property {
 LatestTaskQueue<UsageWrite> queue{[](auto value){return std::async(std::launch::async,[value]{writeUsage(*value);});},[]{}};
 std::vector<LatestTaskQueue<UsageWrite>::Acknowledgement> acknowledgements;
 ui::Timer timer;std::function<void(const std::string&)> error;
 UsageWrites(ui::Widget* owner,std::function<void(const std::string&)> failure):ui::Property("moonsprite.usage-writes"),timer(16,owner),error(std::move(failure)){timer.Tick.connect([this]{poll(false);});}
 void poll(bool wait){if(wait)queue.waitIdle();else queue.poll();for(auto it=acknowledgements.begin();it!=acknowledgements.end();){if((*it)->wait_for(std::chrono::seconds(0))!=std::future_status::ready){++it;continue;}try{(*it)->get();}catch(const std::exception& e){if(error)error(e.what());}it=acknowledgements.erase(it);}if(!queue.busy())timer.stop();}
 void enqueue(UsageWrite value){poll(false);auto ack=queue.enqueue(std::make_shared<const UsageWrite>(std::move(value)));if(acknowledgements.empty()||acknowledgements.back()!=ack)acknowledgements.push_back(ack);timer.start();}
 ~UsageWrites(){timer.stop();error={};poll(true);}
};
struct UsageSaveProfile {
 std::filesystem::path path;std::uint64_t calls=0;double total=0,maximum=0;
 UsageSaveProfile(){if(const auto value=_wgetenv(L"MOONSPRITE_INTERACTION_PROFILE")){path=value;path+=L".usage-save.tsv";}}
 ~UsageSaveProfile(){if(path.empty())return;try{std::ofstream out(path);out<<"calls\ttotal_ms\tmax_ms\n"<<calls<<'\t'<<total<<'\t'<<maximum<<'\n';}catch(...){}}
};
UsageSaveProfile& usageSaveProfile(){static UsageSaveProfile value;return value;}
struct UsageSaveScope {UsageSaveProfile& profile=usageSaveProfile();std::chrono::steady_clock::time_point start;UsageSaveScope(){if(!profile.path.empty())start=std::chrono::steady_clock::now();}~UsageSaveScope(){if(!profile.path.empty()){const auto ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();++profile.calls;profile.total+=ms;profile.maximum=std::max(profile.maximum,ms);}}};
std::string usageNumber(double value){return usage::displayNumber(value);}
class UsageTrendFocus final:public ui::Widget {
 std::function<void(bool)> select_;
 struct RetainedFocus {int type;ui::Widget* from;ui::Widget* to;};
 std::vector<RetainedFocus> retainedFocus_;
public:
 void retainFocus(int type,ui::Widget* from,ui::Widget* to){retainedFocus_.push_back({type,from,to});}
 explicit UsageTrendFocus(std::function<void(bool)> select):ui::Widget(ui::kGenericWidget),select_(std::move(select)){setTransparent(true);setFocusStop(true);}
 void onPaint(ui::PaintEvent&)override{}
 bool onProcessMessage(ui::Message* msg)override{
  // Manager::setFocus queues these messages. Date-preserving relocation is
  // not a new user selection, even when delivered after summary update.
  if(msg->type()==ui::kFocusEnterMessage||msg->type()==ui::kFocusLeaveMessage){
   auto focus=static_cast<ui::FocusMessage*>(msg);
   if(focus->source()==ui::FocusMessage::Source::Other){
    const auto at=std::find_if(retainedFocus_.begin(),retainedFocus_.end(),[&](const RetainedFocus& retained){return retained.type==msg->type()&&retained.from==focus->oldFocus()&&retained.to==focus->newFocus();});
    if(at!=retainedFocus_.end()){retainedFocus_.erase(at);return true;}
   }
  }
  if(msg->type()==ui::kFocusEnterMessage||msg->type()==ui::kMouseEnterMessage){select_(true);return true;}
  if(msg->type()==ui::kFocusLeaveMessage||msg->type()==ui::kMouseLeaveMessage){select_(false);return true;}
  if(msg->type()==ui::kMouseDownMessage&&static_cast<ui::MouseMessage*>(msg)->left()){requestFocus();select_(true);return true;}
  return ui::Widget::onProcessMessage(msg);
 }
};
class UsageDialog final:public PixelDialog {
 const PixelFont& font_;const Skin& skin_;usage::Summary summary_;std::function<void()> export_,reset_;PixelButton *close_,*done_,*exportButton_,*resetButton_;std::u32string error_;bool confirm_=false;std::optional<std::string> activeDaily_,activeWeekly_;
 std::vector<UsageTrendFocus*> dailyFocus_,weeklyFocus_;
 std::u32string message(const char* key)const{return preferenceMessage(const_cast<UsageDialog&>(*this),unicodeText(key));}
 std::u32string parameter(const char* key,const char32_t* name,double value)const{auto text=message(key);const auto token=std::u32string(U"{")+name+U"}";if(auto at=text.find(token);at!=std::u32string::npos)text.replace(at,token.size(),unicodeText(usageNumber(value)));return text;}
 std::u32string duration(double ms)const{const auto minutes=std::floor(ms/60000),hours=std::floor(minutes/60);if(hours>0){auto text=parameter("usageStats.hoursMinutes",U"hours",hours);if(auto at=text.find(U"{minutes}");at!=std::u32string::npos)text.replace(at,9,unicodeText(usageNumber(std::fmod(minutes,60))));return text;}return parameter(minutes>0?"usageStats.minutes":"usageStats.seconds",U"count",minutes>0?minutes:std::floor(ms/1000));}
 int buttonWidth(const PixelButton* button)const{return std::max(55,font_.measure(button->caption)+(button->icon.empty()?16:32));}
 double trendMaximum(const std::vector<usage::Period>& periods)const{double maximum=3600000;for(const auto& period:periods)maximum=std::max(maximum,period.usageMs);const double quantum=maximum>3600000?3600000:60000;return std::ceil(maximum/quantum)*quantum;}
 int trendLeft()const{int width=0;for(const auto* periods:{&summary_.dailyTrend,&summary_.weeklyTrend}){const double maximum=trendMaximum(*periods);for(double value:{maximum,maximum/2,0.})width=std::max(width,font_.measure(parameter("usageStats.hours",U"count",std::round(value/3600000*10)/10)));}return 8+width+6;}

 std::string periodLabel(const std::string& key,bool weekly)const{if(!weekly)return key;int year=0,month=0,day=0;if(std::sscanf(key.c_str(),"%d-%d-%d",&year,&month,&day)!=3)return key;return key+u8" — "+usage::shiftedDateKey(usage::localTime(year,month,day),6);}
 void chart(ui::Graphics& g,const std::vector<usage::Period>& periods,int y,int width,bool weekly){
  if(periods.empty())return;const auto& selected=weekly?activeWeekly_:activeDaily_;int active=int(periods.size())-1;
  if(selected)for(int i=0;i<int(periods.size());++i)if(periods[i].key==*selected){active=i;break;}
  const auto& item=periods[active];const auto heading=message(weekly?"usageStats.last12Weeks":"usageStats.last30Days");font_.draw(g,heading,8,y,skin_["text"]);font_.draw(g,unicodeText(periodLabel(item.key,weekly))+U"  "+duration(item.usageMs),14+font_.measure(heading),y,skin_["muted"]);
  const double maximum=trendMaximum(periods);
  for(int i=0;i<3;++i){const double value=i==0?maximum:i==1?maximum/2:0;const auto label=parameter("usageStats.hours",U"count",std::round(value/3600000*10)/10);font_.draw(g,label,8,y+14+i*19,skin_["muted"]);}
  const int left=trendLeft(),plotWidth=std::max(1,width-left-8);bool any=false;for(int i=0;i<int(periods.size());++i){const int x=left+i*plotWidth/int(periods.size()),next=left+(i+1)*plotWidth/int(periods.size());const double value=periods[i].usageMs;if(value>0){any=true;const double ratio=value/maximum;const int h=std::isfinite(ratio)?std::clamp(int(std::round(38*ratio)),2,38):0;if(h)g.fillRect(skin_[i==active?"text":"muted"],{x,y+52-h,std::max(1,next-x-2),h});}
   if(i==0||i==int(periods.size())-1||(i%(weekly?3:7)==0&&i<int(periods.size())-2)){auto key=periods[i].key.size()>5?periods[i].key.substr(5):periods[i].key;std::replace(key.begin(),key.end(),'-','/');const auto text=unicodeText(key);font_.draw(g,text,std::min(x,width-8-font_.measure(text)),y+55,skin_["muted"]);}}
  if(!any)font_.draw(g,message("usageStats.emptyPeriod"),left,y+24,skin_["muted"]);
 }

public:
 UsageDialog(const PixelFont& f,const Skin& s,const Skin& icons,usage::Summary summary,std::function<void()> ex,std::function<void()> reset,std::shared_ptr<PreferencesLanguage> language):PixelDialog(s,"",ui::PopupWindow::ClickBehavior::CloseOnClickInOtherWindow),font_(f),skin_(s),summary_(std::move(summary)),export_(std::move(ex)),reset_(std::move(reset)){
  if(language)setProperty(language);setAutoRemap(false);setWantFocus(true);setEnterBehavior(ui::PopupWindow::EnterBehavior::DoNothingOnEnter);auto button=[&](std::u32string title,std::function<void()> action){auto b=new PixelButton(f,s,std::move(title),std::move(action));addChild(b);return b;};close_=button(U"",[this]{closeWindow(nullptr);});close_->iconSkin=&icons;close_->icon="close";close_->skinStyle="icon_button";done_=button(message("common.close"),[this]{if(confirm_){confirm_=false;syncTrendFocus();invalidate();}else closeWindow(nullptr);});exportButton_=button(message("usageStats.exportJson"),[this]{if(!confirm_&&export_)export_();});exportButton_->iconSkin=&icons;exportButton_->icon="export";exportButton_->iconWithCaption=true;resetButton_=button(message("usageStats.resetAll"),[this]{if(confirm_){if(reset_)reset_();confirm_=false;}else confirm_=true;syncTrendFocus();invalidate();});resetButton_->iconSkin=&icons;resetButton_->icon="restore";resetButton_->iconWithCaption=true;
  for(int kind=0;kind<2;++kind){auto& controls=kind?weeklyFocus_:dailyFocus_;const int count=kind?12:30;for(int i=0;i<count;++i){auto bar=new UsageTrendFocus([this,kind,i](bool selected){auto& active=kind?activeWeekly_:activeDaily_;const auto& periods=kind?summary_.weeklyTrend:summary_.dailyTrend;if(selected&&i<int(periods.size()))active=periods[i].key;else active.reset();invalidate();});addChild(bar);controls.push_back(bar);}}
  for(auto control:{exportButton_,resetButton_,done_}){removeChild(control);addChild(control);}

 }
 void setError(std::u32string e){error_=std::move(e);invalidate();}
 void syncTrendFocus(){done_->caption=message(confirm_?"common.cancel":"common.close");resetButton_->caption=message(confirm_?"common.reset":"usageStats.resetAll");exportButton_->setEnabled(!confirm_);for(auto bar:dailyFocus_)bar->setVisible(!confirm_);for(auto bar:weeklyFocus_)bar->setVisible(!confirm_);}
 void update(usage::Summary value){
  const int previous=trendLeft();
  std::array<std::optional<std::string>,2> focused;
  for(int kind=0;kind<2;++kind){const auto& controls=kind?weeklyFocus_:dailyFocus_;const auto& periods=kind?summary_.weeklyTrend:summary_.dailyTrend;
   for(std::size_t i=0;i<controls.size()&&i<periods.size();++i)if(controls[i]->hasFocus())focused[kind]=periods[i].key;
  }
  summary_=std::move(value);
  // Legacy keyed buttons retain focus on their date as the window rolls.
  for(int kind=0;kind<2;++kind)if(focused[kind]){
   const auto selected=kind?activeWeekly_:activeDaily_;auto& controls=kind?weeklyFocus_:dailyFocus_;const auto& periods=kind?summary_.weeklyTrend:summary_.dailyTrend;
   UsageTrendFocus* target=nullptr;for(std::size_t i=0;i<controls.size()&&i<periods.size();++i)if(periods[i].key==*focused[kind]){target=controls[i];break;}
   if(target){if(!target->hasFocus()){
    for(auto control:controls)if(control->hasFocus()){
     control->retainFocus(ui::kFocusLeaveMessage,control,target);
     target->retainFocus(ui::kFocusEnterMessage,control,target);
    }
    target->requestFocus();
   }}
   else for(auto control:controls)if(control->hasFocus()){control->retainFocus(ui::kFocusLeaveMessage,control,nullptr);control->releaseFocus();}
   (kind?activeWeekly_:activeDaily_)=selected;
  }
  if(previous!=trendLeft())layoutTrendFocus();invalidate();
 }
 gfx::Size minimumDialogSize(int)const override{int label=0;for(const auto* key:{"usageStats.drawingTime","usageStats.totalTime","usageStats.launches","usageStats.streak","usageStats.totalDays","usageStats.averageSession","usageStats.newProjects","usageStats.saves","usageStats.strokes","usageStats.longestSession","usageStats.last7Days","usageStats.last30Days"})label=std::max(label,font_.measure(message(key)));return {std::max({460,(label+6)*3+24,buttonWidth(exportButton_)+buttonWidth(resetButton_)+buttonWidth(done_)+22,font_.measure(message("usageStats.privacy"))+16})*uiScale,400*uiScale};}
 void onResize(ui::ResizeEvent& ev)override{setBoundsQuietly(ev.bounds());const auto r=bounds();const int w=r.w/uiScale,h=r.h/uiScale;auto place=[&](ui::Widget* c,gfx::Rect b){c->setBounds(uiPhysical(b).offset(r.origin()));};layoutHeaderButton(close_);const int ew=buttonWidth(exportButton_),rw=buttonWidth(resetButton_),dw=buttonWidth(done_);place(exportButton_,{6,DialogLayout::footer(h),ew,textControlHeight});place(resetButton_,{8+ew,DialogLayout::footer(h),rw,textControlHeight});place(done_,{w-6-dw,DialogLayout::footer(h),dw,textControlHeight});layoutTrendFocus();}
 void layoutTrendFocus(){const auto r=bounds();const int w=r.w/uiScale;for(int kind=0;kind<2;++kind){auto& controls=kind?weeklyFocus_:dailyFocus_;const int left=trendLeft(),plot=std::max(1,w-left-8),count=int(controls.size()),top=DialogLayout::bodyTop+(kind?242:170)+14;for(int i=0;i<count;++i)controls[i]->setBounds(uiPhysical({left+i*plot/count,top,(i+1)*plot/count-i*plot/count,38}).offset(r.origin()));}}
 void paintDialogContents(ui::PaintEvent& ev)override{auto& g=*ev.graphics();UiPaintScale scale(g);const auto r=uiLogical(clientBounds());drawDialogTitle(font_,g,r,message(confirm_?"usageStats.resetTitle":"usageStats.title"));if(confirm_){font_.draw(g,message("usageStats.resetConfirm"),8,65,skin_["text"]);font_.draw(g,message("usageStats.resetDetail"),8,85,skin_["muted"]);return;}const auto& s=summary_;const auto& d=s.data;font_.draw(g,message(d.enabled?"common.enabled":"common.disabled"),8,DialogLayout::bodyTop,skin_["text"]);font_.draw(g,message("usageStats.privacy"),8,DialogLayout::bodyTop+14,skin_["muted"]);const std::vector<std::pair<std::u32string,std::u32string>> cards{{message("usageStats.drawingTime"),duration(d.drawingTimeMs)},{message("usageStats.totalTime"),duration(d.totalUsageMs)},{message("usageStats.launches"),unicodeText(usageNumber(d.launchCount))},{message("usageStats.streak"),parameter("usageStats.days",U"count",double(s.consecutiveUsageDays))},{message("usageStats.totalDays"),parameter("usageStats.days",U"count",double(s.totalUsageDays))},{message("usageStats.averageSession"),duration(s.averageSessionMs)},{message("usageStats.newProjects"),unicodeText(usageNumber(d.newProjectCount))},{message("usageStats.saves"),unicodeText(usageNumber(d.saveCount))},{message("usageStats.strokes"),unicodeText(usageNumber(d.drawingStrokeCount))},{message("usageStats.longestSession"),duration(d.longestSessionMs)},{message("usageStats.last7Days"),duration(s.last7DaysMs)},{message("usageStats.last30Days"),duration(s.last30DaysMs)}};const int cw=(r.w-20)/3;for(int i=0;i<int(cards.size());++i){const int x=8+(i%3)*(cw+2),y=DialogLayout::bodyTop+34+(i/3)*33;g.fillRect(skin_["panel"],{x,y,cw,30});font_.draw(g,cards[i].first,x+3,y+3,skin_["muted"]);font_.draw(g,cards[i].second,x+3,y+16,skin_["text"]);}chart(g,s.dailyTrend,DialogLayout::bodyTop+170,r.w,false);chart(g,s.weeklyTrend,DialogLayout::bodyTop+242,r.w,true);if(!error_.empty())font_.draw(g,error_,8,DialogLayout::footer(r.h)-13,skin_["text"]);}
 bool onProcessMessage(ui::Message* msg)override{if(processDialogGeometry(msg))return true;if(msg->type()==ui::kKeyDownMessage&&static_cast<ui::KeyMessage*>(msg)->scancode()==ui::kKeyEsc){if(confirm_){confirm_=false;syncTrendFocus();invalidate();}else closeWindow(nullptr);return true;}return PixelPopupWindow::onProcessMessage(msg);}

};
}
void Editor::initializeUsageStatistics(bool testing){initializeRecentColors(testing);usageStatisticsEphemeral_=testing;std::string source;if(!testing)try{const auto path=palettePreferencePath().parent_path()/"usage-statistics.json";if(std::filesystem::exists(path)){if(std::filesystem::file_size(path)>4*1024*1024)throw std::runtime_error("Usage statistics too large");std::ifstream in(path,std::ios::binary);source.assign(std::istreambuf_iterator<char>(in),{});if(in.bad())throw std::runtime_error("Usage statistics read");}}catch(const std::exception& e){usageStatisticsEphemeral_=true;status_=U"使用统计读取失败："+unicodeText(e.what());}usageStatistics_.initialize(source);runtimePreferences_.set("general.preferences.usageStatisticsEnabled",usageStatistics_.data().enabled?"true":"false");menuCommands_.bind("usageStatistics",{[this]{showUsageStatistics();},[this]{return pending_==Pending::None;},{}});persistUsageStatistics();}
void Editor::persistUsageStatistics(){
 const auto testRoot=smoke_?_wgetenv(L"MOONSPRITE_USAGE_SAVE_TEST_ROOT"):nullptr;
 if((usageStatisticsEphemeral_&&!testRoot)||!usageStatistics_.initialized()||!usageStatistics_.dirty())return;
 UsageSaveScope scope;
 try{const auto path=(testRoot?std::filesystem::path(testRoot):palettePreferencePath().parent_path())/"usage-statistics.json";
 if(_wgetenv(L"MOONSPRITE_USAGE_SAVE_SYNC_REFERENCE"))writeUsage({path,usageStatistics_.data()});
 else{auto writes=std::dynamic_pointer_cast<UsageWrites>(getProperty("moonsprite.usage-writes"));if(!writes){writes=std::make_shared<UsageWrites>(this,[this](const std::string& message){status_=U"使用统计保存失败："+unicodeText(message);invalidateRect(statusBounds());});setProperty(writes);}writes->enqueue({path,usageStatistics_.data()});}
 // The immutable queued snapshot owns these changes; later events remain dirty.
 usageStatistics_.persisted();
 }catch(const std::exception& e){usageStatistics_.persisted();status_=U"使用统计保存失败："+unicodeText(e.what());}
}
void Editor::usageStatisticsTick(){if(usageStatistics_.initialized()&&usageStatistics_.tick())persistUsageStatistics();}
void Editor::setUsageStatisticsEnabled(bool enabled){usageStatistics_.setEnabled(enabled);runtimePreferences_.set("general.preferences.usageStatisticsEnabled",enabled?"true":"false");persistUsageStatistics();}
void Editor::showUsageStatistics(bool verify){if(pending_!=Pending::None)return;UsageDialog* active=nullptr;UsageDialog popup(font_,skin_,toolIcons_,usageStatistics_.snapshot(),[this,&active]{wchar_t filename[32768]{};const auto suggested=std::filesystem::u8path("moonsprite-usage-statistics-"+usage::isoTime(usage::now()).substr(0,10)+".json").wstring();std::copy(suggested.begin(),suggested.end(),filename);OPENFILENAMEW d{};d.lStructSize=sizeof(d);d.hwndOwner=GetActiveWindow();d.lpstrFile=filename;d.nMaxFile=32768;d.lpstrFilter=L"JSON\0*.json\0\0";d.lpstrDefExt=L"json";d.Flags=OFN_EXPLORER|OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|OFN_OVERWRITEPROMPT;if(!GetSaveFileNameW(&d))return;try{const auto json=usage::encode(usageStatistics_.snapshot().data);writeExportBytesAtomic(filename,std::vector<std::uint8_t>(json.begin(),json.end()));playExportSuccessSound();status_=preferenceMessage(*this,U"usageStats.exported");if(active)active->setError({});}catch(const std::exception& e){status_=U"统计导出失败："+unicodeText(e.what());if(active)active->setError(status_);}},[this,&active]{usageStatistics_.reset();persistUsageStatistics();if(active)active->update(usageStatistics_.snapshot());},preferencesLanguage(*this));active=&popup;popup.setDisplay(display(),false);const auto r=bounds();const auto minimum=popup.minimumDialogSize(uiScale);const int width=std::max(500*uiScale,minimum.w),height=std::max(420*uiScale,minimum.h);popup.setBounds({r.center().x-width/2,r.center().y-height/2,width,height});ui::Timer live(1000,&popup);live.Tick.connect([&]{popup.update(usageStatistics_.snapshot());});live.start();ui::Timer timer(150,&popup);if(verify){timer.Tick.connect([&]{timer.stop();writeSmokeFrame(popup.display()->nativeSurface().get(),assets_.parent_path()/"usage-statistics-smoke.bmp");popup.closeWindow(nullptr);});timer.start();}popup.openWindowInForeground();live.stop();timer.stop();requestFocus();refresh();}
void Editor::smokeUsageStatistics(){smoke_=true;if(!usageStatisticsEphemeral_||!menuCommands_.connected("usageStatistics"))throw std::runtime_error("Usage menu/isolation");const auto testRoot=_wgetenv(L"MOONSPRITE_USAGE_SAVE_TEST_ROOT");setUsageStatisticsEnabled(false);const auto count=usageStatistics_.data().saveCount;usageStatistics_.recordEvent("save");if(usageStatistics_.data().saveCount!=count)throw std::runtime_error("Usage disabled event");setUsageStatisticsEnabled(true);usageStatistics_.recordEvent("save");if(usageStatistics_.data().saveCount!=count+1)throw std::runtime_error("Usage enabled event");const auto json=usage::encode(usageStatistics_.snapshot().data);const auto path=assets_.parent_path()/"usage-statistics-test-owned.json";writeExportBytesAtomic(path,std::vector<std::uint8_t>(json.begin(),json.end()));std::ifstream in(path,std::ios::binary);const std::string saved((std::istreambuf_iterator<char>(in)),{});if(usage::parse(saved).saveCount!=count+1)throw std::runtime_error("Usage disk roundtrip");usageStatistics_.reset();replaceDocumentForSmoke(Document(8,8));documentOpen_=true;homeOpen_=false;currentTools().selectionTool=currentTools().shapeTool=currentTools().gradientTool=currentTools().fillTool=currentTools().handTool=currentTools().eraser=currentTools().zoomTool=currentTools().eyedropperTool=false;ink_=0xff123456;fitCanvas();refresh();requestFocus();const auto point=canvasViewport().center();const auto strokes=usageStatistics_.data().drawingStrokeCount;for(auto type:{ui::kMouseDownMessage,ui::kMouseUpMessage}){ui::MouseMessage mouse(type,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,point);mouse.setDisplay(display());onProcessMessage(&mouse);}if(usageStatistics_.data().drawingStrokeCount!=strokes+1||!currentDocument().canUndo())throw std::runtime_error("Usage actual committed brush collection");const auto time=usageStatistics_.data().drawingTimeMs;if(!time)throw std::runtime_error("Usage committed brush duration");currentDocument().undo();if(usageStatistics_.data().drawingStrokeCount!=strokes+1)throw std::runtime_error("Usage undo changed cumulative activity");
 if(testRoot){const auto root=std::filesystem::path(testRoot);std::filesystem::create_directories(root);const auto firstCount=usageStatistics_.data().saveCount;for(int i=0;i<40;++i){usageStatistics_.recordEvent("save");persistUsageStatistics();}const auto expected=usage::encode(usageStatistics_.data());if(auto writes=std::dynamic_pointer_cast<UsageWrites>(getProperty("moonsprite.usage-writes")))writes->poll(true);std::ifstream in(root/"usage-statistics.json",std::ios::binary);const std::string saved((std::istreambuf_iterator<char>(in)),{});if(saved!=expected||usage::parse(saved).saveCount!=firstCount+40)throw std::runtime_error("Usage async persistence lost the latest snapshot");
 const auto blocked=root/"blocked";writeExportBytesAtomic(blocked,{1});int errors=0;{UsageWrites writes(this,[&](const std::string&){++errors;});writes.enqueue({blocked/"usage-statistics.json",usageStatistics_.data()});writes.poll(true);if(errors!=1)throw std::runtime_error("Usage write failure did not notify");writes.enqueue({root/"recovered.json",usageStatistics_.data()});writes.poll(true);std::ifstream recovered(root/"recovered.json",std::ios::binary);if(std::string(std::istreambuf_iterator<char>(recovered),{})!=expected)throw std::runtime_error("Usage write queue did not recover");}
 {UsageWrites writes(this,{});auto final=usageStatistics_.data();for(int i=0;i<40;++i){final.saveCount=firstCount+i;writes.enqueue({root/"closed.json",final});}}
 std::ifstream closed(root/"closed.json",std::ios::binary);if(usage::parse(std::string(std::istreambuf_iterator<char>(closed),{})).saveCount!=firstCount+39)throw std::runtime_error("Usage writer destructor did not flush latest value");
 // Exercise the Editor failure policy too: the queue itself recovering does
 // not prove the owner will permit another enqueue after an error callback.
 {
  struct Restore {bool& ephemeral;bool original;std::wstring root;~Restore(){ephemeral=original;_wputenv_s(L"MOONSPRITE_USAGE_SAVE_TEST_ROOT",root.c_str());}} restore{usageStatisticsEphemeral_,usageStatisticsEphemeral_,root.wstring()};
  usageStatisticsEphemeral_=false;
  if(_wputenv_s(L"MOONSPRITE_USAGE_SAVE_TEST_ROOT",blocked.c_str()))throw std::runtime_error("Usage test destination setup");
  usageStatistics_.recordEvent("save");persistUsageStatistics();
  if(auto writes=std::dynamic_pointer_cast<UsageWrites>(getProperty("moonsprite.usage-writes")))writes->poll(true);
  if(usageStatisticsEphemeral_)throw std::runtime_error("Usage write failure permanently disabled persistence");
  if(usageStatistics_.dirty())throw std::runtime_error("Usage failed write would retry every UI tick");
  if(_wputenv_s(L"MOONSPRITE_USAGE_SAVE_TEST_ROOT",restore.root.c_str()))throw std::runtime_error("Usage test destination restore");
  usageStatistics_.recordEvent("save");persistUsageStatistics();
  if(auto writes=std::dynamic_pointer_cast<UsageWrites>(getProperty("moonsprite.usage-writes")))writes->poll(true);
  std::ifstream retried(root/"usage-statistics.json",std::ios::binary);
  if(std::string(std::istreambuf_iterator<char>(retried),{})!=usage::encode(usageStatistics_.data()))throw std::runtime_error("Usage Editor write did not recover");
 }
 std::filesystem::create_directories("build/test-tmp");std::ofstream("build/test-tmp/usage-write-queue.txt")<<"latest_snapshot=pass\nlatest_queue_recovery=pass\ndestructor_flush=pass\n";}
 showUsageStatistics(true);}
}
