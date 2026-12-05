#include "editor.h"
#include "native_ui_motion_layers.h"
#include "native_app_luminance.h"
#include "ui/message_loop.h"
#include "ui_frame_capture.h"
#include "release_notes_dialog.h"
namespace moon::editor {
void Editor::showLatestRelease(std::size_t index,bool verify){
 if(pending_!=Pending::None||index>=releases::all().size())return;
 releaseNotesLastOpened_=index;
 configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));
 ReleaseNotesDialog popup(font_,skin_,toolIcons_,releases::all()[index],runtimePreferences_.index("general.language.Select"),preferencesLanguage(*this));popup.setDisplay(display(),false);
 const auto file=palettePreferencePath().parent_path()/"latest-release-layout-v1.txt";gfx::Rect geometry;bool readable=true;
 if(!smoke_)try{if(std::filesystem::exists(file)){std::ifstream in(file);std::string tag;int x,y,w,h;if(!(in>>tag>>x>>y>>w>>h)||tag!="latest-release-layout-v1"||w<1||h<1||w>32768||h>32768)throw std::runtime_error("Invalid release notes window geometry");geometry={x,y,w,h};}}catch(const std::exception& e){readable=false;status_=U"更新日志窗口布局读取失败："+unicodeText(e.what());}
 const auto area=bounds();const auto minimum=popup.minimumDialogSize(geometry.w);const int availableW=std::max(minimum.w,area.w-12*uiScale),availableH=std::max(minimum.h,area.h-12*uiScale);
 if(geometry.isEmpty()){geometry.w=std::min(720*uiScale,availableW);geometry.h=std::min(620*uiScale,availableH);geometry.x=area.center().x-geometry.w/2;geometry.y=area.center().y-geometry.h/2;}
 geometry.w=std::clamp(geometry.w,minimum.w,std::min(820*uiScale,availableW));geometry.h=std::clamp(geometry.h,minimum.h,std::min(800*uiScale,availableH));geometry.x=std::clamp(geometry.x,area.x,std::max(area.x,area.x2()-geometry.w));geometry.y=std::clamp(geometry.y,area.y,std::max(area.y,area.y2()-geometry.h));popup.setBounds(geometry);
 ui::Timer timer(120,&popup);std::exception_ptr failure;int stage=0;
 if(verify){timer.Tick.connect([&]{try{if(stage++==0){popup.smokeLanguage();homeAnnouncements_->smokeLanguage();int count=0;for(const auto& section:releases::all()[index].sections)count+=int(section.items.size());if(popup.version()!=releases::all()[index].version||popup.itemCount()!=count)throw std::runtime_error("Release notes actual selected version and complete content");writeSmokeFrame(popup.display()->nativeSurface().get(),assets_.parent_path()/(index==0?"release-notes-smoke.bmp":"release-notes-historical-smoke.bmp"));auto r=popup.bounds();r.w=minimum.w;r.h=minimum.h;popup.setBounds(r);popup.smokeScroll();if(index==0&&popup.scroll()<=0)throw std::runtime_error("Release notes narrow body keyboard scrolling");return;}timer.stop();if(index==0)writeSmokeFrame(popup.display()->nativeSurface().get(),assets_.parent_path()/"release-notes-narrow-smoke.bmp");popup.smokeDone();}catch(...){failure=std::current_exception();timer.stop();popup.closeWindow(nullptr);}});timer.start();}
 popup.focusContent();popup.openWindowInForeground();timer.stop();
 if(!smoke_&&readable)try{const auto r=popup.bounds();const auto text=std::string("latest-release-layout-v1 ")+std::to_string(r.x)+" "+std::to_string(r.y)+" "+std::to_string(r.w)+" "+std::to_string(r.h)+"\n";writeExportBytesAtomic(file,{text.begin(),text.end()});}catch(const std::exception& e){status_=U"更新日志窗口布局保存失败："+unicodeText(e.what());}
 requestFocus();refresh();if(failure)std::rethrow_exception(failure);
}
void Editor::showReleaseNoticeOnce(){
 if(smoke_||releaseNoticeHandled_||pending_!=Pending::None)return;releaseNoticeHandled_=true;
 // The version is the embedded LEGACY announcement identity, not the native build version.
 try{const auto file=palettePreferencePath().parent_path()/releases::seenKey;
 auto read=[&](){std::ifstream in(file,std::ios::binary);if(!in)return std::string{};std::string text((std::istreambuf_iterator<char>(in)),{});if(in.bad())throw std::runtime_error("Cannot read release notice marker");return text;};
 auto write=[&](const std::string& value){writeExportBytesAtomic(file,{value.begin(),value.end()});};
 if(releases::shouldShow(releases::all().front().version,read,write))showLatestRelease();
 }catch(const std::exception& e){status_=U"更新日志提示不可用："+unicodeText(e.what());}
}
void Editor::smokeReleaseNotes(){smoke_=true;pending_=Pending::None;documentOpen_=false;homeOpen_=true;refresh();if(!menuCommands_.connected("openLatestRelease")||!menuCommands_.enabled("openLatestRelease"))throw std::runtime_error("Release notes real help menu available without document");const auto before=currentDocument().historyPosition(),revision=currentDocument().revision();std::string seen;int writes=0;auto read=[&]{return seen;};auto write=[&](const std::string& value){seen=value;++writes;};if(!releases::shouldShow(releases::all()[0].version,read,write)||releases::shouldShow(releases::all()[0].version,read,write)||writes!=1)throw std::runtime_error("Release announcement once-per-version policy");const int previousLocale=runtimePreferences_.index("general.language.Select");for(int locale=0;locale<9;++locale){runtimePreferences_.set("general.language.Select",std::to_string(locale));refresh();releaseNotesVerify_=true;menuCommands_.invoke("openLatestRelease");releaseNotesVerify_=false;showLatestRelease(1,true);}runtimePreferences_.set("general.language.Select",std::to_string(previousLocale));configurePreferencesLanguage(*this,assets_,previousLocale);refresh();if(before!=currentDocument().historyPosition()||revision!=currentDocument().revision())throw std::runtime_error("Release notes must not change project");}
void Editor::smokeHomeAnnouncements(int phase){
 smoke_=true;pending_=Pending::None;homeOpen_=true;documentOpen_=false;refresh();
 if(!homeAnnouncements_)throw std::runtime_error("Missing home resource viewport");
 const auto revision=currentDocument().revision();
 for(auto child:homeAnnouncements_->children())if(auto card=dynamic_cast<HomeAnnouncementButton*>(child);card&&card->isVisible())throw std::runtime_error("Removed home announcement remains visible");
 if(homeActions_[3]->isVisible()||homeActions_[4]->isVisible())throw std::runtime_error("Removed home guide/tips remain visible");
 homeAnnouncements_->scrollEnd();layoutHome();
 if(!homeAnnouncements_->bounds().contains(homeActions_[5]->bounds()))throw std::runtime_error("Steam action unreachable after home news removal");
 if(currentDocument().revision()!=revision)throw std::runtime_error("Home resource scroll altered project");
 invalidate();
}

}
