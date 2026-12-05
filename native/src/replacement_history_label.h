#pragma once
#include <string_view>
namespace moon {
inline const char32_t* replacementHistoryKey(std::string_view scope){
 if(scope=="layer")return U"workspace.history.replaceColorLayer";
 if(scope=="document")return U"workspace.history.replaceColorDocument";
 if(scope=="selection")return U"workspace.history.replaceColorSelection";
 if(scope=="layers")return U"workspace.history.replaceColorLayers";
 if(scope=="frames"||scope.substr(0,13)=="loop-section:")return U"workspace.history.replaceColorFrames";
 if(scope=="cells")return U"workspace.history.replaceColorCells";
 if(scope=="palette")return U"workspace.history.replaceColorPalette";
 return nullptr;
}
}
