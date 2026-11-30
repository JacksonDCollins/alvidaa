// SPDX-License-Identifier: GPL-2.0-or-later
'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const { EventEmitter } = require('node:events');
const { PassThrough } = require('node:stream');
const { startLoaderSession } = require('./loader_session.cjs');
const tick = () => new Promise(resolve => setImmediate(resolve));

function fixture(extra = {}) {
  const child = new EventEmitter();
  child.pid = 12345;
  child.stdout = new PassThrough(); child.stderr = new PassThrough();
  child.stdio = [null, child.stdout, child.stderr, new PassThrough(), new PassThrough()];
  const signals = [], grants = [], events = [];
  child.kill = signal => { signals.push(signal); return true; };
  child.stdio[4].on('data', data => grants.push(data.toString()));
  let identity = { pid: 12345, startTime: '42', uid: 0, sha256: 'a'.repeat(64) };
  const options = { file: '/verified/alvidaa-directfb-launcher', env: {}, durationMs: 1000, executableHash: 'a'.repeat(64),
    launcherFile: '/verified/loader-exec', launcherHash: 'c'.repeat(64),
    arm: async () => { events.push('arm'); }, inspect: () => identity,
    record: async state => { events.push(state.phase); }, ...extra };
  const spawn = (file, args, settings) => {
    assert.equal(file, options.launcherFile);
    assert.deepEqual(args, [options.file, ...(options.args || [])]);
    events.push('spawn');
    assert.equal(settings.env.ALVIDAA_DIRECTFB_GUARDIAN_PID, String(process.pid));
    assert.equal(settings.shell, false);
    queueMicrotask(() => child.emit('spawn'));
    return child;
  };
  const report = text => child.stdio[3].write(text);
  const close = (code = 0, signal = null) => { child.emit('exit', code, signal); child.emit('close', code, signal); };
  return { child, signals, grants, events, options, spawn, report, close,
    changeHash: sha256 => { identity = { ...identity, sha256 }; },
    changeOwner: () => { identity = { ...identity, startTime: '99' }; } };
}

test('interactive session requires explicit opt-in and stays bounded', async () => {
  for (const extra of [{ durationMs: 660000 }, { interactiveSession: true, durationMs: 660001 }, { interactiveSession: 'yes' }]) {
    const f = fixture(extra); await assert.rejects(startLoaderSession(f.options, f.spawn));
  }
  const f = fixture({ interactiveSession: true, durationMs: 660000 });
  const session = await startLoaderSession(f.options, f.spawn); f.close(125); await session.finished;
});
test('desktop companion roles are not accepted', async () => {
  const f = fixture({ companionRole: 'unrelated-daemon', durationMs: 45000 });
  await assert.rejects(startLoaderSession(f.options, f.spawn));
  assert.equal(f.events.length, 0);
});

test('planned cooperative completion requires main and observed normal exit', async () => {
  const f = fixture(), session = await startLoaderSession(f.options, f.spawn);
  f.report('ALVIDAA_LOADER_BEFORE_CTORS\n'); await tick();
  f.report('ALVIDAA_LOADER_CTORS_DONE\n'); await tick();
  await session.complete();
  assert.deepEqual(f.signals, ['SIGTERM']);
  assert.equal(session.state().alive, true);
  f.close(125);
  const result = await session.finished;
  assert.equal(result.phase, 'completed'); assert.equal(result.plannedEnd, true);
});

test('completion cannot bypass constructors or convert signal death to success', async () => {
  const early = fixture(), first = await startLoaderSession(early.options, early.spawn);
  await first.complete(); early.close(125);
  assert.equal((await first.finished).phase, 'aborted');
  const f = fixture(), session = await startLoaderSession(f.options, f.spawn);
  f.report('ALVIDAA_LOADER_BEFORE_CTORS\n'); await tick();
  f.report('ALVIDAA_LOADER_CTORS_DONE\n'); await tick();
  await session.complete(); f.close(null, 'SIGTERM');
  assert.equal((await session.finished).phase, 'aborted');
});

test('a stalled stop journal cannot postpone owned SIGTERM', async () => {
  const f = fixture({record: state => state.phase === 'waiting-for-exit' ? new Promise(() => {}) : Promise.resolve()});
  const session = await startLoaderSession(f.options, f.spawn);
  void session.stop();
  assert.deepEqual(f.signals, ['SIGTERM']);
  f.close(125); assert.equal((await session.finished).phase, 'aborted');
});

test('parent cancellation waits for its dependent and rechecks ownership', async () => {
  for (const replace of [false, true]) {
    let release;
    const f = fixture({ beforeTerminate: () => new Promise(resolve => { release = resolve; }) });
    const session = await startLoaderSession(f.options, f.spawn);
    const stopping = session.stop('OWNER_CANCELLED');
    await tick();
    assert.deepEqual(f.signals, []);
    if (replace) f.changeOwner();
    release(); await stopping;
    assert.deepEqual(f.signals, replace ? [] : ['SIGTERM']);
    f.close(125);
    assert.equal((await session.finished).phase, 'aborted');
  }
});

test('compositor deadline also waits for the graphics client', async () => {
  let release;
  const f = fixture({ durationMs: 100, beforeTerminate: () => new Promise(resolve => { release = resolve; }) });
  const session = await startLoaderSession(f.options, f.spawn);
  await new Promise(resolve => setTimeout(resolve, 150));
  assert.deepEqual(f.signals, []);
  assert.equal(typeof release, 'function');
  release(); await tick();
  assert.deepEqual(f.signals, ['SIGTERM']);
  f.close(125);
  assert.equal((await session.finished).failure, 'DEADLINE');
});

test('failed client teardown cannot signal the compositor', async () => {
  const f = fixture({ beforeTerminate: async () => { throw new Error('client remains live'); } });
  const session = await startLoaderSession(f.options, f.spawn);
  await session.stop();
  assert.deepEqual(f.signals, []);
  assert.ok(f.events.includes('dependency-blocked'));
  f.close(125);
  assert.equal((await session.finished).phase, 'aborted');
});

test('only the pinned forward exec transition can receive a constructor grant', async () => {
  const f = fixture(); f.changeHash(f.options.launcherHash);
  const session = await startLoaderSession(f.options, f.spawn);
  f.changeHash(f.options.executableHash);
  f.report('ALVIDAA_LOADER_BEFORE_CTORS\n'); await tick();
  assert.deepEqual(f.grants, ['G']);
  f.changeHash(f.options.launcherHash);
  await session.stop();
  assert.deepEqual(f.signals, []);
  f.close(125); assert.equal((await session.finished).phase, 'aborted');
});

test('launcher cannot impersonate the target ready record', async () => {
  const f = fixture(); f.changeHash(f.options.launcherHash);
  const session = await startLoaderSession(f.options, f.spawn);
  f.report('ALVIDAA_LOADER_BEFORE_CTORS\n'); await tick();
  assert.deepEqual(f.grants, []);
  assert.deepEqual(f.signals, ['SIGTERM']);
  f.close(125); assert.equal((await session.finished).phase, 'aborted');
});

test('arms before exec and grants only the ordered loader handshake', async () => {
  const f = fixture(), session = await startLoaderSession(f.options, f.spawn);
  assert.deepEqual(f.events, ['arm', 'armed', 'spawn']);
  f.report('ALVIDAA_LOADER_BEFORE_'); await tick(); assert.deepEqual(f.grants, []);
  f.report('CTORS\n'); await tick(); assert.deepEqual(f.grants, ['G']);
  f.report('ALVIDAA_LOADER_CTORS_DONE\n'); await tick(); f.close();
  const result = await session.finished;
  assert.equal(result.phase, 'completed'); assert.equal(result.stopped, true);
  assert.deepEqual(f.signals, []);
});

for (const bad of [{ uid: 1000 }, { sha256: 'b'.repeat(64) }, { pid: 54321 }]) {
  test(`rejects unverified ownership ${JSON.stringify(bad)}`, async () => {
    const f = fixture({ inspect: () => ({ pid: 12345, startTime: '42', uid: 0,
      sha256: 'a'.repeat(64), ...bad }) });
    const session = await startLoaderSession(f.options, f.spawn);
    f.report('ALVIDAA_LOADER_BEFORE_CTORS\n'); await tick();
    assert.deepEqual(f.grants, []); assert.deepEqual(f.signals, []);
    f.close(125); assert.equal((await session.finished).failure, 'OWNERSHIP_UNVERIFIED');
  });
}

test('failed arming cannot spawn', async () => {
  let spawned = false;
  const f = fixture({ arm: async () => { throw Error('not armed'); } });
  await assert.rejects(startLoaderSession(f.options, () => { spawned = true; }), /not armed/);
  assert.equal(spawned, false);
});

test('cancellation while authorizing cannot grant constructors', async () => {
  let release;
  const blocker = new Promise(resolve => { release = resolve; });
  const f = fixture({ record: async s => { if (s.phase === 'before-constructors') await blocker; } });
  const session = await startLoaderSession(f.options, f.spawn);
  f.report('ALVIDAA_LOADER_BEFORE_CTORS\n'); await tick();
  await session.stop(); release(); await tick();
  assert.deepEqual(f.grants, []); assert.deepEqual(f.signals, ['SIGTERM']);
  f.close(125); assert.equal((await session.finished).failure, 'CANCELLED');
});

test('replacement owner is never signalled or granted', async () => {
  const f = fixture(), session = await startLoaderSession(f.options, f.spawn);
  f.changeOwner(); f.report('ALVIDAA_LOADER_BEFORE_CTORS\n'); await tick();
  assert.deepEqual(f.grants, []); assert.deepEqual(f.signals, []);
  f.close(125); assert.equal((await session.finished).failure, 'OWNERSHIP_CHANGED');
});

for (const [name, payload] of [
  ['out of order', 'ALVIDAA_LOADER_CTORS_DONE\n'],
  ['unknown record', 'READY\n'],
  ['oversized record', 'x'.repeat(257)],
  ['high-bit ASCII impostor', Buffer.from([193, ...Buffer.from('LVIDAA_LOADER_BEFORE_CTORS\n')])],
]) {
  test(`rejects ${name} without granting`, async () => {
    const f = fixture(), session = await startLoaderSession(f.options, f.spawn);
    f.report(payload); await tick();
    assert.deepEqual(f.grants, []); assert.deepEqual(f.signals, ['SIGTERM']);
    f.close(125); assert.equal((await session.finished).phase, 'aborted');
  });
}

test('deadline requests TERM only and waits for observed exit', async () => {
  const f = fixture({ durationMs: 100 }), session = await startLoaderSession(f.options, f.spawn);
  let finished = false; session.finished.then(() => { finished = true; });
  await new Promise(resolve => setTimeout(resolve, 140));
  assert.deepEqual(f.signals, ['SIGTERM']); assert.equal(finished, false);
  assert.equal(session.state().alive, true);
  await session.stop(); assert.deepEqual(f.signals, ['SIGTERM']);
  f.close(0); assert.equal((await session.finished).failure, 'DEADLINE');
});

test('bounded output is drained, not allowed to block the child', async () => {
  const f = fixture(), session = await startLoaderSession(f.options, f.spawn);
  f.child.stdout.write(Buffer.alloc(70000, 120));
  f.child.stderr.write(Buffer.alloc(70000, 121));
  f.report('ALVIDAA_LOADER_BEFORE_CTORS\n'); await tick();
  f.report('ALVIDAA_LOADER_CTORS_DONE\n'); await tick(); f.close();
  const result = await session.finished;
  assert.equal(result.output.length, 65536); assert.equal(result.outputTruncated, true);
  assert.equal(result.phase, 'completed');
});

test('journal failure never becomes success', async () => {
  const f = fixture({ record: async s => { if (s.phase === 'completed') throw Error('disk full'); } });
  const session = await startLoaderSession(f.options, f.spawn);
  f.report('ALVIDAA_LOADER_BEFORE_CTORS\n'); await tick();
  f.report('ALVIDAA_LOADER_CTORS_DONE\n'); await tick(); f.close();
  assert.equal((await session.finished).failure, 'JOURNAL_FAILED');
});
