#include "text_font_service.h"
#include "legacy_data_handoff.h"
#include <chrono>
#include <cmath>
#include <algorithm>
#include <windows.h>
#include <iostream>
#include <fstream>
#include <iomanip>
#include <map>
#include <set>
#include <stdexcept>
#define CHECK(...) do{if(!(__VA_ARGS__))throw std::runtime_error(#__VA_ARGS__);}while(false)
using namespace moon;
int wmain(int argc,wchar_t** argv){try{
 CHECK(argc==3);const std::filesystem::path bundled=std::filesystem::path(argv[1]),base=std::filesystem::path(argv[2]);const auto run=base/("text-font-test-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));std::filesystem::create_directories(run);const auto library=run/"Font",settings=run/"preferences"/"fonts.txt";TextFontService fonts(library,bundled,settings);auto options=fonts.catalog();CHECK(options.size()>=4);
 for(const auto& family:fonts.systemFamilies())CHECK(std::any_of(options.begin(),options.end(),[&](const auto& option){return option.family==family;}));
 for(const auto* family:{defaultTextFontFamily,"Silkscreen","Tiny5"})CHECK(std::any_of(options.begin(),options.end(),[&](const auto& option){return option.family==family&&option.builtIn&&!option.imported;}));
 auto provider=fonts.provider();for(const auto* family:{defaultTextFontFamily,"Silkscreen","Tiny5"}){auto g=provider(family,10,U'A',192);CHECK(g&&g->width>0&&g->height>0&&g->alpha.size()==std::size_t(g->width)*g->height);for(auto alpha:g->alpha)CHECK(alpha==0||alpha==255);auto smooth=provider(family,10,U'A',1);CHECK(smooth&&smooth->width>0);}CHECK(!provider(defaultTextFontFamily,10,U' ',192));CHECK(!fonts.systemFamilies().empty());bool protectedBuiltin=false;try{fonts.erase(defaultTextFontFamily);}catch(const std::exception&){protectedBuiltin=true;}CHECK(protectedBuiltin);
 fonts.recordSize(17);fonts.recordUsage("Tiny5");CHECK(fonts.catalog().front().family=="Tiny5");TextFontService restored(library,bundled,settings);CHECK(restored.lastSize()==17&&restored.catalog().front().family=="Tiny5");const auto local=run/"fixture.ttf";std::filesystem::copy_file(bundled/"moonsprite-builtin-silkscreen-regular.ttf",local);auto imported=restored.importFile(local);CHECK(imported.imported&&!imported.builtIn&&std::filesystem::is_regular_file(imported.file));CHECK(restored.importFile(local).file==imported.file);auto present=[&]{auto catalog=restored.catalog();return std::any_of(catalog.begin(),catalog.end(),[&](const auto& option){return option.id==imported.id;});};
 auto blocked=CreateFileW(imported.file.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);CHECK(blocked!=INVALID_HANDLE_VALUE);bool failed=false;try{restored.erase(imported.id);}catch(const std::exception&){failed=true;}CloseHandle(blocked);CHECK(failed&&present()&&std::filesystem::exists(imported.file));
 std::filesystem::remove(imported.file);failed=false;try{restored.erase(imported.id);}catch(const std::exception&){failed=true;}CHECK(failed&&present());
 std::filesystem::copy_file(local,imported.file);restored.erase(imported.id);CHECK(!std::filesystem::exists(imported.file)&&!present());
 // list_fonts sorts by family/id before uniqueOptions chooses the first.
 {const auto collisionLibrary=run/"collision-library";TextFontService collision(collisionLibrary,bundled,run/"collision-preferences"/"fonts.txt");
  const auto late=run/"zzz-silkscreen.ttf";std::filesystem::copy_file(local,late);const auto lateFont=collision.importFile(late);
  auto selected=[&](TextFontService& service){const auto list=service.catalog();auto found=std::find_if(list.begin(),list.end(),[](const auto& f){return f.family=="Silkscreen";});CHECK(found!=list.end());return *found;};
  CHECK(selected(collision).builtIn&&selected(collision).id!=lateFont.id);
  const auto early=run/"aaa-silkscreen.ttf";std::filesystem::copy_file(local,early);const auto earlyFont=collision.importFile(early);CHECK(selected(collision).id==earlyFont.id&&selected(collision).imported);
  TextFontService collisionReload(collisionLibrary,bundled,run/"collision-preferences"/"fonts.txt");CHECK(selected(collisionReload).id==earlyFont.id);collisionReload.erase(earlyFont.id);CHECK(selected(collisionReload).builtIn);
 }
 // System catalog follows lowercase ordering, with locale-insensitive identity.
 {const auto names=fonts.systemFamilies();std::string previous;std::set<std::wstring> seen;
  for(const auto& name:names){auto wide=std::filesystem::u8path(name).wstring();auto lower=[&](const wchar_t* locale){int n=LCMapStringEx(locale,LCMAP_LOWERCASE,wide.data(),int(wide.size()),nullptr,0,nullptr,nullptr,0);CHECK(n>0);std::wstring out(n,L'\0');CHECK(LCMapStringEx(locale,LCMAP_LOWERCASE,wide.data(),int(wide.size()),out.data(),n,nullptr,nullptr,0)>0);return out;};const auto key=std::filesystem::path(lower(LOCALE_NAME_INVARIANT)).u8string();CHECK(previous.empty()||previous<=key);previous=key;CHECK(seen.insert(lower(LOCALE_NAME_USER_DEFAULT)).second);}
 }
 // Real system-font imports reuse persistent bytes and collection face.
 const auto systemFamily=fonts.systemFamilies().front();const auto beforePreview=fonts.catalog();const auto preview=fonts.systemPreview(systemFamily,180);CHECK(preview.width==180&&preview.height==14&&preview.alpha.size()==2520);CHECK(std::any_of(preview.alpha.begin(),preview.alpha.end(),[](auto a){return a>0;}));CHECK(fonts.catalog().size()==beforePreview.size());const auto devicePreview=fonts.systemPreview(systemFamily,180,2);CHECK(devicePreview.width==360&&devicePreview.height==28);CHECK(std::any_of(devicePreview.alpha.begin(),devicePreview.alpha.end(),[](auto a){return a>0&&a<255;}));const auto narrowPreview=fonts.systemPreview(systemFamily,1);CHECK(narrowPreview.width==1&&narrowPreview.alpha.size()==14);const auto mixedPreview=fonts.systemPreview(u8"字体 العربية A very long family name that needs ellipsis",64);CHECK(mixedPreview.alpha.size()==896&&std::any_of(mixedPreview.alpha.begin(),mixedPreview.alpha.end(),[](auto a){return a>0;}));CHECK(std::isfinite(mixedPreview.advance));const auto system=restored.importSystem(systemFamily);CHECK(system.imported&&std::filesystem::is_regular_file(system.file));
 auto fontFileCount=[&]{std::size_t count=0;for(const auto& entry:std::filesystem::directory_iterator(library))if(entry.is_regular_file())++count;return count;};
 const auto fileCount=fontFileCount();const auto repeated=restored.importSystem(systemFamily);CHECK(repeated.id==system.id&&repeated.file==system.file&&repeated.faceIndex==system.faceIndex&&fontFileCount()==fileCount);
 TextFontService reopened(library,bundled,settings);const auto persisted=reopened.importSystem(systemFamily);CHECK(persisted.id==system.id&&persisted.faceIndex==system.faceIndex&&fontFileCount()==fileCount);
 reopened.erase(persisted.id);CHECK(!std::filesystem::exists(system.file));const auto reimported=reopened.importSystem(systemFamily);CHECK(std::filesystem::is_regular_file(reimported.file)&&reimported.faceIndex==system.faceIndex);
 // Legacy usage keys trim ECMAScript whitespace and lowercase Unicode.
 reopened.recordUsage(u8"\u00a0\u00c9COLE\u3000");reopened.recordUsage(u8"\u00e9cole");
 std::ifstream preferenceFile(settings);std::string header;std::getline(preferenceFile,header);int lastSize=0;preferenceFile>>lastSize;std::map<std::string,int> counts;std::string key;int count=0;while(preferenceFile>>std::quoted(key)>>count)counts[key]=count;
 CHECK(counts[u8"\u00e9cole"]==2&&counts.count(u8"\u00a0\u00c9COLE\u3000")==0);preferenceFile.close();
 TextFontService unicodeReload(library,bundled,settings);unicodeReload.recordUsage(u8"\u00c9cole");
 std::ifstream reloadedPreferences(settings);std::getline(reloadedPreferences,header);reloadedPreferences>>lastSize;counts.clear();while(reloadedPreferences>>std::quoted(key)>>count)counts[key]=count;CHECK(counts[u8"\u00e9cole"]==3);
 // Imported usage keeps raw keys and counts beyond the old native int limit.
 {const auto pref=run/"large-usage.txt";{std::ofstream out(pref);out<<"MoonSprite text-font-usage 1\n23\n\"Tiny5\" 1e308\n\"tiny5\" 2147483648\n\"silkscreen\" 2147483649\n";}TextFontService large(run/"large-usage-fonts",bundled,pref);CHECK(large.lastSize()==23);large.recordUsage("Tiny5");large.recordUsage("Tiny5");large.recordUsage("Silkscreen");CHECK(large.catalog().front().family=="Silkscreen");large.recordUsage("Tiny5");TextFontService reload(run/"large-usage-fonts",bundled,pref);CHECK(reload.catalog().front().family=="Tiny5");}
 // Old Font and pre-rename fonts libraries enter the real native catalog.
 {const auto oldProgram=run/"old-program",target=run/"migrated-fonts",ledger=run/"handoff-settings";
  std::filesystem::create_directories(oldProgram/"Font");std::filesystem::create_directories(oldProgram/"fonts");std::filesystem::create_directories(target);
  const auto sample=bundled/"moonsprite-builtin-silkscreen-regular.ttf";
  std::filesystem::copy_file(sample,oldProgram/"Font/aaa-user.TTF");std::filesystem::copy_file(sample,oldProgram/"Font/conflict.ttf");std::filesystem::copy_file(sample,oldProgram/"fonts/older.otf");
  {std::ofstream(target/"conflict.ttf")<<"native";std::ofstream(oldProgram/"Font/empty.woff");std::ofstream(oldProgram/"Font/bad.woff2")<<"invalid";std::ofstream(oldProgram/"Font/ignore.txt")<<"ignored";}
  migration::Options handoff{ledger,{}};handoff.fontSources={oldProgram/"Font",oldProgram/"fonts",oldProgram/"Font"};handoff.fontDestination=target;auto result=migration::importLegacyData(handoff);if(!result.errors.empty())std::cerr<<migration::describe(result);CHECK(result.errors.empty()&&result.fonts==5);
  auto read=[](const std::filesystem::path& file){std::ifstream in(file,std::ios::binary);return std::string(std::istreambuf_iterator<char>(in),{});};CHECK(read(target/"conflict.ttf")=="native"&&read(target/"aaa-user.TTF")==read(sample)&&std::filesystem::exists(target/"older.otf")&&!std::filesystem::exists(target/"ignore.txt"));
  TextFontService migrated(target,bundled,run/"migrated-usage.txt");const auto catalog=migrated.catalog();auto selected=std::find_if(catalog.begin(),catalog.end(),[](const auto& f){return f.family=="Silkscreen";});CHECK(selected!=catalog.end()&&selected->id=="aaa-user.TTF"&&selected->imported);CHECK(migrated.provider()("Silkscreen",10,U'A',192));
  std::filesystem::path conflict;for(const auto& entry:std::filesystem::directory_iterator(target))if(entry.path().filename().u8string().rfind("legacy-",0)==0)conflict=entry.path();CHECK(!conflict.empty()&&read(conflict)==read(sample));std::filesystem::remove(conflict);result=migration::importLegacyData(handoff);CHECK(result.errors.empty()&&!result.fonts&&!std::filesystem::exists(conflict));
  std::filesystem::copy_file(sample,oldProgram/"Font/retry.ttf");handoff.checkpoint=[](const char* phase){if(std::string(phase)=="font-published")throw std::runtime_error("Owned font interruption");};result=migration::importLegacyData(handoff);CHECK(result.errors.size()==1&&!result.fonts);handoff.checkpoint={};result=migration::importLegacyData(handoff);CHECK(result.errors.empty()&&result.fonts==1);
  std::filesystem::copy_file(sample,oldProgram/"Font/locked.ttf");auto held=CreateFileW((oldProgram/"Font/locked.ttf").c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);CHECK(held!=INVALID_HANDLE_VALUE);result=migration::importLegacyData(handoff);CloseHandle(held);CHECK(result.errors.size()==1&&!std::filesystem::exists(target/"locked.ttf"));result=migration::importLegacyData(handoff);CHECK(result.errors.empty()&&result.fonts==1);
  handoff.fontSources={target};result=migration::importLegacyData(handoff);CHECK(result.errors.size()==1&&!result.fonts);
  const auto exe=oldProgram/"moonsprite.exe";std::ofstream(exe)<<"owned fixture";migration::configureLegacyExecutable(ledger,exe);const auto discovered=migration::legacyDataOptions(ledger);CHECK(discovered.fontSources.size()==2&&discovered.fontSources[0]==oldProgram/"Font"&&discovered.fontSources[1]==oldProgram/"fonts"&&discovered.fontDestination==ledger/"text-fonts");
 }
 std::cout<<"Native font decoding/threshold/import/preferences fixtures passed; scratch: "<<run.u8string()<<"\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
