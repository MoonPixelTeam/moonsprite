const fs=require('node:fs'),path=require('node:path'),{spawnSync}=require('node:child_process');
const root=path.resolve(__dirname,'../..'),out=path.resolve(process.argv[2]||path.join(root,'native/build/tween-canvas-owned/oracle.json')),dir=path.dirname(out);
fs.mkdirSync(dir,{recursive:true});
const test=path.join(dir,'tween-canvas-owned.test.ts'),config=path.join(dir,'tween-canvas-owned.config.mjs');
fs.writeFileSync(test,`import {createDocument,writeLayerColor} from '@/core/document-model'
import {syncActiveAnimationFrame} from '@/core/animation'
import {DEFAULT_ANIMATION_TWEEN,prepareAnimationTween} from '@/core/animation-tween'
import {writeFileSync} from 'node:fs'
it('records actual tween canvas admission',()=>{
 const rows=[];
 for(const mode of ['transform','crossfade','morph'])for(const crop of [false,true])for(const [width,height,dx,dy] of [[1025,1,0,0],[1,1025,0,0],[16384,1,0,0],[16385,1,0,0],[8192,2048,0,0],[8193,2048,0,0],[1024,2,-2,-1],[16384,1,16384,0],[16384,1,-1,0],[20000,1,0,0]]){
 const d=createDocument('limits',1,1,'rgba',false),layer=d.layers[0];writeLayerColor(d,layer,0,{r:17,g:34,b:51,a:255});syncActiveAnimationFrame(d);
 const t=d.animation!,first=t.frames[0].id,original=t.cels.find(c=>c.layerId===layer.id&&c.frameId===first)!;
 t.frames.push({id:'end',duration:100});t.cels.push({...original,id:'end-cel',frameId:'end',surface:{format:'rgba',width:1,height:1,offsetX:dx,offsetY:dy,pixels:new Uint8ClampedArray([17,34,51,255])}});
 d.width=width;d.height=height;
 const options={...DEFAULT_ANIMATION_TWEEN,scope:mode==='transform'?'frame':'between',betweenMode:mode==='crossfade'?'crossfade':'morph',frameCount:1,offsetX:dx,offsetY:dy,autoCropCanvas:crop};
 let accepted=false,canvas=null;try{const result=prepareAnimationTween(d,first,layer.id,options);accepted=true;canvas=result.canvasBounds??{x:0,y:0,width,height};}catch{}
 rows.push({mode,crop,width,height,dx,dy,accepted,canvas});
 }expect(rows.length).toBe(60);expect(rows.some(r=>r.accepted&&r.width>1024)).toBe(true);writeFileSync(${JSON.stringify(out)},JSON.stringify({cases:rows},null,2));
});`);
fs.writeFileSync(config,'export default '+JSON.stringify({root,resolve:{alias:{'@':path.join(root,'legacy/src/renderer/src'),'@shared':path.join(root,'legacy/src/shared')}},test:{globals:true,environment:'jsdom',setupFiles:[path.join(root,'legacy/src/renderer/src/test/setup.ts')],include:[path.relative(root,test).replaceAll('\\','/')],maxWorkers:1}}));
const result=spawnSync(process.execPath,[path.join(root,'legacy/node_modules/vitest/vitest.mjs'),'run','--config',config],{cwd:path.join(root,'legacy'),stdio:'inherit',windowsHide:true});if(result.error)throw result.error;process.exit(result.status??1);
