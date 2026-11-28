const fs=require('node:fs'),path=require('node:path'),child=require('node:child_process');
const root=path.resolve(process.argv[2]),legacy=path.join(root,'legacy'),out=path.join(root,'native/build/desktop-startup');fs.mkdirSync(out,{recursive:true});
const source=`
import { beforeEach, expect, it } from 'vitest'
import { useWorkspace } from '@/store/workspace'
import { createDocument } from '@/core/document-model'
import { encodeProject } from '@/core/project-format'
import { DEFAULT_EDITOR_PREFERENCES, saveEditorPreferences } from '@/core/file-preferences'
const initial={count:useWorkspace.getState().sessions.length,active:useWorkspace.getState().activeId};
beforeEach(()=>{localStorage.clear();useWorkspace.setState({sessions:[],activeId:null,message:null,saveProgress:null,dialog:null});saveEditorPreferences({...DEFAULT_EDITOR_PREFERENCES,localHistoryEnabled:false})})
it('actual workspace starts without a document',()=>{expect(initial).toEqual({count:0,active:null})});
it('actual file opens preserve explicit clean tabs and repeated opens create sessions',async()=>{
 const a=createDocument('first',2,1,'rgba',false),b=createDocument('second',2,1,'rgba',false),bytesA=encodeProject(a),bytesB=encodeProject(b);
 Object.defineProperty(window,'moonSprite',{configurable:true,writable:true,value:{readBinary:async(path:string)=>path.includes('first')?bytesA:bytesB,getResourceInfo:async()=>({totalBytes:8000000000,freeBytes:4000000000})}});
 expect(await useWorkspace.getState().openPath('C:/owned/first.moonsprite')).toBe(true);expect(useWorkspace.getState().sessions).toHaveLength(1);const first=useWorkspace.getState().activeId;
 expect(await useWorkspace.getState().openPath('C:/owned/first.moonsprite')).toBe(true);expect(useWorkspace.getState().sessions).toHaveLength(2);expect(useWorkspace.getState().activeId).not.toBe(first);
 const blank=createDocument('explicit new',2,1,'rgba',false);useWorkspace.getState().addSession(blank);expect(useWorkspace.getState().sessions).toHaveLength(3);
 expect(await useWorkspace.getState().openPath('C:/owned/second.moonsprite')).toBe(true);expect(useWorkspace.getState().sessions).toHaveLength(4);expect(useWorkspace.getState().sessions.some(s=>s.document.id===blank.id)).toBe(true);
 expect(await useWorkspace.getState().openPath('C:/owned/first.moonsprite')).toBe(true);expect(useWorkspace.getState().activeId).not.toBe(first);expect(useWorkspace.getState().sessions).toHaveLength(5);
});
`;
fs.writeFileSync(path.join(out,'startup.test.ts'),source);const posix=p=>p.replaceAll('\\','/');const config={root:posix(legacy),resolve:{alias:{'@':posix(path.join(legacy,'src/renderer/src')),'@shared':posix(path.join(legacy,'src/shared')),vitest:posix(path.join(legacy,'node_modules/vitest/dist/index.js'))}},test:{include:[posix(path.join(out,'startup.test.ts'))],environment:'jsdom',setupFiles:[posix(path.join(legacy,'src/renderer/src/test/setup.ts'))]}};
fs.writeFileSync(path.join(out,'vitest.config.mjs'),'export default '+JSON.stringify(config));const run=child.spawnSync(process.execPath,[path.join(legacy,'node_modules/vitest/vitest.mjs'),'run','--config',path.join(out,'vitest.config.mjs'),'--maxWorkers','1'],{cwd:legacy,stdio:'inherit'});process.exitCode=run.status??1;
