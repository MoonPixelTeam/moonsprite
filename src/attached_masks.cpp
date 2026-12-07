#include "raster_memory.h"
// Legacy document-model.ts maskCoverageFromColor; animation.ts mask resolution; document-composite-mask.ts.
#include "attached_mask_lookup.h"
#include "raster_geometry.h"
#include <cmath>
#include <set>
#include <stdexcept>
#include <unordered_set>
namespace moon::timeline {
const MaskSlot* directMask(const State& s,const std::string& owner,const std::string& frame){for(const auto& slot:s.masks)if(slot.ownerId==owner&&slot.frameId==frame)return &slot;return nullptr;}
namespace {
template<class FindLink>
const AttachedMask* followMaskLinks(const AttachedMask* mask,FindLink&& findLink){
  if(!mask||mask->linkedMaskId.empty())return mask;
  std::set<std::string_view> seen;
  while(!mask->linkedMaskId.empty()){
    if(!seen.insert(mask->id).second)throw std::invalid_argument("Cyclic mask link");
    mask=findLink(mask->linkedMaskId);
    if(!mask)throw std::invalid_argument("Missing mask link");
  }
  return mask;
}
}
const AttachedMask* resolvedMask(const State& state,const std::string& owner,const std::string& frame){
  const auto* slot=directMask(state,owner,frame);
  return followMaskLinks(slot?&slot->mask:nullptr,[&](std::string_view id)->const AttachedMask*{
    for(const auto& candidate:state.masks)if(candidate.mask.id==id)return &candidate.mask;
    return nullptr;
  });
}
const AttachedMask* AttachedMaskLookup::resolve(std::string_view owner,std::string_view frame){
  if(state_.masks.empty())return nullptr;
  if(!slots_){
    decltype(slots_)::value_type slots;
    for(const auto& slot:state_.masks)slots[slot.ownerId].emplace(slot.frameId,&slot.mask);
    slots_.emplace(std::move(slots));
  }
  const auto row=slots_->find(owner);
  if(row==slots_->end())return nullptr;
  const auto found=row->second.find(frame);
  if(found==row->second.end())return nullptr;
  return followMaskLinks(found->second,[&](std::string_view id)->const AttachedMask*{
    if(!ids_){
      decltype(ids_)::value_type ids;
      ids.reserve(state_.masks.size());
      for(const auto& slot:state_.masks)ids.emplace(slot.mask.id,&slot.mask);
      ids_.emplace(std::move(ids));
    }
    const auto link=ids_->find(id);
    return link==ids_->end()?nullptr:link->second;
  });
}
void validateMasks(const State& state){
  if(state.masks.empty())return;
  std::unordered_set<std::string_view> layerIds,groupIds,frameIds,maskIds;
  for(const auto& layer:state.layers)layerIds.insert(layer.id);
  for(const auto& group:state.groups)groupIds.insert(group.id);
  for(const auto& frame:state.frames)frameIds.insert(frame.id);

  std::set<std::string> slots;
  std::size_t bytes=0;
  for(const auto& slot:state.masks){
    if(slot.mask.id.empty()||!maskIds.insert(slot.mask.id).second||
       !slots.insert(slot.ownerId+"\n"+slot.frameId).second)
      throw std::invalid_argument("Duplicate mask identity/slot");
    const auto& owners=slot.group?groupIds:layerIds;
    if(!owners.count(slot.ownerId)||!frameIds.count(slot.frameId))
      throw std::invalid_argument("Missing mask owner/frame");
    raster::validate(slot.mask.surface);
    if(slot.mask.surface.format!=RasterFormat::Rgba)
      throw std::invalid_argument("Attached masks require RGBA storage");
    bytes+=slot.mask.surface.pixels.size()*4;
    if(bytes>raster_memory::byteLimit())throw std::length_error("Mask memory budget exceeded");
  }

  AttachedMaskLookup masks(state);
  for(const auto& slot:state.masks)(void)masks.resolve(slot.ownerId,slot.frameId);
}
unsigned maskCoverage(Pixel p){const auto a=p>>24;if(!a)return 255;const auto gray=unsigned(std::floor(((p&255)*2126+((p>>8)&255)*7152+((p>>16)&255)*722)/10000.+.5));return unsigned(std::floor(255+(int(gray)-255)*double(a)/255.+.5));}
Pixel normalizedMaskPixel(Pixel p){if(!(p>>24))return 0;const auto n=maskCoverage(p);return 0xff000000u|n|(n<<8)|(n<<16);}
void applyAttachedMask(const AttachedMask* m,std::vector<Pixel>& pixels,int x,int y,int w,int h){if(!m||!m->visible)return;for(int row=0;row<h;++row)for(int col=0;col<w;++col){auto& p=pixels[std::size_t(row)*w+col];const auto coverage=maskCoverage(raster::readWorld(m->surface,std::int64_t(x)+col,std::int64_t(y)+row));p=(p&0xffffff)|(Pixel(std::floor((p>>24)*coverage/255.+.5))<<24);}}
}
