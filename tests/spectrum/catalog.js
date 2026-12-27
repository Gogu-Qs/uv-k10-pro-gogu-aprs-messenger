// Run with node tests/spectrum/catalog.js /path/to/uvstudio/js
// after building App/apps/spectrum. Exercise UV Studio's own catalog check.
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const dir = path.resolve(process.argv[2]);
const studio = require(path.join(dir, 'app-catalog.js'));
const js = fs.readFileSync(path.join(dir, 'flash.js'), 'utf8');
function source(name) {
    const start = js.indexOf('function ' + name + '(');
    assert.ok(start >= 0, name);
    return js.slice(start, js.indexOf('\n}', start) + 2);
}
const vm = require('node:vm');
const context = vm.createContext({appCompatibilityKnown: true, appLatestVersions: new Map(), appCompatibleVersions: new Map()});
for (const name of ['appVersionParts', 'appCompareVersions', 'appCatalogKey', 'appHasFirmwareMismatch'])
    vm.runInContext(source(name), context);
const parse = file => studio.parseAppHeader(fs.readFileSync(file));
for (const file of fs.readdirSync('archive/apps/v8.0.0').filter(f => /\.app$/i.test(f))) {
    const h = parse('archive/apps/v8.0.0/' + file);
    if (!h) continue;
    const id = context.appCatalogKey(h.name);
    context.appLatestVersions.set(id,h);
    context.appCompatibleVersions.set(id,h);
}
function mismatch(h) {
    return context.appHasFirmwareMismatch({dataset: {appName:h.name, appVersion:h.version}});
}
const old = 'release/K10Pro-Spectrum-1.1-gogu.1/Spectrum.app';
const file = process.argv[3] || 'App/apps/spectrum/Spectrum.app';
const h = parse(file);
assert.equal(mismatch(parse(old)), true);
assert.equal(mismatch(h), false);
assert.equal(context.appCompatibleVersions.has(context.appCatalogKey(h.name)), false);
assert.ok(h.name.length <= 11);
assert.equal((h.flags >> 8) & 15,5);
const previous = fs.readFileSync(old), current = fs.readFileSync(file);
assert.deepEqual(current.subarray(0,20),previous.subarray(0,20));
assert.deepEqual(current.subarray(52),previous.subarray(52));
console.log('PASS Fusion 8.0.0 catalog, old mismatch reproduced, new mismatch absent, unchanged API, payload and F+5',h);
