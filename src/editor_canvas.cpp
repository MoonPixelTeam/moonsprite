#include "timeline_gif_placement.h"
#include "selection_region_fast.h"
#include "canvas_raster_window.h"
#include "editor_key_display.h"
#include "editor_touch.h"
#include "editor.h"
#include "canvas_screen_cache_scope.h"
#include "native_pointer_frame.h"
#include "modifier_brush_preview.h"
#include "legacy_tools.h"
#include "basic_brush_stamp.h"
#include "native_ui_motion_layers.h"
#include "native_tool_rail_grip.h"
#include "native_extension_bridge.h"
#include "editor_canvas_references.h"
#include "native_global_color_drag.h"
#include "native_canvas_color_sampling.h"
#include "image_decode.h"
#include "ui/move_region.h"
#include "legacy_cursors.h"
#include "painting_cursor_materials.h"
#include "pixel_grid.h"
#include "sheet_import_preview.h"
#include "free_tile_selection_target.h"
#include "canvas_feedback_composite.h"
#include "canvas_adaptive_contrast.h"
#include "canvas_gradient_guide.h"
#include "raster_geometry.h"
#include "layer_label_separator.h"
#include "preview_panel.h"
#include "floating_column_surface.h"
#include "floating_panel_geometry.h"
#include "ui_frame_capture.h"
#include "interaction_profile.h"
#include "pending_gradient_dialog.h"
#include "free_tile_instances_panel.h"
#include "include/core/SkImage.h"
#include "include/core/SkSurface.h"
#include "include/core/SkTileMode.h"
#include "include/core/SkSamplingOptions.h"
#include "include/core/SkData.h"
#include "os/skia/skia_surface.h"
#include "canvas_reference_image.h"
#include "include/core/SkSamplingOptions.h"
#include "include/core/SkTileMode.h"

namespace moon::editor {
namespace {
void invalidateBrushFootprints(ui::Widget& owner,const gfx::Rect& before,const gfx::Rect& after){
 if(before.isEmpty()){if(!after.isEmpty())owner.invalidateRect(after);return;}
 if(after.isEmpty()){owner.invalidateRect(before);return;}
 // Adjacent pointer samples overlap. Submit that union once instead of
 // traversing the complete child tree twice for the same pixels.
 if(before.intersects(after)||before==after)owner.invalidateRect(before|after);
 else{owner.invalidateRect(before);owner.invalidateRect(after);}
}
// Queries within one paint share immutable tool/view state. Do not retain this
// cache across events, edits, focus changes or another document pane's paint.
struct PaintCursorQueries {
 struct Entry {gfx::Point point;std::uint64_t identity=0;const char* value=nullptr;};
 const Editor* owner;std::array<Entry,4> entries{};unsigned next=0;PaintCursorQueries* previous;
 static PaintCursorQueries*& current(){static thread_local PaintCursorQueries* value=nullptr;return value;}
 explicit PaintCursorQueries(const Editor* editor):owner(editor),previous(current()){if(!std::getenv("MOONSPRITE_CURSOR_BATCH_REFERENCE"))current()=this;}
 ~PaintCursorQueries(){current()=previous;}
};
}
namespace {
struct RotationPresentation final:ui::Property {
 bool ready=false,requested=false;std::uint64_t identity=0,revision=0;
 VirtualCanvasRect canvas;gfx::Rect viewport;SkMatrix matrix;
 RotationPresentation():ui::Property("moonsprite.rotation-presentation"){}
 bool matches(const Document& doc,const VirtualCanvasRect& target,gfx::Rect clip,const SkMatrix& transform)const {
  return ready&&identity==doc.identity()&&revision==doc.revision()&&canvas==target&&viewport==clip&&matrix==transform;
 }
};
}
namespace {
struct BrushContrastArea {
 std::optional<gfx::Rect> previous;
 static std::optional<gfx::Rect>& current(){static thread_local std::optional<gfx::Rect> area;return area;}
 explicit BrushContrastArea(std::optional<gfx::Rect> area):previous(current()){current()=area;}
 ~BrushContrastArea(){current()=previous;}
};
}
namespace {struct BrushOutlineAngle final:ui::Property {double angle=0;bool optimized=true;int width=0,height=0;BrushOutlineAngle():ui::Property("moonsprite.brush-outline-angle"){} };}

namespace {
struct ImageBrushOutline final:ui::Property {
 std::shared_ptr<const ImageBrushStamp> stamp;
 gfx::Rect clip;
 struct Edge {int x,y;unsigned flags;};
 std::vector<Edge> edges;
 std::vector<std::uint8_t> mask;
 ImageBrushOutline():ui::Property("moonsprite.image-brush-outline"){}
 void update(const std::shared_ptr<const ImageBrushStamp>& next,gfx::Rect visible){
  if(stamp!=next){
   mask.assign(std::size_t(next->width)*next->height,0);
   for(const auto& sample:next->samples)mask[std::size_t(sample.y)*next->width+sample.x]=1;
  }else if(clip==visible)return;
  stamp=next;clip=visible;edges.clear();
  const auto contains=[&](int x,int y){
   return clip.contains(gfx::Point(x,y))&&mask[std::size_t(y)*stamp->width+x];
  };
  for(int y=clip.y;y<clip.y2();++y)for(int x=clip.x;x<clip.x2();++x){
   if(!mask[std::size_t(y)*stamp->width+x])continue;
   const unsigned flags=(!contains(x-1,y)?1:0)|(!contains(x+1,y)?2:0)|
                        (!contains(x,y-1)?4:0)|(!contains(x,y+1)?8:0);
   if(flags)edges.push_back({x,y,flags});
  }
  // Keep the same subpath order as the original ordered point set.
  std::sort(edges.begin(),edges.end(),[](const Edge& a,const Edge& b){
   return a.x<b.x||(a.x==b.x&&a.y<b.y);
  });
 }
};
}

bool textBoxGuideVisible(const Document&);
namespace {
struct PaintingPointerDamage final:ui::Property {gfx::Rect box;PaintingPointerDamage():ui::Property("moonsprite.painting-pointer-damage"){} };
struct PaintingPointerImages final:ui::Property {sk_sp<SkImage> cross,dot,pixel;int dotSize=0;PaintingPointerImages():ui::Property("moonsprite.painting-pointer-images"){} };
struct WandMaskImage final:ui::Property {
 WandMaskImage():ui::Property("moonsprite.wand-preview-image"){}std::uint64_t identity=0,revision=0;int x=0,y=0,width=0,height=0;sk_sp<SkImage> image;
};
std::u32string canvasDimensionsText(const Document& document,const view::Rotation* rotation=nullptr){std::u32string info;
 if(rotation&&(rotation->mirrorX||rotation->mirrorY))info=rotation->mirrorX&&rotation->mirrorY?U"水平、垂直镜像":rotation->mirrorX?U"水平镜像":U"垂直镜像";
 if(!document.activeMaskId().empty()){if(!info.empty())info+=U" · ";info+=document.maskIsolated()?U"图层蒙版 · 独立显示":U"图层蒙版";}
 if(!info.empty())info+=U"  ";return info+unicodeText(std::to_string(document.width())+" x "+std::to_string(document.height()));}
gfx::Rect canvasDimensionsBounds(const PixelFont& font,const Document& document,gfx::Rect viewport,const view::Rotation* rotation=nullptr){
  const auto ink=font.inkBounds(canvasDimensionsText(document,rotation));
  return {viewport.x+UiSpacing::group*uiScale,viewport.y2()-(UiSpacing::group+ink.h)*uiScale,ink.w*uiScale,ink.h*uiScale};
}
}
std::string textBoxPointerHit(const Document&,const VirtualCanvasRect&,double,gfx::Point);
std::string textLayerAtPoint(const Document&,Point);
// Legacy canvas-brush-coverage-overlay.ts: canonical coverage in every copy.
void drawSelectionBrushCoverage(ui::Graphics& g,const SelectionBrushStroke& coverage,int width,int height,repeat::Mode mode,const VirtualCanvasRect& canvas,double scale){
 const auto color=gfx::rgba(41,121,255,89);gfx::Path path;const bool batch=scale>=1&&!std::getenv("MOONSPRITE_SELECTION_COVERAGE_REFERENCE");
 auto draw=[&](int x,int y){const int left=int(std::round(canvas.x+x*scale)),top=int(std::round(canvas.y+y*scale)),right=int(std::round(canvas.x+(x+1)*scale)),bottom=int(std::round(canvas.y+(y+1)*scale));const gfx::Rect box(left,top,std::max(1,right-left),std::max(1,bottom-top));if(batch)path.rect(box);else g.fillRect(color,box);};
 for(const auto copy:repeat::offsets(mode))for(auto key:coverage.visited)draw(int(key%width)+copy.x*width,int(key/width)+copy.y*height);
 if(mode==repeat::Mode::Off)for(auto point:coverage.outsidePreview)draw(point.first,point.second);
 if(batch&&!path.isEmpty()){ui::Paint paint(color);paint.style(ui::Paint::Fill);paint.antialias(false);g.drawPath(path,paint);}
}

// The horizontal ellipse interval is centered at the quadratic minimum.
// The old local-X axis can lie far outside that interval after rotation.
static std::optional<std::array<double,2>> ellipseRowGuide(const SelectionTransform& target,bool ellipse){
 if(!ellipse||target.quad||target.shearX!=0||target.shearY!=0||target.width<=0||target.height<=0||std::getenv("MOONSPRITE_SELECTION_ROW_REFERENCE"))return {};
 const double angle=target.angle*3.141592653589793/180,c=transformSnap(std::cos(angle)),s=transformSnap(std::sin(angle));
 const double rx=target.width/2,ry=target.height/2,ix=1/(rx*rx),iy=1/(ry*ry);
 const double slope=-c*s*(ix-iy)/(c*c*ix+s*s*iy),extent=std::hypot(rx*s,ry*c);if(!std::isfinite(slope)||!std::isfinite(extent))return {};
 return std::array<double,2>{slope,extent};
}
// Exact legacy pixel predicate with convex row searches. Rasterize the span,
// rather than evaluate the complete ellipse/rotated rectangle interior.
static std::optional<SelectionMask> selectionCreationRasterImpl(const SelectionTransform& target,int cw,int ch,bool ellipse,int radius,bool axisEllipse,bool boundsOnly){
 if(!boundsOnly&&std::getenv("MOONSPRITE_SELECTION_CREATION_REFERENCE"))return axisEllipse?ellipseSelection(int(target.x),int(target.y),int(target.width),int(target.height),cw,ch):rotatedMarqueeSelection(target,cw,ch,ellipse,radius);
 const auto domain=transformBounds(target);
 auto bounds=axisEllipse?rectangleSelection(int(target.x),int(target.y),std::max(1,int(target.width)),std::max(1,int(target.height)),cw,ch):rectangleSelection(domain.x,domain.y,domain.width,domain.height,cw,ch);
 if(!bounds)return {};auto mask=std::move(*bounds);if(!boundsOnly)mask.mask.resize(std::size_t(mask.width)*mask.height);
 const int roundedRadius=std::min(std::max(0,radius),int(std::floor(std::min(target.width,target.height)/2)));
 auto contains=[&](int x,int y){
  if(axisEllipse){const double w=std::max(1,int(target.width)),h=std::max(1,int(target.height)),dx=(x-int(target.x)-(w-1)/2)/std::max(.5,w/2),dy=(y-int(target.y)-(h-1)/2)/std::max(.5,h/2);return dx*dx+dy*dy<=1;}
  const auto local=transformLocalPoint(target,{x+.5,y+.5});const double px=local.x-target.x,py=local.y-target.y,dx=px-target.width/2,dy=py-target.height/2;
  bool selected=ellipse?dx*dx/(target.width*target.width/4)+dy*dy/(target.height*target.height/4)<=1:std::abs(dx)<target.width/2-1e-9&&std::abs(dy)<target.height/2-1e-9;
  if(selected&&roundedRadius&&!ellipse&&!(px>=roundedRadius&&px<=target.width-roundedRadius)&&!(py>=roundedRadius&&py<=target.height-roundedRadius)){const double cx=px<roundedRadius?roundedRadius:target.width-roundedRadius,cy=py<roundedRadius?roundedRadius:target.height-roundedRadius;selected=(px-cx)*(px-cx)+(py-cy)*(py-cy)<=roundedRadius*roundedRadius+1e-9;}return selected;
 };
 std::vector<std::pair<int,int>> spans(mask.height,{0,-1});
 const double angle=target.angle*3.141592653589793/180,c=transformSnap(std::cos(-angle)),sn=transformSnap(std::sin(-angle)),cx=target.x+target.width/2,cy=target.y+target.height/2;
 const auto guide=ellipseRowGuide(target,ellipse&&!axisEllipse);
 for(int y=mask.y;y<mask.y+mask.height;++y){if(guide&&std::abs(y+.5-cy)>(*guide)[1]+1e-5)continue;const int left=mask.x,right=mask.x+mask.width-1;const double hint=axisEllipse?int(target.x)+(std::max(1,int(target.width))-1)/2.:guide?cx-.5+(*guide)[0]*(y+.5-cy):std::abs(sn)<1e-9?cx-.5:cx-(y+.5-cy)*c/sn-.5;int seed=std::clamp(int(std::floor(hint+.5)),left,right);
  if(!contains(seed,y)){bool found=false;for(int d=1;d<=right-left;++d){if(seed-d>=left&&contains(seed-d,y)){seed-=d;found=true;break;}if(seed+d<=right&&contains(seed+d,y)){seed+=d;found=true;break;}}if(!found)continue;}
  int l=left,r=seed;while(l<r){const int m=l+(r-l)/2;if(contains(m,y))r=m;else l=m+1;}const int first=l;l=seed;r=right;while(l<r){const int m=l+(r-l+1)/2;if(contains(m,y))l=m;else r=m-1;}spans[y-mask.y]={first,l};if(!boundsOnly)std::fill_n(mask.mask.begin()+std::size_t(y-mask.y)*mask.width+first-mask.x,l-first+1,1);
 }
 const double normalized=std::fmod(std::fmod(target.angle,360)+360,360);
 if(boundsOnly){
  // Preserve the exact clipped/trimmed status dimensions without allocating
  // the filled preview. Rotated rectangle tips use the same original neighbors.
  const bool removeTips=!axisEllipse&&!ellipse&&!roundedRadius&&target.width>2&&target.height>2&&std::abs(std::fmod(normalized,90))>1e-9;
  auto member=[&](int x,int row){return row>=0&&row<mask.height&&x>=spans[row].first&&x<=spans[row].second;};
  auto keep=[&](int x,int row){return !removeTips||int(member(x-1,row))+int(member(x+1,row))+int(member(x,row-1))+int(member(x,row+1))>1;};
  int left=mask.x+mask.width,right=mask.x-1,top=mask.y+mask.height,bottom=mask.y-1;
  for(int row=0;row<mask.height;++row){auto [first,last]=spans[row];while(first<=last&&!keep(first,row))++first;while(last>=first&&!keep(last,row))--last;if(first<=last){left=std::min(left,first);right=std::max(right,last);top=std::min(top,mask.y+row);bottom=mask.y+row;}}
  return right<left?std::optional<SelectionMask>{}:SelectionMask{left,top,right-left+1,bottom-top+1,{}};
 }
 if(!axisEllipse&&!ellipse&&!roundedRadius&&target.width>2&&target.height>2&&std::abs(std::fmod(normalized,90))>1e-9){
  std::vector<std::size_t> tips;for(int row=0;row<mask.height;++row){const auto [left,right]=spans[row];for(int x=left;x<=right;++x){if(right-left>3&&x>left&&x<right){x=right-1;continue;}const auto i=std::size_t(row)*mask.width+x-mask.x;const int n=(x>mask.x&&mask.mask[i-1])+(x+1<mask.x+mask.width&&mask.mask[i+1])+(row>0&&mask.mask[i-mask.width])+(row+1<mask.height&&mask.mask[i+mask.width]);if(n<=1)tips.push_back(i);}}for(auto i:tips)mask.mask[i]=0;
 }
 return trimSelection(std::move(mask));
}
std::optional<SelectionMask> selectionCreationRaster(const SelectionTransform& target,int cw,int ch,bool ellipse,int radius,bool axisEllipse=false){return selectionCreationRasterImpl(target,cw,ch,ellipse,radius,axisEllipse,false);}
std::optional<SelectionMask> selectionCreationPreviewBounds(const SelectionTransform& target,int cw,int ch,bool ellipse,int radius,bool axisEllipse){return selectionCreationRasterImpl(target,cw,ch,ellipse,radius,axisEllipse,true);}

// Legacy tools-shapes.ts findShapeBoundarySpan / collectShapeBoundaryPoints.
std::vector<SelectionPoint> marqueeContour(const SelectionTransform& target,bool ellipse,int radius){
 const auto bounds=transformBounds(target);const int top=bounds.y,bottom=top+bounds.height,left=bounds.x,right=left+bounds.width-1;if(bounds.width<=0||bounds.height<=0)return {};
 const int roundedRadius=std::min(std::max(0,radius),int(std::floor(std::min(target.width,target.height)/2)));
 auto contains=[&](int x,int y){const auto local=transformLocalPoint(target,{x+.5,y+.5});const double px=local.x-target.x,py=local.y-target.y,dx=px-target.width/2,dy=py-target.height/2;if(ellipse)return dx*dx/(target.width*target.width/4)+dy*dy/(target.height*target.height/4)<=1;if(std::abs(dx)>=target.width/2-1e-9||std::abs(dy)>=target.height/2-1e-9)return false;if(!roundedRadius||(px>=roundedRadius&&px<=target.width-roundedRadius)||(py>=roundedRadius&&py<=target.height-roundedRadius))return true;const double cx=px<roundedRadius?roundedRadius:target.width-roundedRadius,cy=py<roundedRadius?roundedRadius:target.height-roundedRadius;return (px-cx)*(px-cx)+(py-cy)*(py-cy)<=roundedRadius*roundedRadius+1e-9;};
 std::vector<std::optional<std::pair<int,int>>> spans;spans.reserve(bounds.height);const double radians=target.angle*3.141592653589793/180,cosine=transformSnap(std::cos(-radians)),sine=transformSnap(std::sin(-radians)),cx=target.x+target.width/2,cy=target.y+target.height/2;
 const auto guide=ellipseRowGuide(target,ellipse);
 for(int y=top;y<bottom;++y){if(guide&&std::abs(y+.5-cy)>(*guide)[1]+1e-5){spans.emplace_back();continue;}const double seedX=guide?cx-.5+(*guide)[0]*(y+.5-cy):std::abs(sine)<1e-9?cx-.5:cx-(y+.5-cy)*cosine/sine-.5;int seed=std::clamp(int(std::floor(seedX+.5)),left,right);if(!contains(seed,y)){bool found=false;for(int distance=1;distance<=right-left;++distance){if(seed-distance>=left&&contains(seed-distance,y)){seed-=distance;found=true;break;}if(seed+distance<=right&&contains(seed+distance,y)){seed+=distance;found=true;break;}}if(!found){spans.emplace_back();continue;}}int lo=left,hi=seed;while(lo<hi){int mid=lo+(hi-lo)/2;if(contains(mid,y))hi=mid;else lo=mid+1;}const int first=lo;lo=seed;hi=right;while(lo<hi){int mid=lo+(hi-lo+1)/2;if(contains(mid,y))lo=mid;else hi=mid-1;}spans.emplace_back(std::make_pair(first,lo));}
 auto member=[&](int x,int y){return y>=top&&y<bottom&&spans[y-top]&&x>=spans[y-top]->first&&x<=spans[y-top]->second;};std::set<std::pair<int,int>> removed;const double angle=std::fmod(std::fmod(target.angle,360)+360,360);if(!ellipse&&!roundedRadius&&target.width>2&&target.height>2&&std::abs(std::fmod(angle,90))>1e-9)for(int y=top;y<bottom;++y)if(spans[y-top]){auto span=*spans[y-top];for(int x=span.first;x<=span.second;++x){if(span.second-span.first>3&&x>span.first&&x<span.second){x=span.second-1;continue;}if(int(member(x-1,y))+int(member(x+1,y))+int(member(x,y-1))+int(member(x,y+1))<=1)removed.emplace(x,y);}}
 auto finalMember=[&](int x,int y){return member(x,y)&&!removed.count({x,y});};std::vector<SelectionPoint> points;std::set<std::pair<int,int>> seen;auto add=[&](int x,int y){if(finalMember(x,y)&&seen.emplace(x,y).second)points.push_back({x,y});};
 for(int y=top;y<bottom;++y)if(spans[y-top]){auto span=*spans[y-top];add(span.first,y);add(span.second,y);for(int neighbor:{y-1,y+1}){if(neighbor<top||neighbor>=bottom||!spans[neighbor-top]){for(int x=span.first;x<=span.second;++x)add(x,y);}else{auto other=*spans[neighbor-top];for(int x=span.first;x<=std::min(span.second,other.first-1);++x)add(x,y);for(int x=std::max(span.first,other.second+1);x<=span.second;++x)add(x,y);}}}for(auto point:removed)for(auto delta:std::array<SelectionPoint,4>{{{-1,0},{1,0},{0,-1},{0,1}}})add(point.first+delta.x,point.second+delta.y);return points;
}
bool Editor::processAirbrushInput(ui::Message* msg){
 if(!currentTools().airbrushTool)return false;
 if(msg->type()!=ui::kMouseDownMessage&&msg->type()!=ui::kMouseMoveMessage&&msg->type()!=ui::kMouseUpMessage)return false;
 auto m=static_cast<ui::MouseMessage*>(msg);auto p=canvasPoint(m->position());
 const auto repeatMode=tileRepeatIdentity_==currentDocument().identity()?currentView().tileRepeat:repeat::Mode::Off;
 const auto mapped=repeat::map({double(p.x),double(p.y)},currentDocument().width(),currentDocument().height(),repeatMode);
 if(mapped)p={int(mapped->local.x),int(mapped->local.y)};
 if(airbrushDragging_&&msg->type()==ui::kMouseMoveMessage&&!mapped)return true;
 if(airbrushDragging_){if(!hasCapture()||!currentDocument().strokeActive()){cancelStroke();return true;}if(msg->type()==ui::kMouseMoveMessage){const auto snapped=gridSnapPoint(p);airbrushCenter_={snapped.x,snapped.y};invalidateRect(canvasViewport());return true;}if(msg->type()==ui::kMouseUpMessage&&m->button()==strokeButton_){airbrushDragging_=false;airbrushTimer_.stop();Document::HistoryLabelScope label(currentDocument(),U"喷枪");const bool changed=currentDocument().commitStroke();if(changed){publishNativeStroke(*this,currentDocument().identity(),activeRailTool());usageStatistics_.recordDrawing(true,std::max<usage::Milliseconds>(1,usage::now()-usageStrokeStarted_));}usageStrokeStarted_=0;if(hasCapture())releaseMouse();refresh();return true;}return true;}
 if(spaceHeld_||currentTools().handTool||eyedropperHeld_||eyedropperGesture_.active())return false;
 if(msg->type()==ui::kMouseDownMessage&&canvasViewport().contains(m->position())){if(!(m->left()||m->right())||currentDocument().active()||!canvasDocumentContains(m->position())||!(currentDocument().rasterToolsAvailable()||(currentDocument().activeMaskId().empty()&&currentDocument().layer().kind=="free-tile"&&!currentDocument().freeTilePaintMode())))return true;hideTimelineSelectionGuides();paletteFocused_=false;currentDocument().clearPaletteSelection();requestFocus();currentPlayback().playing=false;const auto snapped=gridSnapPoint(p);airbrushCenter_={snapped.x,snapped.y};strokeButton_=m->button();recentDrag_.reset();strokeColor_=m->right()?currentDocument().palette().secondary:ink_;usageStrokeStarted_=usage::now();currentDocument().beginStroke({snapped.x,snapped.y},strokeColor_,{},nullptr,0,nullptr,false,false,false,repeatMode);if(!currentDocument().strokeActive())return true;captureMouse();airbrushDragging_=true;try{sprayAirbrush();nextAirbrushAt_=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count()+currentTools().airbrushSettings.intervalMs;airbrushTimer_.start();}catch(...){cancelStroke();throw;}return true;}
 return canvasViewport().contains(m->position());
}

void Editor::wandTick(){
 if(selectionDragging_&&currentTools().selectionKind==4&&wand_.hasSource()&&!wand_.matches(currentDocument().identity(),currentDocument().contentRevision(),currentDocument().layer().id,currentDocument().frame().id)){
  if(wand_.document()==currentDocument().identity())endSelectionGesture(true);
  else{selectionDragging_=false;wand_.cancel();if(hasCapture())releaseMouse();}
  return;
 }
 auto update=wand_.poll(selectionDragging_&&currentTools().selectionKind==4,[&](SelectionPoint p)->workspace::WandPreviewController::Work{
  const auto source=wand_.source();const auto options=currentTools().wandOptions;const int w=currentDocument().width(),h=currentDocument().height();
  std::optional<FreeTileSelectionRaster> freeSource;
  if(currentDocument().layer().kind=="free-tile"&&currentDocument().activeMaskId().empty())freeSource=freeTileSelectionRaster(currentDocument());
  const bool freeSelection=currentDocument().layer().kind=="free-tile"&&currentDocument().activeMaskId().empty();const auto axes=currentDocument().symmetryAxes;const auto center=currentDocument().symmetryCenter();
  return [source,options,w,h,p,freeSelection,axes,center,freeSource=std::move(freeSource)]{return freeSelection?symmetrySelection(freeSource?freeSource->select({p.x,p.y},options,w,h):std::optional<SelectionMask>{},w,h,axes,center):fastRegionSelection(*source,w,h,p.x,p.y,options);};
 });
 if(update.kind==workspace::WandPreviewController::Update::Failed){endSelectionGesture(true);status_=U"魔棒失败："+unicodeText(update.error);refresh();return;}
 if(update.kind==workspace::WandPreviewController::Update::Preview||update.kind==workspace::WandPreviewController::Update::Commit){selectionPreview_=std::move(update.selection);invalidateRect(canvasViewport());if(update.kind==workspace::WandPreviewController::Update::Commit)endSelectionGesture(false);}
}

namespace {
struct WandSeedRegion final:ui::Property {
 std::shared_ptr<const std::vector<Pixel>> source;Point seed;
 WandOptions options;
 WandSeedRegion():ui::Property("moonsprite.wand-seed-region"){}
};
}
void Editor::requestWand(Point p){
 auto cache=std::dynamic_pointer_cast<WandSeedRegion>(getProperty("moonsprite.wand-seed-region"));if(!cache){cache=std::make_shared<WandSeedRegion>();setProperty(cache);}
 const auto& source=wand_.source();const auto options=currentTools().wandOptions;const int w=currentDocument().width(),h=currentDocument().height();
 const bool sameOptions=cache->options.tolerance==options.tolerance&&cache->options.contiguous==options.contiguous&&cache->options.connectivity==options.connectivity&&cache->options.visibleLayers==options.visibleLayers&&!options.gapClosing&&!cache->options.gapClosing;
 if(!std::getenv("MOONSPRITE_WAND_REGION_REFERENCE")&&source&&cache->source==source&&sameOptions&&wand_.matches(currentDocument().identity(),currentDocument().contentRevision(),currentDocument().layer().id,currentDocument().frame().id)&&wand_.pendingCount()==0&&selectionContains(selectionPreview_,p.x,p.y)&&p.x>=0&&p.y>=0&&p.x<w&&p.y<h&&cache->seed.x>=0&&cache->seed.y>=0&&cache->seed.x<w&&cache->seed.y<h&&source->size()==std::size_t(w)*h&&(*source)[std::size_t(p.y)*w+p.x]==(*source)[std::size_t(cache->seed.y)*w+cache->seed.x])return;
 if(wand_.request({p.x,p.y})){cache->source=source;cache->seed=p;cache->options=options;wandTick();}
}


bool Editor::gridSnapActive()const{return !currentView().isoViewEnabled&&currentDocument().showCustomGrid()&&runtimePreferences_.flag("tools.gridAlignmentEnabled");}

Point Editor::gridSnapPoint(Point p,int ax,int ay)const{if(!gridSnapActive())return p;const auto q=snapPointToGrid({double(p.x-ax),double(p.y-ay)},currentDocument().customGrid());if(!std::isfinite(q.x)||!std::isfinite(q.y)||std::abs(q.x)>1000000||std::abs(q.y)>1000000)return p;return {int(q.x)+ax,int(q.y)+ay};}

Point Editor::gridSnapBrush(Point p)const{
 if(!gridSnapActive())return p;
 const auto& tools=currentTools();
 const auto brush=activeStrokeBrush();
 if(const auto& image=tools.pencilImageBrush){
  const auto geometry=imageBrushGeometry(*image,brush.size,tools.pencilImageBrushAngle);
  return gridSnapPoint(p,geometry.width/2,geometry.height/2);
 }
 const auto extent=basicBrushExtent(brush,tools.pencilImageBrushAngle);
 return gridSnapPoint(p,extent/2,extent/2);
}

void Editor::beginAlignmentMove(bool content){
 alignmentGuides_.clear();smartMoveEnabled_=runtimePreferences_.flag("tools.smartAlignmentEnabled");moveAlignmentThreshold_=runtimePreferences_.index("tools.alignmentThreshold.Number");
 std::vector<std::string> excluded;
 if(content){
  if(!currentDocument().timelineSelection().cels.empty()){for(const auto& id:currentDocument().timelineSelection().cels)if(const auto* cel=currentDocument().timeline().findCelById(id))excluded.push_back(cel->layerId);}
  else excluded=currentDocument().selectedLayerIdsWithGroups();
  if(excluded.empty()&&currentView().frameSelection){for(const auto& layer:currentDocument().timeline().state().layers)if(timeline::isLayerEffectivelyVisible(currentDocument().timeline().state(),layer)&&!timeline::isLayerEffectivelyLocked(currentDocument().timeline().state(),layer))excluded.push_back(layer.id);}
  if(excluded.empty())excluded.push_back(currentDocument().layer().id);
 }
 const RasterColorContext colors(currentDocument().palette().entries,currentDocument().palette().order(),currentDocument().colorMode(),currentDocument().pixelFormat());moveAlignmentTargets_=smartMoveEnabled_?alignmentLayerTargets(currentDocument().timeline(),currentDocument().frame().id,excluded,&alignmentBoundsCache_,&colors):std::vector<GridRect>{};
}
Point Editor::gridSnapMove(Point p,GridRect b){
 alignmentGuides_.clear();
 if(gridMoveEnabled_&&currentDocument().showCustomGrid()){
  const auto q=snapSelectionTranslationToGrid(b,{double(p.x),double(p.y)},currentDocument().customGrid());
  if(std::isfinite(q.x)&&std::isfinite(q.y)&&std::abs(q.x)<=1000000&&std::abs(q.y)<=1000000)p={int(q.x),int(q.y)};
 }else{
  const auto r=resolveAlignment({b},moveAlignmentTargets_,{double(p.x),double(p.y)},currentDocument().width(),currentDocument().height(),currentDocument().customGrid(),false,smartMoveEnabled_,alignmentThresholdForZoom(moveAlignmentThreshold_,currentView().zoom),selectionAxis_==1?'x':selectionAxis_==2?'y':0);
  if(std::isfinite(r.offset.x)&&std::isfinite(r.offset.y)&&std::abs(r.offset.x)<=1000000&&std::abs(r.offset.y)<=1000000){p={int(r.offset.x),int(r.offset.y)};alignmentGuides_=r.guides;}
 }
 if(selectionAxis_==1)p.y=0;else if(selectionAxis_==2)p.x=0;return p;
}

std::optional<SelectionMask> Editor::quickSelectionCellAt(Point p)const{return gridCellBoundsAt(p.x,p.y,currentDocument().showCustomGrid()?currentDocument().customGrid():GridSettings{0,0,double(checkerboard_.size),double(checkerboard_.size)},currentDocument().width(),currentDocument().height());}

namespace {
// The legacy renderer draws marquee contours and lasso edges from gesture
// geometry. Their filled mask is only consumed by the release transaction.
struct SelectionDragRaster final:ui::Property {
 std::uint64_t document=0;
 std::function<std::optional<SelectionMask>()> build;
 SelectionDragRaster():ui::Property("moonsprite.selection-drag-raster"){}
};
}

void Editor::updateSelectionCreation(Point p,bool constrain,bool center,bool rotate){

    removeProperty("moonsprite.selection-drag-raster");
    const bool defer=(!smoke_||std::getenv("MOONSPRITE_SELECTION_DRAG_CHECK"))&&!std::getenv("MOONSPRITE_SELECTION_DRAG_REFERENCE");
    auto pending=[&](std::optional<SelectionMask> bounds,std::function<std::optional<SelectionMask>()> work)->std::optional<SelectionMask>{
      auto state=std::make_shared<SelectionDragRaster>();state->document=currentDocument().identity();state->build=std::move(work);setProperty(state);return bounds;
    };

    if(currentTools().selectionKind==4){requestWand(p);return;}

    if(currentTools().selectionKind==5){selectionBrushStroke_.collect(currentDocument().width(),currentDocument().height(),selectionBrushLast_,{p.x,p.y},withOptimizedBrushRotation(currentTools().brushProfiles[0],runtimePreferences_.flag("tools.optimizedRotationEnabled")),int(currentTools().pencilImageBrushAngle),tileRepeatIdentity_==currentDocument().identity()?currentView().tileRepeat:repeat::Mode::Off);selectionBrushLast_={p.x,p.y};return;}

    const auto repeatMode=tileRepeatIdentity_==currentDocument().identity()?currentView().tileRepeat:repeat::Mode::Off;
    auto marquee=[&](SelectionTransform target)->std::optional<SelectionMask>{
     const int width=currentDocument().width(),height=currentDocument().height(),radius=currentTools().selectionRounded?currentTools().selectionCornerRadius:0;const bool ellipse=currentTools().selectionKind==1;
     if(repeatMode==repeat::Mode::Off){auto build=[target,width,height,ellipse,radius]{return selectionCreationRaster(target,width,height,ellipse,radius);};if(defer&&!(currentDocument().layer().kind=="tilemap"&&currentDocument().tilemapMode()==tiles::Mode::Paint))return pending(selectionCreationRasterImpl(target,width,height,ellipse,radius,false,true),build);return build();}
     const auto bounds=transformBounds(target);if(bounds.width<1||bounds.height<1)return {};if(std::uint64_t(bounds.width)*bounds.height>64ull*1024*1024)throw std::length_error("Repeated selection exceeds pixel budget");
     target.x-=bounds.x;target.y-=bounds.y;auto mask=selectionCreationRaster(target,bounds.width,bounds.height,currentTools().selectionKind==1,currentTools().selectionRounded?currentTools().selectionCornerRadius:0);if(mask){mask->x+=bounds.x;mask->y+=bounds.y;}return repeat::wrapSelection(mask,currentDocument().width(),currentDocument().height(),repeatMode);
    };
    std::optional<SelectionMask> incoming;

    if(marqueeDrawingAnchor_){anchoredMarqueeGeometry_.update(anchoredMarqueeSpec_,{double(p.x),double(p.y)},constrain,true,rotate);auto target=anchoredMarqueeSpec_.bounds;if(gridSnapActive()&&target.angle==0){const auto snapped=snapSelectionBoundsToGrid({target.x,target.y,target.width,target.height},currentDocument().customGrid());target.x=snapped.x;target.y=snapped.y;target.width=snapped.width;target.height=snapped.height;}target=centerDrawingBounds(target,*marqueeDrawingAnchor_);anchoredMarqueeSpec_.bounds=target;marqueeTarget_=target;selectionPreview_=marquee(target);selectionLast_=p;return;}
    if(marqueeSpaceTarget_){auto target=*marqueeSpaceTarget_;target.x+=p.x-marqueeSpacePointer_.x;target.y+=p.y-marqueeSpacePointer_.y;marqueeTarget_=target;selectionPreview_=marquee(target);selectionLast_=p;return;}

    if(quickSelection_){const auto current=quickSelectionCellAt(p);if(!current)return;selectionPreview_=quickSelectCellDragBounds(quickSelectionCell_,*current);selectionLast_=p;return;}

    if(currentTools().selectionKind==2 || currentTools().selectionKind==3){SelectionPoint point{p.x,p.y};if(currentTools().selectionKind==2 && (selectionPath_.empty() || selectionPath_.back().x!=p.x || selectionPath_.back().y!=p.y)){selectionPath_.push_back(point);selectionPathRedo_.clear();}auto build=[this,point,repeatMode]{auto path=selectionPath_;if(currentTools().selectionKind==3&&(path.empty()||path.back().x!=point.x||path.back().y!=point.y))path.push_back(point);return (currentTools().selectionKind==2||repeatMode!=repeat::Mode::Off)?repeatedLassoSelection(path,currentDocument().width(),currentDocument().height(),repeatMode):lassoSelection(path,currentDocument().width(),currentDocument().height(),true,runtimePreferences_.flag("tools.balancedShiftLineEnabled"));};if(defer){int l=p.x,r=p.x,top=p.y,bottom=p.y;for(auto at:selectionPath_){l=std::min(l,at.x);r=std::max(r,at.x);top=std::min(top,at.y);bottom=std::max(bottom,at.y);}if(repeatMode==repeat::Mode::Off&&l>=0&&top>=0&&r<currentDocument().width()&&bottom<currentDocument().height())incoming=pending(SelectionMask{l,top,r-l+1,bottom-top+1,{}},build);else incoming=build();}else incoming=build();}

    else {const TransformPoint pointer{double(p.x),double(p.y)};if(rotate && marqueeTarget_){if(!marqueeRotationStart_){marqueeRotationStart_=marqueeTarget_;marqueePointerStart_=pointer;}auto target=*marqueeRotationStart_;const double cx=target.x+target.width/2,cy=target.y+target.height/2;target.angle+=(std::atan2(pointer.y-cy,pointer.x-cx)-std::atan2(marqueePointerStart_.y-cy,marqueePointerStart_.x-cx))*180/3.141592653589793;marqueeTarget_=target;marqueePointerLast_=pointer;}

      else {if(marqueeRotationStart_){marqueeResizeStart_=marqueeTarget_;marqueePointerStart_=marqueePointerLast_;marqueeRotationStart_.reset();}if(marqueeResizeStart_ && center && !marqueeCtrlRestore_){marqueeCtrlRestore_=marqueeTarget_;auto target=*marqueeTarget_;target.x=selectionStart_.x-std::floor(target.width/2);target.y=selectionStart_.y-std::floor(target.height/2);marqueeResizeStart_=target;marqueePointerStart_=pointer;}else if(marqueeCtrlRestore_ && !center){marqueeResizeStart_=marqueeCtrlRestore_;marqueeCtrlRestore_.reset();marqueePointerStart_=pointer;}if(marqueeResizeStart_)marqueeTarget_=resizeRotatedMarquee(*marqueeResizeStart_,{pointer.x-marqueePointerStart_.x,pointer.y-marqueePointerStart_.y},marqueeDirectionX_,marqueeDirectionY_,constrain);else{ShapeSpec creation;creation.start={double(selectionStart_.x),double(selectionStart_.y)};ShapeDragGeometry geometry;geometry.viewAngle=marqueeViewAngle_;geometry.update(creation,pointer,constrain,center,false);marqueeDirectionX_=geometry.directionX;marqueeDirectionY_=geometry.directionY;marqueeTarget_=creation.bounds;}}

      if(gridSnapActive()&&marqueeTarget_->angle==0){const auto b=snapSelectionBoundsToGrid({marqueeTarget_->x,marqueeTarget_->y,marqueeTarget_->width,marqueeTarget_->height},currentDocument().customGrid());if(std::isfinite(b.x)&&std::isfinite(b.y)&&std::isfinite(b.width)&&std::isfinite(b.height)&&std::abs(b.x)<1000000&&std::abs(b.y)<1000000&&b.width<1000000&&b.height<1000000){marqueeTarget_->x=b.x;marqueeTarget_->y=b.y;marqueeTarget_->width=b.width;marqueeTarget_->height=b.height;}}

      const auto target=*marqueeTarget_;
      const bool deferredMarquee=defer&&(target.angle!=0||currentTools().selectionKind==1||currentTools().selectionRounded)&&repeatMode==repeat::Mode::Off&&!(currentDocument().layer().kind=="tilemap"&&currentDocument().tilemapMode()==tiles::Mode::Paint);
      auto build=[this,target,repeatMode,marquee]()->std::optional<SelectionMask>{return repeatMode!=repeat::Mode::Off?marquee(target):target.angle==0 && !(currentTools().selectionKind==0 && currentTools().selectionRounded)?(currentTools().selectionKind==1?selectionCreationRaster(target,currentDocument().width(),currentDocument().height(),true,0,true):rectangleSelection(int(target.x),int(target.y),int(target.width),int(target.height),currentDocument().width(),currentDocument().height())):selectionCreationRaster(target,currentDocument().width(),currentDocument().height(),currentTools().selectionKind==1,currentTools().selectionRounded?currentTools().selectionCornerRadius:0);};
      // The stored closure must not retain the local marquee lambda (which
      // refers to this stack). Only the non-repeated branch is deferred.
      if(deferredMarquee){const int width=currentDocument().width(),height=currentDocument().height(),kind=currentTools().selectionKind,radius=currentTools().selectionRounded?currentTools().selectionCornerRadius:0;const bool rounded=currentTools().selectionRounded;
        incoming=pending(target.angle==0&&kind==0&&!rounded?rectangleSelection(int(target.x),int(target.y),int(target.width),int(target.height),width,height):selectionCreationRasterImpl(target,width,height,kind==1,radius,target.angle==0&&kind==1,true),[target,width,height,kind,radius,rounded]()->std::optional<SelectionMask>{if(target.angle==0&&!(kind==0&&rounded))return kind==1?selectionCreationRaster(target,width,height,true,0,true):rectangleSelection(int(target.x),int(target.y),int(target.width),int(target.height),width,height);return selectionCreationRaster(target,width,height,kind==1,radius);});
      }else incoming=build();}

    selectionPreview_=std::move(incoming);

    selectionLast_=p;

    if(currentTools().selectionKind<=1){const auto dimensions=std::to_string(int(marqueeTarget_?marqueeTarget_->width:std::abs(p.x-selectionStart_.x)+1))+" x "+std::to_string(int(marqueeTarget_?marqueeTarget_->height:std::abs(p.y-selectionStart_.y)+1));status_=unicodeText(dimensions);invalidateRect(gfx::Rect(bounds().x,bounds().y2()-Layout::statusHeight*uiScale,bounds().w,Layout::statusHeight*uiScale));}

  }

void Editor::polygonStep(bool redo){removeProperty("moonsprite.selection-drag-raster");auto& source=redo?selectionPathRedo_:selectionPath_;auto& target=redo?selectionPath_:selectionPathRedo_;if(source.empty())return;target.push_back(source.back());source.pop_back();auto incoming=lassoSelection(selectionPath_,currentDocument().width(),currentDocument().height(),true,runtimePreferences_.flag("tools.balancedShiftLineEnabled"));selectionPreview_=incoming;invalidateRect(canvasViewport());}

void Editor::polygonShapePreview(){
 auto& path=shapeSpec_.polygonPath;shapeSpec_.polygonFilled=false;shapeSpec_.polygonBalanced=currentTools().shapeKind==ShapeKind::Polygon&&runtimePreferences_.flag("tools.balancedShiftLineEnabled");
 bool prefix=polygonShapeCacheBalanced_==shapeSpec_.polygonBalanced&&polygonShapeCachePath_.size()<=path.size();
 if(prefix)for(std::size_t i=0;i<polygonShapeCachePath_.size();++i)if(polygonShapeCachePath_[i].x!=path[i].x||polygonShapeCachePath_[i].y!=path[i].y){prefix=false;break;}
 if(!prefix){polygonShapeCachePath_.clear();polygonShapeCache_.clear();}
 for(std::size_t i=std::max<std::size_t>(1,polygonShapeCachePath_.size());i<path.size();++i){auto edge=selectionLine(path[i-1],path[i],shapeSpec_.polygonBalanced);polygonShapeCache_.insert(polygonShapeCache_.end(),edge.begin(),edge.end());}
 polygonShapeCachePath_=path;polygonShapeCacheBalanced_=shapeSpec_.polygonBalanced;shapeSpec_.polygonContour=polygonShapeCache_;
 if(!path.empty()){const SelectionPoint pointer{int(shapePointer_.x),int(shapePointer_.y)};auto append=[&](SelectionPoint a,SelectionPoint b){auto edge=selectionLine(a,b,shapeSpec_.polygonBalanced);shapeSpec_.polygonContour.insert(shapeSpec_.polygonContour.end(),edge.begin(),edge.end());};append(path.back(),pointer);if(path.size()>1&&currentTools().shapeKind==ShapeKind::Polygon)append(pointer,path.front());}
 shapeRequest_=true;shapeTick();
}
void Editor::polygonShapeStep(bool redo){auto& path=shapeSpec_.polygonPath;if(redo){if(polygonShapeRedo_.empty())return;path.push_back(polygonShapeRedo_.back());polygonShapeRedo_.pop_back();}else{if(path.empty()){cancelStroke();refresh();return;}polygonShapeRedo_.push_back(path.back());path.pop_back();if(path.empty()){cancelStroke();refresh();return;}}polygonShapePreview();refresh();}
void Editor::finishPolygonShape(){
 if(!shapeDragging_||(currentTools().shapeKind!=ShapeKind::Polygon&&currentTools().shapeKind!=ShapeKind::Freeform))return;
 try{shapeSpec_.polygonFilled=true;shapeSpec_.polygonBalanced=currentTools().shapeKind==ShapeKind::Polygon&&runtimePreferences_.flag("tools.balancedShiftLineEnabled");shapeRequest_=true;shapeTick();if(currentDocument().shapeActive()){Document::HistoryLabelScope label(currentDocument(),currentTools().shapeKind==ShapeKind::Freeform?U"绘制自由形状":U"绘制多边形");if(currentDocument().commitShapePreview()&&currentDocument().layer().kind=="free-tile"&&currentDocument().activeMaskId().empty())publishNativeStroke(*this,currentDocument().identity(),activeRailTool());}}
 catch(const std::exception& e){currentDocument().cancelShapePreview();status_=U"多边形失败："+unicodeText(e.what());}
 shapeDragging_=shapeRequest_=false;shapeSpec_.polygonPath.clear();shapeSpec_.polygonContour.clear();polygonShapeRedo_.clear();polygonShapeCachePath_.clear();polygonShapeCache_.clear();if(hasCapture())releaseMouse();refresh();
}
void Editor::curveTick(){
 if(!shapeDragging_||currentTools().shapeKind!=ShapeKind::Curve)return;
 if(shapeIdentity_!=currentDocument().identity()||!currentDocument().shapeActive()){cancelStroke();return;}
 const auto controls=curveEndpoint_?curveDefaultControls(shapeSpec_.start,shapeSpec_.end,currentTools().curveAnchorCount):curveControls_;
 const auto points=bezierCurvePixelPoints(shapeSpec_.start,controls,shapeSpec_.end,currentTools().brushProfiles[0].perfectPixels);auto brush=withOptimizedBrushRotation(currentTools().brushProfiles[0],runtimePreferences_.flag("tools.optimizedRotationEnabled"));brush.ink=currentInkMode();
 currentDocument().updateGeometricBrushPreview(points,shapeColor_,brush,currentTools().pencilImageBrush?&*currentTools().pencilImageBrush:nullptr,currentTools().pencilImageBrushAngle,true,tileRepeatIdentity_==currentDocument().identity()?currentView().tileRepeat:repeat::Mode::Off);invalidateRect(canvasViewport());
}
void Editor::finishCurveShape(){
 if(!shapeDragging_||currentTools().shapeKind!=ShapeKind::Curve||curveEndpoint_)return;
 try{const auto points=bezierCurvePixelPoints(shapeSpec_.start,curveControls_,shapeSpec_.end,currentTools().brushProfiles[0].perfectPixels);auto brush=withOptimizedBrushRotation(currentTools().brushProfiles[0],runtimePreferences_.flag("tools.optimizedRotationEnabled"));brush.ink=currentInkMode();Document::HistoryLabelScope label(currentDocument(),U"绘制曲线");
 if(currentDocument().layer().kind=="free-tile"&&currentDocument().activeMaskId().empty()){
  // Keep the source target captured on initial press and commit the same
  // source-local brush path used by preview (legacy commitBrushPath).
  if(currentDocument().updateGeometricBrushPreview(points,shapeColor_,brush,currentTools().pencilImageBrush?&*currentTools().pencilImageBrush:nullptr,currentTools().pencilImageBrushAngle)){if(currentDocument().commitShapePreview())publishNativeStroke(*this,currentDocument().identity(),activeRailTool());}else currentDocument().cancelShapePreview();
 }else{currentDocument().cancelShapePreview();currentDocument().paintGeometricBrushPath(points,shapeColor_,brush,currentTools().pencilImageBrush?&*currentTools().pencilImageBrush:nullptr,currentTools().pencilImageBrushAngle,{},tileRepeatIdentity_==currentDocument().identity()?currentView().tileRepeat:repeat::Mode::Off);}shapeDragging_=shapeRequest_=false;}
 catch(const std::exception& e){currentDocument().cancelStroke();status_=U"曲线失败："+unicodeText(e.what());}
 shapeDragging_=shapeRequest_=false;curveControls_.clear();if(hasCapture())releaseMouse();refresh();
}
void Editor::shapeTick(){if(shapeDragging_&&shapeDrawingAnchor_)shapeSpec_.bounds=centerDrawingBounds(shapeSpec_.bounds,*shapeDrawingAnchor_);if(shapeDragging_&&currentTools().shapeKind==ShapeKind::Curve){try{shapeRequest_=false;curveTick();}catch(const std::exception& e){currentDocument().cancelShapePreview();shapeDragging_=shapeRequest_=false;if(hasCapture())releaseMouse();status_=U"曲线失败："+unicodeText(e.what());refresh();}return;}if(!shapeDragging_)return;if(currentDocument().identity()!=shapeIdentity_ || !currentDocument().shapeActive()){shapeDragging_=shapeRequest_=false;if(hasCapture())releaseMouse();refresh();return;}if(shapeRequest_){shapeRequest_=false;shapeSpec_.brush=withOptimizedBrushRotation(currentTools().brushProfiles[0],runtimePreferences_.flag("tools.optimizedRotationEnabled"));shapeSpec_.brush.ink=currentTools().shapeKind==ShapeKind::Line?currentInkMode():InkMode::Simple;shapeSpec_.strokeWidth=currentTools().brushProfiles[0].size;shapeSpec_.cornerRadius=currentTools().shapeRounded?currentTools().shapeRadius:0;try{if(currentTools().shapeKind==ShapeKind::Line){
 auto points=selectionLine({int(shapeSpec_.start.x),int(shapeSpec_.start.y)},{int(shapeSpec_.end.x),int(shapeSpec_.end.y)},runtimePreferences_.flag("tools.balancedShiftLineEnabled")||isoLineAlignmentActive());
 if(shapeSpec_.brush.perfectPixels){std::vector<BrushPathPoint> perfect;for(const auto& point:points)appendPerfectPixelSegment(perfect,{point.x,point.y});points.clear();for(const auto& point:perfect)points.push_back({point.x,point.y});}
 currentDocument().updateGeometricBrushPreview(points,shapeColor_,shapeSpec_.brush,currentTools().pencilImageBrush?&*currentTools().pencilImageBrush:nullptr,currentTools().pencilImageBrushAngle,false,tileRepeatIdentity_==currentDocument().identity()?currentView().tileRepeat:repeat::Mode::Off);
}else {shapeSpec_.kind=currentTools().shapeKind;currentDocument().updateShapePreview(shapeSpec_,shapeColor_);}invalidateRect(canvasViewport());}catch(const std::exception& e){currentDocument().cancelShapePreview();shapeDragging_=shapeRequest_=false;if(hasCapture())releaseMouse();status_=U"形状失败："+unicodeText(e.what());refresh();}}}

void Editor::useShapeTool(ShapeKind kind){if(currentDocument().activeMaskId().empty()&&currentDocument().layer().kind=="tilemap"&&currentDocument().tilemapMode()==tiles::Mode::Paint){status_=U"瓦片绘制模式不支持此工具，请切换像素模式";refresh();return;}if(gradientPending_ || gradientDragging_ || selectionDragging_ || floatingDragging_ || shapeDragging_)return;currentDocument().commitFloatingPaste();cancelStroke();currentTools().liquifyTool=false;currentTools().liquifyReset.position.reset();currentTools().smoothTool=false;currentTools().airbrushTool=false;currentTools().rotateTool=false;currentTools().textTool=false;currentTools().moveTool=false;currentTools().shapeKind=kind;if(kind==ShapeKind::Line||kind==ShapeKind::Curve)currentTools().lineToolKind=kind;else currentTools().shapeToolKind=kind;currentTools().shapeTool=true;currentTools().eyedropperTool=false;currentTools().zoomTool=false;currentTools().selectionTool=currentTools().gradientTool=currentTools().fillTool=currentTools().handTool=currentTools().eraser=false;currentPlayback().playing=false;toolRowScroll_=0;refresh();if(!shortcutTemporaryRestore_)saveBrushPreferences();}

void Editor::gradientColors(){gradientSpec_.first=gradientRight_?currentDocument().palette().secondary:ink_;gradientSpec_.last=gradientRight_?ink_:currentDocument().palette().secondary;gradientSpec_.stops=currentTools().gradientFreeform?currentTools().gradientStops:std::vector<GradientStop>{};if(gradientRight_)for(auto& stop:gradientSpec_.stops)stop.position=1-stop.position;}

bool Editor::resolveGradientForIo(){
 if(gradientIoDialogOpen_)return false;
 if(!currentDocument().gradientActive())return true;
 if(!gradientPending_||gradientDragging_)return false;
 if(currentPlayback().playing||!currentDocument().gradientContextValid()){cancelGradientGesture();status_=U"绘制目标或选区已变化，未应用的渐变已取消。";return false;}
 gradientTick();if(!currentDocument().gradientActive())return false;
 const auto identity=currentDocument().identity(),preview=currentDocument().gradientRevision();const auto mask=currentDocument().activeMaskId();
 PendingGradientDialog popup(font_,skin_,toolIcons_);popup.setDisplay(display(),false);const auto size=popup.initialSize();const auto center=bounds().center();popup.setBounds({center.x-size.w/2,center.y-size.h/2,size.w,size.h});
 struct OpenScope{bool& value;OpenScope(bool& v):value(v){value=true;}~OpenScope(){value=false;}} open(gradientIoDialogOpen_);ui::Timer check(40,&popup);
 if(smoke_&&gradientIoDialogForSmoke_){check.Tick.connect([&]{check.stop();gradientIoDialogForSmoke_(popup);});check.start();}
 popup.openWindowInForeground();
 requestFocus();
 // A stale choice may never authorize a replacement preview or another project.
 if(currentDocument().identity()!=identity||!currentDocument().gradientActive()||currentDocument().gradientRevision()!=preview){refresh();return false;}
 if(currentPlayback().playing||!currentDocument().gradientContextValid()||currentDocument().activeMaskId()!=mask){cancelGradientGesture();status_=U"绘制目标或选区已变化，未应用的渐变已取消。";return false;}
 if(popup.result()==1){cancelGradientGesture();return !currentDocument().gradientActive();}
 if(popup.result()!=2){refresh();return false;}
 try{return applyGradientGesture();}
 catch(const std::exception& error){status_=U"渐变应用失败："+unicodeText(error.what());refresh();return false;}
}

void Editor::gradientTick(){if(!currentDocument().gradientActive()){gradientDragging_=gradientPending_=gradientRequest_=false;return;}if(currentDocument().identity()!=gradientIdentity_ || currentDocument().contentRevision()!=gradientContent_ || currentDocument().layer().id!=gradientLayer_ || currentDocument().frame().id!=gradientFrame_){cancelGradientGesture();return;}if(gradientPending_ && (gradientSpec_.first!=(gradientRight_?currentDocument().palette().secondary:currentDocument().palette().primary) || gradientSpec_.last!=(gradientRight_?currentDocument().palette().primary:currentDocument().palette().secondary))){ink_=currentDocument().palette().primary;gradientRequest_=true;}if(!gradientRequest_)return;gradientRequest_=false;gradientColors();gradientSpec_.radial=currentTools().gradientRadial;gradientSpec_.dither=currentTools().gradientDither;currentDocument().updateGradient(gradientSpec_,currentTools().gradientOptions);invalidateRect(canvasViewport());if(previewPanel_&&previewPanel_->isVisible())previewPanel_->invalidate();}

void Editor::gradientChanged(){saveBrushPreferences();gradientRequest_=currentDocument().gradientActive();gradientTick();layoutToolOptions();invalidate();}

void Editor::cancelGradientGesture(){gradientDragging_=gradientPending_=gradientRequest_=false;gradientHandle_=-1;currentDocument().cancelGradient();if(hasCapture())releaseMouse();refresh();}

bool Editor::applyGradientGesture(){gradientRequest_=true;gradientTick();if(!currentDocument().gradientActive())return false;const bool source=currentDocument().layer().kind=="free-tile"&&currentDocument().activeMaskId().empty();if(currentDocument().commitGradient()){if(!source&&(gradientSpec_.start.x!=gradientSpec_.end.x||gradientSpec_.start.y!=gradientSpec_.end.y)&&recentColors_.remember({gradientSpec_.last,gradientSpec_.first})){persistRecentColors();layoutPalette();}if(source)publishNativeStroke(*this,currentDocument().identity(),activeRailTool());}gradientDragging_=gradientPending_=gradientRequest_=false;gradientHandle_=-1;if(hasCapture())releaseMouse();refresh();return true;}

void Editor::useFillTool(){if(currentDocument().activeMaskId().empty()&&currentDocument().layer().kind=="tilemap"&&currentDocument().tilemapMode()==tiles::Mode::Paint){status_=U"瓦片绘制模式不支持填充，请切换像素模式";refresh();return;}if(shapeDragging_ || selectionDragging_ || floatingDragging_ || gradientPending_)return;currentDocument().commitFloatingPaste();cancelStroke();currentTools().magicEraserTool=false;currentTools().liquifyTool=false;currentTools().liquifyReset.position.reset();currentTools().smoothTool=false;currentTools().airbrushTool=false;currentTools().rotateTool=false;currentTools().textTool=false;currentTools().moveTool=false;currentTools().shapeTool=false;currentTools().rememberGradientTool=false;currentTools().gradientTool=false;currentTools().fillTool=true;currentTools().selectionTool=false;currentTools().handTool=currentTools().eraser=false;currentTools().eyedropperTool=false;currentTools().zoomTool=false;refresh();}

void Editor::useGradientTool(){if(currentDocument().activeMaskId().empty()&&currentDocument().layer().kind=="tilemap"&&currentDocument().tilemapMode()==tiles::Mode::Paint){status_=U"瓦片绘制模式不支持此工具，请切换像素模式";refresh();return;}if(shapeDragging_ || selectionDragging_ || floatingDragging_ || gradientPending_)return;currentDocument().commitFloatingPaste();cancelStroke();currentTools().liquifyTool=false;currentTools().liquifyReset.position.reset();currentTools().smoothTool=false;currentTools().airbrushTool=false;currentTools().rotateTool=false;currentTools().textTool=false;currentTools().moveTool=false;currentTools().gradientOptions.visibleLayers=currentTools().fillOptions.visibleLayers;currentTools().gradientOptions.connectivity=currentTools().fillOptions.connectivity;currentTools().shapeTool=false;currentTools().rememberGradientTool=true;currentTools().gradientTool=true;currentTools().fillTool=currentTools().selectionTool=currentTools().handTool=currentTools().eraser=false;currentPlayback().playing=false;currentTools().eyedropperTool=false;currentTools().zoomTool=false;refresh();}

std::optional<SelectionTransform> Editor::selectionTransformTarget() const {if(auto floating=currentDocument().floatingTransform())return floating;if(!currentDocument().selection())return {};const auto& mask=*currentDocument().selection();return SelectionTransform{double(mask.x),double(mask.y),double(mask.width),double(mask.height)};}

TransformPoint Editor::selectionPivotPreset(const SelectionTransform& target,int index) const {auto coordinate=[](double size,int position){const double last=std::max(.5,size-.5);return (position==0?.5:position==2?last:std::min(last,std::floor(size/2)+.5))/std::max(1.0,size);};return transformPoint(target,coordinate(target.width,index%3),coordinate(target.height,index/3));}

TransformPoint Editor::selectionPivotPoint() const {auto target=selectionTransformTarget();return currentView().pivot.value_or(target?selectionPivotPreset(*target,4):TransformPoint{});}

bool Editor::selectionPivotHit(gfx::Point point) const {if(drawingAnchorActive())return false;if(!currentDocument().selection() || !currentView().selectionPivotVisible || currentView().freeTransform || selectionDragging_)return false;const auto p=selectionPivotPoint();const auto screen=canvasDocumentToDisplay(p);return std::abs(point.x-screen.x)<=10 && std::abs(point.y-screen.y)<=10;}

Point Editor::constrainedSelectionDelta(Point delta,bool shift){if(!shift){selectionAxis_=0;return delta;}const int x=std::abs(delta.x),y=std::abs(delta.y);if(!selectionAxis_ && (x || y))selectionAxis_=x>=y?1:2;if(selectionAxis_==1 && y>x*1.2)selectionAxis_=2;if(selectionAxis_==2 && x>y*1.2)selectionAxis_=1;return selectionAxis_==1?Point{delta.x,0}:Point{0,delta.y};}

void Editor::centerContent(bool horizontal,bool vertical){const auto before=currentDocument().selection();const auto pivotBefore=currentView().pivot;if(currentDocument().centerActiveContent(horizontal,vertical)){currentView().pivot=pivotBefore;const auto after=currentDocument().selection();if(currentView().pivot && before && after){currentView().pivot->x+=after->x-before->x;currentView().pivot->y+=after->y-before->y;}currentView().pivotMask=after;currentPlayback().playing=false;}refresh();}

void Editor::trimCanvas(bool allFrames){try{if(currentDocument().trimCanvas(allFrames,currentView().pivot)){currentPlayback().playing=false;currentView().freeTransform=false;fitCanvas();}}catch(const std::exception& e){status_=unicodeText(e.what());}refresh();}

void Editor::cropCanvas(){try{if(currentDocument().cropCanvas(currentView().pivot)){currentPlayback().playing=false;currentView().freeTransform=false;fitCanvas();}}catch(const std::exception& e){status_=unicodeText(e.what());}refresh();}

void Editor::shrinkSelectionToContent(){currentDocument().commitFloatingPaste();const auto before=currentDocument().selection();if(!before)return;auto next=currentDocument().selectionContentBounds(*before);if(!next){status_=U"选区中没有内容";refresh();return;}if(selectionEqual(before,next))return;currentDocument().commitSelection(before,next);currentView().pivot.reset();selectionPropertiesActive_=true;refresh();}

void Editor::showSelectionPivotPopup(bool drawing){if(!drawing&&!currentDocument().selection())return;auto targetForPopup=[&]()->std::optional<SelectionTransform>{return drawing?std::optional<SelectionTransform>{SelectionTransform{0,0,double(currentDocument().width()),double(currentDocument().height())}}:selectionTransformTarget();};auto currentPoint=[&]{return drawing?drawingAnchorPoint():selectionPivotPoint();};auto assignPoint=[&](TransformPoint point){if(drawing)setDrawingAnchor(point);else currentView().pivot=point;};auto& pivotVisible=drawing?currentView().drawingAnchorVisible:currentView().selectionPivotVisible;ui::PopupWindow popup("",ui::PopupWindow::ClickBehavior::CloseOnClickInOtherWindow);popup.setAutoRemap(false);popup.setWantFocus(true);const auto trigger=(drawing?static_cast<ui::Widget*>(drawingAnchorPresetButton_):selectionControls_[15].first)->bounds();const auto popupBounds=gfx::Rect(std::clamp(trigger.x,bounds().x,std::max(bounds().x,bounds().x2()-90*uiScale)),trigger.y2()+2*uiScale,90*uiScale,83*uiScale);popup.setBounds(popupBounds);class PivotPanel final:public ui::Widget{const Skin& skin;public:PivotPanel(const Skin& value):ui::Widget(ui::kGenericWidget),skin(value){}void onPaint(ui::PaintEvent& ev)override{auto& g=*ev.graphics();UiPaintScale scale(g);const auto rect=uiLogical(clientBounds());g.fillRect(skin["panel"],rect);skin.draw(g,"panel_outer",rect);}};auto content=new PivotPanel(skin_);popup.addChild(content);content->setBounds(popupBounds);auto visible=new PixelButton(font_,skin_,drawing?U"显示绘图锚点":U"显示轴心",[&,this]{pivotVisible=!pivotVisible;if(drawing)saveBrushPreferences();else saveSelectionPreferences();invalidateRect(canvasViewport());});visible->active=pivotVisible;visible->icon=pivotVisible?"check":"checkboxUnchecked";visible->iconSkin=&toolIcons_;visible->bareIconWithCaption=true;content->addChild(visible);visible->setBounds(gfx::Rect(popupBounds.x+6*uiScale,popupBounds.y+6*uiScale,78*uiScale,textControlHeight*uiScale));std::array<PixelButton*,9> presets{};for(int i=0;i<9;++i){auto button=new PixelButton(font_,skin_,U"",[&,this,i]{if(auto target=targetForPopup())assignPoint(selectionPivotPreset(*target,i));invalidateRect(canvasViewport());});const char* anchorIcons[]={"nw","n","ne","w","center","e","sw","s","se"};button->icon=drawing?std::string("anchor-preset-")+anchorIcons[i]:"selection-pivot-preset-"+std::to_string(i);button->iconSkin=&toolIcons_;content->addChild(button);button->setBounds(gfx::Rect(popupBounds.x+(6+(i%3)*17)*uiScale,popupBounds.y+(28+(i/3)*17)*uiScale,15*uiScale,15*uiScale));if(auto target=targetForPopup()){const auto point=selectionPivotPreset(*target,i),current=currentPoint();button->active=std::abs(point.x-current.x)<1e-6 && std::abs(point.y-current.y)<1e-6;}presets[i]=button;button->Click.connect([&,i]{for(int j=0;j<9;++j){presets[j]->active=i==j;presets[j]->invalidate();}});}visible->Click.connect([&,this,visible]{visible->active=pivotVisible;visible->icon=pivotVisible?"check":"checkboxUnchecked";visible->invalidate();});popup.Resize.connect([&,content,visible](ui::ResizeEvent&){const auto area=content->bounds();visible->setBounds(gfx::Rect(area.x+6*uiScale,area.y+6*uiScale,78*uiScale,textControlHeight*uiScale));for(int i=0;i<9;++i)presets[i]->setBounds(gfx::Rect(area.x+(6+(i%3)*17)*uiScale,area.y+(28+(i/3)*17)*uiScale,15*uiScale,15*uiScale));});std::unique_ptr<ui::Timer> verify;if(smoke_){verify=std::make_unique<ui::Timer>(160,&popup);verify->Tick.connect([&]{if(presets[0]->bounds().x!=visible->bounds().x || presets[3]->bounds().x!=visible->bounds().x || presets[6]->bounds().x!=visible->bounds().x)throw std::runtime_error("Pivot popup left alignment");presets[0]->Click();if(auto target=targetForPopup()){const auto expected=selectionPivotPreset(*target,0);if(currentPoint().x!=expected.x || currentPoint().y!=expected.y)status_=U"轴心预设测试失败";}writeSmokeFrame(popup.display()->nativeSurface().get(),assets_.parent_path()/"selection-pivot-smoke.bmp");verify->stop();popup.closeWindow(nullptr);});verify->start();}popup.openWindowInForeground();requestFocus();}

void Editor::startFreeSelectionTransform(){if(!currentDocument().selection() || selectionDragging_ || floatingDragging_)return;
 if(currentDocument().activeMaskId().empty()&&currentDocument().layer().kind=="free-tile"){
  if(currentView().frameSelection||!freeTileSelectionTargetBounds(currentDocument())||currentDocument().hasSelectedGroups())return;
  for(const auto& id:currentDocument().timelineSelection().layers)if(id!=currentDocument().layer().id)return;
  for(const auto& id:currentDocument().timelineSelection().cels){const auto* c=currentDocument().timeline().findCelById(id);if(!c||c->layerId!=currentDocument().layer().id||c->frameId!=currentDocument().frame().id)return;}
  currentDocument().commitFloatingPaste();useSelectionTool();if(!currentDocument().selection())return;
 }
 auto target=*selectionTransformTarget();if(!currentDocument().beginSelectionContentMove(false,currentView().frameSelection))return;target.quad=std::array<TransformPoint,4>{{transformPoint(target,0,0),transformPoint(target,1,0),transformPoint(target,1,1),transformPoint(target,0,1)}};currentDocument().transformFloatingPaste(target,false);currentView().freeTransform=true;currentTools().selectionTool=true;currentTools().eyedropperTool=false;currentTools().zoomTool=false;selectionPropertiesActive_=true;refresh();}

TransformPoint Editor::transformCanvasPoint(gfx::Point p) const {return canvasDocumentPoint(p);}

std::optional<SelectionTransform> Editor::selectionControlTarget() const {

    auto target=selectionTransformTarget();

    if(target && !target->quad && target->angle==0 && target->shearX==0 && target->shearY==0 && currentDocument().selection()){

      const auto& mask=*currentDocument().selection();target->x=mask.x;target->y=mask.y;target->width=mask.width;target->height=mask.height;

    }

    return target;

  }

std::string Editor::transformHit(gfx::Point p)const {auto target=selectionControlTarget();if(!target)return {};auto point=transformCanvasPoint(p);if(tileRepeatIdentity_==currentDocument().identity()&&currentView().tileRepeat!=repeat::Mode::Off){const auto mapped=repeat::map({point.x,point.y},currentDocument().width(),currentDocument().height(),currentView().tileRepeat);if(!mapped)return {};point={mapped->local.x,mapped->local.y};}return selectionTransformHit(*target,point,1.0/canvasScale());}

bool Editor::celClipboardContext()const{return !paletteFocused_ && !currentDocument().timelineSelection().cels.empty();}

void Editor::cutTimelineCels(){try{currentDocument().clearMaskClipboard();currentPlayback().playing=false;if(!currentDocument().cutSelectedCels()){refresh();return;}freeTileInstanceClipboard_.reset();celClipboardSnapshot_=currentDocument().exportCelClipboard();pixelClipboard_.captureStructuredCopyBaseline();pixelClipboard_.clear();layerClipboardSnapshot_.reset();frameClipboardSnapshot_={};status_=U"单元格已剪切";}catch(const std::exception& e){status_=unicodeText(e.what());}refresh();}

bool Editor::hasApplicationFrameClipboard()const{return !frameClipboardSnapshot_.items.empty();}

bool Editor::applicationCelSelectionOnly()const{return !celClipboardSnapshot_.items.empty() && bool(celClipboardSnapshot_.items.front().selectionPixels);}

bool Editor::hasApplicationCelClipboard()const{return !celClipboardSnapshot_.items.empty();}

std::optional<int> Editor::timelineGifDropIndex(gfx::Point at)const{

    if(!documentOpen_ || homeOpen_ || !columnShown(2) || pending_!=Pending::None)return {};

    const auto grid=timelineFrameViewport(true)|timelineFrameViewport();if(!grid.contains(at))return {};

    return std::clamp(currentView().frames+int(std::floor(double(at.x-grid.x+currentView().frameRemainder)/(timelineFrameWidth()*uiScale))),0,9999);

  }

void Editor::clearTimelineGifDrop(){const bool changed=gifDropTargetIndex_.has_value()||hasProperty(TimelineGifPlacement::key);gifDropTargetIndex_.reset();removeProperty(TimelineGifPlacement::key);if(changed)invalidateTimelineGrid();}

bool Editor::handleTimelineGifDrag(os::DragEvent& event,bool drop){

    const auto index=timelineGifDropIndex(event.position());auto data=event.dataProvider();if(!index || !data || !data->contains(os::DragDataItemType::Paths)){clearTimelineGifDrop();return false;}

    // Legacy document-drop-service normalizes/deduplicates before claimPaths;
    // useAppDocumentIO claims the timeline only for a single GIF.
    const auto paths=data->getPaths();if(paths.empty() || !std::all_of(paths.begin(),paths.end(),[](const auto& path){const auto name=std::filesystem::u8path(path).filename().wstring();return name.size()>=4&&_wcsicmp(name.c_str()+name.size()-4,L".gif")==0;}) || (drop&&paths.size()!=1)){clearTimelineGifDrop();return false;}

    if(!event.sourceSupports(os::DropOperation::Copy)){clearTimelineGifDrop();event.dropResult(os::DropOperation::None);return true;}

    auto sourceInfo=std::dynamic_pointer_cast<TimelineGifSource>(getProperty(TimelineGifSource::key));
    const auto sourcePath=std::filesystem::u8path(paths.front());
    if(!sourceInfo||sourceInfo->path!=sourcePath){sourceInfo=std::make_shared<TimelineGifSource>(sourcePath);setProperty(sourceInfo);}
    const TimelineRows rows(currentDocument().timeline(),currentDocument().collapsedGroupIds(),!timelineHidden_);
    const auto viewport=timelineRowViewport();const int step=timelineRowHeight()*uiScale;
    const double relative=double(event.position().y-viewport.y+currentView().layerRemainder)/step;
    const int hovered=currentView().layers+int(std::floor(relative));
    int insertionRow=0;LayerPanelDropTarget placement{LayerPanelDropTarget::Kind::Top,LayerPanelKind::Layer,{}};
    if(event.position().y>=viewport.y){
      if(hovered>=rows.size()){insertionRow=rows.size();placement.kind=LayerPanelDropTarget::Kind::Bottom;}
      else if(const auto* node=rows.at(std::max(0,hovered))){
        const double fraction=relative-std::floor(relative);const bool below=fraction>=.5;
        bool middle=fraction>=.2&&fraction<.8;
        if(middle&&node->kind==LayerPanelKind::Layer){
          const auto* layer=rows.layer(std::max(0,hovered));
          middle=layer&&layer->kind.empty()&&!currentDocument().layerEffectivelyLocked(*layer)&&sourceInfo->frames.has_value();
          if(middle){const auto& frames=currentDocument().timeline().state().frames;const auto end=std::min<std::size_t>(frames.size(),std::size_t(*index)+*sourceInfo->frames);for(std::size_t i=*index;i<end;++i){const auto* cel=currentDocument().timeline().findCel(layer->id,frames[i].id);if(cel&&celHasContent(cel)){middle=false;break;}}}
        }
        placement={middle?LayerPanelDropTarget::Kind::Inside:below?LayerPanelDropTarget::Kind::Below:LayerPanelDropTarget::Kind::Above,node->kind,rows.owner(std::max(0,hovered))};
        // A layer-row center writes into that layer; boundaries create a sibling.
        // Group centers retain the existing insertion-inside-group behavior.
        if(rows.mask(std::max(0,hovered)))placement.kind=below?LayerPanelDropTarget::Kind::Below:LayerPanelDropTarget::Kind::Above;
        insertionRow=std::max(0,hovered)+(placement.kind==LayerPanelDropTarget::Kind::Above||(middle&&node->kind==LayerPanelKind::Layer)?0:1);
      }
    }
    event.dropResult(os::DropOperation::Copy);if(!drop){
      auto previous=std::dynamic_pointer_cast<TimelineGifPlacement>(getProperty(TimelineGifPlacement::key));
      if(gifDropTargetIndex_!=index||!previous||previous->row!=insertionRow||previous->target.kind!=placement.kind||previous->target.id!=placement.id){gifDropTargetIndex_=index;setProperty(std::make_shared<TimelineGifPlacement>(insertionRow,placement));invalidateTimelineGrid();}return true;
    }

    clearTimelineGifDrop();try{for(const auto& path:paths){auto source=std::unique_ptr<Document>(new Document(openGifAnimation(std::filesystem::u8path(path))));if(currentDocument().importGifAnimationLayer(*source,*index,&currentView().maskSlots,&currentView().maskAnchor,&placement)){currentView().maskSlots.clear();currentView().maskAnchor.reset();clearTimelineRowSelection();currentPlayback().playing=false;currentView().frameSelection=false;timelineSelectionIdentity_=currentDocument().identity();currentView().guides=true;paletteFocused_=false;status_=U"GIF 已导入时间轴";}}}catch(const std::exception& error){status_=unicodeText(error.what());}refresh();event.acceptDrop(true);return true;

  }

void Editor::copyTimelineFrames(){try{currentDocument().clearMaskClipboard();if(currentDocument().copySelectedFrames()){freeTileInstanceClipboard_.reset();frameClipboardSnapshot_=currentDocument().exportFrameClipboard();pixelClipboard_.captureStructuredCopyBaseline();pixelClipboard_.clear();layerClipboardSnapshot_.reset();celClipboardSnapshot_={};}}catch(const std::exception& e){status_=unicodeText(e.what());}refresh();}

void Editor::cutTimelineFrames(){auto selectionHistory=currentDocument().trackAnimationSelectionHistory(true);try{currentDocument().clearMaskClipboard();currentPlayback().playing=false;if(currentDocument().copySelectedFrames()){auto snapshot=currentDocument().exportFrameClipboard();frameClipboardSnapshot_=std::move(snapshot);freeTileInstanceClipboard_.reset();pixelClipboard_.captureStructuredCopyBaseline();pixelClipboard_.clear();layerClipboardSnapshot_.reset();celClipboardSnapshot_={};currentDocument().cutSelectedFrames();}}catch(const std::exception& e){status_=unicodeText(e.what());}refresh();}

void Editor::pasteTimelineFrames(){try{if(currentDocument().pasteFrameClipboard(frameClipboardSnapshot_)){if(frameClipboardSnapshot_.sourceIdentity==currentDocument().identity()){currentView().maskSlots.clear();currentView().maskAnchor.reset();}clearTimelineRowSelection();currentView().guides=true;currentView().frameSelection=!currentDocument().selectedFrames().empty();}}catch(const std::exception& e){status_=unicodeText(e.what());}refresh();}

void Editor::copyTimelineCels(){try{currentDocument().clearMaskClipboard();if(currentDocument().copySelectedCels()){freeTileInstanceClipboard_.reset();celClipboardSnapshot_=currentDocument().exportCelClipboard();pixelClipboard_.captureStructuredCopyBaseline();pixelClipboard_.clear();layerClipboardSnapshot_.reset();frameClipboardSnapshot_={};status_=U"单元格已复制";}else{celClipboardSnapshot_={};frameClipboardSnapshot_={};status_=U"没有选中的单元格";}}catch(const std::exception& e){status_=unicodeText(e.what());}refresh();}

void Editor::pasteTimelineCels(){auto selectionHistory=currentDocument().trackAnimationSelectionHistory(false);try{if(!celClipboardSnapshot_.items.empty())currentDocument().pasteCelClipboard(celClipboardSnapshot_);if(currentDocument().floating()){currentPlayback().playing=false;currentTools().selectionTool=true;currentTools().eyedropperTool=currentTools().handTool=false;}}catch(const std::exception& e){status_=unicodeText(e.what());}refresh();}

bool Editor::pixelClipboardContext() const {return !paletteFocused_ && (!currentView().frameSelection || !currentDocument().activeMaskId().empty());}
bool Editor::mixedPixelCopyContext(bool cut)const{return currentDocument().hasTilemapContent()&&pixelClipboardContext()&&currentDocument().selection()&&((!cut&&celClipboardContext())||!currentDocument().activeMaskId().empty()||currentDocument().layer().kind.empty()||(cut?currentDocument().tilemapSelectionCutAvailable():currentDocument().layer().kind=="tilemap"));}
bool Editor::mixedPixelPasteContext()const{if(currentDocument().hasTilemapContent()&&pixelClipboardContext()&&!currentDocument().activeMaskId().empty())return true;return currentDocument().hasTilemapContent()&&pixelClipboardContext()&&currentDocument().activeMaskId().empty()&&currentDocument().layer().kind.empty()&&!currentDocument().hasSelectedGroups()&&!currentDocument().layerEffectivelyLocked(currentDocument().layer())&&!layerClipboardSnapshot_&&!currentView().frameSelection&&(!celClipboardContext()||!hasApplicationCelClipboard());}

void Editor::beginLayerTransform(){if(selectionDragging_ || floatingDragging_)return;if(currentDocument().activeMaskId().empty()&&!currentDocument().hasSelectedGroups()&&currentDocument().layer().kind=="text"){const auto layers=currentDocument().selectedLayerIdsWithGroups();const auto source=currentDocument().timeline().resolveSurface(currentDocument().cel().id);if((layers.empty()||(layers.size()==1&&layers.front()==currentDocument().layer().id))&&source.source&&source.source->text&&source.source->text->boxed)return;}if(!currentDocument().beginLayerTransform()){status_=U"所选图层隐藏、锁定或没有可变换内容";refresh();return;}currentView().pivot.reset();currentView().freeTransform=false;selectionPropertiesActive_=false;useSelectionTool(0);currentTools().selectionMode=0;}

void Editor::useSelectionTool(int kind){if(shapeDragging_ || gradientPending_ || gradientDragging_ || floatingDragging_ || (selectionDragging_ && currentTools().selectionKind==5))return;if(selectionDragging_ || floatingDragging_)endSelectionGesture(!polygonPending_);if(kind>=0)currentTools().selectionKind=kind;currentDocument().commitFloatingPaste();cancelStroke();currentTools().liquifyTool=false;currentTools().liquifyReset.position.reset();currentTools().smoothTool=false;currentTools().airbrushTool=false;currentTools().rotateTool=false;currentTools().textTool=false;currentTools().moveTool=false;currentTools().selectionTool=true;currentTools().shapeTool=false;currentTools().gradientTool=false;currentTools().fillTool=false;currentTools().handTool=false;currentTools().eraser=false;currentPlayback().playing=false;currentTools().eyedropperTool=false;currentTools().zoomTool=false;refresh();if(kind>=0&&!shortcutTemporaryRestore_)saveSelectionPreferences();}

void Editor::selectAllPixels(){selectionCommandOverride_=true;currentDocument().commitFloatingPaste();useSelectionTool();currentDocument().selectAllPixels();selectionPropertiesActive_=false;currentView().pivot.reset();currentView().pivotMask=currentDocument().selection();currentView().freeTransform=false;refresh();}

void Editor::copyMergedPixels(){try{auto payload=currentDocument().copyMergedPixels();if(!payload){pixelClipboard_.clear();status_=U"没有可复制的合并像素";}else{freeTileInstanceClipboard_.reset();layerClipboardSnapshot_.reset();celClipboardSnapshot_={};frameClipboardSnapshot_={};status_=pixelClipboard_.write(*payload)?U"合并像素已复制":U"已复制到内部剪贴板，系统剪贴板不可用";}}catch(const std::exception& e){status_=U"复制合并失败："+unicodeText(e.what());}refresh();}

void Editor::cutSelectionPixels(){const bool paintPixelBlocked=currentDocument().tilemapPaintSelectionDeleteBlocked();std::optional<SelectionClipboard> copied;currentDocument().cutPixels(copied);selectionPropertiesActive_=false;currentView().pivot.reset();currentView().freeTransform=false;if(paintPixelBlocked)status_=U"请在瓦片集中选择新增、绘制或修改模式；其他像素操作需先栅格化图层。";}

void Editor::copySelectionPixels(bool cut){if(paletteFocused_){if(!cut)copyPaletteColors();return;}if(!pixelClipboardContext()){status_=U"当前色卡或时间轴剪贴板尚未接入";refresh();return;}if(!currentDocument().selection()){status_=U"需要像素选区";refresh();return;}auto payload=currentDocument().copyPixels();if(!payload){freeTileInstanceClipboard_.reset();pixelClipboard_.clear();status_=U"选区没有可复制像素";if(cut)cutSelectionPixels();refresh();return;}freeTileInstanceClipboard_.reset();layerClipboardSnapshot_.reset();celClipboardSnapshot_={};frameClipboardSnapshot_={};if(!pixelClipboard_.write(*payload))status_=U"已复制到内部剪贴板，系统剪贴板不可用";else status_=U"像素已复制";if(cut)cutSelectionPixels();refresh();}

void Editor::pasteSelectionPixels(){
 if(paletteFocused_){pastePaletteColors();return;}
 if(!pixelClipboardContext()){status_=U"当前色卡或时间轴剪贴板尚未接入";refresh();return;}
 try{
  currentDocument().commitFloatingPaste();auto payload=pixelClipboard_.read();
  if(!payload){if(freeTileInstanceClipboard_&&currentDocument().activeMaskId().empty()&&currentDocument().layer().kind=="free-tile"){currentDocument().pasteFreeTileInstances(*freeTileInstanceClipboard_);selectionPropertiesActive_=currentView().freeTransform=false;currentView().pivot.reset();refresh();return;}status_=U"剪贴板没有像素图像";refresh();return;}
  const auto viewport=canvasViewport();const double scale=canvasScale();
  const int left=int(std::floor((viewport.x-currentView().canvas.x)/scale)),top=int(std::floor((viewport.y-currentView().canvas.y)/scale)),right=int(std::ceil((viewport.x2()-currentView().canvas.x)/scale)),bottom=int(std::ceil((viewport.y2()-currentView().canvas.y)/scale));
  const auto position=PixelClipboard::resolvePlacement(*payload,currentDocument().width(),currentDocument().height(),left,top,right,bottom);
  if(currentDocument().activeMaskId().empty()&&currentDocument().layer().kind=="free-tile"){const bool pasted=currentDocument().pasteFreeTilePixels(*payload,position);status_=pasted?U"图像已粘贴到自由瓦片":U"自由瓦片目标不可用或没有可粘贴的变化";if(pasted)tilesetPanelOpen_=true;refresh();return;}
  if(currentDocument().beginFloatingPaste(*payload,position.x,position.y)){currentPlayback().playing=false;currentTools().liquifyTool=currentTools().smoothTool=currentTools().airbrushTool=currentTools().textTool=currentTools().moveTool=currentTools().shapeTool=currentTools().gradientTool=currentTools().fillTool=currentTools().eraser=false;currentTools().liquifyReset.position.reset();currentTools().selectionTool=true;currentTools().eyedropperTool=false;currentTools().zoomTool=false;currentTools().handTool=false;status_=U"浮动粘贴：拖动移动，Enter 确认，Esc 取消";}
  else status_=U"目标图层锁定或剪贴板没有可粘贴像素";
  refresh();
 }catch(const std::exception& e){status_=U"粘贴失败："+unicodeText(e.what());refresh();}
}

int Editor::selectionHit(gfx::Point position) const {auto point=canvasDocumentPoint(position);if(tileRepeatIdentity_==currentDocument().identity()&&currentView().tileRepeat!=repeat::Mode::Off){const auto mapped=repeat::map({point.x,point.y},currentDocument().width(),currentDocument().height(),currentView().tileRepeat);if(!mapped)return 0;point={mapped->local.x,mapped->local.y};}if(!currentView().freeTransform&&tabletAssist_.owner==currentDocument().identity()&&tabletAssist_.explicitMove&&currentDocument().selection()){const auto hit=selectionContentHit(currentDocument().selection(),point.x,point.y,8.0/canvasScale());if(hit)return tabletAssist_.boxMove?1:2;}if(currentView().freeTransform){auto target=selectionTransformTarget();if(target && target->quad){const auto uv=selectionQuadMap(*target->quad,point,true);return uv.x>=-1e-7 && uv.x<=1+1e-7 && uv.y>=-1e-7 && uv.y<=1+1e-7?2:0;}}return selectionContentHit(currentDocument().selection(),point.x,point.y,8.0/canvasScale());}

void Editor::endSelectionGesture(bool cancel){if(cancel)NativePointerFrame::cancel(*this);else NativePointerFrame::flush(*this);if(!selectionDragging_ && !floatingDragging_)return;if(!cancel&&!polygonPending_)if(auto raster=std::dynamic_pointer_cast<SelectionDragRaster>(getProperty("moonsprite.selection-drag-raster"))){if(raster->document!=currentDocument().identity())throw std::logic_error("Selection preview document changed");auto exact=raster->build();selectionPreview_=std::move(exact);}removeProperty("moonsprite.selection-drag-raster");alignmentGuides_.clear();moveAlignmentTargets_.clear();smartMoveEnabled_=false;if(cancel){wand_.cancel();if(floatingDragging_){if(currentDocument().paintCellMoving())currentDocument().finishPaintCellMove(true);else currentDocument().cancelFloatingPaste();currentView().pivot=selectionPivotBeforeGesture_;}else currentDocument().previewSelection(selectionBefore_);}else if(floatingDragging_&&currentDocument().paintCellMoving()){currentDocument().finishPaintCellMove();}else if(floatingDragging_&&currentDocument().freeTileSelectionPlacementMoving()){currentDocument().commitFloatingPaste();}else if(selectionDragging_){if(selectionBoxDragging_)currentDocument().commitSelectionBox(selectionBefore_);else{auto symmetric=[&](const std::optional<SelectionMask>& incoming){return symmetrySelection(incoming,currentDocument().width(),currentDocument().height(),currentDocument().symmetryAxes,currentDocument().symmetryCenter());};if(currentTools().selectionKind==5)currentDocument().previewSelection(combineSelection(selectionBefore_,symmetric(selectionBrushStroke_.mask(currentDocument().width())),gestureSelectionMode_));if(polygonPending_){const auto mode=tileRepeatIdentity_==currentDocument().identity()?currentView().tileRepeat:repeat::Mode::Off;currentDocument().previewSelection(combineSelection(selectionBefore_,symmetric(mode!=repeat::Mode::Off?repeatedLassoSelection(selectionPath_,currentDocument().width(),currentDocument().height(),mode):lassoSelection(selectionPath_,currentDocument().width(),currentDocument().height(),true,runtimePreferences_.flag("tools.balancedShiftLineEnabled"))),gestureSelectionMode_));}const bool moved=selectionMoved_ || currentTools().selectionKind>=2 || quickSelection_;const auto after=moved?(currentTools().selectionKind==3 || currentTools().selectionKind==5?currentDocument().selection():combineSelection(selectionBefore_,quickSelection_||currentTools().selectionKind==4?selectionPreview_:symmetric(selectionPreview_),gestureSelectionMode_)):gestureSelectionMode_==0?std::optional<SelectionMask>{}:selectionBefore_;if(currentTools().temporaryBrushCapture){currentDocument().previewSelection(selectionBefore_);if(after)finishTemporaryBrushCapture(*after);}else currentDocument().commitSelection(selectionBefore_,after,true);currentView().frameSelection=false;}}removeProperty("moonsprite.wand-seed-region");selectionDragging_=floatingDragging_=selectionBoxDragging_=polygonPending_=false;selectionPath_.clear();selectionPathRedo_.clear();selectionBrushStroke_={};selectionPreview_.reset();marqueeTarget_.reset();marqueeRotationStart_.reset();marqueeResizeStart_.reset();marqueeCtrlRestore_.reset();marqueeSpaceTarget_.reset();marqueeDrawingAnchor_.reset();quickSelection_=false;selectionRight_=false;selectionAxis_=0;if(!selectionStatusBefore_.empty()){status_=selectionStatusBefore_;selectionStatusBefore_.clear();}transformHandle_.clear();if(hasCapture())releaseMouse();refresh();}

const std::unordered_map<std::size_t,Pixel>* Editor::brushLineBaseline(const BrushLineAnchor* anchor) const {
    if(currentDocument().activeMaskId().empty()&&currentDocument().layer().kind=="free-tile")return nullptr;

    // Legacy keeps the endpoint in the session, but its paint baseline belongs
    // to the editable layer (including an attached mask) and latest history.
    if(!anchor || anchor->revision!=currentDocument().revision() || anchor->layer!=(currentDocument().activeMaskId().empty()?currentDocument().layer().id:currentDocument().activeMaskId()))return nullptr;

    if(!anchor->baselinePoints.empty()){anchor->baseline.reserve(anchor->baselinePoints.size());for(const auto& item:anchor->baselinePoints)anchor->baseline.emplace(item);anchor->baselinePoints.clear();}

    return &anchor->baseline;

  }

bool Editor::ordinaryBrushTool() const {return !currentTools().liquifyTool && !currentTools().smoothTool && !currentTools().airbrushTool && !currentTools().textTool && !currentTools().moveTool && !currentTools().selectionTool && !currentTools().shapeTool && !currentTools().gradientTool && !currentTools().fillTool && !currentTools().handTool && !currentTools().zoomTool && !currentTools().eyedropperTool;}

const Editor::BrushLineAnchor* Editor::brushLineAnchor() const {if(currentDocument().activeMaskId().empty()&&currentDocument().layer().kind=="free-tile"&&(currentDocument().freeTilePaintMode()||!currentDocument().layer().freeTiles||currentDocument().layer().freeTiles->sources.empty()))return nullptr;const auto& a=brushFeedback_.brushLineAnchors_[currentTools().eraser?1:0];return a && a->identity==currentDocument().identity() && a->frame==currentDocument().frame().id?&*a:nullptr;}

void Editor::flushBrushSizePreferences(){
 if(auto preview=modifierBrushPreview(*this);preview&&preview->rollback){if(!preview->valid(currentDocument().identity(),activeRailTool())){preview->discard();brushFeedback_.brushPreferencesPending_=false;return;}preview->commit();}
 if(!brushFeedback_.brushPreferencesPending_)return;
 brushFeedback_.brushPreferencesPending_=false;
 if(currentTools().airbrushTool)saveAirbrushPreferences();else if(currentTools().smoothTool)saveSmoothPreferences();else if(currentTools().liquifyTool)saveLiquifyPreferences();else saveBrushPreferences();
}

bool Editor::modifierBrushSupported() const {
 if(!legacyToolHasBrushSizing(activeRailTool()))return false;
 // Independent tool sizes and the native tilemap brush do not use image size.
 return !currentTools().pencilImageBrush||!currentTools().pencilImageBrush->intrinsicSize||currentTools().smoothTool||currentTools().airbrushTool||currentTools().liquifyTool||(currentTools().selectionTool&&currentTools().selectionKind==5)||currentDocument().layer().kind=="tilemap";
}

namespace {
template<class Tools>
auto& sizingValue(Tools& tools){
 if(tools.airbrushTool)return tools.airbrushSettings.scatterRadius;
 if(tools.smoothTool)return tools.smoothBrush.size;
 if(tools.liquifyTool)return tools.liquifyOptions.radius;
 return tools.brushProfiles[tools.eraser?1:0].size;
}
}

int Editor::modifierBrushSize() const{return sizingValue(currentTools());}

void Editor::setModifierBrushSize(int value) {
 value=std::clamp(value,1,64);
 auto& size=sizingValue(currentTools());
 const int previous=size;
 if(previous==value)return;

 const auto tool=activeRailTool();
 const auto identity=currentDocument().identity();
 const bool transient=brushFeedback_.modifierBrushSize_&&!brushFeedback_.modifierBrushSize_->pressed;
 if(auto preview=modifierBrushPreview(*this);preview&&preview->rollback&&(!transient||!preview->valid(identity,tool)))
  flushBrushSizePreferences();
 if(transient){
  auto preview=modifierBrushPreview(*this,true);
  if(!preview->rollback){
   if(brushFeedback_.brushPreferencesPending_)flushBrushSizePreferences();
   const auto owner=std::weak_ptr<ProjectSession>(activeSession_);
   preview->identity=identity;preview->tool=tool;
   preview->rollback=[owner,identity,target=&size,previous]{
    const auto session=owner.lock();
    if(session&&session->value&&session->value->identity()==identity)*target=previous;
   };
  }
 }

 const auto oldDamage=brushPreviewDamage(paletteMousePosition_);
 size=value;
 const bool selectionBrush=currentTools().selectionTool&&currentTools().selectionKind==5;
 const auto& brush=currentTools().smoothTool?currentTools().smoothBrush:currentTools().brushProfiles[currentTools().eraser?1:0];
 const bool angleVisibilityChanges=(selectionBrush||currentTools().smoothTool)&&brush.shape!=BrushShape::Round&&
  (previous==1)!=(value==1);
 PixelEntry* input=brushSizeInput_;
 if(currentTools().smoothTool)input=static_cast<PixelEntry*>(smoothControls_[1].first);
 else if(currentTools().liquifyTool)input=liquifyRadiusInput_;
 else if(currentTools().airbrushTool)input=airbrushFields_[0];
 if(angleVisibilityChanges)layoutToolOptions();
 else if(input&&input->isVisible()&&!input->hasFocus()){
  updatingBrushFields_=true;
  input->setText(std::to_string(value));
  updatingBrushFields_=false;
 }
 if(parameterRangeOwner_==input&&input)syncParameterRange();
 if(input==brushSizeInput_&&brushRange_&&!brushRangeOpacity_){
  brushRange_->value=value;brushRange_->invalidate();
 }
 invalidateBrushFootprints(*this,oldDamage,brushPreviewDamage(paletteMousePosition_));
 brushFeedback_.brushPreferencesPending_=true;
 brushFeedback_.brushPreferencesDue_=std::chrono::steady_clock::now()+std::chrono::milliseconds(250);
}

void Editor::finishModifierBrushSize(){if(!brushFeedback_.modifierBrushSize_)return;NativePointerFrame::flush(*this);flushBrushSizePreferences();brushFeedback_.modifierBrushSize_.reset();if(hasCapture())releaseMouse();updateNavigationCursor();}

void Editor::invalidatePanMovement(gfx::Point delta) {
    const auto paneKey="moonsprite.document-pane."+std::to_string(currentDocument().identity());
    for(auto child:children())if(child->isVisible()&&child->getProperty(paneKey)){
      child->invalidateRect(canvasViewport());
      for(auto bar:quickBars_)if(bar&&bar->isVisible()&&bar->bounds().intersects(canvasViewport()))bar->invalidate();
      return;
    }
    if(std::exchange(navigation_.panNeedsCleanFrame_,false)||currentView().rotation.active()){
      invalidateRect(canvasViewport());
      return;
    }

    const auto viewport=canvasViewport();

    gfx::Region drawable;getDrawableRegion(drawable,ui::Widget::kCutTopWindows);

    drawable&=gfx::Region(viewport);
    // Sibling document windows are stationary overlays, not part of this
    // canvas bitmap. Exclude them from both scroll source and destination.
    for(auto child:children())if(child->isVisible()&&child->hasProperty("moonsprite.document-pane-surface"))
      drawable-=gfx::Region(child->bounds());


    // Use the displayed column frames, including the areas between individual
    // controls. These pixels belong to stationary overlays on the back layer.
    gfx::Region floatingColumns;
    if(!advancedActive()){
      const auto geometry=columnGeometry(uiLogical(clientBounds()));
      for(int id=0;id<panels::columnCount;++id){
        if(!geometry.shown[id]||!columnFloating(id))continue;
        const auto frame=geometry.panel[id];
        floatingColumns|=gfx::Region(viewport.createIntersection(toDisplay({frame.x,frame.y,frame.w,frame.h})));
      }
    }
    drawable-=floatingColumns;

    bool transferred=false;
    if(navigation_.panBlit_ && display() && !display()->nativeWindow()->gpuAcceleration() &&
       !(currentPlayback().playing&&std::getenv("MOONSPRITE_PLAYBACK_PAN_REFERENCE")) &&

       !currentTools().selectionTool && !currentDocument().gradientActive() && !currentDocument().floating()) {

      gfx::Region valid=drawable;
      // Playback invalidates the viewport whenever its frame advances. Those
      // pixels cannot be copied; clean pixels between ticks can use the same
      // overlap-safe scroll as a paused canvas (Aseprite View::setViewScroll).
      valid-=getUpdateRegion();
      valid-=display()->getInvalidRegion();
      // Fixed text and translucent tools already contain composited pixels.
      // Keep both their original area and its shifted copy out of the move.
      valid-=gfx::Region(canvasDimensionsBounds(font_,currentDocument(),viewport,&currentView().rotation));
      for(auto bar:quickBars_)if(bar&&bar->isVisible())valid-=gfx::Region(bar->bounds());

      auto source=valid;source.offset(-delta.x,-delta.y);source&=valid;

      if(!source.isEmpty()){

        ui::move_region(display(),source,delta.x,delta.y);++navigation_.canvasBlitMoves_;transferred=true;

        source.offset(delta.x,delta.y);drawable-=source;

      }

    }

    for(auto bar:quickBars_)if(bar&&bar->isVisible())bar->invalidate();

    for(const auto& r:drawable)navigation_.canvasPanRepaintPixels_+=std::uint64_t(r.w)*r.h;

    if(transferred&&(currentPlayback().playing||!floatingColumns.isEmpty())){
      // The exposed border is often several disjoint strips around fixed
      // controls. Render that region once at this coalesced pointer boundary,
      // rather than repeating canvas setup for one paint message per strip.
      ui::Graphics graphics(display(),display()->backLayer()->surface(),bounds().x,bounds().y);
      auto local=drawable;local.offset(-bounds().origin());graphics.saveClip();graphics.clipRegion(local);
      paintCanvas(graphics);graphics.restoreClip();
      for(const auto& r:drawable)display()->dirtyRect(r);
      return;
    }
    invalidateRegion(drawable);

  }

void Editor::updateNavigationCursor() {if(refreshCursor_) refreshCursor_();}

void Editor::finishPan(bool cancel) {

    if(!cancel)NativePointerFrame::flush(*this);else NativePointerFrame::cancel(*this);

    if(!navigation_.pan_.active) return;

    if(cancel) {currentView().canvas.x=navigation_.pan_.origin.x;currentView().canvas.y=navigation_.pan_.origin.y;}

    navigation_.pan_.end();navigation_.panButton_=ui::kButtonNone;
    navigation_.panNeedsCleanFrame_=false;layoutCanvasScrollBars();

    if(hasCapture()) releaseMouse();

    updateNavigationCursor();invalidateRect(canvasViewport());
    for(auto bar:quickBars_)if(bar&&bar->isVisible())bar->invalidate();

  }

void Editor::selectionAutoPan(gfx::Point pointer){if(!(selectionDragging_ || floatingDragging_) || currentTools().selectionKind==4 || currentTools().selectionKind==5)return;const auto viewport=canvasViewport();auto speed=[](int point,int start,int end){return point<start+28?-std::min(16.0,std::max(2.0,(start+28-point)*.4)):point>end-28?std::min(16.0,std::max(2.0,(point-(end-28))*.4)):0.0;};const int dx=int(std::round(speed(pointer.x,viewport.x,viewport.x2()))),dy=int(std::round(speed(pointer.y,viewport.y,viewport.y2())));if(!dx && !dy)return;panCanvasDisplay(-dx,-dy);constrainCanvas();invalidateRect(viewport);}

void Editor::constrainCanvas(bool updateScrollbars) {

    const auto viewport=canvasViewport();

    if(currentView().rotation.active()){const auto center=currentView().rotation.forward({currentView().canvas.x+currentView().canvas.w/2.,currentView().canvas.y+currentView().canvas.h/2.},canvasRotationPivot());const double rad=currentView().rotation.degrees*3.14159265358979323846/180;const double w=std::ceil(std::abs(std::cos(rad))*currentView().canvas.w+std::abs(std::sin(rad))*currentView().canvas.h),h=std::ceil(std::abs(std::sin(rad))*currentView().canvas.w+std::abs(std::cos(rad))*currentView().canvas.h);const double x=clampVirtualCanvasAxis(center.x-w/2,viewport.x,viewport.w,w)+w/2,y=clampVirtualCanvasAxis(center.y-h/2,viewport.y,viewport.h,h)+h/2;const auto d=runtimePreferences_.index("editing.rotationIndicatorPosition.Select")==1?view::Point{double(x-center.x),double(y-center.y)}:currentView().rotation.inverse({double(x-center.x),double(y-center.y)},{0,0});currentView().canvas.x+=std::round(d.x);currentView().canvas.y+=std::round(d.y);if(updateScrollbars)layoutCanvasScrollBars();return;}
    currentView().canvas.x=clampVirtualCanvasAxis(currentView().canvas.x,viewport.x,viewport.w,currentView().canvas.w);

    currentView().canvas.y=clampVirtualCanvasAxis(currentView().canvas.y,viewport.y,viewport.h,currentView().canvas.h);if(updateScrollbars)layoutCanvasScrollBars();

  }

ui::Widget* Editor::frontWidgetAt(gfx::Point point,bool checkParentsVisibility){InteractionScope interactionScope(3,"hit-test");

    if(hasFlags(ui::HIDDEN) || (checkParentsVisibility && !isVisible()) || !bounds().contains(point))return nullptr;


    const auto& widgets=children();

    for(auto it=widgets.rbegin();it!=widgets.rend();++it){auto child=*it;
      if(child==layerLabelSeparator_&&child->isVisible()&&layerLabelHit(point))return child;

      // Widget::pick uses these same gates. Reject first, before callbacks

      // rebuild viewport/docking geometry for hidden or unrelated controls.

      if(!InteractionProfile::get().referenceHitTesting && (child->hasFlags(ui::HIDDEN) || !child->bounds().contains(point)))continue;

      if(pending_!=Pending::None && child!=modalSurface_ && !modalControl(child))continue;

      if(child==paletteSelectionOverlay_ && !paletteOutlineContains(point))continue;

      if(auto viewport=scrollViewports_.find(child);viewport!=scrollViewports_.end() && !viewport->second.contains(point))continue;

      if(auto cell=dynamic_cast<PixelButton*>(child);cell && cell->paletteViewport && !cell->paletteViewport().contains(point))continue;

      if(auto entry=dynamic_cast<PixelEntry*>(child);entry && entry->paletteViewport && !entry->paletteViewport().contains(point))continue;

      if(child->getProperty("moonsprite.document-pane-drag-overlay"))continue;
      if(child->getProperty("moonsprite.document-pane-surface"))return this;
      if(auto hit=child->pick(point,checkParentsVisibility))return hit;

    }

    return this;

  }

void Editor::focusWidgetOverlay(ui::Widget* w){

    if(!w)return;const int id=widgetColumn(w);
    // Legacy useAppCommandScope remembers the last editor surface; menu focus
    // has no surface and must not replace the instance-list command target.
    if(freeTileInstancesPanel_&&pending_==Pending::None&&(w==this||id>=0)){const bool instances=freeTileInstancesPanel_->owns(w);freeTileInstancesPanel_->rememberClipboardScope(instances);if(instances)paletteFocused_=false;}

    if(pending_!=Pending::None && pending_!=Pending::PaletteSave && modalControl(w)){dialogFocus_=++overlayClock_;raiseDockWidgets();invalidate();}

    else if(pending_==Pending::None && id>=0 && columnFloating(id)){for(int tab:docking_.groups[docking_.groupOf(id)].tabs)floatingFocus_[tab]=++overlayClock_;raiseDockWidgets();invalidate();}

  }

bool Editor::canvasOwnsPointer(gfx::Point position) const {InteractionScope interactionScope(4,"canvas-ownership");

    if(homeOpen_ || !documentOpen_ || pending_!=Pending::None || panelGesture_.id>=0 || sizeDrag_!=SizeDrag::None || panelScrollDrag_.active())return false;

    const auto capture=ui::Manager::getDefault()->getCapture();

    if(capture && capture!=this)return false;

    if(capture==this)return rotationDragging_||currentDocument().strokeActive()||bool(brushFeedback_.modifierBrushSize_)||touchInputActive(*this)||smoothDragging_||selectionDragging_||floatingDragging_||selectionPivotDragging_||navigation_.pan_.active||eyedropperGesture_.active()||navigation_.zoomDragging_||shapeDragging_||gradientDragging_||fillDragging_||currentDocument().active();

    if(!canvasViewport().contains(position) || const_cast<Editor*>(this)->frontWidgetAt(position,false)!=this)return false;

    // A menu or a separate popup window can cover the same canvas coordinates.

    if(window() && window()->isVisible() && display() && display()->nativeWindow()){

      auto& manager=*ui::Manager::getDefault();
      const auto screen=display()->nativeWindow()->pointToScreen(position);
      if(canvasCursorPopup(manager,screen))return false;
      auto picked=manager.pickFromScreenPos(screen);

      if(picked && picked!=this){
        const auto key="moonsprite.document-pane."+std::to_string(currentDocument().identity());
        if(!picked->getProperty("moonsprite.document-pane-surface")||!picked->getProperty(key)||!documentPaneBounds(std::to_string(currentDocument().identity())).contains(position))return false;
      }

    }

    return true;

  }

bool Editor::selectionPointerVisible(gfx::Point position) const {

    return !samplingPointerActive()&&currentTools().selectionTool && canvasOwnsPointer(position) && std::string(cursorAt(position))=="none";

  }

void Editor::refreshCanvasPointerFeedback() {
    if(canvasResizePreview_){
      if(auto damage=std::dynamic_pointer_cast<PaintingPointerDamage>(getProperty("moonsprite.painting-pointer-damage"));damage&&!damage->box.isEmpty()){invalidateRect(damage->box);damage->box={};}
      if(!selectionPointerDamage_.isEmpty()){invalidateRect(selectionPointerDamage_);selectionPointerDamage_={};}
      return;
    }

    auto damage=std::dynamic_pointer_cast<PaintingPointerDamage>(getProperty("moonsprite.painting-pointer-damage"));if(!damage){damage=std::make_shared<PaintingPointerDamage>();setProperty(damage);}gfx::Rect box;if(paletteMousePosition_){const auto plan=paintingPointerPlan(*paletteMousePosition_,cursorAt(*paletteMousePosition_));if(plan.visible&&!plan.native){box={int(std::floor(plan.target.x))-2,int(std::floor(plan.target.y))-2,int(std::ceil(plan.target.w))+4,int(std::ceil(plan.target.h))+4};box&=canvasViewport();}}if(box!=damage->box){if(!damage->box.isEmpty())invalidateRect(damage->box);if(!box.isEmpty())invalidateRect(box);damage->box=box;}

    gfx::Rect next;

    if(paletteMousePosition_ && !samplingPointerActive()&&currentTools().selectionTool && canvasOwnsPointer(*paletteMousePosition_)){

      if(currentTools().selectionKind==5 && !spaceHeld_ && !currentTools().handTool && !currentTools().eyedropperTool && !eyedropperHeld_ && !eyedropperGesture_.active())next=canvasViewport();

      else if(selectionPointerVisible(*paletteMousePosition_)){

        const auto p=canvasPoint(*paletteMousePosition_);const double scale=canvasScale();

        const int x=int(std::round(currentView().canvas.x+p.x*scale)),y=int(std::round(currentView().canvas.y+p.y*scale));

        next=gfx::Rect(x-7,y-7,std::max(2,int(std::round(currentView().canvas.x+(p.x+1)*scale))-x)+14,std::max(2,int(std::round(currentView().canvas.y+(p.y+1)*scale))-y)+14);
        if(currentView().rotation.active()){double l=1e20,t=1e20,r=-1e20,b=-1e20;for(auto q:{next.origin(),gfx::Point(next.x2(),next.y),gfx::Point(next.x,next.y2()),gfx::Point(next.x2(),next.y2())}){const auto at=currentView().rotation.forward({double(q.x),double(q.y)},canvasRotationPivot());l=std::min(l,at.x);t=std::min(t,at.y);r=std::max(r,at.x);b=std::max(b,at.y);}next={int(std::floor(l))-2,int(std::floor(t))-2,int(std::ceil(r-l))+4,int(std::ceil(b-t))+4};}next&=canvasViewport();

      }

    }

    if(next!=selectionPointerDamage_){

      const auto previous=selectionPointerDamage_;selectionPointerDamage_=next;

      if(!previous.isEmpty())invalidateRect(previous);

      if(!next.isEmpty())invalidateRect(next);

    }else if(currentTools().selectionKind==5 && !next.isEmpty())invalidateRect(next);

  }

gfx::Rect Editor::brushPreviewDamage(std::optional<gfx::Point> position) {
    if(canvasResizePreview_)return {};
    if(samplingPointerActive()||rotationDragging_||currentTools().rotateTool)return {};

    if(position&&tileRepeatIdentity_==currentDocument().identity()&&currentView().tileRepeat!=repeat::Mode::Off)return canvasViewport();
    if(!position || homeOpen_ || !documentOpen_ || !(ordinaryBrushTool() || currentTools().smoothTool || currentTools().liquifyTool || currentTools().airbrushTool || (currentTools().selectionTool&&currentTools().selectionKind==5) || (currentTools().shapeTool && currentTools().shapeKind==ShapeKind::Line)) ||

       !canvasViewport().contains(*position))return {};

    // Paint previews cover a whole source or a transformed instance, independent
    // of the brush size. Include both old/new footprints when the pointer moves.
    if(currentDocument().layer().kind=="free-tile"&&currentDocument().freeTilePaintMode())return canvasViewport();

    // Connected lines and symmetry can cover disjoint parts of the document.

    // Keep their existing conservative redraw until all copies are bounded.

    const bool accumulated=currentTools().smoothTool&&smoothDragging_;
    if(!currentTools().smoothTool&&(brushFeedback_.brushPreviewShift_||symmetryHas(currentDocument().symmetryAxes)))return canvasViewport();
    // The smooth preview patch has a stable origin independent of dirty clips.
    // Keep the prior full-view path available for pixel/performance comparison.
    if(!accumulated&&currentView().rotation.active()&&(std::uint64_t(bounds().w)*bounds().h>4ull*1024*1024||std::getenv("MOONSPRITE_ROTATED_PREVIEW_FULL_DAMAGE_REFERENCE")||std::getenv("MOONSPRITE_ROTATED_PREVIEW_NEAREST_REFERENCE")))return canvasViewport();

    // Active strokes already collect several content/preview rectangles per
    // input batch. One merged repaint avoids repeatedly submitting that scene.
    if(currentView().rotation.active()&&currentDocument().active()&&std::getenv("MOONSPRITE_ROTATION_LOCAL_REFERENCE"))return canvasViewport();
    if(currentView().rotation.active()){
      auto cache=std::dynamic_pointer_cast<RotationPresentation>(getProperty("moonsprite.rotation-presentation"));
      if(!cache){cache=std::make_shared<RotationPresentation>();setProperty(cache);}
      cache->requested=true;
      // Warm the stable presentation with one full repaint after any view or
      // artwork change; subsequent pointer samples damage only their footprint.
      if(!cache->matches(currentDocument(),currentView().canvas,canvasViewport(),canvasRotationMatrix().skMatrix()))return canvasViewport();
    }
    auto p=currentTools().smoothTool?canvasPoint(*position):isoSnapBrush(*position);
    const auto brush=currentTools().smoothTool?currentTools().smoothBrush:currentTools().brushProfiles[currentTools().eraser?1:0];
    const double previewAngle=currentTools().smoothTool?currentTools().smoothAngle:currentTools().pencilImageBrushAngle;

    int width=currentTools().liquifyTool?currentTools().liquifyOptions.radius*2+1:brush.size,height=width;

    if(currentTools().pencilImageBrush&&!currentTools().smoothTool&&!currentTools().liquifyTool&&!(currentTools().selectionTool&&currentTools().selectionKind==5)){

      const auto geometry=imageBrushGeometry(*currentTools().pencilImageBrush,brush.size,previewAngle);
      width=geometry.width;
      height=geometry.height;

    }

    if(currentTools().airbrushTool){
      width=height=2*std::max(currentTools().airbrushSettings.scatterRadius,currentTools().airbrushSettings.particleRadius)+3;
      const auto raw=canvasPoint(*position);
      const auto scatter=gridSnapPoint(raw);
      p=raw;width+=2*std::abs(scatter.x-raw.x);height+=2*std::abs(scatter.y-raw.y);
    }else if(currentTools().liquifyTool){
      const int radius=currentTools().liquifyOptions.radius;
      p=gridSnapPoint(canvasPoint(*position),radius,radius);
      width=height=2*radius+1;
    }else if(currentTools().smoothTool||!currentTools().pencilImageBrush)
      width=height=basicBrushExtent(brush,previewAngle);

    const double scale=canvasScale();
    // Oversized previews use the original direct painter rather than a patch.
    // Keep their full-view invalidation, including its rotated clip semantics.
    const bool imagePreview=ordinaryBrushTool()&&bool(currentTools().pencilImageBrush);
    const double patchRadius=(std::max(width,height)+4)*scale*
      (imagePreview&&!std::getenv("MOONSPRITE_BRUSH_PATCH_REFERENCE")?.5:2.);
    if(!accumulated&&currentView().rotation.active()&&std::pow(2*std::ceil(patchRadius)+17,2)>4.*1024*1024)return canvasViewport();

    const int x=int(std::round(currentView().canvas.x+(p.x-width/2)*scale)),y=int(std::round(currentView().canvas.y+(p.y-height/2)*scale));

    const int right=int(std::round(currentView().canvas.x+(p.x-width/2+width)*scale)),bottom=int(std::round(currentView().canvas.y+(p.y-height/2+height)*scale));

    // Subpixel zoom still renders a pixel with a minimum one-device-pixel box.

    const int halo=2+(runtimePreferences_.index("cursor.brushEdgeThickness.Number")+1)/2;
    gfx::Rect damage(x-halo,y-halo,std::max(1,right-x)+2*halo,std::max(1,bottom-y)+2*halo);
    if(currentView().rotation.active()){double l=1e20,t=1e20,r=-1e20,b=-1e20;for(const auto q:{gfx::Point(damage.x,damage.y),gfx::Point(damage.x2(),damage.y),gfx::Point(damage.x,damage.y2()),gfx::Point(damage.x2(),damage.y2())}){const auto p=currentView().rotation.forward({double(q.x),double(q.y)},canvasRotationPivot());l=std::min(l,p.x);t=std::min(t,p.y);r=std::max(r,p.x);b=std::max(b,p.y);}damage={int(std::floor(l))-2,int(std::floor(t))-2,int(std::ceil(r-l))+5,int(std::ceil(b-t))+5};}
    return damage&canvasViewport();

  }

void Editor::updatePaletteMouse(std::optional<gfx::Point> position) {InteractionScope interactionScope(5,"pointer");

    struct HoverBatch final:ui::Property{bool delivering=false,queued=false;HoverBatch():ui::Property("moonsprite.brush-hover-batch"){};};
    auto hover=std::dynamic_pointer_cast<HoverBatch>(getProperty("moonsprite.brush-hover-batch"));
    if(!hover){hover=std::make_shared<HoverBatch>();setProperty(hover);}
    const bool plainHover=!hover->delivering&&!std::getenv("MOONSPRITE_BRUSH_HOVER_BATCH_REFERENCE")&&
      position&&paletteMousePosition_&&documentOpen_&&!homeOpen_&&pending_==Pending::None&&!hasCapture()&&
      !currentDocument().active()&&(ordinaryBrushTool()||currentTools().smoothTool)&&!spaceHeld_&&!samplingPointerActive()&&
      !navigation_.pan_.active&&!navigation_.zoomDragging_&&!rotationDragging_&&!panelGesture_.moved&&
      !projectTabDragging_&&!documentPaneResize_&&canvasOwnsPointer(*position)&&canvasOwnsPointer(*paletteMousePosition_);
    if(plainHover){
      hover->queued=true;
      if(!hasProperty("moonsprite.brush-hover-pending"))setProperty(std::make_shared<ui::Property>("moonsprite.brush-hover-pending"));
      NativePointerFrame::queue(*this,[this,position,hover]{removeProperty("moonsprite.brush-hover-pending");hover->queued=false;hover->delivering=true;
        struct Reset{bool& value;~Reset(){value=false;}} reset{hover->delivering};updatePaletteMouse(position);
      });return;
    }
    // A boundary crossing/leave must restore the last shown brush before the
    // next owner paints. Captured strokes never enter this hover-only queue.
    if(!hover->delivering&&hover->queued&&!navigation_.pan_.active&&!hasCapture())NativePointerFrame::flush(*this);

    const auto previous=paletteMousePosition_;

    if(previous==position)return;
    paletteMousePosition_=position;
    // Capture owns the pointer while panning. Palette, timeline and brush hit
    // tests cannot affect this gesture; its final repaint restores feedback.
    // Keep the coordinate readout live without repeating those hidden queries.
    if(navigation_.pan_.active)return; // applyPan updates the readout once with the final pointer in this batch.
    if(projectTabDragging_||documentPaneResize_||getProperty("moonsprite.pane-header-drag")||getProperty("moonsprite.pane-middle-pan"))return;

    if(documentOpen_&&!homeOpen_&&hasCapture()&&(smoothDragging_||(currentDocument().strokeActive()&&ordinaryBrushTool()))){
      refreshCanvasPointerFeedback();invalidateRect(statusBounds());
      invalidateBrushFootprints(*this,brushPreviewDamage(previous),brushPreviewDamage(position));
      return;
    }
    updateDocumentPaneHeaderHover();refreshCanvasPointerFeedback();
    const auto oldLoop=previous?loopTrackHit(*previous).id:std::string{},newLoop=position?loopTrackHit(*position).id:std::string{};
    if(oldLoop!=newLoop){invalidateTimelineGrid();}

    if(freeTileInstancesPanel_)freeTileInstancesPanel_->updatePointer(position);
    if(documentOpen_&&!homeOpen_&&((previous&&canvasViewport().contains(*previous))||(position&&canvasViewport().contains(*position))))invalidateRect(statusBounds());

    if((previous && layerLabelHit(*previous)) || (position && layerLabelHit(*position)))invalidateTimelineGrid();

    // The retained canvas cache repairs only the old/new preview footprints.

    // Queue both regions separately so a large pointer jump does not dirty the gap.

    if(!navigation_.pan_.active)invalidateBrushFootprints(*this,brushPreviewDamage(previous),brushPreviewDamage(position));

    if(layersPanelOpen_) {

      // Filtered display-relative pointer updates also cover the part of the

      // frame lying outside hit widgets, and movements inside a single widget.

      const auto l=columnLayout(uiLogical(bounds()),2);

      constexpr int inset=PanelChromeLayout::rim+PanelChromeLayout::gap;
      auto grid=uiPhysical(gfx::Rect(l.workX+inset,l.layerTop+timelineHeaderOffset(),std::max(0,l.workW-2*inset),l.bottom-l.layerTop-timelineHeaderOffset()-inset));grid.offset(bounds().x,bounds().y);

      auto hoverArea=grid;hoverArea.enlarge(4*uiScale);

      if((previous && hoverArea.contains(*previous)) || (position && hoverArea.contains(*position))){

      const auto outlines=timelineOutlines();

      const bool changed=std::any_of(outlines.begin(),outlines.end(),[&](const auto& outline){

        auto material=skin_.selectionMaterialBounds(uiPhysical(outline.border).offset(outline.offset));material.offset(bounds().x,bounds().y);

        return (previous && skin_.selectionContains(material,*previous)) != (position && skin_.selectionContains(material,*position));

      });

      auto hoverSlot=[&](const std::optional<gfx::Point>& point){

        if(!point || !grid.contains(*point))return gfx::Point(-1,-1);

        const auto viewport=timelineFrameViewport();

        const int x=point->x<viewport.x?int((point->x-grid.x)/(12*uiScale)):

          7+int((point->x-viewport.x+currentView().frameRemainder)/(12*uiScale));

        const int y=point->y<viewport.y?-1:int((point->y-viewport.y+currentView().layerRemainder)/(12*uiScale));

        return gfx::Point(x,y);

      };

      if(changed || hoverSlot(previous)!=hoverSlot(position))invalidateTimelineGrid();

      }

    }

    if(paletteSelectionOverlay_ && paletteSelectionOverlay_->isVisible() &&

       bool(previous && paletteOutlineContains(*previous))!=bool(position && paletteOutlineContains(*position)))paletteSelectionOverlay_->invalidate();

    for(auto swatch:swatches_) if(swatch->active && swatch->isVisible() &&

       bool(previous && swatch->bounds().contains(*previous))!=bool(position && swatch->bounds().contains(*position)))swatch->invalidate();

  }

const char* Editor::selectionTransformCursor(const std::string& hit,const SelectionTransform& target,gfx::Point position) const {

    if(hit.rfind("rotate-",0)==0) {

      // legacy useCanvasCursor: hover follows the displayed corner; rotation

      // capture follows the pointer about the displayed center (six directions).

      const auto center=transformPoint(target,.5,.5);

      const auto point=floatingDragging_?transformCanvasPoint(position):transformPoint(target,hit=="rotate-ne" || hit=="rotate-se"?1:0,hit=="rotate-sw" || hit=="rotate-se"?1:0);

      const double dx=point.x-center.x,dy=point.y-center.y;

      if(std::abs(dy)>0 && std::abs(dx)<=std::abs(dy)*(std::sqrt(2.0)-1))return dy<0?"selection-rotate-n":"selection-rotate-s";

      return dy<0?(dx<0?"selection-rotate-nw":"selection-rotate-ne"):(dx<0?"selection-rotate-sw":"selection-rotate-se");

    }

    if(hit.rfind("shear-",0)==0){const bool horizontal=hit=="shear-n" || hit=="shear-s";const auto a=transformPoint(target,0,0),b=transformPoint(target,horizontal?1:0,horizontal?0:1);const int bucket=(int(std::floor(std::atan2(b.y-a.y,b.x-a.x)*180/3.141592653589793/45+.5))%4+4)%4;return bucket==0?"selection-shear-horizontal":bucket==1?"selection-shear-nwse":bucket==2?"selection-shear-vertical":"selection-shear-nesw";}

    double direction=hit=="n" || hit=="s"?90:hit=="nw" || hit=="se"?45:hit=="ne" || hit=="sw"?-45:0;

    direction+=target.angle;

    if(hit.size()==2 && (target.flipHorizontal || target.flipVertical)) {

      // Legacy flipped corners derive their direction from opposite controls.

      const auto a=transformPoint(target,hit=="ne" || hit=="se"?1:0,hit=="sw" || hit=="se"?1:0);

      const auto b=transformPoint(target,hit=="ne" || hit=="se"?0:1,hit=="sw" || hit=="se"?0:1);

      direction=std::atan2(a.y-b.y,a.x-b.x)*180/3.141592653589793;

    }

    const int bucket=(int(std::floor(direction/45+.5))%4+4)%4;

    return bucket==0?"ew-resize":bucket==1?"nwse-resize":bucket==2?"ns-resize":"nesw-resize";

  }

const char* Editor::selectionCursorAt(gfx::Point position) const {

    const bool freeSelection=currentDocument().activeMaskId().empty()&&currentDocument().layer().kind=="free-tile";
    if(freeSelection&&!freeTileSelectionTargetBounds(currentDocument()))return "unavailable";
    if(selectionPivotDragging_)return "move";

    if(floatingDragging_ && transformHandle_.empty())return selectionCopyDrag_?"copy":"move";

    if(selectionBoxDragging_)return "selection-move";

    if(selectionDragging_ && currentTools().selectionKind!=5)return runtimePreferences_.flag("cursor.selectionCrosshair")?"crosshair":"none";

    if(selectionDragging_ && currentTools().selectionKind==5)return legacyPaintCursor(ink_&255,(ink_>>8)&255,(ink_>>16)&255);

    if(!floatingDragging_ && !selectionShift_ && !selectionCtrl_ && selectionPivotHit(position))return "default";

    const auto hit=selectionShift_ && !floatingDragging_?std::string{}:transformHandle_.empty()?transformHit(position):transformHandle_;

    if(!hit.empty())if(auto target=selectionTransformTarget())return selectionTransformCursor(hit,*target,position);

    const int inside=selectionHit(position);

    if(!selectionShift_ && (inside==1 || (inside==2 && (currentTools().selectionMode<2 || selectionCtrl_))))

      return selectionCtrl_?"copy":inside==1?"selection-move":"move";

    if(currentTools().selectionTool && currentTools().selectionKind==5) {

      const auto p=canvasPoint(position);

      if(p.x>=0 && p.y>=0 && p.x<currentDocument().width() && p.y<currentDocument().height() && !(currentDocument().rasterToolsAvailable()||currentDocument().maskBrushAvailable()||freeSelection))return "unavailable";

      return legacyPaintCursor(ink_&255,(ink_>>8)&255,(ink_>>16)&255);

    }

    const auto p=canvasPoint(position);

    const bool insideCanvas=p.x>=0 && p.y>=0 && p.x<currentDocument().width() && p.y<currentDocument().height();

    if(insideCanvas && !(currentDocument().rasterToolsAvailable()||currentDocument().maskBrushAvailable()||freeSelection))return "unavailable";

    return runtimePreferences_.flag("cursor.selectionCrosshair")?"crosshair":preferredLocalCursors()?"system-crosshair":"none";

  }

const char* Editor::cursorAt(gfx::Point position) const {InteractionScope interactionScope(6,"cursor");
 auto* batch=PaintCursorQueries::current();const auto identity=documentOpen_&&activeDocument_?currentDocument().identity():0;
 if(batch&&batch->owner==this)for(const auto& entry:batch->entries)if(entry.value&&entry.identity==identity&&entry.point==position)return entry.value;
 const auto evaluate=[&]() -> const char* {
 if(hasCapture()&&(navigation_.pan_.active||getProperty("moonsprite.pane-middle-pan")))return "grabbing";
 if(hasCapture()&&documentPaneResize_)return documentPaneResize_->orientation==workspace::panes::Orientation::Horizontal?"ew-resize":"ns-resize";
 if(!hasCapture()&&pending_==Pending::None&&!homeOpen_&&!advancedActive()&&const_cast<Editor*>(this)->frontWidgetAt(position,false)==this){
  bool covered=false;for(const auto& pane:documentPanes_.floating)if(gfx::Rect(int(pane.initial.left),int(pane.initial.top),int(pane.initial.width),int(pane.initial.height)).contains(position)){covered=true;break;}
  if(!covered)for(const auto& bar:documentPaneRegions().dividers)if(workspace::panes::inside({double(position.x),double(position.y)},bar.bounds))
   return bar.node->orientation==workspace::panes::Orientation::Horizontal?"ew-resize":"ns-resize";
 }

 if(hasCapture()&&documentOpen_&&!homeOpen_&&pending_==Pending::None&&currentDocument().strokeActive()&&ordinaryBrushTool()&&!samplingPointerActive())return legacyPaintCursor(ink_&255,(ink_>>8)&255,(ink_>>16)&255);
 if(!documentPaneViewport_&&!advancedActive()&&!homeOpen_&&pending_==Pending::None&&documentOpen_&&
    !ui::Manager::getDefault()->getCapture()&&(documentPanes_.visible()||!documentPanes_.floating.empty())){
  auto& editor=*const_cast<Editor*>(this);
  const auto id=documentPaneAt(position);
  if(!id.empty()&&id!=std::to_string(currentDocument().identity())&&editor.frontWidgetAt(position,false)==this){
   for(const auto& session:projects_)if(std::to_string(session->value->identity())==id){
    struct Restore {
     Editor& editor;std::shared_ptr<ProjectSession> session;std::shared_ptr<Document> document;std::uint64_t repeat;
     ~Restore(){editor.activeSession_=session;editor.activeDocument_=document;editor.tileRepeatIdentity_=repeat;editor.documentPaneViewport_.reset();}
    } restore{editor,activeSession_,activeDocument_,tileRepeatIdentity_};
    editor.activeSession_=session;editor.activeDocument_=session->value;editor.tileRepeatIdentity_=session->value->identity();
    editor.documentPaneViewport_=documentPaneBounds(id);
    const auto cursor=cursorAt(position);
    return std::string_view(cursor)=="none"?"system-crosshair":cursor;
   }
  }
 }
 // Property dropdowns own hover independently of the canvas cursor.
 if(!hasCapture())for(auto child:children())if(auto drop=dynamic_cast<PixelDropdown*>(child);drop&&drop->isVisible()&&drop->bounds().contains(position)){auto clip=scrollViewports_.find(child);if(clip==scrollViewports_.end()||clip->second.contains(position))return "default";}
 if(!ui::Manager::getDefault()->getCapture()&&nativeActionOwnsPoint(const_cast<Editor*>(this)->frontWidgetAt(position,false),position))return "default";
 if(timelineGesture_.kind&&timelineGesture_.canMove)return "move";
 if(loopTrackDrag_)return "ew-resize";
 if(const auto loop=loopTrackHit(position);!loop.id.empty())return loop.edge?"ew-resize":"default";

 if(referencePanel_&&referencePanel_->isVisible()&&referencePanel_->actionAt(position))return "default";
 if(auto grip=toolRailGrip(*this);grip&&(grip->dragging()||(grip->isVisible()&&grip->isEnabled()&&grip->bounds().contains(position))))return "swatch-edge";
    auto crosshair=[&]()->const char*{Pixel color;if(runtimePreferences_.index("cursor.cursorColorMode.Select")==1&&parsePaletteHex(runtimePreferences_.get("cursor.cursorColor.Color"),color))return legacyCustomCrosshairId(color);return "crosshair";};
    auto creationCursor=[&](bool creating=false)->const char*{return runtimePreferences_.flag("cursor.selectionCrosshair")?crosshair():sliceTool()?"system-crosshair":creating?"none":preferredLocalCursors()?"system-crosshair":"none";};
    const auto textResizeCursor=[&](const std::string& hit){
      if(hit.empty()||hit=="inside")return "move";
      const auto direction=currentView().rotation.forward({hit.find('w')!=std::string::npos?-1.:hit.find('e')!=std::string::npos?1.:0.,hit.find('n')!=std::string::npos?-1.:hit.find('s')!=std::string::npos?1.:0.},{0,0});
      const int bucket=(int(std::floor(std::atan2(direction.y,direction.x)*180/3.141592653589793/45+.5))%4+4)%4;
      return bucket==0?"ew-resize":bucket==1?"nwse-resize":bucket==2?"ns-resize":"nesw-resize";
    };
    const auto samplingInside=[&]{return canvasViewport().contains(position)&&canvasOwnsPointer(position);};
    if(globalColorDragActive())return "eyedropper";
    if((nativeCanvasColorCursor(*this)||referenceSamplingCursor_)&&samplingInside())return "eyedropper";
    if(pending_==Pending::SheetImport&&importSheetPreview_&&importSheetPreview_->isVisible()){const auto capture=ui::Manager::getDefault()->getCapture();if(capture==importSheetPreview_||(!capture&&importSheetPreview_->bounds().contains(position)))return "crosshair";}

    if(canvasResizePreview_&&canvasResizeIdentity_==currentDocument().identity()&&canvasResizeRevision_==currentDocument().revision()&&canvasViewport().contains(position)){
      const auto v=*canvasResizePreview_;const auto p=currentView().rotation.inverse({double(position.x),double(position.y)},canvasRotationPivot());const double z=canvasScale();auto coord=[](double n){return std::clamp(std::floor(n+.5),-10000000.,10000000.);};
      const double l=coord(currentView().canvas.x-double(v[2])*z),t=coord(currentView().canvas.y-double(v[3])*z),r=std::max(l+1,coord(currentView().canvas.x+(double(v[0])-v[2])*z)),b=std::max(t+1,coord(currentView().canvas.y+(double(v[1])-v[3])*z));
      const int hit=canvasResizePreviewHit(p.x,p.y,l,t,r,b,8.*uiScale);
      if(hit==5)return textResizeCursor("nw");if(hit==6)return textResizeCursor("ne");if(hit==9)return textResizeCursor("sw");if(hit==10)return textResizeCursor("se");
      if(hit&4&&hit>0)return textResizeCursor("n");if(hit&8&&hit>0)return textResizeCursor("s");if(hit&1&&hit>0)return textResizeCursor("w");if(hit&2&&hit>0)return textResizeCursor("e");
      return "move";
    }
    for(auto child:children())if(auto bar=dynamic_cast<QuickCommandBar*>(child);bar&&bar->isVisible()&&(bar->bounds().contains(position)||bar->ownsCapture()))return bar->cursorAt(position);
    if(paletteGrowth_ || (pending_==Pending::None&&paletteGrowthHandle_&&paletteGrowthHandle_->isVisible()&&paletteGrowthHandle_->bounds().contains(position)))return "ew-resize";
    if(pending_==Pending::None&&documentOpen_){
      if(paletteGesture_&&paletteGesture_->moving)return "move";
      if(columnShown(0)&&paletteViewportBounds().contains(position)&&(topFloatingColumnAt(position)<0||topFloatingColumnAt(position)==0)){
        if(paletteOutlineContains(position))return "move";
        for(auto swatch:swatches_)if(swatch->isVisible()&&swatch->active){const auto box=swatch->paletteColorBounds();auto inside=box;inside.shrink(uiScale);if(swatch->paletteSelectionContains(position)||(box.contains(position)&&!inside.contains(position)))return "move";}
      }
    }
    if(const auto capture=ui::Manager::getDefault()->getCapture();capture && capture!=this){

      if(previewPanel_ && previewPanel_->hasCapture())return previewPanel_->cursorAt(position);

      return "default";

    }

    if(pending_!=Pending::None){
      if(hasCapture() && sizeDrag_==SizeDrag::Modal)return panelResizeCursor(sizeDragEdges_);
      if(hasCapture() && sizeDrag_==SizeDrag::ModalMove)return "move";
      const auto handle=sizeHandleAt(position);
      if(handle==SizeDrag::Modal)return panelResizeCursor(panelResizeEdges(dialogDisplayBounds(),position));
      return handle==SizeDrag::ModalMove?"move":"default";
    }
    for(bool pinned:{true,false})for(auto it=documentPanes_.floating.rbegin();it!=documentPanes_.floating.rend();++it)if(it->pinned==pinned){
      const auto& r=it->initial;const gfx::Rect frame(int(r.left),int(r.top),int(r.width),int(r.height));
      if(!frame.contains(position))continue;
      if(const_cast<Editor*>(this)->frontWidgetAt(position,false)!=this)break;
      if(const int edges=panelResizeEdges(frame,position))return panelResizeCursor(edges);
      if(position.y<frame.y+FloatingColumnChrome::headerHeight*uiScale)return "move";
      break;
    }
    if(sliceDrag_)return sliceDrag_==3?textResizeCursor(sliceHandle_):sliceDrag_==2?(sliceCopy_?"copy":"move"):creationCursor(true);
    if(textTransforming_)return textResizeCursor(textHandle_);
    if(textCreating_)return "text";

    if(panelScrollDrag_.active())return "grabbing";

    if(panelScrollSpace_ && pending_==Pending::None)for(const auto& region:scrollDragRegions_)if(region.bounds().contains(position)){const auto maximum=region.target.maximum();if(maximum.x>0 || maximum.y>0)return "grab";}

    if(timelineGesture_.kind&&timelineGesture_.canMove)return "move";
    if(documentOpen_&&columnShown(2)&&(topFloatingColumnAt(position)<0||topFloatingColumnAt(position)==2)&&(timelineBorderHit(position)||timelineCellEdgeHit(position)))return "move";

    if(layerLabelWidth_.dragging || layerLabelHit(position))return "ew-resize";

    if(loopTrackDrag_ || loopTrackHit(position).edge)return "ew-resize";

    if(panelGesture_.id>=0){const int edges=panelGesture_.edges;return edges?panelResizeHitCursor(edges):"move";}

    if(pending_==Pending::None)for(auto close:columnClose_)if(close && close->isVisible() && close->bounds().contains(position))return "default";

    if(pending_==Pending::None)for(auto child:children())if(auto button=dynamic_cast<PixelButton*>(child);button&&button->isVisible()&&button->bounds().contains(position)&&widgetColumn(button)>=0&&!button->labelOnly&&!button->tab)return "default";
    if(previewPanel_&&previewPanel_->isVisible()&&previewPanel_->bounds().contains(position)&&(topFloatingColumnAt(position)<0||topFloatingColumnAt(position)==3))return previewPanel_->cursorAt(position);
    if(const auto resize=panelResizeAt(position);resize.edges)return panelResizeHitCursor(resize.edges);


    if(docking_.custom && pending_==Pending::None){const int id=topFloatingColumnAt(position);if(id>=0){auto r=columnGeometry(uiLogical(bounds())).panel[id];const auto box=uiPhysical(gfx::Rect(r.x,r.y,r.w,r.h)).offset(bounds().origin());return position.y<box.y+ColumnChrome::headerHeight*uiScale?"move":"default";}}

    if(docking_.custom && pending_==Pending::None){const auto geometry=columnGeometry(uiLogical(clientBounds()));for(int id=0;id<panels::columnCount;++id)if(geometry.shown[id]){const auto r=geometry.panel[id];const auto box=toDisplay(gfx::Rect(r.x,r.y,r.w,r.h));if(box.contains(position) && position.y<box.y+ColumnChrome::headerHeight*uiScale)return "move";}}

    // Captured canvas gestures own the pointer across all sibling UI regions.

    // This is the native equivalent of legacy canvas pointer capture.

    if(const auto cursor=CanvasReferenceController::cursor(*this,position))return cursor;
    if(navigation_.zoomDragging_)return "zoom";

    if(navigation_.pan_.active||touchNavigationActive(*this))return "grabbing";

    if(drawingAnchorDragging_)return "move";
    if(symmetryDragging_)return "move";

    if(eyedropperGesture_.active())return samplingInside()?"eyedropper":"default";

    if(selectionDragging_ || floatingDragging_ || selectionPivotDragging_)return selectionCursorAt(position);

    if(brushFeedback_.modifierBrushSize_)return legacyPaintCursor(ink_&255,(ink_>>8)&255,(ink_>>16)&255);

    if(moveDragging_||currentDocument().freeTileInstanceMoving())return "move";
    if(samplingPointerActive()&&!currentDocument().active()&&!spaceHeld_&&!brushFeedback_.modifierBrushSize_&&samplingInside())return "eyedropper";
    if(shapeDragging_ || gradientDragging_)return crosshair();

    if(pending_==Pending::None && (fillDragging_ || (currentDocument().active() && !currentDocument().floating())))return legacyPaintCursor(ink_&255,(ink_>>8)&255,(ink_>>16)&255);

    if(homeButton_ && homeButton_->isEnabled() && homeButton_->bounds().contains(position))return "progress";

    if(homeOpen_)return "default";

    if(!documentOpen_)return "default";

    if(pending_==Pending::None && sizeDrag_==SizeDrag::None && previewPanel_ && previewPanel_->isVisible() && (previewPanel_->hasCapture() || previewPanel_->bounds().contains(position)))return previewPanel_->cursorAt(position);

    const auto handle=sizeDrag_==SizeDrag::None?sizeHandleAt(position):sizeDrag_;

    if(handle==SizeDrag::Modal)return panelResizeCursor(sizeDrag_==SizeDrag::None?panelResizeEdges(dialogDisplayBounds(),position):sizeDragEdges_);

    if(handle==SizeDrag::ModalMove)return "move";

    if(handle==SizeDrag::DockWidth)return "ew-resize";

    if(handle==SizeDrag::ColorSplit || handle==SizeDrag::Timeline)return "ns-resize";



    if(currentTools().rotateTool&&!samplingPointerActive()&&canvasViewport().contains(position))return "rotate";
    if(replaceSampling_>=0 && samplingInside())return "eyedropper";if(pending_!=Pending::None) return "default";

    if(navigation_.pan_.active||touchNavigationActive(*this)) return "grabbing";

    // A captured drawing gesture owns the cursor for its entire lifetime.

    // Resolve this before hover-only symmetry/axis and sampling checks, which

    // otherwise caused a one-frame cursor jump when the pointer crossed an

    // axis or left the canvas.

    if(brushFeedback_.modifierBrushSize_)return legacyPaintCursor(ink_&255,(ink_>>8)&255,(ink_>>16)&255);

    if(moveDragging_)return "move";
    if(samplingPointerActive()&&!currentDocument().active()&&!spaceHeld_&&!brushFeedback_.modifierBrushSize_&&samplingInside())return "eyedropper";
    if(shapeDragging_ || gradientDragging_)return crosshair();

    if(fillDragging_)return legacyPaintCursor(ink_&255,(ink_>>8)&255,(ink_>>16)&255);

    if(!canvasOwnsPointer(position))return "default";
    if(samplingPointerActive()&&!currentDocument().active()&&!spaceHeld_&&!brushFeedback_.modifierBrushSize_&&samplingInside())return "eyedropper";

    if(samplingPointerActive()&&!spaceHeld_)return "default";

    // useCanvasCursor: text Alt-copy and configured temporary move precede
    // sampling and ordinary text-box hover. Captured gestures were handled above.
    if(currentTools().textTool&&!currentDocument().active()&&!spaceHeld_&&!currentTools().handTool&&canvasViewport().contains(position)&&!shortcutInputBlocked()){
      auto held=moveHeldKeys_;
      if(brushFeedback_.modifierAlt_)held.insert("Alt");
      if(brushFeedback_.modifierCtrl_&&!held.count("Win"))held.insert("Ctrl");
      if(selectionShift_)held.insert("Shift");
      const auto point=canvasPoint(position);
      if(held.count("Alt")&&!textLayerAtPoint(currentDocument(),point).empty())return "copy";
      if(shortcuts::quickToolMatch(shortcutBindings_,held,[this](const std::string& id){return shortcutSupported(id);})=="tool.move.quick"){
        const bool inside=point.x>=0&&point.y>=0&&point.x<currentDocument().width()&&point.y<currentDocument().height();
        auto selected=currentDocument().selectedLayerIdsWithGroups();if(selected.empty())selected.push_back(currentDocument().layer().id);
        const bool movable=std::any_of(selected.begin(),selected.end(),[this](const auto& id){const auto& layer=currentDocument().timeline().state().layers[currentDocument().timeline().layerIndex(id)];return currentDocument().layerEffectivelyVisible(layer)&&!currentDocument().layerEffectivelyLocked(layer);});
        return !inside||movable?"move":"unavailable";
      }
    }

    if(symmetryDragging_ || (!currentDocument().active() && !spaceHeld_ && !currentTools().handTool && !currentTools().zoomTool && !currentTools().eyedropperTool && !eyedropperHeld_ && symmetryHit(position)))return "move";

    if(sliceTool()&&sliceAlt_)return "copy";
    if(eyedropperGesture_.active() || ((currentTools().eyedropperTool || eyedropperHeld_) && canvasViewport().contains(position) && !currentDocument().active() && !spaceHeld_))return "eyedropper";

    // Selection and transform captures keep their semantic cursor even when

    // the pointer briefly leaves the canvas, matching the legacy pointer

    // capture path.

    if((selectionDragging_ || floatingDragging_ || selectionPivotDragging_) && (currentTools().selectionTool || currentDocument().floating()))

      return selectionCursorAt(position);

    if(!canvasViewport().contains(position)) return "default";

    if(!currentDocument().active() && (spaceHeld_ || currentTools().handTool)) return "grab";

    if(currentTools().zoomTool && !spaceHeld_ && !eyedropperHeld_)return "zoom";

    if(currentTools().selectionTool && !selectionShift_ && !selectionCtrl_ && selectionPivotHit(position))return "default";

    if(sliceTool()){if(currentDocument().selectedSliceIds().size()==1&&!selectionShift_&&!sliceAlt_){const auto it=std::find_if(currentDocument().slices().begin(),currentDocument().slices().end(),[&](const auto& value){return value.id==currentDocument().selectedSliceId();});if(it!=currentDocument().slices().end()){const auto handle=sliceHandleAt(position,it->rect);if(!handle.empty())return textResizeCursor(handle);}}auto p=canvasPoint(position);if(tileRepeatIdentity_==currentDocument().identity()&&currentView().tileRepeat!=repeat::Mode::Off){const auto mapped=repeat::map({double(p.x),double(p.y)},currentDocument().width(),currentDocument().height(),currentView().tileRepeat);if(!mapped)return creationCursor();p={int(mapped->local.x),int(mapped->local.y)};}if(sliceAtPoint(currentDocument().slices(),p.x,p.y))return "move";return creationCursor();}
    if(currentTools().moveTool)return "move";
    if(currentTools().selectionTool || currentDocument().floating())return selectionCursorAt(position);

    auto point=canvasPoint(position);

    if(ordinaryBrushTool()&&tileRepeatIdentity_==currentDocument().identity()&&currentView().tileRepeat!=repeat::Mode::Off){const auto mapped=repeat::map({double(point.x),double(point.y)},currentDocument().width(),currentDocument().height(),currentView().tileRepeat);if(mapped)point={int(mapped->local.x),int(mapped->local.y)};}
    const bool inDocument=point.x>=0 && point.y>=0 && point.x<currentDocument().width() && point.y<currentDocument().height();

    if(currentTools().textTool){
      const auto hit=textBoxPointerHit(currentDocument(),currentView().canvas,canvasScale(),textBoxDisplayPoint(position));
      if(!hit.empty())return textResizeCursor(hit);
      return "text";
    }
    // workspace-session FREE_TILE_EDIT_ALLOWED_TOOLS and actual native source
    // editing entry points: a source-edit brush is not an ordinary raster Cel.
    const bool freeSourceCursor=currentDocument().activeMaskId().empty()&&currentDocument().layer().kind=="free-tile"&&!currentDocument().freeTilePaintMode()&&!currentDocument().hasSelectedGroups()&&!currentDocument().layerEffectivelyLocked(currentDocument().layer())&&currentDocument().layerEffectivelyVisible(currentDocument().layer())&&(ordinaryBrushTool()||currentTools().airbrushTool||currentTools().fillTool||currentTools().gradientTool||currentTools().shapeTool);
    if(inDocument && !(currentDocument().rasterToolsAvailable()||currentDocument().maskBrushAvailable()||freeSourceCursor))return "unavailable";

    // Current cursor color feedback follows the active ordinary layer; legacy's

    // composited replacement sample resolves to ink or the exposed checker.

    if(currentTools().eraser && inDocument) {

      const auto color=checkerboard_.at(point.x,point.y);

      return legacyPaintCursor(gfx::getr(color),gfx::getg(color),gfx::getb(color));

    }

    if(currentTools().shapeTool || currentTools().gradientTool || currentTools().fillTool) {

      if(inDocument && !(currentDocument().rasterToolsAvailable()||currentDocument().maskBrushAvailable()||freeSourceCursor))return "unavailable";

      if(currentTools().shapeTool || currentTools().gradientTool)return crosshair();

      return legacyPaintCursor(ink_&255,(ink_>>8)&255,(ink_>>16)&255);

    }

    return legacyPaintCursor(ink_&255,(ink_>>8)&255,(ink_>>16)&255);


 };
 const auto result=evaluate();
 if(batch&&batch->owner==this)batch->entries[batch->next++%batch->entries.size()]={position,identity,result};
 return result;
}

sk_sp<SkShader> Editor::artworkContrastShader(const VirtualCanvasRect& cv,bool screen){
 auto source=dynamic_cast<os::SkiaSurface*>(renderer_.contrastSource().get());if(!source)return {};
 struct ArtworkSnapshot final:ui::Property{unsigned uploads=0;const void* source=nullptr;gfx::Rect crop;os::SurfaceRef owner;sk_sp<SkImage> image;ArtworkSnapshot():ui::Property("moonsprite.artwork-contrast-snapshot"){};};
 auto cache=std::dynamic_pointer_cast<ArtworkSnapshot>(getProperty("moonsprite.artwork-contrast-snapshot"));if(!cache){cache=std::make_shared<ArtworkSnapshot>();setProperty(cache);}
 const gfx::Rect full(0,0,source->width(),source->height());
 const auto crop=BrushContrastArea::current()?full.createIntersection(*BrushContrastArea::current()):full;
 if(crop.isEmpty())return SkShaders::Color(SK_ColorTRANSPARENT);
 if(cache->source!=source||cache->uploads!=renderer_.uploads()||cache->crop!=crop||!cache->image){
   SkPixmap subset;if(!source->bitmap().pixmap().extractSubset(&subset,SkIRect::MakeXYWH(crop.x,crop.y,crop.w,crop.h)))return {};
   // RasterFromBitmap copies mutable pixels. A brush only samples its nearby
   // outline: copy that bounded region rather than the whole giant canvas.
   cache->image=SkImages::RasterFromPixmapCopy(subset);cache->uploads=renderer_.uploads();cache->source=source;cache->crop=crop;cache->owner=renderer_.contrastSource();
 }
 auto image=cache->image;
 const auto sx=cv.w/source->width(),sy=cv.h/source->height();
 auto matrix=SkMatrix::MakeAll(float(sx),0,float(cv.x+crop.x*sx),0,float(sy),float(cv.y+crop.y*sy),0,0,1);
 if(screen)matrix=SkMatrix::Concat(canvasRotationMatrix().skMatrix(),matrix);
 const bool repeat=tileRepeatIdentity_==currentDocument().identity()&&currentView().tileRepeat!=repeat::Mode::Off;
 const auto x=repeat&&repeat::includesX(currentView().tileRepeat)?SkTileMode::kRepeat:SkTileMode::kDecal;
 const auto y=repeat&&repeat::includesY(currentView().tileRepeat)?SkTileMode::kRepeat:SkTileMode::kDecal;
 return image->makeShader(x,y,SkSamplingOptions(SkFilterMode::kNearest),&matrix);
}

struct PointerPreviewBacking final:ui::Property{os::Surface* surface=nullptr;PointerPreviewBacking(os::Surface* value):ui::Property("moonsprite.pointer-preview-backing"),surface(value){}};
struct PointerContrastBatch {
 const Editor* owner=nullptr;std::function<gfx::Color(gfx::Point)> sample;
};
thread_local PointerContrastBatch* pointerContrastBatch=nullptr;
gfx::Color Editor::pointerContrastBackground(gfx::Point point)const{
 if(pointerContrastBatch&&pointerContrastBatch->owner==this&&pointerContrastBatch->sample)return pointerContrastBatch->sample(point);
 const auto content=renderer_.contrastSource();
 const auto canvas=currentView().canvas;const auto rotation=currentView().rotation;
 const auto pivot=canvasRotationPivot();const auto scale=canvasScale();
 const auto mode=tileRepeatIdentity_==currentDocument().identity()?currentView().tileRepeat:repeat::Mode::Off;
 const int width=currentDocument().width(),height=currentDocument().height();
 os::Surface* surface=nullptr;
 if(display()&&display()->nativeWindow()){
  const auto painting=std::dynamic_pointer_cast<PointerPreviewBacking>(getProperty("moonsprite.pointer-preview-backing"));
  surface=painting?painting->surface:display()->nativeWindow()->surface();
 }
 const auto light=checkerboard_.light,dark=checkerboard_.dark;
 auto sample=[content,canvas,rotation,pivot,scale,mode,width,height,surface,light,dark](gfx::Point p){
  auto bg=gfx::rgba(255,255,255);
  if(content){
   const auto q=rotation.inverse({double(p.x),double(p.y)},pivot);
   TransformPoint at{(q.x-canvas.x)/scale,(q.y-canvas.y)/scale};
   if(mode!=repeat::Mode::Off)if(auto mapped=repeat::map({at.x,at.y},width,height,mode))at={mapped->local.x,mapped->local.y};
   const int x=int(std::floor(at.x)),y=int(std::floor(at.y));
   if(x>=0&&y>=0&&x<content->width()&&y<content->height()){
    const auto pixel=content->getPixel(x,y);const int a=gfx::geta(pixel);
    bg=gfx::rgba((gfx::getr(pixel)*a+255*(255-a)+127)/255,(gfx::getg(pixel)*a+255*(255-a)+127)/255,(gfx::getb(pixel)*a+255*(255-a)+127)/255);
   }
  }
  if(surface&&p.x>=0&&p.y>=0&&p.x<surface->width()&&p.y<surface->height()){
   const auto rendered=surface->getPixel(p.x,p.y);
   auto same=[](gfx::Color a,gfx::Color b){return std::abs(gfx::getr(a)-gfx::getr(b))<=2&&std::abs(gfx::getg(a)-gfx::getg(b))<=2&&std::abs(gfx::getb(a)-gfx::getb(b))<=2;};
   if(!same(rendered,light)&&!same(rendered,dark))bg=rendered;
  }
  return bg;
 };
 if(pointerContrastBatch&&pointerContrastBatch->owner==this)pointerContrastBatch->sample=sample;
 return sample(point);
}

PaintingCursorPlan Editor::paintingPointerPlan(gfx::Point point,const char* role)const {
 // Aseprite SIMPLE_CROSSHAIR uses the OS crosshair without a painted overlay.
 if(preferredLocalCursors()||navigation_.pan_.active||getProperty("moonsprite.pane-middle-pan")||
    (GetAsyncKeyState(VK_MBUTTON)&0x8000)||popupClickCursorPoint==point)return {};
 if(!paletteMousePosition_||homeOpen_||!documentOpen_||pending_!=Pending::None||canvasResizePreview_||rotationDragging_||currentTools().rotateTool||samplingPointerActive()||!canvasViewport().contains(point)||!canvasOwnsPointer(point))return {};
 auto at=gfx::PointF(float(point.x),float(point.y));if(runtimePreferences_.flag("cursor.paintingCursorAlignToPixel")){const auto local=canvasDocumentPoint(point);const auto center=currentView().rotation.forward({currentView().canvas.x+(std::floor(local.x)+.5)*canvasScale(),currentView().canvas.y+(std::floor(local.y)+.5)*canvasScale()},canvasRotationPivot());at={float(center.x),float(center.y)};}
 auto plan=paintingCursorPlan(role,runtimePreferences_.index("cursor.paintingCursorShape.Select"),preferredCursorScale(),preferredLocalCursors(),runtimePreferences_.flag("cursor.selectionCrosshair"),at.x,at.y,uiScale);if(plan.visible&&plan.shape!=PaintingCursorPlan::Dot)if(auto materials=std::dynamic_pointer_cast<PaintingCursorMaterials>(getProperty("moonsprite.painting-cursor-materials"))){const auto focus=plan.shape==PaintingCursorPlan::PixelCross?materials->pixelFocus:materials->crossFocus;plan.target.x-=(focus.x-15)*preferredCursorScale();plan.target.y-=(focus.y-15)*preferredCursorScale();}if(plan.visible){if(auto materials=std::dynamic_pointer_cast<PaintingCursorMaterials>(getProperty("moonsprite.painting-cursor-materials")))plan.native=materials->nativeMovement&&!runtimePreferences_.flag("cursor.paintingCursorAlignToPixel");Pixel color;if(runtimePreferences_.index("cursor.cursorColorMode.Select")==1&&parsePaletteHex(runtimePreferences_.get("cursor.cursorColor.Color"),color))plan.color=color;}return plan;
}
void Editor::paintPaintingPointer(ui::Graphics& g){
 if(!paletteMousePosition_)return;
 const auto pointer=*paletteMousePosition_-bounds().origin();
 const int reach=int(std::ceil(32*std::max(double(uiScale),preferredCursorScale())));
 if(!g.getClipBounds().intersects({pointer.x-reach,pointer.y-reach,reach*2+1,reach*2+1}))return;
 auto plan=paintingPointerPlan(*paletteMousePosition_,cursorAt(*paletteMousePosition_));if(!plan.visible||plan.native)return;plan.target.x-=bounds().x;plan.target.y-=bounds().y;
 auto images=std::dynamic_pointer_cast<PaintingPointerImages>(getProperty("moonsprite.painting-pointer-images"));if(!images){images=std::make_shared<PaintingPointerImages>();setProperty(images);}
 auto& image=plan.shape==PaintingCursorPlan::Dot?images->dot:plan.shape==PaintingCursorPlan::PixelCross?images->pixel:images->cross;
 if(plan.shape==PaintingCursorPlan::Dot&&images->dotSize!=int(plan.target.w)){images->dotSize=int(plan.target.w);image.reset();}
 if(!image){SkinBitmap bitmap;auto materials=std::dynamic_pointer_cast<PaintingCursorMaterials>(getProperty("moonsprite.painting-cursor-materials"));auto source=materials?(plan.shape==PaintingCursorPlan::PixelCross?materials->pixel:materials->cross):os::SurfaceRef{};
 if(plan.shape!=PaintingCursorPlan::Dot&&source){bitmap.width=source->width();bitmap.height=source->height();bitmap.pixels.resize(std::size_t(bitmap.width)*bitmap.height);os::SurfaceLock lock(source.get());for(int y=0;y<bitmap.height;++y)for(int x=0;x<bitmap.width;++x){const auto p=source->getPixel(x,y);bitmap.pixels[std::size_t(y)*bitmap.width+x]=gfx::getr(p)|(gfx::getg(p)<<8)|(gfx::getb(p)<<16)|(unsigned(gfx::geta(p))<<24);}}
 else if(plan.shape==PaintingCursorPlan::Dot){const std::string svg="<svg xmlns=\"http://www.w3.org/2000/svg\" width=\""+std::to_string(images->dotSize)+"\" height=\""+std::to_string(images->dotSize)+"\" viewBox=\"0 0 3 3\"><circle fill=\"white\" cx=\"1.5\" cy=\"1.5\" r=\"1.5\"/></svg>";auto decoded=decodeCanvasReferenceImage(canvasReferenceDataUrl({svg.begin(),svg.end()},"image/svg+xml"));bitmap={decoded.width,decoded.height,std::move(decoded.pixels)};}else {const auto name=plan.shape==PaintingCursorPlan::PixelCross?"pixel-cross-cursor":"02-slice-2";const auto patch=skin_.assets.patches.find(std::string("cursor.")+name);bitmap=*(patch!=skin_.assets.patches.end()?patch->second:importSkinPng(assets_/"cursors"/(plan.shape==PaintingCursorPlan::PixelCross?"pixel-cross-cursor.png":"02-Slice-2.png"),32)).bitmap;}
  if(plan.shape==PaintingCursorPlan::PixelCross){const auto info=SkImageInfo::Make(bitmap.width,bitmap.height,kRGBA_8888_SkColorType,kUnpremul_SkAlphaType);image=SkImages::RasterFromData(info,SkData::MakeWithCopy(bitmap.pixels.data(),bitmap.pixels.size()*4),bitmap.width*4);}else{auto data=SkData::MakeUninitialized(bitmap.pixels.size());auto* alpha=static_cast<std::uint8_t*>(data->writable_data());for(std::size_t i=0;i<bitmap.pixels.size();++i)alpha[i]=bitmap.pixels[i]>>24;image=SkImages::RasterFromData(SkImageInfo::MakeA8(bitmap.width,bitmap.height),data,bitmap.width);}
 }
 if(plan.shape==PaintingCursorPlan::PixelCross){const auto local=SkMatrix::MakeAll(plan.target.w/image->width(),0,plan.target.x,0,plan.target.h/image->height(),plan.target.y,0,0,1);ui::Paint paint;paint.style(ui::Paint::Fill);paint.antialias(true);paint.skPaint().setShader(image->makeShader(SkTileMode::kClamp,SkTileMode::kClamp,SkSamplingOptions(SkFilterMode::kNearest),&local));gfx::Path path;path.skPath().addRect(SkRect::MakeXYWH(plan.target.x,plan.target.y,plan.target.w,plan.target.h));g.drawPath(path,paint);}
 else {Pixel color;std::optional<gfx::Color> custom;if(runtimePreferences_.index("cursor.cursorColorMode.Select")==1&&parsePaletteHex(runtimePreferences_.get("cursor.cursorColor.Color"),color))custom=gfx::rgba(color&255,(color>>8)&255,(color>>16)&255,color>>24);auto cv=currentView().canvas;cv.offset(-bounds().origin());drawCanvasAdaptiveMask(g,image,plan.target,custom,artworkContrastShader(cv,true),std::make_pair(checkerboard_.light,checkerboard_.dark));}
}

bool Editor::panelHasCapture() const {return hasCapture() || (previewPanel_ && previewPanel_->hasCapture());}

void Editor::flushPanelGeometry() {

    NativePointerFrame::flush(*this);

    flushDockPointer();

    if(previewPanel_)previewPanel_->flushGeometry();

    flushSizeGeometry();

  }

void Editor::ensureContentCache() {InteractionScope interactionScope(7,"content-cache");
 std::optional<std::array<int,4>> visible;
 if(currentView().tileRepeat==repeat::Mode::Off&&(currentDocument().layerMoveActive()||currentDocument().floatingDeferred()||currentDocument().colorAdjustmentActive()||pending_==Pending::LayerOpacity||bool(getProperty("moonsprite.layer-style-preview"))||(currentDocument().gradientActive()&&!std::getenv("MOONSPRITE_TOOL_REFERENCE")))&&std::uint64_t(currentDocument().width())*currentDocument().height()>1024*1024&&!std::getenv("MOONSPRITE_FULL_COMPOSITE_REFERENCE")){
  const auto view=canvasViewport();double left=1e100,top=1e100,right=-1e100,bottom=-1e100;
  for(const auto p:{view.origin(),gfx::Point(view.x2(),view.y),gfx::Point(view.x,view.y2()),gfx::Point(view.x2(),view.y2())}){const auto q=canvasDocumentPoint(p);left=std::min(left,q.x);top=std::min(top,q.y);right=std::max(right,q.x);bottom=std::max(bottom,q.y);}
  const int x=int(std::clamp(std::floor(left)-4.,0.,double(currentDocument().width()))),y=int(std::clamp(std::floor(top)-4.,0.,double(currentDocument().height())));
  const int r=int(std::clamp(std::ceil(right)+4.,double(x),double(currentDocument().width()))),b=int(std::clamp(std::ceil(bottom)+4.,double(y),double(currentDocument().height())));
  visible=std::array<int,4>{x,y,r-x,b-y};
 }
 CanvasRasterWindowScope rasterWindow(visible);auto displayedOnion=onion_;if(timelineHidden_)displayedOnion.enabled=false;renderer_.setOnionSkin(displayedOnion,currentPlayback().playing);renderer_.sync(currentDocument());}

void Editor::paintSelectionAnts(ui::Graphics& g,VirtualCanvasRect cv,gfx::Rect viewport,int phase) {

    if(!currentView().showSelectionOutline || !currentDocument().selection() || floatingDragging_ || selectionBoxDragging_)return;

    const auto& s=currentDocument().selection();const double scale=canvasScale();gfx::Path path;

    auto segment=[&](int x,int y,int x2,int y2){

      path.moveTo(cv.x+x*scale,cv.y+y*scale);path.lineTo(cv.x+x2*scale,cv.y+y2*scale);

    };

    if(s->mask.empty()) {

      segment(s->x,s->y,s->x+s->width,s->y);segment(s->x,s->y+s->height,s->x+s->width,s->y+s->height);

      segment(s->x,s->y,s->x,s->y+s->height);segment(s->x+s->width,s->y,s->x+s->width,s->y+s->height);

    } else if(const auto* boundaries=selectionBoundaryCache_.get(s,currentDocument().identity(),currentDocument().selectionRevision(),
        int(std::floor((viewport.x-cv.x)/scale))-1,int(std::floor((viewport.y-cv.y)/scale))-1,
        int(std::ceil((viewport.x2()-cv.x)/scale))+1,int(std::ceil((viewport.y2()-cv.y)/scale))+1)) {
      for(const auto& edge:*boundaries)segment(edge[0],edge[1],edge[2],edge[3]);
    } else {
      // Fragmented selections above the cache budget retain the clipped path.
      for(int y=std::max(s->y,int(std::floor((viewport.y-cv.y)/scale))-1);y<std::min(s->y+s->height,int(std::ceil((viewport.y2()-cv.y)/scale))+1);++y)

        for(int x=std::max(s->x,int(std::floor((viewport.x-cv.x)/scale))-1);x<std::min(s->x+s->width,int(std::ceil((viewport.x2()-cv.x)/scale))+1);++x) {

          if(!selectionContains(s,x,y))continue;

          if(!selectionContains(s,x,y-1))segment(x,y,x+1,y);

          if(!selectionContains(s,x,y+1))segment(x,y+1,x+1,y+1);

          if(!selectionContains(s,x-1,y))segment(x,y,x,y+1);

          if(!selectionContains(s,x+1,y))segment(x+1,y,x+1,y+1);

        }

    }

    // Direct MIT Aseprite shader reuse: 4 black / 4 white device pixels.

    // Transform boundary coordinates, never the shader or hairline stroke.

    ui::Paint paint;paint.style(ui::Paint::Stroke);

    ui::set_checkered_paint_mode(paint,phase,gfx::rgba(0,0,0,255),gfx::rgba(255,255,255,255));

    const auto rotation=canvasRotationMatrix();
    SkMatrix inverse;
    g.save();
    if(rotation.skMatrix().invert(&inverse)){
      path.skPath().transform(rotation.skMatrix());
      g.concat(gfx::Matrix(inverse));
    }
    g.drawPath(path,paint);
    g.restore();

  }

gfx::Color Editor::selectionPreviewColor(int x,int y,bool selection) const {

    if(!selection&&currentDocument().maskIsolated())if(const auto* mask=currentDocument().activeMask()){const auto gray=timeline::maskCoverage(raster::readWorld(mask->surface,x,y));return gray>145?gfx::rgba(0,0,0,255):gfx::rgba(255,255,255,255);}

    if(selection && runtimePreferences_.index("cursor.selectionPreviewColorMode.Select")==1){Pixel c;if(parsePaletteHex(runtimePreferences_.get("cursor.selectionPreviewColor.Color"),c))return gfx::rgba(c&255,(c>>8)&255,(c>>16)&255,c>>24);}

    Pixel pixel=0;if(selectionColorIdentity_!=currentDocument().identity() || selectionColorRevision_!=currentDocument().contentRevision() || selectionColorDocumentRevision_!=currentDocument().revision() || selectionColorFrame_!=currentDocument().frame().id||selectionColorFloatingRevision_!=currentDocument().floatingOverlayRevision()){selectionColorFloatingRevision_=currentDocument().floatingOverlayRevision();selectionColorTiles_.clear();selectionColorIdentity_=currentDocument().identity();selectionColorRevision_=currentDocument().contentRevision();selectionColorDocumentRevision_=currentDocument().revision();selectionColorFrame_=currentDocument().frame().id;}

    auto& tiles=selectionColorTiles_;
    if(x>=0 && y>=0 && x<currentDocument().width() && y<currentDocument().height()){const auto key=std::make_pair(x/64,y/64);auto it=tiles.find(key);const int left=key.first*64,top=key.second*64,width=std::min(64,currentDocument().width()-left);if(it==tiles.end()){if(tiles.size()>=512u)tiles.erase(tiles.begin());const PixelRegion region{left,top,width,std::min(64,currentDocument().height()-top)};auto composed=selectionFeedbackComposite(currentDocument(),region);it=tiles.emplace(key,std::move(composed)).first;}pixel=it->second[(y-top)*width+x-left];}

    // Selection feedback samples artwork, never the transparency checker.
    if(selection && !(pixel>>24))return gfx::rgba(0,0,0,255);
    auto color=pixel>>24?gfx::rgba(pixel&255,(pixel>>8)&255,(pixel>>16)&255,255):checkerboard_.at(x,y);

    return gfx::getr(color)*.2126+gfx::getg(color)*.7152+gfx::getb(color)*.0722>145?gfx::rgba(0,0,0,255):gfx::rgba(255,255,255,255);

  }

void Editor::paintSelectionFeedback(ui::Graphics& g,const VirtualCanvasRect& cv,const gfx::Rect& viewport) {

    if(!currentTools().selectionTool || currentTools().handTool || spaceHeld_)return;

    const double scale=canvasScale();

    auto pixelBox=[&](int x,int y){const int left=int(std::round(cv.x+x*scale)),top=int(std::round(cv.y+y*scale));return gfx::Rect(left,top,std::max(1,int(std::round(cv.x+(x+1)*scale))-left),std::max(1,int(std::round(cv.y+(y+1)*scale))-top));};

    const bool automatic=runtimePreferences_.index("cursor.selectionPreviewColorMode.Select")==0;
    const bool unboundedMarquee=currentTools().selectionKind<=1&&!quickSelection_&&marqueeTarget_&&(tileRepeatIdentity_!=currentDocument().identity()||currentView().tileRepeat==repeat::Mode::Off)&&!(currentDocument().layer().kind=="tilemap"&&currentDocument().tilemapMode()==tiles::Mode::Paint);
    // Legacy canvas-render-selection-paths.ts batches opaque marks by color.
    // Keep translucent custom marks ordered: overlaps accumulate their alpha.
    const bool reference=std::getenv("MOONSPRITE_SELECTION_FEEDBACK_REFERENCE")!=nullptr;
    const bool repeatedPath=currentTools().selectionKind==2&&tileRepeatIdentity_==currentDocument().identity()&&currentView().tileRepeat!=repeat::Mode::Off;
    const auto fixed=automatic?gfx::rgba(0,0,0,255):selectionPreviewColor(0,0);
    // Below 1:1, adjacent differently colored texels can overlap on screen.
    // Preserve their original submission order in that case.
    const bool batch=!reference&&(automatic?scale>=1:gfx::geta(fixed)==255);
    std::array<gfx::Path,2> paths;
    auto pixel=[&](int x,int y){
      if(!repeatedPath&&!unboundedMarquee&&(x<0||y<0||x>=currentDocument().width()||y>=currentDocument().height()))return;
      const auto box=pixelBox(x,y);if(!box.intersects(viewport))return;
      const auto sample=repeatedPath?repeat::wrap({double(x),double(y)},currentDocument().width(),currentDocument().height(),currentView().tileRepeat):repeat::Point{double(x),double(y)};
      const auto color=automatic?selectionPreviewColor(int(sample.x),int(sample.y)):fixed;
      if(batch)paths[automatic&&gfx::getr(color)?1:0].rect(box);else g.fillRect(color,box);
    };
    const SymmetryPointOrbit orbit(currentDocument().width(),currentDocument().height(),currentDocument().symmetryAxes,currentDocument().symmetryCenter(),false);
    auto pathPixel=[&](SelectionPoint at){orbit.visit({at.x,at.y},[&](auto point){pixel(point.x,point.y);});};

    const bool creating=selectionDragging_ && !selectionBoxDragging_;

    const auto* displayPreview=&selectionPreview_;std::optional<SelectionMask> unbounded;
    if(creating&&unboundedMarquee){unbounded=transformBounds(*marqueeTarget_);displayPreview=&unbounded;}
    if(creating && *displayPreview){const auto& mask=**displayPreview;

      if(currentTools().selectionKind==4){
       auto cache=std::dynamic_pointer_cast<WandMaskImage>(getProperty("moonsprite.wand-preview-image"));if(!cache){cache=std::make_shared<WandMaskImage>();setProperty(cache);}
       if(!cache->image||cache->identity!=currentDocument().identity()||cache->revision!=wand_.previewRevision()||cache->x!=mask.x||cache->y!=mask.y||cache->width!=mask.width||cache->height!=mask.height){
        const int w=mask.mask.empty()?1:mask.width,h=mask.mask.empty()?1:mask.height;const auto count=std::uint64_t(w)*h;if(w<1||h<1||count>64ull*1024*1024||(!mask.mask.empty()&&mask.mask.size()!=count))throw std::length_error("Invalid wand preview mask budget");const std::uint8_t full=255;auto data=SkData::MakeUninitialized(std::size_t(count));if(!data)throw std::bad_alloc();auto* alpha=static_cast<std::uint8_t*>(data->writable_data());for(std::size_t i=0;i<count;++i)alpha[i]=mask.mask.empty()?full:mask.mask[i]?255:0;cache->image=SkImages::RasterFromData(SkImageInfo::MakeA8(w,h),data,w);if(!cache->image)throw std::bad_alloc();cache->identity=currentDocument().identity();cache->revision=wand_.previewRevision();cache->x=mask.x;cache->y=mask.y;cache->width=mask.width;cache->height=mask.height;
       }
       const gfx::RectF target(float(cv.x+mask.x*scale),float(cv.y+mask.y*scale),float(mask.width*scale),float(mask.height*scale));drawCanvasAdaptiveMask(g,cache->image,target,automatic?std::optional<gfx::Color>{}:std::optional<gfx::Color>{selectionPreviewColor(mask.x,mask.y)},artworkContrastShader(cv));
      }else if(unboundedMarquee){for(auto at:marqueeContour(*marqueeTarget_,currentTools().selectionKind==1,currentTools().selectionRounded?currentTools().selectionCornerRadius:0))pathPixel(at);}
      else if(currentTools().selectionKind==2 || currentTools().selectionKind==3){
        const auto& path=selectionPath_;
        const bool balanced=currentTools().selectionKind==3&&runtimePreferences_.flag("tools.balancedShiftLineEnabled");
        auto edge=[&](SelectionPoint a,SelectionPoint b){for(auto at:selectionLine(a,b,balanced))pathPixel(at);};
        for(std::size_t i=1;i<path.size();++i)edge(path[i-1],path[i]);
        if(!path.empty()){
          auto last=path.back();
          if(currentTools().selectionKind==3&&(last.x!=selectionLast_.x||last.y!=selectionLast_.y)){const SelectionPoint pointer{selectionLast_.x,selectionLast_.y};edge(last,pointer);last=pointer;}
          if((path.size()>1||last.x!=path.front().x||last.y!=path.front().y)&&(currentTools().selectionKind==3||runtimePreferences_.flag("tools.lassoPreviewClosed")))edge(last,path.front());
        }
      }

      else {const int left=std::max(mask.x,int(std::floor((viewport.x-cv.x)/scale))),top=std::max(mask.y,int(std::floor((viewport.y-cv.y)/scale))),right=std::min(mask.x+mask.width,int(std::ceil((viewport.x2()-cv.x)/scale))),bottom=std::min(mask.y+mask.height,int(std::ceil((viewport.y2()-cv.y)/scale)));for(int y=top;y<bottom;++y)for(int x=left;x<right;++x)if(selectionContains(*displayPreview,x,y) && (currentTools().selectionKind==4 || !selectionContains(*displayPreview,x-1,y) || !selectionContains(*displayPreview,x+1,y) || !selectionContains(*displayPreview,x,y-1) || !selectionContains(*displayPreview,x,y+1))){const bool symmetricMarquee=currentTools().selectionKind<=1&&!quickSelection_&&(tileRepeatIdentity_!=currentDocument().identity()||currentView().tileRepeat==repeat::Mode::Off)&&!(currentDocument().layer().kind=="tilemap"&&currentDocument().tilemapMode()==tiles::Mode::Paint);if(symmetricMarquee)pathPixel({x,y});else pixel(x,y);}}





    }

    if(batch)for(std::size_t i=0;i<paths.size();++i)if(!paths[i].isEmpty()){
      ui::Paint paint(automatic?(i?gfx::rgba(255,255,255,255):gfx::rgba(0,0,0,255)):fixed);paint.style(ui::Paint::Fill);paint.antialias(false);g.drawPath(paths[i],paint);
    }

    if(currentTools().selectionKind==5 || floatingDragging_ || selectionBoxDragging_ || selectionPivotDragging_ || !paletteMousePosition_)return;

    const auto point=*paletteMousePosition_;if(!selectionPointerVisible(point))return;

    const auto hit=transformHit(point);const int content=selectionHit(point);if(!selectionShift_ && selectionPivotHit(point))return;

    if(!creating && !selectionShift_ && (!hit.empty() || content==1 || (content==2 && (currentTools().selectionMode<2 || selectionCtrl_))))return;

    const auto p=canvasPoint(point);auto box=pixelBox(p.x,p.y);const int w=std::max(2,box.w),h=std::max(2,box.h);box.x-=(w-box.w)/2;box.y-=(h-box.h)/2;box.w=w;box.h=h;std::vector<gfx::Rect> corners;

    for(int sx:{-1,1})for(int sy:{-1,1}){const int x=sx<0?box.x:box.x2(),y=sy<0?box.y:box.y2();corners.emplace_back(sx<0?x-6:x,sy<0?y-2:y,6,2);corners.emplace_back(sx<0?x-2:x,sy<0?y-6:y,2,6);}

    if(automatic)fillCanvasAdaptiveContrast(g,corners,artworkContrastShader(cv));else {ui::Paint paint(fixed);paint.style(ui::Paint::Fill);paint.antialias(true);for(const auto& rect:corners){gfx::Path path;path.rect(rect);g.drawPath(path,paint);}}

  }


void Editor::paintSelectionSizeInfo(ui::Graphics& g,const gfx::Rect& viewport){
 if(!selectionDragging_||selectionBoxDragging_||!currentTools().selectionTool||currentTools().selectionKind>1||!runtimePreferences_.flag("cursor.selectionSizeVisible"))return;
 std::optional<SelectionTransform> selection;
 if(marqueeTarget_)selection=marqueeTarget_;
 else if(currentDocument().selection()){const auto& mask=*currentDocument().selection();selection=SelectionTransform{double(mask.x),double(mask.y),double(mask.width),double(mask.height)};}
 if(!selection)return;const auto& target=*selection;const int l=int(std::floor(target.x)),t=int(std::floor(target.y)),r=l+int(target.width)-1,b=t+int(target.height)-1;
 const auto first=unicodeText(std::to_string(l)+", "+std::to_string(t)+" - "+std::to_string(r)+", "+std::to_string(b));const auto second=unicodeText(std::to_string(int(target.width))+" x "+std::to_string(int(target.height)));
 const int width=std::max(font_.inkBounds(first).w,font_.inkBounds(second).w)+4;
 // Legacy drawSelectionSizeLabel anchors to the displayed control-point bounds.
 gfx::Point anchor(viewport.x2(),viewport.y2());
 for(const auto uv:std::array<TransformPoint,4>{{{0,0},{1,0},{1,1},{0,1}}}){
   const auto p=canvasDocumentToDisplay(transformPoint(target,uv.x,uv.y));
   anchor.x=std::min(anchor.x,p.x);anchor.y=std::min(anchor.y,p.y);
 }
 const int margin=4*uiScale,bx=std::clamp(anchor.x,viewport.x+margin,std::max(viewport.x+margin,viewport.x2()-margin-width*uiScale)),by=std::clamp(anchor.y-32*uiScale,viewport.y+margin,std::max(viewport.y+margin,viewport.y2()-margin-26*uiScale));
 UiPaintScale ui(g,gfx::Point(bx,by)-bounds().origin());g.fillRect(gfx::rgba(74,74,81,180),gfx::Rect(0,0,width,26));font_.draw(g,first,2,2,gfx::rgba(255,255,255,255));font_.draw(g,second,2,14,gfx::rgba(255,255,255,255));
}

void Editor::paintBrushPreview(ui::Graphics& g,const VirtualCanvasRect& cv,bool outlinePass) {InteractionScope interactionScope(8,"brush-preview");
    static thread_local bool renderingSmoothPreview=false;

    const bool universalBrush=currentTools().smoothTool;
    const bool accumulated=universalBrush&&smoothDragging_;
    if(universalBrush&&(!currentDocument().rasterToolsAvailable()||!currentDocument().layer().kind.empty()||!currentDocument().activeMaskId().empty()))return;
    const bool selectionBrush=currentTools().selectionTool&&currentTools().selectionKind==5;
    const auto* previewImageBrush=!universalBrush&&!selectionBrush&&currentTools().pencilImageBrush?&*currentTools().pencilImageBrush:nullptr;
    if(selectionBrush&&(floatingDragging_||selectionBoxDragging_||currentView().freeTransform))return;
    if(selectionBrush&&!selectionDragging_&&paletteMousePosition_&&!brushFeedback_.modifierBrushSize_&&(selectionHit(*paletteMousePosition_)!=0||!transformHit(*paletteMousePosition_).empty()))return;
    outlinePass|=selectionBrush||universalBrush;
    const double previewAngle=universalBrush?currentTools().smoothAngle:currentTools().pencilImageBrushAngle;
    const int configured=runtimePreferences_.index("cursor.brushPreviewMode.Select");if(configured==0||(currentDocument().active()&&configured==2&&!currentTools().eraser))return;const int previewMode=(outlinePass || currentDocument().active())?1:configured==3?2:configured;

    // Legacy renderCanvasBrush and renderCanvasConnectedLine include free-tile
    // edit mode. Their preview replaces local layer pixels; source publication
    // remains exclusively in the actual source-edit transaction.
    const bool freeSourcePreview=currentDocument().activeMaskId().empty() && currentDocument().layer().kind=="free-tile" && !currentDocument().freeTilePaintMode() && !currentDocument().hasSelectedGroups() && !currentDocument().layerEffectivelyLocked(currentDocument().layer()) && currentDocument().layerEffectivelyVisible(currentDocument().layer());

    if(homeOpen_ || !documentOpen_ || pending_!=Pending::None || currentPlayback().playing || spaceHeld_ || navigation_.pan_.active ||

       canvasResizePreview_ || rotationDragging_ || currentTools().rotateTool || samplingPointerActive() || !(currentDocument().rasterToolsAvailable()||currentDocument().maskBrushAvailable()||freeSourcePreview) ||

       !(ordinaryBrushTool() || universalBrush || selectionBrush || (currentTools().shapeTool && currentTools().shapeKind==ShapeKind::Line)) ||

       shapeDragging_ || currentDocument().floating())return;

    if((currentDocument().active()||smoothDragging_) && !currentTools().eraser && !runtimePreferences_.flag("cursor.drawingBrushPreviewEnabled"))return;
    const bool pointerVisible=paletteMousePosition_&&canvasViewport().contains(*paletteMousePosition_)&&canvasOwnsPointer(*paletteMousePosition_);
    if(!pointerVisible&&!accumulated)return;

    const auto brush=universalBrush?withOptimizedBrushRotation(currentTools().smoothBrush,runtimePreferences_.flag("tools.optimizedRotationEnabled")):selectionBrush?withOptimizedBrushRotation(currentTools().brushProfiles[0],runtimePreferences_.flag("tools.optimizedRotationEnabled")):activeStrokeBrush();
    const auto p=pointerVisible?(universalBrush?canvasPoint(*paletteMousePosition_):isoSnapBrush(*paletteMousePosition_)):Point{smoothLast_.x,smoothLast_.y};

    const auto anchor=runtimePreferences_.flag("tools.shiftLinePreviewEnabled") && brushFeedback_.brushPreviewShift_ && !currentDocument().active() && ordinaryBrushTool()?brushLineAnchor():nullptr;

    Point target=p,lineStart=target;if(anchor){const auto pointer=canvasPoint(*paletteMousePosition_);const auto nearest=repeat::nearestEquivalent({double(anchor->point.x),double(anchor->point.y)},{double(pointer.x),double(pointer.y)},currentDocument().width(),currentDocument().height(),tileRepeatIdentity_==currentDocument().identity()?currentView().tileRepeat:repeat::Mode::Off);const auto line=resolveBrushLine({int(nearest.x),int(nearest.y)},pointer,bool(getProperty("moonsprite.line-direction-constraint")));lineStart=line.first;target=line.second;}

    const double scale=canvasScale();
    std::optional<gfx::Rect> contrastArea;
    if(!anchor&&!symmetryHas(currentDocument().symmetryAxes)&&(ordinaryBrushTool()||universalBrush)&&!(tileRepeatIdentity_==currentDocument().identity()&&currentView().tileRepeat!=repeat::Mode::Off)&&!std::getenv("MOONSPRITE_BRUSH_CONTRAST_FULL_REFERENCE")){
      int width=basicBrushExtent(brush,previewAngle),height=width;
      if(previewImageBrush){
        const auto geometry=imageBrushGeometry(*previewImageBrush,brush.size,previewAngle);
        width=geometry.width;height=geometry.height;
      }
      const int halo=8+int(std::ceil((runtimePreferences_.index("cursor.brushEdgeThickness.Number")+4)/std::max(.01,scale)));
      contrastArea=gfx::Rect(p.x-width/2-halo,p.y-height/2-halo,width+2*halo+2,height+2*halo+2);
    }
    BrushContrastArea contrastScope(contrastArea);

    const auto paintClip=renderingSmoothPreview?g.getClipBounds():canvasPaintViewport(g.getClipBounds());
    static const bool nearestPreview=std::getenv("MOONSPRITE_ROTATED_PREVIEW_NEAREST_REFERENCE")!=nullptr;
    if(!nearestPreview&&currentView().rotation.active()&&!renderingSmoothPreview&&!(universalBrush&&smoothDragging_)&&!anchor&&!symmetryHas(currentDocument().symmetryAxes)){
      // Render the same preview pixels into an unrotated display-resolution
      // patch, then sample it linearly through the view transform.
      const int reach=previewImageBrush?imageBrushGeometry(*previewImageBrush,brush.size,previewAngle).extent()+4:basicBrushExtent(brush,previewAngle)+4;
      // Ordinary stamps need half their extent on each side of the center.
      // Keep a halo for the outline and linear sampling, and reuse capacity
      // while Ctrl+Alt moves through successive brush sizes.
      static const bool patchReference=std::getenv("MOONSPRITE_BRUSH_PATCH_REFERENCE")!=nullptr;
      const int radius=int(std::ceil(reach*scale*(patchReference?1.:.5)))+8;
      const int x=int(std::round(cv.x+p.x*scale)),y=int(std::round(cv.y+p.y*scale));
      gfx::Rect patch(x-radius,y-radius,2*radius+1,2*radius+1);patch&=canvasPaintViewport(canvasViewport().offset(-bounds().origin()));
      if(patch.isEmpty())return;
      if(std::uint64_t(patch.w)*patch.h<=4ull*1024*1024){
        struct SmoothPreview:ui::Property{os::SurfaceRef surface,screen;SmoothPreview():ui::Property("moonsprite.smooth-brush-preview"){};};
        auto cache=std::dynamic_pointer_cast<SmoothPreview>(getProperty("moonsprite.smooth-brush-preview"));
        if(!cache){cache=std::make_shared<SmoothPreview>();setProperty(cache);}
        if(!cache->surface||cache->surface->width()<patch.w||cache->surface->height()<patch.h)cache->surface=os::instance()->makeRgbaSurface((patch.w+63)/64*64,(patch.h+63)/64*64);
        cache->surface->clear();
        {struct Reset{bool& value;~Reset(){value=false;}} reset{renderingSmoothPreview};renderingSmoothPreview=true;
          ui::Graphics local(nullptr,cache->surface,-patch.x,-patch.y);local.saveClip();local.clipRect(patch);paintBrushPreview(local,cv,outlinePass);local.restoreClip();
        }
        ui::Paint over;over.blendMode(os::BlendMode::SrcOver);over.antialias(true);
        // Rasterize the transform before applying the repaint clip. Reusing
        // screen pixels makes local and full repaints identical even at a
        // fractional angle, where clipping the rotated draw changes rounding.
        const auto total=SkMatrix::Concat(g.matrix().skMatrix(),SkMatrix::Translate(float(g.getInternalDeltaX()),float(g.getInternalDeltaY())));
        const auto mapped=total.mapRect(SkRect::MakeXYWH(float(patch.x),float(patch.y),float(patch.w),float(patch.h)));
        const int left=int(std::floor(mapped.left()))-2,top=int(std::floor(mapped.top()))-2;
        const int width=int(std::ceil(mapped.right()))-left+2,height=int(std::ceil(mapped.bottom()))-top+2;
        if(!cache->screen||cache->screen->width()<width||cache->screen->height()<height)cache->screen=os::instance()->makeRgbaSurface((width+31)/32*32,(height+31)/32*32);
        cache->screen->clear();
        {ui::Graphics screen(cache->screen);
          const auto matrix=SkMatrix::Concat(SkMatrix::Translate(float(-left),float(-top)),total);
          screen.setMatrix(gfx::Matrix(matrix));
          screen.drawSurface(cache->surface.get(),{0,0,patch.w,patch.h},patch,os::Sampling(os::Sampling::Filter::Linear),&over);
        }
        g.save();g.resetMatrix();
        g.drawSurface(cache->screen.get(),{0,0,width,height},{left-g.getInternalDeltaX(),top-g.getInternalDeltaY(),width,height},os::Sampling(),&over);
        g.restore();return;
      }
    }
    if(paintClip.isEmpty())return;
    auto box=[&](int x,int y){const int l=int(std::round(cv.x+x*scale)),t=int(std::round(cv.y+y*scale));return gfx::Rect(l,t,std::max(1,int(std::round(cv.x+(x+1)*scale))-l),std::max(1,int(std::round(cv.y+(y+1)*scale))-t));};

    if(universalBrush){
      // The stroke keeps merged row spans in document coordinates. Walk only
      // spans intersecting this paint clip, including its rotation footprint.
      const auto& doc=currentDocument();
      const auto clampX=[&](double v){return std::int64_t(std::clamp(v,0.,double(doc.width())));};
      const auto clampY=[&](double v){return std::int64_t(std::clamp(v,0.,double(doc.height())));};
      const raster::Rect64 clip{clampX(std::floor((paintClip.x-cv.x-1)/scale)),
        clampY(std::floor((paintClip.y-cv.y-1)/scale)),
        clampX(std::ceil((paintClip.x2()-cv.x+1)/scale)),
        clampY(std::ceil((paintClip.y2()-cv.y+1)/scale))};
      gfx::Path coverage;
      const auto append=[&](int y,int left,int right){
        auto span=box(left,y);
        span.w=box(right-1,y).x2()-span.x;
        coverage.rect(span);
      };
      if(accumulated)smoothArea_.visit(clip,append);
      if(pointerVisible){
      const auto footprint=selectionBrushFootprint(brush,previewAngle);
      const auto repeatMode=tileRepeatIdentity_==doc.identity()?currentView().tileRepeat:repeat::Mode::Off;
      const auto& selection=doc.selection();
      for(const auto& row:footprint.spans){
        int y=p.y-footprint.height/2+row.y;
        if(repeat::includesY(repeatMode))y=int(repeat::wrap({0,double(y)},doc.width(),doc.height(),repeatMode).y);
        if(y<clip.top||y>=clip.bottom)continue;
        const int start=p.x-footprint.width/2+row.left,end=p.x-footprint.width/2+row.right+1;
        if(!selection&&!repeat::includesX(repeatMode)){
          const int left=int(std::max(clip.left,std::int64_t(start))),right=int(std::min(clip.right,std::int64_t(end)));
          if(left<right)append(y,left,right);
          continue;
        }
        for(int x=start;x<end;++x){
          const int local=repeat::includesX(repeatMode)?int(repeat::wrap({double(x),0},doc.width(),doc.height(),repeatMode).x):x;
          if(local>=clip.left&&local<clip.right&&(!selection||selectionContains(*selection,local,y)))append(y,local,local+1);
        }
      }
      }
      if(coverage.isEmpty())return;
      ui::Paint overlay(gfx::rgba(230,0,255,89));overlay.style(ui::Paint::Fill);overlay.antialias(false);
      const int left=int(std::round(cv.x)),top=int(std::round(cv.y));
      g.saveClip();g.clipRect({left,top,std::max(1,int(std::round(cv.x+doc.width()*scale))-left),std::max(1,int(std::round(cv.y+doc.height()*scale))-top)});
      g.drawPath(coverage,overlay);g.restoreClip();return;
    }

    if((currentTools().eraser || previewMode==1 || previewMode==3) && !anchor){

      // Legacy edge clips its footprint before extracting boundaries;
      // full-edge retains the complete footprint outside the document.
      const bool fullEdge=configured==3&&!universalBrush;

      gfx::Path outline;
      const float thickness=float(runtimePreferences_.index("cursor.brushEdgeThickness.Number"));
      // Keep identical path geometry for local and full repaints. Trimming its
      // segments to the dirty clip changes rotated stroke rasterization.
      // The graphics clip already rejects pixels outside the damaged region.
      auto edge=[&](int x,int y,unsigned edges){const auto r=box(x,y);
        if(edges&1)outline.moveTo(float(r.x),float(r.y)).lineTo(float(r.x),float(r.y2()));
        if(edges&2)outline.moveTo(float(r.x2()),float(r.y)).lineTo(float(r.x2()),float(r.y2()));
        if(edges&4)outline.moveTo(float(r.x),float(r.y)).lineTo(float(r.x2()),float(r.y));
        if(edges&8)outline.moveTo(float(r.x),float(r.y2())).lineTo(float(r.x2()),float(r.y2()));};
      auto stroke=[&]{Pixel color;std::optional<gfx::Color> ink;if(runtimePreferences_.index("cursor.cursorColorMode.Select")==1&&parsePaletteHex(runtimePreferences_.get("cursor.cursorColor.Color"),color))ink=gfx::rgba(color&255,(color>>8)&255,(color>>16)&255,color>>24);drawBrushPreviewOutline(g,outline,thickness,ink,artworkContrastShader(cv),outlinePass?std::optional<std::pair<gfx::Color,gfx::Color>>{{checkerboard_.light,checkerboard_.dark}}:std::nullopt);};

      const bool repeatPreview=tileRepeatIdentity_==currentDocument().identity()&&currentView().tileRepeat!=repeat::Mode::Off;
      if(!previewImageBrush && brushFeedback_.brushPreviewBatch_ && !repeatPreview){

        // Reuse legacy row-span geometry. Cache only boundary samples, rather

        // than rebuilding a tree for every interior pixel on every mouse move.

        auto key=std::dynamic_pointer_cast<BrushOutlineAngle>(getProperty("moonsprite.brush-outline-angle"));if(!key){key=std::make_shared<BrushOutlineAngle>();setProperty(key);}
        const double angle=basicBrushGeometryAngle(brush,previewAngle);
        if(brushFeedback_.eraserOutlineSize_!=brush.size || brushFeedback_.eraserOutlineShape_!=brush.shape||key->angle!=angle||key->optimized!=brush.optimizedRotation){

          const auto footprint=selectionBrushFootprint(brush,angle);
          brushFeedback_.eraserOutline_.clear();const auto& rows=footprint.spans;

          std::array<unsigned char,92*92> mask{};

          for(const auto& row:rows)for(int x=row.left;x<=row.right;++x)mask[row.y*92+x]=1;

          auto contains=[&](int x,int y){return x>=0 && y>=0 && x<footprint.width && y<footprint.height && mask[y*92+x]!=0;};

          for(int x=0;x<footprint.width;++x)for(int y=0;y<footprint.height;++y)if(contains(x,y)){

            const unsigned edges=(!contains(x-1,y)?1:0)|(!contains(x+1,y)?2:0)|(!contains(x,y-1)?4:0)|(!contains(x,y+1)?8:0);

            if(edges)brushFeedback_.eraserOutline_.push_back({x-footprint.width/2,y-footprint.height/2,edges});

          }

          brushFeedback_.eraserOutlineSize_=brush.size;brushFeedback_.eraserOutlineShape_=brush.shape;key->angle=angle;key->optimized=brush.optimizedRotation;
          key->width=footprint.width;key->height=footprint.height;

        }

        const int left=p.x-key->width/2,top=p.y-key->height/2;
        const bool inside=left>=0&&top>=0&&left+key->width<=currentDocument().width()&&top+key->height<=currentDocument().height();
        if(fullEdge||inside){
          for(const auto& sample:brushFeedback_.eraserOutline_)edge(p.x+sample.x,p.y+sample.y,sample.edges);
          if(currentTools().eraser || previewMode==1){stroke();return;}
        }

      }

      std::shared_ptr<const ImageBrushStamp> imageStamp;
      if(previewImageBrush){
        const auto origin=imageBrushGeometry(*previewImageBrush,brush.size,0);
        imageStamp=cachedImageBrushStamp(*previewImageBrush,brush.size,previewAngle,brush.imagePaintMode,
                                        p.x,p.y,p.x-origin.width/2,p.y-origin.height/2);
        if(brushFeedback_.brushPreviewBatch_&&!repeatPreview&&
           std::uint64_t(imageStamp->width)*imageStamp->height<=1024*1024){
          auto retained=std::dynamic_pointer_cast<ImageBrushOutline>(getProperty("moonsprite.image-brush-outline"));
          if(!retained){retained=std::make_shared<ImageBrushOutline>();setProperty(retained);}
          const auto& doc=currentDocument();
          const int left=p.x-imageStamp->width/2,top=p.y-imageStamp->height/2;
          auto clip=gfx::Rect(0,0,imageStamp->width,imageStamp->height);
          if(!fullEdge)clip&=gfx::Rect(-left,-top,doc.width(),doc.height());
          retained->update(imageStamp,clip);
          for(const auto& point:retained->edges)edge(left+point.x,top+point.y,point.flags);
          stroke();return;
        }
      }
      std::set<std::pair<int,int>> mask;

      if(imageStamp)for(const auto& sample:imageStamp->samples)
        mask.emplace(p.x-imageStamp->width/2+sample.x,p.y-imageStamp->height/2+sample.y);

      else {const auto footprint=selectionBrushFootprint(brush,previewAngle);for(auto span:footprint.spans)for(int x=span.left;x<=span.right;++x)mask.emplace(p.x-footprint.width/2+x,p.y-footprint.height/2+span.y);}

      if(!fullEdge&&!(tileRepeatIdentity_==currentDocument().identity()&&currentView().tileRepeat!=repeat::Mode::Off))for(auto it=mask.begin();it!=mask.end();){const auto [x,y]=*it;if(x<0||y<0||x>=currentDocument().width()||y>=currentDocument().height())it=mask.erase(it);else ++it;}
      if(tileRepeatIdentity_==currentDocument().identity()&&currentView().tileRepeat!=repeat::Mode::Off){std::set<std::pair<int,int>> wrapped;for(auto [x,y]:mask){const auto local=repeat::wrap({double(x),double(y)},currentDocument().width(),currentDocument().height(),currentView().tileRepeat);if(local.x>=0&&local.y>=0&&local.x<currentDocument().width()&&local.y<currentDocument().height())wrapped.emplace(int(local.x),int(local.y));}mask=std::move(wrapped);}
      auto contains=[&](int x,int y){if(tileRepeatIdentity_==currentDocument().identity()&&currentView().tileRepeat!=repeat::Mode::Off){const auto local=repeat::wrap({double(x),double(y)},currentDocument().width(),currentDocument().height(),currentView().tileRepeat);x=int(local.x);y=int(local.y);}return mask.count({x,y})!=0;};
      for(auto [x,y]:mask)edge(x,y,(!contains(x-1,y)?1:0)|(!contains(x+1,y)?2:0)|(!contains(x,y-1)?4:0)|(!contains(x,y+1)?8:0));

      if(currentTools().eraser || previewMode==1){stroke();return;}

    }

    const auto replacements=currentDocument().brushPreview(lineStart,target,currentTools().eraser?0:ink_,brush,previewImageBrush?&*previewImageBrush:nullptr,previewAngle,brushLineBaseline(anchor),true,tileRepeatIdentity_==currentDocument().identity()?currentView().tileRepeat:repeat::Mode::Off,bool(anchor)&&(isoLineAlignmentActive()||(getProperty("moonsprite.line-direction-constraint")&&runtimePreferences_.flag("tools.balancedShiftLineEnabled"))));

    if(replacements.empty()){if(configured==3&&!outlinePass)paintBrushPreview(g,cv,true);return;}

    PixelRegion region;for(auto [i,value]:replacements)region.include(int(i%currentDocument().width()),int(i/currentDocument().width()));

    // The normal stack is point-local. Keep long, mostly empty previews out
    // of a single dense allocation and only compose tiles visible in this copy.
    const auto area=std::uint64_t(region.w)*region.h;
    const auto& document=currentDocument();
    const auto& timeline=document.displayTimeline();
    const auto& state=timeline.state();
    auto paintSample=[&](int x,int y,Pixel color,const gfx::Rect& rect){
      g.fillRect(checkerboard_.size*scale<2?checkerboard_.light:checkerboard_.at(x,y),rect);
      g.fillRect(gfx::rgba(color&255,(color>>8)&255,(color>>16)&255,color>>24),rect);
    };
    if(brushFeedback_.brushPreviewBatch_&&area>256*256&&area/8>replacements.size()&&
       !document.activeMask()&&state.groups.empty()&&!timeline.hasLinkedLayers()&&
       std::none_of(state.layers.begin(),state.layers.end(),[](const auto& layer){
         return layer.clippingMask||timeline::styleVisible(layer.layerStyles);
       })){
      constexpr int tileSize=32;
      const int width=document.width(),tileColumns=(width+tileSize-1)/tileSize;
      auto tileIndex=[&](int x,int y){return std::size_t(y/tileSize)*tileColumns+x/tileSize;};
      struct PreviewTile {
        PixelRegion region;
        std::unordered_map<std::size_t,Pixel> replacements;
        std::vector<Pixel> composed;
      };
      std::unordered_map<std::size_t,PreviewTile> tiles;
      for(const auto& [index,value]:replacements){
        const int x=int(index%width),y=int(index/width);
        if(!box(x,y).intersects(paintClip))continue;
        auto& tile=tiles[tileIndex(x,y)];tile.region.include(x,y);tile.replacements.emplace(index,value);
      }
      for(auto& [index,tile]:tiles)tile.composed=brushFeedbackComposite(document,tile.region,tile.replacements);
      // Fractional zoom can overlap projected sample boxes. Preserve the
      // original point order even though composition is partitioned by tile.
      for(const auto& [index,value]:replacements){
        const int x=int(index%width),y=int(index/width);
        const auto rect=box(x,y);
        if(!rect.intersects(paintClip))continue;
        const auto& tile=tiles.at(tileIndex(x,y));
        const auto color=tile.composed[std::size_t(y-tile.region.y)*tile.region.w+x-tile.region.x];
        paintSample(x,y,color,rect);
      }
      if(configured==3&&!outlinePass)paintBrushPreview(g,cv,true);
      return;
    }

    const auto composed=brushFeedbackComposite(currentDocument(),region,replacements);

    const bool axisAlignedPreview=!currentView().rotation.active()||
      (renderingSmoothPreview&&!std::getenv("MOONSPRITE_ROTATED_BRUSH_BATCH_REFERENCE"));
    // Port legacy solidCompositePreviewRects: group adjacent equal colors.

    // Keep fillRect's exact alpha rounding, including image-brush samples.

    // Integer zoom has disjoint boxes; fractional zoom retains scalar order.

    // The smooth rotated preview is first painted into an axis-aligned patch.
    // Equal adjacent pixels can be joined there before the unchanged rotation.
    if(brushFeedback_.brushPreviewBatch_ && axisAlignedPreview && !anchor && scale>=1 && scale==std::floor(scale) && std::uint64_t(region.w)*region.h<=256*256){

      std::vector<std::uint8_t> occupied(std::size_t(region.w)*region.h,0);

      for(auto [i,value]:replacements)occupied[(i/currentDocument().width()-region.y)*region.w+i%currentDocument().width()-region.x]=1;

      for(int y=0;y<region.h;++y)for(int x=0;x<region.w;){const auto at=std::size_t(y)*region.w+x;if(!occupied[at]){++x;continue;}

        const int first=x;const auto color=composed[at];const int checker=checkerboard_.size*scale<2?0:((region.x+x)/checkerboard_.size+(region.y+y)/checkerboard_.size)%2;

        while(++x<region.w && occupied[std::size_t(y)*region.w+x] && composed[std::size_t(y)*region.w+x]==color && (checkerboard_.size*scale<2 || ((region.x+x)/checkerboard_.size+(region.y+y)/checkerboard_.size)%2==checker)){}

        const auto left=box(region.x+first,region.y+y),right=box(region.x+x-1,region.y+y);const gfx::Rect r(left.x,left.y,right.x2()-left.x,left.h);

        if(!r.intersects(paintClip))continue;

        g.fillRect(checker?checkerboard_.dark:checkerboard_.light,r);g.fillRect(gfx::rgba(color&255,(color>>8)&255,(color>>16)&255,color>>24),r);

      }

      if(configured==3 && !outlinePass)paintBrushPreview(g,cv,true);

      return;

    }

    for(auto [i,value]:replacements){const int x=int(i%currentDocument().width()),y=int(i/currentDocument().width());auto r=box(x,y);if(!r.intersects(paintClip))continue;

      auto color=composed[std::size_t(y-region.y)*region.w+x-region.x];

      paintSample(x,y,color,r);

    }

    if(configured==3 && !outlinePass)paintBrushPreview(g,cv,true);

  }

void Editor::paintCanvasBackdrop(ui::Graphics& g) {

    g.saveClip();clipColumn(g,-1,true);UiPaintScale scale(g);

    const auto rc=uiLogical(clientBounds());const auto l=workspaceLayout(rc);

    g.fillRect(skin_["background"],rc);paintWorkLayer(g,rc);

    if(!advancedActive()&&!documentPanes_.visible()){
      ColumnChrome::paint(skin_,g,l.workspacePanel(),false);
      skin_.draw(g,"panel_content",l.workspaceContent());
    }

    if(canvasHorizontal_ && canvasHorizontal_->isVisible() && canvasVertical_->isVisible())paintScrollbarCorner(g,canvasViewport());

    g.restoreClip();

  }

void Editor::paintCanvas(ui::Graphics& g) {InteractionScope interactionScope(9,"canvas-paint");
    PaintCursorQueries cursorQueries(this);
    struct CanvasProfile {
      struct Entry {std::uint64_t calls=0;double ms=0;};std::array<Entry,10> entries{};std::filesystem::path path;
      CanvasProfile(){if(const auto value=_wgetenv(L"MOONSPRITE_INTERACTION_PROFILE")){path=value;path+=L".canvas.tsv";}}
      ~CanvasProfile(){if(path.empty())return;try{std::ofstream out(path);out<<"phase\tcalls\ttotal_ms\n";const char* names[]{"clip-setup","decoration","composite","instance-feedback","grids","brush-preview","overlays","symmetry","scene-overlays","dimensions"};for(int i=0;i<10;++i)out<<names[i]<<'\t'<<entries[i].calls<<'\t'<<entries[i].ms<<'\n';}catch(...){}}
    };
    static CanvasProfile profile;
    struct Phase {
      int index=0;bool enabled=!profile.path.empty();std::chrono::steady_clock::time_point start;
      Phase(){if(enabled)start=std::chrono::steady_clock::now();}
      void finish(){if(enabled){const auto now=std::chrono::steady_clock::now();++profile.entries[index].calls;profile.entries[index].ms+=std::chrono::duration<double,std::milli>(now-start).count();start=now;}}
      void next(int value){finish();index=value;}
      ~Phase(){finish();}
    } phase;
    struct ExtraPhase {int index;std::chrono::steady_clock::time_point start;ExtraPhase(int i):index(i){if(!profile.path.empty())start=std::chrono::steady_clock::now();}~ExtraPhase(){if(!profile.path.empty()){++profile.entries[index].calls;profile.entries[index].ms+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();}}};


    auto viewport=canvasViewport();viewport.offset(-bounds().x,-bounds().y);

    auto cv=currentView().canvas;cv.offset(-bounds().x,-bounds().y);

    g.saveClip();g.clipRect(viewport);clipColumn(g,-1,true);

    // Transparent children can replay the parent with no canvas pixels left.
    // Preserve non-paint state updates; content/cache work stays lazy until
    // an actual canvas region is exposed.
    if(g.getClipBounds().isEmpty() && !(smoke_ && _wgetenv(L"MOONSPRITE_CANVAS_EMPTY_REFERENCE"))){
      if(documentOpen_){
        if(previewPanel_)previewPanel_->checkerboard=checkerboard_;
        if(currentView().showSelectionOutline && currentDocument().selection() && !homeOpen_ && !smoke_ && !antsTimer_.isRunning())antsTimer_.start();
      }
      g.restoreClip();return;
    }

    g.fillRect(skin_["background"],viewport);

    if(!documentOpen_){g.restoreClip();return;}
    auto presentation=std::dynamic_pointer_cast<RotationPresentation>(getProperty("moonsprite.rotation-presentation"));
    if(!presentation){presentation=std::make_shared<RotationPresentation>();setProperty(presentation);}
    const auto rotationMatrix=canvasRotationMatrix();
    const bool stable=presentation->matches(currentDocument(),currentView().canvas,canvasViewport(),rotationMatrix.skMatrix());
    const bool resizingColumns=bool(documentPaneResize_)||(panelGesture_.id>=0&&panelGesture_.edges)||sizeDrag_==SizeDrag::DockWidth||sizeDrag_==SizeDrag::Timeline;
    const bool retain=currentView().rotation.active()&&!navigation_.pan_.active&&!navigation_.zoomDragging_&&!rotationDragging_&&(resizingColumns||currentDocument().active()||stable||presentation->requested);
    CanvasScreenCacheScope presentationScope(retain,navigation_.pan_.active&&!std::getenv("MOONSPRITE_ROTATION_PAN_REFERENCE"));
    presentation->ready=retain;presentation->requested=false;presentation->identity=currentDocument().identity();presentation->revision=currentDocument().revision();presentation->canvas=currentView().canvas;presentation->viewport=canvasViewport();presentation->matrix=rotationMatrix.skMatrix();
    viewport=canvasPaintViewport(viewport);g.save();g.concat(rotationMatrix);

    phase.next(1);
    {

      // Decoration remains 2x, but its origin can move by one device pixel.

      const auto frame=projectCanvasDrawingBounds(cv);
      auto drawFrame=[&](ui::Graphics& target){UiPaintScale scale(target,frame.origin());skin_.draw(target,"document_frame",gfx::Rect(-1,-1,frame.w/uiScale+2,frame.h/uiScale+2));};
      const int width=g.getInternalSurface()->width(),height=g.getInternalSurface()->height();
      const auto material=skin_.assets.patches.find("document_frame");
      if((CanvasScreenCacheScope::enabled()||currentDocument().active())&&currentView().rotation.active()&&std::uint64_t(width)*height<=4ull*1024*1024&&material!=skin_.assets.patches.end()){
        // Rotated nearest-neighbor frame tiles also change coverage when their
        // rasterization is clipped. Retain their complete screen pixels so
        // brush damage can cross the document edge without erasing the rim.
        struct FrameImage:ui::Property{
          os::SurfaceRef pixels;std::shared_ptr<const SkinBitmap> material;
          gfx::Rect frame,viewport;gfx::Point delta;SkMatrix matrix;std::array<int,4> borders{};int scale=0;
          FrameImage():ui::Property("moonsprite.rotated-frame-image"){}
        };
        auto cache=std::dynamic_pointer_cast<FrameImage>(getProperty("moonsprite.rotated-frame-image"));
        if(!cache){cache=std::make_shared<FrameImage>();setProperty(cache);}
        const auto viewport=canvasViewport().offset(-bounds().origin());
        const gfx::Point delta(g.getInternalDeltaX(),g.getInternalDeltaY());const auto matrix=g.matrix();
        const auto& patch=material->second;const std::array<int,4> borders{patch.left,patch.top,patch.right,patch.bottom};
        if(!cache->pixels||cache->pixels->width()!=width||cache->pixels->height()!=height||cache->material!=patch.bitmap||cache->frame!=frame||cache->viewport!=viewport||cache->delta!=delta||cache->matrix!=matrix.skMatrix()||cache->borders!=borders||cache->scale!=uiScale){
          if(!cache->pixels||cache->pixels->width()!=width||cache->pixels->height()!=height)cache->pixels=os::instance()->makeRgbaSurface(width,height);
          cache->pixels->clear();{ui::Graphics target(nullptr,cache->pixels,delta.x,delta.y);target.save();target.clipRect(viewport);target.setMatrix(matrix);drawFrame(target);target.restore();}
          cache->material=patch.bitmap;cache->frame=frame;cache->viewport=viewport;cache->delta=delta;cache->matrix=matrix.skMatrix();cache->borders=borders;cache->scale=uiScale;
        }
        ui::Paint over;over.blendMode(os::BlendMode::SrcOver);g.save();g.resetMatrix();g.drawSurface(cache->pixels.get(),{0,0,width,height},{-delta.x,-delta.y,width,height},os::Sampling(),&over);g.restore();
      }else drawFrame(g);


    }

    if(previewPanel_)previewPanel_->checkerboard=checkerboard_;

    phase.next(2);
    ensureContentCache();
    // Composite/upload once. Repeated copies share the immutable renderer cache.
    const auto repeated=repeat::offsets(tileRepeatIdentity_==currentDocument().identity()?currentView().tileRepeat:repeat::Mode::Off);
    for(const auto copy:repeated){const gfx::RectT<double> target(cv.x+copy.x*cv.w,cv.y+copy.y*cv.h,cv.w,cv.h);if(target.intersects(gfx::RectT<double>(viewport))){
      renderer_.draw(g,target,canvasScale(),checkerboard_.light,checkerboard_.dark,checkerboard_.size,currentView().zoom<1);
      auto textCanvas=cv;
      textCanvas.offset(copy.x*cv.w,copy.y*cv.h);
      paintTextPlacement(g,textCanvas);
    }}

    phase.next(3);
    if(!documentPanePainting_||activeSession_==projects_[activeProject_])paintFreeTileInstanceFeedback(g,cv);
    // legacy canvas-render-guides.ts: committed composite remains unchanged.
    if(canvasResizePreview_&&canvasResizeIdentity_==currentDocument().identity()&&canvasResizeRevision_==currentDocument().revision()){
      const auto v=*canvasResizePreview_;const double z=canvasScale();auto coord=[](double n){return int(std::clamp(std::floor(n+.5),-10000000.,10000000.));};
      const int left=coord(cv.x-double(v[2])*z),top=coord(cv.y-double(v[3])*z),right=coord(cv.x+(double(v[0])-v[2])*z),bottom=coord(cv.y+(double(v[1])-v[3])*z);const gfx::Rect proposed(left,top,std::max(1,right-left),std::max(1,bottom-top));
      auto difference=[](gfx::Rect a,gfx::Rect b){std::vector<gfx::Rect> result;auto overlap=a.createIntersection(b);if(overlap.isEmpty()){result.push_back(a);return result;}auto add=[&](gfx::Rect r){if(!r.isEmpty())result.push_back(r);};add({a.x,a.y,a.w,overlap.y-a.y});add({a.x,overlap.y2(),a.w,a.y2()-overlap.y2()});add({a.x,overlap.y,overlap.x-a.x,overlap.h});add({overlap.x2(),overlap.y,a.x2()-overlap.x2(),overlap.h});return result;};
      const auto exposed=difference(proposed,cv),clipped=difference(cv,proposed);const double cell=checkerboard_.size*z;
      for(auto area:exposed){area&=viewport;if(area.isEmpty())continue;g.saveClip();g.clipRect(area);g.fillRect(checkerboard_.light,area);if(cell>=2){const int firstX=int(std::floor((area.x-cv.x)/cell)),lastX=int(std::ceil((area.x2()-cv.x)/cell)),firstY=int(std::floor((area.y-cv.y)/cell)),lastY=int(std::ceil((area.y2()-cv.y)/cell));for(int y=firstY;y<lastY;++y)for(int x=firstX;x<lastX;++x)if((x+y)%2){const int x0=coord(cv.x+x*cell),y0=coord(cv.y+y*cell),x1=coord(cv.x+(x+1)*cell),y1=coord(cv.y+(y+1)*cell);g.fillRect(checkerboard_.dark,{x0,y0,x1-x0,y1-y0});}}g.restoreClip();}
      for(const auto& areas:{exposed,clipped})for(auto area:areas){area&=viewport;if(!area.isEmpty())g.fillRect(gfx::rgba(0,0,0,115),area);}
      Pixel packed=0xffff0000;parsePaletteHex(runtimePreferences_.get("appearance.canvasResizeColor"),packed);const auto color=gfx::rgba(packed&255,(packed>>8)&255,(packed>>16)&255,packed>>24);
      // The exposed checker/mask can cover the committed frame. Restore the
      // same skin border used by the normal canvas; blue belongs to the draft.
      {const auto frame=projectCanvasDrawingBounds(cv);const int w=(frame.w/uiScale+2)*uiScale,h=(frame.h/uiScale+2)*uiScale;const gfx::Rect outer(frame.x-uiScale,frame.y-uiScale,w,h);for(const auto strip:{gfx::Rect(outer.x,outer.y,w,uiScale),gfx::Rect(outer.x,outer.y2()-uiScale,w,uiScale),gfx::Rect(outer.x,outer.y,uiScale,h),gfx::Rect(outer.x2()-uiScale,outer.y,uiScale,h)}){g.saveClip();g.clipRect(strip);{UiPaintScale scale(g,frame.origin());skin_.draw(g,"document_frame",gfx::Rect(-1,-1,frame.w/uiScale+2,frame.h/uiScale+2));}g.restoreClip();}}
      gfx::Path guides;for(int x:{proposed.x,proposed.x2()})guides.moveTo(float(x)+.5f,float(viewport.y)).lineTo(float(x)+.5f,float(viewport.y2()));for(int y:{proposed.y,proposed.y2()})guides.moveTo(float(viewport.x),float(y)+.5f).lineTo(float(viewport.x2()),float(y)+.5f);ui::Paint paint(color);paint.style(ui::Paint::Stroke);paint.strokeWidth(2);paint.antialias(true);g.drawPath(guides,paint);
    }

    if(tweenEndpointImage_&&tweenEndpointIdentity_==currentDocument().identity()&&tweenEndpointRevision_==currentDocument().revision()){
      const double z=canvasScale();const int x=int(std::floor(cv.x+tweenEndpointX_*z+.5)),y=int(std::floor(cv.y+tweenEndpointY_*z+.5));ui::Paint ghost(gfx::rgba(255,255,255,102));ghost.blendMode(os::BlendMode::SrcOver);g.saveClip();g.clipRect(canvasViewport());g.drawSurface(tweenEndpointImage_.get(),{0,0,tweenEndpointImage_->width(),tweenEndpointImage_->height()},{x,y,std::max(1,int(std::floor(tweenEndpointImage_->width()*z+.5))),std::max(1,int(std::floor(tweenEndpointImage_->height()*z+.5)))},os::Sampling(),&ghost);g.restoreClip();
    }


    // A hover paint can run before the queued middle-down reaches the editor.
    const bool showBrushFeedback=!navigation_.pan_.active&&!getProperty("moonsprite.pane-middle-pan")&&
      !(GetAsyncKeyState(VK_MBUTTON)&0x8000);
    const auto baseCanvas=cv;const bool textGuide=textCreating_||textBoxGuideVisible(currentDocument());
    for(const auto copy:repeated){
    cv=baseCanvas;cv.offset(copy.x*baseCanvas.w,copy.y*baseCanvas.h);
    if(!cv.intersects(viewport))continue;
    phase.next(4);
    if(currentDocument().showCustomGrid()){

      Pixel packed=0xffff0000;parsePaletteHex(runtimePreferences_.get("appearance.gridColor"),packed);const auto color=gfx::rgba(packed&255,(packed>>8)&255,(packed>>16)&255,packed>>24);const auto settings=currentDocument().customGrid();

      auto clip=canvasPaintViewport(g.getClipBounds());clip&=projectCanvasDrawingBounds(cv);g.saveClip();g.clipRect(clip);

      for(double x:gridLinePositions(settings.x,settings.width,std::max(0.,(clip.x-cv.x)/canvasScale()),std::min(double(currentDocument().width()),(clip.x2()-cv.x)/canvasScale()),currentView().zoom))g.fillRect(color,gfx::Rect(int(std::floor(cv.x+x*canvasScale()+.5)),clip.y,1,clip.h));

      for(double y:gridLinePositions(settings.y,settings.height,std::max(0.,(clip.y-cv.y)/canvasScale()),std::min(double(currentDocument().height()),(clip.y2()-cv.y)/canvasScale()),currentView().zoom))g.fillRect(color,gfx::Rect(clip.x,int(std::floor(cv.y+y*canvasScale()+.5)),clip.w,1));g.restoreClip();

    }

    if(currentDocument().showPixelGrid()&&shouldRenderPixelGrid(currentView().zoom)){

      Pixel packed=0x8f5c4d45;parsePaletteHex(runtimePreferences_.get("appearance.pixelGridColor"),packed);const auto color=gfx::rgba(packed&255,(packed>>8)&255,(packed>>16)&255,packed>>24);

      const auto clip=canvasPaintViewport(g.getClipBounds()).createIntersection(projectCanvasDrawingBounds(cv));g.saveClip();g.clipRect(projectCanvasDrawingBounds(cv));

      for(int x:pixelGridLines(cv.x,canvasScale(),currentDocument().width(),clip.x,clip.x2()))g.fillRect(color,gfx::Rect(x,clip.y,1,clip.h));

      for(int y:pixelGridLines(cv.y,canvasScale(),currentDocument().height(),clip.y,clip.y2()))g.fillRect(color,gfx::Rect(clip.x,y,clip.w,1));g.restoreClip();

    }

    if(currentView().isoViewEnabled)paintIsometricGuides(g,cv);
    phase.next(5);
    if(showBrushFeedback&&(!documentPanePainting_||activeSession_==projects_[activeProject_])){
    if(currentDocument().activeMaskId().empty() && currentDocument().layer().kind=="free-tile"){
      // The legacy preview placements render the same local replacement in
      // every visible repeat copy without changing shared source resources.
      // cv is already the current repeat copy in the enclosing overlay loop.
      g.saveClip();g.clipRect(projectCanvasDrawingBounds(cv));if(currentDocument().freeTilePaintMode())paintFreeTilePlacementPreview(g,cv);else paintBrushPreview(g,cv);g.restoreClip();
    }else paintBrushPreview(g,cv);
    }
    phase.next(6);

    if(symmetryHas(currentDocument().symmetryAxes)){
      ExtraPhase symmetryProfile(7);

      const auto c=currentDocument().symmetryCenter();const auto a=currentDocument().symmetryAxes;const double scale=canvasScale();

      const auto color=gfx::rgba(symmetryColor_&255,(symmetryColor_>>8)&255,(symmetryColor_>>16)&255,symmetryColor_>>24);

      auto draw=[&](double x,double y){if(x<0 || y<0 || x>currentDocument().width() || y>currentDocument().height())return;g.fillRect(color,gfx::Rect(int(std::round(cv.x+x*scale)),int(std::round(cv.y+y*scale)),symmetryThickness_,symmetryThickness_));};

      const auto clip=canvasPaintViewport(g.getClipBounds());

      // A sample extends to the right/bottom by the configured thickness.

      // Preserve original sample coordinates/order; skip only invisible samples.

      const int firstX=symmetryClip_?std::max(0.,clip.x-cv.x-symmetryThickness_):0,lastX=symmetryClip_?std::min(cv.w,clip.x2()-cv.x):cv.w;

      const int firstY=symmetryClip_?std::max(0.,clip.y-cv.y-symmetryThickness_):0,lastY=symmetryClip_?std::min(cv.h,clip.y2()-cv.y):cv.h;

      if(symmetryClip_ && symmetryThickness_==1 && !currentView().rotation.active()){
        // Samples within one axis do not overlap. Batch each axis separately
        // so translucent crossings retain their original repeated blending.
        std::array<gfx::Path,4> axes;
        auto sample=[&](int axis,double x,double y){if(x<0||y<0||x>currentDocument().width()||y>currentDocument().height())return;axes[axis].rect({int(std::round(cv.x+x*scale)),int(std::round(cv.y+y*scale)),1,1});};
        if(a.horizontal||a.rotational||a.diagonalDown||a.diagonalUp)for(int x=firstX;x<=lastX;++x){const double px=x/scale;if(a.horizontal||a.rotational)sample(0,px,c.y);if(a.diagonalDown)sample(1,px,px+c.y-c.x);if(a.diagonalUp)sample(2,px,c.x+c.y-px);}
        if(a.vertical||a.rotational)for(int y=firstY;y<=lastY;++y)sample(3,c.x,y/scale);
        ui::Paint paint(color);paint.style(ui::Paint::Fill);paint.antialias(false);
        for(auto& axis:axes)if(!axis.isEmpty())g.drawPath(axis,paint);
      }else{
        if(a.horizontal||a.rotational||a.diagonalDown||a.diagonalUp)for(int x=firstX;x<=lastX;++x){const double px=x/scale;if(a.horizontal||a.rotational)draw(px,c.y);if(a.diagonalDown)draw(px,px+c.y-c.x);if(a.diagonalUp)draw(px,c.x+c.y-px);}
        if(a.vertical||a.rotational)for(int y=firstY;y<=lastY;++y)draw(c.x,y/scale);
      }

    }

    if((!documentPanePainting_||activeSession_==projects_[activeProject_]) && currentTools().selectionTool && currentTools().selectionKind==5 && selectionDragging_ && selectionBrushPointer_ && canvasOwnsPointer(*selectionBrushPointer_) && !currentTools().eyedropperTool && !eyedropperHeld_ && !eyedropperGesture_.active() && !spaceHeld_ && !currentTools().handTool && ((selectionDragging_ && !selectionBoxDragging_) || transformHit(*selectionBrushPointer_).empty())){const auto pointer=*selectionBrushPointer_;if((selectionDragging_ && !selectionBoxDragging_) || selectionHit(pointer)==0){SelectionBrushStroke coverage;const auto p=canvasPoint(pointer);coverage.collect(currentDocument().width(),currentDocument().height(),{p.x,p.y},{p.x,p.y},withOptimizedBrushRotation(currentTools().brushProfiles[0],runtimePreferences_.flag("tools.optimizedRotationEnabled")),int(currentTools().pencilImageBrushAngle),tileRepeatIdentity_==currentDocument().identity()?currentView().tileRepeat:repeat::Mode::Off);if(canvasScale()<1||std::getenv("MOONSPRITE_SELECTION_COVERAGE_REFERENCE")){auto combined=selectionBrushStroke_;combined.visited.insert(coverage.visited.begin(),coverage.visited.end());combined.outsidePreview.insert(coverage.outsidePreview.begin(),coverage.outsidePreview.end());drawSelectionBrushCoverage(g,combined,currentDocument().width(),currentDocument().height(),tileRepeatIdentity_==currentDocument().identity()?currentView().tileRepeat:repeat::Mode::Off,cv,canvasScale());}else{for(auto it=coverage.visited.begin();it!=coverage.visited.end();)if(selectionBrushStroke_.visited.count(*it))it=coverage.visited.erase(it);else ++it;for(auto it=coverage.outsidePreview.begin();it!=coverage.outsidePreview.end();)if(selectionBrushStroke_.outsidePreview.count(*it))it=coverage.outsidePreview.erase(it);else ++it;const auto mode=tileRepeatIdentity_==currentDocument().identity()?currentView().tileRepeat:repeat::Mode::Off;drawSelectionBrushCoverage(g,selectionBrushStroke_,currentDocument().width(),currentDocument().height(),mode,cv,canvasScale());drawSelectionBrushCoverage(g,coverage,currentDocument().width(),currentDocument().height(),mode,cv,canvasScale());}}}

    if(!documentPanePainting_||activeSession_==projects_[activeProject_]){
    if(showBrushFeedback){
      g.saveClip();g.clipRect(projectCanvasDrawingBounds(cv));paintAirbrushPreview(g,cv);g.restoreClip();
      paintLiquifyPreview(g,cv);
    }
    if(currentDocument().gradientActive()){Pixel packed=0xffff0000;parsePaletteHex(runtimePreferences_.get("tools.gradientLineColor.Color"),packed);auto guide=gradientSpec_;guide.radial=currentTools().gradientRadial;g.saveClip();g.clipRect(projectCanvasDrawingBounds(cv));drawGradientGuide(g,guide,cv,canvasScale(),gfx::rgba(packed&255,(packed>>8)&255,(packed>>16)&255,packed>>24),runtimePreferences_.flag("tools.gradientLineVisible"),gradientPending_);g.restoreClip();}


    if(runtimePreferences_.flag("tools.alignmentGuidesVisible") && (selectionDragging_ || floatingDragging_ || moveDragging_) && !alignmentGuides_.empty()){
      const gfx::Rect boundary(cv.x,cv.y,int(std::ceil(currentDocument().width()*canvasScale())),int(std::ceil(currentDocument().height()*canvasScale())));
      g.saveClip();g.clipRect(boundary);const auto color=gfx::rgba(41,121,255,230);
      for(auto guide:alignmentGuides_){if(guide.axis=='x' && guide.position>=0 && guide.position<=currentDocument().width()){const int x=int(std::floor(cv.x+guide.position*canvasScale()+.5))-(guide.position==currentDocument().width()?1:0);g.fillRect(color,gfx::Rect(x,boundary.y,1,boundary.h));}else if(guide.axis=='y' && guide.position>=0 && guide.position<=currentDocument().height()){const int y=int(std::floor(cv.y+guide.position*canvasScale()+.5))-(guide.position==currentDocument().height()?1:0);g.fillRect(color,gfx::Rect(boundary.x,y,boundary.w,1));}}
      g.restoreClip();
    }
    paintMoveFeedback(g,cv);
    paintSelectionFeedback(g,cv,viewport);
    }

    if(!textGuide)paintSelectionAnts(g,cv,viewport,antsOffset_);

    // Legacy useCanvasSelectionOverlay: one union outline for selected free
    // instances, below an explicit pixel selection and hidden during playback.
    if(currentView().showSelectionOutline&&!currentDocument().selection()&&!currentPlayback().playing){
      PixelRegion selected;for(const auto& id:currentDocument().selectedFreeTileInstances())if(const auto b=currentDocument().freeTileInstanceBounds(id)){selected.include(b->x,b->y);selected.include(b->x+b->w-1,b->y+b->h-1);}
      if(selected.w>0&&selected.h>0){Pixel packed=0xffff0000;parsePaletteHex(runtimePreferences_.get("appearance.freeTileInstanceOutlineColor.Color"),packed);const auto color=gfx::rgba(packed&255,(packed>>8)&255,(packed>>16)&255,packed>>24);const auto coord=[](double n){return int(std::clamp(std::floor(n+.5),-10000000.,10000000.));};const int left=coord(cv.x+selected.x*canvasScale()),top=coord(cv.y+selected.y*canvasScale()),right=coord(cv.x+(selected.x+selected.w)*canvasScale()),bottom=coord(cv.y+(selected.y+selected.h)*canvasScale());g.drawRect(color,{left,top,std::max(1,right-left),std::max(1,bottom-top)});}
    }

    if(currentView().showSelectionOutline && currentDocument().selection() && !homeOpen_ && !smoke_ && !antsTimer_.isRunning())antsTimer_.start();

    if(currentTools().selectionTool && !selectionDragging_){if(auto target=selectionControlTarget()){for(auto uv:std::array<TransformPoint,8>{{{0,0},{.5,0},{1,0},{0,.5},{1,.5},{0,1},{.5,1},{1,1}}}){if(currentView().freeTransform && (uv.x==.5 || uv.y==.5))continue;auto p=transformPoint(*target,uv.x,uv.y);const int x=int(std::round(cv.x+p.x*canvasScale())),y=int(std::round(cv.y+p.y*canvasScale()));g.fillRect(gfx::rgba(0,0,0,255),gfx::Rect(x-5,y-5,10,10));g.fillRect(gfx::rgba(255,255,255,255),gfx::Rect(x-3,y-3,6,6));}}}

    if((drawingAnchorActive()&&currentView().drawingAnchorVisible) || (currentDocument().selection() && currentView().selectionPivotVisible && !currentView().freeTransform && !selectionDragging_)){const auto p=drawingAnchorActive()&&currentView().drawingAnchorVisible?drawingAnchorPoint():selectionPivotPoint();const auto point=gfx::Point(int(std::round(cv.x+p.x*canvasScale())),int(std::round(cv.y+p.y*canvasScale())));UiPaintScale scale(g,point-gfx::Point(9,9));toolIcons_.draw(g,"selection-pivot",gfx::Rect(0,0,9,9),true);}

    }
    cv=baseCanvas;
    {
    ExtraPhase sceneOverlayProfile(8);
    if(!documentPanePainting_||activeSession_==projects_[activeProject_])paintTextBox(g,cv);
    g.restore();
    paintSelectionSizeInfo(g,canvasViewport());
    paintSliceOverlay(g);CanvasReferenceController::paint(*this,g);paintViewRotationIndicator(g);paintKeyDisplay(*this,g);
    }
    // Pane chrome stays fixed while the artwork pans, zooms, or rotates.
    {
      ExtraPhase dimensionsProfile(9);
      const auto dimensions=canvasDimensionsText(currentDocument(),&currentView().rotation);
      const auto ink=font_.inkBounds(dimensions);
      auto label=canvasDimensionsBounds(font_,currentDocument(),canvasViewport(),&currentView().rotation);label.offset(-bounds().origin());
      struct DimensionMask final:ui::Property{
        std::u32string text;
        sk_sp<SkImage> image;
        int scale=0;
        bool systemFont=false;
        DimensionMask():ui::Property("moonsprite.dimension-mask"){}
      };
      auto cache=std::dynamic_pointer_cast<DimensionMask>(getProperty("moonsprite.dimension-mask"));
      if(!cache){cache=std::make_shared<DimensionMask>();setProperty(cache);}
      if(!cache->image||cache->text!=dimensions||cache->scale!=uiScale||cache->systemFont!=usesUiSystemFont()){
        auto mask=os::instance()->makeRgbaSurface(std::max(1,label.w),std::max(1,label.h));
        mask->clear();
        {
          ui::Graphics glyph(mask);
          UiPaintScale scale(glyph);
          font_.draw(glyph,dimensions,-ink.x,-ink.y,gfx::rgba(255,255,255));
        }
        cache->image=SkImages::RasterFromBitmap(static_cast<os::SkiaSurface*>(mask.get())->bitmap());
        cache->text=dimensions;
        cache->scale=uiScale;
        cache->systemFont=usesUiSystemFont();
      }
      drawCanvasAdaptiveMask(g,cache->image,{float(label.x),float(label.y),float(label.w),float(label.h)});
    }

    if(!documentPanePainting_||activeSession_==projects_[activeProject_])paintPaintingPointer(g);
    if(paletteMousePosition_&&!documentPanePainting_){
      const auto pointer=*paletteMousePosition_-bounds().origin();const int reach=int(std::ceil(32*std::max(double(uiScale),preferredCursorScale())));
      if(g.getClipBounds().intersects({pointer.x-reach,pointer.y-reach,reach*2+1,reach*2+1})){
        const auto plan=paintingPointerPlan(*paletteMousePosition_,cursorAt(*paletteMousePosition_));if(plan.visible&&plan.native){setProperty(std::make_shared<PointerPreviewBacking>(g.getInternalSurface()));updateNavigationCursor();removeProperty("moonsprite.pointer-preview-backing");}
      }
    }
    g.restoreClip();

  }

void Editor::onPaint(ui::PaintEvent& ev) {

    auto& g=*ev.graphics();
    struct CurrentWindowClip{ui::Graphics& graphics;~CurrentWindowClip(){graphics.restoreClip();}} currentClip{g};
    g.saveClip();
    if(!ev.isTransparentBg() && g.display()==display() && g.getInternalSurface()==display()->backLayer()->surface().get()){
      gfx::Region visible;getDrawableRegion(visible,ui::Widget::kCutTopWindowsAndUseChildArea);
      visible.offset(-bounds().origin());g.clipRegion(visible);
      if(g.getClipBounds().isEmpty())return;
    }
    if(ui_motion::EmbeddedEntranceLayer::partitionSurface(*this,ui_motion::workspaceEntranceKey,g,skin_["background"],[this,&ev](ui::Graphics& target){ui::PaintEvent routed(this,&target);routed.setTransparentBg(ev.isTransparentBg());onPaint(routed);}))return;
    // Opaque dialog pixels replace the editor. Transparent child background
    // requests inside the form must not recompose the artwork underneath it.
    bool touchesModal=false;
    if(pending_!=Pending::None&&(!modalSurface_||modalSurface_->isVisible())){
      auto modal=dialogDisplayBounds();modal.offset(-bounds().origin());
      const auto damage=g.getClipBounds();
      if(modal.contains(damage)){paintDialog(g);return;}
      touchesModal=modal.intersects(damage);
    }
    // Bounded opt-in evidence for transparent-child parent background replays.
    struct ReplayTrace {
      std::filesystem::path path;
      struct Sample{std::uint64_t calls=0;double total=0,maximum=0;};
      std::map<std::tuple<bool,int,int,int,int>,Sample> clips;
      ReplayTrace(){if(const auto value=_wgetenv(L"MOONSPRITE_REPAINT_TRACE"))path=value;}
      ~ReplayTrace(){if(path.empty())return;try{std::ofstream out(path);out<<"background\tx\ty\tw\th\tcalls\ttotal_ms\tmax_ms\n";for(const auto& item:clips){const auto& [bg,x,y,w,h]=item.first;out<<bg<<'\t'<<x<<'\t'<<y<<'\t'<<w<<'\t'<<h<<'\t'<<item.second.calls<<'\t'<<item.second.total<<'\t'<<item.second.maximum<<'\n';}}catch(...){}}
    };
    static ReplayTrace replayTrace;
    struct ReplayDuration {
      ReplayTrace::Sample* sample=nullptr;
      std::chrono::steady_clock::time_point start;
      ~ReplayDuration(){if(!sample)return;const auto ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();++sample->calls;sample->total+=ms;sample->maximum=std::max(sample->maximum,ms);}
    } replayDuration;
    if(!replayTrace.path.empty()){
      const auto r=g.getClipBounds();const auto key=std::make_tuple(ev.isTransparentBg(),r.x,r.y,r.w,r.h);
      if(replayTrace.clips.size()<4096 || replayTrace.clips.count(key)){replayDuration.sample=&replayTrace.clips[key];replayDuration.start=std::chrono::steady_clock::now();}
    }
    struct AdvancedNoticePaint{Editor& e;ui::Graphics& g;~AdvancedNoticePaint(){e.paintAdvancedNotice(g);}} advancedNoticePaint{*this,g};

    // Like legacy's requestDrawRef, invalidations share the existing drawing

    // scheduler. Pan requests only the viewport and reuses composed content.

    // Opaque document surfaces repaint their own canvas. A dirty brush/scroll
    // rectangle covered by one must not redraw every underlying panel first.
    if(!homeOpen_&&!touchesModal){
      const auto damage=gfx::Rect(g.getClipBounds()).offset(bounds().origin());
      for(auto child:children())if(child->isVisible()&&child->getProperty("moonsprite.document-pane-surface")&&child->bounds().contains(damage)){
       if(ev.isTransparentBg())paintDocumentPanes(g);
       return;
      }
    }
    bool coveredByFloatingDocument=false;
    if(!documentPanes_.floating.empty()){
      const auto damage=gfx::Rect(g.getClipBounds()).offset(bounds().origin());
      for(const auto& pane:documentPanes_.floating){const auto& r=pane.initial;if(gfx::Rect(int(r.left),int(r.top),int(r.width),int(r.height)).intersects(damage)){coveredByFloatingDocument=true;break;}}
    }
    if(!homeOpen_ && !touchesModal&&!coveredByFloatingDocument&&
       (documentPanes_.floating.empty()||!std::getenv("MOONSPRITE_FLOAT_PAN_REFERENCE"))){

      const auto ll=columnLayout(uiLogical(clientBounds()),2);
      const auto damage=g.getClipBounds();
      const auto timelineArea=timelineScrollPaintBounds(ll);
      const bool timelineDamage=timelineArea.contains(damage)&&columnShown(2)&&!columnFloating(2);
      if(timelineDamage&&!ev.isTransparentBg()){paintTimelineCached(g,ll,timelineArea);return;}

      bool coveredByColumn=false;
      for(int id=0;id<panels::columnCount;++id)if(columnShown(id)&&columnFloating(id)){
        auto frame=toDisplay(columnFrame(id));frame.offset(-bounds().origin());
        if(frame.intersects(damage)){coveredByColumn=true;break;}
      }
      if(timelineDamage&&!coveredByColumn){paintTimelineCached(g,ll,timelineArea);return;}

      auto full=documentWorkspaceViewport();full.offset(-bounds().origin());full.enlarge(uiScale);
      if(!coveredByColumn && full.contains(damage)) {
        // paintCanvas supplies the opaque viewport background itself. Avoid
        // repainting the workspace skin underneath every captured pan frame.
        auto canvasArea=canvasViewport();canvasArea.offset(-bounds().origin());
        if(!canvasArea.contains(damage)||std::getenv("MOONSPRITE_PAN_BACKDROP_REFERENCE"))paintCanvasBackdrop(g);
        paintDocumentPanes(g);paintEyedropperLens(g);return;
      }

      const auto layout=workspaceLayout(uiLogical(clientBounds()));

      const auto options=uiPhysical(gfx::Rect(layout.workX,optionsTop(),layout.workW,Layout::optionsHeight));

      if(advancedMode_!=2 && options.contains(g.getClipBounds())){g.saveClip();clipColumn(g,-1,true);UiPaintScale scale(g);g.fillRect(skin_["background"],uiLogical(clientBounds()));paintWorkLayer(g,uiLogical(clientBounds()));g.restoreClip();return;}

      auto status=statusBounds();status.offset(-bounds().origin());

      if(!advancedActive() && status.contains(g.getClipBounds())){UiPaintScale scale(g);g.fillRect(skin_["background"],uiLogical(clientBounds()));paintWorkLayer(g,uiLogical(clientBounds()));paintStatusText(g);return;}

    }

    if(homeOpen_)paintHome(g);else{paintChrome(g,ev.isTransparentBg());paintTimelineGrid(g);paintDocumentPanes(g);paintEyedropperLens(g); }

  }

void Editor::paintDockFeedback(ui::Graphics& g) {
    if(advancedActive())return;

    const auto& d=panelGesture_;if(d.id<0 || !d.moved || d.edges || d.before.groups[d.before.groupOf(d.id)].dock==panels::Dock::Floating)return;

    UiPaintScale scale(g);

    if(d.confirmed.group>=0 || d.confirmed.dock!=panels::Dock::Floating){

      auto r=d.confirmed.preview;const auto color=skin_["accent"];

      g.fillRect(gfx::rgba(gfx::getr(color),gfx::getg(color),gfx::getb(color),88),gfx::Rect(r.x,r.y,r.w,r.h));

    }

    const auto& caption=dockingTabs_[d.id]->caption;const auto ink=font_.inkBounds(caption);

    const auto ghost=dockGhostRect();skin_.draw(g,"panel_tab_active",ghost);

    font_.draw(g,caption,ghost.x+5-ink.x,ghost.y+4,skin_["text"]);

  }

}

namespace moon::editor {
void Editor::copyEditorClipboard(bool cut){
 try{if(paletteFocused_){if(!cut)copyPaletteColors();return;}if(!currentView().frameSelection&&currentDocument().freeTileInstanceView()&&(!currentDocument().selection()||(freeTileInstancesPanel_&&freeTileInstancesPanel_->clipboardScope()))){auto clipboard=currentDocument().copyFreeTileInstances();if(!clipboard)return;freeTileInstanceClipboard_=std::move(clipboard);pixelClipboard_.captureStructuredCopyBaseline();layerClipboardSnapshot_.reset();celClipboardSnapshot_={};frameClipboardSnapshot_={};pixelClipboard_.clear();currentDocument().clearMaskClipboard();if(cut)currentDocument().deleteFreeTileInstances(currentDocument().selectedFreeTileInstances());refresh();return;}if(currentView().frameSelection&&currentView().maskSlots.empty()&&!celClipboardContext()){if(cut)cutTimelineFrames();else copyTimelineFrames();return;}if(currentDocument().hasTilemapContent()&&currentDocument().layer().kind!="free-tile"&&currentDocument().selection()&&!mixedPixelCopyContext(cut))throw std::runtime_error("瓦片文档当前支持整图层、图层组、整帧与整单元格剪贴板");if(!selectionCommandOverride_&&!currentView().maskSlots.empty()){freeTileInstanceClipboard_.reset();copyMaskTimeline(cut);return;}if(!selectionCommandOverride_&&celClipboardContext()){if(cut)cutTimelineCels();else copyTimelineCels();return;}if(currentDocument().selection()){copySelectionPixels(cut);return;}if(!currentView().maskSlots.empty()){freeTileInstanceClipboard_.reset();copyMaskTimeline(cut);return;}currentDocument().clearMaskClipboard();if(celClipboardContext()){if(cut)cutTimelineCels();else copyTimelineCels();return;}if(currentView().frameSelection){if(cut)cutTimelineFrames();else copyTimelineFrames();return;}
 if(cut&&!currentDocument().canDeleteSelectedLayers())return;auto snapshot=currentDocument().copyLayerClipboard();freeTileInstanceClipboard_.reset();layerClipboardSnapshot_=std::move(snapshot);if(layerClipboardSnapshot_){std::vector<SelectionMask> rectangles;for(const auto& cel:layerClipboardSnapshot_->cels)if(cel.frameId==currentDocument().frame().id&&cel.surface){const auto& surface=*cel.surface;rectangles.push_back({surface.offsetX,surface.offsetY,surface.width,surface.height,{}});}pixelClipboard_.captureLayerCopyBaseline(new_document::layerSize(rectangles));celClipboardSnapshot_={};frameClipboardSnapshot_={};pixelClipboard_.clear();if(cut)currentDocument().deleteSelectedLayers();}refresh();}catch(const std::exception& e){showSaveError(e);}
}
void Editor::pasteEditorClipboard(){try{if(!paletteFocused_&&!currentDocument().activeMaskId().empty()){pasteSelectionPixels();return;}if(!paletteFocused_){const int target=runtimePreferences_.index("editing.pasteTarget.Select");if(target==1){menuCommands_.invoke("pasteAsNewLayer");return;}if(target==2){pasteAsNewDocument();return;}}if(!paletteFocused_&&(freeTileInstanceClipboard_||layerClipboardSnapshot_||hasApplicationCelClipboard()||hasApplicationFrameClipboard())){const auto external=pixelClipboard_.readSystemSelection();if(!pixelClipboard_.preferStructuredCopy(external)){{struct RestoreFrameScope{bool& current;bool before;~RestoreFrameScope(){current=before;}}restore{currentView().frameSelection,currentView().frameSelection};currentView().frameSelection=false;pasteSelectionPixels();}refresh();return;}}if(!paletteFocused_&&!freeTileInstanceClipboard_&&!layerClipboardSnapshot_&&!hasApplicationCelClipboard()&&!hasApplicationFrameClipboard()&&!currentDocument().hasMaskClipboard()&&currentDocument().layer().kind=="free-tile"&&currentDocument().activeMaskId().empty()){pasteSelectionPixels();return;}if(!paletteFocused_&&!currentDocument().selection()&&!layerClipboardSnapshot_&&!hasApplicationCelClipboard()&&!hasApplicationFrameClipboard()&&currentDocument().hasMaskClipboard()&&(!currentView().maskSlots.empty()||!currentDocument().timelineSelection().cels.empty())){
 bool external=false;if(GetClipboardSequenceNumber()!=currentDocument().maskClipboardSequence())try{external=bool(pixelClipboard_.read());}catch(...){}
 if(external){pasteSelectionPixels();return;}if(!currentView().maskSlots.empty()){const auto target=currentView().maskSlots.back();pasteMaskTimeline(target.first,target.second);return;}const auto* c=currentDocument().timeline().findCelById(currentDocument().timelineSelection().cels.back());if(c){pasteMaskTimeline(c->layerId,c->frameId);return;}}
 if(celClipboardContext()&&hasApplicationCelClipboard()&&(!applicationCelSelectionOnly()||currentDocument().layer().kind.empty())){pasteTimelineCels();return;} if(!paletteFocused_&&currentView().frameSelection&&hasApplicationFrameClipboard()&&currentView().maskSlots.empty()&&!celClipboardContext()){pasteTimelineFrames();return;} if(mixedPixelPasteContext()){pasteSelectionPixels();return;}if(currentDocument().hasTilemapContent()&&!paletteFocused_&&(!currentDocument().activeMaskId().empty()||!(freeTileInstanceClipboard_&&currentDocument().layer().kind=="free-tile"&&currentDocument().layer().freeTiles&&currentDocument().freeTileCel().freeTiles&&currentDocument().activeMaskId().empty())&&!(layerClipboardSnapshot_||(celClipboardContext()?!currentDocument().active()&&!currentDocument().selection()&&hasApplicationCelClipboard()&&!applicationCelSelectionOnly():currentView().frameSelection&&hasApplicationFrameClipboard()))))throw std::runtime_error("瓦片文档当前支持整图层、图层组、整帧与整单元格剪贴板");if(paletteFocused_){pastePaletteColors();return;}if(!currentDocument().activeMaskId().empty()){pasteSelectionPixels();return;}if(freeTileInstanceClipboard_&&currentDocument().layer().kind=="free-tile"&&currentDocument().layer().freeTiles&&currentDocument().freeTileCel().freeTiles&&currentDocument().activeMaskId().empty()){currentDocument().pasteFreeTileInstances(*freeTileInstanceClipboard_);selectionPropertiesActive_=false;currentView().freeTransform=false;currentView().pivot.reset();refresh();return;}if(layerClipboardSnapshot_){currentDocument().pasteLayerClipboard(*layerClipboardSnapshot_);currentView().virtualSlots.clear();currentView().virtualAnchor.reset();refresh();return;}if(celClipboardContext()){pasteTimelineCels();return;}if(currentView().frameSelection){pasteTimelineFrames();return;}pasteSelectionPixels();}catch(const std::exception& e){showSaveError(e);}}
}

namespace moon::editor {
void Editor::smokeMaskSelectionClipboard(){
 smoke_=true;homeOpen_=false;documentOpen_=true;paletteFocused_=false;currentView().frameSelection=false;currentPlayback().playing=false;replaceDocumentForSmoke(Document(4,2));currentDocument().fillSelectionOrCanvas(0xff112233);const auto cel=currentDocument().pixels();const auto owner=currentDocument().layer().id,frame=currentDocument().frame().id;auto require=[](bool ok,const char* text){if(!ok)throw std::runtime_error(text);};
 require(currentDocument().createAttachedMask(owner,frame),"Mask clipboard UI fixture");currentDocument().clearTimelineSelection();currentDocument().previewSelection({});refresh();requestFocus();
 const auto preferencesBeforeMaskPaste=runtimePreferences_;runtimePreferences_.set("editing.pasteTarget.Select","1");
 SelectionClipboard input;input.width=2;input.height=1;input.originX=1;input.originY=0;input.pixels={0x800000ff,0xff000000};input.mask={1,1};auto previous=pixelClipboard_.exchangeSystemImageReaderForSmoke([&]{return std::optional<SelectionClipboard>{input};});
 try{
  const auto baseline=timeline::resolvedMask(currentDocument().timeline().state(),owner,frame)->surface.pixels;const auto history=currentDocument().historyPosition();
  currentView().frameSelection=true;pasteEditorClipboard();require(currentDocument().floating()&&currentDocument().pixels()==cel,"Mask actual paste routing");require(currentTools().selectionTool&&currentDocument().historyPosition()==history,"Mask paste remains unconfirmed");
  ui::KeyMessage cancel(ui::kKeyDownMessage,ui::kKeyEsc,ui::kKeyNoneModifier,0,0);onProcessMessage(&cancel);require(!currentDocument().floating()&&timeline::resolvedMask(currentDocument().timeline().state(),owner,frame)->surface.pixels==baseline,"Mask actual Escape baseline");
  pasteEditorClipboard();require(currentDocument().floating(),"Mask actual second paste");ui::KeyMessage confirm(ui::kKeyDownMessage,ui::kKeyEnter,ui::kKeyNoneModifier,0,0);onProcessMessage(&confirm);require(!currentDocument().floating()&&currentDocument().pixels()==cel,"Mask actual Enter target isolation");const auto committed=timeline::resolvedMask(currentDocument().timeline().state(),owner,frame)->surface.pixels;require(committed!=baseline,"Mask actual Enter commits pixels");
  require(currentDocument().historyPosition()==history+2,"Mask Enter content and deselect history");currentDocument().undo();currentDocument().undo();require(timeline::resolvedMask(currentDocument().timeline().state(),owner,frame)->surface.pixels==baseline,"Mask actual paste undo");currentDocument().redo();currentDocument().redo();require(timeline::resolvedMask(currentDocument().timeline().state(),owner,frame)->surface.pixels==committed,"Mask actual paste redo");
  currentView().frameSelection=false;currentDocument().clearTimelineSelection();currentDocument().previewSelection(SelectionMask{1,0,2,1,{}});startFreeSelectionTransform();require(currentDocument().floating()&&currentView().freeTransform,"Mask actual free transform entry");onProcessMessage(&cancel);require(!currentDocument().floating()&&timeline::resolvedMask(currentDocument().timeline().state(),owner,frame)->surface.pixels==committed,"Mask free transform Escape isolation");
  runtimePreferences_=preferencesBeforeMaskPaste;pixelClipboard_.exchangeSystemImageReaderForSmoke(std::move(previous));replaceDocumentForSmoke(Document());currentView().frameSelection=false;refresh();
 }catch(...){runtimePreferences_=preferencesBeforeMaskPaste;pixelClipboard_.exchangeSystemImageReaderForSmoke(std::move(previous));throw;}
}

void Editor::useSmoothTool(){
 if(currentDocument().active()||selectionDragging_||floatingDragging_)return;
 currentDocument().commitFloatingPaste();cancelStroke();currentTools().liquifyTool=false;currentTools().liquifyReset.position.reset();currentTools().smoothTool=false;currentTools().airbrushTool=false;currentTools().rotateTool=currentTools().textTool=currentTools().moveTool=currentTools().selectionTool=currentTools().shapeTool=currentTools().eyedropperTool=currentTools().zoomTool=currentTools().gradientTool=currentTools().fillTool=currentTools().handTool=currentTools().eraser=false;currentTools().smoothTool=true;currentPlayback().playing=false;toolRowScroll_=0;refresh();
}
bool Editor::processSmoothInput(ui::Message* msg){
 if(!currentTools().smoothTool)return false;
 const auto type=msg->type();
 if(type!=ui::kMouseDownMessage&&type!=ui::kMouseMoveMessage&&type!=ui::kMouseUpMessage)return false;
 auto* mouse=static_cast<ui::MouseMessage*>(msg);
 auto& doc=currentDocument();
 const bool inside=canvasViewport().contains(mouse->position());
 if(spaceHeld_||currentTools().handTool||eyedropperHeld_||eyedropperGesture_.active()){
  if(!smoothDragging_)return false;
  cancelStroke();return true;
 }
 if(!smoothDragging_&&type!=ui::kMouseDownMessage)return inside;
 const bool editable=doc.rasterToolsAvailable()&&doc.layer().kind.empty()&&doc.activeMaskId().empty();
 if(smoothDragging_&&(!hasCapture()||currentPlayback().playing||doc.active()||!editable||
    doc.identity()!=smoothIdentity_||doc.contentRevision()!=smoothContent_||
    doc.selectionRevision()!=smoothSelectionRevision_||doc.layer().id!=smoothLayer_||doc.frame().id!=smoothFrame_)){
  smoothDragging_=false;smoothArea_={};usageStrokeStarted_=0;
  if(hasCapture())releaseMouse();
  refresh();return true;
 }
 const bool starting=!smoothDragging_;
 if(starting&&(!inside||!mouse->left()||currentPlayback().playing||doc.active()||!editable||!canvasDocumentContains(mouse->position())))return inside;
 if(!starting&&type!=ui::kMouseMoveMessage&&(type!=ui::kMouseUpMessage||!mouse->left()))return true;

 const auto repeatMode=tileRepeatIdentity_==doc.identity()?currentView().tileRepeat:repeat::Mode::Off;
 auto point=canvasPoint(mouse->position());
 if(repeatMode!=repeat::Mode::Off){
  const auto mapped=repeat::map({double(point.x),double(point.y)},doc.width(),doc.height(),repeatMode);
  if(mapped)point={int(mapped->local.x),int(mapped->local.y)};
  else if(!starting&&type==ui::kMouseUpMessage)point={smoothLast_.x,smoothLast_.y};
  else return inside||smoothDragging_;
 }
 const auto invalidateCoverage=[&](raster::Rect64 area){
  if(area.left>=area.right)return;
  for(const auto copy:repeat::offsets(repeatMode)){
   const auto damage=canvasPixelDamage(area,{copy.x,copy.y});
   if(!damage.isEmpty())invalidateRect(damage);
  }
 };
 if(starting){
  hideTimelineSelectionGuides();paletteFocused_=false;requestFocus();
  smoothDragging_=true;
  smoothStarted_=std::chrono::steady_clock::now();usageStrokeStarted_=usage::now();
  smoothIdentity_=doc.identity();smoothContent_=doc.contentRevision();smoothSelectionRevision_=doc.selectionRevision();
  smoothLayer_=doc.layer().id;smoothFrame_=doc.frame().id;
  smoothLast_={point.x,point.y};smoothArea_={};
  captureMouse();
 }
 {
  if(!starting)dynamicsRasterDistance_=std::max(std::abs(point.x-smoothLast_.x),std::abs(point.y-smoothLast_.y));
  auto brush=withOptimizedBrushRotation(currentTools().smoothBrush,runtimePreferences_.flag("tools.optimizedRotationEnabled"));
  const auto resolved=resolveDynamics(starting);
  brush.size=resolved.size;
  const auto damage=smoothArea_.collect(doc.width(),doc.height(),smoothLast_,{point.x,point.y},brush,
    dynamics::wrapAngle(currentTools().smoothAngle+resolved.angle),doc.selection());
  smoothLast_={point.x,point.y};
  if(type!=ui::kMouseUpMessage)invalidateCoverage(damage);
 }
 if(type!=ui::kMouseUpMessage)return true;

 const auto coverageBounds=smoothArea_.bounds();
 auto visited=std::move(smoothArea_.visited);
 smoothArea_={};smoothDragging_=false;
 const auto revision=doc.contentRevision();
 const bool wasDirty=doc.dirty();
 bool changed=false;
 try{
  auto options=currentTools().universalBrush;
  options.strength=currentTools().smoothStrength;
  changed=doc.applyUniversalBrush(visited,options,doc.palette().primary,smoothStarted_);
  if(changed){
   publishNativeStroke(*this,doc.identity(),activeRailTool());
   usageStatistics_.recordDrawing(true,std::max<usage::Milliseconds>(1,usage::now()-usageStrokeStarted_));
  }
 }catch(const std::exception& error){
  status_=unicodeText(error.what());
  invalidateRect(statusBounds());
 }
 usageStrokeStarted_=0;
 invalidateCoverage(coverageBounds);
 if(changed)invalidateStrokePixels(revision,false);
 finishBrushStrokeUi(changed,wasDirty);
 return true;
}


void Editor::paintAirbrushPreview(ui::Graphics& g,const VirtualCanvasRect& cv){
 if(runtimePreferences_.index("cursor.brushPreviewMode.Select")==0||!currentTools().airbrushTool||!paletteMousePosition_||spaceHeld_||eyedropperHeld_||!canvasOwnsPointer(*paletteMousePosition_)||!canvasViewport().contains(*paletteMousePosition_)||(airbrushDragging_&&!runtimePreferences_.flag("cursor.drawingBrushPreviewEnabled")))return;
 const auto* mask=currentDocument().activeMask();const auto* previewSource=mask?&mask->surface:currentDocument().activeSurfaceIfPresent();const RasterColorContext colors(currentDocument().palette().entries,currentDocument().palette().order(),currentDocument().colorMode(),currentDocument().pixelFormat());
 const auto axes=currentDocument().activeMaskId().empty()&&currentDocument().layer().kind=="free-tile"?SymmetryAxes{}:currentDocument().symmetryAxes;
 auto pointer=canvasPoint(*paletteMousePosition_);const auto mode=tileRepeatIdentity_==currentDocument().identity()?currentView().tileRepeat:repeat::Mode::Off;const auto mapped=repeat::map({double(pointer.x),double(pointer.y)},currentDocument().width(),currentDocument().height(),mode);if(!mapped)return;pointer={int(mapped->local.x),int(mapped->local.y)};
 auto previewPoints=[&](SymmetryPixel p){auto points=symmetryPoints(p,currentDocument().width(),currentDocument().height(),axes,currentDocument().symmetryCenter(),mode==repeat::Mode::Off);if(mode!=repeat::Mode::Off)for(auto& q:points){const auto local=repeat::wrap({double(q.x),double(q.y)},currentDocument().width(),currentDocument().height(),mode);q={int(local.x),int(local.y)};}points.erase(std::remove_if(points.begin(),points.end(),[&](auto q){return q.x<0||q.y<0||q.x>=currentDocument().width()||q.y>=currentDocument().height();}),points.end());return points;};
 auto center=gridSnapPoint(pointer);
 const float lineWidth=float(runtimePreferences_.index("cursor.brushEdgeThickness.Number"));
 auto stroke=[&](gfx::Path& outline){Pixel color;std::optional<gfx::Color> ink;if(runtimePreferences_.index("cursor.cursorColorMode.Select")==1&&parsePaletteHex(runtimePreferences_.get("cursor.cursorColor.Color"),color))ink=gfx::rgba(color&255,(color>>8)&255,(color>>16)&255,color>>24);drawBrushPreviewOutline(g,outline,lineWidth,ink,artworkContrastShader(cv));};
 if(!airbrushDragging_&&currentTools().airbrushSettings.scatterRadius*2+1>160){
  // Legacy large idle preview skips mask and particle work and uses the first
  // placement only. Stroke previews continue through the exact mask path.
  if(cv!=currentView().canvas)return;const auto radius=currentTools().airbrushSettings.scatterRadius;const double scale=canvasScale();
  const float left=float(std::round(cv.x+(center.x-radius)*scale)),top=float(std::round(cv.y+(center.y-radius)*scale));const float right=float(std::round(cv.x+(center.x+radius+1)*scale)),bottom=float(std::round(cv.y+(center.y+radius+1)*scale));
  gfx::Path box;box.moveTo(left,top).lineTo(right,top).lineTo(right,bottom).lineTo(left,bottom).lineTo(left,top);stroke(box);return;
 }
 BrushOptions scatter;scatter.size=currentTools().airbrushSettings.scatterRadius*2+1;std::unordered_set<std::size_t> area;for(auto row:brushSpans(scatter,129))for(int x=row.left;x<=row.right;++x)for(auto p:previewPoints({center.x-scatter.size/2+x,center.y-scatter.size/2+row.y}))if(!currentDocument().selection()||selectionContains(currentDocument().selection(),p.x,p.y))area.insert(std::size_t(p.y)*currentDocument().width()+p.x);
 const double z=canvasScale();auto box=[&](int x,int y){int l=int(std::round(cv.x+x*z)),t=int(std::round(cv.y+y*z));return gfx::Rect(l,t,std::max(1,int(std::round(cv.x+(x+1)*z))-l),std::max(1,int(std::round(cv.y+(y+1)*z))-t));};auto inside=[&](int x,int y){return x>=0&&y>=0&&x<currentDocument().width()&&y<currentDocument().height()&&area.count(std::size_t(y)*currentDocument().width()+x);};
 gfx::Path outline;
 for(auto key:area){const int x=int(key%currentDocument().width()),y=int(key/currentDocument().width());const auto r=box(x,y);
  // Missing neighbours are tested in canonical document space; wrapped
  // neighbours share an edge and must not produce an internal repeat seam.
  auto neighbour=[&](int nx,int ny){if(mode!=repeat::Mode::Off){const auto local=repeat::wrap({double(nx),double(ny)},currentDocument().width(),currentDocument().height(),mode);nx=int(local.x);ny=int(local.y);}return inside(nx,ny);};
  if(!neighbour(x-1,y))outline.moveTo(float(r.x),float(r.y)).lineTo(float(r.x),float(r.y2()));
  if(!neighbour(x+1,y))outline.moveTo(float(r.x2()),float(r.y)).lineTo(float(r.x2()),float(r.y2()));
  if(!neighbour(x,y-1))outline.moveTo(float(r.x),float(r.y)).lineTo(float(r.x2()),float(r.y));
  if(!neighbour(x,y+1))outline.moveTo(float(r.x),float(r.y2())).lineTo(float(r.x2()),float(r.y2()));
 }
 std::unordered_map<std::size_t,Pixel> replacements;PixelRegion region;BrushOptions particle;particle.size=currentTools().airbrushSettings.particleRadius*2-1;particle.shape=currentTools().airbrushSettings.shape;const auto footprint=selectionBrushFootprint(particle,particle.shape==BrushShape::Round?0:currentTools().airbrushSettings.angle);for(auto row:footprint.spans)for(int x=row.left;x<=row.right;++x)for(auto p:previewPoints({pointer.x-footprint.width/2+x,pointer.y-footprint.height/2+row.y}))if(!airbrushDragging_||!currentDocument().selection()||selectionContains(currentDocument().selection(),p.x,p.y)){const auto at=previewSource?raster::worldIndex(*previewSource,p.x,p.y):std::optional<std::size_t>{};const auto base=at?(mask?previewSource->pixels[*at]:colors.toolColor(previewSource->format,previewSource->pixels[*at])):Pixel(0);const auto format=previewSource?previewSource->format:currentDocument().colorMode()==color_mode::Mode::Indexed?timeline::RasterFormat::Indexed:timeline::RasterFormat::Rgba;const auto replacement=colors.colorValue(format,brushComposite(base,airbrushDragging_?strokeColor_:ink_,currentTools().brushProfiles[0].opacity),mask!=nullptr);replacements[std::size_t(p.y)*currentDocument().width()+p.x]=replacement;region.include(p.x,p.y);}
 if(!replacements.empty()){const auto composite=brushFeedbackComposite(currentDocument(),region,replacements);for(const auto& [index,replacement]:replacements){const int x=int(index%currentDocument().width()),y=int(index/currentDocument().width());auto value=composite[std::size_t(y-region.y)*region.w+x-region.x];if(currentView().relativeLuminance)value=relativeLuminancePixel(value);const auto rect=box(x,y);g.fillRect(checkerboard_.at(x,y),rect);g.fillRect(gfx::rgba(value&255,(value>>8)&255,(value>>16)&255,value>>24),rect);}}

 // Legacy paints particles first, then filters the rendered backdrop.
 stroke(outline);

}

}

namespace moon::editor {
bool Editor::drawingAnchorEligible()const{return (currentTools().selectionTool&&currentTools().selectionKind<=1)||(currentTools().shapeTool&&(currentTools().shapeKind==ShapeKind::Rectangle||currentTools().shapeKind==ShapeKind::RectangleOutline||currentTools().shapeKind==ShapeKind::Ellipse||currentTools().shapeKind==ShapeKind::EllipseOutline));}
bool Editor::drawingAnchorActive()const{return currentView().drawFromCanvasCenter&&drawingAnchorEligible();}
TransformPoint Editor::drawingAnchorPoint()const{return {std::floor(currentView().drawingAnchor.x*currentDocument().width()*2+.5)/2,std::floor(currentView().drawingAnchor.y*currentDocument().height()*2+.5)/2};}
void Editor::setDrawingAnchor(TransformPoint point){if(!std::isfinite(point.x)||!std::isfinite(point.y))return;currentView().drawingAnchor={std::floor(point.x*2+.5)/2/currentDocument().width(),std::floor(point.y*2+.5)/2/currentDocument().height()};saveBrushPreferences();invalidateRect(canvasViewport());}
void Editor::showDrawingAnchorPopup(){if(drawingAnchorActive()&&!currentDocument().active())showSelectionPivotPopup(true);}
void Editor::layoutDrawingAnchor(int& x){if(!drawingAnchorEligible())return;x+=4;for(auto control:{drawingAnchorButton_,drawingAnchorPresetButton_}){placePropertyControl(control,x,15);control->setVisible(true);control->setEnabled(pending_==Pending::None&&!currentDocument().active()&&!selectionDragging_&&!floatingDragging_&&!shapeDragging_);x+=15+uiGap;}drawingAnchorButton_->active=currentView().drawFromCanvasCenter;drawingAnchorPresetButton_->setEnabled(drawingAnchorButton_->isEnabled()&&currentView().drawFromCanvasCenter);}
}

namespace moon {
bool applyNativePaintingPointer(editor::Editor& editor,os::Window& window,gfx::Point point,const char* role){
 const auto plan=editor.paintingPointerPlan(point,role);if(!plan.visible||!plan.native)return false;
 auto materials=std::dynamic_pointer_cast<PaintingCursorMaterials>(editor.getProperty("moonsprite.painting-cursor-materials"));if(!materials)return false;
 const int width=std::max(1,int(std::round(plan.target.w))),height=std::max(1,int(std::round(plan.target.h)));
 const auto imageKey=std::make_pair(int(plan.shape),width);auto& source=materials->nativeImages[imageKey];
 if(!source){
  source=os::instance()->makeRgbaSurface(width,height);source->clear();
  auto original=plan.shape==PaintingCursorPlan::PixelCross?materials->pixel:materials->cross;
  if(plan.shape==PaintingCursorPlan::Dot){const std::string svg="<svg xmlns=\"http://www.w3.org/2000/svg\" width=\""+std::to_string(width)+"\" height=\""+std::to_string(height)+"\" viewBox=\"0 0 3 3\"><circle fill=\"white\" cx=\"1.5\" cy=\"1.5\" r=\"1.5\"/></svg>";auto decoded=decodeCanvasReferenceImage(canvasReferenceDataUrl({svg.begin(),svg.end()},"image/svg+xml"));os::SurfaceLock lock(source.get());for(int y=0;y<height;++y)for(int x=0;x<width;++x){const auto p=decoded.pixels[std::size_t(y)*width+x];source->putPixel(gfx::rgba(p&255,(p>>8)&255,(p>>16)&255,p>>24),x,y);}}
  else{if(!original){source.reset();return false;}os::SurfaceLock in(original.get()),out(source.get());for(int y=0;y<height;++y)for(int x=0;x<width;++x)source->putPixel(original->getPixel(cursorSourceCoordinate(x,original->width(),width),cursorSourceCoordinate(y,original->height(),height)),x,y);}
  source->setImmutable();
 }
 const auto focus=gfx::Point(std::clamp(int(std::round(point.x-plan.target.x)),0,width-1),std::clamp(int(std::round(point.y-plan.target.y)),0,height-1));
 const bool compareContrast=std::getenv("MOONSPRITE_POINTER_CONTRAST_CHECK")!=nullptr;
 moon::editor::PointerContrastBatch contrastBatch{&editor,{}};
 struct ContrastScope {moon::editor::PointerContrastBatch* prior;ContrastScope(moon::editor::PointerContrastBatch& batch):prior(moon::editor::pointerContrastBatch){moon::editor::pointerContrastBatch=&batch;}~ContrastScope(){moon::editor::pointerContrastBatch=prior;}} contrastScope(contrastBatch);
 std::vector<gfx::Color> pixels(std::size_t(width)*height);auto backing=window.surface();
 {os::SurfaceLock in(source.get()),background(backing);for(int y=0;y<height;++y)for(int x=0;x<width;++x){auto p=source->getPixel(x,y);const int alpha=gfx::geta(p);if(!alpha)continue;
  if(plan.shape!=PaintingCursorPlan::PixelCross){if(plan.color){auto c=*plan.color;p=gfx::rgba(c&255,(c>>8)&255,(c>>16)&255,alpha*int(c>>24)/255);}else{const int sx=point.x-focus.x+x,sy=point.y-focus.y+y;const auto bg=editor.pointerContrastBackground({sx,sy});if(compareContrast){auto* batch=moon::editor::pointerContrastBatch;moon::editor::pointerContrastBatch=nullptr;const auto reference=editor.pointerContrastBackground({sx,sy});moon::editor::pointerContrastBatch=batch;if(bg!=reference)throw std::runtime_error("Batched cursor contrast differs from per-pixel sampling");}const int gray=int(std::floor(.2126*gfx::getr(bg)+.7152*gfx::getg(bg)+.0722*gfx::getb(bg)+.5));const int tone=std::floor((gray*51.+28.)/58.)>=128?0:255;p=gfx::rgba(tone,tone,tone,alpha);}}
  pixels[std::size_t(y)*width+x]=p;
 }}
 std::string key=std::to_string(width)+":"+std::to_string(height)+":"+std::to_string(focus.x)+":"+std::to_string(focus.y)+":";key.append(reinterpret_cast<const char*>(pixels.data()),pixels.size()*sizeof(gfx::Color));
 auto found=materials->nativeCursors.find(key);if(found!=materials->nativeCursors.end())return window.setCursor(found->second);
 auto surface=os::instance()->makeRgbaSurface(width,height);{os::SurfaceLock lock(surface.get());for(int y=0;y<height;++y)for(int x=0;x<width;++x)surface->putPixel(pixels[std::size_t(y)*width+x],x,y);}surface->setImmutable();
 auto cursor=os::instance()->makeCursor(surface.get(),focus,1);if(!cursor)throw std::runtime_error("Cannot create native painting cursor");
 if(!window.setCursor(cursor))throw std::runtime_error("Cannot apply native painting cursor");if(materials->nativeCursors.size()>=64)materials->nativeCursors.clear();materials->nativeCursors.emplace(std::move(key),std::move(cursor));return true;
}
}
