// SPDX-License-Identifier: GPL-2.0-or-later
'use strict';
const assert = require('node:assert/strict');
const cp = require('node:child_process');

// Protocol runner, not a TV deployment controller. arm() must durably establish
// supervision/resource monitoring before exec. inspect(pid) must synchronously
// return {pid, startTime, uid, sha256} for the actual executable and credentials,
// or null on missing/ambiguous/changed ownership. Never use historical PIDs.
async function startLoaderSession(options, spawn = cp.spawn) {
  const { file, args = [], env, arm, inspect, record, signal, durationMs, executableHash,
    launcherFile, launcherHash, beforeTerminate } = options;
  assert.equal(typeof file, 'string');
  assert.equal(typeof launcherFile, 'string');
  assert.match(executableHash, /^[a-f0-9]{64}$/);
  assert.match(launcherHash, /^[a-f0-9]{64}$/);
  assert.notEqual(launcherHash, executableHash);
  assert.ok(Array.isArray(args) && args.every(x => typeof x === 'string'));
  assert.ok(env && typeof env === 'object');
  for (const callback of [arm, inspect, record]) assert.equal(typeof callback, 'function');
  if (beforeTerminate !== undefined) assert.equal(typeof beforeTerminate, 'function');
  assert.equal(options.companionRole, undefined, 'unsupported companion role');
  assert.ok(options.applicationPipe === undefined || typeof options.applicationPipe === 'boolean');
  // Interactive sessions have no routine deadline; startup and shutdown remain guarded.
  assert.ok(options.interactiveSession === undefined || typeof options.interactiveSession === 'boolean');
  const maximumDuration = options.interactiveSession === true ? 660000 : 30000;
  assert.ok((options.interactiveSession === true && durationMs === 0) || (Number.isInteger(durationMs) && durationMs >= 100 && durationMs <= maximumDuration));
  if (signal?.aborted) throw new Error('CANCELLED_BEFORE_ARM');
  await arm();
  if (signal?.aborted) throw new Error('CANCELLED_BEFORE_EXEC');
  await record({ phase: 'armed' });
  if (signal?.aborted) throw new Error('CANCELLED_BEFORE_EXEC');
  const child = spawn(launcherFile, [file, ...args], {
    env: { ...env, ALVIDAA_DIRECTFB_GUARDIAN_PID: String(process.pid) },
    stdio: ['ignore', 'pipe', 'pipe', 'pipe', 'pipe', ...(options.applicationPipe ? ['pipe'] : [])],
    shell: false,
  });
  const spawned = new Promise(resolve => { child.once('spawn', resolve); child.once('error', resolve); });
  let owner = null, alive = true, phase = 'starting', failure = null, targetEntered = false;
  let enteredMain = false, plannedEnd = false;
  let requested = false, sentTerm = false, parserFailed = false, pending = '', records = 0;
  let output = Buffer.alloc(0), outputTruncated = false, queue = Promise.resolve();
  let resolveFinished;
  const finished = new Promise(resolve => { resolveFinished = resolve; });
  const fail = code => { failure ||= code; };
  function ownerNow(requireTarget = false) {
    const info = inspect(child.pid);
    if (!info || info.pid !== child.pid || info.uid !== 0 ||
        typeof info.startTime !== 'string' || !/^[1-9][0-9]*$/.test(info.startTime) ||
        (info.sha256 !== executableHash &&
          (requireTarget || targetEntered || info.sha256 !== launcherHash))) return null;
    if (info.sha256 === executableHash) targetEntered = true;
    return `${info.pid}:${info.startTime}:${info.uid}`;
  }
  function owns(requireTarget = false) {
    if (!alive || !owner || !Number.isInteger(child.pid) || child.pid <= 1) return false;
    try { return ownerNow(requireTarget) === owner; } catch { return false; }
  }
  async function save(next) {
    phase = next;
    try { await record({ phase, owner, failure, alive }); }
    catch { fail('JOURNAL_FAILED'); }
  }
  async function terminate() {
    if (requested) return;
    requested = true;
    if (!alive) return;
    if (!owns()) { fail('OWNERSHIP_CHANGED'); await save('ownership-blocked'); return; }
    // Any dependent owned process must release its resources before its parent.
    if (beforeTerminate) {
      try { await beforeTerminate(); }
      catch { fail('DEPENDENCY_TEARDOWN_BLOCKED'); await save('dependency-blocked'); return; }
      if (!alive) return;
      if (!owns()) { fail('OWNERSHIP_CHANGED'); await save('ownership-blocked'); return; }
    }
    try {
      if (!child.kill('SIGTERM')) fail('TERM_NOT_SENT');
      else sentTerm = true;
    } catch { fail('TERM_FAILED'); }
    // Do not postpone cancellation behind a stalled journal write. The durable
    // armed record already exists. No SIGKILL or guessed exit follows this.
    await save('waiting-for-exit');
  }
  async function stop(code = 'CANCELLED') { fail(code); await terminate(); }
  async function complete() {
    if (requested) return;
    if (!enteredMain || failure) return stop('COMPLETION_NOT_READY');
    plannedEnd = true;
    await terminate();
  }
  function enqueue(work) {
    queue = queue.then(work).catch(() => stop('PROTOCOL_FAILED'));
  }
  function capture(chunk) {
    const data = Buffer.from(chunk), remaining = 65536 - output.length;
    if (data.length > remaining) outputTruncated = true;
    if (remaining > 0) output = Buffer.concat([output, data.subarray(0, remaining)]);
  }
  function protocol(chunk) {
    if (parserFailed) return;
    // Only two fixed ASCII records exist. Reject oversized traffic before decoding.
    if (chunk.length + pending.length > 256) {
      parserFailed = true; enqueue(() => stop('PROTOCOL_TOO_LARGE')); return;
    }
    if ([...chunk].some(byte => byte > 127)) {
      parserFailed = true; enqueue(() => stop('NON_ASCII_PROTOCOL')); return;
    }
    pending += chunk.toString('ascii');
    while (pending.includes('\n')) {
      const end = pending.indexOf('\n'), line = pending.slice(0, end);
      pending = pending.slice(end + 1);
      if (++records > 2) {
        parserFailed = true; enqueue(() => stop('TOO_MANY_RECORDS')); return;
      }
      enqueue(async () => {
        if (requested) return;
        if (line === 'ALVIDAA_LOADER_BEFORE_CTORS' && phase === 'starting') {
          await save('before-constructors');
          if (failure || !alive || requested) { await stop(failure || 'EARLY_EXIT'); return; }
          if (!owns(true)) { await stop('OWNERSHIP_CHANGED'); return; }
          phase = 'constructors';
          child.stdio[4].write('G', error => { if (error) enqueue(() => stop('GRANT_FAILED')); });
        } else if (line === 'ALVIDAA_LOADER_CTORS_DONE' && phase === 'constructors') {
          enteredMain = true;
          await save('main');
          if (failure) await stop(failure);
        } else {
          parserFailed = true;
          await stop('INVALID_LOADER_SEQUENCE');
        }
      });
    }
  }
  child.stdout?.on('data', capture);
  child.stderr?.on('data', capture);
  child.stdio?.[3]?.on('data', protocol);
  for (const stream of [child.stdout, child.stderr, child.stdio?.[3], child.stdio?.[4], ...(options.applicationPipe ? [child.stdio?.[5]] : [])]) {
    stream?.on('error', () => enqueue(() => stop('PIPE_FAILED')));
  }
  child.on('error', () => { fail('SPAWN_FAILED'); });
  child.on('exit', () => { alive = false; });
  const cancel = () => { void stop('CANCELLED'); };
  const timer = durationMs === 0 ? null : setTimeout(() => { void stop('DEADLINE'); }, durationMs);
  child.on('close', (code, exitSignal) => {
    alive = false;
    clearTimeout(timer);
    signal?.removeEventListener('abort', cancel);
    enqueue(async () => {
      if (pending) fail('TRUNCATED_PROTOCOL');
      if ((code !== 0 && !(plannedEnd && sentTerm && code === 125)) || exitSignal) fail('CHILD_FAILED');
      if (!enteredMain) fail('INCOMPLETE_STARTUP');
      await save(failure ? 'aborted' : 'completed');
      // A failed final journal must not be reported as a successful session.
      if (failure) phase = 'aborted';
      resolveFinished({ phase, failure, owner, exitCode: code, exitSignal,
        stopped: true, sentTerm, plannedEnd, output: output.toString('utf8'), outputTruncated });
    });
  });
  // spawn() returns before exec; inspect only after Node confirms the exec boundary.
  await spawned;
  try {
    assert.ok(Number.isInteger(child.pid) && child.pid > 1);
    assert.ok(child.stdio?.[3] && child.stdio?.[4]);
    if (options.applicationPipe) assert.ok(child.stdio?.[5], 'missing application control pipe');
    owner = ownerNow();
    assert.ok(typeof owner === 'string' && owner.length > 0);
  } catch { void stop('OWNERSHIP_UNVERIFIED'); }
  signal?.addEventListener('abort', cancel, { once: true });
  if (signal?.aborted) cancel();
  return { child, finished, stop, complete, applicationPipe: options.applicationPipe ? child.stdio[5] : null,
    state: () => ({ phase, failure, owner, alive, sentTerm, enteredMain }) };
}
module.exports = { startLoaderSession };
