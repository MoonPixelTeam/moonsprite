#pragma once
#include "native_widgets.h"
#include "native_preferences_language.h"
#include "project_information_format.h"
#include "ui/tooltips.h"
#include "native_progress_motion.h"
#include "recent_projects.h"
#include "recent_preview_queue.h"
#include "recovery_display.h"
#include "os/surface.h"
#include "ui/paint.h"
#include "ui/message.h"
#include "ui/resize_event.h"
#include "ui/layer.h"
#include "ui/display.h"
#include <ctime>
namespace moon {
// Roles follow actual HomeWorkspace card actions: pin/remove/delete/discard/reorder.
void bindRecentCardAction(PixelButton&,int role,const std::string& identity);
void verifyRecentCardAction(PixelButton&,const Skin&);
// Compact large-card geometry shared by the card painter and grid layout.
struct RecentCardLayout {
 static constexpr int inset=6,gap=6,gridGap=2,previewHeight=80,textHeight=22;
 static constexpr int height=2*inset+previewHeight+gap+textHeight;
};
class RecentOpenButton final:public PixelButton {
 friend class RecentProjectsPane;
 recent::PreviewQueue::Value preview_;os::SurfaceRef image_;
 struct FittedText {std::u32string source,visible;std::vector<int> advances;int width=-1;};
 std::array<FittedText,4> textCache_;
 std::string timeSource_;int timeLocale_=-1;std::u32string timeText_;
 std::u32string message(const char* key)const{return preferenceMessage(const_cast<RecentOpenButton&>(*this),unicodeText(key));}
 std::u32string formatMessage(const char* key,const char32_t* marker,const std::u32string& value)const{auto text=message(key);const auto at=text.find(marker);if(at!=std::u32string::npos)text.replace(at,std::char_traits<char32_t>::length(marker),value);return text;}
 std::u32string displayTime(){const auto language=preferencesLanguage(*this);const int locale=language?language->locale:0;if(timeLocale_!=locale||timeSource_!=recoveryRecord.updatedAt){static const char* locales[]{"zh-CN","en-US","ja-JP","ko-KR","fr-FR","de-DE","es-ES","pt-BR","ru-RU"};const double time=recovery::displayTimestamp(recoveryRecord.updatedAt);timeText_=time>0?unicodeText(ProjectInformationFormat(locales[std::clamp(locale,0,8)],{},"MMddjjmm").dateMilliseconds(time)):message("home.unknownTime");timeLocale_=locale;timeSource_=recoveryRecord.updatedAt;}return timeText_;}
 std::u32string cardName()const{return recovery?formatMessage("home.recoveryTitle",U"{name}",unicodeText(recoveryRecord.name)):concealed?message("home.hiddenProject"):unicodeText(folder?std::filesystem::u8path(project.path).filename().u8string():gallery?std::filesystem::u8path(project.path).stem().u8string():recent::baseName(project.path));}
 std::u32string cardDetail()const{if(concealed)return message("home.hiddenProjectDetail");if(recovery&&preview_&&!preview_->error.empty())return message("home.recoveryDescription");if(!error.empty()||preview_&&!preview_->error.empty())return message("home.previewReadFailed");if(preview_&&preview_->width>0&&preview_->height>0)return unicodeText(std::to_string(preview_->width)+" x "+std::to_string(preview_->height)+" · ")+message(preview_->colorMode=="indexed"?"colorMode.indexed":preview_->colorMode=="grayscale"?"colorMode.grayscale":"colorMode.rgba");return message("home.readingPreview");}

 const std::u32string& fitText(std::size_t slot,const std::u32string& text,int width){
  auto& cache=textCache_[slot];
  if(cache.advances.empty()||cache.source!=text){cache.source=text;cache.advances.clear();cache.advances.push_back(0);for(auto c:text)cache.advances.push_back(cache.advances.back()+font_.measure(std::u32string(1,c)));cache.width=-1;}
  width=std::max(0,width);if(cache.width!=width){cache.width=width;const auto end=std::upper_bound(cache.advances.begin(),cache.advances.end(),width);cache.visible=cache.source.substr(0,std::size_t(end-cache.advances.begin()-1));}
  return cache.visible;
 }


public:recent::Project project;bool concealed=false,gallery=false,folder=false,recovery=false;project::RecoveryRecord recoveryRecord;int retentionDays=7;std::string error;int density=1,actionInset=0;std::function<void()> middle;
 RecentOpenButton(const PixelFont& f,const Skin& s,std::function<void()> open):PixelButton(f,s,U"",std::move(open)){}
 void setPreview(recent::PreviewQueue::Value value){
  if(value==preview_)return;preview_=std::move(value);image_.reset();
  // Recycled visible rows often exchange the very same immutable thumbnails.
  // Keep a small display cache so scrolling does not upload them again.
  struct Image {std::weak_ptr<const recent::Preview> source;os::SurfaceRef surface;std::size_t bytes;};
  static std::vector<Image> images;
  images.erase(std::remove_if(images.begin(),images.end(),[](const auto& image){return image.source.expired();}),images.end());
  if(preview_&&preview_->error.empty()&&!preview_->pixels.empty()){
   for(const auto& cached:images)if(cached.source.lock()==preview_){image_=cached.surface;break;}
   if(!image_){
    image_=os::instance()->makeRgbaSurface(preview_->previewWidth,preview_->previewHeight);
    if(image_){
     {os::SurfaceLock lock(image_.get());for(int y=0;y<preview_->previewHeight;++y)for(int x=0;x<preview_->previewWidth;++x){auto p=preview_->pixels[std::size_t(y)*preview_->previewWidth+x];image_->putPixel(gfx::rgba(p&255,(p>>8)&255,(p>>16)&255,p>>24),x,y);}}
     image_->setImmutable();const auto bytes=std::size_t(preview_->previewWidth)*preview_->previewHeight*4;
     std::size_t retained=bytes;for(const auto& image:images)retained+=image.bytes;
     while(!images.empty()&&(images.size()>=32||retained>16*1024*1024)){retained-=images.front().bytes;images.erase(images.begin());}
     if(bytes<=16*1024*1024)images.push_back({preview_,image_,bytes});
    }
   }
  }
  invalidate();
 }

 bool hasPreview()const{return bool(image_);}
 void smokeTextFit(){
  for(const auto& text:std::vector<std::u32string>{U"",U"工程 MoonSprite 路径",U"\U0010ffff test",std::u32string(256,U'长')}){
   for(int width:{-1,0,1,10,73,240,100000}){auto expected=text;while(!expected.empty()&&font_.measure(expected)>width)expected.pop_back();if(fitText(0,text,width)!=expected||fitText(0,text,width)!=expected)throw std::runtime_error("Recent card cached text differs from original clipping");}
  }
  const auto expected=fitText(1,U"changed",40);if(fitText(0,U"changed",40)!=expected)throw std::runtime_error("Recent card text cache slot mismatch");
  const std::u32string longPath(8192,U'长');const auto clipped=fitText(0,longPath,73);for(int i=0;i<100;++i)if(fitText(0,longPath,73)!=clipped)throw std::runtime_error("Recent card long text cache unstable");
 }

 bool onProcessMessage(ui::Message* msg)override{if(msg->type()==ui::kMouseUpMessage){auto m=static_cast<ui::MouseMessage*>(msg);if(m->button()==ui::kButtonMiddle&&bounds().contains(m->position())&&(!paletteViewport||paletteViewport().contains(m->position()))){if(middle)middle();return true;}}return PixelButton::onProcessMessage(msg);}
 void onPaint(ui::PaintEvent& ev)override{
 PixelButton::onPaint(ev);auto& g=*ev.graphics();PhysicalViewportClip clip(g,paletteViewport?std::optional<gfx::Rect>(paletteViewport().offset(-bounds().origin())):std::nullopt);UiPaintScale scale(g);auto r=uiLogical(clientBounds());g.saveClip();g.clipRect({r.x+1,r.y+1,std::max(0,r.w-2),std::max(0,r.h-2)});
 if(density!=2)r.w=std::max(1,r.w-actionInset);
 const auto name=cardName();const auto path=recovery?formatMessage("home.lastSaved",U"{time}",displayTime()):concealed?U"********":unicodeText(project.path);
 if(density==0){const int nameWidth=std::max(0,(r.w-12-UiSpacing::group)*42/100),pathX=r.x+6+nameWidth+UiSpacing::group,pathWidth=std::max(0,r.x2()-6-pathX),y=r.y+(r.h-10)/2;g.saveClip();g.clipRect({r.x+6,r.y,nameWidth,r.h});font_.draw(g,fitText(0,name,nameWidth),r.x+6,y,skin_["text"]);g.restoreClip();g.saveClip();g.clipRect({pathX,r.y,pathWidth,r.h});font_.draw(g,fitText(1,path,pathWidth),pathX,y,skin_["muted"]);g.restoreClip();g.restoreClip();return;}
 gfx::Rect box=density==2?gfx::Rect(r.x+RecentCardLayout::inset,r.y+RecentCardLayout::inset,std::max(1,r.w-2*RecentCardLayout::inset),std::min(RecentCardLayout::previewHeight,std::max(1,r.w-2*RecentCardLayout::inset)*2/3)):gfx::Rect(r.x+RecentCardLayout::inset,r.y+(r.h-std::min(48,r.h-2*RecentCardLayout::inset))/2,64,std::min(48,r.h-2*RecentCardLayout::inset));
 for(int y=box.y;y<box.y2();y+=4)for(int x=box.x;x<box.x2();x+=4)g.fillRect((((x-box.x)/4+(y-box.y)/4)&1)?skin_["checkerA"]:skin_["checkerB"],{x,y,std::min(4,box.x2()-x),std::min(4,box.y2()-y)});
 if(!concealed&&image_){const double zoom=std::max(double(box.w)/image_->width(),double(box.h)/image_->height());const int w=std::max(1,int(std::lround(image_->width()*zoom))),h=std::max(1,int(std::lround(image_->height()*zoom)));g.saveClip();g.clipRect(box);ui::Paint paint;paint.blendMode(os::BlendMode::SrcOver);g.drawSurface(image_.get(),{0,0,image_->width(),image_->height()},{box.x+(box.w-w)/2,box.y+(box.h-h)/2,w,h},os::Sampling(),&paint);g.restoreClip();}else if(!concealed&&recovery&&(!preview_||preview_->error.empty()))drawProgressGlyph(*this,g,skin_,{box.x+(box.w-22)/2,box.y+(box.h-22)/2,22,22},[this]{return recovery&&!concealed&&!image_&&(!preview_||preview_->error.empty());});else if(iconSkin)iconSkin->draw(g,concealed?"eyeOff":"image",{box.x+(box.w-15)/2,box.y+(box.h-15)/2,15,15},true);
 const auto detail=cardDetail();
 const int x=density==2?r.x+RecentCardLayout::inset:box.x2()+RecentCardLayout::gap,y=density==2?box.y2()+RecentCardLayout::gap:r.y+(r.h-(recovery?46:34))/2,w=r.x2()-x-RecentCardLayout::inset;font_.draw(g,fitText(0,name,w),x,y,skin_["text"]);font_.draw(g,fitText(2,detail,w),x,y+12,skin_["muted"]);if(density!=2)font_.draw(g,fitText(1,path,w),x,y+24,skin_["muted"]);if(recovery){const auto days=recovery::remainingDays(recovery::displayTimestamp(recoveryRecord.updatedAt),retentionDays,double(recent::now()));font_.draw(g,fitText(3,formatMessage("home.recoveryDaysRemaining",U"{days}",unicodeText(std::to_string(static_cast<long long>(std::min(days,9e15))))),w),x,y+36,skin_["muted"]);}g.restoreClip();
 }

};
class RecentReorderButton final:public PixelButton {
 bool dragging_=false;
public:std::function<void(gfx::Point)> begin,move;std::function<void(gfx::Point,bool)> end;
 RecentReorderButton(const PixelFont& f,const Skin& s):PixelButton(f,s,U"",[]{}){}
 bool onProcessMessage(ui::Message* msg)override{if(auto mouse=dynamic_cast<ui::MouseMessage*>(msg)){if(msg->type()==ui::kMouseDownMessage&&isEnabled()&&mouse->left()&&bounds().contains(mouse->position())&&(!paletteViewport||paletteViewport().contains(mouse->position()))){dragging_=true;captureMouse();if(begin)begin(mouse->position());return true;}if(msg->type()==ui::kMouseMoveMessage&&dragging_&&hasCapture()){if(move)move(mouse->position());return true;}if(msg->type()==ui::kMouseUpMessage&&dragging_){dragging_=false;if(hasCapture())releaseMouse();if(end)end(mouse->position(),false);return true;}}if(msg->type()==ui::kFocusLeaveMessage&&dragging_){dragging_=false;if(hasCapture())releaseMouse();if(end)end(bounds().center(),true);}return PixelButton::onProcessMessage(msg);}
};
class RecentProjectsPane final:public ui::Widget {
 const PixelFont& font_;const Skin& skin_;const Skin& icons_;PixelScrollBar* bar_;int scroll_=0,density_=1;bool hidden_=false,active_=false,gallery_=false,folder_=false;std::string dragging_;bool removePending_=false;ui::Display* dragDisplay_=nullptr;ui::UILayerRef dragLayer_;gfx::Point dragOffset_;std::vector<recent::Project> values_;std::map<std::string,std::string> errors_;
 recent::PreviewQueue queue_;std::map<std::string,recent::PreviewQueue::Value> previews_;std::filesystem::path cacheDirectory_;ui::Timer previewTimer_{32,this};
 ui::TooltipManager tips_;
 bool recovery_=false;int retentionDays_=7;std::map<std::string,project::RecoveryRecord> recoveryRecords_;
 int rowHeight()const{return recovery_?62:density_==0?24:density_==1?56:RecentCardLayout::height;}int rowStep()const{return rowHeight()+(density_==2?RecentCardLayout::gridGap:-1);}int columns()const{return density_==2?std::clamp(bounds().w/(128*uiScale),1,4):1;}
 void requestPreviews(bool force=false){if(!active_)return;std::vector<recent::Project> visible;for(auto i:rowIndices_)if(i<values_.size())visible.push_back(values_[i]);queue_.request(visible,cacheDirectory_,force);}
 void collect(){auto results=queue_.take();if(results.empty())return;for(auto& r:results)previews_[r.key]=std::move(r.value);layout();invalidate();}
 struct Row {RecentOpenButton* open;PixelButton *pin,*remove;RecentReorderButton* move;gfx::Rect card;};std::vector<Row> rows_;std::vector<std::size_t> rowIndices_;
 void layout(bool rebind=true){
  const auto r=bounds();const int cols=columns(),gap=(density_==2?RecentCardLayout::gridGap:-1)*uiScale,pad=0;
  const int total=values_.empty()?0:2*pad+((int(values_.size())+cols-1)/cols)*rowStep()*uiScale-gap;
  scroll_=std::clamp(scroll_,0,std::max(0,total-r.h));const int width=std::max(1,r.w-(total>r.h?6*uiScale:0)),cardWidth=std::max(1,(width-2*pad-(cols-1)*gap)/cols);
  const std::size_t first=std::size_t(std::max(0,(scroll_-pad)/(rowStep()*uiScale)))*cols,limit=std::min(values_.size(),first+std::size_t((std::max(0,r.h)/(rowStep()*uiScale)+3)*cols));
  const auto previousIndices=rowIndices_;
  rowIndices_.clear();for(auto i=first;i<limit;++i)rowIndices_.push_back(i);ensureRows(rowIndices_.size());
  std::set<std::string> keep;for(auto i:rowIndices_)keep.insert(recent::previewKey(values_[i]));for(auto i=previews_.begin();i!=previews_.end();)if(!keep.count(i->first))i=previews_.erase(i);else ++i;
  for(std::size_t slot=0;slot<rows_.size();++slot){
   auto& row=rows_[slot];const bool exists=slot<rowIndices_.size();
   if(!exists){row.open->setVisible(false);row.open->setPreview({});continue;}
   const auto i=rowIndices_[slot];const gfx::Rect b(r.x+pad+int(i%cols)*(cardWidth+gap),r.y+pad+int(i/cols)*rowStep()*uiScale-scroll_,cardWidth,rowHeight()*uiScale);row.card=b;
   row.open->paletteViewport=[this]{return bounds();};row.open->setBounds(b);row.open->setEnabled(isEnabled());row.open->setVisible(active_&&r.intersects(b));
   const bool bind=rebind||slot>=previousIndices.size()||previousIndices[slot]!=i;
   if(bind){
   if(auto language=preferencesLanguage(*this))row.open->setProperty(language);
   const auto& item=values_[i];bindRecentCardAction(*row.pin,0,item.path);bindRecentCardAction(*row.remove,recovery_?3:2,item.path);bindRecentCardAction(*row.move,4,item.path);
   row.open->setSelected(item.path==dragging_);row.open->project=item;row.open->recovery=recovery_;row.open->retentionDays=retentionDays_;
   if(recovery_){auto it=recoveryRecords_.find(item.path);row.open->recoveryRecord=it==recoveryRecords_.end()?project::RecoveryRecord{}:it->second;}
   row.open->gallery=gallery_;row.open->folder=folder_;row.open->density=density_;row.open->concealed=hidden_;
   const auto error=errors_.find(item.path);row.open->error=error==errors_.end()?std::string{}:error->second;
   auto preview=previews_.find(recent::previewKey(item));row.open->setPreview(preview==previews_.end()?recent::PreviewQueue::Value{}:preview->second);row.pin->active=item.pinned;row.remove->icon="delete";
   }
   // Recent rows always reserve the same pin/move lane, including failed files.
   // Gallery deletion and recovery discard retain their separate legacy actions.
   const bool pinShown=!recovery_&&density_!=2,removeShown=!folder_&&(recovery_||gallery_),moveShown=!recovery_&&!gallery_&&density_!=2;
   const int actionCount=int(pinShown)+int(removeShown)+int(moveShown);row.open->actionInset=actionCount?3+actionCount*(UiSpacing::iconSize+UiSpacing::related):0;
   int actionX=b.x2()-row.open->actionInset*uiScale;
   for(auto entry:std::array<std::pair<PixelButton*,bool>,3>{{{row.pin,pinShown},{row.remove,removeShown},{row.move,moveShown}}}){
    auto action=entry.first;action->paletteViewport=[this]{return bounds();};
    if(entry.second){action->setBounds({actionX,b.y+(b.h-UiSpacing::iconSize*uiScale)/2,UiSpacing::iconSize*uiScale,UiSpacing::iconSize*uiScale});actionX+=(UiSpacing::iconSize+UiSpacing::related)*uiScale;}
    action->setEnabled(isEnabled());action->setVisible(entry.second&&r.intersects(action->bounds()));
   }
   if(bind){
   const auto& item=values_[i];
   auto message=[this](const char* key){return preferenceMessage(*this,unicodeText(key));};const auto name=recovery_?unicodeText(row.open->recoveryRecord.name):unicodeText(recent::baseName(item.path));
   auto named=[&](const char* key){auto value=message(key);const auto at=value.find(U"{name}");if(at!=std::u32string::npos)value.replace(at,6,name);return value;};
   tips_.addTooltipFor(row.open,recovery_?utf8Text(named("home.restoreProject")):hidden_?utf8Text(message("home.hiddenProjectDetail")):item.path);
   tips_.addTooltipFor(row.pin,utf8Text(named(item.pinned?"home.unpinProject":"home.pinProject")));tips_.addTooltipFor(row.remove,utf8Text(message(recovery_?"home.discardRecoveryHint":"home.deleteProject")));tips_.addTooltipFor(row.move,utf8Text(message("home.reorderHint")));
   }
  }
  bar_->setBounds({r.x2()-7*uiScale,r.y,7*uiScale,r.h});bar_->configure(total,r.h,scroll_);bar_->wheelStep=rowStep()*uiScale;bar_->setVisible(active_&&total>r.h);if(rebind||previousIndices!=rowIndices_)requestPreviews();
 }
 void ensureRows(std::size_t count){while(rows_.size()<count){const auto slot=rows_.size();auto row=Row{};auto index=[this,slot]{return slot<rowIndices_.size()?rowIndices_[slot]:values_.size();};row.open=new RecentOpenButton(font_,skin_,[this,index]{auto i=index();if(i<values_.size()&&open)open(values_[i].path,false);});row.open->middle=[this,index]{auto i=index();if(!recovery_&&i<values_.size()&&open)open(values_[i].path,true);};row.open->context=[this,index]{auto i=index();if(!recovery_&&i<values_.size()&&folder)folder(values_[i].path);};row.pin=new PixelButton(font_,skin_,U"",[this,index]{auto i=index();if(i<values_.size()&&pin)pin(values_[i].path);});row.remove=new PixelButton(font_,skin_,U"",[this,index]{auto i=index();if(i<values_.size()&&remove)remove(values_[i].path);});row.move=new RecentReorderButton(font_,skin_);row.move->begin=[this,index,slot](gfx::Point point){auto i=index();if(!gallery_&&i<values_.size()){dragging_=values_[i].path;rows_[slot].open->setSelected(true);startDragVisual(rows_[slot],point);}};row.move->move=[this](gfx::Point p){moveDragVisual(p);dragMove(p);};row.move->end=[this](gfx::Point p,bool cancel){const auto path=dragging_;const bool outside=!cancel&&!bounds().contains(p);clearDragVisual();dragging_.clear();removePending_=false;for(auto& row:rows_)row.open->setSelected(false);invalidate();if(outside){if(remove)remove(path);}else if(reordered){std::vector<std::string> order;for(const auto& v:values_)order.push_back(v.path);reordered(std::move(order));}};row.pin->icon="pin";row.remove->icon="close";row.move->icon="move";for(auto button:{static_cast<PixelButton*>(row.open),row.pin,row.remove,static_cast<PixelButton*>(row.move)}){button->iconSkin=&icons_;if(button!=row.open){button->skinStyle="icon_button";row.open->addChild(button);}else addChild(button);}rows_.push_back(row);}}
 void clearDragVisual(){if(dragDisplay_&&dragLayer_)dragDisplay_->removeLayer(dragLayer_);dragLayer_.reset();dragDisplay_=nullptr;}
 void startDragVisual(Row& row,gfx::Point point){
  clearDragVisual();if(!display())return;
  const auto box=row.open->bounds();auto surface=os::instance()->makeRgbaSurface(box.w,box.h);surface->clear();
  const auto viewport=row.open->paletteViewport;row.open->paletteViewport={};
  {ui::Graphics graphics(surface);ui::PaintEvent event(row.open,&graphics);row.open->onPaint(event);}
  row.open->paletteViewport=viewport;
  for(auto action:{row.pin,row.remove,static_cast<PixelButton*>(row.move)})if(action->isVisible()){
   const auto prior=action->paletteViewport;action->paletteViewport={};
   {const auto offset=action->bounds().origin()-box.origin();ui::Graphics graphics(nullptr,surface,offset.x,offset.y);ui::PaintEvent event(action,&graphics);action->onPaint(event);}
   action->paletteViewport=prior;
  }
  dragDisplay_=display();dragOffset_=point-box.origin();dragLayer_=ui::UILayer::Make();dragLayer_->setSurface(surface);dragLayer_->setPosition(box.origin());os::Paint paint;paint.blendMode(os::BlendMode::SrcOver);dragLayer_->setPaint(paint);dragDisplay_->addLayer(dragLayer_);
 }
 void moveDragVisual(gfx::Point point){if(!dragDisplay_||!dragLayer_)return;dragDisplay_->dirtyRect(dragLayer_->bounds());dragLayer_->setPosition(point-dragOffset_);dragDisplay_->dirtyRect(dragLayer_->bounds());}
 void dragMove(gfx::Point point){
  const bool outside=!bounds().contains(point);if(removePending_!=outside){removePending_=outside;invalidate();}if(outside)return;
  auto source=std::find_if(values_.begin(),values_.end(),[&](const auto& v){return v.path==dragging_;});
  auto hit=std::find_if(rows_.begin(),rows_.end(),[&](const Row& row){return row.open->isVisible()&&row.card.contains(point);});
  if(source==values_.end()||hit==rows_.end())return;const auto slot=std::size_t(hit-rows_.begin());if(slot>=rowIndices_.size())return;
  const auto target=rowIndices_[slot];if(target>=values_.size()||values_[target].pinned!=source->pinned)return;
  const auto targetPath=values_[target].path;if(targetPath==dragging_)return;
  const bool after=density_==2?point.x>=hit->card.center().x:point.y>=hit->card.center().y;
  auto item=*source;values_.erase(source);auto at=std::find_if(values_.begin(),values_.end(),[&](const auto& v){return v.path==targetPath;});if(at==values_.end())return;if(after)++at;values_.insert(at,std::move(item));layout();invalidate();
 }

public:
 std::function<void(const std::string&,bool)> open;std::function<void(const std::string&)> pin,remove,folder;std::function<void(std::vector<std::string>)> reordered;std::function<void(int)> densityChanged;
 RecentProjectsPane(const PixelFont& f,const Skin& s,const Skin& icons):ui::Widget(ui::kGenericWidget),font_(f),skin_(s),icons_(icons){setTransparent(true);setFocusStop(true);bar_=new PixelScrollBar(s,true);addChild(bar_);bar_->changed=[this](int value){scroll_=value;layout(false);invalidate();};previewTimer_.Tick.connect([this]{collect();});}
 void setRecoveries(const std::vector<project::RecoveryRecord>& records,const std::filesystem::path& directory,int days){
  bool same=retentionDays_==days&&records.size()==values_.size();if(same)for(std::size_t i=0;i<records.size();++i){auto found=recoveryRecords_.find(values_[i].path);if(found==recoveryRecords_.end()||found->second.id!=records[i].id||found->second.name!=records[i].name||found->second.updatedAt!=records[i].updatedAt){same=false;break;}}if(same)return;
  std::vector<recent::Project> values;std::map<std::string,project::RecoveryRecord> next;
  for(const auto& record:records){if(!project::isSafeRecoveryId(record.id))continue;auto path=(directory/std::filesystem::u8path(record.id+".moonsprite")).u8string();values.push_back({path,0,false,std::string("recovery\0",9)+record.id+std::string(1,'\0')+record.updatedAt});next.emplace(path,record);}
  recoveryRecords_=std::move(next);retentionDays_=days;setProjects(values,{},false);layout();invalidate();
 }
 void setRecovery(bool value){if(recovery_==value)return;recovery_=value;scroll_=0;layout();invalidate();}
 void setFolder(bool value){if(folder_==value)return;folder_=value;layout();invalidate();}
 void setGallery(bool value){if(gallery_==value)return;gallery_=value;scroll_=0;layout();}
 void setProjects(const std::vector<recent::Project>& values,const std::map<std::string,std::string>& errors,bool hidden){bool same=values.size()==values_.size()&&errors==errors_&&hidden==hidden_;if(same)for(std::size_t i=0;i<values.size();++i)if(values[i].path!=values_[i].path||values[i].lastOpened!=values_[i].lastOpened||values[i].pinned!=values_[i].pinned||values[i].previewIdentity!=values_[i].previewIdentity){same=false;break;}if(same)return;values_=values;errors_=errors;hidden_=hidden;layout();invalidate();}
 void onResize(ui::ResizeEvent& ev)override{setBoundsQuietly(ev.bounds());layout();}
 void setDensity(int value){value=recovery_?1:std::clamp(value,0,2);if(density_==value)return;density_=value;scroll_=0;layout();invalidate();}
 int density()const{return density_;}
 ~RecentProjectsPane(){clearDragVisual();previewTimer_.stop();}
 void setCacheDirectory(std::filesystem::path directory){cacheDirectory_=std::move(directory);}
 void setActive(bool active){if(active_==active)return;if(!active){clearDragVisual();dragging_.clear();}active_=active;if(active_){requestPreviews();previewTimer_.start();}else{queue_.cancel();previewTimer_.stop();}layout();}
 void reloadPreviews(){requestPreviews(true);}
 void smokeTextFit(){ensureRows(1);rows_[0].open->smokeTextFit();}
 void smokeLanguage(std::shared_ptr<PreferencesLanguage> language){RecentOpenButton card(font_,skin_,[]{});card.setProperty(language);card.project.path="C:/art/visible.moonsprite";card.concealed=true;if(card.cardName()!=preferenceMessage(card,U"home.hiddenProject")||card.cardDetail()!=preferenceMessage(card,U"home.hiddenProjectDetail"))throw std::runtime_error("Card concealed locale");card.concealed=false;card.error="fixture";if(card.cardDetail()!=preferenceMessage(card,U"home.previewReadFailed"))throw std::runtime_error("Card failed locale");card.error.clear();auto preview=std::make_shared<recent::Preview>();preview->width=32;preview->height=16;preview->colorMode="indexed";card.setPreview(preview);if(card.cardDetail()!=U"32 x 16 · "+preferenceMessage(card,U"colorMode.indexed"))throw std::runtime_error("Card color mode locale");card.recovery=true;card.recoveryRecord.name="Owned recovery";card.recoveryRecord.updatedAt="0";if(card.cardName().find(U"Owned recovery")==std::u32string::npos||card.displayTime()!=preferenceMessage(card,U"home.unknownTime"))throw std::runtime_error("Card recovery locale");}

 void smokeRowActions(){if(density_!=2&&!values_.empty()){const auto edge=rows_.front().card.x2();if(bar_->isVisible()){if(edge!=bar_->bounds().x+uiScale)throw std::runtime_error("Recent scrollbar and row lost shared pixel");}else if(edge!=bounds().x2())throw std::runtime_error("Hidden recent scrollbar retained empty lane");}for(const auto& row:rows_)if(row.open->isVisible()){if(row.open->bounds()!=row.card)throw std::runtime_error("Project background does not contain its action lane");for(auto action:{row.pin,row.remove,static_cast<PixelButton*>(row.move)})if(action->isVisible()){if(!row.open->bounds().contains(action->bounds()))throw std::runtime_error("Project action escaped its row");const auto visible=action->bounds()&bounds();if(!visible.isEmpty()&&pick(visible.center())!=action)throw std::runtime_error("Project row intercepts action hit");}}}
 void smokeDrag(std::size_t i,gfx::Point destination,bool cancel=false,std::function<void()> held={}){auto action=rows_.at(smokeSlot(i)).move;if(!action->isVisible()||pick(action->bounds().center())!=action)throw std::runtime_error("Move action not reachable");auto send=[&](ui::MessageType type,gfx::Point point){ui::MouseMessage event(type,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,point);event.setDisplay(display());return action->onProcessMessage(&event);};if(!send(ui::kMouseDownMessage,action->bounds().center())||!action->hasCapture())throw std::runtime_error("Move action failed to capture");if(!dragLayer_||!dragDisplay_||!rows_.at(smokeSlot(i)).open->isSelected())throw std::runtime_error("Move lost pressed source or floating row");send(ui::kMouseMoveMessage,destination);if(!dragLayer_||dragLayer_->position()!=destination-dragOffset_)throw std::runtime_error("Floating row does not follow pointer");if(held)held();if(cancel){ui::Message event(ui::kFocusLeaveMessage);action->onProcessMessage(&event);}else send(ui::kMouseUpMessage,destination);if(action->hasCapture()||dragLayer_||dragDisplay_)throw std::runtime_error("Move action retained capture or floating row");}
 void smokeStationaryRemove(){
  const auto savedValues=values_;const auto savedRemove=remove;const bool savedRecovery=recovery_,savedGallery=gallery_,savedFolder=folder_;const int savedDensity=density_,savedScroll=scroll_;
  recovery_=true;gallery_=folder_=false;density_=1;scroll_=0;values_={{"first",0,false},{"second",0,false},{"third",0,false}};int deleted=0;
  remove=[&](const std::string& path){if(values_.empty()||values_.front().path!=path)throw std::runtime_error("Stationary delete targeted stale identity");values_.erase(values_.begin());++deleted;layout();};layout();
  const auto point=rows_.front().remove->bounds().center();for(int i=0;i<2;++i){auto target=pick(point);if(target!=rows_.front().remove)throw std::runtime_error("Replacement delete lost physical hit");for(auto type:{ui::kMouseDownMessage,ui::kMouseUpMessage}){ui::MouseMessage event(type,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,point);event.setDisplay(display());target->sendMessage(&event);}}
  values_=savedValues;remove=savedRemove;recovery_=savedRecovery;gallery_=savedGallery;folder_=savedFolder;density_=savedDensity;scroll_=savedScroll;layout();if(deleted!=2)throw std::runtime_error("Stationary replacement delete requires mouse movement");
 }
 void smokeActionMotion(){if(rows_.empty())throw std::runtime_error("Recent action fixture has no rows");for(auto action:{rows_[0].pin,rows_[0].remove,static_cast<PixelButton*>(rows_[0].move)})if(action->isVisible())verifyRecentCardAction(*action,skin_);}
 bool smokePreview(std::size_t i){collect();return rows_.at(smokeSlot(i)).open->hasPreview();}
 gfx::Rect smokeCard(std::size_t i)const{return rows_.at(smokeSlot(i)).card;}

 bool onProcessMessage(ui::Message* msg)override{if(msg->type()==ui::kMouseWheelMessage){auto mouse=static_cast<ui::MouseMessage*>(msg);if((mouse->ctrlPressed()||mouse->cmdPressed())&&!recovery_){const int next=std::clamp(density_+(mouse->wheelDelta().y<0?1:-1),0,2);setDensity(next);if(densityChanged)densityChanged(next);return true;}auto event=*mouse;event.setRecipient(bar_);return bar_->sendMessage(&event);}if(msg->type()==ui::kKeyDownMessage){const auto code=static_cast<ui::KeyMessage*>(msg)->scancode();if(code==ui::kKeyUp||code==ui::kKeyDown||code==ui::kKeyPageUp||code==ui::kKeyPageDown){scroll_+=(code==ui::kKeyUp||code==ui::kKeyPageUp?-1:1)*(code==ui::kKeyUp||code==ui::kKeyDown?rowStep()*uiScale:bounds().h);layout(false);invalidate();return true;}}return ui::Widget::onProcessMessage(msg);}
 void onPaint(ui::PaintEvent& ev)override{if(!removePending_)return;auto& g=*ev.graphics();UiPaintScale scale(g);const auto r=uiLogical(clientBounds());font_.draw(g,preferenceMessage(*this,U"home.removeRecentHint"),r.x+3,r.y+3,skin_["text"]);}
 std::size_t smokeSlot(std::size_t i)const{auto it=std::find(rowIndices_.begin(),rowIndices_.end(),i);if(it==rowIndices_.end())throw std::out_of_range("Card not in viewport");return std::size_t(it-rowIndices_.begin());}
 void smokeScrollTo(int value){scroll_=value;layout();}std::size_t controlRows()const{return rows_.size();}
 PixelScrollBar* smokeScrollBar()const{return bar_;}int smokeScroll()const{return scroll_;}
 std::size_t count()const{return values_.size();}void smokePin(std::size_t i){rows_.at(smokeSlot(i)).pin->Click();}void smokeRemove(std::size_t i){rows_.at(smokeSlot(i)).remove->Click();}void smokeOpen(std::size_t i){rows_.at(smokeSlot(i)).open->Click();}
};
}
