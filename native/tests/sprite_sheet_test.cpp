#include "sprite_sheet.h"
#include <iostream>
using namespace moon;
void check(int line,bool x){if(!x)throw std::runtime_error("sprite sheet regression at line "+std::to_string(line));}
int main(){try{
 Document d(1,1);d.beginStroke({0,0},0xff0000ff);d.commitStroke();auto first=d.frame().id;d.addFrame();d.beginStroke({0,0},0xff00ff00);d.commitStroke();d.addFrame();d.beginStroke({0,0},0xffff0000);d.commitStroke();d.markSaved();SpriteSheetOptions o;o.constraint=SheetConstraint::FixedColumns;o.fixedColumns=2;auto sheet=encodeSpriteSheet(d,o);check(__LINE__,sheet.width==2&&sheet.height==2&&sheet.pixels==std::vector<Pixel>({0xff0000ff,0xff00ff00,0xffff0000,0}));
 o.layout=SheetLayout::Columns;o.constraint=SheetConstraint::FixedRows;o.fixedRows=2;sheet=encodeSpriteSheet(d,o);check(__LINE__,sheet.pixels==std::vector<Pixel>({0xff0000ff,0xffff0000,0xff00ff00,0}));
 o.layout=SheetLayout::Rows;o.constraint=SheetConstraint::FixedWidth;o.fixedWidth=5;sheet=encodeSpriteSheet(d,o);check(__LINE__,sheet.width==5&&sheet.height==1&&sheet.pixels[3]==0);
 d.addLinkedFrame();o.constraint=SheetConstraint::None;o.mergeDuplicates=true;sheet=encodeSpriteSheet(d,o);check(__LINE__,sheet.width==3);d.addFrame();o.ignoreEmpty=true;check(__LINE__,encodeSpriteSheet(d,o).width==3);
 d.selectFrame(first);o.frameScope="selected";check(__LINE__,encodeSpriteSheet(d,o).width==1);d.selectFrame(first);o.frameScope="all";auto active=d.frame().id;auto h=d.historySize(),revision=d.revision();encodeSpriteSheet(d,o);check(__LINE__,d.frame().id==active&&d.historySize()==h&&d.revision()==revision);
 SpriteSheetOptions m;m.layout=SheetLayout::Rows;m.constraint=SheetConstraint::FixedWidth;m.fixedWidth=5;auto metrics=spriteSheetMetrics(3,2,1,m);check(__LINE__,metrics.columns==2&&metrics.rows==2&&metrics.width==5&&metrics.height==2);m.layout=SheetLayout::Columns;m.constraint=SheetConstraint::FixedHeight;m.fixedHeight=1;metrics=spriteSheetMetrics(3,2,2,m);check(__LINE__,metrics.columns==3&&metrics.rows==1&&metrics.width==6&&metrics.height==2);
 // Legacy resolveSpriteSheetArea uses canvas when a selection no longer exists.
 SpriteSheetOptions missingSelection;missingSelection.selection=true;
 const auto canvasFallback=buildSpriteSheetImage(d,missingSelection),fullCanvas=buildSpriteSheetImage(d,{});
 check(__LINE__,canvasFallback.width==fullCanvas.width&&canvasFallback.height==fullCanvas.height&&canvasFallback.pixels==fullCanvas.pixels);
 // AC-FS-007: an animation with a duplicate frame and an empty frame,
 // cropped by a real named slice, filters independently of the outside pixels.
 {Document sliced(2,2);sliced.beginStroke({1,0},0xff332211);sliced.commitStroke();sliced.addLinkedFrame(true);sliced.addFrame();
  sliced.setImportedSlices({{"sheet-slice",U"Slice",{1,0,1,2}}});const auto revision=sliced.revision(),history=sliced.historySize();
  SpriteSheetOptions crop;crop.sliceId="sheet-slice";crop.ignoreEmpty=true;crop.mergeDuplicates=true;
  const auto image=buildSpriteSheetImage(sliced,crop);check(__LINE__,image.width==1&&image.height==2&&image.pixels==std::vector<Pixel>({0xff332211,0}));
  const auto made=createSpriteSheetDocument(sliced,crop);check(__LINE__,made.pixels()==image.pixels&&made.slices().empty()&&made.timeline().state().frames.size()==1&&made.layer().name==U"精灵表"&&sliced.historySize()==history&&sliced.revision()==revision);
 }
 // Multiple surviving slice frames prove row/column placement after filtering.
 {Document source(2,1);source.beginStroke({1,0},0xff000011);source.commitStroke();source.addLinkedFrame(true);source.addFrame();
  source.addFrame();source.beginStroke({1,0},0xff000022);source.commitStroke();source.addFrame();source.beginStroke({1,0},0xff000033);source.commitStroke();
  source.setImportedSlices({{"layout-slice",U"Layout",{1,0,1,1}}});source.markSaved();const auto revision=source.revision(),history=source.historySize();const auto active=source.frame().id;
  SpriteSheetOptions options;options.sliceId="layout-slice";options.ignoreEmpty=true;options.mergeDuplicates=true;options.constraint=SheetConstraint::FixedColumns;options.fixedColumns=2;
  auto rows=encodeSpriteSheet(source,options);check(__LINE__,rows.width==2&&rows.height==2&&rows.pixels==std::vector<Pixel>({0xff000011,0xff000022,0xff000033,0}));
  options.layout=SheetLayout::Columns;options.constraint=SheetConstraint::FixedRows;options.fixedRows=2;auto columns=encodeSpriteSheet(source,options);check(__LINE__,columns.width==2&&columns.height==2&&columns.pixels==std::vector<Pixel>({0xff000011,0xff000033,0xff000022,0}));
  check(__LINE__,source.frame().id==active&&source.revision()==revision&&source.historySize()==history&&!source.dirty());
 }
 // Split layers retain timeline order, independent duplicate/empty filtering,
 // and transparent padding when component sheets have different widths.
 Document split(1,1);split.beginStroke({0,0},0xff0000ff);split.commitStroke();auto bottom=split.layer().id;auto f1=split.frame().id;
 split.addFrame();auto f2=split.frame().id;split.beginStroke({0,0},0xff00ff00);split.commitStroke();
 split.addLayer();split.selectFrame(f1);split.beginStroke({0,0},0xffff0000);split.commitStroke();split.selectFrame(f2);split.beginStroke({0,0},0xffff0000);split.commitStroke();split.markSaved();
 const auto sourcePixels=split.pixels();const auto history=split.historySize();
 SpriteSheetOptions sp;sp.layerScope="all";sp.splitLayers=true;sp.mergeDuplicates=true;auto result=buildSpriteSheetImage(split,sp);
 check(__LINE__,result.width==2&&result.height==2);check(__LINE__,result.pixels==std::vector<Pixel>({0xffff0000,0,0xff0000ff,0xff00ff00}));
 timeline::LoopSection loop;loop.name=U"reverse";loop.startFrameId=f1;loop.endFrameId=f2;loop.direction="reverse";split.createLoopSection(loop);sp.splitLoopSections=true;result=buildSpriteSheetImage(split,sp);check(__LINE__,result.pixels==std::vector<Pixel>({0xffff0000,0,0xff00ff00,0xff0000ff}));
 sp.layerScope="selected";sp.selectedLayerIds={bottom};sp.mergeDuplicates=false;result=encodeSpriteSheet(split,sp);check(__LINE__,!result.png.empty()&&result.width==2&&result.height==1);
 check(__LINE__,split.pixels()==sourcePixels&&split.historySize()==history+1);
 Document empty(1,1);empty.addLayer();SpriteSheetOptions ep;ep.splitLayers=true;ep.ignoreEmpty=true;bool noItems=false;try{buildSpriteSheetImage(empty,ep);}catch(const std::runtime_error&){noItems=true;}check(__LINE__,noItems);
 // Indexed sheets use rendered palette colors for empty/duplicate filtering.
 Document indexed(3,2);indexed.beginStroke({1,0},indexed.palette().entries.front().color);indexed.commitStroke();indexed.beginStroke({2,1},indexed.palette().entries.back().color);indexed.commitStroke();indexed.addLinkedFrame(true);indexed.addFrame();indexed.addLayer();indexed.beginStroke({0,1},indexed.palette().entries.back().color);indexed.commitStroke();indexed.setLayerOpacity(.5);check(__LINE__,indexed.convertColorMode(color_mode::Mode::Indexed));
 for(int variant=0;variant<5;++variant){SpriteSheetOptions options;options.mergeDuplicates=true;options.ignoreEmpty=true;options.splitLayers=variant==1;options.layerScope=variant==1?"all":"visible";if(variant==2){options.selection=true;indexed.commitSelection({},SelectionMask{0,0,3,2,{0,1,0,1,0,1}});}if(variant==3){options.frameScope="selected";}if(variant==4){options.layerScope="selected";options.selectedLayerIds={indexed.layer().id};}
 const auto revision=indexed.revision(),history=indexed.historyPosition();const auto raw=indexed.timeline().resolveSurface(indexed.cel().id).surface->pixels;auto actual=encodeSpriteSheet(indexed,options);auto created=createSpriteSheetDocument(indexed,options);check(__LINE__,created.colorMode()==color_mode::Mode::Rgba&&created.width()==actual.width&&created.height()==actual.height&&created.pixels()==actual.pixels);check(__LINE__,indexed.revision()==revision&&indexed.historyPosition()==history&&indexed.timeline().resolveSurface(indexed.cel().id).surface->pixels==raw);
 check(__LINE__,indexed.convertColorMode(color_mode::Mode::Rgba));auto expected=encodeSpriteSheet(indexed,options);check(__LINE__,actual.width==expected.width&&actual.height==expected.height&&actual.pixels==expected.pixels&&actual.png==expected.png);indexed.undo();
 }
 // Legacy renderSpriteSheetFrame reveals selected ancestors and disables
 // clipping only for a partial isolation; the source stays unchanged.
 Document grouped(1,1);grouped.beginStroke({0,0},0xff123456);grouped.commitStroke();const auto child=grouped.layer().id;
 grouped.selectTimelineLayer(child);check(__LINE__,grouped.createLayerGroup());const auto parent=*grouped.selectedGroupId();
 grouped.setGroupVisible(parent,false);grouped.addLayer();const auto outside=grouped.layer().id;
 SpriteSheetOptions isolated;isolated.layerScope="selected";isolated.selectedLayerIds={child};
 auto isolatedImage=buildSpriteSheetImage(grouped,isolated);check(__LINE__,isolatedImage.pixels==std::vector<Pixel>({0xff123456}));
 check(__LINE__,!grouped.findGroup(parent)->visible);
 isolated.layerScope="visible";isolated.splitLayers=true;isolated.ignoreEmpty=true;bool hiddenExcluded=false;
 try{buildSpriteSheetImage(grouped,isolated);}catch(const std::runtime_error&){hiddenExcluded=true;}check(__LINE__,hiddenExcluded);
 Document clipped(1,1);const auto base=clipped.layer().id;clipped.addLayer();const auto top=clipped.layer().id;
 clipped.beginStroke({0,0},0xff123456);clipped.commitStroke();check(__LINE__,clipped.toggleClippingMask());
 isolated.layerScope="selected";isolated.splitLayers=false;isolated.ignoreEmpty=false;isolated.selectedLayerIds={top};
 check(__LINE__,buildSpriteSheetImage(clipped,isolated).pixels==std::vector<Pixel>({0xff123456}));
 isolated.selectedLayerIds={base,top};check(__LINE__,buildSpriteSheetImage(clipped,isolated).pixels==std::vector<Pixel>({0}));
 // Actual legacy fixed width/height oracle, with bounded thin raster storage.
 for(bool tall:{false,true})for(int size:{32770,262144}){
  Document source(1,1);source.beginStroke({0,0},0xff332211);source.commitStroke();SpriteSheetOptions range;
  range.layout=tall?SheetLayout::Columns:SheetLayout::Rows;range.constraint=tall?SheetConstraint::FixedHeight:SheetConstraint::FixedWidth;range.fixedWidth=range.fixedHeight=size;
  auto image=buildSpriteSheetImage(source,range);check(__LINE__,image.width==(tall?1:size)&&image.height==(tall?size:1)&&image.pixels.front()==0xff332211&&image.pixels.back()==0);
  auto created=createSpriteSheetDocument(source,range);check(__LINE__,created.width()==image.width&&created.height()==image.height&&created.pixels()==image.pixels&&created.dirty()&&!created.canUndo());
 }
 // Actual legacy automatic two-frame oracle exceeds the fixed-size input cap.
 for(bool tall:{false,true}){
  Document source(tall?1:262144,tall?262144:1);source.beginStroke({0,0},0xff332211);source.commitStroke();source.addLinkedFrame(true);
  SpriteSheetOptions range;range.layout=tall?SheetLayout::Vertical:SheetLayout::Horizontal;
  auto created=createSpriteSheetDocument(source,range);
  check(__LINE__,created.width()==(tall?1:524288)&&created.height()==(tall?524288:1)&&created.pixels()[0]==0xff332211&&created.pixels()[262144]==0xff332211&&created.pixels().back()==0);
 }
 std::cout<<"sprite sheet checks passed\n";return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
