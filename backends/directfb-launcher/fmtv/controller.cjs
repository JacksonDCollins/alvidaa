'use strict';
// Native state port of Free My TV home.js (MIT), pinned f2d984c.
// See ../FREE-MY-TV-PORT.md and the retained upstream LICENSE.
const { createLocale } = require('./locale.cjs');
const { pickShelf } = require('./shelf.cjs');
const clamp = (n, count) => Math.max(0, Math.min(Math.max(0, count - 1), n));
const TABS = ['Explore', 'Movies', 'Shows'];
const DEFAULTS = { language: 'auto', temperature: 'auto', theme: 'auto', weather: true,
  quotes: true, coins: [true, true, true, true], shelf: null, shelfConfig: '' };
function preferences(value = {}) {
  if (!value || typeof value !== 'object' || Array.isArray(value) || Buffer.byteLength(JSON.stringify(value)) > 16384) throw Error('invalid preferences');
  const p = { ...DEFAULTS, ...value };
  if (typeof p.shelfConfig !== 'string' || p.shelfConfig.length > 2592 || typeof p.language !== 'string' || p.language.length > 64 || !['auto','C','F'].includes(p.temperature) ||
      !['auto','light','dark'].includes(p.theme) || typeof p.weather !== 'boolean' || typeof p.quotes !== 'boolean' ||
      !Array.isArray(p.coins) || p.coins.length !== 4 || p.coins.some(v => typeof v !== 'boolean') ||
      (p.shelf !== null && (!Array.isArray(p.shelf) || p.shelf.length > 128 || p.shelf.some(v => typeof v !== 'string' || v.length > 80) || new Set(p.shelf).size !== p.shelf.length))) throw Error('invalid preferences');
  return { ...p, coins: p.coins.slice(), shelf: p.shelf?.slice() ?? null };
}
class Controller {
  constructor({ apps = [], inputs = [], prefs, wanted = [], locale = createLocale(), save = null,
    dispatch = () => false, appIds = [], inputIds = [], settings = false, now = Date.now, currency = 'USD' } = {}) {
    for (const list of [apps, inputs]) {
      if (!Array.isArray(list) || list.length > 128 || list.some(a => !a || typeof a.id !== 'string' || !a.id || a.id.length > 80 || typeof a.title !== 'string' || a.title.length > 120) || new Set(list.map(a => a.id)).size !== list.length) throw Error('invalid catalog');
    }
    if (!Array.isArray(wanted) || wanted.length > 32 || wanted.some(s => typeof s !== 'string' || !s || s.length > 80)) throw Error('invalid shelf configuration');
    this.wanted = wanted.map(s => s.toLowerCase());
    // Scene-facing catalogs never carry vendor launch payloads or credentials.
    const visible = a => ({ id: a.id, title: a.title,
      iconKey: typeof a.iconKey === 'string' && /^[a-zA-Z0-9_-]{1,80}$/.test(a.iconKey) ? a.iconKey : null });
    this.apps = apps.map(visible);
    this.inputs = inputs.map(a => ({ ...visible(a), key: a.key === 'live' ? 'live' : 'input', connected: a.connected === true }));
    this.prefs = preferences(prefs); this.locale = locale; locale.set(this.prefs.language);
    this.save = save; this.dispatch = dispatch; this.allowedApps = new Set(appIds); this.allowedInputs = new Set(inputIds); this.settingsAllowed = settings === true;
    this.now = now; this.currency = currency; this.zone = 'shelf'; this.index = 0; this.tab = 0; this.positions = {};
    this.held = new Set(); this.visible = true; this.saver = false; this.saverAt = 0; this.saverIndex = 0; this.lastActivity = now(); this.notice = '';
    this.feed = { Explore: [], Movies: [], Shows: [] }; this.showcase = []; this.saverPhotos = null; this.weather = null; this.quotes = [];
    if (this.wanted.length && this.prefs.shelfConfig !== this.wanted.join(',')) this.update({ shelf: null, shelfConfig: this.wanted.join(',') });
  }
  get shelf() { return pickShelf(this.apps, this.prefs.shelf, this.wanted); }
  get others() { const ids = new Set(this.shelf.map(a => a.id)); return this.apps.filter(a => !ids.has(a.id)); }
  get cards() { return this.feed[TABS[this.tab]]; }
  get languages() { return [{ code: 'auto', name: this.locale.text('Automatic') }, ...this.locale.languages()]; }
  get drawer() {
    return [...this.inputs.map(input => ({ ...input, type: 'input' })),
      { id: 'apps', title: this.locale.text('All Apps'), type: 'apps' },
      { id: 'settings', title: this.locale.text('Home Settings'), type: 'settings' },
      { id: 'tv', title: this.locale.text('TV Settings'), type: 'tv' }];
  }
  get editRows() {
    const ids = this.shelf.map(a => a.id);
    return [...this.shelf, ...this.apps.filter(a => !ids.includes(a.id))];
  }
  settingsRows() {
    const p = this.prefs, tr = k => this.locale.text(k);
    const rows = [
      { key: 'language', label: tr('Language'), value: p.language === 'auto' ? tr('Automatic') : this.languages.find(l => l.code === this.locale.language)?.name, opens: true },
      { key: 'temperature', label: tr('Temperature'), value: p.temperature === 'auto' ? tr('unit|Automatic') : '°' + p.temperature },
      { key: 'theme', label: tr('Theme'), value: tr({ auto: 'Automatic', light: 'Light', dark: 'Dark' }[p.theme]) },
      { key: 'weather', label: tr('Weather widget'), toggle: p.weather },
      { key: 'quotes', label: tr('Quotes widget'), toggle: p.quotes }
    ];
    for (let i = 0; i < (this.currency === 'BRL' ? 4 : 3); ++i) rows.push({ key: 'coin' + i,
      label: tr(['Bitcoin','Ethereum','Solana','Dollar'][i]), toggle: p.quotes && p.coins[i], disabled: !p.quotes });
    return [...rows, { key: 'shelf', label: tr('Shelf'), opens: true }, { key: 'tv', label: tr('TV Settings'), opens: true }];
  }
  open(zone, index) {
    if (!['top','cards','shelf','drawer','apps','settings','edit','language'].includes(zone)) throw Error('invalid zone');
    this.positions[this.zone] = this.index;
    this.zone = zone; this.index = clamp(index ?? this.positions[zone] ?? 0, this.items().length); this.notice = '';
  }
  items() {
    return ({ top: TABS.concat(['Live TV','Inputs','Home Settings']), cards: this.cards, shelf: this.shelf,
      drawer: this.drawer, apps: this.others, settings: this.settingsRows(), edit: this.editRows, language: this.languages })[this.zone];
  }
  update(change) {
    let next;
    try { next = preferences({ ...this.prefs, ...change }); if (this.save) this.save(next); } catch { this.notice = 'Could not save settings'; return false; }
    this.prefs = next; this.locale.set(next.language); this.notice = ''; return true;
  }
  action(type, item) {
    if (!['settings','launch','input'].includes(type)) return false;
    const allowed = type === 'settings' ? this.settingsAllowed : item &&
      (type === 'launch' ? this.allowedApps : this.allowedInputs).has(item.id);
    if (!allowed) { this.notice = 'Not available in this native build'; return false; }
    try {
      if (this.dispatch({ type, ...(item ? { id: item.id } : {}) }) === true) return true;
    } catch { /* Do not retry or fall back to stock Home. */ }
    this.notice = 'Native action was refused'; return false;
  }
  editShelf(direction) {
    const app = this.editRows[this.index]; if (!app) return;
    const ids = this.shelf.map(a => a.id), at = ids.indexOf(app.id);
    if (!direction) { if (at < 0) ids.push(app.id); else ids.splice(at, 1); }
    else if (at >= 0) { ids.splice(at, 1); ids.splice(clamp(at + direction, ids.length + 1), 0, app.id); }
    if (this.update({ shelf: ids })) this.index = this.editRows.findIndex(a => a.id === app.id);
  }
  setting(direction = 1) {
    const row = this.settingsRows()[this.index]; if (!row || row.disabled) return;
    if (row.key === 'language') { if (direction > 0) this.open('language', this.languages.findIndex(l => l.code === (this.prefs.language === 'auto' ? 'auto' : this.locale.language))); return; }
    if (row.key === 'shelf') { if (direction > 0) this.open('edit'); return; }
    if (row.key === 'tv') { if (direction > 0) this.action('settings'); return; }
    if (row.key.startsWith('coin')) { const coins = this.prefs.coins.slice(), i = Number(row.key.slice(4)); coins[i] = !coins[i]; this.update({ coins }); return; }
    if (['weather','quotes'].includes(row.key)) { this.update({ [row.key]: !this.prefs[row.key] }); return; }
    const values = row.key === 'theme' ? ['auto','light','dark'] : ['auto','C','F'];
    this.update({ [row.key]: values[(values.indexOf(this.prefs[row.key]) + direction + values.length) % values.length] });
  }
  activate() {
    const item = this.items()[this.index];
    if (this.zone === 'top') {
      if (this.index < 3) return;
      if (this.index === 3) this.action('input', this.inputs.find(i => i.key === 'live'));
      else this.open(this.index === 4 ? 'drawer' : 'settings');
    } else if (['shelf','apps'].includes(this.zone)) this.action('launch', item);
    else if (this.zone === 'cards') this.action('launch', this.apps.find(a => a.id === item?.appId));
    else if (this.zone === 'drawer' && item) { if (item.type === 'input') this.action('input', item); else if (item.type === 'tv') this.action('settings'); else this.open(item.type); }
    else if (this.zone === 'settings') this.setting();
    else if (this.zone === 'edit') this.editShelf(0);
    else if (this.zone === 'language' && item) { if (this.update({ language: item.code })) this.open('settings', 0); }
  }
  back() {
    if (this.zone === 'language') this.open('settings', 0);
    else if (this.zone === 'edit') this.open('settings', this.settingsRows().length - 2);
    else if (this.zone !== 'shelf') this.open('shelf');
    else this.notice = 'Return to TV is not connected'; // Never manufacture an owned return.
  }
  move(dx, dy) {
    const count = this.items().length;
    if (this.zone === 'shelf') {
      if (dy > 0) this.open('drawer');
      else if (dy < 0) this.open(this.cards.length ? 'cards' : 'top', this.cards.length ? 0 : this.tab);
      else this.index = clamp(this.index + dx, count);
    } else if (this.zone === 'cards') {
      if (dy < 0) this.open('top', this.tab); else if (dy > 0) this.open('shelf'); else this.index = clamp(this.index + dx, count);
    } else if (this.zone === 'top') {
      if (dy > 0) this.open(this.cards.length ? 'cards' : 'shelf');
      else if (dx) { this.index = clamp(this.index + dx, 6); if (this.index < 3) this.tab = this.index; }
    } else if (this.zone === 'drawer') {
      if (dy < 0) this.open('shelf'); else this.index = clamp(this.index + dx, count);
    } else if (this.zone === 'apps') {
      const next = this.index + dx + dy * 5;
      if (next >= 0 && next < count && (!dx || Math.floor(next / 5) === Math.floor(this.index / 5))) this.index = next;
    } else if (dy) this.index = clamp(this.index + dy, count);
    else if (dx && this.zone === 'edit') this.editShelf(dx);
    else if (dx && this.zone === 'settings' && !['shelf','tv'].includes(this.settingsRows()[this.index]?.key)) this.setting(dx);
  }
  key(key, down = true) {
    if (typeof down !== 'boolean' || !['up','down','left','right','ok','back','home'].includes(key) || !this.visible) return false;
    if (!down) { this.held.delete(key); return false; }
    if (this.held.has(key)) return false;
    this.held.add(key);
    const woke=this.wake();
    if (key === 'home') { this.tab=0; this.open('shelf'); return true; }
    if (woke) return true;
    if (key === 'ok') this.activate(); else if (key === 'back') this.back();
    else this.move(key === 'left' ? -1 : key === 'right' ? 1 : 0, key === 'up' ? -1 : key === 'down' ? 1 : 0);
    return true;
  }
  wake() {
    const at = this.now(); this.lastActivity = at;
    if (!this.saver) return false;
    if (this.saverPhotos?.length) this.saverIndex += 1 + Math.floor(Math.max(0, at - this.saverAt) / 12000);
    this.saver = false; this.saverPhotos = null; return true;
  }
  visibility(visible) { this.visible = visible === true; this.held.clear(); this.wake(); }
  tick() {
    const at = this.now();
    if (!this.visible || this.saver || ['apps','settings','edit','language'].includes(this.zone) || at - this.lastActivity <= 300000) return false;
    this.saverPhotos = this.showcase.filter(p => p.imageKey && this.apps.some(a => a.id === p.appId));
    this.saverAt = at; this.saver = true; return true;
  }
  view() {
    const shelf=this.shelf,index=this.zone==='shelf'?this.index:this.positions.shelf||0,n=Math.min(8,shelf.length);
    this.shelfFirst=Math.max(0,Math.min(Math.max(this.shelfFirst||0,index-n+1),Math.min(index,shelf.length-n)));
    return { zone: this.zone, index: this.index, tab: this.tab, tabs: TABS.map(k => this.locale.text(k)),
      shelf, shelfFirst:this.shelfFirst, apps: this.others, cards: this.cards, drawer: this.drawer, settings: this.settingsRows(),
      languages: this.languages, edit: this.editRows, saver: this.saver, saverAt: this.saverAt, saverIndex: this.saverIndex, saverPhotos: this.saverPhotos, visible: this.visible,
      prefs: preferences(Object.fromEntries(Object.keys(DEFAULTS).map(key => [key, this.prefs[key]]))), persistent: !!this.save, notice: this.notice };
  }
}
module.exports = { Controller, preferences };
