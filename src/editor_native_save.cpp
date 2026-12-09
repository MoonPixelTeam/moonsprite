#include "editor.h"
#include "native_progress_motion.h"
#include "native_app_luminance.h"
#include "ui_frame_capture.h"
#include "project_import.h"
#include "project_encode.h"
#include "project_file.h"
#include "recovery_store.h"
#include "layer_panel_state_json.h"
#include "document_save_policy.h"
#include "image_decode.h"
#include "image_export.h"
#include "image_save.h"
#include "timelapse_session.h"
#include "save_as_dialog.h"
#include <fstream>
namespace moon::editor {
__declspec(noinline) void Editor::smokeDesktopStartup(){
 smoke_=true;
 auto require=[](bool value,const char* why){if(!value)throw std::runtime_error(why);};
 initializeEmptyWorkspace();require(!documentOpen_&&homeOpen_&&projects_.empty(),"Fresh desktop retained a user document");
 const auto root=assets_.parent_path()/"desktop-startup-test-owned";std::filesystem::create_directories(root);std::ofstream(root/"test-owned.marker")<<"desktop startup acceptance";
 const auto first=root/L"首次打开.moonsprite",second=root/L"再次打开.moonsprite";
 auto seed=std::make_unique<Document>(2,1);seed->beginStroke({0,0},0xff123456);seed->commitStroke();project::saveDocumentAtomic(*seed,first);
 seed=std::make_unique<Document>(2,1);seed->beginStroke({0,0},0xffabcdef);seed->commitStroke();project::saveDocumentAtomic(*seed,second);
 openPath(first);require(pending_==Pending::None&&projects_.size()==1&&documentOpen_&&!homeOpen_&&currentDocument().pixels()[0]==0xff123456,"First file open created a phantom blank tab");
 const auto firstIdentity=currentDocument().identity();const auto firstId=currentDocument().projectId();openPath(first);require(projects_.size()==2&&currentDocument().identity()!=firstIdentity&&currentDocument().projectId()!=firstId,"Repeated file did not create an independent session");
 auto explicitBlank=std::make_unique<Document>(2,1);const auto blankIdentity=explicitBlank->identity();addProject(std::move(*explicitBlank));require(projects_.size()==3&&!currentDocument().dirty(),"Explicit clean new document was not registered");
 openPath(second);require(pending_==Pending::None&&projects_.size()==4&&resolveSession(blankIdentity).has_value(),"Opening a file removed explicit clean untitled work");
 activateProject(resolveSession(blankIdentity)->index);currentDocument().beginStroke({1,0},0xffabcdef);currentDocument().commitStroke();const auto history=currentDocument().historyPosition();openPath(first);
 const auto blank=resolveSession(blankIdentity);require(blank&&blank->value.dirty()&&blank->value.pixels()[1]==0xffabcdef&&blank->value.historyPosition()==history&&projects_.size()==5&&currentDocument().identity()!=firstIdentity,"Opening an existing file lost explicit unsaved work");
 bool refused=false;try{initializeEmptyWorkspace();}catch(const std::logic_error&){refused=true;}require(refused&&projects_.size()==5&&resolveSession(blankIdentity)->value.dirty(),"Startup initialization accepted existing user sessions");
 std::ofstream(root/"passed.txt")<<"Empty home, first/repeated file, explicit clean/dirty documents and late initialization refusal passed";
}
void verifySaveFeedbackLanguage(ui::Widget&,const PixelFont&);
void verifyRecordingChoiceLanguage(const PixelFont&,const Skin&,const Skin&,std::shared_ptr<PreferencesLanguage>,ui::Display*,const gfx::Rect&,const std::filesystem::path&);
namespace {
// The large lifecycle diagnostic must not reserve one Document return slot for
// every reopen assertion in its caller. Keep this fixture frame independent.
__declspec(noinline) std::unique_ptr<Document> openNativeSaveFixture(const std::shared_ptr<const project::Bytes>& bytes){return std::make_unique<Document>(project::createEditableDocument(project::prepareEditableImport(project::readProjectManifest(bytes))));}
}
void Editor::smokeNativeSaveLifecycle(){
 smoke_=true;asyncSaveForSmoke_=true;homeOpen_=false;documentOpen_=true;pending_=Pending::None;queuedSaves_.clear();
 auto check=[](bool value,const char* why){if(!value)throw std::runtime_error(why);};
 const auto root=assets_.parent_path()/"native-save-ui-owned"/(std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64()));
 std::filesystem::create_directories(root);recoveryDirectory_=root/"recovery";runtimePreferences_.set("files.projectBackupEnabled","false");
 auto read=[](const std::filesystem::path& path){std::ifstream file(path,std::ios::binary);if(!file)throw std::runtime_error("Cannot read native save fixture");return std::make_shared<const project::Bytes>((std::istreambuf_iterator<char>(file)),std::istreambuf_iterator<char>());};
 auto open=[&](const std::filesystem::path& path){return openNativeSaveFixture(read(path));};
 auto finish=[&]{const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(20);do{check(std::chrono::steady_clock::now()<until,"Native save lifecycle timeout");saveTick();if(saveJob_.worker.valid())saveJob_.worker.wait_for(std::chrono::milliseconds(1));else std::this_thread::sleep_for(std::chrono::milliseconds(1));}while(pending_==Pending::Saving||(pending_==Pending::None&&(!backgroundSaves_.empty()||!deferredSaveCloses_.empty()||closeAfterBackgroundSaves_||!queuedSaves_.empty()||queuedSaveResume_!=Pending::None||queuedSaveClose_)));};
 // Only defer UI acknowledgement. The wrapped worker still performs the real
 // snapshot/encoder/atomic write; destruction always releases the gate on error.
 struct Gate {std::promise<void> promise;~Gate(){promise.set_value();}};
 auto hold=[&]{while(saveJob_.snapshot)saveTick();check(saveJob_.worker.valid(),"Native save did not dispatch worker");auto gate=std::make_unique<Gate>();auto wait=gate->promise.get_future().share();saveJob_.worker=std::async(std::launch::async,[prior=std::move(saveJob_.worker),wait]()mutable{auto result=prior.get();wait.wait();return result;});return gate;};
 auto dot=[&](int x,Pixel color){currentDocument().beginStroke({x,0},color);currentDocument().commitStroke();};
 auto seed=[&](const char* name){check(!currentRecovery().worker.valid()&&!saveJob_.worker.valid()&&backgroundSaves_.empty()&&deferredSaveCloses_.empty(),"Previous fixture worker still owned");RecoverySession empty;currentRecovery()=std::move(empty);projects_.clear();activeProject_=0;replaceDocumentForSmoke(Document::withBuiltinPalette(4,2,U"Native save"));dot(0,0xff123456);currentDocument().setImportedSymmetryCenter({1.25,-2.75});currentPath()=root/name;documentOpen_=true;homeOpen_=false;pending_=Pending::None;queuedSaves_.clear();queuedSaveResume_=Pending::None;queuedSaveClose_=false;ensureProjects();refresh();};
 auto recovery=[&]{currentRecovery().ownedId="native-save-owned";currentRecovery().originId=currentRecovery().ownedId;currentRecovery().ownedIdentity=currentDocument().identity();project::writeRecoveryFiles(recoveryDirectory_,{currentRecovery().ownedId,"Native save","1"},*project::encodeRecoveryProject(currentDocument()).bytes);};
 auto drainRecovery=[&]{if(currentRecovery().worker.valid())currentRecovery().worker.wait();auto preferences=recoveryPreferences_;preferences.enabled=false;const auto result=currentRecovery().tick(currentDocument(),preferences,recoveryDirectory_,false);check(result.error.empty(),"Native save recovery cleanup failed");};
 auto originalChooser=chooseSaveFile_;
 auto originalDecision=asepriteSaveDecisionForSmoke_;
 if(std::wstring(GetCommandLineW()).find(L"--save-as-layout-only")!=std::wstring::npos){
  seed("compact-save-as.moonsprite");
  for(int locale=0;locale<9;++locale){configurePreferencesLanguage(*this,assets_,locale);SaveAsDialog form(font_,skin_,toolIcons_,"Example","moonsprite",root,root,root,{50,100,200},[]{return std::vector<recent_export_paths::Item>{};},[](const auto&,const auto&)->std::optional<std::filesystem::path>{return {};},[](const auto&){return false;},preferencesLanguage(*this));form.setDisplay(display(),false);auto size=form.minimumDialogSize(0);form.setBounds({bounds().x+20,bounds().y+20,size.w,size.h});form.smokeLanguage();}
  return;
 }
 try{
  if(std::wstring(GetCommandLineW()).find(L"--native-save-check")!=std::wstring::npos){
   const int originalLocale=runtimePreferences_.index("general.language.Select");
   const auto denied=root/"language-save-directory.moonsprite";std::filesystem::create_directory(denied);
   for(int locale=0;locale<9;++locale){
    runtimePreferences_.set("general.language.Select",std::to_string(locale));seed("language-confirm.moonsprite");
    const auto identity=currentDocument().identity(),history=currentDocument().historyPosition();const auto pixels=currentDocument().pixels();
    for(int cancel=0;cancel<3;++cancel){ask(Pending::CloseDocument);check(pending_==Pending::CloseDocument&&saveBeforeClose_->caption==preferenceMessage(*this,U"common.save")&&discard_->caption==preferenceMessage(*this,U"app.discard")&&keep_->caption==preferenceMessage(*this,U"common.cancel"),"Unsaved confirmation language");const auto keepAt=std::find(children().begin(),children().end(),keep_),discardAt=std::find(children().begin(),children().end(),discard_),saveAt=std::find(children().begin(),children().end(),saveBeforeClose_);check(keepAt<discardAt&&discardAt<saveAt,"Unsaved keyboard order differs from visible order");const auto modal=toDisplay(modalBounds(uiLogical(clientBounds())));check(modal.contains(keep_->bounds())&&modal.contains(discard_->bounds())&&modal.contains(saveBeforeClose_->bounds())&&keep_->bounds().x2()<discard_->bounds().x&&discard_->bounds().x2()<saveBeforeClose_->bounds().x,"Unsaved legacy action order/layout");for(auto button:{keep_,discard_,saveBeforeClose_})check(button->bounds().w/uiScale>=font_.measure(button->caption)+16,"Unsaved translated action clipped");std::u32string actual;for(const auto& line:modalErrorLines(modal.w/uiScale-20))actual+=line;check(actual.find(currentDocument().name())!=std::u32string::npos,"Unsaved confirmation missing document name");if(locale==0&&cancel==0){manager()->dontWaitEvents();manager()->generateMessages();manager()->dispatchMessages();invalidate();manager()->flushRedraw();manager()->generateMessages();manager()->dispatchMessages();writeSmokeFrame(display()->nativeSurface().get(),root/"unsaved-confirmation.bmp");}if(cancel==0)keep_->Click();else if(cancel==1)dialogClose_->Click();else{ui::KeyMessage escape(ui::kKeyDownMessage,ui::kKeyEsc,ui::kKeyNoneModifier,0,0);onProcessMessage(&escape);}check(pending_==Pending::None&&documentOpen_&&currentDocument().identity()==identity&&currentDocument().historyPosition()==history&&currentDocument().pixels()==pixels&&currentDocument().dirty(),"Unsaved cancel changed live document");}
    openPath(root/"missing-language-file.moonsprite");check(pending_==Pending::OpenError&&errorTitle_==preferenceMessage(*this,U"workspace.open.error")&&!openError_.empty()&&keep_->caption==preferenceMessage(*this,U"common.ok"),"Actual open error language/details");keep_->Click();
    savePath(denied);finish();check(pending_==Pending::OpenError&&errorTitle_==preferenceMessage(*this,U"workspace.save.error")&&!openError_.empty()&&currentDocument().identity()==identity&&currentDocument().pixels()==pixels&&currentDocument().dirty(),"Actual save error language/document protection");keep_->Click();
   }
   runtimePreferences_.set("general.language.Select",std::to_string(originalLocale));seed("long-unsaved-name.moonsprite");currentDocument().markRecovered(std::u32string(1200,U'名'));ask(Pending::CloseDocument);check(errorScrollBar_->isVisible(),"Long unsaved name requires scrollable full content");const auto modal=modalBounds(uiLogical(clientBounds()));std::size_t retained=0;for(const auto& line:modalErrorLines(modal.w-20))retained+=std::count(line.begin(),line.end(),U'名');check(retained==1200,"Long unsaved name was truncated");ui::MouseMessage wheel(ui::kMouseWheelMessage,os::PointerType::Mouse,ui::kButtonNone,ui::kKeyNoneModifier,toDisplay(modal).center(),{0,3});processModalInput(&wheel);check(errorScrollPixels_>0,"Unsaved confirmation did not scroll");keep_->Click();
  }
  if(std::wstring(GetCommandLineW()).find(L"--native-save-check")!=std::wstring::npos){
   const int priorLocale=runtimePreferences_.index("general.language.Select");
   for(int locale=0;locale<9;++locale){runtimePreferences_.set("general.language.Select",std::to_string(locale));
    for(bool saveAs:{false,true}){seed(saveAs?"locale-save-as-source.moonsprite":"locale-save.moonsprite");const auto expected=currentDocument().pixels();const auto destination=root/("locale-save-as-"+std::to_string(locale)+".moonsprite");chooseSaveFile_=[&](OPENFILENAMEW* dialog){wcsncpy_s(dialog->lpstrFile,dialog->nMaxFile,destination.c_str(),_TRUNCATE);dialog->nFilterIndex=1;return true;};saveProject(saveAs);auto held=hold();check(pending_==Pending::Saving&&bool(getProperty("moonsprite.save-as-feedback"))==saveAs,"Save progress kind lost requested Save As");verifySaveFeedbackLanguage(*this,font_);if(locale==0&&saveAs){manager()->dontWaitEvents();manager()->generateMessages();manager()->dispatchMessages();invalidate();manager()->flushRedraw();writeSmokeFrame(display()->nativeSurface().get(),root/"save-as-progress-language.bmp");}held.reset();finish();check(status_==preferenceMessage(*this,U"workspace.save.done")&&!currentDocument().dirty()&&open(currentPath())->pixels()==expected,"Localized exact save completion or persisted pixels");}
    seed("locale-save-newer.moonsprite");const auto priorPixels=currentDocument().pixels();saveProject(false);auto held=hold();dismissSaveProgress();dot(1,0xff665544);held.reset();finish();check(status_==currentDocument().name()+U"："+preferenceMessage(*this,U"workspace.save.newerChanges")&&currentDocument().dirty()&&open(currentPath())->pixels()==priorPixels,"Localized older revision save must retain dirty and old disk pixels");
   }
   chooseSaveFile_=originalChooser;runtimePreferences_.set("general.language.Select",std::to_string(priorLocale));configurePreferencesLanguage(*this,assets_,priorLocale);
   if(std::wstring(GetCommandLineW()).find(L"--save-feedback-only")!=std::wstring::npos)return;
  }
  const bool encoderFailures=std::wstring(GetCommandLineW()).find(L"--save-encoder-failure-only")!=std::wstring::npos;
  if(encoderFailures||std::wstring(GetCommandLineW()).find(L"--save-format-failure-only")!=std::wstring::npos){
   // Keep the matrix frame separate from the large existing native-save suite.
   std::function<void()> scenario=[&]{
   std::ofstream trace(root/(encoderFailures?"encoder-failure-stages.txt":"format-failure-stages.txt"));int completed=0;
   for(auto format:{SaveImageFormat::Native,SaveImageFormat::Png,SaveImageFormat::Jpeg,SaveImageFormat::Webp,SaveImageFormat::Svg,SaveImageFormat::Ico,SaveImageFormat::Bmp,SaveImageFormat::Gif,SaveImageFormat::Psd,SaveImageFormat::Ase,SaveImageFormat::Aseprite})for(int mode=0;mode<(format==SaveImageFormat::Native?3:4);++mode){
    if(encoderFailures&&format==SaveImageFormat::Native)continue;
    const bool sourceOnly=mode==3;const auto extension=format==SaveImageFormat::Native?L".moonsprite":saveImageExtension(format);
    const auto name="format-"+std::to_string(int(format))+"-"+std::to_string(mode);
    trace<<"begin "<<name<<std::endl;seed((name+".moonsprite").c_str());
    const auto target=root/std::filesystem::path(std::filesystem::u8path(name).wstring()+extension);
    savePath(target,true);finish();check(pending_==Pending::None&&!currentDocument().dirty(),"Format baseline save failed");
    if(sourceOnly){currentPath()=root/(name+"-project.moonsprite");currentDocument().setSourceFilePath(target);}
    dot(2,0xfff0e0d0);
    if(encoderFailures)check(currentDocument().resizeCanvas(1025,17),"Cannot prepare actual encoder dimension/budget rejection");
    recovery();
    const auto owner=activeSession_;const auto identity=currentDocument().identity();const auto oldPath=currentPath(),oldSource=currentDocument().sourceFilePath();const auto archive=currentDocument().sourceArchive();const auto projectId=currentDocument().projectId();
    const auto pixels=currentDocument().canvasPixels();const auto history=currentDocument().historySize(),revision=currentDocument().revision();const auto original=*read(target);const auto recoveryFile=recoveryDirectory_/"native-save-owned.moonsprite";const auto originalRecovery=*read(recoveryFile);
    HANDLE handle=INVALID_HANDLE_VALUE;
    if(!encoderFailures){handle=CreateFileW(target.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);check(handle!=INVALID_HANDLE_VALUE,"Cannot lock format target");}
    struct FileLock {HANDLE handle;~FileLock(){if(handle!=INVALID_HANDLE_VALUE)CloseHandle(handle);}} locked{handle};
    if(mode==2)pending_=Pending::CloseDocument;
    if(encoderFailures)requestedSaveScale_=6400;
    savePath(target,true,sourceOnly);auto gate=hold();std::shared_ptr<ProjectSession> survivor;std::vector<Pixel> survivorPixels;std::filesystem::path survivorPath;
    if(mode==1){closePaletteModal();addProject(Document::withBuiltinPalette(4,2,U"Failure survivor"));currentPath()=root/(name+"-survivor.moonsprite");dot(1,0xff112233);survivor=activeSession_;survivorPixels=currentDocument().canvasPixels();survivorPath=currentPath();}
    gate.reset();finish();
    check(pending_==Pending::OpenError&&documentOpen_&&saveProjectIndex(identity).has_value()&&owner->value->dirty(),"Failed format save closed/cleaned owner or hid failure");
    if(encoderFailures)check(openError_.find(U"budget")!=std::u32string::npos||openError_.find(U"超限")!=std::u32string::npos,"Failure did not come from actual encoder admission");
    check(owner->path==oldPath&&owner->value->sourceFilePath()==oldSource&&owner->value->sourceArchive()==archive&&owner->value->projectId()==projectId&&owner->value->canvasPixels()==pixels&&owner->value->historySize()==history&&owner->value->revision()==revision,"Failed format save changed baseline, path, artwork or history");
    check(*read(target)==original&&*read(recoveryFile)==originalRecovery&&owner->recovery.ownedId=="native-save-owned"&&owner->recovery.originId=="native-save-owned"&&deferredSaveCloses_.empty(),"Failed format save changed target/recovery or retained close continuation");
    if(survivor)check(activeSession_==survivor&&currentDocument().canvasPixels()==survivorPixels&&currentPath()==survivorPath,"Inactive format failure changed active B");
    if(locked.handle!=INVALID_HANDLE_VALUE)CloseHandle(locked.handle);locked.handle=INVALID_HANDLE_VALUE;resolve(false);
    if(encoderFailures)requestedSaveScale_=100;
    savePath(target,true,sourceOnly,identity);finish();
    check(pending_==Pending::None&&!owner->value->dirty()&&owner->value->canvasPixels()==pixels&&owner->value->historySize()==history&&*read(target)!=original,"Format explicit retry failed or changed artwork/history");
    check(owner->path==(sourceOnly?oldPath:target),"Format retry source-only/path acknowledgement changed");
    if(survivor){check(activeSession_==survivor&&currentDocument().canvasPixels()==survivorPixels&&currentPath()==survivorPath,"Inactive format retry activated/modified B");activateProject(0);}
    drainRecovery();check(owner->recovery.ownedId.empty()&&owner->recovery.originId.empty()&&!std::filesystem::exists(recoveryFile),"Exact format retry did not acknowledge recovery cleanup");
    trace<<"completed="<<++completed<<" "<<name<<std::endl;
   }
   check(completed==(encoderFailures?40:43),"Format failure matrix incomplete");
   std::ofstream(root/(encoderFailures?"encoder-failure-result.txt":"format-failure-result.txt"))<<(encoderFailures?"40 actual encoder dimension/budget rejections across10 image formats; corrected-scale explicit retry. No encoding or persistence mock.\n":"43 real async commit failures/retries across11 formats; no encoder or persistence mock.\n");
   };scenario();chooseSaveFile_=std::move(originalChooser);asepriteSaveDecisionForSmoke_=std::move(originalDecision);asyncSaveForSmoke_=false;return;
  }
  if(std::wstring(GetCommandLineW()).find(L"--backup-save-check")!=std::wstring::npos){
   // Keep this independent fixture frame off the already large general suite.
   std::function<void()> backupCheck=[&]{
   runtimePreferences_.set("files.saveOriginalFormat","true");runtimePreferences_.set("files.saveFormat.Select","0");
   int choices=0,confirmations=0;asepriteSaveDecisionForSmoke_=[&](bool,const auto&){++confirmations;return 2;};
   auto choose=[&](const std::filesystem::path& path,unsigned filter=1){chooseSaveFile_=[&,path,filter](OPENFILENAMEW* chooser){++choices;wcsncpy_s(chooser->lpstrFile,chooser->nMaxFile,path.c_str(),_TRUNCATE);chooser->nFilterIndex=filter;return true;};};
   auto cancel=[&]{chooseSaveFile_=[&](OPENFILENAMEW*){++choices;return false;};};
   Document original=Document::withBuiltinPalette(4,2,U"Archive internal name");original.beginStroke({0,0},0xff123456);original.commitStroke();original.setFrameDuration(43);original.addFrame(true);original.setFrameDuration(217);original.setImportedSymmetryCenter({1.25,-2.75});original.addReferenceImage({"backup-reference",1,1,std::make_shared<const std::vector<Pixel>>(1,0x00123456)});
   const auto encoded=project::encodeEditableProject(original);const auto backup=root/"Recovered.MOONSPRITE.BAK";writeExportBytesAtomic(backup,*encoded.bytes);const auto originalBytes=*read(backup);
   auto unchanged=[&]{check(*read(backup)==originalBytes,"Ordinary save changed original backup bytes");};
   auto loadBackup=[&]{seed("backup-sentinel.moonsprite");currentDocument().markSaved();openPath(backup);check(pending_==Pending::None&&currentPath().empty()&&currentDocument().sourceFilePath().empty()&&!currentDocument().dirty()&&!currentDocument().canUndo()&&currentDocument().name()==U"Recovered.MOONSPRITE","Backup open path/name/clean history");check(currentDocument().pixels()==original.pixels()&&currentDocument().timeline().state().frames.size()==2&&currentDocument().timeline().state().frames.back().duration==217&&currentDocument().referenceImages().size()==1&&currentDocument().referenceImages()[0].pixels->at(0)==0x00123456,"Backup open lost pixels, frames or reference resource");unchanged();};
   loadBackup();const auto openedId=currentDocument().identity();const auto openedProject=currentDocument().projectId();const auto tabs=projects_.size();openPath(backup);check(currentDocument().identity()!=openedId&&currentDocument().projectId()!=openedProject&&projects_.size()==tabs+1,"Repeated backup did not create an independent session");
   const auto history=currentDocument().historySize();cancel();check(!saveProject(false)&&choices==1&&confirmations==0&&currentPath().empty()&&currentDocument().sourceFilePath().empty()&&!currentDocument().dirty()&&currentDocument().historySize()==history,"Clean backup Save skipped chooser or mutated identity/history");unchanged();
   // The actual Save menu and shortcut enter the same guarded target policy.
   requestFocus();ui::KeyMessage saveKey(ui::kKeyDownMessage,ui::kKeyS,ui::kKeyCtrlModifier,0,0);check(routeShortcutMessage(&saveKey)==1&&choices==2,"Backup Ctrl+S bypassed target chooser");
   dot(1,0xffabcdef);const auto edited=currentDocument().pixels();const auto destination=root/"backup-saved.moonsprite";choose(destination);menuItems_.at("save")->Click();finish();
   check(pending_==Pending::None&&!currentDocument().dirty()&&currentPath()==destination&&open(destination)->pixels()==edited&&open(destination)->referenceImages().size()==1&&open(destination)->symmetryCenter().y==-2.75,"Backup native save/reopen lost document data");unchanged();
   const int afterSave=choices;dot(2,0xff998877);const auto latest=currentDocument().pixels();cancel();saveProject(false);finish();check(choices==afterSave&&!currentDocument().dirty()&&open(destination)->pixels()==latest,"Saved backup copy still requested target chooser");unchanged();
   // Save As preserves the first saved copy and does not return to the backup.
   const auto copy=root/"backup-copy.moonsprite";choose(copy);saveProject(true);finish();check(currentPath()==copy&&open(copy)->pixels()==latest&&open(destination)->pixels()==latest,"Backup Save As identity or original copy");unchanged();
   loadBackup();dot(2,0xff556677);const auto identity=currentDocument().identity();const auto failedPixels=currentDocument().pixels();const auto failed=root/"blocked.moonsprite";std::filesystem::create_directory(failed);choose(failed);saveProject(false);finish();check(pending_==Pending::OpenError&&currentDocument().identity()==identity&&currentDocument().dirty()&&currentPath().empty()&&currentDocument().sourceFilePath().empty()&&currentDocument().pixels()==failedPixels&&std::filesystem::is_directory(failed),"Failed backup save changed identity/savepoint");unchanged();resolve(false);
   choose(root/"backup-retry.moonsprite");saveProject(false);finish();check(pending_==Pending::None&&!currentDocument().dirty()&&open(currentPath())->pixels()==failedPixels,"Backup failed save retry");unchanged();
   loadBackup();dot(3,0xff778899);const auto closeIdentity=currentDocument().identity();const auto closePixels=currentDocument().pixels();ask(Pending::CloseDocument);check(pending_==Pending::CloseDocument,"Dirty backup close omitted confirmation");cancel();saveBeforeClose_->Click();check(pending_==Pending::CloseDocument&&currentDocument().identity()==closeIdentity&&currentDocument().dirty()&&saveProjectIndex(closeIdentity).has_value(),"Canceled save-before-close discarded backup document");unchanged();
   const auto closing=root/"backup-close.moonsprite";choose(closing);saveBeforeClose_->Click();finish();check(pending_==Pending::None&&!saveProjectIndex(closeIdentity)&&open(closing)->pixels()==closePixels,"Save-before-close did not await actual backup write");unchanged();
   // With no valid direct target, original-format preference uses the configured
   // default; disabling it requests native directly without a redundant prompt.
   for(bool originalFormat:{true,false})for(int preferred:{0,1,8}){
    loadBackup();runtimePreferences_.set("files.saveOriginalFormat",originalFormat?"true":"false");runtimePreferences_.set("files.saveFormat.Select",std::to_string(preferred));
    const auto expected=originalFormat?preferredSaveImageFormat(preferred):SaveImageFormat::Native;const auto before=confirmations;
    chooseSaveFile_=[&](OPENFILENAMEW* chooser){++choices;check(chooser->nFilterIndex==(expected==SaveImageFormat::Png?4u:expected==SaveImageFormat::Aseprite?2u:1u),"Backup default format chooser mismatch");check(std::filesystem::path(chooser->lpstrFile).extension()==saveImageExtension(expected),"Backup initial name has wrong format suffix");return false;};
    check(!saveProject(false)&&currentPath().empty()&&currentDocument().sourceFilePath().empty()&&!currentDocument().dirty(),"Canceled backup preferred-format save changed state");check(originalFormat||confirmations==before,"No-target save showed redundant project confirmation");unchanged();
   }
   runtimePreferences_.set("files.saveOriginalFormat","true");runtimePreferences_.set("files.saveFormat.Select","0");
   // Save As to another encoder still changes the saved identity, never backup.
   loadBackup();const auto png=root/"backup-export.png";choose(png,4);saveProject(true);finish();check(pending_==Pending::None&&!currentDocument().dirty()&&currentPath()==png&&openRasterImage(png).pixels()==original.pixels(),"Backup PNG Save As path/pixels");unchanged();
   for(const auto* invalid:{L"synthetic.unknown",L"synthetic.moonsprite.bak"}){loadBackup();currentPath()=root/invalid;currentDocument().setSourceFilePath(destination);cancel();const int before=choices;check(!saveProject(false)&&choices==before+1,"Invalid saved target fell back to source");check(open(destination)->pixels()==latest,"Invalid saved target overwrote original source");unchanged();}
   // GIF signature has priority over the project-backup extension. Opening it
   // still clears both paths and uses the filename without only the final .bak.
   seed("gif-sentinel.moonsprite");currentDocument().markSaved();const auto gifBackup=root/"Animation.moonsprite.bak";const auto gifBytes=encodeSaveImage(original,SaveImageFormat::Gif);writeExportBytesAtomic(gifBackup,gifBytes);openPath(gifBackup);
   check(pending_==Pending::None&&currentPath().empty()&&currentDocument().sourceFilePath().empty()&&currentDocument().name()==U"Animation.moonsprite"&&!currentDocument().dirty()&&!currentDocument().canUndo()&&currentDocument().timeline().state().frames.size()==2&&currentDocument().timeline().state().frames.back().duration==220,"GIF-signature backup identity/timing");
   const auto gifPixels=currentDocument().pixels();choose(root/"gif-backup-saved.moonsprite");saveProject(false);finish();check(pending_==Pending::None&&!currentDocument().dirty()&&open(currentPath())->pixels()==gifPixels&&open(currentPath())->timeline().state().frames.size()==2&&*read(gifBackup)==gifBytes,"GIF backup native save/reopen mutated source");unchanged();
   chooseSaveFile_=std::move(originalChooser);asepriteSaveDecisionForSmoke_=std::move(originalDecision);asyncSaveForSmoke_=false;
   std::ofstream(root/"backup-result.txt")<<"Backup archive/GIF signature identity, clean history, duplicate open, clean cancel/CtrlS/menu, native/PNG SaveAs/reopen, ordinary save after copy, failure/retry, close cancel/save completion, default format matrix and invalid saved priority passed. Original backup bytes unchanged. Real editor/loader/encoder/atomic writer; chooser callback injected.\n";
   };backupCheck();return;
  }
  {
   const int priorLocale=runtimePreferences_.index("general.language.Select");seed("save-as-language-owner.moonsprite");const auto identity=currentDocument().identity(),history=currentDocument().historyPosition();
   for(int locale=0;locale<9;++locale){runtimePreferences_.set("general.language.Select",std::to_string(locale));configurePreferencesLanguage(*this,assets_,locale);bool handled=false;ui::Timer respond(20,this);respond.Tick.connect([&]{auto form=dynamic_cast<SaveAsDialog*>(manager()->getForegroundWindow());if(!form)return;respond.stop();form->smokeLanguage();if(locale==4){manager()->invalidate();manager()->flushRedraw();manager()->dispatchMessages();writeSmokeFrame(display()->nativeSurface().get(),root/"save-as-language.bmp");}ui::KeyMessage escape(ui::kKeyDownMessage,ui::kKeyEsc,ui::kKeyNoneModifier,0,0);form->onProcessMessage(&escape);handled=true;});respond.start();menuItems_.at("saveAs")->Click();respond.stop();check(handled&&currentDocument().identity()==identity&&currentDocument().historyPosition()==history&&currentDocument().dirty(),"Save As language cancel changed artwork");verifyRecordingChoiceLanguage(font_,skin_,toolIcons_,preferencesLanguage(*this),display(),bounds(),root/"recording-choice-language.bmp");}
   runtimePreferences_.set("general.language.Select",std::to_string(priorLocale));configurePreferencesLanguage(*this,assets_,priorLocale);
  }
  // Full actual Save As form, shared numeric controls/location menu and existing worker.
  std::function<void()> formCheck=[&]{
   const auto priorRecent=recentSavePathsPathOverride_;recentSavePathsPathOverride_=root/"save-recents.txt";const auto originalScales=runtimePreferences_.exportScales;runtimePreferences_.exportScales={50,100,200};int browseChoices=0;chooseSaveFile_=[&](OPENFILENAMEW* request){if(++browseChoices==1)return false;const auto path=(root/"selected.any").wstring();wcsncpy_s(request->lpstrFile,request->nMaxFile,path.c_str(),_TRUNCATE);return true;};
   auto decision=asepriteSaveDecisionForSmoke_;asepriteSaveDecisionForSmoke_=[](bool,const auto&){return 2;};
   auto fields=[&](SaveAsDialog& form){std::tuple<PixelEntry*,PixelDropdown*,ScriptNumberEntry*,PixelCheckbox*,PixelButton*> found{};for(auto child:form.children()){if(auto entry=dynamic_cast<ScriptNumberEntry*>(child))std::get<2>(found)=entry;else if(auto entry=dynamic_cast<PixelEntry*>(child))std::get<0>(found)=entry;if(auto drop=dynamic_cast<PixelDropdown*>(child))std::get<1>(found)=drop;if(auto box=dynamic_cast<PixelCheckbox*>(child))std::get<3>(found)=box;if(auto button=dynamic_cast<PixelButton*>(child);button&&button->caption==U"保存")std::get<4>(found)=button;}check(std::get<0>(found)&&std::get<1>(found)&&std::get<2>(found)&&std::get<3>(found)&&std::get<4>(found),"Save As native form controls missing");return found;};
   auto projectDirectory=[&](SaveAsDialog& form){PixelMenu menu(skin_);form.buildLocationMenu(menu);check(menu.children().size()>=5,"Save As location menu incomplete");static_cast<PixelMenuItem*>(menu.children()[2])->Click();};
   seed("form-cancel.moonsprite");SelectionClipboard paste;paste.width=paste.height=1;paste.pixels={0xffaabbcc};check(currentDocument().beginFloatingPaste(paste,1,0),"Save As cancel floating fixture");const auto cancelRevision=currentDocument().revision(),cancelHistory=currentDocument().historyPosition();bool canceled=false;std::exception_ptr failure;
   ui::Timer cancelForm(20,this);cancelForm.Tick.connect([&]{auto form=dynamic_cast<SaveAsDialog*>(manager()->getForegroundWindow());if(!form)return;cancelForm.stop();try{auto [name,format,scale,portable,save]=fields(*form);check(currentDocument().floating()&&format->selectedIndex()==0&&portable->isVisible()&&!portable->checked()&&!scale->isVisible(),"Opening Save As changed floating/defaults");const auto originalName=name->text();{PixelMenu menu(skin_);form->buildLocationMenu(menu);static_cast<PixelMenuItem*>(menu.children()[0])->Click();}check(name->text()==originalName&&format->selectedIndex()==0,"Cancel Save As browse changed form");{PixelMenu menu(skin_);form->buildLocationMenu(menu);static_cast<PixelMenuItem*>(menu.children()[0])->Click();}check(name->text()=="selected.any.moonsprite"&&format->selectedIndex()==0,"Save As browse changed chosen format");name->setText(" ");name->onChange();{PixelMenu menu(skin_);form->buildLocationMenu(menu);static_cast<PixelMenuItem*>(menu.children()[0])->Click();}check(save->isEnabled()&&name->text()=="selected.any.moonsprite","Save As browse did not reenable blank filename");check(form->geometryCursor(form->bounds().origin())!=std::string("default"),"Save As form lacks the shared resize cursor");name->setText(" \t");name->onChange();check(!save->isEnabled(),"Blank Save As filename enabled submit");ui::KeyMessage escape(ui::kKeyDownMessage,ui::kKeyEsc,ui::kKeyNoneModifier,0,0);form->onProcessMessage(&escape);canceled=true;}catch(...){failure=std::current_exception();form->closeWindow(nullptr);}});cancelForm.start();menuItems_.at("saveAs")->Click();cancelForm.stop();if(failure)std::rethrow_exception(failure);check(canceled&&currentDocument().floating()&&currentDocument().revision()==cancelRevision&&currentDocument().historyPosition()==cancelHistory,"Cancel Save As committed floating state");currentDocument().cancelFloatingPaste();
   const SaveImageFormat modes[]={SaveImageFormat::Native,SaveImageFormat::Png,SaveImageFormat::Png,SaveImageFormat::Jpeg,SaveImageFormat::Webp,SaveImageFormat::Svg,SaveImageFormat::Ico,SaveImageFormat::Gif,SaveImageFormat::Bmp,SaveImageFormat::Psd,SaveImageFormat::Ase,SaveImageFormat::Aseprite};
   for(int mode=0;mode<12;++mode){
    seed(("form-owner-"+std::to_string(mode)+".moonsprite").c_str());if(mode==0){timelapse::Settings recording;timelapse::Frame frame;frame.id="save-as-checkbox-frame";frame.width=frame.height=1;frame.local=timelapse::appendLibraryFrame(root/"form-checkbox-library","checkbox-store",encodeRgbaImagePng(1,1,{0xff123456}).png);recording.snapshots={frame};currentDocument().setImportedTimelapse(recording);timelapse::ensureRecordingSession(currentDocument(),root/"form-checkbox-library")->flush(currentDocument());}const auto pixels=currentDocument().canvasPixels();const auto history=currentDocument().historySize();bool submitted=false;const auto target=root/(std::wstring(L"form-output-")+std::to_wstring(mode)+saveImageExtension(modes[mode]));const int outputScale=mode==5?50:mode>=1&&mode<=8?200:100;const auto expected=mode?encodeSaveImage(currentDocument(),modes[mode],outputScale,mode==2):std::vector<std::uint8_t>{};
    ui::Timer submit(20,this);submit.Tick.connect([&]{auto form=dynamic_cast<SaveAsDialog*>(manager()->getForegroundWindow());if(!form)return;submit.stop();try{auto [name,format,scale,portable,save]=fields(*form);format->setSelectedIndex(mode,true);check(portable->isVisible()==(mode==0)&&scale->isVisible()==(mode>=1&&mode<=8),"Save As format-specific fields");if(mode==0){portable->Click();format->setSelectedIndex(2,true);check(!portable->isVisible(),"Save As portable checkbox visible on image format");format->setSelectedIndex(0,true);check(portable->checked(),"Save As format switch lost portable choice");}
      if(mode==1){scale->requestFocus();scale->setText("100+50");scale->onChange();check(scale->value()==100,"Save As scale draft changed before commit");ui::KeyMessage enter(ui::kKeyDownMessage,ui::kKeyEnter,ui::kKeyNoneModifier,0,0);scale->onProcessMessage(&enter);check(scale->value()==150&&save->isEnabled(),"Save As expression submitted form");scale->adjustNumber(1);check(scale->value()==151,"Save As stepper");scale->setText("1/0");scale->onProcessMessage(&enter);check(scale->value()==151,"Save As invalid draft lost accepted value");}
      if(mode>=1&&mode<=8){if(mode==5){bool preset=false;for(auto child:form->children())if(auto button=dynamic_cast<PixelButton*>(child);button&&button->caption==U"0.5x"){button->Click();preset=true;}check(preset&&scale->value()==.5,"Save As SVG percentage preset lost raw state");}else{scale->sync(200);if(scale->changed)scale->changed(scale->value());}check(scale->suffix==(mode==5?U"x":U"%")&&scale->numericMaximum==(mode==5?64:6400),"Save As SVG units/limits");}
      name->setText(target.filename().u8string());name->onChange();projectDirectory(*form);
      manager()->invalidate();manager()->flushRedraw();manager()->dispatchMessages();if(mode==0||mode==2||mode==5)writeSmokeFrame(display()->nativeSurface().get(),root/("save-as-form-"+std::to_string(mode)+".bmp"));submitted=true;save->Click();if(form->isVisible())throw std::runtime_error("Save As stayed open after actual successful save");
    }catch(...){failure=std::current_exception();form->closeWindow(nullptr);}});submit.start();menuItems_.at("saveAs")->Click();submit.stop();if(failure)std::rethrow_exception(failure);
    check(submitted&&std::filesystem::exists(target)&&currentPath()==target&&!currentDocument().dirty()&&currentDocument().canvasPixels()==pixels&&currentDocument().historySize()==history,"Actual Save As form path/worker/source");if(mode)check(*read(target)==expected,"Save As chosen format/scaling bytes differ from existing encoder");else{auto output=open(target);check(output->canvasPixels()==pixels&&output->timelapseSettings().snapshots.size()==1&&!output->timelapseSettings().snapshots[0].local&&output->timelapseSettings().snapshots[0].data==encodeRgbaImagePng(1,1,{0xff123456}).png&&currentDocument().timelapseSettings().snapshots[0].local&&currentDocument().timelapseSettings().snapshots[0].data.empty()&&!currentDocument().sourceArchive(),"Save As checkbox portable output/reopen/live baseline");}
    check(!recent_export_paths::load(recentSavePathsPath()).empty()&&recent_export_paths::load(recentSavePathsPath()).front().filePath==target.u8string(),"Successful save path not available to Save As recent menu");
   }
   // A failed write restores the same form; user selects a valid directory and retries.
   seed("form-retry-owner.moonsprite");const auto obstacle=root/"save-as-obstacle";{std::ofstream file(obstacle);file<<"owned file obstacle";}recent_export_paths::record(recentSavePathsPath(),(obstacle/"blocked.png").u8string());int stage=0;bool retried=false;
   ui::Timer retry(20,this);retry.Tick.connect([&]{auto form=dynamic_cast<SaveAsDialog*>(manager()->getForegroundWindow());if(!form)return;retry.stop();try{auto [name,format,scale,portable,save]=fields(*form);if(stage++==0){format->setSelectedIndex(2,true);name->setText("failed.png");PixelMenu locations(skin_);form->buildLocationMenu(locations);static_cast<PixelMenuItem*>(locations.children()[5])->Click();save->Click();check(form->isVisible()&&name->text()=="failed.png"&&format->selectedIndex()==2&&currentDocument().dirty(),"Failed Save As lost form/source state");manager()->invalidate();manager()->flushRedraw();manager()->dispatchMessages();writeSmokeFrame(display()->nativeSurface().get(),root/"save-as-error.bmp");retry.start();return;}projectDirectory(*form);name->setText("retry.png");save->Click();retried=!form->isVisible();}catch(...){failure=std::current_exception();form->closeWindow(nullptr);}});retry.start();menuItems_.at("saveAs")->Click();retry.stop();if(failure)std::rethrow_exception(failure);check(retried&&currentPath()==root/"retry.png"&&!currentDocument().dirty()&&*read(obstacle)==project::Bytes({'o','w','n','e','d',' ','f','i','l','e',' ','o','b','s','t','a','c','l','e'}),"Save As failure retry or obstacle protection");
   runtimePreferences_.exportScales=originalScales;chooseSaveFile_=originalChooser;recentSavePathsPathOverride_=priorRecent;asepriteSaveDecisionForSmoke_=std::move(decision);
  };formCheck();
  // Actual Save As chooser and existing portability decision, plus real worker/output.
  std::function<void()> portableCheck=[&]{
   for(int decision:{-1,0,1,2}){
    seed(("portable-owner-"+std::to_string(decision)+".moonsprite").c_str());
    const auto png=encodeRgbaImagePng(2,1,{0xff123456,0x80abcdef}).png;
    const auto library=root/"portable-ui-library";timelapse::Settings settings;timelapse::Frame frame;frame.id="portable-ui-frame";frame.width=2;frame.height=1;frame.local=timelapse::appendLibraryFrame(library,"portable-ui-store",png);settings.snapshots={frame};currentDocument().setImportedTimelapse(settings);
    auto session=timelapse::ensureRecordingSession(currentDocument(),library);session->flush(currentDocument());
    project::saveDocumentAtomic(currentDocument(),currentPath(),{false,10,30,{}});dot(1,0xff998877);
    const auto originalPath=currentPath();const auto baseline=currentDocument().sourceArchive();const auto projectId=currentDocument().projectId();const auto pixels=currentDocument().canvasPixels();const auto history=currentDocument().historySize(),revision=currentDocument().revision();
    const auto target=root/("portable-ui-"+std::to_string(decision)+".moonsprite");chooseSaveFile_=[&](OPENFILENAMEW* request){request->nFilterIndex=1;const auto value=target.wstring();wcsncpy_s(request->lpstrFile,request->nMaxFile,value.c_str(),_TRUNCATE);return true;};
    bool answered=false;std::exception_ptr failed;ui::Timer answer(20,this);answer.Tick.connect([&]{auto popup=dynamic_cast<PixelDialog*>(manager()->getForegroundWindow());if(!popup)return;PixelButton* button=nullptr;for(auto child:popup->children())if(auto item=dynamic_cast<PixelButton*>(child);item&&item->caption==(decision==2?U"携带缩时录像":decision==1?U"仅引用本机录像":U"取消"))button=item;if(!button)return;answer.stop();try{
      manager()->invalidate();manager()->flushRedraw();manager()->dispatchMessages();writeSmokeFrame(display()->nativeSurface().get(),root/"portable-choice.bmp");answered=true;if(decision<0){ui::KeyMessage escape(ui::kKeyDownMessage,ui::kKeyEsc,ui::kKeyNoneModifier,0,0);popup->onProcessMessage(&escape);}else button->Click();
    }catch(...){failed=std::current_exception();popup->closeWindow(nullptr);}});
    answer.start();const bool started=saveProject(true);answer.stop();if(failed)std::rethrow_exception(failed);check(answered,"Portable save decision did not open");
    if(decision<1){check(!started&&!std::filesystem::exists(target)&&currentPath()==originalPath&&currentDocument().sourceArchive()==baseline&&currentDocument().dirty(),"Canceled portability decision saved or changed identity");continue;}
    finish();auto output=open(target);const auto& saved=output->timelapseSettings().snapshots[0];
    check(pending_==Pending::None&&currentPath()==target&&!currentDocument().dirty()&&currentDocument().canvasPixels()==pixels&&currentDocument().historySize()==history&&currentDocument().revision()==revision&&currentDocument().timelapseSettings().snapshots[0].local&&currentDocument().timelapseSettings().snapshots[0].data.empty(),"Portable/local Save As changed live recording/artwork/history");
    if(decision==2){check(!saved.local&&saved.data==png&&currentDocument().sourceArchive()==baseline&&currentDocument().projectId()==projectId,"Portable UI output/baseline contract");const auto portableBytes=*read(target);dot(2,0xffaabbcc);saveProject(false);check(pending_==Pending::Saving,"Normal save after portable did not start");finish();auto normal=open(target);check(normal->timelapseSettings().snapshots[0].local&&normal->timelapseSettings().snapshots[0].data.empty()&&*read(originalPath)==*baseline&&portableBytes!=*read(target),"Ordinary save after portable must restore local references and preserve old source file");}
    else check(saved.local&&saved.data.empty(),"Local-reference Save As unexpectedly embedded recordings");
   }
   chooseSaveFile_=originalChooser;
  };portableCheck();
  seed("older.moonsprite");recovery();const auto path=currentPath();const auto firstPixels=currentDocument().pixels();saveProject(false);auto gate=hold();dot(1,0xffabcdef);const auto currentPixels=currentDocument().pixels();const auto history=currentDocument().historySize(),revision=currentDocument().revision();gate.reset();finish();
  check(nativeSaveFeedbackComplete(*this),"Accepted file must expose completion feedback immediately");check(!dialogClose_->isVisible(),"Completed save must remove the running-only close control");
  {bool captured=false;const auto previous=app_luminance::compositionObserver;struct RestoreCapture{std::function<void(os::Surface*)> previous;~RestoreCapture(){app_luminance::compositionObserver=std::move(previous);}}restoreCapture{previous};app_luminance::compositionObserver=[&](os::Surface* image){captured=true;if(previous)previous(image);writeSmokeFrame(image,root/"save-complete.bmp");};manager()->invalidate();manager()->flushRedraw();manager()->dispatchMessages();display()->dirtyRect(display()->bounds());display()->flipDisplay();check(captured,"Save completion actual display frame missing");}

  check(pending_==Pending::None&&currentDocument().dirty()&&currentPath()==path&&currentDocument().sourceArchive()&&*currentDocument().sourceArchive()==*read(path),"Older native write was reported failed or lost disk baseline");
  check(currentDocument().pixels()==currentPixels&&currentDocument().historySize()==history&&currentDocument().revision()==revision&&open(path)->pixels()==firstPixels,"Older native acknowledgement replaced live edits/history");
  check(std::filesystem::exists(recoveryDirectory_/"native-save-owned.moonsprite")&&!currentRecovery().worker.valid()&&currentRecovery().originId=="native-save-owned","Older save removed recovery protection");
  auto old=open(path);check(old->symmetryCenter().x==1.25&&old->symmetryCenter().y==-2.75,"Worker snapshot quantized imported symmetry coordinates");
  saveProject(false);saveProject(false);saveProject(false);finish();drainRecovery();
  check(pending_==Pending::None&&!currentDocument().dirty()&&queuedSaves_.empty()&&open(path)->pixels()==currentPixels&&currentRecovery().originId.empty()&&!std::filesystem::exists(recoveryDirectory_/"native-save-owned.moonsprite"),"Exact queued save failed to coalesce or clear its recovery");

  // Explicit options are an independent save even when the first write is an
  // exact generation. The second real PNG encoder must see its own scale.
  seed("explicit-options.png");saveProject(false);gate=hold();
  saveProject(false,currentDocument().identity(),std::string(R"({"scalePercent":200})"));
  gate.reset();finish();const auto scaled=openRasterImage(currentPath());
  check(pending_==Pending::None&&!currentDocument().dirty()&&queuedSaves_.empty()&&scaled.width()==8&&scaled.height()==4,"Explicit option save was coalesced with ordinary exact save");

  struct Mutation {const char* name;std::function<void()> apply;std::function<bool(const Document&)> persisted;};
  const std::vector<Mutation> metadata={
   {"symmetry",[&]{currentDocument().setSymmetryCenter({3,.5});},[](const Document& d){return d.symmetryCenter().x==3&&d.symmetryCenter().y==.5;}},
   {"pixel-grid",[&]{currentDocument().setPixelGrid(true);},[](const Document& d){return d.showPixelGrid();}},
   {"custom-grid",[&]{currentDocument().setCustomGrid(true,{1,-2,3,4});},[](const Document& d){return d.showCustomGrid()&&d.customGrid()==GridSettings{1,-2,3,4};}},
   {"animation-loop",[&]{currentDocument().setAnimationLoop(false);},[](const Document& d){return !d.animationLoop();}},
   {"palette-name",[&]{currentDocument().renamePaletteColor(currentDocument().palette().entries.front().id,U"Saved metadata");},[](const Document& d){return d.palette().entries.front().name==U"Saved metadata";}},
   {"recording-settings",[&]{auto& s=currentDocument().mutableTimelapseSettings();s.fps=23;s.speed=3;s.mode=timelapse::Mode::Full;currentDocument().markTimelapseModified();},[](const Document& d){const auto& s=d.timelapseSettings();return s.fps==23&&s.speed==3&&s.mode==timelapse::Mode::Full;}},
   {"pixel-format",[&]{currentDocument().setPixelFormat(color_mode::PixelFormat::Rgb565);},[](const Document& d){return d.pixelFormat()==color_mode::PixelFormat::Rgb565;}},
   {"layer-opacity",[&]{currentDocument().setLayerOpacity(.375);},[](const Document& d){return d.layer().opacity==.375;}},
   {"layer-visible",[&]{currentDocument().setLayerVisible(false);},[](const Document& d){return !d.layer().visible;}},
   {"frame-duration",[&]{currentDocument().setFrameDuration(217);},[](const Document& d){return d.frame().duration==217;}},
   {"reference-resource",[&]{currentDocument().addReferenceImage({"save-reference",1,1,std::make_shared<const std::vector<Pixel>>(1,0x00123456)});},[](const Document& d){return d.referenceImages().size()==1&&d.referenceImages()[0].pixels->at(0)==0x00123456;}},
   {"slice-metadata",[&]{currentDocument().createSlices({{1,0,2,1}});},[](const Document& d){return d.slices().size()==1&&d.slices()[0].rect==SliceRect{1,0,2,1};}}
  };
  for(const auto& mutation:metadata)for(const bool queued:{false,true}){
   seed((std::string(mutation.name)+(queued?"-queued":"-stale")+".moonsprite").c_str());recovery();saveProject(false);gate=hold();const auto before=currentDocument().revision();mutation.apply();check(currentDocument().revision()!=before&&currentDocument().dirty(),mutation.name);const auto info=currentDocument().projectInformation();const auto currentHistory=currentDocument().historySize();
   if(queued)saveProject(false);gate.reset();finish();
   if(!queued){
    auto old=open(currentPath());check(pending_==Pending::None&&currentDocument().dirty()&&!mutation.persisted(*old)&&mutation.persisted(currentDocument()),"Older metadata save accepted newer state or rewrote document");
    check(currentDocument().historySize()==currentHistory&&currentDocument().projectInformation().operationCount==info.operationCount&&currentRecovery().originId=="native-save-owned"&&std::filesystem::exists(recoveryDirectory_/"native-save-owned.moonsprite"),"Older metadata save lost history/statistics/recovery");
    saveProject(false);finish();
   }
   auto result=open(currentPath());check(pending_==Pending::None&&!currentDocument().dirty()&&queuedSaves_.empty()&&mutation.persisted(*result),mutation.name);
   check(currentDocument().historySize()==currentHistory&&result->projectInformation().operationCount==info.operationCount&&result->projectInformation().strokeCount==info.strokeCount&&result->projectInformation().drawingTimeMs==info.drawingTimeMs,"Latest native metadata save changed history/statistics");
   drainRecovery();check(currentRecovery().originId.empty()&&!std::filesystem::exists(recoveryDirectory_/"native-save-owned.moonsprite"),"Latest metadata save retained old recovery");
  }

  seed("preview.moonsprite");saveProject(false);gate=hold();const auto previewRevision=currentDocument().revision();currentDocument().setSymmetryCenter({2,1},false);check(currentDocument().revision()==previewRevision,"Symmetry preview unexpectedly committed metadata");gate.reset();finish();
  check(pending_==Pending::None&&currentDocument().dirty()&&open(currentPath())->symmetryCenter().x==1.25,"Unrevisioned symmetry preview falsely accepted savepoint");saveProject(false);finish();check(!currentDocument().dirty()&&open(currentPath())->symmetryCenter().x==2,"Symmetry preview retry was not persisted");

  seed("panel-state.moonsprite");currentDocument().addLayer();check(currentDocument().createLayerGroup(),"Panel fixture group missing");const auto group=currentDocument().timeline().state().groups.front().id;auto panel=currentDocument().layerPanelState();panel.selectedLayerIds.clear();for(const auto& layer:currentDocument().timeline().state().layers)panel.selectedLayerIds.push_back(layer.id);panel.selectedGroupIds={group};panel.selectedGroupId=group;panel.layerSelectionAnchorId=group;panel.collapsedGroupIds={group};currentDocument().applyLayerPanelState(panel);panel=currentDocument().layerPanelState();
  saveProject(false);gate=hold();const auto navigationRevision=currentDocument().revision(),navigationHistory=currentDocument().historySize();currentDocument().toggleGroupCollapsed(group);const auto newerPanel=currentDocument().layerPanelState();check(currentDocument().revision()==navigationRevision&&currentDocument().historySize()==navigationHistory,"Panel navigation created an edit");saveProject(false);gate.reset();finish();check(!currentDocument().dirty()&&open(currentPath())->layerPanelState()==newerPanel,"Queued native save lost unrevisioned panel metadata");
  struct PanelRoot {std::wstring previous;bool existed=false;PanelRoot(const std::filesystem::path& path){if(const auto p=_wgetenv(L"MOONSPRITE_PANEL_STATE_TEST_ROOT")){previous=p;existed=true;}_wputenv_s(L"MOONSPRITE_PANEL_STATE_TEST_ROOT",path.c_str());}~PanelRoot(){_wputenv_s(L"MOONSPRITE_PANEL_STATE_TEST_ROOT",existed?previous.c_str():L"");}};
  {PanelRoot isolated(root/"panel-preferences");removeProperty("moonsprite.panel-memory");saveLayerPanelState(true);const auto value=root/"panel-preferences"/"layer-panel-state-v1.json";check(std::filesystem::exists(value),"Local panel writer did not persist");const auto stamp=std::filesystem::last_write_time(value);saveLayerPanelState(true);check(std::filesystem::last_write_time(value)==stamp,"Unchanged panel state rewrote local preferences");
   currentDocument().applyLayerPanelState(panel);removeProperty("moonsprite.panel-memory");loadLayerPanelState();check(currentDocument().layerPanelState()==newerPanel,"Disk local state did not override archive panel state");
   // Keep the rapid sequence free of diagnostic disk I/O; the earlier per-step
   // trace changed scheduling and could conceal the observed intermittent race.
   currentDocument().applyLayerPanelState(panel);refresh();currentDocument().applyLayerPanelState(newerPanel);refresh();currentDocument().applyLayerPanelState(panel);refresh();saveLayerPanelState(true);const auto writeStatus=status_;removeProperty("moonsprite.panel-memory");currentDocument().applyLayerPanelState(newerPanel);loadLayerPanelState();
   {std::ofstream trace(root/"panel-local-trace.txt");trace<<"expected="<<winrt::to_string(paneljson::encode(panel).Stringify())<<" actual="<<winrt::to_string(paneljson::encode(currentDocument().layerPanelState()).Stringify())<<" writeStatus="<<winrt::to_string(std::wstring(writeStatus.begin(),writeStatus.end()))<<" loadStatus="<<winrt::to_string(std::wstring(status_.begin(),status_.end()))<<'\n';std::ifstream disk(value,std::ios::binary);trace<<std::string(std::istreambuf_iterator<char>(disk),{});}
   check(currentDocument().layerPanelState()==panel,"A/B/A latest queue lost final panel state");
   const auto priorPath=currentPath();currentPath()=root/"panel-save-as.moonsprite";currentDocument().applyLayerPanelState(newerPanel);saveLayerPanelState(true);currentPath()=priorPath;loadLayerPanelState();check(currentDocument().layerPanelState()==panel,"Save As local panel state overwrote old path");removeProperty("moonsprite.panel-memory");
   {std::ofstream broken(value,std::ios::binary|std::ios::trunc);broken<<"{";}loadLayerPanelState();check(status_.find(U"本地面板状态读取失败")!=std::u32string::npos,"Corrupt local panel file failed silently");status_=U"panel-error-observed";currentDocument().applyLayerPanelState(newerPanel);saveLayerPanelState(true);check(status_==U"panel-error-observed","Corrupt local panel file was repeatedly retried");{std::ifstream kept(value,std::ios::binary);check(std::string(std::istreambuf_iterator<char>(kept),{})=="{","Corrupt local panel file was overwritten");}removeProperty("moonsprite.panel-memory");}

  seed("save-as-source.moonsprite");const auto source=currentPath(),copy=root/"save-as-copy.moonsprite";saveProject(false);gate=hold();dot(2,0xff998877);saveProject(true);int choices=0;
  chooseSaveFile_=[&](OPENFILENAMEW* chooser){++choices;wcsncpy_s(chooser->lpstrFile,chooser->nMaxFile,copy.c_str(),_TRUNCATE);chooser->nFilterIndex=1;return true;};gate.reset();finish();
  check(pending_==Pending::None&&choices==1&&currentPath()==copy&&!currentDocument().dirty()&&open(source)->pixels()[2]==0&&open(copy)->pixels()==currentDocument().pixels(),"Queued native Save As was coalesced or captured the older generation");

  seed("failed.moonsprite");const auto failedPath=currentPath();std::filesystem::create_directory(failedPath);recovery();const auto archive=currentDocument().sourceArchive();const auto projectId=currentDocument().projectId();saveProject(false);saveProject(false);finish();
  check(pending_==Pending::OpenError&&currentDocument().dirty()&&currentDocument().sourceArchive()==archive&&currentDocument().projectId()==projectId&&!queuedSaves_.empty()&&std::filesystem::is_directory(failedPath)&&std::filesystem::exists(recoveryDirectory_/"native-save-owned.moonsprite"),"Failed native commit changed baseline/recovery or discarded retry");
  resolve(false);currentPath()=root/"retry.moonsprite";finish();drainRecovery();check(pending_==Pending::None&&!currentDocument().dirty()&&open(currentPath())->pixels()==currentDocument().pixels(),"Native queued retry remained blocked by failed write");

  // Dismiss through the actual title-close callback, then edit and switch tabs.
  seed("dismiss-A.moonsprite");recovery();const auto pathA=currentPath();const auto identityA=currentDocument().identity();const auto firstA=currentDocument().pixels();saveProject(false);gate=hold();
  check(dialogClose_->isVisible()&&dialogClose_->isEnabled(),"Save progress has no enabled close button");
  manager()->invalidate();manager()->flushRedraw();manager()->dispatchMessages();writeSmokeFrame(display()->nativeSurface().get(),root/"save-progress.bmp");
  dialogClose_->Click();
  check(pending_==Pending::None&&backgroundSaveBusy(identityA)&&!saveJob_.worker.valid()&&menuBar_->isEnabled()&&!dialogClose_->isVisible(),"Dismissing progress failed to restore editing");check(!nativeSaveFeedbackComplete(*this),"Dismissed save feedback must remain hidden");
  dot(1,0xff010203);const auto editedA=currentDocument().pixels();const auto historyA=currentDocument().historySize();
  addProject(Document::withBuiltinPalette(4,2,U"Background B"));currentPath()=root/"dismiss-B.moonsprite";dot(2,0xffa0b0c0);const auto identityB=currentDocument().identity(),revisionB=currentDocument().revision();const auto pathB=currentPath();const auto pixelsB=currentDocument().pixels();
  saveProject(false);auto gateB=hold();closePaletteModal();check(backgroundSaves_.size()==2,"Different documents did not save concurrently");
  gateB.reset();const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(20);while(backgroundSaveBusy(identityB)){check(std::chrono::steady_clock::now()<until,"Second background save timeout");saveTick();std::this_thread::sleep_for(std::chrono::milliseconds(1));}
  check(backgroundSaveBusy(identityA)&&!currentDocument().dirty()&&currentDocument().identity()==identityB&&currentPath()==pathB&&open(pathB)->pixels()==pixelsB,"Reverse completion changed the wrong document");
  gate.reset();finish();check(currentDocument().identity()==identityB&&currentDocument().revision()==revisionB&&currentDocument().pixels()==pixelsB&&currentPath()==pathB&&!currentDocument().dirty(),"Inactive save acknowledgement changed active document");
  check(projectDocument(0).dirty()&&projectDocument(0).pixels()==editedA&&projectDocument(0).historySize()==historyA&&open(pathA)->pixels()==firstA&&std::filesystem::exists(recoveryDirectory_/"native-save-owned.moonsprite"),"Older inactive save lost edits/history/recovery");
  // Queue both forms on A; its Save As chooser must run only after A finishes,
  // without activating it or capturing B's pixels/path.
  activateProject(0);saveProject(false);gate=hold();closePaletteModal();dot(3,0xff445566);const auto latestA=currentDocument().pixels();saveProject(false);saveProject(true);activateProject(1);
  const auto copyA=root/"dismiss-A-copy.moonsprite";choices=0;chooseSaveFile_=[&](OPENFILENAMEW* chooser){++choices;check(!backgroundSaveBusy(identityA),"Queued Save As chooser ran before prior save finished");wcsncpy_s(chooser->lpstrFile,chooser->nMaxFile,copyA.c_str(),_TRUNCATE);chooser->nFilterIndex=1;return true;};
  gate.reset();finish();check(choices==1&&currentDocument().identity()==identityB&&currentPath()==pathB&&currentDocument().pixels()==pixelsB&&projects_[0]->path==copyA&&!projectDocument(0).dirty()&&open(copyA)->pixels()==latestA&&open(pathA)->pixels()==latestA,"Inactive queued ordinary/Save As lost owner identity");
  activateProject(0);drainRecovery();activateProject(1);
  // A close waits for its own worker, then removes the clean inactive tab while
  // retaining B's active identity and path.
  activateProject(0);dot(0,0xff556677);
  check(currentDocument().addReferenceImage({"closing-reference",1,1,std::make_shared<const std::vector<Pixel>>(1,0xff123456)}),"Deferred close reference fixture");
  const auto closeReference=referenceSession().openWindow(currentDocument().referenceImages(),"closing-reference");openReferenceWindow(closeReference);
  check(std::any_of(referenceWindows_.begin(),referenceWindows_.end(),[&](const auto& view){return view.identity==identityA;}),"Deferred close reference window not opened");
  saveProject(false);gate=hold();closePaletteModal();ask(Pending::CloseDocument);check(projects_.size()==2&&!deferredSaveCloses_.empty(),"Tab close bypassed background save");activateProject(1);gate.reset();finish();
  check(projects_.size()==1&&currentDocument().identity()==identityB&&currentPath()==pathB&&!referenceSessions_.count(identityA)&&std::none_of(referenceWindows_.begin(),referenceWindows_.end(),[&](const auto& view){return view.identity==identityA;}),"Deferred inactive tab close retained document views or changed active owner");

  // One tab's close must not wait for another document's gated write.
  seed("independent-close-A.moonsprite");const auto independentA=currentDocument().identity();saveProject(false);gate=hold();closePaletteModal();addProject(Document::withBuiltinPalette(4,2,U"Independent close B"));currentPath()=root/"independent-close-B.moonsprite";dot(1,0xff888888);saveProject(false);gateB=hold();closePaletteModal();ask(Pending::CloseDocument);gateB.reset();
  const auto closeUntil=std::chrono::steady_clock::now()+std::chrono::seconds(20);while(projects_.size()==2){check(std::chrono::steady_clock::now()<closeUntil,"Tab close waited on unrelated background save");saveTick();std::this_thread::sleep_for(std::chrono::milliseconds(1));}check(backgroundSaveBusy(independentA)&&currentDocument().identity()==independentA,"Independent tab close lost the surviving save owner");gate.reset();finish();

  // A later edit requires the normal dirty confirmation, not silent discard.
  seed("dirty-deferred-close.moonsprite");saveProject(false);gate=hold();closePaletteModal();dot(2,0xffababab);const auto unsavedPixels=currentDocument().pixels();ask(Pending::CloseDocument);gate.reset();finish();check(pending_==Pending::CloseDocument&&documentOpen_&&currentDocument().dirty()&&currentDocument().pixels()==unsavedPixels,"Deferred close discarded edits after the saved snapshot");resolve(false);

  // Save As reserves its target before the session path is acknowledged.
  seed("reserved-source.moonsprite");const auto reservedOwner=currentDocument().identity();const auto reserved=root/("reserved-target-"+std::to_string(GetTickCount64())+".moonsprite");savePath(reserved,true);gate=hold();closePaletteModal();addProject(Document::withBuiltinPalette(4,2,U"Reserved target contender"));currentPath()=reserved;dot(1,0xff767676);const auto contender=currentDocument().identity();saveProject(false);check(pending_==Pending::OpenError&&backgroundSaves_.size()==1&&currentDocument().dirty(),"Concurrent Save As target was not reserved");resolve(false);openPath(reserved);check(pending_==Pending::OpenError&&currentDocument().identity()==contender&&projects_.size()==2,"Uncommitted new target activated its writer or created a session");resolve(false);gate.reset();finish();openPath(reserved);check(pending_==Pending::None&&projects_.size()==3&&currentDocument().identity()!=reservedOwner&&currentDocument().identity()!=contender,"Committed target did not open independently");

  // Failure remains attached to A, keeps recovery and permits its queued retry.
  seed("background-failed.moonsprite");recovery();const auto backgroundFailure=currentPath();std::filesystem::create_directory(backgroundFailure);const auto failedIdentity=currentDocument().identity();saveProject(false);gate=hold();closePaletteModal();saveProject(false);ask(Pending::CloseDocument);
  addProject(Document::withBuiltinPalette(4,2,U"Failure survivor"));currentPath()=root/"failure-survivor.moonsprite";dot(1,0xff999999);const auto survivor=currentDocument().identity();const auto survivorPixels=currentDocument().pixels();gate.reset();finish();
  check(pending_==Pending::OpenError&&currentDocument().identity()==survivor&&currentDocument().pixels()==survivorPixels&&projectDocument(0).dirty()&&projects_[0]->recovery.originId=="native-save-owned"&&deferredSaveCloses_.empty()&&!queuedSaves_.empty()&&openError_.find(unicodeText(backgroundFailure.u8string()))!=std::u32string::npos,"Background failure changed current document or lost owning recovery/retry");
  projects_[0]->path=root/"background-retry.moonsprite";resolve(false);finish();check(currentDocument().identity()==survivor&&!projectDocument(0).dirty()&&open(projects_[0]->path)->pixels()==projectDocument(0).pixels(),"Failed background save blocked inactive retry");activateProject(0);drainRecovery();activateProject(1);

  // A recovery tick can consume a failed cleanup before saveTick sees the
  // continuation. Preserve that acknowledgement and keep the saved tab open.
  seed("cleanup-close.moonsprite");recovery();const auto cleanupIdentity=currentDocument().identity();
  const auto cleanupPath=currentPath();const auto recoveryFile=recoveryDirectory_/"native-save-owned.moonsprite";
  HANDLE cleanupLock=CreateFileW(recoveryFile.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
  check(cleanupLock!=INVALID_HANDLE_VALUE,"Cannot hold recovery cleanup fixture");
  struct CleanupLock {HANDLE handle;~CleanupLock(){if(handle!=INVALID_HANDLE_VALUE)CloseHandle(handle);}} lockedCleanup{cleanupLock};
  pending_=Pending::CloseDocument;savePath(cleanupPath,true);gate=hold();gate.reset();
  while(pending_==Pending::Saving){saveTick();if(saveJob_.worker.valid())saveJob_.worker.wait_for(std::chrono::milliseconds(1));}
  check(!currentDocument().dirty()&&currentRecovery().worker.valid()&&!deferredSaveCloses_.empty(),"Exact cleanup close fixture did not await recovery");
  currentRecovery().worker.wait();activeRecoveryTick(true);
  check(currentRecovery().cleanupError&&currentRecovery().cleanupError->first==cleanupIdentity&&!currentRecovery().worker.valid(),"Recovery tick lost cleanup failure acknowledgement");
  saveTick();check(pending_==Pending::OpenError&&documentOpen_&&currentDocument().identity()==cleanupIdentity&&!currentDocument().dirty()&&deferredSaveCloses_.empty()&&currentRecovery().ownedId=="native-save-owned"&&std::filesystem::exists(recoveryFile)&&open(cleanupPath)->pixels()==currentDocument().pixels(),"Consumed cleanup failure silently resumed document close");
  CloseHandle(lockedCleanup.handle);lockedCleanup.handle=INVALID_HANDLE_VALUE;resolve(false);
  savePath(cleanupPath,true);finish();drainRecovery();
  check(!currentRecovery().cleanupError&&currentRecovery().ownedId.empty()&&!std::filesystem::exists(recoveryFile),"Recovery cleanup retry failed after releasing fixture lock");

  // Closing during partial capture records a request; edits stay blocked until
  // the snapshot detaches, and the real worker still writes the complete image.
  seed("capture-dismiss.moonsprite");replaceDocumentForSmoke(Document::withBuiltinPalette(1024,1024,U"Capture dismiss"));currentPath()=root/"capture-dismiss.moonsprite";dot(0,0xff112233);saveProject(false);
  {ui::MouseMessage right(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonRight,ui::kKeyNoneModifier,dialogClose_->bounds().center());onProcessMessage(&right);check(!saveDismissRequested_,"Right click dismissed save progress");ui::MouseMessage left(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,dialogClose_->bounds().center());onProcessMessage(&left);}
  check(saveDismissRequested_,"Capture close did not record dismiss intent");while(pending_==Pending::Saving){saveTick();check(!saveJob_.snapshot||!menuBar_->isEnabled(),"Editing enabled before capture detached");}finish();check(!currentDocument().dirty()&&open(currentPath())->pixels()==currentDocument().pixels(),"Dismissed capture did not finish its save");

  seed("close.moonsprite");const auto closing=currentPath();pending_=Pending::CloseDocument;savePath(closing,true);gate=hold();dot(3,0xffaabbcc);const auto closePixels=currentDocument().pixels();gate.reset();finish();
  check(pending_==Pending::None&&!documentOpen_&&projects_.empty()&&open(closing)->pixels()==closePixels,"Close resumed before the newer native generation was saved");
  // Application close also waits for a dismissed worker before closing tabs.
  seed("background-app-close.moonsprite");saveProject(false);gate=hold();closePaletteModal();auto priorClose=closeRequested;bool exited=false;closeRequested=[&]{exited=true;};requestClose();check(!exited&&documentOpen_,"Application close bypassed background worker");gate.reset();finish();check(exited&&!documentOpen_&&projects_.empty(),"Application close did not resume after background save");closeRequested=std::move(priorClose);
  chooseSaveFile_=std::move(originalChooser);asyncSaveForSmoke_=false;
  std::ofstream(root/"result.txt")<<"Native async old/exact generations, disk baseline, twelve metadata families/statistics (older acknowledgement plus explicit or queued latest save), fractional symmetry, preview race, queue/SaveAs/failure retry/recovery cleanup, complete layer-panel metadata/local override/latest queue, dismiss/edit/switch, reverse concurrent completion, inactive queue/SaveAs/failure/retry, capture dismiss, deferred tab/application close passed. Real editor state, workers and atomic files; acknowledgement gated; visual acceptance separate.\n";
 }catch(...){chooseSaveFile_=std::move(originalChooser);asepriteSaveDecisionForSmoke_=std::move(originalDecision);asyncSaveForSmoke_=false;throw;}
}
}
