#include "mouse_motion_history.h"
#include "solid_brush_ink.h"
#include "stroke_coverage_cache.h"
#include "brush_pixel_orbit.h"
#include "floating_transform_cells.h"
#include "symmetry_content_translation.h"
#include "canvas_renderer.h"
#include "layer_style_sampler.h"
#include "canvas_feedback_composite.h"
#include "eyedropper_model.h"
#include "cel_thumbnail.h"
#include "layer_compositor.h"
#include "os/skia/skia_surface.h"
#include "ui/paint.h"
#include "os/sampling.h"
#include <algorithm>
#include <chrono>
#include <iostream>
#include <cstring>
#include <stdexcept>

using namespace moon;
using Clock=std::chrono::steady_clock;
static void require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
static Document fixture(int size,int layers,int frames){
  timeline::State state;
  for(int l=0;l<layers;++l)state.layers.push_back({"L"+std::to_string(l),U"Layer"});
  for(int f=0;f<frames;++f)state.frames.push_back({"F"+std::to_string(f),100});
  for(const auto& l:state.layers)for(const auto& f:state.frames){
    timeline::Cel c;c.id=l.id+f.id;c.layerId=l.id;c.frameId=f.id;
    timeline::Surface s;s.width=s.height=size;s.pixels.resize(std::size_t(size)*size);
    for(std::size_t i=0;i<s.pixels.size();++i)s.pixels[i]=(Pixel(i%256)<<24)|Pixel((i*7919)&0xffffff);
    c.surface=std::move(s);state.cels.push_back(std::move(c));
  }
  return Document::fromImported(size,size,std::move(state),{},"benchmark",U"Benchmark",std::make_shared<const std::vector<std::uint8_t>>());
}
namespace moon {struct RasterHistoryFixture {
 static void shadow(Document& d,int dx,int dy){auto state=d.timeline_.state();timeline::ColorOverlayStyle style;style.shadow.enabled=true;style.shadow.offsetX=dx;style.shadow.offsetY=dy;style.shadow.blur=1;state.layers.front().layerStyles=style;d.timeline_=timeline::Timeline(std::move(state));}
 static void nestedShadow(Document& d){auto state=d.timeline_.state();timeline::ColorOverlayStyle style;style.shadow.enabled=true;style.shadow.offsetX=3;style.shadow.offsetY=2;style.shadow.blur=1;timeline::Group outer;outer.id="outer-shadow";outer.name=U"Outer";outer.layerStyles=style;timeline::Group inner;inner.id="inner-shadow";inner.name=U"Inner";inner.parentGroupId=outer.id;inner.layerStyles=style;state.layers.front().groupId=inner.id;state.groups={outer,inner};d.timeline_=timeline::Timeline(std::move(state));}
 static void clipboardStack(Document& d,int mode){auto state=d.timeline_.state();auto& l=state.layers.front();l.opacity=.57;if(mode==1)l.blendMode="multiply";for(auto& c:state.cels)if(c.layerId==l.id)c.opacity=l.opacity;d.timeline_=timeline::Timeline(std::move(state));if(mode==2)d.selectLayer(d.timeline_.state().layers.back().id);}
 static void effects(Document& d,int mode){auto state=d.timeline_.state();auto& l=state.layers.front();l.opacity=.63;
  if(mode>=1){timeline::Group group;group.id="preview-group";group.name=U"Preview";group.opacity=.71;state.groups.push_back(group);l.groupId=group.id;}
  if(mode>=2){timeline::MaskSlot m;m.ownerId=l.id;m.frameId=state.frames.front().id;m.mask.id="preview-mask";m.mask.surface.width=m.mask.surface.height=8;m.mask.surface.pixels.resize(64,0xff808080);state.masks.push_back(std::move(m));}
  if(mode>=3){timeline::ColorOverlayStyle style;style.overlayEnabled=true;style.color=0x8066bb22;l.layerStyles=style;}
  if(mode>=4){timeline::ColorOverlayStyle style;style.gradientEnabled=true;style.gradientFrom=0xff0000ff;style.gradientTo=0xffff0000;state.groups.front().layerStyles=style;}
  if(mode>=5){auto& style=*state.groups.front().layerStyles;style.stroke.enabled=true;style.stroke.size=1;style.stroke.color=0xff00ff00;style.shadow.enabled=true;style.shadow.offsetX=1;style.shadow.offsetY=1;}
  d.timeline_=timeline::Timeline(std::move(state));}
 static void emptyActiveSlot(Document& d){auto state=d.timeline_.state();const auto layer=d.layer().id,frame=d.frame().id;state.cels.erase(std::remove_if(state.cels.begin(),state.cels.end(),[&](const auto& c){return c.layerId==layer&&c.frameId==frame;}),state.cels.end());d.timeline_=timeline::Timeline(std::move(state));}
};}
static void absentStrokeRenderOracle(){
 for(int layers:{1,2})for(bool onion:{false,true}){
  auto doc=fixture(8,layers,onion?2:1);RasterHistoryFixture::emptyActiveSlot(doc);CanvasRenderer renderer;OnionSkinSettings settings;settings.enabled=onion;renderer.setOnionSkin(settings,false);
  auto displayed=[&](){renderer.sync(doc);auto output=os::instance()->makeRgbaSurface(8,8);ui::Graphics graphics(output);renderer.draw(graphics,{0,0,8,8},1,gfx::rgba(0,0,0),gfx::rgba(0,0,0));return output->getPixel(2,3);};
  const auto before=displayed();doc.beginStroke({2,3},0xff123456);renderer.noteChange(doc);require(displayed()==gfx::rgba(0x56,0x34,0x12),"Absent-slot stroke invisible on canvas");require(!doc.timeline().findCel(doc.layer().id,doc.frame().id),"Rendering created a Cel");doc.cancelStroke();renderer.noteChange(doc);require(displayed()==before,"Absent-slot cancel retained preview");
  doc.beginStroke({2,3},0xff123456);renderer.noteChange(doc);displayed();require(doc.commitStroke(),"Absent render commit failed");require(displayed()==gfx::rgba(0x56,0x34,0x12),"Committed absent stroke changed display");doc.undo();renderer.noteChange(doc);require(displayed()==before,"Absent render undo mismatch");doc.redo();renderer.noteChange(doc);require(displayed()==gfx::rgba(0x56,0x34,0x12),"Absent render redo mismatch");
 }
}
static void absentEffectRenderOracle(){
 for(int size:{8,192})for(int mode=0;mode<6;++mode)for(bool onion:{false,true}){
  auto doc=fixture(size,2,onion?2:1);
  RasterHistoryFixture::effects(doc,mode);
  RasterHistoryFixture::emptyActiveSlot(doc);
  CanvasRenderer renderer;
  OnionSkinSettings settings;
  settings.enabled=onion;
  renderer.setOnionSkin(settings,false);
  auto displayed=[&](CanvasRenderer& cache){
   cache.sync(doc);
   auto output=os::instance()->makeRgbaSurface(size,size);
   ui::Graphics graphics(output);
   cache.draw(graphics,{0,0,double(size),double(size)},1,gfx::rgba(0,0,0),gfx::rgba(0,0,0));
   std::vector<Pixel> pixels;
   pixels.reserve(std::size_t(size)*size);
   for(int y=0;y<size;++y)for(int x=0;x<size;++x)pixels.push_back(output->getPixel(x,y));
   return pixels;
  };
  const auto before=displayed(renderer);
  const auto x=size==8?2:110,y=size==8?3:90;
  doc.beginStroke({x,y},0xff123456);
  doc.updateStroke({x+3,y+1});
  renderer.noteChange(doc);
  if(size>8){
   const auto& raster=doc.activeSurface();
   require(raster.offsetX>0&&raster.offsetY>0,"Large absent preview lost its local origin");
  }
  const auto preview=displayed(renderer);
  require(preview!=before,"Effects hid absent stroke");
  require(doc.commitStroke(),"Effects stroke commit failed");
  CanvasRenderer fresh;
  fresh.setOnionSkin(settings,false);
  require(displayed(fresh)==preview,"Absent effects preview differs from committed composition");
  doc.undo();
  renderer.noteChange(doc);
  require(displayed(renderer)==before,"Effects undo differs from empty composition");
 }
}
static void absentPasteRenderOracle(){
 for(int mode=0;mode<6;++mode)for(bool onion:{false,true}){
  auto doc=fixture(8,2,onion?2:1);RasterHistoryFixture::effects(doc,mode);RasterHistoryFixture::emptyActiveSlot(doc);CanvasRenderer cache;OnionSkinSettings settings;settings.enabled=onion;cache.setOnionSkin(settings,false);
  auto displayed=[&](CanvasRenderer& renderer){renderer.sync(doc);auto output=os::instance()->makeRgbaSurface(8,8);ui::Graphics graphics(output);renderer.draw(graphics,{0,0,8,8},1,gfx::rgba(0,0,0),gfx::rgba(0,0,0));std::vector<gfx::Color> pixels;for(int y=0;y<8;++y)for(int x=0;x<8;++x)pixels.push_back(output->getPixel(x,y));return pixels;};
  const auto before=displayed(cache);SelectionClipboard clip;clip.width=3;clip.height=2;clip.pixels={0xff123456,0x80123456,0,0xffabcdef,0,0xff667788};clip.mask={1,1,1,1,0,1};require(doc.beginFloatingPaste(clip,2,3),"Absent paste admission");const auto preview=displayed(cache);require(preview!=before&&!doc.activeSurfaceIfPresent(),"Absent paste overlay invisible or creates Cel");doc.cancelFloatingPaste();require(displayed(cache)==before,"Absent paste cancel leaves overlay");require(doc.beginFloatingPaste(clip,2,3),"Absent paste restart");auto transform=*doc.floatingTransform();transform.angle=30;doc.transformFloatingPaste(transform);const auto rotated=displayed(cache);require(doc.commitFloatingPaste(),"Absent paste commit");CanvasRenderer fresh;fresh.setOnionSkin(settings,false);require(displayed(fresh)==rotated&&displayed(cache)==rotated,"Absent paste preview/commit composition differs");doc.undo();cache.noteChange(doc);require(displayed(cache)==before,"Absent paste undo differs");doc.redo();cache.noteChange(doc);require(displayed(cache)==rotated,"Absent paste redo differs");
 }
}
static void absentGradientRenderOracle(){
 for(int mode=0;mode<6;++mode)for(bool onion:{false,true}){
  auto doc=fixture(8,2,onion?2:1);RasterHistoryFixture::effects(doc,mode);RasterHistoryFixture::emptyActiveSlot(doc);doc.previewSelection(SelectionMask{1,1,6,5,{}});CanvasRenderer cache;OnionSkinSettings settings;settings.enabled=onion;cache.setOnionSkin(settings,false);
  auto pixels=[&](CanvasRenderer& renderer){renderer.sync(doc);auto output=os::instance()->makeRgbaSurface(8,8);ui::Graphics g(output);renderer.draw(g,{0,0,8,8},1,gfx::rgba(43,73,111),gfx::rgba(43,73,111));std::vector<gfx::Color> result;for(int y=0;y<8;++y)for(int x=0;x<8;++x)result.push_back(output->getPixel(x,y));return result;};
  const auto before=pixels(cache);GradientSpec spec;spec.start={1,1};spec.end={6,5};spec.first=0xff123456;spec.last=0x80776655;require(doc.beginGradient({2,2})&&doc.updateGradient(spec,{}),"Empty gradient preview failed");const auto preview=pixels(cache);require(preview!=before&&!doc.timeline().findCel(doc.layer().id,doc.frame().id),"Gradient preview missing or created Cel");doc.cancelGradient();require(pixels(cache)==before,"Gradient cancel retained effect");require(doc.beginGradient({2,2})&&doc.updateGradient(spec,{}),"Second empty gradient failed");require(pixels(cache)==preview,"Repeated gradient changed preview");require(doc.commitGradient(),"Empty gradient commit failed");CanvasRenderer fresh;fresh.setOnionSkin(settings,false);require(pixels(fresh)==preview&&pixels(cache)==preview,"Empty gradient preview differs from committed render");doc.undo();cache.noteChange(doc);require(pixels(cache)==before,"Empty gradient undo residual");doc.redo();cache.noteChange(doc);require(pixels(cache)==preview,"Empty gradient redo mismatch");
 }
}
static void strokeScreenDamageOracle(){
 Document doc(32,32);timeline::ColorOverlayStyle style;style.stroke.enabled=true;style.stroke.size=3;style.stroke.position=1;style.stroke.color=0xff000000;require(doc.beginLayerStyle()&&doc.commitLayerStyle(style),"Stroke fixture");CanvasRenderer renderer;
 auto paint=[&](CanvasRenderer& cache){cache.sync(doc);auto image=os::instance()->makeRgbaSurface(32,32);ui::Graphics g(image);cache.draw(g,{0,0,32,32},1,gfx::rgba(111,111,111),gfx::rgba(111,111,111));std::vector<gfx::Color> out;for(int y=0;y<32;++y)for(int x=0;x<32;++x)out.push_back(image->getPixel(x,y));return out;};
 doc.beginStroke({8,8},0xff0033ff);auto before=paint(renderer);
 for(Point point:std::vector<Point>{{8,8},{12,8},{12,12},{7,17},{24,24}}){doc.updateStroke(point);const auto dirty=layerStyleDamageBounds(doc.displayTimeline().state(),doc.lastContentChange(),32,32);renderer.noteChange(doc);auto after=paint(renderer);CanvasRenderer fresh;require(after==paint(fresh),"Incremental outline differs from full composition");for(int y=0;y<32;++y)for(int x=0;x<32;++x)if(after[y*32+x]!=before[y*32+x])require(x>=dirty.x&&x<dirty.x+dirty.w&&y>=dirty.y&&y<dirty.y+dirty.h,"Screen damage misses outline pixels");before=std::move(after);}
 doc.cancelStroke();
}
static void spatialDirtyOracle(){
 for(int dx:{-3,3})for(int dy:{-2,2})for(bool nested:{false,true}){
  Document doc(32,32);if(nested)RasterHistoryFixture::nestedShadow(doc);else RasterHistoryFixture::shadow(doc,dx,dy);CanvasRenderer cache;cache.sync(doc);const auto initial=cache.uploadedPixels();doc.beginStroke({16,16},0xff123456);cache.noteChange(doc);cache.sync(doc);
  require(cache.uploadedPixels()-initial==(nested?std::uint64_t(9*7):std::uint64_t((std::abs(dx)+2)*(std::abs(dy)+2))),"Shadow dirty rectangle did not match legacy affected union");
  auto pixels=[&](CanvasRenderer& renderer){renderer.sync(doc);auto output=os::instance()->makeRgbaSurface(32,32);ui::Graphics g(output);renderer.draw(g,{0,0,32,32},1,gfx::rgba(0,0,0),gfx::rgba(0,0,0));std::vector<gfx::Color> out;for(int y=0;y<32;++y)for(int x=0;x<32;++x)out.push_back(output->getPixel(x,y));return out;};
  CanvasRenderer fresh;require(pixels(cache)==pixels(fresh),"Local shadow upload differs from full renderer");doc.cancelStroke();cache.noteChange(doc);CanvasRenderer cancelled;require(pixels(cache)==pixels(cancelled),"Local shadow cancel left residual pixels");
 }
}
static void disjointStyledDirtyOracle(){
 for(bool nested:{false,true})for(bool onion:{false,true}){
  constexpr int size=256;
  Document doc(size,size);
  if(onion){
   doc.beginStroke({16,16},0xffabc321);
   require(doc.commitStroke(),"Onion source stroke failed");
   doc.addFrame();
  }
  if(nested)RasterHistoryFixture::nestedShadow(doc);
  else RasterHistoryFixture::shadow(doc,-3,2);
  OnionSkinSettings settings;
  settings.enabled=onion;
  CanvasRenderer cache;
  cache.setOnionSkin(settings);
  cache.sync(doc);
  const auto initial=cache.uploadedPixels();
  for(Point point:std::vector<Point>{{16,16},{240,240}}){
   doc.beginStroke(point,0xff123456);
   cache.noteChange(doc);
   require(doc.commitStroke(),"Styled dirty stroke failed");
   cache.noteChange(doc);
  }
  const auto start=Clock::now();
  cache.sync(doc);
  const double ms=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
  const auto pixels=cache.uploadedPixels()-initial;
  if(!std::getenv("MOONSPRITE_DIRTY_UNION_REFERENCE"))
   require(pixels==(nested?126u:40u),"Distant styled strokes merged into one upload");
  auto paint=[&](CanvasRenderer& renderer){
   auto output=os::instance()->makeRgbaSurface(size,size);
   ui::Graphics graphics(output);
   renderer.draw(graphics,{0,0,double(size),double(size)},1,gfx::rgba(0,0,0),gfx::rgba(0,0,0));
   return output;
  };
  auto compare=[&]{
   CanvasRenderer full;
   full.setOnionSkin(settings);
   full.sync(doc);
   const auto actual=paint(cache),expected=paint(full);
   const auto& a=static_cast<os::SkiaSurface*>(actual.get())->bitmap();
   const auto& b=static_cast<os::SkiaSurface*>(expected.get())->bitmap();
   for(int y=0;y<size;++y)
    require(std::memcmp(a.getAddr32(0,y),b.getAddr32(0,y),size*sizeof(Pixel))==0,
            "Disjoint styled repair differs from full canvas");
  };
  compare();
  doc.undo();
  cache.noteChange(doc);
  doc.redo();
  cache.noteChange(doc);
  doc.beginStroke({18,17},0xffabcdef);
  cache.noteChange(doc);
  doc.updateStroke({21,18});
  cache.noteChange(doc);
  doc.cancelStroke();
  cache.noteChange(doc);
  cache.sync(doc);
  compare();
  std::cout<<"styled_dirty nested="<<nested<<" onion="<<onion
           <<" sync_ms="<<ms<<" uploaded_pixels="<<pixels<<'\n';
 }
}
static void floatingEffectDirtyOracle(){
 for(bool nested:{false,true}){
  Document doc(320,320);if(nested)RasterHistoryFixture::nestedShadow(doc);else RasterHistoryFixture::shadow(doc,3,2);CanvasRenderer cache;cache.sync(doc);
  auto pixels=[&](CanvasRenderer& renderer){renderer.sync(doc);auto output=os::instance()->makeRgbaSurface(320,320);ui::Graphics g(output);renderer.draw(g,{0,0,320,320},1,gfx::rgba(0,0,0),gfx::rgba(0,0,0));std::vector<gfx::Color> out;for(int y=0;y<320;++y)for(int x=0;x<320;++x)out.push_back(output->getPixel(x,y));return out;};
  auto check=[&](){CanvasRenderer fresh;require(pixels(cache)==pixels(fresh),"Floating effect dirty update differs from full renderer");};
  SelectionClipboard clip{257,257,0,0,std::vector<Pixel>(257*257),std::vector<unsigned char>(257*257,1)};clip.pixels[0]=0xff123456;clip.pixels.back()=0xff123456;require(doc.beginFloatingPaste(clip,5,6),"Floating effect paste failed");require(doc.floatingDeferred()==nested,"Styled target must use fallback; group-only styles preserve deferred path");check();doc.moveFloatingPaste(15,16);check();doc.moveFloatingPaste(7,8);check();doc.cancelFloatingPaste();check();require(doc.beginFloatingPaste(clip,5,6),"Floating effect second paste failed");check();doc.commitFloatingPaste();check();doc.undo();cache.noteChange(doc);check();doc.redo();cache.noteChange(doc);check();
 }
}
static void clipboardPreviewAdmissionOracle(){
 for(bool supported:{false,true})for(bool configured:{false,true})for(bool enabled:{false,true}){
  Document doc(320,320);if(configured){RasterHistoryFixture::shadow(doc,3,2);if(!enabled){doc.beginLayerStyle();auto style=*doc.layer().layerStyles;style.enabled=false;doc.commitLayerStyle(style);}}
  doc.setDeferredFloatingDisplaySupported(supported);SelectionClipboard clip{257,257,0,0,std::vector<Pixel>(257*257,0xff123456),std::vector<unsigned char>(257*257,1)};
  const auto history=doc.historySize();require(doc.beginFloatingPaste(clip,0,0),"Admission clipboard failed");require(doc.floatingDeferred()==(supported&&!(configured&&enabled)),"Clipboard preview admission mismatch");doc.cancelFloatingPaste();require(!doc.floating()&&doc.historySize()==history,"Admission cancel changed history");
 }
}
static void clipboardStackParityOracle(){
 for(int mode=0;mode<3;++mode){
  auto optimized=fixture(320,2,1);RasterHistoryFixture::clipboardStack(optimized,mode);auto fallback=optimized;fallback.setDeferredFloatingDisplaySupported(false);CanvasRenderer fast,slow;
  SelectionClipboard clip{257,257,0,0,std::vector<Pixel>(257*257),std::vector<unsigned char>(257*257,1)};clip.pixels[0]=0xff123456;clip.pixels[256]=0x8056789a;clip.pixels.back()=0xff99aabb;
  auto pixels=[](Document& doc,CanvasRenderer& renderer){renderer.sync(doc);auto out=os::instance()->makeRgbaSurface(320,320);ui::Graphics g(out);renderer.draw(g,{0,0,320,320},1,gfx::rgba(43,73,111),gfx::rgba(43,73,111));std::vector<gfx::Color> result;for(int y=0;y<320;++y)for(int x=0;x<320;++x)result.push_back(out->getPixel(x,y));return result;};
  auto check=[&](){require(pixels(optimized,fast)==pixels(fallback,slow),"Clipboard stack deferred/fallback pixels differ");};check();
  for(auto* d:{&optimized,&fallback})require(d->beginFloatingPaste(clip,5,6),"Stack clipboard failed");require(optimized.floatingDeferred()&&!fallback.floatingDeferred(),"Stack parity must exercise distinct paths");check();for(auto* d:{&optimized,&fallback})d->moveFloatingPaste(15,16);check();for(auto* d:{&optimized,&fallback})d->cancelFloatingPaste();check();
  for(auto* d:{&optimized,&fallback}){require(d->beginFloatingPaste(clip,5,6),"Stack second clipboard failed");d->commitFloatingPaste();}check();for(auto* d:{&optimized,&fallback})d->undo();check();for(auto* d:{&optimized,&fallback})d->redo();check();
 }
}
static void strokeRecorderOracle(){
  for(auto shape:{BrushShape::Round,BrushShape::Square,BrushShape::Line})for(bool erase:{false,true})for(bool symmetry:{false,true}){
    auto doc=Document::fromImage(128,128,std::vector<Pixel>(128*128,0x80664422),U"recorder oracle");
    doc.symmetryAxes.horizontal=symmetry;doc.symmetryAxes.vertical=symmetry;
    doc.commitSelection({},SelectionMask{5,3,112,119,{}});
    const BrushOptions brush{64,50,shape};const Pixel ink=erase?0:0x8054aacc;const auto before=doc.pixels();
    std::vector<Point> points{{2,2},{120,101},{9,113},{113,4},{4,113},{113,4},{127,127}};
    auto expected=before;std::unordered_map<std::size_t,Pixel> touched;
    for(std::size_t i=0;i<points.size();++i){const auto segment=doc.brushPreview(i?points[i-1]:points[i],points[i],ink,brush);for(const auto& item:segment)touched.emplace(item);}
    for(const auto& item:touched)expected[item.first]=item.second;
    auto run=[&]{doc.beginStroke(points.front(),ink,brush);for(auto point:points){doc.updateStroke(point);const auto revision=doc.contentRevision();doc.updateStroke(point);require(doc.contentRevision()==revision,"Duplicate pointer sample changed content");}};
    run();require(doc.pixels()==expected,"Compact stroke differs from scalar preview oracle");
    const auto baseline=doc.strokeBaseline();const auto compact=doc.strokeBaselinePoints();std::unordered_map<std::size_t,Pixel> restored(compact.begin(),compact.end());require(restored==baseline,"Compact Shift baseline differs");
    doc.cancelStroke();require(doc.pixels()==before,"Compact stroke cancel mismatch");run();require(doc.commitStroke(),"Compact stroke failed commit");doc.undo();require(doc.pixels()==before,"Compact stroke undo mismatch");doc.redo();require(doc.pixels()==expected,"Compact stroke redo mismatch");
    auto copy=doc;copy.beginStroke({50,50},0xff123456,brush);copy.cancelStroke();require(copy.pixels()==doc.pixels(),"Copy reused another document lookup");
  }
}
static void pixelOracle(){
  auto doc=fixture(256,1,1);CanvasRenderer renderer;renderer.sync(doc);
  auto reference=os::instance()->makeRgbaSurface(256,256);
  const auto& pixels=doc.displayPixels();
  for(int y=0;y<256;++y)for(int x=0;x<256;++x){auto p=pixels[y*256+x];ui::Paint paint(gfx::rgba(p&255,(p>>8)&255,(p>>16)&255,p>>24));paint.blendMode(os::BlendMode::Src);reference->drawRect(gfx::Rect(x,y,1,1),paint);}
  for(auto background:{gfx::rgba(0,0,0),gfx::rgba(255,255,255),gfx::rgba(43,73,111)}){
    auto expected=os::instance()->makeRgbaSurface(256,256),actual=os::instance()->makeRgbaSurface(256,256);
    ui::Graphics a(actual),e(expected);e.fillRect(background,{0,0,256,256});ui::Paint over;over.blendMode(os::BlendMode::SrcOver);e.drawSurface(reference.get(),{0,0,256,256},{0,0,256,256},os::Sampling(),&over);
    renderer.draw(a,{0,0,256,256},1,background,background);
    auto& eb=static_cast<os::SkiaSurface*>(expected.get())->bitmap();auto& ab=static_cast<os::SkiaSurface*>(actual.get())->bitmap();
    for(int y=0;y<256;++y)for(int x=0;x<256;++x)require(*ab.getAddr32(x,y)==*eb.getAddr32(x,y),"Bulk upload changed displayed RGBA pixels");
  }
  const auto initial=renderer.uploadedPixels();doc.beginStroke({1,2},0xff123456);renderer.noteChange(doc);doc.updateStroke({2,2});renderer.noteChange(doc);renderer.sync(doc);
  require(renderer.uploadedPixels()-initial==2,"Multiple input revisions lost their dirty rectangle");
  doc.cancelStroke();renderer.noteChange(doc);renderer.sync(doc);const auto count=renderer.uploads();renderer.sync(doc);require(renderer.uploads()==count,"Unchanged document was uploaded again");
}
static void checkerboardOracle(){
  Document doc(48,32);CanvasRenderer renderer;renderer.sync(doc);CheckerboardSettings defaults;
  require(defaults.size==16 && defaults.light==gfx::rgba(192,192,192) && defaults.dark==gfx::rgba(128,128,128),"Legacy checker defaults");
  // legacy canvas-render-background.ts scalar fallback is the oracle: light
  // first, dark at odd row+column, solid light below two display pixels.
  for(int size:{1,16,256})for(double zoom:{.0625,.125,.5,1.,1.25,2.})for(auto origin:{gfx::Point(3,5),gfx::Point(-17,-9)}){
    auto surface=os::instance()->makeRgbaSurface(150,110);surface->clear();
    const gfx::Rect target(origin.x,origin.y,int(doc.width()*zoom),int(doc.height()*zoom));
    {ui::Graphics g(surface);g.saveClip();g.clipRect({7,8,130,90});renderer.draw(g,target,zoom,defaults.light,defaults.dark,size);g.restoreClip();}
    const auto cell=size*zoom;
    for(int y=8;y<98;++y)for(int x=7;x<137;++x){
      auto expected=gfx::rgba(0,0,0,0);
      if(target.contains(gfx::Point(x,y))){const int column=int(std::floor((x+.5-origin.x)/cell)),row=int(std::floor((y+.5-origin.y)/cell));expected=cell<2 || (column+row)%2==0?defaults.light:defaults.dark;}
      require(surface->getPixel(x,y)==expected,"Checker zoom/pan/clip disagrees with legacy scalar fallback");
    }
  }
  require(renderer.uploads()==1,"Checker changes re-uploaded document pixels");
}
static void benchmark(int size,int layers,int frames){
  auto doc=fixture(size,layers,frames);CanvasRenderer renderer;std::vector<double> samples;
  for(int n=0;n<7;++n){
    CanvasRenderer fresh;auto start=Clock::now();fresh.sync(doc);auto ms=std::chrono::duration<double,std::milli>(Clock::now()-start).count();if(n)samples.push_back(ms);
  }
  std::sort(samples.begin(),samples.end());double total=0;for(auto n:samples)total+=n;
  std::cout<<"sync size="<<size<<" layers="<<layers<<" frames="<<frames<<" mean_ms="<<total/samples.size()<<" p95_ms="<<samples.back()<<'\n';
}
static void largeTimeline(){
  timeline::State state;constexpr int size=128,layers=256,frames=1000;
  for(int r=0;r<layers;++r)state.layers.push_back({"L"+std::to_string(r),U"Layer"});
  for(int c=0;c<frames;++c)state.frames.push_back({"F"+std::to_string(c),100});
  for(int r=0;r<layers;++r)for(int c=0;c<frames;++c){timeline::Cel cel;cel.layerId=state.layers[r].id;cel.frameId=state.frames[c].id;cel.id=cel.layerId+":"+cel.frameId;
    if(c)cel.linkedCelId=cel.layerId+":F0";
    else{timeline::Surface surface;surface.width=surface.height=size;surface.pixels.resize(size*size);if(r==layers-1)surface.pixels[1]=0x80123456;cel.surface=std::move(surface);}state.cels.push_back(std::move(cel));}
  timeline::Timeline uncached(state);
  auto doc=Document::fromImported(size,size,std::move(state),{},"large",U"Large",std::make_shared<const std::vector<std::uint8_t>>());
  doc.selectLayer("L255");doc.selectFrame("F999");require(doc.activeLayerIndex()==255 && doc.activeFrameIndex()==999,"Indexed active identity at distant slot");
  CanvasRenderer renderer;renderer.sync(doc);const auto scans=doc.timeline().contentScans();
  auto expected=compositeNormalRegion(uncached,"F999",{0,0,size,size});
  require(compositeNormalRegion(doc.timeline(),"F999",{0,0,size,size})==expected,"Empty skipping changed composite pixels");
  auto measure=[&](const timeline::Timeline& t){const auto start=Clock::now();for(int i=0;i<5;++i)compositeNormalRegion(t,"F999",{0,0,size,size});return std::chrono::duration<double,std::milli>(Clock::now()-start).count()/5;};
  std::cout<<"large layers=256 frames=1000 slots=256000 full_composite_uncached_ms="<<measure(uncached)<<" cached_ms="<<measure(doc.timeline())<<'\n';
  // A borrowed stroke must never acquire a reusable empty summary.
  doc.selectLayer("L0");doc.beginStroke({2,3},0xffabcdef);renderer.noteChange(doc);renderer.sync(doc);
  require(!doc.timeline().isKnownEmpty("L0:F999"),"Live storage retained empty summary");
  doc.updateStroke({3,3});renderer.noteChange(doc);renderer.sync(doc);doc.commitStroke();
  require(doc.pixels()[3*size+3]==0xffabcdef,"Distant-frame stroke lost pixels");
  require(doc.timeline().resolveSurface("L0:F0").surface->pixels[3*size+2]==0xffabcdef,"Linked owner stroke mismatch");
  require(doc.timeline().contentScans()==scans,"Live drawing rescanned unrelated empty owners");
  doc.undo();renderer.sync(doc);require(doc.pixels()[3*size+2]==0,"Large timeline undo failed");doc.redo();renderer.sync(doc);require(doc.pixels()[3*size+2]==0xffabcdef,"Large timeline redo failed");
  doc.selectLayer("L1");doc.beginStroke({0,0},0);renderer.sync(doc);doc.updateStroke({1,0});renderer.sync(doc);doc.cancelStroke();
  auto copy=doc;require(copy.activeFrameIndex()==999 && copy.activeLayerIndex()==1,"Copied index retained pointers");
}
static void tilemapPreviewOracle(){
 constexpr int size=64;Document source(size,size);source.beginStroke({2,2},0xff112233);source.commitStroke();source.convertLayerToTilemap(2,2,U"local preview");const auto tileId=source.cel().tilemap->cells[33]->tileId;auto state=source.timeline().state();const auto setId=source.layer().tilemapTilesetId,layerId=source.layer().id,frameId=source.frame().id;
 auto& grid=*state.cels.front().tilemap;grid.cells[std::size_t(50/2)*grid.columns+50/2]=tiles::Cell{setId,tileId,true,false,1};state.cels.front().surface->pixels=tiles::render(grid,state.tilesets);state.frames.push_back({"other-frame",100});auto second=state.cels.front();second.id="other-cel";second.frameId="other-frame";state.cels.push_back(second);
 auto doc=Document::fromImported(size,size,state,{},"tile-preview-oracle",U"Tile preview",std::make_shared<const std::vector<std::uint8_t>>());doc.selectLayer(layerId);doc.selectFrame(frameId);doc.setTilemapMode(tiles::Mode::Hybrid);const auto authority=doc.timeline().state().tilesets.front().pixels,baseline=doc.canvasPixels();const auto history=doc.historySize(),revision=doc.contentRevision();
 CanvasRenderer cache,other;cache.sync(doc);other.syncFrame(doc,"other-frame");
 auto oracle=[&](CanvasRenderer& renderer,const std::string& frame){auto expected=compositeNormalRegion(doc.displayTimeline(),frame,{0,0,size,size},{},nullptr,0,0,0,false);auto rendered=os::instance()->makeRgbaSurface(size,size),reference=os::instance()->makeRgbaSurface(size,size);rendered->clear();reference->clear();{ui::Graphics g(rendered);renderer.draw(g,gfx::RectT<double>(0,0,size,size),1,gfx::rgba(0,0,0),gfx::rgba(0,0,0));}auto content=os::instance()->makeRgbaSurface(size,size);uploadRgbaRegion(*content,expected.data(),size,size,size);{ui::Graphics g(reference);g.fillRect(gfx::rgba(0,0,0),{0,0,size,size});ui::Paint p;p.blendMode(os::BlendMode::SrcOver);g.drawSurface(content.get(),gfx::Rect(0,0,size,size),gfx::Rect(0,0,size,size),os::Sampling(),&p);}for(int y=0;y<size;++y)for(int x=0;x<size;++x)require(rendered->getPixel(x,y)==reference->getPixel(x,y),"Tile preview actual canvas pixel differs from full composite");};
 auto sync=[&]{const auto before=cache.uploadedPixels(),beforeOther=other.uploadedPixels();cache.sync(doc);other.syncFrame(doc,"other-frame");if(cache.uploadedPixels()-before>32||other.uploadedPixels()-beforeOther>32)throw std::runtime_error("Tile preview forced full canvas/frame upload current="+std::to_string(cache.uploadedPixels()-before)+" other="+std::to_string(other.uploadedPixels()-beforeOther)+" regions="+std::to_string(doc.tilemapPreviewRegions()?doc.tilemapPreviewRegions()->size():0)+" revision="+std::to_string(doc.contentRevision())+" gradient="+std::to_string(doc.gradientRevision()));oracle(cache,frameId);oracle(other,"other-frame");require(doc.historySize()==history&&doc.contentRevision()==revision&&doc.timeline().state().tilesets.front().pixels==authority,"Preview polluted authority/history");};
 ShapeSpec shape;shape.kind=ShapeKind::Rectangle;shape.bounds={2,2,1,1};require(doc.beginShapePreview()&&doc.updateShapePreview(shape,0xff998877),"Local shape begin");sync();shape.bounds={8,8,2,2};doc.updateShapePreview(shape,0xffabcdef);sync();shape.bounds={9,9,1,1};doc.updateShapePreview(shape,0xffaabbcc);sync();doc.cancelShapePreview();sync();require(doc.canvasPixels()==baseline,"Local shape cancellation changed authority");
 doc.previewSelection(SelectionMask{2,2,1,1,{}});WandOptions options;GradientSpec gradient;gradient.start={2,2};gradient.end={3,3};gradient.first=gradient.last=0xff776655;require(doc.beginGradient({2,2},options)&&doc.updateGradient(gradient,options),"Local gradient begin");sync();gradient.first=gradient.last=0xff554433;doc.updateGradient(gradient,options);sync();doc.cancelGradient();sync();
 doc.previewSelection({});cache.sync(doc);other.syncFrame(doc,"other-frame");
 require(doc.beginShapePreview(),"Skipped shape begin");shape.bounds={2,2,1,1};doc.updateShapePreview(shape,0xff556677);sync();shape.bounds={8,8,1,1};doc.updateShapePreview(shape,0xff778899);shape.bounds={10,10,1,1};doc.updateShapePreview(shape,0xff99aabb);sync();doc.cancelShapePreview();sync();
 std::cout<<"Tile preview local upload and actual canvas/frame pixel oracle passed\n";
}
static void hybridFloatingRenderOracle(){
 for(bool copy:{false,true}){
  auto seed=std::make_unique<Document>(260,260);seed->beginStroke({0,0},0x80123456);seed->commitStroke();require(seed->convertLayerToTilemap(4,4,U"Hybrid render"),"Hybrid render conversion");auto state=seed->timeline().state();const auto layer=seed->layer().id,frame=seed->frame().id;auto& cel=state.cels.front();auto& grid=*cel.tilemap;grid.cells[std::size_t(50)*grid.columns+50]=grid.cells[0];grid.cells[std::size_t(50)*grid.columns+50]->flipHorizontal=true;cel.surface->pixels=tiles::render(grid,state.tilesets);
  auto owned=std::make_unique<Document>(Document::fromImported(260,260,state,seed->palette(),"hybrid-render",U"Hybrid render",std::make_shared<const std::vector<std::uint8_t>>()));auto& doc=*owned;doc.selectLayer(layer);doc.selectFrame(frame);doc.setTilemapMode(tiles::Mode::Hybrid);CanvasRenderer cache;
  auto pixels=[&](CanvasRenderer& renderer){renderer.sync(doc);auto output=os::instance()->makeRgbaSurface(260,260);output->clear();ui::Graphics g(output);renderer.draw(g,{0,0,260,260},1,gfx::rgba(43,73,111),gfx::rgba(43,73,111));std::vector<gfx::Color> result;result.reserve(260*260);for(int y=0;y<260;++y)for(int x=0;x<260;++x)result.push_back(output->getPixel(x,y));return result;};
  auto verify=[&]{CanvasRenderer fresh;require(pixels(cache)==pixels(fresh),"Hybrid cached floating draw differs from fresh full render");};const auto baseline=pixels(cache);doc.previewSelection(SelectionMask{0,0,4,4,{}});require(doc.beginSelectionContentMove(copy)&&doc.floatingDeferred(),"Hybrid render deferred capture");verify();
  auto local=[&](int x){const auto uploads=cache.uploadedPixels();doc.moveFloatingPaste(x,0);verify();require(cache.uploadedPixels()-uploads<260*260,"Hybrid aligned move uploaded entire canvas");};local(8);doc.moveFloatingPaste(1,0);verify();local(8);local(12);
  // Skip a revision: renderer must fall back rather than lose the remote restore.
  doc.moveFloatingPaste(1,0);doc.moveFloatingPaste(8,0);verify();doc.cancelFloatingPaste();verify();require(pixels(cache)==baseline,"Hybrid render cancel residue");
  require(doc.beginSelectionContentMove(copy),"Hybrid render recapture");doc.moveFloatingPaste(8,0);verify();const auto preview=pixels(cache);require(doc.commitFloatingPaste(),"Hybrid render commit");verify();require(pixels(cache)==preview,"Hybrid render preview differs from commit");doc.undo();cache.noteChange(doc);verify();require(pixels(cache)==baseline,"Hybrid render Undo residue");doc.redo();cache.noteChange(doc);verify();require(pixels(cache)==preview,"Hybrid render Redo residue");
  doc.undo();cache.noteChange(doc);verify();
  for(auto repeatMode:{repeat::Mode::Off,repeat::Mode::X,repeat::Mode::Y,repeat::Mode::Both})for(int variant=0;variant<4;++variant){if(repeatMode!=repeat::Mode::Off&&variant!=0)continue;doc.setFloatingRepeat(repeatMode);doc.previewSelection(SelectionMask{0,0,2,2,{1,1,0,1}});require(doc.beginSelectionContentMove(copy)&&doc.floatingDeferred(),"Hybrid affine render capture");auto transform=*doc.floatingTransform();transform.x=repeat::includesX(repeatMode)?261:1;transform.y=repeat::includesY(repeatMode)?261:1;if(variant==1){transform.width=3;transform.height=4;transform.flipHorizontal=true;}if(variant==2){transform.angle=30;transform.shearX=.2;}if(variant==3)transform.quad=std::array<TransformPoint,4>{{{1,0},{4,1},{3,3},{0,2}}};doc.transformFloatingPaste(transform,variant==2);verify();const auto rendered=pixels(cache);const auto rawPreview=doc.floatingOverlayRegion({0,0,260,260});const bool expectedChange=rawPreview!=doc.canvasPixels();auto shifted=transform;shifted.x+=4;if(shifted.quad)for(auto& point:*shifted.quad)point.x+=4;doc.transformFloatingPaste(shifted,variant==2);verify();doc.transformFloatingPaste(transform,variant==2);verify();require(pixels(cache)==rendered,"Hybrid affine restored cached preview differs");require(doc.commitFloatingPaste()==expectedChange,"Hybrid affine renderer commit result");verify();require(pixels(cache)==rendered,"Hybrid affine renderer preview commit differs");doc.undo();cache.noteChange(doc);verify();require(pixels(cache)==baseline,"Hybrid affine renderer Undo residue");doc.redo();cache.noteChange(doc);verify();require(pixels(cache)==rendered,"Hybrid affine renderer Redo residue");doc.undo();cache.noteChange(doc);verify();}

 }
}
static void palettePreviewOracle(){
 Document doc(2,1);const Pixel source=0xff123456,target=0xffabcdef;
 doc.applyStoredPalette({source});doc.beginStroke({0,0},source);doc.commitStroke();doc.addLinkedFrame(true);
 require(doc.convertColorMode(color_mode::Mode::Indexed),"Indexed preview fixture");
 const auto raw=doc.activeSurface().pixels;const auto history=doc.historyPosition();doc.markSaved();CanvasRenderer cache;
 auto pixel=[&](CanvasRenderer& renderer,const std::string& frame){renderer.syncFrame(doc,frame);auto output=os::instance()->makeRgbaSurface(2,1);ui::Graphics g(output);renderer.draw(g,{0,0,2,1},1,gfx::rgba(0,0,0),gfx::rgba(0,0,0));return output->getPixel(0,0);};
 const auto active=doc.frame().id,other=doc.timeline().state().frames.front().id;
 const auto before=pixel(cache,active);require(doc.beginPaletteReplacement()&&doc.updatePaletteReplacement(source,target),"Palette preview begin");
 const auto preview=pixel(cache,active);require(preview!=before&&preview==gfx::rgba(0xef,0xcd,0xab),"Palette preview cache/color stale");
 require(pixel(cache,other)==preview,"Other-frame palette preview stale");
 require(selectionFeedbackComposite(doc,{0,0,1,1})==std::vector<Pixel>{target},"Selection feedback ignored preview palette");
 require(doc.activeSurface().pixels==raw&&doc.historyPosition()==history&&!doc.dirty(),"Preview mutated document");
 doc.cancelPaletteReplacement();require(pixel(cache,active)==before&&pixel(cache,other)==before,"Palette cancel retained preview");
 require(doc.beginPaletteReplacement()&&doc.updatePaletteReplacement(source,target)&&doc.commitPaletteReplacement(),"Palette preview commit");
 require(pixel(cache,active)==preview,"Palette commit differs from preview");doc.undo();require(pixel(cache,active)==before,"Palette undo display stale");doc.redo();require(pixel(cache,active)==preview,"Palette redo display stale");
}
static void adjustmentDisplayOracle(){
 for(bool indexed:{false,true}){
  Document doc(2,1);const Pixel source=0xff123456;ColorAdjustment visible;visible.brightness=20;const auto firstVisible=ColorAdjustmentSampler(visible)(source,0,0);visible.brightness=40;const auto secondVisible=ColorAdjustmentSampler(visible)(source,0,0);doc.applyStoredPalette({source,firstVisible,secondVisible});doc.beginStroke({0,0},source);doc.commitStroke();doc.addLinkedFrame(true);if(indexed)require(doc.convertColorMode(color_mode::Mode::Indexed),"Adjustment indexed fixture");doc.markSaved();const auto raw=doc.activeSurface().pixels;const auto history=doc.historyPosition();CanvasRenderer cache;
  auto shown=[&]{cache.sync(doc);auto output=os::instance()->makeRgbaSurface(2,1);ui::Graphics g(output);cache.draw(g,{0,0,2,1},1,gfx::rgba(0,0,0),gfx::rgba(0,0,0));return output->getPixel(0,0);};
  auto verify=[&](Pixel expected){const auto color=gfx::rgba(expected&255,(expected>>8)&255,(expected>>16)&255,expected>>24);const auto actual=shown();if(actual!=color)throw std::runtime_error("Adjustment canvas stale indexed="+std::to_string(indexed)+" expected="+std::to_string(color)+" actual="+std::to_string(actual));require(sampleEyedropper(doc,0,0)==expected&&sampleEyedropper(doc,0,0,EyedropperSource::CurrentLayer)==expected,"Adjustment point sampling differs");require(renderEyedropperRegion(doc,{0,0,1,1})==std::vector<Pixel>{expected},"Adjustment lens differs");require(selectionFeedbackComposite(doc,{0,0,1,1})==std::vector<Pixel>{expected},"Adjustment feedback differs");const auto& palette=doc.displayPalette();RasterColorContext context(palette.entries,palette.order(),doc.colorMode(),doc.pixelFormat());CelThumbnailOptions options{1,1,CelThumbnailBackground::Transparent,CelThumbnailFraming::Content};require(renderCelThumbnailPixels(2,1,*doc.displayTimeline().resolveSurface(doc.cel().id).surface,options,&context)==std::vector<Pixel>{expected},"Adjustment thumbnail differs");};
  verify(source);ColorAdjustment adjustment;adjustment.brightness=20;require(doc.beginColorAdjustment()&&doc.updateColorAdjustment(adjustment),"Adjustment display begin");const Pixel first=ColorAdjustmentSampler(adjustment)(source,0,0);verify(first);adjustment.brightness=40;require(doc.updateColorAdjustment(adjustment),"Adjustment second update");const Pixel second=ColorAdjustmentSampler(adjustment)(source,0,0);verify(second);require(doc.activeSurface().pixels==raw&&doc.historyPosition()==history&&!doc.dirty(),"Adjustment display changed baseline");doc.cancelColorAdjustment();verify(source);require(doc.beginColorAdjustment()&&doc.updateColorAdjustment(adjustment)&&doc.commitColorAdjustment(),"Adjustment display commit");verify(second);doc.undo();verify(source);doc.redo();verify(second);
 }
}
static void largeCanvasDirtyOracle(){
 for(int size:{2048,4096})for(int layers:{1,2}){
  auto doc=fixture(size,layers,1);CanvasRenderer cache;cache.sync(doc);const auto uploaded=cache.uploadedPixels();
  // Separate short marks arrive in one display interval (e.g. fast events or
  // symmetric edits). No mark connects opposite corners of the canvas.
  for(auto point:{Point{32,32},Point{size-40,32},Point{32,size-40},Point{size-40,size-40}}){
   doc.beginStroke(point,0x804422aa,{5,50,BrushShape::Square});cache.noteChange(doc);doc.commitStroke();cache.noteChange(doc);
  }
  const auto start=Clock::now();cache.sync(doc);const auto ms=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
  if(!std::getenv("MOONSPRITE_DIRTY_UNION_REFERENCE"))require(cache.uploadedPixels()-uploaded==100,"Separated large-canvas marks expanded to a canvas-sized upload");
  CanvasRenderer fresh;fresh.sync(doc);
  auto render=[&](CanvasRenderer& renderer){auto image=os::instance()->makeRgbaSurface(size,size);ui::Graphics g(image);renderer.draw(g,gfx::RectT<double>(0,0,size,size),1,gfx::rgba(23,26,33),gfx::rgba(31,38,53));return image;};
  auto actual=render(cache),expected=render(fresh);const auto& a=static_cast<os::SkiaSurface*>(actual.get())->bitmap();const auto& b=static_cast<os::SkiaSurface*>(expected.get())->bitmap();
  for(int y=0;y<size;++y)require(std::memcmp(a.getAddr32(0,y),b.getAddr32(0,y),std::size_t(size)*4)==0,"Large canvas local repair differs from full RGBA compositor");
  std::cout<<"large_dirty size="<<size<<" layers="<<layers<<" sync_ms="<<ms<<" uploaded_pixels="<<cache.uploadedPixels()-uploaded<<'\n';
  doc.undo();cache.noteChange(doc);cache.sync(doc);doc.redo();cache.noteChange(doc);cache.sync(doc);
  auto restored=render(cache);const auto& restoredBitmap=static_cast<os::SkiaSurface*>(restored.get())->bitmap();for(int y=0;y<size;++y)require(std::memcmp(restoredBitmap.getAddr32(0,y),b.getAddr32(0,y),std::size_t(size)*4)==0,"Large canvas undo/redo render mismatch");
 }
}
static void disjointDirtyBoundaryOracle(){
 for(int mode=0;mode<3;++mode)for(bool onion:{false,true}){
  constexpr int size=256;auto doc=fixture(size,2,onion?2:1);
  if(mode==1)require(doc.convertColorMode(color_mode::Mode::Indexed),"Dirty indexed fixture");
  if(mode==2)require(doc.convertColorMode(color_mode::Mode::Grayscale),"Dirty gray fixture");
  OnionSkinSettings settings;settings.enabled=onion;CanvasRenderer cache;cache.setOnionSkin(settings);cache.sync(doc);
  auto render=[&](CanvasRenderer& renderer){auto image=os::instance()->makeRgbaSurface(size,size);ui::Graphics g(image);renderer.draw(g,gfx::RectT<double>(0,0,size,size),1,gfx::rgba(23,26,33),gfx::rgba(31,38,53));return image;};
  auto check=[&]{cache.sync(doc);CanvasRenderer fresh;fresh.setOnionSkin(settings);fresh.sync(doc);auto actual=render(cache),expected=render(fresh);const auto& a=static_cast<os::SkiaSurface*>(actual.get())->bitmap();const auto& b=static_cast<os::SkiaSurface*>(expected.get())->bitmap();for(int y=0;y<size;++y)require(std::memcmp(a.getAddr32(0,y),b.getAddr32(0,y),std::size_t(size)*4)==0,"Disjoint color/onion dirty cache differs from full renderer");};
  // Duplicate notifications, cancellation and overlapping damage.
  doc.beginStroke({5,7},0x804422aa,{3,50,BrushShape::Square});cache.noteChange(doc);cache.noteChange(doc);doc.updateStroke({8,7});cache.noteChange(doc);doc.cancelStroke();cache.noteChange(doc);check();
  // Exceed the bounded rectangle list, retaining correctness after collapse.
  for(int n=0;n<80;++n){doc.beginStroke({3+(n%10)*24,3+(n/10)*28},0xff4422aa);cache.noteChange(doc);doc.commitStroke();cache.noteChange(doc);}check();
  // A missing content revision must keep the full-repair fallback.
  doc.beginStroke({250,250},0xffabcdef);doc.commitStroke();doc.beginStroke({2,250},0xffabcdef);cache.noteChange(doc);doc.commitStroke();check();
  doc.setLayerOpacity(.5);check();doc.undo();check();
 }
}
static void rotatedInteractionOracle(){
 Document document(128,128);document.fillSelectionOrCanvas(0xffabcdef);CanvasRenderer renderer;renderer.sync(document);
 auto output=os::instance()->makeRgbaSurface(1200,900),reference=os::instance()->makeRgbaSurface(1200,900);
 const auto matrix=gfx::Matrix::MakeAll(.8386706f,-.544639f,340,.544639f,.8386706f,-140,0,0,1);const auto background=gfx::rgba(23,26,33);gfx::RectT<double> target(80,90,1024,1024);
 auto draw=[&](os::SurfaceRef surface,gfx::Rect clip){ui::Graphics graphics(surface);graphics.save();graphics.clipRect(clip);graphics.fillRect(background,{0,0,1200,900});graphics.concat(matrix);renderer.draw(graphics,target,8,gfx::rgba(192,192,192),gfx::rgba(128,128,128));graphics.restore();};
 draw(output,{0,0,1200,900});const auto start=Clock::now();for(int i=0;i<240;++i)draw(output,{250+i%160,250+i%73,40,40});const auto ms=std::chrono::duration<double,std::milli>(Clock::now()-start).count();draw(reference,{0,0,1200,900});
 for(int y=0;y<900;++y)for(int x=0;x<1200;++x)require(output->getPixel(x,y)==reference->getPixel(x,y),"Rotated cached pointer clips differ from full frame");
 for(int i=0;i<12;++i){document.beginStroke({30+i,30},0xff123456);document.commitStroke();renderer.noteChange(document);renderer.sync(document);auto dirty=matrix.mapRect(gfx::RectF(float(80+(30+i)*8-3),float(90+30*8-3),14,14));gfx::Rect clip(int(std::floor(dirty.x))-2,int(std::floor(dirty.y))-2,int(std::ceil(dirty.w))+4,int(std::ceil(dirty.h))+4);draw(output,clip);draw(reference,{0,0,1200,900});for(int y=0;y<900;++y)for(int x=0;x<1200;++x)if([&]{const auto a=output->getPixel(x,y),b=reference->getPixel(x,y);return std::abs(gfx::getr(a)-gfx::getr(b))>1||std::abs(gfx::getg(a)-gfx::getg(b))>1||std::abs(gfx::getb(a)-gfx::getb(b))>1||gfx::geta(a)!=gfx::geta(b);}())throw std::runtime_error("Rotated stroke local cache differs i="+std::to_string(i)+" x="+std::to_string(x)+" y="+std::to_string(y)+" got="+std::to_string(output->getPixel(x,y))+" expected="+std::to_string(reference->getPixel(x,y)));}
 const auto navigationStart=Clock::now();for(int i=0;i<120;++i){target.x=80+(i%40)*.25;target.y=90+(i%30)*.25;draw(output,{0,0,1200,900});}const auto navigationMs=std::chrono::duration<double,std::milli>(Clock::now()-navigationStart).count();draw(reference,{0,0,1200,900});for(int y=0;y<900;++y)for(int x=0;x<1200;++x)require(output->getPixel(x,y)==reference->getPixel(x,y),"Rotated fractional placement differs from full frame");std::cout<<"rotated_navigation_120_ms="<<navigationMs<<"\n";
 std::cout<<"rotated_pointer_240_ms="<<ms<<" pixels=pass uploads="<<renderer.uploads()<<"\n";
}
static void zoomCompositeOracle(){
 auto doc=std::make_unique<Document>(fixture(96,2,3));CanvasRenderer renderer,baselineRenderer;
 auto output=os::instance()->makeRgbaSurface(800,600),reference=os::instance()->makeRgbaSurface(800,600);
 for(int frame=0;frame<3;++frame){doc->selectFrame(doc->timeline().state().frames[frame].id);renderer.sync(*doc);baselineRenderer.sync(*doc);
 for(double scale:{.5,1.,1.5,2.,4.,8.,16.})for(int checker:{1,8})for(bool rotated:{false,true}){
  auto paint=[&](os::SurfaceRef surface,bool baseline){_putenv_s("MOONSPRITE_ZOOM_COMPOSITE_REFERENCE",baseline?"1":"");surface->clear();ui::Graphics g(surface);g.save();g.fillRect(gfx::rgba(23,26,33),{0,0,800,600});if(rotated)g.concat(gfx::Matrix::MakeAll(.8386706f,-.544639f,120,.544639f,.8386706f,-40,0,0,1));(baseline?baselineRenderer:renderer).draw(g,{-13,17,96*scale,96*scale},scale,gfx::rgba(192,192,192),gfx::rgba(128,128,128),checker,scale<1);g.restore();};
  paint(reference,true);paint(output,false);
  for(int y=0;y<600;++y)for(int x=0;x<800;++x)if(output->getPixel(x,y)!=reference->getPixel(x,y))throw std::runtime_error("Zoom composite mismatch scale="+std::to_string(scale)+" frame="+std::to_string(frame)+" rotated="+std::to_string(rotated)+" checker="+std::to_string(checker)+" x="+std::to_string(x)+" y="+std::to_string(y));
 }
 }
 _putenv_s("MOONSPRITE_ZOOM_COMPOSITE_REFERENCE","");std::cout<<"zoom_composite_3_frames_7_scales_2_checkers_2_angles=pass\n";
}
static void integerRowsOracle(){
 auto doc=std::make_unique<Document>(fixture(96,2,3));CanvasRenderer renderer;
 auto output=os::instance()->makeRgbaSurface(800,600),reference=os::instance()->makeRgbaSurface(800,600);
 for(int frame=0;frame<3;++frame){if(frame==1){output=os::instance()->makeSurface(800,600);reference=os::instance()->makeSurface(800,600);}doc->selectFrame(doc->timeline().state().frames[frame].id);renderer.sync(*doc);
 for(double scale:{1.,2.,3.,4.,8.,16.})for(int placement:{-73,0,37})for(bool fragmented:{false,true}){
  auto paint=[&](os::SurfaceRef surface,bool baseline){_putenv_s("MOONSPRITE_INTEGER_ROWS_REFERENCE",baseline?"1":"");surface->clear();ui::Graphics g(surface);g.save();g.fillRect(gfx::rgba(23,26,33),{0,0,800,600});if(fragmented){gfx::Region clips(gfx::Rect(3,5,220,571));clips|=gfx::Region(gfx::Rect(260,17,487,540));g.clipRegion(clips);}else g.clipRect({3,5,744,566});renderer.draw(g,{double(placement),double(placement+21),96*scale,96*scale},scale,gfx::rgba(192,192,192),gfx::rgba(128,128,128),8);g.restore();};
  paint(reference,true);paint(output,false);for(int y=0;y<600;++y)for(int x=0;x<800;++x)require(output->getPixel(x,y)==reference->getPixel(x,y),"Integer row enlargement differs from Skia");
 }
 }
 for(int scale:{2,4,8,16})for(bool baseline:{true,false}){_putenv_s("MOONSPRITE_INTEGER_ROWS_REFERENCE",baseline?"1":"");const auto start=Clock::now();for(int i=0;i<120;++i){ui::Graphics g(output);renderer.draw(g,{-double(i%17),-double(i%11),double(96*scale),double(96*scale)},scale,gfx::rgba(192,192,192),gfx::rgba(128,128,128),8);}std::cout<<"integer_rows scale="<<scale<<" reference="<<baseline<<" mean_ms="<<std::chrono::duration<double,std::milli>(Clock::now()-start).count()/120<<"\n";}
 _putenv_s("MOONSPRITE_INTEGER_ROWS_REFERENCE","");std::cout<<"integer_rows_frames_clips_offsets=pass\n";
}
static void localBrushCompositeOracle(){
 auto doc=std::make_unique<Document>(fixture(1024,2,1));CanvasRenderer renderer;renderer.sync(*doc);
 auto output=os::instance()->makeRgbaSurface(800,600),reference=os::instance()->makeRgbaSurface(800,600);
 auto draw=[&](os::SurfaceRef out,bool baseline,gfx::Rect clip){_putenv_s("MOONSPRITE_BRUSH_LOCAL_COMPOSITE_REFERENCE",baseline?"1":"");ui::Graphics g(out);g.saveClip();g.clipRect(clip);renderer.draw(g,{-300,-240,4096,4096},4,gfx::rgba(192,192,192),gfx::rgba(128,128,128),8);g.restoreClip();};
 draw(output,false,{0,0,800,600});draw(reference,true,{0,0,800,600});
 double times[2]{};
 for(int i=0;i<32;++i){doc->beginStroke({110+i,100},0x80123456);renderer.noteChange(*doc);doc->commitStroke();renderer.noteChange(*doc);renderer.sync(*doc);const gfx::Rect clip(136+i*4,156,20,20);
  auto begin=Clock::now();draw(output,false,clip);times[0]+=std::chrono::duration<double,std::milli>(Clock::now()-begin).count();begin=Clock::now();draw(reference,true,clip);times[1]+=std::chrono::duration<double,std::milli>(Clock::now()-begin).count();
  for(int y=0;y<600;++y)for(int x=0;x<800;++x)require(output->getPixel(x,y)==reference->getPixel(x,y),"Local stroke composition differs from full source cache");
 }
 _putenv_s("MOONSPRITE_BRUSH_LOCAL_COMPOSITE_REFERENCE","");std::cout<<"local_brush optimized_ms="<<times[0]/32<<" reference_ms="<<times[1]/32<<" pixels=pass\n";
}
static void brush64OrbitOracle(){
 for(auto shape:{BrushShape::Round,BrushShape::Square,BrushShape::Line})for(int opacity:{37,100})for(bool erase:{false,true}){
  auto doc=std::make_unique<Document>(fixture(256,1,1));const auto before=doc->canvasPixels();BrushOptions brush{64,opacity,shape};const Pixel ink=erase?0:0x8077aa33;
  std::unordered_map<std::size_t,Pixel> expected;std::vector<Pixel> stroke;
  for(bool baseline:{true,false}){_putenv_s("MOONSPRITE_BRUSH_ORBIT_REFERENCE",baseline?"1":"");
   const auto begin=Clock::now();std::unordered_map<std::size_t,Pixel> preview;
   for(int i=0;i<24;++i)preview=doc->brushPreview({48+i,96},{48+i,96},ink,brush);
   const auto hover=std::chrono::duration<double,std::milli>(Clock::now()-begin).count()/24;
   if(baseline)expected=preview;else require(preview==expected,"64px brush preview changed");
   const auto drawStart=Clock::now();doc->beginStroke({48,96},ink,brush);for(int i=1;i<=48;++i)doc->updateStroke({48+i,96+i/3});doc->commitStroke();const auto draw=std::chrono::duration<double,std::milli>(Clock::now()-drawStart).count();
   if(baseline)stroke=doc->canvasPixels();else require(doc->canvasPixels()==stroke,"64px stroke changed");doc->undo();require(doc->canvasPixels()==before,"64px Undo changed baseline");doc->redo();require(doc->canvasPixels()==stroke,"64px Redo changed stroke");doc->undo();
   std::cout<<"brush64 shape="<<int(shape)<<" opacity="<<opacity<<" erase="<<erase<<" reference="<<baseline<<" hover_ms="<<hover<<" stroke_ms="<<draw<<"\n";
  }
 }
 _putenv_s("MOONSPRITE_BRUSH_ORBIT_REFERENCE","");std::cout<<"brush64_preview_stroke_undo_redo=pass\n";
}
static void mouseCurve4kOracle(){
 auto sparse=std::make_unique<Document>(4096,4096),dense=std::make_unique<Document>(4096,4096);
 const BrushOptions brush{64,100,BrushShape::Round};
 const mouse_history::Point history[]={{300,100,110},{290,160,109},{260,210,108},{210,250,107},{150,270,106},{90,250,105},{40,210,104},{10,160,103},{0,100,102}};
 const auto recovered=mouse_history::between(history,9,{0,100,102},{300,100,110});
 // Default2x display at33percent gives0.66 device pixels per image pixel.
 auto map=[](mouse_history::Point p){return Point{1000+int(std::floor(p.x/.66)),1000+int(std::floor(p.y/.66))};};
 sparse->beginStroke(map(history[8]),0xff123456,brush);sparse->updateStroke(map(history[0]));sparse->commitStroke();
 dense->beginStroke(map(history[8]),0xff123456,brush);for(auto p:recovered)dense->updateStroke(map(p));dense->updateStroke(map(history[0]));dense->commitStroke();
 const auto detailed=dense->canvasPixels();require(detailed!=sparse->canvasPixels(),"Recovered curve collapsed to sparse endpoint chord");
 const auto turn=map(history[4]);require(detailed[std::size_t(turn.y)*4096+turn.x]==0xff123456,"4K33percent turn sample missing");
 dense->undo();const auto undone=dense->canvasPixels();require(std::none_of(undone.begin(),undone.end(),[](Pixel p){return p!=0;}),"Recovered curve Undo left pixels");dense->redo();require(dense->canvasPixels()==detailed,"Recovered curve Redo changed pixels");
 std::cout<<"mouse_history_4k_33percent_curve_undo_redo=pass\n";
}
static void brushScanlineOracle(){
 for(int size:{1,16,64})for(int opacity:{37,100})for(auto ink:{InkMode::Simple,InkMode::CopyAlphaColor,InkMode::LockAlpha})for(bool erase:{false,true}){
  auto doc=std::make_unique<Document>(fixture(256,1,1));const auto before=doc->canvasPixels();BrushOptions brush{size,opacity,BrushShape::Round};brush.ink=ink;
  std::vector<Pixel> expected;
  for(bool reference:{true,false}){_putenv_s("MOONSPRITE_BRUSH_SCANLINE_REFERENCE",reference?"1":"");const auto start=Clock::now();
   doc->beginStroke({-12,3},erase?0:(opacity==100?0xff77aa33:0x8077aa33),brush);for(int i=0;i<80;++i)doc->updateStroke({i%2?180:24,20+i*2});doc->updateStroke({255,255});doc->commitStroke();
   const auto ms=std::chrono::duration<double,std::milli>(Clock::now()-start).count();const auto result=doc->canvasPixels();
   if(reference)expected=result;else require(result==expected,"Scanline64 coverage differs from original pixel painter");
   doc->undo();require(doc->canvasPixels()==before,"Scanline Undo mismatch");doc->redo();require(doc->canvasPixels()==expected,"Scanline Redo mismatch");doc->undo();
   if(size==64)std::cout<<"scanline64 ink="<<int(ink)<<" opacity="<<opacity<<" erase="<<erase<<" reference="<<reference<<" ms="<<ms<<"\n";
  }
 }
 _putenv_s("MOONSPRITE_BRUSH_SCANLINE_REFERENCE","");std::cout<<"scanline_sizes_inks_edges_undo_redo=pass\n";
}
static void preparedInkOracle(){
 std::uint64_t checked=0;std::uint32_t random=19;
 auto compare=[&](const SolidBrushInk& ink,Pixel base,Pixel color,int opacity,InkMode mode){
  if(ink(base)!=inkBrushComposite(base,color,opacity,mode))throw std::runtime_error("Prepared brush ink differs: base="+std::to_string(base)+" color="+std::to_string(color)+" opacity="+std::to_string(opacity)+" ink="+std::to_string(int(mode)));++checked;};
 // Exhaust all source-alpha/source-channel/destination-channel combinations
 // on the integer opaque-destination path; each RGB channel covers all pairs.
 for(int alpha=0;alpha<256;++alpha)for(int src=0;src<256;++src){
  const Pixel color=(Pixel(alpha)<<24)|Pixel(src)|Pixel(src^85)<<8|Pixel(src^170)<<16;
  const SolidBrushInk ink(color,100,InkMode::Simple);
  for(int dst=0;dst<256;++dst)compare(ink,0xff000000u|Pixel(dst)|Pixel(dst^51)<<8|Pixel(dst^204)<<16,color,100,InkMode::Simple);
 }
 for(auto mode:{InkMode::Simple,InkMode::CopyAlphaColor,InkMode::LockAlpha})for(int opacity=-1;opacity<=101;++opacity)for(int alpha:{0,1,63,127,128,254,255})for(int i=0;i<256;++i){
  random=random*1664525u+1013904223u;const Pixel color=(random&0xffffff)|(Pixel(i)<<24);const SolidBrushInk ink(color,opacity,mode);
  random=random*1664525u+1013904223u;compare(ink,(random&0xffffff)|(Pixel(alpha)<<24),color,opacity,mode);
 }
 std::cout<<"prepared_ink_exact_comparisons="<<checked<<" pass\n";
}
static void preparedStrokeOracle(){
 for(Pixel background:{Pixel(0),Pixel(0xffabcdef)}){
  auto doc=std::make_unique<Document>(Document::fromImage(1024,1024,std::vector<Pixel>(1024*1024,background),U"Prepared ink"));
  const auto before=doc->canvasPixels();std::vector<Pixel> expected;
  for(int iteration=0;iteration<4;++iteration){const bool reference=iteration==0||iteration==3;
   _putenv_s("MOONSPRITE_BRUSH_PREPARED_REFERENCE",reference?"1":"");const auto start=Clock::now();
   BrushOptions brush{64,50,BrushShape::Round};doc->beginStroke({0,0},0xff123456,brush);
   for(int y=0;y<1024;y+=32){doc->updateStroke({(y/32)%2?1023:0,y});doc->updateStroke({(y/32)%2?0:1023,y});}doc->commitStroke();
   const auto elapsed=std::chrono::duration<double,std::milli>(Clock::now()-start).count();const auto actual=doc->canvasPixels();if(iteration==0)expected=actual;else require(actual==expected,"Prepared whole stroke pixels mismatch");
   doc->undo();require(doc->canvasPixels()==before,"Prepared whole stroke Undo mismatch");doc->redo();require(doc->canvasPixels()==actual,"Prepared whole stroke Redo mismatch");doc->undo();
   std::cout<<"prepared_stroke background="<<(background>>24)<<" reference="<<reference<<" ms="<<elapsed<<"\n";
  }
 }
 _putenv_s("MOONSPRITE_BRUSH_PREPARED_REFERENCE","");std::cout<<"prepared_whole_stroke_pixels_undo_redo=pass\n";
}
static void coverageCacheOracle(){
 std::uint32_t random=177;std::size_t checked=0;
 for(std::size_t budget:{0,1,8,512})for(Pixel source:{Pixel(0),Pixel(0x80123456),Pixel(0xff123456)}){
  std::unordered_map<std::uint64_t,int> actual,expected;StrokeCoverageCache cache(actual,source,budget);
  for(int i=0;i<24000;++i){
   random=random*1664525u+1013904223u;const std::uint64_t index=i%3?random%2048:(std::uint64_t(random%3000)<<8)|(random&255);
   random=random*1664525u+1013904223u;const int amount=(random>>16)&255;const bool replaceEqual=i%5==0;
   const auto key=(index<<32)|source;const auto prior=expected.find(key);const bool wanted=prior==expected.end()||prior->second<amount||(replaceEqual&&prior->second==amount);
   if(wanted)expected[key]=amount;
   require(cache.claim(index,amount,replaceEqual)==wanted,"Cached coverage acceptance differs");require(cache.allocatedPages()<=budget,"Coverage cache exceeded page budget");
   if(i%257==0){require(actual==expected,"Coverage was not published immediately");cache.clear();}
   ++checked;
  }
  require(actual==expected,"Coverage cache final state differs");
  // Existing packed keys alias index+2^32; the memo must preserve that rule.
  cache.clear();require(cache.claim(0,255,false)==(expected.find(source)==expected.end()||expected.at(source)<255),"Coverage packed index seed");
  require(!cache.claim(std::uint64_t(1)<<32,255,false),"Coverage packed index alias differs");
 }
 std::cout<<"coverage_cache_claims="<<checked<<" bounded_reference_equivalence=pass\n";
}
static void dynamicOrbitOracle(bool cacheOnly=false){
 for(bool gradient:{false,true})for(bool erase:{false,true}){
  auto doc=std::make_unique<Document>(fixture(256,1,1));const auto before=doc->canvasPixels();std::vector<Pixel> expected;
  for(bool reference:{true,false}){_putenv_s("MOONSPRITE_DYNAMIC_CACHE_REFERENCE",reference?"1":"");_putenv_s("MOONSPRITE_DYNAMIC_ORBIT_REFERENCE",reference&&!cacheOnly?"1":"");_putenv_s("MOONSPRITE_BRUSH_PREPARED_REFERENCE",reference&&!cacheOnly?"1":"");_putenv_s("MOONSPRITE_DYNAMIC_COVERAGE_REFERENCE",reference&&!cacheOnly?"1":"");const auto start=Clock::now();
   BrushOptions brush{64,50,BrushShape::Round};doc->beginStroke({64,80},erase?0:0xff123456,brush,nullptr,0,nullptr,false);doc->configureStrokeDynamics(brush,nullptr,0x80123456,0xffabcdef,0);
   for(int i=0;i<20;++i){const Point p=cacheOnly?Point{i%2?212:32,30+i*8}:Point{64+i*4,80+i*2};doc->updateDynamicStroke(p,{p.x,p.y,64-i%3,30+i%5,double(i),gradient?std::optional<double>{double(i)/20}:std::nullopt},i==0);}doc->commitStroke();
   const auto ms=std::chrono::duration<double,std::milli>(Clock::now()-start).count();auto actual=doc->canvasPixels();if(reference)expected=actual;else require(actual==expected,"Dynamic identity orbit changed pixels");doc->undo();require(doc->canvasPixels()==before,"Dynamic orbit Undo mismatch");doc->redo();require(doc->canvasPixels()==expected,"Dynamic orbit Redo mismatch");doc->undo();
   std::cout<<"dynamic64 gradient="<<gradient<<" erase="<<erase<<" reference="<<reference<<" ms="<<ms<<"\n";
  }
 }
 _putenv_s("MOONSPRITE_DYNAMIC_CACHE_REFERENCE","");_putenv_s("MOONSPRITE_DYNAMIC_ORBIT_REFERENCE","");_putenv_s("MOONSPRITE_BRUSH_PREPARED_REFERENCE","");_putenv_s("MOONSPRITE_DYNAMIC_COVERAGE_REFERENCE","");std::cout<<"dynamic64_pixels_undo_redo=pass\n";
}
static void dynamicCacheMixedOracle(){
 for(auto ink:{InkMode::Simple,InkMode::CopyAlphaColor,InkMode::LockAlpha})for(bool erase:{false,true}){
  auto doc=std::make_unique<Document>(fixture(128,1,1));doc->previewSelection(SelectionMask{3,4,119,117,{}});const auto before=doc->canvasPixels();std::vector<Pixel> expected;
  BrushOptions brush{64,50,ink==InkMode::CopyAlphaColor?BrushShape::Square:BrushShape::Round};brush.ink=ink;brush.dither=true;brush.ditherStage=8;
  const std::vector<BrushPathPoint> path{{-12,2,64,30,0,{}},{116,16,60,70,33,.2},{8,80,64,70,90,{}},{132,112,48,20,17,{}},{4,4,32,90,0,.8},{96,64,64,50,0,{}}};
  for(bool reference:{true,false}){
   _putenv_s("MOONSPRITE_DYNAMIC_CACHE_REFERENCE",reference?"1":"");
   auto draw=[&]{doc->beginStroke({path[0].x,path[0].y},erase?0:0x80123456,brush,nullptr,0,nullptr,false);doc->configureStrokeDynamics(brush,nullptr,0x00123456,0xffabcdef,0);doc->paintAlignedStrokePath(path,false);};
   draw();const auto live=doc->canvasPixels();if(reference)expected=live;else require(live==expected,"Mixed dynamic cache live pixels differ");doc->cancelStroke();require(doc->canvasPixels()==before&&doc->historyPosition()==0,"Dynamic cache cancel retained state");
   draw();doc->commitStroke();require(doc->canvasPixels()==expected,"Dynamic cache restart/commit differs");doc->undo();require(doc->canvasPixels()==before,"Mixed cache Undo differs");doc->redo();require(doc->canvasPixels()==expected,"Mixed cache Redo differs");doc->undo();
  }
 }
 _putenv_s("MOONSPRITE_DYNAMIC_CACHE_REFERENCE","");std::cout<<"dynamic_cache_mixed_gradient_dither_selection_inks_cancel_undo_redo=pass\n";
}
static void dynamicSpanOracle(){
 for(auto ink:{InkMode::Simple,InkMode::CopyAlphaColor,InkMode::LockAlpha})for(bool erase:{false,true})for(bool complex:{false,true})for(auto shape:{BrushShape::Round,BrushShape::Square}){
  auto doc=std::make_unique<Document>(fixture(128,1,1));if(complex)doc->previewSelection(SelectionMask{3,4,119,117,{}});const auto before=doc->canvasPixels();std::vector<Pixel> expected;
  BrushOptions brush{64,50,shape};brush.ink=ink;brush.dither=complex;brush.ditherStage=8;
  for(bool reference:{true,false}){_putenv_s("MOONSPRITE_DYNAMIC_SPAN_REFERENCE",reference?"1":"");
   auto draw=[&]{doc->beginStroke({-12,8},erase?0:0x80123456,brush,nullptr,0,nullptr,false);doc->configureStrokeDynamics(brush,nullptr,0x00123456,0xffabcdef,0);
    for(int i=0;i<20;++i){const Point p{i%2?136:-8,4+i*6};const int size=i<8?64:i<12?32:64,opacity=i%6==0?0:i%4==0?80:30;doc->updateDynamicStroke(p,{p.x,p.y,size,opacity,i<12?0.:33.,{}},i==0);}
   };
   const auto start=Clock::now();draw();const auto ms=std::chrono::duration<double,std::milli>(Clock::now()-start).count();const auto live=doc->canvasPixels();if(reference)expected=live;else require(live==expected,"Dynamic span live pixels differ");doc->cancelStroke();require(doc->canvasPixels()==before,"Dynamic span cancel differs");
   draw();doc->commitStroke();require(doc->canvasPixels()==expected,"Dynamic span commit differs");doc->undo();require(doc->canvasPixels()==before,"Dynamic span Undo differs");doc->redo();require(doc->canvasPixels()==expected,"Dynamic span Redo differs");doc->undo();
   if(ink==InkMode::Simple&&!complex&&shape==BrushShape::Round)std::cout<<"dynamic_span erase="<<erase<<" reference="<<reference<<" ms="<<ms<<"\n";
  }
 }
 _putenv_s("MOONSPRITE_DYNAMIC_SPAN_REFERENCE","");std::cout<<"dynamic_span_sizes_angles_opacity_dither_selection_inks_cancel_undo_redo=pass\n";
}
static void dynamicRowsOracle(){
 for(int size:{1,16,64})for(auto ink:{InkMode::Simple,InkMode::CopyAlphaColor,InkMode::LockAlpha})for(bool erase:{false,true})for(bool sparse:{false,true}){
  auto doc=sparse?std::make_unique<Document>(137,137):std::make_unique<Document>(fixture(137,1,1));const auto before=doc->canvasPixels();std::vector<std::vector<Pixel>> expected;
  BrushOptions brush{size,50,ink==InkMode::CopyAlphaColor?BrushShape::Square:BrushShape::Round};brush.ink=ink;
  for(bool reference:{true,false}){_putenv_s("MOONSPRITE_DYNAMIC_ROWS_REFERENCE",reference?"1":"");
   doc->beginStroke({64,63},erase?0:0x80123456,brush,nullptr,0,nullptr,false);doc->configureStrokeDynamics(brush,nullptr,0xff000000,0xffffffff,0);
   const auto started=Clock::now();std::size_t checkpoint=0;double first=0;
   for(int i=0;i<35;++i){const Point p=i<27?Point{64+i,63+i/2}:Point{i%2?156:-16,15+(i-27)*17};
    const int opacity=i<27?50:i%3==0?0:i%3==1?100:1;
    doc->updateDynamicStroke(p,{p.x,p.y,size,opacity,33,{}},i==0);
    if(!i)first=std::chrono::duration<double,std::milli>(Clock::now()-started).count();
    const auto actual=doc->canvasPixels();if(reference)expected.push_back(actual);else require(actual==expected[checkpoint],"Dynamic rows live checkpoint mismatch");++checkpoint;
   }
   const auto after=doc->canvasPixels();doc->commitStroke();doc->undo();require(doc->canvasPixels()==before,"Dynamic rows Undo mismatch");doc->redo();require(doc->canvasPixels()==after,"Dynamic rows Redo mismatch");doc->undo();
   doc->beginStroke({64,63},erase?0:0x80123456,brush,nullptr,0,nullptr,false);doc->configureStrokeDynamics(brush,nullptr,0,0,0);doc->updateDynamicStroke({64,63},{64,63,size,50,33,{}},true);doc->cancelStroke();require(doc->canvasPixels()==before,"Dynamic rows cancel mismatch");
   if(size==64&&ink==InkMode::Simple&&!erase)std::cout<<"dynamic_rows sparse="<<sparse<<" reference="<<reference<<" first_stamp_ms="<<first<<"\n";
  }
 }
 _putenv_s("MOONSPRITE_DYNAMIC_ROWS_REFERENCE","");std::cout<<"dynamic_rows_first_slow_fast_sparse_inks_opacity_checkpoints_cancel_undo_redo=pass\n";
}
static void orbitVisitorOracle(){
 std::uint64_t checked=0;
 for(int flags=0;flags<32;++flags)for(auto mode:{repeat::Mode::Off,repeat::Mode::X,repeat::Mode::Y,repeat::Mode::Both})for(auto dimensions:{Point{1,1},Point{7,9},Point{64,33}})for(auto center:{SymmetryCenter{0,0},SymmetryCenter{3.5,4.5},SymmetryCenter{2.25,7.75},SymmetryCenter{-20.5,100.5}}){
  SymmetryAxes axes{bool(flags&1),bool(flags&2),bool(flags&4),bool(flags&8),bool(flags&16)};
  _putenv_s("MOONSPRITE_PIXEL_ORBIT_REFERENCE","");const BrushPixelOrbit orbit(dimensions.x,dimensions.y,axes,center,mode);
  for(int y=-70;y<=80;y+=7)for(int x=-65;x<=90;x+=9){auto expected=referenceSymmetryPoints({x,y},dimensions.x,dimensions.y,axes,center,mode==repeat::Mode::Off);
   for(auto& p:expected){const auto local=repeat::wrap({double(p.x),double(p.y)},dimensions.x,dimensions.y,mode);p={int(local.x),int(local.y)};}
   expected.erase(std::remove_if(expected.begin(),expected.end(),[&](auto p){return p.x<0||p.y<0||p.x>=dimensions.x||p.y>=dimensions.y;}),expected.end());
   std::vector<SymmetryPixel> actual;orbit.visit({x,y},[&](auto p){actual.push_back(p);});require(actual.size()==expected.size(),"Orbit visitor changed count/wrapped multiplicity");
   for(std::size_t i=0;i<actual.size();++i)require(actual[i].x==expected[i].x&&actual[i].y==expected[i].y,"Orbit visitor changed point order/coordinates");++checked;
  }
 }
 std::cout<<"orbit_points_checked="<<checked<<" all32axes_4repeat_fractional_centers_order_duplicates=pass\n";
}
static void orbitStrokeOracle(){
 for(bool dynamic:{false,true})for(auto mode:{repeat::Mode::Off,repeat::Mode::X,repeat::Mode::Both})for(bool erase:{false,true}){
  auto doc=std::make_unique<Document>(fixture(96,1,1));doc->symmetryAxes={true,true,true,true,true};const auto before=doc->canvasPixels();std::vector<Pixel> expected;BrushOptions brush{32,37,BrushShape::Round};
  for(bool reference:{true,false}){_putenv_s("MOONSPRITE_PIXEL_ORBIT_REFERENCE",reference?"1":"");const auto started=Clock::now();
   doc->beginStroke({4,8},erase?0:0x80123456,brush,nullptr,0,nullptr,!dynamic,false,erase,mode);
   if(dynamic)doc->configureStrokeDynamics(brush,nullptr,0xff000000,0xffffffff,0);
   for(int i=0;i<12;++i){const Point p{i%2?92:4,8+i*7};if(dynamic)doc->updateDynamicStroke(p,{p.x,p.y,32,37+i%3,0,{}},i==0);else doc->updateStroke(p);}doc->commitStroke();
   const auto ms=std::chrono::duration<double,std::milli>(Clock::now()-started).count();const auto actual=doc->canvasPixels();if(reference)expected=actual;else require(actual==expected,"Orbit stroke pixels differ");doc->undo();require(doc->canvasPixels()==before,"Orbit stroke Undo differs");doc->redo();require(doc->canvasPixels()==expected,"Orbit stroke Redo differs");doc->undo();
   if(!erase)std::cout<<"orbit_stroke dynamic="<<dynamic<<" repeat="<<int(mode)<<" reference="<<reference<<" ms="<<ms<<"\n";
  }
 }
 _putenv_s("MOONSPRITE_PIXEL_ORBIT_REFERENCE","");std::cout<<"orbit_strokes_symmetry_repeat_paint_erase_undo_redo=pass\n";
}
static void orbitPreviewOracle(){
 PatternBrush image;image.width=3;image.height=2;image.intrinsicSize=true;image.coverage={255,128,64,255,0,192};image.colors={0x80123456,0xffabcdef,0,0x40aabbcc,0,0xff123456};
 for(auto mode:{repeat::Mode::Off,repeat::Mode::X,repeat::Mode::Y,repeat::Mode::Both})for(auto ink:{InkMode::Simple,InkMode::CopyAlphaColor,InkMode::LockAlpha})for(bool imageBrush:{false,true}){
  auto doc=std::make_unique<Document>(fixture(7,1,1));doc->symmetryAxes={true,true,true,true,true};BrushOptions brush{16,37,BrushShape::Round};brush.ink=ink;
  const auto before=doc->canvasPixels();std::unordered_map<std::size_t,Pixel> expected;std::vector<Pixel> expectedStroke;
  for(bool reference:{true,false}){_putenv_s("MOONSPRITE_PIXEL_ORBIT_REFERENCE",reference?"1":"");const auto preview=doc->brushPreview({-3,4},{11,3},0x80123456,brush,imageBrush?&image:nullptr,0,nullptr,true,mode);
   if(reference)expected=preview;else require(preview==expected,"Orbit preview image/ink/wrap multiplicity differs");require(doc->canvasPixels()==before,"Orbit preview mutated document");
   doc->beginStroke({-3,4},0x80123456,brush,imageBrush?&image:nullptr,0,nullptr,true,false,false,mode);doc->updateStroke({11,3});doc->commitStroke();const auto actual=doc->canvasPixels();
   if(reference)expectedStroke=actual;else require(actual==expectedStroke,"Orbit image ink stroke differs");doc->undo();require(doc->canvasPixels()==before,"Orbit image Undo differs");doc->redo();require(doc->canvasPixels()==expectedStroke,"Orbit image Redo differs");doc->undo();
  }
 }
 _putenv_s("MOONSPRITE_PIXEL_ORBIT_REFERENCE","");std::cout<<"orbit_preview_and_image_inks_tiny_canvas_wrap_multiplicity_undo_redo=pass\n";
}
static void complexSpanOracle(){
 for(int flags:{1,3,16,31})for(auto mode:{repeat::Mode::Off,repeat::Mode::Both})for(auto ink:{InkMode::Simple,InkMode::CopyAlphaColor,InkMode::LockAlpha})for(bool erase:{false,true}){
  auto doc=std::make_unique<Document>(fixture(65,1,1));doc->symmetryAxes={bool(flags&1),bool(flags&2),bool(flags&4),bool(flags&8),bool(flags&16)};doc->setSymmetryCenter({30.5,32.25});
  const auto before=doc->canvasPixels();std::vector<std::vector<Pixel>> expected;BrushOptions brush{32,50,flags==16?BrushShape::Square:BrushShape::Round};brush.ink=ink;brush.dither=flags==31;brush.ditherStage=7;
  if(flags==31)doc->previewSelection(SelectionMask{3,4,57,58,{}});
  for(bool reference:{true,false}){_putenv_s("MOONSPRITE_COMPLEX_SPAN_REFERENCE",reference?"1":"");const auto start=Clock::now();
   doc->beginStroke({-3,4},erase?0:0x80123456,brush,nullptr,0,nullptr,false,false,erase,mode);doc->configureStrokeDynamics(brush,nullptr,0xff000000,0xffffffff,0);
   for(int i=0;i<10;++i){const Point p{i%2?70:-5,4+i*6};const int size=i<6?32:24,opacity=i%4==0?75:i%3==0?0:30;
    doc->updateDynamicStroke(p,{p.x,p.y,size,opacity,i<7?0.:33.,{}},i==0);const auto actual=doc->canvasPixels();if(reference)expected.push_back(actual);else require(actual==expected[i],"Complex overlap live pixels differ");
   }
   const auto ms=std::chrono::duration<double,std::milli>(Clock::now()-start).count();const auto actual=doc->canvasPixels();doc->commitStroke();doc->undo();require(doc->canvasPixels()==before,"Complex overlap Undo differs");doc->redo();require(doc->canvasPixels()==actual,"Complex overlap Redo differs");doc->undo();
   doc->beginStroke({5,4},erase?0:0x80123456,brush,nullptr,0,nullptr,false,false,erase,mode);doc->configureStrokeDynamics(brush,nullptr,0,0,0);doc->updateDynamicStroke({5,4},{5,4,32,50,0,{}},true);doc->updateDynamicStroke({60,45},{60,45,32,50,0,{}});doc->cancelStroke();require(doc->canvasPixels()==before,"Complex overlap cancel differs");
   if(flags==3&&ink==InkMode::Simple&&!erase)std::cout<<"complex_span repeat="<<int(mode)<<" reference="<<reference<<" ms="<<ms<<"\n";
  }
 }
 _putenv_s("MOONSPRITE_COMPLEX_SPAN_REFERENCE","");std::cout<<"complex_span_symmetry_tiling_seams_dither_selection_inks_live_cancel_undo_redo=pass\n";
}
static void styleExtremaOracle(bool saturationOnly=false){
 timeline::Surface surface;surface.width=197;surface.height=173;surface.offsetX=-7;surface.offsetY=9;surface.pixels.resize(197*173);std::uint32_t random=91;
 for(int fixtureKind=0;fixtureKind<(saturationOnly?3:1);++fixtureKind){
 for(auto& p:surface.pixels){random=random*1664525u+1013904223u;p=(random&0xffffff)|((fixtureKind==1?255u:fixtureKind==2?0u:random%3?random%256:0)<<24);}
 auto read=[&](int x,int y){return raster::readWorld(surface,x,y);};
 for(int effect=0;effect<8;++effect){timeline::ColorOverlayStyle style;style.shadow.enabled=effect==0||effect==4||effect==7;style.shadow.blur=effect==7?3:16;style.shadow.offsetX=-11;style.shadow.offsetY=9;style.innerGlow.enabled=effect==1||effect==4||effect==7;style.innerGlow.size=effect==7?21:12;
  style.stroke.enabled=effect>=2;style.stroke.kernel=effect==5?2:effect==6?3:1;style.stroke.directions=effect==5?24:effect==6?66:255;style.stroke.size=9;style.stroke.position=effect==2?0:effect==3?1:2;std::shared_ptr<const StyleCoverage> expected;
  for(int iteration=0;iteration<(saturationOnly?4:2);++iteration){const bool reference=saturationOnly?(iteration==0||iteration==3):iteration==0;_putenv_s("MOONSPRITE_STYLE_EXTREMA_REFERENCE",reference&&!saturationOnly?"1":"");_putenv_s("MOONSPRITE_STYLE_SATURATION_REFERENCE",reference?"1":"");const auto start=Clock::now();const auto actual=prepareStyleCoverage(surface,-12,3,224,192,style,read);const auto ms=std::chrono::duration<double,std::milli>(Clock::now()-start).count();require(bool(actual),"Extrema fixture not admitted");
   if(reference)expected=actual;else require(actual->shadow==expected->shadow&&actual->glow==expected->glow&&actual->outside==expected->outside&&actual->inside==expected->inside,"Selective extrema changed exact coverage");
   std::cout<<"style_extrema fixture="<<fixtureKind<<" effect="<<effect<<" reference="<<reference<<" ms="<<ms<<"\n";
  }
 }
 }
 _putenv_s("MOONSPRITE_STYLE_SATURATION_REFERENCE","");_putenv_s("MOONSPRITE_STYLE_EXTREMA_REFERENCE","");std::cout<<"style_extrema_shadow_glow_stroke_mixed_radii_exact_coverage=pass\n";
}
static void styleRegionOracle(){
 for(int effect=0;effect<5;++effect){
  Document doc(384,384);doc.beginStroke({193,181},0x80123456,{24,100,BrushShape::Square});doc.updateStroke({203,195});doc.commitStroke();
  timeline::ColorOverlayStyle style;style.shadow.enabled=effect==0||effect==4;style.shadow.blur=16;style.shadow.offsetX=-11;style.shadow.offsetY=9;style.innerGlow.enabled=effect==1||effect==4;style.innerGlow.size=12;
  style.stroke.enabled=effect>=2;style.stroke.kernel=1;style.stroke.directions=255;style.stroke.size=9;style.stroke.position=effect==2?0:effect==3?1:2;
  require(doc.beginLayerStyle()&&doc.commitLayerStyle(style),"Style region setup failed");std::vector<Pixel> expected;std::size_t fullBytes=0;
  for(bool reference:{true,false}){_putenv_s("MOONSPRITE_STYLE_COVERAGE_REGION_REFERENCE",reference?"1":"");StyleCoverageScope::Store store;StyleCoverageScope scope(store);const auto start=Clock::now();
   const auto actual=compositeNormalRegion(doc.timeline(),doc.frame().id,{0,0,384,384});const auto ms=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
   if(reference){expected=actual;fullBytes=store.bytes;}else{require(actual==expected,"Cropped style coverage changed full pixels");require(store.bytes<fullBytes,"Sparse style coverage did not reduce retained bytes");}
   std::cout<<"style_region effect="<<effect<<" reference="<<reference<<" ms="<<ms<<" coverage_bytes="<<store.bytes<<"\n";
   const auto patch=compositeNormalRegion(doc.timeline(),doc.frame().id,{181,169,50,53});for(int y=0;y<53;++y)for(int x=0;x<50;++x)require(patch[y*50+x]==expected[(169+y)*384+181+x],"Style coverage clipped patch differs");
  }
 }
 _putenv_s("MOONSPRITE_STYLE_COVERAGE_REGION_REFERENCE","");std::cout<<"style_region_shadow_glow_stroke_full_and_patch_pixels=pass\n";
}
static void blendPerformanceOracle(){std::vector<Pixel> source(8192),destination(8192);std::uint32_t random=123;for(std::size_t i=0;i<source.size();++i){random=random*1664525+1013904223;source[i]=i%4?random:random&0xffffff;destination[i]=random^0x79abcdef;}const auto start=Clock::now();std::uint64_t hash=0;for(int mode=0;mode<24;++mode)for(int iteration=0;iteration<16;++iteration){auto row=destination;blendLayerRow(row.data(),source.data(),row.size(),iteration%2?.37:1,LayerBlendMode(mode));for(auto p:row)hash=(hash*1099511628211ull)^p;}std::cout<<"blend24_hash="<<hash<<" elapsed_ms="<<std::chrono::duration<double,std::milli>(Clock::now()-start).count()<<"\n";}
static void stylePerformanceOracle(){
 constexpr int size=96;std::vector<Pixel> pixels(size*size);std::uint32_t random=17;for(int y=0;y<size;++y)for(int x=0;x<size;++x){random=random*1664525+1013904223;pixels[y*size+x]=(x>20&&x<76&&y>20&&y<76)?random:0;}
 auto read=[&](int x,int y){return x>=0&&y>=0&&x<size&&y<size?pixels[y*size+x]:Pixel(0);};std::uint64_t hash=1469598103934665603ull;const auto start=Clock::now();
 for(int effect=0;effect<8;++effect)for(int variant=0;variant<3;++variant){timeline::ColorOverlayStyle style;style.overlayEnabled=effect==0||effect==7;style.gradientEnabled=effect==1||effect==7;style.gradientMapEnabled=effect==2;style.shadow.enabled=effect==3||effect==7;style.innerGlow.enabled=effect==4||effect==7;style.stroke.enabled=effect==5||effect==6||effect==7;style.gradientAngle=37+variant*51;style.gradientDither=variant;style.shadow.blur=8+variant*4;style.shadow.offsetX=3;style.shadow.offsetY=-2;style.shadow.smart=variant==2;style.innerGlow.size=5+variant;style.stroke.size=4;style.stroke.smartHue=variant==1;style.stroke.followOpacity=variant==2;style.stroke.position=variant;LayerStyleSampler sampler(style);for(int y=0;y<size;++y)for(int x=0;x<size;++x){LayerStyleParts parts;const auto p=sampler.sample(read(x,y),x,y,0,0,size,size,read,&parts);hash=(hash^p)*1099511628211ull;for(auto part:parts)hash=(hash^part)*1099511628211ull;}}
 std::cout<<"styles_all_parts_hash="<<hash<<" elapsed_ms="<<std::chrono::duration<double,std::milli>(Clock::now()-start).count()<<"\n";
}
static void styledBrushFeedbackOracle(){
 for(int effect=0;effect<4;++effect){
  Document doc(16,16);BrushOptions block;block.size=7;doc.beginStroke({8,8},0xffffffff,block);doc.commitStroke();
  timeline::ColorOverlayStyle style;style.stroke.enabled=effect<2;style.stroke.position=effect;style.stroke.size=2;style.stroke.color=0xff000000;style.shadow.enabled=effect==2;style.shadow.offsetX=2;style.shadow.offsetY=1;style.shadow.blur=2;style.innerGlow.enabled=effect==3;style.innerGlow.size=3;
  require(doc.beginLayerStyle()&&doc.commitLayerStyle(style),"Styled brush fixture");
  const auto history=doc.historySize(),revision=doc.contentRevision();const auto before=doc.canvasPixels();
  const auto replacements=doc.brushPreview({8,8},{8,8},0xff3366cc,{});const auto feedback=brushFeedbackComposite(doc,{8,8,1,1},replacements);
  require(doc.historySize()==history&&doc.contentRevision()==revision&&doc.canvasPixels()==before,"Brush feedback mutated document");
  doc.beginStroke({8,8},0xff3366cc);doc.commitStroke();const auto expected=compositeNormalRegion(doc.timeline(),doc.frame().id,{8,8,1,1});
  require(feedback==expected,"Styled brush preview lost neighboring source pixels");
 }
 std::cout<<"styled_brush_feedback=pass\n";
}

static void selectionReference(bool enabled){
 if(std::getenv("MOONSPRITE_SYMMETRY_RASTER_CHECK")){_putenv_s("MOONSPRITE_SYMMETRY_RASTER_REFERENCE",enabled?"1":"");return;}
 _putenv_s("MOONSPRITE_SYMMETRY_ORBIT_REFERENCE",enabled?"1":"");_putenv_s("MOONSPRITE_IMAGE_ORBIT_REFERENCE",enabled?"1":"");
 if(std::getenv("MOONSPRITE_SYMMETRY_PERFORMANCE_CHECK"))return;
 _putenv_s("MOONSPRITE_SELECTION_MASK_REFERENCE",enabled?"1":"");
 _putenv_s("MOONSPRITE_SELECTION_RASTER_REFERENCE",enabled?"1":"");
}
static void selectionMaskOracle(){
 std::uint32_t random=1829;auto next=[&]{random=random*1664525u+1013904223u;return random;};
 for(int n=0;n<1500;++n){
  auto make=[&]()->std::optional<SelectionMask>{if(next()%13==0)return {};SelectionMask m{int(next()%43)-21,int(next()%43)-21,int(next()%29)+1,int(next()%27)+1,{}};if(next()%3){m.mask.resize(std::size_t(m.width)*m.height);for(auto& v:m.mask)v=next()%5==0?2:next()%3==0?0:1;}return m;};
  const auto a=make(),b=make();
  for(int mode=0;mode<4;++mode){selectionReference(true);const auto expected=combineSelection(a,b,mode);selectionReference(false);require(selectionEqual(expected,combineSelection(a,b,mode)),"Selection combination changed mask/bounds");}
  if(a){selectionReference(true);const auto expected=trimSelection(*a);selectionReference(false);require(selectionEqual(expected,trimSelection(*a)),"Trim changed exact mask bytes");}
 }
 for(int width:{1,2,9,131})for(int height:{1,3,17})for(double radius:{0.,.25,1.,4.,17.})for(int y=-7;y<height+8;++y)for(int x=-7;x<width+8;++x){const std::optional<SelectionMask> mask=SelectionMask{-3,5,width,height,{}};const double px=x-3+.25,py=y+5+.5;selectionReference(true);const auto expected=selectionContentHit(mask,px,py,radius);selectionReference(false);require(selectionContentHit(mask,px,py,radius)==expected,"Rectangle border hit mismatch");}
 for(bool reference:{true,false}){selectionReference(reference);const std::optional<SelectionMask> mask=SelectionMask{0,0,4096,4096,{}};const auto start=Clock::now();int hits=0;for(int i=0;i<400;++i)hits+=selectionContentHit(mask,2048+(i%10)*.25,2048,40);require(hits==800,"Large rectangle interior hit");std::cout<<"selection_hit reference="<<reference<<" ms="<<std::chrono::duration<double,std::milli>(Clock::now()-start).count()<<"\n";}
 SelectionMask membership{-7,9,192,144,{}};membership.mask.resize(192*144);for(std::size_t i=0;i<membership.mask.size();++i)membership.mask[i]=i%5==0?2:i%7!=0;const std::optional<SelectionMask> optionalMembership=membership;for(int y=-2;y<149;++y)for(int x=-12;x<190;++x)require(selectionContains(membership,x,y)==selectionContains(optionalMembership,x,y),"Direct mask query changed membership");
 for(bool reference:{true,false,false,true}){const auto start=Clock::now();std::size_t hits=0;for(int y=9;y<153;++y)for(int x=-7;x<185;++x)hits+=reference?selectionContains(std::optional<SelectionMask>{membership},x,y):selectionContains(membership,x,y);std::cout<<"selection_membership reference="<<reference<<" hits="<<hits<<" ms="<<std::chrono::duration<double,std::milli>(Clock::now()-start).count()<<"\n";}
 SelectionMask large{0,0,1024,1024,{}};large.mask.resize(1024*1024,1);for(int y=1;y<1023;++y)for(int x=1;x<1023;++x)if((x+y)%7==0)large.mask[y*1024+x]=0;
 SelectionMask distant{2500,2100,256,256,{}};std::optional<SelectionMask> expected;
 for(bool reference:{true,false,false,true}){selectionReference(reference);const auto start=Clock::now();auto actual=combineSelection(large,distant,2);const auto ms=std::chrono::duration<double,std::milli>(Clock::now()-start).count();if(!expected)expected=actual;else require(selectionEqual(expected,actual),"Large subtract changed result");std::cout<<"selection_mask operation=distant_subtract reference="<<reference<<" ms="<<ms<<"\n";}
 selectionReference(false);std::cout<<"selection_masks_random1500_all_combine_trim_bytes=pass\n";
}
static void selectionRasterOracle(){
 SelectionClipboard source;source.width=37;source.height=29;source.mask.resize(37*29);source.pixels.resize(37*29);for(std::size_t i=0;i<source.mask.size();++i){source.mask[i]=i%7!=0;source.pixels[i]=(Pixel(i%256)<<24)|Pixel(i*7919&0xffffff);}
 for(int n=0;n<192;++n){SelectionTransform t{(n%3==0?-.5:2.25),double(n%7)-3.5,double(17+n%47),double(15+n%31)};t.flipHorizontal=n%2;t.flipVertical=n%3==0;if(n%5==0)t.flipOriginX=t.x;if(n%7==0)t.flipOriginY=t.y;
  if(n%4==1){t.angle=(n%8==1?33:90);t.shearX=n%3==0?7.25:0;t.shearY=n%5==0?-4.5:0;}
  if(n%4==2)t.quad=std::array<TransformPoint,4>{{{-2.25,1.5},{39.25,-3},{43.5,36.25},{-7.5,29.25}}};
  if(n%4==3)t.angle=n%3==0?360:-360;
  for(bool row:{false,true})for(bool geometry:{false,true})for(bool clip:{false,true}){
   auto collect=[&]{std::vector<TransformCell> result;forEachFloatingTransformCell(source,t,64,53,geometry,clip,[&](const auto& cell){result.push_back(cell);},row);return result;};
   selectionReference(true);const auto expected=collect();selectionReference(false);const auto actual=collect();require(expected.size()==actual.size(),"Selection raster cell count");for(std::size_t i=0;i<expected.size();++i)require(expected[i].x==actual[i].x&&expected[i].y==actual[i].y&&expected[i].sourceOffset==actual[i].sourceOffset&&expected[i].value==actual[i].value,"Selection raster changed sampling/order");
  }
 }
 source.width=512;source.height=384;source.mask.assign(512*384,1);source.pixels.assign(512*384,0x8055aacc);
 for(int mode=0;mode<2;++mode){SelectionTransform t{1.25,2.5,800,600};if(mode)t.quad=std::array<TransformPoint,4>{{{1.25,2.5},{790.25,-20.5},{820.5,590.25},{-17,610.5}}};std::uint64_t expected=0;
  for(bool reference:{true,false,false,true}){selectionReference(reference);std::uint64_t hash=1;const auto start=Clock::now();forEachFloatingTransformCell(source,t,1024,1024,false,true,[&](const auto& cell){hash=(hash*1099511628211ull)^cell.sourceOffset;},true);const auto ms=std::chrono::duration<double,std::milli>(Clock::now()-start).count();if(!expected)expected=hash;require(expected==hash,"Large raster sampling mismatch");std::cout<<"selection_raster mode="<<mode<<" reference="<<reference<<" ms="<<ms<<"\n";}
 }
 selectionReference(false);std::cout<<"selection_raster_axis_quad_rotation_shear_flips_clip_order=pass\n";
}

static void symmetryKernelOracle(){
 std::uint64_t checked=0;
 for(int flags=0;flags<32;++flags)for(auto center:{SymmetryCenter{0,0},SymmetryCenter{3.5,4.5},SymmetryCenter{2.25,7.75},SymmetryCenter{-20.5,100.5}})for(bool clip:{false,true}){
  const SymmetryAxes axes{bool(flags&1),bool(flags&2),bool(flags&4),bool(flags&8),bool(flags&16)};selectionReference(false);const SymmetryPointOrbit orbit(64,53,axes,center,clip);
  for(int y=-35;y<91;y+=3)for(int x=-37;x<87;x+=3){const auto expected=referenceSymmetryPoints({x,y},64,53,axes,center,clip);std::vector<SymmetryPixel> actual;orbit.visit({x,y},[&](auto p){actual.push_back(p);});require(expected.size()==actual.size(),"Prepared symmetry count");for(std::size_t i=0;i<actual.size();++i)require(actual[i].x==expected[i].x&&actual[i].y==expected[i].y,"Prepared symmetry coordinates/order");const auto wrapped=symmetryPoints({x,y},64,53,axes,center,clip);require(wrapped.size()==expected.size(),"Symmetry vector wrapper count");for(std::size_t i=0;i<wrapped.size();++i)require(wrapped[i].x==expected[i].x&&wrapped[i].y==expected[i].y,"Symmetry vector wrapper order");++checked;}
 }
 std::cout<<"symmetry_prepared_points_checked="<<checked<<" all32axes_fractional_clip_order=pass\n";
 SelectionClipboard source;source.width=11;source.height=9;source.pixels.resize(99);source.mask.resize(99);SelectionMask selected{-3,7,11,9,{}};selected.mask.resize(99);for(std::size_t i=0;i<99;++i){source.pixels[i]=(Pixel(i%4?128:255)<<24)|Pixel(i*7919);source.mask[i]=selected.mask[i]=i%7!=0;}
 for(int flags=1;flags<32;++flags)for(auto center:{SymmetryCenter{15.5,16},SymmetryCenter{15.25,16.75}})for(int mode=0;mode<5;++mode){const SymmetryAxes axes{bool(flags&1),bool(flags&2),bool(flags&4),bool(flags&8),bool(flags&16)};std::vector<SymmetryRotationWrite> expected;std::optional<SelectionMask> expectedMask;
  for(bool reference:{true,false}){selectionReference(reference);std::vector<SymmetryRotationWrite> actual;std::optional<SelectionMask> mask;auto write=[&](int x,int y,Pixel value){actual.push_back({x,y,value});};SelectionTransform target{1.25,5.5,17,14};
   if(mode==0){symmetryContentTranslation(source,selected,{2,10},{5,-2},32,33,axes,center,write);mask=translateSymmetrySelection(selected,{2,10},{5,-2},32,33,axes,center,false);}
   if(mode==1){target.flipHorizontal=true;symmetryContentScale(source,selected,target,32,33,axes,center,write);mask=symmetryScaleSelection(source,selected,target,32,33,axes,center);}
   if(mode>=2){target.width=11;target.height=9;target.angle=33;if(mode==3)target=shearSelectionTransform(target,{5,0},'s',{5,10},true);SelectionRotSpriteSource sampler(source);const auto raster=symmetryContentRotation(source,selected,target,32,33,axes,center,mode==4,&sampler);raster->each(write);mask=symmetryRotationSelection(source,selected,target,32,33,axes,center);}
   if(reference){expected=actual;expectedMask=mask;}else{require(expected.size()==actual.size()&&selectionEqual(mask,expectedMask),"Symmetry transforms mask/count");for(std::size_t i=0;i<actual.size();++i)require(actual[i].x==expected[i].x&&actual[i].y==expected[i].y&&actual[i].value==expected[i].value,"Symmetry transforms changed write order/alpha");}
  }
 }
 selectionReference(false);std::cout<<"symmetry_transform310_cases_order_alpha_fractional_center_masks=pass\n";
 for(bool reference:{true,false,false,true}){selectionReference(reference);const SymmetryPointOrbit orbit(1024,1024,{true,true,true,true,true},{512,512});std::uint64_t hash=1;const auto start=Clock::now();for(int y=0;y<384;++y)for(int x=0;x<512;++x)orbit.visit({x,y},[&](auto p){hash=(hash*1099511628211ull)^std::uint64_t(p.y*1024+p.x);});std::cout<<"symmetry_orbit reference="<<reference<<" hash="<<hash<<" ms="<<std::chrono::duration<double,std::milli>(Clock::now()-start).count()<<std::endl;}
 selectionReference(false);
}
static void symmetryMaskRasterOracle(){
 std::uint32_t random=37;auto next=[&]{random=random*1664525u+1013904223u;return random;};
 for(int test=0;test<768;++test){const int flags=test%32;const SymmetryAxes axes{bool(flags&1),bool(flags&2),bool(flags&4),bool(flags&8),bool(flags&16)};const SymmetryCenter center{(test%3==0?7.25:15.5),(test%5==0?24.75:17.)};SelectionMask selection{int(next()%35)-17,int(next()%31)-15,int(next()%15)+1,int(next()%13)+1,{}};if(test%3){selection.mask.resize(std::size_t(selection.width)*selection.height);for(auto& p:selection.mask)p=next()%5==0?2:next()%4!=0;}SelectionClipboard source;source.width=selection.width;source.height=selection.height;source.pixels.resize(std::size_t(source.width)*source.height,0x8055aacc);source.mask=selection.mask;if(source.mask.empty())source.mask.assign(source.pixels.size(),1);
  for(int mode=0;mode<5;++mode){std::optional<SelectionMask> expected;for(bool reference:{true,false}){_putenv_s("MOONSPRITE_SYMMETRY_RASTER_REFERENCE",reference?"1":"");SelectionTransform target{selection.x+.25,selection.y-.5,double(selection.width+3),double(selection.height+2)};std::optional<SelectionMask> actual;if(mode==0)actual=symmetrySelection(selection,32,35,axes,center);if(mode==1||mode==2)actual=translateSymmetrySelection(selection,{selection.x+selection.width/2,selection.y+selection.height/2},{7,-9},32,35,axes,center,mode==1);if(mode==3){target.flipHorizontal=true;actual=symmetryScaleSelection(source,selection,target,32,35,axes,center);}if(mode==4){target.angle=33;target=shearSelectionTransform(target,{3,0},'s',{4,8},true);actual=symmetryRotationSelection(source,selection,target,32,35,axes,center);}if(reference)expected=actual;else require(selectionEqual(expected,actual),"Direct symmetry union changed exact mask/bounds");}}
 }
 SelectionMask selected{96,112,512,384,{}};selected.mask.resize(512*384,1);for(std::size_t i=0;i<selected.mask.size();++i)if(i%11==0)selected.mask[i]=0;SelectionClipboard source;source.width=512;source.height=384;source.mask=selected.mask;source.pixels.assign(source.mask.size(),0x8055aacc);const SymmetryAxes axes{true,true,false,false,false};const SymmetryCenter center{512,512};
 for(int mode=0;mode<4;++mode){std::optional<SelectionMask> expected;for(bool reference:{true,false,false,true}){_putenv_s("MOONSPRITE_SYMMETRY_RASTER_REFERENCE",reference?"1":"");const auto start=Clock::now();std::optional<SelectionMask> actual;if(mode==0)actual=symmetrySelection(selected,1024,1024,axes,center);if(mode==1)actual=translateSymmetrySelection(selected,{160,180},{45,33},1024,1024,axes,center,false);if(mode==2)actual=symmetryScaleSelection(source,selected,{96,112,680,510},1024,1024,axes,center);if(mode==3)actual=symmetryRotationSelection(source,selected,{96,112,512,384,33},1024,1024,axes,center);const auto ms=std::chrono::duration<double,std::milli>(Clock::now()-start).count();if(reference)expected=actual;else require(selectionEqual(expected,actual),"Large symmetry raster changed mask");std::cout<<"symmetry_mask mode="<<mode<<" reference="<<reference<<" ms="<<ms<<std::endl;}}
 // Memory admission falls back to the established bounded-output algorithm.
 {raster_memory::Scope constrained(1024);_putenv_s("MOONSPRITE_SYMMETRY_RASTER_REFERENCE","");require(!SymmetrySelectionRaster::prepare(selected,1024,1024,axes,center,false),"Oversized scratch raster admitted");}
 _putenv_s("MOONSPRITE_SYMMETRY_RASTER_REFERENCE","");std::cout<<"symmetry_union_3840_random_cases_and_large_masks_exact=pass\n";
}
static void symmetryImageStrokeOracle(){
 PatternBrush image;image.width=37;image.height=29;image.intrinsicSize=true;image.coverage.resize(37*29);image.colors.resize(37*29);for(std::size_t i=0;i<image.coverage.size();++i){image.coverage[i]=i%5?255:100;image.colors[i]=((Pixel(i%3?128:255))<<24)|Pixel(i*7919&0xffffff);}
 for(auto repeatMode:{repeat::Mode::Off,repeat::Mode::Both})for(auto ink:{InkMode::Simple,InkMode::CopyAlphaColor,InkMode::LockAlpha})for(bool erase:{false,true}){
  std::vector<Pixel> expected;for(bool reference:{true,false}){selectionReference(reference);auto doc=std::make_unique<Document>(fixture(96,2,1));doc->selectLayer("L1");doc->setLayerOpacity(.63);doc->symmetryAxes={true,true,true,true,true};doc->setSymmetryCenter({47.5,46.25});SelectionMask mask{0,0,96,96,{}};mask.mask.resize(96*96,1);for(std::size_t i=0;i<mask.mask.size();++i)if(i%11==0)mask.mask[i]=0;doc->previewSelection(mask);const auto original=doc->canvasPixels();BrushOptions brush{37,53,BrushShape::Round};brush.ink=ink;brush.perfectPixels=true;const auto start=Clock::now();doc->beginStroke({4,8},erase?0:0x8099bbcc,brush,&image,0,nullptr,true,false,erase,repeatMode);for(int i=0;i<12;++i)doc->updateStroke({i%2?92:4,8+i*7});doc->commitStroke();const auto actual=doc->canvasPixels();if(reference)expected=actual;else require(actual==expected,"Image symmetry strokes changed alpha/order");doc->undo();require(doc->canvasPixels()==original,"Image symmetry Undo");doc->redo();require(doc->canvasPixels()==actual,"Image symmetry Redo");doc->undo();doc->beginStroke({44,45},0x8055bb22,brush,&image,0,nullptr,true,false,false,repeatMode);doc->updateStroke({52,55});doc->cancelStroke();require(doc->canvasPixels()==original,"Image symmetry cancel");std::cout<<"symmetry_image repeat="<<int(repeatMode)<<" ink="<<int(ink)<<" erase="<<erase<<" reference="<<reference<<" ms="<<std::chrono::duration<double,std::milli>(Clock::now()-start).count()<<std::endl;}
 }
 selectionReference(false);std::cout<<"symmetry_image37_alpha_inks_selection_perfect_wrap_cancel_undo_redo=pass\n";
}
static Document selectionScenario(int size,int scenario){
 auto d=fixture(size,2,1);auto state=d.timeline().state();state.layers[1].opacity=scenario? .67:1;state.layers[1].blendMode=scenario==5||scenario==6?"multiply":"normal";
 if(scenario==3||scenario==6){timeline::ColorOverlayStyle style;style.stroke.enabled=true;style.stroke.position=1;style.stroke.size=3;style.shadow.enabled=true;style.shadow.blur=3;style.shadow.offsetX=4;style.shadow.offsetY=-2;state.layers[1].layerStyles=style;}
 for(std::size_t i=0;i<state.cels[0].surface->pixels.size();++i){state.cels[0].surface->pixels[i]=0xff606060u|Pixel(i&255);state.cels[1].surface->pixels[i]=((i%11==0?0u:scenario?128u:255u)<<24)|Pixel(i*7919&0xffffff);}
 auto result=Document::fromImported(size,size,std::move(state),{},"selection-scenario",U"Selection scenario",std::make_shared<const std::vector<std::uint8_t>>());result.selectLayer("L1");if(scenario==2||scenario==6)result.setFloatingRepeat(repeat::Mode::Both);if(scenario==4||scenario==6)result.symmetryAxes={true,true,false,false,false};return result;
}
static std::vector<gfx::Color> selectionRendered(Document& doc,CanvasRenderer& renderer){
 renderer.sync(doc);const int size=doc.width();auto output=os::instance()->makeRgbaSurface(size,size);output->clear();ui::Graphics g(output);renderer.draw(g,{0,0,double(size),double(size)},1,gfx::rgba(43,73,111),gfx::rgba(43,73,111));std::vector<gfx::Color> result;result.reserve(std::size_t(size)*size);for(int y=0;y<size;++y)for(int x=0;x<size;++x)result.push_back(output->getPixel(x,y));return result;
}
static void symmetryShapeOracle(){
 for(auto kind:{ShapeKind::Line,ShapeKind::Rectangle,ShapeKind::RectangleOutline,ShapeKind::Ellipse,ShapeKind::EllipseOutline})for(auto repeatMode:{repeat::Mode::Off,repeat::Mode::Both})for(bool styled:{false,true}){
  std::vector<Pixel> expected;std::vector<gfx::Color> expectedDisplay;
  for(bool reference:{true,false}){selectionReference(reference);auto owned=std::make_unique<Document>(fixture(96,2,1));auto& doc=*owned;doc.selectLayer("L1");doc.symmetryAxes={true,true,true,true,true};doc.setSymmetryCenter({47.5,46.25});doc.setFloatingRepeat(repeatMode);doc.setLayerOpacity(.63);if(styled){timeline::ColorOverlayStyle style;style.stroke.enabled=true;style.stroke.size=2;style.stroke.position=1;style.shadow.enabled=true;style.shadow.blur=2;require(doc.beginLayerStyle()&&doc.commitLayerStyle(style),"Symmetry shape style");}SelectionMask mask{0,0,96,96,{}};mask.mask.resize(96*96,1);for(std::size_t i=0;i<mask.mask.size();++i)if(i%11==0)mask.mask[i]=0;doc.previewSelection(mask);const auto before=doc.canvasPixels();const auto history=doc.historySize();CanvasRenderer cache;
   require(doc.beginShapePreview(),"Symmetry shape capture");ShapeSpec spec;spec.kind=kind;spec.bounds={4,8,37,29};spec.start={-3,4};spec.end={54,37};spec.strokeWidth=3;spec.brush={16,53,BrushShape::Round};
   for(int i=0;i<3;++i){spec.bounds.x+=3;spec.end.x+=3;doc.updateShapePreview(spec,0x8055bb22);CanvasRenderer fresh;require(selectionRendered(doc,cache)==selectionRendered(doc,fresh),"Symmetry shape cached preview differs");}
   const auto displayed=selectionRendered(doc,cache);require(doc.commitShapePreview(),"Symmetry shape commit");const auto actual=doc.canvasPixels();if(reference){expected=actual;expectedDisplay=displayed;}else require(actual==expected&&displayed==expectedDisplay,"Symmetry shape alpha/display changed");require(doc.historySize()==history+1,"Symmetry shape history");doc.undo();require(doc.canvasPixels()==before,"Symmetry shape Undo");doc.redo();require(doc.canvasPixels()==actual,"Symmetry shape Redo");require(doc.beginShapePreview(),"Symmetry shape recapture");doc.updateShapePreview(spec,0);doc.cancelShapePreview();require(doc.canvasPixels()==actual,"Symmetry shape cancel");
  }
 }
 selectionReference(false);std::cout<<"symmetry_shape20_line_rectangle_ellipse_alpha_styles_repeat_live_undo_redo=pass\n";
}
static void selectionLargePerformance(){
 const bool copyCheck=std::getenv("MOONSPRITE_SELECTION_LARGE_COPY_CHECK")!=nullptr;
 for(int scenario:{0,1,2,3,4,5,6})for(int mode:{0,1,2,3,4}){
  if(copyCheck&&(scenario!=4||mode!=0))continue;
  std::vector<Pixel> expected;std::optional<SelectionMask> expectedMask;
  for(bool reference:{true,false,false,true}){selectionReference(reference);auto owned=std::make_unique<Document>(selectionScenario(copyCheck?1024:384,scenario));auto& doc=*owned;SelectionMask mask{64,72,192,144,{}};mask.mask.resize(192*144,1);for(int y=1;y<143;++y)for(int x=1;x<191;++x)if((x+y)%11==0)mask.mask[y*192+x]=0;if(copyCheck){mask={96,112,512,384,{}};mask.mask.resize(512*384,1);for(int y=1;y<383;++y)for(int x=1;x<511;++x)if((x+y)%11==0)mask.mask[y*512+x]=0;}doc.previewSelection(mask);
   const auto captureStart=Clock::now();require(doc.beginSelectionContentMove(false,false,0,0,Point{copyCheck?160:110,copyCheck?180:120},scenario==4&&mode==0,scenario==4&&mode==1,scenario==4&&mode==2,scenario==4&&mode==3),"Large selection capture");const auto captureMs=std::chrono::duration<double,std::milli>(Clock::now()-captureStart).count();auto target=*doc.floatingTransform();if(mode==0){target.x+=copyCheck?45:17;target.y+=copyCheck?33:13;}if(mode==1){target.width=256;target.height=210;}if(mode==2)target.angle=33;if(mode==3)target.shearX=40;if(mode==4)target.quad=std::array<TransformPoint,4>{{{62,70},{280,60},{292,280},{49,250}}};
   const auto start=Clock::now();doc.transformFloatingPaste(target,false);const auto updateMs=std::chrono::duration<double,std::milli>(Clock::now()-start).count();const auto selected=doc.selection();const auto renderStart=Clock::now();std::vector<Pixel> overlay;if(doc.floatingDeferred())overlay=doc.floatingOverlayRegion(copyCheck?PixelRegion{64,64,800,700}:PixelRegion{32,32,320,320});else overlay=doc.canvasPixels();const auto renderMs=std::chrono::duration<double,std::milli>(Clock::now()-renderStart).count();
   if(expected.empty()){expected=overlay;expectedMask=selected;}else require(overlay==expected&&selectionEqual(selected,expectedMask),"Large selection reference mismatch");doc.cancelFloatingPaste();std::cout<<"selection_large scenario="<<scenario<<" mode="<<mode<<" reference="<<reference<<" capture_ms="<<captureMs<<" update_ms="<<updateMs<<" render_ms="<<renderMs<<std::endl;
  }
 }
 selectionReference(false);std::cout<<"selection_large_35_scenarios_abba_exact_overlay_mask=pass\n";
}
static void selectionInteractionOracle(){
 selectionMaskOracle();selectionRasterOracle();
 for(int scenario=0;scenario<7;++scenario)for(int mode=0;mode<7;++mode)for(bool irregular:{false,true}){
  std::vector<Pixel> expectedPixels;std::vector<gfx::Color> expectedDisplay;std::optional<SelectionMask> expectedMask;
  for(bool reference:{true,false}){selectionReference(reference);auto owned=std::make_unique<Document>(selectionScenario(112,scenario));auto& doc=*owned;CanvasRenderer cache;const auto original=doc.canvasPixels();const auto displayBefore=selectionRendered(doc,cache);
   SelectionMask selected{13,17,37,29,{}};if(irregular){selected.mask.resize(37*29);for(int y=0;y<29;++y)for(int x=0;x<37;++x)selected.mask[y*37+x]=(x+y)%7!=0;}
   doc.previewSelection(selected);const auto history=doc.historySize();const bool copy=scenario%2==0;const bool symmetry=scenario==4||scenario==6;
   require(doc.beginSelectionContentMove(copy,false,0,0,Point{23,25},symmetry&&mode==0,symmetry&&mode==1,symmetry&&mode==2,symmetry&&mode==3),"Selection scenario capture");
   auto target=*doc.floatingTransform();target.x+=mode==0&&(scenario==2||scenario==6)?107:5;target.y+=7;
   if(mode==1){target.width=53;target.height=43;}if(mode==2||mode==6)target.angle=33;if(mode==3){target.shearX=13.5;target.shearY=-2.25;}if(mode==4)target.quad=std::array<TransformPoint,4>{{{11.25,20.5},{58,16.25},{63.5,57},{9,51.25}}};if(mode==5){target.width=53;target.flipHorizontal=true;target.flipVertical=true;}
   const auto start=Clock::now();
   for(int step=0;step<3;++step){auto moved=target;moved.x+=step;if(moved.quad)for(auto& p:*moved.quad)p.x+=step;doc.transformFloatingPaste(moved,mode==6);const auto rendered=selectionRendered(doc,cache);CanvasRenderer fresh;require(rendered==selectionRendered(doc,fresh),"Selection incremental display differs from fresh");}
   auto actualDisplay=selectionRendered(doc,cache);const auto mask=doc.selection();doc.commitFloatingPaste();const auto committedMask=doc.selection();const auto actualPixels=doc.canvasPixels();const bool recorded=doc.historySize()==history+1;require(recorded||doc.historySize()==history,"Selection scenario history count");
   if(reference){expectedPixels=actualPixels;expectedDisplay=actualDisplay;expectedMask=mask;}else{require(actualPixels==expectedPixels&&actualDisplay==expectedDisplay&&selectionEqual(mask,expectedMask),"Selection scenario reference pixels/display/mask mismatch");}
   if(recorded){doc.undo();require(doc.canvasPixels()==original&&selectionEqual(doc.selection(),selected),"Selection scenario Undo");doc.redo();require(doc.canvasPixels()==actualPixels&&selectionEqual(doc.selection(),committedMask),"Selection scenario Redo");}else require(actualPixels==original&&selectionEqual(committedMask,selected),"Unrecorded selection changed content");
   require(doc.beginSelectionContentMove(copy),"Selection scenario cancel capture");auto cancel=*doc.floatingTransform();cancel.x+=3;doc.transformFloatingPaste(cancel,false);doc.cancelFloatingPaste();require(doc.canvasPixels()==actualPixels&&selectionEqual(doc.selection(),committedMask),"Selection scenario cancel");
   std::cout<<"selection_scenario="<<scenario<<" mode="<<mode<<" irregular="<<irregular<<" reference="<<reference<<" elapsed_ms="<<std::chrono::duration<double,std::milli>(Clock::now()-start).count()<<"\n";
  }
 }
 selectionReference(false);std::cout<<"selection_interaction_98_cases_live_cached_fresh_commit_cancel_undo_redo=pass\n";
}

int main(int argc,char* argv[]){try{
  auto system=os::System::make();system->setAppMode(os::AppMode::GUI);
  if(argc>1&&std::string(argv[1])=="--prepared-ink"){preparedInkOracle();return 0;}
  if(argc>1&&std::string(argv[1])=="--prepared-stroke"){preparedStrokeOracle();return 0;}
  if(argc>1&&std::string(argv[1])=="--coverage-cache"){coverageCacheOracle();return 0;}
  if(argc>1&&std::string(argv[1])=="--dynamic-cache"){dynamicOrbitOracle(true);dynamicCacheMixedOracle();return 0;}
  if(argc>1&&std::string(argv[1])=="--dynamic-span"){dynamicSpanOracle();return 0;}
  if(argc>1&&std::string(argv[1])=="--symmetry-mask-raster"){symmetryMaskRasterOracle();return 0;}
  if(argc>1&&std::string(argv[1])=="--symmetry-performance"){symmetryKernelOracle();symmetryImageStrokeOracle();symmetryShapeOracle();return 0;}
  if(argc>1&&std::string(argv[1])=="--selection-large"){selectionLargePerformance();return 0;}
  if(argc>1&&std::string(argv[1])=="--selection-interaction"){selectionInteractionOracle();return 0;}
  if(argc>1&&std::string(argv[1])=="--dynamic-rows"){dynamicRowsOracle();return 0;}
  if(argc>1&&std::string(argv[1])=="--orbit-visitor"){orbitVisitorOracle();orbitStrokeOracle();orbitPreviewOracle();return 0;}
  if(argc>1&&std::string(argv[1])=="--style-region"){styleRegionOracle();return 0;}
  if(argc>1&&std::string(argv[1])=="--complex-span"){complexSpanOracle();return 0;}
  if(argc>1&&std::string(argv[1])=="--style-extrema"){styleExtremaOracle();return 0;}
  if(argc>1&&std::string(argv[1])=="--style-saturation"){styleExtremaOracle(true);return 0;}
  if(argc>1&&std::string(argv[1])=="--styled-brush"){styledBrushFeedbackOracle();return 0;}
  if(argc>1&&std::string(argv[1])=="--styled-dirty"){disjointStyledDirtyOracle();return 0;}
  if(argc>1&&std::string(argv[1])=="--ui-repair"){strokeScreenDamageOracle();spatialDirtyOracle();disjointStyledDirtyOracle();absentGradientRenderOracle();return 0;}
  if(argc>1&&std::string(argv[1])=="--dynamic-orbit"){dynamicOrbitOracle();return 0;}
  if(argc>1&&std::string(argv[1])=="--brush-scanline"){brushScanlineOracle();return 0;}
  if(argc>1&&std::string(argv[1])=="--mouse-history"){mouseCurve4kOracle();return 0;}
  if(argc>1&&std::string(argv[1])=="--brush64"){brush64OrbitOracle();return 0;}
  if(argc>1&&std::string(argv[1])=="--local-brush"){localBrushCompositeOracle();return 0;}
  if(argc>1&&std::string(argv[1])=="--integer-rows"){integerRowsOracle();return 0;}
  if(argc>1&&std::string(argv[1])=="--zoom-composite"){zoomCompositeOracle();return 0;}
  if(argc>1&&std::string(argv[1])=="--blend-performance"){blendPerformanceOracle();return 0;}
  if(argc>1&&std::string(argv[1])=="--style-performance"){stylePerformanceOracle();return 0;}
  if(argc>1&&std::string(argv[1])=="--rotated-interaction"){rotatedInteractionOracle();return 0;}
  if(argc>1&&std::string(argv[1])=="--large-canvas"){largeCanvasDirtyOracle();disjointDirtyBoundaryOracle();std::cout<<"large_canvas_pixels_and_dirty_boundaries=pass\n";return 0;}
  if(argc>1&&std::string(argv[1])=="--tilemap-preview"){tilemapPreviewOracle();hybridFloatingRenderOracle();return 0;}
  if(argc>1&&std::string(argv[1])=="--palette-preview"){palettePreviewOracle();adjustmentDisplayOracle();return 0;}
  checkerboardOracle();if(argc>1 && std::string(argv[1])=="--checkerboard")return 0;
  absentPasteRenderOracle();absentStrokeRenderOracle();absentEffectRenderOracle();absentGradientRenderOracle();spatialDirtyOracle();floatingEffectDirtyOracle();clipboardPreviewAdmissionOracle();clipboardStackParityOracle();strokeRecorderOracle();pixelOracle();largeTimeline();
  for(int size:{32,256,512,1024})benchmark(size,1,1);
  benchmark(256,1,100);benchmark(512,4,2);
  std::cout<<"RGBA oracle and accumulated dirty upload passed. CPU offscreen sync; excludes input/display latency.\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
