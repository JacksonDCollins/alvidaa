"use strict";
const test = require("node:test");
const assert = require("node:assert/strict");
const fs = require("node:fs");
const os = require("node:os");
const path = require("node:path");
const vm = require("node:vm");

function loadScript(relName, tempDir) {
  const srcPath = path.join(__dirname, relName);
  const target = path.join(tempDir, "Appinfo.json");
  const backup = path.join(tempDir, "Appinfo.json.alvidaa-home.bak");
  const staged = path.join(tempDir, "staged-" + relName);
  let code = fs.readFileSync(srcPath, "utf8")
    .replaceAll("/APPS/websdk/Appinfo.json.alvidaa-home.bak", backup)
    .replaceAll("/APPS/websdk/Appinfo.json.alvidaa-home.before-ip-update-", path.join(tempDir, "Appinfo.json.alvidaa-home.before-ip-update-"))
    .replaceAll("/APPS/websdk/Appinfo.json", target);
  fs.writeFileSync(staged, code, "utf8");
  const mod = { exports: {} };
  const fn = vm.runInThisContext(
    `(function (exports, require, module, __filename, __dirname) {\n${code}\n})`,
    { filename: staged }
  );
  fn(mod.exports, require, mod, staged, tempDir);
  return { run: mod.exports, target, backup, staged };
}

test("install, migrate, and remove succeed with build-specific owner and mode 0660 (#117)", async (t) => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), "alvidaa-home-"));
  t.after(() => fs.rmSync(dir, { recursive: true, force: true }));

  const target = path.join(dir, "Appinfo.json");
  const initial = JSON.stringify({ AppInfo: [{ Id: "1", AppName: "Netflix" }] });
  fs.writeFileSync(target, initial, { mode: 0o660 });
  fs.chmodSync(target, 0o660);

  const inst = loadScript("install-alvidaa-home.js", dir);
  const resInstall = await inst.run({ homeUrl: "http://192.168.1.10:8765/" });
  assert.equal(resInstall.error, undefined);
  assert.equal(resInstall.installed, true);
  assert.equal(resInstall.appCount, 2);
  assert.equal(resInstall.targetMetadata.mode, "660");
  assert.equal(fs.existsSync(inst.backup), true);
  assert.equal(fs.existsSync(inst.staged), false);

  const mig = loadScript("migrate-alvidaa-home-url.js", dir);
  const resMig = await mig.run({ homeUrl: "http://192.168.1.20:8765/" });
  assert.equal(resMig.error, undefined);
  assert.equal(resMig.updated, true);
  assert.equal(resMig.oldUrl, "http://192.168.1.10:8765/");

  const rem = loadScript("remove-alvidaa-home.js", dir);
  const resRem = await rem.run({});
  assert.equal(resRem.error, undefined);
  assert.equal(resRem.removed, true);
  assert.equal(resRem.restoredExactBackup, true);
  assert.equal(resRem.backupRemoved, true);
  assert.equal(fs.readFileSync(target, "utf8"), initial);
});

test("install refuses symlinks and mismatched expectedMetadata", async (t) => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), "alvidaa-home-guard-"));
  t.after(() => fs.rmSync(dir, { recursive: true, force: true }));

  const realFile = path.join(dir, "real.json");
  const target = path.join(dir, "Appinfo.json");
  fs.writeFileSync(realFile, JSON.stringify({ AppInfo: [] }), { mode: 0o660 });
  fs.symlinkSync(realFile, target);

  const symInst = loadScript("install-alvidaa-home.js", dir);
  const symRes = await symInst.run({ homeUrl: "http://192.168.1.10:8765/" });
  assert.match(symRes.error, /not a regular file/);

  fs.unlinkSync(target);
  fs.writeFileSync(target, JSON.stringify({ AppInfo: [] }), { mode: 0o660 });
  fs.chmodSync(target, 0o660);

  const metaInst = loadScript("install-alvidaa-home.js", dir);
  const badMeta = await metaInst.run({
    homeUrl: "http://192.168.1.10:8765/",
    expectedMetadata: { mode: "664" },
  });
  assert.match(badMeta.error, /registry metadata changed/);

  const st = fs.lstatSync(target);
  const okInst = loadScript("install-alvidaa-home.js", dir);
  const okRes = await okInst.run({
    homeUrl: "http://192.168.1.10:8765/",
    expectedMetadata: { uid: st.uid, gid: st.gid, mode: 0o660 },
  });
  assert.equal(okRes.installed, true);
});
