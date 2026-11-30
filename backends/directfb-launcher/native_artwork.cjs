'use strict';
// Data-only cached artwork import. No network, SDK, UI scenes or action authority.
const fs = require('node:fs');
const crypto = require('node:crypto');
const {spawn} = require('node:child_process');
const CACHE = '/APPS/hisenseUI_applications/UI/launcher/cache';
const MAX_INPUT = 4 * 1024 * 1024;
const SIDE = 96;
const MAX_OUTPUT = 12 + SIDE * SIDE * 4;
const ID = /^[1-9][0-9]{0,8}$/;
const UUID = /^[a-f0-9]{8}-[a-f0-9]{4}-[a-f0-9]{4}-[a-f0-9]{4}-[a-f0-9]{12}$/i;
const KEY = /^photo_[a-f0-9]{64}$/;
const validText = x => typeof x === 'string' && x.length <= 4096 && !/[\x00-\x1f\x7f]/.test(x);

function planArtwork({cloud, installed, backup}, indexes, cache = CACHE) {
  const lookup = new Map(), ambiguous = new Set(), plan = new Map();
  const prefix = 'file://' + cache + '/';
  for (const index of indexes) {
    if (!Array.isArray(index) || index.length > 512) continue;
    for (const row of index) {
      if (!row || !validText(row.local_url) || !row.local_url.startsWith(prefix)) continue;
      const file = row.local_url.slice(prefix.length);
      if (!UUID.test(file)) continue;
      for (const key of [row.original_url, row.local_url]) {
        if (!validText(key) || !key || ambiguous.has(key)) continue;
        if (lookup.has(key) && lookup.get(key) !== file) { lookup.delete(key); ambiguous.add(key); }
        else lookup.set(key, file);
      }
    }
  }
  const add = (id, hints) => {
    id = String(id);
    if (!ID.test(id) || id === '206') return;
    for (const hint of hints) if (validText(hint) && lookup.has(hint)) {
      plan.set(id, lookup.get(hint)); break;
    }
  };
  const tiles = cloud?.columns?.[0]?.tiles ?? [];
  const local = installed?.AppInfo ?? backup?.storeApps ?? [];
  if (!Array.isArray(tiles) || tiles.length > 128 || !Array.isArray(local) || local.length > 128) throw Error('artwork list limit');
  // Recovered Se(): the preset card image is showInfo.frontPic, not the launch URL.
  for (const tile of tiles) if (tile?.appInfo?.url) add(tile.appInfo.unifiedAppName, [tile.showInfo?.frontPic]);
  for (const row of local) if (row) add(row.Id, [row.IconURL, row.Image, row.Thumb, row.Icon_96]);
  if (plan.size > 128) throw Error('artwork list limit');
  return plan;
}

function directory(file, uid, privateDirectory) {
  const fd = fs.openSync(file, fs.constants.O_RDONLY | fs.constants.O_DIRECTORY | fs.constants.O_NOFOLLOW);
  const st = fs.fstatSync(fd);
  if (st.uid !== uid || (st.mode & (privateDirectory ? 0o077 : 0o002))) {
    fs.closeSync(fd); throw Error('unsafe artwork directory');
  }
  return fd;
}
function readImage(root, name, uid, gid) {
  if (!UUID.test(name)) throw Error('invalid cache name');
  const fd = fs.openSync(`/proc/self/fd/${root}/${name}`, fs.constants.O_RDONLY | fs.constants.O_NOFOLLOW | fs.constants.O_NONBLOCK);
  try {
    const a = fs.fstatSync(fd);
    if (!a.isFile() || a.uid !== uid || a.gid !== gid || a.nlink !== 1 || (a.mode & 0o002) || a.size < 1 || a.size > MAX_INPUT) throw Error('unsafe cached image');
    const bytes = Buffer.alloc(a.size + 1); let used = 0;
    while (used < bytes.length) { const n = fs.readSync(fd, bytes, used, bytes.length - used, null); if (!n) break; used += n; }
    const b = fs.fstatSync(fd);
    if (used !== a.size || ['dev', 'ino', 'size', 'mtimeMs', 'ctimeMs'].some(k => a[k] !== b[k])) throw Error('cached image changed');
    return bytes.subarray(0, used);
  } finally { fs.closeSync(fd); }
}
function validAsset(bytes) {
  if (!Buffer.isBuffer(bytes) || bytes.length < 16 || bytes.length > MAX_OUTPUT || bytes.toString('ascii', 0, 4) !== 'FRA1') return false;
  const w = bytes.readUInt32LE(4), h = bytes.readUInt32LE(8);
  return w > 0 && h > 0 && w <= SIDE && h <= SIDE && bytes.length === 12 + w * h * 4;
}

class NativeArtwork {
  // decode(bytes, {signal,width,height}) must be a pinned, unprivileged decoder
  // whose promise settles only after its child exits, including cancellation.
  constructor({directory: output, decode, cache = CACHE, uid = 311, gid = 311}) {
    if (typeof decode !== 'function') throw Error('missing bounded decoder');
    this.cache = directory(cache, uid, false);
    try { this.output = directory(output, uid, true); }
    catch (error) { fs.closeSync(this.cache); throw error; }
    this.uid = uid; this.gid = gid; this.decode = decode;
    this.icons = new Map(); this.files = new Map(); this.active = null; this.closed = false; this.cursor = 0;
    // A returned map may still be in a reader's catalog, including after a
    // failed replacement. Without a reader acknowledgement never unlink it.
    // The same 192-file ceiling bounds these lifetime-retained generations.
    this.retained = new Set();
  }
  collect() {
    const used = new Set(this.icons.values());
    for (const [key, record] of this.files) {
      if (used.has(key) || this.retained.has(key) || Date.now() - record.time < 60000) continue;
      const name = `/proc/self/fd/${this.output}/${key}.rgba`;
      try { const st = fs.lstatSync(name); if (st.dev === record.dev && st.ino === record.ino) fs.unlinkSync(name); }
      catch (error) { if (error.code !== 'ENOENT') continue; }
      this.files.delete(key);
    }
  }
  publish(key, bytes) {
    if (!KEY.test(key) || !validAsset(bytes)) throw Error('invalid decoded artwork');
    this.collect();
    // Under 7 MiB including retained generations, within the 8 MiB stage reserve.
    if (this.files.size >= 192) throw Error('artwork cache quota');
    const base = `/proc/self/fd/${this.output}/`;
    const temporary = base + '.art-' + crypto.randomBytes(12).toString('hex');
    const fd = fs.openSync(temporary, fs.constants.O_WRONLY | fs.constants.O_CREAT | fs.constants.O_EXCL | fs.constants.O_NOFOLLOW, 0o444);
    const created = fs.fstatSync(fd);
    try {
      fs.writeFileSync(fd, bytes); fs.fchmodSync(fd, 0o444); fs.fsyncSync(fd);
      const named = fs.lstatSync(temporary);
      if (named.dev !== created.dev || named.ino !== created.ino) throw Error('artwork publication changed');
      // Exclusive link refuses to overwrite an inode not created by this importer.
      fs.linkSync(temporary, base + key + '.rgba');
      const published = fs.fstatSync(fd);
      this.files.set(key, {dev: created.dev, ino: created.ino, size: published.size, mtimeMs: published.mtimeMs, time: Date.now()});
    } finally {
      fs.closeSync(fd);
      try { const named = fs.lstatSync(temporary); if (named.dev === created.dev && named.ino === created.ino) fs.unlinkSync(temporary); } catch {}
    }
  }
  intact(key) {
    const record = this.files.get(key);
    if (!record || this.output === null) return false;
    try {
      const st = fs.lstatSync(`/proc/self/fd/${this.output}/${key}.rgba`);
      return st.isFile() && st.dev === record.dev && st.ino === record.ino &&
        st.nlink === 1 && (st.mode & 0o777) === 0o444 && st.size === record.size &&
        st.mtimeMs === record.mtimeMs;
    } catch { return false; }
  }
  exported() {
    for (const [id, key] of this.icons) {
      if (!this.intact(key)) this.icons.delete(id);
      else this.retained.add(key);
    }
    return new Map(this.icons);
  }
  async refresh(plan) {
    if (this.closed) return new Map();
    if (this.active) return this.exported();
    if (!(plan instanceof Map) || plan.size > 128) throw Error('invalid artwork plan');
    const controller = new AbortController(); this.active = controller;
    this.done = new Promise(resolve => { this.settle = resolve; });
    try {
      for (const id of this.icons.keys()) if (!plan.has(id)) this.icons.delete(id);
      const entries = [...plan];
      // Bound cached reads as well as decodes; rotate past failures so a bad
      // first image cannot starve every other app on subsequent refreshes.
      for (let count = 0; count < Math.min(4, entries.length); count++) {
        if (controller.signal.aborted || this.closed) break;
        const [id, file] = entries[this.cursor % entries.length];
        this.cursor = (this.cursor + 1) % entries.length;
        if (!ID.test(id) || id === '206' || !UUID.test(file)) continue;
        try {
          const bytes = readImage(this.cache, file, this.uid, this.gid);
          const key = 'photo_' + crypto.createHash('sha256').update('native-app-art-v1\0').update(bytes).digest('hex');
          if (!this.files.has(key)) {
            const timer = setTimeout(() => controller.abort(), 3000);
            let result;
            try { result = await this.decode(bytes, {signal: controller.signal, width: SIDE, height: SIDE}); }
            finally { clearTimeout(timer); }
            if (controller.signal.aborted || this.closed) break;
            this.publish(key, result);
          }
          if (this.intact(key)) this.icons.set(id, key);
          else this.icons.delete(id);
        } catch { /* Missing/invalid artwork never changes availability or action policy. */ }
      }
      this.collect();
      return this.closed ? new Map() : this.exported();
    } finally {
      this.active = null;
      try { if (this.closed) this.release(); } finally { this.settle(); this.settle = null; }
    }
  }
  cancel() { if (this.active) this.active.abort(); }
  release() {
    if (this.cache !== null) { fs.closeSync(this.cache); this.cache = null; }
    if (this.output !== null) { fs.closeSync(this.output); this.output = null; }
  }
  close() { this.closed = true; this.cancel(); if (!this.active) this.release(); return this.done || Promise.resolve(); }
}
// No shell, inherited model/credential FDs or source paths reach this helper.
// The supervisor supplies a current ownership/memory admission callback.
function createDecoder(executable, {sha256, admit, uid = 311, gid = 311, owner = 0, allowedGroups = []}) {
  if (!/^[a-f0-9]{64}$/.test(sha256) || typeof admit !== 'function') throw Error('missing decoder qualification');
  return (bytes, {signal, width, height}) => new Promise((resolve, reject) => {
    if (!Buffer.isBuffer(bytes) || bytes.length > MAX_INPUT || width !== SIDE || height !== SIDE || signal.aborted || !admit()) {
      reject(Error('decoder admission denied')); return;
    }
    let fd;
    try {
      fd = fs.openSync(executable, fs.constants.O_RDONLY | fs.constants.O_NOFOLLOW | fs.constants.O_NONBLOCK);
      const st = fs.fstatSync(fd);
      if (!st.isFile() || st.uid !== owner || st.nlink !== 1 || (st.mode & 0o222) || st.size > 16 * 1024 * 1024 || st.size < 1) throw Error('unsafe decoder');
      if (crypto.createHash('sha256').update(fs.readFileSync(fd)).digest('hex') !== sha256) throw Error('decoder changed');
      const after = fs.fstatSync(fd);
      if (['dev', 'ino', 'size', 'mtimeMs', 'ctimeMs'].some(k => st[k] !== after[k])) throw Error('decoder changed');
      // Execute the verified inode, even if its original pathname is replaced.
      // FD3 is this public binary only; all unrelated descriptors are closed.
      const child = spawn('/proc/self/fd/3', ['--stdio', String(width), String(height)], {
        uid, gid, stdio: ['pipe', 'pipe', 'ignore', fd],
        env: {GOMAXPROCS: '1', GOMEMLIMIT: '48MiB'}, cwd: '/',
      });
      let failure = null, length = 0, finished = false, killTimer = null;
      const chunks = [];
      const stop = () => {
        failure ||= Error('decoder cancelled');
        if (child.exitCode === null && child.signalCode === null) child.kill('SIGTERM');
        if (!killTimer) killTimer = setTimeout(() => {
          if (child.exitCode === null && child.signalCode === null) child.kill('SIGKILL');
        }, 250);
      };
      const timer = setTimeout(stop, 3000);
      signal.addEventListener('abort', stop, {once: true});
      if (signal.aborted) stop();
      const finish = error => {
        if (finished) return; finished = true;
        clearTimeout(timer); clearTimeout(killTimer); signal.removeEventListener('abort', stop);
        const result = Buffer.concat(chunks, length);
        if (error || failure || !validAsset(result)) reject(error || failure || Error('invalid decoder reply'));
        else resolve(result);
      };
      child.once('error', error => { failure = error; if (!child.pid) finish(error); else stop(); });
      child.stdout.on('data', chunk => {
        if (length + chunk.length > MAX_OUTPUT) { failure = Error('decoder output limit'); stop(); return; }
        length += chunk.length; chunks.push(chunk);
      });
      child.stdin.on('error', error => { failure = error; stop(); });
      child.once('close', code => finish(code === 0 ? null : Error('decoder failed')));
      try {
        const status = fs.readFileSync('/proc/' + child.pid + '/status', 'utf8');
        const fields = Object.fromEntries(status.split('\n').filter(line => line.includes(':')).map(line => [line.slice(0, line.indexOf(':')), line.slice(line.indexOf(':') + 1).trim()]));
        const ids = label => fields[label]?.split(/[ \t]+/).map(Number);
        const users = ids('Uid'), groups = ids('Gid'), supplementary = fields.Groups === '' ? [] : ids('Groups');
        if (Number(fields.PPid) !== process.pid || users?.length !== 4 || users.some(x => x !== uid) || groups?.length !== 4 || groups.some(x => x !== gid) ||
            !/^0+$/.test(fields.CapEff || '') || !supplementary || supplementary.some(x => !allowedGroups.includes(x))) throw Error('decoder identity');
      } catch { failure = Error('decoder identity'); stop(); child.stdin.destroy(); return; }
      child.stdin.end(bytes);
    } catch (error) { reject(error); }
    finally { if (fd !== undefined) fs.closeSync(fd); }
  });
}
module.exports = {planArtwork, validAsset, NativeArtwork, createDecoder};
