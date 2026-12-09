#include "component_library_dialog.h"
#include "native_progress_motion.h"
#include "include/core/SkColorFilter.h"
#include "native_control_motion.h"
#include "native_ui_motion_layers.h"
#include "help_dialog.h"
#include "native_color_picker.h"
#include "pixel_text_area.h"
#include "tablet_assist_panel.h"
#include "color_editor_popup.h"
#include "system_winrt_apartment.h"
#include "ui/view.h"
#include "ui/viewport.h"
#include "ui/tooltips.h"
#include "ui/manager.h"
#include "ui_frame_capture.h"
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include "canvas_renderer.h"
#include "native_canvas_color_sampling.h"
#include "native_global_color_drag.h"
#include "system_atomic_file.h"
#include "native_text_case.h"
#include "native_app_luminance.h"
#include "javascript_text.h"
#include "brush_dynamics_chart.h"
#include "brush_dynamics_range.h"
#include "native_palette_selection.h"
#include <commdlg.h>
#include <fstream>
#include <sstream>
#include <cwctype>
#ifdef GetObject
#undef GetObject
#endif
namespace moon {
namespace {
using namespace winrt::Windows::Data::Json;
struct Entry {std::string id,category;std::u32string name,description,source,tags,search;};
std::u32string copy(const JsonObject& object,const wchar_t* key){return unicodeText(winrt::to_string(object.GetNamedString(key)));}
std::u32string folded(std::u32string text){return nativeUnicodeLower(std::move(text));}
std::u32string trimmed(std::u32string text){return std::u32string(javascriptTrim(text));}

JsonObject catalog(const std::filesystem::path& assets){platform::RuntimeApartment apartment("Cannot read component library");std::ifstream in(assets/"component-library.json",std::ios::binary);if(!in)throw std::runtime_error("Component library data unavailable");std::string text{std::istreambuf_iterator<char>(in),std::istreambuf_iterator<char>()};return JsonObject::Parse(winrt::to_hstring(text));}
std::vector<Entry> entries(const JsonObject& data){std::vector<Entry> result;for(const auto& item:data.GetNamedArray(L"entries")){const auto object=item.GetObject();Entry e;e.id=winrt::to_string(object.GetNamedString(L"id"));e.category=winrt::to_string(object.GetNamedString(L"category"));e.name=copy(object,L"name");e.description=copy(object,L"description");e.source=copy(object,L"source");e.search=copy(object,L"searchText");for(const auto& tag:object.GetNamedArray(L"tags")){if(!e.tags.empty())e.tags+=U" · ";e.tags+=unicodeText(winrt::to_string(tag.GetString()));}result.push_back(std::move(e));}if(result.size()!=40)throw std::runtime_error("Component library catalog changed");return result;}

// Same per-control contour repaint used by ColorEditorPopup::PaletteChoice:
// later neighbouring cells cannot cover a shared external selection border.
class LibrarySwatch final:public PixelButton {
 const Skin& skin_;
public:
 bool emptySlot=false;std::function<void(ui::Graphics&,gfx::Point)> paintSelection;
 LibrarySwatch(const PixelFont& font,const Skin& skin,std::u32string text,std::function<void()> action):PixelButton(font,skin,std::move(text),std::move(action)),skin_(skin){}
 void onPaint(ui::PaintEvent& event)override{if(emptySlot){UiPaintScale scale(*event.graphics(),paletteMaterialRect?paletteMaterialRect->origin():gfx::Point());event.graphics()->fillRect(skin_["background"],uiLogical(paletteMaterialRect?gfx::Rect(paletteMaterialRect->size()):clientBounds()));}else PixelButton::onPaint(event);if(paintSelection)paintSelection(*event.graphics(),bounds().origin());}
};
// Same cached RGBA/nearest-neighbour thumbnail path as BrushLibraryPanel.
class LibraryThumbnail final:public PixelButton {
 const Skin& skin_;os::SurfaceRef image_;int width_,height_;
public:
 std::function<void(ui::Graphics&,gfx::Point)> paintSelection;
 LibraryThumbnail(const PixelFont& font,const Skin& skin,int width,int height,std::vector<std::uint32_t> pixels):PixelButton(font,skin,U"",[]{}),skin_(skin),width_(width),height_(height){image_=os::instance()->makeRgbaSurface(width,height);uploadRgbaRegion(*image_,pixels.data(),width,height,width);}
 void onPaint(ui::PaintEvent& event)override{PixelButton::onPaint(event);auto& g=*event.graphics();{UiPaintScale scale(g);auto r=paletteMaterialRect?uiLogical(*paletteMaterialRect):uiLogical(clientBounds());r.shrink(3);for(int y=r.y;y<r.y2();y+=4)for(int x=r.x;x<r.x2();x+=4)g.fillRect(skin_[((x-r.x)/4+(y-r.y)/4)%2?"checkerA":"checkerB"],{x,y,std::min(4,r.x2()-x),std::min(4,r.y2()-y)});const double zoom=std::min(double(r.w)/width_,double(r.h)/height_);const int w=std::max(1,int(width_*zoom)),h=std::max(1,int(height_*zoom));ui::Paint paint;paint.blendMode(os::BlendMode::SrcOver);paint.color(gfx::rgba(255,255,255,isEnabled()?255:102));g.drawSurface(image_.get(),{0,0,width_,height_},{r.x+(r.w-w)/2,r.y+(r.h-h)/2,w,h},os::Sampling(os::Sampling::Filter::Nearest),&paint);}if(paintSelection)paintSelection(g,bounds().origin());}
};
class ScrollExample final:public ui::Widget {
 const PixelFont& font_;const Skin& skin_;PixelScrollBar* bar_;double position_=.2;
public:
 ScrollExample(const PixelFont& f,const Skin& s):ui::Widget(ui::kGenericWidget),font_(f),skin_(s){setTransparent(true);bar_=new PixelScrollBar(s,true);addChild(bar_);bar_->wheelStep=176;bar_->changed=[this](int value){position_=double(value)/540;invalidate();};bar_->configure(1000,460,108);}
 void onResize(ui::ResizeEvent& event)override{setBoundsQuietly(event.bounds());bar_->setDockBounds({bounds().x2()-7*uiScale,bounds().y,7*uiScale,bounds().h});}
 void onPaint(ui::PaintEvent& event)override{auto& g=*event.graphics();UiPaintScale scale(g);auto r=uiLogical(clientBounds());r.w-=8;skin_.draw(g,"panel_content",r);g.saveClip();g.clipRect(r);for(int i=0;i<12;++i){const int y=r.y+6+i*32-int(position_*204);font_.draw(g,unicodeText((i<9?"0":"")+std::to_string(i+1))+U"  列表项目 "+unicodeText(std::to_string(i+1)),r.x+6,y,skin_["text"]);}g.restoreClip();}
};
class Scene final:public ui::Widget {
 const PixelFont& font_;const Skin& skin_;const Skin& icons_;const std::filesystem::path assets_;JsonObject data_;
 struct Placement{ui::Widget* widget;int x,y,w,h;};std::vector<Placement> places_;
 std::vector<std::pair<gfx::Rect,std::u32string>> labels_;int height_=0;std::vector<ui::Widget*> settingsBody_;
 std::vector<PixelButton*> choices_;std::vector<PixelEntry*> numbers_;std::vector<PixelSlider*> ranges_;
 std::shared_ptr<Skin> controlIcons_;std::vector<std::shared_ptr<Skin>> iconSkins_;std::vector<NativeColorPicker*> pickers_;std::vector<PixelButton*> colorControls_;
 dynamics::Settings dynamics_;int effect_=0,pressureMode_=1,outlineMask_=90;std::vector<PixelButton*> directionButtons_;bool sync_=false;std::array<PixelEntry*,4> mappingFields_{};PixelButton* pressureTrigger_=nullptr;bool pressureOpen_=true;PixelDropdown *effectControl_=nullptr,*sensorControl_=nullptr,*curveControl_=nullptr;BrushDynamicsChart* chart_=nullptr;BrushDynamicsRange* sensorRange_=nullptr;std::shared_ptr<BrushDynamicsTelemetry> previewTelemetry_;
 std::vector<PixelButton*> palette_;std::vector<int> selected_;int sample_=0;std::u32string text_=U"MoonSprite";
 ColorEditorPopup* colorPopup_=nullptr;std::uint32_t color_=0xffff7929,transparent_=0x009f9b9b,secondary_=0xff120e0c;
 std::string id_;mutable std::vector<PaletteSelectionEdge> contourCache_;mutable std::vector<bool> contourFlags_;mutable gfx::Rect contourAnchor_;mutable int contourScale_=0;
 gfx::Rect settingsBounds(){gfx::Rect area;if(!display())return area;for(auto widget:settingsBody_)area|=widget->bounds();gfx::Region visible;getDrawableRegion(visible,ui::Widget::kCutTopWindowsAndUseChildArea);return area&visible.bounds();}
 void put(ui::Widget* widget,int x,int y,int w,int h=UiSpacing::controlHeight){addChild(widget);places_.push_back({widget,x,y,w,h});height_=std::max(height_,y+h+6);}
 void label(std::u32string text,int y,int x=6,int width=280){labels_.push_back({{x,y,width,10},std::move(text)});height_=std::max(height_,y+16);}
 PixelButton* button(std::u32string text,int y,int x=6,int width=270,std::function<void()> action={}){auto b=new PixelButton(font_,skin_,std::move(text),action?std::move(action):[]{ });put(b,x,y,width);return b;}
 PixelEntry* number(int value,int low,int high,int y,int x=6,int width=270){auto e=new PixelEntry(font_,skin_);e->numeric=true;e->numericSteppers=true;e->numericMinimum=low;e->numericMaximum=high;e->numericValue=[e,value]{try{return std::stod(e->text());}catch(...){return double(value);}};e->setText(std::to_string(value));e->Change.connect([this,e,low,high]{try{sample_=std::clamp(int(std::stod(e->text())),low,high);}catch(...){} });put(e,x,y,width);numbers_.push_back(e);return e;}
 PixelDropdown* dropdown(std::vector<std::u32string> items,int selected,int y,int x=6,int width=270){auto d=new PixelDropdown(font_,skin_);d->setOptions(std::move(items));d->setSelectedIndex(selected);d->markSelectedOption=true;d->changed=[this](int value){sample_=value;};put(d,x,y,width);return d;}
 PixelSlider* range(int value,int low,int high,int y,int x=6,int width=270){auto s=new PixelSlider(font_,skin_);s->minimum=low;s->maximum=high;s->value=value;s->percentage=false;s->changed=[this](int v){sample_=v;};put(s,x,y,width);ranges_.push_back(s);return s;}
 PixelCheckbox* checkbox(std::u32string text,bool checked,int y,bool disabled=false){auto c=new PixelCheckbox(font_,skin_,std::move(text),checked,[this](bool value){sample_=value;});c->setEnabled(!disabled);put(c,6,y,270);return c;}
 void segmented(std::vector<std::u32string> names,int selected,int y,int disabled=-1){if(names.empty())return;
  const int count=int(names.size()),total=270+(count-1)*UiSpacing::sharedBorder;
  std::vector<PixelButton*> group;
  for(int i=0;i<count;++i){
   const int start=total*i/count,end=total*(i+1)/count;
   auto b=button(names[i],y,UiSpacing::padding+start-i*UiSpacing::sharedBorder,end-start);if(id_=="segmented"||id_=="pressure-options")ui_motion::markActionContent(*b);b->active=i==selected;b->setEnabled(i!=disabled);group.push_back(b);}for(int i=0;i<int(group.size());++i){auto b=group[i];b->Click.connect([this,group,i]{for(int j=0;j<int(group.size());++j){group[j]->active=i==j;group[j]->invalidate();}sample_=i;});choices_.push_back(b);}}
 void icons(const std::filesystem::path& directory,bool disabled=false,int top=0){
  // Reuse the exact migrated bitmap assets; no icon is synthesized by this view.
  std::vector<std::filesystem::path> paths;for(const auto& item:std::filesystem::directory_iterator(directory))if(item.is_regular_file()&&item.path().extension()==".png"&&item.path().stem().u8string().find("-disabled")==std::string::npos)paths.push_back(item.path());std::sort(paths.begin(),paths.end());if(id_=="pixel-utility-icon"){paths.clear();for(const auto& item:data_.GetNamedArray(L"utilityIcons"))paths.push_back(directory/(winrt::to_string(item.GetString())+".png"));}
  if(id_=="tool-icons"){paths.clear();for(const auto& item:data_.GetNamedArray(L"toolIcons")){const auto variant=item.GetObject().GetNamedObject(directory.filename()=="large"?L"large":L"normal");paths.push_back(assets_/winrt::to_string(variant.GetNamedString(L"folder"))/winrt::to_string(variant.GetNamedString(L"file")));}}
  if(id_=="pointer-icons"){paths.clear();for(const auto& item:data_.GetNamedArray(L"pointerIcons"))paths.push_back(directory/winrt::to_string(item.GetObject().GetNamedString(L"file")));}
  auto tips=new ui::TooltipManager;addChild(tips);
  auto images=std::make_shared<Skin>();images->colors=skin_.colors;images->assets.colors=skin_.assets.colors;images->monochromeIcons=directory!=assets_/"cursors";
  struct OwnSkin:ui::Property{std::shared_ptr<Skin> skin;OwnSkin(std::shared_ptr<Skin> s):ui::Property("moonsprite.component-icon-skin"),skin(std::move(s)){}};iconSkins_.push_back(images);
  for(int i=0;i<int(paths.size());++i){const auto name=paths[i].stem().u8string();images->assets.patches[name]=importSkinPng(paths[i],128);auto b=button(U"",top+6+(i/6)*45,6+(i%6)*45,44);places_.back().h=44;height_=std::max(height_,top+6+(i/6)*45+50);b->iconSkin=images.get();b->icon=name;b->setEnabled(!disabled);b->setProperty(std::make_shared<OwnSkin>(images));const auto tip=id_=="pointer-icons"?winrt::to_string(data_.GetNamedArray(L"pointerIcons").GetAt(i).GetObject().GetNamedString(L"name")):id_=="tool-icons"?winrt::to_string(data_.GetNamedArray(L"toolIcons").GetAt(i).GetObject().GetNamedString(L"name"))+" · "+name:name;tips->addTooltipFor(b,tip);if(id_=="tool-icons"){b->Click.connect([this,b]{const bool value=!b->active;for(auto other:choices_){other->active=false;other->invalidate();}b->active=value;b->invalidate();});choices_.push_back(b);}}
 }
 void previewColor(int y,std::uint32_t initial,bool disabled=false){
  auto b=button(U"颜色",y);b->colorRole=true;b->swatch=initial;b->setEnabled(!disabled);colorControls_.push_back(b);const bool background=y==58;
  auto update=[this,b,background](std::uint32_t value){if(background){transparent_=value;b->swatch=value;b->invalidate();}else{color_=value;for(auto control:colorControls_)if(control!=colorControls_[2]){control->swatch=value;control->invalidate();}}};bindGlobalColorDrag(*b,update);
  b->Click.connect([this,b,background,update]{if(!colorPopup_){colorPopup_=new ColorEditorPopup(font_,skin_,icons_,{});colorPopup_->setDisplay(display(),false);}colorPopup_->open(b->bounds(),display()->bounds(),b->swatch,background?U"背景色":U"前景色",{},update,[this](bool active){if(active)beginNativeCanvasColorSampling(*colorPopup_,[this](std::uint32_t value,gfx::Point){colorPopup_->sampled(value);});else endNativeCanvasColorSampling(*colorPopup_);});});
 }

 const std::vector<PaletteSelectionEdge>& contour()const{std::vector<bool> flags;for(auto b:palette_)flags.push_back(b->active);const auto anchor=palette_.empty()?gfx::Rect{}:palette_.front()->paletteColorBounds();if(contourScale_==uiScale&&contourFlags_==flags&&contourAnchor_==anchor)return contourCache_;contourScale_=uiScale;contourFlags_=flags;contourAnchor_=anchor;contourCache_.clear();if(palette_.empty())return contourCache_;if(id_=="swatches")contourCache_=paletteSelectionContour(skin_,flags,8,anchor,31,32);else for(auto b:palette_)if(b->active){auto edges=paletteSelectionContour(skin_,{true},1,b->paletteColorBounds(),53,54);contourCache_.insert(contourCache_.end(),edges.begin(),edges.end());}return contourCache_;}

 void chooseSwatch(PixelButton* b,bool multiple){if(!multiple)for(auto other:palette_)other->active=false;b->active=!multiple||!b->active;for(auto other:palette_)other->invalidate();invalidate();}

 void checkContour(){if(palette_.empty())return;for(const auto& indices:std::vector<std::vector<int>>{{0},{0,1},{0,8,9},{0,15}}){for(int i=0;i<int(palette_.size());++i)palette_[i]->active=std::find(indices.begin(),indices.end(),i)!=indices.end();const auto edges=contour();const auto area=bounds();auto image=os::instance()->makeRgbaSurface(std::max(1,area.w),std::max(1,area.h));image->clear();{ui::Graphics g(nullptr,image,0,0);paintPaletteContour(skin_,edges,g,area.origin(),area,false);}os::SurfaceLock lock(image.get());int count=0;for(int y=0;y<area.h;++y)for(int x=0;x<area.w;++x){const bool alpha=bool(image->getPixel(x,y)>>24);if(alpha!=paletteContourContains(skin_,edges,{x+area.x,y+area.y}))throw std::runtime_error("Component palette contour alpha/hit mismatch");count+=alpha;}if(!count)throw std::runtime_error("Component palette contour invisible");}}
 void syncDynamics(){sync_=true;if(id_=="pressure-options"){for(int i=0;i<3;++i){choices_[i]->active=i==pressureMode_;choices_[i]->invalidate();}if(pressureTrigger_){pressureTrigger_->active=std::any_of(dynamics_.effects.begin(),dynamics_.effects.end(),[](const auto& m){return m.sensor!=dynamics::Sensor::None;});pressureTrigger_->invalidate();}}const auto& m=dynamics_.effects[effect_];const double values[]{m.outputMin,m.outputMax,m.inputMin,m.inputMax};for(int i=0;i<4;++i)if(mappingFields_[i])mappingFields_[i]->setText(std::to_string(int(values[i])));if(sensorControl_)sensorControl_->setSelectedIndex(int(m.sensor));if(curveControl_)curveControl_->setSelectedIndex(int(m.curve));if(chart_)chart_->invalidate();if(sensorRange_)sensorRange_->refresh();sync_=false;}
 std::u32string text(const char* key)const{return copy(data_.GetNamedObject(L"texts"),winrt::to_hstring(std::string("componentLibrary.preview.")+key).c_str());}
 void build();
public:
 Scene(const PixelFont& font,const Skin& skin,const Skin& icons,std::filesystem::path assets,JsonObject data,std::string id):ui::Widget(ui::kGenericWidget),font_(font),skin_(skin),icons_(icons),assets_(std::move(assets)),data_(std::move(data)),id_(std::move(id)){setTransparent(true);build();if(!palette_.empty())ui::Manager::getDefault()->addMessageFilter(ui::kMouseDownMessage,this);}
 ~Scene(){if(!palette_.empty())ui::Manager::getDefault()->removeMessageFilter(ui::kMouseDownMessage,this);for(auto b:colorControls_)unbindGlobalColorDrag(*b);if(colorPopup_){endNativeCanvasColorSampling(*colorPopup_);colorPopup_->closeWindow(nullptr);delete colorPopup_;}}
 void toggleProgressPreview(){if(id_=="save-progress")static_cast<PixelButton*>(places_.back().widget)->Click();}
 void paintCompletedProgress(ui::Graphics& g,gfx::Rect rect){auto ink=gfx::rgba(102,187,106);if(auto role=skin_.assets.colors.find("success");role!=skin_.assets.colors.end()){auto value=role->second;ink=gfx::rgba(value&255,(value>>8)&255,(value>>16)&255,value>>24);}auto surface=dynamic_cast<os::SkiaSurface*>(g.getInternalSurface());if(!surface)return;auto& canvas=surface->canvas();const int saved=canvas.getSaveCount();SkPaint tint;tint.setColorFilter(SkColorFilters::Blend(SkColorSetARGB(gfx::geta(ink),gfx::getr(ink),gfx::getg(ink),gfx::getb(ink)),SkBlendMode::kSrcIn));canvas.saveLayer(nullptr,&tint);icons_.draw(g,"check",rect,true);canvas.restoreToCount(saved);}
 int contentHeight()const{return height_;}
 const std::string& id()const{return id_;}
 int interactiveCount()const{return int(places_.size());}
 void exercise(){checkContour();
 auto require=[](bool value,const char* error){if(!value)throw std::runtime_error(error);};
 if(id_=="number-input"){numbers_[0]->setText("27");numbers_[0]->Change();require(numbers_[1]->text()=="27","Component numeric shared value");numbers_[1]->setText("31");numbers_[1]->Change();require(numbers_[0]->text()=="31","Component reverse numeric shared value");}
 if(id_=="text-input"){auto first=static_cast<PixelEntry*>(places_[0].widget);first->setText("MoonSprite共享");first->Change();for(const auto& place:places_)require(static_cast<PixelEntry*>(place.widget)->text()==first->text(),"Component text shared value including disabled field");}
 if(id_=="color-value"){const auto foreground=0xff12ab34u,background=0x80112233u;colorControls_[0]->Click();require(colorPopup_&&colorPopup_->isVisible(),"Component native color popup unavailable");colorPopup_->sampled(foreground);for(int i:{0,1,3})require(colorControls_[i]->swatch==foreground,"Component foreground controls diverged");colorPopup_->closeWindow(nullptr);colorControls_[2]->Click();colorPopup_->sampled(background);require(colorControls_[2]->swatch==background&&colorControls_[0]->swatch==foreground,"Component background color isolation");colorPopup_->closeWindow(nullptr);}
 if(id_=="save-progress"){verifyProgressGlyph(*this,skin_);toggleProgressPreview();require(sample_==100&&ranges_[0]->value==100,"Actual progress completion action");toggleProgressPreview();require(sample_==64&&ranges_[0]->value==64,"Actual progress repeat action");}
 if(id_=="pressure-options"){
  const auto oracle=data_.GetNamedArray(L"pressureOracle");const wchar_t* names[]{L"size",L"strength",L"gradient",L"angle"};
  for(std::uint32_t step=0;step<oracle.Size();++step){if(step)choices_[step-1]->Click();const auto expected=oracle.GetAt(step).GetObject();const auto mode=winrt::to_string(expected.GetNamedString(L"mode"));if(pressureMode_!=(mode=="off"?0:mode=="on"?1:2))throw std::runtime_error("Original pressure preview mode mismatch");const auto effects=expected.GetNamedObject(L"settings").GetNamedObject(L"effects");for(int i=0;i<4;++i){const auto e=effects.GetNamedObject(names[i]);const auto& m=dynamics_.effects[i];const auto sensor=e.GetNamedValue(L"sensor");const int expectedSensor=sensor.ValueType()==JsonValueType::Null?0:sensor.GetString()==L"pressure"?1:2;const auto curve=e.GetNamedString(L"curve");const int expectedCurve=curve==L"soft"?0:curve==L"linear"?1:2;if(int(m.sensor)!=expectedSensor||m.outputMin!=e.GetNamedNumber(L"outputMin")||m.outputMax!=e.GetNamedNumber(L"outputMax")||m.inputMin!=e.GetNamedNumber(L"inputMin")||m.inputMax!=e.GetNamedNumber(L"inputMax")||int(m.curve)!=expectedCurve||m.inverse!=(e.GetNamedString(L"direction")==L"inverse"))throw std::runtime_error("Original pressure preview mapping mismatch");}}
  require(sensorRange_&&previewTelemetry_&&previewTelemetry_->snapshot.pressure==46&&previewTelemetry_->snapshot.speed==1380&&!previewTelemetry_->waitingToStop(),"Component actual pressure range uses fixed legacy preview telemetry");
  const auto mapping=dynamics_.effects[effect_];const auto rectangle=sensorRange_->bounds();ui::MouseMessage down(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,{rectangle.x+rectangle.w/2,rectangle.y+22*uiScale});down.setDisplay(display());sensorRange_->onProcessMessage(&down);ui::MouseMessage up(ui::kMouseUpMessage,down,down.position());sensorRange_->onProcessMessage(&up);require(dynamics_.effects[effect_].inputMax==50,"Component real dual range updates original mapping callback");dynamics_.effects[effect_]=mapping;syncDynamics();
  auto movement=new ui::MouseMessage(ui::kMouseMoveMessage,os::PointerType::Pen,ui::kButtonNone,ui::kKeyNoneModifier,rectangle.origin(),{},false,.1f);movement->setDisplay(display());movement->setRecipient(sensorRange_);ui::Manager::getDefault()->enqueueMessage(movement);ui::Manager::getDefault()->dispatchMessages();require(previewTelemetry_->snapshot.pressure==46&&previewTelemetry_->snapshot.speed==1380,"Component preview ignores global device telemetry");
 }for(auto b:choices_)if(b->isEnabled()){b->Click();break;}for(auto e:numbers_)if(e->isEnabled()){e->adjustNumber(1);break;}for(auto s:ranges_)if(s->isEnabled()){s->value=std::min(s->maximum,s->value+1);if(s->changed)s->changed(s->value);break;}}
 void onResize(ui::ResizeEvent& ev)override{setBoundsQuietly(ev.bounds());for(const auto& place:places_){const gfx::Rect border{bounds().x+place.x*uiScale,bounds().y+place.y*uiScale,place.w*uiScale,place.h*uiScale};auto button=dynamic_cast<PixelButton*>(place.widget);if(button&&std::find(palette_.begin(),palette_.end(),button)!=palette_.end()){const auto material=skin_.selectionMaterialBounds(border)&bounds();button->setTransparent(true);button->paletteMaterialRect=gfx::Rect(border).offset(-material.origin());button->setBounds(material);}else place.widget->setBounds(border);}
  if(!settingsBody_.empty()&&display()){ui_motion::EmbeddedEntranceLayer::sync(*this,1,settingsBounds(),[this](ui::Widget& widget){for(auto current=&widget;current&&current!=this;current=current->parent())if(std::find(settingsBody_.begin(),settingsBody_.end(),current)!=settingsBody_.end())return true;return false;},"moonsprite.component-settings-body",false,{},nullptr,[this]{return settingsBounds();});}
 }
 void onSizeHint(ui::SizeHintEvent& ev)override{ev.setSizeHint(288*uiScale,std::max(80,height_)*uiScale);}
 void onPaint(ui::PaintEvent& ev)override{auto& g=*ev.graphics();{UiPaintScale scale(g);const auto r=uiLogical(clientBounds());g.fillRect(skin_["background"],r);if(id_=="save-progress"){drawProgressGlyph(*this,g,skin_,{r.x+6,r.y+6,22,22},[this]{return sample_!=100;});if(sample_==100)paintCompletedProgress(g,{r.x+6,r.y+6,22,22});}for(const auto& pair:labels_)font_.draw(g,pair.second,r.x+pair.first.x,r.y+pair.first.y,skin_["text"]);}if(!palette_.empty())paintPaletteContour(skin_,contour(),g,bounds().origin(),bounds(),false);}
 bool onProcessMessage(ui::Message* message)override{if(!palette_.empty()&&message->type()==ui::kMouseDownMessage&&isVisible()&&manager()->getForegroundWindow()==window()){auto mouse=static_cast<ui::MouseMessage*>(message);if(mouse->left()&&paletteContourContains(skin_,contour(),mouse->position())){std::size_t index=0;double distance=std::numeric_limits<double>::max();for(std::size_t i=0;i<palette_.size();++i){if(!palette_[i]->active)continue;const auto center=palette_[i]->paletteColorBounds().center();const double d=std::hypot(double(mouse->position().x-center.x),double(mouse->position().y-center.y));if(d<distance){distance=d;index=i;}}if(palette_[index]->palettePress)palette_[index]->palettePress(*mouse);else palette_[index]->Click();return true;}}if(message->fromFilter())return false;return ui::Widget::onProcessMessage(message);}

};

void Scene::build(){
 if(id_=="buttons"){button(U"新建",6,6,88)->icon="plus";button(U"取消",6,100,82);button(U"删除",6,188,88)->icon="delete";button(U"禁用",32)->setEnabled(false);button(U"选择文件",58,6,270,[this]{wchar_t name[32768]{};OPENFILENAMEW dialog{};dialog.lStructSize=sizeof(dialog);dialog.hwndOwner=static_cast<HWND>(display()->nativeWindow()->nativeHandle());dialog.lpstrFile=name;dialog.nMaxFile=32768;dialog.lpstrFilter=L"Images\0*.png;*.jpg;*.jpeg;*.gif;*.bmp;*.webp;*.tif;*.tiff;*.avif;*.ico;*.svg\0\0";dialog.Flags=OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR|OFN_EXPLORER;GetOpenFileNameW(&dialog);});}
 else if(id_=="icon-button"||id_=="delete-icon-button"){int i=0;for(const auto* name:id_=="icon-button"?std::vector<const char*>{"copy","properties","delete","lock"}:std::vector<const char*>{"delete","delete","delete"}){auto b=button(U"",6,6+i*40,30);b->iconSkin=&icons_;b->icon=name;b->active=id_=="icon-button"&&i==1;b->setEnabled(i!=int(id_=="icon-button"?3:2));++i;}}
 else if(id_=="pixel-utility-icon"){auto lock=button(U"",6,6,30),eye=button(U"",6,42,30);lock->icon="lock";eye->icon="eye";lock->active=eye->active=true;lock->Click.connect([lock]{lock->active=!lock->active;lock->icon=lock->active?"lock":"unlock";lock->invalidate();});eye->Click.connect([eye]{eye->active=!eye->active;eye->icon=eye->active?"eye":"eyeOff";eye->invalidate();});icons(assets_/"utility-icons",false,40);}
 else if(id_=="tool-icons"){label(U"正常尺寸",6);icons(assets_/"tool-icons",false,18);const int next=height_+10;label(U"大号尺寸",next);icons(assets_/"tool-icons/large",false,next+12);}
 else if(id_=="pointer-icons")icons(assets_/"cursors");
 else if(id_=="anchor-preset-icons"){const char* names[]{"nw","n","ne","w","center","e","sw","s","se"};for(int i=0;i<9;++i){auto b=button(U"",6+i/3*24,6+i%3*24,23);b->iconSkin=&icons_;b->icon="anchor-preset-"+std::string(names[i]);b->active=i==4;choices_.push_back(b);b->Click.connect([this,b]{for(auto item:choices_){item->active=item==b;item->invalidate();}});}}
 else if(id_=="context-menu"){auto more=button(U"更多",6);std::vector<PixelButton*> rows;for(int i=0;i<3;++i){auto b=button(i==0?U"关闭":i==1?U"复制视图":U"打开文件夹",32+i*22);b->iconSkin=&icons_;b->icon=i==0?"close":i==1?"copy":"folderOpen";b->setEnabled(i!=2);rows.push_back(b);}more->Click.connect([rows]{for(auto b:rows)b->setVisible(!b->isVisible());});for(auto b:rows)b->Click.connect([rows]{for(auto item:rows)item->setVisible(false);});}
 else if(id_=="segmented")segmented({U"画笔",U"橡皮",U"移动"},0,6,2);
 else if(id_=="number-input"){
  const auto row=[](int index){return UiSpacing::padding+index*(textControlHeight+UiSpacing::group);};
  auto first=number(16,1,64,row(0)),second=number(16,1,64,row(1));auto untitled=number(8,1,64,row(2));(void)untitled;
  auto hint=number(1,1,64,row(3));hint->setText("");hint->numericMixed=[] {return true;};hint->Change.connect([hint]{hint->setText("");});
  auto sliderNumber=number(24,1,64,row(4));auto slider=range(24,1,64,row(5));slider->setVisible(false);sliderNumber->Change.connect([sliderNumber,slider]{try{slider->value=std::clamp(int(std::stod(sliderNumber->text())),1,64);slider->invalidate();}catch(...){}});slider->changed=[sliderNumber](int value){sliderNumber->setText(std::to_string(value));};
  auto disabled=number(32,1,64,row(5));disabled->setEnabled(false);
  sliderNumber->focus=[this,slider,disabled,step=row(1)-row(0)]{
   if(slider->isVisible())return;
   for(auto& place:places_)if(place.widget==disabled)place.y+=step;
   disabled->setBounds(gfx::Rect(disabled->bounds()).offset(0,step*uiScale));
   slider->setVisible(true);
  };first->Change.connect([first,second]{second->setText(first->text());});second->Change.connect([first,second]{first->setText(second->text());});
 }
 else if(id_=="text-input"){std::vector<PixelEntry*> fields;for(int i=0;i<3;++i){auto e=new PixelEntry(font_,skin_);e->setText("MoonSprite");e->setEnabled(i!=2);put(e,6,UiSpacing::padding+i*(textControlHeight+UiSpacing::group),270);fields.push_back(e);}for(auto e:fields)e->Change.connect([this,e,fields]{text_=unicodeText(e->text());for(auto other:fields)if(other!=e)other->setText(e->text());});}
 else if(id_=="text-area-input"){auto e=new PixelTextArea(font_,skin_);e->setValue(text("descriptionValue"));put(e,6,6,270,100);}
 else if(id_=="themed-select"){std::vector<std::u32string> options;std::map<int,std::u32string> groups;for(const auto& value:data_.GetNamedArray(L"selectGroups")){const auto group=value.GetObject();groups.emplace(int(options.size()),copy(group,L"label"));for(const auto& option:group.GetNamedArray(L"options"))options.push_back(copy(option.GetObject(),L"label"));}std::vector<PixelDropdown*> controls;for(int i=0;i<3;++i){auto d=dropdown(options,0,UiSpacing::padding+i*(textControlHeight+UiSpacing::group));d->optionGroups=groups;d->setEnabled(i!=2);controls.push_back(d);}for(auto d:controls)d->changed=[controls](int value){for(auto control:controls)control->setSelectedIndex(value);};}
 else if(id_=="gradient-dither-select")dropdown({U"平滑",U"Bayer 2",U"Bayer 4",U"Bayer 8",U"棋盘",U"对角",U"反对角",U"水平",U"垂直"},2,6);
 else if(id_=="range"){for(int i=0;i<3;++i)range(64,1,64,6+i*26)->setEnabled(i!=2);for(auto s:ranges_)s->changed=[this](int value){for(auto other:ranges_){other->value=value;other->invalidate();}};}
 else if(id_=="checkbox"){checkbox(U"完美像素",true,6);checkbox(U"禁用",false,32,true);}
 else if(id_=="switch"||id_=="live-preview-toggle"){auto t=new PixelSwitch(font_,skin_,id_=="switch"?U"自动选择":U"实时预览",true,[this](bool v){sample_=v;});put(t,6,6,270);if(id_=="switch"){auto off=new PixelSwitch(font_,skin_,U"禁用",false,[](bool){});off->setEnabled(false);put(off,6,32,270);}}
 else if(id_=="touch-controls"){segmented({U"按住",U"锁定"},0,6);auto b=new TabletPressButton(font_,skin_,U"取色");b->holdChanged=[b](bool v){b->active=v;b->invalidate();};for(int i=0;i<2;++i)choices_[i]->Click.connect([b,i]{b->cancelPress();b->latched=i!=0;});put(b,6,32,270);auto e=number(16,1,64,58);auto slider=range(16,1,64,84);e->Change.connect([e,slider]{try{slider->value=std::clamp(int(std::stod(e->text())),1,64);slider->invalidate();}catch(...){}});slider->changed=[e](int value){e->setText(std::to_string(value));};button(U"禁用",110)->setEnabled(false);}
 else if(id_=="settings-navigation")segmented({U"常规",U"主题",U"文件"},0,6);
 else if(id_=="form-field"){label(U"大小",6);number(16,1,64,22);label(U"请输入数值",48);}
 else if(id_=="settings-section-header"){label(U"颜色设置",6);auto restore=button(U"恢复",22,6,130);restore->icon="restore";auto add=button(U"新建",22,142,134);add->icon="plus";}
 else if(id_=="settings-section"){label(U"显示设置 · 共享表面",6);auto state=new PixelSwitch(font_,skin_,U"显示网格",true,[](bool){});put(state,6,22,270);auto pixels=checkbox(U"完美像素",true,48);settingsBody_={state,pixels};state->Click.connect([state,pixels]{pixels->setChecked(state->checked());});pixels->Click.connect([state,pixels]{state->active=pixels->checked();state->invalidate();});}
 else if(id_=="outline-stroke-controls"){
  constexpr int row=UiSpacing::padding,step=textControlHeight+UiSpacing::related;
  number(3,1,64,row);
  dropdown({U"外部",U"内部",U"两侧"},0,row+step);
  segmented({U"圆形",U"方形",U"水平",U"垂直"},0,row+2*step);
  constexpr int directions=row+2*step+textControlHeight+UiSpacing::group;
  for(int i=0;i<8;++i){auto b=button(U"",directions+i/4*step,UiSpacing::padding+i%4*(30+UiSpacing::related),30);b->iconSkin=&icons_;b->icon=(outlineMask_&(1<<i))?"outline-direction-on":"outline-direction-off";directionButtons_.push_back(b);b->Click.connect([this,i]{outlineMask_^=1<<i;for(int n=0;n<8;++n){directionButtons_[n]->icon=(outlineMask_&(1<<n))?"outline-direction-on":"outline-direction-off";directionButtons_[n]->invalidate();}for(int n=0;n<4;++n){choices_[n]->active=n==1&&outlineMask_==255;choices_[n]->invalidate();}});}for(int i=0;i<4;++i)choices_[i]->Click.connect([this,i]{const int masks[]{90,255,24,66};outlineMask_=masks[i];for(int n=0;n<8;++n){directionButtons_[n]->icon=(outlineMask_&(1<<n))?"outline-direction-on":"outline-direction-off";directionButtons_[n]->invalidate();}});}
 else if(id_=="scrollbar"){put(new ScrollExample(font_,skin_),6,6,270,174);}
 else if(id_=="panel-header"){label(U"栏目",6);button(U"显示",24,6,130)->icon="eye";button(U"设置",24,142,134)->icon="properties";label(U"可拖动的栏目",54);}
 else if(id_=="layer-row"){auto row=button(U"前景图层 · 正常 100%",6);row->active=true;row->Click.connect([row]{row->active=!row->active;row->invalidate();});checkbox(U"可见",true,32);checkbox(U"锁定",false,58);button(U"图层组 · 正常 100%",84)->icon="folderOpen";}
 else if(id_=="swatches"){const auto values=data_.GetNamedArray(L"swatches");for(std::uint32_t i=0;i<values.Size();++i){auto b=new LibrarySwatch(font_,skin_,U"",[]{});put(b,6+int(i)%8*31,6+int(i)/8*31,32,32);b->paletteCell=true;b->paletteSharedSelection=true;b->swatch=0;const auto value=values.GetAt(i);b->emptySlot=value.ValueType()==JsonValueType::Null;b->paletteCell=true;b->foregroundMarker=i==0;b->paletteMarkerSize=2;if(value.ValueType()==JsonValueType::String){const auto text=winrt::to_string(value.GetString());if(text!="transparent"){const auto rgb=std::uint32_t(std::stoul(text.substr(1),nullptr,16));b->swatch=0xff000000|((rgb>>16)&255)|(rgb&0xff00)|((rgb&255)<<16);}}b->active=i==0;b->paletteViewport=[this]{return bounds();};b->paintSelection=[this](ui::Graphics& g,gfx::Point origin){paintPaletteContour(skin_,contour(),g,origin,bounds(),false);};palette_.push_back(b);b->Click.connect([this,b]{chooseSwatch(b,(GetKeyState(VK_SHIFT)&0x8000)!=0);});b->palettePress=[this,b](const ui::MouseMessage& mouse){chooseSwatch(b,mouse.shiftPressed());};}}
 else if(id_=="modal-shell"||id_=="dialog-header"){label(U"示例对话框",6);label(U"这是对话框的内容区域。",32);button(U"取消",58,6,130);button(U"确定",58,142,134);}
 else if(id_=="save-progress"){sample_=64;label(text("exporting"),6,34);label(text("encodingVideo"),22,34);auto progress=range(64,0,100,38);progress->percentage=true;progress->setEnabled(false);auto b=button(text("finishExport"),64);b->Click.connect([this,progress,b]{progress->value=progress->value==64?100:64;sample_=progress->value;progress->invalidate();labels_[0].second=text(progress->value==100?"exportComplete":"exporting");labels_[1].second=text(progress->value==100?"videoExported":"encodingVideo");b->caption=text(progress->value==100?"ok":"finishExport");b->invalidate();invalidate();});}
 else if(id_=="status"){label(text("advancedEnabled"),6);label(text("restoreShortcut"),26);}
 else if(id_=="tooltip"){auto b=button(U"悬浮描述",6);auto tips=new ui::TooltipManager;addChild(tips);tips->addTooltipFor(b,utf8Text(text("tooltipContent")));}
 else if(id_=="tool-options"){label(U"画笔",6);button(U"返回",22);auto size=number(4,1,64,48);size->Change.connect([size]{size->setText("4");});button(U"撤销",74,6,130);button(U"重做",74,142,134);}
 else if(id_=="pressure-options"){
  effect_=2;
  dynamics_.effects[0]={dynamics::Sensor::None,20,100,0,100,dynamics::Curve::Linear,false};dynamics_.effects[1]={dynamics::Sensor::None,25,100,50,2400,dynamics::Curve::Linear,true};dynamics_.effects[2]={dynamics::Sensor::Pressure,0,100,10,90,dynamics::Curve::Linear,false};dynamics_.effects[3]={dynamics::Sensor::None,-180,180,0,100,dynamics::Curve::Linear,false};dynamics_.gradientDither=2;
  segmented({U"关闭",U"开启",U"固有"},1,6);for(int i=0;i<3;++i)choices_[i]->Click.connect([this,i]{pressureMode_=i;pressureOpen_=true;for(auto& p:places_)if(p.y>=110)p.widget->setVisible(true);for(int effect:{0,1,2}){auto& m=dynamics_.effects[effect];m.sensor=i==0?dynamics::Sensor::None:effect==1?dynamics::Sensor::Speed:dynamics::Sensor::Pressure;m.inputMin=effect==1?50:0;m.inputMax=effect==1?2400:70;m.curve=effect==1?dynamics::Curve::Linear:dynamics::Curve::Hard;}dynamics_.effects[3].sensor=dynamics::Sensor::None;syncDynamics();});
  segmented({U"画笔",U"橡皮"},0,32);checkbox(U"完美像素",true,58);
  pressureTrigger_=button(U"笔刷动态",84);pressureTrigger_->Click.connect([this]{pressureOpen_=!pressureOpen_;for(auto& p:places_)if(p.y>=110)p.widget->setVisible(pressureOpen_);});
  effectControl_=dropdown({U"大小",U"强度",U"渐变",U"角度"},effect_,110);effectControl_->changed=[this](int value){effect_=value;syncDynamics();};
  sensorControl_=dropdown({U"无传感器",U"压力",U"速度"},0,136);sensorControl_->changed=[this](int value){dynamics::selectSensor(dynamics_,effect_,dynamics::Sensor(value));if(value&&pressureMode_!=2)pressureMode_=1;syncDynamics();};
  for(int i=0;i<4;++i){mappingFields_[i]=number(i==0?20:i==1?100:i==2?0:100,i<2?-180:0,i<2?180:4000,162+i*26);mappingFields_[i]->Change.connect([this,i]{if(sync_)return;try{auto& m=dynamics_.effects[effect_];double* fields[]{&m.outputMin,&m.outputMax,&m.inputMin,&m.inputMax};*fields[i]=std::stod(mappingFields_[i]->text());m=dynamics::normalize(m,effect_);syncDynamics();}catch(...){}});}
  // Actual ComponentLibrary preview passes fixed46% /1380px/s telemetry;
  // it must never subscribe to editor/OS input or become a drawing document.
  constexpr std::uint64_t previewDocument=0xffffffffffffffffULL;
  previewTelemetry_=std::make_shared<BrushDynamicsTelemetry>([previewDocument]{return previewDocument;},[this]{return display();},false);previewTelemetry_->pending=previewTelemetry_->snapshot={previewDocument,46.,1380.,true};
  sensorRange_=new BrushDynamicsRange(skin_,font_,[this]{return dynamics_.effects[effect_];},[this](bool maximum,double value){auto& mapping=dynamics_.effects[effect_];(maximum?mapping.inputMax:mapping.inputMin)=value;mapping=dynamics::normalize(mapping,effect_);syncDynamics();},previewTelemetry_);put(sensorRange_,6,266,270,32);
  curveControl_=dropdown({U"柔和",U"线性",U"硬"},1,302);curveControl_->changed=[this](int value){dynamics_.effects[effect_].curve=dynamics::Curve(value);syncDynamics();};segmented({U"正向",U"反向"},0,328);const auto offset=choices_.size()-2;for(int i=0;i<2;++i)choices_[offset+i]->Click.connect([this,i]{dynamics_.effects[effect_].inverse=i!=0;syncDynamics();});
  chart_=new BrushDynamicsChart(skin_,font_,[this]{return dynamics_.effects[effect_];},[]{return dynamics::Input{.46,1380,true};});put(chart_,6,354,270,76);auto dither=dropdown({U"平滑",U"Bayer 2",U"Bayer 4",U"Bayer 8",U"棋盘",U"对角",U"反对角",U"水平",U"垂直"},2,436);dither->changed=[this](int value){dynamics_.gradientDither=value;};syncDynamics();
 }
 else if(id_=="color-picker"){for(int i=0;i<5;++i){const char* names[]{"variant.moonSquare","variant.moonTriangle","variant.svSquare","variant.hsSquare","variant.wheel"};label(text(names[i]),6+i*240);auto p=new NativeColorPicker(font_,skin_,assets_/"color-picker");p->setScheme(i<2?ColorPickerScheme::MoonRing:i==2?ColorPickerScheme::SvSquare:i==3?ColorPickerScheme::HsSquare:ColorPickerScheme::Wheel);if(i==1)p->setMoonField(PickerMoonField::HslTriangle);p->setQuantization({});p->syncColors(color_,secondary_);pickers_.push_back(p);p->changed=[this](std::uint32_t value,bool secondary){if(secondary)secondary_=value;else color_=value;for(auto picker:pickers_)picker->syncColors(color_,secondary_);};put(p,6,22+i*240,220,214);}}
 else if(id_=="color-value"){previewColor(6,color_);previewColor(32,color_);previewColor(58,transparent_);previewColor(84,color_,true);}
 else if(id_=="panel-dock"){label(U"画布",6,6,180);label(U"颜色",6,194,80);button(U"停靠栏目",26,194,82);range(64,0,100,52,194,82);}
 else if(id_=="brush-thumbnail"||id_=="tileset-tile-thumbnail"){
  const bool brush=id_=="brush-thumbnail";const auto sources=brush?data_.GetNamedArray(L"brushes"):JsonArray{};const auto tileset=data_.GetNamedObject(L"tileset");
  const int count=brush?3:4;
  for(int i=0;i<count;++i){std::vector<std::uint32_t> pixels;int w,h;
   if(brush){const auto source=sources.GetAt(i==2?0:i).GetObject();w=int(source.GetNamedNumber(L"width"));h=int(source.GetNamedNumber(L"height"));for(const auto& value:source.GetNamedArray(L"colors"))pixels.push_back(std::uint32_t(value.GetNumber()));}
   else {w=int(tileset.GetNamedNumber(L"tileWidth"));h=int(tileset.GetNamedNumber(L"tileHeight"));const auto bytes=tileset.GetNamedArray(L"pixels");const int columns=int(tileset.GetNamedNumber(L"columns"));for(int y=0;y<h;++y)for(int x=0;x<w;++x){const auto offset=(y*w*columns+i*w+x)*4;std::uint32_t color=0;for(int channel=0;channel<4;++channel)color|=std::uint32_t(bytes.GetAt(offset+channel).GetNumber())<<(channel*8);pixels.push_back(color);}}
   auto b=new LibraryThumbnail(font_,skin_,w,h,std::move(pixels));put(b,6+i*60,6,54,54);b->paletteCell=b->paletteSharedSelection=true;b->paletteViewport=[this]{return bounds();};b->paintSelection=[this](ui::Graphics& g,gfx::Point origin){paintPaletteContour(skin_,contour(),g,origin,bounds(),false);};b->active=i==(brush?0:1);b->setEnabled(i!=count-1);palette_.push_back(b);choices_.push_back(b);b->Click.connect([this,b]{for(auto other:choices_){other->active=other==b;other->invalidate();}invalidate();});
  }
 }
 else throw std::runtime_error("Missing native component preview: "+id_);
 // All icon-bearing controls use the original migrated icon atlas.
 controlIcons_=std::make_shared<Skin>(icons_);for(const auto* name:{"lock","unlock","eye","eyeOff","outline-direction-on","outline-direction-off","pressure-dynamics"})for(const auto* suffix:{"","-disabled"}){const auto key=std::string(name)+suffix;if(!controlIcons_->assets.patches.count(key))controlIcons_->assets.patches[key]=importSkinPng(assets_/"utility-icons"/(key+".png"),128);}for(const auto& place:places_)if(auto b=dynamic_cast<PixelButton*>(place.widget))if(!b->icon.empty()&&(!b->iconSkin||b->iconSkin==&icons_)){if(!b->caption.empty())b->iconWithCaption=true;if(!controlIcons_->assets.patches.count(b->icon)){const auto source=assets_/"utility-icons"/(b->icon+".png");if(!std::filesystem::exists(source))throw std::runtime_error("Missing migrated component icon: "+source.u8string());controlIcons_->assets.patches[b->icon]=importSkinPng(source,128);}b->iconSkin=controlIcons_.get();}
}

class Library final:public PixelDialog {
 const PixelFont& font_;const Skin& skin_;const Skin& icons_;std::filesystem::path assets_;JsonObject data_;std::vector<Entry> entries_;
 PixelEntry* search_;PixelDropdown* category_;HelpPane* list_;HelpPane* details_;ui::View* preview_;Scene* scene_=nullptr;PixelButton *close_,*done_;
 std::vector<int> matches_;int selected_=1;
 const std::vector<std::string> categories_{"all","controls","forms","panels","dialogs","editor"};
 void filter(){matches_.clear();const auto query=folded(trimmed(unicodeText(search_->text())));const auto category=categories_.at(category_->selectedIndex());std::vector<HelpPane::Block> rows;for(int i=0;i<int(entries_.size());++i){const auto& e=entries_[i];const auto haystack=folded(e.search);if((category=="all"||e.category==category)&&haystack.find(query)!=std::u32string::npos){matches_.push_back(i);rows.push_back({e.name,i,false});}}if(rows.empty())rows.push_back({U"没有匹配的组件",-1,false});list_->setBlocks(std::move(rows));list_->setActive(selected_);invalidate();}
 void select(int index){if(index<0||index>=int(entries_.size()))return;selected_=index;if(scene_){preview_->viewport()->removeChild(scene_);delete scene_;scene_=nullptr;}scene_=new Scene(font_,skin_,icons_,assets_,data_,entries_[index].id);preview_->attachToView(scene_);preview_->updateView(false);preview_->setViewScroll({0,0});const auto& e=entries_[index];details_->setBlocks({{e.name,-1,true},{e.description},{U"来源",-1,true},{e.source},{U"标签",-1,true},{e.tags}});list_->setActive(index);invalidate();}
public:
 Library(const PixelFont& f,const Skin& s,const Skin& icons,std::filesystem::path assets):PixelDialog(s,"",ClickBehavior::DoNothingOnClick,EnterBehavior::DoNothingOnEnter),font_(f),skin_(s),icons_(icons),assets_(std::move(assets)),data_(catalog(assets_)),entries_(entries(data_)){
  setAutoRemap(false);setWantFocus(true);search_=new PixelEntry(f,s);search_->setPlaceholder(utf8Text(U"搜索组件"));addChild(search_);search_->Change.connect([this]{filter();});category_=new PixelDropdown(f,s);std::vector<std::u32string> labels{U"全部",U"控件",U"表单",U"栏目",U"弹窗",U"编辑器"};for(int i=0;i<6;++i){const auto count=i?std::count_if(entries_.begin(),entries_.end(),[&](const auto& e){return e.category==categories_[i];}):int(entries_.size());labels[i]+=U" · "+unicodeText(std::to_string(count));}category_->setOptions(std::move(labels));category_->setSelectedIndex(0);category_->changed=[this](int){filter();};addChild(category_);list_=new HelpPane(f,s);addChild(list_);list_->selected=[this](int i){select(i);};details_=new HelpPane(f,s);addChild(details_);preview_=new ui::View;addChild(preview_);close_=new PixelButton(f,s,U"",[this]{closeWindow(nullptr);});close_->iconSkin=&icons_;close_->icon="close";close_->skinStyle="icon_button";addChild(close_);done_=new PixelButton(f,s,U"完成",[this]{closeWindow(nullptr);});addChild(done_);filter();select(1);
 }
 gfx::Size minimumDialogSize(int)const override{return {340*uiScale,270*uiScale};}
 void focusSearch(){search_->requestFocus();}
 void verify(const std::filesystem::path& output){
  auto snapshot=[&](const std::filesystem::path& path){
   // verify() runs synchronously inside one UI Timer callback. Its rapid scene
   // loop does not advance the normal timer pump; layout captures need settled
   // styles rather than a frozen first entrance frame. Motion assertions above
   // remain separate from these final-state layout screenshots.
   ui_motion::finishStyles();
   std::filesystem::create_directories(path.parent_path());bool captured=false;const auto previous=app_luminance::compositionObserver;struct Restore{std::function<void(os::Surface*)> previous;~Restore(){app_luminance::compositionObserver=std::move(previous);}}restore{previous};app_luminance::compositionObserver=[&](os::Surface* surface){captured=true;if(previous)previous(surface);writeSmokeFrame(surface,path);};manager()->invalidate();manager()->flushRedraw();manager()->dispatchMessages();display()->dirtyRect(display()->bounds());display()->flipDisplay();if(!captured)throw std::runtime_error("Component library frame not captured before swap");};
auto require=[](bool b,const char* why){if(!b)throw std::runtime_error(why);};require(entries_.size()==40&&matches_.size()==40&&entries_[selected_].id=="buttons","Component library default catalog");search_->setText("__no_component_9121__");filter();require(matches_.empty()&&entries_[selected_].id=="buttons","Filtering changed hidden selected preview");search_->setText("\xEF\xBB\xBFNUMBERINPUT\xC2\xA0");filter();require(!matches_.empty(),"Legacy case-insensitive source search");search_->setText("");filter();for(int c=0;c<6;++c){category_->setSelectedIndex(c);filter();require(!matches_.empty(),"Component category unreachable");}category_->setSelectedIndex(0);filter();for(int i=0;i<int(entries_.size());++i){select(i);require(preview_->viewScroll()==gfx::Point(0,0),"New keyed component preview must start at origin");require(scene_&&(scene_->interactiveCount()>0||scene_->id()=="status"||scene_->id()=="scrollbar"),(std::string("Missing actual native preview controls: ")+entries_[i].id).c_str());manager()->invalidate();manager()->flushRedraw();manager()->dispatchMessages();scene_->exercise();preview_->setViewScroll({0,std::max(0,scene_->contentHeight()*uiScale-preview_->bounds().h)});manager()->invalidate();manager()->flushRedraw();manager()->dispatchMessages();}std::filesystem::create_directories(output);for(const auto* id:{"buttons","tool-icons","swatches","pressure-options","save-progress","color-picker","brush-thumbnail","number-input","text-input","themed-select","outline-stroke-controls"}){const auto found=std::find_if(entries_.begin(),entries_.end(),[&](const auto& e){return e.id==id;});select(int(found-entries_.begin()));snapshot(output/(std::string("component-library-")+id+".bmp"));if(std::string(id)=="save-progress"){scene_->toggleProgressPreview();snapshot(output/"component-library-save-progress-complete.bmp");}if(std::string(id)=="pressure-options"){preview_->setViewScroll({0,std::max(0,scene_->contentHeight()*uiScale-preview_->bounds().h)});snapshot(output/"component-library-pressure-options-bottom.bmp");}}const auto before=bounds();setBounds({before.x,before.y,minimumDialogSize(0).w,minimumDialogSize(0).h});select(1);snapshot(output/"component-library-minimum.bmp");setBounds(before);select(1);snapshot(output/"component-library.bmp");std::ofstream(output/"passed.txt")<<"All40 catalog entries/category/search/hidden selection and native preview construction exercised.\n";}
 void onResize(ui::ResizeEvent& ev)override{setBoundsQuietly(ev.bounds());const int w=bounds().w/uiScale,h=bounds().h/uiScale,left=158;auto put=[&](ui::Widget* c,gfx::Rect r){c->setBounds(uiPhysical(r).offset(bounds().origin()));};if(w<540){put(search_,{6,27,w-126,20});put(category_,{w-118,27,112,20});put(list_,{6,53,w-12,70});const int previewHeight=std::max(55,(h-170)*2/3);put(preview_,{6,129,w-12,previewHeight});put(details_,{6,135+previewHeight,w-12,std::max(20,h-167-previewHeight)});put(done_,{w-66,DialogLayout::footer(h),60,20});layoutHeaderButton(close_);return;}put(search_,{6,27,left,20});put(category_,{6,49,left,20});put(list_,{6,75,left,h-107});const int right=w-left-24;put(preview_,{left+12,27,right,std::max(70,(h-74)*3/5)});const int top=27+std::max(70,(h-74)*3/5)+6;put(details_,{left+12,top,right,std::max(20,h-top-32)});put(done_,{w-66,DialogLayout::footer(h),60,20});layoutHeaderButton(close_);}
 void paintDialogContents(ui::PaintEvent& ev)override{auto& g=*ev.graphics();UiPaintScale scale(g);const auto r=uiLogical(clientBounds());drawDialogTitle(font_,g,r,U"组件库");font_.draw(g,U"已登记 40 个组件",r.x+6,r.y2()-21,skin_["muted"]);}
 bool onProcessMessage(ui::Message* m)override{if(m->fromFilter()&&m->type()==ui::kMouseDownMessage){if(manager()->getForegroundWindow()==this&&!bounds().contains(static_cast<ui::MouseMessage*>(m)->positionForDisplay(display()))){closeWindow(nullptr);return true;}return false;}if(processDialogGeometry(m))return true;if(m->type()==ui::kKeyDownMessage&&static_cast<ui::KeyMessage*>(m)->scancode()==ui::kKeyEsc){closeWindow(nullptr);return true;}return PixelPopupWindow::onProcessMessage(m);}
};
}
void showComponentLibrary(const PixelFont& f,const Skin& skin,const Skin& icons,const std::filesystem::path& assets,ui::Display* display,gfx::Rect area,bool verify){
 wchar_t local[32768]{};GetEnvironmentVariableW(L"LOCALAPPDATA",local,32768);
 const auto root=verify?assets.parent_path()/"component-library-test-owned":std::filesystem::path(local)/L"MoonSprite"/L"Native";
 const auto file=root/"component-library-layout-v1.txt";gfx::Rect saved;bool readable=true;
 try{if(std::filesystem::exists(file)){std::ifstream in(file);std::string tag;int x,y,w,h;if(!(in>>tag>>x>>y>>w>>h)||tag!="component-library-layout-v1"||w<1||h<1||w>32768||h>32768||!(in>>std::ws).eof())throw std::runtime_error("Invalid component library geometry");saved={x,y,w,h};}}catch(const std::exception& e){readable=false;std::fprintf(stderr,"Component library layout unavailable: %s\n",e.what());}
 Library popup(f,skin,icons,assets);popup.setDisplay(display,false);const auto size=popup.minimumDialogSize(area.w);
 int w=std::min(area.w-12*uiScale,std::max(size.w,saved.isEmpty()?650*uiScale:saved.w)),h=std::min(area.h-12*uiScale,std::max(size.h,saved.isEmpty()?440*uiScale:saved.h));
 const int x=saved.isEmpty()?area.x+(area.w-w)/2:std::clamp(saved.x,area.x,std::max(area.x,area.x2()-w)),y=saved.isEmpty()?area.y+(area.h-h)/2:std::clamp(saved.y,area.y,std::max(area.y,area.y2()-h));popup.setBounds({x,y,w,h});
 ui::Timer timer(120,&popup);std::exception_ptr error;if(verify){timer.Tick.connect([&]{timer.stop();try{popup.verify(assets.parent_path()/"component-library-test-owned");}catch(...){error=std::current_exception();}popup.closeWindow(nullptr);});timer.start();}
 auto manager=ui::Manager::getDefault();manager->addMessageFilter(ui::kMouseDownMessage,&popup);
 try{popup.focusSearch();popup.openWindowInForeground();}catch(...){manager->removeMessageFilter(ui::kMouseDownMessage,&popup);throw;}manager->removeMessageFilter(ui::kMouseDownMessage,&popup);timer.stop();
 if(readable)try{std::filesystem::create_directories(root);const auto r=popup.bounds();const auto text=std::string("component-library-layout-v1 ")+std::to_string(r.x)+" "+std::to_string(r.y)+" "+std::to_string(r.w)+" "+std::to_string(r.h)+"\n";io::commitAtomicBytes(file,{text.begin(),text.end()});}catch(const std::exception& e){std::fprintf(stderr,"Component library layout save failed: %s\n",e.what());}
 if(error)std::rethrow_exception(error);
}
}
