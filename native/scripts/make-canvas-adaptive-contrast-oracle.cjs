// Execute the actual legacy filter on a real browser canvas, with no rewritten
// filter or contrast logic. Persist fixtures under native/build only.
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto');
const root=path.resolve(__dirname,'../..');
const {stripTypeScriptTypes}=require('node:module');
const {chromium}=require(path.join(root,'legacy/node_modules/playwright'));
const file='legacy/src/renderer/src/components/canvas-adaptive-contrast.ts';
const source=fs.readFileSync(path.join(root,file),'utf8');
const js=stripTypeScriptTypes(source,{mode:'strip'}).replace(/export (const|function) /g,'$1 ')+'\nexports.canvasAdaptiveContrast=canvasAdaptiveContrast;exports.AUTO_CONTRAST_FILTER=AUTO_CONTRAST_FILTER;';
(async()=>{
 const out=path.join(root,'native/build'),profile=path.join(out,'adaptive-contrast-browser-test-owned-'+process.pid);
 fs.mkdirSync(profile,{recursive:true});fs.writeFileSync(path.join(profile,'test-owned.marker'),'legacy adaptive contrast oracle');
 const browser=await chromium.launchPersistentContext(profile,{channel:'msedge',headless:true});
 try{
  const page=await browser.newPage();
  const cases=await page.evaluate(js=>{
   const exports={};new Function('exports',js)(exports);
   const transforms=[[1,0,0,1,0,0],[1,0,0,1,.25,.75],[0,1,-1,0,28,0],[-1,0,0,1,32,0],[1.5,0,0,1.5,-4,-3],[.5,0,0,.5,6,4]];
   const palette=[[0,0,0],[255,255,255],[144,144,144],[145,145,145],[146,146,146],[255,0,0],[0,203,0],[0,0,255]];
   const result=[];
   for(const alpha of [255,128])for(const width of [1,2])for(let i=0;i<transforms.length;++i){
    const w=40,h=28,dx=i%2?3:0,dy=i%2?2:0,clip=[1,1,34,24],segments=[[4,4,28,4],[28,4,28,20],[28,20,4,20],[4,20,4,4],[2,12,30,12]];
    const canvas=new OffscreenCanvas(w,h),ctx=canvas.getContext('2d');
    for(let y=0;y<h;y++)for(let x=0;x<w;x++){const c=y>=9&&y<=16?[(x*37+y*5)%256,(x*13+y*29)%256,(x*19+y*11)%256]:palette[Math.floor(x/4)%palette.length];ctx.fillStyle=`rgba(${c.join(',')},${(y<3?0:alpha)/255})`;ctx.fillRect(x,y,1,1);}
    // Simulate particles which overlap the outline. The native helper receives
    // this already-rendered backing, exactly as the production call order does.
    ctx.fillStyle='rgba(0,0,0,0.5)';ctx.fillRect(8,3,12,3);
    const pack=data=>Array.from({length:w*h},(_,i)=>(data[i*4]|data[i*4+1]<<8|data[i*4+2]<<16|data[i*4+3]<<24)>>>0);
    const base=pack(ctx.getImageData(0,0,w,h).data);const filterCanvas=new OffscreenCanvas(w,h),filterContext=filterCanvas.getContext('2d');filterContext.filter=exports.AUTO_CONTRAST_FILTER;filterContext.drawImage(canvas,0,0);const filtered=pack(filterContext.getImageData(0,0,w,h).data);ctx.save();ctx.beginPath();ctx.rect(clip[0]+dx,clip[1]+dy,clip[2],clip[3]);ctx.clip();
    const matrix=transforms[i];ctx.setTransform(matrix[0],matrix[1],matrix[2],matrix[3],matrix[4]+dx,matrix[5]+dy);ctx.lineWidth=width;ctx.beginPath();
    for(const [x,y,a,b] of segments){ctx.moveTo(x,y);ctx.lineTo(a,b);}
    ctx.strokeStyle=exports.canvasAdaptiveContrast(ctx,{x:0,y:0,width:34,height:24});ctx.stroke();ctx.restore();
    const maskCanvas=new OffscreenCanvas(w,h),mask=maskCanvas.getContext('2d');mask.beginPath();mask.rect(clip[0]+dx,clip[1]+dy,clip[2],clip[3]);mask.clip();mask.setTransform(matrix[0],matrix[1],matrix[2],matrix[3],matrix[4]+dx,matrix[5]+dy);mask.lineWidth=width;mask.beginPath();for(const [x,y,a,b] of segments){mask.moveTo(x,y);mask.lineTo(a,b);}mask.strokeStyle='white';mask.stroke();
    result.push({w,h,width,matrix,dx,dy,clip,segments,base,filtered,mask:pack(mask.getImageData(0,0,w,h).data),pixels:pack(ctx.getImageData(0,0,w,h).data)});
   }
   return result;
  },js);
  const words=[cases.length];for(const c of cases){words.push(c.w,c.h,c.width,...c.matrix,c.dx,c.dy,...c.clip,c.segments.length);for(const segment of c.segments)words.push(...segment);words.push(...c.base,...c.filtered,...c.mask,...c.pixels);}
  fs.writeFileSync(path.join(out,'canvas-adaptive-contrast-oracle.txt'),words.join(' '));
  fs.writeFileSync(path.join(out,'canvas-adaptive-contrast-oracle-evidence.json'),JSON.stringify({browser:browser.browser().version(),source:file,sha256:crypto.createHash('sha256').update(source).digest('hex'),cases:cases.length},null,2));
  const cursorFile='legacy/src/renderer/src/core/canvas-visuals.ts',cursorSource=fs.readFileSync(path.join(root,cursorFile),'utf8');
  const declaration=cursorSource.slice(cursorSource.indexOf('export const crosshairCursorForColor ='),cursorSource.indexOf('export const crosshairCursorForColor =')+cursorSource.slice(cursorSource.indexOf('export const crosshairCursorForColor =')).indexOf('\n}')+2);
  const cursorJs=stripTypeScriptTypes(declaration,{mode:'strip'}).replace('export const ','const ')+';return crosshairCursorForColor;';
  const cursors=await page.evaluate(async js=>{const create=new Function(js)();const result=[];for(const color of [{r:255,g:0,b:0,a:255},{r:38,g:117,b:201,a:93},{r:0,g:0,b:0,a:0}]){const url=create(color),image=new Image();image.src=url.slice(5,url.indexOf('\")'));await image.decode();const canvas=new OffscreenCanvas(31,31),ctx=canvas.getContext('2d');ctx.drawImage(image,0,0);const data=ctx.getImageData(0,0,31,31).data;result.push({color:(color.r|color.g<<8|color.b<<16|color.a<<24)>>>0,pixels:Array.from({length:961},(_,i)=>(data[i*4]|data[i*4+1]<<8|data[i*4+2]<<16|data[i*4+3]<<24)>>>0)});}return result;},cursorJs);
  fs.writeFileSync(path.join(out,'canvas-custom-cursor-oracle.txt'),[cursors.length,...cursors.flatMap(c=>[c.color,...c.pixels])].join(' '));
  fs.writeFileSync(path.join(out,'canvas-custom-cursor-oracle-evidence.json'),JSON.stringify({source:cursorFile,sha256:crypto.createHash('sha256').update(cursorSource).digest('hex'),browser:browser.browser().version(),cases:cursors.length},null,2));
  process.stdout.write(cases.length+' actual legacy browser adaptive contrast cases generated.\n');
 }finally{await browser.close();}
})().catch(e=>{process.stderr.write(String(e)+'\n');process.exitCode=1;});
