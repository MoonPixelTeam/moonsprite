#pragma once
#include "preferences_catalog.h"
#include "layer_color_presets.h"
#include "color_editor_modes.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <iomanip>
#include <filesystem>
#include <chrono>
#include <map>
#include <sstream>
#include <stdexcept>
#include <optional>

namespace moon::preferences {
// User scope decision 2026-11-16: retired settings must not survive as future records.
inline bool removedSetting(const std::string& key) {
  return key=="editing.viewDragSensitivity.Select" || key=="tools.toolRail" ||
         key=="undo.localHistoryEnabled" || key=="undo.localHistoryLimit.Number";
}
// Actual consumers are in Editor. Entries without consumers stay unavailable.
// Legacy: file-preferences.ts parsers/defaults and PreferencesDialog.persist.
inline bool runtimeSetting(const std::string& key) {
  if(key=="theme.activeThemeId"||key=="theme.followSystem"||key=="general.uiScale.Select"||key=="general.uiMotionLevel.Select"||key=="general.language.Select")return true;
  // Legacy stores these flags but does not consume them in drawing. Raw test
  // telemetry is independent of both flags (TabletInputSettings.tsx).
  if(key=="tablet.tablet.tiltEnabled"||key=="tablet.tablet.twistEnabled")return true;
  if(color_editor::preferenceIndex(key)>=0)return true;
  if(key.rfind("quickCommands.",0)==0)return key!="quickCommands.bars.json"&&key!="quickCommands.restore"&&key.find(".collapse")==std::string::npos;
  static const std::vector<std::string> keys{
    "general.toolIconScale.Select", "appearance.relativeLuminanceScope.Select", "general.tooltipsEnabled", "general.keyDisplayEnabled", "general.keyDisplayFunction", "general.keyDisplaySize.Select", "general.keyDisplayDuration.Select", "general.timelapseRecordingEnabled", "general.diagnostics.mode", "general.preferences.usageStatisticsEnabled", "appearance.pixelGridColor", "appearance.gridColor", "appearance.sliceColor", "appearance.textBoxColor", "appearance.canvasResizeColor", "appearance.freeTileInstanceOutlineColor.Color", "tools.gradientLineVisible", "tools.gradientLineColor.Color", "editing.tablet.rightClickAction.Select", "editing.referenceScaling.Select", "editing.pasteTarget.Select", "editing.brushSizeWheelReversed", "editing.canvasViewScrollbarsEnabled",
    "editing.wheelZoomEnabled", "editing.wheelZoomMode.Select",
    "editing.rotationIndicatorPosition.Select", "tools.gradientApplicationMode.Select",
    "tools.moveLayerContentPreviewEnabled", "tools.moveLayerClickFlashEnabled", "tools.moveLayerClickFlashDuration.Select", "tablet.tablet.api.Select", "tablet.tablet.touchMode.Select", "tablet.tablet.twoFingerZoomEnabled", "tablet.tablet.twoFingerRotateEnabled", "tablet.gestureUndoEnabled", "tablet.rotationSnapEnabled", "tablet.longPressEyedropper", "tablet.tablet.eraserTipEnabled", "tablet.tablet.barrelButtonAction.Select", "tablet.assistPanel", "tablet.tablet.pressureEnabled", "tools.gridAlignmentEnabled", "tools.smartAlignmentEnabled", "tools.alignmentGuidesVisible", "tools.alignmentThreshold.Number", "tools.shiftLinePreviewEnabled", "tools.balancedShiftLineEnabled", "tools.optimizedRotationEnabled", "tools.lineDirectionStep.Number", "tools.lassoPreviewClosed",
    "tools.eyedropperSwitchToPencil", "tools.eyedropperQuickSelect", "tools.eyedropperMagnifierStyle.Select", "tools.eyedropperMagnifierDistortionEnabled", "cursor.selectionSizeVisible", "cursor.selectionCrosshair", "cursor.paintingCursorShape.Select", "cursor.paintingCursorAlignToPixel", "cursor.cursorScale.Select", "cursor.useLocalCursors",
    "cursor.selectionPreviewColorMode.Select", "cursor.selectionPreviewColor.Color", "cursor.cursorColorMode.Select", "cursor.cursorColor.Color",
    "cursor.brushPreviewMode.Select", "cursor.drawingBrushPreviewEnabled",
    "cursor.brushEdgeThickness.Number", "colorLayers.recentColorsVisible", "colorLayers.pixelFormat.Select",
    "files.projectBackupEnabled", "files.projectBackupVersions.Number", "files.projectBackupRetentionDays.Number", "files.projectBackupDirectory.Text",
    "files.saveLocationMode.Select", "files.saveDirectory.Text", "files.saveOriginalFormat", "files.saveFormat.Select",
    "files.exportLocationMode.Select", "files.exportDirectory.Text", "files.exportFormat.Select", "files.exportSoundEnabled", "files.exportProtection.Select",
    "undo.historyLimitEnabled", "undo.historyLimit.Number"
  };
  return std::find(keys.begin(),keys.end(),key)!=keys.end();
}
// PreferencesDialog.resetAllSettings + storage.clearStoredValuesExcept.
// Native user resources, recent projects, workspace layouts, extension stores,
// recovery/recording/statistics are deliberately absent. Only exact owned records.
inline const std::vector<std::string>& resettableRecords(){static const std::vector<std::string> names{
 "editor-preferences.txt","canvas-checkerboard.txt","zoom-tool-drag-mode.txt","eyedropper-source.txt","eyedropper-lens.txt","recovery-preferences.txt",
 "shortcuts-v2.json","animation-playback.txt","animation-settings.json","onion-skin.txt","symmetry.txt","iso-view-geometry.json",
 "tool-brush-profiles-v1.txt","tool-rail-memory-v1.txt","recent-colors-v1.txt","new-document-presets-v1.txt","export-presets-v1.txt",
 "moonsprite.home-sections.v1","moonsprite.home-file-display-formats.v1","moonsprite.home-section.v1","moonsprite.home-project-layout.v1","moonsprite.home-recent-privacy.v1","moonsprite.latest-release-seen",
 "brush-profiles.txt","brush-dynamics-v6.txt","ink-modes.txt","image-brush-modes.txt","pixel-stroke-options.txt","fill-pattern-options.txt","brush-dither-options.txt","magic-eraser-options.txt","image-brush-selection-v1.txt","airbrush-options.txt","smooth-brush-v1.txt","selection-options.txt","liquify-options.txt","move-tool-v1.txt",
 "palette-swatch-size.txt","palette-layout-mode.txt","palette-sync-colors.txt","palette-show-names.txt","palette-sort-direction.txt","palette-edit-locked.txt",
 "color-picker-moon-field-v1.txt","color-picker-quantization-v1.txt","color-picker-scheme-v1.txt","color-roles-v1.json","color-replacement.txt",
 "document-export-settings-v1.txt","last-save-directory.txt","last-export-directory-v1.txt","recent-export-paths-v1.txt","recent-save-paths-v1.txt","image-sequence-v1.txt",
 "layer-label-width.txt","layer-display-density.txt","layer-quick-actions.json","layer-side-dock-auto-hide.txt","slice-outlines-v1.txt","history-display-v1.txt","text-font-usage.txt",
 "about-v2-layout.txt","color-editor-free-source-size.txt","color-editor-layer-preset-size.txt","color-editor-role-size.txt","color-picker-size.txt","gradient-color-editor-size.txt","iso-color-size.txt","outline-color-size.txt","layer-style-color-editor.txt","text-color-editor-size.txt","text-tool-geometry.json","lua-script-geometry.json","extension-settings-geometry.json","project-info-layout-v1.txt","latest-release-layout-v1.txt","layer-settings-layout-v16.txt","component-library-layout-v1.txt",
 "brush-write-transaction-v1.bin"
 };return names;}
// Archive originals rather than destroy them. Refuse directories/symlinks and
// preflight every record; a failed move rolls back all earlier moves.
inline std::filesystem::path resetStoredSettings(const std::filesystem::path& root){
 namespace fs=std::filesystem;
 if(!fs::exists(root))return {};
 if(!fs::is_directory(fs::symlink_status(root))||fs::is_symlink(fs::symlink_status(root)))throw std::runtime_error("Invalid native settings directory");
 std::vector<fs::path> files;
 for(const auto& name:resettableRecords()){const auto path=root/name;std::error_code ec;const auto status=fs::symlink_status(path,ec);if(ec==std::errc::no_such_file_or_directory||status.type()==fs::file_type::not_found)continue;if(ec)throw std::runtime_error("Cannot inspect native setting: "+name);if(!fs::is_regular_file(status))throw std::runtime_error("Refusing non-file setting: "+name);files.push_back(path);}
 if(files.empty())return {};
 const auto backup=root/("settings-reset-backup-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
 if(!fs::create_directory(backup))throw std::runtime_error("Cannot create native settings backup");
 std::vector<fs::path> moved;
 try{for(const auto& file:files){std::error_code ec;fs::rename(file,backup/file.filename(),ec);if(ec)throw std::runtime_error("Cannot archive native setting: "+file.filename().u8string());moved.push_back(file);}}
 catch(...){bool failed=false;for(auto it=moved.rbegin();it!=moved.rend();++it){std::error_code ec;fs::rename(backup/it->filename(),*it,ec);failed|=bool(ec);}if(failed)throw std::runtime_error("Settings rollback incomplete; originals remain in "+backup.u8string());throw;}
 return backup;
}
// Old native records are RGB triples. The explicit suffix admits RGBA without
// interpreting old zero high bytes as transparent colors.
struct CheckerboardPreference {int size=16;std::uint32_t light=0xffc0c0c0,dark=0xff808080;};
inline CheckerboardPreference decodeCheckerboard(std::istream& in){CheckerboardPreference v;if(!(in>>v.size>>v.light>>v.dark))throw std::runtime_error("Invalid checkerboard preferences");v.size=std::clamp(v.size,1,256);std::string format;if(in>>format){if(format!="rgba"||!(in>>std::ws).eof())throw std::runtime_error("Invalid checkerboard color encoding");}else{v.light|=0xff000000;v.dark|=0xff000000;}return v;}
inline std::string encodeCheckerboard(const CheckerboardPreference& v){return std::to_string(std::clamp(v.size,1,256))+" "+std::to_string(v.light)+" "+std::to_string(v.dark)+" rgba";}
struct RuntimeSettings {
  std::map<std::string,std::string> values;
  // nullopt means an older native record has no override provenance. An empty
  // map means explicitly no overrides, which must survive saving/reopening.
  using ThemeVisualOverrides=std::map<std::string,timeline::Pixel>;
  std::optional<ThemeVisualOverrides> themeVisualOverrides=ThemeVisualOverrides{};
  // Actual legacy normalization/inference/save pipeline; callers supply the
  // generated theme defaults and accepted colors, never UI draft text.
  void inferSavedThemeColors(const ThemeVisualOverrides& current,const ThemeVisualOverrides& visual,const ThemeVisualOverrides& dark){
    if(!themeVisualOverrides){themeVisualOverrides=current;values.erase("theme.visualOverridesObject");return;}
    auto& overrides=*themeVisualOverrides;
    const bool object=!overrides.empty()||values.count("theme.visualOverridesObject");
    if(object)for(const auto& [role,value]:current)overrides.emplace(role,dark.at(role));
    for(const auto& [role,value]:current){const auto at=overrides.find(role);const auto resolved=at==overrides.end()?visual.at(role):at->second;if(value!=resolved)overrides[role]=value;}
    if(!overrides.empty())for(const auto& [role,value]:current)overrides.emplace(role,dark.at(role));
    values.erase("theme.visualOverridesObject");
  }
  static bool themeVisualKey(const std::string& key){
    return key=="checkerLight"||key=="checkerDark"||key=="pixelGrid"||key=="customGrid"||key=="onionPrevious"||key=="onionNext"||key=="symmetryAxis";
  }
  static ThemeVisualOverrides decodeThemeVisualOverrides(const std::string& text){
    std::istringstream input(text);ThemeVisualOverrides result;std::string key;
    while(true){
      input>>std::ws;if(input.eof())break;
      if(!(input>>std::quoted(key)))throw std::runtime_error("Invalid theme visual override record");
      std::string token;if(!(input>>token)||!themeVisualKey(key))throw std::runtime_error("Invalid theme visual override");
      std::size_t used=0;std::uint64_t value=0;
      if(token.empty()||token.find_first_not_of("0123456789")!=std::string::npos)throw std::runtime_error("Invalid theme visual color");
      try{value=std::stoull(token,&used);}catch(...){throw std::runtime_error("Invalid theme visual color");}
      if(used!=token.size()||value>0xffffffffull||!result.emplace(key,timeline::Pixel(value)).second)throw std::runtime_error("Invalid theme visual color");
    }
    if(!input.eof())throw std::runtime_error("Invalid theme visual override record");
    return result;
  }

  static int parseMotionLevel(const std::string& value){const std::array<std::string,4> levels{"off","subtle","normal","full"};for(int i=0;i<4;++i)if(value==levels[i]||value==std::to_string(i))return i;return 1;}
  static bool motionAlias(const std::string& key){return key=="general.animationsEnabled"||key=="moonsprite.preference.animations-enabled";}

  std::vector<timeline::Pixel> layerDisplayColors=defaultLayerDisplayColors();
  using DocumentSize=std::array<int,2>;
  static std::vector<DocumentSize> defaultDocumentSizes(){return {{16,16},{32,32},{64,64},{128,128},{256,256},{320,180}};}
  std::vector<DocumentSize> documentSizes=defaultDocumentSizes();
  // file-preferences.ts parseDocumentSizePresets: validate before rounding,
  // stable deduplication and defaults when no valid entries remain.
  static std::vector<DocumentSize> normalizeDocumentSizes(const std::vector<std::array<double,2>>& input){std::vector<DocumentSize> result;for(const auto& pair:input)if(std::isfinite(pair[0])&&std::isfinite(pair[1])&&pair[0]>=1&&pair[0]<=16384&&pair[1]>=1&&pair[1]<=16384){DocumentSize value{int(std::floor(pair[0]+.5)),int(std::floor(pair[1]+.5))};if(std::find(result.begin(),result.end(),value)==result.end())result.push_back(value);}return result.empty()?defaultDocumentSizes():result;}
  static std::vector<DocumentSize> decodeDocumentSizes(const std::string& text){std::istringstream input(text);std::vector<std::array<double,2>> values;double w,h;while(input>>w){if(!(input>>h))return defaultDocumentSizes();values.push_back({w,h});}return input.eof()?normalizeDocumentSizes(values):defaultDocumentSizes();}
  std::vector<int> exportScales{100,200,400,1000,2000};
  std::vector<color_editor::Mode> colorEditorModes=color_editor::defaults();
  static std::vector<int> normalizeExportScales(const std::vector<double>& input){std::vector<int> result;for(double value:input)if(std::isfinite(value)&&value>=1&&value<=6400){const int n=int(std::floor(value+.5));if(std::find(result.begin(),result.end(),n)==result.end())result.push_back(n);}return result.empty()?std::vector<int>{100,200,400,1000,2000}:result;}
  static std::vector<int> decodeExportScales(const std::string& text){std::istringstream input(text);std::vector<double> values;double value;while(input>>value)values.push_back(value);return input.eof()?normalizeExportScales(values):normalizeExportScales({});}
  int defaultExportScale()const{return std::find(exportScales.begin(),exportScales.end(),100)!=exportScales.end()?100:exportScales.empty()?100:exportScales.front();}
  static const Item& item(const std::string& key) {
    for(const auto& value:catalog())if(key==value.id)return value;
    throw std::invalid_argument("Unknown preference: "+key);
  }
  std::string get(const std::string& key) const {
    if(removedSetting(key))throw std::invalid_argument("Removed preference: "+key);
    if(const int i=color_editor::preferenceIndex(key);i>=0)return color_editor::enabled(colorEditorModes,i)?"true":"false";
    auto found=values.find(key);if(found!=values.end())return found->second;
    if(key=="theme.activeThemeId")return "dark";
    static const auto defaults=[] {std::map<std::string,std::string> result;for(const auto& entry:catalog())result[entry.id]=entry.kind==Kind::Select?std::to_string(entry.selected):entry.kind==Kind::Text?std::string():std::string(entry.value);return result;}();
    if(key.rfind("quickCommands.bar",0)==0&&key.find(".name")!=std::string::npos)return item(key).value;
    return defaults.at(key);
  }
  bool flag(const std::string& key) const {return get(key)=="true";}
  int index(const std::string& key) const {return std::stoi(get(key));}
  void set(const std::string& key,std::string value) {
    if(key=="theme.activeThemeId"){bool known=false;for(const auto& entry:catalog())if(std::string(entry.id)=="theme.theme."+value)known=true;if(!known)value="dark";values[key]=std::move(value);return;}
    const auto& entry=item(key);
    if(!runtimeSetting(key))throw std::invalid_argument("Unwired preference: "+key);
    if(entry.kind==Kind::Toggle && value!="true" && value!="false")throw std::invalid_argument("Invalid preference toggle");
    if(const int i=color_editor::preferenceIndex(key);i>=0){if(!color_editor::setEnabled(colorEditorModes,i,value=="true"))throw std::invalid_argument("至少保留一种颜色编辑模式");return;}
    if(entry.kind==Kind::Select || entry.kind==Kind::Number){
      std::size_t used=0;double number=std::stod(value,&used);
      if(used!=value.size() || !std::isfinite(number))throw std::invalid_argument("Invalid preference number");
      if(entry.kind==Kind::Select){if(number!=std::floor(number) || number<0 || number>=entry.options.size())throw std::invalid_argument("Invalid preference choice");}
      else number=std::clamp(std::floor(number+.5),1.,key=="undo.historyLimit.Number"?10000.:key=="tools.alignmentThreshold.Number"?32.:key=="tools.lineDirectionStep.Number"?16.:key=="files.projectBackupVersions.Number"?10.:key=="files.projectBackupRetentionDays.Number"?365.:8.);
      // Native NX-002 permits integer whole-interface multipliers only.
      if(key=="general.uiScale.Select" && number!=1 && number!=4)number=4;
      value=std::to_string(int(number));
    }
    if(entry.kind==Kind::Color){
      if((value.size()!=7 && !((key=="appearance.pixelGridColor"||key=="appearance.gridColor"||key=="cursor.cursorColor.Color"||key=="cursor.selectionPreviewColor.Color"||key=="appearance.sliceColor"||key=="appearance.textBoxColor"||key=="appearance.canvasResizeColor"||key=="appearance.freeTileInstanceOutlineColor.Color"||key=="tools.gradientLineColor.Color")&&value.size()==9)) || value[0]!='#' || value.find_first_not_of("0123456789abcdefABCDEF",1)!=std::string::npos)throw std::invalid_argument("颜色需要 #RRGGBB 格式");
    }
    if(value.size()>32768 || value.find_first_of("\r\n")!=std::string::npos)throw std::invalid_argument("Invalid preference text");
    if(key=="general.uiMotionLevel.Select"){values["general.animationsEnabled"]=value=="0"?"false":"true";}
    values[key]=std::move(value);
  }
  std::string encode() const {
    std::ostringstream out;out<<"MoonSprite editor-preferences 1\n";
    for(const auto& [key,value]:values)if(!removedSetting(key)&&!motionAlias(key))out<<std::quoted(key)<<' '<<std::quoted(value)<<'\n';
    if(values.count("general.uiMotionLevel.Select"))out<<std::quoted("general.animationsEnabled")<<' '<<std::quoted(index("general.uiMotionLevel.Select")==0?"false":"true")<<'\n';
    std::ostringstream sizes;for(const auto& size:documentSizes)sizes<<size[0]<<' '<<size[1]<<' ';out<<std::quoted("presets.documentSizes")<<' '<<std::quoted(sizes.str())<<'\n';
    std::ostringstream scales;for(int value:exportScales)scales<<value<<' ';out<<std::quoted("presets.exportScales")<<' '<<std::quoted(scales.str())<<'\n';
    out<<std::quoted("presets.layerDisplayColors")<<' '<<std::quoted(encodeLayerDisplayColors(layerDisplayColors))<<'\n';
    out<<std::quoted("colorLayers.modes")<<' '<<std::quoted(color_editor::encode(colorEditorModes))<<'\n';
    if(themeVisualOverrides){
      std::ostringstream encoded;for(const auto& [key,color]:*themeVisualOverrides){
        if(!themeVisualKey(key))throw std::runtime_error("Invalid theme visual override");
        encoded<<std::quoted(key)<<' '<<std::uint64_t(color)<<' ';
      }
      out<<std::quoted("theme.visualOverrides")<<' '<<std::quoted(encoded.str())<<'\n';
    }
    return out.str();
  }
  static RuntimeSettings decode(std::istream& input) {
    RuntimeSettings next;next.themeVisualOverrides.reset();std::string line;std::optional<std::string> motion,legacyMotion;
    if(!std::getline(input,line) || line!="MoonSprite editor-preferences 1")throw std::runtime_error("Invalid editor preferences header");
    while(std::getline(input,line)){
      if(line.empty())continue;std::istringstream row(line);std::string key,value;
      if(!(row>>std::quoted(key)>>std::quoted(value)) || !(row>>std::ws).eof())throw std::runtime_error("Invalid editor preference record");
      if(removedSetting(key))continue;
      if(key=="general.uiMotionLevel.Select"||key=="moonsprite.preference.ui-motion-level"){motion=value;continue;}
      if(motionAlias(key)){legacyMotion=value;continue;}
      if(key=="presets.layerDisplayColors"){next.layerDisplayColors=decodeLayerDisplayColors(value);continue;}
      if(key=="presets.documentSizes"){next.documentSizes=decodeDocumentSizes(value);continue;}
      if(key=="presets.exportScales"){next.exportScales=decodeExportScales(value);continue;}
      if(key=="colorLayers.modes"){next.colorEditorModes=color_editor::decode(value);continue;}
      if(key=="theme.visualOverrides"){
        if(next.themeVisualOverrides)throw std::runtime_error("Duplicate theme visual override record");
        next.themeVisualOverrides=decodeThemeVisualOverrides(value);continue;
      }
      if(runtimeSetting(key))next.set(key,value);else next.values[key]=value; // Preserve future records without activating them.
    }
    if(input.bad())throw std::runtime_error("Cannot read editor preferences");
    if(motion||legacyMotion)next.set("general.uiMotionLevel.Select",std::to_string(motion?parseMotionLevel(*motion):*legacyMotion=="false"?0:1));
    return next;
  }
};
// Actual conditional FormFields in legacy PreferencesDialog.tsx. Lens enable
// is an existing dedicated draft rather than a RuntimeSettings record.
inline bool conditionalRowVisible(const RuntimeSettings& settings,const std::string& key,bool lens){
 if(key=="general.keyDisplayFunction"||key=="general.keyDisplaySize.Select"||key=="general.keyDisplayDuration.Select")return settings.flag("general.keyDisplayEnabled");
 if(key=="cursor.cursorColorMode.Select")return settings.index("cursor.paintingCursorShape.Select")!=2;
 if(key=="cursor.cursorColor.Color")return settings.index("cursor.paintingCursorShape.Select")!=2&&settings.index("cursor.cursorColorMode.Select")==1;
 if(key=="cursor.selectionPreviewColor.Color")return settings.index("cursor.selectionPreviewColorMode.Select")==1;
 if(key=="cursor.brushEdgeThickness.Number"||key=="cursor.drawingBrushPreviewEnabled")return settings.index("cursor.brushPreviewMode.Select")==3;
 if(key=="editing.wheelZoomMode.Select")return settings.flag("editing.wheelZoomEnabled");
 if(key=="tools.moveLayerClickFlashDuration.Select")return settings.flag("tools.moveLayerClickFlashEnabled");
 if(key=="tools.alignmentThreshold.Number")return settings.flag("tools.gridAlignmentEnabled")||settings.flag("tools.smartAlignmentEnabled");
 if(key=="tools.gradientLineColor.Color")return settings.flag("tools.gradientLineVisible");
 if(key=="tools.eyedropperMagnifierSize.Select")return lens;
 if(key=="undo.historyLimit.Number")return settings.flag("undo.historyLimitEnabled");
 if(key.rfind("files.saveDirectory.",0)==0)return settings.index("files.saveLocationMode.Select")==1;
 if(key.rfind("files.exportDirectory.",0)==0)return settings.index("files.exportLocationMode.Select")==1;
 if(key=="files.projectBackupVersions.Number"||key=="files.projectBackupRetentionDays.Number"||key.rfind("files.projectBackupDirectory.",0)==0)return settings.flag("files.projectBackupEnabled");
 return true;
}
}
