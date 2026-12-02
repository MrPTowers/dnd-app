#include "core/player_sheet.h"

#include "core/character.h"
#include "core/dice_roller.h"
#include "core/storage.h"
#include "core/talespire.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <functional>
#include <random>
#include <sstream>

namespace dnd {

namespace {

using json = nlohmann::json;

const char* kPage = R"page(<!doctype html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Player View</title>
<style>
:root { --bg:#16120f; --surface:#221c17; --raised:#2c241d; --text:#efe6d4; --muted:#9c8f7c; --accent:#d4a548;
        --ok:#6cbf6a; --warn:#e0a03c; --bad:#d9534f; --line:#3a3027; }
* { box-sizing:border-box; }
body { margin:0; background:var(--bg); color:var(--text); font:16px/1.4 system-ui, sans-serif; }
main { max-width:60em; margin:0 auto; padding:12px 16px 7em; }
h1 { font-family:Georgia, serif; color:var(--accent); margin:.1em 0 0; font-size:1.9em; }
h2 { font-size:.8em; letter-spacing:.08em; text-transform:uppercase; color:var(--muted); margin:1.2em 0 .4em; }
.muted { color:var(--muted); } .small { font-size:.85em; }
.card { background:var(--surface); border-radius:10px; padding:10px 12px; margin:8px 0; }
.row { display:flex; flex-wrap:wrap; gap:8px; align-items:center; }
.grow { flex:1 1 auto; }
button, select, input, textarea { font:inherit; color:var(--text); background:var(--raised); border:1px solid var(--line);
  border-radius:8px; padding:6px 10px; }
button { cursor:pointer; } button:active { transform:translateY(1px); }
button.primary { background:var(--accent); color:#1b140c; border-color:var(--accent); font-weight:600; }
button.bad { color:var(--bad); } button.ok { color:var(--ok); }
button.link { background:none; border:none; padding:2px 4px; color:var(--text); text-align:left; }
input[type=number] { width:5.5em; }
.tiles { display:grid; grid-template-columns:repeat(auto-fill, minmax(5.4em, 1fr)); gap:8px; }
.tile { background:var(--surface); border:1px solid var(--line); border-radius:10px; padding:6px; text-align:center; cursor:pointer; }
.tile .k { font-size:.75em; color:var(--muted); text-transform:uppercase; }
.tile .v { font-family:Georgia, serif; font-size:1.6em; }
.tile .s { font-size:.8em; color:var(--accent); }
.tile.static { cursor:default; }
.hpbar { height:12px; border-radius:6px; background:var(--raised); overflow:hidden; margin:6px 0; }
.hpbar div { height:100%; background:var(--ok); }
.chip { display:inline-block; border:1px solid var(--warn); color:var(--warn); border-radius:999px; padding:1px 10px; margin:2px; }
.chip button { background:none; border:none; color:inherit; padding:0 0 0 6px; }
.pip { width:1.6em; height:1.6em; padding:0; border-radius:50%; }
.pip.on { background:var(--accent); border-color:var(--accent); }
.skills { columns:2 13em; column-gap:16px; }
.skill { display:flex; justify-content:space-between; width:100%; padding:3px 6px; break-inside:avoid; }
.skill.p { color:var(--text); font-weight:600; } .skill:not(.p) { color:var(--muted); }
.tabs { display:flex; gap:4px; flex-wrap:wrap; border-bottom:1px solid var(--line); margin-top:16px; }
.tabs button { border:none; border-radius:8px 8px 0 0; background:none; color:var(--muted); }
.tabs button.on { background:var(--surface); color:var(--accent); }
table { width:100%; border-collapse:collapse; }
td, th { text-align:left; padding:6px 4px; border-bottom:1px solid var(--line); vertical-align:middle; }
th { font-size:.8em; color:var(--muted); font-weight:normal; }
details { background:var(--surface); border-radius:8px; margin:6px 0; padding:6px 10px; }
summary { cursor:pointer; }
.pre { white-space:pre-wrap; }
textarea { width:100%; min-height:16em; }
#rolls { position:fixed; left:0; right:0; bottom:0; background:rgba(22,18,15,.96); border-top:1px solid var(--line);
         padding:8px max(16px, calc((100% - 60em) / 2 + 16px)); }
#rolls .last { font-family:Georgia, serif; font-size:1.2em; color:var(--accent); }
.seg button { border-radius:0; } .seg button:first-child { border-radius:8px 0 0 8px; } .seg button:last-child { border-radius:0 8px 8px 0; }
.seg button.on { background:var(--accent); color:#1b140c; }
.order .card.current { outline:2px solid var(--accent); }
.die { min-width:4.2em; font-weight:600; }
.die b { color:var(--accent); }
#error { color:var(--bad); }
img.handout { max-width:100%; border-radius:8px; display:block; margin:8px auto; }
.shown { display:flex; gap:6px; flex-wrap:wrap; margin-bottom:10px; }
.shown button { border-radius:999px; }
.shown button.on { background:var(--accent); color:#1b140c; border-color:var(--accent); font-weight:600; }
.ro .edit { display:none !important; }
.ro .tile, .ro .skill, .ro .card button, .ro table button, .ro .pip, .ro input, .ro .tiles button { pointer-events:none; }
.jmap { position:relative; width:fit-content; margin:8px auto; }
.jmap img { margin:0; }
.jmap svg { position:absolute; inset:0; width:100%; height:100%; }
.party { position:absolute; width:18px; height:18px; margin:-9px 0 0 -9px; border-radius:50%; background:var(--ok); border:3px solid #000; }
.big { font-family:Georgia, serif; color:var(--accent); font-size:1.5em; }
</style></head>
<body><main id="app"><p class="muted">Loading...</p></main>
<div id="rolls"></div>
<script>
const esc = s => String(s == null ? '' : s).replace(/[&<>"']/g, c => ({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));
const sign = n => (n >= 0 ? '+' : '') + n;
const ABIL = ['STR','DEX','CON','INT','WIS','CHA'];
const CONDITIONS = ['Blinded','Charmed','Deafened','Exhaustion','Frightened','Grappled','Incapacitated','Invisible',
  'Paralyzed','Petrified','Poisoned','Prone','Restrained','Stunned','Unconscious','Concentrating'];
let party = [], sheet = null, own = false, view = null, feed = [], lastFeed = '', shown = null, tab = 'actions', mode = 0, pending = false;
const inSymbiote = /[?&]symbiote=1/.test(location.search) && window.parent !== window;
const personal = /\/c\/[^/]+\/?$/.test(location.pathname);
let taleSpire = false;
try { taleSpire = inSymbiote ? localStorage.getItem('taleSpireTray') !== '0' : localStorage.getItem('taleSpire') === '1'; tab = localStorage.getItem('tab') || tab; shown = localStorage.getItem('shown'); } catch (e) {}
const open = new Set();

async function send(action) {
  if (!own) return;
  try {
    const r = await fetch('action', {method:'POST', headers:{'Content-Type':'application/json'}, body:JSON.stringify(action)});
    const reply = await r.json();
    if (reply.error) showError(reply.error);
    if (reply.dice && inSymbiote) window.parent.postMessage({type:'dnd-toolbox-roll', name:reply.name, dice:reply.dice, note:reply.note}, '*');
    else if (reply.talespire) window.location.href = reply.talespire;
  } catch (e) {}
  setTimeout(load, 250);
}
let errorTimer = 0;
function showError(text) {
  const el = document.getElementById('error');
  if (!el) return;
  el.textContent = text;
  clearTimeout(errorTimer);
  errorTimer = setTimeout(() => { el.textContent = ''; }, 6000);
}
function d20(bonus) {
  const dice = mode === 1 ? '2d20kh1' : mode === 2 ? '2d20kl1' : '1d20';
  return dice + (bonus ? sign(bonus) : '');
}
function roll(formula, label) { send({op:'roll', formula, label, taleSpire}); }
function check(bonus, label) {
  roll(d20(bonus), label + (mode === 1 ? ' (advantage)' : mode === 2 ? ' (disadvantage)' : ''));
}
function damageFormula(text) { const m = /^\s*([0-9]*d[0-9]+(\s*[+-]\s*[0-9]*d?[0-9]+)*)/.exec(text || ''); return m ? m[1].replace(/\s+/g, '') : ''; }

function busy() {
  const a = document.activeElement;
  return a && (a.tagName === 'INPUT' || a.tagName === 'TEXTAREA' || a.tagName === 'SELECT');
}
// One request brings the party, the roll feed and the Player View. `wait` says how long to wait
// before asking again (0: the server holds the request until something changes).
let liveVersion = '', appOnline = true;
function take(p) {
  const online = p.appOnline !== false;
  if (online !== appOnline) { appOnline = online; renderFeed(); }
  if (p.v === liveVersion) return;
  liveVersion = p.v;
  party = p.party; view = p.view; pending = true;
  if (shown === null && personal && party.length && party[0].own) shown = party[0].sheet.character.name;
  const f = JSON.stringify(p.feed);
  if (f !== lastFeed) { lastFeed = f; feed = p.feed; renderFeed(); }
}
async function fetchLive(since) {
  const r = await fetch('live.json' + (since ? '?v=' + encodeURIComponent(since) : ''), {cache:'no-store'});
  if (r.status === 404) {
    document.getElementById('app').innerHTML = '<h1>Link not valid</h1><p class="muted">This link no longer works. Ask your DM for a new one.</p>';
    return null;
  }
  if (!r.ok) throw new Error();
  return r.json();
}
async function poll() {
  let wait = 3000;
  try {
    const p = await fetchLive(liveVersion);
    if (!p) return;
    take(p);
    wait = p.wait;
  } catch (e) {
    document.getElementById('rolls').innerHTML = '<span class="muted">Can\'t reach the DM\'s sheets right now. Retrying...</span>';
  }
  setTimeout(poll, document.hidden ? Math.max(wait, 20000) : wait);
}
// Right after an action: one more look without waiting.
async function load() { try { const p = await fetchLive(''); if (p) take(p); } catch (e) {} }
setInterval(() => { if (pending && !busy()) { pending = false; render(); } }, 300);
poll();

function pips(n, used, action) {
  let h = '';
  for (let i = 0; i < n; i++) h += '<button class="pip' + (i < used ? '' : ' on') + '" onclick=\'send(' +
    esc(JSON.stringify(Object.assign({}, action, {used: i < used ? i : i + 1}))) + ')\' title="' + (i < used ? 'used' : 'available') + '"></button> ';
  return h;
}

function header(c, d) {
  let h = '<h1>' + esc(c.name) + '</h1><div class="muted">' + esc([d.classLine, c.species, c.background].filter(x => x).join(' · ')) + '</div>';
  const pct = c.maxHp > 0 ? Math.max(0, Math.min(100, c.hp * 100 / c.maxHp)) : 0;
  h += '<div class="card"><div class="row"><div class="grow"><span class="muted small">HIT POINTS</span><br><span style="font-size:1.6em;font-family:Georgia,serif">' +
       c.hp + ' / ' + c.maxHp + '</span>' + (c.tempHp ? ' <span class="muted">+' + c.tempHp + ' temp</span>' : '') + '</div>' +
       '<span class="row edit"><input id="amount" type="number" min="0" value="1" inputmode="numeric">' +
       '<button class="bad" onclick="hp(\'damage\')">Damage</button><button class="ok" onclick="hp(\'heal\')">Heal</button>' +
       '<button onclick="hp(\'temp\')">Temp</button></span></div>' +
       '<div class="hpbar"><div style="width:' + pct + '%"></div></div>';
  if (c.hp <= 0) {
    h += '<h2>Death saves</h2><div class="row">' + deathRow('Successes', 'successes', c.deathSaveSuccesses) + deathRow('Failures', 'failures', c.deathSaveFailures) +
         '<button class="edit" onclick="roll(\'1d20\', \'Death save\')">Roll death save</button></div>';
  }
  h += '<div class="row" style="margin-top:6px">' + (own ? '<label><input type="checkbox" ' + (c.inspiration ? 'checked' : '') +
       ' onchange="send({op:\'inspiration\', value:this.checked})"> Inspiration</label>' : c.inspiration ? '<span class="chip">Inspiration</span>' : '');
  for (const cond of c.conditions) h += '<span class="chip">' + esc(cond) + '<button class="edit" onclick=\'send({op:"condition", name:' + esc(JSON.stringify(cond)) + ', add:false})\'>×</button></span>';
  h += '<select class="edit" onchange="if (this.value) send({op:\'condition\', name:this.value, add:true}); this.value=\'\'"><option value="">+ Condition</option>' +
       CONDITIONS.filter(x => !c.conditions.includes(x)).map(x => '<option>' + x + '</option>').join('') + '</select></div></div>';
  return h;
}
function deathRow(label, kind, n) {
  let h = '<span class="muted">' + label + '</span> ';
  for (let i = 0; i < 3; i++) h += '<button class="pip' + (i < n ? ' on' : '') + '" onclick="send({op:\'deathSaves\', kind:\'' + kind + '\', value:' + (i < n ? i : i + 1) + '})"></button> ';
  return h;
}
function hp(op) {
  const n = parseInt(document.getElementById('amount').value, 10);
  if (n >= 0) send(op === 'temp' ? {op, value:n} : {op, amount:n});
}

function numbers(c, d) {
  let h = '<div class="tiles">' +
    '<div class="tile static"><div class="k">AC</div><div class="v">' + c.armorClass + '</div></div>' +
    '<div class="tile" onclick="check(' + d.initiative + ', \'Initiative\')"><div class="k">Initiative</div><div class="v">' + sign(d.initiative) + '</div></div>' +
    '<div class="tile static"><div class="k">Speed</div><div class="v">' + c.speed + '</div><div class="s">ft.</div></div>' +
    '<div class="tile static"><div class="k">Proficiency</div><div class="v">' + sign(d.proficiency) + '</div></div>' +
    '<div class="tile static"><div class="k">Passive Perc.</div><div class="v">' + d.passivePerception + '</div></div></div>';
  h += '<div class="row edit" style="margin-top:10px"><span class="muted small">d20 rolls:</span><span class="seg">' +
       ['Normal','Advantage','Disadvantage'].map((m, i) => '<button class="' + (mode === i ? 'on' : '') + '" onclick="mode=' + i + ';render()">' + m + '</button>').join('') +
       '</span><label class="small"><input type="checkbox" ' + (taleSpire ? 'checked' : '') + ' onchange="setTaleSpire(this.checked)"> ' + (inSymbiote ? 'Roll in the dice tray' : 'Roll in TaleSpire') + '</label></div>';
  h += '<h2>Abilities</h2><div class="tiles">';
  for (let i = 0; i < 6; i++)
    h += '<div class="tile" onclick="check(' + d.modifiers[i] + ', \'' + ABIL[i] + ' check\')"><div class="k">' + ABIL[i] + '</div><div class="v">' +
         sign(d.modifiers[i]) + '</div><div class="s">' + c.abilities[i] + '</div></div>';
  h += '</div><div class="tiles" style="margin-top:6px">';
  for (let i = 0; i < 6; i++)
    h += '<button onclick="check(' + d.saves[i] + ', \'' + ABIL[i] + ' save\')" style="' + (c.saveProficient[i] ? 'font-weight:600' : 'color:var(--muted)') + '">' +
         (c.saveProficient[i] ? '● ' : '') + 'Save ' + sign(d.saves[i]) + '</button>';
  h += '</div><h2>Skills</h2><div class="skills">';
  for (const s of d.skills)
    h += '<button class="link skill' + (s.level ? ' p' : '') + '" onclick=\'check(' + s.bonus + ', ' + esc(JSON.stringify(s.name)) + ')\'><span>' +
         (s.level === 2 ? '★ ' : s.level === 1 ? '● ' : '') + esc(s.name) + '</span><span>' + sign(s.bonus) + '</span></button>';
  return h + '</div>';
}
function setTaleSpire(on) { taleSpire = on; try { localStorage.setItem(inSymbiote ? 'taleSpireTray' : 'taleSpire', on ? '1' : '0'); } catch (e) {} }

function actions(c) {
  let h = '';
  if (c.attacks.length) {
    h += '<table><tr><th>Attack</th><th>Hit / DC</th><th>Damage</th><th>Range</th></tr>';
    for (const a of c.attacks) {
      const hit = /^[+-]\d+$/.test((a.toHit || '').trim()) ? parseInt(a.toHit, 10) : null;
      const dmg = damageFormula(a.damage);
      h += '<tr><td>' + esc(a.name) + (a.notes ? '<div class="muted small">' + esc(a.notes) + '</div>' : '') + '</td><td>' +
           (hit !== null ? '<button onclick=\'check(' + hit + ', ' + esc(JSON.stringify(a.name + ' attack')) + ')\'>' + esc(a.toHit) + '</button>' : esc(a.toHit)) + '</td><td>' +
           (dmg ? '<button onclick=\'roll(' + esc(JSON.stringify(dmg)) + ', ' + esc(JSON.stringify(a.name + ' damage')) + ')\'>' + esc(a.damage) + '</button>' : esc(a.damage)) +
           '</td><td class="muted">' + esc(a.range) + '</td></tr>';
    }
    h += '</table>';
  } else h += '<p class="muted">No attacks.</p>';
  if (c.resources.length) {
    h += '<h2>Limited-use features</h2>';
    c.resources.forEach((r, i) => {
      h += '<div class="row card"><span class="grow">' + esc(r.name) + ' <span class="muted small">' + (r.shortRest ? 'short rest' : 'long rest') + '</span></span>' +
           pips(r.max, r.used, {op:'resource', index:i}) + '</div>';
    });
  }
  h += '<h2>Hit dice</h2>';
  c.classes.forEach((k, i) => {
    const left = k.level - k.hitDiceUsed;
    h += '<div class="row card"><span class="grow">' + esc(k.name) + ': ' + left + ' of ' + k.level + ' d' + k.hitDie + '</span>' +
         '<button class="edit" ' + (left > 0 ? '' : 'disabled') + ' onclick="spendHitDie(' + i + ')">Spend one</button></div>';
  });
  h += '<h2 class="edit">Rest</h2><div class="row edit"><button onclick="if (confirm(\'Take a short rest?\')) send({op:\'rest\', kind:\'short\'})">Short rest</button>' +
       '<button onclick="if (confirm(\'Take a long rest?\')) send({op:\'rest\', kind:\'long\'})">Long rest</button></div>';
  return h;
}
function spendHitDie(i) {
  const k = sheet.character.classes[i];
  send({op:'hitDice', index:i, used:k.hitDiceUsed + 1});
  roll('1d' + k.hitDie + (sheet.derived.modifiers[2] ? sign(sheet.derived.modifiers[2]) : ''), 'Hit die');
}

function spells(c, d) {
  let h = '';
  if (c.spellcastingAbility) h += '<p>Spell attack ' + sign(d.spellAttack) + ' · Save DC ' + d.spellDc + '</p>';
  for (let i = 0; i < 9; i++)
    if (c.slotsMax[i] > 0) h += '<div class="row">Level ' + (i + 1) + ' ' + pips(c.slotsMax[i], c.slotsUsed[i], {op:'slot', level:i + 1}) + '</div>';
  if (c.pactSlots > 0) h += '<div class="row">Pact (level ' + c.pactLevel + ') ' + pips(c.pactSlots, c.pactUsed, {op:'pact'}) + '</div>';
  const sorted = c.spells.map((s, i) => [s, i]).sort((a, b) => a[0].level - b[0].level);
  let level = -1;
  for (const [s, i] of sorted) {
    if (s.level !== level) { level = s.level; h += '<h2>' + (level === 0 ? 'Cantrips' : 'Level ' + level) + '</h2>'; }
    const text = sheet.spellText[s.name];
    let cast = '';
    if (s.level === 0) cast = '<button onclick="send({op:\'cast\', index:' + i + ', level:0})">Cast</button>';
    else {
      cast = '<select onchange="if (this.value) send({op:\'cast\', index:' + i + ', level:+this.value}); this.value=\'\'"><option value="">Cast</option>';
      for (let l = s.level; l <= 9; l++) {
        const left = (c.slotsMax[l - 1] - c.slotsUsed[l - 1]) + (c.pactLevel === l ? c.pactSlots - c.pactUsed : 0);
        if (c.slotsMax[l - 1] > 0 || c.pactLevel === l) cast += '<option value="' + l + '"' + (left > 0 ? '' : ' disabled') + '>Level ' + l + ' (' + left + ' left)</option>';
      }
      cast += '</select>';
    }
    if (!own) cast = '';
    const id = 'spell:' + s.name;
    h += '<details ' + (open.has(id) ? 'open' : '') + ' ontoggle=\'toggle(this, ' + esc(JSON.stringify(id)) + ')\'><summary><span class="row" style="display:inline-flex;width:calc(100% - 1.5em)"><span class="grow">' +
         (s.level > 0 ? (s.prepared || s.alwaysPrepared ? '● ' : '○ ') : '') + esc(s.name) + ' <span class="muted small">' + esc(s.source) + '</span></span>' + cast + '</span></summary>' +
         (text ? '<div class="pre small">' + esc(text) + '</div>' : '<p class="muted small">No details available.</p>') + '</details>';
  }
  if (!c.spells.length) h += '<p class="muted">No spells.</p>';
  return h;
}
function toggle(el, id) { if (el.open) open.add(id); else open.delete(id); }

function inventory(c) {
  const names = ['CP','SP','EP','GP','PP'];
  let h = '<div class="row">';
  names.forEach((n, i) => h += '<label>' + n + ' <input type="number" min="0" value="' + c.coins[i] + '" onchange="send({op:\'coins\', index:' + i + ', value:+this.value})"></label>');
  let weight = 0;
  for (const it of c.items) weight += it.weight * it.quantity;
  h += '</div><p class="muted small">Carrying ' + weight.toFixed(1) + ' lb (capacity ' + c.abilities[0] * 15 + ' lb)</p><table><tr><th>Item</th><th>Qty</th><th>Equipped</th><th></th></tr>';
  c.items.forEach((it, i) => {
    h += '<tr><td>' + esc(it.name) + (it.attuned ? ' <span class="muted small">(attuned)</span>' : '') + '</td><td style="white-space:nowrap">' +
         '<button onclick="send({op:\'item\', index:' + i + ', quantity:' + Math.max(0, it.quantity - 1) + '})">−</button> ' + it.quantity +
         ' <button onclick="send({op:\'item\', index:' + i + ', quantity:' + (it.quantity + 1) + '})">+</button></td>' +
         '<td><input type="checkbox" ' + (it.equipped ? 'checked' : '') + ' onchange="send({op:\'item\', index:' + i + ', equipped:this.checked})"></td>' +
         '<td><button class="link muted" title="Remove" onclick=\'if (confirm("Remove " + ' + esc(JSON.stringify(it.name)) + ' + "?")) send({op:"removeItem", index:' + i + '})\'>×</button></td></tr>';
  });
  h += '</table><div class="row" style="margin-top:8px"><input id="newItem" class="grow" placeholder="Add an item"><button onclick="addItem()">Add</button></div>';
  return h;
}
function addItem() {
  const el = document.getElementById('newItem');
  const name = el.value.trim();
  if (name) { send({op:'addItem', name}); el.value = ''; el.blur(); }
}

const DICE = [4, 6, 8, 10, 12, 20, 100];
let tray = {}, trayMod = 0;
function trayFormula() {
  let f = DICE.filter(d => tray[d]).map(d => tray[d] + 'd' + d).join('+');
  if (trayMod) f += f ? sign(trayMod) : String(trayMod);
  return f;
}
function addDie(d) { tray[d] = (tray[d] || 0) + 1; render(); }
function dice(c) {
  let h = '<p class="muted small">Tap dice to build a roll, or type a formula (2d6+3, 4d6kh3, 2d20kl1).</p><div class="row">' +
    DICE.map(d => '<button class="die" onclick="addDie(' + d + ')">d' + d + (tray[d] ? ' <b>×' + tray[d] + '</b>' : '') + '</button>').join('') + '</div>';
  h += '<div class="row" style="margin-top:8px"><span class="muted">Modifier</span><button onclick="trayMod--;render()">−</button><span>' + sign(trayMod) +
       '</span><button onclick="trayMod++;render()">+</button><button onclick="tray={};trayMod=0;render()">Clear</button></div>';
  h += '<div class="row" style="margin-top:8px"><input id="formula" class="grow" placeholder="Formula" value="' + esc(trayFormula()) +
       '" onkeydown="if (event.key === \'Enter\') rollFormula()"><button class="primary" onclick="rollFormula()">Roll</button>' +
       '<button onclick="saveRoll()" title="Keep this roll on your sheet">Save</button></div><div id="error" class="small"></div>';
  h += '<h2>Saved rolls</h2>';
  if (!c.customRolls.length) h += '<p class="muted small">Build or type a roll and press Save to keep it here.</p>';
  c.customRolls.forEach((r, i) => {
    h += '<div class="row card"><span class="grow">' + esc(r.name) + ' <span class="muted small">' + esc(r.formula) + '</span></span>' +
         '<button class="primary" onclick=\'roll(' + esc(JSON.stringify(r.formula)) + ', ' + esc(JSON.stringify(r.name)) + ')\'>Roll</button>' +
         '<button class="link muted" title="Remove" onclick=\'if (confirm("Remove " + ' + esc(JSON.stringify(r.name)) + ' + "?")) send({op:"removeRoll", index:' + i + '})\'>×</button></div>';
  });
  h += '<h2>Your latest rolls</h2>';
  h += sheet.rolls.length ? sheet.rolls.map(x => '<div class="small">' + esc(x) + '</div>').join('') : '<p class="muted small">None yet.</p>';
  return h;
}
function rollFormula() {
  const f = document.getElementById('formula').value.trim();
  if (!f) return;
  roll(f, f);
  tray = {}; trayMod = 0;
  document.getElementById('formula').blur();
}
function saveRoll() {
  const f = document.getElementById('formula').value.trim();
  if (!f) { showError('Build or type a roll first.'); return; }
  const name = prompt('Name this roll', f);
  if (name !== null) send({op:'addRoll', name:name.trim() || f, formula:f});
}

function features(c) {
  let h = '';
  const lists = [['Armor', c.armorProficiencies], ['Weapons', c.weaponProficiencies], ['Tools', c.toolProficiencies], ['Languages', c.languages], ['Senses', c.senses]];
  for (const [label, list] of lists) if (list && list.length) h += '<div><span class="muted">' + label + ':</span> ' + esc(list.join(', ')) + '</div>';
  h += '<h2>Features and traits</h2>';
  c.features.forEach((f, i) => {
    const id = 'feature:' + i;
    h += '<details ' + (open.has(id) ? 'open' : '') + ' ontoggle="toggle(this, \'' + id + '\')"><summary>' + esc(f.name) + ' <span class="muted small">' + esc(f.source) + '</span></summary><div class="pre small">' + esc(f.text) + '</div></details>';
  });
  return h;
}

let notesTimer = 0;
function notes(c) {
  return '<p class="muted small">Your notes (saved as you type).</p><textarea id="notes" oninput="clearTimeout(notesTimer); notesTimer = setTimeout(saveNotes, 1000)" onblur="saveNotes()">' + esc(c.notes) + '</textarea>';
}
function saveNotes() {
  clearTimeout(notesTimer);
  const el = document.getElementById('notes');
  if (el && el.value !== sheet.character.notes) { sheet.character.notes = el.value; send({op:'notes', text:el.value}); }
}

function table() {
  if (!view) return '<p class="muted">Nothing shared right now.</p>';
  let h = '';
  if (view.handout && view.handout.text) h += '<h2>' + esc(view.handout.title) + '</h2><div class="pre card">' + esc(view.handout.text) + '</div>';
  else if (view.handout) h += '<h2>' + esc(view.handout.title) + '</h2>' + (view.handout.url ? '<img class="handout" src="' + esc(view.handout.url) + '" alt="">' : '<p class="muted">An image handout: see it at the table.</p>');
  else if (view.journey && !view.journey.url) h += '<h2>' + esc(view.journey.title) + '</h2><p class="muted">The journey map: see it at the table.</p>';
  else if (view.journey) {
    const j = view.journey, pts = j.path.map(p => p[0] + ',' + p[1]).join(' ');
    h += '<h2>' + esc(j.title) + '</h2><div class="jmap"><img class="handout" src="' + esc(j.url) + '" alt=""><svg viewBox="0 0 1 1" preserveAspectRatio="none">' +
         '<polyline points="' + pts + '" fill="none" stroke="#000" stroke-width="7" vector-effect="non-scaling-stroke"/>' +
         '<polyline points="' + pts + '" fill="none" stroke="#6cbf6a" stroke-width="4" vector-effect="non-scaling-stroke"/></svg>' +
         '<div class="party" style="left:' + (j.party[0] * 100) + '%;top:' + (j.party[1] * 100) + '%"></div></div>';
  }
  if (view.combat) {
    h += '<h2>Initiative · round ' + view.round + '</h2><div class="big">' + esc(view.current) + '\'s turn</div>' +
         (view.upNext ? '<div class="muted small">Up next: ' + esc(view.upNext) + '</div>' : '') + '<div class="order">';
    for (const e of view.entries)
      h += '<div class="card row' + (e.current ? ' current' : '') + '" style="' + (e.down ? 'opacity:.55' : '') + '"><span class="grow">' + esc(e.name) + '</span>' +
           (e.health ? '<span class="muted">' + esc(e.health) + '</span>' : '') + e.conditions.map(x => '<span class="chip">' + esc(x) + '</span>').join('') + '</div>';
    h += '</div>';
  }
  if (!h) h = '<p class="muted">No combat or handout right now.</p>';
  return h + '<h2>Party rolls</h2><div id="feedList">' + feedList() + '</div>';
}

function topTabs() {
  const table = view && (view.combat || view.handout || view.journey);
  return '<div class="shown"><button class="' + (!shown ? 'on' : '') + '" onclick="setTop(\'\')">Table' + (table ? ' •' : '') + '</button>' +
    party.map(m => m.sheet.character.name).map(n => '<button class="' + (shown === n ? 'on' : '') + '" onclick=\'setTop(' + esc(JSON.stringify(n)) + ')\'>' + esc(n) + '</button>').join('') + '</div>';
}
function render() {
  const m = party.find(x => x.sheet.character.name === shown);
  if (!m) { if (shown && party.length) shown = ''; sheet = null; own = false; }
  else { sheet = m.sheet; own = m.own; }
  let h = topTabs();
  if (!sheet) {
    document.title = 'Table';
    document.getElementById('app').innerHTML = h + '<div class="card">' + table() + '</div>';
    renderFeed();
    return;
  }
  const c = sheet.character, d = sheet.derived;
  document.title = c.name;
  const tabs = own ? [['actions','Actions'], ['dice','Dice'], ['spells','Spells'], ['inventory','Inventory'], ['features','Features'], ['notes','Notes']]
                   : [['actions','Actions'], ['spells','Spells'], ['features','Features']];
  const t = tabs.some(x => x[0] === tab) ? tab : 'actions';
  h += '<div class="' + (own ? '' : 'ro') + '">' + header(c, d) + numbers(c, d) + '<div class="tabs">' +
    tabs.map(([id, label]) => '<button class="' + (t === id ? 'on' : '') + '" onclick="setTab(\'' + id + '\')">' + label + '</button>').join('') + '</div><div class="card">';
  h += t === 'actions' ? actions(c) : t === 'dice' ? dice(c) : t === 'spells' ? spells(c, d) : t === 'inventory' ? inventory(c) :
       t === 'features' ? features(c) : notes(c);
  document.getElementById('app').innerHTML = h + '</div></div>';
  renderFeed();
}
function setTop(name) { shown = name; try { localStorage.setItem('shown', name); } catch (e) {} render(); window.scrollTo(0, 0); }
function feedLine(x) { return (x.who ? x.who + ': ' : '') + x.text; }
// The footer: the party's latest rolls (yours included), newest first.
function renderFeed() {
  let r = '';
  if (feed.length) r = '<div class="last">' + esc(feedLine(feed[0])) + ' <span class="muted small">' + esc(feed[0].time) + '</span></div>' +
    feed.slice(1, 3).map(x => '<div class="muted small">' + esc(feedLine(x)) + '</div>').join('');
  else r = '<span class="muted small">' + (party.some(m => m.own) ? 'Tap a score, save, skill or attack on your sheet to roll. The whole party sees the rolls.' : 'The party\'s rolls show here.') + '</span>';
  if (!appOnline) r = '<div class="small" style="color:var(--warn)">The DM\'s app is closed: your changes are saved and reach the DM when it opens.</div>' + r;
  document.getElementById('rolls').innerHTML = r;
  const list = document.getElementById('feedList');
  if (list) list.innerHTML = feedList();
}
function feedList() {
  if (!feed.length) return '<p class="muted small">No rolls yet.</p>';
  return feed.map(x => '<div class="row small"><span class="muted">' + esc(x.time) + '</span><span class="grow">' + esc(feedLine(x)) + '</span></div>').join('');
}
function setTab(id) { tab = id; try { localStorage.setItem('tab', id); } catch (e) {} render(); }
</script></body></html>
)page";

template <typename T>
bool readNumber(const json& j, const char* key, T& out) {
    if (!j.contains(key) || !j[key].is_number()) return false;
    out = j[key].get<T>();
    return true;
}

std::string text(const json& j, const char* key, std::size_t maxLength) {
    if (!j.contains(key) || !j[key].is_string()) return "";
    std::string s = j[key].get<std::string>();
    if (s.size() > maxLength) s.resize(maxLength);
    return s;
}

PlayerActionResult unchanged() {
    PlayerActionResult r;
    r.valid = true;
    return r;
}

bool validIndex(const json& j, std::size_t size, std::size_t& out) {
    int i = -1;
    if (!readNumber(j, "index", i) || i < 0 || static_cast<std::size_t>(i) >= size) return false;
    out = static_cast<std::size_t>(i);
    return true;
}

} // namespace

const char* playerPageHtml() { return kPage; }

std::string newPlayerToken() {
    static const char* alphabet = "abcdefghjkmnpqrstuvwxyz23456789";
    std::random_device rd;
    std::uniform_int_distribution<int> pick(0, 30);
    std::string token;
    for (int i = 0; i < 16; ++i) token.push_back(alphabet[pick(rd)]);
    return token;
}

std::string playerSheetJson(const Character& c, const std::map<std::string, std::string>& spellText,
                            const std::vector<std::string>& rolls, bool owner) {
    // The page's own shape (arrays by ability / level / coin), independent of the file format.
    json character{{"name", c.name},
                   {"player", c.player},
                   {"species", c.species},
                   {"background", c.background},
                   {"abilities", c.abilities},
                   {"saveProficient", c.saveProficient},
                   {"armorClass", c.armorClass},
                   {"maxHp", c.maxHp},
                   {"hp", c.hp},
                   {"tempHp", c.tempHp},
                   {"speed", c.speed},
                   {"deathSaveSuccesses", c.deathSaveSuccesses},
                   {"deathSaveFailures", c.deathSaveFailures},
                   {"conditions", c.conditions},
                   {"inspiration", c.inspiration},
                   {"slotsMax", c.slotsMax},
                   {"slotsUsed", c.slotsUsed},
                   {"pactSlots", c.pactSlots},
                   {"pactLevel", c.pactLevel},
                   {"pactUsed", c.pactUsed},
                   {"spellcastingAbility", c.spellcastingAbility},
                   {"coins", c.coins},
                   {"notes", c.notes},
                   {"armorProficiencies", c.armorProficiencies},
                   {"weaponProficiencies", c.weaponProficiencies},
                   {"toolProficiencies", c.toolProficiencies},
                   {"languages", c.languages},
                   {"senses", c.senses}};
    character["classes"] = json::array();
    for (const auto& k : c.classes)
        character["classes"].push_back({{"name", k.name},
                                        {"subclass", k.subclass},
                                        {"level", k.level},
                                        {"hitDie", k.hitDie},
                                        {"hitDiceUsed", k.hitDiceUsed}});
    character["resources"] = json::array();
    for (const auto& r : c.resources)
        character["resources"].push_back(
            {{"name", r.name}, {"max", r.max}, {"used", r.used}, {"shortRest", r.shortRest}});
    character["attacks"] = json::array();
    for (const auto& a : c.attacks)
        character["attacks"].push_back(
            {{"name", a.name}, {"toHit", a.toHit}, {"damage", a.damage}, {"range", a.range}, {"notes", a.notes}});
    character["customRolls"] = json::array();
    for (const auto& r : c.customRolls) character["customRolls"].push_back({{"name", r.name}, {"formula", r.formula}});
    character["spells"] = json::array();
    for (const auto& sp : c.spells)
        character["spells"].push_back({{"name", sp.name},
                                       {"level", sp.level},
                                       {"prepared", sp.prepared},
                                       {"alwaysPrepared", sp.alwaysPrepared},
                                       {"source", sp.source}});
    character["items"] = json::array();
    for (const auto& it : c.items)
        character["items"].push_back({{"name", it.name},
                                      {"quantity", it.quantity},
                                      {"weight", it.weight},
                                      {"equipped", it.equipped},
                                      {"attuned", it.attuned}});
    character["features"] = json::array();
    for (const auto& f : c.features)
        character["features"].push_back({{"name", f.name}, {"source", f.source}, {"text", f.text}});
    json derived;
    derived["level"] = c.level();
    derived["classLine"] = c.classLine();
    derived["proficiency"] = c.proficiencyBonus();
    derived["initiative"] = c.initiative();
    derived["passivePerception"] = c.passivePerception();
    derived["spellAttack"] = c.spellAttackBonus();
    derived["spellDc"] = c.spellSaveDc();
    derived["modifiers"] = json::array();
    derived["saves"] = json::array();
    for (int i = 0; i < 6; ++i) {
        derived["modifiers"].push_back(c.modifier(static_cast<Ability>(i)));
        derived["saves"].push_back(c.saveBonus(static_cast<Ability>(i)));
    }
    derived["skills"] = json::array();
    for (const auto& s : characterSkills())
        derived["skills"].push_back(
            {{"name", s.name}, {"level", c.skillLevel(s.name)}, {"bonus", c.skillBonus(s.name)}});
    json spells = json::object();
    for (const auto& s : c.spells)
        if (const auto it = spellText.find(s.name); it != spellText.end()) spells[s.name] = it->second;
    if (!owner) {
        character["notes"] = "";
        character["items"] = json::array();
        character["coins"] = json::array({0, 0, 0, 0, 0});
        character["customRolls"] = json::array();
    }
    return json{{"character", character},
                {"derived", derived},
                {"spellText", spells},
                {"rolls", owner ? rolls : std::vector<std::string>()}}
        .dump();
}

std::string rollFeedJson(const std::vector<FeedRoll>& rolls) {
    json out = json::array();
    for (const auto& r : rolls) out.push_back({{"time", r.time}, {"who", r.who}, {"text", r.text}});
    return out.dump();
}

PlayerActionResult applyPlayerAction(Character& c, const std::string& body) {
    PlayerActionResult r;
    json j;
    try {
        j = json::parse(body);
    } catch (const json::exception&) {
        return r;
    }
    if (!j.is_object()) return r;
    const std::string op = text(j, "op", 32);
    r.valid = true;
    r.changed = true;
    int n = 0;
    std::size_t i = 0;
    if (op == "damage" && readNumber(j, "amount", n) && n >= 0) {
        n = std::min(n, 9999);
        const int absorbed = std::min(c.tempHp, n);
        c.tempHp -= absorbed;
        c.hp = std::max(0, c.hp - (n - absorbed));
        r.summary =
            "took " + std::to_string(n) + " damage (" + std::to_string(c.hp) + "/" + std::to_string(c.maxHp) + " HP)";
    } else if (op == "heal" && readNumber(j, "amount", n) && n >= 0) {
        if (c.hp == 0 && n > 0) c.deathSaveSuccesses = c.deathSaveFailures = 0;
        c.hp = std::min(c.maxHp, c.hp + std::min(n, 9999));
        r.summary =
            "healed " + std::to_string(n) + " (" + std::to_string(c.hp) + "/" + std::to_string(c.maxHp) + " HP)";
    } else if (op == "temp" && readNumber(j, "value", n) && n >= 0) {
        c.tempHp = std::min(n, 9999);
        r.summary = "has " + std::to_string(c.tempHp) + " temporary HP";
    } else if (op == "inspiration" && j.contains("value") && j["value"].is_boolean()) {
        c.inspiration = j["value"].get<bool>();
        r.summary = c.inspiration ? "has inspiration" : "used inspiration";
    } else if (op == "deathSaves" && readNumber(j, "value", n)) {
        const std::string kind = text(j, "kind", 16);
        n = std::clamp(n, 0, 3);
        if (kind == "successes")
            c.deathSaveSuccesses = n;
        else if (kind == "failures")
            c.deathSaveFailures = n;
        else
            return PlayerActionResult{};
        r.summary = "death saves: " + std::to_string(c.deathSaveSuccesses) + " successes, " +
                    std::to_string(c.deathSaveFailures) + " failures";
    } else if (op == "condition" && j.contains("add") && j["add"].is_boolean()) {
        const std::string name = text(j, "name", 40);
        if (name.empty()) return PlayerActionResult{};
        const auto it = std::find(c.conditions.begin(), c.conditions.end(), name);
        if (j["add"].get<bool>()) {
            if (it != c.conditions.end()) return unchanged();
            c.conditions.push_back(name);
            r.summary = "is " + name;
        } else {
            if (it == c.conditions.end()) return unchanged();
            c.conditions.erase(it);
            r.summary = "is no longer " + name;
        }
    } else if (op == "slot" && readNumber(j, "level", n) && n >= 1 && n <= 9) {
        const auto lv = static_cast<std::size_t>(n - 1);
        int used = 0;
        if (!readNumber(j, "used", used)) return PlayerActionResult{};
        c.slotsUsed[lv] = std::clamp(used, 0, c.slotsMax[lv]);
    } else if (op == "pact" && readNumber(j, "used", n)) {
        c.pactUsed = std::clamp(n, 0, c.pactSlots);
    } else if (op == "resource" && validIndex(j, c.resources.size(), i) && readNumber(j, "used", n)) {
        c.resources[i].used = std::clamp(n, 0, c.resources[i].max);
    } else if (op == "hitDice" && validIndex(j, c.classes.size(), i) && readNumber(j, "used", n)) {
        c.classes[i].hitDiceUsed = std::clamp(n, 0, c.classes[i].level);
    } else if (op == "coins" && validIndex(j, c.coins.size(), i) && readNumber(j, "value", n)) {
        c.coins[i] = std::clamp(n, 0, 99999999);
    } else if (op == "notes" && j.contains("text") && j["text"].is_string()) {
        c.notes = text(j, "text", 200000);
    } else if (op == "item" && validIndex(j, c.items.size(), i)) {
        auto& item = c.items[i];
        if (readNumber(j, "quantity", n)) item.quantity = std::clamp(n, 0, 99999);
        if (j.contains("equipped") && j["equipped"].is_boolean()) item.equipped = j["equipped"].get<bool>();
        if (j.contains("attuned") && j["attuned"].is_boolean()) item.attuned = j["attuned"].get<bool>();
    } else if (op == "addItem") {
        CharacterItem item;
        item.name = text(j, "name", 120);
        if (item.name.empty() || c.items.size() >= 1000) return PlayerActionResult{};
        c.items.push_back(item);
        r.summary = "added " + item.name + " to their inventory";
    } else if (op == "removeItem" && validIndex(j, c.items.size(), i)) {
        r.summary = "removed " + c.items[i].name + " from their inventory";
        c.items.erase(c.items.begin() + static_cast<std::ptrdiff_t>(i));
    } else if (op == "addRoll") {
        CharacterRoll roll{text(j, "name", 60), text(j, "formula", 100)};
        if (roll.name.empty()) roll.name = roll.formula;
        if (roll.formula.empty() || !DiceExpression::parse(roll.formula) || c.customRolls.size() >= 100)
            return PlayerActionResult{};
        c.customRolls.push_back(roll);
        r.summary = "saved the roll " + roll.name + " (" + roll.formula + ")";
    } else if (op == "removeRoll" && validIndex(j, c.customRolls.size(), i)) {
        c.customRolls.erase(c.customRolls.begin() + static_cast<std::ptrdiff_t>(i));
    } else if (op == "rest") {
        const std::string kind = text(j, "kind", 16);
        if (kind == "short")
            shortRest(c);
        else if (kind == "long")
            longRest(c);
        else
            return PlayerActionResult{};
        r.summary = "took a " + kind + " rest";
    } else if (op == "roll") {
        r.changed = false;
        r.rollFormula = text(j, "formula", 100);
        r.rollLabel = text(j, "label", 80);
        r.rollInTaleSpire = j.value("taleSpire", false);
        if (r.rollFormula.empty()) return PlayerActionResult{};
    } else if (op == "cast" && validIndex(j, c.spells.size(), i) && readNumber(j, "level", n)) {
        const auto& spell = c.spells[i];
        r.castSpell = spell.name;
        r.castLevel = spell.level == 0 ? 0 : n;
        if (spell.level > 0 && (n < spell.level || n > 9 || !spendSpellSlot(c, n))) return PlayerActionResult{};
        r.changed = spell.level > 0;
    } else {
        return PlayerActionResult{};
    }
    return r;
}

namespace {

HttpResponse jsonResponse(const std::string& body) {
    HttpResponse r;
    r.status = 200;
    r.contentType = "application/json";
    r.body = body;
    return r;
}

// POST action from a player's own link.
HttpResponse playerAction(const std::string& request, const std::string& token, std::vector<PlayerAction>& actions) {
    std::string body = httpRequestBody(request);
    json reply{{"ok", true}};
    try {
        json j = json::parse(body);
        const std::string op = j.is_object() ? j.value("op", std::string()) : "";
        if (op == "roll" || op == "addRoll") {
            std::string error;
            if (!DiceExpression::parse(j.value("formula", std::string()), &error))
                return jsonResponse(json{{"ok", false}, {"error", "Can't roll that: " + error}}.dump());
        }
        if (op == "roll" && j.value("taleSpire", false)) {
            const std::string formula = j.value("formula", std::string());
            const std::string label = j.value("label", std::string());
            if (const auto roll = taleSpireRoll(label, formula)) {
                reply["talespire"] = roll->url; // a dice link for the browser...
                reply["dice"] = roll->dice;     // ...or what the player Symbiote puts in the tray
                reply["name"] = label;
                reply["note"] = roll->note;
            } else { // TaleSpire can't roll it: the app rolls it instead
                j["taleSpire"] = false;
                body = j.dump();
            }
        }
    } catch (const json::exception&) {
        HttpResponse r;
        r.status = 400;
        r.body = "Bad request";
        return r;
    }
    actions.push_back({token, body});
    return jsonResponse(reply.dump());
}

// {"v":"<version>","wait":1500,"party":[{"own":true,"sheet":{...}}, ...],"feed":[...],"view":{...}}, your
// own character first.
std::string liveJson(const PlayerSheetSite& site, const std::string& token) {
    std::string list = "[";
    const auto add = [&list](bool own, const std::string& sheet) {
        if (list.size() > 1) list += ',';
        list += std::string("{\"own\":") + (own ? "true" : "false") + ",\"sheet\":" + sheet + "}";
    };
    for (const auto& m : site.party)
        if (!token.empty() && m.token == token) add(true, m.ownerJson);
    for (const auto& m : site.party)
        if (token.empty() || m.token != token) add(false, m.publicJson);
    list += ']';
    const std::string rest = ",\"party\":" + list + ",\"feed\":" + site.feedJson + ",\"view\":" + site.viewJson + "}";
    const std::string version = std::to_string(std::hash<std::string>{}(rest));
    return "{\"v\":\"" + version + "\",\"wait\":1500,\"appOnline\":true" + rest;
}

} // namespace

HttpResponse handlePlayerSiteRequest(const std::string& request, const std::string& code, const PlayerSheetSite& site,
                                     std::vector<PlayerAction>& actions) {
    HttpResponse r;
    r.body = "Not found";
    std::istringstream in(request);
    std::string method, target;
    in >> method >> target;
    if (const auto q = target.find('?'); q != std::string::npos) target.resize(q);
    // Which page: a player's own link or the shared read-only one.
    std::string token, prefix;
    if (target.rfind("/c/", 0) == 0) {
        token =
            target.substr(3, target.find('/', 3) == std::string::npos ? std::string::npos : target.find('/', 3) - 3);
        const bool known = std::any_of(site.party.begin(), site.party.end(),
                                       [&token](const PartySheet& m) { return !m.token.empty() && m.token == token; });
        if (token.empty() || !known) return r;
        prefix = "/c/" + token;
    } else {
        if (code.empty()) return r;
        prefix = "/" + code;
        if (target != prefix && target.rfind(prefix + "/", 0) != 0) return r;
    }
    const std::string file = target.size() > prefix.size() ? target.substr(prefix.size() + 1) : "";
    if (method == "OPTIONS" && token.empty() && file == "state.json") {
        r.status = 204;
        r.body.clear();
        r.allowAnyOrigin = true;
        return r;
    }
    if (method == "POST" && !token.empty() && file == "action") return playerAction(request, token, actions);
    if (method != "GET") {
        r.status = 405;
        return r;
    }
    if (target == prefix) { // add the slash so relative URLs work
        r.status = 301;
        r.body = prefix + "/";
        return r;
    }
    if (file.empty() || file == "index.html") {
        r.status = 200;
        r.contentType = "text/html; charset=utf-8";
        r.body = kPage;
    } else if (file == "live.json") {
        r = jsonResponse(liveJson(site, token));
    } else if (file == "state.json" && token.empty()) {
        r = jsonResponse(site.viewJson);
        r.allowAnyOrigin = true;
    } else if (file == "handout" && !site.handoutPath.empty()) {
        if (auto data = readFile(site.handoutPath)) {
            r.status = 200;
            r.contentType = imageContentType(site.handoutPath);
            r.body = std::move(*data);
        }
    }
    return r;
}

} // namespace dnd
