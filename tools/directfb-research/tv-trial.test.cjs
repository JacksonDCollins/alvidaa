'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const crypto = require('node:crypto');
const { verifyExecutable, verifyTrial, verifyFiles, validateTVPlan, FILES, startProbe } = require('./tv-trial.cjs');
const cp = require('node:child_process');
const { EventEmitter } = require('node:events');
const hash = value => crypto.createHash('sha256').update(value).digest('hex');

function executable() {
  const data = Buffer.alloc(52);
  Buffer.from([127, 69, 76, 70, 1, 1, 1]).copy(data);
  data.writeUInt16LE(2, 16);
  data.writeUInt16LE(40, 18);
  data.writeUInt32LE(1, 20);
  data.writeUInt32LE(0x05000400, 36);
  return data;
}

test('probe validation rejects scripts, data objects, other architectures and soft float', () => {
  verifyExecutable(executable());
  const pie = executable(); pie.writeUInt16LE(3, 16); verifyExecutable(pie);
  assert.throws(() => verifyExecutable(Buffer.from('#!/bin/sh\n')));
  for (const [offset, width, value] of [[4, 1, 2], [5, 1, 2], [16, 2, 1], [18, 2, 62],
    [20, 4, 0], [36, 4, 0x05000200], [36, 4, 0x05000600]]) {
    const data = executable(); data.writeUIntLE(value, offset, width);
    assert.throws(() => verifyExecutable(data), { code: 'PROBE_NOT_ARMHF_EXECUTABLE' });
  }
});

function fakeFilesystem(t) {
  const binary = executable();
  const probeHash = hash(binary);
  const probe = '/var/local/alvidaa/graphics-probes/' + probeHash + '/probe';
  const files = new Map(Object.entries(FILES).map(([key, file]) => [file, Buffer.from(key)]));
  const prefsFile = '/APPS/free-my-tv/context.json';
  files.set(prefsFile, Buffer.from(JSON.stringify({ prefs: 'saved preferences' })));
  files.set(probe, binary);
  const plan = { mode: 'handover', durationMs: 1000, probe, probeHash,
    expected: { ...Object.fromEntries(Object.entries(FILES).map(([k, file]) => [k, hash(files.get(file))])),
      preferences: hash('saved preferences') } };
  const state = { mode: 0o700, uid: 0, canonical: probe, free: 66 * 1024 * 1024 };
  t.mock.method(fs, 'readFileSync', (file, encoding) => {
    assert.ok(files.has(file), 'unexpected filesystem read');
    return encoding ? files.get(file).toString(encoding) : files.get(file);
  });
  t.mock.method(fs, 'statSync', file => ({ size: files.get(file).length }));
  t.mock.method(fs, 'lstatSync', file => {
    assert.equal(file, probe); return { isFile: () => true, uid: state.uid, mode: state.mode };
  });
  t.mock.method(fs, 'realpathSync', () => state.canonical);
  t.mock.method(fs, 'statfsSync', () => ({ bavail: state.free, bsize: 1 }));
  return { plan, files, state, prefsFile };
}

test('EGL query is coexist-only and pins the actual shim/Mali loader candidates', t => {
  const f = fakeFilesystem(t);
  Object.assign(f.plan, { mode: 'coexist', durationMs: 5000, probeMode: 'egl-query' });
  f.plan.expected.egl = hash('egl'); f.plan.expected.mali = hash('mali');
  f.files.set('/vendor/lib/libEGL.so', Buffer.from('egl'));
  f.files.set('/vendor/lib/libmali.so.0', Buffer.from('mali'));
  let shadow = false;
  t.mock.method(fs, 'existsSync', p => p === '/vendor/lib/libmali.so.0' || (shadow && p === '/mslib/libmali.so.0'));
  t.mock.method(fs, 'realpathSync', p => p === '/vendor/lib/libmali.so.0' ? '/vendor/lib/libmali.so' : p);
  for (const mode of ['egl-query', 'egl-display']) {
    f.plan.probeMode = mode; validateTVPlan(f.plan); verifyTrial(f.plan);
  }
  f.plan.eglProfile = 'fbo'; assert.throws(() => validateTVPlan(f.plan));
  f.plan.expected.gles = hash('gles'); f.files.set('/vendor/lib/libGLESv2.so', Buffer.from('gles'));
  validateTVPlan(f.plan); verifyTrial(f.plan);
  f.files.set('/vendor/lib/libGLESv2.so', Buffer.from('changed')); assert.throws(() => verifyTrial(f.plan));
  f.files.set('/vendor/lib/libGLESv2.so', Buffer.from('gles'));
  f.plan.probeMode = 'egl-query'; assert.throws(() => validateTVPlan(f.plan)); f.plan.probeMode = 'egl-display';
  f.plan.mode = 'handover'; assert.throws(() => validateTVPlan(f.plan)); f.plan.mode = 'coexist';
  f.plan.durationMs = 30000; assert.throws(() => validateTVPlan(f.plan)); f.plan.durationMs = 5000;
  shadow = true; assert.throws(() => verifyTrial(f.plan)); shadow = false;
  f.files.set('/vendor/lib/libmali.so.0', Buffer.from('changed')); assert.throws(() => verifyTrial(f.plan));
  f.files.set('/vendor/lib/libmali.so.0', Buffer.from('mali'));
  f.files.set('/vendor/lib/libEGL.so', Buffer.from('changed')); assert.throws(() => verifyTrial(f.plan));
});

test('colour mode is restricted to fixed-duration coexist profiles', t => {
  const { plan } = fakeFilesystem(t);
  plan.probeMode = 'colour-window'; plan.durationMs = 5000;
  assert.throws(() => validateTVPlan(plan));
  plan.mode = 'coexist'; validateTVPlan(plan);
  plan.durationMs = 30000; assert.throws(() => validateTVPlan(plan));
  plan.colourProfile = 'large'; plan.durationMs = 15000; validateTVPlan(plan);
  plan.durationMs = 5000; assert.throws(() => validateTVPlan(plan));
  plan.colourProfile = 'capture'; plan.durationMs = 30000; validateTVPlan(plan);
  plan.durationMs = 15000; assert.throws(() => validateTVPlan(plan));
  plan.colourProfile = 'unknown'; assert.throws(() => validateTVPlan(plan));
});

test('colour capture notifications follow verified packets and observer failure cannot break cleanup', async t => {
  const f = fakeFilesystem(t); f.plan.probeMode = 'colour-window';
  const child = new EventEmitter(); child.pid = 12345; child.exitCode = null;
  child.stdio = [null, null, null, new EventEmitter()];
  t.mock.method(cp, 'spawn', () => { process.nextTick(() => child.emit('spawn')); return child; });
  const seen = [];
  const probe = await startProbe(f.plan, event => { seen.push(event.stage); if (event.stage === 12) throw Error('observer failed'); });
  function packet(stage) { const b = Buffer.alloc(16); b.writeUInt32LE(0x414c5644); b.writeInt32LE(stage, 4); b.writeInt32LE(3, 12); return b; }
  child.stdio[3].emit('data', Buffer.concat([packet(11), packet(12)]));
  assert.deepEqual(seen, [12]); assert.equal(probe.verifiedComplete(), false);
  child.stdio[3].emit('data', packet(5)); assert.deepEqual(seen, [12]);
  child.stdio[3].emit('data', Buffer.concat([packet(13), packet(7)]));
  child.exitCode = 0; child.emit('close');
  assert.deepEqual(seen, [12, 13]); assert.equal(probe.verifiedComplete(), true);
});

test('vendor dump uses only a fixed coexist plan and fixed non-mutating arguments', async t => {
  const f = fakeFilesystem(t);
  Object.assign(f.plan, { mode: 'coexist', durationMs: 5000, probeMode: 'vendor-dump' });
  f.plan.expected.vendorDirectfb = hash('vendor library');
  f.files.set('/vendor/lib/directfb/libdirectfb-1.4.so.0.2.0', Buffer.from('vendor library'));
  t.mock.method(fs, 'existsSync', () => false);
  t.mock.method(fs, 'realpathSync', p => p === f.plan.probe ? p : '/vendor/lib/directfb/libdirectfb-1.4.so.0.2.0');
  validateTVPlan(f.plan);
  f.plan.mode = 'handover'; assert.throws(() => validateTVPlan(f.plan));
  f.plan.mode = 'coexist'; f.plan.durationMs = 15000; assert.throws(() => validateTVPlan(f.plan));
  f.plan.durationMs = 5000;
  f.files.set('/usr/local/bin/dfbdump', executable());
  const child = new EventEmitter(); child.pid = 12345; child.exitCode = null;
  child.stdio = [null, new EventEmitter(), null, null];
  t.mock.method(cp, 'spawn', (file, args, options) => {
    assert.equal(file, f.plan.probe);
    assert.deepEqual(args, ['--dfb:session=0,force-slave,no-init-layer,no-sighandler']);
    assert.deepEqual(options.stdio, ['ignore', 'pipe', 'ignore', 'ignore']);
    assert.equal(options.env.DFBARGS, undefined);
    process.nextTick(() => child.emit('spawn')); return child;
  });
  const probe = await startProbe(f.plan);
  assert.equal(probe.alive(), true);
  child.stdio[1].emit('data', Buffer.from('DirectFB uptime: 00:01:00\nContexts of Layer 0\n'));
  assert.equal(probe.verifiedComplete(), false);
  child.exitCode = 0; child.emit('close');
  assert.equal(probe.alive(), false); assert.equal(probe.verifiedComplete(), true);
  assert.equal(probe.info.report.nativeReleaseVerified, false);
  f.files.set('/usr/local/bin/dfbdump', Buffer.from('changed vendor tool'));
  await assert.rejects(startProbe(f.plan));
  assert.equal(cp.spawn.mock.callCount(), 1);
});

test('spawn resource exhaustion without stdio rejects without an orphaned promise', async t => {
  const f = fakeFilesystem(t);
  t.mock.method(cp, 'spawn', () => {
    const child = new EventEmitter();
    process.nextTick(() => child.emit('error', Object.assign(new Error('descriptor limit'), { code: 'EMFILE' })));
    return child;
  });
  await assert.rejects(startProbe(f.plan), { code: 'EMFILE' });
});

test('trial verifies executable, content pins, preferences and reserve without writes', t => {
  const f = fakeFilesystem(t);
  verifyTrial(f.plan);
  f.state.free = 64 * 1024 * 1024;
  assert.throws(() => verifyTrial(f.plan), { code: 'SPACE_RESERVE' });
});

for (const [name, change] of [
  ['group-writable executable', f => { f.state.mode = 0o720; }],
  ['non-root executable', f => { f.state.uid = 311; }],
  ['non-executable file', f => { f.state.mode = 0o600; }],
  ['symlinked path', f => { f.state.canonical = '/another/probe'; }],
  ['changed probe bytes', f => { f.files.set(f.plan.probe, Buffer.from('changed')); }]
]) {
  test('rejects ' + name, t => {
    const f = fakeFilesystem(t); change(f);
    assert.throws(() => verifyTrial(f.plan), { code: 'PROBE_FILE_CHANGED' });
  });
}

test('preferences/probe/reserve failures do not block independent recovery verification', t => {
  const f = fakeFilesystem(t);
  f.files.set(f.prefsFile, Buffer.from(JSON.stringify({ prefs: 'operator changed preference' })));
  assert.throws(() => verifyTrial(f.plan), { code: 'PREFERENCES_CHANGED' });
  f.files.delete(f.plan.probe);
  f.state.free = 0;
  verifyFiles(f.plan);
  f.files.set(FILES.secureExec, Buffer.from('changed launcher'));
  assert.throws(() => verifyFiles(f.plan), { code: 'RECOVERY_FILE_CHANGED' });
});

test('invalid preference JSON fails closed before mutation', t => {
  const f = fakeFilesystem(t);
  f.files.set(f.prefsFile, Buffer.from('{'));
  assert.throws(() => verifyTrial(f.plan), { code: 'INVALID_OR_UNREADABLE_JSON' });
});
