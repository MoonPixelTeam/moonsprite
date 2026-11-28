#pragma once
#include "selection_transform.h"
namespace moon {
inline double selectionPropertyShearAngle(const SelectionTransform& t){return std::floor(std::atan((t.shearX!=0?t.shearX:t.shearY)/std::max(1.,t.shearX!=0?t.height:t.width))*1800/3.141592653589793+.5)/10;}
inline SelectionTransform selectionPropertyTarget(const SelectionTransform& source){auto t=source;t.quad.reset();if(source.legacyShear){const auto& p=*source.legacyShear;t.x=p[0];t.y=p[1];t.width=p[2];t.height=p[3];t.angle=p[4];t.shearX=p[5];t.shearY=p[6];t.flipOriginX=std::isfinite(p[7])?std::optional<double>(p[7]):std::nullopt;t.flipOriginY=std::isfinite(p[8])?std::optional<double>(p[8]):std::nullopt;}else{const double r=t.angle*3.141592653589793/180,dx=(std::cos(r)*t.shearX-std::sin(r)*t.shearY)/2,dy=(std::sin(r)*t.shearX+std::cos(r)*t.shearY)/2;t.x-=dx;t.y-=dy;if(t.flipOriginX)*t.flipOriginX-=dx;if(t.flipOriginY)*t.flipOriginY-=dy;}t.legacyShear.reset();return t;}
inline SelectionTransform selectionPropertyNative(SelectionTransform t){const auto legacy=std::array<double,9>{t.x,t.y,t.width,t.height,t.angle,t.shearX,t.shearY,t.flipOriginX.value_or(INFINITY),t.flipOriginY.value_or(INFINITY)};const double r=t.angle*3.141592653589793/180,dx=(std::cos(r)*t.shearX-std::sin(r)*t.shearY)/2,dy=(std::sin(r)*t.shearX+std::cos(r)*t.shearY)/2;t.x+=dx;t.y+=dy;if(t.flipOriginX)*t.flipOriginX+=dx;if(t.flipOriginY)*t.flipOriginY+=dy;t.legacyShear=std::make_shared<const std::array<double,9>>(legacy);return t;}
// selection-property-size.ts: signed dimensions move the edge farthest from pivot.
inline SelectionTransform selectionPropertyChange(const SelectionTransform& source,int field,double value,TransformPoint pivot,std::optional<double> ratio={}){
 const auto start=selectionPropertyTarget(source);auto t=start;constexpr double pi=3.141592653589793;
 auto finish=[&](SelectionTransform value){if(field!=5){const double angle=selectionPropertyShearAngle(start);value.shearX=std::abs(angle)<.0001?0:std::tan(std::clamp(angle,-89.,89.)*pi/180)*std::max(1.,value.height);value.shearY=0;}return selectionPropertyNative(value);};
 if(field<2){auto& at=field==0?t.x:t.y;auto& flip=field==0?t.flipOriginX:t.flipOriginY;const double next=std::floor(value+.5);if(flip)*flip+=next-at;at=next;return finish(t);}
 if(field==2||field==3){
  auto signedSize=[](double n){return (n<0?-1:1)*std::max(1.,std::floor(std::abs(n)+.5));};
  const bool width=field==2,height=field==3;const double sw=width?signedSize(value):ratio?(start.flipHorizontal?-1:1)*std::max(1.,std::floor(std::abs(value) * *ratio+.5)):start.width*(start.flipHorizontal?-1:1);
  const double sh=height?signedSize(value):ratio?(start.flipVertical?-1:1)*std::max(1.,std::floor(std::abs(value) / *ratio+.5)):start.height*(start.flipVertical?-1:1);
  const double sx=sw/(start.width*(start.flipHorizontal?-1:1)),sy=sh/(start.height*(start.flipVertical?-1:1)),r=start.angle*pi/180,c=std::cos(r),s=std::sin(r);
  const double ox=pivot.x-start.x-start.width/2,oy=pivot.y-start.y-start.height/2,px=start.width/2+ox*c+oy*s,py=start.height/2-ox*s+oy*c;const bool west=px>start.width/2,north=py>start.height/2,hasW=width||bool(ratio),hasH=height||bool(ratio);
  const double dx=hasW?(sx-1)*((west?0:start.width)-px):0,dy=hasH?(sy-1)*((north?0:start.height)-py):0;std::string handle;if(hasH)handle+=north?'n':'s';if(hasW)handle+=west?'w':'e';
  if(sx!=1||sy!=1){auto plain=start;plain.shearX=plain.shearY=0;t=resizeSelectionTransform(plain,{dx*c-dy*s,dx*s+dy*c},handle,false,false,true,pivot);}
  if(sx>0&&start.flipHorizontal&&start.flipOriginX)t.flipOriginX=t.x+(*start.flipOriginX-start.x)/start.width*t.width;
  if(sy>0&&start.flipVertical&&start.flipOriginY)t.flipOriginY=t.y+(*start.flipOriginY-start.y)/start.height*t.height;
  return finish(t);
 }
 if(field==4){const double next=std::floor(value*10+.5)/10,r=(next-start.angle)*pi/180,c=std::cos(r),s=std::sin(r),x=start.x+start.width/2-pivot.x,y=start.y+start.height/2-pivot.y;t.x=pivot.x+x*c-y*s-start.width/2;t.y=pivot.y+x*s+y*c-start.height/2;if(t.flipOriginX)*t.flipOriginX+=t.x-start.x;if(t.flipOriginY)*t.flipOriginY+=t.y-start.y;t.angle=next;return finish(t);}
 // workspace-commands-selection-properties.ts shear-angle patch, using existing
 // shearSelectionTransform decomposition and pivot-coordinate edge choice.
 const double angle=std::floor(std::clamp(value,-89.,89.)*10+.5)/10,desired=std::tan(angle*pi/180)*std::max(1.,t.height),current=t.shearX;
 const auto nativeStart=selectionPropertyNative(t);const auto a=transformPoint(nativeStart,0,0),b=transformPoint(nativeStart,1,0),d=transformPoint(nativeStart,0,1);const TransformPoint h{b.x-a.x,b.y-a.y},v{d.x-a.x,d.y-a.y};const double det=h.x*v.y-h.y*v.x,coordinate=std::abs(det)<1e-9?.5:(h.x*(pivot.y-a.y)-h.y*(pivot.x-a.x))/det;const char edge=coordinate<=.5?'s':'n';const double distance=(edge=='s'?1:0)-coordinate,length=std::hypot(h.x,h.y);
 if(std::abs(distance)<1e-9||length<1e-9){t.shearX=desired;t.shearY=0;return selectionPropertyNative(t);}
 const double amount=(desired-current)*distance;
 // Pointer shearing rounds its displacement; numeric properties must retain
 // fractions, as selection.ts::shearTransformedSelection does for this caller.
 auto coordinateAt=[&](TransformPoint p){return (h.x*(p.y-a.y)-h.y*(p.x-a.x))/det;};
 auto shift=[&](TransformPoint p){const double d=amount*(coordinateAt(p)-coordinate)/distance;return TransformPoint{p.x+d*h.x/length,p.y+d*h.y/length};};
 const auto na=shift(a),nb=shift(b),nd=shift(d);const TransformPoint nh{nb.x-na.x,nb.y-na.y},nv{nd.x-na.x,nd.y-na.y};const double w=std::hypot(nh.x,nh.y),c=nh.x/w,s=nh.y/w,height=-s*nv.x+c*nv.y;if(w<1||height<1)return source;t.width=w;t.height=height;t.angle=std::atan2(s,c)*180/pi;t.shearX=c*nv.x+s*nv.y;t.shearY=0;t.x=transformSnap(na.x+c*w/2-s*height/2-w/2);t.y=transformSnap(na.y+s*w/2+c*height/2-height/2);
 auto remap=[](double axis,double oldX,double oldSize,double newX,double newSize){return axis<=oldX+1e-9?newX:axis>=oldX+oldSize-1e-9?newX+newSize:newX+(axis-oldX)/oldSize*newSize;};if(start.flipHorizontal&&start.flipOriginX)t.flipOriginX=remap(*start.flipOriginX,start.x,start.width,t.x,t.width);if(start.flipVertical&&start.flipOriginY)t.flipOriginY=remap(*start.flipOriginY,start.y,start.height,t.y,t.height);
 if(std::abs(t.angle-start.angle)>1e-9){const double oldX=t.x,oldY=t.y,r=(start.angle-t.angle)*pi/180,x=t.x+t.width/2-pivot.x,y=t.y+t.height/2-pivot.y;t.x=pivot.x+x*std::cos(r)-y*std::sin(r)-t.width/2;t.y=pivot.y+x*std::sin(r)+y*std::cos(r)-t.height/2;if(t.flipOriginX)*t.flipOriginX+=t.x-oldX;if(t.flipOriginY)*t.flipOriginY+=t.y-oldY;t.angle=start.angle;}
 return selectionPropertyNative(t);
}
}
