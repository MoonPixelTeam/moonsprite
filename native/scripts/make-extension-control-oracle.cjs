const fs=require('node:fs'),path=require('node:path'),vm=require('node:vm');
const {stripTypeScriptTypes}=require('node:module');
const root=path.resolve(process.argv[2]),output=path.resolve(process.argv[3]);
if(!output.startsWith(path.join(root,'native','build')+path.sep))throw Error('Output outside native build');
const runtime=fs.readFileSync(path.join(root,'legacy/src/renderer/src/core/extension-runtime.ts'),'utf8');
const host=fs.readFileSync(path.join(root,'legacy/src/renderer/src/components/extensions/ExtensionRuntimeHost.tsx'),'utf8');
function section(source,start,end){const a=source.indexOf(start),b=source.indexOf(end,a);if(a<0||b<a)throw Error('Legacy boundary missing');return source.slice(a,b).replaceAll('export const ','const ');}
const code=[section(runtime,'export const EXTENSION_RUNTIME_METHOD_PERMISSIONS','const storagePrefix'),section(host,'const TOOL_IDS','const MAX_NETWORK_RESPONSE_BYTES'),section(host,'const objectParams','interface FrameProps'),section(host,'async function handleRequest','export function ExtensionRuntimeHost')].join('\n');
let active,trace,failure;
const initial={primary:{r:1,g:2,b:3,a:4},secondary:{r:251,g:252,b:253,a:254}};
const effect=(kind,value)=>{trace.push({kind,value});if(failure)throw Error(kind+' failed');};
const workspace={sessions:[],activeId:null,setTool:value=>effect('tool',value),setPrimaryColor:value=>effect('primary',value),setSecondaryColor:value=>effect('secondary',value)};
const context={useWorkspace:{getState:()=>{workspace.sessions=active?[{document:{id:'project'},tool:'pencil',primaryColor:initial.primary,secondaryColor:initial.secondary}]:[];workspace.activeId=active?'project':null;return workspace;}}};
vm.createContext(context);vm.runInContext(stripTypeScriptTypes(code)+'\nglobalThis.request=handleRequest;globalThis.toolIds=TOOL_IDS;',context);
const adjacent=(value,direction)=>{const data=new DataView(new ArrayBuffer(8));data.setFloat64(0,value,true);data.setBigUint64(0,data.getBigUint64(0,true)+BigInt(direction),true);return data.getFloat64(0,true);};
(async()=>{
 const cases=[];
 async function capture(method,params,permission,enabled=true,present=true,fail=false){active=present;failure=fail;trace=[];const wire=JSON.parse(JSON.stringify(params));let expected;try{expected={ok:true,result:await context.request({id:'ext',enabled:true},enabled?[permission]:[],method,wire,()=>{},()=>{})};}catch(error){expected={ok:false,error:error.message};}cases.push({method,params:wire,permission,allowed:enabled,active:present,failure:fail,expected,trace});}
 const values=[-Number.MAX_VALUE,-256,-1,-.5,-0,0,Number.MIN_VALUE,255,256,Number.MAX_VALUE];
 for(let n=0;n<256;++n)values.push(adjacent(n+.5,-1),n+.5,adjacent(n+.5,1));
 for(const method of ['colors.setPrimary','colors.setSecondary']){
  for(const value of values)await capture(method,{color:{r:value,g:value,b:value,a:value}},'document.write');
  const malformed=[null,[],false,42,'red',{},...['r','g','b','a'].flatMap(key=>[null,'1',true,[],{},Infinity,NaN].map(value=>({r:1,g:2,b:3,a:4,[key]:value})))];
  for(const color of malformed)await capture(method,{color},'document.write');
  for(const allowed of [false,true])for(const present of [false,true])for(const fail of [false,true])await capture(method,{color:initial.primary},'document.write',allowed,present,fail);
 }
 for(const tool of [...context.toolIds,'','Pencil','gradient','magic-eraser',null,4,[],{}])await capture('tools.setActive',{tool},'tools');
 for(const allowed of [false,true])for(const present of [false,true])for(const fail of [false,true])await capture('tools.setActive',{tool:'pencil'},'tools',allowed,present,fail);
 for(const method of ['tools.getActive','colors.get'])for(const allowed of [false,true])for(const present of [false,true])await capture(method,null,method==='colors.get'?'document.read':'tools',allowed,present);
 for(const method of ['tools.setActive','colors.setPrimary','colors.setSecondary'])for(const params of [null,[],false,42,'text',{}])await capture(method,params,method==='tools.setActive'?'tools':'document.write');
 fs.mkdirSync(path.dirname(output),{recursive:true});fs.writeFileSync(output,JSON.stringify({toolIds:context.toolIds,cases}));console.log(cases.length+' actual legacy tool/color requests captured');
})().catch(error=>{console.error(error);process.exitCode=1;});
