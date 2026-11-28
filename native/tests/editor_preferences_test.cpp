#include "editor_preferences.h"
#include <iostream>
#include <stdexcept>
using namespace moon::preferences;
void check(bool value){if(!value)throw std::runtime_error("Editor preference regression");}
int main(){try{
 // Actual first independent save oracle; final normalization fills absent roles.
 {using Colors=RuntimeSettings::ThemeVisualOverrides;const Colors dark={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",2405190981u},{"customGrid",4294901760u},{"onionPrevious",4283454447u},{"onionNext",4294932777u},{"symmetryAxis",4294901760u}};
 { // dark/onionPrevious
 RuntimeSettings state;state.set("theme.activeThemeId","dark");
 const Colors current={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",2405190981u},{"customGrid",4294901760u},{"onionPrevious",740365835u},{"onionNext",4294932777u},{"symmetryAxis",4294901760u}}, defaults={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",2405190981u},{"customGrid",4294901760u},{"onionPrevious",4283454447u},{"onionNext",4294932777u},{"symmetryAxis",4294901760u}}, expected={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",2405190981u},{"customGrid",4294901760u},{"onionPrevious",740365835u},{"onionNext",4294932777u},{"symmetryAxis",4294901760u}};
 state.inferSavedThemeColors(current,defaults,dark);check(state.themeVisualOverrides==expected);
 std::istringstream saved(state.encode());auto reopened=RuntimeSettings::decode(saved);check(reopened.themeVisualOverrides==expected);
 reopened.inferSavedThemeColors(expected,defaults,dark);check(reopened.themeVisualOverrides==expected);
 }
 { // dark/onionNext
 RuntimeSettings state;state.set("theme.activeThemeId","dark");
 const Colors current={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",2405190981u},{"customGrid",4294901760u},{"onionPrevious",4283454447u},{"onionNext",740365835u},{"symmetryAxis",4294901760u}}, defaults={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",2405190981u},{"customGrid",4294901760u},{"onionPrevious",4283454447u},{"onionNext",4294932777u},{"symmetryAxis",4294901760u}}, expected={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",2405190981u},{"customGrid",4294901760u},{"onionPrevious",4283454447u},{"onionNext",740365835u},{"symmetryAxis",4294901760u}};
 state.inferSavedThemeColors(current,defaults,dark);check(state.themeVisualOverrides==expected);
 std::istringstream saved(state.encode());auto reopened=RuntimeSettings::decode(saved);check(reopened.themeVisualOverrides==expected);
 reopened.inferSavedThemeColors(expected,defaults,dark);check(reopened.themeVisualOverrides==expected);
 }
 { // dark/symmetryAxis
 RuntimeSettings state;state.set("theme.activeThemeId","dark");
 const Colors current={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",2405190981u},{"customGrid",4294901760u},{"onionPrevious",4283454447u},{"onionNext",4294932777u},{"symmetryAxis",740365835u}}, defaults={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",2405190981u},{"customGrid",4294901760u},{"onionPrevious",4283454447u},{"onionNext",4294932777u},{"symmetryAxis",4294901760u}}, expected={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",2405190981u},{"customGrid",4294901760u},{"onionPrevious",4283454447u},{"onionNext",4294932777u},{"symmetryAxis",740365835u}};
 state.inferSavedThemeColors(current,defaults,dark);check(state.themeVisualOverrides==expected);
 std::istringstream saved(state.encode());auto reopened=RuntimeSettings::decode(saved);check(reopened.themeVisualOverrides==expected);
 reopened.inferSavedThemeColors(expected,defaults,dark);check(reopened.themeVisualOverrides==expected);
 }
 { // light/onionPrevious
 RuntimeSettings state;state.set("theme.activeThemeId","light");
 const Colors current={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",2525921399u},{"customGrid",4294901760u},{"onionPrevious",740365835u},{"onionNext",4291977503u},{"symmetryAxis",4294901760u}}, defaults={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",2525921399u},{"customGrid",4294901760u},{"onionPrevious",4281677773u},{"onionNext",4291977503u},{"symmetryAxis",4294901760u}}, expected={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",2405190981u},{"customGrid",4294901760u},{"onionPrevious",740365835u},{"onionNext",4294932777u},{"symmetryAxis",4294901760u}};
 state.inferSavedThemeColors(current,defaults,dark);check(state.themeVisualOverrides==expected);
 std::istringstream saved(state.encode());auto reopened=RuntimeSettings::decode(saved);check(reopened.themeVisualOverrides==expected);
 reopened.inferSavedThemeColors(expected,defaults,dark);check(reopened.themeVisualOverrides==expected);
 }
 { // light/onionNext
 RuntimeSettings state;state.set("theme.activeThemeId","light");
 const Colors current={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",2525921399u},{"customGrid",4294901760u},{"onionPrevious",4281677773u},{"onionNext",740365835u},{"symmetryAxis",4294901760u}}, defaults={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",2525921399u},{"customGrid",4294901760u},{"onionPrevious",4281677773u},{"onionNext",4291977503u},{"symmetryAxis",4294901760u}}, expected={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",2405190981u},{"customGrid",4294901760u},{"onionPrevious",4283454447u},{"onionNext",740365835u},{"symmetryAxis",4294901760u}};
 state.inferSavedThemeColors(current,defaults,dark);check(state.themeVisualOverrides==expected);
 std::istringstream saved(state.encode());auto reopened=RuntimeSettings::decode(saved);check(reopened.themeVisualOverrides==expected);
 reopened.inferSavedThemeColors(expected,defaults,dark);check(reopened.themeVisualOverrides==expected);
 }
 { // light/symmetryAxis
 RuntimeSettings state;state.set("theme.activeThemeId","light");
 const Colors current={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",2525921399u},{"customGrid",4294901760u},{"onionPrevious",4281677773u},{"onionNext",4291977503u},{"symmetryAxis",740365835u}}, defaults={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",2525921399u},{"customGrid",4294901760u},{"onionPrevious",4281677773u},{"onionNext",4291977503u},{"symmetryAxis",4294901760u}}, expected={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",2405190981u},{"customGrid",4294901760u},{"onionPrevious",4283454447u},{"onionNext",4294932777u},{"symmetryAxis",740365835u}};
 state.inferSavedThemeColors(current,defaults,dark);check(state.themeVisualOverrides==expected);
 std::istringstream saved(state.encode());auto reopened=RuntimeSettings::decode(saved);check(reopened.themeVisualOverrides==expected);
 reopened.inferSavedThemeColors(expected,defaults,dark);check(reopened.themeVisualOverrides==expected);
 }
 { // mint/onionPrevious
 RuntimeSettings state;state.set("theme.activeThemeId","mint");
 const Colors current={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",2445002135u},{"customGrid",4294901760u},{"onionPrevious",740365835u},{"onionNext",4287670584u},{"symmetryAxis",4294901760u}}, defaults={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",2445002135u},{"customGrid",4294901760u},{"onionPrevious",4284310236u},{"onionNext",4287670584u},{"symmetryAxis",4294901760u}}, expected={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",2405190981u},{"customGrid",4294901760u},{"onionPrevious",740365835u},{"onionNext",4294932777u},{"symmetryAxis",4294901760u}};
 state.inferSavedThemeColors(current,defaults,dark);check(state.themeVisualOverrides==expected);
 std::istringstream saved(state.encode());auto reopened=RuntimeSettings::decode(saved);check(reopened.themeVisualOverrides==expected);
 reopened.inferSavedThemeColors(expected,defaults,dark);check(reopened.themeVisualOverrides==expected);
 }
 { // mint/onionNext
 RuntimeSettings state;state.set("theme.activeThemeId","mint");
 const Colors current={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",2445002135u},{"customGrid",4294901760u},{"onionPrevious",4284310236u},{"onionNext",740365835u},{"symmetryAxis",4294901760u}}, defaults={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",2445002135u},{"customGrid",4294901760u},{"onionPrevious",4284310236u},{"onionNext",4287670584u},{"symmetryAxis",4294901760u}}, expected={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",2405190981u},{"customGrid",4294901760u},{"onionPrevious",4283454447u},{"onionNext",740365835u},{"symmetryAxis",4294901760u}};
 state.inferSavedThemeColors(current,defaults,dark);check(state.themeVisualOverrides==expected);
 std::istringstream saved(state.encode());auto reopened=RuntimeSettings::decode(saved);check(reopened.themeVisualOverrides==expected);
 reopened.inferSavedThemeColors(expected,defaults,dark);check(reopened.themeVisualOverrides==expected);
 }
 { // mint/symmetryAxis
 RuntimeSettings state;state.set("theme.activeThemeId","mint");
 const Colors current={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",2445002135u},{"customGrid",4294901760u},{"onionPrevious",4284310236u},{"onionNext",4287670584u},{"symmetryAxis",740365835u}}, defaults={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",2445002135u},{"customGrid",4294901760u},{"onionPrevious",4284310236u},{"onionNext",4287670584u},{"symmetryAxis",4294901760u}}, expected={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",2405190981u},{"customGrid",4294901760u},{"onionPrevious",4283454447u},{"onionNext",4294932777u},{"symmetryAxis",740365835u}};
 state.inferSavedThemeColors(current,defaults,dark);check(state.themeVisualOverrides==expected);
 std::istringstream saved(state.encode());auto reopened=RuntimeSettings::decode(saved);check(reopened.themeVisualOverrides==expected);
 reopened.inferSavedThemeColors(expected,defaults,dark);check(reopened.themeVisualOverrides==expected);
 }
 }
 // Exact actual legacy full-save oracle: dark/light/mint x absent/empty/sparse/restore.
 {using Colors=RuntimeSettings::ThemeVisualOverrides;
 const Colors dark={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",2405190981u},{"customGrid",4294901760u},{"onionPrevious",4283454447u},{"onionNext",4294932777u},{"symmetryAxis",4294901760u}};
 { // dark/none
 RuntimeSettings state;state.set("theme.activeThemeId","dark");
 const Colors current={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",2405190981u},{"customGrid",4294901760u},{"onionPrevious",4283454447u},{"onionNext",4294932777u},{"symmetryAxis",4294901760u}}, defaults={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",2405190981u},{"customGrid",4294901760u},{"onionPrevious",4283454447u},{"onionNext",4294932777u},{"symmetryAxis",4294901760u}}, expected={};
 state.inferSavedThemeColors(current,defaults,dark);check(state.themeVisualOverrides==expected&&!state.values.count("theme.visualOverridesObject"));
 std::istringstream saved(state.encode());auto reopened=RuntimeSettings::decode(saved);check(reopened.themeVisualOverrides==expected);
 reopened.inferSavedThemeColors(current,defaults,dark);check(reopened.themeVisualOverrides==expected);
 }
 { // dark/empty
 RuntimeSettings state;state.set("theme.activeThemeId","dark");
 state.values["theme.visualOverridesObject"]="true";
 const Colors current={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",2405190981u},{"customGrid",4294901760u},{"onionPrevious",4283454447u},{"onionNext",4294932777u},{"symmetryAxis",4294901760u}}, defaults={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",2405190981u},{"customGrid",4294901760u},{"onionPrevious",4283454447u},{"onionNext",4294932777u},{"symmetryAxis",4294901760u}}, expected={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",2405190981u},{"customGrid",4294901760u},{"onionPrevious",4283454447u},{"onionNext",4294932777u},{"symmetryAxis",4294901760u}};
 state.inferSavedThemeColors(current,defaults,dark);check(state.themeVisualOverrides==expected&&!state.values.count("theme.visualOverridesObject"));
 std::istringstream saved(state.encode());auto reopened=RuntimeSettings::decode(saved);check(reopened.themeVisualOverrides==expected);
 reopened.inferSavedThemeColors(current,defaults,dark);check(reopened.themeVisualOverrides==expected);
 }
 { // dark/pixelGrid
 RuntimeSettings state;state.set("theme.activeThemeId","dark");
 state.themeVisualOverrides=Colors{{"pixelGrid",740365835u}};
 const Colors current={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",740365835u},{"customGrid",4294901760u},{"onionPrevious",4283454447u},{"onionNext",4294932777u},{"symmetryAxis",4294901760u}}, defaults={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",2405190981u},{"customGrid",4294901760u},{"onionPrevious",4283454447u},{"onionNext",4294932777u},{"symmetryAxis",4294901760u}}, expected={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",740365835u},{"customGrid",4294901760u},{"onionPrevious",4283454447u},{"onionNext",4294932777u},{"symmetryAxis",4294901760u}};
 state.inferSavedThemeColors(current,defaults,dark);check(state.themeVisualOverrides==expected&&!state.values.count("theme.visualOverridesObject"));
 std::istringstream saved(state.encode());auto reopened=RuntimeSettings::decode(saved);check(reopened.themeVisualOverrides==expected);
 reopened.inferSavedThemeColors(current,defaults,dark);check(reopened.themeVisualOverrides==expected);
 }
 { // dark/restorePixelGrid
 RuntimeSettings state;state.set("theme.activeThemeId","dark");
 state.values["theme.visualOverridesObject"]="true";
 const Colors current={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",2405190981u},{"customGrid",4294901760u},{"onionPrevious",4283454447u},{"onionNext",4294932777u},{"symmetryAxis",4294901760u}}, defaults={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",2405190981u},{"customGrid",4294901760u},{"onionPrevious",4283454447u},{"onionNext",4294932777u},{"symmetryAxis",4294901760u}}, expected={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",2405190981u},{"customGrid",4294901760u},{"onionPrevious",4283454447u},{"onionNext",4294932777u},{"symmetryAxis",4294901760u}};
 state.inferSavedThemeColors(current,defaults,dark);check(state.themeVisualOverrides==expected&&!state.values.count("theme.visualOverridesObject"));
 std::istringstream saved(state.encode());auto reopened=RuntimeSettings::decode(saved);check(reopened.themeVisualOverrides==expected);
 reopened.inferSavedThemeColors(current,defaults,dark);check(reopened.themeVisualOverrides==expected);
 }
 { // light/none
 RuntimeSettings state;state.set("theme.activeThemeId","light");
 const Colors current={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",2525921399u},{"customGrid",4294901760u},{"onionPrevious",4281677773u},{"onionNext",4291977503u},{"symmetryAxis",4294901760u}}, defaults={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",2525921399u},{"customGrid",4294901760u},{"onionPrevious",4281677773u},{"onionNext",4291977503u},{"symmetryAxis",4294901760u}}, expected={};
 state.inferSavedThemeColors(current,defaults,dark);check(state.themeVisualOverrides==expected&&!state.values.count("theme.visualOverridesObject"));
 std::istringstream saved(state.encode());auto reopened=RuntimeSettings::decode(saved);check(reopened.themeVisualOverrides==expected);
 reopened.inferSavedThemeColors(current,defaults,dark);check(reopened.themeVisualOverrides==expected);
 }
 { // light/empty
 RuntimeSettings state;state.set("theme.activeThemeId","light");
 state.values["theme.visualOverridesObject"]="true";
 const Colors current={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",2525921399u},{"customGrid",4294901760u},{"onionPrevious",4281677773u},{"onionNext",4291977503u},{"symmetryAxis",4294901760u}}, defaults={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",2525921399u},{"customGrid",4294901760u},{"onionPrevious",4281677773u},{"onionNext",4291977503u},{"symmetryAxis",4294901760u}}, expected={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",2525921399u},{"customGrid",4294901760u},{"onionPrevious",4281677773u},{"onionNext",4291977503u},{"symmetryAxis",4294901760u}};
 state.inferSavedThemeColors(current,defaults,dark);check(state.themeVisualOverrides==expected&&!state.values.count("theme.visualOverridesObject"));
 std::istringstream saved(state.encode());auto reopened=RuntimeSettings::decode(saved);check(reopened.themeVisualOverrides==expected);
 reopened.inferSavedThemeColors(current,defaults,dark);check(reopened.themeVisualOverrides==expected);
 }
 { // light/pixelGrid
 RuntimeSettings state;state.set("theme.activeThemeId","light");
 state.themeVisualOverrides=Colors{{"pixelGrid",740365835u}};
 const Colors current={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",740365835u},{"customGrid",4294901760u},{"onionPrevious",4281677773u},{"onionNext",4291977503u},{"symmetryAxis",4294901760u}}, defaults={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",2525921399u},{"customGrid",4294901760u},{"onionPrevious",4281677773u},{"onionNext",4291977503u},{"symmetryAxis",4294901760u}}, expected={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",740365835u},{"customGrid",4294901760u},{"onionPrevious",4281677773u},{"onionNext",4291977503u},{"symmetryAxis",4294901760u}};
 state.inferSavedThemeColors(current,defaults,dark);check(state.themeVisualOverrides==expected&&!state.values.count("theme.visualOverridesObject"));
 std::istringstream saved(state.encode());auto reopened=RuntimeSettings::decode(saved);check(reopened.themeVisualOverrides==expected);
 reopened.inferSavedThemeColors(current,defaults,dark);check(reopened.themeVisualOverrides==expected);
 }
 { // light/restorePixelGrid
 RuntimeSettings state;state.set("theme.activeThemeId","light");
 state.values["theme.visualOverridesObject"]="true";
 const Colors current={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",2525921399u},{"customGrid",4294901760u},{"onionPrevious",4281677773u},{"onionNext",4291977503u},{"symmetryAxis",4294901760u}}, defaults={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",2525921399u},{"customGrid",4294901760u},{"onionPrevious",4281677773u},{"onionNext",4291977503u},{"symmetryAxis",4294901760u}}, expected={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",2525921399u},{"customGrid",4294901760u},{"onionPrevious",4281677773u},{"onionNext",4291977503u},{"symmetryAxis",4294901760u}};
 state.inferSavedThemeColors(current,defaults,dark);check(state.themeVisualOverrides==expected&&!state.values.count("theme.visualOverridesObject"));
 std::istringstream saved(state.encode());auto reopened=RuntimeSettings::decode(saved);check(reopened.themeVisualOverrides==expected);
 reopened.inferSavedThemeColors(current,defaults,dark);check(reopened.themeVisualOverrides==expected);
 }
 { // mint/none
 RuntimeSettings state;state.set("theme.activeThemeId","mint");
 const Colors current={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",2445002135u},{"customGrid",4294901760u},{"onionPrevious",4284310236u},{"onionNext",4287670584u},{"symmetryAxis",4294901760u}}, defaults={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",2445002135u},{"customGrid",4294901760u},{"onionPrevious",4284310236u},{"onionNext",4287670584u},{"symmetryAxis",4294901760u}}, expected={};
 state.inferSavedThemeColors(current,defaults,dark);check(state.themeVisualOverrides==expected&&!state.values.count("theme.visualOverridesObject"));
 std::istringstream saved(state.encode());auto reopened=RuntimeSettings::decode(saved);check(reopened.themeVisualOverrides==expected);
 reopened.inferSavedThemeColors(current,defaults,dark);check(reopened.themeVisualOverrides==expected);
 }
 { // mint/empty
 RuntimeSettings state;state.set("theme.activeThemeId","mint");
 state.values["theme.visualOverridesObject"]="true";
 const Colors current={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",2445002135u},{"customGrid",4294901760u},{"onionPrevious",4284310236u},{"onionNext",4287670584u},{"symmetryAxis",4294901760u}}, defaults={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",2445002135u},{"customGrid",4294901760u},{"onionPrevious",4284310236u},{"onionNext",4287670584u},{"symmetryAxis",4294901760u}}, expected={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",2445002135u},{"customGrid",4294901760u},{"onionPrevious",4284310236u},{"onionNext",4287670584u},{"symmetryAxis",4294901760u}};
 state.inferSavedThemeColors(current,defaults,dark);check(state.themeVisualOverrides==expected&&!state.values.count("theme.visualOverridesObject"));
 std::istringstream saved(state.encode());auto reopened=RuntimeSettings::decode(saved);check(reopened.themeVisualOverrides==expected);
 reopened.inferSavedThemeColors(current,defaults,dark);check(reopened.themeVisualOverrides==expected);
 }
 { // mint/pixelGrid
 RuntimeSettings state;state.set("theme.activeThemeId","mint");
 state.themeVisualOverrides=Colors{{"pixelGrid",740365835u}};
 const Colors current={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",740365835u},{"customGrid",4294901760u},{"onionPrevious",4284310236u},{"onionNext",4287670584u},{"symmetryAxis",4294901760u}}, defaults={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",2445002135u},{"customGrid",4294901760u},{"onionPrevious",4284310236u},{"onionNext",4287670584u},{"symmetryAxis",4294901760u}}, expected={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",740365835u},{"customGrid",4294901760u},{"onionPrevious",4284310236u},{"onionNext",4287670584u},{"symmetryAxis",4294901760u}};
 state.inferSavedThemeColors(current,defaults,dark);check(state.themeVisualOverrides==expected&&!state.values.count("theme.visualOverridesObject"));
 std::istringstream saved(state.encode());auto reopened=RuntimeSettings::decode(saved);check(reopened.themeVisualOverrides==expected);
 reopened.inferSavedThemeColors(current,defaults,dark);check(reopened.themeVisualOverrides==expected);
 }
 { // mint/restorePixelGrid
 RuntimeSettings state;state.set("theme.activeThemeId","mint");
 state.values["theme.visualOverridesObject"]="true";
 const Colors current={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",2445002135u},{"customGrid",4294901760u},{"onionPrevious",4284310236u},{"onionNext",4287670584u},{"symmetryAxis",4294901760u}}, defaults={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",2445002135u},{"customGrid",4294901760u},{"onionPrevious",4284310236u},{"onionNext",4287670584u},{"symmetryAxis",4294901760u}}, expected={{"checkerLight",4290822336u},{"checkerDark",4286611584u},{"pixelGrid",2445002135u},{"customGrid",4294901760u},{"onionPrevious",4284310236u},{"onionNext",4287670584u},{"symmetryAxis",4294901760u}};
 state.inferSavedThemeColors(current,defaults,dark);check(state.themeVisualOverrides==expected&&!state.values.count("theme.visualOverridesObject"));
 std::istringstream saved(state.encode());auto reopened=RuntimeSettings::decode(saved);check(reopened.themeVisualOverrides==expected);
 reopened.inferSavedThemeColors(current,defaults,dark);check(reopened.themeVisualOverrides==expected);
 }
 }
 // Missing provenance and explicit empty overrides have different follow-system semantics.
 RuntimeSettings freshTheme;check(freshTheme.themeVisualOverrides&&freshTheme.themeVisualOverrides->empty());
 std::istringstream freshThemeDisk(freshTheme.encode());check(RuntimeSettings::decode(freshThemeDisk).themeVisualOverrides==freshTheme.themeVisualOverrides);
 std::istringstream oldThemeDisk("MoonSprite editor-preferences 1\n");check(!RuntimeSettings::decode(oldThemeDisk).themeVisualOverrides);
 RuntimeSettings oldTheme;oldTheme.themeVisualOverrides.reset();std::istringstream oldThemeAgain(oldTheme.encode());check(!RuntimeSettings::decode(oldThemeAgain).themeVisualOverrides);
 RuntimeSettings explicitTheme;explicitTheme.themeVisualOverrides=RuntimeSettings::ThemeVisualOverrides{};
 std::istringstream emptyThemeDisk(explicitTheme.encode());const auto emptyTheme=RuntimeSettings::decode(emptyThemeDisk);check(emptyTheme.themeVisualOverrides&&emptyTheme.themeVisualOverrides->empty());
 explicitTheme.themeVisualOverrides=RuntimeSettings::ThemeVisualOverrides{{"checkerLight",0u},{"checkerDark",0xffffffffu},{"pixelGrid",0x78123456u},{"customGrid",0xff112233u},{"onionPrevious",1u},{"onionNext",0x80abcdefu},{"symmetryAxis",0x40000000u}};
 explicitTheme.set("theme.activeThemeId","mint");explicitTheme.set("theme.followSystem","true");
 std::istringstream visualDisk(explicitTheme.encode());auto visualLoaded=RuntimeSettings::decode(visualDisk);
 check(visualLoaded.themeVisualOverrides==explicitTheme.themeVisualOverrides&&visualLoaded.get("theme.activeThemeId")=="mint"&&visualLoaded.flag("theme.followSystem"));
 visualLoaded.themeVisualOverrides->erase("pixelGrid");std::istringstream removedVisualDisk(visualLoaded.encode());auto removedVisual=RuntimeSettings::decode(removedVisualDisk);check(removedVisual.themeVisualOverrides&&!removedVisual.themeVisualOverrides->count("pixelGrid")&&removedVisual.themeVisualOverrides->size()==6);
 for(const auto invalid:{"\"pixelGrid", "\"pixelGrid\" 1 \"checkerLight", "\"unknown\" 1", "\"pixelGrid\" -1", "\"pixelGrid\" 4294967296", "\"pixelGrid\" 1.5", "\"pixelGrid\" 1x", "\"pixelGrid\"", "\"pixelGrid\" 0 \"pixelGrid\" 1"}){
  bool rejected=false;try{RuntimeSettings::decodeThemeVisualOverrides(invalid);}catch(...){rejected=true;}check(rejected);
 }
 RuntimeSettings language;check(runtimeSetting("general.language.Select")&&language.index("general.language.Select")==0);for(int i=0;i<9;++i){language.set("general.language.Select",std::to_string(i));std::istringstream input(language.encode());check(RuntimeSettings::decode(input).index("general.language.Select")==i);}for(const auto value:{"-1","9","0.5","bad"}){bool rejected=false;try{language.set("general.language.Select",value);}catch(...){rejected=true;}check(rejected);}
 RuntimeSettings motion;check(runtimeSetting("general.uiMotionLevel.Select")&&motion.index("general.uiMotionLevel.Select")==1);
 for(int level=0;level<4;++level){motion.set("general.uiMotionLevel.Select",std::to_string(level));std::istringstream input(motion.encode());auto loaded=RuntimeSettings::decode(input);check(loaded.index("general.uiMotionLevel.Select")==level&&loaded.values.at("general.animationsEnabled")==std::string(level?"true":"false"));}
 auto motionDecode=[](const std::string& records){std::istringstream input("MoonSprite editor-preferences 1\n"+records);return RuntimeSettings::decode(input).index("general.uiMotionLevel.Select");};
 check(motionDecode("\"general.animationsEnabled\" \"false\"\n")==0);
 check(motionDecode("\"moonsprite.preference.animations-enabled\" \"true\"\n")==1);
 check(motionDecode("\"general.animationsEnabled\" \"false\"\n\"moonsprite.preference.ui-motion-level\" \"full\"\n")==3);
 check(motionDecode("\"general.uiMotionLevel.Select\" \"invalid\"\n\"general.animationsEnabled\" \"false\"\n")==1);
 for(const auto invalid:{"-1","4","1.5","full","nan"}){bool rejected=false;try{motion.set("general.uiMotionLevel.Select",invalid);}catch(...){rejected=true;}check(rejected);}
 RuntimeSettings scale;check(runtimeSetting("general.uiScale.Select")&&scale.index("general.uiScale.Select")==4);
 for(const auto value:{"1","4"}){scale.set("general.uiScale.Select",value);std::istringstream input(scale.encode());check(RuntimeSettings::decode(input).index("general.uiScale.Select")==std::stoi(value));}
 for(const auto value:{"0","2","3"}){scale.set("general.uiScale.Select",value);check(scale.index("general.uiScale.Select")==4);}
 for(const auto value:{"-1","5","0.5","bad"}){bool rejected=false;try{scale.set("general.uiScale.Select",value);}catch(...){rejected=true;}check(rejected);}

 RuntimeSettings toolSize;check(runtimeSetting("general.toolIconScale.Select")&&toolSize.index("general.toolIconScale.Select")==0);toolSize.set("general.toolIconScale.Select","1");std::istringstream toolSizeInput(toolSize.encode());check(RuntimeSettings::decode(toolSizeInput).index("general.toolIconScale.Select")==1);for(const auto value:{"-1","2","0.5","bad"}){bool rejected=false;try{toolSize.set("general.toolIconScale.Select",value);}catch(...){rejected=true;}check(rejected);}

 RuntimeSettings luminance;check(runtimeSetting("appearance.relativeLuminanceScope.Select")&&luminance.index("appearance.relativeLuminanceScope.Select")==0);luminance.set("appearance.relativeLuminanceScope.Select","1");std::istringstream luminanceInput(luminance.encode());check(RuntimeSettings::decode(luminanceInput).index("appearance.relativeLuminanceScope.Select")==1);for(const auto value:{"-1","2","0.5","bad"}){bool rejected=false;try{luminance.set("appearance.relativeLuminanceScope.Select",value);}catch(...){rejected=true;}check(rejected);}

 check(RuntimeSettings::normalizeDocumentSizes({{1,16384},{1.49,16383.6},{0,4},{16384.1,2},{7.5,8.5}})==std::vector<RuntimeSettings::DocumentSize>({{1,16384},{8,9}}));check(RuntimeSettings::decodeDocumentSizes("1 2 broken")==RuntimeSettings::defaultDocumentSizes());check(RuntimeSettings::decodeDocumentSizes("1")==RuntimeSettings::defaultDocumentSizes());check(RuntimeSettings::normalizeDocumentSizes({})==RuntimeSettings::defaultDocumentSizes());
 RuntimeSettings sizes;sizes.documentSizes={{73,41},{16384,1}};std::istringstream sizeInput(sizes.encode());check(RuntimeSettings::decode(sizeInput).documentSizes==sizes.documentSizes);std::istringstream oldSizeInput("MoonSprite editor-preferences 1\n");check(RuntimeSettings::decode(oldSizeInput).documentSizes==RuntimeSettings::defaultDocumentSizes());

 check(moon::normalizeLayerDisplayColors(std::vector<std::array<double,3>>{{1.5,2,3},{2,2,3},{-1,2,3},{255,255,255}})==std::vector<moon::timeline::Pixel>({0xff030202u,0xffffffffu}));check(moon::decodeLayerDisplayColors("bad!")==moon::defaultLayerDisplayColors());check(moon::normalizeLayerDisplayColors(std::vector<moon::timeline::Pixel>{0x00112233u,0xff112233u})==std::vector<moon::timeline::Pixel>{0xff112233u});moon::timeline::State colors;colors.layers={{"A",U"A"}};colors.layers[0].displayColor=0xff112233u;check(moon::nextAvailableLayerDisplayColor(colors,{0xff112233u,0xff445566u})==0xff445566u);colors.layers[0].displayColor=0x40112233u;check(moon::nextAvailableLayerDisplayColor(colors,{0xff112233u,0xff445566u})==0xff112233u);
 RuntimeSettings quickPrefs;quickPrefs.values["quickCommands.bars.json"]="[]";std::istringstream quickInput(quickPrefs.encode());check(RuntimeSettings::decode(quickInput).values.at("quickCommands.bars.json")=="[]");
 RuntimeSettings quickEye;check(runtimeSetting("tools.eyedropperQuickSelect")&&!quickEye.flag("tools.eyedropperQuickSelect"));quickEye.set("tools.eyedropperQuickSelect","true");std::istringstream quickEyeInput(quickEye.encode());check(RuntimeSettings::decode(quickEyeInput).flag("tools.eyedropperQuickSelect"));
 RuntimeSettings pen;check(pen.index("tablet.tablet.api.Select")==0&&pen.flag("tablet.tablet.eraserTipEnabled")&&pen.index("tablet.tablet.barrelButtonAction.Select")==0);for(int value=0;value<3;++value)pen.set("tablet.tablet.api.Select",std::to_string(value));for(int value=0;value<4;++value)pen.set("tablet.tablet.barrelButtonAction.Select",std::to_string(value));pen.set("tablet.tablet.eraserTipEnabled","false");std::istringstream penInput(pen.encode());check(RuntimeSettings::decode(penInput).values==pen.values);for(const auto key:{"tablet.tablet.api.Select","tablet.tablet.barrelButtonAction.Select"}){bool invalid=false;try{pen.set(key,"4");}catch(...){invalid=true;}check(invalid);}
 RuntimeSettings rightAction;check(runtimeSetting("editing.tablet.rightClickAction.Select")&&rightAction.index("editing.tablet.rightClickAction.Select")==0);for(int action=0;action<7;++action){rightAction.set("editing.tablet.rightClickAction.Select",std::to_string(action));std::istringstream input(rightAction.encode());check(RuntimeSettings::decode(input).index("editing.tablet.rightClickAction.Select")==action);}for(const auto value:{"-1","7","1.5"}){bool rejected=false;try{rightAction.set("editing.tablet.rightClickAction.Select",value);}catch(...){rejected=true;}check(rejected);}
 RuntimeSettings referenceScaling;check(runtimeSetting("editing.referenceScaling.Select")&&referenceScaling.index("editing.referenceScaling.Select")==0);referenceScaling.set("editing.referenceScaling.Select","1");std::istringstream scalingInput(referenceScaling.encode());check(RuntimeSettings::decode(scalingInput).index("editing.referenceScaling.Select")==1);for(const auto value:{"-1","2","0.5","bad"}){bool invalid=false;try{referenceScaling.set("editing.referenceScaling.Select",value);}catch(...){invalid=true;}check(invalid);}
 RuntimeSettings pastePrefs;check(runtimeSetting("editing.pasteTarget.Select")&&pastePrefs.index("editing.pasteTarget.Select")==0);pastePrefs.set("editing.pasteTarget.Select","1");std::istringstream pasteInput(pastePrefs.encode());check(RuntimeSettings::decode(pasteInput).index("editing.pasteTarget.Select")==1);
 RuntimeSettings lens;check(runtimeSetting("tools.eyedropperMagnifierStyle.Select")&&lens.index("tools.eyedropperMagnifierStyle.Select")==0&&!lens.flag("tools.eyedropperMagnifierDistortionEnabled"));lens.set("tools.eyedropperMagnifierStyle.Select","1");lens.set("tools.eyedropperMagnifierDistortionEnabled","true");std::istringstream lensInput(lens.encode());auto lensLoaded=RuntimeSettings::decode(lensInput);check(lensLoaded.index("tools.eyedropperMagnifierStyle.Select")==1&&lensLoaded.flag("tools.eyedropperMagnifierDistortionEnabled"));for(const auto value:{"-1","2","0.5"}){bool rejected=false;try{lens.set("tools.eyedropperMagnifierStyle.Select",value);}catch(const std::exception&){rejected=true;}check(rejected);}
 RuntimeSettings cursor;check(runtimeSetting("cursor.cursorColorMode.Select")&&runtimeSetting("cursor.cursorColor.Color")&&cursor.index("cursor.cursorColorMode.Select")==0);cursor.set("cursor.cursorColorMode.Select","1");cursor.set("cursor.cursorColor.Color","#12345680");cursor.set("cursor.selectionPreviewColor.Color","#abcdef00");std::istringstream cursorInput(cursor.encode());auto cursorLoaded=RuntimeSettings::decode(cursorInput);check(cursorLoaded.index("cursor.cursorColorMode.Select")==1&&cursorLoaded.get("cursor.cursorColor.Color")=="#12345680"&&cursorLoaded.get("cursor.selectionPreviewColor.Color")=="#abcdef00");for(const auto key:{"cursor.cursorColor.Color","cursor.selectionPreviewColor.Color"})for(const auto value:{"#1234567","#123456789","#123456gg"}){bool rejected=false;try{cursor.set(key,value);}catch(const std::exception&){rejected=true;}check(rejected);}
 for(const auto key:{"cursor.selectionCrosshair","cursor.paintingCursorAlignToPixel","cursor.useLocalCursors"}){check(runtimeSetting(key));cursor.set(key,"true");}cursor.set("cursor.paintingCursorShape.Select","2");cursor.set("cursor.cursorScale.Select","3");std::istringstream pointerInput(cursor.encode());const auto pointer=RuntimeSettings::decode(pointerInput);check(pointer.flag("cursor.selectionCrosshair")&&pointer.flag("cursor.paintingCursorAlignToPixel")&&pointer.flag("cursor.useLocalCursors")&&pointer.index("cursor.paintingCursorShape.Select")==2&&pointer.index("cursor.cursorScale.Select")==3);
 RuntimeSettings guides;check(runtimeSetting("tools.gradientLineVisible")&&guides.flag("tools.gradientLineVisible"));guides.set("tools.gradientLineVisible","false");for(const auto key:{"appearance.sliceColor","appearance.textBoxColor","appearance.canvasResizeColor","appearance.freeTileInstanceOutlineColor.Color","tools.gradientLineColor.Color"}){check(runtimeSetting(key)&&guides.get(key)=="#0000FF");guides.set(key,"#2675c95d");bool rejected=false;try{guides.set(key,"#2675c9z0");}catch(const std::exception&){rejected=true;}check(rejected);}std::istringstream guidesInput(guides.encode());check(RuntimeSettings::decode(guidesInput).values==guides.values);
 RuntimeSettings prefs;check(prefs.index("files.exportProtection.Select")==0);prefs.set("files.exportProtection.Select","2");check(prefs.flag("files.exportSoundEnabled"));prefs.set("files.exportSoundEnabled","false");
 check(RuntimeSettings::normalizeExportScales({250.4,100,250,0,6401,6400,1.5})==std::vector<int>({250,100,6400,2}));check(RuntimeSettings::normalizeExportScales({})==std::vector<int>({100,200,400,1000,2000}));check(RuntimeSettings::decodeExportScales("bad")==prefs.exportScales);prefs.exportScales={150,250};check(prefs.defaultExportScale()==150);prefs.exportScales={250,100,150};check(prefs.defaultExportScale()==100);
 check(prefs.flag("editing.canvasViewScrollbarsEnabled"));check(prefs.flag("editing.wheelZoomEnabled"));
 check(prefs.index("editing.wheelZoomMode.Select")==1);check(prefs.index("editing.rotationIndicatorPosition.Select")==2);
 prefs.set("editing.wheelZoomEnabled","false");prefs.set("editing.rotationIndicatorPosition.Select","0");
 prefs.layerDisplayColors={0xff112233u,0xff445566u};
 prefs.set("files.exportFormat.Select","6");prefs.set("cursor.selectionPreviewColor.Color","#123456");prefs.set("files.saveDirectory.Text",R"(D:\作品 目录\save)");
 std::istringstream input(prefs.encode());auto loaded=RuntimeSettings::decode(input);
 check(loaded.values==prefs.values&&loaded.exportScales==prefs.exportScales&&loaded.layerDisplayColors==prefs.layerDisplayColors);check(loaded.index("files.exportProtection.Select")==2);check(!loaded.flag("files.exportSoundEnabled"));check(loaded.index("files.exportFormat.Select")==6);check(!loaded.flag("editing.wheelZoomEnabled"));
 for(auto text:{"-1","3","1.5","NaN","2x"}){bool rejected=false;try{loaded.set("editing.rotationIndicatorPosition.Select",text);}catch(const std::exception&){rejected=true;}check(rejected);}
 // Retired controls cannot be activated by an older native preferences file.
 RuntimeSettings retired;std::ostringstream oldPreferences;oldPreferences<<"MoonSprite editor-preferences 1\n";
 for(const auto key:{"editing.viewDragSensitivity.Select","tools.toolRail","undo.localHistoryEnabled","undo.localHistoryLimit.Number"}){
  check(!runtimeSetting(key));check(std::none_of(catalog().begin(),catalog().end(),[&](const auto& entry){return std::string(entry.id)==key;}));
  bool rejected=false;try{retired.set(key,"true");}catch(const std::exception&){rejected=true;}check(rejected);
  retired.values[key]="true";rejected=false;try{retired.get(key);}catch(const std::exception&){rejected=true;}check(rejected);check(retired.encode().find(key)==std::string::npos);
  oldPreferences<<std::quoted(key)<<" \"old value\"\n";
 }
 oldPreferences<<"\"undo.historyLimitEnabled\" \"true\"\n\"undo.historyLimit.Number\" \"250\"\n";
 std::istringstream oldInput(oldPreferences.str());auto upgraded=RuntimeSettings::decode(oldInput);
 check(upgraded.values.size()==2&&upgraded.flag("undo.historyLimitEnabled")&&upgraded.index("undo.historyLimit.Number")==250);
 check(upgraded.encode().find("old value")==std::string::npos);
 loaded.set("cursor.brushEdgeThickness.Number","100");check(loaded.index("cursor.brushEdgeThickness.Number")==8);
 for(auto text:{"bad","#12345","#GG0000"}){bool rejected=false;try{loaded.set("cursor.selectionPreviewColor.Color",text);}catch(const std::exception&){rejected=true;}check(rejected);}
 loaded.set("undo.historyLimit.Number","999999");check(loaded.index("undo.historyLimit.Number")==10000);check(!loaded.flag("undo.historyLimitEnabled"));
 std::istringstream future("MoonSprite editor-preferences 1\n\"future.option\" \"preserve this\"\n");auto futureSettings=RuntimeSettings::decode(future);check(futureSettings.values.at("future.option")=="preserve this");check(futureSettings.encode().find("preserve this")!=std::string::npos);
 bool rejected=false;try{std::istringstream broken("invalid\n");RuntimeSettings::decode(broken);}catch(const std::exception&){rejected=true;}check(rejected);
 rejected=false;try{loaded.set("tablet.inputTest","fake");}catch(const std::exception&){rejected=true;}check(rejected);
 RuntimeSettings keySettings;check(!keySettings.flag("general.keyDisplayEnabled")&&!keySettings.flag("general.keyDisplayFunction")&&keySettings.index("general.keyDisplaySize.Select")==1&&keySettings.index("general.keyDisplayDuration.Select")==1);
 keySettings.set("general.keyDisplayEnabled","true");keySettings.set("general.keyDisplayFunction","true");for(int i=0;i<4;++i){keySettings.set("general.keyDisplaySize.Select",std::to_string(i));keySettings.set("general.keyDisplayDuration.Select",std::to_string(i));}std::istringstream keyInput(keySettings.encode());auto keyReload=RuntimeSettings::decode(keyInput);check(keyReload.values==keySettings.values);
 for(const auto name:{"general.keyDisplaySize.Select","general.keyDisplayDuration.Select"}){bool bad=false;try{keySettings.set(name,"4");}catch(...){bad=true;}check(bad);}
 RuntimeSettings touch;check(touch.index("tablet.tablet.touchMode.Select")==0&&touch.flag("tablet.tablet.twoFingerZoomEnabled")&&!touch.flag("tablet.tablet.twoFingerRotateEnabled")&&touch.flag("tablet.gestureUndoEnabled")&&touch.flag("tablet.rotationSnapEnabled")&&!touch.flag("tablet.longPressEyedropper"));
 for(const auto key:{"tablet.tablet.touchMode.Select","tablet.tablet.twoFingerZoomEnabled","tablet.tablet.twoFingerRotateEnabled","tablet.gestureUndoEnabled","tablet.rotationSnapEnabled","tablet.longPressEyedropper"})check(runtimeSetting(key));
 for(int mode=0;mode<3;++mode){touch.set("tablet.tablet.touchMode.Select",std::to_string(mode));for(const auto key:{"tablet.tablet.twoFingerZoomEnabled","tablet.tablet.twoFingerRotateEnabled","tablet.gestureUndoEnabled","tablet.rotationSnapEnabled","tablet.longPressEyedropper"})touch.set(key,mode==1?"true":"false");std::istringstream input(touch.encode());check(RuntimeSettings::decode(input).values==touch.values);}
 for(const auto value:{"-1","3","0.5"}){bool rejected=false;try{touch.set("tablet.tablet.touchMode.Select",value);}catch(...){rejected=true;}check(rejected);}
 RuntimeSettings hints;check(runtimeSetting("general.tooltipsEnabled")&&hints.flag("general.tooltipsEnabled"));hints.set("general.tooltipsEnabled","false");std::istringstream hintInput(hints.encode());check(!RuntimeSettings::decode(hintInput).flag("general.tooltipsEnabled"));hints.set("general.tooltipsEnabled","true");bool hintRejected=false;try{hints.set("general.tooltipsEnabled","1");}catch(...){hintRejected=true;}check(hintRejected);
 RuntimeSettings rotation;check(runtimeSetting("tools.optimizedRotationEnabled")&&rotation.flag("tools.optimizedRotationEnabled"));rotation.set("tools.optimizedRotationEnabled","false");std::istringstream rotationInput(rotation.encode());check(!RuntimeSettings::decode(rotationInput).flag("tools.optimizedRotationEnabled"));
 RuntimeSettings sensors;for(const auto key:{"tablet.tablet.tiltEnabled","tablet.tablet.twistEnabled"}){check(runtimeSetting(key)&&!sensors.flag(key));sensors.set(key,"true");bool invalid=false;try{sensors.set(key,"1");}catch(...){invalid=true;}check(invalid);}std::istringstream sensorsInput(sensors.encode());check(RuntimeSettings::decode(sensorsInput).values==sensors.values);
 RuntimeSettings themes;check(themes.get("theme.activeThemeId")=="dark"&&!themes.flag("theme.followSystem"));for(const auto& entry:catalog()){const std::string key=entry.id;if(key.rfind("theme.theme.",0)!=0)continue;themes.set("theme.activeThemeId",key.substr(12));themes.set("theme.followSystem","true");std::istringstream encoded(themes.encode());auto decoded=RuntimeSettings::decode(encoded);check(decoded.get("theme.activeThemeId")==key.substr(12)&&decoded.flag("theme.followSystem"));}themes.set("theme.activeThemeId","unknown");check(themes.get("theme.activeThemeId")=="dark");
 RuntimeSettings conditional;
 auto visible=[&](const char* key,bool lens=true){return conditionalRowVisible(conditional,key,lens);};
 check(!visible("general.keyDisplayDuration.Select"));conditional.set("general.keyDisplayEnabled","true");check(visible("general.keyDisplayDuration.Select"));
 check(!visible("cursor.brushEdgeThickness.Number"));conditional.set("cursor.brushPreviewMode.Select","3");check(visible("cursor.brushEdgeThickness.Number")&&visible("cursor.drawingBrushPreviewEnabled"));
 conditional.set("cursor.cursorColorMode.Select","1");check(visible("cursor.cursorColor.Color"));conditional.set("cursor.paintingCursorShape.Select","2");check(!visible("cursor.cursorColorMode.Select")&&!visible("cursor.cursorColor.Color"));
 check(!visible("tools.alignmentThreshold.Number"));conditional.set("tools.smartAlignmentEnabled","true");check(visible("tools.alignmentThreshold.Number"));
 conditional.set("files.projectBackupEnabled","false");for(const auto key:{"files.projectBackupVersions.Number","files.projectBackupRetentionDays.Number","files.projectBackupDirectory.Text","files.projectBackupDirectory.choose","files.projectBackupDirectory.restore"})check(!visible(key));
 check(!visible("files.saveDirectory.choose"));conditional.set("files.saveLocationMode.Select","1");check(visible("files.saveDirectory.choose"));
 check(!visible("tools.eyedropperMagnifierSize.Select",false)&&visible("tools.eyedropperMagnifierSize.Select",true)&&visible("tools.eyedropperMagnifierStyle.Select",false));
 check(visible("files.recoveryRetentionDays.Number"));
 // Conditional mounting must never erase accepted child values on disk.
 struct ConditionalCase{const char* parent;const char* on;const char* off;const char* child;const char* value;};
 for(const auto& sample:std::vector<ConditionalCase>{
  {"cursor.brushPreviewMode.Select","3","2","cursor.brushEdgeThickness.Number","7"},
  {"undo.historyLimitEnabled","true","false","undo.historyLimit.Number","321"},
  {"files.projectBackupEnabled","true","false","files.projectBackupVersions.Number","8"},
  {"files.projectBackupEnabled","true","false","files.projectBackupDirectory.Text","D:/owned/目录"},
  {"editing.wheelZoomEnabled","true","false","editing.wheelZoomMode.Select","0"},
  {"files.exportLocationMode.Select","1","0","files.exportDirectory.Text","D:/owned/export"},
  {"general.keyDisplayEnabled","true","false","general.keyDisplayDuration.Select","3"}
 }){
  RuntimeSettings settings;settings.set(sample.parent,sample.on);settings.set(sample.child,sample.value);
  check(conditionalRowVisible(settings,sample.child,true));settings.set(sample.parent,sample.off);
  check(!conditionalRowVisible(settings,sample.child,true));std::istringstream disk(settings.encode());auto reopened=RuntimeSettings::decode(disk);
  check(reopened.get(sample.child)==sample.value&&!conditionalRowVisible(reopened,sample.child,true));
  reopened.set(sample.parent,sample.on);check(conditionalRowVisible(reopened,sample.child,true)&&reopened.get(sample.child)==sample.value);
 }

 std::cout<<"Editor preference defaults, bounds, persistence and unsupported-state checks passed\n";return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
