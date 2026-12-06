'use strict';
// P1015-only static admission inputs. This does not grant launcher ownership,
// replace live native policy checks, submit an action, or attest a return.
const fs = require('node:fs');
const crypto = require('node:crypto');
const URL = 'https://app.plex.tv/tv-vidaa';
const PROFILE = '/opt/webengine/configs/42_config.json';
const PINS = Object.freeze({
  '/APPS/channelA/hisenseUI/static/js/537.js': 'a32da977444d521a7b4c81ea1fac0a5c859468d6db059d26f755d4c5549e1e48',
  '/APPS/channelA/hisenseUI/static/js/sdk.js': '7d4ffed168b771ef7c9705825e5c9ad9ae2278907a36b2d52e75ad80f8f348a7',
  '/APPS/channelA/system-ui/apps/apc-service/js/app.js': 'b05166c3dc8a5b86e53963bd6767b3ffa083179c0c1fbe0fde30211c518e72ae',
  '/APPS/channelA/system-ui/apps/coretv-service/js/app.js': 'a3b07d542745a80d362f1880ca8182a86c0945ea4fc7a2004d10b68ed4b1f862',
  '/APPS/channelA/operation-ui/apps/app-service/js/app.js': '30ea3242fef4fe087a3c09cf20646279ac2755a5f06004d34e43f6a1b071d5f6',
  '/APPS/channelA/operation-ui/apps/ads/js/app.js': '4f8657d78a13958c75504bafc69a707738ca2ba89278b0da7f4b7bb0a9851cce',
  [PROFILE]: 'b8eaf4c0b434efd188f35fec8ab9c743b6a3c2f9ea9bc7a45901e0e41452b085',
});
const INPUTS = Object.freeze([
  '/APPS/hisenseUI_applications/UI/launcher/AllAppsData',
  '/APPS/hisenseUI_shared_data/appconfig/appconfig_index.json',
  '/APPS/pkgs/appinfo.json',
]);
const SHADOWS = Object.freeze([
  '/APPS/hisenseUI_shared_data/appconfig/42_config.json',
  '/APPS/phoenix_common/configs/42_config.json',
]);
function eligible(catalogue, index, packages) {
  if (!Array.isArray(catalogue?.columns?.[0]?.tiles) || !Array.isArray(index) || !Array.isArray(packages)) return false;
  const matches = catalogue.columns[0].tiles.filter(t => String(t?.appInfo?.unifiedAppName) === '42');
  if (matches.length !== 1) return false;
  const app = matches[0].appInfo;
  return app.url === URL && app.openMode === '98' && app.packaged === 0 && app.configUrlDownload === 0 &&
    !index.some(row => !row || typeof row !== 'object' || String(row.appId) === '42') &&
    !packages.some(row => !row || typeof row !== 'object' || String(row.AppId) === '42');
}
function checkedRead(path, maximum) {
  const fd = fs.openSync(path, fs.constants.O_RDONLY | fs.constants.O_NOFOLLOW);
  try {
    const before = fs.fstatSync(fd);
    if (!before.isFile() || before.size <= 0 || before.size > maximum) throw new Error('unsupported profile input');
    const value = Buffer.alloc(before.size);
    let offset = 0;
    while (offset < value.length) {
      const n = fs.readSync(fd, value, offset, value.length - offset, offset);
      if (!n) throw new Error('short profile input');
      offset += n;
    }
    const after = fs.fstatSync(fd);
    if (before.size !== after.size || before.mtimeMs !== after.mtimeMs || before.ctimeMs !== after.ctimeMs) throw new Error('profile input changed');
    if (path === PROFILE && (before.uid !== 313 || (before.mode & 0o222))) throw new Error('profile permissions changed');
    return value;
  } finally { fs.closeSync(fd); }
}
function checkPlexProfile() {
  try {
    for (const [path, expected] of Object.entries(PINS)) {
      if (crypto.createHash('sha256').update(checkedRead(path, 2 * 1024 * 1024)).digest('hex') !== expected) return false;
    }
    for (const path of SHADOWS) {
      try { fs.lstatSync(path); return false; } catch (error) { if (error.code !== 'ENOENT') return false; }
    }
    return eligible(...INPUTS.map(path => JSON.parse(checkedRead(path, 256 * 1024).toString('utf8'))));
  } catch { return false; }
}
// Catalog browser apps (finding 138): the same pinned stock sources whose request
// shape is reproduced, without Plex's own config pin or catalogue conditions.
function checkBrowserFirmware() {
  try {
    for (const [path, expected] of Object.entries(PINS)) {
      if (path === PROFILE) continue;
      if (crypto.createHash('sha256').update(checkedRead(path, 2 * 1024 * 1024)).digest('hex') !== expected) return false;
    }
    return true;
  } catch { return false; }
}
module.exports = { checkPlexProfile, checkBrowserFirmware, eligible };
