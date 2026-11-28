#pragma once
#include <filesystem>
#include <string>
#include <vector>
#include <functional>
#include "legacy_browser_storage.h"
namespace moon::migration {
struct Source { std::filesystem::path data,recordings,fallbackRecordings; };
struct Options {
 std::filesystem::path destination;
 std::vector<Source> sources;
 std::vector<std::string> discoveryErrors;
 // Narrow fault boundary for owned tests, never an automatic retry loop.
 std::function<void(const char*)> checkpoint;
 std::vector<std::filesystem::path> backgroundPresetSources;
 std::filesystem::path backgroundPresetDestination;
 std::vector<std::filesystem::path> paletteSources;
 std::filesystem::path paletteDestination,paletteBuiltins;
 std::vector<std::filesystem::path> brushSources;
 std::filesystem::path brushDestination;
 std::vector<Source> gallerySources;
 std::filesystem::path galleryDestination,galleryBuiltin;
 std::vector<std::filesystem::path> fontSources;
 std::filesystem::path fontDestination;
 std::vector<std::filesystem::path> scriptSources;
 std::filesystem::path scriptDestination;
 std::vector<std::filesystem::path> extensionSources;
 std::filesystem::path extensionDestination;
 std::function<void(const std::filesystem::path&,const std::string&)> validateExtension;
 std::function<std::string(const std::string&,const std::string&,const std::string&)> mergeExtensionState;
 std::vector<std::filesystem::path> workspaceSources;
 std::function<std::string(const std::string&,const std::string&)> convertWorkspace;
 std::vector<std::filesystem::path> browserStorageSources;
 std::function<std::vector<BrowserRecord>(const BrowserValues&)> convertBrowser;
 std::function<void(std::vector<BrowserRecord>&,const std::map<std::string,std::string>&)> remapBrowserBrushes;
};
struct Result { unsigned recovered=0,backups=0,skipped=0;std::vector<std::string> errors;unsigned backgroundPresets=0,palettes=0,brushes=0,workspaces=0,browserRecords=0,extensions=0,extensionArchives=0,scripts=0,fonts=0,galleryProjects=0; };
// Reads source files with write/delete sharing denied; never writes old roots.
// Accepted copies use the existing project and recovery codecs/atomic commits.
Result importLegacyData(const Options&);
// Known AppData locations and registered/configured old executable only.
Options legacyDataOptions(const std::filesystem::path& destination);
void configureLegacyExecutable(const std::filesystem::path& destination,const std::filesystem::path& executable);
std::string describe(const Result&);
}
