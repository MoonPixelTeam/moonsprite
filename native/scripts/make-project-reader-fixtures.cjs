// Invoke actual legacy sparse encoder and fflate, rather than copy an encoder into tests.
const fs=require('fs'),path=require('path'),vm=require('vm');
const root=path.resolve(process.argv[2]),out=path.resolve(process.argv[3]);
function legacyDependency(name) {
  try {return require(path.join(root,'legacy/node_modules',name));}
  catch(error) {
    if(error.code!=='MODULE_NOT_FOUND') throw error;
    const store=path.join(root,'legacy/node_modules/.pnpm');
    const matches=fs.readdirSync(store).filter(entry=>entry.startsWith(name+'@'));
    if(matches.length!==1) throw error;
    return require(path.join(store,matches[0],'node_modules',name));
  }
}
const {stripTypeScriptTypes}=require('node:module');
const {zipSync,strToU8,unzipSync}=legacyDependency('fflate');
if(process.argv[4]==='--verify-native-output'){for(const count of [65535,65536]){const decoded=unzipSync(fs.readFileSync(path.join(out,'native-zip64-'+count+'.zip')));if(Object.keys(decoded).length!==count||!Buffer.from(decoded['empty/00000']).equals(Buffer.from([1,2,3]))||!Buffer.from(decoded['empty/'+(count-1)]).equals(Buffer.from([4,5,6])))throw Error('Actual legacy cannot read native ZIP64 count '+count);}fs.writeFileSync(path.join(out,'zip64-native-output-legacy-validation.json'),JSON.stringify({actualLegacyReadsNativeZip64:true,entryCounts:[65535,65536],firstAndLastPayloadsPreserved:true},null,2));console.log('Actual legacy fflate read native ZIP64 writer outputs for 65535 and 65536 resources');process.exit(0);}
const source=fs.readFileSync(path.join(root,'legacy/src/renderer/src/core/project-format-raster.ts'),'utf8');
const start=source.indexOf('const tileContainsContent =');
const end=source.indexOf('export const encodeRuntimeRasterData =');
if(start<0 || end<start) throw Error('Legacy encoder source changed; review fixture extraction');
const code=`const SPARSE_TILE_SIZE=64,SPARSE_TILE_HEADER_BYTES=24,SPARSE_TILE_ENTRY_BYTES=16,SPARSE_TILE_MAGIC=0x3154534d;
const toU8=(array:any)=>new Uint8Array(array.buffer,array.byteOffset,array.byteLength);
${source.slice(start,end)};`;
const context={exports:{},Uint8Array,Uint8ClampedArray,Uint32Array,DataView};
vm.runInNewContext(stripTypeScriptTypes(code.replace('export const encodeSparseRasterData', 'const encodeSparseRasterData'))+';exports.encodeSparseRasterData=encodeSparseRasterData;',context);
const encode=context.exports.encodeSparseRasterData;
const raw=new Uint8ClampedArray([10,20,30,255,90,80,70,0,1,2,3,128,255,254,253,252]);
const large=new Uint8ClampedArray(130*66*4);
large.set([3,4,5,255],(65*130+129)*4); // Partial edge tile, beyond the first tile row/column.
large.set([90,80,70,0],(64*130+128)*4); // Hidden RGB must survive.
const sparse=encode(large,'rgba',130,66),empty=encode(new Uint8ClampedArray(64*64*4),'rgba',64,64);
if(sparse.encoding!=='sparse-tiles-v1'||empty.encoding!=='sparse-tiles-v1') throw Error('Expected sparse encoder fixtures');
const manifest=strToU8(JSON.stringify({app:'MoonSprite',schemaVersion:21,document:{schemaVersion:21,width:130,height:66,colorMode:'rgba'}}));
const files={'manifest.json':manifest,'layers/raw.rgba':raw,'cels/edge.rgba.tiles':sparse.data,'cels/empty.rgba.tiles':empty.data};
fs.mkdirSync(out,{recursive:true});
for(const level of [0,6]) fs.writeFileSync(path.join(out,`legacy-${level}.zip`),zipSync(files,{level}));
fs.writeFileSync(path.join(out,'edge.tiles'),sparse.data);
fs.writeFileSync(path.join(out,'empty.tiles'),empty.data);
console.log('Generated stored/deflated ZIP and sparse fixtures from legacy encoder');

// Metadata-only ZIP64 variants retain the actual legacy-encoded payloads.
const zipSource=fs.readFileSync(path.join(root,'legacy/src/renderer/src/core/project-format-zip.ts'),'utf8');
const directoryStart=zipSource.indexOf('export const projectZipDirectory ='),directoryStop=zipSource.indexOf('\nexport ',directoryStart+1);
if(directoryStart<0||directoryStop<0)throw Error('Review legacy ZIP directory extraction');
const directoryContext={exports:{},DataView,TextDecoder,Map};vm.runInNewContext(stripTypeScriptTypes(zipSource.slice(directoryStart,directoryStop).replace('export const','const'))+';exports.directory=projectZipDirectory;',directoryContext);
function end64(offset,size,count,sentinel=true,comment=''){
 const record=Buffer.alloc(56);record.writeUInt32LE(0x06064b50);record.writeBigUInt64LE(44n,4);record.writeUInt16LE(45,12);record.writeUInt16LE(45,14);record.writeBigUInt64LE(BigInt(count),24);record.writeBigUInt64LE(BigInt(count),32);record.writeBigUInt64LE(BigInt(size),40);record.writeBigUInt64LE(BigInt(offset),48);
 const locator=Buffer.alloc(20);locator.writeUInt32LE(0x07064b50);locator.writeBigUInt64LE(BigInt(offset+size),8);locator.writeUInt32LE(1,16);
 const end=Buffer.alloc(22+Buffer.byteLength(comment));end.writeUInt32LE(0x06054b50);end.writeUInt16LE(sentinel?0xffff:count,8);end.writeUInt16LE(sentinel?0xffff:count,10);end.writeUInt32LE(sentinel?0xffffffff:size,12);end.writeUInt32LE(sentinel?0xffffffff:offset,16);end.writeUInt16LE(Buffer.byteLength(comment),20);end.write(comment,22);return Buffer.concat([record,locator,end]);
}
function convert64(input,options={}){
 input=Buffer.from(input);const end=input.length-22,count=input.readUInt16LE(end+10),locals=[],central=[];let at=input.readUInt32LE(end+16),offset=0;
 for(let i=0;i<count;++i){const name=input.readUInt16LE(at+28),extra=input.readUInt16LE(at+30),comment=input.readUInt16LE(at+32),oldOffset=input.readUInt32LE(at+42),compressed=input.readUInt32LE(at+20),size=input.readUInt32LE(at+24);let local=Buffer.from(input.subarray(oldOffset,oldOffset+30+input.readUInt16LE(oldOffset+26)+input.readUInt16LE(oldOffset+28)));if(local.readUInt16LE(6)&8)throw Error('Unexpected descriptor in original legacy zipSync fixture');const payload=input.subarray(oldOffset+local.length,oldOffset+local.length+compressed);const flags=local.readUInt16LE(6)|(options.descriptor?8:0);local.writeUInt16LE(flags,6);
  if(options.local){const field=Buffer.alloc(20);field.writeUInt16LE(1);field.writeUInt16LE(16,2);field.writeBigUInt64LE(BigInt(options.descriptor?0:size),4);field.writeBigUInt64LE(BigInt(options.descriptor?0:compressed),12);local.writeUInt16LE(45,4);local.writeUInt32LE(0xffffffff,18);local.writeUInt32LE(0xffffffff,22);local.writeUInt16LE(local.readUInt16LE(28)+field.length,28);local=Buffer.concat([local,field]);}
  if(options.descriptor){local.writeUInt32LE(0,14);if(!options.local){local.writeUInt32LE(0,18);local.writeUInt32LE(0,22);}}
  let descriptor=Buffer.alloc(0);if(options.descriptor){descriptor=Buffer.alloc(24);descriptor.writeUInt32LE(0x08074b50);descriptor.writeUInt32LE(input.readUInt32LE(at+16),4);descriptor.writeBigUInt64LE(BigInt(compressed),8);descriptor.writeBigUInt64LE(BigInt(size),16);}
  locals.push(local,payload,descriptor);let header=Buffer.from(input.subarray(at,at+46+name+extra+comment));header.writeUInt16LE(flags,8);header.writeUInt32LE(offset,42);const values=[],mask=options.mask??[true,true,true,true];const actual=[size,compressed,offset,0],slots=[24,20,42,34];for(let n=0;n<4;++n)if(mask[n]){const value=Buffer.alloc(n===3?4:8);if(n===3){value.writeUInt32LE(actual[n]);header.writeUInt16LE(0xffff,slots[n]);}else{value.writeBigUInt64LE(BigInt(actual[n]));header.writeUInt32LE(0xffffffff,slots[n]);}values.push(value);}
  if(values.length){const body=Buffer.concat(values),field=Buffer.alloc(4+body.length);field.writeUInt16LE(1);field.writeUInt16LE(body.length,2);body.copy(field,4);header.writeUInt16LE(45,6);header.writeUInt16LE(extra+field.length,30);header=Buffer.concat([header.subarray(0,46+name+extra),field,header.subarray(46+name+extra)]);}
  central.push(header);offset+=local.length+payload.length+descriptor.length;at+=46+name+extra+comment;
 }
 const directory=Buffer.concat(central);if(options.noRecord){const tail=Buffer.alloc(22);tail.writeUInt32LE(0x06054b50);tail.writeUInt16LE(count,8);tail.writeUInt16LE(count,10);tail.writeUInt32LE(directory.length,12);tail.writeUInt32LE(offset,16);return Buffer.concat([...locals,directory,tail]);}
 return Buffer.concat([...locals,directory,end64(offset,directory.length,count,!options.classicEnd,options.comment??'')]);
}
let zip64Checks=0;const original=unzipSync(fs.readFileSync(path.join(out,'legacy-0.zip')));
function write64(name,input,options){const bytes=convert64(input,options),decoded=unzipSync(bytes);for(const key of Object.keys(original))if(!Buffer.from(decoded[key]??[]).equals(Buffer.from(original[key])))throw Error('Actual legacy ZIP64 decode differs: '+name+' '+key);if(!options.noRecord&&!options.classicEnd&&directoryContext.exports.directory(bytes)!==null)throw Error('Expected actual legacy fallback for ZIP64 end record');fs.writeFileSync(path.join(out,name),bytes);++zip64Checks;}
for(const level of [0,6])write64('zip64-'+level+'.zip',fs.readFileSync(path.join(out,'legacy-'+level+'.zip')),{local:true});
write64('zip64-local.zip',fs.readFileSync(path.join(out,'legacy-0.zip')),{local:true,mask:[false,false,false,false],noRecord:true});
for(let n=0;n<4;++n)write64('zip64-field-'+n+'.zip',fs.readFileSync(path.join(out,'legacy-0.zip')),{mask:[0,1,2,3].map(v=>v===n)});
write64('zip64-classic-end.zip',fs.readFileSync(path.join(out,'legacy-0.zip')),{local:true,classicEnd:true});
write64('zip64-descriptor.zip',fs.readFileSync(path.join(out,'legacy-6.zip')),{local:true,descriptor:true});
write64('zip64-comment.zip',fs.readFileSync(path.join(out,'legacy-0.zip')),{local:true,comment:'Legacy ZIP64 archive comment'});
const empty64=end64(0,0,0);if(Object.keys(unzipSync(empty64)).length)throw Error('Actual legacy empty ZIP64 differs');fs.writeFileSync(path.join(out,'zip64-empty.zip'),empty64);++zip64Checks;
// Genuine entry-count overflow exercises the 64-bit loop, not just sentinels.
{const locals=[],central=[];let offset=0;for(let n=0;n<65536;++n){const name=Buffer.from('empty/'+String(n).padStart(5,'0')),local=Buffer.alloc(30+name.length);local.writeUInt32LE(0x04034b50);local.writeUInt16LE(45,4);local.writeUInt16LE(0x800,6);local.writeUInt16LE(name.length,26);name.copy(local,30);locals.push(local);const row=Buffer.alloc(46+name.length);row.writeUInt32LE(0x02014b50);row.writeUInt16LE(45,4);row.writeUInt16LE(45,6);row.writeUInt16LE(0x800,8);row.writeUInt16LE(name.length,28);row.writeUInt32LE(offset,42);name.copy(row,46);central.push(row);offset+=local.length;}const directory=Buffer.concat(central),bytes=Buffer.concat([...locals,directory,end64(offset,directory.length,65536)]),decoded=unzipSync(bytes);if(Object.keys(decoded).length!==65536||decoded['empty/65535'].length!==0)throw Error('Actual legacy ZIP64 large directory differs');fs.writeFileSync(path.join(out,'zip64-many.zip'),bytes);++zip64Checks;
 const classicLocals=Buffer.concat(locals.slice(0,65535)),classicCentral=Buffer.concat(central.slice(0,65535)),tail=Buffer.alloc(22);tail.writeUInt32LE(0x06054b50);tail.writeUInt16LE(65535,8);tail.writeUInt16LE(65535,10);tail.writeUInt32LE(classicCentral.length,12);tail.writeUInt32LE(classicLocals.length,16);const classic=Buffer.concat([classicLocals,classicCentral,tail]);if(Object.keys(unzipSync(classic)).length!==65535)throw Error('Actual legacy ZIP32 maximum count differs');fs.writeFileSync(path.join(out,'zip32-max-count.zip'),classic);
}
fs.writeFileSync(path.join(out,'zip64-legacy-validation.json'),JSON.stringify({actualLegacyZip64Variants:zip64Checks,largeEntryCount:65536,legacyFallback:'projectZipDirectory null -> actual fflate unzipSync',library:'actual legacy fflate unzipSync',classicBoundaryCount:65535},null,2));
console.log('Actual legacy ZIP64 decoding passed '+zip64Checks+' variants including 65536 entries');
