#pragma once
namespace ui {class Message;}
namespace moon::editor {
class Editor;class TouchController;
void initializeTouchInput(Editor&);
bool routeTouchInput(Editor&,ui::Message*);
void finishTouchInput(Editor&);
void smokeTouchInput(Editor&);
bool touchInputActive(const Editor&);
bool touchNavigationActive(const Editor&);
void disposeTouchInput(Editor&);
}
