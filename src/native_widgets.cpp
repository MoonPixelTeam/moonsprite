#include "ui/theme.h"
#include <codecvt>
#include <locale>
#include <sstream>
#include <cmath>
#include <chrono>
#include <fstream>
#include <locale.h>
#include "native_widgets.h"
#include "modal_shade.h"
#include "floating_panel_geometry.h"
#include "canvas_adaptive_contrast.h"
#include "canvas_renderer.h"
#include "include/core/SkImage.h"
#include "os/skia/skia_surface.h"
#include "native_pointer_frame.h"
#include "native_repaint_profile.h"
#include "native_ui_motion_layers.h"
#include "ui/move_region.h"
#include "dropdown_pixel_previews.h"
#include "native_ui_motion_widgets.h"
#include "native_switch_motion.h"
#include "native_control_motion.h"
#include "native_progress_motion.h"
#include "legacy_progress_mask.h"
#include "include/core/SkColorFilter.h"
#include "native_tool_icon_size.h"
#include "native_preference_search.h"
#include "native_tooltip_content.h"
#include "native_global_color_drag.h"
#include "native_text_clipboard.h"
#include "pixel_input_menu.h"
#include "entry_edit_history.h"
#include "native_ime_message.h"
#include "javascript_text.h"
#include "text_edit_navigation.h"
#include "os/system.h"
#include "os/event.h"
#include "os/event_queue.h"
#include "color_value_ui.h"
#include "color_picker_layout.h"
#include "ui_scale.h"
#include "ui/message.h"
#include "ui/manager.h"
#include "ui/tooltips.h"
#include "ui/resize_event.h"
#include "os/sampling.h"
#include "include/core/SkShader.h"
#include "include/core/SkTileMode.h"
#include "include/core/SkColor.h"
#include <algorithm>
#include <fstream>
#include <stdexcept>

namespace moon {
namespace {
struct ControlPaintProfile {
 struct Sample {unsigned calls=0;double ms=0;};
 std::filesystem::path path;std::map<std::string,Sample> samples;
 ControlPaintProfile(){if(auto value=_wgetenv(L"MOONSPRITE_INTERACTION_PROFILE")){path=value;path+=L".controls.tsv";}}
 ~ControlPaintProfile(){if(path.empty())return;std::ofstream out(path);for(const auto& [name,sample]:samples)out<<name<<'\t'<<sample.calls<<'\t'<<sample.ms<<'\n';}
 static ControlPaintProfile& get(){static ControlPaintProfile profile;return profile;}
};
struct ControlPaintTimer {
 ControlPaintProfile::Sample* sample=nullptr;std::chrono::steady_clock::time_point start;
 ControlPaintTimer(const std::string& name,bool enabled=true){auto& profile=ControlPaintProfile::get();if(enabled&&!profile.path.empty()){sample=&profile.samples[name];start=std::chrono::steady_clock::now();}}
 ~ControlPaintTimer(){if(sample){++sample->calls;sample->ms+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();}}
};
}
PixelViewport::PixelViewport():ui::Widget(ui::kGenericWidget){
  setTransparent(true);
  setProperty(std::make_shared<ui::Property>(ui_motion::backdropPassthroughKey));
}
void PixelViewport::onResize(ui::ResizeEvent& event){
  if(bounds()!=event.bounds())setBoundsQuietly(event.bounds());
}
SurfaceTranslation::SurfaceTranslation(ui::Display* display,gfx::Region before,bool reuse)
 :display_(display){
 if(reuse&&display_&&!display_->nativeWindow()->gpuAcceleration()){
  reusable_=std::move(before);
  reusable_-=display_->getInvalidRegion();
 }
}
void SurfaceTranslation::excludeDirty(ui::Widget& widget){
 if(reusable_.isEmpty()||widget.hasFlags(ui::HIDDEN)||!widget.bounds().intersects(reusable_.bounds()))return;
 reusable_-=widget.getUpdateRegion();
 for(auto* child:widget.children())excludeDirty(*child);
}
gfx::Region SurfaceTranslation::repaint(const gfx::Region& after,gfx::Point movement,bool* copied){
 auto source=after;
 source.offset(-movement.x,-movement.y);
 source&=reusable_;
 const bool reused=!source.isEmpty()&&(movement.x||movement.y);
 if(reused){
  ui::move_region(display_,source,movement.x,movement.y);
  source.offset(movement.x,movement.y);
 }
 if(copied)*copied=reused;
 auto damage=after;
 if(reused)damage-=source;
 return damage;
}
void PixelPopupWindow::setBounds(const gfx::Rect& requested) {
  const bool moving=requested.origin()!=bounds().origin() && requested.size()==bounds().size() && !bounds().isEmpty();
  auto rect=requested;
  if(!moving&&rect!=bounds()){
    const auto floor=minimumDialogSize(rect.w);
    rect.w=std::max(rect.w,floor.w);
    rect.h=std::max(rect.h,rect.w==requested.w?floor.h:minimumDialogSize(rect.w).h);
  }
  applyGeometry(rect);
}
void PixelPopupWindow::applyGeometry(const gfx::Rect& rect) {
  if(rect==bounds())return;
  // Repaint the host behind transparent material corners before compositing.
  setTransparent(true);
  const bool moving=rect.size()==bounds().size()&&!bounds().isEmpty();
  // Aseprite Window::moveWindow(false): retain the old drawable region before
  // layout changes, repaint the new window, and expose old-minus-new below it.
  // moveWindow itself is private; custom native layouts need this small adapter.
  auto* mgr=parent()?manager():nullptr;
  gfx::Region before,after,exposed;
  if(mgr)getDrawableRegion(before,ui::Widget::kCutTopWindowsAndUseChildArea);
  static const bool repaintReference=std::getenv("MOONSPRITE_POPUP_MOVE_REFERENCE")!=nullptr;
  const bool blit=!repaintReference && !getProperty("moonsprite.dialog.repaint-on-move") && moving && mgr && display() && !display()->nativeWindow()->gpuAcceleration() && !ui_motion::paintsToGroup(*this);
  SurfaceTranslation translation(display(),before,blit);
  if(blit){
    // Child animations/edits and queued display damage cannot be copied as
    // though already painted. Keep the repaint fallback for those pixels.
    translation.excludeDirty(*this);
    // Translucent frame pixels depend on the backdrop at the new location.
    const auto mask=std::dynamic_pointer_cast<WindowUnderlay>(getProperty(WindowUnderlay::key));
    if(mask)translation.exclude(mask->damage(bounds(),before));
    else {
      auto interior=bounds();
      interior.shrink(3*uiScale);
      auto border=before;
      border-=gfx::Region(interior);
      translation.exclude(border);
    }
  }
  const auto movement=rect.origin()-bounds().origin();
  // MIT UI Window::moveWindow preserves child layout on translation. In
  // particular, moving a long form must not measure/reflow every field.
  if(moving)offsetWidgets(movement.x,movement.y);
  else if(mgr){
    const ScopedGeometryDamage damage(rect);
    ui::PopupWindow::setBounds(rect);
  }else ui::PopupWindow::setBounds(rect);
  if(mgr){
    getDrawableRegion(after,ui::Widget::kCutTopWindowsAndUseChildArea);
    exposed.createSubtraction(before,after);
    invalidateRegion(translation.repaint(after,movement));
    mgr->invalidateRegion(exposed);
    if(!hasCapture()||!geometryDrag_)mgr->_updateMouseWidgets();
  }
  // Clip changes and moved dialog pixels must be presented in the same frame.
  ModalShade::syncDisplay(display());
}
int PixelPopupWindow::geometryEdges(gfx::Point p) const {
  if(getProperty("moonsprite.dialog.fixed-size")||getProperty("moonsprite.popup.anchored-menu"))return 0;
  auto r=bounds();if(!r.contains(p))return 0;const int edge=3*uiScale;
  return (p.x<r.x+edge?1:p.x>=r.x2()-edge?2:0)|(p.y<r.y+edge?4:p.y>=r.y2()-edge?8:0);
}
bool nativeActionOwnsPoint(ui::Widget* hit,gfx::Point point){
 for(auto* widget=hit;widget;widget=widget->parent())if(auto button=dynamic_cast<PixelButton*>(widget);button&&button->isVisible()&&button->bounds().contains(point)&&!button->labelOnly&&!button->tab)return true;
 return false;
}
namespace {
bool popupMoveHandle(const PixelPopupWindow& popup,gfx::Point point){
  if(popup.getProperty("moonsprite.popup.anchored-menu"))return false;
  const auto frame=popup.bounds();
  if(!frame.contains(point)||point.y>=frame.y+FloatingColumnChrome::headerHeight*uiScale)return false;
  // Header actions still own their hit area, even inside a compound control.
  if(nativeActionOwnsPoint(popup.pick(point),point))return false;
  return true;
}
}
const char* PixelPopupWindow::geometryCursor(gfx::Point p) const {
  if(hasCapture()&&geometryDrag_==1)return "move";
  if(!hasCapture()&&!geometryEdges(p)&&nativeActionOwnsPoint(pick(p),p))return "default";
  const int e=hasCapture()&&geometryDrag_>1?geometryDrag_-1:geometryEdges(p);
  if((e&1&&e&4)||(e&2&&e&8))return "nwse-resize";
  if((e&1&&e&8)||(e&2&&e&4))return "nesw-resize";
  return e&3?"ew-resize":e&12?"ns-resize":popupMoveHandle(*this,p)?"move":"default";
}
bool PixelPopupWindow::processDialogGeometry(ui::Message* msg) {
  if(geometryDrag_ && !hasCapture()){NativePointerFrame::cancel(*this);geometryDrag_=0;}
  if(msg->type()==ui::kCloseMessage || (msg->type()==ui::kFocusLeaveMessage &&
      (!static_cast<ui::FocusMessage*>(msg)->newFocus() || static_cast<ui::FocusMessage*>(msg)->newFocus()->window()!=this))){NativePointerFrame::flush(*this);geometryDrag_=0;if(hasCapture())releaseMouse();}
  if(msg->type()==ui::kMouseDownMessage){
    auto m=static_cast<ui::MouseMessage*>(msg);const int edges=geometryEdges(m->position());if(!edges&&nativeActionOwnsPoint(pick(m->position()),m->position()))return false;
    // Manager gives visible resize edges first refusal before child controls.
    // Interior/header controls retain their normal click handling.
    if(msg->fromFilter() && !edges)return false;
    if(m->left()&&(edges||popupMoveHandle(*this,m->position()))){
      geometryDrag_=edges?edges+1:1;geometryOrigin_=m->position();geometryBefore_=bounds();
      captureMouse();
      if(hasCapture())setProperty(std::make_shared<ui::Property>("moonsprite.geometry-capture"));
      return true;
    }
  }
  if(msg->type()==ui::kMouseMoveMessage && geometryDrag_ && hasCapture()){
    const auto delta=static_cast<ui::MouseMessage*>(msg)->position()-geometryOrigin_;
    NativePointerFrame::queue(*this,[this,delta]{
    if(!geometryDrag_||!hasCapture())return;
    auto r=geometryBefore_;
    if(geometryDrag_==1)r.offset(delta);
    else {const int e=geometryDrag_-1;
      if(e&1)r.w=std::max(1,r.w-delta.x);
      if(e&2)r.w=std::max(1,r.w+delta.x);
      const int proposedWidth=r.w;
      const auto floor=minimumDialogSize(proposedWidth);
      r.w=std::max(floor.w,r.w);
      if(e&1)r.x=geometryBefore_.x2()-r.w;
      const int h=r.w==proposedWidth?floor.h:minimumDialogSize(r.w).h;
      if(e&4){r.h=std::max(h,r.h-delta.y);r.y=geometryBefore_.y2()-r.h;}
      else if(e&8)r.h=std::max(h,r.h+delta.y);else r.h=std::max(h,r.h);
    }
    applyGeometry(r);
    });
    return true;
  }
  if(msg->type()==ui::kMouseUpMessage && geometryDrag_){
    // A release can carry a final point with no preceding Move.
    const auto mouse=static_cast<ui::MouseMessage*>(msg);
    ui::MouseMessage finalMove(ui::kMouseMoveMessage,*mouse,mouse->position());
    processDialogGeometry(&finalMove);NativePointerFrame::flush(*this);
    geometryDrag_=0;if(hasCapture())releaseMouse();
    if(parent()){
      auto cursor=new ui::MouseMessage(ui::kSetCursorMessage,*static_cast<ui::MouseMessage*>(msg),static_cast<ui::MouseMessage*>(msg)->position());
      cursor->setDisplay(display());cursor->setRecipient(manager());manager()->enqueueMessage(cursor);
    }
    return true;
  }
  return false;
}
bool PixelPopupWindow::onProcessMessage(ui::Message* msg){return processDialogGeometry(msg)||ui::PopupWindow::onProcessMessage(msg);}
gfx::Region dialogFrameUnderlay(const Skin& skin,const gfx::Rect& frame,const gfx::Region& damage,const char* material) {
  const auto patch=skin.assets.patches.find(material);
  if(patch==skin.assets.patches.end()||!patch->second.bitmap)return damage;
  const auto& p=patch->second;
  const auto& bitmap=*p.bitmap;
  const auto size=uiLogical(gfx::Rect(frame.size())).size();
  const int left=std::min(p.left,size.w/2),right=std::min(p.right,size.w-left);
  const int top=std::min(p.top,size.h/2),bottom=std::min(p.bottom,size.h-top);
  const int sx[]{0,p.left,bitmap.width-right},sy[]{0,p.top,bitmap.height-bottom};
  const int sw[]{left,bitmap.width-p.left-p.right,right},sh[]{top,bitmap.height-p.top-p.bottom,bottom};
  const int dx[]{0,left,size.w-right},dy[]{0,top,size.h-bottom};
  const int dw[]{left,size.w-left-right,right},dh[]{top,size.h-top-bottom,bottom};
  // When a resize lands on an odd physical coordinate, the scaled sheet
  // covers only whole logical pixels.
  gfx::Region result(frame);
  result-=gfx::Region(uiPhysical(gfx::Rect(size)).offset(frame.origin()));
  for(int row=0;row<3;++row)for(int col=0;col<3;++col){
    const auto tile=uiPhysical({dx[col],dy[row],dw[col],dh[row]}).offset(frame.origin());
    if(!tile.intersects(damage.bounds())||sw[col]<=0||sh[row]<=0)continue;
    const bool fixed=dw[col]==sw[col]&&dh[row]==sh[row];
    bool transparent=false;
    for(int y=0;y<sh[row]&&(!transparent||fixed);++y)for(int x=0;x<sw[col];++x){
      if((bitmap.pixels[(sy[row]+y)*bitmap.width+sx[col]+x]>>24)==255)continue;
      transparent=true;
      if(!fixed)break;
      result|=gfx::Region({tile.x+x*uiScale,tile.y+y*uiScale,uiScale,uiScale});
    }
    // A stretched or repeated tile with alpha may depend on the background
    // throughout its destination. Fixed tiles retain exact pixel coverage.
    if(transparent&&!fixed)result|=gfx::Region(tile);
  }
  result&=damage;
  return result;
}

gfx::Region dialogFrameUnderlay(const Skin& skin,const gfx::Rect& frame,const gfx::Region& damage) {
  return dialogFrameUnderlay(skin,frame,damage,"dialog_frame");
}

void PixelDialog::useMenuFrame(){
  menuFrame_=true;
  setProperty(std::make_shared<ui::Property>("moonsprite.popup.anchored-menu"));
}

PixelPopupWindow::PixelPopupWindow(const Skin& skin,const char* material,const std::string& text,ClickBehavior click,EnterBehavior enter)
 :ui::PopupWindow(text,click,enter){
  useSurfaceBackdrop(skin,[name=std::string(material)]{return name.c_str();});
}

void PixelPopupWindow::useSurfaceBackdrop(const Skin& skin,std::function<const char*()> material){
  auto underlay=std::make_shared<WindowUnderlay>([&skin,material=std::move(material)](const gfx::Rect& frame,const gfx::Region& damage){
    return dialogFrameUnderlay(skin,frame,damage,material());
  });
  setProperty(underlay);
  auto backdrop=std::make_shared<ui_motion::HostControlBackdrop>();
  backdrop->paint=[this,underlay](ui::Widget& child,ui::Graphics& target,const gfx::Rect& damage){
    if(damage.isEmpty()||!bounds().contains(damage))return false;
    for(auto* sibling:children()){
      if(sibling!=&child&&sibling->bounds().intersects(damage)&&sibling->isVisible()&&
         !ui_motion::parentPainted(*sibling))return false;
    }
    if(!underlay->damage(bounds(),gfx::Region(damage)).isEmpty())return false;
    ui::Graphics graphics(target.display(),base::AddRef(target.getInternalSurface()),bounds().x,bounds().y);
    graphics.saveClip();
    graphics.clipRect(gfx::Rect(damage).offset(-bounds().origin()));
    ui::PaintEvent event(this,&graphics);
    event.setTransparentBg(true);
    onPaint(event);
    graphics.restoreClip();
    return true;
  };
  setProperty(backdrop);
}

PixelDialog::PixelDialog(const Skin& skin,const std::string& text,ClickBehavior click,EnterBehavior enter)
 :PixelPopupWindow(text,click,enter),dialogSkin_(skin){
  useSurfaceBackdrop(skin,[this]{return menuFrame_?"menu_frame":"dialog_frame";});
}

void PixelDialog::onPaint(ui::PaintEvent& ev) {
  {
    auto& g=*ev.graphics();UiPaintScale scale(g);const auto frame=uiLogical(clientBounds());
    if(menuFrame_)dialogSkin_.draw(g,"menu_popup",frame);
    else dialogSkin_.drawDialogBackground(g,frame);
  }
  paintDialogContents(ev);
}
void FloatingColumnChrome::layoutHeaderButton(PixelButton* button,gfx::Rect physicalFrame){
  button->columnHeaderAction=true;
  button->setBounds(uiPhysical(closeBounds({0,0,physicalFrame.w/uiScale,physicalFrame.h/uiScale})).offset(physicalFrame.origin()));
}
void FloatingColumnChrome::drawTitle(const Skin& skin,const PixelFont& font,ui::Graphics& g,gfx::Rect r,const std::u32string& title){
  const auto ink=font.inkBounds(title);
  font.draw(g,title,r.x+6,r.y+(headerHeight-ink.h)/2-ink.y,skin["text"]);
}
void PixelDialog::drawDialogTitle(const PixelFont& font,ui::Graphics& g,gfx::Rect r,const std::u32string& title)const{FloatingColumnChrome::drawTitle(dialogSkin_,font,g,r,title);}
void FloatingColumnChrome::paint(const Skin& skin,ui::Graphics& g,gfx::Rect r){skin.drawDialogBackground(g,r);}
void ColumnChrome::layoutHeaderButton(PixelButton* button,gfx::Rect frame){button->columnHeaderAction=true;button->setBounds(uiPhysical(closeBounds({0,0,frame.w/uiScale,frame.h/uiScale})).offset(frame.origin()));}
void ColumnChrome::drawTitle(const Skin& skin,const PixelFont& font,ui::Graphics& g,gfx::Rect r,const std::u32string& text,bool floating){const auto ink=font.inkBounds(text);font.draw(g,text,r.x+3,r.y+actionY(floating)+(actionSize-ink.h)/2-ink.y,skin["text"]);}
void ColumnChrome::paint(const Skin& skin,ui::Graphics& g,gfx::Rect r,bool floating){if(!skin.draw(g,floating?"column_frame":"column_embedded",r))throw std::runtime_error("Column sheet material is missing");}
void Skin::drawDialogBackground(ui::Graphics& g,gfx::Rect rc) const {
  if(!draw(g,"dialog_frame",rc))throw std::runtime_error("Dialog sheet material is missing: dialog_frame");
}
namespace {
constexpr int switchTrackWidth=18;
constexpr int switchTrackHeight=9;

constexpr int switchTrackInset(int height,int scale) {
  return std::max(0,(height-switchTrackHeight*scale)/2);
}

int fieldHorizontalInset(bool compact=false) {
  const int normal=switchTrackInset(textControlHeight*uiScale,uiScale);
  return compact?(normal*15+textControlHeight/2)/textControlHeight:normal;
}

// Keep the original pixel art at integer scale while allowing its position to
// start between logical pixels when that still lands on a device pixel.
void translateFieldPaint(ui::Graphics& g,int x,int y=0) {
  if(x||y)g.concat(gfx::Matrix::MakeAll(1,0,double(x)/uiScale,0,1,double(y)/uiScale,0,0,1));
}
}

void checkDialogGeometry(const PixelFont& font,const Skin& skin,
                         const std::function<bool(ui::MouseMessage&)>& dispatch) {
  {const gfx::Rect area{100,80,1000,700},stage{250,180,600,400};const auto right=editor::initialDialogBounds(area,stage,{240,200},true,12),center=editor::initialDialogBounds(area,stage,{240,200},false,12);if(right!=gfx::Rect(580,330,240,200)||center!=gfx::Rect(480,330,240,200))throw std::runtime_error("Legacy modal placement differs from stage right/viewport center");const auto shifted=editor::initialDialogBounds(gfx::Rect(area).offset(37,23),gfx::Rect(stage).offset(37,23),{240,200},true,12);if(shifted!=gfx::Rect(right).offset(37,23))throw std::runtime_error("Modal placement depends on display origin");}
  struct MovePopup:PixelPopupWindow{
    using PixelPopupWindow::PixelPopupWindow;
    mutable int measurements=0;int layouts=0;
    gfx::Size minimumDialogSize(int)const override{++measurements;return {1,1};}
    void onResize(ui::ResizeEvent& ev)override{++layouts;PixelPopupWindow::onResize(ev);}
  } popup("",ui::PopupWindow::ClickBehavior::DoNothingOnClick,
                         ui::PopupWindow::EnterBehavior::DoNothingOnEnter);
  ui::PopupWindow below("",ui::PopupWindow::ClickBehavior::DoNothingOnClick,
                       ui::PopupWindow::EnterBehavior::DoNothingOnEnter);
  below.setAutoRemap(false);
  below.setBounds({30,95,90,100});
  below.openWindow();
  popup.setAutoRemap(false);popup.setWantFocus(true);
  int clicks=0;
  auto child=new PixelButton(font,skin,U"edge child",[&]{++clicks;});popup.addChild(child);
  popup.setBounds({70,90,300,220});popup.openWindow();
  attachModalShade(popup);ModalShade::syncDisplay(popup.display());
  const auto retainedShadeLayer=ModalShade::composites().at(popup.display()).layer;
  {ModalShade nested(popup,true);nested.foreground=&popup;nested.sync();if(ModalShade::composites().at(popup.display()).layer!=retainedShadeLayer)throw std::runtime_error("Nested modal allocated a second shade layer");}
  try {
    auto* display=popup.display();
    const gfx::Point backgroundPoint(50,120),parentPoint(110,240),childPoint(170,110),menuPoint(260,110);
    const auto shaded=[&](gfx::Point point){
      const auto& composite=ModalShade::composites().at(display);
      if(composite.layer!=retainedShadeLayer)throw std::runtime_error("Window stacking replaced the shared modal shade");
      return composite.clip.contains(point);
    };
    if(!shaded(backgroundPoint)||shaded(parentPoint))throw std::runtime_error("Shade must cover the lower window and spare its owning modal");
    {
      ui::PopupWindow nested("",ui::PopupWindow::ClickBehavior::DoNothingOnClick,
                            ui::PopupWindow::EnterBehavior::DoNothingOnEnter);
      nested.setAutoRemap(false);
      nested.setBounds({150,95,150,100});
      attachModalShade(nested);
      nested.openWindow();
      popup.manager()->flipAllDisplays();
      if(!shaded(parentPoint)||shaded(childPoint))throw std::runtime_error("Nested modal must dim its parent and spare its own surface");
      ui::PopupWindow menu("",ui::PopupWindow::ClickBehavior::DoNothingOnClick,
                          ui::PopupWindow::EnterBehavior::DoNothingOnEnter);
      menu.setAutoRemap(false);
      menu.setBounds({240,95,175,80});
      menu.openWindow();
      popup.manager()->flipAllDisplays();
      if(shaded(menuPoint)||shaded({400,110})||!shaded(parentPoint))throw std::runtime_error("Foreground menu must remain above the modal shade");
      menu.closeWindow(nullptr);
      nested.closeWindow(nullptr);
    }
    popup.manager()->flipAllDisplays();
    if(shaded(parentPoint)||!shaded(backgroundPoint))throw std::runtime_error("Closing a nested modal did not restore the parent shade");
    below.closeWindow(nullptr);
    PixelEntry entry(font,skin);entry.setBounds({71,93,160*uiScale,textControlHeight*uiScale});entry.suffix=U"%";
    const auto text=entry.getEntryTextBounds();
    if(text.x!=fieldHorizontalInset() || text.x2()>entry.clientBounds().x2()-fieldHorizontalInset())throw std::runtime_error("Shared input text/caret padding");
    PixelSwitch toggle(font,skin,U"Toggle",false,[](bool){});toggle.setBounds({71,93,160*uiScale,textControlHeight*uiScale});
    const auto knob=toggle.switchToggleBounds();const auto frame=toggle.bounds();
    if(std::abs((knob.y-frame.y)-(frame.y2()-knob.y2()))>1 || frame.x2()-knob.x2()!=text.x || knob.y-frame.y!=text.x)throw std::runtime_error("Switch knob unequal outer padding");
    child->setBounds({80,100,80,40});
    const auto childBefore=child->bounds();editor::LocalWidgetRect cachedChild;cachedChild.assign(childBefore,popup.bounds().origin());const auto layouts=popup.layouts,measurements=popup.measurements;
    auto pointer=[&](ui::MessageType type,gfx::Point point,decltype(ui::kButtonLeft) button=ui::kButtonLeft){
      ui::MouseMessage message(type,os::PointerType::Mouse,button,ui::kKeyNoneModifier,point);
      message.setDisplay(popup.display());
      child->sendMessage(&message);
    };
    const auto center=childBefore.center();
    const auto titlePoint=popup.bounds().origin()+gfx::Point(170,12);
    if(std::string(popup.geometryCursor(titlePoint))!="move"||std::string(popup.geometryCursor(center))!="default")
      throw std::runtime_error("Dialog title or child hover cursor");
    ui::MouseMessage titleDown(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,titlePoint);
    if(!popup.processDialogGeometry(&titleDown)||std::string(popup.geometryCursor({-100,-100}))!="move")
      throw std::runtime_error("Dialog header capture lost its move cursor");
    ui::MouseMessage titleUp(ui::kMouseUpMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,titlePoint);
    popup.processDialogGeometry(&titleUp);
    if(popup.hasCapture()||std::string(popup.geometryCursor({-100,-100}))!="default")
      throw std::runtime_error("Dialog header release retained move ownership");
    for(int i=0;i<8;++i){
      pointer(i%2?ui::kDoubleClickMessage:ui::kMouseDownMessage,center);
      pointer(ui::kMouseUpMessage,center);
    }
    pointer(ui::kMouseDownMessage,center);
    pointer(ui::kMouseUpMessage,childBefore.origin()-gfx::Point(1,1));
    pointer(ui::kMouseDownMessage,center);
    pointer(ui::kMouseUpMessage,center,ui::kButtonNone);
    int doubleClicks=0;
    child->doubleClick=[&]{++doubleClicks;};
    pointer(ui::kDoubleClickMessage,center);
    pointer(ui::kMouseUpMessage,center);
    child->doubleClick={};
    if(clicks!=8||doubleClicks!=1||child->hasCapture())throw std::runtime_error("Rapid button clicks or release ownership regressed");
    for(int i=1;i<=200;++i){popup.setBounds({70+i,90+i,300,220});
      gfx::Region popupRegion;
      popup.getRegion(popupRegion);
      auto expected=gfx::Region(popup.display()->bounds());
      expected-=popupRegion;
      const auto& composite=ModalShade::composites().at(popup.display());
      if(composite.layer!=retainedShadeLayer||!std::equal(composite.clip.begin(),composite.clip.end(),expected.begin(),expected.end())||!std::equal(composite.layer->clipRegion().begin(),composite.layer->clipRegion().end(),expected.begin(),expected.end()))throw std::runtime_error("Modal shade clip lagged behind dialog move before timer tick");
    }
    if(cachedChild.at(popup.bounds().origin())!=child->bounds())throw std::runtime_error("Shared local geometry lost popup translation");
    if(popup.layouts!=layouts || popup.measurements!=measurements || child->bounds()!=gfx::Rect(childBefore).offset(200,200))throw std::runtime_error("Dialog translation reflowed content or lost child coordinates");
    // Run a native pointer burst with the button still held. The first
    // dispatch must paint the endpoint, before the fallback timer can fire.
    const auto burstStart=popup.bounds();
    const auto edgePoint=gfx::Point(burstStart.x2()-1,burstStart.y2()-1);
    ui::MouseMessage burstDown(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,edgePoint);
    popup.processDialogGeometry(&burstDown);
    os::Event nativeMove;
    nativeMove.setType(os::Event::MouseMove);
    nativeMove.setWindow(base::AddRef(popup.display()->nativeWindow()));
    nativeMove.setPointerType(os::PointerType::Mouse);
    nativeMove.setModifiers(os::kKeyNoneModifier);
    for(int i=1;i<=100;++i){
      nativeMove.setPosition(edgePoint+gfx::Point(i/4,i/5));
      os::instance()->eventQueue()->queueEvent(nativeMove);
    }
    const auto beforeBatch=popup.layouts;
    const auto batchStarted=std::chrono::steady_clock::now();
    popup.manager()->generateMessages();
    popup.manager()->dispatchMessages();
    popup.manager()->flipAllDisplays();
    std::ofstream("dialog-live-performance.txt")<<"resize samples=100 dispatch_and_paint_ms="
      <<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-batchStarted).count()<<'\n';
    if(!popup.hasCapture()||popup.layouts!=beforeBatch+1||popup.bounds().size()!=burstStart.size()+gfx::Size(25,20))
      throw std::runtime_error("Native dialog resize burst did not present its endpoint in one layout");
    ui::MouseMessage burstUp(ui::kMouseUpMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,nativeMove.position());
    popup.processDialogGeometry(&burstUp);
    for(auto size:{gfx::Size(160,120),gfx::Size(520,400)})for(int edge:{1,2,4,8,5,6,9,10}) {
      popup.setBounds({70,90,size.w,size.h});const auto before=popup.bounds();
      // The child covers every edge: normal child dispatch would swallow press.
      child->setBounds(before);
      gfx::Point point((edge&1)?before.x+1:(edge&2)?before.x2()-1:before.center().x,
                       (edge&4)?before.y+1:(edge&8)?before.y2()-1:before.center().y);
      if(std::string(popup.geometryCursor(point))=="default")throw std::runtime_error("Dialog edge cursor missing");
      ui::MouseMessage down(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,point);
      down.setDisplay(popup.display());down.setFromFilter(true);
      if(!dispatch(down) || !popup.hasCapture() || child->hasCapture())throw std::runtime_error("Dialog edge lost press to child");
      ui::FocusMessage focus(ui::kFocusLeaveMessage,&popup,child);popup.onProcessMessage(&focus);
      if(!popup.hasCapture())throw std::runtime_error("Dialog internal focus cancelled resize");
      const gfx::Point delta((edge&1)?-14:(edge&2)?14:0,(edge&4)?-18:(edge&8)?18:0);
      ui::MouseMessage move(ui::kMouseMoveMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,point+delta);
      const int beforeBurst=popup.measurements;
      for(int sample=0;sample<100;++sample)popup.onProcessMessage(&move);
      if(!std::getenv("MOONSPRITE_POINTER_FRAME_REFERENCE")&&popup.measurements!=beforeBurst)
        throw std::runtime_error("Dialog sampled minimum size before the resize frame");
      NativePointerFrame::flush(popup);
      const auto after=popup.bounds();
      if(after==before || ((edge&1)&&after.x2()!=before.x2()) || ((edge&4)&&after.y2()!=before.y2()))throw std::runtime_error("Dialog resize failed or opposite edge moved");
      ui::MouseMessage up(ui::kMouseUpMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,point+delta+delta);
      popup.onProcessMessage(&up);
      if(popup.hasCapture()||popup.bounds()==after)throw std::runtime_error("Dialog resize lost its release endpoint or retained capture");
      if(std::string(popup.geometryCursor(popup.bounds().center()))!="default" || std::string(popup.geometryCursor(popup.bounds().origin()-gfx::Point(1,1)))!="default")throw std::runtime_error("Dialog resize cursor persisted away from edge");
      ui::MouseMessage interior(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,popup.bounds().center());
      interior.setDisplay(popup.display());interior.setFromFilter(true);
      if(dispatch(interior) || popup.hasCapture())throw std::runtime_error("Dialog resize swallowed interior child click");
    }
    const auto r=popup.bounds();
    ui::MouseMessage lost(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,{r.x+1,r.center().y});
    popup.onProcessMessage(&lost);popup.releaseMouse();
    if(std::string(popup.geometryCursor(r.center()))!="default")throw std::runtime_error("Dialog cursor retained lost capture");
    class ContentDialog final:public PixelDialog {
    public:
      using PixelDialog::PixelDialog;
      gfx::Size minimumDialogSize(int width)const override{return {180*uiScale,(width<240*uiScale?160:120)*uiScale};}
      void paintDialogContents(ui::PaintEvent&)override{}
    } content(skin,"");
    content.setBounds({20,20,1,1});
    if(content.bounds().w!=180*uiScale || content.bounds().h!=160*uiScale)throw std::runtime_error("Dialog content floor not enforced");
    content.setBounds({20,20,300*uiScale,1});
    if(content.bounds().h!=120*uiScale)throw std::runtime_error("Dialog responsive content floor not enforced");
    auto shell=os::instance()->makeRgbaSurface(content.bounds().w,content.bounds().h),expected=os::instance()->makeRgbaSurface(content.bounds().w,content.bounds().h);
    shell->clear();expected->clear();
    {ui::Graphics g(shell);ui::PaintEvent ev(&content,&g);content.onPaint(ev);}
    {ui::Graphics g(expected);UiPaintScale scale(g);skin.drawDialogBackground(g,uiLogical(content.clientBounds()));}
    {os::SurfaceLock a(shell.get()),b(expected.get());for(int y=0;y<shell->height();++y)for(int x=0;x<shell->width();++x)if(shell->getPixel(x,y)!=expected->getPixel(x,y))throw std::runtime_error("Dialog component shell material differs");}
    content.setBounds(gfx::Rect(content.bounds().size()));
    auto* viewport=new PixelViewport;
    content.addChild(viewport);
    viewport->setBounds(gfx::Rect(content.bounds()).shrink(12*uiScale));
    auto* nestedEntry=new PixelEntry(font,skin);
    viewport->addChild(nestedEntry);
    nestedEntry->setBounds({viewport->bounds().x,viewport->bounds().y,120*uiScale,textControlHeight*uiScale});
    auto partial=os::instance()->makeRgbaSurface(content.bounds().w,content.bounds().h);
    partial->clear();
    const auto placement=gfx::Rect(nestedEntry->bounds()).offset(-content.bounds().origin());
    {
      ui::Graphics g(nullptr,partial,placement.x,placement.y);
      g.clipRect(nestedEntry->clientBounds());
      if(!ui_motion::paintControlBackdrop(*nestedEntry,g))
        throw std::runtime_error("Nested transparent field skipped the shared backdrop");
    }
    {os::SurfaceLock a(partial.get()),b(expected.get());for(int y=placement.y;y<placement.y2();++y)for(int x=placement.x;x<placement.x2();++x)
      if(partial->getPixel(x,y)!=expected->getPixel(x,y))throw std::runtime_error("Nested field backdrop differs from full dialog paint");}
    {const auto& material=skin.assets.patches.at("dialog_frame");for(int scale:{1,2}){
      const int side=(DialogLayout::inset-material.left)*scale;
      const int bottom=(DialogLayout::footerInset-material.bottom)*scale;
      if(side!=4*scale||bottom!=side)throw std::runtime_error("Dialog visible footer gap differs from material-relative sides");
    }}
    for(int width:{146,260,400}){const gfx::Rect frame(0,0,width,DialogLayout::fit(DialogLayout::field(2)+textControlHeight));const auto body=DialogLayout::body(frame);
      if(body.x!=6||frame.x2()-body.x2()!=6||body.y-FloatingColumnChrome::headerHeight!=6||DialogLayout::field()-DialogLayout::label()-PixelFont::cell!=2||DialogLayout::label(1)-DialogLayout::field()-textControlHeight!=6||frame.h-DialogLayout::footer(frame.h)-textControlHeight-4!=4||DialogLayout::footer(frame.h)-body.y2()!=6)throw std::runtime_error("Shared spacing relationships failed");
    }
    for(auto size:{gfx::Size(100,64),gfx::Size(260,160)}){
      const gfx::Rect r(0,0,size.w,size.h);auto floating=os::instance()->makeRgbaSurface(size.w,size.h);floating->clear();{ui::Graphics g(floating);FloatingColumnChrome::paint(skin,g,r);}
      const auto close=FloatingColumnChrome::closeBounds(r);if(close.w!=15 || close.h!=15 || close.y-r.y!=r.y+FloatingColumnChrome::headerHeight-close.y2())throw std::runtime_error("Dialog header actions must be square and vertically centered");if(close.y<2 || close.y2()>FloatingColumnChrome::headerHeight-2 || FloatingColumnChrome::bodyTop(r)<=FloatingColumnChrome::headerHeight)throw std::runtime_error("Floating header overlaps close or content");
      const auto work=FloatingColumnChrome::workspaceBounds(r);
      const int side=work.x-r.x-2;
      if(work.y-r.y-FloatingColumnChrome::headerHeight!=side||r.y2()-4-work.y2()!=side)
        throw std::runtime_error("Floating workspace visible border gaps differ");
      const auto& material=*skin.assets.patches.at("column_frame").bitmap;const auto title=material.pixels[2*material.width+2];const auto pixel=gfx::rgba(title&255,(title>>8)&255,(title>>16)&255,title>>24);
      for(int y=2;y<ColumnChrome::actionTop+ColumnChrome::actionSize;++y)if(floating->getPixel(30,y)!=pixel)throw std::runtime_error("Header color band does not contain full title/close row");
    }
    auto reference=os::instance()->makeRgbaSurface(260,160),actual=os::instance()->makeRgbaSurface(260,160);
    reference->clear();actual->clear();
    {ui::Graphics g(reference);skin.draw(g,"dialog_frame",{0,0,260,160});}
    {ui::Graphics g(actual);skin.drawDialogBackground(g,{0,0,260,160});}
    {os::SurfaceLock a(reference.get()),b(actual.get());for(int y=0;y<160;++y)for(int x=0;x<260;++x)if(reference->getPixel(x,y)!=actual->getPixel(x,y))throw std::runtime_error("Dialog background differs from new canvas material");}
  }catch(...){popup.closeWindow(nullptr);throw;}
  popup.closeWindow(nullptr);
}
Skin Skin::load(const std::filesystem::path& path) {
  Skin skin; std::ifstream file(path);
  if(!file) throw std::runtime_error("Skin cannot be read");
  const std::vector<std::string> keys{"background","panel","button","border","text","muted","accent","checkerA","checkerB","timelineBackground","timelineGrid","timelineEdge","timelineInk"};
  std::string line;
  while(std::getline(file,line)) {
    if(!line.empty() && line.back()=='\r') line.pop_back();
    if(line.empty() || line[0]=='#') continue;
    const auto equal=line.find('=');
    if(equal==std::string::npos) throw std::runtime_error("Invalid skin line");
    const auto key=line.substr(0,equal), value=line.substr(equal+1);
    if(std::find(keys.begin(),keys.end(),key)==keys.end() || value.size()!=6 || value.find_first_not_of("0123456789ABCDEFabcdef")!=std::string::npos)
      throw std::runtime_error("Skin only accepts known RGB color tokens");
    const auto rgb=std::stoul(value,nullptr,16);
    if(!skin.colors.emplace(key,gfx::rgba((rgb>>16)&255,(rgb>>8)&255,rgb&255)).second) throw std::runtime_error("Duplicate skin token");
  }
  for(const auto key:{"timelineBackground","timelineGrid","timelineEdge","timelineInk"})if(!skin.colors.count(key))skin.colors[key]=skin.colors.at(std::string(key)=="timelineBackground"?"background":std::string(key)=="timelineInk"?"text":"border");
  if(skin.colors.size()!=keys.size()) throw std::runtime_error("Skin is missing a color token");
  return skin;
}
gfx::Rect Skin::selectionMaterialBounds(gfx::Rect border) const {
  const auto it=assets.patches.find("selection.normal");if(it==assets.patches.end())return {};
  const auto& p=it->second;
  border.enlarge(gfx::Border(std::max(0,p.left-1)*uiScale,std::max(0,p.top-1)*uiScale,
                            std::max(0,p.right-1)*uiScale,std::max(0,p.bottom-1)*uiScale));
  return border;
}
bool Skin::selectionContains(gfx::Rect material,gfx::Point point) const {
  const auto it=assets.patches.find("selection.normal");
  if(it==assets.patches.end() || !material.contains(point))return false;
  const auto& p=it->second;const auto& bitmap=*p.bitmap;
  // Match Skin::draw's fixed-corner and repeating-middle nine-slice mapping.
  // Alpha is the contract: transparent center/corner pixels are not hit targets.
  auto source=[](int pos,int destination,int sourceSize,int first,int last) {
    const int left=std::min(first,destination/2),right=std::min(last,destination-left);
    if(pos<left)return pos;
    if(pos>=destination-right)return sourceSize-right+pos-(destination-right);
    const int middle=sourceSize-first-last;
    return middle>0?first+(pos-left)%middle:std::min(first,sourceSize-1);
  };
  const int x=source((point.x-material.x)/uiScale,material.w/uiScale,bitmap.width,p.left,p.right);
  const int y=source((point.y-material.y)/uiScale,material.h/uiScale,bitmap.height,p.top,p.bottom);
  return (bitmap.pixels[y*bitmap.width+x]>>24)!=0;
}
void Skin::drawSelectionBorder(ui::Graphics& g,gfx::Rect border,bool hover) const {
  drawSelection(g,uiLogical(selectionMaterialBounds(border)),hover);
}
bool Skin::draw(ui::Graphics& g,const std::string& slot,gfx::Rect rc,bool icon,int opacity,bool scaleIcon) const {
  if(slot=="column_plain" || slot=="column_plain_float")return draw(g,"column_embedded",rc,false,opacity);
  auto it=assets.patches.find(slot); if(it==assets.patches.end()) return false;
  const auto& p=it->second; const auto& b=*p.bitmap;
  const bool tint=icon && (monochromeIcons || slot=="dropdown.arrow") && slot!="gradient-stop" && slot!="gradient-stop-disabled" && slot!="selection-pivot" && slot!="selection-pivot-disabled";
  const auto ink=tint?(*this)[slot.size()>=9 && slot.compare(slot.size()-9,9,"-disabled")==0?"muted":"text"]:gfx::rgba(0,0,0,0);
  auto& c=cache[slot];
  if(c.bitmap!=p.bitmap || c.ink!=ink) {
    auto surface=os::instance()->makeRgbaSurface(b.width,b.height);
    if(!surface) throw std::runtime_error("Cannot create skin surface");
    {os::SurfaceLock lock(surface.get());
      for(int y=0;y<b.height;++y) for(int x=0;x<b.width;++x) {
        const auto v=b.pixels[y*b.width+x]; surface->putPixel(tint?gfx::rgba(gfx::getr(ink),gfx::getg(ink),gfx::getb(ink),v>>24):gfx::rgba(v&255,(v>>8)&255,(v>>16)&255,v>>24),x,y);
      }
    }
    surface->setImmutable(); c={};c.bitmap=p.bitmap;c.surface=surface;c.ink=ink;
  }
  if(icon && scaleIcon){ui::Paint paint;paint.skPaint().setAlpha(opacity);g.drawSurface(c.surface.get(),gfx::Rect(0,0,b.width,b.height),rc,os::Sampling(),&paint);return true;}
  if(icon) {
    auto drawIcon=[&](int sx,int sy,int dx,int dy,int w,int h){
      if(opacity==255)g.drawRgbaSurface(c.surface.get(),sx,sy,dx,dy,w,h);
      else {ui::Paint paint;paint.skPaint().setAlpha(opacity);g.drawSurface(c.surface.get(),gfx::Rect(sx,sy,w,h),gfx::Rect(dx,dy,w,h),os::Sampling(),&paint);}
    };
    if(slot=="plus" || slot=="plus-disabled") {
      // Legacy plus occupies only the top-left 5x5 of its 11x11 SVG viewBox.
      // Center its visible pixels without changing the source shape or alpha.
      int left=b.width,top=b.height,right=0,bottom=0;
      for(int y=0;y<b.height;++y) for(int x=0;x<b.width;++x) if(b.pixels[y*b.width+x]>>24) {
        left=std::min(left,x);top=std::min(top,y);right=std::max(right,x+1);bottom=std::max(bottom,y+1);
      }
      if(right>left && bottom>top) {
        const int w=std::min(right-left,rc.w),h=std::min(bottom-top,rc.h);
        drawIcon(left+(right-left-w)/2,top+(bottom-top-h)/2,rc.x+(rc.w-w)/2,rc.y+(rc.h-h)/2,w,h);
      }
      return true;
    }
    const int w=std::min(b.width,rc.w),h=std::min(b.height,rc.h);
    drawIcon((b.width-w)/2,(b.height-h)/2,rc.x+(rc.w-w)/2,rc.y+(rc.h-h)/2,w,h); return true;
  }
  if(rc.isEmpty()) return true;
  ui_motion::OpacityLayer materialOpacity(g,opacity/255.);
  const std::array<int,4> borders{p.left,p.top,p.right,p.bottom};
  if(c.borders!=borders) {
    c.borders=borders;c.tiles.clear();c.stretchEquivalent=true;
    // Alpha-bearing corners use premultiplied source tiles, never the image-lattice shortcut.
    for(const auto color:b.pixels)if((color>>24)!=255){c.stretchEquivalent=false;break;}
    const int sx[]{0,p.left,b.width-p.right},sy[]{0,p.top,b.height-p.bottom};
    const int sw[]{p.left,b.width-p.left-p.right,p.right};
    const int sh[]{p.top,b.height-p.top-p.bottom,p.bottom};
    // Aseprite's drawSurfaceNine stretches the middle segments. This is pixel
    // equivalent to our legacy tiling only when each repeating axis is constant.
    for(int row=0;row<3;++row) for(int col=0;col<3;++col)
      for(int y=0;y<sh[row];++y) for(int x=0;x<sw[col];++x) {
        const auto color=b.pixels[(sy[row]+y)*b.width+sx[col]+x];
        if((col==1 && color!=b.pixels[(sy[row]+y)*b.width+sx[col]]) ||
           (row==1 && color!=b.pixels[sy[row]*b.width+sx[col]+x])) c.stretchEquivalent=false;
      }
  }
  if(c.stretchEquivalent && p.left>0 && p.right>0 && p.top>0 && p.bottom>0 &&
     rc.w>=2*p.left && rc.w>=p.left+p.right && rc.h>=2*p.top && rc.h>=p.top+p.bottom) {
    // Reuse Aseprite MIT UI -> laf/Skia nearest-neighbor image lattice directly.
    static const bool centerReference=std::getenv("MOONSPRITE_SKIN_CENTER_REFERENCE")!=nullptr;
    if(!centerReference){
      // stretchEquivalent proves the center is constant on both axes.
      const auto color=b.pixels[p.top*b.width+p.left];
      g.fillRect(gfx::rgba(color&255,(color>>8)&255,(color>>16)&255,color>>24),
        gfx::Rect(rc.x+p.left,rc.y+p.top,rc.w-p.left-p.right,rc.h-p.top-p.bottom));
    }
    g.drawSurfaceNine(c.surface.get(),gfx::Rect(0,0,b.width,b.height),
      gfx::Rect(p.left,p.top,b.width-p.left-p.right,b.height-p.top-p.bottom),rc,centerReference);
    return true;
  }
  // Textured skins and undersized rectangles retain exact fixed-corner/tile
  // semantics. Cache only tiny source segments; destination size isn't a key.
  const int left=std::min(p.left,rc.w/2),right=std::min(p.right,rc.w-left);
  const int top=std::min(p.top,rc.h/2),bottom=std::min(p.bottom,rc.h-top);
  const int sx[]{0,p.left,b.width-right},sy[]{0,p.top,b.height-bottom};
  const int sw[]{left,b.width-p.left-p.right,right},sh[]{top,b.height-p.top-p.bottom,bottom};
  const int dx[]{0,left,rc.w-right},dy[]{0,top,rc.h-bottom};
  const int dw[]{left,rc.w-left-right,right},dh[]{top,rc.h-top-bottom,bottom};
  const auto tileMatrix=g.matrix();
  const auto tileClip=g.getInternalSurface()->getClipBounds();
  static const bool tileReference=std::getenv("MOONSPRITE_SKIN_TILE_CLIP_REFERENCE")!=nullptr;
  for(int row=0;row<3;++row) for(int col=0;col<3;++col) {
    if(sw[col]<=0 || sh[row]<=0 || dw[col]<=0 || dh[row]<=0) continue;
    const int x=rc.x+dx[col],y=rc.y+dy[row];
    // Graphics offsets before the surface matrix; compare in device pixels.
    // A bounding clip is conservative even when damage has child/window holes.
    if(!tileReference&&(tileMatrix.isScaleTranslate()||!std::getenv("MOONSPRITE_ROTATED_SKIN_CULL_REFERENCE"))){
      auto device=tileMatrix.mapRect(gfx::RectF(float(x+g.getInternalDeltaX()),float(y+g.getInternalDeltaY()),float(dw[col]),float(dh[row])));
      // Rotated strips still have a conservative device-space bounding box.
      // Keep a pixel of coverage for sampler/edge rounding before rejecting.
      if(!tileMatrix.isScaleTranslate())device.enlarge(1.f);
      if(device.x>=tileClip.x2() || device.y>=tileClip.y2() || device.x2()<=tileClip.x || device.y2()<=tileClip.y)continue;
    }
    if((row!=1 && col!=1) || sw[col]==1 || sh[row]==1){
      ui::Paint blend;blend.blendMode(os::BlendMode::SrcOver);
      g.drawSurface(c.surface.get(),{sx[col],sy[row],sw[col],sh[row]},{x,y,dw[col],dh[row]},os::Sampling(),&blend);
      continue;
    }
    const std::array<int,4> key{sx[col],sy[row],sw[col],sh[row]};
    auto found=c.tiles.find(key);
    if(found==c.tiles.end()) {
      SkBitmap tile;
      if(!tile.tryAllocPixels(SkImageInfo::MakeN32Premul(sw[col],sh[row])))
        throw std::runtime_error("Cannot allocate skin source tile");
      for(int y=0;y<sh[row];++y) for(int x=0;x<sw[col];++x) {
        const auto color=b.pixels[(sy[row]+y)*b.width+sx[col]+x];
        *tile.getAddr32(x,y)=SkPreMultiplyARGB(color>>24,color&255,(color>>8)&255,(color>>16)&255);
      }
      tile.setImmutable();
      if(c.tiles.size()>=64) c.tiles.clear();
      found=c.tiles.emplace(key,std::move(tile)).first;
    }
    ui::Paint paint;
    const auto matrix=SkMatrix::Translate(float(x+g.getInternalDeltaX()),float(y+g.getInternalDeltaY()));
    paint.skPaint().setShader(found->second.makeShader(SkTileMode::kRepeat,SkTileMode::kRepeat,SkSamplingOptions(),matrix));
    g.drawRect(gfx::Rect(x,y,dw[col],dh[row]),paint);
  }
  return true;
}
bool Skin::drawPanelTab(ui::Graphics& g,gfx::Rect rc,bool first) const {
  if(!draw(g,"panel_tab_active",rc)) return false;
  // Concave corners turn the tab sides into the panel's top border. The
  // leftmost tab shares the panel's outer left edge, so it needs no left turn.
  for(const auto* slot:{"panel_tab_join_left","panel_tab_join_right"}) {
    const bool left=std::string(slot)=="panel_tab_join_left";
    const auto it=assets.patches.find(slot);
    if((left && first) || it==assets.patches.end()) continue;
    const auto& bitmap=*it->second.bitmap;
    const int w=std::min(bitmap.width,rc.w),h=std::min(bitmap.height,rc.h);
    draw(g,slot,gfx::Rect(left?rc.x:rc.x2()-w,rc.y2()-h,w,h),true);
  }
  return true;
}
namespace {
using Utf8Codec=std::wstring_convert<std::codecvt_utf8<char32_t>,char32_t>;

Utf8Codec& uiTextCodec() {
  // The default converter resets its conversion state per call. Reuse the
  // facet per thread so UI text does not rebuild an entire CRT locale.
  thread_local Utf8Codec codec;
  return codec;
}

bool useFreshTextCodec() {
  static const bool reference=std::getenv("MOONSPRITE_TEXT_CODEC_REFERENCE")!=nullptr;
  return reference;
}
}

std::u32string unicodeText(const std::string& value) {
  if(useFreshTextCodec())return Utf8Codec{}.from_bytes(value);
  return uiTextCodec().from_bytes(value);
}

std::string utf8Text(const std::u32string& value) {
  if(useFreshTextCodec())return Utf8Codec{}.to_bytes(value);
  return uiTextCodec().to_bytes(value);
}
void Skin::drawCheckbox(ui::Graphics& g,gfx::Rect row,bool checked,bool hover,bool pressed,bool enabled) const {
  const int opacity=enabled?255:115;
  const auto background=row;
  if(enabled && (pressed || hover))draw(g,pressed?"checkbox.pressed":"checkbox.hover",background,false,opacity);
  draw(g,checked?"checkbox.checked":"checkbox.unchecked",{row.x+4,row.y+(row.h-7)/2,7,7},true,opacity);
}
PixelCheckbox::PixelCheckbox(const PixelFont& font,const Skin& skin,std::u32string label,bool checked,std::function<void(bool)> changed)
  :PixelButton(font,skin,std::move(label),[]{}) {
  skinStyle="checkbox";active=checked;setTransparent(true);
  Click.connect([this,changed=std::move(changed)]{if(!isEnabled())return;active=!active;invalidate();if(changed)changed(active);});
}
PixelSwitch::PixelSwitch(const PixelFont& font,const Skin& skin,std::u32string label,bool checked,std::function<void(bool)> changed)
  :PixelButton(font,skin,std::move(label),[]{}) {
  if(caption.find_first_not_of(U" \t\r\n")==std::u32string::npos)throw std::invalid_argument("PixelSwitch requires a text label");
  skinStyle="switch";active=checked;
  Click.connect([this,changed=std::move(changed)]{if(!isEnabled())return;active=!active;invalidate();if(changed)changed(active);});
}
bool PixelSwitch::onProcessMessage(ui::Message* msg) {
  // Legacy input[type=checkbox] uses Space, rather than Enter, to toggle.
  if(msg->type()==ui::kKeyDownMessage || msg->type()==ui::kKeyUpMessage){const auto key=static_cast<ui::KeyMessage*>(msg);if(key->scancode()==ui::kKeyEnter || key->scancode()==ui::kKeyEnterPad)return false;}
  return PixelButton::onProcessMessage(msg);
}
PixelScrollBar::PixelScrollBar(const Skin& skin,bool vertical)
  :ui::ScrollBar(vertical?ui::VERTICAL:ui::HORIZONTAL,this),skin_(skin),vertical_(vertical) {
  setBorder(gfx::Border(0));setBarWidth(7*uiScale);setVisible(false);
}
void PixelScrollBar::configure(int total,int page,int value) {
  total=std::max(0,total);page=std::max(1,page);value=std::clamp(value,0,std::max(0,total-page));
  if(total_==total && page_==page && value_==value)return;
  const bool extentChanged=total_!=total||page_!=page;
  const bool positionChanged=value_!=value;
  total_=total;page_=page;value_=value;
  // Scrolling changes the thumb position, not its extent. setSize also
  // invalidates the widget, so do not issue that second repaint every tick.
  if(extentChanged)setSize(total_);
  if(positionChanged)setPos(value_);
}
void PixelScrollBar::setDockBounds(gfx::Rect track) {
  // Layout reserves six pixels: the seventh shares the content's outer edge.
  // Do not add another black strip or inset the thumb inside the track.
  setBounds(track);
}
gfx::Rect PixelScrollBar::edgeBounds(gfx::Rect frame,bool vertical) {
  const int thickness=7*uiScale;
  if(vertical){frame.x=frame.x2()-thickness;frame.w=thickness;}
  else{frame.y=frame.y2()-thickness;frame.h=thickness;}
  return frame;
}
void PixelScrollBar::setMaterialOpacity(int opacity,int hoverOpacity) {
  materialOpacity_=std::clamp(opacity,0,255);
  materialHoverOpacity_=hoverOpacity<0?materialOpacity_:std::clamp(hoverOpacity,0,255);
  // The editor composites the clipped background before this material. Keep
  // an opaque widget region so invalidation cannot escape into other panels.
  setTransparent(false);invalidate();
}
gfx::Rect PixelScrollBar::gridBounds(gfx::Rect viewport,bool vertical) {
  return vertical?gfx::Rect(viewport.x2(),viewport.y-uiScale,7*uiScale,viewport.h+2*uiScale):gfx::Rect(viewport.x,viewport.y2(),viewport.w,7*uiScale);
}
namespace {
struct ScrollDelivery final:ui::Property {
 bool queued=false;int value=0;
 ScrollDelivery():ui::Property("moonsprite.scroll-delivery"){}
};
thread_local PixelScrollBar* inputScroll=nullptr;
struct ScrollInputScope {
 PixelScrollBar* previous;
 explicit ScrollInputScope(PixelScrollBar* input):previous(inputScroll){inputScroll=input;}
 ~ScrollInputScope(){inputScroll=previous;}
};
void flushScroll(PixelScrollBar& bar){
 auto state=std::dynamic_pointer_cast<ScrollDelivery>(bar.getProperty("moonsprite.scroll-delivery"));
 if(state&&state->queued){state->queued=false;if(bar.changed)bar.changed(state->value);}
}
}
void PixelScrollBar::setViewScroll(const gfx::Point& point) {
  const int next=std::clamp(vertical_?point.y:point.x,0,std::max(0,total_-page_));
  if(next==value_)return;value_=next;setPos(next);
  if(inputScroll!=this){auto pending=std::dynamic_pointer_cast<ScrollDelivery>(getProperty("moonsprite.scroll-delivery"));if(pending)pending->queued=false;if(changed)changed(next);return;}
  auto state=std::dynamic_pointer_cast<ScrollDelivery>(getProperty("moonsprite.scroll-delivery"));
  if(!state){state=std::make_shared<ScrollDelivery>();setProperty(state);}
  state->value=next;if(state->queued)return;state->queued=true;
  auto* update=new ui::CallbackMessage([this,weak=std::weak_ptr<ScrollDelivery>(state)]{if(auto live=weak.lock();live&&live->queued)flushScroll(*this);});
  update->setRecipient(ui::Manager::getDefault());ui::Manager::getDefault()->enqueueMessage(update);
}
gfx::Rect PixelScrollBar::thumbBounds() {
  int pos=0,len=0;getScrollBarThemeInfo(&pos,&len);auto r=clientBounds();
  const int extent=vertical_?r.h:r.w;
  const int length=std::clamp(len,uiScale,std::max(uiScale,extent-2*uiScale));
  const int start=std::clamp(pos,uiScale,std::max(uiScale,extent-length-uiScale));
  if(vertical_){r.y+=start;r.h=length;}else{r.x+=start;r.w=length;}
  return r.offset(bounds().origin());
}
void PixelScrollBar::onPaint(ui::PaintEvent& ev) {
  auto& g=*ev.graphics();
  const std::string prefix=vertical_?"scrollbar.vertical.":"scrollbar.horizontal.";
  const auto thumb=thumbBounds().offset(-bounds().origin());
  auto paint=[&](ui::Graphics& target){
    {UiPaintScale scale(target);skin_.draw(target,prefix+"track",uiLogical(clientBounds()));}
    UiPaintScale scale(target,thumb.origin());
    skin_.draw(target,prefix+(thumbHover_ || hasCapture()?"hover":"normal"),uiLogical(gfx::Rect(0,0,thumb.w,thumb.h)));
  };
  const int alpha=thumbHover_ || hasCapture()?materialHoverOpacity_:materialOpacity_;
  if(alpha==255){paint(g);return;}
  const auto rc=clientBounds();
  if(!materialSurface_ || materialSurface_->width()!=rc.w || materialSurface_->height()!=rc.h)
    materialSurface_=os::instance()->makeRgbaSurface(rc.w,rc.h);
  materialSurface_->clear();{ui::Graphics material(materialSurface_);paint(material);}
  ui::Paint opacity;opacity.blendMode(os::BlendMode::SrcOver);opacity.skPaint().setAlpha(alpha);
  g.drawSurface(materialSurface_.get(),rc,rc,os::Sampling(),&opacity);
}
void PixelScrollBar::scrollWheelBy(int steps) {
  static const bool eagerScroll=std::getenv("MOONSPRITE_SCROLL_EAGER_REFERENCE")!=nullptr;
  if(!isEnabled()||!steps)return;
  const ScrollInputScope scope(eagerScroll?nullptr:this);
  const int next=int(std::clamp<long long>(value_+1LL*steps*wheelStep,0,std::max(0,total_-page_)));
  setViewScroll({next,next});
}
bool PixelScrollBar::onProcessMessage(ui::Message* msg) {
  static const bool eagerScroll=std::getenv("MOONSPRITE_SCROLL_EAGER_REFERENCE")!=nullptr;
  // Defer expensive content layout until the OS input batch has settled.
  // The thumb value stays immediate; release/blur always delivers the endpoint.
  if(msg->type()==ui::kSetCursorMessage||msg->type()==ui::kMouseUpMessage||msg->type()==ui::kFocusLeaveMessage)flushScroll(*this);
  const ScrollInputScope scope(!eagerScroll&&msg->type()==ui::kMouseMoveMessage&&hasCapture()?this:nullptr);

  if(!isEnabled()){if(hasCapture())releaseMouse();return ui::Widget::onProcessMessage(msg);}
  if(msg->type()==ui::kMouseDownMessage && !static_cast<ui::MouseMessage*>(msg)->left())return false;
  if(msg->type()==ui::kMouseMoveMessage || msg->type()==ui::kMouseEnterMessage || msg->type()==ui::kMouseLeaveMessage){
    const bool hover=msg->type()!=ui::kMouseLeaveMessage && thumbBounds().contains(static_cast<ui::MouseMessage*>(msg)->position());
    if(hover!=thumbHover_){thumbHover_=hover;invalidate();}
  }
  if(msg->type()==ui::kMouseWheelMessage){const auto delta=static_cast<ui::MouseMessage*>(msg)->wheelDelta();
    // LAF already normalizes wheel-down/right to positive deltas.
    const int steps=vertical_?delta.y:(delta.x?delta.x:delta.y);
    scrollWheelBy(steps);return true;}
  return ui::ScrollBar::onProcessMessage(msg);
}
// NumberInput.tsx filterNumericExpression: keep operators/space and admit e/E
// only after a decimal mantissa. Run inside the existing input transaction so
// typing, paste and Undo share one filtered edit and retain caret direction.
void PixelEntry::onChange() {
  if(hasProperty("moonsprite.ime-result-inserting"))return;
  if(numericExpressionFilter){
    const auto source=unicodeText(text());std::u32string filtered;
    std::vector<int> positions(source.size()+1);bool digit=false,dot=false,valid=true;
    for(std::size_t i=0;i<source.size();++i){
      const auto c=source[i];const bool number=c>=U'0'&&c<=U'9';
      const bool separator=javascriptWhitespace(c)||c==U'+'||c==U'-'||c==U'*'||c==U'/'||c==U'('||c==U')';
      if(number||c==U'.'||separator){
        filtered+=c;
        if(separator){digit=dot=false;valid=true;}
        else if(number)digit=true;
        else if(dot)valid=false;
        else dot=true;
      }else if((c==U'e'||c==U'E')&&digit&&valid){filtered+=c;valid=false;}
      positions[i+1]=int(filtered.size());
    }
    if(filtered!=source){
      const auto before=EntryEditHistory::state(*this);EntryEditHistory::Active edit(*this);
      setText(utf8Text(filtered));
      selectText(positions[std::clamp(before.anchor,0,int(source.size()))],positions[std::clamp(before.caret,0,int(source.size()))]);
    }
  }
  if(!deferredNumeric)ui::Entry::onChange();
}
// NumberInput.tsx: immediate step, 300ms delay, then accelerating repeat.
static std::int64_t numberStepperClock(){return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();}
void PixelEntry::initializeStepper(){
  stepperTimer_.Tick.connect([this]{
    if(!numericSteppers||!isEnabled()||isReadOnly()||!isVisible()||!hasCapture()||!stepperDirection_){stopStepper();if(stepperHeld_&&hasCapture())releaseMouse();stepperHeld_=false;return;}
    if(stepperDelay_)stepperDelay_=false;
    else if(!stepperAdjust(stepperDirection_)){stopStepper();return;}
    const double elapsed=double(numberStepperClock()-stepperStarted_);
    stepperTimer_.setInterval(int(24+156*std::exp(-elapsed/900.)));
  });
}
void PixelEntry::stopStepper(){stepperTimer_.stop();stepperDirection_=0;stepperDelay_=false;invalidate();}
bool PixelEntry::stepperAdjust(int direction){
  if(!isEnabled()||isReadOnly())return false;
  const auto before=numericValue?numericValue():0.;adjustNumber(direction);
  const auto after=numericValue?numericValue():before;
  return isEnabled()&&!isReadOnly()&&before!=after&&(direction>0?after<numericMaximum:after>numericMinimum);
}
void PixelEntry::startStepper(int direction){
  stopStepper();stepperDirection_=direction;stepperStarted_=numberStepperClock();
  if(!stepperAdjust(direction)){stopStepper();return;}
  stepperDelay_=true;stepperTimer_.setInterval(300);stepperTimer_.start();invalidate();
}
int PixelEntry::stepperAt(gfx::Point point)const{
  return 0;
  const auto r=bounds();const gfx::Rect column(r.x2()-18*uiScale,r.y+uiScale,17*uiScale,r.h-2*uiScale);
  if(!column.contains(point))return 0;return point.y<r.y+r.h/2?1:-1;
}
void PixelEntry::restoreNumericDraft() {
  if(numericMixed&&numericMixed()){setText("");return;}
  if(numericValue){std::ostringstream out;out.precision(numericExpressionFilter?17:12);out<<numericValue();setText(out.str());}
}
std::optional<double> PixelEntry::evaluateExpression() const {
  auto source=text();
  if(numericExpressionFilter){auto units=unicodeText(source);for(auto& c:units)if(javascriptWhitespace(c))c=U' ';source=utf8Text(units);}
  std::size_t at=0;int depth=0;
  auto space=[&]{while(at<source.size() && std::isspace(static_cast<unsigned char>(source[at])))++at;};
  std::function<double()> primary,product,sum;
  primary=[&]() -> double {
    space();if(++depth>64)throw std::runtime_error("Expression depth");
    if(at>=source.size())throw std::runtime_error("Missing operand");
    double value;
    if(source[at]=='+' || source[at]=='-'){const bool negative=source[at++]=='-';value=primary();if(negative)value=-value;}
    else if(source[at]=='('){++at;value=sum();space();if(at>=source.size() || source[at++]!=')')throw std::runtime_error("Missing parenthesis");}
    else{
      if(numericExpressionFilter){
        // numeric-expression.ts admits decimal tokens, never CRT hex floats.
        const auto start=at;auto digit=[](char c){return c>='0'&&c<='9';};std::size_t digits=0;
        while(at<source.size()&&digit(source[at])){++at;++digits;}
        if(at<source.size()&&source[at]=='.'){++at;while(at<source.size()&&digit(source[at])){++at;++digits;}}
        if(!digits)throw std::runtime_error("Invalid operand");
        if(at<source.size()&&(source[at]=='e'||source[at]=='E')){++at;if(at<source.size()&&(source[at]=='+'||source[at]=='-'))++at;const auto exponent=at;while(at<source.size()&&digit(source[at]))++at;if(at==exponent)throw std::runtime_error("Missing exponent");}
        struct NumericLocale{_locale_t value=_create_locale(LC_NUMERIC,"C");~NumericLocale(){if(value)_free_locale(value);}};static NumericLocale locale;
        if(!locale.value)throw std::runtime_error("Numeric locale unavailable");
        value=_strtod_l(source.substr(start,at-start).c_str(),nullptr,locale.value);
      }else{if(!(std::isdigit(static_cast<unsigned char>(source[at])) || source[at]=='.'))throw std::runtime_error("Invalid operand");std::size_t used=0;value=std::stod(source.substr(at),&used);at+=used;}
    }
    --depth;if(!std::isfinite(value))throw std::runtime_error("Nonfinite operand");return value;
  };
  product=[&]{double value=primary();space();while(at<source.size() && (source[at]=='*' || source[at]=='/')){const char op=source[at++];const double rhs=primary();if(op=='/' && rhs==0)throw std::runtime_error("Division zero");value=op=='*'?value*rhs:value/rhs;if(numericExpressionFilter&&!std::isfinite(value))throw std::runtime_error("Nonfinite product");space();}return value;};
  sum=[&]{double value=product();space();while(at<source.size() && (source[at]=='+' || source[at]=='-')){const char op=source[at++];const double rhs=product();value=op=='+'?value+rhs:value-rhs;if(numericExpressionFilter&&!std::isfinite(value))throw std::runtime_error("Nonfinite sum");space();}return value;};
  try{const double value=sum();space();if(at!=source.size() || !std::isfinite(value))return {};return value;}catch(...){return {};}
}
bool PixelEntry::commitExpression() {
  if(!(numeric || wheel) || !isEnabled() || isReadOnly())return false;
  const auto parsed=evaluateExpression();if(!parsed){if(deferredNumeric&&numericValue)restoreNumericDraft();return false;}
  try{double value=*parsed;if(deferredNumeric)value=std::min(numericMaximum,std::max(numericMinimum,value));std::ostringstream out;out.precision(numericExpressionFilter?17:12);out<<value;setText(out.str());if(deferredNumeric&&deferredCommit){if(!numericValue||value!=numericValue()||(numericMixed&&numericMixed()))deferredCommit();}else if(!deferredNumeric||!numericValue||value!=numericValue())Change();if(deferredNumeric&&numericValue)restoreNumericDraft();return true;}catch(...){if(deferredNumeric&&numericValue)restoreNumericDraft();return false;}
}

void PixelEntry::adjustNumber(int delta) {
  if(!isEnabled() || isReadOnly() || !delta)return;
  if(wheel){wheel(delta);return;}
  if(!numeric)return;
  try{if(deferredNumeric&&numericValue){const double current=numericValue(),next=std::min(numericMaximum,std::max(numericMinimum,current+delta*numericStep));if(next==current&&!(numericMixed&&numericMixed()))return;std::ostringstream out;out.precision(numericExpressionFilter?17:12);out<<next;setText(out.str());Change();invalidate();return;}std::size_t used=0;const double value=text().empty()?0:std::stod(text(),&used);
    if(used!=text().size() || !std::isfinite(value))return;
    std::ostringstream out;out.precision(numericExpressionFilter?17:12);out<<value+delta*numericStep;
    setText(out.str());Change();invalidate();
  }catch(...){ }
}
// Shared logical content geometry for entry-backed fields.
static constexpr int fieldTextHeight=UiSpacing::labelHeight;

static gfx::Rect fieldTextBounds(gfx::Rect field,int trailing,bool compact) {
  const int inset=fieldHorizontalInset(compact);
  const int height=fieldTextHeight*uiScale;
  return {field.x+inset,field.y+(field.h-height)/2,
          std::max(0,field.w-2*inset-trailing),height};
}

// Align the visible leading glyph while preserving any typed leading spaces.
static int fieldTextOrigin(const PixelFont& font,int left,std::u32string_view value) {
  if(value.empty())return left;
  const auto ink=font.inkBounds(std::u32string(value.substr(0,1)));
  return ink.isEmpty()?left:left-ink.x;
}

static int fieldPaintedAdvance(const PixelFont& font,std::u32string_view value) {
  int advance=0;
  for(auto glyph:value)advance+=font.measure(std::u32string(1,glyph));
  return advance;
}

static void drawInputFrame(ui::Graphics& g,const Skin& skin,gfx::Rect physical,bool frameHover=false) {
  skin.draw(g,frameHover?"entry.hover":"entry.normal",uiLogical(physical));
}
// Keep the existing MIT caret/scroll state authoritative. Geometry changes
// must apply the same all-visible correction as edits, without moving anchors.
static void refreshEntryViewport(PixelEntry& input) {
  int scroll=0,caret=0;input.getEntryThemeInfo(&scroll,&caret,nullptr,nullptr);
  // No scroll means there is nothing to correct. Avoid measuring UTF text,
  // suffix and shaped caret boxes on every input/paint/layout message.
  static const bool reference=std::getenv("MOONSPRITE_ENTRY_VIEWPORT_REFERENCE")!=nullptr;
  if(!scroll && !reference)return;
  if(input.bounds().w<input.currentContentWidth()*uiScale)return;
  if(scroll){input.setCaretPos(0);input.setCaretPos(caret);input.invalidate();}
}
bool PixelEntry::editClipboard(Cmd command) {
  if(!isEnabled())return false;
  EntryEditHistory::Record edit(*this,0);
  if(command==Cmd::Copy || command==Cmd::Cut) {
    if((command==Cmd::Copy || !isReadOnly()) && !selectedText().empty() &&
       trySetInputClipboardText(selectedText()) && command==Cmd::Cut)
      executeCmd(Cmd::DeleteNextChar);
  }else if(command==Cmd::Paste) {
    if(!isReadOnly()) {
      std::string text;
      if(ui::get_clipboard_text(text)) {
        // Actual legacy input paste replaces CR/LF/CRLF with one space.
        std::string normalized;normalized.reserve(text.size());
        for(std::size_t i=0;i<text.size();++i){
          if(text[i]=='\r'||text[i]=='\n'){
            normalized+=' ';if(text[i]=='\r'&&i+1<text.size()&&text[i+1]=='\n')++i;
          }else normalized+=text[i];
        }
        auto& system=*ui::UISystem::instance();
        NativeTextClipboard snapshot(system,[](const std::string&){return false;},
          [&](std::string& out){out=normalized;return true;},[]{return true;});
        if(selectedRange().isEmpty())deselectText();
        executeCmd(Cmd::Paste);
      }
    }
  }else return false;
  // Preserve the shared input's existing post-edit scroll correction for both
  // keyboard and menu commands; reuse Entry boxes and its one Change callback.
  refreshEntryViewport(*this);
  return true;
}
void PixelEntry::showInputEditMenu(gfx::Point position) {
  if(editMenuOpen_ || !isEnabled())return;
  // Entry::setText may leave an old anchor beyond the shortened value, which
  // selectedRange clamps against its sentinel box. Empty text has no selection.
  if(text().empty())selectText(0,0);
  PixelInputMenu menu(skin_);const bool selected=!selectedText().empty();
  auto history=EntryEditHistory::get(*this);
  auto historyItem=[&](std::u32string caption,std::u32string shortcut,bool forward){
    auto row=new PixelMenuItem(font_,skin_,std::move(caption),std::move(shortcut));
    row->setEnabled(!isReadOnly()&&!(forward?history->redo:history->undo).empty());
    row->Click.connect([this,history,forward]{history->restore(*this,forward,[this]{onChange();});});menu.addChild(row);
  };
  historyItem(U"撤销",U"Ctrl+Z",false);historyItem(U"重做",U"Ctrl+Y",true);
  menu.addChild(new PixelMenuSeparator(skin_));
  auto clipboard=ui::UISystem::instance()->clipboardDelegate();
  auto item=[&](std::u32string label,std::u32string shortcut,bool enabled,Cmd command){
    auto row=new PixelMenuItem(font_,skin_,std::move(label),std::move(shortcut));row->setEnabled(enabled);
    row->Click.connect([this,enabled,command]{if(!enabled || !isEnabled())return;
      if(!editClipboard(command)) {
        if(command==Cmd::SelectAll)selectAllText();
        else if(command==Cmd::DeleteNextChar && !isReadOnly() && !selectedText().empty()){EntryEditHistory::Record edit(*this,3);executeCmd(command);}
      }
    });menu.addChild(row);
  };
  item(U"剪切",U"Ctrl+X",selected&&!isReadOnly()&&clipboard,Cmd::Cut);
  item(U"复制",U"Ctrl+C",selected&&clipboard,Cmd::Copy);
  item(U"粘贴",U"Ctrl+V",!isReadOnly()&&clipboard&&clipboard->hasClipboardText(),Cmd::Paste);
  item(U"删除",U"Delete",selected&&!isReadOnly(),Cmd::DeleteNextChar);
  menu.addChild(new PixelMenuSeparator(skin_));
  item(U"全选",U"Ctrl+A",!text().empty(),Cmd::SelectAll);
  // Focus temporarily belongs to the menu, not another form field. Preserve
  // the input draft/selection and suppress numeric blur commit during this hop.
  editMenuOpen_=true;
  try {menu.showPopup(position,display());}catch(...){editMenuOpen_=false;editMenuRefocus_=true;requestFocus();throw;}
  editMenuOpen_=false;editMenuRefocus_=true;requestFocus();
}
namespace {
struct EntryWordDrag final:ui::Property {
 static constexpr const char* name="moonsprite.input-word-drag";
 int from,to;
 EntryWordDrag(int a,int b):ui::Property(name),from(a),to(b){}
};
struct EntryPointerGesture final:ui::Property {
 static constexpr const char* name="moonsprite.input-pointer-gesture";
 gfx::Point start;bool moved=false;
 explicit EntryPointerGesture(gfx::Point point):ui::Property(name),start(point){}
};
// Browser insertion, non-Shift navigation, Select All and effective history
// restore reset a held pointer's continuation. Deletion/Shift selection do not.
// Observe the completed command so read-only/failed/no-op routes stay neutral.
struct EntryPointerKey final {
 static constexpr const char* name="moonsprite.input-pointer-after-key";
 PixelEntry& input;EntryEditHistory::State before;
 explicit EntryPointerKey(PixelEntry& entry):input(entry),before(EntryEditHistory::state(entry)){}
 ~EntryPointerKey(){
  if(!input.hasCapture())return;
  const auto after=EntryEditHistory::state(input);
  if(before.text!=after.text||before.anchor!=after.anchor||before.caret!=after.caret)
   input.setProperty(std::make_shared<ui::Property>(name));
 }
};
}
bool PixelEntry::onProcessMessage(ui::Message* msg) {
  ControlPaintTimer profile("entry-message",msg->type()==ui::kPaintMessage);
  CompactUiTextScope compact(compactToolControl);
  if(false){
    if(stepperHeld_&&(!hasCapture()||!isEnabled()||isReadOnly()||!isVisible()||msg->type()==ui::kFocusLeaveMessage)){stopStepper();if(hasCapture())releaseMouse();stepperHeld_=false;}
    if(msg->type()==ui::kMouseDownMessage||msg->type()==ui::kMouseMoveMessage||msg->type()==ui::kMouseUpMessage||msg->type()==ui::kMouseLeaveMessage){
      const auto mouse=static_cast<ui::MouseMessage*>(msg);const int hover=msg->type()==ui::kMouseLeaveMessage?0:stepperAt(mouse->position());
      if(hover!=stepperHover_){stepperHover_=hover;invalidate();}
      if(isEnabled()&&!isReadOnly()&&msg->type()==ui::kMouseDownMessage&&mouse->left()&&hover){captureMouse();stepperHeld_=true;startStepper(hover);return true;}
      if(hasCapture()&&stepperHeld_){
        if(msg->type()==ui::kMouseLeaveMessage){stopStepper();stepperHeld_=false;releaseMouse();return true;}
        if(msg->type()==ui::kMouseUpMessage&&mouse->left()){stopStepper();stepperHeld_=false;releaseMouse();return true;}
        if(msg->type()==ui::kMouseMoveMessage){if(!hover||!mouse->left()){stopStepper();stepperHeld_=false;releaseMouse();}else if(stepperDirection_&&hover!=stepperDirection_)startStepper(hover);return true;}
      }
    }
  }
  if(msg->type()==ImeResultMessage::messageType()){
    if(isVisible()&&isEnabled()&&!isReadOnly()){
      EntryEditHistory::Record edit(*this,0);
      const auto before=text();
      {
        struct BatchChange {PixelEntry& input;explicit BatchChange(PixelEntry& value):input(value){input.setProperty(std::make_shared<ui::Property>("moonsprite.ime-result-inserting"));}~BatchChange(){input.removeProperty("moonsprite.ime-result-inserting");}} batch(*this);
        for(const auto cp:static_cast<ImeResultMessage*>(msg)->text)if(cp>=32)executeCmd(Cmd::InsertChar,int(cp));
      }
      if(text()!=before)onChange();
    }return true;
  }
  // Legacy text/decimal inputs retain selection across blur and programmatic
  // refocus. Keep explicit form focus callbacks free to select their own range.
  setPersistSelection(true);
  constexpr const char* pointerAfterKey=EntryPointerKey::name;
  if(msg->type()==ui::kFocusLeaveMessage){
    if(rightSelecting_&&!editMenuOpen_)editMenuRefocus_=false;
    if(hasCapture())releaseMouse();scrubbing_=false;rightSelecting_=false;
    removeProperty(pointerAfterKey);
  }
  if(msg->type()==ui::kMouseDownMessage||!hasCapture())removeProperty(pointerAfterKey);
  // Readonly click normalization is specific to a stationary click. A real
  // drag that returns to its anchor retains that interior endpoint on release.
  if(msg->type()==ui::kMouseDownMessage||!hasCapture())removeProperty(EntryPointerGesture::name);
  if(isEnabled()&&msg->type()==ui::kMouseDownMessage&&static_cast<ui::MouseMessage*>(msg)->left())
    setProperty(std::make_shared<EntryPointerGesture>(static_cast<ui::MouseMessage*>(msg)->position()));
  auto pointerGesture=std::dynamic_pointer_cast<EntryPointerGesture>(getProperty(EntryPointerGesture::name));
  if(pointerGesture&&msg->type()==ui::kMouseMoveMessage&&hasCapture()&&static_cast<ui::MouseMessage*>(msg)->position()!=pointerGesture->start)pointerGesture->moved=true;
  const bool pointerWasDragged=pointerGesture&&pointerGesture->moved;
  if(msg->type()==ui::kMouseUpMessage)removeProperty(EntryPointerGesture::name);
  std::optional<EntryPointerKey> pointerKey;
  if(msg->type()==ui::kKeyDownMessage&&hasCapture()&&!scrubbing_&&!rightSelecting_){
    const auto key=static_cast<ui::KeyMessage*>(msg);const auto code=key->scancode();
    const bool navigation=!key->shiftPressed()&&!key->altPressed()&&!key->cmdPressed()&&
      (code==ui::kKeyLeft||code==ui::kKeyRight||code==ui::kKeyHome||code==ui::kKeyEnd||code==ui::kKeyUp||code==ui::kKeyDown);
    const bool selection=code==ui::kKeyA&&key->onlyCtrlPressed();
    const bool paste=(code==ui::kKeyV&&key->onlyCtrlPressed())||(code==ui::kKeyInsert&&key->onlyShiftPressed());
    const bool history=(code==ui::kKeyBackspace&&key->onlyAltPressed())||(code==ui::kKeyY&&key->onlyCtrlPressed())||
      (code==ui::kKeyZ&&(key->onlyCtrlPressed()||key->modifiers()==ui::KeyModifiers(ui::kKeyCtrlModifier|ui::kKeyShiftModifier)));
    const bool insertion=!key->ctrlPressed()&&!key->altPressed()&&!key->cmdPressed()&&key->unicodeChar()>=32;
    if(navigation||selection||paste||history||insertion)pointerKey.emplace(*this);
  }
  auto nearestPaintedCaret=[&](gfx::Point point){
    const auto value=unicodeText(text());int scroll=0;getEntryThemeInfo(&scroll,nullptr,nullptr,nullptr);
    if(compactToolControl&&bounds().w>=currentContentWidth()*uiScale)scroll=0;
    CompactUiTextScope compact(compactToolControl);
    int best=std::clamp(scroll,0,int(value.size()));
    int x=bounds().x+getEntryTextBounds().x+fieldTextOrigin(font_,0,std::u32string_view(value).substr(best))*uiScale;
    int distance=std::abs(point.x-x);
    for(int i=best;i<int(value.size());++i){x+=font_.measure(value.substr(i,1))*uiScale;const int next=std::abs(point.x-x);if(next<distance){distance=next;best=i+1;}}
    return std::min(best,lastCaretPos());
  };
  if(msg->type()==ui::kMouseDownMessage||msg->type()==ui::kFocusLeaveMessage||msg->type()==ui::kKeyDownMessage||!hasCapture())removeProperty(EntryWordDrag::name);
  if(isEnabled()&&msg->type()==ui::kDoubleClickMessage&&static_cast<ui::MouseMessage*>(msg)->left()){
    const auto value=unicodeText(text());
    if(lastCaretPos()==int(value.size())){
      const int index=nearestPaintedCaret(static_cast<ui::MouseMessage*>(msg)->position());
      const auto range=inputWordRange(value,index,false),selection=inputWordRange(value,index,true);
      if(range.first>=0){requestFocus();selectText(selection.first,selection.second);setProperty(std::make_shared<EntryWordDrag>(range.first,range.second));captureMouse();EntryEditHistory::get(*this)->group=0;return true;}
    }
  }
  if(auto drag=std::dynamic_pointer_cast<EntryWordDrag>(getProperty(EntryWordDrag::name))){
    if(msg->type()==ui::kMouseMoveMessage&&hasCapture()){
      // Let the original Entry perform hit-testing/edge scrolling, then expand
      // its insertion endpoint with the shared browser-derived word service.
      const auto value=unicodeText(text());ui::Entry::onProcessMessage(msg);const auto point=static_cast<ui::MouseMessage*>(msg)->position();const auto rc=getEntryTextBounds().offset(bounds().origin());const int index=point.x>=rc.x&&point.x<rc.x2()?nearestPaintedCaret(point):caretPos();
      const auto range=inputWordRange(value,index,false);
      if(range.first>=0){if(index<drag->from)selectText(drag->to,range.first);else selectText(drag->from,range.second);}
      return true;
    }
    if(msg->type()==ui::kMouseUpMessage){removeProperty(EntryWordDrag::name);if(hasCapture())releaseMouse();return true;}
  }
  std::optional<int> shiftClickAnchor;
  std::optional<EntryEditHistory::State> mouseSelectionBefore;
  if(isEnabled()&&(msg->type()==ui::kMouseDownMessage||(msg->type()==ui::kMouseMoveMessage&&hasCapture())||msg->type()==ui::kDoubleClickMessage)) {
    mouseSelectionBefore=EntryEditHistory::state(*this);
    const auto mouse=static_cast<ui::MouseMessage*>(msg);
    if(msg->type()==ui::kMouseDownMessage&&mouse->left()&&mouse->shiftPressed())shiftClickAnchor=EntryEditHistory::state(*this).anchor;
  }
  if(rightSelecting_ && msg->type()==ui::kFocusLeaveMessage && !editMenuOpen_){rightSelecting_=false;editMenuRefocus_=false;if(hasCapture())releaseMouse();}
  if((editMenuOpen_ || editMenuRefocus_) && (msg->type()==ui::kFocusEnterMessage || msg->type()==ui::kFocusLeaveMessage)) {
    const bool entering=msg->type()==ui::kFocusEnterMessage;
    if(entering){if(!editMenuOpen_)editMenuRefocus_=false;showCaret();}
    else hideCaret();
    os::System::instance()->setTextInput(entering,entering?caretPosOnScreen():gfx::Point());
    invalidate();return true;
  }
  if(paletteViewport && !hasCapture() && msg->type()==ui::kMouseDownMessage && !paletteViewport().contains(static_cast<ui::MouseMessage*>(msg)->position()))return false;
  if(msg->type()==ui::kMouseDownMessage && static_cast<ui::MouseMessage*>(msg)->right()) {
    if(!isEnabled())return true;
    editMenuRefocus_=true;requestFocus();if(hasCapture())releaseMouse();scrubbing_=false;
    const auto mouse=static_cast<ui::MouseMessage*>(msg);const int best=nearestPaintedCaret(mouse->position());const auto range=selectedRange();
    if(range.isEmpty() || best<range.from || best>range.to)selectText(best,best);
    rightSelecting_=true;captureMouse();return true;
  }
  if(rightSelecting_ && (msg->type()==ui::kMouseMoveMessage || msg->type()==ui::kMouseUpMessage)) {
    if(!hasCapture()){rightSelecting_=false;editMenuRefocus_=false;return true;}
    if(msg->type()==ui::kMouseUpMessage && static_cast<ui::MouseMessage*>(msg)->right()){
      rightSelecting_=false;releaseMouse();showInputEditMenu(static_cast<ui::MouseMessage*>(msg)->position());
    }
    return true;
  }
  bool clipboardHandled=false,navigationHandled=false;
  std::optional<EntryEditHistory::Record> textEdit;
  if(msg->type()==ui::kKeyDownMessage && isEnabled() && hasFocus()) {
    const auto key=static_cast<ui::KeyMessage*>(msg);const auto code=key->scancode();
    auto history=EntryEditHistory::get(*this);
    const bool undo=(code==ui::kKeyBackspace&&key->onlyAltPressed())||(code==ui::kKeyZ&&(key->onlyCtrlPressed()||key->modifiers()==ui::KeyModifiers(ui::kKeyCtrlModifier|ui::kKeyShiftModifier)));
    const bool redo=(code==ui::kKeyY&&key->onlyCtrlPressed())||(undo&&key->shiftPressed());
    if(undo||redo){history->restore(*this,redo,[this]{onChange();});return true;}
    if(code==ui::kKeyMenu || (code==ui::kKeyF10 && key->onlyShiftPressed())){
      int scroll=0;getEntryThemeInfo(&scroll,nullptr,nullptr,nullptr);const auto value=unicodeText(text());
      const int start=std::clamp(scroll,0,int(value.size())),caret=std::clamp(caretPos(),start,int(value.size()));
      const auto rc=getEntryTextBounds();showInputEditMenu(bounds().origin()+gfx::Point(std::clamp(rc.x+font_.measure(value.substr(start,caret-start))*uiScale,rc.x,rc.x2()),rc.y2()));return true;
    }
    // Windows browser inputs do not delete for these modifier combinations.
    // MIT TextCmdProcessor otherwise maps them to word/end-of-line deletion.
    if((code==ui::kKeyBackspace||code==ui::kKeyDel)&&
       (key->altPressed()||(key->ctrlPressed()&&key->shiftPressed())))return true;
    // Match the legacy browser's word boundaries using the existing textarea
    // service. Entry boxes may combine codepoints: do not reinterpret them as
    // Unicode offsets until that separate mapping has been migrated.
    if(key->ctrlPressed()&&!key->altPressed()&&!key->cmdPressed()&&
       (code==ui::kKeyLeft||code==ui::kKeyRight||((code==ui::kKeyBackspace||code==ui::kKeyDel)&&!key->shiftPressed()))) {
      const auto value=unicodeText(text());
      if(lastCaretPos()==int(value.size())) {
        const bool deleting=code==ui::kKeyBackspace||code==ui::kKeyDel;
        const bool left=code==ui::kKeyLeft||code==ui::kKeyBackspace;
        if(deleting) {
          if(!isReadOnly()) {
            EntryEditHistory::Record edit(*this,0);
            if(selectedText().empty()){const int before=caretPos();selectText(before,inputWordStep(value,before,left,true));}
            if(!selectedText().empty())executeCmd(Cmd::DeleteNextChar);
          }
        }else {
          history->group=0;
          if(!isReadOnly()||(key->shiftPressed()&&!selectedText().empty())) {
            const auto before=EntryEditHistory::state(*this);
            selectText(key->shiftPressed()?before.anchor:inputWordStep(value,before.caret,left),inputWordStep(value,before.caret,left));
          }
        }
        navigationHandled=true;
      }
    }
    // Reuse MIT commands for anchors, boxes, scrolling and the IME caret.
    // Browser readonly inputs expose selection, without an editable caret.
    if(!key->altPressed()&&!key->cmdPressed()&&
       (((code==ui::kKeyLeft||code==ui::kKeyRight)&&!key->ctrlPressed())||
        code==ui::kKeyHome||code==ui::kKeyEnd||(code==ui::kKeyA&&key->onlyCtrlPressed()))) {
      history->group=0;const auto range=selectedRange();
      if(!isReadOnly()||code==ui::kKeyA||(key->shiftPressed()&&!selectedText().empty())) {
        if(!key->shiftPressed()&&(code==ui::kKeyLeft||code==ui::kKeyRight)&&!selectedText().empty()) {
          const int edge=code==ui::kKeyLeft?range.from:range.to;selectText(edge,edge);
        }else executeCmd(cmdFromKeyMessage(key),0,key->shiftPressed());
      }
      navigationHandled=true;
    }
    // Legacy bare inputs keep vertical navigation inside the field instead of
    // letting Manager move focus. Numeric controls retain their own route.
    if(!numeric&&!wheel&&!key->altPressed()&&!key->cmdPressed()) {
      if(code==ui::kKeyUp||code==ui::kKeyDown) {
        history->group=0;
        if(!isReadOnly()||(key->shiftPressed()&&!selectedText().empty()))
          executeCmd(code==ui::kKeyUp||isReadOnly()?Cmd::BegOfLine:Cmd::EndOfLine,0,key->shiftPressed());
        navigationHandled=true;
      }else if(code==ui::kKeyPageUp||code==ui::kKeyPageDown) {
        // Browser single-line Page keys leave selection and edit grouping intact.
        navigationHandled=true;
      }
    }
    const bool control=key->onlyCtrlPressed(),shift=key->onlyShiftPressed();
    if(control && (code==ui::kKeyC || code==ui::kKeyInsert))clipboardHandled=editClipboard(Cmd::Copy);
    else if((control && code==ui::kKeyX) || (shift && code==ui::kKeyDel))clipboardHandled=editClipboard(Cmd::Cut);
    else if((control && code==ui::kKeyV) || (shift && code==ui::kKeyInsert))clipboardHandled=editClipboard(Cmd::Paste);
    if(!clipboardHandled&&!navigationHandled&&!isReadOnly()){
      if(code==ui::kKeyBackspace||code==ui::kKeyDel)textEdit.emplace(*this,key->ctrlPressed()||key->altPressed()?0:code==ui::kKeyBackspace?2:3);
      else if(!key->ctrlPressed()&&!key->altPressed()&&!key->cmdPressed()&&key->unicodeChar()>=32)textEdit.emplace(*this,key->unicodeChar()<128?1:0);
      else if(code==ui::kKeyLeft||code==ui::kKeyRight||code==ui::kKeyHome||code==ui::kKeyEnd||code==ui::kKeyA)history->group=0;
    }
  }
  if(msg->type()==ui::kMouseLeaveMessage){if(frameHover_){frameHover_=false;invalidate();}}
  else if(msg->type()==ui::kMouseEnterMessage || msg->type()==ui::kMouseMoveMessage || msg->type()==ui::kMouseDownMessage || msg->type()==ui::kMouseUpMessage){
    const auto point=static_cast<ui::MouseMessage*>(msg)->position();
    const bool inside=bounds().contains(point) && (!paletteViewport || paletteViewport().contains(point));
    if(inside!=frameHover_){frameHover_=inside;invalidate();}
  }
  if(paletteViewport && !hasCapture() && msg->type()==ui::kMouseDownMessage && !paletteViewport().contains(static_cast<ui::MouseMessage*>(msg)->position()))return false;
  if(msg->type()==ui::kMouseDownMessage && isEnabled() && !isReadOnly() && focus){
    const auto mouse=static_cast<ui::MouseMessage*>(msg);
    const int suffixWidth=(font_.measure(suffix)+4)*uiScale;
    const bool scrub=(numeric || wheel) && (mouse->position().x<bounds().x+4*uiScale || (!suffix.empty() && mouse->position().x>=bounds().x2()-suffixWidth));
    // A focused field receives no second FocusEnter; scrubbing bypasses Entry's
    // focus handling entirely. Both clicks must still reopen the legacy flyout.
    if(mouse->left() && (hasFocus() || scrub))focus();
  }
  if(msg->type()==ui::kFocusEnterMessage || msg->type()==ui::kFocusLeaveMessage){if(auto history=std::dynamic_pointer_cast<EntryEditHistory>(getProperty(EntryEditHistory::propertyName)))history->group=0;invalidate();}
  if(isEnabled() && !isReadOnly() && (numeric || wheel)) {
    if(msg->type()==ui::kMouseDownMessage){const auto mouse=static_cast<ui::MouseMessage*>(msg);
      const int suffixWidth=(font_.measure(suffix)+4)*uiScale;
      if(mouse->left() && (mouse->position().x<bounds().x+4*uiScale || (!suffix.empty() && mouse->position().x>=bounds().x2()-suffixWidth))){scrubbing_=true;scrubLastX_=mouse->position().x;captureMouse();return true;}}
    if(scrubbing_ && msg->type()==ui::kMouseMoveMessage){const auto mouse=static_cast<ui::MouseMessage*>(msg);const int dx=mouse->position().x-scrubLastX_;scrubLastX_=mouse->position().x;adjustNumber(dx*(mouse->shiftPressed()?10:1));return true;}
    if(scrubbing_ && msg->type()==ui::kMouseUpMessage){scrubbing_=false;if(hasCapture())releaseMouse();if(blur)blur();return true;}
    if(msg->type()==ui::kKeyDownMessage){const auto key=static_cast<ui::KeyMessage*>(msg);if(key->scancode()==ui::kKeyUp || key->scancode()==ui::kKeyDown){adjustNumber(key->scancode()==ui::kKeyUp?1:-1);return true;}}
  }
  if(scrubbing_ && !hasCapture())scrubbing_=false;
  if(scrubbing_ && msg->type()==ui::kKeyDownMessage && static_cast<ui::KeyMessage*>(msg)->scancode()==ui::kKeyEsc){scrubbing_=false;if(hasCapture())releaseMouse();return true;}
  if(msg->type()==ui::kMouseEnterMessage && hover) hover();
  // Focus messages are queued. A later focus request or desktop close can
  // invalidate this entry before its old enter message reaches the widget.
  if(msg->type()==ui::kFocusEnterMessage && focus && isVisible() && ui::Manager::getDefault()->getFocus()==this) focus();
  if(isEnabled() && !isReadOnly() && msg->type()==ui::kMouseWheelMessage && (numeric || wheel)) {
    const auto mouse=static_cast<ui::MouseMessage*>(msg);
    if(!mouse->ctrlPressed() && !mouse->cmdPressed()) {const int dy=mouse->wheelDelta().y;if(dy) adjustNumber(dy>0?-1:1);return true;}
  }
  if(msg->type()==ui::kKeyDownMessage) {
    const auto key=static_cast<ui::KeyMessage*>(msg);
    if(key->scancode()==ui::kKeyEnter && accept) {const bool expression=deferredNumeric&&text().find_first_of("+-*/()",1)!=std::string::npos;commitExpression();if(!expression)accept();return true;}
    if(key->scancode()==ui::kKeyEsc && cancel) {cancel();return true;}
  }
  const bool handled=clipboardHandled || navigationHandled || ui::Entry::onProcessMessage(msg);
  if(mouseSelectionBefore&&(msg->type()==ui::kMouseDownMessage||msg->type()==ui::kMouseMoveMessage)&&hasCapture()&&!scrubbing_){
    const auto mouse=static_cast<ui::MouseMessage*>(msg);const auto rc=getEntryTextBounds().offset(bounds().origin());
    if(mouse->left()&&mouse->position().x>=rc.x&&mouse->position().x<rc.x2()&&lastCaretPos()==int(unicodeText(text()).size())){
      const int caret=nearestPaintedCaret(mouse->position());
      const int anchor=msg->type()==ui::kMouseDownMessage?(shiftClickAnchor?*shiftClickAnchor:caret):hasProperty(pointerAfterKey)?caret:mouseSelectionBefore->anchor;
      selectText(anchor,caret);
    }
  }
  if(msg->type()==ui::kMouseUpMessage&&isReadOnly()){
    const auto mouse=static_cast<ui::MouseMessage*>(msg);
    // Browser readonly inputs have no interior editable caret after a plain
    // click clears selection. Keep the logical drag anchor until release.
    if(mouse->left()&&!mouse->shiftPressed()&&!pointerWasDragged&&selectedText().empty()){
      const int end=lastCaretPos(),caret=caretPos()==end?end:0;selectText(caret,caret);
    }
  }
  if(msg->type()==ui::kMouseUpMessage)removeProperty(pointerAfterKey);
  if(shiftClickAnchor)selectText(*shiftClickAnchor,caretPos());
  else if(mouseSelectionBefore&&msg->type()==ui::kMouseMoveMessage&&hasCapture()){
    const auto mouse=static_cast<ui::MouseMessage*>(msg);
    if(mouse->left()&&mouse->shiftPressed())selectText(caretPos(),caretPos());
  }
  if(mouseSelectionBefore){
    const auto after=EntryEditHistory::state(*this);
    if(after.anchor!=mouseSelectionBefore->anchor||after.caret!=mouseSelectionBefore->caret)
      if(auto history=std::dynamic_pointer_cast<EntryEditHistory>(getProperty(EntryEditHistory::propertyName)))history->group=0;
  }
  // A field that can show its entire value must not retain an end-only scroll
  // left over from the smaller geometry used before the toolbar relayout.
  refreshEntryViewport(*this);
  if(msg->type()==ui::kFocusLeaveMessage && blur) {if(deferredNumeric&&numericMounted&&!numericMounted()){if(numericValue)restoreNumericDraft();}else{commitExpression();blur();}}return handled;
}
void PixelEntry::onResize(ui::ResizeEvent& ev) {
  auto rect=ev.bounds();rect.h=(compactToolControl?15:textControlHeight)*uiScale;setBoundsQuietly(rect);
  refreshEntryViewport(*this);
}
void PixelEntry::smokeNumericSteppers(){
 const bool flag=numericSteppers;numericSteppers=false;const auto width=currentContentWidth();const auto textBounds=onGetEntryTextBounds();numericSteppers=true;
 if(width!=currentContentWidth()||textBounds!=onGetEntryTextBounds()||stepperAt(bounds().center())||stepperAt({bounds().x2()-4*uiScale,bounds().y+4*uiScale}))throw std::runtime_error("Removed numeric stepper still reserves width or accepts arrow hits");
 numericSteppers=flag;
}

int PixelEntry::contentWidth() const {
  if(fixedContentWidth_>0)return fixedContentWidth_;
  return currentContentWidth();
}
int PixelEntry::widthForValue(const std::u32string& value) const {
  CompactUiTextScope compact(compactToolControl);
  const int width=fieldPaintedAdvance(font_,value);
  // Compact padding does not imply a tightly cropped field. Reserve a
  // stable editing gutter after the longest legal value (including its unit).
  const int editingRoom=compactToolControl?7:4;
  const int measured=(2*fieldHorizontalInset(compactToolControl)+uiScale-1)/uiScale
    +editingRoom+width+(suffix.empty()?0:font_.measure(suffix)+uiGap);
  return compactToolControl?std::max(32,measured):measured;
}
int PixelEntry::currentContentWidth() const {
  CompactUiTextScope compact(compactToolControl);
  const auto value=unicodeText(text());
  const int visible=fieldPaintedAdvance(font_,value);
  const int frame=(2*fieldHorizontalInset(compactToolControl)+uiScale-1)/uiScale;
  const int trailing=suffix.empty()?0:font_.measure(suffix)+UiSpacing::related;
  // The compact entry paints Fusion at 80%. A larger native caret metric
  // must not promote a fitting value to a horizontally scrolled display.
  if(compactToolControl)return frame+std::max(font_.measure(U"0"),visible)+1+trailing;
  // Entry scrolls when its end caret reaches the right edge, even if the
  // painted Fusion glyphs already fit. Include both metrics in the width.
  const int editingPixels=int(std::ceil(getCharBoxBounds(lastCaretPos()).x*scale().x));
  const int editing=(editingPixels+theme()->getCaretSize(const_cast<PixelEntry*>(this)).w+uiScale)/uiScale;
  return frame+std::max({font_.measure(U"0")+1,visible+1,editing})+trailing;
}
gfx::Rect PixelEntry::onGetEntryTextBounds() const {
  CompactUiTextScope compact(compactToolControl);
  const int trailing=suffix.empty()?0:font_.measure(suffix)+UiSpacing::related;
  return fieldTextBounds(clientBounds(),trailing*uiScale,compactToolControl);
}
void PixelEntry::onPaint(ui::PaintEvent& ev) {
  ControlPaintTimer profile("entry-paint");
  CompactUiTextScope compact(compactToolControl);
  PreferenceSearchPaint searchPaint(*ev.graphics(),*this);
  auto& g=*ev.graphics();PhysicalViewportClip viewportClip(g,paletteViewport?std::optional<gfx::Rect>(paletteViewport().offset(-bounds().origin())):std::nullopt);UiPaintScale scale(g);const auto rc=uiLogical(clientBounds());
  if(!isTransparent()&&getProperty("moonsprite.dialog-control-background"))g.fillRect(skin_["background"],rc);
  ui_motion::stateMaterials(*this,g,"entry-frame",isEnabled()&&frameHover_?"hover":"normal",ui_motion::Channel::Fast,[&](const auto& visual){drawInputFrame(g,skin_,uiPhysical(rc),visual=="hover");});
  if(false){
    const int left=rc.x2()-19;g.fillRect(skin_["border"],{left,rc.y+1,1,rc.h-2});
    for(int direction:{1,-1}){const int top=direction>0?rc.y+1:rc.y+rc.h/2;const int height=direction>0?rc.h/2-1:rc.h-rc.h/2-1;
      const gfx::Rect cell(left+1,top,17,height);g.fillRect(skin_[isEnabled()&&!isReadOnly()&&stepperHover_==direction?"accent":"button"],cell);
      skin_.draw(g,std::string(direction>0?"icon.up":"icon.down")+(isEnabled()&&!isReadOnly()?"":"-disabled"),{cell.x+(cell.w-5)/2,cell.y+(cell.h-5)/2,5,5},true);
    }
    g.fillRect(skin_["border"],{left+1,rc.y+rc.h/2,17,1});
  }
  int scroll=0,caret=0,state=0;Range selection;getEntryThemeInfo(&scroll,&caret,&state,&selection);
  const auto value=unicodeText(text());if(compactToolControl&&bounds().w>=currentContentWidth()*uiScale)scroll=0;const int start=std::clamp(scroll,0,int(value.size()));
  const auto physicalText=getEntryTextBounds();
  const auto textBounds=uiLogical(physicalText);
  const auto hint=value.empty()?unicodeText(placeholder()):std::u32string{};
  const auto visible=value.empty()?std::u32string_view(hint):std::u32string_view(value).substr(start);
  int x=fieldTextOrigin(font_,textBounds.x,visible);
  const int y=textBounds.y;
  const int suffixWidth=font_.measure(suffix);
  g.save();
  translateFieldPaint(g,physicalText.x%uiScale);
  g.clipRect(textBounds);
  if(!hint.empty())font_.draw(g,hint,x,y,skin_["muted"]);
  for(int i=start;i<int(value.size());++i) {
    const auto glyph=value.substr(i,1);const int width=font_.measure(glyph);
    if(!selection.isEmpty() && i>=selection.from && i<selection.to) g.fillRect(skin_["accent"],gfx::Rect(x,y,width,10));
    font_.draw(g,glyph,x,y,(skin_[isEnabled()?"text":"muted"]));if(hasFocus() && state && i==caret) g.fillRect(skin_["text"],gfx::Rect(std::max(x,textBounds.x),y,1,10));x+=width;
  }
  if(hasFocus() && state && caret==int(value.size())) g.fillRect(skin_["text"],gfx::Rect(std::max(x,textBounds.x),y,1,10));
  g.restore();
  if(!suffix.empty()){
    const int suffixX=std::min((x+uiGap)*uiScale+physicalText.x%uiScale,
                               clientBounds().x2()-fieldHorizontalInset(compactToolControl)-suffixWidth*uiScale);
    g.save();
    translateFieldPaint(g,suffixX%uiScale);
    font_.draw(g,suffix,suffixX/uiScale,y,skin_[isEnabled()?"text":"muted"]);
    g.restore();
  }

}
void PixelSlider::begin() {if(!active_) {active_=true;if(interactionBegin) interactionBegin();}}
void PixelSlider::finish() {if(!active_)return;active_=false;if(interactionCommit) interactionCommit();invalidate();}
void PixelSlider::change(int next,bool shift) {
  next=std::clamp(next,minimum,maximum);
  if(shift && next!=minimum && next!=maximum) {const int stride=percentage?10:5;next=std::clamp(int(std::floor(double(next)/stride+0.5))*stride,minimum,maximum);}
  if(next!=value) {value=next;if(changed) changed(value);invalidate();}
}
bool PixelSlider::onProcessMessage(ui::Message* msg) {
  ControlPaintTimer profile("slider-message",msg->type()==ui::kPaintMessage);
  // LAF sends the end-of-OS-batch cursor message to the captured control.
  // Flush here, before a popup/window can consume it and before this batch is
  // painted; the timer is only a fallback for input without a cursor message.
  if(colorEditorInteraction&&msg->type()==ui::kSetCursorMessage)NativePointerFrame::flush(*this);
  if(msg->type()==ui::kMouseMoveMessage || msg->type()==ui::kMouseEnterMessage || msg->type()==ui::kMouseLeaveMessage || msg->type()==ui::kFocusLeaveMessage) {
    bool hover=false;
    if((hasFocus() || active_) && (msg->type()==ui::kMouseMoveMessage || msg->type()==ui::kMouseEnterMessage))hover=skin_.selectionContains(skin_.selectionMaterialBounds(bounds()),static_cast<ui::MouseMessage*>(msg)->position());
    if(hover!=selectionHover_){selectionHover_=hover;invalidate();}
  }
  if(msg->type()==ui::kFocusEnterMessage)invalidate();
  if(msg->type()==ui::kKeyDownMessage && static_cast<ui::KeyMessage*>(msg)->scancode()==ui::kKeyEsc && interactionCancel) {
    if(active_){if(colorEditorInteraction)NativePointerFrame::cancel(*this);active_=false;if(hasCapture())releaseMouse();interactionCancel();invalidate();}return true;
  }
  if(msg->type()==ui::kFocusLeaveMessage) {if(colorEditorInteraction)NativePointerFrame::flush(*this);finish();if(hasCapture()) releaseMouse();}
  if(!isEnabled()) {if(colorEditorInteraction)NativePointerFrame::cancel(*this);finish();return ui::Widget::onProcessMessage(msg);}
  if(msg->type()==ui::kMouseDownMessage || msg->type()==ui::kMouseMoveMessage || msg->type()==ui::kMouseUpMessage) {
    const auto mouse=static_cast<ui::MouseMessage*>(msg);
    if(msg->type()==ui::kMouseDownMessage && mouse->left()) {requestFocus();captureMouse();begin();}
    if(hasCapture()) {
      if(colorEditorInteraction && msg->type()==ui::kMouseUpMessage && mouse->left()) {NativePointerFrame::flush(*this);releaseMouse();finish();releaseFocus();return true;}
      const auto rc=bounds();const int left=rc.x+uiScale,width=std::max(1,rc.w-2*uiScale-1);
      const double progress=std::clamp(double(mouse->position().x-left)/width,0.0,1.0);
      const int next=int(std::floor(minimum+progress*(maximum-minimum)+0.5));
      if(colorEditorInteraction&&msg->type()==ui::kMouseMoveMessage){
        NativePointerFrame::queue(*this,[this,next,shift=mouse->shiftPressed()]{if(active_&&hasCapture()&&isEnabled())change(next,shift);});
      }else change(next,mouse->shiftPressed());
      if(msg->type()==ui::kMouseUpMessage && mouse->left()) {releaseMouse();finish();}
      return true;
    }
  }
  if(msg->type()==ui::kMouseWheelMessage) {
    const auto mouse=static_cast<ui::MouseMessage*>(msg);const int delta=mouse->wheelDelta().y;
    if(!delta) return true;
    if(colorEditorInteraction)NativePointerFrame::flush(*this);
    const int stride=mouse->shiftPressed()?(percentage?10:5):1;
    const int next=std::clamp(value+(delta<0?stride:-stride),minimum,maximum);
    if(next!=value) {const bool discrete=colorEditorInteraction||!active_;begin();change(next,false);if(discrete) finish();}return true;
  }
  if(msg->type()==ui::kKeyDownMessage || msg->type()==ui::kKeyUpMessage) {
    const auto key=static_cast<ui::KeyMessage*>(msg);int next=value;
    switch(key->scancode()) {
      case ui::kKeyLeft:case ui::kKeyDown:next=value-1;break;
      case ui::kKeyRight:case ui::kKeyUp:next=value+1;break;
      case ui::kKeyHome:next=minimum;break;case ui::kKeyEnd:next=maximum;break;
      case ui::kKeyPageUp:next=value+std::max(1,(maximum-minimum)/10);break;
      case ui::kKeyPageDown:next=value-std::max(1,(maximum-minimum)/10);break;
      default:return ui::Widget::onProcessMessage(msg);
    }
    if(msg->type()==ui::kKeyDownMessage) {begin();change(next,colorEditorInteraction?false:key->shiftPressed());}else if(!hasCapture()&&!colorEditorInteraction) finish();return true;
  }
  return ui::Widget::onProcessMessage(msg);
}
void PixelSlider::onResize(ui::ResizeEvent& ev) {auto rect=ev.bounds();rect.h=textControlHeight*uiScale;setBoundsQuietly(rect);}
void PixelSlider::setColorTrack(int marker,std::array<std::uint32_t,5> stops) {
  if(colorEditorInteraction&&!hasProperty(ControlUnderlay::key)){
    setProperty(std::make_shared<ControlUnderlay>([this](ui::Graphics& target){
      auto* popup=dynamic_cast<PixelDialog*>(window());
      if(!popup||parent()!=popup)return false;
      // Color fields live in the padded dialog body. Their alpha corners need
      // the dialog material, not a traversal of its title and sibling fields.
      auto inner=uiLogical(popup->clientBounds());
      inner.x+=DialogLayout::inset;inner.w-=2*DialogLayout::inset;
      inner.y+=DialogLayout::bodyTop;inner.h-=DialogLayout::bodyTop+DialogLayout::inset;
      const auto body=uiDisplayRect(inner,popup->bounds().origin());
      if(!body.contains(bounds()))return false;
      ui::Graphics background(target.display(),base::AddRef(target.getInternalSurface()),popup->bounds().x,popup->bounds().y);
      background.saveClip();
      background.clipRect(target.getClipBounds().offset(bounds().origin()-popup->bounds().origin()));
      {UiPaintScale scale(background);skin_.drawDialogBackground(background,uiLogical(popup->clientBounds()));}
      background.restoreClip();return true;
    }));
  }
  if(colorStops_==stops&&value==marker)return;
  if(colorStops_!=stops){colorStops_=stops;colorTrack_.reset();}
  value=marker;
  invalidate();
}
void PixelSlider::onPaint(ui::PaintEvent& ev) {
  ControlPaintTimer profile("slider-paint");
  PreferenceSearchPaint searchPaint(*ev.graphics(),*this);
  auto& g=*ev.graphics();UiPaintScale scale(g);const auto rc=uiLogical(clientBounds());
  if(!isTransparent()&&getProperty("moonsprite.dialog-control-background"))g.fillRect(skin_["background"],rc);
  // Normal material bounds own layout; selection pixels extend outward.
  const char* slot="slider.normal";
  const auto border=rc;
  skin_.draw(g,slot,border);
  const int width=std::max(0,border.w-2),height=std::max(0,border.h-2);
  const double progress=maximum>minimum?std::clamp(double(value-minimum)/(maximum-minimum),0.0,1.0):0;
  const int fill=int(std::floor(width*progress+0.5));
  if(colorStops_ && border.w>4 && border.h>4){
    const gfx::Rect track(border.x+2,border.y+2,border.w-4,border.h-4);
    const auto& stops=*colorStops_;
    const auto columnColors=[&](int x){
      const double t=double(x)/std::max(1,track.w-1)*4;
      const int i=std::min(3,int(t));
      const double f=t-i;
      const auto channel=[&](int n){
        return int(std::floor(((stops[i]>>(8*n))&255)*(1-f)+((stops[i+1]>>(8*n))&255)*f+.5));
      };
      const int r=channel(0),g=channel(1),b=channel(2),a=channel(3);
      const auto composite=[&](int checker){
        const auto over=[&](int c){return (c*a+checker*(255-a)+127)/255;};
        return std::uint32_t(over(r)|(over(g)<<8)|(over(b)<<16))|0xff000000u;
      };
      return std::array<std::uint32_t,2>{composite(192),composite(128)};
    };
    if(!colorTrack_||colorTrack_->width()!=track.w||colorTrack_->height()!=track.h){
      auto surface=os::instance()->makeRgbaSurface(track.w,track.h);
      if(surface){
        os::SurfaceLock lock(surface.get());
        auto& pixels=static_cast<os::SkiaSurface*>(surface.get())->bitmap();
        for(int x=0;x<track.w;++x){
          const auto colors=columnColors(x);
          for(int y=0;y<track.h;++y){const auto color=colors[(x/4+y/4)%2];*pixels.getAddr32(x,y)=SkColorSetARGB(255,color&255,(color>>8)&255,(color>>16)&255);}
        }
      }
      if(surface)surface->setImmutable();
      colorTrack_=std::move(surface);
    }
    if(colorTrack_)g.drawSurface(colorTrack_.get(),{0,0,track.w,track.h},track,os::Sampling(),nullptr);
    const auto part=skin_.assets.patches.find("icon.marker-light");
    if(part!=skin_.assets.patches.end()){
      const auto box=pickerMarkerBox({track.x,track.y,track.w,track.h},progress,.5,part->second.bitmap->width,part->second.bitmap->height);
      const int sx=std::clamp(box.x-track.x+box.w/2,0,track.w-1);
      const int sy=std::clamp(box.y-track.y+box.h/2,0,track.h-1);
      const auto p=columnColors(sx)[(sx/4+sy/4)%2];
      skin_.draw(g,pickerLightMarker(p&255,(p>>8)&255,(p>>16)&255)?"icon.marker-light":"icon.marker-dark",{box.x,box.y,box.w,box.h},true);
    }
  }
  else if(fill>0 && height>0) {g.saveClip();const int filledWidth=progress>=1.0?border.w:std::min(border.w,fill+1);g.clipRect(gfx::Rect(border.x,border.y,filledWidth,border.h));skin_.draw(g,"slider.fill",border);g.restoreClip();}
  if(hasFocus() || active_)skin_.drawSelectionBorder(g,uiPhysical(rc),selectionHover_);
  const auto style=skin_.assets.text.find(slot);
  const auto color=skin_[isEnabled()?"text":"muted"];
  if(!colorStops_){auto label=valueLabel?valueLabel(value):unicodeText(std::to_string(value))+(percentage?U"%":numberSuffix);font_.draw(g,label,rc.x+(rc.w-font_.measure(label))/2,rc.y+(rc.h-10)/2,color);}
}
namespace {
// Insets reserve the skin's frame first, then the requested clear content gap.
gfx::Border menuInsets(const Skin& skin,const char* slot) {
  auto found=skin.assets.patches.find(slot);
  if(found==skin.assets.patches.end()) return gfx::Border(1+uiGap);
  const auto& patch=found->second;
  return gfx::Border(patch.left+uiGap,patch.top+uiGap,patch.right+uiGap,patch.bottom+uiGap);
}
gfx::Border menuBarInsets(const Skin& skin,int reduction=0) {
  return gfx::Border(std::max(1,4-reduction),2,std::max(1,4-reduction),2);
}
gfx::Border menuRowInsets() {
  return gfx::Border(uiGap,uiGap,uiGap,uiGap);
}
constexpr int menuIconSize=11;
void paintMenuRow(ui::Widget& widget,ui::Graphics& g,const Skin& skin,gfx::Rect row,bool highlighted){
  ui_motion::stateMaterials(widget,g,"menu-material",highlighted?"hover":"normal",ui_motion::Channel::Fast,[&](const auto& visual){
    skin.draw(g,"menu_item",row);
    if(visual=="hover"&&!skin.draw(g,"menu_item_hover",row))g.fillRect(skin["panel"],row);
  });
}
gfx::Rect menuIconBounds(const gfx::Rect& content,int x,int size) {
  const gfx::Rect container(x,content.y+(content.h-menuIconSize)/2,menuIconSize,menuIconSize);
  return gfx::Rect(container.x+(container.w-size)/2,container.y+(container.h-size)/2,size,size);
}
int menuIconGutter(const PixelMenuItem& item,bool inBar) {
  if(inBar) return 0;
  // Reserve one aligned column only when this menu actually has icons/checks.
  auto needsIcon=[](const PixelMenuItem& entry) {return (entry.iconSkin && !entry.icon.empty()) || bool(entry.checked);};
  if(needsIcon(item)) return menuIconSize+uiGap;
  if(item.parent()) for(auto child:item.parent()->children()) {
    auto entry=dynamic_cast<PixelMenuItem*>(child);
    if(entry && needsIcon(*entry)) return menuIconSize+uiGap;
  }
  return 0;
}
}
gfx::Border menuPopupContentInsets(const Skin& skin){return menuInsets(skin,"menu_popup")+gfx::Border(-uiGap);}
void drawMenuRowMaterial(ui::Widget& widget,ui::Graphics& graphics,const Skin& skin,gfx::Rect row,bool highlighted){
  paintMenuRow(widget,graphics,skin,row,highlighted);
}
ui::Window* canvasCursorPopup(ui::Manager& manager,gfx::Point screen){
  for(auto* child:manager.children()){
    auto* window=static_cast<ui::Window*>(child);
    if(window->isDesktop())break;
    if(!window->isVisible()||!window->display()||!window->display()->nativeWindow())continue;
    if(!dynamic_cast<PixelPopupWindow*>(window)&&!dynamic_cast<ui::MenuBoxWindow*>(window)&&
       !window->hasProperty("moonsprite.block-canvas-cursor"))continue;
    const auto& display=*window->display();
    // Owned native windows cover their full client frame, including the
    // surrounding menu material and areas where no child accepts input.
    if(window->ownDisplay()){
      if(display.nativeWindow()->frame().contains(screen))return window;
    }else if(window->bounds().contains(display.nativeWindow()->pointFromScreen(screen)))return window;
  }
  return nullptr;
}
int menuPopupRowHeight(){return std::max(PixelFont::cell,menuIconSize)+2*uiGap;}
PixelMenu::PixelMenu(const Skin& skin):skin_(skin) {
  setTransparent(false);
  auto inset=menuPopupContentInsets(skin);
  // The menu frame owns the outline; rows supply their own content padding.
  inset*=uiScale;
  setBorder(inset);setChildSpacing(0);
}
void PixelMenu::onPaint(ui::PaintEvent& ev) {
  auto& g=*ev.graphics();
  // Native layered-window transparent corners can retain white compositor pixels.
  // Composite the exact RGBA frame over the parent display pixels instead.
  if(!inBar() && display() && display()->parentDisplay()){
    auto* parent=display()->parentDisplay();
    const auto screen=display()->nativeWindow()->pointToScreen(bounds().origin());
    const auto origin=parent->nativeWindow()->pointFromScreen(screen);
    const gfx::Rect source(origin,clientBounds().size());
    os::Paint copy;copy.blendMode(os::BlendMode::Src);
    g.drawSurface(parent->backLayer()->surface().get(),source,clientBounds(),os::Sampling(),&copy);
  }
  UiPaintScale scale(g);const auto rc=uiLogical(clientBounds());
  if(inBar())g.fillRect(skin_["background"],rc);
  if(!inBar()){if(!display()||!display()->parentDisplay())g.fillRect(skin_["panel"],rc);if(!skin_.draw(g,"menu_popup",rc))g.drawRect(skin_["border"],rc);}
}

PixelMenuItem::PixelMenuItem(const PixelFont& font,const Skin& skin,std::u32string caption,std::u32string shortcut)
  :ui::MenuItem(""),font_(font),skin_(skin),caption_(std::move(caption)),shortcut_(std::move(shortcut)) {}
void PixelMenuSeparator::onSizeHint(ui::SizeHintEvent& ev) {
  // Reserve one material pixel above and below the divider.
  ev.setSizeHint((2*uiGap+1)*uiScale,3*uiScale);
}
void PixelMenuSeparator::onPaint(ui::PaintEvent& ev) {
  auto& g=*ev.graphics();UiPaintScale scale(g);const auto rc=uiLogical(clientBounds());
  g.fillRect(skin_["background"],rc);skin_.draw(g,"menu_item",rc);
  if(rc.w>2*uiGap) g.fillRect(skin_["border"],gfx::Rect(rc.x+uiGap,rc.y+1,rc.w-2*uiGap,1));
}
void PixelMenuItem::onValidate() {if(available) setEnabled(available());}
gfx::Size PixelMenuItem::topMenuSizeHint(int reduction) const {
  CompactUiTextScope compact(false);
  const auto inset=menuBarInsets(skin_,reduction);
  const auto captionInk=font_.inkBounds(caption_),shortcutInk=font_.inkBounds(shortcut_);
  const int iconHeight=iconSkin && !icon.empty()?menuIconSize:0;
  return {(captionInk.w+inset.width())*uiScale,
          (15)*uiScale};
}
void PixelMenuItem::onSizeHint(ui::SizeHintEvent& ev) {
  if(inBar()){ev.setSizeHint(topMenuSizeHint(barInsetReduction));return;}
  const auto inset=inBar()?menuBarInsets(skin_,barInsetReduction):menuRowInsets();
  const auto captionInk=font_.inkBounds(caption_),shortcutInk=font_.inkBounds(shortcut_);
  const int iconHeight=iconSkin && !icon.empty()?menuIconSize:0;
  const int lineHeight=std::max({inBar()?9:menuIconSize,captionInk.h,shortcutInk.h,iconHeight});
  const int extra=(hasSubmenu() && !inBar()?menuIconSize+uiGap:0)+menuIconGutter(*this,inBar())+(inBar() || shortcut_.empty()?0:8+shortcutInk.w);
  ev.setSizeHint((captionInk.w+inset.width()+extra)*uiScale,(lineHeight+inset.height())*uiScale);
}
void PixelMenuItem::onPaint(ui::PaintEvent& ev) {
  CompactUiTextScope compact(false);
  auto& g=*ev.graphics();UiPaintScale scale(g);const auto rc=uiLogical(clientBounds());
  tooltips::PaintedText tooltipText(*this,font_,rc);
  // Each menu item owns its paint region; cover content behind the popup.
  g.fillRect(skin_["background"],rc);
  const bool highlighted=(isHighlighted()||(inBar()&&hasMouse()))&&isEnabled();
  if(!inBar())paintMenuRow(*this,g,skin_,rc,highlighted);
  const auto inset=inBar()?menuBarInsets(skin_,barInsetReduction):menuRowInsets();
  const gfx::Rect content(rc.x+inset.left(),rc.y+inset.top(),rc.w-inset.width(),rc.h-inset.height());
  const auto captionInk=font_.inkBounds(caption_),shortcutInk=font_.inkBounds(shortcut_);
  // Fusion's ten-pixel cell includes blank bearings. Align the visible ink,
  // retaining a common baseline for the caption and its shortcut.
  // Top menus share the font cell/baseline. Per-label ink centering moves
  // lowercase Latin titles relative to CJK and changes with descenders.
  const int textY=inBar()?content.y+(content.h-PixelFont::cell)/2:
    content.y+(content.h-captionInk.h)/2-captionInk.y;
  const auto color=skin_[inBar()?(highlighted?"text":"muted"):(isEnabled()?"text":"muted")];
  if(iconSkin && !icon.empty()) iconSkin->draw(g,icon+(isEnabled()?"":"-disabled"),menuIconBounds(content,content.x,menuIconSize),true);
  if(hasSubmenu() && !inBar() && menuMarks) menuMarks->draw(g,"right",menuIconBounds(content,content.x2()-menuIconSize,5),true);
  tooltipText.draw(g,caption_,content.x+menuIconGutter(*this,inBar())-captionInk.x,textY,color);
  if(!inBar()) {
    const int shortcutRight=content.x2()-(hasSubmenu()?menuIconSize+uiGap:0);
    tooltipText.draw(g,shortcut_,shortcutRight-shortcutInk.w-shortcutInk.x,textY,skin_["muted"]);
    if(checked && checked() && menuMarks) menuMarks->draw(g,"check",menuIconBounds(content,content.x,7),true);
  }
}
PixelButton::PixelButton(const PixelFont& font,const Skin& skin,std::u32string label,std::function<void()> action)
  :ui::Button(""),font_(font),skin_(skin),caption(std::move(label)) {
  setTransparent(true);
  Click.connect(std::move(action));
  groupHold_.Tick.connect([this]{
    groupHold_.stop();
    if(!isEnabled() || !hasCapture() || !openGroup)return;
    releaseMouse();setSelected(false);invalidate();openGroup();
  });
}
PixelButton::~PixelButton(){unbindGlobalColorDrag(*this);}

gfx::Rect PixelButton::switchToggleBounds() const {
  const auto rc=clientBounds();
  const int inset=switchTrackInset(rc.h,uiScale);
  return gfx::Rect(rc.x2()-inset-switchTrackWidth*uiScale,rc.y+inset,
                   switchTrackWidth*uiScale,switchTrackHeight*uiScale).offset(bounds().origin());
}
void PixelButton::onResize(ui::ResizeEvent& ev) {
  if(colorRole || columnHeaderAction)setTransparent(true);
  if(isCheckbox()){auto rect=ev.bounds();rect.h=(compactToolControl?15:textControlHeight)*uiScale;setBoundsQuietly(rect);}
  else ui::Button::onResize(ev);
}
bool PixelButton::onProcessMessage(ui::Message* msg) {
  if(msg->type()==ui::kDoubleClickMessage&&!doubleClick){
    // Windows substitutes this for the second press of a rapid click pair.
    const auto& mouse=*static_cast<ui::MouseMessage*>(msg);
    ui::MouseMessage down(ui::kMouseDownMessage,mouse,mouse.position());
    down.setRecipient(this);
    return sendMessage(&down);
  }
  if(skinStyle=="palette-resize"&&isEnabled()&&msg->type()==ui::kSetCursorMessage){
    ui::set_mouse_cursor(ui::kSizeWECursor);return true;
  }
  ControlPaintTimer profile(ControlPaintProfile::get().path.empty()?"button-message":"button-message:"+skinStyle+":"+utf8Text(caption)+":"+(isTransparent()?"transparent":"opaque"),msg->type()==ui::kPaintMessage);
  if(processGlobalColorDrag(*this,msg))return true;
  if(msg->type()==ui::kMouseLeaveMessage){if(contentPointerInside_){contentPointerInside_=false;invalidate();}}
  else if(msg->type()==ui::kMouseEnterMessage || msg->type()==ui::kMouseMoveMessage || msg->type()==ui::kMouseDownMessage || msg->type()==ui::kMouseUpMessage){
    const auto point=static_cast<ui::MouseMessage*>(msg)->position();
    const bool inside=bounds().contains(point) && (!paletteViewport || paletteViewport().contains(point));
    if(inside!=contentPointerInside_){contentPointerInside_=inside;invalidate();}
  }
  if(skinStyle=="switch"){
    if(msg->type()==ui::kMouseLeaveMessage){switchPointerInside_=false;invalidate();}
    else if(msg->type()==ui::kMouseEnterMessage || msg->type()==ui::kMouseMoveMessage || msg->type()==ui::kMouseDownMessage || msg->type()==ui::kMouseUpMessage){
      const auto point=static_cast<ui::MouseMessage*>(msg)->position();
      const bool inside=switchToggleBounds().contains(point) && (!paletteViewport || paletteViewport().contains(point));
      if(inside!=switchPointerInside_){switchPointerInside_=inside;invalidate();}
    }
  }
  if(isCheckbox()) {
    // Normal material is transparent: expose the parent when hover/held ends.
    setTransparent(true);
    // Pointer messages use physical display coordinates, including while captured.
    // Keep state repainting independent of the manager's HAS_MOUSE update order.
    if(msg->type()==ui::kMouseLeaveMessage){checkboxPointerInside_=false;invalidate();}
    else if(msg->type()==ui::kMouseEnterMessage || msg->type()==ui::kMouseMoveMessage ||
            msg->type()==ui::kMouseDownMessage || msg->type()==ui::kMouseUpMessage){
      const auto point=static_cast<ui::MouseMessage*>(msg)->position();
      const bool inside=bounds().contains(point) && (!paletteViewport || paletteViewport().contains(point));
      if(checkboxPointerInside_!=inside){checkboxPointerInside_=inside;invalidate();}
    }
  }
  if(isCheckbox() && (msg->type()==ui::kKeyDownMessage || msg->type()==ui::kKeyUpMessage)) {
    const auto key=static_cast<ui::KeyMessage*>(msg);
    if(key->scancode()==ui::kKeyEnter || key->scancode()==ui::kKeyEnterPad)return false;
  }

  if(paletteViewport && !hasCapture() && msg->type()==ui::kMouseDownMessage && !paletteViewport().contains(static_cast<ui::MouseMessage*>(msg)->position()))return false;
  if(pointerPress && isEnabled() && msg->type()==ui::kMouseDownMessage){const auto& mouse=*static_cast<ui::MouseMessage*>(msg);if(mouse.left() || mouse.right()){pointerPress(mouse);return true;}}
  if(framePress && isEnabled()) {
    if(msg->type()==ui::kMouseDownMessage && static_cast<ui::MouseMessage*>(msg)->left()){auto& mouse=*static_cast<ui::MouseMessage*>(msg);frameDragStart=mouse.position().x;framePress(mouse);requestFocus();captureMouse();return true;}
    if(msg->type()==ui::kMouseMoveMessage && hasCapture()){if(frameDrag && (labelOnly || std::abs(static_cast<ui::MouseMessage*>(msg)->position().x-frameDragStart)>=4*uiScale))frameDrag(static_cast<ui::MouseMessage*>(msg)->position().x);return true;}
    if(msg->type()==ui::kMouseUpMessage && hasCapture()){const int x=static_cast<ui::MouseMessage*>(msg)->position().x;releaseMouse();if(std::abs(x-frameDragStart)>=4*uiScale){if(frameDrop)frameDrop(x);}else if(frameClick)frameClick();return true;}
    if(msg->type()==ui::kKeyDownMessage && static_cast<ui::KeyMessage*>(msg)->scancode()==ui::kKeyEsc && hasCapture()){releaseMouse();return true;}
  }
  if(rowDrop && isEnabled()) {
    if(msg->type()==ui::kMouseDownMessage && static_cast<ui::MouseMessage*>(msg)->left()) {
      rowDragStart=static_cast<ui::MouseMessage*>(msg)->position().y;Click();requestFocus();captureMouse();return true;
    }
    if(msg->type()==ui::kMouseMoveMessage && hasCapture())return true;
    if(msg->type()==ui::kMouseUpMessage && hasCapture()) {
      const auto y=static_cast<ui::MouseMessage*>(msg)->position().y;releaseMouse();if(std::abs(y-rowDragStart)>=4*uiScale)rowDrop(y);return true;
    }
    if(msg->type()==ui::kKeyDownMessage && static_cast<ui::KeyMessage*>(msg)->scancode()==ui::kKeyEsc && hasCapture()){releaseMouse();return true;}
  }
  if(isEnabled() && doubleClick && msg->type()==ui::kDoubleClickMessage) {
    // Widget translates unhandled double-clicks back into MouseDown. A right
    // double-click on a left-only action must not re-enter pointerPress/context.
    if(!doubleClickLeftOnly || static_cast<ui::MouseMessage*>(msg)->left())doubleClick();
    return true;
  }
  if(paletteCell && isEnabled() && palettePress && msg->type()==ui::kMouseDownMessage) {palettePress(*static_cast<ui::MouseMessage*>(msg));return true;}
  if(paletteCell && isEnabled() && msg->type()==ui::kMouseDownMessage && static_cast<ui::MouseMessage*>(msg)->left()) {Click();return true;}
  if(msg->type()==ui::kMouseEnterMessage && hover) hover();
  if(openGroup) {
    if(msg->type()==ui::kKeyDownMessage && isEnabled()) {
      const auto code=static_cast<ui::KeyMessage*>(msg)->scancode();
      if(code==ui::kKeyDown || code==ui::kKeyF4){groupHold_.stop();openGroup();return true;}
    }
    if(msg->type()==ui::kMouseDownMessage && isEnabled() && static_cast<ui::MouseMessage*>(msg)->left()) {
      groupPressOrigin_=static_cast<ui::MouseMessage*>(msg)->position();groupHold_.start();
    }
    if(msg->type()==ui::kMouseMoveMessage) {
      const auto point=static_cast<ui::MouseMessage*>(msg)->position();
      if(std::hypot(double(point.x-groupPressOrigin_.x),double(point.y-groupPressOrigin_.y))>8)groupHold_.stop();
    }
    if(msg->type()==ui::kMouseUpMessage || msg->type()==ui::kMouseLeaveMessage)groupHold_.stop();
  }
  if(msg->type()==ui::kMouseDownMessage && isEnabled() && context && static_cast<ui::MouseMessage*>(msg)->right()) {context();return true;}
  if(msg->type()==ui::kMouseUpMessage&&hasCapture()){
    // HAS_MOUSE is updated separately from the captured pointer messages.
    const auto& mouse=*static_cast<ui::MouseMessage*>(msg);
    const bool inside=bounds().contains(mouse.position())&&(!paletteViewport||paletteViewport().contains(mouse.position()));
    const bool invoke=isEnabled()&&inside;
    const auto open=invoke&&mouse.left()?openGroup:std::function<void()>{};
    releaseMouse();
    setSelected(false);
    if(hoverRepaint)hoverRepaint();
    if(invoke&&mouse.button()!=ui::kButtonNone){
      if(mouse.left())onClick();
      else if(!getProperty("moonsprite.recent-card-action")){
        if(mouse.right())onRightClick();
        else onClick();
      }
    }
    if(open)open();
    return true;
  }
  ControlPaintTimer baseProfile("button-base",msg->type()==ui::kPaintMessage);
  const bool handled=ui::Button::onProcessMessage(msg);
  if(paletteRepaint && (msg->type()==ui::kMouseEnterMessage || msg->type()==ui::kMouseLeaveMessage || msg->type()==ui::kMouseMoveMessage)) paletteRepaint();
  if(hoverRepaint && (msg->type()==ui::kMouseEnterMessage || msg->type()==ui::kMouseLeaveMessage || msg->type()==ui::kMouseDownMessage || msg->type()==ui::kMouseUpMessage)) hoverRepaint();
  return handled;
}
// legacy PalettePanel nameLuminance: alpha composite over white, threshold150.
std::uint32_t PixelButton::paletteNameTextColor(std::uint32_t rgba){const double a=(rgba>>24)/255.0;const double luminance=(.299*(rgba&255)+.587*((rgba>>8)&255)+.114*((rgba>>16)&255))*a+255*(1-a);return luminance>150?0xff111111:0xffffffff;}
gfx::Rect PixelButton::paletteColorBounds() const {
  auto rc=paletteMaterialRect?gfx::Rect(*paletteMaterialRect).offset(bounds().origin()):bounds();
  if(paletteCell && !recentColorSwatch && active && !paletteSharedSelection) rc.shrink(2*uiScale);
  return rc;
}
bool PixelButton::paletteSelectionContains(gfx::Point position) const {
  if(!paletteCell || recentColorSwatch || paletteSharedSelection || !active || !bounds().contains(position)) return false;
  return skin_.selectionContains(paletteMaterialRect?gfx::Rect(*paletteMaterialRect).offset(bounds().origin()):bounds(),position);
}
gfx::Rect PixelButton::iconContentBounds(const std::string& state) const {
  auto rc=uiLogical(clientBounds());
  // Icon geometry is independent of the state material's fixed borders.
  constexpr int glyph=11;const int size=std::min({glyph,rc.w,rc.h});
  return {rc.x+(rc.w-size)/2,rc.y+(rc.h-size)/2,size,size};
}
// Center the visible icon pixels, preserving its original bitmap and alpha.
static void drawCaptionIcon(ui::Graphics& g,const Skin& skin,const std::string& name,gfx::Rect slot,int opacity) {
  const auto it=skin.assets.patches.find(name);if(it==skin.assets.patches.end())return;
  const auto& b=*it->second.bitmap;int x0=b.width,y0=b.height,x1=0,y1=0;
  for(int y=0;y<b.height;++y)for(int x=0;x<b.width;++x)if(b.pixels[y*b.width+x]>>24){x0=std::min(x0,x);y0=std::min(y0,y);x1=std::max(x1,x+1);y1=std::max(y1,y+1);}
  if(x1>x0 && y1>y0)skin.draw(g,name,{slot.x+(slot.w-(x1-x0))/2-x0,slot.y+(slot.h-(y1-y0))/2-y0,b.width,b.height},true,opacity,true);
}
namespace {
struct RecentCardAction final:ui::Property {
 int role;std::string identity;
 RecentCardAction(int value,std::string key):ui::Property("moonsprite.recent-card-action"),role(value),identity(std::move(key)){}
};
gfx::Color recentActionInk(const PixelButton& button,const Skin& skin,int role,bool hover){
 auto color=[&](const char* name,gfx::Color fallback){const auto found=skin.assets.colors.find(name);if(found==skin.assets.colors.end())return fallback;const auto rgba=found->second;return gfx::rgba(rgba&255,(rgba>>8)&255,(rgba>>16)&255,rgba>>24);};
 if((role==2||role==3)&&(hover||(role==3&&button.isSelected())))return color("dangerHover",gfx::rgba(241,107,104));
 if(role==0&&button.active)return hover?color("accentHover",gfx::rgba(71,139,255)):skin["accent"];
 return hover?skin["text"]:skin["muted"];
}
void paintRecentAction(PixelButton& button,ui::Graphics& g,const Skin& skin,gfx::Rect rect,int role){
 if(!button.iconSkin)return;const bool hover=button.isEnabled()&&button.contentPointerInside();const auto target=recentActionInk(button,skin,role,hover);
 const auto ink=ui_motion::controlColor(button,"recent-action-ink",target,bool(g.display()));
 const int offset=role==2?ui_motion::iconPressOffset(button,button.isEnabled()&&button.isSelected(),bool(g.display())):0;
 if(auto surface=dynamic_cast<os::SkiaSurface*>(g.getInternalSurface())){auto& canvas=surface->canvas();const int saved=canvas.getSaveCount();SkPaint tint;tint.setAlphaf(button.isEnabled()?1.f:.42f);tint.setColorFilter(SkColorFilters::Blend(SkColorSetARGB(gfx::geta(ink),gfx::getr(ink),gfx::getg(ink),gfx::getb(ink)),SkBlendMode::kSrcIn));canvas.saveLayer(nullptr,&tint);button.iconSkin->draw(g,button.icon,rect.offset(0,offset),true);canvas.restoreToCount(saved);}
}
}
void bindRecentCardAction(PixelButton& button,int role,const std::string& identity){
 const auto prior=std::dynamic_pointer_cast<RecentCardAction>(button.getProperty("moonsprite.recent-card-action"));if(prior&&prior->role==role&&prior->identity==identity)return;
 // Virtual native row slots must not blend a recycled project's prior state.
 button.removeProperty("moonsprite.ui-motion");button.setProperty(std::make_shared<RecentCardAction>(role,identity));button.setTransparent(true);button.invalidate();
}
void verifyRecentCardAction(PixelButton& button,const Skin& skin){
 auto role=std::dynamic_pointer_cast<RecentCardAction>(button.getProperty("moonsprite.recent-card-action"));if(!role)throw std::runtime_error("Actual recent action is unbound");
 const auto priorLevel=ui_motion::level;const bool priorActive=button.active;const auto priorRole=role->role;struct Restore{std::function<void()> fn;~Restore(){fn();}}restore{[&]{role->role=priorRole;button.active=priorActive;ui_motion::configure(priorLevel);}};
 auto require=[](bool value,const char* why){if(!value)throw std::runtime_error(why);};ui_motion::configure(ui_motion::Level::Off);
 auto surface=os::instance()->makeRgbaSurface(button.bounds().w,button.bounds().h);surface->clear();{ui::Graphics g(nullptr,surface,0,0);ui::PaintEvent event(&button,&g);button.onPaint(event);}int alphaPixels=0;{os::SurfaceLock lock(surface.get());require(gfx::geta(surface->getPixel(0,0))==0,"Recent card action must retain transparent background");for(int y=0;y<surface->height();++y)for(int x=0;x<surface->width();++x)alphaPixels+=gfx::geta(surface->getPixel(x,y))>0;}require(alphaPixels>0,"Recent card action lost original icon");{os::SurfaceLock lock(surface.get());const auto expected=recentActionInk(button,skin,role->role,button.isEnabled()&&button.contentPointerInside());for(int y=0;y<surface->height();++y)for(int x=0;x<surface->width();++x){const auto pixel=surface->getPixel(x,y);if(gfx::geta(pixel)>=250)require(std::abs(gfx::getr(pixel)-gfx::getr(expected))<=2&&std::abs(gfx::getg(pixel)-gfx::getg(expected))<=2&&std::abs(gfx::getb(pixel)-gfx::getb(expected))<=2,"Recent action rendered color channel mismatch");}}
 button.active=false;const auto normal=recentActionInk(button,skin,0,false),hover=recentActionInk(button,skin,0,true);button.active=true;require(recentActionInk(button,skin,0,false)==skin["accent"],"Pinned action uses actual accent");require(recentActionInk(button,skin,0,true)!=hover,"Pinned hover uses accent-hover");require(recentActionInk(button,skin,2,true)==recentActionInk(button,skin,3,true),"Delete and discard share original danger hover");
 ui_motion::configure(ui_motion::Level::Full);const auto now=ui_motion::Clock::now();ui_motion::controlColor(button,"recent-action-check",normal,true,now);ui_motion::controlColor(button,"recent-action-check",hover,true,now);auto state=ui_motion::WidgetState::get(button);require(state->timer.isRunning(),"Recent action ink must transition");ui_motion::configure(ui_motion::Level::Off);require(!state->timer.isRunning(),"Recent action Off leaked Timer");
}
void PixelButton::onPaint(ui::PaintEvent& ev) {
  ControlPaintTimer profile("button-paint");
 CompactUiTextScope compact(compactToolControl);
 if(skinStyle=="palette-resize"){
   auto& g=*ev.graphics();UiPaintScale scale(g);const auto r=uiLogical(clientBounds());
   auto mask=os::instance()->makeRgbaSurface(3,5);mask->clear();
   {ui::Graphics glyph(mask);skin_.draw(glyph,"palette_resize_grip",{0,0,3,5},true);}
   const auto background=skin_["background"];
   const double light=.2126*gfx::getr(background)+.7152*gfx::getg(background)+.0722*gfx::getb(background);
   const auto ink=light<128?gfx::rgba(255,255,255):gfx::rgba(0,0,0);
   // UiPaintScale follows Graphics' surface-coordinate convention. drawPath
   // applies the widget delta in a different order and loses it at scale 2.
   // Use the same tinted surface path as native icons, including sheet alpha.
   g.drawColoredRgbaSurface(mask.get(),ink,r.x+(r.w-3)/2,r.y+(r.h-5)/2);
   return;
 }

  PreferenceSearchPaint searchPaint(*ev.graphics(),*this,hasMouse(),active);
  auto& g=*ev.graphics();
  PhysicalViewportClip viewportClip(g,paletteViewport?std::optional<gfx::Rect>(paletteViewport().offset(-bounds().origin())):std::nullopt);
  if(!isTransparent()&&getProperty("moonsprite.dialog-control-background")){
    UiPaintScale backgroundScale(g);g.fillRect(skin_["background"],uiLogical(clientBounds()));
  }
  UiPaintScale scale(g,paletteMaterialRect?paletteMaterialRect->origin():gfx::Point());
  const float pressShift=0.f; // Pressed artwork owns its inset; never translate the whole material.
  if(pressShift)g.concat(gfx::Matrix::MakeAll(1,0,0,0,1,pressShift,0,0,1));
  auto rc=uiLogical(paletteMaterialRect?gfx::Rect(paletteMaterialRect->size()):clientBounds());
  tooltips::PaintedText tooltipText(*this,font_,rc);
  auto clipTooltip=[&](gfx::Rect clip){tooltipText.clipRect(clip);g.clipRect(clip);};
  auto labelColor=[&](gfx::Color color){return ui_motion::controlColor(*this,"button-label-color",color,bool(g.display()));};
  if(auto recent=std::dynamic_pointer_cast<RecentCardAction>(getProperty("moonsprite.recent-card-action"))){paintRecentAction(*this,g,skin_,rc,recent->role);return;}
  if(isCheckbox()) {
    // Existing controlled bindings own their checked state through the icon.
    const bool checked=skinStyle=="checkbox"?active:icon!="checkboxUnchecked";
    const bool over=checkboxPointerInside_.value_or(hasMouse());
    const std::string visual=!isEnabled()?"disabled":isSelected()&&(!hasCapture()||over)?"pressed":over?"hover":"normal";
    ui_motion::stateMaterials(*this,g,"checkbox-container",visual,ui_motion::Channel::Fast,[&](const auto& state){skin_.drawCheckbox(g,rc,checked,state=="hover",state=="pressed",state!="disabled");});
    tooltipText.saveClip();g.saveClip();clipTooltip({rc.x+15,rc.y,std::max(0,rc.w-15),rc.h});
    const auto ink=font_.inkBounds(caption);
    tooltipText.draw(g,caption,rc.x+15-ink.x,rc.y+(rc.h-ink.h)/2-ink.y,labelColor(skin_[isEnabled()?"text":"muted"]));
    tooltipText.restoreClip();g.restoreClip();return;
  }
  if(skinStyle=="switch") {
    const int opacity=isEnabled()?255:166;
    ui_motion::stateMaterials(*this,g,"switch-container",isEnabled()&&contentPointerInside_?"hover":"normal",ui_motion::Channel::Fast,[&](const auto& visual){skin_.draw(g,visual=="hover"?"switch.container.hover":"switch.container",rc,false,opacity);});
    const auto physicalToggle=switchToggleBounds().offset(-bounds().origin());
    const auto toggle=uiLogical(physicalToggle);
    const bool over=isEnabled() && switchPointerInside_;
    g.save();
    translateFieldPaint(g,physicalToggle.x%uiScale,physicalToggle.y%uiScale);
    if(!ui_motion::drawSwitchMotion(*this,skin_,g,toggle,active,over,opacity))skin_.draw(g,std::string(active?"switch.on.":"switch.off.")+(over?"hover":"normal"),toggle,false,opacity);
    g.restore();
    const int physicalPadding=clientBounds().x2()-physicalToggle.x2();
    const int padding=physicalPadding/uiScale;auto text=gfx::Rect(rc.x+padding,rc.y+2,std::max(0,toggle.x-uiGap-(rc.x+padding)),std::max(0,rc.h-4));
    tooltipText.saveClip();g.saveClip();clipTooltip(text);
    if(iconSkin && !icon.empty()){
      const auto part=iconSkin->assets.patches.find(icon);const int iw=part==iconSkin->assets.patches.end()?11:part->second.bitmap->width;
      drawCaptionIcon(g,*iconSkin,icon,{text.x,rc.y,iw,rc.h},opacity);text.x+=iw+uiGap;text.w=std::max(0,text.w-iw-uiGap);
    }
    clipTooltip(text);const auto ink=font_.inkBounds(caption);
    translateFieldPaint(g,physicalPadding%uiScale);
    tooltipText.draw(g,caption,text.x-ink.x,rc.y+(rc.h-ink.h)/2-ink.y,labelColor(skin_[isEnabled()?"text":"muted"]));
    tooltipText.restoreClip();g.restoreClip();return;
  }
  if(skinStyle=="menu-row") {
    paintMenuRow(*this,g,skin_,rc,isEnabled()&&(active||hasMouse()||isSelected()));
    const auto inset=menuRowInsets();
    gfx::Rect content(rc.x+inset.left(),rc.y+inset.top(),rc.w-inset.width(),rc.h-inset.height());
    if(iconSkin&&!icon.empty()){
      if(icon!="checkboxUnchecked"){
        const int size=icon=="check"?7:menuIconSize;
        iconSkin->draw(g,icon,menuIconBounds(content,content.x,size),true,isEnabled()?255:128);
      }
      content.x+=menuIconSize+uiGap;
      content.w=std::max(0,content.w-menuIconSize-uiGap);
    }
    const auto ink=font_.inkBounds(caption);
    tooltipText.draw(g,caption,content.x-ink.x,content.y+(content.h-ink.h)/2-ink.y,labelColor(skin_[isEnabled()?"text":"muted"]));
    return;
  }
  const bool live=bool(g.display());
  const int desiredOpacity=isEnabled()&&!isSelected()&&!active&&!hasMouse()?128:255;
  const int contentOpacity=ui_motion::controlOpacity(*this,"button-content-opacity",desiredOpacity,live);
  auto contentColor=[&](gfx::Color color){return ui_motion::controlColor(*this,"button-content-color",gfx::rgba(gfx::getr(color),gfx::getg(color),gfx::getb(color),gfx::geta(color)*desiredOpacity/255),live);};
  if(columnHeaderAction){
    const char* state=!isEnabled()?"disabled":isSelected()&&contentPointerInside_?"pressed":active?"selected":contentPointerInside_?"hover":"normal";
    ui_motion::stateMaterials(*this,g,"group-icon-material",state,ui_motion::Channel::Fast,[&](const auto& visual){if(!skin_.draw(g,std::string("icon_button.")+visual,rc))skin_.draw(g,"icon_button.normal",rc);});
    if(iconSkin)iconSkin->draw(g,icon+(isEnabled()?"":"-disabled"),{rc.x+2,rc.y+2+ui_motion::iconPressOffset(*this,isEnabled()&&isSelected(),live),11,11},true,contentOpacity);
    return;
  }
  if(iconGroupCount>0 && caption.empty()) {
    // Preserve each button's complete material. Layout overlaps the outermost
    // one-pixel edges so neighbours share exactly one outline.
    const char* state=!isEnabled()?"disabled":isSelected() && contentPointerInside_?"pressed":contentPointerInside_?"hover":"normal";
    tooltipText.saveClip();g.saveClip();clipTooltip(rc);
    ui_motion::stateMaterials(*this,g,"group-icon-material",state,ui_motion::Channel::Fast,[&](const auto& visual){if(!skin_.draw(g,std::string("icon_button.")+visual,rc))skin_.draw(g,"icon_button.normal",rc);});
    const bool large=toolRailIcon&&tool_icon_size::large();const int size=large?16:11;const auto name=icon+(isEnabled()?"":"-disabled");
    if(iconSkin)iconSkin->draw(g,large?tool_icon_size::effective(name):name,gfx::Rect(rc.x+(rc.w-size)/2,rc.y+(rc.h-size)/2,size,size),true,contentOpacity,large);
    // Large tool icons retain shortcut hints in tooltips only.

    tooltipText.restoreClip();g.restoreClip();return;
  }
  if(bareTabIcon){
    if(iconSkin){const auto it=iconSkin->assets.patches.find(icon);if(it!=iconSkin->assets.patches.end()){
      const auto& bitmap=*it->second.bitmap;const auto target=skin_[isEnabled()&&(contentPointerInside_||isSelected())?"text":"muted"];
      const auto ink=ui_motion::controlColor(*this,"tab-close-ink",target,live);
      const gfx::Rect glyph(rc.x+(rc.w-bitmap.width)/2,rc.y+(rc.h-bitmap.height)/2+1,bitmap.width,bitmap.height);
      if(auto surface=dynamic_cast<os::SkiaSurface*>(g.getInternalSurface())){auto& canvas=surface->canvas();const int saved=canvas.getSaveCount();SkPaint tint;tint.setColorFilter(SkColorFilters::Blend(SkColorSetARGB(gfx::geta(ink),gfx::getr(ink),gfx::getg(ink),gfx::getb(ink)),SkBlendMode::kSrcIn));canvas.saveLayer(nullptr,&tint);iconSkin->draw(g,icon,glyph,true,isEnabled()?255:106);canvas.restoreToCount(saved);}else iconSkin->draw(g,icon,glyph,true,isEnabled()?255:106);
    }}return;
  }
  if(tabAdd) {
    if(tabAdd)g.fillRect(skin_["panel"],rc);
    if(tabAdd)skin_.draw(g,"project_tab.inactive",rc);
    const auto tabHover=ui_motion::controlColor(*this,"tab-icon-hover",gfx::rgba(gfx::getr(skin_["border"]),gfx::getg(skin_["border"]),gfx::getb(skin_["border"]),isEnabled()&&(hasMouse()||isSelected())?255:0),live);g.fillRect(tabHover,gfx::Rect(rc.x+1,rc.y+1,rc.w-2,rc.h-2));
    if(iconSkin){const auto name=icon+(isEnabled()?"":"-disabled");const auto it=iconSkin->assets.patches.find(name);
      if(it!=iconSkin->assets.patches.end()){const auto& bitmap=*it->second.bitmap;iconSkin->draw(g,name,gfx::Rect(rc.x+(rc.w-bitmap.width)/2,rc.y+(rc.h-bitmap.height)/2+1,bitmap.width,bitmap.height).offset(0,tabAdd?ui_motion::iconPressOffset(*this,isEnabled()&&isSelected(),live):0),true,contentOpacity);}}
    return;
}
  if(labelOnly) {if(!transparentLabel)g.fillRect(skin_["panel"],rc);const auto ink=font_.inkBounds(caption);tooltipText.draw(g,caption,rc.x+(centerCaption?(rc.w-ink.w)/2:0)-ink.x,rc.y+(rc.h-ink.h)/2-ink.y,skin_[isEnabled()?"text":"muted"]);return;}
  if(bareIconNoBackground && iconSkin) {
    const auto name=icon+(isEnabled()?"":"-disabled");const auto it=iconSkin->assets.patches.find(name);const int iw=it==iconSkin->assets.patches.end()?11:it->second.bitmap->width,ih=it==iconSkin->assets.patches.end()?11:it->second.bitmap->height;
    iconSkin->draw(g,name,gfx::Rect(rc.x+(rc.w-iw)/2,rc.y+(rc.h-ih)/2,iw,ih),true,contentOpacity);return;
  }
  if(bareIconWithCaption && iconSkin) {
    g.fillRect(skin_["panel"],rc);
    drawCaptionIcon(g,*iconSkin,icon+(!isEnabled()?"-disabled":""),{rc.x,rc.y,11,rc.h},contentOpacity);
    const auto ink=font_.inkBounds(caption);
    tooltipText.draw(g,caption,rc.x+11+uiGap-ink.x,rc.y+(rc.h-ink.h)/2-ink.y,labelColor(skin_[isEnabled()?"text":"muted"]));
    return;
  }
  if(colorRole || recentColorSwatch) {
    // legacy filled-color-trigger: checker -> real RGBA -> translucent material.
    // Do not flatten the skin onto a solid panel or replace alpha with a mask.
    auto asColor=[](std::uint32_t rgba) {return gfx::rgba(rgba&255,(rgba>>8)&255,(rgba>>16)&255,rgba>>24);};
    auto checker=[&](const char* token,std::uint32_t fallback) {
      const auto it=skin_.assets.colors.find(token);return asColor(it==skin_.assets.colors.end()?fallback:it->second);
    };
    // Legacy styles.css uses #808080 / #C0C0C0 for color-value transparency.
    const auto light=checker("roleCheckerLight",0xffc0c0c0),dark=checker("roleCheckerDark",0xff808080);
    const int cell=recentColorSwatch?4:std::max(1,(rc.h-2)/2);
    auto colorBounds=rc;if(!recentColorSwatch)colorBounds.shrink(1);
    for(int y=colorBounds.y;y<colorBounds.y2();y+=cell) for(int x=colorBounds.x;x<colorBounds.x2();x+=cell)
      g.fillRect(((x-colorBounds.x)/cell+(y-colorBounds.y)/cell)%2?light:dark,gfx::Rect(x,y,std::min(cell,colorBounds.x2()-x),std::min(cell,colorBounds.y2()-y)));
    g.fillRect(asColor(swatch),colorBounds);
    if(recentColorSwatch) {
      // Fill integer-aligned strips inside the 12x12 bounds. Skia's centered
      // stroke shifts edges under the native 2x transform.
      const auto black=gfx::rgba(0,0,0);
      g.fillRect(black,gfx::Rect(rc.x,rc.y,rc.w,1));
      g.fillRect(black,gfx::Rect(rc.x,rc.y2()-1,rc.w,1));
      if(!(swatchOpenEdges&1))g.fillRect(black,gfx::Rect(rc.x,rc.y,1,rc.h));
      if(!(swatchOpenEdges&2))g.fillRect(black,gfx::Rect(rc.x2()-1,rc.y,1,rc.h));return;
    }
    const char* state=!isEnabled()?"disabled":isSelected()?"pressed":active?"selected":hasMouse()?"hover":hasFocus()?"focus":"normal";
    const auto slot=std::string("role_button.")+state;
    auto material=skin_.assets.patches.find(slot);
    if(material==skin_.assets.patches.end()) material=skin_.assets.patches.find("role_button.normal");
    gfx::Rect content(rc.x+2,rc.y+2,std::max(0,rc.w-4),std::max(0,rc.h-5));
    if(material!=skin_.assets.patches.end()) {
      ui_motion::stateMaterials(*this,g,"role-frame",state,ui_motion::Channel::Fast,[&](const auto& visual){if(!skin_.draw(g,std::string("role_button.")+visual,rc))skin_.draw(g,"role_button.normal",rc);});
      const auto& patch=material->second;
      content=gfx::Rect(rc.x+patch.left,rc.y+patch.top,std::max(0,rc.w-patch.left-patch.right),std::max(0,rc.h-patch.top-patch.bottom));
    }
    if(getProperty("moonsprite.color-swatch-only")){if(iconSkin&&!icon.empty())iconSkin->draw(g,icon,{rc.x+(rc.w-11)/2,rc.y+(rc.h-11)/2,11,11},true);return;}
    const auto text=getProperty("moonsprite.color-role-caption")?caption:displayColorRoleHex(swatch)+(colorRoleLabel.empty()?std::u32string{}:U" "+colorRoleLabel);const auto ink=font_.inkBounds(text);
    tooltipText.saveClip();g.saveClip();clipTooltip(content);
    tooltipText.draw(g,text,content.x+(content.w-ink.w)/2-ink.x,content.y+(content.h-ink.h)/2-ink.y,asColor(colorRoleTextColor(swatch)));
    tooltipText.restoreClip();g.restoreClip();return;
  }
  if(paletteCell) {
    const auto selectionBounds=rc;
    if(active && !paletteSharedSelection) {g.fillRect(gfx::rgba(0,0,0),rc);rc.shrink(2);}
    // Connected cells overlap their one-base-pixel black borders.
    for(int y=rc.y;y<rc.y2();y+=4) for(int x=rc.x;x<rc.x2();x+=4)
      g.fillRect(skin_[((x-rc.x)/4+(y-rc.y)/4)%2?"checkerA":"checkerB"],gfx::Rect(x,y,std::min(4,rc.x2()-x),std::min(4,rc.y2()-y)));
    g.fillRect(gfx::rgba(swatch&255,(swatch>>8)&255,(swatch>>16)&255,swatch>>24),rc);
    const auto black=gfx::rgba(0,0,0);
    g.fillRect(black,gfx::Rect(rc.x,rc.y,rc.w,1));
    g.fillRect(black,gfx::Rect(rc.x,rc.y2()-1,rc.w,1));
    g.fillRect(black,gfx::Rect(rc.x,rc.y,1,rc.h));
    g.fillRect(black,gfx::Rect(rc.x2()-1,rc.y,1,rc.h));
    const auto tone=colorRoleTextColor(swatch)==0xffffffff?"white":"black";
    const char* sizes[]{"small","medium","large"};const int markerSize=std::clamp(paletteMarkerSize,0,2);
    auto marker=[&](const char* role,bool foreground) {
      const auto slot=std::string("role-marker.")+role+"."+sizes[markerSize]+"."+tone;
      const auto found=skin_.assets.patches.find(slot);if(found==skin_.assets.patches.end()) return;
      const auto& bitmap=*found->second.bitmap;
      const int x=foreground?rc.x+1:rc.x2()-1-bitmap.width,y=foreground?rc.y+1:rc.y2()-1-bitmap.height;
      tooltipText.saveClip();g.saveClip();clipTooltip(gfx::Rect(rc.x+1,rc.y+1,rc.w-2,rc.h-2));
      skin_.draw(g,slot,gfx::Rect(x,y,bitmap.width,bitmap.height),true);tooltipText.restoreClip();g.restoreClip();
    };
    if(foregroundMarker) marker("foreground",true);
    if(backgroundMarker) marker("background",false);
    // Legacy name overlay is pointer-transparent, centered, single-line and clipped.
    // Native user specification fixes Fusion Pixel10px; no CSS blur text shadow.
    if(!paletteDisplayName.empty()){auto content=rc;content.shrink(1);if(!content.isEmpty()){const auto ink=font_.inkBounds(paletteDisplayName);const auto color=paletteNameTextColor(swatch);tooltipText.saveClip();g.saveClip();clipTooltip(content);tooltipText.draw(g,paletteDisplayName,content.x+(content.w-ink.w)/2-ink.x,content.y+(content.h-ink.h)/2-ink.y,gfx::rgba(color&255,(color>>8)&255,(color>>16)&255));tooltipText.restoreClip();g.restoreClip();}}
    if(active && !paletteSharedSelection) skin_.drawSelection(g,selectionBounds,paletteSelectionHover?paletteSelectionHover():hasMouse());
    return;
  }
  if(tab) {
    // Both states share the bottom and caption baseline. Inactive tabs sit
    // below the panel frame in paint order, with a two-pixel lower top edge.
    // A label can repaint alone on mouse enter/leave, without repainting the
    // opaque sibling above it. Clip the shared rim in that path as well.
    tooltipText.saveClip();g.saveClip();if(!active)clipTooltip(gfx::Rect(rc.x,rc.y,rc.w,rc.h-3));
    g.fillRect(skin_["panel"],rc);
    auto material=rc;if(!active){material.y+=2;material.h-=2;}
    if(!(active?skin_.drawPanelTab(g,rc,firstTab):skin_.draw(g,"panel_tab_inactive",material))) {
      g.drawRect(skin_["border"],rc);
    }
    tooltipText.draw(g,caption,rc.x+(rc.w-font_.measure(caption))/2,rc.y+4,labelColor(skin_[isEnabled()?"text":"muted"]));
    tooltipText.restoreClip();g.restoreClip();
    return;
  }
  const bool selected=active || isSelected();
  const auto state=!isEnabled()?"disabled":isSelected()?"pressed":active?"selected":hasMouse()?"hover":hasFocus()?"focus":"normal";
  const bool iconOnly=!icon.empty() && caption.empty();
  const auto family=!skinStyle.empty()?skinStyle:iconOnly && skin_.assets.patches.count("icon_button.normal")?std::string("icon_button"):
    (!caption.empty() && icon.empty() && skin_.assets.patches.count("text_button.normal")?"text_button":"button");
  const auto slot=family+"."+state;
  const auto iconArea=iconContentBounds(state);


  if(skin_.assets.patches.count(slot) || skin_.assets.patches.count(family+".normal")) {
    ui_motion::stateMaterials(*this,g,"button-material:"+family,state,ui_motion::Channel::Fast,[&](const auto& visual){if(!skin_.draw(g,family+"."+visual,rc))skin_.draw(g,family+".normal",rc);});
  } else {
    g.fillRect(ui_motion::controlColor(*this,"button-fallback-background",skin_[selected?"accent":"button"],live),rc);
    g.drawRect(ui_motion::controlColor(*this,"button-fallback-border",skin_[hasFocus()||hasMouse()?"accent":"border"],live),rc);
  }
  const auto actionOffset=ui_motion::actionContentOffset(*this,isEnabled()&&isSelected(),live);
  const int pressOffset=actionOffset?*actionOffset:!icon.empty()?ui_motion::iconPressOffset(*this,isEnabled()&&isSelected(),live):0;
  if(iconWithCaption && iconSkin) {
    const auto ink=font_.inkBounds(caption);
    constexpr int iconWidth=11;
    const int start=centerCaption?rc.x+std::max(UiSpacing::related,(rc.w-iconWidth-uiGap-ink.w)/2):rc.x+3+uiGap;
    drawCaptionIcon(g,*iconSkin,icon+(!isEnabled()?"-disabled":""),{start,rc.y+pressOffset,iconWidth,rc.h},contentOpacity);
    tooltipText.draw(g,caption,start+iconWidth+uiGap-ink.x,rc.y+(rc.h-ink.h)/2-ink.y+actionOffset.value_or(0),labelColor(skin_[isEnabled()?"text":"muted"]));return;
  }
  if(swatch) g.fillRect(gfx::rgba(swatch&255,(swatch>>8)&255,(swatch>>16)&255),gfx::Rect(rc.x+3,rc.y+3,rc.w-6,rc.h-6));
  else if(icon.empty() || !(iconSkin?*iconSkin:skin_).draw(g,icon+((iconSkin && (!isEnabled() || mutedIcon))?"-disabled":""),gfx::Rect(iconOnly?iconArea:rc).offset(0,pressOffset),true,contentOpacity)) {
    auto style=skin_.assets.text.find(slot);
    if(style==skin_.assets.text.end()) style=skin_.assets.text.find(family+".normal");
    const int dx=style==skin_.assets.text.end()?0:style->second.x,dy=style==skin_.assets.text.end()?0:style->second.y;
    const auto color=skin_[isEnabled()?"text":"muted"];
    tooltipText.draw(g,caption,rc.x+(rc.w-font_.measure(caption))/2+dx,rc.y+(rc.h-10)/2+dy+actionOffset.value_or(0),labelColor(color));
  }
}
PixelDropdown::PixelDropdown(const PixelFont& font,const Skin& skin)
  :PixelButton(font,skin,U"",[this]{showOptions();}),dropdownFont_(font),dropdownSkin_(skin) {setTransparent(true);}
void PixelDropdown::onResize(ui::ResizeEvent& ev) {
  auto rect=ev.bounds();rect.h=(compactToolControl?15:textControlHeight)*uiScale;
  setBoundsQuietly(rect);
}
void PixelDropdown::setOptions(std::vector<std::u32string> options) {
  options_=std::move(options);setSelectedIndex(options_.empty()?-1:std::max(0,std::min(selectedIndex_,int(options_.size())-1)));
}
void PixelDropdown::setSelectedIndex(int index,bool notify) {
  if(notify && optionEnabled && !optionEnabled(index))return;
  const int next=options_.empty()?-1:std::clamp(index,0,int(options_.size())-1);
  const bool different=next!=selectedIndex_;selectedIndex_=next;
  const auto text=next<0?U"":options_[next];const bool textChanged=caption!=text;caption=text;if(different || textChanged)invalidate();
  if((different || notifyOnReselect) && notify && changed)changed(next);
}
namespace {
class PixelPreviewMenuItem final:public PixelMenuItem {
 const PixelFont& font_;const Skin& skin_;std::u32string label_;
 std::shared_ptr<DropdownPixelPreviews> previews_;int index_;
public:
 PixelPreviewMenuItem(const PixelFont& font,const Skin& skin,std::u32string label,std::shared_ptr<DropdownPixelPreviews> previews,int index):PixelMenuItem(font,skin,label),font_(font),skin_(skin),label_(std::move(label)),previews_(std::move(previews)),index_(index){}
 void onSizeHint(ui::SizeHintEvent& event)override{event.setSizeHint((std::max(previews_->width,font_.measure(label_))+16)*uiScale,(previews_->height+18)*uiScale);}
 void onPaint(ui::PaintEvent& event)override{
  auto& g=*event.graphics();UiPaintScale scale(g);const auto r=uiLogical(clientBounds());g.fillRect(skin_["background"],r);skin_.draw(g,"menu_item",r);if(isHighlighted()&&isEnabled()){if(!skin_.draw(g,"menu_item_hover",r))g.fillRect(skin_["panel"],r);}
  font_.draw(g,label_,r.x+8,r.y+2,skin_[isEnabled()?"text":"muted"]);
  const auto& pixels=previews_->rows.at(index_);for(int y=0;y<previews_->height;++y)for(int x=0;x<previews_->width;++x)g.fillRect(pixels[std::size_t(y)*previews_->width+x],{r.x+8+x,r.y+14+y,1,1});
 }
};
}
namespace {
class DropdownContentRow final:public PixelButton {
 std::shared_ptr<DropdownOptionContent> content_;int index_;const Skin& skin_;
public:
 DropdownContentRow(const PixelFont& font,const Skin& skin,std::u32string label,std::function<void()> choose,std::shared_ptr<DropdownOptionContent> content,int index):PixelButton(font,skin,std::move(label),std::move(choose)),content_(std::move(content)),index_(index),skin_(skin){}
 void onPaint(ui::PaintEvent& event)override{
  auto label=caption;if(content_)caption.clear();PixelButton::onPaint(event);caption=std::move(label);
  if(content_&&content_->paint){auto& g=*event.graphics();PhysicalViewportClip clip(g,paletteViewport?std::optional<gfx::Rect>(paletteViewport().offset(-bounds().origin())):std::nullopt);UiPaintScale scale(g);const auto r=uiLogical(clientBounds());g.saveClip();g.clipRect({r.x+4,r.y,std::max(0,r.w-8),r.h});content_->paint(g,r,index_,skin_[isEnabled()?"text":"muted"]);g.restoreClip();}
 }
};
class BoundedDropdown final:public PixelPopupWindow {
 struct Row {ui::Widget* widget;int height;PixelButton* button=nullptr;};
 const Skin& skin_;
 std::vector<Row> rows_;
 PixelScrollBar* bar_;
 int scroll_=0,totalHeight_=0;
 void addRow(ui::Widget* widget,int height,PixelButton* button=nullptr){
  addChild(widget);rows_.push_back({widget,height,button});totalHeight_+=height;
 }
 gfx::Rect viewport()const{
  const auto r=bounds();
  return {r.x+2*uiScale,r.y+2*uiScale,r.w-4*uiScale,r.h-4*uiScale};
 }
 void layout(){
  const auto r=bounds(),clip=viewport();
  const int total=totalHeight_*uiScale;
  scroll_=std::clamp(scroll_,0,std::max(0,total-clip.h));
  const bool overflow=total>clip.h;
  bar_->setVisible(overflow);
  bar_->setBounds({r.x2()-9*uiScale,clip.y,7*uiScale,clip.h});
  bar_->configure(total,clip.h,scroll_);
  int y=clip.y-scroll_;
  for(const auto& row:rows_){
   const gfx::Rect bounds(clip.x,y,r.w-(overflow?12:4)*uiScale,row.height*uiScale);
   row.widget->setBounds(bounds);
   // Separators are only three pixels high; keep their paint inside the frame.
   row.widget->setVisible(row.button?bounds.intersects(clip):clip.contains(bounds));
   y+=bounds.h;
  }
  invalidate();
 }
public:
 BoundedDropdown(const PixelFont& f,const Skin& s,const std::vector<std::u32string>& options,int selected,bool compact,std::function<bool(int)> enabled,std::function<void(int)> choose,std::shared_ptr<DropdownOptionContent> content,const std::vector<std::string>& tooltips,const std::map<int,std::u32string>& groups)
  :PixelPopupWindow(s,"menu_frame","",ClickBehavior::CloseOnClickInOtherWindow,EnterBehavior::DoNothingOnEnter),skin_(s){
  setProperty(std::make_shared<ui::Property>("moonsprite.block-canvas-cursor"));
  setProperty(std::make_shared<ui::Property>("moonsprite.popup.anchored-menu"));
  setMoveable(false);setAutoRemap(false);setWantFocus(true);
  auto* tips=new ui::TooltipManager;addChild(tips);
  const int height=compact?15:20;
  for(int i=0;i<int(options.size());++i){
   if(const auto group=groups.find(i);group!=groups.end()){
    if(i)addRow(new PixelMenuSeparator(s),3);
    auto* heading=new PixelButton(f,s,group->second,[]{});
    heading->skinStyle="menu-row";heading->setEnabled(false);
    heading->paletteViewport=[this]{return viewport();};
    addRow(heading,height,heading);
   }
   auto* button=new DropdownContentRow(f,s,options[i],[this,choose,i]{choose(i);closeWindow(nullptr);},content,i);
   button->skinStyle="menu-row";button->compactToolControl=compact;button->active=i==selected;
   button->setEnabled(!enabled||enabled(i));button->paletteViewport=[this]{return viewport();};
   addRow(button,height,button);
   if(i<int(tooltips.size())&&!tooltips[i].empty())tips->addTooltipFor(button,tooltips[i]);
  }
  bar_=new PixelScrollBar(s,true);addChild(bar_);bar_->changed=[this](int n){scroll_=n;layout();};
 }
 int contentHeight()const{return totalHeight_;}
 void onResize(ui::ResizeEvent& e)override{setBoundsQuietly(e.bounds());layout();}
 void onPaint(ui::PaintEvent& e)override{auto& g=*e.graphics();UiPaintScale scale(g);const auto r=uiLogical(clientBounds());if(!skin_.draw(g,"menu_popup",r))g.drawRect(skin_["border"],r);}
 bool onProcessMessage(ui::Message* m)override{if(m->type()==ui::kMouseWheelMessage){scroll_+=static_cast<ui::MouseMessage*>(m)->wheelDelta().y*40*uiScale;layout();return true;}if(m->type()==ui::kKeyDownMessage&&static_cast<ui::KeyMessage*>(m)->scancode()==ui::kKeyEsc){closeWindow(nullptr);return true;}return PixelPopupWindow::onProcessMessage(m);}
};
}
void PixelDropdown::showOptions() {
  if(!isEnabled() || open_)return;
  if(prepareOptions)prepareOptions();
  if(options_.empty())return;
  if(!getProperty(DropdownPixelPreviews::key)){
    BoundedDropdown popup(dropdownFont_,dropdownSkin_,options_,selectedIndex_,compactToolControl,optionEnabled,[this](int i){setSelectedIndex(i,true);},std::dynamic_pointer_cast<DropdownOptionContent>(getProperty(DropdownOptionContent::key)),optionTooltips,optionGroups);popup.setDisplay(display(),false);
    const auto screen=display()->bounds();const int height=std::min({164*uiScale,(popup.contentHeight()+4)*uiScale,std::max(24*uiScale,screen.y2()-bounds().y2()-2*uiScale)});
    popup.setBounds({std::clamp(bounds().x,screen.x,std::max(screen.x,screen.x2()-bounds().w)),bounds().y2()+2*uiScale,bounds().w,height});
    open_=true;if(popupStateChanged)popupStateChanged(true);popup.openWindowInForeground();open_=false;if(popupStateChanged)popupStateChanged(false);requestFocus();invalidate();return;
  }
  PixelMenu menu(dropdownSkin_);
  auto previews=std::dynamic_pointer_cast<DropdownPixelPreviews>(getProperty(DropdownPixelPreviews::key));
  if(previews&&(previews->width<1||previews->height<1||previews->rows.size()!=options_.size()||std::any_of(previews->rows.begin(),previews->rows.end(),[&](const auto& row){return row.size()!=std::size_t(previews->width)*previews->height;})))throw std::runtime_error("Invalid dropdown pixel preview dimensions");
  ui::TooltipManager tips;
  for(int i=0;i<int(options_.size());++i){
    if(auto group=optionGroups.find(i);group!=optionGroups.end()){if(i)menu.addChild(new PixelMenuSeparator(dropdownSkin_));auto heading=new PixelMenuItem(dropdownFont_,dropdownSkin_,group->second);heading->setEnabled(false);menu.addChild(heading);}
    if(previews&&std::find(previews->separators.begin(),previews->separators.end(),i)!=previews->separators.end())menu.addChild(new PixelMenuSeparator(dropdownSkin_));
    auto item=previews?static_cast<PixelMenuItem*>(new PixelPreviewMenuItem(dropdownFont_,dropdownSkin_,options_[i],previews,i)):new PixelMenuItem(dropdownFont_,dropdownSkin_,options_[i]);
    item->menuMarks=menuMarks;if(markSelectedOption)item->checked=[this,i]{return i==selectedIndex_;};if(i<int(optionTooltips.size())&&!optionTooltips[i].empty())tips.addTooltipFor(item,optionTooltips[i]);
    item->setEnabled(!optionEnabled || optionEnabled(i));item->Click.connect([this,i]{setSelectedIndex(i,true);});menu.addChild(item);
  }
  menu.setMinSize(gfx::Size(bounds().w,0));
  open_=true;invalidate();if(popupStateChanged)popupStateChanged(true);
  ui::Timer previewReady(30,this);if(previews&&previews->opened){previewReady.Tick.connect([&]{previewReady.stop();previews->opened(menu);});previewReady.start();}
  try{menu.showPopup({bounds().x,bounds().y2()+2*uiScale},display());previewReady.stop();}
  catch(...){open_=false;invalidate();if(popupStateChanged)popupStateChanged(false);throw;}
  open_=false;if(popupStateChanged)popupStateChanged(false);requestFocus();invalidate();
}
bool PixelDropdown::onProcessMessage(ui::Message* msg) {
  if(paletteViewport && !hasCapture() && msg->type()==ui::kMouseDownMessage && !paletteViewport().contains(static_cast<ui::MouseMessage*>(msg)->position()))return false;
  if(isEnabled() && msg->type()==ui::kKeyDownMessage){
    if(prepareOptions)prepareOptions();
    const auto key=static_cast<ui::KeyMessage*>(msg)->scancode();
    if(key==ui::kKeyDown || key==ui::kKeyUp){if(!options_.empty())setSelectedIndex((std::max(0,selectedIndex_)+(key==ui::kKeyDown?1:int(options_.size())-1))%int(options_.size()),true);return true;}
  }
  return PixelButton::onProcessMessage(msg);
}
void PixelDropdown::onPaint(ui::PaintEvent& ev) {
  CompactUiTextScope compact(compactToolControl);
  PreferenceSearchPaint searchPaint(*ev.graphics(),*this);
  auto& g=*ev.graphics();PhysicalViewportClip viewportClip(g,paletteViewport?std::optional<gfx::Rect>(paletteViewport().offset(-bounds().origin())):std::nullopt);UiPaintScale scale(g);const auto r=uiLogical(clientBounds());
  if(!isTransparent()&&getProperty("moonsprite.dialog-control-background"))g.fillRect(dropdownSkin_["background"],r);
  tooltips::PaintedText tooltipText(*this,dropdownFont_,r);
  auto clipTooltip=[&](gfx::Rect clip){tooltipText.clipRect(clip);g.clipRect(clip);};
  constexpr int arrowWidth=5,arrowHeight=3;
  const auto physicalText=fieldTextBounds(clientBounds(),(arrowWidth+UiSpacing::related)*uiScale,compactToolControl);
  const auto text=uiLogical(physicalText);
  ui_motion::stateMaterials(*this,g,"dropdown-frame",isEnabled()&&contentPointerInside()?"hover":"normal",ui_motion::Channel::Fast,[&](const auto& visual){drawInputFrame(g,dropdownSkin_,uiPhysical(r),visual=="hover");});
  const int arrowX=clientBounds().x2()-fieldHorizontalInset(compactToolControl)-arrowWidth*uiScale;
  g.save();
  translateFieldPaint(g,arrowX%uiScale);
  dropdownSkin_.draw(g,"dropdown.arrow",{arrowX/uiScale,r.y+(r.h-arrowHeight)/2,arrowWidth,arrowHeight},true,isEnabled()?255:115);
  g.restore();
  tooltipText.saveClip();g.save();
  translateFieldPaint(g,physicalText.x%uiScale);
  clipTooltip(text);
  tooltipText.draw(g,caption,fieldTextOrigin(dropdownFont_,text.x,caption),text.y,dropdownSkin_[isEnabled()?"text":"muted"]);
  tooltipText.restoreClip();g.restore();
}

namespace {
class ProgressMotion final:public ui::Property,public std::enable_shared_from_this<ProgressMotion> {
 ui::Widget& owner_;ui::Timer timer_;std::array<os::SurfaceRef,8> frames_{};ui_motion::Time started_=ui_motion::Clock::now();
 std::function<bool()> active_;gfx::Rect damage_;bool mounted_=false,enabled_=ui_motion::level!=ui_motion::Level::Off;
public:
 static constexpr const char* key="moonsprite.progress-mask-motion";
 explicit ProgressMotion(ui::Widget& owner):ui::Property(key),owner_(owner),timer_(80,&owner){timer_.Tick.connect([this]{if(!active_||!active_()||!owner_.isVisible()){stop();return;}gfx::Region visible;owner_.getDrawableRegion(visible,ui::Widget::kCutTopWindowsAndUseChildArea);visible&=gfx::Region(damage_);if(visible.isEmpty()){timer_.stop();return;}owner_.invalidateRect(damage_);});}
 ~ProgressMotion(){timer_.stop();}
 static auto find(ui::Widget& owner){return std::dynamic_pointer_cast<ProgressMotion>(owner.getProperty(key));}
 static auto get(ui::Widget& owner){auto state=find(owner);if(!state){state=std::make_shared<ProgressMotion>(owner);owner.setProperty(state);const auto weak=std::weak_ptr<ProgressMotion>(state);ui_motion::WidgetState::get(owner)->policyUpdates[key]=[weak]{if(auto live=weak.lock())live->policy();};}return state;}
 static int frame(double milliseconds){return int(std::floor(std::max(0.,milliseconds)/80.))%8;}
 void stop(){mounted_=false;timer_.stop();}
 void policy(){const bool enabled=ui_motion::level!=ui_motion::Level::Off;if(enabled&&!enabled_)started_=ui_motion::Clock::now();enabled_=enabled;if(!enabled_)timer_.stop();else if(mounted_&&active_&&active_()&&owner_.isVisible())timer_.start();owner_.invalidateRect(damage_);}
 void sync(gfx::Rect damage,std::function<bool()> active){damage_=damage;active_=std::move(active);if(!active_()){stop();return;}if(!mounted_){mounted_=true;started_=ui_motion::Clock::now();}if(enabled_)timer_.start();else timer_.stop();}
 bool running()const{return timer_.isRunning();}
 int current()const{return enabled_?frame(std::chrono::duration<double,std::milli>(ui_motion::Clock::now()-started_).count()):0;}
 os::SurfaceRef image(int frame){auto& result=frames_.at(frame);if(!result){result=os::instance()->makeRgbaSurface(22,22);result->clear();os::SurfaceLock lock(result.get());for(int y=0;y<22;++y)for(int x=0;x<22;++x)result->putPixel(gfx::rgba(255,255,255,progress_motion::maskAlpha[y*176+frame*22+x]),x,y);}return result;}
};
void paintProgressFrame(ui::Graphics& g,const Skin& skin,gfx::Rect rect,const os::SurfaceRef& image){os::Paint paint;paint.blendMode(os::BlendMode::SrcOver);paint.skPaint().setColorFilter(SkColorFilters::Blend(SkColorSetARGB(gfx::geta(skin["muted"]),gfx::getr(skin["muted"]),gfx::getg(skin["muted"]),gfx::getb(skin["muted"])),SkBlendMode::kSrcIn));g.drawSurface(image.get(),{0,0,22,22},rect,os::Sampling(),&paint);}
}
void drawProgressGlyph(ui::Widget& owner,ui::Graphics& g,const Skin& skin,gfx::Rect rect,std::function<bool()> active){
 if(!active()){if(auto state=ProgressMotion::find(owner))state->stop();return;}
 const auto state=ProgressMotion::get(owner);if(g.display())state->sync(uiPhysical(rect).offset(owner.bounds().origin()),std::move(active));paintProgressFrame(g,skin,rect,state->image(g.display()?state->current():0));
}
namespace {
class FileProgressFeedback final:public ui::Property {
 ui::Widget& owner_;ui::Timer timer_;std::function<void()> hidden_;bool saving_;bool enabled_=ui_motion::level!=ui_motion::Level::Off;ui_motion::Time began_{},animationBegan_{},completed_{};
public:
 enum class Phase{Hidden,Running,Complete};Phase phase=Phase::Hidden;gfx::Rect bounds;
 static const char* key(bool saving){return saving?"moonsprite.save-feedback":"moonsprite.open-track";}
 explicit FileProgressFeedback(ui::Widget& owner,bool saving):ui::Property(key(saving)),owner_(owner),timer_(16,&owner),saving_(saving){timer_.Tick.connect([this]{tick();});}
 static auto find(ui::Widget& owner,bool saving=true){return std::dynamic_pointer_cast<FileProgressFeedback>(owner.getProperty(key(saving)));}
 static auto get(ui::Widget& owner,bool saving){auto state=find(owner,saving);if(!state){state=std::make_shared<FileProgressFeedback>(owner,saving);owner.setProperty(state);const auto weak=std::weak_ptr<FileProgressFeedback>(state);ui_motion::WidgetState::get(owner)->policyUpdates[key(saving)]=[weak]{if(auto live=weak.lock())live->policy();};}return state;}
 void policy(){const bool enabled=ui_motion::level!=ui_motion::Level::Off;if(enabled&&!enabled_)animationBegan_=ui_motion::Clock::now();enabled_=enabled;if(phase==Phase::Running){if(enabled_)timer_.start();else timer_.stop();}invalidate();}
 static double ease(double x){x=std::clamp(x,0.,1.);auto bezier=[](double t,double a,double b){const double u=1-t;return 3*u*u*t*a+3*u*t*t*b+t*t*t;};double lo=0,hi=1;for(int n=0;n<24;++n){const double t=(lo+hi)*.5;if(bezier(t,.12,.18)<x)lo=t;else hi=t;}return bezier((lo+hi)*.5,.72,1);}
 static double amount(double ms,bool off=false,bool complete=false){if(complete)return 1;if(off)return .08;const double t=std::clamp(ms/900.,0.,1.);return t<.55?.08+.60*ease(t/.55):.68+.24*ease((t-.55)/.45);}
 void invalidate(){owner_.invalidateRect(uiPhysical(bounds).offset(owner_.bounds().origin()));}
 void begin(gfx::Rect area,std::function<void()> hidden={},ui_motion::Time now=ui_motion::Clock::now()){bounds=area;hidden_=std::move(hidden);began_=animationBegan_=now;phase=Phase::Running;if(ui_motion::level!=ui_motion::Level::Off)timer_.start();else timer_.stop();invalidate();}
 void dismiss(){if(phase==Phase::Hidden)return;phase=Phase::Hidden;timer_.stop();invalidate();}
 void finish(bool success,ui_motion::Time now=ui_motion::Clock::now()){if(phase==Phase::Hidden)return;if(!success){dismiss();return;}phase=Phase::Complete;completed_=now;timer_.start();invalidate();}
 bool shouldHide(ui_motion::Time now)const{return phase==Phase::Complete&&now-began_>=std::chrono::milliseconds(100)&&now-completed_>=std::chrono::milliseconds(16);}
 void tick(){const auto now=ui_motion::Clock::now();if(!owner_.isVisible()){dismiss();return;}if(phase==Phase::Hidden){timer_.stop();return;}if(shouldHide(now)){dismiss();if(hidden_)hidden_();return;}invalidate();if(phase==Phase::Running&&(ui_motion::level==ui_motion::Level::Off||now-animationBegan_>=std::chrono::milliseconds(900)))timer_.stop();}
 double value()const{return amount(std::chrono::duration<double,std::milli>(ui_motion::Clock::now()-animationBegan_).count(),ui_motion::level==ui_motion::Level::Off,phase==Phase::Complete);}
 bool running()const{return timer_.isRunning();}
};
}
void beginNativeSaveFeedback(ui::Widget& owner,gfx::Rect bounds,std::function<void()> hidden){FileProgressFeedback::get(owner,true)->begin(bounds,std::move(hidden));}
void finishNativeSaveFeedback(ui::Widget& owner,bool success){if(auto state=FileProgressFeedback::find(owner))state->finish(success);}
void dismissNativeSaveFeedback(ui::Widget& owner){if(auto state=FileProgressFeedback::find(owner))state->dismiss();}
bool nativeSaveFeedbackComplete(ui::Widget& owner){auto state=FileProgressFeedback::find(owner);return state&&state->phase==FileProgressFeedback::Phase::Complete;}
gfx::Rect nativeSaveFeedbackBounds(ui::Widget& owner){auto state=FileProgressFeedback::find(owner);return state?state->bounds:gfx::Rect{};}
void drawNativeProgressTrack(ui::Widget& owner,ui::Graphics& g,const Skin& skin,gfx::Rect rect,bool saving,bool complete){auto state=FileProgressFeedback::get(owner,saving);if(!saving&&state->phase==FileProgressFeedback::Phase::Hidden&&g.display())state->begin(rect);if(!saving)state->bounds=rect;const double amount=complete?1:!g.display()&&state->phase==FileProgressFeedback::Phase::Hidden?.08:state->value();g.fillRect(skin["panel"],rect);auto content=rect;if(!content.isEmpty()){content.w=int(std::floor(content.w*amount+.5));auto color=skin["muted"];if(complete)color=skin["text"];g.fillRect(color,content);}}
void verifyProgressGlyph(ui::Widget& owner,const Skin& skin){
 auto require=[](bool ok,const char* why){if(!ok)throw std::runtime_error(why);};
 require(std::abs(FileProgressFeedback::amount(0)-.08)<1e-6&&std::abs(FileProgressFeedback::amount(495)-.68)<1e-6&&std::abs(FileProgressFeedback::amount(900)-.92)<1e-6,"Actual shared900ms simulated track keyframes");require(FileProgressFeedback::amount(800,true)==.08&&FileProgressFeedback::amount(0,true,true)==1,"Off retains base track while complete is full");
 {FileProgressFeedback sample(owner,true);const auto start=ui_motion::Clock::now();sample.begin({}, {},start);sample.finish(true,start+std::chrono::milliseconds(20));require(!sample.shouldHide(start+std::chrono::milliseconds(99))&&sample.shouldHide(start+std::chrono::milliseconds(100)),"Save minimum100ms visibility");sample.begin({}, {},start);sample.finish(true,start+std::chrono::milliseconds(200));require(!sample.shouldHide(start+std::chrono::milliseconds(215))&&sample.shouldHide(start+std::chrono::milliseconds(216)),"Completed save hides on next frame");sample.begin({}, {},start);sample.dismiss();sample.finish(true,start);require(sample.phase==FileProgressFeedback::Phase::Hidden,"Dismissed save must not reappear on completion");sample.begin({}, {},start);sample.finish(false,start);require(sample.phase==FileProgressFeedback::Phase::Hidden&&!sample.running(),"Failed save hides feedback");}
 auto state=ProgressMotion::get(owner);const auto prior=ui_motion::level;struct Restore{std::shared_ptr<ProgressMotion> state;ui_motion::Level prior;~Restore(){state->stop();ui_motion::configure(prior);}}restore{state,prior};
 for(int frame=0;frame<8;++frame){require(ProgressMotion::frame(frame*80)==frame&&ProgressMotion::frame(frame*80+79.999)==frame,"Progress mask must retain80ms frame holds");auto image=state->image(frame);os::SurfaceLock lock(image.get());for(int y=0;y<22;++y)for(int x=0;x<22;++x)require(gfx::geta(image->getPixel(x,y))==progress_motion::maskAlpha[y*176+frame*22+x],"Progress mask must preserve original SVG alpha");}
 require(ProgressMotion::frame(640)==0&&ProgressMotion::frame(1279.999)==7,"Progress mask must loop640ms");
 ui_motion::configure(ui_motion::Level::Full);state->sync(owner.bounds(),[]{return true;});require(state->running(),"Active progress must animate");ui_motion::configure(ui_motion::Level::Off);require(!state->running()&&state->current()==0,"Off must stop progress Timer and retain first frame");ui_motion::configure(ui_motion::Level::Full);require(state->running(),"Progress must resume afterOff");state->sync(owner.bounds(),[]{return false;});require(!state->running(),"Completed progress must release Timer");
}

}
