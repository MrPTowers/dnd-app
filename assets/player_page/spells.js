// Player page: the Spells tab (casting, slots, the spell details drawer, managing known and prepared spells).
// A spell's slotless casts: its own uses or a linked resource's ({left, max, name}); null = unlimited.
function spellPool(c, s) {
  if (s.uses > 0) return {left: s.uses - s.used, max: s.uses, name: ''};
  const r = s.resource && c.resources.find(x => x.name === s.resource);
  return r ? {left: r.max - r.used, max: r.max, name: r.name} : null;
}
// Slot levels the character has (its own slots or the pact's), and how many of one are left.
function hasSlotLevel(c, l) { return l >= 1 && l <= 9 && (c.slotsMax[l - 1] > 0 || (c.pactLevel === l && c.pactSlots > 0)); }
function slotsLeft(c, l) { return (c.slotsMax[l - 1] - c.slotsUsed[l - 1]) + (c.pactLevel === l ? c.pactSlots - c.pactUsed : 0); }
// The Cast button of a spell's row, D&D Beyond style (#495): a row is one slot level (`at`, the spell's own by
// default; an upcast row is a higher one), so Cast spends that level's slot. No dropdown: the spell is listed
// again under each higher level instead. A spell with its own uses or a linked resource (a feat's or species'
// spell) also casts without a slot on its own level's row.
function castControl(c, s, i, at) {
  if (!own) return '';
  at = at || s.level;
  const conc = s.concentration ? ', concentration:true' : '';
  if (s.level === 0) return '<button onclick="send({op:\'cast\', index:' + i + ', level:0' + conc + '})">Cast</button>';
  const pool = at === s.level ? spellPool(c, s) : null, free = 'send({op:\'cast\', index:' + i + ', level:' + s.level + ', free:true' + conc + '})';
  let h = '';
  if (pool && s.uses > 0) h += '<span class="row" title="Uses without a slot, back on a ' + (s.shortRest ? 'short' : 'long') + ' rest">' + pips(s.uses, s.used, {op:'spellUses', index:i}) + '</span> ';
  else if (pool) h += '<span class="muted small" title="Casts without a slot spend from this">' + esc(pool.name) + ' ' + pool.left + '/' + pool.max + '</span> ';
  const freeBtn = (label) => '<button ' + (pool.left <= 0 ? 'disabled ' : '') + 'title="Cast without a spell slot (' + pool.left + ' left)" onclick="' + free + '">' + label + '</button>';
  // No slot of this level (a spell from a feat or species): cast it without one.
  if (!hasSlotLevel(c, at)) return pool ? h + freeBtn('Cast') : h + '<button disabled title="No level ' + at + ' spell slots">Cast</button>';
  const left = slotsLeft(c, at);
  h += '<button ' + (left > 0 ? '' : 'disabled ') + 'title="Spends a level ' + at + ' spell slot (' + left + ' left)" onclick="send({op:\'cast\', index:' + i + ', level:' + at + conc + '})">Cast</button>';
  return pool ? h + ' ' + freeBtn('Free') : h;
}
function toggleSpell(id) { if (open.has(id)) open.delete(id); else open.add(id); render(); }
// Manage spells, D&D Beyond style: a side panel with the slots, then per class the spells on the sheet
// (prepared / known / spellbook, with Unprepare) and, for prepared casters and Wizards, the class list in
// both editions (2014 spells tagged Legacy, with a 2014 / 2024 / Both filter) to Prepare or copy into a
// spellbook. Cantrips and a known caster's spells change only on a level-up (#364).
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
// The feature that explains an attack with no item or reference text (core featureForAttack): the same name, the
// name before ":" or "(" ("Channel Divinity: Turn Undead"), a feature named "<attack>: ...", else one whose text
// mentions it.
function featureForAttack(c, attack) {
  const low = s => String(s || '').trim().toLowerCase(), name = low(attack), fs = c.features || [];
  if (!name) return null;
  const base = name.split(/[:(]/)[0].trim();
  return fs.find(f => low(f.name) === name) || (base && base !== name && fs.find(f => low(f.name) === base)) ||
         fs.find(f => low(f.name).startsWith(name + ':')) || fs.find(f => String(f.text || '').toLowerCase().includes(name)) || null;
}
function showDetails(kind, name, ed) {
  details = details && details.kind === kind && details.name === name && details.ed === (ed || 0) ? null : {kind, name, ed:ed || 0, at:0};
  if (details) manage = null;
  render();
}
// A spell's details at a slot level (#495): another level's row of the open spell switches the level, its own closes it.
function spellDetailsAt(name, ed, at) {
  if (details && details.kind === 'spell' && details.name === name && details.ed === (ed || 0) && details.at !== at) { details.at = at; render(); return; }
  showDetails('spell', name, ed);
  if (details) { details.at = at; render(); }
}
function closeDetails() { details = null; render(); }
function detailsDrawer(c, d) {
  const k = details.kind, n = details.name;
  const title = k === 'monster' ? n.split('|')[0] : n.replace(/^(Ability|Save|Skill):/, '');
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
      // Level buttons (#495): the dice and Cast follow the picked slot level, like D&D Beyond's.
      const lvls = [];
      if (s.level > 0 && s.upcast) for (let l = s.level; l <= 9; l++) if (l === s.level || hasSlotLevel(c, l)) lvls.push(l);
      const at = lvls.includes(details.at) ? details.at : s.level;
      if (lvls.length > 1)
        h += '<div class="row shown" style="margin-top:8px"><span class="muted small">Cast at</span>' + lvls.map(l => '<button class="' + (l === at ? 'on' : '') + '" onclick="details.at = ' + l + '; render()">' + ORD(l) + '</button>').join('') + '</div>';
      const [hit, eff] = spellBoxes(s, d, at);
      h += '<div class="row" style="margin:6px 0">' + hit + eff + castControl(c, s, i, at) + '</div>';
      if (s.notes) h += '<p><b>Notes:</b> ' + esc(s.notes) + '</p>';
    }
    const t = strip(sheet.spellText[n]) || (s && s.text) || ''; // a homebrew spell: D&D Beyond's own details
    h += t ? md(t) : '<p class="muted">No details available.</p>';
  } else if (k === 'monster') { // a companion's or Wild Shape form's stat block (#360)
    h += md((sheet.statBlocks || {})[n] || '') || '<p class="muted">No stat block available.</p>';
  } else if (k === 'about') {
    for (const x of c.descriptions || []) h += '<h3>' + esc(x.title) + '</h3>' + md(x.text);
  } else if (k === 'feature') {
    const f = c.features.find(x => x.name === n);
    if (f) {
      if (f.source) h += '<div class="muted">' + esc(f.source) + '</div>';
      const r = featureResource(c, f);
      if (r >= 0) h += '<div class="row">' + pips(c.resources[r].max, c.resources[r].used, {op:'resource', index:r}) + '<span class="muted">' + (c.resources[r].shortRest ? 'short rest' : 'long rest') + '</span></div>';
      h += md(f.text);
    }
  } else if (k === 'attack') {
    const a = allAttacks(c).find(x => x.name === n);
    if (a) h += '<p>' + (a.reduction ? 'Reduces the damage taken by <b>' + esc(a.damage) + '</b>' : 'To hit <b>' + esc(a.toHit) + '</b> · Damage <b>' + esc(a.damage) + '</b>' + (a.versatile ? ' / <b>' + esc(a.versatile) + '</b> (two-handed)' : '')) + (a.range ? '<br><span class="muted">Range ' + esc(a.range) + '</span>' : '') + '</p>' +
                (a.notes ? '<p>' + esc(a.notes) + '</p>' : '') +
                (attackMastery(c, a) ? '<p><b>Mastery: ' + attackMastery(c, a) + '.</b> ' + esc(MASTERY_RULES[attackMastery(c, a)]) + '</p>' : '');
    const t = strip((sheet.itemText || {})[n]), f = t ? null : featureForAttack(c, n);
    if (t) h += md(t);
    else if (f) h += '<div class="muted">' + esc(f.name + (f.source ? ' · ' + f.source : '')) + '</div>' + md(f.text || '');
  } else if (k === 'item') {
    const it = (c.items || []).find(x => x.name === n);
    if (it) h += (itemLine(it) ? '<div class="muted"><i>' + esc(itemLine(it)) + '</i></div>' : '') +
                 '<p>Quantity ' + it.quantity + (it.weight ? ' · ' + it.weight + ' lb' : '') + (it.equipped ? ' · equipped' : '') + (it.attuned ? ' · attuned' : '') + '</p>' +
                 (it.properties ? '<p><b>Properties:</b> ' + esc(it.properties) + '</p>' : '') + (it.cost ? '<p><b>Cost:</b> ' + esc(it.cost) + '</p>' : '') +
                 (it.tags ? '<p><b>Tags:</b> ' + esc(it.tags) + '</p>' : '') + (it.homebrew ? '<p class="muted small">Homebrew</p>' : '') +
                 (it.charges > 0 ? '<p>' + itemCharges(it, c.items.indexOf(it)) + '</p>' + (it.chargesNote ? '<p class="muted small">' + esc(it.chargesNote) + '</p>' : '') : '') +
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
    // Only prepared casters and Wizards add spells outside a level-up; cantrips and known spells come with level-ups (#364).
    const learns = kind === 'prepared' || kind === 'spellbook';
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
    // At the prepared limit, Prepare is off until one is unprepared (#363).
    const full = kind !== 'known' && limit != null && count >= limit;
    const prep = action => full ? '<button disabled title="You have ' + count + ' of ' + limit + ' spells prepared: unprepare one first">Prepare</button>'
                                : '<button onclick=\'send(' + arg(action) + ')\'>Prepare</button>';
    h += '<h2 style="margin-top:14px">' + esc(k.name) + '</h2><div class="muted small">' +
         (kind === 'known' ? 'You know a set number of spells: you learn new ones, and may swap one, when you level up.'
           : kind === 'spellbook' ? 'Copy spells into your spellbook, then prepare from it after a long rest.'
           : kind === 'prepared' ? 'Prepare any spell on your class list after a long rest.' : 'You learn new spells when you level up.') +
         (learns && top ? ' Spells up to ' + ORD(top) + ' level.' : '') + ' New cantrips come with level-ups.</div>';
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
      else if (s.level === 0 || !learns) b = '';
      else if (kind === 'spellbook') b = (s.prepared ? '<button class="on un" onclick=\'send(' + arg({op:'prepare', name:s.name, edition:ed, prepared:false}) + ')\'>Unprepare</button>'
                                                    : prep({op:'prepare', name:s.name, edition:ed, prepared:true})) +
                                         '<button class="link muted" title="Remove from the spellbook" onclick=\'send(' + arg(who) + ')\'>×</button>';
      else b = '<button class="on un" onclick=\'send(' + arg(who) + ')\'>Unprepare</button>';
      h += manageRow(c, 'm:' + ed + '|' + s.name, s.name, s.level, ed, b);
    }
    if (!sheetRows.length) h += '<p class="muted small">None yet.</p>';
    h += '</div></details>';
    // The class list.
    if (learns && list.some(([, l]) => l > 0)) {
      const addTitle = kind === 'known' ? 'Learn spells' : kind === 'spellbook' ? 'Add to the spellbook' : 'Prepare spells';
      h += '<details class="msec" ' + (manage.open.has('list:' + k.name) || q ? 'open' : '') + ' ontoggle="this.open ? manage.open.add(\'list:' + esc(k.name) + '\') : manage.open.delete(\'list:' + esc(k.name) + '\')">' +
           '<summary>' + addTitle + ' (' + esc(k.name) + ' list)</summary><div>';
      let level = -1, rows = 0;
      for (const [name, l, ed] of list) {
        if (l === 0 || l > top || !hit(name)) continue;
        if (l !== level) { level = l; h += '<div class="muted small" style="margin-top:8px">' + (l === 0 ? 'CANTRIPS' : ORD(l).toUpperCase() + ' LEVEL') + '</div>'; }
        const s = c.spells.find(x => x.name.toLowerCase() === name.toLowerCase() && spellEd(c, x) === ed);
        const add = (prepared, extra) => ({op:'prepare', name, level:l, source:k.name, edition:ed, prepared, ...extra});
        let b;
        if (s && s.alwaysPrepared) b = '<span class="chip small">Always prepared</span>';
        else if (s) b = kind === 'spellbook' && !s.prepared
          ? prep(add(true))
          : '<button class="on un" onclick=\'send(' + arg(kind === 'spellbook' ? {op:'prepare', name, edition:ed, prepared:false} : {op:'removeSpell', name, edition:ed}) + ')\'>Unprepare</button>';
        else if (kind === 'spellbook') b = '<button onclick=\'send(' + arg(add(false, {spellbook:true})) + ')\' title="Copy it into your spellbook">+ Spellbook</button>';
        else b = prep(add(true));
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
    // Its own spells, then (#495) each lower-level spell that gets stronger with a higher slot, as D&D Beyond lists
    // them: the dice scaled to this level, and Cast spends this level's slot.
    const rows = sorted.filter(x => x[0].level === level);
    if (level > 0 && hasSlotLevel(c, level)) rows.push(...sorted.filter(x => x[0].level > 0 && x[0].level < level && x[0].upcast));
    if (!rows.length) continue;
    h += '<table class="spells"><tr><th>Name</th><th class="wide">Time</th><th class="wide">Range</th><th>Hit / DC</th><th>Effect</th><th class="wide">Notes</th><th></th></tr>';
    for (const [s, i] of rows) {
      const up = s.level < level && s.level > 0, at = up ? level : s.level;
      const id = 'spell:' + s.name, isOpen = !up && open.has(id), text = (sheet.spellText[s.name] || '').replace(/^---[\s\S]*?\n---\s*/, '');
      const [hit, eff] = spellBoxes(s, d, at);
      h += '<tr' + (up ? ' class="upcast"' : '') + '><td><button class="link" onclick=\'spellDetailsAt(' + esc(JSON.stringify(s.name)) + ', ' + spellEd(c, s) + ', ' + at + ')\'>' +
           esc(s.name) + '</button><div class="muted small">' + (up ? '<span title="' + esc(s.higher || 'Stronger with a higher slot') + '">Upcast from ' + ORD(s.level) + '</span>' : esc(s.school || s.source) + (spellEd(c, s) === 2014 && c.edition === 2024 ? ' · Legacy' : '') + spellBadges(s)) + '</div></td>' +
           '<td class="muted small wide fit">' + esc(s.time || '') + '</td><td class="muted small wide fit">' + esc(s.range || '') + '</td><td>' + hit + '</td><td>' + eff + '</td><td class="muted small wide fit">' + esc([(s.duration || '').replace(/^Concentration, up to /, 'C, '), s.notes].filter(Boolean).join(' · ')) + '</td><td>' + castControl(c, s, i, at) + '</td></tr>';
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
