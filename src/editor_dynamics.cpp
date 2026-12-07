#include "editor.h"
#include "brush_preference_write.h"
#include "tool_property_popup.h"
#include "native_preferences_language.h"
#include "ui/tooltips.h"
#include "brush_dynamics_range.h"
namespace moon::editor {
namespace {

// State belongs to the popup, not the document. Keep the original range and
// telemetry; adapting the React panel must not change the stroke resolver.
constexpr int inset=DialogLayout::inset,gap=DialogLayout::gap,group=DialogLayout::group;
constexpr int mappingColumnY=DialogLayout::bodyTop+UiSpacing::labelHeight+gap;
constexpr int mappingRowsY=mappingColumnY+UiSpacing::labelHeight+gap;
constexpr int numericWidth=56;

class DynamicsPanelState final:public ui::Property,public ui::Widget {
 ToolPropertyPopup& popup_;
 std::function<bool(gfx::Point)> keepPoint_;
 std::function<bool(ui::Widget*)> keepFocus_;
public:
 ui::TooltipManager tips;
 std::array<PixelButton*,4> rows{};
 std::array<PixelButton*,4> fieldLabels{};
 std::array<PixelSlider*,2> output{};
 std::vector<ui::Widget*> details;
 PixelButton *heading=nullptr,*empty=nullptr,*outputTitle=nullptr,*inputTitle=nullptr,*curveTitle=nullptr,*directionTitle=nullptr;
 ui::Widget* gradient=nullptr;
 int width=0,effectWidth=0;bool menuActive=false;ui::Widget* menuWidget=nullptr;std::uint64_t document=0;
 DynamicsPanelState(ToolPropertyPopup& popup,std::function<bool(gfx::Point)> point,std::function<bool(ui::Widget*)> focus):ui::Property("moonsprite.dynamics-panel"),ui::Widget(ui::kGenericWidget),popup_(popup),keepPoint_(std::move(point)),keepFocus_(std::move(focus)){
  for(auto type:{ui::kMouseDownMessage,ui::kKeyDownMessage,ui::kFocusLeaveMessage,ui::kFocusEnterMessage})ui::Manager::getDefault()->addMessageFilter(type,this);
 }
 ~DynamicsPanelState()override{ui::Manager::getDefault()->removeMessageFilterFor(this);}
 bool onProcessMessage(ui::Message* message)override{
  if(!popup_.parent()||!popup_.isVisible())return false;
  auto manager=ui::Manager::getDefault();
  // Native MenuBox opens without a normal focused child. Its modal loop owns
  // focus/Escape until it closes; pointer dismissal must still check both windows.
  if(menuActive&&message->type()!=ui::kMouseDownMessage)return false;
  if(message->type()==ui::kFocusLeaveMessage&&!static_cast<ui::FocusMessage*>(message)->newFocus()&&!manager->getFocus()){popup_.closeWindow(nullptr);return false;}
  if(message->type()==ui::kMouseDownMessage){auto mouse=static_cast<ui::MouseMessage*>(message);if(menuWidget&&menuWidget->window()&&menuWidget->window()->bounds().contains(mouse->positionForDisplay(menuWidget->display())))return false;auto point=static_cast<ui::MouseMessage*>(message)->positionForDisplay(popup_.display());if(!popup_.bounds().contains(point)&&!keepPoint_(point))popup_.closeWindow(nullptr);}
  if(message->type()==ui::kFocusEnterMessage){auto focus=manager->getFocus();if(focus&&!keepFocus_(focus))popup_.closeWindow(nullptr);}
  if(message->type()==ui::kKeyDownMessage&&static_cast<ui::KeyMessage*>(message)->scancode()==ui::kKeyEsc){
   // Numeric drafts consume their own first Escape before the panel closes.
   if(!dynamic_cast<PixelEntry*>(manager->getFocus()))popup_.closeWindow(nullptr);
  }
  return false;
 }
};
std::shared_ptr<DynamicsPanelState> dynamicsPanel(ToolPropertyPopup& popup){return std::dynamic_pointer_cast<DynamicsPanelState>(popup.getProperty("moonsprite.dynamics-panel"));}
constexpr const char32_t* effectKeys[]{U"toolOptions.pressureEffectSize",U"toolOptions.pressureEffectStrength",U"toolOptions.pressureEffectGradient",U"toolOptions.pressureEffectAngle"};
constexpr const char32_t* ditherKeys[]{U"toolOptions.gradientDither.none",U"toolOptions.gradientDither.bayer2",U"toolOptions.gradientDither.bayer4",U"toolOptions.gradientDither.bayer8",U"toolOptions.gradientDither.checker",U"toolOptions.gradientDither.diagonalLeft",U"toolOptions.gradientDither.diagonalRight",U"toolOptions.gradientDither.horizontal",U"toolOptions.gradientDither.vertical"};
// Modeless popup key routing visits controls before the focused range thumb.
// Only the focused output slider may consume arrow keys.
class DynamicsOutputSlider final:public PixelSlider {
public:using PixelSlider::PixelSlider;
 bool onProcessMessage(ui::Message* message)override{if((message->type()==ui::kKeyDownMessage||message->type()==ui::kKeyUpMessage)&&!hasFocus())return false;return PixelSlider::onProcessMessage(message);}
};
class DynamicsGradient final:public ui::Widget {
 const Skin& skin_;std::function<std::pair<Pixel,Pixel>()> colors_;
public:
 DynamicsGradient(const Skin& skin,std::function<std::pair<Pixel,Pixel>()> colors):ui::Widget(ui::kGenericWidget),skin_(skin),colors_(std::move(colors)){setTransparent(true);}
 void onPaint(ui::PaintEvent& event)override{auto& g=*event.graphics();UiPaintScale scale(g);const auto r=uiLogical(clientBounds());auto [a,b]=colors_();for(int x=0;x<r.w;++x){const double t=x<14?0:x>=r.w-14?1:double(x-14)/std::max(1,r.w-29);auto channel=[&](int shift){return int(std::lround(((a>>shift)&255)*(1-t)+((b>>shift)&255)*t));};const int alpha=channel(24);for(int y=0;y<r.h;++y){const auto bg=skin_[((x/4+y/4)&1)?"panel":"background"];auto composite=[&](int shift){return (channel(shift)*alpha+int((bg>>shift)&255)*(255-alpha)+127)/255;};g.fillRect(gfx::rgba(composite(0),composite(8),composite(16)),{r.x+x,r.y+y,1,1});}}}
};

}
void Editor::loadDynamicsPreferences(){if(!getProperty("moonsprite.dynamics-telemetry"))setProperty(std::make_shared<BrushDynamicsTelemetry>([this]{return activeDocument_&&documentOpen_&&!homeOpen_?currentDocument().identity():std::uint64_t(0);},[this]{return display();}));currentTools().dynamicsPreferencesReadable=true;try{const auto path=dynamicsPreferenceOverride_.empty()?palettePreferencePath().parent_path()/"brush-dynamics-v6.txt":dynamicsPreferenceOverride_;BrushPreferenceReadScope readScope(path.parent_path());if(!std::filesystem::exists(path))return;currentTools().dynamicsPreferencesReadable=false;std::ifstream in(path);std::string version;dynamics::Settings settings;int sensor,curve,inverse;if(!(in>>version>>settings.gradientDither)||version!="brush-dynamics-v6")throw std::runtime_error("Invalid dynamics preferences");for(auto& m:settings.effects){if(!(in>>sensor>>m.outputMin>>m.outputMax>>m.inputMin>>m.inputMax>>curve>>inverse))throw std::runtime_error("Truncated dynamics preferences");m.sensor=dynamics::Sensor(sensor);m.curve=dynamics::Curve(curve);m.inverse=inverse!=0;}currentTools().brushDynamics=dynamics::normalize(settings);currentTools().dynamicsPreferencesReadable=true;}catch(...){status_=U"动态偏好读取失败，原记录已保留";}}
void Editor::saveDynamicsPreferences(){if(smoke_&&dynamicsPreferenceOverride_.empty())return;try{waitToolPreferenceWrites();currentTools().dynamicsPreferencesReadable=true;const auto path=dynamicsPreferenceOverride_.empty()?palettePreferencePath().parent_path()/"brush-dynamics-v6.txt":dynamicsPreferenceOverride_;std::filesystem::create_directories(path.parent_path());currentTools().brushDynamics=dynamics::normalize(currentTools().brushDynamics);saveBrushPreferences();std::ostringstream out;out<<"brush-dynamics-v6 "<<currentTools().brushDynamics.gradientDither<<'\n';for(const auto& m:currentTools().brushDynamics.effects)out<<int(m.sensor)<<' '<<m.outputMin<<' '<<m.outputMax<<' '<<m.inputMin<<' '<<m.inputMax<<' '<<int(m.curve)<<' '<<m.inverse<<'\n';const auto text=out.str();writeBrushPreferenceText(dynamicsPreferenceOverride_.empty()?palettePreferencePath().parent_path()/"brush-dynamics-v6.txt":dynamicsPreferenceOverride_,text,false);}catch(const std::exception& e){status_=U"动态偏好保存失败："+unicodeText(e.what());}}
void Editor::observeDynamicsInput(ui::Message* msg){if(msg->type()==ui::kFocusLeaveMessage){dynamicsSpeed_.reset();dynamicsPreviousPressure_.reset();dynamicsPressureProved_=false;dynamicsInput_.pressureAvailable=false;return;}if(msg->type()!=ui::kMouseDownMessage&&msg->type()!=ui::kMouseMoveMessage&&msg->type()!=ui::kMouseUpMessage)return;auto m=static_cast<ui::MouseMessage*>(msg);if(msg->type()==ui::kMouseDownMessage){dynamicsSpeed_.reset();dynamicsPreviousPressure_.reset();dynamicsPressureProved_=false;}const bool pen=m->pointerType()==os::PointerType::Pen||m->pointerType()==os::PointerType::Eraser,touch=m->pointerType()==os::PointerType::Touch;const bool available=dynamics::reliablePressure(pen,touch,m->pressure(),dynamicsPreviousPressure_,dynamicsPressureProved_);if(available)dynamicsPressureProved_=true;dynamicsInput_.pressure=m->pressure();dynamicsInput_.pressureAvailable=available&&(!pen||runtimePreferences_.flag("tablet.tablet.pressureEnabled"));dynamicsPreviousPressure_=m->pressure();const auto now=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();dynamicsInput_.speed=dynamics::trackSpeed(dynamicsSpeed_,double(m->position().x)/uiScale,double(m->position().y)/uiScale,now);if(dynamicsPopup_&&dynamicsPopup_->isVisible()&&dynamicsChart_)dynamicsChart_->invalidate();}
dynamics::Resolved Editor::resolveDynamics(bool initial){const auto base=currentTools().smoothTool?currentTools().smoothBrush:activeStrokeBrush();auto resolved=dynamics::resolve(currentTools().brushDynamics,dynamicsInput_,base.size);if(!currentTools().smoothTool&&currentTools().pencilImageBrush&&currentTools().pencilImageBrush->intrinsicSize)resolved.size=base.size;if(!initial){if(dynamicsInput_.speed>1.5){if(currentTools().brushDynamics.effects[0].sensor!=dynamics::Sensor::Pressure)resolved.size=dynamics::rounded(std::clamp(double(resolved.size),dynamicsLast_.size-std::max(1.,dynamicsLast_.size*.2),dynamicsLast_.size+std::max(1.,dynamicsLast_.size*.2)));if(currentTools().brushDynamics.effects[1].sensor!=dynamics::Sensor::Pressure)resolved.opacity=std::clamp(resolved.opacity,dynamicsLast_.opacity-.2,dynamicsLast_.opacity+.2);}if(currentTools().brushDynamics.effects[0].sensor!=dynamics::Sensor::Pressure&&!(currentTools().pencilImageBrush&&currentTools().pencilImageBrush->intrinsicSize)){const double distance=dynamicsRasterDistance_;resolved.size=dynamics::smoothSize(dynamicsLast_.size,resolved.size,base.size,distance);}}dynamicsLast_=resolved;return resolved;}
void Editor::beginDynamicBrush(ui::MouseMessage* mouse,Point point,const std::unordered_map<std::size_t,Pixel>* baseline,bool initial){
 const auto b=activeStrokeBrush();const bool tilePaint=currentDocument().activeMaskId().empty()&&currentDocument().layer().kind=="tilemap"&&currentDocument().tilemapMode()==tiles::Mode::Paint;
 isoBrushStroke_=ordinaryBrushTool()&&isoLineAlignmentActive()&&!tilePaint;
 dynamicsStroke_=ordinaryBrushTool()&&std::any_of(currentTools().brushDynamics.effects.begin(),currentTools().brushDynamics.effects.end(),[](auto m){return m.sensor!=dynamics::Sensor::None;})&&!tilePaint;
 currentDocument().beginStroke(point,strokeColor_,b,currentTools().pencilImageBrush?&*currentTools().pencilImageBrush:nullptr,currentTools().pencilImageBrushAngle,baseline,!dynamicsStroke_&&!isoBrushStroke_&&initial,mouse->right(),currentTools().eraser,tileRepeatIdentity_==currentDocument().identity()?currentView().tileRepeat:repeat::Mode::Off);
 if(!currentDocument().strokeActive())return;
 if(dynamicsStroke_){const auto foreground=currentDocument().palette().primary,background=currentDocument().palette().secondary;const bool secondary=strokeColor_==background&&strokeColor_!=foreground;currentDocument().configureStrokeDynamics(b,currentTools().pencilImageBrush?&*currentTools().pencilImageBrush:nullptr,secondary?foreground:background,strokeColor_,currentTools().brushDynamics.gradientDither);const auto v=resolveDynamics(true);if(!isoBrushStroke_)currentDocument().updateDynamicStroke(point,{point.x,point.y,v.size,dynamics::rounded(b.opacity*v.opacity),dynamics::wrapAngle(currentTools().pencilImageBrushAngle+v.angle),currentTools().eraser?std::nullopt:v.gradient},true);}
 if(isoBrushStroke_)beginIsometricBrush(mouse,point,initial);
}
void Editor::updateDynamicBrush(ui::MouseMessage* mouse,Point point){dynamicsRasterDistance_=std::max(std::abs(point.x-brushFeedback_.brushStrokeLast_.x),std::abs(point.y-brushFeedback_.brushStrokeLast_.y));if(isoBrushStroke_){updateIsometricBrush(mouse,point);return;}if(!dynamicsStroke_){currentDocument().updateStroke(point);return;}const auto b=activeStrokeBrush();const auto v=resolveDynamics();currentDocument().updateDynamicStroke(point,{point.x,point.y,v.size,dynamics::rounded(b.opacity*v.opacity),dynamics::wrapAngle(currentTools().pencilImageBrushAngle+v.angle),currentTools().eraser?std::nullopt:v.gradient});}

void Editor::syncDynamicsOptions(){
 if(!dynamicsPopup_)return;auto state=dynamicsPanel(*dynamicsPopup_);if(!state)return;
 const bool supported=!currentTools().rotateTool&&(ordinaryBrushTool()||currentTools().smoothTool);
 if(!supported||homeOpen_||!documentOpen_||state->document!=currentDocument().identity()){dynamicsPopup_->closeWindow(nullptr);return;}
 auto& popup=*dynamicsPopup_;auto t=[&](const char32_t* key){return preferenceMessage(*this,key);};
 const bool intrinsic=!currentTools().smoothTool&&currentTools().pencilImageBrush&&currentTools().pencilImageBrush->intrinsicSize;
 if(intrinsic)state->tips.addTooltipFor(state->rows[0],utf8Text(t(U"toolOptions.pressureIntrinsicSizeHint")));else state->tips.removeTooltipFor(state->rows[0]);if(currentTools().eraser)state->tips.addTooltipFor(state->rows[2],utf8Text(t(U"toolOptions.pressureEraserGradientHint")));else state->tips.removeTooltipFor(state->rows[2]);
 auto enabled=[&](int effect){return (!currentTools().smoothTool||effect==0||effect==3)&&!(effect==0&&intrinsic)&&!(effect==2&&currentTools().eraser);};
 if(dynamicsEffect_>=0&&!enabled(dynamicsEffect_)){dynamicsEffect_=-1;for(int i=0;i<4;++i)if(enabled(i)&&currentTools().brushDynamics.effects[i].sensor!=dynamics::Sensor::None){dynamicsEffect_=i;break;}}
 const bool active=dynamicsEffect_>=0&&enabled(dynamicsEffect_)&&currentTools().brushDynamics.effects[dynamicsEffect_].sensor!=dynamics::Sensor::None;
 const bool gradient=active&&dynamicsEffect_==2;
 int y=mappingRowsY;
 const int width=state->width,body=width-2*inset,col=(body-gap)/2;
 const int sensorX=inset+state->effectWidth+gap,sensorWidth=(width-inset-sensorX-gap)/2;
 const int labelWidth=col-numericWidth-gap;
 for(int i=0;i<4;++i){const bool visible=!currentTools().smoothTool||i==0||i==3;state->rows[i]->setVisible(visible);if(visible)popup.place(state->rows[i],{inset,y,state->effectWidth,textControlHeight});for(int sensor=0;sensor<2;++sensor){auto button=dynamicsMatrix_[i][sensor];button->setVisible(visible);button->setEnabled(enabled(i));button->active=active&&dynamicsEffect_==i&&int(currentTools().brushDynamics.effects[i].sensor)==sensor+1;button->icon=int(currentTools().brushDynamics.effects[i].sensor)==sensor+1?"check":"checkboxUnchecked";if(visible){const int x=sensorX+sensor*(sensorWidth+gap);popup.place(button,{x,y,sensor?width-inset-x:sensorWidth,textControlHeight});}}if(visible)y+=DialogLayout::rowStep;}
 y+=group-gap;popup.place(state->empty,{inset,y,body,textControlHeight});state->empty->setVisible(!active);for(auto widget:state->details)widget->setVisible(active);
 if(active){auto m=currentTools().brushDynamics.effects[dynamicsEffect_];auto heading=t(effectKeys[dynamicsEffect_])+U" × "+t(m.sensor==dynamics::Sensor::Pressure?U"toolOptions.pressureSensorPressure":U"toolOptions.pressureSensorSpeed");
  if(dynamicsEffect_==0){auto range=t(U"toolOptions.pressureSizeRangePixels");auto replace=[&](const std::u32string& token,int v){auto at=range.find(token);if(at!=std::u32string::npos)range.replace(at,token.size(),unicodeText(std::to_string(v)));};const auto size=currentTools().smoothTool?currentTools().smoothBrush.size:activeStrokeBrush().size;replace(U"{min}",std::max(1,dynamics::rounded(size*m.outputMin/100)));replace(U"{max}",std::max(1,dynamics::rounded(size*m.outputMax/100)));heading+=U"  "+range;}
  state->heading->caption=heading;popup.place(state->heading,{inset,y,body,UiSpacing::labelHeight});y+=UiSpacing::labelHeight+group;
  state->gradient->setVisible(gradient);dynamicsDitherButton_->setVisible(gradient);
  if(gradient){popup.place(state->gradient,{6,y,width-12,16});y+=20;dynamicsDitherButton_->caption=t(U"toolOptions.pressureGradientDither")+U": "+t(ditherKeys[std::clamp(currentTools().brushDynamics.gradientDither,0,8)]);popup.place(dynamicsDitherButton_,{6,y,width-12,20});y+=24;}
  popup.place(state->outputTitle,{inset,y,body,UiSpacing::labelHeight});y+=UiSpacing::labelHeight+gap;
  const double values[]{m.outputMin,m.outputMax,m.inputMin,m.inputMax};
  for(int i=0;i<2;++i){popup.place(state->fieldLabels[i],{inset,y,labelWidth,textControlHeight});popup.place(dynamicsFields_[i],{width-inset-numericWidth,y,numericWidth,textControlHeight});popup.place(state->output[i],{inset+labelWidth+gap,y,body-labelWidth-numericWidth-2*gap,textControlHeight});y+=DialogLayout::rowStep;}
  y+=group-gap;popup.place(state->inputTitle,{inset,y,body,UiSpacing::labelHeight});y+=UiSpacing::labelHeight+gap;
  for(auto child:popup.children())if(auto range=dynamic_cast<BrushDynamicsRange*>(child)){popup.place(range,{6,y,width-12,32});range->refresh();}y+=34;
  for(int i=2;i<4;++i){const int x=inset+(i-2)*(col+gap);popup.place(state->fieldLabels[i],{x,y,labelWidth,textControlHeight});popup.place(dynamicsFields_[i],{x+col-numericWidth,y,numericWidth,textControlHeight});}y+=textControlHeight+group;
  for(int i=0;i<4;++i){auto field=dynamicsFields_[i];const double lo=i<2?(dynamicsEffect_==3?-180:0):0;const double hi=i<2?(dynamicsEffect_==3?180:100):(m.sensor==dynamics::Sensor::Speed?4000:100);field->numericMinimum=i==1?m.outputMin:i==3?m.inputMin:lo;field->numericMaximum=i==0?m.outputMax:i==2?m.inputMax:hi;field->numericStep=i>=2&&m.sensor==dynamics::Sensor::Speed?10:1;field->suffix=i<2?(dynamicsEffect_==3?U"°":U"%"):m.sensor==dynamics::Sensor::Speed?U"px/s":U"%";const auto text=std::to_string(dynamics::rounded(values[i]));if(!field->hasFocus()&&field->text()!=text)field->setText(text);}
  for(int i=0;i<2;++i){auto slider=state->output[i];slider->minimum=int(dynamicsFields_[i]->numericMinimum);slider->maximum=int(dynamicsFields_[i]->numericMaximum);slider->value=dynamics::rounded(values[i]);slider->percentage=dynamicsEffect_!=3;slider->numberSuffix=dynamicsEffect_==3?U"°":U"%";}
  popup.place(state->curveTitle,{inset,y,body,UiSpacing::labelHeight});y+=UiSpacing::labelHeight+gap;
  for(int i=0;i<3;++i){
   dynamicsCurveButtons_[i]->active=int(m.curve)==i;
   const int available=body-2*gap,start=i*available/3;
   popup.place(dynamicsCurveButtons_[i],{inset+start+i*gap,y,(i+1)*available/3-start,textControlHeight});
  }
  y+=textControlHeight+group;
  popup.place(state->directionTitle,{inset,y,body,UiSpacing::labelHeight});y+=UiSpacing::labelHeight+gap;for(int i=0;i<2;++i){dynamicsDirectionButtons_[i]->active=m.inverse==(i==1);popup.place(dynamicsDirectionButtons_[i],{inset+i*(col+gap),y,i?body-col-gap:col,textControlHeight});}y+=textControlHeight;
 }else{state->gradient->setVisible(false);dynamicsDitherButton_->setVisible(false);y+=textControlHeight;}
 const auto frame=toolPopupBounds(dynamicsButton_,width,y+inset);if(frame!=popup.bounds())popup.setBounds(frame);popup.invalidate();
}
void Editor::showDynamicsOptions(bool smokeOnly){
 if(currentDocument().active()||smoothDragging_)return;
 if(dynamicsPopup_){const bool open=dynamicsPopup_->parent()&&dynamicsPopup_->isVisible();requestFocus();manager()->dispatchMessages();dynamicsPopup_->closeWindow(nullptr);dynamicsPopup_.reset();if(open&&!smokeOnly)return;}
 configurePreferencesLanguage(*this,assets_,runtimePreferences_.index("general.language.Select"));auto t=[&](const char32_t* key){return preferenceMessage(*this,key);};
 dynamicsPopup_=std::make_unique<ToolPropertyPopup>(skin_,font_,t(U"toolOptions.brushDynamicsSettings"));auto& popup=*dynamicsPopup_;popup.setDisplay(display(),false);popup.setClickBehavior(ui::PopupWindow::ClickBehavior::DoNothingOnClick);popup.setWantFocus(false);popup.setProperty(std::make_shared<ui::Property>("moonsprite.dialog.fixed-size"));
 auto state=std::make_shared<DynamicsPanelState>(popup,[this](gfx::Point point){return canvasViewport().contains(point)||(dynamicsButton_&&dynamicsButton_->bounds().contains(point));},[this](ui::Widget* focus){for(auto w=focus;w;w=w->parent())if(w==dynamicsPopup_.get())return true;return focus==this||focus==dynamicsButton_;});popup.setProperty(state);state->document=currentDocument().identity();
 int effectWidth=0;
 for(auto key:effectKeys)effectWidth=std::max(effectWidth,font_.measure(t(key))+2*gap);
 int sensorWidth=0;
 for(auto key:{U"toolOptions.pressureSensorPressure",U"toolOptions.pressureSensorSpeed"})
  sensorWidth=std::max(sensorWidth,font_.measure(t(key))+2*gap);
 int formLabelWidth=0;
 for(auto key:{U"toolOptions.pressureOutputMin",U"toolOptions.pressureOutputMax",U"toolOptions.pressureSensorMin",U"toolOptions.pressureSensorMax"})
  formLabelWidth=std::max(formLabelWidth,font_.measure(t(key))+2*gap);
 int body=std::max(effectWidth+2*(gap+sensorWidth),2*(formLabelWidth+gap+numericWidth)+gap);
 for(auto key:{U"toolOptions.brushDynamicsSettings",U"toolOptions.pressureMappingMatrix",U"toolOptions.pressureSelectMapping"})
  body=std::max(body,font_.measure(t(key))+2*gap);
 for(auto key:{U"toolOptions.pressureDirection.direct",U"toolOptions.pressureDirection.inverse"})
  body=std::max(body,2*(font_.measure(t(key))+12)+gap);
 for(auto key:{U"toolOptions.pressureCurve.soft",U"toolOptions.pressureCurve.linear",U"toolOptions.pressureCurve.hard"})
  body=std::max(body,3*(font_.measure(t(key))+12)+2*gap);
 for(auto key:ditherKeys)
  body=std::max(body,font_.measure(t(U"toolOptions.pressureGradientDither")+U": "+t(key))+12);
 const int width=body+2*inset;
 state->width=width;state->effectWidth=effectWidth;
 auto label=[&](std::u32string text,bool detail=false){
  auto button=new PixelButton(font_,skin_,std::move(text),[]{});
  button->labelOnly=true;button->transparentLabel=true;
  popup.place(button,{});if(detail)state->details.push_back(button);return button;
 };
 auto matrixTitle=label(t(U"toolOptions.pressureMappingMatrix"));
 popup.place(matrixTitle,{inset,DialogLayout::bodyTop,body,UiSpacing::labelHeight});
 auto pressure=label(t(U"toolOptions.pressureSensorPressure"));
 auto speed=label(t(U"toolOptions.pressureSensorSpeed"));
 const int sensorX=inset+effectWidth+gap,cell=(body-effectWidth-2*gap)/2;
 pressure->centerCaption=speed->centerCaption=true;
 popup.place(pressure,{sensorX,mappingColumnY,cell,UiSpacing::labelHeight});
 popup.place(speed,{sensorX+cell+gap,mappingColumnY,body-effectWidth-2*gap-cell,UiSpacing::labelHeight});
 state->tips.addTooltipFor(pressure,utf8Text(t(U"toolOptions.pressureMappingMatrix")));state->tips.addTooltipFor(speed,utf8Text(t(U"toolOptions.pressureMappingMatrix")));
 dynamicsEffect_=-1;for(int i=0;i<4;++i){const bool eligible=(!currentTools().smoothTool||i==0||i==3)&&!(i==0&&!currentTools().smoothTool&&currentTools().pencilImageBrush&&currentTools().pencilImageBrush->intrinsicSize)&&!(i==2&&currentTools().eraser);if(dynamicsEffect_<0&&eligible&&currentTools().brushDynamics.effects[i].sensor!=dynamics::Sensor::None)dynamicsEffect_=i;
  state->rows[i]=label(t(effectKeys[i]));
  for(int sensor=0;sensor<2;++sensor){auto button=new PixelButton(font_,skin_,U"",[this,i,sensor]{if(!dynamicsMatrix_[i][sensor]->isEnabled())return;const bool wasEnabled=std::any_of(currentTools().brushDynamics.effects.begin(),currentTools().brushDynamics.effects.end(),[](const auto& mapping){return mapping.sensor!=dynamics::Sensor::None;});auto& m=currentTools().brushDynamics.effects[i];const auto chosen=dynamics::Sensor(sensor+1);if(m.sensor==chosen){if(dynamicsEffect_!=i){dynamicsEffect_=i;syncDynamicsOptions();return;}m.sensor=dynamics::Sensor::None;dynamicsEffect_=-1;}else{dynamics::selectSensor(currentTools().brushDynamics,i,chosen);dynamicsEffect_=i;}saveDynamicsPreferences();if(!wasEnabled&&m.sensor!=dynamics::Sensor::None){try{auto next=runtimePreferences_;next.set("cursor.drawingBrushPreviewEnabled","true");if(next.index("cursor.brushPreviewMode.Select")==0)next.set("cursor.brushPreviewMode.Select","3");if(next.values!=runtimePreferences_.values){if(!smoke_||!recentSettingsOverride_.empty()){if(!runtimePreferencesReadable_&&recentSettingsOverride_.empty())throw std::runtime_error("Original preferences unreadable; file preserved");const auto path=(recentSettingsOverride_.empty()?palettePreferencePath().parent_path():recentSettingsOverride_)/"editor-preferences.txt";const auto bytes=next.encode();writeExportBytesAtomic(path,{bytes.begin(),bytes.end()});}runtimePreferences_=std::move(next);invalidateRect(canvasViewport());}}catch(const std::exception& error){status_=unicodeText(error.what());}}syncDynamicsOptions();});button->iconSkin=&toolIcons_;dynamicsMatrix_[i][sensor]=button;popup.place(button,{6,44,30,18});state->tips.addTooltipFor(button,utf8Text(t(effectKeys[i])+U" × "+t(sensor==0?U"toolOptions.pressureSensorPressure":U"toolOptions.pressureSensorSpeed")));}
 }
 auto empty=new PreferenceTextControl<PixelButton>(font_,skin_,t(U"toolOptions.pressureSelectMapping"),[]{});empty->labelOnly=true;empty->transparentLabel=true;popup.place(empty,{});state->empty=empty;
 state->heading=label(U"",true);state->outputTitle=label(t(U"toolOptions.pressureOutputRange"),true);state->inputTitle=label(t(U"toolOptions.pressureSensorRange"),true);state->curveTitle=label(t(U"toolOptions.pressureCurve"),true);state->directionTitle=label(t(U"toolOptions.pressureDirection"),true);
 const char32_t* fields[]{U"toolOptions.pressureOutputMin",U"toolOptions.pressureOutputMax",U"toolOptions.pressureSensorMin",U"toolOptions.pressureSensorMax"};for(int i=0;i<4;++i){state->fieldLabels[i]=label(t(fields[i]),true);auto field=new PixelEntry(font_,skin_);field->numeric=true;field->deferredNumeric=true;field->numericMounted=[this]{return dynamicsPopup_&&dynamicsPopup_->isVisible()&&dynamicsEffect_>=0;};field->numericValue=[this,i]{if(dynamicsEffect_<0)return 0.;const auto& m=currentTools().brushDynamics.effects[dynamicsEffect_];const double values[]{m.outputMin,m.outputMax,m.inputMin,m.inputMax};return values[i];};dynamicsFields_[i]=field;popup.place(field,{6,130,68,18});state->details.push_back(field);auto commit=[this,field,i]{if(dynamicsEffect_<0||!field->isVisible())return;try{std::size_t n;double value=std::stod(field->text(),&n);if(n!=field->text().size()||!std::isfinite(value))return;auto& m=currentTools().brushDynamics.effects[dynamicsEffect_];double* values[]{&m.outputMin,&m.outputMax,&m.inputMin,&m.inputMax};*values[i]=std::clamp(value,field->numericMinimum,field->numericMaximum);saveDynamicsPreferences();syncDynamicsOptions();}catch(...){}};field->deferredCommit=commit;field->Change.connect(commit);field->accept=field->blur=commit;}
 for(int i=0;i<2;++i){auto slider=new DynamicsOutputSlider(font_,skin_);slider->changed=[this,i](int value){if(dynamicsEffect_<0)return;auto& m=currentTools().brushDynamics.effects[dynamicsEffect_];(i?m.outputMax:m.outputMin)=value;saveDynamicsPreferences();syncDynamicsOptions();};state->output[i]=slider;popup.place(slider,{6,130,80,18});state->details.push_back(slider);}
 auto mapping=[this]{return dynamicsEffect_<0?dynamics::Mapping{}:currentTools().brushDynamics.effects[dynamicsEffect_];};auto telemetry=std::dynamic_pointer_cast<BrushDynamicsTelemetry>(getProperty("moonsprite.dynamics-telemetry"));auto range=new BrushDynamicsRange(skin_,font_,mapping,[this](bool maximum,double value){if(dynamicsEffect_<0)return;auto& m=currentTools().brushDynamics.effects[dynamicsEffect_];(maximum?m.inputMax:m.inputMin)=value;saveDynamicsPreferences();syncDynamicsOptions();},telemetry);range->inactiveText=t(U"toolOptions.pressureSensorInactive");range->liveLabel=t(U"toolOptions.pressureSensorLive")+U": ";popup.place(range,{6,182,width-12,32});state->details.push_back(range);dynamicsChart_=nullptr;
 const char32_t* curves[]{U"toolOptions.pressureCurve.soft",U"toolOptions.pressureCurve.linear",U"toolOptions.pressureCurve.hard"};const char32_t* descriptions[]{U"toolOptions.pressureCurve.softDescription",U"toolOptions.pressureCurve.linearDescription",U"toolOptions.pressureCurve.hardDescription"};for(int i=0;i<3;++i){auto button=new PixelButton(font_,skin_,t(curves[i]),[this,i]{if(dynamicsEffect_<0)return;currentTools().brushDynamics.effects[dynamicsEffect_].curve=dynamics::Curve(i);saveDynamicsPreferences();syncDynamicsOptions();});ui_motion::markActionContent(*button);dynamicsCurveButtons_[i]=button;popup.place(button,{6,220,80,20});state->details.push_back(button);state->tips.addTooltipFor(button,utf8Text(t(descriptions[i])));}
 for(int i=0;i<2;++i){auto button=new PixelButton(font_,skin_,t(i?U"toolOptions.pressureDirection.inverse":U"toolOptions.pressureDirection.direct"),[this,i]{if(dynamicsEffect_<0)return;currentTools().brushDynamics.effects[dynamicsEffect_].inverse=i!=0;saveDynamicsPreferences();syncDynamicsOptions();});ui_motion::markActionContent(*button);dynamicsDirectionButtons_[i]=button;popup.place(button,{6,244,80,20});state->details.push_back(button);}
 state->gradient=new DynamicsGradient(skin_,[this]{return std::make_pair(currentDocument().palette().secondary,currentDocument().palette().primary);});popup.place(state->gradient,{6,130,width-12,16});state->details.push_back(state->gradient);state->tips.addTooltipFor(state->gradient,utf8Text(t(U"toolOptions.pressureGradientColors")));
 dynamicsDitherButton_=new PixelButton(font_,skin_,U"",[this,state]{state->menuActive=true;struct Reset{DynamicsPanelState& state;~Reset(){state.menuActive=false;state.menuWidget=nullptr;}} reset{*state};PixelMenu menu(skin_);state->menuWidget=&menu;for(int i=0;i<9;++i){auto row=new PixelMenuItem(font_,skin_,preferenceMessage(*this,ditherKeys[i]));row->menuMarks=&toolIcons_;row->checked=[this,i]{return currentTools().brushDynamics.gradientDither==i;};row->Click.connect([this,i]{currentTools().brushDynamics.gradientDither=i;saveDynamicsPreferences();syncDynamicsOptions();});menu.addChild(row);}menu.showPopup({dynamicsDitherButton_->bounds().x,dynamicsDitherButton_->bounds().y2()},display());});popup.place(dynamicsDitherButton_,{6,354,width-12,20});state->details.push_back(dynamicsDitherButton_);syncDynamicsOptions();if(!smokeOnly)popup.openWindow();
}

}
namespace moon::editor {
void Editor::smokeBrushDynamics(){
 auto stage=[](const char* text){std::ofstream out("build/dynamics-ui-stage.txt",std::ios::app);out<<text<<std::endl;};stage("begin");auto require=[&](bool ok,const char* why){stage(why);if(!ok)throw std::runtime_error(why);};smoke_=true;homeOpen_=false;documentOpen_=true;pending_=Pending::None;currentPlayback().playing=false;paletteFocused_=false;replaceDocumentForSmoke(Document(64,32));commands_[1]->Click();currentTools().brushProfiles[0]={12,100,BrushShape::Square};resolvePencilImageBrush();const auto saved=currentTools().brushDynamics;const auto pref=dynamicsPreferenceOverride_;const auto pressure=runtimePreferences_.flag("tablet.tablet.pressureEnabled");dynamicsPreferenceOverride_=*workspacePresetTestDirectory_/"dynamics-test-v6.txt";runtimePreferences_.set("tablet.tablet.pressureEnabled","true");currentTools().brushDynamics={};showDynamicsOptions(true);require(dynamicsMatrix_[0][0]->isEnabled()&&dynamicsMatrix_[1][1]->isEnabled(),"Dynamics actual mapping matrix");dynamicsMatrix_[0][0]->Click();require(currentTools().brushDynamics.effects[0].sensor==dynamics::Sensor::Pressure&&currentTools().brushDynamics.effects[0].outputMin==0,"Dynamics actual pressure default");dynamicsFields_[0]->setText("10");dynamicsFields_[0]->Change();dynamicsCurveButtons_[2]->Click();dynamicsDirectionButtons_[1]->Click();require(currentTools().brushDynamics.effects[0].outputMin==10&&currentTools().brushDynamics.effects[0].curve==dynamics::Curve::Hard&&currentTools().brushDynamics.effects[0].inverse,"Dynamics actual ranges curve direction");currentTools().brushDynamics={};dynamics::selectSensor(currentTools().brushDynamics,0,dynamics::Sensor::Pressure);saveDynamicsPreferences();currentTools().brushDynamics={};loadDynamicsPreferences();require(currentTools().brushDynamics.effects[0].sensor==dynamics::Sensor::Pressure&&currentTools().brushDynamics.effects[0].inputMin==10,"Dynamics persistent roundtrip");dynamicsPopup_->closeWindow(nullptr);dynamicsChart_=nullptr;
 stage("popup closed");fitCanvas();stage("fit");refresh();stage("refresh");requestFocus();stage("before generate");manager()->generateMessages();stage("before dispatch");manager()->dispatchMessages();stage("after dispatch");auto at=[&](int x,int y){return gfx::Point(currentView().canvas.x+int((x+.5)*canvasScale()),currentView().canvas.y+int((y+.5)*canvasScale()));};auto send=[&](ui::MessageType type,int x,float p,os::PointerType pointer=os::PointerType::Pen){ui::MouseMessage message(type,pointer,ui::kButtonLeft,ui::kKeyNoneModifier,at(x,16),{},false,p);message.setDisplay(display());onProcessMessage(&message);if(type==ui::kMouseDownMessage&&currentDocument().strokeActive())enableFlags(ui::HAS_CAPTURE);if(type==ui::kMouseUpMessage)disableFlags(ui::HAS_CAPTURE);};
 const auto blank=currentDocument().pixels();const auto history=currentDocument().historySize();send(ui::kMouseDownMessage,10,.1f);if(!(currentDocument().strokeActive()&&dynamicsInput_.pressureAvailable&&dynamicsLast_.size==1&&currentDocument().historySize()==history))throw std::runtime_error("Dynamics down active="+std::to_string(currentDocument().strokeActive())+" available="+std::to_string(dynamicsInput_.pressureAvailable)+" size="+std::to_string(dynamicsLast_.size)+" tool="+std::to_string(ordinaryBrushTool())+" dynamic="+std::to_string(dynamicsStroke_)+" capture="+std::to_string(hasCapture())+" center="+std::to_string(canvasPoint(at(10,16)).x));send(ui::kMouseMoveMessage,40,.9f);require(dynamicsLast_.size==12&&currentDocument().pixels()[10*64+40]!=0&&currentDocument().pixels()[10*64+10]==0,"Dynamics native pressure size update");send(ui::kMouseUpMessage,40,0);require(!currentDocument().strokeActive()&&currentDocument().historySize()==history+1,"Dynamics actual release single history");currentDocument().undo();require(currentDocument().pixels()==blank,"Dynamics actual undo");currentDocument().redo();const auto after=currentDocument().pixels();send(ui::kMouseDownMessage,10,.5f);ui::KeyMessage esc(ui::kKeyDownMessage,ui::kKeyEsc,ui::kKeyNoneModifier,0,0);onProcessMessage(&esc);require(!currentDocument().strokeActive()&&currentDocument().pixels()==after,"Dynamics actual Escape rollback");send(ui::kMouseDownMessage,10,0,os::PointerType::Mouse);require(!dynamicsInput_.pressureAvailable&&dynamicsLast_.size==12,"Dynamics ordinary mouse full size");cancelStroke();runtimePreferences_.set("tablet.tablet.pressureEnabled","false");send(ui::kMouseDownMessage,10,.1f);require(!dynamicsInput_.pressureAvailable&&dynamicsLast_.size==12,"Dynamics real pressure preference gate");cancelStroke();runtimePreferences_.set("tablet.tablet.pressureEnabled",pressure?"true":"false");currentTools().brushDynamics=saved;dynamicsPreferenceOverride_=pref;replaceDocumentForSmoke(Document());commands_[1]->Click();refresh();
}
}
