'use strict';
const { test } = require('node:test');
const assert = require('node:assert/strict');
const { eligible } = require('./native_plex_profile.cjs');
const app = { unifiedAppName: '42', url: 'https://app.plex.tv/tv-vidaa', openMode: '98', packaged: 0, configUrlDownload: 0 };
const catalogue = value => ({ columns: [{ tiles: [{ appInfo: value }] }] });
test('the verified ordinary Plex web profile is eligible, not an ownership grant', () => {
  assert.equal(eligible(catalogue(app), [], [{ AppId: '16' }]), true);
});
test('package, configuration-download, origin and store changes deny', () => {
  for (const change of [{ packaged: 1 }, { packaged: '0' }, { packaged: undefined },
    { configUrlDownload: 1 }, { configUrlDownload: '0' }, { configUrlDownload: undefined },
    { url: 'https://example.com/' }, { openMode: '99' }, { unifiedAppName: '43' }]) {
    assert.equal(eligible(catalogue({ ...app, ...change }), [], []), false);
  }
});
test('Plex config-index entries or installed packages deny the preset-only profile', () => {
  assert.equal(eligible(catalogue(app), [{ appId: '42', isDownload: false }], []), false);
  assert.equal(eligible(catalogue(app), [], [{ AppId: '42' }]), false);
  assert.equal(eligible(catalogue(app), [null], []), false);
  assert.equal(eligible(catalogue(app), [], [null]), false);
});
test('ambiguous and malformed catalogues deny', () => {
  const duplicate = { columns: [{ tiles: [{ appInfo: app }, { appInfo: app }] }] };
  for (const value of [null, {}, { columns: [] }, duplicate]) assert.equal(eligible(value, [], []), false);
  assert.equal(eligible(catalogue(app), {}, []), false);
  assert.equal(eligible(catalogue(app), [], null), false);
});
