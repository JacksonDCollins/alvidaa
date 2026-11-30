'use strict';
// Classification recovered from P1015 hisenseUI/static/js/537.js, class ot.
// Classification is NOT admission: there are deliberately no installed profiles.
const ENGINES = Object.freeze({
  93: Object.freeze({ type: 'netrange', resolution: '720P' }),
  95: Object.freeze({ type: 'opera', resolution: '720P' }),
  97: Object.freeze({ type: 'hbbtv', resolution: '720P' }),
  98: Object.freeze({ type: 'store', resolution: '720P' }),
  99: Object.freeze({ type: 'store', resolution: '1080P' }),
  100: Object.freeze({ type: 'hibrowser', resolution: '1080P' }),
  101: Object.freeze({ type: 'oppapp', resolution: '' }),
  102: Object.freeze({ type: 'googleassistant', resolution: '' }),
});
// At()/it() dispatch these away from the third-party browser class. In
// particular YouTube3 is native, even if a mutable tile claims storeType98.
const NON_BROWSER_IDS = new Set(['1', '2', '3', '4', '16', '38', '188', '190', '193',
  '2105', '2359', '165', '364', '365', '370', '44', '34', '206', '369', '1724', '391']);
// Native families started from the launcher bar (finding 142; same table as
// native_browser_profile.hpp native_family). sourceName: the family name the TV
// reports as the current source. recordUrl: stock sends the AllAppsData record url
// (Prime, Kids, YouTube TV, Freevee); YouTube 3 and Netflix 1 send fixed urls.
// Vudu 4, Google Play Movies 188, TV Browser 16, EPOS 190, Yeelight 2359 and the
// system IDs stay refused: dead, crashing on an empty url, or hisenseUI pages.
const NATIVE_FAMILIES = Object.freeze({
  1: Object.freeze({ sourceName: 'netflix', recordUrl: false }),
  2: Object.freeze({ sourceName: 'amazon', recordUrl: true }),
  3: Object.freeze({ sourceName: 'youtube', recordUrl: false }),
  38: Object.freeze({ sourceName: 'youtube_kids', recordUrl: true }),
  193: Object.freeze({ sourceName: 'youtube_tv', recordUrl: true }),
  2105: Object.freeze({ sourceName: 'freevee', recordUrl: true }),
});
const nativeFamily = appId => typeof appId === 'string' && Object.prototype.hasOwnProperty.call(NATIVE_FAMILIES, appId) ? NATIVE_FAMILIES[appId] : null;
const profiles = new WeakSet();
// Call ONLY from trusted integration code after firmware/profile/return-contract
// qualification. Do not deserialize this capability from AllAppsData or IPC.
function createAppProfile({ appId, url, storeType, profileSha256, verify, messages,
  ownedReturnContract }) {
  if (typeof appId !== 'string' || !/^[0-9]{1,16}$/.test(appId) || (appId === '42' || NON_BROWSER_IDS.has(appId)) ||
      typeof url !== 'string' || url.length > 2048 || !/^https:\/\/[^\s]+$/.test(url) ||
      !Number.isInteger(storeType) || !Object.prototype.hasOwnProperty.call(ENGINES, storeType) ||
      typeof profileSha256 !== 'string' || !/^[a-f0-9]{64}$/.test(profileSha256) ||
      typeof verify !== 'function' || ownedReturnContract !== 'source-switch-owned-v1' ||
      !messages || ['request', 'reply', 'exitProfile', 'stoppedRoute'].some(k => typeof messages[k] !== 'function')) {
    throw Error('unqualified app profile');
  }
  const profile = Object.freeze({ route: `app:${appId}`, appId, url, storeType,
    engine: ENGINES[storeType], sourceName: 'browser', profileSha256,
    ownedReturnContract, verify, messages: Object.freeze({ ...messages }) });
  profiles.add(profile);
  return profile;
}
function isAppProfile(profile) { return profiles.has(profile); }
// Evidence must be freshly sampled by the trusted model adapter in the SAME
// generation/revision as the getters. No prompts are implemented: deny instead.
function appPolicyAllows(profile, row) {
  const p = row.appPolicy;
  return isAppProfile(profile) && !!p && p.route === profile.route &&
    p.generation === row.generation && p.revision === row.revision &&
    p.profileSha256 === profile.profileSha256 &&
    ['privacy', 'consent', 'resources', 'ownership', 'profile'].every(k => p[k] === true);
}
// Conservative profile resolution supported here: one exact runtime identity,
// unpackaged, no downloads/index override/package override, no writable shadow.
// This is only one input to verify(); it does not pin or read the files itself.
function profileMetadataMatches(profile, catalogue, index, packages, shadowsAbsent) {
  if (!isAppProfile(profile) || shadowsAbsent !== true ||
      !Array.isArray(catalogue?.columns?.[0]?.tiles) || !Array.isArray(index) || !Array.isArray(packages)) return false;
  const matches = catalogue.columns[0].tiles.filter(t => String(t?.appInfo?.unifiedAppName) === profile.appId);
  if (matches.length !== 1) return false;
  const app = matches[0].appInfo;
  return app.url === profile.url && app.openMode === String(profile.storeType) &&
    app.packaged === 0 && app.configUrlDownload === 0 &&
    !index.some(row => !row || typeof row !== 'object' || Array.isArray(row) || String(row.appId) === profile.appId) &&
    !packages.some(row => !row || typeof row !== 'object' || Array.isArray(row) || String(row.AppId) === profile.appId);
}
// Catalog browser apps at the stock-VIDAA bar (finding 138): stock class ot sends
// the AllAppsData url/openMode plus the app's installed config file, unpinned.
// Only the unpackaged, non-downloaded-config case is reproduced; anything else
// (package, appconfig index entry, config shadow) uses a request we do not know.
const CATALOG = '/APPS/hisenseUI_applications/UI/launcher/AllAppsData';
const CONFIG_INDEX = '/APPS/hisenseUI_shared_data/appconfig/appconfig_index.json';
const PACKAGES = '/APPS/pkgs/appinfo.json';
const configPath = appId => `/opt/webengine/configs/${appId}_config.json`;
const configShadows = appId => [`/APPS/hisenseUI_shared_data/appconfig/${appId}_config.json`,
  `/APPS/phoenix_common/configs/${appId}_config.json`];
const WEBENGINE_UID = 313;
function catalogAppId(appId) {
  return typeof appId === 'string' && /^[1-9][0-9]{0,15}$/.test(appId) && appId !== '42' && !NON_BROWSER_IDS.has(appId);
}
// Pure: the launch fields of one AllAppsData tile, or null when stock would use
// a different request (or none) for it.
function browserLaunchFields(catalogue, index, packages, appId) {
  if (!catalogAppId(appId) || !Array.isArray(catalogue?.columns?.[0]?.tiles) || !Array.isArray(index) || !Array.isArray(packages)) return null;
  const matches = catalogue.columns[0].tiles.filter(t => String(t?.appInfo?.unifiedAppName) === appId);
  if (matches.length !== 1) return null;
  const app = matches[0].appInfo, storeType = Number(app.openMode);
  if (typeof app.url !== 'string' || app.url.length > 2048 || !/^https:\/\/[\x21-\x7e]+$/.test(app.url) ||
      !['string', 'number'].includes(typeof app.openMode) || String(storeType) !== String(app.openMode) ||
      !Object.prototype.hasOwnProperty.call(ENGINES, storeType) ||
      ![0, '0'].includes(app.packaged) || ![0, '0'].includes(app.configUrlDownload) ||
      index.some(row => !row || typeof row !== 'object' || String(row.appId) === appId) ||
      packages.some(row => !row || typeof row !== 'object' || String(row.AppId) === appId)) return null;
  return Object.freeze({ appId, url: app.url, storeType });
}
// Pure: launch fields of a native family tile present in AllAppsData. No config
// file exists or is read for natives; no account data is involved.
function nativeLaunchFields(catalogue, appId) {
  const family = nativeFamily(appId);
  if (!family || !Array.isArray(catalogue?.columns?.[0]?.tiles)) return null;
  const matches = catalogue.columns[0].tiles.filter(t => String(t?.appInfo?.unifiedAppName) === appId);
  if (matches.length !== 1) return null;
  let url = '';
  if (family.recordUrl) {
    url = matches[0].appInfo.url ?? '';
    if (typeof url !== 'string' || url.length > 2048 || !/^[\x20-\x7e]*$/.test(url)) return null;
  }
  return Object.freeze({ appId, native: true, sourceName: family.sourceName, url });
}
function createBrowserApps({ fs = require('node:fs') } = {}) {
  const readJson = path => {
    const fd = fs.openSync(path, fs.constants.O_RDONLY | fs.constants.O_NOFOLLOW | fs.constants.O_NONBLOCK);
    try {
      const before = fs.fstatSync(fd);
      if (!before.isFile() || (before.mode & 0o002) || before.size <= 0 || before.size > 1048576) throw Error('unsupported catalog input');
      const bytes = fs.readFileSync(fd), after = fs.fstatSync(fd);
      if (bytes.length !== before.size || ['ino', 'size', 'mtimeMs', 'ctimeMs'].some(k => after[k] !== before[k])) throw Error('catalog input changed');
      return JSON.parse(bytes.toString('utf8'));
    } finally { fs.closeSync(fd); }
  };
  // Regular file owned by root or the webengine UID, not group/world writable.
  const configUsable = st => st.isFile() && [0, WEBENGINE_UID].includes(st.uid) && !(st.mode & 0o022) && st.size > 0 && st.size <= 10240;
  const shadowsAbsent = appId => configShadows(appId).every(path => {
    try { fs.lstatSync(path); return false; } catch (error) { return error.code === 'ENOENT'; }
  });
  const configPresent = appId => { try { return configUsable(fs.lstatSync(configPath(appId))); } catch { return false; } };
  const eligible = (fields) => !!fields && shadowsAbsent(fields.appId) && configPresent(fields.appId);
  const resolveFrom = (catalogue, appId) => {
    const fields = browserLaunchFields(catalogue, readJson(CONFIG_INDEX), readJson(PACKAGES), appId);
    return eligible(fields) ? fields : null;
  };
  return Object.freeze({
    // Admission-time resolution. Null denies; it never falls back to a guess.
    resolve(appId) {
      try {
        if (nativeFamily(appId)) return nativeLaunchFields(readJson(CATALOG), appId);
        return catalogAppId(appId) ? resolveFrom(readJson(CATALOG), appId) : null;
      } catch { return null; }
    },
    // Catalog publication marker only; the broker resolves again at admission.
    launchable(catalogue) {
      const out = new Set();
      try {
        const index = readJson(CONFIG_INDEX), packages = readJson(PACKAGES);
        for (const tile of catalogue?.columns?.[0]?.tiles ?? []) {
          const appId = String(tile?.appInfo?.unifiedAppName);
          if (nativeLaunchFields(catalogue, appId) || eligible(browserLaunchFields(catalogue, index, packages, appId))) out.add(appId);
        }
      } catch { out.clear(); }
      return out;
    },
    // Launch time: re-resolve (must equal the admitted fields) and read the
    // config now, O_NOFOLLOW and size-bounded. Throws instead of guessing.
    launchFields(admitted) {
      const fields = this.resolve(admitted?.appId);
      if (admitted?.native) {
        if (!fields?.native || fields.url !== admitted.url) throw Error('native app changed');
        return fields;
      }
      if (!fields || fields.url !== admitted.url || fields.storeType !== admitted.storeType) throw Error('catalog app changed');
      const fd = fs.openSync(configPath(fields.appId), fs.constants.O_RDONLY | fs.constants.O_NOFOLLOW | fs.constants.O_NONBLOCK);
      let config;
      try {
        const before = fs.fstatSync(fd);
        if (!configUsable(before)) throw Error('unsupported app config');
        const bytes = fs.readFileSync(fd), after = fs.fstatSync(fd);
        if (bytes.length !== before.size || ['ino', 'size', 'mtimeMs', 'ctimeMs'].some(k => after[k] !== before[k])) throw Error('app config changed');
        // The TV's Node build has no ICU/fatal TextDecoder support.
        config = bytes.toString('utf8');
        if (!Buffer.from(config, 'utf8').equals(bytes) || config.includes('\0')) throw Error('invalid app config');
      } finally { fs.closeSync(fd); }
      // 537.js: isGameApp = !!parseJSON(AppConfigs).isGameApplication; parse failure stays false.
      let isGameApp = false;
      try { isGameApp = !!JSON.parse(config)?.isGameApplication; } catch { isGameApp = false; }
      return Object.freeze({ ...fields, config, isGameApp });
    },
  });
}
module.exports = { ENGINES, createAppProfile, isAppProfile, appPolicyAllows, profileMetadataMatches,
  catalogAppId, browserLaunchFields, createBrowserApps, NATIVE_FAMILIES, nativeFamily, nativeLaunchFields };
