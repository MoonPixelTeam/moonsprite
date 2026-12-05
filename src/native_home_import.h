#pragma once
#include "legacy_browser_storage.h"
#include <vector>
namespace moon::migration {
std::vector<BrowserRecord> convertLegacyPreferences(const BrowserValues& values,bool systemLight=false);
std::vector<BrowserRecord> convertLegacyExtensionStorage(const BrowserValues& values);
std::vector<BrowserRecord> convertLegacyLayerPreferences(const BrowserValues& values);
std::vector<BrowserRecord> convertLegacyPickerPreferences(const BrowserValues& values);
std::vector<BrowserRecord> convertLegacyPalettePreferences(const BrowserValues& values);
std::vector<BrowserRecord> convertLegacyColorPreferences(const BrowserValues& values);
std::vector<BrowserRecord> convertLegacyFontPreferences(const BrowserValues& values);
std::vector<BrowserRecord> convertLegacyRailMemory(const BrowserValues& values);
std::vector<BrowserRecord> convertLegacyBrowser(const BrowserValues& values);
std::vector<BrowserRecord> convertLegacyHome(const BrowserValues& values);
}
