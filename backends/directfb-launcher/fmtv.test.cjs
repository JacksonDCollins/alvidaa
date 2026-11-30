'use strict';
const { test } = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const { Controller, preferences } = require('./fmtv/controller.cjs');
const { createLocale } = require('./fmtv/locale.cjs');
const apps = Array.from({ length: 12 }, (_, i) => ({ id: i ? 'fixture-' + i : '42', title: i ? 'Test app ' + i : 'Plex' }));
const press = (ui, key) => { ui.key(key); ui.key(key, false); };
test('native locale adapter uses every pinned upstream catalogue without a browser', () => {
  const locale = createLocale(); assert.equal(locale.languages().length, 25);
  for (const language of locale.languages()) { locale.set(language.code); assert.equal(locale.language, language.code); assert.ok(locale.text('Home Settings')); }
  locale.set('pt-BR'); assert.equal(locale.language, 'pt');
  locale.set('en'); assert.equal(locale.format("Couldn't open {app}.", { app: 'Plex' }), "Couldn't open Plex.");
  assert.equal(locale.plural('plural|one:{n} season|other:{n} seasons', 2), '2 seasons');
  assert.ok(locale.date('format|h:mm a', Date.UTC(2026, 1, 1, 12, 30)));
});
test('modified localization code is rejected before execution', () => {
  const directory = fs.mkdtempSync(path.join(os.tmpdir(), 'fmtv-locale-'));
  try { fs.writeFileSync(path.join(directory, 'i18n.js'), 'throw Error("executed")'); assert.throws(() => createLocale({ directory }), /pin mismatch/); }
  finally { fs.rmSync(directory, { recursive: true, force: true }); }
});
test('remote navigation preserves shelf focus through drawer and settings', () => {
  const ui = new Controller({ apps }); press(ui, 'right'); press(ui, 'right');
  press(ui, 'down'); assert.equal(ui.zone, 'drawer'); press(ui, 'back'); assert.equal(ui.index, 2);
  press(ui, 'up'); assert.equal(ui.zone, 'top'); press(ui, 'right'); assert.equal(ui.tab, 1);
  for (let i = 0; i < 4; ++i) press(ui, 'right'); press(ui, 'ok'); assert.equal(ui.zone, 'settings');
  press(ui, 'back'); assert.equal(ui.zone, 'shelf'); assert.equal(ui.index, 2);
});
test('default brand order and configured shelf migration match upstream behavior', () => {
  const catalog = [{ id: '42', title: 'Plex' }, { id: 'video', title: 'YouTube' }, { id: '1', title: 'Netflix' }];
  const initial = new Controller({ apps: catalog }); assert.deepEqual(initial.shelf.map(a => a.title), ['Netflix','YouTube']);
  assert.deepEqual(initial.others.map(a => a.id), ['42']);
  const saved = [], options = { apps: catalog, wanted: ['plex'], save: p => saved.push(p) };
  const configured = new Controller({ ...options, prefs: { shelf: ['1'] } });
  assert.deepEqual(configured.shelf.map(a => a.id), ['42']); assert.equal(saved.length, 1);
  new Controller({ ...options, prefs: saved[0] }); assert.equal(saved.length, 1);
});
test('all-apps grid is five columns with no horizontal row wrap', () => {
  const ui = new Controller({ apps, prefs: { shelf: [] } }); ui.open('apps', 4); press(ui, 'right'); assert.equal(ui.index, 4);
  press(ui, 'down'); assert.equal(ui.index, 9); press(ui, 'down'); assert.equal(ui.index, 9);
  press(ui, 'left'); assert.equal(ui.index, 8); press(ui, 'up'); assert.equal(ui.index, 3);
});
test('language browsing is not a preference change; OK commits and Back cancels', () => {
  const saved = [], ui = new Controller({ apps, save: p => saved.push(p) });
  ui.open('settings'); press(ui, 'ok'); press(ui, 'down'); assert.equal(ui.zone, 'language');
  assert.equal(ui.prefs.language, 'auto'); press(ui, 'back'); assert.equal(saved.length, 0);
  press(ui, 'ok'); press(ui, 'down'); press(ui, 'ok'); assert.notEqual(ui.prefs.language, 'auto'); assert.equal(saved.length, 1);
});
test('theme and temperature cycle; disabled quote coins do not change', () => {
  const ui = new Controller({ apps }); ui.open('settings', 1); press(ui, 'right'); assert.equal(ui.prefs.temperature, 'C');
  press(ui, 'down'); press(ui, 'left'); assert.equal(ui.prefs.theme, 'dark');
  ui.open('settings', 4); press(ui, 'ok'); assert.equal(ui.prefs.quotes, false);
  press(ui, 'down'); press(ui, 'ok'); assert.equal(ui.prefs.coins[0], true); assert.equal(ui.settingsRows()[5].disabled, true);
  assert.equal(new Controller({ currency: 'BRL' }).settingsRows().length, 11);
});
test('shelf editing preserves app identity and launches only explicitly allowed IDs', () => {
  const actions = [], ui = new Controller({ apps, appIds: ['42'], dispatch: x => { actions.push(x); return true; } });
  ui.open('edit', 0); press(ui, 'right'); assert.equal(ui.shelf[1].id, '42'); assert.equal(ui.editRows[ui.index].id, '42');
  press(ui, 'back'); press(ui, 'back'); ui.open('shelf', 1); press(ui, 'ok'); assert.deepEqual(actions, [{ type: 'launch', id: '42' }]);
  ui.open('shelf', 0); press(ui, 'ok'); assert.equal(actions.length, 1); assert.match(ui.notice, /Not available/);
  ui.open('edit', 1); press(ui, 'ok'); assert.equal(ui.shelf.some(a => a.id === '42'), false);
});
test('rejected preference persistence leaves the original setting intact', () => {
  const ui = new Controller({ save: () => { throw Error('full'); } }); ui.open('settings', 2); press(ui, 'ok');
  assert.equal(ui.prefs.theme, 'auto'); assert.match(ui.notice, /save/);
});
test('screensaver wake consumes input and hidden/native ownership does not dispatch', () => {
  let now = 0; const actions = [], ui = new Controller({ apps, now: () => now, appIds: ['42'], dispatch: x => { actions.push(x); return true; } });
  now = 300000; assert.equal(ui.tick(), false); now++; assert.equal(ui.tick(), true); press(ui, 'ok'); assert.equal(actions.length, 0); assert.equal(ui.saver, false);
  ui.key('ok'); ui.key('ok'); assert.equal(actions.length, 1); ui.key('ok', false);
  ui.visibility(false); now += 600000; assert.equal(ui.tick(), false); press(ui, 'ok'); assert.equal(actions.length, 1);
  ui.visibility(true); press(ui, 'ok'); assert.equal(actions.length, 2);
});
test('input and TV settings actions fail closed without explicit capability', () => {
  const actions = [], ui = new Controller({ inputs: [{ id: 'fixture-input', title: 'Input', key: 'live' }], dispatch: x => { actions.push(x); return true; } });
  ui.open('top', 3); press(ui, 'ok'); ui.open('settings', ui.settingsRows().length - 1); press(ui, 'ok');
  assert.equal(actions.length, 0);
});
test('scene metadata excludes credentials and unrelated stored fields', () => {
  const saved = [], ui = new Controller({ apps: [{ id: '42', title: 'Plex', token: 'private-fixture', url: 'https://invalid/?token=private-fixture' }],
    prefs: { unrelated: 'preserve-fixture' }, save: p => saved.push(p) });
  ui.open('settings', 2); press(ui, 'ok');
  assert.equal(saved[0].unrelated, 'preserve-fixture');
  assert.doesNotMatch(JSON.stringify(ui.view()), /private-fixture|preserve-fixture/);
  assert.equal(ui.key('ok', 'true'), false);
  assert.equal(ui.action('factory-reset', { id: '42' }), false);
});
test('preference and catalog bounds reject malformed or oversized state', () => {
  for (const p of [null, [], { theme: 'remote-script' }, { shelf: ['42','42'] }, { coins: [true] }]) assert.throws(() => preferences(p));
  assert.throws(() => new Controller({ apps: [...apps, apps[0]] }));
  assert.throws(() => new Controller({ apps: Array(129).fill(apps[0]) }));
});
