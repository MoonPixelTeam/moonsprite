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

(async()=>{const {collectSmoothBrushArea}=await import(pathToFileURL(path.join(legacy,"src/renderer/src/core/smooth-brush.ts")));const rows=['4'];for(const shape of ['square','line'])for(const angle of [37,90]){const stroke={visited:new Set(),outsidePreview:new Map()};for(const end of [{x:10,y:10},{x:18,y:14}])collectSmoothBrushArea({width:32,height:24},stroke,{x:10,y:10},end,7,null,shape,angle,true,'off');rows.push((shape==='square'?1:2)+' '+angle);rows.push(Array.from({length:32*24},(_,n)=>stroke.visited.has(n)?1:0).join(' '));}const output=path.resolve(process.argv[2]||path.join(root,'native/build/Release/selection-brush-angle-oracle.txt'));fs.writeFileSync(output,rows.join('\n')+'\n');console.log('4 actual legacy rotated selection brush masks');

})().catch(error=>{console.error(error);process.exitCode=1;});
