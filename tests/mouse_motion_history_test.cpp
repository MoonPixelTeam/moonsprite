#include "mouse_motion_history.h"
#include <stdexcept>
#include <iostream>
using namespace moon::mouse_history;
void require(bool ok){if(!ok)throw std::runtime_error("Mouse history order/boundary regression");}
int main(){
 Point values[]={{30,10,130},{25,15,125},{20,20,120},{15,15,115},{10,10,110},{0,0,100},{-1,0,90}};
 auto points=between(values,7,{0,0,100},{30,10,130});require(points.size()==4);require(points.front().x==10&&points.back().x==25);
 auto next=between(values,7,{20,20,120},{30,10,130});require(next.size()==1&&next.front().x==25);
 Point wrapped[]={{-100,10,3},{-105,15,1},{-110,20,0xfffffffdu}};
 auto wrap=between(wrapped,3,{-120,30,0xfffffffau},{-100,10,3});require(wrap.size()==2&&wrap.front().x==-110);
 require(between(values,7,{30,10,140},{30,10,130}).empty());require(between(values,0,{0,0,100},{30,10,130}).empty());
 // Sparse delivery cuts a curved stroke into chords. Recovered actual history
 // must retain the turn, never interpolate or invent positions.
 Point curve[]={{100,0,110},{92,38,109},{71,71,108},{38,92,107},{0,100,106},{-38,92,105},{-71,71,104},{-92,38,103},{-100,0,102}};
 auto recovered=between(curve,9,{-100,0,102},{100,0,110});require(recovered.size()==7&&recovered[3].y==100);
 std::cout<<"mouse_history_curves_order_bounds_wrap=pass\n";
}
