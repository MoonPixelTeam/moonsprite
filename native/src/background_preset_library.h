#pragma once
#include "image_export.h"
namespace moon {
struct StoredBackgroundPreset {std::string id,name,filePath;bool builtIn=false;};
class BackgroundPresetLibrary {
 std::filesystem::path directory_;
 void seedBuiltins() const;
public:
 explicit BackgroundPresetLibrary(std::filesystem::path directory);
 static std::u32string cleanName(std::u32string name);
 static void validatePng(const std::vector<std::uint8_t>& bytes);
 StoredBackgroundPreset save(std::u32string name,const std::vector<std::uint8_t>& bytes) const;
 std::vector<StoredBackgroundPreset> list() const;
 const std::filesystem::path& directory() const {return directory_;}
};
// Legacy PNG decoder for PNG; browser-style first-frame raster for other
// listed formats. Limits apply before any tile is admitted to the dialog.
timeline::Surface decodeBackgroundPresetTile(const std::filesystem::path&);
// Final current-frame composite, canvas-clipped box, actual selection mask.
std::optional<StaticImageExport> encodeSelectionBackgroundPreset(const Document& document,const SelectionMask& selection);
}
