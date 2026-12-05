const fs=require('node:fs'),path=require('node:path'),{spawnSync}=require('node:child_process');
const root=path.resolve(process.argv[2]||path.join(__dirname,'../..')),output=path.resolve(process.argv[3]||path.join(root,'native/build/extension-control-workspace-oracle.json')),dir=path.dirname(output),test=path.join(dir,'extension-control-workspace-owned.test.ts'),config=path.join(dir,'extension-control-workspace-owned.config.mjs');
if(!output.startsWith(path.join(root,'native','build')+path.sep))throw Error('Output outside native build');fs.mkdirSync(dir,{recursive:true});
fs.writeFileSync(test,`import {it,expect,vi} from 'vitest';
import {createDocument} from '@/core/document';
import {useWorkspace} from '@/store/workspace';
import {beginCanvasToolGesture,clearCanvasToolGestures} from '@/core/canvas-tool-gesture-lock';
import {writeFileSync} from 'node:fs';
it('runs actual tool setter ordering',()=>{
 const cases=[];
 for(const mode of ['same','unavailable','gesture']){
  localStorage.clear();clearCanvasToolGestures();useWorkspace.setState({sessions:[],activeId:null});const document=createDocument('Tool contract',4,3,'rgba',false);useWorkspace.getState().addSession(document);useWorkspace.getState().setTool('pencil');
  const state=useWorkspace.getState(),session=state.sessions[0],trace=[];
  const stop=vi.spyOn(state,'commitFloatingPaste').mockImplementation(()=>{trace.push('commit');});
  if(mode==='unavailable')session.selectedGroupIds=['group-fixture'];if(mode==='gesture')beginCanvasToolGesture(1);
  state.setTool(mode==='same'?'pencil':'airbrush');const after=useWorkspace.getState().sessions[0];
  expect(trace.length).toBe(mode==='gesture'?0:1);expect(after.tool).toBe('pencil');cases.push({mode,trace,tool:after.tool});stop.mockRestore();clearCanvasToolGestures();
 }
 writeFileSync(${JSON.stringify(output)},JSON.stringify({cases}));
});`);
fs.writeFileSync(config,'export default '+JSON.stringify({root,resolve:{alias:{'@':path.join(root,'legacy/src/renderer/src'),'@shared':path.join(root,'legacy/src/shared')}},test:{globals:true,environment:'jsdom',setupFiles:[path.join(root,'legacy/src/renderer/src/test/setup.ts')],include:[path.relative(root,test).replaceAll('\\','/')],maxWorkers:1}}));
const result=spawnSync(process.execPath,[path.join(root,'legacy/node_modules/vitest/vitest.mjs'),'run','--config',config],{cwd:path.join(root,'legacy'),stdio:'inherit',windowsHide:true});if(result.error)throw result.error;process.exit(result.status??1);
