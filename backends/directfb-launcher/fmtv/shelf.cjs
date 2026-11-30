'use strict';
// Selection order and brand matching from pinned Free My TV home.js (MIT).
const BRANDS = [
  ['netflix', /^netflix$/, /netflix/i, ['#0A0A0A','#000000']],
  ['youtube', /youtube/, /^youtube$/i, ['#1C1C1E','#09090A']],
  ['prime', /^amazon$/, /prime video|amazon/i, ['#2AA8FF','#0A68D4']],
  ['disney', /disney/, /disney/i, ['#173584','#08143F']],
  ['max', /hbo|wbd/, /^(hbo )?max$|hbo max/i, ['#5C30E8','#221684']],
  ['appletv', /appletv|apple\.tv/, /apple tv/i, ['#1C1C1E','#000000']],
  ['hulu', /^hulu/, /hulu/i, ['#1CE783','#0B8F4E']],
  ['paramount', /paramount|cbs/, /paramount/i, ['#0064FF','#002A86']],
  ['peacock', /peacock/, /peacock/i, ['#1C1C1E','#000000']],
  ['nfl', /nfl/, /^nfl/i, ['#013369','#00163D']],
  ['globoplay', /globoplay/, /globoplay/i, ['#FF8A1F','#FF2D5A']],
  ['jellyfin', /jellyfin/i, /jellyfin/i, ['#AA5CC3','#00A4DC']],
  ['spotify', /spotify/, /spotify/i, ['#1DB954','#0F7A36']]
];
function brand(app) {
  const row = BRANDS.find(r => r[1].test(app.id) || r[2].test(app.title));
  return row ? { key: row[0], colors: row[3].slice() } : null;
}
function pickShelf(apps, chosen, wanted = []) {
  if (chosen !== null) return chosen.map(id => apps.find(app => app.id === id)).filter(Boolean);
  const out = [];
  if (wanted.length) {
    for (const word of wanted) {
      const app = apps.find(a => !out.includes(a) && (a.id.toLowerCase().includes(word) || a.title.toLowerCase().includes(word)));
      if (app) out.push(app);
    }
  } else {
    for (const row of BRANDS) {
      const app = apps.find(a => !out.includes(a) && (row[1].test(a.id) || row[2].test(a.title)));
      if (app) out.push(app);
      if (out.length === 8) break;
    }
  }
  return out.length ? out : apps.slice(0, 8);
}
module.exports = { brand, pickShelf };
