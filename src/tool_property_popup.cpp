#include "tool_property_popup.h"
#include "ui/graphics.h"
#include "ui/paint_event.h"
#include "ui/resize_event.h"
#include "ui_scale.h"
#include <algorithm>
namespace moon::editor {
ToolPropertyPopup::ToolPropertyPopup(const Skin& skin,const PixelFont& font,std::u32string title)

    :PixelDialog(skin,"",ui::PopupWindow::ClickBehavior::CloseOnClickInOtherWindow),skin_(skin),font_(font),title_(std::move(title)) {setAutoRemap(false);setWantFocus(false);setProperty(std::make_shared<ui::Property>("moonsprite.block-canvas-cursor"));}

void ToolPropertyPopup::place(ui::Widget* widget,gfx::Rect rect) {auto found=std::find_if(controls_.begin(),controls_.end(),[&](const auto& item){return item.first==widget;});if(found==controls_.end()){addChild(widget);controls_.push_back({widget,rect});}else found->second=rect;widget->setBounds(uiPhysical(rect).offset(bounds().origin()));}

void ToolPropertyPopup::onResize(ui::ResizeEvent& ev) {setBoundsQuietly(ev.bounds());for(auto& item:controls_)item.first->setBounds(uiPhysical(item.second).offset(bounds().origin()));}

gfx::Size ToolPropertyPopup::minimumDialogSize(int)const {const int inset=getProperty("moonsprite.popup.anchored-menu")?menuPopupContentInsets(skin_).left():DialogLayout::inset;int w=font_.measure(title_)+2*inset,h=title_.empty()?2*inset:DialogLayout::bodyTop+inset;for(const auto& item:controls_){if(item.first->hasFlags(ui::HIDDEN))continue;w=std::max(w,item.second.x2()+inset);h=std::max(h,item.second.y2()+inset);}return {w*uiScale,h*uiScale};}

void ToolPropertyPopup::paintDialogContents(ui::PaintEvent& ev) {auto& g=*ev.graphics();UiPaintScale scale(g);auto r=uiLogical(clientBounds());if(!title_.empty())drawDialogTitle(font_,g,r,title_);}
}
