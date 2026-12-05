#pragma once
#include "legacy_browser_storage.h"
#include <vector>
#include <optional>
namespace moon::migration {
std::vector<BrowserRecord> convertLegacyPopupSizes(const BrowserValues&);
std::vector<BrowserRecord> convertLegacyMainWindow(const BrowserValues&);
std::vector<BrowserRecord> convertLegacyNewDocumentPresets(const BrowserValues&);
std::vector<BrowserRecord> convertLegacyRecentColors(const BrowserValues&);
struct LegacyDocumentView {double zoom=16,x=0,y=0,angle=0;bool mirrorX=false,mirrorY=false;std::optional<std::pair<double,double>> symmetry;};
std::optional<LegacyDocumentView> loadLegacyDocumentView(const std::string& values,const std::string& identity);

std::vector<BrowserRecord> encodeLegacyToolSettings(const std::string& normalized,const std::vector<BrowserRecord>& globals);
void remapLegacyToolBrushes(std::vector<BrowserRecord>&,const std::map<std::string,std::string>& identities);
std::string encodeLegacyDocumentExports(const std::string& normalized);
std::vector<BrowserRecord> convertLegacyDocumentExports(const BrowserValues&);
std::string encodeLegacyExportPresets(const std::string& normalized);
std::vector<BrowserRecord> convertLegacyExportPresets(const BrowserValues&);
std::vector<BrowserRecord> convertLegacyRecentPaths(const BrowserValues&);
std::vector<BrowserRecord> convertLegacyShortcuts(const BrowserValues&);
std::vector<BrowserRecord> convertLegacyTools(const BrowserValues&,const std::vector<BrowserRecord>& globals);
}
