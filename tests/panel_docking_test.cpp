#include "panel_docking.h"
#include "space_drag_scroll.h"
#include <sstream>
#include <stdexcept>
#include <iostream>
using namespace moon::panels;
static void checkAt(bool value,int line){if(!value)throw std::runtime_error("Panel docking regression at line "+std::to_string(line));}
#define check(...) checkAt((__VA_ARGS__),__LINE__)
int main(){
 try{
  // Exact legacy useSpaceDragScroll.test.ts inputs and expected results.
  using Drag=moon::SpaceDragScroll;
  auto p=Drag::position({80,50},{44,77},{120,90},{300,200});check(p.x==156 && p.y==63);
  p=Drag::position({20,20},{300,-300},{10,10},{100,80});check(p.x==0 && p.y==80);
  Drag drag;Drag::Position scroll{150,100},maximum{400,350};int measures=0;
  Drag::Target panTarget{[&]{return scroll;},[&]{++measures;return maximum;},[&](Drag::Position next){scroll=next;}};
  check(!drag.begin({200,100},false,true,false,panTarget));check(drag.begin({200,100},true,false,false,panTarget));measures=0;
  for(int i=0;i<1000;++i)drag.move({100,100});check(scroll.x==250 && measures==0);
  maximum={150,350};drag.resized();drag.move({0,100});check(scroll.x==150 && measures==1);check(drag.finish());check(!drag.move({300,100}));
  check(drag.begin({100,100},false,true,true,panTarget));drag.move({80,80});check(drag.finish() && scroll.y==120);
  maximum={};check(!drag.begin({100,100},true,false,false,panTarget));
  // legacy resizeFloatingPosition: responsive panel keeps its travel ratio,
  // commits each resized position and preserves explicit dimensions.
  check(resizeFloatingPosition({400,200,200,100},{0,0,1000,600},{0,0,600,400})==Rect{200,120,200,100});
  check(resizeFloatingPosition({-40,900,200,100},{0,0,1000,600},{0,0,600,400})==Rect{0,300,200,100});
  check(resizeFloatingPosition({10,12,1600,800},{0,0,900,600},{0,0,600,400})==Rect{0,0,1600,800});
  check(resizeFloatingPosition({40,20,200,100},{0,0,150,90},{0,0,600,400})==Rect{40,20,200,100});
  Model responsive;responsive.place(0,Dock::Floating,-1,true,false,{400,200,200,100});responsive.groups[responsive.groupOf(0)].floatingArea={0,0,1000,600};
  check(responsive.resizeFloating({0,0,1000,600},{0,0,600,400}));check(responsive.groups[responsive.groupOf(0)].floating==Rect{200,120,200,100});
  responsive.resizeFloating({0,0,600,400},{0,0,1000,600});check(responsive.groups[responsive.groupOf(0)].floating==Rect{400,200,200,100});
  responsive.resizeFloating({0,0,1000,600},{0,0,180,90});responsive.resizeFloating({0,0,180,90},{0,0,1000,600});check(responsive.groups[responsive.groupOf(0)].floating==Rect{0,0,200,100});
  Model m;Visibility visible{true,true,true,true};Rect area{20,38,820,429};
  auto initial=m.layout(area,visible);check(initial.panel[0].x==20&&initial.panel[2].y+initial.panel[2].h==467);
  m.place(1,Dock::Left,m.groupOf(0),true,true);check(m.groups.size()==columnCount-1&&m.groupOf(0)==m.groupOf(1));check(!m.shown(0,visible)&&m.shown(1,visible));
  auto grouped=m.layout(area,visible);check(grouped.panel[0]==grouped.panel[1]);m.select(0);check(m.shown(0,visible)&&!m.shown(1,visible));
  visible[0]=false;check(m.shown(1,visible));visible[0]=true;
  m.place(1,Dock::Right);check(m.groupOf(0)!=m.groupOf(1));check(m.layout(area,visible).canvas.w<grouped.canvas.w);
  visible[1]=false;check(m.layout(area,visible).canvas.w==grouped.canvas.w);visible[1]=true;
  m.place(3,Dock::Bottom,m.groupOf(2),false,false);auto bottom=m.layout(area,visible);check(bottom.panel[3].x<bottom.panel[2].x);check(bottom.panel[3].w==m.groups[m.groupOf(3)].width);
  auto geometry=m.layout(area,visible);auto r=geometry.panel[0];auto target=m.targetAt(r.x+10,r.y+8,2,geometry,area);check(target.merge&&target.group==m.groupOf(0));
  m.place(2,Dock::Floating,-1,true,false,{5000,-5000,210,160});auto clamped=m.layout(area,visible).panel[2];check(area.contains(clamped.x,clamped.y)&&clamped.x+clamped.w<=area.x+area.w);
  auto preferred=m.groups[m.groupOf(2)].floating;check(preferred.x==5000&&preferred.y==-5000);
  m.select(0);m.place(1,Dock::Left,m.groupOf(0),true,true);m.placeGroup(0,Dock::Right);check(m.groupOf(0)==m.groupOf(1)&&m.groups[m.groupOf(0)].dock==Dock::Right);
  auto& floater=m.groups[m.groupOf(2)];floater.floating={420,160,210,160};floater.floatingArea=area;auto full=m.layout(area,visible).panel[2];auto small=m.layout({20,38,600,329},visible).panel[2];check(small.x<full.x&&small.y<full.y&&small.w==full.w&&small.h==full.h);check(m.layout(area,visible).panel[2]==full);
  // User reference: tab insertion is ordered on either side, including same-group reorder.
  m.place(3,Dock::Right,m.groupOf(0),true,true,{200,90,220,180},0);
  check(m.groups[m.groupOf(0)].tabs.front()==3);
  m.place(1,Dock::Right,m.groupOf(0),true,true,{200,90,220,180},0);
  check(m.groups[m.groupOf(0)].tabs.front()==1 && m.groups[m.groupOf(0)].active==1);
  m.place(1,Dock::Right,m.groupOf(0),true,true,{200,90,220,180},3);
  check(m.groups[m.groupOf(0)].tabs.back()==1);
  auto splitModel=Model{};auto splitGeometry=splitModel.layout(area,visible);auto splitRect=splitGeometry.panel[1];
  auto split=splitModel.targetAt(splitRect.x+splitRect.w/2,splitRect.y+splitRect.h-2,0,splitGeometry,area);
  check(!split.merge && split.after && split.preview.w==splitRect.w && split.preview.h==splitRect.h/2);
  // A split-edge candidate must not swallow the visible target header.
  auto heading=splitModel.targetAt(splitRect.x+10,splitRect.y+8,0,splitGeometry,area,&split);
  check(heading.merge && heading.group==splitModel.groupOf(1));
  for(bool after:{false,true}){
   Model self;self.place(1,Dock::Left,self.groupOf(0),true,true);auto g=self.layout(area,visible);auto r=g.panel[1];
   auto t=self.targetAt(r.x+r.w/2,after?r.y+r.h-2:r.y+20,1,g,area);
   check(!t.merge && t.group==self.groupOf(1) && t.after==after);
   self.place(1,t.dock,t.group,t.after,t.merge);check(self.groupOf(0)!=self.groupOf(1));
   auto split=self.layout(area,visible);check(after?split.panel[1].y>split.panel[0].y:split.panel[1].y<split.panel[0].y);
  }
  Model screenModel;screenModel.place(0,Dock::Floating,-1,true,false,{0,0,116,90});
  screenModel.groups[screenModel.groupOf(0)].floatingArea={0,0,900,600};
  auto screen=screenModel.layout(area,visible,2,{0,0,900,600}).panel[0];check(screen.x==0 && screen.y==0 && screen.w==116 && screen.h==90);
  screenModel.groups[screenModel.groupOf(0)].floating={10,12,1600,800};screen=screenModel.layout(area,visible,2,{0,0,900,600}).panel[0];check(screen.w==1600 && screen.h==800);
  for(int width:{220,298,380,640})for(int height:{100,180,300}){
   Model compact;compact.place(1,Dock::Right);const Rect view{20,41,width,height};auto g=compact.layout(view,visible);
   check(g.canvas.x>=view.x && g.canvas.y>=view.y && g.canvas.x+g.canvas.w<=view.x+view.w && g.canvas.y+g.canvas.h<=view.y+view.h);
   check(g.panel[0].x+g.panel[0].w<=g.canvas.x && g.canvas.x+g.canvas.w<=g.panel[1].x);
   check(g.panel[1].x+g.panel[1].w<=view.x+view.w && g.panel[2].y>=g.canvas.y+g.canvas.h);
  }
  std::stringstream stored;m.write(stored);Model restored;check(restored.read(stored));std::stringstream roundtrip;restored.write(roundtrip);std::stringstream expected;m.write(expected);check(roundtrip.str()==expected.str());
  const auto before=roundtrip.str();std::stringstream invalid("panels-v1 1 120 140 109 .2 1\n0 0 1 140 20 50 180 120 4 0 1 1 3\n");check(!restored.read(invalid));std::stringstream unchanged;restored.write(unchanged);check(unchanged.str()==before);
  Model pickers;Visibility all{true,true,true,true,true,true,true,true};pickers.place(4,Dock::Left,pickers.groupOf(1),true,true);pickers.place(5,Dock::Left,pickers.groupOf(1),true,true);pickers.select(1);check(pickers.shown(1,all)&&!pickers.shown(4,all));pickers.place(4,Dock::Right);check(pickers.shown(1,all)&&pickers.shown(4,all));std::stringstream savedPickers;pickers.write(savedPickers);Model pickerCopy;check(pickerCopy.read(savedPickers)&&pickerCopy.groupOf(1)==pickerCopy.groupOf(5)&&pickerCopy.groupOf(4)!=pickerCopy.groupOf(1));
  std::stringstream oldLayout("panels-v3 1 120 140 109 .2 4\n0 0 2 140 200 90 220 180 1 0 0 0 0 0 0\n0 1 3 140 200 90 220 180 1 1 0 0 0 0 0\n2 2 1 300 200 90 220 180 1 2 0 0 0 0 0\n3 3 1 180 280 90 180 150 1 3 0 0 0 0 0\n");Model upgraded;check(upgraded.read(oldLayout));for(int id=0;id<columnCount;++id)check(upgraded.groupOf(id)>=0);
  // WorkspacePanels persistent square lock is a fixed measured extent, not
  // another proportional weight. Order preserves the anchored sibling edge.
  {Model locked;Visibility shown{};shown[0]=shown[1]=true;locked.custom=true;
   locked.groups[locked.groupOf(1)].lockedExtent=180;
   auto small=locked.layout({0,0,900,600},shown),large=locked.layout({0,0,900,900},shown);
   check(small.panel[1].h==180&&large.panel[1].h==180&&small.panel[0].h<large.panel[0].h);
   check(small.panel[1].y+small.panel[1].h==600&&large.panel[1].y+large.panel[1].h==900);
   shown[0]=false;check(locked.layout({0,0,900,600},shown).panel[1].h==180);shown[0]=true;
   std::stringstream text;locked.write(text);Model copy;check(copy.read(text)&&copy.groups[copy.groupOf(1)].lockedExtent==180);
   {std::istringstream latest(text.str());std::string line;std::getline(latest,line);line.replace(0,9,"panels-v4");std::stringstream old;old<<line<<'\n';while(std::getline(latest,line)){line.erase(line.find_last_of(' '));old<<line<<'\n';}Model previous;check(previous.read(old)&&previous.groups[previous.groupOf(1)].lockedExtent==0);}
   copy.releaseLockedExtents(Dock::Left);check(copy.groups[copy.groupOf(1)].lockedExtent==0&&copy.layout({0,0,900,900},shown).panel[1].h!=180);
   locked.place(1,Dock::Right);check(locked.groups[locked.groupOf(1)].lockedExtent==0);
   locked.place(1,Dock::Bottom);locked.groups[locked.groupOf(1)].lockedExtent=200;shown[2]=true;
   auto bottom=locked.layout({0,0,900,600},shown);check(bottom.panel[1].w==200&&bottom.panel[2].w>200);
   shown[2]=false;bottom=locked.layout({0,0,900,600},shown);check(bottom.panel[1].w==200&&bottom.panel[1].x==bottom.canvas.x);
   locked.releaseLockedExtents(Dock::Bottom);check(locked.layout({0,0,900,600},shown).panel[1].w>200);
  }
  {Model base;base.custom=true;Visibility visible{};for(int id:{2,8,9,11}){visible[id]=true;base.groups[base.groupOf(id)].dock=Dock::Bottom;base.groups[base.groupOf(id)].width=170;}
   const Rect area{0,0,1200,700};const auto initial=base.layout(area,visible,3);Model moved=base;
   moved.resizeBottomPair(base,initial,base.groupOf(8),base.groupOf(9),30);const auto after=moved.layout(area,visible,3);
   check(after.panel[8].w==initial.panel[8].w+30&&after.panel[9].w==initial.panel[9].w-30);
   check(after.panel[2].w==initial.panel[2].w&&after.panel[11].w==initial.panel[11].w);
   moved=base;moved.resizeBottomPair(base,initial,base.groupOf(2),base.groupOf(8),25);const auto main=moved.layout(area,visible,3);
   check(main.panel[2].w==initial.panel[2].w+25&&main.panel[8].w==initial.panel[8].w-25);
  }
  std::cout<<"Panel docking, groups, visibility, layout and persistence passed\n";return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
