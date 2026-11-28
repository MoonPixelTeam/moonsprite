#pragma once
#include <string>
namespace moon::editor {
// platform_workspaces WorkspaceDiskFile -> existing native preset envelope.
// Caller supplies a stable collision-safe ID; current and initial stay distinct.
std::string convertLegacyWorkspace(const std::string& json,const std::string& id);
}
