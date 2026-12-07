#pragma once
#include <array>
#include <optional>
namespace moon {
class CanvasRasterWindowScope {
 static auto& value(){static thread_local std::optional<std::array<int,4>> region;return region;}
 std::optional<std::array<int,4>> before_;
public:
 explicit CanvasRasterWindowScope(std::optional<std::array<int,4>> region):before_(value()){value()=region;}
 ~CanvasRasterWindowScope(){value()=before_;}
 static auto current(){return value();}
};
}
