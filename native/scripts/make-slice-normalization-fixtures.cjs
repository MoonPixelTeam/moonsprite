// Reuses actual legacy slices.ts and the existing project fixture container.
const fs=require('node:fs'),path=require('node:path');
const repo=path.resolve(__dirname,'../..'),root=path.join(repo,'legacy/src/renderer/src');
const {unzipSync,zipSync,strFromU8,strToU8}=require('node:module').createRequire(path.join(repo,'legacy/package.json'))('fflate');
const base=path.resolve(process.argv[2]||path.join(repo,'native/build/project-manifest-fixtures/valid.moonsprite'));
const files=unzipSync(fs.readFileSync(base)),manifest=JSON.parse(strFromU8(files['manifest.json']));
const {load}=require('./legacy-source-loader.cjs').createLegacySourceLoader(root);
const {normalizeDocumentSlices}=load(path.join(root,'core/slices.ts'));
const output=path.resolve(process.argv[3]||path.join(repo,'native/build/slice-reader-module-owned'));fs.mkdirSync(output,{recursive:true});
const values=[null,false,true,'',' ','\u00a0\u3000\ufeff','0','1','2.5','-1.5','0x10','0b10','0o10','1e30','1e309','Infinity','NaN','1junk','-0x1','inf',[],[null],[true],[false],[2.5],[[-1.5]],[[null]],[1,2],{},0,1,-1.5,2.5,1e30];
const rows=[];for(const key of ['x','y','width','height'])for(const value of values){const candidate={id:'candidate',name:' a/b:*? ',x:0,y:0,width:2,height:2};candidate[key]=value;rows.push({input:[candidate]});}
for(const input of [null,{},[],[null,false,3,{}],[{id:'\u00a0\ufeff id \u3000',x:0,y:0,width:1,height:1},{id:'id',x:1,y:1,width:1,height:1}],[{id:' \ufeff ',x:0,y:0,width:1,height:1}],[{id:'missing-width',x:0,y:0,height:1},{id:'valid',x:null,y:false,width:true,height:'2',name:12}],[{id:'bad',x:'NaN',y:0,width:1,height:1},{id:'good',x:0,y:0,width:1,height:1,name:''}]])rows.push({input});
rows.forEach((row,i)=>{row.file=`case-${i}.moonsprite`;row.expected=normalizeDocumentSlices(row.input,manifest.document.width,manifest.document.height);const copy=structuredClone(manifest);copy.document.slices=row.input;fs.writeFileSync(path.join(output,row.file),zipSync({...files,'manifest.json':strToU8(JSON.stringify(copy))}));});
fs.writeFileSync(path.join(output,'cases.json'),JSON.stringify(rows,null,2));console.log(`${rows.length} cases from actual legacy normalizeDocumentSlices`);
