#!/usr/bin/env node
/* Load-time + behaviour smoke test for the Deskbox native Home (deskbox-home)
 * (no vendor code). The fake SDK mirrors the 43Q6QV key module (sdk.js 4Ceh):
 * beforeKeydownDispatch listeners run in order and a false return stops the
 * dispatch, so default handlers never see consumed keys.
 * Run: node tools/launcher-host/native-home-deskbox.test.cjs
 */
'use strict';
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
const assert = require('node:assert/strict');
const { PARTS } = require('./build-native-deskbox-home.cjs');

// Subset of the real KEYMAP read from the TV (404 entries; no MENU name).
const KEYMAP = { BACKSPACE: 8, ENTER: 13, EXIT: 27, HOME: 36, LEFT: 37, UP: 38, RIGHT: 39,
  DOWN: 40, POWER: 400, SOUND: 404, MENU_SRC: 409, INFO: 410, VOLUME_UP: 411, VOLUME_DOWN: 412,
  MUTE: 413, CHANNEL_UP: 415, CHANNEL_DOWN: 416, RED: 420, GREEN: 421, YELLOW: 422, BLUE: 423,
  INPUT: 505, SOURCE: 505, LAUNCHER: 547, SETTINGS: 567, TOOLS: 567, ALLAPP: 615,
  FAVCHANNEL: 627, discreteFavChannel: 627 };

class Dispatch {
  constructor() { this.listeners = []; }
  addEventListener(fn, first) { first ? this.listeners.unshift(fn) : this.listeners.push(fn); }
  removeEventListener(fn) { this.listeners = this.listeners.filter(l => l !== fn); }
  execListener(e) { for (const l of this.listeners) if (l(e) === false) return false; return true; }
}

const calls = { settings: [], launch: [], change: [], push: [] };
const store = {};
let settingsThrows = false;
const keyHooks = { down: new Dispatch(), up: new Dispatch() };

class SDK {
  constructor() {
    this.key = { KEYMAP, beforeKeydownDispatch: keyHooks.down, beforeKeyupDispatch: keyHooks.up,
      lockAllKeys: () => {}, unlockAllKeys: () => {} };
    this.storage = { get: k => store[k], set: (k, v) => { store[k] = v; } };
    this.apc = { CMDMETHOD: { LAUNCHER_RECOMMEND: '52', MAINMENU: '3' }, start: () => {} };
    this.router = { isCurrentPathEqualTo: () => true,
      pushAbsolutePath: loc => { calls.push.push(loc); return Promise.resolve(); } };
    this.i18n = { t: key => key };
    this.message = { on: () => {}, off: () => {} };
    this.me = { req: () => ({
      getData: () => ({ result: [] }),
      invoke: () => {},
      open: (...args) => { calls.settings.push(args); if (settingsThrows && args.length === 1) throw new Error('x'); return 'opened'; }
    }) };
  }
}

const timers = [];
let timerSeq = 0;
const launcherRecord = { meta: {} };
const fired = [];
class FakeKeyboardEvent { constructor(type, init) { this.type = type; this.keyCode = init.keyCode; } }
const winListeners = [];
const sandbox = {
  console,
  setTimeout: (fn, ms) => { const id = ++timerSeq; timers.push({ fn, ms, id }); return id; },
  clearTimeout: id => { const t = timers.find(x => x.id === id); if (t) { t.fn = () => {}; t.cancelled = true; } },
  setInterval: () => 1,
  clearInterval: () => {},
  innerWidth: 1920,
  addEventListener: (type, fn, capture) => winListeners.push({ type, fn, capture }),
  removeEventListener: (type, fn) => {
    const i = winListeners.findIndex(l => l.type === type && l.fn === fn);
    if (i >= 0) winListeners.splice(i, 1);
  },
  document: { body: { addEventListener: () => {}, removeEventListener: () => {} } },
  KeyboardEvent: FakeKeyboardEvent,
  dispatchEvent: ev => { fired.push(ev.type + ':' + ev.keyCode); return true; },
  _V_M_: { launcher: () => ({
    name: 'Launcher', version: '1', meta: {}, page: {}, data: {}, key: {},
    init: () => {}, reset: () => {},
    route: [{ path: '/Launcher', component: () => null }, { path: '/Launcher/myApps', component: () => null }]
  }) },
  _V_SDK_: { vre: { SDK }, router: {
    // vre Router: module routes are registered under "/<MODULE_ROUTE_MAP[name]>".
    MODULE_ROUTE_MAP: { setting: '7', 7: 'setting', launcher: '3', 3: 'launcher' },
    router: { match: loc => ({ matched: loc.path === '/7/setting/quickSetting' ? [{}]
      : loc.path === '/3/Launcher' ? [launcherRecord] : [] }) },
    push: loc => { calls.push.push(Object.assign({ via: 'global' }, loc)); return Promise.resolve(); }
  } }
};
sandbox.self = sandbox;
sandbox.window = sandbox;
vm.createContext(sandbox);

PARTS.forEach(file => {
  const source = fs.readFileSync(path.join(__dirname, file), 'utf8');
  vm.runInContext(source, sandbox, { filename: file });
});

assert.equal(typeof sandbox.AlvidaaNativePlatform, 'function', 'adapter did not attach');
assert.equal(typeof sandbox.AlvidaaNativeComponent, 'function', 'component did not attach');

const stock = sandbox._V_M_.launcher();
assert.equal(stock.route.length, 2, 'other vendor routes must survive');
const component = stock.route[0].component;
assert.ok(component && typeof component === 'object', 'route component must be a component object');
assert.equal(typeof component.render, 'function', 'component needs a render function');
assert.equal(component.name, 'Launcher');
assert.equal(sandbox._V_M_.launcher(), stock, 'wrapper must be idempotent');

function h(tag, data, children) {
  return { tag, data: data || {}, children: children || [] };
}

function makeVm(apps, sources, favorites, comp) {
  comp = comp || component;
  const state = Object.assign({}, comp.data.call({}), comp.methods);
  state.apps = apps;
  state.sources = sources;
  state.favorites = favorites === undefined ? [] : favorites;
  state.width = 1920;
  state._running = true;
  state._platform = {
    changeSource: id => { calls.change.push(id); return 'switched'; },
    launchApp: id => { calls.launch.push(id); return 'started'; },
    refresh: () => {},
    stop: () => {}
  };
  return state;
}
const key = (s, code, repeat) => s.handleKey(code, !!repeat);
const plain = o => JSON.parse(JSON.stringify(o));

const APPS = [
  { appId: 1, appName: 'YouTube', img: '' },
  { appId: 2, appName: 'Netflix', img: '' },
  { appId: 3, appName: 'Prime Video', img: '' },
  { appId: 4, appName: 'Disney+', img: '' },
  { appId: 5, appName: 'Apple TV', img: '' },
  { appId: 6, appName: 'Navegador', img: '' },
  { appId: 7, appName: 'Globoplay', img: '' },
  { appId: 8, appName: 'Plex', img: '' },
  { appId: 9, appName: 'Deezer', img: '' }
];
const SOURCES = [
  { sourceId: 'TV', name: 'TV', hasSignal: true },
  { sourceId: 'HDMI1', name: 'HDMI 1', hasSignal: true, rename: 'Console' },
  { sourceId: 'HDMI2', name: 'HDMI 2', hasSignal: false },
  { sourceId: 'HDMI3', name: 'HDMI 3', signalValue: 2 },
  { sourceId: 'AVS', name: 'AV', hasSignal: false },
  { sourceId: 'AIRPLAY', name: 'AirPlay', hasSignal: true },
  { sourceId: 'MIRACAST', name: 'Screen Sharing', hasSignal: true }
];
const MANY = APPS.concat(['HBO Max', 'Paramount+', 'Spotify', 'Twitch', 'Crunchyroll']
  .map((appName, n) => ({ appId: 10 + n, appName, img: '' })));
const DEAD = SOURCES.map(x => Object.assign({}, x, { hasSignal: false, signalValue: 0 }));

// 1. Shelf: favorites when present, otherwise the first eight apps.
{
  const s = makeVm(APPS, SOURCES, ['3', '1']);
  assert.deepEqual(s.shelf().map(a => a.appId), [3, 1]);
  assert.equal(makeVm(MANY, SOURCES, []).shelf().length, 11, 'no favorites -> first eleven apps');
}

// 2. Dock: physical inputs with signal, then the four shortcuts; windowed by 4.
{
  const s = makeVm(APPS, SOURCES);
  assert.deepEqual(s.dockItems().map(d => d.source ? d.source.sourceId : d.type),
    ['HDMI1', 'HDMI3', 'library', 'picker', 'settings', 'wallpaper', 'keys']);
  s.zone = 'inputs'; s.inputIndex = 5;
  assert.equal(s.dockWindowStart(), 2, 'dock scrolls to keep the focused card visible');
  assert.deepEqual(makeVm(APPS, DEAD).dockItems().map(d => d.type),
    ['library', 'picker', 'settings', 'wallpaper', 'keys'], 'no signal -> five shortcut cards');
}

// 3. D-pad: only apps <-> dock; no top zone.
{
  const s = makeVm(APPS, DEAD);
  assert.equal(key(s, KEYMAP.UP), true, 'arrows are consumed');
  assert.equal(s.zone, 'apps', 'up from apps stays on apps');
  key(s, KEYMAP.DOWN); assert.equal(s.zone, 'inputs');
  key(s, KEYMAP.DOWN); assert.equal(s.zone, 'inputs');
  for (let i = 0; i < 9; i++) key(s, KEYMAP.RIGHT);
  assert.equal(s.inputIndex, 4);
  key(s, KEYMAP.UP); assert.equal(s.zone, 'apps');
  for (let i = 0; i < 20; i++) key(s, KEYMAP.RIGHT);
  assert.equal(s.appIndex, 8);
}

// 4. Only handled keys are consumed; system keys pass through. The 3-line key
//    (409 / 567) opens the native quick bar from the launcher itself.
{
  const s = makeVm(APPS, SOURCES);
  [KEYMAP.VOLUME_UP, KEYMAP.VOLUME_DOWN, KEYMAP.MUTE, KEYMAP.CHANNEL_UP, KEYMAP.CHANNEL_DOWN,
    KEYMAP.POWER, KEYMAP.HOME, KEYMAP.SOURCE, KEYMAP.INFO, KEYMAP.RED, KEYMAP.FAVCHANNEL]
    .forEach(code => assert.equal(key(s, code), false, 'passes to the system: ' + code));
  assert.equal(key(s, KEYMAP.BACKSPACE), false, 'Back on the home goes to the system');
  calls.push.length = 0; calls.settings.length = 0;
  assert.equal(key(s, KEYMAP.MENU_SRC), true, '409 consumed on the home');
  assert.deepEqual(plain(calls.push), [{ path: '/7/setting/quickSetting', query: { vk: 'T', from: 'launcher' } }],
    'quick bar route pushed with the setting module prefix');
  // Overlay: the Launcher route meta gets a coveredBy RegExp for the quick bar path,
  // so the SystemUI beforeResolve hook renders the bar as a cover over the Home.
  const rules = launcherRecord.meta.coveredBy;
  assert.ok(Array.isArray(rules) && rules.length === 1, 'coveredBy set on the Launcher route');
  assert.equal(Object.prototype.toString.call(rules[0]), '[object RegExp]');
  assert.ok(rules[0].test('/7/setting/quickSetting'), 'matches the quick bar path');
  assert.ok(!rules[0].test('/7/setting/settings'), 'full Settings is not covered');
  key(s, KEYMAP.MENU_SRC, true);
  assert.equal(calls.push.length, 1, 'auto-repeat does not reopen');
  assert.equal(key(s, KEYMAP.TOOLS), true, '567 opens the quick bar too');
  assert.equal(calls.push.length, 2);
  assert.equal(calls.settings.length, 0, 'not the full settings');
  s.openLibrary();
  assert.equal(key(s, KEYMAP.MENU_SRC), true, '3-line key works in the library');
  assert.equal(s.overlay, '', 'library closed under the quick bar');
  assert.equal(calls.push.length, 3);
  s.openKeys();
  assert.equal(key(s, KEYMAP.MENU_SRC), true);
  assert.equal(s.lastKey.code, 409, 'shown live in the keys modal');
  assert.equal(calls.push.length, 4, 'and the quick bar still opens');
  key(s, KEYMAP.ENTER); key(s, KEYMAP.MENU_SRC);
  assert.equal(plain(s.customKeys)[409], 'toggle_favorite', 'still bindable in capture');
  assert.equal(calls.push.length, 4, 'capture does not open the bar');
  s.overlay = ''; s.zone = 'apps';
  assert.equal(key(s, KEYMAP.MENU_SRC), true, 'remapped 409 runs its action');
  assert.equal(calls.push.length, 4);
  s.setCustom({ 659: 'open_quick' });
  assert.equal(key(s, 659), true, 'any key can be bound to the quick bar');
  assert.equal(calls.push.length, 5);
  s.setCustom({});
  assert.equal(launcherRecord.meta.coveredBy.length, 1, 'rule added once');
  launcherRecord.meta.coveredBy = 'live-tv';
  s.openQuick();
  assert.equal(launcherRecord.meta.coveredBy[0], 'live-tv', 'stock rule kept');
  assert.equal(launcherRecord.meta.coveredBy.length, 2);
  launcherRecord.meta.coveredBy = { include: ['a'], exclude: ['b'] };
  s.openQuick();
  assert.equal(launcherRecord.meta.coveredBy.include.length, 2, 'include list extended');
  assert.deepEqual(launcherRecord.meta.coveredBy.exclude, ['b']);
  launcherRecord.meta.coveredBy = undefined;
  calls.push.length = 5;
  timers.length = 0;
  // Route not registered: fall back to the full settings, never a blank page.
  const real = sandbox._V_SDK_.router.MODULE_ROUTE_MAP;
  sandbox._V_SDK_.router.MODULE_ROUTE_MAP = {};
  assert.equal(s.openQuick(), false);
  assert.equal(calls.settings.length, 1, 'fallback opens Settings');
  sandbox._V_SDK_.router.MODULE_ROUTE_MAP = real;
  s.openLibrary();
  assert.equal(key(s, KEYMAP.BACKSPACE), true, 'Back in an overlay is consumed');
  assert.equal(s.overlay, '');
}

// 5. Real dispatch path: the hook returns false only for consumed keys, and the
//    window capture listener logs every key and preventDefaults consumed ones.
{
  const s = makeVm(APPS, SOURCES);
  s.bindKeys();
  assert.equal(keyHooks.down.listeners.length, 1);
  assert.equal(keyHooks.down.execListener({ keyCode: KEYMAP.VOLUME_UP }), true, 'volume dispatches normally');
  assert.equal(keyHooks.down.execListener({ keyCode: KEYMAP.RIGHT }), false, 'arrow stops the dispatch');
  assert.equal(keyHooks.up.execListener({ keyCode: KEYMAP.RIGHT }), false, 'its key-up is consumed too');
  assert.equal(keyHooks.up.execListener({ keyCode: KEYMAP.VOLUME_UP }), true);
  const dom = winListeners.find(l => l.type === 'keydown');
  assert.ok(dom && dom.capture === true, 'window keydown listener in capture phase');
  let prevented = 0, stopped = 0;
  const ev = (keyCode, code) => ({ keyCode, code, preventDefault: () => prevented++, stopImmediatePropagation: () => stopped++ });
  keyHooks.down.execListener({ keyCode: KEYMAP.LEFT });
  dom.fn(ev(KEYMAP.LEFT, 'ArrowLeft'));
  assert.equal(prevented, 1); assert.equal(stopped, 1);
  dom.fn(ev(KEYMAP.MUTE, 'AudioVolumeMute'));
  assert.equal(prevented, 1, 'unhandled keys are never prevented');
  for (let i = 0; i < 20; i++) dom.fn(ev(1000 + i, ''));
  while (timers.length) timers.shift().fn();
  const log = JSON.parse(store['deskbox.keylog']);
  assert.equal(log.length, 15, 'keylog keeps the last 15 keys');
  assert.deepEqual(Object.keys(log[0]).sort(), ['code', 'keyCode', 'name', 't']);
  s.unbindKeys();
  assert.equal(keyHooks.down.listeners.length, 0, 'hooks removed on stop');
}

// 6. OK dispatch: app, active input, shortcuts; OK repeats are ignored.
{
  calls.launch.length = 0; calls.change.length = 0; calls.settings.length = 0;
  const s = makeVm(APPS, SOURCES);
  s.zone = 'apps'; s.appIndex = 2; key(s, KEYMAP.ENTER);
  assert.deepEqual(calls.launch, [3]);
  key(s, KEYMAP.ENTER, true);
  assert.deepEqual(calls.launch, [3], 'auto-repeat of OK does nothing');
  s.zone = 'inputs'; s.inputIndex = 0; key(s, KEYMAP.ENTER);
  assert.deepEqual(calls.change, ['HDMI1']);
  s.inputIndex = 2; key(s, KEYMAP.ENTER); assert.equal(s.overlay, 'library');
  s.overlay = ''; s.inputIndex = 3; key(s, KEYMAP.ENTER); assert.equal(s.overlay, 'inputs');
  s.overlay = ''; s.inputIndex = 4; key(s, KEYMAP.ENTER);
  assert.deepEqual(calls.settings[calls.settings.length - 1], ['settings'], 'TV Settings');
  s.inputIndex = 5; key(s, KEYMAP.ENTER); assert.equal(s.overlay, 'wallpaper', 'Wallpaper');
  key(s, KEYMAP.BACKSPACE);
  s.inputIndex = 6; key(s, KEYMAP.ENTER); assert.equal(s.overlay, 'keys', 'Remote Keys');
}

// 7. Settings fallback when the plain call throws.
{
  calls.settings.length = 0; settingsThrows = true;
  makeVm(APPS, SOURCES).openSettings();
  settingsThrows = false;
  assert.equal(calls.settings.length, 2);
  assert.equal(calls.settings[1][1].vk, 'T');
}

// 8. Favorites: header button toggles immediately, persists and survives OK repeat.
{
  delete store['deskbox.favorites'];
  const s = makeVm(APPS, SOURCES, ['1']);
  s.openLibrary(); s.libIndex = 2;
  key(s, KEYMAP.UP);
  assert.equal(s.libFocus, 'fav');
  const rev = s.favRev;
  key(s, KEYMAP.ENTER);
  key(s, KEYMAP.ENTER, true);
  assert.deepEqual(s.favorites, ['1', '3'], 'one press = one toggle, repeat ignored');
  assert.equal(s.favRev, rev + 1, 'render dependency bumped');
  assert.deepEqual(store['deskbox.favorites'], ['1', '3'], 'persisted');
  assert.deepEqual(s.shelf().map(a => a.appId), [1, 3], 'home shelf follows immediately');
  key(s, KEYMAP.ENTER);
  assert.deepEqual(s.favorites, ['1']);
  assert.equal(s.overlay, 'library', 'button keeps the library open');
}

// 9. Keys modal: live capture, bind, unbind, reserved keys, clear, persistence.
{
  delete store['deskbox.keymap.custom'];
  const s = makeVm(APPS, SOURCES, ['1', '2']);
  s.openKeys();
  assert.equal(key(s, KEYMAP.FAVCHANNEL), true, 'any key is shown, not passed on');
  assert.equal(s.lastKey.code, 627);
  assert.equal(s.lastKey.name, 'FAVCHANNEL/discreteFavChannel');
  assert.equal(key(s, KEYMAP.VOLUME_UP), false, 'volume still works inside the modal');
  key(s, KEYMAP.ENTER);
  assert.equal(s.capturing, 'toggle_favorite');
  key(s, KEYMAP.RIGHT);
  assert.equal(s.capturing, 'toggle_favorite', 'reserved key refused');
  assert.match(s.keysMsg, /reserved/);
  key(s, KEYMAP.FAVCHANNEL);
  assert.equal(s.capturing, '');
  assert.deepEqual(plain(s.customKeys), { 627: 'toggle_favorite' });
  assert.deepEqual(JSON.parse(store['deskbox.keymap.custom']), { 627: 'toggle_favorite' });
  key(s, KEYMAP.DOWN); key(s, KEYMAP.ENTER); key(s, KEYMAP.FAVCHANNEL);
  assert.deepEqual(plain(s.customKeys), { 627: 'open_library' }, 'rebinding moves the key');
  key(s, KEYMAP.ENTER); key(s, KEYMAP.FAVCHANNEL);
  assert.deepEqual(plain(s.customKeys), {}, 'same key again unbinds');
  key(s, KEYMAP.ENTER); key(s, KEYMAP.BACKSPACE);
  assert.equal(s.capturing, '', 'Back cancels capture');
  assert.equal(s.overlay, 'keys');
  s.keysIndex = 0; key(s, KEYMAP.ENTER); key(s, KEYMAP.RED);
  s.keysIndex = 5; key(s, KEYMAP.ENTER);
  assert.deepEqual(plain(s.customKeys), {}, 'clear-all row');
  key(s, KEYMAP.BACKSPACE);
  assert.equal(s.overlay, '');
  // Reload restores the saved map, reserved codes are dropped.
  store['deskbox.keymap.custom'] = JSON.stringify({ 627: 'toggle_favorite', 38: 'open_library', 420: 'bogus' });
  const fresh = makeVm(APPS, SOURCES, ['1', '2']);
  assert.deepEqual(plain(fresh.customKeys), { 627: 'toggle_favorite' });
}

// 10. Remapped keys run their action and override the system default.
{
  calls.settings.length = 0;
  const s = makeVm(APPS, SOURCES, ['1', '2']);
  s.customKeys = { 627: 'toggle_favorite', 420: 'open_library', 421: 'open_inputs', 422: 'open_settings' };
  s.zone = 'apps'; s.appIndex = 1;
  assert.equal(key(s, 627), true, 'heart remap consumed on the home');
  assert.deepEqual(s.favorites, ['1'], 'focused favorite removed');
  key(s, 627, true);
  assert.deepEqual(s.favorites, ['1'], 'repeat ignored');
  s.zone = 'inputs';
  assert.equal(key(s, 627), true, 'consumed even without a target');
  assert.match(s.toast, /Focus an app/);
  key(s, 420); assert.equal(s.overlay, 'library');
  s.libIndex = 4; key(s, 627);
  assert.deepEqual(s.favorites, ['1', '5'], 'heart in the library pins the selected app');
  key(s, 421); assert.equal(s.overlay, 'inputs');
  key(s, 422); assert.equal(calls.settings.length, 1); assert.equal(s.overlay, '');
}

function walk(node, fn) {
  if (!node || typeof node !== 'object') return;
  fn(node);
  (node.children || []).forEach(child => walk(child, fn));
}

// 11. Render: centered clock/date, no top buttons, flex apps row, overlays.
{
  const s = makeVm(APPS, SOURCES, ['1', '2', '3', '4', '5', '6', '7']);
  s.now = new Date(2026, 11, 7, 17, 30);
  s.zone = 'apps'; s.appIndex = 0;
  const vnode = component.render.call(s, h);
  assert.equal(vnode.data.attrs.id, 'deskbox-native');
  const stage = vnode.children[0];
  assert.equal(stage.data.style.width, '1920px');
  const text = JSON.stringify(vnode);
  assert.match(text, /"17:30"/);
  assert.match(text, /MON, DEC 7/, 'English is the default language');
  let clock = null;
  walk(stage, n => { if (n.children && n.children.some(c => c && c.children && c.children[0] === '17:30')) clock = n; });
  assert.ok(clock, 'clock block found');
  const left = parseInt(clock.data.style.left, 10), width = parseInt(clock.data.style.width, 10);
  assert.equal(left + width / 2, 960, 'clock/date centered on the screen');
  assert.equal(clock.data.style.textAlign, 'center');
  assert.ok(!/Biblioteca de Apps|"aria-label":"Ajustes"/.test(text), 'top-bar buttons removed');
  assert.match(text, /"VIDAA TV"/, 'device fallback when the SDK has no model');
  assert.match(text, /Connected/);
  assert.match(text, /Console/);
  assert.ok(!/Remote Keys/.test(text), 'with two live inputs the keys card is off-window');
  const idle = makeVm(APPS, DEAD, ['1']);
  assert.match(JSON.stringify(component.render.call(idle, h)), /"Wallpaper"/, 'fourth card when no input has signal');
  assert.ok(!/AirPlay|Screen Sharing/.test(text));
  const appRow = v => { let r = null; walk(v, n => { if (n.data && n.data.attrs && n.data.attrs['data-row'] === 'apps') r = n; }); return r; };
  const row = appRow(stage);
  const outer = row.children.map(c => parseInt(c.data.style.flex.split(' ')[2], 10) +
    2 * parseInt(c.data.style.border, 10));
  assert.ok(outer.every(w => w === 148), 'every card 148px in the flow, focused included');
  assert.ok(row.children.every(c => c.data.style.width === '142px' && c.data.style.height === '142px'));
  assert.equal(row.data.style.left, '76px', '76px side margin');
  assert.equal(row.data.style.width, '1768px', '1768px usable width');
  assert.equal(row.children[0].data.style.transform, 'scale(1.18)', 'focused card grows by transform');
  assert.equal(row.children[0].data.style.transformOrigin, '50% 100%', 'from the bottom center');
  assert.equal(row.children[1].data.style.transform, 'scale(1)');
  assert.equal(row.children[1].data.style.marginLeft, '14px', 'gap 14px');
  assert.ok(74 * (1.18 - 1) <= 14, 'scaled card stays inside the gap');
  assert.equal(11 * 148 + 10 * 14, 1768, 'eleven cards = 1768px');
  assert.equal(76 + 1768 + 76, 1920, 'centered stage');
  assert.ok(!/"more-(left|right)"/.test(text), 'seven favorites: no scroll hints');
  assert.match(text, /"data-hint":"app-name"/, 'focused name label');
  // Icon art is inset 12px inside a #161B24 slot.
  const slot = row.children[1].children[0];
  assert.equal(slot.data.style.backgroundColor, '#161B24');
  assert.equal(slot.children[0].data.style.left, '12px');
  assert.equal(slot.children[0].data.style.top, '12px');
  assert.equal(slot.children[0].data.style.width, '118px');
  // Dock: 7 cards, 4 visible -> right hint at the start, left at the end.
  assert.ok(/"dock-more-right"/.test(text) && !/"dock-more-left"/.test(text), 'dock right hint');
  {
    const d = makeVm(APPS, SOURCES, ['1']);
    d.zone = 'inputs'; d.inputIndex = 6;
    const dt = JSON.stringify(component.render.call(d, h));
    assert.ok(/"dock-more-left"/.test(dt) && !/"dock-more-right"/.test(dt), 'dock left hint at the end');
    d.inputIndex = 4;
    const dm = JSON.stringify(component.render.call(d, h));
    assert.ok(/"dock-more-left"/.test(dm) && /"dock-more-right"/.test(dm), 'both dock hints in the middle');
  }
  // Focus move (e.g. HBO Max -> Paramount+) changes only transforms: no layout change.
  const many = makeVm(MANY, SOURCES, MANY.map(a => String(a.appId)));
  many.zone = 'apps'; many.appIndex = 3;
  const before = appRow(component.render.call(many, h));
  key(many, KEYMAP.RIGHT);
  const after = appRow(component.render.call(many, h));
  assert.equal(many.appWindowStart(), 0, 'no scroll while the focus is inside the window');
  const layout = r => r.children.map(c => [c.data.style.flex, c.data.style.width, c.data.style.height, c.data.style.marginLeft]);
  assert.deepEqual(layout(before), layout(after), 'flex/width/height/margins identical');
  assert.equal(after.children.length, 11, 'eleven visible');
  assert.equal(after.children[4].data.style.transform, 'scale(1.18)');
  assert.equal(after.children[3].data.style.transform, 'scale(1)');
  // Window: scrolls only at the edge, hints on both sides when needed.
  many.appIndex = 0; many.shelfStart = 0; many.clamp();
  const m0 = JSON.stringify(component.render.call(many, h));
  assert.ok(/"more-right"/.test(m0) && !/"more-left"/.test(m0), 'right hint only at the start');
  for (let i = 0; i < 10; i++) key(many, KEYMAP.RIGHT);
  assert.equal(many.appIndex, 10); assert.equal(many.appWindowStart(), 1, 'scrolls one at the last slot');
  for (let i = 0; i < 7; i++) key(many, KEYMAP.LEFT);
  assert.equal(many.appWindowStart(), 1, 'moving back inside the window does not scroll');
  const mid = JSON.stringify(component.render.call(many, h));
  assert.ok(/"more-left"/.test(mid) && /"more-right"/.test(mid), 'both hints in the middle');
  for (let i = 0; i < 20; i++) key(many, KEYMAP.RIGHT);
  const m1 = JSON.stringify(component.render.call(many, h));
  assert.ok(/"more-left"/.test(m1) && !/"more-right"/.test(m1), 'left hint after scrolling to the end');
  assert.match(m1, /"opacity":0.75/);
  assert.ok(!/backgroundSize":"cover/.test(text));
  s.openLibrary();
  const libText = JSON.stringify(component.render.call(s, h));
  assert.match(libText, /"backgroundColor":"#0B0E14"/);
  assert.match(libText, /BACK: Close/);
  assert.match(libText, /Remove YouTube/);
  assert.match(libText, /#FACC15/);
  {
    let strip = null;
    const lib = component.render.call(s, h);
    walk(lib, n => { if (!strip && n.data && n.data.style && n.data.style.height === '44px' &&
      n.children.length === 2) strip = n; });
    assert.ok(strip, 'favorite strip found');
    assert.equal(strip.children[0].data.style.position, 'relative', 'star first');
    assert.equal(strip.children[0].data.style.marginRight, '6px', '6px between star and title');
    assert.equal(typeof strip.children[1].children[0], 'string', 'title after the star');
  }
  s.customKeys = { 627: 'toggle_favorite' };
  assert.match(JSON.stringify(component.render.call(s, h)), /Key 627 FAVCHANNEL: Pin/,
    'library hint names the bound key');
  s.openKeys(); s.lastKey = { code: 627, name: 'FAVCHANNEL/discreteFavChannel' };
  const keysText = JSON.stringify(component.render.call(s, h));
  assert.match(keysText, /Remote Keys/);
  assert.match(keysText, /"627"/);
  assert.match(keysText, /Pin\/Unpin in Favorites/);
  assert.match(keysText, /Clear all bindings/);
  s.openPicker();
  const pickText = JSON.stringify(component.render.call(s, h));
  ['TV', 'Console', 'HDMI 2', 'HDMI 3', 'AV'].forEach(name => assert.ok(pickText.includes('"' + name + '"'), name));
  assert.ok(!/svg|canvas|backdrop-filter|v-op-ic/.test(text + libText + keysText + pickText));
}

// 13. Wallpaper picker: live preview, OK saves deskbox.wallpaper, Back cancels.
{
  delete store['deskbox.wallpaper'];
  const s = makeVm(APPS, DEAD, ['1']);
  const wpOf = v => { let id = null; walk(v, n => { if (!id && n.data && n.data.attrs && n.data.attrs['data-wallpaper']) id = n.data.attrs['data-wallpaper']; }); return id; };
  assert.equal(s.wallpaper, 'dynamic', 'default Dynamic');
  assert.equal(wpOf(component.render.call(s, h)), 'dynamic');
  s.zone = 'inputs'; s.inputIndex = 3; key(s, KEYMAP.ENTER);
  assert.equal(s.overlay, 'wallpaper');
  const panelText = JSON.stringify(component.render.call(s, h));
  ['Dynamic', 'Emerald Carbon', 'Midnight Blue', 'Emerald Aurora', 'Deep Crimson', 'Pure OLED Black']
    .forEach(name => assert.ok(panelText.includes('"' + name + '"'), name));
  assert.match(panelText, /data:image\/png;base64,/, 'PNG tiles embedded');
  key(s, KEYMAP.RIGHT); key(s, KEYMAP.RIGHT);
  assert.equal(wpOf(component.render.call(s, h)), 'midnight', 'preview while navigating');
  assert.equal(store['deskbox.wallpaper'], undefined, 'not saved before OK');
  key(s, KEYMAP.BACKSPACE);
  assert.equal(s.overlay, '');
  assert.equal(wpOf(component.render.call(s, h)), 'dynamic', 'Back restores the saved wallpaper');
  s.openWallpaper();
  for (let i = 0; i < 9; i++) key(s, KEYMAP.RIGHT);
  assert.equal(s.wpIndex, 5);
  key(s, KEYMAP.ENTER);
  assert.equal(store['deskbox.wallpaper'], 'oled', 'OK saves');
  assert.equal(s.overlay, '');
  const oled = component.render.call(s, h);
  assert.equal(wpOf(oled), 'oled');
  assert.match(JSON.stringify(oled), /"background":"#000000"/);
  assert.match(JSON.stringify(oled), /Pure OLED Black/, 'dock card shows the current choice');
  assert.equal(makeVm(APPS, DEAD).wallpaper, 'oled', 'restored on reload');
  store['deskbox.wallpaper'] = 'bogus';
  assert.equal(makeVm(APPS, DEAD).wallpaper, 'dynamic', 'unknown id ignored');
  store['deskbox.wallpaper'] = 'carbon';
  const carbon = JSON.stringify(component.render.call(makeVm(APPS, DEAD), h));
  assert.match(carbon, /"backgroundRepeat":"repeat"/, 'carbon tile layer');
  assert.ok(!/blur/.test(carbon));
  // One gradient per layer div (the TV rendered only the first radial of a list).
  store['deskbox.wallpaper'] = 'aurora';
  const aurora = component.render.call(makeVm(APPS, DEAD), h);
  let base = null;
  walk(aurora, n => { if (!base && n.data && n.data.attrs && n.data.attrs['data-wallpaper'] === 'aurora') base = n; });
  assert.equal(base.children.length, 4, 'aurora: base + 3 glows');
  base.children.forEach(c => assert.equal((c.data.style.background.match(/gradient\(/g) || []).length, 1));
  delete store['deskbox.wallpaper'];
}

// 14. Quick bar first focus: the bar's VList.focus2(0); fallback 3 Left keys.
{
  const s = makeVm(APPS, SOURCES);
  timers.length = 0;
  const focused = [];
  const list = { focus2: i => focused.push(i) };
  const page = { $options: { name: 'quickSetting' }, $refs: { normalModeRef: { $refs: { normalListRef: list } } } };
  const item = { $options: { name: 'VListItem' }, $parent: { $options: {}, $parent: page } };
  sandbox._V_SDK_.focus = { getFocusVue: () => null };
  s.openQuick();
  timers.shift().fn();                                   // first try: bar not mounted yet
  assert.equal(focused.length, 0);
  sandbox._V_SDK_.focus.getFocusVue = () => item;
  timers.shift().fn();
  assert.deepEqual(focused, [0], 'focus moved to the first entry, "All settings" (index 0)');
  assert.equal(sandbox.__deskboxQuickFocus, 'focus2');
  assert.equal(timers.length, 0, 'no more retries');
  // Fallback: the list never appears -> Left (37) x3 after the retries.
  sandbox._V_SDK_.focus.getFocusVue = () => null;
  fired.length = 0;
  s.openQuick();
  while (timers.length) timers.shift().fn();
  assert.equal(sandbox.__deskboxQuickFocus, 'keys');
  assert.deepEqual(fired, ['keydown:37', 'keyup:37', 'keydown:37', 'keyup:37', 'keydown:37', 'keyup:37']);
  delete sandbox._V_SDK_.focus;
}

// 15. Custom wallpapers: native folder listing + deskbox.wallpaper.custom.
{
  delete store['deskbox.wallpaper'];
  const reads = [], lists = [];
  sandbox._V_SDK_.biz = { file: {
    getFilelist: (dir, rootId) => { lists.push([dir, rootId]); return 'praia.jpg,notes.txt,a/b.png,Noite.PNG,praia.jpg'; },
    readWithBase64: (rel, rootId) => { reads.push([rel, rootId]); return rel.indexOf('broken') >= 0 ? '' : 'QUJD'.repeat(40); }
  } };
  store['deskbox.wallpaper.custom'] = ['/var/local/alvidaa/broken.png', 'https://example.invalid/w.jpg'];
  const s = makeVm(APPS, DEAD, ['1']);
  s.openWallpaper();
  assert.deepEqual(lists, [['local/alvidaa/wallpapers', 8]], 'listed relative to PATH.VAR');
  assert.deepEqual(plain(s.customWps.map(w => w.id)),
    ['file:Noite.PNG', 'file:praia.jpg', 'custom:/var/local/alvidaa/broken.png', 'custom:https://example.invalid/w.jpg'],
    'only .jpg/.png names, no subpaths, no duplicates');
  assert.equal(s.allWallpapers().length, 10);
  const panel = JSON.stringify(component.render.call(s, h));
  assert.match(panel, /Put \.jpg\/\.png images in \/var\/local\/alvidaa\/wallpapers\/ to use your own wallpaper/);
  assert.ok(/"wp-more-right"/.test(panel) && !/"wp-more-left"/.test(panel), 'six thumbs, right hint');
  for (let i = 0; i < 7; i++) key(s, KEYMAP.RIGHT);
  assert.equal(s.wpIndex, 7);
  const prev = component.render.call(s, h);
  const prevText = JSON.stringify(prev);
  assert.match(prevText, /"data-wallpaper":"file:praia.jpg"/, 'live preview of the photo');
  assert.match(prevText, /data:image\/jpeg;base64,QUJD/);
  assert.ok(/"wp-more-left"/.test(prevText), 'left hint after scrolling');
  assert.ok(reads.some(r => r[0] === 'local/alvidaa/wallpapers/praia.jpg' && r[1] === 8));
  key(s, KEYMAP.ENTER);
  assert.equal(store['deskbox.wallpaper'], 'file:praia.jpg', 'custom id saved');
  const again = makeVm(APPS, DEAD, ['1']);
  assert.equal(again.wallpaper, 'file:praia.jpg', 'restored on reload');
  again.loadCustomWallpapers();
  assert.match(JSON.stringify(component.render.call(again, h)), /"data-wallpaper":"file:praia.jpg"/);
  // Unreadable image: "Image unavailable" thumb, Dynamic layers behind.
  s.openWallpaper(); s.wpIndex = 8;
  const broken = JSON.stringify(component.render.call(s, h));
  assert.match(broken, /Image unavailable/);
  assert.ok(reads.some(r => r[0] === 'local/alvidaa/broken.png'), '/var/... path made relative');
  assert.match(broken, /"data-wallpaper":"custom:\/var\/local\/alvidaa\/broken.png"/);
  assert.match(broken, /radial-gradient/, 'falls back to the Dynamic gradients');
  s.wpIndex = 9;
  assert.match(JSON.stringify(component.render.call(s, h)), /https:\/\/example.invalid\/w.jpg/, 'URL used as is');
  key(s, KEYMAP.BACKSPACE);
  // No file API: built-ins only.
  delete sandbox._V_SDK_.biz; delete store['deskbox.wallpaper.custom'];
  const plainVm = makeVm(APPS, DEAD);
  plainVm.loadCustomWallpapers();
  assert.equal(plainVm.allWallpapers().length, 6);
  delete store['deskbox.wallpaper'];
}

// 16. Backdrop outside the router views: wallpaper behind setting pages opened
//     over the Home; hidden on the Home itself and when the Home is not below.
{
  const made = [];
  const el = () => {
    const node = { style: {}, children: [], attrs: {}, parentNode: null,
      appendChild(c) { c.parentNode = node; node.children.push(c); return c; },
      removeChild(c) { node.children.splice(node.children.indexOf(c), 1); c.parentNode = null; },
      get firstChild() { return node.children[0] || null; },
      setAttribute(k, v) { node.attrs[k] = String(v); }, getAttribute(k) { return k in node.attrs ? node.attrs[k] : null; } };
    Object.defineProperty(node.style, 'cssText', { set(v) { node.css = v; }, get() { return node.css; } });
    made.push(node); return node;
  };
  const body = el();
  body.insertBefore = (c, ref) => { c.parentNode = body; body.children.unshift(c); return c; };
  body.addEventListener = () => {}; body.removeEventListener = () => {};
  const realDoc = sandbox.document;
  sandbox.document = { body, createElement: () => el() };
  const R = sandbox._V_SDK_.router;
  R.STACK = { value: [{ moduleName: 'launcher', name: 'Launcher' }] };
  const hooks = [];
  R.router.afterEach = fn => hooks.push(fn);
  store['deskbox.wallpaper'] = 'crimson';
  const s = makeVm(APPS, DEAD);
  s.watchRoutes();
  s.watchRoutes();
  assert.equal(hooks.length, 1, 'one afterEach hook');
  assert.equal(s.syncMirror(), false, 'hidden on the Home');
  R.STACK.value.push({ moduleName: 'setting', name: 'settings' });
  hooks[0]();
  const layer = sandbox.__deskboxBackdrop;
  assert.ok(layer && body.children[0] === layer, 'first child of body, outside the router views');
  assert.match(layer.css, /z-index:0/);
  assert.equal(layer.style.display, 'block', 'shown under Settings / quick bar');
  assert.equal(layer.attrs['data-wp'], 'crimson');
  assert.ok(layer.children.length >= 2 && layer.children.every(c => (String(c.style.background || '').match(/gradient\(/g) || []).length <= 1),
    'one gradient per layer div');
  R.STACK.value = [{ moduleName: 'live-tv', name: 'livetv' }, { moduleName: 'setting', name: 'quickSetting' }];
  hooks[0]();
  assert.equal(layer.style.display, 'none', 'never over live TV / HDMI');
  R.STACK.value = [{ moduleName: 'launcher', name: 'Launcher' }];
  hooks[0]();
  assert.equal(layer.style.display, 'none');
  sandbox.document = realDoc;
  delete R.STACK; delete R.router.afterEach;
  delete sandbox.__deskboxBackdrop; delete sandbox.__deskboxRouteHook; delete sandbox.__deskboxHome;
  delete store['deskbox.wallpaper'];
}

// 17. Storage: the factory is registered as deskbox-home and reads and writes
//     deskbox.* keys only (no other key names are consulted).
{
  assert.equal(sandbox.AlvidaaNativeComponent.variant, 'deskbox-home', 'factory registered as deskbox-home');
  const NEW = ['deskbox.favorites', 'deskbox.keymap.custom', 'deskbox.wallpaper', 'deskbox.wallpaper.custom'];
  NEW.forEach(k => delete store[k]);
  const read = [], written = [];
  const real = Object.assign({}, store);
  const spy = new Proxy(store, {
    get: (t, k) => { if (typeof k === 'string') read.push(k); return t[k]; },
    set: (t, k, v) => { written.push(k); t[k] = v; return true; }
  });
  const sdk = new SDK();
  sdk.storage = { get: k => spy[k], set: (k, v) => { spy[k] = v; } };
  const comp = sandbox.AlvidaaNativeComponent(sdk);
  store['deskbox.favorites'] = ['3', '1'];
  store['deskbox.keymap.custom'] = JSON.stringify({ 627: 'toggle_favorite' });
  store['deskbox.wallpaper'] = 'crimson';
  store['deskbox.wallpaper.custom'] = 'https://example.invalid/own.jpg';
  const s = makeVm(APPS, SOURCES, plain(comp.data.call({}).favorites), comp);
  assert.deepEqual(plain(s.favorites), ['3', '1'], 'favorites from deskbox.favorites');
  assert.deepEqual(plain(s.customKeys), { 627: 'toggle_favorite' }, 'bindings from deskbox.keymap.custom');
  assert.equal(s.wallpaper, 'crimson', 'wallpaper from deskbox.wallpaper');
  s.loadCustomWallpapers();
  assert.equal(plain(s.customWps.map(w => w.id))[0], 'custom:https://example.invalid/own.jpg');
  s.toggleFavorite(APPS[4]);
  s.setCustom({ 628: 'open_library' });
  s.openWallpaper(); s.wpIndex = 0; s.saveWallpaper();
  s.logKey({ keyCode: 1, code: '' });
  while (timers.length) timers.shift().fn();
  assert.ok(read.length >= 4 && read.every(k => /^deskbox\./.test(k)), 'reads only deskbox.*: ' + read.join(','));
  assert.ok(written.length >= 3 && written.every(k => /^deskbox\./.test(k)), 'writes only deskbox.*: ' + written.join(','));
  assert.deepEqual(plain(store['deskbox.favorites']), ['3', '1', '5']);
  assert.equal(store['deskbox.wallpaper'], 'dynamic');
  Object.keys(store).forEach(k => delete store[k]);
  Object.assign(store, real);
  NEW.forEach(k => delete store[k]);
}

// 18. Both rows share the 1768px stage (76..1844); chevrons 32px from the edges.
{
  const s = makeVm(MANY, SOURCES, MANY.map(a => String(a.appId)));
  s.zone = 'apps'; s.appIndex = 0; s.clamp();
  const v = component.render.call(s, h);
  const dock = [];
  walk(v, n => { if (n.data && n.data.style && n.data.style.top === '896px' && n.data.attrs && n.data.attrs.role === 'button') dock.push(n); });
  assert.equal(dock.length, 4);
  assert.deepEqual(dock.map(n => n.data.style.left), ['76px', '523px', '970px', '1417px'], 'dock: 427px cards, gap 20');
  dock.forEach(n => assert.equal(parseInt(n.data.style.width, 10) + 2 * parseInt(n.data.style.border, 10), 427));
  assert.equal(1417 + 427, 76 + 1768, 'dock ends where the apps row ends');
  assert.equal(4 * 427 + 3 * 20, 1768);
  const hint = name => { let r = null; walk(v, n => { if (n.data && n.data.attrs && n.data.attrs['data-hint'] === name) r = n; }); return r; };
  assert.equal(hint('more-right').data.style.left, '1868px', 'apps › at 32px from the right edge');
  assert.equal(hint('dock-more-right').data.style.left, '1868px', 'dock › at the same x');
  assert.equal(1868 + 20, 1920 - 32);
  assert.equal(hint('more-left'), null, 'no ‹ before scrolling');
  for (let i = 0; i < 12; i++) key(s, KEYMAP.RIGHT);
  const v2 = component.render.call(s, h);
  let left = null; walk(v2, n => { if (n.data && n.data.attrs && n.data.attrs['data-hint'] === 'more-left') left = n; });
  assert.equal(left.data.style.left, '32px', '‹ at 32px after scrolling right');
  s.zone = 'inputs'; s.inputIndex = 6;
  let dl = null; walk(component.render.call(s, h), n => { if (n.data && n.data.attrs && n.data.attrs['data-hint'] === 'dock-more-left') dl = n; });
  assert.equal(dl.data.style.left, '32px');
  // 11 cards end at 1844 too.
  assert.equal(76 + 11 * 148 + 10 * 14, 1844);
}

// 19. Library: only the visible rows + one margin row, keyed, clipped.
{
  const LOTS = Array.from({ length: 70 }, (_, n) => ({ appId: 100 + n, appName: 'App ' + n, img: '' }));
  const s = makeVm(LOTS, SOURCES, ['100']);
  timers.length = 0;
  s.openLibrary();
  const cellsOf = v => { const out = []; walk(v, n => { if (n.data && n.data.attrs && n.data.attrs['data-lib-index'] != null) out.push(n); }); return out; };
  assert.equal(cellsOf(component.render.call(s, h)).length, 30, 'first paint: visible rows only');
  const lt = timers.filter(x => !x.cancelled && x.ms === 250);
  assert.equal(lt.length, 1, 'margin row scheduled after the first paint');
  lt[0].fn();
  assert.equal(s.libMargin, true);
  const trackY = () => { let y = null; walk(component.render.call(s, h), n => { if (n.data && n.data.attrs && n.data.attrs['data-lib-track']) y = parseInt(/translateY\((-?\d+)px\)/.exec(n.data.style.transform)[1], 10); }); return y; };
  const screenTop = n => parseInt(n.data.style.top, 10) + trackY();
  const c0 = cellsOf(component.render.call(s, h));
  assert.equal(c0.length, 36, '5 visible rows + 1 margin row (not 70)');
  assert.equal(new Set(c0.map(n => n.data.key)).size, 36, 'unique keys');
  let viewport = null;
  walk(component.render.call(s, h), n => { if (n.data && n.data.attrs && n.data.attrs['data-lib-viewport']) viewport = n; });
  assert.equal(viewport.data.style.overflow, 'hidden');
  const vh = parseInt(viewport.data.style.height, 10);
  const margin = c0.filter(n => screenTop(n) >= vh);
  assert.equal(margin.length, 6, 'margin row below the viewport, clipped');
  // Scrolling one row keeps the shared cells (same keys) and adds one row.
  for (let i = 0; i < 3; i++) key(s, KEYMAP.DOWN);
  assert.equal(s.libStartRow(), 1);
  const c1 = cellsOf(component.render.call(s, h));
  const k0 = new Set(c0.map(n => n.data.key));
  assert.equal(c1.filter(n => k0.has(n.data.key)).length, 30, 'five rows reused by key');
  const same = c1.find(n => n.data.key === c0[12].data.key);
  assert.equal(same.data.style.top, c0[12].data.style.top, 'cells keep their style: only the track moves');
  assert.equal(trackY(), 14 - 176);
  // At the end the margin row is the previous one, above the viewport.
  s.libIndex = 69;
  const cEnd = cellsOf(component.render.call(s, h));
  assert.equal(cEnd.length, 34);
  assert.equal(cEnd[0].data.attrs['data-lib-index'], '36');
  assert.ok(screenTop(cEnd[0]) < 0, 'previous row above the viewport');
  const focused = cEnd.find(n => n.data.attrs['data-lib-index'] === '69');
  assert.equal(focused.data.style.transform, 'scale(1.04)');
  assert.equal(focused.data.style.left, (76 + 3 * (258 + 44)) + 'px', 'grid on the 1768px stage');
  assert.equal(6 * 258 + 5 * 44, 1768);
  s.closeOverlay();
  assert.equal(s.libMargin, false, 'margin row dropped on close');
}

// 20. Dynamic tint: applied once the focus rests 120 ms (held arrows).
{
  delete store['deskbox.wallpaper'];
  const s = makeVm(MANY, SOURCES, MANY.map(a => String(a.appId)));
  s.zone = 'apps'; s.appIndex = 0;
  timers.length = 0;
  s.clamp();
  timers.filter(t => !t.cancelled).forEach(t => t.fn());
  const first = s.tintKey;
  assert.equal(first, MANY[0].appName);
  const bg = () => { let b = null; walk(component.render.call(s, h), n => { if (!b && n.data && n.data.attrs && n.data.attrs['data-wallpaper']) b = JSON.stringify(n.children.map(c => c.data.style)); }); return b; };
  const before = bg();
  timers.length = 0;
  for (let i = 0; i < 5; i++) key(s, KEYMAP.RIGHT, i > 0);
  assert.equal(s.tintKey, first, 'no tint change while moving');
  assert.equal(bg(), before, 'background untouched during the burst');
  const live = timers.filter(t => !t.cancelled);
  assert.equal(live.length, 1, 'one pending timer (debounced)');
  assert.equal(live[0].ms, 120);
  live[0].fn();
  assert.equal(s.tintKey, MANY[5].appName, 'tint follows the resting focus');
  assert.notEqual(bg(), before);
  s.stop();
}

// 21. Wallpaper picker: thumbnails at thumbnail size, cache released on close.
{
  delete store['deskbox.wallpaper'];
  sandbox._V_SDK_.biz = { file: { getFilelist: () => 'praia.jpg,noite.png', readWithBase64: () => 'QUJD'.repeat(40) } };
  const s = makeVm(APPS, DEAD, ['1']);
  s.openWallpaper();
  const panelOf = v => { let p = null; walk(v, n => { if (n.data && n.data.attrs && n.data.attrs['data-panel'] === 'wallpaper') p = n; }); return p; };
  const pane = panelOf(component.render.call(s, h));
  let big = 0; pane.children.forEach(ch => walk(ch, n => { if (n.data && n.data.style && n.data.style.width === '1920px') big++; }));
  assert.equal(big, 0, 'no 1920px layers inside the picker');
  const thumbs = pane.children.filter(n => n.data && n.data.attrs && n.data.attrs['data-wallpaper-option']);
  assert.deepEqual(plain(thumbs.map(n => n.data.style.left)), ['76px', '374px', '672px', '970px', '1268px', '1566px'], '6 x 278 + 5 x 20');
  assert.equal(1566 + 278, 1844);
  const carbon = thumbs.find(n => n.data.attrs['data-wallpaper-option'] === 'carbon');
  assert.ok(carbon.data.key, 'keyed thumbnails');
  const radial = carbon.children.map(c => c.data.style.background || '').find(b => /1300px|184\.2px/.test(b));
  assert.match(radial, /184\.2px 107\.7px/, 'radii scaled to the 272px thumbnail');
  for (let i = 0; i < 7; i++) key(s, KEYMAP.RIGHT);
  component.render.call(s, h);
  assert.ok(Object.keys(s._wpCache).length >= 2, 'images read while browsing');
  key(s, KEYMAP.BACKSPACE);
  assert.equal(panelOf(component.render.call(s, h)), null, 'picker unmounted');
  assert.deepEqual(plain(Object.keys(s._wpCache)), [], 'cached image data released (built-in saved)');
  s.openWallpaper(); s.wpIndex = 6; key(s, KEYMAP.ENTER);
  assert.equal(s.wallpaper, 'file:noite.png');
  component.render.call(s, h);
  assert.deepEqual(plain(Object.keys(s._wpCache)), ['file:noite.png'], 'only the saved picture kept');
  delete sandbox._V_SDK_.biz; delete store['deskbox.wallpaper'];
}

// 22. Stable keys: moving the focus apps -> dock never lets Vue patch one
//     element into another (the "All Apps" card reused the rotated
//     chevron element on the TV and animated from rotate(45deg)).
{
  const s = makeVm(MANY, DEAD, MANY.map(a => String(a.appId)));
  s.zone = 'apps'; s.appIndex = 0; s.clamp();
  const top = v => v.children[0].children;
  const a = top(component.render.call(s, h));
  s.zone = 'inputs'; s.inputIndex = 0; s.clamp();
  const b = top(component.render.call(s, h));
  [a, b].forEach(list => {
    const keys = list.map(n => n.data.key);
    assert.ok(keys.every(k => k != null), 'every top-level node keyed');
    assert.equal(new Set(keys).size, keys.length, 'unique keys');
  });
  assert.ok(a.some(n => n.data.key === 'app-name') && !b.some(n => n.data.key === 'app-name'), 'name label leaves the list');
  const card = list => list.find(n => n.data.attrs && n.data.attrs['aria-label'] === 'All Apps');
  assert.equal(card(a).data.key, 'dock-library');
  assert.equal(card(b).data.key, 'dock-library', 'same key in both states');
  assert.ok(!/^hint-/.test(card(b).data.key));
  [card(a), card(b)].forEach(c => walk(c, n => {
    if (n.data && n.data.style) assert.ok(!/rotate/.test(n.data.style.transform || ''), 'no rotate in the card or its icon');
  }));
  assert.equal(card(b).data.style.transform, 'scale(1.02)');
  // Overlays keyed too.
  s.openLibrary();
  assert.ok(top(component.render.call(s, h)).some(n => n.data.key === 'ov-library'));
  s.closeOverlay(); s.openWallpaper();
  assert.ok(top(component.render.call(s, h)).some(n => n.data.key === 'ov-wallpaper'));
  s.closeOverlay();
}

// 23. Model and language from the TV SDK: biz.hisfactory.getProductType() and
//     biz.language state (ISO 639-2); pt-BR for Portuguese, English otherwise,
//     "VIDAA TV" when the model is missing.
{
  const realBiz = sandbox._V_SDK_.biz;
  const make = (biz, nav) => {
    if (biz === undefined) delete sandbox._V_SDK_.biz; else sandbox._V_SDK_.biz = biz;
    if (nav === undefined) delete sandbox.navigator; else sandbox.navigator = nav;
    const comp = sandbox.AlvidaaNativeComponent(new SDK());
    const s = makeVm(APPS, SOURCES, ['1', '2'], comp);
    s.now = new Date(2026, 11, 7, 17, 30);
    return { s, comp, text: () => JSON.stringify(comp.render.call(s, h)) };
  };
  const lang = code => ({ getCurrentLanguageInfoState: () => ({ value: { code } }) });
  const model = name => ({ getProductType: () => name });

  const pt = make({ language: lang('por'), hisfactory: model('43Q60QUV') });
  const home = pt.text();
  ['SEG, 7 DE DEZ', 'Conectado', '"43Q60QUV"', 'Todos os Apps', 'Entradas (HDMI / TV)', 'Sinal ativo']
    .forEach(t => assert.ok(home.includes(t), 'pt-BR home: ' + t));
  assert.ok(!/Connected|All Apps|"VIDAA TV"/.test(home), 'no English text and no fallback name');
  pt.s.openLibrary();
  assert.match(pt.text(), /VOLTAR: Fechar/);
  assert.match(pt.text(), /Remover YouTube/);
  pt.s.closeOverlay(); pt.s.openWallpaper();
  const wpText = pt.text();
  ['Dinâmico', 'Carbono Esmeralda', 'Preto OLED Puro', 'Coloque imagens .jpg/.png em', 'OK: Salvar']
    .forEach(t => assert.ok(wpText.includes(t), 'pt-BR wallpaper: ' + t));
  pt.s.closeOverlay(); pt.s.openKeys(); pt.s.handleKey(KEYMAP.ENTER, false); pt.s.handleKey(KEYMAP.RIGHT, false);
  assert.match(pt.s.keysMsg, /Tecla 39 é reservada/);
  pt.s.closeOverlay(); pt.s.zone = 'apps'; pt.s.appIndex = 0;
  pt.s.toggleFavorite(APPS[0]);
  assert.equal(pt.s.toast, 'YouTube removido dos Favoritos');

  ['pt-BR', 'pt_BR', 'PT', 'por'].forEach(code =>
    assert.match(make({ language: lang(code) }).text(), /Conectado/, 'Portuguese code ' + code));
  ['eng', 'spa', 'en-US', 'fre'].forEach(code =>
    assert.match(make({ language: lang(code) }).text(), /Connected/, code + ' -> English'));
  // No biz language state: sdk.i18n, then navigator.language; nothing -> English.
  assert.match(make(undefined, { language: 'pt-BR' }).text(), /SEG, 7 DE DEZ/, 'navigator fallback');
  assert.match(make(undefined, undefined).text(), /MON, DEC 7/);
  assert.match(make({ language: { getCurrentLanguageInfoState: () => { throw new Error('x'); } } }, undefined).text(),
    /Connected/, 'a throwing getter falls back to English');
  // Model fallback: missing, empty or throwing getter -> "VIDAA TV".
  [undefined, { hisfactory: model('') }, { hisfactory: model('  ') }, { hisfactory: model(null) },
    { hisfactory: { getProductType: () => { throw new Error('x'); } } }]
    .forEach((biz, n) => assert.match(make(biz).text(), /"VIDAA TV"/, 'fallback case ' + n));
  assert.match(make({ hisfactory: model('65A85QEVS') }).text(), /"65A85QEVS"/, 'any VIDAA model');
  if (realBiz === undefined) delete sandbox._V_SDK_.biz; else sandbox._V_SDK_.biz = realBiz;
  delete sandbox.navigator;
  delete store['deskbox.favorites'];
}

// 12. Source rules: no SVG/canvas/blur, no getLocalDate (double offset on this TV),
//     no hold-OK, only transform/opacity transitions.
{
  const src = fs.readFileSync(path.join(__dirname, 'deskbox-home.js'), 'utf8');
  assert.ok(!/<svg|data:image\/svg\+xml|<canvas/.test(src));
  assert.ok(!/backdrop-filter/.test(src));
  assert.ok(!/"[^"\n]*43Q6(0QU)?V[^"\n]*"/.test(src), 'no hardcoded model string: the model comes from the SDK');
  assert.ok(!/LEGACY|migrate\(/.test(src), 'no legacy storage migration');
  // en and pt-BR tables carry the same keys.
  const tables = vm.runInNewContext('(' + src.slice(src.indexOf('var STRINGS = {') + 'var STRINGS = '.length,
    src.indexOf('\n  };', src.indexOf('var STRINGS = {')) + 4) + ')');
  assert.deepEqual(Object.keys(tables['pt-BR']).sort(), Object.keys(tables.en).sort(), 'same string keys in en and pt-BR');
  assert.ok(!/v-op-ic/.test(src));
  assert.ok(!/getLocalDate\(\s*[^)\s]/.test(src), 'getLocalDate shifts the time twice on the 43Q6QV');
  assert.ok(!/HOLD_MS|\bokDown|okSettle|okHoldable/.test(src), 'hold-OK removed');
  assert.ok(!/FOCUS_W|FOCUS_H/.test(src), 'no width-based focus growth');
  assert.ok(!/[★☆♡♥☰▲→]/.test(src));
  const transitions = src.match(/transition:\s*"[^"]+"/g) || [];
  assert.ok(transitions.length > 0);
  transitions.forEach(value => assert.match(value, /^(?:transition:\s*")?(?:transform|opacity)/, value));
}

console.log('native-home-deskbox.test.cjs: load-time + behaviour smoke OK');
