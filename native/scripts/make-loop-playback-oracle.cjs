const fs=require('node:fs'),path=require('node:path'),{spawnSync}=require('node:child_process');
const root=path.resolve(process.argv[2]),out=path.resolve(process.argv[3]),dir=path.dirname(out);if(!out.startsWith(path.join(root,'native','build')+path.sep))throw Error('Output outside native build');fs.mkdirSync(dir,{recursive:true});
const test=path.join(dir,'loop-playback-owned.test.ts'),config=path.join(dir,'loop-playback-owned.config.mjs');
fs.writeFileSync(test,`import {createDocument} from '@/core/document'
import {addBlankAnimationFrame,ensureAnimationDocument} from '@/core/animation'
import {useWorkspace} from '@/store/workspace'
import {writeFileSync} from 'node:fs'
it('records actual nested loop playback',()=>{
 const rows=[];for(const parent of ['forward','reverse','ping-pong','ping-pong-reverse'])for(const child of ['forward','reverse','ping-pong','ping-pong-reverse'])for(const repeats of [null,1,2])for(const disabled of [0,4,63]){
 localStorage.clear();useWorkspace.setState({sessions:[],activeId:null,message:null,dialog:null});const d=createDocument('loops',1,1,'rgba');for(let i=1;i<6;i++)addBlankAnimationFrame(d);const t=ensureAnimationDocument(d);t.frames.forEach((f,i)=>{f.disabled=Boolean(disabled&(1<<i))});const ids=t.frames.map(f=>f.id);
 t.loopSections=[{id:'root',name:'Root',startFrameId:ids[0],endFrameId:ids[5],direction:parent,repeatCount:2},{id:'child',name:'Child',startFrameId:ids[1],endFrameId:ids[3],direction:child,repeatCount:repeats}];useWorkspace.getState().addSession(d);useWorkspace.getState().setAnimationReturnToStart(false);useWorkspace.getState().playAnimationLoopSection('root');
 const trace=[];for(let i=0;i<256;i++){const session=useWorkspace.getState().sessions[0];trace.push([ids.indexOf(t.activeFrameId),session.animationPlaying]);if(!session.animationPlaying)break;useWorkspace.getState().advanceAnimationFrame();}
 expect(trace.at(-1)[1]).toBe(false);rows.push({parent,child,repeats,disabled,trace});
 }writeFileSync(${JSON.stringify(out)},JSON.stringify({cases:rows},null,2));expect(rows.length).toBe(144);
});`);
fs.writeFileSync(config,'export default '+JSON.stringify({root,resolve:{alias:{'@':path.join(root,'legacy/src/renderer/src'),'@shared':path.join(root,'legacy/src/shared')}},test:{globals:true,environment:'jsdom',setupFiles:[path.join(root,'legacy/src/renderer/src/test/setup.ts')],include:[path.relative(root,test).replaceAll('\\','/')],maxWorkers:1}}));
const r=spawnSync(process.execPath,[path.join(root,'legacy/node_modules/vitest/vitest.mjs'),'run','--config',config],{cwd:path.join(root,'legacy'),stdio:'inherit',windowsHide:true});if(r.error)throw r.error;process.exit(r.status??1);
