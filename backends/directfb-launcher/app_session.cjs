'use strict';
const assert = require('node:assert/strict');

// This controller never opens VIDAA Home. A native app owns display/input until
// the owned session receives an authenticated, generation-bound return intent.
// App/source state is NOT a return intent; neither is loss of observation.
async function runAppSession({native, runDisplay, signal, emit = () => {},
  wait = ms => new Promise(resolve => setTimeout(resolve, ms)),
  now = () => performance.now(), launchTimeoutMs = 15000}) {
  assert.ok(Number.isFinite(launchTimeoutMs) && launchTimeoutMs > 0);
  let phase = 'starting', selectedId = null, generation = 0, returnSequence = -1;
  assert.equal(typeof native.waitReturn, 'function', 'direct return route required');
  const change = async (next, detail = {}) => { phase = next; await emit({type:'app-session', phase, ...detail}); };
  const cancelled = () => assert.ok(!signal.aborted, 'session cancelled');
  function catalogue(entries) {
    assert.ok(Array.isArray(entries) && entries.length > 0 && entries.length <= 256, 'native catalogue unavailable');
    const ids = new Set();
    return entries.map(app => {
      assert.ok(app && typeof app.appId === 'string' && /^[A-Za-z0-9_.:-]{1,128}$/.test(app.appId) && !ids.has(app.appId), 'invalid native app identity');
      assert.ok(typeof app.appName === 'string' && app.appName.length > 0 && app.appName.length <= 256 && !/[\x00-\x1f\x7f]/.test(app.appName), 'invalid native app name');
      ids.add(app.appId);
      return Object.freeze({appId:app.appId, appName:app.appName});
    });
  }
  let revision = -1;
  async function observe() {
    cancelled();
    const state = await native.state(signal);
    cancelled();
    assert.ok(state && Number.isSafeInteger(state.revision) && state.revision > revision && state.fresh === true, 'native state is stale or unavailable');
    revision = state.revision;
    assert.ok((state.kind === 'app' && typeof state.appId === 'string' && state.appId.length > 0) ||
      (state.kind === 'source' && typeof state.sourceId === 'string' && state.sourceId.length > 0), 'invalid native state');
    return state;
  }
  try {
    while (!signal.aborted) {
      const apps = catalogue(await native.catalogue(signal));
      cancelled();
      let prepared = null, preparation = null, displayOpen = true;
      const prepare = appId => {
        assert.ok(displayOpen && !preparation, 'selection already pending or display closed');
        assert.ok(apps.some(app => app.appId === appId), 'selection is not in native catalogue');
        preparation = (async () => {
          cancelled();
          const ticket = await native.prepare(appId, signal);
          cancelled();
          assert.ok(displayOpen, 'display closed before admission');
          assert.ok(ticket && ticket.appId === appId, 'native admission failed');
          prepared = {appId, ticket};
          return true;
        })();
        // Keep a failed asynchronous admission observed even if display teardown
        // fails first; the original promise is still awaited before any launch.
        preparation.catch(() => {});
        return preparation;
      };
      await change('launcher', {generation:++generation});
      let display;
      try { display = await runDisplay({apps, selectedId, prepare, signal}); }
      finally { displayOpen = false; }
      // Never start another display or submit a native launch after ambiguous
      // teardown. The display adapter must include the guardian's final result.
      assert.ok(display?.phase === 'completed' && display.status?.closed === true &&
        display.status.done?.cleanup === true && display.status.done.result === 0 &&
        !display.recoveryFailure, 'display ownership was not released');
      if (preparation) await preparation;
      cancelled();
      if (display.selection === null) { await change('stopped'); return {phase}; }
      assert.ok(prepared && display.selection === prepared.appId, 'unprepared native selection');
      selectedId = prepared.appId;
      // Establish the observer revision before launch. It is not a Home check.
      await observe();
      await change('launching', {appId:selectedId});
      // Exactly one submission. A timeout/rejection must never replay a launch.
      assert.notEqual(await native.launch(prepared.ticket, signal), false, 'native launch rejected');
      cancelled();
      await change('launch-submitted', {appId:selectedId});
      const started = now();
      let entered = false;
      for (;;) {
        const state = await observe();
        if (state.kind === 'app') {
          assert.equal(state.appId, selectedId, 'another native app took control');
          entered = true;
          await change('native', {appId:selectedId});
          break;
        }
        assert.ok(entered || now() - started <= launchTimeoutMs, 'native activation not observed');
        await wait(250);
      }
      const intent = await native.waitReturn({generation, appId:selectedId, signal});
      cancelled();
      assert.ok(intent?.kind === 'return' && intent.fresh === true && intent.appId === selectedId && intent.generation === generation &&
        Number.isSafeInteger(intent.sequence) && intent.sequence > returnSequence &&
        ['owned-key-route','owned-app-exit-route'].includes(intent.source), 'direct return intent unverified');
      returnSequence = intent.sequence;
      await change('returning');
    }
    await change('stopped');
    return {phase};
  } catch (error) {
    // Leave the native app alone on observation failure/cancellation. No Home
    // command, guessed PID signal, replacement display, or uncertain replay.
    await change(signal.aborted ? 'stopped' : 'blocked', {failure:error.message});
    return {phase, failure:error.message};
  }
}
module.exports = {runAppSession};
