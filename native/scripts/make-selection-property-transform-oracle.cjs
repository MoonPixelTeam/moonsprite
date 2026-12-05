// Execute the actual legacy brush, line, perfect-tail and PixelEdit functions.
const fs=require('fs'),path=require('path'),{pathToFileURL,fileURLToPath}=require('url');
const {registerHooks,stripTypeScriptTypes}=require('node:module');
const root=path.resolve(__dirname,"../.."),legacy=path.join(root,"legacy");
registerHooks({
 resolve(specifier,context,next){
  let target;
  if(specifier.startsWith('@/'))target=path.join(legacy,'src/renderer/src',specifier.slice(2));
  else if(specifier.startsWith('@shared/'))target=path.join(legacy,'src/shared',specifier.slice(8));
  else if(specifier.startsWith('.')&&context.parentURL?.startsWith('file:'))target=path.resolve(path.dirname(fileURLToPath(context.parentURL)),specifier);
  if(target)for(const candidate of [target,target+'.ts',path.join(target,'index.ts')])if(fs.existsSync(candidate)&&fs.statSync(candidate).isFile())return {url:pathToFileURL(candidate).href,shortCircuit:true};
  try{return next(specifier,context);}catch(error){
   if(specifier.startsWith('.')||specifier.startsWith('node:')||specifier.startsWith('file:'))throw error;
   const store=path.join(legacy,'node_modules/.pnpm'),name=specifier.split('/')[0],matches=fs.readdirSync(store).filter(n=>n.startsWith(name+'@'));
   if(matches.length!==1)throw error;
   return {url:pathToFileURL(require.resolve(path.join(store,matches[0],'node_modules',specifier))).href,shortCircuit:true};
  }
 },
 load(url,context,next){
  if(url.startsWith('file:')&&url.endsWith('.ts')){
   const input=fs.readFileSync(fileURLToPath(url),'utf8').replace('import { BrushGradientSample,','import { type BrushGradientSample,').replace(', BrushGradientSample,',', type BrushGradientSample,').replace(/, BrushMaskPoint(?=[, }])/g,', type BrushMaskPoint');
   return {format:'module',source:stripTypeScriptTypes(input,{mode:'transform'}),shortCircuit:true};
  }
  return next(url,context);
 }
});

(async()=>{
 const imp=file=>import(pathToFileURL(path.join(legacy,'src/renderer/src',file)));
 const {resizeSelectionPropertyTarget}=await imp('core/selection-property-size.ts');
 const {rotateSelectionTargetAroundPivot,transformedSelectionControlPoints,shearTransformedSelection}=await imp('core/selection.ts');
 const {selectionShearForAngle}=await imp('store/workspace-selection-transform-geometry.ts');
 const rows=[];
 for(const initialShear of [0,1,2])for(const flip of [false,true])for(const initialAngle of [0,35,90])for(const corner of [false,true])for(const field of [2,3,4,5]){
  const start={x:6,y:6,width:8,height:6,...(flip?{flipHorizontal:true,flipOriginX:6}: {})},pivot=corner?{x:2,y:3}:{x:10,y:9};const value=field===2?-12:field===3?9:field===4?47.5:20.5;
  let target=start,angle=initialAngle,shear=initialShear?{axis:initialShear===1?"x":"y",edge:initialShear===1?"s":"e",amount:3}:undefined;
  const oldShear=shear;
  if(field===2||field===3)target=resizeSelectionPropertyTarget(start,field===2?{width:value}:{height:value},angle,pivot);
  if(field===4){target=rotateSelectionTargetAroundPivot(target,pivot,value-angle);angle=value;}
  if(field===5){const desired=selectionShearForAngle(target,value);const points=transformedSelectionControlPoints(target,angle,shear);const h={x:points[2].x-points[0].x,y:points[2].y-points[0].y},v={x:points[5].x-points[0].x,y:points[5].y-points[0].y},det=h.x*v.y-h.y*v.x;const c=Math.abs(det)<1e-9?.5:(h.x*(pivot.y-points[0].y)-h.y*(pivot.x-points[0].x))/det,edge=c<=.5?'s':'n',distance=(edge==='s'?1:0)-c;const transformed=shearTransformedSelection(target,angle,shear,edge,(desired.amount-(oldShear?.axis==='x'?oldShear.amount:0))*distance,pivot);target=transformed.target;shear=transformed.shear;if(transformed.angle!==angle)target=rotateSelectionTargetAroundPivot(target,pivot,angle-transformed.angle);}
  if(field!==5){const oldAngle=oldShear?Math.round(Math.atan(oldShear.amount/(oldShear.axis==='x'?start.height:start.width))*1800/Math.PI)/10:0;shear=selectionShearForAngle(target,oldAngle);}
  const points=transformedSelectionControlPoints(target,angle,shear);rows.push([initialShear,flip?1:0,initialAngle,pivot.x,pivot.y,field,value,target.flipHorizontal?1:0,target.flipVertical?1:0,target.flipOriginX??999999,target.flipOriginY??999999,...points.flatMap(p=>[p.x,p.y])].join(' '));
 }
 const output=path.resolve(process.argv[2]||path.join(root,'native/build/Release/selection-property-transform-oracle.txt'));fs.writeFileSync(output,rows.length+'\n'+rows.join('\n')+'\n');console.log(rows.length+' actual legacy selection property geometries');
})().catch(error=>{console.error(error);process.exitCode=1;});
