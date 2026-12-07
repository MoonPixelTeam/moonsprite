#pragma once
#include "extension_js_forms.h"
#include "extension_form_window.h"
#include "modal_geometry_preferences.h"
#include <shellapi.h>
namespace moon {
class NativeJsForm final:public extension::JsFormPresentation {
 Skin icons_;std::unique_ptr<extension::FormWindow> window_;
 ModalGeometryPreferences geometry_;gfx::Rect observed_,area_;bool closed_=false;
 void remember(){if(closed_||!window_->display())return;const auto box=window_->bounds();if(box.size()!=observed_.size())geometry_.resized();observed_=box;area_=window_->display()->bounds();geometry_.remember(box,area_);}
public:
 NativeJsForm(const PixelFont& font,const Skin& skin,const std::filesystem::path& assets,ui::Display* display,const std::filesystem::path& storage,const std::string& extensionId,const extension::WindowDefinition& definition,extension::JsFormCallbacks callbacks):geometry_(storage/"extension-dialog-geometry.json","extension-dialog:"+extensionId+":"+winrt::to_string(definition.id)+
      (definition.width!=560||definition.height!=600?":preferred-size:"+std::to_string(int(definition.width))+"x"+std::to_string(int(definition.height)):"")){
  for(const auto suffix:{"","-disabled"})icons_.assets.patches[std::string("close")+suffix]=importSkinPng(assets/"utility-icons"/(std::string("close")+suffix+".png"),32);
  icons_.assets.patches["check"]=importSkinPng(assets/"utility-icons"/"check.png",32);
  window_=std::make_unique<extension::FormWindow>(font,skin,icons_,unicodeText(winrt::to_string(definition.title)),std::move(callbacks.send),std::move(callbacks.close),std::move(callbacks.restart));
  window_->configurePromptGeometry(storage/"extension-form-prompts.json",winrt::to_hstring(extensionId).c_str());window_->setDisplay(display,false);area_=display->bounds();
  const int w=std::min(int(definition.width)*uiScale,std::max(1,area_.w-24*uiScale)),h=std::min(int(definition.height)*uiScale,std::max(1,area_.h-24*uiScale));
  auto box=geometry_.restore({area_.x+(area_.w-w)/2,area_.y+(area_.h-h)/2,w,h},area_,{std::min(360,int(definition.width))*uiScale,std::min(300,int(definition.height))*uiScale},{area_.w,area_.h});
  // This root form is a fixed-height ModalShell; all later resizes persist.
  geometry_.resized();window_->setBounds(box);observed_=window_->bounds();window_->openWindow();
 }
 ~NativeJsForm()override{close();}
 void receive(const extension::WindowValue& view)override{window_->receive(view,window_->sessionGeneration());}
 std::optional<extension::WindowValue> request(const std::string& method,const extension::WindowObject& params)override{
  if(method!="window.openExternal")return extension::JsFormPresentation::request(method,params);
  const auto url=params.GetNamedString(L"url");winrt::Windows::Foundation::Uri uri(url);
  if(uri.SchemeName()!=L"https"||uri.Host().empty()||!uri.UserName().empty()||!uri.Password().empty())throw std::invalid_argument("作品链接必须是 HTTPS 地址。");
  if(reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr,L"open",url.c_str(),nullptr,nullptr,SW_SHOWNORMAL))<=32)throw std::runtime_error("无法打开作品链接。");
  return winrt::Windows::Data::Json::JsonValue::CreateNullValue();
 }
 void failure(const std::string& error)override{window_->loadFailed(winrt::to_hstring(error).c_str());}
 void pump()override{
  // ui::Manager already repositions every hosted window on viewport resize.
  // FormWindow only constrains the result; never remap the moved coordinates again.
  if(closed_)return;
  window_->pump();if(!ui::Manager::getDefault()->getCapture())remember();geometry_.pump();
 }
 void close()override{if(closed_)return;remember();geometry_.flush();window_->closeFromHost();closed_=true;}
};
}
