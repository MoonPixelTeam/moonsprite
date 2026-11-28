#define NOMINMAX
#include "image_save.h"
#include "image_export.h"
#include "image_decode.h"
#include "gif_import.h"
#include "aseprite_save_policy.h"
#include "canvas_reference_image.h"
#include "pattern_brush_import.h"
#include "project_encode.h"
#include "project_import.h"
#include "aseprite_io.h"
#include "psd_import.h"
#include "raster_color_context.h"
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <roapi.h>
#include <fstream>
#include <iostream>
#ifdef GetObject
#undef GetObject
#endif
using namespace moon;
using namespace winrt::Windows::Data::Json;
Document fixture(bool indexed,const std::string& feature){
 const int width=feature=="many"?256:2;Document seed(width,1);auto state=seed.timeline().state();auto palette=seed.palette();palette.entries={{1,U"red",0xff0a14c8},{2,U"semi",0x80501e0a},{3,U"clear",0x00030201}};palette.slots={1,2,3};palette.independentOrder=std::vector<int>{1,2,3};
 if(feature=="many"){palette.entries.clear();palette.slots.clear();for(int i=0;i<256;++i){palette.entries.push_back({i+1,U"color",0xff000000u|Pixel(i)});palette.slots.push_back(i+1);}palette.independentOrder=palette.slots;}
 palette.nextId=feature=="many"?257:4;
 auto& surface=*state.cels.front().surface;surface.format=indexed?timeline::RasterFormat::Indexed:timeline::RasterFormat::Rgba;for(int i=0;i<width;++i){const auto& entry=palette.entries[feature=="many"?i:feature=="partial"?1:feature=="transparent"?2:0];surface.pixels[i]=indexed?Pixel(entry.id):entry.color;}
 if(feature=="offset")surface.offsetX=1;if(feature=="opacity"){state.layers.front().opacity=.5;state.cels.front().opacity=.5;}
 if(feature=="orphan-tiles")state.tilesets.push_back(tiles::blankTileset("unused",U"unused",1,1,"tile",1));
 if(feature=="orphan-tile-cel")state.cels.front().tilemap=tiles::blankCel(width,1,1,1);
 auto d=Document::fromImported(width,1,std::move(state),palette,"save-policy",U"Policy",std::make_shared<const std::vector<std::uint8_t>>());
 if(feature=="brush-resource"||feature=="combined-resources"){ProjectBrushResource brush;brush.metadata={"brush-resource","Brush","brushes/resource.gray","brushes/resource.rgba",1,1};brush.brush=createPatternBrushFromRgba(1,1,{51,34,17,255});d.setImportedProjectBrushes({brush});}
 if(feature=="slice-resource"||feature=="combined-resources")d.setImportedSlices({{"slice-resource",U"Slice",{0,0,1,1}}});
 if(feature=="reference-resource"||feature=="combined-resources")d.setImportedReferenceImages({{"reference-resource",1,1,std::make_shared<const std::vector<Pixel>>(std::vector<Pixel>{0xff112233})}});
 if(feature=="canvas-reference-resource"||feature=="combined-resources"){CanvasReference reference;reference.id="canvas-reference-resource";reference.src=std::make_shared<const std::string>(canvasReferenceDataUrl(encodeRgbaImagePng(1,1,{0xff112233}).png));reference.width=reference.height=1;d.addCanvasReference(reference);}
 if(feature=="timelapse-enabled"||feature=="timelapse-recorded"){d.mutableTimelapseSettings().enabled=true;if(feature=="timelapse-recorded")d.mutableTimelapseSettings().snapshots.emplace_back();}return d;
}
void verifyEncodedPixels(const std::filesystem::path& root){
 std::filesystem::create_directories(root);
 auto d=fixture(true,"opaque");
 for(auto format:{SaveImageFormat::Png,SaveImageFormat::Jpeg,SaveImageFormat::Gif}){
  const auto path=root/(std::wstring(L"indexed-opaque")+saveImageExtension(format));
  writeExportBytesAtomic(path,encodeSaveImage(d,format));
  const auto opened=format==SaveImageFormat::Gif?openGifAnimation(path):openRasterImage(path);
  if(opened.width()!=2||opened.height()!=1)throw std::runtime_error("Indexed encoded dimensions changed");
  for(auto pixel:opened.pixels()){
   if((pixel>>24)!=255)throw std::runtime_error("Indexed opaque image encoded as transparent");
   if(format!=SaveImageFormat::Jpeg&&pixel!=0xff0a14c8)throw std::runtime_error("Indexed lossless encoded color changed");
  }
 }
 auto before=fixture(false,"timelapse-enabled");auto recorded=fixture(false,"timelapse-recorded");
 if(asepriteApprovalCovers(imageSaveIssues(before,SaveImageFormat::Ase),imageSaveIssues(recorded,SaveImageFormat::Ase)))throw std::runtime_error("New timelapse loss must invalidate prior approval");
}
void verifyResourcePersistence(const std::filesystem::path& root){
 unsigned comparisons=0;for(bool indexed:{false,true})for(const auto* feature:{"brush-resource","slice-resource","reference-resource","canvas-reference-resource","combined-resources"}){auto d=fixture(indexed,feature);d.clearSourceArchiveForNewSnapshot();const auto pixels=d.canvasPixels();const RasterColorContext palette(d.palette().entries,d.palette().order(),d.colorMode(),d.pixelFormat());std::vector<Pixel> expectedRgba;for(auto pixel:pixels)expectedRgba.push_back(palette.rgba(d.cel().surface->format,pixel));const auto history=d.historyPosition(),revision=d.revision();const auto brushes=d.projectBrushes().size(),slices=d.slices().size(),references=d.referenceImages().size(),canvasReferences=d.canvasReferences().size();
 for(bool recovery:{false,true}){const auto encoded=recovery?project::encodeRecoveryProject(d):project::encodeEditableProject(d);const auto reopened=project::createEditableDocument(project::prepareEditableImport(project::readProjectManifest(encoded.bytes)));if(reopened.projectBrushes().size()!=brushes||reopened.slices().size()!=slices||reopened.referenceImages().size()!=references||reopened.canvasReferences().size()!=canvasReferences||reopened.canvasPixels()!=pixels)throw std::runtime_error("Native/recovery resource counts or artwork differ");if(references&&*reopened.referenceImages()[0].pixels!=*d.referenceImages()[0].pixels)throw std::runtime_error("Reference library pixels lost in native/recovery");if(canvasReferences&&*reopened.canvasReferences()[0].src!=*d.canvasReferences()[0].src)throw std::runtime_error("Canvas reference source bytes lost in native/recovery");++comparisons;}
 if(references||canvasReferences){for(const auto format:{SaveImageFormat::Png,SaveImageFormat::Aseprite,SaveImageFormat::Psd}){const auto path=root/(std::string(indexed?"indexed-":"rgba-")+feature+std::filesystem::path(saveImageExtension(format)).u8string());writeExportBytesAtomic(path,encodeSaveImage(d,format));const auto reopened=format==SaveImageFormat::Aseprite?openAseprite(path):format==SaveImageFormat::Psd?openPsd(path):openRasterImage(path);if(!reopened.referenceImages().empty()||!reopened.canvasReferences().empty()||reopened.canvasPixels()!=expectedRgba)throw std::runtime_error(std::string(indexed?"indexed ":"rgba ")+feature+" format="+std::to_string(int(format))+" lost refs="+std::to_string(reopened.referenceImages().size())+" canvasRefs="+std::to_string(reopened.canvasReferences().size())+" pixel="+std::to_string(reopened.canvasPixels().front())+" expected="+std::to_string(expectedRgba.front()));++comparisons;}}
 if(d.historyPosition()!=history||d.revision()!=revision||d.projectBrushes().size()!=brushes||d.slices().size()!=slices||d.referenceImages().size()!=references||d.canvasReferences().size()!=canvasReferences||d.canvasPixels()!=pixels)throw std::runtime_error("Resource compatibility checks/encoders changed live document");
 }std::cout<<comparisons<<" actual resource persistence boundaries verified; reference warning product decision still pending\n";
}
int wmain(int argc,wchar_t** argv){auto hr=RoInitialize(RO_INIT_MULTITHREADED);int failures=0;try{
 if(argc!=2)throw std::runtime_error("Expected oracle path");std::ifstream in(std::filesystem::path(argv[1]),std::ios::binary);const std::string data{std::istreambuf_iterator<char>(in),{}};const auto cases=JsonObject::Parse(winrt::to_hstring(data)).GetNamedArray(L"cases");if(cases.Size()!=330)throw std::runtime_error("Wrong case count");
 for(const auto& v:cases){const auto row=v.GetObject();const auto feature=winrt::to_string(row.GetNamedString(L"feature")),format=winrt::to_string(row.GetNamedString(L"format"));const bool indexed=row.GetNamedBoolean(L"indexed");if(feature=="orphan-tile-cel"){bool rejected=false;try{auto invalid=fixture(indexed,feature);}catch(const std::exception& e){rejected=std::string(e.what()).find("Tile cells on raster layer")!=std::string::npos;}if(!rejected)throw std::runtime_error("Invalid raster tile cell must be rejected");continue;}auto d=fixture(indexed,feature);auto actual=imageSaveIssues(d,format=="png-auto"?SaveImageFormat::Png:format=="moonsprite"?SaveImageFormat::Native:saveImageFormat("x."+format));std::vector<std::string> expected;for(const auto& issue:row.GetNamedArray(L"issues"))expected.push_back(winrt::to_string(issue.GetString()));std::sort(actual.begin(),actual.end());if(actual!=expected){std::cerr<<(indexed?"indexed ":"rgba ")<<feature<<" "<<format<<" expected:";for(auto& s:expected)std::cerr<<s<<",";std::cerr<<" got:";for(auto& s:actual)std::cerr<<s<<",";std::cerr<<"\n";++failures;}}
 const auto output=std::filesystem::path(argv[1]).parent_path()/"encode-owned";verifyEncodedPixels(output);verifyResourcePersistence(output);
 if(!failures)std::cout<<"308 actual legacy save compatibility contracts passed; 22 structurally invalid legacy inputs rejected\n";
 }catch(const std::exception& e){std::cerr<<e.what()<<"\n";failures=1;}if(SUCCEEDED(hr)){winrt::clear_factory_cache();RoUninitialize();}return failures?1:0;
}