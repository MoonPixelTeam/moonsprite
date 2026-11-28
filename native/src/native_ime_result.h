#pragma once
#include <functional>
#include <string>
#include <utility>
namespace moon {
// Platform-neutral sink installed by the existing UI owner. The Windows
// adapter posts a whole committed result through laf's existing callback FIFO.
using ImeResultSink=std::function<void(void*,std::u32string)>;
inline ImeResultSink nativeImeResultSink;
inline std::u32string imeResultCodepoints(const std::wstring& text){
 std::u32string result;result.reserve(text.size());
 for(std::size_t i=0;i<text.size();++i){auto cp=char32_t(text[i]);
  if(cp>=0xd800&&cp<=0xdbff&&i+1<text.size()&&text[i+1]>=0xdc00&&text[i+1]<=0xdfff)
   cp=0x10000+((cp-0xd800)<<10)+(char32_t(text[++i])-0xdc00);
  else if(cp>=0xd800&&cp<=0xdfff)cp=0xfffd;
  result.push_back(cp);
 }return result;
}
class ImeResultBinding {
 ImeResultSink previous_;
public:
 explicit ImeResultBinding(ImeResultSink sink):previous_(std::move(nativeImeResultSink)){nativeImeResultSink=std::move(sink);}
 ~ImeResultBinding(){nativeImeResultSink=std::move(previous_);}
 ImeResultBinding(const ImeResultBinding&)=delete;
 ImeResultBinding& operator=(const ImeResultBinding&)=delete;
};
}
