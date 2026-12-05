#pragma once
#include "gfx/rect.h"
#include <functional>
namespace ui { class Widget; class Graphics; }
namespace moon {
struct Skin;
// Coordinates are local logical pixels, like the surrounding native painter.
// The predicate is read only on the UI thread and dies with the owner property.
void drawProgressGlyph(ui::Widget&,ui::Graphics&,const Skin&,gfx::Rect,
                       std::function<bool()> active);
void verifyProgressGlyph(ui::Widget&,const Skin&);
void beginNativeSaveFeedback(ui::Widget&,gfx::Rect logicalBounds,std::function<void()> hidden);
void finishNativeSaveFeedback(ui::Widget&,bool succeeded);
void dismissNativeSaveFeedback(ui::Widget&);
bool nativeSaveFeedbackComplete(ui::Widget&);
gfx::Rect nativeSaveFeedbackBounds(ui::Widget&);
void drawNativeProgressTrack(ui::Widget&,ui::Graphics&,const Skin&,gfx::Rect,bool saving,bool complete=false);

}
