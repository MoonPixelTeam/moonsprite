const fs=require('node:fs'),path=require('node:path'),vm=require('node:vm'),{stripTypeScriptTypes}=require('node:module');
const root=path.resolve(__dirname,'../..'),source=fs.readFileSync(path.join(root,'legacy/src/renderer/src/core/filter-presets.ts'),'utf8');
const context=vm.createContext({});vm.runInContext(stripTypeScriptTypes(source).replace(/^export /gm,'')+';globalThis.api={renderFilterPreset,FILTER_PRESETS};',context);
const rows=[];for(let i=0;i<context.api.FILTER_PRESETS.length;i++)for(const [width,height] of [[1025,3],[3,1025],[4097,257]]){
 const bytes=context.api.renderFilterPreset(context.api.FILTER_PRESETS[i].id,width,height);let hash=2166136261,visible=false;
 for(let n=0;n<bytes.length;n+=4){const word=(bytes[n]|bytes[n+1]<<8|bytes[n+2]<<16|bytes[n+3]<<24)>>>0;hash=Math.imul(hash^word,16777619)>>>0;visible ||= bytes[n+3]!==0;}
 rows.push([i,width,height,hash,Number(visible)].join(' '));
}
const out=path.resolve(process.argv[2]||path.join(root,'native/build/filter-canvas-oracle.txt'));fs.mkdirSync(path.dirname(out),{recursive:true});fs.writeFileSync(out,rows.join('\n')+'\n');console.log('18 actual legacy filter canvas pixel checksums written');
