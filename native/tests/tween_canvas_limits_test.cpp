#include "document.h"
#include "project_encode.h"
#include "project_import.h"
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <fstream>
#include <iostream>
#include <sstream>
using namespace moon;
using namespace winrt::Windows::Data::Json;
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
int wmain(int argc,wchar_t** argv){winrt::init_apartment();try{
 check(argc==2,"Expected actual legacy oracle");std::ifstream input(argv[1]);std::ostringstream text;text<<input.rdbuf();auto rows=JsonObject::Parse(winrt::to_hstring(text.str())).GetNamedArray(L"cases");check(rows.Size()==60,"Missing canvas cases");int count=0;
 for(const auto& item:rows){auto row=item.GetObject();int w=int(row.GetNamedNumber(L"width")),h=int(row.GetNamedNumber(L"height")),dx=int(row.GetNamedNumber(L"dx")),dy=int(row.GetNamedNumber(L"dy"));bool crop=row.GetNamedBoolean(L"crop"),expected=row.GetNamedBoolean(L"accepted");auto mode=winrt::to_string(row.GetNamedString(L"mode"));
  timeline::State state;state.layers={{"A",U"Raster"}};state.frames={{"start",100},{"end",100}};timeline::Surface s;s.width=s.height=1;s.pixels={0xff332211};timeline::Cel cel;cel.id="a";cel.layerId="A";cel.frameId="start";cel.surface=s;state.cels.push_back(cel);cel.id="b";cel.frameId="end";cel.surface->offsetX=dx;cel.surface->offsetY=dy;state.cels.push_back(cel);
  auto doc=Document::fromImported(w,h,std::move(state),PaletteState{},"limits",U"Limits",std::make_shared<const std::vector<std::uint8_t>>());doc.clearSourceArchiveForNewSnapshot();const auto history=doc.historySize();bool accepted=false;
  try{if(mode=="transform"){TransformTweenOptions o;o.frameCount=1;o.offsetX=dx;o.offsetY=dy;o.autoCropCanvas=crop;accepted=doc.generateTransformTween("start","A",o);}else{CrossfadeTweenOptions o;o.frameCount=1;o.autoCropCanvas=crop;o.betweenMode=mode=="crossfade"?TweenBetweenMode::Crossfade:TweenBetweenMode::Morph;accepted=doc.generateCrossfadeTween("start","A",o);}}catch(const std::length_error&){}
  if(accepted!=expected){std::cerr<<mode<<" crop="<<crop<<" "<<w<<"x"<<h<<" delta="<<dx<<","<<dy<<" expected="<<expected<<" actual="<<accepted<<"\n";return 1;}
  if(!accepted){check(doc.width()==w&&doc.height()==h&&doc.historySize()==history&&doc.timeline().state().frames.size()==2,"Rejected tween mutated document");check(doc.timeline().findCelById("a")->surface->pixels==s.pixels,"Rejected tween mutated pixels");continue;}
  auto canvas=row.GetNamedObject(L"canvas");int ow=int(canvas.GetNamedNumber(L"width")),oh=int(canvas.GetNamedNumber(L"height"));check(doc.width()==ow&&doc.height()==oh,"Canvas differs from legacy");check(doc.historySize()==history+1&&doc.timeline().state().frames.size()==3,"Tween not one history operation");const auto frame=doc.frame().id;const auto pixels=doc.timeline().findCel("A",frame)->surface->pixels;
  doc.undo();check(doc.width()==w&&doc.height()==h&&doc.timeline().state().frames.size()==2,"Undo did not restore canvas");check(doc.timeline().findCelById("a")->surface->pixels==s.pixels,"Undo changed original pixels");doc.redo();check(doc.width()==ow&&doc.height()==oh&&doc.timeline().findCel("A",frame)->surface->pixels==pixels,"Redo differs from committed tween");
  if(std::uint64_t(ow)*oh<200000){auto loaded=project::createEditableDocument(project::prepareEditableImport(project::readProjectManifest(project::encodeEditableProject(doc).bytes)));check(loaded.width()==ow&&loaded.height()==oh&&loaded.timeline().findCel("A",frame)->surface->pixels==pixels,"Saved tween changed dimensions or pixels");}
  ++count;
 }
 std::cout<<"60 actual legacy canvas cases; "<<count<<" accepted with Undo/Redo, small rasters save/reopened\n";return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
