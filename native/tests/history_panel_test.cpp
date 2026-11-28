#include "history_label_language.h"
#include "document.h"
#include "history_panel_model.h"
#include <iostream>
#include <stdexcept>
using namespace moon;
#define CHECK(...) do{if(!(__VA_ARGS__))throw std::runtime_error(#__VA_ARGS__);}while(false)
int main(){try{
 CHECK(historyLabelTranslationKey(U"拖动图层")==U"core.layerOperations.reorderLayers");CHECK(historyLabelTranslationKey(U"魔术橡皮擦")==U"native.history.magicEraser");
 {Document reordered(1,1);reordered.addLayer();const auto id=reordered.layer().id;reordered.moveLayer(1);CHECK(reordered.historyTimeline().entries.back().label==U"拖动图层");reordered.undo();CHECK(reordered.layer().id==id);reordered.redo();CHECK(reordered.layer().id==id);}

 CHECK(historyLabelTranslationKey(U"交叉淡化补间") == U"timeline.tween.title");
 CHECK(historyLabelTranslationKey(U"变换补间") == U"timeline.tween.title");
 CHECK(historyLabelTranslationKey(U"亮度/对比度") == U"adjustment.title.brightnessContrast");
 CHECK(historyLabelTranslationKey(U"反转单元格顺序") == U"timeline.reverseCels");
 CHECK(historyLabelTranslationKey(U"反转帧顺序") == U"timeline.reverseFrames");
 CHECK(historyLabelTranslationKey(U"取消选择") == U"app.menu.select.deselect");
 CHECK(historyLabelTranslationKey(U"图像大小") == U"imageResize.title");
 CHECK(historyLabelTranslationKey(U"图层属性") == U"workspace.history.layerProperties");
 CHECK(historyLabelTranslationKey(U"平滑") == U"canvas.history.smooth");
 CHECK(historyLabelTranslationKey(U"擦除自由瓦片") == U"canvas.history.eraseFreeTiles");
 CHECK(historyLabelTranslationKey(U"清空未使用瓦片") == U"tileset.clearUnused");
 CHECK(historyLabelTranslationKey(U"源瓦片") == U"freeTiles.sources");
 CHECK(historyLabelTranslationKey(U"画布大小") == U"canvasResize.title");
 CHECK(historyLabelTranslationKey(U"移动瓦片选区内容") == U"workspace.history.moveSelectionContent");
 CHECK(historyLabelTranslationKey(U"粘贴到图层") == U"workspace.history.pasteToLayer");
 CHECK(historyLabelTranslationKey(U"蒙版属性") == U"workspace.history.layerProperties");
 CHECK(historyLabelTranslationKey(U"回档工程备份").empty());CHECK(historyLabelTranslationKey(U"Plugin custom name").empty());

 Document d(4,4);d.beginStroke({0,0},0xff123456);CHECK(d.commitStroke());d.addLayer();d.addFrame();const auto* pixels=d.pixels().data();const auto revision=d.revision(),content=d.contentRevision();const auto timeline=d.historyTimeline();CHECK(timeline.position==3&&timeline.entries.size()==3);CHECK(timeline.entries[0].label==U"绘制"&&timeline.entries[1].label==U"新建图层"&&timeline.entries[2].label==U"新建动画帧");CHECK(d.pixels().data()==pixels&&d.revision()==revision&&d.contentRevision()==content);
 CHECK(d.setHistoryPosition(1));CHECK(d.historyPosition()==1&&d.timeline().state().layers.size()==1&&d.timeline().state().frames.size()==1&&d.pixels()[0]==0xff123456);CHECK(d.setHistoryPosition(3));CHECK(d.timeline().state().layers.size()==2&&d.timeline().state().frames.size()==2);CHECK(d.setHistoryPosition(10000)&&d.historyPosition()==3);
 const auto hidden=std::vector<std::u32string>{historyDisplayType(U"新建图层")};const auto visible=historyVisibleEntries(d.historyTimeline(),hidden);CHECK(visible.size()==3&&visible[0].position==0&&visible[1].position==1&&visible[2].position==3);CHECK(d.historySize()==3);CHECK(d.setHistoryPosition(2)&&d.historyPosition()==2);d.beginStroke({1,1},0xffabcdef);CHECK(!d.setHistoryPosition(0)&&d.strokeActive());d.cancelStroke();d.addLayer();CHECK(!d.canRedo()&&d.historySize()==3&&d.historyTimeline().entries.back().label==U"新建图层");
 CHECK(historyDisplayType(U"New Layer")==historyDisplayType(U"新建图层"));
 {HistoryPanelTimeline mixed; mixed.position=3;mixed.entries={{1,U"新建图层"},{2,U"New Layer"},{3,U"Custom plugin operation"}};auto visible=historyVisibleEntries(mixed,{historyDisplayType(U"新建图层")});CHECK(visible.size()==2&&visible[1].position==3&&visible[1].label==U"Custom plugin operation");CHECK(mixed.entries[0].label==U"新建图层"&&mixed.entries[1].label==U"New Layer");auto options=historyDisplayOptions({U"New Layer",U"Custom plugin operation"},{});CHECK(std::count_if(options.begin(),options.end(),[](const auto& item){return item.id==historyDisplayType(U"新建图层");})==1);}
 for(const auto& alias:historyLabelAliases())CHECK(historyDisplayType(alias.first)==alias.second);
 CHECK(historyDisplayType(U"unknown")==U"label:unknown");const auto& catalog=historyLabelCatalog();CHECK(!catalog.empty());CHECK(historyDisplayType(catalog.front().second)==catalog.front().first);auto options=historyDisplayOptions({U"未知原生操作"},{U"label:已隐藏操作"});CHECK(std::any_of(options.begin(),options.end(),[](const auto& row){return row.id==U"label:已隐藏操作"&&row.label==U"已隐藏操作";}));CHECK(historyVisibleEntries(d.historyTimeline(),{historyDisplayType(U"新建图层"),historyDisplayType(U"绘制")}).size()==1);
 CHECK(historyRevealScroll(20,40,0,100,300)==0);CHECK(historyRevealScroll(120,140,0,100,300)==40);CHECK(historyRevealScroll(20,40,100,100,300)==20);CHECK(historyRevealScroll(0,20,900,100,300)==0);
 const auto oldRevision=d.revision();const auto oldHistoryRevision=d.historyRevision();const auto snapshot=d.pixels();d.setHistoryEntryLimit(1);CHECK(d.historySize()==1&&d.historyPosition()==1&&d.historyRevision()>oldHistoryRevision&&d.revision()==oldRevision&&d.pixels()==snapshot);CHECK(d.setHistoryPosition(0));CHECK(d.setHistoryPosition(1));
 Document other(1,1);CHECK(other.historyTimeline().entries.empty()&&other.historyPosition()==0);{Document::HistoryLabelScope label(other,U"橡皮擦");other.beginStroke({0,0},0xff000000);other.commitStroke();}CHECK(other.historyTimeline().entries.back().label==U"橡皮擦");other.beginStroke({0,0},0xff123456);other.commitStroke();CHECK(other.historyTimeline().entries.back().label==U"绘制");
 Document groups(1,1);groups.clearTimelineSelection();CHECK(groups.createLayerGroup());CHECK(groups.historyTimeline().entries.back().label==U"新建图层组");CHECK(groups.setHistoryPosition(0)&&groups.timeline().state().groups.empty());CHECK(groups.setHistoryPosition(1)&&groups.timeline().state().groups.size()==1);
 {int owner=0;setHistoryLabelTranslator(&owner,[](const std::u32string& label){return label==U"新建图层"?std::u32string(U"New Layer"):label;});Document localized(1,1);localized.addLayer();CHECK(localized.historyTimeline().entries.back().label==U"New Layer");clearHistoryLabelTranslator(&owner);localized.addLayer();CHECK(localized.historyTimeline().entries.front().label==U"New Layer"&&localized.historyTimeline().entries.back().label==U"新建图层");localized.undo();localized.redo();CHECK(localized.historyTimeline().entries.front().label==U"New Layer");setHistoryLabelTranslator(&owner,[](const auto&){return std::u32string(U"translated");});{LiteralHistoryLabels literal;Document custom(1,1);custom.addLayer();CHECK(custom.historyTimeline().entries.back().label==U"新建图层");}clearHistoryLabelTranslator(&owner);}
 for(bool freeSource:{false,true})for(const auto& label:std::vector<std::u32string>{U"绘制",U"橡皮擦",U"喷枪",U"平滑笔刷",U"魔术橡皮擦"}){
  Document target(4,4);if(freeSource){CHECK(target.createFreeTileLayer(U"History source"));target.setFreeTilePaintMode(false);}else{target.beginStroke({0,0},0xff123456);CHECK(target.commitStroke());CHECK(target.createAttachedMask(target.layer().id,target.frame().id));CHECK(target.selectAttachedMask(target.layer().id,target.frame().id,true));}
  const auto before=target.historyPosition();target.beginStroke({1,1},0xff000000);CHECK(target.strokeActive());{Document::HistoryLabelScope named(target,label);CHECK(target.commitStroke());}CHECK(target.historyPosition()==before+1&&target.historyTimeline().entries.back().label==label);target.undo();CHECK(target.historyPosition()==before);target.redo();CHECK(target.historyPosition()==before+1&&target.historyTimeline().entries.back().label==label);
  target.beginStroke({2,2},0xff555555);CHECK(target.strokeActive());target.cancelStroke();CHECK(target.historyPosition()==before+1);
 }
 std::cout<<"History timeline, jump, filtering, labels, budget and isolation passed\n";return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
