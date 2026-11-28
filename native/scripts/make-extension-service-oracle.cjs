const fs=require('node:fs'),path=require('node:path'),vm=require('node:vm');
const {stripTypeScriptTypes}=require('node:module');
const root=path.resolve(process.argv[2]),output=path.resolve(process.argv[3]);
if(!output.startsWith(path.join(root,'native','build')+path.sep))throw Error('Output outside native build');
const runtime=fs.readFileSync(path.join(root,'legacy/src/renderer/src/core/extension-runtime.ts'),'utf8');
const host=fs.readFileSync(path.join(root,'legacy/src/renderer/src/components/extensions/ExtensionRuntimeHost.tsx'),'utf8');
function section(source,start,end){const a=source.indexOf(start),b=source.indexOf(end,a);if(a<0||b<a)throw Error('Legacy boundary missing');return source.slice(a,b).replaceAll('export const ','const ');}
const code=[section(runtime,'export const EXTENSION_RUNTIME_METHOD_PERMISSIONS','const storagePrefix'),section(host,'const objectParams','interface FrameProps'),section(host,'async function handleRequest','export function ExtensionRuntimeHost')].join('\n');
let trace,fail;
const record=(kind,value)=>{trace.push({kind,value});if(fail)throw Error(kind+' failed');};
const context={useWorkspace:{getState:()=>({sessions:[],activeId:null,setMessage:value=>record('notify',value)})},navigator:{clipboard:{readText:async()=>{record('read','');return '月🌙\u0000\r\nend';},writeText:async value=>record('write',value)}},window:{moonSprite:{readExtensionRuntimeResource:async(owner,id)=>{record('resource',owner+':'+id);return new Uint8Array([0,127,128,255]);}}}};
vm.createContext(context);vm.runInContext(stripTypeScriptTypes(code)+'\nglobalThis.request=handleRequest;',context);
(async()=>{
 const cases=[];
 const common=[null,[],false,42,'text',{}, {extensionId:'spoof'}];
 const methods={
  'resources.read':['resources',[...common,...[null,4,[],{},'','missing','DATA','data'].map(resourceId=>({resourceId,extensionId:'spoof'}))]],
  'ui.notify':['ui',[...common,...[null,4,[],{},'','月🌙\u0000\r\nend','a'.repeat(499)+'🌙tail','b'.repeat(501)].map(message=>({message,level:'error'}))]],
  'notifications.show':['notifications',[...common,...['','月🌙','a'.repeat(499)+'🌙tail','b'.repeat(501)].map(message=>({message}))]],
  'ui.openSettings':['ui',[{},null]],
  'clipboard.readText':['clipboard',[{},null]],
  'clipboard.writeText':['clipboard',[...common,...[null,4,[],{},'','月🌙\u0000\r\nend','\ud800tail'].map(text=>({text}))]]
 };
 for(const [method,[permission,params]] of Object.entries(methods))for(const input of params)for(const allowed of [false,true])for(const failure of [false,true])for(const hasSettings of [false,true]){
  trace=[];fail=failure;let expected;
  try{expected={ok:true,result:await context.request({id:'ext',enabled:true,hasSettings,runtime:{resources:['data']}},allowed?[permission]:[],method,input,()=>{throw Error('unexpected Lua');},id=>record('settings',id))};}catch(error){expected={ok:false,error:error.message};}
  cases.push({method,permission,params:input,allowed,failure,hasSettings,expected,trace:[...trace]});
 }
 fs.mkdirSync(path.dirname(output),{recursive:true});fs.writeFileSync(output,JSON.stringify({cases}));console.log(cases.length+' actual legacy service requests captured');
})().catch(error=>{console.error(error);process.exitCode=1;});
