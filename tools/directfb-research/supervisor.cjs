'use strict';
// Process-independent policy. The TV adapter supplies all filesystem/process actions.
const assert = require('node:assert/strict');

class TrialError extends Error {
  constructor(code) { super(code); this.code = code; }
}
function requireState(condition, code) {
  if (!condition) throw new TrialError(code);
}
function errorCode(error) {
  return error instanceof TrialError ? error.code : 'IO_OR_ADAPTER_FAILURE';
}
function validatePlan(plan) {
  assert.ok(plan && ['coexist', 'handover'].includes(plan.mode), 'invalid trial mode');
  assert.ok(Number.isInteger(plan.durationMs) && plan.durationMs >= 100 && plan.durationMs <= 30000,
    'duration must be 100..30000 ms');
}

async function supervise(ops, context, plan, cancelled) {
  validatePlan(plan);
  const original = context.original;
  const result = { phase: 'preflight', failure: null, recoveryFailure: null, probeStopped: true };
  let armed = false;
  let probe = null;
  let stopRequested = false;
  const fail = error => { result.failure ||= errorCode(error); };
  const list = () => ops.list();
  const same = process => process.identity === original.identity && process.credentials === original.credentials;
  const checkOwner = () => requireState(!cancelled(), 'OWNER_DISCONNECTED_OR_CANCELLED');
  const checkEngine = expected => {
    const engines = list();
    requireState(expected === 'absent' ? engines.length === 0 : engines.length === 1 && same(engines[0]),
      'RENDERER_OWNERSHIP_CHANGED');
  };
  async function record(phase) {
    result.phase = phase;
    await ops.record({ ...result });
  }
  async function restore() {
    // Probe deletion or preference changes must not prevent renderer recovery.
    // Do not stop any replacement engine: a vendor auto-respawn belongs to the vendor.
    await ops.verifyRecovery();
    let engines = list();
    requireState(engines.length <= 1, 'MULTIPLE_RENDERERS_DURING_RECOVERY');
    if (!engines.length) {
      await ops.launchRenderer(context);
      const deadline = ops.now() + 30000;
      do {
        engines = list();
        if (engines.length) break;
        await ops.wait(200);
      } while (ops.now() < deadline);
    }
    requireState(engines.length === 1, 'RENDERER_NOT_RESTORED');
    const replacement = engines[0];
    requireState(replacement.credentials === original.credentials, 'RECOVERY_CREDENTIALS_CHANGED');
    if (stopRequested) requireState(replacement.identity !== original.identity, 'ORIGINAL_RENDERER_DID_NOT_STOP');
    const deadline = ops.now() + 3000;
    do {
      await ops.wait(200);
      engines = list();
      requireState(engines.length === 1 && engines[0].identity === replacement.identity &&
        engines[0].credentials === original.credentials, 'RESTORED_RENDERER_UNSTABLE');
    } while (ops.now() < deadline);
    result.rendererIdentity = replacement.identity;
  }
  try {
    checkOwner();
    checkEngine('original');
    await ops.verify();
    await record('armed'); // Durable evidence before any renderer mutation.
    armed = true;
    await ops.ready(); // Owner must acknowledge; disconnect or timeout aborts.
    checkOwner();
    await ops.verify();
    checkEngine('original');
    if (plan.mode === 'handover') {
      await record('stopping-renderer');
      checkOwner();
      checkEngine('original');
      stopRequested = true; // Set before signalling; uncertain delivery still requires recovery.
      await ops.stopRenderer(original);
      const deadline = ops.now() + 6000;
      while (list().some(process => process.identity === original.identity) && ops.now() < deadline) {
        checkOwner();
        await ops.wait(200);
      }
      requireState(!list().some(process => process.identity === original.identity), 'RENDERER_STOP_TIMEOUT');
      await ops.wait(2000); // Observe vendor auto-respawn before starting any experiment.
      checkOwner();
      checkEngine('absent');
    }
    await ops.verify();
    checkOwner();
    checkEngine(plan.mode === 'handover' ? 'absent' : 'original');
    await record('starting-probe');
    checkOwner();
    checkEngine(plan.mode === 'handover' ? 'absent' : 'original');
    probe = await ops.startProbe();
    result.probe = probe.info;
    await record('probing');
    const deadline = ops.now() + plan.durationMs;
    while (probe.alive()) {
      checkOwner();
      checkEngine(plan.mode === 'handover' ? 'absent' : 'original');
      requireState(ops.now() < deadline, 'PROBE_TIMEOUT');
      await ops.wait(100);
    }
    result.probeExit = probe.exitCode();
    requireState(result.probeExit === 0, 'PROBE_FAILED');
    requireState(!probe.verifiedComplete || probe.verifiedComplete(), 'PROBE_COMPLETION_UNVERIFIED');
  } catch (error) {
    fail(error);
  } finally {
    if (probe) {
      try {
        if (probe.alive()) await probe.terminate(); // Exact owned child only, SIGTERM; no broad kill.
        const deadline = ops.now() + 2000;
        while (probe.alive() && ops.now() < deadline) await ops.wait(100);
        result.probeStopped = !probe.alive();
        if (!result.probeStopped) fail(new TrialError('PROBE_DID_NOT_STOP'));
      } catch (error) {
        result.probeStopped = false;
        fail(error);
      }
    }
    if (armed) {
      try { await record('restoring'); } catch (error) { fail(error); }
      // Journal/owner/probe failure must never skip the renderer restoration attempt.
      try { await restore(); } catch (error) { result.recoveryFailure = errorCode(error); }
    }
    result.phase = result.recoveryFailure || !result.probeStopped ? 'recovery-blocked' :
      result.failure ? 'aborted' : 'completed';
    try { await ops.record({ ...result }); } catch (error) {
      fail(error);
      result.phase = 'recovery-blocked';
    }
  }
  return result;
}
module.exports = { supervise, validatePlan, TrialError };
