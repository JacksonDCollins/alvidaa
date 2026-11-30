'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const cp = require('node:child_process');
const { once } = require('node:events');

async function until(check, milliseconds) {
  const deadline = Date.now() + milliseconds;
  while (!check()) {
    assert.ok(Date.now() < deadline, 'fixture timed out');
    await new Promise(resolve => setTimeout(resolve, 10));
  }
}

test('detached guardian restores after real owner IPC disconnect', { timeout: 12000 }, async t => {
  const directory = fs.mkdtempSync(path.join(os.tmpdir(), 'alvidaa-guardian-'));
  const child = cp.fork(path.join(__dirname, 'tests/disconnect-worker.cjs'), [directory], {
    detached: true, stdio: ['ignore', 'ignore', 'ignore', 'ipc'], execArgv: []
  });
  t.after(() => {
    if (child.exitCode === null && child.signalCode === null) child.kill('SIGTERM');
    fs.rmSync(directory, { recursive: true, force: true });
  });
  const [message] = await once(child, 'message');
  assert.equal(message, 'armed');
  child.send('start');
  await until(() => fs.existsSync(path.join(directory, 'stopped')), 3000);
  child.disconnect(); // The child must not need the initiating connection to recover.
  await until(() => child.exitCode !== null || child.signalCode !== null, 8000);
  assert.equal(child.exitCode, 0);
  assert.ok(fs.existsSync(path.join(directory, 'restored')));
  let state;
  try { state = JSON.parse(fs.readFileSync(path.join(directory, 'state.json'), 'utf8')); }
  catch { assert.fail('fixture did not leave valid final evidence'); }
  assert.equal(state.phase, 'aborted');
  assert.equal(state.failure, 'OWNER_DISCONNECTED_OR_CANCELLED');
  assert.equal(state.recoveryFailure, null);
  assert.equal(state.rendererIdentity, 'fixture-replacement');
});
