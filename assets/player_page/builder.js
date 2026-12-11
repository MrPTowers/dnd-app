// Player page: editing the sheet, levelling up and the character builder.
// Edit mode: a copy of the sheet that the form changes; Save sends the parts a player may edit.
let editing = null;
const EDIT_KEYS = ['player','species','background','alignment','experience','classes','abilities','abilityOther','abilityOverride','saveProficient','skills','jackOfAllTrades',
  'armorProficiencies','weaponProficiencies','toolProficiencies','languages','senses','resistances','immunities','vulnerabilities','saveNotes','masteries','armorClass','maxHp','speed','initiativeOverride',
  'passivePerceptionOverride','spellcastingAbility','slotsMax','pactSlots','pactLevel','resources','attacks','spells','features','origin'];
function startEdit() { editing = JSON.parse(JSON.stringify(sheet.character)); render(); window.scrollTo(0, 0); }
function editedPart(c) { const e = {}; for (const k of EDIT_KEYS) e[k] = c[k]; return JSON.stringify(e); }
function stopEdit(save) {
  const changed = editedPart(editing) !== editedPart(sheet.character);
  if (save && changed && offlineNow) return showError('You\'re offline: your edits stay here until the connection is back.');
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
  const d = luData() ? dataClass(k.name, sheet.character.edition) : null;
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
// Level up `cls` (a class line's index, -1 for a new class), from Manage character.
async function startLevelUp(cls) {
  const c = sheet.character;
  lvl = {name:c.name, data:null, cls:cls >= 0 && cls < c.classes.length ? cls : cls < 0 ? -1 : c.classes.length ? 0 : -1, newName:'', newHitDie:8, subclass:'',
         hpMode:'', hp:null, rollLabel:'', skip:new Set(), spells:new Set(), filter:'', topLevel:0, slots:null, pactSlots:0, pactLevel:0,
         asi:null, later:false};
  if (mng && mng.data) lvl.data = mng.data.lu; // Manage character has it already
  resetLevelUp();
  render(); window.scrollTo(0, 0);
  if (lvl.data) return;
  try { const r = await fetch('levelup.json', {cache:'no-store'}); const d = await r.json(); if (lvl) lvl.data = d; }
  catch (e) { if (lvl) lvl.data = {classes:[], spells:{}}; }
  if (lvl) { resetLevelUp(); render(); }
}
// The class data from levelup.json: Level up's copy, else Manage character's.
function luData() { return (lvl && lvl.data) || (mng && mng.data && mng.data.lu) || null; }
function dataClass(name, edition) {
  const all = (luData() || {}).classes || [], n = name.trim().toLowerCase();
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
  // Optional class features (Tasha's) of the level: offered unticked, as in Manage character.
  if (data) for (const f of data.features) if (f.level === level && f.optional) features.push({key:'o:' + f.name, name:f.name, from:name + ' ' + level + ' (optional)', text:f.text, optional:true});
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
  for (const f of info.features) if (f.optional) lvl.skip.add(f.key);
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
      '<button class="opt' + (on ? ' on' : '') + '" onclick=\'pickFeat(' + esc(JSON.stringify(f.key)) + ')\'>' + (on ? 'Chosen' : 'Choose') + '</button></div>';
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
      return '<button class="opt' + (on ? ' on' : '') + '"' + (!on && c.abilities[i] + amount > ((c.settings || {}).abilityCap || 20) ? ' disabled' : '') + ' onclick="asiPick(\'' + mode + '\', ' + i + ')">+' + amount + ' ' + ABBR[i] +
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
        '<button class="opt' + (a.featPick === i ? ' on' : '') + '"' + (c.abilities[i] >= g.max ? ' disabled' : '') + ' onclick="lvl.asi.featPick = ' + i + '; render()">+1 ' + ABBR[i] +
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
  if (bld && bld.manage) return; // Manage character's draft isn't a build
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
  const n = bldReg.push({id, title, options, count, owner:bld}) - 1;
  // Manage's D&D Beyond style trait cards (#377): a collapsible card with the choice count and what's picked.
  if (bld.cards) {
    if (bld.hide && bld.hide.includes(id)) return ''; // the subrace: changing it is Change Species
    const done = have.length >= count, key = 'pick:' + id, open = key in bld.cards ? bld.cards[key] : !done;
    let h = '<details class="tcard"' + (open ? ' open' : '') + ' ontoggle=\'bldCardToggle(' + n + ', ' + esc(JSON.stringify(key)) + ', this.open)\'><summary><span class="grow fit">' + esc(title) +
      (have.length ? ' <span class="muted small">' + esc(have.map(v => (options.find(o => o[0] === v) || [v, v])[1]).join(', ')) + '</span>' : '') + '</span>' +
      '<span class="chip small' + (done ? '' : ' todo') + '">' + count + (count === 1 ? ' Choice' : ' Choices') + '</span></summary><div>' + (note ? '<div class="muted small">' + esc(note) + '</div>' : '');
    if (options.length > 15) { // a long list is a dropdown per choice, like D&D Beyond's
      for (let slot = 0; slot < count; slot++) {
        h += '<select class="tsel" onchange="bldSelect(' + n + ', ' + slot + ', this.value)"><option value="">- Choose an option -</option>' +
             options.map(([v, label], k) => '<option value="' + k + '"' + (have[slot] === v ? ' selected' : '') + '>' + esc(label) + '</option>').join('') + '</select>';
      }
    } else options.forEach(([v, label], k) => { h += '<button class="opt' + (have.includes(v) ? ' on' : '') + '" onclick="bldToggle(' + n + ', ' + k + ')">' + esc(label) + '</button>'; });
    return h + '</div></details>';
  }
  let h = '<div class="pickbox"><div class="small"><b>' + esc(title) + '</b> <span class="muted">' +
    (count > 1 ? 'choose ' + count + ' (' + have.length + ' / ' + count + ')' : 'choose 1') + '</span>' + (note ? ' <span class="muted">' + esc(note) + '</span>' : '') + '</div>';
  options.forEach(([v, label], k) => {
    const on = have.includes(v);
    h += '<button class="opt' + (on ? ' on' : '') + '" onclick="bldToggle(' + n + ', ' + k + ')">' + esc(label) + '</button>';
  });
  return h + '</div>';
}
function bldCardToggle(n, key, open) { const box = bldReg[n]; if (box && box.owner && box.owner.cards) box.owner.cards[key] = open; }
function bldToggle(n, k) {
  const box = bldReg[n]; if (!box || !bld) return;
  const owner = box.owner || bld, d = owner.draft, v = box.options[k][0], before = JSON.parse(JSON.stringify(d.picks));
  let have = (d.picks[box.id] || []).filter(x => box.options.some(o => o[0] === x));
  if (have.includes(v)) have = have.filter(x => x !== v);
  else have = (box.count === 1 ? [] : have).concat([v]).slice(-box.count);
  bldCommit(owner, box, have, before);
}
function bldCommit(owner, box, have, before) {
  owner.draft.picks[box.id] = have;
  if (owner.onPick) return owner.onPick(before); // Manage's current species: applies at once (#377)
  builderSave(); render();
}
function bldSelect(n, slot, k) {
  const box = bldReg[n]; if (!box) return;
  const owner = box.owner || bld, d = owner.draft, before = JSON.parse(JSON.stringify(d.picks));
  const have = (d.picks[box.id] || []).filter(x => box.options.some(o => o[0] === x)).slice();
  const v = k === '' ? null : box.options[+k][0];
  if (v && have.includes(v) && have.indexOf(v) !== slot) return render(); // picked in another slot
  if (v) have[slot] = v; else have.splice(slot, 1);
  bldCommit(owner, box, have.filter(Boolean).slice(0, box.count), before);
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
    // Monk weapons (Martial Arts): Dexterity instead of Strength and the Martial Arts die when it's bigger (#366).
    const monk = (ci.k || {}).name === 'Monk' && t === 'M' &&
      (c.edition === 2024 ? x.weaponCategory === 'simple' || props.includes('L')
                           : (x.weaponCategory === 'simple' && !props.includes('2H') && !props.includes('H')) || x.name === 'Shortsword');
    const ability = t === 'R' ? 1 : props.includes('F') || monk ? (mod(1) > mod(0) ? 1 : 0) : 0;
    const maDie = c.edition === 2024 ? 6 : 4, die = /^1d(\d+)$/.exec(x.dmg1);
    const dmg = monk && die && +die[1] < maDie ? '1d' + maDie : x.dmg1;
    const proficient = profs.includes((x.weaponCategory || '') ) || profs.some(w => w.startsWith(x.weaponCategory || '-')) || profs.some(w => w.replace(/s$/, '') === x.name.toLowerCase());
    const hit = mod(ability) + (proficient ? prof : 0), m = mod(ability);
    attacks.push({name:x.name, toHit:(hit >= 0 ? '+' : '') + hit, damage:dmg + (m ? (m > 0 ? '+' : '') + m : '') + ' ' + (DMG[x.dmgType] || ''),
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
  // What the species and background gave, so Manage character can change them later.
  out.origin = {};
  if (si.e) out.origin.species = originRecord(si, out.species);
  if (bi.e) out.origin.background = originRecord(bi, out.background);
  out.origin.base = base; out.origin.method = builderMethod(c);
  if (out.origin.method === 'roll') out.origin.rolls = builderRolls(c).slice();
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
  featNumbers(null, out); // Tough, Mobile / Speedy (#372)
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
  if (offlineNow) return showError('You\'re offline: the level up waits here until the connection is back.');
  const info = levelUpInfo();
  if (levelUpReady(info)) return;
  if (lvl.snapshot !== false) await send({op:'snapshot', label:'Before level ' + (info.c.classes.reduce((n, k) => n + k.level, 0) + 1), manage:true});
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
  const hpBefore = c.maxHp;
  featNumbers(info.c, c); // Tough: 2 more per level (and 2 per level when it's the new feat), Mobile / Speedy (#372)
  const gain = lvl.hp + Math.max(0, conGain) + Math.max(0, c.maxHp - hpBefore);
  const e = JSON.parse(editedPart(c));
  for (const k of Object.keys(e.skills)) if (!e.skills[k]) delete e.skills[k];
  lvl = null; render(); window.scrollTo(0, 0);
  await send({op:'edit', character:e});
  send({op:'heal', amount:gain});
}
