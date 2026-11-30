'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const R = require('./runtime_resources.cjs');
const MiB = 1024 * 1024;
function stat(pid = 55, parent = 44, start = 1234) {
  const fields = Array(22).fill('0');
  fields[0] = 'S'; fields[1] = String(parent); fields[11] = '12'; fields[12] = '3'; fields[19] = String(start);
  return `${pid} (odd ) process name) ${fields.join(' ')}\n`;
}
const owner = { pid: 55, parentPid: 44, startTime: '1234', uid: 0, cpuTicks: 15, rss: MiB };
const memory = { available: 240 * MiB, swapFree: 400 * MiB };
test('interactive resources are telemetry-only, but process identity and counters remain verified', () => {
  const mem = { ...memory, zramBytes: 0, stallUs: 0 };
  const budget = R.armBudget(mem, 'interactive');
  R.checkBudget(budget, mem, { ...owner, cpuTicks: 1500 }, owner, 100, 0);
  R.checkBudget(budget, mem, { ...owner, cpuTicks: 2500 }, owner, 100, 10000);
  const pressure = { available: 32 * MiB, swapFree: 0, zramBytes: 200 * MiB, stallUs: 9000000 };
  R.checkBudget(budget, pressure, { ...owner, rss: 400 * MiB, cpuTicks: 999999 }, owner, 100);
  assert.throws(() => R.checkBudget(budget, pressure, { ...owner, startTime: 'changed' }, owner, 100), /ownership/);
  assert.throws(() => R.checkBudget(budget, { ...pressure, available: NaN }, owner, owner, 100));
});
test('proc parsing handles embedded spaces and parentheses', () => {
  assert.deepEqual(R.parseStat(stat(), 55), { pid: 55, parentPid: 44, startTime: '1234', cpuTicks: 15 });
  assert.throws(() => R.parseStat(stat(), 56));
  assert.throws(() => R.parseStat(stat(55, 44, 0), 55));
});
test('kernel counters and root credentials fail closed', () => {
  assert.equal(R.kibField('VmRSS:\t1024 kB\n', 'VmRSS'), MiB);
  for (const text of ['', 'VmRSS: -1 kB', 'VmRSS: 4 bytes', 'VmRSS: 1 kB\nVmRSS: 1 kB'])
    assert.throws(() => R.kibField(text, 'VmRSS'));
  assert.equal(R.rootUid('Uid:\t0\t0\t0\t0\n'), 0);
  for (const text of ['', 'Uid: 0 1 0 0', 'Uid: 0 0 0 0\nUid: 0 0 0 0'])
    assert.throws(() => R.rootUid(text));
});
test('sampling rejects reparenting and PID reuse', () => {
  let count = 0;
  const io = { readFileSync(path) {
    return path.endsWith('/status') ? 'Uid: 0 0 0 0\nVmRSS: 1024 kB\n' : stat(55, 44, ++count > 1 ? 5678 : 1234);
  } };
  assert.throws(() => R.sampleProcess(55, 44, io), /lifetime/);
  assert.throws(() => R.sampleProcess(55, 99, { readFileSync: p => p.endsWith('/status') ? 'Uid: 0 0 0 0\nVmRSS: 1024 kB' : stat() }), /lifetime/);
});
test('interactive admission retains the RAM floor and validates ownership/counters', () => {
  const mem = { ...memory, zramBytes: 76 * MiB, stallUs: 1000 };
  const budget = R.armBudget(mem);
  assert.throws(() => R.armBudget({ ...mem, available: 191 * MiB }));
  assert.throws(() => R.armBudget(mem, 'unknown'));
  for (const change of [{ cpuTicks: 14 }, { startTime: '5678' }, { uid: 1 }, { rss: NaN }])
    assert.throws(() => R.checkBudget(budget, mem, { ...owner, ...change }, owner, 100));
  for (const key of ['available', 'swapFree', 'zramBytes', 'stallUs'])
    assert.throws(() => R.checkMemoryBudget(budget, { ...mem, [key]: NaN }));
});
test('interactive snapshot refuses disk swap and malformed counters', () => {
  const values = { '/proc/meminfo': 'MemAvailable: 300000 kB\nSwapFree: 400000 kB\n',
    '/proc/swaps': 'Filename Type Size Used Priority\n/dev/zram0 partition 600000 200000 -2\n',
    '/sys/block/zram0/mm_stat': '200000000 60000000 70000000 0 0 0 0',
    '/proc/pressure/memory': 'full avg10=0.00 avg60=0.00 avg300=0.00 total=1234\n' };
  const io = { readFileSync: p => values[p] };
  assert.equal(R.memorySnapshot(io, 'interactive').zramBytes, 70000000);
  assert.equal(R.memorySnapshot(io, 'interactive').stallUs, 1234);
  values['/proc/swaps'] += '/swapfile file 1000 0 -3\n';
  assert.throws(() => R.memorySnapshot(io, 'interactive'));
  values['/proc/swaps'] = 'header\n/dev/zram0 partition 600000 200000 -2\n';
  values['/sys/block/zram0/mm_stat'] = '1 2 NaN';
  assert.throws(() => R.memorySnapshot(io, 'interactive'));
});
test('executable hashing is bounded, closes descriptors and detects exec races', () => {
  const data = Buffer.from('fixture executable');
  const meta = { isFile: () => true, uid: 0, size: data.length, dev: 1, ino: 2, mtimeMs: 3, ctimeMs: 4 };
  let offset = 0, closed = 0;
  const io = {
    readFileSync: p => p.endsWith('/status') ? 'Uid: 0 0 0 0\nVmRSS: 1024 kB' : stat(),
    openSync: () => 9, fstatSync: () => meta, statSync: () => meta,
    readSync(fd, block) { assert.equal(fd, 9); const n = data.copy(block, 0, offset); offset += n; return n; },
    closeSync(fd) { assert.equal(fd, 9); closed++; }
  };
  const result = R.inspectExecutable(55, 44, io);
  assert.equal(result.sha256, require('node:crypto').createHash('sha256').update(data).digest('hex'));
  assert.equal(closed, 1);
  offset = 0; io.statSync = () => ({ ...meta, ino: 99 });
  assert.throws(() => R.inspectExecutable(55, 44, io), /exec or lifetime/);
  assert.equal(closed, 2);
  io.fstatSync = () => ({ ...meta, size: 33 * MiB });
  assert.throws(() => R.inspectExecutable(55, 44, io), /metadata/);
  assert.equal(closed, 3);
});
