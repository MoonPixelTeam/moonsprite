#pragma once
#include "native_preferences_language.h"
namespace moon {
inline std::u32string extractionText(ui::Widget& owner,const char* key){return preferenceMessage(owner,unicodeText(key));}
inline std::u32string extractionFormat(std::u32string text,const std::u32string& name,std::size_t count=0){if(auto at=text.find(U"{name}");at!=std::u32string::npos)text.replace(at,6,name);if(auto at=text.find(U"{count}");at!=std::u32string::npos)text.replace(at,7,unicodeText(std::to_string(count)));return text;}
inline std::u32string extractionModeText(ui::Widget& owner,int mode){
 const char* keys[]{"native.palette.createMode","native.palette.replaceMode","native.palette.appendMode"};
 return extractionText(owner,keys[mode]);
}
inline std::u32string extractionHint(ui::Widget& owner,int mode){const char* keys[]{"palette.extract.createHint","palette.extract.replaceHint","palette.extract.appendHint"};return extractionText(owner,keys[std::clamp(mode,0,2)]);}
struct PaletteSavePreviewLayout {
 static constexpr int top=DialogLayout::field()+textControlHeight+DialogLayout::group;
 static constexpr int preferredSide=16,maxSide=24;
 int columns=1,rows=0,step=1;
 PaletteSavePreviewLayout(int bodyWidth,int count){
   if(!count)return;
   const int usable=std::max(1,bodyWidth-UiSpacing::sharedBorder);
   const int capacity=std::max(1,usable/(preferredSide-UiSpacing::sharedBorder));
   rows=(count+capacity-1)/capacity;
   columns=(count+rows-1)/rows;
   step=std::clamp(usable/columns,1,maxSide-UiSpacing::sharedBorder);
 }
 int countY()const{
   return top+(rows?rows*step+UiSpacing::sharedBorder+DialogLayout::gap:0);
 }
 gfx::Rect cell(int index)const{
   const int side=step+UiSpacing::sharedBorder;
   return {(index%columns)*step,top+(index/columns)*step,side,side};
 }
};
struct PaletteExtractionLayout {
 static constexpr int labelY=DialogLayout::field()+textControlHeight+DialogLayout::group;
 static constexpr int fieldY=labelY+UiSpacing::labelHeight+DialogLayout::gap;
 static constexpr int height=DialogLayout::fit(fieldY+textControlHeight);
 static int limitWidth(ui::Widget& owner,const PixelFont& font){
  return std::max(64,font.measure(extractionText(owner,"palette.extract.limit")));
 }
};
inline int extractionWidth(ui::Widget& owner,const PixelFont& font){
 int segmentWidth=0;
 for(int i=0;i<3;++i)segmentWidth=std::max(segmentWidth,font.measure(extractionModeText(owner,i))+12);
 const int footer=font.measure(extractionText(owner,"palette.extractColors"))+16+
                  std::max(66,font.measure(extractionText(owner,"common.cancel"))+16)+DialogLayout::gap;
 const int fields=PaletteExtractionLayout::limitWidth(owner,font)+DialogLayout::gap+
                  std::max(100,font.measure(extractionText(owner,"palette.name")));
 return 2*DialogLayout::inset+std::max({220,3*segmentWidth,footer,fields,font.measure(extractionText(owner,"palette.extractTitle"))+24});
}
}
