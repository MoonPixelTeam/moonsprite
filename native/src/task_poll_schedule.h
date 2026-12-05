#pragma once
#include "task_stage_profile.h"
#include <algorithm>
#include <array>
#include <functional>
#include <optional>
#include <stdexcept>
#include <utility>

namespace moon::workspace {
// UI-thread poll composition. Each domain owns its pending work and publishes
// completion in the established order.
class TaskPollSchedule {
public:
 using Stage=TaskStageProfile::Stage;
 struct Task {
  std::function<void()> poll;
  std::function<std::optional<std::size_t>()> pending;
 };
 struct Catalog {Task gallery,folder,recovery;};
 struct Capture {Task timelapse,liquify,brushPreferences;};
 struct Persistence {Task save,batchExport;};
 struct Interaction {Task paletteHold,playback;};
 struct Maintenance {Task recovery,usage;};
 struct Preview {Task convolution,antiAlias,gradientMap,wand,gradient,shape;};

 TaskPollSchedule(Catalog catalog,Capture capture,Persistence persistence,
                  Interaction interaction,Maintenance maintenance,Preview preview)
  :tasks_{{std::move(catalog.gallery),std::move(catalog.folder),std::move(catalog.recovery),
           std::move(capture.timelapse),std::move(capture.liquify),std::move(capture.brushPreferences),
           std::move(persistence.save),std::move(persistence.batchExport),
           std::move(interaction.paletteHold),std::move(interaction.playback),
           std::move(maintenance.recovery),std::move(maintenance.usage),
           std::move(preview.convolution),std::move(preview.antiAlias),std::move(preview.gradientMap),
           std::move(preview.wand),std::move(preview.gradient),std::move(preview.shape)}} {
  for(const auto& task:tasks_)if(!task.poll)throw std::invalid_argument("Missing workspace poll domain");
 }
 void poll(TaskStageProfile& profile,TaskStageProfile::Clock::time_point (*now)()=TaskStageProfile::Clock::now) {
  constexpr auto maintenanceWindow=std::chrono::milliseconds(8);
  constexpr std::array deferred{Stage::Gallery,Stage::Folder,Stage::HomeRecovery,Stage::Recovery,Stage::Usage};
  const auto reserved=deferred[nextDeferred_];
  nextDeferred_=(nextDeferred_+1)%deferred.size();
  const auto deadline=now()+maintenanceWindow;
  auto cycle=profile.cycle(std::chrono::milliseconds(16));
  for(std::size_t i=0;i<tasks_.size();++i){
   const auto stage=Stage(i);
   // Keep save, playback and preview publication in order. Catalog, recovery
   // and usage can yield before admission, with one rotating guaranteed turn.
   if(stage!=reserved&&std::find(deferred.begin(),deferred.end(),stage)!=deferred.end()&&now()>=deadline)continue;
   const auto& task=tasks_[i];
   profile.run(stage,task.poll,[&]{return task.pending?task.pending():std::optional<std::size_t>{};});
  }
 }
private:
 std::array<Task,std::size_t(Stage::Count)> tasks_;
 std::size_t nextDeferred_=0;
};
}
