#pragma once
#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <unordered_map>

namespace moon {
// Legacy tools-brush claimBrushCoverage uses sparse Uint16 chunks per ink key.
// This bounded, input-local memo retains the authoritative native map so that
// history, cancellation and the unsupported paths keep their original state.
class StrokeCoverageCache {
  using Map=std::unordered_map<std::uint64_t,int>;
  using Page=std::array<std::uint16_t,256>;
  Map& coverage_;
  std::uint32_t source_;
  std::size_t limit_;
  std::unordered_map<std::uint32_t,std::unique_ptr<Page>> pages_;
  Page* last_=nullptr;
  std::uint32_t lastIndex_=0;
public:
  StrokeCoverageCache(Map& coverage,std::uint32_t source,std::size_t limit=512):coverage_(coverage),source_(source),limit_(limit) {}
  void clear(){if(!pages_.empty())pages_.clear();last_=nullptr;}
  std::size_t allocatedPages()const{return pages_.size();}
  bool claim(std::uint64_t index,int amount,bool replaceEqual){
    assert(amount>=0&&amount<=255);
    // Match the native packed key's existing32-bit pixel-index semantics.
    const auto pixel=std::uint32_t(index),pageIndex=pixel>>8;
    const auto key=(std::uint64_t(pixel)<<32)|source_;
    if(!last_||lastIndex_!=pageIndex){
      auto page=pages_.find(pageIndex);last_=nullptr;lastIndex_=pageIndex;
      if(page!=pages_.end())last_=page->second.get();
      else if(pages_.size()<limit_){auto next=std::make_unique<Page>();last_=pages_.emplace(pageIndex,std::move(next)).first->second.get();}
    }
    auto* slot=last_?&(*last_)[pixel&255]:nullptr;
    auto found=coverage_.end();int previous;
    if(slot&&*slot)previous=int(*slot)-2;
    else {found=coverage_.find(key);previous=found==coverage_.end()?-1:found->second;if(slot)*slot=std::uint16_t(previous+2);}
    if(previous>amount||(previous==amount&&!replaceEqual))return false;
    if(previous!=amount){
      if(found!=coverage_.end())found->second=amount;else coverage_[key]=amount;
      if(slot)*slot=std::uint16_t(amount+2);
    }
    return true;
  }
};
}
