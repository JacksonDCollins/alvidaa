'use strict';
const { test } = require('node:test');
const assert = require('node:assert/strict');
const { createAppProfile, ENGINES } = require('./native_app_profile.cjs');
const { createBrowserMessages } = require('./native_app_message.cjs');
const { NativeService } = require('./native_service.cjs');
const hex = value => Buffer.from(typeof value === 'string' ? value : JSON.stringify(value)).toString('hex');
// Synthetic host-only identity: neither a catalogue entry nor a qualified TV app.
const APP = '900001', ROUTE = `app:${APP}`, SHA = 'a'.repeat(64);
function options(extra = {}) {
  return { appId: APP, url: 'https://example.invalid/app', storeType: 98, profileSha256: SHA,
    verify: () => true, ownedReturnContract: 'source-switch-owned-v1',
    messages: createBrowserMessages({ appId: APP, allowAds: true, readCache: () => [],
      readExitProfile: r => ({ generation: r.generation, input: 'host-fixture-only' }) }), ...extra };
}
function fixture(extra = {}, transport = null) {
  const lines = []; let clock = 100;
  const profile = createAppProfile(options(extra));
  const service = new NativeService(l => lines.push(l), { profile, qualify: () => true, allowExit: true, now: () => clock++, transport });
  const current = { sessionId: '100', sourceName: 'browser' };
  const status = { appId: APP, appStatus: 'started' };
  const stopped = { appId: APP, appStatus: 'stopped' };
  const row = value => service.handle({ route: ROUTE, generation: 1, ...value });
  const event = (action, detail = ROUTE) => row({ stage: 'session', action, detail });
  const snapshot = (revision, c = service.submitted ? current : { sessionId: 'idle', sourceName: 'dmp' },
    s = service.submitted ? status : stopped, extraRow = {}) => row({ stage: 'native-model-snapshot', revision,
      policy: true, profileProvided: true, idleAppsStopped: true, currentHex: hex(c), statusHex: hex(s),
      appPolicy: { route: ROUTE, generation: 1, revision, profileSha256: SHA,
        ownership: true, profile: true, privacy: true, consent: true, resources: true }, ...extraRow });
  const model = (kind, revision, value) => row({ stage: 'native-model-event', kind, revision, valueHex: hex(value) });
  const app = value => service.appEvent({ route: ROUTE, generation: 1, ...value });
  const launch = () => {
    event('prepare'); snapshot(2); event('state'); snapshot(2); event('launch');
    row({ stage: 'native-model-submitted', request: 7 });
    row({ stage: 'native-model-event', kind: 2, revision: 3, request: 7, code: 0 });
    model(0, 4, current); model(1, 5, status); event('state'); snapshot(5); event('wait-return');
  };
  const stoppedEvent = { callback: 'event', a: hex('browser'), b: hex('launcher'), c: hex({ type: 'AppStatus',
    source: 'browser', status: 'stopped', subAppId: APP, parentId: '206', exitway: 'exitByApm' }) };
  const exit = () => {
    assert.equal(service.requestExit(), true); snapshot(5);
    app({ callback: 'exit-profile' }); row({ stage: 'native-exit-submitted', request: 8 });
  };
  return { service, lines, profile, row, event, snapshot, model, app, launch, exit, stoppedEvent, current, status, stopped };
}
test('explicit immutable trusted capability, never catalogue metadata or special native/UI IDs', () => {
  assert.equal(ENGINES[99].resolution, '1080P');
  for (const appId of ['42', '3', '1', '2', '206', '44', '16', 'source:HDMI1'])
    assert.throws(() => createAppProfile(options({ appId })));
  for (const extra of [{ verify: null }, { ownedReturnContract: null }, { storeType: 200 },
    { url: 'file:///Launcher' }, { profileSha256: '' }, { messages: {} }])
    assert.throws(() => createAppProfile(options(extra)));
  const profile = createAppProfile(options());
  assert.throws(() => { profile.url = 'https://other.invalid'; });
  assert.throws(() => { profile.messages.reply = () => '{}'; });
  assert.throws(() => new NativeService(() => {}, { profile: { ...profile } }));
});
test('profile launch uses isolated commands and runtime ID while session observes explicit route', () => {
  const f = fixture(); f.launch();
  assert.equal(f.service.native, true);
  assert.ok(f.lines.includes(`model-profile-launch 1 ${ROUTE} 100\n`));
  assert.ok(f.lines.includes(`state 1 ${ROUTE} 5 1\n`));
  assert.equal(f.lines.some(l => /^model-(launch|exit|snapshot) /.test(l)), false);
});
test('default Plex broker still refuses generic routes and ignores source rows', () => {
  for (const detail of [ROUTE, APP, 'source:HDMI1']) {
    const lines = [], s = new NativeService(l => lines.push(l), { qualify: () => true });
    s.handle({ stage: 'session', action: 'prepare', generation: 1, detail });
    // Source switches are owned by the native source supervisor (finding 137).
    assert.deepEqual(lines, detail.startsWith('source:') ? [] : ['cancel\n']);
  }
});
for (const key of ['privacy', 'consent', 'resources', 'ownership', 'profile', 'profileSha256', 'route', 'revision', 'generation']) {
  test(`profile policy rejects absent or mismatched ${key}`, () => {
    const f = fixture(); f.event('prepare');
    const appPolicy = { route: ROUTE, generation: 1, revision: 3, profileSha256: SHA,
      ownership: true, profile: true, privacy: true, consent: true, resources: true };
    delete appPolicy[key]; f.snapshot(3, undefined, undefined, { appPolicy });
    assert.equal(f.lines.at(-1), 'cancel\n');
  });
}
test('static verification rechecked immediately before launch; mutation after admission cannot authorize', () => {
  let verified = true;
  const f = fixture({ verify: () => verified });
  f.event('prepare'); f.snapshot(3); f.event('state'); f.snapshot(3); verified = false; f.event('launch');
  assert.equal(f.lines.at(-1), 'cancel\n');
  assert.equal(f.lines.some(l => l.startsWith('model-profile-launch ')), false);
});
test('release baseline rejects revision or identity change', () => {
  for (const mode of ['revision', 'identity']) {
    const f = fixture(); f.event('prepare'); f.snapshot(3); f.event('state');
    f.snapshot(mode === 'revision' ? 4 : 3, mode === 'identity' ? { sessionId: 'foreign', sourceName: 'dmp' } : undefined);
    assert.equal(f.lines.at(-1), 'cancel\n');
  }
});
test('foreign/stale profile model receipts and app routes fail closed', () => {
  for (const patch of [{ route: 'app:42' }, { generation: 2 }]) {
    const f = fixture(); f.launch(); f.row({ stage: 'native-model-event', kind: 2, revision: 6, request: 7, code: 0, ...patch });
    assert.equal(f.lines.at(-1), 'cancel\n');
    const g = fixture(); g.launch(); g.app({ callback: 'key', ...patch });
    assert.equal(g.lines.at(-1), 'cancel\n');
  }
});
test('owned profile return needs stop route, correlated exit result, newer model notifications and fresh getters', () => {
  const f = fixture(); f.launch(); f.exit();
  assert.equal(f.lines.at(-1), `model-profile-exit 1 ${ROUTE} 101\n`);
  f.model(1, 6, f.stopped); f.model(0, 7, { sessionId: '101', sourceName: 'None' });
  f.row({ stage: 'native-model-event', kind: 2, revision: 8, request: 8, code: 0 });
  assert.equal(f.lines.some(l => l.startsWith('model-profile-return-snapshot')), false);
  f.app(f.stoppedEvent);
  assert.equal(f.lines.at(-1), `model-profile-return-snapshot 1 ${ROUTE}\n`);
  f.snapshot(8, { sessionId: '101', sourceName: 'None' }, f.stopped);
  assert.equal(f.lines.at(-1), `model-profile-return 1 ${ROUTE} 8\n`);
  assert.equal(f.lines.some(l => l.startsWith('return ')), false); // Adapter still owes OWNED receipt.
});
test('foreign stopped app cannot manufacture owned return', () => {
  const f = fixture(); f.launch(); f.exit();
  f.app({ ...f.stoppedEvent, c: hex({ type: 'AppStatus', source: 'browser', status: 'stopped', subAppId: '42', parentId: '206', exitway: 'exitByApm' }) });
  f.model(1, 6, f.stopped); f.model(0, 7, { sessionId: '101', sourceName: 'None' });
  f.row({ stage: 'native-model-event', kind: 2, revision: 8, request: 8, code: 0 });
  assert.equal(f.service.exitRouted, false);
  assert.equal(f.lines.some(l => l.startsWith('model-profile-return')), false);
});
test('profile messages reply only for owned app after matching fresh snapshot; replay is ignored', () => {
  const f = fixture(); f.launch();
  const request = { type: 'APPMessage', AppId: APP, MsgType: 'ads', action: 'getAdsParameters', pingType: 3,
    sessionId: 'ads-1', msgCtx: { funcAds: 'getAdsParameters', args: { vidaaAppKey: 'test' } } };
  const route = { callback: 'event', a: hex('browser'), b: hex('launcher'), c: hex(request) };
  f.app(route); assert.equal(f.lines.at(-1), `model-profile-app-snapshot 1 ${ROUTE}\n`);
  f.snapshot(5); assert.ok(f.lines.at(-1).startsWith(`model-profile-app-reply 1 ${ROUTE} 1 `));
  f.row({ stage: 'native-app-replied', sequence: 1, result: 0 });
  const count = f.lines.length; f.app(route); assert.equal(f.lines.length, count);
});
test('unqualified ads support refuses rather than sending an invented response', () => {
  const messages = createBrowserMessages({ appId: APP, readExitProfile: () => null });
  assert.throws(() => messages.request({ callback: 'event', a: hex('browser'), b: hex('launcher'), c: hex({
    type: 'APPMessage', AppId: APP, MsgType: 'ads', action: 'getAdsParameters', pingType: 3,
    sessionId: 'ads-1', msgCtx: { funcAds: 'getAdsParameters', args: { vidaaAppKey: 'test' } } }) }));
});
test('catalogue identity cannot redirect pinned profile or authorize downloads, packages or shadows', () => {
  const { profileMetadataMatches } = require('./native_app_profile.cjs');
  const profile = createAppProfile(options());
  const appInfo = { unifiedAppName: APP, url: profile.url, openMode: '98', packaged: 0, configUrlDownload: 0 };
  const catalog = app => ({ columns: [{ tiles: [{ id: 'different-cloud-tile', appInfo: app }] }] });
  const matches = (app, index = [], packages = [], absent = true) => profileMetadataMatches(profile, catalog(app), index, packages, absent);
  assert.equal(matches(appInfo), true);
  for (const patch of [{ unifiedAppName: 'different-cloud-tile' }, { url: 'https://other.invalid/' },
    { openMode: '99' }, { packaged: 1 }, { configUrlDownload: 1 }]) assert.equal(matches({ ...appInfo, ...patch }), false);
  assert.equal(matches(appInfo, [{ appId: APP }]), false);
  assert.equal(matches(appInfo, [], [{ AppId: APP }]), false);
  assert.equal(matches(appInfo, [], [], false), false);
  assert.equal(matches(appInfo, [null]), false);
  const duplicate = catalog(appInfo); duplicate.columns[0].tiles.push({ appInfo });
  assert.equal(profileMetadataMatches(profile, duplicate, [], [], true), false);
});
test('stale exit correlation or foreign final getter never produces owned return', () => {
  for (const mode of ['timestamp', 'result', 'getter']) {
    const f = fixture(); f.launch(); f.exit(); f.app(f.stoppedEvent);
    f.model(1, 6, f.stopped);
    f.model(0, 7, { sessionId: mode === 'timestamp' ? '100' : '101', sourceName: 'None' });
    f.row({ stage: 'native-model-event', kind: 2, revision: 8, request: mode === 'result' ? 7 : 8, code: 0 });
    if (mode === 'getter') f.snapshot(8, { sessionId: 'foreign', sourceName: 'None' }, f.stopped);
    assert.equal(f.lines.some(l => l.startsWith('model-profile-return ')), false);
  }
});
test('generic activation cannot advance without a matching successful action result', () => {
  for (const code of [null, 1]) {
    const f = fixture(); f.event('prepare'); f.snapshot(2); f.event('state'); f.snapshot(2); f.event('launch');
    f.row({ stage: 'native-model-submitted', request: 7 });
    if (code !== null) f.row({ stage: 'native-model-event', kind: 2, revision: 3, request: 7, code });
    f.model(0, 4, f.current); f.model(1, 5, f.status); f.event('state'); f.snapshot(5);
    assert.equal(f.service.activated, false);
    assert.equal(f.lines.some(l => l === `state 1 ${ROUTE} 5 1\n`), false);
  }
});
function returnedFixture(transport) {
  const f = fixture({}, transport); f.launch(); f.exit(); f.app(f.stoppedEvent);
  f.model(1, 6, f.stopped); f.model(0, 7, { sessionId: '101', sourceName: 'None' });
  f.row({ stage: 'native-model-event', kind: 2, revision: 8, request: 8, code: 0 });
  f.snapshot(8, { sessionId: '101', sourceName: 'None' }, f.stopped);
  f.row({ stage: 'session', action: 'phase', generation: 2, detail: 'launcher' });
  return f;
}
const ownedReceipt = { route: ROUTE, generation: 2, revision: 8, sequence: 1, phase: 'Drawing', focus: 'OWNED' };
function recipient(transport, plex = false) {
  const lines = [], appId = '900002';
  const profile = plex ? null : createAppProfile(options({ appId }));
  const service = new NativeService(l => lines.push(l), { transport, profile, qualify: () => true, now: () => 102 });
  return { service, lines, route: plex ? '42' : `app:${appId}` };
}
test('branded owned continuation transfers between fixed profiles or back to Plex, never via catalogue', () => {
  for (const plex of [false, true]) {
    const transport = Object.freeze({}), f = returnedFixture(transport), target = recipient(transport, plex);
    const token = f.service.exportContinuation(ownedReceipt);
    assert.equal(typeof token, 'object'); assert.equal(Object.isFrozen(token), true);
    assert.equal(target.service.importContinuation(token), true);
    target.service.handle({ stage: 'session', action: 'prepare', generation: 2, detail: target.route });
    const snapshot = { stage: 'native-model-snapshot', route: target.route, generation: 2, revision: 8,
      policy: true, profileProvided: true, idleAppsStopped: true, currentHex: hex({ sessionId: '101', sourceName: 'None' }), statusHex: hex(f.stopped),
      appPolicy: { route: target.route, generation: 2, revision: 8, profileSha256: SHA,
        privacy: true, consent: true, resources: true, ownership: true, profile: true } };
    target.service.handle(snapshot);
    assert.equal(target.lines.at(-1), 'admit 2 1\n');
    target.service.handle({ stage: 'session', action: 'state', generation: 2 }); target.service.handle(snapshot);
    target.service.handle({ stage: 'session', action: 'launch', generation: 2, detail: target.route });
    assert.equal(target.lines.at(-1), plex ? 'model-launch 2 102\n' : `model-profile-launch 2 ${target.route} 102\n`);
    assert.equal(recipient(transport).service.importContinuation(token), false); // consumed, not replayable
  }
});
test('continuation rejects foreign transport and invalidates a rejected capability', () => {
  const transport = Object.freeze({}), f = returnedFixture(transport);
  const token = f.service.exportContinuation(ownedReceipt);
  assert.equal(recipient(Object.freeze({})).service.importContinuation(token), false);
  assert.equal(recipient(transport).service.importContinuation(token), false);
  assert.equal(recipient(transport).service.importContinuation({}), false);
});
test('continuation export requires current owned Drawing and exact generation/revision', () => {
  for (const patch of [{ focus: 'VISIBLE' }, { phase: 'Native' }, { generation: 1 }, { revision: 7 },
    { sequence: 0 }, { route: 'app:foreign' }]) {
    const f = returnedFixture(Object.freeze({}));
    assert.equal(f.service.exportContinuation({ ...ownedReceipt, ...patch }), false);
  }
  const f = fixture({}, Object.freeze({})); f.launch();
  assert.equal(f.service.exportContinuation(ownedReceipt), false);
});
test('failure/cancel/foreign events invalidate outstanding owned continuations', () => {
  for (const mode of ['failure', 'cancel', 'foreign']) {
    const transport = Object.freeze({}), f = returnedFixture(transport);
    const token = f.service.exportContinuation(ownedReceipt);
    if (mode === 'failure') f.service.fail();
    else if (mode === 'cancel') f.row({ stage: 'session', action: 'stop' });
    else f.model(0, 9, { sourceName: 'browser', sessionId: 'foreign' });
    assert.equal(recipient(transport).service.importContinuation(token), false);
  }
});
test('imported continuation rejects stale generation, in-flight destination and post-transfer issuer failure', () => {
  for (const mode of ['stale', 'inflight', 'issuer']) {
    const transport = Object.freeze({}), f = returnedFixture(transport), target = recipient(transport);
    const token = f.service.exportContinuation(ownedReceipt);
    if (mode === 'inflight') target.service.handle({ stage: 'session', action: 'prepare', generation: 1, detail: target.route });
    const imported = target.service.importContinuation(token);
    if (mode === 'inflight') assert.equal(imported, false);
    else {
      assert.equal(imported, true);
      if (mode === 'issuer') f.service.fail();
      target.service.handle({ stage: 'session', action: 'prepare', generation: mode === 'stale' ? 1 : 2, detail: target.route });
      assert.equal(target.lines.at(-1), 'cancel\n');
    }
  }
});
