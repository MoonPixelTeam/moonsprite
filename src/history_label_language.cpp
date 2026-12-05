#include "history_label_language.h"
#include <utility>
#include "history_catalog.h"
namespace moon {
namespace {thread_local const void* translationOwner=nullptr;thread_local HistoryLabelTranslator translator;thread_local unsigned literalDepth=0;}
void setHistoryLabelTranslator(const void* owner,HistoryLabelTranslator value){translationOwner=owner;translator=std::move(value);}
void clearHistoryLabelTranslator(const void* owner){if(translationOwner==owner){translator={};translationOwner=nullptr;}}
std::u32string translateHistoryLabel(const std::u32string& label){return !literalDepth&&translator?translator(label):label;}
std::u32string historyLabelTranslationKey(const std::u32string& label){
 if(label==U"拖动图层")return U"core.layerOperations.reorderLayers";
 if(label==U"魔术橡皮擦")return U"native.history.magicEraser";
 for(const auto& entry:historyLabelCatalog())if(entry.second==label)return entry.first;
 if(label==U"交叉淡化补间")return U"timeline.tween.title";
 if(label==U"变换补间")return U"timeline.tween.title";
 if(label==U"亮度/对比度")return U"adjustment.title.brightnessContrast";
 if(label==U"反转单元格顺序")return U"timeline.reverseCels";
 if(label==U"反转帧顺序")return U"timeline.reverseFrames";
 if(label==U"取消选择")return U"app.menu.select.deselect";
 if(label==U"图像大小")return U"imageResize.title";
 if(label==U"图层属性")return U"workspace.history.layerProperties";
 if(label==U"平滑")return U"canvas.history.smooth";
 if(label==U"擦除自由瓦片")return U"canvas.history.eraseFreeTiles";
 if(label==U"清空未使用瓦片")return U"tileset.clearUnused";
 if(label==U"源瓦片")return U"freeTiles.sources";
 if(label==U"画布大小")return U"canvasResize.title";
 if(label==U"移动瓦片选区内容")return U"workspace.history.moveSelectionContent";
 if(label==U"粘贴到图层")return U"workspace.history.pasteToLayer";
 if(label==U"蒙版属性")return U"workspace.history.layerProperties";
 return {};
}
LiteralHistoryLabels::LiteralHistoryLabels(){++literalDepth;}
LiteralHistoryLabels::~LiteralHistoryLabels(){--literalDepth;}
}
