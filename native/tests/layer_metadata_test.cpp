#include "layer_metadata.h"
#include "document.h"
#include "project_encode.h"
#include "project_import.h"
#include <iostream>
#include <cmath>
#include <stdexcept>
#define CHECK(x) do{if(!(x))throw std::runtime_error(#x);}while(false)
using namespace moon;
void groupProperties(){Document d(1,1);d.selectTimelineLayer(d.layer().id);CHECK(d.createLayerGroup());auto id=*d.selectedGroupId();d.selectTimelineRow({LayerPanelKind::Group,id,0});d.markSaved();auto h=d.historySize();d.beginLayerProperties({id});d.previewLayerName(U" parent ");d.previewLayerOpacity(.4);d.previewLayerBlendMode("screen");d.previewLayerDisplayColor(0x80403020);d.previewLayerDescription(U" note ");CHECK(!d.dirty()&&d.historySize()==h);d.cancelLayerOpacity();CHECK(d.findGroup(id)->opacity==1&&d.findGroup(id)->description.empty()&&!d.dirty());d.beginLayerProperties({id});d.previewLayerName(U" parent ");d.previewLayerOpacity(.4);d.previewLayerDisplayColor(0x80403020);d.previewLayerDescription(U" note ");d.commitLayerOpacity();CHECK(d.findGroup(id)->name==U"parent"&&d.findGroup(id)->description==U"note"&&d.findGroup(id)->opacity==.4&&d.historySize()==h+1);d.undo();CHECK(d.findGroup(id)->opacity==1&&d.findGroup(id)->description.empty());d.redo();CHECK(d.findGroup(id)->displayColor==0x80403020);d.setGroupLocked(id,true);d.beginLayerProperties({id});d.previewLayerOpacity(.7);d.previewLayerName(U"locked");d.commitLayerOpacity();CHECK(d.findGroup(id)->opacity==.4&&d.findGroup(id)->name==U"locked");}
void cumulativeProperties(){Document d(1,1);d.selectTimelineLayer(d.layer().id);CHECK(d.createLayerGroup());const auto id=*d.selectedGroupId();const auto history=d.historySize();d.beginLayerProperties({id});d.previewGroupCumulativeBlend(true);CHECK(d.findGroup(id)->cumulativeBlend&&d.historySize()==history);d.cancelLayerOpacity();CHECK(!d.findGroup(id)->cumulativeBlend);d.beginLayerProperties({id});d.previewGroupCumulativeBlend(true);d.commitLayerOpacity();CHECK(d.historySize()==history+1&&d.findGroup(id)->cumulativeBlend);d.undo();CHECK(!d.findGroup(id)->cumulativeBlend);d.redo();CHECK(d.findGroup(id)->cumulativeBlend);auto manifest=project::readProjectManifest(project::encodeEditableProject(d).bytes);auto imported=project::prepareEditableImport(manifest);CHECK(imported.timeline.groups.front().cumulativeBlend);d.setGroupLocked(id,true);const auto lockedHistory=d.historySize();d.beginLayerProperties({id});d.previewGroupCumulativeBlend(false);d.commitLayerOpacity();CHECK(d.findGroup(id)->cumulativeBlend&&d.historySize()==lockedHistory);}
void mixedPropertyFields(){
 Document seed(1,1);seed.selectTimelineLayer(seed.layer().id);CHECK(seed.createLayerGroup());
 auto imported=project::prepareEditableImport(project::readProjectManifest(project::encodeEditableProject(seed).bytes));
 imported.timeline.layers.front().name=U" layer ";imported.timeline.layers.front().description=U" layer note ";
 imported.timeline.groups.front().name=U" group ";imported.timeline.groups.front().description=U" group note ";
 auto d=project::createEditableDocument(std::move(imported));const auto layer=d.layer().id,group=d.timeline().state().groups.front().id;
 auto original=[&]{CHECK(d.layer().name==U" layer ");CHECK(d.layer().description==U" layer note ");CHECK(d.findGroup(group)->name==U" group ");CHECK(d.findGroup(group)->description==U" group note ");};
 original();const auto history=d.historySize();
 d.beginLayerProperties({group,layer,group,layer});d.previewLayerOpacity(.5);d.commitLayerOpacity();
 original();CHECK(d.historySize()==history+1);d.undo();original();CHECK(d.layer().opacity==1&&d.findGroup(group)->opacity==1);d.redo();original();
 auto current=d.historySize();d.beginLayerProperties({group,layer});d.commitLayerOpacity();original();CHECK(d.historySize()==current);
 d.beginLayerProperties({group,layer});d.previewLayerName(U" changed ");d.previewLayerDescription(U" changed note ");d.cancelLayerOpacity();original();CHECK(d.historySize()==current);
 d.beginLayerProperties({group,layer});d.previewLayerName(U" changed ");d.commitLayerOpacity();
 CHECK(d.layer().name==U"changed"&&d.findGroup(group)->name==U"changed");CHECK(d.layer().description==U" layer note "&&d.findGroup(group)->description==U" group note ");
 CHECK(d.historySize()==current+1);d.undo();original();d.redo();
 d.beginLayerProperties({group,layer});d.previewLayerDescription(U" changed note ");d.commitLayerOpacity();
 CHECK(d.layer().description==U"changed note"&&d.findGroup(group)->description==U"changed note");d.undo();CHECK(d.layer().description==U" layer note "&&d.findGroup(group)->description==U" group note ");
 auto encoded=project::prepareEditableImport(project::readProjectManifest(project::encodeEditableProject(d).bytes));
 CHECK(encoded.timeline.layers.front().description==U" layer note "&&encoded.timeline.groups.front().description==U" group note ");
}
void tilemapPropertyNames(){
 for(bool reverse:{false,true}){
  Document d(2,2);CHECK(d.createTilemapLayer(1,1,U"First"));const auto first=d.layer().id,set=d.layer().tilemapTilesetId;
  CHECK(d.createTilemapLayer(1,1,U"Second",set));const auto second=d.layer().id;
  auto resource=[&]()->const tiles::Tileset&{for(const auto& value:d.timeline().state().tilesets)if(value.id==set)return value;throw std::runtime_error("Missing shared resource");};
  const auto pixels=resource().pixels;const auto owner=resource().pixels.data();const auto slots=resource().tileSlots;
  const std::vector<std::string> targets=reverse?std::vector<std::string>{second,first}:std::vector<std::string>{first,second};
  const auto last=reverse?U"First":U"Second",undoLast=reverse?U"Second":U"First";
  const auto history=d.historySize();d.beginLayerProperties(targets);d.previewLayerName(U" draft ");CHECK(resource().name==U" draft ");d.cancelLayerOpacity();CHECK(resource().name==last&&d.historySize()==history);
  d.beginLayerProperties(targets);d.previewLayerName(U" renamed ");d.previewLayerOpacity(.5);d.previewLayerDescription(U"note");d.commitLayerOpacity();
  CHECK(resource().name==U"renamed"&&d.historySize()==history+1);d.undo();CHECK(resource().name==undoLast);d.redo();CHECK(resource().name==U"renamed");
  CHECK(resource().pixels==pixels&&resource().pixels.data()==owner&&resource().tileSlots==slots);
  auto imported=project::prepareEditableImport(project::readProjectManifest(project::encodeEditableProject(d).bytes));
  auto saved=std::find_if(imported.timeline.tilesets.begin(),imported.timeline.tilesets.end(),[&](const auto& value){return value.id==set;});CHECK(saved!=imported.timeline.tilesets.end()&&saved->name==U"renamed");
  d.selectTimelineLayer(first);d.setLayerLocked(true);const auto lockedHistory=d.historySize();d.beginLayerProperties(targets);d.previewLayerName(U"locked metadata");d.previewLayerOpacity(.2);d.commitLayerOpacity();CHECK(resource().name==U"locked metadata"&&d.historySize()==lockedHistory+1);d.undo();CHECK(resource().name==U"renamed");d.redo();CHECK(resource().name==U"locked metadata");CHECK(resource().pixels.data()==owner);
 }
 // A metadata-only transaction still reapplies the current tilemap name.
 Document d(1,1);CHECK(d.createTilemapLayer(1,1,U"Terrain"));const auto id=d.layer().id;
 d.beginLayerProperties({id});d.previewLayerName(U" draft ");d.previewLayerDisplayColor(0xff123456);d.cancelLayerOpacity();CHECK(d.timeline().state().tilesets.front().name==U"Terrain");
 d.beginLayerProperties({id});d.previewLayerDescription(U" note ");d.commitLayerOpacity();d.undo();CHECK(d.timeline().state().tilesets.front().name==U"Terrain");d.redo();CHECK(d.timeline().state().tilesets.front().name==U"Terrain");
}
int main(){try{groupProperties();cumulativeProperties();mixedPropertyFields();tilemapPropertyNames();CHECK(normalizeLayerDisplayColor(-1,12.5,300,0)==0x00ff0d00);CHECK(normalizeLayerDisplayColor(0,0,0,0).has_value());CHECK(!normalizeLayerDisplayColor(NAN,0,0,255));CHECK(trimLayerDescription(U"\ufeff \t说明\n第二行\r\n\u3000")==U"说明\n第二行");CHECK(layerMetadataHistoryBytes({"a",{},U"\U0001f600"},{"a",{},U"x"},U"A",U"B")==69);Document d(1,1);d.markSaved();auto id=d.layer().id;auto revision=d.contentRevision(),history=d.historySize();auto owner=d.timeline().thumbnailStorage(d.cel().id).owner;d.beginLayerProperties();d.previewLayerDisplayColor(0u);d.previewLayerDescription(U" \ufeff说明\n第二行\u3000 ");CHECK(!d.dirty()&&d.historySize()==history&&d.contentRevision()==revision);d.commitLayerOpacity();CHECK(d.layer().displayColor==0&&d.layer().description==U"说明\n第二行"&&d.historySize()==history+1&&d.dirty()&&d.contentRevision()==revision);d.undo();CHECK(!d.layer().displayColor&&d.layer().description.empty()&&d.contentRevision()==revision);d.redo();CHECK(d.layer().displayColor==0);CHECK(d.timeline().thumbnailStorage(d.cel().id).owner==owner);auto encoded=project::encodeEditableProject(d);auto manifest=project::readProjectManifest(encoded.bytes);CHECK(manifest.layers[0].displayColor==0&&manifest.layers[0].description=="说明\n第二行");auto prepared=project::prepareEditableImport(manifest);CHECK(prepared.timeline.layers[0].description==U"说明\n第二行");auto h=d.historySize();d.beginLayerProperties();d.previewLayerDisplayColor(0xff112233u);d.previewLayerDescription(U"cancel");d.cancelLayerOpacity();CHECK(d.layer().displayColor==0&&d.historySize()==h);d.setLayerLocked(true);d.beginLayerProperties({id});d.previewLayerDisplayColor(0x80112233u);d.previewLayerDescription(U" locked ");d.commitLayerOpacity();CHECK(d.layer().locked&&d.layer().displayColor==0x80112233&&d.layer().description==U"locked"&&d.contentRevision()==revision);d.undo();CHECK(d.layer().displayColor==0);d.addLayer();auto second=d.layer().id;d.beginLayerProperties({second});d.previewLayerDescription(U"B");d.previewLayerDisplayColor(0xff556677u);d.commitLayerOpacity();d.beginLayerProperties({id,second});d.previewLayerDisplayColor({});d.commitLayerOpacity();CHECK(!d.layer().displayColor&&d.layer().description==U"B"&&d.timeline().state().layers[1].description==U"说明\n第二行");d.undo();CHECK(d.layer().displayColor==0xff556677u);std::cout<<"Layer metadata history/locked/batch/IO passed\n";return 0;}catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
