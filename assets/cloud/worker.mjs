// DnD Toolbox player pages in the cloud: a Cloudflare Worker the app deploys on the DM's own free
// account, so players can open (and edit) their sheets while the DM's app is closed.
//
// Each campaign is one Durable Object, reached at /p/<campaign key>/...:
//   /p/<key>/c/<token>/          a player's own page (their sheet editable)
//   /p/<key>/v/<code>/           the shared page, every sheet read-only
//   .../live.json?v=<version>    the party, roll feed and Player View; waits up to 20 s for a change
//   /p/<key>/c/<token>/levelup.json   class features and spell lists for Level up
//   .../portraits.json           the characters' portraits (data: URLs by name)
//   POST /p/<key>/c/<token>/action
//   POST /p/<key>/api/push       the app: sheets, feed, Player View and the page itself
//   POST /p/<key>/api/pull       the app: players' actions it doesn't have yet (waits up to 20 s for one)
//   POST /p/<key>/api/upload     the app: a player's uploaded background picture (#428), by its upload id
//   /j/<code>                    the campaign invite: redirects to /p/<key>/j/<code>/, the join page (core
//                                invite.h; join requests go to the app like actions, with no token)
// The app's requests carry the sync key (a Worker secret) in X-Sync-Key.
//
// While the app is connected, players' actions are only queued: the app applies them, as on the
// network. While it's away, the Worker applies them itself (the same rules as the app), rolls dice
// for the player, and keeps the actions for the app, which applies them again when it's back.

export const VERSION = 39; // 39: players open and close battle map doors (op door, #504); 38: security review (#462): size caps on actions, a rate limit per link and for joins, at most 10 pictures waiting, dropped log entries take their pictures along, constant-time sync key, no-referrer and nosniff headers; 37: problem reports (op report, kept for the app, its picture in pieces like lookUpload); 36: players' own background pictures (lookUpload, api/upload, stored in pieces); 35: bundled sheet backgrounds (bg-<id>.jpg) and look.image; 34: frame styles in the sheet look; 33: the sheet look (theme and custom colors); 32: whispers are refused while the app is away; 31: 31: concentrationSaveDc after a hit, dismissConcentrationSave; 30: 30: party stash and giving items while the app is away (stashTake, stashPut, stashCoins, giveItem); 29: per-ability Other modifier and Override score in sheet edits; 28: cantrips and known casters' spells are added or removed only on a level-up; 27: the owner sheet's "refused" list (actions the app refused) is kept off the public copy; 26: installable page (manifest.json from the view's appName, icon.png from the app); 25: origin record (what the species and background gave) in sheet edits; 24: item charges (spend, back on rests), lifestyle detail; 23: join by invite (/j/<code>); 22: players move their battle map token; 21: background details; 20: dice colors; 19: service worker for offline pages; 18: snapshots; 17: manage custom; 16: containers; 15: weapon masteries; 14: Artificer infusions; 13: 13: typed damage with defenses; 12: 12: money (add or spend coins with change); 11: spells.json, spell editions and spellbook copies
// The page's service worker (core kServiceWorker): network first, the last copy when offline.
const SERVICE_WORKER = `self.addEventListener('install', () => self.skipWaiting());
self.addEventListener('activate', e => e.waitUntil(self.clients.claim()));
self.addEventListener('fetch', e => {
  const u = new URL(e.request.url);
  if (e.request.method !== 'GET' || u.origin !== location.origin || /live\\.json$|\\/action$/.test(u.pathname)) return;
  e.respondWith(fetch(e.request).then(r => {
    if (r.ok) { const copy = r.clone(); caches.open('dnd-page').then(c => c.put(e.request, copy)); }
    return r;
  }).catch(() => caches.match(e.request)));
});
`;
// Containers added by name (core containerRule): [capacity lb (0 = no limit), contents weigh nothing].
const CONTAINERS = { backpack: [30, false], 'bag of holding': [500, true], 'handy haversack': [120, true], "heward's handy haversack": [120, true],
  'portable hole': [0, true], pouch: [6, false], sack: [30, false], chest: [300, false], basket: [40, false], barrel: [0, false], saddlebags: [0, false] };
const MASTERY_WEAPONS = ['Club', 'Dagger', 'Greatclub', 'Handaxe', 'Javelin', 'Light Hammer', 'Mace', 'Quarterstaff', 'Sickle', 'Spear', 'Dart',
  'Light Crossbow', 'Shortbow', 'Sling', 'Battleaxe', 'Flail', 'Glaive', 'Greataxe', 'Greatsword', 'Halberd', 'Lance', 'Longsword', 'Maul',
  'Morningstar', 'Pike', 'Rapier', 'Scimitar', 'Shortsword', 'Trident', 'Warhammer', 'War Pick', 'Whip', 'Blowgun', 'Hand Crossbow',
  'Heavy Crossbow', 'Longbow', 'Musket', 'Pistol'];
const WAIT_MS = 20000;
const APP_AWAY_MS = 30000;

export default {
  async fetch(request, env) {
    const url = new URL(request.url);
    if (url.pathname === '/api/version') return json({ version: VERSION });
    if (url.pathname === '/j' || url.pathname === '/j/') return text(JOIN_FORM, 200, 'text/html; charset=utf-8');
    const j = /^\/j\/([A-Za-z0-9-]{1,20})\/?$/.exec(url.pathname);
    if (j) { // an invite code: each one is a small Durable Object that knows its campaign
      const code = j[1].replace(/-/g, '').toUpperCase();
      const r = await env.PARTY.get(env.PARTY.idFromName('join:' + code)).fetch(new Request(url.origin + '/join-pointer/get'));
      const p = await r.json();
      if (p.key && (!p.expires || Date.now() / 1000 < p.expires))
        return new Response(null, { status: 302, headers: { Location: '/p/' + p.key + '/j/' + code + '/' } });
      return text(page('This invite doesn\'t work: it may have expired. Ask your DM for a new code or link.'), 404,
                  'text/html; charset=utf-8');
    }
    const m = /^\/p\/([A-Za-z0-9]{8,40})\//.exec(url.pathname);
    if (!m) return text('Not found', 404);
    return env.PARTY.get(env.PARTY.idFromName(m[1])).fetch(request);
  },
};

// A bare page for the invite's code form and errors (the join page itself comes from the app).
function page(body) {
  return '<!doctype html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">' +
    '<title>Join a campaign</title><style>body{margin:0;background:#16120f;color:#efe6d4;font:16px/1.4 system-ui,sans-serif}' +
    'main{max-width:32em;margin:0 auto;padding:16px}h1{font-family:Georgia,serif;color:#d4a548}input,button{font:inherit;' +
    'border-radius:8px;padding:6px 10px;border:1px solid #3a3027;background:#2c241d;color:#efe6d4}button{background:#d4a548;' +
    'color:#1b140c;font-weight:600}#code{text-transform:uppercase;letter-spacing:.2em;font-size:1.4em;width:8em;text-align:center}' +
    '</style></head><body><main><h1>Join a campaign</h1>' + body + '</main></body></html>';
}
const JOIN_FORM = page('<p>Type the invite code your DM gave you.</p><form onsubmit="event.preventDefault();' +
  'const c=document.getElementById(\'code\').value.replace(/[^A-Za-z0-9]/g,\'\').toUpperCase();if(c)location.href=\'/j/\'+c">' +
  '<input id="code" maxlength="9" autocomplete="off" autofocus aria-label="Invite code"> <button>Join</button></form>');

// Core characterDefenses + damageAfterDefenses (character.cpp): immune 0, resistant half, vulnerable double.
function damageAfterDefenses(c, n, type) {
  const t = type.trim().toLowerCase();
  if (!t || n <= 0) return n;
  const split = s => (s || '').split(',').map(x => x.trim().toLowerCase()).filter(x => x);
  const resist = (c.resistances || []).map(x => x.toLowerCase());
  for (const e of c.effects || []) resist.push(...split(e.resist));
  for (const it of c.items || []) if (it.effect && it.equipped && (!it.needsAttunement || it.attuned)) resist.push(...split(it.effect.resist));
  const has = list => list.some(v => { const l = v.toLowerCase(); return l === t || l === 'all damage' || l === 'all' || l.endsWith(' ' + t); });
  if (has(c.immunities || [])) return 0;
  if (has(resist)) n = Math.floor(n / 2);
  if (has(c.vulnerabilities || [])) n *= 2;
  return n;
}
// Core changeCoins (character.cpp): true when the wallet changed.
function changeCoins(coins, k, amount) {
  const value = [1, 10, 50, 100, 1000];
  if (amount >= 0) { coins[k] = Math.min(99999999, coins[k] + amount); return true; }
  let need = -amount;
  const total = coins.reduce((s, n, i) => s + n * value[i], 0);
  if (total < need * value[k]) return false;
  const w = coins.slice();
  const own = Math.min(w[k], need);
  w[k] -= own; need -= own;
  for (let j = k + 1; j < 5 && need > 0; j++) {
    const per = value[j] / value[k], broken = Math.min(w[j], Math.ceil(need / per));
    if (!broken) continue;
    w[j] -= broken; w[k] += broken * per - need; need = 0;
    if (w[k] < 0) { need = -w[k]; w[k] = 0; }
  }
  let rest = need * value[k];
  for (let j = k - 1; j >= 0 && rest > 0; j--) {
    const use = Math.min(w[j], Math.floor(rest / value[j]));
    w[j] -= use; rest -= use * value[j];
  }
  if (rest > 0) return false;
  for (let i = 0; i < 5; i++) coins[i] = w[i];
  return true;
}

// ---- The party stash (#385) and gifts between characters (#387), while the app is away (core party_stash.cpp).
// The stash rides on every owner sheet ("stash"); a move changes all the copies. The app replays the moves on its
// own stash file when it's back.
const COIN_NAMES = ['cp', 'sp', 'ep', 'gp', 'pp'];
const someOf = (n, name) => n === 1 ? name : n + ' ' + name;
function stacksWith(a, b) {
  return a.name === b.name && (a.weight || 0) === (b.weight || 0) && (a.type || '') === (b.type || '') && !a.effect && !b.effect &&
         !(a.charges > 0) && !(b.charges > 0) && !a.box && !b.box && (a.description || '') === (b.description || '');
}
function addStack(list, item) {
  const hit = list.find(x => stacksWith(x, item));
  if (hit) hit.quantity = Math.min(99999, hit.quantity + item.quantity);
  else list.push(item);
}
// Takes an item (some of a stack) off a character: unequipped, unattuned, out of its container. Null when it can't.
function takeOff(c, a) {
  const i = Number(a.index), from = Number.isInteger(i) ? c.items[i] : null;
  if (!from || (typeof a.name === 'string' && a.name !== from.name)) return null;
  if (from.box && c.items.some(x => x.container === from.name && x !== from)) return null; // empty it first
  const n = Math.max(1, Math.min(from.quantity, Number.isFinite(+a.quantity) ? Math.trunc(+a.quantity) : from.quantity));
  const item = Object.assign({}, from, { quantity: n, equipped: false, attuned: false, container: '', spent: 0 });
  if (n >= from.quantity) {
    for (const inf of c.infusions || []) if (inf.item === from.name) inf.item = '';
    c.items.splice(i, 1);
  } else from.quantity -= n;
  return item;
}
function stashWeight(st) { return Math.round(st.items.reduce((w, it) => w + (it.weight || 0) * it.quantity, 0) * 100) / 100; }
// One stash move on a character and the stash: true when it happened.
function applyStash(c, st, a) {
  if (a.op === 'stashTake') {
    const i = Number(a.index), from = Number.isInteger(i) ? st.items[i] : null;
    if (!from || (typeof a.name === 'string' && a.name !== from.name) || c.items.length >= 1000) return false;
    const n = Math.max(1, Math.min(from.quantity, Number.isFinite(+a.quantity) ? Math.trunc(+a.quantity) : from.quantity));
    const item = Object.assign({ equipped: false, attuned: false, container: '', spent: 0 }, from, { quantity: n });
    if (n >= from.quantity) st.items.splice(i, 1); else from.quantity -= n;
    addStack(c.items, item);
  } else if (a.op === 'stashPut') {
    if (st.items.length >= 1000) return false;
    const item = takeOff(c, a);
    if (!item) return false;
    addStack(st.items, item);
  } else if (a.op === 'stashCoins') {
    const k = Number(a.coin), n = Math.trunc(Number(a.amount) || 0);
    if (!Number.isInteger(k) || k < 0 || k > 4 || !n) return false;
    if (n < 0) {
      if (st.coins[k] < -n) return false;
      st.coins[k] += n;
      c.coins[k] = Math.min(99999999, c.coins[k] - n);
    } else {
      if (!changeCoins(c.coins, k, -n)) return false;
      st.coins[k] = Math.min(99999999, st.coins[k] + n);
    }
  } else return false;
  st.weight = stashWeight(st);
  return true;
}
// An action on the campaign's members: stash moves and gifts change more than one sheet; the rest go to applyAction.
export function applyShared(members, member, a) {
  const c = member.owner.character;
  if (/^stash(Take|Put|Coins)$/.test(a.op || '')) {
    const st = member.owner.stash;
    if (!st || !Array.isArray(st.items) || !Array.isArray(st.coins)) return false;
    if (!applyStash(c, st, a)) return false;
    for (const m of members) if (m.owner && m !== member) m.owner.stash = JSON.parse(JSON.stringify(st));
    return true;
  }
  if (a.op === 'giveItem') {
    const to = members.find(m => m.owner && m.owner.character && m.owner.character.name === a.to);
    if (!to || to === member || to.owner.character.items.length >= 1000) return false;
    const item = takeOff(c, a);
    if (!item) return false;
    addStack(to.owner.character.items, item);
    to.public = publicSheet(to.owner);
    return true;
  }
  return applyAction(c, a);
}

function randomId(n) {
  const chars = 'abcdefghijkmnpqrstuvwxyz23456789', bytes = new Uint8Array(n);
  crypto.getRandomValues(bytes);
  return Array.from(bytes, b => chars[b % chars.length]).join('');
}

// Every reply (#462): no Referer (a player's link, its secret token, never goes to another site), no type sniffing.
const SAFE_HEADERS = { 'Referrer-Policy': 'no-referrer', 'X-Content-Type-Options': 'nosniff' };
function json(value, status = 200) {
  return new Response(JSON.stringify(value), {
    status, headers: { 'Content-Type': 'application/json', 'Cache-Control': 'no-store', ...SAFE_HEADERS },
  });
}
// The sync key, compared in constant time (#462).
function sameKey(a, b) {
  if (typeof a !== 'string' || typeof b !== 'string' || !b) return false;
  let diff = a.length ^ b.length;
  for (let i = 0; i < b.length; i++) diff |= (a.charCodeAt(i % (a.length || 1)) || 0) ^ b.charCodeAt(i);
  return diff === 0;
}
// Limits (#462). The biggest action a player link may send (a builder draft fits), but for pictures (core
// kMaxPlayerActionBytes); the most a picture action may be; actions a link may send in RATE_WINDOW_MS; pictures
// waiting for the app; join requests in a minute.
const MAX_ACTION_BYTES = 300 * 1024, MAX_PICTURE_ACTION_BYTES = 3 * 1024 * 1024;
const RATE_ACTIONS = 60, RATE_WINDOW_MS = 10000, MAX_WAITING_PICTURES = 10, MAX_JOINS_PER_MINUTE = 10;
// Installing the page as an app (core playerPageManifest): named after the campaign (the view's appName).
// Relative URLs resolve against the manifest's address, so each link installs as itself.
export function pageManifest(view) {
  const name = (view && typeof view.appName === 'string' && view.appName.trim()) || 'DnD Toolbox';
  return { name, short_name: name, start_url: './', scope: './', display: 'standalone', background_color: '#101215',
           theme_color: '#101215', icons: [{ src: 'icon.png', sizes: '512x512', type: 'image/png', purpose: 'any maskable' }] };
}
function text(body, status = 200, type = 'text/plain; charset=utf-8') {
  return new Response(body, { status, headers: { 'Content-Type': type, 'Cache-Control': 'no-store', ...SAFE_HEADERS } });
}

export class Party {
  constructor(state, env) {
    this.storage = state.storage;
    this.env = env;
    this.data = null;     // {members, view, feed, code, applied, seq, log}
    this.page = null;     // the player page (HTML), from the app
    this.version = 1;     // bumps when what pages show changes
    this.appSeen = 0;     // last request from the app
    this.pulling = 0;     // the app's waiting pulls
    this.pageWaiters = [];
    this.appWaiters = [];
    this.rate = new Map(); // player link -> {start, n}: actions in the current window (#462)
    this.joins = [];       // when the last join requests came (ms)
  }

  async load() {
    if (this.data) return;
    this.data = (await this.storage.get('data')) ||
                { members: [], view: {}, feed: [], code: '', applied: 0, seq: 0, log: [] };
    this.page = (await this.storage.get('page')) || null;
    this.icon = (await this.storage.get('icon')) || null; // the page's home-screen icon (PNG, base64)
    this.levelUp = (await this.storage.get('levelUp')) || null;
    this.builder = (await this.storage.get('builder')) || null;
    this.spellInfo = (await this.storage.get('spellInfo')) || null;
    this.portraits = (await this.storage.get('portraits')) || null;
    this.joinPage = (await this.storage.get('joinPage')) || null;
  }
  async save() { await this.storage.put('data', this.data); }
  // Adds to the log for the app, keeping the last 2000; a dropped entry's waiting picture goes too (#462).
  async addToLog(entry) {
    const d = this.data;
    d.seq = entry.seq;
    d.log.push(entry);
    if (d.log.length > 2000) await this.dropUploads(d.log.splice(0, d.log.length - 2000));
    await this.save();
    for (const wake of this.appWaiters.splice(0)) wake();
  }
  async dropUploads(entries) {
    for (const e of entries) {
      const m = /"upload":"(u[0-9]+)"/.exec(e.body || '');
      if (m) await this.deletePieces('up:' + m[1]);
    }
  }
  waitingPictures() { return this.data.log.filter(e => /"upload":"u[0-9]+"/.test(e.body || '')).length; }
  // True while a player link stays under RATE_ACTIONS in RATE_WINDOW_MS.
  allow(token) {
    const now = Date.now(), r = this.rate.get(token);
    if (!r || now - r.start > RATE_WINDOW_MS) { this.rate.set(token, { start: now, n: 1 }); return true; }
    return ++r.n <= RATE_ACTIONS;
  }

  // Bytes too big for one stored value, kept in 100 KB pieces: <prefix>:n (the count) and <prefix>:0, :1...
  async putPieces(prefix, bytes) {
    const size = 100 * 1024, count = Math.ceil(bytes.length / size);
    for (let i = 0; i < count; ++i) await this.storage.put(prefix + ':' + i, bytes.slice(i * size, (i + 1) * size));
    await this.storage.put(prefix + ':n', count);
  }
  async getPieces(prefix) {
    const count = await this.storage.get(prefix + ':n');
    if (!count) return null;
    const parts = [];
    for (let i = 0; i < count; ++i) parts.push(await this.storage.get(prefix + ':' + i));
    if (parts.some(p => !p)) return null;
    const out = new Uint8Array(parts.reduce((n, p) => n + p.length, 0));
    let at = 0;
    for (const p of parts) { out.set(p, at); at += p.length; }
    return out;
  }
  async deletePieces(prefix) {
    const count = (await this.storage.get(prefix + ':n')) || 0;
    for (let i = 0; i < count; ++i) await this.storage.delete(prefix + ':' + i);
    await this.storage.delete(prefix + ':n');
  }
  // The app takes a player's upload (#428): {upload} -> {data: base64}; then it's gone from here.
  async takeUpload(body) {
    const id = String((body && body.upload) || '');
    if (!/^u[0-9]+$/.test(id)) return json({ data: null });
    const bytes = await this.getPieces('up:' + id);
    await this.deletePieces('up:' + id);
    let text = '';
    if (bytes) for (let i = 0; i < bytes.length; i += 0x8000) text += String.fromCharCode(...bytes.subarray(i, i + 0x8000));
    return json({ data: bytes ? btoa(text) : null });
  }

  appOnline() { return this.pulling > 0 || Date.now() - this.appSeen < APP_AWAY_MS; }

  changed() {
    ++this.version;
    for (const wake of this.pageWaiters.splice(0)) wake();
  }

  async fetch(request) {
    const url = new URL(request.url);
    if (url.pathname.startsWith('/join-pointer/')) return this.pointer(request, url.pathname.slice(14));
    await this.load();
    const key = (/^\/p\/([A-Za-z0-9]+)/.exec(url.pathname) || [])[1] || '';
    const path = url.pathname.replace(/^\/p\/[A-Za-z0-9]+/, '');
    if (path.startsWith('/api/')) {
      if (!sameKey(request.headers.get('X-Sync-Key'), this.env.SYNC_KEY)) return text('Forbidden', 403);
      if (request.method !== 'POST') return text('Method not allowed', 405);
      this.appSeen = Date.now();
      let body;
      try { body = await request.json(); } catch (e) { return text('Bad request', 400); }
      if (path === '/api/push') return this.push(body, key);
      if (path === '/api/pull') return this.pull(body);
      if (path === '/api/upload') return this.takeUpload(body);
      return text('Not found', 404);
    }
    const jm = /^\/j\/([A-Za-z0-9-]+)(\/.*)?$/.exec(path);
    if (jm) return this.join(request, url, jm[1].replace(/-/g, '').toUpperCase(), jm[2]);
    let m = /^\/c\/([A-Za-z0-9]+)(\/.*)?$/.exec(path);
    let token = '';
    if (m) {
      token = m[1];
      if (!this.data.members.some(x => x.token && x.token === token && x.owner)) return text('Not found', 404);
    } else {
      m = /^\/v\/([A-Za-z0-9]+)(\/.*)?$/.exec(path);
      if (!m || !this.data.code || m[1] !== this.data.code) return text('Not found', 404);
    }
    const file = (m[2] || '').replace(/^\//, '');
    if (m[2] === undefined) return new Response(null, { status: 301, headers: { Location: url.pathname + '/' } });
    if (request.method === 'POST' && token && file === 'action') return this.action(request, token);
    if (request.method !== 'GET') return text('Method not allowed', 405);
    if (file === '' || file === 'index.html') {
      return this.page ? text(this.page, 200, 'text/html; charset=utf-8')
                       : text('Your DM\'s app hasn\'t sent this page yet.', 503);
    }
    if (file === 'live.json') return this.live(token, url.searchParams.get('v') || '');
    if (file === 'builder.json' && token) return text(this.builder || '{}', 200, 'application/json');
    if (file === 'spells.json' && token) return text(this.spellInfo || '{}', 200, 'application/json');
    if (file === 'levelup.json' && token) return text(this.levelUp || '{"classes":[],"spells":{}}', 200, 'application/json');
    if (file === 'sw.js') return text(SERVICE_WORKER, 200, 'text/javascript; charset=utf-8');
    if (file === 'manifest.json') return text(JSON.stringify(pageManifest(this.data.view)), 200, 'application/manifest+json');
    if (file === 'icon.png') {
      if (!this.icon) return text('Not found', 404);
      return new Response(Uint8Array.from(atob(this.icon), ch => ch.charCodeAt(0)),
                          { headers: { 'Content-Type': 'image/png', 'Cache-Control': 'max-age=86400', ...SAFE_HEADERS } });
    }
    if (file === 'portraits.json') return text(this.portraits || '{}', 200, 'application/json');
    const bg = /^bg-([a-z0-9-]{1,32})\.jpg$/.exec(file); // a bundled sheet background (#427), from the app
    if (bg) {
      const bytes = /^own-/.test(bg[1]) ? await this.getPieces('obgp:' + bg[1]) : await this.storage.get('bg:' + bg[1]);
      if (!bytes) return text('Not found', 404);
      return new Response(bytes, { headers: { 'Content-Type': 'image/jpeg', 'Cache-Control': 'max-age=86400', ...SAFE_HEADERS } });
    }
    return text('Not found', 404);
  }

  // ---- the app ----------------------------------------------------------------------------------
  async push(body, key) {
    const d = this.data;
    if (typeof body.joinPage === 'string' && body.joinPage !== this.joinPage) {
      this.joinPage = body.joinPage;
      await this.storage.put('joinPage', this.joinPage);
    }
    if (body.invite !== undefined) {
      d.invite = body.invite && typeof body.invite === 'object' ? body.invite : null;
      // Point the invite code's own object at this campaign (and the old code's away from it).
      const want = d.invite ? { code: String(d.invite.code || ''), expires: Number(d.invite.expires) || 0 } : null;
      const had = d.pointer || null;
      if (JSON.stringify(want) !== JSON.stringify(had) && this.env.PARTY) {
        const tell = (code, op, value) => this.env.PARTY.get(this.env.PARTY.idFromName('join:' + code))
          .fetch(new Request('https://worker/join-pointer/' + op, { method: 'POST', body: JSON.stringify(value) }));
        if (had && had.code && (!want || want.code !== had.code)) await tell(had.code, 'clear', { key });
        if (want && want.code) await tell(want.code, 'set', { key, expires: want.expires });
        d.pointer = want;
      }
    }
    if (typeof body.icon === 'string' && body.icon.length < 500000 && body.icon !== this.icon) {
      this.icon = body.icon;
      await this.storage.put('icon', this.icon);
    }
    if (typeof body.page === 'string' && body.page !== this.page) {
      this.page = body.page;
      await this.storage.put('page', this.page);
    }
    if (body.levelUp && typeof body.levelUp === 'object') {
      // The character builder's part is stored apart (a stored value holds at most 2 MB) and served
      // as builder.json, like the app's own server (core splitBuilderData).
      // Spell details for Manage spells ("spellInfo") likewise, served as spells.json.
      const { builder, spellInfo, ...levelUp } = body.levelUp;
      this.levelUp = JSON.stringify(levelUp);
      this.builder = builder && typeof builder === 'object' ? JSON.stringify(builder) : null;
      this.spellInfo = spellInfo && typeof spellInfo === 'object' ? JSON.stringify(spellInfo) : null;
      await this.storage.put('levelUp', this.levelUp);
      if (this.builder) await this.storage.put('builder', this.builder);
      else await this.storage.delete('builder');
      if (this.spellInfo) await this.storage.put('spellInfo', this.spellInfo);
      else await this.storage.delete('spellInfo');
    }
    // The bundled sheet backgrounds (#427), sent with the page: each stored as bytes under its own key (under the
    // 128 KB a stored value may hold), and only when it changed.
    if (body.backgrounds && typeof body.backgrounds === 'object') {
      for (const [id, b64] of Object.entries(body.backgrounds)) {
        if (!/^[a-z0-9-]{1,32}$/.test(id) || typeof b64 !== 'string' || b64.length > 140000) continue;
        if ((await this.storage.get('bgsum:' + id)) === b64.length + ':' + b64.slice(-64)) continue;
        await this.storage.put('bg:' + id, Uint8Array.from(atob(b64), ch => ch.charCodeAt(0)));
        await this.storage.put('bgsum:' + id, b64.length + ':' + b64.slice(-64));
      }
    }
    // Players' own background pictures (#428) come with the portraits as "#bg:<id>" (base64): stored apart, in pieces
    // (a stored value holds about 128 KB), and left out of portraits.json.
    if (body.portraits && typeof body.portraits === 'object') {
      for (const key of Object.keys(body.portraits)) {
        if (!key.startsWith('#bg:')) continue;
        const id = key.slice(4), b64 = body.portraits[key];
        delete body.portraits[key];
        if (!/^own-[0-9a-f]{8}$/.test(id) || typeof b64 !== 'string' || (await this.storage.get('obg:' + id))) continue;
        await this.putPieces('obgp:' + id, Uint8Array.from(atob(b64), ch => ch.charCodeAt(0)));
        await this.storage.put('obg:' + id, true);
      }
    }
    if (body.portraits && typeof body.portraits === 'object') {
      this.portraits = JSON.stringify(body.portraits);
      await this.storage.put('portraits', this.portraits);
    }
    if (typeof body.code === 'string') d.code = body.code;
    if (body.view !== undefined) d.view = body.view;
    if (Array.isArray(body.feed)) d.feed = body.feed;
    if (Array.isArray(body.members)) {
      d.applied = Number(body.applied) || 0;
      d.members = body.members.map(x => ({ token: String(x.token || ''), owner: x.owner || null, public: x.public }));
      // Actions the app hasn't applied yet that the Worker already showed: show them again.
      for (const e of d.log)
        if (e.offline && e.seq > d.applied) {
          const member = d.members.find(x => x.token === e.token && x.owner);
          if (member) { applyShared(d.members, member, JSON.parse(e.body)); member.public = publicSheet(member.owner); }
        }
    }
    await this.save();
    this.changed();
    return json({ ok: true, version: VERSION });
  }

  async pull(body) {
    const d = this.data;
    // `ack`: the app applied everything up to it (forget those); `after`: it already has those.
    const ack = Number(body.ack) || 0, after = Math.max(ack, Number(body.after) || 0);
    const before = d.log.length;
    await this.dropUploads(d.log.filter(e => e.seq <= ack)); // the app took its pictures already, or never will
    d.log = d.log.filter(e => e.seq > ack);
    if (d.log.length !== before) await this.save();
    if (!d.log.some(e => e.seq > after) && body.wait) {
      ++this.pulling;
      await new Promise(resolve => {
        const timer = setTimeout(resolve, WAIT_MS);
        this.appWaiters.push(() => { clearTimeout(timer); resolve(); });
      });
      --this.pulling;
    }
    const actions = d.log.filter(e => e.seq > after);
    for (const e of actions) e.fetched = true;
    return json({ actions, seq: d.seq });
  }

  // ---- the invite ----------------------------------------------------------------------------------
  // An invite code's own object: which campaign the code belongs to (set and cleared by the campaign's push).
  async pointer(request, op) {
    const stored = (await this.storage.get('pointer')) || {};
    if (op === 'get') return json(stored);
    let v;
    try { v = await request.json(); } catch (e) { return text('Bad request', 400); }
    if (op === 'set') await this.storage.put('pointer', { key: String(v.key || ''), expires: Number(v.expires) || 0 });
    else if (op === 'clear' && stored.key === v.key) await this.storage.delete('pointer');
    return json({ ok: true });
  }

  // The join page (core handleJoinRequest): the page, info.json and POST join.
  async join(request, url, code, rest) {
    if (rest === undefined) return new Response(null, { status: 301, headers: { Location: url.pathname + '/' } });
    const inv = this.data.invite;
    const known = !!inv && inv.code === code;
    const open = known && (!inv.expires || Date.now() / 1000 < inv.expires);
    const file = rest.replace(/^\//, '');
    if (request.method === 'GET' && (file === '' || file === 'index.html'))
      return this.joinPage ? text(this.joinPage, 200, 'text/html; charset=utf-8')
                           : text('Your DM\'s app hasn\'t sent this page yet.', 503);
    if (request.method === 'GET' && file === 'info.json') {
      const reply = { open, appOnline: this.appOnline() };
      if (known && !open) reply.reason = 'expired';
      if (open) reply.characters = inv.characters || [];
      const id = url.searchParams.get('r');
      const requests = (inv && inv.requests) || {};
      if (id && known) reply.request = Object.prototype.hasOwnProperty.call(requests, id) ? requests[id] : { status: 'pending' };
      return json(reply);
    }
    if (request.method === 'POST' && file === 'join') {
      if (!open) return json({ ok: false, error: 'This invite doesn\'t work any more. Ask your DM.' });
      const now = Date.now();
      this.joins = this.joins.filter(t => now - t < 60000);
      if (this.joins.length >= MAX_JOINS_PER_MINUTE) return json({ ok: false, error: 'Too many people are joining right now: try again in a minute.' });
      this.joins.push(now);
      let a;
      try { a = await request.json(); } catch (e) { return text('Bad request', 400); }
      const player = String((a && a.player) || '').trim().slice(0, 40);
      const character = String((a && a.character) || '');
      if (!player) return json({ ok: false, error: 'Type your name first.' });
      if (character && !(inv.characters || []).some(c => c.name === character))
        return json({ ok: false, error: 'That character was taken. Pick another.' });
      const d = this.data, id = randomId(16);
      await this.addToLog({ seq: d.seq + 1, token: '', body: JSON.stringify({ op: 'join', id, player, character: character.slice(0, 200) }),
                            offline: false, rolled: '', fetched: false });
      return json({ ok: true, id });
    }
    return text(request.method === 'GET' ? 'Not found' : 'Method not allowed', request.method === 'GET' ? 404 : 405);
  }

  // ---- players ----------------------------------------------------------------------------------
  partyFor(token) {
    const own = [], others = [];
    for (const x of this.data.members) {
      if (token && x.token === token && x.owner) own.push({ own: true, sheet: x.owner });
      else others.push({ own: false, sheet: x.public });
    }
    return own.concat(others);
  }

  // Actions queued for the app that it never collected (it went away): apply them here after all.
  async catchUp() {
    if (this.appOnline()) return;
    let any = false;
    for (const e of this.data.log)
      if (!e.offline && !e.fetched && e.token && !e.body.startsWith('{"op":"report"')) { // join requests (no token) and reports just wait for the DM
        const member = this.data.members.find(x => x.token === e.token && x.owner);
        if (member) this.applyOffline(e, JSON.parse(e.body), member);
        e.offline = true;
        any = true;
      }
    if (any) { await this.save(); this.changed(); }
  }

  // Applies an action while the app is away: the sheet changes here, dice are rolled here.
  applyOffline(entry, a, member) {
    const d = this.data, c = member.owner.character;
    if (!applyShared(d.members, member, a)) return false;
    if (a.op === 'roll' && !a.taleSpire && rollError(String(a.formula || ''))) {
      entry.rolled = 'couldn\'t roll ' + String(a.formula).slice(0, 100) + ' while the app was closed';
    } else if (a.op === 'roll' && !a.taleSpire) {
      const r = roll(String(a.formula || ''));
      const label = String(a.label || '').slice(0, 80);
      entry.rolled = (label && label !== a.formula ? label + ': ' : '') + r.text;
      if (a.heal === true && r.total > 0) c.hp = Math.min(maxHpOf(c), c.hp + r.total); // hit dice (the app reads it back)
      member.owner.rolls = [entry.rolled].concat(member.owner.rolls || []).slice(0, 10);
      d.feed = [{ time: clock(), who: '', text: c.name + ': ' + entry.rolled }].concat(d.feed).slice(0, 25);
    } else if (a.op === 'roll') {
      const t = taleSpireRoll(String(a.label || ''), String(a.formula || ''));
      entry.rolled = (a.label ? a.label + ' ' : '') + 'sent to TaleSpire (' + (t ? t.dice : a.formula) + ')';
    }
    member.public = publicSheet(member.owner);
    return true;
  }

  async live(token, since) {
    await this.catchUp();
    if (since && since === String(this.version)) {
      await new Promise(resolve => {
        const timer = setTimeout(resolve, WAIT_MS);
        this.pageWaiters.push(() => { clearTimeout(timer); resolve(); });
      });
    }
    return json({ v: String(this.version), wait: 0, appOnline: this.appOnline(), party: this.partyFor(token),
                  feed: this.data.feed, view: this.data.view });
  }

  async action(request, token) {
    if (!this.allow(token)) return json({ ok: false, error: 'Too many changes at once: wait a moment.' }, 429);
    const raw = await request.text();
    if (raw.length > MAX_PICTURE_ACTION_BYTES) return json({ ok: false, error: 'That change is too big.' });
    let a;
    try { a = JSON.parse(raw); } catch (e) { return text('Bad request', 400); }
    if (!a || typeof a !== 'object') return text('Bad request', 400);
    if (raw.length > MAX_ACTION_BYTES && a.op !== 'lookUpload' && a.op !== 'report')
      return json({ ok: false, error: 'That change is too big.' });
    const d = this.data;
    const member = d.members.find(x => x.token === token && x.owner);
    const reply = { ok: true };
    await this.catchUp();
    const away = !this.appOnline();
    // Whispers (#393) go to the DM's app; while it's away they're off (no queueing, as decided).
    if (away && (a.op === 'whisper' || a.op === 'whisperRead'))
      return json({ ok: false, error: 'The DM\'s app is closed: whispers are off until it\'s back.' });
    // A player's own background picture (#428): kept here in pieces for the app, which saves it; the log only gets
    // its upload id. While the app is away it's off, like whispers.
    if (a.op === 'lookUpload') {
      if (away) return json({ ok: false, error: "The DM's app is closed: uploading a picture is off until it's back." });
      const m = /^data:image\/jpeg;base64,([A-Za-z0-9+/=]+)$/.exec(String(a.data || ''));
      if (!m || m[1].length > 2800000) return json({ ok: false, error: "That picture couldn't be read (a JPEG of 2 MB at most)." });
      if (this.waitingPictures() >= MAX_WAITING_PICTURES)
        return json({ ok: false, error: "Too many pictures are waiting for the DM's app: try again in a minute." });
      const upload = 'u' + (d.seq + 1);
      await this.putPieces('up:' + upload, Uint8Array.from(atob(m[1]), ch => ch.charCodeAt(0)));
      a = { op: 'lookUpload', upload };
    }
    // A problem report (#461): only kept for the app (also while it's away), never applied to the sheet; its
    // picture waits in pieces like a background picture.
    if (a.op === 'report') {
      const note = String(a.note || '').slice(0, 2000);
      if (!note.trim()) return json({ ok: false, error: 'Say what happened first.' });
      const report = { op: 'report', note, view: String(a.view || '').slice(0, 100), device: String(a.device || '').slice(0, 300) };
      const m = /^data:image\/jpeg;base64,([A-Za-z0-9+/=]+)$/.exec(String(a.picture || ''));
      if (m && m[1].length <= 2800000 && this.waitingPictures() < MAX_WAITING_PICTURES) { // past that, the note alone
        report.upload = 'u' + (d.seq + 1);
        await this.putPieces('up:' + report.upload, Uint8Array.from(atob(m[1]), ch => ch.charCodeAt(0)));
      }
      await this.addToLog({ seq: d.seq + 1, token, body: JSON.stringify(report), offline: false, rolled: '', fetched: false });
      return json(reply);
    }
    if (away && (a.op === 'roll' || a.op === 'addRoll')) { // with the app here, its own roller decides
      const error = rollError(String(a.formula || ''));
      if (error) return json({ ok: false, error: 'Can\'t roll that: ' + error });
    }
    if (a.op === 'roll' && a.taleSpire) {
      const t = taleSpireRoll(String(a.label || ''), String(a.formula || ''));
      if (t) Object.assign(reply, { talespire: t.url, dice: t.dice, name: String(a.label || ''), note: t.note });
      else a.taleSpire = false; // TaleSpire can't roll it: roll it here
    }
    const entry = { seq: d.seq + 1, token, body: JSON.stringify(a), offline: away, rolled: '', fetched: false };
    if (entry.offline && !this.applyOffline(entry, a, member)) return json({ ok: false, error: 'That change didn\'t work.' });
    await this.addToLog(entry);
    if (entry.offline) this.changed();
    return json(reply);
  }
}

function clock() {
  const t = new Date();
  return String(t.getUTCHours()).padStart(2, '0') + ':' + String(t.getUTCMinutes()).padStart(2, '0') + ' UTC';
}

// What the rest of the party sees: no notes, inventory, money, saved rolls, latest rolls or refused actions.
export function publicSheet(owner) {
  const s = JSON.parse(JSON.stringify(owner));
  s.character.notes = '';
  s.character.journal = [];
  s.character.items = [];
  s.character.coins = [0, 0, 0, 0, 0];
  s.character.customRolls = [];
  s.rolls = [];
  s.refused = [];
  return s;
}

// ---- the same rules as the app's applyPlayerAction (core/player_sheet.cpp) ------------------------
const clamp = (n, lo, hi) => Math.max(lo, Math.min(hi, n));
const isInt = v => typeof v === 'number' && Number.isFinite(v);
// Short-rest slot recovery, as core slotRecovery: {budget, resource} or null.
function slotRecovery(c) {
  for (const [feature, cls] of [['arcane recovery', 'wizard'], ['natural recovery', 'druid']]) {
    if (!(c.features || []).some(f => (f.name || '').toLowerCase().includes(feature))) continue;
    const k = (c.classes || []).find(k => (k.name || '').toLowerCase() === cls);
    if (!k) continue;
    const resource = (c.resources || []).filter(r => (r.name || '').toLowerCase().includes(feature)).pop() || null;
    if (resource && resource.used >= resource.max) return null;
    return {budget: Math.floor((k.level + 1) / 2), resource};
  }
  return null;
}
// Max HP with the temporary change (see the app's Character::currentMaxHp).
// Concentration ends at 0 HP or when incapacitated (see the app's checkConcentration).
const endConcentration = c => {
  if (c.concentration && (c.hp <= 0 || c.conditions.some(x => ['Incapacitated', 'Paralyzed', 'Petrified', 'Stunned', 'Unconscious'].includes(x))))
    dropConcentration(c);
};
const maxHpOf = c => Math.max(1, c.maxHp + (c.maxHpChange || 0));
const str = (v, max) => (typeof v === 'string' ? v.slice(0, max) : '');
const index = (a, list) => (isInt(a.index) && a.index >= 0 && a.index < list.length ? Math.floor(a.index) : -1);

// The Background tab's fields (core CharacterDetails::fields).
const DETAIL_FIELDS = ['gender', 'eyes', 'size', 'height', 'faith', 'hair', 'skin', 'age', 'weight', 'lifestyle', 'traits', 'ideals',
  'bonds', 'flaws', 'appearance', 'organizations', 'allies', 'enemies', 'backstory'];

// How a class gets its spells (core casterKind / spellCasterKind): by the spell's class, else the only class.
function casterKind(name) {
  const n = String(name || '').trim().toLowerCase();
  return ['cleric', 'druid', 'paladin', 'artificer'].includes(n) ? 'prepared' : ['bard', 'sorcerer', 'warlock', 'ranger'].includes(n) ? 'known'
    : n === 'wizard' ? 'spellbook' : '';
}
function spellCasterKind(c, source) {
  return casterKind(source) || ((c.classes || []).length === 1 ? casterKind(c.classes[0].name) : '');
}

// Changes the page-shaped character `c`; false when the action isn't valid.
export function applyAction(c, a) {
  const n = isInt(a.amount) ? Math.floor(a.amount) : isInt(a.value) ? Math.floor(a.value) : null;
  let i;
  switch (a.op) {
    case 'damage': {
      if (!isInt(a.amount) || a.amount < 0) return false;
      let dmg = damageAfterDefenses(c, Math.min(Math.floor(a.amount), 9999), typeof a.type === 'string' ? a.type.slice(0, 20) : '');
      if (c.concentration && dmg > 0) c.concentrationSaveDc = Math.min(30, Math.max(10, Math.floor(dmg / 2))); // core damageCharacter (#390)
      const absorbed = Math.min(c.tempHp, dmg);
      c.tempHp -= absorbed;
      dmg -= absorbed;
      const w = c.wildShape; // core damageCharacter: a 2014 form's own HP first, the rest carries over
      if (w && w.ownHp && dmg > 0) { const toForm = Math.min(w.hp, dmg); w.hp -= toForm; dmg -= toForm; if (w.hp <= 0) delete c.wildShape; }
      c.hp = Math.max(0, c.hp - dmg);
      endConcentration(c);
      return true;
    }
    case 'dismissConcentrationSave': {
      c.concentrationSaveDc = 0;
      return true;
    }
    case 'heal':
      if (!isInt(a.amount) || a.amount < 0) return false;
      if (c.wildShape && c.wildShape.ownHp) { c.wildShape.hp = Math.min(c.wildShape.maxHp, c.wildShape.hp + Math.min(Math.floor(a.amount), 9999)); return true; }
      if (c.hp === 0 && a.amount > 0) c.deathSaveSuccesses = c.deathSaveFailures = 0;
      c.hp = Math.min(maxHpOf(c), c.hp + Math.min(Math.floor(a.amount), 9999));
      return true;
    case 'maxHpChange': { // temporary (Aid, a reduction): raising it raises HP by as much, lowering it caps them
      if (!isInt(a.value)) return false;
      const before = maxHpOf(c);
      c.maxHpChange = clamp(Math.floor(a.value), -9999, 9999);
      const after = maxHpOf(c);
      if (after > before) c.hp += after - before;
      c.hp = clamp(c.hp, 0, after);
      return true;
    }
    case 'temp':
      if (!isInt(a.value) || a.value < 0) return false;
      c.tempHp = Math.min(Math.floor(a.value), 9999);
      return true;
    case 'inspiration':
      if (typeof a.value !== 'boolean') return false;
      c.inspiration = a.value;
      return true;
    case 'deathSaves':
      if (n === null) return false;
      if (a.kind === 'successes') c.deathSaveSuccesses = clamp(n, 0, 3);
      else if (a.kind === 'failures') c.deathSaveFailures = clamp(n, 0, 3);
      else return false;
      return true;
    case 'condition': {
      const name = str(a.name, 40);
      if (!name || typeof a.add !== 'boolean') return false;
      const at = c.conditions.indexOf(name);
      if (a.add && at < 0) { c.conditions.push(name); endConcentration(c); }
      if (!a.add && at >= 0) c.conditions.splice(at, 1);
      return true;
    }
    case 'ammo': { // -1: one used by an attack roll; +1: undo that
      const it = c.items[a.index];
      if (!isInt(a.index) || !it || !isInt(a.delta)) return false;
      it.spent = it.spent || 0;
      if (a.delta < 0 && it.quantity > 0) { it.quantity--; it.spent++; return true; }
      if (a.delta > 0 && it.spent > 0) { it.quantity++; it.spent--; return true; }
      return false;
    }
    case 'recoverAmmo': {
      const it = c.items[a.index];
      if (!isInt(a.index) || !it) return false;
      it.quantity += Math.floor((it.spent || 0) / 2);
      it.spent = 0;
      return true;
    }
    case 'recoverSlots': { // Arcane / Natural Recovery (core slotRecovery)
      const rule = slotRecovery(c);
      if (!rule || !Array.isArray(a.levels) || !a.levels.length || a.levels.length > 20) return false;
      const used = c.slotsUsed.slice();
      let total = 0;
      for (const l of a.levels) {
        if (!isInt(l) || l < 1 || l > 5 || used[l - 1] <= 0) return false;
        used[l - 1]--;
        total += l;
      }
      if (total > rule.budget) return false;
      c.slotsUsed = used;
      if (rule.resource) rule.resource.used++;
      return true;
    }
    case 'details': { // core: one Background tab field
      if (!DETAIL_FIELDS.includes(a.field) || typeof a.value !== 'string') return false;
      const value = a.value.slice(0, 20000);
      c.details = c.details || {};
      c.details[a.field] = value;
      return true;
    }
    case 'diceColor': // core: "#rrggbb" or "" (the default)
      if (typeof a.color !== 'string' || (a.color && !/^#[0-9a-fA-F]{6}$/.test(a.color))) return false;
      c.diceColor = a.color;
      return true;
    case 'look': { // core: the sheet's look (#425); a theme id ("" = the viewer's own) and "#rrggbb" colors or ""
      const color = x => typeof x === 'string' && (x === '' || /^#[0-9a-fA-F]{6}$/.test(x));
      if (typeof a.theme !== 'string' || !/^[a-z0-9-]{0,32}$/.test(a.theme) || !color(a.accent) || !color(a.background)) return false;
      if (a.frame !== undefined && (typeof a.frame !== 'string' || !/^[a-z0-9-]{0,32}$/.test(a.frame))) return false;
      if (a.image !== undefined && (typeof a.image !== 'string' || !/^[a-z0-9-]{0,32}$/.test(a.image))) return false;
      const frame = a.frame !== undefined ? a.frame : (c.look && c.look.frame) || ''; // optional: the frame style (#426)
      const image = a.image !== undefined ? a.image : (c.look && c.look.image) || ''; // optional: the background (#427)
      if (a.theme || a.accent || a.background || frame || image) c.look = { theme: a.theme, accent: a.accent, background: a.background, frame, image };
      else delete c.look;
      return true;
    }
    case 'trackAmmo':
      if (typeof a.on !== 'boolean') return false;
      c.trackAmmo = a.on;
      return true;
    case 'exhaustion':
      if (!isInt(a.level)) return false;
      c.exhaustion = clamp(Math.floor(a.level), 0, 6);
      return true;
    case 'concentrate':
      dropConcentration(c);
      c.concentration = str(a.name, 120);
      return true;
    case 'addEffect': { // core applyPlayerAction / effectsFromJson
      const e = effectOf(a.effect);
      if (!e || (c.effects || []).length >= 50) return false;
      c.effects = (c.effects || []).concat([e]);
      return true;
    }
    case 'companionHp': { // core applyPlayerAction
      const m = (c.companions || [])[index(a, c.companions || [])];
      if (!m || !isInt(a.hp)) return false;
      m.hp = clamp(Math.floor(a.hp), 0, m.maxHp);
      if (isInt(a.tempHp)) m.tempHp = clamp(Math.floor(a.tempHp), 0, 999);
      return true;
    }
    case 'companionCondition': {
      const m = (c.companions || [])[index(a, c.companions || [])], name = str(a.name, 40);
      if (!m || !name) return false;
      m.conditions = m.conditions || [];
      const at = m.conditions.indexOf(name);
      if (a.add !== false) { if (at < 0 && m.conditions.length < 20) m.conditions.push(name); } else if (at >= 0) m.conditions.splice(at, 1);
      return true;
    }
    case 'wildShape': { // core startWildShape / endWildShape
      if (a.end === true) { if (!c.wildShape) return false; delete c.wildShape; return true; }
      const f = a.form;
      if (!f || typeof f !== 'object' || !str(f.name, 80)) return false;
      const res = c.resources.find(r => r.name.toLowerCase() === 'wild shape');
      if (res) { if (res.used >= res.max) return false; res.used++; }
      const maxHp = num(f.maxHp, 1, 1, 9999), ownHp = c.edition !== 2024;
      c.wildShape = { name: str(f.name, 80), monster: str(f.monster, 120), armorClass: num(f.armorClass, 10, 0, 50), speed: str(f.speed, 80),
        physical: Array.isArray(f.physical) && f.physical.length === 3 ? f.physical.map(v => num(v, 10, 1, 30)) : [10, 10, 10],
        attacks: list(f.attacks, 20, x => ({ name: str(x.name, 80), toHit: str(x.toHit, 30), damage: str(x.damage, 80), range: str(x.range, 40), notes: str(x.notes, 500) })) || [],
        ownHp, maxHp, hp: maxHp };
      if (!ownHp) c.tempHp = Math.max(c.tempHp, c.classes.filter(k => k.name.toLowerCase() === 'druid').reduce((n, k) => n + k.level, 0));
      return true;
    }
    case 'initiative': // for the DM's encounter (core applyPlayerAction); the sheet doesn't change
      return isInt(a.value) && a.value >= -10 && a.value <= 50;
    case 'moveToken': // for the DM's battle map (core applyPlayerAction); the sheet doesn't change
      return isInt(a.col) && isInt(a.row) && a.col >= -1000 && a.col <= 100000 && a.row >= -1000 && a.row <= 100000;
    case 'door': // a battle map door, for the DM's app (core applyPlayerAction); the sheet doesn't change (#504)
      return isInt(a.x) && isInt(a.y) && Math.abs(a.x) <= 100000 && Math.abs(a.y) <= 100000;
    case 'passTime': // core passTime: counts down effects with a duration
      if (!isInt(a.rounds) || a.rounds < 1 || a.rounds > 14400) return false;
      passTime(c, Math.floor(a.rounds));
      return true;
    case 'itemEffect': // core applyPlayerAction: an item's always-on effect; null removes it
      if ((i = index(a, c.items)) < 0) return false;
      if (a.effect === null) delete c.items[i].effect;
      else { const e = effectOf(a.effect); if (!e) return false; c.items[i].effect = e; }
      if (typeof a.needsAttunement === 'boolean') c.items[i].needsAttunement = a.needsAttunement;
      return true;
    case 'removeEffect':
      if ((i = index(a, c.effects || [])) < 0) return false;
      c.effects.splice(i, 1);
      return true;
    case 'slot':
      if (!isInt(a.level) || a.level < 1 || a.level > 9 || !isInt(a.used)) return false;
      c.slotsUsed[a.level - 1] = clamp(Math.floor(a.used), 0, c.slotsMax[a.level - 1]);
      return true;
    case 'pact':
      if (!isInt(a.used)) return false;
      c.pactUsed = clamp(Math.floor(a.used), 0, c.pactSlots);
      return true;
    case 'resource':
      if ((i = index(a, c.resources)) < 0 || !isInt(a.used)) return false;
      c.resources[i].used = clamp(Math.floor(a.used), 0, c.resources[i].max);
      return true;
    case 'hitDice':
      if ((i = index(a, c.classes)) < 0 || !isInt(a.used)) return false;
      c.classes[i].hitDiceUsed = clamp(Math.floor(a.used), 0, c.classes[i].level);
      return true;
    case 'coins':
      if ((i = index(a, c.coins)) < 0 || !isInt(a.value)) return false;
      c.coins[i] = clamp(Math.floor(a.value), 0, 99999999);
      return true;
    case 'money': // core changeCoins: add, or spend breaking larger coins first, then paying with smaller ones
      if ((i = index(a, c.coins)) < 0 || !isInt(a.amount) || a.amount === 0) return false;
      return changeCoins(c.coins, i, Math.max(-99999999, Math.min(99999999, Math.floor(a.amount))));
    case 'notes':
      if (typeof a.text !== 'string') return false;
      c.notes = a.text.slice(0, 200000);
      return true;
    case 'questNote': // for the app's quest board; the character doesn't change
      return typeof a.quest === 'string' && a.quest.length > 0 && typeof a.text === 'string' && a.text.trim().length > 0;
    case 'journalAdd': { // core: a dated entry, title or text needed
      const str = (v, n) => (typeof v === 'string' ? v.slice(0, n) : '');
      const e = {date: str(a.date, 20), title: str(a.title, 200), text: str(a.text, 100000)};
      if ((!e.title && !e.text) || (c.journal || []).length >= 2000) return false;
      (c.journal = c.journal || []).push(e);
      return true;
    }
    case 'journalEdit':
      if ((i = index(a, c.journal || [])) < 0) return false;
      c.journal[i].title = typeof a.title === 'string' ? a.title.slice(0, 200) : '';
      c.journal[i].text = typeof a.text === 'string' ? a.text.slice(0, 100000) : '';
      return true;
    case 'journalRemove':
      if ((i = index(a, c.journal || [])) < 0) return false;
      c.journal.splice(i, 1);
      return true;
    case 'item':
      if ((i = index(a, c.items)) < 0) return false;
      if (isInt(a.quantity)) c.items[i].quantity = clamp(Math.floor(a.quantity), 0, 99999);
      if (typeof a.equipped === 'boolean') c.items[i].equipped = a.equipped;
      if (typeof a.attuned === 'boolean') c.items[i].attuned = a.attuned;
      if (isInt(a.chargesUsed)) c.items[i].chargesUsed = clamp(Math.floor(a.chargesUsed), 0, c.items[i].charges || 0);
      if (typeof a.container === 'string') { // core canPutInContainer: into a container item, never into itself or a loop
        const box = a.container.slice(0, 120), it = c.items[i];
        if (box) {
          let at = c.items.find(x => x.name === box && x.box);
          if (!at || at === it) return false;
          for (let d = 0; d < 8 && at; d++) {
            if (at.container === it.name) return false;
            const up = at.container;
            at = up ? c.items.find(x => x.name === up && x.box) : null;
          }
        }
        it.container = box;
      }
      return true;
    case 'addItem': {
      const name = str(a.name, 120);
      if (!name || c.items.length >= 1000) return false;
      const box = CONTAINERS[name.trim().toLowerCase()];
      c.items.push(Object.assign({ name, quantity: 1, weight: 0, equipped: false, attuned: false, container: '' },
                                 box ? { box: { capacity: box[0], weightless: box[1] } } : {}));
      return true;
    }
    case 'addCustom': { // core: Manage custom (an action, attack, item or spell for this sheet only)
      const name = str(a.name, 120).trim();
      if (!name) return false;
      if (a.kind === 'action') {
        if (c.features.length >= 500) return false;
        const act = isInt(a.activation) ? clamp(a.activation, 0, 3) : 0;
        c.features.push({ name, source: 'Custom', text: ['', '1 action. ', '1 bonus action. ', '1 reaction. '][act] + str(a.text, 5000), activation: act, group: 4 });
        const uses = isInt(a.uses) ? clamp(a.uses, 0, 99) : 0;
        if (uses > 0 && c.resources.length < 100) c.resources.push({ name, max: uses, used: 0, shortRest: a.shortRest === true });
        return true;
      }
      if (a.kind === 'attack') {
        if (c.attacks.length >= 200) return false;
        c.attacks.push({ name, toHit: str(a.toHit, 20), damage: str(a.damage, 80), range: str(a.range, 40), notes: str(a.notes, 500) });
        return true;
      }
      if (a.kind === 'item') {
        if (c.items.length >= 1000) return false;
        c.items.push({ name, quantity: isInt(a.quantity) ? clamp(a.quantity, 0, 99999) : 1, weight: typeof a.weight === 'number' ? clamp(a.weight, 0, 10000) : 0,
                       equipped: false, attuned: false, container: '', description: str(a.text, 5000) });
        return true;
      }
      if (a.kind === 'spell') {
        if (c.spells.length >= 1000) return false;
        const level = isInt(a.level) ? clamp(a.level, 0, 9) : 0;
        c.spells.push({ name, level, edition: 0, prepared: level > 0, alwaysPrepared: false, source: 'Custom', notes: str(a.text, 5000) });
        return true;
      }
      return false;
    }
    case 'removeCustom': { // core: a custom action (and its uses) or any attack
      if (a.kind === 'action') {
        if ((i = index(a, c.features)) < 0 || c.features[i].source !== 'Custom') return false;
        const name = c.features[i].name;
        c.features.splice(i, 1);
        c.resources = c.resources.filter(r => r.name !== name);
        return true;
      }
      if (a.kind === 'attack') {
        if ((i = index(a, c.attacks)) < 0) return false;
        c.attacks.splice(i, 1);
        return true;
      }
      return false;
    }
    case 'removeItem': {
      if ((i = index(a, c.items)) < 0) return false;
      const gone = c.items[i].name;
      for (const inf of c.infusions || []) if (inf.item === gone) inf.item = '';
      c.items.splice(i, 1);
      if (!c.items.some(x => x.name === gone)) for (const x of c.items) if (x.container === gone) x.container = ''; // core renameContainer
      return true;
    }
    case 'infusion': { // core: learn (known limit), forget, or put in an item (active limit, one per item)
      const art = (c.classes || []).find(k => (k.name || '').toLowerCase() === 'artificer');
      const lv = art ? art.level : 0, step = lv >= 18 ? 4 : lv >= 14 ? 3 : lv >= 10 ? 2 : lv >= 6 ? 1 : 0;
      const known = lv < 2 ? 0 : 4 + 2 * step, active = lv < 2 ? 0 : 2 + step;
      c.infusions = c.infusions || [];
      if (typeof a.learn === 'string') {
        const name = a.learn.slice(0, 100);
        if (!name || c.infusions.length >= known || c.infusions.some(x => x.name === name)) return false;
        c.infusions.push({ name, item: '' });
        return true;
      }
      if (isInt(a.forget)) {
        if (a.forget < 0 || a.forget >= c.infusions.length) return false;
        c.infusions.splice(a.forget, 1);
        return true;
      }
      if ((i = index(a, c.infusions)) < 0 || typeof a.item !== 'string') return false;
      const item = a.item.slice(0, 200), inf = c.infusions[i];
      if (item) {
        if (!c.items.some(it => it.name === item) || c.infusions.some(x => x !== inf && x.item === item)) return false;
        if (!inf.item && c.infusions.filter(x => x.item).length >= active) return false;
      }
      inf.item = item;
      return true;
    }
    case 'masteries': { // core: 2024 Weapon Mastery picks, known weapons only, up to the classes' limit
      if (!Array.isArray(a.list) || c.edition !== 2024) return false;
      const lim = (c.classes || []).reduce((n, k) => {
        const name = (k.name || '').toLowerCase(), lv = k.level || 1;
        return n + (name === 'fighter' ? (lv >= 16 ? 6 : lv >= 10 ? 5 : lv >= 4 ? 4 : 3) : name === 'barbarian' ? (lv >= 10 ? 4 : lv >= 4 ? 3 : 2)
          : ['paladin', 'ranger', 'rogue'].includes(name) ? 2 : 0);
      }, 0);
      const list = [];
      for (const v of a.list) {
        const w = typeof v === 'string' && MASTERY_WEAPONS.find(x => x.toLowerCase() === v.trim().toLowerCase());
        if (!w || list.includes(w)) return false;
        list.push(w);
      }
      if (list.length > lim) return false;
      c.masteries = list;
      return true;
    }
    case 'prepare': { // Manage spells: by name; preparing one that isn't on the sheet adds it
      const name = str(a.name, 120);
      if (!name || typeof a.prepared !== 'boolean') return false;
      const ed = a.edition === 2014 || a.edition === 2024 ? a.edition : 0; // a spell of the other rules
      const edOf = x => x.edition === 2014 || x.edition === 2024 ? x.edition : c.edition;
      const s = c.spells.find(x => x.name.toLowerCase() === name.toLowerCase() && (!ed || edOf(x) === ed));
      if (s) { s.prepared = a.prepared; return true; }
      if ((!a.prepared && a.spellbook !== true) || c.spells.length >= 1000) return false; // spellbook: a Wizard copies it in unprepared
      const level = isInt(a.level) ? clamp(Math.floor(a.level), 0, 9) : 0, source = str(a.source, 60) || '';
      // Cantrips and a known caster's spells come only on a level-up (#364).
      if (level === 0 || !['prepared', 'spellbook'].includes(spellCasterKind(c, source))) return false;
      c.spells.push({ name, level, edition: ed === c.edition ? 0 : ed, prepared: a.prepared && level > 0, alwaysPrepared: false, source, notes: '' });
      return true;
    }
    case 'removeSpell': {
      const name = str(a.name, 120);
      const ed = a.edition === 2014 || a.edition === 2024 ? a.edition : 0;
      const at = c.spells.findIndex(x => x.name.toLowerCase() === String(name).toLowerCase() &&
                                         (!ed || (x.edition === 2014 || x.edition === 2024 ? x.edition : c.edition) === ed));
      if (at < 0) return false;
      // Known spells and cantrips go only by a level-up swap (#364).
      const sp = c.spells[at];
      if (sp.alwaysPrepared || !(sp.level > 0) || !['prepared', 'spellbook'].includes(spellCasterKind(c, sp.source))) return false;
      c.spells.splice(at, 1);
      return true;
    }
    case 'addRoll': {
      const formula = str(a.formula, 100), name = str(a.name, 60) || formula;
      if (!formula || rollError(formula) || c.customRolls.length >= 100) return false;
      c.customRolls.push({ name, formula });
      return true;
    }
    case 'spellUses': // a pip clicked (core op "spellUses")
      if ((i = index(a, c.spells)) < 0 || !isInt(a.used) || !(c.spells[i].uses > 0)) return false;
      c.spells[i].used = clamp(Math.trunc(a.used), 0, c.spells[i].uses);
      return true;
    case 'removeRoll':
      if ((i = index(a, c.customRolls)) < 0) return false;
      c.customRolls.splice(i, 1);
      return true;
    case 'rest':
      if (a.kind === 'short') {
        c.pactUsed = 0;
        for (const r of c.resources) if (r.shortRest) r.used = 0;
        for (const sp of c.spells) if (sp.shortRest) sp.used = 0;
        for (const it of c.items || []) if (it.chargesReset === 'short') it.chargesUsed = 0;
        c.effects = (c.effects || []).filter(e => e.until !== 'short');
        passTime(c, 600);
      } else if (a.kind === 'long') {
        for (const sp of c.spells) sp.used = 0;
        // core longRest: rest and dawn charges come back, except dawn ones that regain a roll ("1d4 charges")
        for (const it of c.items || [])
          if (it.chargesReset === 'short' || it.chargesReset === 'long' ||
              (it.chargesReset === 'dawn' && !/\d+d\d+/.test(it.chargesNote || ''))) it.chargesUsed = 0;
        c.effects = (c.effects || []).filter(e => !e.until);
        passTime(c, 4800);
        delete c.wildShape;
        c.slotsUsed = c.slotsUsed.map(() => 0);
        c.pactUsed = 0;
        for (const r of c.resources) r.used = 0;
        c.maxHpChange = 0;
        c.exhaustion = Math.max(0, (c.exhaustion || 0) - 1);
        c.hp = c.maxHp;
        c.tempHp = 0;
        c.deathSaveSuccesses = c.deathSaveFailures = 0;
        for (const k of c.classes) k.hitDiceUsed = a.hitDice === 'all' ? 0 : Math.max(0, k.hitDiceUsed - Math.max(1, Math.floor(k.level / 2)));
      } else {
        return false;
      }
      return true;
    case 'edit':
      if (!a.character || typeof a.character !== 'object') return false;
      editSheet(c, a.character);
      return true;
    case 'buildDraft': // the character builder's progress (core applyPlayerAction)
      if (c.buildState !== 'building' || !a.draft || typeof a.draft !== 'object' || Array.isArray(a.draft)) return false;
      if (JSON.stringify(a.draft).length > 200000) return false;
      c.buildDraft = a.draft;
      return true;
    case 'buildSubmit':
      if (c.buildState !== 'building' || !a.character || typeof a.character !== 'object') return false;
      editSheet(c, a.character);
      if (typeof a.character.name === 'string' && a.character.name.trim()) c.name = a.character.name.trim().slice(0, 80);
      // Its starting equipment and coins (core buildSubmit).
      const items = list(a.character.items, 300, x => ({ name: str(x.name, 120), quantity: num(x.quantity, 1, 0, 9999),
        weight: typeof x.weight === 'number' ? clamp(x.weight, 0, 10000) : 0, equipped: x.equipped === true, attuned: false,
        notes: str(x.notes, 1000), spent: 0 }));
      if (items) c.items = items.filter(x => x.name);
      if (Array.isArray(a.character.coins) && a.character.coins.length === 5) c.coins = a.character.coins.map(v => num(v, 0, 0, 99999999));
      if (typeof a.character.notes === 'string' && a.character.notes) c.notes = a.character.notes.slice(0, 20000);
      if (typeof a.character.portrait === 'string' && /^https?:\/\//.test(a.character.portrait)) c.portrait = a.character.portrait.slice(0, 500);
      c.hp = maxHpOf(c); // a new character starts at full health
      c.buildState = 'pending';
      c.buildNote = '';
      return true;
    case 'roll':
      return typeof a.formula === 'string' && a.formula.length > 0;
    case 'snapshot': // core: the app saves it when it collects the action; the sheet doesn't change
      return a.label === undefined || typeof a.label === 'string';
    case 'cast': {
      if ((i = index(a, c.spells)) < 0 || !isInt(a.level)) return false;
      const spell = c.spells[i], level = Math.floor(a.level);
      if (a.concentration === true) { dropConcentration(c); c.concentration = spell.name; }
      if (spell.level === 0) return true;
      if (a.free === true && level === spell.level) { // no slot: from a feat or species (core castWithoutSlot)
        if (spell.uses > 0) { if ((spell.used || 0) >= spell.uses) return false; spell.used = (spell.used || 0) + 1; return true; }
        const r = spell.resource ? c.resources.find(x => x.name === spell.resource) : null;
        if (r) { if (r.used >= r.max) return false; ++r.used; }
        return true;
      }
      if (level < spell.level || level > 9) return false;
      if (c.slotsUsed[level - 1] < c.slotsMax[level - 1]) { ++c.slotsUsed[level - 1]; return true; }
      if (c.pactSlots > 0 && c.pactLevel >= level && c.pactUsed < c.pactSlots) { ++c.pactUsed; return true; }
      return false;
    }
    default:
      return false;
  }
}

// The player's edit mode, like the app's applySheetEdit: only the fields the edit has change; live
// play state, inventory, coins and notes have their own actions.
const SKILLS = ['Acrobatics', 'Animal Handling', 'Arcana', 'Athletics', 'Deception', 'History', 'Insight',
                'Intimidation', 'Investigation', 'Medicine', 'Nature', 'Perception', 'Performance', 'Persuasion',
                'Religion', 'Sleight of Hand', 'Stealth', 'Survival'];
const num = (v, fallback, lo, hi) => (isInt(v) ? clamp(Math.trunc(v), lo, hi) : fallback);
const strList = (v, max) => (Array.isArray(v) ? v.filter(x => typeof x === 'string' && x).slice(0, max).map(x => x.slice(0, 200)) : null);
function list(v, max, make) {
  if (!Array.isArray(v)) return null;
  return v.filter(x => x && typeof x === 'object').slice(0, max).map(make).filter(x => x.name);
}

export function editSheet(c, e) {
  for (const [key, max] of [['player', 120], ['species', 120], ['background', 120], ['alignment', 60], ['spellcastingAbility', 3]])
    if (typeof e[key] === 'string') c[key] = e[key].slice(0, max);
  c.experience = num(e.experience, c.experience, 0, 10000000);
  const classes = list(e.classes, 12, k => {
    const level = num(k.level, 1, 1, 20);
    return { name: str(k.name, 60), subclass: str(k.subclass, 80), level, hitDie: num(k.hitDie, 8, 4, 12),
             hitDiceUsed: num(k.hitDiceUsed, 0, 0, level) };
  });
  if (classes) c.classes = classes;
  if (Array.isArray(e.abilities) && e.abilities.length === 6)
    e.abilities.forEach((v, i) => { if (isInt(v)) c.abilities[i] = clamp(Math.trunc(v), 1, 30); });
  for (const [k, lo, hi] of [['abilityOther', -20, 20], ['abilityOverride', 0, 30]])
    if (Array.isArray(e[k]) && e[k].length === 6) {
      const now = Array.isArray(c[k]) && c[k].length === 6 ? c[k].slice() : [0, 0, 0, 0, 0, 0];
      e[k].forEach((v, i) => { if (typeof v === 'number' && isFinite(v)) now[i] = clamp(Math.trunc(v), lo, hi); });
      c[k] = now;
    }
  if (Array.isArray(e.saveProficient) && e.saveProficient.length === 6)
    e.saveProficient.forEach((v, i) => { if (typeof v === 'boolean') c.saveProficient[i] = v; });
  if (e.skills && typeof e.skills === 'object') {
    c.skills = {};
    for (const name of SKILLS) if (isInt(e.skills[name]) && e.skills[name] > 0) c.skills[name] = clamp(e.skills[name], 1, 2);
  }
  if (typeof e.jackOfAllTrades === 'boolean') c.jackOfAllTrades = e.jackOfAllTrades;
  for (const [key, max] of [['armorProficiencies', 50], ['weaponProficiencies', 50], ['toolProficiencies', 50], ['languages', 50], ['senses', 20], ['masteries', 12]]) {
    const l = strList(e[key], max);
    if (l) c[key] = l;
  }
  // What the species and background gave (core applySheetEdit): a small object, or null to forget it.
  if (e.origin && typeof e.origin === 'object' && !Array.isArray(e.origin) && JSON.stringify(e.origin).length <= 20000) c.origin = e.origin;
  else if (e.origin === null) delete c.origin;
  c.armorClass = num(e.armorClass, c.armorClass, 0, 50);
  c.maxHp = num(e.maxHp, c.maxHp, 1, 9999);
  c.hp = Math.min(c.hp, maxHpOf(c));
  c.speed = num(e.speed, c.speed, 0, 500);
  for (const [key, lo, hi] of [['initiativeOverride', -20, 30], ['passivePerceptionOverride', 0, 50]]) {
    if (e[key] === null) c[key] = null;
    else if (isInt(e[key])) c[key] = clamp(Math.trunc(e[key]), lo, hi);
  }
  if (Array.isArray(e.slotsMax) && e.slotsMax.length === 9)
    e.slotsMax.forEach((v, i) => { c.slotsMax[i] = num(v, 0, 0, 9); c.slotsUsed[i] = Math.min(c.slotsUsed[i], c.slotsMax[i]); });
  c.pactSlots = num(e.pactSlots, c.pactSlots, 0, 9);
  c.pactLevel = num(e.pactLevel, c.pactLevel, 0, 9);
  c.pactUsed = Math.min(c.pactUsed, c.pactSlots);
  const resources = list(e.resources, 50, r => {
    const max = num(r.max, 1, 1, 99);
    return { name: str(r.name, 80), max, used: num(r.used, 0, 0, max), shortRest: r.shortRest === true };
  });
  if (resources) c.resources = resources;
  const attacks = list(e.attacks, 100, x => ({ name: str(x.name, 80), toHit: str(x.toHit, 30), damage: str(x.damage, 120),
                                               range: str(x.range, 40), notes: str(x.notes, 300) }));
  if (attacks) c.attacks = attacks;
  const spells = list(e.spells, 300, x => ({ name: str(x.name, 80), level: num(x.level, 0, 0, 9), prepared: x.prepared === true,
                                             alwaysPrepared: x.alwaysPrepared === true, source: str(x.source, 80), notes: str(x.notes, 1000),
                                             ...spellUses(x) }));
  if (spells) c.spells = spells;
  const features = list(e.features, 300, x => ({ name: str(x.name, 120), source: str(x.source, 80), text: str(x.text, 20000) }));
  if (features) c.features = features;
}

// Active effects (core CharacterEffect): concentration ends the ones tied to it; rests end the timed ones.
function dropConcentration(c) {
  const spell = c.concentration;
  c.concentration = '';
  c.concentrationSaveDc = 0;
  if (spell) c.effects = (c.effects || []).filter(e => !(e.concentration && e.name === spell));
}
function passTime(c, rounds) {
  const ended = [];
  c.effects = (c.effects || []).filter(e => { if (!(e.rounds > 0)) return true; e.rounds -= rounds; if (e.rounds > 0) return true; ended.push(e.name); return false; });
  if (c.concentration && ended.includes(c.concentration)) dropConcentration(c);
}
function effectOf(x) {
  if (!x || typeof x !== 'object' || typeof x.name !== 'string' || !x.name) return null;
  const e = { name: str(x.name, 80), source: str(x.source, 40) };
  const n = (k, lo, hi, def) => { const v = num(x[k], def, lo, hi); if (v !== def) e[k] = v; };
  n('ac', -20, 20, 0); n('speed', -200, 200, 0); n('speedPercent', 0, 400, 100); n('rounds', 0, 14400, 0);
  for (const [k, max] of [['attack', 30], ['damage', 30], ['save', 30], ['check', 30], ['advantage', 120], ['disadvantage', 120], ['resist', 200], ['notes', 1000]])
    if (typeof x[k] === 'string' && x[k]) e[k] = x[k].slice(0, max);
  if (x.until === 'short' || x.until === 'long') e.until = x.until;
  if (x.concentration === true) e.concentration = true;
  for (const [k, lo, hi] of [['abilitySet', 0, 30], ['abilityBonus', -10, 10]])
    if (Array.isArray(x[k]) && x[k].length === 6 && x[k].some(v => v)) e[k] = x[k].map(v => num(v, 0, lo, hi));
  return e;
}

function spellUses(x) {
  const uses = num(x.uses, 0, 0, 99);
  return { uses, used: num(x.used, 0, 0, uses), shortRest: x.shortRest === true, resource: str(x.resource, 80) };
}

// ---- dice -----------------------------------------------------------------------------------------
// Sums of dice groups and numbers: 2d6+3, 1d20-1, 4d6kh3, 2d20kl1, d%. (The app's roller takes more;
// those formulas roll once the app is back, or in TaleSpire.)
const TERM = /^(\d*)d(\d+|%)(?:(kh|kl|dh|dl|k)(\d+))?$|^(\d+)$/;

function terms(formula) {
  const f = formula.replace(/\s+/g, '').toLowerCase();
  if (!f || f.length > 100) return null;
  const out = [];
  const re = /([+-]?)([^+-]+)/g;
  let m, used = 0;
  while ((m = re.exec(f))) {
    if (m.index !== used) return null;
    used = re.lastIndex;
    const t = TERM.exec(m[2]);
    if (!t) return null;
    const sign = m[1] === '-' ? -1 : 1;
    if (t[5] !== undefined) { out.push({ sign, value: Number(t[5]) }); continue; }
    const count = t[1] ? Number(t[1]) : 1, sides = t[2] === '%' ? 100 : Number(t[2]);
    if (count < 1 || count > 100 || sides < 1 || sides > 1000) return null;
    const keep = t[3] ? { mode: t[3] === 'k' ? 'kh' : t[3], n: Number(t[4]) } : null;
    if (keep && (keep.n < 0 || keep.n > count)) return null;
    out.push({ sign, count, sides, keep });
  }
  return used === f.length && out.length ? out : null;
}

export function rollError(formula) {
  return terms(formula) ? '' : 'use dice like 2d6+3, 1d20-1 or 4d6kh3 while the DM\'s app is away';
}

export function roll(formula, random = Math.random) {
  const ts = terms(formula) || [];
  let total = 0;
  const parts = [];
  for (const t of ts) {
    if (t.value !== undefined) { total += t.sign * t.value; parts.push((t.sign < 0 ? '- ' : '+ ') + t.value); continue; }
    const dice = [];
    for (let k = 0; k < t.count; ++k) dice.push(1 + Math.floor(random() * t.sides));
    let kept = dice.map((v, k) => k);
    if (t.keep) {
      const order = kept.slice().sort((x, y) => dice[x] - dice[y]); // lowest first
      const n = t.keep.n;
      kept = t.keep.mode === 'kh' ? order.slice(order.length - n) : t.keep.mode === 'kl' ? order.slice(0, n)
           : t.keep.mode === 'dl' ? order.slice(n) : order.slice(0, order.length - n);
    }
    const sum = kept.reduce((s, k) => s + dice[k], 0);
    total += t.sign * sum;
    const shown = dice.map((v, k) => (kept.includes(k) ? String(v) : '~' + v + '~')).join(', ');
    parts.push((t.sign < 0 ? '- ' : '+ ') + t.count + 'd' + t.sides + (t.keep ? t.keep.mode + t.keep.n : '') + ' [' + shown + ']');
  }
  const body = parts.join(' ').replace(/^\+ /, '');
  return { total, text: body + ' = ' + total };
}

// A TaleSpire dice link, like the app's taleSpireRoll (core/talespire.cpp): sums of dice and numbers,
// and a single 2d20kh1 / 2d20kl1 as 2d20 with a note. Anything else: null.
export function taleSpireRoll(name, formula) {
  const ts = terms(formula);
  if (!ts) return null;
  let note = '';
  const keeps = ts.filter(t => t.keep);
  if (keeps.length > 1) return null;
  if (keeps.length === 1) {
    const k = keeps[0];
    if (k.count !== 2 || k.sides !== 20 || k.keep.n !== 1 || (k.keep.mode !== 'kh' && k.keep.mode !== 'kl')) return null;
    note = k.keep.mode === 'kh' ? 'advantage: keep the highest' : 'disadvantage: keep the lowest';
  }
  if (ts.some(t => t.sides === 100)) return null;
  const dice = ts.map((t, k) => (t.sign < 0 ? '-' : k ? '+' : '') + (t.value !== undefined ? t.value : t.count + 'd' + t.sides))
                 .join('');
  const url = 'talespire://dice/' + (name ? encodeURIComponent(name) + ':' : '') + dice;
  return { url, dice, note };
}
