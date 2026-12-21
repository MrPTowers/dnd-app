// DnD Toolbox Symbiote: finds the app on this computer (127.0.0.1, ports 8670-8689), reads its
// state and sends it events. The pairing code is kept in TaleSpire's Symbiote storage.
'use strict';

const FIRST_PORT = 8670, LAST_PORT = 8689;
const toolbox = { code: '', port: 0, state: null, connected: false, handlers: {} };

// ---- storage (TaleSpire's when the API is there, else the page's) -------------------------------
async function loadCode() {
  try {
    if (window.TS && TS.localStorage) return (await TS.localStorage.global.getBlob()) || '';
  } catch (e) { /* fall through */ }
  try { return localStorage.getItem('dnd-toolbox-code') || ''; } catch (e) { return ''; }
}
async function saveCode(code) {
  try {
    if (window.TS && TS.localStorage) { await TS.localStorage.global.setBlob(code); return; }
  } catch (e) { /* fall through */ }
  try { localStorage.setItem('dnd-toolbox-code', code); } catch (e) { /* nothing to do */ }
}

// ---- talking to the app --------------------------------------------------------------------------
function base(port) { return 'http://127.0.0.1:' + port + '/symbiote/' + toolbox.code + '/'; }

async function getState(port) {
  const controller = new AbortController();
  const timer = setTimeout(() => controller.abort(), 800);
  try {
    const r = await fetch(base(port) + 'state', { cache: 'no-store', signal: controller.signal });
    return r.ok ? await r.json() : null;
  } catch (e) {
    return null;
  } finally {
    clearTimeout(timer);
  }
}

async function findApp() {
  for (let port = FIRST_PORT; port <= LAST_PORT; ++port) {
    const state = await getState(port);
    if (state) return { port, state };
  }
  return null;
}

// Sends one event ({type: ...}) to the app. text/plain keeps the browser from needing a preflight.
async function sendToApp(event) {
  if (!toolbox.connected) return false;
  try {
    const r = await fetch(base(toolbox.port) + 'event',
                          { method: 'POST', headers: { 'Content-Type': 'text/plain' }, body: JSON.stringify(event) });
    return r.ok;
  } catch (e) {
    return false;
  }
}

// This Symbiote's version (the manifest's "version"; tests/talespire/symbiote_test.mjs checks they match). The app
// sends the version it ships, and an older Symbiote says how to update (#458).
const SYMBIOTE_VERSION = '1.2';
function olderVersion(mine, theirs) {
  const a = String(mine).split('.').map(Number), b = String(theirs).split('.').map(Number);
  for (let i = 0; i < Math.max(a.length, b.length); i++) {
    if ((a[i] || 0) !== (b[i] || 0)) return (a[i] || 0) < (b[i] || 0);
  }
  return false;
}

// The header's in-game date and turn clock (#458): the turn is timed here, from when the active combatant changes.
const turn = { id: null, since: 0 };
function showClock(state) {
  const box = document.getElementById('clock');
  const enc = state.encounter;
  const active = enc && Array.isArray(enc.entries) ? enc.entries.find(e => e.active) : null;
  if (!active) turn.id = null;
  else if (active.id !== turn.id) { turn.id = active.id; turn.since = Date.now(); }
  document.getElementById('gameDate').textContent = state.gameDate || '';
  const clock = document.getElementById('turnClock');
  if (active) {
    const s = Math.floor((Date.now() - turn.since) / 1000);
    clock.textContent = 'Round ' + (enc.round || 1) + ' \u00b7 ' + active.name + ' \u00b7 ' +
                        Math.floor(s / 60) + ':' + String(s % 60).padStart(2, '0');
    clock.className = s >= 120 ? 'long' : '';
    clock.title = 'How long this turn has run (counted here, from when it started)';
  } else {
    clock.textContent = '';
  }
  box.classList.toggle('hidden', !state.gameDate && !active);
  const update = document.getElementById('update');
  const old = state.symbioteVersion && olderVersion(SYMBIOTE_VERSION, state.symbioteVersion);
  update.classList.toggle('hidden', !old);
  if (old) update.textContent = 'This Symbiote (' + SYMBIOTE_VERSION + ') is older than the one the app ships (' +
    state.symbioteVersion + '). In the app: Settings, TaleSpire Symbiote, Install in TaleSpire; then reload it here.';
}

// Other parts register here to get the app's state as it changes.
function onAppState(handler) { (toolbox.handlers.state = toolbox.handlers.state || []).push(handler); }

function setStatus(kind, text) {
  document.getElementById('dot').className = 'dot' + (kind ? ' ' + kind : '');
  document.getElementById('status').textContent = text;
}

function show(section) {
  document.getElementById('setup').classList.toggle('hidden', section !== 'setup');
  document.getElementById('app').classList.toggle('hidden', section !== 'app');
}

async function poll() {
  if (!toolbox.code) return;
  let state = toolbox.port ? await getState(toolbox.port) : null;
  if (!state) {
    const found = await findApp();
    if (found) { toolbox.port = found.port; state = found.state; }
  }
  if (state) {
    if (!toolbox.connected) setStatus('ok', 'Connected to DnD Toolbox ' + (state.version || ''));
    toolbox.connected = true;
    toolbox.state = state;
    show('app');
    showClock(state);
    for (const h of toolbox.handlers.state || []) h(state);
  } else {
    toolbox.connected = false;
    setStatus('bad', 'Not connected: is "Connect to the Symbiote" on in the app?');
  }
  setTimeout(poll, toolbox.connected ? 1000 : 3000);
}

async function pair() {
  const code = document.getElementById('code').value.trim().toLowerCase();
  const error = document.getElementById('setupError');
  if (!code) { error.textContent = 'Paste the pairing code from the app first.'; return; }
  toolbox.code = code;
  setStatus('', 'Looking for DnD Toolbox...');
  const found = await findApp();
  if (!found) {
    toolbox.code = '';
    setStatus('bad', 'Not connected');
    error.textContent = 'Couldn\'t reach the app with that code. Check that "Connect to the Symbiote this session" ' +
                        'is ticked in the app and the code matches.';
    return;
  }
  error.textContent = '';
  await saveCode(code);
  toolbox.port = found.port;
  poll();
}

async function start() {
  if (start.done) return;
  start.done = true;
  document.getElementById('pair').addEventListener('click', pair);
  document.getElementById('code').addEventListener('keydown', e => { if (e.key === 'Enter') pair(); });
  document.getElementById('unpair').addEventListener('click', async () => {
    toolbox.code = ''; toolbox.connected = false; toolbox.port = 0;
    await saveCode('');
    setStatus('', 'Not paired');
    show('setup');
  });
  for (const tab of document.querySelectorAll('nav button')) {
    tab.addEventListener('click', () => {
      for (const t of document.querySelectorAll('nav button')) t.classList.toggle('active', t === tab);
      for (const p of document.querySelectorAll('[data-panel]'))
        p.classList.toggle('hidden', p.dataset.panel !== tab.dataset.tab);
    });
  }
  toolbox.code = await loadCode();
  if (toolbox.code) {
    setStatus('', 'Looking for DnD Toolbox...');
    show('app');
    poll();
  } else {
    setStatus('', 'Not paired');
    show('setup');
  }
}

// TaleSpire calls this (named in the manifest) once its API is ready; outside TaleSpire (a normal
// browser, for testing) the page starts on load.
function onStateChangeEvent(event) {
  if (event && (event.kind === 'hasInitialized' || event.kind === 'hasInitalized')) start();
}
window.addEventListener('load', () => { if (!window.TS) start(); });
setTimeout(start, 12000); // in case the API never reports in
