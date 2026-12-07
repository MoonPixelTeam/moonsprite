#include "native_widgets.h"
#include "native_extension_sprite.h"
#include "extension_image_codec.h"
#include "canvas_renderer.h"
#include "extension_form_window.h"
#include "ui_frame_capture.h"
#include <fstream>
#include <thread>
#include "ui/display.h"
#include "ui/manager.h"
#include "ui/window.h"
#include "ui/layer.h"
#include "ui/message.h"
#include "ui/system.h"
#include "os/system.h"
namespace moon {
namespace {
using namespace winrt::Windows::Data::Json;
using extension::WindowValue;using extension::WindowObject;
void require(bool ok,const char* why){if(!ok)throw std::invalid_argument(why);}
double number(const WindowObject& p,const wchar_t* name,double fallback){if(!p.HasKey(name))return fallback;require(p.GetNamedValue(name).ValueType()==JsonValueType::Number,"Sprite coordinate must be a number");const auto n=p.GetNamedNumber(name);require(std::isfinite(n),"Sprite coordinate must be finite");return n;}
JsonObject rect(double x,double y,double w,double h){JsonObject out;out.Insert(L"x",JsonValue::CreateNumberValue(x));out.Insert(L"y",JsonValue::CreateNumberValue(y));out.Insert(L"width",JsonValue::CreateNumberValue(w));out.Insert(L"height",JsonValue::CreateNumberValue(h));return out;}
JsonObject rect(const extension::ImageFrameBounds& value){return rect(value.x,value.y,value.width,value.height);}
class Sprite final:public ui::Widget,public extension::JsFormPresentation {
 const PixelFont& font_;const Skin& skin_;ui::Widget& owner_;ui::Display* display_;extension::JsFormCallbacks callbacks_;
 extension::WindowDefinition bounds_;extension::FormImageTask load_;extension::FormImage sheet_;std::wstring loaded_,loading_;int fw_=0,fh_=0,count_=0,lw_=0,lh_=0,lc_=0,frame_=0,scale_=2;bool mirrored_=false,closed_=false,visible_=true,hover_=false,focused_=true,pressed_=false,presented_=false,displayHidden_=false;gfx::Point lastScreen_,hostOrigin_;
 ui::UILayerRef sprite_;os::SurfaceRef frameSurface_;std::vector<std::uint32_t> mirroredFrame_;gfx::Rect imageBox_;gfx::Region clip_;
 struct Bubble{bool visible=false;std::u32string text;extension::ImageFrameBounds anchor;ui::UILayerRef layer;gfx::Rect box;int scroll=0;int paintedScroll=-1;bool textChanged=true;std::vector<std::u32string> lines;};Bubble info_,notice_;
 gfx::Size hostSize_;std::shared_ptr<const SkinBitmap> bubbleMaterial_;gfx::Color bubbleInk_=0;bool bubbleSystemFont_=false;
 struct Drag {
  gfx::Point press;
  double x,y;
  bool moved=false;
 };
 bool nativeDrag_=false;
 std::optional<Drag> drag_;
 static constexpr int bubbleLineHeight=11;
 static std::vector<Sprite*>& all(){static std::vector<Sprite*> value;return value;}
 void event(const char* kind,const gfx::Point& screen={},bool opaque=false,bool hidden=false,int button=0){if(closed_)return;JsonObject out;out.Insert(L"type",JsonValue::CreateStringValue(L"sprite-event"));out.Insert(L"kind",JsonValue::CreateStringValue(winrt::to_hstring(kind)));out.Insert(L"opaque",JsonValue::CreateBooleanValue(opaque));out.Insert(L"hidden",JsonValue::CreateBooleanValue(hidden));out.Insert(L"screenX",JsonValue::CreateNumberValue(screen.x));out.Insert(L"screenY",JsonValue::CreateNumberValue(screen.y));const auto point=display_->nativeWindow()->pointFromScreen(screen);out.Insert(L"clientX",JsonValue::CreateNumberValue(double(point.x)/uiScale-bounds_.x));out.Insert(L"clientY",JsonValue::CreateNumberValue(double(point.y)/uiScale-bounds_.y));out.Insert(L"pointerId",JsonValue::CreateNumberValue(1));out.Insert(L"button",JsonValue::CreateNumberValue(button));if(drag_)out.Insert(L"nativeDrag",JsonValue::CreateBooleanValue(true));const bool bubble=(info_.visible&&info_.box.contains(point))||(notice_.visible&&notice_.box.contains(point));out.Insert(L"spriteTarget",JsonValue::CreateBooleanValue(hasCapture()||(!bubble&&imageBox_.contains(point))));callbacks_.send(std::move(out));}
 gfx::Region available()const{gfx::Region region(display_->bounds());region&=gfx::Region(gfx::Rect(int(std::floor(bounds_.x*uiScale)),int(std::floor(bounds_.y*uiScale)),int(std::ceil(bounds_.width*uiScale)),int(std::ceil(bounds_.height*uiScale))));for(auto* window:display_->getWindows()){if(window==owner_.window())break;if(window->isVisible())region-=gfx::Region(window->bounds());}return region;}
 void erase(ui::UILayerRef& layer){if(layer){display_->dirtyRect(layer->bounds());display_->removeLayer(layer);layer.reset();}}
 void reorder(){auto layers=display_->layers();std::vector<ui::UILayerRef> other;for(std::size_t i=1;i<layers.size();++i){bool pet=false;for(auto* entry:all())if(layers[i]==entry->sprite_||layers[i]==entry->info_.layer||layers[i]==entry->notice_.layer){pet=true;break;}if(!pet)other.push_back(layers[i]);display_->removeLayer(layers[i]);}for(auto* entry:all())for(auto& layer:{entry->sprite_,entry->info_.layer,entry->notice_.layer})if(layer)display_->addLayer(layer);for(auto& layer:other)display_->addLayer(layer);}
 void install(ui::UILayerRef& layer,os::SurfaceRef surface,gfx::Point position){if(!layer){layer=ui::UILayer::Make();os::Paint paint;paint.blendMode(os::BlendMode::SrcOver);layer->setPaint(paint);display_->addLayer(layer);reorder();}else display_->dirtyRect(layer->bounds());layer->setSurface(surface);layer->setPosition(position);layer->setClipRegion(clip_);display_->dirtyRect(layer->bounds());}
 void release(){drag_.reset();pressed_=false;if(hasCapture())releaseMouse();}
 void clear(){erase(sprite_);erase(info_.layer);erase(notice_.layer);}
 void position(){if(!fw_)return;const int s=scale_*uiScale;imageBox_={int(std::floor(bounds_.x*uiScale+(bounds_.width*uiScale-fw_*s)/2)),int(std::floor((bounds_.y+bounds_.height-200)*uiScale-fh_*s)),fw_*s,fh_*s};if(sprite_&&sprite_->bounds().origin()!=imageBox_.origin()){display_->dirtyRect(sprite_->bounds());sprite_->setPosition(imageBox_.origin());display_->dirtyRect(sprite_->bounds());}}
 bool couldHit(gfx::Point point)const{
  return visible_&&!displayHidden_&&presented_&&
   (imageBox_.contains(point)||(info_.visible&&info_.box.contains(point))||
    (notice_.visible&&notice_.box.contains(point)));
 }
 bool alphaAt(gfx::Point point,bool current,const gfx::Region& clip)const{
  if(!visible_||displayHidden_||!presented_||!fw_||
     !imageBox_.contains(point)||!clip.contains(point))return false;
  const int size=scale_*uiScale;
  int x=(point.x-imageBox_.x)/size;
  const int y=(point.y-imageBox_.y)/size;
  if(mirrored_)x=fw_-1-x;
  const auto offset=std::size_t(y)*fw_+x;
  return current?(sheet_.pixels[std::size_t(frame_)*fw_*fh_+offset]>>24)!=0:sheet_.unionAlpha[offset]!=0;
 }
 bool hit(gfx::Point point,const gfx::Region& clip)const{
  return alphaAt(point,false,clip)||(clip.contains(point)&&
   ((info_.visible&&info_.box.contains(point))||(notice_.visible&&notice_.box.contains(point))));
 }
 void render(){
  if(!visible_||displayHidden_||!presented_||clip_.isEmpty()||sheet_.pixels.empty()){
   erase(sprite_);return;
  }
  position();
  if(!frameSurface_||frameSurface_->width()!=fw_||frameSurface_->height()!=fh_)
   frameSurface_=os::instance()->makeRgbaSurface(fw_,fh_);
  const auto framePixels=std::size_t(fw_)*fh_;
  const auto* rgba=sheet_.pixels.data()+std::size_t(frame_)*framePixels;
  if(mirrored_){
   mirroredFrame_.resize(framePixels);
   for(int y=0;y<fh_;++y){
    const auto start=std::size_t(y)*fw_;
    std::reverse_copy(rgba+start,rgba+start+fw_,mirroredFrame_.data()+start);
   }
   rgba=mirroredFrame_.data();
  }
  uploadRgbaRegion(*frameSurface_,rgba,fw_,fh_,fw_);
  auto output=sprite_&&sprite_->surface()&&sprite_->surface()->width()==imageBox_.w&&
   sprite_->surface()->height()==imageBox_.h?sprite_->surface():
   os::instance()->makeRgbaSurface(imageBox_.w,imageBox_.h);
  os::Paint paint;paint.blendMode(os::BlendMode::Src);
  output->drawSurface(frameSurface_.get(),{0,0,fw_,fh_},{0,0,imageBox_.w,imageBox_.h},os::Sampling(),&paint);
  install(sprite_,output,imageBox_.origin());
 }
 void bubble(Bubble& value){
  if(!value.visible||!visible_||displayHidden_||clip_.isEmpty()||!fw_){erase(value.layer);return;}
  constexpr int padding=UiSpacing::padding,edge=4,spriteGap=UiSpacing::group;
  const int left=std::max(0,int(std::floor(bounds_.x*uiScale)))+edge*uiScale;
  const int right=std::min(display_->size().w,int(std::floor((bounds_.x+bounds_.width)*uiScale)))-edge*uiScale;
  const int upper=std::max(0,int(std::floor(bounds_.y*uiScale)))+edge*uiScale;
  const int lower=std::min(display_->size().h,int(std::floor((bounds_.y+bounds_.height)*uiScale)))-edge*uiScale;
  if(right<=left||lower<=upper){erase(value.layer);return;}
  const int maxWidth=std::max(1,std::min(248,(right-left)/uiScale-2*padding));
  value.lines=extension::FormWindow::layoutMessageLines(font_,value.text,maxWidth);
  int width=20;
  for(const auto& line:value.lines)width=std::max(width,extension::FormWindow::layoutMessageWidth(font_,line)+2*padding);
  width=std::max(1,std::min({width,maxWidth+2*padding,(right-left)/uiScale}));
  const int textHeight=int(value.lines.size())*bubbleLineHeight;
  const int height=std::max(1,std::min({144,textHeight+2*padding,(lower-upper)/uiScale}));
  const auto anchor=value.anchor.width?value.anchor:sheet_.silhouette;
  const int spriteScale=scale_*uiScale;
  const double anchorX=mirrored_?fw_-anchor.x-anchor.width:anchor.x;
  const int center=imageBox_.x+int((anchorX+anchor.width/2.)*spriteScale);
  const int above=imageBox_.y+anchor.y*spriteScale-spriteGap*uiScale-height*uiScale;
  const int below=imageBox_.y+(anchor.y+anchor.height)*spriteScale+spriteGap*uiScale;
  const int w=width*uiScale,h=height*uiScale;
  value.box={std::clamp(center-w/2,left,std::max(left,right-w)),
             std::clamp(above>=upper?above:below,upper,std::max(upper,lower-h)),w,h};
  value.scroll=std::clamp(value.scroll,0,std::max(0,textHeight-height+2*padding));
  if(value.layer&&value.layer->surface()&&value.layer->surface()->width()==w&&value.layer->surface()->height()==h&&
     !value.textChanged&&value.paintedScroll==value.scroll){
   if(value.layer->bounds().origin()!=value.box.origin())install(value.layer,value.layer->surface(),value.box.origin());
   else value.layer->setClipRegion(clip_);
   return;
  }
  value.textChanged=false;value.paintedScroll=value.scroll;
  auto surface=os::instance()->makeRgbaSurface(w,h);surface->clear();
  {
   ui::Graphics graphics(nullptr,surface,0,0);UiPaintScale scaling(graphics);
   skin_.draw(graphics,"tooltip",{0,0,width,height});
   graphics.clipRect({padding,padding,std::max(0,width-2*padding),std::max(0,height-2*padding)});
   int y=padding-value.scroll;
   for(const auto& line:value.lines){
    if(y+PixelFont::cell>padding&&y<height-padding)extension::FormWindow::drawMessageLine(font_,graphics,line,padding,y,skin_["text"]);
    y+=bubbleLineHeight;
   }
  }
  install(value.layer,surface,value.box.origin());
 }
 void refresh(){clip_=available();render();bubble(info_);bubble(notice_);}
 WindowValue loaded(){JsonObject out;out.Insert(L"bounds",rect(sheet_.silhouette));JsonArray frames;for(const auto& frame:sheet_.frames)frames.Append(frame.width?WindowValue(rect(frame)):WindowValue(JsonValue::CreateNullValue()));out.Insert(L"frames",frames);return out;}
 bool updateBounds(double x,double y,double width,double height){
  const bool resized=width!=bounds_.width||height!=bounds_.height;
  const bool moved=x!=bounds_.x||y!=bounds_.y;
  if(!resized&&!moved)return false;
  bounds_.x=x;bounds_.y=y;bounds_.width=width;bounds_.height=height;
  if(resized||!sprite_)refresh();
  else{
   clip_=available();
   position();
   sprite_->setClipRegion(clip_);
   bubble(info_);bubble(notice_);
  }
  return resized;
 }
 bool moveDrag(gfx::Point screen){
  auto& drag=*drag_;
  const auto delta=screen-drag.press;
  const bool started=!drag.moved&&std::hypot(delta.x,delta.y)>=5;
  drag.moved=drag.moved||started;
  if(!drag.moved)return false;

  // Match the legacy clamp against the union silhouette, in logical pixels.
  const auto& silhouette=sheet_.silhouette;
  const int silhouetteX=mirrored_?fw_-silhouette.x-silhouette.width:silhouette.x;
  const double left=(bounds_.width-fw_*scale_)/2+silhouetteX*scale_;
  const double top=bounds_.height-200+(silhouette.y-fh_)*scale_;
  const auto host=display_->size();
  const double x=std::max(-left,std::min(drag.x+double(delta.x)/uiScale,
      double(host.w)/uiScale-left-silhouette.width*scale_));
  const double y=std::max(-top,std::min(drag.y+double(delta.y)/uiScale,
      double(host.h)/uiScale-top-silhouette.height*scale_));
  updateBounds(x,y,bounds_.width,bounds_.height);
  return started;
 }
public:
 static bool handles(const ui::MouseMessage& message){
  for(auto* entry:all()){
   if(entry->closed_||(message.display()&&message.display()!=entry->display_))continue;
   if(entry->hasCapture())return true;
   const auto point=message.positionForDisplay(entry->display_);
   if(entry->couldHit(point)&&entry->hit(point,entry->available()))return true;
  }
  return false;
 }
 static bool active(){for(auto* entry:all())if(entry->visible_&&!entry->closed_&&!entry->displayHidden_)return true;return false;}
 Sprite(const PixelFont& font,const Skin& skin,ui::Widget& owner,const extension::WindowDefinition& definition,extension::JsFormCallbacks callbacks):ui::Widget(ui::kGenericWidget),font_(font),skin_(skin),owner_(owner),display_(owner.display()),callbacks_(std::move(callbacks)),bounds_(definition),visible_(definition.visible),hostSize_(display_->size()){
  owner_.addChild(this);setBounds({0,0,0,0});setTransparent(true);for(auto type:{ui::kMouseDownMessage,ui::kMouseUpMessage,ui::kMouseMoveMessage,ui::kMouseLeaveMessage,ui::kMouseWheelMessage,ui::kSetCursorMessage})ui::Manager::getDefault()->addMessageFilter(type,this);all().push_back(this);clip_=available();hostOrigin_=display_->nativeWindow()->pointToScreen({0,0});
 }
 ~Sprite()override{close();}
 void receive(const WindowValue&)override{throw std::runtime_error("Sprite rendering uses native sprite API");}
 void failure(const std::string&)override{load_.cancel();load_=extension::FormImageTask{};loading_.clear();presented_=false;release();clear();}
 void setVisible(bool visible)override{if(visible_==visible)return;visible_=visible;if(!visible){release();clear();hover_=false;}else refresh();event("visibilitychange",lastScreen_,false,!visible);}
 void close()override{if(closed_)return;load_.cancel();release();clear();frameSurface_.reset();ui::Manager::getDefault()->removeMessageFilterFor(this);all().erase(std::remove(all().begin(),all().end(),this),all().end());if(parent())parent()->removeChild(this);closed_=true;}
 std::optional<WindowValue> request(const std::string& method,const WindowObject& p)override{
  require(!closed_,"Sprite presentation is closed");if(method=="window.getBounds")return WindowValue(rect(bounds_.x,bounds_.y,bounds_.width,bounds_.height));
  if(method=="window.getHostBounds"){auto out=rect(0,0,double(display_->size().w)/uiScale,double(display_->size().h)/uiScale);out.Insert(L"screenScale",JsonValue::CreateNumberValue(uiScale));return WindowValue(out);}
  if(method=="window.getPointerPosition"){const auto point=display_->nativeWindow()->pointFromScreen(ui::get_mouse_position());auto out=rect(double(point.x)/uiScale,double(point.y)/uiScale,0,0);return WindowValue(out);}
  if(method=="window.setBounds"){auto b=p.GetNamedObject(L"bounds");const double x=number(b,L"x",bounds_.x),y=number(b,L"y",bounds_.y),w=number(b,L"width",bounds_.width),h=number(b,L"height",bounds_.height);require(std::abs(x)<=32768&&std::abs(y)<=32768&&w>=1&&h>=1&&w<=8192&&h<=8192,"Invalid sprite bounds");const bool resized=updateBounds(x,y,w,h);
   if(resized)event("resize");return WindowValue(JsonValue::CreateNullValue());}
  if(method=="sprite.capture"){if(p.GetNamedBoolean(L"active")){if(!ui::Manager::getDefault()->getCapture()||hasCapture()){captureMouse();pressed_=true;}}else release();return WindowValue(JsonValue::CreateNullValue());}
  if(method=="sprite.load"){if(drag_)release();const auto src=std::wstring(p.GetNamedString(L"src"));const int w=int(number(p,L"frameWidth",0)),h=int(number(p,L"frameHeight",0)),count=int(number(p,L"frameCount",0));if(loaded_==src&&fw_==w&&fh_==h&&count_==count&&!sheet_.pixels.empty()){presented_=false;clear();return loaded();}if(loading_.empty()){load_=extension::startSpriteImage(src,w,h,count,4*uiScale);loading_=src;lw_=w;lh_=h;lc_=count;}require(loading_==src&&lw_==w&&lh_==h&&lc_==count,"Sprite load order changed");if(load_.result.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return {};try{sheet_=load_.result.get();fw_=lw_;fh_=lh_;count_=lc_;frame_=0;presented_=false;loaded_=loading_;loading_.clear();clear();position();return loaded();}catch(...){loading_.clear();throw;}}
  if(method=="sprite.present"){const double frame=number(p,L"frame",frame_),scale=number(p,L"scale",scale_);require(frame==std::floor(frame)&&frame>=0&&frame<std::max(1,count_)&&scale==std::floor(scale)&&scale>=1&&scale<=4,"Invalid sprite frame or scale");const bool mirror=p.HasKey(L"mirrored")?p.GetNamedBoolean(L"mirrored"):mirrored_;const bool geometry=int(scale)!=scale_||mirror!=mirrored_;if(p.HasKey(L"nativeDrag"))nativeDrag_=p.GetNamedBoolean(L"nativeDrag");const bool changedFrame=!presented_||frame_!=int(frame);frame_=int(frame);scale_=int(scale);mirrored_=mirror;if(p.HasKey(L"frame"))presented_=true;if(geometry)refresh();
   else{
    auto updatedClip=available();
    if(updatedClip.skRegion()!=clip_.skRegion()){clip_=std::move(updatedClip);render();bubble(info_);bubble(notice_);}
    else if(changedFrame)render();
   }return WindowValue(JsonValue::CreateNullValue());}
  if(method=="sprite.bubble"){const auto kind=p.GetNamedString(L"kind");require(kind==L"info"||kind==L"notice","Unknown sprite bubble");auto& value=kind==L"info"?info_:notice_;value.visible=p.GetNamedBoolean(L"visible");if(p.HasKey(L"text")){auto text=unicodeText(winrt::to_string(p.GetNamedString(L"text")));require(text.size()<=16384,"Sprite bubble text exceeds limit");if(value.text!=text){value.scroll=0;value.textChanged=true;}value.text=std::move(text);}if(p.HasKey(L"bounds")&&p.GetNamedValue(L"bounds").ValueType()==JsonValueType::Object){auto a=p.GetNamedObject(L"bounds");value.anchor={int(number(a,L"x",0)),int(number(a,L"y",0)),int(number(a,L"width",0)),int(number(a,L"height",0))};}bubble(value);return WindowValue(JsonValue::CreateNullValue());}
  throw std::invalid_argument("Unsupported native sprite operation");
 }
 void pump()override{if(closed_)return;const auto material=skin_.assets.patches.find("tooltip");const auto image=material==skin_.assets.patches.end()?std::shared_ptr<const SkinBitmap>{}:material->second.bitmap;const auto ink=skin_["text"];if(image!=bubbleMaterial_||ink!=bubbleInk_||bubbleSystemFont_!=usesUiSystemFont()){bubbleMaterial_=image;bubbleInk_=ink;bubbleSystemFont_=usesUiSystemFont();info_.textChanged=notice_.textChanged=true;bubble(info_);bubble(notice_);}const auto origin=display_->nativeWindow()->pointToScreen({0,0});if(hostSize_!=display_->size()||origin!=hostOrigin_){hostSize_=display_->size();hostOrigin_=origin;release();event("moonsprite:window-host-geometry");}const bool hidden=IsIconic(static_cast<HWND>(display_->nativeWindow()->nativeHandle()))||!IsWindowVisible(static_cast<HWND>(display_->nativeWindow()->nativeHandle()));if(hidden!=displayHidden_){displayHidden_=hidden;event("visibilitychange",lastScreen_,false,hidden||!visible_);if(hidden){release();hover_=false;clear();}else refresh();}const bool focused=GetForegroundWindow()==static_cast<HWND>(display_->nativeWindow()->nativeHandle());if(focused_&&!focused){event("blur",lastScreen_);release();hover_=false;}focused_=focused;auto clip=available();if(clip.skRegion()!=clip_.skRegion()){clip_=std::move(clip);if(clip_.isEmpty())clear();else {for(auto& layer:{sprite_,info_.layer,notice_.layer})if(layer){display_->dirtyRect(layer->bounds());layer->setClipRegion(clip_);}if(!sprite_)refresh();}}if(pressed_&&!hasCapture()){pressed_=false;const auto point=display_->nativeWindow()->pointFromScreen(lastScreen_);event("lostpointercapture",lastScreen_,alphaAt(point,true,clip_));drag_.reset();}}
 bool onProcessMessage(ui::Message* message)override{
  if(!message->fromFilter())return hasCapture();if(closed_||!visible_||displayHidden_||!presented_||sheet_.pixels.empty()||(message->display()&&message->display()!=display_))return false;auto type=message->type();if(type==ui::kMouseLeaveMessage){if(hover_){hover_=false;event("pointerleave",lastScreen_);}return false;}auto mouse=dynamic_cast<ui::MouseMessage*>(message);if(!mouse)return false;
  const bool captured=hasCapture();
  if(auto* capture=ui::Manager::getDefault()->getCapture();capture&&capture!=this)return false;
  const auto point=mouse->positionForDisplay(display_);
  const bool candidate=couldHit(point);
  if(!candidate&&!captured&&!hover_)return false;
  const auto screen=mouse->screenPosition();
  lastScreen_=screen;
  if(type==ui::kMouseMoveMessage&&captured&&drag_){
   if(moveDrag(screen))event("pointermove",screen,alphaAt(point,true,clip_));
   return true;
  }
  // Pointer queries use current window stacking without advancing the
  // presentation clip. The pump still owns damage when that clip changes.
  const auto hitClip=candidate||captured?available():gfx::Region{};
  bool inside=candidate&&hit(point,hitClip);
  if(inside&&!captured)for(auto it=all().rbegin();it!=all().rend();++it){
   auto* above=*it;
   if(above==this)break;
   if(above->display_==display_&&above->couldHit(point)&&above->hit(point,above->available())){
    inside=false;break;
   }
  }
  if(type==ui::kMouseMoveMessage){if(hover_&&!inside){hover_=false;event("pointerleave",screen);}if(inside||captured){hover_=inside;event("pointermove",screen,alphaAt(point,true,hitClip));}return captured||inside;}
  if(type==ui::kSetCursorMessage&&inside){ui::set_mouse_cursor(ui::kArrowCursor);return true;}
  if(type==ui::kMouseWheelMessage&&inside){for(auto* value:{&info_,&notice_})if(value->visible&&value->box.contains(point)){value->scroll+=mouse->wheelDelta().y*bubbleLineHeight;bubble(*value);break;}return true;}
  if(type==ui::kMouseDownMessage&&inside){if(mouse->left()&&alphaAt(point,true,hitClip)){captureMouse();pressed_=true;if(nativeDrag_)drag_=Drag{screen,bounds_.x,bounds_.y};}event("pointerdown",screen,alphaAt(point,true,hitClip),false,mouse->right()?2:mouse->middle()?1:0);return true;}
  if(type==ui::kMouseUpMessage&&(inside||captured)){if(drag_&&!mouse->left())return true;if(drag_)moveDrag(screen);event(mouse->right()?"contextmenu":"pointerup",screen,alphaAt(point,true,drag_?clip_:hitClip),false,mouse->right()?2:mouse->middle()?1:0);release();return true;}return false;
 }
};
}
bool nativeJsSpritesVisible(){return Sprite::active();}
bool nativeJsSpritesHandleMouse(const ui::MouseMessage& message){return Sprite::handles(message);}
std::unique_ptr<extension::JsFormPresentation> makeNativeJsSprite(const PixelFont& font,const Skin& skin,ui::Widget& owner,const extension::WindowDefinition& definition,extension::JsFormCallbacks callbacks){return std::make_unique<Sprite>(font,skin,owner,definition,std::move(callbacks));}
void checkNativeJsSprites(const PixelFont& font,const Skin& skin,ui::Widget& owner,const std::filesystem::path& root){
 using namespace extension;using namespace winrt::Windows::Data::Json;
 // The production guard deliberately rejects input while the OS window is
 // hidden. Give this owned diagnostic a visible offscreen host, then restore.
 const auto diagnosticWindow=static_cast<HWND>(owner.display()->nativeWindow()->nativeHandle());RECT originalBounds{};require(GetWindowRect(diagnosticWindow,&originalBounds)!=FALSE,"Cannot inspect sprite diagnostic window");const bool wasHidden=!IsWindowVisible(diagnosticWindow);
 struct WindowRestore{HWND window;RECT bounds;bool hidden;~WindowRestore(){if(hidden){ShowWindow(window,SW_HIDE);SetWindowPos(window,nullptr,bounds.left,bounds.top,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);}}}windowRestore{diagnosticWindow,originalBounds,wasHidden};
 if(wasHidden){require(SetWindowPos(diagnosticWindow,nullptr,-32000,-32000,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE)!=FALSE,"Cannot position sprite diagnostic window");ShowWindow(diagnosticWindow,SW_SHOWNOACTIVATE);require(IsWindowVisible(diagnosticWindow)!=FALSE,"Sprite diagnostic host remains hidden");}
 JsonObject decode;decode.Insert(L"data",JsonValue::CreateStringValue(L"R0lGODlhBAADAIAAAAAAAP8AACH5BAkBAAAALAEAAQACAAEAAAICDAoAIfkECQEAAAAsAQABAAIAAQAAAgIMCgA7"));auto task=startMediaRequest("images.decode",std::wstring(decode.Stringify()));require(task.result.wait_for(std::chrono::seconds(10))==std::future_status::ready,"Sprite UI fixture decode timed out");const auto image=JsonObject::Parse(task.result.get());WindowDefinition definition;definition.id=L"sprite-check";definition.component=L"sprite";definition.presentation=L"overlay";definition.x=-200;definition.y=0;definition.width=680;definition.height=480;std::vector<JsonObject> events;auto callbacks=JsFormCallbacks{[&](JsonObject event){events.push_back(std::move(event));},[]{},[]{}};auto first=makeNativeJsSprite(font,skin,owner,definition,callbacks);auto* widget=dynamic_cast<ui::Widget*>(first.get());require(widget!=nullptr,"Native sprite UI widget missing");auto display=owner.display();const auto baseline=display->layers();
 JsonObject load;load.Insert(L"src",image.GetNamedValue(L"src"));load.Insert(L"frameWidth",JsonValue::CreateNumberValue(4));load.Insert(L"frameHeight",JsonValue::CreateNumberValue(3));load.Insert(L"frameCount",JsonValue::CreateNumberValue(2));auto finishLoad=[&](JsFormPresentation& view){const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(10);while(!view.request("sprite.load",load)){require(std::chrono::steady_clock::now()<end,"Sprite UI load timed out");std::this_thread::sleep_for(std::chrono::milliseconds(1));}};finishLoad(*first);
 auto frame=JsonObject::Parse(LR"({"frame":0,"scale":2,"mirrored":false})");first->request("sprite.present",frame);auto findLayer=[&](){ui::UILayerRef result;for(const auto& layer:display->layers())if(std::find(baseline.begin(),baseline.end(),layer)==baseline.end()&&layer->surface()&&layer->surface()->width()==16&&layer->surface()->height()==12)result=layer;return result;};auto layer=findLayer();require(bool(layer),"Native sprite physical layer missing");
 auto send=[&](ui::Widget& target,ui::MessageType type,gfx::Point point){ui::MouseMessage message(type,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,point);message.setDisplay(display);message.setFromFilter(true);return target.sendMessage(&message);};
 auto alpha=[&]{auto rendered=findLayer();require(bool(rendered),"Sprite layer disappeared");const auto box=rendered->bounds();int visible=0;{os::SurfaceLock lock(rendered->surface().get());for(int y=-1;y<=box.h;++y)for(int x=-1;x<=box.w;++x){const bool pixel=x>=0&&y>=0&&x<box.w&&y<box.h&&(gfx::geta(rendered->surface()->getPixel(x,y))!=0);const bool hit=send(*widget,ui::kMouseMoveMessage,box.origin()+gfx::Point(x,y));require(pixel==hit,"Sprite rendered alpha and native union input differ");if(pixel)++visible;}}require(visible==16,"Legacy offset GIF physical opaque area changed");};alpha();
 auto box=layer->bounds();gfx::Point opaque=box.origin()+gfx::Point(4,4);
 for(auto type:{ui::kMouseDownMessage,ui::kMouseUpMessage}){ui::MouseMessage middle(type,os::PointerType::Mouse,ui::kButtonMiddle,ui::kKeyNoneModifier,opaque);middle.setDisplay(display);middle.setFromFilter(true);require(widget->sendMessage(&middle)&&!widget->hasCapture(),"Middle button captured native pet drag");require(!events.empty()&&events.back().GetNamedNumber(L"button")==1,"Middle button was reported as a left click");}
 // Capture loss must carry the current frame's alpha, just as legacy
 // hitCurrentPixel(event) does, so a remaining hover is not discarded.
 auto loseCapture=[&](gfx::Point point,bool expected){first->pump();const auto begin=events.size();const bool accepted=send(*widget,ui::kMouseDownMessage,opaque);if(!accepted||!widget->hasCapture())throw std::runtime_error("Capture-loss fixture did not start: accepted="+std::to_string(accepted)+" capture="+std::to_string(widget->hasCapture())+" visible="+std::to_string(IsWindowVisible(static_cast<HWND>(display->nativeWindow()->nativeHandle())))+" iconic="+std::to_string(IsIconic(static_cast<HWND>(display->nativeWindow()->nativeHandle())))+" layer="+std::to_string(bool(findLayer()))+" windows="+std::to_string(display->getWindows().size()));send(*widget,ui::kMouseMoveMessage,point);widget->releaseMouse();first->pump();auto found=std::find_if(events.begin()+begin,events.end(),[](const auto& event){return event.GetNamedString(L"kind")==L"lostpointercapture";});require(found!=events.end()&&found->GetNamedBoolean(L"opaque")==expected,"Capture loss lost current-frame hover alpha");require(!widget->hasCapture(),"Capture loss reacquired the pointer");};
 loseCapture(opaque,true);loseCapture(box.origin()-gfx::Point(12,12),false);
 require(send(*widget,ui::kMouseDownMessage,opaque)&&widget->hasCapture(),"Native sprite did not capture an opaque press");require(send(*widget,ui::kMouseMoveMessage,box.origin()-gfx::Point(12,12)),"Native sprite lost captured movement outside its image");require(send(*widget,ui::kMouseUpMessage,opaque)&&!widget->hasCapture(),"Native sprite release retained capture");
 frame.SetNamedValue(L"nativeDrag",JsonValue::CreateBooleanValue(true));
 first->request("sprite.present",frame);
 const auto originalSurface=layer->surface();
 const auto initialEvents=events.size();
 require(send(*widget,ui::kMouseDownMessage,opaque)&&events.back().GetNamedBoolean(L"nativeDrag"),"Native drag opt-in missing from pointerdown");
 send(*widget,ui::kMouseMoveMessage,opaque+gfx::Point(4,0));
 require(layer->bounds()==box&&events.size()==initialEvents+1,"Native drag moved below the legacy threshold");
 send(*widget,ui::kMouseMoveMessage,opaque+gfx::Point(3,4));
 require(layer->bounds().origin()==box.origin()+gfx::Point(3,4)&&events.size()==initialEvents+2,"Native drag did not move synchronously at the legacy threshold");
 send(*widget,ui::kMouseMoveMessage,opaque+gfx::Point(9,7));
 require(layer->bounds().origin()==box.origin()+gfx::Point(9,7)&&layer->surface()==originalSurface&&events.size()==initialEvents+2,"Native drag queued movement or rerasterized its frame");
 send(*widget,ui::kMouseUpMessage,opaque+gfx::Point(13,9));
 const auto finalBounds=first->request("window.getBounds",JsonObject{})->GetObject();
 require(!widget->hasCapture()&&layer->bounds().origin()==box.origin()+gfx::Point(13,9)&&
     finalBounds.GetNamedNumber(L"x")==definition.x+13.0/uiScale&&finalBounds.GetNamedNumber(L"y")==definition.y+9.0/uiScale,
     "Native drag lost its final physical position");
 JsonObject restore;restore.Insert(L"bounds",rect(definition.x,definition.y,definition.width,definition.height));
 first->request("window.setBounds",restore);
 frame.SetNamedValue(L"mirrored",JsonValue::CreateBooleanValue(true));first->request("sprite.present",frame);alpha();
 JsonObject move;move.Insert(L"bounds",rect(-199.5,.5,680,480));first->request("window.setBounds",move);alpha();layer=findLayer();require(layer->bounds().x==box.x+1&&layer->bounds().y==box.y+1,"Odd physical sprite origin drifted");
 definition.x=-199.5;definition.y=.5;auto second=makeNativeJsSprite(font,skin,owner,definition,callbacks);finishLoad(*second);second->request("sprite.present",frame);auto* top=dynamic_cast<ui::Widget*>(second.get());const auto overlap=layer->bounds().origin()+gfx::Point(8,4);require(!send(*widget,ui::kMouseMoveMessage,overlap)&&send(*top,ui::kMouseMoveMessage,overlap),"Overlapping pets did not use visual stacking order");second->close();second.reset();
 ui::Window popup(ui::Window::WithoutTitleBar);popup.setAutoRemap(false);popup.setWantFocus(false);popup.setDisplay(display,false);popup.openWindow();popup.setBounds(display->bounds());
 ui::MouseMessage occluded(ui::kMouseMoveMessage,os::PointerType::Mouse,ui::kButtonNone,ui::kKeyNoneModifier,overlap);
 occluded.setDisplay(display);
 require(!nativeJsSpritesHandleMouse(occluded)&&!send(*widget,ui::kMouseDownMessage,overlap),
         "Native modal clipping left the sprite consuming input");
 first->pump();
 require(!findLayer(),"Pointer hit testing swallowed the presentation clip change");
 popup.closeWindow(nullptr);first->pump();alpha();
 JsonObject bubble; bubble.Insert(L"kind",JsonValue::CreateStringValue(L"notice"));bubble.Insert(L"visible",JsonValue::CreateBooleanValue(true));bubble.Insert(L"text",JsonValue::CreateStringValue(L"月猫：保存好了\nMoonSprite native sprite"));bubble.Insert(L"bounds",rect(1,1,1,1));first->request("sprite.bubble",bubble);for(const auto& rendered:display->layers())if(std::find(baseline.begin(),baseline.end(),rendered)==baseline.end()&&rendered->surface()&&rendered->surface()->height()!=12)writeSmokeFrame(rendered->surface().get(),root/"native-pet-bubble.bmp");// A theme changes the host skin while a static pet/notice can remain idle.
 {Skin themed=skin;auto themedDefinition=definition;themedDefinition.id=L"theme-check";auto presentation=makeNativeJsSprite(font,themed,owner,themedDefinition,callbacks);finishLoad(*presentation);presentation->request("sprite.present",frame);const auto beforeLayers=display->layers();presentation->request("sprite.bubble",bubble);ui::UILayerRef notice;for(const auto& layer:display->layers())if(std::find(beforeLayers.begin(),beforeLayers.end(),layer)==beforeLayers.end())notice=layer;require(notice&&notice->surface(),"Themed notice fixture missing");presentation->pump();const auto before=notice->surface();themed.assets.colors["text"]=0xff5bc911;presentation->pump();require(notice->surface()!=before,"Idle sprite notice retained its old theme ink");std::size_t colored=0;for(int y=0;y<notice->surface()->height();++y)for(int x=0;x<notice->surface()->width();++x)colored+=notice->surface()->getPixel(x,y)==gfx::rgba(17,201,91);require(colored>0,"Theme notice did not draw the new host text color");auto unchanged=notice->surface();presentation->pump();require(notice->surface()==unchanged,"Unchanged theme rerasterized the cached notice every tick");themed.assets.patches["tooltip"].bitmap=std::make_shared<SkinBitmap>(*themed.assets.patches.at("tooltip").bitmap);presentation->pump();require(notice->surface()!=unchanged,"Idle sprite notice retained its old theme material");presentation->close();presentation.reset();}
 first->setVisible(false);require(!findLayer()&&!widget->hasCapture(),"Hidden sprite retained drawing or capture");first->setVisible(true);require(bool(findLayer()),"Showing sprite did not restore its frame");first->close();first.reset();require(display->layers()==baseline,"Closed sprite retained a native layer");std::ofstream(root/"native-pet-sprite-passed.txt")<<"Actual native UILayer alpha/input, mirror, odd-origin, capture, stacking, modal clipping, bubble, visibility and close passed";
}

}
