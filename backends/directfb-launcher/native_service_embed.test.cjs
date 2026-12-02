'use strict';
const { test } = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const source = name => fs.readFileSync(path.join(__dirname, name), 'utf8');
function load(name, dependencies = {}) {
  const module = { exports: {} };
  new Function('require', 'module', source(name))(key => {
    if (Object.hasOwn(dependencies, key)) return dependencies[key];
    throw Error('missing embedded dependency');
  }, module);
  return module.exports;
}
test('legacy standalone Plex broker needs no relative-module loader', () => {
  const { NativeService } = load('native_service.cjs');
  const lines = [];
  const service = new NativeService(line => lines.push(line));
  assert.equal(service.route, '42');
  assert.equal(service.handle({ stage: 'session', action: 'prepare', generation: 1, detail: '42' }), true);
  assert.equal(lines.length, 1);
  assert.throws(() => new NativeService(() => {}, { profile: {} }), /missing embedded dependency/);
});
test('embedded profile module preserves capability identity and rejects copies', () => {
  const profiles = load('native_app_profile.cjs');
  const { NativeService } = load('native_service.cjs', { './native_app_profile.cjs': profiles });
  const profile = profiles.createAppProfile({ appId: '900001', url: 'https://example.invalid/app',
    storeType: 98, profileSha256: 'a'.repeat(64), verify: () => true,
    ownedReturnContract: 'source-switch-owned-v1',
    messages: { request() {}, reply() {}, exitProfile() {}, stoppedRoute() {} } });
  assert.equal(new NativeService(() => {}, { profile }).route, 'app:900001');
  assert.throws(() => new NativeService(() => {}, { profile: { ...profile } }), /untrusted app profile/);
});
