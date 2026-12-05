#pragma once
#include "recovery_codec.h"
#include <filesystem>
#include <optional>
namespace moon::project {
// Rust platform_recovery integer parser; values beyond uint64 milliseconds
// saturate as future dates (never expired for a uint64 clock).
std::optional<std::uint64_t> recoveryRetentionTimestamp(const std::string&);
// Purge and discovery hold the same existing recovery-directory mutex.
std::vector<RecoveryRecord> listRetainedRecoveryRecords(const std::filesystem::path&,int days,
 std::optional<std::uint64_t> nowMs={});
}
