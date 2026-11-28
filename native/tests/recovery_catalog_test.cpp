#include "recovery_catalog.h"
#include <stdexcept>
#include <iostream>
#include <future>
#include <system_error>
#include "recovery_store.h"
#include <filesystem>
#include <fstream>
#include <windows.h>
using namespace moon::recovery;
void check(bool value){if(!value)throw std::runtime_error("Recovery catalog contract failed");}
int main(int argc,char** argv){
 RecoveryCatalog model;
 check(model.status()==CatalogStatus::Unloaded && !model.visible());
 check(model.beginLoad(true)); check(!model.beginLoad(true)); check(!model.beginLoad());
 check(model.loaded({{"old","旧工程","100"},{"new","新工程","200"}}));
 check(model.count()==2 && model.visible() && model.rows()[0].id=="new");
 check(!model.beginLoad(true)); check(!model.loaded({}));
 // Looking up a restore candidate must leave it available after failure/cancel.
 check(model.find("old") && model.find("old")->name=="旧工程");
 check(!model.find("missing") && model.count()==2);
 check(!model.markDiscarded("missing")); check(model.markDiscarded("old"));
 check(model.count()==1 && !model.find("old"));
 check(model.beginLoad()); check(model.loadFailed("read error"));
 check(model.status()==CatalogStatus::Failed && !model.visible() && model.error()=="read error");
 check(!model.beginLoad(true)); check(model.beginLoad());
 check(model.error().empty()); check(model.loaded({}));
 check(model.status()==CatalogStatus::Ready && !model.visible());
 // Follow the platform's lexicographic order, not an invented timestamp parser.
 check(model.beginLoad()); check(model.loaded({{"x","X","99"},{"y","Y","100"}}));
 check(model.rows()[0].id=="x");
 for(int failure=0;failure<3;++failure){
  RecoveryCatalog rejected;int starts=0;
  check(!rejected.dispatchLoad(true,[&]{++starts;if(failure==0)throw std::bad_alloc();if(failure==1)throw std::system_error(std::make_error_code(std::errc::resource_unavailable_try_again));throw 7;}));
  check(starts==1&&rejected.status()==CatalogStatus::Failed&&!rejected.error().empty()&&!rejected.visible());
  check(!rejected.dispatchLoad(true,[&]{++starts;}));check(starts==1);
  check(rejected.dispatchLoad(false,[&]{++starts;}));check(starts==2&&rejected.status()==CatalogStatus::Loading&&rejected.error().empty());
  check(!rejected.dispatchLoad(false,[&]{++starts;}));check(starts==2);
  check(rejected.loaded({{"retry","Retry name","123"}})&&rejected.find("retry"));
 }
 if(argc==2){
  const auto directory=std::filesystem::u8path(argv[1])/("catalog-"+std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64()));
  std::filesystem::create_directories(directory);
  const std::string json=R"({"id":"draft","name":"Original draft","updatedAt":"1700000000000"})";
  {std::ofstream file(directory/"draft.json",std::ios::binary);file<<json;}
  {std::ofstream file(directory/"draft.moonsprite",std::ios::binary);file<<"opaque-owned-payload";}
  RecoveryCatalog catalog;std::future<std::vector<moon::project::RecoveryRecord>> worker;
  check(!catalog.dispatchLoad(true,[]{throw std::runtime_error("start failed");}));
  check(!worker.valid()&&catalog.status()==CatalogStatus::Failed);
  check(catalog.dispatchLoad(false,[&]{worker=std::async(std::launch::async,[&]{return moon::project::listRecoveryRecords(directory);});}));
  check(catalog.loaded(worker.get())&&catalog.count()==1&&catalog.find("draft")->name=="Original draft");
  std::ifstream file(directory/"draft.json",std::ios::binary);const std::string after(std::istreambuf_iterator<char>(file),{});check(after==json);
 }
 std::cout<<"Recovery catalog contracts passed\n";
}
