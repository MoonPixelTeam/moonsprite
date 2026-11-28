#include "background_preset_library.h"
#include "background_preset_seeds.h"
#include "aseprite_io.h"
#include "image_save.h"
#include "background_preset_load.h"
#include "preview_task.h"
#include <windows.h>
#include <zlib.h>
#include <fstream>
#include <iostream>
using namespace moon;
void check(bool v){static unsigned index=0;++index;if(!v)throw std::runtime_error("Background preset regression "+std::to_string(index));}
std::vector<std::uint8_t> read(const std::filesystem::path& p){std::ifstream f(p,std::ios::binary);return{std::istreambuf_iterator<char>(f),{}};}
void verifyPng(const StaticImageExport& image){const auto& b=image.png;std::vector<unsigned char> compressed;auto be=[&](int i){return(std::uint32_t(b[i])<<24)|(std::uint32_t(b[i+1])<<16)|(std::uint32_t(b[i+2])<<8)|b[i+3];};for(std::size_t off=8;off+12<=b.size();){auto length=be(int(off));if(std::string(b.begin()+off+4,b.begin()+off+8)=="IDAT")compressed.insert(compressed.end(),b.begin()+off+8,b.begin()+off+8+length);off+=12+length;}std::vector<unsigned char> decoded((image.width*4+1)*image.height);uLongf n=decoded.size();check(uncompress(decoded.data(),&n,compressed.data(),compressed.size())==Z_OK && n==decoded.size());for(int y=0;y<image.height;++y){check(decoded[y*(image.width*4+1)]==0);for(int x=0;x<image.width;++x)for(int c=0;c<4;++c)check(decoded[y*(image.width*4+1)+1+x*4+c]==std::uint8_t(image.pixels[y*image.width+x]>>(c*8)));}}
int wmain(int argc,wchar_t** argv){try{
 if(argc==3&&std::wstring(argv[1])==L"--list"){BackgroundPresetLibrary library(argv[2]);for(const auto& row:library.list())std::cout<<row.id<<"\t"<<row.name<<"\t"<<(row.builtIn?"true":"false")<<"\n";return 0;}
 // Preset pixels must include the same effects as legacy compositeRegion.
 for(int effect=0;effect<4;++effect){
  timeline::State state;state.frames={{"f",100}};state.layers.push_back({"l",U"Layer"});
  timeline::Cel cel;cel.id="c";cel.layerId="l";cel.frameId="f";cel.surface=timeline::Surface{2,1,0,0,{},{},{0xff123456,0xff123456}};
  if(effect==0){timeline::MaskSlot mask;mask.ownerId="l";mask.frameId="f";mask.mask.id="m";mask.mask.surface=timeline::Surface{2,1,0,0,{},{},{0xff000000,0}};state.masks.push_back(mask);}
  if(effect==1){timeline::ColorOverlayStyle style;style.overlayEnabled=true;style.color=0xffabcdef;state.layers.front().layerStyles=style;}
  if(effect==2)cel.opacity=.5;
  if(effect==3){timeline::ColorOverlayStyle style;style.overlayEnabled=true;style.color=0xffabcdef;style.enabled=false;state.layers.front().layerStyles=style;}
  state.cels.push_back(cel);auto doc=Document::fromImported(2,1,std::move(state),{},"preset-effects",U"Effects",std::make_shared<const std::vector<std::uint8_t>>());
  const auto revision=doc.revision(),history=doc.historySize();const auto image=encodeSelectionBackgroundPreset(doc,SelectionMask{0,0,2,1,{}});
  check(bool(image));const Pixel expected=effect==1?0xffabcdef:effect==2?0x80123456:0xff123456;
  check(image->pixels==std::vector<Pixel>({effect==0?0:expected,expected}));verifyPng(*image);
  check(doc.revision()==revision&&doc.historySize()==history&&doc.pixels()==std::vector<Pixel>({0xff123456,0xff123456}));
 }

 {Document seed(4,3);seed.beginStroke({1,1},0xff123456);seed.commitStroke();seed.addFrame(true);auto value=decodeAseprite(encodeAseprite(seed));const auto empty=value.activeFrame;value.timeline.cels.erase(std::remove_if(value.timeline.cels.begin(),value.timeline.cels.end(),[&](const auto& c){return c.frameId==empty;}),value.timeline.cels.end());auto doc=documentFromAseprite(std::move(value));const auto count=doc.timeline().state().cels.size(),revision=doc.contentRevision();for(auto selection:{SelectionMask{0,0,4,3,{}},SelectionMask{-1,-1,3,3,{}}})check(!encodeSelectionBackgroundPreset(doc,selection));check(doc.timeline().state().cels.size()==count&&doc.contentRevision()==revision&&!doc.dirty());doc.selectFrame(doc.timeline().state().frames.back().id);auto out=encodeSelectionBackgroundPreset(doc,SelectionMask{0,0,4,3,{}});check(out&&out->pixels[5]==0xff123456);verifyPng(*out);}

 {timeline::State state;state.frames.push_back({"f",100});state.layers.push_back({"l0",U"L",true,false,1});timeline::Cel cel0;cel0.id="c0";cel0.layerId="l0";cel0.frameId="f";cel0.surface=timeline::Surface{4,3,0,0,{},{},{3351057u,2150768378u,0u,0u,0u,0u,4291322890u,0u,0u,0u,0u,1064849438u}};state.cels.push_back(cel0);auto doc=Document::fromImported(4,3,std::move(state),{},"oracle",U"O",std::make_shared<const std::vector<std::uint8_t>>());auto out=encodeSelectionBackgroundPreset(doc,SelectionMask{0,0,4,3,{}});check(bool(out)&&out->width==4&&out->height==3&&out->pixels==std::vector<Pixel>{3351057u,2150768378u,0u,0u,0u,0u,4291322890u,0u,0u,0u,0u,1064849438u});verifyPng(*out);}
 {timeline::State state;state.frames.push_back({"f",100});state.layers.push_back({"l0",U"L",true,false,1});timeline::Cel cel0;cel0.id="c0";cel0.layerId="l0";cel0.frameId="f";cel0.surface=timeline::Surface{4,3,0,0,{},{},{3351057u,2150768378u,0u,0u,0u,0u,4291322890u,0u,0u,0u,0u,1064849438u}};state.cels.push_back(cel0);auto doc=Document::fromImported(4,3,std::move(state),{},"oracle",U"O",std::make_shared<const std::vector<std::uint8_t>>());auto out=encodeSelectionBackgroundPreset(doc,SelectionMask{-2,-1,5,3,{}});check(bool(out)&&out->width==3&&out->height==2&&out->pixels==std::vector<Pixel>{3351057u,2150768378u,0u,0u,0u,4291322890u});verifyPng(*out);}
 {timeline::State state;state.frames.push_back({"f",100});state.layers.push_back({"l0",U"L",true,false,1});timeline::Cel cel0;cel0.id="c0";cel0.layerId="l0";cel0.frameId="f";cel0.surface=timeline::Surface{4,3,0,0,{},{},{3351057u,2150768378u,0u,0u,0u,0u,4291322890u,0u,0u,0u,0u,1064849438u}};state.cels.push_back(cel0);auto doc=Document::fromImported(4,3,std::move(state),{},"oracle",U"O",std::make_shared<const std::vector<std::uint8_t>>());auto out=encodeSelectionBackgroundPreset(doc,SelectionMask{0,0,4,3,{1,0,1,1,1,1,1,1,1,1,1,0}});check(bool(out)&&out->width==4&&out->height==3&&out->pixels==std::vector<Pixel>{3351057u,0u,0u,0u,0u,0u,4291322890u,0u,0u,0u,0u,0u});verifyPng(*out);}
 {timeline::State state;state.frames.push_back({"f",100});state.layers.push_back({"l0",U"L",true,false,1});timeline::Cel cel0;cel0.id="c0";cel0.layerId="l0";cel0.frameId="f";cel0.surface=timeline::Surface{4,3,0,0,{},{},{3351057u,2150768378u,0u,0u,0u,0u,4291322890u,0u,0u,0u,0u,1064849438u}};state.cels.push_back(cel0);auto doc=Document::fromImported(4,3,std::move(state),{},"oracle",U"O",std::make_shared<const std::vector<std::uint8_t>>());auto out=encodeSelectionBackgroundPreset(doc,SelectionMask{0,0,1,1,{}});check(!out);}
 {timeline::State state;state.frames.push_back({"f",100});state.layers.push_back({"l0",U"L",true,false,1});timeline::Cel cel0;cel0.id="c0";cel0.layerId="l0";cel0.frameId="f";cel0.surface=timeline::Surface{4,3,0,0,{},{},{3351057u,2150768378u,0u,0u,0u,0u,4291322890u,0u,0u,0u,0u,1064849438u}};state.cels.push_back(cel0);auto doc=Document::fromImported(4,3,std::move(state),{},"oracle",U"O",std::make_shared<const std::vector<std::uint8_t>>());auto out=encodeSelectionBackgroundPreset(doc,SelectionMask{9,8,2,2,{}});check(!out);}
 {timeline::State state;state.frames.push_back({"f",100});state.layers.push_back({"l0",U"L",true,false,1});timeline::Cel cel0;cel0.id="c0";cel0.layerId="l0";cel0.frameId="f";cel0.surface=timeline::Surface{4,3,0,0,{},{},{0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u}};state.cels.push_back(cel0);auto doc=Document::fromImported(4,3,std::move(state),{},"oracle",U"O",std::make_shared<const std::vector<std::uint8_t>>());auto out=encodeSelectionBackgroundPreset(doc,SelectionMask{0,0,4,3,{}});check(!out);}
 {timeline::State state;state.frames.push_back({"f",100});state.layers.push_back({"l0",U"L",false,false,1});timeline::Cel cel0;cel0.id="c0";cel0.layerId="l0";cel0.frameId="f";cel0.surface=timeline::Surface{4,3,0,0,{},{},{0u,0u,0u,0u,0u,0u,0u,0u,4294967295u,0u,0u,0u}};state.cels.push_back(cel0);state.layers.push_back({"l1",U"L",true,false,1});timeline::Cel cel1;cel1.id="c1";cel1.layerId="l1";cel1.frameId="f";cel1.surface=timeline::Surface{4,3,0,0,{},{},{3351057u,2150768378u,0u,0u,0u,0u,4291322890u,0u,0u,0u,0u,1064849438u}};state.cels.push_back(cel1);auto doc=Document::fromImported(4,3,std::move(state),{},"oracle",U"O",std::make_shared<const std::vector<std::uint8_t>>());auto out=encodeSelectionBackgroundPreset(doc,SelectionMask{0,0,4,3,{}});check(bool(out)&&out->width==4&&out->height==3&&out->pixels==std::vector<Pixel>{0u,2150768378u,0u,0u,0u,0u,4291322890u,0u,0u,0u,0u,1064849438u});verifyPng(*out);}
 {timeline::State state;state.frames.push_back({"f",100});state.layers.push_back({"l0",U"L",true,false,0.5});timeline::Cel cel0;cel0.id="c0";cel0.layerId="l0";cel0.frameId="f";cel0.surface=timeline::Surface{4,3,0,0,{},{},{0u,2153427988u,0u,0u,0u,0u,2150765768u,0u,0u,0u,0u,0u}};state.cels.push_back(cel0);state.layers.push_back({"l1",U"L",true,false,1});timeline::Cel cel1;cel1.id="c1";cel1.layerId="l1";cel1.frameId="f";cel1.surface=timeline::Surface{4,3,0,0,{},{},{3351057u,2150768378u,0u,0u,0u,0u,4291322890u,0u,0u,0u,0u,1064849438u}};state.cels.push_back(cel1);auto doc=Document::fromImported(4,3,std::move(state),{},"oracle",U"O",std::make_shared<const std::vector<std::uint8_t>>());auto out=encodeSelectionBackgroundPreset(doc,SelectionMask{0,0,4,3,{}});check(bool(out)&&out->width==4&&out->height==3&&out->pixels==std::vector<Pixel>{0u,2688703134u,0u,0u,0u,0u,4288827450u,0u,0u,0u,0u,1064849438u});verifyPng(*out);}
 {timeline::State state;state.frames.push_back({"f",100});state.layers.push_back({"l0",U"L",true,false,1});timeline::Cel cel0;cel0.id="c0";cel0.layerId="l0";cel0.frameId="f";cel0.surface=timeline::Surface{4,3,0,0,{},{},{3351057u,2150768378u,0u,0u,0u,0u,4291322890u,0u,0u,0u,0u,1064849438u}};state.cels.push_back(cel0);auto doc=Document::fromImported(4,3,std::move(state),{},"oracle",U"O",std::make_shared<const std::vector<std::uint8_t>>());auto out=encodeSelectionBackgroundPreset(doc,SelectionMask{0,0,3,2,{0,1,0,0,0,1}});check(bool(out)&&out->width==3&&out->height==2&&out->pixels==std::vector<Pixel>{0u,2150768378u,0u,0u,0u,4291322890u});verifyPng(*out);}
 Document d(4,3);d.beginStroke({1,1},0x80123456);d.commitStroke();d.addLayer();d.beginStroke({1,1},0x80443322);d.commitStroke();auto history=d.historySize();auto image=encodeSelectionBackgroundPreset(d,SelectionMask{0,0,4,3,{}});check(bool(image)&&image->width==4&&image->height==3&&image->pixels[5]>>24==192&&d.historySize()==history);verifyPng(*image);
 SelectionMask hole{0,0,4,3,std::vector<unsigned char>(12,1)};hole.mask[5]=0;check(!encodeSelectionBackgroundPreset(d,hole));check(!encodeSelectionBackgroundPreset(d,SelectionMask{9,9,2,2,{}}));auto clamped=encodeSelectionBackgroundPreset(d,SelectionMask{-2,-1,4,3,{}});check(clamped&&clamped->width==2&&clamped->height==2);verifyPng(*clamped);
 wchar_t executable[32768]{};check(GetModuleFileNameW(nullptr,executable,32768)!=0);auto owned=std::filesystem::path(executable).parent_path().parent_path().parent_path()/"background-preset-test-owned"/(std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64()));BackgroundPresetLibrary library(owned);check(read(owned/".moonsprite-background-presets")==std::vector<std::uint8_t>{'2'});for(auto& seed:backgroundPresetSeeds())check(read(owned/seed.name)==seed.bytes);
 auto saved=library.save(U" . A_测试/-:*?\"<>| . ",image->png);check(saved.id==u8"A_测试-.png"&&saved.name==u8"A 测试"&&read(std::filesystem::u8path(saved.filePath))==image->png);auto saved2=library.save(U"A_测试-",image->png);check(saved2.id==u8"A_测试- 2.png");check(BackgroundPresetLibrary::cleanName(U" ... \t")==U"选区背景预设");check(BackgroundPresetLibrary::cleanName(std::u32string(100,U'😀')).size()==80);
 auto invalid=image->png;invalid[16]=0xff;bool failed=false;try{library.save(U"invalid",invalid);}catch(const std::exception&){failed=true;}check(failed&&!std::filesystem::exists(owned/"invalid.png"));invalid.resize(32*1024*1024+1);failed=false;try{BackgroundPresetLibrary::validatePng(invalid);}catch(const std::exception&){failed=true;}check(failed);
 // Marker2 prevents replacing customized seed data; a stale marker reseeds.
 {std::ofstream f(owned/"grid.png",std::ios::binary);f<<"custom";}BackgroundPresetLibrary again(owned);check(read(owned/"grid.png")==std::vector<std::uint8_t>({'c','u','s','t','o','m'}));{std::ofstream f(owned/".moonsprite-background-presets",std::ios::binary);f<<"1";}BackgroundPresetLibrary migrated(owned);check(read(owned/"grid.png")==backgroundPresetSeeds()[0].bytes);
 auto locked=std::filesystem::u8path(saved.filePath);auto fileLock=CreateFileW(locked.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);check(fileLock!=INVALID_HANDLE_VALUE);failed=false;try{writeExportBytesAtomic(locked,{'x'});}catch(const std::exception&){failed=true;}CloseHandle(fileLock);check(failed&&read(locked)==image->png);
 auto blocker=owned/"blocker";{std::ofstream f(blocker);f<<"owned blocker";}failed=false;try{BackgroundPresetLibrary cannot(blocker);}catch(const std::exception&){failed=true;}check(failed&&read(blocker)==std::vector<std::uint8_t>({'o','w','n','e','d',' ','b','l','o','c','k','e','r'}));for(auto& entry:std::filesystem::directory_iterator(owned))check(entry.path().extension()!=L".tmp");check(read(std::filesystem::u8path(saved.filePath))==image->png);
 for(bool layered:{false,true}){
  Document indexed(4,3);indexed.beginStroke({1,1},indexed.palette().entries.front().color);indexed.commitStroke();indexed.beginStroke({2,1},indexed.palette().entries.back().color);indexed.commitStroke();if(layered){indexed.addLayer();indexed.beginStroke({1,1},indexed.palette().entries.back().color);indexed.commitStroke();indexed.setLayerOpacity(.5);}indexed.addLinkedFrame(true);check(indexed.convertColorMode(color_mode::Mode::Indexed));
  for(const auto selection:{SelectionMask{0,0,4,3,{}},SelectionMask{-1,0,4,3,{}},SelectionMask{1,1,2,1,{1,0}},SelectionMask{0,0,1,1,{}}}){const auto revision=indexed.revision(),history=indexed.historyPosition();const auto raw=indexed.timeline().resolveSurface(indexed.cel().id).surface->pixels;auto actual=encodeSelectionBackgroundPreset(indexed,selection);check(indexed.revision()==revision&&indexed.historyPosition()==history&&indexed.timeline().resolveSurface(indexed.cel().id).surface->pixels==raw);check(indexed.convertColorMode(color_mode::Mode::Rgba));auto expected=encodeSelectionBackgroundPreset(indexed,selection);check(bool(actual)==bool(expected));if(actual){check(actual->width==expected->width&&actual->height==expected->height&&actual->pixels==expected->pixels&&actual->png==expected->png);verifyPng(*actual);}indexed.undo();}
 }
 // Decode the same first-frame raster formats accepted by the legacy folder.
 {Document raster(4,3);raster.beginStroke({1,1},0xff123456);raster.commitStroke();
  for(auto format:{SaveImageFormat::Png,SaveImageFormat::Jpeg,SaveImageFormat::Webp,SaveImageFormat::Bmp,SaveImageFormat::Gif}){
   const auto path=owned/(L"format"+std::wstring(saveImageExtension(format)));writeExportBytesAtomic(path,encodeSaveImage(raster,format));
   const auto tile=decodeBackgroundPresetTile(path);check(tile.width==4&&tile.height==3&&tile.pixels.size()==12);
   if(format==SaveImageFormat::Png||format==SaveImageFormat::Bmp)check(tile.pixels[5]==0xff123456);
   if(format==SaveImageFormat::Jpeg){auto jpeg=owned/L"also.JPEG";std::filesystem::copy_file(path,jpeg);check(decodeBackgroundPresetTile(jpeg).pixels==tile.pixels);}
  }
  const auto tile=decodeBackgroundPresetTile(owned/L"format.png");Document created(8,6);const auto focus=created.layer().id;const auto history=created.historyPosition();created.createBackgroundLayer(tile,false);check(created.layer().id==focus&&created.historyPosition()==history+1);created.undo();check(created.timeline().state().layers.size()==1);created.redo();check(created.timeline().state().layers.size()==2);
  auto broken=owned/L"broken.GIF";writeExportBytesAtomic(broken,{'b','a','d'});bool rejected=false;try{decodeBackgroundPresetTile(broken);}catch(const std::exception&){rejected=true;}check(rejected);
 }
 // Exercise the same background task used by the dialog with real codecs.
 {using Work=workspace::PreviewTask<BackgroundPresetLoad>;Work work;
  auto capture=[owned]()->std::optional<BackgroundPresetLoad>{return BackgroundPresetLoad{owned};};
  const auto start=workspace::PreviewClock::now();check(work.request(1,workspace::PreviewIntent::Preview,start));
  std::optional<Work::Completion> result;
  while(!result&&workspace::PreviewClock::now()-start<std::chrono::seconds(10)){
   result=work.poll(1,capture,runBackgroundPresetLoad,workspace::PreviewClock::now());
   if(!result)std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  check(result&&result->error.empty()&&!result->cancelled&&result->task&&result->task->failed==1);
  auto listing=library.list();std::vector<std::string> expected,actual;
  for(const auto& preset:listing)if(preset.id!="broken.GIF")expected.push_back(preset.id);
  for(const auto& loaded:result->task->presets){actual.push_back(loaded.preset.id);check(loaded.tile.width>0&&loaded.tile.height>0&&loaded.tile.pixels.size()==std::size_t(loaded.tile.width)*loaded.tile.height);}
  check(actual==expected&&!work.busy());
 }
 // Force an obsolete completion and owner destruction without timing races.
 // The production task mechanism must not run a codec on poll or retain UI.
 {using Work=workspace::PreviewTask<BackgroundPresetLoad>;std::vector<std::function<void()>> queued;
  auto executor=[&](std::function<void()> job){queued.push_back(std::move(job));};const auto now=workspace::PreviewClock::now();
  Work work(executor);auto missing=[owned]()->std::optional<BackgroundPresetLoad>{return BackgroundPresetLoad{owned/"must-not-be-created"};};auto current=[owned]()->std::optional<BackgroundPresetLoad>{return BackgroundPresetLoad{owned};};
  work.request(1,workspace::PreviewIntent::Preview,now);check(!work.poll(1,missing,runBackgroundPresetLoad,now)&&queued.size()==1);
  work.request(1,workspace::PreviewIntent::Preview,now);queued[0]();
  check(!work.poll(1,current,runBackgroundPresetLoad,now)&&queued.size()==2&&!std::filesystem::exists(owned/"must-not-be-created"));
  queued[1]();auto latest=work.poll(1,current,runBackgroundPresetLoad,now);check(latest&&latest->task&&latest->task->directory==owned&&latest->error.empty()&&!work.busy());
  bool cancelledAfterClose=false;
  {Work closing(executor);closing.request(1,workspace::PreviewIntent::Preview,now);check(!closing.poll(1,missing,[&](auto& task,const auto& cancelled){cancelledAfterClose=cancelled();return runBackgroundPresetLoad(task,cancelled);},now));}
  queued.back()();check(cancelledAfterClose&&!std::filesystem::exists(owned/"must-not-be-created"));
 }
 // Close while a worker is already in flight, rather than merely queued.
 {using Work=workspace::PreviewTask<BackgroundPresetLoad>;
  auto entered=std::make_shared<std::promise<void>>(),release=std::make_shared<std::promise<void>>();
  auto enteredFuture=entered->get_future();auto gate=release->get_future().share();
  auto done=std::make_shared<std::promise<bool>>();auto finished=done->get_future();
  auto closing=std::make_unique<Work>();const auto now=workspace::PreviewClock::now();closing->request(1,workspace::PreviewIntent::Preview,now);
  closing->poll(1,[owned]()->std::optional<BackgroundPresetLoad>{return BackgroundPresetLoad{owned/"closed-worker-must-not-create"};},[entered,gate,done](auto& task,const auto& cancelled){entered->set_value();gate.wait();const bool stopped=cancelled();const bool result=runBackgroundPresetLoad(task,cancelled);done->set_value(stopped&&!result);return result;},now);
  const bool started=enteredFuture.wait_for(std::chrono::seconds(5))==std::future_status::ready;
  auto closed=std::async(std::launch::async,[closing=std::move(closing)]()mutable{closing.reset();});
  const bool nonblocking=closed.wait_for(std::chrono::seconds(2))==std::future_status::ready;
  release->set_value();closed.get();const bool drained=finished.wait_for(std::chrono::seconds(5))==std::future_status::ready;
  check(started&&nonblocking&&drained&&finished.get()&&!std::filesystem::exists(owned/"closed-worker-must-not-create"));
 }
 std::cout<<"Background preset checks passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
