#include "editor.h"
#include "recent_projects_pane.h"
#include "recovery_store.h"
#include "editor_recovery_discard.h"
#include "recovery_commit.h"
#include "ui_frame_capture.h"
namespace moon::editor {
void Editor::discardHomeRecovery(const std::string& id){
 if(pending_!=Pending::None||recoveryCatalogWorker_.valid()||recoveryDiscardWorker_.valid()||!recoveryCatalog_.find(id)||!project::isSafeRecoveryId(id))return;
 try{
  const auto directory=recoveryDirectory();
  std::vector<RecoverySession*> sessions{&currentRecovery()};sessions.reserve(projects_.size()+1);
  for(std::size_t i=0;i<projects_.size();++i)if(i!=activeProject_)sessions.push_back(&projects_[i]->recovery);
  // Prepare the acknowledgement before dispatch; publish it only on success.
  auto discardId=id;
  const auto result=dispatchRecoveryDiscard(sessions,directory,id,recoveryDiscardWorker_);
  if(!result.error.empty())throw std::runtime_error(result.error);
  recoveryDiscardId_.swap(discardId);
 }catch(...){
  configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));
  status_=preferenceMessage(*this,U"workspace.recovery.discardError");invalidate();return;
 }
 status_=U"正在放弃恢复草稿";invalidate();
}
void Editor::homeRecoveryTick(){
 if(recoveryCatalogWorker_.valid()&&recoveryCatalogWorker_.wait_for(std::chrono::milliseconds(0))==std::future_status::ready){
  try{recoveryCatalog_.loaded(recoveryCatalogWorker_.get());if(recoveryCatalog_.visible())status_=U"发现可恢复工程 · 首页 → 工程备份";}
  catch(const std::exception&){recoveryCatalog_.loadFailed("Cannot list recovery records");configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));status_=preferenceMessage(*this,U"workspace.recovery.readError");}
  if(homeOpen_)refresh();
 }
 if(!recoveryDiscardWorker_.valid()||recoveryDiscardWorker_.wait_for(std::chrono::milliseconds(0))!=std::future_status::ready)return;
 const auto id=std::move(recoveryDiscardId_);recoveryDiscardId_.clear();
 try{recoveryDiscardWorker_.get();recoveryCatalog_.markDiscarded(id);auto clear=[&](RecoverySession& session){if(session.originId==id)session.originId.clear();if(session.ownedId==id){session.ownedId.clear();session.cleanup.reset();}};clear(currentRecovery());for(auto& slot:projects_)if(slot!=activeSession_)clear(slot->recovery);status_=U"已放弃并删除恢复草稿";}
 catch(const std::exception&){configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));status_=preferenceMessage(*this,U"workspace.recovery.discardError");}
 homeEntries_.clear();for(const auto& record:recoveryCatalog_.rows())homeEntries_.push_back({unicodeText(record.name),recoveryDirectory()/std::filesystem::u8path(record.id+".moonsprite"),record.id});if(homeOpen_)refresh();else invalidate();
}
void Editor::smokeHomeRecoveries(){
 smoke_=true;pending_=Pending::None;documentOpen_=false;homeOpen_=true;homeSection_=2;homeSectionId_="recovery";
 recentSettingsOverride_=assets_.parent_path()/("home-recovery-test-owned-"+std::to_string(recent::now()));recoveryDirectory_=recentSettingsOverride_/"recovery";std::filesystem::create_directories(recoveryDirectory_);std::ofstream(recentSettingsOverride_/"test-owned.marker")<<"Recovery operation tests only";
 auto check=[](bool value,const char* why){if(!value)throw std::runtime_error(why);};
 Document seed(3,2);seed.beginStroke({2,1},0xff123456);seed.commitStroke();const auto savedPixels=seed.pixels();auto bytes=project::encodeRecoveryProject(seed);project::writeRecoveryFiles(recoveryDirectory_,{"complete","完整作品",std::to_string(recent::now())},*bytes.bytes);
 project::writeRecoveryFiles(recoveryDirectory_,{"broken","损坏草稿",std::to_string(recent::now()-1)},{1,2,3});
 loadHomeSection();refresh();check(recentPane_->count()==2,"Recovery cards not populated");
 auto index=[&](const std::string& id){for(std::size_t i=0;i<recoveryCatalog_.rows().size();++i)if(recoveryCatalog_.rows()[i].id==id)return i;throw std::runtime_error("Missing recovery row");};
 auto until=GetTickCount64()+8000;while(!recentPane_->smokePreview(index("complete"))&&GetTickCount64()<until)Sleep(5);check(recentPane_->smokePreview(index("complete")),"Recovery preview not uploaded");
 check(recentPane_->smokeCard(0).h==62*uiScale,"Recovery four-line geometry");
 const int restoreLocale=runtimePreferences_.index("general.language.Select");for(int locale=0;locale<9;++locale){runtimePreferences_.set("general.language.Select",std::to_string(locale));refresh();recentPane_->smokeOpen(index("broken"));auto expected=preferenceMessage(*this,U"workspace.recovery.restoreError");const auto marker=expected.find(U"{name}");if(marker!=std::u32string::npos)expected.replace(marker,6,U"损坏草稿");check(pending_==Pending::OpenError&&recoveryCatalog_.find("broken")&&status_==expected,"Localized corrupt recovery must retain record and error");resolve(false);}runtimePreferences_.set("general.language.Select",std::to_string(restoreLocale));refresh();
 ui::Manager::getDefault()->dispatchMessages();writeSmokeFrame(display()->nativeSurface().get(),recentSettingsOverride_/"home-recovery-smoke.bmp");
 recentPane_->smokeOpen(index("complete"));check(pending_==Pending::None&&currentDocument().dirty()&&currentPath().empty()&&currentDocument().pixels()==savedPixels&&currentRecovery().originId=="complete"&&currentRecovery().ownedId=="complete","Recovery restore pixels, source ownership and unsaved state");
 recoveryTick(true);until=GetTickCount64()+8000;while((currentRecovery().ticket||currentRecovery().snapshot||currentRecovery().worker.valid())&&GetTickCount64()<until){if(currentRecovery().worker.valid())currentRecovery().worker.wait();recoveryTick(true);}check(project::listRecoveryRecords(recoveryDirectory_).size()==2,"Recovered autosave duplicated source ID");
 showHome(true);loadHomeSection();refresh();
 const auto lockedPath=recoveryDirectory_/"broken.moonsprite";HANDLE handle=CreateFileW(lockedPath.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);check(handle!=INVALID_HANDLE_VALUE,"Owned locked recovery setup");
 const int originalLocale=runtimePreferences_.index("general.language.Select");for(int locale=0;locale<9;++locale){runtimePreferences_.set("general.language.Select",std::to_string(locale));refresh();recentPane_->smokeRemove(index("broken"));until=GetTickCount64()+8000;while(recoveryDiscardWorker_.valid()&&GetTickCount64()<until){homeRecoveryTick();Sleep(2);}check(recoveryCatalog_.find("broken")&&std::filesystem::exists(lockedPath)&&status_==preferenceMessage(*this,U"workspace.recovery.discardError"),"Localized failed discard lost record or message");}CloseHandle(handle);runtimePreferences_.set("general.language.Select",std::to_string(originalLocale));refresh();
 // Test metadata failures through the real card while the restored document
 // stays open. No permission test changes user-owned files.
 const auto metadataPath=recoveryDirectory_/"complete.json",payloadPath=recoveryDirectory_/"complete.moonsprite";
 for(const bool readOnly:{false,true}){
  const auto originalAttributes=GetFileAttributesW(metadataPath.c_str());check(originalAttributes!=INVALID_FILE_ATTRIBUTES,"Recovery sidecar attributes");HANDLE protectedHandle=INVALID_HANDLE_VALUE;
  if(readOnly)check(SetFileAttributesW(metadataPath.c_str(),originalAttributes|FILE_ATTRIBUTE_READONLY),"Protect recovery metadata");else {protectedHandle=CreateFileW(metadataPath.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);check(protectedHandle!=INVALID_HANDLE_VALUE,"Lock recovery metadata");}
  recentPane_->smokeRemove(index("complete"));until=GetTickCount64()+8000;while(recoveryDiscardWorker_.valid()&&GetTickCount64()<until){homeRecoveryTick();Sleep(2);}
  if(protectedHandle!=INVALID_HANDLE_VALUE)CloseHandle(protectedHandle);if(readOnly)check(SetFileAttributesW(metadataPath.c_str(),originalAttributes),"Restore recovery metadata attributes");
  check(recoveryCatalog_.find("complete")&&std::filesystem::exists(payloadPath)&&std::filesystem::exists(metadataPath)&&currentDocument().pixels()==savedPixels&&currentRecovery().suppressed,"Protected metadata lost recovery, card, suppression or live pixels");check(status_==preferenceMessage(*this,U"workspace.recovery.discardError"),"Discard protection failure not reported");
 }

 recentPane_->smokeRemove(index("broken"));until=GetTickCount64()+8000;while(recoveryDiscardWorker_.valid()&&GetTickCount64()<until){homeRecoveryTick();Sleep(2);}check(!recoveryCatalog_.find("broken")&&!std::filesystem::exists(lockedPath),"Discard retry did not remove owned files");
 recentPane_->smokeRemove(index("complete"));until=GetTickCount64()+8000;while(recoveryDiscardWorker_.valid()&&GetTickCount64()<until){homeRecoveryTick();Sleep(2);}check(recoveryCatalog_.count()==0&&currentDocument().pixels()==savedPixels&&currentDocument().dirty()&&currentRecovery().suppressed&&currentRecovery().originId.empty(),"Discard changed live drawing or retained origin");recoveryTick(true);check(project::listRecoveryRecords(recoveryDirectory_).empty()&&!currentRecovery().worker.valid(),"Discarded recovery recreated");
 project::writeRecoveryFiles(recoveryDirectory_,{"save-source","保存来源",std::to_string(recent::now())},*bytes.bytes);restoreRecovery(recoveryDirectory_/"save-source.moonsprite","save-source",U"保存来源");if(pending_==Pending::Open)resolve(true);check(currentRecovery().originId=="save-source","Restored source missing before save");check(savePath(recentSettingsOverride_/"restored.moonsprite"),"Recovered document save failed");check(!std::filesystem::exists(recoveryDirectory_/"save-source.moonsprite")&&currentRecovery().originId.empty()&&!currentDocument().dirty(),"Successful save retained source recovery");
 project::writeRecoveryFiles(recoveryDirectory_,{"close-source","关闭来源",std::to_string(recent::now())},*bytes.bytes);restoreRecovery(recoveryDirectory_/"close-source.moonsprite","close-source",U"关闭来源");check(currentRecovery().originId=="close-source","Close source not attached");closeDocumentTab();check(std::filesystem::exists(recoveryDirectory_/"close-source.moonsprite"),"Closing recovered tab deleted recovery origin");showHome(true);loadHomeSection();refresh();
 // Interrupted payload-only commit is discoverable through the actual home UI.
 {std::ofstream orphan(recoveryDirectory_/"orphan-source.moonsprite",std::ios::binary);orphan.write(reinterpret_cast<const char*>(bytes.bytes->data()),std::streamsize(bytes.bytes->size()));check(bool(orphan),"Orphan recovery fixture write");}
 loadHomeSection();refresh();check(recoveryCatalog_.find("orphan-source")&&!std::filesystem::exists(recoveryDirectory_/"orphan-source.json"),"Payload-only recovery not discovered");
 recentPane_->smokeOpen(index("orphan-source"));check(pending_==Pending::None&&currentDocument().dirty()&&currentPath().empty()&&currentDocument().pixels()==savedPixels&&currentRecovery().originId=="orphan-source"&&currentDocument().name()==seed.name()+U"（恢复）","Orphan recovery actual restore and archive name");
 showHome(true);loadHomeSection();refresh();recentPane_->smokeRemove(index("orphan-source"));until=GetTickCount64()+8000;while(recoveryDiscardWorker_.valid()&&GetTickCount64()<until){homeRecoveryTick();Sleep(2);}check(!recoveryCatalog_.find("orphan-source")&&!std::filesystem::exists(recoveryDirectory_/"orphan-source.moonsprite")&&currentDocument().pixels()==savedPixels,"Orphan recovery discard lost live pixels");
 // Independent binary fixture for a pending name equal to its safe ID. The
 // archive still has a different name and the public JSON is intentionally old.
 project::writeRecoveryFiles(recoveryDirectory_,{"pending-id","old pending name","1700000000000"},*bytes.bytes);
 const auto metadata=project::encodeRecoveryRecord({"pending-id","pending-id","1900000000000"});project::Bytes descriptor{'M','S','R','E','C','0','1','\n'};const auto length=std::uint64_t(bytes.bytes->size());for(int i=0;i<8;++i)descriptor.push_back(std::uint8_t(length>>(8*i)));
 std::uint32_t crc=~0u;for(auto byte:*bytes.bytes){crc^=byte;for(int bit=0;bit<8;++bit)crc=(crc>>1)^(0xedb88320u&(0u-(crc&1u)));}crc=~crc;for(int i=0;i<4;++i)descriptor.push_back(std::uint8_t(crc>>(8*i)));descriptor.insert(descriptor.end(),metadata.begin(),metadata.end());
 {std::ofstream file(recoveryDirectory_/"pending-id.recovery-pending",std::ios::binary);file.write(reinterpret_cast<const char*>(descriptor.data()),std::streamsize(descriptor.size()));check(bool(file),"Pending descriptor fixture write");}
 // Leave only the fully written native temp, without mutating it on scan.
 const auto staged=recoveryDirectory_/"pending-id.moonsprite.1.2.3.tmp";std::filesystem::rename(recoveryDirectory_/"pending-id.moonsprite",staged);
 loadHomeSection();refresh();check(recoveryCatalog_.find("pending-id")&&recoveryCatalog_.find("pending-id")->name=="pending-id"&&!std::filesystem::exists(recoveryDirectory_/"pending-id.moonsprite")&&std::filesystem::exists(staged),"Pending temp not discovered read-only in home list");
 until=GetTickCount64()+8000;while(!recentPane_->smokePreview(index("pending-id"))&&GetTickCount64()<until)Sleep(5);const auto tempPreview=recentPane_->smokePreview(index("pending-id"));check(tempPreview,"Pending temp preview did not use logical project format");
 recentPane_->smokeOpen(index("pending-id"));check(pending_==Pending::None&&currentDocument().name()==U"pending-id（恢复）"&&currentDocument().pixels()==savedPixels&&currentRecovery().originId=="pending-id","Pending name equal to ID restored archive fallback instead");
 recoveryTick(true);until=GetTickCount64()+8000;while((currentRecovery().ticket||currentRecovery().snapshot||currentRecovery().worker.valid())&&GetTickCount64()<until){if(currentRecovery().worker.valid())currentRecovery().worker.wait();recoveryTick(true);}check(!std::filesystem::exists(staged)&&std::filesystem::exists(recoveryDirectory_/"pending-id.moonsprite")&&!std::filesystem::exists(recoveryDirectory_/"pending-id.recovery-pending")&&!project::readPendingRecoveryRecord(recoveryDirectory_/"pending-id.moonsprite","pending-id"),"Autosave did not complete interrupted descriptor");
 showHome(true);loadHomeSection();refresh();recentPane_->smokeRemove(index("pending-id"));until=GetTickCount64()+8000;while(recoveryDiscardWorker_.valid()&&GetTickCount64()<until){homeRecoveryTick();Sleep(2);}check(!recoveryCatalog_.find("pending-id")&&currentDocument().pixels()==savedPixels,"Pending recovery discard lost live drawing");
 std::vector<project::RecoveryRecord> many;for(int i=0;i<10000;++i)many.push_back({"row-"+std::to_string(i),"虚拟恢复行","0"});recentPane_->setRecoveries(many,recoveryDirectory_,7);recentPane_->smokeScrollTo(5000*92*uiScale);check(recentPane_->count()==10000&&recentPane_->controlRows()<128,"Recovery list created every control");
 auto bar=recentPane_->smokeScrollBar();check(bar->isVisible(),"Recovery scrollbar hidden");auto point=bar->thumbBounds().center();const auto before=recentPane_->smokeScroll();ui::MouseMessage down(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,point);bar->onProcessMessage(&down);check(bar->hasCapture(),"Recovery scrollbar capture");point.y+=3;ui::MouseMessage move(ui::kMouseMoveMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,point);bar->onProcessMessage(&move);ui::MouseMessage up(ui::kMouseUpMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,point);bar->onProcessMessage(&up);check(!bar->hasCapture()&&recentPane_->smokeScroll()!=before,"Recovery scrollbar drag mapping");recentPane_->setActive(false);
 for(int locale=0;locale<9;++locale){const auto id="locale-restore-"+std::to_string(locale);project::writeRecoveryFiles(recoveryDirectory_,{id,"Language fixture",std::to_string(recent::now())},*bytes.bytes);runtimePreferences_.set("general.language.Select",std::to_string(locale));restoreRecovery(recoveryDirectory_/std::filesystem::u8path(id+".moonsprite"),id,U"Language fixture");auto expected=preferenceMessage(*this,U"core.recovery.restoredName");auto marker=expected.find(U"{name}");if(marker!=std::u32string::npos)expected.replace(marker,6,U"Language fixture");auto message=preferenceMessage(*this,U"workspace.recovery.restored");marker=message.find(U"{name}");if(marker!=std::u32string::npos)message.replace(marker,6,U"Language fixture");check(currentDocument().name()==expected&&status_==message&&currentDocument().dirty()&&currentPath().empty()&&currentDocument().pixels()==savedPixels&&std::filesystem::exists(recoveryDirectory_/std::filesystem::u8path(id+".moonsprite")),"Localized recovery name/status/source protection");}runtimePreferences_.set("general.language.Select",std::to_string(restoreLocale));configurePreferencesLanguage(*this,assets_,restoreLocale);
}
}
