#include "editor.h"
#include "folder_browser_panel.h"
#include "native_column_clip.h"
#include "native_folder_picker.h"
#include "image_export.h"
#include "ui_frame_capture.h"
#include "brush_library_delete_dialog.h"
#include "modal_shade.h"
#include <shobjidl.h>
#include <wrl/client.h>
namespace moon::editor {
bool Editor::folderBrowserOpen()const{return folderBrowser_&&folderBrowser_->opened;}
void Editor::initializeFolderBrowser(){
 folderBrowser_=new DialogBackground<FolderBrowserPanel>(font_,skin_,toolIcons_,smoke_?std::filesystem::path{}:palettePreferencePath().parent_path()/"folder-browser-v1.txt",[this](auto& w,auto& ev,const auto& paint){compositeControl(w,ev,paint);},[this]{return pending_!=Pending::None;});configureDialogBackground(static_cast<DialogBackground<FolderBrowserPanel>*>(folderBrowser_));addChild(folderBrowser_);
 folderBrowser_->openFile=[this](const auto& path){if(pending_==Pending::None){if(recent::supported(path.u8string()))openPath(path);else if(reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr,L"open",path.c_str(),nullptr,path.parent_path().c_str(),SW_SHOWNORMAL))<=32){status_=U"无法打开文件";invalidate();}}};
 if(folderBrowser_->directory().empty()&&!smoke_){
  std::error_code error;
  const auto initial=galleryDirectory();
  std::filesystem::create_directories(initial,error);
  folderBrowser_->navigateDefault(initial);
 }
 folderBrowser_->context=[this]{showColumnContextMenu(Column(14));};
 folderBrowser_->fileContext=[this](const auto& file,bool directory,gfx::Point position){
  if(pending_!=Pending::None)return;
  configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));
  const auto language=preferencesLanguage(*this);
  const bool english=language->locale!=0;
  PixelMenu menu(skin_);
  auto row=[&](std::u32string title,const char* icon,std::function<void()> run){
   auto* item=new PixelMenuItem(font_,skin_,std::move(title));
   item->iconSkin=&toolIcons_;item->icon=icon;
   item->Click.connect(std::move(run));menu.addChild(item);
  };
  row(directory?(english?U"Open Folder":U"打开文件夹"):(english?U"Open Project":U"打开该项目"),
      directory?"folderOpen":"image",[this,file,directory]{
   if(pending_!=Pending::None)return;
   if(directory)folderBrowser_->navigate(file);
   else folderBrowser_->openFile(file);
  });
  row(english?U"Open in Folder":U"在文件夹中打开","folderOpen",[this,file,directory]{
   try{projectFolderLauncher_(directory?file:file.parent_path());}
   catch(const std::exception& e){status_=unicodeText(e.what());invalidate();}
  });
  menu.addChild(new PixelMenuSeparator(skin_));
  row(confirmationText(language,"common.delete",english?U"Delete":U"删除"),"delete",[this,file,language,english]{
   if(pending_!=Pending::None)return;
   const auto name=file.filename().u32string();
   ConfirmationDialog popup(font_,skin_,toolIcons_,english?U"Delete Item":U"删除项目",
    (english?U"Move this item to the Recycle Bin?":U"将此项目移到回收站吗？"),name,
    confirmationText(language,"common.delete",english?U"Delete":U"删除"),language);
   popup.setDisplay(display(),false);
   attachModalShade(popup);
   const auto area=bounds();
   const auto size=popup.preferredSize(260*uiScale);
   popup.setBounds(initialDialogBounds(area,area,size,false,0));
   popup.openWindowInForeground();
   if(!popup.accepted())return;
   try{
    Microsoft::WRL::ComPtr<IFileOperation> operation;
    Microsoft::WRL::ComPtr<IShellItem> item;
    auto check=[](HRESULT result){if(FAILED(result))throw std::runtime_error("Recycle Bin operation failed");};
    check(CoCreateInstance(CLSID_FileOperation,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&operation)));
    check(SHCreateItemFromParsingName(file.c_str(),nullptr,IID_PPV_ARGS(&item)));
    check(operation->SetOwnerWindow(static_cast<HWND>(display()->nativeWindow()->nativeHandle())));
    check(operation->SetOperationFlags(FOFX_RECYCLEONDELETE|FOF_ALLOWUNDO|FOF_NOCONFIRMATION|FOF_NOERRORUI|FOF_SILENT));
    check(operation->DeleteItem(item.Get(),nullptr));
    check(operation->PerformOperations());
    BOOL aborted=FALSE;
    check(operation->GetAnyOperationsAborted(&aborted));
    if(aborted||std::filesystem::exists(file))throw std::runtime_error("Item was not recycled");
    folderBrowser_->navigate(folderBrowser_->directory());
   }catch(const std::exception& e){
    status_=(english?U"Could not delete: ":U"无法删除：")+unicodeText(e.what());
    invalidate();
   }
  });
  menu.showPopup(position,display());
 };

 folderBrowser_->chooseDirectory=[this]{if(pending_!=Pending::None)return;if(auto path=chooseNativeFolder(GetActiveWindow(),L"选择要浏览的文件夹",folderBrowser_->directory()))folderBrowser_->navigate(*path);};
 menuCommands_.bind("panelFolder",{[this]{initializeDocking();folderBrowser_->setOpen(!folderBrowser_->opened);if(folderBrowser_->opened){docking_.custom=true;docking_.select(14);}refresh();saveWorkspaceSizes();},[this]{return pending_==Pending::None;},[this]{return folderBrowser_&&folderBrowser_->opened;}});
}
void Editor::layoutFolderBrowser(){if(!folderBrowser_)return;const bool show=columnShown(14)&&!homeOpen_;folderBrowser_->setVisible(show);if(show){const auto chrome=columnChrome(14);auto actions=toDisplay(chrome.actions);if(columnFloating(14))actions.w=std::max(0,actions.w-14*uiScale);folderBrowser_->setChromeBounds(actions,toDisplay(chrome.content));}}
void Editor::smokeFolderBrowser(){
 smoke_=true;homeOpen_=false;documentOpen_=true;auto root=assets_.parent_path()/"folder-browser-test-owned"/std::to_string(GetCurrentProcessId());std::filesystem::create_directories(root/"assets");std::ofstream(root/"test.txt")<<"test";auto image=encodeStaticImagePng(Document(8,8));{std::ofstream out(root/"image.png",std::ios::binary);out.write(reinterpret_cast<const char*>(image.png.data()),image.png.size());}auto* panel=folderBrowser_;if(!panel->opened)menuCommands_.invoke("panelFolder");panel->setDensity(1);panel->navigate(root);const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(10);while(panel->directory()!=root&&std::chrono::steady_clock::now()<until){ui::MessageLoop loop(ui::Manager::getDefault());loop.pumpMessages();Sleep(10);}if(panel->directory()!=root||!columnShown(14))throw std::runtime_error("Folder directory loading failed");panel->checkBehavior(root);dockColumn(14,panels::Dock::Floating);refresh();if(!panel->isVisible()||!columnFloating(14))throw std::runtime_error("Folder floating panel failed");for(auto action:panel->headerActions()){const auto point=action->bounds().center();for(int i=0;i<8;++i)if(std::string(cursorAt(point))!="default")throw std::runtime_error("Nested header action lost default cursor");ui::MouseMessage press(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,point);if(processPanelGesture(&press)||hasCapture())throw std::runtime_error("Nested header button started moving column");}for(int density=0;density<3;++density){panel->setDensity(density);ui::Manager::getDefault()->invalidate();ui::Manager::getDefault()->flushRedraw();ui::Manager::getDefault()->dispatchMessages();ui::Manager::getDefault()->flipAllDisplays();writeSmokeFrame(display()->nativeSurface().get(),root/("folder-panel-"+std::to_string(density)+".bmp"));}panel->setDensity(1);
 auto draw=[&]{auto manager=ui::Manager::getDefault();manager->flushRedraw();manager->dispatchMessages();manager->flipAllDisplays();};
 auto pixels=[&]{const auto area=toDisplay(columnChrome(14).content);auto surface=display()->backLayer()->surface();const auto clipped=area&gfx::Rect(0,0,surface->width(),surface->height());std::vector<gfx::Color> result;os::SurfaceLock lock(surface.get());for(int y=clipped.y;y<clipped.y2();++y)for(int x=clipped.x;x<clipped.x2();++x)result.push_back(surface->getPixel(x,y));return result;};
 for(const auto delta:{gfx::Point(-37,-21),gfx::Point(23,15),gfx::Point(-18,13)}){
  const auto start=dockingTabs_[14]->bounds().origin()+gfx::Point(12,12);ui::MouseMessage down(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,start);beginPanelGesture(14,down);updatePanelGesture(start+delta);panel->checkLocalGeometry();panel->invalidate();draw();const auto moved=pixels();writeSmokeFrame(display()->nativeSurface().get(),root/"folder-live-move.bmp");layoutFolderBrowser();ui::Manager::getDefault()->invalidate();draw();if(moved!=pixels()){writeSmokeFrame(display()->nativeSurface().get(),root/"folder-clean-move.bmp");throw std::runtime_error("Moving folder content differs from clean redraw");}finishPanelGesture();
 }
 panel->benchmarkScroll(root/"scroll-performance.txt");panel->benchmarkPaint(root/"paint-performance.txt");writeSmokeFrame(display()->nativeSurface().get(),root/"folder-moved.bmp");menuCommands_.invoke("panelFolder");if(panel->opened||panel->isVisible())throw std::runtime_error("Folder hide failed");}
}
