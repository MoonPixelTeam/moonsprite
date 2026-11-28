#pragma once
#include "native_preferences_language.h"
namespace moon::editor {
inline std::u32string loopText(const ui::Widget& owner,const char* key){return preferenceMessage(const_cast<ui::Widget&>(owner),unicodeText(key));}
inline std::u32string loopFormat(std::u32string text,std::initializer_list<std::pair<std::u32string,std::u32string>> values){for(const auto& [key,value]:values){std::size_t at=0;while((at=text.find(key,at))!=std::u32string::npos){text.replace(at,key.size(),value);at+=value.size();}}return text;}
inline std::u32string loopDefaultName(const ui::Widget& owner,int number){return loopFormat(loopText(owner,"timeline.defaultLoopSectionName"),{{U"{number}",unicodeText(std::to_string(number))}});}
inline std::u32string loopDirectionText(const ui::Widget& owner,int index){static const char* keys[]{"timeline.loopSectionForward","timeline.loopSectionReverse","timeline.loopSectionPingPong","timeline.loopSectionPingPongReverse"};return loopText(owner,keys[std::clamp(index,0,3)]);}
inline std::u32string loopCountText(const ui::Widget& owner,int selected,int count){return loopFormat(loopText(owner,"timeline.loopSectionFrameCount"),{{U"{count}",unicodeText(std::to_string(selected))},{U"{total}",unicodeText(std::to_string(count))}});}
inline std::u32string loopSummaryText(const ui::Widget& owner,const std::u32string& name,int start,int end,int direction,const std::u32string& repeats){return loopFormat(loopText(owner,"timeline.loopSectionSummary"),{{U"{name}",name},{U"{start}",unicodeText(std::to_string(start))},{U"{end}",unicodeText(std::to_string(end))},{U"{direction}",loopDirectionText(owner,direction)},{U"{repeats}",repeats}});}
// Fixed-language measurements are reused by all modalBounds/paint callers.
struct LoopLanguageMetrics:ui::Property{int locale=-2,count=0,width=300,label=44,summaryRows=2;LoopLanguageMetrics():ui::Property("moonsprite.loop-language-metrics"){};};
inline const LoopLanguageMetrics& loopMetrics(const ui::Widget& owner,const PixelFont& font,int count){auto& widget=const_cast<ui::Widget&>(owner);auto value=std::dynamic_pointer_cast<LoopLanguageMetrics>(widget.getProperty("moonsprite.loop-language-metrics"));if(!value){value=std::make_shared<LoopLanguageMetrics>();widget.setProperty(value);}auto language=preferencesLanguage(widget);const int locale=language?language->locale:-1;if(value->locale==locale&&value->count==count)return *value;value->locale=locale;value->count=count;value->width=300;
 value->label=std::max(font.measure(loopText(owner,"timeline.loopSectionName")),font.measure(loopText(owner,"timeline.loopSectionDirection")))+DialogLayout::gap;
 int option=0,direction=0;for(int i=0;i<4;++i)if(font.measure(loopDirectionText(owner,i))>option){option=font.measure(loopDirectionText(owner,i));direction=i;}
 value->width=std::max(value->width,2*DialogLayout::inset+value->label+option+24);
 for(const auto* key:{"timeline.createLoopSection","timeline.loopSectionProperties","timeline.playbackSettings"})value->width=std::max(value->width,font.measure(loopText(owner,key))+2*DialogLayout::inset+UiSpacing::iconSize+DialogLayout::gap);
 value->width=std::max(value->width,font.measure(loopText(owner,"timeline.loopSectionRangeTitle"))+font.measure(loopCountText(owner,count,count))+DialogLayout::group+2*DialogLayout::inset);
 value->width=std::max(value->width,2*std::max({font.measure(loopText(owner,"timeline.loopSectionRepeatCount"))+20,font.measure(loopText(owner,"timeline.loopSectionInfiniteShort"))+12,font.measure(loopText(owner,"timeline.loopSectionStart")),font.measure(loopText(owner,"timeline.loopSectionEnd"))})+2*DialogLayout::inset+DialogLayout::group);
 const auto longest=loopSummaryText(owner,std::u32string(64,U'国'),count,count,direction,U"9999");value->summaryRows=int(preferenceLines(font,longest,value->width-2*DialogLayout::inset).size());return *value;
}
}
