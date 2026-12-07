#include "quick_command_bar.h"
#include "quick_command_metadata.h"
#include "quick_command_tooltip.h"
#include "quick_command_composite.h"
#include "ui/message.h"
#include "ui/resize_event.h"
#include "ui_scale.h"
#include "native_ui_motion_layers.h"
#include "native_control_motion.h"
#include "native_app_luminance.h"
#include "ui/message_loop.h"
#include "ui/manager.h"
#include <algorithm>
#include <stdexcept>
namespace moon {

class QuickCommandBar::Control : public PixelButton {
 QuickCommandBar& owner_;std::string id_;bool down_=false;ui::Timer release_{100,this};
public:
 bool shown=false;
 std::uint64_t visualState()const{return std::uint64_t(down_)|(std::uint64_t(isSelected())<<1)|(std::uint64_t(active)<<2)|(std::uint64_t(isEnabled())<<3)|(std::uint64_t(hasMouse())<<4);}
 Control(QuickCommandBar& owner,std::string id,std::string image):PixelButton(owner.font_,owner.skin_,U"",[]{}),owner_(owner),id_(std::move(id)){
  iconSkin=&owner.icons_;icon=std::move(image);skinStyle="icon_button";setFocusStop(false);setTransparent(true);
  if(!std::getenv("MOONSPRITE_QUICK_REPLAY_REFERENCE"))setProperty(std::make_shared<ui::Property>("moonsprite.parent-painted"));
  release_.Tick.connect([this]{release_.stop();down_=false;setSelected(false);invalidate();});
 }
 bool onProcessMessage(ui::Message* message) override {
  if(down_&&!hasCapture()){const bool moving=owner_.moving_;owner_.moving_=false;down_=false;setSelected(false);if(moving&&owner_.changed)owner_.changed(owner_.bar_);}
  if(id_!="toggle"&&!owner_.bar_.expanded){release_.stop();down_=false;if(hasCapture())releaseMouse();setSelected(false);return false;}if(!isEnabled())return PixelButton::onProcessMessage(message);
  const auto type=message->type();if(type==ui::kMouseEnterMessage||type==ui::kMouseLeaveMessage){owner_.invalidate();for(auto b:owner_.controls_)b->invalidate();}
  if(type==ui::kMouseDownMessage){auto m=static_cast<ui::MouseMessage*>(message);if(m->right()){if(owner_.execute)owner_.execute(id_,true);return true;}if(!m->left())return false;
   release_.stop();down_=true;setSelected(true);captureMouse();
   if(id_=="move"){owner_.moving_=true;const auto r=owner_.bounds();const bool v=owner_.bar_.edge==quick::Edge::Left||owner_.bar_.edge==quick::Edge::Right;owner_.drag_={owner_.bar_.edge,double(v?m->position().y-r.center().y:m->position().x-r.center().x)/uiScale};}invalidate();return true;
  }
  if(type==ui::kMouseMoveMessage&&hasCapture()&&owner_.moving_){auto m=static_cast<ui::MouseMessage*>(message);const auto v=owner_.viewport_,r=owner_.bounds();
   auto result=quick::moveBar(owner_.drag_,{0,0,double(v.w)/uiScale,double(v.h)/uiScale},{0,0,double(r.w)/uiScale,double(r.h)/uiScale},double(m->position().x-v.x)/uiScale,double(m->position().y-v.y)/uiScale,unsigned(std::count_if(owner_.bar_.commands.begin(),owner_.bar_.commands.end(),[](auto& c){return c.enabled;})));
   owner_.bar_.edge=result.edge;owner_.bar_.position=result.position;owner_.layoutControls();return true;
  }
  if(type==ui::kMouseUpMessage&&down_){down_=false;bool activate=bounds().contains(static_cast<ui::MouseMessage*>(message)->position());if(hasCapture())releaseMouse();
   if(owner_.moving_){owner_.moving_=false;if(owner_.changed)owner_.changed(owner_.bar_);}else if(activate){if(id_=="toggle"){owner_.bar_.expanded=!owner_.bar_.expanded;if(owner_.changed)owner_.changed(owner_.bar_);}else if(id_=="settings"){if(owner_.settings)owner_.settings();}else if(owner_.execute)owner_.execute(id_,false);}
   if(id_=="toggle"){setSelected(false);invalidate();}else release_.start();return true;
  }
  if(type==ui::kFocusLeaveMessage&&down_){if(hasCapture())releaseMouse();down_=false;setSelected(false);if(owner_.moving_){owner_.moving_=false;if(owner_.changed)owner_.changed(owner_.bar_);}}
  return PixelButton::onProcessMessage(message);
 }
 void onInvalidateRegion(const gfx::Region& region)override{
  if(!ui_motion::parentPainted(*this)){PixelButton::onInvalidateRegion(region);return;}
  if(!owner_.invalidating_&&isVisible())owner_.invalidateRegion(region);
 }
 void onPaint(ui::PaintEvent&)override{} // Pixels belong to the complete parent alpha group.
 void render(ui::Graphics& g){
  UiPaintScale scale(g);const auto r=uiLogical(clientBounds());
  const double actions=id_=="toggle"?1:ui_motion::scalar(owner_,"quick-actions-opacity",owner_.bar_.expanded?1:0,ui_motion::Channel::Fast);ui_motion::OpacityLayer actionOpacity(g,actions);
  const char* state=!isEnabled()?"disabled":(down_||isSelected())?"pressed":active?"selected":hasMouse()?"hover":"normal";
  ui_motion::stateMaterials(*this,g,"quick-button-material",state,ui_motion::Channel::Fast,[&](const auto& visual){owner_.skin_.draw(g,"icon_button."+visual,r);});
  owner_.icons_.draw(g,icon+(isEnabled()?"":"-disabled"),{r.x+(r.w-11)/2,r.y+(r.h-11)/2+int(std::lround(ui_motion::scalar(*this,"quick-icon-press",(down_||isSelected())&&ui_motion::level!=ui_motion::Level::Off?1:0,ui_motion::Channel::Fast))),11,11},true);
 }

};
QuickCommandBar::QuickCommandBar(const PixelFont& f,const Skin& s,const Skin& icons):font_(f),skin_(s),icons_(icons){setTransparent(false);tips_=new ui::TooltipManager;addChild(tips_);}
void QuickCommandBar::onInvalidateRegion(const gfx::Region& region){
 const bool previous=invalidating_;invalidating_=true;
 ui::Widget::onInvalidateRegion(region);invalidating_=previous;
}
void QuickCommandBar::sync(const quick::Bar& bar,gfx::Rect viewport,bool translucent,bool interactive){
 // A document-window translation keeps the entire control state and local
 // composition unchanged. Move the existing controls without rebuilding tips
 // or invalidating the full canvas under the toolbar.
 if(parent()&&parent()->hasProperty("moonsprite.document-translation")&&!moving_&&!controls_.empty()&&viewport.size()==viewport_.size()){
  const auto delta=viewport.origin()-viewport_.origin();viewport_=viewport;
  if(delta!=gfx::Point())offsetWidgets(delta.x,delta.y);
  return;
 }
 if(!moving_)bar_=bar;viewport_=viewport;if(translucent_!=translucent){translucent_=translucent;invalidate();for(auto b:controls_)b->invalidate();}
 if(controls_.empty()){
  auto add=[&](const std::string& id,const std::string& icon,const std::u32string& label){auto b=new Control(*this,id,icon);addChild(b);controls_.push_back(b);tips_->addTooltipFor(b,utf8Text(label));};
  add("toggle","down",U"展开／折叠快捷指令栏");for(auto& m:quick::metadata)add(m.id,m.icon,m.label);add("settings","properties",U"快捷指令栏设置");add("move","move",U"拖动快捷指令栏");
 }
 auto updateTip=[&](ui::Widget* widget,const std::string& text){if(tips_->getTooltipFor(widget)!=text){tips_->removeTooltipFor(widget);tips_->addTooltipFor(widget,text);}};
 updateTip(controls_[0],utf8Text(std::u32string(bar_.expanded?U"折叠快捷指令栏":U"展开快捷指令栏")+U"\n显示或收起常用的画布与选区指令。"));
 updateTip(controls_[controls_.size()-2],utf8Text(U"设置快捷指令栏\n打开首选项中的快捷指令栏设置，选择按钮并调整显示顺序。"));
 updateTip(controls_.back(),utf8Text(U"移动快捷指令栏\n按住并拖动到画布边缘，可将快捷指令栏停靠在上、下、左、右任意一侧。"));
 const std::string toggleIcon=bar_.expanded?"up":"down";if(controls_[0]->icon!=toggleIcon){controls_[0]->icon=toggleIcon;controls_[0]->invalidate();}
 for(unsigned i=0;i<std::size(quick::metadata);++i){const auto& m=quick::metadata[i];auto b=controls_[i+1];const bool available=enabled&&enabled(m.id);b->setEnabled(interactive&&available);const bool active=checked&&checked(m.id);if(b->active!=active){b->active=active;b->invalidate();}auto label=std::u32string(m.label);if(m.description&&*m.description)label+=U"\n"+std::u32string(m.description);if(!available)label+=U" · 当前不可用／尚未迁移";auto text=utf8Text(label);if(m.shortcut&&*m.shortcut)if(auto provider=std::dynamic_pointer_cast<quick::ShortcutTooltip>(getProperty(quick::ShortcutTooltip::key))){const auto binding=provider->resolve(m.shortcut);if(!binding.empty())text+="\n"+binding;}if(tips_->getTooltipFor(b)!=text){tips_->removeTooltipFor(b);tips_->addTooltipFor(b,text);}}
 controls_[0]->setEnabled(interactive);controls_[controls_.size()-2]->setEnabled(interactive);controls_.back()->setEnabled(interactive);layoutControls();
}
void QuickCommandBar::layoutControls(){
 if(controls_.empty())return;const bool vertical=bar_.edge==quick::Edge::Left||bar_.edge==quick::Edge::Right;
 std::vector<Control*> expanded{controls_[0]};for(auto& c:bar_.commands)if(c.enabled)for(unsigned i=0;i<std::size(quick::metadata);++i)if(c.id==quick::metadata[i].id)expanded.push_back(controls_[i+1]);expanded.push_back(controls_[controls_.size()-2]);expanded.push_back(controls_.back());
 const double actionOpacity=ui_motion::scalar(*this,"quick-actions-opacity",bar_.expanded?1:0,ui_motion::Channel::Fast);
 auto visible=bar_.expanded||actionOpacity>0?expanded:std::vector<Control*>{controls_[0]};
 const int cell=UiSpacing::iconSize*uiScale,gap=UiSpacing::related*uiScale,pad=UiSpacing::related*uiScale;
 auto groupBreak=[&](Control* a,Control* b){return a==controls_[0] || b==controls_[controls_.size()-2];};
 int desired=2*pad+cell;if(bar_.expanded)for(std::size_t i=1;i<expanded.size();++i)desired+=cell+(groupBreak(expanded[i-1],expanded[i])?gap:-uiScale);
 const int targetLength=std::max(0,std::min(desired,(vertical?viewport_.h:viewport_.w)-16*uiScale));auto motion=ui_motion::WidgetState::get(*this);motion->layout=[this]{layoutControls();};const int length=int(std::lround(ui_motion::scalar(*this,"quick-length",targetLength,ui_motion::Channel::Panel,ui_motion::Ease::Panel))),thickness=cell+pad*2;
 gfx::Rect next(0,0,vertical?thickness:length,vertical?length:thickness);
 if(vertical){next.x=bar_.edge==quick::Edge::Left?viewport_.x+2*uiScale:viewport_.x2()-next.w-2*uiScale;next.y=viewport_.y+int(viewport_.h*bar_.position)-next.h/2;}else{next.x=viewport_.x+int(viewport_.w*bar_.position)-next.w/2;next.y=bar_.edge==quick::Edge::Top?viewport_.y+2*uiScale:viewport_.y2()-next.h-2*uiScale;}
 const auto old=bounds();if(old!=next){if(parent())parent()->invalidateRect(old);setBounds(next);compositeSignature_=0;if(parent()){parent()->invalidateRect(next);parent()->invalidateRect(viewport_);}}
 for(auto c:controls_)if(std::find(visible.begin(),visible.end(),c)==visible.end()){c->shown=false;if(c->isVisible())c->setVisible(false);}const int shift=int(std::lround(ui_motion::scalar(*this,"quick-actions-shift",bar_.expanded?0:-uiGap*uiScale,ui_motion::Channel::Panel,ui_motion::Ease::Panel)));int offset=pad;for(auto c:visible){auto r=vertical?gfx::Rect(next.x+pad,next.y+offset,cell,cell):gfx::Rect(next.x+offset,next.y+pad,cell,cell);if(c!=controls_[0])r.offset(vertical?gfx::Point(0,shift):gfx::Point(shift,0));if(c->bounds()!=r)c->setBounds(r);const bool show=!(next&r).isEmpty();c->shown=show;if(c->isVisible()!=show)c->setVisible(show);const auto at=std::find(visible.begin(),visible.end(),c);offset+=cell;if(at+1!=visible.end())offset+=groupBreak(c,*(at+1))?gap:-uiScale;}
}
bool QuickCommandBar::ownsCapture()const{auto capture=ui::Manager::getDefault()->getCapture();return capture&&std::find(controls_.begin(),controls_.end(),capture)!=controls_.end();}
const char* QuickCommandBar::cursorAt(gfx::Point p)const{return moving_?"move":!controls_.empty()&&controls_.back()->isVisible()&&controls_.back()->bounds().contains(p)?"move":"default";}
void QuickCommandBar::paintComposite(ui::Graphics& g){
 bool hover=hasMouse();for(auto child:controls_)hover|=child->hasMouse();
 if(ui::Manager::getDefault()->getCapture()&&!ownsCapture())hover=false;
 if(moving_)ui_motion::WidgetState::get(*this)->values.insert_or_assign("quick-opacity",ui_motion::Value(255));
 const double alpha=(translucent_&&!hover&&!moving_?51:255)/255.;
 std::uint64_t signature=1469598103934665603ULL;auto hash=[&](std::uint64_t value){signature=(signature^value)*1099511628211ULL;};hash(uiScale);hash(ui_motion::revision);hash(bounds().w);hash(bounds().h);bool animated=false;
 auto pending=[&](ui::Widget& widget){if(auto state=std::dynamic_pointer_cast<ui_motion::WidgetState>(widget.getProperty("moonsprite.ui-motion")))return state->pending(ui_motion::Clock::now());return false;};animated=pending(*this);
 for(auto child:controls_){hash(child->shown);hash(child->visualState());hash(child->bounds().x-bounds().x);hash(child->bounds().y-bounds().y);animated|=pending(*child);}if(animated)hash(std::chrono::duration_cast<std::chrono::milliseconds>(ui_motion::Clock::now().time_since_epoch()).count()/16);
 if(bounds().w<=0||bounds().h<=0)return;const bool resized=!composite_||composite_->width()!=bounds().w||composite_->height()!=bounds().h;if(resized)composite_=os::instance()->makeRgbaSurface(bounds().w,bounds().h);
 if(resized||compositeSignature_!=signature){composite_->clear();{ui::Graphics background(nullptr,composite_,0,0);UiPaintScale scale(background);skin_.draw(background,"panel_outer",uiLogical(clientBounds()));}for(auto child:controls_)if(child->shown){const auto origin=child->bounds().origin()-bounds().origin();ui::Graphics graphics(g.display(),composite_,origin.x,origin.y);graphics.saveClip();graphics.clipRect(child->clientBounds());child->render(graphics);graphics.restoreClip();}compositeSignature_=signature;}
 ui::Paint opacity;opacity.blendMode(os::BlendMode::SrcOver);opacity.skPaint().setAlphaf(float(alpha));g.drawSurface(composite_.get(),clientBounds(),clientBounds(),os::Sampling(),&opacity);
}
void QuickCommandBar::onPaint(ui::PaintEvent& event){auto paint=[&]{paintComposite(*event.graphics());};if(auto composite=std::dynamic_pointer_cast<quick::Composite>(getProperty(quick::Composite::key)))composite->paint(*this,event,paint);else paint();}

void QuickCommandBar::smoke(){
 if(_wgetenv(L"MOONSPRITE_QUICK_CAPTURE_CHECK")){
  const auto prior=ui_motion::level;ui_motion::configure(ui_motion::Level::Off);
  auto config=quick::defaultBars()[0];config.expanded=true;sync(config,viewport_,true,true);
  controls_[0]->requestFocus();auto owner=parent();if(!owner)throw std::runtime_error("Quick capture check has no canvas owner");owner->captureMouse();
  auto maxAlpha=[&]{auto image=os::instance()->makeRgbaSurface(bounds().w,bounds().h);image->clear();{ui::Graphics g(image);paintComposite(g);}int alpha=0;os::SurfaceLock lock(image.get());for(int y=0;y<image->height();++y)for(int x=0;x<image->width();++x)alpha=std::max(alpha,int(image->getPixel(x,y)>>24));return alpha;};
  for(int i=0;i<3;++i)if(maxAlpha()!=51){owner->releaseMouse();ui_motion::configure(prior);throw std::runtime_error("Quick bar became opaque while canvas retained pointer capture");}
  owner->releaseMouse();ui_motion::configure(prior);return;
 }
 {const auto prior=ui_motion::level;struct Restore{ui_motion::Level value;~Restore(){ui_motion::configure(value);}}restore{prior};ui_motion::configure(ui_motion::Level::Full);ui::Widget fixture(ui::kGenericWidget);fixture.setBounds({0,0,3,3});auto image=os::instance()->makeRgbaSurface(3,3);const auto began=ui_motion::Clock::now();
  auto render=[&](const std::string& target,int milliseconds){image->clear();{ui::Graphics graphics(display(),image,0,0);ui_motion::stateMaterials(fixture,graphics,"test",target,ui_motion::Channel::Fast,[&](const auto& slot){graphics.fillRect(slot=="red"?gfx::rgba(255,0,0):slot=="blue"?gfx::rgba(0,0,255):gfx::rgba(0,255,0),{0,0,3,3});},began+std::chrono::milliseconds(milliseconds));}os::SurfaceLock lock(image.get());const auto pixel=image->getPixel(1,1);if(int(pixel>>24)<254)throw std::runtime_error("Rapid three-state motion lost material opacity");return pixel;};
  render("red",0);render("blue",0);const auto interrupted=render("blue",20);if((interrupted&255)==0||((interrupted>>16)&255)==0)throw std::runtime_error("Material transition did not interpolate");render("green",20);render("green",35);render("blue",35);render("blue",45);const auto end=render("blue",110);if((end&0xffffff)!=0xff0000)throw std::runtime_error("Material transition failed to settle");
  {
   ui::Widget colorFixture(ui::kGenericWidget);const auto start=ui_motion::Clock::now();const auto red=gfx::rgba(240,0,0,255),blue=gfx::rgba(0,0,240,127);
   ui_motion::controlColor(colorFixture,"test-color",red,true,start);ui_motion::controlColor(colorFixture,"test-color",blue,true,start);
   const auto mid=ui_motion::controlColor(colorFixture,"test-color",blue,true,start+std::chrono::milliseconds(30));if(gfx::getr(mid)!=160||gfx::getb(mid)!=80||gfx::geta(mid)!=191)throw std::runtime_error("Control color/alpha did not use common fast linear sample");
   const auto reverse=ui_motion::controlColor(colorFixture,"test-color",red,true,start+std::chrono::milliseconds(30));if(reverse!=mid)throw std::runtime_error("Control color reversal jumped");
   if(ui_motion::controlColor(colorFixture,"test-color",red,true,start+std::chrono::milliseconds(60))!=red)throw std::runtime_error("Control color reversal failed to settle");
   ui_motion::iconPressOffset(colorFixture,false,true,start);ui_motion::iconPressOffset(colorFixture,true,true,start);if(ui_motion::iconPressOffset(colorFixture,true,true,start+std::chrono::milliseconds(60))!=0)throw std::runtime_error("Control glyph press offset failed");
   ui_motion::finishStyles();if(ui_motion::WidgetState::get(colorFixture)->pending(ui_motion::Clock::now()))throw std::runtime_error("Theme retained control color/press timer");
  }
  const auto revision=ui_motion::revision;ui_motion::finishStyles();if(ui_motion::revision==revision||ui_motion::WidgetState::get(fixture)->pending(ui_motion::Clock::now()))throw std::runtime_error("Theme change retained material transition");
  class Fixture final:public PixelDialog {
   const PixelFont& font;
  public:
   class Tile final:public ui::Widget {public:Tile():ui::Widget(ui::kGenericWidget){}void onPaint(ui::PaintEvent& event)override{event.graphics()->fillRect(gfx::rgba(0,0,200),clientBounds());}};
   PixelButton* child=nullptr;Tile* nested=nullptr;bool bodyMounted=true;
   Fixture(const PixelFont& f,const Skin& s):PixelDialog(s,""),font(f){setAutoRemap(false);child=new PixelButton(f,s,U"入场动画子控件",[]{});addChild(child);nested=new Tile;addChild(nested);}
   void mountNested(bool show=true){bodyMounted=show;ui_motion::EmbeddedEntranceLayer::sync(*this,show?1:0,nested->bounds(),[this](ui::Widget& widget){return &widget==nested;},"moonsprite.nested-test");}
   void onResize(ui::ResizeEvent& event)override{setBoundsQuietly(event.bounds());if(child)child->setBounds({bounds().x+6*uiScale,bounds().y+35*uiScale,208*uiScale,20*uiScale});if(nested){nested->setBounds({bounds().x+6*uiScale,bounds().y+62*uiScale,208*uiScale,20*uiScale});mountNested(bodyMounted);}}
   gfx::Size minimumDialogSize(int)const override{return {180*uiScale,90*uiScale};}
   void paintDialogContents(ui::PaintEvent& event)override{auto& g=*event.graphics();UiPaintScale scale(g);drawDialogTitle(font,g,uiLogical(clientBounds()),U"原生动画检查");g.fillRect(gfx::rgba(200,0,0),{6,62,208,20});}
  } popup(font_,skin_);popup.setDisplay(display(),false);const auto area=display()->bounds();popup.setBounds({area.x+20*uiScale,area.y+40*uiScale,220*uiScale,100*uiScale});popup.child->setBounds({popup.bounds().x+6*uiScale,popup.bounds().y+35*uiScale,208*uiScale,20*uiScale});popup.nested->setBounds({popup.bounds().x+6*uiScale,popup.bounds().y+62*uiScale,208*uiScale,20*uiScale});popup.mountNested();
  bool nestedObserved=false,observed=false,painted=false;std::string nestedFrame;const auto previousObserver=app_luminance::compositionObserver;
  app_luminance::compositionObserver=[&](os::Surface* completed){if(previousObserver)previousObserver(completed);if(const auto actualParent=ui_motion::EntranceLayer::find(popup);actualParent&&actualParent->active()){const int alpha=actualParent->uiLayer()->paint().skPaint().getAlpha();observed|=alpha>0&&alpha<255;const auto source=actualParent->surface();os::SurfaceLock lock(source.get());const auto at=popup.child->bounds().center();painted|=gfx::geta(source->getPixel(at.x,at.y))>0;}if(nestedObserved)return;const auto parent=ui_motion::EntranceLayer::find(popup);const auto child=ui_motion::EmbeddedEntranceLayer::find(popup,"moonsprite.nested-test");if(!parent||!parent->active()||!child||!ui_motion::EmbeddedEntranceLayer::active(popup,"moonsprite.nested-test"))return;
   const int a=parent->uiLayer()->paint().skPaint().getAlpha(),b=child->uiLayer()->paint().skPaint().getAlpha();nestedFrame="a="+std::to_string(a)+" b="+std::to_string(b);if(a<=0||a>=255||b<=0||b>=255)return;const auto at=popup.nested->bounds().center();const auto parentSource=parent->surface(),childSource=child->surface(),back=display()->backLayer()->surface();os::SurfaceLock pLock(parentSource.get()),cLock(childSource.get()),bLock(back.get()),outLock(completed);const auto p=parentSource->getPixel(at.x,at.y),c=childSource->getPixel(at.x,at.y),base=back->getPixel(at.x,at.y),actual=completed->getPixel(at.x,at.y);nestedFrame+=" p="+std::to_string(p)+" c="+std::to_string(c)+" at="+std::to_string(at.x)+","+std::to_string(at.y)+" clip="+std::to_string(child->uiLayer()->clipRegion().bounds().x)+","+std::to_string(child->uiLayer()->clipRegion().bounds().y);if(gfx::geta(p)!=255||gfx::geta(c)!=255)return;
   auto blend=[](int front,int behind,int alpha){return (front*alpha+behind*(255-alpha)+127)/255;};auto check=[&](int foreground,int parent,int behind,int observed){return std::abs(blend(blend(foreground,parent,b),behind,a)-observed)<=3;};
   if(!ui_motion::nestedInDisplay(*display(),child->uiLayer())||ui_motion::EntranceLayer::paintSurface(*popup.nested,back)!=childSource||!check(gfx::getr(c),gfx::getr(p),gfx::getr(base),gfx::getr(actual))||!check(gfx::getg(c),gfx::getg(p),gfx::getg(base),gfx::getg(actual))||!check(gfx::getb(c),gfx::getb(p),gfx::getb(base),gfx::getb(actual)))throw std::runtime_error("Nested UI: a="+std::to_string(a)+" b="+std::to_string(b)+" nested="+std::to_string(ui_motion::nestedInDisplay(*display(),child->uiLayer()))+" canonical="+std::to_string(ui_motion::EntranceLayer::paintSurface(*popup.nested,back)==childSource)+" p="+std::to_string(p)+" c="+std::to_string(c)+" base="+std::to_string(base)+" actual="+std::to_string(actual)+" flat="+std::to_string(parent->uiLayer()->surface()->getPixel(at.x,at.y))+" sameDisplay="+std::to_string(completed==display()->nativeSurface().get())+" parentFlat="+std::to_string(bool(ui_motion::compositionPlanes.at(parent->uiLayer().get()).flattened))+" sameSource="+std::to_string(parent->uiLayer()->surface()==parentSource)+" childListed="+std::to_string([&]{const auto layers=display()->layers();return std::find(layers.begin(),layers.end(),child->uiLayer())!=layers.end();}())+" at="+std::to_string(at.x)+","+std::to_string(at.y)+" win="+std::to_string(popup.bounds().x)+","+std::to_string(popup.bounds().y)+","+std::to_string(popup.bounds().w)+","+std::to_string(popup.bounds().h)+" childClip="+std::to_string(child->uiLayer()->clipRegion().bounds().x)+","+std::to_string(child->uiLayer()->clipRegion().bounds().y)+","+std::to_string(child->uiLayer()->clipRegion().bounds().w)+","+std::to_string(child->uiLayer()->clipRegion().bounds().h));nestedObserved=true;
  };
  std::exception_ptr failure;int ticks=0;ui::Timer driver(16,&popup);driver.Tick.connect([&]{try{if(++ticks>35)throw std::runtime_error("Window entrance did not settle");auto entry=ui_motion::EntranceLayer::find(popup);if(!entry)throw std::runtime_error("Actual Window open did not create entrance layer");if(entry->active()){observed|=entry->opacity()>0&&entry->opacity()<1;if(auto surface=entry->surface()){os::SurfaceLock lock(surface.get());const auto center=popup.child->bounds().center();painted|=(surface->getPixel(center.x,center.y)>>24)!=0;}}else{if(!observed||!painted)throw std::runtime_error("Window entrance omitted opacity or child paint group: observed="+std::to_string(observed)+" painted="+std::to_string(painted)+" nested="+std::to_string(nestedObserved));driver.stop();popup.closeWindow(nullptr);}}catch(...){failure=std::current_exception();driver.stop();popup.closeWindow(nullptr);}});driver.start();try{popup.openWindowInForeground();}catch(...){app_luminance::compositionObserver=previousObserver;driver.stop();popup.closeWindow(nullptr);throw;}app_luminance::compositionObserver=previousObserver;driver.stop();if(!nestedObserved&&!failure)throw std::runtime_error("Actual nested UI entrance did not produce a fractional composition: "+nestedFrame);if(failure)std::rethrow_exception(failure);auto entry=ui_motion::EntranceLayer::find(popup);if(!observed||!painted||!entry||entry->active())throw std::runtime_error("Window entrance cleanup failed");
  // Mount the child after its Window has started: the parent must finish
  // first without baking a partially faded child into the original back layer.
  popup.mountNested(false);popup.nested->setVisible(false);bool reparented=false,delayedDone=false;int delayedTicks=0;std::exception_ptr delayedFailure;
  app_luminance::compositionObserver=[&](os::Surface* completed){if(previousObserver)previousObserver(completed);if(reparented)return;const auto parent=ui_motion::EntranceLayer::find(popup);const auto child=ui_motion::EmbeddedEntranceLayer::find(popup,"moonsprite.nested-test");if(!parent||parent->active()||!child||!ui_motion::EmbeddedEntranceLayer::active(popup,"moonsprite.nested-test"))return;const int alpha=child->uiLayer()->paint().skPaint().getAlpha();if(alpha<=0||alpha>=255)return;const auto at=popup.nested->bounds().center();const auto source=child->surface(),back=display()->backLayer()->surface();os::SurfaceLock sLock(source.get()),bLock(back.get()),outLock(completed);const auto c=source->getPixel(at.x,at.y),base=back->getPixel(at.x,at.y),actual=completed->getPixel(at.x,at.y);if(gfx::geta(c)!=255)return;auto check=[&](int front,int behind,int observed){return std::abs((front*alpha+behind*(255-alpha)+127)/255-observed)<=2;};if(ui_motion::nestedInDisplay(*display(),child->uiLayer())||!check(gfx::getr(c),gfx::getr(base),gfx::getr(actual))||!check(gfx::getg(c),gfx::getg(base),gfx::getg(actual))||!check(gfx::getb(c),gfx::getb(base),gfx::getb(actual)))throw std::runtime_error("Completed parent retained or doubled its fading child");reparented=true;};
  ui::Timer delayed(16,&popup);delayed.Tick.connect([&]{try{if(++delayedTicks>40)throw std::runtime_error("Delayed nested entrance failed to settle");if(delayedTicks==2){popup.nested->setVisible(true);popup.mountNested();popup.invalidate();}if(delayedTicks>2){const auto parent=ui_motion::EntranceLayer::find(popup);if(parent&&!parent->active()&&!ui_motion::EmbeddedEntranceLayer::active(popup,"moonsprite.nested-test")){delayedDone=true;delayed.stop();popup.closeWindow(nullptr);}}}catch(...){delayedFailure=std::current_exception();delayed.stop();popup.closeWindow(nullptr);}});delayed.start();try{popup.openWindowInForeground();}catch(...){app_luminance::compositionObserver=previousObserver;delayed.stop();popup.closeWindow(nullptr);throw;}app_luminance::compositionObserver=previousObserver;delayed.stop();if(delayedFailure)std::rethrow_exception(delayedFailure);if(!delayedDone||!reparented)throw std::runtime_error("Actual parent-first completion was not verified");
  popup.mountNested(false);popup.mountNested();const auto closingChild=ui_motion::EmbeddedEntranceLayer::find(popup,"moonsprite.nested-test")->uiLayer();ui::Timer dismiss(16,&popup);dismiss.Tick.connect([&]{dismiss.stop();popup.closeWindow(nullptr);});dismiss.start();popup.openWindowInForeground();dismiss.stop();if(ui_motion::EmbeddedEntranceLayer::active(popup,"moonsprite.nested-test")||ui_motion::compositionPlanes.count(closingChild.get()))throw std::runtime_error("Closing parent retained its nested UI group");
  ui_motion::configure(ui_motion::Level::Off);if(render("red",120)!=0xff0000ff)throw std::runtime_error("Off did not immediately select material");
  QuickCommandBar grouped(font_,skin_,icons_);auto bar=quick::defaultBars()[0];bar.edge=quick::Edge::Top;bar.expanded=true;grouped.sync(bar,{0,0,320*uiScale,100*uiScale},true,true);auto groupedImage=os::instance()->makeRgbaSurface(grouped.bounds().w,grouped.bounds().h);groupedImage->clear();{ui::Graphics graphics(nullptr,groupedImage,0,0);grouped.paintComposite(graphics);}int maximumAlpha=0;{os::SurfaceLock lock(groupedImage.get());for(int y=0;y<groupedImage->height();++y)for(int x=0;x<groupedImage->width();++x)maximumAlpha=std::max(maximumAlpha,int(groupedImage->getPixel(x,y)>>24));}if(std::abs(maximumAlpha-51)>1)throw std::runtime_error("Quick bar parent opacity applied separately to child/frame");

 }
if(controls_.size()!=41)throw std::runtime_error("Quick command controls missing");auto toggle=controls_[0];auto r=toggle->bounds();ui::MouseMessage down(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,r.center()),up(ui::kMouseUpMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,r.center());const bool before=bar_.expanded;toggle->onProcessMessage(&down);toggle->onProcessMessage(&up);toggle->onProcessMessage(&up);if(bar_.expanded==before)throw std::runtime_error("Duplicate release toggled quick bar twice");
 {const auto prior=ui_motion::level;struct Restore{ui_motion::Level value;~Restore(){ui_motion::configure(value);}}restore{prior};ui_motion::configure(ui_motion::Level::Full);
  auto tap=[&](Control* control){const auto at=control->bounds().center();ui::MouseMessage press(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,at),release(ui::kMouseUpMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,at);control->onProcessMessage(&press);control->onProcessMessage(&release);};
  auto length=[&]{return bar_.edge==quick::Edge::Left||bar_.edge==quick::Edge::Right?bounds().h:bounds().w;};const int expandedLength=length();
  auto settle=[&]{bool done=false;int ticks=0;ui::Timer driver(16,this);driver.Tick.connect([&]{if(++ticks>40||!ui_motion::WidgetState::get(*this)->timer.isRunning()){driver.stop();done=true;}});driver.start();ui::MessageLoop loop(ui::Manager::getDefault());while(!done)loop.pumpMessages();driver.stop();if(ui_motion::WidgetState::get(*this)->timer.isRunning()||ui_motion::WidgetState::get(*this)->pending(ui_motion::Clock::now()))throw std::runtime_error("Quick actions motion did not settle");};
  tap(toggle);if(bar_.expanded||!ui_motion::WidgetState::get(*this)->pending(ui_motion::Clock::now()))throw std::runtime_error("Full motion collapsed bar without transition");Control* action=nullptr;for(std::size_t i=1;i+2<controls_.size();++i)if(controls_[i]->isEnabled()&&controls_[i]->shown){action=controls_[i];break;}if(!action)throw std::runtime_error("No visible action to check collapse hit suppression");bool executed=false;const auto original=execute;execute=[&](const std::string&,bool){executed=true;};tap(action);execute=original;if(executed||action->hasCapture())throw std::runtime_error("Fading collapsed action still executes/captures");settle();if(length()>=expandedLength)throw std::runtime_error("Collapsed bar retained expanded extent");tap(toggle);settle();if(!bar_.expanded||length()!=expandedLength)throw std::runtime_error("Animated quick expansion failed final native geometry");
 }
}
}
