// User-approved terminology overlay; immutable legacy catalogs retain their IDs.
const oldNames=['颜色板','Color Board','カラーボード','색상 보드','Nuancier','Farbtafel','Tablero de colores','Painel de cores','Цветовая панель'];
const names=['色板','Palette','パレット','팔레트','Palette','Palette','Paleta','Paleta','Палитра'];
function paletteCopy(text,locale){if(typeof text!=='string')return text;const old=oldNames[locale],name=names[locale];text=text.replaceAll(old,name).replaceAll(old.toLowerCase(),name.toLowerCase());return text.replaceAll('颜色板',name).replaceAll('调色板',name);}
module.exports={paletteCopy};
