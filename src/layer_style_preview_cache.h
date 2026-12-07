#pragma once
#include "document.h"
#include <memory>
#include <vector>
namespace moon {
// One completed, immutable display result; publication happens on the UI
// thread only. Revision matching prevents reuse after edits/undo or tab changes.
struct LayerStylePreviewCache {
 struct Tile {int y=0,width=0,height=0;std::vector<Pixel> pixels;};
 struct Progressive {
  std::uint64_t identity=0,revision=0,documentRevision=0;
  std::string frame;
  std::vector<std::shared_ptr<const Tile>> tiles;
  bool matches(const Document& doc)const{return identity==doc.identity()&&revision==doc.contentRevision()&&documentRevision==doc.revision()&&frame==doc.frame().id;}
 };
 std::uint64_t identity=0,revision=0,documentRevision=0;
 std::string frame;
 std::shared_ptr<const std::vector<Pixel>> pixels;
 inline static thread_local std::shared_ptr<LayerStylePreviewCache> current;
 inline static thread_local std::shared_ptr<Progressive> progressive;
 static const std::vector<Pixel>* find(const Document& doc){
  const auto& c=current;
  return c&&c->identity==doc.identity()&&c->revision==doc.contentRevision()&&c->documentRevision==doc.revision()&&c->frame==doc.frame().id&&c->pixels&&c->pixels->size()==std::size_t(doc.width())*doc.height()?c->pixels.get():nullptr;
 }
};
}
