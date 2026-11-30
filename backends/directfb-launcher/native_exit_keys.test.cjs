'use strict';
const { test } = require('node:test');
const assert = require('node:assert/strict');
const { NativeService } = require('./native_service.cjs');
const messages = require('./native_app_message.cjs');
const hex = value => Buffer.from(typeof value === 'string' ? value : JSON.stringify(value)).toString('hex');
const key = type => ({ callback: 'key', a: hex(String(type)), b: hex('61538'), c: hex('174,62976,761') });
const current = { sessionId: '100', sourceName: 'browser' }, started = { appId: '42', appStatus: 'started' };
function ready() {
  const lines = []; let now = 100;
  const b = new NativeService(line => lines.push(line), { qualify: () => true, allowExit: true, now: () => now,
    messages: { ...messages, adsRequest: r => r.request ? { sessionId: 'q' } : null, adsReply: () => '{}', readAdsCache: () => [] } });
  const phase = (action, detail) => b.handle({ stage: 'session', generation: 1, action, detail });
  const snapshot = (revision = 2, c = current, s = started) => b.handle({ stage: 'native-model-snapshot', generation: 1,
    revision, policy: true, profileProvided: true, idleAppsStopped: true, currentHex: hex(c), statusHex: hex(s) });
  phase('prepare', '42'); snapshot(0, { sessionId: '0', sourceName: 'dmp' }, { appId: '42', appStatus: 'stopped' });
  phase('state'); snapshot(0, { sessionId: '0', sourceName: 'dmp' }, { appId: '42', appStatus: 'stopped' });
  phase('launch', '42'); b.handle({ stage: 'native-model-submitted', generation: 1, request: 1 });
  b.handle({ stage: 'native-model-event', kind: 0, revision: 1, valueHex: hex(current) });
  b.handle({ stage: 'native-model-event', kind: 1, revision: 2, valueHex: hex(started) });
  phase('state'); snapshot(); phase('wait-return', '42'); now = 101;
  return { b, lines, snapshot, phase };
}
function submit(f) {
  f.b.appEvent(key(1)); f.b.appEvent(key(2)); f.snapshot();
  f.b.appEvent({ callback: 'exit-profile', a: hex({ type: 'lastsource', sourceType: 'launcher', name: 'launcher', id: '206' }), b: hex('HDMI3'), c: hex('1') });
  assert.equal(f.lines.at(-1), 'model-exit 1 101\n');
  f.b.handle({ stage: 'native-exit-submitted', generation: 1, request: 2 });
}
test('only the observed Exit envelope qualifies; no guessed raw codes', () => {
  assert.equal(messages.exitKey(key(1)), 1); assert.equal(messages.exitKey(key(2)), 2);
  for (const row of [{ ...key(1), b: hex('0') }, { ...key(1), c: hex('174,62976,0') }, key(3), { callback: 'focus' }]) assert.equal(messages.exitKey(row), 0);
});
test('captured physical Home uses the qualified return path and cannot mix with Exit edges', () => {
  const home = type => ({ callback:'key',a:hex(String(type)),b:hex('61445'),c:hex('102,63051,761') });
  assert.equal(messages.homeKey(home(1)),1);assert.equal(messages.homeKey(home(2)),2);
  assert.equal(messages.homeKey({...home(1),c:hex('102,63051,0')}),0);
  const f=ready(),before=f.lines.length;
  f.b.appEvent(home(1));f.b.appEvent(key(2));assert.equal(f.lines.length,before);
  f.b.appEvent(home(2));assert.equal(f.lines.at(-1),'model-exit-snapshot 1\n');
  f.b.appEvent(home(1));f.b.appEvent(home(2));assert.equal(f.lines.filter(x=>x==='model-exit-snapshot 1\n').length,1);
  const disabled=ready();disabled.b.allowExit=false;disabled.b.appEvent(home(1));disabled.b.appEvent(home(2));assert.equal(disabled.b.exitRequested,false);
  const {Controller}=require('./fmtv/controller.cjs');const ui=new Controller();ui.tab=2;ui.open('settings');ui.key('home');
  assert.equal(ui.zone,'shelf');assert.equal(ui.tab,0);assert.equal(ui.notice,'');
  ui.key('home',false);ui.key('home');assert.equal(ui.notice,'');
});
test('Exit waits for release, suppresses duplicates, and needs opt-in', () => {
  const f = ready(), before = f.lines.length;
  f.b.appEvent(key(2)); f.b.appEvent(key(1)); f.b.appEvent(key(1)); assert.equal(f.lines.length, before);
  f.b.appEvent(key(2)); assert.equal(f.lines.at(-1), 'model-exit-snapshot 1\n');
  f.b.appEvent(key(2)); f.b.appEvent(key(1)); f.b.appEvent(key(2));
  assert.equal(f.lines.filter(x => x === 'model-exit-snapshot 1\n').length, 1);
  const disabled = ready(); disabled.b.allowExit = false;
  disabled.b.appEvent(key(1)); disabled.b.appEvent(key(2)); assert.equal(disabled.b.exitRequested, false);
});
test('Exit queues behind an in-flight app reply, never overlaps native commands', () => {
  const f = ready(); f.b.appEvent({ request: true });
  f.b.appEvent(key(1)); f.b.appEvent(key(2)); assert.equal(f.lines.at(-1), 'model-app-snapshot 1\n');
  f.snapshot(); assert.equal(f.lines.at(-1), 'model-app-reply 1 1 7b7d\n');
  f.b.handle({ stage: 'native-app-replied', generation: 1, sequence: 1, result: 0 });
  assert.equal(f.lines.at(-1), 'model-exit-snapshot 1\n');
});
for (const fault of ['error', 'foreign-source', 'stale-snapshot']) test(`exit fails closed for ${fault}`, () => {
  const f = ready(); submit(f);
  if (fault === 'error') f.b.handle({ stage: 'native-model-event', kind: 3, revision: 3, request: 2, code: -1 });
  if (fault === 'foreign-source') f.b.handle({ stage: 'native-model-event', kind: 0, revision: 3, valueHex: hex({ sessionId: '999', sourceName: 'browser' }) });
  if (fault === 'stale-snapshot') f.snapshot(1);
  assert.equal(f.lines.at(-1), 'cancel\n');
  assert.equal(f.lines.some(x => x.startsWith('model-return ')), false);
});
test('matching model stop and result without the addressed stopped route cannot return', () => {
  const f = ready(); submit(f);
  f.b.handle({ stage: 'native-model-event', kind: 1, revision: 3, valueHex: hex({ appId: '42', appStatus: 'stopped' }) });
  f.b.handle({ stage: 'native-model-event', kind: 0, revision: 4, valueHex: hex({ sessionId: '101', sourceName: 'None' }) });
  f.b.handle({ stage: 'native-model-event', kind: 2, revision: 5, request: 2, code: 0 });
  assert.equal(f.lines.at(-1), 'model-exit 1 101\n');
});
