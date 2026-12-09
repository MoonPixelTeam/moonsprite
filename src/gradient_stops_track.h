#pragma once
#include "native_widgets.h"
#include "gradient_model.h"
#include "ui_scale.h"
#include "ui/message.h"
#include "ui/graphics.h"
#include "ui/paint_event.h"
#include <algorithm>
#include <cmath>
namespace moon::editor {
using namespace moon;
// GradientStopsEditor pointer capture/ordered identity, ported to laf.

// Shared by the gradient tool, adjustment dialogs and layer styles.
inline void moveGradientStop(std::vector<GradientStop>& stops,int& selected,double position,double swapPosition){
 position=std::clamp(position,0.0,1.0);
 auto& stop=stops[selected];
 if(position==stop.position)return;
 // Interior edits normally stay between the same neighbors.
 if(position>0&&position<1&&
    (selected==0||stops[selected-1].position<=position)&&
    (selected+1==int(stops.size())||position<=stops[selected+1].position)){
  stop.position=position;
  return;
 }
 if(position==0||position==1)
  for(auto& other:stops)
   if(&other!=&stop&&other.position==position)other.position=swapPosition;
 stop.position=position;
 const auto selectedPosition=stops.begin()+selected;
 const auto earlier=std::count_if(stops.begin(),selectedPosition,[&](auto other){return other.position<=position;});
 const auto later=std::count_if(selectedPosition+1,stops.end(),[&](auto other){return other.position<position;});
 std::stable_sort(stops.begin(),stops.end(),[](auto a,auto b){return a.position<b.position;});
 selected=int(earlier+later);
}

inline void insertGradientStop(std::vector<GradientStop>& stops,int& selected,double position,
                               std::vector<GradientStop>::iterator before){
 GradientSpec spec;
 spec.stops=stops;
 const auto color=GradientSampler(std::move(spec)).forAmount(position,0,0);
 const auto index=int(before-stops.begin());
 stops.insert(before,{position,color});
 selected=index;
}

inline bool addGradientStopInLargestGap(std::vector<GradientStop>& stops,int& selected){
 auto before=stops.end();
 double gap=-1;
 for(std::size_t i=1;i<stops.size();++i){
  const double span=stops[i].position-stops[i-1].position;
  if(span>gap){gap=span;before=stops.begin()+i;}
 }
 if(gap<.002)return false;
 const auto position=std::clamp(((before-1)->position+before->position)/2,.001,.999);
 insertGradientStop(stops,selected,position,before);
 return true;
}

inline bool removeGradientStop(std::vector<GradientStop>& stops,int& selected){
 if(stops.size()<=2)return false;
 stops.erase(stops.begin()+selected);
 selected=std::max(0,selected-1);
 return true;
}

inline void resetGradientStops(std::vector<GradientStop>& stops,int& selected,
                               std::uint32_t first,std::uint32_t last){
 stops={{0,first},{1,last}};
 selected=0;
}

inline void reverseGradientStops(std::vector<GradientStop>& stops,int& selected){
 for(auto& stop:stops)stop.position=1-stop.position;
 std::reverse(stops.begin(),stops.end());
 selected=int(stops.size())-1-selected;
}

class GradientStopsTrack : public ui::Widget {

 const Skin& icons_;bool dragging_=false,moved_=false,remove_=false;gfx::Point press_;double original_=0;

public:

 std::vector<GradientStop>* stops=nullptr;int* selected=nullptr;std::function<void()> changed,activateColor;

 void cancelDrag(){dragging_=moved_=remove_=false;if(hasCapture())releaseMouse();invalidate();}
 ~GradientStopsTrack(){if(hasCapture())releaseMouse();}
 explicit GradientStopsTrack(const Skin& icons):ui::Widget(ui::kGenericWidget),icons_(icons){setTransparent(true);}

 void onPaint(ui::PaintEvent& ev)override{
  if(!stops||stops->size()<2||!selected)return;
  auto& g=*ev.graphics();UiPaintScale scale(g);const auto r=uiLogical(clientBounds());
  GradientSpec s;s.stops=*stops;GradientSampler sampler(s);
  constexpr int centerOffset=5, markerWidth=11;
  const int span=std::max(1,r.w-markerWidth);
  for(int x=centerOffset;x<r.w-centerOffset;++x){
   const auto c=sampler.forAmount(double(x-centerOffset)/span,0,0);
   g.fillRect(gfx::rgba(c&255,(c>>8)&255,(c>>16)&255,c>>24),{x,0,1,3});
  }
  auto drawStop=[&](int i){
   const auto& stop=(*stops)[i];const int x=gradientRound(stop.position*span);
   // The rasterized legacy SVG supplies the 11×16 silhouette; its dynamic
   // color path is transparent in the PNG and is filled with the stop RGBA.
   const int opacity=remove_&&i==*selected?115:255;
   g.fillRect(gfx::rgba(stop.color&255,(stop.color>>8)&255,(stop.color>>16)&255,(stop.color>>24)*opacity/255),{x+1,9,9,9});
   icons_.draw(g,"gradient-stop",{x,3,markerWidth,16},true,opacity);
  };
  for(int i=0;i<int(stops->size());++i)if(i!=*selected)drawStop(i);
  if(*selected>=0&&*selected<int(stops->size())){
   drawStop(*selected);
   if(!remove_&&r.h>19){
    const auto color=icons_.assets.colors.count("accent")?icons_["accent"]:gfx::rgba(41,121,255,255);
    g.fillRect(color,{gradientRound((*stops)[*selected].position*span),19,markerWidth,1});
   }
  }
 }

 bool onProcessMessage(ui::Message* msg)override{if(msg->type()==ui::kFocusLeaveMessage||!isEnabled())cancelDrag();if(!stops || !selected || !isEnabled())return ui::Widget::onProcessMessage(msg);if(dragging_ && !hasCapture()){dragging_=moved_=remove_=false;}if(msg->type()!=ui::kMouseDownMessage && msg->type()!=ui::kDoubleClickMessage && msg->type()!=ui::kMouseMoveMessage && msg->type()!=ui::kMouseUpMessage)return ui::Widget::onProcessMessage(msg);const auto mouse=static_cast<ui::MouseMessage*>(msg);if(msg->type()==ui::kDoubleClickMessage){if(!mouse->left())return true;int hit=-1;for(int i=0;i<int(stops->size());++i){const int x=bounds().x+gradientRound((*stops)[i].position*(bounds().w/uiScale-11))*uiScale;if(gfx::Rect(x,bounds().y+3*uiScale,11*uiScale,16*uiScale).contains(mouse->position()))hit=i;}if(hit>=0){dragging_=moved_=remove_=false;if(hasCapture())releaseMouse();*selected=hit;if(changed)changed();if(activateColor)activateColor();}return true;}auto position=[&]{return std::clamp(double(mouse->position().x-bounds().x-5*uiScale)/std::max(1,bounds().w-11*uiScale),0.0,1.0);};

  if(msg->type()==ui::kMouseDownMessage && mouse->left()){int hit=-1;double distance=12*uiScale;for(int i=0;i<int(stops->size());++i){const double d=std::abs(mouse->position().x-(bounds().x+((*stops)[i].position*(bounds().w-11*uiScale)+5*uiScale)));if(d<distance){distance=d;hit=i;}}if(hit<0){const double p=std::clamp(position(),.001,.999);auto right=std::find_if(stops->begin(),stops->end(),[&](auto s){return s.position>=p;});if(right!=stops->end() && right!=stops->begin() && right->position-(right-1)->position>=.002){insertGradientStop(*stops,*selected,p,right);if(changed)changed();}return true;}*selected=hit;original_=(*stops)[hit].position;press_=mouse->position();dragging_=true;moved_=remove_=false;captureMouse();if(changed)changed();return true;}

  if(dragging_){if(msg->type()==ui::kMouseMoveMessage){if(mouse->button()==ui::kButtonNone){dragging_=moved_=remove_=false;if(hasCapture())releaseMouse();invalidate();return true;}if(!moved_ && std::hypot(double(mouse->position().x-press_.x),double(mouse->position().y-press_.y))<5*uiScale)return true;moved_=true;remove_=stops->size()>2 && mouse->position().y>bounds().y2()+24*uiScale;if(!remove_)moveGradientStop(*stops,*selected,position(),original_);if(changed)changed();invalidate();}else if(msg->type()==ui::kMouseUpMessage){if(remove_&&removeGradientStop(*stops,*selected)&&changed)changed();dragging_=moved_=remove_=false;releaseMouse();invalidate();}return true;}return ui::Widget::onProcessMessage(msg);

 }

};

}
