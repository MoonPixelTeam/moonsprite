#pragma once
namespace ui {class Message;}
namespace moon::editor {class Editor;class DeviceToolController;
bool routeDeviceTool(Editor&,ui::Message*);
void finishDeviceTool(Editor&);
}
