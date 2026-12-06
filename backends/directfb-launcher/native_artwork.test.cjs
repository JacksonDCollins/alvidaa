'use strict';
const test = require('node:test'), assert = require('node:assert/strict');
const fs = require('node:fs'), os = require('node:os'), path = require('node:path');
const {planArtwork, validAsset, NativeArtwork, createDecoder} = require('./native_artwork.cjs');
const name = 'E072EF7E-13A3-67BD-9E7D-4DC5551115BF';
function asset() { const b = Buffer.alloc(16); b.write('FRA1'); b.writeUInt32LE(1, 4); b.writeUInt32LE(1, 8); b.writeUInt32LE(0xffffffff, 12); return b; }
function fixture(t, decode = async () => asset()) {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), 'native-art-test-'));
  const cache = path.join(root, 'cache'), output = path.join(root, 'state');
  fs.mkdirSync(cache, {mode: 0o700}); fs.mkdirSync(output, {mode: 0o700});
  fs.writeFileSync(path.join(cache, name), 'encoded image', {mode: 0o600});
  const importer = new NativeArtwork({directory: output, cache, decode, uid: process.getuid(), gid: process.getgid()});
  t.after(() => { importer.close(); fs.rmSync(root, {recursive: true, force: true}); });
  return {root, cache, output, importer};
}
test('only exact cached frontPic matches become UUID plans, not launch URLs', () => {
  const cloud = {columns: [{tiles: [{appInfo: {unifiedAppName: '42', url: 'launch-secret'}, showInfo: {frontPic: 'image-secret'}}]}]};
  const indexes = [[{original_url: 'image-secret', local_url: 'file:///cache/' + name}]];
  const plan = planArtwork({cloud, installed: {}, backup: {}}, indexes, '/cache');
  assert.deepEqual([...plan], [['42', name]]);
  assert.ok(!JSON.stringify([...plan]).includes('secret'));
  indexes[0][0].original_url = 'launch-secret';
  assert.equal(planArtwork({cloud}, indexes, '/cache').size, 0);
});
test('ambiguous, traversal and Home mappings cannot enter plans', () => {
  const docs = {installed: {AppInfo: [{Id: 42, IconURL: 'a'}, {Id: 'vidaa-home', IconURL: 'a'}, {Id: 206, IconURL: 'b'}]}};
  const index = [{original_url: 'a', local_url: 'file:///cache/' + name}, {original_url: 'a', local_url: 'file:///cache/00000000-0000-0000-0000-000000000000'}, {original_url: 'b', local_url: 'file:///cache/../outside'}];
  assert.equal(planArtwork(docs, [index], '/cache').size, 0);
});
test('installed artwork overrides cloud artwork, absent installed list alone uses backup', () => {
  const other = '00000000-0000-0000-0000-000000000000';
  const indexes = [[{original_url: 'a', local_url: 'file:///cache/' + name}, {original_url: 'b', local_url: 'file:///cache/' + other}]];
  const docs = {cloud: {columns: [{tiles: [{appInfo: {unifiedAppName: 42, url: 'launch'}, showInfo: {frontPic: 'a'}}]}]}, installed: {AppInfo: [{Id: 42, IconURL: 'b'}]}};
  assert.equal(planArtwork(docs, indexes, '/cache').get('42'), other);
  assert.equal(planArtwork({installed: {AppInfo: []}, backup: {storeApps: [{Id: 42, IconURL: 'a'}]}}, indexes, '/cache').size, 0);
});
test('FRA output is fully bounded and exact-length', () => {
  assert.equal(validAsset(asset()), true);
  assert.equal(validAsset(Buffer.concat([asset(), Buffer.from([0])])), false);
  const b = asset(); b.writeUInt32LE(97, 4); assert.equal(validAsset(b), false);
});
test('publishes readable content-addressed images and avoids repeat decoding', async t => {
  let calls = 0;
  const {importer, output} = fixture(t, async () => { calls++; return asset(); });
  const oldMask = process.umask(0o077);
  let icons;
  try { icons = await importer.refresh(new Map([['42', name]])); }
  finally { process.umask(oldMask); }
  assert.match(icons.get('42'), /^photo_[a-f0-9]{64}$/);
  const file = path.join(output, icons.get('42') + '.rgba');
  assert.deepEqual(fs.readFileSync(file), asset());
  assert.equal(fs.statSync(file).mode & 0o777, 0o444);
  assert.equal(fs.statSync(file).nlink, 1);
  await importer.refresh(new Map([['42', name]])); assert.equal(calls, 1);
});
test('symlinks, hard links and invalid decoder output never publish', async t => {
  const {importer, cache, output} = fixture(t, async () => Buffer.from('bad'));
  assert.equal((await importer.refresh(new Map([['42', name]]))).size, 0);
  const source = path.join(cache, name);
  fs.linkSync(source, path.join(cache, 'linked'));
  assert.equal((await importer.refresh(new Map([['42', name]]))).size, 0);
  fs.unlinkSync(source); fs.symlinkSync('linked', source);
  assert.equal((await importer.refresh(new Map([['42', name]]))).size, 0);
  assert.deepEqual(fs.readdirSync(output), []);
});
test('bounded refresh rotates past missing images', async t => {
  const {importer} = fixture(t);
  const plan = new Map(Array.from({length: 4}, (_, i) => [String(i + 1), '00000000-0000-0000-0000-' + String(i).padStart(12, '0')]));
  plan.set('42', name);
  assert.equal((await importer.refresh(plan)).size, 0);
  assert.ok((await importer.refresh(plan)).has('42'));
});
test('pinned stream decoder accepts bounded PNG and rejects wrong pins or denied admission', async t => {
  const {root} = fixture(t);
  const executable = path.join(root, 'decoder');
  require('node:child_process').execFileSync('go', ['build', '-trimpath', '-o', executable, '.'], {
    cwd: path.join(__dirname, 'fmtv/image'), env: {...process.env, CGO_ENABLED: '0'}, timeout: 90000,
  });
  fs.chmodSync(executable, 0o550);
  const sha256 = require('node:crypto').createHash('sha256').update(fs.readFileSync(executable)).digest('hex');
  const options = {sha256, admit: () => true, uid: process.getuid(), gid: process.getgid(), owner: process.getuid(), allowedGroups: process.getgroups()};
  const args = {signal: new AbortController().signal, width: 96, height: 96};
  const crc = bytes => { let n = 0xffffffff; for (const b of bytes) { n ^= b; for (let bit = 0; bit < 8; bit++) n = (n >>> 1) ^ (n & 1 ? 0xedb88320 : 0); } return (n ^ 0xffffffff) >>> 0; };
  const chunk = (type, data) => { const b = Buffer.alloc(12 + data.length); b.writeUInt32BE(data.length); b.write(type, 4); data.copy(b, 8); b.writeUInt32BE(crc(b.subarray(4, -4)), b.length - 4); return b; };
  const header = Buffer.alloc(13); header.writeUInt32BE(1); header.writeUInt32BE(1, 4); header[8] = 8; header[9] = 6;
  const png = Buffer.concat([Buffer.from([137,80,78,71,13,10,26,10]), chunk('IHDR', header), chunk('IDAT', require('node:zlib').deflateSync(Buffer.from([0,255,0,0,255]))), chunk('IEND', Buffer.alloc(0))]);
  const output = await createDecoder(executable, options)(png, args);
  assert.equal(validAsset(output), true); assert.equal(output.readUInt32LE(12), 0xffff0000);
  await assert.rejects(createDecoder(executable, {...options, sha256: '0'.repeat(64)})(png, args));
  await assert.rejects(createDecoder(executable, {...options, admit: () => false})(png, args));
  await assert.rejects(createDecoder(executable, options)(Buffer.from('bad'), args));
});
test('cancellation prevents late publication and closes only after decoder settlement', async t => {
  let started;
  const ready = new Promise(resolve => { started = resolve; });
  const {importer, output} = fixture(t, (_bytes, {signal}) => new Promise((_resolve, reject) => {
    signal.addEventListener('abort', () => reject(Error('cancelled')), {once: true}); started();
  }));
  const pending = importer.refresh(new Map([['42', name]])); await ready;
  importer.close(); await pending;
  assert.equal(importer.cache, null); assert.equal(importer.output, null);
  assert.deepEqual(fs.readdirSync(output), []);
});
