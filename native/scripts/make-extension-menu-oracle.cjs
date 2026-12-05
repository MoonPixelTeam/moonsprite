const fs=require('node:fs'),path=require('node:path'),vm=require('node:vm');
const {stripTypeScriptTypes}=require('node:module');
const root=path.resolve(process.argv[2]),output=path.resolve(process.argv[3]);
if(!output.startsWith(path.join(root,'native','build')+path.sep))throw Error('Output outside native build');
const read=name=>fs.readFileSync(path.join(root,'legacy/src/renderer/src',name),'utf8');
const host=read('components/extensions/ExtensionRuntimeHost.tsx'),runtime=read('core/extension-runtime.ts'),state=read('core/extension-command-state.ts');
function section(source,start,end){const a=source.indexOf(start),b=source.indexOf(end,a);if(a<0||b<a)throw Error('Legacy boundary missing');return source.slice(a,b);}
const code=[state,section(runtime,'export const EXTENSION_RUNTIME_METHOD_PERMISSIONS','const storagePrefix'),section(host,'const objectParams','interface FrameProps'),'async function requestMenu(extension,permissions,request){',section(host,'      const handle = async () => {','      void handle()'),'return handle();}','globalThis.api={requestMenu,setExtensionMenuItems,clearExtensionCommandState,subscribeExtensionCommandState,extensionCommandStateRevision,snapshot:id=>({name:extensionMenuName(id,"menu")??null,items:extensionMenuItems(id,"menu")})};'].join('\n').replace(/\bexport\s+(?=(const|function|class)\b)/g,'');
const context={};vm.createContext(context);vm.runInContext(stripTypeScriptTypes(code),context);const api=context.api;
(async()=>{
 const item={id:'a',name:'Item',event:'toggle',checked:true};const samples=[null,[],false,42,'text',{}, {menuId:4}, {menuId:null}, {menuId:'missing',items:[]},{menuId:'MENU',items:[]}];
 for(const name of [undefined,null,4,false,[],{},'', ' ','\u00a0','\u0085','\u200b','x'.repeat(80),'x'.repeat(81),'🌙'.repeat(40),'🌙'.repeat(41)])samples.push({menuId:'menu',name,items:[item]});
 for(const items of [undefined,null,false,{},'items',[],[item],Array.from({length:64},(_,i)=>({...item,id:'i'+i})),Array.from({length:65},(_,i)=>({...item,id:'i'+i})),[item,item],[item,{...item,id:'A'}]])samples.push({menuId:'menu',name:'New title',items});
 for(const value of [null,false,4,[],{},'item'])samples.push({menuId:'menu',name:'Uncommitted title',items:[value]});
 for(const key of ['id','event','name','checked','dividerBefore'])for(const value of [undefined,null,4,false,''])samples.push({menuId:'menu',items:[{...item,[key]:value}]});
 for(const id of ['a'.repeat(80),'a'.repeat(81),'a/b','月','._-'])samples.push({menuId:'menu',items:[{...item,id,event:id}]});
 const cases=[];
 async function capture(permissions,steps){const owner='menu-case-'+cases.length;const seeded=permissions.includes('menus')&&permissions.includes('commands');if(seeded)api.setExtensionMenuItems(owner,'menu',[{id:'seed',name:'Seed',event:'seed',checked:false}],'Old title');let notifications=0;const stop=api.subscribeExtensionCommandState(()=>++notifications);const records=[];for(const step of steps){const before=api.extensionCommandStateRevision();notifications=0;let expected;const params=step.params===undefined?null:JSON.parse(JSON.stringify(step.params));try{if(step.kind==='clear'){api.clearExtensionCommandState(owner);expected={ok:true,result:null};}else expected={ok:true,result:await api.requestMenu({id:owner,topMenus:[{id:'menu'}]},permissions,{method:'menus.setItems',params})};}catch(error){expected={ok:false,error:error.message};}records.push({kind:step.kind??'set',params,expected,state:api.snapshot(owner),delta:api.extensionCommandStateRevision()-before,notifications});}stop();cases.push({permissions,seeded,steps:records});}
 for(const permissions of [[],['menus'],['commands'],['menus','commands']])for(const params of samples)await capture(permissions,[{params}]);
 await capture(['menus','commands'],[{params:{menuId:'menu',name:'Stable',items:[{...item,dividerBefore:false}]}},{params:{menuId:'menu',name:'Stable',items:[item]}},{params:{menuId:'menu',items:[{...item,dividerBefore:true}]}},{params:{menuId:'menu',name:'Rejected',items:[item,item]}},{params:{menuId:'menu',items:[]}},{params:{menuId:'menu',items:[]}},{kind:'clear'},{kind:'clear'}]);
 fs.mkdirSync(path.dirname(output),{recursive:true});fs.writeFileSync(output,JSON.stringify({cases}));console.log(cases.length+' actual legacy menu request/state cases captured');
})().catch(error=>{console.error(error);process.exitCode=1;});
