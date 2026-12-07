// User-requested Moonpx contract and native form protocol regression checks.
const assert=require('node:assert/strict'),fs=require('node:fs'),vm=require('node:vm'),path=require('node:path');
const crypto=require('node:crypto');
const root=path.resolve(__dirname,'..'),base=path.join(root,'assets/extensions/moonpx-community');
const script=name=>fs.readFileSync(path.join(base,name),'utf8').match(/<script>([\s\S]*?)<\/script>/)[1];
const png=Array.from(Buffer.from('iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVQIHWP4z8DwHwAFgAI/ScLbtAAAAABJRU5ErkJggg==','base64'));
function fixture({settings={endpoint:'https://api.example.test/daily'},saved,code=200,badImage=false,importError=false,authorization=undefined,flat=false}={}){
 const hooks={},store=new Map([['preferences',settings],['shown-day',saved]]),calls=[],notices=[];
 let now=Date.parse('2026-12-08T04:00:00Z');
 class Clock extends Date{constructor(...args){super(...(args.length?args:[now]));}static now(){return now;}}
 const artwork={id:'one',title:'月光',description:'描述',author:{id:'a',name:'作者'},url:'https://example.test/one',usageNotice:'作者授权展示及下载',image:{url:'https://images.example.test/one.png',mimeType:'image/png',width:1,height:1,bytes:png.length}};
 artwork.importImage={...artwork.image};artwork.image={...artwork.image,url:'https://unused.example.test/original.png'};artwork.authorization=authorization;
 const responseModel=()=>flat?{title:artwork.title,author:{id:'222',nickname:'New author'},time:'2026-12-07',coverUrl:'https://images.example.test/cover.webp',url:artwork.url}:{date:new Date(now+8*3600000-86400000).toISOString().slice(0,10),artwork};
 const api={on:(key,fn)=>hooks[key]=fn,storage:{get:async({key})=>store.get(key),set:async({key,value})=>store.set(key,value)},
  network:{fetch:async({url})=>{calls.push(['fetch',url]);return url.includes('images.')?{ok:true,status:200,bytes:badImage?[1,2,3]:flat?[82,73,70,70,0,0,0,0,87,69,66,80]:png}:{ok:code===200,status:code,bytes:Array.from(Buffer.from(JSON.stringify(responseModel())))}}},
  windows:{open:async x=>calls.push(['open',x]),postMessage:async x=>calls.push(['message',x]),close:async x=>calls.push(['close',x])},
  workspace:{openImage:async x=>{calls.push(['import',x]);if(importError)throw new Error('正在绘制');}},ui:{notify:async x=>notices.push(x),openSettings:async()=>calls.push(['settings'])}};
 const ctx=vm.createContext({moonsprite:api,Date:Clock,setInterval:fn=>hooks.tick=fn,setTimeout,console});vm.runInContext(script('runtime.html'),ctx);
 return {hooks,store,calls,notices,ctx,advance:ms=>now+=ms};
}
(async()=>{
 let f=fixture();await f.hooks.activate();assert.equal(f.calls.filter(x=>x[0]==='fetch').length,2);assert.equal(f.calls.filter(x=>x[0]==='open').length,1);assert.equal(f.calls.filter(x=>x[0]==='import').length,0);
 await f.hooks['window-message']({windowId:'moonpx-daily',message:{type:'daily-ready'}});
 const model=f.calls.filter(x=>x[0]==='message').at(-1)[1].message;assert.equal(model.artwork.title,'月光');assert.ok(!('bytes' in model));
 await f.hooks['window-message']({windowId:'moonpx-daily',message:{type:'daily-visible',token:model.token}});assert.equal(f.store.get('shown-day'),'2026-12-08');
 await f.hooks.activate();assert.equal(f.calls.filter(x=>x[0]==='open').length,1);
 await f.hooks['window-message']({windowId:'moonpx-daily',message:{type:'daily-import',token:model.token}});assert.equal(f.calls.filter(x=>x[0]==='import').length,1);assert.equal(f.calls.at(-1)[0],'close');
 await f.hooks['window-message']({windowId:'moonpx-daily',message:{type:'daily-cover-ready',token:model.token,cover:'data:image/png;base64,YQ=='}});await f.hooks.command({event:'daily-best'});assert.equal(f.calls.filter(x=>x[0]==='open').length,2);assert.equal(f.calls.filter(x=>x[0]==='fetch').length,2);await f.hooks['window-message']({windowId:'moonpx-daily',message:{type:'daily-ready'}});assert.equal(f.calls.at(-1)[1].message.cover,'data:image/png;base64,YQ==');
 f.advance(86400000);await vm.runInContext('check()',f.ctx);assert.equal(f.calls.filter(x=>x[0]==='open').length,3);
 const real=JSON.parse(fs.readFileSync(path.join(__dirname,'fixtures/moonpx/daily-best.json'),'utf8'));
 f.ctx.real=real;const normalized=vm.runInContext("validate(real,'2026-12-06')",f.ctx);
 assert.equal(normalized.author,'秋鱼');assert.equal(normalized.image.url,real.artwork.importImage.url);assert.equal(normalized.attribution,real.artwork.authorization.attribution);
 for(const length of [0,3,55,56,64,100003]){const input=Array.from({length},(_,i)=>i%256);f.ctx.input=input;assert.equal(await vm.runInContext('sha256(input)',f.ctx),crypto.createHash('sha256').update(Buffer.from(input)).digest('hex'));}
 f.ctx.denied={...real,artwork:{...real.artwork,authorization:{...real.artwork.authorization,displayAllowed:false,downloadAllowed:false,license:"forbidden"}}};assert.equal(vm.runInContext("validate(denied,'2026-12-06').image.url",f.ctx),real.artwork.importImage.url);
 f.ctx.missingAttribution={...real,artwork:{...real.artwork,authorization:{...real.artwork.authorization,attribution:''}}};assert.match(vm.runInContext("validate(missingAttribution,'2026-12-06').attribution",f.ctx),/秋鱼.*moonpx.art/);
 f.ctx.badHash={width:1,height:1,bytes:png.length,sha256:'0'.repeat(64)};f.ctx.imageBytes=png;await assert.rejects(vm.runInContext('png(imageBytes,badHash)',f.ctx));
 const raw=JSON.stringify({date:'2026-12-07',artwork:{...model.artwork,importImage:model.artwork.image,author:{name:'作者'}}});
 assert.throws(()=>vm.runInContext(`validate(${raw},'2026-12-06')`,f.ctx));
 assert.throws(()=>vm.runInContext(`validate({...${raw},artwork:{...${raw}.artwork,importImage:{...${raw}.artwork.importImage,width:4097}}},'2026-12-07')`,f.ctx));
 const block=Array.from({length:100003},(_,i)=>i%256);f.ctx.block=block;assert.equal(await vm.runInContext('base64(block)',f.ctx),Buffer.from(block).toString('base64'));
 assert.equal(vm.runInContext("dates(Date.parse('2026-12-07T15:59:59Z')).today",f.ctx),'2026-12-07');assert.equal(vm.runInContext("dates(Date.parse('2026-12-07T16:00:00Z')).today",f.ctx),'2026-12-08');
 f=fixture({authorization:{displayAllowed:false,downloadAllowed:false,license:'forbidden',attributionRequired:true}});await f.hooks.activate();assert.equal(f.calls.filter(x=>x[0]==='open').length,1);assert.ok(f.calls.some(x=>x[0]==='fetch'&&x[1]==='https://images.example.test/one.png'));assert.ok(!f.calls.some(x=>x[0]==='fetch'&&x[1].includes('unused.example')));await f.hooks['window-message']({windowId:'moonpx-daily',message:{type:'daily-ready'}});const restricted=f.calls.at(-1)[1].message;await f.hooks['window-message']({windowId:'moonpx-daily',message:{type:'daily-import',token:restricted.token}});assert.equal(f.calls.filter(x=>x[0]==='import').length,1);
 f=fixture({importError:true});await f.hooks.activate();await f.hooks['window-message']({windowId:'moonpx-daily',message:{type:'daily-ready'}});const failedModel=f.calls.at(-1)[1].message;
 await f.hooks['window-message']({windowId:'moonpx-daily',message:{type:'daily-import',token:failedModel.token,requestId:'retry'}});assert.equal(f.calls.at(-1)[1].message.requestId,'retry');assert.match(f.calls.at(-1)[1].message.status,/正在绘制/);assert.equal(f.calls.filter(x=>x[0]==='close').length,0);
 f=fixture({settings:{endpoint:'http://invalid',daily:false}});await f.hooks.activate();await f.hooks.activate();assert.equal(f.notices.length,0);assert.equal(f.calls.filter(x=>x[0]==='open').length,1);assert.ok(f.calls[0][1].startsWith('https://moonpx.art/api/community/daily-best?date='));assert.equal(f.hooks['settings-changed'],undefined);
 f=fixture({saved:'2026-12-08'});await f.hooks.activate();assert.equal(f.calls.length,0);
 f=fixture({code:204});await f.hooks.activate();assert.equal(f.calls.filter(x=>x[0]==='open').length,0);await f.hooks.command({event:'daily-best'});assert.equal(f.notices.length,0);assert.ok(f.calls.some(x=>x[0]==='message'&&x[1].message.status?.includes('2026-12-07')));
 f=fixture({code:500});await f.hooks.activate();await f.hooks.activate();assert.equal(f.calls.length,1);assert.equal(f.notices.length,1);await f.hooks.command({event:'daily-best'});assert.equal(f.calls.filter(x=>x[0]==='fetch').length,2);
 f=fixture({badImage:true});await f.hooks.activate();assert.equal(f.calls.filter(x=>x[0]==='open').length,0);assert.equal(f.notices.length,1);
 f=fixture({settings:{endpoint:'',daily:true}});await f.hooks.activate();assert.ok(f.calls[0][1].startsWith('https://moonpx.art/api/community/daily-best?date='));assert.equal(f.calls.filter(x=>x[0]==='open').length,1);
 f=fixture({settings:{endpoint:'https://api.example.test/daily',daily:false}});await f.hooks.activate();assert.equal(f.calls.filter(x=>x[0]==='open').length,1);
 const manifest=JSON.parse(fs.readFileSync(path.join(base,'manifest.json'),'utf8'));assert.equal(manifest.settingsUi,undefined);assert.ok(!manifest.commands.some(c=>c.opensSettings));assert.deepEqual(manifest.topMenus[0].commands,['daily-best','publish']);
 f=fixture();let release;f.ctx.moonsprite.network.fetch=()=>new Promise(resolve=>release=resolve);const pending=f.hooks.command({event:'daily-best'});await new Promise(resolve=>setImmediate(resolve));assert.equal(f.calls.filter(x=>x[0]==='open').length,1);await f.hooks['window-message']({windowId:'moonpx-daily',message:{type:'daily-ready'}});assert.equal(f.calls.at(-1)[1].message.loading,true);release({status:204});await pending;
 const sent=[];let receive;const form=vm.createContext({moonsprite:{images:{decode:async(data,animated)=>{assert.equal(animated,false);assert.equal(data,Buffer.from([82,73,70,70,0,0,0,0,87,69,66,80]).toString('base64'));return {src:'data:image/png;base64,'+Buffer.from(png).toString('base64')};},cover:async({src,size})=>{assert.equal(size,220);return src;}},window:{openExternal:async url=>sent.push({opened:url}),postMessage:async x=>sent.push(x),onMessage:fn=>receive=fn,close:async()=>sent.push({closed:true})}}});vm.runInContext(script('window.html'),form);await receive(model);const view=sent.filter(x=>x.type==='ui-state').at(-1);const content=view.nodes[0].children;assert.equal(content[0].width,content[0].height);assert.equal(view.nodes[0].align,'center');assert.equal(view.customFooter,true);assert.equal(view.fitContent,true);assert.equal(view.minimumContentSize,true);assert.equal(view.padding,2);assert.equal(view.contentWidth,220);assert.equal(content[0].gapAfter,2);assert.equal(content[0].tooltip,false);assert.equal(view.nodes[1].gapAfter,2);assert.equal(view.nodes[2].gapAfter,2);assert.deepEqual(Array.from(view.nodes[3].children,x=>x.id),['link','open','done']);assert.equal(view.nodes[1].align,'center');assert.equal(view.nodes[2].align,'center');assert.ok(!JSON.stringify(view.nodes).includes('usage'));assert.ok(!JSON.stringify(view.nodes).includes('description'));
 await receive({...model,cover:'data:image/png;base64,cached'});assert.equal(sent.filter(x=>x.type==='ui-state').at(-1).nodes[0].children[0].src,'data:image/png;base64,cached');
 const portrait={...model,src:'data:image/png;base64,portrait',artwork:{...model.artwork,image:{width:80,height:160}}};
 await receive(portrait);const tall=sent.filter(x=>x.type==='ui-state').at(-1);
 assert.equal(tall.contentWidth,220);assert.equal(tall.nodes[0].children[0].width,220);assert.equal(tall.nodes[0].children[0].height,220);
 const landscape={...model,src:'data:image/png;base64,landscape',artwork:{...model.artwork,image:{width:160,height:80}}};
 await receive(landscape);const wide=sent.filter(x=>x.type==='ui-state').at(-1);
 assert.equal(wide.contentWidth,220);assert.equal(wide.nodes[0].children[0].width,220);assert.equal(wide.nodes[0].children[0].height,220);
 f=fixture({flat:true});await f.hooks.activate();await f.hooks['window-message']({windowId:'moonpx-daily',message:{type:'daily-ready'}});
 const flatModel=f.calls.at(-1)[1].message;
 assert.equal(flatModel.artwork.time,'2026-12-07');assert.equal(flatModel.artwork.author,'New author');
 assert.equal(f.calls.filter(x=>x[0]==='fetch').at(-1)[1],'https://images.example.test/cover.webp');
 await receive({...flatModel,token:flatModel.token+10});
 const flatView=sent.filter(x=>x.type==='ui-state').at(-1);
 assert.equal(flatView.nodes[2].label,'New author · 2026-12-07');
 assert.equal(flatView.nodes[0].children[0].width,flatView.nodes[0].children[0].height);
 const flatCover=sent.filter(x=>x.type==='daily-cover-ready').at(-1).cover;
 await f.hooks['window-message']({windowId:'moonpx-daily',message:{type:'daily-cover-ready',token:flatModel.token,cover:flatCover}});
 await f.hooks['window-message']({windowId:'moonpx-daily',message:{type:'daily-import',token:flatModel.token}});
 assert.deepEqual(Array.from(f.calls.find(x=>x[0]==='import')[1].bytes),png);
 await receive({...model,cover:'data:image/png;base64,cached'});
 await receive({type:'open-link',requestId:'link'});assert.ok(sent.some(x=>x.opened===model.artwork.url));
 await receive({type:'open-artwork',requestId:'42'});assert.equal(sent.at(-1).type,'daily-import');assert.equal(sent.at(-1).requestId,'42');await receive({type:'close-daily'});assert.ok(sent.at(-1).closed);
 console.log('Moonpx: daily timing, deduplication, manual retry, failure/204, metadata/PNG, native form and explicit import passed');
})().catch(error=>{console.error(error);process.exitCode=1});
