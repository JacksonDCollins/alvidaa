'use strict';
const assert = require('node:assert/strict');
const fs = require('node:fs');
const crypto = require('node:crypto');
const MiB = 1024 * 1024;

function parseStat(text, pid) {
  const end = text.lastIndexOf(')');
  assert.ok(end > 0 && text.startsWith(`${pid} (`), 'invalid process stat');
  const fields = text.slice(end + 2).trim().split(/\s+/);
  const number = index => {
    assert.match(fields[index] || '', /^\d+$/);
    const value = Number(fields[index]);
    assert.ok(Number.isSafeInteger(value), 'unsafe process counter');
    return value;
  };
  const startTime = number(19);
  const result = { pid, parentPid: number(1), startTime: String(startTime), cpuTicks: number(11) + number(12) };
  assert.ok(startTime > 0 && Number.isSafeInteger(result.cpuTicks));
  return result;
}
function kibField(text, name) {
  const matches = text.split('\n').filter(line => line.startsWith(name + ':'));
  assert.equal(matches.length, 1, `missing or duplicate ${name}`);
  const match = matches[0].slice(name.length + 1).match(/^\s+(\d+)\s+kB\s*$/);
  assert.ok(match, `invalid ${name}`);
  const value = Number(match[1]) * 1024;
  assert.ok(Number.isSafeInteger(value), `unsafe ${name}`);
  return value;
}
function rootUid(text) {
  const rows = text.split('\n').filter(line => line.startsWith('Uid:'));
  assert.equal(rows.length, 1, 'missing or duplicate Uid');
  assert.match(rows[0], /^Uid:\s+0\s+0\s+0\s+0\s*$/, 'child credentials changed');
  return 0;
}
function sameLifetime(a, b) {
  return a.pid === b.pid && a.parentPid === b.parentPid && a.startTime === b.startTime;
}
function memorySnapshot(io = fs, profile = 'interactive') {
  assert.equal(profile, 'interactive', 'unknown resource profile');
  const text = io.readFileSync('/proc/meminfo', 'utf8');
  const result = { available: kibField(text, 'MemAvailable'), swapFree: kibField(text, 'SwapFree') };
  const swaps = io.readFileSync('/proc/swaps', 'utf8').trim().split('\n').slice(1);
  assert.ok(swaps.length === 1 && swaps[0].trim().split(/\s+/)[0] === '/dev/zram0', 'interactive telemetry requires zram-only swap');
  const mm = io.readFileSync('/sys/block/zram0/mm_stat', 'utf8').trim().split(/\s+/);
  assert.ok(mm.length >= 3 && mm.slice(0, 3).every(x => /^\d+$/.test(x)), 'invalid zram counters');
  result.zramBytes = Number(mm[2]);
  const pressure = io.readFileSync('/proc/pressure/memory', 'utf8').match(/^full .* total=(\d+)$/m);
  assert.ok(pressure, 'missing memory stall counter');
  result.stallUs = Number(pressure[1]);
  assert.ok(Number.isSafeInteger(result.zramBytes) && Number.isSafeInteger(result.stallUs));
  return result;
}
function sampleProcess(pid, parentPid, io = fs) {
  assert.ok(Number.isSafeInteger(pid) && pid > 1);
  const base = `/proc/${pid}`;
  const before = parseStat(io.readFileSync(base + '/stat', 'utf8'), pid);
  const status = io.readFileSync(base + '/status', 'utf8');
  const uid = rootUid(status);
  const rss = kibField(status, 'VmRSS');
  const after = parseStat(io.readFileSync(base + '/stat', 'utf8'), pid);
  assert.ok(sameLifetime(before, after) && after.parentPid === parentPid, 'child lifetime changed');
  return { ...after, uid, rss };
}
function inspectExecutable(pid, parentPid, io = fs) {
  const before = sampleProcess(pid, parentPid, io);
  const file = `/proc/${pid}/exe`;
  const fd = io.openSync(file, 'r');
  let sha256, inode;
  try {
    inode = io.fstatSync(fd);
    assert.ok(inode.isFile() && inode.uid === 0 && inode.size > 0 && inode.size <= 32 * MiB,
      'unexpected executable metadata');
    const hash = crypto.createHash('sha256');
    const block = Buffer.alloc(64 * 1024);
    let bytes = 0, count;
    while ((count = io.readSync(fd, block, 0, block.length, null)) > 0) {
      bytes += count;
      assert.ok(bytes <= inode.size, 'executable grew while hashing');
      hash.update(block.subarray(0, count));
    }
    assert.equal(bytes, inode.size, 'executable shrank while hashing');
    sha256 = hash.digest('hex');
    const end = io.fstatSync(fd);
    assert.ok(end.size === inode.size && end.mtimeMs === inode.mtimeMs && end.ctimeMs === inode.ctimeMs,
      'executable changed while hashing');
  } finally { io.closeSync(fd); }
  const current = io.statSync(file);
  const after = sampleProcess(pid, parentPid, io);
  assert.ok(sameLifetime(before, after) && current.dev === inode.dev && current.ino === inode.ino &&
    current.size === inode.size && current.mtimeMs === inode.mtimeMs && current.ctimeMs === inode.ctimeMs,
    'child exec or lifetime changed');
  return { ...after, sha256 };
}
// Interactive resources are telemetry-only; admission, identity and valid
// monotonic counters remain mandatory. No experimental desktop thresholds.
function armBudget(memory, profile = 'interactive') {
  assert.equal(profile, 'interactive', 'unknown resource profile');
  for (const key of ['zramBytes', 'stallUs', 'swapFree'])
    assert.ok(Number.isSafeInteger(memory[key]) && memory[key] >= 0);
  assert.ok(Number.isSafeInteger(memory.available) && memory.available >= 192 * MiB,
    'insufficient pre-exec MemAvailable');
  return { swapFree: memory.swapFree, profile, zramBytes: memory.zramBytes, stallUs: memory.stallUs };
}
function checkMemoryBudget(baseline, memory) {
  assert.equal(baseline.profile, 'interactive', 'unknown resource profile');
  for (const key of ['available', 'swapFree', 'zramBytes', 'stallUs'])
    assert.ok(Number.isSafeInteger(memory[key]) && memory[key] >= 0, 'invalid resource counter');
}
function checkBudget(baseline, memory, child, owner, ticksPerSecond) {
  assert.ok(Number.isSafeInteger(ticksPerSecond) && ticksPerSecond > 0);
  assert.ok(sameLifetime(child, owner) && child.uid === 0, 'child ownership changed');
  for (const value of [child.rss, child.cpuTicks, owner.cpuTicks])
    assert.ok(Number.isSafeInteger(value) && value >= 0, 'invalid resource counter');
  checkMemoryBudget(baseline, memory);
  assert.ok(child.cpuTicks >= owner.cpuTicks, 'CPU counter regressed');
}
module.exports = { parseStat, kibField, rootUid, sameLifetime, memorySnapshot, sampleProcess,
  inspectExecutable, armBudget, checkMemoryBudget, checkBudget };
