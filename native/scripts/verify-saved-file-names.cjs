const fs=require('node:fs'),path=require('node:path'),child=require('node:child_process');
const root=path.resolve(process.argv[2]),legacy=path.join(root,'legacy'),out=path.join(root,'native/build/saved-file-names');fs.mkdirSync(out,{recursive:true});
let base=fs.readFileSync(path.join(legacy,'src/renderer/src/store/lua-script-service.test.ts'),'utf8').replace("from './lua-script-service'","from '@/store/lua-script-service'").replace("from './workspace'","from '@/store/workspace'");base=base.slice(0,base.indexOf("describe('Lua script document service'"));
const extra=`
import { vi } from 'vitest'
import { saveDocumentFile } from '@/store/document-file-service'
import { decodeDocumentFile } from '@/core/document-files'
vi.mock('@/store/document-file-service',async(importOriginal)=>({...await importOriginal(),saveDocumentFile:vi.fn()}))
vi.mock('@/core/project-format',async(importOriginal)=>({...await importOriginal(),decodeProject:()=>({name:'embedded archive name'})}))
for(const sourceOnly of [false,true])for(const stale of [false,true])for(const background of [false,true])it('actual save acknowledgement '+[sourceOnly,stale,background],async()=>{
 const document=createDocument('before save',2,1,'rgba');useWorkspace.getState().addSession(document);const session=useWorkspace.getState().sessions[0];document.sourceFilePath='C:/source.png';document.dirty=true;
 const target='D:/目录/另存 多句点.v2.'+(sourceOnly?'PNG':'MoonSprite');
 vi.mocked(saveDocumentFile).mockImplementationOnce(async()=>{if(background){const other=createDocument('other',2,1,'rgba');useWorkspace.getState().addSession(other)}return {filePath:target,revision:session.contentRevision-(stale?1:0),setDocumentFilePath:!sourceOnly}});
 expect(await useWorkspace.getState().saveActive(true)).toBe(true);expect(document.name).toBe(target.split('/').pop());expect(document.dirty).toBe(stale);expect(sourceOnly?document.sourceFilePath:document.filePath).toBe(target);if(background)expect(useWorkspace.getState().activeId).not.toBe(document.id);
});
for(const failure of ['cancel','throw'])it('keeps name on '+failure,async()=>{
 const document=createDocument('preserved name',2,1,'rgba');useWorkspace.getState().addSession(document);document.dirty=true;vi.mocked(saveDocumentFile).mockImplementationOnce(async()=>{if(failure==='throw')throw Error('rejected');return null});expect(await useWorkspace.getState().saveActive(true)).toBe(false);expect(document.name).toBe('preserved name');expect(document.dirty).toBe(true);
});
for(const name of ['多句点.v2','多句点.v2.png'])it('actual native requested stem '+name,async()=>{
 const actual=await vi.importActual<any>('@/store/document-file-service'),document=createDocument('internal',2,1,'rgba');let written='';const api={writeBinaryAtomic:async(path:string)=>{written=path}};
 const result=await actual.saveDocumentFile({api,documentId:document.id,getDocument:()=>({document,revision:1}),saveAs:true,options:{name,format:'moonsprite',directory:'D:/owned'}});expect(result.filePath).toBe('D:/owned/多句点.v2.moonsprite');expect(written).toBe(result.filePath);
});
for(const suffix of ['.moonsprite','.MoonSprite','.moonsprite.bak'])it('actual project file wrapper '+suffix,()=>{
 const file='D:/目录/打开 多句点.v2'+suffix,document=decodeDocumentFile(new Uint8Array(),file);expect(document.name).toBe(file.split('/').pop()!.replace(/\\.bak$/i,''));expect(document.filePath).toBe(suffix.endsWith('.bak')?null:file);
});
`;
fs.writeFileSync(path.join(out,'names.test.ts'),base+extra);const posix=p=>p.replaceAll('\\','/');const config={root:posix(legacy),resolve:{alias:{'@':posix(path.join(legacy,'src/renderer/src')),'@shared':posix(path.join(legacy,'src/shared')),vitest:posix(path.join(legacy,'node_modules/vitest/dist/index.js'))}},test:{include:[posix(path.join(out,'names.test.ts'))],environment:'jsdom',setupFiles:[posix(path.join(legacy,'src/renderer/src/test/setup.ts'))]}};
fs.writeFileSync(path.join(out,'vitest.config.mjs'),'export default '+JSON.stringify(config));const run=child.spawnSync(process.execPath,[path.join(legacy,'node_modules/vitest/vitest.mjs'),'run','--config',path.join(out,'vitest.config.mjs'),'--maxWorkers','1'],{cwd:legacy,stdio:'inherit'});process.exitCode=run.status??1;
