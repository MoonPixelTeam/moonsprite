#pragma once
#include "extension_runtime.h"
#include "javascript_text.h"
#include <optional>
#include <set>
#include <map>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
namespace moon::extension {
struct DynamicMenuItem {std::string id,event;std::wstring name;bool checked=false,dividerBefore=false;bool operator==(const DynamicMenuItem& other)const{return id==other.id&&event==other.event&&name==other.name&&checked==other.checked&&dividerBefore==other.dividerBefore;}};
struct CommandState {std::optional<bool> checked,visible;bool operator==(const CommandState& other)const{return checked==other.checked&&visible==other.visible;}};
class MenuState {
 // Event-thread live traversal mirrors the legacy Set: removed listeners are
 // skipped and new listeners are visited in the same notification.
 struct Observer {std::function<void()> callback;};
 struct Observers {std::vector<std::shared_ptr<Observer>> entries;unsigned traversals=0;
  void compact(){if(!traversals)entries.erase(std::remove(entries.begin(),entries.end(),nullptr),entries.end());}
 };
 std::shared_ptr<Observers> observers_=std::make_shared<Observers>();
 void notify(){++revision_;const auto state=observers_;struct Guard{Observers& state;explicit Guard(Observers& s):state(s){++state.traversals;}~Guard(){--state.traversals;state.compact();}} guard(*state);for(std::size_t i=0;i<state->entries.size();++i){auto entry=state->entries[i];if(entry)entry->callback();}}
 std::map<std::string,CommandState> commands_;
 std::vector<std::string> declared_;std::map<std::string,std::vector<DynamicMenuItem>> items_;std::map<std::string,std::wstring> names_;std::uint64_t revision_=0;
public:
 using Stop=std::function<void()>;
 // Returned snapshots carry values only; observing a snapshot never observes its host.
 MenuState(const MenuState& other):commands_(other.commands_),declared_(other.declared_),items_(other.items_),names_(other.names_),revision_(other.revision_){}
 MenuState& operator=(const MenuState&)=delete;
 Stop subscribe(std::function<void()> callback){auto entry=std::make_shared<Observer>(Observer{std::move(callback)});observers_->entries.push_back(entry);return [weak=std::weak_ptr<Observers>(observers_),target=std::weak_ptr<Observer>(entry)]{auto state=weak.lock();auto observer=target.lock();if(!state||!observer)return;for(auto& live:state->entries)if(live==observer){live.reset();break;}state->compact();};}
 explicit MenuState(std::vector<std::string> declared={}):declared_(std::move(declared)){}
 void setDeclared(std::vector<std::string> ids){declared_=std::move(ids);if(items_.empty()&&names_.empty())return;items_.clear();names_.clear();notify();}
 std::uint64_t revision()const{return revision_;}
 std::vector<DynamicMenuItem> items(const std::string& menu)const{auto it=items_.find(menu);return it==items_.end()?std::vector<DynamicMenuItem>{}:it->second;}
 std::optional<DynamicMenuItem> item(const std::string& menu,const std::string& id)const{auto found=items_.find(menu);if(found!=items_.end())for(const auto& item:found->second)if(item.id==id)return item;return {};}
 std::optional<std::wstring> name(const std::string& menu)const{auto it=names_.find(menu);return it==names_.end()?std::optional<std::wstring>{}:it->second;}
 CommandState command(const std::string& id)const{auto it=commands_.find(id);return it==commands_.end()?CommandState{}:it->second;}
 bool checked(const std::string& id)const{return command(id).checked.value_or(false);}
 bool visible(const std::string& id)const{return command(id).visible.value_or(true);}
 void setCommand(const std::string& id,CommandState next){const auto previous=command(id);if(!next.checked)next.checked=previous.checked;if(!next.visible)next.visible=previous.visible;if(next==previous)return;commands_[id]=next;notify();}
 void clear(){if(items_.empty()&&names_.empty()&&commands_.empty())return;items_.clear();names_.clear();commands_.clear();notify();}
 std::string declaredMenu(const winrt::Windows::Data::Json::JsonObject& params)const{
  using namespace winrt::Windows::Data::Json;
  if(!params.HasKey(L"menuId")||params.GetNamedValue(L"menuId").ValueType()!=JsonValueType::String)throw std::invalid_argument("参数 menuId 必须是字符串。");
  auto menu=winrt::to_string(params.GetNamedString(L"menuId"));if(std::find(declared_.begin(),declared_.end(),menu)==declared_.end())throw std::invalid_argument("扩展菜单不存在。");return menu;
 }
 void set(const winrt::Windows::Data::Json::JsonObject& params){
  using namespace winrt::Windows::Data::Json;
  const auto menu=declaredMenu(params);
  auto validName=[](const IJsonValue& value){if(!value||value.ValueType()!=JsonValueType::String)return false;const auto s=value.GetString();return s.size()<=80&&!javascriptTrim(std::u32string(s.begin(),s.end())).empty();};
  auto validId=[](const IJsonValue& value){if(!value||value.ValueType()!=JsonValueType::String)return false;const auto s=value.GetString();return !s.empty()&&s.size()<=80&&std::all_of(s.begin(),s.end(),[](wchar_t c){return (c>=L'a'&&c<=L'z')||(c>=L'A'&&c<=L'Z')||(c>=L'0'&&c<=L'9')||c==L'.'||c==L'_'||c==L'-';});};
  std::optional<std::wstring> title;if(params.HasKey(L"name")){if(!validName(params.GetNamedValue(L"name")))throw std::invalid_argument("菜单名称无效。");title=std::wstring(params.GetNamedString(L"name"));}
  if(!params.HasKey(L"items")||params.GetNamedValue(L"items").ValueType()!=JsonValueType::Array)throw std::invalid_argument("菜单最多包含 64 个选项。");auto entries=params.GetNamedArray(L"items");if(entries.Size()>64)throw std::invalid_argument("菜单最多包含 64 个选项。");std::vector<DynamicMenuItem> next;std::set<std::string> seen;
  for(const auto& value:entries){
   if(value.ValueType()!=JsonValueType::Object)throw std::invalid_argument("菜单选项无效或重复。");const auto o=value.GetObject();auto field=[&](const wchar_t* key)->IJsonValue{return o.HasKey(key)?o.GetNamedValue(key):IJsonValue{nullptr};};
   const auto checked=field(L"checked"),divider=field(L"dividerBefore");
   if(!validId(field(L"id"))||!validId(field(L"event"))||!validName(field(L"name"))||!checked||checked.ValueType()!=JsonValueType::Boolean||(divider&&divider.ValueType()!=JsonValueType::Boolean))throw std::invalid_argument("菜单选项无效或重复。");
   DynamicMenuItem item;item.id=winrt::to_string(o.GetNamedString(L"id"));if(!seen.insert(item.id).second)throw std::invalid_argument("菜单选项无效或重复。");item.event=winrt::to_string(o.GetNamedString(L"event"));item.name=std::wstring(o.GetNamedString(L"name"));item.checked=checked.GetBoolean();item.dividerBefore=divider&&divider.GetBoolean();next.push_back(std::move(item));
  }
  bool changed=title&&name(menu)!=title;if(title)names_[menu]=*title;if(!changed&&items(menu)==next)return;items_[menu]=std::move(next);notify();
 }
};
}
