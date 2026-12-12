// DnD Toolbox Player Symbiote: shows the player's page from the DM's DnD Toolbox (their player
// link) and puts the rolls made on it into TaleSpire's dice tray. The page asks for a roll with
// window.postMessage({type: 'dnd-toolbox-roll', name, dice}); only messages from the link's own
// address are used. The link is kept in TaleSpire's Symbiote storage.
'use strict';

const player = { link: '', origin: '' };
// This Symbiote's version (the manifest's "version"; tests/talespire/symbiote_test.mjs checks they match). The page
// gets it and says when a newer one is out (#458).
const SYMBIOTE_VERSION = '1.2';

async function loadLink() {
  try {
    if (window.TS && TS.localStorage) return (await TS.localStorage.global.getBlob()) || '';
  } catch (e) { /* fall through */ }
  try { return localStorage.getItem('dnd-toolbox-player-link') || ''; } catch (e) { return ''; }
}
async function saveLink(link) {
  try {
    if (window.TS && TS.localStorage) { await TS.localStorage.global.setBlob(link); return; }
  } catch (e) { /* fall through */ }
  try { localStorage.setItem('dnd-toolbox-player-link', link); } catch (e) { /* nothing to do */ }
}

// The player link from whatever was pasted (with or without the trailing slash), or "": the app's
// "https://<worker>/p/<campaign key>/c/<token>/" (player pages anywhere) or "http://<ip>:<port>/c/<token>/"
// (on the network). Checked by tests/talespire/symbiote_test.mjs against every link the app hands out.
function normalize(text) {
  let url;
  try { url = new URL(String(text).trim()); } catch (e) { return ''; }
  if (url.protocol !== 'http:' && url.protocol !== 'https:') return '';
  const m = /^((?:\/p\/[A-Za-z0-9-]{8,40})?\/c\/[A-Za-z0-9]+)(?:\/|$)/.exec(url.pathname);
  return m ? url.origin + m[1] + '/' : '';
}

function show(section) {
  document.getElementById('setup').classList.toggle('hidden', section !== 'setup');
  document.getElementById('sheet').classList.toggle('hidden', section !== 'sheet');
}

function open(link) {
  player.link = link;
  player.origin = new URL(link).origin;
  document.getElementById('page').src = link + '?symbiote=1&sv=' + SYMBIOTE_VERSION;
  show('sheet');
}

async function save() {
  const link = normalize(document.getElementById('link').value);
  const error = document.getElementById('error');
  if (!link) {
    error.textContent = 'That isn\'t a player link. Ask your DM for the link from your character sheet ' +
                        '(the one that opens your sheet, with /c/ in it).';
    return;
  }
  error.textContent = '';
  await saveLink(link);
  open(link);
}

// TaleSpire takes sums of dice and numbers, and groups split by "/".
const DICE = /^[0-9d+\-/]{1,60}$/;

window.addEventListener('message', async event => {
  if (!player.origin || event.origin !== player.origin) return;
  const m = event.data;
  if (!m || m.type !== 'dnd-toolbox-roll' || typeof m.dice !== 'string' || !DICE.test(m.dice)) return;
  const name = typeof m.name === 'string' ? m.name.slice(0, 60) : '';
  document.getElementById('last').textContent = (name ? name + ': ' : '') + m.dice + (m.note ? ' (' + m.note + ')' : '');
  if (!window.TS) return;
  try {
    await TS.dice.putDiceInTray([{ name, roll: m.dice }], false);
  } catch (e) {
    document.getElementById('last').textContent = 'TaleSpire didn\'t take that roll: ' + m.dice;
  }
});

async function start() {
  if (start.done) return;
  start.done = true;
  document.getElementById('save').addEventListener('click', save);
  document.getElementById('link').addEventListener('keydown', e => { if (e.key === 'Enter') save(); });
  document.getElementById('change').addEventListener('click', () => {
    document.getElementById('link').value = player.link;
    document.getElementById('page').src = 'about:blank';
    player.origin = '';
    show('setup');
  });
  const link = normalize(await loadLink());
  if (link) open(link);
  else show('setup');
}

// TaleSpire calls this (named in the manifest) once its API is ready; outside TaleSpire (a normal
// browser, for testing) the page starts on load.
function onStateChangeEvent(event) {
  if (event && (event.kind === 'hasInitialized' || event.kind === 'hasInitalized')) start();
}
window.addEventListener('load', () => { if (!window.TS) start(); });
setTimeout(start, 12000); // in case the API never reports in
