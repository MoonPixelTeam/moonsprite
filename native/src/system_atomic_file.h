#pragma once
#include "atomic_write.h"
#include <vector>
namespace moon::io {
// One process-wide CREATE_NEW sequence shared by image, project and recovery
// writers. Same-directory temp, flush and replacement semantics are unchanged.
void commitAtomicBytes(const std::filesystem::path&,const std::vector<std::uint8_t>&,AtomicWritePolicy={});
// Read exactly the requested bounded chunk from a frozen input; no whole-file buffer.
void commitAtomicStream(const std::filesystem::path&,std::uint64_t,const std::function<void(std::uint64_t,std::uint8_t*,std::size_t)>&,AtomicWritePolicy={});
// Existing delete-sharing readers retain their old snapshot across publication.
// Windows FileRenameInfoEx POSIX rename; readonly and conflicting readers fail.
void commitAtomicSnapshotBytes(const std::filesystem::path&,const std::vector<std::uint8_t>&,AtomicWritePolicy={});
}
