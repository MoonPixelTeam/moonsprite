const fs=require('node:fs'),path=require('node:path'),vm=require('node:vm');
const {stripTypeScriptTypes}=require('node:module');
function createLegacySourceLoader(root){root=path.resolve(root);
const cache = new Map();
const inputs = new Set();
function load(file) {
  file = path.resolve(file);
  if (!file.startsWith(root + path.sep)) throw Error('Search metadata import outside legacy renderer');
  if (file.endsWith('.svg')) return file;
  if (!path.extname(file)) file += '.ts';
  if (cache.has(file)) return cache.get(file).exports;
  inputs.add(path.relative(root, file).replaceAll('\\', '/'));
  const module = { exports: {} }; cache.set(file, module);
  let code = stripTypeScriptTypes(fs.readFileSync(file, 'utf8'));
  code = code.replace(/^import\s+(.+?)\s+from\s+['"]([^'"]+)['"];?\s*$/gm, (_, binding, name) => {
    const value = name.endsWith('.svg') ? JSON.stringify(name) : `require(${JSON.stringify(name)})`;
    if (binding.startsWith('{')) return `const ${binding.replace(/\bas\b/g, ':')} = ${value};`;
    return `const ${binding} = ${value};`;
  });
  const exported = [];
  code = code.replace(/export\s+(const|function|class)\s+(\w+)/g, (_, kind, name) => { exported.push(name); return `${kind} ${name}`; });
  code += '\nmodule.exports = {' + exported.join(',') + '};';
  const requireLocal = name => load(name.startsWith('@/') ? path.join(root, name.slice(2)) : path.resolve(path.dirname(file), name));
  vm.runInNewContext(code, { module, exports: module.exports, require: requireLocal }, { filename: file });
  return module.exports;
}
return {load,inputs};
}
module.exports={createLegacySourceLoader};
