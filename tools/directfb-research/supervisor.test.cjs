'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const { supervise, TrialError } = require('./supervisor.cjs');
const { validateTVPlan, FILES } = require('./tv-trial.cjs');

function fixture(options = {}) {
  const original = { pid: 10, identity: '10:100', credentials: 'uid311:gid311:caps' };
  const replacement = { pid: 20, identity: '20:200', credentials: original.credentials };
  const context = { original, env: { PRIVATE_TOKEN: 'never-journal-this' } };
  let engines = [original], clock = 0, started = null, terminated = false, stopped = false;
  const events = [], records = [];
  const ops = {
    now: () => clock,
    wait: async ms => {
      clock += ms;
      if (options.respawn && stopped && clock >= 1000) engines = [{ ...replacement }];
      if (options.concurrent && started !== null) engines = [{ ...replacement }];
      if (options.unstable && events.includes('launch') && clock >= 3000) engines = [];
    },
    list: () => engines.map(p => ({ ...p })),
    verify: () => {
      events.push('verify');
      if (options.preflight || (options.changedProbe && stopped)) throw new TrialError('PROBE_FILE_CHANGED');
    },
    verifyRecovery: () => {
      events.push('verify-recovery');
      if (options.unsafeRecovery) throw new TrialError('RECOVERY_FILE_CHANGED');
    },
    record: state => {
      records.push(state);
      if (options.journalFailure === state.phase) throw new Error('disk failure');
    },
    ready: async () => { events.push('ready'); },
    stopRenderer: async process => {
      assert.deepEqual(process, original);
      events.push('stop'); stopped = true;
      if (!options.stuckRenderer) engines = [];
    },
    launchRenderer: async saved => {
      assert.equal(saved, context);
      assert.equal(engines.length, 0, 'must not launch a duplicate');
      events.push('launch');
      if (!options.failedLaunch) engines = [{ ...replacement,
        credentials: options.wrongCredentials ? 'different' : original.credentials }];
    },
    startProbe: async () => {
      events.push('probe'); started = clock;
      return {
        alive: () => !terminated && (options.hang || clock < started + 200),
        exitCode: () => options.probeExit ?? 0,
        terminate: async () => {
          events.push('terminate-probe');
          if (options.changedProbeIdentity) throw new TrialError('PROBE_IDENTITY_CHANGED');
          if (!options.stuckProbe) terminated = true;
        }
      };
    }
  };
  const cancelled = () => clock >= (options.cancelAt ?? Infinity) || Boolean(options.cancelImmediately);
  const plan = { mode: options.mode || 'handover', durationMs: 500 };
  return { run: () => supervise(ops, context, plan, cancelled), events, records, ops, context, plan };
}

test('handover arms first, probes while absent, then restores matching renderer', async () => {
  const f = fixture();
  const result = await f.run();
  assert.equal(result.phase, 'completed');
  assert.ok(f.events.indexOf('ready') < f.events.indexOf('stop'));
  assert.ok(f.events.indexOf('stop') < f.events.indexOf('probe'));
  assert.ok(f.events.indexOf('probe') < f.events.indexOf('launch'));
  assert.equal(f.records[0].phase, 'armed');
  assert.ok(!JSON.stringify(f.records).includes('never-journal-this'));
});

test('coexist mode never stops or relaunches the original renderer', async () => {
  const f = fixture({ mode: 'coexist' });
  assert.equal((await f.run()).phase, 'completed');
  assert.ok(!f.events.includes('stop') && !f.events.includes('launch'));
});

for (const option of ['preflight', 'cancelImmediately']) {
  test(option + ' aborts without renderer mutation', async () => {
    const f = fixture({ [option]: true });
    assert.equal((await f.run()).phase, 'aborted');
    assert.ok(!f.events.includes('stop') && !f.events.includes('probe') && !f.events.includes('launch'));
  });
}

test('failure to durably arm cannot stop Home', async () => {
  const f = fixture({ journalFailure: 'armed' });
  assert.equal((await f.run()).phase, 'aborted');
  assert.ok(!f.events.includes('stop'));
});

test('disconnect after stopping renderer restores without starting a probe', async () => {
  const f = fixture({ cancelAt: 100 });
  const result = await f.run();
  assert.equal(result.failure, 'OWNER_DISCONNECTED_OR_CANCELLED');
  assert.ok(f.events.includes('launch') && !f.events.includes('probe'));
});

for (const options of [{ hang: true }, { hang: true, cancelAt: 2100 }, { probeExit: 7 }]) {
  test('probe failure/disconnect/timeout always attempts restoration ' + JSON.stringify(options), async () => {
    const f = fixture(options);
    const result = await f.run();
    assert.equal(result.phase, 'aborted');
    assert.ok(f.events.includes('launch'));
    assert.equal(result.probeStopped, true);
    if (options.hang) assert.ok(f.events.includes('terminate-probe'));
  });
}

test('vendor auto-respawn aborts the probe and is not killed or duplicated', async () => {
  const f = fixture({ respawn: true });
  assert.equal((await f.run()).failure, 'RENDERER_OWNERSHIP_CHANGED');
  assert.ok(!f.events.includes('probe') && !f.events.includes('launch'));
  assert.equal(f.events.filter(e => e === 'stop').length, 1);
});

test('concurrent renderer during probe aborts only the owned probe', async () => {
  const f = fixture({ concurrent: true, hang: true });
  assert.equal((await f.run()).failure, 'RENDERER_OWNERSHIP_CHANGED');
  assert.ok(f.events.includes('terminate-probe') && !f.events.includes('launch'));
});

test('unresponsive renderer is never forcibly killed or duplicated', async () => {
  const f = fixture({ stuckRenderer: true });
  const result = await f.run();
  assert.equal(result.failure, 'RENDERER_STOP_TIMEOUT');
  assert.equal(result.recoveryFailure, 'ORIGINAL_RENDERER_DID_NOT_STOP');
  assert.ok(!f.events.includes('probe') && !f.events.includes('launch'));
});

for (const option of ['stuckProbe', 'changedProbeIdentity']) {
  test(option + ' preserves a recovery-blocked result despite renderer restoration', async () => {
    const f = fixture({ hang: true, [option]: true });
    const result = await f.run();
    assert.equal(result.phase, 'recovery-blocked');
    assert.equal(result.probeStopped, false);
    assert.ok(f.events.includes('launch'));
  });
}

test('probe-file change does not prevent restoration using separate recovery checks', async () => {
  const f = fixture({ changedProbe: true });
  assert.equal((await f.run()).failure, 'PROBE_FILE_CHANGED');
  assert.ok(f.events.includes('launch'));
});

test('journal failure during recovery still restores renderer', async () => {
  const f = fixture({ journalFailure: 'restoring' });
  assert.equal((await f.run()).phase, 'aborted');
  assert.ok(f.events.includes('launch'));
});

for (const option of ['wrongCredentials', 'failedLaunch', 'unstable', 'unsafeRecovery']) {
  test(option + ' never reports successful recovery', async () => {
    const f = fixture({ [option]: true });
    const result = await f.run();
    assert.equal(result.phase, 'recovery-blocked');
    assert.ok(result.recoveryFailure);
  });
}

test('multiple renderers are left untouched', async () => {
  const f = fixture();
  f.ops.list = () => [f.context.original, { ...f.context.original, identity: 'other' }];
  assert.equal((await f.run()).phase, 'aborted');
  assert.ok(!f.events.includes('stop') && !f.events.includes('launch'));
});

test('missing start acknowledgement leaves the original renderer untouched', async () => {
  const f = fixture();
  f.ops.ready = async () => { throw new TrialError('NO_START_ACK'); };
  assert.equal((await f.run()).failure, 'NO_START_ACK');
  assert.ok(!f.events.includes('stop') && !f.events.includes('probe') && !f.events.includes('launch'));
});

test('uncertain stop delivery still attempts recovery', async () => {
  const f = fixture();
  const stop = f.ops.stopRenderer;
  f.ops.stopRenderer = async original => { await stop(original); throw new Error('uncertain result'); };
  assert.equal((await f.run()).phase, 'aborted');
  assert.ok(f.events.includes('launch') && !f.events.includes('probe'));
});

test('journal failure after probe spawn does not orphan the owned probe', async () => {
  const f = fixture({ journalFailure: 'probing', hang: true });
  assert.equal((await f.run()).phase, 'aborted');
  assert.ok(f.events.includes('terminate-probe') && f.events.includes('launch'));
});

test('cancellation while recording start is rechecked before probe launch', async () => {
  const options = {};
  const f = fixture(options);
  const record = f.ops.record;
  f.ops.record = state => { record(state); if (state.phase === 'starting-probe') options.cancelImmediately = true; };
  assert.equal((await f.run()).failure, 'OWNER_DISCONNECTED_OR_CANCELLED');
  assert.ok(!f.events.includes('probe') && f.events.includes('launch'));
});

test('multiple renderers arising during a trial block recovery without another launch', async () => {
  const f = fixture({ hang: true });
  const list = f.ops.list;
  f.ops.list = () => f.events.includes('probe') ?
    [f.context.original, { ...f.context.original, identity: 'other' }] : list();
  const result = await f.run();
  assert.equal(result.recoveryFailure, 'MULTIPLE_RENDERERS_DURING_RECOVERY');
  assert.equal(result.phase, 'recovery-blocked');
  assert.ok(f.events.includes('terminate-probe') && !f.events.includes('launch'));
});

test('zero exit without verified native completion still aborts and restores', async () => {
  const f = fixture();
  const start = f.ops.startProbe;
  f.ops.startProbe = async () => ({ ...await start(), verifiedComplete: () => false });
  assert.equal((await f.run()).failure, 'PROBE_COMPLETION_UNVERIFIED');
  assert.ok(f.events.includes('launch'));
});

test('TV plans require content-addressed probe path, all file pins, and bounded duration', () => {
  const digest = 'a'.repeat(64);
  const plan = { mode: 'handover', durationMs: 1000, probeHash: digest,
    probe: '/var/local/alvidaa/graphics-probes/' + digest + '/probe',
    expected: Object.fromEntries([...Object.keys(FILES), 'preferences'].map(k => [k, digest])) };
  validateTVPlan(plan);
  for (const bad of [{ ...plan, probe: '/bin/sh' }, { ...plan, durationMs: 0 },
    { ...plan, durationMs: 30001 }, { ...plan, mode: 'exclusive' }, { ...plan, probeMode: 'visible' }, { ...plan, expected: {} }]) {
    assert.throws(() => validateTVPlan(bad));
  }
});
