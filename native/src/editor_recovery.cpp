#include "timelapse_session.h"
#include "editor_recovery.h"
#include "editor_recovery_discard.h"
#include "project_encode.h"
#include "recovery_store.h"
#include <algorithm>
#include <windows.h>
#include <codecvt>
#include <locale>
#include <memory>
namespace moon::editor {
RecoverySession::Result dispatchRecoveryDiscard(const std::vector<RecoverySession*>& sessions,const std::filesystem::path& directory,const std::string& id,std::future<void>& worker,const RecoverySession::Executor& executor){
 struct Previous {RecoverySession* owner;std::future<void> future;};
 std::shared_ptr<std::vector<Previous>> previous;
 auto restore=[&]{if(previous)for(auto& item:*previous)if(item.future.valid())item.owner->worker=std::move(item.future);};
 try{
  if(worker.valid())throw std::logic_error("Recovery discard already running");
  if(!project::isSafeRecoveryId(id))throw std::invalid_argument("Invalid recovery ID");
  previous=std::make_shared<std::vector<Previous>>();previous->reserve(sessions.size());
  // Reserve before moving any future: rejection must not destroy the last
  // owner of an async writer on the UI thread. Duplicate session pointers
  // cannot contribute a future twice because the first move invalidates it.
  for(auto* session:sessions){
   if(!session||(session->originId!=id&&session->ownedId!=id))continue;
   session->suppressed=true;session->discardedRevision.reset();session->snapshot.reset();
   if(session->ticket)session->queue.complete(*session->ticket,false);session->ticket.reset();
   if(session->worker.valid())previous->push_back({session,std::move(session->worker)});
  }
  auto operation=[previous,directory,id]{
   // RecoveryService.enqueue uses then(task,task): a preceding failed save
   // must not prevent an explicit discard. Session pointers are not used here.
   for(auto& item:*previous)try{item.future.get();}catch(...){}
   project::removeOwnedRecovery(directory,id);
  };
  auto next=executor?executor(std::move(operation)):std::async(std::launch::async,std::move(operation));
  if(!next.valid())throw std::logic_error("Recovery discard executor returned no task");
  worker=std::move(next);return {};
 }catch(const std::exception& error){restore();return {error.what(),false};}
 catch(...){restore();return {"Cannot start recovery discard",false};}
}
RecoverySession::Result RecoverySession::scheduleSavedCleanup(const std::filesystem::path& directory,std::uint64_t documentIdentity,const Executor& executor){
 if(ownedIdentity!=documentIdentity||ownedId.empty())return {};
 std::shared_ptr<std::future<void>> previous;
 try{
  const auto id=ownedId;
  auto nextCleanup=std::make_pair(documentIdentity,id);
  auto outcome=std::make_shared<CleanupOutcome>();
  // Keep a recoverable owner until dispatch succeeds. std::async can reject
  // thread creation after the old future has been captured by its callable.
  previous=std::make_shared<std::future<void>>(std::move(worker));
  auto operation=[previous,outcome,directory,id]()mutable{
   // Legacy RecoveryService.enqueue uses then(task, task): a preceding
   // autosave rejection must not prevent cleanup after an exact file save.
   if(previous->valid())try{previous->get();}
   catch(const std::exception& error){outcome->predecessorFailed=true;outcome->predecessorError=error.what();}
   catch(...){outcome->predecessorFailed=true;outcome->predecessorError="Unknown previous recovery failure";}
   project::removeOwnedRecovery(directory,id);
  };
  auto next=executor?executor(std::move(operation)):std::async(std::launch::async,std::move(operation));
  if(!next.valid())throw std::logic_error("Recovery cleanup executor returned no task");
  worker=std::move(next);
  snapshot.reset();cleanup=std::move(nextCleanup);cleanupOutcome=std::move(outcome);cleanupError.reset();
 }catch(const std::exception& error){
  if(previous)worker=std::move(*previous);
  Result result{error.what(),true};cleanupError=std::make_pair(documentIdentity,result.error);return result;
 }catch(...){if(previous)worker=std::move(*previous);throw;}
 return {};
}

RecoverySession::Result RecoverySession::tick(Document& document,const recovery::Preferences& preferences,const std::filesystem::path& directory,bool force,const Executor& executor){
  Result result;
  // Legacy touch/touchMetadata re-enables recovery after an explicit edit.
  // Only app-exit discard carries this baseline; explicit library deletion
  // retains its existing suppression policy.
  if(suppressed&&discardedRevision&&document.dirty()&&
     (discardedRevision->first!=document.identity()||discardedRevision->second!=document.revision())){
    suppressed=false;discardedRevision.reset();
  }
  if(auto recording=document.recordingSession()){recording->poll(document);if(recording->pendingCount()){result.error=recording->error;return result;}}
    if(worker.valid()) {

      if(worker.wait_for(std::chrono::milliseconds(0))!=std::future_status::ready)return result;

      bool success=true;try{worker.get();}catch(const std::exception&e){success=false;result.error=e.what();result.cleanupFailure=cleanup.has_value();}
      const bool predecessorFailed=cleanupOutcome&&cleanupOutcome->predecessorFailed;
      if(predecessorFailed){if(!result.error.empty())result.error+="; previous recovery: ";result.error+=cleanupOutcome->predecessorError;}

      if(success && cleanup && ownedIdentity==cleanup->first && ownedId==cleanup->second){if(originId==ownedId)originId.clear();ownedId.clear();}

      if(!success&&cleanup)cleanupError=std::make_pair(cleanup->first,result.error);
      cleanup.reset();

      if(ticket)queue.complete(*ticket,success&&!predecessorFailed);ticket.reset();cleanupOutcome.reset();

    }

    if(suppressed){snapshot.reset();if(ticket)queue.complete(*ticket,false);ticket.reset();return result;}
    const auto now=std::chrono::steady_clock::now();
    constexpr auto retryDelay=std::chrono::milliseconds(250);

    if(force || now>=due) {
      // A due recovery stays eligible when a gesture temporarily holds it.
      due=!force&&preferences.enabled&&document.dirty()&&document.active()
        ?now+retryDelay:now+std::chrono::milliseconds(static_cast<long long>(preferences.minutes*60000));

      if(preferences.enabled && document.dirty() && !document.active()) {

        if(ownedIdentity!=document.identity()){ownedId.clear();ownedIdentity=document.identity();}

        if(ownedId.empty())ownedId=originId.empty()?"native-"+std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64())+"-"+std::to_string(document.identity()):originId;

        queue.request({ownedId,"",document.revision(),document.contentRevision(),true,true});

      }

    }

    auto discardStaleCapture=[&]{
      queue.complete(*ticket,false);ticket.reset();snapshot.reset();
      if(preferences.enabled&&document.dirty()&&document.identity()==identity)
        due=std::min(due,now+retryDelay);
    };

    try {
    if(!ticket) {

      ticket=queue.next();if(!ticket)return result;

      identity=document.identity();snapshot.emplace(document,ownedId);

    }

    if(document.active() || !document.dirty() || document.identity()!=identity || document.revision()!=ticket->target.revision || document.contentRevision()!=ticket->target.contentRevision) {

      discardStaleCapture();return result;

    }

    const auto progress=snapshot->advanceChecked(document,std::chrono::steady_clock::now()+std::chrono::milliseconds(2));
    if(progress==DocumentSnapshot::Progress::SourceChanged){discardStaleCapture();return result;}
    if(progress==DocumentSnapshot::Progress::Pending)return result;

    auto captured=std::move(*snapshot);snapshot.reset();

    const auto id=ownedId;const auto outputDirectory=directory;

    auto operation=[snapshot=std::move(captured),id,outputDirectory]() mutable {

      auto copy=snapshot.finish();const auto encoded=project::encodeRecoveryProject(copy);

      const auto stamp=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();

      project::writeRecoveryFiles(outputDirectory,{id,std::wstring_convert<std::codecvt_utf8<char32_t>,char32_t>{}.to_bytes(copy.name()),std::to_string(stamp)},*encoded.bytes);

    };
    auto next=executor?executor(std::move(operation)):std::async(std::launch::async,std::move(operation));
    if(!next.valid())throw std::logic_error("Recovery executor returned no task");
    worker=std::move(next);
    }catch(const std::exception& error){
      // Capture or thread dispatch can fail before a future exists. Release
      // the ticket just like an encode/write rejection; never leave a ticket
      // pointing at a reset snapshot, or mark its revision as saved.
      if(ticket)queue.complete(*ticket,false);
      ticket.reset();snapshot.reset();
      if(!result.error.empty())result.error+="; ";
      result.error+=error.what();
    }

  return result;
}
}
