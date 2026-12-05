#pragma once
#include "document.h"
#include "native_preferences_language.h"
#include "lua_script_numeric_widgets.h"
#include "ui/tooltips.h"
#include <array>
#include <cmath>
#include "native_widgets.h"
#include "color_editor_popup.h"
#include "layer_blend.h"
#include "ui/message.h"
#include "ui/resize_event.h"

namespace moon {
// FreeTileInstancePropertiesDialog.tsx: patch only touched fields, accumulate
// previews against the opening snapshot, and commit on every normal close.
class FreeTileInstancePropertiesDialog final:public PixelDialog {
 const PixelFont& font_;const Skin& skin_;std::u32string title_;std::array<std::u32string,7> labels_;int labelWidth_=58,fieldWidth_=176;std::array<ScriptNumberLabel*,2> positionLabels_{};
 Document::FreeTileInstanceChanges changes_;
 std::optional<std::optional<Pixel>> sourceColor_;
 std::unique_ptr<ColorEditorPopup> colorEditor_;
 PixelButton *colorButton_=nullptr;
 std::function<void(const Document::FreeTileInstanceChanges&)> changed_;
 PixelDropdown* blend_;PixelSlider* opacity_;PixelButton *close_,*headerClose_;
 std::array<PixelButton*,4> rotation_{};
 std::array<PixelButton*,2> mirror_{};
 std::array<PixelEntry*,2> position_{};std::array<int,2> coordinates_{};
 int rotationValue_=0;bool normalizing_=false;
 void preview(){changed_(changes_);}
 std::u32string text(const char32_t* key,const char32_t* fallback){return preferencesLanguage(*this)?preferenceMessage(*this,key):std::u32string(fallback);}
 void positionChanged(int axis,double value){
  coordinates_[axis]=int(std::clamp(std::trunc(value),-double(free_tiles::MaxCoordinate),double(free_tiles::MaxCoordinate)));
  (axis?changes_.y:changes_.x)=coordinates_[axis];preview();
 }
 static int row(int index){return DialogLayout::row(index)+(index>=2?DialogLayout::group:0)+(index>=4?DialogLayout::group:0);}
public:
 FreeTileInstancePropertiesDialog(const PixelFont& font,const Skin& skin,const Skin& icons,
   const free_tiles::Instance& instance,const free_tiles::Source& source,const PixelRegion& bounds,bool multiple,std::u32string name,
   std::function<void(const Document::FreeTileInstanceChanges&)> changed,std::shared_ptr<PreferencesLanguage> language,
   gfx::Rect editorBounds,const std::vector<Pixel>& presets,const std::vector<Pixel>& palette,
   const std::filesystem::path& colorStorage)
  :PixelDialog(skin,"",ui::PopupWindow::ClickBehavior::CloseOnClickInOtherWindow),font_(font),skin_(skin),title_(),changed_(std::move(changed)),coordinates_{bounds.x,bounds.y},rotationValue_(instance.rotation){
  if(language)setProperty(language);
  title_=multiple?text(U"freeTiles.multipleInstanceProperties",U"多个实例属性"):text(U"freeTiles.instancePropertiesTitle",U"{name} 实例属性");if(auto at=title_.find(U"{name}");at!=std::u32string::npos)title_.replace(at,6,name);
  labels_={text(U"layers.blendMode",U"混合模式"),text(U"layers.opacity",U"不透明度"),text(U"freeTiles.instanceRotation",U"旋转"),text(U"freeTiles.instanceMirror",U"镜像"),text(U"freeTiles.instanceX",U"X"),text(U"freeTiles.instanceY",U"Y"),text(U"layers.displayColor",U"图层颜色")};for(const auto& label:labels_)labelWidth_=std::max(labelWidth_,font_.measure(label)+6);
  setAutoRemap(false);setWantFocus(true);setEnterBehavior(ui::PopupWindow::EnterBehavior::DoNothingOnEnter);
  auto tips=new ui::TooltipManager;addChild(tips);
  blend_=new PixelDropdown(font,skin);blend_->setOptions({U"正常",U"变暗",U"正片叠底",U"颜色加深",U"线性加深",U"变亮",U"滤色",U"颜色减淡",U"线性减淡（添加）",U"叠加",U"柔光",U"强光",U"亮光",U"线性光",U"点光",U"实色混合",U"差值",U"排除",U"减去",U"划分",U"色相",U"饱和度",U"颜色",U"明度"});
  blend_->optionGroups={{0,U"基础"},{1,U"变暗"},{5,U"变亮"},{9,U"对比"},{16,U"比较"},{20,U"分量"}};
  static const char32_t* blendKeys[]={U"normal",U"darken",U"multiply",U"colorBurn",U"linearBurn",U"lighten",U"screen",U"colorDodge",U"linearDodge",U"overlay",U"softLight",U"hardLight",U"vividLight",U"linearLight",U"pinLight",U"hardMix",U"difference",U"exclusion",U"subtract",U"divide",U"hue",U"saturation",U"color",U"luminosity"};
  if(language){std::vector<std::u32string> options;for(auto key:blendKeys)options.push_back(preferenceMessage(*this,U"blend."+std::u32string(key)));for(const auto& option:options)fieldWidth_=std::max(fieldWidth_,font_.measure(option)+24);blend_->setOptions(options);blend_->optionGroups={{0,text(U"blend.group.basic",U"基础")},{1,text(U"blend.group.darken",U"变暗")},{5,text(U"blend.group.lighten",U"变亮")},{9,text(U"blend.group.contrast",U"对比")},{16,text(U"blend.group.compare",U"比较")},{20,text(U"blend.group.components",U"分量")}};}
  blend_->setSelectedIndex(int(parseLayerBlendMode(instance.blendMode.value_or(source.blendMode)).value_or(LayerBlendMode::Normal)));
  blend_->changed=[this](int index){changes_.blendMode=std::string(layerBlendModeName(LayerBlendMode(index)));preview();};addChild(blend_);
  opacity_=new PixelSlider(font,skin);opacity_->value=int(std::floor(instance.opacity.value_or(source.opacity)*100+.5));opacity_->changed=[this](int value){changes_.opacity=value/100.;preview();};addChild(opacity_);
  const bool geometryEnabled=multiple||!instance.locked;
  const std::array<std::u32string,4> angles{U"0°",U"90°",U"180°",U"270°"};
  for(int n=0;n<4;++n){auto button=new PixelButton(font,skin,angles[n],[this,n]{rotationValue_=n;for(int i=0;i<4;++i){rotation_[i]->active=i==n;rotation_[i]->invalidate();}changes_.rotation=n;preview();});button->active=n==rotationValue_;button->setEnabled(geometryEnabled);rotation_[n]=button;addChild(button);}
  for(int n=0;n<2;++n){auto button=new PixelButton(font,skin,n?text(U"freeTiles.instanceMirrorVerticalShort",U"垂直"):text(U"freeTiles.instanceMirrorHorizontalShort",U"水平"),[this,n]{auto button=mirror_[n];button->active=!button->active;button->invalidate();(n?changes_.flipVertical:changes_.flipHorizontal)=button->active;preview();});button->active=n?instance.flipVertical:instance.flipHorizontal;button->iconSkin=&icons;button->icon=n?"selectionFlipVertical":"selectionFlipHorizontal";button->iconWithCaption=true;button->setEnabled(geometryEnabled);mirror_[n]=button;addChild(button);tips->addTooltipFor(button,utf8Text(n?text(U"freeTiles.instanceMirrorVertical",U"垂直镜像"):text(U"freeTiles.instanceMirrorHorizontal",U"水平镜像")));}
  for(int axis=0;axis<2;++axis){auto entry=new ScriptNumberEntry(font,skin,coordinates_[axis],-free_tiles::MaxCoordinate,free_tiles::MaxCoordinate,1,false);position_[axis]=entry;entry->suffix=U"px";entry->setEnabled(geometryEnabled);entry->changed=[this,axis](double value){positionChanged(axis,value);};entry->submitted=entry->cancel=[this]{closeWindow(nullptr);};addChild(entry);positionLabels_[axis]=new ScriptNumberLabel([entry]{return entry;});addChild(positionLabels_[axis]);}
  auto setColor=[this](std::optional<Pixel> color){
   sourceColor_.emplace(color);colorButton_->swatch=color.value_or(0);colorButton_->invalidate();
  };
  colorButton_=new PixelButton(font,skin,U"",[this,&icons,setColor,editorBounds,presets,palette,colorStorage]{
   if(!colorEditor_){
    colorEditor_=std::make_unique<ColorEditorPopup>(font_,skin_,icons,colorStorage);
    colorEditor_->setLayerDisplayPresets(presets);
    colorEditor_->Close.connect([this](ui::CloseEvent&){setClickBehavior(ui::PopupWindow::ClickBehavior::CloseOnClickInOtherWindow);});
   }
   setClickBehavior(ui::PopupWindow::ClickBehavior::DoNothingOnClick);
   colorEditor_->setDisplay(display(),false);
   colorEditor_->open(colorButton_->bounds(),editorBounds,colorButton_->swatch,
      text(U"layers.displayColor",U"图层颜色"),palette,[setColor](Pixel color){setColor(color?std::optional<Pixel>(color):std::nullopt);},{});
  });
  ColorEditorPopup::configureLayerDisplayTrigger(*colorButton_,icons);
  colorButton_->swatch=source.displayColor.value_or(0);
  addChild(colorButton_);
  close_=new PixelButton(font,skin,text(U"common.close",U"关闭"),[this]{closeWindow(nullptr);});addChild(close_);
  headerClose_=new PixelButton(font,skin,U"",[this]{closeWindow(nullptr);});headerClose_->iconSkin=&icons;headerClose_->icon="close";headerClose_->skinStyle="icon_button";addChild(headerClose_);tips->addTooltipFor(headerClose_,utf8Text(text(U"common.close",U"关闭")));
 }
 void onResize(ui::ResizeEvent& ev)override{
  setBoundsQuietly(ev.bounds());const auto r=bounds();const int x=r.x+(labelWidth_+6)*uiScale,w=r.w-(labelWidth_+12)*uiScale;
  blend_->setBounds({x,r.y+row(0)*uiScale,w,textControlHeight*uiScale});opacity_->setBounds({x,r.y+row(1)*uiScale,w,textControlHeight*uiScale});
  for(int n=0;n<4;++n){const int left=(n*(w/uiScale)/4)*uiScale,right=((n+1)*(w/uiScale)/4)*uiScale+(n<3?uiScale:0);rotation_[n]->setBounds({x+left,r.y+row(2)*uiScale,right-left,textControlHeight*uiScale});}
  for(int n=0;n<2;++n){const int left=(n*(w/uiScale)/2)*uiScale,right=((n+1)*(w/uiScale)/2)*uiScale+(n==0?uiScale:0);mirror_[n]->setBounds({x+left,r.y+row(3)*uiScale,right-left,textControlHeight*uiScale});position_[n]->setBounds({x,r.y+row(4+n)*uiScale,w,textControlHeight*uiScale});positionLabels_[n]->setBounds({r.x+6*uiScale,r.y+row(4+n)*uiScale,labelWidth_*uiScale,textControlHeight*uiScale});}
  colorButton_->setBounds({x,r.y+row(6)*uiScale,w,textControlHeight*uiScale});
  const int closeWidth=std::max(55,font_.measure(close_->caption)+16);close_->setBounds({r.x2()-(closeWidth+6)*uiScale,r.y2()-(textControlHeight+6)*uiScale,closeWidth*uiScale,textControlHeight*uiScale});layoutHeaderButton(headerClose_);
 }
 gfx::Size minimumDialogSize(int)const override{const int fields=std::max({fieldWidth_,font_.measure(mirror_[0]->caption)*2+42,font_.measure(mirror_[1]->caption)*2+42});return {(labelWidth_+12+fields)*uiScale,DialogLayout::fit(row(6)+textControlHeight)*uiScale};}
 void paintDialogContents(ui::PaintEvent& ev)override{auto& g=*ev.graphics();UiPaintScale scale(g);const auto r=uiLogical(clientBounds());drawDialogTitle(font_,g,r,title_);for(int n=0;n<7;++n)font_.draw(g,labels_[n],r.x+6,r.y+row(n)+5,skin_["text"]);}
 bool onProcessMessage(ui::Message* msg)override{if(msg->type()==ui::kKeyDownMessage){const auto code=static_cast<ui::KeyMessage*>(msg)->scancode();if(code==ui::kKeyEsc||code==ui::kKeyEnter){closeWindow(nullptr);return true;}}return PixelPopupWindow::onProcessMessage(msg);}
 const auto& sourceColor()const{return sourceColor_;}
 void smoke(int mode=0){if(mode==2){if(position_[0]->bounds().w<100*uiScale||mirror_[0]->bounds().w<(font_.measure(mirror_[0]->caption)+20)*uiScale||mirror_[1]->bounds().w<(font_.measure(mirror_[1]->caption)+20)*uiScale)throw std::runtime_error("Instance property language layout");headerClose_->Click();return;}
  auto x=static_cast<ScriptNumberEntry*>(position_[0]);const auto baseline=changes_.x;x->setText("1+2");x->Change();if(changes_.x!=baseline)throw std::runtime_error("Instance coordinate draft published while typing");ui::KeyMessage enter(ui::kKeyDownMessage,ui::kKeyEnter,ui::kKeyNoneModifier,0,0);x->onProcessMessage(&enter);if(changes_.x!=3||!isVisible())throw std::runtime_error("Instance coordinate expression submitted dialog");x->setText("1/0");if(x->commitValue()||x->value()!=3)throw std::runtime_error("Instance coordinate invalid expression recovery");
position_[1]->blur();if(changes_.y)throw std::runtime_error("Untouched coordinate blur must not create a multi-edit patch");opacity_->value=37;opacity_->changed(37);rotation_[1]->Click();mirror_[0]->Click();position_[0]->setText("3");static_cast<ScriptNumberEntry*>(position_[0])->commitValue();blend_->setSelectedIndex(int(LayerBlendMode::Multiply),true);ui::KeyMessage escape(ui::kKeyDownMessage,ui::kKeyEsc,ui::kKeyNoneModifier,0,0);onProcessMessage(&escape);}
};
}
