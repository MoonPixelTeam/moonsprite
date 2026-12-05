// Execute actual old hook, segment geometry and repeated-point mapper.
const fs=require('node:fs'),path=require('node:path'),vm=require('node:vm');
const {stripTypeScriptTypes}=require('node:module');
const root=path.resolve(process.argv[2]),output=path.resolve(process.argv[3]);
const read=name=>fs.readFileSync(path.join(root,'legacy/src/renderer/src',name),'utf8');
function between(source,start,end){const a=source.indexOf(start),b=source.indexOf(end,a);if(a<0||b<0)throw Error('Legacy marker drift: '+start);return source.slice(a,b);}
function strip(source){return stripTypeScriptTypes(source,{mode:'transform'}).replace(/^import[\s\S]*?from\s*['"][^'"]+['"]\s*;?\s*$/gm,'').replace(/^export /gm,'');}
const symmetry=read('core/symmetry.ts'),helpers=read('components/canvas-stage-helpers.ts'),tilemap=read('core/tilemap.ts');
let source=strip(symmetry.slice(0,symmetry.indexOf('const pointKey =')));
source+=strip(between(helpers,'export const symmetryGuideAxisEnabled','export const brushBaseAngle'));
source+=strip(between(tilemap,'const positiveModulo =','\n'))+'\n';
source+=strip(between(tilemap,'export const tileRepeatIncludesX','const tileRepeatAxisOffsets'));
source+=strip(between(tilemap,'export const wrapDocumentPointForTileRepeat','const tileRepeatSelectionAxisSegments'));
source+=strip(between(tilemap,'export const tileRepeatMappedPointForCopies','export const tileRepeatPreviewPlacements'));
source+=strip(read('components/useCanvasSymmetryControls.ts'));
source+='\nglobalThis.hit=(input)=>{const ports={symmetryAxisPreferences:{locked:input.locked,thickness:input.thickness},session:{symmetryAxes:input.axes,document:{width:input.width,height:input.height}},localContinuousPointAt:(x,y)=>tileRepeatMappedPointForCopies({x,y},input.width,input.height,input.mode)?.local??null,symmetryCenter:input.center,liveViewRef:{current:{zoom:input.zoom}}};return useCanvasSymmetryControls(ports).symmetryAxisHitAt(input.point.x,input.point.y,input.ctrl)};';
source+=strip(read('components/canvas-symmetry-move.ts'));
source+='\nglobalThis.dragMove=(input)=>{let published=null;const frameCallbacks=[];const ref={current:{axis:input.axis,pointerId:1,center:input.center,previewFrame:null}};const ports={symmetryDragRef:ref,symmetryAxisPreferences:{locked:false},updateCursor:()=>{},localContinuousPointAt:(x,y)=>tileRepeatMappedPointForCopies({x,y},input.width,input.height,input.mode)?.local??null,symmetryCenter:input.center,scheduleDraw:()=>{}};globalThis.requestAnimationFrame=fn=>{frameCallbacks.push(fn);return frameCallbacks.length};globalThis.cancelAnimationFrame=()=>{};globalThis.useWorkspace={getState:()=>({previewSymmetryCenter:value=>{published=value}})};globalThis.canvasCursors={move:"move"};const move=createCanvasSymmetryMove(ports);const sequence=[];for(const point of input.points){move({event:{clientX:point.x,clientY:point.y,ctrlKey:false,currentTarget:{style:{}}},session:{document:{width:input.width,height:input.height}}});while(frameCallbacks.length)frameCallbacks.shift()();sequence.push({center:{...ref.current.center},changed:published!==null});published=null;}return sequence};';
const context=vm.createContext({useRef:()=>({current:null})});vm.runInContext(source,context);
const names=['horizontal','vertical','diagonalUp','diagonalDown','rotational'],axisNames=['horizontal','vertical','diagonalUp','diagonalDown','rotational','center'];
const rows=[];for(let bits=0;bits<32;bits++)for(const [width,height,cx,cy] of [[16,10,8,5],[16,10,0,0],[3,17,2.5,16.5]])for(const zoom of [1,8,64])for(const thickness of [1,8])for(const [locked,ctrl] of [[false,false],[true,false],[true,true]])for(const [modeIndex,mode] of ['off','x','y','both'].entries()){
 const axes=Object.fromEntries(names.map((name,i)=>[name,Boolean(bits&(1<<i))]));
 const points=[[cx,cy],[cx+9/zoom,cy],[cx+9/zoom+.0001,cy],[-.6,.6],[width+.6,height-.6],[-2,-2],[width+1,cy],[-width+cx,cy],[2*width+cx,cy],[width/2,0]];
 for(const [x,y] of points){const result=context.hit({width,height,center:{x:cx,y:cy},zoom,thickness,axes,locked,ctrl,mode,point:{x,y}});rows.push([width,height,cx,cy,zoom,thickness,bits,+locked,+ctrl,modeIndex,x,y,result===null?-1:axisNames.indexOf(result)].join(' '));}
}
fs.mkdirSync(path.dirname(output),{recursive:true});fs.writeFileSync(output,rows.join('\n')+'\n');console.log(rows.length+' actual old symmetry hook/segment/repeat hit cases');

const dragRows=[];for(const [width,height,cx,cy] of [[16,10,8,5],[16,10,0,0],[3,17,2.5,16.5]])for(const axis of ['horizontal','vertical','diagonalUp','diagonalDown','center'])for(const [modeIndex,mode] of ['off','x','y','both'].entries()){
 const points=[{x:cx,y:cy},{x:width+cx+.25,y:cy+.75},{x:-width+cx+.75,y:-height+cy+.25},{x:2*width+.5,y:cy},{x:width*2,y:height*2},{x:-width-.1,y:cy},{x:cx-.25,y:cy+.25},{x:width-.01,y:height-.01},{x:0,y:0},{x:width/2,y:height/2}];
 const result=context.dragMove({width,height,center:{x:cx,y:cy},axis,mode,points});let previous={x:cx,y:cy};for(let i=0;i<points.length;i++){const row=result[i];dragRows.push([width,height,previous.x,previous.y,axisNames.indexOf(axis),modeIndex,points[i].x,points[i].y,+row.changed,row.center.x,row.center.y].join(' '));previous=row.center;}
}
fs.writeFileSync(output+'.drag',dragRows.join('\n')+'\n');console.log(dragRows.length+' actual old drag event steps with RAF preview and repeat mapping');
