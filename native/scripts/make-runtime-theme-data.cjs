// Evaluate the actual legacy palette/default/contrast derivation, without DOM.
const fs = require('node:fs');
const vm = require('node:vm');
const {stripTypeScriptTypes} = require('node:module');
const [source, output] = process.argv.slice(2);
let code = fs.readFileSync(source, 'utf8');
const dependency = "import { readStoredString, writeStoredString } from './storage'";
if (code.split(dependency).length !== 2) throw Error('Theme storage import drifted');
code = code.replace(dependency, '');
code = stripTypeScriptTypes(code).replace(/^export /gm, '');
const result = vm.runInNewContext(code + `
const nativeColor=value=>{let bytes;if(value.startsWith('#')){const h=value.slice(1);bytes=[0,2,4].map(i=>parseInt(h.slice(i,i+2),16));bytes.push(h.length===8?parseInt(h.slice(6,8),16):255)}else{const n=value.match(/[0-9.]+/g).map(Number);bytes=[...n.slice(0,3),Math.round((n[3]??1)*255)]}return (bytes[0]|bytes[1]<<8|bytes[2]<<16|bytes[3]<<24)>>>0};
JSON.stringify(BUILT_IN_THEMES.map(definition=>{const resolved=resolveTheme({activeThemeId:definition.id,customThemes:[]});return {id:definition.id,name:definition.name,...resolved,colors:Object.fromEntries(Object.entries(resolved.variables).map(([key,value])=>[key,nativeColor(value)]))}}))`, {});
fs.mkdirSync(require('node:path').dirname(output), {recursive:true});
fs.writeFileSync(output, result + '\n');
