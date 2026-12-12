// The TaleSpire player Symbiote's link parser (assets/talespire-player-symbiote/app.js, normalize) against
// every player link the app hands out, so a change to the links fails here instead of reaching players (#318).
// Run: node tests/talespire/symbiote_test.mjs
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import vm from 'node:vm';

const source = readFileSync(new URL('../../assets/talespire-player-symbiote/app.js', import.meta.url), 'utf8');
// The Symbiote runs in a page: give it just enough of one to load, without starting it.
const sandbox = { URL, window: { addEventListener() {} }, document: {}, setTimeout() {}, localStorage: null };
vm.createContext(sandbox);
vm.runInContext(source + '\nthis.normalize = normalize;', sandbox);
const { normalize } = sandbox;

const token = 'abcdefghjkmnpq23'; // core newPlayerToken: 16 of a-z (no i, l, o) and 2-9
const key = 'k7mnpqrstuvwxyz2';   // core newCloudKey(16), the campaign key in the worker's /p/<key>/
const cases = [
  // Player pages anywhere (Cloudflare Worker): CloudPlayerBaseUrl() + "c/<token>/"
  [`https://dnd-toolbox.someone.workers.dev/p/${key}/c/${token}/`, `https://dnd-toolbox.someone.workers.dev/p/${key}/c/${token}/`],
  [`https://dnd-toolbox.someone.workers.dev/p/${key}/c/${token}`, `https://dnd-toolbox.someone.workers.dev/p/${key}/c/${token}/`],
  [`  https://dnd-toolbox.someone.workers.dev/p/${key}/c/${token}/?tab=spells  `, `https://dnd-toolbox.someone.workers.dev/p/${key}/c/${token}/`],
  [`https://dnd-toolbox.someone.workers.dev/p/${key}/c/${token}/levelup.json`, `https://dnd-toolbox.someone.workers.dev/p/${key}/c/${token}/`],
  // On the network: PlayerSharingBaseUrl() + "c/<token>/"
  [`http://192.168.1.20:8765/c/${token}/`, `http://192.168.1.20:8765/c/${token}/`],
  [`http://192.168.1.20:8765/c/${token}`, `http://192.168.1.20:8765/c/${token}/`],
  // Over the internet while the app runs (quick tunnel): InternetSharingBaseUrl() + "c/<token>/"
  [`https://quiet-river-1234.trycloudflare.com/c/${token}/`, `https://quiet-river-1234.trycloudflare.com/c/${token}/`],
];
for (const [link, expected] of cases) assert.equal(normalize(link), expected, link);

// Not player links: the shared read-only page, the invite, other addresses, junk.
for (const bad of [
  `https://dnd-toolbox.someone.workers.dev/p/${key}/v/abcdefghjkmn/`,
  `https://dnd-toolbox.someone.workers.dev/j/ABCDEF`,
  `https://dnd-toolbox.someone.workers.dev/p/${key}/`,
  `https://dnd-toolbox.someone.workers.dev/p/short/c/${token}/`,
  `https://example.com/x/c/${token}/`,
  `ftp://192.168.1.20/c/${token}/`,
  `http://192.168.1.20:8765/c/${token}x!/`,
  'not a link',
  '',
]) assert.equal(normalize(bad), '', bad);

// Each Symbiote's SYMBIOTE_VERSION matches its manifest, and the player page expects the player Symbiote's (#458).
const versionIn = (file, name) => {
  const m = new RegExp(name + " = '([0-9.]+)'").exec(readFileSync(new URL(file, import.meta.url), 'utf8'));
  return m ? m[1] : '';
};
const manifestVersion = dir => JSON.parse(readFileSync(new URL(`../../assets/${dir}/manifest.json`, import.meta.url), 'utf8')).version;
assert.equal(versionIn('../../assets/talespire-symbiote/app.js', 'SYMBIOTE_VERSION'), manifestVersion('talespire-symbiote'));
assert.equal(versionIn('../../assets/talespire-player-symbiote/app.js', 'SYMBIOTE_VERSION'),
             manifestVersion('talespire-player-symbiote'));
assert.equal(versionIn('../../assets/player_page/app.js', 'PLAYER_SYMBIOTE_VERSION'),
             manifestVersion('talespire-player-symbiote'));

console.log('symbiote link tests passed');
