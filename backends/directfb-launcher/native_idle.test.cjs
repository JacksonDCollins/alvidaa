'use strict';
const { test } = require('node:test');
const assert = require('node:assert/strict');
const { NativeService } = require('./native_service.cjs');
const hex = x => Buffer.from(JSON.stringify(x)).toString('hex');
for (const [proof, owner, source, expected] of [[true,true,'dmp',1],[false,true,'dmp',0],[undefined,true,'dmp',0],['true',true,'dmp',0],[true,false,'dmp',0],[true,true,'browser',0]]) {
  test(`daemon status needs per-app idle proof (${proof}/${owner}/${source})`, () => {
    const lines = [], b = new NativeService(x => lines.push(x), { qualify: () => owner });
    b.handle({ stage: 'session', action: 'prepare', generation: 1, detail: '42' });
    b.handle({ stage: 'native-model-snapshot', generation: 1, revision: 0, policy: true, profileProvided: true,
      idleAppsStopped: proof, currentHex: hex({ sessionId: '1', sourceName: source }),
      statusHex: hex({ appId: 'AirPlayDaemon', appStatus: 'started' }) });
    assert.equal(lines.at(-1), `admit 1 ${expected}\n`);
  });
}
