#include "image_export.h"
#include "project_import.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <zlib.h>
namespace moon {struct RasterHistoryFixture {
 static void install(Document& d,timeline::State state){d.timeline_=timeline::Timeline(std::move(state));d.activeLayerId_="l";d.activeFrameId_="f";d.projectActiveCelOpacities();}
};}
using namespace moon;void check(bool x){if(!x)throw std::runtime_error("image export regression");}
static std::vector<std::uint8_t> readBytes(const std::filesystem::path& path){
 std::ifstream input(path,std::ios::binary);
 if(!input)throw std::runtime_error("Cannot open export test input: "+path.u8string());
 return {std::istreambuf_iterator<char>(input),{}};
}

static void checkStreamedPng(const std::filesystem::path& directory){
 auto document=Document::fromImage(3,2,{0xff112233,0,0x80887766,0x00123456,0xff335577,0},U"streaming");
 const auto path=directory/"streaming.png";
 for(int percent:{50,175,400})for(bool indexed:{false,true})
  for(auto protection:{ExportProtection::Off,ExportProtection::Blur,ExportProtection::BlurNoise}){
   StaticImageExportOptions options;
   options.scalePercent=percent;
   options.automatic=indexed;
   options.protection=protection;
   const auto reference=encodeStaticImagePng(document,options);
   check(writeStaticImagePngAtomic(path,document,options));
   check(readBytes(path)==reference.png);
  }
 const auto previous=readBytes(path);
 int checks=0;
 StaticImageExportOptions options;
 options.scalePercent=6400;
 check(!writeStaticImagePngAtomic(path,document,options,[&]{return ++checks>=12;}));
 check(readBytes(path)==previous);
 for(const auto& file:std::filesystem::directory_iterator(directory))
  check(file.path().extension()!=L".tmp");
}

static int checkLargeProject(const std::filesystem::path& directory,const std::filesystem::path& projectPath){
 std::filesystem::create_directories(directory);
 auto archive=std::make_shared<const project::Bytes>(readBytes(projectPath));
 auto document=std::make_unique<Document>(
  project::createEditableDocument(project::prepareEditableImport(project::readProjectManifest(archive))));
 const auto revision=document->revision();
 const auto history=document->historyPosition();
 for(bool automatic:{false,true}){
  StaticImageExportOptions options;
  options.scalePercent=300;
  options.automatic=automatic;
  const auto path=directory/(automatic?"large-auto.png":"large-rgba.png");
  check(std::uint64_t(document->width())*document->height()*9>64ull*1024*1024);
  check(writeStaticImagePngAtomic(path,*document,options));
  std::cout<<path.filename().string()<<" "<<document->width()*3<<"x"<<document->height()*3
           <<" "<<std::filesystem::file_size(path)<<" bytes\n";
 }
 check(document->revision()==revision&&document->historyPosition()==history);
 return 0;
}
std::vector<Pixel> decode(const StaticImageExport& image){std::vector<unsigned char> bytes;const auto& png=image.png;for(std::size_t i=8;i+12<=png.size();){std::uint32_t n=0;for(int c=0;c<4;++c)n=(n<<8)|png[i+c];if(std::string((const char*)png.data()+i+4,4)=="IDAT")bytes.insert(bytes.end(),png.begin()+i+8,png.begin()+i+8+n);i+=n+12;}std::vector<unsigned char> raw((std::size_t(image.width)*4+1)*image.height);uLongf size=raw.size();check(uncompress(raw.data(),&size,bytes.data(),bytes.size())==Z_OK&&size==raw.size());std::vector<Pixel> out;for(int y=0;y<image.height;++y)for(int x=0;x<image.width;++x){const auto i=std::size_t(y)*(image.width*4+1)+1+x*4;out.push_back(raw[i]|(Pixel(raw[i+1])<<8)|(Pixel(raw[i+2])<<16)|(Pixel(raw[i+3])<<24));}return out;}
int wmain(int argc,wchar_t** argv){try{
 if(argc==3)return checkLargeProject(argv[1],argv[2]);
 // Missing current-frame Cel must export transparent pixels without mutation.
 {Document empty(2,1);timeline::State state;state.frames={{"f",100}};state.layers.push_back({"l",U"Layer"});RasterHistoryFixture::install(empty,std::move(state));const auto revision=empty.revision(),history=empty.historySize();
  for(int target=0;target<3;++target){StaticImageExportOptions o;if(target==1)o.layerId="l";if(target==2){o.selection=true;empty.previewSelection(SelectionMask{0,0,1,1,{}});}const auto image=encodeStaticImagePng(empty,o);check(image.pixels==std::vector<Pixel>(target==2?1:2,0)&&decode(image)==image.pixels);check(!encodeStaticImageBmp(empty,o).bytes.empty()&&!encodeStaticImageSvg(empty,o).bytes.empty()&&!encodeStaticImageIco(empty,o).bytes.empty()&&!encodeStaticImageJpeg(empty,o).bytes.empty());}
  check(empty.revision()==revision&&empty.historySize()==history&&empty.timeline().state().cels.empty());}
 check(argc==2);auto dir=std::filesystem::path(argv[1]);std::filesystem::create_directories(dir);Document d(3,2);d.beginStroke({1,0},0x80112233);d.commitStroke();d.beginStroke({2,1},0xff445566);d.commitStroke();d.markSaved();auto before=d.pixels();auto out=encodeStaticImagePng(d);check(out.width==3&&out.height==2&&out.png.size()>32&&out.png[0]==137);check(decode(out)==out.pixels&&out.pixels[0]==0&&out.pixels[1]==0x80112233);auto scaled=encodeStaticImagePng(d,{50,false,false});check(scaled.width==2&&scaled.height==1&&scaled.pixels[1]==0x80112233);auto trimmed=encodeStaticImagePng(d,{100,true,false});check(trimmed.width==2&&trimmed.height==2);d.commitSelection({},SelectionMask{1,0,2,2,{1,0,0,1}});auto selected=encodeStaticImagePng(d,{200,false,true});check(selected.width==4&&selected.height==4&&selected.pixels[0]>>24);auto path=dir/L"export.png";writeStaticImagePngAtomic(path,out);check(std::filesystem::file_size(path)==out.png.size());check(d.pixels()==before&&!d.dirty());auto h=d.historySize();auto revision=d.revision();try{writeStaticImagePngAtomic(dir/L"missing"/L"fail.png",out);check(false);}catch(const std::runtime_error&){}check(d.historySize()==h&&d.revision()==revision&&!d.dirty());d.deselectPixels();d.addLayer();d.beginStroke({0,0},0xffabcdef);d.commitStroke();d.setLayerVisible(false);check(encodeStaticImagePng(d).pixels==out.pixels);d.setLayerVisible(true);d.setLayerOpacity(.5);check(encodeStaticImagePng(d).pixels[0]==0x80abcdef);d.addLinkedFrame();check(encodeStaticImagePng(d).pixels[0]==0x80abcdef);for(bool layered:{false,true}){
 Document indexed(4,3);indexed.beginStroke({1,1},indexed.palette().entries.front().color);indexed.commitStroke();indexed.beginStroke({2,2},indexed.palette().entries.back().color);indexed.commitStroke();if(layered){indexed.addLayer();indexed.beginStroke({2,1},indexed.palette().entries.back().color);indexed.commitStroke();indexed.setLayerOpacity(.5);}indexed.addLinkedFrame(true);check(indexed.convertColorMode(color_mode::Mode::Indexed));
 for(int target=0;target<4;++target){StaticImageExportOptions o;o.scalePercent=150;o.trim=target==1;o.trimCommon=target==2;if(target==3){o.selection=true;indexed.commitSelection({},SelectionMask{1,1,2,2,{1,0,0,1}});}if(layered&&target==2)o.layerId=indexed.layer().id;
 const auto revision=indexed.revision(),history=indexed.historyPosition();const auto raw=indexed.timeline().resolveSurface(indexed.cel().id).surface->pixels;
 const auto png=encodeStaticImagePng(indexed,o);const auto bmp=encodeStaticImageBmp(indexed,o).bytes,svg=encodeStaticImageSvg(indexed,o).bytes,ico=encodeStaticImageIco(indexed,o).bytes,jpeg=encodeStaticImageJpeg(indexed,o).bytes;
 check(decode(png)==png.pixels&&indexed.revision()==revision&&indexed.historyPosition()==history&&indexed.timeline().resolveSurface(indexed.cel().id).surface->pixels==raw);
 check(indexed.convertColorMode(color_mode::Mode::Rgba));const auto rgba=encodeStaticImagePng(indexed,o);check(png.width==rgba.width&&png.height==rgba.height&&png.pixels==rgba.pixels&&png.png==rgba.png);check(bmp==encodeStaticImageBmp(indexed,o).bytes&&svg==encodeStaticImageSvg(indexed,o).bytes&&ico==encodeStaticImageIco(indexed,o).bytes&&jpeg==encodeStaticImageJpeg(indexed,o).bytes);indexed.undo();
 }
 }
 checkStreamedPng(dir);
 std::cout<<"image export checks passed\n";}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}return 0;}
