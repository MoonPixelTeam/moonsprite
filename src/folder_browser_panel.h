#pragma once
#include "native_widgets.h"
#include "canvas_renderer.h"
#include "native_repaint_profile.h"
#include "dialog_background.h"
#include "ui/message_loop.h"
#include "recent_preview_queue.h"
#include "floating_panel_geometry.h"
#include "ui/timer.h"
#include "ui/tooltips.h"
#include "ui/paint.h"
#include "ui/message.h"
#include "ui/resize_event.h"
#include "os/sampling.h"
#include "os/surface.h"
#include "os/system.h"
#include <unordered_map>
#include <optional>
#include <cwctype>
#include <future>
#include <fstream>
#include <set>
#include <utility>
namespace moon {
class FolderBrowserPanel:public ui::Widget {
 struct Entry {
  std::filesystem::path path;
  bool folder=false,parent=false;
  std::string pathText,previewIdentity;
  std::u32string caption;
 };
 struct Scan {std::filesystem::path path;std::vector<Entry> entries;std::string error;};
 class Card:public PixelButton {
  const Skin& icons_;os::SurfaceRef image_;recent::PreviewQueue::Value preview_;std::u32string label_;int labelWidth_=-1;std::size_t entryIndex_=std::size_t(-1);
 public:
  std::function<bool(ui::Message*)> wheel;std::function<bool(const Entry&,gfx::Point)> fileMenu;std::function<bool()> blocked;
  bool onProcessMessage(ui::Message* msg)override{if(blocked&&blocked()&&(msg->type()==ui::kMouseDownMessage||msg->type()==ui::kMouseUpMessage||msg->type()==ui::kDoubleClickMessage))return true;if(msg->type()==ui::kMouseWheelMessage&&wheel)return wheel(msg);
   if(msg->type()==ui::kMouseDownMessage&&isEnabled()&&fileMenu){
    const auto* mouse=static_cast<ui::MouseMessage*>(msg);
    if(mouse->right()&&!entry.parent&&paletteViewport().contains(mouse->position())&&fileMenu(entry,mouse->position()))return true;
   }
   return PixelButton::onProcessMessage(msg);}
  int density=1;Entry entry;std::string key;Card(const PixelFont& f,const Skin& s,const Skin& icons):PixelButton(f,s,U"",[]{}),icons_(icons){}
  void preview(recent::PreviewQueue::Value value){
   if(preview_==value)return;
   preview_=value;image_.reset();
   struct Cached {std::weak_ptr<const recent::Preview> source;os::SurfaceRef surface;};
   static std::vector<Cached> cache;
   if(value&&!value->pixels.empty()){
    cache.erase(std::remove_if(cache.begin(),cache.end(),[](const auto& item){return item.source.expired();}),cache.end());
    for(const auto& item:cache)if(item.source.lock()==value){image_=item.surface;break;}
    if(!image_){
     image_=os::instance()->makeRgbaSurface(value->previewWidth,value->previewHeight);
     if(image_){
      uploadRgbaRegion(*image_,value->pixels.data(),value->previewWidth,value->previewHeight,value->previewWidth);
      image_->setImmutable();
      if(cache.size()>=128)cache.erase(cache.begin());
      cache.push_back({value,image_});
     }
    }
   }
   invalidate();
  }
  const std::u32string& label(int width){
   if(labelWidth_==width)return label_;
   labelWidth_=width;
   label_=entry.caption;
   if(font_.measure(label_)>width){
    const std::u32string dots=U"…";
    while(!label_.empty()&&font_.measure(label_+dots)>width)label_.pop_back();
    if(!label_.empty())label_+=dots;
   }
   return label_;
  }
  bool bind(const Entry& value,std::size_t index,int mode,bool selected){
   if(entryIndex_==index&&density==mode)return false;
   if(entryIndex_!=index){
    entry=value;
    key=entry.previewIdentity;
    image_.reset();
    preview_.reset();
   }
   entryIndex_=index;
   labelWidth_=-1;
   density=mode;
   active=selected;
   skinStyle=mode==0?"menu-row":"";
   caption=mode==0?entry.caption:U"";
   icon=mode==0?(entry.parent?"up":entry.folder?"folderOpen":"image"):"";
   return true;
  }
  bool hasPreview()const{return bool(preview_);}
  void clear(){entryIndex_=std::size_t(-1);key.clear();image_.reset();preview_.reset();}
  void onPaint(ui::PaintEvent& event)override{
   if(density==0){PixelButton::onPaint(event);return;}auto& g=*event.graphics();PhysicalViewportClip clip(g,paletteViewport?std::optional<gfx::Rect>(paletteViewport().offset(-bounds().origin())):std::nullopt);UiPaintScale scaled(g);auto r=uiLogical(clientBounds());g.fillRect(skin_["background"],r);g.saveClip();g.clipRect({r.x+1,r.y+1,std::max(0,r.w-2),std::max(0,r.h-2)});
   const int edge=density==1?32:48;
   const gfx::Rect box(r.x+(r.w-edge)/2,r.y+4,edge,edge);
   if(active||hasMouse()||isSelected()){const auto color=skin_["accent"];g.fillRect(gfx::rgba(gfx::getr(color),gfx::getg(color),gfx::getb(color),active?55:25),{r.x+2,r.y+2,r.w-4,r.h-4});}
   if(image_){
    for(int y=box.y;y<box.y2();y+=4)for(int x=box.x;x<box.x2();x+=4)g.fillRect((((x-box.x)/4+(y-box.y)/4)&1)?skin_["checkerA"]:skin_["checkerB"],{x,y,std::min(4,box.x2()-x),std::min(4,box.y2()-y)});
    g.saveClip();g.clipRect(box);const double scale=std::max(double(box.w)/image_->width(),double(box.h)/image_->height());const int w=std::max(1,int(image_->width()*scale)),h=std::max(1,int(image_->height()*scale));ui::Paint paint;paint.blendMode(os::BlendMode::SrcOver);g.drawSurface(image_.get(),{0,0,image_->width(),image_->height()},{box.x+(box.w-w)/2,box.y+(box.h-h)/2,w,h},os::Sampling(std::min(preview_->width,preview_->height)>edge*uiScale?
      os::Sampling::Filter::Linear:os::Sampling::Filter::Nearest),&paint);g.restoreClip();
   }else {const char* icon=entry.parent?"up":entry.folder?"folderOpen":"image";const int size=entry.parent?(density==1?15:20):(density==1?24:32);icons_.draw(g,icon,{box.x+(box.w-size)/2,box.y+(box.h-size)/2,size,size},true,255,true);}
   const auto& text=label(r.w-8);font_.draw(g,text,r.x+(r.w-font_.measure(text))/2,box.y2()+2,skin_["text"]);g.restoreClip();
  }
 };
 const PixelFont& font_;const Skin& skin_;const Skin& icons_;std::filesystem::path stateFile_,directory_;std::vector<Entry> entries_;std::vector<Card*> cards_;std::future<Scan> scan_;std::optional<std::filesystem::path> queued_;static recent::Preview loadThumbnail(const recent::Project& record,const std::filesystem::path& cache,const std::function<bool()>& canceled){
  auto result=recent::readFolderCover(record,cache,canceled);if(result.pixels.empty())return result;
  result.png.clear();
  return result;
 }
 recent::PreviewQueue previews_{loadThumbnail};std::set<std::string> pendingPreviews_;std::unordered_map<std::string,recent::PreviewQueue::Value> loaded_;editor::LocalWidgetRect contentBox_,headerBox_;ui::Widget* viewport_;PixelScrollBar* scroll_;std::array<PixelButton*,3> actions_{};std::function<void(ui::Widget&,ui::PaintEvent&,const std::function<void()>&)> composite_;std::function<bool()> blocked_;ui::TooltipManager tips_;ui::Timer timer_{32,this};int offset_=0,density_=1,firstCard_=0,columns_=0;std::size_t cardBindings_=0;bool rebindOnScrollForCheck_=false;std::vector<std::string> selected_;int selectedFileCount_=0;std::string message_;bool laying_=false;
 static bool previewable(const std::filesystem::path& p){auto ext=p.extension().u8string();std::transform(ext.begin(),ext.end(),ext.begin(),[](unsigned char c){return char(std::tolower(c));});return ext==".png"||ext==".gif"||ext==".jpg"||ext==".jpeg"||ext==".bmp"||ext==".webp"||ext==".ico"||ext==".moonsprite"||ext==".ase"||ext==".aseprite"||ext==".psd";}
 void start(std::filesystem::path p){
  queued_.reset();
  message_="正在读取目录…";
  scan_=std::async(std::launch::async,[p,filter=fileFilter]{
   Scan out;out.path=p;
   try{
    struct IndexedEntry {Entry entry;std::wstring sortName;};
    std::vector<IndexedEntry> indexed;
    for(const auto& item:std::filesystem::directory_iterator(p)){
     std::error_code ec;
     const bool folder=item.is_directory(ec);
     if(ec||(!folder&&!item.is_regular_file(ec)))continue;
     const auto& path=item.path();
     auto text=path.u8string();
     if(!folder&&!(filter?filter(path):recent::supported(text)))continue;
     std::string identity;
     if(!folder&&previewable(path)){
      const auto stamp=item.last_write_time(ec);
      identity=text+std::string(1,'\0')+std::to_string(stamp.time_since_epoch().count());
     }
     auto name=path.filename().wstring();
     const auto caption=unicodeText(path.filename().u8string());
     std::transform(name.begin(),name.end(),name.begin(),::towlower);
     indexed.push_back({{path,folder,false,std::move(text),std::move(identity),caption},std::move(name)});
    }
    std::sort(indexed.begin(),indexed.end(),[](const auto& a,const auto& b){
     if(a.entry.folder!=b.entry.folder)return a.entry.folder>b.entry.folder;
     return a.sortName<b.sortName;
    });
    out.entries.reserve(indexed.size()+1);
    if(p.has_parent_path()&&p.parent_path()!=p){
     auto parent=p.parent_path();
     out.entries.push_back({parent,true,true,parent.u8string(),{},U"上一级"});
    }
    for(auto& row:indexed)out.entries.push_back(std::move(row.entry));
   }catch(const std::exception& e){out.error=e.what();}
   return out;
  });
  if(!timer_.isRunning())timer_.start();
  invalidate();
 }
 void poll(){
  if(scan_.valid()&&scan_.wait_for(std::chrono::seconds(0))==std::future_status::ready){
   auto result=scan_.get();
   if(queued_){start(*queued_);return;}
   if(result.error.empty()){
    directory_=std::move(result.path);
    entries_=std::move(result.entries);
    offset_=0;
    selected_.clear();
    selectedFileCount_=0;
    if(selectionChanged)selectionChanged();
    loaded_.clear();
    pendingPreviews_.clear();
    previews_.cancel();
    for(auto card:cards_)card->clear();
    message_=entries_.empty()?"文件夹为空":"";
    save();
   }else message_="无法读取目录："+result.error;
   layout();
  }
  const auto results=previews_.take();
  for(const auto& result:results){
   pendingPreviews_.erase(result.key);
   if(loaded_.size()>=192&&loaded_.find(result.key)==loaded_.end())loaded_.erase(loaded_.begin());
   loaded_[result.key]=result.value;
   for(auto card:cards_)if(card->isVisible()&&card->key==result.key)card->preview(result.value);
  }
  if(pendingPreviews_.empty()){
   if(!results.empty())requestThumbnails();
   if(!scan_.valid()&&pendingPreviews_.empty())timer_.stop();
  }
 }
 bool isSelected(const Entry& entry)const{
  return std::find(selected_.begin(),selected_.end(),entry.pathText)!=selected_.end();
 }
 void select(Card* card,bool extend=false){
  const auto& path=card->entry.pathText;
  if(!extend){selected_.clear();selectedFileCount_=0;}
  const auto found=std::find(selected_.begin(),selected_.end(),path);
  if(found==selected_.end()){
   selected_.push_back(path);
   if(!card->entry.folder)++selectedFileCount_;
  }else{
   selected_.erase(found);
   if(!card->entry.folder)--selectedFileCount_;
  }
  for(auto row:cards_){
   const bool active=isSelected(row->entry);
   if(row->active!=active){row->active=active;if(row->isVisible())row->invalidate();}
  }
  if(selectionChanged)selectionChanged();
 }
 void activate(Card* card){if(card->entry.folder)navigate(card->entry.path);else if(openFile)openFile(card->entry.path);}
 void save(){if(stateFile_.empty())return;std::ofstream out(stateFile_,std::ios::binary);out<<(opened?"1":"0")<<'\n'<<directory_.u8string()<<'\n'<<density_;}
 int rowHeight()const{return density_==0?15:density_==1?52:68;}
 void layout(){
  if(laying_||bounds().isEmpty())return;
  laying_=true;
  const auto r=contentBox_.isEmpty()?bounds():contentBox_.at(bounds().origin());
  const auto header=headerBox_.at(bounds().origin());
  const int scale=uiScale;
  for(int i=0;i<3;++i){
   const gfx::Rect target(header.x2()-(3-i)*14*scale-scale,header.y,15*scale,15*scale);
   if(actions_[i]->bounds()!=target)actions_[i]->setBounds(target);
  }
  const gfx::Rect box(r.x,r.y,r.w,std::max(1,r.h));
  const auto coverage=viewport_->bounds().createUnion(box);
  {
   const ScopedGeometryDamage batch(coverage);
   if(viewport_->bounds()!=box)viewport_->setBounds(box);
   const int gap=(density_==0?0:2)*scale,step=rowHeight()*scale+gap;
   auto columns=[&](int width){return density_==0?1:std::max(1,(width+2*scale)/((density_==1?52:68)*scale+2*scale));};
   auto height=[&](int cols){return entries_.empty()?0:((int(entries_.size())+cols-1)/cols)*step-gap;};
   int cols=columns(box.w);
   const bool bar=height(cols)>box.h;
   if(bar)cols=columns(box.w-6*scale);
   const int total=height(cols);
   offset_=std::clamp(offset_,0,std::max(0,total-box.h));
   scroll_->setVisible(bar);
   const gfx::Rect track(box.x2()-7*scale,box.y,7*scale,box.h);
   if(scroll_->bounds()!=track)scroll_->setBounds(track);
   scroll_->configure(total,box.h,offset_);
   scroll_->wheelStep=step;
   const int cell=(box.w-(bar?6*scale:0)-(cols-1)*gap)/cols;
   const int first=offset_/step*cols;
   const int count=std::max(0,std::min(int(entries_.size())-first,((box.h+step-1)/step+1)*cols));
   // Grid cards keep their uploaded thumbnails as they cross the viewport.
   // Compact rows can rebind their precomputed text in place.
   const int shift=first-firstCard_;
   if(density_!=0&&!rebindOnScrollForCheck_&&cols==columns_&&shift&&std::abs(shift)<int(cards_.size())){
    const int start=shift>0?shift:int(cards_.size())+shift;
    std::rotate(cards_.begin(),cards_.begin()+start,cards_.end());
   }
   firstCard_=first;
   columns_=cols;
   for(int slot=0;slot<count;++slot){
    if(slot>=int(cards_.size())){
     auto* card=new Card(font_,skin_,icons_);
     card->blocked=blocked_;
     card->Click.connect([this,card]{select(card,multipleFiles&&(GetKeyState(VK_CONTROL)&0x8000)&&!card->entry.folder);});
     card->doubleClick=[this,card]{activate(card);};
     card->doubleClickLeftOnly=true;
     card->fileMenu=[this](const Entry& entry,gfx::Point position){
      if(!fileContext)return false;
      fileContext(entry.path,entry.folder,position);
      return true;
     };
     card->wheel=[this](ui::Message* msg){return onProcessMessage(msg);};
     card->paletteViewport=[this]{return viewport_->bounds();};
     card->iconSkin=&icons_;
     card->setTransparent(false);
     viewport_->addChild(card);
     cards_.push_back(card);
    }
    auto* card=cards_[slot];
    const auto& entry=entries_[first+slot];
    if(card->bind(entry,first+slot,density_,isSelected(entry))){
     ++cardBindings_;
     tips_.removeTooltipFor(card);
     tips_.addTooltipFor(card,entry.pathText);
    }
    const gfx::Rect target(box.x+slot%cols*(cell+gap),box.y+((first+slot)/cols)*step-offset_,std::max(1,cell),rowHeight()*scale);
    if(card->bounds().size()!=target.size())card->setBounds(target);
    else if(const auto movement=target.origin()-card->bounds().origin();movement.x||movement.y)
     card->offsetWidgets(movement.x,movement.y);
    card->setVisible(true);
    if(density_!=0&&!card->key.empty())if(auto it=loaded_.find(card->key);it!=loaded_.end())card->preview(it->second);
   }
   for(int slot=count;slot<int(cards_.size());++slot)cards_[slot]->setVisible(false);
  }
  laying_=false;
  invalidateRegion(gfx::Region(coverage));
  requestThumbnails();
 }
 void requestThumbnails(){
  if(density_==0||!pendingPreviews_.empty())return;
  std::vector<recent::Project> missing;
  for(auto card:cards_){
   if(!card->isVisible()||!card->bounds().intersects(viewport_->bounds())||card->key.empty()||
      card->hasPreview()||loaded_.count(card->key))continue;
   recent::Project item;
   item.path=card->entry.pathText;
   item.previewIdentity=card->key;
   missing.push_back(std::move(item));
   pendingPreviews_.insert(card->key);
   // Keep the next batch small enough to follow a new scroll position.
   if(missing.size()==6)break;
  }
  if(!missing.empty()){
   previews_.request(missing,stateFile_.empty()?std::filesystem::path{}:stateFile_.parent_path()/"folder-preview-cache",true);
   if(!timer_.isRunning())timer_.start();
  }
 }
public:
 bool opened=false,multipleFiles=false;
 std::function<bool(const std::filesystem::path&)> fileFilter;
 std::function<void()> selectionChanged;
 void checkFileSelection(const std::filesystem::path& directory){
  const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
  while(scan_.valid()&&std::chrono::steady_clock::now()<deadline){poll();Sleep(1);}
  if(directory_!=directory)throw std::runtime_error("Brush picker did not open its initial directory");
  layout();
  std::vector<Card*> files;
  for(auto* card:cards_)if(card->isVisible()&&!card->entry.folder)files.push_back(card);
  if(files.size()!=2)throw std::runtime_error("Brush picker file filter mismatch");
  select(files[0]);
  select(files[1],true);
  if(selectedFiles().size()!=2)throw std::runtime_error("Brush picker did not retain multiple files");
 }
 bool hasSelectedFiles()const{return !scan_.valid()&&selectedFileCount_>0;}
 std::vector<std::filesystem::path> selectedFiles()const{
  std::vector<std::filesystem::path> files;
  if(scan_.valid())return files;
  for(const auto& entry:entries_)if(!entry.folder&&isSelected(entry))files.push_back(entry.path);
  return files;
 }
 std::function<void(const std::filesystem::path&,bool,gfx::Point)> fileContext;
 std::function<void(const std::filesystem::path&)> openFile;std::function<void()> chooseDirectory;std::function<void()> context;
 FolderBrowserPanel(const PixelFont& font,const Skin& skin,const Skin& icons,std::filesystem::path state,std::function<void(ui::Widget&,ui::PaintEvent&,const std::function<void()>&)> composite={},std::function<bool()> blocked={}):font_(font),skin_(skin),icons_(icons),stateFile_(std::move(state)),composite_(std::move(composite)),blocked_(std::move(blocked)){setTransparent(true);viewport_=new PixelViewport;addChild(viewport_);auto bar=new editor::DialogBackground<PixelScrollBar>(skin_,true);bar->changed=[this](int value){offset_=value;layout();};bar->composite=composite_;bar->blocked=blocked_;scroll_=bar;addChild(scroll_);moveChildTo(scroll_,viewport_);const char* icon[]{"up","folderOpen","refresh"};const char* hint[]{"上一级文件夹","选择文件夹","刷新目录"};for(int i=0;i<3;++i){auto button=new editor::DialogBackground<PixelButton>(font_,skin_,U"",[this,i]{if(i==1){if(chooseDirectory)chooseDirectory();}else if(i==0){if(!directory_.empty())navigate(directory_.parent_path());}else if(!directory_.empty())navigate(directory_);});button->composite=composite_;button->blocked=blocked_;actions_[i]=button;actions_[i]->iconSkin=&icons_;actions_[i]->icon=icon[i];actions_[i]->skinStyle="icon_button";actions_[i]->iconGroupIndex=i;actions_[i]->iconGroupCount=3;addChild(actions_[i]);tips_.addTooltipFor(actions_[i],hint[i]);}timer_.Tick.connect([this]{poll();});if(!stateFile_.empty()){std::ifstream in(stateFile_,std::ios::binary);std::string visible,path;std::getline(in,visible);std::getline(in,path);int density=1;if(in>>density)density_=std::clamp(density,0,2);opened=visible=="1";if(!path.empty())navigate(std::filesystem::u8path(path));}setVisible(false);}
 ~FolderBrowserPanel()override{timer_.stop();previews_.cancel();}
 bool owns(const ui::Widget* w)const{for(auto p=w;p;p=p->parent())if(p==this)return true;return false;}
 std::vector<PixelButton*> headerActions()const{return {actions_[0],actions_[1],actions_[2]};}
 void setChromeBounds(gfx::Rect header,gfx::Rect content){
  if(header==headerBox_.at(bounds().origin())&&content==contentBox_.at(bounds().origin())){
   requestThumbnails();
   return;
  }
  const auto outer=header|content;
  headerBox_.assign(header,outer.origin());
  contentBox_.assign(content,outer.origin());
  if(bounds()!=outer)setBounds(outer);
  else layout();
 }
 void checkLocalGeometry()const{const auto content=contentBox_.at(bounds().origin());if(viewport_->bounds().origin()!=content.origin()+gfx::Point(0,0))throw std::runtime_error("Folder viewport detached from owner after move");for(auto card:cards_)if(card->isVisible()&&(card->bounds().x<content.x||card->bounds().x2()>content.x2()))throw std::runtime_error("Folder card detached from content");}
 void benchmarkPaint(const std::filesystem::path& file){
  if(cards_.empty())return;auto* manager=ui::Manager::getDefault();auto run=[&](bool transparent){for(auto card:cards_)card->setTransparent(transparent);manager->invalidate();manager->flushRedraw();manager->dispatchMessages();manager->flipAllDisplays();const auto start=std::chrono::steady_clock::now();for(int i=0;i<24;++i){auto card=cards_[i%std::min<std::size_t>(cards_.size(),8)];card->invalidate();manager->flushRedraw();manager->dispatchMessages();manager->flipAllDisplays();}return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();};
  const auto baseline=run(true),optimized=run(false);std::ofstream(file)<<"24 single-entry repaints\ntransparent_parent_replay_ms="<<baseline<<"\nopaque_complete_cell_ms="<<optimized<<"\n";
 }
 void benchmarkScroll(const std::filesystem::path& file){
  const auto oldDensity=density_,oldOffset=offset_;
  density_=1;offset_=0;layout();
  const int step=(rowHeight()+2)*uiScale,columns=columns_;
  auto run=[&](bool reference){
   rebindOnScrollForCheck_=reference;
   layout();
   const auto start=std::chrono::steady_clock::now();
   const auto before=cardBindings_;
   for(int i=0;i<48;++i){
    offset_=i%2==0?step+1:0;
    layout();
    if(cards_.front()->entry.path!=entries_.at(i%2==0?columns:0).path)
     throw std::runtime_error("Folder scroll bound a card to the wrong file");
   }
   const double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
   return std::make_pair(cardBindings_-before,ms);
  };
  const auto reference=run(true),reused=run(false);
  rebindOnScrollForCheck_=false;
  if(reused.first>48u*columns||reference.first<=reused.first)
   throw std::runtime_error("Folder scroll rebuilt cards already in the viewport");
  std::ofstream(file)<<"48 one-row thumbnail-grid layouts\nreference_bindings="<<reference.first
   <<" ms="<<reference.second<<"\nreused_bindings="<<reused.first<<" ms="<<reused.second<<'\n';
  density_=oldDensity;offset_=oldOffset;layout();
 }
 void setDensity(int value){value=std::clamp(value,0,2);if(density_==value)return;density_=value;offset_=0;layout();save();}
 void setOpen(bool value){opened=value;save();}
 void navigate(const std::filesystem::path& p){
  if(p.empty())return;
  if(scan_.valid())queued_=p;
  else start(p);
  if(selectionChanged)selectionChanged();
 }
 void navigateDefault(const std::filesystem::path& path){if(directory_.empty()&&!scan_.valid())navigate(path);}
 const std::filesystem::path& directory()const{return directory_;}
 void checkBehavior(const std::filesystem::path& root){auto wait=[&](const auto& path){navigate(path);const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);while(directory_!=path&&std::chrono::steady_clock::now()<deadline){poll();Sleep(1);}if(directory_!=path)throw std::runtime_error("Directory navigation failed");};wait(root);layout();const auto previewDeadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);while(loaded_.empty()&&std::chrono::steady_clock::now()<previewDeadline){poll();Sleep(1);}if(std::none_of(loaded_.begin(),loaded_.end(),[](const auto& v){return v.second&&v.second->width==8&&!v.second->pixels.empty();}))throw std::runtime_error("Folder image thumbnail failed");if(std::any_of(entries_.begin(),entries_.end(),[](const auto& e){return e.path.extension()==L".txt";}))throw std::runtime_error("Unsupported file was displayed");if(entries_.size()<2||!entries_[0].folder)throw std::runtime_error("Folders are not sorted first");if(!entries_.front().parent)throw std::runtime_error("Parent directory entry missing");auto folder=cards_.at(1);folder->Click();if(!isSelected(folder->entry))throw std::runtime_error("Folder card selection failed");const auto sub=folder->entry.path;folder->doubleClick();const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);while(directory_!=sub&&std::chrono::steady_clock::now()<deadline){poll();Sleep(1);}if(directory_!=sub)throw std::runtime_error("Folder double click failed");if(cards_.empty()||!cards_.front()->entry.parent)throw std::runtime_error("Subfolder parent entry missing");cards_.front()->doubleClick();const auto parentDeadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);while(directory_!=root&&std::chrono::steady_clock::now()<parentDeadline){poll();Sleep(1);}if(directory_!=root)throw std::runtime_error("Parent entry double click failed");bool openedFile=false;const auto old=openFile;openFile=[&](const auto& path){openedFile=path.filename()==L"image.png";};for(auto card:cards_)if(card->entry.path.filename()==L"image.png")card->doubleClick();openFile=old;if(!openedFile)throw std::runtime_error("File double click failed");{
  std::vector<std::pair<std::filesystem::path,bool>> received;
  auto original=std::exchange(fileContext,[&](const auto& path,bool directory,gfx::Point){received.push_back({path,directory});});
  for(auto* card:cards_){
   if(!card->isVisible()||card->entry.parent)continue;
   const auto point=(card->bounds()&viewport_->bounds()).center();
   ui::MouseMessage right(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonRight,ui::kKeyNoneModifier,point);
   right.setDisplay(display());
   card->onProcessMessage(&right);
  }
  fileContext=std::move(original);
  if(received!=std::vector<std::pair<std::filesystem::path,bool>>{{root/"assets",true},{root/"image.png",false}})
   throw std::runtime_error("File and folder secondary-click routing must resolve the visible card");
 }for(int i=0;i<40;++i)std::ofstream(root/("zzz-"+std::to_string(i)+".png"))<<i;wait(sub);wait(root);layout();if(!scroll_->isVisible())throw std::runtime_error("Folder overflow scrollbar missing");for(int mode=0;mode<3;++mode){setDensity(mode);if(density_!=mode||cards_.front()->bounds().h!=rowHeight()*uiScale)throw std::runtime_error("Folder density selection failed");if(mode==0&&cards_.size()>1&&cards_[1]->bounds().y!=cards_[0]->bounds().y2())throw std::runtime_error("Folder rows do not share their border");}setDensity(0);
 if(pick(scroll_->thumbBounds().center())!=scroll_)throw std::runtime_error("Content intercepts scrollbar hit");
 auto flush=[&]{ui::MessageLoop loop(ui::Manager::getDefault());loop.pumpMessages();};
 ui::MouseMessage downWheel(ui::kMouseWheelMessage,os::PointerType::Mouse,ui::kButtonNone,ui::kKeyNoneModifier,cards_.front()->bounds().center(),gfx::Point(0,1));downWheel.setDisplay(display());cards_.front()->sendMessage(&downWheel);flush();if(offset_<=0)throw std::runtime_error("Wheel over folder entry did not scroll");
 ui::MouseMessage upWheel(ui::kMouseWheelMessage,os::PointerType::Mouse,ui::kButtonNone,ui::kKeyNoneModifier,viewport_->bounds().center(),gfx::Point(0,-1));upWheel.setDisplay(display());onProcessMessage(&upWheel);flush();if(offset_!=0)throw std::runtime_error("Wheel up did not restore origin");
 const auto start=scroll_->thumbBounds().center();auto send=[&](ui::MessageType type,gfx::Point point){ui::MouseMessage event(type,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,point);event.setDisplay(display());scroll_->sendMessage(&event);};send(ui::kMouseDownMessage,start);if(!scroll_->hasCapture())throw std::runtime_error("Scrollbar did not capture");send(ui::kMouseMoveMessage,start+gfx::Point(0,30));send(ui::kMouseUpMessage,start+gfx::Point(0,30));flush();if(offset_<=0||scroll_->hasCapture())throw std::runtime_error("Scrollbar drag did not scroll or release");
 setDensity(1);}

 void onResize(ui::ResizeEvent& event)override{setBoundsQuietly(event.bounds());layout();}
 void onPaint(ui::PaintEvent& event)override{if(message_.empty()||!entries_.empty())return;auto& g=*event.graphics();UiPaintScale scaled(g);auto r=uiLogical(contentBox_.isEmpty()?clientBounds():contentBox_.local());font_.draw(g,unicodeText(message_),r.x+2,r.y+2,skin_["muted"]);}

 bool onProcessMessage(ui::Message* msg)override{if(msg->type()==ui::kMouseWheelMessage){auto mouse=static_cast<ui::MouseMessage*>(msg);if(mouse->ctrlPressed()||mouse->cmdPressed()){setDensity(density_+(mouse->wheelDelta().y<0?1:-1));return true;}auto event=*mouse;event.setRecipient(scroll_);return scroll_->sendMessage(&event);}if(msg->type()==ui::kMouseDownMessage&&static_cast<ui::MouseMessage*>(msg)->right()){if(context)context();return true;}return ui::Widget::onProcessMessage(msg);}
};
}
