// Player page: the character sheet (header, hit points, rests, effects, actions, features, background, notes).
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
  let h = '<div class="g-name"><div class="sheethead">' + (pic ? '<img class="portrait" alt="" src="' + esc(pic) + '">' : '<div class="portrait">' + esc(initials) + '</div>') + '<div><h1>'  + esc(c.name) + '</h1>' +
    ((c.descriptions || []).length ? '<button class="nm muted" style="text-align:left" title="About the species and class" onclick="showDetails(\'about\', \'Species and class\')">' : '<div class="muted">') +
    esc([(c.classes.length > 1 ? 'Level ' + d.level + ' ' : '') + d.classLine, c.species, c.background].filter(x => x).join(' · ')) + ((c.descriptions || []).length ? '</button>' : '</div>') + '</div>' +
    (own ? '' : '<div class="tools">' + themeButton() + '</div>') +
    (own ? '<div class="tools edit"><button onclick="setRest(\'short\')">Short rest</button>' +
      '<button onclick="setRest(\'long\')">Long rest</button>' +
      '<button class="primary' + (xpReady(c, d) ? ' ready' : '') + '" onclick="startManage()" title="Level up, subclass, class choices and optional features">' + (xpReady(c, d) ? 'Level up!' : 'Manage character') + '</button><button onclick="startEdit()">Edit sheet</button><button onclick="printSheet()" title="A printable sheet: print it, or pick Save as PDF in the print dialog">Print / PDF</button>' +
      '<button class="' + (lookOpen ? 'on' : '') + '" onclick="lookOpen = !lookOpen; render()" title="The sheet\'s theme and colors, saved with the character">Look</button>' + themeButton() + '</div>' : '') + '</div>';
  if (sheet.xpLeveling) h += xpLine(c, d);
  if (own && rest) h += restPanel(c);
  if (own && lookOpen) h += lookCard(c);
  h += '</div>'; // .g-name (#467)
  const change = c.maxHpChange || 0, max = Math.max(1, c.maxHp + change);
  // Temp HP: its own segment after the fill (the bar holds HP + temp when that's more than the max).
  const temp = Math.max(0, c.tempHp || 0), scale = Math.max(max, Math.max(0, c.hp) + temp);
  const pct = Math.max(0, Math.min(100, c.hp * 100 / scale)), tempPct = Math.min(100 - pct, temp * 100 / scale);
  h += '<div class="card g-hp"><div class="row"><div class="grow"><span class="muted small">HIT POINTS</span><br><span style="font-size:1.6em;font-family:Georgia,serif">' +
       c.hp + ' / ' + max + '</span>' +
       (change ? ' <span style="color:var(' + (change > 0 ? '--accent' : '--bad') + ')" title="A temporary change to max HP (a long rest ends it)">(' + sign(change) + ' max)</span>' : '') +
       (c.tempHp ? ' <span class="muted">+' + c.tempHp + ' temp</span>' : '') + '</div>' +
       '<span class="row edit"><input id="amount" type="number" min="0" value="1" inputmode="numeric">' +
       '<button class="bad" onclick="hp(\'damage\')">Damage</button><button class="ok" onclick="hp(\'heal\')">Heal</button>' +
       '<button onclick="hp(\'temp\')">Temp</button><button onclick="maxHpChange()" title="A temporary change to max HP, like Aid or a reduction">Max HP</button></span></div>' +
       '<div class="hpbar"><div' + hpClass(c.hp, max) + ' style="width:' + pct + '%;--w:' + pct + '"></div>' + (temp ? '<div class="temp" style="width:' + tempPct + '%" title="' + temp + ' temporary hit points"></div>' : '') + '</div>';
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
    h += '<div class="row hd" style="margin-top:6px"><span class="muted small">HIT DICE</span>';
    c.classes.forEach((k, i) => {
      h += '<span>' + (c.classes.length > 1 ? esc(k.name) + ' ' : '') + 'd' + k.hitDie + '</span> ' + pips(k.level, k.hitDiceUsed, {op:'hitDice', index:i});
    });
    if (own && c.classes.some(k => k.hitDiceUsed > 0)) h += '<button class="edit" onclick="resetHitDice()" title="Bring back every hit die (without resting)">Reset</button>';
    h += '</div>';
  }
  h += '<div class="row conds" style="margin-top:6px">';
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
  // AC, Initiative, Speed, Proficiency and Inspiration along the card's foot on wide windows (#488); the CSS shows
  // this copy or the row of their own (phones), never both.
  h += '<div class="hptiles">' + numberTiles(c, d) + '</div>';
  h += '</div>';
  h += '<div class="mini"><b>' + esc(c.name) + '</b><span>' + c.hp + '/' + max + '</span><div class="hpbar"><div' + hpClass(c.hp, max) + ' style="width:' + pct + '%;--w:' + pct + '"></div></div>' +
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
// The HP bar's fill: green, amber below half, red at a quarter or less (the app's HpBar).
function hpClass(hp, max) { const f = max > 0 ? hp / max : 0; return f > 0.5 ? '' : f > 0.25 ? ' class="low"' : ' class="critical"'; }
function hp(op) {
  const n = parseInt(document.getElementById('amount').value, 10);
  if (!(n >= 0)) return;
  const c = sheet.character;
  const taken = op === 'damage' ? damageAfter(c, n, '') : n;
  if (op === 'damage' && c.concentration && taken > 0) concCheck = {name:c.name, dc:Math.min(30, Math.max(10, Math.floor(taken / 2)))};
  send(op === 'temp' ? {op, value:n} : {op, amount:n});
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

// Inspiration as a tile like D&D Beyond's (#375): a d20, dim without it and gold with it; a click toggles it.
const D20 = '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.5" stroke-linejoin="round" aria-hidden="true">' +
  '<path class="face" d="M12 2l8.66 5v10L12 22l-8.66-5V7z"/><path d="M12 7l4.5 8h-9z"/>' +
  '<path d="M12 2v5M20.66 7l-4.16 8M3.34 7l4.16 8M12 22l-4.5-7M12 22l4.5-7M3.34 17l4.16-2M20.66 17l-4.16-2"/></svg>';
function inspirationTile(c) {
  const name = c.edition === 2024 ? 'Heroic Inspiration' : 'Inspiration', on = !!c.inspiration;
  return '<div class="tile insp' + (on ? ' on' : '') + (own ? '' : ' static') + '"' + (own ? ' onclick="send({op:\'inspiration\', value:' + !on + '})"' : '') +
         ' title="' + (on ? 'You have ' + name.toLowerCase() + (own ? ': click when you use it' : '') : 'No ' + name.toLowerCase() + (own ? ': click when your DM gives it' : '')) + '">' +
         '<div class="k info" onclick="event.stopPropagation(); showDetails(\'rule\', \'Inspiration\')">' + name + '</div><div class="v">' + D20 + '</div></div>';
}
// The five number tiles (AC, Initiative, Speed, Proficiency, Inspiration).
function numberTiles(c, d) {
  return '<div class="tiles">' +
    '<div class="tile static shield" onclick="showDetails(\'rule\', \'Armor Class\')"' + (acNow(c) !== c.armorClass ? ' title="AC ' + c.armorClass + ' without effects"' : '') + '><div class="k">AC</div><div class="v">' + acNow(c) + '</div></div>' +
    '<div class="tile" onclick="check(' + d.initiative + ', \'Initiative\')"><div class="k info" title="Details" onclick="event.stopPropagation(); showDetails(\'rule\', \'Initiative\')">Initiative</div><div class="v">' + sign(d.initiative) + '</div></div>' +
    '<div class="tile static" onclick="showDetails(\'rule\', \'Speed\')"><div class="k">Speed</div><div class="v">' + speedNow(c) + '</div><div class="s"' + (speedNow(c) !== c.speed ? ' title="Exhaustion and effects: ' + c.speed + ' ft. normally">ft. *' : '>ft.') + '</div></div>' +
    '<div class="tile static" onclick="showDetails(\'rule\', \'Proficiency Bonus\')"><div class="k">Proficiency</div><div class="v">' + sign(d.proficiency) + '</div></div>' +
    inspirationTile(c) + '</div>';
}
function numbers(c, d) {
  // Named sections (#467): one screen on wide windows, one at a time on phones (the section menu).
  let h = '<section class="g-tiles">' + numberTiles(c, d) + '</section>';
  // While advantage or disadvantage is on (set in the Dice sidebar), a reminder that clears it.
  h += '<section class="g-abil" data-sec="abilities"><h2>Abilities' + (mode ? ' <button class="badge" title="d20 rolls from the sheet use this. Click for normal rolls." onclick="setMode(0)">' +
       (mode === 1 ? 'Advantage' : 'Disadvantage') + ' ×</button>' : '') + '</h2><div class="tiles abil">';
  for (let i = 0; i < 6; i++)
    h += '<div class="tile" onclick="check(' + d.modifiers[i] + ', \'' + ABIL[i] + ' check\')"><div class="k info" title="Details" onclick="event.stopPropagation(); showDetails(\'rule\', \'Ability:' + ABIL[i] + '\')">' + ABIL[i] + '</div><div class="v">' +
         sign(d.modifiers[i]) + '</div><div class="s"' + (scoresNow(c)[i] !== c.abilities[i] ? ' title="' + c.abilities[i] + ' without items and effects"' : '') + '>' + scoresNow(c)[i] + '</div></div>';
  h += '</div></section><div class="g-col1"><section class="g-saves" data-sec="abilities"><div class="card saves"><h2 style="margin-top:0">Saving throws</h2><div class="savegrid">';
  for (let i = 0; i < 6; i++)
    h += '<button class="save' + (c.saveProficient[i] ? ' p' : '') + '" onclick="saveThrow(' + i + ', ' + d.saves[i] + ')"><span class="dot"></span><span class="lbl" title="Details" onclick="event.stopPropagation(); showDetails(\'rule\', \'Save:' + ABIL[i] + '\')">' +
         ABIL[i] + '</span> <b>' + sign(d.saves[i]) + '</b></button>';
  h += '</div>' + (c.saveNotes || []).map(n => '<div class="small" style="margin-top:4px">🛡 ' + esc(n) + '</div>').join('') + '</div>' + sensesCard(c, d) + '</section><section class="g-profs" data-sec="proficiencies">' + proficiencies(c) + '</section></div><section class="g-skills" data-sec="skills"><h2>Skills</h2><div class="skills">';
  for (const s of d.skills)
    h += '<div class="skill' + (s.level || s.half ? ' p' : '') + '"><span><span class="mark' + (s.level === 2 ? ' e' : s.level === 1 ? ' p' : s.half ? ' h' : '') + '" title="' + (s.level === 2 ? 'Expertise' : s.level === 1 ? 'Proficient' : s.half ? 'Half proficiency' : 'Not proficient') + '"></span><span class="nm" title="Details" onclick=\'showDetails("rule", ' + esc(JSON.stringify('Skill:' + s.name)) + ')\'>' + esc(s.name) +
         '</span></span><button class="bonus" onclick=\'check(' + s.bonus + ', ' + esc(JSON.stringify(s.name)) + ')\'>' + sign(s.bonus) + '</button></div>';
  return h + '</div></section>';
}
// Theme (#424): '' follows the device (Charcoal or Light), else an id from the theme library. The app fills THEMES
// and the html[data-theme] rules in style.css from its theme table when it serves the page.
const THEMES = [/*@themes-json*/];
const FRAMES = [/*@frames-json*/]; // the frame styles (#426): html.fr-<id> in style.css
const BACKGROUNDS = [/*@backgrounds-json*/]; // the bundled backgrounds (#427): bg-<id>.jpg from the app or the worker
let theme = '';
try { theme = localStorage.getItem('theme') || ''; if (theme === 'dark') theme = 'charcoal'; } catch (e) {}
function themeDef(id) { return THEMES.find(t => t.id === id) || (id === 'charcoal' ? { id, light: false } : id === 'light' ? { id, light: true } : null); }
// The look a character chose (#425) wins over the device's theme: the shown sheet's, else the player's own.
function activeLook() {
  if (typeof party === 'undefined') return null;
  const m = party.find(p => p.sheet.character.name === shown) || party.find(p => p.own);
  return (m && m.sheet.character.look) || null;
}
const LOOK_VARS = ['--bg', '--surface', '--raised', '--line', '--frame', '--text', '--muted', '--head', '--bar', '--accent', '--onaccent', '--gold',
  '--accent-grad', '--hp-grad', '--frame-grad'];
function hexRgb(h) { const n = parseInt(h.slice(1), 16); return [n >> 16 & 255, n >> 8 & 255, n & 255]; }
function mixHex(a, b, t) { const x = hexRgb(a), y = hexRgb(b); return '#' + x.map((v, i) => Math.round(v + (y[i] - v) * t).toString(16).padStart(2, '0')).join(''); }
function luminance(h) { return hexRgb(h).map(v => { v /= 255; return v <= 0.03928 ? v / 12.92 : Math.pow((v + 0.055) / 1.055, 2.4); }).reduce((s, v, i) => s + v * [0.2126, 0.7152, 0.0722][i], 0); }
function contrast(a, b) { const x = luminance(a), y = luminance(b); return (Math.max(x, y) + 0.05) / (Math.min(x, y) + 0.05); }
function textOn(bg) { return contrast(bg, '#17130a') >= contrast(bg, '#fffcf4') ? '#17130a' : '#fffcf4'; }
function applyTheme() {
  const look = activeLook() || {}, root = document.documentElement;
  const t = themeDef(look.theme) || themeDef(theme);
  if (t) root.dataset.theme = t.id; else delete root.dataset.theme;
  let light = !!t && t.light, dark = !!t && !t.light;
  LOOK_VARS.forEach(v => root.style.removeProperty(v));
  const set = (k, v) => root.style.setProperty(k, v);
  if (look.background) { // a custom background: the panels are mixed from it, and the text reads on it
    const bg = look.background, text = textOn(bg);
    light = text === '#17130a'; dark = !light;
    set('--bg', bg); set('--surface', mixHex(bg, text, 0.05)); set('--raised', mixHex(bg, text, 0.1));
    set('--line', mixHex(bg, text, 0.16)); set('--frame', mixHex(bg, text, 0.26)); set('--text', text);
    set('--muted', mixHex(text, bg, 0.36)); set('--head', mixHex(bg, text, 0.03)); set('--bar', bg);
    set('--frame-grad', 'linear-gradient(var(--frame), var(--frame))'); // a gradient theme's edges were mixed for its own background
  }
  if (look.accent) { // a custom accent replaces a gradient theme's sweep (#471) with the one color
    set('--accent', look.accent); set('--onaccent', textOn(look.accent)); set('--gold', mixHex(look.accent, '#000000', 0.35));
    set('--accent-grad', 'linear-gradient(' + look.accent + ', ' + look.accent + ')');
    set('--hp-grad', 'linear-gradient(var(--ok), var(--ok))'); set('--frame-grad', 'linear-gradient(var(--frame), var(--frame))');
  }
  root.classList.toggle('light', light); root.classList.toggle('dark', dark);
  [...root.classList].filter(k => k.startsWith('fr-')).forEach(k => root.classList.remove(k));
  if (look.frame && /^[a-z0-9-]+$/.test(look.frame)) root.classList.add('fr-' + look.frame);
  // The background picture (#427): fixed behind the whole page, dimmed by the theme's background color.
  const pic = look.image && /^[a-z0-9-]+$/.test(look.image) ? look.image : '';
  root.classList.toggle('has-bg', !!pic);
  if (pic) root.style.setProperty('--bgimg', 'url("bg-' + pic + '.jpg")'); else root.style.removeProperty('--bgimg');
}
function setTheme(t) { theme = t; try { localStorage.setItem('theme', t); } catch (e) {} applyTheme(); render(); }
applyTheme();
function setMode(m) { mode = m; render(); }
// The theme icon in the sheet header opens the display menu, where the themes are.
function themeButton() {
  const t = themeDef(theme), now = t ? (t.name || t.id) : 'Auto (follows your device)';
  return '<button class="link themebtn" title="Theme: ' + esc(now) + '. Click to change." onclick="aaOpen = true; render(); scrollTo(0, 0)">◐</button>';
}
// The theme tiles in the display menu, each in its own colors.
function themeSwatches(current = theme, pick = 'setTheme', none = 'Auto') {
  const tile = (id, name, bg, fg, accent) => '<button class="swatch' + (current === id ? ' on' : '') + '" title="' + esc(name) + '" onclick="' + pick + '(\'' + id + '\')" style="background:' + bg + ';color:' + fg + '">' +
    (accent ? '<i style="background:' + accent + '"></i>' : '') + '<span class="fit">' + esc(name) + '</span></button>';
  return '<div class="swatches">' + tile('', none, 'var(--raised)', 'var(--text)', '') +
    THEMES.map(t => tile(t.id, t.name, t.bg, t.text, t.gradient || t.accent)).join('') + '</div>';
}
// The Look card (#425): the character's theme and custom colors, saved on the sheet so they follow the player to any
// device (and show on the DM's sheet). Each change sends all three.
let lookOpen = false;
function sendLook(part) { const c = sheet.character; send(Object.assign({op:'look', theme:'', accent:'', background:'', frame:''}, c.look || {}, part)); }
// The background picture tiles (#427): None, then each bundled picture as a small preview.
function pictureTiles(current) {
  const tile = (id, name) => '<button class="pictile' + (current === id ? ' on' : '') + '" title="' + esc(name) + '" onclick="sendLook({image:\'' + id + '\'})"' +
    (id ? ' style="background-image:url(\'bg-' + id + '.jpg\')"' : '') + '><span class="fit">' + esc(name) + '</span></button>';
  const own = /^own-[0-9a-f]{8}$/.test(current) ? tile(current, 'My own picture') : '';
  return '<div class="pictiles">' + tile('', 'None') + BACKGROUNDS.map(b => tile(b.id, b.name)).join('') + own +
    '<label class="pictile upload" title="Upload a picture of your own"><span class="fit">' + (uploading ? 'Uploading...' : '+ My own picture') + '</span>' +
    '<input type="file" accept="image/*" hidden onchange="uploadPicture(this.files[0])"' + (uploading ? ' disabled' : '') + '></label></div>';
}
// A player's own background picture (#428): shrunk here to at most 1920 px wide as a JPEG (under 2 MB), then sent
// to the DM's app, which keeps it next to the characters.
let uploading = false;
async function uploadPicture(file) {
  if (!file || uploading) return;
  uploading = true; render();
  try {
    const img = await new Promise((ok, bad) => { const i = new Image(); i.onload = () => ok(i); i.onerror = bad; i.src = URL.createObjectURL(file); });
    const scale = Math.min(1, 1920 / img.naturalWidth, 1920 / img.naturalHeight);
    const cv = document.createElement('canvas');
    cv.width = Math.max(1, Math.round(img.naturalWidth * scale)); cv.height = Math.max(1, Math.round(img.naturalHeight * scale));
    cv.getContext('2d').drawImage(img, 0, 0, cv.width, cv.height);
    URL.revokeObjectURL(img.src);
    let data = '';
    for (const q of [0.82, 0.7, 0.55, 0.4]) { data = cv.toDataURL('image/jpeg', q); if (data.length < 2700000) break; }
    if (data.length >= 2700000) showError('That picture is too big, even shrunk: try a smaller one.');
    else await send({op:'lookUpload', data});
  } catch (e) { showError('That file couldn\'t be read as a picture.'); }
  uploading = false; render();
}
// The frame tiles: each a small box drawn in that frame.
function frameTiles(current) {
  return '<div class="frametiles">' + FRAMES.map(f => '<button class="frametile card' + (f.id ? ' fr-' + f.id : '') + (current === f.id ? ' on' : '') + '" title="' + esc(f.name) + '" onclick="sendLook({frame:\'' + f.id + '\'})"><span class="fit">' + esc(f.name) + '</span></button>').join('') + '</div>';
}
function lookCard(c) {
  const look = c.look || {}, t = themeDef(look.theme) || themeDef(theme) || THEMES[0] || {};
  const bg = look.background || t.bg || '#101215', accent = look.accent || t.accent || '#dcaa48';
  const color = (key, label, value, own) => '<label class="row">' + label + ' <input type="color" value="' + esc(value) + '" onchange="sendLook({' + key + ':this.value})">' +
    (own ? '<button class="link" onclick="sendLook({' + key + ':\'\'})">Use the theme\'s</button>' : '<span class="muted small">the theme\'s</span>') + '</label>';
  const low = contrast(accent, bg) < 3;
  return '<div class="card look"><h2>Look</h2><p class="muted small">How ' + esc(c.name) + '\'s sheet looks, on any device and on the DM\'s screen.</p>' +
    (THEMES.length ? '<div class="muted small">Theme</div>' + themeSwatches(look.theme || '', 'pickLookTheme', 'My device\'s theme') : '') +
    (FRAMES.length ? '<div class="muted small">Frame</div>' + frameTiles(look.frame || '') : '') +
    (BACKGROUNDS.length ? '<div class="muted small">Background picture</div>' + pictureTiles(look.image || '') : '') +
    color('accent', 'Accent', accent, !!look.accent) + color('background', 'Background', bg, !!look.background) +
    (low ? '<p class="warnline">The accent is hard to see on this background: pick a lighter or darker one.</p>' : '') + '</div>';
}
function pickLookTheme(id) { sendLook({theme:id}); }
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
  ['Grapple', 'Use an Unarmed Strike to grab a creature within reach.'],
  ['Help', 'Give an ally advantage on their next check or attack.'], ['Hide', 'Make a DEX (Stealth) check to hide.'],
  ['Influence', 'Make a CHA or WIS check to sway a creature.'],
  ['Magic', 'Cast a spell, use a magic item or a magical feature.'],
  ['Ready', 'Choose an action and a trigger; use your reaction to take it when the trigger happens.'],
  ['Search', 'Make a WIS (Perception) or INT (Investigation) check.'],
  ['Study', 'Make an INT check to recall or work out something.'],
  ['Utilize', 'Use an object that needs an action.']];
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
// A monster's name that opens its stat block in the details panel (#360), when the sheet has it.
function monsterName(name, key) {
  return key && (sheet.statBlocks || {})[key]
    ? '<button class="link nm monster" title="See its stat block" onclick=\'showDetails("monster", ' + esc(JSON.stringify(key)) + ')\'>' + esc(name) + '</button>'
    : esc(name);
}
let formsOpen = false; // the Wild Shape form list, kept open across renders
function companions(c) {
  let h = '';
  const shapes = (sheet && sheet.wildShapes) || [];
  if (c.wildShape) {
    const w = c.wildShape;
    h += '<h2>🐾 Wild Shape: ' + monsterName(w.name, w.monster) + '</h2><p class="small">AC ' + w.armorClass + ' · ' + esc(w.speed) + ' · STR ' + w.physical[0] + ' DEX ' + w.physical[1] + ' CON ' + w.physical[2] +
         (w.ownHp ? ' · form HP ' + w.hp + ' / ' + w.maxHp : '') + '</p>' + (own ? '<button onclick="send({op:\'wildShape\', end:true})">Revert</button>' : '');
  } else if (own && shapes.length) {
    // The forms the Druid can take, each with its stat block (#360) and a Turn into button.
    // Uses left (#361): with none, the app refuses the change, so Turn into is off with the reason.
    const res = (c.resources || []).find(r => r.name.toLowerCase() === 'wild shape'), left = res ? res.max - res.used : null;
    const none = left !== null && left <= 0;
    h += '<h2>Wild Shape</h2>' + (res ? '<p class="small' + (none ? '" style="color:var(--warn)' : ' muted') + '">' +
         (none ? 'No Wild Shape uses left: ' + (res.shortRest ? 'a short or long rest' : 'a long rest') + ' brings them back.' : left + ' of ' + res.max + ' uses left.') + '</p>' : '') +
         '<details class="item"' + (formsOpen ? ' open' : '') + ' ontoggle="formsOpen = this.open"><summary>Turn into… <span class="muted small">(' + shapes.length + (shapes.length === 1 ? ' form' : ' forms') + ')</span></summary>' +
         '<div class="forms">' + shapes.map((w, i) => '<div class="row form"><span class="grow fit">' + monsterName(w.name, w.monster) +
           ' <span class="muted small">AC ' + w.armorClass + ' · ' + w.maxHp + ' HP · ' + esc(w.speed) + '</span></span>' +
           '<button' + (none ? ' disabled title="No Wild Shape uses left"' : '') + ' onclick="send({op:\'wildShape\', form:sheet.wildShapes[' + i + ']})">Turn into</button></div>').join('') + '</div></details>';
  }
  (c.companions || []).forEach((m, i) => {
    const mod = s => Math.floor((s - 10) / 2), who = m.name + ': ';
    h += '<h2>' + monsterName(m.name, m.monster) + ' <span class="muted small">' + esc(m.kind) + ' · AC ' + m.armorClass + ' · ' + esc(m.speed) + '</span></h2>' +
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
  const atk = s.spellAttack != null ? s.spellAttack : d.spellAttack;
  const dc = s.spellDc != null ? s.spellDc : d.spellDc;
  const hit = s.attack ? checkBox(atk, s.name + ' attack') : s.save ? '<span class="box static">' + esc(s.save) + ' ' + dc + '</span>' : '';
  const at = castAt[s.name] || s.level, dice = scaledDice(s, at, d.level);
  const label = s.name + (s.level > 0 && at > s.level ? ' (level ' + at + ')' : '');
  return [hit, dice ? rollBox(dice, label, dice) + (s.level > 0 && at > s.level ? '<div class="muted small">at level ' + at + '</div>' : '') : ''];
}
function attackActivation(a) {
  const n = String((a && a.notes) || '').trim().toLowerCase();
  return n.startsWith('bonus action') ? 2 : n.startsWith('reaction') ? 3 : 1;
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
  // D&D Beyond's sections (#492): Actions, Bonus Actions, Reactions and Other, each with its own attack table, its
  // Actions in Combat, the ready spells cast that way, then the features and actions' short texts. Attack shows
  // the attack tables alone.
  const used = new Set();
  const nameKey = x => (x.name || '').toLowerCase().trim();
  const actionNames = new Set((c.actions || []).map(nameKey));
  // A D&D Beyond sheet lists its own actions: features aren't guessed from their text then (custom ones still are).
  const imported = (c.actions || []).length > 0;
  // Like D&D Beyond, a weapon in the inventory that isn't equipped has no attack row.
  const carried = a => !(c.items || []).some(it => nameKey(it) === nameKey(a) && !it.equipped);
  // A resource's pips go on the entry named exactly like it when there is one (Channel Divinity, not each of its
  // options).
  const exactNames = new Set([...(c.actions || []), ...(c.features || [])].map(nameKey));
  const resourceFor = x => {
    const r = featureResource(c, x);
    return r >= 0 && (nameKey(c.resources[r]) === nameKey(x) || !exactNames.has(nameKey(c.resources[r]))) ? r : -1;
  };
  const prose = t => esc(t).replace(/\*\*([^*]+)\*\*/g, '<b>$1</b>').replace(/\*([^*\n]+)\*/g, '<em>$1</em>').replace(/\[(\/?)[a-z]+\]/g, '');
  const attackRow = a => {
    const hit = /^[+-]\d+$/.test((a.toHit || '').trim()) ? parseInt(a.toHit, 10) : null;
    const dmg = damageFormula(a.damage);
    const vdmg = a.versatile ? damageFormula(a.versatile) : '';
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
    const what = a.name + (a.reduction ? ' reduction' : ' damage');
    const dmgBoxes = (dmg ? rollBox(dmg, what, a.damage) : esc(a.damage)) +
      (vdmg ? ' ' + rollBox(vdmg, a.name + ' damage (two-handed)', a.versatile) : '') +
      (dmg && !a.reduction ? critButton(a.name, dmg) : '');
    const sub = a.reduction ? 'Damage reduction' : /^DC/.test(a.toHit || '') ? '' :
      (/martial arts/i.test(a.notes || '') || /unarmed/i.test(a.name) ? 'Unarmed' : 'Weapon') +
      (attackMastery(c, a) ? ' · <span title="' + esc(MASTERY_RULES[attackMastery(c, a)]) + '">Mastery: ' + attackMastery(c, a) + '</span>' : '');
    const notes = (a.notes || '').replace(/^(Bonus action|Reaction)(;\s*|,\s*|$)/i, '');
    return '<tr><td><button class="nm" onclick=\'showDetails("attack", ' + esc(JSON.stringify(a.name)) + ')\'>' + esc(a.name) + '</button>' + (sub ? '<div class="muted small">' + sub + '</div>' : '') + ammoLine +
           '</td><td class="muted small wide">' + esc(a.range) + '</td><td>' + hitBox + '</td><td>' + dmgBoxes + '</td><td class="muted small wide">' + esc(notes) + '</td></tr>';
  };
  const spellAttackRow = (x, i) => {
    const [hit, eff] = spellBoxes(x, d);
    return '<tr><td><button class="nm" onclick=\'showDetails("spell", ' + esc(JSON.stringify(x.name)) + ', ' + spellEd(c, x) + ')\'>' + esc(x.name) + '</button><div class="muted small">' + (x.level ? ORD(x.level) + ' level' : 'Cantrip') + (x.source ? ' · ' + esc(x.source) : '') + '</div></td><td class="muted small wide">' + esc(x.range || '') +
           '</td><td>' + hit + '</td><td>' + eff + '</td><td class="muted small wide">' + (x.concentration ? 'Concentration ' : '') + castControl(c, x, i) + '</td></tr>';
  };
  const usesLine = (r) => {
    const res = c.resources[r];
    used.add(r);
    return '<div class="row" style="margin-top:4px">' + pips(res.max, res.used, {op:'resource', index:r}) + ' <span class="muted small">' + (res.shortRest ? 'Short rest' : 'Long rest') + '</span></div>';
  };
  // A feature or an imported action: its name, its short text (an imported action's numbers already filled in),
  // and its uses.
  const snippet = (x, text, special) => {
    const r = resourceFor(x);
    const feat = (c.features || []).find(f => nameKey(f) === nameKey(x));
    const atk = feat ? null : allAttacks(c).find(a => nameKey(a) === nameKey(x));
    const title = feat || atk ? '<button class="nm" style="font-weight:700" onclick=\'showDetails(' + (feat ? '"feature"' : '"attack"') + ', ' + esc(JSON.stringify((feat || atk).name)) + ')\'>' + esc(x.name) + '</button>'
                              : '<b>' + esc(x.name) + '</b>';
    return '<div class="item act">' + title + (special ? ' <span class="muted small">(Special)</span>' : '') +
           (text ? '<div class="small">' + prose(text) + '</div>' : '') + (r >= 0 ? usesLine(r) : '') + '</div>';
  };
  const ORDS = l => l ? ORD(l) : 'Cantrip';
  const SECTIONS = [[2, 1, 'Actions'], [3, 2, 'Bonus Actions'], [4, 3, 'Reactions'], [5, 0, 'Other']];
  const COMBAT = {1: STANDARD, 2: [['Two-Weapon Fighting', 'When you take the Attack action with a Light weapon, make one extra attack with a different Light weapon as a bonus action.']],
                  3: [['Opportunity Attack', 'When a creature you can see leaves your reach, make one melee attack against it.']],
                  0: [['Interact with an Object', 'Interact with one object for free during your move or action.']]};
  let anyAttack = false;
  if (!c.wildShape && f <= 4) h += targetPicker();
  for (const [id, kind, title] of SECTIONS) {
    if (f !== 0 && f !== 1 && f !== id) continue;
    const weapons = kind ? allAttacks(c).filter(a => attackActivation(a) === kind && carried(a)) : [];
    const ready = c.spells.map((x, i) => [x, i]).filter(([x]) => spellReady(c, x) && x.activation !== undefined && (x.activation || 0) === kind);
    const atkSpells = ready.filter(([x]) => (x.attack || x.save) && x.dice);
    const rows = weapons.length + atkSpells.length;
    if (f === 1 && !rows) continue;
    h += '<h2>' + title + (kind === 1 && c.attacksPerAction > 1 ? ' <span style="text-transform:none;letter-spacing:0">· Attacks per Action: ' + c.attacksPerAction + '</span>' : '') + '</h2>';
    if (rows) {
      anyAttack = true;
      h += '<table class="attacks"><tr><th>Attack</th><th class="wide">Range</th><th>Hit / DC</th><th>Damage</th><th class="wide">Notes</th></tr>' +
           weapons.map(attackRow).join('') + atkSpells.map(([x, i]) => spellAttackRow(x, i)).join('') + '</table>';
    }
    if (f === 1) continue;
    h += '<div class="item"><b class="small">Actions in Combat</b><div class="small">' +
         COMBAT[kind].map(([n, t]) => '<span title="' + esc(t) + '">' + esc(n) + '</span>').join(', ') + '</div></div>';
    if (ready.length)
      h += '<div class="item"><b class="small">Spells</b><div class="small">' + ready.map(([x]) =>
        '<button class="nm" style="font-style:italic" onclick=\'showDetails("spell", ' + esc(JSON.stringify(x.name)) + ', ' + spellEd(c, x) + ')\'>' + esc(x.name) + '</button> <span class="muted">(' + ORDS(x.level) + ')</span>').join(', ') + '</div></div>';
    for (const a of (c.actions || []).filter(a => (a.activation || 0) === kind)) h += snippet(a, a.text, kind === 0);
    const feats = c.features.filter(x => !actionNames.has(nameKey(x)) && (!imported || x.source === 'Custom') &&
      (kind ? x.activation === kind : !x.activation && (featureResource(c, x) >= 0 || x.source === 'Custom')));
    for (const x of feats) h += snippet(x, shortText(x.text), kind === 0);
    if (kind === 0 && f === 5) h += rolls();
  }
  if (f === 1 && !anyAttack) h += '<p class="muted">No attacks.</p>';
  // A resource no feature card showed: its name, rest and pips.
  const resourceRow = (r, i) => '<div class="row item"><span class="grow"><b>' + esc(r.name) + '</b> <span class="muted small">' + (r.shortRest ? 'short rest' : 'long rest') + '</span></span>' +
                                pips(r.max, r.used, {op:'resource', index:i}) + '</div>';
  function rolls() { return c.customRolls.map(r => '<div class="row item"><span class="grow">' + esc(r.name) + '</span>' + rollBox(r.formula, r.name, r.formula) + '</div>').join(''); }
  const spellCard = (s, i) => {
    if (s.resource) { const r = c.resources.findIndex(x => x.name === s.resource); if (r >= 0) used.add(r); }
    const sub = [s.level ? ORD(s.level) + ' level' : 'Cantrip', s.source].filter(Boolean).join(' · ');
    return '<div class="item act"><div class="row"><span class="grow"><button class="nm" style="font-weight:600" onclick=\'showDetails("spell", ' + esc(JSON.stringify(s.name)) + ', ' + spellEd(c, s) + ')\'>' + esc(s.name) + '</button> <span class="muted small">' + esc(sub) + '</span></span>' + castControl(c, s, i) + '</div></div>';
  };
  // All lists every limited-use resource, like D&D Beyond (#368): the ones no feature above showed, then the
  // saved rolls last (as in the DM app, #367).
  if (f === 0) {
    const more = c.resources.map((r, i) => [r, i]).filter(([, i]) => !used.has(i));
    if (more.length) h += '<h2>More limited uses</h2>' + more.map(([r, i]) => resourceRow(r, i)).join('');
    if (c.customRolls.length) h += '<h2>Saved rolls</h2>' + rolls();
  }
  if (f === 6) {
    h += '<h2>Limited use</h2>';
    const spList = c.spells.map((x, i) => [x, i]).filter(([x]) => spellReady(c, x) && (x.uses > 0 || x.resource));
    for (const [s, i] of spList) h += spellCard(s, i);
    for (const a of (c.actions || []).filter(a => resourceFor(a) >= 0)) h += snippet(a, a.text, false);
    for (const x of c.features.filter(x => !actionNames.has(nameKey(x)) && (!imported || x.source === 'Custom') && resourceFor(x) >= 0)) h += snippet(x, shortText(x.text), false);
    c.resources.forEach((r, i) => { if (!used.has(i)) h += resourceRow(r, i); });
    if (!c.resources.length && !spList.length) h += '<p class="muted">No limited-use features.</p>';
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
const FEATURE_GROUPS = ['Class features', 'Species traits', 'Feats', 'Background', 'Other'];
function features(c) {
  let h = c.features.length > 6 ? searchBox('features', 'Search features') : '';
  h += '<div id="tabList">' + featureList(c) + '</div>';
  return h;
}
// Proficiencies & Training, like D&D Beyond's panel: always on the main sheet, "None" for empty lists.
// Senses, like D&D Beyond: the three passive scores in boxes, then darkvision and the like.
function sensesCard(c, d) {
  const rows = [['Passive Perception', d.passivePerception, 'Passive Perception'], ['Passive Insight', 10 + d.skills[6].bonus, 'Skill:Insight'],
                ['Passive Investigation', d.passiveInvestigation, 'Skill:Investigation']];
  return '<div class="card senses"><h2 style="margin-top:0">Senses</h2>' +
    rows.map(([label, v, rule]) => '<button class="sense" onclick="showDetails(\'rule\', \'' + rule + '\')"><b class="box">' + v + '</b><span class="fit">' + label.toUpperCase() + '</span></button>').join('') +
    '<div class="small' + (c.senses && c.senses.length ? '' : ' muted') + '" style="margin-top:6px">' +
    (c.senses && c.senses.length ? esc(c.senses.join(', ')) : 'No other senses (darkvision, blindsight...) on this sheet.') + '</div></div>';
}
function proficiencies(c) {
  const lists = [['Armor', c.armorProficiencies], ['Weapons', c.weaponProficiencies], ['Tools', c.toolProficiencies], ['Languages', c.languages]];
  let h = '<div class="card"><h2 style="margin-top:0">Proficiencies &amp; Training</h2><div class="profgrid">' +
    lists.map(([label, list]) => '<div><div class="muted small">' + label.toUpperCase() + '</div>' + (list && list.length ? esc(list.join(', ')) : '<span class="muted">None</span>') + '</div>').join('') + '</div>';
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
                 ['Size','size'],['Age','age'],['Height','height'],['Weight','weight'],['Lifestyle','lifestyle']];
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
    return '<div class="row">' + seg + '</div><div class="card notes">' + (c.notes.trim() ? mdToc(c.notes, 'nh') : '<p class="muted">No notes yet.</p>') + '</div>';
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
    if (journalOpen === i) h += '<div>' + mdToc(e.text, 'jh' + i + '-') + '</div><div class="row"><button onclick="journalEditing = ' + i + '; render()">Edit</button><button onclick="removeJournal(' + i + ')">Delete</button></div>';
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
// Markdown with a Contents box when it has 2+ headings (#362): each heading gets an id (prefix + its number) and
// the box links to it. The box folds; it stays as the player left it.
let tocOpen = true;
function mdToc(text, prefix) {
  let n = 0;
  const items = [];
  const body = md(text).replace(/<h([2-4])>([\s\S]*?)<\/h\1>/g, (all, level, inner) => {
    const id = prefix + (n++);
    items.push({level:+level, id, text:inner.replace(/<[^>]+>/g, '')});
    return '<h' + level + ' id="' + id + '">' + inner + '</h' + level + '>';
  });
  if (items.length < 2) return body;
  const top = Math.min(...items.map(x => x.level));
  return '<details class="toc"' + (tocOpen ? ' open' : '') + ' ontoggle="tocOpen = this.open"><summary class="small">Contents</summary><div>' +
    items.map(x => '<button class="link fit" style="padding-left:' + (x.level - top) + 'em" onclick="document.getElementById(\'' + x.id + '\').scrollIntoView({behavior:\'smooth\', block:\'start\'})">' + x.text + '</button>').join('') +
    '</div></details>' + body;
}
function saveNotes() {
  clearTimeout(notesTimer);
  const el = document.getElementById('notes');
  if (el && el.value !== sheet.character.notes) { sheet.character.notes = el.value; send({op:'notes', text:el.value}); }
}
