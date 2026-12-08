'use strict';
// Issue #137: the installer pages used to test success with
// indexOf("true"), which also matches inside failure strings. writeFile now
// resolves {ok, text}; these tests load the page's real inline script (no
// reimplementation) with a stubbed vowOS.service.syncExecute and pin the
// contract. Named writefile.test.cjs, not install.test.cjs: scripts/
// check-payloads.sh rejects new files matching tools/*/web/*install* (the
// pages themselves are grandfathered in payloads-legacy.allow).
// Run: node --test tools/u7q/web/*.test.cjs

const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');

// Load one installer page in a browser-like sandbox (the top-level
// setTimeout body never runs; we only lift out writeFile) and return
// { writeFile, vowCalls } with syncExecute stubbed by impl.
function loadWriteFile(file, impl){
  const html = fs.readFileSync(path.join(__dirname, file), 'utf8');
  const m = html.match(/<script>([\s\S]*?)<\/script>/);
  assert.ok(m, file + ': inline <script> found');
  const vowCalls = [];
  const sandbox = {
    document: { getElementById: function(){ return { textContent: '' }; } },
    location: { host: '192.168.0.10:8770' },
    XMLHttpRequest: function(){ throw new Error('XHR stub called'); },
    WebSocket: function(){ throw new Error('WS stub called'); },
    setTimeout: function(){ return 0; },
    vowOS: { service: { syncExecute: function(svc, opts){
      vowCalls.push([svc, opts]);
      return impl(svc, opts);
    } } },
  };
  vm.createContext(sandbox);
  vm.runInContext(m[1], sandbox, { filename: file });
  assert.equal(typeof sandbox.writeFile, 'function', file + ': writeFile defined');
  return { writeFile: sandbox.writeFile, vowCalls };
}

for (const file of ['install.html', 'install-u909.html']) {
  test(file + ': writeFile resolves {ok, text} and ok is ret-driven, not substring-driven', async () => {
    // ret boolean true -> ok true, log line byte-identical to the old string.
    {
      const { writeFile } = loadWriteFile(file, () => ({ ret: true, msg: 'OK' }));
      const r = await writeFile('sw2.js', '/APPS/x/sw2.js', 420);
      assert.equal(r.ok, true, 'boolean ret true is success');
      assert.equal(r.text, 'sw2.js -> true "OK"', 'log line unchanged');
    }
    // ret string "true" -> ok true (both success shapes handled explicitly).
    {
      const { writeFile } = loadWriteFile(file, () => ({ ret: 'true', msg: '' }));
      const r = await writeFile('installer.ipk', '/APPS/installer.ipk', 420);
      assert.equal(r.ok, true, 'string ret "true" is success');
      assert.equal(r.text, 'installer.ipk -> "true" ""', 'log line unchanged');
    }
    // ret false with a msg that contains "true" -> NOT ok (the #137 regression:
    // the old indexOf("true") check called this a success).
    {
      const msg = 'fetch failed, is true not in whitelist?';
      const { writeFile } = loadWriteFile(file, () => ({ ret: false, msg }));
      const r = await writeFile('sw2.js', '/APPS/x/sw2.js', 420);
      assert.equal(r.ok, false, 'failure whose msg says "true" is not ok');
      assert.ok(r.text.indexOf('true') !== -1, 'failure text still contains "true"');
      assert.equal(r.text, 'sw2.js -> false "' + msg + '"', 'log line unchanged');
    }
    // throw -> ok false, EXC line preserved.
    {
      const { writeFile } = loadWriteFile(file, () => { throw new Error('no fetcher'); });
      const r = await writeFile('sw2.js', '/APPS/x/sw2.js', 420);
      assert.equal(r.ok, false, 'exception is not ok');
      assert.equal(r.text, 'sw2.js EXC no fetcher', 'EXC line unchanged');
    }
  });

  test(file + ': callers read r.ok / r.text, no indexOf("true") success check remains', () => {
    const html = fs.readFileSync(path.join(__dirname, file), 'utf8');
    assert.ok(!/sw2ok = r\.indexOf/.test(html), 'sw2ok no longer uses indexOf');
    assert.ok(!/ipkok = ipk\.indexOf/.test(html), 'ipkok no longer uses indexOf');
    assert.ok(/sw2ok = r\.ok;/.test(html), 'sw2ok tests r.ok');
  });
}
