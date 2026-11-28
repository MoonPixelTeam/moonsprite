#include "lua_script_runtime.h"
#include <iostream>
using namespace moon::script;
using namespace winrt::Windows::Data::Json;
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
template<class Work>void reject(Work work){bool rejected=false;try{work();}catch(...){rejected=true;}check(rejected,"Expected failed request");}
int main(int argc,char** argv){try{winrt::init_apartment();check(argc==2,"Fixture root required");
 auto root=std::filesystem::path(argv[1])/("worker-"+std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64()));std::filesystem::create_directories(root/"scripts");
 auto write=[&](const char* name,const char* source){std::ofstream file(root/"scripts"/name);file<<source;};
 const std::string context=R"({"documentId":"doc","documentName":"Test","documentWidth":2,"documentHeight":2,"documentFilePath":"","colorMode":"rgba","layerId":"layer","layerName":"Layer","layerWidth":2,"layerHeight":2,"layerOffsetX":0,"layerOffsetY":0,"layerOpacity":255,"layerVisible":true,"layerLocked":false,"layerFormat":"rgba","layerGroupId":null,"layerStackIndex":1,"frameNumber":1,"pixels":[0,0,0,0],"selection":null,"transparentColor":0,"foreground":4294967295,"background":4278190080})";
 write("draw.lua","app.transaction('draw',function() app.activeImage:drawPixel(0,0,app.pixelColor.rgba(10,20,30,255)) end)");
 // Unsupported native APIs fail before proxy mutation; created-layer placement remains real.
 write("compatibility-boundaries.lua",R"lua(
local function unsupported(fn, name)
 local ok,err=pcall(fn)
 assert(not ok and tostring(err):find('Unsupported native Lua API',1,true),name..': '..tostring(err))
end
local caps=app.getCompatibility()
assert(caps.policy=='explicit-native-subset-v1' and caps.baseline=='Aseprite 14fe117e853bd642672e72018166239506060cd4')
assert(caps.api['app.refresh']=='unsupported' and caps.api['Layer.stackIndex.set']=='host-global-stack-parent-clamp')
caps.api['app.refresh']='changed';assert(app.getCompatibility().api['app.refresh']=='unsupported')
assert(caps.api['Range.cels']=='active-layer-known-cels-only')
assert(caps.api['Layer.cels']=='invocation-known-cels-only' and caps.api['Layer.cel']=='invocation-known-cels-only')
caps.api['Range.cels']='all-layers';assert(app.getCompatibility().api['Range.cels']=='active-layer-known-cels-only')
unsupported(function() app.refresh() end,'refresh')
unsupported(function() app.command.Undo() end,'Undo')
unsupported(function() app.command.Redo() end,'Redo')
local dlg=Dialog('Compatibility boundary')
unsupported(function() dlg:newrow() end,'newrow')
unsupported(function() dlg:repaint() end,'repaint')
unsupported(function() return dlg.bounds end,'bounds')
local layer=app.activeLayer
local oldIndex,oldParent=layer.stackIndex,layer.parent
assert(layer.isContinuous==false and app.getCompatibility().api['Layer.isContinuous']=='host-auto-link')
assert(layer.stackIndex==oldIndex)
assert(layer.parent==nil and app.getCompatibility().api['Layer.parent.set']=='host-group-id-or-nil')
assert(layer.stackIndex==oldIndex and layer.parent==oldParent)
local ok=pcall(function() app.transaction(function() app.activeImage:drawPixel(0,0,0xff123456);app.command.Undo() end) end)
assert(not ok and app.activeImage:getPixel(0,0)==0)
assert(not pcall(function() app.useTool{tool='unsupported-tool',points={Point(0,0)}} end))
assert(not pcall(function() app.command.UnknownCommand() end))
print('explicit-native-subset-unsupported-requests-have-no-edits')
)lua");
 write("created-placement.lua",R"lua(
local layer=app.activeSprite:newLayer()
layer.stackIndex=1;layer.parent=nil
app.activeSprite:newCel(layer,1,Image(1,1),Point(0,0))
assert(layer.stackIndex==1 and layer.parent==nil)
)lua");
 write("capabilities.lua",R"lua(
local count=0
for module,capability in pairs(mse.capabilities) do
 local complete=true
 for _,method in ipairs(capability.methods) do
  local path=module..'.'..method.name
  local supported=true
  assert(method.implemented==supported,path)
  assert(mse.isSupported(path)==supported,path)
  assert(mse.isSupported('  mse.'..path..'  ')==supported,path)
  assert(type(mse[module][method.name])=='function',path)
  if not supported then complete=false; count=count+1 end
 end
 assert(capability.status==(complete and 'stable' or 'partial'),module)
end
assert(count==0)
assert(mse.isSupported("document.create") and mse.isSupported("io.export"))
assert(mse.isSupported("document.save") and mse.isSupported("io.save"))
assert(mse.isSupported("selection.transform"))
assert(mse.capabilities.selection.status=="stable")
assert(not mse.isSupported('missing.method'))
assert(not mse.isSupported('mse.io.missing'))
assert(mse.isSupported('mse.capabilities'))
assert(mse.isSupported('apiVersion'))
print('native-capabilities')
)lua");
 write("error.lua","error('worker-script-error')");write("budget.lua","while true do end");
 write("dialog.lua","local count=0; local dlg=Dialog('Worker'); dlg:button{id='apply',text='Apply',onclick=function() count=count+1; app.transaction('callback',function() app.activeImage:drawPixel(0,0,app.pixelColor.rgba(count,0,0,255)) end) end}; dlg:show{wait=false}");
 auto extension=root/"extensions"/"com.example";std::filesystem::create_directories(extension);
 {std::ofstream manifest(extension/"manifest.json");manifest<<R"({"schemaVersion":1,"id":"com.example","name":"Example","version":"1","entry":"main.lua","commands":[{"id":"run","name":"Run","entry":"command.lua"}]})";}
 {std::ofstream main(extension/"main.lua");main<<"print('extension-main')";std::ofstream command(extension/"command.lua");command<<"print('extension-command')";}
 Runtime runtime(root);
 auto listed=runtime.list();auto catalog=JsonObject::Parse(winrt::to_hstring(listed.get()));bool mainListed=false,commandListed=false;
 for(const auto& value:catalog.GetNamedArray(L"scripts")){auto entry=value.GetObject();const auto id=entry.GetNamedString(L"id");mainListed|=id==L"extension:com.example";commandListed|=id==L"extension:com.example:run";}
 check(mainListed&&commandListed&&std::filesystem::exists(root/"scripts"/"moon-phase.lua"),"Worker listing lost extension/seed");
 write("remove-owned.lua","print('temporary fixture')");auto removed=runtime.remove("remove-owned.lua");auto afterRemove=runtime.list();check(removed.get()=="null"&&!std::filesystem::exists(root/"scripts"/"remove-owned.lua"),"Worker removal failed");
 for(const auto& value:JsonObject::Parse(winrt::to_hstring(afterRemove.get())).GetNamedArray(L"scripts"))check(value.GetObject().GetNamedString(L"id")!=L"remove-owned.lua","FIFO listing preceded removal");
 reject([&]{runtime.remove("extension:com.example").get();});reject([&]{runtime.remove("../outside.lua").get();});check(!runtime.list().get().empty(),"Directory failure killed worker");
 auto capabilities=JsonObject::Parse(winrt::to_hstring(runtime.start("capabilities.lua",context).get()));check(capabilities.GetNamedArray(L"batches").Size()==0&&capabilities.GetNamedArray(L"output").Size()==1,"Native capability discovery must be complete and read only");
 auto boundaries=JsonObject::Parse(winrt::to_hstring(runtime.start("compatibility-boundaries.lua",context).get()));check(boundaries.GetNamedBoolean(L"finished")&&boundaries.GetNamedArray(L"batches").Size()==0&&boundaries.GetNamedArray(L"output").Size()==1,"Unsupported Lua requests mutated document batches");
 auto placement=JsonObject::Parse(winrt::to_hstring(runtime.start("created-placement.lua",context).get()));check(placement.GetNamedArray(L"createdLayers").Size()==1&&placement.GetNamedArray(L"createdLayers").GetObjectAt(0).GetNamedNumber(L"stackIndex")==1,"Created layer placement capability was removed");
 {const auto sample=std::filesystem::u8path(__FILE__).parent_path().parent_path()/"assets/examples/lua/native-subset.lua";std::ifstream input(sample);check(bool(input),"Missing bundled native Lua compatibility example");const std::string code(std::istreambuf_iterator<char>(input),{});write("native-subset-example.lua",code.c_str());const auto result=JsonObject::Parse(winrt::to_hstring(runtime.start("native-subset-example.lua",context).get()));check(result.GetNamedBoolean(L"finished")&&result.GetNamedArray(L"createdLayers").Size()==1,"Bundled native compatibility example did not create its layer");}
 auto draw=runtime.start("draw.lua",context);auto failure=runtime.start("error.lua",context);auto again=runtime.start("draw.lua",context);
 auto output=JsonObject::Parse(winrt::to_hstring(draw.get()));check(output.GetNamedBoolean(L"finished")&&output.GetNamedArray(L"batches").Size()==1,"Real worker transaction missing");reject([&]{failure.get();});check(!again.get().empty(),"Request failure killed worker");
 reject([&]{runtime.start("../draw.lua",context).get();});reject([&]{runtime.start("draw.lua","{").get();});reject([&]{runtime.start("budget.lua",context).get();});
 for(const auto& id:{"extension:com.example","extension:com.example:run"}){
  auto result=JsonObject::Parse(winrt::to_hstring(runtime.start(id,context).get()));check(result.GetNamedArray(L"output").Size()==1,"Extension source not executed");}
 moon::extension::RuntimeDirectory::setEnabled(root/"extensions","com.example",false);
 reject([&]{runtime.start("extension:com.example:run",context).get();});
 auto initial=JsonObject::Parse(winrt::to_hstring(runtime.start("dialog.lua",context).get()));check(!initial.GetNamedBoolean(L"finished"),"Dialog session lost");const auto session=winrt::to_string(initial.GetNamedString(L"sessionId"));auto dialog=initial.GetNamedArray(L"dialogs").GetObjectAt(0);JsonObject action;action.Insert(L"dialogId",dialog.GetNamedValue(L"id"));action.Insert(L"controlId",JsonValue::CreateStringValue(L"apply"));action.Insert(L"event",JsonValue::CreateStringValue(L"click"));action.Insert(L"values",JsonObject{});
 for(int count=1;count<=2;++count){auto result=JsonObject::Parse(winrt::to_hstring(runtime.dispatch(session,winrt::to_string(action.Stringify()),context).get()));auto change=result.GetNamedArray(L"batches").GetObjectAt(0).GetNamedArray(L"changes").GetObjectAt(0);check(change.GetNamedNumber(L"after")==double(0xff000000u+count),"Callback VM state/rebase lost");}
 check(runtime.close(session).get()=="null","Session close response");reject([&]{runtime.dispatch(session,winrt::to_string(action.Stringify()),context).get();});
 auto builtin=JsonObject::Parse(winrt::to_hstring(runtime.start("moon-phase.lua",context).get()));check(builtin.GetNamedArray(L"createdDocuments").Size()==1,"Original seeded example did not execute");
 auto pending=runtime.start("draw.lua",context);auto pendingList=runtime.list();runtime.shutdown();check(!pending.get().empty()&&!pendingList.get().empty(),"Shutdown dropped accepted request");runtime.shutdown();reject([&]{runtime.start("draw.lua",context);});reject([&]{runtime.list();});reject([&]{runtime.remove("draw.lua");});
 std::future<std::string> drained;{Runtime closing(root);drained=closing.start("draw.lua",context);}check(!drained.get().empty(),"Destructor discarded accepted request");
 std::cout<<"Lua worker source/session/budget/shutdown contracts passed\n";return 0;
 }catch(const std::exception& e){std::cerr<<e.what();return 1;}catch(const winrt::hresult_error& e){std::cerr<<winrt::to_string(e.message());return 1;}}
