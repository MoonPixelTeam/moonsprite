#pragma once
#include <array>
namespace moon::workspace {
// deviceRightClickAction and deviceTemporaryTool: inverted tip wins; explicit
// canvas right action wins over barrel fallback; disabled barrel keeps the
// ordinary background action rather than swallowing the pen packet.
inline int penDeviceAction(bool inverted,bool tipEnabled,bool right,int rightAction,int barrel){
 if(inverted&&tipEnabled)return 2;
 if(!right)return 0;
 if(rightAction)return rightAction;
 return barrel==0?2:barrel==1?1:barrel==2?3:0;
}

// canvas-device-tools.ts withDeviceTemporaryTool: save only tool identity and
// overridden options; brush/source data and persistent preferences stay owned.
struct DeviceToolFlags {
 std::array<bool,16> flags{};int kind=0,mode=0;bool autoSelect=false;
 template<class T>static DeviceToolFlags capture(const T& t){return {{{t.selectionTool,t.shapeTool,t.eyedropperTool,t.zoomTool,t.gradientTool,t.fillTool,t.handTool,t.eraser,t.moveTool,t.textTool,t.rotateTool,t.smoothTool,t.airbrushTool,t.liquifyTool,t.magicEraserTool,t.sliceMode}},t.selectionKind,t.selectionMode,t.moveAutoSelect};}
 template<class T>void restore(T& t)const{t.selectionTool=flags[0];t.shapeTool=flags[1];t.eyedropperTool=flags[2];t.zoomTool=flags[3];t.gradientTool=flags[4];t.fillTool=flags[5];t.handTool=flags[6];t.eraser=flags[7];t.moveTool=flags[8];t.textTool=flags[9];t.rotateTool=flags[10];t.smoothTool=flags[11];t.airbrushTool=flags[12];t.liquifyTool=flags[13];t.magicEraserTool=flags[14];t.sliceMode=flags[15];t.selectionKind=kind;t.selectionMode=mode;t.moveAutoSelect=autoSelect;}
 template<class T>static void apply(T& t,int action){if(action<=0||action>6)return;DeviceToolFlags{}.restore(t);if(action==1)t.eyedropperTool=true;else if(action==2)t.eraser=true;else if(action==3)t.handTool=true;else if(action==4||action==5){t.selectionTool=true;t.selectionKind=action==4?0:2;t.selectionMode=0;}else{t.moveTool=true;t.moveAutoSelect=true;}}
};
}
