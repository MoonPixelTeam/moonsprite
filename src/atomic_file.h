#pragma once
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string_view>
#include <vector>
namespace moon {
// Shared Windows atomic writer; image, project and recovery use the same
// lower commit protocol while retaining their own validation/backup policy.
// Windows IO failures preserve the native error code as std::system_error and
// identify both temporary/source and final target paths. No replacement retry.
// Empty binary files are allowed; format-specific callers validate their data.
void writeBinaryFileAtomic(const std::filesystem::path&,const std::vector<std::uint8_t>&);
// Text is written as-is, with the parent directory created if needed.
void writeTextFileAtomic(const std::filesystem::path&,std::string_view);
using BinaryChunkWriter=std::function<void(const std::uint8_t*,std::size_t)>;
void writeGeneratedBinaryFileAtomic(const std::filesystem::path&,
                                    const std::function<void(const BinaryChunkWriter&)>&);
}
