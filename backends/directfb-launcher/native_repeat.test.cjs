'use strict';
const { test } = require('node:test');
const assert = require('node:assert/strict');
const { NativeService } = require('./native_service.cjs');
const hex = value => Buffer.from(JSON.stringify(value)).toString('hex');
test('50 owned cycles, with input round trips between them, retain model revision barriers and reject an old generation receipt', () => {
  const lines = []; let now = 100, revision = 0;
  const broker = new NativeService(line => lines.push(line), { qualify: () => true, now: () => now, allowExit: true,
    messages: { exitProfile: row => ({ generation: row.generation, input: 'HDMI3' }), stoppedRoute: () => true,
      adsRequest: row => row.sessionId ? row : null, adsReply: () => '{}', readAdsCache: () => [] } });
  let current = { sessionId: '90', sourceName: 'dmp' }, status = { appId: '42', appStatus: 'stopped' };
  for (let cycle = 1, generation = 1; cycle <= 50; ++cycle, ++generation) {
    const model = (kind, value) => assert.equal(broker.handle({ stage: 'native-model-event', kind, revision: ++revision, valueHex: hex(value) }), true);
    if (cycle % 2 === 0) {
      // Input round trip (native_source::Supervisor): it consumes a launcher generation.
      for (const [action, detail] of [['phase', 'launcher'], ['prepare', 'source:HDMI1'], ['close-display', 'approved'], ['phase', 'native']])
        assert.equal(broker.handle({ stage: 'session', generation, action, detail }), true);
      current = { sessionId: String(cycle), sourceName: 'HDMI1' }; model(0, current);
      ++generation;
    }
    const event = (action, detail) => assert.equal(broker.handle({ stage: 'session', generation, action, detail }), true);
    const snapshot = () => assert.equal(broker.handle({ stage: 'native-model-snapshot', generation, revision,
      policy: true, profileProvided: true, idleAppsStopped: true, currentHex: hex(current), statusHex: hex(status) }), true);
    event('phase', 'launcher'); event('prepare', '42'); snapshot();
    assert.equal(lines.at(-1), `admit ${generation} 1\n`);
    event('state'); snapshot(); now = generation * 100; event('launch', '42');
    assert.equal(lines.at(-1), `model-launch ${generation} ${now}\n`);
    assert.equal(broker.handle({ stage: 'native-model-submitted', generation, request: generation * 2 - 1 }), true);
    current = { sessionId: String(now), sourceName: 'browser' }; status = { appId: '42', appStatus: 'started' };
    model(0, current); model(1, status); event('state'); snapshot(); event('wait-return', '42');
    if (cycle > 1) {
      const count = lines.length; broker.appEvent({ sessionId: String(cycle - 1) });
      assert.equal(lines.length, count); // Previous app's reply cannot be replayed.
    }
    broker.appEvent({ sessionId: String(cycle) }); snapshot();
    assert.equal(lines.at(-1), `model-app-reply ${generation} 1 7b7d\n`);
    broker.handle({ stage: 'native-app-replied', generation, sequence: 1, result: 0 });
    ++now; assert.equal(broker.requestExit(), true);
    assert.equal(broker.appEvent({ callback: 'exit-profile', generation }), true); snapshot();
    assert.equal(lines.at(-1), `model-exit ${generation} ${now}\n`);
    assert.equal(broker.handle({ stage: 'native-exit-submitted', generation, request: generation * 2 }), true);
    broker.appEvent({ callback: 'event' });
    current = { sessionId: String(now), sourceName: 'None' }; status = { appId: '42', appStatus: 'stopped' };
    model(1, status); model(0, current);
    broker.handle({ stage: 'native-model-event', kind: 2, revision: ++revision, request: generation * 2, code: 0 });
    assert.equal(lines.at(-1), `model-return-snapshot ${generation}\n`); snapshot();
    assert.equal(lines.at(-1), `model-return ${generation} ${revision}\n`);
  }
  assert.equal(lines.filter(line => line.startsWith('model-launch ')).length, 50);
  assert.equal(lines.filter(line => line.startsWith('model-return ')).length, 50);
  assert.equal(broker.handle({ stage: 'native-exit-submitted', generation: 1, request: 2 }), false);
  assert.equal(lines.at(-1), 'cancel\n');
});
