#include "frame_png_export.h"
#include "layer_compositor.h"
#include "image_export_prepare.h"
#include <cwctype>
namespace moon {
std::u32string withExportExtension(std::u32string name,const std::u32string& extension){
 auto trim=[](std::u32string& value){auto white=[](char32_t c){return(c>=9&&c<=13)||c==32||c==0xa0||c==0x1680||(c>=0x2000&&c<=0x200a)||c==0x2028||c==0x2029||c==0x202f||c==0x205f||c==0x3000||c==0xfeff;};auto first=std::find_if_not(value.begin(),value.end(),white),last=std::find_if_not(value.rbegin(),value.rend(),white).base();value=first>=last?std::u32string{}:std::u32string(first,last);};
 trim(name);auto dot=name.find_last_of(U'.');if(dot!=std::u32string::npos){auto suffix=name.substr(dot+1);for(auto& c:suffix)if(c>=U'A'&&c<=U'Z')c+=32;for(auto known:{U"moonsprite",U"aseprite",U"ase",U"png",U"jpg",U"jpeg",U"webp",U"bmp",U"svg",U"gif",U"ico",U"psd"})if(suffix==known){name.resize(dot);break;}}trim(name);if(name.empty())name=U"MoonSprite-export";return name+extension;
}
std::vector<std::string> framePngExportFrameIds(const timeline::State& state,const FramePngExportOptions& options){
 if(state.frames.empty())throw std::invalid_argument("No frames to export");const auto& o=options.frames;
 for(const auto& section:state.loopSections)if(section.id==o.loopSectionId){auto r=timeline::loopRange(state,section);if(r.start>=0&&r.end>=0)return gifExportFrameIds(state,o);}
 const int start=o.loopSectionId.empty()?std::clamp(o.frameStart-1,0,int(state.frames.size())-1):0,end=o.loopSectionId.empty()?std::max(start,std::clamp(o.frameEnd-1,0,int(state.frames.size())-1)):int(state.frames.size())-1;std::vector<std::string> ids;for(int i=start;i<=end;++i)ids.push_back(state.frames[i].id);
 if(o.direction==GifDirection::Reverse||o.direction==GifDirection::ReversePingPong)std::reverse(ids.begin(),ids.end());if((o.direction==GifDirection::ForwardPingPong||o.direction==GifDirection::ReversePingPong)&&ids.size()>2){auto once=ids;for(int i=int(once.size())-2;i>0;--i)ids.push_back(once[i]);}return ids;
}
std::u32string framePngExportStem(std::u32string name,std::u32string fallback){auto dot=name.find_last_of(U'.');if(dot!=std::u32string::npos){auto extension=name.substr(dot+1);for(auto& c:extension)if(c>=U'A'&&c<=U'Z')c+=32;for(auto value:{U"moonsprite",U"aseprite",U"ase",U"png",U"jpg",U"jpeg",U"webp",U"bmp",U"svg",U"gif",U"ico",U"psd"})if(extension==value){name.resize(dot);break;}}for(auto& c:name)if(std::u32string(U"\\/:*?\"<>|").find(c)!=std::u32string::npos)c=U'_';auto white=[](char32_t c){return(c>=9&&c<=13)||c==32||c==0xa0||c==0x1680||(c>=0x2000&&c<=0x200a)||c==0x2028||c==0x2029||c==0x202f||c==0x205f||c==0x3000||c==0xfeff;};auto first=std::find_if_not(name.begin(),name.end(),white),last=std::find_if_not(name.rbegin(),name.rend(),white).base();return first>=last?fallback:std::u32string(first,last);}
std::optional<std::vector<std::filesystem::path>> resolveExportDestinations(std::vector<std::filesystem::path> requested,const ExportConflictResolver& resolve){std::vector<std::filesystem::path> paths;ExportConflictChoice bulk=ExportConflictChoice::Cancel;for(auto path:requested){if(std::filesystem::exists(path)){std::filesystem::path suggested;for(int suffix=1;suffix<10000;++suffix){auto number=std::to_string(suffix);auto candidate=path.parent_path()/std::filesystem::path(path.stem().u32string()+U" ("+std::u32string(number.begin(),number.end())+U")"+path.extension().u32string());if(!std::filesystem::exists(candidate)){suggested=candidate;break;}}if(suggested.empty())return {};auto choice=bulk==ExportConflictChoice::Cancel?(resolve?resolve(path,suggested):ExportConflictChoice::Cancel):bulk;if(choice==ExportConflictChoice::Cancel)return {};if(choice==ExportConflictChoice::OverwriteAll)bulk=ExportConflictChoice::Overwrite;if(choice==ExportConflictChoice::RenameAll)bulk=ExportConflictChoice::Rename;if(choice==ExportConflictChoice::Rename||choice==ExportConflictChoice::RenameAll)path=suggested;}paths.push_back(std::move(path));}return paths;}
std::optional<std::vector<std::filesystem::path>> planFrameSequencePaths(const std::filesystem::path& directory,std::u32string stem,std::size_t count,const ExportConflictResolver& resolve,FrameSequenceFormat format){
 const std::u32string extension=format==FrameSequenceFormat::Jpeg?U".jpg":format==FrameSequenceFormat::Svg?U".svg":format==FrameSequenceFormat::Ico?U".ico":format==FrameSequenceFormat::Bmp?U".bmp":U".png";stem=framePngExportStem(std::move(stem));const auto digits=std::max<std::size_t>(3,std::to_string(count).size());std::vector<std::filesystem::path> paths;for(std::size_t i=0;i<count;++i){auto n=std::to_string(i+1);n.insert(0,digits-n.size(),'0');paths.push_back(directory/std::filesystem::path(stem+U"-"+std::u32string(n.begin(),n.end())+extension));}return resolveExportDestinations(std::move(paths),resolve);
}
std::optional<std::vector<std::filesystem::path>> planFramePngPaths(const std::filesystem::path& directory,std::u32string stem,std::size_t count,const ExportConflictResolver& resolve,bool bmp){return planFrameSequencePaths(directory,std::move(stem),count,resolve,bmp?FrameSequenceFormat::Bmp:FrameSequenceFormat::Png);}
namespace {
struct FrameRasterSource {
 std::vector<Pixel> pixels;
 int x=0,y=0,width=0,height=0;
};
FrameRasterSource compositeFrame(const Document& d,const std::string& frameId,const FramePngExportOptions& o){
 const RasterColorContext colors(d.palette().entries,d.palette().order(),d.colorMode(),d.pixelFormat());
 int x0=0,y0=0,w=d.width(),h=d.height();auto pixels=compositeNormalRegion(d.timeline(),frameId,{0,0,w,h},{},nullptr,0,0,0,false,{},{},nullptr,nullptr,&colors);
 if(o.frames.trim||o.frames.trimCommon){int left=w,top=h,right=-1,bottom=-1;for(int y=0;y<h;++y)for(int x=0;x<w;++x)if(pixels[std::size_t(y)*w+x]>>24){left=std::min(left,x);top=std::min(top,y);right=std::max(right,x);bottom=std::max(bottom,y);}if(right>=0){x0=left;y0=top;w=right-left+1;h=bottom-top+1;}}
 return {std::move(pixels),x0,y0,w,h};
}
StaticImageExport prepareFrameRaster(const Document& d,const std::string& frameId,const FramePngExportOptions& o){
 auto source=compositeFrame(d,frameId,o);
 const int x0=source.x,y0=source.y,w=source.width,h=source.height;
 const auto& pixels=source.pixels;
 const int percent=std::clamp(o.frames.scalePercent,1,6400),outW=std::max(1,int(std::floor(w*percent/100.0+.5))),outH=std::max(1,int(std::floor(h*percent/100.0+.5)));if(std::uint64_t(outW)*outH>64*1024*1024)throw std::runtime_error("Image exceeds native export memory budget");std::vector<Pixel> scaled(std::size_t(outW)*outH);for(int y=0;y<outH;++y)for(int x=0;x<outW;++x)scaled[std::size_t(y)*outW+x]=pixels[std::size_t(y0+std::uint64_t(y)*h/outH)*d.width()+x0+std::uint64_t(x)*w/outW];StaticImageExport out;out.width=outW;out.height=outH;out.pixels=std::move(scaled);protectExportPixels(out.pixels,outW,outH,percent,o.frames.protection);return out;
}
}
JpegImageExport encodeFrameJpeg(const Document& d,const std::string& id,const FramePngExportOptions& o){auto r=prepareFrameRaster(d,id,o);return encodeImageJpeg(r.width,r.height,r.pixels);}
StaticImageExport encodeFramePng(const Document& d,const std::string& id,const FramePngExportOptions& o){auto r=prepareFrameRaster(d,id,o);return encodeImagePng(r.width,r.height,std::move(r.pixels),o.automatic);}
BmpImageExport encodeFrameBmp(const Document& d,const std::string& id,const FramePngExportOptions& o){auto r=prepareFrameRaster(d,id,o);return {r.width,r.height,encodeImageBmp(r.width,r.height,r.pixels)};}
SvgImageExport encodeFrameSvg(const Document& d,const std::string& id,const FramePngExportOptions& o){auto r=prepareFrameRaster(d,id,o);return {r.width,r.height,encodeImageSvg(r.width,r.height,r.pixels)};}
IcoImageExport encodeFrameIco(const Document& d,const std::string& id,const FramePngExportOptions& o){auto r=prepareFrameRaster(d,id,o);return encodeImageIco(r.width,r.height,r.pixels);}
std::size_t writeFramePngSequence(const Document& d,const FramePngExportOptions& o,
 const std::vector<std::filesystem::path>& paths,const std::function<bool()>& cancelled,
 const std::function<void(std::size_t,std::size_t)>& progress){
 const int otherFormats=int(o.bmp)+int(o.ico)+int(o.svg)+int(o.jpeg);
 if(otherFormats>1)throw std::invalid_argument("Ambiguous frame sequence format");
 const auto ids=framePngExportFrameIds(d.timeline().state(),o);
 if(ids.size()!=paths.size())throw std::invalid_argument("Frame export destination mismatch");
 std::size_t written=0;
 for(std::size_t i=0;i<ids.size();++i){
  if(cancelled&&cancelled())break;
  if(!otherFormats){
   const auto source=compositeFrame(d,ids[i],o);
   const auto* first=source.pixels.data()+std::size_t(source.y)*d.width()+source.x;
   if(!writeScaledPngAtomic(paths[i],first,source.width,source.height,d.width(),
                            o.frames.scalePercent,o.frames.protection,o.automatic,cancelled))break;
  }else{
   const auto bytes=o.jpeg?encodeFrameJpeg(d,ids[i],o).bytes:
                    o.svg?encodeFrameSvg(d,ids[i],o).bytes:
                    o.ico?encodeFrameIco(d,ids[i],o).bytes:encodeFrameBmp(d,ids[i],o).bytes;
   if(cancelled&&cancelled())break;
   writeExportBytesAtomic(paths[i],bytes);
  }
  ++written;
  if(progress)progress(written,ids.size());
 }
 return written;
}
}
