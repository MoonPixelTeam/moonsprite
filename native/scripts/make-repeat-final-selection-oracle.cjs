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
 const {rotatedRectSelection,rotatedEllipseSelection,selectionContains}=await imp('core/selection.ts');
 const {wrapSelectionMaskForTileRepeat}=await imp('core/tilemap.ts');
 const {repeatedLassoSelection}=await imp('core/repeated-selection.ts');
 const rows=[];const w=16,h=12;
 for(const [modeIndex,mode] of ['x','y','both'].entries())for(let kind=0;kind<3;kind++)for(let sample=0;sample<3;sample++){
  const rx=mode!=='y',ry=mode!=='x';
  const start={x:rx?(sample===1?-3:14):3,y:ry?(sample===1?-3:10):3};
  const end={x:start.x+(sample===2?18:6),y:start.y+(sample===2?14:5)};
  const target={x:start.x,y:start.y,width:end.x-start.x+1,height:end.y-start.y+1};
  const selection=kind===2?repeatedLassoSelection({width:w,height:h},[start,{x:end.x,y:start.y},end,{x:start.x,y:end.y}],mode):wrapSelectionMaskForTileRepeat((kind===1?rotatedEllipseSelection:rotatedRectSelection)(target,w,h,0,false),w,h,mode);
  rows.push([modeIndex+1,kind,start.x,start.y,end.x,end.y,...Array.from({length:w*h},(_,i)=>selectionContains(selection,i%w,Math.floor(i/w))?1:0)].join(' '));
 }
 const output=path.resolve(process.argv[2]||path.join(root,'native/build/repeat-final-oracle.txt'));fs.writeFileSync(output,rows.length+'\n'+rows.join('\n')+'\n');console.log(rows.length+' actual legacy repeated final selection masks');
})().catch(error=>{console.error(error);process.exitCode=1;});
