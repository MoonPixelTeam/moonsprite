const fs=require('node:fs'),path=require('node:path'),{spawnSync}=require('node:child_process');
const root=path.resolve(process.argv[2]),output=path.resolve(process.argv[3]),dir=path.dirname(output);if(!output.startsWith(path.join(root,'native','build')+path.sep))throw Error('Output outside native build');fs.mkdirSync(dir,{recursive:true});
const upng=require(path.join(root,'legacy/node_modules/upng-js'));const referencePng='data:image/png;base64,'+Buffer.from(upng.encode([new Uint8Array([51,34,17,255]).buffer],1,1,0)).toString('base64');
const test=path.join(dir,'save-policy-owned.test.ts'),config=path.join(dir,'save-policy-owned.config.mjs');
fs.writeFileSync(test,`import {createDocument,getActiveLayer} from '@/core/document'
import {ensureAnimationDocument} from '@/core/animation'
import {documentSaveCompatibility} from '@/core/document-save-policy'
import {writeFileSync} from 'node:fs'
it('records actual save compatibility categories',()=>{
 const cases=[];
 for(const indexed of [false,true])for(const feature of ['opaque','transparent','partial','many','offset','opacity','orphan-tiles','timelapse-enabled','timelapse-recorded','orphan-tile-cel','brush-resource','slice-resource','reference-resource','canvas-reference-resource','combined-resources'])for(const format of ['moonsprite','png-auto','jpeg','webp','svg','ico','bmp','gif','psd','ase','aseprite']){
  const w=feature==='many'?256:2,d=createDocument('policy',w,1,indexed?'indexed':'rgba'),l=getActiveLayer(d),t=ensureAnimationDocument(d);d.palette=[{id:1,name:'red',color:{r:200,g:20,b:10,a:255}},{id:2,name:'semi',color:{r:10,g:30,b:80,a:128}},{id:3,name:'clear',color:{r:1,g:2,b:3,a:0}}];d.paletteOrder=[1,2,3];
  if(feature==='many'){d.palette=Array.from({length:256},(_,i)=>({id:i+1,name:String(i),color:{r:i,g:0,b:0,a:255}}));d.paletteOrder=d.palette.map(p=>p.id);}
  for(let i=0;i<w;i++){const entry=feature==='many'?d.palette[i]:d.palette[feature==='partial'?1:feature==='transparent'?2:0];if(indexed)l.pixels[i]=entry.id;else l.pixels.set([entry.color.r,entry.color.g,entry.color.b,entry.color.a],i*4);}
  const cel=t.cels[0];cel.surface={width:l.width,height:l.height,offsetX:l.offsetX,offsetY:l.offsetY,format:l.format,pixels:l.pixels};
  if(feature==='offset'){l.offsetX=1;cel.surface.offsetX=1;}if(feature==='opacity')l.opacity=.5;
  if(feature==='orphan-tiles')d.tilesets=[{id:'unused',name:'unused',tileWidth:1,tileHeight:1,columns:1,rows:1,tileIds:['tile'],pixels:new Uint8ClampedArray(4)}];
  if(feature==='timelapse-enabled'||feature==='timelapse-recorded')d.timelapse={enabled:true,snapshots:feature==='timelapse-recorded'?[{}]:[]};
  if(feature==='orphan-tile-cel')cel.tilemap={tileWidth:1,tileHeight:1,columns:w,rows:1,cells:Array(w).fill(null)};
  if(feature==='brush-resource'||feature==='combined-resources')d.customBrushes=[{id:'brush-resource',name:'Brush',width:1,height:1,coverage:new Uint8Array([255]),colors:new Uint32Array([0xff112233])} as any];
  if(feature==='slice-resource'||feature==='combined-resources')d.slices=[{id:'slice-resource',name:'Slice',x:0,y:0,width:1,height:1} as any];
  if(feature==='reference-resource'||feature==='combined-resources')d.referenceImages=[{id:'reference-resource',width:1,height:1,pixels:new Uint8ClampedArray([51,34,17,255])} as any];
  if(feature==='canvas-reference-resource'||feature==='combined-resources')d.canvasReferences=[{id:'canvas-reference-resource',name:'Canvas reference',src:${JSON.stringify(referencePng)},x:0,y:0,width:1,height:1,angle:0,flipX:false,flipY:false,locked:false} as any];
  cases.push({indexed,feature,format,issues:documentSaveCompatibility(d,format as any).sort()});
 }writeFileSync(${JSON.stringify(output)},JSON.stringify({cases},null,2));expect(cases.length).toBe(330);
});`);
fs.writeFileSync(config,'export default '+JSON.stringify({root,resolve:{alias:{'@':path.join(root,'legacy/src/renderer/src'),'@shared':path.join(root,'legacy/src/shared')}},test:{globals:true,environment:'jsdom',setupFiles:[path.join(root,'legacy/src/renderer/src/test/setup.ts')],include:[path.relative(root,test).replaceAll('\\','/')],maxWorkers:1}}));
const result=spawnSync(process.execPath,[path.join(root,'legacy/node_modules/vitest/vitest.mjs'),'run','--config',config],{cwd:path.join(root,'legacy'),stdio:'inherit',windowsHide:true});if(result.error)throw result.error;process.exit(result.status??1);