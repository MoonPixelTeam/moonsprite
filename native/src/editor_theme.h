#pragma once
#include <string>
#include <cstdint>
namespace moon::preferences {struct RuntimeSettings;}
namespace moon::editor {
class Editor;
void initializeRuntimeTheme(Editor&);
bool runtimeThemeSelectionAvailable(Editor&);
void chooseRuntimeTheme(Editor&,const std::string&);
void restoreRuntimeThemeColors(Editor&,const std::string&);
void beginRuntimeThemeDraft(Editor&);
void endRuntimeThemeDraft(Editor&);
void applyRuntimeTheme(Editor&);
void syncRuntimeThemeControls(Editor&);
void followRuntimeThemeDraft(Editor&);
void overrideRuntimeThemeColor(Editor&,const std::string&,std::uint32_t);
void prepareRuntimeThemeSave(Editor&,preferences::RuntimeSettings&);
void persistIndependentThemeColors(Editor&,bool onion);
void disposeRuntimeTheme(Editor&);
void smokeRuntimeThemes(Editor&);
void smokeAppLuminance(Editor&);
void smokeToolIconSize(Editor&);
void smokeInterfaceScale(Editor&);
}
