#include "native_selection_interaction.h"
#include "raster_memory.h"
#include "editor.h"
#include "legacy_extension_adapter.h"
#include "native_workspace_import.h"
#include "native_home_import.h"
#include "native_tool_import.h"
#include "../tests/fixtures/background_grid_check.h"
#include "../tests/fixtures/workspace_builtin_check.h"
#include "editor_touch.h"
#include "recovery_store.h"
#include "project_import.h"
#include "os/os.h"
#include "os/event.h"
#include "os/event_queue.h"
#include "ui/system.h"
#include <commctrl.h>
#include <psapi.h>
#include <fstream>
#include "pixel_theme.h"
#include "editor_theme.h"
#include "ui_frame_capture.h"
#include "legacy_cursors.h"
#include "painting_cursor_materials.h"
#include "editor_desktop.h"
#include "ui/tooltips.h"
#include "native_ime_message.h"
#include "../tests/fixtures/ime_routing_check.h"
#include "native_text_clipboard.h"
#include "native_document_launch.h"
#include "native_document_open.h"
#include "native_session_state.h"
#include "legacy_data_handoff.h"
#include "native_window_state.h"
#include "lua_script_report_dialog.h"
#include "lua_script_numeric_widgets.h"
#include "lua_script_dialog_window.h"
#include "lua_script_window_host.h"
#include "extension_form_window.h"
#include "extension_install_dialog.h"
#include "extension_preferences.h"
#include "extension_settings_dialog.h"
#include "extension_menu_adapter.h"

using namespace moon::editor;
using namespace moon;

namespace {
// Existing native minimum client size, owned by application startup.
constexpr int minimumClientWidth=720,minimumClientHeight=600;

bool ownsMenuCursor(ui::Window* window){
 return window&&(dynamic_cast<ui::MenuBoxWindow*>(window)||
  (window->hasProperty("moonsprite.block-canvas-cursor")&&window->hasProperty("moonsprite.dialog.fixed-size")));
}

bool applyMenuCursor(os::Window& window,const LegacyCursors& cursors,const Editor* editor){
 return window.setCursor(cursors.preferred("default",editor?editor->preferredCursorScale():1,false));
}

std::optional<gfx::Point> nativePointerPosition(){
 POINT point{};
 if(GetCursorPos(&point))return gfx::Point(point.x,point.y);
 return std::nullopt;
}

// Resolve client-area cursor ownership when Windows asks for it, before the
// queued mouse batch can redraw or switch owner. Menu chrome includes gaps.
struct DesktopPopupCursor {
 ui::Manager& manager;
 Desktop& desktop;
 os::Window& window;
 const LegacyCursors& cursors;
 HWND hwnd;
 static LRESULT CALLBACK route(HWND hwnd,UINT message,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR data){
  auto& state=*reinterpret_cast<DesktopPopupCursor*>(data);
  if(message==WM_SETCURSOR&&LOWORD(lp)==HTCLIENT&&!state.manager.getCapture()){
   if(const auto screen=nativePointerPosition()){
    if(ownsMenuCursor(canvasCursorPopup(state.manager,*screen))){
     try{
      if(applyMenuCursor(state.window,state.cursors,state.desktop.editor))return TRUE;
     }catch(const std::exception&){
      // The normal UI pass handles any cursor creation failure.
     }
    }
   }
  }
  return DefSubclassProc(hwnd,message,wp,lp);
 }
 DesktopPopupCursor(ui::Manager& owner,Desktop& desktop,os::Window& window,const LegacyCursors& cursors)
  :manager(owner),desktop(desktop),window(window),cursors(cursors),hwnd(static_cast<HWND>(window.nativeHandle())){
  if(!SetWindowSubclass(hwnd,route,2,reinterpret_cast<DWORD_PTR>(this)))
   throw std::runtime_error("Cannot route popup cursor ownership");
 }
 ~DesktopPopupCursor(){RemoveWindowSubclass(hwnd,route,2);}
};

LRESULT CALLBACK resizeLimits(HWND hwnd,UINT message,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR) {

  if(message==WM_GETMINMAXINFO){auto info=reinterpret_cast<MINMAXINFO*>(lp);RECT rc{0,0,minimumClientWidth,minimumClientHeight};

    AdjustWindowRectEx(&rc,DWORD(GetWindowLongPtrW(hwnd,GWL_STYLE)),FALSE,DWORD(GetWindowLongPtrW(hwnd,GWL_EXSTYLE)));

    info->ptMinTrackSize={rc.right-rc.left,rc.bottom-rc.top};return 0;}

  return DefSubclassProc(hwnd,message,wp,lp);

}
}

int app_main(int argc,char* argv[]) {
  raster_memory::setProvider(+[]() noexcept -> std::size_t {
    // Pointer/cursor events share a short-lived resource sample; querying the
    // OS on every mouse move would itself add latency to the input path.
    static thread_local std::chrono::steady_clock::time_point sampledAt{};
    static thread_local std::size_t sampledBytes=0;
    const auto now=std::chrono::steady_clock::now();
    if(sampledBytes&&now-sampledAt<std::chrono::milliseconds(250))return sampledBytes;
    MEMORYSTATUSEX memory{sizeof(MEMORYSTATUSEX)};
    PROCESS_MEMORY_COUNTERS_EX process{};process.cb=sizeof(process);
    if(!GlobalMemoryStatusEx(&memory))return raster_memory::addressableBytes;
    const auto owned=K32GetProcessMemoryInfo(GetCurrentProcess(),reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&process),sizeof(process))?std::uint64_t(process.PrivateUsage):0;
    const auto available=std::uint64_t(memory.ullAvailPageFile);
    // Already owned document storage is included; reserve one eighth of the
    // remaining commit capacity for UI, exception handling and rollback.
    sampledAt=now;
    sampledBytes=std::size_t(std::min<std::uint64_t>(available-available/8+owned,raster_memory::addressableBytes));
    return sampledBytes;
  });
  // The editor is destroyed during exception unwinding. Retain its recorder
  // so the top-level failure still has a live sink after that destruction.
  std::shared_ptr<diagnostics::Recorder> failureRecorder;

  try {
    if(argc==3&&std::string_view(argv[1])=="--fatal-diagnostics-check"){
      diagnostics::installFatalRecorder(std::filesystem::u8path(argv[2]));
      SetErrorMode(GetErrorMode()|SEM_NOGPFAULTERRORBOX);
      const ULONG_PTR access[]{1,0x1234};
      RaiseException(EXCEPTION_ACCESS_VIOLATION,EXCEPTION_NONCONTINUABLE,2,access);
      return 1;
    }
    if(const auto* local=_wgetenv(L"LOCALAPPDATA"))
      diagnostics::installFatalRecorder(std::filesystem::path(local)/L"MoonSprite"/L"Native"/L"diagnostics"/L"native-v1");
    if(argc==3&&std::string(argv[1])=="--workspace-builtins-check"){checkWorkspaceBuiltins(std::filesystem::u8path(argv[2]));return 0;}
    if(argc==4&&std::string(argv[1])=="--background-grid-check"){
      const auto assets=std::filesystem::u8path(argv[2]);auto system=os::System::make();system->setAppMode(os::AppMode::GUI);ui::UISystem uiSystem;
      PixelTheme theme((assets/"fusion-ascii.png").u8string());ui::set_theme(&theme,uiScale);PixelFont font((assets/"fonts/fusion-pixel-10px-monospaced-zh_hans.bdf").u8string());Skin skin=Skin::load(assets/"dark.skin");skin.assets=loadThemeAtlas(assets/"themes/moonsprite-dark/theme.xml").assets;theme.skin=&skin;
      ui::Manager manager(nullptr);checkBackgroundPresetGrid(font,skin,std::filesystem::u8path(argv[3]));return 0;
    }
    // Explicit source selection also works without creating any native window.
    // Normal startup below performs the same idempotent import for known roots.
    if(argc>1&&std::string(argv[1])=="--import-legacy-data"){
      if(argc<3)throw std::invalid_argument("--import-legacy-data requires the old MoonSprite executable");
      for(int i=3;i<argc;++i){const std::string option=argv[i];if((option=="--theme"||option=="--cursors")&&i+1<argc){++i;continue;}throw std::invalid_argument("Unexpected legacy import argument");}
      wchar_t local[32768]{};const auto n=GetEnvironmentVariableW(L"LOCALAPPDATA",local,32768);
      if(!n||n>=32768)throw std::runtime_error("Cannot resolve native data directory");
      const auto root=std::filesystem::path(local)/L"MoonSprite"/L"Native";
      migration::configureLegacyExecutable(root,std::filesystem::u8path(argv[2]));
      const auto result=[&]{auto options=migration::legacyDataOptions(root);moon::migration::configureLegacyExtensionImport(options);options.convertWorkspace=convertLegacyWorkspace;options.convertBrowser=moon::migration::convertLegacyBrowser;options.remapBrowserBrushes=moon::migration::remapLegacyToolBrushes;return migration::importLegacyData(options);}();
      const auto report=migration::describe(result);std::ofstream(root/"legacy-handoff-v1/last-result.txt",std::ios::binary)<<report;
      std::fprintf(stderr,"%s",report.c_str());return result.errors.empty()?0:1;
    }

    if(argc==3 && std::string(argv[1])=="--recovery-crash-verify") {

      const auto root=std::filesystem::u8path(argv[2]);if(!root.is_absolute() || !std::filesystem::exists(root/"test-owned.marker"))return 2;

      const auto records=project::listRecoveryRecords(root/"recovery");if(records.size()!=1 || records[0].id!="crash-fixture")return 3;

      std::ifstream file(root/"recovery/crash-fixture.moonsprite",std::ios::binary);auto bytes=std::make_shared<project::Bytes>(std::istreambuf_iterator<char>(file),std::istreambuf_iterator<char>());

      const auto parsed=project::prepareEditableImport(project::readProjectManifest(bytes));

      if(parsed.width!=3 || parsed.height!=2 || parsed.timeline.cels[0].surface->pixels[4]!=0xff123456)return 4;

      std::ofstream(root/"verified.marker")<<"restored";return 0;

    }

    if(argc==3 && std::string(argv[1])=="--recovery-crash-fixture") {

      const auto root=std::filesystem::u8path(argv[2]);

      if(!root.is_absolute() || !std::filesystem::exists(root/"test-owned.marker"))throw std::runtime_error("Recovery fixture requires an explicitly owned test directory");

      Document fixture(3,2);fixture.beginStroke({1,1},0xff123456);fixture.commitStroke();

      const auto encoded=project::encodeRecoveryProject(fixture);

      project::writeRecoveryFiles(root/"recovery",{"crash-fixture","异常退出样本","1"},*encoded.bytes);

      std::ofstream(root/"ready.marker")<<GetCurrentProcessId();

      Sleep(INFINITE);return 0;

    }

    std::vector<std::string> launchArguments;for(int i=1;i<argc;++i)launchArguments.push_back(argv[i]);
    const bool automatedLaunch=document_launch::automation(launchArguments);
    std::unique_ptr<document_launch::Instance> fileInstance;
    if(!automatedLaunch){fileInstance=std::make_unique<document_launch::Instance>();const auto paths=document_launch::supported(launchArguments);if(!fileInstance->primary()){fileInstance->forward(paths);return 0;}fileInstance->enqueue(paths);}

    std::shared_ptr<NativeSessionState> sessionState;
    if(!automatedLaunch){
      wchar_t local[32768]{};const auto localSize=GetEnvironmentVariableW(L"LOCALAPPDATA",local,32768);if(!localSize||localSize>=32768)throw std::runtime_error("Cannot resolve native data directory");
      sessionState=std::make_shared<NativeSessionState>(std::filesystem::path(local)/L"MoonSprite"/L"Native");
      try{
        const auto root=sessionState->path.parent_path();
        const auto imported=[&]{auto options=migration::legacyDataOptions(root);moon::migration::configureLegacyExtensionImport(options);options.convertWorkspace=convertLegacyWorkspace;options.convertBrowser=moon::migration::convertLegacyBrowser;options.remapBrowserBrushes=moon::migration::remapLegacyToolBrushes;return migration::importLegacyData(options);}();
        std::ofstream(root/"legacy-handoff-v1/last-result.txt",std::ios::binary)<<migration::describe(imported);
        if(!imported.errors.empty())std::fprintf(stderr,"Legacy data import incomplete; originals retained:\n%s",migration::describe(imported).c_str());
      }catch(const std::exception& e){std::fprintf(stderr,"Cannot import legacy data; originals retained: %s\n",e.what());}
      try{sessionState->mark(false);}catch(const std::exception& e){std::fprintf(stderr,"Cannot write session marker; continuing startup: %s\n",e.what());}
    }

    const auto assets=std::filesystem::u8path(argv[0]).parent_path()/"assets";

    auto system=os::System::make(); system->setAppMode(os::AppMode::GUI);

    // Device-pixel framebuffer/input; skins and Fusion font alone paint at 2x.

    const bool physicalDisplayCheck=automatedLaunch&&std::getenv("MOONSPRITE_LARGE_DISPLAY_CHECK");
    os::WindowSpec spec(physicalDisplayCheck?GetSystemMetrics(SM_CXSCREEN):1280,physicalDisplayCheck?GetSystemMetrics(SM_CYSCREEN):960,1); spec.resizable(true); spec.maximizable(true);

    auto window=system->makeWindow(spec);

    if(!SetWindowSubclass(static_cast<HWND>(window->nativeHandle()),resizeLimits,1,0))throw std::runtime_error("Cannot set native resize limits");

    window->setTitle("MoonSprite Native - Development");
    std::unique_ptr<NativeWindowState> windowState;
    if(sessionState){
      windowState=std::make_unique<NativeWindowState>(*window,sessionState->path.parent_path());
      if(const auto saved=windowState->stored())try{windowState->apply(*saved,true);}catch(const std::exception& e){std::fprintf(stderr,"Cannot restore main window; continuing: %s\n",e.what());}
    }


    ui::UISystem uiSystem;
    NativeTextClipboard textClipboard(uiSystem);

    PixelTheme theme((assets/"fusion-ascii.png").u8string()); ui::set_theme(&theme,uiScale);

    PixelFont font((assets/"fonts/fusion-pixel-10px-monospaced-zh_hans.bdf").u8string()); Skin skin=Skin::load(assets/"dark.skin");

    auto themePath=assets/"themes/moonsprite-dark/theme.xml";

    auto cursorPath=assets/"cursors";

    for(int i=1;i<argc;++i) if(std::string(argv[i])=="--theme") {

      if(i+1>=argc) throw std::runtime_error("--theme needs a theme.xml path");

      themePath=std::filesystem::u8path(argv[++i]);

    }

    for(int i=1;i<argc;++i) if(std::string(argv[i])=="--cursors") {

      if(i+1>=argc) throw std::runtime_error("--cursors needs a directory");

      cursorPath=std::filesystem::u8path(argv[++i]);

    }

    skin.assets=loadThemeAtlas(themePath).assets;theme.skin=&skin;theme.setTooltipFont(font);

    // Manager must exist before the desktop's window is opened.

    Manager manager(window); Desktop desktop; manager.desktop=&desktop;
    auto imeResults=moon::bindNativeImeResults(manager);
    LegacyCursors cursors(cursorPath,cursorPath==assets/"cursors"?&skin.assets:nullptr);
    DesktopPopupCursor desktopPopupCursor(manager,desktop,*window,cursors);

    if(argc>1 && std::string(argv[1])=="--cursor-apply-check") {

      for(const auto* id:{"default","none","none","selection-move","copy","none","ew-resize","ns-resize","nwse-resize","nesw-resize","selection-rotate-n","selection-rotate-ne","selection-rotate-se","selection-rotate-s","selection-rotate-sw","selection-rotate-nw","pencil-white","unavailable","default"}) {

        applyLegacyCursor(*window,cursors,id);

        const auto expected=std::string(id)=="none"?nullptr:static_cast<HCURSOR>(cursors.get(id)->nativeHandle());

        if(GetCursor()!=expected)throw std::runtime_error("Legacy cursor handle transition failed");

      }

      window->setCursor(os::NativeCursor::Arrow);
      if(!applyMenuCursor(*window,cursors,nullptr)||
         GetCursor()!=static_cast<HCURSOR>(cursors.get("default")->nativeHandle()))
        throw std::runtime_error("Menu cursor did not restore the MoonSprite default");

      return 0;

    }

    manager.refreshCursor=[&] {

      const auto queuedScreen=ui::get_mouse_position();
      auto screen=queuedScreen;
      const auto editor=desktop.editor;
      const auto capture=manager.getCapture();
      const auto front=manager.getTopWindow();
      auto* popupUnderPointer=capture?nullptr:canvasCursorPopup(manager,screen);
      if(!capture&&front&&!front->isDesktop()){
        // WM_SETCURSOR already used the live position. A delayed movement can
        // still report the other side of the menu boundary through LAF.
        if(const auto live=nativePointerPosition();live&&*live!=screen){
          auto* livePopup=canvasCursorPopup(manager,*live);
          if(ownsMenuCursor(livePopup)||ownsMenuCursor(popupUnderPointer)){
            screen=*live;
            popupUnderPointer=livePopup;
          }
        }
      }
      const auto pos=window->pointFromScreen(screen);
      if(editor&&screen!=queuedScreen)editor->updatePaletteMouse(pos);
      auto* picked=capture?nullptr:manager.pickFromScreenPos(screen);
      if(popupUnderPointer&&(!picked||picked->window()!=popupUnderPointer))
        picked=popupUnderPointer;
      const auto cursorOwner=capture?capture:picked;
      const bool sliderPointer=dynamic_cast<PixelSlider*>(cursorOwner)!=nullptr;
      auto* ownerWindow=cursorOwner?cursorOwner->window():nullptr;
      const auto ownerDisplay=ownerWindow?ownerWindow->display():nullptr;
      auto* cursorWindow=ownerDisplay&&ownerDisplay->nativeWindow()?ownerDisplay->nativeWindow():window.get();
      const auto popup=dynamic_cast<PixelPopupWindow*>(ownerWindow);
      const auto ownerPos=cursorWindow->pointFromScreen(screen);
      const auto formCursor=extension::FormWindow::controlCursor(cursorOwner);
      const bool editorOwner=editor&&cursorOwner&&
        (cursorOwner==editor||cursorOwner->hasAncestor(editor));
      const bool editorCursor=editorOwner&&!popupUnderPointer&&
        (capture||editor->popupClickCursorPoint!=pos);

      const char* id="default";
      if(sliderPointer)id="default";
      else if(formCursor)id=formCursor;
      else if(popup)id=popup->geometryCursor(ownerPos);
      else if(selectionMoveCursor(cursorOwner,ownerPos))id="move";
      else if(editorCursor){
        if(!capture&&(GetAsyncKeyState(VK_MBUTTON)&0x8000)&&editor->canvasOwnsPointer(pos))id="grabbing";
        else id=editor->cursorAt(pos);
      }

      // A modal dialog prevents background picking. Canvas-size is the explicit
      // exception: its preview owns hover outside the dialog as well as presses.
      if(!capture&&front&&front->hasProperty("moonsprite.canvas-resize-preview"))
        if(auto* resize=dynamic_cast<PixelPopupWindow*>(front)){
          auto* target=front->display()->nativeWindow();
          const auto point=target->pointFromScreen(screen);
          if(!front->bounds().contains(point)){id=resize->geometryCursor(point);cursorWindow=target;}
        }

      if(!capture&&!popupUnderPointer&&editorOwner&&std::string_view(id)!="grabbing"){
        for(auto* child:manager.children()){
          auto* text=dynamic_cast<PixelPopupWindow*>(child);
          if(!text||!text->isVisible()||!text->hasProperty("moonsprite.text-canvas-preview")||
             !manager.isWidgetClickable(text))continue;
          auto* target=text->display()->nativeWindow();
          const auto* role=text->geometryCursor(target->pointFromScreen(screen));
          if(std::string_view(role)!="default"){id=role;cursorWindow=target;}
          break;
        }
      }

      if(front&&front->hasProperty("moonsprite.canvas-resize-check"))
        front->setProperty(std::make_shared<ui::Property>(std::string("moonsprite.checked-cursor.")+id));

      // WM_SETCURSOR restores the cursor stored by the HWND under the pointer.
      // A native popup owns that state independently of the canvas window.
      const bool software=editorCursor&&editor->paintingPointerPlan(pos,id).visible;
      if(!software&&ownsMenuCursor(ownerWindow)&&std::string_view(id)=="default")
        applyMenuCursor(*cursorWindow,cursors,editor);
      else if(!(software&&applyNativePaintingPointer(*editor,*cursorWindow,pos,id)))
        applyLegacyCursor(*cursorWindow,cursors,software?"none":id,editor?editor->preferredCursorScale():1,editor&&editor->preferredLocalCursors());

      if(editor&&(!capture||!capture->getProperty("moonsprite.geometry-capture")))editor->refreshCanvasPointerFeedback();

    };

    manager.addMessageFilter(ui::kPaintMessage,&manager);
    manager.addMessageFilter(ui::kKeyDownMessage,&manager);manager.addMessageFilter(ui::kKeyUpMessage,&manager);manager.addMessageFilter(ui::kSetCursorMessage,&manager);manager.addMessageFilter(ui::kFocusEnterMessage,&manager);manager.addMessageFilter(ui::kFocusLeaveMessage,&manager);

    for(const auto type:{ui::kMouseDownMessage,ui::kMouseUpMessage,ui::kMouseMoveMessage,ui::kMouseEnterMessage,ui::kMouseLeaveMessage,ui::kMouseWheelMessage}) manager.addMessageFilter(type,&manager);

    std::filesystem::path recoveryRoot;for(int i=1;i+1<argc;++i)if(std::string(argv[i])=="--recovery-test-root"){const auto root=std::filesystem::u8path(argv[i+1]);if(!root.is_absolute() || !std::filesystem::exists(root/"test-owned.marker"))throw std::runtime_error("Recovery test root must be owned");recoveryRoot=root/"recovery";}

    const bool toolRailCheck=argc>1 && std::string(argv[1])=="--tool-rail-check";
    auto editor=new Editor(font,skin,assets,manager.refreshCursor,recoveryRoot,toolRailCheck||(argc>1&&std::string(argv[1])=="--free-tile-transform-check")); desktop.editor=editor;
    if(sessionState)editor->setProperty(sessionState);
    editor->setProperty(std::make_shared<PaintingCursorMaterials>(cursors.source("pencil-black"),cursors.source("pixel-cross"),cursors.focus("pencil-black"),cursors.focus("pixel-cross")));
    bool usageTesting=false;for(int i=1;i<argc;++i){const std::string a=argv[i];if(a.find("--")==0&&(a.find("check")!=std::string::npos||a.find("smoke")!=std::string::npos||a.find("test")!=std::string::npos))usageTesting=true;}editor->initializeUsageStatistics(usageTesting);editor->initializeDiagnostics(usageTesting);failureRecorder=diagnostics::global();editor->initializeGallery(usageTesting);editor->initializeHomeBanner(usageTesting);
    if(argc>1&&std::string(argv[1])=="--desktop-startup-check"){desktop.addChild(editor);desktop.setBounds(manager.bounds());desktop.openWindow();try{editor->smokeDesktopStartup();}catch(const std::exception& e){std::ofstream("native-desktop-startup-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--export-dialog-check") {desktop.addChild(editor);desktop.setBounds(manager.bounds());desktop.openWindow();try{editor->smokeStaticExport();}catch(const std::exception& e){std::ofstream("native-export-dialog-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--color-editor-check") {desktop.addChild(editor);desktop.setBounds(manager.bounds());desktop.openWindow();try{editor->smokeColorEditor();}catch(const std::exception& e){std::ofstream("native-color-editor-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--adjustment-components-check") {try{editor->smokeAdjustmentComponents();}catch(const std::exception& e){std::ofstream("native-adjustment-components-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--color-overlay-check") {if(_wgetenv(L"MOONSPRITE_STYLE_TRANSFER_CHECK")){desktop.addChild(editor);desktop.setBounds(manager.bounds());desktop.openWindow();}try{editor->smokeColorOverlay();}catch(const std::exception& e){std::ofstream("native-color-overlay-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}
    if(argc>1 && std::string(argv[1])=="--gradient-map-check") {try{editor->smokeGradientMap();}catch(const std::exception& e){std::ofstream("native-gradient-map-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--anti-alias-check") {desktop.addChild(editor);desktop.setBounds(manager.bounds());desktop.openWindow();try{editor->smokeAntiAlias();}catch(const std::exception& e){std::ofstream("native-anti-alias-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--background-preset-check") {try{editor->smokeBackgroundPreset();}catch(const std::exception& e){std::ofstream("native-background-preset-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--canvas-trim-check") {try{editor->smokeCanvasTrim();}catch(const std::exception& e){std::ofstream("native-canvas-trim-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--convolution-check") {try{editor->smokeConvolution();}catch(const std::exception& e){std::ofstream("native-convolution-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--checkerboard-preferences-check") {try{editor->smokeCheckerboardPreferences();}catch(const std::exception& e){std::ofstream("native-checkerboard-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--preferences-runtime-check") {desktop.addChild(editor);desktop.setBounds(manager.bounds());desktop.openWindow();try{editor->smokeRuntimePreferences(!recoveryRoot.empty());}catch(const std::exception& e){std::ofstream("native-preferences-runtime-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--theme-preferences-check") {desktop.addChild(editor);desktop.setBounds(manager.bounds());desktop.openWindow();try{smokeRuntimeThemes(*editor);}catch(const std::exception& e){std::ofstream("native-theme-preferences-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}
    if(argc>1 && std::string(argv[1])=="--tool-icon-size-check") {desktop.addChild(editor);desktop.setBounds(manager.bounds());desktop.openWindow();try{smokeToolIconSize(*editor);}catch(const std::exception& e){std::ofstream("native-tool-icon-size-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}
    if(argc>1 && std::string(argv[1])=="--interface-scale-check") {desktop.addChild(editor);desktop.setBounds(manager.bounds());desktop.openWindow();try{smokeInterfaceScale(*editor);}catch(const std::exception& e){std::ofstream("native-interface-scale-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}
    if(argc>1 && std::string(argv[1])=="--luminance-scope-check") {desktop.addChild(editor);desktop.setBounds(manager.bounds());desktop.openWindow();try{smokeAppLuminance(*editor);}catch(const std::exception& e){std::ofstream("native-luminance-scope-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}
    if(argc>1 && std::string(argv[1])=="--preferences-catalog-check") {desktop.addChild(editor);desktop.setBounds(manager.bounds());desktop.openWindow();try{editor->smokePreferenceCatalog(std::filesystem::u8path(argv[0]).parent_path(),[&](ui::MouseMessage& event){event.setDisplay(editor->display());event.setFromFilter(true);return manager.onProcessMessage(&event);});}catch(const std::exception& e){std::ofstream("native-preferences-catalog-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--preferences-check") {try{editor->smokePreferences(std::filesystem::u8path(argv[0]).parent_path());}catch(const std::exception& e){std::ofstream("native-preferences-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--panel-scroll-check") {desktop.addChild(editor);desktop.setBounds(manager.bounds());desktop.openWindow();try{editor->smokePanelScroll();}catch(const std::exception& e){std::ofstream("native-panel-scroll-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--brush-preview-check") {try{editor->smokeBrushPreview();}catch(const std::exception& e){std::ofstream("native-brush-preview-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--brush-preview-performance-check") {desktop.addChild(editor);desktop.setBounds(manager.bounds());desktop.openWindow();try{editor->smokeBrushPreviewPerformance();}catch(const std::exception& e){std::ofstream("build/brush-preview-performance-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--group-timeline-check") {desktop.addChild(editor);desktop.setBounds(manager.bounds());desktop.openWindow();try{editor->smokeGroupTimeline(std::filesystem::u8path(argv[0]).parent_path());}catch(const std::exception& e){std::ofstream("build/group-timeline-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}
    if(argc>1 && std::string(argv[1])=="--large-timeline-performance-check") {desktop.addChild(editor);desktop.setBounds(manager.bounds());desktop.openWindow();try{editor->smokeLargeTimelinePerformance();}catch(const std::exception& e){std::ofstream("build/large-timeline-performance-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--native-window-resize-check") {
      desktop.addChild(editor);desktop.setBounds(manager.bounds());desktop.openWindow();
      try {
        editor->prepareFocusResumeCheck();editor->smokePrepareDockSplitRepaint();manager.dontWaitEvents();
        auto drain=[&]{manager.generateMessages();manager.dispatchMessages();manager.flushRedraw();manager.dispatchMessages();manager.flipAllDisplays();};
        drain();
        const auto hwnd=static_cast<HWND>(window->nativeHandle());RECT original{};
        if(!GetWindowRect(hwnd,&original))throw std::runtime_error("Cannot read native window rectangle");
        std::filesystem::create_directories("build/test-tmp");std::ofstream report("build/test-tmp/native-window-resize.tsv");
        report<<"sample\twindow_call_ms\tdrain_flip_ms\ttotal_ms\tclient_w\tclient_h\n";
        for(int sample=0;sample<16;++sample){
          const auto begin=std::chrono::steady_clock::now();
          if(!SetWindowPos(hwnd,nullptr,0,0,original.right-original.left-(sample%4)*24,original.bottom-original.top-(sample%3)*20,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE))throw std::runtime_error("Native resize failed");
          const auto resized=std::chrono::steady_clock::now();drain();const auto done=std::chrono::steady_clock::now();RECT client{};GetClientRect(hwnd,&client);
          auto ms=[](auto duration){return std::chrono::duration<double,std::milli>(duration).count();};
          report<<sample<<'\t'<<ms(resized-begin)<<'\t'<<ms(done-resized)<<'\t'<<ms(done-begin)<<'\t'<<client.right<<'\t'<<client.bottom<<'\n';
          if(window->surface()->width()!=client.right || window->surface()->height()!=client.bottom)throw std::runtime_error("Native resize surface/client mismatch");
          if(const auto frames=std::getenv("MOONSPRITE_RESIZE_FRAMES")){
            const auto directory=std::filesystem::u8path(frames);std::filesystem::create_directories(directory);
            writeSmokeFrame(window->surface(),directory/(std::to_string(sample)+".bmp"));
          }
        }
        SetWindowPos(hwnd,nullptr,0,0,original.right-original.left,original.bottom-original.top,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);drain();
      }catch(const std::exception& e){std::ofstream("build/native-window-resize-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}
      delete editor;desktop.editor=nullptr;return 0;
    }

    if(argc>1 && std::string(argv[1])=="--ui-geometry-performance-check") {desktop.addChild(editor);desktop.setBounds(manager.bounds());desktop.openWindow();try{editor->smokeDockResizeMigration();}catch(const std::exception& e){std::ofstream("build/ui-geometry-performance-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}
    if(argc>1 && std::string(argv[1])=="--hit-testing-performance-check") {desktop.addChild(editor);desktop.setBounds(manager.bounds());desktop.openWindow();try{editor->smokeHitTestingPerformance();}catch(const std::exception& e){std::ofstream("build/hit-testing-performance-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && (std::string(argv[1])=="--drawing-pan-performance-check" || std::string(argv[1])=="--selection-transform-performance-check")) {desktop.addChild(editor);desktop.setBounds(manager.bounds());desktop.openWindow();try{editor->smokeDrawingPanPerformance();}catch(const std::exception& e){std::ofstream("build/drawing-pan-performance-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && (std::string(argv[1])=="--wheel-performance-check"||std::string(argv[1])=="--interaction-latency-check")) {desktop.addChild(editor);desktop.setBounds(manager.bounds());desktop.openWindow();try{editor->smokeWheelPerformance();}catch(const std::exception& e){std::ofstream("build/wheel-performance-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--modifier-brush-performance-check") {desktop.addChild(editor);desktop.setBounds(manager.bounds());desktop.openWindow();try{editor->smokeModifierBrushPerformance();}catch(const std::exception& e){std::ofstream("build/modifier-brush-performance-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--modifiers-check") {desktop.addChild(editor);desktop.setBounds(manager.bounds());desktop.openWindow();try{editor->smokeModifiers();}catch(const std::exception& e){std::ofstream("native-modifiers-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--sampling-zoom-check") {desktop.addChild(editor);desktop.setBounds(manager.bounds());desktop.openWindow();try{editor->smokeSamplingAndZoom(std::filesystem::u8path(argv[0]).parent_path());}catch(const std::exception& e){std::ofstream("native-sampling-zoom-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--menu-pointer-check") {desktop.addChild(editor);desktop.setBounds(manager.bounds());desktop.openWindow();try{editor->smokeMenuPointerOwnership();}catch(const std::exception& e){std::ofstream("native-menu-pointer-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--selection-cursors-check") {try{editor->smokeSelectionCursors();}catch(const std::exception& e){std::ofstream("native-selection-cursors-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--ants-check") {try{editor->smokeAnts(std::filesystem::u8path(argv[0]).parent_path());}catch(const std::exception& e){std::ofstream("native-ants-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && (std::string(argv[1])=="--layer-context-check"||std::string(argv[1])=="--free-tile-transform-check")) {desktop.addChild(editor);desktop.setBounds(manager.bounds());desktop.openWindow();try{editor->smokeLayerContext(std::string(argv[1])=="--free-tile-transform-check"?std::filesystem::path{}:std::filesystem::u8path(argv[0]).parent_path());}catch(const std::exception& e){std::ofstream("native-smoke-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--layers-check") {editor->smokeLayers(std::filesystem::u8path(argv[0]).parent_path());delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--timeline-gif-drop-check") {desktop.addChild(editor);desktop.setBounds(manager.bounds());desktop.openWindow();manager.dispatchMessages();try{editor->smokeTimelineGifDrop();}catch(const std::exception& e){std::ofstream("native-timeline-gif-drop-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--cel-clipboard-check") {try{editor->smokeCelClipboard();editor->smokeFrameCutAndMergeVisible();editor->smokeFrameContextClipboard();editor->smokeCrossProjectFrameClipboard();editor->smokeMigratedTimelineActions();}catch(const std::exception& e){std::ofstream("native-cel-clipboard-error.txt")<<e.what();delete editor;desktop.editor=nullptr;manager.removeMessageFilter(ui::kSetCursorMessage,&manager);return 1;}delete editor;desktop.editor=nullptr;manager.removeMessageFilter(ui::kSetCursorMessage,&manager);return 0;}

    if(argc>1 && std::string(argv[1])=="--deselect-check") {editor->smokeDeselectPending();delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && (std::string(argv[1])=="--tool-property-shortcuts-check"||std::string(argv[1])=="--selection-mode-shortcuts-check"||std::string(argv[1])=="--view-zoom-shortcuts-check"||std::string(argv[1])=="--palette-shortcuts-check")) {desktop.addChild(editor);desktop.setBounds(manager.bounds());desktop.openWindow();try{editor->smokeShortcutSettings();}catch(const std::exception& e){std::ofstream("native-shortcuts-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}
    if(argc>1 && std::string(argv[1])=="--symmetry-shortcuts-check") {try{editor->smokeSymmetry();}catch(const std::exception& e){std::ofstream("native-symmetry-shortcuts-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}
    if(argc>1 && std::string(argv[1])=="--animation-check") {desktop.addChild(editor);desktop.setBounds(manager.bounds());desktop.openWindow();try{editor->smokeAnimation();}catch(const std::exception& e){std::ofstream("native-animation-error.txt")<<e.what();delete editor;desktop.editor=nullptr;manager.removeMessageFilter(ui::kSetCursorMessage,&manager);return 1;}delete editor;desktop.editor=nullptr;manager.removeMessageFilter(ui::kSetCursorMessage,&manager);return 0;}

    if(argc>1 && std::string(argv[1])=="--performance-ui-check") {try{editor->smokePerformanceUi(std::filesystem::u8path(argv[0]).parent_path().parent_path()/"test-tmp/performance-ui"/std::filesystem::u8path(std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64())));}catch(const std::exception& e){std::ofstream("native-performance-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--skin-resize-check") {editor->smokeSkinResize(std::filesystem::u8path(argv[0]).parent_path());delete editor;desktop.editor=nullptr;return 0;}

    editor->closeRequested=[&]{if(windowState)windowState->persist();desktop.approved=true;desktop.closeWindow(editor);};

    if(windowState)windowState->prepareShow();
    desktop.addChild(editor); desktop.setBounds(manager.bounds());
    if(!automatedLaunch)editor->initializeEmptyWorkspace();
    desktop.openWindow();
    if(windowState)try{windowState->observe();}catch(const std::exception& e){std::fprintf(stderr,"Cannot observe main window; continuing: %s\n",e.what());}

    initializeTouchInput(*editor);

    system->finishLaunching();

    ui::Timer fileLaunchTimer(50,editor);
    if(fileInstance){fileLaunchTimer.Tick.connect([&]{fileInstance->pump([&]{const auto hwnd=static_cast<HWND>(window->nativeHandle());if(IsIconic(hwnd))ShowWindow(hwnd,SW_RESTORE);else ShowWindow(hwnd,SW_SHOW);SetForegroundWindow(hwnd);},[&](const std::vector<std::string>& paths){if(manager.getForegroundWindow()!=&desktop)return false;return dispatchNativeDocumentPaths(*editor,window.get(),paths);},[&](const std::vector<std::string>& paths){if(manager.getForegroundWindow()!=&desktop)return false;return dispatchNativeDocumentPaths(*editor,window.get(),paths,true);});});fileLaunchTimer.start();}

    if(argc>1 && std::string(argv[1])=="--role-hex-check") {try{editor->smokeRoleHex();}catch(const std::exception& e){std::ofstream("native-role-hex-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--sparse-project-io-check") {try{editor->smokeSparseProjectIo(std::filesystem::path("build/sparse-project-io-20261019-owned"));}catch(const std::exception& e){std::ofstream("native-sparse-project-io-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}
    if(argc>1 && std::string(argv[1])=="--script-playback-check") {try{editor->smokeScriptPlayback();}catch(const std::exception& e){std::ofstream("native-script-playback-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--playback-floating-check") {try{editor->smokePlaybackFloating();editor->smokeSelectionEnter();editor->smokeLoopTrack();editor->smokeDeleteRouting();}catch(const std::exception& e){std::ofstream("native-playback-floating-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--palette-rename-trim-check") {try{editor->smokePaletteRenameTrim();}catch(const std::exception& e){std::ofstream("native-palette-rename-trim-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--timeline-density-check") {try{editor->smokeTimelineDensity(std::filesystem::u8path(argv[0]).parent_path());}catch(const std::exception& e){std::ofstream("native-timeline-density-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--timeline-tail-check") {try{editor->smokeTimelineTail();}catch(const std::exception& e){std::ofstream("native-timeline-tail-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--timeline-selection-keyboard-check") {try{editor->smokeTimelineSelectionKeyboard();}catch(const std::exception& e){std::ofstream("native-timeline-selection-keyboard-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--palette-clipboard-check") {try{editor->smokePaletteClipboard();}catch(const std::exception& e){std::ofstream("native-palette-clipboard-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--palette-sync-check") {try{editor->smokePaletteSynchronization();}catch(const std::exception& e){std::ofstream("native-palette-sync-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--toggle-release-check") {try{editor->smokeToggleRelease();}catch(const std::exception& e){std::ofstream("native-toggle-release-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--palette-gradient-check") {try{editor->smokePaletteGradient();}catch(const std::exception& e){std::ofstream("native-palette-gradient-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--cel-content-selection-check") {try{editor->smokeCelContentSelection();}catch(const std::exception& e){std::ofstream("native-cel-content-selection-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--palette-names-check") {try{editor->smokePaletteNames();}catch(const std::exception& e){std::ofstream("native-palette-names-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--palette-sort-check") {try{editor->smokePaletteSort();}catch(const std::exception& e){std::ofstream("native-palette-sort-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--auto-link-logical-scope-check") {try{editor->smokeAutoLinkLogicalScope();}catch(const std::exception& e){std::ofstream("native-auto-link-logical-scope-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--auto-link-keyboard-check") {try{editor->smokeAutoLinkKeyboard();}catch(const std::exception& e){std::ofstream("native-auto-link-keyboard-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--plain-number-check") {try{editor->smokePlainNumberEntry();}catch(const std::exception& e){std::ofstream("native-plain-number-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--multi-document-check"){if(std::wstring(GetCommandLineW()).find(L"--document-frames-only")!=std::wstring::npos){desktop.addChild(editor);desktop.setBounds(manager.bounds());desktop.openWindow();}try{editor->smokeMultiDocument();}catch(const std::exception& e){std::ofstream("native-multi-document-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--modal-components-check") {desktop.addChild(editor);desktop.setBounds(manager.bounds());desktop.openWindow();try{editor->smokeModalComponents();}catch(const std::exception& e){std::ofstream("native-modal-components-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}
    if(argc>1 && std::string(argv[1])=="--universal-brush-ui-check"){desktop.addChild(editor);desktop.setBounds(manager.bounds());desktop.openWindow();try{editor->smokeSmoothBrush();}catch(const std::exception& e){std::ofstream("build/universal-brush-ui-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}
    if(argc>1 && std::string(argv[1])=="--dialog-geometry-check") {try{checkDialogGeometry(font,skin,[&](ui::MouseMessage& message){return manager.onProcessMessage(&message);});}catch(const std::exception& e){std::ofstream("native-dialog-geometry-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}
    if(argc>1 && std::string(argv[1])=="--new-document-check") {try{editor->smokeNewDocument();}catch(const std::exception& e){std::ofstream("native-new-document-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--checkbox-check") {try{editor->smokeCheckboxes(std::filesystem::u8path(argv[0]).parent_path());}catch(const std::exception& e){std::ofstream("native-checkbox-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--switch-check") {try{editor->smokeSwitches(std::filesystem::u8path(argv[0]).parent_path());}catch(const std::exception& e){std::ofstream("native-switch-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--relative-luminance-check") {try{editor->smokeRelativeLuminance();}catch(const std::exception& e){std::ofstream("native-relative-luminance-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--fullscreen-check") {try{editor->smokeFullscreen();}catch(const std::exception& e){std::ofstream("native-fullscreen-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--project-folder-check") {try{editor->smokeProjectFolder();}catch(const std::exception& e){std::ofstream("native-project-folder-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--preview-luminance-check") {try{editor->smokePreviewLuminanceContract();}catch(const std::exception& e){std::ofstream("native-preview-luminance-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--layer-label-width-check") {try{editor->smokeLayerLabelWidth();}catch(const std::exception& e){std::ofstream("native-layer-label-width-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--animation-settings-check") {try{editor->smokeAnimationSettings();}catch(const std::exception& e){std::ofstream("native-animation-settings-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--sheet-open-after-check") {try{editor->smokeSheetOpenAfterExport();}catch(const std::exception& e){std::ofstream("native-sheet-open-after-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--sheet-new-document-check") {try{editor->smokeSheetNewDocument();}catch(const std::exception& e){std::ofstream("native-sheet-new-document-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--sheet-png-auto-check") {try{editor->smokeSpriteSheetAutomatic();}catch(const std::exception& e){std::ofstream("native-sheet-png-auto-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--export-folder-check") {try{editor->smokeExportFolder();}catch(const std::exception& e){std::ofstream("native-export-folder-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--svg-frame-export-check") {try{editor->smokeSvgFrameExport();}catch(const std::exception& e){std::ofstream("native-svg-frame-export-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--palette-reverse-check") {try{editor->smokePaletteReverse();}catch(const std::exception& e){std::ofstream("native-palette-reverse-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--ico-frame-export-check") {try{editor->smokeIcoFrameExport();}catch(const std::exception& e){std::ofstream("native-ico-frame-export-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--bmp-frame-export-check") {try{editor->smokeBmpFrameExport();}catch(const std::exception& e){std::ofstream("native-bmp-frame-export-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--loop-unicode-name-check") {try{editor->smokeLoopUnicodeName();}catch(const std::exception& e){std::ofstream("native-loop-unicode-name-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--gradient-shape-check") {if(_wgetenv(L"MOONSPRITE_GRADIENT_PREVIEW_DAMAGE_CHECK")){desktop.addChild(editor);desktop.setBounds(manager.bounds());desktop.openWindow();}try{editor->smokeGradientShape();}catch(const std::exception& e){std::ofstream("native-gradient-shape-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}
    if(argc>1 && std::string(argv[1])=="--about-check") {try{editor->smokeAbout();}catch(const std::exception& e){std::ofstream("native-about-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}
    if(argc>1 && std::string(argv[1])=="--paste-new-document-check") {try{editor->smokePasteAsNewDocument();}catch(const std::exception& e){std::ofstream("native-paste-new-document-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}
    if(argc>1 && std::string(argv[1])=="--advanced-mode-check") {try{editor->smokeAdvancedMode();}catch(const std::exception& e){std::ofstream("native-advanced-mode-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}
    if(argc>1 && std::string(argv[1])=="--grid-snap-quick-check") {try{editor->smokeGridSnapQuick();}catch(const std::exception& e){std::ofstream("native-grid-snap-quick-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--custom-grid-check") {try{editor->smokeCustomGrid();}catch(const std::exception& e){std::ofstream("native-custom-grid-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--quantization-morph-check") {try{editor->smokeQuantizationMorph();}catch(const std::exception& e){std::ofstream("native-quantization-morph-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--moon-crossfade-check") {try{editor->smokeMoonCrossfade();}catch(const std::exception& e){std::ofstream("native-moon-crossfade-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--metadata-normal-grid-check") {try{editor->smokeMetadataNormalGrid();}catch(const std::exception& e){std::ofstream("native-metadata-normal-grid-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--wheel-blend-square-check") {try{editor->smokeWheelBlendSquare();}catch(const std::exception& e){std::ofstream("native-wheel-blend-square-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--cel-picker-check") {try{editor->smokeCelAndPicker();}catch(const std::exception& e){std::ofstream("native-cel-picker-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--palette-import-check") {try{editor->smokePaletteImport();}catch(const std::exception& e){std::ofstream("native-palette-import-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--palette-library-check") {try{editor->smokePaletteLibrary();}catch(const std::exception& e){std::ofstream("native-palette-library-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--palette-manual-check") {try{editor->smokePaletteManual();}catch(const std::exception& e){std::ofstream("native-palette-manual-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--static-layer-batch-check") {try{editor->smokeStaticLayerBatch();}catch(const std::exception& e){std::ofstream("native-static-layer-batch-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--animation-layer-batch-check") {try{editor->smokeAnimationLayerBatch();}catch(const std::exception& e){std::ofstream("native-animation-layer-batch-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--animation-selection-export-check") {try{editor->smokeAnimationSelectionExport();}catch(const std::exception& e){std::ofstream("native-animation-selection-export-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--webp-export-check") {try{editor->smokeWebpExport();}catch(const std::exception& e){std::ofstream("native-webp-export-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--jpeg-frames-columns-check") {try{editor->smokeJpegFramesAndPaletteColumns();}catch(const std::exception& e){std::ofstream("native-jpeg-frames-columns-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--jpeg-export-check") {try{editor->smokeJpegExport();}catch(const std::exception& e){std::ofstream("native-jpeg-export-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--palette-paths-check") {try{editor->smokePalettePngRecentPaths();}catch(const std::exception& e){std::ofstream("native-palette-paths-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--export-protection-check") {try{editor->smokeExportProtection();}catch(const std::exception& e){std::ofstream("native-export-protection-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--extraction-names-check") {try{editor->smokeExtractionNames();}catch(const std::exception& e){std::ofstream("native-extraction-names-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--export-success-sound-check") {try{editor->smokeExportSuccessSound();}catch(const std::exception& e){std::ofstream("native-export-success-sound-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--append-extraction-count-check") {try{editor->smokeAppendExtractionCount();}catch(const std::exception& e){std::ofstream("native-append-extraction-count-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--custom-export-scales-check") {try{editor->smokeCustomExportScales();}catch(const std::exception& e){std::ofstream("native-custom-export-scales-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--gif-layer-target-check") {try{editor->smokeGifLayerTarget();}catch(const std::exception& e){std::ofstream("native-gif-layer-target-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--duplicate-last-layer-check") {try{editor->smokeDuplicateLayerRows();}catch(const std::exception& e){std::ofstream("native-duplicate-last-layer-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--frame-duration-input-check") {try{editor->smokeFrameDurationInput();}catch(const std::exception& e){std::ofstream("native-frame-duration-input-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--export-format-preference-check") {try{editor->smokeExportFormatPreference();}catch(const std::exception& e){std::ofstream("native-export-format-preference-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--recent-export-directory-check") {try{editor->smokeRecentExportDirectory();}catch(const std::exception& e){std::ofstream("native-recent-export-directory-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--export-memory-check") {try{editor->smokeExportMemory();}catch(const std::exception& e){std::ofstream("native-export-memory-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--layer-export-check") {try{editor->smokeLayerStaticExport();}catch(const std::exception& e){std::ofstream("native-layer-export-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--svg-export-check") {try{editor->smokeSvgExport();}catch(const std::exception& e){std::ofstream("native-svg-export-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--ico-export-check") {try{editor->smokeIcoExport();}catch(const std::exception& e){std::ofstream("native-ico-export-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--bmp-export-check") {try{editor->smokeBmpExport();}catch(const std::exception& e){std::ofstream("native-bmp-export-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--png-auto-export-check") {try{editor->smokePngAutomatic();}catch(const std::exception& e){std::ofstream("native-png-auto-export-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--frame-png-export-check") {try{editor->smokeFramePngExport();}catch(const std::exception& e){std::ofstream("native-frame-png-export-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--migration-batch-check") {try{editor->smokeCurrentMigrationBatch();}catch(const std::exception& e){std::ofstream("native-migration-batch-error.txt")<<e.what();delete editor;desktop.editor=nullptr;manager.removeMessageFilter(ui::kSetCursorMessage,&manager);return 1;}delete editor;desktop.editor=nullptr;manager.removeMessageFilter(ui::kSetCursorMessage,&manager);return 0;}

    if(argc>1 && std::string(argv[1])=="--preview-labels-check") {editor->smokeMergedPreviewLabels(std::filesystem::u8path(argv[0]).parent_path());delete editor;desktop.editor=nullptr;return 0;}

    if(argc>1 && std::string(argv[1])=="--docking-check") {desktop.addChild(editor);desktop.setBounds(manager.bounds());desktop.openWindow();editor->smokeDocking(std::filesystem::u8path(argv[0]).parent_path());delete editor;desktop.editor=nullptr;return 0;}

    ui::set_use_native_cursors(true); manager.refreshCursor();

    if(argc>1&&std::string(argv[1])=="--extension-install-check"){try{Skin icons;for(const auto suffix:{"","-disabled"})icons.assets.patches[std::string("close")+suffix]=importSkinPng(assets/"utility-icons"/(std::string("close")+suffix+".png"),32);checkExtensionInstallDialog(font,skin,icons,editor->display(),editor->bounds(),assets.parent_path()/"extension-install-test-owned");}catch(const std::exception& e){std::ofstream("native-extension-install-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}
    if(argc>1&&std::string(argv[1])=="--extension-menus-check"){try{Skin icons;for(const auto name:{"close","close-disabled"})icons.assets.patches[name]=importSkinPng(assets/"utility-icons"/(std::string(name)+".png"),32);checkExtensionMenus(font,skin,icons,editor,assets.parent_path()/"extension-menus-test-owned");}catch(const std::exception& e){std::ofstream("native-extension-menus-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}
    if(argc>1&&std::string(argv[1])=="--extension-settings-check"){try{Skin icons;for(const auto name:{"close","close-disabled"})icons.assets.patches[name]=importSkinPng(assets/"utility-icons"/(std::string(name)+".png"),32);checkExtensionSettings(font,skin,icons,editor->display(),editor->bounds(),assets.parent_path()/"extension-settings-test-owned");}catch(const std::exception& e){std::ofstream("native-extension-settings-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}
    if(argc>1&&std::string(argv[1])=="--extension-preferences-check"){try{Skin icons;for(const auto name:{"close","close-disabled","delete","delete-disabled"})icons.assets.patches[name]=importSkinPng(assets/"utility-icons"/(std::string(name)+".png"),32);checkExtensionPreferences(font,skin,icons,editor->display(),editor->bounds(),assets.parent_path()/"extension-preferences-test-owned");}catch(const std::exception& e){std::ofstream("native-extension-preferences-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}
    const bool scriptEntryCheck=argc>1&&std::string(argv[1])=="--script-entry-check";
    ui::Timer scriptEntryTimer(80,editor);if(scriptEntryCheck){scriptEntryTimer.Tick.connect([&]{scriptEntryTimer.stop();try{editor->smokeScriptEntry();desktop.approved=true;desktop.closeWindow(editor);}catch(const std::exception& e){std::ofstream("native-script-entry-error.txt")<<e.what();std::exit(1);}});scriptEntryTimer.start();}else if(!usageTesting)editor->initializeScripts();
    if(argc>1&&std::string(argv[1])=="--extension-workspace-check"){try{editor->smokeExtensionWorkspace();}catch(const std::exception& e){std::ofstream("build/extension-workspace-error.txt")<<e.what();delete editor;desktop.editor=nullptr;return 1;}delete editor;desktop.editor=nullptr;return 0;}
    const bool extensionFormCheck=argc>1&&std::string(argv[1])=="--extension-form-check";
    std::unique_ptr<extension::FormWindow> extensionForm;Skin extensionFormIcons;ui::Timer extensionFormTimer(50,editor);
    if(extensionFormCheck){
      auto checkpoint=[](const char* value){std::ofstream("build/extension-form-check-stage.txt")<<value;};checkpoint("begin");
      for(const auto suffix:{"","-disabled"})extensionFormIcons.assets.patches[std::string("close")+suffix]=importSkinPng(assets/"utility-icons"/(std::string("close")+suffix+".png"),32);
      extensionFormIcons.assets.patches["check"]=importSkinPng(assets/"utility-icons"/"check.png",32);
      using namespace winrt::Windows::Data::Json;
      {auto* display=editor->display();const auto count=display->getWindows().size();{auto host=std::make_unique<extension::FormWindow>(font,skin,extensionFormIcons,U"未打开窗口生命周期",nullptr,nullptr);host->setDisplay(display,false);host->setBounds({0,0,440*uiScale,300*uiScale});if(display->getWindows().size()!=count+1)throw std::runtime_error("Unopened form display registration missing");}if(display->getWindows().size()!=count)throw std::runtime_error("Destroyed unopened form retained by display");editor->invalidate();}
      {auto fitted=std::make_unique<extension::FormWindow>(font,skin,extensionFormIcons,U"紧凑表单间距与缩放",nullptr,nullptr);
       fitted->setDisplay(editor->display(),false);const auto screen=editor->display()->bounds();fitted->setBounds({screen.x+20,screen.y+20,360*uiScale,300*uiScale});
       auto view=JsonObject::Parse(LR"({"fitContent":true,"customFooter":true,"padding":2,"contentWidth":220,"nodes":[{"id":"title","type":"heading","label":"标题","compact":true,"gapAfter":2},{"id":"done","type":"button","label":"完成","gapAfter":0}]})");
       fitted->receive(view,0);fitted->pump();auto* done=fitted->controlForCheck(L"done");const auto frame=skin.assets.patches.at("dialog_frame");
       if(done->bounds().x-fitted->bounds().x!=(frame.left+UiSpacing::related)*uiScale||fitted->bounds().x2()-done->bounds().x2()!=(frame.right+UiSpacing::related)*uiScale||fitted->bounds().y2()-done->bounds().y2()!=DialogLayout::footerInset*uiScale)throw std::runtime_error("Fitted form material-relative sides or common footer inset");
       fitted->openWindow();
       done->setProperty(std::make_shared<ui::Property>("test.extension-form-height-only"));
       auto taller=fitted->bounds();taller.h+=12*uiScale;fitted->setBounds(taller);fitted->pump();
       if(!fitted->controlForCheck(L"done")->hasProperty("test.extension-form-height-only"))throw std::runtime_error("Height-only form resize recreated controls");
       auto resized=fitted->bounds();resized.w+=60*uiScale;resized.h+=40*uiScale;fitted->setBounds(resized);fitted->pump();fitted->receive(view,0);fitted->pump();if(fitted->bounds()!=resized)throw std::runtime_error("Fitted form overwrote user resize on model refresh");
       resized.w-=90*uiScale;resized.h-=20*uiScale;fitted->setBounds(resized);fitted->pump();if(fitted->bounds()!=resized)throw std::runtime_error("Fitted form could not shrink after enlargement");
       const auto managerBefore=manager.bounds();const gfx::Rect smallViewport{managerBefore.x+23,managerBefore.y+17,800,600};manager.setBounds(smallViewport);fitted->viewportForCheck(smallViewport);auto centered=fitted->bounds();centered.x=smallViewport.x+(smallViewport.w-centered.w)/2;centered.y=smallViewport.y+(smallViewport.h-centered.h)/2;fitted->setBounds(centered);
       const gfx::Rect largeViewport{smallViewport.x-13,smallViewport.y-9,1200,840};manager.setBounds(largeViewport);fitted->viewportForCheck(largeViewport);const auto maximized=fitted->bounds();if(std::abs(maximized.center().x-largeViewport.center().x)>1||std::abs(maximized.center().y-largeViewport.center().y)>1)throw std::runtime_error("Extension dialog was positioned twice after viewport enlargement");
       manager.setBounds(smallViewport);fitted->viewportForCheck(smallViewport);if(fitted->bounds()!=centered)throw std::runtime_error("Extension dialog did not retain center after viewport restoration");fitted->closeFromHost();manager.setBounds(managerBefore);}

      // Community dialogs opt into a content floor; enlargement must not raise it.
      {auto bounded=std::make_unique<extension::FormWindow>(font,skin,extensionFormIcons,U"社区弹窗最小尺寸",nullptr,nullptr);bounded->setDisplay(editor->display(),false);bounded->setBounds({20,20,400*uiScale,300*uiScale});
       auto view=JsonObject::Parse(LR"({"fitContent":true,"minimumContentSize":true,"customFooter":true,"contentWidth":304,"padding":6,"nodes":[{"id":"title","type":"input","label":"标题","compact":true},{"id":"description","type":"input","label":"简介","compact":true},{"id":"tags","type":"input","label":"标签","compact":true},{"id":"actions","type":"row","compact":true,"align":"end","children":[{"id":"close","type":"button","label":"关闭"},{"id":"publish","type":"button","label":"发布作品"}]}]})");
       bounded->receive(view,0);bounded->pump();const auto floor=bounded->minimumDialogSize(bounded->bounds().w);if(floor.w<=304*uiScale||floor.h<130*uiScale)throw std::runtime_error("Community content minimum omitted material or controls");
       bounded->openWindow();auto enlarged=bounded->bounds();enlarged.w+=100*uiScale;enlarged.h+=100*uiScale;bounded->setBounds(enlarged);bounded->pump();if(bounded->minimumDialogSize(enlarged.w)!=floor)throw std::runtime_error("Community minimum grew with user enlargement");
       auto tiny=bounded->bounds();tiny.w=80*uiScale;tiny.h=40*uiScale;bounded->setBounds(tiny);bounded->pump();if(bounded->bounds().w<floor.w||bounded->bounds().h<floor.h)throw std::runtime_error("Community dialog shrank through its content floor");bounded->closeFromHost();}

      checkpoint("community-center");{
       const auto area=editor->display()->bounds();
       for(int reopen=0;reopen<2;++reopen){auto form=std::make_unique<extension::FormWindow>(font,skin,extensionFormIcons,U"社区居中",nullptr,nullptr);form->setDisplay(editor->display(),false);form->setBounds({area.x+17,area.y+29,360*uiScale,180*uiScale});auto view=JsonObject::Parse(LR"({"centerOnOpen":true,"fitContent":true,"customFooter":true,"padding":2,"contentWidth":176,"nodes":[{"id":"loading","type":"text","compact":true,"label":"加载中…"}]})");form->receive(view,0);form->pump();auto centered=[&]{const auto b=form->bounds();if(b.x!=area.x+(area.w-b.w)/2||b.y!=area.y+(area.h-b.h)/2)throw std::runtime_error("Community form did not center fitted opening");};centered();view.Insert(L"contentWidth",JsonValue::CreateNumberValue(256));form->receive(view,0);form->pump();centered();auto moved=form->bounds();moved.offset(11,9);form->setBounds(moved);form->receive(view,0);form->pump();if(form->bounds()!=moved)throw std::runtime_error("Community model update cancelled user movement");form->closeFromHost();}
      }
      checkpoint("async-start");
      // Async extension dialogs must have the same input barrier as native
      // Aseprite foreground windows, without blocking host response pumping.
      {struct BackgroundProbe final:PixelButton{int input=0;BackgroundProbe(const PixelFont& font,const Skin& skin):PixelButton(font,skin,U"background",[]{}){}bool onProcessMessage(ui::Message* message)override{if(message->type()==ui::kMouseDownMessage||message->type()==ui::kMouseWheelMessage||message->type()==ui::kKeyDownMessage)++input;return PixelButton::onProcessMessage(message);}};
       const auto area=editor->display()->bounds();ui::Window background(ui::Window::WithoutTitleBar);background.setDisplay(editor->display(),false);background.setAutoRemap(false);background.setBounds({area.x2()-140*uiScale,area.y2()-90*uiScale,120*uiScale,60*uiScale});BackgroundProbe probe(font,skin);background.addChild(&probe);probe.setBounds(background.bounds());background.openWindow();
       int sent=0;auto host=std::make_unique<extension::FormWindow>(font,skin,extensionFormIcons,U"异步模态输入检查",[&](JsonObject){++sent;},[]{});host->setDisplay(editor->display(),false);host->setBounds({area.x+20,area.y+20,320*uiScale,260*uiScale});host->receive(JsonObject::Parse(LR"({"nodes":[{"id":"draft","type":"input","label":"标题","value":""},{"id":"description","type":"input","label":"简介","multiline":true,"height":48,"maxLength":1000,"value":"第一行\n第二行"},{"id":"send","type":"button","label":"提交","action":{"type":"send"}}]})"),0);host->pump();host->openWindow();
       if(!host->isForeground()||manager.getForegroundWindow()!=host.get()||manager.isWidgetClickable(&probe)||manager.isWidgetClickable(editor)||!manager.isWidgetClickable(host->controlForCheck(L"draft")))throw std::runtime_error("Async extension dialog has no native modal ownership");
       auto pointer=[&](os::Event::Type type,gfx::Point point){os::Event event;event.setType(type);os::WindowRef nativeWindow;nativeWindow.reset(editor->display()->nativeWindow());event.setWindow(nativeWindow);event.setPosition(point);event.setPointerType(os::PointerType::Mouse);event.setModifiers(os::kKeyNoneModifier);event.setButton(os::Event::LeftButton);event.setWheelDelta({0,1});os::EventQueue::instance()->queueEvent(event);};
       auto click=[&](gfx::Point point){pointer(os::Event::MouseMove,point);pointer(os::Event::MouseDown,point);pointer(os::Event::MouseUp,point);manager.generateMessages();manager.dispatchMessages();};
       checkpoint("background-input");click(probe.bounds().center());pointer(os::Event::MouseWheel,probe.bounds().center());manager.generateMessages();manager.dispatchMessages();
       auto key=new ui::KeyMessage(ui::kKeyDownMessage,ui::kKeyZ,ui::kKeyCtrlModifier,'z',0);key->setRecipient(&manager);key->setDisplay(editor->display());manager.enqueueMessage(key);manager.dispatchMessages();if(probe.input)throw std::runtime_error("Modal extension dialog leaked background click/wheel/key");
       checkpoint("foreground-input");auto entry=dynamic_cast<PixelEntry*>(host->controlForCheck(L"draft"));click(entry->bounds().center());entry->requestFocus();key=new ui::KeyMessage(ui::kKeyDownMessage,ui::kKeyA,ui::kKeyNoneModifier,'a',0);key->setRecipient(&manager);key->setDisplay(editor->display());manager.enqueueMessage(key);manager.dispatchMessages();if(entry->text()!="a")throw std::runtime_error("Modal extension dialog blocked its own text input");
       checkpoint("multiline-input");auto* areaInput=dynamic_cast<PixelTextArea*>(host->controlForCheck(L"description"));auto* grip=dynamic_cast<TextAreaResizeGrip*>(host->controlForCheck(L"description-resize"));if(!areaInput||!grip||areaInput->value()!=U"第一行\n第二行")throw std::runtime_error("Shared multiline input missing or lost newline");areaInput->requestFocus();ui::KeyMessage insert(ui::kKeyDownMessage,ui::kKeyX,ui::kKeyNoneModifier,'x',0);areaInput->sendMessage(&insert);const auto edited=areaInput->value();const auto inputBounds=areaInput->bounds();const auto gripPoint=grip->bounds().center();const auto cursor=host->geometryCursor(gripPoint);if(!cursor||std::string(cursor)!="ns-resize")throw std::runtime_error("Textarea resize pointer missing");
       checkpoint("multiline-drag");ui::MouseMessage press(ui::kMouseDownMessage,ui::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,gripPoint);press.setDisplay(editor->display());grip->sendMessage(&press);ui::MouseMessage drag(ui::kMouseMoveMessage,ui::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,{gripPoint.x,gripPoint.y+24*uiScale});drag.setDisplay(editor->display());grip->sendMessage(&drag);host->pump();if(host->controlForCheck(L"description")!=areaInput||areaInput->value()!=edited||areaInput->bounds().h!=inputBounds.h+24*uiScale)throw std::runtime_error("Textarea drag rebuilt control or lost text/height");ui::MouseMessage release(ui::kMouseUpMessage,ui::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,{gripPoint.x,gripPoint.y+24*uiScale});release.setDisplay(editor->display());grip->sendMessage(&release);auto wider=host->bounds();wider.w+=30*uiScale;host->setBounds(wider);host->pump();if(host->controlForCheck(L"description")!=areaInput||!areaInput->undoLocal()||areaInput->value()!=U"第一行\n第二行")throw std::runtime_error("Multiline resize lost control or local Undo");
       checkpoint("foreground-submit");click(host->controlForCheck(L"send")->bounds().center());host->pump();if(sent!=1)throw std::runtime_error("Modal extension dialog failed async callback pumping");host->closeFromHost();if(host->isForeground()||!manager.isWidgetClickable(&probe))throw std::runtime_error("Async modal close did not restore background ownership");click(probe.bounds().center());if(probe.input==0)throw std::runtime_error("Background stayed blocked after modal close");background.closeWindow(nullptr);}

      checkpoint("compact-notice");{auto compact=std::make_unique<extension::FormWindow>(font,skin,extensionFormIcons,U"发布作品至社区",nullptr,nullptr);compact->setDisplay(editor->display(),false);compact->setBounds({20,20,600*uiScale,400*uiScale});auto view=JsonObject::Parse(LR"({"fitContent":true,"customFooter":true,"minimumContentSize":true,"autoContentWidth":true,"layoutKey":"success","padding":6,"contentWidth":256,"nodes":[{"id":"status","type":"message","label":"已提交，等待审核"},{"id":"actions","type":"row","compact":true,"align":"end","children":[{"id":"close","type":"button","label":"关闭"}]}]})");compact->receive(view,0);compact->pump();if(compact->bounds().w>=240*uiScale||compact->bounds().h>=120*uiScale)throw std::runtime_error("Short community notice kept empty fixed-size space");compact->closeFromHost();}

      {int sent=0;auto switches=std::make_unique<extension::FormWindow>(font,skin,extensionFormIcons,U"开关组件",[&](JsonObject message){if(!message.GetNamedBoolean(L"value"))throw std::runtime_error("Switch callback lost boolean");++sent;},[]{});switches->setDisplay(editor->display(),false);switches->setBounds({0,0,260*uiScale,140*uiScale});switches->receive(JsonObject::Parse(LR"({"nodes":[{"id":"auto-push","type":"toggle","style":"switch","label":"自动推送昨日最佳作品","value":false,"action":{"type":"set-auto-push"}}]})"),0);switches->pump();auto* control=dynamic_cast<PixelSwitch*>(switches->controlForCheck(L"auto-push"));if(!control||control->checked())throw std::runtime_error("Extension toggle did not reuse native switch");control->Click();if(!control->checked())throw std::runtime_error("Native extension switch did not toggle");switches->pump();if(sent!=1)throw std::runtime_error("Native extension switch callback was not delivered");switches->closeFromHost();}
      checkpoint("existing-regressions");auto model=JsonObject::Parse(LR"({"nodes":[{"id":"name","type":"input","label":"名称","value":"initial"},{"id":"scale","type":"number","label":"缩放","value":0,"min":0,"max":4},{"id":"event","type":"select","label":"条件","value":"idle","options":[{"value":"invalid","label":"坏项","description":3},{"value":"idle","label":"空闲","description":"保持空闲"},{"value":"tool","label":"工具","description":"选择工具后显示"}]},{"id":"dependent","type":"text","label":"工具条件","visibleWhen":{"event":"tool"}},{"id":"save","type":"button","label":"保存","action":{"type":"save"}},{"id":"toggle","type":"toggle","label":"显示","value":false,"action":{"type":"toggle"}}]})");
      {auto nodes=model.GetNamedArray(L"nodes");auto save=nodes.GetObjectAt(4);save.Insert(L"tooltip",JsonValue::CreateStringValue(L"保存当前草稿"));auto slot=JsonObject::Parse(LR"({"id":"slot","type":"slot","label":"文件槽位","description":"右键清空当前槽位","contextAction":{"type":"clear"},"children":[]})");slot.GetNamedArray(L"children").Append(save);nodes.SetAt(4,slot);}
      {auto image=JsonObject::Parse(LR"({"id":"preview","type":"image","label":"预览","width":64,"height":32,"src":"data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAIAAAABCAYAAAD0In+KAAAAD0lEQVR4nGP4z8DwHwgbABB5A359Y87XAAAAAElFTkSuQmCC"})");model.GetNamedArray(L"nodes").Append(image);}
      {int actions=0;auto layout=std::make_unique<extension::FormWindow>(font,skin,extensionFormIcons,U"布局检查",[&](JsonObject message){if(message.GetNamedObject(L"values").GetNamedString(L"draft")!=L"retained")throw std::runtime_error("Resize lost form draft");++actions;},[]{});
       layout->setDisplay(editor->display(),false);const auto screen=editor->display()->bounds();layout->setBounds({screen.x+20,screen.y+20,700*uiScale,500*uiScale});
       layout->receive(JsonObject::Parse(LR"({"nodes":[{"id":"draft","type":"input","label":"草稿","value":"initial"},{"id":"row","type":"row","align":"end","children":[{"id":"hidden","type":"button","label":"隐藏","visibleWhen":{"draft":"never"}},{"id":"short","type":"button","label":"确定","action":{}},{"id":"tall","type":"choice","label":"选项","description":"说明","action":{}}]},{"id":"split","type":"split","children":[{"id":"left","type":"button","label":"左"},{"id":"right","type":"button","label":"右"}]},{"id":"toggles","type":"row","children":[{"id":"a","type":"toggle","label":"甲"},{"id":"b","type":"toggle","label":"乙"},{"id":"c","type":"toggle","label":"丙"}]}]})"),0);layout->pump();
       auto* entry=dynamic_cast<PixelEntry*>(layout->controlForCheck(L"draft"));const auto labelBox=layout->labelBoundsForCheck(L"draft");if(labelBox.x!=entry->bounds().x||labelBox.w!=entry->bounds().w||labelBox.y2()+2*uiScale!=entry->bounds().y)throw std::runtime_error("Stacked form field label/control geometry");entry->setText("retained");entry->Change();
       auto* shortButton=dynamic_cast<PixelButton*>(layout->controlForCheck(L"short"));auto* tall=layout->controlForCheck(L"tall");auto* left=layout->controlForCheck(L"left");auto* right=layout->controlForCheck(L"right");
       if(layout->controlForCheck(L"hidden")||shortButton->bounds().y2()!=tall->bounds().y2()||shortButton->bounds().x!=left->bounds().x||right->bounds().w<=left->bounds().w)throw std::runtime_error("Form end alignment/visible allocation/split ratio");
       layout->setBounds({screen.x+30,screen.y+30,360*uiScale,500*uiScale});layout->pump();left=layout->controlForCheck(L"left");right=layout->controlForCheck(L"right");auto* a=layout->controlForCheck(L"a");auto* b=layout->controlForCheck(L"b");if(right->bounds().y<left->bounds().y2()||a->bounds().x!=b->bounds().x||b->bounds().y<a->bounds().y2())throw std::runtime_error("Narrow form split/toggle wrapping");
       auto grouped=JsonObject::Parse(LR"({"nodes":[{"id":"draft","type":"input","label":"草稿","value":"initial"},{"id":"slotGroup","type":"slot","label":"资源槽","description":"两个操作","contextAction":{"type":"clear"},"children":[{"id":"slotOne","type":"button","label":"一个","action":{}},{"id":"slotHidden","type":"button","label":"隐藏","visibleWhen":{"draft":"never"}},{"id":"slotTwo","type":"button","label":"两个","action":{}}]},{"id":"side","type":"sidebar","children":[{"id":"sideTitle","type":"heading","label":"分类"},{"id":"sideOne","type":"choice","label":"甲"},{"id":"sideTwo","type":"choice","label":"乙"},{"id":"sideNote","type":"text","label":"说明"},{"id":"sideThree","type":"choice","label":"丙"}]}]})");
       const std::wstring longCopy=L"Animation während des Gedrückthaltens wiederholen Animation während des Gedrückthaltens wiederholen";for(const auto type:{L"heading",L"text",L"button"}){JsonObject copy;copy.Insert(L"id",JsonValue::CreateStringValue(type));copy.Insert(L"type",JsonValue::CreateStringValue(type));copy.Insert(L"label",JsonValue::CreateStringValue(longCopy));grouped.GetNamedArray(L"nodes").Append(copy);}
       layout->receive(grouped,0);layout->pump();for(const auto id:{L"heading",L"text",L"button"}){const auto visible=layout->visibleCopyForCheck(id);if(visible.empty()||visible.back()!=U'…'||font.measure(visible)>333)throw std::runtime_error("Long form copy ellipsis bounds");}if(layout->tooltipForCheck(L"button")!=winrt::to_string(longCopy))throw std::runtime_error("Long form tooltip lost complete text");auto* slotOne=layout->controlForCheck(L"slotOne");auto* slotTwo=layout->controlForCheck(L"slotTwo");auto* sideOne=layout->controlForCheck(L"sideOne");auto* sideTwo=layout->controlForCheck(L"sideTwo");auto* sideNote=layout->controlForCheck(L"sideNote");
       if(layout->controlForCheck(L"slotHidden")||slotOne->bounds().y!=slotTwo->bounds().y||slotOne->bounds().x2()+2*uiScale!=slotTwo->bounds().x||sideOne->bounds().y!=sideTwo->bounds().y||sideOne->bounds().x2()+2*uiScale!=sideTwo->bounds().x||sideNote)throw std::runtime_error("Slot action/narrow sidebar columns");
       layout->setBounds({screen.x+20,screen.y+20,700*uiScale,500*uiScale});layout->pump();sideOne=layout->controlForCheck(L"sideOne");sideTwo=layout->controlForCheck(L"sideTwo");if(sideTwo->bounds().y<sideOne->bounds().y2()||sideOne->bounds().x!=sideTwo->bounds().x)throw std::runtime_error("Wide sidebar vertical layout");
       layout->setBounds({screen.x+20,screen.y+20,1400*uiScale,500*uiScale});layout->pump();for(const auto id:{L"heading",L"text",L"button"})if(layout->visibleCopyForCheck(id)!=unicodeText(winrt::to_string(longCopy)))throw std::runtime_error("Expanded form did not restore complete copy");
       auto* groupedButton=dynamic_cast<PixelButton*>(layout->controlForCheck(L"slotTwo"));groupedButton->Click();layout->pump();if(actions!=1)throw std::runtime_error("Slot action draft mapping");layout->closeFromHost();}
      {const auto geometryFile=assets.parent_path()/"extension-form-geometry-smoke.json";const auto identity=L"smoke-"+std::to_wstring(GetTickCount64());auto host=std::make_unique<extension::FormWindow>(font,skin,extensionFormIcons,U"位置记忆",nullptr,nullptr);host->setDisplay(editor->display(),false);const auto screen=editor->display()->bounds();host->setBounds({screen.x,screen.y,480*uiScale,300*uiScale});host->configurePromptGeometry(geometryFile,identity);auto prompts=JsonObject::Parse(LR"({"nodes":[{"id":"remember","type":"dialog","label":"记忆","compact":false,"children":[]}]})");host->receive(prompts,0);host->pump();auto* prompt=host->promptForCheck(L"remember");const gfx::Rect remembered{screen.x+35*uiScale,screen.y+45*uiScale,300*uiScale,260*uiScale};prompt->setBounds(remembered);host->pump();host->receive(JsonObject::Parse(LR"({"nodes":[]})"),0);host->pump();host->configurePromptGeometry(geometryFile,identity);host->receive(prompts,0);host->pump();prompt=host->promptForCheck(L"remember");if(!prompt||prompt->bounds()!=remembered||!host->geometryErrorForCheck().empty())throw std::runtime_error("Prompt geometry disk reopen");const gfx::Rect smallArea{screen.x+20,screen.y+30,250*uiScale,190*uiScale};prompt->viewportForCheck(smallArea);if(prompt->bounds().x<smallArea.x||prompt->bounds().y<smallArea.y||prompt->bounds().x2()>smallArea.x2()||prompt->bounds().y2()>smallArea.y2())throw std::runtime_error("Prompt viewport remap/clamp");prompt->viewportForCheck(screen);host->receive(JsonObject::Parse(LR"({"nodes":[]})"),0);host->pump();host->configurePromptGeometry(geometryFile,identity+L"other");host->receive(prompts,0);host->pump();if(host->promptForCheck(L"remember")->bounds()==remembered)throw std::runtime_error("Prompt geometry extension isolation");host->closeFromHost();}
      {auto host=std::make_unique<extension::FormWindow>(font,skin,extensionFormIcons,U"内容高度",nullptr,nullptr);host->setDisplay(editor->display(),false);const auto screen=editor->display()->bounds();host->setBounds({screen.x,screen.y,480*uiScale,300*uiScale});auto model=JsonObject::Parse(LR"({"nodes":[{"id":"fit","type":"dialog","label":"内容","compact":true,"children":[{"id":"field","type":"input","label":"名称","value":"initial"}]}]})");host->receive(model,0);host->pump();auto* prompt=host->promptForCheck(L"fit");if(prompt->bounds().h!=120*uiScale)throw std::runtime_error("Compact prompt minimum content height");if(prompt->bounds().w!=std::min(387*uiScale,screen.w-24*uiScale))throw std::runtime_error("Prompt legacy compact default width");auto box=prompt->bounds();box.h=260*uiScale;prompt->setBounds(box);host->pump();if(prompt->bounds().h!=260*uiScale)throw std::runtime_error("Prompt manual height overwritten");auto children=model.GetNamedArray(L"nodes").GetObjectAt(0).GetNamedArray(L"children");for(int i=0;i<8;++i){JsonObject item;item.Insert(L"id",JsonValue::CreateStringValue(L"extra"+std::to_wstring(i)));item.Insert(L"type",JsonValue::CreateStringValue(L"button"));item.Insert(L"label",JsonValue::CreateStringValue(L"操作"));children.Append(item);}host->receive(model,0);host->pump();prompt=host->promptForCheck(L"fit");if(prompt->bounds().h<=120*uiScale||prompt->bounds().h==260*uiScale)throw std::runtime_error("Compact content key did not reset manual height");children.Clear();host->receive(model,0);host->pump();if(host->promptForCheck(L"fit")->bounds().h!=120*uiScale)throw std::runtime_error("Compact prompt did not shrink after content removal");host->closeFromHost();}
      {auto values=std::make_unique<extension::FormWindow>(font,skin,extensionFormIcons,U"字段转换",nullptr,nullptr);values->setDisplay(editor->display(),false);values->setBounds({0,0,440*uiScale,400*uiScale});values->receive(JsonObject::Parse(LR"({"nodes":[{"id":"number","type":"number","label":"数值","value":"0x20"},{"id":"toggle","type":"toggle","label":"开关","value":"false"},{"id":"disabled","type":"button","label":"禁用","disabled":"yes"},{"id":"strict","type":"text","visibleWhen":{"number":32}},{"id":"submit","type":"button","action":{}}]})"),0);values->pump();auto* number=dynamic_cast<ScriptNumberEntry*>(values->controlForCheck(L"number"));auto* toggle=dynamic_cast<PixelCheckbox*>(values->controlForCheck(L"toggle"));if(!number||number->value()!=32||!toggle||!toggle->active||values->controlForCheck(L"disabled")->isEnabled()||values->renderedForCheck(L"strict"))throw std::runtime_error("Form value coercion/raw condition/disabled display");number->setText("31");number->Change();number->setText("32");number->Change();values->pump();if(!values->renderedForCheck(L"strict"))throw std::runtime_error("Coerced numeric edit condition");auto message=values->stateForCheck().click(L"submit");if(!message||message->GetNamedObject(L"values").GetNamedNumber(L"number")!=32)throw std::runtime_error("Coerced numeric edit submission");values->closeFromHost();}
      {auto bulk=std::make_unique<extension::FormWindow>(font,skin,extensionFormIcons,U"批量表单",nullptr,nullptr);bulk->setDisplay(editor->display(),false);bulk->setBounds({0,0,440*uiScale,400*uiScale});JsonObject model;JsonArray roots;for(int g=0;g<10;++g){JsonObject column;column.Insert(L"id",JsonValue::CreateStringValue(L"group"+std::to_wstring(g)));column.Insert(L"type",JsonValue::CreateStringValue(L"column"));JsonArray children;for(int n=0;n<100;++n){JsonObject node;node.Insert(L"id",JsonValue::CreateStringValue(L"bulk"+std::to_wstring(g*100+n)));node.Insert(L"type",JsonValue::CreateStringValue(L"button"));node.Insert(L"label",JsonValue::CreateStringValue(L"操作"));children.Append(node);}column.Insert(L"children",children);roots.Append(column);}model.Insert(L"nodes",roots);bulk->receive(model,0);bulk->pump();if(!bulk->controlForCheck(L"bulk0")||!bulk->controlForCheck(L"bulk999"))throw std::runtime_error("Bulk form visibility snapshot lost controls");bulk->setBounds({0,0,360*uiScale,300*uiScale});bulk->pump();if(!bulk->controlForCheck(L"bulk999"))throw std::runtime_error("Bulk resize lost last control");bulk->receive(JsonObject::Parse(LR"({"nodes":[]})"),0);bulk->pump();if(bulk->controlForCheck(L"bulk0"))throw std::runtime_error("Bulk model replacement retained stale visibility");bulk->closeFromHost();}
      {auto host=std::make_unique<extension::FormWindow>(font,skin,extensionFormIcons,U"长选项",nullptr,nullptr);host->setDisplay(editor->display(),false);host->setBounds({0,0,360*uiScale,400*uiScale});auto model=JsonObject::Parse(LR"({"nodes":[{"id":"toggle","type":"toggle","label":"placeholder","value":true},{"id":"select","type":"select","label":"选择","value":"first","options":[{"value":"first","label":"placeholder","description":"完整说明"},{"value":"second","label":"短选项"}]}]})");const std::wstring caption=L"Long Unicode option 名称 repeated repeated repeated repeated repeated repeated repeated repeated";auto nodes=model.GetNamedArray(L"nodes");nodes.GetObjectAt(0).Insert(L"label",JsonValue::CreateStringValue(caption));nodes.GetObjectAt(1).GetNamedArray(L"options").GetObjectAt(0).Insert(L"label",JsonValue::CreateStringValue(caption));host->receive(model,0);host->pump();for(const auto id:{L"toggle",L"select"}){auto* button=dynamic_cast<PixelButton*>(host->controlForCheck(id));auto visible=host->visibleCopyForCheck(id);if(!button||button->caption!=unicodeText(winrt::to_string(caption))||visible.empty()||visible.back()!=U'…')throw std::runtime_error("Form option ellipsis changed full caption");}auto* select=dynamic_cast<PixelDropdown*>(host->controlForCheck(L"select"));if(select->optionTooltips.front()!=winrt::to_string(caption+L" — 完整说明"))throw std::runtime_error("Select complete tooltip lost");ui::KeyMessage next(ui::kKeyDownMessage,ui::kKeyDown,ui::kKeyNoneModifier,0,0);select->onProcessMessage(&next);if(select->selectedIndex()!=1||host->stateForCheck().drafts().GetNamedString(L"select")!=L"second"||host->visibleCopyForCheck(L"select")!=U"短选项")throw std::runtime_error("Select keyboard draft/copy stale");host->setBounds({0,0,1800*uiScale,400*uiScale});host->pump();if(host->visibleCopyForCheck(L"toggle")!=unicodeText(winrt::to_string(caption)))throw std::runtime_error("Expanded toggle copy not restored");host->closeFromHost();}
      {for(bool titleClose:{false,true}){int closed=0,sent=0;auto host=std::make_unique<extension::FormWindow>(font,skin,extensionFormIcons,U"用户退出清理",[&](JsonObject){++sent;},[&]{++closed;});host->setDisplay(editor->display(),false);host->setBounds({0,0,440*uiScale,300*uiScale});host->receive(JsonObject::Parse(LR"({"nodes":[{"id":"preview","type":"image","src":"data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAIAAAABCAYAAAD0In+KAAAAD0lEQVR4nGP4z8DwHwgbABB5A359Y87XAAAAAElFTkSuQmCC"}]})"),0);host->pump();host->openWindow();if(!host->imagePendingForCheck())throw std::runtime_error("Close fixture did not start image task");if(titleClose)host->closeWindow(nullptr);else{ui::KeyMessage escape(ui::kKeyDownMessage,ui::kKeyEsc,ui::kKeyNoneModifier,0,0);host->onProcessMessage(&escape);}host->pump();if(closed!=1||sent||host->stateForCheck().active()||host->parent()||host->imagePendingForCheck()||host->imageCountForCheck())throw std::runtime_error("User close retained session/image work");host->closeFromHost();host->closeWindow(nullptr);if(closed!=1)throw std::runtime_error("Form close callback repeated");}}
      {int restarts=0,sent=0;bool fail=false,close=false;extension::FormWindow* current=nullptr;auto host=std::make_unique<extension::FormWindow>(font,skin,extensionFormIcons,U"重试生命周期",[&](JsonObject){++sent;},[]{},[&]{++restarts;if(close){current->closeFromHost();return;}if(fail)throw std::runtime_error("retry fixture failure");current->receive(JsonObject::Parse(LR"({"nodes":[{"id":"recovered","type":"button","label":"已恢复"}]})"),current->stateForCheck().generation());current->pump();});current=host.get();host->setDisplay(editor->display(),false);host->setBounds({0,0,440*uiScale,300*uiScale});host->receive(JsonObject::Parse(LR"({"nodes":[{"id":"draft","type":"input","value":"initial"},{"id":"send","type":"button","label":"发送","action":{}}]})"),0);host->pump();host->stateForCheck().edit(L"draft",JsonValue::CreateStringValue(L"draft"));dynamic_cast<PixelButton*>(host->controlForCheck(L"send"))->Click();host->stateForCheck().loadFailed(L"timeout");host->retryForCheck()->Click();host->retryForCheck()->Click();if(restarts||host->stateForCheck().generation()!=1||host->stateForCheck().drafts().Size()||host->stateForCheck().busy())throw std::runtime_error("Retry callback synchronous or duplicate reset");host->pump();if(restarts!=1||sent||!host->controlForCheck(L"recovered")||!host->stateForCheck().loaded())throw std::runtime_error("Retry stale action/recovery failed");host->receive(JsonObject::Parse(LR"({"nodes":[]})"),0);host->pump();if(!host->controlForCheck(L"recovered"))throw std::runtime_error("Retry accepted previous generation");fail=true;host->retryForCheck()->Click();host->pump();if(restarts!=2||host->stateForCheck().loadError()!=L"retry fixture failure")throw std::runtime_error("Retry exception not recoverable");fail=false;close=true;host->retryForCheck()->Click();host->pump();host->pump();if(restarts!=3||host->stateForCheck().active())throw std::runtime_error("Restart deferred host close failed");}
      {auto host=std::make_unique<extension::FormWindow>(font,skin,extensionFormIcons,U"多行消息",nullptr,nullptr);host->setDisplay(editor->display(),false);host->setBounds({0,0,360*uiScale,400*uiScale});auto model=JsonObject::Parse(LR"({"nodes":[{"id":"message","type":"message","label":"第一行\n\n  保留 空格\r\n最后一行"},{"id":"after","type":"button","label":"后续操作"}]})");host->receive(model,0);host->pump();auto lines=host->messageLinesForCheck(L"message");if(lines!=std::vector<std::u32string>{U"第一行",U"",U"  保留 空格",U"最后一行"})throw std::runtime_error("Form message whitespace/newline loss");const std::wstring tabs=L"A\tB\tC\n\tD\t\tE";model.GetNamedArray(L"nodes").GetObjectAt(0).Insert(L"label",JsonValue::CreateStringValue(tabs));host->receive(model,0);host->pump();lines=host->messageLinesForCheck(L"message");if(lines!=std::vector<std::u32string>{U"A\tB\tC",U"\tD\t\tE"})throw std::runtime_error("Message tabs not preserved");const int stop=font.measure(U" ")*8;if(host->messageWidthForCheck(U"A\tB")!=stop+font.measure(U"B")||host->messageWidthForCheck(U"\t\tB")!=2*stop+font.measure(U"B"))throw std::runtime_error("Message tab stops not aligned");const std::wstring longText(200,L'界');model.GetNamedArray(L"nodes").GetObjectAt(0).Insert(L"label",JsonValue::CreateStringValue(longText));host->receive(model,0);host->pump();lines=host->messageLinesForCheck(L"message");std::u32string joined;for(const auto& line:lines){joined+=line;if(font.measure(line)>333)throw std::runtime_error("Message line exceeds narrow content");}if(joined!=unicodeText(winrt::to_string(longText))||lines.size()<2)throw std::runtime_error("Message wrapping discarded text");const auto narrowCount=lines.size();host->setBounds({0,0,900*uiScale,400*uiScale});host->pump();if(host->messageLinesForCheck(L"message").size()>=narrowCount)throw std::runtime_error("Message did not reflow on resize");host->closeFromHost();}
      {auto host=std::make_unique<extension::FormWindow>(font,skin,extensionFormIcons,U"选项身份",nullptr,nullptr);host->setDisplay(editor->display(),false);host->setBounds({0,0,440*uiScale,400*uiScale});auto model=JsonObject::Parse(LR"({"nodes":[{"id":"numeric","type":"select","value":32,"options":[{"value":"other","label":"回退"},{"value":"32","label":"首项"},{"value":"32","label":"重复项"}]},{"id":"boolean","type":"select","value":true,"options":[{"value":"false","label":"否"},{"value":"true","label":"是"}]},{"id":"empty","type":"select","value":"保留未匹配值","options":[]},{"id":"missing","type":"select","value":"unknown","options":[{"value":"fallback","label":"默认项"}]}]})");host->receive(model,0);host->pump();auto* number=dynamic_cast<PixelDropdown*>(host->controlForCheck(L"numeric"));auto* boolean=dynamic_cast<PixelDropdown*>(host->controlForCheck(L"boolean"));auto* empty=dynamic_cast<PixelDropdown*>(host->controlForCheck(L"empty"));auto* missing=dynamic_cast<PixelDropdown*>(host->controlForCheck(L"missing"));if(!host->selectMarkedForCheck(L"numeric",1)||!host->selectMarkedForCheck(L"numeric",2)||host->selectMarkedForCheck(L"missing",0)||number->selectedIndex()!=1||number->caption!=U"首项"||boolean->selectedIndex()!=1||empty->caption!=U"保留未匹配值"||missing->caption!=U"默认项"||host->stateForCheck().drafts().Size())throw std::runtime_error("Select coercion/first duplicate/empty/fallback mutated draft");ui::KeyMessage down(ui::kKeyDownMessage,ui::kKeyDown,ui::kKeyNoneModifier,0,0);number->onProcessMessage(&down);if(number->selectedIndex()!=1||number->caption!=U"首项"||host->stateForCheck().drafts().GetNamedString(L"numeric")!=L"32")throw std::runtime_error("Duplicate keyboard selection did not retain first label");boolean->setEnabled(false);boolean->onProcessMessage(&down);if(host->stateForCheck().drafts().HasKey(L"boolean"))throw std::runtime_error("Disabled select keyboard edited draft");host->closeFromHost();}
      { // Exercise the production chooser -> worker -> incremental JSON -> send path.
        const auto directory=std::filesystem::path("build")/("form-import-ui-"+std::to_string(GetCurrentProcessId()));std::filesystem::create_directories(directory);const auto path=std::filesystem::absolute(directory/"sample.png");
        std::vector<std::uint8_t> expected(65539);for(std::size_t i=0;i<expected.size();++i)expected[i]=std::uint8_t(i*7);{std::ofstream out(path,std::ios::binary);out.write(reinterpret_cast<const char*>(expected.data()),expected.size());if(!out)throw std::runtime_error("Import UI fixture write failed");}
        int sent=0;JsonObject received;auto host=std::make_unique<extension::FormWindow>(font,skin,extensionFormIcons,U"后台导入",[&](JsonObject message){++sent;received=message;},[]{});host->setDisplay(editor->display(),false);host->setBounds({0,0,440*uiScale,300*uiScale});
        auto model=JsonObject::Parse(LR"({"nodes":[{"id":"file","type":"file","label":"导入","action":{"type":"upload"}},{"id":"draft","type":"input","value":"original"}]})");host->receive(model,0);host->pump();host->openWindow();host->choosePaths=[&](const JsonObject&)->std::optional<std::vector<std::filesystem::path>>{return std::vector<std::filesystem::path>{path};};
        auto click=[&]{auto* button=dynamic_cast<PixelButton*>(host->controlForCheck(L"file"));if(!button)throw std::runtime_error("Import UI button missing");button->Click();};click();if(!host->stateForCheck().busy()||sent)throw std::runtime_error("Import button read/sent synchronously");
        int pumps=0;const auto limit=std::chrono::steady_clock::now()+std::chrono::seconds(10);while(!sent&&std::chrono::steady_clock::now()<limit){host->pump();++pumps;if(pumps==2){model.Insert(L"status",JsonValue::CreateStringValue(L"pushed while reading"));host->receive(model,0);host->setBounds({0,0,460*uiScale,320*uiScale});}ui::Manager::getDefault()->dispatchMessages();std::this_thread::yield();}
        if(sent!=1||pumps<16||!host->stateForCheck().busy()||received.GetNamedString(L"type")!=L"upload")throw std::runtime_error("Import window did not yield/send once");auto files=received.GetNamedArray(L"files");auto file=files.GetObjectAt(0);auto bytes=file.GetNamedArray(L"bytes");if(files.Size()!=1||file.GetNamedString(L"name")!=L"sample.png"||file.GetNamedString(L"mime")!=L"image/png"||bytes.Size()!=expected.size())throw std::runtime_error("Import window metadata/length mismatch");for(std::uint32_t i=0;i<bytes.Size();++i)if(bytes.GetNumberAt(i)!=expected[i])throw std::runtime_error("Import window byte mismatch");
        JsonObject result;result.Insert(L"requestId",received.GetNamedValue(L"requestId"));model.Insert(L"result",result);host->receive(model,0);host->pump();if(host->stateForCheck().busy())throw std::runtime_error("Import reply did not unlock");
        for(int transition=0;transition<6;++transition){
          model.Remove(L"result");host->receive(model,host->stateForCheck().generation());host->pump();click();
          const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(5);while(!host->encodingImportForCheck()&&std::chrono::steady_clock::now()<end){host->pump();std::this_thread::yield();}
          if(!host->encodingImportForCheck()||sent!=1)throw std::runtime_error("Import encoding transition fixture missing");
          if(transition==0){host->stateForCheck().loadFailed(L"retry during encoding");host->retryForCheck()->Click();host->receive(model,host->stateForCheck().generation());}
          else if(transition==1){host->receive(JsonObject::Parse(LR"({"nodes":[{"id":"file","type":"file","disabled":true}]})"),host->stateForCheck().generation());}
          else if(transition==2){host->receive(JsonObject::Parse(LR"({"nodes":[]})"),host->stateForCheck().generation());}
          else if(transition==3){host->receive(JsonObject::Parse(LR"({"nodes":[{"id":"file","type":"button"}]})"),host->stateForCheck().generation());}
          else if(transition==4){host->receive(JsonObject::Parse(LR"({"nodes":[{"id":"flag","type":"select","value":"hide"},{"id":"file","type":"file","visibleWhen":{"flag":"show"}}]})"),host->stateForCheck().generation());}
          else host->closeFromHost();
          host->pump();if(host->encodingImportForCheck()||host->stateForCheck().busy())throw std::runtime_error("Invalid import target not cancelled in first pump");
          for(int i=0;i<64;++i)host->pump();
          if(sent!=1||host->stateForCheck().busy()||host->encodingImportForCheck())throw std::runtime_error("Encoding cancel/disabled/removed control leaked send or busy");
          if(transition<5){host->receive(model,host->stateForCheck().generation());host->pump();auto* ready=host->controlForCheck(L"file");if(!ready||!ready->isEnabled())throw std::runtime_error("Import transition did not restore enabled control");}
        }
        if(host->stateForCheck().active()||host->parent())throw std::runtime_error("Encoding close did not unregister window");
      }
      { // Real FormWindow response -> chunked decode -> chooser -> background writer.
       const auto target=assets.parent_path()/("extension-export-owned-"+std::to_string(GetTickCount64())+".bin");
       for(int outcome=0;outcome<5;++outcome){auto host=std::make_unique<extension::FormWindow>(font,skin,extensionFormIcons,U"后台导出",nullptr,nullptr);host->setDisplay(editor->display(),false);host->setBounds({0,0,440*uiScale,300*uiScale});auto model=JsonObject::Parse(LR"({"nodes":[{"id":"export","type":"button","label":"导出"}]})");host->receive(model,0);host->pump();auto request=*host->stateForCheck().click(L"export");JsonObject file;file.Insert(L"name",JsonValue::CreateStringValue(L"result.bin"));JsonArray bytes;for(int i=0;i<65539;++i)bytes.Append(JsonValue::CreateNumberValue(i%256));file.Insert(L"bytes",bytes);JsonObject result;result.Insert(L"requestId",request.GetNamedValue(L"requestId"));result.Insert(L"file",file);model.Insert(L"result",result);
        int choices=0;auto entered=std::make_shared<std::promise<void>>();auto started=entered->get_future();auto release=std::make_shared<std::promise<void>>();auto gate=release->get_future().share();struct Release{std::shared_ptr<std::promise<void>> value;~Release(){value->set_value();}}releaseOnExit{release};
        host->chooseSavePath=[&](const auto& output)->std::optional<std::filesystem::path>{++choices;if(output.bytes.size()!=65539||output.bytes[65538]!=2)throw std::runtime_error("Window export bytes mismatch");if(outcome==1)return {};return target;};
        host->writeFile=[entered,gate,outcome](const auto& path,const auto& data){entered->set_value();gate.wait();if(outcome==2)throw std::runtime_error("export disk failure");writeBinaryFileAtomic(path,data);};
        host->receive(model,0);if(choices||!host->stateForCheck().busy())throw std::runtime_error("Export work ran in receive");host->pump();if(choices||!host->stateForCheck().busy())throw std::runtime_error("Export decoding did not yield");const auto deadline=GetTickCount64()+8000;while(!choices&&GetTickCount64()<deadline)host->pump();if(choices!=1)throw std::runtime_error("Export chooser not reached once");
        if(outcome==1){if(host->stateForCheck().busy()||host->stateForCheck().view().GetNamedString(L"status")!=L"已取消导出")throw std::runtime_error("Export cancel state");host->closeFromHost();continue;}
        if(started.wait_for(std::chrono::seconds(5))!=std::future_status::ready)throw std::runtime_error("Window writer not started");for(int i=0;i<100;++i)host->pump();if(!host->stateForCheck().busy())throw std::runtime_error("Export unlocked while worker blocked");
        if(outcome==3){host->retryForCheck()->Click();host->receive(JsonObject::Parse(LR"({"nodes":[],"status":"new generation"})"),1);}else if(outcome==4)host->closeFromHost();
        release->set_value();releaseOnExit.value=std::make_shared<std::promise<void>>();
        if(outcome<3){while(host->stateForCheck().busy()&&GetTickCount64()<deadline){host->pump();Sleep(1);}const auto status=outcome==2?L"export disk failure":L"文件已导出";if(host->stateForCheck().busy()||host->stateForCheck().view().GetNamedString(L"status")!=status)throw std::runtime_error("Window export completion state");host->receive(model,0);host->pump();if(choices!=1)throw std::runtime_error("Window export replay");}
        else{for(int i=0;i<10;++i)host->pump();if(host->stateForCheck().busy()||(outcome==3&&host->stateForCheck().view().GetNamedString(L"status")!=L"new generation"))throw std::runtime_error("Export stale completion changed session");}
        host->closeFromHost();
       }
       auto emptyTarget=target;emptyTarget+=L".empty";auto barrier=extension::startFormFileWrite(emptyTarget,{});barrier.get();if(std::filesystem::file_size(target)!=65539)throw std::runtime_error("Closed export did not persist accepted bytes");
      }
      extensionForm=std::make_unique<extension::FormWindow>(font,skin,extensionFormIcons,U"扩展表单",[&,model](JsonObject message)mutable{if(!message.HasKey(L"promptCheck")&&message.GetNamedObject(L"values").GetNamedString(L"name")!=L"native draft")throw std::runtime_error("Native form draft lost");if(message.HasKey(L"promptCheck")){if(message.GetNamedObject(L"values").GetNamedString(L"promptValue")!=L"prompt draft")throw std::runtime_error("Prompt shared draft lost");}JsonObject result;result.Insert(L"requestId",message.GetNamedValue(L"requestId"));model.Insert(L"result",result);extensionForm->receive(model,0);},[]{});
      extensionForm->setDisplay(editor->display(),false);const auto area=editor->display()->bounds();extensionForm->setBounds({area.x+40,area.y+40,480*uiScale,300*uiScale});extensionForm->receive(model,0);extensionForm->pump();extensionForm->openWindow();
      {auto closing=std::make_unique<extension::FormWindow>(font,skin,extensionFormIcons,U"拖动关闭",nullptr,nullptr);closing->setDisplay(editor->display(),false);closing->setBounds(extensionForm->bounds());closing->receive(JsonObject::Parse(LR"({"nodes":[{"id":"closingPrompt","type":"dialog","compact":true,"children":[{"id":"n","type":"number","label":"数值","value":1}]}]})"),0);closing->pump();auto* prompt=closing->promptForCheck(L"closingPrompt");if(!prompt)throw std::runtime_error("closing prompt absent");auto* label=prompt->labelForCheck(L"n");if(!label)throw std::runtime_error("closing label absent");ui::MouseMessage press(ui::kMouseDownMessage,ui::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,label->bounds().center());press.setDisplay(prompt->display());press.setRecipient(label);label->sendMessage(&press);if(!label->hasCapture())throw std::runtime_error("Closing prompt scrub missing capture");closing->closeFromHost();if(ui::Manager::getDefault()->getCapture()||closing->stateForCheck().active()||closing->promptForCheck(L"closingPrompt"))throw std::runtime_error("Host close leaked scrub capture/prompt");}
      extensionFormTimer.Tick.connect([&,phase=0]()mutable{try{
        extensionForm->pump();if(phase==0){auto* entry=dynamic_cast<PixelEntry*>(extensionForm->controlForCheck(L"name"));auto* save=dynamic_cast<PixelButton*>(extensionForm->controlForCheck(L"save"));if(!entry||!save||!entry->isVisible())throw std::runtime_error("Native form widgets missing");auto* select=dynamic_cast<PixelDropdown*>(extensionForm->controlForCheck(L"event"));if(!select||select->optionTooltips!=std::vector<std::string>{winrt::to_string(L"空闲 — 保持空闲"),winrt::to_string(L"工具 — 选择工具后显示")}||!select->markSelectedOption)throw std::runtime_error("Form option filter/hints");if(!select->isEnabled())throw std::runtime_error("Dropdown disabled before popup");auto popupState=select->popupStateChanged;bool checkedPopup=false,clickedPopup=false;select->popupStateChanged=[&](bool open){popupState(open);if(open){auto pushed=extensionForm->stateForCheck().view();extensionForm->receive(pushed,0);extensionForm->pump();if(extensionForm->controlForCheck(L"event")!=select)throw std::runtime_error("Open dropdown destroyed by pushed model");extensionForm->openSelectForCheck(L"event");checkedPopup=true;}};ui::Timer popupCheck(30,select);popupCheck.Tick.connect([&]{popupCheck.stop();auto* top=ui::Manager::getDefault()->getTopWindow();if(top&&top!=extensionForm.get()){auto findItem=[&](auto&& self,ui::Widget* widget)->PixelMenuItem*{if(auto* item=dynamic_cast<PixelMenuItem*>(widget))return item;for(auto* child:widget->children())if(auto* item=self(self,child))return item;return nullptr;};if(auto* item=findItem(findItem,top)){if(!item->checked||!item->checked())throw std::runtime_error("Form actual popup first option mark");item->Click();clickedPopup=true;}top->closeWindow(nullptr);}});extensionFormTimer.stop();popupCheck.start();extensionForm->openSelectForCheck(L"event");popupCheck.stop();extensionFormTimer.start();if(!checkedPopup||!clickedPopup||extensionForm->stateForCheck().drafts().GetNamedString(L"event")!=L"idle")throw std::runtime_error("Form actual popup click/lifecycle absent");extensionForm->pump();select=dynamic_cast<PixelDropdown*>(extensionForm->controlForCheck(L"event"));ui::KeyMessage down(ui::kKeyDownMessage,ui::kKeyDown,ui::kKeyNoneModifier,0,0);select->onProcessMessage(&down);extensionForm->pump();if(!extensionForm->renderedForCheck(L"dependent")||extensionForm->stateForCheck().drafts().GetNamedString(L"event")!=L"tool")throw std::runtime_error("Form select action mapping");entry=dynamic_cast<PixelEntry*>(extensionForm->controlForCheck(L"name"));save=dynamic_cast<PixelButton*>(extensionForm->controlForCheck(L"save"));{auto* number=dynamic_cast<ScriptNumberEntry*>(extensionForm->controlForCheck(L"scale"));auto* label=extensionForm->labelForCheck(L"scale");if(!number||!label)throw std::runtime_error("Numeric scrub label missing");if(std::string(extension::FormWindow::controlCursor(label))!="ew-resize")throw std::runtime_error("Numeric label legacy cursor missing");const auto start=label->bounds().center();auto mouse=[&](ui::MessageType type,int dx,ui::KeyModifiers modifiers){ui::MouseMessage message(type,ui::PointerType::Mouse,ui::kButtonLeft,modifiers,{start.x+dx*uiScale,start.y});message.setDisplay(extensionForm->display());message.setRecipient(label);label->sendMessage(&message);};mouse(ui::kMouseDownMessage,0,ui::kKeyNoneModifier);mouse(ui::kMouseMoveMessage,1,ui::kKeyNoneModifier);if(number->value()!=1||extensionForm->stateForCheck().drafts().GetNamedNumber(L"scale")!=1)throw std::runtime_error("Numeric label scrub draft");auto pushed=extensionForm->stateForCheck().view();extensionForm->receive(pushed,0);extensionForm->pump();if(extensionForm->controlForCheck(L"scale")!=number)throw std::runtime_error("Numeric scrub destroyed during capture");mouse(ui::kMouseMoveMessage,2,ui::kKeyShiftModifier);if(number->value()!=4)throw std::runtime_error("Numeric label scrub Shift clamp");mouse(ui::kMouseMoveMessage,1,ui::kKeyShiftModifier);if(number->value()!=0)throw std::runtime_error("Numeric label scrub minimum");mouse(ui::kMouseUpMessage,1,ui::kKeyNoneModifier);extensionForm->pump();label=extensionForm->labelForCheck(L"scale");number=dynamic_cast<ScriptNumberEntry*>(extensionForm->controlForCheck(L"scale"));number->setEnabled(false);if(extension::FormWindow::controlCursor(label))throw std::runtime_error("Disabled label retained scrub cursor");mouse(ui::kMouseDownMessage,0,ui::kKeyNoneModifier);if(label->hasCapture())throw std::runtime_error("Disabled numeric label captured input");number->setEnabled(true);mouse(ui::kMouseDownMessage,0,ui::kKeyNoneModifier);if(!label->hasCapture())throw std::runtime_error("Scrub capture restart failed");label->releaseMouse();const auto lostValue=number->value();mouse(ui::kMouseMoveMessage,2,ui::kKeyNoneModifier);if(number->value()!=lostValue)throw std::runtime_error("Lost capture continued numeric scrub");mouse(ui::kMouseDownMessage,0,ui::kKeyNoneModifier);{auto independent=std::make_unique<extension::FormWindow>(font,skin,extensionFormIcons,U"独立表单",nullptr,nullptr);independent->setDisplay(editor->display(),false);independent->setBounds(extensionForm->bounds());independent->receive(JsonObject::Parse(LR"({"nodes":[{"id":"independent","type":"button","label":"独立"}]})"),0);independent->pump();if(!independent->controlForCheck(L"independent"))throw std::runtime_error("Other form scrub blocked independent host");independent->closeFromHost();if(!label->hasCapture())throw std::runtime_error("Independent close released other form capture");}mouse(ui::kMouseUpMessage,0,ui::kKeyNoneModifier);}entry=dynamic_cast<PixelEntry*>(extensionForm->controlForCheck(L"name"));save=dynamic_cast<PixelButton*>(extensionForm->controlForCheck(L"save"));entry->requestFocus();entry->setText(std::string(63,'a'));entry->deselectText();entry->setCaretPos(entry->lastCaretPos());ui::KeyMessage emoji(ui::kKeyDownMessage,ui::kKeyNil,ui::kKeyNoneModifier,0x1f600,0);entry->onProcessMessage(&emoji);if(entry->text()!=std::string(63,'a'))throw std::runtime_error("Form UTF16 maxlength split supplementary character");ui::KeyMessage letter(ui::kKeyDownMessage,ui::kKeyA,ui::kKeyNoneModifier,'b',0);entry->onProcessMessage(&letter);entry->onProcessMessage(&letter);if(entry->text()!=std::string(63,'a')+"b")throw std::runtime_error("Form text maxlength keyboard boundary");entry->selectText(0,2);entry->onProcessMessage(&letter);if(entry->text().size()!=63||entry->text().front()!='b')throw std::runtime_error("Form maxlength selection replacement");entry->setText("native draft");entry->Change();save->Click();if(!extensionForm->stateForCheck().busy()||save->isEnabled())throw std::runtime_error("Native form busy gating");++phase;return;}
        if(phase==1){extensionForm->pump();if(extensionForm->tooltipForCheck(L"save")!=winrt::to_string(L"保存 — 保存当前草稿"))throw std::runtime_error("Native form tooltip missing");auto* entry=dynamic_cast<PixelEntry*>(extensionForm->controlForCheck(L"name"));entry->setText("native draft");entry->Change();auto* save=extensionForm->controlForCheck(L"save");ui::MouseMessage context(ui::kMouseDownMessage,ui::PointerType::Mouse,ui::kButtonRight,ui::kKeyNoneModifier,save->bounds().center());context.setDisplay(extensionForm->display());context.setRecipient(save);context.setFromFilter(true);if(!extensionForm->onProcessMessage(&context)||!extensionForm->stateForCheck().busy()||extensionForm->stateForCheck().drafts().Size())throw std::runtime_error("Native form context draft/busy");if(extensionForm->onProcessMessage(&context))throw std::runtime_error("Native form context ignored busy");++phase;return;}
        if(phase==2){extensionForm->pump();if(extensionForm->imageCountForCheck()!=1)throw std::runtime_error("Native form image cache missing");if(extensionForm->stateForCheck().busy()||extensionForm->stateForCheck().drafts().Size())throw std::runtime_error("Native form matched response");writeSmokeFrame(extensionForm->display()->nativeSurface().get(),assets.parent_path()/"extension-form-smoke.bmp");auto promptModel=JsonObject::Parse(LR"({"nodes":[{"id":"prompt","type":"dialog","label":"选择条件","compact":true,"action":{"promptCheck":true,"type":"cancel"},"children":[{"id":"promptValue","type":"input","label":"条件","value":"initial"},{"id":"liveText","type":"text","label":"草稿已更新","visibleWhen":{"promptValue":"prompt draft"}},{"id":"divider","type":"separator"},{"id":"confirm","type":"choice","label":"确定","description":"提交当前条件","selected":true,"action":{"promptCheck":true,"type":"confirm"}}]}]})");extensionForm->receive(promptModel,0);extensionForm->pump();++phase;return;}
        if(phase==3){auto* prompt=extensionForm->promptForCheck(L"prompt");if(!prompt||!prompt->isVisible())throw std::runtime_error("Native prompt missing");auto* entry=dynamic_cast<PixelEntry*>(prompt->controlForCheck(L"promptValue"));auto* confirm=dynamic_cast<PixelButton*>(prompt->controlForCheck(L"confirm"));if(!entry||!confirm||prompt->tooltipForCheck(L"confirm")!=winrt::to_string(L"确定 — 提交当前条件")||!prompt->renderedForCheck(L"divider")||!confirm->active)throw std::runtime_error("Native prompt content missing");ui::MouseMessage blockedWheel(ui::kMouseWheelMessage,ui::PointerType::Mouse,ui::kButtonNone,ui::kKeyNoneModifier,extensionForm->bounds().center(),{0,1});blockedWheel.setRecipient(extensionForm.get());blockedWheel.setDisplay(extensionForm->display());blockedWheel.setFromFilter(true);if(!extensionForm->onProcessMessage(&blockedWheel))throw std::runtime_error("Prompt parent wheel leaked");ui::KeyMessage blockedKey(ui::kKeyDownMessage,ui::kKeyEnter,ui::kKeyNoneModifier,0,0);blockedKey.setRecipient(extensionForm.get());blockedKey.setFromFilter(true);if(!extensionForm->onProcessMessage(&blockedKey))throw std::runtime_error("Prompt parent keyboard leaked");entry->requestFocus();auto current=extensionForm->stateForCheck().view();extensionForm->receive(current,0);extensionForm->pump();prompt=extensionForm->promptForCheck(L"prompt");entry=dynamic_cast<PixelEntry*>(prompt->controlForCheck(L"promptValue"));confirm=dynamic_cast<PixelButton*>(prompt->controlForCheck(L"confirm"));if(ui::Manager::getDefault()->getFocus()!=entry)throw std::runtime_error("Prompt model rebuild lost focus");entry->setText("prompt draft");entry->Change();entry->selectText(2,6);extensionForm->pump();prompt=extensionForm->promptForCheck(L"prompt");entry=dynamic_cast<PixelEntry*>(prompt->controlForCheck(L"promptValue"));confirm=dynamic_cast<PixelButton*>(prompt->controlForCheck(L"confirm"));if(!prompt->renderedForCheck(L"liveText")||ui::Manager::getDefault()->getFocus()!=entry||entry->selectedText()!="ompt")throw std::runtime_error("Live text condition/caret failed");entry->setText("ordinary draft");entry->Change();extensionForm->pump();prompt=extensionForm->promptForCheck(L"prompt");entry=dynamic_cast<PixelEntry*>(prompt->controlForCheck(L"promptValue"));if(prompt->renderedForCheck(L"liveText"))throw std::runtime_error("Live text condition not hidden");auto* stable=entry;entry->setText("ordinary draft2");entry->Change();extensionForm->pump();if(prompt->controlForCheck(L"promptValue")!=stable)throw std::runtime_error("Unrelated typing rebuilt widgets");entry->setText("prompt draft");entry->Change();extensionForm->pump();prompt=extensionForm->promptForCheck(L"prompt");confirm=dynamic_cast<PixelButton*>(prompt->controlForCheck(L"confirm"));writeSmokeFrame(prompt->display()->nativeSurface().get(),assets.parent_path()/"extension-form-prompt-smoke.bmp");confirm->Click();if(!extensionForm->stateForCheck().busy()||confirm->isEnabled())throw std::runtime_error("Prompt shared busy missing");++phase;return;}
        if(phase==4){extensionForm->pump();if(extensionForm->promptForCheck(L"prompt")||extensionForm->stateForCheck().busy())throw std::runtime_error("Native prompt response removal");auto promptModel=JsonObject::Parse(LR"({"nodes":[{"id":"prompt","type":"dialog","label":"取消条件","compact":true,"action":{"promptCheck":true,"type":"cancel"},"children":[{"id":"promptValue","type":"input","label":"条件","value":"prompt draft"}]}]})");extensionForm->receive(promptModel,0);extensionForm->pump();++phase;return;}
        if(phase==5){auto* prompt=extensionForm->promptForCheck(L"prompt");auto* entry=dynamic_cast<PixelEntry*>(prompt->controlForCheck(L"promptValue"));entry->setText("prompt draft");entry->Change();prompt->closeWindow(nullptr);if(!extensionForm->stateForCheck().busy()||!prompt->parent())throw std::runtime_error("Prompt close bypassed cancel action");++phase;return;}
        if(phase==6){extensionForm->pump();if(extensionForm->promptForCheck(L"prompt")||extensionForm->stateForCheck().busy())throw std::runtime_error("Prompt cancel response removal");auto nested=JsonObject::Parse(LR"({"nodes":[{"id":"outer","type":"dialog","label":"外层","children":[{"id":"inner","type":"dialog","label":"内层","compact":true,"children":[{"id":"nestedValue","type":"input","label":"名称","value":"nested"}]}]}]})");extensionForm->receive(nested,0);extensionForm->pump();++phase;return;}
        if(phase==7){auto* outer=extensionForm->promptForCheck(L"outer");auto* inner=outer?outer->promptForCheck(L"inner"):nullptr;if(!inner||!inner->isVisible()||!inner->controlForCheck(L"nestedValue"))throw std::runtime_error("Recursive native prompt missing");ui::KeyMessage blocked(ui::kKeyDownMessage,ui::kKeyEnter,ui::kKeyNoneModifier,0,0);blocked.setRecipient(outer);blocked.setFromFilter(true);if(!extensionForm->onProcessMessage(&blocked)||ui::Manager::getDefault()->getFocus()!=inner->controlForCheck(L"nestedValue"))throw std::runtime_error("Nested prompt focus/input barrier");auto large=JsonObject::Parse(LR"({"nodes":[{"id":"large","type":"image","width":64,"height":64,"src":"data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAABAAAAAQACAYAAAB/HSuDAAAWDElEQVR42u3YMQ0AAAjAsPk3DQZQQHrUwM41NQAAAMBviQAAAAAGAAAAAGAAAAAAAAYAAAAAYAAAAAAABgAAAABgAAAAAAAGAAAAAGAAAAAAgAEAAAAAGAAAAACAAQAAAAAYAAAAAIABAAAAABgAAAAAgAEAAAAAGAAAAABgAAAAAAAGAAAAAGAAAAAAAAYAAAAAYAAAAAAABgAAAABgAAAAAAAGAAAAABgAIgAAAIABAAAAABgAAAAAgAEAAAAAGAAAAACAAQAAAAAYAAAAAIABAAAAABgAAAAAYAAAAAAABgAAAABgAAAAAAAGAAAAAGAAAAAAAAYAAAAAYAAAAAAABgAAAAAYAAAAAIABAAAAABgAAAAAgAEAAAAAGAAAAACAAQAAAAAYAAAAAIABAAAAAAaACAAAAGAAAAAAAAYAAAAAYAAAAAAABgAAAABgAAAAAAAGAAAAAGAAAAAAAAYAAAAAGAAAAACAAQAAAAAYAAAAAIABAAAAABgAAAAAgAEAAAAAGAAAAACAAQAAAAAGAAAAAGAAAAAAAAYAAAAAYAAAAAAABgAAAABgAAAAAAAGAAAAAGAAAAAAgAEgBAAAABgAAAAAgAEAAAAAGAAAAACAAQAAAAAYAAAAAIABAAAAABgAAAAAgAEAAAAABgAAAABgAAAAAAAGAAAAAGAAAAAAAAYAAAAAYAAAAAAABgAAAABgAAAAAIABAAAAABgAAAAAgAEAAAAAGAAAAACAAQAAAAAYAAAAAIABAAAAABgAAAAAYAAAAAAABgAAAABgAAAAAAAGAAAAAGAAAAAAAAYAAAAAYAAAAAAABgAAAABgAAAAAIABAAAAABgAAAAAgAEAAAAAGAAAAACAAQAAAAAYAAAAAIABAAAAABgAAAAAYAAAAAAABgAAAABgAAAAAAAGAAAAAGAAAAAAAAYAAAAAYAAAAAAABgAAAAAYAAAAAIABAAAAABgAAAAAgAEAAAAAGAAAAACAAQAAAAAYAAAAAIABAAAAABgAAAAAYAAAAAAABgAAAABgAAAAAAAGAAAAAGAAAAAAAAYAAAAAYAAAAAAABgAAAAAYAAAAAIABAAAAABgAAAAAgAEAAAAAGAAAAACAAQAAAAAYAAAAAIABAAAAAAYAAAAAYAAAAAAABgAAAABgAAAAAAAGAAAAAGAAAAAAAAYAAAAAYAAAAAAABgAAAAAYAAAAAIABAAAAABgAAAAAgAEAAAAAGAAAAACAAQAAAAAYAAAAAIABAAAAAAYAAAAAYAAAAAAABgAAAABgAAAAAAAGAAAAAGAAAAAAAAYAAAAAYAAAAACAAQAAAAAYAAAAAIABAAAAABgAAAAAgAEAAAAAGAAAAACAAQAAAAAYAAAAAIABAAAAAAYAAAAAYAAAAAAABgAAAABgAAAAAAAGAAAAAGAAAAAAAAYAAAAAYAAAAACAAQAAAAAYAAAAAIABAAAAABgAAAAAgAEAAAAAGAAAAACAAQAAAAAYAAAAAGAAAAAAAAYAAAAAYAAAAAAABgAAAABgAAAAAAAGAAAAAGAAAAAAAAYAAAAAYAAAAACAAQAAAAAYAAAAAIABAAAAABgAAAAAgAEAAAAAGAAAAACAAQAAAAAYAAAAAGAAAAAAAAYAAAAAYAAAAAAABgAAAABgAAAAAAAGAAAAAGAAAAAAAAYAAAAAGAAAAACAAQAAAAAYAAAAAIABAAAAABgAAAAAgAEAAAAAGAAAAACAAQAAAAAYAAAAAGAAAAAAAAYAAAAAYAAAAAAABgAAAABgAAAAAAAGAAAAAGAAAAAAAAYAAAAAGAAAAACAAQAAAAAYAAAAAIABAAAAABgAAAAAgAEAAAAAGAAAAACAAQAAAAAGAAAAAGAAAAAAAAYAAAAAYAAAAAAABgAAAABgAAAAAAAGAAAAAGAAAAAAgAEgAgAAABgAAAAAgAEAAAAAGAAAAACAAQAAAAAYAAAAAIABAAAAABgAAAAAgAEAAAAABgAAAABgAAAAAAAGAAAAAGAAAAAAAAYAAAAAYAAAAAAABgAAAABgAAAAAIABAAAAABgAAAAAgAEAAAAAGAAAAACAAQAAAAAYAAAAAIABAAAAABgAAAAAYACIAAAAAAYAAAAAYAAAAAAABgAAAABgAAAAAAAGAAAAAGAAAAAAAAYAAAAAYAAAAACAAQAAAAAYAAAAAIABAAAAABgAAAAAgAEAAAAAGAAAAACAAQAAAAAYAAAAAGAAAAAAAAYAAAAAYAAAAAAABgAAAABgAAAAAAAGAAAAAGAAAAAAAAYAAAAAGAAiAAAAgAEAAAAAGAAAAACAAQAAAAAYAAAAAIABAAAAABgAAAAAgAEAAAAAGAAAAABgAAAAAAAGAAAAAGAAAAAAAAYAAAAAYAAAAAAABgAAAABgAAAAAAAGAAAAABgAAAAAgAEAAAAAGAAAAACAAQAAAAAYAAAAAIABAAAAABgAAAAAgAEAAAAABoAQAAAAYAAAAAAABgAAAABgAAAAAAAGAAAAAGAAAAAAAAYAAAAAYAAAAAAABgAAAAAYAAAAAIABAAAAABgAAAAAgAEAAAAAGAAAAACAAQAAAAAYAAAAAIABAAAAAAYAAAAAYAAAAAAABgAAAABgAAAAAAAGAAAAAGAAAAAAAAYAAAAAYAAAAACAAQAAAAAYAAAAAIABAAAAABgAAAAAgAEAAAAAGAAAAACAAQAAAAAYAAAAAIABAAAAAAYAAAAAYAAAAAAABgAAAABgAAAAAAAGAAAAAGAAAAAAAAYAAAAAYAAAAACAAQAAAAAYAAAAAIABAAAAABgAAAAAgAEAAAAAGAAAAACAAQAAAAAYAAAAAGAAAAAAAAYAAAAAYAAAAAAABgAAAABgAAAAAAAGAAAAAGAAAAAAAAYAAAAAYAAAAACAAQAAAAAYAAAAAIABAAAAABgAAAAAgAEAAAAAGAAAAACAAQAAAAAYAAAAAGAAAAAAAAYAAAAAYAAAAAAABgAAAABgAAAAAAAGAAAAAGAAAAAAAAYAAAAAGAAAAACAAQAAAAAYAAAAAIABAAAAABgAAAAAgAEAAAAAGAAAAACAAQAAAAAYAAAAAGAAAAAAAAYAAAAAYAAAAAAABgAAAABgAAAAAAAGAAAAAGAAAAAAAAYAAAAAGAAAAACAAQAAAAAYAAAAAIABAAAAABgAAAAAgAEAAAAAGAAAAACAAQAAAAAGAAAAAGAAAAAAAAYAAAAAYAAAAAAABgAAAABgAAAAAAAGAAAAAGAAAAAAAAYAAAAAGAAAAACAAQAAAAAYAAAAAIABAAAAABgAAAAAgAEAAAAAGAAAAACAAQAAAAAGAAAAAGAAAAAAAAYAAAAAYAAAAAAABgAAAABgAAAAAAAGAAAAAGAAAAAAgAEAAAAAGAAAAACAAQAAAAAYAAAAAIABAAAAABgAAAAAgAEAAAAAGAAAAACAAQAAAAAGAAAAAGAAAAAAAAYAAAAAYAAAAAAABgAAAABgAAAAAAAGAAAAAGAAAAAAgAEAAAAAGAAAAACAAQAAAAAYAAAAAIABAAAAABgAAAAAgAEAAAAAGAAAAABgAAAAAAAGAAAAAGAAAAAAAAYAAAAAYAAAAAAABgAAAABgAAAAAAAGAAAAAGAAAAAAgAEAAAAAGAAAAACAAQAAAAAYAAAAAIABAAAAABgAAAAAgAEAAAAAGAAAAABgAAAAAAAGAAAAAGAAAAAAAAYAAAAAYAAAAAAABgAAAABgAAAAAAAGAAAAABgAAAAAgAEAAAAAGAAAAACAAQAAAAAYAAAAAIABAAAAABgAAAAAgAEAAAAABoAIAAAAYAAAAAAABgAAAABgAAAAAAAGAAAAAGAAAAAAAAYAAAAAYAAAAAAABgAAAAAYAAAAAIABAAAAABgAAAAAgAEAAAAAGAAAAACAAQAAAAAYAAAAAIABAAAAAAYAAAAAYAAAAAAABgAAAABgAAAAAAAGAAAAAGAAAAAAAAYAAAAAYAAAAACAASACAAAAGAAAAACAAQAAAAAYAAAAAIABAAAAABgAAAAAgAEAAAAAGAAAAACAAQAAAAAGAAAAAGAAAAAAAAYAAAAAYAAAAAAABgAAAABgAAAAAAAGAAAAAGAAAAAAgAEAAAAAGAAAAACAAQAAAAAYAAAAAIABAAAAABgAAAAAgAEAAAAAGAAAAABgAIgAAAAABgAAAABgAAAAAAAGAAAAAGAAAAAAAAYAAAAAYAAAAAAABgAAAABgAAAAAIABAAAAABgAAAAAgAEAAAAAGAAAAACAAQAAAAAYAAAAAIABAAAAABgAAAAAYAAAAAAABgAAAABgAAAAAAAGAAAAAGAAAAAAAAYAAAAAYAAAAAAABgAAAAAYAEIAAACAAQAAAAAYAAAAAIABAAAAABgAAAAAgAEAAAAAGAAAAACAAQAAAAAYAAAAAGAAAAAAAAYAAAAAYAAAAAAABgAAAABgAAAAAAAGAAAAAGAAAAAAAAYAAAAAGAAAAACAAQAAAAAYAAAAAIABAAAAABgAAAAAgAEAAAAAGAAAAACAAQAAAAAGAAAAAGAAAAAAAAYAAAAAYAAAAAAABgAAAABgAAAAAAAGAAAAAGAAAAAAAAYAAAAAGAAAAACAAQAAAAAYAAAAAIABAAAAABgAAAAAgAEAAAAAGAAAAACAAQAAAAAGAAAAAGAAAAAAAAYAAAAAYAAAAAAABgAAAABgAAAAAAAGAAAAAGAAAAAAgAEAAAAAGAAAAACAAQAAAAAYAAAAAIABAAAAABgAAAAAgAEAAAAAGAAAAACAAQAAAAAGAAAAAGAAAAAAAAYAAAAAYAAAAAAABgAAAABgAAAAAAAGAAAAAGAAAAAAgAEAAAAAGAAAAACAAQAAAAAYAAAAAIABAAAAABgAAAAAgAEAAAAAGAAAAABgAAAAAAAGAAAAAGAAAAAAAAYAAAAAYAAAAAAABgAAAABgAAAAAAAGAAAAAGAAAAAAgAEAAAAAGAAAAACAAQAAAAAYAAAAAIABAAAAABgAAAAAgAEAAAAAGAAAAABgAAAAAAAGAAAAAGAAAAAAAAYAAAAAYAAAAAAABgAAAABgAAAAAAAGAAAAABgAAAAAgAEAAAAAGAAAAACAAQAAAAAYAAAAAIABAAAAABgAAAAAgAEAAAAAGAAAAABgAAAAAAAGAAAAAGAAAAAAAAYAAAAAYAAAAAAABgAAAABgAAAAAAAGAAAAABgAAAAAgAEAAAAAGAAAAACAAQAAAAAYAAAAAIABAAAAABgAAAAAgAEAAAAABgAAAABgAAAAAAAGAAAAAGAAAAAAAAYAAAAAYAAAAAAABgAAAABgAAAAAAAGAAAAABgAAAAAgAEAAAAAGAAAAACAAQAAAAAYAAAAAIABAAAAABgAAAAAgAEAAAAABgAAAABgAAAAAAAGAAAAAGAAAAAAAAYAAAAAYAAAAAAABgAAAABgAAAAAIABAAAAABgAAAAAgAEAAAAAGAAAAACAAQAAAAAYAAAAAIABAAAAABgAAAAAgAEAAAAABgAAAABgAAAAAAAGAAAAAGAAAAAAAAYAAAAAYAAAAAAABgAAAABgAAAAAIABAAAAABgAAAAAgAEAAAAAGAAAAACAAQAAAAAYAAAAAIABAAAAABgAAAAAYAAAAAAABgAAAABgAAAAAAAGAAAAAGAAAAAAAAYAAAAAYAAAAAAABgAAAAAYACIAAACAAQAAAAAYAAAAAIABAAAAABgAAAAAgAEAAAAAGAAAAACAAQAAAAAYAAAAAGAAAAAAAAYAAAAAYAAAAAAABgAAAABgAAAAAAAGAAAAAGAAAAAAAAYAAAAAGAAAAACAAQAAAAAYAAAAAIABAAAAABgAAAAAgAEAAAAAGAAAAACAAQAAAAAGgAgAAABgAAAAAAAGAAAAAGAAAAAAAAYAAAAAYAAAAAAABgAAAABgAAAAAAAGAAAAABgAAAAAgAEAAAAAGAAAAACAAQAAAAAYAAAAAIABAAAAABgAAAAAgAEAAAAABgAAAABgAAAAAAAGAAAAAGAAAAAAAAYAAAAAYAAAAAAABgAAAABgAAAAAIABIAIAAAAYAAAAAIABAAAAABgAAAAAgAEAAAAAGAAAAACAAQAAAAAYAAAAAIABAAAAAAYAAAAAYAAAAAAABgAAAABgAAAAAAAGAAAAAGAAAAAAAAYAAAAAYAAAAACAAQAAAAAYAAAAAIABAAAAABgAAAAAgAEAAAAAGAAAAACAAQAAAAAYAAAAAGAACAEAAAAGAAAAAGAAAAAAAAYAAAAAYAAAAAAABgAAAABgAAAAAAAGAAAAAGAAAAAAgAEAAAAAGAAAAACAAQAAAAAYAAAAAIABAAAAABgAAAAAgAEAAAAAGAAAAABgAAAAAAAGAAAAAGAAAAAAAAYAAAAAYAAAAAAABgAAAABgAAAAAAAGAAAAABgAAAAAgAEAAAAAGAAAAACAAQAAAAAYAAAAAIABAAAAABgAAAAAgAEAAAAAGAAAAABgAAAAAAAGAAAAAGAAAAAAAAYAAAAAYAAAAAAABgAAAABgAAAAAAAGAAAAABgAAAAAgAEAAAAAGAAAAACAAQAAAAAYAAAAAIABAAAAABgAAAAAgAEAAAAABgAAAABgAAAAAAAGAAAAAGAAAAAAAAYAAAAAYAAAAAAABgAAAABgAAAAAAAGAAAAABgAAAAAgAEAAAAAGAAAAACAAQAAAAAYAAAAAIABAAAAABgAAAAAgAEAAAAABgAAAABgAAAAAAAGAAAAAGAAAAAAAAYAAAAAYAAAAAAABgAAAABgAAAAAIABAAAAABgAAAAAgAEAAAAAGAAAAACAAQAAAAAYAAAAAIABAAAAABgAAAAAgAEAAAAABgAAAABgAAAAAAAGAAAAAGAAAAAAAAYAAAAAYAAAAAAABgAAAABgAAAAAIABAAAAABgAAAAAgAEAAAAAGAAAAACAAQAAAAAYAAAAAIABAAAAABgAAAAAYAAAAAAABgAAAABgAAAAAAAGAAAAAGAAAAAAAAYAAAAAYAAAAAAABgAAAABgAAAAAIABAAAAABgAAAAAgAEAAAAAGAAAAACAAQAAAAAYAAAAAIABAAAAABgAAAAAYAAAAAAABgAAAABgAAAAAAAGAAAAAGAAAAAAAAYAAAAAYAAAAAAABgAAAAAYAAAAAIABAAAAABgAAAAAgAEAAAAAGAAAAACAAQAAAAAYAAAAAIABAAAAABgAAAAAYAAAAAAABgAAAABgAAAAAAAGAAAAAGAAAAAAAAYAAAAAYAAAAAAABgAAAAAYAAAAAIABAAAAABgAAAAAgAEAAAAAGAAAAACAAQAAAAAYAAAAAIABAAAAAAYAAAAAYAAAAAAABgAAAABgAAAAAAAGAAAAAGAAAAAAAAYAAAAAYAAAAAAABgAAAAAYAAAAAIABAAAAABgAAAAAgAEAAAAAGAAAAACAAQAAAAAYAAAAAIABAAAAAAYAAAAAYAAAAAAABgAAAABgAAAAAAAGAAAAAGAAAAAAAAYAAAAAcFkwU94w2XQhrAAAAABJRU5ErkJggg=="}]})");extensionForm->receive(large,0);extensionForm->pump();++phase;return;}
        if(phase>=8){if(extensionForm->imageCountForCheck()==0){if(++phase>200)throw std::runtime_error("Large form upload timed out");return;}if(extensionForm->imageUploadPumpsForCheck()<5)throw std::runtime_error("Large form upload did not yield");{int sent=0;auto chooserOwner=std::make_unique<extension::FormWindow>(font,skin,extensionFormIcons,U"文件选择生命周期",[&](JsonObject){++sent;},[]{});auto& chooser=*chooserOwner;chooser.setDisplay(editor->display(),false);chooser.setBounds({area.x+60,area.y+60,400*uiScale,220*uiScale});auto fileModel=JsonObject::Parse(LR"({"nodes":[{"id":"file","type":"file","label":"导入","action":{"type":"upload"}}]})");chooser.receive(fileModel,0);chooser.pump();chooser.openWindow();auto* file=dynamic_cast<PixelButton*>(chooser.controlForCheck(L"file"));chooser.chooseFiles=[&](const JsonObject&)->std::optional<std::vector<extension::FormState::File>>{chooser.receive(JsonObject::Parse(LR"({"nodes":[]})"),0);chooser.pump();if(chooser.controlForCheck(L"file")!=file)throw std::runtime_error("Chooser callback destroyed file control");chooser.closeFromHost();chooser.pump();if(!chooser.parent()||!chooser.stateForCheck().active())throw std::runtime_error("Chooser closed during callback");return std::vector<extension::FormState::File>{{L"sample.png",L"image/png",{1}}};};file->Click();chooser.pump();if(sent||chooser.stateForCheck().active()||chooser.parent())throw std::runtime_error("Chooser deferred close/upload leak");}extensionForm->closeFromHost();if(extensionForm->promptForCheck(L"outer")||extensionForm->stateForCheck().active())throw std::runtime_error("Recursive native prompt host cleanup");extensionFormTimer.stop();desktop.approved=true;desktop.closeWindow(editor);}
      }catch(const std::exception& e){std::ofstream("native-extension-form-error.txt")<<e.what();std::exit(1);}});extensionFormTimer.start();
    }
    const bool scriptHostCheck=argc>1&&std::string(argv[1])=="--script-window-host-check";
    std::unique_ptr<script::Runtime> scriptHostRuntime;std::unique_ptr<script::Client> scriptHostClient;std::unique_ptr<ScriptWindowHost> scriptHost;std::unique_ptr<Document> scriptHostDocument;Skin scriptHostIcons;ui::Timer scriptHostTimer(30,editor);
    if(scriptHostCheck){
      const auto root=assets.parent_path()/"script-window-host-test-owned";std::filesystem::create_directories(root/"scripts");std::ofstream(root/"test-owned.marker")<<"script window host fixture";
      std::ofstream(root/"scripts/host.lua")<<R"(local a; a=Dialog{title='First',onclose=function() print('close:'..a.data.name) end}; a:entry{id='name',text='first'}; a:button{id='apply',text='Apply',onclick=function() print(a.data.name) end}; a:show{wait=false}; local b; b=Dialog{title='Second',onclose=function() print('close:'..b.data.name) end}; b:entry{id='name',text='second'}; b:show{wait=false})";
      for(const auto suffix:{"","-disabled"})scriptHostIcons.assets.patches[std::string("close")+suffix]=importSkinPng(assets/"utility-icons"/(std::string("close")+suffix+".png"),32);
      scriptHostRuntime=std::make_unique<script::Runtime>(root);scriptHostClient=std::make_unique<script::Client>(*scriptHostRuntime);scriptHostDocument=std::make_unique<Document>(3,1);
      // Null is an explicit isolated raster fixture, never a production MSE snapshot.
      scriptHost=std::make_unique<ScriptWindowHost>(*scriptHostClient,font,skin,scriptHostIcons,editor->display(),root/"color-size.txt",[](const Document&){return std::string("null");});scriptHost->run(scriptHostDocument.get(),"host.lua");
      scriptHostTimer.Tick.connect([&,phase=0,ticks=0,first=std::string{},second=std::string{}]()mutable{try{
        if(++ticks>300)throw std::runtime_error("Script window host timeout");scriptHost->pump(scriptHostDocument.get(),std::chrono::steady_clock::now()+std::chrono::milliseconds(3));if(scriptHostClient->running())return;
        auto require=[](bool ok,const char* error){if(!ok)throw std::runtime_error(error);};using namespace winrt::Windows::Data::Json;
        if(phase==0){require(scriptHost->windowCount()==2,"Host did not open two real Lua windows");auto models=JsonArray::Parse(winrt::to_hstring(scriptHostClient->session()->dialogsJson));first=winrt::to_string(models.GetObjectAt(0).GetNamedString(L"id"));second=winrt::to_string(models.GetObjectAt(1).GetNamedString(L"id"));scriptHost->window(second)->editEntryForCheck("name","other draft");scriptHost->window(first)->editEntryForCheck("name","native draft");scriptHost->window(first)->clickForCheck("apply");require(scriptHost->window(first)->busyForCheck()&&!scriptHostClient->running(),"Window action was not queued");++phase;return;}
        if(phase==1){require(scriptHostClient->report()&&scriptHostClient->report()->output==std::vector<std::string>{"native draft"}&&scriptHost->hasReport(),"Real callback/report failed");require(JsonObject::Parse(winrt::to_hstring(scriptHost->window(second)->draftValuesForCheck())).GetNamedString(L"name")==L"second","Unchanged other model did not reset draft");scriptHost->queueEscape();++phase;return;}
        if(phase==2){require(!scriptHost->hasReport()&&scriptHost->windowCount()==2,"Report Escape closed dialog");scriptHost->window(second)->editEntryForCheck("name","title draft");scriptHost->window(second)->closeWindow(nullptr);require(scriptHost->window(second)->parent()!=nullptr,"Native close bypassed queued Lua close");++phase;return;}
        if(phase==3){require(scriptHost->windowCount()==1&&!scriptHost->window(second)&&scriptHostClient->report()&&scriptHostClient->report()->output==std::vector<std::string>{"close:title draft"},"Title close lost draft/session");scriptHost->queueEscape();++phase;return;}
        if(phase==4){scriptHost->window(first)->editEntryForCheck("name","escape draft");scriptHost->queueEscape();++phase;return;}
        if(phase==5){require(!scriptHostClient->session()&&scriptHost->windowCount()==0&&scriptHostClient->report()&&scriptHostClient->report()->output==std::vector<std::string>{"close:native draft"},"Global Escape model-value behavior changed");scriptHost->queueEscape();++phase;return;}
        if(phase==6){scriptHost->run(scriptHostDocument.get(),"host.lua");++phase;return;}
        if(phase==7){require(scriptHost->windowCount()==2,"Restart windows missing");scriptHostDocument=std::make_unique<Document>(3,1);++phase;return;}
        require(scriptHost->windowCount()==0&&!scriptHostClient->session(),"Target switch retained native windows");scriptHostTimer.stop();scriptHost.reset();scriptHostClient.reset();scriptHostRuntime.reset();desktop.approved=true;desktop.closeWindow(editor);
      }catch(const std::exception& e){std::ofstream("native-script-window-host-error.txt")<<e.what();std::exit(1);}});scriptHostTimer.start();
    }
    const bool canvasResizeCheck=argc>1&&std::string(argv[1])=="--canvas-resize-check";
    const bool scriptReportCheck=argc>1&&std::string(argv[1])=="--script-report-check";ui::Timer scriptReportTimer(180,editor);
    if(scriptReportCheck){scriptReportTimer.Tick.connect([&]{scriptReportTimer.stop();try{
      Skin icons;for(const auto suffix:{"","-disabled"})icons.assets.patches[std::string("close")+suffix]=importSkinPng(assets/"utility-icons"/(std::string("close")+suffix+".png"),32);
      ScriptNumberEntry number(font,skin,1.5,-2,3,.25);int changes=0,commits=0;number.changed=[&](double){++changes;};number.committed=[&]{++commits;};number.setText("2.25");number.Change();if(number.value()!=2.25||changes!=1||commits)throw std::runtime_error("Script number live draft");number.setText("1+0.5");number.Change();if(number.value()!=2.25)throw std::runtime_error("Script number expression evaluated early");number.commitExpression();number.accept();if(number.value()!=1.5||commits)throw std::runtime_error("Script number expression commit");number.blur();if(commits!=1)throw std::runtime_error("Script number blur callback");number.setText("9");number.Change();if(number.value()!=3)throw std::runtime_error("Script number bounds");
      number.setText("invalid");number.accept();if(number.value()!=3)throw std::runtime_error("Script number invalid draft mutated value");number.setText("-1.5");number.Change();number.adjustNumber(1);if(number.value()!=-1.25)throw std::runtime_error("Script number decimal step");
      ScriptRangeSlider range(font,skin,.5,-1,2,.25);int releases=0;range.released=[&]{++releases;};ui::KeyMessage right(ui::kKeyDownMessage,ui::kKeyRight,ui::kKeyNoneModifier,0,0);range.onProcessMessage(&right);if(range.domainValue()!=.75||releases)throw std::runtime_error("Script decimal slider keyboard");ui::KeyMessage end(ui::kKeyDownMessage,ui::kKeyEnd,ui::kKeyNoneModifier,0,0);range.onProcessMessage(&end);if(range.domainValue()!=2)throw std::runtime_error("Script slider bound");
      {using namespace winrt::Windows::Data::Json;JsonObject model;model.Insert(L"id",JsonValue::CreateStringValue(L"native-window"));model.Insert(L"title",JsonValue::CreateStringValue(L"脚本控件"));JsonArray controls;for(auto kind:{L"entry",L"number",L"slider",L"check",L"radio",L"combobox",L"color",L"label",L"separator",L"button"}){JsonObject c;c.Insert(L"id",JsonValue::CreateStringValue(kind));c.Insert(L"dataKey",JsonValue::CreateStringValue(kind));c.Insert(L"kind",JsonValue::CreateStringValue(kind));c.Insert(L"label",JsonValue::CreateStringValue(kind));c.Insert(L"text",JsonValue::CreateStringValue(L"示例"));c.Insert(L"enabled",JsonValue::CreateBooleanValue(true));c.Insert(L"visible",JsonValue::CreateBooleanValue(true));c.Insert(L"min",JsonValue::CreateNumberValue(0));c.Insert(L"max",JsonValue::CreateNumberValue(10));c.Insert(L"step",JsonValue::CreateNumberValue(.25));JsonArray options;options.Append(JsonValue::CreateStringValue(L"A"));options.Append(JsonValue::CreateStringValue(L"B"));c.Insert(L"options",options);c.Insert(L"value",JsonValue::CreateNumberValue(2.5));if(std::wstring(kind)==L"entry"||std::wstring(kind)==L"combobox")c.Insert(L"value",JsonValue::CreateStringValue(L"A"));if(std::wstring(kind)==L"check"||std::wstring(kind)==L"radio")c.Insert(L"value",JsonValue::CreateBooleanValue(false));controls.Append(c);}model.Insert(L"controls",controls);std::string action;ScriptDialogWindow popup(font,skin,icons,winrt::to_string(model.Stringify()),assets.parent_path()/"script-color-smoke-size.txt",[&](std::string s){action=std::move(s);});const auto view=editor->display()->bounds();popup.setBounds({view.x+100,view.y+100,420*uiScale,popup.preferredHeight()*uiScale});ui::Timer check(120,&popup);int phase=0;check.Tick.connect([&]{if(phase++==0)return;if(phase==2){writeSmokeFrame(popup.display()->nativeSurface().get(),assets.parent_path()/"script-controls-dialog-smoke.bmp");popup.verify();if(action.empty()||JsonObject::Parse(winrt::to_hstring(action)).GetNamedObject(L"values").GetNamedString(L"entry")!=L"native draft")throw std::runtime_error("Native script window action draft");}else{check.stop();popup.closeFromHost();}});check.start();popup.openWindowInForeground();check.stop();}
      script::RunSummary summary;summary.fileName="报告🌙.lua";summary.filePath="C:/scripts/报告🌙.lua";summary.transactionCount=3;summary.changedPixelCount=42;summary.elapsedMs=1.25;for(int i=0;i<500;++i)summary.output.push_back("Line "+std::to_string(i)+": script output with Unicode 月相");
      for(int locale=0;locale<9;++locale)for(int mode=0;mode<2;++mode){ScriptReportDialog popup(font,skin,icons,mode?std::nullopt:std::optional<script::RunSummary>(summary),"Lua error\nstack trace: test.lua:4",locale);const auto view=editor->display()->bounds();popup.setBounds({view.x+(view.w-500*uiScale)/2,view.y+(view.h-260*uiScale)/2,500*uiScale,260*uiScale});ui::Timer check(120,&popup);check.Tick.connect([&]{check.stop();popup.verifyLayout();popup.verifyContent(mode?std::nullopt:std::optional<script::RunSummary>(summary),"Lua error\nstack trace: test.lua:4",locale);if(locale==0||locale==1||locale==4)writeSmokeFrame(popup.display()->nativeSurface().get(),assets.parent_path()/(std::string(mode?"script-error-language-":"script-report-language-")+std::to_string(locale)+".bmp"));popup.verifyClose();});check.start();popup.openWindowInForeground();check.stop();}
      desktop.approved=true;desktop.closeWindow(editor);
    }catch(const std::exception& e){std::ofstream("native-script-report-error.txt")<<e.what();std::exit(1);}});scriptReportTimer.start();}
    // Uniform diagnostics share argument lookup and execution; specialized multi-step
    // checks below retain their timers and command-line contracts.
    struct EditorCheck {const char* argument;void (Editor::*run)();const char* errorFile;};
    static const EditorCheck editorChecks[]{
      {"--color-replacement-check", &Editor::smokeColorReplacement, "native-color-replacement-error.txt"},
      {"--layer-content-icons-check", &Editor::smokeLayerRowProperties, "native-layer-content-icons-error.txt"},
      {"--isometric-check", &Editor::smokeIsometric, "native-isometric-error.txt"},
      {"--outline-check", &Editor::smokeOutline, "native-outline-error.txt"},
      {"--tile-repeat-check", &Editor::smokeTileRepeat, "native-tile-repeat-error.txt"},
      {"--quick-command-check", &Editor::smokeQuickCommands, "native-quick-command-error.txt"},
      {"--image-resize-check", &Editor::smokeImageResize, "native-image-resize-error.txt"},
      {"--reset-preferences-check", &Editor::smokeResetPreferences, "native-reset-preferences-error.txt"},
      {"--document-size-presets-check", &Editor::smokeDocumentSizePresets, "native-document-size-presets-error.txt"},
      {"--layer-color-presets-check", &Editor::smokeLayerColorPresets, "native-layer-color-presets-error.txt"},
      {"--alignment-check", &Editor::smokeAlignment, "native-alignment-error.txt"},
      {"--canvas-references-check", &Editor::smokeCanvasReferences, "native-canvas-references-error.txt"},
      {"--reference-panel-check", &Editor::smokeReferenceImages, "native-reference-panel-error.txt"},
      {"--linked-layers-check", &Editor::smokeLinkedLayers, "native-linked-layers-error.txt"},
      {"--text-rasterization-check", &Editor::smokeTextRasterization, "native-text-rasterization-error.txt"},
      {"--device-tools-check", &Editor::smokeDeviceTools, "native-device-tools-error.txt"},
      {"--optimized-rotation-check", &Editor::smokeBrushRotation, "native-optimized-rotation-error.txt"},
      {"--key-display-check", &Editor::smokeKeyDisplay, "native-key-display-error.txt"},
      {"--text-tool-check", &Editor::smokeTextTool, "native-text-tool-error.txt"},
      {"--slice-check", &Editor::smokeSlices, "native-slice-error.txt"},
      {"--view-rotation-check", &Editor::smokeViewRotation, "native-view-rotation-error.txt"},
      {"--diagnostics-check", &Editor::smokeDiagnostics, "native-diagnostics-error.txt"},
      {"--background-layer-check", &Editor::smokeBackgroundLayers, "native-background-layer-error.txt"},
      {"--folder-browser-check", &Editor::smokeFolderBrowser, "native-folder-browser-error.txt"},
      {"--project-information-check", &Editor::smokeProjectInformation, "native-project-information-error.txt"},
      {"--help-check", &Editor::smokeHelp, "native-help-error.txt"},
      {"--tablet-assist-check", &Editor::smokeTabletAssist, "native-tablet-assist-error.txt"},
      {"--brush-library-panel-check", &Editor::smokeBrushLibraryPanel, "native-brush-library-panel-error.txt"},
      {"--layer-move-check", &Editor::smokeLayerMove, "native-layer-move-error.txt"},
      {"--palette-forms-check", &Editor::smokePaletteExtraction, "native-palette-forms-error.txt"},
      {"--shortcuts-input-check", &Editor::smokeShortcutInputs, "native-shortcuts-input-error.txt"},
      {"--tool-brush-profiles-check", &Editor::smokeToolBrushProfiles, "native-tool-brush-profiles-error.txt"},
      {"--shortcuts-check", &Editor::smokeShortcutSettings, "native-shortcuts-error.txt"},
      {"--preview-panel-check", &Editor::smokePreviewPanel, "native-preview-panel-error.txt"},
      {"--curves-check", &Editor::smokeCurves, "native-curves-error.txt"},
      {"--filter-presets-check", &Editor::smokeFilterPresets, "native-filter-presets-error.txt"},
      {"--mask-selection-clipboard-check", &Editor::smokeMaskSelectionClipboard, "native-mask-selection-clipboard-error.txt"},
      {"--pending-gradient-io-check", &Editor::smokePendingGradientIo, "build/pending-gradient-io-error.txt"},
      {"--large-image-io-check", &Editor::smokeLargeImageIo, "build/large-image-io-error.txt"},
      {"--aseprite-save-check", &Editor::smokeAsepriteSaveLifecycle, "native-aseprite-save-error.txt"},
      {"--aseprite-io-check", &Editor::smokeAsepriteIo, "native-aseprite-io-error.txt"},
    };
    const EditorCheck* selectedEditorCheck=nullptr;
    if(argc>1)for(const auto& check:editorChecks)if(std::string(argv[1])==check.argument){selectedEditorCheck=&check;break;}
    ui::Timer editorCheckTimer(180,editor);
    const bool imeRoutingCheck=argc>1&&std::string(argv[1])=="--ime-routing-check";
    if(selectedEditorCheck||imeRoutingCheck){editorCheckTimer.Tick.connect([&]{
      editorCheckTimer.stop();
      try{if(imeRoutingCheck)checkImeRouting(font,skin,*editor);else (editor->*selectedEditorCheck->run)();desktop.approved=true;desktop.closeWindow(editor);}
      catch(const std::exception& error){std::ofstream(imeRoutingCheck?"native-ime-routing-error.txt":selectedEditorCheck->errorFile)<<error.what();std::exit(1);}
    });editorCheckTimer.start();}













    const bool rollbackCheck=argc>1&&std::string(argv[1])=="--project-rollback-check";ui::Timer rollbackTimer(180,editor);if(rollbackCheck){rollbackTimer.Tick.connect([&]{rollbackTimer.stop();try{SetEnvironmentVariableW(L"MOONSPRITE_ROLLBACK_SMOKE",L"1");editor->showProjectRollback();SetEnvironmentVariableW(L"MOONSPRITE_ROLLBACK_SMOKE",nullptr);desktop.approved=true;desktop.closeWindow(editor);}catch(const std::exception& e){std::ofstream("native-project-rollback-error.txt")<<e.what();std::exit(1);}});rollbackTimer.start();}





    const bool tilesetManagementCheck=argc>1&&std::string(argv[1])=="--tileset-management-check";ui::Timer tilesetManagementTimer(180,editor);if(tilesetManagementCheck){tilesetManagementTimer.Tick.connect([&]{tilesetManagementTimer.stop();try{if(std::wstring(GetCommandLineW()).find(L"--grid-transform-entry-only")!=std::wstring::npos)editor->smokeTilemapSelectionDelete();else{editor->smokeTilesetManagement();if(!_wgetenv(L"MOONSPRITE_TILEMAP_FORM_ONLY")){editor->smokeTilemapFill();editor->smokeTilemapPreview();editor->smokeTilemapSelectionDelete();}}desktop.approved=true;desktop.closeWindow(editor);}catch(const std::exception& e){std::ofstream("native-tileset-management-error.txt")<<e.what();std::exit(1);}});tilesetManagementTimer.start();}





    const bool historyPanelCheck=argc>1&&std::string(argv[1])=="--history-panel-check";
    ui::Timer historyPanelTimer(180,editor);
    const bool usageCheck=argc>1&&std::string(argv[1])=="--usage-statistics-check";ui::Timer usageTimer(140,editor);if(usageCheck){usageTimer.Tick.connect([&]{usageTimer.stop();try{editor->smokeUsageStatistics();desktop.approved=true;desktop.closeWindow(editor);}catch(const std::exception& e){std::ofstream("native-usage-statistics-error.txt")<<e.what();std::exit(1);}});usageTimer.start();}
    if(historyPanelCheck){historyPanelTimer.Tick.connect([&]{historyPanelTimer.stop();try{editor->smokeHistoryPanel();desktop.approved=true;desktop.closeWindow(editor);}catch(const std::exception& e){std::ofstream("native-history-panel-error.txt")<<e.what();std::exit(1);}});historyPanelTimer.start();}

    ui::Timer canvasResizeTimer(180,editor);
    if(canvasResizeCheck){canvasResizeTimer.Tick.connect([&]{canvasResizeTimer.stop();try{editor->smokeTemporaryBrushCapture();editor->smokeCanvasResize();desktop.approved=true;desktop.closeWindow(editor);}catch(const std::exception& e){{std::ofstream error("native-canvas-resize-error.txt");error<<e.what();}if(failureRecorder){failureRecorder->record("error","check.canvas-resize",{{"message",std::string(e.what())}});failureRecorder->flush();}std::_Exit(1);}});canvasResizeTimer.start();}

    const bool windowInputCheck=argc>1 && std::string(argv[1])=="--window-input-check";

    ui::Timer windowInputTimer(200,editor);int windowInputPhase=0;

    if(windowInputCheck){windowInputTimer.Tick.connect([&]{try{

      windowInputTimer.stop();

      const auto hwnd=static_cast<HWND>(window->nativeHandle());

      if(windowInputPhase%2==0){

        const int variant=windowInputPhase/2;

        if(variant==2)ShowWindow(hwnd,SW_MAXIMIZE);

        else {ShowWindow(hwnd,SW_RESTORE);const gfx::Point positions[]{gfx::Point(137,93),gfx::Point(-40,120),gfx::Point(),gfx::Point(311,147)};RECT rc{0,0,720,600};AdjustWindowRectEx(&rc,DWORD(GetWindowLongPtrW(hwnd,GWL_STYLE)),FALSE,DWORD(GetWindowLongPtrW(hwnd,GWL_EXSTYLE)));SetWindowPos(hwnd,nullptr,positions[variant].x,positions[variant].y,rc.right-rc.left,rc.bottom-rc.top,SWP_NOZORDER|SWP_NOACTIVATE);}

      }else {

        editor->smokeWindowInput(cursors);

        writeSmokeFrame(window->surface(),std::filesystem::u8path(argv[0]).parent_path()/("window-input-"+std::to_string(windowInputPhase/2)+".bmp"));

        if(windowInputPhase==7){windowInputTimer.stop();desktop.approved=true;desktop.closeWindow(editor);}

      }

      ++windowInputPhase;if(windowInputPhase<8)windowInputTimer.start();

    }catch(const std::exception& e){std::ofstream("native-window-input-error.txt")<<e.what();std::exit(1);}});windowInputTimer.start();}

    const bool modalCheck=argc>1 && std::string(argv[1])=="--modal-layout-check";

    const bool workspaceCheck=modalCheck || (argc>1 && std::string(argv[1])=="--workspace-check");
    const bool toolParameterDraftCheck=argc>1 && std::string(argv[1])=="--tool-parameter-drafts-only";
    const bool dynamicsDraftCheck=argc>1 && std::string(argv[1])=="--tool-dynamics-only";
    const bool fillDraftCheck=argc>1 && std::string(argv[1])=="--fill-parameter-drafts-only";
    const bool selectionDraftCheck=argc>1 && std::string(argv[1])=="--selection-transform-drafts-only";
    // toolRailCheck is parsed before Editor construction so workspace restore can be skipped.
    const bool magicEraserCheck=argc>1 && std::string(argv[1])=="--magic-eraser-only";

    const bool paletteMouseCheck=argc>1 && std::string(argv[1])=="--palette-mouse-check";

    const bool selectionCheck=argc>1 && std::string(argv[1])=="--selection-check";

    const bool homeCheck=argc>1 && std::string(argv[1])=="--home-check";

    ui::Timer workspaceTimer(400,editor);int workspacePhase=0;

    std::vector<gfx::Color> previewFrame;

    auto framePixels=[&]{

      auto surface=window->surface();os::SurfaceLock lock(surface);

      std::vector<gfx::Color> pixels;pixels.reserve(surface->width()*surface->height());

      for(int y=0;y<surface->height();++y)for(int x=0;x<surface->width();++x)pixels.push_back(surface->getPixel(x,y));

      return pixels;

    };

    const bool paletteGrowthCheck=argc>1&&std::string(argv[1])=="--palette-growth-check";ui::Timer paletteGrowthTimer(180,editor);int paletteGrowthPhase=0;

    if(paletteGrowthCheck){paletteGrowthTimer.Tick.connect([&]{try{const auto hwnd=static_cast<HWND>(window->nativeHandle());switch(paletteGrowthPhase++){case 0:editor->preparePaletteGrowthBlur();break;case 1:SendMessageW(hwnd,WM_ACTIVATE,WA_INACTIVE,0);break;case 2:editor->verifyPaletteGrowthBlur();SendMessageW(hwnd,WM_ACTIVATE,WA_CLICKACTIVE,0);paletteGrowthTimer.stop();desktop.approved=true;desktop.closeWindow(editor);break;}}catch(const std::exception& e){std::ofstream("native-palette-growth-error.txt")<<e.what();std::exit(1);}});paletteGrowthTimer.start();}

    const bool paletteWindowBlurCheck=argc>1&&std::string(argv[1])=="--palette-window-blur-check";ui::Timer paletteBlurTimer(180,editor);int paletteBlurPhase=0;

    if(paletteWindowBlurCheck){paletteBlurTimer.Tick.connect([&]{try{const auto hwnd=static_cast<HWND>(window->nativeHandle());switch(paletteBlurPhase++){case 0:editor->setupPaletteWindowBlur();break;case 1:editor->preparePaletteWindowBlur(true);SendMessageW(hwnd,WM_ACTIVATE,WA_INACTIVE,0);break;case 2:editor->verifyPaletteWindowBlur(true);SendMessageW(hwnd,WM_ACTIVATE,WA_CLICKACTIVE,0);editor->setupPaletteWindowBlur();break;case 3:editor->preparePaletteWindowBlur(false);SendMessageW(hwnd,WM_ACTIVATE,WA_INACTIVE,0);break;case 4:editor->verifyPaletteWindowBlur(false);SendMessageW(hwnd,WM_ACTIVATE,WA_CLICKACTIVE,0);paletteBlurTimer.stop();desktop.approved=true;desktop.closeWindow(editor);break;}}catch(const std::exception& e){std::ofstream("native-palette-window-blur-error.txt")<<e.what();std::exit(1);}});paletteBlurTimer.start();}

    const bool focusResumeCheck=argc>1 && std::string(argv[1])=="--focus-resume-check";

    ui::Timer focusResumeTimer(150,editor);int focusResumePhase=0;

    std::vector<gfx::Color> focusResumeFrame;

    if(focusResumeCheck){focusResumeTimer.Tick.connect([&]{try{

      if(focusResumePhase==0){editor->prepareFocusResumeCheck();}

      else if(focusResumePhase==1){focusResumeFrame=framePixels();}

      else if(focusResumePhase%2==0){

        const auto hwnd=static_cast<HWND>(window->nativeHandle());

        SendMessageW(hwnd,WM_ACTIVATE,WA_INACTIVE,0);

        SendMessageW(hwnd,WM_ACTIVATE,WA_CLICKACTIVE,0);

      }else {

        if(framePixels()!=focusResumeFrame)throw std::runtime_error("Focus resume changed retained framebuffer pixels");

        if(focusResumePhase==9){focusResumeTimer.stop();desktop.approved=true;desktop.closeWindow(editor);}

      }

      ++focusResumePhase;

    }catch(const std::exception& e){std::ofstream("native-focus-resume-error.txt")<<e.what();std::exit(1);}});focusResumeTimer.start();}

    if(workspaceCheck || toolParameterDraftCheck || dynamicsDraftCheck || fillDraftCheck || selectionDraftCheck || magicEraserCheck || toolRailCheck || paletteMouseCheck || homeCheck || selectionCheck)workspaceTimer.Tick.connect([&]{try{

      // Popup checks run nested manager loops. Do not let the next test phase

      // run inside a still-open foreground menu and falsely reject capture.

      workspaceTimer.stop();

      struct RestartTick {ui::Timer& timer;bool again=true;~RestartTick(){if(again)timer.start();}} restart{workspaceTimer};

      if(workspacePhase++==0){
        if(toolParameterDraftCheck){editor->smokeToolParameterDrafts();restart.again=false;workspaceTimer.stop();desktop.approved=true;desktop.closeWindow(editor);return;}
        if(dynamicsDraftCheck){editor->smokeBrushDynamicsDraft();restart.again=false;workspaceTimer.stop();desktop.approved=true;desktop.closeWindow(editor);return;}
        if(fillDraftCheck){editor->smokeFillParameterDrafts();restart.again=false;workspaceTimer.stop();desktop.approved=true;desktop.closeWindow(editor);return;}
        if(selectionDraftCheck){editor->smokeSelectionTransformDraftRoute();restart.again=false;workspaceTimer.stop();desktop.approved=true;desktop.closeWindow(editor);return;}
        if(magicEraserCheck){editor->smokeMagicEraser();restart.again=false;workspaceTimer.stop();desktop.approved=true;desktop.closeWindow(editor);return;}
        if(toolRailCheck){
          // Filters must ignore queued focus payloads after their recipient dies.
          auto temporary=new ui::Widget(ui::kGenericWidget);
          ui::FocusMessage obsolete(ui::kFocusEnterMessage,nullptr,temporary);
          obsolete.setFromFilter(true);
          delete temporary;
          manager.onProcessMessage(&obsolete);
          editor->smokeToolRailMatrix();restart.again=false;workspaceTimer.stop();desktop.approved=true;desktop.closeWindow(editor);return;}
        if(workspaceCheck&&std::wstring(GetCommandLineW()).find(L"--named-workspace-only")!=std::wstring::npos){editor->smokeWorkspace();restart.again=false;workspaceTimer.stop();desktop.approved=true;desktop.closeWindow(editor);return;}

        if(selectionCheck){editor->smokeSelectionTools();editor->smokeSelectionDisplay();return;}

        if(homeCheck){editor->smokeHome();return;}

        // Match the underlying manager's real message types, including

        // display-less Leave and early Move before display assignment.

        editor->smokeTimelineFirstPaint(window->surface());

        editor->smokePaletteMouse([&](ui::Message* message){manager.onProcessMessage(message);});

        if(workspaceCheck){editor->smokeWorkspace();if(modalCheck)editor->smokeWorkspaceModalPreview();}return;

      }

      if(workspacePhase==2)writeSmokeFrame(window->surface(),std::filesystem::u8path(argv[0]).parent_path()/(selectionCheck?"selection-smoke.bmp":homeCheck?"home-smoke.bmp":paletteMouseCheck?"palette-mouse-smoke.bmp":"workspace-smoke.bmp"));

      if(workspaceCheck && !modalCheck && workspacePhase==2){editor->smokePreviewRepaintStep(0);editor->smokePreviewBatchFlush([&]{ui::Message cursor(ui::kSetCursorMessage);manager.onProcessMessage(&cursor);});return;}

      if(workspaceCheck && workspacePhase>=3 && workspacePhase<=14) {

        if(workspacePhase%2==1){editor->smokeFinishPreviewRepaintStep();previewFrame=framePixels();writeSmokeFrame(window->surface(),std::filesystem::u8path(argv[0]).parent_path()/"preview-incremental.bmp");editor->invalidate();return;}

        if(previewFrame!=framePixels()){writeSmokeFrame(window->surface(),std::filesystem::u8path(argv[0]).parent_path()/"preview-full.bmp");throw std::runtime_error("Preview move/resize left pixels differing from full repaint at phase "+std::to_string(workspacePhase));}

        if(workspacePhase<14){editor->smokePreviewRepaintStep((workspacePhase-2)/2);editor->smokePreviewBatchFlush([&]{ui::Message cursor(ui::kSetCursorMessage);manager.onProcessMessage(&cursor);});}

        else editor->smokePrepareColumnRepaint();

        return;

      }

      if(workspaceCheck && !modalCheck && workspacePhase>=15 && workspacePhase<=19){

        if(workspacePhase==15){editor->smokeColumnRepaintStep(0);return;}

        if(workspacePhase==16 || workspacePhase==18){previewFrame=framePixels();writeSmokeFrame(window->surface(),std::filesystem::u8path(argv[0]).parent_path()/(workspacePhase==16?"column-move-incremental.bmp":"column-resize-incremental.bmp"));editor->invalidate();return;}

        if(previewFrame!=framePixels())throw std::runtime_error("Floating column incremental repaint differs from full repaint at phase "+std::to_string(workspacePhase));

        if(workspacePhase==17)editor->smokeColumnRepaintStep(10);else editor->smokePrepareDockSplitRepaint();return;

      }

      if(workspaceCheck && !modalCheck && workspacePhase>=20 && workspacePhase<=22){

        if(workspacePhase==20){editor->smokeDockSplitShrink();return;}

        if(workspacePhase==21){previewFrame=framePixels();writeSmokeFrame(window->surface(),std::filesystem::u8path(argv[0]).parent_path()/"dock-split-shrink-incremental.bmp");editor->invalidate();return;}

        if(previewFrame!=framePixels())throw std::runtime_error("Dock split shrink left pixels differing from full repaint");

        editor->smokePrepareDockLabelRepaint();return;

      }

      if(workspaceCheck && !modalCheck && workspacePhase>=23 && workspacePhase<=27){

        if(workspacePhase==23){editor->smokeMoveDockLabel({33,113});return;}

        if(workspacePhase==24 || workspacePhase==26){previewFrame=framePixels();writeSmokeFrame(window->surface(),std::filesystem::u8path(argv[0]).parent_path()/"dock-label-incremental.bmp");editor->invalidate();return;}

        if(previewFrame!=framePixels())throw std::runtime_error("Dock label drag left background/material trails at phase "+std::to_string(workspacePhase));

        if(workspacePhase==25)editor->smokeMoveDockLabel({-11,77});else{editor->smokeFinishDockLabelRepaint();editor->smokePrepareMergedDockLabelRepaint();}return;

      }

      if(workspaceCheck && !modalCheck && workspacePhase>=28 && workspacePhase<=32){

        if(workspacePhase==28){editor->smokeMoveMergedDockLabel(80);return;}

        if(workspacePhase==29 || workspacePhase==31){previewFrame=framePixels();writeSmokeFrame(window->surface(),std::filesystem::u8path(argv[0]).parent_path()/"merged-tab-strip-incremental.bmp");editor->invalidate();return;}

        if(previewFrame!=framePixels())throw std::runtime_error("Merged preview tab strip retained drag feedback pixels at phase "+std::to_string(workspacePhase));

        if(workspacePhase==30)editor->smokeMoveMergedDockLabel(-80);else{editor->smokeFinishDockLabelRepaint();editor->smokePrepareFloatingPreviewRepaint();}return;

      }

      if(workspaceCheck && !modalCheck && workspacePhase>=33 && workspacePhase<=56){

        const int stage=(workspacePhase-33)%3;

        if(stage==0){editor->smokeFloatingPreviewRepaintStep((workspacePhase-33)/3);return;}

        if(stage==1){previewFrame=framePixels();writeSmokeFrame(window->surface(),std::filesystem::u8path(argv[0]).parent_path()/"floating-preview-continuous-incremental.bmp");editor->invalidate();return;}

        if(previewFrame!=framePixels()){writeSmokeFrame(window->surface(),std::filesystem::u8path(argv[0]).parent_path()/"floating-preview-continuous-full.bmp");throw std::runtime_error("Floating preview continuous move retained background pixels at phase "+std::to_string(workspacePhase));}

        if(workspacePhase==56)editor->smokeWorkspaceModalPreview();return;

      }

      if(workspaceCheck)writeSmokeFrame(window->surface(),std::filesystem::u8path(argv[0]).parent_path()/"workspace-modal-smoke.bmp");

      restart.again=false;workspaceTimer.stop();desktop.approved=true;desktop.closeWindow(editor);

    }catch(const std::exception& e){std::ofstream("native-workspace-error.txt")<<e.what();std::exit(1);}});

    if(workspaceCheck || toolParameterDraftCheck || dynamicsDraftCheck || fillDraftCheck || selectionDraftCheck || magicEraserCheck || toolRailCheck || paletteMouseCheck || homeCheck || selectionCheck)workspaceTimer.start();

    const bool smoke=argc>1 && std::string(argv[1])=="--smoke";

    ui::Timer timer(400,editor);

    int phase=0;

    if(smoke) {timer.Tick.connect([&]{try{

      if(phase++==0) {timer.stop();editor->smokeInteraction();editor->smokeResize();editor->smokeStrokePerformance();if(const wchar_t* sample=_wgetenv(L"MOONSPRITE_IMPORT_SMOKE")){editor->smokeOpen(std::filesystem::path(sample));editor->smokeSave(std::filesystem::path(sample).parent_path());editor->smokeRecovery(std::filesystem::path(sample).parent_path());}editor->smokeMenu(0);timer.start();return;}

      if(phase==2) {

        writeSmokeFrame(window->surface(),std::filesystem::u8path(argv[0]).parent_path()/"menu-smoke.bmp");

        editor->smokeMenu(1);return;

      }

      if(phase<10)editor->smokeMenu(2);

      if(phase==3) {

        writeSmokeFrame(window->surface(),std::filesystem::u8path(argv[0]).parent_path()/"smoke.bmp");

        editor->smokePreviewPanel();return;

      }

      if(phase==4) {

        writeSmokeFrame(window->surface(),std::filesystem::u8path(argv[0]).parent_path()/"preview-smoke.bmp");

        editor->smokeRange(false);return;

      }

      if(phase==5) {

        writeSmokeFrame(window->surface(),std::filesystem::u8path(argv[0]).parent_path()/"range-normal-smoke.bmp");editor->smokeRange();return;

      }

      if(phase==6) {

        writeSmokeFrame(window->surface(),std::filesystem::u8path(argv[0]).parent_path()/"range-smoke.bmp");editor->smokeColorPicker();return;

      }

      if(phase==7) {

        writeSmokeFrame(window->surface(),std::filesystem::u8path(argv[0]).parent_path()/"color-picker-smoke.bmp");editor->smokePickerLightBackground();return;

      }

      if(phase==8) {

        writeSmokeFrame(window->surface(),std::filesystem::u8path(argv[0]).parent_path()/"color-roles-alpha-smoke.bmp");editor->smokeDialog();return;

      }

      if(phase==9){writeSmokeFrame(window->surface(),std::filesystem::u8path(argv[0]).parent_path()/"dialog-smoke.bmp");editor->smokeDismissDialog();return;}

      if(phase>=10 && phase<=23){const int index=(phase-10)/2;if(phase%2==0)editor->smokeMenu(0,index);else{writeSmokeFrame(window->surface(),std::filesystem::u8path(argv[0]).parent_path()/("menu-full-"+std::to_string(index)+".bmp"));editor->smokeMenu(1,index);}return;}

      timer.stop();

      desktop.approved=true;desktop.closeWindow(editor);

    }catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());std::ofstream("native-smoke-error.txt")<<e.what();std::exit(1);}});timer.start();}



    const bool nativeSaveCheck=argc>1&&(std::string(argv[1])=="--native-save-check"||std::string(argv[1])=="--backup-save-check");
    ui::Timer nativeSaveTimer(180,editor);
    if(nativeSaveCheck){nativeSaveTimer.Tick.connect([&]{nativeSaveTimer.stop();try{editor->smokeNativeSaveLifecycle();desktop.approved=true;desktop.closeWindow(editor);}catch(const std::exception& e){std::ofstream("build/native-save-error.txt")<<e.what();std::exit(1);}});nativeSaveTimer.start();}



    const bool masksCheck=argc>1&&std::string(argv[1])=="--attached-masks-check";
    ui::Timer masksCheckTimer(200,editor);masksCheckTimer.Tick.connect([&]{masksCheckTimer.stop();try{editor->smokeAttachedMasks();desktop.approved=true;desktop.closeWindow(editor);}catch(const std::exception& e){std::ofstream("native-attached-masks-error.txt")<<e.what();std::exit(1);}});if(masksCheck)masksCheckTimer.start();
    const bool clippingCheck=argc>1&&std::string(argv[1])=="--clipping-mask-check";ui::Timer clippingTimer(200,editor);if(clippingCheck){clippingTimer.Tick.connect([&]{clippingTimer.stop();try{editor->smokeClippingMask();desktop.approved=true;desktop.closeWindow(editor);}catch(const std::exception& e){std::ofstream("native-clipping-mask-error.txt")<<e.what();std::exit(1);}});clippingTimer.start();}
    const bool maskResizeCheck=argc>1&&std::string(argv[1])=="--mask-resize-check";ui::Timer maskResizeTimer(200,editor);if(maskResizeCheck){maskResizeTimer.Tick.connect([&]{maskResizeTimer.stop();try{editor->smokeMaskResize();desktop.approved=true;desktop.closeWindow(editor);}catch(const std::exception& e){std::ofstream("native-mask-resize-error.txt")<<e.what();std::exit(1);}});maskResizeTimer.start();}
    const bool sheetImportCheck=argc>1&&std::string(argv[1])=="--sheet-import-check";ui::Timer sheetImportTimer(200,editor);if(sheetImportCheck){sheetImportTimer.Tick.connect([&]{sheetImportTimer.stop();try{editor->smokeSheetImport();desktop.approved=true;desktop.closeWindow(editor);}catch(const std::exception& e){std::ofstream("native-sheet-import-error.txt")<<e.what();std::exit(1);}});sheetImportTimer.start();}
    const bool homeRecoveryCheck=argc>1&&std::string(argv[1])=="--home-recovery-check";ui::Timer homeRecoveryTimer(220,editor);if(homeRecoveryCheck){homeRecoveryTimer.Tick.connect([&]{homeRecoveryTimer.stop();try{editor->smokeHomeRecoveries();desktop.approved=true;desktop.closeWindow(editor);}catch(const std::exception& e){std::ofstream("build/home-recovery-error.txt")<<e.what();std::exit(1);}});homeRecoveryTimer.start();}
    const bool recentProjectsCheck=argc>1&&std::string(argv[1])=="--recent-projects-check";ui::Timer recentProjectsTimer(220,editor);if(recentProjectsCheck){recentProjectsTimer.Tick.connect([&]{recentProjectsTimer.stop();try{editor->smokeRecentProjects();desktop.approved=true;desktop.closeWindow(editor);}catch(const std::exception& e){std::ofstream("native-recent-projects-error.txt")<<e.what();std::exit(1);}});recentProjectsTimer.start();}
    const bool homeSectionsCheck=argc>1&&std::string(argv[1])=="--home-sections-check";ui::Timer homeSectionsTimer(220,editor);if(homeSectionsCheck){homeSectionsTimer.Tick.connect([&]{homeSectionsTimer.stop();try{editor->smokeHomeSections();desktop.approved=true;desktop.closeWindow(editor);}catch(const std::exception& e){std::ofstream("native-home-sections-error.txt")<<e.what();std::exit(1);}});homeSectionsTimer.start();}
    const bool homeBannerCheck=argc>1&&std::string(argv[1])=="--home-banner-check";int homeBannerPhase=0;ui::Timer homeBannerTimer(220,editor);if(homeBannerCheck){homeBannerTimer.Tick.connect([&]{homeBannerTimer.stop();try{if(homeBannerPhase++==0){editor->smokeHomeBanner();homeBannerTimer.start();return;}writeSmokeFrame(window->surface(),std::filesystem::u8path(argv[0]).parent_path()/"home-banner-smoke.bmp");desktop.approved=true;desktop.closeWindow(editor);}catch(const std::exception& e){std::ofstream("native-home-banner-error.txt")<<e.what();std::exit(1);}});homeBannerTimer.start();}
    const bool galleryCheck=argc>1&&std::string(argv[1])=="--gallery-check";int galleryPhase=0;ui::Timer galleryTimer(220,editor);if(galleryCheck){galleryTimer.Tick.connect([&]{galleryTimer.stop();try{if(galleryPhase++==0){editor->smokeGallery();galleryTimer.start();return;}writeSmokeFrame(window->surface(),std::filesystem::u8path(argv[0]).parent_path()/"gallery-smoke.bmp");desktop.approved=true;desktop.closeWindow(editor);}catch(const std::exception& e){std::ofstream("native-gallery-error.txt")<<e.what();std::exit(1);}});galleryTimer.start();}
    const bool homeAnnouncementsCheck=argc>1&&std::string(argv[1])=="--home-announcements-check";int homeAnnouncementsPhase=0;ui::Timer homeAnnouncementsTimer(200,editor);if(homeAnnouncementsCheck){homeAnnouncementsTimer.Tick.connect([&]{homeAnnouncementsTimer.stop();try{if(homeAnnouncementsPhase==0){editor->smokeHomeAnnouncements(0);++homeAnnouncementsPhase;homeAnnouncementsTimer.start();return;}if(homeAnnouncementsPhase==1){writeSmokeFrame(window->surface(),std::filesystem::u8path(argv[0]).parent_path()/"home-announcements-smoke.bmp");editor->smokeHomeAnnouncements(1);++homeAnnouncementsPhase;homeAnnouncementsTimer.start();return;}writeSmokeFrame(window->surface(),std::filesystem::u8path(argv[0]).parent_path()/"home-announcements-short-smoke.bmp");desktop.approved=true;desktop.closeWindow(editor);}catch(const std::exception& e){std::ofstream("native-home-announcements-error.txt")<<e.what();std::exit(1);}});homeAnnouncementsTimer.start();}
    const bool releaseNotesCheck=argc>1&&std::string(argv[1])=="--release-notes-check";
    bool releaseAutomation=false;for(int i=1;i<argc;++i)if(std::string(argv[i]).rfind("--",0)==0)releaseAutomation=true;
    ui::Timer releaseNoticeTimer(240,editor);releaseNoticeTimer.Tick.connect([&]{releaseNoticeTimer.stop();if(releaseNotesCheck){try{editor->smokeReleaseNotes();desktop.approved=true;desktop.closeWindow(editor);}catch(const std::exception& e){std::ofstream("native-release-notes-error.txt")<<e.what();std::exit(1);}}else if(!releaseAutomation){editor->showReleaseNoticeOnce();}});if(releaseNotesCheck||!releaseAutomation)releaseNoticeTimer.start();
    manager.run();

    manager.removeMessageFilter(ui::kSetCursorMessage,&manager);manager.removeMessageFilter(ui::kFocusLeaveMessage,&manager);

    for(const auto type:{ui::kMouseDownMessage,ui::kMouseMoveMessage,ui::kMouseEnterMessage,ui::kMouseLeaveMessage,ui::kMouseWheelMessage}) manager.removeMessageFilter(type,&manager);

    return 0;

  } catch(const std::exception& e) {
    if(argc>1&&(std::string(argv[1])=="--import-legacy-data"||std::string(argv[1])=="--background-grid-check"||std::string(argv[1])=="--workspace-builtins-check")){std::fprintf(stderr,"%s\n",e.what());return 1;}
    if(failureRecorder){failureRecorder->record("error","native.unhandled",{{"message",std::string(e.what())}});failureRecorder->flush();}else{diagnostics::recordGlobal("error","native.unhandled",{{"message",std::string(e.what())}});if(auto recorder=diagnostics::global())recorder->flush();}

    if(argc>1 && (std::string(argv[1])=="--deselect-check" || std::string(argv[1])=="--focus-resume-check" || std::string(argv[1])=="--selection-check" || std::string(argv[1])=="--smoke" || std::string(argv[1])=="--home-check" || std::string(argv[1])=="--palette-mouse-check" || std::string(argv[1])=="--workspace-check" || std::string(argv[1])=="--layer-context-check" || std::string(argv[1])=="--layers-check" || std::string(argv[1])=="--skin-resize-check" || std::string(argv[1])=="--animation-check" || std::string(argv[1])=="--docking-check")) {std::ofstream("native-smoke-error.txt")<<e.what();std::fprintf(stderr,"%s\n",e.what());return 1;}

    MessageBoxA(nullptr,e.what(),"MoonSprite native startup error",MB_OK|MB_ICONERROR); return 1;

  }

}
