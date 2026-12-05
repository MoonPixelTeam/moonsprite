#pragma once
#include "native_widgets.h"
#include "home_banner.h"
#include "gallery_projects.h"
#include "recent_preview_queue.h"
#include "native_ui_motion_widgets.h"
#include <random>
#include "ui/message.h"
#include "ui/resize_event.h"
#include "ui_frame_capture.h"
#include "native_preferences_language.h"
#include "ui/tooltips.h"
namespace moon {
class HomeBannerPane final:public ui::Widget {
 // Transparent native buttons retain separate Tab/Enter/Space targets.
 class Hit final:public ui::Widget {
  bool pressed_=false;
 public:
  std::function<void()> click,enter,changed;
  Hit():ui::Widget(ui::kGenericWidget){setTransparent(true);setFocusStop(true);}
  void onResize(ui::ResizeEvent& ev)override{setBoundsQuietly(ev.bounds());}
  bool onProcessMessage(ui::Message* msg)override{
   if(!isEnabled())return ui::Widget::onProcessMessage(msg);
   if(msg->type()==ui::kMouseEnterMessage){if(enter)enter();if(changed)changed();}
   if(msg->type()==ui::kMouseLeaveMessage||msg->type()==ui::kFocusEnterMessage||msg->type()==ui::kFocusLeaveMessage){if(changed)changed();}
   if(auto m=dynamic_cast<ui::MouseMessage*>(msg)){
    if(msg->type()==ui::kMouseDownMessage&&m->left()){pressed_=true;requestFocus();captureMouse();return true;}
    if(msg->type()==ui::kMouseUpMessage&&pressed_){pressed_=false;if(hasCapture())releaseMouse();if(m->left()&&bounds().contains(m->position())&&click)click();return true;}
   }
   if(msg->type()==ui::kKeyDownMessage){const auto k=static_cast<ui::KeyMessage*>(msg);if(k->scancode()==ui::kKeyEnter||k->scancode()==ui::kKeySpace){if(click)click();return true;}}
   return ui::Widget::onProcessMessage(msg);
  }
 };
 const PixelFont& font_;const Skin& icons_;
 std::map<std::string,os::SurfaceRef> images_;
 std::vector<home::Banner> definitions_,values_;std::vector<os::SurfaceRef> surfaces_;
 gallery::ScanQueue scan_;std::uint64_t generation_=0,appliedGeneration_=0;
 recent::PreviewQueue previews_;ui::Timer timer_{16,this};
 std::size_t active_=0;bool started_=false,enabled_=false;
 std::vector<ui_motion::Value> opacity_;ui_motion::Value hoverOpacity_{0};unsigned motionRevision_=ui_motion::revision;bool paintedMotionPending_=false;
 void resetMotion(){opacity_.clear();for(std::size_t i=0;i<values_.size();++i)opacity_.emplace_back(i==active_?1:0);hoverOpacity_.reset(hovered()?1:0);motionRevision_=ui_motion::revision;}
 bool hovered()const{for(auto child:children())if(child->hasMouse()||child->hasFocus())return true;return false;}
 bool motionPending(ui_motion::Time now)const{return hoverOpacity_.running(now)||std::any_of(opacity_.begin(),opacity_.end(),[&](const auto& value){return value.running(now);});}
 void updateMotion(ui_motion::Time now){if(motionRevision_!=ui_motion::revision)resetMotion();hoverOpacity_.retarget(hovered()?1:0,ui_motion::duration(ui_motion::Channel::Fast),ui_motion::Ease::Linear,now);}
 std::chrono::steady_clock::time_point due_;
 ui::TooltipManager tips_;int locale_=-1;std::vector<std::u32string> credits_;
 std::u32string named(const char* key,const char32_t* marker,const std::u32string& value)const{auto text=preferenceMessage(const_cast<HomeBannerPane&>(*this),unicodeText(key));const auto at=text.find(marker);if(at!=std::u32string::npos)text.replace(at,std::char_traits<char32_t>::length(marker),value);return text;}
 Hit* art_=nullptr;Hit* credit_=nullptr;std::vector<Hit*> dots_;
 os::SurfaceRef surface(int width,int height,const std::vector<std::uint32_t>& pixels){
  auto out=os::instance()->makeRgbaSurface(width,height);
  if(out){os::SurfaceLock lock(out.get());for(int y=0;y<height;++y)for(int x=0;x<width;++x){auto p=pixels[std::size_t(y)*width+x];out->putPixel(gfx::rgba(p&255,(p>>8)&255,(p>>16)&255,p>>24),x,y);}}
  return out;
 }
 gfx::Rect logical()const{return {0,0,bounds().w/uiScale,bounds().h/uiScale};}
 gfx::Rect absolute(gfx::Rect r)const{auto result=uiPhysical(r);result.offset(bounds().x,bounds().y);return result;}
 std::u32string creditText()const{return values_.empty()?U"":creditFor(active_);}
 std::u32string creditFor(std::size_t index)const{return index<credits_.size()?credits_[index]:U"作者："+unicodeText(values_[index].author);}
 gfx::Rect authorBounds(std::size_t index)const{const auto r=logical();const auto credit=values_.empty()?U"":creditFor(index);const int width=std::min(std::max(0,r.w/2-4),font_.measure(credit)+8);return {r.x2()-width-2,r.y2()-17,width,15};}
 gfx::Rect dotBounds(std::size_t i)const{const auto r=logical();const int width=int(values_.size())*8-2;return {r.center().x-width/2+int(i)*8,r.y2()-8,6,6};}
 gfx::Rect authorBounds()const{return authorBounds(active_);}
 Hit* button(){auto b=new Hit;addChild(b);b->changed=[this]{invalidate();};return b;}
 void layout(){
  if(!art_)return;credits_.clear();if(preferencesLanguage(*this))for(const auto& value:values_)credits_.push_back(named("home.author",U"{name}",unicodeText(value.author)));art_->setBounds(bounds());credit_->setBounds(absolute(authorBounds()));
  if(!values_.empty()&&preferencesLanguage(*this)){tips_.addTooltipFor(art_,utf8Text(named("home.openArtwork",U"{name}",unicodeText(values_[active_].name))));tips_.addTooltipFor(credit_,utf8Text(named("home.openAuthor",U"{name}",unicodeText(values_[active_].author))));}
  for(std::size_t i=0;i<dots_.size();++i){const bool shown=values_.size()>1&&i<values_.size();dots_[i]->setVisible(shown);dots_[i]->setEnabled(shown);if(shown){dots_[i]->setBounds(absolute(dotBounds(i)));if(preferencesLanguage(*this))tips_.addTooltipFor(dots_[i],utf8Text(named("home.bannerImage",U"{index}",unicodeText(std::to_string(i+1)))));}}
 }
 void choose(std::size_t index){if(index>=values_.size()||active_==index)return;const auto now=ui_motion::Clock::now();updateMotion(now);active_=index;for(std::size_t i=0;i<opacity_.size();++i)opacity_[i].retarget(i==active_?1:0,ui_motion::duration(ui_motion::Channel::HomeBanner),ui_motion::Ease::InOut,now);layout();invalidate();}
 void tick(){
  const auto now=ui_motion::Clock::now();updateMotion(now);if(paintedMotionPending_||motionPending(now))invalidate();
  if(auto result=scan_.take())if(result->generation==generation_){
   appliedGeneration_=result->generation;values_=home::resolveBannerRecords(definitions_,result->projects);active_=0;resetMotion();surfaces_.clear();std::vector<recent::Project> requests;
   for(const auto& b:values_){surfaces_.push_back(b.kind=="image"?images_[b.asset]:os::SurfaceRef{});if(b.kind=="project")requests.push_back({b.path,b.modified,false});}
   previews_.request(requests,{});due_=std::chrono::steady_clock::now()+std::chrono::seconds(8);layout();invalidate();
  }
  for(auto& result:previews_.take())for(std::size_t i=0;i<values_.size();++i)
   if(values_[i].kind=="project"&&result.key==recent::previewKey({values_[i].path,values_[i].modified,false})&&result.value->error.empty()){
    const auto& p=*result.value;surfaces_[i]=surface(p.previewWidth,p.previewHeight,p.pixels);invalidate();
   }
  if(enabled_&&values_.size()>1&&std::chrono::steady_clock::now()>=due_){choose((active_+1)%values_.size());due_=std::chrono::steady_clock::now()+std::chrono::seconds(8);}
 }
public:
 std::function<void(const home::Banner&)> open;std::function<void(const std::string&)> author;
 HomeBannerPane(const PixelFont& font,const Skin&,const Skin& icons,const std::filesystem::path& assets):ui::Widget(ui::kGenericWidget),font_(font),icons_(icons){
  setTransparent(true);std::mt19937 random(std::random_device{}());
  definitions_=home::shuffleBanners(home::bannerDefinitions(),[&]{return std::generate_canonical<double,53>(random);});
  for(const auto& b:definitions_)if(b.kind=="image"){const auto patch=importSkinPng(assets/"home"/(b.asset+".png"),2048);images_[b.asset]=surface(patch.bitmap->width,patch.bitmap->height,patch.bitmap->pixels);}
  values_=home::resolveBanners(definitions_,{});for(const auto& b:values_)surfaces_.push_back(images_[b.asset]);
  art_=button();art_->click=[this]{if(open&&!values_.empty()){auto value=values_[active_];open(value);}};
  credit_=button();credit_->click=[this]{if(author&&!values_.empty()){auto url=values_[active_].url;author(url);}};
  for(std::size_t i=0;i<definitions_.size();++i){auto dot=button();dot->enter=dot->click=[this,i]{choose(i);};dots_.push_back(dot);}
  // laf picks the first intersecting child; overlays must precede the art.
  removeChild(art_);addChild(art_);
  ui_motion::WidgetState::get(*this)->policyUpdate=[this]{resetMotion();invalidate();};resetMotion();due_=std::chrono::steady_clock::now()+std::chrono::seconds(8);timer_.Tick.connect([this]{tick();});
 }
 void setLanguage(std::shared_ptr<PreferencesLanguage> language){if(!language||locale_==language->locale)return;setProperty(language);locale_=language->locale;layout();invalidate();}
 void smokeLanguage(){if(values_.empty())throw std::runtime_error("Banner language fixture empty");for(std::size_t i=0;i<values_.size();++i){choose(i);if(creditFor(i)!=named("home.author",U"{name}",unicodeText(values_[i].author))||tips_.getTooltipFor(credit_)!=utf8Text(named("home.openAuthor",U"{name}",unicodeText(values_[i].author)))||tips_.getTooltipFor(art_)!=utf8Text(named("home.openArtwork",U"{name}",unicodeText(values_[i].name)))||credit_->bounds()!=absolute(authorBounds(i)))throw std::runtime_error("Banner translated author/hit bounds");}for(std::size_t i=0;i<values_.size();++i)if(tips_.getTooltipFor(dots_[i])!=utf8Text(named("home.bannerImage",U"{index}",unicodeText(std::to_string(i+1)))))throw std::runtime_error("Banner translated pager");}
 void start(const std::filesystem::path& directory,bool force=false){if(started_&&!force)return;started_=true;generation_=scan_.request([directory](const std::function<bool()>& canceled){try{return gallery::list(directory,{},canceled);}catch(...){return std::vector<recent::Project>{};}});}
 void setActive(bool value){if(enabled_==value)return;enabled_=value;if(value){due_=std::chrono::steady_clock::now()+std::chrono::seconds(8);timer_.start();}else timer_.stop();}
 void onResize(ui::ResizeEvent& ev)override{setBoundsQuietly(ev.bounds());layout();}
 void onPaint(ui::PaintEvent& ev)override{paintAt(*ev.graphics(),ui_motion::Clock::now());}
 void paintAt(ui::Graphics& g,ui_motion::Time now){
  if(values_.empty())return;UiPaintScale paint(g);const auto r=logical();
  updateMotion(now);paintedMotionPending_=motionPending(now);const double hover=hoverOpacity_.sample(now);const int opacity=int(std::lround(51+204*hover));
  for(std::size_t index=0;index<values_.size();++index){const double alpha=opacity_[index].sample(now);if(alpha<=0)continue;ui_motion::OpacityLayer layer(g,alpha);const auto& b=values_[index];const auto& image=surfaces_[index];
   if(image){const double zoom=std::max(double(r.w)/image->width(),double(r.h)/image->height());const int w=std::max(1,int(r.w/zoom)),h=std::max(1,int(r.h/zoom));g.drawSurface(image.get(),{(image->width()-w)/2,(image->height()-h)/2,w,h},r,os::Sampling(),nullptr);}
   else icons_.draw(g,"image",{r.center().x-7,r.center().y-7,15,15},true);
   if(hover>0)for(int y=r.h*38/100;y<r.h;++y)g.fillRect(gfx::rgba(0,0,0,int(86*hover*(y-r.h*38/100)/std::max(1,r.h-r.h*38/100))),{0,y,r.w,1});
   g.saveClip();g.clipRect(r);auto title=unicodeText(b.name);while(!title.empty()&&font_.measure(title)>r.w/2-12)title.pop_back();
   g.fillRect(gfx::rgba(12,15,20,209*opacity/255),{r.x+2,r.y2()-17,font_.measure(title)+8,15});font_.draw(g,title,r.x+6,r.y2()-15,gfx::rgba(255,255,255,opacity));
   auto credit=creditFor(index);const auto creditBox=authorBounds(index);while(!credit.empty()&&font_.measure(credit)>creditBox.w-8)credit.pop_back();
   g.fillRect(gfx::rgba(12,15,20,209*opacity/255),creditBox);font_.draw(g,credit,creditBox.x+4,creditBox.y+2,gfx::rgba(255,255,255,opacity));
   if(values_.size()>1)for(std::size_t i=0;i<values_.size();++i)g.fillRect(gfx::rgba(255,255,255,i==index?opacity/5:opacity),dotBounds(i));g.restoreClip();
  }
 }
 void smokeMotion(){
  auto require=[](bool value,const char* why){if(!value)throw std::runtime_error(why);};
  const auto now=ui_motion::Clock::now();
  for(int mode=0;mode<4;++mode){const auto level=ui_motion::Level(mode);const int ms=ui_motion::duration(ui_motion::Channel::HomeBanner,level);ui_motion::Value value(0);value.retarget(1,ms,ui_motion::Ease::InOut,now);require(value.sample(now+std::chrono::milliseconds(ms))==1,"Native motion does not finish at CSS duration");if(ms){require(std::abs(value.sample(now+std::chrono::milliseconds(ms/2))-.5)<1e-7,"Banner ease-in-out midpoint");const auto reversed=now+std::chrono::milliseconds(ms/3);const double before=value.sample(reversed);value.retarget(0,ms,ui_motion::Ease::InOut,reversed);require(std::abs(value.sample(reversed)-before)<1e-12,"Rapid banner reversal jumped");require(value.sample(reversed+std::chrono::milliseconds(ms))==0,"Banner reversal never settled");}else require(value.sample(now)==1&&!value.running(now),"Off motion not immediate");}
  require(opacity_.size()==values_.size(),"Banner opacity ownership mismatch");if(values_.size()>1){const auto previous=active_,next=(active_+1)%values_.size();resetMotion();choose(next);require(active_==next&&opacity_[previous].target()==0&&opacity_[next].target()==1,"Banner switch did not transfer active target");const auto time=ui_motion::Clock::now();require(opacity_[previous].sample(time)>0&&opacity_[next].sample(time)<1,"Default banner transition snapped");choose(previous);require(active_==previous,"Rapid carousel selection lost source identity");resetMotion();}
 }
 void smokeMotionFrames(const std::filesystem::path& output){
  std::vector<std::size_t> available;for(std::size_t i=0;i<values_.size();++i)if(values_[i].kind=="image"&&surfaces_[i])available.push_back(i);if(available.size()<2)throw std::runtime_error("Banner motion image fixtures missing");
  const auto prior=active_;active_=available[0];resetMotion();const auto now=ui_motion::Clock::now();const int ms=ui_motion::duration(ui_motion::Channel::HomeBanner);active_=available[1];for(std::size_t i=0;i<opacity_.size();++i)opacity_[i].retarget(i==active_?1:0,ms,ui_motion::Ease::InOut,now);
  std::filesystem::create_directories(output);
  for(int phase=0;phase<3;++phase){auto image=os::instance()->makeRgbaSurface(bounds().w,bounds().h);image->clear();{ui::Graphics graphics(nullptr,image,0,0);paintAt(graphics,now+std::chrono::milliseconds(ms*phase/2));}os::SurfaceLock lock(image.get());const int alpha=image->getPixel(bounds().w/2,bounds().h/4)>>24;const int expected=phase==1?191:255;if(std::abs(alpha-expected)>1)throw std::runtime_error("Banner CSS stacked opacity composition mismatch");writeSmokeFrame(image.get(),output/("banner-motion-"+std::to_string(phase)+".bmp"));}
  active_=prior;resetMotion();layout();invalidate();
 }
 void smokePoll(){tick();}std::size_t count()const{return values_.size();}const auto& values()const{return values_;}
 void smokeChoose(std::size_t i){choose(i);}void smokeOpen(){art_->click();}void smokeAuthor(){credit_->click();}
 bool smokePreview(std::size_t i)const{return bool(surfaces_.at(i));}void smokeAdvance(){due_=std::chrono::steady_clock::now();tick();}std::size_t index()const{return active_;}
 ui::Widget* smokeArt(){return art_;}ui::Widget* smokeCredit(){return credit_;}ui::Widget* smokeDot(std::size_t i){return dots_.at(i);}
 bool smokeScanSettled()const{return generation_==appliedGeneration_;}
};
}
