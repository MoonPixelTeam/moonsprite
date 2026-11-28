const fs=require('node:fs'),path=require('node:path'),vm=require('node:vm'),http=require('node:http');
const {stripTypeScriptTypes}=require('node:module');
const root=path.resolve(process.argv[2]),output=path.resolve(process.argv[3]);if(!output.startsWith(path.join(root,'native','build')+path.sep))throw Error('Output outside native build');
const read=n=>fs.readFileSync(path.join(root,'legacy/src/renderer/src',n),'utf8').replaceAll('\r\n','\n');
function section(s,a,b){const start=s.indexOf(a),end=s.indexOf(b,start);if(start<0||end<start)throw Error('Legacy boundary missing '+a);return s.slice(start,end);}
const source=read('components/extensions/ExtensionRuntimeHost.tsx'),runtime=read('core/extension-runtime.ts');
const server=http.createServer(async(req,res)=>{const chunks=[];for await(const chunk of req)chunks.push(chunk);const bytes=Buffer.concat(chunks);res.writeHead(200,{'Content-Type':'application/octet-stream'});res.end(Buffer.concat([Buffer.from(req.method+'|'+req.url+'|'),bytes]));});
server.listen(0,'127.0.0.1',async()=>{try{
 const port=server.address().port;
 const context={URL,AbortController,Uint8Array,fetch,window:{setTimeout,clearTimeout},useWorkspace:{getState:()=>({sessions:[],activeId:null})},MAX_NETWORK_RESPONSE_BYTES:2*1024*1024};vm.createContext(context);
 vm.runInContext(stripTypeScriptTypes((section(runtime,'export const EXTENSION_RUNTIME_METHOD_PERMISSIONS','const storagePrefix')+section(source,'const objectParams','interface FrameProps')+section(source,'async function handleRequest','export function ExtensionRuntimeHost')).replace(/\bexport\s+(?=(const|function|class)\b)/g,''))+'\nglobalThis.request=handleRequest;',context);
 const base='http://127.0.0.1:{port}/probe';
 const samples=[{url:base},{url:' \t\r\n'+base+' \r\n'},{url:base.replace('/probe','/pr\tob\re\n')},{url:base.replace('http://','http:')},{url:base.replace('http://','http:/')},{url:base.replaceAll('/','\\')},{url:base.replace('/probe','/sub/%2e%2e/probe')},{url:base+'#private-fragment'},{url:base+'?text=月🌙 space'},{url:base+'?back=\\keep'},{url:base+'?nul=%00'},{url:'\u0001'+base+'\u001f'},{url:base+'?text=\ud800'},{url:base+'?raw=\0end'},{url:base+'?raw=\u0001end'},{url:base+'?raw=\u007fend'},...['Moon🌙\0漢字','\ud800','\udfff','A\ud800B\udfffC'].map(body=>({url:base,method:'post',body})),{url:base,method:'PATCH',body:'custom'},{url:base,method:4,body:5},{url:base,method:'HEAD'}];
 const cases=[];
 for(const params of samples){const actual={...params,url:params.url.replace('{port}',port)};const result=await context.request({id:'network-oracle'},['network'],'network.fetch',actual,()=>{},()=>{});cases.push({params,expected:result.bytes});}
 fs.mkdirSync(path.dirname(output),{recursive:true});fs.writeFileSync(output,JSON.stringify({cases}));console.log(cases.length+' actual legacy handler/local HTTP URL and body requests captured');
 }catch(error){console.error(error);process.exitCode=1;}finally{server.close();}});
