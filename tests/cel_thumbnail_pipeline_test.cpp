#include "cel_thumbnail_pipeline.h"
#include "document.h"
#include "cel_thumbnail.h"
#include "raster_color_context.h"
#include <stdexcept>
#include <iostream>
using namespace moon;
void require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
struct FakeLoop {
 using Callback=std::function<void()>;uint64_t next=1;double now=0;std::map<uint64_t,Callback> frames,deferred;
 CelThumbnailScheduler scheduler(){return {[this](Callback f){auto id=next++;frames.emplace(id,std::move(f));return id;},[this](Callback f){auto id=next++;deferred.emplace(id,std::move(f));return id;},[this](uint64_t id){frames.erase(id);},[this](uint64_t id){deferred.erase(id);},[this]{return now;}};}
 static void run(std::map<uint64_t,Callback>& q){require(!q.empty(),"Missing callback");auto i=q.begin();auto f=std::move(i->second);q.erase(i);f();}void tick(){if(!frames.empty())run(frames);if(!deferred.empty())run(deferred);}
};
int main(){try{
 {
  CelThumbnailCache bounded;std::vector<CelThumbnailOwner> owners;
  for(size_t i=0;i<=CelThumbnailCache::MaxTotalBytes/(1024*1024);++i){owners.push_back(std::make_shared<int>(int(i)));bounded.get(owners.back(),"large",1,1,[]{return CelThumbnailPixels(256*1024,7);});require(bounded.cachedBytes()<=CelThumbnailCache::MaxTotalBytes,"Global thumbnail byte budget exceeded");}
  require(bounded.variantCount(owners.front())==0&&bounded.variantCount(owners.back())==1,"Global FIFO eviction changed");
  auto retained=bounded.get(owners.back(),"large",1,1,[]{return CelThumbnailPixels{};});
  owners.clear();bounded.prune();require(bounded.ownerCount()==0&&bounded.cachedBytes()==0&&retained->front()==7,"Expired owners leaked global budget or invalidated displayed result");
  for(size_t i=0;i<=CelThumbnailCache::MaxOwners;++i){owners.push_back(std::make_shared<int>(int(i)));bounded.get(owners.back(),"tiny",1,1,[]{return CelThumbnailPixels{1};});}
  require(bounded.ownerCount()==CelThumbnailCache::MaxOwners&&bounded.variantCount(owners.front())==0,"Global thumbnail owner budget exceeded");
  auto oversized=bounded.get(owners.back(),"tiny",2,1,[]{CelThumbnailPixels pixels;pixels.reserve(CelThumbnailCache::MaxTotalBytes/sizeof(timeline::Pixel)+1);pixels.push_back(9);return pixels;});
  require(oversized->front()==9&&bounded.variantCount(owners.back())==0,"Oversized backing allocation was cached or kept stale variant");
  bounded.clear();require(bounded.cachedBytes()==0&&bounded.ownerCount()==0,"Clear leaked thumbnail accounting");
 }
 CelThumbnailCache cache;CelThumbnailOwner owner=std::make_shared<int>(1);int builds=0;auto small=[&]{++builds;return CelThumbnailPixels{0xff0000ff};};auto first=cache.get(owner,"0",1,1,small);require(cache.get(owner,"0",0,1,small)==first&&builds==1,"Cache hit/revision wildcard");for(int i=1;i<8;++i)cache.get(owner,std::to_string(i),1,1,small);cache.get(owner,"0",1,1,small);cache.get(owner,"8",1,1,small);require(cache.variantCount(owner)==8&&builds==9,"Eight variants");cache.get(owner,"0",1,1,small);require(builds==10,"Cache hit reordered FIFO");cache.clear();cache.get(owner,"huge",1,1,[]{return CelThumbnailPixels(32769,0);});require(cache.cachedBytes(owner)==131076,"Soft byte budget");cache.get(owner,"small",1,1,small);require(cache.variantCount(owner)==1&&cache.cachedBytes(owner)==4,"Byte eviction");first=cache.get(owner,"live",1,1,small);require((*cache.get(owner,"live",1,1,[]{return CelThumbnailPixels{7};},true))[0]==7&&cache.get(owner,"live",1,1,small)==first,"Live bypass");const int before=builds;cache.get(owner,"live",2,1,small);cache.get(owner,"live",0,2,small);require(builds==before+2,"Revision invalidation");auto alias=owner;owner.reset();require(cache.ownerCount()==1,"Owner alias");alias.reset();require(cache.ownerCount()==0&&!first->empty(),"Weak lifetime");
 FakeLoop loop;CelThumbnailQueue queue(loop.scheduler());int done=0;for(int i=0;i<65;++i)queue.schedule([&]{++done;});require(loop.frames.size()==1&&loop.deferred.empty(),"Frame wake");FakeLoop::run(loop.frames);require(done==0&&loop.deferred.size()==1,"Deferred phase");FakeLoop::run(loop.deferred);require(done==64&&queue.pending()==1,"64 batch");loop.tick();require(done==65&&queue.pending()==0,"Remainder");int timed=0;for(int i=0;i<3;++i)queue.schedule([&]{++timed;loop.now+=4;});loop.tick();require(timed==2&&queue.pending()==1,"8ms budget");loop.tick();auto cancel=queue.schedule([]{throw std::runtime_error("Canceled task ran");});cancel();cancel();require(queue.pending()==0&&loop.frames.empty()&&loop.deferred.empty(),"Cancel final task");auto cancelDeferred=queue.schedule([]{throw std::runtime_error("Canceled deferred ran");});FakeLoop::run(loop.frames);cancelDeferred();require(loop.deferred.empty(),"Cancel deferred");CelThumbnailQueue::Cancel after;{CelThumbnailQueue temporary(loop.scheduler());after=temporary.schedule([]{});}after();require(loop.frames.empty(),"Destruction cancels");queue.schedule([]{throw std::runtime_error("fixture");});queue.schedule([&]{++done;});bool threw=false;try{loop.tick();}catch(...){threw=true;}require(threw&&queue.pending()==1,"Exception reschedule");loop.tick();require(done==66,"Exception remainder");
 {
  FakeLoop frameLoop;CelThumbnailQueue pending(frameLoop.scheduler());
  timeline::Surface wide;wide.width=20000;wide.height=4;
  wide.pixels.resize(std::size_t(wide.width)*wide.height);
  wide.pixels[19999]=0xff123456;wide.pixels[3*wide.width+17000]=0x80456789;
  const RasterColorContext colors;CelThumbnailBoundsScan scan;
  int steps=0;bool published=false;
  pending.scheduleSteps([&]{
   ++steps;frameLoop.now+=4;
   if(!scan.advance(wide,colors,4096))return false;
   published=true;return true;
  });
  frameLoop.tick();require(steps==2&&!published&&pending.pending()==1,"Wide thumbnail monopolized the queue slice");
  while(pending.pending())frameLoop.tick();
  require(published&&scan.bounds()==std::array<int,4>{17000,0,3000,4},"Resumed thumbnail bounds missed a remote pixel");
  require(renderCelThumbnailPixels(20000,4,wide,{},&colors,&scan)==renderCelThumbnailPixels(20000,4,wide),"Resumed thumbnail pixels differ");
  CelThumbnailBoundsScan canceledScan;
  auto cancelScan=pending.scheduleSteps([&]{frameLoop.now+=8;return canceledScan.advance(wide,colors,1);});
  frameLoop.tick();cancelScan();
  require(pending.pending()==0&&frameLoop.frames.empty()&&frameLoop.deferred.empty(),"Partial thumbnail scan cannot cancel");
  int longSteps=0;
  bool ready=false;
  pending.scheduleSteps([&]{frameLoop.now+=8;return ++longSteps==4;});
  pending.schedule([&]{ready=true;});
  frameLoop.tick();require(longSteps==1&&!ready,"First thumbnail ignored its slice");
  frameLoop.tick();require(ready&&longSteps==2&&pending.pending()==1,"Large thumbnail blocked a later ready thumbnail");
  while(pending.pending())frameLoop.tick();
  require(longSteps==4,"Round robin lost the original thumbnail scan");
 }
 Document document(2,1);document.beginStroke({0,0},0xffabcdef);document.commitStroke();const auto sourceId=document.cel().id;auto original=document.timeline().thumbnailStorage(document.cel().id);document.addLinkedFrame(false);auto linked=document.timeline().thumbnailStorage(document.cel().id);auto source=document.timeline().thumbnailStorage(sourceId);require(linked.owner==source.owner,"Linked storage token");auto old=linked;document.beginStroke({0,0},0xff123456);document.commitStroke();linked=document.timeline().thumbnailStorage(document.cel().id);require(linked.owner==old.owner&&linked.revision>old.revision,"Targeted stroke revision");old=linked;document.undo();linked=document.timeline().thumbnailStorage(document.cel().id);require(linked.owner!=old.owner||linked.revision>old.revision,"Undo invalidates");timeline::Timeline copy(document.timeline());require(copy.thumbnailStorage(document.cel().id).owner!=linked.owner,"Deep copy storage token");
 // Legacy live thumbnail draws with the current preview palette. Retain raw
 // indexed storage and cache ownership across preview/cancel/commit/history.
 {Document preview(1,1);const Pixel source=0xff123456,target=0xffabcdef;preview.applyStoredPalette({source});preview.beginStroke({0,0},source);preview.commitStroke();require(preview.convertColorMode(color_mode::Mode::Indexed),"Thumbnail indexed fixture");preview.markSaved();
  const auto raw=preview.activeSurface().pixels;const auto history=preview.historyPosition();CelThumbnailCache colors;
  auto render=[&]{const auto stamp=preview.timeline().thumbnailStorage(preview.cel().id);const auto& palette=preview.displayPalette();std::string key;for(const auto& e:palette.entries)key+=std::to_string(e.id)+":"+std::to_string(e.color)+";";return colors.get(stamp.owner,key,0,stamp.revision,[&]{RasterColorContext context(palette.entries,palette.order(),preview.colorMode(),preview.pixelFormat());CelThumbnailOptions options{1,1,CelThumbnailBackground::Transparent,CelThumbnailFraming::Canvas};return renderCelThumbnailPixels(1,1,preview.activeSurface(),options,&context);});};
  const auto before=render();require(before->at(0)==source,"Thumbnail baseline color");require(preview.beginPaletteReplacement()&&preview.updatePaletteReplacement(source,target),"Thumbnail preview begin");const auto shown=render();require(shown->at(0)==target&&shown!=before,"Thumbnail preview reused stale palette cache");require(preview.activeSurface().pixels==raw&&preview.historyPosition()==history&&!preview.dirty(),"Thumbnail preview changed document");preview.cancelPaletteReplacement();require(render()==before,"Thumbnail cancel failed to reuse original colors");require(preview.beginPaletteReplacement()&&preview.updatePaletteReplacement(source,target)&&preview.commitPaletteReplacement(),"Thumbnail preview commit");require(render()->at(0)==target,"Thumbnail commit");preview.undo();require(render()->at(0)==source,"Thumbnail undo");preview.redo();require(render()->at(0)==target,"Thumbnail redo");
 }
 // Adjustment preview owns a separate Timeline; thumbnail reads must follow
 // that displayed storage and return to the live storage after cancellation.
 {Document preview(1,1);preview.beginStroke({0,0},0xff123456);preview.commitStroke();preview.markSaved();const auto raw=preview.activeSurface().pixels;const auto history=preview.historyPosition();
  auto render=[&]{const auto* displayed=preview.displayTimeline().resolveSurface(preview.cel().id).surface;require(displayed!=nullptr,"Displayed thumbnail surface missing");CelThumbnailOptions options{1,1,CelThumbnailBackground::Transparent,CelThumbnailFraming::Canvas};return renderCelThumbnailPixels(1,1,*displayed,options);};
  const auto before=render();require(preview.beginColorAdjustment(),"Thumbnail adjustment begin");const auto generation=preview.gradientRevision();ColorAdjustment adjustment;adjustment.brightness=20;require(preview.updateColorAdjustment(adjustment),"Thumbnail adjustment update");const auto shown=render();require(shown!=before&&preview.gradientRevision()!=generation,"Thumbnail adjustment preview/generation unchanged");require(preview.activeSurface().pixels==raw&&preview.historyPosition()==history&&!preview.dirty(),"Thumbnail adjustment changed baseline");preview.cancelColorAdjustment();require(render()==before,"Thumbnail adjustment cancel");require(preview.beginColorAdjustment()&&preview.updateColorAdjustment(adjustment)&&preview.commitColorAdjustment(),"Thumbnail adjustment commit");require(render()==shown,"Thumbnail adjustment commit differs");preview.undo();require(render()==before,"Thumbnail adjustment undo");preview.redo();require(render()==shown,"Thumbnail adjustment redo");
 }
 std::cout<<"Thumbnail pipeline fixtures passed\n";return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
