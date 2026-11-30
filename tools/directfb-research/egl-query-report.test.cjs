'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const { nativeReport } = require('./native-report.cjs');
function packet(magic, key, value, mode = 4) {
  const b = Buffer.alloc(16); b.writeUInt32LE(magic); b.writeInt32LE(key, 4);
  b.writeInt32LE(value, 8); b.writeInt32LE(mode, 12); return b;
}
const info = (key, value, mode) => packet(0x414c5649, key, value, mode);
const status = (key, value = 0) => packet(0x414c5644, key, value);
function metadata(flags = 14, error = 0x3000, isNull = 0, length = 80) {
  return [info(1, flags), info(2, error), info(3, isNull), info(4, length)];
}
function parse(packets, mode = 4) {
  const r = nativeReport(mode); r.feed(Buffer.concat(packets)); r.finish(); return r;
}
test('EGL metadata is distinct from error statuses and requires query completion plus EOF', () => {
  const r = nativeReport(4);
  for (const byte of Buffer.concat([...metadata(), status(14), status(7)])) r.feed(Buffer.from([byte]));
  assert.equal(r.complete(), false); r.finish(); assert.equal(r.complete(), true);
  assert.deepEqual(r.state.eglQuery, { clientFlags: 14, queryError: 0x3000, queryNull: 0, extensionLength: 80 });
  assert.equal(r.state.firstFailure, null);
  const unsupported = parse([...metadata(8, 0x3008, 1, 0), status(14), status(7)]);
  assert.equal(unsupported.complete(), true); // Query completed, not EGL initialization.
  assert.equal(unsupported.state.eglQuery.clientFlags & 6, 0);
});
test('EGL malformed, incomplete, inconsistent and mixed-mode reports fail closed', () => {
  const cases = [
    [...metadata(), status(7)], [status(14), ...metadata(), status(7)],
    [...metadata(), info(1, 14), status(14), status(7)],
    [...metadata(16), status(14), status(7)],
    [...metadata(-1), status(14), status(7)],
    [...metadata(14, 0), status(14), status(7)],
    [...metadata(14, 0x3000, 2), status(14), status(7)],
    [...metadata(14, 0x3000, 0, 16384), status(14), status(7)],
    [...metadata(14, 0x3008, 1, 0), status(14), status(7)],
    [...metadata(8, 0x3008, 1, 10), status(14), status(7)],
    [...metadata(), info(5, 0), status(14), status(7)],
    [...metadata(), info(1, 14, 3), status(14), status(7)],
    [...metadata(), status(12), status(14), status(7)],
    [...metadata(), status(14, -1), status(7)],
    [...metadata(), status(14), info(1, 14), status(7)],
  ];
  for (const packets of cases) assert.equal(parse(packets).complete(), false);
  assert.equal(parse([...metadata(), status(14), status(7)], 3).complete(), false);
});
