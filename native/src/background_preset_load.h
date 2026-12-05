#pragma once
#include "background_preset_library.h"
#include <functional>
namespace moon {
struct LoadedBackgroundPreset {
 StoredBackgroundPreset preset;
 timeline::Surface tile;
};
// Worker-owned paths and CPU pixels, never a dialog or a live document.
struct BackgroundPresetLoad {
 std::filesystem::path directory;
 std::vector<LoadedBackgroundPreset> presets;
 std::size_t failed=0;
};
// Promise.allSettled semantics: keep listing order, skip individual failures.
// The native codec pool bounds concurrent CPU allocations to four images.
bool runBackgroundPresetLoad(BackgroundPresetLoad&,const std::function<bool()>& cancelled);
}
