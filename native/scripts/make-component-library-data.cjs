const fs=require('node:fs'),path=require('node:path'),vm=require('node:vm');
const source=path.resolve(process.argv[2]),output=path.resolve(process.argv[3]);
const text=fs.readFileSync(source,'utf8');
const anchor='export const COMPONENT_LIBRARY_ENTRIES: ComponentLibraryEntry[] = ';
const start=text.indexOf(anchor);if(start<0||text.indexOf(anchor,start+1)>=0)throw Error('Component catalog anchor changed');
const begin=start+anchor.length,end=text.indexOf('\n]\n',begin);
if(end<0)throw Error('Component catalog end changed');
const entries=vm.runInNewContext('('+text.slice(begin,end+2)+')');
if(entries.length!==40||new Set(entries.map(e=>e.id)).size!==40)throw Error('Re-audit changed component catalog');
const categories=['controls','forms','panels','dialogs','editor'];
for(const entry of entries)if(!categories.includes(entry.category)||!entry.name||!entry.description||!entry.source||!Array.isArray(entry.tags))throw Error('Invalid legacy component entry');
const {stripTypeScriptTypes}=require('node:module');
const raster=fs.readFileSync(path.join(path.dirname(source),'../core/raster.ts'),'utf8');
const packing=stripTypeScriptTypes(raster.slice(raster.indexOf('export const clampByte'),raster.indexOf('export const unpackColor'))).replaceAll('export const','const');
const packColor=vm.runInNewContext(packing+';packColor');
function fixture(start,end,name){const code=stripTypeScriptTypes(text.slice(text.indexOf(start),text.indexOf(end)));return vm.runInNewContext(code+';'+name,{packColor});}
const tileset=fixture('const componentTileset =','function TilesetTileThumbnailPreview','componentTileset');
const brushes=fixture('const componentBrushes:','function BrushThumbnailPreview','componentBrushes');
const swatches=vm.runInNewContext(text.slice(text.indexOf("const colors = [",text.indexOf('function SwatchesPreview'))).match(/const colors = (\[[^\n]+\])/)[1]);
const utilityKinds=vm.runInNewContext(text.slice(text.indexOf('function PixelUtilityIconPreview')).match(/const kinds = (\[[^\n]+\]) as const/)[1]);
const editIcons=fs.readFileSync(path.join(path.dirname(source),'app/edit-command-icons.ts'),'utf8');
const utilityExtras=[...editIcons.matchAll(/import \w+ from ['"]@\/assets\/pixel-icons\/([^'"]+)\.svg/g)].map(m=>m[1]);
const utilityIcons=[...utilityKinds,...utilityExtras,'ink-simple','ink-copy-alpha-color','ink-lock-alpha','draw-with-anchor','project-drawing-time','project-layer-count','selection-shrink','quick-command-anti-alias','animation-auto-link-off','animation-auto-link-on','pressure-dynamics'];
// Execute the actual detached preview callbacks, before its JSX return.
const pressureStart=text.indexOf('function PressureOptionsPreview(');
const pressureCode=stripTypeScriptTypes(text.slice(pressureStart,text.indexOf('  return <div',pressureStart))+'  return {mode, settings, selectMode, updateMapping};\n}');
const states=[];let cursor=0;
const useState=initial=>{const index=cursor++;if(!(index in states))states[index]=typeof initial==='function'?initial():initial;return [states[index],next=>{states[index]=typeof next==='function'?next(states[index]):next;}];};
const pressure=vm.runInNewContext(pressureCode+';PressureOptionsPreview',{useState});
const render=()=>{cursor=0;return pressure({locale:'zh-CN'});};
const pressureOracle=[];
for(const mode of [null,'off','on','intrinsic']){if(mode)render().selectMode(mode);const current=render();pressureOracle.push(JSON.parse(JSON.stringify({mode:current.mode,settings:current.settings})));}
const repository=path.resolve(__dirname,'../..');const cursorFile=fs.readFileSync(path.join(repository,'legacy/src/renderer/src/platform/cursor-theme.ts'),'utf8'),bindings={};
for(const m of cursorFile.matchAll(/^import (\w+) from ['"](@\/assets\/[^'"]+)['"]/gm))bindings[m[1]]=m[2];
let registry=stripTypeScriptTypes(cursorFile.slice(cursorFile.indexOf('export const CURSOR_ICON_LIBRARY'),cursorFile.indexOf('const cursorDefinitions'))).replace('export const','const');
const definitions=vm.runInNewContext(registry+';CURSOR_ICON_LIBRARY',bindings);
const literals=text.slice(text.indexOf('const previewLiterals'),text.indexOf('const previewText'));
const preview=text.match(/^const previewText[^\n]+/m)[0];
const helpers=text.slice(text.indexOf('const cursorNames'),text.indexOf('const toolLibraryItems'));
const items=vm.runInNewContext(stripTypeScriptTypes(literals+'\n'+preview+'\n'+helpers)+';cursorLibraryItems("zh-CN")',{CURSOR_ICON_LIBRARY:definitions});
const manifest=new Map(fs.readFileSync(path.join(repository,'native/assets/cursors/cursors.txt'),'utf8').trim().split(/\r?\n/).map(line=>{const row=line.split(/\s+/);return [row[0],row[1]];}));
const pointerIcons=items.map(item=>{const builtin=item.id.endsWith('.builtin');const key=item.id.slice(7).replace(/\.builtin$/,'');const file=builtin?path.basename(item.source):manifest.get(key);if(!file||!fs.existsSync(path.join(repository,'native/assets/cursors',file)))throw Error('Missing exact native pointer asset: '+item.id);return {id:item.id,name:item.name,file};});

const loader=require('./legacy-source-loader.cjs').createLegacySourceLoader(path.resolve(__dirname,'../../legacy/src/renderer/src'));
const zh=loader.load(path.resolve(__dirname,'../../legacy/src/renderer/src/locales/zh-CN.ts')).zhCNMessages;
const en=loader.load(path.resolve(__dirname,'../../legacy/src/renderer/src/locales/en-US.ts')).enUSMessages;
const texts=Object.fromEntries([...new Set([...Object.keys(zh),...Object.keys(en)])].filter(key=>key.startsWith('componentLibrary.')).map(key=>[key,zh[key]??en[key]]));
if(!texts['componentLibrary.preview.advancedEnabled'])throw Error('Missing original preview translations');
const toolIcons=(()=>{
const root=path.resolve(__dirname,'../..'),component=fs.readFileSync(path.join(root,'legacy/src/renderer/src/components/ComponentLibrary.tsx'),'utf8'),tools=fs.readFileSync(path.join(root,'legacy/src/renderer/src/components/app/editor-tools.tsx'),'utf8');
const copySource=stripTypeScriptTypes(fs.readFileSync(path.join(root,'legacy/src/renderer/src/locales/editor-tools.ts'),'utf8')).replace(/^export /gm,'');
const copies=vm.runInNewContext(copySource+';({editorToolCopyByLocale,fillToolCopyByLocale,lineToolCopyByLocale,moveToolCopyByLocale,selectionToolCopyByLocale,shapeToolCopyByLocale})');
const bindings={...copies,DEFAULT_APP_LOCALE:'zh-CN'};for(const m of tools.matchAll(/^import (\w+) from ['"](@\/assets\/[^'"]+)['"]/gm))bindings[m[1]]=m[2];
const data=tools.slice(tools.indexOf('const NORMAL_EDITOR_TOOL_ICON_BY_SOURCE'),tools.indexOf('const SELECTION_MODE_BASE')).replace(/^export /gm,'');
const literals=component.slice(component.indexOf('const previewLiterals'),component.indexOf('const previewText')),preview=component.match(/^const previewText[^\n]+/m)[0];
const helper=component.slice(component.indexOf('const toolLibraryItems'),component.indexOf('const localizeEntry'));
const locale=fs.readFileSync(path.join(root,'legacy/src/renderer/src/locales/zh-CN.ts'),'utf8'),labels={};
for(const m of locale.matchAll(/(['"])([^'"]+)\1\s*:\s*((?:"(?:\\.|[^"\\])*")|(?:'(?:\\.|[^'\\])*'))/g))labels[m[2]]=vm.runInNewContext('('+m[3]+')');
bindings.componentText=(_,key)=>{if(!labels[key])throw Error('Missing tool copy: '+key);return labels[key];};
const items=vm.runInNewContext(stripTypeScriptTypes(data+'\n'+literals+'\n'+preview+'\n'+helper)+';toolLibraryItems("zh-CN")',bindings);
const output=items.map(item=>{const record={id:item.id,name:item.name};for(const size of ['normal','large']){const source=item[size+'Source'];const file=path.basename(source,'.svg')+'.png',sourceSvg=fs.readFileSync(path.join(root,'legacy/src/renderer/src',source.slice(2)));const folder=['tool-icons'+(size==='large'?'/large':''),'utility-icons'].find(folder=>{const svg=path.join(root,'native/assets',folder,path.basename(source));return fs.existsSync(path.join(root,'native/assets',folder,file))&&fs.existsSync(svg)&&fs.readFileSync(svg).equals(sourceSvg);});if(!folder)throw Error('Missing exact migrated tool image: '+source);record[size]={folder,file};}return record;});

return output;})();
const tagCode=stripTypeScriptTypes(text.slice(text.indexOf('const tagKeys'),text.indexOf('const componentText')));
const localizeCode=stripTypeScriptTypes(text.slice(text.indexOf('const localizeEntry'),text.indexOf('export const COMPONENT_LIBRARY_ENTRIES')));
const localize=vm.runInNewContext(tagCode+'\n'+localizeCode+';localizeEntry',{componentText:(_,key)=>{if(!(key in texts))throw Error('Missing original component translation: '+key);return texts[key];}});
const selectGroups=vm.runInNewContext(stripTypeScriptTypes(text.slice(text.indexOf('const selectGroups'),text.indexOf('const colorPickerVariants')))+';selectGroups').map(group=>({label:zh[group.labelKey]??en[group.labelKey],options:group.options.map(option=>({value:option.value,label:zh[option.labelKey]??en[option.labelKey]}))}));
const localizedEntries=entries.map(entry=>{const translated=localize(entry,'zh-CN');return {...entry,...translated,searchText:`${entry.name} ${entry.description} ${entry.source} ${entry.tags.join(' ')} ${translated.name} ${translated.description} ${translated.tags.join(' ')}`};});
fs.mkdirSync(path.dirname(output),{recursive:true});fs.writeFileSync(output,JSON.stringify({entries:localizedEntries,tileset,brushes,swatches,texts,utilityIcons,pressureOracle,pointerIcons,toolIcons,selectGroups,legacyLocaleInputs:[...loader.inputs].sort()},(_,v)=>ArrayBuffer.isView(v)?Array.from(v):v,2)+'\n');
