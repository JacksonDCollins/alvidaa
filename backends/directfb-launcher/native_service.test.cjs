'use strict';
const { test } = require('node:test');
const assert = require('node:assert/strict');
const { NativeService, decode } = require('./native_service.cjs');
const hex = value => Buffer.from(typeof value === 'string' ? value : JSON.stringify(value)).toString('hex');
const current = { sessionId: '100', sourceName: 'browser' };
const status = { appId: '42', appStatus: 'started' };
const idle = { sessionId: '90_NotUpdateLastSource', sourceName: 'dmp' };
const stopped = { appId: '42', appStatus: 'stopped' };
function fixture(qualify = () => true) {
  const lines = []; const service = new NativeService(line => lines.push(line), { qualify, now: () => 100 });
  const event = (action, detail = '') => service.handle({ stage: 'session', action, generation: 1, detail });
  const snapshot = (revision = 0, policy = true, c = service.submitted ? current : idle, s = service.submitted ? status : stopped) => service.handle({ stage: 'native-model-snapshot', generation: 1, revision, policy, profileProvided: true, idleAppsStopped: true, currentHex: hex(c), statusHex: hex(s) });
  return { lines, service, event, snapshot };
}
function launched() {
  const f = fixture(); f.event('prepare', '42'); f.snapshot(3); f.event('state'); f.snapshot(3);
  f.event('launch', '42'); f.service.handle({ stage: 'native-model-submitted', generation: 1, request: 7 }); return f;
}
test('explicit exit needs opt-in, current ownership, policy and joined private profile; submission is not return', () => {
  const f = launched();
  f.service.messages = { exitProfile: () => ({ generation: 1, input: 'HDMI3' }) };
  f.service.handle({ stage: 'native-model-event', kind: 0, revision: 4, valueHex: hex(current) });
  f.service.handle({ stage: 'native-model-event', kind: 1, revision: 5, valueHex: hex(status) });
  f.event('state'); f.snapshot(5); f.event('wait-return', '42');
  assert.equal(f.service.requestExit(), false);
  f.service.allowExit = true; f.service.now = () => 101;
  assert.equal(f.service.requestExit(), true); assert.equal(f.service.requestExit(), false);
  assert.equal(f.lines.at(-1), 'model-exit-snapshot 1\n');
  f.snapshot(5, true); assert.equal(f.lines.at(-1), 'model-exit-snapshot 1\n');
  f.service.appEvent({ callback: 'exit-profile' }); assert.equal(f.lines.at(-1), 'model-exit 1 101\n');
  f.service.handle({ stage: 'native-exit-submitted', generation: 1, request: 8 });
  assert.equal(f.service.exitRequest, 8); assert.equal(f.service.requestExit(), false);
  assert.equal(f.lines.some(line => line.startsWith('return ')), false);
  f.service.messages.stoppedRoute = () => true;
  f.service.appEvent({ callback: 'event' });
  f.service.handle({ stage: 'native-model-event', kind: 1, revision: 6, valueHex: hex(stopped) });
  const returned = { sessionId: '101', sourceName: 'None' };
  f.service.handle({ stage: 'native-model-event', kind: 0, revision: 7, valueHex: hex(returned) });
  assert.equal(f.lines.at(-1), 'model-exit 1 101\n');
  f.service.handle({ stage: 'native-model-event', kind: 2, revision: 8, request: 8, code: 0, valueHex: '' });
  assert.equal(f.lines.at(-1), 'model-return-snapshot 1\n');
  f.snapshot(8, false, returned, stopped);
  assert.equal(f.lines.at(-1), 'model-return 1 8\n');
});
test('exit cannot be requested before native activation', () => {
  const f = launched(); f.service.allowExit = true; assert.equal(f.service.requestExit(), false);
});
test('app replies wait for native ownership and a fresh matching snapshot, and never replay', () => {
  const f = launched(); let reads = 0;
  f.service.messages = { adsRequest: r => r, adsReply: () => '{}', readAdsCache: () => { ++reads; return []; } };
  f.service.appEvent({ sessionId: 'request-1' });
  assert.equal(reads, 0);
  f.service.handle({ stage: 'native-model-event', kind: 0, revision: 4, valueHex: hex(current) });
  f.service.handle({ stage: 'native-model-event', kind: 1, revision: 5, valueHex: hex(status) });
  f.event('state'); f.snapshot(5); f.event('wait-return', '42');
  assert.equal(f.lines.at(-1), 'model-app-snapshot 1\n');
  f.snapshot(5, false);
  assert.equal(f.lines.at(-1), 'model-app-reply 1 1 7b7d\n'); assert.equal(reads, 1);
  f.service.handle({ stage: 'native-app-replied', generation: 1, sequence: 1, result: 0 });
  const count = f.lines.length; f.service.appEvent({ sessionId: 'request-1' }); assert.equal(f.lines.length, count);
  f.service.appEvent({ sessionId: 'request-2' }); f.snapshot(5, false, { ...current, sessionId: 'foreign' });
  assert.equal(f.lines.at(-1), 'cancel\n'); assert.equal(reads, 1);
});
test('app reply fails closed when native ownership acknowledgement is missing', () => {
  const f = launched(); f.event('wait-return', '42'); assert.equal(f.lines.at(-1), 'cancel\n');
});
test('default profile denies even when basic native policy permits', () => {
  const lines = []; const service = new NativeService(line => lines.push(line));
  service.handle({ stage: 'session', action: 'prepare', generation: 1, detail: '42' });
  service.handle({ stage: 'native-model-snapshot', generation: 1, revision: 0, policy: true, profileProvided: true, currentHex: hex(idle), statusHex: hex(stopped) });
  assert.equal(lines.at(-1), 'admit 1 0\n');
});
test('missing vendor configuration denies despite caller qualification', () => {
  const f = fixture(); f.event('prepare', '42');
  f.service.handle({ stage: 'native-model-snapshot', generation: 1, revision: 0, policy: true,
    profileProvided: false, currentHex: hex(idle), statusHex: hex(stopped) });
  assert.equal(f.lines.at(-1), 'admit 1 0\n');
});
test('policy denial cannot be overridden by profile qualification', () => {
  const f = fixture(); f.event('prepare', '42'); f.snapshot(0, false); assert.equal(f.lines.at(-1), 'admit 1 0\n');
});
test('own registration requires independent ownership qualification and a stable baseline', () => {
  const registered = { appId: 'launcher', appStatus: 'registered' };
  const f = fixture(); f.event('prepare', '42'); f.snapshot(0, true, idle, registered);
  assert.equal(f.lines.at(-1), 'admit 1 1\n');
  // Stock bar: whatever the current source, idle apps must be stopped.
  for (const sourceName of ['None', 'HDMI1']) {
    const h = fixture(); h.event('prepare', '42'); h.snapshot(0, true, { ...idle, sourceName }, registered);
    assert.equal(h.lines.at(-1), 'admit 1 1\n');
  }
  const busy = fixture(); busy.event('prepare', '42');
  busy.service.handle({ stage: 'native-model-snapshot', generation: 1, revision: 0, policy: true, profileProvided: true,
    idleAppsStopped: false, currentHex: hex(idle), statusHex: hex(registered) });
  assert.equal(busy.lines.at(-1), 'admit 1 0\n');
  f.event('state'); f.snapshot(0, false, idle, registered);
  assert.equal(f.lines.at(-1), 'state 1 none 0 1\n');
  const g = fixture(() => false); g.event('prepare', '42'); g.snapshot(0, true, idle, registered);
  assert.equal(g.lines.at(-1), 'admit 1 0\n');
});
test('a running app is not an idle baseline; any stopped app is', () => {
  // Stock bar (F008): after an input was shown the TV reports another app, stopped.
  for (const [c, s, admit] of [[current, status, 0], [idle, { appId: 'foreign', appStatus: 'started' }, 0],
    [idle, { appId: 'StreamingService', appStatus: 'stopped' }, 1]]) {
    const f = fixture(); f.event('prepare', '42'); f.snapshot(0, true, c, s);
    assert.equal(f.lines.at(-1), `admit 1 ${admit}\n`);
  }
});
test('source or revision changes during local release cancel before launch', () => {
  for (const [revision, c, s] of [[1, idle, stopped], [0, { ...idle, sessionId: '91' }, stopped], [0, current, status]]) {
    const f = fixture(); f.event('prepare', '42'); f.snapshot(); f.event('state'); f.snapshot(revision, true, c, s);
    assert.equal(f.lines.at(-1), 'cancel\n');
    assert.ok(!f.lines.some(line => line.startsWith('model-launch')));
  }
});
test('submission is not activation, and pre-baseline callbacks are insufficient', () => {
  const f = launched(); assert.equal(f.lines.at(-1), 'launch 1 1\n');
  for (const [kind, value] of [[0, current], [1, status]]) f.service.handle({ stage: 'native-model-event', kind, revision: kind + 1, valueHex: hex(value) });
  f.event('state'); f.snapshot(3); assert.equal(f.lines.at(-1), 'state 1 none 3 1\n');
});
test('activation requires both newer callbacks and the matching request timestamp', () => {
  const f = launched();
  f.service.handle({ stage: 'native-model-event', kind: 0, revision: 4, valueHex: hex(current) });
  f.service.handle({ stage: 'native-model-event', kind: 1, revision: 5, valueHex: hex(status) });
  f.event('state'); f.snapshot(5, true, { ...current, sessionId: '99' }); assert.equal(f.lines.at(-1), 'state 1 none 5 1\n');
  f.event('state'); f.snapshot(5); assert.equal(f.lines.at(-1), 'state 1 42 5 1\n');
});
test('paused, stopped and Home-like sources do not manufacture return intents', () => {
  const f = launched();
  for (const [i, appStatus] of ['paused', 'stopped'].entries()) f.service.handle({ stage: 'native-model-event', kind: 1, revision: i + 4, valueHex: hex({ appId: '42', appStatus }) });
  f.service.handle({ stage: 'native-model-event', kind: 0, revision: 6, valueHex: hex({ sessionId: '101', sourceName: 'launcher' }) });
  assert.ok(!f.lines.some(line => line.startsWith('return ')));
});
test('correlated action errors cancel; unrelated request errors are not ownership evidence', () => {
  const f = launched();
  f.service.handle({ stage: 'native-model-event', kind: 3, revision: 4, request: 8, code: -1 }); assert.equal(f.service.failed, false);
  f.service.handle({ stage: 'native-model-event', kind: 3, revision: 5, request: 7, code: -1 }); assert.equal(f.lines.at(-1), 'cancel\n');
});
test('duplicate submission and replayed notifications cancel without retry', () => {
  const f = launched(); f.event('launch', '42'); assert.equal(f.lines.at(-1), 'cancel\n');
  assert.equal(f.lines.filter(line => line.startsWith('model-launch')).length, 1);
  const g = launched(); const row = { stage: 'native-model-event', kind: 0, revision: 4, valueHex: hex(current) };
  g.service.handle(row); g.service.handle(row); assert.equal(g.lines.at(-1), 'cancel\n');
});
test('denied admission cannot be followed by a launch request', () => {
  const f = fixture(() => false); f.event('prepare', '42'); f.snapshot(); f.event('launch', '42');
  assert.equal(f.lines.at(-1), 'cancel\n'); assert.ok(!f.lines.some(line => line.startsWith('model-launch')));
});
test('a refused admission is retried only from the next launcher generation', () => {
  const f = fixture(() => false); f.event('prepare', '42'); f.snapshot(); assert.equal(f.lines.at(-1), 'admit 1 0\n');
  f.service.qualify = () => true;
  f.service.handle({ stage: 'session', action: 'prepare', generation: 1, detail: '42' }); assert.equal(f.lines.at(-1), 'cancel\n');
  const g = fixture(() => false); g.event('prepare', '42'); g.snapshot(); g.service.qualify = () => true;
  g.service.handle({ stage: 'session', action: 'phase', generation: 2, detail: 'launcher' });
  g.service.handle({ stage: 'session', action: 'prepare', generation: 2, detail: '42' });
  assert.equal(g.lines.at(-1), 'model-snapshot 2\n');
  g.service.handle({ stage: 'native-model-snapshot', generation: 2, revision: 0, policy: true, profileProvided: true, idleAppsStopped: true,
    currentHex: hex(idle), statusHex: hex(stopped) });
  assert.equal(g.lines.at(-1), 'admit 2 1\n');
});
test('a broken command pipe fails closed without throwing or retrying', () => {
  const service = new NativeService(() => { throw new Error('closed'); });
  assert.equal(service.handle({ stage: 'session', action: 'prepare', generation: 1, detail: '42' }), false);
  assert.equal(service.failed, true);
});
test('strict model decoding rejects duplicate fields, escapes, invalid UTF8 and schemas', () => {
  for (const value of ['{"appId":"foreign","appId":"42","appStatus":"started"}', '{"appId":"\\u0034\\u0032","appStatus":"started"}', '{}', 'null', '{']) {
    assert.throws(() => decode(hex(value), ['appId', 'appStatus']));
  }
  assert.throws(() => decode('ff', ['appId', 'appStatus']));
  assert.deepEqual(decode(hex(' { "appId" : "42", "appStatus" : "started" }\n'), ['appId', 'appStatus']), status);
  // Before anything is sent an unknown schema is a refusal; afterwards it cancels.
  const f = fixture(); f.event('prepare', '42'); f.snapshot(0, true, null); assert.equal(f.lines.at(-1), 'admit 1 0\n');
  const g = fixture(); g.event('prepare', '42'); g.snapshot(); g.event('state'); g.snapshot(0, true, null); assert.equal(g.lines.at(-1), 'cancel\n');
});
test('refusal receipts are diagnostic and never fail a profile session', () => {
  const service = new NativeService(() => {}, { now: () => 100 });
  service.profile = {}; service.route = 'profile-route'; service.generation = 1; // Stand-in for a trusted profile.
  assert.equal(service.receive({ stage: 'native-model-refused', op: 'launch', reason: 'idle-apps', generation: 1 }), true);
  assert.equal(service.receive({ stage: 'native-model-command-refused', command: 'model-launch', reason: 'service-false' }), true);
  assert.equal(service.failed, false);
  service.receive({ stage: 'native-model-submitted', generation: 1, request: 1 });
  assert.equal(service.failed, true); // Other native rows still need route and generation.
});
