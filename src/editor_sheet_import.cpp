#include "editor.h"
#include "ui_frame_capture.h"
#include "sheet_import_preview.h"
#include "sheet_import_task.h"
#include "dialog_background.h"
#include "preview_panel.h"
#include "sheet_import_language.h"
#include "ui/message_loop.h"
namespace moon::editor {
SheetImportOptions Editor::effectiveSheetImportOptions()const{auto options=importSheetOptions_;if(!importSheetPaddingEnabled_)options.paddingX=options.paddingY=0;return options;}

void Editor::updateSheetImportFields(){if(importSheetUpdating_||importSheetTask_)return;if(status_.rfind(sheetImportText(*this,"spriteSheetImport.invalid"),0)==0){status_.clear();invalidate();}importSheetUpdating_=true;int counts[2]{};bool hasFrames=false;try{const auto* selection=sheetImportSelection(currentDocument(),importSheetOptions_);int sw=selection?selection->width:currentDocument().width(),sh=selection?selection->height:currentDocument().height();auto plan=planSpriteSheetImport(sw,sh,effectiveSheetImportOptions());counts[0]=plan.columns;counts[1]=plan.rows;hasFrames=!plan.tiles.empty();}catch(...){}discard_->setEnabled(hasFrames);for(int i=0;i<8;++i)if(!importSheetInputs_[i]->hasFocus()){int values[]{importSheetOptions_.x,importSheetOptions_.y,importSheetOptions_.width,importSheetOptions_.height,importSheetOptions_.paddingX,importSheetOptions_.paddingY,counts[0],counts[1]};importSheetInputs_[i]->setText(std::to_string(values[i]));}importSheetUpdating_=false;if(importSheetPreview_)importSheetPreview_->update(effectiveSheetImportOptions());if(pending_==Pending::SheetImport){auto r=dialogDisplayBounds();invalidateRect({r.x+6*uiScale,r.y+DialogLayout::footer(r.h/uiScale)*uiScale,160*uiScale,20*uiScale});}}

void Editor::openSheetImport(bool selected){if(pending_!=Pending::None||(currentDocument().active()&&!currentDocument().floating()))return;if(selected&&!currentDocument().selection())return;modalGeometry_.erase(Pending::SheetImport);configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));ensureProjects();auto& slot=*projects_[activeProject_];if(slot.sheetImportIdentity!=currentDocument().identity()){slot.sheetImportRemembered.reset();slot.sheetImportIdentity=currentDocument().identity();}try{importSheetOptions_=selected?initialSheetImportOptions(currentDocument().customGrid(),slot.sheetImportRemembered,currentDocument().selection()):initialSheetImportOptions(currentDocument().customGrid(),slot.sheetImportRemembered);}catch(const std::exception& error){status_=sheetImportFailure(*this,error.what());refresh();return;}importSheetPaddingEnabled_=importSheetOptions_.paddingX!=0||importSheetOptions_.paddingY!=0;pending_=Pending::SheetImport;importSheetPreview_->setProperty(preferencesLanguage(*this));importSheetPreview_->checkerboard=checkerboard_;importSheetPreview_->open([this]() -> const Document& {return currentDocument();},effectiveSheetImportOptions());menuBar_->setEnabled(false);discard_->caption=U"导入";keep_->caption=U"取消";discard_->setVisible(true);keep_->setVisible(true);dialogClose_->setVisible(true);updateSheetImportFields();refresh();}

void Editor::chooseSheetSource(){
 if(importSheetTask_)return;
 const bool replacing=pending_==Pending::SheetImport;
 if(replacing&&importSheetOptions_.selection)return;
 if(replacing)for(auto input:importSheetInputs_)if(input->hasFocus())input->commitExpression();
 const auto oldIdentity=currentDocument().identity();const auto draft=importSheetOptions_;const bool padding=importSheetPaddingEnabled_;const auto previousStatus=status_;const auto previousView=importSheetPreview_->view();
 wchar_t filename[32768]{};OPENFILENAMEW dialog{};dialog.lStructSize=sizeof(dialog);dialog.hwndOwner=GetActiveWindow();dialog.lpstrFile=filename;dialog.nMaxFile=32768;const auto title=std::filesystem::path(sheetImportText(*this,"spriteSheetImport.choose")).wstring();dialog.lpstrTitle=title.c_str();
 std::wstring filter=std::filesystem::path(sheetImportText(*this,"native.import.supported")).wstring();filter.push_back(0);filter+=L"*.moonsprite;*.moonsprite.bak;*.ase;*.aseprite;*.psd;*.png;*.jpg;*.jpeg;*.webp;*.bmp;*.gif";filter.push_back(0);filter+=std::filesystem::path(sheetImportText(*this,"native.import.allFiles")).wstring();filter.push_back(0);filter+=L"*.*";filter.push_back(0);filter.push_back(0);dialog.lpstrFilter=filter.c_str();dialog.Flags=OFN_EXPLORER|OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|OFN_FILEMUSTEXIST;
 if(!chooseSheetFile_(&dialog)){if(CommDlgExtendedError()){status_=sheetImportFailure(*this,"Cannot open file chooser");invalidate();}return;}
 if(replacing&&(sameProjectPath(filename,currentPath())||sameProjectPath(filename,currentDocument().sourceFilePath())))return;
 if(replacing){importSheetPreview_->close();pending_=Pending::None;refresh();}
 importAfterOpen_=false;openPath(filename);
 if(pending_==Pending::OpenError){if(!replacing)return;const auto error=openError_;resolve(false);if(replacing){openSheetImport(false);importSheetOptions_=draft;importSheetPaddingEnabled_=padding;updateSheetImportFields();importSheetPreview_->restoreView(previousView);status_=sheetImportFailure(*this,utf8Text(error));refresh();}return;}
 if(currentDocument().identity()!=oldIdentity){openSheetImport(false);return;}
 if(replacing){openSheetImport(false);importSheetOptions_=draft;importSheetPaddingEnabled_=padding;updateSheetImportFields();importSheetPreview_->restoreView(previousView);status_=previousStatus;refresh();}else openSheetImport(false);
}

void Editor::createSheetImportControls(){importSheetTimer_.Tick.connect([this]{tickSheetImport();});importSheetPreview_=new SheetImportPreview(skin_,font_);addChild(importSheetPreview_);auto tips=new ui::TooltipManager;addChild(tips);tips->addTooltipFor(importSheetPreview_,utf8Text(sheetImportText(*this,"spriteSheetImport.hint")));importSheetPreview_->changed=[this](const SheetImportOptions& next){if(pending_!=Pending::SheetImport||importSheetTask_)return;importSheetOptions_=next;updateSheetImportFields();};importSheetChoose_=button(U"选择来源",[this]{chooseSheetSource();});importSheetChoose_->setVisible(false);importSheetFit_=button(U"适合窗口",[this]{if(!importSheetTask_)importSheetPreview_->fit();});importSheetFit_->setVisible(false);importSheetPreview_->viewChanged=[this]{const auto p=importSheetPreview_->bounds(),b=importSheetFit_->bounds();invalidateRect({p.x,b.y,std::max(1,b.x2()-p.x),b.h});};for(int i=0;i<8;++i){auto input=new PixelEntry(font_,skin_);input->numeric=true;input->deferredNumeric=true;input->numericExpressionFilter=true;input->numericSteppers=true;
 input->numericMinimum=i<2?-262144:i<4?1:i<6?0:1;input->numericMaximum=i<6?262144:10000;input->suffix=i<6?U"px":U"";
 input->numericValue=[this,i]{const auto& o=importSheetOptions_;if(i<6){const int values[]{o.x,o.y,o.width,o.height,o.paddingX,o.paddingY};return double(values[i]);}try{const auto* selection=sheetImportSelection(currentDocument(),o);const auto plan=planSpriteSheetImport(selection?selection->width:currentDocument().width(),selection?selection->height:currentDocument().height(),effectiveSheetImportOptions());return double(i==6?plan.columns:plan.rows);}catch(...){return 0.;}};
 addChild(input);input->setVisible(false);importSheetInputs_[i]=input;auto change=[this,input,i]{if(importSheetUpdating_||pending_!=Pending::SheetImport||importSheetTask_)return;try{std::size_t used=0;double v=std::stod(input->text(),&used);if(used!=input->text().size()||!std::isfinite(v))return;int n=int(std::floor(std::clamp(v,i<2?-262144.0:i<4?1.0:i<6?0.0:1.0,i<6?262144.0:10000.0)+.5));auto& o=importSheetOptions_;if(i<6){int* fields[]{&o.x,&o.y,&o.width,&o.height,&o.paddingX,&o.paddingY};*fields[i]=i==2||i==3?std::max(1,n):n;}else{bool horizontal=i==6;const auto* selection=sheetImportSelection(currentDocument(),o);int extent=selection?(horizontal?selection->width:selection->height):(horizontal?currentDocument().width():currentDocument().height());int origin=horizontal?o.x:o.y,gap=importSheetPaddingEnabled_?(horizontal?o.paddingX:o.paddingY):0,count=std::clamp(n,1,10000);(horizontal?o.width:o.height)=sheetImportFrameSizeFromCount(extent,origin,gap,count);}updateSheetImportFields();}catch(...){} };input->Change.connect(change);input->deferredCommit=change;input->blur=[]{};input->accept=[this]{if(pending_==Pending::SheetImport&&discard_->isEnabled())resolve(true);};input->cancel=[this]{resolve(false);};}auto layout=new DialogBackground<PixelDropdown>(font_,skin_);configureDialogBackground(layout);addChild(layout);importSheetLayout_=layout;layout->setOptions({U"横向",U"纵向",U"按行",U"按列"});layout->changed=[this](int i){if(importSheetTask_||pending_!=Pending::SheetImport)return;importSheetOptions_.layout=i;updateSheetImportFields();refresh();};importSheetPadding_=button(U"间距",[this]{if(importSheetTask_)return;importSheetPaddingEnabled_=!importSheetPaddingEnabled_;updateSheetImportFields();refresh();});importSheetPadding_->iconSkin=&toolIcons_;importSheetPadding_->bareIconWithCaption=true;importSheetPadding_->setVisible(false);importSheetPartial_=button(U"包含不完整单元格",[this]{if(importSheetTask_)return;importSheetOptions_.partialTiles=!importSheetOptions_.partialTiles;updateSheetImportFields();refresh();});importSheetPartial_->iconSkin=&toolIcons_;importSheetPartial_->bareIconWithCaption=true;importSheetLayout_->setVisible(false);importSheetPartial_->setVisible(false);}


void Editor::layoutSheetImport(gfx::Rect modal){
 const bool show=pending_==Pending::SheetImport;const int side=std::min(sheetImportSide(*this,font_),std::max(120,modal.w-238)),x=modal.x+6,y=modal.y+DialogLayout::bodyTop;
 if(show){importSheetChoose_->caption=sheetImportText(*this,"spriteSheetImport.choose");importSheetFit_->caption=sheetImportText(*this,"spriteSheetImport.fit");importSheetPadding_->caption=sheetImportText(*this,"spriteSheetImport.padding");importSheetPartial_->caption=sheetImportText(*this,"spriteSheetImport.partialTiles");discard_->caption=sheetImportText(*this,"spriteSheetImport.import");keep_->caption=sheetImportText(*this,"common.cancel");static_cast<PixelDropdown*>(importSheetLayout_)->setOptions({sheetImportText(*this,"spriteSheet.layout.horizontal"),sheetImportText(*this,"spriteSheet.layout.vertical"),sheetImportText(*this,"spriteSheet.layout.rows"),sheetImportText(*this,"spriteSheet.layout.columns")});}
 importSheetChoose_->setVisible(show&&!importSheetOptions_.selection);importSheetChoose_->setBounds(toDisplay({x,y,side,20}));
 const int settingsY=y+(!importSheetOptions_.selection?38:16);
 const char32_t* layouts[]{U"横向",U"纵向",U"按行",U"按列"};importSheetLayout_->setVisible(show);static_cast<PixelDropdown*>(importSheetLayout_)->setSelectedIndex(importSheetOptions_.layout);importSheetLayout_->setBounds(toDisplay({x,settingsY,side,20}));
 for(int i=0;i<8;++i){const int offset=i>=4&&i<6?178:38+(i<4?i/2:2)*38;importSheetInputs_[i]->setVisible(show&&(i!=4&&i!=5||importSheetPaddingEnabled_));importSheetInputs_[i]->setBounds(toDisplay({x+(i%2)*(side/2+1),settingsY+offset,side/2-3,20}));importSheetInputs_[i]->setEnabled(i!=6&&i!=7||(i==6?importSheetOptions_.layout!=1:importSheetOptions_.layout!=0));}
 importSheetPadding_->setVisible(show);importSheetPadding_->icon=importSheetPaddingEnabled_?"check":"checkboxUnchecked";importSheetPadding_->setBounds(toDisplay({x,settingsY+140,side,20}));
 importSheetPartial_->setVisible(show);importSheetPartial_->icon=importSheetOptions_.partialTiles?"check":"checkboxUnchecked";importSheetPartial_->setBounds(toDisplay({x,settingsY+166+(importSheetPaddingEnabled_?38:0),side,20}));
 importSheetPreview_->setVisible(show);importSheetPreview_->setBounds(toDisplay({x+side+6,y,modal.w-side-18,modal.h-DialogLayout::bodyTop-54}));
 importSheetFit_->setVisible(show);importSheetFit_->setBounds(toDisplay({modal.x2()-6-std::max(80,font_.measure(importSheetFit_->caption)+16),modal.y2()-48,std::max(80,font_.measure(importSheetFit_->caption)+16),20}));
 if(show){const int done=std::max(66,font_.measure(discard_->caption)+16),cancel=std::max(66,font_.measure(keep_->caption)+16);discard_->setBounds(toDisplay({modal.x2()-6-done,modal.y2()-26,done,20}));keep_->setBounds(toDisplay({modal.x2()-8-done-cancel,modal.y2()-26,cancel,20}));setSheetImportBusyControls();}
}
void Editor::paintSheetImport(ui::Graphics& g,gfx::Rect modal){
 auto label=[&](const std::u32string& text,int x,int y){font_.draw(g,text,x,y,skin_["text"]);};
 label(sheetImportText(*this,"spriteSheetImport.title"),modal.x+6,modal.y+(FloatingColumnChrome::headerHeight-PixelFont::cell)/2);
 const int side=std::min(sheetImportSide(*this,font_),std::max(120,modal.w-238)),x=modal.x+6,y=modal.y+DialogLayout::bodyTop,settingsY=y+(!importSheetOptions_.selection?38:16);
 g.saveClip();g.clipRect({x,y+(!importSheetOptions_.selection?22:0),side,12});label(currentDocument().name(),x,y+(!importSheetOptions_.selection?22:0));g.restoreClip();
 for(int i=0;i<8;++i){if((i==4||i==5)&&!importSheetPaddingEnabled_)continue;const int offset=i>=4&&i<6?178:38+(i<4?i/2:2)*38;label(sheetImportText(*this,sheetImportFieldKey(i)),x+(i%2)*(side/2+1),settingsY+offset-12);}

 auto count=sheetImportText(*this,"spriteSheetImport.count");if(const auto at=count.find(U"{count}");at!=std::u32string::npos)count.replace(at,7,unicodeText(std::to_string(importSheetPreview_->frameCount())));label(count,x,modal.y2()-21);
 label(unicodeText(std::to_string(int(std::round(importSheetPreview_->zoom()*100))))+U"%",x+side+6,modal.y2()-43);
}

void Editor::setSheetImportBusyControls(){
 const bool enabled=!importSheetTask_;
 for(auto control:{importSheetChoose_,importSheetFit_,importSheetLayout_,importSheetPartial_,importSheetPadding_})control->setEnabled(enabled);
 importSheetPreview_->setEnabled(enabled);keep_->setEnabled(enabled);dialogClose_->setEnabled(enabled);
 for(int i=0;i<8;++i)importSheetInputs_[i]->setEnabled(enabled&&(i!=6&&i!=7||(i==6?importSheetOptions_.layout!=1:importSheetOptions_.layout!=0)));
 if(!enabled)discard_->setEnabled(false);
}
void Editor::beginSheetImport(){
 if(importSheetTask_)return;
 try{
  for(auto input:importSheetInputs_)if(input->hasFocus())input->commitExpression();
  importSheetPreview_->finishDraft();if(currentDocument().floating())currentDocument().commitFloatingPaste();if(currentDocument().active())currentDocument().cancelStroke();
  importSheetTask_=std::make_shared<SheetImportTask>(currentDocument(),effectiveSheetImportOptions(),importSheetExecutor_,sheetImportText(*this,"spriteSheetImport.layer"));
  if(status_.rfind(sheetImportText(*this,"spriteSheetImport.invalid"),0)==0)status_.clear();setSheetImportBusyControls();importSheetTimer_.start();invalidate();
 }catch(const std::exception& error){status_=sheetImportFailure(*this,error.what());invalidate();}
}
void Editor::tickSheetImport(){
 if(!importSheetTask_){importSheetTimer_.stop();return;}
 if(pending_!=Pending::SheetImport){importSheetTask_->cancel();importSheetTask_.reset();importSheetTimer_.stop();return;}
 auto task=importSheetTask_;task->tick(currentDocument());if(task->busy())return;
 bool applied=false;
 if(task->phase()==SheetImportTask::Phase::Ready)applied=task->commit(currentDocument(),currentView().pivot);
 importSheetTimer_.stop();importSheetTask_.reset();setSheetImportBusyControls();
 if(applied){
  if(!importSheetOptions_.selection){auto& slot=*projects_[activeProject_];slot.sheetImportIdentity=currentDocument().identity();slot.sheetImportRemembered=importSheetOptions_;}
  brushFeedback_.brushLineAnchors_[0].reset();brushFeedback_.brushLineAnchors_[1].reset();fitCanvas();resolve(false);
 }else{updateSheetImportFields();status_=sheetImportFailure(*this,task->error().empty()?"Sprite sheet import cancelled":task->error());invalidate();}
}
void Editor::waitSheetImportForSmoke(){
 const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(30);
 while(importSheetTask_&&std::chrono::steady_clock::now()<until){tickSheetImport();Sleep(1);}
 if(importSheetTask_)throw std::runtime_error("Asynchronous sheet import timed out");
}

void Editor::smokeSheetImportPreview(){
 auto check=[](bool value,const char* why){if(!value)throw std::runtime_error(why);};
 const int oldLocale=runtimePreferences_.index("general.language.Select");
 for(int locale=0;locale<9;++locale){runtimePreferences_.set("general.language.Select",std::to_string(locale));replaceDocumentForSmoke(Document(64,32));openSheetImport(false);importSheetPadding_->Click();refresh();
  for(auto button:{importSheetChoose_,importSheetFit_,importSheetPadding_,importSheetPartial_,discard_,keep_}){const int extra=button->bareIconWithCaption?28:12;check(font_.measure(button->caption)+extra<=button->bounds().w/uiScale,"Import translated button clipped");check(dialogDisplayBounds().contains(button->bounds()),"Import translated button outside dialog");}
  const auto modal=dialogDisplayBounds();check(importSheetPreview_->bounds().w>0&&modal.contains(importSheetPreview_->bounds()),"Import translated preview bounds");
  const int side=sheetImportSide(*this,font_);for(int i=0;i<8;++i)check(font_.measure(sheetImportText(*this,sheetImportFieldKey(i)))<=side/2-3,"Import translated field label clipped");
  const auto original=importSheetOptions_;importSheetOptions_.width=0;importSheetPreview_->update(effectiveSheetImportOptions());check(importSheetPreview_->displayedError()==sheetImportText(*this,"spriteSheetImport.invalid"),"Preview invalid parameter language");for(const auto& row:importSheetPreview_->errorRows())check(font_.measure(row)<=importSheetPreview_->bounds().w/uiScale-8,"Preview error wraps within width");importSheetOptions_=original;importSheetPreview_->update(effectiveSheetImportOptions());check(importSheetPreview_->displayedError().empty(),"Preview corrected parameter retained error");importSheetPreview_->smokeErrorScroll();

  if(locale==0||locale==4){ui_motion::finishStyles();bool ready=false;int ticks=0;ui::Timer paint(16,this);paint.Tick.connect([&]{if(++ticks==12){paint.stop();ready=true;}});paint.start();ui::MessageLoop loop(manager());while(!ready){loop.pumpMessages();manager()->flipAllDisplays();}manager()->invalidate();manager()->flushRedraw();manager()->dispatchMessages();manager()->flipAllDisplays();
    const auto footer=dialogDisplayBounds();std::vector<gfx::Color> before;
    {os::SurfaceLock lock(display()->nativeSurface().get());for(int y=footer.y2()-48*uiScale;y<footer.y2();++y)for(int x=footer.x;x<footer.x2();++x)before.push_back(display()->nativeSurface()->getPixel(x,y));}
    importSheetFit_->Click();for(auto b:timelineInactive_)b->invalidate();
    manager()->flushRedraw();manager()->dispatchMessages();manager()->flipAllDisplays();
    {os::SurfaceLock lock(display()->nativeSurface().get());std::size_t i=0;for(int y=footer.y2()-48*uiScale;y<footer.y2();++y)for(int x=footer.x;x<footer.x2();++x,++i)if(display()->nativeSurface()->getPixel(x,y)!=before[i])throw std::runtime_error("Import partial redraw damaged the footer");}
    writeSmokeFrame(display()->nativeSurface().get(),assets_.parent_path()/(locale==0?"sheet-import-compact.bmp":"sheet-import-language-fr.bmp"));const auto good=importSheetOptions_;importSheetOptions_.width=0;importSheetPreview_->update(effectiveSheetImportOptions());manager()->invalidate();manager()->flushRedraw();manager()->dispatchMessages();manager()->flipAllDisplays();writeSmokeFrame(display()->nativeSurface().get(),assets_.parent_path()/"sheet-import-error-fr.bmp");importSheetOptions_=good;importSheetPreview_->update(effectiveSheetImportOptions());}resolve(false);
  openSheetImport(false);const auto before=currentDocument().historySize();resolve(true);waitSheetImportForSmoke();const auto layerName=sheetImportText(*this,"spriteSheetImport.layer");check(pending_==Pending::None&&currentDocument().layer().name==layerName&&currentDocument().historySize()==before+1,"Localized import result/history");currentDocument().undo();check(currentDocument().width()==64,"Localized import undo");currentDocument().redo();check(currentDocument().layer().name==layerName,"Localized import redo");
 }
 runtimePreferences_.set("general.language.Select",std::to_string(oldLocale));refresh();

 const auto oldChooser=chooseSheetFile_;const auto pivot=currentView().pivot;const auto pivotMask=currentView().pivotMask;const auto pivotIdentity=currentView().pivotIdentity;
 // Hold the actual submitted worker while native timer/paint/resize messages run.
 std::function<void()> held;const auto previousExecutor=importSheetExecutor_;
 importSheetExecutor_=[&](std::function<void()> job){check(!held,"Duplicate UI import worker");held=std::move(job);};
 replaceDocumentForSmoke(Document::fromImage(64,32,std::vector<Pixel>(2048,0xff123456),U"后台导入"));currentDocument().setCustomGrid(false,{0,0,16,16},false);openSheetImport(false);
 const auto uiHistory=currentDocument().historySize();resolve(true);check(bool(importSheetTask_)&&importSheetTimer_.isRunning(),"Actual submit did not start async timer");
 const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(5);
 while(!held&&std::chrono::steady_clock::now()<until){manager()->generateMessages();manager()->dispatchMessages();Sleep(1);}
 check(bool(held)&&bool(importSheetTask_),"Actual timer did not capture/dispatch worker");
 const auto busyDraft=importSheetOptions_;const auto busyZoom=importSheetPreview_->zoom();
 check(!discard_->isEnabled()&&!keep_->isEnabled()&&!dialogClose_->isEnabled()&&!importSheetChoose_->isEnabled()&&!importSheetFit_->isEnabled()&&!importSheetPreview_->isEnabled(),"Busy modal controls not disabled");
 for(auto input:importSheetInputs_)check(!input->isEnabled(),"Busy numeric input enabled");
 resolve(true);resolve(false);requestClose();ask(Pending::CloseDocument);importSheetInputs_[2]->accept();importSheetInputs_[2]->cancel();importSheetPartial_->Click();importSheetPadding_->Click();
 importSheetInputs_[2]->setText("3");importSheetInputs_[2]->Change();
 check(importSheetTask_&&pending_==Pending::SheetImport&&currentDocument().historySize()==uiHistory&&importSheetOptions_.width==busyDraft.width&&importSheetOptions_.partialTiles==busyDraft.partialTiles&&!importSheetPaddingEnabled_,"Busy callbacks changed transaction/draft");
 ui::MouseMessage busyWheel(ui::kMouseWheelMessage,ui::PointerType::Mouse,ui::kButtonNone,ui::kKeyNoneModifier,importSheetPreview_->bounds().center(),{0,-1});importSheetPreview_->onProcessMessage(&busyWheel);check(importSheetPreview_->zoom()==busyZoom,"Disabled preview accepted wheel");
 importSheetInputs_[2]->setText(std::to_string(busyDraft.width));const auto hwnd=static_cast<HWND>(display()->nativeWindow()->nativeHandle());RECT original{},moved{};check(GetWindowRect(hwnd,&original)!=0,"Busy window bounds");
 check(SetWindowPos(hwnd,nullptr,original.left+3,original.top+5,original.right-original.left+24,original.bottom-original.top+16,SWP_NOZORDER|SWP_NOACTIVATE)!=0,"Busy window move/resize");manager()->generateMessages();manager()->dispatchMessages();manager()->invalidate();manager()->flushRedraw();manager()->dispatchMessages();check(GetWindowRect(hwnd,&moved)!=0&&(moved.left!=original.left||moved.top!=original.top||moved.right-moved.left!=original.right-original.left),"Busy window geometry did not change");
 check(importSheetTask_&&!keep_->isEnabled()&&importSheetPreview_->bounds().w>0,"Busy resize/paint lost job/control lock");check(SetWindowPos(hwnd,nullptr,original.left,original.top,original.right-original.left,original.bottom-original.top,SWP_NOZORDER|SWP_NOACTIVATE)!=0,"Busy window restore");manager()->generateMessages();manager()->dispatchMessages();manager()->invalidate();manager()->flushRedraw();manager()->dispatchMessages();writeSmokeFrame(display()->nativeSurface().get(),assets_.parent_path()/"sheet-import-busy.bmp");
 auto job=std::move(held);job();const auto finish=std::chrono::steady_clock::now()+std::chrono::seconds(5);
 while(importSheetTask_&&std::chrono::steady_clock::now()<finish){manager()->generateMessages();manager()->dispatchMessages();Sleep(1);}
 check(!importSheetTask_&&pending_==Pending::None&&currentDocument().width()==16&&currentDocument().historySize()==uiHistory+1&&keep_->isEnabled()&&dialogClose_->isEnabled(),"Actual timer did not commit/restore controls");
 // A changed document fails safely and leaves the existing draft editable.
 replaceDocumentForSmoke(Document(64,32));currentDocument().setCustomGrid(false,{0,0,16,16},false);openSheetImport(false);resolve(true);
 const auto staleDeadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);while(!held&&std::chrono::steady_clock::now()<staleDeadline){tickSheetImport();Sleep(1);}check(bool(held),"Stale UI setup");currentDocument().beginStroke({0,0},0xffabcdef);currentDocument().commitStroke();const auto staleHistory=currentDocument().historySize();tickSheetImport();job=std::move(held);job();
 check(!importSheetTask_&&pending_==Pending::SheetImport&&discard_->isEnabled()&&keep_->isEnabled()&&importSheetInputs_[2]->isEnabled()&&currentDocument().historySize()==staleHistory&&currentDocument().pixels()[0]==0xffabcdef&&!status_.empty(),"Stale UI result altered live source/locked retry");
 resolve(true);check(importSheetTask_&&status_.rfind(sheetImportText(*this,"spriteSheetImport.invalid"),0)!=0,"Retry did not clear old error/start worker");const auto retryDeadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);while(!held&&std::chrono::steady_clock::now()<retryDeadline){tickSheetImport();Sleep(1);}check(bool(held),"Retry worker missing");job=std::move(held);job();waitSheetImportForSmoke();check(pending_==Pending::None&&currentDocument().historySize()==staleHistory+1,"Failed import could not retry");currentDocument().undo();check(currentDocument().width()==64&&currentDocument().pixels()[0]==0xffabcdef,"Retry undo lost intervening edit");importSheetExecutor_=previousExecutor;
 // Actual legacy NumberInput uses draft/expression/stepper commits.
 replaceDocumentForSmoke(Document(64,32));currentDocument().setCustomGrid(false,{0,0,16,16},false);openSheetImport(false);
 auto width=importSheetInputs_[2];width->requestFocus();width->setText("8+4");
 check(importSheetOptions_.width==16&&width->deferredNumeric&&width->numericSteppers&&width->suffix==U"px","Import number changed before commit");
 check(width->commitExpression()&&importSheetOptions_.width==12&&pending_==Pending::SheetImport,"Import expression commit submitted form");width->adjustNumber(1);check(importSheetOptions_.width==13,"Import numeric stepper");
 auto count=importSheetInputs_[6];count->requestFocus();count->setText("4");check(count->commitExpression()&&importSheetOptions_.width==13,"Unchanged derived import count resized source cells");
 count->setText("2");check(count->commitExpression()&&importSheetOptions_.width==32&&count->numericMaximum==10000,"Import count field contract");
 auto layout=dynamic_cast<PixelDropdown*>(importSheetLayout_);check(layout!=nullptr,"Import layout does not reuse native dropdown");layout->setSelectedIndex(1,true);check(importSheetOptions_.layout==1&&!count->isEnabled(),"Import vertical count disabling");layout->setSelectedIndex(0,true);check(!importSheetInputs_[7]->isEnabled(),"Import horizontal count disabling");resolve(false);
 // Floating paste survives opening/canceling; Import commits it before capture.
 for(bool selected:{false,true}){
  replaceDocumentForSmoke(Document(4,1));currentDocument().setCustomGrid(false,{0,0,1,1},false);SelectionClipboard paste;paste.width=paste.height=1;paste.pixels={0x80332211};check(currentDocument().beginFloatingPaste(paste,1,0),"Import floating fixture");
  const auto history=currentDocument().historySize();auto menu=menuItems_.at(selected?"importSpriteSheetSelection":"importSpriteSheetDocument");menu->validateItem();check(menu->isEnabled(),"Import pending paste menu disabled");menu->Click();
  check(pending_==Pending::SheetImport&&currentDocument().floating()&&currentDocument().historySize()==history,"Import opening committed pending paste");resolve(false);check(currentDocument().floating()&&currentDocument().historySize()==history,"Import cancel committed pending paste");
  openSheetImport(selected);const auto frozen=importSheetOptions_.selectionSnapshot;resolve(true);waitSheetImportForSmoke();
  check(pending_==Pending::None&&!currentDocument().floating()&&currentDocument().historySize()==history+2,"Import paste/structure must be two existing transactions");
  bool found=false;for(const auto& cel:currentDocument().timeline().state().cels)if(cel.surface&&cel.surface->pixels==std::vector<Pixel>{0x80332211})found=true;check(found,"Import lost pending paste pixels");
  currentDocument().undo();check(currentDocument().width()==4&&currentDocument().pixels()[1]==0x80332211&&(!selected||currentDocument().selection()),"Import structural undo lost committed paste/selection");currentDocument().undo();check(currentDocument().pixels()==std::vector<Pixel>(4,0),"Import source paste undo");currentDocument().redo();currentDocument().redo();check(currentDocument().width()==1,"Import floating redo");
 }
 auto wait=[&]{const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(10);while(!importSheetPreview_->imageReady()&&importSheetPreview_->error().empty()&&std::chrono::steady_clock::now()<until){importSheetPreview_->tick();Sleep(1);}check(importSheetPreview_->imageReady(),"Actual import preview did not finish");};
 auto pointer=[&](ui::MessageType type,gfx::Point point,ui::MouseButton button=ui::kButtonLeft,gfx::Point wheel=gfx::Point{}){ui::MouseMessage msg(type,ui::PointerType::Mouse,button,ui::kKeyNoneModifier,point,wheel);return importSheetPreview_->onProcessMessage(&msg);};
 auto point=[&](double x,double y){const auto o=importSheetPreview_->origin();const auto z=importSheetPreview_->zoom();const auto b=importSheetPreview_->bounds();return gfx::Point(b.x+int(std::round((o.x+x*z)*uiScale)),b.y+int(std::round((o.y+y*z)*uiScale)));};
 replaceDocumentForSmoke(Document::fromImage(64,32,std::vector<Pixel>(64*32,0xff123456),U"交互预览 / 64×32"));currentDocument().markSaved();currentDocument().setCustomGrid(false,{0,0,16,16},false);openSheetImport(false);wait();
 check(importSheetPreview_->isVisible()&&modalControl(importSheetPreview_)&&modalControl(importSheetChoose_)&&modalControl(importSheetFit_),"Preview modal input routing");
 const auto composites=importSheetPreview_->composites,uploads=importSheetPreview_->uploads,refreshes=panelFullRefreshes_,revision=currentDocument().revision(),history=currentDocument().historySize();
 const auto start=point(8,8);check(std::string(cursorAt(start))=="crosshair","Preview did not reuse legacy crosshair cursor");pointer(ui::kMouseDownMessage,start);check(importSheetPreview_->dragging()&&importSheetPreview_->hasCapture(),"Preview pointer did not capture");
 for(int i=1;i<=40;++i)pointer(ui::kMouseMoveMessage,point(8+i,9));
 check(importSheetOptions_.x==40&&importSheetOptions_.y==1&&importSheetInputs_[0]->text()=="40"&&panelFullRefreshes_==refreshes&&importSheetPreview_->composites==composites&&importSheetPreview_->uploads==uploads,"Preview drag rebuilt source/full workspace or lost field sync");
 ui::KeyMessage escape(ui::kKeyDownMessage,ui::kKeyEsc,ui::kKeyNoneModifier,0,0);importSheetPreview_->onProcessMessage(&escape);check(!importSheetPreview_->dragging()&&!importSheetPreview_->hasCapture()&&importSheetOptions_.x==0&&importSheetOptions_.y==0&&pending_==Pending::SheetImport,"Preview Escape did not cancel only draft drag");
 pointer(ui::kMouseDownMessage,point(16,8));pointer(ui::kMouseMoveMessage,point(19,8));pointer(ui::kMouseUpMessage,point(19,8));check(importSheetOptions_.width==19,"Preview edge resize");
 pointer(ui::kMouseDownMessage,point(8,8));pointer(ui::kMouseMoveMessage,point(9,10));ui::FocusMessage blur(ui::kFocusLeaveMessage,importSheetPreview_,nullptr);importSheetPreview_->onProcessMessage(&blur);check(importSheetOptions_.x==0&&importSheetOptions_.y==0&&!importSheetPreview_->dragging(),"Preview blur draft rollback");
 const auto z=importSheetPreview_->zoom();const auto anchored=point(12,10);const auto before=importSheetPreview_->origin();const double logicalX=double(anchored.x-importSheetPreview_->bounds().x)/uiScale,logicalY=double(anchored.y-importSheetPreview_->bounds().y)/uiScale;const double sourceX=(logicalX-before.x)/z,sourceY=(logicalY-before.y)/z;
 pointer(ui::kMouseWheelMessage,anchored,ui::kButtonNone,{0,-1});const auto after=importSheetPreview_->origin();check(std::abs((logicalX-after.x)/importSheetPreview_->zoom()-sourceX)<1e-7&&std::abs((logicalY-after.y)/importSheetPreview_->zoom()-sourceY)<1e-7,"Actual preview wheel lost pointer anchor");
 const auto draft=importSheetOptions_;pointer(ui::kMouseDownMessage,point(8,8),ui::kButtonMiddle);pointer(ui::kMouseMoveMessage,point(11,10),ui::kButtonMiddle);pointer(ui::kMouseUpMessage,point(11,10),ui::kButtonMiddle);check(importSheetOptions_.x==draft.x&&importSheetOptions_.width==draft.width,"Preview pan changed slicing parameters");importSheetFit_->Click();check(!importSheetPreview_->view().zoom&&importSheetPreview_->view().pan.x==0,"Preview fit did not restore automatic fit");
 check(currentDocument().revision()==revision&&currentDocument().historySize()==history&&currentDocument().pixels().front()==0xff123456,"Preview edited live document/history");
 if(manager()&&display()){manager()->invalidate();manager()->flushRedraw();manager()->dispatchMessages();const auto visible=point(8,12);const auto actual=display()->nativeSurface()->getPixel(visible.x,visible.y);check(gfx::getr(actual)==0x56&&gfx::getg(actual)==0x34&&gfx::getb(actual)==0x12,"Preview framebuffer was covered by panel background");// Independently repaint the underlying preview actions. They must obey
 // the same shared modal occlusion as their parent, not draw over this image.
 auto expected=os::instance()->makeRgbaSurface(importSheetPreview_->bounds().w,importSheetPreview_->bounds().h);{ui::Graphics g(expected);ui::PaintEvent event(importSheetPreview_,&g);importSheetPreview_->onPaint(event);}
 if(previewPanel_)for(auto child:previewPanel_->children())if(dynamic_cast<PixelButton*>(child))child->invalidate();
 manager()->flushRedraw();manager()->dispatchMessages();
 if(previewPanel_)for(auto child:previewPanel_->children())if(dynamic_cast<PixelButton*>(child)){const auto at=child->bounds().center();if(importSheetPreview_->bounds().contains(at)){const auto local=at-importSheetPreview_->bounds().origin();check(display()->nativeSurface()->getPixel(at.x,at.y)==expected->getPixel(local.x,local.y),"Underlying preview action painted over import modal");}}
 writeSmokeFrame(display()->nativeSurface().get(),assets_.parent_path()/"sheet-import-preview.bmp");}
 // Cancel preserves the exact draft; failure preserves source/draft/view; a new
 // source remounts with its own defaults, as the legacy document-id key does.
 const auto sourceIdentity=currentDocument().identity();const auto sourceCount=projects_.size();
 chooseSheetFile_=[](OPENFILENAMEW*){return false;};importSheetChoose_->Click();check(pending_==Pending::SheetImport&&currentDocument().identity()==sourceIdentity&&importSheetOptions_.width==19&&projects_.size()==sourceCount,("Cancelled source chooser changed source/draft pending="+std::to_string(int(pending_))+" identity="+std::to_string(currentDocument().identity())+" expected="+std::to_string(sourceIdentity)+" width="+std::to_string(importSheetOptions_.width)+" tabs="+std::to_string(projects_.size())+" expected-tabs="+std::to_string(sourceCount)).c_str());
 const auto root=assets_.parent_path()/"sheet-import-preview-owned"/(std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64()));std::filesystem::create_directories(root);
 const auto bad=root/"broken.png",good=root/"source.png";{std::ofstream out(bad,std::ios::binary);out<<"broken";}writeStaticImagePngAtomic(good,encodeRgbaImagePng(20,10,std::vector<Pixel>(200,0xff4080c0)));
 auto choose=[&](const std::filesystem::path& file){chooseSheetFile_=[file,check](OPENFILENAMEW* dialog){check(!(dialog->Flags&OFN_ALLOWMULTISELECT),"Source chooser admitted a file sequence");const auto text=file.wstring();check(text.size()+1<dialog->nMaxFile,"Source chooser fixture path overflow");std::copy(text.begin(),text.end(),dialog->lpstrFile);dialog->lpstrFile[text.size()]=0;return true;};importSheetChoose_->Click();};
 pointer(ui::kMouseWheelMessage,point(10,8),ui::kButtonNone,{0,-1});const auto failedView=importSheetPreview_->view();choose(bad);check(pending_==Pending::SheetImport&&currentDocument().identity()==sourceIdentity&&importSheetOptions_.width==19&&projects_.size()==sourceCount&&importSheetPreview_->view().zoom==failedView.zoom&&status_.find(sheetImportText(*this,"spriteSheetImport.invalid"))==0,"Failed source replacement lost source/draft/view");
 choose(good);check(pending_==Pending::SheetImport&&currentDocument().identity()!=sourceIdentity&&currentDocument().width()==20&&currentDocument().height()==10&&projects_.size()==sourceCount+1&&importSheetOptions_.width==16&&!importSheetPreview_->view().zoom&&currentDocument().sourceFilePath()==good&&currentPath().empty(),"New source did not reset defaults/source identity");wait();
 importSheetInputs_[2]->requestFocus();importSheetInputs_[2]->setText("5");importSheetInputs_[2]->commitExpression();importSheetInputs_[3]->requestFocus();importSheetInputs_[3]->setText("5");importSheetInputs_[3]->commitExpression();const auto goodIdentity=currentDocument().identity();choose(good);check(currentDocument().identity()==goodIdentity&&importSheetOptions_.width==5&&projects_.size()==sourceCount+1,"Same open source reset live draft/created duplicate tab");
 const auto size=std::filesystem::file_size(good);resolve(true);waitSheetImportForSmoke();check(currentDocument().width()==5&&currentDocument().historySize()==1&&std::filesystem::file_size(good)==size,"Replacement source import failed/changed original file");currentDocument().undo();check(currentDocument().width()==20&&currentDocument().height()==10&&currentDocument().pixels()[0]==0xff4080c0,"Replacement source undo");
 replaceDocumentForSmoke(Document::fromImage(6,2,{0xff000001,0xff000002,0xff000003,0xff000004,0xff000005,0xff000006,0xff000007,0xff000008,0xff000009,0xff00000a,0xff00000b,0xff00000c},U"冻结选区预览"));currentDocument().previewSelection(SelectionMask{1,0,3,2,{1,0,1,0,1,1}});openSheetImport(true);currentDocument().previewSelection({});wait();check(!importSheetChoose_->isVisible()&&gfx::getr(importSheetPreview_->imagePixel(0,0))==2&&gfx::geta(importSheetPreview_->imagePixel(1,0))==0&&gfx::getr(importSheetPreview_->imagePixel(2,1))==10,"Preview selection did not use frozen mask/local origin");
 if(manager()&&display()){manager()->invalidate();manager()->flushRedraw();manager()->dispatchMessages();writeSmokeFrame(display()->nativeSurface().get(),assets_.parent_path()/"sheet-import-selection-preview.bmp");}resolve(false);
 // Close while work is active, then open another source: cancelled output must
 // not publish into the new generation or keep the dialog close waiting.
 replaceDocumentForSmoke(Document::fromImage(2049,3,std::vector<Pixel>(2049*3,0xff112233),U"Cancelled preview"));openSheetImport(false);importSheetPreview_->tick();resolve(false);replaceDocumentForSmoke(Document::fromImage(4,2,std::vector<Pixel>(8,0xffabcdef),U"New preview generation"));openSheetImport(false);wait();check(gfx::getr(importSheetPreview_->imagePixel(0,0))==0xef,"Cancelled preview published into new source");
 const auto rendered=importSheetPreview_->composites;currentDocument().beginStroke({0,0},0xff123456);currentDocument().commitStroke();importSheetPreview_->tick();wait();check(importSheetPreview_->composites>rendered&&gfx::getr(importSheetPreview_->imagePixel(0,0))==0x56,"Preview did not refresh on content revision");resolve(false);
 replaceDocumentForSmoke(Document(2,2));currentDocument().previewSelection(SelectionMask{0,0,8192,8192,{}});openSheetImport(true);check(!importSheetPreview_->error().empty()&&!importSheetPreview_->imageReady(),"Preview budget did not reject before allocation");resolve(false);
 // Palette-aware indexed preview and the actual import transaction.
 replaceDocumentForSmoke(Document(4,2));const auto indexedColor=currentDocument().palette().entries.back().color;currentDocument().beginStroke({1,0},indexedColor);currentDocument().commitStroke();check(currentDocument().convertColorMode(color_mode::Mode::Indexed),"Indexed preview fixture");const auto indexedRaw=currentDocument().pixels();currentDocument().setCustomGrid(false,{0,0,2,2},false);openSheetImport(false);wait();const auto shown=importSheetPreview_->imagePixel(1,0);check(gfx::getr(shown)==(indexedColor&255)&&gfx::getg(shown)==((indexedColor>>8)&255)&&gfx::getb(shown)==((indexedColor>>16)&255)&&gfx::geta(shown)==(indexedColor>>24),"Indexed preview palette pixels");discard_->Click();waitSheetImportForSmoke();check(pending_==Pending::None&&currentDocument().colorMode()==color_mode::Mode::Rgba&&currentDocument().pixels()[1]==indexedColor,"Actual indexed import transaction");currentDocument().undo();check(currentDocument().colorMode()==color_mode::Mode::Indexed&&currentDocument().pixels()==indexedRaw,"Actual indexed import undo");currentDocument().redo();check(currentDocument().colorMode()==color_mode::Mode::Rgba&&currentDocument().pixels()[1]==indexedColor,"Actual indexed import redo");
 // Exercise the actual modal transaction with special resource documents.
 for(bool free:{false,true}){
  replaceDocumentForSmoke(Document(6,4));if(free)check(currentDocument().createFreeTileLayer(U"导入实例源"),"Free import fixture layer");currentDocument().beginStroke({1,1},0xff123456);currentDocument().commitStroke();if(!free)check(currentDocument().convertLayerToTilemap(2,2,U"导入瓦片源"),"Grid import fixture conversion");
  const auto before=currentDocument().timeline().state();const auto layer=currentDocument().layer().id;const auto original= currentDocument().canvasPixels();const auto h=currentDocument().historyPosition();currentDocument().setCustomGrid(false,{0,0,2,2},false);openSheetImport(false);wait();
  check(importSheetPreview_->imageReady()&&gfx::getr(importSheetPreview_->imagePixel(1,1))==0x56,"Special source preview lost actual source pixels");
  if(manager()&&display()){manager()->invalidate();manager()->flushRedraw();manager()->dispatchMessages();writeSmokeFrame(display()->nativeSurface().get(),assets_.parent_path()/(free?"sheet-import-free-resource.bmp":"sheet-import-grid-resource.bmp"));}
  discard_->Click();waitSheetImportForSmoke();check(pending_==Pending::None&&!currentDocument().hasTilemapContent()&&!currentDocument().hasFreeTileContent()&&currentDocument().timeline().state().tilesets.empty()&&currentDocument().timeline().state().frames.size()==6&&currentDocument().historyPosition()==h+1&&currentDocument().pixels()[3]==0xff123456,"Actual special import modal transaction");
  currentDocument().undo();refresh();check(currentDocument().layer().id==layer&&currentDocument().canvasPixels()==original&&currentDocument().timeline().state().tilesets.size()==before.tilesets.size()&&(free?currentDocument().hasFreeTileContent():currentDocument().hasTilemapContent()),"Special import UI Undo resource authority");currentDocument().redo();refresh();check(!currentDocument().hasTilemapContent()&&!currentDocument().hasFreeTileContent()&&currentDocument().pixels()[3]==0xff123456,"Special import UI Redo");
 }
 // Wider-than32768 source uses shared admission, fit, preview and slicing.
 replaceDocumentForSmoke(Document(524288,1));currentDocument().beginStroke({524287,0},0xffabcdef);currentDocument().commitStroke();currentDocument().setCustomGrid(false,{0,0,262144,1},false);openSheetImport(false);wait();
 check(importSheetPreview_->imagePixel(524287,0)==gfx::rgba(239,205,171)&&importSheetPreview_->frameCount()==2,"Wide import source preview admission/pixels");
 {auto view=importSheetPreview_->view();view.zoom=256.;const auto b=uiLogical(importSheetPreview_->clientBounds());const double wanted=std::max(4.,std::min(b.w/2.,b.w-132.))-(524288-.5)*256.;view.pan={wanted-(b.w-524288*256.)/2.,0};importSheetPreview_->restoreView(view);
  auto image=os::instance()->makeRgbaSurface(importSheetPreview_->bounds().w,importSheetPreview_->bounds().h);ui::Graphics g(image);ui::PaintEvent event(importSheetPreview_,&g);importSheetPreview_->onPaint(event);
  const auto o=importSheetPreview_->origin();const int x=int(std::round((o.x+(524288-.5)*256.)*uiScale)),y=int(std::round((o.y+.5*256.)*uiScale));check(image->getPixel(x,y)==gfx::rgba(239,205,171),"Wide import actual last-pixel render");
  const int edge=int(std::round((o.x+524288*256.-1)*uiScale));
  check(image->getPixel(edge,y)==gfx::rgba(0,0,0)&&image->getPixel(edge-uiScale,y)==gfx::rgba(255,255,255)&&image->getPixel(edge-2*uiScale,y)==gfx::rgba(239,205,171),"Wide import last-tile border lost world-coordinate endpoint");
  const auto root=assets_.parent_path()/"sheet-import-wide-owned";std::filesystem::create_directories(root);writeSmokeFrame(image.get(),root/(std::string("last-pixel-")+std::to_string(uiScale)+".bmp"));
 }
 resolve(true);waitSheetImportForSmoke();check(pending_==Pending::None&&currentDocument().width()==262144&&currentDocument().timeline().state().frames.size()==2,"Wide sheet import actual commit");currentDocument().undo();check(currentDocument().width()==524288&&currentDocument().pixels().back()==0xffabcdef,"Wide sheet import Undo");currentDocument().redo();
 chooseSheetFile_=oldChooser;currentView().pivot=pivot;currentView().pivotMask=pivotMask;currentView().pivotIdentity=pivotIdentity;
}

}
