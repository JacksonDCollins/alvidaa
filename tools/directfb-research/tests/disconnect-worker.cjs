'use strict';
// Host-only IPC fixture: renderer/probe actions are in-memory doubles, never TV actions.
const fs = require('node:fs');
const path = require('node:path');
const { supervise } = require('../supervisor.cjs');
const directory = process.argv[2];
const original = { identity: 'fixture-original', credentials: 'fixture-credentials' };
let engines = [original], cancelled = false;
process.on('disconnect', () => { cancelled = true; });
const wait = ms => new Promise(resolve => setTimeout(resolve, ms));
const record = state => fs.writeFileSync(path.join(directory, 'state.json'), JSON.stringify(state));
(async () => {
  const result = await supervise({
    now: () => Number(process.hrtime.bigint() / 1000000n), wait,
    list: () => engines,
    verify() {}, verifyRecovery() {}, record,
    ready: () => new Promise(resolve => {
      process.once('message', message => { if (message === 'start') resolve(); });
      process.send('armed');
    }),
    stopRenderer() {
      engines = [];
      fs.writeFileSync(path.join(directory, 'stopped'), 'fixture only');
    },
    launchRenderer() {
      engines = [{ identity: 'fixture-replacement', credentials: original.credentials }];
      fs.writeFileSync(path.join(directory, 'restored'), 'fixture only');
    },
    startProbe() { throw new Error('owner should disconnect before this'); }
  }, { original }, { mode: 'handover', durationMs: 1000 }, () => cancelled);
  record(result);
  if (process.connected) process.disconnect();
})().catch(() => { process.exitCode = 1; if (process.connected) process.disconnect(); });
