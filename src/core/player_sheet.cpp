#include "core/player_sheet.h"

#include "core/campaign.h"
#include "core/character.h"
#include "core/dice_roller.h"
#include "core/effect_table.h"
#include "core/encounter.h"
#include "core/storage.h"
#include "core/talespire.h"
#include "core/text.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <ctime>
#include <filesystem>
#include <functional>
#include <map>
#include <random>
#include <regex>
#include <set>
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
        --ok:#6cbf6a; --warn:#e0a03c; --bad:#d9534f; --line:#3a3027; --frame:#5e4b30; --gold:#8a6d3b; --head:#0f0c0a;
        --onaccent:#1b140c; --bar:rgba(22,18,15,.96); color-scheme:dark; }
/* Light: parchment. It follows the device unless the player picks one (html.light / html.dark). */
@media (prefers-color-scheme: light) {
  html:not(.dark) { --bg:#efe4cc; --surface:#f7efdc; --raised:#e8dabd; --text:#2b2118; --muted:#6e604c; --accent:#8b2e1a;
        --ok:#2f7d32; --warn:#a4620f; --bad:#b3261e; --line:#cdbb98; --frame:#b39568; --gold:#9a7a45; --head:#f3e8d0;
        --onaccent:#fff8ec; --bar:rgba(239,228,204,.97); color-scheme:light; }
}
html.light { --bg:#efe4cc; --surface:#f7efdc; --raised:#e8dabd; --text:#2b2118; --muted:#6e604c; --accent:#8b2e1a;
        --ok:#2f7d32; --warn:#a4620f; --bad:#b3261e; --line:#cdbb98; --frame:#b39568; --gold:#9a7a45; --head:#f3e8d0;
        --onaccent:#fff8ec; --bar:rgba(239,228,204,.97); color-scheme:light; }
* { box-sizing:border-box; }
body { margin:0; background:var(--bg); color:var(--text); font:16px/1.4 system-ui, sans-serif; }
main { max-width:60em; margin:0 auto; padding:12px 16px 7em; }
h1 { font-family:Georgia, serif; color:var(--accent); margin:.1em 0 0; font-size:1.9em; }
h2 { font-size:.8em; letter-spacing:.08em; text-transform:uppercase; color:var(--muted); margin:1.2em 0 .4em; }
.muted { color:var(--muted); } .small { font-size:.85em; }
.card, .sheethead, .tile { --cut:8px; position:relative; isolation:isolate; padding:10px 12px; margin:8px 0; background:var(--frame);
  clip-path:polygon(var(--cut) 0, calc(100% - var(--cut)) 0, 100% var(--cut), 100% calc(100% - var(--cut)), calc(100% - var(--cut)) 100%, var(--cut) 100%, 0 calc(100% - var(--cut)), 0 var(--cut)); }
.card::before, .sheethead::before, .tile::before { content:''; position:absolute; inset:1px; z-index:-1; background:var(--surface);
  clip-path:polygon(calc(var(--cut) - .5px) 0, calc(100% - var(--cut) + .5px) 0, 100% calc(var(--cut) - .5px), 100% calc(100% - var(--cut) + .5px), calc(100% - var(--cut) + .5px) 100%, calc(var(--cut) - .5px) 100%, 0 calc(100% - var(--cut) + .5px), 0 calc(var(--cut) - .5px)); }
.sheethead { --frame:var(--gold); display:flex; gap:14px; align-items:center; flex-wrap:wrap; padding:12px 14px; }
.sheethead::before { background:var(--head); }
.portrait { width:3.4em; height:3.4em; border-radius:50%; border:2px solid var(--accent); background:var(--raised); color:var(--accent);
  display:flex; align-items:center; justify-content:center; font:1.3em Georgia, serif; flex:none; }
img.portrait { object-fit:cover; padding:0; margin:0; }
img.portrait.face { width:1.6em; height:1.6em; border-width:1px; vertical-align:middle; margin-right:4px; }
.sheethead h1 { margin:0; font-size:1.6em; }
.sheethead .tools { margin-left:auto; display:flex; gap:6px; flex-wrap:wrap; }
.row { display:flex; flex-wrap:wrap; gap:8px; align-items:center; }
.grow { flex:1 1 auto; }
button, select, input, textarea { font:inherit; color:var(--text); background:var(--raised); border:1px solid var(--line);
  border-radius:8px; padding:6px 10px; }
button { cursor:pointer; } button:active { transform:translateY(1px); } button:disabled { opacity:.45; cursor:default; }
button.primary { background:var(--accent); color:var(--onaccent); border-color:var(--accent); font-weight:600; }
button.bad { color:var(--bad); } button.ok { color:var(--ok); }
button.link { background:none; border:none; padding:2px 4px; color:var(--text); text-align:left; }
input[type=number] { width:5.5em; }
.tiles { display:grid; grid-template-columns:repeat(auto-fill, minmax(5.4em, 1fr)); gap:8px; }
.tile { --cut:6px; margin:0; padding:6px; text-align:center; cursor:pointer; }
.tile:not(.static):hover::before { background:var(--raised); }
.tile.shield { --frame:var(--gold); padding-bottom:18px; clip-path:polygon(0 0, 100% 0, 100% 58%, 50% 100%, 0 58%); }
.tile.shield::before { clip-path:polygon(0 0, 100% 0, 100% 58%, 50% 100%, 0 58%); }
.tile .k { font-size:.75em; color:var(--muted); text-transform:uppercase; }
.tile .v { font-family:Georgia, serif; font-size:1.6em; }
.tile .s { font-size:.8em; color:var(--accent); }
.tile.static { cursor:default; }
.hpbar { height:12px; border-radius:6px; background:var(--raised); overflow:hidden; margin:6px 0; }
.hpbar { display:flex; }
.hpbar div { height:100%; background:var(--ok); }
.hpbar div.temp { background:#5b9bd5; }
.dets { margin:4px 0 2px; } .dets .die { display:inline-block; min-width:1.6em; text-align:center; border:1px solid var(--line); border-radius:4px; margin:1px; padding:0 3px; }
.dets .die.drop { opacity:.5; text-decoration:line-through; } .dets .die.crit { border-color:var(--accent); color:var(--accent); } .dets .die.fail { border-color:var(--bad); color:var(--bad); }
.chip { display:inline-block; border:1px solid var(--warn); color:var(--warn); border-radius:999px; padding:1px 10px; margin:2px; }
.chip button { background:none; border:none; color:inherit; padding:0 0 0 6px; }
.optlist { max-height:260px; overflow-y:auto; border:1px solid var(--line); border-radius:8px; padding:4px; margin:6px 0 10px; }
.optlist .opt { display:block; width:100%; text-align:left; margin:2px 0; }
.opt.on { border-color:var(--accent); color:var(--accent); }
.pickbox { margin:10px 0; }
.pickbox .opt { margin:3px 4px 0 0; }
input.search { width:100%; }
.pip { width:1.6em; height:1.6em; padding:0; border-radius:50%; }
.pip.on { background:var(--accent); border-color:var(--accent); }
.skills { columns:2 13em; column-gap:16px; }
.skill { display:flex; justify-content:space-between; align-items:center; width:100%; padding:2px 6px; break-inside:avoid; }
.skill .mark { display:inline-block; width:1.1em; font-size:.75em; color:var(--accent); }
.skill .bonus { min-width:3.2em; padding:2px 8px; font-weight:600; color:var(--text); }
.skill.p { color:var(--text); font-weight:600; } .skill:not(.p) { color:var(--muted); }
.tabs { display:flex; gap:4px; flex-wrap:wrap; border-bottom:1px solid var(--line); margin-top:16px; }
.tabs button { border:none; border-radius:8px 8px 0 0; background:none; color:var(--muted); }
.tabs button.on { background:var(--surface); color:var(--accent); }
table { width:100%; border-collapse:collapse; }
table.mdt { margin:6px 0; } table.mdt th, table.mdt td { border-bottom:1px solid var(--line, #444); padding:3px 6px; text-align:left; vertical-align:top; }
td, th { text-align:left; padding:6px 4px; border-bottom:1px solid var(--line); vertical-align:middle; }
th { font-size:.8em; color:var(--muted); font-weight:normal; }
details { background:var(--surface); border-radius:8px; margin:6px 0; padding:6px 10px; }
summary { cursor:pointer; }
.pre { white-space:pre-wrap; }
textarea { width:100%; min-height:16em; }
#rolls { position:fixed; left:0; right:0; bottom:0; background:var(--bar); border-top:1px solid var(--line);
         padding:8px max(16px, calc((100% - 60em) / 2 + 16px)); }
#feed { position:fixed; top:0; right:0; bottom:0; width:19em; max-width:85vw; z-index:5; background:var(--surface);
        border-left:1px solid var(--frame); padding:12px 14px 2em; overflow-y:auto; transform:translateX(100%); transition:transform .2s; }
#feed .head { display:flex; align-items:center; justify-content:space-between; margin-bottom:6px; }
#feed .head h2 { margin:0; }
#feed .entry { border-bottom:1px solid var(--line); padding:6px 0; }
#feed .entry .r { color:var(--accent); }
body.feedopen #feed { transform:none; }
#feedBtn { position:fixed; right:12px; top:12px; z-index:4; border-radius:999px; }
body.feedopen #feedBtn { display:none; }
#rolls { cursor:pointer; }
#dice { position:fixed; top:0; left:0; bottom:0; width:19em; max-width:85vw; z-index:5; background:var(--surface);
        border-right:1px solid var(--frame); padding:12px 14px 2em; overflow-y:auto; transform:translateX(-100%); transition:transform .2s; }
#dice .head { display:flex; align-items:center; justify-content:space-between; margin-bottom:6px; }
#dice .head h2 { margin:0; }
#dice .die { min-width:3.2em; }
body.diceopen #dice { transform:none; }
#diceBtn { position:fixed; left:12px; top:12px; z-index:4; border-radius:999px; }
body.diceopen #diceBtn, body:not(.canroll) #dice, body:not(.canroll) #diceBtn { display:none; }
@media (min-width:1200px) {
  body.feedopen main { max-width:calc(60em + 19em); padding-right:calc(19em + 16px); }
  body.diceopen.canroll main { max-width:calc(60em + 19em); padding-left:calc(19em + 16px); }
  body.feedopen.diceopen.canroll main { max-width:calc(60em + 38em); }
  body.feedopen #rolls { display:none; }
}
@media (max-width:1199px) { body.feedopen::before, body.diceopen.canroll::before { content:''; position:fixed; inset:0; background:rgba(0,0,0,.45); z-index:4; } }
.mini { display:none; }
@media (max-width:560px) {
  main { padding:8px 10px 7em; }
  .abil { grid-template-columns:repeat(3, 1fr); }
  .tabs { flex-wrap:nowrap; overflow-x:auto; scrollbar-width:none; }
  .tabs button { flex:none; }
  .sheethead .tools { margin-left:0; }
  .mini { display:flex; position:sticky; top:0; z-index:3; gap:10px; align-items:center; background:var(--bg); padding:6px 0;
          border-bottom:1px solid var(--line); margin:0 0 6px; }
  .mini b { font-family:Georgia, serif; color:var(--accent); }
  .mini .hpbar { flex:1; margin:0; }
  #feedBtn { display:none; }
  #diceBtn { top:auto; bottom:6.5em; }
}
.r-uncommon { color:#3f9b3f !important; } .r-rare { color:#3d7fe0 !important; } .r-veryrare { color:#9b5de5 !important; }
.r-legendary { color:#d9871c !important; } .r-artifact { color:var(--bad) !important; }
.r-uncommon, .r-rare, .r-veryrare, .r-legendary, .r-artifact { font-style:italic; }
.profgrid { display:grid; grid-template-columns:repeat(auto-fit, minmax(12em, 1fr)); gap:8px 16px; }
.themebtn { font-size:1.3em; line-height:1; padding:4px 6px; }
#rolls .last { font-family:Georgia, serif; font-size:1.2em; color:var(--accent); }
.seg button { border-radius:0; } .seg button:first-child { border-radius:8px 0 0 8px; } .seg button:last-child { border-radius:0 8px 8px 0; }
.bggrid { display:grid; grid-template-columns:1fr 1fr; gap:6px 14px; } .bggrid label { display:flex; flex-direction:column; gap:2px; }
.bggrid input { width:100%; } .pick { padding:6px 4px; cursor:pointer; border-bottom:1px solid var(--line); } .pick:hover { color:var(--accent); }
.seg button.on { background:var(--accent); color:var(--onaccent); }
.order .card.current { outline:2px solid var(--accent); }
.yourturn { border:2px solid var(--accent); font-weight:600; text-align:center; }
.att { border:1px solid var(--line); border-radius:8px; padding:6px 10px; margin:6px 0; } h3.atth { font-size:1em; margin:12px 0 4px; }
.die { min-width:4.2em; font-weight:600; }
.die b { color:var(--accent); }
#error { color:var(--bad); }
img.handout { max-width:100%; border-radius:8px; display:block; margin:8px auto; }
.shown { display:flex; gap:6px; flex-wrap:wrap; margin-bottom:10px; }
.shown button { border-radius:999px; }
.shown button.on { background:var(--accent); color:var(--onaccent); border-color:var(--accent); font-weight:600; }
.last.nat20 { color:var(--accent); font-weight:700; text-shadow:0 0 8px rgba(212,165,72,.6); }
.last.nat1 { color:var(--bad); font-weight:700; }
.notes h2, .notes h3, .notes h4 { text-transform:none; letter-spacing:0; color:var(--accent); font-family:Georgia, serif; }
.notes h2 { font-size:1.3em; } .notes h3 { font-size:1.1em; } .notes h4 { font-size:1em; }
.notes blockquote { margin:.4em 0; padding-left:.8em; border-left:3px solid var(--gold); color:var(--muted); }
.notes a { color:var(--accent); }
.badge { display:inline-block; font-size:.75em; font-weight:700; line-height:1.3; padding:0 .35em; border:1px solid var(--gold); border-radius:3px; color:var(--accent); }
.comp { font-size:.85em; letter-spacing:.05em; cursor:help; border-bottom:1px dotted var(--muted); }
.box { border-color:var(--gold); border-radius:4px; min-width:2.8em; padding:2px 8px; font-weight:600; display:inline-block; text-align:center; }
.box.static { border:1px solid var(--gold); background:var(--raised); cursor:default; }
.item { border-bottom:1px solid var(--line); padding:6px 2px; }
.lvlhead { display:flex; align-items:center; gap:12px; flex-wrap:wrap; margin-top:1.2em; }
.lvlhead h2 { margin:0; }
table.spells { table-layout:fixed; width:100%; }
table.spells td { vertical-align:middle; overflow-wrap:anywhere; }
table.spells th:nth-child(1) { width:30%; } table.spells th:nth-child(2) { width:14%; } table.spells th:nth-child(3) { width:16%; }
table.spells th:nth-child(4), table.spells th:nth-child(5) { width:12%; } table.spells th:nth-child(6) { width:16%; }
table.spells select { max-width:100%; }
@media (max-width:560px) { .wide { display:none; } }
/* Phones: wide tables scroll sideways, rows wrap, tap targets are larger. */
@media (max-width:560px) {
  table { display:block; overflow-x:auto; }
  button, select, input:not([type=checkbox]):not([type=radio]) { min-height:34px; }
  .shown { flex-wrap:nowrap; overflow-x:auto; scrollbar-width:none; }
  .shown button { flex:none; }
  .row { flex-wrap:wrap; }
  .card { padding:10px; }
  h1 { font-size:1.4em; }
  .pickbox .opt { margin:4px 4px 0 0; }
  textarea { font-size:16px; } input, select { font-size:16px; } /* no zoom on focus (iOS) */
}
.ro .item button { pointer-events:none; }
.ro table button.link { pointer-events:auto; }
.savegrid { display:grid; grid-template-columns:repeat(3, 1fr); gap:4px 12px; }
.save { background:none; border:none; text-align:left; padding:4px 6px; color:var(--muted); display:flex; align-items:center; gap:8px; }
.save b { margin-left:auto; }
.save.p { color:var(--text); font-weight:600; }
.save .dot { width:.6em; height:.6em; border-radius:50%; border:1.5px solid var(--muted); flex:none; }
.save.p .dot { background:var(--accent); border-color:var(--accent); }
.ro .save { pointer-events:none; }
.ro .edit { display:none !important; }
.ro .tile, .ro .skill, .ro .card button, .ro table button, .ro .pip, .ro input, .ro .tiles button { pointer-events:none; }
.jwrap { position:relative; width:fit-content; max-width:100%; margin:8px auto; overflow:hidden; border-radius:8px; touch-action:none; cursor:grab; }
.jmap { position:relative; transform-origin:0 0; }
.jmap img { margin:0; border-radius:0; }
.jtools { display:flex; justify-content:center; gap:6px; }
.jtools button { min-width:2.4em; }
.jmap svg { position:absolute; inset:0; width:100%; height:100%; }
.party { position:absolute; width:18px; height:18px; margin:-9px 0 0 -9px; border-radius:50%; background:var(--ok); border:3px solid #000; transform:scale(calc(1 / var(--z, 1))); }
.drawer { position:fixed; top:0; right:0; bottom:0; width:24em; max-width:92vw; z-index:6; background:var(--surface); border-left:1px solid var(--frame);
          padding:12px 14px 2em; overflow-y:auto; box-shadow:-8px 0 24px rgba(0,0,0,.45); }
.drawer .head { display:flex; align-items:center; justify-content:space-between; }
.drawer .head h2 { margin:0; }
.drawer input#spellq { width:100%; margin:8px 0; }
.mrow { display:flex; align-items:center; gap:8px; padding:3px 0; border-bottom:1px solid var(--line); }
.mrow .grow { min-width:0; }
.mrow button.on { background:var(--accent); color:var(--onaccent); }
.drawer { width:28em; }
@media (max-width:560px) { .drawer { width:100vw; max-width:100vw; border-left:0; } }
.msec { margin-top:10px; border:1px solid var(--line); border-radius:6px; }
.msec > summary { cursor:pointer; padding:6px 8px; font-weight:600; background:var(--head); border-radius:6px; }
.msec > div { padding:0 8px 6px; }
.mrow i { font-style:italic; }
.mrow .legacy { color:var(--muted); font-size:.85em; }
.mrow button.un { border-color:var(--bad); color:var(--bad); }
.mrow button.on.un { background:var(--bad); color:#fff; }
.mrow .chev { padding:0 .4em; min-width:0; }
.mdet { padding:4px 0 8px; border-bottom:1px solid var(--line); }
.tile .k.info, .save .lbl, .skill .nm { cursor:pointer; text-decoration:underline dotted var(--muted); text-underline-offset:3px; }
button.nm { background:none; border:0; padding:0; color:inherit; font:inherit; text-align:left; cursor:pointer; text-decoration:underline dotted var(--muted); text-underline-offset:3px; }
.xp { display:flex; align-items:center; gap:10px; margin:4px 0 8px; }
.xp .hpbar { flex:1; max-width:16em; margin:0; height:6px; }
button.ready { box-shadow:0 0 0 2px var(--bg), 0 0 0 4px var(--accent); }
.big { font-family:Georgia, serif; color:var(--accent); font-size:1.5em; }
label.f { display:inline-flex; flex-direction:column; gap:2px; margin:4px 8px 4px 0; vertical-align:top; }
label.f input[type=text] { width:12em; } label.f.wide, label.f.wide input, label.f.wide textarea { width:100%; }
label.f textarea { min-height:6em; } label.f select { min-width:5em; }
label.c { display:inline-flex; gap:4px; align-items:center; margin:4px 8px 4px 0; }
.editbar { position:sticky; top:0; z-index:2; background:var(--bg); padding:8px 0; border-bottom:1px solid var(--line); }
.editrow { position:relative; padding-right:2.4em; }
.editrow > .x { position:absolute; right:6px; top:6px; }
</style></head>
<body><main id="app"><p class="muted">Loading...</p></main>
<div id="rolls" onclick="toggleFeed(true)"></div>
<button id="feedBtn" onclick="toggleFeed(true)">Rolls</button>
<button id="diceBtn" onclick="toggleDice(true)">Dice</button>
<aside id="dice"><div class="head"><h2>Dice</h2><button class="link" onclick="toggleDice(false)" title="Hide">×</button></div><div id="diceSide"></div></aside>
<aside id="feed"><div class="head"><h2>Party rolls</h2><button class="link" onclick="toggleFeed(false)" title="Hide">×</button></div><div id="feedSide"></div></aside>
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
  offerFor(action);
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
  const c = sheet && sheet.character;
  if (c && c.edition === 2024) bonus -= 2 * (c.exhaustion || 0); // exhaustion (2024 rules)
  return dice + (bonus ? sign(bonus) : '');
}
function roll(formula, label) { send(Object.assign({op:'roll', formula, label, taleSpire}, targetFor(label))); }
// Player combat: the chosen target (a combatant id from the initiative list). Attack rolls at it are
// checked against its AC by the DM's app; weapon damage goes to the DM to apply.
let target = 0;
const DAMAGE_TYPES = /\b(acid|bludgeoning|cold|fire|force|lightning|necrotic|piercing|poison|psychic|radiant|slashing|thunder)\b/i;
function targets() { return view && view.combat ? (view.entries || []).filter(e => !e.player && !e.lair && !e.down) : []; }
function targetFor(label) {
  if (!target || !own || taleSpire || !targets().some(e => e.id === target)) return {};
  const l = (label || '').toLowerCase().replace(/ \((dis)?advantage\)$/, '');
  if (/ attack$/.test(l)) return {target};
  const m = / damage( \(critical\))?$/.exec(l);
  if (!m) return {};
  const ch = sheet && sheet.character;
  const a = (ch ? ch.attacks.concat(ch.wildShape ? ch.wildShape.attacks : []) : []).find(x => l === x.name.toLowerCase() + m[0]);
  if (!a) return {};
  const type = DAMAGE_TYPES.exec(a.damage || '');
  return {target, damage:true, damageType:type ? type[1].toLowerCase() : ''};
}
function targetPicker() {
  const list = targets();
  if (!own || !list.length) return '';
  if (target && !list.some(e => e.id === target)) target = 0;
  return '<div class="row small" style="margin:6px 0">⚔ Target <select onchange="target=+this.value;render()" title="Attack rolls are checked against its AC; damage goes to the DM">' +
    '<option value="0">none</option>' + list.map(e => '<option value="' + e.id + '"' + (e.id === target ? ' selected' : '') + '>' + esc(e.name) + (e.health ? ' (' + esc(e.health) + ')' : '') + '</option>').join('') +
    '</select>' + (target ? '<span class="muted">attacks and damage go to the DM</span>' : '') + '</div>';
}
// Core saveNotesFor: notes naming this ability, or no ability at all.
function saveNotesFor(c, i) {
  const full = ['strength','dexterity','constitution','intelligence','wisdom','charisma'], abbr = ['str','dex','con','int','wis','cha'];
  const names = (l, k) => l.includes(full[k]) || new RegExp('(^|[^a-z])' + abbr[k] + '([^a-z]|$)').test(l);
  return (c.saveNotes || []).filter(n => { const l = n.toLowerCase(); return ![0,1,2,3,4,5].some(k => names(l, k)) || names(l, i); });
}
// A save with a note (Danger Sense...): offer advantage (or disadvantage) for this roll.
function saveThrow(i, bonus) {
  const notes = saveNotesFor(sheet.character, i), label = ABIL[i] + ' save';
  if (!notes.length || mode !== 0) { check(bonus, label); return; }
  const dis = notes.every(n => /^disadvantage/i.test(n));
  if (confirm(notes.join('\n') + '\n\nRoll with ' + (dis ? 'disadvantage' : 'advantage') + '? (Cancel rolls normally.)')) {
    mode = dis ? 2 : 1; check(bonus, label); mode = 0;
  } else check(bonus, label);
}
function check(bonus, label) {
  roll(d20(bonus), label + (mode === 1 ? ' (advantage)' : mode === 2 ? ' (disadvantage)' : ''));
}
const SKILLS = [['Acrobatics',1],['Animal Handling',4],['Arcana',3],['Athletics',0],['Deception',5],['History',3],['Insight',4],
  ['Intimidation',5],['Investigation',3],['Medicine',4],['Nature',3],['Perception',4],['Performance',5],['Persuasion',5],['Religion',3],
  ['Sleight of Hand',1],['Stealth',1],['Survival',4]];
const KEYS = ['str','dex','con','int','wis','cha'];
// The sheet's numbers, worked out here the way the app does, so they follow edits made while the app is closed.
// Active effects (core allEffects): the character's own, equipped items' (attuned when they need it), and conditions'.
function itemOn(it) { return it.effect && it.equipped && (!it.needsAttunement || it.attuned); }
function allEffects(c) {
  const ce = (sheet && sheet.conditionEffects) || {};
  const out = (c.effects || []).slice();
  for (const it of c.items || []) if (itemOn(it)) out.push(Object.assign({}, it.effect, {name:it.effect.name || it.name}));
  for (const x of c.conditions || []) if (ce[x]) out.push(ce[x]);
  const ex = ce['Exhaustion ' + Math.min(c.exhaustion || 0, 3)];
  if (ex) out.push(ex);
  return out;
}
// Ability scores with effects and items that set or raise them (core Character::score).
function scoresNow(c) {
  const set = [0, 0, 0, 0, 0, 0], bonus = [0, 0, 0, 0, 0, 0];
  for (const e of (c.effects || []).concat((c.items || []).filter(itemOn).map(it => it.effect)))
    for (let i = 0; i < 6; i++) { set[i] = Math.max(set[i], (e.abilitySet || [])[i] || 0); bonus[i] += (e.abilityBonus || [])[i] || 0; }
  const base = c.abilities.map((s, i) => c.wildShape && i < 3 ? c.wildShape.physical[i] : s); // a beast's STR, DEX, CON
  return base.map((s, i) => Math.max(1, Math.min(30, Math.max(s + bonus[i], set[i]))));
}
// Print / PDF: the sheet laid out for paper in a hidden frame, then the browser's print dialog (Save as PDF).
// Snapshots: save the character as it is (the DM's app keeps it), and what changed since each one. The DM
// restores one from the app.
let snapOpen = false;
function snapshotsCard(c) {
  const list = c.snapshots || [];
  let h = '<div class="card"><h2 style="margin-top:0">Snapshots</h2><div class="row"><input id="snapLabel" class="grow" maxlength="80" placeholder="Label (Before the dragon)">' +
    '<button class="primary" onclick="const el = document.getElementById(\'snapLabel\'); send({op:\'snapshot\', label:el.value.trim()}); el.value = \'\'">Save a snapshot</button></div>';
  if (!list.length) h += '<p class="muted small">No snapshots yet. Level up saves one first, too.</p>';
  for (const s of list) h += '<div class="item small"><b>' + esc(s.label || 'Snapshot') + '</b> <span class="muted">' + esc(s.time) + '</span><div class="muted">Since then: ' + esc(s.changes || 'no changes') + '</div></div>';
  return h + '<p class="muted small">Your DM can restore a snapshot from the app.</p></div>';
}
function printSheet() {
  const c = sheet.character, d = derive(c), e = s => esc(String(s == null ? '' : s));
  const box = (l, v, s) => '<div class="b"><div class="l">' + l + '</div><div class="v">' + e(v) + '</div>' + (s ? '<div class="l">' + e(s) + '</div>' : '') + '</div>';
  const list = l => l && l.length ? e(l.join(', ')) : 'None';
  const txt = t => e(String(t || '').replace(/\*\*|__|`/g, '').replace(/\{@\w+ ([^|}]*)[^}]*\}/g, '$1')).replace(/\n/g, '<br>');
  let h = '<h1>' + e(c.name) + '</h1><div class="m">Level ' + d.level + ' ' + e(d.classLine) + [c.species, c.background, c.alignment].filter(Boolean).map(x => ' · ' + e(x)).join('') + '</div>';
  h += '<div class="row">' + box('ARMOR CLASS', acNow(c)) + box('INITIATIVE', sign(d.initiative)) + box('SPEED', speedNow(c), 'ft.') + box('PROFICIENCY', sign(d.proficiency)) +
       box('HIT POINTS', c.hp + '/' + c.maxHp, c.tempHp ? '+' + c.tempHp + ' temp' : '') + box('HIT DICE', c.classes.map(k => (k.level - k.hitDiceUsed) + 'd' + k.hitDie).join(' + ') || '-', 'left') +
       box('PASSIVE PERC.', d.passivePerception) + '</div><div class="cols"><div class="left">';
  ['STRENGTH', 'DEXTERITY', 'CONSTITUTION', 'INTELLIGENCE', 'WISDOM', 'CHARISMA'].forEach((n, i) =>
    h += '<div class="ab"><b>' + n + '</b><span class="big">' + sign(d.modifiers[i]) + '</span> <span class="mu">' + scoresNow(c)[i] + '</span><span class="sv">' + (c.saveProficient[i] ? '• ' : '') + 'Save ' + sign(d.saves[i]) + '</span></div>');
  h += '<h3>SKILLS</h3>' + d.skills.map(s => '<div class="sk">' + (s.level === 2 ? '••' : s.level ? '•' : '') + ' <b>' + sign(s.bonus) + '</b> ' + e(s.name) + '</div>').join('') + '</div><div class="right"><h3>ATTACKS</h3><table>' +
       '<tr><th>Name</th><th>Hit / DC</th><th>Damage</th><th>Range</th></tr>' + c.attacks.map(a => '<tr><td><b>' + e(a.name) + '</b>' + (a.notes || attackMastery(c, a) ? '<div class="mu">' + e([a.notes, attackMastery(c, a) ? 'Mastery: ' + attackMastery(c, a) : ''].filter(Boolean).join('; ')) + '</div>' : '') + '</td><td>' + e(a.toHit) + '</td><td>' + e(a.damage) + '</td><td>' + e(a.range) + '</td></tr>').join('') + '</table>';
  h += '<h3>PROFICIENCIES &amp; TRAINING</h3><p><b>Armor:</b> ' + list(c.armorProficiencies) + '<br><b>Weapons:</b> ' + list(c.weaponProficiencies) + '<br><b>Tools:</b> ' + list(c.toolProficiencies) +
       '<br><b>Languages:</b> ' + list(c.languages) + (c.senses && c.senses.length ? '<br><b>Senses:</b> ' + list(c.senses) : '') + ((c.masteries || []).length ? '<br><b>Weapon Mastery:</b> ' + list(c.masteries) : '') +
       ((c.resistances || []).length ? '<br><b>Resistances:</b> ' + list(c.resistances) : '') + '</p></div></div>';
  if (c.resources.length) h += '<h2>Limited uses</h2>' + c.resources.map(r => '<div><b>' + e(r.name) + '</b> ' + (r.max - r.used) + ' of ' + r.max + ' left (' + (r.shortRest ? 'short' : 'long') + ' rest)</div>').join('');
  if (c.features.length) h += '<h2>Features &amp; traits</h2>' + c.features.map(f => '<div class="f"><b>' + e(f.name) + '</b> <span class="mu">' + e(f.source) + '</span><div>' + txt(f.text) + '</div></div>').join('');
  if (c.spells.length) {
    h += '<h2>Spells</h2>' + (c.spellcastingAbility ? '<p>Spellcasting ability ' + e(c.spellcastingAbility.toUpperCase()) + ' · Save DC ' + d.spellDc + ' · Spell attack ' + sign(d.spellAttack) + '</p>' : '');
    for (let l = 0; l <= 9; l++) {
      const s = c.spells.filter(x => x.level === l);
      if (s.length) h += '<p><b>' + (l ? ORD(l) + ' level' : 'Cantrips') + (l && c.slotsMax[l - 1] ? ' (' + (c.slotsMax[l - 1] - c.slotsUsed[l - 1]) + '/' + c.slotsMax[l - 1] + ' slots)' : '') + ':</b> ' + s.map(x => e(x.name) + (x.alwaysPrepared ? ' (always)' : l && x.prepared ? ' (P)' : '')).join(', ') + '</p>';
    }
  }
  if (c.items.length) {
    const names = ['cp', 'sp', 'ep', 'gp', 'pp'];
    h += '<h2>Inventory</h2><p><b>Coins:</b> ' + (c.coins.map((n, i) => n ? n + ' ' + names[i] : '').filter(Boolean).join(', ') || 'none') + ' · <b>Carried:</b> ' + carriedWeight(c).toFixed(1) + ' lb</p><table>' +
         c.items.map(it => '<tr><td>' + e(it.name) + (it.container ? ' <span class="mu">(in ' + e(it.container) + ')</span>' : '') + (it.equipped ? ' <span class="mu">equipped</span>' : '') + '</td><td>×' + it.quantity + '</td><td>' + (it.weight ? +(it.weight * it.quantity).toFixed(2) + ' lb' : '') + '</td></tr>').join('') + '</table>';
  }
  if ((c.notes || '').trim()) h += '<h2>Notes</h2><div>' + txt(c.notes) + '</div>';
  const css = 'body{font:10px Helvetica,Arial,sans-serif;color:#111;margin:0}h1{font-size:22px;margin:0}h2{font-size:13px;border-bottom:1px solid #888;margin:14px 0 6px}h3{font-size:9px;color:#444;margin:10px 0 4px}' +
    '.m{color:#444}.row{display:flex;gap:6px;margin:10px 0}.b{flex:1;border:1px solid #777;border-radius:4px;text-align:center;padding:4px}.l{font-size:7px;color:#555}.v{font-size:16px;font-weight:bold}' +
    '.cols{display:flex;gap:14px}.left{width:32%}.right{flex:1}.ab{border:1px solid #888;border-radius:4px;padding:3px 6px;margin-bottom:4px}.ab b{display:block;font-size:8px;color:#444}.big{font-size:15px;font-weight:bold}' +
    '.sv{float:right;margin-top:4px}.mu{color:#666;font-size:8px}.sk{margin:1px 0}table{width:100%;border-collapse:collapse}td,th{text-align:left;border-bottom:1px solid #ddd;padding:2px 3px;vertical-align:top}.f{margin-bottom:6px;break-inside:avoid-page}' +
    '@page{size:letter;margin:0.5in}';
  let fr = document.getElementById('printFrame');
  if (fr) fr.remove();
  fr = document.createElement('iframe');
  fr.id = 'printFrame';
  fr.style.cssText = 'position:fixed;width:0;height:0;border:0;right:0;bottom:0';
  document.body.appendChild(fr);
  const doc = fr.contentWindow.document;
  doc.open(); doc.write('<!doctype html><html><head><meta charset="utf-8"><title>' + e(c.name) + '</title><style>' + css + '</style></head><body>' + h + '</body></html>'); doc.close();
  setTimeout(() => { fr.contentWindow.focus(); fr.contentWindow.print(); }, 200);
}
function derive(c) {
  const level = Math.max(1, Math.min(30, c.classes.reduce((n, k) => n + k.level, 0)));
  const prof = 2 + Math.floor((level - 1) / 4);
  const modifiers = scoresNow(c).map(s => Math.floor((s - 10) / 2));
  const half = c.jackOfAllTrades ? Math.floor(prof / 2) : 0;
  const skills = SKILLS.map(([name, a]) => {
    const l = (c.skills || {})[name] || 0;
    return {name, level:l, bonus:modifiers[a] + (l >= 2 ? prof * 2 : l === 1 ? prof : half)};
  });
  const ability = KEYS.indexOf(c.spellcastingAbility);
  const spellAttack = prof + (ability >= 0 ? modifiers[ability] : 0);
  return {level, proficiency:prof, modifiers, skills, spellAttack, spellDc:8 + spellAttack,
    classLine:c.classes.map(k => k.name + (k.subclass ? ' (' + k.subclass + ')' : '') + ' ' + k.level).join(' / '),
    saves:modifiers.map((m, i) => m + (c.saveProficient[i] ? prof : 0)),
    initiative:c.initiativeOverride != null ? c.initiativeOverride : modifiers[1] + half,
    passivePerception:c.passivePerceptionOverride != null ? c.passivePerceptionOverride : 10 + skills[11].bonus};
}
function damageFormula(text) { const m = /^\s*([0-9]*d[0-9]+(\s*[+-]\s*[0-9]*d?[0-9]+)*)/.exec(text || ''); return m ? m[1].replace(/\s+/g, '') : ''; }

function busy() {
  if (editing || lvl || mapPointers.size) return true;
  const cu = customOpen && document.getElementById('cu_name');
  if (cu && cu.value.trim()) return true; // a custom entry being filled in
  const a = document.activeElement;
  // Not the live-play dropdowns (+ Condition, Cast): they reset right away, and keep focus after a pick.
  return a && (a.tagName === 'INPUT' || a.tagName === 'TEXTAREA');
}
// One request brings the party, the roll feed and the Player View. `wait` says how long to wait
// before asking again (0: the server holds the request until something changes).
let liveVersion = '', appOnline = true;
let portraits = {}, portraitSig = null;
async function fetchPortraits() {
  try { const r = await fetch('portraits.json', {cache:'no-store'}); if (r.ok) { portraits = await r.json(); render(); } } catch (e) {}
}
function take(p) {
  const online = p.appOnline !== false;
  if (online !== appOnline) { appOnline = online; renderFeed(); }
  if (p.v === liveVersion) return;
  liveVersion = p.v;
  party = p.party; view = p.view; pending = true;
  if (shown === null && personal && party.length && party[0].own) shown = party[0].sheet.character.name;
  if (lvl && lvl.hpMode === 'rolling') levelUpRollArrived();
  const sig = party.map(m => m.sheet.character.name + (m.sheet.character.portrait ? '*' : '')).join('|');
  if (sig !== portraitSig) { portraitSig = sig; fetchPortraits(); }
  const f = JSON.stringify(p.feed);
  if (f !== lastFeed) { lastFeed = f; feed = p.feed; renderFeed(); }
  checkShowNow();
}
// Revealed handouts: the player's own (everyone's plus the ones for their characters), else everyone's.
let openHandout = '', handoutQuery = '', seenHandouts = null, handoutShown = null;
function myHandouts() {
  const out = [], ids = new Set();
  const lists = mine().length ? mine().map(m => m.sheet.handouts || []) : [view && view.handouts || []];
  for (const l of lists) for (const x of l) if (!ids.has(x.id)) { ids.add(x.id); out.push(x); }
  return out.sort((a, b) => (b.revealed || '').localeCompare(a.revealed || ''));
}
function seen() {
  if (seenHandouts === null) { try { seenHandouts = new Set(JSON.parse(localStorage.getItem('seenHandouts') || 'null') || []); } catch (e) { seenHandouts = new Set(); } }
  return seenHandouts;
}
function markSeen(id) { seen().add(id); try { localStorage.setItem('seenHandouts', JSON.stringify([...seen()])); } catch (e) {} }
function unseenHandouts() {
  const list = myHandouts();
  if (seenHandouts === null && list.length && localStorage.getItem('seenHandouts') === null) list.forEach(x => markSeen(x.id)); // first visit: nothing is new
  return list.filter(x => !seen().has(x.id)).length;
}
// Show now: the DM bumped a handout's "shown"; open it (not for the ones already there when the page opened).
function checkShowNow() {
  const list = myHandouts(), top = list.reduce((m, x) => Math.max(m, x.shown || 0), 0);
  if (handoutShown === null) { handoutShown = top; return; }
  if (top <= handoutShown) return;
  handoutShown = top;
  const x = list.find(y => (y.shown || 0) === top);
  if (!x) return;
  openHandout = x.id; markSeen(x.id); shown = '#handouts';
  if (navigator.vibrate) navigator.vibrate(80);
}
function toggleHandout(id) { openHandout = openHandout === id ? '' : id; markSeen(id); render(); }
function filterHandouts(text) { handoutQuery = text; document.getElementById('handoutList').innerHTML = handoutList(); }
function handoutList() {
  const q = handoutQuery.trim().toLowerCase();
  const list = myHandouts().filter(x => !q || x.title.toLowerCase().includes(q) || (x.text || '').toLowerCase().includes(q));
  if (!list.length) return '<p class="muted">' + (q ? 'No handout matches.' : 'Nothing revealed yet. Handouts the DM reveals show up here.') + '</p>';
  return list.map(x => {
    const open = openHandout === x.id, isNew = !seen().has(x.id);
    let h = '<div class="card"><div class="row" style="cursor:pointer" onclick=\'toggleHandout(' + esc(JSON.stringify(x.id)) + ')\'><span class="grow"><b>' + (x.picture ? '🖼 ' : '📜 ') + esc(x.title) + '</b>' +
      (isNew ? ' <span class="chip">New</span>' : '') + '</span><span class="muted small">' + esc(x.revealed || '') + '</span></div>';
    if (open) h += x.picture ? '<img class="handout" src="handout-' + esc(x.id) + '" alt="" onerror="this.outerHTML=\'<p class=&quot;muted&quot;>An image handout: see it at the table.</p>\'">'
                             : '<div>' + md(x.text || '') + '</div>';
    return h + '</div>';
  }).join('');
}
function handoutsPage() {
  return '<h2>Handouts</h2><input id="handoutQ" placeholder="Search the handouts" value="' + esc(handoutQuery) + '" oninput="filterHandouts(this.value)" style="width:100%;margin-bottom:8px">' +
    '<div id="handoutList">' + handoutList() + '</div>';
}
async function fetchLive(since) {
  // A request that hangs (a stalled connection) is dropped after a while so the page keeps updating;
  // the cloud holds a request up to 20 s on purpose, so it gets longer.
  const ctrl = new AbortController(), timer = setTimeout(() => ctrl.abort(), since && lastWait === 0 ? 26000 : 6000);
  let r;
  try { r = await fetch('live.json' + (since ? '?v=' + encodeURIComponent(since) : ''), {cache:'no-store', signal:ctrl.signal}); }
  finally { clearTimeout(timer); }
  if (r.status === 404) {
    document.getElementById('app').innerHTML = '<h1>Link not valid</h1><p class="muted">This link no longer works. Ask your DM for a new one.</p>';
    return null;
  }
  if (!r.ok) throw new Error();
  return r.json();
}
// Offline viewing: a player's own link keeps the last sheets it saw on the device, shown when the DM's app
// (or the network) can't be reached.
let offlineAt = '';
const OFFLINE_KEY = 'offline:' + location.pathname;
function saveOffline(p) {
  if (!/\/c\//.test(location.pathname)) return; // only a player's own link
  try { localStorage.setItem(OFFLINE_KEY, JSON.stringify({at:new Date().toLocaleString(), p})); } catch (e) {}
}
function loadOffline() {
  try {
    const s = JSON.parse(localStorage.getItem(OFFLINE_KEY) || 'null');
    if (!s || !s.p) return;
    offlineAt = s.at;
    take(Object.assign({}, s.p, {v:''}));
  } catch (e) {}
}
if ('serviceWorker' in navigator && location.protocol === 'https:')
  navigator.serviceWorker.register('sw.js').catch(() => {}); // the page itself opens offline too
let lastWait = 1500, inFlight = false;
async function poll() {
  let wait = 3000;
  inFlight = true;
  try {
    const p = await fetchLive(liveVersion);
    inFlight = false;
    if (!p) return;
    offlineAt = '';
    take(p);
    saveOffline(p);
    wait = lastWait = p.wait;
  } catch (e) {
    inFlight = false;
    if (!party.length) loadOffline(); // nothing yet: your sheet as last seen on this device
    document.getElementById('rolls').innerHTML = offlineAt
      ? '<span class="small" style="color:var(--warn)">Offline: your sheet as of ' + esc(offlineAt) + '. Changes can\'t reach the DM until you\'re back online. Retrying...</span>'
      : '<span class="muted">Can\'t reach the DM\'s sheets right now. Retrying...</span>';
  }
  pollTimer = setTimeout(poll, document.hidden ? Math.max(wait, 5000) : wait);
}
let pollTimer = 0;
// Back on the page (tab shown, window focused): look right away instead of waiting for the next poll.
function pollNow() { if (inFlight) return; clearTimeout(pollTimer); poll(); }
document.addEventListener('visibilitychange', () => { if (!document.hidden) pollNow(); });
window.addEventListener('focus', pollNow);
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

let rest = null; // 'short' or 'long' while choosing
function setRest(kind) { rest = kind; recoverPick = []; render(); }
// Arcane Recovery / Natural Recovery in the short rest: pick spent slots worth up to the budget.
let recoverPick = [];
function recoveryPanel(c) {
  const rule = sheet.slotRecovery;
  if (!rule) return '';
  const spent = recoverPick.reduce((a, b) => a + b, 0), left = rule.budget - spent;
  let h = '<h2>' + esc(rule.feature) + '</h2><p class="muted small">Recover spent slots worth up to ' + rule.budget + ' levels (none above level ' + rule.maxLevel + '), once per long rest.</p><div class="row">';
  let any = false;
  for (let l = 1; l <= rule.maxLevel; l++) {
    const free = c.slotsUsed[l - 1] - recoverPick.filter(x => x === l).length;
    if (c.slotsUsed[l - 1] <= 0) continue;
    any = true;
    h += '<button ' + (free > 0 && l <= left ? '' : 'disabled ') + 'onclick="recoverPick.push(' + l + '); render()">Level ' + l + '</button>';
  }
  if (!any) return h + '<span class="muted small">No spent slots to recover.</span></div>';
  h += '</div>';
  if (recoverPick.length)
    h += '<div class="row"><span class="grow small">Recovering ' + recoverPick.slice().sort().map(l => 'level ' + l).join(', ') + ' (' + spent + ' of ' + rule.budget + ')</span>' +
         '<button class="primary" onclick="send({op:\'recoverSlots\', levels:recoverPick}); recoverPick = []">Recover</button><button onclick="recoverPick = []; render()">Clear</button></div>';
  return h;
}
function restPanel(c) {
  if (rest === 'long') {
    const newer = c.edition === 2024;
    const all = '<button ' + (newer ? 'class="primary" ' : '') + 'onclick="send({op:\'rest\', kind:\'long\', hitDice:\'all\'}); setRest(null)">All hit dice back (2024)</button>';
    const half = '<button ' + (newer ? '' : 'class="primary" ') + 'onclick="send({op:\'rest\', kind:\'long\', hitDice:\'half\'}); setRest(null)">Half the hit dice back (2014)</button>';
    return '<div class="card"><h2 style="margin-top:0">Long rest</h2><div class="row">' + (newer ? all + half : half + all) +
           '<button onclick="setRest(null)">Cancel</button></div></div>';
  }
  // D&D Beyond style: click the boxes for how many hit dice to spend, then take the rest.
  let h = '<div class="card"><h2 style="margin-top:0">Short rest</h2><p class="muted small">Click the hit dice to spend (each heals the die + CON), then take the rest.</p>';
  const con = derive(c).modifiers[2];
  c.classes.forEach((k, i) => {
    const left = k.level - k.hitDiceUsed, chosen = Math.min(hdPick[i] || 0, left);
    h += '<div class="item"><b>' + esc(k.name) + '</b> <span class="muted small">(Hit Die: 1d' + k.hitDie + (con ? sign(con) : '') + ' · Total: ' + k.level + ')</span><div class="row" style="gap:4px;margin-top:4px">';
    for (let d = 0; d < k.level; d++) {
      const spent = d >= left, on = !spent && d < chosen;
      h += '<button class="pip' + (on ? ' on' : '') + '"' + (spent ? ' disabled style="opacity:.4" title="Already spent"' : ' onclick="pickHitDie(' + i + ',' + (d + 1) + ')"') + '></button>';
    }
    h += '</div></div>';
  });
  h += recoveryPanel(c);
  return h + '<div class="row" style="margin-top:8px"><button class="primary" onclick="takeShortRest()">Take short rest</button>' +
         '<button onclick="hdPick = {}; render()">Reset</button><button onclick="hdPick = {}; setRest(null)">Cancel</button></div></div>';
}
let hdPick = {}; // class index -> hit dice chosen in the short rest
function pickHitDie(i, n) { hdPick[i] = hdPick[i] === n ? n - 1 : n; render(); }
function takeShortRest() {
  const c = sheet.character, con = derive(c).modifiers[2];
  c.classes.forEach((k, i) => {
    const n = Math.min(hdPick[i] || 0, k.level - k.hitDiceUsed);
    if (n <= 0) return;
    send({op:'hitDice', index:i, used:k.hitDiceUsed + n});
    send({op:'roll', formula:n + 'd' + k.hitDie + (con ? sign(con * n) : ''), label:'Hit dice (' + k.name + ')', heal:true});
  });
  hdPick = {};
  send({op:'rest', kind:'short'});
  setRest(null);
}
// XP leveling (the DM's choice for the campaign): progress to the next level.
const XP = [0, 300, 900, 2700, 6500, 14000, 23000, 34000, 48000, 64000, 85000, 100000, 120000, 140000, 165000, 195000, 225000, 265000, 305000, 355000];
function xpReady(c, d) { return !!sheet.xpLeveling && d.level < 20 && c.experience >= XP[d.level]; }
function xpLine(c, d) {
  if (d.level >= 20) return '<div class="xp muted small">' + c.experience + ' XP</div>';
  const from = XP[d.level - 1], to = XP[d.level], pct = Math.max(0, Math.min(100, (c.experience - from) * 100 / (to - from)));
  return '<div class="xp"><span class="muted small">EXPERIENCE</span><div class="hpbar"><div style="width:' + pct + '%"></div></div><span class="small">' +
    c.experience + ' / ' + to + ' XP' + (xpReady(c, d) ? ' · <b style="color:var(--accent)">level ' + (d.level + 1) + ' reached</b>' : '') + '</span></div>';
}
// Condition rules (from the DM's 5etools data): tap a condition chip to read them.
let ruleOpen = '';
const condText = {};
function toggleRule(name) { ruleOpen = ruleOpen === name ? '' : name; render(); }
// Death saves of a character at 0 HP: ● successes, ✖ failures.
function deathSaves(ok, bad) {
  const pips = (n, on, off) => on.repeat(Math.min(3, n)) + off.repeat(3 - Math.min(3, n));
  const label = ok >= 3 ? 'stable' : bad >= 3 ? 'dead' : 'dying';
  return '<span class="small" title="Death saves: ' + ok + ' successes, ' + bad + ' failures"><span style="color:var(--ok)">' + pips(ok, '●', '○') +
         '</span> <span style="color:var(--bad)">' + pips(bad, '✖', '○') + '</span> <span class="muted">' + label + '</span></span>';
}
function header(c, d) {
  const initials = c.name.split(/\s+/).filter(w => /^[A-Za-z]/.test(w)).slice(0, 2).map(w => w[0].toUpperCase()).join('');
  const pic = portraits[c.name];
  let h = '<div class="sheethead">' + (pic ? '<img class="portrait" alt="" src="' + esc(pic) + '">' : '<div class="portrait">' + esc(initials) + '</div>') + '<div><h1>'  + esc(c.name) + '</h1><div class="muted">' +
    esc([(c.classes.length > 1 ? 'Level ' + d.level + ' ' : '') + d.classLine, c.species, c.background].filter(x => x).join(' · ')) + '</div></div>' +
    (own ? '' : '<div class="tools">' + themeButton() + '</div>') +
    (own ? '<div class="tools edit"><button onclick="setRest(\'short\')">Short rest</button>' +
      '<button onclick="setRest(\'long\')">Long rest</button>' +
      '<button class="primary' + (xpReady(c, d) ? ' ready' : '') + '" onclick="startLevelUp()">' + (xpReady(c, d) ? 'Level up!' : 'Level up') + '</button><button onclick="startEdit()">Edit sheet</button><button onclick="printSheet()" title="A printable sheet: print it, or pick Save as PDF in the print dialog">Print / PDF</button>' +
      '<button class="' + (snapOpen ? 'on' : '') + '" onclick="snapOpen = !snapOpen; render()" title="Save your character as it is now and see what changed since">Snapshots</button>' + themeButton() + '</div>' : '') + '</div>';
  if (sheet.xpLeveling) h += xpLine(c, d);
  if (own && rest) h += restPanel(c);
  if (own && snapOpen) h += snapshotsCard(c);
  const change = c.maxHpChange || 0, max = Math.max(1, c.maxHp + change);
  // Temp HP: its own segment after the fill (the bar holds HP + temp when that's more than the max).
  const temp = Math.max(0, c.tempHp || 0), scale = Math.max(max, Math.max(0, c.hp) + temp);
  const pct = Math.max(0, Math.min(100, c.hp * 100 / scale)), tempPct = Math.min(100 - pct, temp * 100 / scale);
  h += '<div class="card"><div class="row"><div class="grow"><span class="muted small">HIT POINTS</span><br><span style="font-size:1.6em;font-family:Georgia,serif">' +
       c.hp + ' / ' + max + '</span>' +
       (change ? ' <span style="color:var(' + (change > 0 ? '--accent' : '--bad') + ')" title="A temporary change to max HP (a long rest ends it)">(' + sign(change) + ' max)</span>' : '') +
       (c.tempHp ? ' <span class="muted">+' + c.tempHp + ' temp</span>' : '') + '</div>' +
       '<span class="row edit"><input id="amount" type="number" min="0" value="1" inputmode="numeric">' +
       '<select id="dmgType" title="Damage type: applies resistances, immunities and vulnerabilities"><option value="">Type</option>' + DAMAGE_TYPE_NAMES.map(x => '<option>' + x + '</option>').join('') + '</select>' +
       '<button class="bad" onclick="hp(\'damage\')">Damage</button><button class="ok" onclick="hp(\'heal\')">Heal</button>' +
       '<button onclick="hp(\'temp\')">Temp</button><button onclick="maxHpChange()" title="A temporary change to max HP, like Aid or a reduction">Max HP</button></span></div>' +
       '<div class="hpbar"><div style="width:' + pct + '%"></div>' + (temp ? '<div class="temp" style="width:' + tempPct + '%" title="' + temp + ' temporary hit points"></div>' : '') + '</div>';
  if (c.wildShape) {
    const w = c.wildShape;
    h += '<div class="row small">🐾 <b>' + esc(w.name) + '</b>' + (w.ownHp ? ' <span title="The form\'s own hit points: damage takes them first and carries over at 0">' + w.hp + ' / ' + w.maxHp + ' HP</span>' : '') +
         ' <span class="muted">AC ' + w.armorClass + ' · ' + esc(w.speed) + '</span><button class="edit" onclick="send({op:\'wildShape\', end:true})">Revert</button></div>';
  }
  if (own && concCheck && concCheck.name === c.name && c.concentration)
    h += '<div class="row small" style="color:var(--warn)">◈ CON save DC ' + concCheck.dc + ' to keep concentrating on ' + esc(c.concentration) +
         '<button onclick="concSave()">Roll save</button><button onclick="concLost()">Lost it</button><button class="link muted" onclick="concCheck = null; render()" title="Dismiss">×</button></div>';
  if (c.hp <= 0) {
    h += '<h2>Death saves</h2><div class="row">' + deathRow('Successes', 'successes', c.deathSaveSuccesses) + deathRow('Failures', 'failures', c.deathSaveFailures) +
         '<button class="edit" onclick="roll(\'1d20\', \'Death save\')">Roll death save</button></div>';
  }
  if (c.classes.length) { // hit dice: tap a pip to mark it used or back; Reset brings them all back
    h += '<div class="row" style="margin-top:6px"><span class="muted small">HIT DICE</span>';
    c.classes.forEach((k, i) => {
      h += '<span>' + (c.classes.length > 1 ? esc(k.name) + ' ' : '') + 'd' + k.hitDie + '</span> ' + pips(k.level, k.hitDiceUsed, {op:'hitDice', index:i});
    });
    if (own && c.classes.some(k => k.hitDiceUsed > 0)) h += '<button class="edit" onclick="resetHitDice()" title="Bring back every hit die (without resting)">Reset</button>';
    h += '</div>';
  }
  h += '<div class="row" style="margin-top:6px">' + (own ? '<label><input type="checkbox" ' + (c.inspiration ? 'checked' : '') +
       ' onchange="send({op:\'inspiration\', value:this.checked})"> Inspiration</label>' : c.inspiration ? '<span class="chip">Inspiration</span>' : '');
  h += '<span class="chip"' + (c.exhaustion ? ' style="color:var(--warn)" title="' + esc(exhaustionText(c)) + ' A long rest removes one level."' : '') + '><button class="link" style="color:inherit" title="What each level does" onclick="showDetails(\'exhaustion\', \'Exhaustion\')">Exhaustion ' + (c.exhaustion || 0) + '</button>' +
    '<button class="edit" ' + (c.exhaustion ? '' : 'disabled ') + 'onclick="send({op:\'exhaustion\', level:' + ((c.exhaustion || 0) - 1) + '})">−</button>' +
    '<button class="edit" ' + ((c.exhaustion || 0) >= 6 ? 'disabled ' : '') + 'onclick="send({op:\'exhaustion\', level:' + ((c.exhaustion || 0) + 1) + '})">+</button></span>';
  if (c.concentration) h += '<span class="chip" title="Concentrating (another concentration spell, 0 HP or being incapacitated ends it)">◈ ' + esc(c.concentration) +
    '<button class="edit" onclick="send({op:\'concentrate\', name:\'\'})">×</button></span>';
  // Defenses (D&D Beyond's box): resistances with active effects' and items', immunities, vulnerabilities.
  const res = defenses(c, 0), imm = c.immunities || [], vul = c.vulnerabilities || [];
  if (res.length || imm.length || vul.length)
    h += '<span class="chip" title="Applied when you take damage of that type">🛡 ' +
         [res.length ? 'Resist ' + res.join(', ') : '', imm.length ? 'Immune ' + imm.join(', ') : '', vul.length ? 'Vulnerable ' + vul.join(', ') : '']
           .filter(x => x).map(esc).join(' · ') + '</span>';
  const rules = (sheet && sheet.conditionText) || {};
  Object.assign(condText, rules);
  for (const cond of c.conditions)
    h += '<span class="chip">' + (rules[cond] ? '<button class="link" title="' + esc(rules[cond]) + '" onclick=\'showDetails("condition", ' + esc(JSON.stringify(cond)) + ')\'>' + esc(cond) + ' ⓘ</button>' : esc(cond)) +
         '<button class="edit" onclick=\'send({op:"condition", name:' + esc(JSON.stringify(cond)) + ', add:false})\'>×</button></span>';
  h += '<select class="edit" onchange="if (this.value) send({op:\'condition\', name:this.value, add:true}); this.value=\'\'"><option value="">+ Condition</option>' +
       CONDITIONS.filter(x => !c.conditions.includes(x)).map(x => '<option>' + x + '</option>').join('') + '</select>';
  (c.effects || []).forEach((e, i) => {
    h += '<span class="chip" title="' + esc(effectText(e)) + '">✦ ' + esc(e.name) + (e.rounds > 0 ? ' <span class="muted small">' + roundsText(e.rounds) + '</span>' : '') +
         '<button class="edit" onclick="send({op:\'removeEffect\', index:' + i + '})">×</button></span>';
  });
  for (const it of c.items || []) if (itemOn(it)) h += '<span class="chip muted" title="' + esc(effectText(Object.assign({}, it.effect, {name:it.name, source:'equipped item'}))) + '">✦ ' + esc(it.name) + '</span>';
  const table = (sheet && sheet.effectTable) || [];
  if (table.length) h += '<select class="edit" onchange="addTableEffect(this)" title="Add a common effect"><option value="">+ Effect</option>' +
    table.map((e, i) => '<option value="' + i + '">' + esc(e.name) + ' (' + esc(e.source) + ')</option>').join('') + '</select>';
  h += '</div>';
  h += offerHtml();
  if (ruleOpen && c.conditions.includes(ruleOpen) && rules[ruleOpen])
    h += '<div class="card small"><b>' + esc(ruleOpen) + '</b> <button class="link muted" onclick="toggleRule(\'\')">×</button><div class="pre">' + esc(rules[ruleOpen]) + '</div></div>';
  h += '</div>';
  h += '<div class="mini"><b>' + esc(c.name) + '</b><span>' + c.hp + '/' + max + '</span><div class="hpbar"><div style="width:' + pct + '%"></div></div>' +
       '<span class="muted small">AC</span> <b>' + acNow(c) + '</b></div>';
  return h;
}
function deathRow(label, kind, n) {
  let h = '<span class="muted">' + label + '</span> ';
  for (let i = 0; i < 3; i++) h += '<button class="pip' + (i < n ? ' on' : '') + '" onclick="send({op:\'deathSaves\', kind:\'' + kind + '\', value:' + (i < n ? i : i + 1) + '})"></button> ';
  return h;
}
// After damage while concentrating: the CON save to make (10 or half the damage), with Roll save and Lost it.
let concCheck = null; // {name, dc}
const DAMAGE_TYPE_NAMES = ['Acid','Bludgeoning','Cold','Fire','Force','Lightning','Necrotic','Piercing','Poison','Psychic','Radiant','Slashing','Thunder'];
// Core characterDefenses: 0 resistances (with active effects' and equipped items'), 1 immunities, 2 vulnerabilities.
function defenses(c, which) {
  const out = (which === 0 ? c.resistances : which === 1 ? c.immunities : c.vulnerabilities) || [];
  if (which !== 0) return out.slice();
  const list = out.slice();
  const add = s => (s || '').split(',').map(x => x.trim()).filter(x => x).forEach(x => {
    x = x.charAt(0).toUpperCase() + x.slice(1);
    if (!list.some(o => o.toLowerCase() === x.toLowerCase())) list.push(x);
  });
  for (const e of c.effects || []) add(e.resist);
  for (const it of c.items || []) if (itemOn(it)) add(it.effect.resist);
  return list;
}
// Core damageAfterDefenses.
function damageAfter(c, n, type) {
  const t = (type || '').toLowerCase();
  if (!t || n <= 0) return n;
  const has = list => list.some(v => { const l = v.toLowerCase(); return l === t || l === 'all damage' || l === 'all' || l.endsWith(' ' + t); });
  if (has(defenses(c, 1))) return 0;
  if (has(defenses(c, 0))) n = Math.floor(n / 2);
  if (has(defenses(c, 2))) n *= 2;
  return n;
}
function hp(op) {
  const n = parseInt(document.getElementById('amount').value, 10);
  if (!(n >= 0)) return;
  const c = sheet.character;
  const type = op === 'damage' ? (document.getElementById('dmgType') || {}).value || '' : '';
  const taken = op === 'damage' ? damageAfter(c, n, type) : n;
  if (op === 'damage' && c.concentration && taken > 0) concCheck = {name:c.name, dc:Math.min(30, Math.max(10, Math.floor(taken / 2)))};
  send(op === 'temp' ? {op, value:n} : op === 'damage' && type ? {op, amount:n, type} : {op, amount:n});
}
// Speed and AC with active effects (core currentSpeed / effectiveArmorClass).
function speedNow(c) {
  let speed = c.wildShape ? parseInt(c.wildShape.speed, 10) || 0 : c.speed, percent = 100;
  for (const e of allEffects(c)) { speed += e.speed || 0; percent = Math.trunc(percent * (e.speedPercent ?? 100) / 100); }
  speed = Math.max(0, Math.trunc(speed * percent / 100));
  const n = c.exhaustion || 0;
  if (!n) return speed;
  return c.edition === 2024 ? Math.max(0, speed - 5 * n) : n >= 5 ? 0 : n >= 2 ? Math.trunc(speed / 2) : speed;
}
function roundsText(n) { return n >= 600 && n % 600 === 0 ? n / 600 + ' h' : n >= 10 && n % 10 === 0 ? n / 10 + ' min' : n + ' rnd'; }
function acNow(c) { return allEffects(c).reduce((ac, e) => ac + (e.ac || 0), c.wildShape ? c.wildShape.armorClass : c.armorClass); }
function effectText(e) {
  const p = [];
  if (e.ac) p.push('AC ' + sign(e.ac));
  if (e.speed) p.push('speed ' + sign(e.speed) + ' ft.');
  if ((e.speedPercent ?? 100) !== 100) p.push('speed x' + e.speedPercent + '%');
  for (const [k, label] of [['attack', 'attacks '], ['damage', 'damage '], ['save', 'saves '], ['check', 'checks '], ['advantage', 'advantage on '], ['disadvantage', 'disadvantage on '], ['resist', 'resistance to ']])
    if (e[k]) p.push(label + e[k]);
  if (e.rounds) p.push(e.rounds + ' rounds left');
  if (e.concentration) p.push('ends with concentration');
  (e.abilitySet || []).forEach((v, i) => { if (v) p.push(ABBR[i] + ' ' + v); });
  (e.abilityBonus || []).forEach((v, i) => { if (v) p.push(ABBR[i] + ' ' + sign(v)); });
  if (e.until) p.push(e.until === 'short' ? 'until a short rest' : 'until a long rest');
  return e.name + (e.source ? ' (' + e.source + ')' : '') + (p.length ? ': ' + p.join(', ') : '') + (e.notes ? '. ' + e.notes : '');
}
// Built-in effects (core effectTable): offered after casting a spell or using a feature of the same name.
let effectOffer = [];
function tableEffects(name) {
  let key = (name || '').trim().toLowerCase();
  if (key === 'rages') key = 'rage';
  return ((sheet && sheet.effectTable) || []).filter(e => { const n = e.name.toLowerCase(); return n === key || (key === 'enlarge/reduce' && (n === 'enlarge' || n === 'reduce')); });
}
function offerFor(action) {
  const c = sheet && sheet.character;
  if (!c) return;
  let name = '';
  if (action.op === 'cast' && c.spells[action.index]) name = c.spells[action.index].name;
  else if (action.op === 'resource' && c.resources[action.index] && action.used > c.resources[action.index].used) name = c.resources[action.index].name;
  const found = name ? tableEffects(name).filter(e => !(c.effects || []).some(x => x.name === e.name)) : [];
  if (found.length) effectOffer = found;
}
function applyOffer(i) { const e = effectOffer[i]; effectOffer = []; if (e) send({op:'addEffect', effect:e}); else render(); }
function offerHtml() {
  if (!effectOffer.length) return '';
  return '<div class="card small">' + effectOffer.map((e, i) => '<button onclick="applyOffer(' + i + ')" title="' + esc(effectText(e)) + '">Apply ' + esc(e.name) + '</button> ').join('') +
    '<button class="link muted" onclick="effectOffer=[];render()">Not now</button></div>';
}
function addTableEffect(sel) {
  const e = ((sheet && sheet.effectTable) || [])[+sel.value];
  sel.value = '';
  if (e) send({op:'addEffect', effect:e});
}

const EXH14 = ['Disadvantage on ability checks', 'Speed halved', 'Disadvantage on attack rolls and saving throws', 'Hit point maximum halved', 'Speed reduced to 0'];
// What each exhaustion level does in the character's edition, the current level highlighted.
function exhaustionLevels(c) {
  const n = c.exhaustion || 0;
  const rows = [];
  for (let l = 1; l <= 6; l++)
    rows.push(l === 6 ? 'Death' : c.edition === 2024 ? '−' + 2 * l + ' to d20 tests (checks, attacks, saves); speed −' + 5 * l + ' ft.'
                                 : EXH14[l - 1] + (l > 1 ? ' (plus the levels above)' : ''));
  let h = '<p>' + (c.edition === 2024 ? 'Exhaustion (2024 rules): the effects grow with each level.' : 'Exhaustion (2014 rules): each level adds its effect to the ones before.') +
          ' Finishing a long rest removes one level' + (c.edition === 2024 ? '' : ' (if you have eaten and drunk)') + '.</p><table><tr><th>Level</th><th>Effect</th></tr>';
  rows.forEach((r, i) => h += '<tr' + (i + 1 === n ? ' style="background:var(--accent);color:var(--onaccent);font-weight:600"' : i + 1 < n && c.edition !== 2024 ? ' style="font-weight:600"' : '') +
                         '><td>' + (i + 1) + '</td><td>' + esc(r) + '</td></tr>');
  h += '</table>';
  h += n ? '<p>You have <b>' + n + '</b> level' + (n > 1 ? 's' : '') + ' of exhaustion.</p>' : '<p class="muted">You are not exhausted.</p>';
  if (own) h += '<div class="row"><button ' + (n ? '' : 'disabled ') + 'onclick="send({op:\'exhaustion\', level:' + (n - 1) + '})">− Remove a level</button>' +
                '<button ' + (n >= 6 ? 'disabled ' : '') + 'onclick="send({op:\'exhaustion\', level:' + (n + 1) + '})">+ Add a level</button></div>';
  return h;
}
function exhaustionText(c) {
  const n = c.exhaustion || 0;
  if (n >= 6) return 'Exhaustion 6: death.';
  return c.edition === 2024 ? 'Exhaustion ' + n + ': -' + 2 * n + ' to d20 tests, speed -' + 5 * n + ' ft.' : 'Exhaustion ' + n + ': ' + EXH14.slice(0, n).join('; ') + '.';
}
function concSave() {
  const c = sheet.character, d = derive(c);
  roll('1d20' + (d.saves[2] ? sign(d.saves[2]) : ''), 'Concentration (DC ' + concCheck.dc + ')');
  concCheck = null; render();
}
function concLost() { concCheck = null; send({op:'concentrate', name:''}); }

function numbers(c, d) {
  let h = '<div class="tiles">' +
    '<div class="tile static shield" onclick="showDetails(\'rule\', \'Armor Class\')"' + (acNow(c) !== c.armorClass ? ' title="AC ' + c.armorClass + ' without effects"' : '') + '><div class="k">AC</div><div class="v">' + acNow(c) + '</div></div>' +
    '<div class="tile" onclick="check(' + d.initiative + ', \'Initiative\')"><div class="k info" title="Details" onclick="event.stopPropagation(); showDetails(\'rule\', \'Initiative\')">Initiative</div><div class="v">' + sign(d.initiative) + '</div></div>' +
    '<div class="tile static" onclick="showDetails(\'rule\', \'Speed\')"><div class="k">Speed</div><div class="v">' + speedNow(c) + '</div><div class="s"' + (speedNow(c) !== c.speed ? ' title="Exhaustion and effects: ' + c.speed + ' ft. normally">ft. *' : '>ft.') + '</div></div>' +
    '<div class="tile static" onclick="showDetails(\'rule\', \'Proficiency Bonus\')"><div class="k">Proficiency</div><div class="v">' + sign(d.proficiency) + '</div></div>' +
    '<div class="tile static" onclick="showDetails(\'rule\', \'Passive Perception\')"><div class="k">Passive Perc.</div><div class="v">' + d.passivePerception + '</div></div>' +
    '<div class="tile static" onclick="showDetails(\'rule\', \'Skill:Insight\')"><div class="k">Passive Insight</div><div class="v">' + (10 + d.skills[6].bonus) + '</div></div>' +
    '<div class="tile static" onclick="showDetails(\'rule\', \'Skill:Investigation\')"><div class="k">Passive Invest.</div><div class="v">' + (10 + d.skills[8].bonus) + '</div></div></div>';
  // While advantage or disadvantage is on (set in the Dice sidebar), a reminder that clears it.
  h += '<h2>Abilities' + (mode ? ' <button class="badge" title="d20 rolls from the sheet use this. Click for normal rolls." onclick="setMode(0)">' +
       (mode === 1 ? 'Advantage' : 'Disadvantage') + ' ×</button>' : '') + '</h2><div class="tiles abil">';
  for (let i = 0; i < 6; i++)
    h += '<div class="tile" onclick="check(' + d.modifiers[i] + ', \'' + ABIL[i] + ' check\')"><div class="k info" title="Details" onclick="event.stopPropagation(); showDetails(\'rule\', \'Ability:' + ABIL[i] + '\')">' + ABIL[i] + '</div><div class="v">' +
         sign(d.modifiers[i]) + '</div><div class="s"' + (scoresNow(c)[i] !== c.abilities[i] ? ' title="' + c.abilities[i] + ' without items and effects"' : '') + '>' + scoresNow(c)[i] + '</div></div>';
  h += '</div><div class="card saves"><h2 style="margin-top:0">Saving throws</h2><div class="savegrid">';
  for (let i = 0; i < 6; i++)
    h += '<button class="save' + (c.saveProficient[i] ? ' p' : '') + '" onclick="saveThrow(' + i + ', ' + d.saves[i] + ')"><span class="dot"></span><span class="lbl" title="Details" onclick="event.stopPropagation(); showDetails(\'rule\', \'Save:' + ABIL[i] + '\')">' +
         ABIL[i] + '</span> <b>' + sign(d.saves[i]) + '</b></button>';
  h += '</div>' + (c.saveNotes || []).map(n => '<div class="small" style="margin-top:4px">🛡 ' + esc(n) + '</div>').join('') + '</div><h2>Skills</h2><div class="skills">';
  for (const s of d.skills)
    h += '<div class="skill' + (s.level ? ' p' : '') + '"><span><span class="mark">' + (s.level === 2 ? '★' : s.level === 1 ? '●' : '') + '</span><span class="nm" title="Details" onclick=\'showDetails("rule", ' + esc(JSON.stringify('Skill:' + s.name)) + ')\'>' + esc(s.name) +
         '</span></span><button class="bonus" onclick=\'check(' + s.bonus + ', ' + esc(JSON.stringify(s.name)) + ')\'>' + sign(s.bonus) + '</button></div>';
  return h + '</div>' + proficiencies(c);
}
// Theme: '' follows the device, else 'light' or 'dark'.
let theme = '';
try { theme = localStorage.getItem('theme') || ''; } catch (e) {}
function applyTheme() { document.documentElement.classList.toggle('light', theme === 'light'); document.documentElement.classList.toggle('dark', theme === 'dark'); }
function setTheme(t) { theme = t; try { localStorage.setItem('theme', t); } catch (e) {} applyTheme(); render(); }
applyTheme();
function setMode(m) { mode = m; render(); }
// The theme icon in the sheet header: auto (follows the device) -> light -> dark.
function themeButton() {
  const next = theme === '' ? 'light' : theme === 'light' ? 'dark' : '';
  const icon = theme === 'light' ? '☀' : theme === 'dark' ? '☾' : '◐';
  const now = theme === 'light' ? 'Light' : theme === 'dark' ? 'Dark' : 'Auto (follows your device)';
  return '<button class="link themebtn" title="Theme: ' + now + '. Click to change." onclick="setTheme(\'' + next + '\')">' + icon + '</button>';
}
function setTaleSpire(on) { taleSpire = on; try { localStorage.setItem(inSymbiote ? 'taleSpireTray' : 'taleSpire', on ? '1' : '0'); } catch (e) {} }

let actFilter = 0;
// Manage custom, like D&D Beyond: add an action, attack, item or spell to this sheet only (no homebrew).
let customOpen = false, customKind = 'action';
function customPanel(c) {
  const kinds = [['action', 'Action'], ['attack', 'Attack'], ['item', 'Item'], ['spell', 'Spell']];
  const f = (id, label, attrs) => '<label class="small">' + label + '<br><input id="cu_' + id + '" ' + (attrs || '') + '></label>';
  let h = '<div class="card"><div class="row"><span class="seg">' + kinds.map(([k, n]) => '<button class="' + (customKind === k ? 'on' : '') + '" onclick="customKind = \'' + k + '\'; render()">' + n + '</button>').join('') + '</span></div><div class="row" style="margin-top:6px;flex-wrap:wrap">' +
    f('name', 'Name', 'class="grow" maxlength="120"');
  if (customKind === 'action')
    h += '<label class="small">Takes<br><select id="cu_act"><option value="1">Action</option><option value="2">Bonus action</option><option value="3">Reaction</option><option value="0">Other</option></select></label>' +
         f('uses', 'Uses (0 = unlimited)', 'type="number" min="0" max="99" value="0" style="width:6em"') +
         '<label class="small"><br><input type="checkbox" id="cu_short"> Back on a short rest</label>';
  else if (customKind === 'attack')
    h += f('hit', 'Hit / DC', 'placeholder="+5 or DC 13 DEX" style="width:9em"') + f('dmg', 'Damage', 'placeholder="1d8+3 slashing"') + f('range', 'Range', 'placeholder="5 ft." style="width:7em"');
  else if (customKind === 'item')
    h += f('qty', 'Quantity', 'type="number" min="0" value="1" style="width:5em"') + f('wt', 'Weight (lb)', 'type="number" min="0" step="0.1" value="0" style="width:6em"');
  else
    h += '<label class="small">Level<br><select id="cu_lvl">' + [0, 1, 2, 3, 4, 5, 6, 7, 8, 9].map(l => '<option value="' + l + '">' + (l ? ORD(l) : 'Cantrip') + '</option>').join('') + '</select></label>';
  h += '</div><textarea id="cu_text" rows="2" style="width:100%;margin-top:6px" placeholder="' + (customKind === 'attack' ? 'Notes' : 'Description') + '"></textarea>' +
       '<div class="row"><button class="primary" onclick="addCustom()">Add ' + customKind + '</button></div>';
  const mine = c.features.map((x, i) => [x, i]).filter(([x]) => x.source === 'Custom');
  if (mine.length || c.attacks.length) {
    h += '<div class="muted small" style="margin-top:8px">ON THIS SHEET</div>';
    for (const [x, i] of mine) h += '<div class="row small"><span class="grow">' + esc(x.name) + ' <span class="muted">custom action</span></span><button class="link muted" title="Remove" onclick=\'if (confirm("Remove " + ' + esc(JSON.stringify(x.name)) + ' + "?")) send({op:"removeCustom", kind:"action", index:' + i + '})\'>×</button></div>';
    c.attacks.forEach((a, i) => h += '<div class="row small"><span class="grow">' + esc(a.name) + ' <span class="muted">attack</span></span><button class="link muted" title="Remove" onclick=\'if (confirm("Remove " + ' + esc(JSON.stringify(a.name)) + ' + "?")) send({op:"removeCustom", kind:"attack", index:' + i + '})\'>×</button></div>');
    h += '<div class="muted small">Custom items and spells are removed from the Inventory and Spells tabs.</div>';
  }
  return h + '</div>';
}
function addCustom() {
  const v = id => { const el = document.getElementById('cu_' + id); return el ? el.value.trim() : ''; };
  const name = v('name');
  if (!name) { showError('Give it a name.'); return; }
  const op = {op:'addCustom', kind:customKind, name, text:v('text')};
  if (customKind === 'action') Object.assign(op, {activation:+v('act'), uses:Math.max(0, Math.floor(+v('uses') || 0)), shortRest:document.getElementById('cu_short').checked});
  else if (customKind === 'attack') Object.assign(op, {toHit:v('hit'), damage:v('dmg'), range:v('range'), notes:v('text')});
  else if (customKind === 'item') Object.assign(op, {quantity:Math.max(0, Math.floor(+v('qty') || 0)), weight:Math.max(0, +v('wt') || 0)});
  else op.level = +v('lvl');
  document.getElementById('cu_name').value = '';
  send(op);
}
try { actFilter = parseInt(localStorage.getItem('actFilter') || '0', 10) || 0; } catch (e) {}
const ACT_CHIPS = ['All', 'Attack', 'Action', 'Bonus action', 'Reaction', 'Other', 'Limited use'];
const STANDARD = [['Attack', 'Make a weapon or unarmed attack.'], ['Dash', 'Move up to your speed again this turn.'],
  ['Disengage', 'Moving doesn\'t provoke opportunity attacks this turn.'],
  ['Dodge', 'Attacks against you have disadvantage and you have advantage on DEX saves until your next turn.'],
  ['Help', 'Give an ally advantage on their next check or attack.'], ['Hide', 'Make a DEX (Stealth) check to hide.'],
  ['Ready', 'Choose an action and a trigger; use your reaction to take it when the trigger happens.'],
  ['Search', 'Make a WIS (Perception) or INT (Investigation) check.']];
const STANDARD_2014 = [['Use an Object', 'Use an object that needs an action.']];
const STANDARD_2024 = [['Influence', 'Make a CHA or WIS check to sway a creature.'], ['Magic', 'Cast a spell, use a magic item or a magical feature.'],
  ['Study', 'Make an INT check to recall or work out something.'], ['Utilize', 'Use an object that needs an action.']];
function setActFilter(i) { actFilter = i; try { localStorage.setItem('actFilter', i); } catch (e) {} render(); }
// Companions (and Wild Shape) on the page: HP, conditions, attacks rolled by the DM's app without the
// character's effects (an attack at the chosen target is still checked against its AC).
function rollCompanion(formula, label) { send(Object.assign({op:'roll', formula, label, taleSpire, companion:true}, targetFor(label))); }
function companionHp(i, delta) {
  const m = sheet.character.companions[i];
  let hp = m.hp, temp = m.tempHp || 0;
  if (delta < 0) { const t = Math.min(temp, -delta); temp -= t; hp = Math.max(0, hp + delta + t); } else hp = Math.min(m.maxHp, hp + delta);
  send({op:'companionHp', index:i, hp, tempHp:temp});
}
function companions(c) {
  let h = '';
  const shapes = (sheet && sheet.wildShapes) || [];
  if (c.wildShape) {
    const w = c.wildShape;
    h += '<h2>🐾 Wild Shape: ' + esc(w.name) + '</h2><p class="small">AC ' + w.armorClass + ' · ' + esc(w.speed) + ' · STR ' + w.physical[0] + ' DEX ' + w.physical[1] + ' CON ' + w.physical[2] +
         (w.ownHp ? ' · form HP ' + w.hp + ' / ' + w.maxHp : '') + '</p>' + (own ? '<button onclick="send({op:\'wildShape\', end:true})">Revert</button>' : '');
  } else if (own && shapes.length) {
    h += '<h2>Wild Shape</h2><select onchange="if (this.value !== \'\') send({op:\'wildShape\', form:sheet.wildShapes[+this.value]}); this.value=\'\'"><option value="">Turn into…</option>' +
         shapes.map((w, i) => '<option value="' + i + '">' + esc(w.name) + ' (AC ' + w.armorClass + ', ' + w.maxHp + ' HP, ' + esc(w.speed) + ')</option>').join('') + '</select>';
  }
  (c.companions || []).forEach((m, i) => {
    const mod = s => Math.floor((s - 10) / 2), who = m.name + ': ';
    h += '<h2>' + esc(m.name) + ' <span class="muted small">' + esc(m.kind) + ' · AC ' + m.armorClass + ' · ' + esc(m.speed) + '</span></h2>' +
         '<div class="row"><b>' + m.hp + ' / ' + m.maxHp + ' HP</b>' + (m.tempHp ? ' <span class="muted">+' + m.tempHp + ' temp</span>' : '') +
         (own ? [-5, -1, 1, 5].map(d => '<button onclick="companionHp(' + i + ', ' + d + ')">' + (d > 0 ? '+' : '−') + Math.abs(d) + '</button>').join('') : '') + '</div>' +
         '<div class="row small">' + ABBR.map((n, k) => '<button class="link" onclick=\'rollCompanion(d20(' + mod(m.abilities[k]) + '), ' + esc(JSON.stringify(who + n + ' check')) + ')\'>' + n + ' ' + m.abilities[k] + ' (' + sign(mod(m.abilities[k])) + ')</button>').join(' ') + '</div>';
    h += '<div class="row">' + (m.conditions || []).map(x => '<span class="chip">' + esc(x) + (own ? '<button class="edit" onclick=\'send({op:"companionCondition", index:' + i + ', name:' + esc(JSON.stringify(x)) + ', add:false})\'>×</button>' : '') + '</span>').join('') +
         (own ? '<select class="edit" onchange="if (this.value) send({op:\'companionCondition\', index:' + i + ', name:this.value, add:true}); this.value=\'\'"><option value="">+ Condition</option>' +
           CONDITIONS.filter(x => !(m.conditions || []).includes(x)).map(x => '<option>' + x + '</option>').join('') + '</select>' : '') + '</div>';
    if (m.attacks.length) {
      h += '<table>';
      for (const a of m.attacks) {
        const hit = /^[+-]\d+$/.test((a.toHit || '').trim()) ? parseInt(a.toHit, 10) : null, dmg = damageFormula(a.damage);
        h += '<tr><td>' + esc(a.name) + '</td><td>' + (hit !== null ? '<button class="box" onclick=\'rollCompanion(d20(' + hit + '), ' + esc(JSON.stringify(who + a.name + ' attack')) + ')\'>' + sign(hit) + '</button>' : esc(a.toHit)) + '</td><td>' +
             (dmg ? '<button class="box" onclick=\'rollCompanion(' + esc(JSON.stringify(dmg)) + ', ' + esc(JSON.stringify(who + a.name + ' damage')) + ')\'>' + esc(a.damage) + '</button>' : esc(a.damage)) + '</td><td class="muted wide">' + esc(a.range) + '</td></tr>';
      }
      h += '</table>';
    }
    if (m.notes) h += '<details class="item"><summary class="small">Traits and notes</summary><div class="pre small">' + esc(m.notes) + '</div></details>';
  });
  if (!h) h = '<p class="muted">No companions. The DM or your sheet\'s edit mode in the app adds them.</p>';
  return h;
}
function rollBox(formula, label, text) {
  return '<button class="box" onclick=\'roll(' + esc(JSON.stringify(formula)) + ', ' + esc(JSON.stringify(label)) + ')\'>' + esc(text) + '</button>';
}
function checkBox(bonus, label) {
  return '<button class="box" onclick=\'check(' + bonus + ', ' + esc(JSON.stringify(label)) + ')\'>' + sign(bonus) + '</button>';
}
function detailsCard(id, title, sub, body) {
  return '<details class="item" ' + (open.has(id) ? 'open' : '') + ' ontoggle=\'toggle(this, ' + esc(JSON.stringify(id)) + ')\'><summary>' + esc(title) +
         (sub ? ' <span class="muted small">' + esc(sub) + '</span>' : '') + '</summary>' + body + '</details>';
}
// The Hit / DC and Effect boxes of a spell.
// Upcasting and cantrip scaling (core scaledSpellDice): the last slot level each spell was cast at.
let castAt = {};
function scaledDice(s, castLevel, charLevel) {
  const m = /(\d+)d(\d+)/.exec(s.dice || '');
  if (!m) return s.dice || '';
  const count = +m[1], faces = +m[2];
  let extra = 0;
  if (s.level === 0 && s.cantripScale) extra = count * ((charLevel >= 5) + (charLevel >= 11) + (charLevel >= 17));
  else if (s.level > 0 && castLevel > s.level && s.perSlot) {
    const p = /(\d+)d(\d+)/.exec(s.perSlot);
    if (p && +p[2] === faces) extra = +p[1] * (castLevel - s.level);
    else if (p) return s.dice + '+' + (+p[1] * (castLevel - s.level)) + 'd' + p[2];
  }
  return extra ? s.dice.slice(0, m.index) + (count + extra) + 'd' + faces + s.dice.slice(m.index + m[0].length) : s.dice;
}
function spellBoxes(s, d) {
  const hit = s.attack ? checkBox(d.spellAttack, s.name + ' attack') : s.save ? '<span class="box static">' + esc(s.save) + ' ' + d.spellDc + '</span>' : '';
  const at = castAt[s.name] || s.level, dice = scaledDice(s, at, d.level);
  const label = s.name + (s.level > 0 && at > s.level ? ' (level ' + at + ')' : '');
  return [hit, dice ? rollBox(dice, label, dice) + (s.level > 0 && at > s.level ? '<div class="muted small">at level ' + at + '</div>' : '') : ''];
}

// The resource (limited uses) that goes with a feature, by name: "Channel Divinity" ~ "Channel Divinity: ...".
function featureResource(c, x) {
  const n = (x.name || '').toLowerCase().trim();
  if (n.length < 3) return -1;
  return c.resources.findIndex(r => { const m = (r.name || '').toLowerCase().trim(); return m && (m === n || (m.length >= 4 && (n.startsWith(m) || m.startsWith(n)))); });
}
// A feature's first sentence, as plain text, for the one-line summary.
function shortText(t) {
  const plain = String(t || '').replace(/\|[^\n]*\|/g, ' ').replace(/[*_#>`]/g, '').replace(/\s+/g, ' ').trim();
  const m = plain.match(/^.{20,}?[.!?](\s|$)/);
  const one = m ? m[0].trim() : plain;
  return one.length > 160 ? one.slice(0, 157) + '…' : one;
}
function actions(c) {
  const f = actFilter, d = derive(c);
  let h = '<div class="shown chips">' + ACT_CHIPS.map((n, i) => '<button class="' + (f === i ? 'on' : '') + '" onclick="setActFilter(' + i + ')">' + n + '</button>').join('') +
    (own ? ' <button class="' + (customOpen ? 'on' : '') + '" title="Add your own action, attack, item or spell to this sheet" onclick="customOpen = !customOpen; render()">Manage custom</button>' : '') + '</div>';
  if (own && customOpen) h += customPanel(c);
  if (c.wildShape && (f === 0 || f === 1) && c.wildShape.attacks.length) {
    h += targetPicker() + '<h2>🐾 ' + esc(c.wildShape.name) + '</h2><table>';
    for (const a of c.wildShape.attacks) {
      const hit = /^[+-]\d+$/.test((a.toHit || '').trim()) ? parseInt(a.toHit, 10) : null, dmg = damageFormula(a.damage);
      h += '<tr><td>' + esc(a.name) + '</td><td>' + (hit !== null ? checkBox(hit, a.name + ' attack') : esc(a.toHit)) + '</td><td>' +
           (dmg ? rollBox(dmg, a.name + ' damage', a.damage) : esc(a.damage)) + '</td><td class="muted wide">' + esc(a.range) + '</td></tr>';
    }
    h += '</table>';
  }
  // The attack table, D&D Beyond style: weapons and the ready spells that hit or force a save. The
  // Action / Bonus action / Reaction filters show the rows that take that action.
  const want = f === 0 || f === 1 ? null : f >= 2 && f <= 4 ? f - 1 : -1;
  const attackSpells = c.spells.map((x, i) => [x, i]).filter(([x]) => spellReady(c, x) && (x.attack || x.save) && x.dice &&
                                                              (want === null || x.activation === want));
  const weapons = want === null || want === 1 ? c.attacks : [];
  if (want !== -1 && (weapons.length || attackSpells.length)) {
    if (!c.wildShape) h += targetPicker();
    h += '<table class="attacks"><tr><th>Attack</th><th class="wide">Range</th><th>Hit / DC</th><th>Damage</th><th class="wide">Notes</th></tr>';
    for (const a of weapons) {
      const hit = /^[+-]\d+$/.test((a.toHit || '').trim()) ? parseInt(a.toHit, 10) : null;
      const dmg = damageFormula(a.damage);
      const ammo = c.trackAmmo && usesAmmo(a) ? ammoFor(c, a) : null;
      let ammoLine = '';
      if (ammo !== null) {
        const it = c.items[ammo];
        ammoLine = ammo < 0 ? '<div class="small" style="color:var(--bad)">No ammunition in the inventory</div>'
          : '<div class="small' + (it.quantity ? ' muted"' : '" style="color:var(--bad)"') + '>' + esc(it.name) + ': ' + it.quantity + ' left' +
            (it.spent ? ' <button class="link" onclick="send({op:\'ammo\', index:' + ammo + ', delta:1})">Undo</button>' : '') + '</div>';
      }
      const hitBox = hit === null ? esc(a.toHit) : ammo !== null && ammo >= 0
        ? '<button class="box" onclick=\'check(' + hit + ', ' + esc(JSON.stringify(a.name + ' attack')) + '); send({op:"ammo", index:' + ammo + ', delta:-1})\'>' + sign(hit) + '</button>'
        : checkBox(hit, a.name + ' attack');
      h += '<tr><td><button class="nm" onclick=\'showDetails("attack", ' + esc(JSON.stringify(a.name)) + ')\'>' + esc(a.name) + '</button>' + (/^DC/.test(a.toHit || '') ? '' : '<div class="muted small">Weapon' + (attackMastery(c, a) ? ' · <span title="' + esc(MASTERY_RULES[attackMastery(c, a)]) + '">Mastery: ' + attackMastery(c, a) + '</span>' : '') + '</div>') + ammoLine + '</td><td class="muted small wide">' + esc(a.range) + '</td><td>' +
           hitBox + '</td><td>' + (dmg ? rollBox(dmg, a.name + ' damage', a.damage) + critButton(a.name, dmg) : esc(a.damage)) +
           '</td><td class="muted small wide">' + esc(a.notes || '') + '</td></tr>';
    }
    for (const [x, i] of attackSpells) {
      const [hit, eff] = spellBoxes(x, d);
      const time = ['', '', 'Bonus action', 'Reaction'][x.activation] || '';
      h += '<tr><td><button class="nm" onclick=\'showDetails("spell", ' + esc(JSON.stringify(x.name)) + ', ' + spellEd(c, x) + ')\'>' + esc(x.name) + '</button><div class="muted small">' + (x.level ? ORD(x.level) + ' level' : 'Cantrip') + '</div></td><td class="muted small wide">' + esc(x.range || '') +
           '</td><td>' + hit + '</td><td>' + eff + '</td><td class="muted small wide">' + [time, x.concentration ? 'Concentration' : ''].filter(Boolean).join(', ') +
           ' ' + castControl(c, x, i) + '</td></tr>';
    }
    h += '</table>';
  } else if (f === 1) h += '<p class="muted">No attacks.</p>';
  // Sections hold features only (spells live in the attack table and the Spells tab): a short line each,
  // the full text on a click, and the uses as pips when a limited-use resource goes with it.
  const used = new Set();
  const card = (x, i) => {
    const r = featureResource(c, x);
    if (r >= 0) used.add(r);
    const res = r >= 0 ? c.resources[r] : null;
    return '<div class="item act"><button class="nm" style="font-weight:600" onclick=\'showDetails("feature", ' + esc(JSON.stringify(x.name)) + ')\'>' + esc(x.name) + '</button>' +
           (res ? ' <span class="row" style="display:inline-flex">' + pips(res.max, res.used, {op:'resource', index:r}) + '</span> <span class="muted small">' + (res.shortRest ? 'short rest' : 'long rest') + '</span>' : '') +
           '<div class="muted small">' + esc(shortText(x.text)) + '</div></div>';
  };
  for (const [id, kind, title] of [[2, 1, 'Actions'], [3, 2, 'Bonus actions'], [4, 3, 'Reactions']]) {
    if (f !== 0 && f !== id) continue;
    const feats = c.features.map((x, i) => [x, i]).filter(([x]) => x.activation === kind);
    if (!feats.length && kind === 2) { if (f === id) h += '<p class="muted">No bonus actions.</p>'; continue; }
    h += '<h2>' + title + '</h2>';
    for (const [x, i] of feats) h += card(x, i);
    if (kind === 1) {
      const list = STANDARD.concat(c.edition === 2024 ? STANDARD_2024 : STANDARD_2014);
      h += '<div class="item small"><b>Actions in combat</b> <span class="muted">' + list.map(([n]) => esc(n)).join(', ') + '</span></div>';
    }
    if (kind === 3) h += '<div class="item small"><b>Opportunity Attack</b> <span class="muted">When a creature you can see leaves your reach, make one melee attack against it.</span></div>';
  }
  // Other: limited-use features with no action of their own, custom actions, and the saved rolls.
  if (f === 0 || f === 5) {
    const others = c.features.map((x, i) => [x, i]).filter(([x]) => !x.activation && (featureResource(c, x) >= 0 || x.source === 'Custom'));
    if (others.length || c.customRolls.length) {
      h += '<h2>Other</h2>';
      for (const [x, i] of others) h += card(x, i);
      for (const r of c.customRolls) h += '<div class="row item"><span class="grow">' + esc(r.name) + '</span>' + rollBox(r.formula, r.name, r.formula) + '</div>';
    } else if (f === 5) h += '<p class="muted">Nothing else. Save rolls in the Dice sidebar.</p>';
  }
  if (f === 6) {
    const feats = c.features.map((x, i) => [x, i]).filter(([x]) => featureResource(c, x) >= 0);
    for (const [x, i] of feats) h += card(x, i);
    c.resources.forEach((r, i) => {
      if (used.has(i)) return;
      h += '<div class="row item"><span class="grow"><b>' + esc(r.name) + '</b> <span class="muted small">' + (r.shortRest ? 'short rest' : 'long rest') + '</span></span>' +
           pips(r.max, r.used, {op:'resource', index:i}) + '</div>';
    });
    if (!c.resources.length) h += '<p class="muted">No limited-use features.</p>';
  }
  return h;
}
function maxHpChange() {
  const c = sheet.character;
  const v = prompt('Temporary change to max HP (Aid: 5, a reduction: -8, 0 to end it). A long rest ends it.', String(c.maxHpChange || 0));
  if (v === null || v.trim() === '' || isNaN(parseInt(v, 10))) return;
  send({op:'maxHpChange', value:parseInt(v, 10)});
}
function resetHitDice() {
  sheet.character.classes.forEach((k, i) => { if (k.hitDiceUsed > 0) send({op:'hitDice', index:i, used:0}); });
}

// A spell's slotless casts: its own uses or a linked resource's ({left, max, name}); null = unlimited.
function spellPool(c, s) {
  if (s.uses > 0) return {left: s.uses - s.used, max: s.uses, name: ''};
  const r = s.resource && c.resources.find(x => x.name === s.resource);
  return r ? {left: r.max - r.used, max: r.max, name: r.name} : null;
}
function castControl(c, s, i) {
  if (!own) return '';
  const conc = s.concentration ? ', concentration:true' : '';
  if (s.level === 0) return '<button onclick="send({op:\'cast\', index:' + i + ', level:0' + conc + '})">Cast</button>';
  let options = '';
  for (let l = s.level; l <= 9; l++) {
    const left = (c.slotsMax[l - 1] - c.slotsUsed[l - 1]) + (c.pactLevel === l ? c.pactSlots - c.pactUsed : 0);
    if (c.slotsMax[l - 1] > 0 || c.pactLevel === l) options += '<option value="' + l + '"' + (left > 0 ? '' : ' disabled') + '>Level ' + l + ' (' + left + ' left)</option>';
  }
  const pool = spellPool(c, s), free = 'send({op:\'cast\', index:' + i + ', level:' + s.level + ', free:true' + conc + '})';
  let h = '';
  if (s.uses > 0) h += '<span class="row" title="Uses without a slot, back on a ' + (s.shortRest ? 'short' : 'long') + ' rest">' + pips(s.uses, s.used, {op:'spellUses', index:i}) + '</span> ';
  else if (pool) h += '<span class="muted small" title="Casts without a slot spend from this">' + esc(pool.name) + ' ' + pool.left + '/' + pool.max + '</span> ';
  // No slots of its level or higher (a spell from a feat or species): cast it without one.
  if (!options) return h + '<button ' + (pool && pool.left <= 0 ? 'disabled ' : '') + 'title="Cast without a spell slot" onclick="' + free + '">Cast</button>';
  if (pool) options = '<option value="free"' + (pool.left > 0 ? '' : ' disabled') + '>Without a slot (' + pool.left + ' left)</option>' + options;
  return h + '<select onchange=\'if (this.value === "free") { castAt[' + esc(JSON.stringify(s.name)) + '] = 0; ' + free.replace(/'/g, '"') + '; } else if (this.value) { castAt[' + esc(JSON.stringify(s.name)) + '] = +this.value; send({op:"cast", index:' + i + ', level:+this.value' + conc + '}); } this.value=""\'><option value="">Cast</option>' + options + '</select>';
}
function toggleSpell(id) { if (open.has(id)) open.delete(id); else open.add(id); render(); }
// Manage spells, D&D Beyond style: a side panel with the slots, then per class the spells on the sheet
// (prepared / known / spellbook, with Unprepare or Delete) and the class list in both editions (2014
// spells tagged Legacy, with a 2014 / 2024 / Both filter) to Prepare, Learn or copy into a spellbook.
// Each row opens for the spell's details (spells.json, see core/level_up.h).
let manage = null; // {data, info, q, ed:'both'|'2014'|'2024', open:Set}
async function openManage() {
  details = null;
  manage = {data:null, info:{}, q:'', ed:'both', open:new Set(['sheet'])};
  render();
  const get = async f => { try { const r = await fetch(f, {cache:'no-store'}); if (r.ok) return await r.json(); } catch (e) {} return null; };
  const [data, info] = await Promise.all([get('levelup.json'), get('spells.json')]);
  if (manage) { manage.data = data || {classes:[], spells:{}}; manage.info = info || {}; render(); }
}
function closeManage() { manage = null; render(); }
// The details panel: what a clicked name means (a rule with this character's numbers, a spell, feature,
// item, attack or condition). It slides in from the right, full screen on phones.
let details = null; // {kind, name, ed}
function showDetails(kind, name, ed) {
  details = details && details.kind === kind && details.name === name && details.ed === (ed || 0) ? null : {kind, name, ed:ed || 0};
  if (details) manage = null;
  render();
}
function closeDetails() { details = null; render(); }
function detailsDrawer(c, d) {
  const k = details.kind, n = details.name;
  const title = n.replace(/^(Ability|Save|Skill):/, '');
  let h = '<div class="drawer" id="drawer"><div class="head"><h2>' + esc(title) + '</h2><button class="link" onclick="closeDetails()" title="Close">×</button></div><div class="small">';
  const strip = t => (t || '').replace(/^---[\s\S]*?\n---\s*/, '');
  if (k === 'rule') {
    h += md((sheet.rules || {})[n] || '');
    const i = ABIL.indexOf(n.split(':')[1]);
    let bonus = null, label = '';
    if (n === 'Initiative') { bonus = d.initiative; label = 'Initiative'; }
    else if (n.startsWith('Ability:') && i >= 0) { bonus = d.modifiers[i]; label = ABIL[i] + ' check'; }
    else if (n.startsWith('Save:') && i >= 0) { bonus = d.saves[i]; label = ABIL[i] + ' save'; }
    else if (n.startsWith('Skill:')) { const sk = d.skills.find(x => x.name === n.slice(6)); if (sk) { bonus = sk.bonus; label = sk.name; } }
    if (bonus !== null) h += '<p><button onclick=\'check(' + bonus + ', ' + esc(JSON.stringify(label)) + ')\'>🎲 Roll ' + esc(label) + ' ' + sign(bonus) + '</button></p>';
  } else if (k === 'spell') {
    const i = c.spells.findIndex(x => x.name === n && spellEd(c, x) === (details.ed || c.edition)), s = c.spells[i];
    if (s) {
      h += '<div class="muted">' + esc([s.level ? ORD(s.level) + ' level' : 'Cantrip', s.school, s.source, spellEd(c, s) === 2014 && c.edition === 2024 ? 'Legacy' : '',
                                        s.alwaysPrepared ? 'always prepared' : ''].filter(Boolean).join(' · ')) + '</div>' +
           '<div class="muted">' + esc([s.time, s.range, s.components].filter(Boolean).join(' · ')) + '</div>';
      const [hit, eff] = spellBoxes(s, d);
      h += '<div class="row" style="margin:6px 0">' + hit + eff + castControl(c, s, i) + '</div>';
      if (s.notes) h += '<p><b>Notes:</b> ' + esc(s.notes) + '</p>';
    }
    const t = strip(sheet.spellText[n]);
    h += t ? md(t) : '<p class="muted">No details available.</p>';
  } else if (k === 'feature') {
    const f = c.features.find(x => x.name === n);
    if (f) {
      if (f.source) h += '<div class="muted">' + esc(f.source) + '</div>';
      const r = featureResource(c, f);
      if (r >= 0) h += '<div class="row">' + pips(c.resources[r].max, c.resources[r].used, {op:'resource', index:r}) + '<span class="muted">' + (c.resources[r].shortRest ? 'short rest' : 'long rest') + '</span></div>';
      h += md(f.text);
    }
  } else if (k === 'attack') {
    const a = c.attacks.find(x => x.name === n);
    if (a) h += '<p>To hit <b>' + esc(a.toHit) + '</b> · Damage <b>' + esc(a.damage) + '</b>' + (a.range ? '<br><span class="muted">Range ' + esc(a.range) + '</span>' : '') + '</p>' +
                (a.notes ? '<p>' + esc(a.notes) + '</p>' : '') +
                (attackMastery(c, a) ? '<p><b>Mastery: ' + attackMastery(c, a) + '.</b> ' + esc(MASTERY_RULES[attackMastery(c, a)]) + '</p>' : '');
    const t = strip((sheet.itemText || {})[n]);
    if (t) h += md(t);
  } else if (k === 'item') {
    const it = (c.items || []).find(x => x.name === n);
    if (it) h += (itemLine(it) ? '<div class="muted"><i>' + esc(itemLine(it)) + '</i></div>' : '') +
                 '<p>Quantity ' + it.quantity + (it.weight ? ' · ' + it.weight + ' lb' : '') + (it.equipped ? ' · equipped' : '') + (it.attuned ? ' · attuned' : '') + '</p>' +
                 (it.properties ? '<p><b>Properties:</b> ' + esc(it.properties) + '</p>' : '') + (it.cost ? '<p><b>Cost:</b> ' + esc(it.cost) + '</p>' : '') +
                 (it.notes ? md(it.notes) : '');
    const t = it && it.description ? it.description : strip((sheet.itemText || {})[n]);
    h += t ? md(t) : (it && it.notes ? '' : '<p class="muted">No description for this item.</p>');
  } else if (k === 'infusion') {
    const info = (sheet.infusionList || []).find(o => o.name === n), x = (c.infusions || []).find(o => o.name === n);
    if (info) h += '<div class="muted">Artificer infusion' + (info.level ? ', level ' + info.level : '') + '</div>' + (info.item ? '<p><b>Item:</b> ' + esc(info.item) + '</p>' : '') +
                   (x && x.item ? '<p>In <b>' + esc(x.item) + '</b></p>' : '') + md(info.text || '');
    else h += '<p class="muted">No description for this infusion.</p>';
  } else if (k === 'exhaustion') {
    h += exhaustionLevels(c);
  } else if (k === 'condition') {
    const t = (sheet.conditionText || {})[n] || condText[n];
    h += t ? md(strip(t)) : '<p class="muted">No rules text.</p>';
  }
  return h + '</div></div>';
}
function manageRedraw() { const el = document.getElementById('manageList'); if (el) el.innerHTML = manageList(sheet.character); }
function manageToggle(id) { if (manage.open.has(id)) manage.open.delete(id); else manage.open.add(id); manageRedraw(); }
function manageEdition(ed) { manage.ed = ed; render(); }
const ORD = l => ['1st', '2nd', '3rd'][l - 1] || l + 'th';
function manageMaxLevel(c) {
  let top = c.pactSlots > 0 ? c.pactLevel : 0;
  for (let l = 1; l <= 9; l++) if (c.slotsMax[l - 1] > 0) top = Math.max(top, l);
  return top;
}
// How a class gets its spells, as on D&D Beyond: "prepared" (Cleric, Druid, Paladin, Artificer: prepare
// from the whole class list), "known" (Bard, Sorcerer, Warlock, Ranger: learn a set number; 2024 swaps
// one on level-up), "spellbook" (Wizard: learns two a level, prepares from the book), or "".
function spellStyle(name) {
  const n = (name || '').toLowerCase();
  if (['cleric', 'druid', 'paladin', 'artificer'].includes(n)) return 'prepared';
  if (['bard', 'sorcerer', 'warlock', 'ranger'].includes(n)) return 'known';
  if (n === 'wizard') return 'spellbook';
  return '';
}
// A spell's caster kind: by its class, or the only class. Known casters' spells are always ready.
function spellKind(c, s) { return spellStyle(s.source) || (c.classes.length === 1 ? spellStyle(c.classes[0].name) : ''); }
function spellReady(c, s) { return s.level === 0 || s.prepared || s.alwaysPrepared || spellKind(c, s) === 'known'; }
// Known casters: how many leveled spells they know at their level (2014 "known" table, 2024 prepared table).
function knownLimit(k, info) {
  const t = info && (info.known || (info.prepared && info.prepared.table));
  return Array.isArray(t) ? t[Math.min(k.level, t.length) - 1] || null : null;
}
function preparedLimit(c, k, info) {
  const rule = info && info.prepared;
  if (!rule) return null;
  if (rule.table) return rule.table[Math.min(k.level, rule.table.length) - 1] || null;
  const mod = derive(c).modifiers[KEYS.indexOf(rule.ability)] || 0;
  return Math.max(1, (rule.half ? Math.floor(k.level / 2) : k.level) + mod);
}
function manageDrawer(c) {
  let h = '<div class="drawer" id="drawer"><div class="head"><h2>Manage spells</h2><button class="link" onclick="closeManage()" title="Close">×</button></div>';
  let slots = '';
  for (let l = 1; l <= 9; l++) if (c.slotsMax[l - 1] > 0) slots += '<span class="chip">' + ORD(l) + ' ' + (c.slotsMax[l - 1] - c.slotsUsed[l - 1]) + '/' + c.slotsMax[l - 1] + '</span>';
  if (c.pactSlots > 0) slots += '<span class="chip">Pact ' + ORD(c.pactLevel) + ' ' + (c.pactSlots - c.pactUsed) + '/' + c.pactSlots + '</span>';
  if (slots) h += '<div class="row small" style="margin-top:6px"><span class="muted">Spell slots</span>' + slots + '</div>';
  if (!manage.data) return h + '<p class="muted">Loading the spell lists…</p></div>';
  h += '<div class="shown chips" style="margin-top:8px">' + [['both', 'Both editions'], ['2024', '2024'], ['2014', '2014 (Legacy)']].map(([k, n]) =>
         '<button class="' + (manage.ed === k ? 'on' : '') + '" onclick="manageEdition(\'' + k + '\')">' + n + '</button>').join('') + '</div>';
  h += '<input id="spellq" placeholder="Search spells" value="' + esc(manage.q) + '" oninput="manage.q = this.value; manageRedraw()">';
  return h + '<div id="manageList">' + manageList(c) + '</div></div>';
}
const spellEd = (c, s) => s.edition === 2014 || s.edition === 2024 ? s.edition : c.edition;
// One spell row: name (italic), level, Legacy for a 2014 spell; the action buttons; a chevron for details.
function manageRow(c, id, name, level, ed, buttons) {
  const isOpen = manage.open.has(id);
  let h = '<div class="mrow"><span class="grow"><i>' + esc(name) + '</i> <span class="muted small">(' + (level ? ORD(level) : 'Cantrip') + ')</span>' +
          (ed === 2014 ? ' <span class="legacy">· Legacy</span>' : '') + '</span>' + buttons +
          '<button class="link chev" title="Details" onclick=\'manageToggle(' + esc(JSON.stringify(id)) + ')\'>' + (isOpen ? '▴' : '▾') + '</button></div>';
  if (isOpen) {
    const i = manage.info[ed + '|' + name];
    if (i) h += '<div class="mdet small"><div class="muted">' + esc(i.s || '') + '</div><div class="muted">' +
                esc([i.t, i.r, i.d, i.c].filter(Boolean).join(' · ')) + '</div>' + md(i.x || '') + '</div>';
    else {
      const t = (sheet.spellText[name] || '').replace(/^---[\s\S]*?\n---\s*/, '');
      h += '<div class="mdet small">' + (t ? md(t) : '<span class="muted">No details available.</span>') + '</div>';
    }
  }
  return h;
}
function manageList(c) {
  const q = manage.q.trim().toLowerCase(), top = manageMaxLevel(c), single = c.classes.length === 1;
  const all = manage.data.spells || {}, keys = Object.keys(all);
  const listOf = (ed, cls) => { const k = keys.find(x => x.toLowerCase() === (ed + '|' + cls).toLowerCase()); return k ? all[k] : []; };
  const arg = j => esc(JSON.stringify(j)), hit = n => !q || n.toLowerCase().includes(q);
  const shownEd = ed => manage.ed === 'both' || manage.ed === String(ed);
  let h = '', any = false;
  const classNames = c.classes.map(k => k.name.toLowerCase());
  for (const k of c.classes) {
    const kind = spellStyle(k.name);
    // The class list in the chosen editions: 2024 spells and every 2014 spell (Legacy), like D&D Beyond.
    let list = [];
    if (shownEd(2024)) list = list.concat(listOf(2024, k.name).filter(x => !x[2]).map(x => [x[0], x[1], 2024]));
    if (shownEd(2014)) list = list.concat(listOf(2014, k.name).map(x => [x[0], x[1], 2014]));
    list.sort((a, b) => a[1] - b[1] || a[0].localeCompare(b[0]) || b[2] - a[2]);
    const mine = c.spells.map((s, i) => [s, i]).filter(([s]) => single ? !s.source || s.source.toLowerCase() === k.name.toLowerCase() || !classNames.length
                                                                       : (s.source || '').toLowerCase() === k.name.toLowerCase());
    if (!list.length && !mine.length) continue;
    any = true;
    const info = (manage.data.classes || []).find(x => x.name.toLowerCase() === k.name.toLowerCase() && x.edition === c.edition);
    const leveled = mine.filter(([s]) => s.level > 0 && !s.alwaysPrepared);
    const count = kind === 'known' ? leveled.length : leveled.filter(([s]) => s.prepared).length;
    const limit = kind === 'known' ? knownLimit(k, info) : preparedLimit(c, k, info);
    const over = limit != null && count > limit;
    h += '<h2 style="margin-top:14px">' + esc(k.name) + '</h2><div class="muted small">' +
         (kind === 'known' ? 'You know a set number of spells: learn new ones when you level up (you may swap one then).'
           : kind === 'spellbook' ? 'Copy spells into your spellbook, then prepare from it after a long rest.'
           : kind === 'prepared' ? 'Prepare any spell on your class list after a long rest.' : '') + (top ? ' Spells up to ' + ORD(top) + ' level.' : '') + '</div>';
    // The spells on the sheet.
    const title = (kind === 'known' ? 'Known spells' : kind === 'spellbook' ? 'Spellbook' : 'Prepared spells') + ' (' + count + (limit != null ? ' / ' + limit : '') + ')' +
                  (kind === 'spellbook' ? ' · ' + leveled.length + ' in the book' : '');
    h += '<details class="msec" ' + (manage.open.has('sheet:' + k.name) || manage.open.has('sheet') ? 'open' : '') + ' ontoggle="this.open ? manage.open.add(\'sheet:' + esc(k.name) + '\') : (manage.open.delete(\'sheet:' + esc(k.name) + '\'), manage.open.delete(\'sheet\'))">' +
         '<summary' + (over ? ' style="color:var(--warn)"' : '') + '>' + title + '</summary><div>';
    const sheetRows = mine.filter(([s]) => hit(s.name)).sort((a, b) => a[0].level - b[0].level || a[0].name.localeCompare(b[0].name));
    for (const [s] of sheetRows) {
      const ed = spellEd(c, s), who = {op:'removeSpell', name:s.name, edition:ed};
      let b;
      if (s.alwaysPrepared) b = '<span class="chip small">Always prepared</span>';
      else if (s.level === 0 || kind === 'known' || !kind) b = '<button class="un" onclick=\'send(' + arg(who) + ')\'>Delete</button>';
      else if (kind === 'spellbook') b = (s.prepared ? '<button class="on un" onclick=\'send(' + arg({op:'prepare', name:s.name, edition:ed, prepared:false}) + ')\'>Unprepare</button>'
                                                    : '<button onclick=\'send(' + arg({op:'prepare', name:s.name, edition:ed, prepared:true}) + ')\'>Prepare</button>') +
                                         '<button class="link muted" title="Remove from the spellbook" onclick=\'send(' + arg(who) + ')\'>×</button>';
      else b = '<button class="on un" onclick=\'send(' + arg(who) + ')\'>Unprepare</button>';
      h += manageRow(c, 'm:' + ed + '|' + s.name, s.name, s.level, ed, b);
    }
    if (!sheetRows.length) h += '<p class="muted small">None yet.</p>';
    h += '</div></details>';
    // The class list.
    if (list.length) {
      const addTitle = kind === 'known' ? 'Learn spells' : kind === 'spellbook' ? 'Add to the spellbook' : 'Prepare spells';
      h += '<details class="msec" ' + (manage.open.has('list:' + k.name) || q ? 'open' : '') + ' ontoggle="this.open ? manage.open.add(\'list:' + esc(k.name) + '\') : manage.open.delete(\'list:' + esc(k.name) + '\')">' +
           '<summary>' + addTitle + ' (' + esc(k.name) + ' list)</summary><div>';
      let level = -1, rows = 0;
      for (const [name, l, ed] of list) {
        if (l > top || !hit(name)) continue;
        if (l !== level) { level = l; h += '<div class="muted small" style="margin-top:8px">' + (l === 0 ? 'CANTRIPS' : ORD(l).toUpperCase() + ' LEVEL') + '</div>'; }
        const s = c.spells.find(x => x.name.toLowerCase() === name.toLowerCase() && spellEd(c, x) === ed);
        const add = (prepared, extra) => ({op:'prepare', name, level:l, source:k.name, edition:ed, prepared, ...extra});
        let b;
        if (s && s.alwaysPrepared) b = '<span class="chip small">Always prepared</span>';
        else if (s) b = kind === 'spellbook' && l > 0 && !s.prepared
          ? '<button onclick=\'send(' + arg(add(true)) + ')\'>Prepare</button>'
          : '<button class="on un" onclick=\'send(' + arg(kind === 'spellbook' && l > 0 ? {op:'prepare', name, edition:ed, prepared:false} : {op:'removeSpell', name, edition:ed}) + ')\'>' +
            (l === 0 || kind === 'known' ? 'Delete' : 'Unprepare') + '</button>';
        else if (l === 0 || kind === 'known' || !kind) b = '<button onclick=\'send(' + arg(add(true)) + ')\'>Learn</button>';
        else if (kind === 'spellbook') b = '<button onclick=\'send(' + arg(add(false, {spellbook:true})) + ')\' title="Copy it into your spellbook">+ Spellbook</button>';
        else b = '<button onclick=\'send(' + arg(add(true)) + ')\'>Prepare</button>';
        h += manageRow(c, 'l:' + k.name + '|' + ed + '|' + name, name, l, ed, b);
        rows++;
      }
      if (!rows) h += '<p class="muted small">No spells match.</p>';
      h += '</div></details>';
    }
  }
  // Spells from feats, species and items: not on a class list.
  const other = c.spells.filter(s => s.source && !classNames.includes(s.source.toLowerCase()) && hit(s.name));
  if (other.length) {
    h += '<details class="msec" open><summary>From features (' + other.length + ')</summary><div>';
    for (const s of other) {
      const ed = spellEd(c, s);
      h += manageRow(c, 'o:' + ed + '|' + s.name, s.name, s.level, ed,
                     (s.alwaysPrepared ? '<span class="chip small">Always prepared</span>' : '') + '<span class="muted small">' + esc(s.source) + '</span>');
    }
    h += '</div></details>';
  }
  if (!any && !other.length) h += '<p class="muted small">No class spell lists: the DM\'s app needs the 5etools data loaded, and a spellcasting class.</p>';
  return h;
}
function spells(c, d) {
  let h = own ? '<div class="row" style="justify-content:flex-end"><button onclick="openManage()">Manage spells</button></div>' : '';
  if (own && manage) h += manageDrawer(c);
  if (c.spellcastingAbility)
    h += '<div class="row"><span class="muted">Spell attack</span>' + checkBox(d.spellAttack, 'Spell attack') +
         '<span class="muted" style="margin-left:12px">Save DC</span><span class="box static">' + d.spellDc + '</span></div>';
  if (c.spells.length > 8) h += searchBox('spells', 'Search spells');
  return h + '<div id="tabList">' + spellList(c, d) + '</div>';
}
// Search on the long tabs: the list below the box redraws as you type (the box keeps focus).
const tabQ = {spells: '', features: ''};
function searchBox(tab, hint) {
  return '<div class="row"><input class="grow" placeholder="' + hint + '" value="' + esc(tabQ[tab]) + '" oninput="tabQ.' + tab + ' = this.value; ' +
         'document.getElementById(\'tabList\').innerHTML = ' + (tab === 'spells' ? 'spellList(sheet.character, derive(sheet.character))' : 'featureList(sheet.character)') + '"></div>';
}
function matches(q, ...texts) { q = q.trim().toLowerCase(); return !q || texts.some(t => (t || '').toLowerCase().includes(q)); }
function spellList(c, d) {
  let h = '';
  const sorted = c.spells.map((s, i) => [s, i]).filter(x => spellReady(c, x[0]) && matches(tabQ.spells, x[0].name)).sort((a, b) => a[0].level - b[0].level);
  const levels = new Set(sorted.map(x => x[0].level));
  if (!tabQ.spells) for (let l = 1; l <= 9; l++) if (c.slotsMax[l - 1] > 0 || (c.pactLevel === l && c.pactSlots > 0)) levels.add(l);
  for (const level of [...levels].sort((a, b) => a - b)) {
    h += '<div class="lvlhead"><h2>' + (level === 0 ? 'Cantrips' : 'Level ' + level) + '</h2>';
    if (level > 0 && c.slotsMax[level - 1] > 0) h += '<span class="row">' + pips(c.slotsMax[level - 1], c.slotsUsed[level - 1], {op:'slot', level}) + '</span>';
    if (level > 0 && c.pactLevel === level && c.pactSlots > 0) h += '<span class="row"><span class="muted small">Pact</span> ' + pips(c.pactSlots, c.pactUsed, {op:'pact'}) + '</span>';
    h += '</div>';
    const rows = sorted.filter(x => x[0].level === level);
    if (!rows.length) continue;
    h += '<table class="spells"><tr><th>Name</th><th class="wide">Time</th><th class="wide">Range</th><th>Hit / DC</th><th>Effect</th><th class="wide">Notes</th><th></th></tr>';
    for (const [s, i] of rows) {
      const id = 'spell:' + s.name, isOpen = open.has(id), text = (sheet.spellText[s.name] || '').replace(/^---[\s\S]*?\n---\s*/, '');
      const [hit, eff] = spellBoxes(s, d);
      h += '<tr><td><button class="link" onclick=\'showDetails("spell", ' + esc(JSON.stringify(s.name)) + ', ' + spellEd(c, s) + ')\'>' +
           esc(s.name) + '</button><div class="muted small">' + esc(s.school || s.source) + (spellEd(c, s) === 2014 && c.edition === 2024 ? ' · Legacy' : '') + spellBadges(s) + '</div></td>' +
           '<td class="muted small wide">' + esc(s.time || '') + '</td><td class="muted small wide">' + esc(s.range || '') + '</td><td>' + hit + '</td><td>' + eff + '</td><td class="muted small wide">' + esc([(s.duration || '').replace(/^Concentration, up to /, 'C, '), s.notes].filter(Boolean).join(' · ')) + '</td><td>' + castControl(c, s, i) + '</td></tr>';
      if (isOpen) h += '<tr><td colspan="7">' + (text ? '<div class="pre small">' + esc(text) + '</div>' : '<p class="muted small">No details available.</p>') + '</td></tr>';
    }
    h += '</table>';
  }
  if (!c.spells.length) h += '<p class="muted">No spells.</p>';
  else if (!sorted.length) h += '<p class="muted">No spells match.</p>';
  return h;
}
// Concentration and Ritual badges and the components (the material on hover / tap).
function spellBadges(s) {
  let h = '';
  if (s.concentration) h += ' <span class="badge" title="Concentration">C</span>';
  if (s.ritual) h += ' <span class="badge" title="Ritual: can be cast in 10 more minutes without a slot">R</span>';
  if (s.components) {
    const parts = s.components.split(', ').map(p => p[0]).filter(l => 'VSM'.includes(l) );
    const short = [...new Set(parts)].join(' ');
    if (short) h += ' <span class="comp" title="' + esc(s.components) + '" onclick="event.stopPropagation(); alert(this.title)">' + short + '</span>';
  }
  return h;
}
function toggle(el, id) { if (el.open) open.add(id); else open.delete(id); }

// Critical hits: after a natural 20 attack (your newest roll with it), its damage offers a crit roll
// by the campaign's rule (core critFormula / critDue).
function critFormula(f, double) {
  return f.replace(/(\d*)d(\d+)/g, (m, n, faces) => { n = n ? +n : 1; return double ? (2 * n) + 'd' + faces : (n * faces) + '+' + n + 'd' + faces; });
}
function critDue(name) {
  for (const r of (sheet.rolls || [])) {
    if (r.indexOf(name + ' attack') === 0) return natural(r) === 20;
    if (r.indexOf(name + ' damage') === 0 || r.indexOf(name + ':') === 0) return false;
    if (r.includes(' attack')) return false;
  }
  return false;
}
function critButton(name, dmg) {
  if (!own || !critDue(name)) return '';
  const f = critFormula(dmg, !!sheet.critDouble);
  return ' <button class="box" style="color:var(--accent);border-color:var(--accent)" title="Natural 20: ' + esc(f) + (sheet.critDouble ? ' (double dice)' : ' (max + roll)') +
         '" onclick=\'roll(' + esc(JSON.stringify(f)) + ', ' + esc(JSON.stringify(name + ' damage (critical)')) + ')\'>Crit!</button>';
}
// Ammunition (when the character tracks it): the same matching as the app (core ammunitionFor).
function ammoWord(w) {
  w = w.toLowerCase();
  return w.includes('crossbow') ? 'bolt' : w.includes('bow') ? 'arrow' : w.includes('blowgun') ? 'needle' :
         /sling|pistol|musket|rifle/.test(w) ? 'bullet' : '';
}
function usesAmmo(a) { return (a.notes || '').toLowerCase().includes('ammunition') || !!ammoWord(a.name); }
function ammoFor(c, a) {
  const word = ammoWord(a.name);
  let first = -1;
  for (let i = 0; i < c.items.length; i++) {
    const it = c.items[i], n = it.name.toLowerCase();
    const match = word ? n.includes(word) : /ammunition|arrow|bolt|bullet/.test(n);
    if (!match || it.name === a.name) continue;
    if (it.quantity > 0) return i;
    if (first < 0) first = i;
  }
  return first;
}
let invView = 0; // 0 all items, 1 attunement
function canAttune(it) { return it.needsAttunement || it.attuned || (sheet.attunable || []).includes(it.name); }
function itemLine(it) {
  let l = it.type || '';
  if (it.rarity) l += l ? ', ' + it.rarity.toLowerCase() : it.rarity;
  if (canAttune(it)) l += (l ? ' (requires attunement' : 'Requires attunement') + (it.attunementNote ? ' ' + it.attunementNote : '') + (l ? ')' : '');
  return l;
}
// Artificer infusions (5etools "AI" optional features): the known ones, each in an item or not, and more to learn.
function infusionsView(c) {
  const lim = c.infusionLimits || [0, 0], list = sheet.infusionList || [], infs = c.infusions || [];
  const infused = infs.filter(x => x.item).length;
  const level = ((c.classes || []).find(k => (k.name || '').toLowerCase() === 'artificer') || {level:0}).level;
  let h = '<p class="muted small">Infusions known ' + infs.length + ' of ' + lim[0] + ' · Infused items ' + infused + ' of ' + lim[1] + '</p>';
  infs.forEach((x, i) => {
    const info = list.find(o => o.name === x.name) || {};
    h += '<div class="att"><div class="row"><button class="nm grow" style="text-align:left" onclick=\'showDetails("infusion", ' + esc(JSON.stringify(x.name)) + ')\'>' + esc(x.name) + '</button>' +
         '<select onchange=\'send({op:"infusion", index:' + i + ', item:this.value})\'><option value="">Not in an item</option>' +
         (c.items || []).map(it => {
           const taken = infs.some(o => o !== x && o.item === it.name), full = !x.item && infused >= lim[1];
           return '<option value="' + esc(it.name) + '"' + (x.item === it.name ? ' selected' : '') + (taken || full ? ' disabled' : '') + '>' + esc(it.name) + '</option>';
         }).join('') + '</select>' +
         '<button class="link muted" title="Forget it" onclick=\'if (confirm("Forget " + ' + esc(JSON.stringify(x.name)) + ' + "?")) send({op:"infusion", forget:' + i + '})\'>×</button></div>' +
         (info.item ? '<div class="muted small">Item: ' + esc(info.item) + '</div>' : '') + '</div>';
  });
  if (!infs.length) h += '<p class="muted small">No infusions yet.</p>';
  if (infs.length < lim[0])
    h += '<select onchange="if (this.value) send({op:\'infusion\', learn:this.value}); this.value=\'\'"><option value="">+ Learn an infusion</option>' +
         list.filter(o => !infs.some(x => x.name === o.name)).map(o => '<option value="' + esc(o.name) + '"' + (o.level > level ? ' disabled' : '') + '>' + esc(o.name) +
           (o.level > level ? ' (level ' + o.level + ')' : '') + '</option>').join('') + '</select>';
  if (!list.length) h += '<p class="muted small">The DM\'s app has no 5etools data loaded.</p>';
  return h;
}
function attunement(c, attuned) {
  const row = (it, on) => {
    const i = c.items.indexOf(it);
    return '<div class="att"><div class="row"><button class="nm grow" style="text-align:left" onclick=\'showDetails("item", ' + esc(JSON.stringify(it.name)) + ')\'>' + esc(it.name) + '</button>' +
      (on ? '<button onclick="send({op:\'item\', index:' + i + ', attuned:false})">Unattune</button>'
          : '<button ' + (attuned >= 3 ? 'disabled title="All three slots are used"' : '') + ' onclick="send({op:\'item\', index:' + i + ', attuned:true})">Attune</button>') +
      '</div><div class="muted small">' + esc(itemLine(it)) + '</div></div>';
  };
  let h = '<h3 class="atth">Attuned items</h3>';
  const on = c.items.filter(it => it.attuned);
  on.forEach(it => h += row(it, true));
  for (let s = on.length; s < 3; s++) h += '<p class="muted small">' + (s + 1) + '. Empty attunement slot</p>';
  if (attuned > 3) h += '<p class="small" style="color:var(--bad)">Attuned to ' + attuned + ' items (3 at most)</p>';
  h += '<h3 class="atth">Attunable items</h3>';
  const rest = c.items.filter(it => !it.attuned && canAttune(it));
  rest.forEach(it => h += row(it, false));
  if (!rest.length) h += '<p class="muted small">No other items here require attunement.</p>';
  return h;
}
function inventory(c) {
  const names = ['CP','SP','EP','GP','PP'];
  let h = '<div class="row">';
  names.forEach((n, i) => h += '<label>' + n + ' <input type="number" min="0" value="' + c.coins[i] + '" onchange="send({op:\'coins\', index:' + i + ', value:+this.value})"></label>');
  h += '</div><div class="row small"><input id="moneyAmt" type="number" min="1" value="1" style="width:5em" inputmode="numeric">' +
       '<select id="moneyCoin">' + names.map((n, i) => '<option value="' + i + '"' + (i === 3 ? ' selected' : '') + '>' + n + '</option>').join('') + '</select>' +
       '<button onclick="money(1)">Add</button><button onclick="money(-1)" title="Breaks larger coins (or uses smaller ones) when you don\'t have enough of this one">Spend</button>';
  const weight = carriedWeight(c);
  const capacity = scoresNow(c)[0] * 15, attuned = c.items.filter(it => it.attuned).length;
  h += '</div>';
  const set = c.settings || {}, encMode = set.encumbrance === 'off' ? 0 : set.encumbrance === 'variant' ? 2 : set.encumbrance === 'on' ? 1 : sheet.encumbrance ? 1 : 0;
  const str = scoresNow(c)[0], heavy = encMode === 2 && weight > str * 10, enc = encMode === 2 && weight > str * 5;
  if (encMode)
    h += '<p class="small"' + (weight > capacity || heavy ? ' style="color:var(--bad)"' : enc ? ' style="color:var(--warn)"' : ' class="muted"') + '>Carrying ' + weight.toFixed(1) + ' lb of ' + capacity + ' lb' +
         (weight > capacity ? ': over your carrying capacity' : heavy ? ': heavily encumbered (speed −20 ft., disadvantage on STR, DEX and CON rolls and attacks)' : enc ? ': encumbered (speed −10 ft.)' : '') +
         (set.coinWeight ? ' <span class="muted">(coins count, 50 per lb)</span>' : '') + '</p>';
  if (attuned) h += '<p class="small"' + (attuned > 3 ? ' style="color:var(--bad)"' : ' class="muted"') + '>Attuned to ' + attuned + ' of 3 items' + (attuned > 3 ? ': one too many' + (attuned > 4 ? ' (or more)' : '') : '') + '</p>';
  const lim = c.infusionLimits || [0, 0];
  if (!lim[0] && invView === 2) invView = 0;
  h += '<div class="row"><span class="seg">' + ['All items', 'Attunement'].concat(lim[0] ? ['Infusions'] : [])
         .map((n, k) => '<button class="' + (invView === k ? 'on' : '') + '" onclick="invView = ' + k + '; render()">' + n + '</button>').join('') + '</span></div>';
  if (invView === 1) return h + attunement(c, attuned);
  if (invView === 2) return h + infusionsView(c);
  // Containers, like D&D Beyond: carried items first, then each container with what's in it.
  const boxes = c.items.filter(it => it.box), boxOf = it => boxes.find(b => b.name === it.container && b !== it);
  const moveSel = (it, i) => boxes.length && !(boxes.length === 1 && boxes[0] === it)
    ? ' <select class="small" title="Move to" onchange=\'send({op:"item", index:' + i + ', container:this.value})\'><option value=""' + (boxOf(it) ? '' : ' selected') + '>Equipment</option>' +
      boxes.filter(b => b !== it).map(b => '<option value="' + esc(b.name) + '"' + (boxOf(it) === b ? ' selected' : '') + '>' + esc(b.name) + '</option>').join('') + '</select>' : '';
  const groups = [['Equipment', c.items.map((it, i) => [it, i]).filter(([it]) => !boxOf(it)), null]]
    .concat(boxes.map(b => [b.name, c.items.map((it, i) => [it, i]).filter(([it]) => boxOf(it) === b), b]));
  for (const [title, rows, box] of groups) {
    if (box) {
      const w = boxWeight(c, box.name), over = box.box.capacity && w > box.box.capacity;
      h += '<h2 style="margin-bottom:2px">' + esc(title) + ' <span class="muted small">(' + rows.length + ')</span> <span class="small' + (over ? '" style="color:var(--bad)"' : ' muted"') + '>' +
           w.toFixed(1).replace(/\.0$/, '') + (box.box.capacity ? '/' + box.box.capacity : '') + ' lb' + (over ? ': over capacity' : '') + (box.box.weightless ? ' · contents weigh nothing' : '') + '</span></h2>';
      if (!rows.length) { h += '<p class="muted small">Empty. Use Move to on an item to put it here.</p>'; continue; }
    } else if (boxes.length) h += '<h2 style="margin-bottom:2px">Equipment</h2>';
  h += '<table><tr><th>Item</th><th>Qty</th><th>Equipped</th><th></th></tr>';
  rows.forEach(([it, i]) => {
    const fx = it.effect ? '<br><span class="small' + (itemOn(it) ? '' : ' muted') + '" title="' + (itemOn(it) ? 'In effect' : it.needsAttunement ? 'Equip and attune it for this' : 'Equip it for this') + '">✦ ' +
        esc(effectText(Object.assign({}, it.effect, {name:'', source:''})).replace(/^: /, '')) + '</span> <button class="link muted" title="Remove the effect" onclick="send({op:\'itemEffect\', index:' + i + ', effect:null})">×</button>' +
        (canAttune(it) ? ' <label class="small"><input type="checkbox" ' + (it.attuned ? 'checked' : '') + ' onchange="send({op:\'item\', index:' + i + ', attuned:this.checked})"> Attuned</label>' : '')
      : it.dataEffect ? '<br><button class="link small" title="' + esc(effectText(it.dataEffect)) + '" onclick=\'send({op:"itemEffect", index:' + i + ', effect:' + esc(JSON.stringify(it.dataEffect)) + ', needsAttunement:' + !!it.dataNeedsAttunement + '})\'>✦ Apply its bonuses</button>' : '';
    const rar = (sheet.itemRarity || {})[it.name];
    h += '<tr><td><button class="nm' + (rar ? ' r-' + rar.replace(/ /g, '') : '') + '" onclick=\'showDetails("item", ' + esc(JSON.stringify(it.name)) + ')\'>' + esc(it.name) + '</button>' + (it.attuned ? ' <span class="muted small">(attuned)</span>' : '') +
         (itemLine(it) ? '<br><span class="muted small">' + esc(itemLine(it)) + '</span>' : '') + fx + moveSel(it, i) + '</td><td style="white-space:nowrap">' +
         '<button onclick="send({op:\'item\', index:' + i + ', quantity:' + Math.max(0, it.quantity - 1) + '})">−</button> ' + it.quantity +
         ' <button onclick="send({op:\'item\', index:' + i + ', quantity:' + (it.quantity + 1) + '})">+</button></td>' +
         (c.trackAmmo && it.spent > 1 ? ' <button title="' + it.spent + ' used since the last recovery" onclick="send({op:\'recoverAmmo\', index:' + i + '})">Recover ' + Math.floor(it.spent / 2) + '</button>' : '') + '</td>' +
         '<td><input type="checkbox" ' + (it.equipped ? 'checked' : '') + ' onchange="send({op:\'item\', index:' + i + ', equipped:this.checked})"></td>' +
         '<td><button class="link muted" title="Remove" onclick=\'if (confirm("Remove " + ' + esc(JSON.stringify(it.name)) + ' + "?")) send({op:"removeItem", index:' + i + '})\'>×</button></td></tr>';
  });
  h += '</table>';
  }
  h += '<div class="row" style="margin-top:8px"><input id="newItem" class="grow" placeholder="Add an item"><button onclick="addItem()">Add</button></div>';
  h += '<label class="muted small"><input type="checkbox" ' + (c.trackAmmo ? 'checked' : '') + ' onchange="send({op:\'trackAmmo\', on:this.checked})"> Track ammunition (attack rolls use arrows, bolts and bullets)</label>';
  return h;
}
// Carried weight (core carriedWeight): everything except what's inside a weightless container, at any depth.
function carriedWeight(c) {
  const find = n => n ? c.items.find(x => x.name === n && x.box) : null;
  let w = 0;
  for (const it of c.items) {
    let at = it, counts = true;
    for (let d = 0; d < 8; d++) { const b = find(at.container); if (!b || b === at) break; if (b.box.weightless) { counts = false; break; } at = b; }
    if (counts) w += it.weight * it.quantity;
  }
  if ((c.settings || {}).coinWeight) w += c.coins.reduce((s, n) => s + n, 0) / 50; // core carriedWeight
  return w;
}
// The weight inside a container (core containerContentsWeight).
function boxWeight(c, name) {
  let w = 0, open = [name];
  for (let d = 0; d < 8 && open.length; d++) {
    const next = [];
    for (const n of open) for (const it of c.items) if (it.container === n && it.name !== n) { w += it.weight * it.quantity; if (it.box && !it.box.weightless) next.push(it.name); }
    open = next;
  }
  return w;
}
function money(sign) {
  const n = Math.floor(+document.getElementById('moneyAmt').value || 0), k = +document.getElementById('moneyCoin').value;
  if (n <= 0) return;
  const c = sheet.character, value = [1, 10, 50, 100, 1000];
  if (sign < 0 && c.coins.reduce((s, x, i) => s + x * value[i], 0) < n * value[k]) { showError('Not enough money for that.'); return; }
  send({op:'money', index:k, amount:sign * n});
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
  let h = '<div class="row"><span class="seg">' +
    ['Normal', 'Advantage', 'Disadvantage'].map((m, i) => '<button class="' + (mode === i ? 'on' : '') + '" onclick="setMode(' + i + ')">' + m + '</button>').join('') +
    '</span></div><p class="muted small" style="margin-top:4px">For d20 rolls from the sheet: checks, saves and attacks.</p>' +
    '<label class="small"><input type="checkbox" ' + (taleSpire ? 'checked' : '') + ' onchange="setTaleSpire(this.checked)"> ' + (inSymbiote ? 'Roll in the dice tray' : 'Roll in TaleSpire') + '</label>' +
    '<div class="row small"><label><input type="checkbox" ' + (dice3d ? 'checked' : '') + ' onchange="dice3d = this.checked; try { localStorage.setItem(\'dice3d\', this.checked ? \'1\' : \'0\'); } catch (e) {}"> 3D dice</label>' +
    '<label title="Your dice color, for everyone at the table">Color <input type="color" value="' + esc(c.diceColor || '#b8862b') + '" onchange="send({op:\'diceColor\', color:this.value})" style="min-height:0;width:2.4em;padding:0"></label></div>';
  h += '<p class="muted small">Tap dice to build a roll, or type a formula (2d6+3, 4d6kh3, 2d20kl1).</p><div class="row">' +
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

const FEATURE_GROUPS = ['Class features', 'Species traits', 'Feats', 'Background', 'Other'];
function features(c) {
  let h = c.features.length > 6 ? searchBox('features', 'Search features') : '';
  h += '<div id="tabList">' + featureList(c) + '</div>';
  return h;
}
// Proficiencies & Training, like D&D Beyond's panel: always on the main sheet, "None" for empty lists.
function proficiencies(c) {
  const lists = [['Armor', c.armorProficiencies], ['Weapons', c.weaponProficiencies], ['Tools', c.toolProficiencies], ['Languages', c.languages]];
  let h = '<div class="card"><h2 style="margin-top:0">Proficiencies &amp; Training</h2><div class="profgrid">' +
    lists.map(([label, list]) => '<div><div class="muted small">' + label.toUpperCase() + '</div>' + (list && list.length ? esc(list.join(', ')) : '<span class="muted">None</span>') + '</div>').join('') + '</div>';
  if (c.senses && c.senses.length) h += '<div style="margin-top:6px"><span class="muted">Senses:</span> ' + esc(c.senses.join(', ')) + '</div>';
  return h + masteryBox(c) + '</div>';
}
// 2024 Weapon Mastery, like D&D Beyond: the weapons picked with their property, changed from the list of
// mastery weapons (up to the classes' limit).
const WEAPON_MASTERY = {Club:'Slow', Dagger:'Nick', Greatclub:'Push', Handaxe:'Vex', Javelin:'Slow', 'Light Hammer':'Nick', Mace:'Sap',
  Quarterstaff:'Topple', Sickle:'Nick', Spear:'Sap', Dart:'Vex', 'Light Crossbow':'Slow', Shortbow:'Vex', Sling:'Slow', Battleaxe:'Topple',
  Flail:'Sap', Glaive:'Graze', Greataxe:'Cleave', Greatsword:'Graze', Halberd:'Cleave', Lance:'Topple', Longsword:'Sap', Maul:'Topple',
  Morningstar:'Sap', Pike:'Push', Rapier:'Vex', Scimitar:'Nick', Shortsword:'Vex', Trident:'Topple', Warhammer:'Push', 'War Pick':'Sap',
  Whip:'Slow', Blowgun:'Vex', 'Hand Crossbow':'Vex', 'Heavy Crossbow':'Push', Longbow:'Slow', Musket:'Slow', Pistol:'Vex'};
const MASTERY_RULES = {
  Cleave:'Hit a creature with a melee attack: make an attack roll against a second creature within 5 feet of it and within your reach. On a hit it takes the weapon\'s damage, without your ability modifier unless that\'s negative. Once per turn.',
  Graze:'Miss a creature: it takes damage equal to the ability modifier you used for the attack (the weapon\'s damage type).',
  Nick:'The extra attack from the Light property is part of the Attack action instead of a Bonus Action. Once per turn.',
  Push:'Hit a creature: push it up to 10 feet straight away from you if it\'s Large or smaller.',
  Sap:'Hit a creature: it has Disadvantage on its next attack roll before the start of your next turn.',
  Slow:'Hit and deal damage: the creature\'s Speed drops by 10 feet until the start of your next turn (not more than 10 feet from several hits).',
  Topple:'Hit a creature: it makes a Constitution save (DC 8 + the attack\'s ability modifier + your Proficiency Bonus) or has the Prone condition.',
  Vex:'Hit and deal damage: you have Advantage on your next attack roll against that creature before the end of your next turn.'};
// The weapon an attack is made with: "+1 Longsword" -> Longsword, "Crossbow, Light" -> Light Crossbow.
function attackWeapon(name) {
  let l = String(name || '').toLowerCase();
  const comma = l.indexOf(',');
  if (comma >= 0) l += ' ' + l.slice(comma + 1).trim() + ' ' + l.slice(0, comma).trim();
  let best = '';
  for (const w of Object.keys(WEAPON_MASTERY))
    if (w.length > best.length && new RegExp('(^|[^a-z])' + w.toLowerCase() + '($|[^a-z])').test(l)) best = w;
  return best;
}
function attackMastery(c, a) {
  if (c.edition !== 2024 || !(c.masteries || []).length) return '';
  const w = attackWeapon(a.name);
  return w && c.masteries.some(m => m.toLowerCase() === w.toLowerCase()) ? WEAPON_MASTERY[w] : '';
}
let masteryEdit = false;
function masteryBox(c) {
  const lim = c.masteryLimit || 0, list = c.masteries || [];
  if (c.edition !== 2024 || (!lim && !list.length)) return '';
  let h = '<div style="margin-top:6px"><span class="muted">Weapon Mastery (' + list.length + ' / ' + lim + '):</span> ' +
    (list.length ? list.map(w => esc(w) + ' <span class="muted" title="' + esc(MASTERY_RULES[WEAPON_MASTERY[w]] || '') + '">(' + esc(WEAPON_MASTERY[w] || '?') + ')</span>').join(', ') : '<span class="muted">none picked</span>') +
    (own ? ' <button class="link" onclick="masteryEdit = !masteryEdit; render()">' + (masteryEdit ? 'Done' : 'Change') + '</button>' : '') + '</div>';
  if (masteryEdit && own) {
    h += '<div class="pickbox">' + Object.keys(WEAPON_MASTERY).map(w => {
      const on = list.includes(w), next = on ? list.filter(x => x !== w) : list.concat([w]);
      return '<button class="opt' + (on ? ' on' : '') + '"' + (!on && list.length >= lim ? ' disabled' : '') + ' title="' + esc(WEAPON_MASTERY[w] + ': ' + MASTERY_RULES[WEAPON_MASTERY[w]]) +
        '" onclick=\'send(' + esc(JSON.stringify({op:'masteries', list:next})) + ')\'>' + esc(w) + ' <span class="muted small">' + WEAPON_MASTERY[w] + '</span></button>';
    }).join('') + '</div><p class="muted small">D&amp;D Beyond: you can change one mastery after a long rest.</p>';
  }
  return h;
}
function featureList(c) {
  let h = '';
  for (let g = 0; g < FEATURE_GROUPS.length; g++) {
    const list = c.features.map((f, i) => [f, i]).filter(([f]) => (f.group == null ? 4 : f.group) === g && matches(tabQ.features, f.name, f.text));
    if (!list.length) continue;
    h += '<h2>' + FEATURE_GROUPS[g] + '</h2>';
    for (const [f, i] of list) h += detailsCard('feature:' + i, f.name, f.source, '<div class="small">' + md(f.text) + '</div>');
  }
  if (!c.features.length) h += '<p class="muted">No features.</p>';
  else if (!h) h += '<p class="muted">No features match.</p>';
  return h;
}

// The Background tab (D&D Beyond's): the background and its feature, characteristics, personality with
// picks from the background's tables, appearance and connections. Others see the characteristics and
// appearance only. Fields save as you type.
let bgFilter = 'all', bgPick = '';
const BG_GRID = [['Alignment','alignment'],['Faith','faith'],['Gender','gender'],['Hair','hair'],['Eyes','eyes'],['Skin','skin'],
                 ['Size','size'],['Age','age'],['Height','height'],['Weight','weight']];
const BG_LISTS = [['traits','Personality Traits'],['ideals','Ideals'],['bonds','Bonds'],['flaws','Flaws']];
function backgroundTab(c) {
  const d = c.details || {}, f = bgFilter;
  const chips = [['all','All'],['background','Background'],['characteristics','Characteristics'],['appearance','Appearance']];
  let h = '<div class="row"><span class="seg">' + chips.map(([id, label]) =>
    '<button class="' + (f === id ? 'on' : '') + '" onclick="saveBg(); bgFilter = \'' + id + '\'; render()">' + label + '</button>').join('') + '</span></div>';
  const area = (key, rows, placeholder) => own
    ? '<textarea id="bg_' + key + '" style="min-height:' + (rows * 1.6 + 0.8) + 'em" placeholder="' + esc(placeholder) + '" oninput="bgTyped()" onblur="saveBg()">' + esc(d[key] || '') + '</textarea>'
    : (d[key] ? '<div>' + md(d[key]) + '</div>' : '<p class="muted">Nothing yet.</p>');
  if (f === 'all' || f === 'background') {
    h += '<h2>Background</h2><p><b>' + esc(c.background || 'No background') + '</b></p>';
    for (const x of c.features || [])
      if (c.background && x.source === c.background) h += '<div class="card"><b>' + esc(x.name) + '</b>' + md(x.text || '') + '</div>';
  }
  if (f === 'all' || f === 'characteristics') {
    h += '<h2>Characteristics</h2><div class="bggrid">' + BG_GRID.map(([label, key]) => {
      const value = key === 'alignment' ? c.alignment || '' : d[key] || '';
      const field = own && key !== 'alignment'
        ? '<input id="bg_' + key + '" value="' + esc(value) + '" oninput="bgTyped()" onblur="saveBg()">'
        : '<span>' + (esc(value) || '<span class="muted">-</span>') + '</span>';
      return '<label><span class="muted small">' + label + '</span>' + field + '</label>';
    }).join('') + '</div>';
    if (own) {
      const sug = sheet.suggestedDetails || {};
      for (const [key, title] of BG_LISTS) {
        const options = sug[key] || [];
        h += '<div class="row"><h2 class="grow">' + title + '</h2>' +
             (options.length ? '<button onclick="saveBg(); bgPick = bgPick === \'' + key + '\' ? \'\' : \'' + key + '\'; render()">+ Add</button>' : '') + '</div>';
        if (bgPick === key)
          h += '<div class="card"><p class="muted small">From the ' + esc(c.background) + ' background:</p>' +
               options.map((o, i) => '<div class="pick" onclick="addBgLine(\'' + key + '\', ' + i + ')">' + esc(o) + '</div>').join('') + '</div>';
        h += area(key, 3, 'One per line');
      }
    }
  }
  if (f === 'all' || f === 'appearance') h += '<h2>Appearance</h2>' + area('appearance', 4, 'What others see');
  if (own && (f === 'all' || f === 'background'))
    for (const [key, title, rows] of [['organizations','Organizations',3],['allies','Allies',3],['enemies','Enemies',3],['backstory','Backstory',8]])
      h += '<h2>' + title + '</h2>' + area(key, rows, '');
  return h;
}
let bgTimer = 0;
function bgTyped() { clearTimeout(bgTimer); bgTimer = setTimeout(saveBg, 1000); }
// Sends every Background field that changed.
function saveBg() {
  clearTimeout(bgTimer);
  const c = sheet.character;
  c.details = c.details || {};
  for (const el of document.querySelectorAll('[id^="bg_"]')) {
    const key = el.id.slice(3);
    if ((c.details[key] || '') === el.value) continue;
    c.details[key] = el.value;
    send({op:'details', field:key, value:el.value});
  }
}
function addBgLine(key, i) {
  saveBg();
  const c = sheet.character, line = ((sheet.suggestedDetails || {})[key] || [])[i];
  if (!line) return;
  c.details = c.details || {};
  const value = (c.details[key] || '').replace(/\s+$/, '');
  c.details[key] = value ? value + '\n' + line : line;
  send({op:'details', field:key, value:c.details[key]});
  bgPick = '';
  render();
}

let notesTimer = 0, notesPreview = false;
function notes(c) {
  const seg = '<span class="seg"><button class="' + (notesPreview ? '' : 'on') + '" onclick="saveNotes(); notesPreview = false; render()">Edit</button>' +
              '<button class="' + (notesPreview ? 'on' : '') + '" onclick="saveNotes(); notesPreview = true; render()">Preview</button></span>';
  if (notesPreview)
    return '<div class="row">' + seg + '</div><div class="card notes">' + (c.notes.trim() ? md(c.notes) : '<p class="muted">No notes yet.</p>') + '</div>';
  return '<div class="row"><span class="muted small grow">Your notes, in markdown (saved as you type).</span>' + seg + '</div>' +
         '<textarea id="notes" oninput="clearTimeout(notesTimer); notesTimer = setTimeout(saveNotes, 1000)" onblur="saveNotes()">' + esc(c.notes) + '</textarea>' + journal(c);
}
// The journal: dated entries, newest first; only the player and the DM see it.
let journalOpen = -1, journalEditing = null; // null, 'new' or an entry's index
function journal(c) {
  const list = c.journal || [];
  let h = '<h2>Journal</h2>';
  const form = (title, text) => '<div class="card"><input id="jTitle" placeholder="Title (a session, a place...)" value="' + esc(title) + '" style="width:100%;margin-bottom:6px">' +
    '<textarea id="jText" placeholder="What happened? (markdown)" style="min-height:8em">' + esc(text) + '</textarea>' +
    '<div class="row"><button onclick="saveJournal()">Save</button><button onclick="journalEditing = null; render()">Cancel</button></div></div>';
  if (journalEditing === 'new') h += form('', '');
  else h += '<button onclick="journalEditing = \'new\'; render()">+ New entry</button>';
  if (!list.length && journalEditing !== 'new') return h + '<p class="muted">No entries yet. Write down what happened each session.</p>';
  for (let i = list.length - 1; i >= 0; --i) {
    const e = list[i];
    if (journalEditing === i) { h += form(e.title, e.text); continue; }
    h += '<div class="card"><div class="row" style="cursor:pointer" onclick="journalOpen = journalOpen === ' + i + ' ? -1 : ' + i + '; render()"><span class="grow"><b>' + esc(e.title || 'Untitled') + '</b></span><span class="muted small">' + esc(e.date) + '</span></div>';
    if (journalOpen === i) h += '<div>' + md(e.text) + '</div><div class="row"><button onclick="journalEditing = ' + i + '; render()">Edit</button><button onclick="removeJournal(' + i + ')">Delete</button></div>';
    h += '</div>';
  }
  return h;
}
function saveJournal() {
  const title = document.getElementById('jTitle').value.trim(), text = document.getElementById('jText').value;
  if (!title && !text.trim()) return;
  const d = new Date(), date = d.getFullYear() + '-' + String(d.getMonth() + 1).padStart(2, '0') + '-' + String(d.getDate()).padStart(2, '0');
  if (journalEditing === 'new') { send({op:'journalAdd', date, title, text}); journalOpen = (sheet.character.journal || []).length; }
  else send({op:'journalEdit', index:journalEditing, title, text});
  journalEditing = null;
  document.activeElement.blur();
}
function removeJournal(i) {
  if (!confirm('Delete this journal entry?')) return;
  journalOpen = -1;
  send({op:'journalRemove', index:i});
}
// A small markdown renderer for the notes preview: headings, bold, italics, lists, quotes, rules,
// [[wiki links]] and [links](https://...). Everything is escaped first.
function mdInline(t) {
  return t.replace(/\[\[([^\]|]+)\|([^\]]+)\]\]/g, '$2').replace(/\[\[([^\]]+)\]\]/g, '$1')
          .replace(/\[([^\]]+)\]\((https?:\/\/[^)\s]+)\)/g, '<a href="$2" target="_blank" rel="noopener">$1</a>')
          .replace(/\*\*([^*]+)\*\*/g, '<b>$1</b>').replace(/(^|[^*])\*([^*]+)\*/g, '$1<i>$2</i>')
          .replace(/`([^`]+)`/g, '<code>$1</code>');
}
// "| a | b |" rows (the second may be "| --- |") as a table; escaped pipes ("\\|") stay in their cell.
function mdTable(rows) {
  const cells = r => r.trim().replace(/^\|/, '').replace(/\|$/, '').split(/(?<!\\)\|/).map(x => mdInline(x.trim().replace(/\\\|/g, '|')));
  const sep = rows.length > 1 && /^[\s|:-]+$/.test(rows[1]);
  let h = '<table class="mdt">';
  rows.forEach((r, i) => {
    if (sep && i === 1) return;
    const tag = sep && i === 0 ? 'th' : 'td';
    h += '<tr>' + cells(r).map(c => '<' + tag + '>' + c + '</' + tag + '>').join('') + '</tr>';
  });
  return h + '</table>';
}
function md(text) {
  let h = '', list = '', para = [], tbl = [];
  const flush = () => {
    if (para.length) { h += '<p>' + para.map(mdInline).join('<br>') + '</p>'; para = []; }
    if (list) { h += '</' + list + '>'; list = ''; }
    if (tbl.length) { h += mdTable(tbl); tbl = []; }
  };
  for (const raw of esc(text).split('\n')) {
    const line = raw.trimEnd();
    let m;
    if (!line.trim()) { flush(); continue; }
    if (line.trim()[0] === '|') { if (!tbl.length) flush(); tbl.push(line); continue; }
    if (tbl.length) flush();
    if ((m = /^(#{1,6})\s+(.*)$/.exec(line))) { flush(); const n = Math.min(4, m[1].length + 1); h += '<h' + n + '>' + mdInline(m[2]) + '</h' + n + '>'; continue; }
    if (/^(-{3,}|\*{3,})$/.test(line.trim())) { flush(); h += '<hr>'; continue; }
    if ((m = /^\s*[-*+]\s+(.*)$/.exec(line)) || (m = /^\s*\d+[.)]\s+(.*)$/.exec(line))) {
      const kind = /^\s*\d/.test(line) ? 'ol' : 'ul';
      if (para.length) { h += '<p>' + para.map(mdInline).join('<br>') + '</p>'; para = []; }
      if (list !== kind) { if (list) h += '</' + list + '>'; h += '<' + kind + '>'; list = kind; }
      h += '<li>' + mdInline(m[1]) + '</li>';
      continue;
    }
    if ((m = /^&gt;\s?(.*)$/.exec(line))) { flush(); h += '<blockquote>' + mdInline(m[1]) + '</blockquote>'; continue; }
    if (list) { h += '</' + list + '>'; list = ''; }
    para.push(line);
  }
  flush();
  return h;
}
function saveNotes() {
  clearTimeout(notesTimer);
  const el = document.getElementById('notes');
  if (el && el.value !== sheet.character.notes) { sheet.character.notes = el.value; send({op:'notes', text:el.value}); }
}

// The journey map zooms (wheel, pinch, + / -) and moves (drag); it keeps that across updates.
let mapZ = 1, mapX = 0, mapY = 0, mapUrl = '';
const mapPointers = new Map();
function mapStyle() { return 'transform:translate(' + mapX + 'px,' + mapY + 'px) scale(' + mapZ + ');--z:' + mapZ; }
function mapApply() {
  const w = document.getElementById('jwrap'), m = document.getElementById('jmap');
  if (!w || !m) return;
  mapZ = Math.min(8, Math.max(1, mapZ));
  mapX = Math.min(0, Math.max(w.clientWidth * (1 - mapZ), mapX));
  mapY = Math.min(0, Math.max(w.clientHeight * (1 - mapZ), mapY));
  m.setAttribute('style', mapStyle());
}
function mapZoomAt(x, y, next) { // x, y: from the map area's corner
  next = Math.min(8, Math.max(1, next));
  mapX = x - (x - mapX) * next / mapZ; mapY = y - (y - mapY) * next / mapZ; mapZ = next;
  mapApply();
}
function mapZoomBy(f) { const w = document.getElementById('jwrap'); if (w) mapZoomAt(w.clientWidth / 2, w.clientHeight / 2, mapZ * f); }
function mapFit() { mapZ = 1; mapX = 0; mapY = 0; mapApply(); }
function mapLocal(e) { const r = document.getElementById('jwrap').getBoundingClientRect(); return {x: e.clientX - r.left, y: e.clientY - r.top}; }
document.addEventListener('wheel', e => {
  if (!e.target.closest || !e.target.closest('#jwrap')) return;
  e.preventDefault();
  const p = mapLocal(e);
  mapZoomAt(p.x, p.y, mapZ * Math.pow(1.2, -Math.sign(e.deltaY)));
}, {passive: false});
document.addEventListener('pointerdown', e => {
  if (!e.target.closest || !e.target.closest('#jwrap')) return;
  e.preventDefault();
  mapPointers.set(e.pointerId, mapLocal(e));
});
document.addEventListener('pointermove', e => {
  if (!mapPointers.has(e.pointerId) || !document.getElementById('jwrap')) return;
  const before = [...mapPointers.values()], was = mapPointers.get(e.pointerId), now = mapLocal(e);
  mapPointers.set(e.pointerId, now);
  if (before.length === 1) { mapX += now.x - was.x; mapY += now.y - was.y; mapApply(); return; }
  const other = before.find(p => p !== was); // pinch: zoom around the middle, follow it
  const d0 = Math.hypot(was.x - other.x, was.y - other.y), d1 = Math.hypot(now.x - other.x, now.y - other.y);
  const mid0 = {x: (was.x + other.x) / 2, y: (was.y + other.y) / 2}, mid1 = {x: (now.x + other.x) / 2, y: (now.y + other.y) / 2};
  mapX += mid1.x - mid0.x; mapY += mid1.y - mid0.y;
  if (d0 > 0) mapZoomAt(mid1.x, mid1.y, mapZ * d1 / d0); else mapApply();
});
const mapUp = e => { mapPointers.delete(e.pointerId); };
document.addEventListener('pointerup', mapUp);
document.addEventListener('pointercancel', mapUp);
document.addEventListener('dblclick', e => { if (e.target.closest && e.target.closest('#jwrap')) mapFit(); });

function table() {
  if (!view) return '<p class="muted">Nothing shared right now.</p>';
  let h = '';
  if (view.handout && view.handout.text) h += '<h2>' + esc(view.handout.title) + '</h2><div class="pre card">' + esc(view.handout.text) + '</div>';
  else if (view.handout) h += '<h2>' + esc(view.handout.title) + '</h2>' + (view.handout.url ? '<img class="handout" src="' + esc(view.handout.url) + '" alt="">' : '<p class="muted">An image handout: see it at the table.</p>');
  else if (view.journey && !view.journey.url) h += '<h2>' + esc(view.journey.title) + '</h2><p class="muted">The journey map: see it at the table.</p>';
  else if (view.journey) {
    const j = view.journey, pts = j.path.map(p => p[0] + ',' + p[1]).join(' ');
    if (j.url !== mapUrl) { mapUrl = j.url; mapZ = 1; mapX = 0; mapY = 0; }
    h += '<h2>' + esc(j.title) + '</h2><div class="jwrap" id="jwrap"><div class="jmap" id="jmap" style="' + mapStyle() + '"><img class="handout" src="' + esc(j.url) + '" alt=""><svg viewBox="0 0 1 1" preserveAspectRatio="none">' +
         '<polyline points="' + pts + '" fill="none" stroke="#000" stroke-width="7" vector-effect="non-scaling-stroke"/>' +
         '<polyline points="' + pts + '" fill="none" stroke="#6cbf6a" stroke-width="4" vector-effect="non-scaling-stroke"/></svg>' +
         '<div class="party" style="left:' + (j.party[0] * 100) + '%;top:' + (j.party[1] * 100) + '%"></div></div></div>' +
         '<div class="jtools"><button onclick="mapZoomBy(1.5)" title="Zoom in">+</button><button onclick="mapZoomBy(1/1.5)" title="Zoom out">&minus;</button><button onclick="mapFit()">Fit</button></div>';
  }
  if (view.combat) {
    h += '<h2>Initiative · round ' + view.round + '</h2><div class="big">' + (view.current ? esc(view.current) + '\'s turn' : 'Another creature\'s turn') + '</div>' +
         (view.upNext ? '<div class="muted small">Up next: ' + esc(view.upNext) + '</div>' : '') + '<div class="order">';
    for (const e of view.entries)
      h += '<div class="card row' + (e.current ? ' current' : '') + '" style="' + (e.down ? 'opacity:.55' : '') + '"><span class="grow">' + (e.player && portraits[e.name] ? '<img class="portrait face" alt="" src="' + esc(portraits[e.name]) + '"> ' : '') + esc(e.name) + '</span>' +
           (e.health ? '<span class="muted">' + esc(e.health) + '</span>' : '') + (e.player && e.down && e.deathSaves ? deathSaves(e.deathSaves[0], e.deathSaves[1]) : '') + e.conditions.map(x => '<span class="chip"' + (condText[x] ? ' title="' + esc(condText[x]) + '"' : '') + '>' + esc(x) + '</span>').join('') + '</div>';
    h += '</div>';
  }
  if (!h) h = '<p class="muted">No combat or handout right now.</p>';
  return h + questBoard() + '<h2>Party rolls</h2><div id="feedList">' + feedList() + '</div>';
}
// The party's quest board: the quests the DM shows, with notes players add.
let questOpen = '', questDone = false;
function questBoard() {
  const all = view && view.quests || [];
  if (!all.length) return '';
  const done = all.filter(q => q.status === 'done' || q.status === 'failed'), list = questDone ? all : all.filter(q => !done.includes(q));
  let h = '<h2>Quest board</h2>';
  for (const q of list) {
    const open = questOpen === q.title, key = esc(JSON.stringify(q.title));
    h += '<div class="card"><div class="row" style="cursor:pointer" onclick=\'questOpen = questOpen === ' + key + ' ? "" : ' + key + '; render()\'><span class="grow"><b>' + esc(q.title) + '</b></span><span class="chip">' + esc(q.status) + '</span></div>';
    if (open) {
      h += q.text ? '<div>' + md(q.text) + '</div>' : '<p class="muted small">No details yet.</p>';
      if (mine().length) h += '<div class="row"><input id="questNote" class="grow" placeholder="Add a note for the party"><button onclick=\'addQuestNote(' + key + ')\'>Add</button></div>';
    }
    h += '</div>';
  }
  if (!list.length) h += '<p class="muted">No open quests.</p>';
  if (done.length) h += '<button onclick="questDone = !questDone; render()">' + (questDone ? 'Hide finished quests' : 'Show finished quests (' + done.length + ')') + '</button>';
  return h;
}
function addQuestNote(title) {
  const el = document.getElementById('questNote'), text = el ? el.value.trim() : '';
  if (!text) return;
  el.value = '';
  document.activeElement.blur();
  const keep = own;
  own = mine().length > 0; // the Table tab isn't a sheet, but the page is the player's own link
  send({op:'questNote', quest:title, text});
  own = keep;
}

function topTabs() {
  const table = view && (view.combat || view.handout || view.journey);
  const fresh = unseenHandouts(), any = myHandouts().length;
  const camp = view && view.campaign && view.campaign.name;
  return '<div class="shown"><button class="' + (!shown ? 'on' : '') + '" onclick="setTop(\'\')">Table' + (table ? ' •' : '') + '</button>' +
    (camp ? '<button class="' + (shown === '#campaign' ? 'on' : '') + '" onclick="setTop(\'#campaign\')">Campaign</button>' : '') +
    (any ? '<button class="' + (shown === '#handouts' ? 'on' : '') + '" onclick="setTop(\'#handouts\')">Handouts' + (fresh ? ' (' + fresh + ' new)' : '') + '</button>' : '') +
    party.map(m => m.sheet.character.name).map(n => '<button class="' + (shown === n ? 'on' : '') + '" onclick=\'setTop(' + esc(JSON.stringify(n)) + ')\'>' + esc(n) + '</button>').join('') + '</div>';
}
// Combat on every tab: "Your turn" on the player's own turn; before combat, their initiative.
function mine() { return party.filter(m => m.own); }
function turnBanner() {
  if (!view || !view.entries) return '';
  const names = mine().map(m => m.sheet.character.name);
  if (view.combat) return view.current && names.includes(view.current) ? '<div class="card yourturn">⚔ Your turn, ' + esc(view.current) + '!</div>' : '';
  return mine().filter(m => view.entries.some(e => e.player && e.name === m.sheet.character.name)).map(m => {
    const c = m.sheet.character, i = names.indexOf(c.name);
    return '<div class="card row">⚔ <span class="grow">Combat is about to start: <b>' + esc(c.name) + '</b>, your initiative</span>' +
      '<input type="number" id="ini' + i + '" style="width:5em" placeholder="' + sign(derive(c).initiative) + '">' +
      '<button onclick="setInitiative(' + i + ')">Set</button><button onclick="rollInitiative(' + i + ')" title="Roll ' + sign(derive(c).initiative) + '">Roll</button></div>';
  }).join('');
}
function setInitiative(i) {
  const v = parseInt(document.getElementById('ini' + i).value, 10);
  if (!isNaN(v)) { document.activeElement.blur(); send({op:'initiative', value:v}); }
}
function rollInitiative(i) {
  const c = mine()[i].sheet.character, keep = sheet;
  sheet = mine()[i].sheet; // d20() reads the sheet for 2024 exhaustion
  roll(d20(derive(c).initiative), 'Initiative');
  sheet = keep;
}
// The campaign page for players: what the DM wrote (description, schedule, house rules, links) and the party.
function campaignPage() {
  const k = view.campaign;
  let h = '<h1 style="margin-top:0">' + esc(k.name) + '</h1>';
  if (k.description) h += '<div>' + md(k.description) + '</div>';
  if (k.schedule) h += '<h2>Schedule</h2><div>' + md(k.schedule) + '</div>';
  if (k.rules) h += '<h2>House rules</h2><div>' + md(k.rules) + '</div>';
  if (k.links) h += '<h2>Links</h2><div>' + md(k.links) + '</div>';
  h += '<h2>The party</h2>';
  for (const m of party) {
    const c = m.sheet.character, d = derive(c);
    h += '<div class="item"><button class="nm" style="font-weight:600" onclick=\'setTop(' + esc(JSON.stringify(c.name)) + ')\'>' + esc(c.name) + '</button> <span class="muted small">' +
      esc(['Level ' + d.level + ' ' + d.classLine, c.species, c.player ? 'played by ' + c.player : ''].filter(Boolean).join(' · ')) + '</span></div>';
  }
  if (!party.length) h += '<p class="muted">No characters yet.</p>';
  // The party's numbers over the campaign (the DM's app counts them as you play).
  const st = (view && view.stats) || [];
  if (st.length) {
    h += '<h2>Party stats</h2><table><tr><th>Character</th><th>Nat 20</th><th>Nat 1</th><th>Damage</th><th>Biggest hit</th><th>Kills</th><th>Gold</th></tr>' +
      st.map(x => '<tr><td>' + esc(x.name) + '</td><td>' + x.nat20 + '</td><td>' + x.nat1 + '</td><td>' + x.damage + '</td><td>' + x.biggestHit + '</td><td>' + x.kills + '</td><td>' + x.gold + ' gp</td></tr>').join('') +
      '</table>';
  }
  return h;
}
function render() {
  if (shown === '#campaign') {
    if (!(view && view.campaign && view.campaign.name)) { shown = ''; return render(); }
    sheet = null; own = false; document.title = view.campaign.name;
    document.getElementById('app').innerHTML = topTabs() + turnBanner() + '<div class="card">' + campaignPage() + '</div>';
    renderFeed(); renderDice();
    return;
  }
  if (shown === '#handouts') {
    sheet = null; own = false; document.title = 'Handouts';
    const keep = document.activeElement && document.activeElement.id === 'handoutQ';
    document.getElementById('app').innerHTML = topTabs() + turnBanner() + '<div class="card">' + handoutsPage() + '</div>';
    if (keep) { const q = document.getElementById('handoutQ'); q.focus(); q.setSelectionRange(q.value.length, q.value.length); }
    renderFeed(); renderDice();
    return;
  }
  const m = party.find(x => x.sheet.character.name === shown);
  if (!m) { if (shown && party.length) shown = ''; sheet = null; own = false; }
  else { sheet = m.sheet; own = m.own; }
  let h = topTabs() + turnBanner();
  setTimeout(() => { if (view && view.combat && view.current && mine().some(x => x.sheet.character.name === view.current) && document.title.indexOf('⚔') !== 0) document.title = '⚔ ' + document.title; }, 0);
  if (!sheet) {
    document.title = 'Table';
    document.getElementById('app').innerHTML = h + '<div class="card">' + table() + '</div>';
    renderFeed(); renderDice();
    return;
  }
  const c = sheet.character, d = derive(c);
  document.title = c.name;
  if (c.buildState) { // the character builder, or a note for the rest of the party
    document.getElementById('app').innerHTML = h + (own ? builderPage(c) :
      '<div class="card"><h2>' + esc(c.name) + '</h2><p class="muted small">This character is still being made.</p></div>');
    renderFeed(); renderDice();
    return;
  }
  if (editing && (!own || editing.name !== c.name)) editing = null;
  if (lvl && (!own || lvl.name !== c.name)) lvl = null;
  if (lvl) { document.getElementById('app').innerHTML = h + levelUpForm(); renderFeed(); renderDice(); return; }
  if (editing) { document.getElementById('app').innerHTML = h + editForm(); renderFeed(); renderDice(); return; }
  const pets = (c.companions || []).length || c.wildShape || (own && (sheet.wildShapes || []).length);
  const tabs = (own ? [['actions','Actions'], ['spells','Spells'], ['inventory','Inventory'], ['features','Features'], ['background','Background'], ['notes','Notes']]
                    : [['actions','Actions'], ['spells','Spells'], ['features','Features'], ['background','Background']]).concat(pets ? [['companions','Companions']] : []);
  const t = tabs.some(x => x[0] === tab) ? tab : 'actions';
  h += '<div class="' + (own ? '' : 'ro') + '">' + header(c, d) + numbers(c, d) + '<div class="tabs">' +
    tabs.map(([id, label]) => '<button class="' + (t === id ? 'on' : '') + '" onclick="setTab(\'' + id + '\')">' + label + '</button>').join('') + '</div><div class="card">';
  h += t === 'actions' ? actions(c) : t === 'spells' ? spells(c, d) : t === 'inventory' ? inventory(c) :
       t === 'features' ? features(c) : t === 'companions' ? companions(c) : t === 'background' ? backgroundTab(c) : notes(c);
  if (details && !manage) h += detailsDrawer(c, d);
  const drawer = document.getElementById('drawer'), drawerTop = drawer ? drawer.scrollTop : 0;
  document.getElementById('app').innerHTML = h + '</div></div>';
  const again = document.getElementById('drawer');
  if (again) again.scrollTop = drawerTop;
  renderFeed(); renderDice();
}
function setTop(name) { shown = name; try { localStorage.setItem('shown', name); } catch (e) {} render(); window.scrollTo(0, 0); }
function feedLine(x) { return (x.who ? x.who + ': ' : '') + x.text; }
// The footer: the party's latest rolls (yours included), newest first.
// A natural 20 or 1 on a d20 ("1d20 [20]", "2d20kh1 [20, (5)]"; dropped dice are in () or ~ ~): 20, 1 or 0.
function natural(text) {
  const m = /\b\d*d20(?:k[hl]1)?\s*\[([^\]]*)\]/.exec(text || '');
  if (!m) return 0;
  const kept = m[1].split(',').map(x => x.trim()).filter(x => /^\d/.test(x)).map(x => parseInt(x, 10));
  return kept.length === 1 && (kept[0] === 20 || kept[0] === 1) ? kept[0] : 0;
}
// The newest roll flashes gold (20) or red (1) for a moment; your own also buzzes the phone.
let flashKey = '', flashUntil = 0, flashNat = 0;
function checkFlash() {
  if (!feed.length) return;
  const key = feed[0].time + '|' + feedLine(feed[0]);
  if (key === flashKey) return;
  const first = flashKey === '';
  flashKey = key;
  if (!first) throwDice(feed[0]);
  const nat = natural(feed[0].text);
  if (!nat || first) return; // not on the rolls already there when the page opens
  flashNat = nat;
  flashUntil = Date.now() + 2500;
  setTimeout(renderFeed, 2600);
  const me = sheet && own ? sheet.character.name : '';
  if (me && feedLine(feed[0]).indexOf(me) === 0 && navigator.vibrate) navigator.vibrate(nat === 20 ? [60, 40, 60] : 200);
}
// 3D dice: each new roll in the feed tumbles across the screen as polyhedra in the roller's dice color, then
// shows the numbers. The shapes are the convex hulls of their corner points.
let dice3d = true;
try { dice3d = localStorage.getItem('dice3d') !== '0'; } catch (e) {}
const PHI = (1 + Math.sqrt(5)) / 2, DIE_SHAPES = {};
function dieCorners(sides) {
  const v = [], s = [-1, 1];
  if (sides === 4) return [[1, 1, 1], [1, -1, -1], [-1, 1, -1], [-1, -1, 1]];
  if (sides === 6) { for (const a of s) for (const b of s) for (const c of s) v.push([a, b, c]); return v; }
  if (sides === 8) return [[1.3, 0, 0], [-1.3, 0, 0], [0, 1.3, 0], [0, -1.3, 0], [0, 0, 1.3], [0, 0, -1.3]];
  if (sides === 12) {
    for (const a of s) for (const b of s) for (const c of s) v.push([a, b, c]);
    for (const a of s) for (const b of s) v.push([0, a / PHI, b * PHI], [a / PHI, b * PHI, 0], [a * PHI, 0, b / PHI]);
    return v.map(p => p.map(x => x * 0.75));
  }
  if (sides === 20) { for (const a of s) for (const b of s) v.push([0, a, b * PHI], [a, b * PHI, 0], [a * PHI, 0, b]); return v.map(p => p.map(x => x * 0.72)); }
  // d10 (and d100): a pentagonal trapezohedron.
  v.push([0, 1.3, 0], [0, -1.3, 0]);
  for (let k = 0; k < 10; k++) v.push([Math.cos(k * Math.PI / 5) * 1.1, k % 2 ? -0.13 : 0.13, Math.sin(k * Math.PI / 5) * 1.1]);
  return v;
}
function dieShape(sides) {
  const key = [4, 6, 8, 12, 20].includes(sides) ? sides : 10;
  if (DIE_SHAPES[key]) return DIE_SHAPES[key];
  const v = dieCorners(key), faces = [], seen = new Set();
  const sub = (a, b) => [a[0] - b[0], a[1] - b[1], a[2] - b[2]], dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
  const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
  for (let i = 0; i < v.length; i++) for (let j = i + 1; j < v.length; j++) for (let k = j + 1; k < v.length; k++) {
    let n = cross(sub(v[j], v[i]), sub(v[k], v[i]));
    const len = Math.hypot(...n);
    if (len < 1e-6) continue;
    n = n.map(x => x / len);
    const d = dot(n, v[i]);
    let above = 0, below = 0;
    for (const p of v) { const e = dot(n, p) - d; if (e > 0.03) above++; else if (e < -0.03) below++; }
    if (above && below) continue;
    if (above) { n = n.map(x => -x); }
    const on = v.map((p, idx) => [p, idx]).filter(([p]) => Math.abs(dot(n, p) - dot(n, v[i])) <= 0.03).map(([, idx]) => idx);
    const id = on.slice().sort((a, b) => a - b).join(',');
    if (seen.has(id)) continue;
    seen.add(id);
    const c = on.reduce((m, idx) => [m[0] + v[idx][0] / on.length, m[1] + v[idx][1] / on.length, m[2] + v[idx][2] / on.length], [0, 0, 0]);
    const u = sub(v[on[0]], c), w = cross(n, u);
    on.sort((a, b) => Math.atan2(dot(sub(v[a], c), w), dot(sub(v[a], c), u)) - Math.atan2(dot(sub(v[b], c), w), dot(sub(v[b], c), u)));
    faces.push({idx:on, n});
  }
  return DIE_SHAPES[key] = {v, faces};
}
// The dice in a roll's text ("2d20kh1 [17, (4)] + 1d6 [3]"): [{sides, value, dropped}].
function rollDice(text) {
  const out = [], re = /\d*d(\d+)\S*\s*\[([^\]]*)\]/g;
  let m;
  while ((m = re.exec(text || '')) && out.length < 8)
    for (const v of m[2].split(',').map(x => x.trim()).filter(Boolean)) {
      if (out.length >= 8) break;
      out.push({sides:+m[1], value:v.replace(/[()~]/g, ''), dropped:/^[(~]/.test(v)});
    }
  return out;
}
let diceAnim = null;
function throwDice(x) {
  if (!dice3d || (window.matchMedia && matchMedia('(prefers-reduced-motion: reduce)').matches)) return;
  const list = rollDice(x.text);
  if (!list.length) return;
  const who = rollParts(x).who, m = party.find(p => p.sheet.character.name === who);
  const color = x.who === 'DM' ? '#777777' : (m && m.sheet.character.diceColor) || '#b8862b';
  let cv = document.getElementById('dice3d');
  if (!cv) {
    cv = document.createElement('canvas');
    cv.id = 'dice3d';
    cv.style.cssText = 'position:fixed;left:0;right:0;bottom:5.5em;margin:auto;width:min(96vw,560px);height:150px;pointer-events:none;z-index:6';
    document.body.appendChild(cv);
  }
  const dpr = window.devicePixelRatio || 1;
  cv.width = cv.clientWidth * dpr; cv.height = cv.clientHeight * dpr;
  diceAnim = {start:performance.now(), color, dice:list.map((d, i) => ({...d, ax:Math.random() * 6, ay:Math.random() * 6, vx:8 + Math.random() * 6, vy:6 + Math.random() * 6, i}))};
  requestAnimationFrame(drawDice);
}
function shade(hex, f) {
  const n = parseInt(hex.slice(1), 16), c = [n >> 16, (n >> 8) & 255, n & 255].map(x => Math.max(0, Math.min(255, Math.round(x * f))));
  return 'rgb(' + c.join(',') + ')';
}
function drawDice(now) {
  const a = diceAnim, cv = document.getElementById('dice3d');
  if (!a || !cv) return;
  const t = (now - a.start) / 1000, ctx = cv.getContext('2d'), W = cv.width, H = cv.height, n = a.dice.length;
  ctx.clearRect(0, 0, W, H);
  if (t > 2.6) { cv.remove(); diceAnim = null; return; }
  ctx.globalAlpha = t > 2.2 ? Math.max(0, (2.6 - t) / 0.4) : 1;
  const roll = Math.min(1, t / 1.1), ease = 1 - Math.pow(1 - roll, 3), size = Math.min(H * 0.32, W / (n * 2.6));
  for (const d of a.dice) {
    const cx = W / 2 + (d.i - (n - 1) / 2) * size * 2.5 - (1 - ease) * W * 0.35, cy = H / 2 + Math.sin(ease * Math.PI * 2) * (1 - ease) * H * 0.25;
    const rx = d.ax + d.vx * ease, ry = d.ay + d.vy * ease, sx = Math.sin(rx), cxr = Math.cos(rx), sy = Math.sin(ry), cyr = Math.cos(ry);
    const rot = p => { const y = p[1] * cxr - p[2] * sx, z = p[1] * sx + p[2] * cxr; return [p[0] * cyr + z * sy, y, -p[0] * sy + z * cyr]; };
    const shape = dieShape(d.sides), pts = shape.v.map(rot);
    const faces = shape.faces.map(f => ({f, n:rot(f.n), z:f.idx.reduce((s, k) => s + pts[k][2], 0) / f.idx.length})).filter(o => o.n[2] > 0).sort((p, q) => p.z - q.z);
    for (const o of faces) {
      ctx.beginPath();
      o.f.idx.forEach((k, j) => { const X = cx + pts[k][0] * size, Y = cy - pts[k][1] * size; if (j) ctx.lineTo(X, Y); else ctx.moveTo(X, Y); });
      ctx.closePath();
      ctx.fillStyle = shade(a.color, (d.dropped ? 0.45 : 0.55) + 0.6 * Math.max(0, o.n[2] * 0.8 + o.n[1] * 0.3));
      ctx.fill();
      ctx.strokeStyle = shade(a.color, 0.35);
      ctx.lineWidth = Math.max(1, size / 30);
      ctx.stroke();
    }
    if (roll >= 1) { // settled: the number
      ctx.font = 'bold ' + Math.round(size * 0.8) + 'px Georgia, serif';
      ctx.textAlign = 'center'; ctx.textBaseline = 'middle';
      ctx.lineWidth = Math.max(2, size / 10); ctx.strokeStyle = 'rgba(0,0,0,.75)';
      ctx.strokeText(d.value, cx, cy); ctx.fillStyle = d.dropped ? '#bbb' : '#fff'; ctx.fillText(d.value, cx, cy);
    }
  }
  ctx.globalAlpha = 1;
  requestAnimationFrame(drawDice);
}
function renderFeed() {
  let r = '';
  checkFlash();
  const flash = Date.now() < flashUntil ? (flashNat === 20 ? ' nat20' : ' nat1') : '';
  if (feed.length) r = '<div class="last' + flash + '">' + esc(feedLine(feed[0])) + ' <span class="muted small">' + esc(feed[0].time) + '</span></div>' +
    feed.slice(1, 3).map(x => '<div class="muted small">' + esc(feedLine(x)) + '</div>').join('');
  else r = '<span class="muted small">' + (party.some(m => m.own) ? 'Tap a score, save, skill or attack on your sheet to roll. The whole party sees the rolls.' : 'The party\'s rolls show here.') + '</span>';
  if (!appOnline) r = '<div class="small" style="color:var(--warn)">The DM\'s app is closed: your changes are saved and reach the DM when it opens.</div>' + r;
  document.getElementById('rolls').innerHTML = r;
  const list = document.getElementById('feedList');
  if (list) list.innerHTML = feedList();
  const side = document.getElementById('feedSide');
  if (side) side.innerHTML = feedSideHtml();
}
// The roll feed sidebar, like D&D Beyond's game log: filter by player and kind; tap a roll for its dice.
let feedWho = '', feedKind = '', feedOpenKey = '';
function rollParts(x) {
  const t = x.text || '', m = /^(.*?): (.*)$/.exec(t);
  const who = x.who === 'DM' ? 'DM' : m ? m[1] : '';
  const rest = x.who === 'DM' ? t : m ? m[2] : t;
  const at = rest.search(/(^|: )[^:]*\[[^\]]*\][^:]*=\s*-?\d+\s*$/);
  const label = at > 0 ? rest.slice(0, at) : '';
  const roll = at > 0 ? rest.slice(at).replace(/^: /, '') : rest;
  return {who, label, roll};
}
function rollKindOf(label) { // core rollKind
  const l = label.toLowerCase();
  if (/damage|\(critical\)|sneak attack/.test(l)) return 'damage';
  if (/attack|to hit/.test(l)) return 'attack';
  if (/save|saving throw/.test(l)) return 'save';
  if (/check|initiative/.test(l) || SKILLS.some(([n]) => l.indexOf(n.toLowerCase()) === 0) ||
      ['strength', 'dexterity', 'constitution', 'intelligence', 'wisdom', 'charisma'].some(a => l.indexOf(a) === 0)) return 'check';
  return 'other';
}
// "2d20kh1 [17, (4)] + 5 = 22": each die (dropped ones struck through), the modifiers and the total.
function rollDetails(roll) {
  let h = '<div class="dets">';
  const re = /(\d*d\d+\S*)\s*\[([^\]]*)\]/g;
  let m;
  while ((m = re.exec(roll))) {
    const sides = (/d(\d+)/.exec(m[1]) || [])[1];
    h += '<div><span class="muted">' + esc(m[1]) + '</span> ' + m[2].split(',').map(v => v.trim()).filter(Boolean).map(v => {
      const dropped = /^[(~]/.test(v), n = parseInt(v.replace(/[()~]/g, ''), 10);
      const cls = dropped ? ' drop' : sides === '20' && n === 20 ? ' crit' : sides === '20' && n === 1 ? ' fail' : '';
      return '<span class="die' + cls + '" title="' + (dropped ? 'dropped' : 'd' + sides) + '">' + esc(v.replace(/[()~]/g, '')) + '</span>';
    }).join('') + '</div>';
  }
  const mods = roll.replace(re, '').replace(/=\s*-?\d+\s*$/, '').match(/[+-]\s*\d+(?!\s*d)/g);
  if (mods) h += '<div><span class="muted">Modifiers</span> ' + esc(mods.map(x => x.replace(/\s+/g, '')).join(' ')) + '</div>';
  const total = /=\s*(-?\d+)\s*$/.exec(roll);
  if (total) h += '<div><span class="muted">Total</span> <b>' + total[1] + '</b></div>';
  return h + '</div>';
}
function feedSideHtml() {
  if (!feed.length) return '<p class="muted small">No rolls yet.</p>';
  const parts = feed.map(x => Object.assign(rollParts(x), {x}));
  const people = [...new Set(parts.map(p => p.who).filter(Boolean))];
  let h = '<div class="row small" style="margin-bottom:6px"><select onchange="feedWho = this.value; renderFeed()"><option value="">Everyone</option>' +
    people.map(n => '<option' + (feedWho === n ? ' selected' : '') + '>' + esc(n) + '</option>').join('') + '</select>' +
    '<select onchange="feedKind = this.value; renderFeed()">' + [['', 'All rolls'], ['attack', 'Attacks'], ['damage', 'Damage'], ['save', 'Saves'], ['check', 'Checks'], ['other', 'Other']]
      .map(([k, n]) => '<option value="' + k + '"' + (feedKind === k ? ' selected' : '') + '>' + n + '</option>').join('') + '</select></div>';
  const shownList = parts.filter(p => (!feedWho || p.who === feedWho) && (!feedKind || rollKindOf(p.label) === feedKind));
  if (!shownList.length) return h + '<p class="muted small">No rolls match.</p>';
  for (const p of shownList) {
    const key = p.x.time + '|' + p.x.text, open = key === feedOpenKey;
    h += '<div class="entry small" style="cursor:pointer" onclick=\'feedOpenKey = feedOpenKey === ' + esc(JSON.stringify(key)) + ' ? "" : ' + esc(JSON.stringify(key)) + '; renderFeed()\'>' +
      '<span class="muted">' + esc(p.x.time) + (p.who ? ' · ' + esc(p.who) : '') + '</span><div class="r">' + (p.label ? '<b>' + esc(p.label) + '</b> ' : '') + esc(p.roll) + '</div>' +
      (open ? rollDetails(p.roll) : '') + '</div>';
  }
  return h;
}
function toggleFeed(on) {
  document.body.classList.toggle('feedopen', on);
  try { localStorage.setItem('feedOpen', on ? '1' : '0'); } catch (e) {}
}
// The dice roller: a sidebar on the left (your own sheet only), like the feed on the right.
function toggleDice(on) {
  document.body.classList.toggle('diceopen', on);
  try { localStorage.setItem('diceOpen', on ? '1' : '0'); } catch (e) {}
}
function renderDice() {
  const el = document.getElementById('diceSide');
  document.body.classList.toggle('canroll', !!(sheet && own && !lvl && !editing));
  if (!el || !sheet || !own) return;
  const a = document.activeElement;
  if (a && a.id === 'formula') return; // typing a formula
  el.innerHTML = dice(sheet.character);
}
document.addEventListener('click', e => { // a tap beside a slide-in closes it
  if (window.innerWidth >= 1200 || !e.target.closest) return;
  if (document.body.classList.contains('feedopen') && !e.target.closest('#feed, #rolls, #feedBtn')) toggleFeed(false);
  if (document.body.classList.contains('diceopen') && !e.target.closest('#dice, #diceBtn')) toggleDice(false);
});
(function () {
  let stored = null, dice = null;
  try { stored = localStorage.getItem('feedOpen'); dice = localStorage.getItem('diceOpen'); } catch (e) {}
  if (stored === '1' || (stored === null && window.innerWidth >= 1200)) document.body.classList.add('feedopen');
  if (dice === '1' || (dice === null && window.innerWidth >= 1200)) document.body.classList.add('diceopen');
})();
function feedList() {
  if (!feed.length) return '<p class="muted small">No rolls yet.</p>';
  return feed.map(x => '<div class="row small"><span class="muted">' + esc(x.time) + '</span><span class="grow">' + esc(feedLine(x)) + '</span></div>').join('');
}
// Edit mode: a copy of the sheet that the form changes; Save sends the parts a player may edit.
let editing = null;
const EDIT_KEYS = ['player','species','background','alignment','experience','classes','abilities','saveProficient','skills','jackOfAllTrades',
  'armorProficiencies','weaponProficiencies','toolProficiencies','languages','senses','resistances','immunities','vulnerabilities','saveNotes','masteries','armorClass','maxHp','speed','initiativeOverride',
  'passivePerceptionOverride','spellcastingAbility','slotsMax','pactSlots','pactLevel','resources','attacks','spells','features'];
function startEdit() { editing = JSON.parse(JSON.stringify(sheet.character)); render(); window.scrollTo(0, 0); }
function editedPart(c) { const e = {}; for (const k of EDIT_KEYS) e[k] = c[k]; return JSON.stringify(e); }
function stopEdit(save) {
  const changed = editedPart(editing) !== editedPart(sheet.character);
  if (save && changed) {
    const e = JSON.parse(editedPart(editing));
    for (const k of Object.keys(e.skills)) if (!e.skills[k]) delete e.skills[k];
    send({op:'edit', character:e});
  } else if (!save && changed && !confirm('Throw away your changes?')) return;
  editing = null; render(); window.scrollTo(0, 0);
}
function getP(path) { return path.split('.').reduce((o, p) => (o == null ? o : o[p]), editing); }
function setF(path, el) {
  const parts = path.split('.'), key = parts.pop();
  const o = parts.reduce((x, p) => x[p], editing);
  const t = el.dataset.t;
  let v = el.type === 'checkbox' ? el.checked : el.value;
  if (t === 'n') v = parseInt(v, 10) || 0;
  else if (t === 'opt') { v = parseInt(v, 10); if (isNaN(v)) v = null; }
  else if (t === 'list') v = v.split(',').map(x => x.trim()).filter(x => x);
  o[key] = v;
}
const onF = path => ' onchange=\'setF(' + esc(JSON.stringify(path)) + ', this)\'';
function inp(label, path, t, extra) {
  const v = getP(path);
  const text = t === 'list' ? (v || []).join(', ') : v == null ? '' : v;
  return '<label class="f' + (t === 'list' ? ' wide' : '') + '"><span class="muted small">' + label + '</span><input type="' + (t === 'n' || t === 'opt' ? 'number' : 'text') +
    '" data-t="' + (t || 's') + '" value="' + esc(text) + '"' + onF(path) + ' ' + (extra || '') + '></label>';
}
function chk(label, path) { return '<label class="c"><input type="checkbox" ' + (getP(path) ? 'checked' : '') + onF(path) + '> ' + label + '</label>'; }
function area(label, path) { return '<label class="f wide"><span class="muted small">' + label + '</span><textarea data-t="s"' + onF(path) + '>' + esc(getP(path)) + '</textarea></label>'; }
function pick(label, path, options, t) {
  const v = getP(path);
  return '<label class="f"><span class="muted small">' + label + '</span><select data-t="' + (t || 's') + '"' + onF(path) + '>' +
    options.map(([value, text]) => '<option value="' + esc(value) + '"' + (String(v == null ? '' : v) === String(value) ? ' selected' : '') + '>' + esc(text) + '</option>').join('') + '</select></label>';
}
// A list of rows (classes, attacks...): fields are [label, key, kind].
function rows(title, key, fields, blank) {
  let h = '<h2>' + title + '</h2>';
  editing[key].forEach((x, i) => {
    const at = key + '.' + i + '.';
    h += '<div class="card editrow">' + fields.map(([label, k, t, extra]) => t === 'chk' ? chk(label, at + k) : t === 'area' ? area(label, at + k) :
      t && t.map ? pick(label, at + k, t, 'n') : inp(label, at + k, t, extra)).join('') +
      '<button class="link muted x" title="Remove" onclick="editing.' + key + '.splice(' + i + ', 1); render()">×</button></div>';
  });
  return h + '<button onclick=\'editing.' + key + '.push(' + esc(JSON.stringify(blank)) + '); render()\'>+ Add</button>';
}
function editForm() {
  const levels = [...Array(10).keys()].map(l => [l, l === 0 ? 'Cantrip' : 'Level ' + l]);
  let h = '<div class="editbar row"><h1 class="grow">Editing ' + esc(editing.name) + '</h1><button onclick="stopEdit(false)">Cancel</button>' +
    '<button class="primary" onclick="stopEdit(true)">Save</button></div>';
  h += '<p class="muted small">Your DM sees each change and can undo it.</p><h2>Basics</h2><div class="card">' + inp('Player', 'player') + inp('Species', 'species') +
    inp('Background', 'background') + inp('Alignment', 'alignment') + inp('Experience', 'experience', 'n', 'min="0"') + '</div>';
  h += rows('Classes', 'classes', [['Class', 'name'], ['Subclass', 'subclass'], ['Level', 'level', 'n', 'min="1" max="20"'],
    ['Hit die', 'hitDie', [[6, 'd6'], [8, 'd8'], [10, 'd10'], [12, 'd12']]]], {name:'', subclass:'', level:1, hitDie:8, hitDiceUsed:0});
  h += '<h2>Abilities and saves</h2><div class="card">';
  for (let i = 0; i < 6; i++) h += '<span style="display:inline-flex;flex-direction:column;margin-right:8px">' + inp(ABIL[i], 'abilities.' + i, 'n', 'min="1" max="30"') + chk('Save', 'saveProficient.' + i) + '</span>';
  h += '</div><h2>Skills</h2><div class="card">' + chk('Jack of All Trades (half proficiency in the rest)', 'jackOfAllTrades') + '<br>';
  for (const [name] of SKILLS) h += pick(name, 'skills.' + name, [[0, 'Not proficient'], [1, 'Proficient'], [2, 'Expertise']], 'n');
  h += '</div><h2>Combat</h2><div class="card">' + inp('Armor class', 'armorClass', 'n', 'min="0"') + inp('Max HP', 'maxHp', 'n', 'min="1"') +
    inp('Speed (ft.)', 'speed', 'n', 'min="0"') + inp('Initiative', 'initiativeOverride', 'opt', 'placeholder="auto"') +
    inp('Passive Perception', 'passivePerceptionOverride', 'opt', 'placeholder="auto"') + '<div class="muted small">Leave initiative and passive Perception empty to work them out from your scores.</div></div>';
  h += '<h2>Spellcasting</h2><div class="card">' + pick('Spellcasting ability', 'spellcastingAbility', [['', 'None']].concat(KEYS.map((k, i) => [k, ABIL[i]]))) + '<br>';
  for (let i = 0; i < 9; i++) h += inp('Level ' + (i + 1) + ' slots', 'slotsMax.' + i, 'n', 'min="0" max="9"');
  h += '<br>' + inp('Pact slots', 'pactSlots', 'n', 'min="0" max="9"') + inp('Pact slot level', 'pactLevel', 'n', 'min="0" max="9"') + '</div>';
  h += '<h2>Proficiencies and senses</h2><div class="card"><div class="muted small">Separate with commas.</div>' + inp('Armor', 'armorProficiencies', 'list') +
    inp('Weapons', 'weaponProficiencies', 'list') + inp('Tools', 'toolProficiencies', 'list') + inp('Languages', 'languages', 'list') + inp('Senses', 'senses', 'list') + (c.edition === 2024 ? inp('Weapon masteries', 'masteries', 'list') : '') +
    inp('Resistances', 'resistances', 'list') + inp('Immunities', 'immunities', 'list') + inp('Vulnerabilities', 'vulnerabilities', 'list') +
    inp('Saving throw notes', 'saveNotes', 'list') + '</div>';
  h += rows('Limited-use features', 'resources', [['Name', 'name'], ['Uses', 'max', 'n', 'min="1"'], ['Back on a short rest', 'shortRest', 'chk']],
    {name:'', max:1, used:0, shortRest:false});
  h += rows('Attacks', 'attacks', [['Name', 'name'], ['Hit / DC', 'toHit'], ['Damage', 'damage'], ['Range', 'range'], ['Notes', 'notes']],
    {name:'', toHit:'', damage:'', range:'', notes:''});
  h += rows('Spells', 'spells', [['Name', 'name'], ['Level', 'level', levels], ['Prepared', 'prepared', 'chk'], ['Always prepared', 'alwaysPrepared', 'chk'],
    ['From', 'source'], ['Uses without a slot', 'uses', 'n', 'min="0" max="99"'], ['Back on a short rest', 'shortRest', 'chk'],
    ['Or spends from (limited-use feature)', 'resource']], {name:'', level:0, prepared:false, alwaysPrepared:false, source:'', notes:'', uses:0, used:0, shortRest:false, resource:''});
  h += rows('Features and traits', 'features', [['Name', 'name'], ['From', 'source'], ['Text', 'text', 'area']], {name:'', source:'', text:''});
  return h + '<div class="row" style="margin-top:16px"><span class="grow"></span><button onclick="stopEdit(false)">Cancel</button><button class="primary" onclick="stopEdit(true)">Save</button></div>';
}
// Level up: pick the class (or a new one), hit points, then the new features, spell slots and
// spells from the DM's 5etools data (levelup.json, see core/level_up.h). Saving sends one edit, so
// the DM sees it under Player changes and can undo it.
let lvl = null;
const FULL_CASTERS = ['bard', 'cleric', 'druid', 'sorcerer', 'wizard'], HALF_CASTERS = ['paladin', 'ranger'];
const THIRD_CASTERS = ['eldritch knight', 'arcane trickster'];
const SLOT_TABLE = [[], [2], [3], [4,2], [4,3], [4,3,2], [4,3,3], [4,3,3,1], [4,3,3,2], [4,3,3,3,1], [4,3,3,3,2], [4,3,3,3,2,1],
  [4,3,3,3,2,1], [4,3,3,3,2,1,1], [4,3,3,3,2,1,1], [4,3,3,3,2,1,1,1], [4,3,3,3,2,1,1,1], [4,3,3,3,2,1,1,1,1], [4,3,3,3,3,1,1,1,1],
  [4,3,3,3,3,2,1,1,1], [4,3,3,3,3,2,2,1,1]];
function casterKind(k) {
  const n = k.name.toLowerCase(), sub = (k.subclass || '').toLowerCase();
  // The DM's data says so for homebrew classes and subclasses (and any class that has the field).
  const d = lvl && lvl.data ? dataClass(k.name, sheet.character.edition) : null;
  if (d && d.caster) return d.caster;
  const ds = d && sub ? d.subclasses.find(x => x.name.toLowerCase() === sub) : null;
  if (ds && ds.caster) return ds.caster;
  if (FULL_CASTERS.includes(n)) return 'full';
  if (HALF_CASTERS.includes(n)) return 'half';
  if (n === 'artificer') return 'artificer';
  if (n === 'warlock') return 'pact';
  if (THIRD_CASTERS.some(x => sub.includes(x))) return 'third';
  return '';
}
// Spell slots from the multiclass spellcaster table (a suggestion the player can change).
function suggestedSlots(classes, edition) {
  let level = 0, pact = null;
  for (const k of classes) {
    const kind = casterKind(k);
    if (kind === 'full') level += k.level;
    else if (kind === 'half') level += edition === 2024 ? Math.ceil(k.level / 2) : Math.floor(k.level / 2);
    else if (kind === 'artificer') level += Math.ceil(k.level / 2);
    else if (kind === 'third') level += Math.floor(k.level / 3);
    else if (kind === 'pact') pact = {slots:k.level >= 17 ? 4 : k.level >= 11 ? 3 : k.level >= 2 ? 2 : 1, level:Math.min(5, Math.ceil(k.level / 2))};
  }
  const row = SLOT_TABLE[Math.min(20, level)];
  return {slots:[...Array(9).keys()].map(i => row[i] || 0), pact};
}
async function startLevelUp() {
  lvl = {name:sheet.character.name, data:null, cls:sheet.character.classes.length ? 0 : -1, newName:'', newHitDie:8, subclass:'',
         hpMode:'', hp:null, rollLabel:'', skip:new Set(), spells:new Set(), filter:'', topLevel:0, slots:null, pactSlots:0, pactLevel:0,
         asi:null, later:false};
  resetLevelUp();
  render(); window.scrollTo(0, 0);
  try { const r = await fetch('levelup.json', {cache:'no-store'}); const d = await r.json(); if (lvl) lvl.data = d; }
  catch (e) { if (lvl) lvl.data = {classes:[], spells:{}}; }
  if (lvl) { resetLevelUp(); render(); }
}
function dataClass(name, edition) {
  const all = (lvl.data && lvl.data.classes) || [], n = name.trim().toLowerCase();
  return all.find(k => k.name.toLowerCase() === n && k.edition === edition) || all.find(k => k.name.toLowerCase() === n) || null;
}
// What the current choices mean: the class, its new level, its data and the features that come with it.
function levelUpInfo() {
  const c = sheet.character, existing = lvl.cls >= 0 ? c.classes[lvl.cls] : null;
  const name = existing ? existing.name : lvl.newName;
  const level = existing ? existing.level + 1 : 1;
  const data = name ? dataClass(name, c.edition) : null;
  const hitDie = existing ? existing.hitDie : data ? data.hitDie : lvl.newHitDie;
  const hasSubclass = existing && existing.subclass;
  const needsSubclass = !hasSubclass && data && level >= data.subclassLevel && data.subclasses.length > 0;
  const subName = (hasSubclass ? existing.subclass : lvl.subclass).toLowerCase();
  const sub = !data ? null : !hasSubclass && lvl.subKey ? data.subclasses.find(x => x.name + '|' + x.source === lvl.subKey) :
    subName ? data.subclasses.find(x => x.name.toLowerCase() === subName) ||
              data.subclasses.find(x => x.name.toLowerCase().includes(subName) || subName.includes(x.name.toLowerCase())) : null;
  const features = [];
  if (data) for (const f of data.features) if (f.level === level && !f.optional) features.push({key:'c:' + f.name, name:f.name, from:name + ' ' + level, text:f.text, resource:f.resource});
  if (sub) for (const f of sub.features) if (f.level === level) features.push({key:'s:' + f.name, name:f.name, from:sub.name + ' ' + level, text:f.text, resource:f.resource});
  const classes = c.classes.map(k => Object.assign({}, k));
  if (existing) { classes[lvl.cls].level = level; if (needsSubclass) classes[lvl.cls].subclass = lvl.subclass; }
  else if (name) classes.push({name, subclass:lvl.subclass, level:1, hitDie, hitDiceUsed:0});
  const caster = name ? casterKind({name, subclass:hasSubclass ? existing.subclass : lvl.subclass}) : '';
  // The class's spell list; without one (a homebrew caster, or a casting subclass of a class that has
  // no list, like a Four Elements monk) every spell, if the character casts at all.
  const own = (lvl.data && lvl.data.spells[c.edition + '|' + (data ? data.name : name)]) || [];
  const casts = caster || c.spells.length > 0 || c.slotsMax.some(n => n > 0) || c.pactSlots > 0;
  const allSpells = !own.length && casts && lvl.data ? lvl.data.spells[c.edition + '|*'] || [] : [];
  return {c, name, level, data, hitDie, needsSubclass, sub, features, classes, caster,
          spells:own.length ? own : allSpells, allSpells:!own.length && allSpells.length > 0};
}
// After the class changes: hit points, features, spells and slots start over.
function resetLevelUp() {
  lvl.hpMode = ''; lvl.hp = null; lvl.skip = new Set(); lvl.spells = new Set(); lvl.later = false;
  lvl.asi = {mode:'', picks:[], feat:'', featPick:-1, q:''};
  const info = levelUpInfo(), c = info.c;
  // Without a class list: spells up to the highest slot, else the highest level the character already has.
  lvl.topLevel = Math.max(c.slotsMax.reduce((t, n, i) => n > 0 ? i + 1 : t, 0), c.pactSlots > 0 ? c.pactLevel : 0,
                          ...c.spells.map(x => x.level), 0);
  lvl.slots = c.slotsMax.slice(); lvl.pactSlots = c.pactSlots; lvl.pactLevel = c.pactLevel;
  if (info.caster) {
    const s = suggestedSlots(info.classes, c.edition);
    if (info.caster === 'pact' && s.pact) { lvl.pactSlots = s.pact.slots; lvl.pactLevel = s.pact.level; }
    else if (info.caster !== 'pact') lvl.slots = s.slots;
  }
}
// Multiclassing requirements (core multiclassRequirements): 13 in each ability, "str|dex" = either one.
const MULTICLASS = {artificer:['int'], barbarian:['str'], bard:['cha'], cleric:['wis'], druid:['wis'], fighter:['str|dex'], monk:['dex', 'wis'],
  paladin:['str', 'cha'], ranger:['dex', 'wis'], rogue:['dex'], sorcerer:['cha'], warlock:['cha'], wizard:['int']};
function multiclassOk(c, name) {
  if (!(c.settings || {}).multiclassRules) return true;
  return (MULTICLASS[String(name).toLowerCase()] || []).every(need => need.split('|').some(k => c.abilities[KEYS.indexOf(k)] >= 13));
}
function mcText(name) { return (MULTICLASS[String(name).toLowerCase()] || []).map(n => n.toUpperCase().replace('|', ' or ') + ' 13').join(' and '); }
function setLevelUpClass(value) {
  if (value === 'new') lvl.cls = -1; else lvl.cls = +value;
  lvl.subclass = ''; lvl.subKey = ''; resetLevelUp(); render();
}
function levelUpHp(mode) {
  const info = levelUpInfo(), con = derive(info.c).modifiers[2];
  lvl.hpMode = mode;
  if (mode === 'average') lvl.hp = Math.max(1, Math.floor(info.hitDie / 2) + 1 + con);
  else if (mode === 'manual') lvl.hp = null;
  else if (mode === 'roll') {
    lvl.hpMode = 'rolling';
    lvl.rollLabel = 'Hit points for ' + info.name + ' ' + info.level;
    lvl.rollsBefore = (sheet.rolls || []).length ? sheet.rolls[0] : '';
    send({op:'roll', formula:'1d' + info.hitDie + (con ? sign(con) : ''), label:lvl.rollLabel, taleSpire:false});
  }
  render();
}
// The roll comes back in the player's own roll list ("Hit points for Wizard 5: 1d6+2 = 6").
function levelUpRollArrived() {
  const m = party.find(x => x.own && x.sheet.character.name === lvl.name);
  if (!m) return;
  const line = (m.sheet.rolls || []).find(x => x.indexOf(lvl.rollLabel + ':') === 0);
  if (!line) return;
  const total = /=\s*(-?\d+)\s*$/.exec(line);
  lvl.hpMode = 'rolled';
  lvl.rollText = line;
  lvl.hp = total ? Math.max(1, parseInt(total[1], 10)) : null;
  if (lvl.hp === null) lvl.hpMode = 'manual';
  setTimeout(render, 0);
}
// The new spells the level grants: cantrips from the class's cantrip table, spells from its known (or
// prepared) table, a wizard's two spellbook spells (six at 1st level) when neither exists.
function spellNeeds(info) {
  const k = info.data, i = info.level - 1;
  const diff = t => Array.isArray(t) ? Math.max(0, (t[i] || 0) - (i > 0 ? t[i - 1] || 0 : 0)) : 0;
  // Prepared casters (Cleric, Druid...) learn no spells: they prepare from the class list. Known casters
  // learn as their table grows; a Wizard copies two a level into the spellbook.
  let spells = 0;
  const kind = k ? spellStyle(k.name) : '';
  if (kind === 'spellbook') spells = info.level === 1 ? 6 : 2;
  else if (kind === 'known' && k.known) spells = diff(k.known);
  else if (kind === 'known' && k.prepared && k.prepared.table) spells = diff(k.prepared.table);
  else if (!kind && k && k.known) spells = diff(k.known);
  return {cantrips:k ? diff(k.cantrips) : 0, spells};
}
function levelUpTop(info) {
  if (info.allSpells) return lvl.topLevel;
  let top = 0;
  lvl.slots.forEach((n, i) => { if (n > 0) top = i + 1; });
  return lvl.pactSlots > 0 ? Math.max(top, lvl.pactLevel) : top;
}
// The spells the character can still take (not on the sheet, up to the highest slot), sorted.
function levelUpChoices(info) {
  const known = new Set(info.c.spells.map(x => x.name.toLowerCase())), top = levelUpTop(info);
  return info.spells.filter(([n, l]) => l <= top && !known.has(n.toLowerCase())).sort((a, b) => a[1] - b[1] || a[0].localeCompare(b[0]));
}
function spellCounts(info) {
  const choices = levelUpChoices(info), n = spellNeeds(info);
  const picked = choices.filter(([name]) => lvl.spells.has(name));
  const has = {cantrips:choices.filter(x => x[1] === 0).length, spells:choices.filter(x => x[1] > 0).length};
  return {need:{cantrips:Math.min(n.cantrips, has.cantrips), spells:Math.min(n.spells, has.spells)},
          picked:{cantrips:picked.filter(x => x[1] === 0).length, spells:picked.filter(x => x[1] > 0).length}};
}
function spellCountText(info) {
  const s = spellCounts(info), part = (k, word) => s.need[k] ? word + ' ' + s.picked[k] + ' / ' + s.need[k] : s.picked[k] ? word + ' ' + s.picked[k] : '';
  return [part('cantrips', 'Cantrips'), part('spells', 'Spells')].filter(x => x).join(' · ') || '0 picked';
}
// One list for the level up and the Manage spells drawer: spells grouped by level, a button on each.
function spellGroups(list, q, top, button) {
  let h = '', level = -1;
  for (const [name, l] of list) {
    if (l > top || (q && !name.toLowerCase().includes(q))) continue;
    if (l !== level) { level = l; h += '<div class="muted small" style="margin-top:8px">' + (l === 0 ? 'CANTRIPS' : ORD(l).toUpperCase() + ' LEVEL') + '</div>'; }
    h += '<div class="mrow"><span class="grow">' + esc(name) + '</span>' + button(name, l) + '</div>';
  }
  return h;
}
function levelUpSpellList() {
  const info = levelUpInfo();
  const h = spellGroups(levelUpChoices(info), lvl.filter.trim().toLowerCase(), 9, name => {
    const on = lvl.spells.has(name);
    return '<button class="' + (on ? 'on' : '') + '" onclick=\'toggleLevelUpSpell(' + esc(JSON.stringify(name)) + ')\'>' + (on ? 'Picked' : 'Pick') + '</button>';
  });
  return h || '<p class="muted small">No spells match.</p>';
}
function toggleLevelUpSpell(name) {
  if (lvl.spells.has(name)) lvl.spells.delete(name); else lvl.spells.add(name);
  filterLevelUpSpells(lvl.filter);
}
function filterLevelUpSpells(text) {
  lvl.filter = text;
  const el = document.getElementById('lvlSpells');
  if (el) el.innerHTML = levelUpSpellList();
  updateLevelUpReady();
}

// Ability score improvement: +2 to one score, +1 to two, or a feat the character qualifies for.
const ABBR = ['STR', 'DEX', 'CON', 'INT', 'WIS', 'CHA'];
function asiFeature(info) {
  return info.features.find(f => (f.name === 'Ability Score Improvement' || f.name === 'Epic Boon') && !lvl.skip.has(f.key)) || null;
}
function totalLevel(info) { return info.classes.reduce((n, k) => n + k.level, 0); }
// null when the character can't take the feat, else a note on what to check by hand ('' for nothing).
function featCheck(f, c, info) {
  const lower = s => String(s).toLowerCase(), strip = s => lower(typeof s === 'string' ? s : (s && s.name) || '').split('|')[0];
  const featureNames = c.features.map(x => lower(x.name));
  const proficient = (t, n) => ((t === 'armor' ? c.armorProficiencies : t === 'weapon' ? c.weaponProficiencies : c.toolProficiencies) || [])
    .some(x => lower(x).includes(lower(n)));
  const notes = [];
  for (const [kind, v] of Object.entries(f.pre || {})) {
    if (kind === 'level') {
      const need = typeof v === 'number' ? v : v.level, cls = v && v.class && v.class.name;
      const k = cls ? info.classes.find(x => lower(x.name) === lower(cls)) : null;
      if (cls ? !k || k.level < need : totalLevel(info) < need) return null;
    } else if (kind === 'ability') {
      if (!v.some(o => Object.entries(o).every(([a, n]) => (c.abilities[KEYS.indexOf(a)] || 0) >= n))) return null;
    } else if (kind.indexOf('spellcasting') === 0) {
      if (!(info.classes.some(k => casterKind(k)) || c.spells.length || c.slotsMax.some(n => n > 0) || c.pactSlots > 0)) return null;
    } else if (kind === 'race') {
      if (!v.some(r => lower(c.species).includes(lower(r.name || '')))) return null;
    } else if (kind === 'feature') {
      if (!v.some(n => featureNames.some(x => x.includes(strip(n))))) return null;
    } else if (kind === 'feat') {
      if (!v.some(n => featureNames.includes(strip(n)))) return null;
    } else if (kind === 'proficiency') {
      if (!v.some(o => Object.entries(o).every(([t, n]) => proficient(t, n)))) return null;
    } else if (kind === 'campaign') notes.push('Campaign: ' + [].concat(v).join(', '));
    else if (kind === 'other' || kind === 'otherSummary') notes.push(typeof v === 'string' ? v : v.entrySummary || v.entry || 'see the text');
  }
  return notes.join(' · ');
}
function featOptions(info) {
  const c = info.c, all = ((lvl.data.feats || {})[c.edition]) || [], boon = asiFeature(info).name === 'Epic Boon';
  const taken = new Set(c.features.map(x => x.name.toLowerCase())), out = [];
  for (const f of all) {
    if (c.edition === 2024 && !(f.category === 'Epic Boon feat' || (!boon && f.category === 'General feat'))) continue;
    if (taken.has(f.name.toLowerCase()) && !f.repeatable) continue;
    const note = featCheck(f, c, info);
    if (note !== null) out.push(Object.assign({key:f.name + '|' + f.source, note}, f));
  }
  return out.sort((a, b) => a.name.localeCompare(b.name) || a.source.localeCompare(b.source));
}
function chosenFeat(info) { return lvl.asi.feat ? featOptions(info).find(f => f.key === lvl.asi.feat) || null : null; }
// What a feat does to the scores: fixed increases, a choice ("+1 to STR or DEX"), and the cap.
function featGrant(f) {
  const a = f && Array.isArray(f.ability) && f.ability[0];
  if (!a) return null;
  const g = {fixed:{}, choose:null, max:a.max || 20};
  for (const [k, n] of Object.entries(a)) { const i = KEYS.indexOf(k); if (i >= 0 && typeof n === 'number') g.fixed[i] = n; }
  if (a.choose && a.choose.from) g.choose = a.choose.from.map(k => KEYS.indexOf(k)).filter(i => i >= 0);
  return g;
}
// The change to each score, or null while the choice isn't made.
function asiChanges(info) {
  const a = lvl.asi, d = [0, 0, 0, 0, 0, 0];
  let max = 20;
  if (a.mode === 'two' && a.picks.length === 1) d[a.picks[0]] = 2;
  else if (a.mode === 'split' && a.picks.length === 2) { d[a.picks[0]] = 1; d[a.picks[1]] = 1; }
  else if (a.mode === 'feat') {
    const f = chosenFeat(info);
    if (!f) return null;
    const g = featGrant(f);
    if (g) {
      max = g.max;
      for (const [i, n] of Object.entries(g.fixed)) d[i] += n;
      if (g.choose) { if (!g.choose.includes(a.featPick)) return null; d[a.featPick] += 1; }
    }
  } else return null;
  return d.map((n, i) => Math.max(0, Math.min(n, max - info.c.abilities[i])));
}
function asiText(d) { return d.map((n, i) => n ? ABBR[i] + ' +' + n : '').filter(x => x).join(', '); }
function conHpGain(info, d) {
  const c = info.c, mod = s => Math.floor((s - 10) / 2);
  return (mod(c.abilities[2] + d[2]) - mod(c.abilities[2])) * totalLevel(info);
}
function asiPreview(info, d) {
  const c = info.c, before = Object.assign({}, c, {classes:info.classes});
  const after = Object.assign({}, before, {abilities:c.abilities.map((s, i) => s + d[i])});
  const b = derive(before), n = derive(after);
  let h = '<div class="row small" style="margin-top:8px">';
  d.forEach((x, i) => { if (x) h += '<span class="chip">' + ABBR[i] + ' ' + c.abilities[i] + ' → ' + after.abilities[i] + ' (' + sign(n.modifiers[i]) + ')</span>'; });
  const hp = conHpGain(info, d);
  if (hp) h += '<span class="chip">Max HP ' + sign(hp) + '</span>';
  if (c.spellcastingAbility && n.spellDc !== b.spellDc) h += '<span class="chip">Save DC ' + b.spellDc + ' → ' + n.spellDc + ' · attack ' + sign(n.spellAttack) + '</span>';
  if (n.modifiers[1] !== b.modifiers[1]) h += '<span class="chip">Initiative ' + sign(n.initiative) + '</span><span class="chip">AC ' + c.armorClass + ': check it, DEX changed</span>';
  return h + '</div>';
}
function asiPick(mode, i) {
  const a = lvl.asi;
  if (mode === 'two') a.picks = a.mode === 'two' && a.picks[0] === i ? [] : [i];
  else if (a.mode === 'split' && a.picks.includes(i)) a.picks = a.picks.filter(x => x !== i);
  else a.picks = (a.mode === 'split' ? a.picks : []).concat([i]).slice(-2);
  a.mode = a.picks.length ? mode : '';
  a.feat = ''; a.featPick = -1;
  render();
}
function pickFeat(key) {
  const a = lvl.asi;
  a.feat = a.feat === key ? '' : key; a.featPick = -1; a.picks = [];
  a.mode = a.feat ? 'feat' : '';
  render();
}
function featRows(info) {
  const q = lvl.asi.q.trim().toLowerCase();
  const list = featOptions(info).filter(f => !q || f.name.toLowerCase().includes(q) || f.text.toLowerCase().includes(q));
  if (!list.length) return '<p class="muted small">' + ((lvl.data.feats || {})[info.c.edition] ? 'No feats match.' : 'The DM\'s app has no feat data.') + '</p>';
  return list.map(f => {
    const on = lvl.asi.feat === f.key, g = featGrant(f);
    const fixed = g ? asiText([0, 1, 2, 3, 4, 5].map(i => g.fixed[i] || 0)) : '';
    return '<div class="mrow"><span class="grow">' + esc(f.name) + ' <span class="muted small">' + esc(f.source) + (fixed ? ' · ' + fixed : '') +
      (g && g.choose ? ' · +1 ' + g.choose.map(i => ABBR[i]).join('/') : '') + (f.note ? ' · ' + esc(f.note) : '') + '</span></span>' +
      '<button class="' + (on ? 'on' : '') + '" onclick=\'pickFeat(' + esc(JSON.stringify(f.key)) + ')\'>' + (on ? 'Chosen' : 'Choose') + '</button></div>';
  }).join('');
}
function filterFeats(text) { lvl.asi.q = text; document.getElementById('featList').innerHTML = featRows(levelUpInfo()); }
function asiSection(info, n) {
  const f = asiFeature(info);
  if (!f) return '';
  const a = lvl.asi, c = info.c, boon = f.name === 'Epic Boon';
  let h = '<h2>' + n + '. ' + (boon ? 'Epic boon' : 'Ability score improvement') + '</h2><div class="card">';
  if (!boon) {
    const row = (mode, label, amount) => '<div class="muted small" style="margin-top:4px">' + label + '</div><div class="row">' + KEYS.map((k, i) => {
      const on = a.mode === mode && a.picks.includes(i);
      return '<button class="' + (on ? 'on' : '') + '"' + (!on && c.abilities[i] + amount > ((c.settings || {}).abilityCap || 20) ? ' disabled' : '') + ' onclick="asiPick(\'' + mode + '\', ' + i + ')">+' + amount + ' ' + ABBR[i] +
        ' <span class="muted small">' + c.abilities[i] + '</span></button>';
    }).join('') + '</div>';
    h += row('two', '+2 to one score', 2) + row('split', '+1 to two scores', 1) + '<div class="muted small" style="margin-top:10px">Or take a feat</div>';
  }
  h += '<input placeholder="Search feats" value="' + esc(a.q) + '" oninput="filterFeats(this.value)"><div id="featList" style="max-height:320px;overflow:auto">' + featRows(info) + '</div>';
  const feat = a.mode === 'feat' ? chosenFeat(info) : null;
  if (feat) {
    const g = featGrant(feat);
    h += '<details open><summary>' + esc(feat.name) + '</summary><div class="pre small">' + esc(feat.text) + '</div></details>';
    if (g && g.choose)
      h += '<div class="muted small">Increase one score by 1</div><div class="row">' + g.choose.map(i =>
        '<button class="' + (a.featPick === i ? 'on' : '') + '"' + (c.abilities[i] >= g.max ? ' disabled' : '') + ' onclick="lvl.asi.featPick = ' + i + '; render()">+1 ' + ABBR[i] +
        ' <span class="muted small">' + c.abilities[i] + '</span></button>').join('') + '</div>';
  }
  const d = asiChanges(info);
  if (d && d.some(x => x)) h += asiPreview(info, d);
  return h + '</div>';
}

// A workshop feature's uses at a class level: {"uses": 2 | "pb" | "wis" | {"3": 2, "6": 3}}.
function resourceUses(r, info) {
  const u = r && r.uses;
  if (typeof u === 'number') return u;
  if (u === 'pb') return 2 + Math.floor((totalLevel(info) - 1) / 4);
  if (typeof u === 'string') { const i = KEYS.indexOf(u); return i < 0 ? 0 : Math.max(1, Math.floor(((info.c.abilities[i] || 10) - 10) / 2)); }
  let n = 0;
  if (u && typeof u === 'object') for (const [l, v] of Object.entries(u)) if (+l <= info.level && +l >= 0) n = Math.max(n, v);
  return n;
}
// The workshop resources of the class and subclass features up to the new level, by name.
function featureResources(info) {
  const out = {};
  const add = list => { for (const f of list || []) if (f.resource && f.level <= info.level) out[(f.resource.name || f.name).toLowerCase()] = f.resource; };
  if (info.data) add(info.data.features);
  if (info.sub) add(info.sub.features);
  return out;
}
// Limited-use features that grow with the class table ("Rages" 3 → 4) or a workshop feature's uses.
function resourceChanges(info) {
  const t = (info.data && info.data.tables) || {}, out = [], own = featureResources(info);
  const norm = s => s.toLowerCase().replace(/\bpoints?\b/g, '').replace(/s\b/g, '').replace(/\s+/g, ' ').trim();
  info.c.resources.forEach((r, i) => {
    const label = Object.keys(t).find(l => norm(l) === norm(r.name));
    const def = own[r.name.toLowerCase()];
    const n = def ? resourceUses(def, info) : label ? t[label][info.level - 1] : 0;
    if (n > r.max) out.push({i, name:r.name, from:r.max, to:n});
  });
  return out;
}
// Limited-use features this level adds (a workshop feature's resource the character doesn't have yet).
function newResources(info) {
  const have = new Set(info.c.resources.map(r => r.name.toLowerCase())), out = [];
  for (const f of info.features) {
    if (!f.resource || lvl.skip.has(f.key)) continue;
    const name = f.resource.name || f.name, n = resourceUses(f.resource, info);
    if (n > 0 && !have.has(name.toLowerCase())) { have.add(name.toLowerCase()); out.push({name, max:n, used:0, shortRest:f.resource.rest === 'short'}); }
  }
  return out;
}

function levelUpReady(info) {
  if (!(lvl.hp > 0)) return 'Choose your hit points first.';
  if (asiFeature(info) && !asiChanges(info)) return 'Choose an ability score improvement or a feat.';
  if (!lvl.later) {
    const s = spellCounts(info), left = [];
    for (const [k, word] of [['cantrips', 'cantrip'], ['spells', 'spell']]) {
      const n = s.need[k] - s.picked[k];
      if (s.need[k] && n > 0) left.push(n + ' more ' + word + (n > 1 ? 's' : ''));
      if (s.need[k] && n < 0) left.push(-n + ' fewer ' + word + (n < -1 ? 's' : ''));
    }
    if (left.length) return 'Pick ' + left.join(' and ') + ', or tick "Pick later".';
  }
  return '';
}
function updateLevelUpReady() {
  const info = levelUpInfo(), why = levelUpReady(info);
  const go = document.getElementById('lvlGo'), w = document.getElementById('lvlWhy'), n = document.getElementById('lvlCount');
  if (go) go.disabled = !!why;
  if (w) w.textContent = why;
  if (n) n.textContent = spellCountText(info);
}
// ---- Character builder: a new character made step by step (the DM's slot rules in buildRules) ----
// bld = {name, step, draft}; the draft is saved to the DM's app as you go (op buildDraft). The
// options come from levelup.json (classes, feats, spell lists) and builder.json (species,
// backgrounds, optional features), both from the DM's 5etools data (core/level_up.h).
let bld = null, bldTimer = 0, bldData = null, bldReg = [];
const BUILD_STEPS = [['basics', 'Basics'], ['class', 'Class'], ['background', 'Background'], ['species', 'Species'],
  ['abilities', 'Ability scores'], ['equipment', 'Proficiencies & equipment'], ['spells', 'Spells'], ['details', 'Details'], ['review', 'Review']];
const BUILD_METHODS = {pointbuy:'point buy', array:'standard array', roll:'rolled 4d6', manual:'manual scores'};
const LANGS = {2014: [['Common', 'Dwarvish', 'Elvish', 'Giant', 'Gnomish', 'Goblin', 'Halfling', 'Orc'],
                      ['Abyssal', 'Celestial', 'Deep Speech', 'Draconic', 'Infernal', 'Primordial', 'Sylvan', 'Undercommon']],
               2024: [['Common', 'Common Sign Language', 'Draconic', 'Dwarvish', 'Elvish', 'Giant', 'Gnomish', 'Goblin', 'Halfling', 'Orc'],
                      ['Abyssal', 'Celestial', 'Deep Speech', 'Druidic', 'Infernal', 'Primordial', 'Sylvan', "Thieves' Cant", 'Undercommon']]};
const ARTISAN = ["Alchemist's Supplies", "Brewer's Supplies", "Calligrapher's Supplies", "Carpenter's Tools", "Cartographer's Tools",
  "Cobbler's Tools", "Cook's Utensils", "Glassblower's Tools", "Jeweler's Tools", "Leatherworker's Tools", "Mason's Tools",
  "Painter's Supplies", "Potter's Tools", "Smith's Tools", "Tinker's Tools", "Weaver's Tools", "Woodcarver's Tools"];
const INSTRUMENTS = ['Bagpipes', 'Drum', 'Dulcimer', 'Flute', 'Horn', 'Lute', 'Lyre', 'Pan Flute', 'Shawm', 'Viol'];
const GAMING = ['Dice Set', 'Dragonchess Set', 'Playing Card Set', 'Three-Dragon Ante Set'];
const OTHER_TOOLS = ['Disguise Kit', 'Forgery Kit', 'Herbalism Kit', "Navigator's Tools", "Poisoner's Kit", "Thieves' Tools"];
const WEAPONS = ['Club', 'Dagger', 'Greatclub', 'Handaxe', 'Javelin', 'Light Hammer', 'Mace', 'Quarterstaff', 'Sickle', 'Spear', 'Dart',
  'Light Crossbow', 'Shortbow', 'Sling', 'Battleaxe', 'Flail', 'Glaive', 'Greataxe', 'Greatsword', 'Halberd', 'Lance', 'Longsword',
  'Maul', 'Morningstar', 'Pike', 'Rapier', 'Scimitar', 'Shortsword', 'Trident', 'Warhammer', 'War Pick', 'Whip', 'Blowgun',
  'Hand Crossbow', 'Heavy Crossbow', 'Longbow', 'Musket', 'Pistol'];
function builderRulesText(c) {
  const r = c.buildRules || {}, m = (r.methods || []).map(x => BUILD_METHODS[x] || x);
  return 'Level ' + (r.level || 1) + ' · ' + c.edition + ' rules · ' + (m.length ? m.join(', ') : 'any scores') + ' · ' +
    (r.books === 'core' ? 'core books' : 'all books') + (r.worldHomebrew ? ', world homebrew' : '') + (r.otherHomebrew ? ', other homebrew' : '');
}
function builderState(c) {
  if (!bld || bld.name !== c.name) {
    const draft = (c.buildDraft && typeof c.buildDraft === 'object') ? c.buildDraft : {};
    bld = {name:c.name, step:BUILD_STEPS.some(s => s[0] === draft.step) ? draft.step : 'basics', draft, open:{}, q:{}};
    if (!bld.draft.name) bld.draft.name = /^New Character/.test(c.name) ? '' : c.name;
    if (!bld.draft.picks) bld.draft.picks = {};
  }
  return bld;
}
async function builderLoad() {
  if (bldData) return;
  bldData = {loading:true};
  const get = async f => { try { const r = await fetch(f, {cache:'no-store'}); if (r.ok) return await r.json(); } catch (e) {} return null; };
  const [lu, b] = await Promise.all([get('levelup.json'), get('builder.json')]);
  bldData = {lu: lu || {classes:[], spells:{}, feats:{}}, b: b || {}};
  render();
}
// Saves the draft shortly after the last change.
function builderSave() {
  clearTimeout(bldTimer);
  bldTimer = setTimeout(() => { if (bld) send({op:'buildDraft', draft:Object.assign({}, bld.draft, {step:bld.step})}); }, 800);
}
function builderSet(key, value) { if (!bld) return; bld.draft[key] = value; builderSave(); }
function builderGo(step) { if (!bld) return; bld.step = step; builderSave(); render(); window.scrollTo(0, 0); }

// ---- options and the slot's rules ----
const keyOf = e => e.name + '|' + e.source;
const plain = t => String(t || '').replace(/\{@\w+ ([^}|]*)(?:\|[^}|]*)?(?:\|([^}]*))?\}/g, (m, a, b) => b || a);
const nameOf = ref => plain(String(ref).split('|')[0].replace(/#c$/, '')).replace(/(^|[\s(-])\w/g, ch => ch.toUpperCase());
function builderAllowed(c, e) {
  const r = c.buildRules || {}, b = bldData.b || {};
  if (e.homebrew) return (b.worldSources || []).includes(e.source) ? r.worldHomebrew !== false : r.otherHomebrew !== false;
  return r.books !== 'core' || (b.core || []).includes(e.source);
}
function builderClasses(c) {
  const by = new Map();
  for (const k of bldData.lu.classes || []) {
    if (!builderAllowed(c, k)) continue;
    const have = by.get(k.name);
    if (!have || (k.edition === c.edition && have.edition !== c.edition)) by.set(k.name, k);
  }
  return [...by.values()].sort((a, b) => a.name.localeCompare(b.name));
}
const builderSpecies = c => ((bldData.b.species || {})[c.edition] || []).filter(e => !e.parent && !/^\(/.test(e.name) && builderAllowed(c, e));
const builderBackgrounds = c => ((bldData.b.backgrounds || {})[c.edition] || []).filter(e => builderAllowed(c, e));
const builderFeats = c => ((bldData.lu.feats || {})[c.edition] || []).filter(f => builderAllowed(c, f));
function builderSpellLevel(c, name) {
  const all = (bldData.lu.spells || {})[c.edition + '|*'] || [];
  const hit = all.find(s => s[0].toLowerCase() === name.toLowerCase());
  return hit ? hit[1] : 0;
}
function selected(list, key) { return list.find(e => keyOf(e) === key) || null; }

// ---- picks: a registry of choice boxes, rebuilt on every render; clicks refer to it by number ----
// d.picks[id] = [values]. A box: {id, options:[[value, label]], count}.
function pickBox(id, title, options, count, note) {
  const d = bld.draft, have = (d.picks[id] || []).filter(v => options.some(o => o[0] === v));
  const n = bldReg.push({id, options, count}) - 1;
  let h = '<div class="pickbox"><div class="small"><b>' + esc(title) + '</b> <span class="muted">' +
    (count > 1 ? 'choose ' + count + ' (' + have.length + ' / ' + count + ')' : 'choose 1') + '</span>' + (note ? ' <span class="muted">' + esc(note) + '</span>' : '') + '</div>';
  options.forEach(([v, label], k) => {
    const on = have.includes(v);
    h += '<button class="opt' + (on ? ' on' : '') + '" onclick="bldToggle(' + n + ', ' + k + ')">' + esc(label) + '</button>';
  });
  return h + '</div>';
}
function bldToggle(n, k) {
  const box = bldReg[n]; if (!box || !bld) return;
  const d = bld.draft, v = box.options[k][0];
  let have = (d.picks[box.id] || []).filter(x => box.options.some(o => o[0] === x));
  if (have.includes(v)) have = have.filter(x => x !== v);
  else have = (box.count === 1 ? [] : have).concat([v]).slice(-box.count);
  d.picks[box.id] = have;
  builderSave(); render();
}
const picked = id => (bld.draft.picks[id] || []);
function freeText(id, title) {
  const n = bldReg.push({id}) - 1;
  return '<label class="f"><span class="muted small">' + esc(title) + '</span><input value="' + esc((bld.draft.picks[id] || [''])[0] || '') +
    '" oninput="bldText(' + n + ', this.value)"></label>';
}
function bldText(n, value) { const box = bldReg[n]; if (box && bld) { bld.draft.picks[box.id] = [value]; builderSave(); } }

// A searchable list with the chosen option's details card. `kind` names the draft key.
function builderList(kind, items, label, sub) {
  const d = bld.draft, q = (bld.q[kind] || '').toLowerCase();
  const n = bldReg.push({kind, items}) - 1;
  let h = '<input class="search" placeholder="Search ' + esc(label) + '" value="' + esc(bld.q[kind] || '') + '" oninput="bldSearch(' + n + ', this.value)">';
  h += '<div class="optlist" id="bldlist' + n + '">';
  items.forEach((e, k) => {
    h += '<button class="opt' + (d[kind] === keyOf(e) ? ' on' : '') + '"' + (q && !e.name.toLowerCase().includes(q) ? ' style="display:none"' : '') + ' onclick="bldChoose(' + n + ', ' + k + ')">' + esc(e.name) +
      ' <span class="muted small">' + esc(e.source) + '</span>' + (e.homebrew ? ' <span class="chip">Homebrew</span>' : '') + '</button>';
  });
  if (!items.length) h += '<p class="muted small">Nothing to pick from: your DM\'s app has no 5etools data for this, or the slot\'s rules leave nothing.</p>';
  return h + '</div>';
}
function bldSearch(n, value) {
  const box = bldReg[n]; if (!box) return;
  bld.q[box.kind] = value;
  const q = value.toLowerCase(), list = document.getElementById('bldlist' + n);
  if (list) [...list.children].forEach((el, k) => { if (box.items[k]) el.style.display = box.items[k].name.toLowerCase().includes(q) ? '' : 'none'; });
}
function bldChoose(n, k) {
  const box = bldReg[n]; if (!box || !bld) return;
  const e = box.items[k], d = bld.draft;
  d[box.kind] = d[box.kind] === keyOf(e) ? '' : keyOf(e);
  // A new choice resets what was picked for the old one.
  for (const id of Object.keys(d.picks)) if (id.startsWith(box.kind + '.')) delete d.picks[id];
  if (box.kind === 'species') d.subrace = '';
  builderSave(); render();
}
function bldDetailsCard(e, extra) {
  let h = '<div class="card"><h3>' + esc(e.name) + ' <span class="muted small">' + esc(e.source) + '</span></h3>';
  if (e.facts && e.facts.length) h += '<p class="small">' + e.facts.map(([k, v]) => '<b>' + esc(k) + ':</b> ' + esc(v)).join('<br>') + '</p>';
  if (extra) h += extra;
  if (e.text) h += '<details><summary class="small">Full text</summary><div class="small">' + md(e.text) + '</div></details>';
  return h + '</div>';
}

// ---- 5etools choice fields -> fixed values and pick boxes ----
// kind: 'skill' | 'language' | 'tool' | 'resist'. Returns {fixed:[names], html, picks:[ids]}.
function skillName(s) { const hit = SKILLS.find(([n]) => n.toLowerCase() === String(s).toLowerCase()); return hit ? hit[0] : nameOf(s); }
function anyOf(kind, key, c) {
  const ed = c.edition === 2024 ? 2024 : 2014;
  if (kind === 'skill' || key === 'anySkill') return SKILLS.map(s => s[0]);
  if (key === 'anyStandard') return LANGS[ed][0];
  if (key === 'anyExotic' || key === 'anyRare') return LANGS[ed][1];
  if (kind === 'language') return LANGS[ed][0].concat(LANGS[ed][1]);
  if (key === 'anyArtisansTool') return ARTISAN;
  if (key === 'anyMusicalInstrument') return INSTRUMENTS;
  if (key === 'anyGamingSet') return GAMING;
  return ARTISAN.concat(INSTRUMENTS, GAMING, OTHER_TOOLS);
}
function choiceFields(c, list, kind, id, title) {
  const out = {fixed:[], html:'', picks:[]};
  if (!Array.isArray(list) || !list.length || typeof list[0] !== 'object') return out;
  const o = list[0], name = kind === 'skill' ? skillName : nameOf;
  let k = 0;
  const box = (from, count, what) => {
    const pid = id + '.' + (k++);
    out.html += pickBox(pid, what || title, from.map(v => [v, v]), count || 1);
    out.picks.push(pid);
  };
  for (const [key, v] of Object.entries(o)) {
    if (key === 'choose') {
      const ch = Array.isArray(v) ? v[0] : v;
      if (!ch) continue;
      let from = [];
      for (const f of ch.from || []) from = from.concat(/^any/.test(f) ? anyOf(kind, f, c) : [name(f)]);
      box([...new Set(from)], ch.count || 1);
    } else if (key === 'any' || /^any[A-Z]/.test(key)) {
      if (typeof v === 'number') box(anyOf(kind, key, c), v);
    } else if (v === true) out.fixed.push(name(key));
  }
  for (const pid of out.picks) out.fixed = out.fixed.concat(picked(pid));
  return out;
}
// Ability score bonuses: {fixed:{str:2}, html, bonus:{...with picks}}.
function abilityChoice(list, id) {
  const out = {bonus:{}, html:''};
  if (!Array.isArray(list) || !list.length) return out;
  const o = list[0];
  for (const [k, v] of Object.entries(o)) if (KEYS.includes(k) && typeof v === 'number') out.bonus[k] = (out.bonus[k] || 0) + v;
  if (o.choose && o.choose.from) {
    const amount = o.choose.amount || 1, count = o.choose.count || 1;
    out.html += pickBox(id, 'Ability scores (+' + amount + ' each)', o.choose.from.map(k => [k, ABIL[KEYS.indexOf(k)]]), count);
    for (const k of picked(id)) out.bonus[k] = (out.bonus[k] || 0) + amount;
  }
  return out;
}
// Spells a species or feat grants (5etools additionalSpells): a named option to pick (lineages,
// Magic Initiate's lists), the spellcasting ability, the known spells and the daily ones at level 1.
function spellGrants(c, list, id, fixedOption, source) {
  const out = {spells:[], html:'', ability:''};
  if (!Array.isArray(list) || !list.length) return out;
  let g = list[0];
  if (list.length > 1) {
    const named = list.filter(x => x.name);
    if (fixedOption) g = named.find(x => x.name.toLowerCase().startsWith(fixedOption.toLowerCase())) || g;
    else {
      out.html += pickBox(id + '.opt', 'Option', named.map(x => [x.name, x.name]), 1);
      g = named.find(x => x.name === picked(id + '.opt')[0]);
      if (!g) return out;
    }
  }
  if (g.ability && typeof g.ability === 'object' && g.ability.choose) {
    out.html += pickBox(id + '.ab', 'Spellcasting ability for these', g.ability.choose.map(k => [k, ABIL[KEYS.indexOf(k)]]), 1);
    out.ability = picked(id + '.ab')[0] || '';
  } else if (typeof g.ability === 'string') out.ability = g.ability;
  const atLevel = (obj, fn) => { if (!obj || typeof obj !== 'object') return; for (const lv of ['_', '1']) if (obj[lv] !== undefined) fn(obj[lv], lv); };
  let k = 0;
  const take = (arr, uses) => {
    if (!Array.isArray(arr)) { if (arr && typeof arr === 'object') for (const x of Object.values(arr)) take(x, uses); return; }
    for (const x of arr) {
      if (typeof x === 'string') { const n = nameOf(x); out.spells.push({name:n, level:builderSpellLevel(c, n), uses}); continue; }
      if (!x || !x.choose) continue;
      const f = {}; String(x.choose).split('|').forEach(p => { const [a, b] = p.split('='); f[a] = b; });
      const level = +(f.level || 0), cls = f.class || '';
      const pool = ((bldData.lu.spells || {})[c.edition + '|' + cls] || (bldData.lu.spells || {})[c.edition + '|*'] || []).filter(s => s[1] === level);
      const pid = id + '.sp' + (k++);
      out.html += pickBox(pid, (level ? 'Level ' + level + ' spell' : 'Cantrip') + (cls ? ' (' + cls + ')' : ''), pool.map(s => [s[0], s[0]]), x.count || 1);
      for (const n of picked(pid)) out.spells.push({name:n, level, uses});
    }
  };
  atLevel(g.known, arr => take(arr, 0));
  atLevel(g.innate, v => { if (v && v.daily) for (const [n, arr] of Object.entries(v.daily)) take(arr, parseInt(n, 10) || 1); else take(v, 0); });
  out.spells.forEach(s => { s.source = source; });
  return out;
}
// A feat's own choices (origin feats): its spells, skills, tools and languages.
function featChoices(c, feat, id, fixedOption) {
  const raw = feat.raw || {}, out = {html:'', skills:[], tools:[], languages:[], spells:[], bonus:{}};
  const sp = spellGrants(c, raw.additionalSpells, id + '.spells', fixedOption, feat.name);
  out.html += sp.html; out.spells = sp.spells;
  const stl = raw.skillToolLanguageProficiencies;
  if (Array.isArray(stl) && stl[0] && stl[0].choose) {
    const ch = stl[0].choose[0] || {}, from = [];
    for (const f of ch.from || []) from.push(...anyOf(f === 'anySkill' ? 'skill' : f === 'anyLanguage' ? 'language' : 'tool', f, c));
    out.html += pickBox(id + '.stl', 'Skills or tools', [...new Set(from)].map(v => [v, v]), ch.count || 1);
    for (const v of picked(id + '.stl')) (SKILLS.some(s => s[0] === v) ? out.skills : out.tools).push(v);
  }
  for (const [field, kind, key, word] of [['skillProficiencies', 'skill', 'skills', 'Skill'], ['toolProficiencies', 'tool', 'tools', 'Tool'], ['languageProficiencies', 'language', 'languages', 'Language']]) {
    const r = choiceFields(c, raw[field], kind, id + '.' + key, word);
    out.html += r.html; out[key].push(...r.fixed);
  }
  if (raw.ability) {
    const a = abilityChoice(raw.ability, id + '.ability');
    out.html += a.html; out.bonus = a.bonus;
  }
  return out;
}
// A feat picked from a list (species "any feat", 2014 variant human) or named by a background.
function featByRef(c, ref) { // "magic initiate; cleric|xphb" -> [feat, "cleric"]
  const [head, src] = String(ref).split('|'), [name, option] = head.split(';').map(x => x.trim());
  const all = (bldData.lu.feats || {})[c.edition] || [];
  const f = all.find(x => x.name.toLowerCase() === name && (!src || x.source.toLowerCase() === src)) || all.find(x => x.name.toLowerCase() === name);
  return [f || null, option || ''];
}
function featPick(c, list, id) { // 5etools "feats" field: a fixed feat, or a choice of one
  const out = {html:'', feat:null, choices:null};
  if (!Array.isArray(list) || !list.length) return out;
  const o = list[0];
  let feat = null, option = '';
  if (o.any || o.anyFromCategory) {
    const cats = o.anyFromCategory ? o.anyFromCategory.category : null;
    const pool = builderFeats(c).filter(f => (cats ? cats.includes(String((f.raw || {}).category || '').split(':')[0]) : !f.pre));
    out.html += pickBox(id + '.feat', cats && cats.includes('O') ? 'Origin feat' : 'Feat', pool.map(f => [keyOf(f), f.name]), 1);
    feat = pool.find(f => keyOf(f) === picked(id + '.feat')[0]) || null;
  } else {
    const ref = Object.keys(o).find(k => o[k] === true);
    if (ref) [feat, option] = featByRef(c, ref);
  }
  if (!feat) return out;
  out.feat = feat;
  out.choices = featChoices(c, feat, id + '.f', option);
  out.html += '<div class="card"><b>' + esc(feat.name) + '</b>' + (option ? ' <span class="muted small">(' + esc(nameOf(option)) + ')</span>' : '') +
    '<details><summary class="small">Text</summary><div class="small">' + md(feat.text || '') + '</div></details>' + out.choices.html + '</div>';
  return out;
}

// ---- the steps ----
function optionalPool(c, types, level) {
  return (bldData.b.optional || []).filter(o => (o.types || []).some(t => types.includes(t)) && builderAllowed(c, o) &&
    !(o.pre || []).some(p => p.level && (p.level.level || p.level) > (level || 1))).sort((a, b) => a.name.localeCompare(b.name));
}
function progressionAt(prog, level) {
  if (Array.isArray(prog)) return prog[level - 1] || 0;
  let n = 0; for (const [lv, v] of Object.entries(prog || {})) if (+lv <= level) n += v;
  return n;
}
// Class resources that grow with the class table (2014 and 2024 names), and when they come back.
const TABLE_RESOURCES = {'Rages':false, 'Ki Points':true, 'Focus Points':true, 'Sorcery Points':false, 'Channel Divinity':true,
  'Wild Shape':true, 'Second Wind':true, 'Superiority Dice':true, 'Bardic Inspiration':false, 'Lay on Hands':false};
function classInfo(c) {
  const k = selected(builderClasses(c), bld.draft['class']);
  const level = Math.max(1, (c.buildRules || {}).level || 1);
  const out = {k, level, html:'', skills:[], tools:[], features:[], subclass:'', saves:[], armor:[], weapons:[], masteries:[], expertise:[], feats:[],
               bonus:{}, featChoices:[], resources:[], partial:false};
  if (!k) return out;
  const st = k.start || {}, sp = st.startingProficiencies || {}, d = bld.draft;
  out.saves = (st.proficiency || []).filter(x => KEYS.includes(x));
  out.armor = (sp.armor || []).map(a => plain(typeof a === 'string' ? a : a.full || '')).filter(Boolean).map(a => a.charAt(0).toUpperCase() + a.slice(1));
  out.weapons = (sp.weapons || []).map(w => plain(w)).filter(Boolean).map(w => w.charAt(0).toUpperCase() + w.slice(1));
  const tools = choiceFields(c, sp.toolProficiencies, 'tool', 'class.tools', 'Tools');
  const skills = choiceFields(c, sp.skills, 'skill', 'class.skills', 'Skills');
  out.skills = skills.fixed; out.tools = tools.fixed;
  out.html += skills.html + tools.html;
  const feats = (k.features || []).filter(f => f.level <= level && !f.optional);
  // The DM's app sends the class's later levels once it knows the pick (a moment after choosing).
  if (level > 1 && !(k.features || []).some(f => f.level > 1)) { out.partial = true; builderRefresh(); }
  // The subclass, when it's chosen by the starting level.
  if (k.subclassLevel <= level && (k.subclasses || []).length) {
    const ok = (bldData.b.core || []).concat(bldData.b.worldSources || []);
    const subs = k.subclasses.filter(s => (c.buildRules || {}).books !== 'core' || ok.includes(s.source));
    out.html += pickBox('class.sub', 'Subclass' + (k.subclassLevel > 1 ? ' (level ' + k.subclassLevel + ')' : ''), subs.map(s => [s.name + '|' + s.source, s.name + ' (' + s.source + ')']), 1);
    const s = subs.find(x => x.name + '|' + x.source === picked('class.sub')[0]);
    if (s) {
      out.subclass = s.name;
      feats.push(...(s.features || []).filter(f => f.level <= level && !f.optional).map(f => Object.assign({}, f, {from:s.name})));
      if (level > k.subclassLevel && !(s.features || []).some(f => f.level > k.subclassLevel)) { out.partial = true; builderRefresh(); }
    }
  }
  feats.sort((x, y) => x.level - y.level);
  // Optional features (fighting styles, invocations) and feat picks (2024 fighting styles) by the starting level.
  const handled = new Set();
  for (const p of st.optionalfeatureProgression || []) {
    const n = progressionAt(p.progression, level);
    if (!n) continue;
    handled.add(p.name.replace(/s$/, ''));
    const pool = optionalPool(c, p.featureType || [], level);
    out.html += pickBox('class.opt.' + p.name, p.name, pool.map(o => [o.name, o.name]), n);
    for (const name of picked('class.opt.' + p.name)) { const o = pool.find(x => x.name === name); if (o) out.features.push({name: p.name.replace(/s$/, '') + ': ' + o.name, source:k.name, text:o.text}); }
  }
  for (const p of st.featProgression || []) {
    const n = progressionAt(p.progression, level);
    if (!n) continue;
    handled.add(p.name);
    const pool = builderFeats(c).filter(f => (p.category || []).includes(String((f.raw || {}).category || '')));
    out.html += pickBox('class.feat.' + p.name, p.name, pool.map(f => [keyOf(f), f.name]), n);
    for (const key of picked('class.feat.' + p.name)) { const f = pool.find(x => keyOf(x) === key); if (f) out.feats.push(f); }
  }
  for (const f of feats) {
    if (f.name === 'Weapon Mastery' && !handled.has(f.name)) {
      const t = (k.tables || {})['Weapon Mastery'] || [], n = t[Math.min(level, t.length) - 1] || 2;
      out.html += pickBox('class.mastery', 'Weapon Mastery', WEAPONS.map(w => [w, w]), n);
      out.masteries = picked('class.mastery');
      handled.add(f.name);
    } else if (f.name === 'Expertise' && f.level === 1) {
      out.html += pickBox('class.expertise', 'Expertise', SKILLS.map(s => [s[0], s[0]]), 2, 'from skills you are proficient in');
      out.expertise = picked('class.expertise');
      handled.add(f.name);
    } else if (/^Ability Score Improvement$/.test(f.name) && !f.from) {
      const id = 'class.asi.' + f.level, a = bldAsiPick(c, id, 'Level ' + f.level + ': Ability Score Improvement', level);
      out.html += a.html;
      for (const [x, v] of Object.entries(a.bonus)) out.bonus[x] = (out.bonus[x] || 0) + v;
      if (a.feat) { out.feats.push(a.feat); if (a.choices) out.featChoices.push(a.choices); }
    }
  }
  // Every feature by the starting level, with a box for choices the data doesn't spell out.
  let list = '', at = 0;
  for (const f of feats) {
    if (/Options$/.test(f.name) || f.name === 'Ability Score Improvement') continue;
    if (level > 1 && f.level !== at) { at = f.level; list += '<div class="muted small" style="margin-top:6px">LEVEL ' + at + '</div>'; }
    out.features.push({name:f.name, source:(f.from || k.name) + ' ' + f.level, text:f.text});
    const choice = !handled.has(f.name) && /\b(choose|choice of|one of the following)\b/i.test(f.text || '');
    list += '<details><summary>' + esc(f.name) + (f.from ? ' <span class="muted small">' + esc(f.from) + '</span>' : '') + '</summary><div class="small">' + md(f.text || '') + '</div>' +
      (choice ? freeText('class.choice.' + f.name, 'Your choice for ' + f.name) : '') + '</details>';
    if (choice && picked('class.choice.' + f.name)[0]) out.features[out.features.length - 1].text += '\n\nChosen: ' + picked('class.choice.' + f.name)[0];
    // A workshop feature's limited uses.
    if (f.resource) {
      const r = f.resource, name = r.name || f.name;
      let n = typeof r.uses === 'number' ? r.uses : r.uses === 'pb' ? 2 + Math.floor((level - 1) / 4) : 0;
      if (r.uses && typeof r.uses === 'object') for (const [l, v] of Object.entries(r.uses)) if (+l <= level) n = Math.max(n, v);
      if (typeof r.uses === 'string' && KEYS.includes(r.uses)) n = -1 - KEYS.indexOf(r.uses); // an ability modifier: worked out with the scores
      if (n) out.resources.push({name, max:n, used:0, shortRest:r.rest === 'short'});
    }
  }
  if (out.partial) out.html += '<p class="muted small">Loading the later levels from your DM\'s app... (it has to be open)</p>';
  if (list) out.html += '<div class="small" style="margin-top:10px"><b>' + (level > 1 ? 'Features up to level ' + level : 'Level 1 features') + '</b></div>' + list;
  // Class table resources (Rages, Ki Points, Channel Divinity...).
  for (const [name, t] of Object.entries(k.tables || {})) {
    if (!(name in TABLE_RESOURCES) || out.resources.some(r => r.name === name)) continue;
    const n = parseInt(t[Math.min(level, t.length) - 1], 10);
    if (n > 0) out.resources.push({name, max:n, used:0, shortRest:TABLE_RESOURCES[name]});
  }
  // Optional class features (Tasha's), like D&D Beyond's optional feature manager: tick to use.
  const optional = (k.features || []).filter(f => f.optional && f.level <= level);
  if (optional.length) {
    const n = bldReg.push({id:'class.optional', options:optional.map(f => [f.name, f.name]), count:optional.length}) - 1;
    out.html += '<div class="small" style="margin-top:10px"><b>Optional class features</b> <span class="muted">tick the ones you want; your DM sees them when approving</span></div>';
    optional.forEach((f, i) => {
      const on = picked('class.optional').includes(f.name);
      out.html += '<details><summary><label onclick="event.stopPropagation()"><input type="checkbox"' + (on ? ' checked' : '') + ' onchange="bldToggle(' + n + ', ' + i + ')"> ' +
        esc(f.name) + '</label> <span class="muted small">level ' + f.level + '</span></summary><div class="small">' + md(f.text || '') + '</div></details>';
      if (on) out.features.push({name:f.name, source:k.name + ' ' + f.level + ' (optional)', text:f.text});
    });
  }
  return out;
}
// An Ability Score Improvement: +2 to one score, +1 to two, or a feat (with its own choices).
function bldAsiPick(c, id, title, level) {
  const out = {html:'', bonus:{}, feat:null, choices:null};
  const opts = KEYS.map((x, i) => [x, ABIL[i]]);
  out.html += pickBox(id + '.mode', title, [['2', '+2 to one score'], ['11', '+1 to two scores'], ['feat', 'A feat']], 1);
  const mode = picked(id + '.mode')[0];
  if (mode === '2') { out.html += pickBox(id + '.a', '+2 to', opts, 1); for (const x of picked(id + '.a')) out.bonus[x] = 2; }
  else if (mode === '11') { out.html += pickBox(id + '.b', '+1 to', opts, 2); for (const x of picked(id + '.b')) out.bonus[x] = 1; }
  else if (mode === 'feat') {
    const pool = builderFeats(c).filter(f => { const cat = String((f.raw || {}).category || ''); return c.edition === 2024 ? cat === 'G' || cat === 'O' : true; })
      .filter(f => !((f.raw || {}).prerequisite || []).some(p => p.level && (p.level.level || p.level) > level));
    out.html += pickBox(id + '.feat', 'Feat', pool.map(f => [keyOf(f), f.name]), 1);
    const f = pool.find(x => keyOf(x) === picked(id + '.feat')[0]);
    if (f) { out.feat = f; out.choices = featChoices(c, f, id + '.f', ''); out.html += '<div class="card">' + out.choices.html + '</div>'; }
  }
  return out;
}
// Fetches levelup.json again (the DM's app adds the picked class's later levels), at most every few seconds.
let bldRefreshAt = 0;
function builderRefresh() {
  if (Date.now() < bldRefreshAt) return;
  bldRefreshAt = Date.now() + 4000;
  setTimeout(async () => {
    try { const r = await fetch('levelup.json', {cache:'no-store'}); if (r.ok && bldData) { bldData.lu = await r.json(); render(); } } catch (e) {}
  }, 3000);
}
function backgroundInfo(c) {
  const e = selected(builderBackgrounds(c), bld.draft.background);
  const out = {e, html:'', skills:[], tools:[], languages:[], bonus:{}, feat:null, featChoices:null, features:[]};
  if (!e) return out;
  const raw = e.raw || {};
  // 2024: +2 / +1 or +1 / +1 / +1 among three abilities.
  const weighted = (raw.ability || []).map(a => a && a.choose && a.choose.weighted).filter(Boolean);
  if (weighted.length) {
    const modes = weighted.map(w => [w.weights.join('/'), w.weights.map(x => '+' + x).join(' / ')]);
    out.html += pickBox('background.mode', 'Ability scores', modes, 1);
    const w = weighted.find(x => x.weights.join('/') === picked('background.mode')[0]);
    if (w) {
      const opts = w.from.map(k => [k, ABIL[KEYS.indexOf(k)]]);
      if (w.weights.every(x => x === 1)) w.from.forEach(k => { out.bonus[k] = 1; });
      else w.weights.forEach((x, i) => {
        const taken = w.weights.slice(0, i).map((_, j) => picked('background.w' + j)[0]);
        out.html += pickBox('background.w' + i, '+' + x + ' to', opts.filter(o => !taken.includes(o[0])), 1);
        const k = picked('background.w' + i)[0];
        if (k) out.bonus[k] = (out.bonus[k] || 0) + x;
      });
    }
  } else {
    const a = abilityChoice(raw.ability, 'background.ability');
    out.html += a.html; out.bonus = a.bonus;
  }
  for (const [field, kind, key, word] of [['skillProficiencies', 'skill', 'skills', 'Skills'], ['toolProficiencies', 'tool', 'tools', 'Tools'], ['languageProficiencies', 'language', 'languages', 'Languages']]) {
    const r = choiceFields(c, raw[field], kind, 'background.' + key, word);
    out.html += r.html; out[key] = r.fixed;
  }
  // 2024: every character knows Common and two standard languages (the backgrounds don't list them).
  if (c.edition === 2024 && !raw.languageProficiencies) {
    out.html += pickBox('background.lang24', 'Languages (besides Common)', LANGS[2024][0].filter(l => l !== 'Common').map(l => [l, l]), 2);
    out.languages = ['Common'].concat(picked('background.lang24'));
  }
  const f = featPick(c, raw.feats, 'background');
  out.html += f.html; out.feat = f.feat; out.featChoices = f.choices;
  // 2014: the background's feature.
  const m = /(?:^|\n)#+\s*Feature:\s*([^\n]+)\n([\s\S]*?)(?=\n#+\s|$)/.exec(e.text || '');
  if (m) out.features.push({name:m[1].trim(), source:e.name, text:m[2].trim()});
  return out;
}
function speciesInfo(c) {
  const all = (bldData.b.species || {})[c.edition] || [];
  const e = selected(builderSpecies(c), bld.draft.species);
  const out = {e, sub:null, html:'', skills:[], tools:[], languages:[], bonus:{}, feat:null, featChoices:null, spells:[], spellAbility:'',
               size:'', speed:30, darkvision:0, traits:[], weapons:[]};
  if (!e) return out;
  const subs = all.filter(s => s.parent === e.name && (s.raw || {})._parentSource === e.source && builderAllowed(c, s));
  if (subs.length) {
    out.html += pickBox('species.sub', 'Subrace', subs.map(s => [keyOf(s), s.name.replace(/^.*\((.*)\)$/, '$1')]), 1);
    out.sub = subs.find(s => keyOf(s) === picked('species.sub')[0]) || null;
  }
  const raw = Object.assign({}, e.raw || {}, out.sub ? out.sub.raw : {});
  const sizes = raw.size || [];
  const SIZE = {T:'Tiny', S:'Small', M:'Medium', L:'Large'};
  if (sizes.length > 1) { out.html += pickBox('species.size', 'Size', sizes.map(s => [s, SIZE[s] || s]), 1); out.size = SIZE[picked('species.size')[0]] || ''; }
  else out.size = SIZE[sizes[0]] || '';
  out.speed = typeof raw.speed === 'number' ? raw.speed : (raw.speed && raw.speed.walk) || 30;
  out.darkvision = raw.darkvision || 0;
  // 2014 ability bonuses: the species' and the subrace's both count.
  const a1 = abilityChoice((e.raw || {}).ability, 'species.ability');
  const a2 = out.sub ? abilityChoice(out.sub.raw.ability, 'species.subability') : {bonus:{}, html:''};
  out.html += a1.html + a2.html;
  for (const k of KEYS) { const v = (a1.bonus[k] || 0) + (a2.bonus[k] || 0); if (v) out.bonus[k] = v; }
  for (const [field, kind, key, word] of [['skillProficiencies', 'skill', 'skills', 'Skills'], ['toolProficiencies', 'tool', 'tools', 'Tools'], ['languageProficiencies', 'language', 'languages', 'Languages']]) {
    const r = choiceFields(c, raw[field], kind, 'species.' + key, word);
    out.html += r.html; out[key] = r.fixed;
  }
  const w = choiceFields(c, raw.weaponProficiencies, 'weapon', 'species.weapons', 'Weapons'); out.weapons = w.fixed;
  if (Array.isArray(raw.resist) && raw.resist[0] && raw.resist[0].choose) {
    const from = raw.resist[0].choose.from || [];
    out.html += pickBox('species.resist', 'Damage resistance (ancestry)', from.map(x => [x, x.charAt(0).toUpperCase() + x.slice(1)]), 1);
    if (picked('species.resist')[0]) out.traits.push({name:'Damage Resistance', source:e.name, text:'Resistance to ' + picked('species.resist')[0] + ' damage.'});
  }
  const sp = spellGrants(c, raw.additionalSpells, 'species.spells', '', (out.sub || e).name);
  out.html += sp.html; out.spells = sp.spells; out.spellAbility = sp.ability;
  const f = featPick(c, raw.feats, 'species');
  out.html += f.html; out.feat = f.feat; out.featChoices = f.choices;
  // Its traits: the text's sections.
  const text = (e.text || '') + (out.sub ? '\n' + (out.sub.text || '') : '');
  for (const m of text.matchAll(/(?:^|\n)#+\s*([^\n]+)\n([\s\S]*?)(?=\n#+\s|$)/g))
    if (!/^(Ability Score|Age|Alignment|Size|Speed|Languages|Creature Type)/i.test(m[1])) out.traits.push({name:m[1].trim(), source:(out.sub || e).name, text:m[2].trim()});
  return out;
}

// ---- ability scores: the methods the slot allows ----
const PB_COST = {8:0, 9:1, 10:2, 11:3, 12:4, 13:5, 14:7, 15:9}, ARRAY = [15, 14, 13, 12, 10, 8];
function builderMethodsOf(c) { const m = ((c.buildRules || {}).methods || []).filter(x => BUILD_METHODS[x]); return m.length ? m : Object.keys(BUILD_METHODS); }
function builderMethod(c) { const m = picked('abilities.method')[0], ok = builderMethodsOf(c); return ok.includes(m) ? m : ok.length === 1 ? ok[0] : ''; }
// The rolled scores: the app rolls 4d6 drop lowest six times into the party feed; read them back.
function builderRolls(c) {
  const d = bld.draft;
  if (!Array.isArray(d.rolls)) d.rolls = [];
  if (d.rollSent && d.rolls.filter(x => x).length < 6)
    for (const x of feed) { // "Iri: Ability score roll 3: 4d6kh3 [5, 4, 4, (2)] = 13" (who may be apart)
      const line = feedLine(x), m = /Ability score roll (\d)\b.*=\s*(\d+)\s*$/.exec(line);
      if (m && (line.startsWith(c.name + ': ') || line.includes(' ' + c.name + ': ')) && !d.rolls[+m[1] - 1]) { d.rolls[+m[1] - 1] = +m[2]; builderSave(); }
    }
  return d.rolls;
}
function baseScores(c) {
  const d = bld.draft, m = builderMethod(c);
  if (m === 'pointbuy') return Array.isArray(d.pb) ? d.pb : [8, 8, 8, 8, 8, 8];
  if (m === 'manual') return Array.isArray(d.manual) ? d.manual : [10, 10, 10, 10, 10, 10];
  if (m === 'array' || m === 'roll') {
    const pool = m === 'array' ? ARRAY : builderRolls(c), at = (d.assign || {})[m] || [];
    return KEYS.map((_, i) => at[i] != null && pool[at[i]] ? pool[at[i]] : 10);
  }
  return [10, 10, 10, 10, 10, 10];
}
function bldPb(i, delta) {
  const d = bld.draft; d.pb = Array.isArray(d.pb) ? d.pb : [8, 8, 8, 8, 8, 8];
  const v = d.pb[i] + delta, spent = d.pb.reduce((n, x, k) => n + PB_COST[k === i ? v : x], 0);
  if (v < 8 || v > 15 || spent > 27) return;
  d.pb[i] = v; builderSave(); render();
}
function bldAssign(m, i, k) { // ability i takes value k of the pool (array or rolls); a value goes to one ability
  const d = bld.draft; d.assign = d.assign || {}; const at = d.assign[m] = d.assign[m] || [];
  for (let j = 0; j < 6; j++) if (at[j] === k) at[j] = null;
  at[i] = at[i] === k ? null : k;
  builderSave(); render();
}
function bldManual(i, v) { const d = bld.draft; d.manual = Array.isArray(d.manual) ? d.manual : [10, 10, 10, 10, 10, 10]; d.manual[i] = Math.max(3, Math.min(20, parseInt(v, 10) || 10)); builderSave(); render(); }
function bldRollScores() {
  const d = bld.draft; if (d.rollSent) return;
  d.rollSent = true; d.rolls = [];
  for (let i = 1; i <= 6; i++) send({op:'roll', formula:'4d6kh3', label:'Ability score roll ' + i});
  builderSave(); render();
}
function abilitiesStep(c) {
  const d = bld.draft, methods = builderMethodsOf(c), m = builderMethod(c);
  let h = methods.length > 1 ? pickBox('abilities.method', 'Method', methods.map(x => [x, BUILD_METHODS[x]]), 1) : '<p class="small">Method: <b>' + esc(BUILD_METHODS[m]) + '</b> (your DM\'s rule)</p>';
  if (!m) return h;
  const assign = (pool, label) => {
    const at = ((d.assign || {})[m]) || [];
    let t = '<table class="small"><tr><th></th><th>' + label + '</th></tr>';
    KEYS.forEach((_, i) => {
      t += '<tr><td><b>' + ABIL[i] + '</b></td><td>' + pool.map((v, k) => v ? '<button class="opt' + (at[i] === k ? ' on' : '') + '"' +
        (at.includes(k) && at[i] !== k ? ' style="opacity:.45"' : '') + ' onclick="bldAssign(\'' + m + '\', ' + i + ', ' + k + ')">' + v + '</button>' : '').join('') + '</td></tr>';
    });
    return t + '</table>' + (at.filter(x => x != null).length < 6 ? '<p class="muted small">Give each ability one of the numbers.</p>' : '');
  };
  if (m === 'pointbuy') {
    const pb = Array.isArray(d.pb) ? d.pb : [8, 8, 8, 8, 8, 8], spent = pb.reduce((n, x) => n + PB_COST[x], 0);
    h += '<p class="small">Points: <b>' + spent + ' / 27</b> spent. Scores go from 8 to 15.</p><table class="small">';
    KEYS.forEach((_, i) => {
      h += '<tr><td><b>' + ABIL[i] + '</b></td><td><button onclick="bldPb(' + i + ', -1)">−</button> <b>' + pb[i] + '</b> <button onclick="bldPb(' + i + ', 1)">+</button></td>' +
        '<td class="muted">costs ' + PB_COST[pb[i]] + '</td></tr>';
    });
    h += '</table>';
  } else if (m === 'array') {
    h += assign(ARRAY, 'Standard array');
  } else if (m === 'roll') {
    const rolls = builderRolls(c);
    if (!d.rollSent) h += '<p class="small">Your DM\'s app rolls 4d6 and drops the lowest die, six times; everyone sees the rolls in the party feed.</p><button class="primary" onclick="bldRollScores()">Roll my scores</button>';
    else if (rolls.filter(x => x).length < 6) { h += '<p class="muted small">Rolling... (' + rolls.filter(x => x).length + ' / 6)</p>'; setTimeout(() => { if (bld && bld.step === 'abilities') render(); }, 1000); }
    else h += assign(rolls, 'Your rolls');
  } else if (m === 'manual') {
    const v = Array.isArray(d.manual) ? d.manual : [10, 10, 10, 10, 10, 10];
    h += '<p class="small">Type the scores your DM agreed to.</p>' + KEYS.map((_, i) => '<label class="f" style="display:inline-block;width:5em;margin-right:6px"><span class="muted small">' + ABIL[i] +
      '</span><input type="number" min="3" max="20" value="' + v[i] + '" onchange="bldManual(' + i + ', this.value)"></label>').join('');
  }
  // The result with the background, species and feat bonuses, and what it makes of the sheet.
  const ch = builderCharacter(c), base = baseScores(c), mod = v => { const x = Math.floor((v - 10) / 2); return (x >= 0 ? '+' : '') + x; };
  h += '<h3>Result</h3><table class="small"><tr><th></th><th>Base</th><th>Bonus</th><th>Score</th><th>Modifier</th><th>Save</th></tr>';
  const prof = 2 + Math.floor((Math.max(1, (c.buildRules || {}).level || 1) - 1) / 4);
  KEYS.forEach((_, i) => {
    const bonus = ch.abilities[i] - base[i], save = Math.floor((ch.abilities[i] - 10) / 2) + (ch.saveProficient[i] ? prof : 0);
    h += '<tr><td><b>' + ABIL[i] + '</b></td><td>' + base[i] + '</td><td>' + (bonus ? '+' + bonus : '') + '</td><td><b>' + ch.abilities[i] + '</b></td><td>' + mod(ch.abilities[i]) +
      '</td><td>' + (save >= 0 ? '+' : '') + save + (ch.saveProficient[i] ? ' ●' : '') + '</td></tr>';
  });
  h += '</table>';
  const dex = Math.floor((ch.abilities[1] - 10) / 2);
  h += '<p class="small">Hit points <b>' + (ch.maxHp || '—') + '</b> · Armor class <b>' + (10 + dex) + '</b> without armor · Initiative <b>' + mod(ch.abilities[1]) + '</b></p>';
  const sk = SKILLS.map(([n, a]) => { const l = ch.skills[n] || 0; const b = Math.floor((ch.abilities[a] - 10) / 2) + (l === 2 ? 2 * prof : l === 1 ? prof : 0); return n + ' ' + (b >= 0 ? '+' : '') + b + (l ? ' ●' : ''); });
  h += '<details><summary class="small">Skills</summary><div class="small">' + sk.map(esc).join(' · ') + '</div></details>';
  return h;
}

// ---- proficiencies left to sort out, and starting equipment ----
// Skills picked twice (the class and the background both give Insight): pick another for each.
function skillSources(c, ci, bi, si) {
  const featC = [bi.featChoices, si.featChoices].filter(Boolean);
  const seen = new Map(), dups = [];
  for (const [from, list] of [[(ci.k || {}).name || 'Class', ci.skills], [(bi.e || {}).name || 'Background', bi.skills],
                              [(si.e || {}).name || 'Species', si.skills], ['Feat', featC.flatMap(f => f.skills)]])
    for (const s of list) { const n = skillName(s); if (seen.has(n)) dups.push([n, from]); else seen.set(n, from); }
  return {seen, dups};
}
const DMG = {S:'slashing', P:'piercing', B:'bludgeoning'};
const PROPS = {F:'finesse', L:'light', T:'thrown', V:'versatile', '2H':'two-handed', A:'ammunition', H:'heavy', R:'reach', LD:'loading', S:'special'};
const FOCUS = {focusSpellcastingArcane:['Crystal', 'Orb', 'Rod', 'Staff', 'Wand'], focusSpellcastingDruidic:['Sprig of Mistletoe', 'Wooden Staff', 'Yew Wand'],
               focusSpellcastingHoly:['Amulet', 'Emblem', 'Reliquary']};
const EQUIP_WORDS = {weaponSimple:'simple weapon', weaponMartial:'martial weapon', weaponSimpleMelee:'simple melee weapon',
  weaponMartialMelee:'martial melee weapon', weaponSimpleRanged:'simple ranged weapon', weaponMartialRanged:'martial ranged weapon',
  instrumentMusical:'musical instrument', toolArtisan:"artisan's tools", setGaming:'gaming set', focusSpellcastingArcane:'arcane focus',
  focusSpellcastingDruidic:'druidic focus', focusSpellcastingHoly:'holy symbol'};
const itemType = x => String((x && x.type) || '').split('|')[0];
function itemData(ref) {
  const items = bldData.b.items || {}, k = String(ref).toLowerCase();
  if (items[k]) return items[k];
  const name = k.split('|')[0];
  return Object.values(items).find(x => x.name.toLowerCase() === name) || null;
}
function equipPool(c, type) { // the items an equipmentType stands for, this edition's book first
  const book = c.edition === 2024 ? 'XPHB' : 'PHB';
  if (FOCUS[type]) return FOCUS[type].map(n => ({name:n}));
  const test = {weaponSimple: x => x.weaponCategory === 'simple', weaponMartial: x => x.weaponCategory === 'martial',
    weaponSimpleMelee: x => x.weaponCategory === 'simple' && itemType(x) === 'M', weaponMartialMelee: x => x.weaponCategory === 'martial' && itemType(x) === 'M',
    weaponSimpleRanged: x => x.weaponCategory === 'simple' && itemType(x) === 'R', weaponMartialRanged: x => x.weaponCategory === 'martial' && itemType(x) === 'R',
    instrumentMusical: x => itemType(x) === 'INS', toolArtisan: x => itemType(x) === 'AT', setGaming: x => itemType(x) === 'GS'}[type];
  if (!test) return [];
  const all = Object.values(bldData.b.items || {}).filter(test), mine = all.filter(x => x.source === book);
  return (mine.length ? mine : all).sort((a, b) => a.name.localeCompare(b.name));
}
// One option of 5etools starting equipment -> {items:[{name, quantity, weight, data}], cp, html, label}.
function equipItems(c, list, id) {
  const out = {items:[], cp:0, html:'', label:[]};
  let k = 0;
  const add = (ref, q, shown) => {
    const x = itemData(ref);
    if (x && x.packContents) { // packs and "Arrows (20)": what's inside
      for (const p of x.packContents) {
        if (typeof p === 'string') add(p, q, '');
        else if (p.item) add(p.item, (p.quantity || 1) * q, p.displayName || '');
        else if (p.special) out.items.push({name:p.special.charAt(0).toUpperCase() + p.special.slice(1), quantity:(p.quantity || 1) * q, weight:0});
      }
      return;
    }
    const name = shown || (x ? x.name : nameOf(ref));
    out.items.push({name:name.charAt(0).toUpperCase() + name.slice(1), quantity:q, weight:x && x.weight || 0, data:x});
  };
  for (const e of list || []) {
    if (typeof e === 'string') { add(e, 1, ''); out.label.push(nameOf(e)); continue; }
    if (!e || typeof e !== 'object') continue;
    const q = e.quantity || 1;
    if (e.item) { add(e.item, q, e.displayName ? plain(e.displayName).replace(/\s*\(.*$/, '') : ''); out.label.push((q > 1 ? q + ' ' : '') + (e.displayName ? plain(e.displayName) : nameOf(e.item))); }
    else if (e.special) { out.items.push({name:e.special.charAt(0).toUpperCase() + e.special.slice(1), quantity:q, weight:0}); out.label.push(e.special); }
    else if (e.equipmentType) {
      const pool = equipPool(c, e.equipmentType), pid = id + '.t' + (k++);
      const word = EQUIP_WORDS[e.equipmentType] || e.equipmentType.replace(/([A-Z])/g, ' $1').toLowerCase();
      out.html += pickBox(pid, 'Pick: ' + word + (q > 1 ? ' (×' + q + ')' : ''), pool.map(x => [x.name, x.name]), 1);
      const n = picked(pid)[0];
      if (n) { const x = pool.find(y => y.name === n); out.items.push({name:n, quantity:q, weight:x && x.weight || 0, data:x && x.type ? x : null}); }
      out.label.push((q > 1 ? q + ' ' : '') + word + (q > 1 ? 's' : ''));
    }
    if (e.value) { out.cp += e.value; out.label.push(e.value / 100 + ' GP'); }
    if (e.containsValue) out.cp += e.containsValue;
  }
  return out;
}
// A class's or background's starting equipment: rows of options (a / b, or A / B / C).
function equipSection(c, data, id, title, goldText) {
  const out = {items:[], cp:0, html:'<div class="small" style="margin-top:10px"><b>' + esc(title) + '</b></div>'};
  const rows = Array.isArray(data) ? data : data && Array.isArray(data.defaultData) ? data.defaultData : [];
  const gold = data && !Array.isArray(data) && data.goldAlternative && String(data.goldAlternative).replace(/\{@dice ([^|}]*)[^}]*\}/g, '$1');
  if (gold) {
    out.html += pickBox(id + '.mode', 'Equipment or gold', [['pack', 'Starting equipment'], ['gold', 'Starting gold (' + plain(gold) + ')']], 1);
    if (picked(id + '.mode')[0] === 'gold') {
      const m = /(\d+d\d+)(?:\s*[×x*]\s*(\d+))?/.exec(plain(gold)), d = bld.draft;
      if (m) {
        const got = (d.gold || {})[id];
        if (got) { out.cp = got * 100; out.html += '<p class="small">Starting gold: <b>' + got + ' gp</b></p>'; }
        else {
          const label = 'Starting gold (' + title + ')';
          for (const x of feed) { const line = feedLine(x), r = new RegExp(label.replace(/[()]/g, '\\$&') + '.*=\\s*(\\d+)\\s*$').exec(line);
            if (r && line.includes(c.name + ': ')) { d.gold = d.gold || {}; d.gold[id] = +r[1] * (+m[2] || 1); builderSave(); } }
          out.html += (d.goldSent || {})[id] ? '<p class="muted small">Rolling...</p>' :
            '<button onclick="bldRollGold(\'' + id + '\', \'' + m[1] + '\', ' + JSON.stringify(label).replace(/"/g, '&quot;') + ')">Roll ' + esc(m[1]) + (m[2] ? ' × ' + m[2] : '') + '</button>';
          if ((d.goldSent || {})[id]) setTimeout(() => { if (bld && bld.step === 'equipment') render(); }, 1000);
        }
      }
      return out;
    }
  }
  rows.forEach((row, i) => {
    const keys = Object.keys(row);
    let key = keys[0];
    if (keys.length > 1) {
      const opts = keys.map(k => [k, '(' + k + ') ' + equipItems(c, row[k], '_').label.join(', ')]);
      out.html += pickBox(id + '.r' + i, 'Choose', opts, 1);
      key = picked(id + '.r' + i)[0];
    } else out.html += '<div class="small">' + esc(equipItems(c, row[key], '_').label.join(', ')) + '</div>';
    if (!key) return;
    const got = equipItems(c, row[key], id + '.r' + i + key);
    out.html += got.html; out.items.push(...got.items); out.cp += got.cp;
  });
  return out;
}
function bldRollGold(id, dice, label) {
  const d = bld.draft; d.goldSent = d.goldSent || {};
  if (d.goldSent[id]) return;
  d.goldSent[id] = true;
  send({op:'roll', formula:dice, label});
  builderSave(); render();
}
// Weapons become attacks; the best armor and a shield are worn and set the armor class.
function gearSheet(c, ch, items, ci) {
  const mod = i => Math.floor((ch.abilities[i] - 10) / 2), prof = 2 + Math.floor(((ci.level || 1) - 1) / 4);
  const profs = ch.weaponProficiencies.map(w => w.toLowerCase());
  const attacks = [];
  for (const it of items) {
    const x = it.data, t = itemType(x);
    if (!x || (t !== 'M' && t !== 'R') || !x.dmg1) continue;
    const props = (x.property || []).map(p => String(p.uri || p).split('|')[0]);
    const ability = t === 'R' ? 1 : props.includes('F') ? (mod(1) > mod(0) ? 1 : 0) : 0;
    const proficient = profs.includes((x.weaponCategory || '') ) || profs.some(w => w.startsWith(x.weaponCategory || '-')) || profs.some(w => w.replace(/s$/, '') === x.name.toLowerCase());
    const hit = mod(ability) + (proficient ? prof : 0), m = mod(ability);
    attacks.push({name:x.name, toHit:(hit >= 0 ? '+' : '') + hit, damage:x.dmg1 + (m ? (m > 0 ? '+' : '') + m : '') + ' ' + (DMG[x.dmgType] || ''),
      range:x.range ? x.range + ' ft.' : props.includes('R') ? '10 ft.' : '5 ft.',
      notes:props.map(p => PROPS[p] || '').filter(Boolean).join(', ') + (x.dmg2 ? ' (' + x.dmg2 + ' two-handed)' : '')});
  }
  let ac = 10 + mod(1), worn = null, shield = null;
  const feats = ch.features.map(f => f.name);
  if (feats.includes('Unarmored Defense')) ac += ((ci.k || {}).name === 'Monk' ? mod(4) : mod(2));
  for (const it of items) {
    const x = it.data, t = itemType(x);
    if (!x || !x.ac) continue;
    if (t === 'S') { shield = shield || it; continue; }
    const v = t === 'LA' ? x.ac + mod(1) : t === 'MA' ? x.ac + Math.min(2, mod(1)) : x.ac;
    if (v > ac || (!worn && v >= ac)) { ac = v; worn = it; }
  }
  if (shield) ac += 2;
  for (const it of items) it.equipped = it === worn || it === shield || (it.data && (itemType(it.data) === 'M' || itemType(it.data) === 'R'));
  return {attacks, ac};
}
function equipmentStep(c) {
  const ci = classInfo(c), bi = backgroundInfo(c), si = speciesInfo(c);
  let h = '<h3>Proficiencies</h3>';
  const {seen, dups} = skillSources(c, ci, bi, si);
  h += '<p class="small"><b>Skills:</b> ' + ([...seen].map(([n, from]) => esc(n) + ' <span class="muted">(' + esc(from) + ')</span>').join(', ') || 'none yet') + '</p>';
  dups.forEach(([n, from], i) => {
    h += pickBox('prof.dup.' + i, n + ' twice (also from ' + from + '): pick another skill', SKILLS.map(s => s[0]).filter(x => !seen.has(x) || picked('prof.dup.' + i).includes(x)).map(x => [x, x]), 1);
  });
  const ch = builderCharacter(c);
  h += '<p class="small"><b>Tools:</b> ' + esc(ch.toolProficiencies.join(', ') || 'none') + '<br><b>Languages:</b> ' + esc(ch.languages.join(', ') || 'none') +
    '<br><b>Armor:</b> ' + esc(ch.armorProficiencies.join(', ') || 'none') + '<br><b>Weapons:</b> ' + esc(ch.weaponProficiencies.join(', ') || 'none') + '</p>';
  h += '<h3>Equipment</h3>';
  if (!ci.k && !bi.e) return h + '<p class="muted small">Pick a class and a background first.</p>';
  h += equipmentInfo(c, ci, bi).html;
  h += '<p class="small"><b>Armor class:</b> ' + ch.armorClass + ' · <b>Attacks:</b> ' + esc(ch.attacks.map(a => a.name + ' ' + a.toHit).join(', ') || 'none') +
    ' · <b>Coins:</b> ' + (ch.coins[3] + ' gp' + (ch.coins[1] ? ', ' + ch.coins[1] + ' sp' : '') + (ch.coins[0] ? ', ' + ch.coins[0] + ' cp' : '')) + '</p>';
  return h;
}
function equipmentInfo(c, ci, bi) {
  const out = {items:[], cp:0, html:''};
  for (const [sec, data, id, title] of [[ci.k, (ci.k || {}).start && ci.k.start.startingEquipment, 'equip.class', 'From your class'],
                                       [bi.e, (bi.e || {}).raw && bi.e.raw.startingEquipment, 'equip.background', 'From your background']]) {
    if (!sec || !data) continue;
    const got = equipSection(c, data, id, title + (sec.name ? ' (' + sec.name + ')' : ''));
    out.html += got.html; out.items.push(...got.items); out.cp += got.cp;
  }
  // Same item twice (two daggers from two places): one line.
  const merged = [];
  for (const it of out.items) { const o = merged.find(x => x.name === it.name); if (o) o.quantity += it.quantity; else merged.push(Object.assign({}, it)); }
  out.items = merged;
  return out;
}

// ---- starting spells: the class's cantrips and spells, with its known or prepared count ----
function builderCaster(k, subclass) {
  const sub = subclass && (k.subclasses || []).find(s => s.name === subclass);
  if (k.caster) return k.caster;
  if (sub && sub.caster) return sub.caster;
  const n = k.name.toLowerCase(), sn = (subclass || '').toLowerCase();
  if (FULL_CASTERS.includes(n)) return 'full';
  if (HALF_CASTERS.includes(n)) return 'half';
  if (n === 'artificer') return 'artificer';
  if (n === 'warlock') return 'pact';
  if (THIRD_CASTERS.some(x => sn.includes(x))) return 'third';
  return '';
}
function builderSlots(kind, level, edition) {
  let caster = 0, pact = null;
  if (kind === 'full') caster = level;
  else if (kind === 'half') caster = edition === 2024 ? Math.ceil(level / 2) : Math.floor(level / 2);
  else if (kind === 'artificer') caster = Math.ceil(level / 2);
  else if (kind === 'third') caster = Math.floor(level / 3);
  else if (kind === 'pact') pact = {slots:level >= 17 ? 4 : level >= 11 ? 3 : level >= 2 ? 2 : 1, level:Math.min(5, Math.ceil(level / 2))};
  const row = SLOT_TABLE[Math.min(20, caster)] || [];
  return {slots:[...Array(9).keys()].map(i => row[i] || 0), pact};
}
function spellsInfo(c, ci, abilities) {
  const k = ci.k, out = {html:'', spells:[], slots:null, pact:null, need:{cantrips:0, spells:0}};
  if (!k) return out;
  const level = Math.max(1, (c.buildRules || {}).level || 1), kind = builderCaster(k, ci.subclass);
  const {slots, pact} = builderSlots(kind, level, c.edition);
  out.slots = slots; out.pact = pact;
  const top = Math.max(slots.reduce((t, n, i) => n > 0 ? i + 1 : t, 0), pact ? pact.level : 0);
  const at = (arr) => Array.isArray(arr) ? arr[Math.min(level, arr.length) - 1] || 0 : 0;
  out.need.cantrips = at(k.cantrips);
  const ck = spellStyle(k.name);
  if (ck === 'spellbook' && top > 0) out.need.spells = 6 + 2 * (level - 1); // a Wizard's starting spellbook
  else if (Array.isArray(k.known)) out.need.spells = at(k.known);
  else if (k.prepared && k.prepared.table) out.need.spells = at(k.prepared.table);
  else if (k.prepared && k.prepared.ability && top > 0) {
    const mod = Math.floor(((abilities || [])[KEYS.indexOf(k.prepared.ability)] - 10) / 2) || 0;
    out.need.spells = Math.max(1, (k.prepared.half ? Math.floor(level / 2) : level) + mod);
  }
  const list = ((bldData.lu.spells || {})[c.edition + '|' + k.name]) || [];
  if (!out.need.cantrips && !out.need.spells && !top) return out;
  out.html += '<p class="small">' + esc(k.name) + ' ' + level + ': ' + [out.need.cantrips ? out.need.cantrips + ' cantrips' : '', out.need.spells ? out.need.spells + (ck === 'spellbook' ? ' spells in your spellbook' : ck === 'known' || Array.isArray(k.known) ? ' spells known' : ' prepared spells') : ''].filter(Boolean).join(', ') +
    (top ? ' · spell slots: ' + slots.map((n, i) => n ? ORD(i + 1) + ' ×' + n : '').filter(Boolean).join(', ') + (pact ? 'pact ' + ORD(pact.level) + ' ×' + pact.slots : '') : '') + '</p>';
  if (out.need.cantrips) out.html += pickBox('spells.cantrips', 'Cantrips', list.filter(x => x[1] === 0).map(x => [x[0], x[0]]), out.need.cantrips);
  if (out.need.spells && top) {
    const pool = list.filter(x => x[1] > 0 && x[1] <= top);
    out.html += pickBox('spells.spells', top > 1 ? 'Spells (up to ' + ORD(top) + ' level)' : 'Level 1 spells', pool.map(x => [x[0], x[1] > 1 ? x[0] + ' (' + x[1] + ')' : x[0]]), out.need.spells);
    for (const n of picked('spells.spells')) { const x = pool.find(y => y[0] === n); if (x) out.spells.push({name:n, level:x[1]}); }
  }
  for (const n of picked('spells.cantrips')) if (list.some(x => x[0] === n && x[1] === 0)) out.spells.push({name:n, level:0});
  if (!list.length && (out.need.cantrips || out.need.spells)) out.html += '<p class="muted small">Your DM\'s app has no spell list for this class: add the spells on the sheet after approval.</p>';
  return out;
}
function spellsStep(c) {
  const ci = classInfo(c), ch = builderCharacter(c), sp = spellsInfo(c, ci, ch.abilities);
  let h = ci.k ? sp.html : '<p class="muted small">Pick a class first.</p>';
  if (ci.k && !sp.html) h += '<p class="small">' + esc(ci.k.name) + ' doesn\'t cast spells at this level.</p>';
  const granted = ch.spells.filter(s => s.alwaysPrepared);
  if (granted.length) h += '<p class="small"><b>Also from your species and feats:</b> ' + esc(granted.map(s => s.name).join(', ')) + '</p>';
  return h;
}

// ---- details, all optional: alignment, personality, appearance, backstory, portrait ----
const ALIGNMENTS = ['Lawful Good', 'Neutral Good', 'Chaotic Good', 'Lawful Neutral', 'Neutral', 'Chaotic Neutral', 'Lawful Evil', 'Neutral Evil', 'Chaotic Evil', 'Unaligned'];
// A 2014 background's d6 / d8 tables (markdown) by their column: {"Personality Trait": [rows], ...}.
function backgroundTables(e) {
  const out = {};
  const lines = String((e && e.text) || '').split('\n');
  for (let i = 0; i < lines.length; i++) {
    const head = /^\|\s*d\d+\s*\|\s*([^|]+?)\s*\|\s*$/.exec(lines[i]);
    if (!head) continue;
    const rows = [];
    for (let j = i + 2; j < lines.length && /^\|/.test(lines[j]); j++) {
      const cells = lines[j].split('|').map(x => x.trim()).filter(Boolean);
      if (cells.length >= 2) rows.push(plain(cells[1]));
    }
    if (rows.length) out[head[1]] = rows;
  }
  return out;
}
function bldArea(n, value) { const box = bldReg[n]; if (box && bld) { bld.draft.picks[box.id] = [value]; builderSave(); } }
function textArea(id, title, rows) {
  const n = bldReg.push({id}) - 1;
  return '<label class="f"><span class="muted small">' + esc(title) + '</span><textarea rows="' + (rows || 3) + '" oninput="bldArea(' + n + ', this.value)">' + esc((bld.draft.picks[id] || [''])[0] || '') + '</textarea></label>';
}
const PERSONALITY = [['Personality Trait', 'Personality traits', 2], ['Ideal', 'Ideals', 1], ['Bond', 'Bonds', 1], ['Flaw', 'Flaws', 1]];
function detailsInfo(c, bi) {
  const out = {html:'', alignment:'', notes:'', portrait:''};
  out.html += '<p class="muted small">Everything here is optional: skip what you like and fill it in later.</p>';
  out.html += pickBox('details.alignment', 'Alignment', ALIGNMENTS.map(a => [a, a]), 1);
  out.alignment = picked('details.alignment')[0] || '';
  const tables = backgroundTables(bi.e), sections = [];
  out.html += '<h3>Personality</h3>';
  for (const [col, title, n] of PERSONALITY) {
    const rows = tables[col] || [];
    if (rows.length) out.html += '<div class="optlist" style="max-height:200px">' + pickBox('details.' + col, title + ' from ' + bi.e.name, rows.map(r => [r, r]), n) + '</div>';
    out.html += freeText('details.own.' + col, rows.length ? 'Or in your own words' : title);
    const got = picked('details.' + col).concat((picked('details.own.' + col)[0] || '').trim() ? [picked('details.own.' + col)[0].trim()] : []);
    if (got.length) sections.push('## ' + title + '\n' + got.map(x => '- ' + x).join('\n'));
  }
  out.html += '<h3>Appearance and backstory</h3>' + textArea('details.appearance', 'Appearance', 3) + textArea('details.backstory', 'Backstory', 6);
  for (const [id, title] of [['details.appearance', 'Appearance'], ['details.backstory', 'Backstory']]) {
    const t = (picked(id)[0] || '').trim();
    if (t) sections.push('## ' + title + '\n' + t);
  }
  out.notes = sections.join('\n\n');
  out.html += freeText('details.portrait', 'Portrait: a link to an image (https://...)');
  const link = (picked('details.portrait')[0] || '').trim();
  out.portrait = /^https?:\/\/\S+$/.test(link) ? link : '';
  if (link && !out.portrait) out.html += '<p class="muted small">That doesn\'t look like a web link.</p>';
  return out;
}

// The sheet so far, from the draft (sent with Finish; later steps add to it).
function builderCharacter(c) {
  const d = bld.draft, ci = classInfo(c), bi = backgroundInfo(c), si = speciesInfo(c);
  const bonus = [0, 0, 0, 0, 0, 0];
  for (const src of [bi.bonus, si.bonus, (bi.featChoices || {}).bonus || {}, (si.featChoices || {}).bonus || {}, ci.bonus,
                     ...ci.featChoices.map(f => f.bonus || {})])
    KEYS.forEach((k, i) => { bonus[i] += src[k] || 0; });
  const base = baseScores(c);
  const abilities = base.map((v, i) => Math.min((c.settings || {}).abilityCap || 20, v + bonus[i])); // the character settings' cap
  const skills = {};
  const featC = [bi.featChoices, si.featChoices, ...ci.featChoices].filter(Boolean);
  for (const s of [...ci.skills, ...bi.skills, ...si.skills, ...featC.flatMap(f => f.skills)]) skills[skillName(s)] = 1;
  skillSources(c, ci, bi, si).dups.forEach((_, i) => { const n = picked('prof.dup.' + i)[0]; if (n) skills[n] = 1; });
  for (const s of ci.expertise) if (skills[s]) skills[s] = 2;
  const uniq = l => [...new Set(l.filter(Boolean))];
  const features = [...ci.features, ...bi.features, ...si.traits];
  for (const f of [...ci.feats, bi.feat, si.feat].filter(Boolean)) features.push({name:f.name, source:'Feat', text:f.text || ''});
  const spells = [...si.spells, ...featC.flatMap(f => f.spells)].map(s => ({name:s.name, level:s.level, prepared:true, alwaysPrepared:true, source:s.source,
    notes:'', uses: s.level > 0 && s.uses ? s.uses : 0, used:0, shortRest:false, resource:''}));
  const k = ci.k, con = Math.floor((abilities[2] - 10) / 2);
  const out = {name:(d.name || '').trim(), abilities, saveProficient:KEYS.map(x => ci.saves.includes(x)), skills,
    species:si.e ? (si.sub ? si.sub.name : si.e.name) : '', background:bi.e ? bi.e.name : '',
    classes:k ? [{name:k.name, subclass:ci.subclass, level:1, hitDie:k.hitDie || 8, hitDiceUsed:0}] : [],
    armorProficiencies:uniq(ci.armor), weaponProficiencies:uniq([...ci.weapons, ...si.weapons]),
    toolProficiencies:uniq([...ci.tools, ...bi.tools, ...si.tools, ...featC.flatMap(f => f.tools)]),
    languages:uniq([...bi.languages, ...si.languages, ...featC.flatMap(f => f.languages)]),
    senses:si.darkvision ? ['Darkvision ' + si.darkvision + ' ft.'] : [], speed:si.speed, features, spells, masteries:ci.masteries};
  // Hit points: the full die at level 1, then the average (half the die + 1) each level.
  if (k) out.maxHp = Math.max(1, (k.hitDie || 8) + con + (ci.level - 1) * Math.max(1, (k.hitDie || 8) / 2 + 1 + con));
  if (k) out.classes[0].level = ci.level;
  out.resources = ci.resources.map(r => r.max < 0 ? Object.assign({}, r, {max:Math.max(1, Math.floor((abilities[-1 - r.max] - 10) / 2))}) : r);
  // The class's spells and slots.
  const sp = spellsInfo(c, ci, abilities);
  for (const x of sp.spells) out.spells.push({name:x.name, level:x.level, prepared:true, alwaysPrepared:false, source:k.name, notes:'', uses:0, used:0, shortRest:false, resource:''});
  if (sp.slots) out.slotsMax = sp.slots;
  if (sp.pact) { out.pactSlots = sp.pact.slots; out.pactLevel = sp.pact.level; }
  // Starting equipment: items (weapons and the armor worn), attacks, armor class and coins.
  const eq = equipmentInfo(c, ci, bi), gear = gearSheet(c, out, eq.items, ci);
  out.items = eq.items.map(it => ({name:it.name, quantity:it.quantity, weight:it.weight || 0, equipped:!!it.equipped, notes:''}));
  out.attacks = gear.attacks; out.armorClass = gear.ac;
  out.coins = [eq.cp % 10, Math.floor(eq.cp / 10) % 10, 0, Math.floor(eq.cp / 100), 0];
  const det = detailsInfo(c, bi);
  out.alignment = det.alignment; out.notes = det.notes; out.portrait = det.portrait;
  if (k && (k.start || {}).spellcastingAbility) out.spellcastingAbility = k.start.spellcastingAbility;
  else if (si.spellAbility) out.spellcastingAbility = si.spellAbility;
  return out;
}
function builderStepBody(c, step) {
  const d = bld.draft;
  if (step === 'basics')
    return '<label class="f"><span class="muted small">Character name</span><input value="' + esc(d.name || '') +
      '" placeholder="Name your character" oninput="builderSet(\'name\', this.value)"></label>' +
      '<p class="muted small">Pick the rest step by step; you can come back to any step before you finish.</p>';
  if (!bldData || bldData.loading) { builderLoad(); return '<p class="muted">Loading the options from your DM\'s app...</p>'; }
  if (step === 'class') {
    const ci = classInfo(c);
    let h = builderList('class', builderClasses(c), 'classes');
    if (ci.k) {
      const facts = [['Hit Die', 'd' + (ci.k.hitDie || 8)], ['Saving Throws', ci.saves.map(k => ABIL[KEYS.indexOf(k)]).join(', ')],
        ['Armor', ci.armor.join(', ') || 'None'], ['Weapons', ci.weapons.join(', ') || 'None']];
      h += bldDetailsCard({name:ci.k.name, source:ci.k.source, facts}, ci.html);
    }
    return h;
  }
  if (step === 'background') {
    const bi = backgroundInfo(c);
    return builderList('background', builderBackgrounds(c), 'backgrounds') + (bi.e ? bldDetailsCard(bi.e, bi.html) : '');
  }
  if (step === 'species') {
    const si = speciesInfo(c);
    return builderList('species', builderSpecies(c), 'species') + (si.e ? bldDetailsCard(si.e, si.html + (si.sub && si.sub.text ? '<details><summary class="small">' + esc(si.sub.name) + '</summary><div class="small">' + md(si.sub.text) + '</div></details>' : '')) : '');
  }
  if (step === 'abilities') return abilitiesStep(c);
  if (step === 'equipment') return equipmentStep(c);
  if (step === 'spells') return spellsStep(c);
  if (step === 'details') return detailsInfo(c, backgroundInfo(c)).html;
  if (step === 'review') {
    const ch = builderCharacter(c), name = ch.name, mod = v => { const x = Math.floor((v - 10) / 2); return (x >= 0 ? '+' : '') + x; };
    let h = '<p><b>' + esc(name || 'No name yet') + '</b> <span class="muted small">' + esc(builderRulesText(c)) + '</span></p>';
    const line = (k, v) => v || v === 0 ? '<div class="small"><b>' + k + ':</b> ' + esc(v) + '</div>' : '';
    const coins = ch.coins[3] + ' gp' + (ch.coins[1] ? ', ' + ch.coins[1] + ' sp' : '') + (ch.coins[0] ? ', ' + ch.coins[0] + ' cp' : '');
    h += '<div class="card">' + line('Class', ch.classes.map(k => k.name + (k.subclass ? ' (' + k.subclass + ')' : '') + ' ' + k.level).join('')) +
      line('Background', ch.background) + line('Species', ch.species) + line('Alignment', ch.alignment) +
      line('Hit points', ch.maxHp) + line('Armor class', ch.armorClass) + line('Speed', ch.speed + ' ft.') +
      '<div class="small"><b>Abilities:</b> ' + ch.abilities.map((v, i) => ABIL[i] + ' ' + v + ' (' + mod(v) + ')').join(' · ') + '</div>' +
      line('Saving throws', KEYS.filter((_, i) => ch.saveProficient[i]).map(x => ABIL[KEYS.indexOf(x)]).join(', ')) +
      line('Skills', Object.keys(ch.skills).map(s => s + (ch.skills[s] === 2 ? ' (expertise)' : '')).join(', ')) +
      line('Languages', ch.languages.join(', ')) + line('Tools', ch.toolProficiencies.join(', ')) +
      line('Armor training', ch.armorProficiencies.join(', ')) + line('Weapons', ch.weaponProficiencies.join(', ')) + line('Senses', ch.senses.join(', ')) + '</div>';
    h += '<div class="card">' + line('Attacks', ch.attacks.map(a => a.name + ' ' + a.toHit + ', ' + a.damage).join(' · ')) +
      line('Limited-use features', (ch.resources || []).map(r => r.name + ' ' + r.max + (r.shortRest ? ' (short rest)' : '')).join(', ')) +
      line('Spell slots', (ch.slotsMax || []).map((n, i) => n ? ORD(i + 1) + ' ×' + n : '').filter(Boolean).join(', ') + (ch.pactSlots ? 'pact ' + ORD(ch.pactLevel) + ' ×' + ch.pactSlots : '')) +
      line('Spells', ch.spells.map(s => s.name + (s.uses ? ' (' + s.uses + '/day)' : '')).join(', ')) +
      line('Features', ch.features.map(f => f.name).join(', ')) +
      line('Equipment', ch.items.map(i => (i.quantity > 1 ? i.quantity + ' ' : '') + i.name).join(', ')) + line('Coins', coins) + '</div>';
    if (ch.notes) h += '<details><summary class="small">Your notes</summary><div class="small">' + md(ch.notes) + '</div></details>';
    const missing = [!ch.classes.length && 'a class', !ch.background && 'a background', !ch.species && 'a species'].filter(Boolean);
    if (missing.length) h += '<p class="small">Not picked yet: ' + missing.join(', ') + '. You can still finish, and your DM can fill it in.</p>';
    return h + (name ? '<p><button class="primary" onclick="builderSubmit()">Finish and send to the DM</button></p>'
                     : '<p class="muted small">Give your character a name in Basics first.</p>');
  }
  return '<p class="muted small">This step comes in a later update of the builder: for now, fill it in on the sheet after the DM approves it.</p>';
}
function builderPage(c) {
  if (c.buildState === 'pending')
    return '<div class="card"><h2>Waiting for the DM</h2><p class="small">' + esc(c.name) + ' is done. Your DM checks the sheet and approves it, or sends it back with a note.</p></div>';
  bldReg = [];
  const b = builderState(c), i = BUILD_STEPS.findIndex(s => s[0] === b.step);
  let h = '<div class="card"><h2>New character</h2><p class="muted small">' + esc(builderRulesText(c)) + '</p>';
  if (c.buildNote) h += '<p class="small"><b>Your DM asks:</b> ' + esc(c.buildNote) + '</p>';
  h += '<div class="tabs">' + BUILD_STEPS.map(([id, label], k) => '<button class="' + (id === b.step ? 'on' : '') +
    '" onclick="builderGo(\'' + id + '\')">' + (k + 1) + '. ' + label + '</button>').join('') + '</div>';
  h += '<h3>' + BUILD_STEPS[i][1] + '</h3>' + builderStepBody(c, b.step);
  h += '<div class="row" style="margin-top:16px"><span class="grow"></span>' +
    (i > 0 ? '<button onclick="builderGo(\'' + BUILD_STEPS[i - 1][0] + '\')">Back</button>' : '') +
    (i < BUILD_STEPS.length - 1 ? '<button class="primary" onclick="builderGo(\'' + BUILD_STEPS[i + 1][0] + '\')">Next</button>' : '') + '</div>';
  return h + '</div>';
}
async function builderSubmit() {
  if (!bld || !bldData || bldData.loading) return;
  clearTimeout(bldTimer);
  const c = sheet.character, ch = builderCharacter(c);
  if (!ch.name) return;
  await send({op:'buildDraft', draft:Object.assign({}, bld.draft, {step:'review'})});
  await send({op:'buildSubmit', character:ch});
  bld = null; shown = ch.name;
}
function levelUpForm() {
  const info = levelUpInfo(), c = info.c;
  let h = '<div class="editbar row"><h1 class="grow">Level up ' + esc(c.name) + '</h1><button onclick="lvl = null; render()">Cancel</button></div>';
  if (!lvl.data) return h + '<p class="muted">Loading the class options...</p>';
  const noData = !lvl.data.classes.length;
  if (noData) h += '<p class="muted small">Your DM\'s app has no 5etools class data, so add the new features and spells yourself.</p>';
  h += '<h2>1. Class</h2><div class="card"><select onchange="setLevelUpClass(this.value)">' +
    c.classes.map((k, i) => '<option value="' + i + '"' + (lvl.cls === i ? ' selected' : '') + '>' + esc(k.name) + ' ' + k.level + ' → ' + (k.level + 1) + '</option>').join('') +
    '<option value="new"' + (lvl.cls < 0 ? ' selected' : '') + '>A new class (multiclass)</option></select> ';
  if (lvl.cls < 0) {
    const have = new Set(c.classes.map(k => k.name.toLowerCase()));
    const options = lvl.data.classes.filter(k => k.edition === c.edition && !have.has(k.name.toLowerCase()) && multiclassOk(c, k.name)).map(k => k.name);
    if ((c.settings || {}).multiclassRules) {
      const blocked = c.classes.filter(k => !multiclassOk(c, k.name));
      h += '<div class="muted small">Multiclass requirements are on: a new class needs 13 in its abilities' + (blocked.length ? '. ' + esc(blocked.map(k => k.name).join(', ')) + ' needs ' + esc(blocked.map(k => mcText(k.name)).join('; ')) + ' first, so no new class yet.' : '.') + '</div>';
      if (blocked.length) options.length = 0;
    }
    if (options.length)
      h += '<select onchange="lvl.newName = this.value; lvl.subclass = lvl.subKey = \'\'; resetLevelUp(); render()"><option value="">Choose...</option>' +
        [...new Set(options)].sort().map(n => '<option' + (lvl.newName === n ? ' selected' : '') + '>' + esc(n) + '</option>').join('') + '</select>';
    else
      h += '<input placeholder="Class name" value="' + esc(lvl.newName) + '" onchange="lvl.newName = this.value.trim(); resetLevelUp(); render()"> Hit die <select onchange="lvl.newHitDie = +this.value; render()">' +
        [6, 8, 10, 12].map(d => '<option value="' + d + '"' + (lvl.newHitDie === d ? ' selected' : '') + '>d' + d + '</option>').join('') + '</select>';
  }
  h += '</div>';
  if (!info.name) return h + '<p class="muted">Choose a class to go on.</p>';
  if (info.needsSubclass || (lvl.cls < 0 && info.data && info.data.subclassLevel <= 1 && info.data.subclasses.length)) {
    h += '<h2>' + esc(info.name) + ' subclass</h2><div class="card"><select onchange="lvl.subKey = this.value; lvl.subclass = this.value.split(\'|\')[0]; render()"><option value="">Choose...</option>' +
      info.data.subclasses.map(x => '<option value="' + esc(x.name + '|' + x.source) + '"' + (lvl.subKey === x.name + '|' + x.source ? ' selected' : '') + '>' + esc(x.name) + ' (' + esc(x.source) + ')</option>').join('') + '</select></div>';
  }
  const con = derive(c).modifiers[2];
  h += '<h2>2. Hit points</h2><div class="card"><div class="muted small">d' + info.hitDie + (con ? ' ' + sign(con) + ' (CON)' : '') + '</div><div class="row seg" style="margin:6px 0">' +
    [['roll', 'Roll'], ['average', 'Average (' + Math.max(1, Math.floor(info.hitDie / 2) + 1 + con) + ')'], ['manual', 'Enter an amount']]
      .filter(([m]) => { const t = (c.settings || {}).hpType; return !t || (t === 'fixed' ? m === 'average' : m === 'roll'); }).map(([m, label]) =>
      '<button class="' + (lvl.hpMode === m || (m === 'roll' && (lvl.hpMode === 'rolling' || lvl.hpMode === 'rolled')) ? 'on' : '') + '"' +
      (lvl.hpMode === 'rolling' || lvl.hpMode === 'rolled' ? ' disabled' : '') + ' onclick="levelUpHp(\'' + m + '\')">' + label + '</button>').join('') + '</div>';
  if ((c.settings || {}).hpType) h += '<div class="muted small">Your DM set hit points to ' + (c.settings.hpType === 'fixed' ? 'the fixed average' : 'rolled') + ' for this character.</div>';
  if (lvl.hpMode === 'rolling') h += '<div class="muted">Rolling...</div>';
  if (lvl.hpMode === 'rolled') h += '<div>' + esc(lvl.rollText) + '</div>';
  if (lvl.hpMode === 'manual') h += '<input type="number" min="1" value="' + (lvl.hp || '') + '" oninput="lvl.hp = Math.max(0, parseInt(this.value, 10) || 0) || null; updateLevelUpReady()" placeholder="HP">';
  if (lvl.hp && lvl.hpMode !== 'manual') h += '<div class="big">+' + lvl.hp + ' HP → ' + (c.maxHp + lvl.hp) + '</div>';
  h += '</div><h2>3. New features</h2><div class="card">';
  if (!info.features.length) h += '<p class="muted small">' + (info.data ? 'No new ' + esc(info.name) + ' features at level ' + info.level + (info.needsSubclass && !lvl.subclass ? ' (choose a subclass to see its features)' : '') + '.' : 'No class data: add features with Edit sheet afterwards.') + '</p>';
  for (const f of info.features)
    h += '<details><summary><label class="c" onclick="event.stopPropagation()"><input type="checkbox" ' + (lvl.skip.has(f.key) ? '' : 'checked') +
      ' onchange=\'if (this.checked) lvl.skip.delete(' + esc(JSON.stringify(f.key)) + '); else lvl.skip.add(' + esc(JSON.stringify(f.key)) + '); render()\'> ' + esc(f.name) + '</label> <span class="muted small">' + esc(f.from) + '</span></summary><div class="pre small">' + esc(f.text) + '</div></details>';
  const grow = resourceChanges(info), fresh = newResources(info);
  if (grow.length || fresh.length) h += '<div class="row small" style="margin-top:8px">' + grow.map(r => '<span class="chip">' + esc(r.name) + ' ' + r.from + ' → ' + r.to + '</span>').join('') +
    fresh.map(r => '<span class="chip">New: ' + esc(r.name) + ' ×' + r.max + (r.shortRest ? ' (short rest)' : ' (long rest)') + '</span>').join('') + '</div>';
  h += '</div>';
  let n = 4;
  if (asiFeature(info)) h += asiSection(info, n++);
  // Spell slots aren't shown: they come from the class tables and are applied with the level.
  if (info.spells.length) {
    const need = spellNeeds(info);
    const what = [need.cantrips ? need.cantrips + ' new cantrip' + (need.cantrips > 1 ? 's' : '') : '', need.spells ? need.spells + ' new spell' + (need.spells > 1 ? 's' : '') : ''].filter(x => x).join(' and ');
    h += '<h2>' + n++ + '. New spells</h2><div class="card">' +
      (what ? '<p class="small">' + esc(info.name) + ' ' + info.level + ' gives you ' + what + '.</p>' :
              '<p class="muted small">No new spells to learn at this level' + (info.data ? '' : ' that the DM\'s data knows of') + ': pick any your class grants, or none.</p>') +
      (info.allSpells ? '<p class="muted small">The DM\'s data has no ' + esc(info.name) + ' spell list, so every spell is here: pick the ones your class or subclass grants.</p>' +
        '<div class="row"><span class="muted small">Spell levels up to</span><select onchange="lvl.topLevel = +this.value; filterLevelUpSpells(lvl.filter)">' +
        [0, 1, 2, 3, 4, 5, 6, 7, 8, 9].map(l => '<option value="' + l + '"' + (l === lvl.topLevel ? ' selected' : '') + '>' + (l ? l : 'cantrips') + '</option>').join('') + '</select></div>' : '') +
      '<div class="row"><input class="grow" placeholder="Search ' + esc(info.allSpells ? 'all' : info.name) + ' spells" value="' + esc(lvl.filter) + '" oninput="filterLevelUpSpells(this.value)">' +
      '<span class="muted small" id="lvlCount">' + spellCountText(info) + '</span></div>' +
      (what ? '<label class="c small"><input type="checkbox"' + (lvl.later ? ' checked' : '') + ' onchange="lvl.later = this.checked; updateLevelUpReady()"> Pick later</label>' : '') +
      '<div id="lvlSpells" style="margin-top:6px;max-height:420px;overflow:auto">' + levelUpSpellList() + '</div></div>';
  }
  const why = levelUpReady(info);
  return h + '<div class="row" style="margin-top:16px"><span class="grow muted small" id="lvlWhy">' + esc(why) + '</span><button onclick="lvl = null; render()">Cancel</button>' +
    '<label class="small"><input type="checkbox" ' + (lvl.snapshot === false ? '' : 'checked') + ' onchange="lvl.snapshot = this.checked"> Save a snapshot first</label> ' +
    '<button id="lvlGo" class="primary" ' + (why ? 'disabled' : '') + ' onclick="finishLevelUp()">Level up</button></div>';
}
async function finishLevelUp() {
  const info = levelUpInfo();
  if (levelUpReady(info)) return;
  if (lvl.snapshot !== false) await send({op:'snapshot', label:'Before level ' + (info.c.classes.reduce((n, k) => n + k.level, 0) + 1)});
  const c = JSON.parse(JSON.stringify(info.c));
  c.classes = info.classes;
  const asi = asiFeature(info), d = asi ? asiChanges(info) : null, feat = d && lvl.asi.mode === 'feat' ? chosenFeat(info) : null;
  const conGain = d ? conHpGain(info, d) : 0;
  c.maxHp += lvl.hp + conGain;
  if (d) c.abilities = c.abilities.map((s, i) => s + d[i]);
  for (const f of info.features) {
    if (lvl.skip.has(f.key)) continue;
    if (f !== asi) c.features.push({name:f.name, source:f.from, text:f.text});
    else if (feat) c.features.push({name:feat.name, source:'Feat, ' + f.from, text:feat.text + (d.some(x => x) ? '\n\nChosen: ' + asiText(d) : '')});
    else c.features.push({name:f.name, source:f.from, text:asiText(d) + '\n\n' + f.text});
  }
  for (const r of resourceChanges(info)) c.resources[r.i].max = r.to;
  for (const r of newResources(info)) c.resources.push(r);
  for (const [n, l] of levelUpChoices(info)) if (lvl.spells.has(n)) c.spells.push({name:n, level:l, prepared:true, alwaysPrepared:false, source:info.name, notes:''});
  c.slotsMax = lvl.slots.slice(); c.pactSlots = lvl.pactSlots; c.pactLevel = lvl.pactLevel;
  const gain = lvl.hp + Math.max(0, conGain);
  const e = JSON.parse(editedPart(c));
  for (const k of Object.keys(e.skills)) if (!e.skills[k]) delete e.skills[k];
  lvl = null; render(); window.scrollTo(0, 0);
  await send({op:'edit', character:e});
  send({op:'heal', amount:gain});
}
function setTab(id) { tab = id; try { localStorage.setItem('tab', id); } catch (e) {} render(); }
</script></body></html>
)page";

// The page's service worker (https only): the page and its files come from the network when it can be
// reached, else from the copy kept last time, so a player's sheet opens offline. live.json isn't cached here;
// the page keeps its own last copy.
const char* kServiceWorker = R"sw(self.addEventListener('install', () => self.skipWaiting());
self.addEventListener('activate', e => e.waitUntil(self.clients.claim()));
self.addEventListener('fetch', e => {
  const u = new URL(e.request.url);
  if (e.request.method !== 'GET' || u.origin !== location.origin || /live\.json$|\/action$/.test(u.pathname)) return;
  e.respondWith(fetch(e.request).then(r => {
    if (r.ok) { const copy = r.clone(); caches.open('dnd-page').then(c => c.put(e.request, copy)); }
    return r;
  }).catch(() => caches.match(e.request)));
});
)sw";

template <typename T>
bool readNumber(const json& j, const char* key, T& out) {
    if (!j.contains(key) || !j[key].is_number()) return false;
    out = j[key].get<T>();
    return true;
}

std::string joinNames(const std::vector<std::string>& names) {
    std::string out;
    for (const auto& n : names) out += (out.empty() ? "" : ", ") + n;
    return out;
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

const std::vector<std::string>& builderMethods() {
    static const std::vector<std::string> methods = {"pointbuy", "array", "roll", "manual"};
    return methods;
}

json builderRules(const Character& c) {
    json r = json::parse(c.buildRules.empty() ? "{}" : c.buildRules, nullptr, false);
    if (!r.is_object()) r = json::object();
    json out{{"level", std::clamp(r.value("level", 1), 1, 20)},
             {"methods", json::array()},
             {"books", r.value("books", std::string("all")) == "core" ? "core" : "all"},
             {"worldHomebrew", r.value("worldHomebrew", true)},
             {"otherHomebrew", r.value("otherHomebrew", true)}};
    for (const auto& m : r.value("methods", json(builderMethods())))
        if (m.is_string() &&
            std::find(builderMethods().begin(), builderMethods().end(), m.get<std::string>()) != builderMethods().end())
            out["methods"].push_back(m);
    if (out["methods"].empty()) out["methods"] = builderMethods();
    return out;
}

std::string builderRulesText(const Character& c) {
    const json r = builderRules(c);
    static const std::map<std::string, std::string> names = {
        {"pointbuy", "point buy"}, {"array", "standard array"}, {"roll", "rolled"}, {"manual", "manual scores"}};
    std::string methods;
    for (std::size_t i = 0; i < r["methods"].size(); ++i) {
        if (i) methods += i + 1 == r["methods"].size() ? " or " : ", ";
        methods += names.at(r["methods"][i].get<std::string>());
    }
    std::string sources = r["books"] == "core" ? "core books" : "all books";
    if (r["worldHomebrew"].get<bool>()) sources += ", world homebrew";
    if (r["otherHomebrew"].get<bool>()) sources += ", other homebrew";
    return "Level " + std::to_string(r["level"].get<int>()) + ", " + std::to_string(c.edition) + " rules, " + methods +
           ", " + sources;
}

std::string newPlayerToken() {
    static const char* alphabet = "abcdefghjkmnpqrstuvwxyz23456789";
    std::random_device rd;
    std::uniform_int_distribution<int> pick(0, 30);
    std::string token;
    for (int i = 0; i < 16; ++i) token.push_back(alphabet[pick(rd)]);
    return token;
}

namespace {

// "**Casting Time:** 1 action" -> "1 action" from a spell's reference text, "" if missing.
std::string factFrom(const std::string& text, const std::string& name) {
    const std::string key = "**" + name + ":** ";
    const auto at = text.find(key);
    if (at == std::string::npos) return "";
    const auto start = at + key.size();
    std::string value = text.substr(start, text.find('\n', start) - start);
    while (!value.empty() && value.back() == ' ') value.pop_back();
    return value;
}

// What the page's spells table and Actions tab show for a spell, from its reference text.
void addSpellInfo(json& spell, const std::string& text) {
    spell["time"] = factFrom(text, "Casting Time");
    spell["range"] = factFrom(text, "Range");
    spell["duration"] = factFrom(text, "Duration");
    spell["concentration"] = spell["duration"].get<std::string>().find("Concentration") != std::string::npos;
    spell["components"] = factFrom(text, "Components");
    spell["activation"] = static_cast<int>(activationOf(spell["time"].get<std::string>()));
    const auto subtitle = text.find("\n*");
    if (subtitle != std::string::npos) { // "*1st-level evocation*" or "*Level 1 Evocation (Wizard)*"
        const auto end = text.find('*', subtitle + 2);
        spell["school"] = end == std::string::npos ? "" : text.substr(subtitle + 2, end - subtitle - 2);
    }
    std::string school = spell.value("school", "");
    spell["ritual"] = school.find("(ritual)") != std::string::npos;
    if (spell["ritual"].get<bool>()) spell["school"] = trim(school.substr(0, school.find("(ritual)")));
    static const std::pair<const char*, const char*> saves[] = {
        {"Strength saving throw", "STR"},     {"Dexterity saving throw", "DEX"}, {"Constitution saving throw", "CON"},
        {"Intelligence saving throw", "INT"}, {"Wisdom saving throw", "WIS"},    {"Charisma saving throw", "CHA"}};
    spell["save"] = "";
    for (const auto& [phrase, ability] : saves)
        if (text.find(phrase) != std::string::npos) {
            spell["save"] = ability;
            break;
        }
    spell["attack"] = text.find("spell attack") != std::string::npos;
    // The first dice in the description (after the facts block).
    const auto facts = text.rfind(":** ");
    const auto body = facts == std::string::npos ? 0 : text.find('\n', facts);
    static const std::regex dice(R"(\b(\d+d\d+(?:\s*\+\s*\d+)?)\b)");
    std::smatch m;
    const std::string rest = body == std::string::npos ? "" : text.substr(body);
    spell["dice"] = std::regex_search(rest, m, dice) ? std::regex_replace(m[1].str(), std::regex("\\s+"), "") : "";
    const SpellScaling scaling = spellScaling(text); // worked out in the page's Cast rolls
    spell["perSlot"] = scaling.perSlot;
    spell["cantripScale"] = scaling.cantrip;
}

} // namespace

std::string portraitsJson(const std::vector<Character>& party) {
    static const char* digits = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    json out = json::object();
    for (const auto& c : party) {
        const std::string path = portraitPath(c);
        if (path.empty()) continue;
        const auto data = readFile(path);
        if (!data || data->empty() || data->size() > 1024 * 1024) continue;
        const auto dot = path.rfind('.');
        std::string ext = dot == std::string::npos ? "" : path.substr(dot + 1);
        for (auto& ch : ext) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        const std::string type = ext == "png"   ? "image/png"
                                 : ext == "gif" ? "image/gif"
                                 : ext == "bmp" ? "image/bmp"
                                                : "image/jpeg";
        std::string b64;
        b64.reserve((data->size() + 2) / 3 * 4);
        for (std::size_t i = 0; i < data->size(); i += 3) {
            const auto byte = [&data](std::size_t k) {
                return k < data->size() ? static_cast<unsigned char>((*data)[k]) : 0u;
            };
            const unsigned v = (byte(i) << 16) | (byte(i + 1) << 8) | byte(i + 2);
            b64 += digits[(v >> 18) & 63];
            b64 += digits[(v >> 12) & 63];
            b64 += i + 1 < data->size() ? digits[(v >> 6) & 63] : '=';
            b64 += i + 2 < data->size() ? digits[v & 63] : '=';
        }
        out[c.name] = "data:" + type + ";base64," + std::move(b64);
    }
    return out.dump();
}

std::string playerSheetJson(const Character& c, const std::map<std::string, std::string>& spellText,
                            const std::vector<std::string>& rolls, bool owner, bool xpLeveling,
                            const std::map<std::string, std::string>& conditionText, bool encumbrance, bool critDouble,
                            const std::map<std::string, std::pair<CharacterEffect, bool>>& itemData,
                            const std::vector<WildShape>& wildShapes) {
    // Conditions' roll effects for the page's AC, speed and roll math (2014 exhaustion as "Exhaustion 1"-"3").
    json conditionEffects = json::object();
    for (const char* name : kConditionNames)
        if (auto e = conditionEffect(name, c.edition)) conditionEffects[name] = effectsJson({*e})[0];
    for (int level = 1; level <= 3; ++level)
        if (auto e = conditionEffect("Exhaustion " + std::to_string(level), c.edition))
            conditionEffects[e->name] = effectsJson({*e})[0];
    // The page's own shape (arrays by ability / level / coin), independent of the file format.
    json character{
        {"name", c.name},
        {"player", c.player},
        {"species", c.species},
        {"background", c.background},
        {"portrait", !portraitPath(c).empty()},
        {"abilities", c.abilities},
        {"saveProficient", c.saveProficient},
        {"armorClass", c.armorClass},
        {"maxHp", c.maxHp},
        {"maxHpChange", c.maxHpChange},
        {"concentration", c.concentration},
        {"exhaustion", c.exhaustion},
        {"trackAmmo", c.trackAmmo},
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
        {"infusions",
         [&c] {
             json list = json::array();
             for (const auto& x : c.infusions) list.push_back({{"name", x.name}, {"item", x.item}});
             return list;
         }()},
        {"infusionLimits", {infusionLimits(c).first, infusionLimits(c).second}},
        {"masteries", c.masteries},
        {"diceColor", c.diceColor},
        {"details",
         [&c, owner] {
             json d = json::object();
             // Others see the characteristics and appearance; the personality and backstory stay the player's.
             static const std::set<std::string> shared = {"gender", "eyes", "size", "height", "faith",
                                                          "hair",   "skin", "age",  "weight", "appearance"};
             for (const auto& [key, member] : CharacterDetails::fields())
                 if (owner || shared.count(key)) d[key] = c.details.*member;
             return d;
         }()},
        {"snapshots",
         [&c] {
             json list = json::array();
             for (const auto& s : c.snapshots)
                 list.push_back({{"time", s.time}, {"label", s.label}, {"changes", s.changes}});
             return list;
         }()},
        {"settings",
         {{"hpType", c.settings.hpType},
          {"coinWeight", c.settings.coinWeight},
          {"encumbrance", c.settings.encumbrance},
          {"multiclassRules", c.settings.multiclassRules},
          {"abilityCap", c.settings.abilityCap}}},
        {"masteryLimit", masteryLimit(c)},
        {"notes", c.notes},
        {"armorProficiencies", c.armorProficiencies},
        {"weaponProficiencies", c.weaponProficiencies},
        {"toolProficiencies", c.toolProficiencies},
        {"languages", c.languages},
        {"senses", c.senses},
        {"resistances", c.resistances},
        {"immunities", c.immunities},
        {"vulnerabilities", c.vulnerabilities},
        {"saveNotes", c.saveNotes},
        {"alignment", c.alignment},
        {"experience", c.experience},
        {"edition", c.edition},
        {"jackOfAllTrades", c.jackOfAllTrades},
        {"initiativeOverride", c.initiativeOverride ? json(*c.initiativeOverride) : json()},
        {"passivePerceptionOverride", c.passivePerceptionOverride ? json(*c.passivePerceptionOverride) : json()}};
    if (!c.buildState.empty()) { // the character builder
        character["buildState"] = c.buildState;
        character["buildNote"] = c.buildNote;
        character["buildRules"] = builderRules(c);
        if (owner) character["buildDraft"] = json::parse(c.buildDraft.empty() ? "{}" : c.buildDraft, nullptr, false);
    }
    character["skills"] = json::object();
    for (const auto& [name, level] : c.skills) character["skills"][name] = level;
    character["classes"] = json::array();
    for (const auto& k : c.classes)
        character["classes"].push_back({{"name", k.name},
                                        {"subclass", k.subclass},
                                        {"level", k.level},
                                        {"hitDie", k.hitDie},
                                        {"hitDiceUsed", k.hitDiceUsed}});
    character["effects"] = effectsJson(c.effects);
    character["companions"] = companionsJson(c.companions);
    character["wildShape"] = c.wildShape ? wildShapeJson(*c.wildShape) : json();
    character["armorClassWithEffects"] = effectiveArmorClass(c);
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
    for (const auto& sp : c.spells) {
        json spell{{"name", sp.name},           {"level", sp.level},
                   {"prepared", sp.prepared},   {"alwaysPrepared", sp.alwaysPrepared},
                   {"source", sp.source},       {"notes", sp.notes},
                   {"uses", sp.uses},           {"used", sp.used},
                   {"shortRest", sp.shortRest}, {"resource", sp.resource},
                   {"edition", sp.edition}};
        if (const auto it = spellText.find(sp.name); it != spellText.end()) addSpellInfo(spell, it->second);
        character["spells"].push_back(spell);
    }
    character["items"] = json::array();
    for (const auto& it : c.items) {
        character["items"].push_back({{"name", it.name},
                                      {"quantity", it.quantity},
                                      {"weight", it.weight},
                                      {"equipped", it.equipped},
                                      {"attuned", it.attuned},
                                      {"spent", it.spent},
                                      {"needsAttunement", it.needsAttunement},
                                      {"type", it.type},
                                      {"rarity", it.rarity},
                                      {"properties", it.properties},
                                      {"cost", it.cost},
                                      {"attunementNote", it.attunementNote},
                                      {"description", it.description},
                                      {"container", it.container}});
        if (const auto rule = containerRule(it)) // a container: capacity (0 = no limit), weightless contents
            character["items"].back()["box"] = {{"capacity", rule->capacity}, {"weightless", rule->weightless}};
        if (it.effect)
            character["items"].back()["effect"] = effectsJson({*it.effect})[0];
        else if (const auto d = itemData.find(it.name); d != itemData.end()) {
            character["items"].back()["dataEffect"] = effectsJson({d->second.first})[0];
            character["items"].back()["dataNeedsAttunement"] = d->second.second;
        }
    }
    character["features"] = json::array();
    for (const auto& f : c.features)
        character["features"].push_back({{"name", f.name},
                                         {"source", f.source},
                                         {"text", f.text},
                                         {"activation", static_cast<int>(activationOf(f.text))},
                                         {"group", static_cast<int>(featureGroup(c, f))}});
    json spells = json::object();
    for (const auto& s : c.spells)
        if (const auto it = spellText.find(s.name); it != spellText.end()) spells[s.name] = it->second;
    const SlotRecovery rule = slotRecovery(c);
    const json recovery = rule.available()
                              ? json{{"feature", rule.feature}, {"budget", rule.budget}, {"maxLevel", rule.maxLevel}}
                              : json();
    json conditions = json::object();
    for (const auto& name : c.conditions)
        if (const auto it = conditionText.find(name); it != conditionText.end()) conditions[name] = it->second;
    json journal = json::array();
    for (const auto& e : c.journal) journal.push_back({{"date", e.date}, {"title", e.title}, {"text", e.text}});
    character["journal"] = journal;
    if (!owner) {
        character["notes"] = "";
        character["journal"] = json::array();
        character["items"] = json::array();
        character["coins"] = json::array({0, 0, 0, 0, 0});
        character["customRolls"] = json::array();
    }
    return json{{"character", character},
                {"spellText", spells},
                {"conditionText", conditions},
                {"rules", sheetRules(c)},
                {"rolls", owner ? rolls : std::vector<std::string>()},
                {"xpLeveling", xpLeveling},
                {"encumbrance", encumbrance},
                {"critDouble", critDouble},
                {"slotRecovery", recovery},
                {"effectTable", owner ? effectsJson(effectTable(c)) : json::array()},
                {"conditionEffects", conditionEffects},
                {"wildShapes",
                 [&] {
                     json list = json::array();
                     if (owner)
                         for (const auto& w : wildShapes) list.push_back(wildShapeJson(w));
                     return list;
                 }()}}
        .dump();
}

std::string rollFeedJson(const std::vector<FeedRoll>& rolls) {
    json out = json::array();
    for (const auto& r : rolls) out.push_back({{"time", r.time}, {"who", r.who}, {"text", r.text}});
    return out.dump();
}

namespace {

std::vector<std::string> textList(const json& j, const char* key, std::size_t maxItems) {
    std::vector<std::string> out;
    if (!j.contains(key) || !j[key].is_array()) return out;
    for (const auto& v : j[key])
        if (v.is_string() && out.size() < maxItems && !v.get<std::string>().empty())
            out.push_back(v.get<std::string>().substr(0, 200));
    return out;
}

int number(const json& j, const char* key, int fallback, int lo, int hi) {
    if (!j.contains(key) || !j[key].is_number()) return fallback;
    const double v = j[key].get<double>();
    return std::clamp(static_cast<int>(v), lo, hi);
}

// The player's edit mode: the page-shaped character (see playerSheetJson) onto `c`. Live play state,
// inventory, coins, notes and the player link are left alone (they have their own actions).
void applySheetEdit(Character& c, const json& e) {
    // Only the fields the edit has change.
    const auto setText = [&e](const char* key, std::string& out, std::size_t max) {
        if (e.contains(key) && e[key].is_string()) out = text(e, key, max);
    };
    const auto setList = [&e](const char* key, std::vector<std::string>& out, std::size_t max) {
        if (e.contains(key) && e[key].is_array()) out = textList(e, key, max);
    };
    setText("player", c.player, 120);
    setText("species", c.species, 120);
    setText("background", c.background, 120);
    setText("alignment", c.alignment, 60);
    c.experience = number(e, "experience", c.experience, 0, 10000000);
    if (e.contains("classes") && e["classes"].is_array()) {
        std::vector<CharacterClass> classes;
        for (const auto& k : e["classes"]) {
            if (!k.is_object() || classes.size() >= 12) continue;
            CharacterClass cl;
            cl.name = text(k, "name", 60);
            cl.subclass = text(k, "subclass", 80);
            cl.level = number(k, "level", 1, 1, 20);
            cl.hitDie = number(k, "hitDie", 8, 4, 12);
            cl.hitDiceUsed = number(k, "hitDiceUsed", 0, 0, cl.level);
            if (!cl.name.empty()) classes.push_back(cl);
        }
        c.classes = classes;
    }
    if (e.contains("abilities") && e["abilities"].is_array() && e["abilities"].size() == 6)
        for (std::size_t i = 0; i < 6; ++i)
            if (e["abilities"][i].is_number()) c.abilities[i] = std::clamp(e["abilities"][i].get<int>(), 1, 30);
    if (e.contains("saveProficient") && e["saveProficient"].is_array() && e["saveProficient"].size() == 6)
        for (std::size_t i = 0; i < 6; ++i)
            if (e["saveProficient"][i].is_boolean()) c.saveProficient[i] = e["saveProficient"][i].get<bool>();
    if (e.contains("skills") && e["skills"].is_object()) {
        c.skills.clear();
        for (const auto& info : characterSkills())
            if (e["skills"].contains(info.name) && e["skills"][info.name].is_number()) {
                const int level = std::clamp(e["skills"][info.name].get<int>(), 0, 2);
                if (level > 0) c.skills.emplace_back(info.name, level);
            }
    }
    if (e.contains("jackOfAllTrades") && e["jackOfAllTrades"].is_boolean())
        c.jackOfAllTrades = e["jackOfAllTrades"].get<bool>();
    setList("armorProficiencies", c.armorProficiencies, 50);
    setList("weaponProficiencies", c.weaponProficiencies, 50);
    setList("toolProficiencies", c.toolProficiencies, 50);
    setList("languages", c.languages, 50);
    setList("senses", c.senses, 20);
    setList("resistances", c.resistances, 30);
    setList("immunities", c.immunities, 30);
    setList("vulnerabilities", c.vulnerabilities, 30);
    setList("saveNotes", c.saveNotes, 20);
    setList("masteries", c.masteries, 12);
    c.armorClass = number(e, "armorClass", c.armorClass, 0, 50);
    c.maxHp = number(e, "maxHp", c.maxHp, 1, 9999);
    c.hp = std::min(c.hp, c.currentMaxHp());
    c.speed = number(e, "speed", c.speed, 0, 500);
    const auto optionalNumber = [&e](const char* key, std::optional<int>& out, int lo, int hi) {
        if (!e.contains(key)) return;
        if (e[key].is_number())
            out = std::clamp(e[key].get<int>(), lo, hi);
        else if (e[key].is_null())
            out.reset();
    };
    optionalNumber("initiativeOverride", c.initiativeOverride, -20, 30);
    optionalNumber("passivePerceptionOverride", c.passivePerceptionOverride, 0, 50);
    setText("spellcastingAbility", c.spellcastingAbility, 3);
    if (e.contains("slotsMax") && e["slotsMax"].is_array() && e["slotsMax"].size() == 9)
        for (std::size_t i = 0; i < 9; ++i) {
            c.slotsMax[i] = e["slotsMax"][i].is_number() ? std::clamp(e["slotsMax"][i].get<int>(), 0, 9) : 0;
            c.slotsUsed[i] = std::min(c.slotsUsed[i], c.slotsMax[i]);
        }
    c.pactSlots = number(e, "pactSlots", c.pactSlots, 0, 9);
    c.pactLevel = number(e, "pactLevel", c.pactLevel, 0, 9);
    c.pactUsed = std::min(c.pactUsed, c.pactSlots);
    if (e.contains("resources") && e["resources"].is_array()) {
        std::vector<CharacterResource> list;
        for (const auto& r : e["resources"]) {
            if (!r.is_object() || list.size() >= 50) continue;
            CharacterResource res;
            res.name = text(r, "name", 80);
            res.max = number(r, "max", 1, 1, 99);
            res.used = number(r, "used", 0, 0, res.max);
            res.shortRest = r.value("shortRest", false);
            if (!res.name.empty()) list.push_back(res);
        }
        c.resources = list;
    }
    if (e.contains("attacks") && e["attacks"].is_array()) {
        std::vector<CharacterAttack> list;
        for (const auto& a : e["attacks"]) {
            if (!a.is_object() || list.size() >= 100) continue;
            CharacterAttack at{text(a, "name", 80), text(a, "toHit", 30), text(a, "damage", 120), text(a, "range", 40),
                               text(a, "notes", 300)};
            if (!at.name.empty()) list.push_back(at);
        }
        c.attacks = list;
    }
    if (e.contains("spells") && e["spells"].is_array()) {
        std::vector<CharacterSpell> list;
        for (const auto& s : e["spells"]) {
            if (!s.is_object() || list.size() >= 300) continue;
            CharacterSpell sp;
            sp.name = text(s, "name", 80);
            sp.level = number(s, "level", 0, 0, 9);
            sp.prepared = s.value("prepared", false);
            sp.alwaysPrepared = s.value("alwaysPrepared", false);
            sp.source = text(s, "source", 80);
            sp.notes = text(s, "notes", 1000);
            sp.uses = number(s, "uses", 0, 0, 99);
            sp.used = number(s, "used", 0, 0, sp.uses);
            sp.shortRest = s.value("shortRest", false);
            sp.resource = text(s, "resource", 80);
            sp.edition = number(s, "edition", 0, 0, 2024);
            if (sp.edition != 2014 && sp.edition != 2024) sp.edition = 0;
            if (!sp.name.empty()) list.push_back(sp);
        }
        c.spells = list;
    }
    if (e.contains("features") && e["features"].is_array()) {
        std::vector<CharacterFeature> list;
        for (const auto& f : e["features"]) {
            if (!f.is_object() || list.size() >= 300) continue;
            CharacterFeature ft{text(f, "name", 120), text(f, "source", 80), text(f, "text", 20000)};
            if (!ft.name.empty()) list.push_back(ft);
        }
        c.features = list;
    }
}

// "Max HP 24 -> 31; added the spell Fireball": what changed between two character files.
std::string describeChanges(const json& before, const json& after, std::vector<std::string>& keys) {
    static const std::map<std::string, std::string> labels = {{"player", "player"},
                                                              {"species", "species"},
                                                              {"background", "background"},
                                                              {"alignment", "alignment"},
                                                              {"experience", "XP"},
                                                              {"armorClass", "AC"},
                                                              {"maxHp", "max HP"},
                                                              {"hp", "HP"},
                                                              {"speed", "speed"},
                                                              {"initiative", "initiative"},
                                                              {"passivePerception", "passive Perception"},
                                                              {"spellcastingAbility", "spellcasting ability"},
                                                              {"jackOfAllTrades", "Jack of All Trades"}};
    static const std::map<std::string, std::string> lists = {{"spells", "spell"},   {"features", "feature"},
                                                             {"attacks", "attack"}, {"resources", "feature with uses"},
                                                             {"items", "item"},     {"classes", "class"}};
    std::vector<std::string> parts;
    for (const auto& [key, value] : after.items()) {
        if (key == "playerChanges" || (before.contains(key) && before[key] == value)) continue;
        keys.push_back(key);
        const json old = before.contains(key) ? before[key] : json();
        if (const auto l = labels.find(key); l != labels.end() && !value.is_structured()) {
            const auto show = [](const json& v) { return v.is_string() ? v.get<std::string>() : v.dump(); };
            parts.push_back(l->second + " " + (old.is_null() ? "-" : show(old)) + " -> " + show(value));
        } else if (const auto n = lists.find(key); n != lists.end() && value.is_array() && old.is_array()) {
            const std::size_t partsBefore = parts.size();
            if (key == "classes") // "Wizard 4 -> 5"
                for (const auto& k : value)
                    for (const auto& o : old)
                        if (o.value("name", std::string()) == k.value("name", std::string()) &&
                            o.value("level", 0) != k.value("level", 0))
                            parts.push_back(k.value("name", std::string()) + " " + std::to_string(o.value("level", 0)) +
                                            " -> " + std::to_string(k.value("level", 0)));
            std::set<std::string> was, now;
            for (const auto& x : old) was.insert(x.value("name", std::string()));
            for (const auto& x : value) now.insert(x.value("name", std::string()));
            bool named = false;
            for (const auto& x : now)
                if (!was.count(x)) {
                    parts.push_back("added the " + n->second + " " + x);
                    named = true;
                }
            for (const auto& x : was)
                if (!now.count(x)) {
                    parts.push_back("removed the " + n->second + " " + x);
                    named = true;
                }
            if (!named && parts.size() == partsBefore) parts.push_back("changed " + key);
        } else if (key == "abilities" && value.is_object() && old.is_object()) { // {"str": 10, ...}
            static const char* keys6[] = {"str", "dex", "con", "int", "wis", "cha"};
            static const char* names[] = {"STR", "DEX", "CON", "INT", "WIS", "CHA"};
            for (std::size_t i = 0; i < 6; ++i)
                if (old.value(keys6[i], json()) != value.value(keys6[i], json()))
                    parts.push_back(std::string(names[i]) + " " + old.value(keys6[i], json()).dump() + " -> " +
                                    value.value(keys6[i], json()).dump());
        } else if (key == "skills" && value.is_object() && old.is_object()) { // {"Arcana": 2, ...}
            static const char* levels[] = {"not proficient", "proficient", "expertise"};
            const auto level = [](const json& j, const std::string& name) {
                return std::clamp(j.contains(name) && j[name].is_number_integer() ? j[name].get<int>() : 0, 0, 2);
            };
            for (const auto& s : characterSkills())
                if (level(old, s.name) != level(value, s.name))
                    parts.push_back(std::string(s.name) + " " + levels[level(old, s.name)] + " -> " +
                                    levels[level(value, s.name)]);
        } else {
            static const std::map<std::string, std::string> words = {{"saveProficiencies", "saving throws"},
                                                                     {"skills", "skills"},
                                                                     {"spellSlots", "spell slots"},
                                                                     {"pactMagic", "pact magic"},
                                                                     {"armorProficiencies", "armor proficiencies"},
                                                                     {"weaponProficiencies", "weapon proficiencies"},
                                                                     {"toolProficiencies", "tool proficiencies"},
                                                                     {"languages", "languages"},
                                                                     {"senses", "senses"},
                                                                     {"resistances", "resistances"},
                                                                     {"immunities", "immunities"},
                                                                     {"vulnerabilities", "vulnerabilities"},
                                                                     {"saveNotes", "saving throw notes"},
                                                                     {"masteries", "weapon masteries"},
                                                                     {"spellSlotsUsed", "used spell slots"}};
            const auto w = words.find(key);
            parts.push_back("changed " + (w != words.end() ? w->second : key));
        }
    }
    std::string out;
    for (const auto& p : parts) out += (out.empty() ? "" : "; ") + p;
    return out;
}

std::string nowText() {
    const std::time_t t = std::time(nullptr);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    char buffer[32];
    std::strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M", &tm);
    return buffer;
}

} // namespace

bool recordPlayerChange(Character& c, const Character& before, std::string* summary) {
    const json was = json::parse(characterToJson(before));
    const json now = json::parse(characterToJson(c));
    std::vector<std::string> keys;
    const std::string text = describeChanges(was, now, keys);
    if (keys.empty()) return false;
    json old = json::object();
    for (const auto& k : keys) old[k] = was.contains(k) ? was[k] : json();
    c.playerChanges.push_back({nowText(), text, old.dump()});
    if (c.playerChanges.size() > Character::kMaxPlayerChanges) c.playerChanges.erase(c.playerChanges.begin());
    if (summary) *summary = text;
    return true;
}

bool undoPlayerChange(Character& c, std::size_t index) {
    if (index >= c.playerChanges.size()) return false;
    const json old = json::parse(c.playerChanges[index].before, nullptr, false);
    if (!old.is_object()) return false;
    json now = json::parse(characterToJson(c));
    for (const auto& [key, value] : old.items()) {
        if (value.is_null())
            now.erase(key);
        else
            now[key] = value;
    }
    auto back = characterFromJson(now.dump());
    if (!back) return false;
    back->file = c.file;
    back->playerToken = c.playerToken;
    back->playerChanges = c.playerChanges;
    back->playerChanges.erase(back->playerChanges.begin() + static_cast<std::ptrdiff_t>(index));
    back->hp = std::min(back->hp, back->currentMaxHp()); // e.g. undoing a level up
    for (auto& k : back->classes) k.hitDiceUsed = std::min(k.hitDiceUsed, k.level);
    c = std::move(*back);
    return true;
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
        // A damage type applies resistances, immunities and vulnerabilities.
        const std::string type = text(j, "type", 20);
        std::string defense;
        const int rolled = n;
        n = damageAfterDefenses(c, n, type, &defense);
        const bool shaped = c.wildShape.has_value();
        damageCharacter(c, n); // temp HP, then a 2014 Wild Shape form's own HP
        r.summary =
            "took " + std::to_string(n) + (type.empty() ? "" : " " + toLower(type)) + " damage" +
            (defense.empty() ? "" : " (" + std::to_string(rolled) + ", " + defense + ")") + " (" +
            (c.wildShape && c.wildShape->ownHp
                 ? c.wildShape->name + " " + std::to_string(c.wildShape->hp) + "/" + std::to_string(c.wildShape->maxHp)
                 : std::to_string(c.hp) + "/" + std::to_string(c.currentMaxHp())) +
            " HP)" + (shaped && !c.wildShape ? ", dropping out of Wild Shape" : "");
        const std::string spell = c.concentration;
        if (!spell.empty() && checkConcentration(c))
            r.summary += "; lost concentration on " + spell;
        else if (!spell.empty() && n > 0)
            r.summary += "; CON save DC " + std::to_string(concentrationDc(n)) + " to keep concentrating on " + spell;
    } else if (op == "heal" && readNumber(j, "amount", n) && n >= 0) {
        healCharacter(c, std::min(n, 9999)); // a 2014 Wild Shape form heals instead
        r.summary =
            "healed " + std::to_string(n) + " (" +
            (c.wildShape && c.wildShape->ownHp
                 ? c.wildShape->name + " " + std::to_string(c.wildShape->hp) + "/" + std::to_string(c.wildShape->maxHp)
                 : std::to_string(c.hp) + "/" + std::to_string(c.currentMaxHp())) +
            " HP)";
    } else if (op == "maxHpChange" && readNumber(j, "value", n)) {
        setMaxHpChange(c, n);
        const int after = c.currentMaxHp();
        r.summary = c.maxHpChange == 0 ? "max HP back to " + std::to_string(after)
                                       : "max HP " + std::string(c.maxHpChange > 0 ? "+" : "") +
                                             std::to_string(c.maxHpChange) + " (" + std::to_string(after) + ")";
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
            const std::string spell = c.concentration;
            if (checkConcentration(c)) r.summary += " and lost concentration on " + spell;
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
    } else if (op == "infusion") {
        // Artificer infusions: learn one (up to the known limit), forget one, or put one in an item (up to the
        // infused-items limit; one infusion per item).
        const auto [known, active] = infusionLimits(c);
        if (j.contains("learn") && j["learn"].is_string()) {
            const std::string name = text(j, "learn", 100);
            if (name.empty() || static_cast<int>(c.infusions.size()) >= known ||
                std::any_of(c.infusions.begin(), c.infusions.end(), [&](const auto& x) { return x.name == name; }))
                return PlayerActionResult{};
            c.infusions.push_back({name, ""});
            r.summary = "learned the " + name + " infusion";
        } else if (j.contains("forget") && readNumber(j, "forget", n) && n >= 0 &&
                   static_cast<std::size_t>(n) < c.infusions.size()) {
            r.summary = "forgot the " + c.infusions[static_cast<std::size_t>(n)].name + " infusion";
            c.infusions.erase(c.infusions.begin() + n);
        } else if (validIndex(j, c.infusions.size(), i) && j.contains("item") && j["item"].is_string()) {
            const std::string item = text(j, "item", 200);
            auto& inf = c.infusions[i];
            if (!item.empty()) {
                const bool has =
                    std::any_of(c.items.begin(), c.items.end(), [&](const auto& it) { return it.name == item; });
                const bool taken = std::any_of(c.infusions.begin(), c.infusions.end(),
                                               [&](const auto& x) { return &x != &inf && x.item == item; });
                const auto infused = std::count_if(c.infusions.begin(), c.infusions.end(),
                                                   [](const auto& x) { return !x.item.empty(); });
                if (!has || taken || (inf.item.empty() && infused >= active)) return PlayerActionResult{};
            }
            inf.item = item;
            r.summary = item.empty() ? "ended the " + inf.name + " infusion" : "infused " + item + " with " + inf.name;
        } else {
            return PlayerActionResult{};
        }
    } else if (op == "masteries" && j.contains("list") && j["list"].is_array()) {
        // 2024 Weapon Mastery: the weapons picked, up to the classes' limit (D&D Beyond lets them change on a
        // long rest; the page doesn't enforce when).
        std::vector<std::string> list;
        for (const auto& v : j["list"]) {
            if (!v.is_string()) return PlayerActionResult{};
            std::string w = v.get<std::string>();
            const std::string property = weaponMasteryProperty(w);
            if (property.empty()) return PlayerActionResult{};
            w = attackWeapon(w); // the table's spelling
            if (std::find(list.begin(), list.end(), w) != list.end()) return PlayerActionResult{};
            list.push_back(w);
        }
        if (static_cast<int>(list.size()) > masteryLimit(c)) return PlayerActionResult{};
        c.masteries = list;
        std::string names;
        for (const auto& w : list) names += (names.empty() ? "" : ", ") + w;
        r.summary = list.empty() ? "cleared their weapon masteries" : "picked weapon masteries: " + names;
    } else if (op == "money" && validIndex(j, c.coins.size(), i) && readNumber(j, "amount", n)) {
        // Add or spend coins; spending breaks larger coins when needed.
        std::string note;
        if (n == 0 || !changeCoins(c.coins, i, std::clamp(n, -99999999, 99999999), &note)) return PlayerActionResult{};
        static const char* const names[5] = {"cp", "sp", "ep", "gp", "pp"};
        r.summary = (n > 0 ? "got " : "spent ") + std::to_string(std::abs(n)) + " " + names[i] +
                    (note.empty() ? "" : " (" + note + ")");
    } else if (op == "snapshot") {
        // The app saves it (the page can't write files); nothing on the sheet changes.
        r.snapshotLabel = trim(text(j, "label", 80));
        if (r.snapshotLabel.empty()) r.snapshotLabel = "Saved by the player";
        r.changed = false;
        r.summary = "saved a snapshot of their character (" + r.snapshotLabel + ")";
    } else if (op == "notes" && j.contains("text") && j["text"].is_string()) {
        c.notes = text(j, "text", 200000);
    } else if (op == "questNote") {
        r.questTitle = text(j, "quest", 200);
        r.questNote = text(j, "text", 2000);
        if (r.questTitle.empty() || r.questNote.find_first_not_of(" \n\t") == std::string::npos)
            return PlayerActionResult{};
        r.changed = false; // the quest log changes, not the character
        r.summary = "added a note to the quest " + r.questTitle;
    } else if (op == "journalAdd") {
        JournalEntry e{text(j, "date", 20), text(j, "title", 200), text(j, "text", 100000)};
        if ((e.title.empty() && e.text.empty()) || c.journal.size() >= 2000) return PlayerActionResult{};
        c.journal.push_back(std::move(e));
        r.summary = "wrote in their journal";
    } else if (op == "journalEdit" && validIndex(j, c.journal.size(), i)) {
        c.journal[i].title = text(j, "title", 200);
        c.journal[i].text = text(j, "text", 100000);
    } else if (op == "journalRemove" && validIndex(j, c.journal.size(), i)) {
        c.journal.erase(c.journal.begin() + static_cast<std::ptrdiff_t>(i));
    } else if (op == "item" && validIndex(j, c.items.size(), i)) {
        auto& item = c.items[i];
        if (readNumber(j, "quantity", n)) item.quantity = std::clamp(n, 0, 99999);
        if (j.contains("equipped") && j["equipped"].is_boolean()) item.equipped = j["equipped"].get<bool>();
        if (j.contains("attuned") && j["attuned"].is_boolean()) item.attuned = j["attuned"].get<bool>();
        if (j.contains("container") && j["container"].is_string()) { // move it into a container, or out
            const std::string box = text(j, "container", 120);
            if (!canPutInContainer(c, i, box)) return PlayerActionResult{};
            item.container = box;
            r.summary = box.empty() ? "took " + item.name + " out" : "put " + item.name + " in " + box;
        }
    } else if (op == "addCustom") {
        // Manage custom, like D&D Beyond: an action, attack, item or spell for this sheet only.
        const std::string kind = text(j, "kind", 10), name = trim(text(j, "name", 120));
        if (name.empty()) return PlayerActionResult{};
        if (kind == "action") {
            if (c.features.size() >= 500) return PlayerActionResult{};
            // The activation leads the text, D&D Beyond style ("1 bonus action. ..."), so the Actions tab sorts it.
            static const char* const prefix[] = {"", "1 action. ", "1 bonus action. ", "1 reaction. "};
            const int act = number(j, "activation", 0, 0, 3);
            c.features.push_back({name, "Custom", prefix[act] + text(j, "text", 5000)});
            if (const int uses = number(j, "uses", 0, 0, 99); uses > 0 && c.resources.size() < 100)
                c.resources.push_back({name, uses, 0, j.value("shortRest", false)});
            r.summary = "added a custom action: " + name;
        } else if (kind == "attack") {
            if (c.attacks.size() >= 200) return PlayerActionResult{};
            c.attacks.push_back(
                {name, text(j, "toHit", 20), text(j, "damage", 80), text(j, "range", 40), text(j, "notes", 500)});
            r.summary = "added a custom attack: " + name;
        } else if (kind == "item") {
            if (c.items.size() >= 1000) return PlayerActionResult{};
            CharacterItem item;
            item.name = name;
            item.quantity = number(j, "quantity", 1, 0, 99999);
            item.weight = j.contains("weight") && j["weight"].is_number()
                              ? std::clamp(j["weight"].get<double>(), 0.0, 10000.0)
                              : 0;
            item.description = text(j, "text", 5000);
            c.items.push_back(item);
            r.summary = "added a custom item: " + name;
        } else if (kind == "spell") {
            if (c.spells.size() >= 1000) return PlayerActionResult{};
            CharacterSpell spell;
            spell.name = name;
            spell.level = number(j, "level", 0, 0, 9);
            spell.prepared = spell.level > 0;
            spell.source = "Custom";
            spell.notes = text(j, "text", 5000);
            c.spells.push_back(spell);
            r.summary = "added a custom spell: " + name;
        } else {
            return PlayerActionResult{};
        }
    } else if (op == "removeCustom") {
        // A custom action (and its uses) or any attack.
        const std::string kind = text(j, "kind", 10);
        if (kind == "action" && validIndex(j, c.features.size(), i) && c.features[i].source == "Custom") {
            const std::string name = c.features[i].name;
            r.summary = "removed the custom action " + name;
            c.features.erase(c.features.begin() + static_cast<std::ptrdiff_t>(i));
            c.resources.erase(std::remove_if(c.resources.begin(), c.resources.end(),
                                             [&](const CharacterResource& x) { return x.name == name; }),
                              c.resources.end());
        } else if (kind == "attack" && validIndex(j, c.attacks.size(), i)) {
            r.summary = "removed the attack " + c.attacks[i].name;
            c.attacks.erase(c.attacks.begin() + static_cast<std::ptrdiff_t>(i));
        } else {
            return PlayerActionResult{};
        }
    } else if (op == "addItem") {
        CharacterItem item;
        item.name = text(j, "name", 120);
        if (item.name.empty() || c.items.size() >= 1000) return PlayerActionResult{};
        c.items.push_back(item);
        r.summary = "added " + item.name + " to their inventory";
    } else if (op == "removeItem" && validIndex(j, c.items.size(), i)) {
        r.summary = "removed " + c.items[i].name + " from their inventory";
        for (auto& inf : c.infusions) // its infusion ends
            if (inf.item == c.items[i].name) inf.item.clear();
        const std::string removed = c.items[i].name;
        c.items.erase(c.items.begin() + static_cast<std::ptrdiff_t>(i));
        renameContainer(c, removed, ""); // what was in it is carried
    } else if (op == "prepare" && j.contains("prepared") && j["prepared"].is_boolean()) {
        // Manage spells: prepare or unprepare a spell by name; preparing one that isn't on the sheet
        // adds it (from the class's list).
        const std::string name = text(j, "name", 120);
        const bool prepared = j["prepared"].get<bool>();
        if (name.empty()) return PlayerActionResult{};
        int edition = 0; // a spell of the other rules (a 2014 "Legacy" spell on a 2024 sheet, or back)
        readNumber(j, "edition", edition);
        if (edition != 2014 && edition != 2024) edition = 0;
        auto it = std::find_if(c.spells.begin(), c.spells.end(), [&](const CharacterSpell& s) {
            return equalsIgnoreCase(s.name, name) && (edition == 0 || spellEdition(c, s) == edition);
        });
        if (it == c.spells.end()) {
            // "spellbook": a Wizard copies a spell into the book without preparing it.
            const bool spellbook = j.contains("spellbook") && j["spellbook"].is_boolean() && j["spellbook"].get<bool>();
            if ((!prepared && !spellbook) || c.spells.size() >= 1000) return PlayerActionResult{};
            CharacterSpell spell;
            spell.name = name;
            readNumber(j, "level", spell.level);
            spell.level = std::clamp(spell.level, 0, 9);
            spell.source = text(j, "source", 60);
            spell.edition = edition == c.edition ? 0 : edition;
            spell.prepared = prepared && spell.level > 0;
            c.spells.push_back(spell);
            r.summary = (spellbook && !prepared ? "copied into their spellbook " : "added the spell ") + name;
        } else {
            it->prepared = prepared;
            r.summary = (prepared ? "prepared " : "unprepared ") + it->name;
        }
    } else if (op == "removeSpell") {
        const std::string name = text(j, "name", 120);
        int edition = 0;
        readNumber(j, "edition", edition);
        const auto it = std::find_if(c.spells.begin(), c.spells.end(), [&](const CharacterSpell& s) {
            return equalsIgnoreCase(s.name, name) && (edition == 0 || spellEdition(c, s) == edition);
        });
        if (it == c.spells.end()) return PlayerActionResult{};
        r.summary = "removed the spell " + it->name;
        c.spells.erase(it);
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
            longRest(c, text(j, "hitDice", 8) == "all");
        else
            return PlayerActionResult{};
        r.summary = "took a " + kind + " rest";
    } else if (op == "edit" && j.contains("character") && j["character"].is_object()) {
        const Character before = c;
        applySheetEdit(c, j["character"]);
        std::string summary;
        if (!recordPlayerChange(c, before, &summary)) return unchanged();
        r.summary = "changed their sheet: " + summary;
    } else if (op == "buildDraft" && c.buildState == "building" && j.contains("draft") && j["draft"].is_object()) {
        std::string draft = j["draft"].dump();
        if (draft.size() > 200000) return PlayerActionResult{};
        c.buildDraft = std::move(draft); // no toast: it's saved as they go
    } else if (op == "buildSubmit" && c.buildState == "building" && j.contains("character") &&
               j["character"].is_object()) {
        applySheetEdit(c, j["character"]);
        const std::string name = trim(text(j["character"], "name", 80)); // the builder names it
        if (!name.empty()) c.name = name;
        // Its starting equipment and coins (the sheet edit leaves the inventory alone).
        const json& b = j["character"];
        if (b.contains("items") && b["items"].is_array()) {
            c.items.clear();
            for (const auto& it : b["items"]) {
                if (!it.is_object() || c.items.size() >= 300) continue;
                CharacterItem item;
                item.name = text(it, "name", 120);
                item.quantity = number(it, "quantity", 1, 0, 9999);
                item.weight = it.contains("weight") && it["weight"].is_number()
                                  ? std::clamp(it["weight"].get<double>(), 0.0, 10000.0)
                                  : 0;
                item.equipped = it.value("equipped", false);
                item.notes = text(it, "notes", 1000);
                if (!item.name.empty()) c.items.push_back(item);
            }
        }
        if (b.contains("coins") && b["coins"].is_array() && b["coins"].size() == 5)
            for (std::size_t k = 0; k < 5; ++k)
                c.coins[k] = b["coins"][k].is_number_integer() ? std::clamp(b["coins"][k].get<int>(), 0, 99999999) : 0;
        // The builder's optional details: personality, appearance and backstory as the player's
        // notes, and a portrait link (downloaded once like a D&D Beyond portrait).
        if (const std::string notes = text(b, "notes", 20000); !notes.empty()) c.notes = notes;
        if (const std::string link = text(b, "portrait", 500);
            link.rfind("https://", 0) == 0 || link.rfind("http://", 0) == 0)
            c.portrait = link;
        c.hp = c.maxHp; // a new character starts at full health
        c.buildState = "pending";
        c.buildNote.clear();
        r.summary = "finished building their character: it waits for your approval on the Characters page";
    } else if (op == "roll") {
        r.changed = false;
        r.rollFormula = text(j, "formula", 100);
        r.rollLabel = text(j, "label", 80);
        r.rollInTaleSpire = j.value("taleSpire", false);
        r.rollWithoutEffects = j.value("companion", false);
        r.rollHeals = j.value("heal", false);
        if (r.rollHeals) r.rollWithoutEffects = true; // hit dice: no roll bonuses
        if (r.rollFormula.empty()) return PlayerActionResult{};
        if (readNumber(j, "target", n) && n > 0) {
            r.rollTarget = n;
            r.rollDamage = j.value("damage", false);
            r.rollDamageType = text(j, "damageType", 20);
        }
    } else if (op == "cast" && validIndex(j, c.spells.size(), i) && readNumber(j, "level", n)) {
        const auto& spell = c.spells[i];
        r.castSpell = spell.name;
        r.castLevel = spell.level == 0 ? 0 : n;
        // "free": cast without a slot (from a feat or species, like Fey Touched's Misty Step), spending
        // one of its own uses or one from its linked resource when it has them.
        const bool free = j.value("free", false) && n == spell.level;
        const bool limited = spellUsesLeft(c, spell) >= 0;
        if (spell.level > 0 && free && !castWithoutSlot(c, i)) return PlayerActionResult{};
        if (spell.level > 0 && !free && (n < spell.level || n > 9 || !spendSpellSlot(c, n)))
            return PlayerActionResult{};
        r.changed = spell.level > 0 && (!free || limited);
        if (j.contains("concentration") && j["concentration"] == true) { // casting another one ends the first
            endConcentration(c);
            c.concentration = spell.name;
            r.changed = true;
        }
    } else if (op == "spellUses" && validIndex(j, c.spells.size(), i) && readNumber(j, "used", n)) {
        auto& spell = c.spells[i]; // a pip clicked: set how many of its own uses are spent
        if (spell.uses <= 0) return PlayerActionResult{};
        spell.used = std::clamp(n, 0, spell.uses);
    } else if (op == "ammo" && validIndex(j, c.items.size(), i) && readNumber(j, "delta", n)) {
        auto& item = c.items[i]; // -1: one used by an attack roll; +1: undo that
        if (n < 0 && item.quantity > 0) {
            --item.quantity;
            ++item.spent;
        } else if (n > 0 && item.spent > 0) {
            ++item.quantity;
            --item.spent;
        } else {
            return unchanged();
        }
    } else if (op == "recoverAmmo" && validIndex(j, c.items.size(), i)) {
        auto& item = c.items[i];
        const int back = item.spent / 2;
        item.spent = 0;
        item.quantity += back;
        r.summary = "recovered " + std::to_string(back) + " " + item.name;
    } else if (op == "recoverSlots" && j.contains("levels") && j["levels"].is_array()) {
        std::vector<int> levels;
        for (const auto& v : j["levels"])
            if (v.is_number_integer() && levels.size() < 20) levels.push_back(v.get<int>());
        const std::string feature = slotRecovery(c).feature;
        if (!recoverSlots(c, levels)) return PlayerActionResult{};
        r.summary =
            "used " + feature + " (" + std::to_string(levels.size()) + (levels.size() == 1 ? " slot)" : " slots)");
    } else if (op == "details" && j.contains("field") && j["field"].is_string() && j.contains("value") &&
               j["value"].is_string()) {
        // The Background tab: one field ("eyes", "traits"...).
        const std::string key = j["field"].get<std::string>();
        const auto& list = CharacterDetails::fields();
        const auto it = std::find_if(list.begin(), list.end(), [&](const auto& f) { return key == f.first; });
        if (it == list.end()) return PlayerActionResult{};
        const std::string value = text(j, "value", 20000);
        if (c.details.*(it->second) == value) return unchanged();
        c.details.*(it->second) = value;
    } else if (op == "diceColor" && j.contains("color") && j["color"].is_string()) {
        // The player's 3D dice color: "#rrggbb", or "" for the default.
        const std::string color = j["color"].get<std::string>();
        if (!color.empty() && !std::regex_match(color, std::regex("#[0-9a-fA-F]{6}"))) return PlayerActionResult{};
        if (c.diceColor == color) return unchanged();
        c.diceColor = color;
    } else if (op == "trackAmmo" && j.contains("on") && j["on"].is_boolean()) {
        if (c.trackAmmo == j["on"].get<bool>()) return unchanged();
        c.trackAmmo = j["on"].get<bool>();
    } else if (op == "exhaustion" && readNumber(j, "level", n)) {
        n = std::clamp(n, 0, 6);
        if (n == c.exhaustion) return unchanged();
        c.exhaustion = n;
        r.summary = n == 0 ? "is no longer exhausted" : "has exhaustion " + std::to_string(n);
    } else if (op == "concentrate") { // "" ends it
        const std::string name = text(j, "name", 120);
        if (name == c.concentration) return unchanged();
        r.summary = name.empty() ? "stopped concentrating on " + c.concentration : "is concentrating on " + name;
        endConcentration(c);
        c.concentration = name;
    } else if (op == "addEffect" && j.contains("effect") && j["effect"].is_object()) {
        const auto list = effectsFromJson(json::array({j["effect"]}));
        if (list.empty() || c.effects.size() >= 50) return PlayerActionResult{};
        c.effects.push_back(list[0]);
        r.summary = "is under the effect " + list[0].name;
    } else if (op == "removeEffect" && validIndex(j, c.effects.size(), i)) {
        r.summary = "ended the effect " + c.effects[i].name;
        c.effects.erase(c.effects.begin() + static_cast<std::ptrdiff_t>(i));
    } else if (op == "initiative" && readNumber(j, "value", n) && n >= -10 && n <= 50) {
        r.changed = false;
        r.initiative = n;
        r.summary = "rolled " + std::to_string(n) + " for initiative";
    } else if (op == "companionHp" && validIndex(j, c.companions.size(), i) && readNumber(j, "hp", n)) {
        auto& m = c.companions[i];
        m.hp = std::clamp(n, 0, m.maxHp);
        if (readNumber(j, "tempHp", n)) m.tempHp = std::clamp(n, 0, 999);
        r.summary = "set " + m.name + "'s HP to " + std::to_string(m.hp) + "/" + std::to_string(m.maxHp);
    } else if (op == "companionCondition" && validIndex(j, c.companions.size(), i) && j.contains("name") &&
               j["name"].is_string()) {
        auto& m = c.companions[i];
        const std::string name = text(j, "name", 40);
        const auto at = std::find(m.conditions.begin(), m.conditions.end(), name);
        if (j.value("add", true)) {
            if (at == m.conditions.end() && m.conditions.size() < 20) m.conditions.push_back(name);
        } else if (at != m.conditions.end()) {
            m.conditions.erase(at);
        }
    } else if (op == "wildShape") {
        if (j.value("end", false)) {
            if (!c.wildShape) return PlayerActionResult{};
            r.summary = "left the " + c.wildShape->name + " form";
            endWildShape(c);
        } else {
            auto form = wildShapeFromJson(j.value("form", json()));
            if (!form || !startWildShape(c, *form)) return PlayerActionResult{};
            r.summary = "turned into a " + c.wildShape->name;
        }
    } else if (op == "passTime" && readNumber(j, "rounds", n) && n >= 1 && n <= 14400) {
        const auto ended = passTime(c, n);
        r.summary = "let " + std::to_string(n / 10) + " minutes pass" +
                    (ended.empty() ? "" : " (" + joinNames(ended) + " ended)");
    } else if (op == "itemEffect" && validIndex(j, c.items.size(), i)) {
        // An item's always-on effect (from its data or written by hand); null removes it.
        auto& item = c.items[i];
        if (j.contains("effect") && j["effect"].is_null()) {
            item.effect.reset();
        } else {
            auto e = effectsFromJson(json::array({j.value("effect", json())}));
            if (e.empty()) return PlayerActionResult{};
            item.effect = e[0];
        }
        if (j.contains("needsAttunement") && j["needsAttunement"].is_boolean())
            item.needsAttunement = j["needsAttunement"].get<bool>();
        r.summary = (item.effect ? "set the effect of " : "removed the effect of ") + item.name;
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
    } else if (file == "sw.js") {
        r.status = 200;
        r.contentType = "text/javascript; charset=utf-8";
        r.body = kServiceWorker;
    } else if (file == "live.json") {
        r = jsonResponse(liveJson(site, token));
    } else if (file == "portraits.json") {
        r = jsonResponse(site.portraitsJson ? *site.portraitsJson : std::string("{}"));
    } else if (file == "spells.json" && !token.empty()) {
        r = jsonResponse(site.spellsJson ? *site.spellsJson : std::string("{}"));
    } else if (file == "builder.json" && !token.empty()) {
        r = jsonResponse(site.builderJson ? *site.builderJson : std::string("{}"));
    } else if (file == "levelup.json" && !token.empty()) {
        r = jsonResponse(site.levelUpJson ? *site.levelUpJson : std::string("{\"classes\":[],\"spells\":{}}"));
    } else if (file == "state.json" && token.empty()) {
        r = jsonResponse(site.viewJson);
        r.allowAnyOrigin = true;
    } else if (file == "handout" && !site.handoutPath.empty()) {
        if (auto data = readFile(site.handoutPath)) {
            r.status = 200;
            r.contentType = imageContentType(site.handoutPath);
            r.body = std::move(*data);
        }
    } else if (file.rfind("handout-", 0) == 0) {
        const auto image = site.handoutImages.find(file.substr(8));
        if (image != site.handoutImages.end())
            if (auto data = readFile(image->second)) {
                r.status = 200;
                r.contentType = imageContentType(image->second);
                r.body = std::move(*data);
            }
    }
    return r;
}

// ---- Snapshots --------------------------------------------------------------------------------

namespace fs = std::filesystem;

std::string snapshotFolder(const Character& c) {
    if (c.file.empty()) return "";
    const fs::path characters = fs::u8path(c.file).parent_path();
    return (characters.parent_path() / "Snapshots" / fs::u8path(safeNoteName(c.name))).u8string();
}

bool saveSnapshot(const Character& c, const std::string& label, const std::string& time, std::string* error) {
    const std::string folder = snapshotFolder(c);
    if (folder.empty()) {
        if (error) *error = "save the character first";
        return false;
    }
    const std::string when = time.empty() ? nowText() : time;
    std::string stamp = when; // "2026-12-05 21:40" -> "2026-12-05 2140" (no ':' in file names)
    stamp.erase(std::remove(stamp.begin(), stamp.end(), ':'), stamp.end());
    std::string name = safeNoteName(stamp + " " + (label.empty() ? std::string("Snapshot") : label));
    std::error_code ec;
    fs::create_directories(fs::u8path(folder), ec);
    fs::path target = fs::u8path(folder) / fs::u8path(name + ".json");
    for (int n = 2; fs::exists(target, ec) && n < 100; ++n)
        target = fs::u8path(folder) / fs::u8path(name + " (" + std::to_string(n) + ").json");
    json j = json::parse(characterToJson(c));
    j["snapshot"] = {{"time", when}, {"label", label}};
    j.erase("playerChanges");
    return writeFileAtomic(target.u8string(), j.dump(1), error);
}

std::optional<Character> loadSnapshot(const std::string& file) {
    const auto text = readFile(file);
    if (!text) return std::nullopt;
    return characterFromJson(*text);
}

std::vector<CharacterSnapshot> listSnapshots(const Character& c) {
    std::vector<CharacterSnapshot> out;
    const std::string folder = snapshotFolder(c);
    if (folder.empty()) return out;
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(fs::u8path(folder), ec)) {
        if (!entry.is_regular_file(ec) || entry.path().extension() != ".json") continue;
        const auto text = readFile(entry.path().u8string());
        if (!text) continue;
        const json j = json::parse(*text, nullptr, false);
        const auto snap = characterFromJson(*text);
        if (!j.is_object() || !snap) continue;
        CharacterSnapshot s;
        s.file = entry.path().u8string();
        if (j.contains("snapshot") && j["snapshot"].is_object()) {
            s.time = j["snapshot"].value("time", "");
            s.label = j["snapshot"].value("label", "");
        }
        if (s.time.empty()) s.time = entry.path().stem().u8string();
        s.changes = compareCharacters(*snap, c);
        out.push_back(std::move(s));
    }
    std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.time > b.time; });
    return out;
}

std::string compareCharacters(const Character& before, const Character& after) {
    json a = json::parse(characterToJson(before)), b = json::parse(characterToJson(after));
    for (const char* key : {"playerChanges", "snapshot", "portrait", "playerToken", "buildDraft"}) {
        a.erase(key);
        b.erase(key);
    }
    std::vector<std::string> keys;
    return describeChanges(a, b, keys);
}

Character restoredFromSnapshot(const Character& current, const Character& snapshot) {
    Character c = snapshot;
    c.name = current.name;
    c.file = current.file;
    c.playerToken = current.playerToken;
    c.pcNote = current.pcNote;
    c.dmNotes = current.dmNotes;
    c.playerChanges = current.playerChanges;
    c.snapshots = current.snapshots;
    return c;
}

} // namespace dnd
