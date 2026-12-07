// User-requested device authorization and explicit, idempotent publication contract.
const assert=require('node:assert/strict'),fs=require('node:fs'),vm=require('node:vm');
const source=fs.readFileSync('assets/extensions/moonpx-community/runtime.html','utf8');
const scripts=[...source.matchAll(/<script>([\s\S]*?)<\/script>/g)].map(m=>m[1]);
const rules={image:{maxBytes:10000000,maxWidth:4096,maxHeight:4096},title:{maxCharacters:50},description:{maxVisibleCharacters:1000},tags:{maxCount:8,maxCharacters:64},categories:[{id:1,name:'像素艺术'}],originalityTypes:[{value:'original',available:true}],repostLicenses:['forbidden']};
function fixture(){
 const calls=[],hooks={},storage=new Map(),credentials=new Map(),timers=[];let now=0;
 const handlers=new Map();const api={menus:{setItems:async x=>calls.push(['menu',x])},on:(name,fn)=>{if(!hooks[name])hooks[name]=[];hooks[name].push(fn);},
 storage:{get:async({key})=>storage.get(key),set:async({key,value})=>storage.set(key,structuredClone(value))},
 credentials:{get:async({key})=>credentials.get(key),set:async({key,value})=>credentials.set(key,value),remove:async({key})=>credentials.delete(key)},
 document:{getSummary:async()=>({id:'one'}),exportImage:async()=>({src:'data:image/png;base64,YQ==',sha256:'a'.repeat(64),project:{id:'one',name:'月光.moonsprite',width:1,height:1,contentRevision:1}})},
 windows:{postMessage:async x=>calls.push(['message',x]),open:async x=>calls.push(['open',x]),close:async x=>calls.push(['close',x])},
 network:{fetch:async params=>{calls.push(['fetch',params]);const path=new URL(params.url).pathname;const handler=handlers.get(path);const result=handler?await handler(params):{status:200,data:{id:'user-a',nickname:'作者'}};return {status:result.status,ok:result.status>=200&&result.status<300,headers:result.headers||{},bytes:Array.from(Buffer.from(JSON.stringify(result.data||{})))};}}};
 class Clock extends Date{static now(){return now;}}
 const ctx=vm.createContext({moonsprite:api,Date:Clock,setInterval:()=>{},setTimeout:(fn,ms)=>timers.push(()=>{now+=ms;fn();}),console});
 scripts.forEach(s=>vm.runInContext(s,ctx));
 const run=code=>vm.runInContext(code,ctx),flush=()=>new Promise(resolve=>setImmediate(resolve));
 return {ctx,run,flush,calls,handlers,credentials,storage,timers,hooks};
}
(async()=>{
 let f=fixture();f.credentials.set('moonpx-staging-refresh','refresh-one');let releases;
 f.handlers.set('/api/oauth/token',()=>new Promise(resolve=>releases=resolve));
 const first=f.run('refreshAccess()'),second=f.run('refreshAccess()');await f.flush();
 assert.equal(f.calls.filter(x=>x[0]==='fetch').length,1);assert.equal(f.credentials.size,0,'old rotating token removed before request');
 releases({status:200,data:{access_token:'test-access',refresh_token:'refresh-two',token_type:'Bearer',expires_in:900}});
 assert.equal(await first,'test-access');assert.equal(await second,'test-access');assert.equal(f.credentials.get('moonpx-staging-refresh'),'refresh-two');
 f=fixture();f.credentials.set('moonpx-staging-refresh','lost');f.handlers.set('/api/oauth/token',()=>{throw Error('lost response');});
 await assert.rejects(f.run('refreshAccess()'));assert.equal(f.credentials.size,0);await assert.rejects(f.run('refreshAccess()'));assert.equal(f.calls.filter(x=>x[0]==='fetch').length,1,'never replay refresh after lost response');
 f=fixture();f.handlers.set('/api/oauth/device/code',()=>({status:200,data:{device_code:'test-device',user_code:'ABCD',verification_uri_complete:'https://staging.moonpx.art/oauth/device?user_code=ABCD',expires_in:600,interval:5}}));
 let polls=0;f.handlers.set('/api/oauth/token',()=>({status:400,data:{error:++polls===1?'authorization_pending':polls===2?'slow_down':'access_denied'}}));
 const login=assert.rejects(f.run('login()'),/拒绝/);await f.flush();for(let i=0;i<3;i++){assert.equal(f.timers.length,1);f.timers.shift()();await f.flush();if(i===2)break;}
 await login;assert.equal(polls,3);
 f=fixture();f.handlers.set('/api/oauth/device/code',()=>({status:200,data:{device_code:'cancel-test',user_code:'ABCD',verification_uri_complete:'https://staging.moonpx.art/oauth/device?user_code=ABCD',expires_in:600,interval:5}}));
 const cancelled=f.run('login()');await f.flush();f.run('++authGeneration');f.timers.shift()();await cancelled;assert.equal(f.calls.filter(x=>x[0]==='fetch').length,1,'cancel prevents further polling');
 f=fixture();f.ctx.rules=rules;f.run("access={token:'test-access',expires:1000000}");f.handlers.set('/api/community/artworks/rules',()=>({status:200,data:rules}));
 await f.run('preparePublish()');assert.equal(f.run('accountView.snapshot.project.name'),'月光');assert.equal(f.calls.filter(x=>x[0]==='fetch'&&/uploads$/.test(x[1].url)).length,0,'preview never uploads');
 f.ctx.values={title:'作品',description:'',tags:'pixel',category:'1',originality:'original',download:'false',feedback:'false',license:'forbidden',visibility:'private',comments:'private'};
 assert.throws(()=>f.run("valuesToDraft({...values,title:''})"),/标题/);
 assert.deepEqual(Array.from(f.run("valuesToDraft({...values,tags:'qwq,qwq，qwq、像素画, ，'}).tags")),['qwq','像素画']);
 const simple=JSON.parse(JSON.stringify(f.run('valuesToDraft(values)')));assert.deepEqual(Object.keys(simple),['title','description','tags']);
 f.run('publishDraft=valuesToDraft(values)');
 let creates=0;f.handlers.set('/api/community/artworks/uploads',()=>({status:201,data:{uploadId:'upload-one'}}));f.handlers.set('/api/community/artworks',()=>++creates===1?{status:503,data:{message:'try later'}}:{status:201,data:{artworkId:'art-one',status:'pending',url:'https://staging.moonpx.art/artwork/art-one'}});
 await f.run('publishNow()');await f.run('publishNow()');
 const requests=f.calls.filter(x=>x[0]==='fetch').map(x=>x[1]),publications=requests.filter(x=>x.url.endsWith('/artworks'));
 assert.equal(requests.filter(x=>/uploads$/.test(x.url)).length,1);assert.equal(publications.length,2);assert.equal(publications[0].body,publications[1].body);assert.equal(publications[0].headers['Idempotency-Key'],publications[1].headers['Idempotency-Key']);
 const payload=JSON.parse(publications[0].body);assert.deepEqual(Object.keys(payload),['title','description','tags','imageUploadIds']);assert.deepEqual(payload.imageUploadIds,['upload-one']);assert.equal(f.run('accountView.page'),'success');assert.match(f.run('accountView.status'),/等待审核/);
 // Old deployed contract must fail before upload; updated rules permit retry without restarting.
 f.handlers.set('/api/community/artworks/rules',()=>({status:200,data:{...rules,explicitDeclarationRequired:true}}));const priorUploads=f.calls.filter(x=>x[0]==='fetch'&&/uploads$/.test(x[1].url)).length;await f.run('publishNow()');assert.match(f.run('accountView.status'),/尚未更新/);assert.equal(f.calls.filter(x=>x[0]==='fetch'&&/uploads$/.test(x[1].url)).length,priorUploads);
 f.handlers.set('/api/community/artworks/rules',()=>({status:200,data:{...rules,explicitDeclarationRequired:false}}));await f.run('publishNow()');assert.equal(f.run('accountView.page'),'success');
 assert.match(f.run("communityError({error:'validation_error',fields:{declaration:['Required']}},422)"),/旧版字段/);assert.match(f.run("communityError({error:'validation_error',fields:{title:['Required']}},422)"),/标题.*Required/);
 // Native form actions retain edits, expose errors, and never open the browser before login.
 const views=[],sent=[],opened=[];let receive;
 const form=vm.createContext({moonsprite:{images:{cover:async({src})=>src},window:{onMessage:fn=>receive=fn,postMessage:async x=>{sent.push(x);if(x.type==='ui-state')views.push(x);},openExternal:async url=>opened.push(url)}}});
 const html=fs.readFileSync('assets/extensions/moonpx-community/account.html','utf8');vm.runInContext([...html.matchAll(/<script>([\s\S]*?)<\/script>/g)][0][1],form);
 await receive({type:'account-model',page:'account',status:'请先登录'});assert.equal(opened.length,0);assert.ok(views.at(-1).nodes.some(n=>n.id==='status'&&n.label==='请先登录'));assert.equal(views.at(-1).fitContent,true);assert.equal(views.at(-1).minimumContentSize,true);
 await receive({type:'account-model',page:'publish',rules,snapshot:{src:'data:image/png;base64,YQ==',project:{name:'作品',width:1,height:1}}});assert.equal(views.at(-1).fitContent,true);assert.equal(views.at(-1).minimumContentSize,true);assert.equal(views.at(-1).contentWidth,304);assert.deepEqual(Array.from(views.at(-1).nodes.filter(n=>n.type==='input'),n=>n.id),['title','description','tags']);assert.ok(!JSON.stringify(views.at(-1).nodes).includes('转载'));
 const fields=views.at(-1);assert.equal(fields.nodes.find(n=>n.id==='description').multiline,true);assert.equal(fields.nodes.find(n=>n.id==='description').height,48);assert.deepEqual(Array.from(fields.nodes.at(-1).children,n=>n.label),['关闭','发布作品']);assert.ok(!fields.nodes.some(n=>['artwork','preview','metadata','environment'].includes(n.id)));
 await receive({type:'submit-publish',requestId:'r',values:{title:'更名',tags:'像素画'}});assert.equal(sent.at(-1).values.title,'更名');assert.equal(sent.at(-1).values.tags,'像素画');
 await receive({type:'account-model',page:'login-required',status:''});assert.equal(views.at(-1).nodes[0].label,'账号未登录，请登陆后重试');assert.deepEqual(Array.from(views.at(-1).nodes.at(-1).children,n=>n.label),['登录社区账号','关闭']);
 await receive({type:'account-model',page:'logout-confirm',user:{nickname:'月猫啊月猫'},status:''});assert.equal(views.at(-1).nodes[0].label,'当前账号：月猫啊月猫，是否退出登录？');assert.deepEqual(Array.from(views.at(-1).nodes.at(-1).children,n=>n.label),['关闭','退出登录']);
 await receive({type:'account-model',page:'error',status:'请先打开工程。'});assert.equal(views.at(-1).autoContentWidth,true);assert.ok(!JSON.stringify(views.at(-1).nodes).includes('加载中'));assert.equal(views.at(-1).nodes.at(-1).children.length,1);
 await receive({type:'account-model',page:'success',status:'已提交，等待审核'});assert.equal(views.at(-1).autoContentWidth,true);
 // Menu state and unauthenticated publication never start export or upload.
 f=fixture();await f.run('syncCommunityMenu()');assert.equal(f.calls.at(-1)[1].items.at(-1).name,'登陆社区账号');assert.equal(f.calls.at(-1)[1].items.at(-1).dividerBefore,true);
 assert.deepEqual(Array.from(f.calls.at(-1)[1].items,x=>x.id),['daily-best','publish','account-status']);assert.deepEqual(Array.from(f.calls.at(-1)[1].items,x=>!!x.dividerBefore),[false,false,true]);
 for(const hook of f.hooks.command||[])await hook({event:'publish'});assert.equal(f.run('accountView.page'),'login-required');assert.equal(f.calls.filter(x=>x[0]==='fetch').length,0);
 f.run("access={token:'test-access',expires:1000000}");for(const hook of f.hooks.command||[])await hook({event:'account'});assert.equal(f.run('accountView.page'),'logout-confirm');assert.equal(f.calls.filter(x=>x[0]==='fetch'&&x[1].url.endsWith('/revoke')).length,0,'menu click never logs out before confirmation');
 assert.equal(f.calls.filter(x=>x[0]==='menu').at(-1)[1].items.at(-1).name,'退出账号登录');
 f.run('moonsprite.document.getSummary=async()=>null');for(const hook of f.hooks.command||[])await hook({event:'publish'});assert.equal(f.run('accountView.page'),'error');assert.match(f.run('accountView.status'),/请先打开工程/);
 f.credentials.set('moonpx-staging-refresh','test-refresh');for(const hook of f.hooks['window-message']||[])await hook({windowId:'moonpx-account',message:{type:'logout'}});assert.equal(f.calls.filter(x=>x[0]==='fetch'&&x[1].url.endsWith('/revoke')).length,1);assert.equal(f.calls.filter(x=>x[0]==='menu').at(-1)[1].items.at(-1).name,'登陆社区账号');
 console.log('Moonpx account: authorization, compact account layout, three-field publication, preview, exact simplified payload and idempotent retries passed');
})().catch(error=>{console.error(error);process.exitCode=1;});
