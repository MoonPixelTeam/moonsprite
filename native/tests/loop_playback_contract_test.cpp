#define NOMINMAX
#include "timeline_model.h"
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <roapi.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#ifdef GetObject
#undef GetObject
#endif
using namespace moon::timeline;
using namespace winrt::Windows::Data::Json;
int wmain(int argc,wchar_t** argv){const auto hr=RoInitialize(RO_INIT_MULTITHREADED);int failures=0;try{
 if(argc!=2)throw std::runtime_error("Expected oracle");std::ifstream in(std::filesystem::path(argv[1]),std::ios::binary);const std::string bytes{std::istreambuf_iterator<char>(in),{}};auto cases=JsonObject::Parse(winrt::to_hstring(bytes)).GetNamedArray(L"cases");if(cases.Size()!=144)throw std::runtime_error("Wrong count");
 for(const auto& value:cases){const auto row=value.GetObject();State state;const int disabled=int(row.GetNamedNumber(L"disabled"));for(int i=0;i<6;++i)state.frames.push_back({std::to_string(i),100,bool(disabled&(1<<i))});std::optional<int> repeats;if(row.GetNamedValue(L"repeats").ValueType()!=JsonValueType::Null)repeats=int(row.GetNamedNumber(L"repeats"));const auto parent=winrt::to_string(row.GetNamedString(L"parent")),child=winrt::to_string(row.GetNamedString(L"child"));state.loopSections={{"root",U"Root","0","5",parent,2},{"child",U"Child","1","3",child,repeats}};
 auto initial=loopPlaybackFrames(state,state.loopSections.front());bool playing=!initial.empty();std::string frame=playing?initial.front():"5";LoopPlayback playback{{"root",0,{}},{},false};const auto trace=row.GetNamedArray(L"trace");
 for(unsigned i=0;i<trace.Size();++i){auto expected=trace.GetAt(i).GetArray();if(std::stoi(frame)!=int(expected.GetAt(0).GetNumber())||playing!=expected.GetAt(1).GetBoolean()){std::cerr<<parent<<" / "<<child<<" repeats="<<repeats.value_or(0)<<" disabled="<<disabled<<" step="<<i<<" expected "<<expected.GetAt(0).GetNumber()<<","<<expected.GetAt(1).GetBoolean()<<" got "<<frame<<","<<playing<<"\n";++failures;break;}if(playing){auto step=advanceLoopPlayback(state,playback,frame);if(step.completed)playing=false;else frame=step.frameId;}}
 }
 if(!failures)std::cout<<"144 actual legacy nested playback traces passed\n";
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';failures=1;}if(SUCCEEDED(hr)){winrt::clear_factory_cache();RoUninitialize();}return failures?1:0;
}
