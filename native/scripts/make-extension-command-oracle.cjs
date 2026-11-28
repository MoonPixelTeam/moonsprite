// Execute the actual legacy dispatcher and command routing, with host effects recorded.
const fs=require('node:fs'),path=require('node:path'),vm=require('node:vm');
const {stripTypeScriptTypes}=require('node:module');
const root=path.resolve(process.argv[2]),output=path.resolve(process.argv[3]);
if(!output.startsWith(path.join(root,'native','build')+path.sep))throw Error('Output outside native build');
const runtime=fs.readFileSync(path.join(root,'legacy/src/renderer/src/core/extension-runtime.ts'),'utf8');
const host=fs.readFileSync(path.join(root,'legacy/src/renderer/src/components/extensions/ExtensionRuntimeHost.tsx'),'utf8');
function section(source,start,end){const a=source.indexOf(start),b=end?source.indexOf(end,a):source.length;if(a<0||b<a)throw Error('Legacy boundary missing');return source.slice(a,b).replaceAll('export const ','const ');}
const code=[section(runtime,'export const EXTENSION_RUNTIME_METHOD_PERMISSIONS','const storagePrefix'),section(runtime,'export const executeExtensionCommand'),section(host,'const objectParams','interface FrameProps'),section(host,'async function handleRequest','export function ExtensionRuntimeHost')].join('\n');
let live,trace,fail;
const record=(kind,value)=>{trace.push(kind+':'+value);if(fail===kind)throw Error(kind+' failed');};
const context={useWorkspace:{getState:()=>({sessions:[],activeId:null})},dispatchExtensionRuntimeCommand:(id,command,event)=>{if(!live)return false;record('runtime',id+':'+command+':'+event);return true;}};
vm.createContext(context);vm.runInContext(stripTypeScriptTypes(code)+'\nglobalThis.request=handleRequest;',context);
(async()=>{
 const cases=[];
 const commands=[{id:'run',handler:'lua',runtimeEvent:'event',opensSettings:true},{id:'run',handler:'runtime',runtimeEvent:'event',opensSettings:true},{id:'run',handler:'runtime',runtimeEvent:'',opensSettings:true},{id:'run',handler:'runtime',runtimeEvent:'',opensSettings:false},{id:'',handler:'runtime',runtimeEvent:'empty',opensSettings:false}];
 const params=[{},null,[],false,42,'run',{commandId:null},{commandId:3},{commandId:false},{commandId:[]},{commandId:{}},{commandId:'missing'},{commandId:'RUN'},{commandId:'run'},{commandId:''}];
 for(const command of commands)for(const hasSettings of [false,true])for(const registered of [false,true])for(const allowed of [false,true])for(const failure of ['', 'lua','runtime','settings'])for(const input of params){
  live=registered;fail=failure;trace=[];let expected;
  try{expected={ok:true,result:await context.request({id:'ext',enabled:true,hasSettings,commands:[command]},allowed?['commands']:[],'commands.execute',input,id=>record('lua',id),id=>record('settings',id))};}catch(error){expected={ok:false,error:error.message};}
  cases.push({command,hasSettings,registered,allowed,failure,params:input,expected,trace:[...trace]});
 }
 fs.mkdirSync(path.dirname(output),{recursive:true});fs.writeFileSync(output,JSON.stringify({cases}));console.log(cases.length+' actual legacy command requests captured');
})().catch(error=>{console.error(error);process.exitCode=1;});
