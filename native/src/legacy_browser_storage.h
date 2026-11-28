#pragma once
#include <filesystem>
#include <map>
#include <string>
namespace moon::migration {
struct BrowserRecord {std::string name,bytes;};
using BrowserValues=std::map<std::string,std::string>;
// Frozen Unicode-path source; LevelDB recovery only touches an in-memory Env.
BrowserValues readLegacyBrowserStorage(const std::filesystem::path& leveldbDirectory);
}
