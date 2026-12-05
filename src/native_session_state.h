#pragma once
#include "ui/property.h"
#include "system_atomic_file.h"
#include <chrono>

namespace moon {
// platform_recovery::mark_session: informational lifecycle marker only.
// It does not control recovery discovery and never adopts legacy user data.
struct NativeSessionState final:ui::Property {
 static constexpr const char* name="moonsprite.native-session-state";
 const std::filesystem::path path;
 explicit NativeSessionState(std::filesystem::path root)
  :ui::Property(name),path(std::move(root)/"session-state.json"){}
 void mark(bool clean)const {
  const auto elapsed=std::chrono::system_clock::now().time_since_epoch();
  const auto nanos=std::max<std::int64_t>(0,std::chrono::duration_cast<std::chrono::nanoseconds>(elapsed).count());
  const auto json=std::string("{\"clean\":")+(clean?"true":"false")+",\"updatedAt\":"+std::to_string(nanos)+"}";
  std::filesystem::create_directories(path.parent_path());
  io::AtomicWritePolicy policy;policy.domain="session-state";
  io::commitAtomicBytes(path,{json.begin(),json.end()},policy);
 }
};
}
