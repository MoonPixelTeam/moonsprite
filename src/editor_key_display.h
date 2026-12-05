#pragma once
namespace ui {class Message;class Graphics;}
namespace moon::editor {class Editor;class KeyDisplayController;
void observeKeyDisplay(Editor&,ui::Message*);
void paintKeyDisplay(Editor&,ui::Graphics&);
void syncKeyDisplay(Editor&);
}
