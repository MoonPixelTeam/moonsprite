#pragma once
#include <cstdint>
#include <memory>
#include <string>
namespace moon {
// ProjectInfoDialog uses the OS default locale, independently of UI language.
class ProjectInformationFormat final {
 struct Impl;std::unique_ptr<Impl> impl_;
public:
 explicit ProjectInformationFormat(std::string locale={},std::string timeZone={},std::string dateSkeleton="yMdjms");
 ~ProjectInformationFormat();
 ProjectInformationFormat(const ProjectInformationFormat&)=delete;
 ProjectInformationFormat& operator=(const ProjectInformationFormat&)=delete;
 double timestamp(const std::string& value)const;
 std::string date(const std::string& value)const;
 std::string dateMilliseconds(double value)const;
 std::string number(std::uint64_t value)const;
 std::string storage(std::uint64_t bytes)const;
};
}
