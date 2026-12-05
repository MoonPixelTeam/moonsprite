#pragma once
#include "editor_recovery.h"
#include <vector>
namespace moon::editor {
// Caller keeps sessions alive during dispatch. The accepted worker owns only
// previous futures and paths; it never accesses session pointers.
RecoverySession::Result dispatchRecoveryDiscard(const std::vector<RecoverySession*>& sessions,
 const std::filesystem::path& directory,const std::string& id,std::future<void>& worker,
 const RecoverySession::Executor& executor={});
}
