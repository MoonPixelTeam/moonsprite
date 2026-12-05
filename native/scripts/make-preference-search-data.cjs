const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
const root = path.resolve(process.argv[2] || path.join(__dirname, '../../legacy/src/renderer/src'));
const output = path.resolve(process.argv[3] || path.join(__dirname, '../assets/preference-search.json'));
const { stripTypeScriptTypes } = require('node:module');
const {load,inputs}=require('./legacy-source-loader.cjs').createLegacySourceLoader(root);
const zh = load(path.join(root, 'locales/zh-CN.ts')).zhCNMessages;
const en = load(path.join(root, 'locales/en-US.ts')).enUSMessages;
const localeNames=['zh-CN','en-US','ja-JP','ko-KR','fr-FR','de-DE','es-ES','pt-BR','ru-RU'];
const metadata = load(path.join(root, 'components/app/quick-command-registry.ts')).QUICK_COMMAND_METADATA;
const sourcePath = path.join(root, 'components/dialogs/PreferencesDialog.tsx');
inputs.add('components/dialogs/PreferencesDialog.tsx');
const source = fs.readFileSync(sourcePath, 'utf8');
const match = source.match(/export const PREFERENCE_SEARCH_KEYS[^=]*= ([\s\S]*?\n})/);
if (!match) throw Error('Missing actual preference search keys');
const expression = match[1];
function literal(file, name) {
  inputs.add(file); const text = fs.readFileSync(path.join(root, file), 'utf8');
  const found = text.match(new RegExp('export const ' + name + '[^=]*= (\\[[^\\]]*\\])'));
  if (!found) throw Error('Missing actual literal ' + name); return vm.runInNewContext(found[1]);
}
const context = { QUICK_COMMAND_SEARCH_KEYS: Object.values(metadata).flatMap(({ label, description }) => [label, description]), RIGHT_CLICK_ACTIONS: literal('core/file-preferences.ts', 'RIGHT_CLICK_ACTIONS'), PIXEL_FORMATS: literal('core/pixel-format.ts', 'PIXEL_FORMATS') };
const keys = vm.runInNewContext(stripTypeScriptTypes('const keys = ' + expression + '; globalThis.result = keys;'), context); // result read below

const sections = ['general', 'quickCommands', 'appearance', 'theme', 'cursor', 'editing', 'tools', 'undo', 'files', 'colorLayers', 'presets', 'extensions', 'tablet', 'reset'];
function buildCorpus(locale) {
const messages=Object.values(load(path.join(root,'locales',locale+'.ts'))).find(c=>c&&'preferences.title' in c);
const translate=key=>messages[key]??zh[key]??en[key]??key;
const fields = sections.map(() => ({}));
const dimSections = sections.map(() => false);
// The legacy settings source uses non-nested FormField elements. Preserve
// their own label/hint/tooltip/options copy; descriptions are not searchText.
function sectionOf(offset) {
  const before = source.slice(0, offset), matches = [...before.matchAll(/\{section\s*===\s*['"]([^'"]+)['"]\s*&&/g)];
  return matches.length ? sections.indexOf(matches.at(-1)[1]) : -1;
}
for (const match of source.matchAll(/<PreferenceGroup\b/g)) { const section = sectionOf(match.index); if (section >= 0) dimSections[section] = true; }
for (const match of source.matchAll(/<FormField\b[\s\S]*?<\/FormField>/g)) {
  const section = sectionOf(match.index), block = match[0].replace(/description:\s*t\(['"][^'"]+['"]\)/g, '');
  const label = block.match(/label=\{t\(['"]([^'"]+)['"]/);
  if (section < 0 || !label) continue;
  const keys = [...block.matchAll(/\bt\(['"]([^'"]+)['"]/g)].map(value => value[1]);
  fields[section][zh[label[1]] ?? label[1]] = [...new Set(keys)].map(translate).join(' ');
  const property = block.match(/value=\{(?:String\()?preferences\.([\w.]+)/);
  if (property) fields[section]['@id:' + sections[section] + '.' + property[1]] = fields[section][zh[label[1]] ?? label[1]];
}
// Direct PreferenceToggle elements have the same label/tooltip search contract.
for (const match of source.matchAll(/<PreferenceToggle\b[\s\S]*?\/>/g)) {
  const section=sectionOf(match.index),block=match[0],label=block.match(/label=\{t\(['"]([^'"]+)['"]/);
  if(section<0||!label)continue;
  const keys=[...block.matchAll(/\bt\(['"]([^'"]+)['"]/g)].map(value=>value[1]);
  const text=[...new Set(keys)].map(translate).join(' ');
  fields[section][zh[label[1]]??label[1]]=text;
  const property=block.match(/checked=\{preferences\.([\w.]+)/);
  if(property)fields[section]['@id:'+sections[section]+'.'+property[1]]=text;
}
// The legacy toggle helper forwards [label, tooltip] to PreferenceToggle.
// Scan its balanced calls, not handler/runtime values or arbitrary DOM text.
for (const match of source.matchAll(/\btoggle\(\s*t\(['"]([^'"]+)['"]/g)) {
  const section = sectionOf(match.index); if (section < 0) continue;
  let depth = 0, quote = '', escaped = false, end = match.index;
  for (let i = source.indexOf('(', match.index); i < source.length; ++i) {
    const c = source[i];
    if (quote) { if (escaped) escaped = false; else if (c === '\\') escaped = true; else if (c === quote) quote = ''; continue; }
    if (c === "'" || c === '"' || c === '`') { quote = c; continue; }
    if (c === '(') ++depth; else if (c === ')' && --depth === 0) { end = i + 1; break; }
  }
  if (end === match.index) throw Error('Unclosed actual preference toggle');
  const keys = [...source.slice(match.index, end).matchAll(/\bt\(['"]([^'"]+)['"]/g)].map(value => value[1]);
  fields[section][zh[match[1]] ?? match[1]] = [...new Set(keys)].map(translate).join(' ');
  const property = source.slice(match.index, end).match(/,\s*preferences\.([\w.]+)/);
  if (property) fields[section]['@id:' + sections[section] + '.' + property[1]] = fields[section][zh[match[1]] ?? match[1]];
}
const retired = key => key.startsWith('preferences.viewDragSensitivity') || key.startsWith('preferences.localHistory') || key.startsWith('preferences.toolRail');
const titleKeys = Object.fromEntries(sections.map(name => [name, 'preferences.sections.' + name]));
const generalExtra = ['preferences.interactionHints', 'preferences.tooltips', 'canvas.keyDisplay', 'preferences.keyDisplayFunction', 'preferences.keyDisplaySize', 'preferences.keyDisplayDuration'];
const result = { version: 1, locale, sections: sections.map(name => [titleKeys[name], ...(keys[name] || []).filter(key => !retired(key)), ...(name === 'general' ? generalExtra : [])].map(translate)), fields, dimSections, sources: [...inputs].sort() };
if (result.sections.length !== 14 || !fields[0]['界面缩放']) throw Error('Incomplete legacy preference search metadata');
return result;
}
const localized=localeNames.map(buildCorpus);
const result={...localized[0],locales:localized,sources:[...inputs].sort()};
fs.mkdirSync(path.dirname(output), { recursive: true }); fs.writeFileSync(output, JSON.stringify(result, null, 2) + '\n');
process.stdout.write(`Derived ${localized.length} locales of actual legacy navigation and field search corpora.\n`);
