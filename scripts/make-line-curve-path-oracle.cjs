// Execute the actual legacy brush, line, perfect-tail and PixelEdit functions.
const fs=require('fs'),path=require('path'),{pathToFileURL,fileURLToPath}=require('url');
const {registerHooks,stripTypeScriptTypes}=require('node:module');
const root=path.resolve(process.argv[2]),out=path.resolve(process.argv[3]),legacy=path.join(root,'legacy');
function eraseTypeImports(source){
 const imports=/import\s*\{([^}]+)\}\s*from\s*(['"])([^'"]+)\2\s*;?/g;
 const body=source.replace(imports,'').replace(/\/\*[\s\S]*?\*\//g,'').replace(/\/\/[^\n]*/g,'');
 return source.replace(imports,(_all,names,quote,specifier)=>{const keep=names.split(',').map(n=>n.trim()).filter(Boolean).filter(n=>{const local=n.split(/\s+as\s+/).at(-1);return new RegExp('\\b'+local+'\\b').test(body);});return keep.length?'import {'+keep.join(',')+'} from '+quote+specifier+quote+';':'import '+quote+specifier+quote+';';});
}
registerHooks({
 resolve(specifier,context,next){
  let target;
  if(specifier.startsWith('@/'))target=path.join(legacy,'src/renderer/src',specifier.slice(2));
  else if(specifier.startsWith('@shared/'))target=path.join(legacy,'src/shared',specifier.slice(8));
  else if(specifier.startsWith('.')&&context.parentURL?.startsWith('file:'))target=path.resolve(path.dirname(fileURLToPath(context.parentURL)),specifier);
  if(target&&target.endsWith("?url")&&fs.existsSync(target.slice(0,-4)))return {url:pathToFileURL(target.slice(0,-4)).href+"?url",shortCircuit:true};
  if(target)for(const candidate of [target,target+'.ts',path.join(target,'index.ts')])if(fs.existsSync(candidate)&&fs.statSync(candidate).isFile())return {url:pathToFileURL(candidate).href,shortCircuit:true};
  try{return next(specifier,context);}catch(error){
   if(specifier.startsWith('.')||specifier.startsWith('node:')||specifier.startsWith('file:'))throw error;
   const store=path.join(legacy,'node_modules/.pnpm'),name=specifier.split('/')[0],matches=fs.readdirSync(store).filter(n=>n.startsWith(name+'@'));
   if(matches.length!==1)throw error;
   return {url:pathToFileURL(require.resolve(path.join(store,matches[0],'node_modules',specifier))).href,shortCircuit:true};
  }
 },
 load(url,context,next){
  if(url.startsWith("file:")&&url.endsWith(".json"))return {format:"module",source:"export default "+fs.readFileSync(fileURLToPath(url),"utf8"),shortCircuit:true};
  if(url.endsWith('?url'))return {format:'module',source:'export default '+JSON.stringify(url),shortCircuit:true};
  if(url.startsWith('file:')&&url.endsWith('.ts')){
   const input=fs.readFileSync(fileURLToPath(url),'utf8').replace('import { BrushGradientSample,','import { type BrushGradientSample,').replace(', BrushGradientSample,',', type BrushGradientSample,').replace(/, BrushMaskPoint(?=[, }])/g,', type BrushMaskPoint').replace(/import \{([^}]+)\} from (['"])upng-js\2/g,"import UPNG from 'upng-js';const {$1}=UPNG");
   return {format:'module',source:eraseTypeImports(stripTypeScriptTypes(input,{mode:'transform'})),shortCircuit:true};
  }
  return next(url,context);
 }
});
globalThis.window=Object.assign(globalThis,{requestAnimationFrame(callback){return setTimeout(callback,0);},cancelAnimationFrame:clearTimeout,addEventListener(){},removeEventListener(){},dispatchEvent(){return true;},localStorage:{getItem(){return null;},setItem(){},removeItem(){}}});
(async()=>{
 const imp=p=>import(pathToFileURL(path.join(legacy,'src/renderer/src',p)));
 const model=await imp('core/document-model.ts'),history=await imp('core/history.ts'),brushes=await imp('core/tools-brush.ts'),raster=await imp('core/raster.ts');
 const {sessionFromDocument}=await imp('store/workspace-session.ts');
 const {createCanvasPreviewPixels}=await imp('components/canvas-render-preview-pixels.ts');
 const {createCanvasBrushPath}=await imp('components/canvas-render-brush-path.ts');
 const variants=[{size:1,shape:'square',angle:0},{size:7,shape:'square',angle:0},{size:4,shape:'square',angle:37},{size:5,shape:'line',angle:37},{size:5,shape:'round',angle:37},{size:4,shape:'square',angle:-27,width:2,height:2,intrinsicSize:true,coverage:[255,128,0,64],colors:[0x800000ff,0xff00ff00,0,0x40ffffff]},{size:4,shape:'square',angle:37,width:2,height:2,intrinsicSize:false,coverage:[255,128,0,64],colors:[0x800000ff,0xff00ff00,0,0x40ffffff]}];
 const cases=[],w=17,h=13,points=[{x:2,y:2},{x:3,y:2},{x:3,y:3},{x:5,y:4},{x:7,y:4},{x:10,y:7}];
 for(const curve of [false,true])for(let variant=0;variant<variants.length;variant++)for(let ink=0;ink<3;ink++){
  const v=variants[variant],opacity=[0,37,100][(variant+ink)%3],color=[0xff0000ff,0x800000ff,0x00123456][(variant+ink)%3];
  const d=model.createDocument('line path',w,h,'rgba',false),l=d.layers[0];const initial=Array.from({length:w*h},(_,i)=>[0xff203040,0x80665544,0,0x00123456][i%4]);l.pixels=new Uint8ClampedArray(new Uint32Array(initial).buffer);
  const canvas=()=>Array.from({length:w*h},(_,i)=>model.readLayerPackedAt(d,l,i%w,Math.floor(i/w))??0),before=canvas();
  const session=sessionFromDocument(d);Object.assign(session,{tool:'line',lineKind:curve?'curve':'line',brushShape:v.shape,brushSize:v.size,brushOpacity:opacity,brushAngle:v.angle,inkMode:['simple','copy-alpha-color','lock-alpha'][ink],symmetryAxes:[]});
  const image=v.coverage?{...v,id:'path-fixture',coverage:new Uint8Array(v.coverage),colors:new Uint32Array(v.colors)}:null;
  const copy={x:0,y:0,originX:0,originY:0,fromX:0,fromY:0,toX:w,toY:h},view={...session.view,zoom:1,tileRepeatMode:'off'},deviceScale={x:1,y:1};
  const previewPixels=createCanvasPreviewPixels({currentSession:session,document:d,currentActiveLayer:l,isolatedLayerMask:null,previewOriginX:0,previewOriginY:0,view,deviceScale,repeatCopies:[copy],checkerboard:{},context:{},compositePointSamplerRef:{current:{document:d,revision:session.contentRevision,sampler:(x,y)=>model.readLayerColorAt(d,l,x,y)}},compositeReplacementSamplerRef:{current:{document:d,revision:session.revision,layerId:l.id,sampler:(_x,_y,replacement)=>replacement}}});
  const display=[...before];const fill=entries=>{for(const e of entries)for(let y=e.pixelRect.y;y<e.pixelRect.y+e.pixelRect.height;y++)for(let x=e.pixelRect.x;x<e.pixelRect.x+e.pixelRect.width;x++)if(x>=0&&y>=0&&x<w&&y<h)display[y*w+x]=raster.packColor(e.color);};
  const renderer=createCanvasBrushPath({session,currentSession:session,document:d,currentActiveLayer:l,activeLayer:l,activeBrushImage:image,activeBrushTexture:'solid',activeBrushDither:undefined,activeBrushPreviewMode:'paint',brushPatternOrigin:()=>({x:points[0].x,y:points[0].y}),optimizedRotationEnabled:true,proceduralAntialiasStrength:0,symmetryCenter:{x:w/2,y:h/2},view,deviceScale,repeatCopies:[copy],previewPixelPlacements:previewPixels.previewPixelPlacements,previewColorAt:previewPixels.previewColorAt,fillPreviewPixelRects:fill,drawPreviewPixel:()=>[],drawTilemapEditPreviewTiles:()=>false,queueTilesetTilePreview:()=>{},balancedStraightLines:false});
  renderer.drawBrushPathPreview(points,raster.unpackColor(color),false,undefined,null);
  const edit=history.beginPixelEdit(l.id);brushes.paintBrushPath(d,l,edit,points,v.size,raster.unpackColor(color),null,v.shape,'solid',1,image,undefined,0,'paint',{x:points[0].x,y:points[0].y},undefined,undefined,'off',undefined,true,v.angle,session.inkMode);
  const after=canvas(),entry=history.commitPixelEdit(d,edit,'path');entry?.undo();const undo=canvas();entry?.redo();const redo=canvas();
  cases.push({name:`${curve?'curve':'line'}-${variant}-${ink}`,w,h,curve,variant:v,opacity,color,ink,points,initial,before,display,after,undo,redo,changed:!!entry});
 }
 fs.mkdirSync(path.dirname(out),{recursive:true});fs.writeFileSync(out,JSON.stringify({cases}));console.log(cases.length+' actual legacy path previews and commits');
})().catch(error=>{console.error(error);process.exitCode=1;});
