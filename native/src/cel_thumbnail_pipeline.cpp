// Native adaptation of legacy animation-cel-thumbnail cache and queue.
#include "cel_thumbnail_pipeline.h"
#include <limits>
#include <optional>
#include <stdexcept>
namespace moon {
void CelThumbnailCache::erase(Owners::iterator owner,std::list<Entry>::iterator entry){totalBytes_-=entry->bytes;fifo_.erase(entry->ticket);owner->second.erase(entry);if(owner->second.empty())owners_.erase(owner);}
void CelThumbnailCache::prune(){for(auto i=owners_.begin();i!=owners_.end();)if(i->first.expired()){auto expired=i++;while(!expired->second.empty()){const bool last=expired->second.size()==1;erase(expired,expired->second.begin());if(last)break;}}else ++i;}
void CelThumbnailCache::enforceBudget(){
 if(totalBytes_<=MaxTotalBytes&&owners_.size()<=MaxOwners)return;
 prune();
 while(totalBytes_>MaxTotalBytes||owners_.size()>MaxOwners){const auto owner=owners_.find(fifo_.begin()->second);erase(owner,owner->second.begin());}
}
size_t CelThumbnailCache::variantCount(const CelThumbnailOwner& owner)const{const auto i=owners_.find(WeakOwner(owner));return i==owners_.end()?0:i->second.size();}
size_t CelThumbnailCache::cachedBytes(const CelThumbnailOwner& owner)const{size_t bytes=0;const auto i=owners_.find(WeakOwner(owner));if(i!=owners_.end())for(const auto& e:i->second)bytes+=e.pixels->size()*sizeof(timeline::Pixel);return bytes;}
CelThumbnailCache::Result CelThumbnailCache::find(const CelThumbnailOwner& owner,const std::string& key,uint64_t revision,uint64_t storageRevision)const{
 if(!owner)return {};
 const auto found=owners_.find(WeakOwner(owner));
 if(found!=owners_.end())for(const auto& entry:found->second)
  if(entry.key==key&&entry.storageRevision==storageRevision&&(revision==0||entry.revision==revision))return entry.pixels;
 return {};
}
CelThumbnailCache::Result CelThumbnailCache::get(const CelThumbnailOwner& owner,const std::string& key,uint64_t revision,uint64_t storageRevision,const Render& render,bool bypass){
 const CelThumbnailOwner heldOwner=owner;
 if(!heldOwner||bypass)return std::make_shared<const CelThumbnailPixels>(render());
 if(auto cached=find(heldOwner,key,revision,storageRevision))return cached;
 auto result=std::make_shared<const CelThumbnailPixels>(render());
 if(auto owner=owners_.find(WeakOwner(heldOwner));owner!=owners_.end())for(auto i=owner->second.begin();i!=owner->second.end();++i)if(i->key==key){erase(owner,i);break;}
 const auto bytes=result->capacity()*sizeof(timeline::Pixel);
 if(bytes>MaxTotalBytes)return result; // Return oversized results without retaining them.
 if(next_==std::numeric_limits<uint64_t>::max())clear();
 auto ownerIt=owners_.try_emplace(WeakOwner(heldOwner)).first;auto& entries=ownerIt->second;
 const auto ticket=next_++;
 try{fifo_.emplace(ticket,ownerIt->first);entries.push_back({key,revision,storageRevision,result,ticket,bytes});}catch(...){fifo_.erase(ticket);if(entries.empty())owners_.erase(ownerIt);throw;}
 totalBytes_+=bytes;size_t localBytes=0;for(const auto& e:entries)localBytes+=e.pixels->size()*sizeof(timeline::Pixel);
 while(entries.size()>MaxVariants||(entries.size()>1&&localBytes>MaxVariantBytes)){localBytes-=entries.front().pixels->size()*sizeof(timeline::Pixel);erase(ownerIt,entries.begin());}
 enforceBudget();return result;
}
struct CelThumbnailQueue::State:std::enable_shared_from_this<State>{
 using Step=std::function<bool()>;
 CelThumbnailScheduler scheduler;std::map<uint64_t,std::shared_ptr<Step>> tasks;std::optional<uint64_t> frame,deferred;uint64_t next=1,lastStep=0;bool stopped=false;
 explicit State(CelThumbnailScheduler s):scheduler(std::move(s)){}
 void cancelHandles()noexcept{if(frame){auto h=*frame;frame.reset();try{scheduler.cancelFrame(h);}catch(...){}}if(deferred){auto h=*deferred;deferred.reset();try{scheduler.cancelDeferred(h);}catch(...){}}}
 void clear()noexcept{tasks.clear();cancelHandles();}void stop()noexcept{stopped=true;clear();}
 void cancel(uint64_t id){tasks.erase(id);if(tasks.empty())cancelHandles();}
 void postDeferred(){std::weak_ptr<State> weak=shared_from_this();deferred=scheduler.postDeferred([weak]{if(auto s=weak.lock()){s->deferred.reset();if(!s->stopped)s->flush();}});}
 void wake(){if(stopped||frame||deferred)return;if(!scheduler.postFrame){postDeferred();return;}std::weak_ptr<State> weak=shared_from_this();frame=scheduler.postFrame([weak]{if(auto s=weak.lock()){s->frame.reset();if(!s->stopped&&!s->tasks.empty())s->postDeferred();}});}
 void flush(){
  const double started=scheduler.nowMs();
  for(std::size_t steps=0;!stopped&&!tasks.empty()&&steps<64;++steps){
   // Continue scanning a large raster without holding all later thumbnails
   // behind it. The ID also remains valid if the callback cancels itself.
   auto item=tasks.upper_bound(lastStep);
   if(item==tasks.end())item=tasks.begin();
   const auto id=item->first;
   const auto step=item->second;
   lastStep=id;
   try{if((*step)())tasks.erase(id);}
   catch(...){tasks.erase(id);if(!stopped&&!tasks.empty())wake();throw;}
   if(scheduler.nowMs()-started>=8)break;
  }
  if(!stopped&&!tasks.empty())wake();
 }
};
CelThumbnailQueue::CelThumbnailQueue(CelThumbnailScheduler scheduler){if(!scheduler.postDeferred||!scheduler.cancelDeferred||!scheduler.nowMs||(scheduler.postFrame&&!scheduler.cancelFrame))throw std::invalid_argument("Incomplete thumbnail scheduler");state_=std::make_shared<State>(std::move(scheduler));}
CelThumbnailQueue::~CelThumbnailQueue(){state_->stop();}
CelThumbnailQueue::Cancel CelThumbnailQueue::schedule(std::function<void()> render){
 if(!render)throw std::invalid_argument("Missing thumbnail render callback");
 return scheduleSteps([render=std::move(render)]{render();return true;});
}
CelThumbnailQueue::Cancel CelThumbnailQueue::scheduleSteps(std::function<bool()> step){
 auto s=state_;if(!step)throw std::invalid_argument("Missing thumbnail step");
 if(s->next==std::numeric_limits<uint64_t>::max())throw std::overflow_error("Thumbnail task IDs exhausted");
 const auto id=s->next++;
 s->tasks.emplace(id,std::make_shared<State::Step>(std::move(step)));s->wake();
 return [weak=std::weak_ptr<State>(s),id]{if(auto current=weak.lock())current->cancel(id);};
}
void CelThumbnailQueue::cancelAll()noexcept{state_->clear();}size_t CelThumbnailQueue::pending()const{return state_->tasks.size();}
}
