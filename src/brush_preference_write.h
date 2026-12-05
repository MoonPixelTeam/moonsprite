#pragma once
#include "atomic_file.h"
#include <array>
#include <functional>
#include <memory>
#include <filesystem>
#include <stdexcept>
#include <string>
namespace moon::editor {
struct BrushWrite {std::filesystem::path root;std::array<std::string,10> text;bool toolProfilesReadable=true,inkReadable=true,dynamicsReadable=true;};
inline constexpr const char* brushFiles[]{"image-brush-modes.txt","pixel-stroke-options.txt","fill-pattern-options.txt","brush-dither-options.txt","magic-eraser-options.txt","brush-profiles.txt","image-brush-selection-v1.txt","tool-brush-profiles-v1.txt","ink-modes.txt","brush-dynamics-v6.txt"};
enum class BrushPreferenceAccess {Recover,Archive};
// Read scopes hold the same directory identity lock as writers and recover an
// interrupted batch before any of its receiver files can be consumed.
class BrushPreferenceReadScope {
 struct Impl;std::unique_ptr<Impl> impl_;
public:
 explicit BrushPreferenceReadScope(const std::filesystem::path&,BrushPreferenceAccess=BrushPreferenceAccess::Recover);
 ~BrushPreferenceReadScope();
 BrushPreferenceReadScope(const BrushPreferenceReadScope&)=delete;
 BrushPreferenceReadScope& operator=(const BrushPreferenceReadScope&)=delete;
};
inline constexpr const char* brushTransactionFile="brush-write-transaction-v1.bin";
void writeBrushPreferenceText(const std::filesystem::path&,const std::string&,bool legacyText=true);
// Checkpoint is a synchronous diagnostic seam; production uses no callback.
void writeBrushBatch(const BrushWrite&,const std::function<void(std::size_t)>& checkpoint={});
}
