#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include "lua_script_result.h"
#include "document_slice_names.h"
#include "raster_geometry.h"
#include "palette_layout.h"
#include "palette_resource_sync.h"
#include "composite_palette_extraction.h"
#include "project_manifest.h"
#include "layer_compositor.h"
#include "layer_blend.h"
#include "javascript_text.h"
#include "selection_pattern_brush.h"
#include <cmath>
#include <charconv>
#include <unordered_set>
namespace moon::script {
namespace {
using namespace winrt::Windows::Data::Json;
[[noreturn]]void invalid(){throw std::invalid_argument("Invalid Lua script result");}
double integer(double v){if(!std::isfinite(v)||std::floor(v)!=v||std::abs(v)>9007199254740991.)invalid();return v;}
Pixel packed(double v){v=std::fmod(integer(v),4294967296.);if(v<0)v+=4294967296.;return Pixel(v);}
int coordinate(double v){v=integer(v);if(v<INT_MIN||v>INT_MAX)throw std::length_error("Lua result coordinate exceeds native integer range");return int(v);}
bool blank(const winrt::hstring& s){return std::all_of(s.begin(),s.end(),[](wchar_t c){return c==0x9||c==0xa||c==0xb||c==0xc||c==0xd||c==0x20||c==0xa0||c==0x1680||(c>=0x2000&&c<=0x200a)||c==0x2028||c==0x2029||c==0x202f||c==0x205f||c==0x3000||c==0xfeff;});}
SurfaceSnapshot surface(const JsonObject& obj,const winrt::hstring& format){
 const auto w=integer(obj.GetNamedNumber(L"width")),h=integer(obj.GetNamedNumber(L"height"));
 if(obj.GetNamedString(L"format")!=format||w<1||h<1||w*h>InvocationCapture::maxImagePixels)invalid();
 const auto pixels=obj.GetNamedArray(L"pixels");if(double(pixels.Size())!=w*h)invalid();
 auto values=std::make_shared<std::vector<Pixel>>();values->reserve(pixels.Size());
 SurfaceSnapshot result{int(w),int(h),coordinate(obj.GetNamedNumber(L"offsetX")),coordinate(obj.GetNamedNumber(L"offsetY")),values,format==L"indexed"?timeline::RasterFormat::Indexed:timeline::RasterFormat::Rgba};
 for(const auto& value:pixels)values->push_back(packed(value.GetNumber()));return result;
}
winrt::hstring wireFormat(timeline::RasterFormat format){return format==timeline::RasterFormat::Indexed?L"indexed":L"rgba";}
bool equal(const SurfaceSnapshot& a,const SurfaceSnapshot& b){return a.format==b.format&&a.width==b.width&&a.height==b.height&&a.x==b.x&&a.y==b.y&&*a.pixels==*b.pixels;}
void layers(const JsonArray& list,const winrt::hstring& format){
 std::unordered_set<std::wstring> ids;
 for(const auto& item:list){const auto l=item.GetObject();auto id=l.GetNamedString(L"id");if(blank(id)||!ids.emplace(id.c_str(),id.size()).second||blank(l.GetNamedString(L"name")))invalid();
  const auto opacity=integer(l.GetNamedNumber(L"opacity")),frame=l.GetNamedNumber(L"frameNumber");if(opacity<0||opacity>255||!std::isfinite(frame)||std::floor(frame)!=frame||frame<1)invalid();
  if(l.HasKey(L"autoLinkAnimationCels")&&l.GetNamedValue(L"autoLinkAnimationCels").ValueType()!=JsonValueType::Boolean)invalid();
  if(l.HasKey(L"stackIndex")&&integer(l.GetNamedNumber(L"stackIndex"))<1)invalid();
  (void)surface(l.GetNamedObject(L"surface"),format);
 }
}
const std::unordered_set<std::wstring> paths={
 L"document.create",L"document.open",L"document.save",L"layers.create",L"layers.duplicate",L"layers.remove",L"layers.update",
 L"animation.setFrame",L"animation.setFrameDuration",L"animation.setCelSurface",L"animation.createLoop",L"animation.updateLoop",L"animation.removeLoop",L"animation.play",
 L"palette.create",L"palette.update",L"palette.remove",L"palette.extract",L"tiles.createSet",L"tiles.createLayer",L"tiles.place",L"tiles.edit",
 L"freeTiles.createSource",L"freeTiles.createLayer",L"freeTiles.place",L"freeTiles.edit",L"brushes.importImage",L"brushes.createFromSelection",L"brushes.remove",
 L"selection.set",L"selection.clear",L"selection.invert",L"selection.transform",L"slices.create",L"slices.update",L"slices.remove",
 L"styles.apply",L"styles.copy",L"styles.paste",L"styles.clear",L"styles.setEnabled",L"workspace.setPanel",L"workspace.showPanel",L"workspace.hidePanel",L"io.export",L"io.save",L"io.open",L"ui.notify"};
// Same native ECMAScript number-length adaptation as local_history_diff.cpp
// scalarLength, from legacy local-history JSON/string primitive accounting.
std::size_t numberUnits(double n){
 if(!std::isfinite(n))return 4;if(n==0)return 1;
 char buffer[64];const auto encoded=std::to_chars(buffer,buffer+64,std::abs(n),std::chars_format::general);if(encoded.ec!=std::errc())invalid();
 std::string raw(buffer,encoded.ptr);const auto e=raw.find('e');const int exponent=e==std::string::npos?0:std::stoi(raw.substr(e+1));const auto mantissa=raw.substr(0,e);const auto dot=mantissa.find('.');std::string digits=mantissa;if(dot!=std::string::npos)digits.erase(dot,1);
 int decimal=int(dot==std::string::npos?mantissa.size():dot)+exponent;while(digits.size()>1&&digits.front()=='0'){digits.erase(digits.begin());--decimal;}while(digits.size()>1&&digits.back()=='0')digits.pop_back();
 const std::size_t sign=n<0?1:0;if(std::abs(n)>=1e-6&&std::abs(n)<1e21){if(decimal<=0)return sign+2+std::size_t(-decimal)+digits.size();if(decimal>=int(digits.size()))return sign+std::size_t(decimal);return sign+digits.size()+1;}
 return sign+digits.size()+(digits.size()>1?1:0)+2+std::to_string(std::abs(decimal-1)).size();
}
// JSON.stringify counts UTF16 units, not UTF8 bytes. Encode JSON strings with
// ECMAScript escapes (WinRT Stringify may escape additional characters).
std::size_t jsonUnits(const IJsonValue& value){
 switch(value.ValueType()){
 case JsonValueType::Null:return 4;
 case JsonValueType::Boolean:return value.GetBoolean()?4:5;
 case JsonValueType::Number:return numberUnits(value.GetNumber());
 case JsonValueType::String:{std::size_t n=2;const auto s=value.GetString();for(std::size_t i=0;i<s.size();++i){const auto c=s[i];if(c=='"'||c=='\\'||c=='\b'||c=='\f'||c=='\n'||c=='\r'||c=='\t')n+=2;else if(c<0x20)n+=6;else if(c>=0xd800&&c<=0xdbff&&i+1<s.size()&&s[i+1]>=0xdc00&&s[i+1]<=0xdfff){n+=2;++i;}else if(c>=0xd800&&c<=0xdfff)n+=6;else ++n;}return n;}
 case JsonValueType::Array:{std::size_t n=2;bool comma=false;for(const auto& item:value.GetArray()){n+=comma?1:0;comma=true;n+=jsonUnits(item);}return n;}
 case JsonValueType::Object:{std::size_t n=2;bool comma=false;for(const auto& pair:value.GetObject()){n+=comma?1:0;comma=true;n+=jsonUnits(JsonValue::CreateStringValue(pair.Key()))+1+jsonUnits(pair.Value());}return n;}
 default:invalid();
 }
}
JsonObject copyObject(const JsonObject& source){
 JsonObject copy;
 for(const auto& entry:source)copy.Insert(entry.Key(),entry.Value());
 return copy;
}
SurfaceSnapshot validateParsedResult(const Target& target,const JsonObject& result){
 if(!target.expected.pixels||target.expected.width<1||target.expected.height<1||std::uint64_t(target.expected.width)*target.expected.height!=target.expected.pixels->size()||target.expected.pixels->size()>InvocationCapture::maxImagePixels)invalid();
 auto expected=target.expected;std::shared_ptr<std::vector<Pixel>> working;
 for(const auto& item:result.GetNamedArray(L"batches")){const auto batch=item.GetObject();std::size_t bytes=0;
  if(batch.HasKey(L"operations"))for(const auto& entry:batch.GetNamedArray(L"operations")){const auto op=entry.GetObject();const auto path=op.GetNamedString(L"path");if(!paths.count(std::wstring(path)))invalid();bytes+=jsonUnits(op.GetNamedValue(L"arguments"));if(bytes>16*1024*1024)invalid();}
  const auto changes=batch.GetNamedArray(L"changes");
  if(batch.HasKey(L"surfaceChange")&&batch.GetNamedValue(L"surfaceChange").ValueType()!=JsonValueType::Null){
   if(changes.Size())invalid();const auto change=batch.GetNamedObject(L"surfaceChange");const auto before=surface(change.GetNamedObject(L"before"),wireFormat(expected.format));if(!equal(before,expected))invalid();expected=surface(change.GetNamedObject(L"after"),wireFormat(expected.format));working.reset();continue;
  }
  std::unordered_set<std::size_t> indices;
  for(const auto& entry:changes){const auto change=entry.GetObject();const auto index=integer(change.GetNamedNumber(L"index"));if(index<0||index>=expected.pixels->size()||!indices.insert(std::size_t(index)).second)invalid();const auto before=packed(change.GetNamedNumber(L"before")),after=packed(change.GetNamedNumber(L"after"));if((*expected.pixels)[std::size_t(index)]!=before)invalid();
   if(!working){working=std::make_shared<std::vector<Pixel>>(*expected.pixels);expected.pixels=working;}(*working)[std::size_t(index)]=after;
  }
 }
 layers(result.GetNamedArray(L"createdLayers"),wireFormat(target.expected.format));
 for(const auto& item:result.GetNamedArray(L"createdDocuments")){const auto doc=item.GetObject();const auto w=integer(doc.GetNamedNumber(L"width")),h=integer(doc.GetNamedNumber(L"height"));const auto mode=doc.GetNamedString(L"colorMode");const auto list=doc.GetNamedArray(L"layers");if(blank(doc.GetNamedString(L"name"))||w<1||h<1||w*h>InvocationCapture::maxImagePixels||(mode!=L"rgba"&&mode!=L"indexed"&&mode!=L"grayscale")||!list.Size())invalid();layers(list,mode==L"indexed"?L"indexed":L"rgba");}
 return expected;
}
}
SurfaceSnapshot validateResult(const Target& target,const std::string& json){
 return validateParsedResult(target,JsonObject::Parse(winrt::to_hstring(json)));
}
namespace {
std::u32string unicode(const winrt::hstring& s){std::u32string out;for(std::size_t i=0;i<s.size();++i){char32_t c=s[i];if(c>=0xd800&&c<=0xdbff&&i+1<s.size()&&s[i+1]>=0xdc00&&s[i+1]<=0xdfff)c=0x10000+((c-0xd800)<<10)+(s[++i]-0xdc00);out.push_back(c);}return out;}
CreatedLayer createdLayer(const JsonObject& wire,const winrt::hstring& format=L"rgba"){
 CreatedLayer layer;layer.id=winrt::to_string(wire.GetNamedString(L"id"));layer.name=unicode(wire.GetNamedString(L"name"));layer.opacity=int(wire.GetNamedNumber(L"opacity"));layer.visible=wire.GetNamedBoolean(L"visible");layer.locked=wire.GetNamedBoolean(L"locked");layer.autoLinkAnimationCels=wire.GetNamedBoolean(L"autoLinkAnimationCels",false);layer.frameNumber=wire.GetNamedNumber(L"frameNumber");
 if(wire.HasKey(L"stackIndex"))layer.stackIndex=std::size_t(wire.GetNamedNumber(L"stackIndex"));if(wire.HasKey(L"parentGroupId")&&wire.GetNamedValue(L"parentGroupId").ValueType()==JsonValueType::String)layer.parentGroupId=winrt::to_string(wire.GetNamedString(L"parentGroupId"));layer.surface=surface(wire.GetNamedObject(L"surface"),format);return layer;
}
// lua-script-operations specFor: direct tables or positional (id, patch).
JsonObject operationSpec(const JsonObject& operation){
 const auto args=operation.GetNamedValue(L"arguments");if(args.ValueType()==JsonValueType::Object)return args.GetObject();JsonArray values;if(args.ValueType()==JsonValueType::Array)values=args.GetArray();else values.Append(args);
 JsonObject out;if(values.Size()>1&&values.GetAt(1).ValueType()==JsonValueType::Object){out=copyObject(values.GetAt(1).GetObject());if(operation.GetNamedString(L"path")==L"styles.apply"){JsonObject wrapped;wrapped.Insert(L"id",values.GetAt(0));wrapped.Insert(L"styles",out);return wrapped;}if(operation.GetNamedString(L"path")==L"palette.update"&&out.HasKey(L"r")){JsonObject wrapped;wrapped.Insert(L"id",values.GetAt(0));wrapped.Insert(L"color",out);return wrapped;}if(!out.HasKey(L"id")||out.GetNamedValue(L"id").ValueType()==JsonValueType::Null)out.Insert(L"id",values.GetAt(0));}else out.Insert(L"value",values.Size()?values.GetAt(0):JsonValue::CreateNullValue());return out;
}
double operationInteger(const JsonObject& o,const wchar_t* key,double fallback=0){if(!o.HasKey(key)||o.GetNamedValue(key).ValueType()!=JsonValueType::Number)return fallback;const auto n=o.GetNamedNumber(key);return std::isfinite(n)?std::trunc(n):fallback;}
int sliceCoordinate(double n){return int(std::clamp(n,double(std::numeric_limits<int>::min()),double(std::numeric_limits<int>::max())));}
SliceRect sliceRect(const JsonObject& o){return {sliceCoordinate(operationInteger(o,L"x")),sliceCoordinate(operationInteger(o,L"y")),sliceCoordinate(std::max(1.,operationInteger(o,L"width"))),sliceCoordinate(std::max(1.,operationInteger(o,L"height")))};}
void validateSliceMask(const JsonObject& spec){if(spec.HasKey(L"mask")&&spec.GetNamedValue(L"mask").ValueType()==JsonValueType::Array){const auto r=sliceRect(spec);if(std::uint64_t(r.width)*r.height!=spec.GetNamedArray(L"mask").Size())throw std::invalid_argument("selection mask size does not match its bounds");}}
Pixel operationColor(const IJsonValue& value,std::optional<Pixel> fallback={}){if(value.ValueType()!=JsonValueType::Object){if(fallback)return *fallback;throw std::invalid_argument("color must be an { r, g, b, a } table");}const auto o=value.GetObject();Pixel p=0;int shift=0;for(auto key:{L"r",L"g",L"b",L"a"}){p|=Pixel(std::clamp(operationInteger(o,key,shift==24?255:0),0.,255.))<<shift;shift+=8;}return p;}
// Legacy rgbaPixels: numeric RGBA byte arrays use Uint8ClampedArray ties-to-even;
// packed numbers use ECMAScript ToUint32, color tables use integer channels.
std::vector<Pixel> operationPixels(const JsonObject& spec,std::size_t count){
 if(!spec.HasKey(L"pixels")||spec.GetNamedValue(L"pixels").ValueType()!=JsonValueType::Array)throw std::invalid_argument("pixels must be an array");
 const auto values=spec.GetNamedArray(L"pixels");std::vector<Pixel> result(count);
 if(values.Size()==count*4&&std::all_of(values.begin(),values.end(),[](const auto& v){return v.ValueType()==JsonValueType::Number;})){
  auto byte=[](double n){if(std::isnan(n)||n<=0)return 0u;if(n>=255)return 255u;auto v=std::floor(n);const auto f=n-v;return unsigned(v+(f>.5||(f==.5&&unsigned(v)%2)));};
  for(std::size_t i=0;i<count;++i)for(unsigned c=0;c<4;++c)result[i]|=byte(values.GetNumberAt(std::uint32_t(i*4+c)))<<(c*8);
 }else{if(values.Size()!=count)throw std::invalid_argument("pixels length does not match tile");for(std::size_t i=0;i<count;++i){auto v=values.GetAt(std::uint32_t(i));if(v.ValueType()==JsonValueType::Number){auto n=v.GetNumber();n=std::isfinite(n)?std::fmod(std::trunc(n),4294967296.):0;if(n<0)n+=4294967296.;result[i]=Pixel(n);}else result[i]=operationColor(v);}}
 return result;
}
// Preserve sparse owner geometry and links. Only changed references are sampled,
// retaining the existing transforms and foreign-resource cell semantics.
void renderScriptTileCells(timeline::State& state,const std::string& setId,const std::string& tileId,bool grayscale,const PaletteState& palette,const std::string& owner={},std::optional<std::size_t> cellIndex={}){
 const tiles::Catalog catalog(state.tilesets);const RasterColorContext colors(palette.entries,palette.order());
 for(auto& c:state.cels){if(c.linkedCelId||c.runtimeSharedCelId||!c.surface)continue;
  if(c.tilemap&&(owner.empty()||owner==c.id)){const auto& grid=*c.tilemap;std::vector<std::size_t> cells;if(cellIndex)cells.push_back(*cellIndex);else for(std::size_t i=0;i<grid.cells.size();++i)if(grid.cells[i]&&grid.cells[i]->tilesetId==setId&&grid.cells[i]->tileId==tileId)cells.push_back(i);if(cells.empty())continue;
   auto& surface=*c.surface;auto& pixels=static_cast<std::vector<Pixel>&>(surface.pixels);for(auto i:cells){auto tile=tiles::cellPixels(grid.cells[i],grid.tileWidth,grid.tileHeight,catalog,grayscale);if(surface.format==timeline::RasterFormat::Indexed)for(auto& pixel:tile)pixel=colors.colorId(pixel);const int x=int(i%grid.columns)*grid.tileWidth,y=int(i/grid.columns)*grid.tileHeight;for(int dy=0;dy<grid.tileHeight&&y+dy<surface.height;++dy)if(x<surface.width)std::copy_n(tile.begin()+std::size_t(dy)*grid.tileWidth,std::min(grid.tileWidth,surface.width-x),pixels.begin()+std::size_t(y+dy)*surface.width+x);}
  }
  if(owner.empty()&&c.freeTiles){auto layer=std::find_if(state.layers.begin(),state.layers.end(),[&](const auto& l){return l.id==c.layerId;});if(layer==state.layers.end()||!layer->freeTiles)continue;const auto& data=*layer->freeTiles;bool affected=data.legacyTilesetId==setId||std::any_of(data.sources.begin(),data.sources.end(),[&](const auto& source){return source.tilesetId==setId;});if(affected){auto pixels=free_tiles::render(data,*c.freeTiles,state.tilesets,c.surface->width,c.surface->height,grayscale);if(c.surface->format==timeline::RasterFormat::Indexed)for(auto& pixel:pixels)pixel=colors.colorId(pixel);c.surface->pixels=std::move(pixels);}}
 }
}
struct OrderedSelection {bool invert=false;std::optional<SelectionMask> value;};
struct OperationPlan {bool orderedBrushes=false;std::vector<OrderedSelection> orderedSelections;std::vector<BrushRequest> brushes;bool structureDocumentChanged=true;std::vector<std::u32string> notifications;std::optional<LayerStructureUi> layerStructureUi;std::optional<timeline::State> layerUpdateTimeline;std::optional<std::unordered_map<std::string,std::array<int,4>>> layerUpdateGeometry;std::vector<std::pair<std::string,std::optional<timeline::ColorOverlayStyle>>> styles;std::optional<timeline::ColorOverlayStyle> clipboard;std::vector<std::pair<int,std::size_t>> hostOrder;std::vector<PanelRequest> panels;std::vector<PlaybackRequest> playback;std::optional<std::string> activeFrame;std::optional<std::vector<std::pair<std::string,int>>> durations;std::optional<std::vector<timeline::LoopSection>> loops;std::optional<SliceState> slices;std::optional<std::optional<SelectionMask>> selection;std::optional<PaletteState> palette;std::optional<SurfaceSnapshot> synchronizedRaster;std::vector<RasterBatch::OwnerReplacement> synchronizedOwners;std::size_t celChangedPixels=0;};
std::vector<OperationPlan> planOperations(const Document& d,const JsonArray& batches,bool selectCreatedPaletteColor,SurfaceSnapshot raster,bool playbackConnected,bool panelsConnected,const StyleClipboardHost& styleHost,bool notificationConnected,bool brushesConnected,bool operationsOnly){
 bool orderedBrushes=false;for(const auto& item:batches){auto b=item.GetObject();if(b.HasKey(L"operations"))for(const auto& op:b.GetNamedArray(L"operations"))orderedBrushes|=op.GetObject().GetNamedString(L"path")==L"brushes.createFromSelection";}
 bool structures=false;for(const auto& item:batches){auto b=item.GetObject();if(b.HasKey(L"operations"))for(const auto& op:b.GetNamedArray(L"operations")){auto path=op.GetObject().GetNamedString(L"path");structures|=path==L"freeTiles.createLayer"||path==L"freeTiles.createSource"||path==L"freeTiles.place"||path==L"freeTiles.edit"||path==L"tiles.createSet"||path==L"tiles.createLayer"||path==L"tiles.place"||path==L"tiles.edit"||path==L"layers.create"||path==L"layers.duplicate"||path==L"layers.remove";}}
 auto structureUi=captureLayerStructureUi(d);
 bool layerUpdates=structures;for(const auto& item:batches){auto b=item.GetObject();if(b.HasKey(L"operations"))for(const auto& op:b.GetNamedArray(L"operations"))layerUpdates|=op.GetObject().GetNamedString(L"path")==L"layers.update";}
 if(d.colorMode()!=color_mode::Mode::Indexed&&d.paletteColorSynchronization()&&std::any_of(d.timeline().state().layers.begin(),d.timeline().state().layers.end(),[](const auto& l){return l.kind=="tilemap"||l.kind=="free-tile";}))for(const auto& item:batches){auto b=item.GetObject();if(b.HasKey(L"operations"))for(const auto& op:b.GetNamedArray(L"operations"))layerUpdates|=op.GetObject().GetNamedString(L"path")==L"palette.update";}
 std::unordered_map<std::string,std::array<int,4>> geometry;if(layerUpdates)for(const auto& l:d.timeline().state().layers)geometry.emplace(l.id,d.displayedLayerGeometry(l.id));
 bool usesStyles=false;for(const auto& item:batches){auto batch=item.GetObject();if(batch.HasKey(L"operations"))for(const auto& entry:batch.GetNamedArray(L"operations"))usesStyles|=std::wstring_view(entry.GetObject().GetNamedString(L"path")).find(L"styles.")==0;}
 std::unordered_map<std::string,std::optional<timeline::ColorOverlayStyle>> layerStyles;if(usesStyles)for(const auto& l:d.timeline().state().layers)layerStyles.emplace(l.id,l.layerStyles);auto clipboard=usesStyles&&styleHost?styleHost.read():std::optional<timeline::ColorOverlayStyle>{};
 SliceState state{d.slices(),d.selectedSliceIds()};auto selection=d.selection();auto palette=d.palette();std::vector<OperationPlan> plans;std::size_t serial=0;std::vector<std::pair<std::string,int>> durations;std::unordered_map<std::string,std::size_t> frameIndexes;frameIndexes.reserve(d.timeline().state().frames.size());durations.reserve(d.timeline().state().frames.size());for(const auto& f:d.timeline().state().frames){frameIndexes.emplace(f.id,durations.size());durations.emplace_back(f.id,f.duration);}auto loops=d.timeline().state().loopSections;
 bool celWrites=false;for(const auto& item:batches){auto b=item.GetObject();if(b.HasKey(L"operations"))for(const auto& op:b.GetNamedArray(L"operations"))celWrites|=op.GetObject().GetNamedString(L"path")==L"animation.setCelSurface";}
 bool extracts=false;for(const auto& item:batches){auto b=item.GetObject();if(b.HasKey(L"operations"))for(const auto& op:b.GetNamedArray(L"operations"))extracts|=op.GetObject().GetNamedString(L"path")==L"palette.extract";}
 std::optional<timeline::Timeline> synchronized;std::size_t synchronizedBudget=0;
 {bool updates=d.colorMode()==color_mode::Mode::Indexed||orderedBrushes||layerUpdates||celWrites||(usesStyles&&extracts)||(extracts&&raster.format==timeline::RasterFormat::Indexed);if(d.colorMode()!=color_mode::Mode::Indexed&&d.paletteColorSynchronization()){for(const auto& item:batches){auto b=item.GetObject();if(b.HasKey(L"operations"))for(const auto& op:b.GetNamedArray(L"operations")){const auto operation=op.GetObject();if(operation.GetNamedString(L"path")==L"palette.update"){auto spec=operationSpec(operation);updates|=spec.HasKey(L"color")&&spec.GetNamedValue(L"color").ValueType()==JsonValueType::Object;}}}}if(updates){for(const auto& c:d.timeline().state().cels)if(c.surface){const auto bytes=c.surface->pixels.size()*sizeof(Pixel)*4ull;if(bytes>256ull*1024*1024-synchronizedBudget)throw std::length_error("Lua palette synchronization exceeds native working budget");synchronizedBudget+=bytes;}for(const auto& m:d.timeline().state().masks){const auto bytes=m.mask.surface.pixels.size()*sizeof(Pixel)*4ull;if(bytes>256ull*1024*1024-synchronizedBudget)throw std::length_error("Lua palette synchronization mask budget exceeded");synchronizedBudget+=bytes;}for(const auto& set:d.timeline().state().tilesets){const auto bytes=set.pixels.size()*sizeof(Pixel)*4ull;if(bytes>256ull*1024*1024-synchronizedBudget)throw std::length_error("Lua palette synchronization resource budget exceeded");synchronizedBudget+=bytes;}synchronized.emplace(d.timeline());}}
 for(const auto& item:batches){std::vector<OrderedSelection> orderedSelections;std::vector<BrushRequest> brushes;std::vector<std::u32string> notifications;bool layerChanged=false;if(layerUpdates&&(!synchronized->hasLayer(d.layer().id)||(!operationsOnly&&timeline::isLayerEffectivelyLocked(synchronized->state(),synchronized->state().layers[synchronized->layerIndex(d.layer().id)]))))throw std::logic_error("Lua script target changed");std::unordered_set<std::string> changedStyles;bool clipboardChanged=false;std::vector<std::pair<int,std::size_t>> hostOrder;std::vector<PanelRequest> panels;std::vector<PlaybackRequest> playback;auto enqueuePlayback=[&](PlaybackRequest request){hostOrder.emplace_back(false,playback.size());playback.push_back(std::move(request));};std::optional<std::string> selectedFrame;auto operationFrame=d.frame().id;auto operationLayer=d.layer().id;if(structures&&structureUi.activeLayer!=operationLayer){structureUi.selection={};structureUi.selection.layers={operationLayer};structureUi.selection.layerAnchor=operationLayer;structureUi.groups.clear();structureUi.group.reset();structureUi.frames.clear();structureUi.frameAnchor.clear();}structureUi.activeLayer=operationLayer;structureUi.activeFrame=operationFrame;bool changed=false,selectionChanged=false,paletteChanged=false,syncChanged=false,durationChanged=false,loopsChanged=false;std::size_t celChangedPixels=0;std::vector<RasterBatch::OwnerReplacement> synchronizedOwners;bool onlyResourceCreation=true;const auto batch=item.GetObject();
  // Legacy applyResult installs a batch's raster before executing its MSE ops.
  if(extracts||synchronized){if(batch.HasKey(L"surfaceChange")&&batch.GetNamedValue(L"surfaceChange").ValueType()!=JsonValueType::Null)raster=surface(batch.GetNamedObject(L"surfaceChange").GetNamedObject(L"after"),wireFormat(raster.format));else if(batch.GetNamedArray(L"changes").Size()){auto pixels=std::make_shared<std::vector<Pixel>>(*raster.pixels);for(const auto& value:batch.GetNamedArray(L"changes")){auto c=value.GetObject();(*pixels)[std::size_t(c.GetNamedNumber(L"index"))]=packed(c.GetNamedNumber(L"after"));}raster.pixels=std::move(pixels);}}
  if(synchronized){const auto* slot=synchronized->findCel(d.layer().id,d.frame().id);auto r=slot?synchronized->resolveSurface(slot->id):timeline::Resolution{};if(r.source){const auto id=r.source->id;auto state=std::move(*synchronized).takeState();for(auto& c:state.cels)if(c.id==id){c.surface->width=raster.width;c.surface->height=raster.height;c.surface->offsetX=raster.x;c.surface->offsetY=raster.y;c.surface->pixels=*raster.pixels;}synchronized.emplace(std::move(state),id);if(layerUpdates)geometry[d.layer().id]={raster.width,raster.height,raster.x,raster.y};}else if(batch.GetNamedArray(L"changes").Size()||(batch.HasKey(L"surfaceChange")&&batch.GetNamedValue(L"surfaceChange").ValueType()!=JsonValueType::Null)){timeline::Cel c;c.id="script-candidate-empty";for(std::size_t n=0;synchronized->findCelById(c.id);++n)c.id="script-candidate-empty-"+std::to_string(n);c.layerId=d.layer().id;c.frameId=d.frame().id;c.opacity=d.layer().opacity;timeline::Surface surface;surface.format=raster.format;surface.width=raster.width;surface.height=raster.height;surface.offsetX=raster.x;surface.offsetY=raster.y;surface.storageOriginX=surface.storageOriginY=0;surface.pixels=*raster.pixels;c.surface=std::move(surface);synchronized->addCel(std::move(c));}}
  auto remapVisiblePalette=[&]{
   if(d.colorMode()!=color_mode::Mode::Indexed)return;
   auto changes=color_mode::visiblePaletteRemaps(synchronized->state(),palette.entries,palette.order());if(changes.empty())return;
   auto next=std::move(*synchronized).takeState();
   for(auto& change:changes){const auto cost=change.after.pixels.size()*sizeof(Pixel)*4ull;if(cost>256ull*1024*1024-synchronizedBudget)throw std::length_error("Lua indexed palette remap exceeds native working budget");synchronizedBudget+=cost;
    for(auto& c:next.cels)if(c.id==change.ownerId)c.surface=change.after;
    auto found=std::find_if(synchronizedOwners.begin(),synchronizedOwners.end(),[&](const auto& o){return o.ownerId==change.ownerId;});if(found==synchronizedOwners.end())synchronizedOwners.push_back({std::move(change.ownerId),std::move(change.before),std::move(change.after)});else found->after=std::move(change.after);
   }synchronized.emplace(std::move(next));syncChanged=true;
   const auto* active=synchronized->findCel(d.layer().id,d.frame().id);auto r=active?synchronized->resolveSurface(active->id):timeline::Resolution{};if(r.surface){const auto& a=*r.surface;raster={a.width,a.height,a.offsetX,a.offsetY,std::make_shared<const std::vector<Pixel>>(a.pixels.begin(),a.pixels.end()),a.format};}
  };
  if(batch.HasKey(L"operations"))for(const auto& entry:batch.GetNamedArray(L"operations")){
  const auto operation=entry.GetObject();const auto path=operation.GetNamedString(L"path");
  if(path!=L"brushes.createFromSelection"&&path!=L"brushes.importImage"&&path!=L"brushes.remove"&&path!=L"freeTiles.createLayer"&&path!=L"freeTiles.createSource"&&path!=L"freeTiles.place"&&path!=L"freeTiles.edit"&&path!=L"tiles.createSet"&&path!=L"tiles.createLayer"&&path!=L"tiles.place"&&path!=L"tiles.edit"&&path!=L"ui.notify"&&path!=L"layers.create"&&path!=L"layers.duplicate"&&path!=L"layers.remove"&&path!=L"layers.update"&&path!=L"slices.create"&&path!=L"slices.update"&&path!=L"slices.remove"&&path!=L"selection.set"&&path!=L"selection.clear"&&path!=L"selection.invert"&&path!=L"palette.create"&&path!=L"palette.update"&&path!=L"palette.remove"&&path!=L"palette.extract"&&path!=L"animation.setFrameDuration"&&path!=L"animation.createLoop"&&path!=L"animation.updateLoop"&&path!=L"animation.removeLoop"&&path!=L"animation.setCelSurface"&&path!=L"animation.setFrame"&&path!=L"animation.play"&&path!=L"workspace.setPanel"&&path!=L"workspace.showPanel"&&path!=L"workspace.hidePanel"&&path!=L"styles.apply"&&path!=L"styles.copy"&&path!=L"styles.paste"&&path!=L"styles.clear"&&path!=L"styles.setEnabled")throw std::logic_error("Lua MSE operation adapter is incomplete: "+winrt::to_string(path));
  auto spec=operationSpec(operation);if(path!=L"tiles.createSet"&&path!=L"ui.notify"&&path!=L"selection.set"&&path!=L"selection.clear"&&path!=L"selection.invert"&&path!=L"workspace.showPanel"&&path!=L"workspace.hidePanel"&&path!=L"workspace.setPanel"&&path!=L"animation.play"&&path!=L"animation.setFrame"&&path!=L"styles.copy")onlyResourceCreation=false;
  if(path==L"freeTiles.createLayer"||path==L"freeTiles.createSource"||path==L"freeTiles.place"||path==L"freeTiles.edit"){
   auto string=[&](const wchar_t* key,const std::string& fallback=std::string{}){auto value=spec.GetNamedValue(key,JsonValue::CreateNullValue());return value.ValueType()==JsonValueType::String?winrt::to_string(value.GetString()):fallback;};
   auto admit=[&](std::uint64_t pixels){const auto bytes=pixels*sizeof(Pixel)*4ull;if(bytes>256ull*1024*1024-synchronizedBudget)throw std::length_error("Lua free tile transaction exceeds native working budget");synchronizedBudget+=bytes;};
   for(const auto& c:synchronized->state().cels){if(c.surface)admit(c.surface->pixels.size());if(c.freeTiles)admit(c.freeTiles->instances.size()*96/sizeof(Pixel));}for(const auto& t:synchronized->state().tilesets)admit(t.pixels.size());
   if(path==L"freeTiles.createLayer"||path==L"freeTiles.createSource"){
    auto id=path==L"freeTiles.createSource"?string(L"layerId",operationLayer):string(L"freeTileSetId");if(path==L"freeTiles.createSource"&&!synchronized->hasLayer(id))throw std::invalid_argument("layer does not exist");
    std::optional<std::u32string> name;if(spec.HasKey(L"name")&&spec.GetNamedValue(L"name").ValueType()==JsonValueType::String)name=unicode(spec.GetNamedString(L"name"));
    if(path==L"freeTiles.createLayer")admit(std::uint64_t(d.width())*d.height()*(durations.size()+2));
    structureUi.activeLayer=operationLayer;structureUi.activeFrame=operationFrame;const bool created=planLayerStructure(d,*synchronized,geometry,structureUi,winrt::to_string(path),id,name,{});
    if(!created){if(path==L"freeTiles.createSource")throw std::invalid_argument("could not create free tile source");continue;}operationLayer=structureUi.activeLayer;if(path==L"freeTiles.createLayer"&&d.colorMode()==color_mode::Mode::Indexed){auto state=synchronized->state();const RasterColorContext colors(palette.entries,palette.order());for(auto& cel:state.cels)if(cel.layerId==operationLayer&&cel.surface&&cel.surface->format!=timeline::RasterFormat::Indexed){cel.surface->format=timeline::RasterFormat::Indexed;for(auto& pixel:cel.surface->pixels)pixel=colors.colorId(pixel);}synchronized.emplace(std::move(state));}layerChanged=true;if(usesStyles){for(const auto& l:synchronized->state().layers)layerStyles[l.id]=l.layerStyles;}if(panelsConnected){hostOrder.emplace_back(true,panels.size());panels.push_back({"tileset",true,{}});}continue;
   }
   // Legacy source lookup walks the bottom-to-top layer list and accepts the
   // resource ID as an alias. Keep its first-owner placement restriction.
   const auto requested=string(L"sourceId");std::string sourceId,setId,sourceLayer;free_tiles::Source source;
   for(auto it=synchronized->state().layers.rbegin();it!=synchronized->state().layers.rend();++it)if(it->kind=="free-tile"&&it->freeTiles){auto found=std::find_if(it->freeTiles->sources.begin(),it->freeTiles->sources.end(),[&](const auto& v){return v.id==requested||v.tilesetId==requested;});if(found!=it->freeTiles->sources.end()){auto set=std::find_if(synchronized->state().tilesets.begin(),synchronized->state().tilesets.end(),[&](const auto& t){return t.id==found->tilesetId;});if(set!=synchronized->state().tilesets.end()){source=*found;sourceId=found->id;setId=found->tilesetId;sourceLayer=it->id;break;}}}
   if(sourceId.empty())throw std::invalid_argument("free tile source does not exist");auto set=std::find_if(synchronized->state().tilesets.begin(),synchronized->state().tilesets.end(),[&](const auto& t){return t.id==setId;});
   if(path==L"freeTiles.edit"){
    const auto width=std::max(1.,operationInteger(spec,L"width",set->tileWidth)),height=std::max(1.,operationInteger(spec,L"height",set->tileHeight));if(width>tiles::MaxTilesetPixels||height>tiles::MaxTilesetPixels||width*height>tiles::MaxTilesetPixels)throw std::length_error("Free tile source exceeds resource pixel budget");const auto x=operationInteger(spec,L"offsetX",source.offsetX),y=operationInteger(spec,L"offsetY",source.offsetY);if(std::abs(x)>free_tiles::MaxCoordinate||std::abs(y)>free_tiles::MaxCoordinate)throw std::length_error("Free tile source offset exceeds native coordinate range");admit(std::uint64_t(width)*std::uint64_t(height));auto pixels=operationPixels(spec,std::size_t(width)*std::size_t(height));if(width==set->tileWidth&&height==set->tileHeight&&x==source.offsetX&&y==source.offsetY&&pixels==tiles::readTile(*set,0))continue;
    auto next=std::move(*synchronized).takeState();for(auto& t:next.tilesets)if(t.id==setId){t.tileWidth=int(width);t.tileHeight=int(height);t.columns=t.rows=1;t.tileIds.resize(1);t.tileSlots={t.tileIds.front()};t.pixels=std::move(pixels);}for(auto& l:next.layers)if(l.freeTiles)for(auto& v:l.freeTiles->sources)if(v.id==sourceId||v.tilesetId==requested){v.offsetX=int(x);v.offsetY=int(y);}renderScriptTileCells(next,setId,{},d.colorMode()==color_mode::Mode::Grayscale,palette);synchronized.emplace(std::move(next));celChangedPixels+=std::size_t(width)*std::size_t(height);layerChanged=true;continue;
   }
   auto layerId=string(L"layerId",operationLayer);if(!synchronized->hasLayer(layerId))throw std::invalid_argument("layer does not exist");if(sourceLayer!=layerId)throw std::invalid_argument("free tile source does not belong to the target layer");auto value=spec.GetNamedValue(L"frameId",JsonValue::CreateNullValue());if(value.ValueType()==JsonValueType::Null)value=spec.GetNamedValue(L"frame",JsonValue::CreateStringValue(winrt::to_hstring(operationFrame)));std::string frameId;if(value.ValueType()==JsonValueType::String&&frameIndexes.count(winrt::to_string(value.GetString())))frameId=winrt::to_string(value.GetString());else{auto n=value.ValueType()==JsonValueType::Number?std::trunc(value.GetNumber()):1.;if(n<1||n>durations.size())throw std::invalid_argument("frame does not exist");frameId=durations[std::size_t(n-1)].first;}
   const auto x=operationInteger(spec,L"x"),y=operationInteger(spec,L"y");if(std::abs(x)>free_tiles::MaxCoordinate||std::abs(y)>free_tiles::MaxCoordinate)throw std::length_error("Free tile instance coordinate exceeds native range");
   const auto* slot=synchronized->findCel(layerId,frameId);const auto& layer=synchronized->state().layers[synchronized->layerIndex(layerId)];if(layer.kind!="free-tile"||!layer.freeTiles)throw std::invalid_argument("target is not a free tile cel");if(slot&&slot->freeTiles&&slot->freeTiles->instances.size()>=free_tiles::MaxInstances)throw std::length_error("Too many free tile instances");admit(std::uint64_t(d.width())*d.height());
   const auto layerIndex=synchronized->layerIndex(layerId);const auto sourceArea=std::size_t(set->tileWidth)*set->tileHeight;const auto layerOpacity=layer.opacity;auto next=std::move(*synchronized).takeState();auto cel=std::find_if(next.cels.begin(),next.cels.end(),[&](const auto& c){return c.layerId==layerId&&c.frameId==frameId;});
   if(cel==next.cels.end()){timeline::Cel created;do{created.id="free-script-cel-"+std::to_string(d.identity())+"-"+std::to_string(++serial);}while(std::any_of(next.cels.begin(),next.cels.end(),[&](const auto& c){return c.id==created.id;}));created.layerId=layerId;created.frameId=frameId;created.opacity=layerOpacity;next.cels.push_back(std::move(created));cel=next.cels.end()-1;}
   // Each free Cel owns its instances, including linked frame slots. Never
   // append to a resolved source Cel as the grid placement path does.
   if(!cel->freeTiles)cel->freeTiles=free_tiles::CelData{};cel->linkedCelId.reset();cel->runtimeSharedCelId.reset();if(!cel->surface){timeline::Surface surface;surface.width=d.width();surface.height=d.height();surface.pixels.resize(std::size_t(d.width())*d.height());surface.format=absentSurfaceFormat(d);cel->surface=std::move(surface);}
   free_tiles::Instance instance;do{instance.id="free-script-instance-"+std::to_string(d.identity())+"-"+std::to_string(++serial);}while(std::any_of(cel->freeTiles->instances.begin(),cel->freeTiles->instances.end(),[&](const auto& i){return i.id==instance.id;}));instance.sourceId=sourceId;instance.x=int(x);instance.y=int(y);instance.opacity=1;instance.blendMode="normal";cel->freeTiles->instances.push_back(std::move(instance));const auto& data=*next.layers[layerIndex].freeTiles;auto pixels=free_tiles::render(data,*cel->freeTiles,next.tilesets,cel->surface->width,cel->surface->height,d.colorMode()==color_mode::Mode::Grayscale);if(cel->surface->format==timeline::RasterFormat::Indexed){const RasterColorContext colors(palette.entries,palette.order());for(auto& pixel:pixels)pixel=colors.colorId(pixel);}cel->surface->pixels=std::move(pixels);celChangedPixels+=sourceArea;
   geometry[layerId]={cel->surface->width,cel->surface->height,cel->surface->offsetX,cel->surface->offsetY};synchronized.emplace(std::move(next));operationLayer=layerId;operationFrame=frameId;structureUi.selection={};structureUi.selection.layers={layerId};structureUi.selection.layerAnchor=layerId;structureUi.frames.clear();structureUi.groups.clear();structureUi.group.reset();structureUi.frameAnchor.clear();layerChanged=true;continue;
  }
  if(path==L"tiles.createSet"||path==L"tiles.createLayer"||path==L"tiles.place"||path==L"tiles.edit"){
   auto string=[&](const wchar_t* key,const std::string& fallback=std::string{}){auto value=spec.GetNamedValue(key,JsonValue::CreateNullValue());return value.ValueType()==JsonValueType::String?winrt::to_string(value.GetString()):fallback;};
   auto boolean=[&](const wchar_t* key){auto value=spec.GetNamedValue(key,JsonValue::CreateNullValue());return value.ValueType()==JsonValueType::Boolean&&value.GetBoolean();};
   auto alias=[&](const wchar_t* first,const wchar_t* second,double fallback){auto copy=spec;if(!copy.HasKey(first)||copy.GetNamedValue(first).ValueType()==JsonValueType::Null)copy.Insert(first,copy.GetNamedValue(second,JsonValue::CreateNumberValue(fallback)));return operationInteger(copy,first,fallback);};
   auto unique=[&](const char* prefix){std::string id;do{id=std::string(prefix)+"-script-"+std::to_string(d.identity())+"-"+std::to_string(++serial);}while(std::any_of(synchronized->state().tilesets.begin(),synchronized->state().tilesets.end(),[&](const auto& t){return t.id==id||std::find(t.tileIds.begin(),t.tileIds.end(),id)!=t.tileIds.end();}));return id;};
   auto admit=[&](std::uint64_t pixels){const auto bytes=pixels*sizeof(Pixel)*4ull;if(bytes>256ull*1024*1024-synchronizedBudget)throw std::length_error("Lua tile transaction exceeds native working budget");synchronizedBudget+=bytes;};
   for(const auto& c:synchronized->state().cels)if(c.surface)admit(c.surface->pixels.size());for(const auto& t:synchronized->state().tilesets)admit(t.pixels.size());
   if(path==L"tiles.createSet"){
    const int tw=int(std::clamp(alias(L"tileWidth",L"width",16),1.,256.)),th=int(std::clamp(alias(L"tileHeight",L"height",16),1.,256.));admit(std::uint64_t(tw)*th);auto id=unique("tileset"),tile=unique("tile");auto name=unicode(winrt::to_hstring(string(L"name","Tileset")));while(!name.empty()&&javascriptWhitespace(name.front()))name.erase(name.begin());while(!name.empty()&&javascriptWhitespace(name.back()))name.pop_back();if(name.empty())name=U"Tileset";auto next=std::move(*synchronized).takeState();auto set=tiles::blankTileset(id,name,tw,th,tile,1);next.tilesets.push_back(std::move(set));synchronized.emplace(std::move(next));layerChanged=true;continue;
   }
   if(path==L"tiles.createLayer"){
    auto shared=string(L"tilesetId");auto found=std::find_if(synchronized->state().tilesets.begin(),synchronized->state().tilesets.end(),[&](const auto& t){return t.id==shared;});if(found==synchronized->state().tilesets.end())shared.clear();
    // The legacy creation command catches unavailable sharing/dimension errors
    // and leaves the document untouched; later script operations still execute.
    if(!shared.empty()&&std::none_of(synchronized->state().layers.begin(),synchronized->state().layers.end(),[&](const auto& l){return l.kind=="tilemap"&&l.tilemapTilesetId==shared;})){if(notificationConnected)notifications.push_back(U"所选瓦片集不可用，或与当前瓦片尺寸不匹配。");continue;}
    auto tw=shared.empty()?std::max(1.,operationInteger(spec,L"tileWidth",16)):found->tileWidth,th=shared.empty()?std::max(1.,operationInteger(spec,L"tileHeight",16)):found->tileHeight;
    if(tw>256||th>256||synchronized->state().layers.size()>=256){if(notificationConnected)notifications.push_back(U"瓦片图层超出资源限制");continue;}
    auto name=unicode(winrt::to_hstring(string(L"name","瓦片图层")));while(!name.empty()&&javascriptWhitespace(name.front()))name.erase(name.begin());while(!name.empty()&&javascriptWhitespace(name.back()))name.pop_back();if(name.empty())name=U"瓦片图层";
    auto grid=tiles::blankCel(d.width(),d.height(),int(tw),int(th));admit(std::uint64_t(grid.columns)*grid.rows*int(tw)*int(th)*durations.size());
    std::string setId=shared,tileId;if(shared.empty()){setId=unique("tileset");tileId=unique("tile");}else tileId=found->tileIds.front();
    structureUi.activeLayer=operationLayer;structureUi.activeFrame=operationFrame;planLayerStructure(d,*synchronized,geometry,structureUi,"layers.create",{},name,{});operationLayer=structureUi.activeLayer;
    auto next=std::move(*synchronized).takeState();if(shared.empty())next.tilesets.push_back(tiles::blankTileset(setId,name,int(tw),int(th),tileId));
    for(auto& l:next.layers)if(l.id==operationLayer){l.kind="tilemap";l.tilemapTilesetId=setId;l.autoLinkAnimationCels=false;}
    for(auto& c:next.cels)if(c.layerId==operationLayer){c.tilemap=grid;c.linkedCelId.reset();c.runtimeSharedCelId.reset();c.text.reset();timeline::Surface surface;surface.format=absentSurfaceFormat(d);surface.width=grid.columns*grid.tileWidth;surface.height=grid.rows*grid.tileHeight;surface.pixels.resize(std::size_t(surface.width)*surface.height);c.surface=std::move(surface);}
    geometry[operationLayer]={grid.columns*grid.tileWidth,grid.rows*grid.tileHeight,0,0};synchronized.emplace(std::move(next));structureUi.tiles={tiles::Mode::Hybrid,setId,tileId,tileId,false};selection.reset();selectionChanged=true;if(orderedBrushes){hostOrder.emplace_back(3,orderedSelections.size());orderedSelections.push_back({false,{}});}layerChanged=true;if(usesStyles)layerStyles[operationLayer]={};if(panelsConnected){hostOrder.emplace_back(true,panels.size());panels.push_back({"tileset",true,{}});}continue;
   }
   if(path==L"tiles.edit"){
    const auto setId=string(L"tilesetId"),tileId=string(L"tileId");auto found=std::find_if(synchronized->state().tilesets.begin(),synchronized->state().tilesets.end(),[&](const auto& t){return t.id==setId;});if(found==synchronized->state().tilesets.end())throw std::invalid_argument("tile does not exist");auto index=tiles::Index(*found).find(tileId);if(!index)throw std::invalid_argument("tile does not exist");auto pixels=operationPixels(spec,std::size_t(found->tileWidth)*found->tileHeight);if(pixels==tiles::readTile(*found,*index))continue;celChangedPixels+=pixels.size();auto next=std::move(*synchronized).takeState();for(auto& set:next.tilesets)if(set.id==setId)tiles::writeTile(set,tileId,pixels);renderScriptTileCells(next,setId,tileId,d.colorMode()==color_mode::Mode::Grayscale,palette);synchronized.emplace(std::move(next));layerChanged=true;continue;
   }
   auto layerId=string(L"layerId",operationLayer);if(!synchronized->hasLayer(layerId))throw std::invalid_argument("layer does not exist");auto frameValue=spec.GetNamedValue(L"frameId",JsonValue::CreateNullValue());if(frameValue.ValueType()==JsonValueType::Null)frameValue=spec.GetNamedValue(L"frame",JsonValue::CreateStringValue(winrt::to_hstring(operationFrame)));std::string frameId;if(frameValue.ValueType()==JsonValueType::String&&frameIndexes.count(winrt::to_string(frameValue.GetString())))frameId=winrt::to_string(frameValue.GetString());else{auto n=frameValue.ValueType()==JsonValueType::Number?std::trunc(frameValue.GetNumber()):1.;if(n<1||n>durations.size())throw std::invalid_argument("frame does not exist");frameId=durations[std::size_t(n-1)].first;}
   operationLayer=layerId;operationFrame=frameId;structureUi.selection={};structureUi.selection.layers={layerId};structureUi.selection.layerAnchor=layerId;structureUi.frames.clear();structureUi.groups.clear();structureUi.group.reset();structureUi.frameAnchor.clear();
   const auto& layer=synchronized->state().layers[synchronized->layerIndex(layerId)];const auto* slot=synchronized->findCel(layerId,frameId);const auto r=slot?synchronized->resolveSurface(slot->id):timeline::Resolution{};if(layer.kind!="tilemap"||!r.source||!r.surface||!r.source->tilemap||r.surface->width!=r.source->tilemap->columns*r.source->tilemap->tileWidth||r.surface->height!=r.source->tilemap->rows*r.source->tilemap->tileHeight)throw std::invalid_argument("target is not a tilemap cel");
   const auto& grid=*r.source->tilemap;const auto column=alias(L"column",L"x",0),row=alias(L"row",L"y",0);if(column<0||row<0||column>=grid.columns||row>=grid.rows)throw std::invalid_argument("tile cell is outside the tilemap");auto setId=string(L"tilesetId",layer.tilemapTilesetId);auto set=std::find_if(synchronized->state().tilesets.begin(),synchronized->state().tilesets.end(),[&](const auto& t){return t.id==setId;});if(set==synchronized->state().tilesets.end())throw std::invalid_argument("tile does not exist");auto tileId=string(L"tileId",set->tileIds.front());if(!tiles::Index(*set).find(tileId))throw std::invalid_argument("tile does not exist");const auto index=std::size_t(row)*grid.columns+std::size_t(column);std::optional<tiles::Cell> cell;if(!boolean(L"clear"))cell=tiles::Cell{setId,tileId,boolean(L"flipHorizontal"),boolean(L"flipVertical"),int(std::clamp(operationInteger(spec,L"rotation"),0.,3.))};if(grid.cells[index]==cell)continue;
   auto owner=r.source->id;celChangedPixels+=std::size_t(grid.tileWidth)*grid.tileHeight;auto next=std::move(*synchronized).takeState();for(auto& c:next.cels)if(c.id==owner)c.tilemap->cells[index]=cell;renderScriptTileCells(next,setId,tileId,d.colorMode()==color_mode::Mode::Grayscale,palette,owner,index);synchronized.emplace(std::move(next));layerChanged=true;continue;
  }
  if(path==L"brushes.createFromSelection"||path==L"brushes.importImage"||path==L"brushes.remove"){
   if(!brushesConnected)throw std::logic_error("Lua brush library host is not connected");
   BrushRequest request;if(path==L"brushes.createFromSelection"){
    request.kind=BrushRequest::Kind::CreateFromSelection;
    const auto* c=synchronized->findCel(operationLayer,operationFrame);const auto resolved=c?synchronized->resolveSurface(c->id):timeline::Resolution{};
    if(resolved.surface){const auto bytes=resolved.surface->pixels.size()*sizeof(Pixel);if(bytes>256ull*1024*1024-synchronizedBudget)throw std::length_error("Lua brush capture exceeds working budget");synchronizedBudget+=bytes;request.source=*resolved.surface;if(request.source->format==timeline::RasterFormat::Indexed){const RasterColorContext captureColors(palette.entries,palette.order());for(auto& value:request.source->pixels)value=captureColors.toolColor(request.source->format,value);request.source->format=timeline::RasterFormat::Rgba;}}
   }else if(path==L"brushes.remove"){request.kind=BrushRequest::Kind::Remove;auto id=spec.GetNamedValue(L"id",JsonValue::CreateNullValue());if(id.ValueType()==JsonValueType::Null)id=spec.GetNamedValue(L"value",JsonValue::CreateNullValue());if(id.ValueType()==JsonValueType::String)request.id=winrt::to_string(id.GetString());}
   hostOrder.emplace_back(2,brushes.size());brushes.push_back(std::move(request));continue;
  }
  if(path==L"ui.notify"){
   if(!notificationConnected)throw std::logic_error("Lua notification host is not connected");
   auto value=JsonValue::CreateNullValue().as<IJsonValue>();for(auto key:{L"message",L"text",L"value"})if(spec.HasKey(key)&&spec.GetNamedValue(key).ValueType()!=JsonValueType::Null){value=spec.GetNamedValue(key);break;}
   notifications.push_back(value.ValueType()==JsonValueType::String?unicode(value.GetString()):std::u32string{});continue;
  }
  if(path==L"layers.create"||path==L"layers.duplicate"||path==L"layers.remove"){
   auto id=operationLayer;auto raw=spec.GetNamedValue(L"id",JsonValue::CreateNullValue());if(raw.ValueType()==JsonValueType::Null)raw=spec.GetNamedValue(L"value",JsonValue::CreateNullValue());if(raw.ValueType()==JsonValueType::String)id=winrt::to_string(raw.GetString());
   if(path!=L"layers.create"&&!synchronized->hasLayer(id))throw std::invalid_argument("layer does not exist");
   std::optional<std::u32string> name;std::optional<double> opacity;
   if(path==L"layers.create"){
    if(spec.HasKey(L"name")&&spec.GetNamedValue(L"name").ValueType()==JsonValueType::String){auto n=spec.GetNamedString(L"name");std::size_t left=0,right=n.size();while(left<right&&blank(winrt::hstring(n.c_str()+left,1)))++left;while(right>left&&blank(winrt::hstring(n.c_str()+right-1,1)))--right;name=unicode(winrt::hstring(n.c_str()+left,std::uint32_t(right-left)));}
    if(spec.HasKey(L"opacity")){auto v=spec.GetNamedValue(L"opacity");opacity=std::clamp(v.ValueType()==JsonValueType::Number&&std::isfinite(v.GetNumber())?v.GetNumber()/255.:1.,0.,1.);}
   }
   // Charge transient native structural history before running its allocator.
   auto admit=[&](std::size_t count){const auto bytes=count*sizeof(Pixel)*4ull;if(bytes>256ull*1024*1024-synchronizedBudget)throw std::length_error("Lua layer structure exceeds native working budget");synchronizedBudget+=bytes;};
   for(const auto& c:synchronized->state().cels)if(c.surface)admit(c.surface->pixels.size());for(const auto& m:synchronized->state().masks)admit(m.mask.surface.pixels.size());for(const auto& set:synchronized->state().tilesets)admit(set.pixels.size());
   const bool removedTile=path==L"layers.remove"&&(synchronized->state().layers[synchronized->layerIndex(id)].kind=="tilemap"||synchronized->state().layers[synchronized->layerIndex(id)].kind=="free-tile");
   structureUi.activeLayer=operationLayer;structureUi.activeFrame=operationFrame;layerChanged|=planLayerStructure(d,*synchronized,geometry,structureUi,winrt::to_string(path),id,name,opacity);operationLayer=structureUi.activeLayer;
   if(usesStyles){layerStyles.clear();for(const auto& l:synchronized->state().layers)layerStyles.emplace(l.id,l.layerStyles);for(auto it=changedStyles.begin();it!=changedStyles.end();)if(!synchronized->hasLayer(*it))it=changedStyles.erase(it);else ++it;}
   if(removedTile&&!synchronized->hasLayer(id)&&panelsConnected&&std::none_of(synchronized->state().layers.begin(),synchronized->state().layers.end(),[](const auto& l){return l.kind=="tilemap"||l.kind=="free-tile";})){hostOrder.emplace_back(true,panels.size());panels.push_back({"tileset",false,{}});}
   continue;
  }
  if(path==L"layers.update"){
   auto id=operationLayer;auto value=spec.GetNamedValue(L"id",JsonValue::CreateNullValue());if(value.ValueType()==JsonValueType::String)id=winrt::to_string(value.GetString());if(!synchronized->hasLayer(id))throw std::invalid_argument("layer does not exist");
   if(spec.HasKey(L"stackIndex")){const auto value=spec.GetNamedValue(L"stackIndex");if(value.ValueType()!=JsonValueType::Number)invalid();const auto index=integer(value.GetNumber());if(index<1||index>UINT32_MAX)invalid();layerChanged|=planLayerStack(d,*synchronized,id,std::size_t(index));}
   if(spec.HasKey(L"parentGroupId")){const auto value=spec.GetNamedValue(L"parentGroupId");if(value.ValueType()!=JsonValueType::Null&&value.ValueType()!=JsonValueType::String)invalid();std::optional<std::string> parent;if(value.ValueType()==JsonValueType::String)parent=winrt::to_string(value.GetString());layerChanged|=planLayerParent(d,*synchronized,id,parent);}
   const auto* slot=synchronized->findCel(id,operationFrame);const auto resolved=slot?synchronized->resolveSurface(slot->id):timeline::Resolution{};const auto owner=resolved.source?resolved.source->id:std::string{};
   auto next=std::move(*synchronized).takeState();auto& l=next.layers[std::size_t(std::find_if(next.layers.begin(),next.layers.end(),[&](const auto& l){return l.id==id;})-next.layers.begin())];
   auto g=geometry.at(id);if(resolved.surface)g={resolved.surface->width,resolved.surface->height,resolved.surface->offsetX,resolved.surface->offsetY};
   bool groupLocked=false;auto parent=l.groupId;while(parent){auto found=std::find_if(next.groups.begin(),next.groups.end(),[&](const auto& v){return v.id==*parent;});if(found==next.groups.end())break;groupLocked|=found->locked;parent=found->parentGroupId;}
   const auto originalName=textUtf16(l.name);auto name=spec.HasKey(L"name")&&spec.GetNamedValue(L"name").ValueType()==JsonValueType::String?spec.GetNamedString(L"name"):winrt::hstring(std::wstring(originalName.begin(),originalName.end()));std::size_t left=0,right=name.size();while(left<right&&blank(winrt::hstring(name.c_str()+left,1)))++left;while(right>left&&blank(winrt::hstring(name.c_str()+right-1,1)))--right;
   const bool locked=spec.HasKey(L"locked")?(spec.GetNamedValue(L"locked").ValueType()==JsonValueType::Boolean&&spec.GetNamedBoolean(L"locked")):l.locked;
   auto display=l.displayColor;if(spec.HasKey(L"displayColor")){auto color=spec.GetNamedValue(L"displayColor");display=color.ValueType()==JsonValueType::Null?std::optional<Pixel>{}:operationColor(color);}
   if(left<right&&!(groupLocked&&!locked)){
    auto old=l;
    const auto description=spec.HasKey(L"description")?(spec.GetNamedValue(L"description").ValueType()==JsonValueType::String?unicode(spec.GetNamedString(L"description")):std::u32string{}):l.description;
    double opacity=l.opacity;if(resolved.source&&resolved.source->opacity)opacity=*resolved.source->opacity;double updated=opacity;if(spec.HasKey(L"opacity")){auto v=spec.GetNamedValue(L"opacity");updated=std::clamp(v.ValueType()==JsonValueType::Number&&std::isfinite(v.GetNumber())?v.GetNumber()/255.:1.,0.,1.);}
    auto blend=l.blendMode;if(spec.HasKey(L"blendMode")&&spec.GetNamedValue(L"blendMode").ValueType()==JsonValueType::String){auto v=winrt::to_string(spec.GetNamedString(L"blendMode"));if(parseLayerBlendMode(v))blend=std::move(v);}
    if(l.locked||groupLocked){updated=opacity;blend=l.blendMode;}
    l.name=unicode(winrt::hstring(name.c_str()+left,std::uint32_t(right-left)));l.opacity=updated;l.blendMode=blend;l.locked=groupLocked?l.locked:locked;l.displayColor=display;l.description=description;
    const bool propertiesChanged=old.name!=l.name||opacity!=updated||old.blendMode!=l.blendMode||old.locked!=l.locked||old.displayColor!=l.displayColor||old.description!=l.description;
    if(propertiesChanged){layerChanged=true;if(!l.linkedContentId.empty())for(auto& member:next.layers)if(member.linkedContentId==l.linkedContentId)member.displayColor=display;
     if(l.kind=="tilemap"&&std::count_if(next.layers.begin(),next.layers.end(),[&](const auto& v){return v.kind=="tilemap"&&v.tilemapTilesetId==l.tilemapTilesetId;})==1)for(auto& set:next.tilesets)if(set.id==l.tilemapTilesetId)set.name=l.name;
     if(opacity!=updated||old.blendMode!=l.blendMode){if(owner.empty()){timeline::Cel c;c.id="script-properties-"+id+"-"+operationFrame;for(std::size_t suffix=0;std::any_of(next.cels.begin(),next.cels.end(),[&](const auto& v){return v.id==c.id;});++suffix)c.id="script-properties-"+id+"-"+operationFrame+"-"+std::to_string(suffix);c.layerId=id;c.frameId=operationFrame;c.opacity=updated;if(l.kind=="tilemap"){auto set=std::find_if(next.tilesets.begin(),next.tilesets.end(),[&](const auto& t){return t.id==l.tilemapTilesetId;});if(set==next.tilesets.end())throw std::logic_error("Missing layer tileset");c.tilemap=tiles::blankCel(d.width(),d.height(),set->tileWidth,set->tileHeight);}else if(l.kind=="free-tile")c.freeTiles=free_tiles::CelData{};timeline::Surface surface;surface.width=g[0];surface.height=g[1];surface.offsetX=g[2];surface.offsetY=g[3];const auto bytes=std::uint64_t(g[0])*g[1]*sizeof(Pixel)*4ull;if(bytes>256ull*1024*1024-synchronizedBudget)throw std::length_error("Lua layer property surface exceeds native working budget");synchronizedBudget+=bytes;surface.pixels.resize(std::size_t(g[0])*g[1]);c.surface=std::move(surface);next.cels.push_back(std::move(c));}else for(auto& c:next.cels)if(c.id==owner||(c.layerId==id&&c.frameId==operationFrame))c.opacity=updated;}
    }
   }
   if(spec.HasKey(L"autoLinkAnimationCels")){if(spec.GetNamedValue(L"autoLinkAnimationCels").ValueType()!=JsonValueType::Boolean)invalid();const auto enabled=spec.GetNamedBoolean(L"autoLinkAnimationCels");if(l.autoLinkAnimationCels!=enabled){l.autoLinkAnimationCels=enabled;layerChanged=true;}}
   if(spec.HasKey(L"visible")&&spec.GetNamedValue(L"visible").ValueType()==JsonValueType::Boolean&&l.visible!=spec.GetNamedBoolean(L"visible")){l.visible=spec.GetNamedBoolean(L"visible");layerChanged=true;}
   if(!timeline::isLayerEffectivelyLocked(next,l)){
    const int x=spec.HasKey(L"x")?coordinate(operationInteger(spec,L"x")):g[2],y=spec.HasKey(L"y")?coordinate(operationInteger(spec,L"y")):g[3];raster::coordinate(std::int64_t(x)+g[0]);raster::coordinate(std::int64_t(y)+g[1]);
    if(x!=g[2]||y!=g[3]){for(auto& c:next.cels)if(c.id==owner&&c.surface){if(c.text)translateTextCelData(*c.text,raster::coordinate(std::int64_t(x)-g[2]),raster::coordinate(std::int64_t(y)-g[3]));c.surface->offsetX=x;c.surface->offsetY=y;}g[2]=x;g[3]=y;geometry[id]=g;layerChanged=true;}
   }
   synchronized.emplace(std::move(next),owner);
   {const auto* c=synchronized->findCel(d.layer().id,d.frame().id);auto r=c?synchronized->resolveSurface(c->id):timeline::Resolution{};if(r.surface)raster={r.surface->width,r.surface->height,r.surface->offsetX,r.surface->offsetY,std::make_shared<const std::vector<Pixel>>(r.surface->pixels.begin(),r.surface->pixels.end()),r.surface->format};else if(id==d.layer().id){raster.x=g[2];raster.y=g[3];}}
   continue;
  }
  if(path==L"styles.apply"||path==L"styles.copy"||path==L"styles.paste"||path==L"styles.clear"||path==L"styles.setEnabled"){
   auto id=operationLayer;auto raw=spec.GetNamedValue(L"id",JsonValue::CreateNullValue());if((path==L"styles.copy"||path==L"styles.paste"||path==L"styles.clear")&&raw.ValueType()==JsonValueType::Null)raw=spec.GetNamedValue(L"value",JsonValue::CreateNullValue());if(raw.ValueType()==JsonValueType::String)id=winrt::to_string(raw.GetString());
   const auto& currentTimeline=synchronized?*synchronized:d.timeline();if(!currentTimeline.hasLayer(id))throw std::invalid_argument("layer does not exist");
   const bool adjustment=currentTimeline.state().layers[currentTimeline.layerIndex(id)].kind=="adjustment";
   auto& current=layerStyles.at(id);auto next=current;
   if(path==L"styles.copy"||path==L"styles.paste"){
    if(!styleHost)throw std::logic_error("Lua style clipboard host is not connected");
    if(path==L"styles.copy"){if(!adjustment&&current){clipboard=current;clipboardChanged=true;}continue;}
    if(!clipboard||adjustment)continue;next=clipboard;
   }else if(path==L"styles.apply"){
    auto value=spec.GetNamedValue(L"styles",JsonValue::CreateNullValue());if(value.ValueType()==JsonValueType::Null)value=spec.GetNamedValue(L"value",JsonValue::CreateNullValue());next=project::normalizeLayerStylesJson(winrt::to_string(value.Stringify()));if(!next)throw std::invalid_argument("invalid layer styles");
   }else if(path==L"styles.clear")next.reset();
   else{if(!timeline::styleConfigured(current))continue;next->enabled=!spec.HasKey(L"enabled")||spec.GetNamedValue(L"enabled").ValueType()!=JsonValueType::Boolean||spec.GetNamedBoolean(L"enabled");}
   if(adjustment)continue;
   auto signature=[](auto value){if(value)value->preservedJson.clear();return timeline::styleSignature(value);};
   if(signature(current)!=signature(next)){current=std::move(next);changedStyles.insert(id);if(synchronized){auto state=std::move(*synchronized).takeState();for(auto& layer:state.layers)if(layer.id==id)layer.layerStyles=current;synchronized.emplace(std::move(state));}}continue;
  }
  if(path==L"workspace.setPanel"||path==L"workspace.showPanel"||path==L"workspace.hidePanel"){
   if(!panelsConnected)throw std::logic_error("Lua workspace panel host is not connected");
   const auto value=spec.HasKey(L"id")&&spec.GetNamedValue(L"id").ValueType()!=JsonValueType::Null?spec.GetNamedValue(L"id"):spec.GetNamedValue(L"value",JsonValue::CreateNullValue());
   PanelRequest request;if(value.ValueType()==JsonValueType::String)request.id=winrt::to_string(value.GetString());
   static const std::unordered_set<std::string> ids={"color","palette","layers","freeTileInstances","history","preview","reference","tileset","brushes","tabletAssist"};
   if(!ids.count(request.id))throw std::invalid_argument("unknown workspace panel");
   if(path==L"workspace.showPanel")request.visible=true;else if(path==L"workspace.hidePanel")request.visible=false;else if(spec.HasKey(L"visible")&&spec.GetNamedValue(L"visible").ValueType()==JsonValueType::Boolean)request.visible=spec.GetNamedBoolean(L"visible");
   if(spec.HasKey(L"dock")&&spec.GetNamedValue(L"dock").ValueType()==JsonValueType::String){auto dock=winrt::to_string(spec.GetNamedString(L"dock"));if(dock=="left"||dock=="right"||dock=="bottom"||dock=="floating")request.dock=std::move(dock);}
   hostOrder.emplace_back(true,panels.size());panels.push_back(std::move(request));continue;
  }
  if(path==L"animation.play"){
   if(!playbackConnected)throw std::logic_error("Lua animation playback host is not connected");
   PlaybackRequest request;auto value=spec.HasKey(L"id")&&spec.GetNamedValue(L"id").ValueType()!=JsonValueType::Null?spec.GetNamedValue(L"id"):spec.GetNamedValue(L"value",JsonValue::CreateNullValue());
   if(value.ValueType()==JsonValueType::String)request.loopId=winrt::to_string(value.GetString());
   if(!request.loopId.empty()){request.kind=PlaybackRequest::Kind::PlayLoop;auto section=std::find_if(loops.begin(),loops.end(),[&](const auto& l){return l.id==request.loopId;});if(section!=loops.end()){request.section=*section;auto state=timeline::State{};state.frames=d.timeline().state().frames;auto frames=timeline::loopPlaybackFrames(state,*section);if(!frames.empty()){request.firstFrameId=frames.front();operationFrame=frames.front();}}}
   else request.playing=!spec.HasKey(L"playing")||(spec.GetNamedValue(L"playing").ValueType()==JsonValueType::Boolean&&spec.GetNamedBoolean(L"playing"));
   enqueuePlayback(std::move(request));continue;
  }

  if(path==L"animation.setCelSurface"){
   const auto layerId=spec.HasKey(L"layerId")&&spec.GetNamedValue(L"layerId").ValueType()==JsonValueType::String?winrt::to_string(spec.GetNamedString(L"layerId")):operationLayer;
   std::string frameId=durations.front().first;if(spec.HasKey(L"frameId")){const auto v=spec.GetNamedValue(L"frameId");if(v.ValueType()==JsonValueType::String&&frameIndexes.count(winrt::to_string(v.GetString())))frameId=winrt::to_string(v.GetString());else if(v.ValueType()==JsonValueType::Number){const auto n=std::trunc(v.GetNumber());if(n<1||n>durations.size())throw std::invalid_argument("frame does not exist");frameId=durations[std::size_t(n-1)].first;}}
   if(!synchronized->hasLayer(layerId))throw std::invalid_argument("layer does not exist");const auto* slot=synchronized->findCel(layerId,frameId);if(!slot||(spec.HasKey(L"celId")&&spec.GetNamedValue(L"celId").ValueType()==JsonValueType::String&&spec.GetNamedString(L"celId")!=winrt::to_hstring(slot->id)))throw std::invalid_argument("cel does not exist");const auto r=synchronized->resolveSurface(slot->id);if(!r.source||!r.surface||!synchronized->state().layers[synchronized->layerIndex(layerId)].kind.empty())throw std::logic_error("Lua non-raster Cel surface adapter is incomplete");
   const auto before=surface(spec.GetNamedObject(L"before"),wireFormat(r.surface->format)),after=surface(spec.GetNamedObject(L"after"),wireFormat(r.surface->format));const auto& live=*r.surface;if(before.width!=live.width||before.height!=live.height||before.x!=live.offsetX||before.y!=live.offsetY||*before.pixels!=live.pixels)throw std::logic_error("cel surface changed before the script result was applied");
   if(before.width!=after.width||before.height!=after.height)celChangedPixels+=std::max(before.pixels->size(),after.pixels->size());else for(std::size_t i=0;i<before.pixels->size();++i)celChangedPixels+=(*before.pixels)[i]!=(*after.pixels)[i];
   const auto ownerId=r.source->id;timeline::Surface replacement;replacement.format=after.format;replacement.width=after.width;replacement.height=after.height;replacement.offsetX=after.x;replacement.offsetY=after.y;replacement.storageOriginX=replacement.storageOriginY=0;replacement.pixels=*after.pixels;
   auto found=std::find_if(synchronizedOwners.begin(),synchronizedOwners.end(),[&](const auto& o){return o.ownerId==ownerId;});if(found==synchronizedOwners.end())synchronizedOwners.push_back({ownerId,live,replacement});else found->after=replacement;
   auto next=std::move(*synchronized).takeState();for(auto& c:next.cels)if(c.id==ownerId)c.surface=std::move(replacement);synchronized.emplace(std::move(next),ownerId);syncChanged=true;
   const auto* active=synchronized->findCel(d.layer().id,d.frame().id);auto activeResolved=active?synchronized->resolveSurface(active->id):timeline::Resolution{};if(activeResolved.surface){const auto& a=*activeResolved.surface;raster={a.width,a.height,a.offsetX,a.offsetY,std::make_shared<const std::vector<Pixel>>(a.pixels.begin(),a.pixels.end()),a.format};}continue;
  }
  if(path==L"animation.setFrame"||path==L"animation.setFrameDuration"||path==L"animation.createLoop"||path==L"animation.updateLoop"||path==L"animation.removeLoop"){
   auto first=[&](std::initializer_list<const wchar_t*> keys,double fallback){for(auto key:keys)if(spec.HasKey(key)&&spec.GetNamedValue(key).ValueType()!=JsonValueType::Null)return spec.GetNamedValue(key);return JsonValue::CreateNumberValue(fallback);};
   auto frameIndex=[&](const IJsonValue& value){if(value.ValueType()==JsonValueType::String){const auto id=winrt::to_string(value.GetString());if(const auto found=frameIndexes.find(id);found!=frameIndexes.end())return found->second;}double index=1;if(value.ValueType()==JsonValueType::Number&&std::isfinite(value.GetNumber()))index=std::trunc(value.GetNumber());if(index<1||index>durations.size())throw std::invalid_argument("frame does not exist");return std::size_t(index-1);};
   if(path==L"animation.setFrame"){operationFrame=durations[frameIndex(first({L"id",L"frame",L"value"},1))].first;if(playbackConnected){PlaybackRequest request;request.kind=PlaybackRequest::Kind::SetFrame;request.firstFrameId=operationFrame;enqueuePlayback(std::move(request));}else selectedFrame=operationFrame;continue;}
   if(path==L"animation.setFrameDuration"){auto& f=durations[frameIndex(first({L"id",L"frame",L"value"},1))];const auto next=int(std::clamp(operationInteger(spec,L"duration",f.second),1.,60000.));if(next!=f.second){f.second=next;durationChanged=true;}continue;}
   const auto idValue=first(path==L"animation.removeLoop"?std::initializer_list<const wchar_t*>{L"id",L"value"}:std::initializer_list<const wchar_t*>{L"id"},0);auto id=idValue.ValueType()==JsonValueType::String?winrt::to_string(idValue.GetString()):std::string{};
   if(path!=L"animation.createLoop"&&id.empty())throw std::invalid_argument("loop id is required");auto found=std::find_if(loops.begin(),loops.end(),[&](const auto& l){return l.id==id;});
   if(path==L"animation.removeLoop"){if(found!=loops.end()){if(playbackConnected)enqueuePlayback({PlaybackRequest::Kind::LoopChanged,false,id});loops.erase(std::remove_if(loops.begin(),loops.end(),[&](const auto& l){return l.id==id;}),loops.end());loopsChanged=true;}continue;}
   auto start=frameIndex(first({L"startFrameId",L"start"},1)),end=frameIndex(first({L"endFrameId",L"end"},double(durations.size())));if(start>end)std::swap(start,end);
   auto name=spec.HasKey(L"name")&&spec.GetNamedValue(L"name").ValueType()==JsonValueType::String?spec.GetNamedString(L"name"):winrt::hstring(L"Loop");std::size_t left=0,right=name.size();while(left<right&&blank(winrt::hstring(name.c_str()+left,1)))++left;while(right>left&&blank(winrt::hstring(name.c_str()+right-1,1)))--right;auto normalized=winrt::hstring(name.c_str()+left,std::uint32_t(std::min<std::size_t>(64,right-left)));if(normalized.empty())normalized=L"Loop 1";
   timeline::LoopSection loop;loop.id=id;loop.name=unicode(normalized);loop.startFrameId=durations[start].first;loop.endFrameId=durations[end].first;loop.direction=spec.HasKey(L"direction")&&spec.GetNamedValue(L"direction").ValueType()==JsonValueType::String&&spec.GetNamedString(L"direction")==L"reverse"?"reverse":"forward";if(!spec.HasKey(L"repeatCount")||spec.GetNamedValue(L"repeatCount").ValueType()!=JsonValueType::Null)loop.repeatCount=int(std::clamp(operationInteger(spec,L"repeatCount",1),1.,9999.));
   if(path==L"animation.createLoop"){if(id.empty()){do{loop.id="loop-script-"+std::to_string(d.identity())+"-"+std::to_string(++serial);}while(std::any_of(loops.begin(),loops.end(),[&](const auto& l){return l.id==loop.id;}));}loops.push_back(std::move(loop));loopsChanged=true;}
   else if(found!=loops.end()&&(found->name!=loop.name||found->startFrameId!=loop.startFrameId||found->endFrameId!=loop.endFrameId||found->direction!=loop.direction||found->repeatCount!=loop.repeatCount)){if(playbackConnected)enqueuePlayback({PlaybackRequest::Kind::LoopChanged,false,id});for(auto& existing:loops)if(existing.id==id)existing=loop;loopsChanged=true;}continue;
  }
  if(path==L"palette.extract"){
   const auto limit=std::size_t(std::clamp(operationInteger(spec,L"limit",256),1.,4096.));std::vector<Pixel> colors;
   // Bounded strips retain scanline order without allocating a full composite.
   const auto* slot=d.timeline().findCel(d.layer().id,d.frame().id);const auto resolved=slot?d.timeline().resolveSurface(slot->id):timeline::Resolution{};
   const auto owner=resolved.source?resolved.source->id:std::string{};
   const RasterColorContext context(palette.entries,palette.order(),d.colorMode(),d.pixelFormat());
   // Indexed words are IDs; the synchronized Timeline owns their real format.
   // RGBA preview injection is only valid for an actual RGBA surface.
   const bool indexedRaster=raster.format==timeline::RasterFormat::Indexed;
   colors=extractTimelinePalette(synchronized?*synchronized:d.timeline(),operationFrame,d.width(),d.height(),limit,!indexedRaster&&operationFrame==d.frame().id&&(!synchronized||synchronized->hasLayer(d.layer().id))?d.layer().id:std::string{},indexedRaster?nullptr:raster.pixels.get(),raster.width,raster.x,raster.y,owner,&context);
   if(spec.HasKey(L"mode")&&spec.GetNamedValue(L"mode").ValueType()==JsonValueType::String&&spec.GetNamedString(L"mode")==L"append"){std::vector<Pixel> combined;for(const auto& e:palette.entries)combined.push_back(e.color);combined.insert(combined.end(),colors.begin(),colors.end());colors=std::move(combined);}
   std::unordered_set<int> used;std::vector<int> ids;
   for(auto color:colors){auto e=std::find_if(palette.entries.begin(),palette.entries.end(),[&](const auto& e){return e.color==color&&!used.count(e.id);});int id;if(e!=palette.entries.end())id=e->id;else if(!(color>>24)){id=0;if(std::none_of(palette.entries.begin(),palette.entries.end(),[](const auto& entry){return entry.id==0;}))palette.entries.insert(palette.entries.begin(),{0,U"透明",0});}else{if(palette.nextId<1||palette.nextId==std::numeric_limits<int>::max())throw std::length_error("Palette color ID exceeds native integer range");id=palette.nextId++;auto n=std::to_string(id);palette.entries.push_back({id,U"颜色 "+std::u32string(n.begin(),n.end()),color});}ids.push_back(id);used.insert(id);}
   if(d.colorMode()==color_mode::Mode::Indexed){ids.erase(std::remove(ids.begin(),ids.end(),0),ids.end());ids.insert(ids.begin(),0);}
   auto slots=normalizePaletteSlots(palette.entries,ids,{},palette.columns);if(slots!=normalizePaletteSlots(palette.entries,palette.order(),palette.slots,palette.columns)){palette.slots=std::move(slots);palette.independentOrder.reset();palette.selected.clear();palette.primaryId=EmptyPaletteSlot;for(int id:palette.order()){auto e=std::find_if(palette.entries.begin(),palette.entries.end(),[&](const auto& e){return e.id==id;});if(e->color==palette.primary){palette.selected={id};palette.primaryId=id;break;}}paletteChanged=true;remapVisiblePalette();}continue;
  }
  if(path==L"palette.create"||path==L"palette.update"||path==L"palette.remove"){
   if(path==L"palette.create"){
    const auto color=spec.HasKey(L"r")?operationColor(spec):spec.HasKey(L"color")?operationColor(spec.GetNamedValue(L"color")):palette.primary;
    if(palette.nextId<1||palette.nextId==std::numeric_limits<int>::max())throw std::length_error("Palette color ID exceeds native integer range");const auto id=palette.nextId++;const auto name=std::to_string(id);auto slots=normalizePaletteSlots(palette.entries,palette.order(),palette.slots,palette.columns);palette.entries.push_back({id,U"颜色 "+std::u32string(name.begin(),name.end()),color});auto hole=std::find(slots.begin(),slots.end(),EmptyPaletteSlot);if(hole!=slots.end())*hole=id;else{const auto at=slots.size();slots.resize(at+std::clamp(palette.columns,1,256),EmptyPaletteSlot);slots[at]=id;}palette.slots=std::move(slots);palette.independentOrder.reset();palette.selected=selectCreatedPaletteColor?std::vector<int>{id}:std::vector<int>{};palette.primaryId=selectCreatedPaletteColor?id:EmptyPaletteSlot;paletteChanged=true;
   }else{
    auto raw=spec;if(path==L"palette.remove"&&(!raw.HasKey(L"id")||raw.GetNamedValue(L"id").ValueType()==JsonValueType::Null)&&raw.HasKey(L"value"))raw.Insert(L"id",raw.GetNamedValue(L"value"));const auto id=sliceCoordinate(operationInteger(raw,L"id"));auto found=std::find_if(palette.entries.begin(),palette.entries.end(),[&](const auto& e){return e.id==id;});
    if(path==L"palette.update"){
     if(found==palette.entries.end())throw std::invalid_argument("palette color does not exist");if(spec.HasKey(L"color")){const auto color=operationColor(spec.GetNamedValue(L"color"),found->color);if(color!=found->color){const auto before=found->color;
      if(synchronized&&d.colorMode()!=color_mode::Mode::Indexed&&d.paletteColorSynchronization()){
       auto resources=synchronized->state();if(synchronizePaletteResources(resources,before,color,d.colorMode()==color_mode::Mode::Grayscale)){synchronized.emplace(std::move(resources));syncChanged=true;}
       const auto& state=synchronized->state();struct Visit{std::string cel;std::size_t frame,layer;};std::vector<Visit> visits;std::unordered_map<std::string,std::size_t> frames,layers;for(std::size_t i=0;i<state.frames.size();++i)frames[state.frames[i].id]=i;for(std::size_t i=0;i<state.layers.size();++i)layers[state.layers[i].id]=state.layers.size()-1-i;for(const auto& c:state.cels)visits.push_back({c.id,frames.at(c.frameId),layers.at(c.layerId)});std::sort(visits.begin(),visits.end(),[](const auto& a,const auto& b){return a.frame!=b.frame?a.frame<b.frame:a.layer<b.layer;});std::unordered_set<const void*> seen;
       for(const auto& v:visits){auto r=synchronized->resolveSurface(v.cel);if(!r.surface||!r.source||r.source->tilemap||r.source->freeTiles||!seen.insert(r.surface->pixels.identity()).second||timeline::isLayerEffectivelyLocked(state,state.layers[state.layers.size()-1-v.layer]))continue;const bool indexed=r.surface->format==timeline::RasterFormat::Indexed;auto entries=palette.entries;for(auto& e:entries)if(e.id==id){e.color=color;break;}std::unordered_set<Pixel> sourceIds;if(indexed)for(const auto& e:entries)if(e.color==before)sourceIds.insert(Pixel(e.id));const Pixel replacement=indexed?Pixel(color_mode::paletteColorIdForCanvas(entries,palette.order(),color)):color_mode::normalizePackedValue(d.colorMode(),d.pixelFormat(),color);
       auto matchesPixel=[&](Pixel pixel){return (indexed?sourceIds.count(pixel)!=0:pixel==before)&&pixel!=replacement;};bool matches=false;for(auto p:r.surface->pixels)matches|=matchesPixel(p);if(!matches)continue;auto prior=*r.surface;const auto ownerId=r.source->id;auto after=prior;auto& pixels=static_cast<std::vector<Pixel>&>(after.pixels);for(auto& pixel:pixels)if(matchesPixel(pixel))pixel=replacement;
        auto existing=std::find_if(synchronizedOwners.begin(),synchronizedOwners.end(),[&](const auto& o){return o.ownerId==ownerId;});if(existing==synchronizedOwners.end())synchronizedOwners.push_back({ownerId,std::move(prior),std::move(after)});else existing->after=std::move(after);syncChanged=true;
       }
       // Install completed owner buffers together. Calling setPixel for each
       // match repeatedly resolves links and invalidates whole-layer caches.
       if(!synchronizedOwners.empty()){auto next=std::move(*synchronized).takeState();std::unordered_map<std::string,const timeline::Surface*> replacements;for(const auto& o:synchronizedOwners)replacements.emplace(o.ownerId,&o.after);for(auto& c:next.cels)if(auto it=replacements.find(c.id);it!=replacements.end())c.surface=*it->second;synchronized.emplace(std::move(next));}
       const auto* active=synchronized->findCel(d.layer().id,d.frame().id);auto ar=active?synchronized->resolveSurface(active->id):timeline::Resolution{};if(ar.surface)raster.pixels=std::make_shared<std::vector<Pixel>>(ar.surface->pixels.begin(),ar.surface->pixels.end());
      }found->color=color;if(palette.primary==before)palette.primary=color;if(palette.secondary==before)palette.secondary=color;paletteChanged=true;}}if(spec.HasKey(L"name")&&spec.GetNamedValue(L"name").ValueType()==JsonValueType::String){auto name=unicode(spec.GetNamedString(L"name"));if(name!=found->name){found->name=std::move(name);paletteChanged=true;}}
    }else{const auto order=palette.order();if((d.colorMode()!=color_mode::Mode::Indexed||id!=0)&&std::find(order.begin(),order.end(),id)!=order.end()){palette.slots=normalizePaletteSlots(palette.entries,order,palette.slots,palette.columns);for(auto& slot:palette.slots)if(slot==id)slot=EmptyPaletteSlot;palette.independentOrder.reset();palette.selected.erase(std::remove(palette.selected.begin(),palette.selected.end(),id),palette.selected.end());if(std::find(palette.selected.begin(),palette.selected.end(),palette.primaryId)==palette.selected.end())palette.primaryId=palette.selected.empty()?EmptyPaletteSlot:palette.selected.back();paletteChanged=true;remapVisiblePalette();}}
   }continue;
  }
  if(path==L"selection.set"||path==L"selection.clear"||path==L"selection.invert"){
   auto next=selection;
   if(path==L"selection.clear")next.reset();
   else if(path==L"selection.invert")next=invertSelection(selection,d.width(),d.height());
   else{validateSliceMask(spec);const auto r=sliceRect(spec);raster::coordinate(std::int64_t(r.x)+r.width);raster::coordinate(std::int64_t(r.y)+r.height);SelectionMask s{r.x,r.y,r.width,r.height,{}};
    if(spec.HasKey(L"mask")&&spec.GetNamedValue(L"mask").ValueType()==JsonValueType::Array){const auto values=spec.GetNamedArray(L"mask");if(values.Size()>InvocationCapture::maxImagePixels)throw std::length_error("Lua selection mask exceeds native budget");s.mask.reserve(values.Size());for(const auto& value:values){const auto n=value.ValueType()==JsonValueType::Number?value.GetNumber():0;s.mask.push_back(std::uint8_t(std::clamp(std::isfinite(n)?std::trunc(n):0.,0.,255.)));}}next=std::move(s);
   }
   if(orderedBrushes){hostOrder.emplace_back(3,orderedSelections.size());orderedSelections.push_back({path==L"selection.invert",next});}
   if(!selectionEqual(selection,next)){selection=std::move(next);selectionChanged=true;}continue;
  }
  if(path==L"slices.create"){
   validateSliceMask(spec);std::string id;do{id="slice-script-"+std::to_string(d.identity())+"-"+std::to_string(++serial);}while(std::any_of(state.items.begin(),state.items.end(),[&](const auto& s){return s.id==id;}));state.items.push_back({id,defaultSliceName(state.items.size()+1),clampSliceRect(sliceRect(spec),d.width(),d.height())});state.selected={id};changed=true;
  }else{
   const auto idValue=spec.HasKey(L"id")&&spec.GetNamedValue(L"id").ValueType()!=JsonValueType::Null?spec.GetNamedValue(L"id"):path==L"slices.remove"&&spec.HasKey(L"value")?spec.GetNamedValue(L"value"):JsonValue::CreateNullValue();const auto id=idValue.ValueType()==JsonValueType::String?winrt::to_string(idValue.GetString()):std::string{};
   if(path==L"slices.update"&&id.empty())throw std::invalid_argument("slice id is required");auto found=std::find_if(state.items.begin(),state.items.end(),[&](const auto& s){return s.id==id;});if(found==state.items.end())continue;
   if(path==L"slices.remove"){state.items.erase(found);state.selected.erase(std::remove(state.selected.begin(),state.selected.end(),id),state.selected.end());changed=true;}
   else{auto next=*found;for(auto [key,target]:{std::pair{L"x",&next.rect.x},{L"y",&next.rect.y},{L"width",&next.rect.width},{L"height",&next.rect.height}})if(spec.HasKey(key))*target=sliceCoordinate(operationInteger(spec,key));next.rect.width=std::max(1,next.rect.width);next.rect.height=std::max(1,next.rect.height);next.rect=clampSliceRect(next.rect,d.width(),d.height());if(spec.HasKey(L"name")&&spec.GetNamedValue(L"name").ValueType()==JsonValueType::String)next.name=sanitizeSliceName(unicode(spec.GetNamedString(L"name")),next.name);if(!(next==*found)){*found=std::move(next);changed=true;}}
  }
 }OperationPlan plan;plan.orderedBrushes=orderedBrushes;plan.orderedSelections=std::move(orderedSelections);plan.brushes=std::move(brushes);plan.structureDocumentChanged=!(onlyResourceCreation&&!batch.GetNamedArray(L"changes").Size()&&(!batch.HasKey(L"surfaceChange")||batch.GetNamedValue(L"surfaceChange").ValueType()==JsonValueType::Null));plan.notifications=std::move(notifications);if(structures){structureUi.activeLayer=operationLayer;structureUi.activeFrame=operationFrame;plan.layerStructureUi=structureUi;}for(const auto& id:changedStyles)plan.styles.emplace_back(id,layerStyles.at(id));if(clipboardChanged)plan.clipboard=clipboard;plan.hostOrder=std::move(hostOrder);plan.panels=std::move(panels);plan.playback=std::move(playback);plan.activeFrame=std::move(selectedFrame);plan.celChangedPixels=celChangedPixels;if(durationChanged)plan.durations=durations;if(loopsChanged)plan.loops=loops;if(changed)plan.slices=state;if(selectionChanged&&!orderedBrushes)plan.selection.emplace(selection);if(paletteChanged)plan.palette=palette;if(syncChanged){const auto& planned=synchronized?*synchronized:d.timeline();const auto* slot=planned.findCel(d.layer().id,d.frame().id);auto active=slot?planned.resolveSurface(slot->id):timeline::Resolution{};for(auto& o:synchronizedOwners)if(active.source&&o.ownerId==active.source->id)plan.synchronizedRaster=raster;else plan.synchronizedOwners.push_back(std::move(o));}if(layerUpdates){const bool pixels=batch.GetNamedArray(L"changes").Size()||(batch.HasKey(L"surfaceChange")&&batch.GetNamedValue(L"surfaceChange").ValueType()!=JsonValueType::Null);if(layerChanged||pixels||syncChanged||!changedStyles.empty()){auto admitPlan=[&](std::size_t count){const auto bytes=count*sizeof(Pixel)*4ull;if(bytes>256ull*1024*1024-synchronizedBudget)throw std::length_error("Lua layer update history exceeds native working budget");synchronizedBudget+=bytes;};for(const auto& c:synchronized->state().cels)if(c.surface)admitPlan(c.surface->pixels.size());for(const auto& m:synchronized->state().masks)admitPlan(m.mask.surface.pixels.size());for(const auto& t:synchronized->state().tilesets)admitPlan(t.pixels.size());plan.layerUpdateTimeline=synchronized->state();for(std::size_t i=0;i<durations.size();++i)plan.layerUpdateTimeline->frames[i].duration=durations[i].second;plan.layerUpdateTimeline->loopSections=loops;plan.layerUpdateGeometry=geometry;plan.synchronizedRaster=raster;}}plans.push_back(std::move(plan));}return plans;
}
}
void withScriptFloating(Document&,const std::function<void()>&);
namespace {
bool hasWorkspaceOperation(const JsonObject& result){for(const auto& value:result.GetNamedArray(L"batches")){auto batch=value.GetObject();if(batch.HasKey(L"operations"))for(const auto& op:batch.GetNamedArray(L"operations")){auto path=op.GetObject().GetNamedString(L"path");if(path==L"document.create"||path==L"document.open"||path==L"io.open")return true;}}return false;}
bool hasSaveOperation(const JsonObject& result){for(const auto& value:result.GetNamedArray(L"batches")){auto batch=value.GetObject();if(batch.HasKey(L"operations"))for(const auto& op:batch.GetNamedArray(L"operations")){auto path=op.GetObject().GetNamedString(L"path");if(path==L"document.save"||path==L"io.save")return true;}}return false;}
bool hasExportOperation(const JsonObject& result){for(const auto& value:result.GetNamedArray(L"batches")){auto batch=value.GetObject();if(batch.HasKey(L"operations"))for(const auto& op:batch.GetNamedArray(L"operations")){auto path=op.GetObject().GetNamedString(L"path");if(path==L"io.export")return true;}}return false;}
bool hasSelectionTransform(const JsonObject& result){for(const auto& value:result.GetNamedArray(L"batches")){const auto batch=value.GetObject();if(batch.HasKey(L"operations"))for(const auto& op:batch.GetNamedArray(L"operations"))if(op.GetObject().GetNamedString(L"path")==L"selection.transform")return true;}return false;}
bool hasMseOperations(const JsonObject& result){for(const auto& value:result.GetNamedArray(L"batches")){const auto batch=value.GetObject();if(batch.HasKey(L"operations")&&batch.GetNamedArray(L"operations").Size())return true;}return false;}
void refreshScriptTarget(const Document& d,Target& target){
 // Legacy leaves the invocation baseline unchanged when an MSE operation
 // deletes its original layer. Remaining operations use the active layer;
 // the next batch/callback must still reject the missing original target.
 if(!d.timeline().hasLayer(target.layerId))return;
 const auto* slot=d.timeline().findCel(target.layerId,target.frameId);auto r=slot?d.timeline().resolveSurface(slot->id):timeline::Resolution{};
 if(r.surface){const auto& s=*r.surface;
  if(!target.expected.pixels||target.expected.format!=s.format||target.expectedStorage!=s.pixels.identity()||target.expectedStorageRevision!=s.pixels.revision()||target.expected.width!=s.width||target.expected.height!=s.height||target.expected.x!=s.offsetX||target.expected.y!=s.offsetY)target.expected={s.width,s.height,s.offsetX,s.offsetY,std::make_shared<const std::vector<Pixel>>(s.pixels.begin(),s.pixels.end()),s.format};
  target.expectedStorage=s.pixels.identity();target.expectedStorageRevision=s.pixels.revision();
  target.expectedStoragePixels=target.expected.pixels;
 }else{const auto g=d.displayedLayerGeometry(target.layerId);if(target.expected.format!=absentSurfaceFormat(d)||target.expectedStorage||!target.expected.pixels||g!=std::array<int,4>{target.expected.width,target.expected.height,target.expected.x,target.expected.y})target.expected={g[0],g[1],g[2],g[3],std::make_shared<const std::vector<Pixel>>(std::size_t(g[0])*g[1]),absentSurfaceFormat(d)};target.expectedStorage=nullptr;target.expectedStorageRevision=0;}target.revision=d.revision();target.capturePreview(d);
}
}
static RasterSummary applyRasterResultImpl(Document& d,Target& target,const JsonObject& result,bool selectCreatedPaletteColor,const PlaybackHost& playback,const PanelHost& panels,const StyleClipboardHost& styles,const NotificationHost& notify,const BrushHost& brushes,const SaveHost& save,const ExportHost& exportFile,bool operationsOnly,const std::optional<SurfaceSnapshot>& historyBefore={},bool wireValidated=false){
 auto validationTarget=target;if(historyBefore)validationTarget.expected=*historyBefore;
 if(!wireValidated)(void)validateParsedResult(validationTarget,result);
 if(d.active(false)||!target.matches(d,true,!operationsOnly))throw std::logic_error("Lua script target changed");
 if(operationsOnly)for(const auto& value:result.GetNamedArray(L"batches")){const auto b=value.GetObject();if(b.GetNamedArray(L"changes").Size()||(b.HasKey(L"surfaceChange")&&b.GetNamedValue(L"surfaceChange").ValueType()!=JsonValueType::Null))throw std::invalid_argument("Operation-only Lua adapter cannot write raster pixels");}
 // This stage is deliberately closed to operations requiring workspace state.
 // The full executor will route these explicitly; no data may be dropped.
 if(result.GetNamedArray(L"createdDocuments").Size())throw std::logic_error("Lua created documents require the workspace result executor");
 for(const auto& item:result.GetNamedArray(L"createdLayers")){const auto layer=item.GetObject();(void)layer.GetNamedBoolean(L"visible");(void)layer.GetNamedBoolean(L"locked");if(d.timeline().hasLayer(winrt::to_string(layer.GetNamedString(L"id"))))throw std::invalid_argument("Lua layer id already exists");}
 if(hasExportOperation(result)&&!exportFile)throw std::logic_error("Lua export host is not connected");
 if(hasSaveOperation(result)&&!save)throw std::logic_error("Lua save host is not connected");
 if(d.floating()||(!operationsOnly&&hasMseOperations(result))||hasSelectionTransform(result)||hasSaveOperation(result)||hasExportOperation(result)){
  RasterSummary summary;
  // Only wire shape/pixel chains are preflighted across the full result.
  // Semantic operations execute per batch: earlier commits and external
  // effects survive a later failure, as in legacy applyResult.
  // Execute the original raster-first / MSE-in-order contract. Reuse the
  // existing adapters one operation at a time under one rollback/undo boundary.
  for(const auto& value:result.GetNamedArray(L"batches")){
   if(!d.timeline().hasLayer(target.layerId))throw std::logic_error("Lua script target changed");
   const auto wire=value.GetObject();if(d.layer().id!=target.layerId)d.selectLayer(target.layerId);if(d.frame().id!=target.frameId)d.selectFrame(target.frameId);
   auto rollback=brushBatchRollback(d);const auto beforeTarget=target;const auto history=d.historyRevision();const auto rawLabel=wire.GetNamedString(L"label",L"");const auto fileLabel=result.GetNamedString(L"fileName",L"");const auto label=rawLabel.empty()?(fileLabel.empty()?U"脚本":unicode(fileLabel)):unicode(rawLabel);
   try{orderedBrushBatch(d,label,[&]{
    auto applyPart=[&](JsonObject part,bool original=false){JsonObject message;for(const auto& entry:result)if(entry.Key()!=L"batches"&&entry.Key()!=L"createdLayers"&&entry.Key()!=L"createdDocuments")message.Insert(entry.Key(),entry.Value());JsonArray batches;batches.Append(part);message.Insert(L"batches",batches);message.Insert(L"createdLayers",JsonArray{});message.Insert(L"createdDocuments",JsonArray{});message.Remove(L"activeLayerId");message.Remove(L"activeFrameNumber");
     withScriptFloating(d,[&]{auto operationTarget=target;if(!original){operationTarget.layerId=d.layer().id;operationTarget.frameId=d.frame().id;}refreshScriptTarget(d,operationTarget);std::optional<SurfaceSnapshot> wireBefore;
      if(original&&part.HasKey(L"surfaceChange")&&part.GetNamedValue(L"surfaceChange").ValueType()!=JsonValueType::Null)wireBefore=surface(part.GetNamedObject(L"surfaceChange").GetNamedObject(L"before"),wireFormat(target.expected.format));
      auto changed=applyRasterResultImpl(d,operationTarget,message,selectCreatedPaletteColor,playback,panels,styles,notify,brushes,save,exportFile,operationsOnly||!original,wireBefore);summary.changedPixelCount+=changed.changedPixelCount;});refreshScriptTarget(d,target);
    };
    JsonObject raster;for(const auto& entry:wire)if(entry.Key()!=L"operations")raster.Insert(entry.Key(),entry.Value());raster.Insert(L"operations",JsonArray{});
    // Wire before values were validated against the Lua image snapshot above;
    // execution records current stable pixels, as legacy recordPixel does.
    auto changes=JsonArray{};for(const auto& item:wire.GetNamedArray(L"changes")){auto change=copyObject(item.GetObject());const auto index=std::size_t(change.GetNamedNumber(L"index"));if(index>=target.expected.pixels->size())throw std::invalid_argument("Lua pixel index exceeds transformed surface");change.Insert(L"before",JsonValue::CreateNumberValue((*target.expected.pixels)[index]));changes.Append(change);}raster.Insert(L"changes",changes);applyPart(raster,true);
    if(wire.HasKey(L"operations"))for(const auto& item:wire.GetNamedArray(L"operations")){auto op=item.GetObject();const auto path=op.GetNamedString(L"path");
     if(path==L"io.export"){d.commitFloatingPaste();const auto identity=d.identity();exportFile(d,winrt::to_string(operationSpec(op).Stringify()));if(d.identity()!=identity)throw std::logic_error("Lua export target changed");refreshScriptTarget(d,target);continue;}
     if(path==L"document.save"||path==L"io.save"){auto spec=operationSpec(op);SaveRequest request;request.saveAs=spec.HasKey(L"saveAs")&&spec.GetNamedValue(L"saveAs").ValueType()==JsonValueType::Boolean&&spec.GetNamedBoolean(L"saveAs");auto options=spec.GetNamedValue(L"options",JsonValue::CreateNullValue());if(options.ValueType()==JsonValueType::Object)request.optionsJson=winrt::to_string(options.Stringify());d.commitFloatingPaste();const auto identity=d.identity();save(d,request);if(d.identity()!=identity)throw std::logic_error("Lua save target changed");target.documentId=d.projectId();refreshScriptTarget(d,target);continue;}
     if(path==L"selection.transform"){const auto spec=operationSpec(op);const auto flip=spec.GetNamedValue(L"flip",JsonValue::CreateNullValue());auto flag=[&](const wchar_t* key){return spec.HasKey(key)&&spec.GetNamedValue(key).ValueType()==JsonValueType::Boolean&&spec.GetNamedBoolean(key);};if((flip.ValueType()==JsonValueType::String&&flip.GetString()==L"horizontal")||flag(L"flipHorizontal"))d.flipContent(true);if((flip.ValueType()==JsonValueType::String&&flip.GetString()==L"vertical")||flag(L"flipVertical"))d.flipContent(false);const auto dx=sliceCoordinate(operationInteger(spec,L"dx")),dy=sliceCoordinate(operationInteger(spec,L"dy"));if(dx||dy)d.nudgeSelectionContent(dx,dy);refreshScriptTarget(d,target);continue;}
     if(path==L"selection.set"||path==L"selection.clear"||path==L"selection.invert"){
      auto spec=operationSpec(op);auto next=d.selection();if(path==L"selection.clear")next.reset();else if(path==L"selection.invert")next=invertSelection(next,d.width(),d.height());else{validateSliceMask(spec);const auto r=sliceRect(spec);raster::coordinate(std::int64_t(r.x)+r.width);raster::coordinate(std::int64_t(r.y)+r.height);SelectionMask value{r.x,r.y,r.width,r.height,{}};if(spec.HasKey(L"mask")&&spec.GetNamedValue(L"mask").ValueType()==JsonValueType::Array){const auto mask=spec.GetNamedArray(L"mask");if(mask.Size()>InvocationCapture::maxImagePixels)throw std::length_error("Lua selection mask exceeds native budget");for(const auto& item:mask){const auto n=item.ValueType()==JsonValueType::Number?item.GetNumber():0;value.mask.push_back(std::uint8_t(std::clamp(std::isfinite(n)?std::trunc(n):0.,0.,255.)));}}next=std::move(value);}if(!selectionEqual(d.selection(),next))withScriptFloating(d,[&]{d.commitSelection(d.selection(),std::move(next));});refreshScriptTarget(d,target);continue;
     }
     bool startsPlayback=false;if(path==L"animation.play"){const auto spec=operationSpec(op);const auto id=spec.GetNamedValue(L"id",JsonValue::CreateNullValue());const auto value=id.ValueType()!=JsonValueType::Null?id:spec.GetNamedValue(L"value",JsonValue::CreateNullValue());startsPlayback=(value.ValueType()==JsonValueType::String&&!value.GetString().empty())||!spec.HasKey(L"playing")||(spec.GetNamedValue(L"playing").ValueType()==JsonValueType::Boolean&&spec.GetNamedBoolean(L"playing"));}
     if(path==L"layers.create"||path==L"layers.remove"||path==L"tiles.createLayer"||path==L"freeTiles.createLayer"||path==L"animation.setFrame"||startsPlayback)d.commitFloatingPaste();
     JsonObject part;part.Insert(L"label",JsonValue::CreateStringValue(wire.GetNamedString(L"label",L"")));part.Insert(L"changes",JsonArray{});JsonArray operations;operations.Append(op);part.Insert(L"operations",operations);applyPart(part);
    }
   });if(d.historyRevision()!=history)++summary.transactionCount;
   }catch(...){rollback();target=beforeTarget;throw;}
  }
  if(result.GetNamedArray(L"createdLayers").Size()){
   if(!d.timeline().hasLayer(target.layerId))throw std::logic_error("Lua script target changed");
   if(d.layer().id!=target.layerId)d.selectLayer(target.layerId);if(d.frame().id!=target.frameId)d.selectFrame(target.frameId);d.commitFloatingPaste();
   auto tail=copyObject(result);tail.Remove(L"activeLayerId");tail.Remove(L"activeFrameNumber");tail.Insert(L"batches",JsonArray{});refreshScriptTarget(d,target);auto changed=applyRasterResultImpl(d,target,tail,selectCreatedPaletteColor,playback,panels,styles,notify,brushes,save,exportFile,false);summary.transactionCount+=changed.transactionCount;summary.changedPixelCount+=changed.changedPixelCount;
  }refreshScriptTarget(d,target);
  if(result.HasKey(L"activeLayerId")&&result.GetNamedValue(L"activeLayerId").ValueType()==JsonValueType::String){auto id=winrt::to_string(result.GetNamedString(L"activeLayerId"));if(d.timeline().hasLayer(id)&&id!=d.layer().id)d.selectLayer(id);}
  if(result.HasKey(L"activeFrameNumber")&&result.GetNamedValue(L"activeFrameNumber").ValueType()==JsonValueType::Number){auto n=result.GetNamedNumber(L"activeFrameNumber");const auto& frames=d.timeline().state().frames;if(n>=1&&n<=frames.size()&&std::floor(n)==n&&frames[std::size_t(n)-1].id!=d.frame().id)d.selectFrame(frames[std::size_t(n)-1].id);}refreshScriptTarget(d,target);return summary;
 }
 auto plans=planOperations(d,result.GetNamedArray(L"batches"),selectCreatedPaletteColor,target.expected,bool(playback),bool(panels),styles,bool(notify),bool(brushes),operationsOnly);std::size_t batchIndex=0;
 if(!plans.empty()&&plans.back().layerUpdateTimeline&&result.GetNamedArray(L"createdLayers").Size()!=0){const auto& layers=plans.back().layerUpdateTimeline->layers;if(std::none_of(layers.begin(),layers.end(),[&](const auto& l){return l.id==target.layerId;}))throw std::logic_error("Lua script target changed");}
 RasterSummary summary;
 for(const auto& item:result.GetNamedArray(L"batches")){
  // Legacy focusScriptTarget resets the destination before each batch.
  if(d.layer().id!=target.layerId)d.selectLayer(target.layerId);if(d.frame().id!=target.frameId)d.selectFrame(target.frameId);
  const auto wire=item.GetObject();RasterBatch batch;batch.operationsOnly=operationsOnly;batch.historyBefore=historyBefore;batch.before=target.expected;auto& plan=plans.at(batchIndex++);batch.slices=std::move(plan.slices);batch.selection=std::move(plan.selection);batch.palette=std::move(plan.palette);batch.durations=std::move(plan.durations);batch.loops=std::move(plan.loops);batch.styles=std::move(plan.styles);batch.structureDocumentChanged=plan.structureDocumentChanged;batch.layerStructureUi=plan.layerStructureUi;batch.layerUpdateTimeline=std::move(plan.layerUpdateTimeline);batch.layerUpdateGeometry=std::move(plan.layerUpdateGeometry);
  auto label=wire.GetNamedString(L"label",L"");if(label.empty())label=result.GetNamedString(L"fileName",L"");batch.label=label.empty()?U"脚本":unicode(label);
  auto next=target.expected;std::size_t count=0;
  if(wire.HasKey(L"surfaceChange")&&wire.GetNamedValue(L"surfaceChange").ValueType()!=JsonValueType::Null){
   batch.after=surface(wire.GetNamedObject(L"surfaceChange").GetNamedObject(L"after"),wireFormat(target.expected.format));next=*batch.after;
   const auto& countedBefore=batch.historyBefore?*batch.historyBefore:batch.before;
   if(next.width!=countedBefore.width||next.height!=countedBefore.height)count=std::max(next.pixels->size(),countedBefore.pixels->size());
   else for(std::size_t i=0;i<next.pixels->size();++i)count+=(*next.pixels)[i]!=(*countedBefore.pixels)[i];
  }else{
   const auto changes=wire.GetNamedArray(L"changes");batch.changes.reserve(changes.Size());std::shared_ptr<std::vector<Pixel>> values;
   for(const auto& entry:changes){const auto c=entry.GetObject();const auto i=std::size_t(c.GetNamedNumber(L"index"));const auto before=packed(c.GetNamedNumber(L"before")),after=packed(c.GetNamedNumber(L"after"));batch.changes.push_back({i,before,after});if(before!=after){if(!values)values=std::make_shared<std::vector<Pixel>>(*next.pixels);(*values)[i]=after;++count;}}
   if(values)next.pixels=values;
  }
  if(plan.synchronizedRaster){next=*plan.synchronizedRaster;batch.after=next;batch.changes.clear();}batch.synchronizedOwners=std::move(plan.synchronizedOwners);
  auto rollback=plan.brushes.empty()&&!plan.orderedBrushes?std::function<void()>{}:brushBatchRollback(d);const auto priorTarget=target;
  try{
  auto applyBatch=[&]{
  if(d.commitScriptRasterBatch(batch)){++summary.transactionCount;summary.changedPixelCount+=count+plan.celChangedPixels;target.expected=std::move(next);target.revision=d.revision();}
  if(plan.layerStructureUi)restoreLayerStructureUi(d,*plan.layerStructureUi);
  for(const auto& message:plan.notifications)notify(message);
  if(plan.clipboard)styles.write(*plan.clipboard);
  for(const auto& [panel,index]:plan.hostOrder){if(panel==3){const auto& change=plan.orderedSelections[index];auto after=change.invert?invertSelection(d.selection(),d.width(),d.height()):change.value;d.commitSelection(d.selection(),std::move(after));target.revision=d.revision();}else if(panel==2){auto request=plan.brushes[index];if(request.kind==BrushRequest::Kind::CreateFromSelection){try{if(!d.selection())request.error="需要像素选区";else{request.brush=createSelectionPatternBrush(request.source?&*request.source:nullptr,d.width(),d.height(),*d.selection());if(!request.brush)request.error="选区中没有可用笔刷像素";}}catch(const std::exception& e){request.error=e.what();}}brushes(d,request);target.revision=d.revision();}else if(panel==1)panels(d,plan.panels[index]);else{const auto& request=plan.playback[index];if(request.kind==PlaybackRequest::Kind::SetFrame)d.selectFrame(request.firstFrameId);else playback(d,request);}}if(!plan.playback.empty())target.revision=d.revision();
  if(plan.activeFrame){d.selectFrame(*plan.activeFrame);target.revision=d.revision();}
  };if(plan.orderedBrushes){const auto h=d.historyRevision(),countBefore=summary.transactionCount;orderedBrushBatch(d,batch.label,applyBatch);summary.transactionCount=countBefore+(d.historyRevision()!=h?1:0);}else applyBatch();
  }catch(...){if(rollback){rollback();target=priorTarget;}throw;}
 }
 for(const auto& item:result.GetNamedArray(L"createdLayers")){
  // Legacy refocuses the original target before each layer, so undo of each
  // creation returns there rather than the previously created layer.
  if(d.layer().id!=target.layerId)d.selectLayer(target.layerId);if(d.frame().id!=target.frameId)d.selectFrame(target.frameId);const auto wire=item.GetObject();CreatedLayer layer;
  layer.id=winrt::to_string(wire.GetNamedString(L"id"));layer.name=unicode(wire.GetNamedString(L"name"));layer.opacity=int(wire.GetNamedNumber(L"opacity"));layer.visible=wire.GetNamedBoolean(L"visible");layer.locked=wire.GetNamedBoolean(L"locked");layer.autoLinkAnimationCels=wire.GetNamedBoolean(L"autoLinkAnimationCels",false);layer.frameNumber=wire.GetNamedNumber(L"frameNumber");
  if(wire.HasKey(L"stackIndex"))layer.stackIndex=std::size_t(wire.GetNamedNumber(L"stackIndex"));
  if(wire.HasKey(L"parentGroupId")&&wire.GetNamedValue(L"parentGroupId").ValueType()==JsonValueType::String)layer.parentGroupId=winrt::to_string(wire.GetNamedString(L"parentGroupId"));
  layer.surface=surface(wire.GetNamedObject(L"surface"),wireFormat(target.expected.format));const auto count=std::count_if(layer.surface.pixels->begin(),layer.surface.pixels->end(),[&](Pixel p){return layer.surface.format==timeline::RasterFormat::Indexed?p!=0:(p>>24)!=0;});
  auto label=result.GetNamedString(L"fileName",L"");d.commitScriptCreatedLayer(layer,label.empty()?U"脚本":unicode(label));++summary.transactionCount;summary.changedPixelCount+=count;target.revision=d.revision();
 }
 // Legacy applies a final requested layer/frame after all batches. It does not
 // retarget the dialog: a later callback on a different slot must be rejected.
 if(result.HasKey(L"activeLayerId")&&result.GetNamedValue(L"activeLayerId").ValueType()==JsonValueType::String){const auto id=winrt::to_string(result.GetNamedString(L"activeLayerId"));if(d.timeline().hasLayer(id)&&d.layer().id!=id)d.selectLayer(id);}
 if(result.HasKey(L"activeFrameNumber")&&result.GetNamedValue(L"activeFrameNumber").ValueType()==JsonValueType::Number){const auto n=result.GetNamedNumber(L"activeFrameNumber");const auto& frames=d.timeline().state().frames;if(n>=1&&n<=frames.size()&&std::floor(n)==n&&d.frame().id!=frames[std::size_t(n)-1].id)d.selectFrame(frames[std::size_t(n)-1].id);}
 target.capturePreview(d);
 return summary;
}
RasterSummary applyRasterResult(Document& d,Target& target,const std::string& json,bool selectCreatedPaletteColor,const PlaybackHost& playback,const PanelHost& panels,const StyleClipboardHost& styles,const NotificationHost& notify,const BrushHost& brushes,const SaveHost& save,const ExportHost& exportFile){return applyRasterResultImpl(d,target,JsonObject::Parse(winrt::to_hstring(json)),selectCreatedPaletteColor,playback,panels,styles,notify,brushes,save,exportFile,false);}
namespace {
__declspec(noinline) WorkspaceSummary applyWorkspaceOperations(Document& initial,Target& target,const JsonObject& result,bool select,const PlaybackHost& playback,const PanelHost& panels,const StyleClipboardHost& styles,const NotificationHost& notify,const BrushHost& brushes,const SaveHost& save,const ExportHost& exportFile,const WorkspaceHost& workspace){
 if(!workspace)throw std::logic_error("Lua workspace host is not connected");
 if(hasSaveOperation(result)&&!save)throw std::logic_error("Lua save host is not connected");
 if(hasExportOperation(result)&&!exportFile)throw std::logic_error("Lua export host is not connected");
 const auto identity=initial.identity();WorkspaceSummary summary;std::map<std::uint64_t,std::size_t> positions;
 auto remember=[&](Document& d){positions.emplace(d.identity(),d.historyPosition());};remember(initial);
 auto part=[&](Document& d,Target& t,JsonObject batch,bool original){JsonObject message;for(const auto& e:result)if(e.Key()!=L"batches"&&e.Key()!=L"createdLayers"&&e.Key()!=L"createdDocuments"&&e.Key()!=L"activeLayerId"&&e.Key()!=L"activeFrameNumber")message.Insert(e.Key(),e.Value());JsonArray batches;batches.Append(batch);message.Insert(L"batches",batches);message.Insert(L"createdLayers",JsonArray{});message.Insert(L"createdDocuments",JsonArray{});
  remember(d);std::optional<SurfaceSnapshot> wireBefore;if(original&&batch.HasKey(L"surfaceChange")&&batch.GetNamedValue(L"surfaceChange").ValueType()!=JsonValueType::Null)wireBefore=surface(batch.GetNamedObject(L"surfaceChange").GetNamedObject(L"before"),wireFormat(t.expected.format));auto applied=applyRasterResultImpl(d,t,message,select,playback,panels,styles,notify,brushes,save,exportFile,!original,wireBefore);summary.changedPixelCount+=applied.changedPixelCount;
 };
 for(const auto& item:result.GetNamedArray(L"batches")){
  auto* source=workspace.focus(identity);if(!source||!source->timeline().hasLayer(target.layerId)||!source->timeline().hasFrame(target.frameId))throw std::logic_error("Lua script target changed");
  if(source->layer().id!=target.layerId)source->selectLayer(target.layerId);if(source->frame().id!=target.frameId)source->selectFrame(target.frameId);refreshScriptTarget(*source,target);
  auto rollback=brushBatchRollback(*source,workspace.find);const auto before=target;const auto wire=item.GetObject();const auto rawLabel=wire.GetNamedString(L"label",L"");const auto fileLabel=result.GetNamedString(L"fileName",L"");const auto label=rawLabel.empty()?(fileLabel.empty()?U"脚本":unicode(fileLabel)):unicode(rawLabel);
  try{orderedWorkspaceBatch(identity,workspace.find,label,[&]{
   JsonObject raster;for(const auto& e:wire)if(e.Key()!=L"operations")raster.Insert(e.Key(),e.Value());raster.Insert(L"operations",JsonArray{});JsonArray rebased;for(const auto& e:wire.GetNamedArray(L"changes")){auto c=copyObject(e.GetObject());const auto index=std::size_t(c.GetNamedNumber(L"index"));if(index>=target.expected.pixels->size())throw std::invalid_argument("Lua pixel index exceeds transformed surface");c.Insert(L"before",JsonValue::CreateNumberValue((*target.expected.pixels)[index]));rebased.Append(c);}raster.Insert(L"changes",rebased);part(*source,target,raster,true);
   if(wire.HasKey(L"operations"))for(const auto& entry:wire.GetNamedArray(L"operations")){
    const auto op=entry.GetObject();const auto path=op.GetNamedString(L"path");
    if(path==L"document.create"||path==L"document.open"||path==L"io.open"){workspace.execute(winrt::to_string(path),winrt::to_string(operationSpec(op).Stringify()));summary.documentBoundary=true;continue;}
    auto* active=workspace.current();if(!active)throw std::logic_error("Lua active document missing");Target operationTarget;operationTarget.identity=active->identity();operationTarget.documentId=active->projectId();operationTarget.layerId=active->layer().id;operationTarget.frameId=active->frame().id;refreshScriptTarget(*active,operationTarget);
    JsonObject batch;batch.Insert(L"label",JsonValue::CreateStringValue(wire.GetNamedString(L"label",L"")));batch.Insert(L"changes",JsonArray{});JsonArray ops;ops.Append(op);batch.Insert(L"operations",ops);part(*active,operationTarget,batch,false);
   }
  });}catch(...){rollback();target=before;throw;}
  if(auto* live=workspace.find(identity)){target.documentId=live->projectId();refreshScriptTarget(*live,target);}
 }
 for(const auto& [id,before]:positions)if(auto* live=workspace.find(id))summary.transactionCount+=live->historyPosition()>before?live->historyPosition()-before:0;
 return summary;
}
WorkspaceSummary applyParsedWorkspaceResult(Document& d,Target& target,const JsonObject& source,const std::function<void(Document&&)>& addSession,bool selectCreatedPaletteColor,const PlaybackHost& playback,const PanelHost& panels,const StyleClipboardHost& styles,const NotificationHost& notify,const BrushHost& brushes,const SaveHost& save,const ExportHost& exportFile,const WorkspaceHost& workspace){
 (void)validateParsedResult(target,source);if(d.active(false)||!target.matches(d))throw std::logic_error("Lua script target changed");
 auto result=copyObject(source);const auto documents=result.GetNamedArray(L"createdDocuments");
 if(documents.Size()&&!addSession)throw std::logic_error("Lua created document session adopter is not connected");
 // Build candidates before changing the source document; unsupported modes and
 // invalid native structures cannot leave earlier raster batches half-applied.
 std::vector<Document> prepared;prepared.reserve(documents.Size());std::size_t pixels=0;
 for(const auto& item:documents){const auto wire=item.GetObject();CreatedDocument value;value.name=unicode(wire.GetNamedString(L"name"));value.width=int(wire.GetNamedNumber(L"width"));value.height=int(wire.GetNamedNumber(L"height"));value.colorMode=winrt::to_string(wire.GetNamedString(L"colorMode"));
  if(!color_mode::supportedMode(value.colorMode))throw std::logic_error("Unsupported Lua created document color mode");
  for(const auto& layer:wire.GetNamedArray(L"layers")){value.layers.push_back(createdLayer(layer.GetObject(),value.colorMode=="indexed"?L"indexed":L"rgba"));for(auto p:*value.layers.back().surface.pixels)pixels+=value.colorMode=="indexed"?p!=0:(p>>24)!=0;}
  prepared.push_back(buildCreatedDocument(value));
 }
 result.Insert(L"createdDocuments",JsonArray{});
 // Legacy skips final source layer/frame selection across a document boundary.
 if(!prepared.empty()){if(result.HasKey(L"activeLayerId"))result.Remove(L"activeLayerId");if(result.HasKey(L"activeFrameNumber"))result.Remove(L"activeFrameNumber");}
 WorkspaceSummary summary;
 if(hasWorkspaceOperation(result)){
  summary=applyWorkspaceOperations(d,target,result,selectCreatedPaletteColor,playback,panels,styles,notify,brushes,save,exportFile,workspace);
  if(result.GetNamedArray(L"createdLayers").Size()){
   auto* source=workspace.focus(target.identity);if(!source)throw std::logic_error("Lua script target changed");
   if(source->layer().id!=target.layerId)source->selectLayer(target.layerId);if(source->frame().id!=target.frameId)source->selectFrame(target.frameId);refreshScriptTarget(*source,target);
   auto tail=copyObject(result);tail.Insert(L"batches",JsonArray{});tail.Remove(L"activeLayerId");tail.Remove(L"activeFrameNumber");auto applied=applyRasterResultImpl(*source,target,tail,selectCreatedPaletteColor,playback,panels,styles,notify,brushes,save,exportFile,false);summary.transactionCount+=applied.transactionCount;summary.changedPixelCount+=applied.changedPixelCount;
  }
 }else{
  // Workspace preflight already validated the complete pixel chain. The
  // local envelope only omits separately staged documents and final focus.
  const auto raster=applyRasterResultImpl(d,target,result,selectCreatedPaletteColor,playback,panels,styles,notify,brushes,save,exportFile,false,{},true);
  summary={raster.transactionCount,raster.changedPixelCount,false};
 }
 // Do not access d after adoption: adding a tab may move/destroy its wrapper.
 for(auto& document:prepared){addSession(std::move(document));++summary.transactionCount;summary.documentBoundary=true;}
 summary.changedPixelCount+=pixels;return summary;
}
}
WorkspaceSummary applyWorkspaceResult(Document& d,Target& target,const std::string& json,const std::function<void(Document&&)>& addSession,bool selectCreatedPaletteColor,const PlaybackHost& playback,const PanelHost& panels,const StyleClipboardHost& styles,const NotificationHost& notify,const BrushHost& brushes,const SaveHost& save,const ExportHost& exportFile,const WorkspaceHost& workspace){
 return applyParsedWorkspaceResult(d,target,JsonObject::Parse(winrt::to_hstring(json)),addSession,selectCreatedPaletteColor,playback,panels,styles,notify,brushes,save,exportFile,workspace);
}
RunOutcome receiveWorkspaceResult(Document& d,Target& target,const std::string& json,
 const std::function<void(Document&&)>& addSession,const std::function<void(const std::string&)>& closeSession,const std::string& failureSessionId,bool selectCreatedPaletteColor,const PlaybackHost& playback,const PanelHost& panels,const StyleClipboardHost& styles,const NotificationHost& notify,const BrushHost& brushes,const SaveHost& save,const ExportHost& exportFile,const WorkspaceHost& workspace){
 std::string cleanup=failureSessionId;
 try{
  const auto result=JsonObject::Parse(winrt::to_hstring(json));
  if(cleanup.empty()&&result.HasKey(L"sessionId")&&result.GetNamedValue(L"sessionId").ValueType()==JsonValueType::String)cleanup=winrt::to_string(result.GetNamedString(L"sessionId"));
  // Decode the outcome before any application, so a malformed response cannot
  // leave edits committed merely because its summary could not be displayed.
  RunOutcome outcome;auto& summary=outcome.summary;
  summary.fileName=winrt::to_string(result.GetNamedString(L"fileName"));summary.filePath=winrt::to_string(result.GetNamedString(L"filePath"));summary.elapsedMs=result.GetNamedNumber(L"elapsedMs");
  for(const auto& line:result.GetNamedArray(L"output"))summary.output.push_back(winrt::to_string(line.GetString()));
  const bool finished=result.GetNamedBoolean(L"finished");
  if(!finished&&result.HasKey(L"sessionId")&&result.GetNamedValue(L"sessionId").ValueType()==JsonValueType::String){
   const auto id=winrt::to_string(result.GetNamedString(L"sessionId"));
   if(!id.empty())outcome.session=ClientSession{id,summary.fileName,summary.filePath,winrt::to_string(result.GetNamedArray(L"dialogs").Stringify()),target};
  }
  const auto applied=applyParsedWorkspaceResult(d,target,result,addSession,selectCreatedPaletteColor,playback,panels,styles,notify,brushes,save,exportFile,workspace);
  if(applied.documentBoundary&&!finished)throw std::logic_error("Lua script target changed");
  summary.transactionCount=applied.transactionCount;summary.changedPixelCount=applied.changedPixelCount;
  if(outcome.session)outcome.session->target=target;
  return outcome;
 }catch(...){
  // Cleanup failures must not replace the original application error.
  if(!cleanup.empty()&&closeSession)try{closeSession(cleanup);}catch(...){}
  throw;
 }
}
}
