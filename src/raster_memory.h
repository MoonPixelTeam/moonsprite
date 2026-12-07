#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <atomic>
namespace moon::raster_memory {
// OS policy is supplied by the application. The core keeps arithmetic bounds
// and supports deterministic constrained-memory tests without platform headers.
using MemoryProvider=std::size_t(*)() noexcept;
inline std::atomic<MemoryProvider> provider{nullptr};
inline constexpr std::size_t addressableBytes=std::size_t(std::numeric_limits<std::ptrdiff_t>::max())/16;
inline void setProvider(MemoryProvider value) noexcept{provider.store(value);}
inline std::size_t systemByteLimit() noexcept {
 if(const auto query=provider.load())return std::min(query(),addressableBytes);
 return addressableBytes;
}
inline thread_local std::size_t scopedByteLimit=0;
inline std::size_t byteLimit() noexcept {
 if(scopedByteLimit)return scopedByteLimit;
 // Stable for non-UI callers. UI commands refresh at their outer boundary.
 static const auto initial=systemByteLimit();return initial;
}
inline std::size_t pixelLimit() noexcept {
 return std::min(byteLimit()/sizeof(std::uint32_t),std::size_t(std::numeric_limits<int>::max()));
}
class Scope {
 std::size_t previous_;
public:
 explicit Scope(std::size_t bytes=0) noexcept:previous_(scopedByteLimit){if(bytes)scopedByteLimit=bytes;else if(!previous_)scopedByteLimit=systemByteLimit();}
 ~Scope(){scopedByteLimit=previous_;}
 Scope(const Scope&)=delete;Scope& operator=(const Scope&)=delete;
};
}
