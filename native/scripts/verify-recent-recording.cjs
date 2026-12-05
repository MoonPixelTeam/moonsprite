// Execute actual legacy recording/entry functions; raster/history are explicit
// acceptance stubs, so this proves dispatch policy, not raster equivalence.
const fs=require('node:fs'),path=require('node:path'),assert=require('node:assert/strict');
const {stripTypeScriptTypes}=require('node:module');
const root=path.resolve(__dirname,'../../legacy/src/renderer/src');
const read=name=>fs.readFileSync(path.join(root,name),'utf8');
const strip=source=>stripTypeScriptTypes(source,{mode:'transform'}).replace(/^import[\s\S]*?\bfrom\s*(['"])[^'"]+\1\s*;?\s*$/gm,'').replace(/^import\s+(['"])[^'"]+\1\s*;?\s*$/gm,'').replace(/^export /gm,'').replaceAll('import.meta.env.DEV','false');
function moduleFunction(source,bindings,result){return Function(...Object.keys(bindings),strip(source)+'\nreturn '+result)(...Object.values(bindings));}
let stored=[],writes=0;const window={dispatchEvent(){}};
const recent=moduleFunction(read('core/recent-colors.ts'),{readStoredJson:()=>stored,writeStoredJson:(_,value)=>{stored=value;++writes;return true},window},'({loadRecentColors,rememberRecentColors})');
const history=read('core/history.ts');const start=history.indexOf('export const pixelEditHasChanges ='),end=history.indexOf('export function preparePixelEdit',start);assert(start>=0&&end>start);
const pixelEditHasChanges=moduleFunction(history.slice(start,end),{},'pixelEditHasChanges');
const rememberPaintedDrag=moduleFunction(read('components/canvas-recent-colors.ts'),{pixelEditHasChanges,rememberRecentColors:recent.rememberRecentColors},'rememberPaintedDrag');
const red={r:255,g:0,b:0,a:255},blue={r:0,g:0,b:255,a:255},transparent={r:17,g:23,b:31,a:0};let cases=0;
// Actual shape entry points create geometry-only drags. The real geometry
// callback changes bounds and schedules draw; it never attaches a pixel edit.
const ref={current:{drag:null}};
const shape=moduleFunction(read('components/canvas-input-shape.ts'),{canvasCenteredDragFields:()=>({}),drawingAnchorPoint:()=>null},'createShapeCanvasInput')({inputRef:ref,draw(){},updateShapePreview(){},currentSelectionMarqueeModifierState:()=>({}),gridSnapActive:false,isoGridSnapActive:false});
for(const kind of ['rectangle','polygon','freeform','line','curve']){
 stored=[];writes=0;ref.current.drag=null;
 const session={tool:kind==='line'||kind==='curve'?'line':'shape',shapeKind:kind,lineKind:kind,document:{},drawFromCanvasCenter:false};
 const input={session,event:{button:0},canEditLayer:true,tilemapPixelEditBlocked:false,point:{x:1,y:1},activeColor:()=>red,tilemapEditDragState:{}};
 (session.tool==='line'?shape.beginLine:shape.beginShape)(input);assert(ref.current.drag);assert.equal(ref.current.drag.edit,undefined);
 rememberPaintedDrag(ref.current.drag,session.tool);assert.equal(writes,0);++cases;
}
for(const source of [false,true])for(const moved of [false,true])for(const locked of [false,true])for(const edit of [false,true])for(const committed of [false,true])for(const first of [red,transparent]){
 stored=[];writes=0;const layer={id:'layer'};let commits=0;
 const input=moduleFunction(read('components/canvas-input-fill.ts'),{rememberRecentColors:recent.rememberRecentColors,applyGradient:()=>edit?{}:null,activePaintLayer:()=>layer,isLayerEffectivelyLocked:()=>locked,window},'createFillCanvasInput')({gradientPreviewCoverageCacheRef:{current:null},freeTileSourceEditForDrag:()=>source?{document:{},layer}:null,freeTileLocalPoint:(_,p)=>p,gradientGeometryOptionsForDrag:()=>({}),commitFreeTileSourceDrag:()=>{++commits;return committed},paintSelectionForDrag:()=>null,t:key=>key,draw(){}});
 const drag={kind:'gradient',start:{x:0,y:0},last:{x:moved?3:0,y:0},color:first,gradientEndColor:blue};
 rememberPaintedDrag(drag,'fill');assert.equal(writes,0);
 assert.equal(input.endGradient({drag,session:{document:{width:4,height:4},primaryColor:red,secondaryColor:blue},state:{commitPixelEdit:()=>{++commits;return committed},cancelFreeTilePlacement(){}}}),true);
 const records=!source&&moved&&!locked&&edit&&committed;assert.equal(writes,records?1:0);
 if(records)assert.deepEqual(stored,[first,blue]);++cases;
}
console.log(cases+' actual legacy shape/gradient recording dispatch cases passed; raster/history are stubs');
