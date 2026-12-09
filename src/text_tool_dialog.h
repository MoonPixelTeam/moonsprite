#pragma once
#include "include/core/SkColorFilter.h"
#include "native_global_color_drag.h"
#include "pixel_text_area.h"
#include "native_text_clipboard.h"
#include "native_ime_message.h"
#include "entry_edit_history.h"
#include "color_editor_popup.h"
#include "dropdown_pixel_previews.h"
#include "text_font_service.h"
#include "modal_geometry_preferences.h"
#include "ui/close_event.h"
#include "ui/tooltips.h"
#include "text_cel_data.h"
#include "selection_transform.h"
#include "os/surface.h"
#include "os/event.h"
#include "os/event_queue.h"
#include "os/win/ime_manager.h"
#include <imm.h>
#include "../tests/fixtures/text_word_navigation_browser.h"
#include "../tests/fixtures/text_double_click_browser.h"
#include "../tests/fixtures/text_word_drag_browser.h"
#include "../tests/fixtures/text_wrap_browser.h"
#include "../tests/fixtures/text_clipboard_browser.h"
#include "../tests/fixtures/text_context_browser.h"
#include "../tests/fixtures/entry_clipboard_browser.h"
#include "../tests/fixtures/entry_context_browser.h"
#include "../tests/fixtures/entry_history_browser.h"
#include "../tests/fixtures/entry_resize_browser.h"
#include "../tests/fixtures/entry_edge_drag_browser.h"
#include "entry_edit_history.h"
#include "javascript_text.h"
#include "native_preferences_language.h"
namespace moon {
inline std::u32string textToolMessage(ui::Widget& owner,const std::u32string& source){
 static const std::map<std::u32string,std::u32string> keys={{U"搜索字体",U"textTool.searchFonts"},{U"输入文本，可使用换行",U"textTool.placeholder"},{U"无法加载该字体。",U"textTool.fontLoadFailed"},{U"无法删除该字体。",U"textTool.fontDeleteFailed"},{U"编辑文本",U"textTool.editTitle"},{U"创建文本",U"textTool.createTitle"},{U"字体",U"textTool.font"},{U"字号",U"textTool.fontSize"},{U"行间距",U"textTool.lineSpacing"},{U"字间距",U"textTool.letterSpacing"},{U"渲染",U"textTool.rendering"},{U"间距模式",U"textTool.spacingMode"},{U"对齐",U"textTool.textAlign"},{U"布局",U"textTool.layoutMode"},{U"颜色",U"textTool.color"},{U"文字颜色",U"textTool.color"},{U"框宽",U"common.width"},{U"框高",U"common.height"},{U"左对齐",U"textTool.alignLeft"},{U"居中",U"textTool.alignCenter"},{U"右对齐",U"textTool.alignRight"},{U"自由文字",U"textTool.layoutFree"},{U"文字框",U"textTool.layoutBox"},{U"字体间距",U"textTool.fontSpacing"},{U"实际间距",U"textTool.actualSpacing"},{U"像素",U"textTool.pixel"},{U"平滑",U"textTool.smooth"},{U"保存",U"common.save"},{U"插入",U"textTool.insert"},{U"取消",U"common.cancel"},{U"关闭",U"common.close"},{U"实时预览",U"common.livePreview"},{U"系统字体",U"textTool.importFont"},{U"选择本地字体",U"textTool.selectLocalFont"},{U"已导入",U"textTool.importedFont"},{U"本地",U"textTool.localFont"},{U"字间距使用字体自带字宽与留白，行间距使用字体默认行高。",U"textTool.fontSpacingDescription"},{U"按文字实际可见像素计算字间距与行间距，0px 时可见像素直接相接。",U"textTool.actualSpacingDescription"}};
 if(const auto at=keys.find(source);at!=keys.end()){const auto translated=preferenceMessage(owner,at->second);if(translated!=at->second)return translated;}
 for(const auto& entry:std::array<std::pair<std::u32string,std::u32string>,3>{{{U"已删除字体：",U"textTool.fontDeleted"},{U"已导入字体：",U"textTool.fontImported"},{U"已选择字体：",U"textTool.fontSelected"}}})if(source.rfind(entry.first,0)==0){auto value=preferenceMessage(owner,entry.second);const auto at=value.find(U"{name}");if(at!=std::u32string::npos){value.replace(at,6,source.substr(entry.first.size()));return value;}}
 return source;
}
// Native adapter of TextToolDialog searchable ThemedSelect. A fixed row pool
// shares ordinary pixel buttons and scrollbar; filtering never imports a font.
// The option's name is preview content in its own face; popup chrome stays Fusion.
class SystemFontPreviewButton final:public PixelButton {
 const Skin& skin_;os::SurfaceRef preview_;
public:
 SystemFontPreviewButton(const PixelFont& font,const Skin& skin,std::function<void()> click):PixelButton(font,skin,U"",std::move(click)),skin_(skin){}
 void setPreview(std::optional<TextGlyph> value){preview_.reset();if(value){preview_=os::instance()->makeRgbaSurface(value->width,value->height);preview_->clear();for(int y=0;y<value->height;++y)for(int x=0;x<value->width;++x)preview_->putPixel(gfx::rgba(255,255,255,value->alpha[std::size_t(y)*value->width+x]),x,y);preview_->setImmutable();}invalidate();}
 bool hasPreview()const{return bool(preview_);}
 void onPaint(ui::PaintEvent& event)override{auto name=caption;if(preview_)caption.clear();PixelButton::onPaint(event);caption=std::move(name);if(!preview_)return;auto& g=*event.graphics();UiPaintScale scale(g);const auto r=uiLogical(clientBounds());g.saveClip();g.clipRect({r.x+3,r.y,std::max(0,r.w-6),r.h});ui::Paint paint;paint.blendMode(os::BlendMode::SrcOver);paint.skPaint().setColorFilter(SkColorFilters::Blend(SkColorSetARGB(gfx::geta(skin_[isEnabled()?"text":"muted"]),gfx::getr(skin_[isEnabled()?"text":"muted"]),gfx::getg(skin_[isEnabled()?"text":"muted"]),gfx::getb(skin_[isEnabled()?"text":"muted"])),SkBlendMode::kSrcIn));g.drawSurface(preview_.get(),{0,0,preview_->width(),preview_->height()},{r.x+3,r.y+(r.h-14)/2,preview_->width()/uiScale,14},os::Sampling(),&paint);g.restoreClip();}
};
class SystemFontSearchPopup final:public PixelDialog {
 const PixelFont& font_;const Skin& skin_;std::vector<std::string> names_;std::vector<int> matches_;PixelEntry* query_;PixelScrollBar* scroll_;std::vector<SystemFontPreviewButton*> rows_;TextFontService* fonts_=nullptr;int first_=0,visibleRows_=10;std::optional<std::string> chosen_;
 static std::wstring folded(const std::string& text){auto wide=winrt::to_hstring(text);if(wide.empty())return {};int n=LCMapStringEx(LOCALE_NAME_USER_DEFAULT,LCMAP_LOWERCASE,wide.data(),int(wide.size()),nullptr,0,nullptr,nullptr,0);if(!n)throw std::runtime_error("Cannot search font names");std::wstring out(n,L'\0');LCMapStringEx(LOCALE_NAME_USER_DEFAULT,LCMAP_LOWERCASE,wide.data(),int(wide.size()),out.data(),n,nullptr,nullptr,0);return out;}
 void showRows(){first_=std::clamp(first_,0,std::max(0,int(matches_.size())-visibleRows_));for(int i=0;i<int(rows_.size());++i){const bool visible=i<visibleRows_&&first_+i<int(matches_.size());rows_[i]->setVisible(visible);if(visible){rows_[i]->caption=unicodeText(names_[matches_[first_+i]]);try{rows_[i]->setPreview(fonts_?std::optional<TextGlyph>(fonts_->systemPreview(names_[matches_[first_+i]],std::max(1,rows_[i]->bounds().w/uiScale-6),uiScale)):std::nullopt);}catch(...){rows_[i]->setPreview(std::nullopt);}rows_[i]->invalidate();}}scroll_->configure(int(matches_.size()),visibleRows_,first_);scroll_->setVisible(int(matches_.size())>visibleRows_);invalidate();}
 void filter(){auto text=unicodeText(query_->text());const auto key=folded(utf8Text(std::u32string(javascriptTrim(text))));matches_.clear();for(int i=0;i<int(names_.size());++i)if(key.empty()||folded(names_[i]).find(key)!=std::wstring::npos)matches_.push_back(i);first_=0;showRows();}
public:
 static constexpr int rowsTop=DialogLayout::row(1),preferredHeight=rowsTop+10*DialogLayout::rowStep-DialogLayout::gap+DialogLayout::inset;
 SystemFontSearchPopup(const PixelFont& font,const Skin& skin,std::vector<std::string> names,TextFontService* fonts=nullptr,std::shared_ptr<PreferencesLanguage> language={}):PixelDialog(skin,"",ClickBehavior::CloseOnClickInOtherWindow),font_(font),skin_(skin),names_(std::move(names)),fonts_(fonts){
  if(language)setProperty(language);setAutoRemap(false);setWantFocus(false);query_=new PixelEntry(font,skin);addChild(query_);query_->setFocusMagnet(true);query_->Change.connect([this]{filter();});query_->cancel=[this]{closeWindow(nullptr);};
  scroll_=new PixelScrollBar(skin,true);addChild(scroll_);scroll_->changed=[this](int value){first_=value;showRows();};
  for(int i=0;i<10;++i){auto row=new SystemFontPreviewButton(font,skin,[this,i]{if(first_+i<int(matches_.size())){chosen_=names_[matches_[first_+i]];closeWindow(nullptr);}});addChild(row);rows_.push_back(row);}filter();
 }
 const std::optional<std::string>& chosen()const{return chosen_;}
 gfx::Size minimumDialogSize(int)const override{return {240*uiScale,(rowsTop+textControlHeight+DialogLayout::inset)*uiScale};}
 void onResize(ui::ResizeEvent& event)override{setBoundsQuietly(event.bounds());const auto r=bounds();visibleRows_=std::clamp((r.h/uiScale-DialogLayout::inset-rowsTop+DialogLayout::gap)/DialogLayout::rowStep,1,int(rows_.size()));query_->setBounds({r.x+DialogLayout::inset*uiScale,r.y+DialogLayout::bodyTop*uiScale,r.w-2*DialogLayout::inset*uiScale,textControlHeight*uiScale});for(int i=0;i<int(rows_.size());++i)rows_[i]->setBounds({query_->bounds().x,r.y+(rowsTop+i*DialogLayout::rowStep)*uiScale,r.w-(2*DialogLayout::inset+7+DialogLayout::gap)*uiScale,textControlHeight*uiScale});scroll_->setBounds({r.x2()-(DialogLayout::inset+7)*uiScale,r.y+rowsTop*uiScale,7*uiScale,(visibleRows_*DialogLayout::rowStep-DialogLayout::gap)*uiScale});showRows();}
 void paintDialogContents(ui::PaintEvent& event)override{auto& g=*event.graphics();UiPaintScale scale(g);drawDialogTitle(font_,g,uiLogical(clientBounds()),textToolMessage(*this,U"搜索字体"));}
 bool onProcessMessage(ui::Message* message)override{if(message->type()==ui::kKeyDownMessage&&static_cast<ui::KeyMessage*>(message)->scancode()==ui::kKeyEsc){closeWindow(nullptr);return true;}if(message->type()==ui::kMouseWheelMessage){first_-=static_cast<ui::MouseMessage*>(message)->wheelDelta().y*3;showRows();return true;}return PixelDialog::onProcessMessage(message);}
 void smoke(){auto require=[](bool ok){if(!ok)throw std::runtime_error("System font search filtering/scroll/selection");};require(query_->hasFocus());if(fonts_)require(rows_[0]->hasPreview());query_->setText("  bEtA  ");filter();require(matches_.size()==1&&names_[matches_[0]]=="Beta");query_->setText("missing-font-query");filter();require(matches_.empty()&&!rows_[0]->isVisible()&&!chosen_);query_->setText("");filter();require(matches_.size()==names_.size());first_=999;showRows();require(first_==std::max(0,int(names_.size())-10));rows_[0]->Click();require(chosen_&&*chosen_==names_[matches_[first_]]);}
};
// TextToolDialog.tsx TextAreaInput placeholder; it is display copy only.
class TextToolContentArea final:public PixelTextArea {
 const PixelFont& font_;const Skin& skin_;
public:
 TextToolContentArea(const PixelFont& font,const Skin& skin,std::shared_ptr<PreferencesLanguage> language={}):PixelTextArea(font,skin),font_(font),skin_(skin){setTransparent(false);if(language)setProperty(language);}
 void onPaint(ui::PaintEvent& event)override{PixelTextArea::onPaint(event);if(!value().empty())return;auto& g=*event.graphics();UiPaintScale scale(g);const auto r=uiLogical(clientBounds());g.saveClip();g.clipRect({r.x+6,r.y+4,std::max(0,r.w-12),std::max(0,r.h-8)});font_.draw(g,textToolMessage(*this,U"输入文本，可使用换行"),r.x+6,r.y+4,skin_["muted"]);g.restoreClip();}
};
class TextToolDialog final:public PixelDialog {
 const PixelFont& font_;const Skin& skin_;TextFontService& fonts_;TextCelData value_;std::function<void(const TextCelData&,bool)> preview_;std::vector<TextFontOption> options_;PixelTextArea* text_;TextAreaResizeGrip* resizeGrip_=nullptr;int textAreaHeight_=40;PixelDropdown *family_,*align_,*layout_,*spacing_,*render_;std::vector<PixelEntry*> numbers_;PixelButton* color_=nullptr;std::unique_ptr<ColorEditorPopup> colorPopup_;PixelButton *ok_,*cancel_,*close_,*import_,*system_,*erase_;PixelButton* createLayer_=nullptr;PixelSwitch* live_;bool live=true,accepted_=false,insert_=false,syncing_=false;std::u32string error_,fontMessage_;
 std::u32string text(const std::u32string& value)const{return textToolMessage(const_cast<TextToolDialog&>(*this),value);}
 int fieldWidth()const{int width=94;for(auto label:{U"字号",U"行间距",U"字间距",U"渲染",U"间距模式",U"对齐",U"布局",U"颜色"})width=std::max(width,font_.measure(text(label))+8);for(auto label:{U"左对齐",U"居中",U"右对齐",U"自由文字",U"文字框",U"字体间距",U"实际间距",U"像素",U"平滑"})width=std::max(width,font_.measure(text(label))+24);return width;}
 bool editing_=false;bool canInsert_=false;ui::TooltipManager* tips_=nullptr;
 int actionWidth(const PixelButton& button)const{return font_.measure(button.caption)+16;}
 std::u32string creationAction(bool insert){
  const auto language=preferencesLanguage(const_cast<TextToolDialog&>(*this));
  const int locale=language?std::clamp(language->locale,0,8):0;
  constexpr const char32_t* inserts[]{U"插入当前单元格",U"Insert into Current Cel",U"現在のセルに挿入",U"현재 셀에 삽입",U"Insérer dans la cellule active",U"In aktuelle Zelle einfügen",U"Insertar en la celda actual",U"Inserir na célula atual",U"Вставить в текущий кадр слоя"};
  constexpr const char32_t* creates[]{U"创建文本图层",U"Create Text Layer",U"テキストレイヤーを作成",U"텍스트 레이어 만들기",U"Créer un calque de texte",U"Textebene erstellen",U"Crear capa de texto",U"Criar camada de texto",U"Создать текстовый слой"};
  return insert?inserts[locale]:creates[locale];
 }
 void finish(bool insert){
  for(auto* entry:numbers_)if(entry->hasFocus())entry->commitExpression();
  if(value_.text.empty()||(insert&&!canInsert_))return;
  update();
  if(!error_.empty())return;
  insert_=insert;accepted_=true;closeWindow(nullptr);
 }
 std::unique_ptr<ModalGeometryPreferences> geometry_;ui::Timer geometryTimer_{30,this};bool placingGeometry_=false;
 void rememberGeometry(){if(geometry_&&display())geometry_->remember(bounds(),display()->bounds());}
 void pumpGeometry(){if(!geometry_)return;if(!manager()->getCapture())rememberGeometry();geometry_->pump();}
 std::future<std::vector<std::string>> systemCatalog_;std::vector<std::string> systemFamilies_;ui::Timer systemCatalogTimer_{30,this};
 void pumpSystemCatalog(){if(!systemCatalog_.valid()||systemCatalog_.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;systemCatalogTimer_.stop();try{systemFamilies_=systemCatalog_.get();system_->setEnabled(!fontBusy_&&!systemFamilies_.empty());}catch(...){systemFamilies_.clear();system_->setEnabled(false);fontMessage_=U"无法加载该字体。";invalidate();}}
 void loadSystemCatalog(){system_->setEnabled(false);std::packaged_task<std::vector<std::string>()> task([service=fonts_]{return service.systemFamilies();});systemCatalog_=task.get_future();try{std::thread(std::move(task)).detach();}catch(...){systemCatalog_={};fontMessage_=U"无法加载该字体。";invalidate();return;}systemCatalogTimer_.Tick.connect([this]{pumpSystemCatalog();});systemCatalogTimer_.start();}
 bool familyPopupOpen_=false;
 std::future<std::vector<TextFontOption>> initialCatalog_;ui::Timer initialCatalogTimer_{30,this};
 void pumpInitialCatalog(){if(familyPopupOpen_||!initialCatalog_.valid()||initialCatalog_.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;initialCatalogTimer_.stop();try{options_=initialCatalog_.get();catalog(false);}catch(...){fontMessage_=U"无法加载该字体。";invalidate();}}
 void loadInitialCatalog(){std::packaged_task<std::vector<TextFontOption>()> task([service=fonts_]{return service.catalog();});initialCatalog_=task.get_future();try{std::thread(std::move(task)).detach();}catch(...){initialCatalog_={};fontMessage_=U"无法加载该字体。";invalidate();return;}initialCatalogTimer_.Tick.connect([this]{pumpInitialCatalog();});initialCatalogTimer_.start();}
 struct FontResult {std::optional<TextFontOption> imported;std::vector<TextFontOption> remaining;};
 std::future<FontResult> fontTask_;ui::Timer fontTimer_{30,this};bool fontBusy_=false;std::string deletingFamily_;
 void syncFontActions(){import_->setEnabled(!fontBusy_);system_->setEnabled(!fontBusy_&&!systemFamilies_.empty());const int index=family_->selectedIndex();erase_->setEnabled(!fontBusy_&&index>=0&&index<int(options_.size())&&options_[index].imported);tips_->removeTooltipFor(erase_);auto tip=preferenceMessage(*this,U"textTool.deleteFont");const auto at=tip.find(U"{name}");if(at!=std::u32string::npos)tip.replace(at,6,unicodeText(value_.fontFamily));tips_->addTooltipFor(erase_,utf8Text(tip));}
 void pumpFontTask(){if(!fontTask_.valid()||fontTask_.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;fontTimer_.stop();try{auto result=fontTask_.get();if(result.imported)acceptImportedFont(std::move(*result.imported));else{options_=std::move(result.remaining);value_.fontFamily=options_.empty()?defaultTextFontFamily:options_.front().family;catalog(false);update();fontMessage_=U"已删除字体："+unicodeText(deletingFamily_);}}catch(...){fontMessage_=deletingFamily_.empty()?U"无法加载该字体。":U"无法删除该字体。";}fontBusy_=false;syncFontActions();invalidate();}
 void startFontTask(std::function<FontResult()> action,std::string deleting={}){if(fontBusy_)return;fontBusy_=true;deletingFamily_=std::move(deleting);fontMessage_.clear();syncFontActions();invalidate();try{std::packaged_task<FontResult()> task(std::move(action));fontTask_=task.get_future();std::thread(std::move(task)).detach();fontTimer_.start();}catch(...){fontTask_={};fontBusy_=false;fontMessage_=deletingFamily_.empty()?U"无法加载该字体。":U"无法删除该字体。";syncFontActions();invalidate();}}
 void syncSelection(){if(numbers_.size()!=3||!color_)return;if(ok_)ok_->setEnabled(!value_.text.empty()&&(editing_||canInsert_));if(createLayer_)createLayer_->setEnabled(!value_.text.empty());auto [a,b]=text_->selectionRange();align_->setEnabled(value_.boxed);const auto selected=textSelectionStyle(value_,textUtf16Index(text_->value(),a),textUtf16Index(text_->value(),b));syncing_=true;const std::optional<int> values[]{selected.fontSize,selected.lineSpacing,selected.letterSpacing};for(int i=0;i<3;++i){if(!numbers_[i]->hasFocus())numbers_[i]->setText(values[i]?std::to_string(*values[i]):"");}color_->colorRole=selected.color.has_value();color_->swatch=selected.color.value_or(value_.color);color_->caption.clear();color_->invalidate();syncing_=false;}
 void update(){try{value_=normalizeTextCelData(value_);syncSelection();preview_(value_,live);error_.clear();}catch(const std::exception& e){error_=unicodeText(e.what());}invalidate();}
 // TextToolDialog.tsx selectFont/addFont share base-size selection semantics.
 void selectFont(const std::string& family){value_.fontFamily=family;if(auto size=textFontDefaultSize(family))value_.fontSize=*size;fonts_.recordSize(value_.fontSize);}
 // TextToolDialog.tsx::setLayoutMode measures the current free raster once.
 void setLayoutMode(bool boxed){
  if(boxed&&!value_.boxed){auto free=value_;free.boxed=false;const auto surface=rasterizeText(free,value_.originX.value_or(0),value_.originY.value_or(0),fonts_.provider());value_.boxWidth=std::max(1,surface.width);value_.boxHeight=std::max(1,surface.height);}
  value_.boxed=boxed;if(!boxed){value_.boxWidth=128;value_.boxHeight=64;}update();
 }
 void selectFontAfterRemoval(){const auto remaining=fonts_.catalog();value_.fontFamily=remaining.empty()?defaultTextFontFamily:remaining.front().family;}
 void style(int field,int n){if(field==0)fonts_.recordSize(n);auto [a,b]=text_->selectionRange();if(a!=b&&field<3){TextStyleRun patch;if(field==0)patch.fontSize=n;if(field==1)patch.lineSpacing=n;if(field==2)patch.letterSpacing=n;value_.styleRuns=applyTextStyleRun(value_.styleRuns,textUtf16Index(text_->value(),a),textUtf16Index(text_->value(),b),patch,int(value_.text.size()));}else{if(field==0)value_.fontSize=n;if(field==1)value_.lineSpacing=n;if(field==2)value_.letterSpacing=n;}update();}
 std::string fontDescription(const TextFontOption& option){if(!option.builtIn)return {};const char* key=option.family==defaultTextFontFamily?"textTool.fontDescription.fusionPixel":option.family=="Silkscreen"?"textTool.fontDescription.silkscreen":option.family=="Tiny5"?"textTool.fontDescription.tiny5":option.family=="Noto Sans SC"?"textTool.fontDescription.notoSansSc":nullptr;return key?utf8Text(preferenceMessage(*this,unicodeText(key))):std::string{};}
 void catalog(bool reload=true){
  if(reload)options_=fonts_.catalog();
  if(std::none_of(options_.begin(),options_.end(),[&](const auto& option){return option.family==value_.fontFamily;}))
   options_.push_back({value_.fontFamily,{},false,false,0,{}});
  const std::vector<std::string> bundled{defaultTextFontFamily,"Silkscreen","Tiny5","Noto Sans SC"};
  auto rank=[&](const auto& option){return option.builtIn?std::find(bundled.begin(),bundled.end(),option.family)-bundled.begin():std::ptrdiff_t(bundled.size());};
  std::stable_sort(options_.begin(),options_.end(),[&](const auto& a,const auto& b){return rank(a)<rank(b);});
  const auto language=preferencesLanguage(*this);
  const int locale=language?std::clamp(language->locale,0,8):0;
  constexpr const char32_t* builtIn[]{U"软件自带",U"Built-in Fonts",U"内蔵フォント",U"내장 글꼴",U"Polices intégrées",U"Integrierte Schriften",U"Fuentes integradas",U"Fontes integradas",U"Встроенные шрифты"};
  family_->optionGroups.clear();
  if(!options_.empty()&&options_.front().builtIn)family_->optionGroups.emplace(0,builtIn[locale]);
  const auto system=std::find_if(options_.begin(),options_.end(),[](const auto& option){return !option.builtIn;});
  if(system!=options_.end())family_->optionGroups.emplace(int(system-options_.begin()),preferenceMessage(*this,U"textTool.systemFonts"));
  std::vector<std::u32string> names;
  family_->optionTooltips.clear();
  int index=0;
  for(const auto& option:options_){
   if(option.family==value_.fontFamily)index=int(names.size());
   names.push_back(unicodeText(option.family));
   family_->optionTooltips.push_back(fontDescription(option));
  }
  family_->setOptions(std::move(names));family_->setSelectedIndex(index);syncFontActions();
 }
 // Legacy addFont promotes the returned identity in this dialog only.
 void acceptImportedFont(TextFontOption option){
  auto folded=[](const std::string& family){auto wide=winrt::to_hstring(family);const int count=LCMapStringEx(LOCALE_NAME_USER_DEFAULT,LCMAP_LOWERCASE,wide.data(),int(wide.size()),nullptr,0,nullptr,nullptr,0);if(!count&&wide.size())throw std::runtime_error("Cannot compare font families");std::wstring result(count,L'\0');if(count&&!LCMapStringEx(LOCALE_NAME_USER_DEFAULT,LCMAP_LOWERCASE,wide.data(),int(wide.size()),result.data(),count,nullptr,nullptr,0))throw std::runtime_error("Cannot compare font families");return result;};
  const auto key=folded(option.family);options_.erase(std::remove_if(options_.begin(),options_.end(),[&](const auto& old){return folded(old.family)==key;}),options_.end());options_.insert(options_.begin(),option);selectFont(option.family);catalog(false);update();fontMessage_=std::u32string(option.imported?U"已导入字体：":U"已选择字体：")+unicodeText(option.family);invalidate();
 }
 // Font operation status is independent of raster preview errors, as in legacy.
 void deleteSelectedFont(){int n=family_->selectedIndex();if(fontBusy_||n<0||n>=int(options_.size())||!options_[n].imported)return;const auto selected=options_[n];startFontTask([service=fonts_,id=selected.id]()mutable{service.erase(id);return FontResult{{},service.catalog()};},selected.family);}
 PixelButton* button(std::u32string label,std::function<void()> action){auto b=new PixelButton(font_,skin_,text(label),action);addChild(b);return b;}
public:
 TextToolDialog(const PixelFont& font,const Skin& skin,const Skin& icons,TextFontService& fonts,TextCelData value,std::function<void(const TextCelData&,bool)> preview,std::filesystem::path colorStorage,bool editing=false,std::shared_ptr<PreferencesLanguage> language={},bool canInsert=false):PixelDialog(skin,"",ui::PopupWindow::ClickBehavior::DoNothingOnClick),font_(font),skin_(skin),fonts_(fonts),value_(std::move(value)),preview_(std::move(preview)),editing_(editing),canInsert_(canInsert){
 if(language)setProperty(language);setAutoRemap(false);setWantFocus(true);tips_=new ui::TooltipManager;addChild(tips_);setEnterBehavior(ui::PopupWindow::EnterBehavior::DoNothingOnEnter);text_=new TextToolContentArea(font,skin,language);addChild(text_);text_->setValue(textUtf32(value_.text));resizeGrip_=new TextAreaResizeGrip(skin_,[this](int delta){const int before=textAreaHeight_;textAreaHeight_=std::clamp(textAreaHeight_+delta/uiScale,32,180);if(before!=textAreaHeight_){auto r=bounds();r.h+=(textAreaHeight_-before)*uiScale;setBounds(r);}layoutTextControls();invalidate();});addChild(resizeGrip_);text_->changed=[this](const auto& s){const auto next=textUtf16(s);value_.styleRuns=reconcileTextStyleRuns(value_.styleRuns,value_.text,next);value_.text=next;update();};text_->cancel=[this]{closeWindow(nullptr);};family_=new PixelDropdown(font,skin);addChild(family_);family_->notifyOnReselect=true;family_->popupStateChanged=[this](bool open){familyPopupOpen_=open;};
 {auto content=std::make_shared<DropdownOptionContent>();auto cache=std::make_shared<std::map<std::pair<std::string,int>,os::SurfaceRef>>();
 content->paint=[this,cache](ui::Graphics& g,gfx::Rect r,int index,gfx::Color ink){
  if(index<0||index>=int(options_.size()))return;
  const auto& option=options_[index];
  const int left=r.x+4,width=std::max(1,r.w-8);
  const auto key=std::make_pair(option.family,width);
  auto at=cache->find(key);
  if(at==cache->end()){
   os::SurfaceRef image;
   try{
    if(!option.file.empty()){
     auto sample=newTextToolData(0xffffffff,textFontDefaultSize(option.family).value_or(10));
     sample.fontFamily=option.family;sample.text=textUtf16(unicodeText(option.family));
     const auto glyph=rasterizeText(sample,0,0,fonts_.provider());
     image=os::instance()->makeRgbaSurface(std::min(width,glyph.width),glyph.height);
     {os::SurfaceLock lock(image.get());
      for(int y=0;y<image->height();++y)for(int x=0;x<image->width();++x)
       image->putPixel(gfx::rgba(255,255,255,glyph.pixels[std::size_t(y)*glyph.width+x]>>24),x,y);}
    }else{
     const auto glyph=fonts_.systemPreview(option.family,width);
     image=os::instance()->makeRgbaSurface(glyph.width,glyph.height);
     {os::SurfaceLock lock(image.get());
      for(int y=0;y<glyph.height;++y)for(int x=0;x<glyph.width;++x)
       image->putPixel(gfx::rgba(255,255,255,glyph.alpha[std::size_t(y)*glyph.width+x]),x,y);}
    }
    image->setImmutable();
   }catch(const std::exception&){}
   at=cache->emplace(key,std::move(image)).first;
  }
  if(!at->second){
   const auto label=unicodeText(option.family);
   font_.draw(g,label,left,DialogLayout::centeredInkY(font_,label,r.y,r.h),ink);
   return;
  }
  const auto& image=at->second;
  ui::Paint paint;paint.blendMode(os::BlendMode::SrcOver);
  paint.skPaint().setColorFilter(SkColorFilters::Blend(SkColorSetARGB(gfx::geta(ink),gfx::getr(ink),gfx::getg(ink),gfx::getb(ink)),SkBlendMode::kSrcIn));
  g.drawSurface(image.get(),{0,0,image->width(),image->height()},{left,r.y+(r.h-image->height())/2,image->width(),image->height()},os::Sampling(),&paint);
 };family_->setProperty(content);}
family_->changed=[this](int n){if(n<0||n>=int(options_.size()))return;selectFont(options_[n].family);syncFontActions();update();};
 for(int i=0;i<3;++i){auto e=new PixelEntry(font,skin);e->numeric=true;e->suffix=U"px";e->deferredNumeric=true;e->numericMinimum=i==1?-256:i==2?-64:1;e->numericMaximum=i==2?256:512;addChild(e);numbers_.push_back(e);e->setText(std::to_string(i==0?value_.fontSize:i==1?value_.lineSpacing:value_.letterSpacing));
  e->numericValue=[this,i]{auto [a,b]=text_->selectionRange();const auto selected=textSelectionStyle(value_,textUtf16Index(text_->value(),a),textUtf16Index(text_->value(),b));return double(i==0?selected.fontSize.value_or(0):i==1?selected.lineSpacing.value_or(0):selected.letterSpacing.value_or(0));};
  e->numericMixed=[this,i]{auto [a,b]=text_->selectionRange();const auto selected=textSelectionStyle(value_,textUtf16Index(text_->value(),a),textUtf16Index(text_->value(),b));return i==0?!selected.fontSize:i==1?!selected.lineSpacing:!selected.letterSpacing;};
  e->numericMounted=[this,e]{return isVisible()&&e->isEnabled();};
  auto commit=[this,e,i]{if(syncing_)return;try{std::size_t used=0;double n=std::stod(e->text(),&used);if(used==e->text().size()&&std::isfinite(n))style(i,int(std::floor(std::clamp(n,e->numericMinimum,e->numericMaximum)+.5)));}catch(...){}};
  e->deferredCommit=commit;e->Change.connect(commit);e->blur=[this]{syncSelection();};e->accept=[this]{if(ok_->isEnabled())ok_->Click();else if(createLayer_&&createLayer_->isEnabled())createLayer_->Click();};e->cancel=[this]{closeWindow(nullptr);};
 }
 auto dropdown=[&](std::vector<std::u32string> labels,int index,std::function<void(int)> change){auto d=new PixelDropdown(font,skin);addChild(d);for(auto& label:labels)label=text(label);d->setOptions(labels);d->setSelectedIndex(index);d->changed=std::move(change);return d;};align_=dropdown({U"左对齐",U"居中",U"右对齐"},int(value_.align),[this](int n){value_.align=TextCelData::Align(n);update();});layout_=dropdown({U"自由文字",U"文字框"},value_.boxed?1:0,[this](int n){setLayoutMode(n==1);});spacing_=dropdown({U"字体间距",U"实际间距"},value_.actualSpacing?1:0,[this](int n){const bool wasActual=value_.actualSpacing;value_.actualSpacing=n==1;if(value_.actualSpacing&&!wasActual){if(!value_.lineSpacing)value_.lineSpacing=1;if(!value_.letterSpacing)value_.letterSpacing=1;for(auto& r:value_.styleRuns){if(r.lineSpacing&&!*r.lineSpacing)r.lineSpacing=1;if(r.letterSpacing&&!*r.letterSpacing)r.letterSpacing=1;}numbers_[1]->setText(std::to_string(value_.lineSpacing));numbers_[2]->setText(std::to_string(value_.letterSpacing));}update();});render_=dropdown({U"像素",U"平滑"},value_.smooth?1:0,[this](int n){value_.smooth=n==1;update();});
 spacing_->optionTooltips={utf8Text(text(U"字间距使用字体自带字宽与留白，行间距使用字体默认行高。")),utf8Text(text(U"按文字实际可见像素计算字间距与行间距，0px 时可见像素直接相接。"))};
 color_=button(U"",[this,&icons,colorStorage]{if(!colorPopup_)colorPopup_=std::make_unique<ColorEditorPopup>(font_,skin_,icons,colorStorage);colorPopup_->setDisplay(display(),false);colorPopup_->open(color_->bounds(),display()->bounds(),textSelectionStyle(value_,textUtf16Index(text_->value(),text_->selectionRange().first),textUtf16Index(text_->value(),text_->selectionRange().second)).color.value_or(value_.color),text(U"文字颜色"),{},[this](std::uint32_t n){auto [a,b]=text_->selectionRange();if(a==b)value_.color=n;else{TextStyleRun patch;patch.color=n;value_.styleRuns=applyTextStyleRun(value_.styleRuns,textUtf16Index(text_->value(),a),textUtf16Index(text_->value(),b),patch,int(value_.text.size()));}color_->swatch=n;color_->invalidate();update();},{});});color_->colorRole=true;color_->swatch=value_.color;
 bindGlobalColorDrag(*color_,[this](std::uint32_t n){auto [a,b]=text_->selectionRange();if(a==b)value_.color=n;else{TextStyleRun patch;patch.color=n;value_.styleRuns=applyTextStyleRun(value_.styleRuns,textUtf16Index(text_->value(),a),textUtf16Index(text_->value(),b),patch,int(value_.text.size()));}color_->swatch=n;color_->invalidate();update();});

 ok_=button(editing_?U"保存":creationAction(true),[this]{finish(!editing_);});
 if(!editing_){
  createLayer_=button(creationAction(false),[this]{finish(false);});
  const auto lang=preferencesLanguage(*this);
  const bool chinese=!lang||lang->locale==0;
  tips_->addTooltipFor(createLayer_,chinese?"新建独立的文本图层，只在当前帧写入可编辑文字。":"Create an editable text layer with text in the current frame.");
  tips_->addTooltipFor(ok_,chinese?"普通单元格插入像素文字，空白文本单元格插入可编辑文字。":"Insert text as pixels in a raster cel or as editable text in an empty text cel.");
 }
cancel_=button(U"取消",[this]{closeWindow(nullptr);});close_=button(U"",[this]{closeWindow(nullptr);});close_->iconSkin=&icons;close_->icon="close";close_->skinStyle="icon_button";live_=new PixelSwitch(font_,skin_,text(U"实时预览"),true,[this](bool enabled){live=enabled;update();});addChild(live_);
 import_=button(U"",[this]{fontMessage_.clear();invalidate();try{wchar_t path[32768]{};OPENFILENAMEW o{};o.lStructSize=sizeof(o);o.lpstrFilter=L"Fonts\0*.ttf;*.ttc;*.otf;*.woff;*.woff2\0\0";o.lpstrFile=path;o.nMaxFile=32768;o.Flags=OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR;if(GetOpenFileNameW(&o)){startFontTask([service=fonts_,source=std::filesystem::path(path)]()mutable{return FontResult{service.importFile(source),{}};});}}catch(const std::exception&){fontMessage_=U"无法加载该字体。";invalidate();}});
 system_=button(U"系统字体",[this]{try{SystemFontSearchPopup popup(font_,skin_,systemFamilies_,&fonts_,preferencesLanguage(*this));popup.setDisplay(display(),false);const auto area=display()->bounds();const int w=std::min(420*uiScale,area.w),h=std::min(SystemFontSearchPopup::preferredHeight*uiScale,area.h);popup.setBounds({std::clamp(system_->bounds().x,area.x,std::max(area.x,area.x2()-w)),std::clamp(system_->bounds().y2()+2*uiScale,area.y,std::max(area.y,area.y2()-h)),w,h});popup.openWindowInForeground();system_->requestFocus();if(popup.chosen()){fontMessage_.clear();startFontTask([service=fonts_,family=*popup.chosen()]()mutable{return FontResult{service.importSystem(family),{}};});}}catch(const std::exception&){fontMessage_=U"无法加载该字体。";invalidate();}});erase_=button(U"",[this]{deleteSelectedFont();});import_->setVisible(false);import_->iconSkin=&icons;import_->icon="folderOpen";import_->skinStyle="icon_button";erase_->iconSkin=&icons;erase_->icon="delete";erase_->skinStyle="icon_button";tips_->addTooltipFor(import_,utf8Text(text(U"选择本地字体")));for(const auto* family:{defaultTextFontFamily,"Silkscreen","Tiny5","Noto Sans SC"})options_.push_back({family,{},false,true,0,{}});catalog(false);text_->selectionChanged=[this]{syncSelection();};text_->setSelectionRange(0,0);syncSelection();fontTimer_.Tick.connect([this]{pumpFontTask();});loadInitialCatalog();loadSystemCatalog();
 }
 ~TextToolDialog(){initialCatalogTimer_.stop();fontTimer_.stop();systemCatalogTimer_.stop();geometryTimer_.stop();if(colorPopup_)colorPopup_->closeWindow(nullptr);}
 void smokeEditing(){
 initialCatalogTimer_.stop();
 {std::promise<std::vector<TextFontOption>> loaded;initialCatalog_=loaded.get_future();const auto before=options_.size();pumpInitialCatalog();if(options_.size()!=before)throw std::runtime_error("Pending initial catalog changed options");loaded.set_value(fonts_.catalog());pumpInitialCatalog();if(options_.empty())throw std::runtime_error("Initial catalog completion lost fonts");}
 {std::promise<std::vector<TextFontOption>> failed;initialCatalog_=failed.get_future();failed.set_exception(std::make_exception_ptr(std::runtime_error("Initial catalog fixture")));const auto before=options_.size();pumpInitialCatalog();if(options_.size()!=before||fontMessage_!=U"无法加载该字体。")throw std::runtime_error("Initial catalog failure lost options or feedback");fontMessage_.clear();}
 // Completion is applied only on the dialog thread; incomplete/failed catalogs
 // keep the legacy disabled import entry. No worker captures this dialog.
 systemCatalogTimer_.stop();
 {std::promise<std::vector<std::string>> pending;systemCatalog_=pending.get_future();system_->setEnabled(false);pumpSystemCatalog();if(system_->isEnabled())throw std::runtime_error("Pending system catalog enabled import");pending.set_value({"Fixture font"});pumpSystemCatalog();if(!system_->isEnabled()||systemFamilies_!=std::vector<std::string>{"Fixture font"})throw std::runtime_error("System catalog completion not applied");}
 {std::promise<std::vector<std::string>> empty;systemCatalog_=empty.get_future();empty.set_value({});pumpSystemCatalog();if(system_->isEnabled())throw std::runtime_error("Empty system catalog enabled import");}
 {std::promise<std::vector<std::string>> failed;systemCatalog_=failed.get_future();failed.set_exception(std::make_exception_ptr(std::runtime_error("Catalog fixture")));pumpSystemCatalog();if(system_->isEnabled()||fontMessage_!=U"无法加载该字体。")throw std::runtime_error("System catalog failure missing");fontMessage_.clear();}
 {std::vector<std::string> names{"Alpha","Beta"};for(int i=0;i<20;++i)names.push_back("Font "+std::to_string(i));SystemFontSearchPopup search(font_,skin_,std::move(names),&fonts_);search.setDisplay(display(),false);search.setBounds({bounds().x,bounds().y,420*uiScale,SystemFontSearchPopup::preferredHeight*uiScale});std::exception_ptr failure;ui::Timer verify(60,&search);verify.Tick.connect([&]{verify.stop();try{search.smoke();}catch(...){failure=std::current_exception();search.closeWindow(nullptr);}});verify.start();search.openWindowInForeground();if(failure)std::rethrow_exception(failure);SystemFontSearchPopup cancelled(font_,skin_,{"Alpha"});cancelled.setDisplay(display(),false);cancelled.setBounds(search.bounds());ui::Timer cancelTimer(60,&cancelled);cancelTimer.Tick.connect([&]{cancelTimer.stop();ui::KeyMessage escape(ui::kKeyDownMessage,ui::kKeyEsc,ui::kKeyNoneModifier,0,0);cancelled.onProcessMessage(&escape);});cancelTimer.start();cancelled.openWindowInForeground();if(cancelled.chosen())throw std::runtime_error("Cancelled system font search selected a font");}
 const auto original=value_;const bool originalLive=live;const int originalLastSize=fonts_.lastSize();auto check=[](bool ok,const char* why){if(!ok)throw std::runtime_error(why);};
 // Real worker import/delete round trip in a private fixture library.
 {const auto persistent=fonts_.catalog();const auto builtin=std::find_if(persistent.begin(),persistent.end(),[](const auto& option){return option.builtIn&&!option.file.empty();});check(builtin!=persistent.end(),"Async font fixture needs bundled font");
  const auto root=std::filesystem::temp_directory_path()/(L"moonsprite-font-dialog-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64()));std::filesystem::create_directories(root);
  TextFontService isolated(root/"library",builtin->file.parent_path(),root/"usage.txt");const auto source=root/"import-roundtrip.woff2";
  // Use the bundled Fusion WOFF2 bytes under a distinct imported identity.
  std::filesystem::copy_file(builtin->file.parent_path()/"moonsprite-builtin-fusion-pixel-10px-prop-zh-hans.woff2",source);
  TextToolDialog probe(font_,skin_,skin_,isolated,original,[](const auto&,bool){},root/"color.txt");probe.initialCatalogTimer_.stop();probe.systemCatalogTimer_.stop();probe.fontTimer_.stop();
  auto finish=[&]{const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(15);while(probe.fontTask_.valid()&&probe.fontTask_.wait_for(std::chrono::milliseconds(1))!=std::future_status::ready){if(std::chrono::steady_clock::now()>deadline)throw std::runtime_error("Async font round trip timed out");}probe.pumpFontTask();};
  probe.startFontTask([service=isolated,source]()mutable{return FontResult{service.importFile(source),{}};});check(probe.fontBusy_&&!probe.import_->isEnabled(),"Real import enters busy state");probe.value_.text=u"Edited during import";finish();
  check(!probe.fontBusy_&&probe.import_->isEnabled()&&probe.erase_->isEnabled()&&probe.value_.text==u"Edited during import","Import completion retains current text and restores actions");const auto importedOption=probe.options_.at(probe.family_->selectedIndex());check(importedOption.imported&&std::filesystem::exists(importedOption.file)&&probe.fontMessage_==U"已导入字体："+unicodeText(importedOption.family),"Real import selects persisted identity and reports success");
  probe.deleteSelectedFont();finish();check(!probe.fontBusy_&&!std::filesystem::exists(importedOption.file)&&probe.value_.fontFamily==isolated.catalog().front().family&&probe.value_.text==u"Edited during import"&&probe.fontMessage_==U"已删除字体："+unicodeText(importedOption.family),"Real delete removes resource, selects fallback and retains current text");
 }
 value_.fontFamily="MoonSprite missing document font";const auto missingSize=value_.fontSize;catalog();
 check(options_.at(family_->selectedIndex()).family==value_.fontFamily&&!erase_->isEnabled()&&value_.fontSize==missingSize,"Missing document font remains selected without import or size changes");
 catalog();check(std::count_if(options_.begin(),options_.end(),[&](const auto& option){return option.family==value_.fontFamily;})==1,"Missing document font catalog does not duplicate placeholder");
 value_=original;catalog();check(options_[family_->selectedIndex()].family==original.fontFamily,"Font catalog restores actual document selection");
 // Use the actual layout callback and glyph provider in both render/spacing modes.
 {const auto saved=value_;for(bool actual:{false,true})for(bool smooth:{false,true}){
  value_=saved;value_.text=u"AB\nCD";value_.actualSpacing=actual;value_.smooth=smooth;value_.boxed=false;value_.originX=7;value_.originY=-3;value_.boxWidth=997;value_.boxHeight=881;
  const auto free=rasterizeText(value_,7,-3,fonts_.provider());layout_->changed(1);
  check(value_.boxed&&value_.boxWidth==free.width&&value_.boxHeight==free.height&&value_.originX==7&&value_.originY==-3,"Free-to-box uses current rendered extent without moving origin");
  check(align_->isEnabled()&&numbers_.size()==3,"Box alignment stays available without dimension fields");
  placeText({7,-3,73,41});layout_->changed(1);check(value_.boxWidth==73&&value_.boxHeight==41,"Repeated box selection preserves edited dimensions");
  layout_->changed(0);check(!value_.boxed&&!align_->isEnabled(),"Free mode clears active box dimensions");
  const auto again=rasterizeText(value_,7,-3,fonts_.provider());layout_->changed(1);check(value_.boxWidth==again.width&&value_.boxHeight==again.height,"Re-enter box measures free layout rather than stale box");
 }value_=saved;update();}
 {const auto saved=value_;value_.actualSpacing=false;value_.lineSpacing=value_.letterSpacing=0;TextStyleRun zero;zero.start=0;zero.end=1;zero.lineSpacing=zero.letterSpacing=0;value_.styleRuns={zero};spacing_->changed(1);check(value_.lineSpacing==1&&value_.letterSpacing==1&&value_.styleRuns[0].lineSpacing==1&&value_.styleRuns[0].letterSpacing==1,"Entering actual spacing replaces zero base and range spacing");value_.lineSpacing=value_.letterSpacing=0;value_.styleRuns[0].lineSpacing=value_.styleRuns[0].letterSpacing=0;spacing_->changed(1);check(value_.lineSpacing==0&&value_.letterSpacing==0&&value_.styleRuns[0].lineSpacing==0&&value_.styleRuns[0].letterSpacing==0,"Reselecting actual spacing preserves intentional zeros");spacing_->changed(0);check(!value_.actualSpacing&&value_.lineSpacing==0&&value_.styleRuns[0].lineSpacing==0,"Font spacing preserves values");value_=saved;update();}
 const auto beforeImportOptions=options_;TextFontOption imported{"tiny5",{},true,false,0,"dialog-import-fixture"};acceptImportedFont(imported);
 check(fontMessage_==U"已导入字体：tiny5","Import success identifies the font");update();check(fontMessage_==U"已导入字体：tiny5","Ordinary preview preserves font status");
 check(options_.at(family_->selectedIndex()).id==imported.id&&erase_->isEnabled()&&value_.fontFamily=="tiny5","Imported font identity is promoted and selected");
 check(std::none_of(options_.begin()+1,options_.end(),[](const auto& option){return option.family=="Tiny5";}),"Imported family replaces case-insensitive prior option");
 imported.id="dialog-import-replacement";acceptImportedFont(imported);check(options_.at(family_->selectedIndex()).id==imported.id&&options_.size()==beforeImportOptions.size(),"Repeated import replaces dialog identity without duplicate");
 {const auto beforeFailure=value_;const auto previousOptions=options_;const auto selected=family_->selectedIndex();deleteSelectedFont();check(fontBusy_&&!import_->isEnabled()&&!system_->isEnabled()&&!erase_->isEnabled(),"Font operation disables actions");while(fontTask_.valid()&&fontTask_.wait_for(std::chrono::seconds(0))!=std::future_status::ready){manager()->dispatchMessages();std::this_thread::yield();}pumpFontTask();check(!fontBusy_&&import_->isEnabled(),"Font operation restores actions");check(fontMessage_==U"无法删除该字体。"&&options_.size()==previousOptions.size()&&family_->selectedIndex()==selected&&value_.fontFamily==beforeFailure.fontFamily,"Failed font deletion retains selection and reports failure");update();check(fontMessage_==U"无法删除该字体。","Preview does not clear deletion failure");TextFontOption localFont{"Fixture local",{},false,false,0,{}};acceptImportedFont(localFont);check(fontMessage_==U"已选择字体：Fixture local","Local font selection has distinct status");fontMessage_.clear();}
 value_=original;catalog();check(std::none_of(options_.begin(),options_.end(),[](const auto& option){return option.id=="dialog-import-replacement";}),"Reload restores persistent usage-sorted catalog");
 value_=newTextToolData(0xff102030);value_.text=u"A\U0001f600BC";TextStyleRun run;run.start=1;run.end=3;run.fontSize=18;run.color=0xffaabbcc;value_.styleRuns={run};text_->setValue(textUtf32(value_.text));
 text_->setSelectionRange(1,2);check(numbers_[0]->text()=="18"&&color_->colorRole&&color_->swatch==*run.color,"Selected UTF16 style sync");
 text_->setSelectionRange(0,2);check(numbers_[0]->text().empty()&&!color_->colorRole,"Mixed selection style");
 text_->setSelectionRange(1,1);check(numbers_[0]->text()=="18","Caret style");text_->setSelectionRange(4,4);check(numbers_[0]->text()=="10","End caret style fallback");
 text_->setSelectionRange(1,2);style(0,20);check(textStyleAt(value_,1).fontSize==20&&textStyleAt(value_,2).fontSize==20&&textStyleAt(value_,3).fontSize==10,"UTF16 style range");check(fonts_.lastSize()==20,"Selected-range size is remembered immediately");
 text_->setSelectionRange(4,4);style(0,12);check(value_.fontSize==12&&textStyleAt(value_,1).fontSize==20,"No selection updates base style");check(fonts_.lastSize()==12,"Base size is remembered before dialog confirmation");
 {auto entry=numbers_[0];const auto size=value_.fontSize;entry->setText("37");entry->onChange();check(value_.fontSize==size,"Numeric draft must not change text before commit");entry->setText("(8+3)*2");check(entry->commitExpression()&&value_.fontSize==22&&fonts_.lastSize()==22,"Text numeric expression commits and remembers size");entry->setText("1/0");check(!entry->commitExpression()&&value_.fontSize==22&&entry->text()=="22","Invalid expression restores value without editing");entry->setText("9999");entry->commitExpression();check(value_.fontSize==512,"Font size bounded at commit");entry->setText("10.5");entry->commitExpression();check(value_.fontSize==11,"Text numeric rounding follows Math.round");entry->adjustNumber(-1);check(value_.fontSize==10,"Numeric step uses committed value immediately");
  numbers_[1]->setText("-1.5");numbers_[1]->commitExpression();check(value_.lineSpacing==-1,"Negative half rounds toward positive infinity");numbers_[2]->setText("-999");numbers_[2]->commitExpression();check(value_.letterSpacing==-64,"Letter spacing lower bound");
  text_->setSelectionRange(1,2);entry->setText("24");entry->commitExpression();check(textStyleAt(value_,1).fontSize==24&&textStyleAt(value_,2).fontSize==24&&value_.fontSize==10,"Deferred numeric commit preserves UTF16 selected range");text_->setSelectionRange(4,4);style(0,size);
 }
 {const auto saved=value_;const int remembered=fonts_.lastSize();text_->setSelectionRange(0,2);auto entry=numbers_[0];check(entry->numericMixed()&&entry->text().empty(),"Mixed font size displays empty");entry->setText("1/0");check(!entry->commitExpression()&&entry->text().empty()&&fonts_.lastSize()==remembered,"Invalid mixed draft stays empty without preference change");entry->setText(" ");check(!entry->commitExpression()&&entry->text().empty(),"Blank mixed draft stays empty");entry->adjustNumber(1);check(textStyleAt(value_,0).fontSize==1&&textStyleAt(value_,1).fontSize==1&&!entry->numericMixed(),"Mixed font size step starts from zero and clamps");value_=saved;text_->setSelectionRange(4,4);fonts_.recordSize(remembered);update();}
 const auto savedRuns=value_.styleRuns;selectFont("Tiny5");check(value_.fontSize==8&&fonts_.lastSize()==8&&value_.styleRuns.size()==savedRuns.size()&&value_.styleRuns[0].fontSize==savedRuns[0].fontSize,"Font selection applies default base size and preserves range overrides");selectFont("Arial");check(value_.fontSize==8&&fonts_.lastSize()==8,"Font without default preserves current size");selectFontAfterRemoval();check(value_.fontFamily==fonts_.catalog().front().family&&value_.fontSize==8,"Font removal fallback uses usage-sorted catalog without changing size");
 auto key=[&](ui::KeyScancode scan,ui::KeyModifiers mods,int c=0){ui::KeyMessage message(ui::kKeyDownMessage,scan,mods,c,0);check(text_->onProcessMessage(&message),"Text key was not consumed");};
 key(ui::kKeyNil,ui::kKeyNoneModifier,'x');key(ui::kKeyNil,ui::kKeyNoneModifier,'y');check(value_.text==u"A\U0001f600BCxy","Text typing");
 key(ui::kKeyZ,ui::kKeyCtrlModifier);check(value_.text==u"A\U0001f600BC"&&text_->selectionRange()==std::pair<int,int>{4,4},"Local grouped undo");
 key(ui::kKeyY,ui::kKeyCtrlModifier);check(value_.text==u"A\U0001f600BCxy","Local redo");
 text_->setSelectionRange(1,2);key(ui::kKeyBackspace,ui::kKeyNoneModifier);check(value_.text==u"ABCxy","Unicode deletion");key(ui::kKeyZ,ui::kKeyCtrlModifier);check(value_.text==u"A\U0001f600BCxy"&&text_->selectionRange()==std::pair<int,int>{1,2},"Local undo restores selection");
 key(ui::kKeyNil,ui::kKeyNoneModifier,'q');check(!text_->redoLocal(),"New edit must clear redo");
 // Drive the same key handler used by both text and layer-property inputs.
 text_->setValue(U"ABCDE\nx\nABCDE");
 auto at=[&](int a,int b){check(text_->selectionRange()==std::pair<int,int>{a,b},"Text keyboard selection position");};
 text_->setSelectionRange(1,4);key(ui::kKeyLeft,ui::kKeyNoneModifier);at(1,1);
 text_->setSelectionRange(4,1);key(ui::kKeyRight,ui::kKeyNoneModifier);at(4,4);
 text_->setSelectionRange(1,4);key(ui::kKeyLeft,ui::kKeyShiftModifier);at(1,3);
 text_->setSelectionRange(4,4);key(ui::kKeyDown,ui::kKeyNoneModifier);at(7,7);key(ui::kKeyDown,ui::kKeyNoneModifier);at(12,12);
 key(ui::kKeyUp,ui::kKeyShiftModifier);at(7,12);key(ui::kKeyUp,ui::kKeyShiftModifier);at(4,12);
 // Horizontal navigation resets the desired column after crossing a short row.
 text_->setSelectionRange(4,4);key(ui::kKeyDown,ui::kKeyNoneModifier);key(ui::kKeyLeft,ui::kKeyNoneModifier);key(ui::kKeyDown,ui::kKeyNoneModifier);at(8,8);
 key(ui::kKeyHome,ui::kKeyCtrlModifier);at(0,0);key(ui::kKeyUp,ui::kKeyNoneModifier);at(0,0);
 key(ui::kKeyEnd,ui::kKeyCtrlModifier);at(13,13);key(ui::kKeyDown,ui::kKeyNoneModifier);at(13,13);
 key(ui::kKeyPageUp,ui::kKeyNoneModifier);at(0,0);key(ui::kKeyPageDown,ui::kKeyShiftModifier);at(0,13);
 check(!text_->undoLocal(),"Navigation must not create local text history");
 // Three glyphs fit per visual row; Home/End must not jump the whole paragraph.
 const auto originalTextBounds=text_->bounds();
 auto narrow=originalTextBounds;narrow.w=(12+font_.measure(U"ABC"))*uiScale;text_->setBounds(narrow);
 value_.text=u"ABCDEF\nG";value_.styleRuns.clear();text_->setValue(textUtf32(value_.text));text_->setSelectionRange(1,1);
 key(ui::kKeyEnd,ui::kKeyNoneModifier);at(3,3);key(ui::kKeyHome,ui::kKeyNoneModifier);at(0,0);
 key(ui::kKeyEnd,ui::kKeyShiftModifier);at(0,3);key(ui::kKeyRight,ui::kKeyNoneModifier);at(3,3);key(ui::kKeyHome,ui::kKeyNoneModifier);at(0,0);
 key(ui::kKeyEnd,ui::kKeyShiftModifier);key(ui::kKeyHome,ui::kKeyShiftModifier);at(0,0);
 key(ui::kKeyEnd,ui::kKeyNoneModifier);key(ui::kKeyDown,ui::kKeyNoneModifier);at(6,6);
 key(ui::kKeyUp,ui::kKeyNoneModifier);at(3,3);key(ui::kKeyHome,ui::kKeyNoneModifier);at(0,0);
 // Explicitly setting the same offset addresses the next row's start instead.
 text_->setSelectionRange(3,3);key(ui::kKeyEnd,ui::kKeyNoneModifier);at(6,6);key(ui::kKeyHome,ui::kKeyNoneModifier);at(3,3);
 // An edit and local Undo restore the visual side of the wrap as well as the offset.
 text_->setSelectionRange(1,1);key(ui::kKeyEnd,ui::kKeyNoneModifier);key(ui::kKeyNil,ui::kKeyNoneModifier,'z');
 key(ui::kKeyZ,ui::kKeyCtrlModifier);check(value_.text==u"ABCDEF\nG","Wrapped input undo restores content");at(3,3);
 key(ui::kKeyHome,ui::kKeyNoneModifier);at(0,0);
 // Hit testing includes the trailing insertion point of the preceding row.
 auto pointer=text_->bounds().origin()+gfx::Point((6+font_.measure(U"ABC"))*uiScale,9*uiScale);
 ui::MouseMessage down(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,pointer);
 text_->onProcessMessage(&down);
 ui::MouseMessage up(ui::kMouseUpMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,pointer);
 text_->onProcessMessage(&up);at(3,3);key(ui::kKeyHome,ui::kKeyNoneModifier);at(0,0);
 text_->setBounds(originalTextBounds);
 // Unicode clusters are single navigation/deletion units, UTF16 styles remain unchanged.
 for(const auto& cluster:std::vector<std::u32string>{U"e\u0301",U"\U0001f1e8\U0001f1f3",U"\U0001f469\u200d\U0001f4bb",U"\U0001f44d\U0001f3fd",U"\u1100\u1161\u11a8"}){
  const auto sample=U"A"+cluster+U"B";const int end=1+int(cluster.size());
  value_.text=textUtf16(sample);value_.styleRuns.clear();text_->setValue(sample);text_->setSelectionRange(1,1);
  key(ui::kKeyRight,ui::kKeyNoneModifier);at(end,end);key(ui::kKeyLeft,ui::kKeyShiftModifier);at(1,end);
  key(ui::kKeyLeft,ui::kKeyNoneModifier);at(1,1);key(ui::kKeyDel,ui::kKeyNoneModifier);check(text_->value()==U"AB","Delete preserves complete Unicode clusters");
  key(ui::kKeyZ,ui::kKeyCtrlModifier);check(text_->value()==sample,"Cluster Delete undo restores original codepoints");at(1,1);
  key(ui::kKeyY,ui::kKeyCtrlModifier);check(text_->value()==U"AB","Cluster Delete redo");key(ui::kKeyZ,ui::kKeyCtrlModifier);
  text_->setSelectionRange(end,end);key(ui::kKeyBackspace,ui::kKeyNoneModifier);check(text_->value()==U"AB","Backspace preserves complete Unicode clusters");
  key(ui::kKeyZ,ui::kKeyCtrlModifier);check(text_->value()==sample,"Cluster Backspace undo");at(end,end);
  text_->setSelectionRange(2,2);key(ui::kKeyDel,ui::kKeyNoneModifier);check(text_->value()==U"AB","Interior caret Delete removes complete cluster");key(ui::kKeyZ,ui::kKeyCtrlModifier);check(text_->value()==sample,"Interior Delete undo");at(2,2);
  key(ui::kKeyBackspace,ui::kKeyNoneModifier);check(text_->value()==U"AB","Interior caret Backspace removes complete cluster");key(ui::kKeyZ,ui::kKeyCtrlModifier);check(text_->value()==sample,"Interior Backspace undo");
 }
 value_.text=u"A\nB";value_.styleRuns.clear();text_->setValue(U"A\nB");text_->setSelectionRange(1,1);key(ui::kKeyDel,ui::kKeyNoneModifier);check(value_.text==u"AB","Newline remains an editable boundary");key(ui::kKeyZ,ui::kKeyCtrlModifier);check(value_.text==u"A\nB","Newline undo");
 // Native pixel geometry has different glyph widths from browser shaping;
 // verify the browser-observed invariant with the actual pointer/key handler.
 const auto clusterBounds=text_->bounds();
 for(const auto& cluster:std::vector<std::u32string>{U"e\u0301",U"\U0001f1e8\U0001f1f3",U"\U0001f469\u200d\U0001f4bb",U"\U0001f44d\U0001f3fd",U"\u1100\u1161\u11a8"}){
  const auto sample=U"A"+cluster+U"B";const int end=1+int(cluster.size());
  value_.text=textUtf16(sample);value_.styleRuns.clear();text_->setValue(sample);
  const int width=std::max(font_.measure(cluster),font_.measure(U"A"));
  auto narrow=clusterBounds;narrow.w=(12+width)*uiScale;text_->setBounds(narrow);
  auto legal=[&]{const auto selected=text_->selectionRange();for(const int offset:{selected.first,selected.second})check(offset==0||offset==1||offset==end||offset==end+1,"Pointer/vertical selection must not split Unicode cluster");};
  auto pointer=[&](ui::MessageType type,int x,int row,ui::KeyModifiers modifiers=ui::kKeyNoneModifier){ui::MouseMessage event(type,os::PointerType::Mouse,ui::kButtonLeft,modifiers,text_->bounds().origin()+gfx::Point((6+x)*uiScale,(9+12*row)*uiScale));check(text_->onProcessMessage(&event),"Cluster pointer input consumed");legal();};
  // Whole cluster wraps after A; its internal codepoints cannot create extra rows.
  text_->setSelectionRange(0,0);key(ui::kKeyDown,ui::kKeyNoneModifier);at(1,1);
  key(ui::kKeyEnd,ui::kKeyNoneModifier);at(end,end);key(ui::kKeyHome,ui::kKeyNoneModifier);at(1,1);
  key(ui::kKeyEnd,ui::kKeyShiftModifier);at(1,end);
  text_->setSelectionRange(0,0);key(ui::kKeyDown,ui::kKeyShiftModifier);at(0,1);key(ui::kKeyDown,ui::kKeyShiftModifier);at(0,end);
  for(int row=0;row<3;++row)for(int x=0;x<=width+2;++x){pointer(ui::kMouseDownMessage,x,row);pointer(ui::kMouseUpMessage,x,row);}
  pointer(ui::kMouseDownMessage,0,0);pointer(ui::kMouseMoveMessage,width,1);pointer(ui::kMouseUpMessage,width,1);at(0,end);
  pointer(ui::kMouseDownMessage,width,1);pointer(ui::kMouseMoveMessage,0,0);pointer(ui::kMouseUpMessage,0,0);at(0,end);
  pointer(ui::kMouseDownMessage,0,1);pointer(ui::kMouseUpMessage,0,1);at(1,1);
  pointer(ui::kMouseDownMessage,width,1,ui::kKeyShiftModifier);pointer(ui::kMouseUpMessage,width,1,ui::kKeyShiftModifier);at(1,end);
  check(text_->value()==sample&&!text_->undoLocal(),"Pointer and vertical navigation do not alter content/history");
 }
 text_->setBounds(clusterBounds);
 int doubleClickCase=0;std::string doubleClickErrors;
 for(const auto& fixture:textDoubleClickBrowserCases){
  const std::u32string sample=fixture.text;value_.text=textUtf16(sample);value_.styleRuns.clear();text_->setValue(sample);
  const int x=font_.measure(sample.substr(0,fixture.index))+std::max(1,font_.measure(sample.substr(fixture.index,1))*fixture.percent/100);
  const auto point=text_->bounds().origin()+gfx::Point((6+x)*uiScale,9*uiScale);
  auto pointer=[&](ui::MessageType type){ui::MouseMessage event(type,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,point);return text_->onProcessMessage(&event);};
  // Toolkit emits double-click for the second press, followed by mouse release.
  pointer(ui::kMouseDownMessage);pointer(ui::kMouseUpMessage);check(pointer(ui::kDoubleClickMessage),"Double click is consumed");pointer(ui::kMouseUpMessage);
  if(text_->selectionRange()!=std::pair<int,int>{fixture.start,fixture.end}){doubleClickErrors+="Browser double-click mismatch in case "+std::to_string(doubleClickCase)+" actual="+std::to_string(text_->selectionRange().first)+","+std::to_string(text_->selectionRange().second)+"\n";++doubleClickCase;continue;}
  check(text_->value()==sample&&!text_->undoLocal(),"Double click does not edit content/history");
  key(ui::kKeyDel,ui::kKeyNoneModifier);const auto expected=sample.substr(0,fixture.start)+sample.substr(fixture.end);
  check(text_->value()==expected,"Delete uses double-click selection");key(ui::kKeyZ,ui::kKeyCtrlModifier);
  check(text_->value()==sample&&text_->selectionRange()==std::pair<int,int>{fixture.start,fixture.end},"Double-click selection is restored by local Undo");
  ++doubleClickCase;
 }
 if(!doubleClickErrors.empty())throw std::runtime_error(doubleClickErrors);
 int dragCase=0;std::string dragErrors;
 for(const auto& fixture:textWordDragBrowserCases){
  const std::u32string sample=fixture.text;value_.text=textUtf16(sample);value_.styleRuns.clear();text_->setValue(sample);
  auto point=[&](int index,int percent){const int x=font_.measure(sample.substr(0,index))+std::max(1,font_.measure(sample.substr(index,1))*percent/100);return text_->bounds().origin()+gfx::Point((6+x)*uiScale,9*uiScale);};
  auto pointer=[&](ui::MessageType type,gfx::Point at){ui::MouseMessage event(type,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,at);return text_->onProcessMessage(&event);};
  const auto origin=point(fixture.origin,20),target=point(fixture.target,fixture.percent);
  pointer(ui::kMouseDownMessage,origin);pointer(ui::kMouseUpMessage,origin);pointer(ui::kDoubleClickMessage,origin);
  check(text_->hasCapture(),"Word drag captures pointer");if(fixture.via>=0)pointer(ui::kMouseMoveMessage,point(fixture.via,20));
  pointer(ui::kMouseMoveMessage,target);pointer(ui::kMouseUpMessage,target);
  check(!text_->hasCapture()&&text_->value()==sample&&!text_->undoLocal(),"Word drag releases pointer without content/history edits");
  const auto selected=text_->selectionRange();key(ui::kKeyRight,ui::kKeyShiftModifier);
  if(selected!=std::pair<int,int>{fixture.start,fixture.end}||text_->selectionRange()!=std::pair<int,int>{fixture.shiftStart,fixture.shiftEnd}){if(dragErrors.size()<2500)dragErrors+="Word drag browser mismatch case "+std::to_string(dragCase)+" actual="+std::to_string(selected.first)+","+std::to_string(selected.second)+"\n";}
  ++dragCase;
 }
 // Gesture lifetime must not leak into later input or another document value.
 value_.text=u"one two three";value_.styleRuns.clear();text_->setValue(U"one two three");
 const auto wordOrigin=text_->bounds().origin()+gfx::Point((6+font_.measure(U"one t"))*uiScale,9*uiScale);
 auto beginWordGesture=[&]{ui::MouseMessage message(ui::kDoubleClickMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,wordOrigin);text_->onProcessMessage(&message);check(text_->hasCapture(),"Word gesture starts capture");};
 beginWordGesture();key(ui::kKeyRight,ui::kKeyNoneModifier);check(!text_->hasCapture(),"Keyboard retires word gesture");
 beginWordGesture();ui::Message focusLeave(ui::kFocusLeaveMessage);text_->onProcessMessage(&focusLeave);check(!text_->hasCapture(),"Focus loss retires word gesture");
 beginWordGesture();text_->setValue(U"replacement");check(!text_->hasCapture()&&text_->value()==U"replacement","Replacing content retires word gesture");
 value_.text=u"one two three";text_->setValue(U"one two three");beginWordGesture();const auto captureSelection=text_->selectionRange();text_->releaseMouse();
 ui::MouseMessage captureLost(ui::kMouseMoveMessage,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,wordOrigin+gfx::Point(30*uiScale,0));text_->onProcessMessage(&captureLost);
 check(text_->selectionRange()==captureSelection&&!text_->hasCapture(),"Lost capture stops word expansion");
 if(!dragErrors.empty())throw std::runtime_error(dragErrors);
 int wordCase=0;std::string wordErrors;
 for(const auto& fixture:textWordBrowserCases){
  value_.text=textUtf16(fixture.before);value_.styleRuns.clear();text_->setValue(fixture.before);text_->setSelectionRange(fixture.anchor,fixture.caret);
  const auto modifiers=ui::KeyModifiers(ui::kKeyCtrlModifier|(fixture.shift?ui::kKeyShiftModifier:ui::kKeyNoneModifier));
  key(fixture.key,modifiers);
  if(text_->value()!=fixture.after||text_->selectionRange()!=std::pair<int,int>{fixture.start,fixture.end}){if(wordErrors.size()<3000)wordErrors+="Browser word-navigation mismatch in case "+std::to_string(wordCase)+" actual="+std::to_string(text_->selectionRange().first)+","+std::to_string(text_->selectionRange().second)+" text="+utf8Text(text_->value())+"\n";++wordCase;continue;}
  if(std::u32string(fixture.before)!=fixture.after){
   key(ui::kKeyZ,ui::kKeyCtrlModifier);check(text_->value()==fixture.before,"Word deletion local undo");
   key(ui::kKeyY,ui::kKeyCtrlModifier);check(text_->value()==fixture.after,"Word deletion local redo");
  }else check(!text_->undoLocal(),"Word navigation adds no text history");
  ++wordCase;
 }
 if(!wordErrors.empty())throw std::runtime_error(wordErrors);
 // Browser textarea soft wrap: compare visual Home/End at every logical offset.
 const auto wrapBounds=text_->bounds();int wrapCase=0;std::string wrapErrors;
 for(const auto& fixture:textWrapBrowserCases){
  auto narrow=wrapBounds;narrow.w=(12+fixture.columns*font_.measure(U"a"))*uiScale;narrow.h=500*uiScale;text_->setBounds(narrow);
  const std::u32string sample=fixture.text;value_.text=textUtf16(sample);value_.styleRuns.clear();text_->setValue(sample);
  for(const bool home:{true,false}){text_->setSelectionRange(fixture.offset,fixture.offset);key(home?ui::kKeyHome:ui::kKeyEnd,ui::kKeyNoneModifier);const int expected=home?fixture.home:fixture.end;if(text_->selectionRange()!=std::pair<int,int>{expected,expected}){if(wrapErrors.size()<4000)wrapErrors+=" wrap case "+std::to_string(wrapCase)+(home?" Home":" End")+" got "+std::to_string(text_->selectionRange().first)+" expected "+std::to_string(expected);}}
  if(fixture.offset==0&&wrapErrors.empty()){
   std::vector<std::pair<int,int>> rows;for(const auto& other:textWrapBrowserCases)if(other.columns==fixture.columns&&std::u32string(other.text)==sample)rows.emplace_back(other.home,other.end);
   std::sort(rows.begin(),rows.end());rows.erase(std::unique(rows.begin(),rows.end()),rows.end());
   for(int row=0;row<int(rows.size());++row){const auto point=text_->bounds().origin()+gfx::Point(6*uiScale,(9+12*row)*uiScale);for(const auto type:{ui::kMouseDownMessage,ui::kMouseUpMessage}){ui::MouseMessage event(type,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,point);text_->onProcessMessage(&event);}at(rows[row].first,rows[row].first);key(ui::kKeyEnd,ui::kKeyShiftModifier);at(rows[row].first,rows[row].second);key(ui::kKeyHome,ui::kKeyNoneModifier);if(row+1<int(rows.size())){key(ui::kKeyDown,ui::kKeyNoneModifier);at(rows[row+1].first,rows[row+1].first);}}
  }
  check(text_->value()==sample&&!text_->undoLocal(),"Soft wrap navigation preserves text and local history");++wrapCase;
 }
 text_->setBounds(wrapBounds);if(!wrapErrors.empty())throw std::runtime_error(wrapErrors);
 // Browser textarea clamps scrolling to content, including after resize.
 auto scrollText=[&](const std::u32string& text){value_.text=textUtf16(text);value_.styleRuns.clear();text_->setValue(text);text_->setSelectionRange(0,0);};
 auto wheel=[&](int delta){ui::MouseMessage message(ui::kMouseWheelMessage,os::PointerType::Mouse,ui::kButtonNone,ui::kKeyNoneModifier,text_->bounds().origin(),gfx::Point(0,delta));check(text_->onProcessMessage(&message),"Textarea wheel is consumed");};
 auto textFrame=[&]{auto frame=os::instance()->makeRgbaSurface(text_->bounds().w,text_->bounds().h);frame->clear();ui::Graphics g(frame);ui::PaintEvent event(text_,&g);text_->onPaint(event);return frame;};
 auto sameFrame=[&](const os::SurfaceRef& left,const os::SurfaceRef& right){if(left->width()!=right->width()||left->height()!=right->height())return false;os::SurfaceLock a(left.get()),b(right.get());for(int y=0;y<left->height();++y)for(int x=0;x<left->width();++x)if(left->getPixel(x,y)!=right->getPixel(x,y))return false;return true;};
 for(const auto& text:std::vector<std::u32string>{U"",U"short"}){scrollText(text);const auto before=textFrame();wheel(std::numeric_limits<int>::max());check(sameFrame(before,textFrame()),"Short text cannot scroll into blank space");wheel(std::numeric_limits<int>::min());check(sameFrame(before,textFrame()),"Negative wheel remains at top without overflow");}
 std::u32string longText;for(int i=0;i<30;++i){if(i)longText+=U'\n';longText+=U"row";}
 scrollText(longText);const auto topFrame=textFrame();wheel(std::numeric_limits<int>::max());const auto bottomFrame=textFrame();check(!sameFrame(topFrame,bottomFrame),"Long text actually scrolls");wheel(std::numeric_limits<int>::max());check(sameFrame(bottomFrame,textFrame()),"Repeated wheel saturates at content bottom");wheel(std::numeric_limits<int>::min());check(sameFrame(topFrame,textFrame()),"Wheel returns exactly to content top");
 const auto scrollBounds=text_->bounds();auto expanded=scrollBounds;expanded.h=500*uiScale;
 auto clickTop=[&]{const auto point=text_->bounds().origin()+gfx::Point(6*uiScale,9*uiScale);for(const auto type:{ui::kMouseDownMessage,ui::kMouseUpMessage}){ui::MouseMessage event(type,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,point);text_->onProcessMessage(&event);}at(0,0);};
 wheel(std::numeric_limits<int>::max());text_->setBounds(expanded);clickTop();text_->setBounds(scrollBounds);
 wheel(std::numeric_limits<int>::max());text_->setBounds(expanded);textFrame();text_->setBounds(scrollBounds);check(sameFrame(topFrame,textFrame()),"Resize paint clamps stale scroll to new content range");clickTop();
 check(text_->value()==longText&&!text_->undoLocal(),"Scroll/resize does not edit text or local history");
 // Keep the user's real clipboard untouched: use the existing UI delegate seam.
 {
  auto& system=*ui::UISystem::instance();auto installed=system.clipboardDelegate();
  check(dynamic_cast<NativeTextClipboard*>(installed)!=nullptr,"Application installs the native text clipboard bridge");
  std::string clipboard;bool readable=true,writable=true,throwingRead=false,throwingWrite=false;int writes=0;
  NativeTextClipboard bridge(system,[&](const std::string& text){if(throwingWrite)throw std::runtime_error("Clipboard lock failure fixture");if(!writable)return false;clipboard=text;++writes;return true;},[&](std::string& text){if(throwingRead)throw std::runtime_error("Clipboard read failure fixture");if(!readable)return false;text=clipboard;return true;},[&]{if(throwingRead)throw std::runtime_error("Clipboard probe failure fixture");return readable;});
  int clipboardCase=0;
  for(const auto& fixture:textClipboardBrowserCases){
   check(bridge.trySetClipboardText(utf8Text(fixture.seed)),"Clipboard fixture seed");writes=0;
   const std::u32string before=fixture.before,after=fixture.after;scrollText(before);text_->setSelectionRange(fixture.anchor,fixture.caret);
   const auto mods=ui::KeyModifiers((fixture.ctrl?ui::kKeyCtrlModifier:0)|(fixture.shift?ui::kKeyShiftModifier:0));
   key(fixture.key,mods);
   if(text_->value()!=after||value_.text!=textUtf16(after)||text_->selectionRange()!=std::pair<int,int>{fixture.start,fixture.end}||clipboard!=utf8Text(fixture.clipboard))throw std::runtime_error("Browser clipboard mismatch at case "+std::to_string(clipboardCase));
   if(before==after){check(!text_->undoLocal(),"Clipboard no-op/copy must not create undo history");if(fixture.anchor==fixture.caret&&(fixture.key==ui::kKeyC||fixture.key==ui::kKeyX||fixture.key==ui::kKeyDel||(fixture.key==ui::kKeyInsert&&fixture.ctrl)))check(writes==0,"Empty selection leaves existing clipboard formats untouched");}
   else {check(text_->undoLocal()&&text_->value()==before,"Clipboard edit Undo restores previous content");at(std::min(fixture.anchor,fixture.caret),std::max(fixture.anchor,fixture.caret));check(!text_->undoLocal()&&text_->redoLocal()&&text_->value()==after,"Clipboard edit is one local transaction");at(fixture.start,fixture.end);}
   ++clipboardCase;
  }
  scrollText(U"ABCD");text_->setSelectionRange(1,3);const auto saved=clipboard;writable=false;
  key(ui::kKeyX,ui::kKeyCtrlModifier);key(ui::kKeyDel,ui::kKeyShiftModifier);check(text_->value()==U"ABCD"&&clipboard==saved&&!text_->undoLocal(),"Failed clipboard write never deletes selected text");at(1,3);
  writable=true;readable=false;key(ui::kKeyV,ui::kKeyCtrlModifier);key(ui::kKeyInsert,ui::kKeyShiftModifier);check(text_->value()==U"ABCD"&&!text_->undoLocal(),"Unreadable/nontext clipboard preserves text and history");at(1,3);readable=true;
  throwingWrite=true;key(ui::kKeyX,ui::kKeyCtrlModifier);check(text_->value()==U"ABCD"&&clipboard==saved&&!text_->undoLocal(),"Clipboard lock exception never deletes selected text");at(1,3);throwingWrite=false;
  throwingRead=true;key(ui::kKeyV,ui::kKeyCtrlModifier);check(text_->value()==U"ABCD"&&!text_->undoLocal()&&!bridge.hasClipboardText(),"Clipboard read/probe exception is contained");at(1,3);throwingRead=false;
  system.setClipboardDelegate(nullptr);key(ui::kKeyX,ui::kKeyCtrlModifier);key(ui::kKeyV,ui::kKeyCtrlModifier);check(text_->value()==U"ABCD"&&!text_->undoLocal(),"Absent delegate is a safe clipboard no-op");system.setClipboardDelegate(&bridge);
  // The same registration also serves existing single-line MIT UI Entry controls.
  {auto input=numbers_[0];const auto initial=input->text();input->requestFocus();input->selectAllText();ui::KeyMessage copy(ui::kKeyDownMessage,ui::kKeyC,ui::kKeyCtrlModifier,0,0);check(input->onProcessMessage(&copy)&&clipboard==initial,"Single-line Entry Copy uses the shared delegate");check(bridge.trySetClipboardText("12"),"Entry paste fixture");input->selectAllText();ui::KeyMessage paste(ui::kKeyDownMessage,ui::kKeyV,ui::kKeyCtrlModifier,0,0);check(input->onProcessMessage(&paste)&&input->text()=="12","Single-line Entry Paste uses the shared delegate");}
  {auto input=numbers_[0];const auto initial=input->text();const bool previousSync=syncing_,previousDeferred=input->deferredNumeric;input->deferredNumeric=false;syncing_=true;input->requestFocus();
   int changes=0;auto connection=input->Change.connect([&]{++changes;});int entryCase=0;
   auto entryKey=[&](ui::KeyScancode scan,ui::KeyModifiers mods){ui::KeyMessage message(ui::kKeyDownMessage,scan,mods,0,0);check(input->onProcessMessage(&message),"Single-line clipboard shortcut consumed");};
   for(const auto& fixture:entryClipboardBrowserCases){
    input->setReadOnly(fixture.readOnly);input->setText(utf8Text(fixture.before));input->selectText(fixture.anchor,fixture.caret);check(bridge.trySetClipboardText(utf8Text(fixture.seed)),"Single-line clipboard fixture seed");writes=0;changes=0;
    const auto modifiers=ui::KeyModifiers((fixture.ctrl?ui::kKeyCtrlModifier:0)|(fixture.shift?ui::kKeyShiftModifier:0));entryKey(fixture.key,modifiers);
    const auto range=input->selectedRange();const int from=range.isEmpty()?input->caretPos():range.from,to=range.isEmpty()?input->caretPos():range.to;
    if(input->text()!=utf8Text(fixture.after)||from!=fixture.start||to!=fixture.end||clipboard!=utf8Text(fixture.clipboard))throw std::runtime_error("Browser single-line clipboard mismatch at case "+std::to_string(entryCase)+" text="+input->text()+" range="+std::to_string(from)+","+std::to_string(to)+" clipboard="+clipboard);
    check(changes==(std::u32string(fixture.before)==fixture.after?0:1),"Single-line clipboard edit emits one Change, no-op emits none");
    if(fixture.anchor==fixture.caret&&(fixture.key==ui::kKeyC||fixture.key==ui::kKeyX||fixture.key==ui::kKeyDel||(fixture.key==ui::kKeyInsert&&fixture.ctrl)))check(writes==0,"Empty single-line selection preserves clipboard formats");
    ++entryCase;
   }
   input->setReadOnly(false);input->setText("ABCD");input->selectText(1,3);const auto saved=clipboard;changes=0;
   writable=false;entryKey(ui::kKeyX,ui::kKeyCtrlModifier);entryKey(ui::kKeyDel,ui::kKeyShiftModifier);writable=true;
   throwingWrite=true;entryKey(ui::kKeyX,ui::kKeyCtrlModifier);throwingWrite=false;
   readable=false;entryKey(ui::kKeyV,ui::kKeyCtrlModifier);entryKey(ui::kKeyInsert,ui::kKeyShiftModifier);readable=true;
   throwingRead=true;entryKey(ui::kKeyV,ui::kKeyCtrlModifier);throwingRead=false;
   system.setClipboardDelegate(nullptr);entryKey(ui::kKeyX,ui::kKeyCtrlModifier);entryKey(ui::kKeyV,ui::kKeyCtrlModifier);system.setClipboardDelegate(&bridge);
   check(input->text()=="ABCD"&&input->selectedRange().from==1&&input->selectedRange().to==3&&clipboard==saved&&changes==0,"Single-line clipboard failures preserve text, selection and notifications");
   // Compare local input history with the actual browser edit sequences.
   auto typeEntry=[&](const std::u32string& value){for(const auto cp:value){ui::KeyMessage message(ui::kKeyDownMessage,ui::kKeyNil,ui::kKeyNoneModifier,int(cp),0);check(input->onProcessMessage(&message),"Single-line typed input consumed");}};
   // Use a real bare Entry: the dialog synchronizes its numeric fields when
   // focus/selection changes, independently of the input's own callbacks.
   auto numericInput=input;input=new PixelEntry(font_,skin_);addChild(input);input->setBounds(numericInput->bounds());input->requestFocus();manager()->dispatchMessages();
   int historyScenario=-1,historyRows=0;
   for(const auto& fixture:entryHistoryBrowserCases){
    // Retain these observations as evidence, without adopting browser bugs in
    // read-only/external-value Undo.
    if(!fixture.compare)continue;
    if(historyScenario!=fixture.scenario){input->removeProperty(EntryEditHistory::propertyName);input->setReadOnly(false);input->setText(utf8Text(fixture.initial));input->selectText(fixture.anchor,fixture.caret);historyScenario=fixture.scenario;}
    const std::u32string action=fixture.action;const auto colon=action.find(U':');const auto kind=action.substr(0,colon),arg=colon==std::u32string::npos?U"":action.substr(colon+1);
    if(kind==U"type")typeEntry(arg);
    else if(kind==U"paste"){check(bridge.trySetClipboardText(utf8Text(arg)),"History paste seed");entryKey(ui::kKeyV,ui::kKeyCtrlModifier);}
    else if(kind==U"blur"){cancel_->requestFocus();manager()->dispatchMessages();check(!input->hasFocus()&&!input->hasCapture(),"Input focus leaves and cancels pointer capture");}
    else if(kind==U"focus"){input->requestFocus();manager()->dispatchMessages();check(input->hasFocus(),"Input regains real focus");}
    else if(kind==U"click"||kind==U"shiftclick"||kind==U"drag"||kind==U"shiftdrag"||kind==U"double"||kind==U"worddrag"||kind==U"press"||kind==U"move"||kind==U"release"){
     const auto comma=arg.find(U',');const double from=std::stod(utf8Text(arg.substr(0,comma))),to=comma==std::u32string::npos?from:std::stod(utf8Text(arg.substr(comma+1)));
     const auto value=unicodeText(input->text());const auto textBounds=input->getEntryTextBounds();const auto modifiers=kind==U"shiftclick"||kind==U"shiftdrag"?ui::kKeyShiftModifier:ui::kKeyNoneModifier;
     auto mouse=[&](ui::MessageType type,double index){const int whole=int(index);const auto point=input->bounds().origin()+gfx::Point(textBounds.x+int((font_.measure(value.substr(0,whole))+(index-whole)*font_.measure(value.substr(whole,1)))*uiScale),textBounds.y+textBounds.h/2);ui::MouseMessage message(type,os::PointerType::Mouse,ui::kButtonLeft,modifiers,point);const bool captured=input->hasCapture();const bool handled=input->onProcessMessage(&message);if(type!=ui::kMouseMoveMessage||captured)check(handled,"Single-line mouse selection consumed");};
     if(kind==U"press")mouse(ui::kMouseDownMessage,from);
     else if(kind==U"move")mouse(ui::kMouseMoveMessage,from);
     else if(kind==U"release")mouse(ui::kMouseUpMessage,from);
     else {mouse(ui::kMouseDownMessage,from);if(kind==U"double"||kind==U"worddrag"){mouse(ui::kMouseUpMessage,from);mouse(ui::kMouseDownMessage,from);mouse(ui::kDoubleClickMessage,from);}if(comma!=std::u32string::npos)mouse(ui::kMouseMoveMessage,to);mouse(ui::kMouseUpMessage,to);}
     if(kind==U"press")check(input->hasCapture(),"Pointer down captures selection");else if(kind!=U"move")check(!input->hasCapture(),"Single-line mouse selection releases capture");
    }
    else if(kind==U"readonly")input->setReadOnly(arg==U"true");
    else if(kind==U"set")input->setText(utf8Text(arg));
    else if(kind==U"select"){const auto comma=arg.find(U',');input->selectText(std::stoi(utf8Text(arg.substr(0,comma))),std::stoi(utf8Text(arg.substr(comma+1))));}
    else if(kind==U"key"){
     const auto split=arg.rfind(U'+');const auto name=split==std::u32string::npos?arg:arg.substr(split+1);ui::KeyScancode scan=ui::kKeyNil;
     if(name==U"z")scan=ui::kKeyZ;else if(name==U"y")scan=ui::kKeyY;else if(name==U"x")scan=ui::kKeyX;else if(name==U"c")scan=ui::kKeyC;else if(name==U"a")scan=ui::kKeyA;else if(name==U"ArrowLeft")scan=ui::kKeyLeft;else if(name==U"ArrowRight")scan=ui::kKeyRight;else if(name==U"ArrowUp")scan=ui::kKeyUp;else if(name==U"ArrowDown")scan=ui::kKeyDown;else if(name==U"PageUp")scan=ui::kKeyPageUp;else if(name==U"PageDown")scan=ui::kKeyPageDown;else if(name==U"Home")scan=ui::kKeyHome;else if(name==U"End")scan=ui::kKeyEnd;else if(name==U"Backspace")scan=ui::kKeyBackspace;else if(name==U"Delete")scan=ui::kKeyDel;
     check(scan!=ui::kKeyNil,"Known browser history key");const auto mods=ui::KeyModifiers((arg.find(U"Control+")!=std::u32string::npos?ui::kKeyCtrlModifier:0)|(arg.find(U"Shift+")!=std::u32string::npos?ui::kKeyShiftModifier:0)|(arg.find(U"Alt+")!=std::u32string::npos?ui::kKeyAltModifier:0));entryKey(scan,mods);
    }else check(false,"Known browser history action");
    const auto range=input->selectedRange();const int a=range.isEmpty()?input->caretPos():range.from,b=range.isEmpty()?input->caretPos():range.to;auto history=EntryEditHistory::get(*input);
    if(input->text()!=utf8Text(fixture.text)||a!=fixture.start||b!=fixture.end||input->caretPos()!=(fixture.backward?fixture.start:fixture.end)||!history->undo.empty()!=fixture.undo||!history->redo.empty()!=fixture.redo)throw std::runtime_error("Browser input history mismatch scenario "+std::to_string(fixture.scenario)+" action "+utf8Text(action)+" text="+input->text()+" range="+std::to_string(a)+","+std::to_string(b));
    ++historyRows;
   }
   check(historyRows==3629,"All normative browser input history/navigation observations checked");
   // Browser resize clamps an obsolete horizontal offset when all text fits.
   // Do not send another key/mouse/focus message before checking: the bug was
   // precisely the need for that extra event after a window expansion.
   const auto resizeBounds=input->bounds();int resizedScrolled=0,resizeRows=0;
   for(const auto& fixture:entryResizeBrowserCases){
    for(const auto& unit:std::vector<std::u32string>{U"",U"px"}){
     input->setReadOnly(false);input->suffix=unit;input->removeProperty(EntryEditHistory::propertyName);
     auto narrow=resizeBounds;narrow.w=45*uiScale;input->setBounds(narrow);
     input->setText(utf8Text(std::u32string(fixture.text)+U"X"));input->setCaretToEnd();entryKey(ui::kKeyBackspace,ui::kKeyNoneModifier);
     check(input->text()==utf8Text(fixture.text),"Resize history seed");
     input->selectText(fixture.anchor,fixture.caret);input->setReadOnly(fixture.readOnly);
     int narrowScroll=0;input->getEntryThemeInfo(&narrowScroll,nullptr,nullptr,nullptr);if(narrowScroll)++resizedScrolled;
     auto history=EntryEditHistory::get(*input);const auto before=EntryEditHistory::state(*input);const auto undoSize=history->undo.size(),redoSize=history->redo.size();const int group=history->group;
     int resizeChanges=0;auto resizedConnection=input->Change.connect([&]{++resizeChanges;});
     auto wide=narrow;wide.w=std::max(2000,input->currentContentWidth())*uiScale;input->setBounds(wide);
     const auto after=EntryEditHistory::state(*input);
     check(after.text==before.text&&after.anchor==before.anchor&&after.caret==before.caret&&after.scroll==fixture.wideScroll,"Resize immediately reveals complete text without changing selection");
     check(after.caret==(fixture.backward?fixture.start:fixture.end),"Resize retains browser selection direction");
     check(resizeChanges==0&&history->undo.size()==undoSize&&history->redo.size()==redoSize&&history->group==group,"Resize emits no content change or edit history");
     // Repeat to cover several window expansions, rather than a one-time reset.
     input->setBounds(narrow);input->selectText(fixture.anchor,fixture.caret);input->setBounds(wide);
     int repeatScroll=-1;input->getEntryThemeInfo(&repeatScroll,nullptr,nullptr,nullptr);check(repeatScroll==0,"Repeated expansion clears stale scroll");
     resizedConnection.disconnect();++resizeRows;
    }
   }
   check(resizeRows==48&&resizedScrolled>0,"All24 browser resize cases checked with and without unit; real scroll exercised");
   input->setReadOnly(false);input->suffix.clear();input->setBounds(resizeBounds);
   // Exercise the inherited MIT scan directly: PixelEntry's painted hit
   // correction must not hide a dependency coordinate error in edge scrolling.
   class EntryGeometryProbe final:public PixelEntry {
   public:
    using PixelEntry::PixelEntry;
    bool inheritedMessage(ui::Message* message){return ui::Entry::onProcessMessage(message);}
    gfx::Rect character(int index) const{return getCharBoxBounds(index);}
   };
   auto geometry=new EntryGeometryProbe(font_,skin_);addChild(geometry);geometry->requestFocus();manager()->dispatchMessages();
   const std::string geometryText="abcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyz";
   int geometryRows=0;
   for(const int factor:{1,2})for(const int width:{50,90}){
    geometry->setScale(gfx::PointF(factor,factor));auto geometryBounds=resizeBounds;geometryBounds.w=width*factor;geometry->setBounds(geometryBounds);geometry->setText(geometryText);
    auto geometryMouse=[&](ui::MessageType type,gfx::Point point){ui::MouseMessage event(type,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,point);check(geometry->inheritedMessage(&event),"Inherited Entry mouse message consumed");};
    for(const int offset:{0,1,2}){
     geometry->selectText(geometry->lastCaretPos(),geometry->lastCaretPos());int start=0;geometry->getEntryThemeInfo(&start,nullptr,nullptr,nullptr);check(start>0,"Geometry probe exercises a scrolled field");
     const int target=start+offset;const auto first=geometry->character(start),box=geometry->character(target);const auto textBounds=geometry->getEntryTextBounds();
     const auto point=geometry->bounds().origin()+gfx::Point(textBounds.x+int((box.x-first.x+box.w*0.25)*factor),textBounds.y+textBounds.h/2);
     auto visibleBounds=textBounds;visibleBounds.offset(geometry->bounds().origin());check(visibleBounds.contains(point),"Probe point is inside visible text");
     geometryMouse(ui::kMouseDownMessage,point);check(geometry->caretPos()==target,"Scrolled glyph hit uses scaled position, scroll and width");geometryMouse(ui::kMouseUpMessage,point);check(!geometry->hasCapture(),"Geometry probe releases capture");++geometryRows;
    }
    // Edge drag must continue toward the requested side and reach both ends.
    geometry->selectText(0,0);const auto area=geometry->getEntryTextBounds().offset(geometry->bounds().origin());
    geometryMouse(ui::kMouseDownMessage,{area.x+1,area.y+area.h/2});
    const auto right=gfx::Point(area.x2()+10*factor,area.y+area.h/2),left=gfx::Point(area.x-10*factor,area.y+area.h/2);
    int previous=geometry->caretPos();for(int step=0;step<=geometry->lastCaretPos();++step){geometryMouse(ui::kMouseMoveMessage,right);check(geometry->caretPos()>=previous,"Right edge drag never moves backward");previous=geometry->caretPos();}
    check(geometry->caretPos()==geometry->lastCaretPos(),"Right edge drag reaches text end");
    for(int step=0;step<=geometry->lastCaretPos();++step){geometryMouse(ui::kMouseMoveMessage,left);check(geometry->caretPos()<=previous,"Left edge drag never moves forward");previous=geometry->caretPos();}
    check(geometry->caretPos()==0&&geometry->text()==geometryText,"Left edge drag reaches start without changing content");geometryMouse(ui::kMouseUpMessage,left);
   }
   check(geometryRows==12,"Scrolled inherited mouse geometry checked at1x and2x in two widths");
   int edgeCases=0;geometry->setScale(gfx::PointF(uiScale,uiScale));
   for(const auto& fixture:entryEdgeDragBrowserCases){
    auto edgeBounds=resizeBounds;edgeBounds.w=fixture.width;geometry->setBounds(edgeBounds);geometry->setText(utf8Text(fixture.text));geometry->selectText(0,0);
    const auto area=geometry->getEntryTextBounds().offset(geometry->bounds().origin());
    auto edgeMouse=[&](ui::MessageType type,int x){ui::MouseMessage event(type,os::PointerType::Mouse,ui::kButtonLeft,ui::kKeyNoneModifier,{x,area.y+area.h/2});check(geometry->onProcessMessage(&event),"PixelEntry edge selection consumed");};
    edgeMouse(ui::kMouseDownMessage,area.x+1);
    for(int step=0;step<=geometry->lastCaretPos();++step)edgeMouse(ui::kMouseMoveMessage,area.x2()+30);
    auto range=geometry->selectedRange();check(range.from==fixture.rightStart&&range.to==fixture.rightEnd,"Right edge drag matches browser endpoint");
    for(int step=0;step<=geometry->lastCaretPos();++step)edgeMouse(ui::kMouseMoveMessage,area.x-30);
    range=geometry->selectedRange();check((range.isEmpty()?geometry->caretPos():range.from)==fixture.leftStart&&(range.isEmpty()?geometry->caretPos():range.to)==fixture.leftEnd,"Reverse edge drag matches browser endpoint");
    edgeMouse(ui::kMouseUpMessage,area.x-30);check(!geometry->hasCapture()&&geometry->text()==utf8Text(fixture.text),"Edge selection releases capture without editing content");++edgeCases;
   }
   check(edgeCases==4,"All browser edge endpoint cases checked");delete geometry;input->requestFocus();manager()->dispatchMessages();
   input->setText("ABCD");input->selectText(1,3);int interruptedRightBlur=0;input->blur=[&]{++interruptedRightBlur;};
   {const auto rc=input->getEntryTextBounds();const auto point=input->bounds().origin()+gfx::Point(rc.x,rc.y+rc.h/2);ui::MouseMessage message(ui::kMouseDownMessage,os::PointerType::Mouse,ui::kButtonRight,ui::kKeyNoneModifier,point);check(input->onProcessMessage(&message)&&input->hasCapture(),"Right selection begins capture");}
   cancel_->requestFocus();manager()->dispatchMessages();check(!input->hasCapture()&&!input->hasFocus()&&interruptedRightBlur==1,"Interrupted right selection releases capture and follows real form blur, not popup refocus");input->blur={};
   auto historyInput=input;input=numericInput;input->requestFocus();delete historyInput;
   input->removeProperty(EntryEditHistory::propertyName);input->setText("");input->selectText(0,0);typeEntry(U"a");input->setReadOnly(true);const auto beforeReadOnly=EntryEditHistory::get(*input);entryKey(ui::kKeyZ,ui::kKeyCtrlModifier);check(input->text()=="a"&&beforeReadOnly->undo.size()==1&&beforeReadOnly->redo.empty(),"Read-only Undo is a safe no-op, not browser stale-operation corruption");input->setReadOnly(false);entryKey(ui::kKeyZ,ui::kKeyCtrlModifier);entryKey(ui::kKeyY,ui::kKeyCtrlModifier);check(input->text()=="a","Read-only history cannot duplicate content on Redo");
   input->setText("external");entryKey(ui::kKeyZ,ui::kKeyCtrlModifier);check(input->text()=="external"&&EntryEditHistory::get(*input)->undo.empty()&&EntryEditHistory::get(*input)->redo.empty(),"External value replacement cannot replay stale input history");
   input->setText("");input->selectText(0,0);typeEntry(U"a");input->setText("other");input->setText("a");entryKey(ui::kKeyZ,ui::kKeyCtrlModifier);check(input->text()=="a"&&EntryEditHistory::get(*input)->undo.empty(),"Intermediate external replacement clears stale history even when original text returns");
   const bool oldDeferred=input->deferredNumeric;input->deferredNumeric=true;input->removeProperty(EntryEditHistory::propertyName);input->setText("");input->selectText(0,0);changes=0;typeEntry(U"2");entryKey(ui::kKeyZ,ui::kKeyCtrlModifier);check(input->text().empty()&&changes==0,"Deferred numeric history does not commit a document change");input->deferredNumeric=oldDeferred;
   // Actual input menus run in the existing MIT popup loop, with an injected
   // clipboard and form callbacks to detect premature focus-driven commits.
   int menuBlurs=0,menuFocus=0;auto oldBlur=input->blur,oldFocus=input->focus;
   input->blur=[&]{++menuBlurs;};input->focus=[&]{++menuFocus;};manager()->dispatchMessages();menuBlurs=menuFocus=0;
   auto entryContext=[&](const std::function<void()>& open,const std::function<void(PixelMenu&)>& verify){
    bool opened=false;std::string failure;ui::Timer timer(20,input);
    timer.Tick.connect([&]{timer.stop();auto top=manager()->getTopWindow();PixelMenu* menu=nullptr;std::function<void(ui::Widget*)> find=[&](ui::Widget* widget){if(auto candidate=dynamic_cast<PixelMenu*>(widget))menu=candidate;else for(auto child:widget->children())find(child);};if(top)find(top);
     try{check(menu!=nullptr,"Single-line context menu is shown");opened=true;check(menu->children().size()==9&&dynamic_cast<PixelMenuSeparator*>(menu->children()[2])&&dynamic_cast<PixelMenuSeparator*>(menu->children()[7]),"Single-line menu uses shared rows and separator");check(!input->hasCapture(),"Single-line menu releases pointer capture");verify(*menu);auto popup=menu->window();ui::KeyMessage escape(ui::kKeyDownMessage,ui::kKeyEsc,ui::kKeyNoneModifier,0,0);escape.setRecipient(manager()->getFocus());manager()->sendMessage(&escape);check(!popup->isVisible()&&isVisible(),"Single-line menu Escape preserves parent dialog");}catch(const std::exception& error){failure=error.what();}
     if(menu){if(auto popup=menu->window())popup->closeWindow(nullptr);}else if(top&&top!=this)top->closeWindow(nullptr);
    });timer.start();open();timer.stop();manager()->dispatchMessages();if(!failure.empty())throw std::runtime_error(failure);check(opened&&input->hasFocus(),"Single-line menu restores input focus");check(menuBlurs==0&&menuFocus==0,"Input menu does not trigger form blur commit or focus flyout");
   };
   int entryContextCase=0;
   for(const auto& fixture:entryContextBrowserCases){
    input->setText(utf8Text(fixture.text));input->selectText(fixture.anchor,fixture.caret);const auto savedClipboard=clipboard;changes=0;
    const std::u32string sample=fixture.text;const auto rc=input->getEntryTextBounds();const int x=font_.measure(sample.substr(0,fixture.index))+std::max(1,font_.measure(sample.substr(fixture.index,1))*fixture.percent/100);const auto point=input->bounds().origin()+gfx::Point(rc.x+x*uiScale,rc.y+5*uiScale);
    auto mouse=[&](ui::MessageType type){ui::MouseMessage message(type,os::PointerType::Mouse,ui::kButtonRight,ui::kKeyNoneModifier,point);check(input->onProcessMessage(&message),"Single-line right click consumed");};
    auto matches=[&](int a,int b){const auto range=input->selectedRange();return (range.isEmpty()?input->caretPos():range.from)==a&&(range.isEmpty()?input->caretPos():range.to)==b;};
    if(fixture.key==ui::kKeyNil){mouse(ui::kMouseDownMessage);if(!matches(fixture.downStart,fixture.downEnd))throw std::runtime_error("Single-line browser right-down mismatch "+std::to_string(entryContextCase));}
    entryContext([&]{if(fixture.key==ui::kKeyNil)mouse(ui::kMouseUpMessage);else entryKey(fixture.key,fixture.shift?ui::kKeyShiftModifier:ui::kKeyNoneModifier);},[&](PixelMenu& menu){const bool selected=fixture.upStart!=fixture.upEnd;for(const int index:{3,4,6})check(menu.children()[index]->isEnabled()==selected,"Single-line menu selection availability");});
    check(matches(fixture.upStart,fixture.upEnd)&&input->caretPos()==(fixture.backward?fixture.upStart:fixture.upEnd),"Single-line menu cancellation preserves browser range and direction");check(input->text()==utf8Text(sample)&&clipboard==savedClipboard&&changes==0,"Single-line menu cancellation is not an edit");++entryContextCase;
   }
   auto entryMenuAction=[&](int index,const std::function<void()>& before={}){entryContext([&]{entryKey(ui::kKeyF10,ui::kKeyShiftModifier);},[&](PixelMenu& menu){auto row=dynamic_cast<PixelMenuItem*>(menu.children()[index]);check(row&&row->isEnabled(),"Single-line menu action enabled");if(before)before();row->Click();});};
   input->removeProperty(EntryEditHistory::propertyName);input->setText("ABCD");input->selectText(3,1);typeEntry(U"xy");changes=0;
   entryMenuAction(0);check(input->text()=="ABCD"&&input->selectedRange().from==1&&input->selectedRange().to==3&&input->caretPos()==1&&changes==1,"Menu Undo restores text and backward selection once");changes=0;entryMenuAction(1);check(input->text()=="AxyD"&&input->caretPos()==3&&changes==1,"Menu Redo shares input local history once");
   for(const int index:{3,4,5,6,8}){
    input->setText("ABCD");input->selectText(1,3);check(bridge.trySetClipboardText(utf8Text(U"\u4e00\n\u4e8c")),"Single-line menu paste seed");changes=0;entryMenuAction(index);
    const auto expected=index==3||index==6?"AD":index==5?utf8Text(U"A\u4e00 \u4e8cD"):"ABCD";check(input->text()==expected&&changes==((index==3||index==5||index==6)?1:0),"Single-line menu shares keyboard edit and notification semantics");
    if(index==3||index==4)check(clipboard=="BC","Single-line menu exports selected text");
    if(index==8)check(input->selectedRange().from==0&&input->selectedRange().to==4,"Single-line menu Select All");
   }
   input->setText("ABCD");input->selectText(1,3);const auto failureClipboard=clipboard;changes=0;
   writable=false;entryMenuAction(3);writable=true;throwingWrite=true;entryMenuAction(3);throwingWrite=false;
   entryMenuAction(5,[&]{readable=false;});readable=true;entryMenuAction(5,[&]{throwingRead=true;});throwingRead=false;
   check(input->text()=="ABCD"&&input->selectedRange().from==1&&input->selectedRange().to==3&&changes==0&&clipboard==failureClipboard,"Single-line menu clipboard failures preserve draft and range");
   input->setReadOnly(true);entryContext([&]{entryKey(ui::kKeyMenu,ui::kKeyNoneModifier);},[&](PixelMenu& menu){for(const int index:{0,1,3,5,6})check(!menu.children()[index]->isEnabled(),"Read-only context disables editing");check(menu.children()[4]->isEnabled()&&menu.children()[8]->isEnabled(),"Read-only context permits Copy and Select All");});input->setReadOnly(false);
   input->setText("");readable=false;entryContext([&]{entryKey(ui::kKeyMenu,ui::kKeyNoneModifier);},[&](PixelMenu& menu){for(const int index:{3,4,5,6,8})check(!menu.children()[index]->isEnabled(),"Empty single-line and absent text clipboard disable actions");});readable=true;
   input->blur=std::move(oldBlur);input->focus=std::move(oldFocus);
   connection.disconnect();input->setText(initial);input->deferredNumeric=previousDeferred;syncing_=previousSync;
  }
  text_->requestFocus();
  auto context=[&](const std::function<void()>& open,const std::function<void(PixelMenu&)>& verify){
   bool opened=false;std::string failure;ui::Timer timer(20,text_);
   timer.Tick.connect([&]{timer.stop();auto top=manager()->getTopWindow();PixelMenu* menu=nullptr;std::function<void(ui::Widget*)> find=[&](ui::Widget* widget){if(auto candidate=dynamic_cast<PixelMenu*>(widget))menu=candidate;else for(auto child:widget->children())find(child);};if(top)find(top);
    try{check(menu!=nullptr,"Textarea context menu is shown");opened=true;check(menu->children().size()==9&&dynamic_cast<PixelMenuSeparator*>(menu->children()[2])&&dynamic_cast<PixelMenuSeparator*>(menu->children()[7]),"Text context menu uses shared pixel rows and separators");check(!text_->hasCapture(),"Context menu releases the text gesture capture");verify(*menu);auto popup=menu->window();ui::KeyMessage escape(ui::kKeyDownMessage,ui::kKeyEsc,ui::kKeyNoneModifier,0,0);escape.setRecipient(manager()->getFocus());manager()->sendMessage(&escape);check(!popup->isVisible()&&isVisible(),"Escape closes text menu without closing the text dialog");}catch(const std::exception& error){failure=error.what();}
    if(menu){if(auto popup=menu->window())popup->closeWindow(nullptr);}else if(top&&top!=this)top->closeWindow(nullptr);
   });timer.start();open();timer.stop();if(!failure.empty())throw std::runtime_error(failure);check(opened,"Text context popup was not opened");
  };
  int contextCase=0;
  for(const auto& fixture:textContextBrowserCases){
   scrollText(fixture.text);text_->setSelectionRange(fixture.anchor,fixture.caret);const auto originalClipboard=clipboard;
   const std::u32string sample=fixture.text;const int x=font_.measure(sample.substr(0,fixture.index))+std::max(1,font_.measure(sample.substr(fixture.index,1))*fixture.percent/100);const auto point=text_->bounds().origin()+gfx::Point((6+x)*uiScale,9*uiScale);
   auto mouse=[&](ui::MessageType type){ui::MouseMessage message(type,os::PointerType::Mouse,ui::kButtonRight,ui::kKeyNoneModifier,point);check(text_->onProcessMessage(&message),"Textarea right input consumed");};
   if(fixture.key==ui::kKeyNil){mouse(ui::kMouseDownMessage);if(text_->selectionRange()!=std::pair<int,int>{fixture.downStart,fixture.downEnd})throw std::runtime_error("Browser right-down mismatch "+std::to_string(contextCase));}
   context([&]{if(fixture.key==ui::kKeyNil)mouse(ui::kMouseUpMessage);else key(fixture.key,fixture.shift?ui::kKeyShiftModifier:ui::kKeyNoneModifier);},[&](PixelMenu& menu){const bool selected=fixture.upStart!=fixture.upEnd;for(const int index:{3,4,6})check(menu.children()[index]->isEnabled()==selected,"Context selection actions reflect right-click range");check(!menu.children()[0]->isEnabled()&&!menu.children()[1]->isEnabled(),"Context history actions disabled without local history");});
   if(text_->selectionRange()!=std::pair<int,int>{fixture.upStart,fixture.upEnd})throw std::runtime_error("Browser context cancellation mismatch "+std::to_string(contextCase));
   check(text_->value()==sample&&clipboard==originalClipboard&&!text_->undoLocal(),"Context cancellation preserves text clipboard and local history");++contextCase;
  }
  auto menuAction=[&](int index){context([&]{key(ui::kKeyF10,ui::kKeyShiftModifier);},[&](PixelMenu& menu){auto item=dynamic_cast<PixelMenuItem*>(menu.children()[index]);check(item&&item->isEnabled(),"Requested text menu action enabled");item->Click();});};
  scrollText(U"ABCD");text_->setSelectionRange(1,3);key(ui::kKeyDel,ui::kKeyNoneModifier);menuAction(0);check(text_->value()==U"ABCD","Context Undo restores content");at(1,3);menuAction(1);check(text_->value()==U"AD","Context Redo repeats content edit");
  for(const int index:{3,4,5,6,8}){scrollText(U"ABCD");text_->setSelectionRange(1,3);check(bridge.trySetClipboardText(utf8Text(U"\u6587")),"Context paste fixture");menuAction(index);const auto expected=index==3||index==6?U"AD":index==5?U"A\u6587D":U"ABCD";check(text_->value()==expected&&value_.text==textUtf16(expected),"Context edit shares text/style reconciliation");if(index==3||index==4)check(clipboard=="BC","Context clipboard exports selected text");if(index==8)at(0,4);if(index==3||index==5||index==6){check(text_->undoLocal()&&text_->value()==U"ABCD"&&!text_->undoLocal(),"Context editing is one local transaction");at(1,3);}else check(!text_->undoLocal(),"Context copy/select all adds no local history");}
  scrollText(U"");readable=false;context([&]{key(ui::kKeyMenu,ui::kKeyNoneModifier);},[&](PixelMenu& menu){for(const int index:{0,1,3,4,5,6,8})check(!menu.children()[index]->isEnabled(),"Empty text/unavailable clipboard disables inapplicable context actions");});readable=true;
 }
 // A whole confirmed composition is one local transaction, including selection
 // replacement and supplementary characters; separate commits stay separate.
 {
  scrollText(U"AB");text_->requestFocus();text_->setSelectionRange(0,2);
  ImeResultMessage first(U"你好\U00020000");text_->onProcessMessage(&first);
  check(text_->value()==U"你好\U00020000"&&value_.text==textUtf16(text_->value()),"Whole IME result reaches text/style model");
  ImeResultMessage second(U"世界");text_->onProcessMessage(&second);
  check(text_->undoLocal()&&text_->value()==U"你好\U00020000","Separate IME commit owns one Undo");
  check(text_->undoLocal()&&text_->value()==U"AB"&&!text_->undoLocal(),"Whole multi-character IME replacement owns one Undo");
  check(text_->redoLocal()&&text_->value()==U"你好\U00020000"&&text_->redoLocal()&&text_->value()==U"你好\U00020000世界","IME Redo restores whole commits");
  auto input=std::make_unique<PixelEntry>(font_,skin_);addChild(input.get());input->setBounds(text_->bounds());input->setText("original");input->requestFocus();input->selectAllText();
  input->onProcessMessage(&first);input->onProcessMessage(&second);
  auto history=EntryEditHistory::get(*input);
  check(input->text()==utf8Text(U"你好\U00020000世界")&&history->undo.size()==2,"Single-line IME commit batching");
  check(history->restore(*input,false,[]{})&&input->text()==utf8Text(U"你好\U00020000"),"Single-line separate IME Undo");
  check(history->restore(*input,false,[]{})&&input->text()=="original","Single-line replacement IME Undo");
  check(history->restore(*input,true,[]{})&&input->text()==utf8Text(U"你好\U00020000"),"Single-line whole IME Redo");
  input.reset();text_->requestFocus();
  check(imeResultCodepoints(L"你好\U00020000")==U"你好\U00020000","Whole IMM result UTF16 decoding");
 }
 // Exercise the existing Windows IME backend, retaining unrelated queued events.
 {
  auto window=text_->display()->nativeWindow();const auto hwnd=static_cast<HWND>(window->nativeHandle());
  struct ImeProbe {HWND hwnd;HIMC context,previous;explicit ImeProbe(HWND w):hwnd(w),context(ImmCreateContext()),previous(nullptr){if(!context)throw std::runtime_error("Cannot create IME test context");previous=ImmAssociateContext(hwnd,context);}~ImeProbe(){ImmAssociateContext(hwnd,previous);ImmDestroyContext(context);}} probe(hwnd);
  struct SavedEvents {std::vector<os::Event> events;~SavedEvents(){for(const auto& event:events)os::EventQueue::instance()->queueEvent(event);}} pending;
  auto focus=[&](bool enter){ui::Message event(enter?ui::kFocusEnterMessage:ui::kFocusLeaveMessage);text_->onProcessMessage(&event);check(os::IMEManagerWin::instance()->textInput()==enter,"Textarea toggles native text input with focus");};
  scrollText(U"AB\nCD");focus(false);focus(true);
  auto candidate=[&](gfx::Point caret){textFrame();SendMessageW(hwnd,WM_IME_STARTCOMPOSITION,0,0);COMPOSITIONFORM form{};check(ImmGetCompositionWindow(probe.context,&form)!=FALSE,"IME composition position is available");const auto screen=window->pointToScreen(text_->bounds().origin()+caret);POINT origin{};check(ClientToScreen(hwnd,&origin)!=FALSE,"IME window screen origin");check(form.dwStyle==CFS_POINT&&form.ptCurrentPos.x==screen.x-origin.x&&form.ptCurrentPos.y==screen.y-origin.y,"IME position follows the rendered caret in screen coordinates");};
  candidate({6*uiScale,14*uiScale});key(ui::kKeyEnd,ui::kKeyNoneModifier);candidate({(6+font_.measure(U"AB"))*uiScale,14*uiScale});key(ui::kKeyDown,ui::kKeyNoneModifier);candidate({(6+font_.measure(U"CD"))*uiScale,26*uiScale});
  scrollText(U"A\u4e2dB");text_->setSelectionRange(1,2);
  auto commit=[&](char32_t code){if(code>0xffff){SendMessageW(hwnd,WM_IME_CHAR,0xd800+((code-0x10000)>>10),0);SendMessageW(hwnd,WM_IME_CHAR,0xdc00+((code-0x10000)&1023),0);}else SendMessageW(hwnd,WM_IME_CHAR,code,0);bool delivered=false;for(int n=0;n<256&&!delivered;++n){os::Event event;os::EventQueue::instance()->getEvent(event,0.0);if(event.type()==os::Event::KeyDown&&event.scancode()==os::kKeyNil){if(event.unicodeChar()!=code)throw std::runtime_error("Windows IME scalar expected "+std::to_string(code)+" got "+std::to_string(event.unicodeChar()));ui::KeyMessage message(ui::kKeyDownMessage,event.scancode(),event.modifiers(),event.unicodeChar(),event.repeat());check(text_->onProcessMessage(&message),"Committed IME text consumed");delivered=true;}else if(event.type()!=os::Event::None)pending.events.push_back(event);}check(delivered,"Windows IME emits committed text event");};
  commit(U'\u6587');check(text_->value()==U"A\u6587B"&&value_.text==u"A\u6587B","Chinese commit replaces selected text through normal style reconciliation");
  commit(U'\U0001f600');commit(U'\U00020000');check(text_->value()==U"A\u6587\U0001f600\U00020000B"&&value_.text==u"A\u6587\U0001f600\U00020000B","Supplementary IME commits preserve UTF32 text and UTF16 metadata");
  key(ui::kKeyZ,ui::kKeyCtrlModifier);check(text_->value()==U"A\u6587B","Local undo removes supplementary insertion without document undo");key(ui::kKeyZ,ui::kKeyCtrlModifier);check(text_->value()==U"A\u4e2dB","Local undo restores text before IME replacement");at(1,2);key(ui::kKeyY,ui::kKeyCtrlModifier);key(ui::kKeyY,ui::kKeyCtrlModifier);check(text_->value()==U"A\u6587\U0001f600\U00020000B","IME insertion redo");
  focus(false);focus(true);
 }
 fonts_.recordSize(originalLastSize);value_=original;live=originalLive;text_->setValue(textUtf32(value_.text));text_->setSelectionRange(0,0);update();
 }
 os::SurfaceRef smokeFrame(){auto surface=os::instance()->makeRgbaSurface(bounds().w,bounds().h);surface->clear();{ui::Graphics g(surface);{UiPaintScale scale(g);skin_.drawDialogBackground(g,uiLogical(clientBounds()));}ui::PaintEvent ev(this,&g);paintDialogContents(ev);}auto paint=[&](ui::Widget* child){if(!child||!child->isVisible())return;ui::Graphics g(nullptr,surface,child->bounds().x-bounds().x,child->bounds().y-bounds().y);ui::PaintEvent ev(child,&g);if(auto control=dynamic_cast<PixelEntry*>(child))control->onPaint(ev);else if(auto control=dynamic_cast<PixelTextArea*>(child))control->onPaint(ev);else if(child==resizeGrip_)resizeGrip_->onPaint(ev);else if(auto control=dynamic_cast<PixelButton*>(child))control->onPaint(ev);};paint(text_);for(ui::Widget* child:std::array<ui::Widget*,9>{family_,align_,layout_,spacing_,render_,color_,ok_,cancel_,close_})paint(child);for(auto entry:numbers_)paint(entry);paint(resizeGrip_);paint(live_);paint(system_);return surface;}
 void smokeClearAndRestore(const std::function<void(bool)>& verify){
  const auto original=value_.text;auto send=[&](ui::KeyScancode code,ui::KeyModifiers mods){ui::KeyMessage event(ui::kKeyDownMessage,code,mods,0,0);if(!text_->onProcessMessage(&event))throw std::runtime_error("Text empty draft input was not consumed");};
  send(ui::kKeyA,ui::kKeyCtrlModifier);send(ui::kKeyBackspace,ui::kKeyNoneModifier);if(!value_.text.empty()||ok_->isEnabled()||(createLayer_&&createLayer_->isEnabled()))throw std::runtime_error("Text deletion must disable confirmation");verify(true);ok_->Click();if(accepted_)throw std::runtime_error("Empty text cannot be confirmed");
  send(ui::kKeyZ,ui::kKeyCtrlModifier);if(value_.text!=original||!(editing_?ok_:createLayer_)->isEnabled())throw std::runtime_error("Text local Undo must restore content and confirmation");verify(false);
  send(ui::kKeyY,ui::kKeyCtrlModifier);verify(true);send(ui::kKeyZ,ui::kKeyCtrlModifier);verify(false);
 }
 void smokeAccept(bool insert=false){(createLayer_&&!insert?createLayer_:ok_)->Click();}
 void configureGeometry(std::filesystem::path path){geometry_=std::make_unique<ModalGeometryPreferences>(std::move(path),"text-tool-responsive-v6");placingGeometry_=true;auto size=minimumDialogSize(0);size.h=minimumDialogSize(size.w).h;setBounds(geometry_->restore(bounds(),display()->bounds(),size,size));placingGeometry_=false;rememberGeometry();geometryTimer_.Tick.connect([this]{pumpGeometry();});geometryTimer_.start();}
 void onBeforeClose(ui::CloseEvent& event)override{if(canvasTextInput){manager()->removeMessageFilter(ui::kMouseUpMessage,this);if(hasCapture())releaseMouse();}initialCatalogTimer_.stop();fontTimer_.stop();systemCatalogTimer_.stop();geometryTimer_.stop();rememberGeometry();if(geometry_)geometry_->flush();PixelDialog::onBeforeClose(event);}
 bool accepted()const{return accepted_;}bool insertsIntoLayer()const{return insert_;}
 const TextCelData& value()const{return value_;}
 void placeText(const SelectionTransform& box){
  value_.originX=int(std::round(box.x));value_.originY=int(std::round(box.y));
  if(value_.boxed){
   value_.boxWidth=std::clamp(int(std::round(box.width)),1,16384);
   value_.boxHeight=std::clamp(int(std::round(box.height)),1,16384);
  }
  update();
 }
 std::function<bool(ui::MouseMessage&)> canvasTextInput;
 std::function<const char*(gfx::Point)> canvasTextCursor;
 void startCanvasInteraction(){
  setProperty(std::make_shared<ui::Property>("moonsprite.text-canvas-preview"));
  // PopupWindow already filters mouse down and move.
  ui::Manager::getDefault()->addMessageFilter(ui::kMouseUpMessage,this);
 }
 int formColumns(int width)const{return width>=4*fieldWidth()+18?4:2;}
 int formBottom(int width)const{return 83+textAreaHeight_+((8+formColumns(width)-1)/formColumns(width)-1)*38+textControlHeight;}
 gfx::Size minimumDialogSize(int physicalWidth)const override{
  const int minimum=std::max({2*fieldWidth()+14,font_.measure(text(editing_?U"编辑文本":U"创建文本"))+38,font_.measure(live_->caption)+42,2*DialogLayout::inset+actionWidth(*ok_)+actionWidth(*cancel_)+UiSpacing::related+(createLayer_?actionWidth(*createLayer_)+UiSpacing::related:0)});
  const int width=std::max(minimum,physicalWidth/uiScale);
  return {minimum*uiScale,DialogLayout::fit(formBottom(width)+26+(!error_.empty()||!fontMessage_.empty()?12:0))*uiScale};
 }
 void layoutTextControls(){
  const auto r=bounds();const int w=r.w/uiScale,h=r.h/uiScale,columns=formColumns(w),col=(w-12-(columns-1)*2)/columns;
  auto p=[&](ui::Widget* c,gfx::Rect b){c->setBounds(uiPhysical(b).offset(r.origin()));};
  layoutHeaderButton(close_);p(text_,{6,27,w-12,textAreaHeight_});p(resizeGrip_,{6,25+textAreaHeight_,w-12,4});
  p(family_,{6,45+textAreaHeight_,w-12,20});
  const std::array<ui::Widget*,8> fields{{numbers_[0],numbers_[1],numbers_[2],render_,spacing_,align_,layout_,color_}};
  for(int i=0;i<int(fields.size());++i){p(fields[i],{6+(i%columns)*(col+2),83+textAreaHeight_+(i/columns)*38,col,textControlHeight});}
  live_->caption=text(U"实时预览");p(live_,{6,formBottom(w)+6,w-12,20});
  system_->setVisible(false);import_->setVisible(false);erase_->setVisible(false);
  const int y=DialogLayout::footer(h);
  int right=w-DialogLayout::inset;
  for(auto* action:{ok_,createLayer_,cancel_})if(action){
   const int width=actionWidth(*action);
   p(action,{right-width,y,width,textControlHeight});
   right-=width+UiSpacing::related;
  }
 }
 void onResize(ui::ResizeEvent& e)override{if(geometry_&&!placingGeometry_&&e.bounds().size()!=bounds().size())geometry_->resized();setBoundsQuietly(e.bounds());layoutTextControls();}
 const char* geometryCursor(gfx::Point point)const override{if(resizeGrip_&&(resizeGrip_->hasCapture()||resizeGrip_->bounds().contains(point)))return "ns-resize";if(canvasTextCursor&&(!bounds().contains(point)||(hasCapture()&&!getProperty("moonsprite.geometry-capture"))))return canvasTextCursor(point);return PixelDialog::geometryCursor(point);}
 void paintDialogContents(ui::PaintEvent& e)override{
  auto& g=*e.graphics();UiPaintScale scale(g);const auto r=uiLogical(clientBounds());drawDialogTitle(font_,g,r,text(editing_?U"编辑文本":U"创建文本"));
  g.fillRect(skin_["background"],{r.x+6,r.y+27+textAreaHeight_,r.w-12,4});
  font_.draw(g,text(U"字体"),r.x+6,r.y+33+textAreaHeight_,skin_["muted"]);
  const int columns=formColumns(r.w),col=(r.w-12-(columns-1)*2)/columns;
  const char32_t* labels[]{U"字号",U"行间距",U"字间距",U"渲染",U"间距模式",U"对齐",U"布局",U"颜色"};
  for(int i=0;i<8;++i)font_.draw(g,text(labels[i]),r.x+6+(i%columns)*(col+2),r.y+71+textAreaHeight_+(i/columns)*38,skin_["muted"]);
  auto message=text(error_.empty()?fontMessage_:error_);while(!message.empty()&&font_.measure(message)>r.w-2*DialogLayout::inset)message.pop_back();if(!message.empty())font_.draw(g,message,r.x+DialogLayout::inset,DialogLayout::footer(r.h)-12,skin_["text"]);
 }
 void smokeLanguage(){if(!preferencesLanguage(*this)||preferencesLanguage(*this)->text.find(U"textTool.createTitle")==preferencesLanguage(*this)->text.end())throw std::runtime_error("Text language catalog missing");if(!ok_->bounds().createIntersection(cancel_->bounds()).isEmpty()||!live_->bounds().createIntersection(cancel_->bounds()).isEmpty()||
 (createLayer_&&(cancel_->bounds().x2()>createLayer_->bounds().x||createLayer_->bounds().x2()>ok_->bounds().x)))throw std::runtime_error("Text language footer overlap");const int columns=formColumns(bounds().w/uiScale),width=(bounds().w/uiScale-12-(columns-1)*2)/columns;for(auto label:{U"字号",U"行间距",U"字间距",U"渲染",U"间距模式",U"对齐",U"布局",U"颜色"})if(font_.measure(text(label))>width)throw std::runtime_error("Text language label overflow");}

 bool onProcessMessage(ui::Message* m)override{
  if(canvasTextInput&&m->fromFilter()&&m->display()&&manager()->isWidgetClickable(this))
   if(auto* mouse=dynamic_cast<ui::MouseMessage*>(m);mouse&&canvasTextInput(*mouse))return true;
  if(processDialogGeometry(m))return true;if(m->type()==ui::kKeyDownMessage&&static_cast<ui::KeyMessage*>(m)->scancode()==ui::kKeyEsc){closeWindow(nullptr);return true;}return PixelPopupWindow::onProcessMessage(m);}
};
}
