'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const { vendorDumpReport } = require('./native-report.cjs');
const text = 'DirectFB uptime: 00:01:02\n[ Contexts of Layer 0 ]\n';
test('vendor metadata requires EOF and sections, without claiming native release', () => {
  const report = vendorDumpReport();
  for (const byte of Buffer.from(text)) report.feed(Buffer.from([byte]));
  assert.equal(report.complete(), false);
  report.finish(); assert.equal(report.complete(), true);
  assert.equal(report.state.output, text);
  assert.equal(report.state.nativeReleaseVerified, false);
  report.feed(Buffer.from('late')); assert.equal(report.complete(), false);
});
test('vendor help, missing metadata, output overflow and stream errors fail closed', () => {
  for (const input of ['usage: dfbdump', 'DirectFB uptime: 00:01:02', text + 'x'.repeat(262144)]) {
    const report = vendorDumpReport(); report.feed(Buffer.from(input)); report.finish();
    assert.equal(report.complete(), false);
    assert.ok(report.state.output.length <= 262144);
  }
  const report = vendorDumpReport(); report.feed(Buffer.from(text));
  report.state.invalid = true; report.finish(); assert.equal(report.complete(), false);
});
