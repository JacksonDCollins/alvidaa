'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const { nativeReport } = require('./native-report.cjs');
function packet(info, key, value = 0, mode = 5) {
  const b = Buffer.alloc(16); b.writeUInt32LE(info ? 0x414c5649 : 0x414c5644);
  b.writeInt32LE(key, 4); b.writeInt32LE(value, 8); b.writeInt32LE(mode, 12); return b;
}
const metadata = () => [packet(true, 5, 1), packet(true, 6, 4), packet(true, 7, 15), packet(true, 8, 0x3000), packet(true, 1, 15), packet(true, 9, 6)];
function parsed(packets, profile = 'display') { const r = nativeReport(5, profile); r.feed(Buffer.concat(packets)); r.finish(); return r; }
test('EGL display requires complete metadata, successful teardown, root release and EOF', () => {
  const r = nativeReport(5); r.feed(Buffer.concat([...metadata(), packet(false, 15), packet(false, 6), packet(false, 7)]));
  assert.equal(r.complete(), false); r.finish(); assert.equal(r.complete(), true);
  assert.deepEqual(r.state.eglDisplay, { major: 1, minor: 4, flags: 15, error: 0x3000, clientFlags: 15, operation: 6 });
  const failed = parsed([...metadata(), packet(false, 15, -1), packet(false, 6), packet(false, 9, -1)]);
  assert.equal(failed.state.invalid, false);
  assert.equal(failed.complete(), false);
});
test('EGL display rejects malformed metadata, mixed modes and incomplete teardown', () => {
  const cases = [
    [...metadata(), packet(false, 15), packet(false, 7)],
    [...metadata(), packet(false, 6), packet(false, 15), packet(false, 7)],
    [...metadata(), packet(false, 15, -1), packet(false, 6), packet(false, 7)],
    [...metadata(), packet(true, 5, 1), packet(false, 15), packet(false, 6), packet(false, 7)],
    [packet(true, 5, 0), ...metadata().slice(1), packet(false, 15), packet(false, 6), packet(false, 7)],
    [...metadata().slice(0, 3), packet(true, 8, 0x3008), packet(false, 15), packet(false, 6), packet(false, 7)],
    [...metadata(), packet(false, 15), packet(false, 6), packet(false, 6), packet(false, 7)],
    [...metadata(), packet(true, 1, 15, 4), packet(false, 15), packet(false, 6), packet(false, 7)],
    [...metadata(), packet(false, 15), packet(true, 7, 15), packet(false, 6), packet(false, 7)],
  ];
  for (const packets of cases) assert.equal(parsed(packets).complete(), false);
});
test('FBO acceptance requires the explicit profile, shader pixels and verified context cleanup', () => {
  const base = metadata().filter(b => b.readInt32LE(4) !== 9);
  const fbo = (flags = 63, version = 301, operation = 11) => [...base, packet(true, 9, 10),
    packet(true, 10, flags), packet(true, 11, version), packet(true, 12, operation),
    packet(false, 15), packet(false, 6), packet(false, 7)];
  assert.equal(parsed(fbo(), 'fbo').complete(), true);
  assert.equal(parsed(fbo()).complete(), false);
  assert.equal(parsed([...metadata(), packet(false, 15), packet(false, 6), packet(false, 7)], 'fbo').complete(), false);
  for (const flags of [0, 31, 47, 55, 59, 61, 62]) assert.equal(parsed(fbo(flags), 'fbo').complete(), false);
  assert.equal(parsed(fbo(63, 300), 'fbo').complete(), false);
  assert.equal(parsed(fbo(63, 301, 13), 'fbo').complete(), false);
  assert.throws(() => nativeReport(5, 'arbitrary'));
});
