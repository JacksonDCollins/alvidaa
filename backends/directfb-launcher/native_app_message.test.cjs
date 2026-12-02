'use strict';
const { test } = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');
const { adsRequest, adsReply, exitProfile, stoppedRoute } = require('./native_app_message.cjs');
const hex = x => Buffer.from(x).toString('hex');
const request = () => ({ AppId: '42', MsgType: 'ads', action: 'getAdsParameters',
  msgCtx: { args: { appId: 'publisher-id', vidaaAppKey: 'plex-key' }, funcAds: 'getAdsParameters' },
  pingType: 3, sessionId: 'request-1', type: 'APPMessage' });
const route = value => ({ callback: 'event', a: hex('browser'), b: hex('launcher'), c: hex(JSON.stringify(value)) });
test('an app-initiated exitByUser AppStatus is not the launcher-exit stop callback or an ads request', () => {
  // Self-exit return rests on the model state (native_service.cjs); this message is only logged as unanswered.
  const web = { type: 'AppStatus', source: 'browser', status: 'stopped', subAppId: '42', parentId: '206', exitway: 'exitByUser' };
  assert.equal(stoppedRoute(route(web), '42'), false);
  assert.equal(stoppedRoute(route({ ...web, exitway: 'exitByApm' }), '42'), true);
  assert.equal(adsRequest(route(web)), null);
});
test('exit qualification permits the launcher or the matching physical profile for any P1015 input', () => {
  const value = { callback: 'exit-profile', a: hex(JSON.stringify({ type: 'lastsource', sourceType: 'launcher', id: '206', name: 'launcher' })), b: hex('HDMI3'), c: hex('1') };
  assert.deepEqual(exitProfile(value), { generation: 1, input: 'HDMI3' });
  for (const input of ['TV', 'AVS', 'HDMI1', 'HDMI2']) assert.deepEqual(exitProfile({ ...value, b: hex(input) }), { generation: 1, input });
  for (const input of ['HDMI4', 'dmp', 'None', '']) assert.equal(exitProfile({ ...value, b: hex(input) }), null);
  assert.equal(exitProfile({ ...value, c: hex('0') }), null);
  assert.equal(exitProfile({ ...value, a: hex('{}') }), null);
  const physical = { type: 'lastsource', sourceType: 'physical', id: 'HDMI3', name: 'HDMI3' };
  assert.deepEqual(exitProfile({ ...value, a: hex(JSON.stringify(physical)) }), { generation: 1, input: 'HDMI3' });
  assert.deepEqual(exitProfile({ ...value, a: hex(JSON.stringify({ ...physical, id: 'HDMI1' })), b: hex('HDMI1') }), { generation: 1, input: 'HDMI1' });
  assert.equal(exitProfile({ ...value, a: hex(JSON.stringify({ ...physical, id: 'HDMI2' })) }), null);
  assert.equal(exitProfile({ ...value, a: hex(JSON.stringify({ ...physical, name: 3 })) }), null);
});
test('reply preserves correlation and filters the actual cache without generating identifiers', () => {
  const input = request(), parsed = adsRequest(route(input));
  const records = [{ id: 'different', app: 'omit' }, { id: 'plex-key', app: 'existing', name: 'Plex' }];
  const reply = JSON.parse(adsReply(parsed, records));
  assert.deepEqual(reply, { ...input, pingType: 4, DestAppID: '42', cbkData: { resultCode: 0, errorCode: '', data: [records[1]] } });
  assert.equal(parsed.pingType, 3);
  assert.deepEqual(JSON.parse(adsReply(parsed, [])).cbkData.data, []);
});
test('only the permitted browser-to-launcher Plex request is recognized', () => {
  for (const patch of [{ AppId: '43' }, { pingType: 4 }, { MsgType: 'account' }, { action: 'setAdsParameters' }]) assert.equal(adsRequest(route({ ...request(), ...patch })), null);
  assert.equal(adsRequest({ ...route(request()), a: hex('foreign') }), null);
  assert.equal(adsRequest({ ...route(request()), b: hex('browser') }), null);
  assert.equal(adsRequest({ ...route(request()), c: hex('{bad') }), null);
  assert.throws(() => adsRequest({ ...route(request()), c: 'zz' }));
  assert.throws(() => adsRequest({ ...route(request()), c: 'ff' }));
  assert.throws(() => adsRequest(route({ ...request(), sessionId: '' })));
});
test('request and response sizes are bounded and malformed records fail closed', () => {
  assert.throws(() => adsRequest(route({ ...request(), extra: 'x'.repeat(4096) })));
  assert.throws(() => adsReply(request(), [null]));
  assert.throws(() => adsReply(request(), [{ id: 'plex-key', app: 'x'.repeat(4096) }]));
});
test('cache read is no-follow, read-only, metadata checked, and always closed', () => {
  const source = fs.readFileSync(__dirname + '/native_app_message.cjs', 'utf8');
  for (const changed of [false, true]) {
    let closed = false, calls = 0;
    const stat = { isFile: () => true, uid: 311, gid: 311, mode: 0o640, size: 2, mtimeMs: 1, ctimeMs: 1, dev: 1, ino: 2 };
    const fake = { constants: fs.constants,
      openSync(path, flags) { assert.equal(path, '/APPS/hisenseUI_applications/UI/vidaaAdsClientID'); assert.equal(flags, fs.constants.O_RDONLY | fs.constants.O_NOFOLLOW); return 9; },
      fstatSync() { ++calls; return { ...stat, mtimeMs: changed && calls > 1 ? 2 : 1 }; },
      lstatSync: () => stat, readFileSync: () => Buffer.from('[]'), closeSync(fd) { assert.equal(fd, 9); closed = true; } };
    const sandboxModule = { exports: {} };
    vm.runInNewContext(source, { module: sandboxModule, Buffer, require: name => name === 'node:fs' ? fake : require(name) });
    if (changed) assert.throws(() => sandboxModule.exports.readAdsCache());
    else assert.equal(sandboxModule.exports.readAdsCache().length, 0);
    assert.equal(closed, true);
  }
});
