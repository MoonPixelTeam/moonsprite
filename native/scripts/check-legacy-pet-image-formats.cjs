// Check the actual legacy upload boundary before declaring a migration gap.
const fs = require('node:fs');
const path = require('node:path');
const crypto = require('node:crypto');
const root = path.resolve(__dirname, '../..');
const { chromium } = require(path.join(root, 'legacy/node_modules/playwright'));
const source = fs.readFileSync(path.join(root, 'legacy/scripts/export-pet-package.mjs'), 'utf8');
function declaration(name) {
  const matches = source.match(new RegExp('const ' + name + '=[^\\r\\n]+', 'g'));
  if (!matches || matches.length !== 1) throw Error('Legacy declaration drifted: ' + name);
  return matches[0];
}
const implementation = ['decodeImage', 'scaleSurface', 'decodeStill'].map(declaration).join('\n');
(async () => {
  const build = path.join(root, 'native/build'); fs.mkdirSync(build, { recursive: true });
  const profile = path.join(build, 'pet-image-browser-test-owned-' + process.pid);
  fs.mkdirSync(profile); fs.writeFileSync(path.join(profile, 'test-owned.marker'), 'actual legacy image-format boundary');
  const context = await chromium.launchPersistentContext(profile, { channel: 'msedge', headless: true });
  try {
    const page = await context.newPage();
    const result = await page.evaluate(async implementation => {
      const decode = new Function('bytes', 't', 'const MAX_EDGE=192;\n' + implementation + '\nreturn decodeStill(bytes);');
      const png = Uint8Array.from(atob('iVBORw0KGgoAAAANSUhEUgAAAAIAAAABCAYAAAD0In+KAAAAD0lEQVR4nGP4z8DwHwgbABB5A359Y87XAAAAAElFTkSuQmCC'), value => value.charCodeAt(0));
      const ico = new Uint8Array(22 + png.length); ico.set([0,0,1,0,1,0,2,1,0,0,1,0,32,0,0,0,0,0,22,0,0,0]); new DataView(ico.buffer).setUint32(14, png.length, true); ico.set(png, 22);
      const svg = new TextEncoder().encode('<svg xmlns="http://www.w3.org/2000/svg" width="4" height="3"><rect width="4" height="3" fill="red"/></svg>');
      const cases = [];
      for (const [format, bytes] of [['png', png], ['ico', ico], ['svg', svg]]) {
        try { const decoded = await decode(bytes, value => value); cases.push({ format, accepted: true, width: decoded.sheet.width, height: decoded.sheet.height, durations: decoded.durations }); }
        catch (error) { cases.push({ format, accepted: false, error: String(error) }); }
      }
      // Positive control: the same SVG bytes are browser-decodable with an
      // explicit MIME. This isolates the actual legacy untyped-Blob behavior.
      const url = URL.createObjectURL(new Blob([svg], { type: 'image/svg+xml' }));
      try { const image = await new Function('url', implementation + '\nreturn decodeImage(url);')(url); cases.push({ format: 'svg-explicit-mime-control', accepted: true, width: image.naturalWidth, height: image.naturalHeight }); }
      finally { URL.revokeObjectURL(url); }
      return cases;
    }, implementation);
    const report = { browser: context.browser().version(), legacySha256: crypto.createHash('sha256').update(source).digest('hex'), cases: result };
    fs.writeFileSync(path.join(build, 'legacy-pet-image-formats.json'), JSON.stringify(report, null, 2));
    if (!result[0].accepted || !result[1].accepted || result[2].accepted || !result[3].accepted) throw Error('Legacy image capability boundary changed; inspect the report');
    process.stdout.write('Actual legacy pet upload: PNG/ICO accepted; untyped SVG rejected; explicit-MIME SVG positive control accepted.\n');
  } finally { await context.close(); }
})().catch(error => { process.stderr.write(String(error) + '\n'); process.exitCode = 1; });
