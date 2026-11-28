const fs=require('node:fs'),path=require('node:path'),vm=require('node:vm');
const {stripTypeScriptTypes}=require('node:module');
const root=path.resolve(process.argv[2]),output=path.resolve(process.argv[3]);
if(!output.startsWith(path.join(root,'native','build')+path.sep))throw Error('Output outside native build');
const runtime=fs.readFileSync(path.join(root,'legacy/src/renderer/src/core/extension-runtime.ts'),'utf8');
const source=fs.readFileSync(path.join(root,'legacy/src/renderer/src/components/extensions/ExtensionRuntimeHost.tsx'),'utf8');
function section(start,end){const a=source.indexOf(start),b=source.indexOf(end,a);if(a<0||b<a)throw Error('Legacy boundary missing');return source.slice(a,b);}
const bootstrap=section('const runtimeBootstrap =','const secureRuntimeDocument');
const handlers=new Set(),values=new Map();let clipboard='',fail=false;
const localStorage={get length(){return values.size;},key:i=>[...values.keys()][i]??null,getItem:key=>values.get(key)??null,setItem:(key,value)=>values.set(key,value),removeItem:key=>values.delete(key)};
const context={TextEncoder,structuredClone,setTimeout,clearTimeout,localStorage,console,useWorkspace:{getState:()=>({sessions:[],activeId:null})},navigator:{clipboard:{readText:async()=>{if(fail)throw Error(clipboard);return clipboard;}}},addEventListener:(name,fn)=>{if(name==='message')handlers.add(fn);},dispatchEvent:()=>{},CustomEvent:class{constructor(type,options){this.type=type;this.detail=options.detail;}}};
context.window=context;context.parent={postMessage:request=>{const message=structuredClone(request);Promise.resolve().then(()=>context.handle({id:'wire',enabled:true},['clipboard','storage'],message.method,message.params,()=>{},()=>{})).then(result=>reply({ok:true,result}),error=>reply({ok:false,error:error.message}));function reply(result){const data=structuredClone({type:'moonsprite-extension-response',requestId:message.requestId,...result});for(const handler of handlers)handler({data});}}};
vm.createContext(context);
const code=runtime.replace(/\bexport\s+(?=(const|function|class)\b)/g,'')+'\n'+section('const objectParams','interface FrameProps')+'\n'+section('async function handleRequest','export function ExtensionRuntimeHost')+'\nglobalThis.handle=handleRequest;\n'+bootstrap+'\neval(runtimeBootstrap);';
vm.runInContext(stripTypeScriptTypes(code),context);
(async()=>{
 const corpus=['','ASCII','月🌙','\u0000','before\u0000after','\r\n\r\n','\u2028\u2029','\ufeff\u2067RTL\u2069','\ufffe\uffff','\ud800','\udbff','\udc00','\udfff','a\ud800z','\ud800\ud800','\udc00\udc00','\udc00\ud800','\ud800\udc00','\udbff\udfff','"\\</script>&','__proto__','x'.repeat(1999)+'🌙tail'];
 const cases=[];
 for(const text of corpus){clipboard=text;fail=false;const received=await context.moonsprite.clipboard.readText();const value={text,nested:[text,null,0,true],keys:{[text]:text}};await context.moonsprite.storage.set({key:'wire',value});const stored=await context.moonsprite.storage.get({key:'wire'});if(received!==text||JSON.stringify(stored)!==JSON.stringify(value))throw Error('Legacy string roundtrip changed');fail=true;let error;try{await context.moonsprite.clipboard.readText();throw Error('Expected failure');}catch(failure){error=failure.message;}cases.push({text,units:Array.from({length:text.length},(_,i)=>text.charCodeAt(i)),error,stored,diagnostic:text.slice(0,2000)});}
 fs.mkdirSync(path.dirname(output),{recursive:true});fs.writeFileSync(output,JSON.stringify({cases}));console.log(cases.length+' actual legacy bootstrap/storage string cases captured');
})().catch(error=>{console.error(error);process.exitCode=1;});
