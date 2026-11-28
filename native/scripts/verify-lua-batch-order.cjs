const fs=require('node:fs'),path=require('node:path'),child=require('node:child_process');
const root=path.resolve(process.argv[2]),legacy=path.join(root,'legacy'),out=path.join(root,'native/build/lua-batch-order');fs.mkdirSync(out,{recursive:true});
const tests=fs.readFileSync(path.join(legacy,'src/renderer/src/store/lua-script-service.test.ts'),'utf8').replace("from './lua-script-service'","from '@/store/lua-script-service'").replace("from './workspace'","from '@/store/workspace'");
const extra=`
for (const previous of [false,true]) it('retains earlier transactions and queued notification on batch failure '+previous, async()=>{
 const document=createDocument('batch-order',2,1,'rgba');useWorkspace.getState().addSession(document);
 const before=useWorkspace.getState().sessions[0];const initialHistory=before.history.position;
 const palette=document.palette.map(entry=>entry.id);const closed:string[]=[];
 const batches:any[]=[];
 if(previous)batches.push({label:'Committed',changes:[{index:0,before:0,after:0xff010203}],surfaceChange:null});
 batches.push({label:'Rejected',changes:[{index:1,before:0,after:0xffabcdef}],surfaceChange:null,operations:[{path:'ui.notify',arguments:{message:'before failure'}},{path:'palette.create',arguments:{r:10,g:20,b:30}},{path:'layers.update',arguments:{id:'missing-layer',name:'bad'}}]});
 await expect(runLuaScriptForActiveDocument({runLuaScript:async()=>result({sessionId:'persistent',finished:false,batches}),closeLuaScriptSession:async id=>{closed.push(id)}},'batch-order.lua')).rejects.toThrow();
 await new Promise(resolve=>setTimeout(resolve,0));
 expect(useWorkspace.getState().message).toBe('before failure');expect(closed).toEqual(['persistent']);
 expect(readLayerPacked(document,getActiveLayer(document),0)>>>0).toBe(previous?0xff010203:0);expect(readLayerPacked(document,getActiveLayer(document),1)>>>0).toBe(0);
 expect(document.palette.map(entry=>entry.id)).toEqual(palette);
 expect(before.history.position).toBe(initialHistory+(previous?1:0));
 if(previous){useWorkspace.getState().undo();expect(readLayerPacked(document,getActiveLayer(document),0)>>>0).toBe(0);useWorkspace.getState().redo();expect(readLayerPacked(document,getActiveLayer(document),0)>>>0).toBe(0xff010203);}
});
`;

const locking=`
it('keeps committed lock when a later raster transaction rejects',async()=>{
 const document=createDocument('lock-order',1,1,'rgba');useWorkspace.getState().addSession(document);const session=useWorkspace.getState().sessions[0];
 await expect(runLuaScriptForActiveDocument({runLuaScript:async()=>result({batches:[{label:'Locked',changes:[],surfaceChange:null,operations:[{path:'layers.update',arguments:{locked:true}}]},{label:'Rejected',changes:[{index:0,before:0,after:0xffabcdef}],surfaceChange:null}]})},'lock.lua')).rejects.toThrow();
 expect(getActiveLayer(document).locked).toBe(true);expect(session.history.position).toBe(1);expect(readLayerPacked(document,getActiveLayer(document),0)>>>0).toBe(0);useWorkspace.getState().undo();expect(getActiveLayer(document).locked).toBe(false);
});
`;

const lockedMetadata=`
it('allows metadata after locking inside the same compound',async()=>{
 const document=createDocument('locked-metadata',1,1,'rgba');useWorkspace.getState().addSession(document);const layer=getActiveLayer(document);
 const outcome=await runLuaScriptForActiveDocument({runLuaScript:async()=>result({batches:[{label:'Metadata',changes:[],surfaceChange:null,operations:[{path:'layers.update',arguments:{locked:true}},{path:'layers.update',arguments:{name:'Locked metadata',opacity:0}}]}]})},'metadata.lua');
 expect(layer.locked).toBe(true);expect(layer.name).toBe('Locked metadata');expect(layer.opacity).toBe(1);expect(outcome.summary.transactionCount).toBe(1);useWorkspace.getState().undo();expect(layer.locked).toBe(false);
});
`;

const playback=`
it('keeps non-history playback after later batch operation fails',async()=>{
 const document=createDocument('play-order',1,1,'rgba');useWorkspace.getState().addSession(document);const session=useWorkspace.getState().sessions[0];
 await expect(runLuaScriptForActiveDocument({runLuaScript:async()=>result({batches:[{label:'Rejected',changes:[{index:0,before:0,after:0xffabcdef}],surfaceChange:null,operations:[{path:'animation.play',arguments:{}},{path:'animation.setFrame',arguments:{value:99}}]}]})},'play.lua')).rejects.toThrow();
 expect(session.animationPlaying).toBe(true);expect(session.history.position).toBe(0);expect(readLayerPacked(document,getActiveLayer(document),0)>>>0).toBe(0);
});
`;
fs.writeFileSync(path.join(out,'batch-order.test.ts'),tests+extra+locking+lockedMetadata+playback);
const posix=p=>p.replaceAll('\\','/');
const config={root:posix(legacy),resolve:{alias:{'@':posix(path.join(legacy,'src/renderer/src')),'@shared':posix(path.join(legacy,'src/shared')),vitest:posix(path.join(legacy,'node_modules/vitest/dist/index.js'))}},test:{include:[posix(path.join(out,'batch-order.test.ts'))],environment:'jsdom',setupFiles:[posix(path.join(legacy,'src/renderer/src/test/setup.ts'))]}};
fs.writeFileSync(path.join(out,'vitest.config.mjs'),'export default '+JSON.stringify(config));
const run=child.spawnSync(process.execPath,[path.join(legacy,'node_modules/vitest/vitest.mjs'),'run','--config',path.join(out,'vitest.config.mjs'),'--maxWorkers','1'],{cwd:legacy,stdio:'inherit'});process.exitCode=run.status??1;
