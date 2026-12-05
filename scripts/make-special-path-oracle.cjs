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
 const {sessionFromDocument}=await imp('store/workspace-session.ts');const animation=await imp('core/animation.ts');
 const {createCanvasPreviewPixels}=await imp('components/canvas-render-preview-pixels.ts');
 const {createCanvasBrushPath}=await imp('components/canvas-render-brush-path.ts');
 const variants=[{size:1,shape:'square',angle:0},{size:7,shape:'square',angle:0},{size:4,shape:'square',angle:37},{size:5,shape:'line',angle:37},{size:5,shape:'round',angle:37},{size:4,shape:'square',angle:-27,width:2,height:2,intrinsicSize:true,coverage:[255,128,0,64],colors:[0x800000ff,0xff00ff00,0,0x40ffffff]},{size:4,shape:'square',angle:37,width:2,height:2,intrinsicSize:false,coverage:[255,128,0,64],colors:[0x800000ff,0xff00ff00,0,0x40ffffff]}];
 const cases=[],w=17,h=13,points=[{x:2,y:2},{x:3,y:2},{x:3,y:3},{x:5,y:4},{x:7,y:4},{x:10,y:7}];
 for(const curve of [false,true])for(let variant=0;variant<variants.length;variant++)for(let ink=0;ink<3;ink++){
  const v=variants[variant],opacity=[0,37,100][(variant+ink)%3],color=[0xff0000ff,0x800000ff,0x00123456][(variant+ink)%3];
  const d=model.createDocument('mask path',w,h,'rgba',false),owner=d.layers[0];owner.pixels=new Uint8ClampedArray(new Uint32Array(w*h).fill(0xff563412).buffer);const timeline=animation.ensureAnimationDocument(d);let l=model.createLayerMask(owner.id,w,h,'cel');timeline.layerMasks=[{layerId:owner.id,frameId:timeline.frames[0].id,mask:l}];const initial=Array.from({length:w*h},(_,i)=>[0xff202020,0xff808080,0,0xffe0e0e0][i%4]);l.pixels=new Uint8ClampedArray(new Uint32Array(initial).buffer);
  const canvas=()=>Array.from({length:w*h},(_,i)=>model.readLayerPackedAt(d,l,i%w,Math.floor(i/w))??0),before=canvas();
  const session=sessionFromDocument(d);session.activeLayerMaskId=l.id;l=model.findLayerMask(d,l.id);Object.assign(session,{tool:'line',lineKind:curve?'curve':'line',brushShape:v.shape,brushSize:v.size,brushOpacity:opacity,brushAngle:v.angle,inkMode:['simple','copy-alpha-color','lock-alpha'][ink],symmetryAxes:{horizontal:false,vertical:false,diagonalUp:false,diagonalDown:false}});
  const image=v.coverage?{...v,id:'path-fixture',coverage:new Uint8Array(v.coverage),colors:new Uint32Array(v.colors)}:null;
  const copy={x:0,y:0,originX:0,originY:0,fromX:0,fromY:0,toX:w,toY:h},view={...session.view,zoom:1,tileRepeatMode:'off'},deviceScale={x:1,y:1};
  const previewPixels=createCanvasPreviewPixels({currentSession:session,document:d,currentActiveLayer:l,isolatedLayerMask:l,previewOriginX:0,previewOriginY:0,view,deviceScale,repeatCopies:[copy],checkerboard:{},context:{},compositePointSamplerRef:{current:{document:d,revision:session.contentRevision,sampler:(x,y)=>model.readLayerColorAt(d,l,x,y)}},compositeReplacementSamplerRef:{current:{document:d,revision:session.revision,layerId:l.id,sampler:(_x,_y,replacement)=>replacement}}});
  const display=before.map(p=>raster.packColor(model.layerMaskDisplayColor(raster.unpackColor(p))));const fill=entries=>{for(const e of entries)for(let y=e.pixelRect.y;y<e.pixelRect.y+e.pixelRect.height;y++)for(let x=e.pixelRect.x;x<e.pixelRect.x+e.pixelRect.width;x++)if(x>=0&&y>=0&&x<w&&y<h)display[y*w+x]=raster.packColor(e.color);};
  const renderer=createCanvasBrushPath({session,currentSession:session,document:d,currentActiveLayer:l,activeLayer:l,activeBrushImage:image,activeBrushTexture:'solid',activeBrushDither:undefined,activeBrushPreviewMode:'paint',brushPatternOrigin:()=>({x:points[0].x,y:points[0].y}),optimizedRotationEnabled:true,proceduralAntialiasStrength:0,symmetryCenter:{x:w/2,y:h/2},view,deviceScale,repeatCopies:[copy],previewPixelPlacements:previewPixels.previewPixelPlacements,previewColorAt:previewPixels.previewColorAt,fillPreviewPixelRects:fill,drawPreviewPixel:()=>[],drawTilemapEditPreviewTiles:()=>false,queueTilesetTilePreview:()=>{},balancedStraightLines:false});
  renderer.drawBrushPathPreview(points,raster.unpackColor(color),false,undefined,null);
  const edit=history.beginPixelEdit(l.id);brushes.paintBrushPath(d,l,edit,points,v.size,raster.unpackColor(color),null,v.shape,'solid',1,image,undefined,0,'paint',{x:points[0].x,y:points[0].y},undefined,undefined,'off',undefined,true,v.angle,session.inkMode);
  const after=canvas(),entry=history.commitPixelEdit(d,edit,'path');entry?.undo();const undo=canvas();entry?.redo();const redo=canvas();
  cases.push({name:`${curve?'curve':'line'}-${variant}-${ink}`,w,h,curve,variant:v,opacity,color,ink,points,initial,before,display,after,undo,redo,changed:!!entry});
 }
 const tiles=await imp('core/tilemap.ts'),free=await imp('core/free-tile.ts');
 const resourceVariants=[...variants,{...variants[3],dither:true,symmetry:true,clipped:true},{...variants[5],paintMode:'pattern-source'},{...variants[5],paintMode:'pattern-target'},{...variants[3],symmetry:true}];
 for(const mode of ['edit','hybrid','create','free','placeholder-edit','placeholder-hybrid'])for(let variant=0;variant<resourceVariants.length;variant++)for(let ink=0;ink<3;ink++){
  const v=resourceVariants[variant],opacity=[0,37,100][(variant+ink)%3],color=[0xff0000ff,0x800000ff,0x00123456][(variant+ink)%3];
  const d=model.createDocument('resource preview',w,h,'rgba',false),layer=d.layers[0],timeline=animation.ensureAnimationDocument(d),cel=timeline.cels[0];
  const placeholder=mode.startsWith('placeholder'),tile=placeholder?[0,0,0,0]:[0x800000ff,0xff00ff00,0,0xffe0e0e0];
  const set=tiles.createBlankTileset('set','Set',2,2,'tile',1);tiles.writeTilesetTilePixels(set,'tile',new Uint8ClampedArray(new Uint32Array(tile).buffer));d.tilesets=[set];
  layer.kind=mode==='free'?'free-tile':'tilemap';
  if(mode==='free'){
   layer.freeTileSetId='collection';layer.freeTileSources=[{id:'source',name:'Source',tilesetId:'set',visible:true,locked:false,opacity:1,blendMode:'normal',offsetX:0,offsetY:0}];
   cel.freeTiles={instances:[{id:'one',sourceId:'source',x:2,y:2},{id:'two',sourceId:'source',x:8,y:4,rotation:1,flipHorizontal:true}]};
   cel.surface=free.renderFreeTileSurface(cel.freeTiles,free.freeTileSourceRefs(layer.freeTileSources,d.tilesets),'rgba',w,h);
  }else{
   layer.tilemapTilesetId='set';cel.tilemap=tiles.createTilemapCelData(w,h,2,2);
   for(let i=0;i<cel.tilemap.cells.length;i++)cel.tilemap.cells[i]=i%5===4?null:{tilesetId:'set',tileId:'tile',rotation:i%4,flipHorizontal:i%3===0};
   cel.surface=tiles.renderTilemapSurface(cel.tilemap,d.tilesets,'rgba');
  }
  animation.refreshActiveAnimationFrame(d);
  const session=sessionFromDocument(d);Object.assign(session,{tool:'line',lineKind:'curve',tilemapMode:mode.replace('placeholder-',''),brushShape:v.shape,brushSize:v.size,brushOpacity:opacity,brushAngle:v.angle,inkMode:['simple','copy-alpha-color','lock-alpha'][ink],symmetryAxes:v.symmetry?{horizontal:true,vertical:true,diagonalUp:false,diagonalDown:false}:{},selection:v.clipped?{x:1,y:1,width:9,height:7}:null});
  const image=v.coverage?{...v,id:'path-fixture',coverage:new Uint8Array(v.coverage),colors:new Uint32Array(v.colors)}:null;
  const before=Array.from({length:w*h},(_,i)=>model.readLayerPackedAt(d,layer,i%w,Math.floor(i/w))??0),display=[...before];
  const copy={x:0,y:0,originX:0,originY:0,fromX:0,fromY:0,toX:w,toY:h},view={...session.view,zoom:1,tileRepeatMode:'off'},deviceScale={x:1,y:1};
  const preview=createCanvasPreviewPixels({currentSession:session,document:d,currentActiveLayer:layer,previewOriginX:0,previewOriginY:0,view,deviceScale,repeatCopies:[copy],checkerboard:{},context:{},compositePointSamplerRef:{current:{document:d,revision:session.contentRevision,sampler:(x,y)=>model.readLayerColorAt(d,layer,x,y)}},compositeReplacementSamplerRef:{current:{document:d,revision:session.revision,layerId:layer.id,sampler:(_x,_y,replacement)=>replacement}}});
  const fill=entries=>{for(const e of entries)for(let y=e.pixelRect.y;y<e.pixelRect.y+e.pixelRect.height;y++)for(let x=e.pixelRect.x;x<e.pixelRect.x+e.pixelRect.width;x++)if(x>=0&&y>=0&&x<w&&y<h)display[y*w+x]=raster.packColor(e.color);};
  const drawTiles=modified=>{const visual={...set,pixels:new Uint8ClampedArray(set.pixels)};for(const [id,pixels] of modified)tiles.writeTilesetTilePixels(visual,id,pixels);const s=tiles.renderTilemapSurface(cel.tilemap,[visual],'rgba');for(let y=0;y<h;y++)for(let x=0;x<w;x++){const at=(y*s.width+x)*4;display[y*w+x]=raster.packColor({r:s.pixels[at],g:s.pixels[at+1],b:s.pixels[at+2],a:s.pixels[at+3]});}return true;};
  const renderer=createCanvasBrushPath({session,currentSession:session,document:d,currentActiveLayer:layer,activeLayer:layer,activeBrushImage:image,activeBrushTexture:'solid',activeBrushDither:v.dither?{enabled:true,template:'bayer-4',stage:8}:undefined,activeBrushPreviewMode:v.paintMode??'paint',brushPatternOrigin:()=>{const a=brushes.brushStampAnchor(v.size,image);return {x:points[0].x-a.x,y:points[0].y-a.y};},optimizedRotationEnabled:true,proceduralAntialiasStrength:0,symmetryCenter:{x:w/2,y:h/2},view,deviceScale,repeatCopies:[copy],previewPixelPlacements:preview.previewPixelPlacements,previewColorAt:preview.previewColorAt,previewLayerColorAt:preview.previewLayerColorAt,fillPreviewPixelRects:fill,drawPreviewPixel:()=>[],drawTilemapEditPreviewTiles:drawTiles,queueTilesetTilePreview:()=>{},balancedStraightLines:false});
  renderer.drawBrushPathPreview(points,raster.unpackColor(color),false,undefined,session.selection);
  cases.push({name:`resource-${mode}-${variant}-${ink}`,target:mode,w,h,curve:true,variant:v,opacity,color,ink,points,tile,before,display});
 }

 const {renderCanvasShapePreview}=await imp('components/canvas-render-shape-preview.ts');const shapes=await imp('core/tools-shapes.ts');const {polygonLassoPreviewPoints}=await imp('core/canvas-input-path.ts');
 const configs=[{bounds:{x:1,y:2,width:8,height:6},angle:0,radius:0,stroke:1,color:0xff0000ff,opacity:100},{bounds:{x:-2,y:-1,width:10,height:8},angle:0,radius:2,stroke:3,color:0x800000ff,opacity:37,symmetric:true},{bounds:{x:3,y:2,width:8,height:7},angle:37,radius:0,stroke:2,color:0x00123456,opacity:100,clipped:true},{bounds:{x:2,y:2,width:9,height:6},angle:90,radius:2,stroke:5,color:0xff0000ff,opacity:0,symmetric:true,clipped:true},{bounds:{x:1.5,y:2.5,width:8,height:6},angle:0,radius:1,stroke:2,color:0x800000ff,opacity:37}];
 for(const target of ['raster','mask','edit','hybrid','create','free'])for(const kind of ['rectangle','rectangle-outline','ellipse','ellipse-outline','polygon','freeform'])for(let n=0;n<configs.length+((kind==='polygon'||kind==='freeform')?1:0);n++){
  const c=configs[n]??{...configs[0],symmetric:true},d=model.createDocument('regular preview',w,h,'rgba',false),owner=d.layers[0],timeline=animation.ensureAnimationDocument(d),cel=timeline.cels[0];let layer=owner,tile,initial;
  if(target==='mask'){
   owner.pixels=new Uint8ClampedArray(new Uint32Array(w*h).fill(0xff563412).buffer);cel.surface.pixels=owner.pixels;
   layer=model.createLayerMask(owner.id,w,h,'cel');timeline.layerMasks=[{layerId:owner.id,frameId:timeline.frames[0].id,mask:layer}];initial=Array.from({length:w*h},(_,i)=>[0xff202020,0xff808080,0,0xffe0e0e0][i%4]);layer.pixels=new Uint8ClampedArray(new Uint32Array(initial).buffer);
  }else if(target==='raster'){
   initial=Array.from({length:w*h},(_,i)=>[0xff563412,0x80332211,0,0x00123456][i%4]);owner.pixels=new Uint8ClampedArray(new Uint32Array(initial).buffer);cel.surface.pixels=owner.pixels;
  }else{
   tile=[0x800000ff,0xff00ff00,0,0xffe0e0e0];const set=tiles.createBlankTileset('set','Set',2,2,'tile',1);tiles.writeTilesetTilePixels(set,'tile',new Uint8ClampedArray(new Uint32Array(tile).buffer));d.tilesets=[set];owner.kind=target==='free'?'free-tile':'tilemap';
   if(target==='free'){owner.freeTileSetId='collection';owner.freeTileSources=[{id:'source',name:'Source',tilesetId:'set',visible:true,locked:false,opacity:1,blendMode:'normal',offsetX:0,offsetY:0}];cel.freeTiles={instances:[{id:'one',sourceId:'source',x:2,y:2},{id:'two',sourceId:'source',x:8,y:4,rotation:1,flipHorizontal:true}]};cel.surface=free.renderFreeTileSurface(cel.freeTiles,free.freeTileSourceRefs(owner.freeTileSources,d.tilesets),'rgba',w,h);}
   else{owner.tilemapTilesetId='set';cel.tilemap=tiles.createTilemapCelData(w,h,2,2);for(let i=0;i<cel.tilemap.cells.length;i++)cel.tilemap.cells[i]=i%5===4?null:{tilesetId:'set',tileId:'tile',rotation:i%4,flipHorizontal:i%3===0};cel.surface=tiles.renderTilemapSurface(cel.tilemap,d.tilesets,'rgba');}
  }
  animation.refreshActiveAnimationFrame(d);const session=sessionFromDocument(d);if(target==='mask'){session.activeLayerMaskId=layer.id;layer=model.findLayerMask(d,layer.id);}
  const pathShape=kind==='polygon'||kind==='freeform',balanced=kind==='polygon'&&n%2===1;
  const paths=[[{x:2,y:2},{x:10,y:2},{x:10,y:8}],[{x:-2,y:-1},{x:9,y:1},{x:1,y:9}],[{x:2,y:2},{x:11,y:8},{x:2,y:8},{x:11,y:2}],[{x:2,y:2}],[{x:2,y:2},{x:10,y:6}],[]];
  const path=paths[n],pointer={x:3+n,y:8-n},movedPointer={x:pointer.x+2,y:pointer.y+1};
  const axes={horizontal:!!c.symmetric,vertical:!!c.symmetric,diagonalUp:false,diagonalDown:false},selection=c.clipped?{x:1,y:1,width:11,height:9,mask:Uint8Array.from({length:99},(_,i)=>i%5?1:0)}:null;
  Object.assign(session,{tool:'shape',shapeKind:kind,brushSize:c.stroke,brushOpacity:c.opacity,inkMode:'lock-alpha',tilemapMode:target,symmetryAxes:axes,selection});
  const bounds=c.angle===0?{...c.bounds,x:Math.round(c.bounds.x),y:Math.round(c.bounds.y)}:c.bounds,movedBounds={...bounds,x:bounds.x+2,y:bounds.y+1};
  const canvas=()=>Array.from({length:w*h},(_,i)=>model.readLayerPackedAt(d,layer,i%w,Math.floor(i/w))??0),before=canvas();
  const render=(box,color,moving=false)=>{
   const display=before.map(p=>target==='mask'?raster.packColor(model.layerMaskDisplayColor(raster.unpackColor(p))):p),copy={x:0,y:0,originX:0,originY:0,fromX:0,fromY:0,toX:w,toY:h},view={...session.view,zoom:1,tileRepeatMode:'off'},deviceScale={x:1,y:1};
   const preview=createCanvasPreviewPixels({currentSession:session,document:d,currentActiveLayer:layer,isolatedLayerMask:target==='mask'?layer:undefined,previewOriginX:0,previewOriginY:0,view,deviceScale,repeatCopies:[copy],checkerboard:{},context:{},compositePointSamplerRef:{current:{document:d,revision:session.contentRevision,sampler:(x,y)=>model.readLayerColorAt(d,layer,x,y)}},compositeReplacementSamplerRef:{current:{document:d,revision:session.revision,layerId:layer.id,sampler:(_x,_y,replacement)=>replacement}}});
   const renderer=createCanvasBrushPath({session,currentSession:session,document:d,currentActiveLayer:layer,activeLayer:layer,activeBrushImage:null,activeBrushTexture:'solid',activeBrushDither:undefined,activeBrushPreviewMode:'paint',brushPatternOrigin:()=>({x:0,y:0}),optimizedRotationEnabled:true,proceduralAntialiasStrength:0,symmetryCenter:{x:w/2,y:h/2},view,deviceScale,repeatCopies:[copy],previewPixelPlacements:preview.previewPixelPlacements,previewColorAt:preview.previewColorAt,previewLayerColorAt:preview.previewLayerColorAt,fillPreviewPixelRects:()=>{},drawPreviewPixel:(x,y,color)=>{if(x>=0&&y>=0&&x<w&&y<h)display[y*w+x]=raster.packColor(color);return [];},drawTilemapEditPreviewTiles:()=>{throw Error('Regular shape must not preview shared tile resources');},queueTilesetTilePreview:()=>{throw Error('Regular shape must not queue shared tile previews');},balancedStraightLines:false});
   renderCanvasShapePreview({canRenderToolPreview:true,drag:pathShape?{kind:kind==='polygon'?'polygon-shape':'freeform-shape',path,last:moving?movedPointer:pointer,color:raster.unpackColor(color)}:{kind:'shape',previewTarget:box,previewAngle:c.angle,color:raster.unpackColor(color)},session,paintSelectionForDrag:()=>selection,drawShapeContourPreview:renderer.drawShapeContourPreview,document:d,shapeCornerRadius:c.radius,balancedShiftLineEnabled:balanced,balancedStraightLines:false,curveDefaultControls:()=>[],drawBrushPathPreview:()=>{throw Error('Regular shape must use contour');}});return display;
  };
  const previews=[render(bounds,0x00123456),render(bounds,c.color)],movedDisplay=render(movedBounds,c.color,true);
  const row={name:`regular-${target}-${kind}-${n}`,regular:true,pathShape,path,balanced,contour:pathShape?polygonLassoPreviewPoints(path,pointer,kind==='polygon',balanced):[],movedContour:pathShape?polygonLassoPreviewPoints(path,movedPointer,kind==='polygon',balanced):[],...(target==='mask'?{}:{target}),w,h,kind,bounds:c.bounds,movedBounds,angle:c.angle,radius:c.radius,stroke:c.stroke,opacity:c.opacity,color:c.color,ink:2,symmetric:!!c.symmetric,clipped:!!c.clipped,variant:{size:1,shape:'square',angle:0},points:[{x:2,y:2}],initial,tile,before,previews,movedDisplay};
  if(target==='mask'||target==='raster'){const edit=history.beginPixelEdit(layer.id);if(pathShape)shapes.paintShapePixelPoints(d,layer,edit,kind==='polygon'?shapes.filledPolygonPathPixelPoints(d,path,balanced):shapes.filledShapePathPixelPoints(d,path),raster.unpackColor(c.color),selection,axes,{x:w/2,y:h/2});else shapes.paintShape(d,layer,edit,bounds,kind,raster.unpackColor(c.color),selection,axes,{x:w/2,y:h/2},c.angle,c.radius,c.stroke);row.after=canvas();const entry=history.commitPixelEdit(d,edit,'shape');entry?.undo();row.undo=canvas();entry?.redo();row.redo=canvas();row.changed=!!entry;}
  cases.push(row);
 }
 fs.mkdirSync(path.dirname(out),{recursive:true});fs.writeFileSync(out,JSON.stringify({cases}));console.log(cases.length+' actual legacy mask/resource path previews');
})().catch(error=>{console.error(error);process.exitCode=1;});
