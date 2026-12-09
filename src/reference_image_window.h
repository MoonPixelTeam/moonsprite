#pragma once
#include "reference_image_panel.h"
namespace moon {
class ReferenceImageWindow final:public PixelPopupWindow {
 const Skin& skin_;
 const PixelFont& font_;PixelButton* close_;ReferenceImagePanel* panel_;std::function<ReferenceSession&()> session_;std::string id_;bool closed_=false;
 void dismiss(){if(closed_)return;closed_=true;panel_->releaseDisplayCaches();session_().closeWindow(id_);closeWindow(nullptr);if(changed)changed();}
public:
 std::function<void()> changed;
 ReferenceImageWindow(const PixelFont& font,const Skin& skin,const Skin& icons,Document& document,std::function<ReferenceSession&()> session,const std::string& id)
 :PixelPopupWindow(skin,"column_frame","",ClickBehavior::DoNothingOnClick,EnterBehavior::DoNothingOnEnter),skin_(skin),font_(font),session_(std::move(session)),id_(id){setAutoRemap(false);setWantFocus(true);close_=new PixelButton(font,skin,U"",[this]{dismiss();});close_->iconSkin=&icons;close_->icon="close";close_->skinStyle="icon_button";close_->columnHeaderAction=true;panel_=new ReferenceImagePanel(font,skin,icons,document,session_,id);addChild(panel_);addChild(close_);}
 gfx::Rect closeBounds()const{return close_->bounds();}
 ReferenceImagePanel& panel(){return *panel_;}const std::string& id()const{return id_;}bool closed()const{return closed_;}
 bool onProcessMessage(ui::Message* msg)override{if(msg->type()==ui::kCloseMessage){if(!closed_){closed_=true;panel_->releaseDisplayCaches();session_().closeWindow(id_);}return PixelPopupWindow::onProcessMessage(msg);}if((msg->type()==ui::kKeyDownMessage&&static_cast<ui::KeyMessage*>(msg)->scancode()==ui::kKeyEsc)){dismiss();return true;}return PixelPopupWindow::onProcessMessage(msg);}
 gfx::Size minimumDialogSize(int)const override{return {150*uiScale,120*uiScale};}
 void onResize(ui::ResizeEvent& ev)override{setBoundsQuietly(ev.bounds());ColumnChrome::layoutHeaderButton(close_,bounds());const auto r=bounds();const auto logical=uiLogical(clientBounds());const auto body=uiPhysical(ColumnChrome::workspaceBounds(logical)).offset(r.origin());const int toolbar=(UiSpacing::iconSize+3*(UiSpacing::iconSize-1))*uiScale;const auto close=close_->bounds();panel_->setChromeBounds({close.x-UiSpacing::related*uiScale-toolbar,close.y,toolbar,close.h},body);if(children().front()!=close_)moveChildTo(close_,children().front());}
 void onPaint(ui::PaintEvent& ev)override{auto& g=*ev.graphics();UiPaintScale paint(g);const auto r=uiLogical(clientBounds());ColumnChrome::paint(skin_,g,r);const auto actions=panel_->headerActions();const int end=actions.front()->bounds().x-bounds().x;g.saveClip();g.clipRect({0,0,std::max(0,end/uiScale-UiSpacing::related),ColumnChrome::headerHeight});ColumnChrome::drawTitle(skin_,font_,g,r,panel_->referenceTitle());g.restoreClip();}

};
}
