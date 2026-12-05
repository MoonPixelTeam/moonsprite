#include "image_import_limits.h"
#include "text_project_json.h"
#include "gradient_map_presets.h"
#include "tilemap_project_json.h"
#include "free_tile_project_json.h"
#include "project_encode.h"
#include "canvas_reference_json.h"
#include "project_raster_encode.h"
#include "layer_panel_state_json.h"
#include "cel_properties.h"
#include "project_zip_writer.h"
#include "timelapse_project_json.h"
#include "document.h"
#include "palette_layout.h"
#include "project_manifest.h"
#include "outline_settings_json.h"
#include "project_import.h"
#include "project_preview.h"
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Data.Json.h>
#include <windows.h>
#include <roapi.h>
#ifdef GetObject
#undef GetObject
#endif
#include "zlib.h"
#include <codecvt>
#include <locale>
#include <set>
#include <map>
#include <algorithm>
#include <limits>
namespace moon::project {
void writeColorOverlay(winrt::Windows::Data::Json::JsonObject& out,const std::optional<timeline::ColorOverlayStyle>& style){using namespace winrt::Windows::Data::Json;if(!style){if(out.HasKey(L"layerStyles"))out.Remove(L"layerStyles");return;}JsonObject styles;if(!style->preservedJson.empty()){const auto raw=JsonValue::Parse(winrt::to_hstring(style->preservedJson));if(raw.ValueType()==JsonValueType::Object)styles=raw.GetObject();}styles.SetNamedValue(L"enabled",JsonValue::CreateBooleanValue(style->enabled));JsonObject overlay,color;overlay.SetNamedValue(L"enabled",JsonValue::CreateBooleanValue(style->overlayEnabled));for(int i=0;i<4;++i)color.SetNamedValue(winrt::to_hstring(std::string(1,"rgba"[i])),JsonValue::CreateNumberValue((style->color>>(8*i))&255));overlay.SetNamedValue(L"color",color);styles.SetNamedValue(L"colorOverlay",overlay);JsonObject gradient;gradient.SetNamedValue(L"enabled",JsonValue::CreateBooleanValue(style->gradientEnabled));gradient.SetNamedValue(L"angle",JsonValue::CreateNumberValue(style->gradientAngle));gradient.SetNamedValue(L"dither",JsonValue::CreateStringValue(winrt::to_hstring(GradientMapPresetStore::ditherNames()[style->gradientDither])));for(auto name:{L"from",L"to"}){const auto p=std::wstring(name)==L"from"?style->gradientFrom:style->gradientTo;JsonObject color;for(int i=0;i<4;++i)color.SetNamedValue(winrt::to_hstring(std::string(1,"rgba"[i])),JsonValue::CreateNumberValue((p>>(8*i))&255));gradient.SetNamedValue(name,color);}styles.SetNamedValue(L"gradientOverlay",gradient);JsonObject stroke,strokeColor,directions;const auto& st=style->stroke;stroke.SetNamedValue(L"enabled",JsonValue::CreateBooleanValue(st.enabled));stroke.SetNamedValue(L"size",JsonValue::CreateNumberValue(st.size));stroke.SetNamedValue(L"position",JsonValue::CreateStringValue(st.position==0?L"inside":st.position==2?L"both":L"outside"));stroke.SetNamedValue(L"kernel",JsonValue::CreateStringValue(st.kernel==1?L"square":st.kernel==2?L"horizontal":st.kernel==3?L"vertical":L"round"));stroke.SetNamedValue(L"smartHue",JsonValue::CreateBooleanValue(st.smartHue));stroke.SetNamedValue(L"followOpacity",JsonValue::CreateBooleanValue(st.followOpacity));stroke.SetNamedValue(L"smartHueDarkness",JsonValue::CreateNumberValue(st.darkness));for(int i=0;i<4;++i)strokeColor.SetNamedValue(winrt::to_hstring(std::string(1,"rgba"[i])),JsonValue::CreateNumberValue((st.color>>(8*i))&255));const wchar_t* names[]{L"nw",L"n",L"ne",L"w",L"e",L"sw",L"s",L"se"};for(int i=0;i<8;++i)directions.SetNamedValue(names[i],JsonValue::CreateBooleanValue((st.directions&(1u<<i))!=0));stroke.SetNamedValue(L"color",strokeColor);stroke.SetNamedValue(L"directions",directions);styles.SetNamedValue(L"stroke",stroke);JsonObject shadow,shadowColor;const auto& sh=style->shadow;shadow.SetNamedValue(L"enabled",JsonValue::CreateBooleanValue(sh.enabled));shadow.SetNamedValue(L"offsetX",JsonValue::CreateNumberValue(sh.offsetX));shadow.SetNamedValue(L"offsetY",JsonValue::CreateNumberValue(sh.offsetY));shadow.SetNamedValue(L"blur",JsonValue::CreateNumberValue(sh.blur));shadow.SetNamedValue(L"smartShadow",JsonValue::CreateBooleanValue(sh.smart));shadow.SetNamedValue(L"smartShadowDarkness",JsonValue::CreateNumberValue(sh.darkness));for(int i=0;i<4;++i)shadowColor.SetNamedValue(winrt::to_hstring(std::string(1,"rgba"[i])),JsonValue::CreateNumberValue((sh.color>>(8*i))&255));shadow.SetNamedValue(L"color",shadowColor);styles.SetNamedValue(L"shadow",shadow);JsonObject glow,glowColor;glow.SetNamedValue(L"enabled",JsonValue::CreateBooleanValue(style->innerGlow.enabled));glow.SetNamedValue(L"size",JsonValue::CreateNumberValue(style->innerGlow.size));for(int i=0;i<4;++i)glowColor.SetNamedValue(winrt::to_hstring(std::string(1,"rgba"[i])),JsonValue::CreateNumberValue((style->innerGlow.color>>(8*i))&255));glow.SetNamedValue(L"color",glowColor);styles.SetNamedValue(L"innerGlow",glow);auto map=GradientMapPresetStore::encodeSettings(style->gradientMap);map.SetNamedValue(L"enabled",JsonValue::CreateBooleanValue(style->gradientMapEnabled));map.SetNamedValue(L"scope",JsonValue::CreateStringValue(L"layer"));styles.SetNamedValue(L"gradientMap",map);out.SetNamedValue(L"layerStyles",styles);}

namespace {
using namespace winrt::Windows::Data::Json;
struct Apartment {HRESULT status=RoInitialize(RO_INIT_MULTITHREADED);Apartment(){if(FAILED(status)&&status!=RPC_E_CHANGED_MODE)throw std::runtime_error("Cannot initialize JSON encoder; HRESULT="+std::to_string(status));}~Apartment(){if(status==S_OK)winrt::clear_factory_cache();if(SUCCEEDED(status))RoUninitialize();}};
std::string utf8(const std::u32string& s) {return std::wstring_convert<std::codecvt_utf8<char32_t>,char32_t>{}.to_bytes(s);}
std::string jsonUtf8(const winrt::hstring& serialized){
 // JSON.stringify escapes lone UTF16 surrogates. WideCharToMultiByte would
 // replace them; escape before the UTF8 conversion, allocating only if needed.
 std::wstring escaped;const wchar_t hex[]=L"0123456789abcdef";
 for(std::size_t i=0;i<serialized.size();++i){const auto c=serialized[i];
  if(c>=0xd800&&c<=0xdbff&&i+1<serialized.size()&&serialized[i+1]>=0xdc00&&serialized[i+1]<=0xdfff){if(!escaped.empty()){escaped+=c;escaped+=serialized[i+1];}++i;continue;}
  if(c>=0xd800&&c<=0xdfff){if(escaped.empty())escaped.assign(serialized.data(),i);escaped+=L"\\u";for(int shift=12;shift>=0;shift-=4)escaped+=hex[(c>>shift)&15];}
  else if(!escaped.empty())escaped+=c;
 }
 return winrt::to_string(escaped.empty()?serialized:winrt::hstring(escaped));
}
void text(JsonObject o,const wchar_t* k,const std::string& s){o.Insert(k,JsonValue::CreateStringValue(winrt::to_hstring(s)));}
void number(JsonObject o,const wchar_t* k,double n){o.Insert(k,JsonValue::CreateNumberValue(n));}
void boolean(JsonObject o,const wchar_t* k,bool v){o.Insert(k,JsonValue::CreateBooleanValue(v));}
std::string now(){SYSTEMTIME t;GetSystemTime(&t);char s[32];snprintf(s,sizeof(s),"%04u-%02u-%02uT%02u:%02u:%02u.%03uZ",t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond,t.wMilliseconds);return s;}
std::string newId(std::uint64_t identity){static const std::string process=[] {GUID guid;const auto hr=CoCreateGuid(&guid);if(FAILED(hr))throw std::runtime_error("Cannot create project ID");wchar_t s[40];StringFromGUID2(guid,s,40);return winrt::to_string(s);}();return "doc-native-"+process+"-"+std::to_string(identity);}
void put16(Bytes& b,std::uint32_t n){b.push_back(n&255);b.push_back((n>>8)&255);}
void put32(Bytes& b,std::uint32_t n){put16(b,n);put16(b,n>>16);}
void put64(Bytes& b,std::uint64_t n){put32(b,static_cast<std::uint32_t>(n));put32(b,static_cast<std::uint32_t>(n>>32));}
Bytes zipStored(const std::map<std::string,Bytes>& files,Limits limits,int compression,const std::map<std::string,int>& fileCompression={}){
  if(files.size()>limits.maxEntries)throw Error(ErrorKind::Limit,"Too many saved project resources");
  const bool zip64=files.size()>=65535;std::uint64_t size=zip64?98:22,total=0;
  for(const auto& [name,data]:files){if(name.empty()||name.size()>65535||data.size()>0xffffffff)throw Error(ErrorKind::Limit,"Saved ZIP resource too large");size+=76+name.size()*2+data.size();total+=data.size();}
  if(size>limits.archiveBytes||size>=0xffffffff||total>limits.expandedBytes)throw Error(ErrorKind::Limit,"Encoded project exceeds memory/archive budget");
  Bytes b,central;b.reserve(std::size_t(size));
  for(const auto& [name,data]:files){const auto setting=fileCompression.find(name);const int level=setting==fileCompression.end()?compression:setting->second;
    const auto offset=std::uint32_t(b.size()),length=std::uint32_t(data.size());const auto crc=std::uint32_t(crc32(0,data.empty()?Z_NULL:data.data(),length));
    Bytes compressed;
    if(level) {
      z_stream z{};if(deflateInit2(&z,level,Z_DEFLATED,-MAX_WBITS,8,Z_DEFAULT_STRATEGY)!=Z_OK)throw Error(ErrorKind::Limit,"Cannot initialize recovery compressor");
      struct DeflateGuard { z_stream* stream; ~DeflateGuard(){deflateEnd(stream);} } guard{&z};
      const auto bound=deflateBound(&z,length);
      if(bound>limits.archiveBytes || bound>std::numeric_limits<uInt>::max())throw Error(ErrorKind::Limit,"Recovery compression exceeds budget");
      compressed.resize(bound);z.next_in=const_cast<Bytef*>(data.data());z.avail_in=length;z.next_out=compressed.data();z.avail_out=static_cast<uInt>(compressed.size());
      const auto result=deflate(&z,Z_FINISH);const auto written=z.total_out;
      if(result!=Z_STREAM_END)throw Error(ErrorKind::Corrupt,"Recovery compression failed");compressed.resize(written);
    }
    const auto& payload=level?compressed:data;const auto stored=std::uint32_t(payload.size());
    if(b.size()+payload.size()+central.size()+name.size()*2+98+(zip64?76:0)>limits.archiveBytes)throw Error(ErrorKind::Limit,"Recovery archive exceeds budget");
    put32(b,0x04034b50);put16(b,20);put16(b,0x800);put16(b,level?8:0);put16(b,0);put16(b,33);put32(b,crc);put32(b,stored);put32(b,length);put16(b,std::uint32_t(name.size()));put16(b,0);b.insert(b.end(),name.begin(),name.end());b.insert(b.end(),payload.begin(),payload.end());
    put32(central,0x02014b50);put16(central,20);put16(central,20);put16(central,0x800);put16(central,level?8:0);put16(central,0);put16(central,33);put32(central,crc);put32(central,stored);put32(central,length);put16(central,std::uint32_t(name.size()));put16(central,0);put16(central,0);put16(central,0);put16(central,0);put32(central,0);put32(central,offset);central.insert(central.end(),name.begin(),name.end());
  }
  const auto offset=std::uint32_t(b.size());b.insert(b.end(),central.begin(),central.end());
  if(zip64){const auto record=std::uint64_t(b.size());put32(b,0x06064b50);put64(b,44);put16(b,45);put16(b,45);put32(b,0);put32(b,0);put64(b,files.size());put64(b,files.size());put64(b,central.size());put64(b,offset);put32(b,0x07064b50);put32(b,0);put64(b,record);put32(b,1);}
  put32(b,0x06054b50);put16(b,0);put16(b,0);put16(b,zip64?0xffff:std::uint32_t(files.size()));put16(b,zip64?0xffff:std::uint32_t(files.size()));put32(b,std::uint32_t(central.size()));put32(b,offset);put16(b,0);return b;
}
}
Bytes encodeResourceArchive(const std::map<std::string,Bytes>& files,Limits limits,int compressionLevel,const std::map<std::string,int>& fileCompression){
 if(compressionLevel<0||compressionLevel>9)throw std::invalid_argument("Invalid ZIP compression level");
 for(const auto& setting:fileCompression)if(setting.second<0||setting.second>9)throw std::invalid_argument("Invalid ZIP compression level");
 return zipStored(files,limits,compressionLevel,fileCompression);
}
static EncodedProject encodeProject(const Document& d,Limits limits,bool recovery,int compression=0){
  if(d.active())throw Error(ErrorKind::Unsupported,"Commit or cancel the active stroke before saving");
  if(!editableImageDimensions(d.width(),d.height()))
    throw Error(ErrorKind::Unsupported,"Unsupported document canvas dimensions");
  // Format encoding retains independent RGBA/indexed owners. This does not admit
  // sparse external editing. Formal save separately validates reopen admission.
  std::uint64_t rasterBytes=0;
  for(const auto& item:d.timeline().state().cels){
    const auto resolved=d.timeline().resolveSurface(item.id);
    if(!resolved.source || !resolved.surface)
      throw Error(ErrorKind::Unsupported,"Missing owned frame raster");
    const auto& surface=*resolved.surface;
    if(surface.width<1 || surface.height<1)
      throw Error(ErrorKind::Corrupt,"Invalid frame raster dimensions");
    const auto count=std::uint64_t(surface.width)*std::uint64_t(surface.height);
    if(count>std::numeric_limits<std::size_t>::max()/sizeof(Pixel) || count!=surface.pixels.size())
      throw Error(ErrorKind::Corrupt,"Frame raster pixel count mismatch");
    if(count>std::numeric_limits<std::uint32_t>::max()/sizeof(Pixel))
      throw Error(ErrorKind::Limit,"Frame raster exceeds ZIP resource size");
    // The container writes a raster fallback for every linked slot.
    if(rasterBytes>limits.expandedBytes || count>(limits.expandedBytes-rasterBytes)/sizeof(Pixel))
      throw Error(ErrorKind::Limit,"Document exceeds encode pixel budget");
    rasterBytes+=count*sizeof(Pixel);
  }
  const auto& l=d.layer();const auto& f=d.frame();
  std::optional<ReadManifest> source;
  if(d.sourceArchive()){source=readProjectManifest(d.sourceArchive(),limits);(void)prepareEditableImport(*source);if(source->id!=d.projectId())throw Error(ErrorKind::Unsupported,"Imported identities changed outside supported commands");}
  Apartment apartment;
  try{
    JsonObject root,doc,layer,frame,cel,animation;std::map<std::string,Bytes> files;
    if(source){root=JsonObject::Parse(winrt::to_hstring(source->manifestUtf8));doc=root.GetNamedObject(L"document");layer=doc.GetNamedArray(L"layers").GetObjectAt(0);animation=doc.GetNamedObject(L"animation");frame=JsonObject{};cel=JsonObject{};
      Archive original(d.sourceArchive(),limits);for(const auto& [name,entry]:original.entries())if(name!="manifest.json" && (!recovery || name!="preview.png"))files.emplace(name,original.read(name,limits.expandedBytes));
    }else{
      number(root,L"schemaVersion",21);text(root,L"app","MoonSprite");root.Insert(L"document",doc);number(doc,L"schemaVersion",21);text(doc,L"createdAt",now());text(doc,L"colorMode","rgba");text(doc,L"pixelFormat","rgba32");
      for(const auto key:{L"groups",L"customBrushes",L"referenceImages",L"canvasReferences",L"tilesets",L"slices"})doc.Insert(key,JsonArray());
      JsonArray layers;layers.Append(layer);doc.Insert(L"layers",layers);JsonArray frames;frames.Append(frame);animation.Insert(L"frames",frames);JsonArray cels;cels.Append(cel);animation.Insert(L"cels",cels);doc.Insert(L"animation",animation);
      boolean(animation,L"loop",true);for(const auto key:{L"layerMasks",L"groupMasks"})animation.Insert(key,JsonArray());
      text(layer,L"blendMode","normal");layer.Insert(L"groupId",JsonValue::CreateNullValue());
    }
    text(doc,L"colorMode",std::string(color_mode::name(d.colorMode())));text(doc,L"pixelFormat",std::string(color_mode::name(d.pixelFormat())));
    const auto id=d.projectId().empty()?newId(d.identity()):d.projectId();text(doc,L"id",id);text(doc,L"name",utf8(d.name()));number(doc,L"width",d.width());number(doc,L"height",d.height());text(doc,L"createdAt",d.projectInformation().createdAt);text(doc,L"updatedAt",d.projectInformation().updatedAt);text(doc,L"activeLayerId",l.id);text(animation,L"activeFrameId",f.id);
      JsonArray sections;for(const auto& section:d.timeline().state().loopSections){JsonObject o;text(o,L"id",section.id);text(o,L"name",utf8(section.name));text(o,L"startFrameId",section.startFrameId);text(o,L"endFrameId",section.endFrameId);text(o,L"direction",section.direction);o.Insert(L"repeatCount",section.repeatCount?JsonValue::CreateNumberValue(*section.repeatCount):JsonValue::CreateNullValue());sections.Append(o);}animation.Insert(L"loopSections",sections);
    {const auto& information=d.projectInformation();JsonObject statistics;number(statistics,L"strokeCount",double(information.strokeCount));number(statistics,L"operationCount",double(information.operationCount));number(statistics,L"drawingTimeMs",double(information.drawingTimeMs));doc.Insert(L"statistics",statistics);}
    doc.Insert(L"layerPanelState",paneljson::encode(d.layerPanelState()));
    // Parse preserved metadata once. Looking up each cel by scanning the old
    // WinRT array makes a normal resave quadratic in animation size.
    std::map<std::string,JsonObject> oldLayers,oldCels;
    if(source){
      for(const auto& value:doc.GetNamedArray(L"layers")){auto object=value.GetObject();oldLayers.emplace(textjson::str(object,L"id"),object);}
      for(const auto& value:animation.GetNamedArray(L"cels")){if(value.ValueType()!=JsonValueType::Object)continue;auto object=value.GetObject();oldCels.emplace(textjson::str(object,L"id"),object);}
    }
    std::map<std::pair<const void*,timeline::RasterFormat>,std::string> linkedFiles;
    JsonArray savedLayers,savedCels,savedFrames,savedGroups;
    // Legacy encodeProject ensures the animation document, normalizing linked
    // display colors in decoded layer order. Apply to output without editing d.
    std::map<std::string,std::optional<Pixel>> linkedColors;
    for(auto it=d.timeline().state().layers.rbegin();it!=d.timeline().state().layers.rend();++it)if(!it->linkedContentId.empty()){auto [entry,created]=linkedColors.emplace(it->linkedContentId,std::nullopt);if(!entry->second&&it->displayColor)entry->second=it->displayColor;}


    for(const auto& group:d.timeline().state().groups){JsonObject out;text(out,L"id",group.id);text(out,L"name",utf8(group.name));if(group.parentGroupId||group.parentGroupIdPresent)out.Insert(L"parentGroupId",group.parentGroupId?JsonValue::CreateStringValue(winrt::to_hstring(*group.parentGroupId)):JsonValue::CreateNullValue());boolean(out,L"visible",group.visible);boolean(out,L"locked",group.locked);number(out,L"opacity",group.opacity);text(out,L"blendMode",group.blendMode);if(group.cumulativeBlend)boolean(out,L"cumulativeBlend",true);if(group.clippingMask)boolean(out,L"clippingMask",true);if(group.panelOrder)number(out,L"panelOrder",*group.panelOrder);if(!group.description.empty())text(out,L"description",utf8(group.description));if(group.displayColor){auto c=*group.displayColor;JsonObject color;number(color,L"r",c&255);number(color,L"g",(c>>8)&255);number(color,L"b",(c>>16)&255);number(color,L"a",c>>24);out.Insert(L"displayColor",color);}writeColorOverlay(out,group.layerStyles);savedGroups.Append(out);}doc.Insert(L"groups",savedGroups);
    boolean(animation,L"loop",d.animationLoop());
    for(const auto& current:d.timeline().state().frames){JsonObject out; text(out,L"id",current.id);number(out,L"duration",current.duration);if(current.disabled)boolean(out,L"disabled",true);savedFrames.Append(out);}
    for(auto it=d.timeline().state().layers.rbegin();it!=d.timeline().state().layers.rend();++it) {
      const auto& item=*it;JsonObject outLayer;
      if(const auto old=oldLayers.find(item.id);old!=oldLayers.end())outLayer=old->second;
      if(item.kind=="free-tile"&&item.freeTiles)freejson::encodeLayer(outLayer,*item.freeTiles);else for(auto key:{L"freeTileSetId",L"freeTileTilesetId",L"freeTileSources"})outLayer.Remove(key);
      if(item.background){JsonObject settings; text(settings,L"mode",item.background->mode);if(item.background->mode=="preset")text(settings,L"pattern",item.background->pattern);else if(item.background->repeatWidth>0){number(settings,L"repeatWidth",item.background->repeatWidth);number(settings,L"repeatHeight",item.background->repeatHeight);}outLayer.Insert(L"background",settings);}else outLayer.Remove(L"background");if(item.linkedContentId.empty())outLayer.Remove(L"linkedContentId");else text(outLayer,L"linkedContentId",item.linkedContentId);if(item.kind.empty())outLayer.Remove(L"kind");else text(outLayer,L"kind",item.kind);if(item.kind=="adjustment"){JsonObject a;a.Insert(L"kind",JsonValue::CreateStringValue(L"gradient-map"));a.Insert(L"enabled",JsonValue::CreateBooleanValue(!item.adjustment||item.adjustment->enabled));a.Insert(L"gradientMap",GradientMapPresetStore::encodeSettings(item.adjustment?item.adjustment->gradientMap:GradientMapSettings{}));outLayer.Insert(L"adjustment",a);outLayer.Remove(L"layerStyles");}else {outLayer.Remove(L"adjustment");writeColorOverlay(outLayer,item.layerStyles);}if(item.kind=="tilemap")text(outLayer,L"tilemapTilesetId",item.tilemapTilesetId);else outLayer.Remove(L"tilemapTilesetId");text(outLayer,L"id",item.id);text(outLayer,L"name",utf8(item.name));text(outLayer,L"blendMode",item.blendMode);if(item.clippingMask)boolean(outLayer,L"clippingMask",true);else outLayer.Remove(L"clippingMask");outLayer.Insert(L"groupId",item.groupId?JsonValue::CreateStringValue(winrt::to_hstring(*item.groupId)):JsonValue::CreateNullValue());boolean(outLayer,L"visible",item.visible);boolean(outLayer,L"locked",item.locked);number(outLayer,L"opacity",item.opacity);if(item.autoLinkAnimationCels)boolean(outLayer,L"autoLinkAnimationCels",true);else outLayer.Remove(L"autoLinkAnimationCels");
      for(const auto& current:d.timeline().state().frames) {
        const auto* slot=d.timeline().findCel(item.id,current.id);if(!slot)continue; // Preserve absent slots.
        const auto resolution=d.timeline().resolveSurface(slot->id);const auto* owned=resolution.source;
        if(!owned || !owned->surface)throw Error(ErrorKind::Unsupported,"Missing owned frame raster");
        const auto& surface=*owned->surface;
        JsonObject outCel;if(const auto old=oldCels.find(slot->id);old!=oldCels.end())outCel=old->second;
        if(owned->freeTiles&&!slot->linkedCelId)outCel.Insert(L"freeTiles",freejson::encodeCel(*owned->freeTiles));else outCel.Remove(L"freeTiles");
        outCel.Remove(L"mask"); // Canonical independent slots supersede inline metadata.
        if(owned->tilemap&&!slot->linkedCelId)outCel.Insert(L"tilemap",tilejson::encode(*owned->tilemap));else outCel.Remove(L"tilemap");if(owned->text)outCel.Insert(L"text",encodeTextCel(*owned->text));else outCel.Remove(L"text");text(outCel,L"id",slot->id);text(outCel,L"layerId",item.id);text(outCel,L"frameId",current.id);text(outCel,L"format",surface.format==timeline::RasterFormat::Indexed?"indexed":"rgba");number(outCel,L"opacity",owned->opacity.value_or(item.opacity));if(owned->zIndex)number(outCel,L"zIndex",normalizeCelZIndex(owned->zIndex));else outCel.Remove(L"zIndex");
        if(slot->linkedCelId)text(outCel,L"linkedCelId",*slot->linkedCelId);else outCel.Remove(L"linkedCelId");
        const auto format=surface.format==timeline::RasterFormat::Indexed?RasterFormat::Indexed:RasterFormat::Rgba;
        const auto encoded=encodeRaster(surface.pixels.data(),surface.pixels.size(),format,surface.width,surface.height,limits.expandedBytes);auto file="cels/"+slot->id+(format==RasterFormat::Indexed?".idx32":".rgba")+(encoded.encoding=="raw"?"":".tiles");if(!item.linkedContentId.empty()){auto hit=linkedFiles.emplace(std::make_pair(surface.pixels.identity(),surface.format),file);file=hit.first->second;}
        number(outCel,L"width",surface.width);number(outCel,L"height",surface.height);number(outCel,L"offsetX",surface.offsetX);number(outCel,L"offsetY",surface.offsetY);text(outCel,L"dataFile",file);text(outCel,L"dataEncoding",encoded.encoding);files[file]=encoded.data;savedCels.Append(outCel);
        if(current.id==f.id)for(const auto key:{L"width",L"height",L"offsetX",L"offsetY",L"dataFile",L"dataEncoding"})outLayer.Insert(key,outCel.GetNamedValue(key));
      }
      if(!d.timeline().findCel(item.id,f.id)){
        // Legacy clearLayerSurface retains geometry and clears display storage.
        // Encode its empty fallback without allocating an animation cel.
        const auto g=d.displayedLayerGeometry(item.id);
        const auto count=std::uint64_t(g[0])*std::uint64_t(g[1]);
        if(rasterBytes>limits.expandedBytes||count>(limits.expandedBytes-rasterBytes)/sizeof(Pixel))throw Error(ErrorKind::Limit,"Layer display exceeds encode pixel budget");
        rasterBytes+=count*sizeof(Pixel);
        // Missing slots use legacy runtime sparse storage even when raw would
        // be smaller (encodeRuntimeRasterData has no raw-size fallback).
        const auto format=d.colorMode()==color_mode::Mode::Indexed?RasterFormat::Indexed:RasterFormat::Rgba;
        auto encoded=encodeEmptyRuntimeRaster(format,g[0],g[1]);
        const auto file="layers/"+item.id+(format==RasterFormat::Indexed?".idx32.tiles":".rgba.tiles");
        number(outLayer,L"width",g[0]);number(outLayer,L"height",g[1]);number(outLayer,L"offsetX",g[2]);number(outLayer,L"offsetY",g[3]);text(outLayer,L"dataFile",file);text(outLayer,L"dataEncoding","sparse-tiles-v1");files[file]=std::move(encoded.data);
      }
      const auto savedDisplayColor=item.linkedContentId.empty()?item.displayColor:linkedColors.at(item.linkedContentId);if(savedDisplayColor){auto c=*savedDisplayColor;JsonObject color;number(color,L"r",c&255);number(color,L"g",(c>>8)&255);number(color,L"b",(c>>16)&255);number(color,L"a",c>>24);outLayer.Insert(L"displayColor",color);}else if(outLayer.HasKey(L"displayColor"))outLayer.Remove(L"displayColor");if(!item.description.empty())text(outLayer,L"description",utf8(item.description));else if(outLayer.HasKey(L"description"))outLayer.Remove(L"description");
      savedLayers.Append(outLayer);
    }
    JsonArray savedTilesets;for(const auto& t:d.timeline().state().tilesets){tilejson::validate(t);JsonObject o;tilejson::text(o,L"id",t.id);tilejson::text(o,L"name",utf8(t.name));tilejson::number(o,L"tileWidth",t.tileWidth);tilejson::number(o,L"tileHeight",t.tileHeight);tilejson::number(o,L"columns",t.columns);tilejson::number(o,L"rows",t.rows);JsonArray ids,slots;for(auto& id:t.tileIds)ids.Append(JsonValue::CreateStringValue(winrt::to_hstring(id)));for(auto& id:tiles::compactSlots(t))slots.Append(id?JsonValue::CreateStringValue(winrt::to_hstring(*id)):JsonValue::CreateNullValue());o.Insert(L"tileIds",ids);o.Insert(L"tileSlots",slots);const auto path="tilesets/"+t.id+".rgba";tilejson::text(o,L"dataFile",path);Bytes bytes;bytes.reserve(t.pixels.size()*4);for(auto p:t.pixels)put32(bytes,p);files[path]=std::move(bytes);savedTilesets.Append(o);}doc.Insert(L"tilesets",savedTilesets);
    JsonArray layerMasks,groupMasks;for(const auto& slot:d.timeline().state().masks){const auto& m=slot.mask;JsonObject entry,mask;text(entry,slot.group?L"groupId":L"layerId",slot.ownerId);text(entry,L"frameId",slot.frameId);text(mask,L"id",m.id);if(!m.linkedMaskId.empty())text(mask,L"linkedMaskId",m.linkedMaskId);if(m.locked)boolean(mask,L"locked",true);if(m.autoLinkAnimationCels)boolean(mask,L"autoLinkAnimationCels",true);const auto& r=m.surface;number(mask,L"width",r.width);number(mask,L"height",r.height);number(mask,L"offsetX",r.offsetX);number(mask,L"offsetY",r.offsetY);auto file="masks/"+m.id+".rgba";text(mask,L"dataFile",file);Bytes payload;payload.reserve(r.pixels.size()*4);for(auto p:r.pixels)put32(payload,p);files[file]=std::move(payload);entry.Insert(L"mask",mask);(slot.group?groupMasks:layerMasks).Append(entry);}animation.Insert(L"layerMasks",layerMasks);animation.Insert(L"groupMasks",groupMasks);
    // History scalar/pixel paths index the live animation.cels array. Keep its
    // order across checkpoints instead of grouping slots by layer and frame.
    std::map<std::string,JsonObject> celsById;for(const auto& value:savedCels){const auto cel=value.GetObject();celsById.emplace(winrt::to_string(cel.GetNamedString(L"id")),cel);}
    savedCels.Clear();for(const auto& cel:d.timeline().state().cels)savedCels.Append(celsById.at(cel.id));
    doc.Insert(L"layers",savedLayers);animation.Insert(L"cels",savedCels);animation.Insert(L"frames",savedFrames);
    // Legacy encodePixels emits the current resource plan. An edited small cel
    // may change from sparse to raw (or back); carrying its previous payload
    // forward leaves an unreferenced archive entry and fails import admission.
    // Prune only known original raster resources absent from the new plan.
    if(source){
      std::set<std::string> retained;
      const auto sourceDocument=JsonObject::Parse(winrt::to_hstring(source->manifestUtf8)).GetNamedObject(L"document");
      for(const auto& value:savedLayers)retained.insert(winrt::to_string(value.GetObject().GetNamedString(L"dataFile")));
      for(const auto& value:savedCels)retained.insert(winrt::to_string(value.GetObject().GetNamedString(L"dataFile")));
      for(const auto& set:d.timeline().state().tilesets)retained.insert("tilesets/"+set.id+".rgba");
      for(const auto& old:sourceDocument.GetNamedArray(L"tilesets",JsonArray{})){const auto file=winrt::to_string(old.GetObject().GetNamedString(L"dataFile"));if(!retained.count(file))files.erase(file);}
      for(const auto& m:d.timeline().state().masks)retained.insert("masks/"+m.mask.id+".rgba");

      for(const auto& resource:d.projectBrushes()){retained.insert(resource.metadata.dataFile);retained.insert(resource.metadata.colorsFile);}
      for(const auto& image:d.referenceImages())retained.insert("references/"+image.id+".rgba");
      // Active-frame projection may replace a layer DTO surface. Retire the
      // original registered fallback path using the same rule as dropped Cels.
      for(const auto& old:sourceDocument.GetNamedArray(L"layers")){if(old.ValueType()!=JsonValueType::Object)continue;const auto file=textjson::str(old.GetObject(),L"dataFile");if(!file.empty()&&!retained.count(file))files.erase(file);}
      for(const auto& file:source->maskDataFiles)if(!retained.count(file))files.erase(file);
      for(const auto& m:source->masks)if(m.surface&&!retained.count(m.surface->dataFile))files.erase(m.surface->dataFile);
      for(const auto& layer:source->layers)if(layer.surface && !retained.count(layer.surface->dataFile))files.erase(layer.surface->dataFile);
      for(const auto& cel:source->cels)if(cel.surface && !retained.count(cel.surface->dataFile))files.erase(cel.surface->dataFile);
      // Dropped Cels have no DTO surface, but their recognized original path
      // must also leave the new resource plan. Never prune retained/shared data.
      for(const auto& old:sourceDocument.GetNamedObject(L"animation").GetNamedArray(L"cels")){if(old.ValueType()!=JsonValueType::Object)continue;const auto file=textjson::str(old.GetObject(),L"dataFile");if(!file.empty()&&!retained.count(file))files.erase(file);}
    }

    if(d.outlineSettings())doc.Insert(L"outlineSettings",encodeOutlineSettings(*d.outlineSettings()));else if(doc.HasKey(L"outlineSettings"))doc.Remove(L"outlineSettings");
    JsonObject display;if(doc.HasKey(L"displaySettings"))display=doc.GetNamedObject(L"displaySettings");JsonObject center;number(center,L"x",d.storedSymmetryCenter().x);number(center,L"y",d.storedSymmetryCenter().y);display.Insert(L"symmetryCenter",center);display.Insert(L"showPixelGrid",JsonValue::CreateBooleanValue(d.showPixelGrid()));display.Insert(L"showGrid",JsonValue::CreateBooleanValue(d.showCustomGrid()));JsonObject grid;const auto settings=d.customGrid();number(grid,L"x",settings.x);number(grid,L"y",settings.y);number(grid,L"width",settings.width);number(grid,L"height",settings.height);display.Insert(L"grid",grid);doc.Insert(L"displaySettings",display);
    JsonArray brushes;
    for(const auto& resource:d.projectBrushes()){
      JsonObject item;if(source&&doc.HasKey(L"customBrushes"))for(const auto& old:doc.GetNamedArray(L"customBrushes")){auto object=old.GetObject();if(winrt::to_string(object.GetNamedString(L"id"))==resource.metadata.id){item=object;break;}}
      const auto& metadata=resource.metadata;text(item,L"id",metadata.id);text(item,L"name",metadata.name);number(item,L"width",resource.brush.width);number(item,L"height",resource.brush.height);text(item,L"dataFile",metadata.dataFile);
      if(!metadata.colorsFile.empty())text(item,L"colorsFile",metadata.colorsFile);if(metadata.sourceX)number(item,L"sourceX",*metadata.sourceX);if(metadata.sourceY)number(item,L"sourceY",*metadata.sourceY);
      for(const auto& entry:encodeProjectBrushResource(resource))files[entry.first]=entry.second;brushes.Append(item);
    }
    doc.Insert(L"customBrushes",brushes);

    JsonArray references;std::set<std::string> liveReferenceFiles;
    for(const auto& image:d.referenceImages()){validateReferenceImage(image);JsonObject item;text(item,L"id",image.id);number(item,L"width",image.width);number(item,L"height",image.height);const auto file="references/"+image.id+".rgba";text(item,L"dataFile",file);references.Append(item);Bytes bytes;bytes.reserve(image.pixels->size()*4);for(auto pixel:*image.pixels)put32(bytes,pixel);files[file]=std::move(bytes);liveReferenceFiles.insert(file);}doc.Insert(L"referenceImages",references);
    JsonArray canvasReferences;std::set<std::string> liveCanvasFiles;validateCanvasReferences(d.canvasReferences());
    for(const auto& reference:d.canvasReferences()){auto item=referencejson::metadata(reference);const auto file="references/canvas/"+reference.id+".dataurl";text(item,L"dataFile",file);files[file]=Bytes(reference.src->begin(),reference.src->end());liveCanvasFiles.insert(file);canvasReferences.Append(item);}doc.Insert(L"canvasReferences",canvasReferences);
    if(source)for(const auto& old:source->canvasReferences){const auto file="references/canvas/"+old.id+".dataurl";if(!liveCanvasFiles.count(file))files.erase(file);}
    JsonArray slices;for(const auto& slice:d.slices()){JsonObject item;text(item,L"id",slice.id);text(item,L"name",utf8(slice.name));number(item,L"x",slice.rect.x);number(item,L"y",slice.rect.y);number(item,L"width",slice.rect.width);number(item,L"height",slice.rect.height);slices.Append(item);}doc.Insert(L"slices",slices);
    if(source)for(const auto& old:source->referenceImages){const auto file="references/"+old.id+".rgba";if(!liveReferenceFiles.count(file))files.erase(file);}

    // Remove only archive payloads belonging to explicitly deleted brush resources,
    // preserving shared raster/live brush resources and all unrelated original files.
    if(source){std::set<std::string> retained;for(const auto& resource:d.projectBrushes()){retained.insert(resource.metadata.dataFile);retained.insert(resource.metadata.colorsFile);}for(const auto& layer:source->layers)if(layer.surface)retained.insert(layer.surface->dataFile);for(const auto& cel:source->cels)if(cel.surface)retained.insert(cel.surface->dataFile);for(const auto& resource:source->customBrushes)if(std::none_of(d.projectBrushes().begin(),d.projectBrushes().end(),[&](const auto& current){return current.metadata.id==resource.metadata.id;})){if(!retained.count(resource.metadata.dataFile))files.erase(resource.metadata.dataFile);if(!retained.count(resource.metadata.colorsFile))files.erase(resource.metadata.colorsFile);}}
    if(d.palette().columns<1||d.palette().columns>256||d.palette().nextId<1)throw Error(ErrorKind::Corrupt,"Invalid save palette columns or cursor");
    // Legacy nonarray palette decodes to []. Index surviving source entries
    // once; do not rescan all old entries for every swatch on a large save.
    std::map<int,JsonObject> originalPalette;if(source){const auto original=doc.TryLookup(L"palette");if(original&&original.ValueType()==JsonValueType::Array)for(const auto& old:original.GetArray()){const auto o=old.GetObject();originalPalette.emplace(int(o.GetNamedNumber(L"id")),o);}}
    JsonArray palette,order,slots;std::set<int> ids;
    for(const auto& entry:d.palette().entries){if(entry.id<0||!ids.insert(entry.id).second||entry.id>=d.palette().nextId)throw Error(ErrorKind::Corrupt,"Invalid save palette ID");JsonObject item,color;
      // Preserve original palette-entry metadata where present.
      if(const auto original=originalPalette.find(entry.id);original!=originalPalette.end())item=original->second;
      number(item,L"id",entry.id);text(item,L"name",utf8(entry.name));int shift=0;for(const auto key:{L"r",L"g",L"b",L"a"}){number(color,key,(entry.color>>shift)&255);shift+=8;}item.Insert(L"color",color);palette.Append(item);
    }
    const auto rawOrder=d.palette().order();for(int id:rawOrder)order.Append(JsonValue::CreateNumberValue(id));
    for(int slot:normalizePaletteSlots(d.palette().entries,rawOrder,d.palette().slots,d.palette().columns)){if(slot!=EmptyPaletteSlot)slots.Append(JsonValue::CreateNumberValue(slot));else slots.Append(JsonValue::CreateNullValue());}
    number(doc,L"paletteColumns",d.palette().columns);doc.Insert(L"palette",palette);doc.Insert(L"paletteOrder",order);doc.Insert(L"paletteSlots",slots);number(doc,L"nextColorId",d.palette().nextId);
    if(source)for(auto it=files.begin();it!=files.end();){const auto& name=it->first;if(name.rfind("timelapse/",0)==0&&name.size()>14&&name.substr(name.size()-4)==".png")it=files.erase(it);else ++it;}
    doc.Insert(L"timelapse",timelapsejson::encode(d.timelapseSettings(),files));
    if(!recovery) files["preview.png"]=encodeProjectPreview(d);
    const auto json=jsonUtf8(root.Stringify());if(json.size()>limits.manifestBytes)throw Error(ErrorKind::Limit,"Encoded manifest exceeds budget");files["manifest.json"]=Bytes(json.begin(),json.end());
    // Legacy encodeSnapshot uses default level6 with already-compressed
    // recording PNG entries stored. Existing save/recovery policies stay intact.
    std::map<std::string,int> fileCompression;
    if(compression==6)for(const auto& [name,data]:files){auto lower=name;for(auto& c:lower)if(c>='A'&&c<='Z')c+=32;if(lower.rfind("timelapse/",0)==0&&lower.size()>=4&&lower.substr(lower.size()-4)==".png")fileCompression.emplace(name,0);}
    return {std::make_shared<const Bytes>(zipStored(files,limits,compression,fileCompression)),id};
  }catch(const winrt::hresult_error& e){throw Error(e.code().value==E_OUTOFMEMORY?ErrorKind::Limit:ErrorKind::Corrupt,"Project JSON encoding failed; HRESULT="+std::to_string(e.code().value)+": "+winrt::to_string(e.message()));}
}
EncodedProject encodeEditableProject(const Document& d,Limits limits){return encodeProject(d,limits,false);}
EncodedProject encodeRecoveryProject(const Document& d,Limits limits){return encodeProject(d,limits,true,1);}
EncodedProject encodeHistoryProject(const Document& d,Limits limits){return encodeProject(d,limits,true,6);}

}
