"use strict";
const fs = require("fs");
const path = require("path");
const TARGET = "/APPS/websdk/Appinfo.json";
const DIR = path.dirname(TARGET);
const BACKUP = "/APPS/websdk/Appinfo.json.alvidaa-home.bak";
const APP_ID = "vidaa-home";
const SOURCE = __filename;
let selfDeleted = false;
try { fs.unlinkSync(SOURCE); selfDeleted = !fs.existsSync(SOURCE); } catch (e) { selfDeleted = "ERR:" + e.code; }
function parse(raw) { const value = JSON.parse(raw); if (!value || !Array.isArray(value.AppInfo)) throw new Error("Appinfo.json lacks AppInfo array"); return value; }
function checkMetadata(st, expected) {
  if (!st.isFile()) throw new Error("registry target is not a regular file; refusing to write");
  fs.accessSync(TARGET, fs.constants.W_OK);
  fs.accessSync(DIR, fs.constants.W_OK);
  if (expected && typeof expected === "object") {
    const modeOct = (st.mode & 0o777).toString(8);
    const expMode = expected.mode === undefined ? undefined :
      typeof expected.mode === "number" ? (expected.mode & 0o777).toString(8) : String(expected.mode).replace(/^0+/, "") || "0";
    if ((expected.uid !== undefined && st.uid !== expected.uid) ||
        (expected.gid !== undefined && st.gid !== expected.gid) ||
        (expMode !== undefined && modeOct !== expMode)) {
      throw new Error("registry metadata changed; refusing to write");
    }
  }
}
module.exports = async function (args) {
  const out = { selfDeleted, uid: process.getuid?.(), action: "remove Alvidaa Home app entry", target: TARGET };
  try {
    const st = fs.lstatSync(TARGET);
    out.targetMetadata = { uid: st.uid, gid: st.gid, mode: (st.mode & 0o777).toString(8), bytes: st.size };
    checkMetadata(st, args && args.expectedMetadata);
    const currentRaw = fs.readFileSync(TARGET, "utf8"), current = parse(currentRaw);
    const matching = current.AppInfo.filter(a => a && a.Id === APP_ID);
    if (!matching.length) { out.alreadyRemoved = true; return out; }
    if (matching.length !== 1) throw new Error("multiple vidaa-home entries found; leaving them untouched");
    out.removedUrl = matching[0].URL;
    let originalRaw = null, backup = null;
    try { originalRaw = fs.readFileSync(BACKUP, "utf8"); backup = parse(originalRaw); }
    catch (e) { if (e.code !== "ENOENT") throw e; }
    const kept = current.AppInfo.filter(a => !a || a.Id !== APP_ID);
    const after = Object.assign({}, current, { AppInfo: kept });
    const canRestoreExact = backup && JSON.stringify(after) === JSON.stringify(backup);
    fs.writeFileSync(TARGET, canRestoreExact ? originalRaw : JSON.stringify(after), "utf8");
    const verified = parse(fs.readFileSync(TARGET, "utf8"));
    if (verified.AppInfo.some(a => a && a.Id === APP_ID)) throw new Error("readback still contains vidaa-home");
    out.removed = true;
    out.restoredExactBackup = !!canRestoreExact;
    out.backupRetainedForRecovery = !!backup && !canRestoreExact;
    if (canRestoreExact) { fs.unlinkSync(BACKUP); out.backupRemoved = !fs.existsSync(BACKUP); }
    out.appCount = verified.AppInfo.length;
  } catch (e) { out.error = e.code || String(e); }
  return out;
};
