#pragma once
#include <string>
namespace moon::migration {
// Exact legacy tool-preferences.ts and pure dependencies, packaged at build time.
// The existing QuickJS runtime has no host capabilities in this data-only context.
std::string normalizeLegacyToolSettings(const std::string& raw,const std::string& program,const char* entry="__moonNormalizeTools");
}
