// Derive the actual legacy SVG pairs and shortcut ids. Reuse its existing
// exact orthogonal SVG rasterizer; never synthesize a large glyph from small art.
const fs=require('node:fs'),path=require('node:path'),vm=require('node:vm');
const {stripTypeScriptTypes}=require('node:module'),{execFileSync}=require('node:child_process');
const root=path.resolve(__dirname,'../..');
const file=path.join(root,'legacy/src/renderer/src/components/app/editor-tools.tsx');
const source=fs.readFileSync(file,'utf8');
const imports=[...source.matchAll(/^import (\w+) from '@\/assets\/tool-icons\/([^']+)'/gm)];
const definitions=imports.map(([,name,file])=>`const ${name}=${JSON.stringify(file)};`).join('\n');
const data=source.slice(source.indexOf('const NORMAL_EDITOR_TOOL_ICON_BY_SOURCE'),source.indexOf('const SELECTION_MODE_BASE')).replace(/export /g,'');
const targets=fs.readFileSync(path.join(root,'legacy/src/renderer/src/core/tool-rail-preferences.ts'),'utf8');
const targetData=targets.slice(targets.indexOf('export const RAIL_TOOL_TARGETS'),targets.indexOf('export interface RailGroup')).replace(/export /g,'');
// Localized copy is irrelevant to SVG identity/shortcut extraction. The actual
// presentation functions still choose every icon and shortcut from legacy code.
const empty={ 'zh-CN':{} };const context={DEFAULT_APP_LOCALE:'zh-CN',editorToolCopyByLocale:empty,fillToolCopyByLocale:empty,lineToolCopyByLocale:empty,moveToolCopyByLocale:empty,selectionToolCopyByLocale:empty,shapeToolCopyByLocale:empty};vm.createContext(context);
vm.runInContext(stripTypeScriptTypes(definitions+'\n'+data+'\n'+targetData)+`;globalThis.result={variants:[...NORMAL_EDITOR_TOOL_ICON_BY_SOURCE].map(([large,normal])=>({normal:normal.replace(/\\.svg$/,''),alias:'large.'+large.replace(/\\.svg$/,''),file:large.replace(/\\.svg$/,'.png'),source:large})),tools:Object.entries(RAIL_TOOL_TARGETS).map(([id,target])=>({id,shortcut:activeToolPresentation(target.tool,target.selectionKind??'rectangle',target.shapeKind??'rectangle-outline','zh-CN',target.fillKind??'bucket',target.lineKind??'line',target.moveKind??'move').shortcutId}))};`,context);
const out=path.join(root,'native/assets/tool-icons/large');fs.mkdirSync(out,{recursive:true});
for(const item of context.result.variants){if(!/^[a-z0-9.-]+\.svg$/.test(item.source))throw Error('Unexpected SVG identity');execFileSync('python',[path.join(root,'native/scripts/import-legacy-tool-icons.py'),'--source',path.join(root,'legacy/src/renderer/src/assets/tool-icons'),'--target',out,'--pattern',item.source],{stdio:'pipe'});}
fs.writeFileSync(path.join(out,'catalog.json'),JSON.stringify(context.result,null,2)+'\n');console.log('Imported actual legacy large icon pairs:',context.result.variants.length,'tool shortcut mappings:',context.result.tools.length);
