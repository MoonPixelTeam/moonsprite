#pragma once
#include "timelapse_dialog.h"
namespace moon {
// Controlled completions exercise the real dialog without disk or timing races.
struct TimelapsePreviewCheck {
 static bool shown(const TimelapseDialog& dialog,const std::string& id){return dialog.shown_==id&&dialog.error_.empty();}
 static void inspectVisible(TimelapseDialog& dialog){
  const auto original=dialog.bounds();
  for(int height:{420,525}){
   dialog.setBounds({original.x,original.y,420*uiScale,height*uiScale});const auto rows=dialog.layout(420,height);
   if(dialog.seek_->valueLabel(0)!=(dialog.settings_.snapshots.empty()?U"0 / 0":U"1 / "+unicodeText(std::to_string(dialog.settings_.snapshots.size())))||dialog.seek_->percentage||dialog.seek_->bounds().h!=textControlHeight*uiScale||dialog.preview_->bounds().y2()>dialog.play_->bounds().y||dialog.undo_->bounds().y2()>(dialog.bounds().y+rows.summary*uiScale)||rows.summary+UiSpacing::labelHeight+DialogLayout::group>DialogLayout::footer(height)||dialog.mode_->optionTooltips.size()!=2||dialog.tips_.getTooltipFor(dialog.undo_).empty()||dialog.exportButton_->icon!="export")throw std::runtime_error("Recording preview fields/labels/layout/tooltips incomplete");
   for(const auto& line:dialog.storageLines(420))if(dialog.font_.measure(line)>408)throw std::runtime_error("Recording storage hint overflows");
  }
  dialog.setBounds(original);
 }
 static void language(ui::Widget& owner,const PixelFont& font,const Skin& skin,const Skin& icons,std::shared_ptr<PreferencesLanguage> language){
  if(!language||language->text.count(U"timelapse.storageHint")==0)throw std::runtime_error("Recording language catalog missing");
  timelapse::Settings settings;int changed=0;
  TimelapseDialog dialog(font,skin,icons,settings,[](const auto&){return timelapse::Bytes{};},[&]{++changed;},[]{},[]{},language);
  dialog.timer_.stop();dialog.setDisplay(owner.display(),false);auto size=dialog.minimumDialogSize(0);const auto origin=owner.bounds().origin();dialog.setBounds({origin.x,origin.y,size.w,size.h});
  for(const int height:{size.h,std::max(size.h,525*uiScale)}){
   dialog.setBounds({origin.x,origin.y,size.w,height});const int w=size.w/uiScale,h=height/uiScale;const auto rows=dialog.layout(w,h);
   if(dialog.enabled_->caption!=preferenceMessage(dialog,U"timelapse.recording")||dialog.preview_->text("timelapse.previewUnavailable")!=preferenceMessage(dialog,U"timelapse.previewUnavailable")||dialog.exportButton_->caption!=preferenceMessage(dialog,U"timelapse.exportVideo"))throw std::runtime_error("Recording translated labels missing");
   if(!dialog.clearButton_->bounds().createIntersection(dialog.done_->bounds()).isEmpty()||!dialog.done_->bounds().createIntersection(dialog.exportButton_->bounds()).isEmpty()||rows.summary+UiSpacing::labelHeight+DialogLayout::group>DialogLayout::footer(h))throw std::runtime_error("Recording localized footer overlap");
   for(auto control:{dialog.enabled_,dialog.undo_})if(control->bounds().w/uiScale<font.measure(control->caption)+30)throw std::runtime_error("Recording translated switch clipped");
   for(const auto& line:dialog.storageLines(w))if(font.measure(line)>w-12)throw std::runtime_error("Recording translated paragraph clipped");
  }
  dialog.setBounds({origin.x,origin.y,size.w,size.h});ui::Timer close(20,&dialog);close.Tick.connect([&]{close.stop();dialog.done_->Click();});close.start();dialog.openWindowInForeground();
  if(changed||!settings.snapshots.empty())throw std::runtime_error("Recording language close mutated settings");
  TimelapseClearDialog question(font,skin,icons,language);question.setDisplay(owner.display(),false);size=question.minimumDialogSize(0);question.setBounds({origin.x,origin.y,size.w,size.h});
  if(question.clear_->caption!=preferenceMessage(question,U"timelapse.confirmClear")||question.clear_->bounds().w/uiScale<font.measure(question.clear_->caption)+12||question.cancel_->bounds().w/uiScale<font.measure(question.cancel_->caption)+12||!question.clear_->bounds().createIntersection(question.cancel_->bounds()).isEmpty())throw std::runtime_error("Recording translated clear confirmation clipped");
  ui::Timer cancel(20,&question);cancel.Tick.connect([&]{cancel.stop();question.cancel_->Click();});cancel.start();question.openWindowInForeground();if(question.confirmed)throw std::runtime_error("Recording translated cancel accepted clear");
 }
 static void run(const PixelFont& font,const Skin& skin,const Skin& icons){
  auto check=[](bool ok){if(!ok)throw std::runtime_error("Timelapse preview stale-result/playback regression");};
  timelapse::Settings settings;settings.fps=1;settings.speed=1;
  for(const auto id:{"preview-first","preview-second","preview-third"}){timelapse::Frame frame;frame.id=id;frame.width=frame.height=1;settings.snapshots.push_back(frame);}
  const timelapse::Image image{1,1,{0xff123456}};
  bool exported=false;int settingsChanges=0;
  TimelapseDialog dialog(font,skin,icons,settings,[](const auto&){throw std::runtime_error("Unexpected preview disk read");return timelapse::Bytes{};},[&]{++settingsChanges;},[&]{settings.snapshots.clear();},[&]{exported=true;});
  dialog.timer_.stop();
  CheckerboardSettings checker;checker.light=gfx::rgba(12,34,56);checker.dark=gfx::rgba(78,90,12);dialog.setPreviewCheckerboard(checker);
  check(dialog.preview_->checkerboard.light==checker.light&&dialog.preview_->checkerboard.dark==checker.dark);
  check(dialog.seek_->valueLabel(1)==U"2 / 3"&&!dialog.seek_->percentage);dialog.enabled_->Click();dialog.undo_->Click();dialog.mode_->setSelectedIndex(0,true);check(settingsChanges==3&&settings.enabled&&settings.recordUndoSteps&&settings.mode==timelapse::Mode::Full);
  dialog.preview_->show(image);dialog.preview_->renderCanvas();check(dialog.preview_->canvas_->width()==480&&dialog.preview_->canvas_->height()==270&&dialog.preview_->canvas_->getPixel(0,0)==checker.light&&dialog.preview_->canvas_->getPixel(8,0)==checker.dark&&dialog.preview_->canvas_->getPixel(104,135)!=gfx::rgba(0x56,0x34,0x12)&&dialog.preview_->canvas_->getPixel(105,135)==gfx::rgba(0x56,0x34,0x12));
  dialog.preview_->show({1,1,{0}});dialog.preview_->renderCanvas();check(dialog.preview_->canvas_->getPixel(240,135)==(((240/8+135/8)%2)?checker.dark:checker.light));dialog.preview_->clear();

  dialog.cache_.push_front({"preview-second",image});
  // Seek to a cached frame while an old read is still outstanding.
  std::promise<timelapse::Image> old;dialog.loading_=old.get_future();dialog.requested_="preview-first";dialog.requestedGeneration_=dialog.loadGeneration_;
  dialog.select(1);dialog.tick();check(dialog.shown_=="preview-second"&&dialog.seek_->value==1);
  dialog.toggle();check(dialog.playing_&&dialog.play_->icon=="playback-pause");
  old.set_exception(std::make_exception_ptr(std::runtime_error("Old missing recording")));dialog.tick();
  check(dialog.playing_&&dialog.error_.empty()&&dialog.shown_=="preview-second"&&dialog.play_->icon=="playback-pause");
  dialog.stopPlayback();
  // A stale successful decode is canceled too, without repopulating its cache.
  std::promise<timelapse::Image> success;dialog.loading_=success.get_future();dialog.requested_="preview-first";dialog.requestedGeneration_=dialog.loadGeneration_-1;
  success.set_value(image);dialog.tick();check(dialog.cache_.size()==1&&dialog.cache_.front().id=="preview-second");
  // An error for the selected frame stops playback and restores the play icon.
  std::promise<timelapse::Image> current;dialog.loading_=current.get_future();dialog.requested_="preview-second";dialog.requestedGeneration_=dialog.loadGeneration_;
  dialog.toggle();current.set_exception(std::make_exception_ptr(std::runtime_error("Current missing recording")));dialog.tick();
  check(!dialog.playing_&&dialog.play_->icon=="playback-play"&&dialog.error_==U"Current missing recording");
  dialog.cache_.push_front({"preview-first",image});dialog.select(0);dialog.tick();
  check(dialog.error_.empty()&&dialog.shown_=="preview-first");
  dialog.toggle();dialog.exportButton_->Click();check(exported&&!dialog.playing_&&dialog.play_->icon=="playback-play");
  dialog.toggle();dialog.error_=U"Previous error";dialog.stopPlayback();dialog.select(0);dialog.clearAccepted();dialog.tick();
  check(dialog.seek_->valueLabel(0)==U"0 / 0");
  check(settings.snapshots.empty()&&dialog.cache_.empty()&&dialog.shown_.empty()&&dialog.error_.empty()&&!dialog.playing_&&dialog.play_->icon=="playback-play"&&!dialog.play_->isEnabled());
  // Pending capture publications remain visible without a persistence barrier.
  timelapse::Frame added;added.id="late-preview";added.width=added.height=1;settings.snapshots.push_back(added);dialog.cache_.push_front({added.id,image});dialog.tick();
  check(dialog.shown_==added.id&&dialog.exportButton_->isEnabled()&&dialog.clearButton_->isEnabled()&&dialog.seek_->isEnabled()&&!dialog.play_->isEnabled());
  added.id="late-second";settings.snapshots.push_back(added);dialog.tick();check(dialog.play_->isEnabled()&&dialog.seek_->maximum==1);
  dialog.select(1);std::promise<timelapse::Image> late;dialog.loading_=late.get_future();dialog.requested_=added.id;dialog.requestedGeneration_=dialog.loadGeneration_;
  dialog.tick();late.set_value(image);dialog.tick();check(dialog.shown_==added.id&&dialog.error_.empty());
 }
};
}
