const fs = require('node:fs');
const path = require('node:path');
const { createLegacySourceLoader } = require('./legacy-source-loader.cjs');
const root = path.resolve(__dirname, '../..');
const base = path.join(root, 'legacy/src/renderer/src');
const locales = ['zh-CN', 'en-US', 'ja-JP', 'ko-KR', 'fr-FR', 'de-DE', 'es-ES', 'pt-BR', 'ru-RU'];
const fontPath = 'native/assets/fonts/fusion-pixel-10px-monospaced-zh_hans.bdf';
const font = fs.readFileSync(path.join(root, fontPath), 'utf8');
const codes = new Set([...font.matchAll(/^ENCODING (\d+)$/gm)].map(match => Number(match[1])));
const primaryGlyphs=codes.size;
const fallbackPath='native/assets/fonts/moonsprite-ui-fallback-10px.bdf';
for(const match of fs.readFileSync(path.join(root,fallbackPath),'utf8').matchAll(/^ENCODING (\d+)$/gm))codes.add(Number(match[1]));
const loader = createLegacySourceLoader(base);
const rows = locales.map(locale => {
  const catalog = Object.values(loader.load(path.join(base, 'locales', locale + '.ts')))
    .find(value => value && 'preferences.title' in value);
  if (!catalog) throw new Error('Missing actual locale catalog: ' + locale);
  const missing = new Map();
  for (const [key, value] of Object.entries(catalog)) {
    if (typeof value !== 'string') continue;
    for (const character of value) {
      if (/\s/u.test(character) || codes.has(character.codePointAt(0))) continue;
      const item = missing.get(character) || { character, codepoint: 'U+' + character.codePointAt(0).toString(16).toUpperCase().padStart(4, '0'), occurrences: 0, keys: [] };
      ++item.occurrences;
      if (!item.keys.includes(key)) item.keys.push(key);
      missing.set(character, item);
    }
  }
  const characters = [...missing.values()].sort((a, b) => b.occurrences - a.occurrences || a.codepoint.localeCompare(b.codepoint));
  return { locale, messageCount: Object.keys(catalog).length, missingDistinct: characters.length, missingOccurrences: characters.reduce((total, item) => total + item.occurrences, 0), characters };
});
const report = { scope: 'Actual legacy locale catalogs against configured Fusion plus missing-only 10px fallback; catalog coverage only, not UI reachability or rendered visual acceptance.', fontPath, fallbackPath, primaryGlyphs, fontGlyphs: codes.size, rows };
const output = process.argv.indexOf('--output');
if (output !== -1) {
  if (!process.argv[output + 1]) throw new Error('--output requires a file path');
  fs.writeFileSync(path.resolve(process.argv[output + 1]), JSON.stringify(report, null, 2) + '\n');
}
console.log(JSON.stringify({ fontGlyphs: report.fontGlyphs, rows: rows.map(({ locale, messageCount, missingDistinct, missingOccurrences }) => ({ locale, messageCount, missingDistinct, missingOccurrences })) }, null, 2));
if (process.argv.includes('--strict') && rows.some(row => row.missingDistinct)) process.exitCode = 1;
