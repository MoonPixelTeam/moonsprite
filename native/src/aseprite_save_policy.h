#pragma once
#include "document.h"
#include "image_file_signature.h"
#include <algorithm>
#include <cwctype>
#include <set>
namespace moon {
inline bool isAsepriteSavePath(const std::filesystem::path& path){const auto ext=imageFileExtension(path);return ext==L".ase"||ext==L".aseprite";}
// Legacy encodeAseprite::needsComposite: these effects depend on other layers.
inline bool asepriteNeedsComposite(const timeline::State& state){
 return !state.masks.empty()||std::any_of(state.layers.begin(),state.layers.end(),[](const auto& layer){return layer.clippingMask||timeline::styleVisible(layer.layerStyles);})||std::any_of(state.groups.begin(),state.groups.end(),[](const auto& group){return group.cumulativeBlend||group.clippingMask||timeline::styleVisible(group.layerStyles);});
}
inline std::vector<std::string> asepriteSaveIssues(const Document& d){std::set<std::string> issues;const auto& s=d.timeline().state();if(std::any_of(s.frames.begin(),s.frames.end(),[](const auto& f){return f.disabled;}))issues.insert("frameFlags");if(std::any_of(s.layers.begin(),s.layers.end(),[](const auto& l){return !l.kind.empty();})||std::any_of(s.cels.begin(),s.cels.end(),[](const auto& c){return c.text.has_value()||c.tilemap.has_value()||c.freeTiles.has_value();}))issues.insert("editable");if(asepriteNeedsComposite(s))issues.insert("effects");if(!d.projectBrushes().empty()||!s.tilesets.empty()||!d.slices().empty())issues.insert("resources");if(!d.timelapseSettings().snapshots.empty())issues.insert("timelapse");return {issues.begin(),issues.end()};}
inline bool asepriteApprovalCovers(const std::vector<std::string>& approved,const std::vector<std::string>& current){return std::all_of(current.begin(),current.end(),[&](const auto& issue){return std::find(approved.begin(),approved.end(),issue)!=approved.end();});}
inline std::filesystem::path normalizedAsepriteSavePath(std::filesystem::path path,const wchar_t* extension=L".aseprite"){if(isAsepriteSavePath(path))return path;const auto ext=imageFileExtension(path);static const std::set<std::wstring> known={L".moonsprite",L".png",L".jpg",L".jpeg",L".webp",L".bmp",L".svg",L".gif",L".ico",L".psd"};if(known.count(ext))path=replaceImageFileExtension(path,extension);else path+=extension;return path;}
}
