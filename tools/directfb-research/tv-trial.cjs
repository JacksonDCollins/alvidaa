#!/usr/bin/env node
'use strict';
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const crypto = require('node:crypto');
const cp = require('node:child_process');
const { supervise, validatePlan, TrialError } = require('./supervisor.cjs');
const { nativeReport, vendorDumpReport } = require('./native-report.cjs');
const { processes, captureContext, vendorOps } = require('../launcher-host/stock-ui-restart.cjs');

const ROOT = '/var/local/alvidaa/graphics-trials';
const LOCK = ROOT + '/active';
const FILES = Object.freeze({
  home: '/APPS/channelA/operation-ui/apps/launcher/js/app.js',
  bootstrap: '/APPS/installer.ipk',
  startgui: '/opt/hisenseUI/startgui.sh',
  secureExec: '/usr/local/bin/secure_exec',
  renderer: '/opt/hisenseUI/bin/hisenseUI',
  directfb: '/mslib/libdirectfb-1.4.so.0.2.0',
  fusion: '/vendor/lib/directfb/libfusion-1.4.so.0.2.0',
  wm: '/vendor/lib/directfb/directfb-1.4-0/wm/libdirectfbwm_default.so',
  direct: '/vendor/lib/directfb/libdirect-1.4.so.0.2.0',
  configuration: '/config/directfbrc'
});
const hash = data => crypto.createHash('sha256').update(data).digest('hex');
const wait = ms => new Promise(resolve => setTimeout(resolve, ms));
function jsonFile(file) {
  try {
    assert.ok(fs.statSync(file).size <= 1024 * 1024);
    return JSON.parse(fs.readFileSync(file, 'utf8'));
  } catch { throw new TrialError('INVALID_OR_UNREADABLE_JSON'); }
}

function validateTVPlan(plan) {
  validatePlan(plan);
  assert.ok(['attach-only', 'invisible-window', 'colour-window', 'vendor-dump', 'egl-query', 'egl-display'].includes(plan.probeMode ?? 'attach-only'));
  if (['egl-query', 'egl-display'].includes(plan.probeMode)) {
    assert.equal(plan.mode, 'coexist');
    assert.equal(plan.durationMs, 5000);
    for (const name of ['egl', 'mali']) assert.match(plan.expected?.[name] || '', /^[a-f0-9]{64}$/);
  }
  if (plan.eglProfile !== undefined) assert.equal(plan.probeMode, 'egl-display');
  if (plan.probeMode === 'egl-display') {
    assert.ok(['display', 'fbo'].includes(plan.eglProfile ?? 'display'));
    if (plan.eglProfile === 'fbo') assert.match(plan.expected?.gles || '', /^[a-f0-9]{64}$/);
  }
  if (plan.probeMode === 'vendor-dump') {
    assert.equal(plan.mode, 'coexist');
    assert.equal(plan.durationMs, 5000);
    assert.match(plan.expected?.vendorDirectfb || '', /^[a-f0-9]{64}$/);
  }
  if (plan.probeMode === 'colour-window') {
    assert.equal(plan.mode, 'coexist');
    const profile = plan.colourProfile ?? 'small';
    assert.ok(['small', 'large', 'capture'].includes(profile));
    assert.equal(plan.durationMs, { small: 5000, large: 15000, capture: 30000 }[profile]);
  }
  assert.match(plan.probeHash || '', /^[a-f0-9]{64}$/);
  assert.equal(plan.probe, '/var/local/alvidaa/graphics-probes/' + plan.probeHash + '/probe');
  for (const name of [...Object.keys(FILES), 'preferences']) {
    assert.match(plan.expected?.[name] || '', /^[a-f0-9]{64}$/);
  }
}
function verifyFiles(plan) {
  for (const [name, file] of Object.entries(FILES)) {
    if (hash(fs.readFileSync(file)) !== plan.expected[name]) throw new TrialError('RECOVERY_FILE_CHANGED');
  }
}
function verifyExecutable(data) {
  if (data.length < 52 || !data.subarray(0, 7).equals(Buffer.from([127, 69, 76, 70, 1, 1, 1])) ||
      ![2, 3].includes(data.readUInt16LE(16)) || data.readUInt16LE(18) !== 40 ||
      data.readUInt32LE(20) !== 1 || (data.readUInt32LE(36) >>> 24) !== 5 ||
      !(data.readUInt32LE(36) & 0x400) || (data.readUInt32LE(36) & 0x200)) {
    throw new TrialError('PROBE_NOT_ARMHF_EXECUTABLE');
  }
}
function verifyTrial(plan) {
  verifyFiles(plan);
  const context = jsonFile('/APPS/free-my-tv/context.json');
  if (typeof context.prefs !== 'string' || hash(context.prefs) !== plan.expected.preferences) {
    throw new TrialError('PREFERENCES_CHANGED');
  }
  const space = fs.statfsSync('/APPS');
  // Leave journal headroom above the immutable 64 MiB TV reserve.
  if (space.bavail * space.bsize < 65 * 1024 * 1024) throw new TrialError('SPACE_RESERVE');
  const stat = fs.lstatSync(plan.probe);
  if (!stat.isFile() || stat.uid !== 0 || (stat.mode & 0o022) || !(stat.mode & 0o100) ||
      fs.realpathSync(plan.probe) !== plan.probe) throw new TrialError('PROBE_FILE_CHANGED');
  const binary = fs.readFileSync(plan.probe);
  if (hash(binary) !== plan.probeHash) throw new TrialError('PROBE_FILE_CHANGED');
  verifyExecutable(binary);
  if (['egl-query', 'egl-display'].includes(plan.probeMode)) {
    const egl = '/vendor/lib/libEGL.so';
    assert.equal(fs.realpathSync(egl), egl);
    assert.equal(hash(fs.readFileSync(egl)), plan.expected.egl);
    const dirs = ['/vendor/lib/directfb', '/mslib', '/vendor/lib', '/usr/local/lib', '/lib', '/basic/lib'];
    const directory = dirs.find(dir => fs.existsSync(dir + '/libmali.so.0'));
    assert.ok(directory, 'Mali loader dependency missing');
    const mali = directory + '/libmali.so.0';
    assert.equal(fs.realpathSync(mali), '/vendor/lib/libmali.so');
    assert.equal(hash(fs.readFileSync(mali)), plan.expected.mali);
    if (plan.eglProfile === 'fbo') {
      const gles = '/vendor/lib/libGLESv2.so';
      assert.equal(fs.realpathSync(gles), gles);
      assert.equal(hash(fs.readFileSync(gles)), plan.expected.gles);
    }
  }
}
function identity(pid) {
  try {
    const text = fs.readFileSync('/proc/' + pid + '/stat', 'utf8');
    return pid + ':' + text.slice(text.lastIndexOf(')') + 2).split(' ')[19];
  } catch (error) {
    if (['ENOENT', 'ESRCH'].includes(error.code)) return null;
    throw error;
  }
}
function privateDirectory(directory) {
  fs.mkdirSync(directory, { recursive: true, mode: 0o700 });
  const stat = fs.lstatSync(directory);
  assert.ok(stat.isDirectory() && !stat.isSymbolicLink() && stat.uid === 0 && !(stat.mode & 0o077));
  assert.equal(fs.realpathSync(directory), directory);
}
function makeJournal() {
  privateDirectory(ROOT);
  fs.mkdirSync(LOCK, { mode: 0o700 }); // Never steal a stale or concurrent trial lock.
  const directory = fs.mkdtempSync(ROOT + '/trial-');
  fs.chmodSync(directory, 0o700);
  fs.writeFileSync(LOCK + '/owner.json', JSON.stringify({ pid: process.pid, identity: identity(process.pid), directory }),
    { mode: 0o600, flag: 'wx' });
  return {
    directory,
    record(state) {
      const file = directory + '/state.tmp';
      const fd = fs.openSync(file, 'w', 0o600);
      try { fs.writeFileSync(fd, JSON.stringify(state, null, 2)); fs.fsyncSync(fd); }
      finally { fs.closeSync(fd); }
      fs.renameSync(file, directory + '/state.json');
      const parent = fs.openSync(directory, 'r');
      try { fs.fsyncSync(parent); } finally { fs.closeSync(parent); }
    },
    release() {
      const owner = jsonFile(LOCK + '/owner.json');
      assert.equal(owner.identity, identity(process.pid));
      fs.unlinkSync(LOCK + '/owner.json');
      fs.rmdirSync(LOCK);
    }
  };
}
async function startProbe(plan, progress = () => {}) {
  verifyTrial(plan);
  const mode = plan.probeMode ?? 'attach-only';
  const vendor = mode === 'vendor-dump';
  if (vendor) {
    assert.equal(hash(fs.readFileSync('/usr/local/bin/dfbdump')), plan.probeHash);
    const library = '/vendor/lib/directfb/libdirectfb-1.4.so.0.2.0';
    assert.equal(hash(fs.readFileSync(library)), plan.expected.vendorDirectfb);
    for (const name of ['libdirectfb.so', 'libdirectfb-1.4.so.0']) {
      assert.equal(fs.realpathSync('/vendor/lib/directfb/' + name), library);
      for (const dir of ['/lib', '/vendor/lib/utopia', '/vendor/lib']) {
        assert.ok(!fs.existsSync(dir + '/' + name), 'unexpected legacy-RPATH shadow');
      }
    }
    for (const file of ['/config/directfbrc.probe', '/etc/directfbrc.probe', '/3rd/directfbrc']) {
      assert.ok(!fs.existsSync(file), 'unexpected additional configuration');
    }
  }
  const reports = vendor ? vendorDumpReport()
    : nativeReport({ 'attach-only': 1, 'invisible-window': 2, 'colour-window': 3, 'egl-query': 4, 'egl-display': 5 }[mode], plan.eglProfile);
  // No vendor tool switches: even -layer selects a mutating branch. Unknown
  // switches are silently ignored; NEVER use --runtime-check with dfbdump.
  const args = vendor ? ['--dfb:session=0,force-slave,no-init-layer,no-sighandler'] : ['--' + mode];
  const child = cp.spawn(plan.probe, args, {
    cwd: path.dirname(plan.probe), stdio: ['ignore', vendor ? 'pipe' : 'ignore', 'ignore', vendor ? 'ignore' : 'pipe'],
    env: { PATH: '/bin:/sbin:/usr/bin:/usr/sbin:/usr/local/bin',
      ALVIDAA_TRIAL_PARENT: String(process.pid),
      LD_LIBRARY_PATH: '/vendor/lib/directfb:/mslib:/vendor/lib:/usr/local/lib:/lib:/basic/lib' }
  });
  const spawned = new Promise((resolve, reject) => { child.once('spawn', resolve); child.once('error', reject); });
  let closed = false;
  const notified = new Set();
  const reportStream = child.stdio?.[vendor ? 1 : 3];
  if (reportStream) {
    reportStream.on('data', chunk => {
      reports.feed(chunk);
      if (!reports.state.invalid && !reports.state.firstFailure) {
        for (const stage of reports.state.colourStages ?? []) {
          if ((stage === 12 || stage === 13) && !notified.has(stage)) {
            notified.add(stage);
            // Capture notifications must never compromise guardian cleanup.
            try { progress({ type: 'probe-opacity', stage }); } catch { /* observer only */ }
          }
        }
      }
    });
    reportStream.on('error', () => { reports.state.invalid = true; });
  } else reports.state.invalid = true;
  child.once('close', () => { reports.finish(); closed = true; });
  await spawned;
  // Never lose a live child handle if /proc inspection fails after spawn.
  let owned = null;
  try { owned = identity(child.pid); } catch { /* Recovery will report the unverified child. */ }
  return {
    info: { pid: child.pid, identity: owned, executable: plan.probe, report: reports.state },
    alive: () => !closed,
    exitCode: () => child.exitCode,
    verifiedComplete: () => reports.complete(),
    terminate() {
      if (!owned || identity(child.pid) !== owned || fs.readlinkSync('/proc/' + child.pid + '/exe') !== plan.probe) {
        throw new TrialError('PROBE_IDENTITY_CHANGED');
      }
      child.kill('SIGTERM');
    }
  };
}
function receiveInitial() {
  return new Promise((resolve, reject) => {
    const timer = setTimeout(() => reject(new TrialError('NO_OWNER_CONTEXT')), 5000);
    process.once('message', message => { clearTimeout(timer); resolve(message); });
  });
}
async function worker() {
  assert.equal(process.getuid(), 0);
  assert.ok(process.send, 'worker requires private parent IPC');
  let cancelled = false;
  for (const signal of ['SIGTERM', 'SIGINT', 'SIGHUP']) process.on(signal, () => { cancelled = true; });
  process.on('disconnect', () => { cancelled = true; });
  const { plan, context } = await receiveInitial();
  validateTVPlan(plan);
  assert.ok(context?.original?.identity && context.env && typeof context.env === 'object');
  const journal = makeJournal();
  const vendor = vendorOps(context);
  const result = await supervise({
    now: () => Number(process.hrtime.bigint() / 1000000n), wait, list: processes,
    verify: () => verifyTrial(plan), verifyRecovery: () => verifyFiles(plan),
    record: state => journal.record({ ...state, mode: plan.mode, originalIdentity: context.original.identity }),
    ready: () => new Promise((resolve, reject) => {
      if (!process.connected || cancelled) return reject(new TrialError('OWNER_DISCONNECTED_OR_CANCELLED'));
      const timer = setTimeout(() => finish(new TrialError('NO_START_ACK')), 5000);
      function onMessage(message) { if (message?.type === 'start') finish(); }
      function onDisconnect() { finish(new TrialError('OWNER_DISCONNECTED_OR_CANCELLED')); }
      function finish(error) {
        clearTimeout(timer);
        process.off('message', onMessage);
        process.off('disconnect', onDisconnect);
        if (error) reject(error);
        else resolve();
      }
      process.on('message', onMessage);
      process.on('disconnect', onDisconnect);
      process.send({ type: 'armed', directory: journal.directory }, error => { if (error) finish(error); });
    }),
    stopRenderer: original => vendor.stop(original),
    launchRenderer: () => vendor.launch(),
    startProbe: () => startProbe(plan, message => {
      if (process.connected) process.send(message, () => {});
    })
  }, context, plan, () => cancelled);
  if (result.phase !== 'recovery-blocked') journal.release();
  if (process.connected) {
    await new Promise(resolve => process.send({ type: 'result', result, directory: journal.directory }, () => resolve()));
    if (process.connected) process.disconnect();
  }
  // A stuck probe must not keep this guardian alive indefinitely via ChildProcess handles.
  process.exit(result.phase === 'completed' ? 0 : 1);
}
async function launch(plan) {
  assert.equal(process.getuid(), 0, 'root TV SSH required');
  validateTVPlan(plan);
  verifyTrial(plan);
  const context = captureContext();
  const guardian = cp.fork(__filename, ['--worker'], {
    detached: true, stdio: ['ignore', 'ignore', 'ignore', 'ipc'], execArgv: []
  });
  return new Promise((resolve, reject) => {
    let finished = false;
    guardian.on('message', message => {
      if (message?.type === 'armed') {
        console.log(JSON.stringify({ phase: 'armed', journal: message.directory }));
        if (guardian.connected) guardian.send({ type: 'start' }, error => { if (error) reject(error); });
      }
      if (message?.type === 'probe-opacity' && [12, 13].includes(message.stage)) {
        console.log(JSON.stringify({ phase: 'probe-opacity', stage: message.stage }));
      }
      if (message?.type === 'result') { finished = true; resolve(message); }
    });
    guardian.once('error', reject);
    guardian.once('exit', () => { if (!finished) reject(new TrialError('GUARDIAN_EXITED_WITHOUT_RESULT')); });
    guardian.send({ plan, context }, error => { if (error) reject(error); });
  });
}
async function main() {
  if (process.argv[2] === '--worker' && process.argv.length === 3) return worker();
  assert.ok(process.argv.length === 5 && process.argv[2] === '--plan' && process.argv[4] === '--watching',
    'usage: tv-trial.cjs --plan private-plan.json --watching');
  // Owner termination closes IPC; the detached worker continues into restoration.
  for (const signal of ['SIGTERM', 'SIGINT', 'SIGHUP']) process.on(signal, () => process.exit(1));
  const plan = jsonFile(process.argv[3]);
  const message = await launch(plan);
  console.log(JSON.stringify(message));
  process.exitCode = message.result.phase === 'completed' ? 0 : 1;
}
if (require.main === module) main().catch(() => {
  console.error('Graphics trial failed; inspect the private trial journal.');
  if (process.connected) process.disconnect();
  process.exitCode = 1;
});
module.exports = { validateTVPlan, verifyExecutable, verifyFiles, verifyTrial, identity, FILES, launch, startProbe, makeJournal };
