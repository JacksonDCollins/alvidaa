'use strict';
// Native adapter around the unchanged MIT Free My TV localization code.
// Attribution: tools/launcher-host/third-party/free-my-tv/{README.md,LICENSE}.
const fs = require('node:fs');
const path = require('node:path');
const crypto = require('node:crypto');
const vm = require('node:vm');
const SOURCE = path.resolve(__dirname, '../../../tools/launcher-host/third-party/free-my-tv/upstream');
const PINS = Object.freeze({
  'i18n.js': '9e412abf9db5aaefc32a93fee530507fc02d9f9290147d7fae9146a2a2bb469a',
  'strings.js': '59c5c4e77150c6ebeaa68db35ff68a216f2c92c10c3d6d00c77d5c8cc396dda0'
});
function readPinned(directory, name) {
  const fd = fs.openSync(path.join(directory, name), fs.constants.O_RDONLY | fs.constants.O_NOFOLLOW);
  try {
    const stat = fs.fstatSync(fd);
    if (!stat.isFile() || stat.size <= 0 || stat.size > 128 * 1024) throw Error('invalid localization asset');
    const bytes = Buffer.alloc(stat.size + 1); let used = 0;
    while (used < bytes.length) {
      const n = fs.readSync(fd, bytes, used, bytes.length - used, used);
      if (!n) break;
      used += n;
    }
    if (used !== stat.size || crypto.createHash('sha256').update(bytes.subarray(0, used)).digest('hex') !== PINS[name]) throw Error('localization asset pin mismatch');
    return bytes.subarray(0, used).toString('utf8');
  } finally { fs.closeSync(fd); }
}
function createLocale({ language = 'auto', systemLanguage = 'en-US', directory = SOURCE, tables = null } = {}) {
  if (typeof language !== 'string' || language.length > 64 || typeof systemLanguage !== 'string' || systemLanguage.length > 64) throw Error('invalid language');
  // documentElement is only the upstream helper's locale metadata sink. There
  // is no DOM renderer, network API, require, process, storage or timer here.
  const context = vm.createContext({ window: {}, document: { documentElement: {} }, navigator: { language: systemLanguage } },
    { codeGeneration: { strings: false, wasm: false } });
  const native = tables ? require('./locale-native.cjs') : null;
  if(native)new vm.Script(native.prelude(tables)).runInContext(context,{timeout:200});
  for (const name of Object.keys(PINS)) {
    let source=readPinned(directory,name);if(native&&name==='strings.js')source=native.adaptStrings(source);
    new vm.Script(source,{filename:name}).runInContext(context,{timeout:200});
  }
  const api = context.I18N;
  api.set(language);
  return Object.freeze({
    set(value) { if (typeof value !== 'string' || value.length > 64) throw Error('invalid language'); api.set(value); },
    get language() { return api.lang; },
    get locale() { return api.locale(); },
    languages: () => Array.from(api.languages(), code => ({ code, name: api.languageName(code) })),
    text: key => api.tr(key),
    format: (key, values) => api.trf(key, values),
    plural: (key, count) => api.plural(key, count),
    date: (key, at) => api.formatDate(key, at)
  });
}
module.exports = { createLocale };
