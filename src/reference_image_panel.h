#pragma once
#include "reference_images.h"
#include "document.h"
#include "native_widgets.h"
#include "canvas_renderer.h"
#include "relative_luminance.h"
#include "ui/message.h"
#include "ui/resize_event.h"
#include "ui/tooltips.h"
#include "os/sampling.h"
#include "include/core/SkShader.h"
#include "include/core/SkTileMode.h"
namespace moon {
class ReferenceImagePanel final:public ui::Widget {
 const PixelFont& font_;const Skin& skin_;const Skin& icons_;Document* document_;std::function<ReferenceSession&()> session_;std::string windowId_;
 ui::TooltipManager* tooltip_=nullptr;
 std::u32string text(const char* key,const char32_t* fallback)const{return translate?translate(key):std::u32string(fallback);}
 std::array<PixelButton*,9> buttons_{};gfx::Rect imageBox_,countBox_,navigationBox_,headerBox_,contentBox_;bool externalChrome_=false,navigationVisible_=false;
 gfx::Point layoutOrigin_;
 void syncOrigin(){const auto delta=bounds().origin()-layoutOrigin_;imageBox_.offset(delta);countBox_.offset(delta);navigationBox_.offset(delta);headerBox_.offset(delta);contentBox_.offset(delta);layoutOrigin_=bounds().origin();}gfx::Point dragStart_;ReferencePoint panStart_;bool panning_=false,sampling_=false,secondary_=false,pasting_=false;std::uint64_t gestureIdentity_=0;
 struct Cache {std::shared_ptr<const std::vector<Pixel>> source;os::SurfaceRef normal,gray;};std::unordered_map<std::string,Cache> caches_;SkBitmap checker_;gfx::Color checkerA_=0,checkerB_=0;
 const ReferenceImage* image(){auto& session=session_();session.synchronize(boundDocument().referenceImages());const auto id=session.selected(windowId_);const auto& images=boundDocument().referenceImages();const auto it=std::find_if(images.begin(),images.end(),[&](const auto& i){return i.id==id;});return it==images.end()?nullptr:&*it;}
 ReferenceView* view(){return session_().view(windowId_);}
 double scale(const ReferenceImage& image,ReferenceView& view){if(!view.fit)view.fit=referenceFit(std::min(double(imageBox_.w)/uiScale/image.width,double(imageBox_.h)/uiScale/image.height),uiScale);return view.zoom.value_or(*view.fit);}
 gfx::Rect destination(const ReferenceImage& image,ReferenceView& view){const double z=scale(image,view);const int x=imageBox_.x+int(std::floor((double(imageBox_.w)-image.width*z*uiScale)/2+view.pan.x*uiScale+.5)),y=imageBox_.y+int(std::floor((double(imageBox_.h)-image.height*z*uiScale)/2+view.pan.y*uiScale+.5));return {x,y,std::max(1,int(std::floor(image.width*z*uiScale+.5))),std::max(1,int(std::floor(image.height*z*uiScale+.5)))};}
 void notify(){sync();if(changed)changed();}
 void finish(){panning_=sampling_=false;if(hasCapture())releaseMouse();if(samplingCursor)samplingCursor(false);}
 void sample(gfx::Point position){auto source=image();auto state=view();if(!source||!state||!imageBox_.contains(position))return;const auto to=destination(*source,*state);auto color=sampleReference(*source,to.x,to.y,scale(*source,*state)*uiScale,{double(position.x),double(position.y)});if(color&&sampled)sampled(*color,secondary_);}
 void paste(){if(pasting_)return;pasting_=true;sync();const auto identity=boundDocument().identity();try{auto source=readClipboard?readClipboard():std::optional<SelectionClipboard>{};if(identity==boundDocument().identity()&&(!pasteTargetCurrent||pasteTargetCurrent(identity))){if(!source){if(error)error(text("workspace.clipboard.emptyPixels",U"剪贴板中没有像素内容。"));}else if(windowId_.empty()||session_().window(windowId_)){static std::uint64_t serial=0;ReferenceImage item;do{item.id="reference-native-"+std::to_string(identity)+"-"+std::to_string(++serial);}while(std::any_of(boundDocument().referenceImages().begin(),boundDocument().referenceImages().end(),[&](const auto& image){return image.id==item.id;}));item.width=source->width;item.height=source->height;item.pixels=std::make_shared<const std::vector<Pixel>>(std::move(source->pixels));validateReferenceImage(item);const auto id=item.id;boundDocument().addReferenceImage(std::move(item));session_().synchronize(boundDocument().referenceImages());session_().chooseAdded(id,windowId_);}}}catch(const std::exception& e){if(error)error(text("reference.pasteFailed",U"无法粘贴参考图")+U": "+unicodeText(e.what()));}pasting_=false;notify();}
 void updateNavigation(bool visible){
  const bool focused=std::any_of(buttons_.begin()+4,buttons_.end(),[](auto b){return b&&b->hasFocus();});
  const bool next=(visible||focused)&&!boundDocument().referenceImages().empty();const bool changed=next!=navigationVisible_;navigationVisible_=next;
  const bool images=!boundDocument().referenceImages().empty(),present=image()!=nullptr;
  for(int i=4;i<9;++i)if(buttons_[i])buttons_[i]->setVisible(navigationVisible_&&i<7&&((i==4||i==5)?images:present));
  if(changed)invalidate();
 }
 void paintNavigation(ui::Graphics& g){
  if(!navigationVisible_||navigationBox_.isEmpty()||boundDocument().referenceImages().empty())return;
  UiPaintScale paint(g);const auto frame=uiLogical(gfx::Rect(navigationBox_).offset(-bounds().origin()));skin_.draw(g,"panel_outer",frame);
  if(boundDocument().referenceImages().empty()||countBox_.isEmpty())return;
  const auto& images=boundDocument().referenceImages();const auto id=session_().selected(windowId_);const auto at=std::find_if(images.begin(),images.end(),[&](const auto& image){return image.id==id;});
  const auto count=unicodeText(std::to_string(at==images.end()?0:int(at-images.begin())+1)+" / "+std::to_string(images.size()));
  const auto box=uiLogical(gfx::Rect(countBox_).offset(-bounds().origin()));g.saveClip();g.clipRect(box);font_.draw(g,count,box.x+std::max(0,(box.w-font_.measure(count))/2),box.y+(box.h-UiSpacing::labelHeight)/2,skin_["text"]);g.restoreClip();
 }
public:
 std::function<std::u32string(const char*)> translate;
 CheckerboardSettings checkerboard;bool eyedropper=false;
 std::function<bool(std::uint64_t)> pasteTargetCurrent;
 std::function<std::optional<SelectionClipboard>()> readClipboard;
 std::function<bool(const ui::KeyMessage&)> pasteShortcut;
 std::function<void()> samplingCompleted;std::function<void()> changed;std::function<void(Pixel,bool)> sampled;std::function<void(std::u32string)> error;std::function<void(const std::string&)> windowOpened;std::function<void(bool)> samplingCursor;std::function<void()> context;
 ReferenceImagePanel(const PixelFont& font,const Skin& skin,const Skin& icons,Document& document,std::function<ReferenceSession&()> session,std::string windowId={})
 :ui::Widget(ui::kGenericWidget),font_(font),skin_(skin),icons_(icons),document_(&document),session_(std::move(session)),windowId_(std::move(windowId)){
 setFocusStop(true);setTransparent(true);const char* iconsList[]{"paste","minus","plus","paletteCenter","left","right","delete","export","plus"};const std::u32string tips[]{U"粘贴",U"缩小",U"放大",U"适合窗口",U"上一张参考图",U"下一张参考图",U"删除",U"将当前参考图打开为浮窗",U"新建参考图浮窗"};auto tooltip=new ui::TooltipManager;tooltip_=tooltip;addChild(tooltip);
 for(int i=0;i<9;++i){buttons_[i]=new PixelButton(font,skin,U"",[this,i]{switch(i){case 0:paste();break;case 1:zoom(false);break;case 2:zoom(true);break;case 3:if(auto v=view())v->reset();break;case 4:session_().step(boundDocument().referenceImages(),-1,windowId_);break;case 5:session_().step(boundDocument().referenceImages(),1,windowId_);break;case 6:{const auto id=session_().selected(windowId_);boundDocument().removeReferenceImage(id);session_().synchronize(boundDocument().referenceImages());break;}case 7:case 8:{const auto id=session_().openWindow(boundDocument().referenceImages(),i==7?session_().selected(windowId_):std::string{});if(windowOpened)windowOpened(id);break;}}notify();});buttons_[i]->iconSkin=&icons_;buttons_[i]->icon=iconsList[i];buttons_[i]->skinStyle="icon_button";buttons_[i]->columnHeaderAction=i<4;if(i>=4)buttons_[i]->hover=[this]{updateNavigation(true);};addChild(buttons_[i]);if(i!=1&&i!=2)tooltip->addTooltipFor(buttons_[i],utf8Text(tips[i]));}sync();}
 Document& boundDocument()const{return *document_;}
 void bindDocument(Document& value){if(document_==&value)return;finish();caches_.clear();document_=&value;}
 std::u32string referenceTitle()const{return text("panel.reference",U"参考图");}
 void sync(){const char* keys[]{"common.paste","preview.zoomOut","preview.zoomIn","reference.fit","reference.previous","reference.next","common.delete","reference.openWindow","reference.newWindow"};const char32_t* fallback[]{U"粘贴",U"缩小预览",U"放大预览",U"适应面板",U"上一张参考图",U"下一张参考图",U"删除",U"将当前参考图打开为浮窗",U"新建参考图浮窗"};for(int i=0;i<9;++i)if(i!=1&&i!=2)tooltip_->addTooltipFor(buttons_[i],utf8Text(text(keys[i],fallback[i])));const bool present=image()!=nullptr;for(int i=0;i<9;++i)buttons_[i]->setEnabled(i==0?!pasting_:((i==8||i==4||i==5)?true:present));for(auto it=caches_.begin();it!=caches_.end();)if(std::none_of(boundDocument().referenceImages().begin(),boundDocument().referenceImages().end(),[&](const auto& image){return image.id==it->first;}))it=caches_.erase(it);else ++it;if(!bounds().isEmpty())layoutControls();updateNavigation(navigationVisible_);invalidate();}
 void resetFit(){if(auto v=view())v->fit.reset();finish();invalidate();}
 void setRelativeLuminance(bool value){session_().relativeLuminance=value;invalidate();}
 void zoom(bool in,std::optional<gfx::Point> point={}){auto source=image();auto state=view();if(!source||!state)return;const double before=scale(*source,*state),after=referenceZoomStep(before,in);const auto p=point.value_or(imageBox_.center());state->pan=referenceAnchoredPan(source->width,source->height,double(imageBox_.w)/uiScale,double(imageBox_.h)/uiScale,{double(p.x-imageBox_.x)/uiScale,double(p.y-imageBox_.y)/uiScale},state->pan,before,after);state->zoom=after;invalidate();}
 bool actionAt(gfx::Point p)const{return std::any_of(buttons_.begin(),buttons_.end(),[&](auto b){return b&&b->isVisible()&&b->bounds().contains(p);});}
 bool owns(ui::Widget* widget)const{return widget==this||std::find(buttons_.begin(),buttons_.end(),widget)!=buttons_.end();}
 void releaseDisplayCaches(){finish();caches_.clear();}
 void pasteReference(){paste();}
 std::vector<PixelButton*> headerActions()const{return {buttons_[0],buttons_[1],buttons_[2],buttons_[3]};}
 gfx::Rect imageViewport()const{return imageBox_;}
 gfx::Rect navigationBounds()const{return navigationBox_;}
 void setChromeBounds(gfx::Rect header,gfx::Rect content){externalChrome_=true;headerBox_=header;contentBox_=content;const auto all=header|content;setBounds(all);layoutControls();}
 void layoutControls(){
  const auto area=bounds();layoutOrigin_=area.origin();
  const int size=UiSpacing::iconSize*uiScale,step=size-uiScale,inset=UiSpacing::related*uiScale;
  const auto header=externalChrome_?headerBox_:gfx::Rect(area.x,area.y,area.w,size);
  imageBox_=externalChrome_?contentBox_:gfx::Rect(area.x,header.y2()+inset,area.w,std::max(0,area.y2()-header.y2()-inset));
  int x=header.x2()-(size+3*step);for(int i=0;i<4;++i){buttons_[i]->setBounds({x,header.y,size,size});x+=step;}
  const bool images=!boundDocument().referenceImages().empty(),present=image()!=nullptr;
  if(!images){
   const auto previous=navigationBox_;navigationBox_={};countBox_={};navigationVisible_=false;
   for(int i=4;i<9;++i){buttons_[i]->setVisible(false);buttons_[i]->setBounds({});}
   if(!previous.isEmpty()){invalidateRect(previous);if(parent())parent()->invalidateRect(previous);}return;
  }
  const int actionCount=(present?1:0)+(images?2:0);
  const int buttonWidth=size+(actionCount-1)*step;
  int countWidth=images?std::min(32*uiScale,std::max(0,imageBox_.w-2*inset-buttonWidth)):0;
  const int frameInset=UiSpacing::related*uiScale;const int width=buttonWidth+countWidth+2*frameInset;
  navigationBox_={imageBox_.x+std::max(0,(imageBox_.w-width)/2),imageBox_.y2()-size-2*frameInset,width,size+2*frameInset};
  x=navigationBox_.x+frameInset;const int y=navigationBox_.y+frameInset;countBox_={};
  if(images){buttons_[4]->setBounds({x,y,size,size});x+=step;countBox_={x+uiScale,y,countWidth,size};x+=countWidth;buttons_[5]->setBounds({x,y,size,size});x+=step;}
  for(int i:{6})if(present){buttons_[i]->setBounds({x,y,size,size});x+=step;}
  updateNavigation(navigationVisible_);
 }
 void onResize(ui::ResizeEvent& ev)override{
  if(ev.bounds()==bounds())return;
  const auto previous=bounds();setBoundsQuietly(ev.bounds());layoutControls();
  if(ev.bounds().size()!=previous.size())if(auto state=view())state->fit.reset();
  if(parent())parent()->invalidateRect(previous);
 }
 void onPaint(ui::PaintEvent& ev)override{syncOrigin();auto& g=*ev.graphics();auto imageBox=imageBox_;imageBox.offset(-bounds().origin());g.fillRect(skin_["background"],imageBox);{UiPaintScale paint(g);skin_.draw(g,"panel_content",uiLogical(imageBox));}if(imageBox.w<=0||imageBox.h<=0)return;auto source=image();auto state=view();if(!source||!state){{UiPaintScale paint(g);const auto r=uiLogical(imageBox);const auto message=text("reference.empty",U"点击粘贴参考图，或按 Ctrl+V");std::vector<std::u32string> lines(1);for(auto c:message){if(!lines.back().empty()&&font_.measure(lines.back()+c)>std::max(1,r.w-4))lines.emplace_back();lines.back()+=c;}g.saveClip();g.clipRect(r);int y=r.y+std::max(0,(r.h-int(lines.size())*(UiSpacing::labelHeight+2))/2);for(const auto& line:lines){font_.draw(g,line,r.x+std::max(2,(r.w-font_.measure(line))/2),y,skin_["muted"]);y+=UiSpacing::labelHeight+2;}g.restoreClip();}paintNavigation(g);return;}
 auto& cache=caches_[source->id];if(cache.source!=source->pixels){cache={};cache.source=source->pixels;}const bool gray=session_().relativeLuminance;auto& surface=gray?cache.gray:cache.normal;if(!surface){surface=os::instance()->makeRgbaSurface(source->width,source->height);if(!surface)throw std::runtime_error("Cannot allocate reference display");if(gray){std::vector<Pixel> pixels=*source->pixels;for(auto& pixel:pixels)pixel=relativeLuminancePixel(pixel);uploadRgbaRegion(*surface,pixels.data(),source->width,source->height,source->width);}else uploadRgbaRegion(*surface,source->pixels->data(),source->width,source->height,source->width);}
 const auto to=destination(*source,*state).offset(-bounds().origin());const auto z=scale(*source,*state);if(checker_.empty()||checkerA_!=checkerboard.light||checkerB_!=checkerboard.dark){SkBitmap tile;if(!tile.tryAllocPixels(SkImageInfo::MakeN32Premul(2,2)))throw std::runtime_error("Cannot allocate reference checker");for(int y=0;y<2;++y)for(int x=0;x<2;++x){const auto c=(x+y)%2?checkerboard.dark:checkerboard.light;*tile.getAddr32(x,y)=SkColorSetARGB(255,gfx::getr(c),gfx::getg(c),gfx::getb(c));}tile.setImmutable();checker_=tile;checkerA_=checkerboard.light;checkerB_=checkerboard.dark;}
 g.saveClip();g.clipRect(imageBox);ui::Paint background(checkerboard.light);const double cell=std::max(1,checkerboard.size)*z*uiScale;const auto matrix=SkMatrix::MakeAll(float(cell),0,float(to.x+g.getInternalDeltaX()),0,float(cell),float(to.y+g.getInternalDeltaY()),0,0,1);background.skPaint().setShader(checker_.makeShader(SkTileMode::kRepeat,SkTileMode::kRepeat,SkSamplingOptions(),matrix));g.drawRect(to,background);ui::Paint over;over.blendMode(os::BlendMode::SrcOver);g.drawSurface(surface.get(),{0,0,source->width,source->height},to,os::Sampling(z>=1?os::Sampling::Filter::Nearest:os::Sampling::Filter::Linear),&over);g.restoreClip();
 paintNavigation(g);}
 bool onProcessMessage(ui::Message* msg)override{syncOrigin();if(msg->type()==ui::kFocusLeaveMessage&&!hasCapture())finish();if(msg->type()==ui::kKeyDownMessage){auto k=static_cast<ui::KeyMessage*>(msg);if(pasteShortcut?pasteShortcut(*k):((k->ctrlPressed()||k->cmdPressed())&&k->scancode()==ui::kKeyV)){if(!k->repeat())paste();return true;}}
 auto m=dynamic_cast<ui::MouseMessage*>(msg);if(!m)return ui::Widget::onProcessMessage(msg);if(msg->type()==ui::kMouseMoveMessage||msg->type()==ui::kMouseEnterMessage||msg->type()==ui::kMouseLeaveMessage)updateNavigation(imageBox_.contains(m->position()));if(msg->type()==ui::kMouseDownMessage&&navigationVisible_&&navigationBox_.contains(m->position()))return true;if((panning_||sampling_)&&(!hasCapture()||gestureIdentity_!=boundDocument().identity()))finish();if(msg->type()==ui::kMouseLeaveMessage&&samplingCursor)samplingCursor(false);if(msg->type()==ui::kMouseMoveMessage&&samplingCursor)samplingCursor(imageBox_.contains(m->position())&&(m->altPressed()||eyedropper));if(msg->type()==ui::kMouseWheelMessage&&imageBox_.contains(m->position())){if(m->wheelDelta().y)zoom(m->wheelDelta().y<0,m->position());return true;}
 if(msg->type()==ui::kMouseDownMessage&&imageBox_.contains(m->position())){if(m->right()&&!m->altPressed()&&!eyedropper){if(context)context();return true;}requestFocus();if(!image()){if(m->left())paste();return true;}if((m->altPressed()||eyedropper)&&(m->left()||m->right())){gestureIdentity_=boundDocument().identity();sampling_=true;secondary_=m->right();captureMouse();sample(m->position());return true;}if(m->left()||m->middle()){gestureIdentity_=boundDocument().identity();panning_=true;dragStart_=m->position();panStart_=view()->pan;view()->zoom=scale(*image(),*view());captureMouse();return true;}}
 if(msg->type()==ui::kMouseMoveMessage&&hasCapture()){if(sampling_){sample(m->position());return true;}if(panning_){if(auto v=view()){v->pan={panStart_.x+(m->position().x-dragStart_.x)/double(uiScale),panStart_.y+(m->position().y-dragStart_.y)/double(uiScale)};invalidate();}return true;}}
 if(msg->type()==ui::kMouseUpMessage&&(panning_||sampling_)){const bool completed=sampling_;finish();if(completed&&samplingCompleted)samplingCompleted();return true;}return ui::Widget::onProcessMessage(msg);}
};
}
