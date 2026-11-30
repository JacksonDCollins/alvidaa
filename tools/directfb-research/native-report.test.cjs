'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const { nativeReport } = require('./native-report.cjs');
function packet(stage, status = 0, mode = 1) {
  const data = Buffer.alloc(16);
  data.writeUInt32LE(0x414c5644, 0);
  data.writeInt32LE(stage, 4); data.writeInt32LE(status, 8); data.writeInt32LE(mode, 12);
  return data;
}
test('native reports tolerate fragmented transport and require EOF plus complete status', () => {
  const r = nativeReport(1), data = Buffer.concat([packet(4), packet(6), packet(7)]);
  for (const byte of data) r.feed(Buffer.from([byte]));
  assert.equal(r.complete(), false);
  r.finish();
  assert.equal(r.complete(), true);
});
test('native failure remains evidence even if later cleanup succeeds', () => {
  const r = nativeReport(2);
  r.feed(Buffer.concat([packet(5, -23, 2), packet(6, 0, 2), packet(9, -23, 2)]));
  r.finish();
  assert.equal(r.complete(), false);
  assert.deepEqual(r.state.firstFailure, { stage: 5, status: -23, mode: 2 });
});
test('wrong modes, garbage, truncation and excessive output fail closed', () => {
  for (const data of [packet(7, 0, 2), packet(99), Buffer.from('not a diagnostic'),
    packet(7).subarray(0, 15), Buffer.alloc(5000)]) {
    const r = nativeReport(1); r.feed(data); r.finish();
    assert.equal(r.complete(), false);
    assert.equal(r.state.invalid, true);
  }
});
test('colour completion requires ordered paint, visible and hidden evidence', () => {
  for (const stages of [[11, 12, 13, 6, 7], [7], [11, 12, 7], [12, 11, 13, 7], [11, 12, 12, 13, 7]]) {
    const r = nativeReport(3);
    r.feed(Buffer.concat(stages.map(stage => packet(stage, 0, 3)))); r.finish();
    assert.equal(r.complete(), stages.length === 5 && stages[3] === 6);
  }
  const failed = nativeReport(3);
  failed.feed(Buffer.concat([packet(11, 0, 3), packet(12, 0, 3), packet(13, -1, 3), packet(7, 0, 3)]));
  failed.finish(); assert.equal(failed.complete(), false);
});
test('colour stages cannot appear in attachment or invisible reports', () => {
  for (const mode of [1, 2]) {
    const r = nativeReport(mode); r.feed(packet(11, 0, mode)); r.feed(packet(7, 0, mode)); r.finish();
    assert.equal(r.complete(), false);
  }
});
test('empty and post-EOF output cannot claim successful completion', () => {
  const r = nativeReport(1); r.finish();
  assert.equal(r.complete(), false);
  r.feed(packet(7));
  assert.equal(r.complete(), false);
});
