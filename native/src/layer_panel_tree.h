#pragma once
#include "timeline_model.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>
#include <unordered_set>
namespace moon {
// These ref arrays follow legacy bottom-first storage; use the State overload for native data.
struct LayerPanelLayerRef {std::string id;std::optional<std::string> groupId;};
struct LayerPanelGroupRef {std::string id;std::optional<std::string> parentGroupId;std::optional<double> panelOrder;};
enum class LayerPanelKind {Layer,Group};
struct LayerPanelNode {using Kind=LayerPanelKind;LayerPanelKind kind=LayerPanelKind::Layer;std::string id;int depth=0;bool operator==(const LayerPanelNode& b)const{return kind==b.kind&&id==b.id&&depth==b.depth;}};
inline std::vector<std::string> layerPanelAncestorGroupIds(const std::vector<LayerPanelGroupRef>& groups,std::optional<std::string> id){std::map<std::string,const LayerPanelGroupRef*> byId;for(const auto& g:groups)byId[g.id]=&g;std::set<std::string> visited;std::vector<std::string> result;while(id&&!id->empty()&&visited.insert(*id).second){auto found=byId.find(*id);if(found==byId.end())break;result.push_back(*id);id=found->second->parentGroupId;}return result;}
inline std::vector<std::string> layerPanelDescendantGroupIds(const std::vector<LayerPanelGroupRef>& groups,const std::string& id){std::vector<std::string> queue{id},result;std::set<std::string> visited{id};for(std::size_t i=0;i<queue.size();++i)for(const auto& g:groups)if(g.parentGroupId==std::optional<std::string>(queue[i])&&visited.insert(g.id).second){queue.push_back(g.id);result.push_back(g.id);}return result;}
inline std::vector<LayerPanelNode> buildLayerPanelTree(const std::vector<LayerPanelLayerRef>& layers,const std::vector<LayerPanelGroupRef>& groups,const std::vector<std::string>& collapsed={}){
 std::map<std::string,const LayerPanelGroupRef*> byId;std::map<std::string,int> layerOrder,groupOrder;for(std::size_t i=0;i<groups.size();++i){byId[groups[i].id]=&groups[i];groupOrder[groups[i].id]=int(i);}for(std::size_t i=0;i<layers.size();++i)layerOrder[layers[i].id]=int(i);
 auto parent=[&](const LayerPanelGroupRef& g)->std::optional<std::string>{return g.parentGroupId&&byId.count(*g.parentGroupId)&&*g.parentGroupId!=g.id?g.parentGroupId:std::nullopt;};
 // LayerTreeRows indexes children by owner before traversing the hierarchy.
 // Keep the source order within each owner for legacy sort ties.
 std::map<std::optional<std::string>,std::vector<const LayerPanelLayerRef*>> layersByParent;
 std::map<std::optional<std::string>,std::vector<const LayerPanelGroupRef*>> groupsByParent;
 for(const auto& layer:layers){
  const auto owner=layer.groupId&&byId.count(*layer.groupId)?layer.groupId:std::nullopt;
  layersByParent[owner].push_back(&layer);
 }
 for(const auto& group:groups)groupsByParent[parent(group)].push_back(&group);
 // Anchor calculation only queries real group IDs. Raw membership is equal
 // to the normalized membership for those IDs, including duplicate entries.
 std::map<std::string,double> cache;const double neg=-std::numeric_limits<double>::infinity(),pos=std::numeric_limits<double>::infinity();
 std::function<double(const std::string&,std::set<std::string>)> anchor;
 anchor=[&](const std::string& id,std::set<std::string> visiting)->double{
  const auto saved=cache.find(id);if(saved!=cache.end())return saved->second;
  const auto g=byId.at(id);
  if(g->panelOrder&&std::isfinite(*g->panelOrder))return cache[id]=*g->panelOrder;
  if(!visiting.insert(id).second)return neg;
  double order=neg;
  if(const auto found=layersByParent.find(id);found!=layersByParent.end())
   for(const auto* layer:found->second)order=std::max(order,double(layerOrder.at(layer->id)));
  if(const auto found=groupsByParent.find(id);found!=groupsByParent.end())
   for(const auto* child:found->second)order=std::max(order,anchor(child->id,visiting));
  return cache[id]=order==neg?pos:order;
 };
 std::set<std::string> rendered,hidden(collapsed.begin(),collapsed.end());std::vector<LayerPanelNode> result;struct Item{LayerPanelKind kind;std::string id;double order;int tie;};
 std::function<void(std::optional<std::string>,int,std::set<std::string>)> append;
 append=[&](std::optional<std::string> container,int depth,std::set<std::string> visiting){
  std::vector<Item> items;
  if(const auto found=layersByParent.find(container);found!=layersByParent.end())
   for(const auto* layer:found->second)items.push_back({LayerPanelKind::Layer,layer->id,double(layerOrder.at(layer->id)),0});
  if(const auto found=groupsByParent.find(container);found!=groupsByParent.end())
   for(const auto* group:found->second)items.push_back({LayerPanelKind::Group,group->id,anchor(group->id,{}),groupOrder.at(group->id)});
  std::stable_sort(items.begin(),items.end(),[](const Item& a,const Item& b){if(a.order!=b.order)return a.order>b.order;return a.tie>b.tie;});
  for(const auto& item:items){
   if(item.kind==LayerPanelKind::Layer){result.push_back({item.kind,item.id,depth});continue;}
   if(rendered.count(item.id)||visiting.count(item.id))continue;
   rendered.insert(item.id);result.push_back({item.kind,item.id,depth});
   if(!hidden.count(item.id)){auto path=visiting;path.insert(item.id);append(item.id,depth+1,std::move(path));}
  }
 };
 append(std::nullopt,0,{});
 return result;
}
inline std::vector<std::string> layerIdsInVisualStackOrder(const std::vector<LayerPanelLayerRef>& layers,const std::vector<LayerPanelGroupRef>& groups){std::vector<std::string> result;for(const auto& n:buildLayerPanelTree(layers,groups))if(n.kind==LayerPanelKind::Layer)result.push_back(n.id);return result;}
struct LayerPanelSelection {std::vector<std::string> layers,groups;std::optional<std::string> singleGroup,anchor;std::string activeLayer;};
inline LayerPanelSelection applyLayerPanelRows(const std::vector<LayerPanelLayerRef>& layers,const std::vector<LayerPanelGroupRef>& groups,LayerPanelSelection previous,std::vector<std::string> selectedLayers,std::vector<std::string> selectedGroups,const LayerPanelNode& focus){
 auto uniqueValid=[](const auto& source,const auto& definitions){std::vector<std::string> out;std::set<std::string> seen;for(const auto& id:source)if(seen.insert(id).second&&std::any_of(definitions.begin(),definitions.end(),[&](const auto& v){return v.id==id;}))out.push_back(id);return out;};previous.layers=uniqueValid(selectedLayers,layers);previous.groups=uniqueValid(selectedGroups,groups);previous.singleGroup=previous.groups.size()==1&&previous.layers.empty()?std::optional<std::string>(previous.groups[0]):std::nullopt;
 if(focus.kind==LayerPanelKind::Layer){if(std::any_of(layers.begin(),layers.end(),[&](const auto& l){return l.id==focus.id;}))previous.activeLayer=focus.id;}else{std::set<std::string> members{focus.id};for(const auto& id:layerPanelDescendantGroupIds(groups,focus.id))members.insert(id);for(const auto& l:layers)if(l.groupId&&members.count(*l.groupId)){previous.activeLayer=l.id;break;}}return previous;
}
enum class LayerPanelSelectionMode {Replace,Toggle,Range};
inline LayerPanelSelection selectLayerPanelRow(const std::vector<LayerPanelLayerRef>& layers,const std::vector<LayerPanelGroupRef>& groups,const std::vector<std::string>& collapsed,LayerPanelSelection previous,const LayerPanelNode& target,LayerPanelSelectionMode mode=LayerPanelSelectionMode::Replace){
 if(mode==LayerPanelSelectionMode::Replace){auto next=applyLayerPanelRows(layers,groups,previous,target.kind==LayerPanelKind::Layer?std::vector<std::string>{target.id}:std::vector<std::string>{},target.kind==LayerPanelKind::Group?std::vector<std::string>{target.id}:std::vector<std::string>{},target);next.anchor=target.id;return next;}
 if(mode==LayerPanelSelectionMode::Toggle){auto layerIds=previous.layers,groupIds=previous.groups;auto& ids=target.kind==LayerPanelKind::Layer?layerIds:groupIds;const auto found=std::find(ids.begin(),ids.end(),target.id);if(found==ids.end())ids.push_back(target.id);else ids.erase(found);auto next=applyLayerPanelRows(layers,groups,previous,std::move(layerIds),std::move(groupIds),target);next.anchor=target.id;return next;}
 const auto nodes=buildLayerPanelTree(layers,groups,collapsed);auto locate=[&](const std::string& id){return std::find_if(nodes.begin(),nodes.end(),[&](const auto& n){return n.id==id;});};auto anchor=previous.anchor?locate(*previous.anchor):nodes.end();if(anchor==nodes.end()){for(const auto& id:previous.groups){anchor=locate(id);if(anchor!=nodes.end())break;}if(anchor==nodes.end())for(const auto& id:previous.layers){anchor=locate(id);if(anchor!=nodes.end())break;}}if(anchor==nodes.end())anchor=locate(target.id);const auto end=locate(target.id);
 if(anchor==nodes.end()||end==nodes.end())return applyLayerPanelRows(layers,groups,previous,target.kind==LayerPanelKind::Layer?std::vector<std::string>{target.id}:std::vector<std::string>{},target.kind==LayerPanelKind::Group?std::vector<std::string>{target.id}:std::vector<std::string>{},target);
 auto belongs=[&](const std::string& layer,const std::string& group){const auto it=std::find_if(layers.begin(),layers.end(),[&](const auto& l){return l.id==layer;});if(it==layers.end())return false;const auto ancestors=layerPanelAncestorGroupIds(groups,it->groupId);return std::find(ancestors.begin(),ancestors.end(),group)!=ancestors.end();};
 std::optional<std::string> anchorGroup;if(previous.anchor&&std::any_of(groups.begin(),groups.end(),[&](const auto& g){return g.id==*previous.anchor;}))anchorGroup=previous.anchor;std::optional<std::string> rangeGroup;
 if(anchorGroup&&target.kind==LayerPanelKind::Layer&&belongs(target.id,*anchorGroup))rangeGroup=anchorGroup;else if(target.kind==LayerPanelKind::Group&&previous.anchor&&belongs(*previous.anchor,target.id))rangeGroup=target.id;else if(anchorGroup&&target.kind==LayerPanelKind::Group){auto descendants=layerPanelDescendantGroupIds(groups,*anchorGroup);if(target.id==*anchorGroup||std::find(descendants.begin(),descendants.end(),target.id)!=descendants.end())rangeGroup=anchorGroup;}
 std::vector<std::string> selectedLayers,selectedGroups;std::set<std::string> expanded;if(rangeGroup){expanded.insert(*rangeGroup);for(const auto& id:layerPanelDescendantGroupIds(groups,*rangeGroup))expanded.insert(id);}const auto first=std::min(anchor-nodes.begin(),end-nodes.begin()),last=std::max(anchor-nodes.begin(),end-nodes.begin());
 for(std::size_t i=0;i<nodes.size();++i){const auto& n=nodes[i];const bool include=rangeGroup?(n.kind==LayerPanelKind::Group?expanded.count(n.id)!=0:belongs(n.id,*rangeGroup)):(std::ptrdiff_t(i)>=first&&std::ptrdiff_t(i)<=last);if(include)(n.kind==LayerPanelKind::Layer?selectedLayers:selectedGroups).push_back(n.id);}return applyLayerPanelRows(layers,groups,previous,std::move(selectedLayers),std::move(selectedGroups),target);
}
inline std::vector<std::string> toggleLayerPanelGroupCollapsed(std::vector<std::string> ids,const std::string& group){auto it=std::find(ids.begin(),ids.end(),group);if(it==ids.end())ids.push_back(group);else ids.erase(it);return ids;}
// Group panelOrder stays expressed in legacy bottom-first coordinates.
inline std::vector<LayerPanelNode> buildLayerPanelTreeFromTopFirst(const std::vector<LayerPanelLayerRef>& layers,const std::vector<LayerPanelGroupRef>& groups,const std::vector<std::string>& collapsed={}){return buildLayerPanelTree(std::vector<LayerPanelLayerRef>(layers.rbegin(),layers.rend()),groups,collapsed);}
inline LayerPanelSelection selectLayerPanelRowFromTopFirst(const std::vector<LayerPanelLayerRef>& layers,const std::vector<LayerPanelGroupRef>& groups,const std::vector<std::string>& collapsed,LayerPanelSelection previous,const LayerPanelNode& target,LayerPanelSelectionMode mode=LayerPanelSelectionMode::Replace){return selectLayerPanelRow(std::vector<LayerPanelLayerRef>(layers.rbegin(),layers.rend()),groups,collapsed,std::move(previous),target,mode);}
inline std::vector<LayerPanelNode> buildLayerPanelTree(const timeline::State& state,const std::vector<std::string>& collapsed={}){
 // With no groups every layer is a root in native top-first order. Retain the
 // generic path for duplicate IDs, whose legacy tie behavior is different.
 if(state.groups.empty()){
  std::unordered_set<std::string> ids;ids.reserve(state.layers.size());
  std::vector<LayerPanelNode> result;result.reserve(state.layers.size());
  for(const auto& layer:state.layers){if(!ids.insert(layer.id).second)break;result.push_back({LayerPanelKind::Layer,layer.id,0});}
  if(result.size()==state.layers.size())return result;
 }
 std::vector<LayerPanelLayerRef> layers;std::vector<LayerPanelGroupRef> groups;for(const auto& l:state.layers)layers.push_back({l.id,l.groupId});for(const auto& g:state.groups)groups.push_back({g.id,g.parentGroupId,g.panelOrder});return buildLayerPanelTreeFromTopFirst(layers,groups,collapsed);}
}
