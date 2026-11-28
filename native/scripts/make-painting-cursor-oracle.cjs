// Execute the actual legacy cursor state/descriptor functions in Edge.
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto');
const {stripTypeScriptTypes}=require('node:module');
const root=path.resolve(__dirname,'../..');
const {chromium}=require(path.join(root,'legacy/node_modules/playwright'));
const stateFile='legacy/src/renderer/src/components/canvas-pen-cursor-state.ts';
const themeFile='legacy/src/renderer/src/platform/cursor-theme.ts';
const contrastFile='legacy/src/renderer/src/components/canvas-adaptive-contrast.ts';
const filterDeclaration=fs.readFileSync(path.join(root,contrastFile),'utf8').match(/^export const AUTO_CONTRAST_FILTER = .*$/m)[0];
const state=fs.readFileSync(path.join(root,stateFile),'utf8'),theme=fs.readFileSync(path.join(root,themeFile),'utf8');
const declarations=theme.slice(theme.indexOf('const canvasPixelCursorVariables'),theme.indexOf('const syncNativeCursorVisibility'));
const library=theme.slice(theme.indexOf('export const CURSOR_ICON_LIBRARY:'),theme.indexOf('] as const')+11);
const symbols=[...new Set([...library.matchAll(/(?:source|builtinSource): (\w+)/g)].map(m=>m[1]))];
const imports=Object.fromEntries([...theme.matchAll(/import (\w+) from '@\/([^']+)'/g)].map(m=>[m[1],m[2]]));
const dataUrl=s=>{const file=path.join(root,'legacy/src/renderer/src',imports[s]);return 'data:image/'+(file.endsWith('.svg')?'svg+xml':'png')+';base64,'+fs.readFileSync(file).toString('base64');};
const js=stripTypeScriptTypes(`const pixelCrossSvg=${JSON.stringify(fs.readFileSync(path.join(root,'legacy/src/renderer/src/assets/pixel-cross-cursor.svg'),'utf8'))};${symbols.map(s=>`const ${s}=${JSON.stringify(dataUrl(s))};`).join('')}${library}
const cursorDefinitions=CURSOR_ICON_LIBRARY;
${declarations}
const setNativeCursorVisible=()=>Promise.resolve();${filterDeclaration}
${state.replace(/^import .*$/gm,'')}
`,{mode:'strip'}).replace(/export (const|function) /g,'$1 ')+';return refreshPenCursor;';
(async()=>{
 const out=path.join(root,'native/build'),profile=path.join(out,'painting-cursor-browser-test-owned-'+process.pid);fs.mkdirSync(profile,{recursive:true});fs.writeFileSync(path.join(profile,'test-owned.marker'),'painting cursor oracle');
 const browser=await chromium.launchPersistentContext(profile,{channel:'msedge',headless:true});
 try{const page=await browser.newPage();const cases=await page.evaluate(js=>{
  const refresh=new Function(js)(),cases=[];
  for(const ui of [1,2,3])for(let shape=0;shape<3;++shape)for(const scale of [1,1.25,1.5,2,3,4])for(const local of [false,true])for(const selection of [false,true])for(const aligned of [false,true])for(const role of ['pencil-black','pencil-white','selection-black','crosshair','eyedropper','unavailable']){
   const canvas=document.createElement('canvas'),overlay=document.createElement('span'),image=document.createElement('img');canvas.style.cursor=`var(--cursor-${role})`;
   refresh({canvasRef:{current:canvas},interfaceScale:ui,stageBounds:()=>canvas.getBoundingClientRect(),paintingPoint:()=>({x:88.25/ui,y:67.5/ui})},{penCursorRef:{current:image},adaptiveCursorRef:{current:overlay},penCursorStateRef:{current:{active:true,pressure:false,x:101/ui,y:79/ui}},cursorPreferencesRef:{current:{useLocalCursors:local,cursorScale:scale,paintingCursorShape:['cross','dot','pixel-cross'][shape],paintingCursorAlignToPixel:aligned,selectionCrosshair:selection,cursorColorMode:'auto'}}});
   const visible=canvas.dataset.adaptiveCursor==='true',numbers=overlay.style.transform.match(/translate3d\(([-.\d]+)px, ([-.\d]+)px/);cases.push({role,shape,scale,local,selection,aligned,ui,visible,x:visible?Number(numbers[1])*ui:0,y:visible?Number(numbers[2])*ui:0,size:visible?parseFloat(overlay.style.width)*ui:0});
  }return cases;
 },js);
 const words=[cases.length];for(const c of cases)words.push(c.role,c.shape,c.scale,+c.local,+c.selection,+c.aligned,c.ui,+c.visible,c.x,c.y,c.size);fs.writeFileSync(path.join(out,'painting-cursor-oracle.txt'),words.join(' '));
 const sampling=await page.evaluate(()=>{const rows=[];for(const factor of [1,1.25,1.5,2,3,4]){const source=document.createElement('canvas');source.width=32;source.height=32;const ctx=source.getContext('2d');for(let i=0;i<32;++i){ctx.fillStyle=`rgb(${i},0,0)`;ctx.fillRect(i,0,1,32);}const output=document.createElement('canvas');output.width=Math.round(32*factor);output.height=output.width;const dest=output.getContext('2d');dest.imageSmoothingEnabled=false;dest.drawImage(source,0,0,output.width,output.height);const pixels=dest.getImageData(0,0,output.width,1).data;rows.push([output.width,...Array.from({length:output.width},(_,i)=>pixels[i*4])]);}return rows;});fs.writeFileSync(path.join(out,'painting-cursor-sampling.txt'),sampling.flat().join(' '));
 fs.writeFileSync(path.join(out,'painting-cursor-descriptor-evidence.json'),JSON.stringify({cases:cases.length,samplingScales:6,samplingCoordinates:408,browser:browser.browser().version(),nativeWindowsCreated:0,sources:[stateFile,themeFile].map(file=>({file,sha256:crypto.createHash('sha256').update(fs.readFileSync(path.join(root,file))).digest('hex')}))},null,2));
 if(process.argv.includes("--descriptors-only")){process.stdout.write(cases.length+" actual legacy fractional cursor cases generated.\n");return;}
 // Real CSS backdrop-filter/mask output, using the actual state updater.
 await page.setViewportSize({width:200,height:200});
 for(let shape=0;shape<3;++shape)for(const scale of [1,2])for(const custom of [false,true]){
  await page.evaluate(({js,shape,scale,custom})=>{
   document.body.innerHTML='<canvas id="back" width="160" height="160"></canvas><div id="stage"><span id="pointer"></span></div><img id="pen">';document.body.style.cssText='margin:0;background:transparent';
   const style=document.createElement('style');style.textContent='#back{position:absolute;left:0;top:0;}#stage{position:absolute;left:0;top:0;transform:scale(2);transform-origin:top left;}#pointer{position:absolute;left:0;top:0;display:block;max-width:none;pointer-events:none;transform-origin:top left;image-rendering:pixelated;background-size:100% 100%;background-repeat:no-repeat;mask-size:100% 100%;mask-repeat:no-repeat;}#pointer[hidden],#pen{display:none}';document.head.append(style);
   const canvas=document.getElementById('back'),ctx=canvas.getContext('2d');ctx.fillStyle='black';ctx.fillRect(0,0,80,160);ctx.fillStyle='white';ctx.fillRect(80,0,80,160);canvas.style.cursor='var(--cursor-pencil-black)';
   new Function(js)()({canvasRef:{current:canvas},interfaceScale:2,stageBounds:()=>canvas.getBoundingClientRect()},{penCursorRef:{current:document.getElementById('pen')},adaptiveCursorRef:{current:document.getElementById('pointer')},penCursorStateRef:{current:{active:true,pressure:false,x:40,y:40}},cursorPreferencesRef:{current:{useLocalCursors:false,cursorScale:scale,paintingCursorShape:['cross','dot','pixel-cross'][shape],paintingCursorAlignToPixel:false,selectionCrosshair:false,cursorColorMode:custom?'custom':'auto',cursorColor:{r:38,g:117,b:201,a:93}}}});

  },{js,shape,scale,custom});
  await page.evaluate(async()=>{const p=document.getElementById('pointer');const source=p.style.maskImage==='none'?p.style.backgroundImage:p.style.maskImage;if(source&&source!=='none'){const img=new Image();img.src=source.slice(5,-2);await img.decode();}await new Promise(resolve=>requestAnimationFrame(()=>requestAnimationFrame(resolve)));});await page.screenshot({path:path.join(out,`painting-cursor-browser-${shape}-${scale}-${+custom}.png`),clip:{x:0,y:0,width:160,height:160}});
 }
 fs.writeFileSync(path.join(out,'painting-cursor-oracle-evidence.json'),JSON.stringify({cases:cases.length,browser:browser.browser().version(),sources:[stateFile,themeFile,contrastFile].map(file=>({file,sha256:crypto.createHash('sha256').update(fs.readFileSync(path.join(root,file))).digest('hex')}))},null,2));process.stdout.write(cases.length+' actual legacy cursor descriptor cases generated.\n');
 }finally{await browser.close();}
})().catch(e=>{process.stderr.write(String(e)+'\n');process.exitCode=1;});
