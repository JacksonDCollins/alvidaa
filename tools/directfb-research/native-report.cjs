'use strict';
// Fixed 16-byte little-endian packets from the native probe's dedicated fd 3.
function nativeReport(expectedMode, eglProfile = 'display') {
  if (expectedMode === 5 && !['display', 'fbo'].includes(eglProfile)) throw new Error('Unknown EGL profile');
  const state = { invalid: false, last: null, firstFailure: null };
  if (expectedMode === 3) state.colourStages = [];
  if (expectedMode === 4) state.eglQuery = {};
  if (expectedMode === 5) state.eglDisplay = {};
  let displayDone = false, displayReleased = false;
  let pending = Buffer.alloc(0), total = 0, ended = false, colourPhase = 0, queryDone = false;
  return {
    state,
    feed(chunk) {
      total += chunk.length;
      if (total > 4096 || ended) { state.invalid = true; pending = Buffer.alloc(0); return; }
      pending = Buffer.concat([pending, chunk]);
      while (pending.length >= 16) {
        const magic = pending.readUInt32LE(0);
        const stage = pending.readInt32LE(4), status = pending.readInt32LE(8), mode = pending.readInt32LE(12);
        pending = pending.subarray(16);
        if (magic === 0x414c5649 && expectedMode === 5) {
          const names = {1: 'clientFlags', 5: 'major', 6: 'minor', 7: 'flags', 8: 'error', 9: 'operation'};
          if (eglProfile === 'fbo') Object.assign(names, {10: 'fboFlags', 11: 'glVersion', 12: 'fboOperation'});
          const valid = mode === 5 && !displayDone && Object.prototype.hasOwnProperty.call(names, stage) && status >= 0
            && (![1, 7].includes(stage) || status <= 15) && (![5, 6].includes(stage) || status <= 16)
            && (stage !== 9 || status <= 10) && (stage !== 8 || (status >= 0x3000 && status <= 0x30ff))
            && (stage !== 10 || status <= 63) && (stage !== 11 || status <= 399) && (stage !== 12 || status <= 14);
          if (!valid || Object.prototype.hasOwnProperty.call(state.eglDisplay, names[stage])) state.invalid = true;
          else state.eglDisplay[names[stage]] = status;
          continue;
        }
        if (magic === 0x414c5649) {
          const names = [null, 'clientFlags', 'queryError', 'queryNull', 'extensionLength'];
          const valid = expectedMode === 4 && mode === 4 && !queryDone && stage >= 1 && stage <= 4
            && status >= 0 && (stage !== 1 || status <= 15)
            && (stage !== 2 || (status >= 0x3000 && status <= 0x30ff))
            && (stage !== 3 || status <= 1) && (stage !== 4 || status < 16384);
          if (!valid || Object.prototype.hasOwnProperty.call(state.eglQuery, names[stage])) state.invalid = true;
          else state.eglQuery[names[stage]] = status;
          continue;
        }
        const validStage = expectedMode === 5 ? [1, 2, 3, 4, 6, 7, 8, 9, 10, 15].includes(stage)
          : expectedMode === 4 ? [7, 8, 9, 10, 14].includes(stage)
          : stage >= 1 && stage <= (expectedMode === 3 ? 13 : 10);
        if (magic !== 0x414c5644 || !validStage || mode !== expectedMode) {
          state.invalid = true;
          continue;
        }
        if (expectedMode === 3 && stage >= 11 && status === 0) {
          if (stage !== 11 + colourPhase) state.invalid = true;
          else { colourPhase++; state.colourStages.push(stage); }
        }
        if (expectedMode === 4 && stage === 14 && status === 0) {
          const q = state.eglQuery;
          if (queryDone || Object.keys(q).length !== 4
              || (q.queryNull && q.extensionLength !== 0)
              || ((q.queryNull || q.queryError !== 0x3000) && (q.clientFlags & 7))) state.invalid = true;
          queryDone = true;
        }
        if (expectedMode === 5 && stage === 15) {
          const q = state.eglDisplay;
          const hasFbo = Object.prototype.hasOwnProperty.call(q, 'fboFlags');
          if (displayDone || Object.keys(q).length !== (hasFbo ? 9 : 6)) state.invalid = true;
          if (status === 0 && (q.major < 1 || q.error !== 0x3000 || (q.clientFlags & 14) !== 14)) state.invalid = true;
          if (status === 0 && (eglProfile === 'fbo'
              ? q.operation !== 10 || q.fboFlags !== 63 || q.glVersion < 301 || q.fboOperation !== 11
              : q.operation !== 6)) state.invalid = true;
          displayDone = true;
        }
        if (expectedMode === 5 && stage === 6 && status === 0) {
          if (!displayDone || displayReleased) state.invalid = true;
          displayReleased = true;
        }
        state.last = { stage, status, mode };
        if (status !== 0 && !state.firstFailure) state.firstFailure = state.last;
      }
    },
    finish() { ended = true; if (pending.length) state.invalid = true; },
    complete() { return ended && !state.invalid && !state.firstFailure && state.last?.stage === 7 && state.last.status === 0 && (expectedMode !== 3 || colourPhase === 3) && (expectedMode !== 4 || queryDone) && (expectedMode !== 5 || (displayDone && displayReleased)); }
  };
}
// Vendor metadata is not the native fd-3 protocol or proof of explicit root Release.
// The supervisor separately requires exit 0 and checks post-trial process ownership.
function vendorDumpReport() {
  const state = { kind: 'vendor-metadata', nativeReleaseVerified: false,
    invalid: false, bytes: 0, output: '' };
  let ended = false;
  return {
    state,
    feed(chunk) {
      state.bytes += chunk.length;
      if (ended || state.bytes > 262144) { state.invalid = true; return; }
      state.output += chunk.toString('utf8');
    },
    finish() { ended = true; },
    complete() {
      return ended && !state.invalid && /DirectFB uptime:/.test(state.output)
        && /Contexts of Layer \d+/.test(state.output);
    }
  };
}
module.exports = { nativeReport, vendorDumpReport };
