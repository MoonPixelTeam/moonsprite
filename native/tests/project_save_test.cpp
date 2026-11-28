#include "document.h"
#include "shell_thumbnail_check.h"
#include "document_snapshot.h"
#include "save_task.h"
#include "selection_tools.h"
#include "layer_compositor.h"
#include "project_encode.h"
#include "project_zip_writer.h"
#include "project_preview.h"
#include "project_file.h"
#include "project_import.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <chrono>
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <limits>
namespace moon {
struct RasterHistoryFixture {
 static void install(Document& d,timeline::Surface surface){
  auto state=d.timeline_.state();const auto owner=d.timeline_.resolveSurface(d.cel().id).source->id;
  auto found=std::find_if(state.cels.begin(),state.cels.end(),[&](const auto& c){return c.id==owner;});found->surface=std::move(surface);d.timeline_=timeline::Timeline(std::move(state));
 }
 static void absent(Document& d,bool all){auto state=d.timeline_.state();const auto frame=d.frame().id;state.cels.erase(std::remove_if(state.cels.begin(),state.cels.end(),[&](const auto& c){return all||c.frameId==frame;}),state.cels.end());d.timeline_=timeline::Timeline(std::move(state));}
 static void truncate(Document& d){const_cast<timeline::Surface*>(d.timeline_.resolveSurface(d.cel().id).surface)->pixels.pop_back();}
};
}
using namespace moon;
using namespace moon::project;
namespace {
void check(bool v,const char* message) {if(!v)throw std::runtime_error(message);}
std::shared_ptr<const Bytes> load(const std::filesystem::path& path) {
 std::ifstream f(path,std::ios::binary);if(!f)throw std::runtime_error("Missing fixture");
 return std::make_shared<const Bytes>(std::istreambuf_iterator<char>(f),std::istreambuf_iterator<char>());
}
Document imported(std::shared_ptr<const Bytes> bytes) {
 auto a=prepareEditableImport(readProjectManifest(bytes));PaletteState p;p.entries.clear();p.slots=a.palette.slots;p.nextId=a.palette.nextId;p.columns=a.palette.columns;
 for(const auto& e:a.palette.entries)p.entries.push_back({e.id,e.name,e.color});
 auto result=Document::fromImported(a.width,a.height,std::move(a.timeline),std::move(p),a.id,a.name,a.sourceArchive);result.selectLayer(a.activeLayerId);result.selectFrame(a.activeFrameId);result.setImportedLoop(a.loop);return result;
}
void same(const Document& d,const ReadManifest& m) {
 check(d.layer().visible==m.layers[0].visible&&d.layer().opacity==m.layers[0].opacity,"Layer properties changed");
 check(d.width()==m.width&&d.height()==m.height,"Canvas dimensions changed");
 check(d.pixels()==m.cels.at(0).surface->pixels&&d.pixels()==m.layers.at(0).surface->pixels,"Pixels or transparent RGB changed");
 check(d.layer().id==m.layers[0].id&&d.frame().id==m.frames[0].id&&d.cel().id==m.cels[0].id,"Stable identities changed");
 check(d.cel().layerId==m.cels[0].layerId&&d.cel().frameId==m.cels[0].frameId&&d.frame().duration==m.frames[0].duration,"Relationships changed");
 check(d.palette().entries.size()==m.palette.size()&&d.palette().slots==prepareEditablePalette(m).slots&&d.palette().order()==m.paletteOrder&&d.palette().nextId==m.nextColorId&&d.palette().columns==m.paletteColumns,"Palette structure changed");
 for(std::size_t i=0;i<m.palette.size();++i)check(d.palette().entries[i].id==m.palette[i].id&&d.palette().entries[i].color==m.palette[i].color,"Palette hidden entry or RGBA changed");
}
void dot(Document& d,int x,int y,Pixel color) {d.beginStroke({x,y},color);d.commitStroke();}
void checkOlderSaveBaseline(){
 Document live(4,2);dot(live,0,0,0xff123456);const auto captured=encodeEditableProject(live);
 dot(live,1,0,0xffabcdef);const auto pixels=live.pixels();const auto identity=live.identity(),revision=live.revision(),content=live.contentRevision(),history=live.historySize();
 live.acceptSaved(captured.projectId,captured.bytes,false);
 check(live.dirty()&&live.sourceArchive()==captured.bytes&&live.projectId()==captured.projectId,"Older save did not accept disk identity while keeping dirty");
 check(live.pixels()==pixels&&live.identity()==identity&&live.revision()==revision&&live.contentRevision()==content&&live.historySize()==history,"Older save changed live pixels/history/revisions");
 live.beginStroke({2,0},0xff998877);live.acceptSaved(captured.projectId,captured.bytes,false);check(live.active()&&live.dirty(),"Older save consumed live preview");
 bool rejected=false;try{live.acceptSaved(captured.projectId,captured.bytes);}catch(const std::logic_error&){rejected=true;}check(rejected&&live.active(),"Exact save accepted uncommitted preview");live.cancelStroke();
 rejected=false;try{live.acceptSaved("",{},false);}catch(const std::invalid_argument&){rejected=true;}check(rejected&&live.sourceArchive()==captured.bytes&&live.projectId()==captured.projectId&&live.dirty(),"Invalid acknowledgement changed disk baseline");
 live.undo();check(live.pixels()[1]==0&&live.dirty(),"Older baseline broke undo");live.redo();check(live.pixels()==pixels&&live.dirty(),"Older baseline broke redo");
 const auto latest=encodeEditableProject(live);live.acceptSaved(latest.projectId,latest.bytes);check(!live.dirty()&&live.historySize()==history&&live.sourceArchive()==latest.bytes,"Exact follow-up save did not clear only dirty");
}
void checkSparseFormatEncoding(){
 for(const bool tiled:{false,true})for(const bool withSource:{false,true}){
  Document d=withSource?imported(encodeEditableProject(Document(8,8)).bytes):Document(8,8);
  dot(d,0,0,0xff765432);d.addLinkedFrame(true);
  timeline::Surface surface;surface.width=tiled?130:2;surface.height=tiled?66:2;
  surface.offsetX=tiled?-129:-1;surface.offsetY=tiled?-65:-1;surface.storageOriginX=37;surface.storageOriginY=-42;
  surface.pixels.resize(std::size_t(surface.width)*surface.height);surface.pixels.back()=0xff112233;
  surface.pixels[std::size_t(surface.height-2)*surface.width+surface.width-2]=0x00030201;
  RasterHistoryFixture::install(d,surface);
  const auto history=d.historySize(),revision=d.revision(),content=d.contentRevision();const auto identity=d.identity();
  const auto owner=d.timeline().resolveSurface(d.cel().id).source->id;const auto link=d.cel().linkedCelId;
  const auto activeFrame=d.frame().id,activeLayer=d.layer().id;const bool dirty=d.dirty();
  auto verify=[&](std::shared_ptr<const Bytes> bytes,bool recovery){
   const auto m=readProjectManifest(bytes);Archive zip(bytes);
   check(m.width==8&&m.height==8&&m.activeFrameId==activeFrame&&m.activeLayerId==activeLayer,"Sparse encoder changed canvas/active identity");
   check(m.layers.size()==1&&m.cels.size()==2,"Sparse encoder changed structure");
   check(m.layers.front().surface&&m.layers.front().surface->width==surface.width&&m.layers.front().surface->height==surface.height&&m.layers.front().surface->offsetX==surface.offsetX&&m.layers.front().surface->offsetY==surface.offsetY&&m.layers.front().surface->pixels==surface.pixels,"Sparse active layer fallback clipped geometry/transparent RGB");
   for(const auto& c:m.cels){
    const auto original=std::find_if(d.timeline().state().cels.begin(),d.timeline().state().cels.end(),[&](const auto& value){return value.id==c.id;});
    check(original!=d.timeline().state().cels.end()&&c.layerId==original->layerId&&c.frameId==original->frameId&&c.linkedCelId==original->linkedCelId.value_or(""),"Sparse encoder changed cel/link identity");
    check(c.surface&&c.surface->width==surface.width&&c.surface->height==surface.height&&c.surface->offsetX==surface.offsetX&&c.surface->offsetY==surface.offsetY&&c.surface->pixels==surface.pixels,"Sparse cel raster clipped geometry/transparent RGB");
    check(c.surface->dataEncoding==(tiled?"sparse-tiles-v1":"raw"),"Sparse format changed legacy raw/tile choice");
    const auto encodedBytes=zip.read(c.surface->dataFile,1024*1024);
    const std::string expectedHex=tiled?"4d535431400001008200000042000000010000001000000080000000400000000200020028000000010203000000000000000000332211ff":"010203000000000000000000332211ff";
    Bytes oracle;for(std::size_t i=0;i<expectedHex.size();i+=2)oracle.push_back(std::uint8_t(std::stoul(expectedHex.substr(i,2),nullptr,16)));
    check(encodedBytes==oracle,"Sparse raster bytes differ from actual legacy encoder oracle");
    check(decodeRgba(encodedBytes,c.surface->dataEncoding,surface.width,surface.height,1024*1024)==surface.pixels,"Legacy raster bytes failed exact decode");
   }
   check((zip.entries().count("preview.png")!=0)==!recovery,"Recovery preview policy changed");
   if(!recovery){Document expected(8,8);dot(expected,0,0,0xff112233);check(zip.read("preview.png",1024*1024)==encodeProjectPreview(expected),"Sparse preview did not use world geometry");}
   auto reopened=imported(bytes);check(reopened.frame().id==activeFrame&&reopened.layer().id==activeLayer&&!reopened.dirty()&&!reopened.canUndo(),"Sparse reopen changed active identity or imported history");
   for(const auto& c:reopened.timeline().state().cels){const auto resolved=reopened.timeline().resolveSurface(c.id);check(resolved.surface&&resolved.surface->width==surface.width&&resolved.surface->height==surface.height&&resolved.surface->offsetX==surface.offsetX&&resolved.surface->offsetY==surface.offsetY&&resolved.surface->pixels==surface.pixels,"Sparse reopen changed world geometry or hidden RGB");check(resolved.surface->storageOriginX.value_or(0)==0&&resolved.surface->storageOriginY.value_or(0)==0,"Sparse reopen carried obsolete runtime history coordinates");}
   check(reopened.timeline().resolveSurface(reopened.cel().id).source->id==owner&&reopened.cel().linkedCelId==link,"Sparse reopen lost canonical owner/link");
   const auto reencoded=encodeRecoveryProject(reopened);const auto again=imported(reencoded.bytes);check(again.pixels()==reopened.pixels()&&again.cel().linkedCelId==link,"Sparse reopen-save-reopen changed bytes or links");
  };
  DocumentSnapshot snapshot(d);while(!snapshot.advance(d,std::chrono::steady_clock::now()+std::chrono::seconds(1))){}
  auto captured=snapshot.finish();
  verify(encodeEditableProject(captured).bytes,false);verify(encodeRecoveryProject(captured).bytes,true);
  const auto directory=std::filesystem::path("sparse-save-admission-test-owned");std::filesystem::create_directories(directory);
  const auto path=directory/"existing.moonsprite";Document existing(1,1);saveDocumentAtomic(existing,path);
  saveDocumentAtomic(captured,path);auto persisted=imported(load(path));check(persisted.pixels()==surface.pixels&&persisted.timeline().resolveSurface(persisted.cel().id).surface->offsetX==surface.offsetX&&persisted.cel().linkedCelId==link&&!captured.dirty(),"Formal sparse save could not reopen its exact owner");
  const auto previous=load(path);RasterHistoryFixture::truncate(captured);bool saveBlocked=false;try{saveDocumentAtomic(captured,path);}catch(const Error& error){saveBlocked=error.kind==ErrorKind::Corrupt;}
  check(saveBlocked&&*load(path)==*previous,"Malformed sparse snapshot replaced an existing usable project");
  const auto& after=*d.timeline().resolveSurface(d.cel().id).surface;
  check(d.identity()==identity&&d.historySize()==history&&d.revision()==revision&&d.contentRevision()==content&&d.dirty()==dirty&&d.timeline().resolveSurface(d.cel().id).source->id==owner&&d.cel().linkedCelId==link&&after.pixels==surface.pixels&&after.storageOriginX==37&&after.storageOriginY==-42,"Sparse encoding mutated owner/history/storage origin");
  Limits tiny;tiny.expandedBytes=16;bool limited=false;try{(void)encodeRecoveryProject(d,tiny);}catch(const Error& error){limited=error.kind==ErrorKind::Limit;}check(limited,"Sparse encoder ignored decoded raster budget");
 }
 Document malformed(8,8);RasterHistoryFixture::truncate(malformed);bool corrupt=false;try{(void)encodeRecoveryProject(malformed);}catch(const Error& error){corrupt=error.kind==ErrorKind::Corrupt;}check(corrupt,"Sparse encoder accepted malformed raster length");
}
void checkAbsentSlotEncoding(){
 for(bool source:{false,true})for(bool all:{false,true})for(int width:{2,130}){
  Document d(8,8);dot(d,0,0,0xff123456);d.addFrame();dot(d,1,0,0xff654321);
  if(source)d=imported(encodeEditableProject(d).bytes);
  RasterHistoryFixture::absent(d,all);
  d.setImportedLayerGeometry({{d.layer().id,{width,2,-7,9}}});
  const auto history=d.historySize(),revision=d.revision(),content=d.contentRevision(),count=d.timeline().state().cels.size();const auto dirty=d.dirty();
  for(int mode=0;mode<3;++mode){
   const auto encoded=mode==0?encodeEditableProject(d):mode==1?encodeRecoveryProject(d):encodeHistoryProject(d);
   const auto manifest=readProjectManifest(encoded.bytes);Archive zip(encoded.bytes);
   check(manifest.cels.size()==count,"Encoder materialized absent cel");
   check(manifest.activeFrameId==d.frame().id&&manifest.layers.size()==1,"Absent slot changed active identities");
   const auto& fallback=*manifest.layers.front().surface;
   check(fallback.width==width&&fallback.height==2&&fallback.offsetX==-7&&fallback.offsetY==9&&fallback.pixels==std::vector<Pixel>(width*2),"Absent layer fallback lost geometry or retained stale pixels");
   check(fallback.dataEncoding=="sparse-tiles-v1","Absent layer fallback differs from legacy runtime sparse encoding");
   check(zip.read(fallback.dataFile,1024).size()==24,"Empty fallback allocated dense resource");
   Bytes oracle{0x4d,0x53,0x54,0x31,64,0,1,0,std::uint8_t(width),0,0,0,2,0,0,0,0,0,0,0,0,0,0,0};
   check(zip.read(fallback.dataFile,1024)==oracle,"Absent fallback differs from legacy runtime sparse header");
   if(mode==0)check(zip.read("preview.png",1024*1024)==encodeProjectPreview(Document(8,8)),"Absent active preview retained old frame pixels");
   for(const auto& cel:manifest.cels)check(cel.frameId!=d.frame().id,"Missing active slot became a cel");
   if(source){const auto original=readProjectManifest(d.sourceArchive());for(const auto& cel:original.cels)if(cel.frameId==d.frame().id)check(!zip.entries().count(cel.surface->dataFile),"Removed active cel resource retained");}
  }
  Limits tiny;tiny.expandedBytes=8;bool limited=false;try{encodeRecoveryProject(d,tiny);}catch(const Error& e){limited=e.kind==ErrorKind::Limit;}check(limited,"Absent display ignored decoded pixel budget");
  check(d.historySize()==history&&d.revision()==revision&&d.contentRevision()==content&&d.dirty()==dirty&&d.timeline().state().cels.size()==count&&!d.activeSurfaceIfPresent(),"Absent encoding mutated live document");
 }
}
void checkRasterResourcePlan(){
 {Document blank(5,7);auto opened=imported(encodeEditableProject(blank).bytes);dot(opened,0,0,0xff123456);
  auto encoded=encodeEditableProject(opened);auto after=prepareEditableImport(readProjectManifest(encoded.bytes));check(after.timeline.cels[0].surface->pixels[0]==0xff123456,"Sparse-to-raw reopen save retained stale raster");
  opened=imported(encoded.bytes);
  dot(opened,0,0,0);
  check(prepareEditableImport(readProjectManifest(encodeEditableProject(opened).bytes)).timeline.cels[0].surface->pixels[0]==0,"Raw-to-sparse reopen save retained stale raster");
  opened.addFrame();auto multiple=imported(encodeEditableProject(opened).bytes);multiple.deleteFrame();check(prepareEditableImport(readProjectManifest(encodeEditableProject(multiple).bytes)).timeline.frames.size()==1,"Deleted cel archive payload retained");}

}

}
void projectRollbackOwnedCheck(){const auto folder=std::filesystem::current_path()/("moonsprite-rollback-test-"+std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64()));if(std::filesystem::exists(folder))throw std::runtime_error("Owned fixture exists");std::filesystem::create_directory(folder);
 {
  const auto root=folder/"rollback-owned";std::filesystem::create_directory(root);const auto path=root/"saved.moonsprite";BackupPolicy policy{true,10,30,root/"backups"};
  Document current(1,1);dot(current,0,0,0xff0000ff);current.setSourceFilePath(path);saveDocumentAtomic(current,path,policy);check(listProjectBackups(path,policy.directory).empty(),"First save must not invent a backup");const auto original=load(path);dot(current,0,0,0xffff0000);saveDocumentAtomic(current,path,policy);const auto records=listProjectBackups(path,policy.directory);check(records.size()==1&&*load(records[0].path)==*original,"Backup must contain previous committed file bytes");
  const auto identity=current.identity();const auto id=current.projectId();const auto name=current.name();const auto sourcePath=current.sourceFilePath();const auto history=current.historyPosition();const auto revision=current.contentRevision();auto previous=imported(load(records[0].path));check(current.rollbackProject(previous),"Real decoded backup restore failed");check(current.pixels()[0]==0xff0000ff&&current.identity()==identity&&current.projectId()==id&&current.name()==name&&current.sourceFilePath()==sourcePath&&current.dirty()&&current.historyPosition()==history+1&&current.contentRevision()>revision,"Rollback identity/path/history");current.undo();check(current.pixels()[0]==0xffff0000,"Rollback undo");current.redo();check(current.pixels()[0]==0xff0000ff&&current.identity()==identity&&current.sourceFilePath()==sourcePath,"Rollback redo");check(readProjectManifest(load(path)).cels[0].surface->pixels[0]==0xffff0000,"Rollback must not silently save");
  current.beginStroke({0,0},0xff00ff00);const auto activeHistory=current.historyPosition();check(!current.rollbackProject(previous)&&current.active()&&current.historyPosition()==activeHistory,"Active preview rejects rollback");current.cancelStroke();
  const auto beforeFailure=load(path);const auto beforeArchive=current.sourceArchive();const auto blocker=root/"blocked-root";{std::ofstream out(blocker);out<<"owned test blocker";}auto bad=policy;bad.directory=blocker;bool backupFailed=false;try{saveDocumentAtomic(current,path,bad);}catch(const std::exception&){backupFailed=true;}check(backupFailed&&*load(path)==*beforeFailure&&current.sourceArchive()==beforeArchive&&current.dirty(),"Backup failure preserves file and baseline");
  const auto disabledPath=root/"disabled.moonsprite";auto disabled=policy;disabled.enabled=false;Document noBackup(1,1);saveDocumentAtomic(noBackup,disabledPath,disabled);dot(noBackup,0,0,0xff112233);saveDocumentAtomic(noBackup,disabledPath,disabled);check(listProjectBackups(disabledPath,policy.directory).empty(),"Disabled backup created backup");
  // Rust retains supplementary Han in the display prefix; the Windows native
  // classifier formerly dropped it and could not discover these legacy backups.
  const auto unicodeProject=root/std::filesystem::path(U"\U00020000.moonsprite");
  const auto hash=backupPathHash(unicodeProject);
  const auto legacyGroup=policy.directory/std::filesystem::path(std::u32string(U"\U00020000-")+std::u32string(hash.begin(),hash.end()));
  std::filesystem::create_directories(legacyGroup);
  const auto legacyBackup=legacyGroup/"backup-owned.moonsprite";
  {std::ofstream file(legacyBackup,std::ios::binary);file<<"legacy-owned";}
  const auto foreignGroup=policy.directory/"foreign-0000000000000000";
  std::filesystem::create_directories(foreignGroup);
  {std::ofstream file(foreignGroup/"backup-owned.moonsprite");file<<"unrelated";}
  {std::ofstream file(legacyGroup/"backup-owned.pending");file<<"unpublished";}
  const auto unicodeRecords=listProjectBackups(unicodeProject,policy.directory);
  check(unicodeRecords.size()==1&&unicodeRecords[0].path==legacyBackup,"Supplementary Unicode legacy backup directory missing or foreign/pending backup included");
  const auto nativeGroup=policy.directory/"native-v1"/backupProjectDirectory(unicodeProject);
  std::filesystem::create_directories(nativeGroup);
  const auto nativeBackup=nativeGroup/"backup-native-owned.moonsprite";
  {std::ofstream file(nativeBackup);file<<"native-owned";}
  const auto combined=listProjectBackups(unicodeProject,policy.directory);
  check(combined.size()==2&&std::count_if(combined.begin(),combined.end(),[&](const auto& record){return record.path==legacyBackup;})==1&&std::count_if(combined.begin(),combined.end(),[&](const auto& record){return record.path==nativeBackup;})==1,"Legacy and native backups must coexist without duplicate records");
  // Keep owned fixtures: asynchronous retention may still be inspecting this directory.
 }
}
// Keep each independent fixture on its own stack frame: the combined Windows
// test frame exceeded the default 1 MiB before reaching the save assertions.
__declspec(noinline) void checkSymmetryPreviewStorage(){
 // Actual old previewSymmetryCenter changes session state only; committing persists once.
 {Document d(5,4);const auto initial=d.storedSymmetryCenter();const auto saveVersion=workspace::SaveVersion::capture(d);const auto revision=d.revision(),history=d.historyPosition();const bool dirty=d.dirty();d.previewSymmetryCenter({.5,1.5});check(d.symmetryCenter().x==.5&&d.storedSymmetryCenter().x==initial.x&&d.revision()==revision&&d.historyPosition()==history&&d.dirty()==dirty,"Symmetry live preview does not commit metadata");check(saveVersion.matches(d),"Session symmetry preview does not invalidate save acknowledgement");
  auto checkStored=[&](const EncodedProject& encoded,SymmetryCenter expected){auto loaded=prepareEditableImport(readProjectManifest(encoded.bytes));check(loaded.symmetryCenter&&loaded.symmetryCenter->first==expected.x&&loaded.symmetryCenter->second==expected.y,"Unconfirmed symmetry preview excluded from encoded document");};
  checkStored(encodeEditableProject(d),initial);checkStored(encodeRecoveryProject(d),initial);checkStored(encodeHistoryProject(d),initial);DocumentSnapshot frozen(d);d.previewSymmetryCenter({1,2});check(frozen.matches(d),"Uncommitted center preview does not invalidate persistent snapshot");while(!frozen.advance(d,std::chrono::steady_clock::now()+std::chrono::seconds(1))){}auto frozenDocument=frozen.finish();checkStored(encodeEditableProject(frozenDocument),initial);d.previewSymmetryCenter({.5,1.5});
  // Cancel/lock-release keeps the session preview; no stored center/revision change.
  check(d.symmetryCenter().x==.5&&d.revision()==revision,"Encoding does not settle symmetry preview");d.setSymmetryCenter(d.symmetryCenter());check(d.revision()==revision+1&&d.symmetryCenter().x==.5&&d.storedSymmetryCenter().x==.5,"Symmetry release commits preview to document once");checkStored(encodeEditableProject(d),{.5,1.5});check(!saveVersion.matches(d),"Committed symmetry center invalidates old save acknowledgement");
  d.previewSymmetryCenter({2,3});d.setImportedSymmetryCenter({1.25,2.75});check(d.symmetryCenter().x==1.25&&d.storedSymmetryCenter().y==2.75,"Imported center replaces transient preview without quantizing");bool rejected=false;try{d.previewSymmetryCenter({std::numeric_limits<double>::infinity(),0});}catch(const std::invalid_argument&){rejected=true;}check(rejected&&d.symmetryCenter().x==1.25,"Invalid preview rejected without changing center");
 }
}
__declspec(noinline) void checkSymmetryPreviewRollback(){
 Document live(5,4),backup(3,6);live.setImportedSymmetryCenter({1.25,2.75});backup.setImportedSymmetryCenter({.75,4.25});live.previewSymmetryCenter({4,3});backup.previewSymmetryCenter({2,1});
 const auto identity=live.identity();const auto history=live.historyPosition();check(live.rollbackProject(backup),"Rollback with live and backup symmetry previews");check(live.identity()==identity&&live.historyPosition()==history+1&&live.width()==3&&live.symmetryCenter().x==.75&&live.symmetryCenter().y==4.25,"Rollback rebuilds session center from backup document, ignoring both previews");
 auto center=prepareEditableImport(readProjectManifest(encodeEditableProject(live).bytes)).symmetryCenter;check(center&&center->first==.75&&center->second==4.25,"Rollback persisted center matches visible restored center");
 live.previewSymmetryCenter({2,2});live.undo();check(live.width()==5&&live.symmetryCenter().x==1.25&&live.symmetryCenter().y==2.75&&live.historyPosition()==history,"Undo rollback resets session center from prior document");
 live.previewSymmetryCenter({3,1});live.redo();check(live.width()==3&&live.symmetryCenter().x==.75&&live.symmetryCenter().y==4.25,"Redo rollback clears later session preview");
 live.previewSymmetryCenter({2.5,1.5});const auto revision=live.revision(),position=live.historyPosition();bool reject=true;live.setRecordingSession({}, {},[&](const timelapse::Settings&){if(reject){reject=false;throw std::runtime_error("Owned rollback settings refusal");}});bool failed=false;try{live.rollbackProject(backup);}catch(const std::runtime_error&){failed=true;}check(failed&&live.revision()==revision&&live.historyPosition()==position&&live.symmetryCenter().x==2.5&&live.storedSymmetryCenter().x==.75,"Rejected rollback preserves preview, document center and history");live.setRecordingSession({},{});
 live.beginStroke({0,0},0xff123456);check(!live.rollbackProject(backup)&&live.symmetryCenter().x==2.5,"Active edit rollback refusal preserves symmetry preview");live.cancelStroke();
}
__declspec(noinline) void checkPaintRoundtrip(){
 {Document d(1,1);d.setSelectedFramesDisabled(true);d.addFrame();d.selectFrame(d.timeline().state().frames.front().id);auto encoded=encodeEditableProject(d);auto manifest=readProjectManifest(encoded.bytes);check(manifest.frames[0].disabled&&!manifest.frames[1].disabled,"Disabled manifest flags");auto opened=imported(encoded.bytes);check(opened.timeline().state().frames[0].disabled&&!opened.timeline().state().frames[1].disabled,"Disabled frame reopen");opened.setSelectedFramesDisabled(false);check(!readProjectManifest(encodeEditableProject(opened).bytes).frames[0].disabled,"Disabled flag removal");}

 {Document d(2,1);dot(d,0,0,0xff112233);d.addLayer();dot(d,1,0,0x80445566);d.addLayer();dot(d,0,0,0xff778899);auto hidden=d.layer().id;d.setLayerVisible(false);d.addFrame();std::vector<std::vector<Pixel>> expected;for(const auto& f:d.timeline().state().frames)expected.push_back(compositeNormalRegion(d.timeline(),f.id,{0,0,2,1}));d.mergeVisibleLayers();auto saved=prepareEditableImport(readProjectManifest(encodeEditableProject(d).bytes));check(saved.timeline.layers.size()==2&&saved.timeline.layers[1].id==hidden&&!saved.timeline.layers[1].visible,"Visible merge save hidden layer");timeline::Timeline t(saved.timeline);for(std::size_t i=0;i<expected.size();++i)check(compositeNormalRegion(t,t.state().frames[i].id,{0,0,2,1})==expected[i],"Visible merge save every frame");}

 checkSymmetryPreviewStorage();checkSymmetryPreviewRollback();
 {Document d(5,4);d.setSymmetryCenter({1.5,2.5});auto saved=prepareEditableImport(readProjectManifest(encodeEditableProject(d).bytes));check(saved.symmetryCenter && saved.symmetryCenter->first==1.5 && saved.symmetryCenter->second==2.5,"Symmetry center project roundtrip");auto recovered=prepareEditableImport(readProjectManifest(encodeRecoveryProject(d).bytes));check(recovered.symmetryCenter && recovered.symmetryCenter==saved.symmetryCenter,"Symmetry center recovery roundtrip");}
 {Document d(20,20);ShapeSpec s;s.kind=ShapeKind::RectangleOutline;s.bounds={3,4,10,10};s.strokeWidth=2;const auto clean=d.pixels();check(d.beginShapePreview() && d.updateShapePreview(s,0xff0000ff),"Shape independent preview");const auto preview=*d.gradientPreviewPixels();check(std::count(preview.begin(),preview.end(),0xff0000ff)==64 && preview[6*20+5]==0 && preview[8*20+4]==0xff0000ff,"Legacy inward rectangle width2 fixture");check(d.pixels()==clean && !d.dirty() && d.historySize()==0,"Shape preview leaves document clean");check(d.commitShapePreview() && d.historySize()==1,"Shape one history");d.undo();check(d.pixels()==clean,"Shape undo");d.redo();check(d.pixels()==preview,"Shape redo");s.strokeWidth=64;d.beginShapePreview();d.updateShapePreview(s,0xff00ff00);check(std::count(d.gradientPreviewPixels()->begin(),d.gradientPreviewPixels()->end(),0xff00ff00)==100,"Narrow shape thick fill");d.cancelShapePreview();check(d.pixels()==preview && d.historySize()==1,"Shape cancel keeps baseline");}
 {Document d(8,6);ShapeSpec s;s.kind=ShapeKind::Line;s.start={0,0};s.end={7,2};s.brush={1,100,BrushShape::Round};d.beginShapePreview();d.updateShapePreview(s,0x800000ff);const auto& p=*d.gradientPreviewPixels();const int ys[]{0,0,1,1,1,2,2,2};for(int x=0;x<8;++x)check(p[ys[x]*8+x]==0x800000ff,"Legacy balanced stair line");const auto forward=p;d.cancelShapePreview();std::swap(s.start,s.end);d.beginShapePreview();d.updateShapePreview(s,0x800000ff);check(*d.gradientPreviewPixels()==forward,"Balanced line reversal");d.cancelShapePreview();d.commitSelection({},SelectionMask{3,1,3,2,{}});d.beginShapePreview();d.updateShapePreview(s,0xff00ff00);check((*d.gradientPreviewPixels())[1*8+2]==0 && (*d.gradientPreviewPixels())[1*8+3]==0xff00ff00,"Line clipped output selection");d.cancelShapePreview();d.setLayerLocked(true);check(!d.beginShapePreview(),"Locked shape rejected");d.setLayerLocked(false);d.setLayerVisible(false);check(!d.beginShapePreview(),"Hidden shape rejected");}
 {Document d(5,5);ShapeSpec s;s.kind=ShapeKind::RectangleOutline;s.bounds={-2,-2,5,5};d.beginShapePreview();d.updateShapePreview(s,0xff0000ff);check((*d.gradientPreviewPixels())[0]==0 && (*d.gradientPreviewPixels())[2]==0xff0000ff,"Offcanvas nonrotated contour is not canvas border");d.cancelShapePreview();s.kind=ShapeKind::Rectangle;s.bounds={0,0,5,5};d.beginShapePreview();d.updateShapePreview(s,0x00112233);d.commitShapePreview();check(d.pixels()[0]==0x00112233,"Shape transparent paint retains source RGB");dot(d,4,4,0xff0000ff);d.addLinkedFrame();const auto alias=d.frame().id,source=d.timeline().state().frames.front().id;d.beginShapePreview();d.updateShapePreview(s,0xff998877);d.commitShapePreview();d.selectFrame(source);check(d.pixels()[0]==0xff998877,"Shape canonical linked target");d.undo();check(d.frame().id==alias && d.pixels()[0]==0x00112233,"Shape undo restores initiating alias");}
 {ShapeSpec s;ShapeDragGeometry drag;s.start={8,8};drag.update(s,{11,10},true,true,false);check(s.bounds.x==5 && s.bounds.y==5 && s.bounds.width==7 && s.bounds.height==7,"Shape Shift Ctrl inclusive square");drag.update(s,{11,10},false,false,true);const auto before=s.bounds;drag.update(s,{10,11},false,false,true);check(s.bounds.width==before.width && s.bounds.height==before.height && s.bounds.angle!=0,"Shape Alt frozen rotation");check(constrainShapeLine({0,0},{5,3}).x==5 && constrainShapeLine({0,0},{5,3}).y==5,"Shape line Shift axis projection");}
 // gradient.test.ts: integer-coordinate ramp, source-over, clip-only selection,
 // unchanged preview document, one confirmation edit, and cancellation.
 {Document g(5,1);GradientSpec s;s.start={0,0};s.end={4,0};s.first=0xff0000ff;s.last=0xffff0000;const auto clean=g.pixels();const auto revision=g.contentRevision();check(g.beginGradient({0,0}) && g.updateGradient(s,{}),"Gradient begins");check(g.gradientContextValid(),"Pending gradient context valid");check(g.pixels()==clean && !g.dirty() && g.historySize()==0 && g.contentRevision()==revision,"Gradient preview mutates document");const auto preview=*g.gradientPreviewPixels();check(preview[0]==s.first && preview[2]==0xff800080 && preview[4]==s.last,"Legacy linear pixels");check(g.commitGradient() && g.historySize()==1,"Gradient single history");g.undo();check(g.pixels()==clean,"Gradient undo");g.redo();check(g.pixels()==preview,"Gradient redo");const auto h=g.historySize();g.beginGradient({0,0});g.updateGradient(s,{});g.cancelGradient();check(g.pixels()==preview && g.historySize()==h,"Gradient cancel");}
 {Document g(5,2);GradientSpec s;s.end={4,0};s.first=0xff0000ff;s.last=0xffff0000;g.beginGradient({0,0});g.updateGradient(s,{});check(g.gradientContextValid(),"IO gradient context initially valid");g.previewSelection(SelectionMask{0,0,1,1,{}});check(!g.gradientContextValid(),"IO gradient context rejects selection change");g.cancelGradient();check(!g.gradientContextValid(),"IO gradient context rejects absent preview");g.previewSelection({});g.beginGradient({0,0});g.setLayerLocked(true);check(!g.gradientContextValid(),"IO gradient context rejects locked layer");}
 {Document g(5,1);g.commitSelection({},SelectionMask{0,0,5,1,{1,0,0,0,1}});GradientSpec s;s.end={4,0};s.first=0xff0000ff;s.last=0xffff0000;check(g.beginGradient({0,0}) && g.updateGradient(s,{}),"Masked gradient");check((*g.gradientPreviewPixels())[4]==s.last && (*g.gradientPreviewPixels())[1]==0,"Gradient selection clips output without blocking flood");g.cancelGradient();check(!g.beginGradient({1,0}),"Gradient rejects unselected seed");}
 {Document g(3,1);g.fillPixels({0,0},0x00112233);WandOptions o;o.tolerance=255;GradientSpec s;s.end={2,0};s.first=0;s.last=0xff0000ff;g.beginGradient({0,0},o);g.updateGradient(s,o);check((*g.gradientPreviewPixels())[0]==0x00112233 && (*g.gradientPreviewPixels())[1]==0x800000ff,"Transparent RGB and normalized ramp");g.cancelGradient();s.stops={{0,0},{1,0xff0000ff}};g.beginGradient({0,0},o);g.updateGradient(s,o);check((*g.gradientPreviewPixels())[1]==0x80000080,"Freeform keeps transparent RGB");}
 {GradientSpec ellipse;ellipse.start={0,0};ellipse.end={8,4};ellipse.radial=true;ellipse.first=0xff000000;ellipse.last=0xffffffff;
  GradientSampler sample(ellipse);check(sample.sample(4,2)==ellipse.first&&sample.sample(8,2)==ellipse.last&&sample.sample(4,4)==ellipse.last,"DR-006 ellipse center and both axes");
  ellipse.angle=90;GradientSampler rotated(ellipse);check(rotated.sample(4,6)==ellipse.last&&rotated.sample(4,4)==0xff808080,"DR-006 rotated independent axes");
  ellipse.angle=0;ellipse.end={4,0};GradientSampler flat(ellipse);check(flat.sample(2,0)==ellipse.first&&flat.sample(0,0)==ellipse.last&&flat.sample(2,1)==ellipse.last,"DR-006 zero axis stays finite");
 }
 {GradientSpec s;s.start={0,0};s.end={8,4};s.radial=true;GradientSampler radial(s);check(radial.sample(4,2)==s.first && radial.sample(0,2)==s.last,"Legacy bounding radial ellipse");GradientDragGeometry drag;drag.update(s,{8,4},false,false,false);drag.update(s,{8,4},false,false,true);drag.update(s,{4,6},false,false,true);check(std::abs(s.angle-63.4349488229)<.00001,"Radial Alt rotation");const auto rotated=resolveGradientGeometry(s);drag.update(s,{5,7},false,false,false);check(resolveGradientGeometry(s).center.x==rotated.center.x && resolveGradientGeometry(s).radiusX==rotated.radiusX,"Alt release preserves ellipse");s.radial=false;s.start={2,3};s.end={-5,7};s.stops={{0,0xff000000},{.3,0xff0000ff},{1,0xffffffff}};for(int d=1;d<=8;++d){s.dither=d;GradientSampler sampler(s);Pixel row[17];sampler.row(-3,-8,9,row);for(int x=-8;x<9;++x)check(row[x+8]==sampler.sample(x,-3),"Legacy phase span equals point sampler");}check(gradientDitherStage(2,1,0)==8 && gradientDitherStage(2,0,1)==12 && gradientDitherStage(3,1,0)==32,"Legacy Bayer expansion");}
 {Document f(5,3);dot(f,2,0,0xff0000ff);dot(f,2,1,0xff0000ff);dot(f,2,2,0xff0000ff);const auto before=f.pixels();const auto h=f.historySize();check(f.fillPixels({0,1},0xff112233),"Bucket empty connected region");check(f.historySize()==h+1 && f.pixels()[4]==0 && f.pixels()[5]==0xff112233,"Bucket barrier/single history");f.undo();check(f.pixels()==before,"Bucket run undo");f.redo();check(f.pixels()[5]==0xff112233,"Bucket run redo");}
 {Document f(3,3);dot(f,0,0,0xff0000ff);dot(f,1,1,0xff0000ff);f.addLayer();timeline::Surface target;target.width=target.height=3;target.pixels.resize(9);RasterHistoryFixture::install(f,std::move(target));WandOptions o;o.visibleLayers=true;o.connectivity=8;check(f.fillPixels({0,0},0xff0000aa,o),"Visible layer source");check(f.pixels()[0]==0xff0000aa && f.pixels()[4]==0xff0000aa && f.pixels()[8]==0,"Visible eight connected fill");}
 {Document f(5,1);dot(f,0,0,0xff101010);dot(f,1,0,0xff151515);dot(f,3,0,0xff101010);WandOptions o;o.tolerance=5;o.contiguous=false;check(f.fillPixels({0,0},0xff998877,o),"Tolerance/global fill");check(f.pixels()[1]==0xff998877 && f.pixels()[3]==0xff998877 && f.pixels()[2]==0,"Tolerance max-channel matching");f.undo();f.commitSelection({},SelectionMask{0,0,5,1,{1,0,0,1,1}});o.contiguous=true;o.tolerance=255;f.fillPixels({0,0},0xff998877,o);check(f.pixels()[3]==0xff101010,"Selection is flood barrier, not just output clip");check(!f.fillPixels({1,0},0xff998877,o),"Seed outside selection rejected");}
 {Document f(10,10);for(int y=2;y<=7;++y)for(int x=2;x<=7;++x)if((x==2 || x==7 || y==2 || y==7) && !(y==2 && (x==4 || x==5)))dot(f,x,y,0xff0000ff);WandOptions o;o.gapClosing=true;f.fillPixels({4,4},0xff00ff00,o);check(f.pixels()[0]==0 && f.pixels()[24]==0xff00ff00 && f.pixels()[23]==0xff0000ff,"Legacy virtual gap bridge reinclusion");}
 {Document f(2,1);dot(f,0,0,0xff0000ff);f.fillPixels({0,0},0x8000ff00);check(f.pixels()[0]==brushComposite(0xff0000ff,0x8000ff00,100),"Fill alpha source-over");f.fillPixels({0,0},0x00112233);check(f.pixels()[0]==0x00112233,"Transparent fill preserves source RGB");f.setLayerLocked(true);const auto h=f.historySize();check(!f.fillPixels({1,0},0xff123456) && f.historySize()==h,"Locked fill rejected");f.setLayerLocked(false);f.setLayerVisible(false);check(!f.fillPixels({1,0},0xff123456),"Hidden fill rejected");}
 {Document f(512,512);f.fillPixels({0,0},0xff123456);check(f.historyBytes()<512*48 && f.pixels().back()==0xff123456,"Compact uniform run history");f.undo();check(f.pixels().back()==0,"Compact undo");f.redo();check(f.pixels().back()==0xff123456,"Compact redo");}
 {Document f(2,1);dot(f,0,0,0xff998877);f.addLinkedFrame();const auto alias=f.frame().id,source=f.timeline().state().frames.front().id;f.selectFrameHeader(source);f.selectFrameHeader(alias,1);f.fillPixels({1,0},0xff123456);f.selectFrame(source);check(f.pixels()[1]==0xff123456,"Canonical linked fill shared");f.undo();check(f.frame().id==alias && f.pixels()[1]==0,"Linked fill undo alias target");}

}

__declspec(noinline) void checkSelectionTransformRoundtrip(){
 {
  Document d(2,2);dot(d,0,0,0xff123456);d.setLayerAutoLinkAnimationCels(d.layer().id,true);d.addFrame(true);
  const auto encoded=encodeEditableProject(d).bytes;const auto m=readProjectManifest(encoded);const auto restored=imported(encoded);
  check(m.layers[0].autoLinkAnimationCels && restored.layer().autoLinkAnimationCels && restored.cel().linkedCelId,"Auto-link metadata/link save roundtrip");
  check(imported(encodeRecoveryProject(d).bytes).layer().autoLinkAnimationCels,"Auto-link recovery roundtrip");
 // project-format-encode.ts omits the flag when disabled, even for a reopened source archive.
 auto disabled=imported(encoded);const auto history=disabled.historyPosition();
 disabled.setLayerAutoLinkAnimationCels(disabled.layer().id,false);
 check(!disabled.layer().autoLinkAnimationCels&&disabled.cel().linkedCelId&&disabled.historyPosition()==history+1,"Disable auto-link retains existing link and one edit");
 const auto disabledBytes=encodeEditableProject(disabled).bytes;
 check(!readProjectManifest(disabledBytes).layers[0].autoLinkAnimationCels&&!imported(disabledBytes).layer().autoLinkAnimationCels,"Disabled auto-link resurrected from imported archive");
 check(!imported(encodeRecoveryProject(disabled).bytes).layer().autoLinkAnimationCels,"Disabled auto-link resurrected in recovery");
 disabled.undo();check(imported(encodeEditableProject(disabled).bytes).layer().autoLinkAnimationCels,"Auto-link Undo save roundtrip");
 disabled.redo();check(!imported(encodeEditableProject(disabled).bytes).layer().autoLinkAnimationCels&&disabled.cel().linkedCelId,"Auto-link Redo save retains existing link");

 }

 // Legacy selection brush: solid footprints, Euclidean sampling and finite visited keys.
 SelectionBrushStroke brushStroke;brushStroke.collect(16,16,{1,1},{-4,-4},{1,0,BrushShape::Round});check(!brushStroke.outsidePreview.empty() && brushStroke.visited.size()==2 && !selectionContains(brushStroke.mask(16),15,15),"Selection brush outside preview leaked into mask");
 SelectionBrushStroke squareStroke;squareStroke.collect(10,10,{5,5},{5,5},{2,0,BrushShape::Square});check(squareStroke.visited.size()==4 && selectionContains(squareStroke.mask(10),4,4) && !selectionContains(squareStroke.mask(10),6,5),"Even selection brush anchor/opacity");squareStroke.collect(10,10,{5,5},{5,5},{2,100,BrushShape::Square});check(squareStroke.visited.size()==4,"Selection brush duplicate coverage");
 SelectionBrushStroke lineStroke;lineStroke.collect(10,10,{5,5},{5,5},{5,100,BrushShape::Line},90);check(lineStroke.visited.size()==5 && selectionContains(lineStroke.mask(10),5,3) && selectionContains(lineStroke.mask(10),5,7) && !selectionContains(lineStroke.mask(10),4,5),"Rotated selection line footprint");
 SelectionBrushStroke sampled;sampled.collect(10,10,{0,0},{4,2},{1,100,BrushShape::Round});check(sampled.visited.size()==5 && selectionContains(sampled.mask(10),2,1) && selectionContains(sampled.mask(10),4,2),"Euclidean selection brush sampling");
 Document brushDoc(10,10);const auto brushPixels=brushDoc.pixels();brushDoc.commitSelection({},squareStroke.mask(10));check(!brushDoc.dirty() && brushDoc.historySize()==1 && brushDoc.pixels()==brushPixels,"Selection brush history/pixels");auto brushBefore=brushDoc.selection();brushDoc.commitSelection(brushBefore,combineSelection(brushBefore,lineStroke.mask(10),2));check(!selectionContains(brushDoc.selection(),5,5) && selectionContains(brushDoc.selection(),4,4),"Brush subtraction");brushDoc.undo();check(selectionContains(brushDoc.selection(),5,5) && !brushDoc.dirty(),"Brush view history undo");

 // Exact legacy selectionTransformCells oracle (tools.test.ts patterned RGBA source).
 SelectionClipboard transformSource;transformSource.width=transformSource.height=7;transformSource.mask.assign(49,1);transformSource.pixels.resize(49);for(unsigned i=0;i<49;++i)transformSource.pixels[i]=i%7==0?0:(i%5==0?0x80000000u:0xff000000u)|((i*123457u)&0xffffff);
 struct TransformCase{SelectionTransform target;bool optimized;std::size_t count;std::uint32_t hash;};const std::array<TransformCase,4> transformCases{{{{12,12,7,7,23},false,42,1017790760u},{{12,12,7,7,45},true,36,3492392865u},{{-4,2,11,9,-37},true,58,438117750u},{{20,18,11,9,48},false,84,1099605380u}}};SelectionRotSpriteSource sampler(transformSource);
 for(const auto& test:transformCases){auto cells=test.optimized?rotSpriteSelectionCells(transformSource,test.target,40,40,sampler):fastSelectionTransformCells(transformSource,test.target,40,40);std::sort(cells.begin(),cells.end(),[](auto a,auto b){return a.y*40+a.x<b.y*40+b.x;});std::uint32_t hash=2166136261u;for(auto cell:cells){hash=(hash^std::uint32_t(cell.y*40+cell.x))*16777619u;hash=(hash^cell.value)*16777619u;}check(cells.size()==test.count && hash==test.hash,"Selection transform differs from actual legacy pixel oracle");}
 auto resized=resizeSelectionTransform({2,2,3,2},{4,0},"e",false,false,false);check(resized.x==2 && resized.width==7,"Resize fixed opposite anchor");resized=resizeSelectionTransform({2,2,3,2},{-5,0},"e",false,false,false);check(resized.x==0 && resized.width==2 && resized.flipHorizontal && resized.flipOriginX==0,"Cross-boundary resize mirror axis");resized=resizeSelectionTransform({2,2,3,2},{2,0},"e",true,true,false);check(resized.width==6 && resized.height==4,"Integer proportional resize");
 resized=resizeSelectionTransform({2,2,3,2},{2,0},"e",false,false,true);check(resized.x==0 && resized.width==7 && resized.y==2 && resized.height==2,"Alt center resize pivot");check(selectionTransformHit({2,2,8,6},{10,8},.1)=="se" && selectionTransformHit({2,2,8,6},{11.6,.4},.1)=="rotate-ne","Transform hit priority");

 // selection.test.ts: creation samples pixel centers; releasing Alt retains the rotated center.
 const auto rounded=rotatedMarqueeSelection({2,2,6,6},12,12,false,3);check(rounded && !selectionContains(rounded,2,2) && selectionContains(rounded,4,4),"Rounded marquee pixel centers");
 const auto rotatedEllipse=rotatedMarqueeSelection({2,2,6,4,90},12,12,true);check(rotatedEllipse && rotatedEllipse->width==4 && rotatedEllipse->height==6,"Rotated ellipse pixel centers");
 const auto marqueeResize=resizeRotatedMarquee({2,2,6,4,90},{0,2},1,1,false);check(marqueeResize.width==10 && marqueeResize.height==4 && marqueeResize.x==0,"Alt release local centered resize");
 const auto customCentered=resizeSelectionTransform({2,2,8,6},{3,0},"e",false,false,true,TransformPoint{4.5,4.5});const auto anchored=transformPoint(customCentered,(4.5-2)/8,(4.5-2)/6);check(std::abs(anchored.x-4.5)<1e-8 && std::abs(anchored.y-4.5)<1e-8,"Alt resize preserves chosen pixel pivot");
 // Legacy selection.ts projective quad and shear roundtrip, including a stable-source cancellation.
 SelectionTransform quadTarget{2,2,4,4};quadTarget.quad=std::array<TransformPoint,4>{{{2,2},{7,1},{6,7},{1,6}}};
 for(auto uv:std::array<TransformPoint,3>{{{0,0},{.25,.75},{1,1}}}){const auto mapped=transformPoint(quadTarget,uv.x,uv.y),inverse=transformLocalPoint(quadTarget,mapped);check(std::abs(inverse.x-(2+4*uv.x))<1e-8 && std::abs(inverse.y-(2+4*uv.y))<1e-8,"Projective quad inverse parity");}
 auto sheared=shearSelectionTransform({2,2,8,6},{3,0},'n',{6,5});check(std::abs(transformPoint(sheared,.5,.5).x-6)<1e-8 && std::abs(transformPoint(sheared,0,0).x-5)<1e-8 && std::abs(transformPoint(sheared,0,1).x+1)<1e-8,"Shear about fixed center legacy positions");
 Document quadDoc(12,12);dot(quadDoc,3,3,0xff123456);quadDoc.commitSelection({},SelectionMask{2,2,4,4,{}});const auto quadPixels=quadDoc.pixels();const auto quadHistory=quadDoc.historySize();quadDoc.beginSelectionContentMove();quadDoc.transformFloatingPaste(quadTarget);quadDoc.cancelFloatingPaste();check(quadDoc.pixels()==quadPixels && quadDoc.historySize()==quadHistory,"Quad cancellation restores source pixels/history");
 Document transformDoc(12,10);dot(transformDoc,2,2,0x80443322);dot(transformDoc,3,2,0xff778899);transformDoc.commitSelection({},SelectionMask{2,2,2,2,{}});transformDoc.markSaved();const auto transformOriginal=transformDoc.pixels();const auto transformHistory=transformDoc.historySize();transformDoc.beginSelectionContentMove();transformDoc.transformFloatingPaste({-8,-7,6,4,45},true);transformDoc.transformFloatingPaste({3,3,4,4});transformDoc.transformFloatingPaste({2,2,2,2});check(transformDoc.pixels()==transformOriginal && transformDoc.historySize()==transformHistory && !transformDoc.dirty(),"Transform sampled accumulated preview/offcanvas source");transformDoc.transformFloatingPaste({3,3,4,4});transformDoc.cancelFloatingPaste();check(transformDoc.pixels()==transformOriginal && transformDoc.selection()->x==2,"Transform cancel source/mask");transformDoc.beginSelectionContentMove();transformDoc.transformFloatingPaste({3,3,4,4});transformDoc.commitFloatingPaste();check(transformDoc.historySize()==transformHistory+1 && transformDoc.pixels()[3*12+3]==0x80443322,"Transform single transaction/composite");transformDoc.undo();check(transformDoc.pixels()==transformOriginal && transformDoc.selection()->x==2,"Transform undo");transformDoc.redo();check(transformDoc.pixels()[3*12+3]==0x80443322,"Transform redo");
 Document transformLinked(10,10);dot(transformLinked,2,2,0x80443322);transformLinked.addLinkedFrame();const auto transformFrame=transformLinked.frame().id;transformLinked.selectFrameHeader(transformLinked.timeline().state().frames.front().id);transformLinked.selectFrameHeader(transformFrame,2);transformLinked.commitSelection({},SelectionMask{2,2,2,2,{}});const auto canonicalHistory=transformLinked.historySize();transformLinked.beginSelectionContentMove(false,true);transformLinked.transformFloatingPaste({4,4,4,4,90});transformLinked.commitFloatingPaste();check(transformLinked.historySize()==canonicalHistory+1 && transformLinked.pixels()[4*10+7]==0x80443322,"Transform canonical source dedup");transformLinked.undo();check(transformLinked.frame().id==transformFrame && transformLinked.pixels()[2*10+2]==0x80443322,"Transform linked undo");
}

__declspec(noinline) void checkLayerAnimationRoundtrip(){
 // Ordinary multi-layer single-frame migration: pixels stay on their owned cel,
 // structural history restores ordering/selection, and ZIP roundtrip retains all layers.
 Document multi(4,3);const auto bottom=multi.layer().id;dot(multi,0,0,0xff0000ff);multi.addLayer();const auto top=multi.layer().id;dot(multi,0,0,0xffff0000);
 multi.selectLayer(bottom);check(multi.pixels()[0]==0xff0000ff,"Layer pixels leaked");multi.undo();check(multi.layer().id==top && multi.pixels()[0]==0,"Pixel undo targeted selected layer instead of recorded cel");multi.redo();
 multi.moveLayer(1);check(multi.timeline().state().layers[1].id==top,"Layer reorder failed");multi.undo();check(multi.timeline().state().layers[0].id==top,"Reorder undo failed");multi.redo();
 check(compositeNormalRegion(multi.timeline(),multi.frame().id,{0,0,1,1})[0]==0xff0000ff,"Layer composition order differs");
 multi.setLayerLocked(true);dot(multi,1,0,0xffffffff);check(multi.pixels()[1]==0,"Locked layer accepted pixels");multi.deleteLayer();check(multi.timeline().state().layers.size()==2,"Locked layer deleted");multi.setLayerLocked(false);
 multi.setLayerVisible(false);dot(multi,1,0,0xffffffff);check(multi.pixels()[1]==0,"Hidden layer accepted pixels");multi.setLayerVisible(true);
 multi.deleteLayer();check(multi.layer().id==bottom && multi.timeline().state().layers.size()==1,"Delete selection failed");multi.undo();check(multi.layer().id==top && multi.pixels()[0]==0xffff0000,"Delete undo lost pixels");multi.redo();multi.undo();
 const auto multiArchive=encodeEditableProject(multi);const auto multiManifest=readProjectManifest(multiArchive.bytes);check(multiManifest.layers.size()==2 && multiManifest.activeLayerId==top,"Save omitted layers or selection");
 auto multiPrepared=prepareEditableImport(multiManifest);auto reopened=Document::fromImported(4,3,std::move(multiPrepared.timeline),multi.palette(),multiPrepared.id,multiPrepared.name,multiPrepared.sourceArchive);reopened.selectLayer(multiPrepared.activeLayerId);
 check(reopened.layer().id==top && reopened.pixels()[0]==0xffff0000,"Roundtrip active cel mismatch");reopened.selectLayer(bottom);check(reopened.pixels()[0]==0xff0000ff,"Roundtrip lower layer lost");check(reopened.timeline().state().layers[0].id==bottom,"Roundtrip layer order flipped");
 Document creation(2,2);creation.deleteLayer();check(creation.timeline().state().layers.size()==1,"Deleted final layer");creation.addLayer();dot(creation,1,1,0xffabcdef);creation.undo();creation.undo();check(creation.timeline().state().layers.size()==1,"New layer undo failed");creation.redo();creation.redo();check(creation.pixels()[3]==0xffabcdef,"New layer pixel redo failed");
 Document animation(3,2);const auto baseFrame=animation.frame().id;const auto baseLayer=animation.layer().id;dot(animation,0,0,0xff123456);animation.addLayer();const auto secondLayer=animation.layer().id;dot(animation,1,0,0xffabcdef);animation.setFrameDuration(230);animation.addFrame(true);const auto copyFrame=animation.frame().id;check(animation.frame().duration==230 && animation.pixels()[1]==0xffabcdef,"Duplicate frame content/duration");dot(animation,1,0,0xff987654);animation.selectFrame(baseFrame);check(animation.pixels()[1]==0xffabcdef,"Copied surface shared pixels");animation.undo();check(animation.frame().id==copyFrame && animation.pixels()[1]==0xffabcdef,"Cross-frame pixel undo target");animation.redo();animation.addFrame();const auto blankFrame=animation.frame().id;check(animation.frame().duration==100 && animation.canvasPixels()==std::vector<Pixel>(6),"Blank frame defaults");animation.selectLayer(baseLayer);check(animation.canvasPixels()==std::vector<Pixel>(6),"Blank frame missing layer slot");animation.setLayerLocked(true);animation.deleteFrame();check(animation.frame().id==copyFrame && animation.timeline().state().frames.size()==2,"Frame delete incorrectly blocked by locked layer");animation.undo();check(animation.frame().id==blankFrame && animation.timeline().state().cels.size()==6,"Frame delete undo lost cells");animation.redo();animation.selectLayer(secondLayer);animation.selectFrame(copyFrame);animation.beginFrameDuration();animation.previewFrameDuration(420);animation.previewFrameDuration(60001);check(animation.historySize()>0 && animation.frame().duration==60000,"Duration clamp");animation.commitFrameDuration();animation.undo();check(animation.frame().duration==230,"Duration transaction undo");animation.redo();
 animation.addLayer();const auto added=animation.layer().id;check(animation.timeline().state().cels.size()==6,"New layer lacks multi-frame slots");animation.undo();animation.redo();animation.deleteLayer();animation.undo();check(animation.layer().id==added && animation.timeline().state().cels.size()==6,"Layer structural history lost frames");animation.deleteLayer();animation.selectLayer(secondLayer);
 const auto animationArchive=encodeEditableProject(animation);const auto animationManifest=readProjectManifest(animationArchive.bytes);auto animationPrepared=prepareEditableImport(animationManifest);auto animationOpened=Document::fromImported(3,2,std::move(animationPrepared.timeline),animation.palette(),animationPrepared.id,animationPrepared.name,animationPrepared.sourceArchive);animationOpened.selectLayer(animationPrepared.activeLayerId);animationOpened.selectFrame(animationPrepared.activeFrameId);check(animationOpened.frame().id==copyFrame && animationOpened.frame().duration==60000 && animationOpened.pixels()[1]==0xff987654,"Animation save/reopen active frame");animationOpened.selectFrame(baseFrame);check(animationOpened.pixels()[1]==0xffabcdef,"Animation save/reopen first frame");animationOpened.selectLayer(baseLayer);check(animationOpened.pixels()[0]==0xff123456,"Animation save/reopen all layers");
 const auto recovery=encodeRecoveryProject(animation);auto recoveryPrepared=prepareEditableImport(readProjectManifest(recovery.bytes));check(recoveryPrepared.timeline.frames.size()==2 && recoveryPrepared.timeline.cels.size()==4 && recoveryPrepared.activeFrameId==copyFrame,"Recovery omitted frame cells/selection");
 Document last(1,1);last.deleteFrame();check(last.timeline().state().frames.size()==1,"Deleted last frame");
 // Legacy linkCelsInRightFrame: reuse the right frame, only selected layer, visible source gate.
 Document linked(3,1);const auto linkLayer=linked.layer().id,linkFirst=linked.frame().id;dot(linked,0,0,0xff030201);linked.addLayer();const auto untouchedLayer=linked.layer().id;dot(linked,1,0,0xff060504);linked.addFrame();const auto linkSecond=linked.frame().id;dot(linked,2,0,0xff090807);linked.selectLayer(linkLayer);linked.selectFrame(linkFirst);linked.addLinkedFrame();check(linked.timeline().state().frames.size()==2 && linked.frame().id==linkSecond && linked.cel().linkedCelId.has_value(),"Linked frame must reuse right frame");check(linked.pixels()[0]==0xff030201,"Linked frame visible pixels");dot(linked,0,0,0xffccbb77);linked.selectFrame(linkFirst);check(linked.pixels()[0]==0xffccbb77,"Linked alias paint did not share source");linked.undo();check(linked.frame().id==linkSecond && linked.pixels()[0]==0xff030201,"Linked alias undo did not target painted frame/source");linked.redo();linked.selectLayer(untouchedLayer);linked.selectFrame(linkSecond);check(linked.pixels()[2]==0xff090807 && !linked.cel().linkedCelId,"Linked frame changed unselected layer");linked.selectLayer(linkLayer);linked.addLinkedFrame();const auto linkThird=linked.frame().id;check(linked.timeline().state().frames.size()==3 && linked.frame().duration==100 && linked.cel().linkedCelId,"Linked frame append semantics");linked.undo();check(linked.timeline().state().frames.size()==2,"Linked append undo");linked.redo();check(linked.cel().linkedCelId && linked.pixels()[0]==0xffccbb77,"Linked append redo");linked.addFrame(true);check(!linked.cel().linkedCelId && linked.pixels()[0]==0xffccbb77,"Duplicate linked frame must be independent");dot(linked,0,0,0xffabcdef);linked.selectFrame(linkThird);check(linked.pixels()[0]==0xffccbb77,"Duplicate alias shares source");linked.disconnectCel();check(!linked.cel().linkedCelId,"Disconnect cel failed");dot(linked,0,0,0xff112233);linked.selectFrame(linkFirst);check(linked.pixels()[0]==0xffccbb77,"Disconnected cel still shares source");linked.undo();linked.undo();linked.selectFrame(linkThird);check(linked.cel().linkedCelId && linked.pixels()[0]==0xffccbb77,"Disconnect undo lost source link");
 const auto linkedArchive=encodeEditableProject(linked);auto linkedPrepared=prepareEditableImport(readProjectManifest(linkedArchive.bytes));auto linkOpened=Document::fromImported(3,1,std::move(linkedPrepared.timeline),linked.palette(),linkedPrepared.id,linkedPrepared.name,linkedPrepared.sourceArchive);linkOpened.selectLayer(linkLayer);linkOpened.selectFrame(linkThird);check(linkOpened.cel().linkedCelId && linkOpened.pixels()[0]==0xffccbb77,"Saved link lost reference or pixels");dot(linkOpened,0,0,0xff8899aa);linkOpened.selectFrame(linkFirst);check(linkOpened.pixels()[0]==0xff8899aa,"Reopened link lost sharing");auto linkRecovery=prepareEditableImport(readProjectManifest(encodeRecoveryProject(linked).bytes));check(linkRecovery.timeline.cels[2].linkedCelId.has_value() || std::any_of(linkRecovery.timeline.cels.begin(),linkRecovery.timeline.cels.end(),[](const auto& c){return c.linkedCelId.has_value();}),"Recovery flattened linked cells");
 linked.selectFrame(linkFirst);linked.deleteFrame();linked.selectFrame(linkSecond);check(!linked.cel().linkedCelId && linked.pixels()[0]==0xffccbb77,"Deleting source lost orphan pixels/link normalization");dot(linked,0,0,0xff556677);linked.selectFrame(linkThird);check(!linked.cel().linkedCelId && linked.pixels()[0]==0xff556677,"Legacy orphan runtime sharing lost");linked.undo();linked.undo();linked.selectFrame(linkThird);check(linked.cel().linkedCelId && linked.pixels()[0]==0xffccbb77,"Source deletion undo lost links");linked.redo();auto orphanPrepared=prepareEditableImport(readProjectManifest(encodeEditableProject(linked).bytes));check(std::none_of(orphanPrepared.timeline.cels.begin(),orphanPrepared.timeline.cels.end(),[](const auto& c){return c.linkedCelId.has_value();}),"Deleting source persisted new synthetic links");
 Document emptyLink(1,1);emptyLink.addFrame();dot(emptyLink,0,0,0xff123456);emptyLink.selectFrame(emptyLink.timeline().state().frames.front().id);emptyLink.addLinkedFrame();check(!emptyLink.cel().linkedCelId && emptyLink.pixels()[0]==0xff123456,"Empty source overwrote right cel");
 // Display-only onion ghosts follow per-layer underlays and do not wrap ordinary edges.
 Document onion(3,1);dot(onion,0,0,0xffffffff);onion.addFrame();const auto middle=onion.frame().id;dot(onion,1,0,0xffffffff);onion.addFrame();dot(onion,2,0,0xffffffff);onion.selectFrame(middle);onion.markSaved();const auto onionRevision=onion.contentRevision(),onionHistory=onion.historySize();OnionSkinSettings settings;settings.enabled=true;settings.previousOpacity=settings.nextOpacity=50;settings.previousColor=0xff0000ff;settings.nextColor=0xffff0000;auto ghost=compositeOnionRegion(onion.timeline(),middle,onion.layer().id,{0,0,3,1},settings);check(ghost[0]==0x800000ff && ghost[1]==0xffffffff && ghost[2]==0x80ff0000,"Onion tint/underlay/order differs from legacy");check(!onion.dirty() && onion.contentRevision()==onionRevision && onion.historySize()==onionHistory && onion.pixels()[0]==0,"Onion display modified artwork/history");const auto onionSave=readProjectManifest(encodeEditableProject(onion).bytes);const auto activeCel=std::find_if(onionSave.cels.begin(),onionSave.cels.end(),[&](const auto& c){return c.frameId==middle;});check(activeCel->surface->pixels[0]==0 && activeCel->surface->pixels[2]==0,"Onion ghost entered save");settings.previousFrames=8;settings.nextFrames=0;onion.selectFrame(onion.timeline().state().frames.front().id);ghost=compositeOnionRegion(onion.timeline(),onion.frame().id,onion.layer().id,{0,0,3,1},settings);check(ghost[1]==0 && ghost[2]==0,"Onion wraps timeline edge");check(tintOnionPixel(0xff000000,0xffdc6450,50,2)==0x40371914,"Onion luminance/distance differs");
 // Selection/reorder/range metadata and loop playback retain legacy identity semantics.
 Document rangeDoc(3,1);for(int i=0;i<5;++i)rangeDoc.addFrame();std::vector<std::string> frameIds;for(const auto& f:rangeDoc.timeline().state().frames)frameIds.push_back(f.id);
 rangeDoc.selectFrameHeader(frameIds[1]);rangeDoc.selectFrameHeader(frameIds[3],2);check(rangeDoc.selectedFrames()==std::vector<std::string>({frameIds[1],frameIds[2],frameIds[3]}),"Shift frame range");rangeDoc.selectFrameHeader(frameIds[2],1);check(rangeDoc.selectedFrames()==std::vector<std::string>({frameIds[1],frameIds[3]}),"Ctrl frame toggle");
 rangeDoc.moveSelectedFrames(frameIds[5],true);check(rangeDoc.timeline().state().frames[4].id==frameIds[1] && rangeDoc.timeline().state().frames[5].id==frameIds[3],"Selected block order");rangeDoc.undo();check(rangeDoc.timeline().state().frames[1].id==frameIds[1] && rangeDoc.selectedFrames().size()==2,"Move undo selection");rangeDoc.redo();rangeDoc.undo();
 rangeDoc.selectFrame(frameIds[3]);const auto rangeHistory=rangeDoc.historyPosition();rangeDoc.beginFrameDuration();rangeDoc.previewFrameDuration(250);rangeDoc.commitFrameDuration();check(rangeDoc.historyPosition()==rangeHistory+1 && rangeDoc.timeline().state().frames[1].duration==250 && rangeDoc.timeline().state().frames[3].duration==250,"Grouped duration");rangeDoc.undo();check(rangeDoc.timeline().state().frames[1].duration==100 && rangeDoc.timeline().state().frames[3].duration==100,"Grouped duration undo");
 rangeDoc.selectFrameHeader(frameIds[1]);rangeDoc.selectFrameHeader(frameIds[3],2);const auto sectionId=rangeDoc.createLoopSection();auto section=rangeDoc.timeline().state().loopSections.front();section.direction="ping-pong";section.repeatCount=1;rangeDoc.updateLoopSection(section);timeline::LoopPlayback playback{{sectionId,0,{}},{},false};std::string playFrame=frameIds[1];const std::vector<std::string> expected{frameIds[2],frameIds[3],frameIds[2]};for(const auto& expectedFrame:expected){const auto step=timeline::advanceLoopPlayback(rangeDoc.timeline().state(),playback,playFrame);check(!step.completed && step.frameId==expectedFrame,"Ping pong direction");playFrame=step.frameId;}check(timeline::advanceLoopPlayback(rangeDoc.timeline().state(),playback,playFrame).completed,"Finite loop completion");
 auto encodedRange=encodeEditableProject(rangeDoc);auto reopenedRange=imported(encodedRange.bytes);check(reopenedRange.timeline().state().loopSections.front().direction=="ping-pong" && reopenedRange.timeline().state().loopSections.front().repeatCount==1,"Loop save reopen");section.name=U"Changed";reopenedRange.updateLoopSection(section);check(readProjectManifest(encodeRecoveryProject(reopenedRange).bytes).loopSections.front().name=="Changed","Imported loop change recovery serialization");
 rangeDoc.selectFrame(frameIds[3]);rangeDoc.addFrame();check(rangeDoc.timeline().state().loopSections.front().endFrameId==rangeDoc.frame().id,"Loop insertion boundary");rangeDoc.undo();check(rangeDoc.timeline().state().loopSections.front().endFrameId==frameIds[3],"Loop insertion undo");rangeDoc.selectFrameHeader(frameIds[1]);rangeDoc.selectFrameHeader(frameIds[3],2);const auto deleteHistory=rangeDoc.historyPosition();rangeDoc.deleteSelectedFrames();check(rangeDoc.timeline().state().frames.size()==3 && rangeDoc.historyPosition()==deleteHistory+1 && rangeDoc.timeline().state().loopSections.empty(),"Grouped range deletion");rangeDoc.undo();check(rangeDoc.timeline().state().frames.size()==6 && rangeDoc.timeline().state().loopSections.size()==1 && rangeDoc.selectedFrames().size()==3,"Range delete undo");
 timeline::State nestedState;nestedState.frames={{"a",100},{"b",100},{"c",100},{"d",100}};nestedState.loopSections={{"outer",U"Outer","a","d","forward",1},{"inner",U"Inner","b","c","reverse",1}};timeline::LoopPlayback nested{{"outer",0,{}},{},false};auto nestedStep=timeline::advanceLoopPlayback(nestedState,nested,"a");check(nestedStep.frameId=="c" && nested.stack.size()==1,"Nested start");nestedStep=timeline::advanceLoopPlayback(nestedState,nested,nestedStep.frameId);check(nestedStep.frameId=="b","Nested reverse");nestedStep=timeline::advanceLoopPlayback(nestedState,nested,nestedStep.frameId);check(nestedStep.frameId=="c" && nested.stack.empty(),"Nested parent boundary");nestedStep=timeline::advanceLoopPlayback(nestedState,nested,nestedStep.frameId);check(nestedStep.frameId=="d","Nested parent resume");
 onion.selectFrameHeader(onion.timeline().state().frames.front().id);onion.selectFrameHeader(onion.timeline().state().frames.back().id,2);onion.createLoopSection();onion.selectFrame(onion.timeline().state().frames.front().id);settings.previousFrames=1;ghost=compositeOnionRegion(onion.timeline(),onion.frame().id,onion.layer().id,{0,0,3,1},settings);check(ghost[2]!=0,"Loop onion wrap");
}

__declspec(noinline) void checkSelectionClipboardRoundtrip(){
 // Rectangle selection, floating paste and linked Cel destination use existing pixel history.
 Document selectionDoc(4,3);selectionDoc.commitSelection({},rectangleSelection(-1,-1,3,3,4,3));check(!selectionDoc.dirty() && selectionDoc.selection()->width==2,"Selection changed dirty or clipping");dot(selectionDoc,3,2,0xff123456);check(selectionDoc.pixels()[11]==0,"Stroke outside selection");dot(selectionDoc,1,1,0x80443322);selectionDoc.markSaved();auto copiedPixels=selectionDoc.copyPixels();check(copiedPixels && copiedPixels->mask[3]==1 && copiedPixels->mask[0]==0,"Clipboard transparent mask");const auto stablePixels=selectionDoc.pixels();const auto selectionHistory=selectionDoc.historySize();check(selectionDoc.beginFloatingPaste(*copiedPixels,3,2),"Paste rejected");selectionDoc.moveFloatingPaste(2,1);selectionDoc.moveFloatingPaste(0,0);selectionDoc.cancelFloatingPaste();check(selectionDoc.pixels()==stablePixels && !selectionDoc.dirty() && selectionDoc.historySize()==selectionHistory,"Floating cancel changed pixels/history/dirty");selectionDoc.beginFloatingPaste(*copiedPixels,2,1);selectionDoc.commitFloatingPaste();check(selectionDoc.historySize()==selectionHistory+1 && selectionDoc.pixels()[11]==0x80443322,"Paste commit history/pixel");selectionDoc.undo();check(selectionDoc.pixels()==stablePixels && selectionDoc.selection()->x==0,"Paste undo selection/pixels");selectionDoc.redo();const auto pastedSave=imported(encodeEditableProject(selectionDoc).bytes);check(pastedSave.pixels()==selectionDoc.pixels() && !pastedSave.selection(),"Save selection payload or pixels");
 selectionDoc.markSaved();selectionDoc.deselectPixels();selectionDoc.undo();check(!selectionDoc.dirty(),"Selection undo dirtied saved document");selectionDoc.redo();check(!selectionDoc.copyPixels(),"No selection copied whole canvas");selectionDoc.selectAllPixels();selectionDoc.invertPixels();check(!selectionDoc.selection(),"Full selection inverse");selectionDoc.undo();check(selectionDoc.selection()->width==4,"Selection inverse undo");
 Document selectionLinked(3,1);dot(selectionLinked,0,0,0xff111111);selectionLinked.addLinkedFrame();const auto linkedFrameId=selectionLinked.frame().id;selectionLinked.selectAllPixels();auto linkPayload=selectionLinked.copyPixels();selectionLinked.beginFloatingPaste(*linkPayload,1,0);selectionLinked.commitFloatingPaste();check(selectionLinked.pixels()[1]==0xff111111,"Linked paste missing");selectionLinked.selectFrame(selectionLinked.timeline().state().frames.front().id);check(selectionLinked.pixels()[1]==0xff111111,"Linked paste lost source sharing");selectionLinked.undo();check(selectionLinked.frame().id==linkedFrameId && selectionLinked.pixels()[1]==0,"Paste undo did not activate alias");selectionLinked.setLayerLocked(true);check(!selectionLinked.beginFloatingPaste(*linkPayload,1,0),"Locked layer accepted paste");selectionLinked.setLayerLocked(false);selectionLinked.setLayerVisible(false);check(selectionLinked.beginFloatingPaste(*linkPayload,1,0),"Hidden layer rejected legacy paste");selectionLinked.cancelFloatingPaste();
 // Legacy original-selection move: stable source outside canvas, overlap, copy and atomic history.
 Document lift(5,2);dot(lift,0,0,0x80443322);dot(lift,1,0,0xff778899);dot(lift,4,0,0xffabcdef);lift.commitSelection({},SelectionMask{0,0,2,2,{}});lift.markSaved();const auto liftPixels=lift.pixels();const auto liftHistory=lift.historySize();
 check(lift.beginSelectionContentMove(),"Original lift rejected");lift.moveFloatingPaste(8,-3);lift.moveFloatingPaste(1,0);check(lift.pixels()[0]==0 && lift.pixels()[1]==0x80443322 && lift.pixels()[2]==0xff778899,"Overlap cleared/composited against wrong backdrop");check(!lift.dirty() && lift.historySize()==liftHistory,"Lift preview published history");lift.cancelFloatingPaste();check(lift.pixels()==liftPixels && lift.selection()->x==0 && !lift.dirty(),"Lift cancel source/mask");
 lift.nudgeSelectionContent(1,0);lift.nudgeSelectionContent(-1,0);lift.moveFloatingPaste(4,0);lift.moveFloatingPaste(1,0);lift.commitFloatingPaste();check(lift.historySize()==liftHistory+1,"Lift was not one transaction");lift.undo();check(lift.pixels()==liftPixels && lift.selection()->x==0,"Lift undo original/target/mask");lift.redo();check(lift.pixels()[0]==0 && lift.pixels()[2]==0xff778899,"Lift redo");lift.undo();lift.beginSelectionContentMove(true);lift.moveFloatingPaste(2,0);lift.commitFloatingPaste();check(lift.pixels()[0]==liftPixels[0] && lift.pixels()[2]==liftPixels[0],"Ctrl copy clears source");lift.undo();
 lift.markSaved();auto boxBefore=lift.selection();auto box=*boxBefore;box.x=-2;lift.previewSelection(box);lift.commitSelectionBox(boxBefore);check(lift.pixels()==liftPixels && !lift.dirty(),"Boundary movement edited pixels");lift.undo();check(lift.selection()->x==0,"Boundary undo");
 auto pastePayload=lift.copyPixels();lift.beginFloatingPaste(*pastePayload,2,0);const auto pastePreview=lift.pixels();boxBefore=lift.selection();box=*boxBefore;box.x=3;lift.previewSelection(box);lift.commitSelectionBox(boxBefore);check(lift.floating() && lift.pixels()==pastePreview,"Clipboard boundary committed/moved preview");lift.cancelFloatingPaste();check(lift.pixels()==liftPixels,"Clipboard boundary cancel source");
 Document batchLift(4,1);dot(batchLift,0,0,0xff123456);const auto batchLayer=batchLift.layer().id,batchFrame=batchLift.frame().id;batchLift.addLayer();dot(batchLift,0,0,0xffabcdef);batchLift.addFrame(true);const auto batchLast=batchLift.frame().id;batchLift.selectFrameHeader(batchFrame);batchLift.selectFrameHeader(batchLast,2);batchLift.commitSelection({},SelectionMask{0,0,1,1,{}});const auto batchHistory=batchLift.historySize();batchLift.beginSelectionContentMove(false,true);batchLift.moveFloatingPaste(2,0);batchLift.commitFloatingPaste();check(batchLift.historySize()==batchHistory+1 && batchLift.pixels()[0]==0 && batchLift.pixels()[2]==0xffabcdef,"Batch lift/history");batchLift.undo();check(batchLift.frame().id==batchLast && batchLift.pixels()[0]==0xffabcdef && batchLift.pixels()[2]==0,"Batch undo active target");batchLift.selectLayer(batchLayer);batchLift.selectFrame(batchFrame);check(batchLift.pixels()[0]==0xff123456 && batchLift.pixels()[2]==0,"Batch undo other target");batchLift.redo();check(batchLift.pixels()[2]==0xffabcdef,"Batch redo active target");
 Document linkLift(4,1);dot(linkLift,0,0,0x80443322);linkLift.addLinkedFrame();const auto liftAlias=linkLift.frame().id;linkLift.selectFrameHeader(linkLift.timeline().state().frames.front().id);linkLift.selectFrameHeader(liftAlias,2);linkLift.commitSelection({},SelectionMask{0,0,1,1,{}});linkLift.beginSelectionContentMove();linkLift.moveFloatingPaste(1,0);linkLift.commitFloatingPaste();check(linkLift.pixels()[0]==0 && linkLift.pixels()[1]==0x80443322,"Linked target transformed twice");linkLift.undo();check(linkLift.frame().id==liftAlias && linkLift.pixels()[0]==0x80443322 && linkLift.pixels()[1]==0,"Linked lift undo");linkLift.setLayerLocked(true);check(!linkLift.beginSelectionContentMove(),"Locked original lift");
 check(selectionContentHit(SelectionMask{0,0,4,4,{}},2,2,.1)==2 && selectionContentHit(SelectionMask{0,0,4,4,{}},0,2,.1)==1,"Mask interior/edge hit");
 // Legacy selection.test.ts and magic-wand-selection-engine.test.ts inputs.
 auto ellipse=ellipseSelection(0,0,5,5,5,5);check(!selectionContains(ellipse,0,0) && selectionContains(ellipse,2,0) && selectionContains(ellipse,0,2),"Ellipse pixel-center geometry");check(selectionContains(ellipseSelection(-2,-2,5,5,3,3),0,0) && !ellipseSelection(8,8,3,3,3,3),"Ellipse outside clipping");
 auto singleLasso=lassoSelection({{2,1}},4,4);check(singleLasso && singleLasso->width==1 && selectionContains(singleLasso,2,1),"Single point lasso");auto lineLasso=lassoSelection({{0,0},{3,1}},4,4);check(selectionContains(lineLasso,1,0) && selectionContains(lineLasso,2,1) && !selectionContains(lineLasso,1,1),"Two point lasso raster ties");
 const std::vector<std::vector<SelectionPoint>> lassoPaths{{{2,2},{12,2},{12,9},{2,9}},{{1,1},{13,1},{7,5},{13,11},{1,11},{7,7}},{{-4,3},{8,-2},{19,5},{10,16},{-3,10}}};
 for(const auto& path:lassoPaths){auto actual=lassoSelection(path,18,14);for(int y=0;y<14;++y)for(int x=0;x<18;++x){bool inside=false;for(std::size_t n=0;n<path.size();++n){const auto a=path[(n+path.size()-1)%path.size()],b=path[n];const int cross=(x-a.x)*(b.y-a.y)-(y-a.y)*(b.x-a.x);if(!cross && x>=std::min(a.x,b.x) && x<=std::max(a.x,b.x) && y>=std::min(a.y,b.y) && y<=std::max(a.y,b.y)){inside=true;break;}if((a.y>y)!=(b.y>y) && x<double(b.x-a.x)*(y-a.y)/(b.y-a.y)+a.x)inside=!inside;}check(selectionContains(actual,x,y)==inside,"Legacy concave/clipped lasso reference mismatch");}}
 check(selectionContains(lassoSelection({{-1000000,-1000000},{1000000,-1000000},{1000000,1000000},{-1000000,1000000}},8,8),7,7),"Extreme outside lasso");auto polygon=lassoSelection({{0,0},{5,2},{0,4}},6,5,true,true);check(selectionContains(polygon,4,2) && selectionContains(polygon,1,0),"Balanced polygon boundary");
 WandOptions wand;std::vector<Pixel> wandPixels{0xff0000ff,0xffff0000,0xff0000ff,0,0xff0000ff};wand.contiguous=false;auto globalWand=magicWandSelection(wandPixels,5,1,0,0,wand);check(globalWand && globalWand->mask==std::vector<unsigned char>({1,0,1,0,1}),"Legacy global wand mask");wand.contiguous=true;check(magicWandSelection(wandPixels,5,1,0,0,wand)->width==1,"Contiguous wand");check(!magicWandSelection(wandPixels,5,1,-1,0,wand),"Outside wand");wand.tolerance=255;check(magicWandSelection(wandPixels,5,1,0,0,wand)->width==5,"Wand tolerance upper bound");wand.tolerance=-2;check(magicWandSelection(wandPixels,5,1,0,0,wand)->width==1,"Wand tolerance lower bound");wand.tolerance=0;
 std::vector<Pixel> diagonal{0xff0000ff,0xffff0000,0xffff0000,0xff0000ff};check(magicWandSelection(diagonal,2,2,0,0,wand)->width==1,"Wand four connectivity");wand.connectivity=8;check(selectionContains(magicWandSelection(diagonal,2,2,0,0,wand),1,1),"Wand eight connectivity");wand.connectivity=4;
 std::vector<Pixel> gapPixels(100);for(int y=2;y<=7;++y)for(int x=2;x<=7;++x)if((x==2 || x==7 || y==2 || y==7) && !(y==2 && (x==4 || x==5)))gapPixels[y*10+x]=0xff0000ff;check(selectionContains(magicWandSelection(gapPixels,10,10,4,4,wand),0,0),"Wand gap baseline");wand.gapClosing=true;auto closedWand=magicWandSelection(gapPixels,10,10,4,4,wand);check(selectionContains(closedWand,4,4) && selectionContains(closedWand,4,2) && !selectionContains(closedWand,0,0),"Legacy smart gap closure mask");wand.contiguous=false;check(selectionContains(magicWandSelection(gapPixels,10,10,4,4,wand),0,0),"Global wand wrongly closes gap");
 wand={};std::vector<Pixel> sparseWand(400);for(int y=8;y<12;++y)for(int x=8;x<12;++x)sparseWand[y*20+x]=0xff0000ff;auto exteriorWand=magicWandSelection(sparseWand,20,20,0,0,wand);check(selectionContains(exteriorWand,19,19) && !selectionContains(exteriorWand,8,8),"Sparse transparent exterior");
 Document maskHistory(5,5);maskHistory.markSaved();const auto maskRevision=maskHistory.contentRevision();maskHistory.commitSelection({},ellipse);maskHistory.commitSelection(ellipse,combineSelection(ellipse,singleLasso,2));maskHistory.undo();check(selectionEqual(maskHistory.selection(),ellipse) && !maskHistory.dirty() && maskHistory.contentRevision()==maskRevision,"Tool mask history wrote pixels/dirty");
 const auto combined=combineSelection(SelectionMask{0,0,2,2,{}},SelectionMask{1,1,2,2,{}},2);check(selectionContains(combined,0,0) && !selectionContains(combined,1,1),"Selection subtraction mask");
}

__declspec(noinline) void checkAtomicSaveRoundtrip(int argc,char** argv){
 Document d(4,3);dot(d,0,0,0xffabcdefu);dot(d,2,1,0xff112233u);
 const auto duplicate=d.addPaletteColor(d.palette().entries[0].color,false);d.deletePaletteColors({duplicate});
 const auto visible=d.addPaletteColor(0x00112233u,false);d.renamePaletteColor(visible,U"透明色");
 d.setLayerOpacity(.5);d.setLayerVisible(false);
 const auto history=d.historySize();const auto encoded=encodeEditableProject(d);
 check(d.dirty()&&d.historySize()==history&&!d.sourceArchive(),"Encoding changed live save state/history");
 auto parsed=readProjectManifest(encoded.bytes);same(d,parsed);check(!encoded.projectId.empty()&&parsed.id==encoded.projectId,"Generated project ID mismatch");
 auto opened=imported(encoded.bytes);check(!opened.dirty()&&!opened.canUndo(),"Reopened document has dirty/history");same(opened,parsed);
 auto legacy=imported(load(std::filesystem::u8path(argv[1])/"rgba.moonsprite"));
 auto original=readProjectManifest(legacy.sourceArchive());
 auto legacyEncoded=encodeEditableProject(legacy);
 if(argc==3) {const auto output=std::filesystem::u8path(argv[2]);std::filesystem::create_directories(output);
 auto write=[&](const char* name,const auto& bytes) {std::ofstream f(output/name,std::ios::binary);f.write(reinterpret_cast<const char*>(bytes->data()),std::streamsize(bytes->size()));};
 write("new.moonsprite",encoded.bytes);write("rgba.moonsprite",legacyEncoded.bytes);}
auto legacyParsed=readProjectManifest(legacyEncoded.bytes);same(legacy,legacyParsed);
 check(legacyEncoded.projectId==original.id&&legacyParsed.name==original.name&&legacyParsed.loop==original.loop,"Imported metadata identity changed");
 check(legacyParsed.cels[0].surface->pixels[1]==0x0046505au,"Transparent RGB lost");
 const auto folder=std::filesystem::current_path()/ ("moonsprite-save-test-"+std::to_string(std::chrono::high_resolution_clock::now().time_since_epoch().count()));
 std::filesystem::create_directory(folder);const auto target=folder/"roundtrip.moonsprite";
 saveDocumentAtomic(d,target);check(!d.dirty()&&d.sourceArchive()&&d.projectId()==readProjectManifest(load(target)).id,"Successful save not accepted");same(d,readProjectManifest(load(target)));
 const auto savedBytes=load(target);const auto source=d.sourceArchive();const auto projectId=d.projectId();
 d.setLayerVisible(true);dot(d,3,2,0xff998877u);check(d.dirty(),"Edit after save is not dirty");
 bool failed=false;try{saveDocumentAtomic(d,target/"bad.moonsprite");}catch(const std::exception&){failed=true;}
 check(failed&&d.dirty()&&d.sourceArchive()==source&&d.projectId()==projectId&&*load(target)==*savedBytes,"Failure mutated save baseline or original file");
 failed=false;try{saveDocumentAtomic(d,folder);}catch(const std::exception&){failed=true;}
 check(failed&&d.dirty()&&d.sourceArchive()==source&&*load(target)==*savedBytes,"Replacement failure mutated baseline");
 HANDLE held=CreateFileW(target.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
 check(held!=INVALID_HANDLE_VALUE,"Cannot lock test target");failed=false;
 try{saveDocumentAtomic(d,target);}catch(const std::exception&){failed=true;}CloseHandle(held);
 check(failed&&d.dirty()&&d.sourceArchive()==source&&*load(target)==*savedBytes,"Locked destination damaged original or save state");
 saveDocumentAtomic(d,target);check(!d.dirty(),"Second save not clean");same(d,readProjectManifest(load(target)));
 d.undo();check(d.dirty(),"Undo after save must be dirty");d.redo();
 check(d.dirty(),"Legacy redo back to saved position must remain dirty");
 check(d.pixels()==readProjectManifest(load(target)).cels[0].surface->pixels,"Redo pixels differ from saved state");
 d.beginStroke({1,2},0xff010203u);failed=false;try{encodeEditableProject(d);}catch(const std::exception&){failed=true;}
 check(failed&&d.active(),"Active preview was encoded/modified");d.cancelStroke();


 std::filesystem::remove(target);check(std::filesystem::is_empty(folder),"Atomic writer leaked temporary files");std::filesystem::remove(folder);
}

void checkZip64ProjectRoundtrip(const std::filesystem::path& directory){
 std::filesystem::create_directories(directory);Document original(2,2);dot(original,0,0,0xff123456);dot(original,1,1,0x80010203);const auto initial=encodeEditableProject(original);const Archive base(initial.bytes);auto bytes=*initial.bytes;const auto end=bytes.size()-22;auto read16=[&](std::size_t at){return unsigned(bytes.at(at))|(unsigned(bytes.at(at+1))<<8);};auto read32=[&](std::size_t at){return std::uint64_t(read16(at))|(std::uint64_t(read16(at+2))<<16);};const auto count=read16(end+10);const auto size=read32(end+12),offset=read32(end+16);bytes.resize(end);auto put16=[&](std::uint64_t value){bytes.push_back(value&255);bytes.push_back((value>>8)&255);};auto put32=[&](std::uint64_t value){put16(value);put16(value>>16);};auto put64=[&](std::uint64_t value){put32(value);put32(value>>32);};
 // Keep every real manifest/raster byte; only the archive directory envelope changes.
 put32(0x06064b50);put64(44);put16(45);put16(45);put32(0);put32(0);put64(count);put64(count);put64(size);put64(offset);put32(0x07064b50);put32(0);put64(end);put32(1);put32(0x06054b50);put16(0);put16(0);put16(0xffff);put16(0xffff);put32(0xffffffff);put32(0xffffffff);put16(0);
 const auto encoded=std::make_shared<const Bytes>(std::move(bytes));{std::ofstream output(directory/"zip64-import.moonsprite",std::ios::binary);output.write(reinterpret_cast<const char*>(encoded->data()),encoded->size());check(bool(output),"ZIP64 full-project input fixture write");}auto opened=createEditableDocument(prepareEditableImport(readProjectManifest(encoded)));check(opened.pixels()==original.pixels()&&opened.projectId()==initial.projectId,"ZIP64 full project import pixels and identity");const auto history=opened.historySize();const auto source=opened.sourceArchive();Limits limit;limit.maxEntries=count-1;bool rejected=false;try{encodeEditableProject(opened,limit);}catch(const Error& e){rejected=e.kind==ErrorKind::Limit;}check(rejected&&opened.sourceArchive()==source&&opened.pixels()==original.pixels()&&opened.historySize()==history,"ZIP64 full project save limit preserves document");
 const auto target=directory/"zip64-resaved.moonsprite";saveDocumentAtomic(opened,target);const auto saved=load(target);const Archive archive(saved);check(archive.entries().size()==count,"ZIP64 save preserves imported resource count");for(const auto& [name,entry]:base.entries())if(name!="manifest.json"&&name!="preview.png")check(archive.read(name,256*1024*1024)==base.read(name,256*1024*1024),"ZIP64 save preserves real raster resources");auto reopened=createEditableDocument(prepareEditableImport(readProjectManifest(saved)));check(reopened.pixels()==original.pixels()&&reopened.projectId()==initial.projectId&&reopened.layer().id==opened.layer().id&&reopened.frame().id==opened.frame().id&&reopened.cel().id==opened.cel().id,"ZIP64 full project save and reopen stable document");check(!opened.dirty()&&opened.historySize()==history,"ZIP64 atomic save changes no content history");
}

__declspec(noinline) std::unique_ptr<Document> openIndependentFixture(const std::filesystem::path& path){
 auto result=std::unique_ptr<Document>(new Document(createIndependentDocument(prepareEditableImport(readProjectManifest(load(path))))));
 result->setSourceFilePath(path);return result;
}
void checkIndependentFileOpen(const std::filesystem::path& directory){
 const auto root=directory/(std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64()));std::filesystem::create_directories(root);
 const auto source=root/L"重复打开.moonsprite",copy=root/"same-identity.moonsprite";
 auto seed=std::make_unique<Document>(3,1);dot(*seed,0,0,0xff123456);seed->fillPixels({2,0},0x00112233);seed->addLinkedFrame(true);
 check(seed->addReferenceImage({"reference",1,1,std::make_shared<const std::vector<Pixel>>(1,0x00123456)}),"Reference fixture");
 const auto encoded=encodeEditableProject(*seed);Archive archive(encoded.bytes);std::map<std::string,Bytes> files;
 for(const auto& [name,entry]:archive.entries())files.emplace(name,archive.read(name,256*1024*1024));
 const auto bytes=encodeResourceArchive(files);
 for(const auto& path:{source,copy}){std::ofstream out(path,std::ios::binary);out.write(reinterpret_cast<const char*>(bytes.data()),bytes.size());check(bool(out),"Independent open fixture write");}
 auto a=openIndependentFixture(source),b=openIndependentFixture(source),c=openIndependentFixture(copy);
 check(a->identity()!=b->identity()&&a->identity()!=c->identity()&&b->identity()!=c->identity(),"Repeated opens share runtime identity");
 check(a->projectId()!=b->projectId()&&a->projectId()!=c->projectId()&&b->projectId()!=c->projectId()&&a->projectId()!=encoded.projectId,"Repeated opens share script/document ID");
 const auto original=a->pixels();
 for(const auto* d:{a.get(),b.get(),c.get()}){
  check(d->pixels()==seed->pixels()&&d->pixels()[2]==0x00112233&&!d->dirty()&&!d->canUndo(),"Open changed raw pixels or clean history");
  check(d->referenceImages().size()==1&&d->referenceImages()[0].pixels->at(0)==0x00123456&&d->timeline().state().frames.size()==2&&d->cel().linkedCelId,"Open lost resources or linked frames");
  check(d->layer().id==seed->layer().id&&d->frame().id==seed->frame().id&&d->cel().id==seed->cel().id,"Fresh document ID changed internal resource IDs");
  const auto baseline=readProjectManifest(d->sourceArchive());check(baseline.id==d->projectId(),"Independent import baseline ID");
  Archive opened(d->sourceArchive());for(const auto& [name,entry]:archive.entries())if(name!="manifest.json")check(opened.read(name,256*1024*1024)==archive.read(name,256*1024*1024),"Independent open changed resource bytes");
 }
 check(*load(source)==bytes&&*load(copy)==bytes,"Opening changed source files");
 dot(*a,1,0,0xffabcdef);const auto aPixels=a->pixels();const auto aHistory=a->historyPosition();const auto aArchive=a->sourceArchive();
 check(a->dirty()&&b->pixels()==original&&c->pixels()==original&&!b->dirty(),"Edit crossed open sessions");
 a->undo();check(a->pixels()==original&&b->pixels()==original,"Undo crossed sessions");a->redo();check(a->pixels()==aPixels&&b->pixels()==original,"Redo crossed sessions");
 workspace::SaveTask<EncodedProject> job;job.begin(*a,source,false,false,false,100);const auto saved=encodeEditableProject(*a);
 std::filesystem::path aPath=source,bPath=source;bool rejected=false;
 try{workspace::acceptSaveResult(*b,bPath,job,saved,[](Document&,const std::filesystem::path&,bool,bool){throw std::runtime_error("Unexpected image save");});}catch(const std::runtime_error&){rejected=true;}
 check(rejected&&!b->dirty()&&b->pixels()==original&&bPath==source,"Same-path save acknowledgement accepted another session");
 dot(*a,0,0,0xff998877);const auto newer=a->pixels();
 check(!workspace::acceptSaveResult(*a,aPath,job,saved,[](Document&,const std::filesystem::path&,bool,bool){throw std::runtime_error("Unexpected image save");})&&a->dirty()&&a->pixels()==newer,"Older own acknowledgement cleared later edits");
 saveDocumentAtomic(*b,source);check(a->dirty()&&a->pixels()==newer&&a->historyPosition()==aHistory+1&&b->pixels()==original&&!b->dirty()&&c->pixels()==original,"Saving same path changed another session");
 auto disk=openIndependentFixture(source);check(disk->pixels()==original,"Independent same-path save did not persist its owner");
 saveDocumentAtomic(*a,source);auto latest=openIndependentFixture(source);check(latest->pixels()==newer&&!a->dirty()&&b->pixels()==original&&!b->dirty(),"Last committed owner or peer history changed");
 check(latest->referenceImages().size()==1&&latest->referenceImages()[0].pixels->at(0)==0x00123456&&*load(copy)==bytes,"Save lost reference data or overwrote separate path");
 check(aArchive!=a->sourceArchive(),"Successful saves did not update own baseline");
 std::cout<<"Independent same-path/copied-project opens, fresh IDs, raw pixels/resources, Undo/Redo and owner-bound saves passed\n";
}
int main(int argc,char** argv) {try {
 if(argc==3&&std::string(argv[1])=="--independent-open"){checkIndependentFileOpen(std::filesystem::u8path(argv[2]));return 0;}
 if(argc==3&&std::string(argv[1])=="--zip64-roundtrip"){checkZip64ProjectRoundtrip(std::filesystem::u8path(argv[2]));std::cout<<"ZIP64 valid project import/atomic save/reopen and limit preservation passed\n";return 0;}
 if(argc==4&&std::string(argv[1])=="--shell-thumbnail-check"){checkShellThumbnailDll(std::filesystem::u8path(argv[2]),std::filesystem::u8path(argv[3]));return 0;}
 checkOlderSaveBaseline();
 if(argc==2&&std::string(argv[1])=="--project-rollback-check"){projectRollbackOwnedCheck();std::cout<<"Committed backup/decoded rollback/history/failure checks passed\n";return 0;}
 checkAbsentSlotEncoding();
 checkRasterResourcePlan();
 checkSparseFormatEncoding();
 if(argc==2 && std::string(argv[1])=="--raster-resource-check")return 0;
 if(argc==2 && std::string(argv[1])=="--sparse-format-check")return 0;

 checkPaintRoundtrip();
 check(argc>=2,"Expected legacy fixture directory");
 checkSelectionTransformRoundtrip();
 checkLayerAnimationRoundtrip();
 checkSelectionClipboardRoundtrip();
 checkAtomicSaveRoundtrip(argc,argv);
 std::cout<<"Project save roundtrip checks passed\n";return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
