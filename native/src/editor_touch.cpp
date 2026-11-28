#include "editor.h"
#include "editor_touch.h"
#include "native_pointer_observation.h"
#include "tablet_input_pad.h"
#include "canvas_device_tools.h"
#include "ui/property.h"
#include "os/event.h"
#include "os/event_queue.h"
#include "ui_frame_capture.h"
#include <thread>
#include <fstream>
#include <commctrl.h>
#include <set>

namespace moon::editor {
// canvas-touch-navigation.ts: keep contact order (not numerical pointer-ID
// order), and retain the first pinch pair until a member actually lifts.
class TouchController final:public ui::Property,public std::enable_shared_from_this<TouchController> {
 Editor& e_;HWND hwnd_=nullptr;ui::Timer hold_;
 struct Contact {unsigned id;gfx::Point point,start;ui::KeyModifiers modifiers=ui::kKeyNoneModifier;};
 struct View {double zoom;VirtualCanvasRect canvas;view::Rotation rotation;};
 std::vector<Contact> contacts_;std::set<unsigned> ignored_,native_,nativeDown_;
 std::weak_ptr<Editor::ProjectSession> owner_;View initial_{},pinch_{},pan_{};
 std::array<unsigned,2> pair_{};gfx::Point center_{},panPoint_{};double distance_=1,angle_=0;
 ULONGLONG started_=0,penReleased_=0;bool hadPenRelease_=false,pen_=false;
 bool drawing_=false,sampling_=false,moved_=false,navigated_=false,pinching_=false,dispatching_=false;
 std::size_t maximum_=0;workspace::DeviceToolFlags sampleTool_;bool sampleSaved_=false;
 std::uint64_t epoch_=0;
 std::map<unsigned,os::PointerType> observedDown_;
 static double length(gfx::Point a,gfx::Point b){return std::hypot(double(a.x-b.x),double(a.y-b.y));}
 static gfx::Point center(gfx::Point a,gfx::Point b){return {(a.x+b.x)/2,(a.y+b.y)/2};}
 static double angle(gfx::Point a,gfx::Point b){return std::atan2(double(b.y-a.y),double(b.x-a.x))*180/3.14159265358979323846;}
 View view()const{return {e_.currentView().zoom,e_.currentView().canvas,e_.currentView().rotation};}
 void restore(const View& v){e_.currentView().zoom=v.zoom;e_.currentView().canvas=v.canvas;e_.currentView().rotation=v.rotation;}
 bool flag(const char* key)const{return e_.runtimePreferences_.flag(key);}
 int mode()const{return e_.runtimePreferences_.index("tablet.tablet.touchMode.Select");}
 bool available(gfx::Point at)const{return e_.documentOpen_&&!e_.homeOpen_&&e_.pending_==Editor::Pending::None&&((!contacts_.empty()&&owner_.lock()==e_.activeSession_&&e_.hasCapture())||e_.canvasOwnsPointer(at))&&ui::Manager::getDefault()->isWidgetClickable(&e_);}
 void repaint(){e_.layoutCanvasScrollBars();e_.invalidateRect(e_.canvasFullViewport());e_.invalidateRect(e_.statusBounds());e_.syncTabletPanel();}
 void feedback(const std::u32string& text){if(e_.tabletPanel_)e_.tabletPanel_->feedback(text,text==U"长按取色");}
 void clearHold(){hold_.stop();feedback({});}
 void send(ui::MessageType type,gfx::Point point,float pressure=1,ui::KeyModifiers modifiers=ui::kKeyNoneModifier){
  const bool before=dispatching_;dispatching_=true;
  struct Reset {bool& value;bool before;~Reset(){value=before;}} reset{dispatching_,before};
  ui::MouseMessage m(type,os::PointerType::Touch,ui::kButtonLeft,modifiers,point,{},false,pressure);m.setDisplay(e_.display());e_.onProcessMessage(&m);
 }
 void cancelDrawing(){
  // Cancel the canvas owner only. Routing a global Escape here could stop an
  // unrelated script or dismiss a modal while a second finger takes over.
  if(e_.selectionDragging_||e_.floatingDragging_)e_.endSelectionGesture(true);
  if(e_.drawingAnchorDragging_){e_.currentView().drawingAnchor=e_.drawingAnchorDragBefore_;e_.drawingAnchorDragging_=false;}
  if(e_.selectionPivotDragging_){e_.currentView().pivot=e_.selectionPivotStart_;e_.selectionPivotDragging_=false;}
  ui::KeyMessage escape(ui::kKeyDownMessage,ui::kKeyEsc,ui::kKeyNoneModifier,0,0);e_.processTextInput(&escape);if(e_.rotationDragging_)e_.processViewRotation(&escape);if(e_.symmetryDragging_)e_.finishSymmetryDrag(true);e_.finishEyedropper();e_.cancelStroke();
 }
 void restoreSample(){if(sampleSaved_){if(auto owner=owner_.lock())sampleTool_.restore(owner->tools);sampleSaved_=false;e_.layoutToolOptions();e_.updateNavigationCursor();}}
 void reset(){const bool owned=maximum_!=0;clearHold();restoreSample();contacts_.clear();ignored_.clear();pinching_=drawing_=sampling_=moved_=navigated_=false;maximum_=0;owner_.reset();if(owned&&e_.hasCapture())e_.releaseMouse();e_.updateNavigationCursor();}
 void beginPan(gfx::Point at){pan_=view();panPoint_=at;e_.captureMouse();e_.updateNavigationCursor();e_.invalidateRect(e_.canvasViewport());}
 void snapshot(){pair_={contacts_[0].id,contacts_[1].id};center_=center(contacts_[0].point,contacts_[1].point);distance_=std::max(1.,length(contacts_[0].point,contacts_[1].point));angle_=angle(contacts_[0].point,contacts_[1].point);pinch_=view();pinching_=true;}
 Contact* find(unsigned id){for(auto& p:contacts_)if(p.id==id)return &p;return nullptr;}
 void panBy(gfx::Point delta){const auto d=e_.runtimePreferences_.index("editing.rotationIndicatorPosition.Select")==1?view::Point{double(delta.x),double(delta.y)}:e_.currentView().rotation.inverse({double(delta.x),double(delta.y)},{0,0});e_.currentView().canvas.x+=int(std::lround(d.x));e_.currentView().canvas.y+=int(std::lround(d.y));}
 void finishView(){e_.constrainCanvas();e_.saveDocumentView();repaint();}
 void hold(){
  hold_.stop();if(contacts_.size()!=1||moved_||pen_||owner_.lock()!=e_.activeSession_||!available(contacts_[0].point)||!e_.hasCapture())return;
  sampling_=true;sampleTool_=workspace::DeviceToolFlags::capture(e_.currentTools());sampleSaved_=true;workspace::DeviceToolFlags::apply(e_.currentTools(),1);
  send(ui::kMouseDownMessage,contacts_[0].start,1,contacts_[0].modifiers);feedback(U"正在取色");
 }
public:
 explicit TouchController(Editor& e):ui::Property("moonsprite.touch-input"),e_(e),hold_(450,&e){hold_.Tick.connect([this]{hold();});}
 ~TouchController(){hold_.stop();if(hwnd_&&IsWindow(hwnd_))RemoveWindowSubclass(hwnd_,procedure,reinterpret_cast<UINT_PTR>(this));}
 static std::shared_ptr<TouchController> get(Editor& e){auto p=std::dynamic_pointer_cast<TouchController>(e.getProperty("moonsprite.touch-input"));if(!p){p=std::make_shared<TouchController>(e);e.setProperty(p);}p->install();return p;}
 void install(){if(hwnd_||!e_.display())return;const auto hwnd=static_cast<HWND>(e_.display()->nativeWindow()->nativeHandle());if(!SetWindowSubclass(hwnd,procedure,reinterpret_cast<UINT_PTR>(this),reinterpret_cast<DWORD_PTR>(this)))throw std::runtime_error("Cannot install native touch input");hwnd_=hwnd;}
 void finish(bool rollback=true){
  ++epoch_;if(!contacts_.empty()&&owner_.lock()==e_.activeSession_){if(drawing_||sampling_)cancelDrawing();else if(rollback){restore(initial_);e_.saveDocumentView();repaint();}else finishView();}
  reset();pen_=false;hadPenRelease_=false;
 }
 // Called in the UI queue, in the same order as native pen/mouse events.
 void contact(ui::MessageType type,unsigned id,gfx::Point at,bool canceled=false,float pressure=1,ULONGLONG time=GetTickCount64(),ui::KeyModifiers modifiers=ui::kKeyNoneModifier){
  if(!contacts_.empty()&&(owner_.lock()!=e_.activeSession_||!e_.documentOpen_||e_.homeOpen_||e_.pending_!=Editor::Pending::None||!e_.hasCapture()))finish();
  if(type==ui::kMouseDownMessage){
   ignored_.erase(id);
   if(mode()==2||pen_||(hadPenRelease_&&time-penReleased_<180)||!available(at)||(contacts_.empty()&&(e_.historyGestureBusy()||e_.hasCapture()))){ignored_.insert(id);return;}
   if(!contacts_.empty()&&(sampling_||(drawing_&&(time-started_>160||moved_)))){ignored_.insert(id);return;}
   if(find(id))return;
   contacts_.push_back({id,at,at,modifiers});maximum_=std::max(maximum_,contacts_.size());
   if(contacts_.size()==1){owner_=e_.activeSession_;initial_=view();started_=time;moved_=navigated_=false;drawing_=mode()==1;e_.requestFocus();if(drawing_){send(type,at,pressure,modifiers);return;}beginPan(at);if(flag("tablet.longPressEyedropper")){feedback(U"长按取色");hold_.start();}}
   else{clearHold();if(drawing_){cancelDrawing();drawing_=false;}if(contacts_.size()==2){e_.saveDocumentView();snapshot();}e_.captureMouse();}
   return;
  }
  if(ignored_.count(id)){if(type==ui::kMouseUpMessage)ignored_.erase(id);return;}
  auto p=find(id);if(!p)return;
  if(canceled){const auto rest=contacts_;if(drawing_||sampling_)cancelDrawing();else{restore(initial_);e_.saveDocumentView();repaint();}reset();for(const auto& other:rest)if(other.id!=id)ignored_.insert(other.id);return;}
  if(type==ui::kMouseMoveMessage){
   if(pen_||mode()==2)return;
   p->point=at;if(length(at,p->start)>7){moved_=true;clearHold();}
   if(drawing_||sampling_){send(type,at,pressure,modifiers);return;}
   if(!pinching_){if(moved_){const auto before=e_.currentView().canvas;restore(pan_);panBy(at-panPoint_);e_.constrainCanvas();if(before!=e_.currentView().canvas)e_.invalidatePanMovement(gfx::Point(e_.currentView().canvas.origin()-before.origin()));}return;}
   if(!moved_)return;
   navigated_=true;auto a=find(pair_[0]),b=find(pair_[1]);if(!a||!b)return;const auto currentCenter=center(a->point,b->point);restore(pinch_);
   if(flag("tablet.tablet.twoFingerZoomEnabled")){
    const auto point=e_.canvasDocumentPoint(center_);const double zoom=std::clamp(pinch_.zoom*std::max(1.,length(a->point,b->point))/distance_,.0625,64.);auto& v=e_.currentView();v.zoom=zoom;v.canvas.w=int(std::lround(e_.currentDocument().width()*e_.canvasScale()));v.canvas.h=int(std::lround(e_.currentDocument().height()*e_.canvasScale()));const auto projected=e_.canvasDocumentToDisplay(point);panBy(center_-projected);
   }
   panBy(currentCenter-center_);
   if(flag("tablet.tablet.twoFingerRotateEnabled")){
    const double delta=std::fmod(angle(a->point,b->point)-angle_+540.,360.)-180.;double rotation=pinch_.rotation.degrees+delta;const double snapped=std::floor(rotation/90.+.5)*90.;if(flag("tablet.rotationSnapEnabled")&&std::abs(rotation-snapped)<=3){rotation=snapped;feedback(U"旋转已吸附");}
    const auto before=e_.currentView().rotation.inverse({double(currentCenter.x),double(currentCenter.y)},e_.canvasRotationPivot());e_.currentView().rotation.degrees=view::Rotation::normalize(rotation);if(e_.runtimePreferences_.index("editing.rotationIndicatorPosition.Select")!=1){const auto after=e_.currentView().rotation.inverse({double(currentCenter.x),double(currentCenter.y)},e_.canvasRotationPivot());e_.currentView().canvas.x+=int(std::lround(after.x-before.x));e_.currentView().canvas.y+=int(std::lround(after.y-before.y));}
   }
   e_.constrainCanvas();repaint();return;
  }
  if(type!=ui::kMouseUpMessage)return;
  clearHold();if(length(p->start,at)>7)moved_=true;
  const bool ownedDrawing=drawing_||sampling_;contacts_.erase(std::remove_if(contacts_.begin(),contacts_.end(),[id](const Contact& c){return c.id==id;}),contacts_.end());
  if(ownedDrawing){send(type,at,pressure,modifiers);if(contacts_.empty())reset();return;}
  if(contacts_.empty()){const bool tap=!moved_&&!navigated_&&time-started_<=300&&(maximum_==2||maximum_==3);const auto fingers=maximum_;finishView();reset();if(tap&&flag("tablet.gestureUndoEnabled")){e_.tabletAction(fingers==2?"undo":"redo");feedback(fingers==2?U"已撤销":U"已重做");}return;}
  if(pinching_&&(pair_[0]==id||pair_[1]==id)){finishView();if(contacts_.size()>=2)snapshot();else{pinching_=false;beginPan(contacts_[0].point);}}
 }
 bool active()const{return !contacts_.empty();}
 bool activeNavigation()const{return !contacts_.empty()&&!drawing_&&!sampling_;}
 void dispose(){finish();if(hwnd_&&IsWindow(hwnd_))RemoveWindowSubclass(hwnd_,procedure,reinterpret_cast<UINT_PTR>(this));hwnd_=nullptr;}
 bool route(ui::Message* msg){
  if(dispatching_)return false;
  if(!contacts_.empty()&&owner_.lock()!=e_.activeSession_)finish();
  if(!contacts_.empty()&&(e_.pending_!=Editor::Pending::None||e_.homeOpen_||!e_.documentOpen_||(!drawing_&&!e_.hasCapture())))finish();
  if(auto focus=dynamic_cast<ui::FocusMessage*>(msg);focus&&msg->type()==ui::kFocusLeaveMessage&&!focus->newFocus()){finish();return false;}
  if(msg->type()==ui::kKeyDownMessage&&static_cast<ui::KeyMessage*>(msg)->scancode()==ui::kKeyEsc&&!contacts_.empty()){finish();return true;}
  auto m=dynamic_cast<ui::MouseMessage*>(msg);if(!m)return false;
  const auto type=msg->type();const bool pen=m->pointerType()==os::PointerType::Pen||m->pointerType()==os::PointerType::Eraser;
  if(pen&&e_.runtimePreferences_.index("tablet.tablet.api.Select")!=2){if(type==ui::kMouseDownMessage){if(!contacts_.empty()){const auto remaining=contacts_;if(drawing_||sampling_)cancelDrawing();else finishView();reset();for(const auto& c:remaining)ignored_.insert(c.id);}pen_=true;}if(type==ui::kMouseUpMessage){pen_=false;hadPenRelease_=true;penReleased_=GetTickCount64();}}
  // MouseMessage has no contact ID. Only the native adapter can establish
  // multicontact ownership; leave touch controls outside the canvas untouched.
  if(m->pointerType()==os::PointerType::Touch&&(available(m->position())||find(0)||ignored_.count(0))&&(type==ui::kMouseDownMessage||type==ui::kMouseMoveMessage||type==ui::kMouseUpMessage)){contact(type,0,m->position(),false,m->pressure(),GetTickCount64(),m->modifiers());return true;}
  return !contacts_.empty()&&m->pointerType()==os::PointerType::Mouse;
 }
 void enqueue(ui::MessageType type,unsigned id,gfx::Point at,bool canceled,float pressure){
  const auto weak=weak_from_this();const auto epoch=epoch_;const auto time=GetTickCount64();auto modifiers=ui::kKeyNoneModifier;if(GetKeyState(VK_SHIFT)&0x8000)modifiers|=ui::kKeyShiftModifier;if(GetKeyState(VK_CONTROL)&0x8000)modifiers|=ui::kKeyCtrlModifier;if(GetKeyState(VK_MENU)&0x8000)modifiers|=ui::kKeyAltModifier;if((GetKeyState(VK_LWIN)|GetKeyState(VK_RWIN))&0x8000)modifiers|=ui::kKeyWinModifier;
  // First use the same OS FIFO as LAF pen input, then the UI FIFO. Directly
  // enqueueing UI messages here could overtake an earlier undrained pen-down.
  os::Event event;event.setType(os::Event::Callback);event.setWindow(base::AddRef(e_.display()->nativeWindow()));event.setCallback([weak,epoch,type,id,at,canceled,pressure,time,modifiers]{if(auto self=weak.lock()){auto callback=new ui::CallbackMessage([weak,epoch,type,id,at,canceled,pressure,time,modifiers]{if(auto owner=weak.lock();owner&&owner->epoch_==epoch){owner->contact(type,id,at,canceled,pressure,time,modifiers);if(type==ui::kMouseDownMessage){ui::MouseMessage notice(type,os::PointerType::Touch,ui::kButtonLeft,modifiers,at);owner->e_.observeTabletInput(&notice);}}});callback->setRecipient(&self->e_);ui::Manager::getDefault()->enqueueMessage(callback);}});os::queue_event(event);
 }
 // Only diagnostics consume tilt/rotation in legacy. Preserve LAF's existing
 // pen pressure, buttons, capture and drawing; supplement the test pad only.
 void enqueuePenSensors(gfx::Point at,const POINTER_PEN_INFO* info){
  if(e_.pending_!=Editor::Pending::Preferences||e_.preferenceSection_!=12)return;
  TabletInputPad* pad=nullptr;
  for(auto child:e_.children())if(auto candidate=dynamic_cast<TabletInputPad*>(child);candidate&&candidate->isVisible()&&candidate->isEnabled()&&ui::Manager::getDefault()->isWidgetClickable(candidate)){
   const auto clip=candidate->viewport?candidate->viewport():candidate->bounds();
   if(candidate->hasCapture()||(candidate->canvasBounds().contains(at)&&clip.contains(at)&&e_.frontWidgetAt(at,false)==candidate)){pad=candidate;break;}
  }
  if(!pad)return;
  TabletInputPad::PenSensors sample{};
  if(info){if((info->penMask&PEN_MASK_TILT_X)&&info->tiltX>=-90&&info->tiltX<=90)sample[0]=info->tiltX;if((info->penMask&PEN_MASK_TILT_Y)&&info->tiltY>=-90&&info->tiltY<=90)sample[1]=info->tiltY;if((info->penMask&PEN_MASK_ROTATION)&&info->rotation<360)sample[2]=int(info->rotation);}
  const auto weak=weak_from_this();const auto life=pad->sensorLifetime();const auto generation=pad->sensorEpoch();const auto epoch=epoch_;
  os::Event event;event.setType(os::Event::Callback);event.setWindow(base::AddRef(e_.display()->nativeWindow()));event.setCallback([weak,life,generation,epoch,pad,sample]{if(auto self=weak.lock()){auto callback=new ui::CallbackMessage([weak,life,generation,epoch,pad,sample]{if(auto owner=weak.lock();owner&&owner->epoch_==epoch)if(auto token=life.lock();token&&*token==generation&&pad->isVisible())pad->observePenSensors(sample);});callback->setRecipient(&self->e_);ui::Manager::getDefault()->enqueueMessage(callback);}});os::queue_event(event);
 }
 // Same Windows packet source as existing touch/sensor handling. This only
 // publishes observations; all capture/routing continues below unchanged.
 void observePointer(UINT message,WPARAM wp){
  using namespace pointer_observation;
  if(listeners.empty())return;
  const unsigned id=GET_POINTERID_WPARAM(wp);
  if(message==WM_POINTERCAPTURECHANGED){if(auto found=observedDown_.find(id);found!=observedDown_.end()){enqueueObservation({{Phase::Cancel,id,found->second,{},0,{}}});observedDown_.erase(found);}return;}
  if(message==WM_CANCELMODE||(message==WM_ACTIVATEAPP&&!wp)){std::vector<Sample> values;for(const auto& [pointer,type]:observedDown_)values.push_back({Phase::Cancel,pointer,type,{},0,{}});observedDown_.clear();enqueueObservation(values);return;}
  if(message!=WM_POINTERDOWN&&message!=WM_POINTERUPDATE&&message!=WM_POINTERUP&&message!=WM_POINTERLEAVE)return;
  POINTER_INFO info{};if(!GetPointerInfo(id,&info))return;
  const auto type=info.pointerType==PT_PEN?os::PointerType::Pen:info.pointerType==PT_TOUCH?os::PointerType::Touch:os::PointerType::Mouse;
  const auto phase=(info.pointerFlags&POINTER_FLAG_CANCELED)?Phase::Cancel:message==WM_POINTERDOWN?Phase::Down:message==WM_POINTERUP?Phase::Up:message==WM_POINTERLEAVE?Phase::Leave:Phase::Move;
  if(phase==Phase::Down)observedDown_[id]=type;else if(phase==Phase::Up||phase==Phase::Cancel||phase==Phase::Leave)observedDown_.erase(id);
  std::vector<Sample> samples;
  auto append=[&](const POINTER_INFO& packet,std::optional<double> pressure,os::PointerType pointer){const auto point=e_.display()->nativeWindow()->pointFromScreen({packet.ptPixelLocation.x,packet.ptPixelLocation.y});const auto tick=GetTickCount64();static const double frequency=[] {LARGE_INTEGER value{};QueryPerformanceFrequency(&value);return double(value.QuadPart);}();const double time=packet.PerformanceCount&&frequency>0?double(packet.PerformanceCount)*1000/frequency:double(tick-DWORD(DWORD(tick)-packet.dwTime));Sample sample{phase,id,pointer,point,time,pressure};if(!samples.empty()){const auto& previous=samples.back();if(previous.point==sample.point&&previous.time==sample.time&&previous.pressure==sample.pressure&&previous.type==sample.type)return;}samples.push_back(sample);};
  if(info.pointerType==PT_PEN){
   POINTER_PEN_INFO pen{};const bool valid=GetPointerPenInfo(id,&pen)!=FALSE;
   auto appendPen=[&](const POINTER_PEN_INFO& packet){append(packet.pointerInfo,(packet.penMask&PEN_MASK_PRESSURE)?std::optional<double>(std::clamp(double(packet.pressure)/1024.,0.,1.)):std::nullopt,(packet.penFlags&PEN_FLAG_INVERTED)?os::PointerType::Eraser:os::PointerType::Pen);};
   if(message==WM_POINTERUPDATE&&info.historyCount>1){UINT32 count=info.historyCount;std::vector<POINTER_PEN_INFO> history(count);if(GetPointerPenInfoHistory(id,&count,history.data()))for(auto at=history.rbegin()+(history.size()-count);at!=history.rend();++at)appendPen(*at);}
   if(valid)appendPen(pen);else append(info,{},type);
  }else{
   if(message==WM_POINTERUPDATE&&info.historyCount>1){UINT32 count=info.historyCount;std::vector<POINTER_INFO> history(count);if(GetPointerInfoHistory(id,&count,history.data()))for(auto at=history.rbegin()+(history.size()-count);at!=history.rend();++at)append(*at,{},type);}
   append(info,info.pointerType==PT_MOUSE?std::optional<double>((info.pointerFlags&POINTER_FLAG_INCONTACT)?.5:0):std::nullopt,type);
  }
  enqueueObservation(samples);
 }
 void enqueueObservation(const std::vector<pointer_observation::Sample>& samples){pointer_observation::enqueue(e_.display(),samples);}
 static LRESULT CALLBACK procedure(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR, DWORD_PTR data){
  auto& self=*reinterpret_cast<TouchController*>(data);
  self.observePointer(msg,wp);
  if(msg==WM_NCDESTROY){self.hwnd_=nullptr;RemoveWindowSubclass(hwnd,procedure,reinterpret_cast<UINT_PTR>(&self));return DefSubclassProc(hwnd,msg,wp,lp);}
  if(msg>=WM_POINTERUPDATE&&msg<=WM_POINTERLEAVE){
   const unsigned id=GET_POINTERID_WPARAM(wp);POINTER_INFO info{};
   if(msg==WM_POINTERUPDATE&&self.e_.pending_==Editor::Pending::Preferences&&self.e_.preferenceSection_==12&&GetPointerInfo(id,&info)&&info.pointerType==PT_PEN){const auto at=self.e_.display()->nativeWindow()->pointFromScreen({info.ptPixelLocation.x,info.ptPixelLocation.y});POINTER_PEN_INFO pen{};self.enqueuePenSensors(at,GetPointerPenInfo(id,&pen)?&pen:nullptr);}
   if(GetPointerInfo(id,&info)&&info.pointerType==PT_TOUCH){const auto at=self.e_.display()->nativeWindow()->pointFromScreen({info.ptPixelLocation.x,info.ptPixelLocation.y});
    if(msg==WM_POINTERENTER&&self.available(at)){self.native_.insert(id);return 0;}
    if(msg==WM_POINTERDOWN&&self.available(at)&&self.e_.canvasViewport().contains(at)&&self.e_.frontWidgetAt(at,false)==&self.e_){self.native_.insert(id);self.nativeDown_.insert(id);self.enqueue(ui::kMouseDownMessage,id,at,false,1);return 0;}
    if(msg==WM_POINTERDOWN&&self.native_.erase(id)){DefSubclassProc(hwnd,WM_POINTERENTER,wp,lp);return DefSubclassProc(hwnd,msg,wp,lp);}
    if(self.native_.count(id)||self.nativeDown_.count(id)){if(msg==WM_POINTERUPDATE&&self.nativeDown_.count(id))self.enqueue(ui::kMouseMoveMessage,id,at,(info.pointerFlags&POINTER_FLAG_CANCELED)!=0,1);if(msg==WM_POINTERUP){self.nativeDown_.erase(id);self.enqueue(ui::kMouseUpMessage,id,at,(info.pointerFlags&POINTER_FLAG_CANCELED)!=0,0);}if(msg==WM_POINTERLEAVE)self.native_.erase(id);return 0;}
   }
  }
  if(msg==WM_POINTERCAPTURECHANGED){const unsigned id=GET_POINTERID_WPARAM(wp);if(self.nativeDown_.erase(id)){self.enqueue(ui::kMouseUpMessage,id,{},true,0);return 0;}if(self.native_.count(id))return 0;}
  // Windows' promoted compatibility mouse must not turn a navigation tap
  // into a second paint stroke. Touch-origin mouse packets carry this tag.
  if(msg>=WM_MOUSEFIRST&&msg<=WM_MOUSELAST&&(GetMessageExtraInfo()&0xffffff00)==0xff515700&&(GetMessageExtraInfo()&0x80)&&(!self.native_.empty()||!self.nativeDown_.empty()))return 0;
  return DefSubclassProc(hwnd,msg,wp,lp);
 }
 static void smoke(Editor&);
};
void initializeTouchInput(Editor& e){TouchController::get(e);}
bool routeTouchInput(Editor& e,ui::Message* msg){return TouchController::get(e)->route(msg);}
void finishTouchInput(Editor& e){if(auto p=std::dynamic_pointer_cast<TouchController>(e.getProperty("moonsprite.touch-input")))p->finish();}
void smokeTouchInput(Editor& e){TouchController::smoke(e);}
bool touchInputActive(const Editor& e){if(auto p=std::dynamic_pointer_cast<TouchController>(e.getProperty("moonsprite.touch-input")))return p->active();return false;}
bool touchNavigationActive(const Editor& e){if(auto p=std::dynamic_pointer_cast<TouchController>(e.getProperty("moonsprite.touch-input")))return p->activeNavigation();return false;}
void disposeTouchInput(Editor& e){if(auto p=std::dynamic_pointer_cast<TouchController>(e.getProperty("moonsprite.touch-input")))p->dispose();}
void TouchController::smoke(Editor& e){
 auto require=[](bool ok,const char* why){if(!ok)throw std::runtime_error(why);};
 auto controller=get(e);auto& c=*controller;const auto preferences=e.runtimePreferences_;const auto visibility=e.tabletVisibility_;e.runtimePreferences_.set("tablet.assistPanel","2");e.syncTabletPanel();ui::Manager::getDefault()->generateMessages();ui::Manager::getDefault()->dispatchMessages();
 const auto down=ui::kMouseDownMessage,move=ui::kMouseMoveMessage,up=ui::kMouseUpMessage;
 auto setup=[&](int mode=0){c.finish();e.replaceDocumentForSmoke(Document(100,100));e.pending_=Editor::Pending::None;e.homeOpen_=false;e.documentOpen_=true;e.commands_[1]->Click();e.currentTools().brushProfiles[0].size=1;e.currentView().zoom=1;e.currentView().rotation={};e.runtimePreferences_.set("tablet.tablet.touchMode.Select",std::to_string(mode));e.runtimePreferences_.set("tablet.tablet.api.Select","0");e.runtimePreferences_.set("tablet.tablet.twoFingerZoomEnabled","true");e.runtimePreferences_.set("tablet.tablet.twoFingerRotateEnabled","false");e.runtimePreferences_.set("tablet.gestureUndoEnabled","true");e.runtimePreferences_.set("tablet.rotationSnapEnabled","true");e.runtimePreferences_.set("tablet.longPressEyedropper","false");e.refresh();const auto area=e.canvasViewport();const int size=int(std::lround(100*e.canvasScale()));e.currentView().canvas={area.x+(area.w-size)/2,area.y+(area.h-size)/2,size,size};e.requestFocus();};
 auto positions=[&]{const auto mid=e.canvasViewport().center();return std::array<gfx::Point,3>{mid-gfx::Point{25*uiScale,0},mid+gfx::Point{25*uiScale,0},mid+gfx::Point{75*uiScale,0}};};
 setup();auto p=positions();const auto blank=e.currentDocument().canvasPixels();const auto history=e.currentDocument().historyPosition();const auto initial=c.view();
 c.contact(down,7,p[0]);c.contact(down,2,p[1]);c.contact(move,2,p[2]);require(std::abs(e.currentView().zoom-2)<.001,"Touch pan-pinch uses actual contact IDs and native zoom");
 c.contact(up,2,p[2]);require(!c.pinching_&&c.contacts_.size()==1&&e.hasCapture(),"Touch pinch returns remaining contact to pan");c.contact(move,7,p[0]+gfx::Point{20*uiScale,0});c.contact(up,7,p[0]+gfx::Point{20*uiScale,0});require(!e.hasCapture()&&c.contacts_.empty()&&e.currentDocument().canvasPixels()==blank&&e.currentDocument().historyPosition()==history,"Touch navigation is view-only and releases ownership");
 setup();p=positions();const auto beforeCancel=c.view();c.contact(down,1,p[0]);c.contact(down,2,p[1]);c.contact(move,2,p[2]);c.contact(up,2,p[2],true);require(c.contacts_.empty()&&!e.hasCapture()&&e.currentView().canvas==beforeCancel.canvas&&e.currentView().zoom==beforeCancel.zoom,"Touch cancel restores initial view and contact membership");c.contact(move,1,p[2]);require(e.currentView().canvas==beforeCancel.canvas,"Canceled remaining touch stays ignored");c.contact(down,2,p[0]);require(c.contacts_.size()==1,"Reused canceled pointer ID starts fresh pan");c.contact(up,2,p[0]);
 // Legacy tap recognizer: only after all fingers lift, <=300ms, movement<=7.
 for(int fingers:{2,3}){setup();p=positions();e.currentDocument().beginStroke({1,1},0xff123456);e.currentDocument().commitStroke();const auto h=e.currentDocument().historyPosition();if(fingers==3)e.requestHistoryAction(workspace::HistoryAction::Undo);const auto base=e.currentDocument().historyPosition();const auto time=GetTickCount64();for(int i=0;i<fingers;++i)c.contact(down,unsigned(i+1),p[i],false,1,time);for(int i=0;i<fingers-1;++i)c.contact(up,unsigned(i+1),p[i],false,0,time+100);require(e.currentDocument().historyPosition()==base,"Touch tap waits for final lift");c.contact(up,unsigned(fingers),p[fingers-1],false,0,time+100);require(e.currentDocument().historyPosition()==(fingers==2?h-1:h),"Two/three touch tap shared Undo/Redo");}
 for(int reason=0;reason<3;++reason){setup();p=positions();e.currentDocument().beginStroke({1,1},0xff123456);e.currentDocument().commitStroke();const auto h=e.currentDocument().historyPosition(),time=GetTickCount64();c.contact(down,1,p[0],false,1,time);c.contact(down,2,p[1],false,1,time);if(reason==0)c.contact(move,2,p[2]);if(reason==2)e.runtimePreferences_.set("tablet.gestureUndoEnabled","false");c.contact(up,1,p[0],false,0,time+(reason==1?301:100));c.contact(up,2,reason==0?p[2]:p[1],false,0,time+(reason==1?301:100));require(e.currentDocument().historyPosition()==h,"Moved/held/disabled touch gesture does not undo");}
 setup();p=positions();c.contact(down,1,p[0]);c.contact(down,2,p[1]);c.contact(move,2,p[2]);const auto pairView=c.view();c.contact(down,3,p[2]+gfx::Point{20*uiScale,0});c.contact(move,3,p[2]+gfx::Point{40*uiScale,0});require(c.pair_==std::array<unsigned,2>{1,2}&&e.currentView().zoom==pairView.zoom&&e.currentView().canvas==pairView.canvas,"Third contact does not replace original pinch pair");c.contact(up,2,p[2]);const auto rebased=c.view();c.contact(move,3,p[2]+gfx::Point{40*uiScale,0});require(e.currentView().zoom==rebased.zoom&&e.currentView().canvas==rebased.canvas,"Pinch pair rebases without view jump");c.finish();
 for(int late=0;late<3;++late){setup(1);p=positions();const auto pixels=e.currentDocument().canvasPixels();const auto h=e.currentDocument().historyPosition(),time=GetTickCount64();c.contact(down,1,p[0],false,1,time);if(!e.currentDocument().strokeActive()){const auto pixel=e.canvasPoint(p[0]);throw std::runtime_error("Draw-mode finger transaction: mode="+std::to_string(c.mode())+" drawing="+std::to_string(c.drawing_)+" contacts="+std::to_string(c.contacts_.size())+" ignored="+std::to_string(c.ignored_.size())+" capture="+std::to_string(e.hasCapture())+" owns="+std::to_string(e.canvasOwnsPointer(p[0]))+" pixel="+std::to_string(pixel.x)+","+std::to_string(pixel.y)+" canvas="+std::to_string(e.currentView().canvas.x)+","+std::to_string(e.currentView().canvas.y)+","+std::to_string(e.currentView().canvas.w)+","+std::to_string(e.currentView().canvas.h)+" tools="+std::to_string(e.currentTools().selectionTool)+std::to_string(e.currentTools().eyedropperTool)+std::to_string(e.currentTools().handTool)+" status="+utf8Text(e.status_));}if(late==1)c.contact(move,1,p[0]+gfx::Point{10*uiScale,0},false,1,time+20);c.contact(down,2,p[1],false,1,time+(late==2?161:50));if(late==0){require(!e.currentDocument().strokeActive()&&e.currentDocument().canvasPixels()==pixels&&c.contacts_.size()==2,"Quick second finger rolls back first stroke for navigation");c.contact(move,2,p[2]);require(e.currentView().zoom>1,"Draw mode second finger pinch");}else require(e.currentDocument().strokeActive()&&c.contacts_.size()==1&&c.ignored_.count(2),"Established finger drawing keeps ownership");c.finish();require(e.currentDocument().historyPosition()==h&&e.currentDocument().canvasPixels()==pixels,"Canceled touch drawing retains history and pixels");}
 setup(1);p=positions();const auto drawingHistory=e.currentDocument().historyPosition();c.contact(down,1,p[0]);c.contact(move,1,p[0]+gfx::Point{5*uiScale,0});c.contact(up,1,p[0]+gfx::Point{5*uiScale,0});require(e.currentDocument().historyPosition()==drawingHistory+1&&!e.currentDocument().strokeActive(),"Finger draw commits exactly once");
 setup(2);p=positions();const auto disabled=c.view();c.contact(down,1,p[0]);c.contact(move,1,p[2]);c.contact(up,1,p[2]);require(c.contacts_.empty()&&e.currentView().canvas==disabled.canvas&&!e.currentDocument().strokeActive(),"Disabled touch consumes without navigation or painting");
 setup();p=positions();e.runtimePreferences_.set("tablet.tablet.api.Select","2");c.contact(down,1,p[0]);require(c.contacts_.size()==1,"Disabled pen API preserves touch navigation");c.finish();
 setup();p=positions();ui::MouseMessage penDown(down,os::PointerType::Pen,ui::kButtonLeft,ui::kKeyNoneModifier,p[0]),penUp(up,os::PointerType::Pen,ui::kButtonLeft,ui::kKeyNoneModifier,p[0]);c.route(&penDown);c.contact(down,1,p[0]);c.route(&penUp);c.contact(move,1,p[2]);require(c.contacts_.empty()&&c.ignored_.count(1),"Palm stays ignored after pen releases");c.contact(down,2,p[0],false,1,c.penReleased_+179);require(c.ignored_.count(2),"Pen release palm suppression lasts180ms");c.contact(up,1,p[0]);c.contact(up,2,p[0]);c.contact(down,3,p[0],false,1,c.penReleased_+180);require(c.contacts_.size()==1,"Fresh contact after pen cooldown navigates");c.finish();
 setup(1);p=positions();const auto prePen=e.currentDocument().canvasPixels();c.contact(down,1,p[0]);c.route(&penDown);require(c.contacts_.empty()&&c.ignored_.count(1)&&!e.currentDocument().strokeActive()&&e.currentDocument().canvasPixels()==prePen,"Pen arrival cancels finger stroke and ignores old contacts");c.finish();
 // Rotation and zoom are independent, including mirrored and canvas-pivot views.
 for(int pivot:{0,1,2})for(bool mirror:{false,true}){setup();p=positions();e.runtimePreferences_.set("editing.rotationIndicatorPosition.Select",std::to_string(pivot));e.runtimePreferences_.set("tablet.tablet.twoFingerZoomEnabled","false");e.runtimePreferences_.set("tablet.tablet.twoFingerRotateEnabled","true");e.currentView().rotation.mirrorX=mirror;c.contact(down,1,p[0]);c.contact(down,2,p[1]);c.contact(move,2,p[0]+gfx::Point{2*uiScale,50*uiScale});require(std::abs(e.currentView().rotation.degrees-90)<.001&&e.currentView().zoom==1,"Touch near90degree rotation snap and independent zoom gate");e.runtimePreferences_.set("tablet.rotationSnapEnabled","false");c.contact(move,2,p[0]+gfx::Point{2*uiScale,50*uiScale});require(e.currentView().rotation.degrees>87&&e.currentView().rotation.degrees<89,"Touch rotation snap disabled retains angle");c.finish();}
 setup();p=positions();e.currentDocument().beginStroke({50,50},0xff775533);e.currentDocument().commitStroke();const auto sampleAt=e.canvasDocumentToDisplay({50.5,50.5});e.runtimePreferences_.set("tablet.longPressEyedropper","true");const auto samplePixels=e.currentDocument().canvasPixels();const auto sampleHistory=e.currentDocument().historyPosition();const auto originalTool=workspace::DeviceToolFlags::capture(e.currentTools());c.contact(down,1,sampleAt);require(c.hold_.isRunning()&&!c.sampling_,"Touch stationary hold arms native timer");c.hold();require(c.sampling_&&e.currentTools().eyedropperTool&&e.currentDocument().palette().primary==0xff775533,"Touch hold routes actual foreground eyedropper");c.contact(move,1,sampleAt);c.contact(up,1,sampleAt);require(!c.sampleSaved_&&workspace::DeviceToolFlags::capture(e.currentTools()).flags==originalTool.flags&&e.currentDocument().canvasPixels()==samplePixels&&e.currentDocument().historyPosition()==sampleHistory,"Touch sampling restores tool and preserves pixels/history");c.contact(down,1,sampleAt);c.contact(move,1,sampleAt+gfx::Point{8*uiScale,0});require(!c.hold_.isRunning(),"Moving more than7px cancels long press");c.finish();require(!c.hold_.isRunning(),"Touch reset clears hold timer");
 setup();p=positions();const auto beforeBlur=c.view();c.contact(down,1,p[0]);c.contact(move,1,p[2]);ui::FocusMessage blur(ui::kFocusLeaveMessage,&e,nullptr);e.observeTabletInput(&blur);require(c.contacts_.empty()&&e.currentView().canvas==beforeBlur.canvas&&!e.hasCapture(),"Window blur resets touch and restores navigation");e.requestFocus();
 // Verify the production OS FIFO -> UI FIFO adapter and stale reset epoch.
 setup();p=positions();c.enqueue(down,9,p[0],false,1);c.enqueue(down,4,p[1],false,1);c.enqueue(move,4,p[2],false,1);ui::Manager::getDefault()->generateMessages();ui::Manager::getDefault()->dispatchMessages();require(c.contacts_.size()==2&&e.currentView().zoom==2,"Native touch FIFO retains IDs and order");c.enqueue(move,4,p[1],false,1);c.finish();ui::Manager::getDefault()->generateMessages();ui::Manager::getDefault()->dispatchMessages();require(c.contacts_.empty()&&e.currentView().zoom==1,"Stale queued contact cannot cross reset epoch");
 setup();p=positions();c.contact(down,1,p[0]);auto owner=e.activeSession_;e.addProject(Document(8,8));require(c.contacts_.empty()&&!e.hasCapture(),"Project switch resets contact owner before activation");const auto at=std::find(e.projects_.begin(),e.projects_.end(),owner);require(at!=e.projects_.end(),"Touch owner project retained");e.activateProject(std::size_t(at-e.projects_.begin()));
 e.showPreferences();e.preferenceTabs_[12]->Click();auto row=[&](const char* key)->ui::Widget*{for(std::size_t i=0;i<preferences::catalog().size();++i)if(std::string(preferences::catalog()[i].id)==key)return e.preferenceRows_[i];return nullptr;};
 for(const auto key:{"tablet.tablet.touchMode.Select","tablet.tablet.twoFingerZoomEnabled","tablet.tablet.twoFingerRotateEnabled","tablet.gestureUndoEnabled","tablet.rotationSnapEnabled","tablet.longPressEyedropper"})require(row(key)&&row(key)->isEnabled(),"Touch preferences actual native controls enabled");auto field=dynamic_cast<PixelDropdown*>(row("tablet.tablet.touchMode.Select"));require(field,"Touch mode actual native dropdown");field->setSelectedIndex(2,true);e.resolve(false);require(e.runtimePreferences_.index("tablet.tablet.touchMode.Select")==0,"Touch preferences Cancel");e.showPreferences();e.preferenceTabs_[12]->Click();field=dynamic_cast<PixelDropdown*>(row("tablet.tablet.touchMode.Select"));field->setSelectedIndex(2,true);require(e.applyPreferences(),"Touch preferences Apply");e.resolve(false);require(e.runtimePreferences_.index("tablet.tablet.touchMode.Select")==2,"Touch preferences persisted through actual Apply");
 c.finish();
 // Exercise the actual panel output and timers; render the real widget tree
 // offscreen because a hidden native framebuffer can be entirely black.
 e.setTabletVisible(true);e.refresh();ui::Manager::getDefault()->generateMessages();ui::Manager::getDefault()->dispatchMessages();e.requestFocus();
 const auto panelBounds=e.tabletPanel_->bounds();e.tabletPanel_->setBounds({e.bounds().x+40,e.bounds().y+40,260*uiScale,360*uiScale});
 const auto output=e.assets_.parent_path()/"touch-navigation-owned";std::filesystem::create_directories(output);std::ofstream(output/"test-owned.marker")<<"touch input diagnostic";
 auto panelFrame=[&](const char* name){const auto r=e.tabletPanel_->bounds();auto frame=os::instance()->makeRgbaSurface(e.bounds().x2(),e.bounds().y2());frame->clear();auto layer=e.display()->backLayer();const auto original=layer->surface();struct Restore{ui::UILayerRef layer;os::SurfaceRef surface;~Restore(){layer->setSurface(surface);}}restore{layer,original};layer->setSurface(frame);std::vector<ui::Widget*> widgets{e.tabletPanel_};for(std::size_t i=0;i<widgets.size();++i){auto widget=widgets[i];if(!widget->isVisible())continue;for(auto child:widget->children())widgets.push_back(child);const auto visible=widget->bounds()&r;if(visible.isEmpty())continue;ui::PaintMessage message(0,visible);widget->sendMessage(&message);}auto crop=os::instance()->makeRgbaSurface(r.w,r.h);crop->clear();ui::Graphics local(crop);local.drawSurface(frame.get(),r,{0,0,r.w,r.h},os::Sampling(),nullptr);writeSmokeFrame(crop.get(),output/name);};
 e.tabletPanel_->feedback(U"长按取色",true);require(e.tabletPanel_->feedbackText()==U"长按取色","Actual tablet holding feedback");panelFrame("holding.bmp");
 e.tabletPanel_->feedback(U"旋转已吸附");const auto feedbackRow=e.tabletPanel_->children().front();require(feedbackRow->bounds().y2()<=e.tabletPanel_->control("confirm")->bounds().y&&feedbackRow->bounds().h>0,"Tablet feedback cannot overlap footer controls");panelFrame("snap.bmp");
 const auto timerUntil=std::chrono::steady_clock::now()+std::chrono::milliseconds(1800);while(!e.tabletPanel_->feedbackText().empty()&&std::chrono::steady_clock::now()<timerUntil){ui::Manager::getDefault()->generateMessages();ui::Manager::getDefault()->dispatchMessages();std::this_thread::sleep_for(std::chrono::milliseconds(16));}require(e.tabletPanel_->feedbackText().empty(),"Actual native tablet feedback expires1600ms");panelFrame("cleared.bmp");
 e.tabletPanel_->setBounds(panelBounds);c.finish();
 // Real native sensor decoder -> OS FIFO -> UI FIFO -> actual modal pad.
 // Flags persist exactly as legacy; raw telemetry ignores drawing preferences.
 e.runtimePreferences_.set("tablet.tablet.api.Select","2");e.runtimePreferences_.set("tablet.tablet.tiltEnabled","false");e.runtimePreferences_.set("tablet.tablet.twistEnabled","false");
 e.showPreferences();e.preferenceTabs_[12]->Click();auto tilt=dynamic_cast<PixelSwitch*>(row("tablet.tablet.tiltEnabled")),twist=dynamic_cast<PixelSwitch*>(row("tablet.tablet.twistEnabled"));require(tilt&&twist&&tilt->isEnabled()&&twist->isEnabled(),"Sensor preference controls enabled independently of pen drawing API");tilt->Click();twist->Click();e.resolve(false);require(!e.runtimePreferences_.flag("tablet.tablet.tiltEnabled")&&!e.runtimePreferences_.flag("tablet.tablet.twistEnabled"),"Sensor flags Cancel preserves both values");
 e.showPreferences();e.preferenceTabs_[12]->Click();tilt->Click();twist->Click();require(e.applyPreferences(),"Sensor flags actual Apply");e.resolve(false);require(e.runtimePreferences_.flag("tablet.tablet.tiltEnabled")&&e.runtimePreferences_.flag("tablet.tablet.twistEnabled"),"Sensor flags Apply persists both values");
 e.runtimePreferences_.set("tablet.tablet.tiltEnabled","false");e.runtimePreferences_.set("tablet.tablet.twistEnabled","false");e.showPreferences();e.preferenceTabs_[12]->Click();auto pad=dynamic_cast<TabletInputPad*>(row("tablet.inputTest"));require(pad,"Sensor diagnostic pad exists");for(std::size_t i=0;i<preferences::catalog().size();++i)if(std::string(preferences::catalog()[i].id)=="tablet.inputTest")e.preferenceContentPixels_=e.preferenceRowY_[i]*uiScale;e.layoutModal();
 auto drain=[] {ui::Manager::getDefault()->generateMessages();ui::Manager::getDefault()->dispatchMessages();};drain();const auto atPad=pad->canvasBounds().center();const auto originalPixels=e.currentDocument().canvasPixels();const auto originalHistory=e.currentDocument().historyPosition(),originalRevision=e.currentDocument().revision();
 auto padMove=[&](os::PointerType pointer){ui::MouseMessage m(move,pointer,ui::kButtonNone,ui::kKeyNoneModifier,atPad,{},false,.5f);m.setDisplay(e.display());pad->onProcessMessage(&m);};
 POINTER_PEN_INFO pen{};pen.penMask=PEN_MASK_TILT_X|PEN_MASK_TILT_Y|PEN_MASK_ROTATION;pen.tiltX=-90;pen.tiltY=90;pen.rotation=359;c.enqueuePenSensors(atPad,&pen);drain();padMove(os::PointerType::Pen);require(pad->penSensors()==TabletInputPad::PenSensors{-90,90,359},"Actual pen mask preserves signed tilt and rotation boundaries");require(pad->telemetry()[2].find(U"359°")!=std::u32string::npos,"Sensor values use actual telemetry row");
 {const auto r=pad->bounds();auto frame=os::instance()->makeRgbaSurface(r.w,r.h);frame->clear();ui::Graphics g(frame);ui::PaintEvent ev(pad,&g);pad->onPaint(ev);writeSmokeFrame(frame.get(),output/"pen-sensors.bmp");}
 const auto sample=pad->penSensors();pad->clear();require(pad->penSensors()==sample,"Clear keeps last sensor telemetry like legacy");
 pen.tiltX=0;pen.tiltY=0;pen.rotation=0;c.enqueuePenSensors(atPad,&pen);drain();require(pad->penSensors()==TabletInputPad::PenSensors{0,0,0},"Zero sensor values are available, distinct from missing data");
 pen.penMask=PEN_MASK_TILT_Y;pen.tiltY=-23;c.enqueuePenSensors(atPad,&pen);drain();require(pad->penSensors()==TabletInputPad::PenSensors{std::nullopt,-23,std::nullopt},"Per-sensor masks never retain unsupported values");
 pen.penMask=PEN_MASK_TILT_X|PEN_MASK_TILT_Y|PEN_MASK_ROTATION;pen.tiltX=-91;pen.tiltY=91;pen.rotation=360;c.enqueuePenSensors(atPad,&pen);drain();require(pad->penSensors()==TabletInputPad::PenSensors{},"Invalid driver sensor ranges remain unavailable");
 pen.tiltX=12;pen.tiltY=-34;pen.rotation=278;c.enqueuePenSensors(atPad,&pen);drain();padMove(os::PointerType::Eraser);require(pad->penSensors()==TabletInputPad::PenSensors{12,-34,278},"Pen eraser retains raw sensors");padMove(os::PointerType::Mouse);require(pad->penSensors()==TabletInputPad::PenSensors{},"Mouse never displays stale pen sensor values");
 auto earlierMouse=new ui::CallbackMessage([&]{padMove(os::PointerType::Mouse);});earlierMouse->setRecipient(&e);ui::Manager::getDefault()->enqueueMessage(earlierMouse);c.enqueuePenSensors(atPad,&pen);drain();require(pad->penSensors()==TabletInputPad::PenSensors{12,-34,278},"Earlier mouse input must not discard later queued pen sample");
 c.enqueuePenSensors(atPad,&pen);c.enqueuePenSensors(atPad,nullptr);drain();require(pad->penSensors()==TabletInputPad::PenSensors{},"Native pen query failure clears prior values in FIFO order");
 c.enqueuePenSensors(e.bounds().origin(),&pen);drain();require(pad->penSensors()==TabletInputPad::PenSensors{},"Off-pad pen sample does not mutate test telemetry");c.enqueuePenSensors(atPad,&pen);c.finish();drain();require(pad->penSensors()==TabletInputPad::PenSensors{},"Controller blur/reset invalidates queued sensor sample");
 c.enqueuePenSensors(atPad,&pen);e.preferenceTabs_[5]->Click();e.preferenceTabs_[12]->Click();drain();require(pad->penSensors()==TabletInputPad::PenSensors{},"Queued pen telemetry cannot cross settings tab unmount");
 e.resolve(false);drain();require(e.currentDocument().canvasPixels()==originalPixels&&e.currentDocument().historyPosition()==originalHistory&&e.currentDocument().revision()==originalRevision,"Raw pen sensors never mutate artwork or history");
 e.tabletVisibility_=visibility;e.runtimePreferences_=preferences;e.replaceDocumentForSmoke(Document());e.refresh();
}
}
