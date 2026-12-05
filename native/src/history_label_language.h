#pragma once
#include <functional>
#include <string>
namespace moon {
using HistoryLabelTranslator=std::function<std::u32string(const std::u32string&)>;
void setHistoryLabelTranslator(const void* owner,HistoryLabelTranslator translator);
void clearHistoryLabelTranslator(const void* owner);
std::u32string translateHistoryLabel(const std::u32string& label);
std::u32string historyLabelTranslationKey(const std::u32string& label);
class LiteralHistoryLabels {
 public: LiteralHistoryLabels();~LiteralHistoryLabels();
 LiteralHistoryLabels(const LiteralHistoryLabels&)=delete;
 LiteralHistoryLabels& operator=(const LiteralHistoryLabels&)=delete;
};
}
