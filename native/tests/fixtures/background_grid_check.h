#pragma once
#include "background_preset_grid.h"
#include "ui_frame_capture.h"
#include "os/surface.h"
#include <fstream>
namespace moon {
inline void checkBackgroundPresetGrid(const PixelFont& font,const Skin& skin,const std::filesystem::path& output){
 auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
 std::filesystem::create_directories(output);std::ofstream(output/"test-owned.marker")<<"Background preset offscreen surfaces; no native window or user files";
 timeline::Surface tile;tile.width=tile.height=2;tile.pixels={0xff214365,0xff87a9cb,0xff123456,0xffabcdef};
 const auto repeated=backgroundPresetPreview(tile,7,5);for(int y=0;y<5;++y)for(int x=0;x<7;++x)check(repeated[y*7+x]==tile.pixels[(y%2)*2+x%2],"Preview stretched instead of repeating 100% tile pixels");
 unsigned pixels=0;
 for(int scale:{1,2}){
  uiScale=scale;
  for(const auto origin:{gfx::Point(13,17),gfx::Point(71,93),gfx::Point(-1,5)})for(bool hover:{false,true}){
   const gfx::Rect border(origin.x,origin.y,82*scale,96*scale);const auto material=skin.selectionMaterialBounds(border);
   auto image=os::instance()->makeRgbaSurface(512,512);image->clear();
   const gfx::Point paintOrigin(7,9);{ui::Graphics g(nullptr,image,paintOrigin.x,paintOrigin.y);drawBackgroundPresetSelection(g,skin,border,paintOrigin,hover);}
   BackgroundPresetCard card(font,skin,U"Alpha",tile,[]{});card.frame(border);
   os::SurfaceLock lock(image.get());bool outside=false;
   for(int y=std::max(0,material.y-1);y<material.y2()+1;++y)for(int x=std::max(0,material.x-1);x<material.x2()+1;++x){
    const bool ink=gfx::geta(image->getPixel(x,y))!=0;check(card.borderHit({x,y})==ink,"Preset selection rendered alpha/hit mismatch");outside|=ink&&!border.contains(gfx::Point(x,y));++pixels;
   }
   check(outside&&!card.borderHit(border.center()),"Selection must hit visible outer border and exclude transparent center");
   check(card.activationContains(border.center()),"Card body must remain separately selectable");card.paletteViewport=[border]{return gfx::Rect(border.x,border.y,1,1);};check(!card.activationContains(border.center()),"Clipped-away card pixels must not activate");
  }
  BackgroundPresetGrid grid(font,skin);ui::Manager::getDefault()->addChild(&grid);grid.setBounds({13,17,360*scale,200*scale});
  std::vector<std::string> ids;std::vector<std::u32string> names;std::vector<timeline::Surface> tiles;
  for(int i=0;i<21;++i){ids.push_back(std::to_string(i));names.push_back(i?U"Test preset with a long name":U"Solid");if(i)tiles.push_back(tile);else{timeline::Surface solid;solid.width=solid.height=1;solid.pixels={0xffe4e4e4};tiles.push_back(std::move(solid));}}
  grid.setItems(ids,names,tiles,0);int chosen=-1;grid.changed=[&](int i){chosen=i;};
  std::vector<BackgroundPresetCard*> cards;for(auto widget:grid.children())if(auto card=dynamic_cast<BackgroundPresetCard*>(widget))cards.push_back(card);
  check(cards.size()==21&&cards[0]->frame().w>=82*scale&&cards[1]->frame().y==cards[0]->frame().y,"Native preset auto-fill grid geometry");
  cards[1]->Click();check(chosen==1,"Actual native card click selection callback");
  auto image=os::instance()->makeRgbaSurface(390*scale,235*scale);image->clear();
  {ui::Graphics g(image);g.fillRect(skin["background"],{0,0,image->width(),image->height()});}
  for(auto widget:grid.children()){
   ui::Graphics g(nullptr,image,widget->bounds().x,widget->bounds().y);ui::PaintEvent paint(widget,&g);
   if(auto card=dynamic_cast<BackgroundPresetCard*>(widget))card->onPaint(paint);else if(auto bar=dynamic_cast<PixelScrollBar*>(widget);bar&&bar->isVisible())bar->onPaint(paint);
  }
  writeSmokeFrame(image.get(),output/("presets-"+std::to_string(scale)+"x.bmp"));
  const auto before=cards[0]->frame();ui::MouseMessage wheel(ui::kMouseWheelMessage,os::PointerType::Mouse,ui::kButtonNone,ui::kKeyNoneModifier,{30,40},{0,3});grid.onProcessMessage(&wheel);
  check(cards[0]->frame().y<before.y,"Preset grid wheel scrolling");
  // Keyboard focus uses native buttons, with the focused card scrolled into view.
  cards.back()->focusCard();check(grid.bounds().contains(cards.back()->frame().center()),"Offscreen native button focus does not reveal card");
 }
 uiScale=2;std::ofstream(output/"result.json")<<"{\"scales\":[1,2],\"materialPixels\":"<<pixels<<",\"repeatPixels\":true,\"actualCardClick\":true,\"scrollAndFocusReveal\":true,\"nativeWindowsCreated\":0}\n";
}
}
