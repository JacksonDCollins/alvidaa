'use strict';
// P1015's permitted Plex ads request only. Callers must separately establish
// current-generation browser/42 ownership before sending any response.
const fs = require('node:fs');
const CACHE = '/APPS/hisenseUI_applications/UI/vidaaAdsClientID';
function utf8(bytes) {
  // The TV's Node build has no ICU/fatal TextDecoder support.
  const value = bytes.toString('utf8');
  if (!Buffer.from(value, 'utf8').equals(bytes)) throw Error('invalid private UTF8');
  return value;
}
function unhex(value, maximum) {
  if (typeof value !== 'string' || value.length > maximum * 2 || !/^(?:[0-9a-f]{2})*$/.test(value)) throw Error('invalid private message');
  return utf8(Buffer.from(value, 'hex'));
}
function adsRequest(route, appId = '42') {
  if (route?.callback !== 'event' || unhex(route.a, 32) !== 'browser' || unhex(route.b, 32) !== 'launcher') return null;
  const raw = unhex(route.c, 4096);
  if (!raw.startsWith('{')) return null;
  let value;
  try { value = JSON.parse(raw); } catch { return null; }
  if (value.type !== 'APPMessage' || value.AppId !== appId || value.MsgType !== 'ads' ||
      value.action !== 'getAdsParameters' || value.pingType !== 3 ||
      value.msgCtx?.funcAds !== 'getAdsParameters') return null;
  if (typeof value.sessionId !== 'string' || !/^[a-zA-Z0-9-]{1,80}$/.test(value.sessionId) ||
      !value.msgCtx.args || typeof value.msgCtx.args.vidaaAppKey !== 'string' ||
      value.msgCtx.args.vidaaAppKey.length > 256) throw Error('unsupported ads request');
  return value;
}
function adsReply(request, records) {
  if (!Array.isArray(records) || records.some(row => !row || typeof row !== 'object' || Array.isArray(row))) throw Error('invalid ads cache');
  const data = records.filter(row => row.id === request.msgCtx.args.vidaaAppKey);
  const reply = JSON.stringify({ ...request, pingType: 4, DestAppID: request.AppId,
    cbkData: { resultCode: 0, errorCode: '', data } });
  if (Buffer.byteLength(reply) > 4096) throw Error('oversized ads reply');
  return reply;
}
function readAdsCache() {
  const fd = fs.openSync(CACHE, fs.constants.O_RDONLY | fs.constants.O_NOFOLLOW);
  try {
    const before = fs.fstatSync(fd);
    if (!before.isFile() || before.uid !== 311 || before.gid !== 311 ||
        (before.mode & 0o7777) !== 0o640 || before.size <= 0 || before.size > 65536) throw Error('unsupported ads cache');
    const bytes = fs.readFileSync(fd);
    const after = fs.fstatSync(fd), path = fs.lstatSync(CACHE);
    if (bytes.length !== before.size || after.size !== before.size || after.mtimeMs !== before.mtimeMs ||
        after.ctimeMs !== before.ctimeMs || path.dev !== before.dev || path.ino !== before.ino) throw Error('ads cache changed');
    return JSON.parse(utf8(bytes));
  } finally { fs.closeSync(fd); }
}
// The P1015 input list (native_source_contract.hpp physical()).
const EXIT_INPUTS = ['TV', 'AVS', 'HDMI1', 'HDMI2', 'HDMI3'];
// Normal Exit selects the current physical input read at exit time. The last
// source is the launcher (206), or that same physical input; anything else fails closed.
function exitProfile(route) {
  if (route?.callback !== 'exit-profile') return null;
  let last;
  try { last = JSON.parse(unhex(route.a, 512)); } catch { return null; }
  const input = unhex(route.b, 32), generation = unhex(route.c, 10);
  const supported = (last?.sourceType === 'launcher' && last.id === '206' && last.name === 'launcher') ||
    (last?.sourceType === 'physical' && last.id === input && typeof last.name === 'string');
  if (!/^[1-9][0-9]*$/.test(generation) || Number(generation) > 0xffffffff ||
      last?.type !== 'lastsource' || !supported || !EXIT_INPUTS.includes(input)) return null;
  return { generation: Number(generation), input };
}
function stoppedRoute(route, appId = '42') {
  if (route?.callback !== 'event' || unhex(route.a, 32) !== 'browser' || unhex(route.b, 32) !== 'launcher') return false;
  let value;
  try { value = JSON.parse(unhex(route.c, 1024)); } catch { return false; }
  return value?.type === 'AppStatus' && value.source === 'browser' && value.status === 'stopped' &&
    value.subAppId === appId && value.parentId === '206' && value.exitway === 'exitByApm';
}
// Only the observed P1015 Exit envelope; unrelated system keys stay untouched.
function exitKey(route) {
  if (route?.callback !== 'key') return 0;
  if (unhex(route.b, 10) !== '61538' || unhex(route.c, 32) !== '174,62976,761') return 0;
  const type = unhex(route.a, 2);
  return type === '1' ? 1 : type === '2' ? 2 : 0;
}
// Physical P1015 Home captured in both launcher and native/Plex phases.
function homeKey(route) {
  if (route?.callback !== 'key') return 0;
  if (unhex(route.b, 10) !== '61445' || unhex(route.c, 32) !== '102,63051,761') return 0;
  const type = unhex(route.a, 2);
  return type === '1' ? 1 : type === '2' ? 2 : 0;
}
// Opt-in reuse of the recovered browser envelope, NOT qualification that a new
// app uses it. Caller must qualify ads and stop/return semantics independently.
function createBrowserMessages({ appId, allowAds = false, readCache, readExitProfile }) {
  if (typeof appId !== 'string' || !/^[0-9]{1,16}$/.test(appId) || appId === '42' ||
      typeof allowAds !== 'boolean' || typeof readExitProfile !== 'function' ||
      (allowAds && typeof readCache !== 'function')) throw Error('unqualified browser messages');
  return Object.freeze({
    request(route) {
      const request = adsRequest(route, appId);
      if (request && !allowAds) throw Error('unqualified ads request');
      return request;
    },
    reply(request) {
      if (!allowAds || request?.AppId !== appId) throw Error('foreign ads reply');
      return adsReply(request, readCache());
    },
    exitProfile: readExitProfile,
    stoppedRoute: route => stoppedRoute(route, appId),
    exitKey, homeKey,
  });
}
// Log-safe shape of a private APM event the broker does not answer: identifier
// fields and key names only, never values (session IDs, app keys, tokens).
function privateSummary(route) {
  if (route?.callback !== 'event') return null;
  const name = v => typeof v === 'string' && /^[A-Za-z0-9_.-]{1,64}$/.test(v) ? v : (v === undefined ? undefined : '?');
  const keys = v => (v && typeof v === 'object' && !Array.isArray(v) ? Object.keys(v).slice(0, 64).map(name).sort() : undefined);
  let from, to, value;
  try { from = unhex(route.a, 32); to = unhex(route.b, 32); } catch { return { callback: 'event', decodable: false }; }
  try { value = JSON.parse(unhex(route.c, 4096)); } catch { return { from: name(from), to: name(to), json: false }; }
  return { from: name(from), to: name(to), json: true, type: name(value?.type), MsgType: name(value?.MsgType),
    action: name(value?.action), keys: keys(value), msgCtxKeys: keys(value?.msgCtx) };
}
module.exports = { adsRequest, adsReply, readAdsCache, exitProfile, stoppedRoute, exitKey, homeKey, createBrowserMessages, privateSummary };
