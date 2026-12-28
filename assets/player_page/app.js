// Player page: shared state and helpers, sending actions and rolls, live updates (polling, offline copy) and render.
// The page's scripts are joined in this order by cmake/embed_player_page.cmake: app.js, sheet.js, spells.js,
// inventory.js, handouts.js, table.js, builder.js, manage.js. Only code the page runs as it loads must see state declared
// before it; everything else runs later.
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
// Content fitting: text cut with "..." (class "fit") gets its full text as a tooltip.
function fitTitles() {
  for (const el of document.querySelectorAll('.fit'))
    if (el.scrollWidth > el.clientWidth + 1) { if (!el.title) el.title = el.innerText.trim(); }
    else if (el.title === el.innerText.trim()) el.removeAttribute('title');
}
new MutationObserver(() => requestAnimationFrame(fitTitles)).observe(document.body, {childList:true, subtree:true});
window.addEventListener('resize', () => requestAnimationFrame(fitTitles));

// Changes made while the DM's app can't be reached wait on this device and go out in order once it's back (#457).
// Rolls (and the other live actions) need the app there, so they stay off.
const LIVE_OPS = new Set(['roll', 'initiative', 'hitDice', 'moveToken', 'door', 'whisper', 'lookUpload', 'buildDraft', 'buildSubmit']);
const QUEUE_KEY = 'queue:' + location.pathname;
let queued = [];
try { queued = JSON.parse(localStorage.getItem(QUEUE_KEY) || '[]') || []; } catch (e) {}
function saveQueue() { try { localStorage.setItem(QUEUE_KEY, JSON.stringify(queued)); } catch (e) {} }
function queueAction(action) {
  if (LIVE_OPS.has(action.op)) { showError('You\'re offline: rolls are off until the connection is back.'); return; }
  if (queued.length >= 100) { showError('You\'re offline and 100 changes are waiting: the rest wait until the connection is back.'); return; }
  queued.push(action);
  saveQueue();
  render();
  showError('Saved on this device: sent when the connection is back.');
}
let flushing = false;
async function flushQueue() {
  if (flushing || !queued.length || !own) return;
  flushing = true;
  let sent = 0;
  while (queued.length) {
    let reply;
    try {
      const r = await fetch('action', {method:'POST', headers:{'Content-Type':'application/json'}, body:JSON.stringify(queued[0])});
      if (r.status === 429) break; // too many at once (#462): the rest go on the next look
      reply = await r.json();
    } catch (e) { break; } // still away: try again on the next look
    queued.shift();
    saveQueue();
    sent++;
    if (reply && reply.error) showError(reply.error, true);
  }
  flushing = false;
  if (sent) { showError('Sent ' + sent + ' change' + (sent === 1 ? '' : 's') + ' made while offline.', true); setTimeout(load, 250); }
  render();
}
async function send(action) {
  if (!own) return;
  if (offlineNow) { queueAction(action); return; }
  offerFor(action);
  try {
    const r = await fetch('action', {method:'POST', headers:{'Content-Type':'application/json'}, body:JSON.stringify(action)});
    const reply = await r.json();
    if (reply.error) showError(reply.error);
    if (reply.dice && inSymbiote) window.parent.postMessage({type:'dnd-toolbox-roll', name:reply.name, dice:reply.dice, note:reply.note}, '*');
    else if (reply.talespire) window.location.href = reply.talespire;
  } catch (e) {
    // The request didn't get there (a network error, not a refusal): keep it for later.
    if (e instanceof TypeError) { setOffline(true); queueAction(action); return; }
  }
  setTimeout(load, 250);
}
let errorTimer = 0;
// The Dice panel's line when it's on screen, else (or `over`: it comes with a live update, whose re-render would
// wipe the line) a notice over the page (#380).
function showError(text, over) {
  const line = document.getElementById('error'), box = line && line.getBoundingClientRect();
  const onScreen = box && box.width > 0 && box.right > 0 && box.left < innerWidth;
  const el = onScreen && !over ? line : document.getElementById('notice');
  if (!el) return;
  el.textContent = text;
  clearTimeout(errorTimer);
  errorTimer = setTimeout(() => { for (const id of ['error', 'notice']) { const e = document.getElementById(id); if (e) e.textContent = ''; } }, 6000);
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
// The sheet's attacks with the ones the app works out (Unarmed Strike, Deflect Missiles' throw back) after them (#490).
function allAttacks(c) { return c.attacks.concat(c.derivedAttacks || []); }
function targets() { return view && view.combat ? (view.entries || []).filter(e => !e.player && !e.lair && !e.down) : []; }
function targetFor(label) {
  if (!target || !own || taleSpire || !targets().some(e => e.id === target)) return {};
  const l = (label || '').toLowerCase().replace(/ \((dis)?advantage\)$/, '');
  if (/ attack$/.test(l)) return {target};
  const m = / damage( \(critical\))?$/.exec(l);
  if (!m) return {};
  const ch = sheet && sheet.character;
  const a = (ch ? allAttacks(ch).concat(ch.wildShape ? ch.wildShape.attacks : []) : []).find(x => l === x.name.toLowerCase() + m[0]);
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
  // A note naming no ability is for every save, except one about concentration: a Constitution save (#498).
  return (c.saveNotes || []).filter(n => { const l = n.toLowerCase(), any = [0,1,2,3,4,5].some(k => names(l, k));
    return !any && l.includes('concentrat') ? i === 2 : !any || names(l, i); });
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
  // D&D Beyond's Other modifier and Override score (#379); a beast's physical scores ignore them.
  const other = c.abilityOther || [], over = c.abilityOverride || [], beast = i => c.wildShape && i < 3;
  return base.map((s, i) => !beast(i) && over[i] > 0 ? Math.min(30, over[i]) : Math.max(1, Math.min(30, Math.max(s + (beast(i) ? 0 : other[i] || 0) + bonus[i], set[i]))));
}
// Print / PDF: the sheet laid out for paper in a hidden frame, then the browser's print dialog (Save as PDF).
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
       '<tr><th>Name</th><th>Hit / DC</th><th>Damage</th><th>Range</th></tr>' + allAttacks(c).map(a => '<tr><td><b>' + e(a.name) + '</b>' + (a.notes || attackMastery(c, a) ? '<div class="mu">' + e([a.notes, attackMastery(c, a) ? 'Mastery: ' + attackMastery(c, a) : ''].filter(Boolean).join('; ')) + '</div>' : '') + '</td><td>' + e(a.toHit) + '</td><td>' + e(a.damage) + '</td><td>' + e(a.range) + '</td></tr>').join('') + '</table>';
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
    // Half proficiency without proficiency: Jack of All Trades (rounded down) or one skill's (1 down, 2 up).
    const hs = l ? 0 : Math.max(c.jackOfAllTrades ? 1 : 0, (c.halfSkills || {})[name] || 0);
    return {name, level:l, half:hs,
      bonus:modifiers[a] + (l >= 2 ? prof * 2 : l === 1 ? prof : hs === 2 ? Math.ceil(prof / 2) : hs === 1 ? Math.floor(prof / 2) : 0)};
  });
  const ability = KEYS.indexOf(c.spellcastingAbility);
  const spellAttack = prof + (ability >= 0 ? modifiers[ability] : 0);
  // Feats that change numbers (core featInitiativeBonus / featPassiveBonus, #372): Alert, Observant (2014).
  const alert = hasFeat(c, 'Alert') ? (c.edition === 2024 ? prof : 5) : 0, observant = c.edition !== 2024 && hasFeat(c, 'Observant') ? 5 : 0;
  return {level, proficiency:prof, modifiers, skills, spellAttack, spellDc:8 + spellAttack,
    classLine:c.classes.map(k => k.name + (k.subclass ? ' (' + k.subclass + ')' : '') + ' ' + k.level).join(' / '),
    saves:modifiers.map((m, i) => m + (c.saveProficient[i] ? prof : 0)),
    initiative:c.initiativeOverride != null ? c.initiativeOverride : modifiers[1] + half + alert,
    passivePerception:c.passivePerceptionOverride != null ? c.passivePerceptionOverride : 10 + skills[11].bonus + observant,
    passiveInvestigation:10 + skills[8].bonus + observant};
}
// The character has a feature named `feat` (core hasFeat).
function hasFeat(c, feat) { return (c.features || []).some(f => (f.name || '').trim().toLowerCase() === feat.toLowerCase()); }
// Feats whose numbers are stored on the sheet (#372), applied when a feat is taken, dropped or a level changes on
// the page: Tough (+2 max HP per level) and Mobile / Speedy (+10 ft speed). `old` is the sheet before (null for a
// new character). D&D Beyond imports already have them in their numbers; only changes made here move them.
function featNumbers(old, ch) {
  const levels = x => (x.classes || []).reduce((n, k) => n + (k.level || 0), 0);
  const tough = x => x && hasFeat(x, 'Tough') ? 2 * levels(x) : 0;
  const fast = x => x && (hasFeat(x, 'Mobile') || hasFeat(x, 'Speedy')) ? 10 : 0;
  ch.maxHp = Math.max(1, (ch.maxHp || 0) + tough(ch) - tough(old));
  ch.speed = Math.max(0, (ch.speed || 0) + fast(ch) - fast(old));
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
  if (online !== appOnline) { appOnline = online; renderFeed(); if (shown === '#whispers') render(); }
  if (p.v === liveVersion) return;
  liveVersion = p.v;
  party = p.party; view = p.view; pending = true;
  showRefused(party.length && party[0].own ? party[0].sheet.refused : null);
  if (shown === null && personal && party.length && party[0].own) shown = party[0].sheet.character.name;
  if (lvl && lvl.hpMode === 'rolling') levelUpRollArrived();
  const sig = party.map(m => m.sheet.character.name + (m.sheet.character.portrait ? '*' : '')).join('|');
  if (sig !== portraitSig) { portraitSig = sig; fetchPortraits(); }
  const f = JSON.stringify(p.feed);
  if (f !== lastFeed) { lastFeed = f; feed = p.feed; renderFeed(); }
  checkShowNow();
}
// Actions the DM's app refused (#380): each shown once, remembered across reloads.
let refusedSeen = 0;
try { refusedSeen = +localStorage.getItem('refusedSeen:' + location.pathname) || 0; } catch (e) {}
function showRefused(list) {
  const fresh = (list || []).filter(r => r.id > refusedSeen);
  if (!fresh.length) return;
  refusedSeen = Math.max(...fresh.map(r => r.id));
  try { localStorage.setItem('refusedSeen:' + location.pathname, String(refusedSeen)); } catch (e) {}
  showError('Your DM\'s app couldn\'t apply that: ' + fresh.map(r => r.reason).join('; ') + '.', true);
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
let offlineAt = '', offlineNow = false; // offlineNow: the last look failed, so the page is read-only (#334)
function setOffline(off) {
  if (off === offlineNow) return;
  offlineNow = off;
  document.body.classList.toggle('offline', off);
  render();
}
// The banner on every view while offline.
let lastSeen = ''; // the time of the last update from the app (#457)
// The player Symbiote this page goes with (#458): one older than this (or from before it said its version) is told
// to update. Matches assets/talespire-player-symbiote/manifest.json (tests/talespire/symbiote_test.mjs).
const PLAYER_SYMBIOTE_VERSION = '1.2';
function symbioteOutdated() {
  if (!inSymbiote) return false;
  const m = /[?&]sv=([0-9.]+)/.exec(location.search);
  const a = (m ? m[1] : '0').split('.').map(Number), b = PLAYER_SYMBIOTE_VERSION.split('.').map(Number);
  for (let i = 0; i < Math.max(a.length, b.length); i++) if ((a[i] || 0) !== (b[i] || 0)) return (a[i] || 0) < (b[i] || 0);
  return false;
}
let symbioteNoticeClosed = false;
function symbioteNotice() {
  return symbioteOutdated() && !symbioteNoticeClosed ? '<div class="card install-help"><b>A newer TaleSpire Symbiote is out</b>' +
    '<p class="small">Some things on this page may not work in this one. Ask your DM for the new DnD Toolbox Player ' +
    'Symbiote (the DnD-Toolbox-Player-Symbiote zip on the app\'s latest release) and put it in TaleSpire\'s Symbiotes ' +
    'folder in place of this one.</p><button onclick="symbioteNoticeClosed = true; render()">Close</button></div>' : '';
}
function offlineBanner() {
  return symbioteNotice() + connectionBanner();
}
function connectionBanner() {
  const waiting = queued.length ? ' <b>' + queued.length + ' change' + (queued.length === 1 ? '' : 's') +
    ' waiting to send.</b>' : '';
  if (!offlineNow) return queued.length ? '<div class="card offline-banner">Sending changes made while offline...</div>' : '';
  return '<div class="card offline-banner">Can\'t reach the DM\'s app. Retrying...' +
    (lastSeen ? ' Last update ' + esc(lastSeen) + '.' : offlineAt ? ' Your sheet as of ' + esc(offlineAt) + '.' : '') +
    ' Changes are kept on this device and sent when it\'s back; rolls are off.' + waiting + '</div>';
}
// Installing the page as an app (#334): the browser's prompt where it has one (Chrome, Edge, Android),
// the Share steps on iPhone and iPad; nothing once it runs as the app or inside TaleSpire.
let installPrompt = null, installHelp = false;
const standalone = () => (window.matchMedia && matchMedia('(display-mode: standalone)').matches) || navigator.standalone === true;
const appleDevice = () => /iPhone|iPad|iPod/.test(navigator.userAgent) || (navigator.platform === 'MacIntel' && navigator.maxTouchPoints > 1);
window.addEventListener('beforeinstallprompt', e => { e.preventDefault(); installPrompt = e; render(); });
window.addEventListener('appinstalled', () => { installPrompt = null; installHelp = false; render(); });
// The guide for players, on the help site (#228).
function guideLink() {
  return '<a class="guide" href="https://mrptowers.github.io/dnd-app/player-guide.html" target="_blank" rel="noopener" title="How this page works" aria-label="How this page works">?</a>';
}
function installButton() {
  if (inSymbiote || standalone() || !(installPrompt || appleDevice())) return '';
  return '<button class="install' + (installHelp ? ' on' : '') + '" title="Put this page on your home screen as an app" onclick="installApp()">Install app</button>';
}
async function installApp() {
  if (!installPrompt) { installHelp = !installHelp; render(); return; }
  const e = installPrompt;
  installPrompt = null;
  e.prompt();
  try { await e.userChoice; } catch (err) {}
  render();
}
function installSteps() {
  return installHelp && !installPrompt ? '<div class="card install-help"><b>Install on iPhone or iPad</b><p class="small">In Safari, tap ' +
    '<b>Share</b> (the square with an arrow), then <b>Add to Home Screen</b>. The page then opens full screen from its icon.</p>' +
    '<button onclick="installHelp = false; render()">Close</button></div>' : '';
}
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
    lastSeen = new Date().toLocaleTimeString([], {hour:'numeric', minute:'2-digit'});
    setOffline(false);
    take(p);
    saveOffline(p);
    flushQueue();
    wait = lastWait = p.wait;
  } catch (e) {
    inFlight = false;
    if (!party.length) loadOffline(); // nothing yet: your sheet as last seen on this device
    setOffline(true);
    document.getElementById('rolls').innerHTML = offlineAt
      ? '<span class="small" style="color:var(--warn)">Offline: your sheet as of ' + esc(offlineAt) + '. Retrying...</span>'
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
function render() {
  applyTheme(); // the shown character's look (#425)
  showReportFoot();
  if (shown === '#campaign') {
    if (!(view && view.campaign && view.campaign.name)) { shown = ''; return render(); }
    sheet = null; own = false; document.title = view.campaign.name;
    document.getElementById('app').innerHTML = topTabs() + offlineBanner() + installSteps() + turnBanner() + '<div class="card">' + campaignPage() + '</div>';
    renderFeed(); renderDice();
    return;
  }
  if (shown === '#collections') {
    if (!myCollections().length) { shown = ''; return render(); }
    sheet = null; own = false; document.title = 'Collections';
    document.getElementById('app').innerHTML = topTabs() + offlineBanner() + installSteps() + turnBanner() + '<div class="card">' + collectionsPage() + '</div>';
    renderFeed(); renderDice();
    return;
  }
  if (shown === '#whispers') {
    if (!myWhispers()) { shown = ''; return render(); }
    sheet = null; own = false; document.title = 'Whispers';
    const el = document.getElementById('whisperText'), draft = el ? el.value : '', focused = document.activeElement === el;
    document.getElementById('app').innerHTML = topTabs() + offlineBanner() + installSteps() + turnBanner() + '<div class="card">' + whispersPage() + '</div>';
    const box = document.getElementById('whisperText'), list = document.getElementById('whisperList');
    if (box) { box.value = draft; if (focused) { box.focus(); box.setSelectionRange(draft.length, draft.length); } }
    if (list) list.scrollTop = list.scrollHeight;
    renderFeed(); renderDice();
    return;
  }
  if (shown === '#handouts') {
    sheet = null; own = false; document.title = 'Handouts';
    const keep = document.activeElement && document.activeElement.id === 'handoutQ';
    document.getElementById('app').innerHTML = topTabs() + offlineBanner() + installSteps() + turnBanner() + '<div class="card">' + handoutsPage() + '</div>';
    if (keep) { const q = document.getElementById('handoutQ'); q.focus(); q.setSelectionRange(q.value.length, q.value.length); }
    renderFeed(); renderDice();
    return;
  }
  const m = party.find(x => x.sheet.character.name === shown);
  if (!m) { if (shown && party.length) shown = ''; sheet = null; own = false; }
  else { sheet = m.sheet; own = m.own; }
  let h = topTabs() + offlineBanner() + installSteps() + turnBanner();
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
  if (mng && (!own || mng.name !== c.name)) { mng = null; if (bld && bld.manage) bld = null; }
  if (mng) { document.getElementById('app').innerHTML = h + manageForm(); renderFeed(); renderDice(); return; }
  if (editing) { document.getElementById('app').innerHTML = h + editForm(); renderFeed(); renderDice(); return; }
  const pets = (c.companions || []).length || c.wildShape || (own && (sheet.wildShapes || []).length);
  const tabs = (own ? [['actions','Actions'], ['spells','Spells'], ['inventory','Inventory'], ['features','Features'], ['background','Background'], ['notes','Notes']]
                    : [['actions','Actions'], ['spells','Spells'], ['features','Features'], ['background','Background']]).concat(pets ? [['companions','Companions']] : []);
  const t = tabs.some(x => x[0] === tab) ? tab : 'actions';
  h += '<div class="sheet-grid ' + (own && !offlineNow ? '' : 'ro') + '" data-show="' + section + '">' + header(c, d) + numbers(c, d) + '<section class="g-main" data-sec="tab"><div class="tabs">' +
    tabs.map(([id, label]) => '<button class="' + (t === id ? 'on' : '') + '" onclick="setTab(\'' + id + '\')">' + label + '</button>').join('') + '</div><div class="card tabcard">';
  h += t === 'actions' ? actions(c) : t === 'spells' ? spells(c, d) : t === 'inventory' ? inventory(c) :
       t === 'features' ? features(c) : t === 'companions' ? companions(c) : t === 'background' ? backgroundTab(c) : notes(c);
  if (details && !manage) h += detailsDrawer(c, d);
  const drawer = document.getElementById('drawer'), drawerTop = drawer ? drawer.scrollTop : 0;
  const app = document.getElementById('app');
  const kept = keptScrolls(app);
  app.innerHTML = h + '</div></section></div>' + sectionMenu(tabs, t);
  // Side panels (details, Manage spells) are drawn inside the tab's card, which is its own stacking layer: moved
  // out to the page so they cover the sheet (#344). On someone else's sheet they stay read-only ("ro").
  for (const panel of app.querySelectorAll('.card .drawer')) {
    if (!own) panel.classList.add('ro-panel');
    app.appendChild(panel);
  }
  const again = document.getElementById('drawer');
  if (again) again.scrollTop = drawerTop;
  // After the side panels: they set the body's canroll / diceopen classes the fit measures the room with (#497: back
  // from someone else's sheet, the dice tray came back after the fit and squeezed the tab's panel to a sliver).
  renderFeed(); renderDice();
  fitSheet();
  restoreScrolls(app, kept);
}
function setTab(id) { tab = id; tabScrollReset = true; try { localStorage.setItem('tab', id); } catch (e) {} render(); }

// Report a problem (#461): a note (with an optional picture, the tab and the device) for the DM's app, which keeps it
// on the Reports page (#491). Not a live action: while the DM's app can't be reached, it waits in the queue.
function reportDevice() {
  const ua = navigator.userAgent;
  const browser = /Edg\//.test(ua) ? 'Edge' : /Firefox\//.test(ua) ? 'Firefox' : /Chrome\//.test(ua) ? 'Chrome' : /Safari\//.test(ua) ? 'Safari' : 'Browser';
  const system = /iPhone|iPad/.test(ua) ? 'iOS' : /Android/.test(ua) ? 'Android' : /Windows/.test(ua) ? 'Windows' : /Mac OS/.test(ua) ? 'macOS' : /Linux/.test(ua) ? 'Linux' : '';
  return browser + (system ? ' on ' + system : '') + (inSymbiote ? ' (TaleSpire)' : '') + ', ' + innerWidth + 'x' + innerHeight + ' @' + (devicePixelRatio || 1) + 'x';
}
function reportView() { return (shown || '#sheet').replace('#', '') + (shown && shown !== '#sheet' ? '' : ' / ' + tab); }
function openReport() {
  const box = document.getElementById('reportBox');
  document.getElementById('reportDevice').textContent = reportView() + ' · ' + reportDevice();
  box.showModal();
}
async function sendReport(e) {
  e.preventDefault();
  const box = document.getElementById('reportBox'), note = document.getElementById('reportNote').value.trim();
  if (!note) return false;
  const action = {op:'report', note, view: reportView(), device: reportDevice()};
  const file = document.getElementById('reportPicture').files[0];
  if (file) try {
    const img = await new Promise((ok, bad) => { const i = new Image(); i.onload = () => ok(i); i.onerror = bad; i.src = URL.createObjectURL(file); });
    const scale = Math.min(1, 1600 / img.naturalWidth, 1600 / img.naturalHeight);
    const cv = document.createElement('canvas');
    cv.width = Math.max(1, Math.round(img.naturalWidth * scale)); cv.height = Math.max(1, Math.round(img.naturalHeight * scale));
    cv.getContext('2d').drawImage(img, 0, 0, cv.width, cv.height);
    URL.revokeObjectURL(img.src);
    for (const q of [0.8, 0.6, 0.45]) { action.picture = cv.toDataURL('image/jpeg', q); if (action.picture.length < 2700000) break; }
    if (action.picture.length >= 2700000) delete action.picture;
  } catch (err) { /* sent without the picture */ }
  await send(action);
  box.close();
  document.getElementById('reportNote').value = ''; document.getElementById('reportPicture').value = '';
  showError('Thanks! Your report went to the DM.');
  return false;
}
function showReportFoot() { const f = document.getElementById('reportFoot'); if (f) f.hidden = !own; }

// The sheet's layout (#467), like D&D Beyond's. Wide windows ("onescreen"): everything on one screen, the name and
// hit points on top, then the stat tiles and abilities, then columns (saves and senses with proficiencies under
// them, skills, the tabs) that scroll inside themselves, so the page never does. Phones ("sections"): one section
// at a time, picked from the section menu (the button at the bottom right). Anything in between scrolls as before.
let section = 'tab', sectionsOpen = false, tabScrollReset = false;
try { section = localStorage.getItem('section') || section; } catch (e) {}
const SCROLLERS = '.g-col1, .g-skills, .g-main > .tabcard';
function keptScrolls(app) { return [...app.querySelectorAll(SCROLLERS)].map(e => e.scrollTop); }
function restoreScrolls(app, kept) {
  [...app.querySelectorAll(SCROLLERS)].forEach((e, i) => { if (kept[i] && !(tabScrollReset && e.classList.contains('tabcard'))) e.scrollTop = kept[i]; });
  tabScrollReset = false;
}
function fitSheet() {
  const grid = document.querySelector('.sheet-grid'), b = document.body;
  if (!grid) { b.classList.remove('onescreen', 'sections'); return; }
  // The room beside the dice tray and the roll feed when they're pinned open (wide windows).
  const pinned = id => { const el = document.getElementById(id); return innerWidth >= 1200 && el ? el.offsetWidth + 16 : 0; };
  const room = innerWidth - 44 - (b.classList.contains('feedopen') ? pinned('feed') : 0) -
               (b.classList.contains('diceopen') && b.classList.contains('canroll') ? pinned('dice') : 0);
  const one = room >= 980 && innerHeight >= 600;
  b.classList.toggle('onescreen', one);
  b.classList.toggle('sections', !one && innerWidth <= 720);
  grid.style.height = ''; // the layout fits it to the window (style.css, #494)
  // A window too short to leave the tab's panel some room (about a dozen lines) scrolls as before instead.
  const card = one && grid.querySelector('.g-main > .tabcard');
  if (card && card.getBoundingClientRect().height < 160) {
    b.classList.remove('onescreen');
    b.classList.toggle('sections', innerWidth <= 720);
  }
}
window.addEventListener('resize', () => requestAnimationFrame(fitSheet));
function sectionMenu(tabs, t) {
  const items = [['abilities', '', 'Abilities, saves, senses'], ['skills', '', 'Skills']]
    .concat(tabs.map(([id, label]) => ['tab', id, label]), [['proficiencies', '', 'Proficiencies & training']]);
  const on = ([sec, id]) => sec === section && (sec !== 'tab' || id === t);
  return '<button id="sectionsBtn" title="Sections" onclick="sectionsOpen = !sectionsOpen; render()">' + (sectionsOpen ? '×' : '☰') + '</button>' +
    (sectionsOpen ? '<div id="sectionsMenu" onclick="if (event.target === this) { sectionsOpen = false; render(); }"><div class="grid">' +
      items.map(x => '<button class="' + (on(x) ? 'on' : '') + (x[0] === 'abilities' ? ' span' : '') + '" onclick="pickSection(\'' + x[0] + '\', \'' + x[1] + '\')">' + esc(x[2]) + '</button>').join('') +
      '</div></div>' : '');
}
function pickSection(sec, id) {
  section = sec; sectionsOpen = false;
  try { localStorage.setItem('section', sec); } catch (e) {}
  if (id) setTab(id); else render();
  scrollTo(0, 0);
}
