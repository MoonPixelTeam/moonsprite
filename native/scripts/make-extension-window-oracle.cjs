const fs=require('node:fs'),path=require('node:path'),vm=require('node:vm');
const {stripTypeScriptTypes}=require('node:module');const root=path.resolve(process.argv[2]),output=path.resolve(process.argv[3]);
if(!output.startsWith(path.join(root,'native','build')+path.sep))throw Error('Output outside native build');
const read=name=>fs.readFileSync(path.join(root,'legacy/src/renderer/src',name),'utf8'),host=read('components/extensions/ExtensionRuntimeHost.tsx'),runtime=read('core/extension-runtime.ts');
function section(source,start,end){const a=source.indexOf(start),b=source.indexOf(end,a);if(a<0||b<a)throw Error('Legacy boundary missing');return source.slice(a,b);}
const code=[section(runtime,'export const EXTENSION_RUNTIME_METHOD_PERMISSIONS','const storagePrefix'),read('components/extensions/extension-overlay-geometry.ts'),section(host,'const objectParams','interface FrameProps'),section(host,'async function handleRequest','export function ExtensionRuntimeHost'),'async function run(request){const extension={id:"window-case",name:"Extension name",runtime:{resources:["one","two"]}},permissions=allowed?["windows"]:[];',section(host,'      const handle = async () => {','      void handle()'),'return handle();}','globalThis.run=run;'].join('\n').replace(/\bexport\s+(?=(const|function|class)\b)/g,'');
const open=(id,presentation='overlay',options={})=>({method:'windows.open',params:{windowId:id,resourceId:'one',options:{presentation,...options}}}),close=params=>({method:'windows.close',params}),post=params=>({method:'windows.postMessage',params}),visible=params=>({method:'windows.setVisible',params});
const scenarios=[];
for(const presentation of ['overlay','dialog'])for(const raw of [undefined,null,false,0,true,[],{}])scenarios.push({allowed:true,steps:[open('',presentation),open('other'),open('native','native'),post(raw===undefined?{}:{windowId:raw,message:7}),visible({windowId:raw,visible:null}),close(raw===undefined?{}:{windowId:raw}),close({})]});
scenarios.push({allowed:true,steps:[open(''),open('other'),open('native','native'),close({windowId:''}),post({windowId:'',message:'late'}),close({windowId:''}),close({})]});
scenarios.push({allowed:true,steps:[open('shared','native'),open('shared','dialog',{title:12,component:'form'}),post({windowId:'shared',message:{value:'月🌙'}}),visible({windowId:'shared',visible:false}),close({windowId:'shared'}),post({windowId:'shared',message:'late embedded'}),close({})]});
scenarios.push({allowed:true,steps:[open('7'),{method:'windows.open',params:{windowId:7}},open('7','dialog'),open('same','dialog'),open('same'),post({windowId:'same'}),close({})]});
scenarios.push({allowed:true,steps:[...Array.from({length:16},(_,i)=>open('o'+i)),open('overflow'),open('o0','overlay',{x:-.5,width:1.5}),visible({windowId:'o0',visible:false}),close({windowId:'o0'}),open('new'),close({})]});
for(const x of [0.49999999999999994,.5,.5000000000000001,-.5,-.5000000000000001,-1.5,2147483647.4999998,-2147483648])scenarios.push({allowed:true,steps:[open('rounded','native',{x,y:x,width:32,height:2048}),close({})]});
for(const options of [{x:null,width:null},{x:'1',width:'32'},{transparent:false,focusable:true},{transparent:0,focusable:1},{x:-32768,width:8192,height:1},{x:32769},{width:0},{width:'2'}])scenarios.push({allowed:true,steps:[open('options','overlay',options),open('native','native',{x:'1',y:null}),close({})]});
for(const title of ['',0,false,[],{},['月',1],true])scenarios.push({allowed:true,steps:[open('dialog','dialog',{title,component:'form'}),post({windowId:'dialog',message:null}),close({})]});
scenarios.push({allowed:false,steps:[open('denied'),post({}),visible({}),close({})]});
(async()=>{
 const cases=[];
 for(const scenario of scenarios){const overlays={current:new Map()},embeddedWindowIds={current:new Set()},native=new Map(),messages=[];const context={allowed:scenario.allowed,overlays,embeddedWindowIds,dialog:null,setDialog:value=>{context.dialog=value;},updateOverlays:()=>{},onRunLuaScript:()=>{},onOpenSettings:()=>{},useWorkspace:{getState:()=>({sessions:[],activeId:null})},CustomEvent:class{constructor(type,options){this.type=type;this.detail=options.detail;}},window:{dispatchEvent:event=>{messages.push({id:event.detail.windowId,...(event.detail.message===undefined?{}:{message:event.detail.message})});},moonSprite:{
  // Platform side effects only: validation under test remains the actual TS
  // dispatcher. Native cases use valid Rust IDs/sizes and no actual WebView.
  showExtensionWindow:async(owner,id,resource,options)=>{const before=native.get(id);native.set(id,{id,resource:before?.resource??resource,...options,transparent:before?.transparent??options.transparent,focusable:before?.focusable??options.focusable,visible:true});},
  closeExtensionWindows:async(owner,id)=>{if(id===undefined)native.clear();else native.delete(id);},
  setExtensionWindowVisible:async(owner,id,visible)=>{if(!native.has(id))throw Error('扩展窗口不存在。');native.get(id).visible=visible;},
  emitExtensionWindowMessage:async(owner,id,message)=>{if(!native.has(id))throw Error('扩展窗口不存在。');messages.push({id,...(message===undefined?{}:{message})});}
 }}};
 vm.createContext(context);vm.runInContext(stripTypeScriptTypes(code),context);const steps=[];
 const snapshot=()=>({overlays:[...overlays.current.values()].map(v=>({id:v.windowId,resource:v.resourceId,...v.bounds,visible:v.visible})).sort((a,b)=>a.id<b.id?-1:a.id>b.id?1:0),dialog:context.dialog?{id:context.dialog.windowId,resource:context.dialog.resourceId,title:context.dialog.title,form:context.dialog.component==='form'}:null,native:[...native.values()].sort((a,b)=>a.id<b.id?-1:a.id>b.id?1:0)});
 for(const raw of scenario.steps){const request=JSON.parse(JSON.stringify(raw));messages.length=0;let expected;try{expected={ok:true,result:await context.run(request)};}catch(error){expected={ok:false,error:error.message};}steps.push({request,expected,state:structuredClone(snapshot()),messages:structuredClone(messages)});}cases.push({allowed:scenario.allowed,steps});
 }
 fs.mkdirSync(path.dirname(output),{recursive:true});fs.writeFileSync(output,JSON.stringify({cases}));console.log(cases.length+' actual legacy window routing scenarios captured');
})().catch(error=>{console.error(error);process.exitCode=1;});
