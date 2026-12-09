const fs=require('node:fs'),path=require('node:path');
const {createLegacySourceLoader}=require('./legacy-source-loader.cjs');
const root=path.resolve(__dirname,'..'),loader=createLegacySourceLoader(path.join(root,'legacy/src/renderer/src'));
const locales=['zh-CN','en-US','ja-JP','ko-KR','fr-FR','de-DE','es-ES','pt-BR','ru-RU'];
const catalogs=locales.map(locale=>{const values=loader.load(path.join(root,'legacy/src/renderer/src/locales',locale+'.ts'));return Object.values(values).find(v=>v&&typeof v==='object'&&'app.menu.file' in v);});
if(catalogs.some(c=>!c))throw Error('Missing locale catalog');
const {paletteCopy}=require('./native-palette-copy.cjs');
const aliases={togglePalettePanel:'panel.palette',projectRollback:'rollback.title',importSpriteSheet:'spriteSheetImport.from.file',importSpriteSheetDocument:'spriteSheetImport.from.document',importSpriteSheetSelection:'spriteSheetImport.from.selection',rotateContentCounterClockwise:'app.menu.window.rotateCounterClockwise',rotateContentClockwise:'app.menu.window.rotateClockwise',centerContentHorizontal:'quickCommands.centerSelectionHorizontal',centerContentVertical:'quickCommands.centerSelectionVertical',toggleSelectedGroupCollapsed:'layers.expandCollapseGroup',toggleLayerMask:'layers.createLayerMask',toggleGroupMask:'layers.createLayerGroupMask',maskMoveBinding:'layers.enableLayerMaskMoveBinding',toggleLayerStyles:'layers.enableLayerStyles',toggleColorPanel:'color.scheme.svSquare',toggleMoonRingPanel:'color.scheme.moonRing',toggleHsPanel:'color.scheme.hsSquare',panelTabletAssist:'tablet.assist',openAbout:'app.menu.help.about'};
// Native-only wording has no legacy translation key. Keep this small list
// separate from copied catalogs; these labels introduce no command behavior.
const native={
 panelFolder:['资源管理器','Explorer','エクスプローラー','탐색기','Explorateur','Explorer','Explorador','Explorador','Проводник'],
 rotateContent180:['旋转 180°','Rotate 180°','180°回転','180° 회전','Rotation de 180°','Um 180° drehen','Girar 180°','Girar 180°','Повернуть на 180°'],
 invertColors:['反色','Invert colors','色を反転','색상 반전','Inverser les couleurs','Farben invertieren','Invertir colores','Inverter cores','Инвертировать цвета'],
 tips:['使用技巧','Tips','ヒント','사용 팁','Astuces','Tipps','Consejos','Dicas','Советы'],
 home:['首页','Home','ホーム','홈','Accueil','Startseite','Inicio','Início','Главная'],
 more:['更多','More','その他','더 보기','Plus','Mehr','Más','Mais','Ещё']
};
const rows=[...fs.readFileSync(path.join(root,'src/menu_catalog.cpp'),'utf8').matchAll(/\{"([^"]+)","([^"]*)",U"([^"]*)"/g)].map(m=>({id:m[1],source:m[3]}));
rows.push({id:'home',source:'首页'},{id:'more',source:'更多'},{id:'deleteGroupMask',source:'删除图层组蒙版'},{id:'createGroupMask',source:'创建图层组蒙版'},{id:'disableMaskBinding',source:'停用绑定移动'},{id:'enableMaskBinding',source:'开启绑定移动'},{id:'hideSelectionOutline',source:'隐藏蚂蚁线'},{id:'showSelectionOutline',source:'显示蚂蚁线'});
Object.assign(aliases,{deleteGroupMask:'layers.deleteLayerGroupMask',createGroupMask:'layers.createLayerGroupMask',disableMaskBinding:'layers.disableLayerMaskMoveBinding',enableMaskBinding:'layers.enableLayerMaskMoveBinding'});
const result={locales,rows:[]};
for(const row of rows){let key=aliases[row.id];if(!key&&!native[row.id]){const keys=Object.keys(catalogs[0]).filter(k=>catalogs[0][k]===row.source);key=keys.find(k=>k.startsWith('app.menu.'))??keys.find(k=>k.startsWith('common.'))??keys[0];}
 if(!key&&!native[row.id])throw Error('Unmapped native menu label: '+row.id+' '+row.source);
 const values=native[row.id]??catalogs.map(c=>c[key]);if(values.some(v=>typeof v!=='string'))throw Error('Missing translation: '+row.id+' '+key);
 result.rows.push({...row,key:key??null,values:[row.source,...values.slice(1)].map((value,index)=>paletteCopy(value,index))});
}
result.legacyInputs=[...loader.inputs];
const out=path.resolve(process.argv[2]??path.join(root,'build/menu-language.json'));fs.mkdirSync(path.dirname(out),{recursive:true});fs.writeFileSync(out,JSON.stringify(result));console.log(result.rows.length+' menu labels in nine locales');
