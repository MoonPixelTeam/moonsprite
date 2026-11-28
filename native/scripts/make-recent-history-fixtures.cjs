// Execute the repository's actual home-history operations; storage and clock
// are deterministic adapters, not a rewritten history algorithm.
const fs=require('fs'),path=require('path'),vm=require('vm');
const {stripTypeScriptTypes}=require('node:module');
const root=path.resolve(__dirname,'../..');
const source=fs.readFileSync(path.join(root,'legacy/src/renderer/src/core/home-history.ts'),'utf8').replace(/^import .*\r?\n/,'').replace(/export /g,'');
let stored=[],stamp=0;const api={};
vm.runInNewContext(stripTypeScriptTypes(source)+'\nObject.assign(api,{get:getRecentProjects,record:recordRecentProject,pin:toggleRecentProjectPinned,remove:removeRecentProject,clear:clearRecentProjects,reorder:reorderRecentProjects});',{api,Date:{now:()=>stamp},readStoredJson:()=>structuredClone(stored),writeStoredJson:(_,value)=>{stored=structuredClone(value);return true;}});
const cpp=s=>JSON.stringify(s), projects=v=>v.length+'\n'+v.map(p=>cpp(p.filePath)+' '+p.lastOpened+' '+Number(p.pinned)).join('\n')+'\n';
const cases=[];
function action(kind,paths=[]){const before=api.get();stamp+=17;if(kind==='clear')api.clear();else if(kind==='reorder')api.reorder(paths);else api[kind](paths[0]);cases.push(cpp(kind)+' '+stamp+' '+paths.length+'\n'+paths.map(cpp).join('\n')+'\n'+projects(before)+projects(api.get()));}
stored=[{filePath:'A.png',lastOpened:1,pinned:false},{filePath:'A.png',lastOpened:3,pinned:true},{filePath:'B.png',lastOpened:2,pinned:false},{filePath:'B.png',lastOpened:4,pinned:false}];
action('reorder',[]);action('reorder',['A.png']);action('pin',['B.png']);action('record',['B.png']);action('remove',['A.png']);action('clear');
// Both ordinary and over-cap persisted sets, all nine unchanged legacy suffixes.
for(let run=0;run<5;run++){
 stored=Array.from({length:run===0?32:8},(_,i)=>({filePath:'C:/art/'+i+'.png',lastOpened:i,pinned:i%3===0}));
 for(let i=0;i<96;i++){
  const suffix=['moonsprite','ase','aseprite','png','jpg','jpeg','webp','bmp','gif'][i%9];
  const file='C:/art/'+(i%29)+'.'+suffix;
  switch(i%8){case 0:case 1:case 2:action('record',[file]);break;case 3:action('pin',[api.get()[i%Math.max(1,api.get().length)]?.filePath||file]);break;case 4:action('reorder',[file,...api.get().slice(-3).map(p=>p.filePath),file,'missing.png']);break;case 5:action('remove',[file]);break;case 6:action('record',['C:/ignored.lua']);break;case 7:if(i%24===23)action('clear');else action('reorder',[]);}
 }
}
let out='#pragma once\n// Generated from actual legacy home-history.ts; bounded text chunks.\ninline const char* recentHistoryChunks[]={\n'+cases.map(value=>'R"HISTORY('+value+')HISTORY"').join(',\n')+'\n};\n';
fs.writeFileSync(path.join(root,'native/tests/fixtures/recent_history_legacy.h'),out);console.log(cases.length+' actual legacy history transitions');
