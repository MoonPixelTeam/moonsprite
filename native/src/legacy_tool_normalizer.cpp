#include "legacy_tool_normalizer.h"
#include "quickjs.h"
#include <chrono>
#include <memory>
#include <stdexcept>
namespace moon::migration {
namespace {
struct Context {
 JSRuntime* runtime=nullptr;JSContext* context=nullptr;bool limited=false;
 std::chrono::steady_clock::time_point deadline=std::chrono::steady_clock::now()+std::chrono::seconds(2);
 static int interrupt(JSRuntime*,void* opaque){auto& state=*static_cast<Context*>(opaque);state.limited=std::chrono::steady_clock::now()>state.deadline;return state.limited;}
 Context(){runtime=JS_NewRuntime();if(!runtime)throw std::runtime_error("Cannot allocate tool import runtime");JS_SetMemoryLimit(runtime,64u*1024u*1024u);JS_SetMaxStackSize(runtime,512u*1024u);JS_SetInterruptHandler(runtime,interrupt,this);context=JS_NewContext(runtime);if(!context){JS_FreeRuntime(runtime);runtime=nullptr;throw std::runtime_error("Cannot allocate tool import context");}}
 ~Context(){if(context)JS_FreeContext(context);if(runtime)JS_FreeRuntime(runtime);}
 std::string error(){const auto value=JS_GetException(context);const char* text=JS_ToCString(context,value);std::string out=text?text:"Tool import JavaScript exception";if(text)JS_FreeCString(context,text);JS_FreeValue(context,value);return out;}
};
struct Value {JSContext* context;JSValue value;Value(JSContext* c,JSValue v):context(c),value(v){}~Value(){JS_FreeValue(context,value);}Value(const Value&)=delete;};
}
std::string normalizeLegacyToolSettings(const std::string& raw,const std::string& program,const char* entry){
 if(raw.size()>16u*1024u*1024u||program.size()>1024u*1024u)throw std::runtime_error("Tool import input exceeds native budget");
 Context state;auto* c=state.context;
 Value evaluated(c,JS_Eval(c,program.data(),program.size(),"legacy-tool-settings-normalizer.js",JS_EVAL_TYPE_GLOBAL));if(JS_IsException(evaluated.value))throw std::runtime_error(state.error());
 Value global(c,JS_GetGlobalObject(c)),function(c,JS_GetPropertyStr(c,global.value,entry)),input(c,JS_NewStringLen(c,raw.data(),raw.size()));
 if(JS_IsException(function.value)||JS_IsException(input.value)||!JS_IsFunction(c,function.value))throw std::runtime_error("Tool import normalizer unavailable");
 Value result(c,JS_Call(c,function.value,JS_UNDEFINED,1,&input.value));if(state.limited)throw std::runtime_error("Legacy tool normalization exceeded deadline; original retained");if(JS_IsException(result.value))throw std::runtime_error(state.error());
 size_t size=0;const char* text=JS_ToCStringLen(c,&size,result.value);if(!text)throw std::runtime_error(state.error());std::string output(text,size);JS_FreeCString(c,text);return output;
}
}
