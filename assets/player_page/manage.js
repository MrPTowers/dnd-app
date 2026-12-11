// Player page: Manage character (#352), like D&D Beyond's manage view. Sections across the top (Class for now);
// every change applies at once: a snapshot first ("Before <change>"), then one edit, which the DM sees under
// Player changes and can undo. Level up is one action inside it (builder.js, levelUpForm).
let mng = null; // {name, data:{lu, b}, sec, open:Set, down:{ci, hp} while a level down is being confirmed}
async function startManage() {
  mng = {name:sheet.character.name, data:null, sec:'class', open:new Set()};
  render(); window.scrollTo(0, 0);
  const get = async f => { try { const r = await fetch(f, {cache:'no-store'}); if (r.ok) return await r.json(); } catch (e) {} return null; };
  const [lu, b] = await Promise.all([get('levelup.json'), get('builder.json')]);
  if (mng) { mng.data = {lu:lu || {classes:[], spells:{}, feats:{}}, b:b || {}}; render(); }
}
function mngLevelUp(cls) { startLevelUp(cls); }
// Applies a change to a copy of the sheet: snapshot, then the edit. The copy shows right away.
async function mngApply(label, change) {
  if (offlineNow) return showError('You\'re offline: changes are off until the connection is back.');
  const c = JSON.parse(JSON.stringify(sheet.character));
  if (change(c) === false) return;
  featNumbers(sheet.character, c); // Tough, Mobile / Speedy taken, dropped or a level changed (#372)
  if (mng) mng.ab = null; // the abilities section starts again from the new sheet
  const e = JSON.parse(editedPart(c));
  for (const k of Object.keys(e.skills)) if (!e.skills[k]) delete e.skills[k];
  Object.assign(sheet.character, JSON.parse(editedPart(c)));
  render();
  await send({op:'snapshot', label:('Before ' + label).slice(0, 80), manage:true});
  await send({op:'edit', character:e});
}
function mngToggle(key, open) { if (!mng) return; if (open) mng.open.add(key); else mng.open.delete(key); }
function mngDetails(key, summary, body) {
  return '<details' + (mng.open.has(key) ? ' open' : '') + ' ontoggle=\'mngToggle(' + esc(JSON.stringify(key)) + ', this.open)\'><summary>' + summary +
    '</summary><div class="small">' + body + '</div></details>';
}
const low = s => String(s || '').trim().toLowerCase();
// The subclass a class line names in the data: the exact name first, else one name containing the other.
function mngSub(data, name) {
  const n = low(name);
  if (!data || !n) return null;
  return data.subclasses.find(x => low(x.name) === n) || data.subclasses.find(x => low(x.name).includes(n) || n.includes(low(x.name))) || null;
}
// Optional features (invocations, metamagic, maneuvers...) of these types, this edition's version of each name.
function mngPool(c, types, level) {
  const by = new Map();
  for (const o of (mng.data.b.optional || [])) {
    if (!(o.types || []).some(t => types.includes(t))) continue;
    if ((o.pre || []).some(p => p.level && (p.level.level || p.level) > level)) continue;
    const have = by.get(low(o.name));
    if (!have || (o.edition === c.edition && have.edition !== c.edition)) by.set(low(o.name), o);
  }
  return [...by.values()].sort((a, b) => a.name.localeCompare(b.name));
}
// A sheet feature that is one of these options: "Agonizing Blast", or the builder's "Eldritch Invocation: Agonizing Blast".
function mngPickName(f, names) {
  const n = low(f.name);
  if (names.has(n)) return n;
  const colon = n.indexOf(': ');
  return colon > 0 && names.has(n.slice(colon + 2)) ? n.slice(colon + 2) : '';
}
// A class line's choice groups: optional feature picks of the class and its subclass, and feat picks (2024
// fighting styles), each with how many it allows now, its options and the sheet's features that are picks.
function mngGroups(c, k, data, sub) {
  const out = [], st = data.start || {};
  const add = (p, pool, kind) => {
    const n = progressionAt(p.progression, k.level);
    if (!n || !pool.length) return;
    const names = new Set(pool.map(o => low(o.name)));
    const chosen = [];
    c.features.forEach((f, i) => { const m = mngPickName(f, names); if (m && !chosen.some(x => x.key === m)) chosen.push({i, key:m}); });
    out.push({name:p.name, single:p.name.replace(/s$/, ''), n, pool, chosen, kind});
  };
  for (const p of (st.optionalfeatureProgression || []).concat((sub && sub.options) || [])) add(p, mngPool(c, p.featureType || [], k.level), 'opt');
  for (const p of st.featProgression || []) {
    const feats = ((mng.data.lu.feats || {})[c.edition] || []).filter(f => (p.category || []).includes(String((f.raw || {}).category || f.category || '')));
    add(p, feats, 'feat');
  }
  return out;
}
// Picks one option for a group's slot `at` (replacing what was there), or removes it ('').
function mngPick(ci, gi, at, value) {
  const c = sheet.character, k = c.classes[ci], data = dataClass(k.name, c.edition), g = mngGroups(c, k, data, mngSub(data, k.subclass))[gi];
  if (!g) return;
  const old = g.chosen[at], o = value ? g.pool.find(x => low(x.name) === value) : null;
  const label = o ? g.single + ' ' + o.name : g.single + ' ' + (old ? c.features[old.i].name : '');
  mngApply(label, ch => {
    const feature = o ? (g.kind === 'feat' ? {name:o.name, source:'Feat', text:o.text || ''} : {name:g.single + ': ' + o.name, source:k.name, text:o.text || ''}) : null;
    if (old && feature) ch.features[old.i] = feature;
    else if (old) ch.features.splice(old.i, 1);
    else if (feature) ch.features.push(feature);
    else return false;
  });
}
// Swaps the subclass: the old one's features, picks, resources and spells go, the new one's features come in.
function mngSetSubclass(ci, key) {
  const c = sheet.character, k = c.classes[ci], data = dataClass(k.name, c.edition);
  if (!data) return;
  const old = mngSub(data, k.subclass), sub = data.subclasses.find(x => x.name + '|' + x.source === key) || null;
  if (old && !confirm('Change ' + k.name + ' subclass from ' + old.name + ' to ' + (sub ? sub.name : 'none') + '? ' + old.name + '\'s features go.')) { render(); return; }
  mngApply('subclass ' + (sub ? sub.name : 'none'), ch => {
    const kk = ch.classes[ci];
    const casterBefore = casterKind(kk);
    if (old) {
      const gone = new Set(old.features.map(f => low(f.name)));
      const res = new Set(old.features.filter(f => f.resource).map(f => low(f.resource.name || f.name)));
      const oldPicks = new Set();
      for (const g of mngGroups(ch, kk, Object.assign({}, data, {start:{}}), old)) for (const x of g.chosen) oldPicks.add(x.i);
      ch.features = ch.features.filter((f, i) => !gone.has(low(f.name)) && !oldPicks.has(i));
      ch.resources = ch.resources.filter(r => !res.has(low(r.name)));
      const keep = new Set(((sub && sub.spells) || []).map(x => low(x.name)));
      const spells = new Set((old.spells || []).map(x => low(x.name)));
      ch.spells = ch.spells.filter(s => !(s.alwaysPrepared && spells.has(low(s.name)) && !keep.has(low(s.name))));
    }
    kk.subclass = sub ? sub.name : '';
    if (sub) for (const f of sub.features) {
      if (f.level > kk.level || f.optional) continue;
      ch.features.push({name:f.name, source:sub.name + ' ' + f.level, text:f.text});
      const r = f.resource;
      if (r && typeof r.uses === 'number' && !ch.resources.some(x => low(x.name) === low(r.name || f.name)))
        ch.resources.push({name:r.name || f.name, max:r.uses, used:0, shortRest:r.rest === 'short'});
    }
    // A casting subclass (Eldritch Knight...) brings or takes spell slots.
    if (casterKind(kk) !== casterBefore) {
      const s = suggestedSlots(ch.classes, ch.edition);
      ch.slotsMax = s.slots;
      if (!s.pact) { ch.pactSlots = 0; ch.pactLevel = 0; }
    }
  });
}
// Ticks or unticks an optional class feature (Tasha's): a feature at its level.
function mngOptional(ci, name, on) {
  const c = sheet.character, k = c.classes[ci], data = dataClass(k.name, c.edition);
  const f = data && data.features.find(x => x.optional && x.name === name);
  if (!f) return;
  mngApply((on ? '' : 'removing ') + 'optional feature ' + f.name, ch => {
    if (on) ch.features.push({name:f.name, source:k.name + ' ' + f.level + ' (optional)', text:f.text});
    else ch.features = ch.features.filter(x => low(x.name) !== low(f.name));
  });
}
function mngClassCard(c, k, ci) {
  const data = dataClass(k.name, c.edition), sub = mngSub(data, k.subclass);
  let h = '<div class="card mng-class"><div class="row"><span class="grow fit mng-title">' + esc(k.name) + ' <span class="muted">Level ' + k.level + '</span></span>' +
    (c.classes.length > 1 || k.level > 1 ? '<button onclick="mngStartDown(' + ci + ')">Level down</button>' : '') +
    '<button class="primary" onclick="mngLevelUp(' + ci + ')">Level up</button></div>';
  if (mng.down && mng.down.ci === ci) h += mngDownPanel(c, ci);
  if (!data) return h + '<p class="muted small">Your DM\'s app has no 5etools data for ' + esc(k.name) + ': change it with Edit sheet.</p></div>';
  // The subclass: chosen from its level on (or already there), changeable.
  if (data.subclasses.length && (k.level >= data.subclassLevel || k.subclass)) {
    h += '<div class="mng-head">Subclass</div><select class="mng-sub" onchange="mngSetSubclass(' + ci + ', this.value)">' + (sub ? '' : '<option value="">' + (k.subclass ? esc(k.subclass) + ' (not in the DM\'s data)' : 'Choose...') + '</option>') +
      data.subclasses.map(x => '<option value="' + esc(x.name + '|' + x.source) + '"' + (sub === x ? ' selected' : '') + '>' + esc(x.name) + ' (' + esc(x.source) + ')</option>').join('') + '</select>';
    if (sub) h += mngDetails('sub:' + ci, '<span class="muted small">' + esc(sub.name) + ' features up to level ' + k.level + '</span>',
      sub.features.filter(f => f.level <= k.level && !f.optional).map(f => '<p><b>' + esc(f.name) + '</b> <span class="muted">level ' + f.level + '</span></p>' + md(f.text || '')).join('') || '<p class="muted">None yet.</p>');
  } else if (data.subclasses.length) h += '<p class="muted small">Subclass at level ' + data.subclassLevel + '.</p>';
  h += mngAsiRows(c, k, ci, data);
  // Class choices (invocations, metamagic, maneuvers, fighting style...), each slot changeable.
  mngGroups(c, k, data, sub).forEach((g, gi) => {
    const over = g.chosen.length > g.n;
    h += '<div class="mng-head">' + esc(g.name) + ' <span class="muted small">' + Math.min(g.chosen.length, g.n) + ' of ' + g.n + ' chosen' + (over ? ', ' + (g.chosen.length - g.n) + ' too many' : '') + '</span></div>';
    const slots = Math.max(g.n, g.chosen.length), taken = new Set(g.chosen.map(x => x.key));
    for (let at = 0; at < slots; at++) {
      const cur = g.chosen[at], f = cur ? c.features[cur.i] : null;
      const opts = g.pool.filter(o => !taken.has(low(o.name)) || (cur && cur.key === low(o.name)));
      h += '<div class="row mng-pick"><select class="grow" onchange="mngPick(' + ci + ', ' + gi + ', ' + at + ', this.value)">' +
        '<option value="">' + (cur ? 'Remove' : 'Choose ' + esc(g.single.toLowerCase()) + '...') + '</option>' +
        opts.map(o => '<option value="' + esc(low(o.name)) + '"' + (cur && cur.key === low(o.name) ? ' selected' : '') + '>' + esc(o.name) + '</option>').join('') + '</select></div>';
      if (f) h += mngDetails('pick:' + ci + ':' + gi + ':' + at, '<span class="muted small">' + esc(f.name) + '</span>', md(f.text || ''));
    }
  });
  // Optional class features, like D&D Beyond's optional feature manager: tick to use.
  const optional = data.features.filter(f => f.optional);
  if (optional.length) {
    h += '<div class="mng-head">Optional class features</div>';
    for (const f of optional) {
      const on = c.features.some(x => low(x.name) === low(f.name)), later = f.level > k.level && !on;
      h += mngDetails('opt:' + ci + ':' + f.name, '<label class="c" onclick="event.stopPropagation()"><input type="checkbox"' + (on ? ' checked' : '') + (later ? ' disabled' : '') +
        ' onchange=\'mngOptional(' + ci + ', ' + esc(JSON.stringify(f.name)) + ', this.checked)\'> ' + esc(f.name) + '</label> <span class="muted small">level ' + f.level +
        (later ? ': offered when you level up' : '') + '</span>', md(f.text || ''));
    }
  }
  return h + '</div>';
}
function manageForm() {
  const c = sheet.character;
  let h = '<div class="editbar row"><h1 class="grow fit">Manage ' + esc(c.name) + '</h1><button onclick="mng = null; bld = null; render(); window.scrollTo(0, 0)">Done</button></div>' +
    '<div class="tabs">' + [['class', 'Class'], ['species', 'Species'], ['background', 'Background'], ['abilities', 'Abilities']].map(([id, label]) => '<button class="' + (mng.sec === id ? 'on' : '') + '" onclick="mng.sec = \'' + id + '\'; render()">' + label + '</button>').join('') + '</div>';
  if (!mng.data) return h + '<p class="muted">Loading the options from your DM\'s app...</p>';
  h += '<p class="muted small">Changes apply at once, with a snapshot first so you (or your DM) can undo them.</p>';
  bldReg = [];
  if (mng.sec === 'species' || mng.sec === 'background') return h + mngOriginSection(c, mng.sec);
  if (mng.sec === 'abilities') return h + mngAbilitiesSection(c);
  if (!mng.data.lu.classes.length) h += '<p class="muted small">Your DM\'s app has no 5etools class data, so only Level up works here.</p>';
  mngBld(c); // the feat choices draw with the builder's pick boxes
  c.classes.forEach((k, i) => { h += mngClassCard(c, k, i); });
  return h + '<div class="row" style="margin-top:12px"><button onclick="mngLevelUp(-1)">' + (c.classes.length ? 'Add a class (multiclass)' : 'Choose a class') + '</button></div>';
}

// ---- Level down (#355), like D&D Beyond: undoes the class's last level. With the snapshot Level up took
// ("Before level N", its class parts sent by the DM's app) when that level is the latest one gained: only what is
// new since and belongs to that level goes, and the exact HP, slots and uses come back. Otherwise it's worked
// out from the class data, and the player says how many hit points the level gave.
const mod = s => Math.floor((s - 10) / 2);
function mngLevelSnapshot(c, ci) {
  const total = c.classes.reduce((n, k) => n + k.level, 0);
  const want = c.classes.map((k, i) => low(k.name) + ' ' + (i === ci ? k.level - 1 : k.level)).filter(x => !/ 0$/.test(x)).sort().join('|');
  const s = (c.snapshots || []).find(x => x.before && x.before.level === total &&
    (x.before.classes || []).map(k => low(k.name) + ' ' + k.level).sort().join('|') === want);
  return s ? s.before : null;
}
// "STR +2, DEX +1" (Level up's ASI text, or a feat's "Chosen: ...") -> the scores it raised.
function mngAsiOf(f) {
  const d = [0, 0, 0, 0, 0, 0];
  const asi = /^(ability score improvement|epic boon)$/i.test(f.name), feat = /^feat, /i.test(f.source || '');
  if (!asi && !feat) return d;
  const text = String(f.text || ''), part = asi ? text.split('\n\n')[0] : (/Chosen: ([^\n]*)/.exec(text) || [])[1] || '';
  for (const m of part.matchAll(/\b(STR|DEX|CON|INT|WIS|CHA) \+(\d+)/g)) d[ABBR.indexOf(m[1])] += +m[2];
  return d;
}
function mngDownPlan(c, ci) {
  const k = c.classes[ci], L = k.level, data = dataClass(k.name, c.edition), sub = mngSub(data, k.subclass);
  const snap = mngLevelSnapshot(c, ci), gone = L <= 1, subGone = !gone && !!k.subclass && !!data && L - 1 < data.subclassLevel;
  const total = c.classes.reduce((n, x) => n + x.level, 0);
  const plan = {ci, k, L, snap, gone, subGone, sub, features:new Set(), spells:new Set(), d:[0, 0, 0, 0, 0, 0], resources:[], notes:[]};
  // The level's features: Level up's sources ("Wizard 5", "Evocation 6", "Feat, Wizard 4") and the data's names.
  const sources = new Set([k.name + ' ' + L, k.name + ' ' + L + ' (optional)', 'Feat, ' + k.name + ' ' + L].map(low));
  if (k.subclass) sources.add(low(k.subclass + ' ' + L));
  if (sub) sources.add(low(sub.name + ' ' + L));
  const names = new Set(['ability score improvement', 'epic boon']), resNames = new Set();
  const levelFeats = data ? data.features.filter(f => f.level === L).concat(sub ? sub.features.filter(f => f.level === L) : []) : [];
  for (const f of levelFeats) { names.add(low(f.name)); if (f.resource) resNames.add(low(f.resource.name || f.name)); }
  const atLevel = s => { const n = String(s || '').match(/\d+/g); return !n || n.includes(String(L)); };
  const inSnap = snap ? new Set((snap.features || []).map(f => low(f.name) + '|' + low(f.source))) : null;
  const classSource = s => { const x = low(s); return [k.name, k.subclass, sub && sub.name, 'feat, ' + k.name].filter(Boolean).some(n => x === low(n) || x.startsWith(low(n) + ' ')); };
  c.features.forEach((f, i) => {
    const mine = sources.has(low(f.source)) || (names.has(low(f.name)) && atLevel(f.source));
    if (gone ? classSource(f.source) || mine : snap ? mine && !inSnap.has(low(f.name) + '|' + low(f.source)) : mine) plan.features.add(i);
  });
  // Below the subclass level the subclass goes, with all its features and spells.
  // The subclass's always-prepared spells that go: all of them with the subclass, else the level's own.
  const subSpells = new Set(((sub && sub.spells) || []).filter(x => subGone || gone || x.level === L).map(x => low(x.name)));
  if (subGone || gone) {
    const subNames = new Set(((sub && sub.features) || []).map(f => low(f.name)));
    c.features.forEach((f, i) => { if (subNames.has(low(f.name))) plan.features.add(i); });
  }
  for (const i of plan.features) { const a = mngAsiOf(c.features[i]); a.forEach((n, j) => { plan.d[j] -= n; }); }
  // A feat taken at this level: its recorded skills, tools, languages and spells (Manage, #358).
  plan.asiRec = ((c.origin || {}).asi || {})[k.name + ' ' + L] || null;
  // Spells: with the snapshot, the ones learned since for this class; the whole class's when it goes.
  const snapSpells = snap ? new Set((snap.spells || []).map(low)) : null;
  const recSpells = new Set(((plan.asiRec || {}).spells || []).map(low));
  c.spells.forEach((s, i) => {
    const forClass = low(s.source) === low(k.name);
    if (s.alwaysPrepared && recSpells.has(low(s.name))) { plan.spells.add(i); return; }
    if (s.alwaysPrepared && subSpells.has(low(s.name))) plan.spells.add(i);
    else if (gone && forClass) plan.spells.add(i);
    else if (snap && forClass && !s.alwaysPrepared && !snapSpells.has(low(s.name))) plan.spells.add(i);
  });
  if (!snap && !gone && casterKind(k) && spellNeeds({data, level:L}).spells + spellNeeds({data, level:L}).cantrips > 0)
    plan.notes.push('Spells you learned at ' + k.name + ' ' + L + ' stay: remove them in Manage spells.');
  // Hit points: the snapshot's difference, else the average; the player can change it.
  const conBefore = mod(c.abilities[2]), conAfter = mod(c.abilities[2] + plan.d[2]);
  const conPart = (conBefore - conAfter) * total;
  // Tough's 2 for the level is taken off by itself (featNumbers, #372), so not counted in the snapshot's difference.
  plan.hp = snap ? Math.max(0, c.maxHp - snap.maxHp - (hasFeat(c, 'Tough') ? 2 : 0)) : Math.max(1, Math.floor(k.hitDie / 2) + 1 + conAfter) + conPart;
  // Limited uses: the snapshot's numbers, else the class table one level down; the level's own ones go.
  const t = (data && data.tables) || {};
  const norm = s => s.toLowerCase().replace(/\bpoints?\b/g, '').replace(/s\b/g, '').replace(/\s+/g, ' ').trim();
  c.resources.forEach((r, i) => {
    const sr = snap ? (snap.resources || []).find(x => low(x.name) === low(r.name)) : null;
    const label = Object.keys(t).find(l => norm(l) === norm(r.name));
    if (snap && sr) { if (sr.max < r.max) plan.resources.push({i, to:sr.max}); return; }
    if (resNames.has(low(r.name)) && (gone || snap || !label)) { plan.resources.push({i, to:0}); return; }
    if (!label) return;
    const n = gone ? 0 : parseInt(t[label][L - 2], 10) || 0;
    if (n < r.max) plan.resources.push({i, to:n});
  });
  // Spell slots: the snapshot's, else the multiclass table without this level (a caster class only).
  const classes = c.classes.map((x, i) => Object.assign({}, x, i === ci ? {level:L - 1, subclass:subGone ? '' : x.subclass} : {})).filter(x => x.level > 0);
  if (snap) plan.slots = {slots:snap.slotsMax, pactSlots:snap.pactSlots, pactLevel:snap.pactLevel};
  else if (casterKind(k)) { const s = suggestedSlots(classes, c.edition); plan.slots = {slots:s.slots, pactSlots:s.pact ? s.pact.slots : 0, pactLevel:s.pact ? s.pact.level : 0}; }
  plan.classes = classes;
  // Class choices over the lower level's count: Manage shows them as too many, to change afterwards.
  if (data && !gone) for (const g of mngGroups(c, k, data, sub)) {
    const n = mngGroups(c, Object.assign({}, k, {level:L - 1}), data, subGone ? null : sub).find(x => x.name === g.name);
    if (g.chosen.length > (n ? n.n : 0)) plan.notes.push(g.name + ': ' + g.chosen.length + ' chosen, ' + (n ? n.n : 0) + ' allowed at level ' + (L - 1) + ': change them below afterwards.');
  }
  if (gone) plan.notes.push('Proficiencies ' + k.name + ' gave stay: change them with Edit sheet.');
  return plan;
}
function mngStartDown(ci) { const p = mngDownPlan(sheet.character, ci); mng.down = {ci, hp:p.hp}; render(); }
function mngDownPanel(c, ci) {
  const tough = hasFeat(c, 'Tough') ? 2 : 0; // taken off by itself (featNumbers, #372)
  const p = mngDownPlan(c, ci), k = p.k;
  let h = '<div class="mng-down"><div class="mng-head">Level down: ' + esc(k.name) + ' ' + p.L + ' → ' + (p.L - 1) + (p.gone ? ' (the class goes)' : '') + '</div>';
  h += '<p class="muted small">' + (p.snap ? 'Worked out from the snapshot taken when you gained this level: what you added since stays.' :
    'Worked out from the class data (no snapshot of this level being gained).') + '</p>';
  const list = (title, items) => items.length ? '<div class="small"><b>' + title + '</b> ' + items.map(x => '<span class="chip">' + esc(x) + '</span>').join('') + '</div>' : '';
  h += list('Features that go:', [...p.features].map(i => c.features[i].name));
  h += list('Spells that go:', [...p.spells].map(i => c.spells[i].name));
  if (p.asiRec) h += list('From its feat:', [...(p.asiRec.skills || []), ...(p.asiRec.tools || []), ...(p.asiRec.languages || [])]);
  if (p.subGone) h += '<div class="small"><b>Subclass:</b> ' + esc(k.subclass) + ' goes (it comes at level ' + dataClass(k.name, c.edition).subclassLevel + ').</div>';
  const asi = asiText(p.d.map(n => -n));
  if (asi) h += '<div class="small"><b>Ability scores back:</b> ' + esc(asi.replace(/\+/g, '−')) + '</div>';
  h += list('Uses:', p.resources.map(r => c.resources[r.i].name + (r.to ? ' ' + c.resources[r.i].max + ' → ' + r.to : ' (goes)')));
  if (p.slots && p.slots.slots.join() !== c.slotsMax.join()) h += '<div class="small"><b>Spell slots:</b> ' + esc(c.slotsMax.filter(n => n).join('/') || 'none') + ' → ' + esc(p.slots.slots.filter(n => n).join('/') || 'none') + '</div>';
  h += '<div class="row small" style="margin-top:6px"><span>Max HP to take away</span><input type="number" min="0" style="width:5em" value="' + mng.down.hp + '" oninput="mng.down.hp = Math.max(0, parseInt(this.value, 10) || 0); document.getElementById(\'mngHp\').textContent = Math.max(1, sheet.character.maxHp - mng.down.hp' + (tough ? ' - 2' : '') + ')">' +
    '<span class="muted">' + (p.snap ? 'from the snapshot' : 'average d' + k.hitDie + ' + CON') + ': max HP ' + c.maxHp + ' → <span id="mngHp">' + Math.max(1, c.maxHp - mng.down.hp - tough) + '</span>' + (tough ? ' (Tough: 2 more)' : '') + '</span></div>';
  for (const n of p.notes) h += '<p class="muted small">' + esc(n) + '</p>';
  return h + '<div class="row" style="margin-top:8px"><span class="grow"></span><button onclick="mng.down = null; render()">Cancel</button><button class="primary" onclick="mngLevelDown(' + ci + ')">Level down</button></div></div>';
}
function mngLevelDown(ci) {
  const c0 = sheet.character, p = mngDownPlan(c0, ci), hp = mng.down ? mng.down.hp : p.hp;
  mng.down = null;
  mngApply('level down: ' + p.k.name + ' ' + p.L, c => {
    c.abilities = c.abilities.map((s, i) => s + p.d[i]);
    c.maxHp = Math.max(1, c.maxHp - hp);
    for (const r of p.resources) c.resources[r.i] = r.to > 0 ? Object.assign({}, c.resources[r.i], {max:r.to, used:Math.min(c.resources[r.i].used, r.to)}) : null;
    c.resources = c.resources.filter(Boolean);
    c.features = c.features.filter((f, i) => !p.features.has(i));
    c.spells = c.spells.filter((s, i) => !p.spells.has(i));
    if (p.asiRec) {
      for (const s of p.asiRec.skills || []) delete c.skills[skillName(s)];
      c.toolProficiencies = c.toolProficiencies.filter(v => !(p.asiRec.tools || []).some(x => low(x) === low(v)));
      c.languages = c.languages.filter(v => !(p.asiRec.languages || []).some(x => low(x) === low(v)));
      if (c.origin && c.origin.asi) delete c.origin.asi[p.k.name + ' ' + p.L];
    }
    if (p.slots) { c.slotsMax = p.slots.slots.slice(); c.pactSlots = p.slots.pactSlots; c.pactLevel = p.slots.pactLevel; }
    const k = c.classes[ci];
    if (p.gone) c.classes.splice(ci, 1);
    else { k.level = p.L - 1; k.hitDiceUsed = Math.min(k.hitDiceUsed || 0, k.level); if (p.subGone) k.subclass = ''; }
  });
}

// ---- Species and background (#356), like the builder's steps. The builder's own code draws the choices: while
// Manage is open `bld` is Manage's draft (flagged `manage`, so it isn't saved as a build draft) and `bldData` its data.
// What the old one gave goes: the character's origin record when it names it (the builder, Manage and the D&D
// Beyond import fill it), else only what the data says it always gives (its traits, fixed proficiencies, bonus).
const uniqLow = l => { const seen = new Set(); return l.filter(x => x && !seen.has(low(x)) && seen.add(low(x))); };
// What a builder species or background step gives, as an origin record.
function originRecord(info, name) {
  const fc = info.featChoices || {}, bonus = {};
  for (const src of [info.bonus || {}, fc.bonus || {}]) for (const k of KEYS) if (src[k]) bonus[k] = (bonus[k] || 0) + src[k];
  const rec = {name, skills:uniqLow([...(info.skills || []), ...(fc.skills || [])].map(skillName)), tools:uniqLow([...(info.tools || []), ...(fc.tools || [])]),
    languages:uniqLow([...(info.languages || []), ...(fc.languages || [])]), weapons:uniqLow(info.weapons || []), bonus,
    features:(info.traits || info.features || []).map(f => f.name), feat:info.feat ? info.feat.name : '',
    spells:[...(info.spells || []), ...(fc.spells || [])].map(s => s.name)};
  if (info.speed !== undefined) { rec.speed = info.speed; rec.darkvision = info.darkvision || 0; }
  return rec;
}
function mngBld(c) {
  if (!mng.bld) mng.bld = {name:c.name, manage:true, step:'', draft:{species:'', background:'', picks:{}}, open:{}, q:{}};
  bld = mng.bld;
  if (!bldData || bldData.loading) bldData = mng.data;
}
// The data entry a sheet's species or background names: "Elf (High)" is also "High Elf".
function mngFindOrigin(c, kind, name) {
  const all = kind === 'species' ? (mng.data.b.species || {})[c.edition] || [] : (mng.data.b.backgrounds || {})[c.edition] || [];
  const n = low(name), swap = e => { const m = /^(.*) \((.*)\)$/.exec(e.name); return m ? low(m[2] + ' ' + m[1]) : ''; };
  const e = n ? all.find(x => low(x.name) === n) || all.find(x => swap(x) === n) : null;
  if (!e || !e.parent) return e ? {e, sub:null} : null;
  const parent = all.find(x => !x.parent && x.name === e.parent && x.source === (e.raw || {})._parentSource) || all.find(x => !x.parent && x.name === e.parent);
  return parent ? {e:parent, sub:e} : {e, sub:null};
}
// Runs the builder's step for a draft (without drawing its choices).
function mngStepInfo(c, kind, draft) {
  const keep = bld.draft, n = bldReg.length;
  bld.draft = draft;
  const info = kind === 'species' ? speciesInfo(c) : backgroundInfo(c);
  bld.draft = keep; bldReg.length = n;
  return info;
}
// What the current species or background gave: its record, else the data's fixed grants (and its traits by source).
function mngOldGrants(c, kind) {
  const name = c[kind], rec = ((c.origin || {})[kind]);
  if (rec && low(rec.name) === low(name)) return {rec, recorded:true};
  const found = name ? mngFindOrigin(c, kind, name) : null;
  if (!found) return {rec:{name, skills:[], tools:[], languages:[], weapons:[], bonus:{}, features:[], feat:'', spells:[]}, recorded:false, unknown:!!name};
  const picks = found.sub ? {'species.sub':[keyOf(found.sub)]} : {};
  const info = mngStepInfo(c, kind, {species:kind === 'species' ? keyOf(found.e) : '', background:kind === 'background' ? keyOf(found.e) : '', picks});
  return {rec:originRecord(info, name), recorded:false};
}
// The change as a list of what goes and what comes (for the summary), and the new sheet.
function mngOriginChange(c, kind, info, newName, oldRec) {
  const old = oldRec || mngOldGrants(c, kind).rec, add = originRecord(info, newName);
  const other = (c.origin || {})[kind === 'species' ? 'background' : 'species'] || {};
  const otherHas = (field, v) => (other[field] || []).some(x => low(x) === low(v));
  const ch = JSON.parse(JSON.stringify(c)), oldName = low(c[kind]);
  for (const s of old.skills) if (!otherHas('skills', s)) delete ch.skills[skillName(s)];
  for (const [field, key] of [['tools', 'toolProficiencies'], ['languages', 'languages'], ['weapons', 'weaponProficiencies']])
    ch[key] = ch[key].filter(v => !(old[field] || []).some(x => low(x) === low(v)) || otherHas(field, v));
  KEYS.forEach((k, i) => { ch.abilities[i] -= (old.bonus || {})[k] || 0; });
  const oldFeatures = new Set((old.features || []).map(low));
  // Traits come back with their data source ("Human (Variant)"), which can differ from the sheet's name for it.
  const traitSources = new Set((info.traits || info.features || []).map(f => low(f.source || newName)));
  ch.features = ch.features.filter(f => !(low(f.source) === oldName || (oldFeatures.has(low(f.name)) && (low(f.source) === low(old.name) || traitSources.has(low(f.source)))) ||
    (old.feat && low(f.name) === low(old.feat) && /^feat/i.test(f.source || ''))));
  const oldSpells = new Set((old.spells || []).map(low));
  ch.spells = ch.spells.filter(s => !(s.alwaysPrepared && oldSpells.has(low(s.name))));
  // The new one's grants.
  ch[kind] = newName;
  for (const s of add.skills) if (!ch.skills[s]) ch.skills[s] = 1;
  for (const [field, key] of [['tools', 'toolProficiencies'], ['languages', 'languages'], ['weapons', 'weaponProficiencies']]) ch[key] = uniqLow(ch[key].concat(add[field]));
  const cap = (c.settings || {}).abilityCap || 20;
  KEYS.forEach((k, i) => { if (add.bonus[k]) ch.abilities[i] = Math.min(Math.max(cap, c.abilities[i]), ch.abilities[i] + add.bonus[k]); });
  for (const f of info.traits || info.features || []) ch.features.push({name:f.name, source:f.source || newName, text:f.text || ''});
  if (info.feat) ch.features.push({name:info.feat.name, source:'Feat', text:info.feat.text || ''});
  for (const s of [...(info.spells || []), ...((info.featChoices || {}).spells || [])])
    if (!ch.spells.some(x => low(x.name) === low(s.name)))
      ch.spells.push({name:s.name, level:s.level, prepared:true, alwaysPrepared:true, source:s.source || newName, notes:'', uses:s.level > 0 && s.uses ? s.uses : 0, used:0, shortRest:false, resource:''});
  if (kind === 'species') {
    // Speed bonuses on top of the species' (Mobile, Speedy) stay.
    const extra = old.speed ? c.speed - old.speed : hasFeat(c, 'Mobile') || hasFeat(c, 'Speedy') ? 10 : 0;
    ch.speed = add.speed ? add.speed + Math.max(0, extra) : ch.speed;
    if (old.darkvision || add.darkvision) ch.senses = ch.senses.filter(s => !/^darkvision\b/i.test(s));
    if (add.darkvision) ch.senses.push('Darkvision ' + add.darkvision + ' ft.');
  }
  ch.origin = Object.assign({}, c.origin || {}, {[kind]:add});
  return {old, add, ch};
}
// ---- The current species, like D&D Beyond's page (#377): a picture, the name and a short description, then its
// traits as cards; a choice's card shows its count and picks, and changing a pick applies at once. The picks are
// filled in from the sheet: its origin record when it names this species, else what the sheet has.
// A background the data doesn't have (#378) is a custom one, like D&D Beyond's: any 2 skills and 2 tools or
// languages, and its feature from the sheet.
function mngCustomBgInfo(c) {
  const ed = c.edition === 2024 ? 2024 : 2014, rec = (c.origin || {}).background, recorded = rec && low(rec.name) === low(c.background);
  const out = {e:bld.e, html:'', skills:[], tools:[], languages:[], bonus:{}, feat:null, featChoices:null, features:[]};
  out.html += pickBox('background.cskills', 'Skill Proficiencies', SKILLS.map(s => [s[0], s[0]]), 2);
  const langs = LANGS[ed][0].concat(LANGS[ed][1]), tools = anyOf('tool', '', c);
  out.html += pickBox('background.ctl', 'Tool or Language Proficiencies', [...langs.map(l => [l, l + ' (language)']), ...tools.map(t => [t, t + ' (tool)'])], 2);
  out.skills = picked('background.cskills');
  for (const v of picked('background.ctl')) (langs.includes(v) ? out.languages : out.tools).push(v);
  const names = recorded ? (rec.features || []).map(low) : null;
  out.features = c.features.filter(f => low(f.source) === low(c.background) || (names && names.includes(low(f.name)) && !/^feat/i.test(f.source || '')))
                  .map(f => ({name:f.name, source:f.source || c.background, text:f.text || ''}));
  return out;
}
const mngStepOf = (c, cur) => cur.custom ? mngCustomBgInfo(c) : cur.kind === 'species' ? speciesInfo(c) : backgroundInfo(c);
function mngCurrentDraft(c, kind) {
  let found = c[kind] ? mngFindOrigin(c, kind, c[kind]) : null, custom = false;
  if (!found && kind === 'background' && c.background) { found = {e:{name:c.background, source:'Custom', text:'', facts:[], raw:{}}, sub:null}; custom = true; }
  if (!found) return null;
  const rec = (c.origin || {})[kind], recorded = !!(rec && low(rec.name) === low(c[kind]));
  const have = new Set(), add = v => { if (v) have.add(low(v)); };
  if (recorded) {
    [...(rec.skills || []), ...(rec.tools || []), ...(rec.languages || []), ...(rec.weapons || []), ...(rec.spells || []), rec.feat].forEach(add);
    for (const k of KEYS) if ((rec.bonus || {})[k]) add(k);
  } else {
    Object.keys(c.skills || {}).filter(k => c.skills[k]).forEach(add);
    [...c.toolProficiencies, ...c.languages, ...c.weaponProficiencies].forEach(add);
    c.spells.forEach(s => add(s.name));
    c.features.filter(f => /^feat/i.test(f.source || '')).forEach(f => add(f.name));
  }
  const draft = {species:kind === 'species' ? keyOf(found.e) : '', background:kind === 'background' ? keyOf(found.e) : '',
                 picks:found.sub ? {[kind + '.sub']:[keyOf(found.sub)]} : {}};
  const cur = {name:c.name, manage:true, step:'', draft, open:{}, q:{}, kind, recorded, e:found.e, sub:found.sub, hide:[kind + '.sub'], custom,
               cards:mng.cards = mng.cards || {}};
  const keep = bld, step = () => mngStepOf(c, cur);
  bld = cur;
  // What the step always gives isn't a pick (Common for a species that adds one more language).
  const start0 = bldReg.length, fixed = step();
  bldReg.length = start0;
  const fixedSet = new Set([...fixed.skills, ...fixed.tools, ...fixed.languages, ...(fixed.weapons || [])].map(low));
  for (let round = 0; round < 4; round++) { // a subrace or feat brings more boxes
    const start = bldReg.length;
    step();
    let changed = false;
    for (const box of bldReg.slice(start)) {
      if (!box.options || !box.count || (draft.picks[box.id] || []).length) continue;
      const hit = ([v, label]) => [v, label, String(v).split('|')[0]].some(x => have.has(low(x)) && !fixedSet.has(low(x)));
      const hits = box.options.filter(hit).map(o => o[0]).slice(0, box.count);
      if (hits.length) { draft.picks[box.id] = hits; changed = true; }
    }
    bldReg.length = start;
    if (!changed) break;
  }
  bld = keep;
  return cur;
}
// A pick changed in a trait card: the old picks' grants go, the new ones' come, at once.
function mngCurrentPicked(kind, before) {
  const c = sheet.character, cur = mng.cur, after = cur.draft.picks, keep = bld;
  const step = () => mngStepOf(c, cur);
  bld = cur;
  cur.draft.picks = before; const oldInfo = step();
  cur.draft.picks = after; const newInfo = step();
  bld = keep;
  const {ch} = mngOriginChange(c, kind, newInfo, c[kind], originRecord(oldInfo, c[kind]));
  mngApply(kind + ' choice', x => { Object.assign(x, JSON.parse(editedPart(ch))); });
}
function mngCurrentView(c, kind) {
  const word = kind === 'species' ? 'Species' : 'Background';
  const cur = mng.cur = mngCurrentDraft(c, kind);
  const initial = esc((c[kind] || '?').trim().charAt(0).toUpperCase());
  let h = '<div class="card mng-class"><div class="ohead"><div class="oicon" aria-hidden="true">' + initial + '</div><div class="grow" style="min-width:0">' +
    '<div class="mng-title fit">' + esc(c[kind] || 'No ' + word.toLowerCase()) + '</div>';
  if (!cur) {
    h += '<p class="muted small">' + (c[kind] ? 'Your DM\'s data doesn\'t have ' + esc(c[kind]) + ', so its traits can\'t be shown here.' : 'Use Change below to pick one.') + '</p></div></div>';
    return h;
  }
  const e = cur.sub || cur.e, text = String(cur.e.text || '').trim();
  const intro = cur.custom ? 'A custom background: pick any two skills and two tools or languages, like D&D Beyond\'s.' : (text.split(/\n#/)[0].split(/\n\s*\n/).find(p => p.trim() && !/^\s*[-|#*]/.test(p)) || '').replace(/\s+/g, ' ').trim();
  const facts = (e.facts || cur.e.facts || []).map(([k, v]) => k + ': ' + v).join(' · ');
  h += (intro ? '<div class="small">' + esc(intro.length > 280 ? intro.slice(0, 277) + '...' : intro) + '</div>' : '') +
       (facts ? '<div class="muted small">' + esc(facts) + '</div>' : '') + '</div></div>';
  const keep = bld;
  bld = cur;
  const info = mngStepOf(c, cur);
  bld = keep;
  cur.onPick = before => mngCurrentPicked(kind, before);
  h += '<div class="mng-head">' + word + ' Traits</div>';
  if (!cur.recorded) h += '<p class="muted small">What you picked isn\'t recorded (imported or made by hand), so the picks below are filled in from your sheet. Check them: changing one swaps it on your sheet.</p>';
  h += info.html;
  // A trait the choice cards already show ("Skills", "Feat") isn't repeated.
  const titles = bldReg.filter(x => x.owner === cur && x.title).map(x => low(x.title));
  for (const t of info.traits || info.features || []) {
    if (titles.some(x => x.startsWith(low(t.name)))) continue;
    const key = 'trait:' + t.name, open = !!cur.cards[key];
    h += mngCard(key, esc(t.name), '<div class="small">' + md(t.text || '') + '</div>');
  }
  if (kind === 'background') h += mngBackgroundCards(c, cur);
  return h + '</div>';
}
function mngCard(key, title, body) {
  const cards = mng.cards = mng.cards || {};
  return '<details class="tcard"' + (cards[key] ? ' open' : '') + ' ontoggle=\'mng.cards[' + esc(JSON.stringify(key)) + '] = this.open\'><summary><span class="grow fit">' + title + '</span></summary><div>' + body + '</div></details>';
}
// The rest of D&D Beyond's background page (#378): the data's suggested characteristics (to read), then the
// character's details as cards, saved as you type (the sheet's Background tab has the same fields).
function mngBackgroundCards(c, cur) {
  let h = '';
  const m = /(?:^|\n)(#+)\s*Suggested Characteristics[^\n]*\n([\s\S]*)/.exec(cur.e.text || '');
  if (m) {
    const end = new RegExp('\\n#{1,' + m[1].length + '}\\s').exec(m[2]), body = end ? m[2].slice(0, end.index) : m[2];
    h += mngCard('bg:suggested', 'Suggested Characteristics', '<div class="small">' + md(body.trim()) + '</div>');
  }
  const d = c.details || {}, input = (label, key) => '<label><span class="muted small">' + label + '</span><input id="bg_' + key + '" value="' + esc(d[key] || '') + '" oninput="bgTyped()" onblur="saveBg()"></label>';
  const area = (label, key, rows, hint) => '<label class="f"><span class="muted small">' + label + '</span><textarea id="bg_' + key + '" style="min-height:' + (rows * 1.6 + 0.8) + 'em" placeholder="' + esc(hint || '') +
    '" oninput="bgTyped()" onblur="saveBg()">' + esc(d[key] || '') + '</textarea></label>';
  h += '<div class="mng-head">Characteristics</div>';
  h += mngCard('bg:details', 'Character Details', '<div class="bggrid"><label><span class="muted small">Alignment</span><span>' + (esc(c.alignment || '') || '<span class="muted">-</span>') + '</span></label>' +
    input('Faith', 'faith') + input('Lifestyle', 'lifestyle') + '</div>');
  h += mngCard('bg:physical', 'Physical Characteristics', '<div class="bggrid">' + [['Hair','hair'],['Skin','skin'],['Eyes','eyes'],['Height','height'],['Weight','weight'],['Age','age'],['Gender','gender'],['Size','size']].map(([l, k]) => input(l, k)).join('') + '</div>' +
    area('Appearance', 'appearance', 3, 'What others see'));
  h += mngCard('bg:personal', 'Personal Characteristics', BG_LISTS.map(([k, l]) => area(l, k, 2, 'One per line')).join(''));
  h += mngCard('bg:notes', 'Notes', [['Organizations','organizations',2],['Allies','allies',2],['Enemies','enemies',2],['Backstory','backstory',6]].map(([l, k, r]) => area(l, k, r)).join(''));
  return h;
}

function mngOriginSection(c, kind) {
  // The current one like D&D Beyond (#377), with Change below; the list shows after Change.
  if (!(mng.changing || {})[kind]) {
    return mngCurrentView(c, kind) + '<div class="row" style="margin-top:10px"><button onclick="mng.changing = Object.assign({}, mng.changing, {' + kind + ':true}); render()">Change ' +
      (kind === 'species' ? 'Species' : 'Background') + '</button></div>';
  }
  mngBld(c);
  const word = kind === 'species' ? 'Species' : 'Background', list = kind === 'species' ? builderSpecies(c) : builderBackgrounds(c);
  const g = mngOldGrants(c, kind);
  let h = '<div class="card mng-class"><div class="row"><span class="grow fit mng-title">' + esc(c[kind] || 'No ' + word.toLowerCase()) + '</span></div>';
  h += '<p class="muted small">' + (g.recorded ? 'What it gave is recorded, so a change takes all of it back.' : g.unknown ?
    'Your DM\'s data doesn\'t have ' + esc(c[kind]) + ': a change takes back only its traits (features from ' + esc(c[kind]) + '). Remove anything else it gave with Edit sheet.' :
    c[kind] ? 'What it gave isn\'t recorded (imported or made by hand): a change takes back only what ' + esc(c[kind]) + ' always gives, not what you picked for it.' : '') + '</p>';
  h += '<div class="row mng-head"><span class="grow">Change ' + word.toLowerCase() + '</span>' + ('<button class="link" onclick="mng.changing = Object.assign({}, mng.changing, {' + kind + ':false}); bld.draft[\'' + kind + '\'] = \'\'; render()">Back</button>') + '</div>' +
       builderList(kind, list, word.toLowerCase());
  const chosen = bld.draft[kind] && list.find(e => keyOf(e) === bld.draft[kind]);
  if (!chosen) return h + '</div>';
  const info = kind === 'species' ? speciesInfo(c) : backgroundInfo(c);
  const newName = kind === 'species' ? (info.sub ? info.sub.name : info.e.name) : info.e.name;
  h += '<div class="mng-head">' + esc(newName) + '</div>' + bldDetailsCard(chosen, '') + info.html;
  const {old, add} = mngOriginChange(c, kind, info, newName);
  const chips = (title, l) => l.length ? '<div class="small"><b>' + title + '</b> ' + l.map(x => '<span class="chip">' + esc(x) + '</span>').join('') + '</div>' : '';
  const bonusText = b => asiText(KEYS.map(k => b[k] || 0));
  const goes = [...old.skills, ...old.tools, ...old.languages, ...(old.weapons || []), ...old.features, old.feat, ...old.spells].filter(Boolean);
  const comes = [...add.skills, ...add.tools, ...add.languages, ...add.weapons, ...add.features, add.feat, ...add.spells].filter(Boolean);
  h += '<div class="mng-down">' + chips('Goes:', goes.concat(bonusText(old.bonus || {}) ? [bonusText(old.bonus).replace(/\+/g, '−')] : [])) +
    chips('Comes in:', comes.concat(bonusText(add.bonus) ? [bonusText(add.bonus)] : [])) +
    (kind === 'species' && add.speed ? '<div class="small"><b>Speed</b> ' + c.speed + ' → ' + add.speed + ' ft.' + (add.darkvision ? ', darkvision ' + add.darkvision + ' ft.' : '') + '</div>' : '') +
    '<div class="row" style="margin-top:8px"><span class="grow muted small">Hand-added things stay.</span><button onclick="bld.draft[\'' + kind + '\'] = \'\'; render()">Cancel</button>' +
    '<button class="primary" onclick="mngSetOrigin(\'' + kind + '\')">Change to ' + esc(newName) + '</button></div></div>';
  return h + '</div>';
}
function mngSetOrigin(kind) {
  const c = sheet.character, info = kind === 'species' ? speciesInfo(c) : backgroundInfo(c);
  if (!info.e) return;
  const newName = kind === 'species' ? (info.sub ? info.sub.name : info.e.name) : info.e.name;
  const {ch} = mngOriginChange(c, kind, info, newName);
  bld.draft[kind] = '';
  for (const id of Object.keys(bld.draft.picks)) if (id.startsWith(kind + '.')) delete bld.draft.picks[id];
  mng.changing = Object.assign({}, mng.changing, {[kind]:false}); mng.cur = null;
  mngApply(kind + ' ' + newName, x => { Object.assign(x, JSON.parse(editedPart(ch))); });
}

// ---- Ability scores (#357), like D&D Beyond: base scores by the methods the DM allows (character settings), with
// the species, background, improvements (ASIs, feats), other bonuses and items beside each total. The sheet keeps
// totals; the base is the origin record's when it has one, else the total less the known bonuses.
function mngScoreParts(c) {
  const o = c.origin || {}, rec = kind => (o[kind] && low(o[kind].name) === low(c[kind]) ? o[kind].bonus || {} : {});
  const sp = rec('species'), bg = rec('background'), imp = (o.improvements || {}).bonus || {};
  const asi = [0, 0, 0, 0, 0, 0];
  for (const f of c.features) mngAsiOf(f).forEach((n, i) => { asi[i] += n; });
  const now = scoresNow(c), recorded = Array.isArray(o.base) && o.base.length === 6;
  return KEYS.map((k, i) => {
    const p = {species:sp[k] || 0, background:bg[k] || 0, improvements:(imp[k] || 0) + asi[i], items:(c.abilityOverride || [])[i] > 0 ? 0 : now[i] - c.abilities[i] - ((c.abilityOther || [])[i] || 0), total:now[i]};
    const known = p.species + p.background + p.improvements;
    p.base = recorded ? o.base[i] : c.abilities[i] - known;
    p.other = c.abilities[i] - known - p.base;
    return p;
  });
}
function mngAbState(c) {
  if (mng.ab) return mng.ab;
  const o = c.origin || {}, parts = mngScoreParts(c), base = parts.map(p => p.base);
  const methods = ((c.settings || {}).scoreMethods || Object.keys(BUILD_METHODS)).filter(m => BUILD_METHODS[m]);
  const method = methods.includes(o.method) ? o.method : methods.length === 1 ? methods[0] : '';
  const fromPool = pool => { const left = pool.slice(), at = base.map(v => { const k = left.indexOf(v); if (k < 0) return null; left[k] = null; return k; }); return at.every(x => x != null) ? at : []; };
  mng.ab = {method, methods, pb:base.every(v => v >= 8 && v <= 15) ? base.slice() : [8, 8, 8, 8, 8, 8], manual:base.slice(),
            assign:{array:fromPool(ARRAY), roll:Array.isArray(o.rolls) ? fromPool(o.rolls) : []}, rollSent:false};
  return mng.ab;
}
// The rolled set: kept on the character (origin.rolls); a new one comes from the party feed after Roll.
function mngRolls(c) {
  const o = c.origin || {};
  if (Array.isArray(o.rolls) && o.rolls.length === 6) return o.rolls;
  const ab = mng.ab, got = [], dice = [];
  if (!ab.rollSent) return null;
  for (const x of feed) {
    const line = feedLine(x), m = /Ability score roll (\d)\b.*=\s*(\d+)\s*$/.exec(line);
    if (m && line.indexOf(c.name + ': ') >= 0 && !got[+m[1] - 1]) { got[+m[1] - 1] = +m[2]; dice[+m[1] - 1] = (/\[([^\]]*)\]/.exec(line) || [])[1] || ''; }
  }
  if (got.filter(x => x).length === 6 && !ab.saved) { // keep it at once, so it can't be rolled again
    ab.saved = true;
    const e = JSON.parse(editedPart(c));
    e.origin = Object.assign({}, c.origin || {}, {rolls:got, rollDice:dice.map(d => '[' + d + ']')});
    for (const k of Object.keys(e.skills)) if (!e.skills[k]) delete e.skills[k];
    c.origin = e.origin;
    send({op:'edit', character:e});
  }
  return got;
}
function mngRoll() {
  if (!mng.ab || mng.ab.rollSent) return;
  mng.ab.rollSent = true;
  for (let i = 1; i <= 6; i++) send({op:'roll', formula:'4d6kh3', label:'Ability score roll ' + i});
  render();
}
function mngNewBase(c) {
  const ab = mngAbState(c), m = ab.method;
  if (m === 'pointbuy') return ab.pb.slice();
  if (m === 'manual') return ab.manual.slice();
  const pool = m === 'array' ? ARRAY : mngRolls(c) || [], at = ab.assign[m] || [];
  return KEYS.map((_, i) => at[i] != null && pool[at[i]] ? pool[at[i]] : null);
}
function mngAbPb(i, delta) {
  const pb = mng.ab.pb, v = pb[i] + delta, spent = pb.reduce((n, x, k) => n + PB_COST[k === i ? v : x], 0);
  if (v < 8 || v > 15 || spent > 27) return;
  pb[i] = v; render();
}
function mngAbAssign(i, k) {
  const at = mng.ab.assign[mng.ab.method] = mng.ab.assign[mng.ab.method] || [];
  for (let j = 0; j < 6; j++) if (at[j] === k) at[j] = null;
  at[i] = at[i] === k ? null : k; render();
}
// Like D&D Beyond's abilities page (#379): the compact table (kept), the method dropdown with a field per ability
// and its total under it, the rolled dice, the Ability Score Increases card, then each score's calculation, where
// the Other modifier and the Override score can be set (they apply at once).
const ABILITY_NAMES = ['Strength', 'Dexterity', 'Constitution', 'Intelligence', 'Wisdom', 'Charisma'];
function mngItemParts(c, i) {
  const out = {set:0, setFrom:'', bonus:0, bonusFrom:[]};
  const on = (c.effects || []).map(e => [e.name || 'Effect', e]).concat((c.items || []).filter(itemOn).map(it => [it.name, it.effect]));
  for (const [name, e] of on) {
    const set = ((e || {}).abilitySet || [])[i] || 0, bonus = ((e || {}).abilityBonus || [])[i] || 0;
    if (set > out.set) { out.set = set; out.setFrom = name; }
    if (bonus) { out.bonus += bonus; out.bonusFrom.push(name + ' ' + sign(bonus)); }
  }
  return out;
}
// Where each ability's bonus comes from: [label, amount] lists.
function mngBonusSources(c, parts) {
  const o = c.origin || {}, out = KEYS.map(() => []);
  const rec = kind => (o[kind] && low(o[kind].name) === low(c[kind]) ? o[kind].bonus || {} : {});
  KEYS.forEach((k, i) => {
    if (rec('species')[k]) out[i].push([c.species, rec('species')[k]]);
    if (rec('background')[k]) out[i].push([c.background, rec('background')[k]]);
    if (((o.improvements || {}).bonus || {})[k]) out[i].push(['Improvements', o.improvements.bonus[k]]);
  });
  for (const f of c.features) mngAsiOf(f).forEach((n, i) => { if (n) out[i].push([/^feat, /i.test(f.source || '') ? f.name : f.name + ' (' + (f.source || '') + ')', n]); });
  parts.forEach((p, i) => { if (p.other) out[i].push(['Other (on the sheet, not explained here)', p.other]); });
  return out;
}
function mngAbilitiesSection(c) {
  const ab = mngAbState(c), parts = mngScoreParts(c), m = ab.method;
  const sg = n => n ? (n > 0 ? '+' : '−') + Math.abs(n) : '';
  const show = {other:parts.some(p => p.other), items:parts.some(p => p.items)};
  let h = '<div class="card mng-class"><div class="mng-head">Your scores</div><div class="mng-table"><table class="small"><tr><th></th><th>Base</th><th>Species</th><th>Backgr.</th><th>Impr.</th>' +
    (show.other ? '<th title="Bonuses the sheet has that nothing here explains (set by hand or by D&D Beyond)">Other</th>' : '') + (show.items ? '<th>Items</th>' : '') + '<th>Total</th></tr>';
  parts.forEach((p, i) => {
    h += '<tr><td><b>' + ABIL[i] + '</b></td><td>' + p.base + '</td><td>' + sg(p.species) + '</td><td>' + sg(p.background) + '</td><td>' + sg(p.improvements) + '</td>' +
      (show.other ? '<td>' + sg(p.other) + '</td>' : '') + (show.items ? '<td>' + sg(p.items) + '</td>' : '') + '<td><b>' + p.total + '</b> <span class="muted">' + sign(mod(p.total)) + '</span></td></tr>';
  });
  h += '</table></div>';
  if (!Array.isArray((c.origin || {}).base)) h += '<p class="muted small">The base is worked out as the score less the bonuses known here (no record of it yet).</p>';
  // The method, then a field per ability with its total under it.
  h += '<div class="mng-head">Ability Score Method</div>';
  h += '<select class="tsel" ' + (ab.methods.length > 1 ? '' : 'disabled ') + 'onchange="mng.ab.method = this.value; render()">' + (m ? '' : '<option value="">- Choose a method -</option>') +
    ab.methods.map(x => '<option value="' + x + '"' + (m === x ? ' selected' : '') + '>' + esc(BUILD_METHODS[x].replace(/^./, ch => ch.toUpperCase())) + '</option>').join('') + '</select>' +
    (ab.methods.length > 1 ? '' : '<p class="muted small">Your DM\'s rule.</p>');
  if (m) {
    const base = mngNewBase(c);
    const totalOf = i => base[i] == null ? null : (c.abilityOverride || [])[i] > 0 ? c.abilityOverride[i] : Math.max(1, Math.min(30, parts[i].total + base[i] - parts[i].base));
    const cell = (i, field) => '<div class="abcell"><div class="small"><b>' + ABIL[i] + '</b></div>' + field +
      '<div class="small muted">Total <b class="tot">' + (totalOf(i) == null ? '-' : totalOf(i) + ' (' + sign(mod(totalOf(i))) + ')') + '</b></div></div>';
    const fromPool = pool => {
      const at = ab.assign[m] || [];
      return '<div class="abgrid">' + KEYS.map((_, i) => cell(i, '<select onchange="mngAbPick(' + i + ', this.value)"><option value="">-</option>' +
        pool.map((v, k) => '<option value="' + k + '"' + (at[i] === k ? ' selected' : '') + (at.includes(k) && at[i] !== k ? ' disabled' : '') + '>' + v + '</option>').join('') + '</select>')).join('') + '</div>';
    };
    if (m === 'pointbuy') {
      const spent = ab.pb.reduce((n, x) => n + PB_COST[x], 0);
      h += '<p class="small">Points remaining: <b>' + (27 - spent) + ' / 27</b>. Scores go from 8 to 15.</p><div class="abgrid">' + KEYS.map((_, i) => cell(i,
        '<select onchange="mngAbPbSet(' + i + ', +this.value)">' + [8, 9, 10, 11, 12, 13, 14, 15].map(v => '<option value="' + v + '"' + (ab.pb[i] === v ? ' selected' : '') +
          (spent - PB_COST[ab.pb[i]] + PB_COST[v] > 27 ? ' disabled' : '') + '>' + v + ' (' + PB_COST[v] + ' pt' + (PB_COST[v] === 1 ? '' : 's') + ')</option>').join('') + '</select>')).join('') + '</div>';
    } else if (m === 'array') h += fromPool(ARRAY);
    else if (m === 'roll') {
      const rolls = mngRolls(c);
      if (!rolls) h += '<p class="small">Your DM\'s app rolls 4d6 and drops the lowest die, six times, in the party feed. The set is kept: rolling again needs your DM.</p><button class="primary" onclick="mngRoll()">Roll my scores</button>';
      else if (rolls.filter(x => x).length < 6) { h += '<p class="muted small">Rolling... (' + rolls.filter(x => x).length + ' / 6)</p>'; setTimeout(() => { if (mng && mng.sec === 'abilities') render(); }, 1000); }
      else {
        const dice = (c.origin || {}).rollDice || [];
        h += '<div class="rollgroups">' + rolls.map((v, k) => '<div class="rollgroup"><span class="muted small">Roll ' + (k + 1) + '</span>' +
          (dice[k] ? '<span class="dice small">' + esc(dice[k]) + '</span>' : '') + '<b>' + v + '</b></div>').join('') + '</div>' + fromPool(rolls);
      }
    } else if (m === 'manual')
      h += '<p class="small">Type the scores your DM agreed to.</p><div class="abgrid">' + KEYS.map((_, i) => cell(i, '<input type="number" min="3" max="20" value="' + ab.manual[i] +
        '" onchange="mng.ab.manual[' + i + '] = Math.max(3, Math.min(20, parseInt(this.value, 10) || 10)); render()">')).join('') + '</div>';
    const ready = base.every(v => v != null);
    if (ready && base.some((v, i) => v !== parts[i].base)) {
      const totals = c.abilities.map((s, i) => s + base[i] - parts[i].base), hp = (mod(totals[2]) - mod(c.abilities[2])) * c.classes.reduce((n, k) => n + k.level, 0);
      h += '<div class="mng-down small"><b>New scores:</b> ' + KEYS.map((_, i) => ABIL[i] + ' ' + totalOf(i)).join(', ') + (hp ? '. Max HP ' + c.maxHp + ' → ' + Math.max(1, c.maxHp + hp) + ' (CON).' : '') +
        '<div class="row" style="margin-top:8px"><span class="grow"></span><button class="primary" onclick="mngSetBase()">Use these scores</button></div></div>';
    } else if (!ready) h += '<p class="muted small">Give each ability a score to go on.</p>';
  }
  // Where the increases come from.
  const sources = mngBonusSources(c, parts), any = sources.some(l => l.length);
  h += '<div class="mng-head">Bonuses</div>' + mngCard('ab:asi', 'Ability Score Increases', any ? '<table class="small">' + KEYS.map((_, i) => sources[i].length ?
    '<tr><td><b>' + ABIL[i] + '</b></td><td>' + sources[i].map(([from, n]) => sign(n) + ' <span class="muted">' + esc(from) + '</span>').join('<br>') + '</td></tr>' : '').join('') + '</table>' :
    '<p class="muted small">No increases recorded: species, background, ability score improvements and feats show here.</p>');
  // Each score's calculation.
  h += '<div class="mng-head">Score Calculations</div>';
  KEYS.forEach((_, i) => {
    const p = parts[i], it = mngItemParts(c, i), over = (c.abilityOverride || [])[i] || 0, other = (c.abilityOther || [])[i] || 0;
    const bonus = p.species + p.background + p.improvements + p.other;
    const row = (label, value, note) => '<tr><td class="muted">' + label + '</td><td><b>' + value + '</b>' + (note ? ' <span class="muted">' + esc(note) + '</span>' : '') + '</td></tr>';
    const field = (kind, value, lo, hi, hint) => '<input type="number" class="abx" min="' + lo + '" max="' + hi + '" value="' + (value || '') + '" placeholder="' + hint + '" onchange="mngAbExtra(\'' + kind + '\', ' + i + ', this.value)">';
    h += mngCard('ab:calc' + i, '<span>' + esc(ABILITY_NAMES[i]) + '</span> <span class="muted small">' + p.total + ' (' + sign(mod(p.total)) + ')' + (over ? ', overridden' : '') + '</span>',
      '<table class="small abcalc">' + row('Total Score', p.total) + row('Modifier', sign(mod(p.total))) + row('Base Score', p.base) +
      row('Bonus', sign(bonus), sources[i].map(([from, n]) => from + ' ' + sign(n)).join(', ')) +
      row('Set Score', it.set || '-', it.setFrom) + row('Stacking Bonus', it.bonus ? sign(it.bonus) : '-', it.bonusFrom.join(', ')) +
      '<tr><td class="muted">Other Modifier</td><td>' + field('abilityOther', other, -20, 20, '+0') + '</td></tr>' +
      '<tr><td class="muted">Override Score</td><td>' + field('abilityOverride', over, 0, 30, '-') + '</td></tr></table>');
  });
  return h + '</div>';
}
// The Other modifier or Override score of one ability (#379): applies at once, with a snapshot.
function mngAbExtra(kind, i, value) {
  const n = parseInt(value, 10) || 0, v = kind === 'abilityOverride' ? Math.max(0, Math.min(30, n)) : Math.max(-20, Math.min(20, n));
  const c = sheet.character, now = (c[kind] || [0, 0, 0, 0, 0, 0]).slice();
  if (now[i] === v) return;
  now[i] = v;
  mngApply((kind === 'abilityOverride' ? 'override for ' : 'other modifier for ') + ABIL[i], ch => { ch[kind] = now; });
}
function mngAbPick(i, value) {
  const at = mng.ab.assign[mng.ab.method] = mng.ab.assign[mng.ab.method] || [];
  const k = value === '' ? null : +value;
  for (let j = 0; j < 6; j++) if (k != null && at[j] === k) at[j] = null;
  at[i] = k; render();
}
function mngAbPbSet(i, v) {
  const pb = mng.ab.pb, spent = pb.reduce((n, x, k) => n + PB_COST[k === i ? v : x], 0);
  if (v < 8 || v > 15 || spent > 27) return render();
  pb[i] = v; render();
}
function mngSetBase() {
  const c = sheet.character, parts = mngScoreParts(c), base = mngNewBase(c), m = mng.ab.method;
  if (base.some(v => v == null)) return;
  mng.ab = null;
  mngApply('ability scores (' + BUILD_METHODS[m] + ')', ch => {
    const totals = ch.abilities.map((s, i) => Math.max(1, Math.min(30, s + base[i] - parts[i].base)));
    ch.maxHp = Math.max(1, ch.maxHp + (mod(totals[2]) - mod(ch.abilities[2])) * ch.classes.reduce((n, k) => n + k.level, 0));
    ch.abilities = totals;
    ch.origin = Object.assign({}, ch.origin || {}, {base, method:m});
  });
}

// ---- Feats and ASIs after the fact (#358): each Ability Score Improvement level of a class shows what was taken
// there and can be changed, with Level up's rules (prerequisites, repeatable feats, the score cap) and the builder's
// feat choices. Level up's records say what each level gave: "Ability Score Improvement" from "Wizard 4" with
// "STR +2" first, or a feat from "Feat, Wizard 4" with "Chosen: ..."; the feat's skills, tools, languages and spells
// are kept in origin.asi["Wizard 4"]. A level with no record waits for the DM to record it in their app (#376).
const ASI_NAMES = /^(ability score improvement|epic boon)$/i;
function mngAsiLevels(data, k) {
  return data ? data.features.filter(f => ASI_NAMES.test(f.name) && f.level <= k.level && !f.optional) : [];
}
function mngAsiNow(c, k, L) {
  const src = low(k.name + ' ' + L);
  let i = c.features.findIndex(f => ASI_NAMES.test(f.name) && low(f.source) === src);
  if (i >= 0) return {kind:'asi', i, d:mngAsiOf(c.features[i])};
  i = c.features.findIndex(f => low(f.source) === 'feat, ' + src);
  if (i >= 0) return {kind:'feat', i, d:mngAsiOf(c.features[i]), name:c.features[i].name};
  return null;
}
// Nothing says what the level gave: no feature, or a D&D Beyond "Ability Score Improvement" without "STR +2".
const mngAsiUnknown = now => !now || (now.kind === 'asi' && !now.d.some(x => x));
function mngAsiStart(ci, L) { mng.asi = {ci, L, mode:'', picks:[], feat:'', featPick:-1, q:'', oldFeat:'', oldMode:'', oldPicks:[]}; for (const id of Object.keys(bld.draft.picks)) if (id.startsWith('asi.')) delete bld.draft.picks[id]; render(); }
function mngAsiPick(which, mode, i) {
  const a = mng.asi, key = which === 'old' ? 'oldPicks' : 'picks', mk = which === 'old' ? 'oldMode' : 'mode';
  let p = a[mk] === mode ? a[key] : [];
  if (mode === 'two') p = p[0] === i ? [] : [i];
  else p = p.includes(i) ? p.filter(x => x !== i) : p.concat([i]).slice(-2);
  a[key] = p; a[mk] = p.length ? mode : '';
  if (which === 'new') { a.feat = ''; }
  render();
}
const mngIncrease = (mode, picks) => { const d = [0, 0, 0, 0, 0, 0]; if (mode === 'two' && picks.length === 1) d[picks[0]] = 2; else if (mode === 'split' && picks.length === 2) picks.forEach(i => { d[i] = 1; }); return d; };
// The sheet without the level's old pick, and what that took away.
function mngAsiWithout(c, k, L) {
  const ch = JSON.parse(JSON.stringify(c)), now = mngAsiNow(c, k, L), a = mng.asi, key = k.name + ' ' + L;
  const rec = ((c.origin || {}).asi || {})[key] || {};
  let d = [0, 0, 0, 0, 0, 0], gone = [];
  const unknown = mngAsiUnknown(now);
  if (now) { d = now.d; gone.push(c.features[now.i].name); ch.features.splice(now.i, 1); }
  if (unknown) { // no record of the increase: what the player says it was
    if (a.oldFeat) { const i = ch.features.findIndex(f => f.name === a.oldFeat && /^feat/i.test(f.source || '')); if (i >= 0) { gone.push(a.oldFeat); d = mngAsiOf(ch.features[i]); ch.features.splice(i, 1); } }
    const inc = mngIncrease(a.oldMode, a.oldPicks);
    if (inc.some(x => x)) { d = d.map((n, i) => n + inc[i]); gone.push(asiText(inc));
      const imp = ((ch.origin || {}).improvements || {}).bonus; // D&D Beyond's record of increases
      if (imp) KEYS.forEach((x, i) => { if (inc[i] && imp[x]) { imp[x] -= Math.min(imp[x], inc[i]); if (!imp[x]) delete imp[x]; } });
    }
  }
  ch.abilities = ch.abilities.map((s, i) => s - d[i]);
  for (const s of rec.skills || []) delete ch.skills[skillName(s)];
  for (const [f, key2] of [['tools', 'toolProficiencies'], ['languages', 'languages']]) ch[key2] = ch[key2].filter(v => !(rec[f] || []).some(x => low(x) === low(v)));
  ch.spells = ch.spells.filter(s => !(s.alwaysPrepared && (rec.spells || []).some(x => low(x) === low(s.name))));
  gone.push(...(rec.skills || []), ...(rec.tools || []), ...(rec.languages || []), ...(rec.spells || []));
  if (ch.origin && ch.origin.asi) delete ch.origin.asi[key];
  return {ch, d, gone};
}
function mngFeatOptions(c, boon) {
  const all = ((mng.data.lu.feats || {})[c.edition]) || [], taken = new Set(c.features.map(x => low(x.name))), info = {c, classes:c.classes}, out = [];
  for (const f of all) {
    if (c.edition === 2024 && !(f.category === 'Epic Boon feat' || (!boon && f.category === 'General feat'))) continue;
    if (taken.has(low(f.name)) && !f.repeatable) continue;
    const note = featCheck(f, c, info);
    if (note !== null) out.push(Object.assign({key:f.name + '|' + f.source, note}, f));
  }
  return out.sort((a, b) => a.name.localeCompare(b.name) || a.source.localeCompare(b.source));
}
// The new pick on top of the sheet without the old one: {ch, d, feat, choices} or null while it isn't made.
function mngAsiWith(base, k, L, dataFeature) {
  const a = mng.asi, cap = (base.settings || {}).abilityCap || 20, ch = JSON.parse(JSON.stringify(base)), key = k.name + ' ' + L;
  let d = [0, 0, 0, 0, 0, 0], feat = null, choices = null;
  if (a.mode === 'two' || a.mode === 'split') {
    d = mngIncrease(a.mode, a.picks);
    if (!d.some(x => x)) return null;
    d = d.map((n, i) => Math.max(0, Math.min(n, cap - ch.abilities[i])));
    ch.features.push({name:dataFeature.name, source:k.name + ' ' + L, text:asiText(d) + '\n\n' + (dataFeature.text || '')});
  } else if (a.mode === 'feat') {
    feat = mngFeatOptions(base, /epic boon/i.test(dataFeature.name)).find(f => f.key === a.feat);
    if (!feat) return null;
    choices = featChoices(base, feat, 'asi.' + L, '');
    KEYS.forEach((x, i) => { d[i] = Math.max(0, Math.min(choices.bonus[x] || 0, cap - ch.abilities[i])); });
    ch.features.push({name:feat.name, source:'Feat, ' + k.name + ' ' + L, text:(feat.text || '') + (d.some(x => x) ? '\n\nChosen: ' + asiText(d) : '')});
    for (const s of choices.skills) if (!ch.skills[skillName(s)]) ch.skills[skillName(s)] = 1;
    ch.toolProficiencies = uniqLow(ch.toolProficiencies.concat(choices.tools));
    ch.languages = uniqLow(ch.languages.concat(choices.languages));
    for (const s of choices.spells) if (!ch.spells.some(x => low(x.name) === low(s.name)))
      ch.spells.push({name:s.name, level:s.level, prepared:true, alwaysPrepared:true, source:s.source || feat.name, notes:'', uses:s.level > 0 && s.uses ? s.uses : 0, used:0, shortRest:false, resource:''});
    const rec = {skills:choices.skills.map(skillName), tools:choices.tools, languages:choices.languages, spells:choices.spells.map(s => s.name)};
    if (rec.skills.length || rec.tools.length || rec.languages.length || rec.spells.length)
      ch.origin = Object.assign({}, ch.origin || {}, {asi:Object.assign({}, (ch.origin || {}).asi || {}, {[key]:rec})});
  } else return null;
  ch.abilities = ch.abilities.map((s, i) => s + d[i]);
  return {ch, d, feat, choices};
}
function mngAsiPanel(c, k, ci, f) {
  const a = mng.asi, L = f.level, now = mngAsiNow(c, k, L), boon = /epic boon/i.test(f.name);
  const w = mngAsiWithout(c, k, L), base = w.ch, cap = (c.settings || {}).abilityCap || 20;
  let h = '<div class="mng-down"><div class="mng-head">Change level ' + L + ': ' + esc(f.name) + '</div>';
  const row = (which, mode, label, amount, scores) => '<div class="muted small" style="margin-top:4px">' + label + '</div><div class="row">' + KEYS.map((x, i) => {
    const on = (which === 'old' ? a.oldMode : a.mode) === mode && (which === 'old' ? a.oldPicks : a.picks).includes(i);
    return '<button class="opt' + (on ? ' on' : '') + '"' + (which === 'new' && !on && scores[i] + amount > cap ? ' disabled' : '') + ' onclick="mngAsiPick(\'' + which + '\', \'' + mode + '\', ' + i + ')">+' + amount + ' ' + ABBR[i] +
      ' <span class="muted small">' + scores[i] + '</span></button>';
  }).join('') + '</div>';
  if (w.gone.length) h += '<div class="small"><b>Goes:</b> ' + w.gone.map(x => '<span class="chip">' + esc(x) + '</span>').join('') + '</div>';
  h += '<div class="mng-head">Take instead</div>';
  if (!boon) h += row('new', 'two', '+2 to one score', 2, base.abilities) + row('new', 'split', '+1 to two scores', 1, base.abilities) + '<div class="muted small" style="margin-top:10px">Or a feat</div>';
  const list = mngFeatOptions(base, boon), q = low(a.q);
  h += '<input placeholder="Search feats" value="' + esc(a.q) + '" oninput="mng.asi.q = this.value; render(); const el = document.getElementById(\'mngFeatQ\'); if (el) { el.focus(); el.setSelectionRange(el.value.length, el.value.length); }" id="mngFeatQ">' +
    '<div style="max-height:260px;overflow:auto">' + list.filter(x => !q || low(x.name).includes(q)).map(x => '<div class="mrow"><span class="grow">' + esc(x.name) + ' <span class="muted small">' + esc(x.source) + (x.note ? ' · ' + esc(x.note) : '') + '</span></span>' +
      '<button class="opt' + (a.feat === x.key ? ' on' : '') + '" onclick=\'mng.asi.feat = mng.asi.feat === ' + esc(JSON.stringify(x.key)) + ' ? "" : ' + esc(JSON.stringify(x.key)) + '; mng.asi.mode = mng.asi.feat ? "feat" : ""; mng.asi.picks = []; render()\'>' + (a.feat === x.key ? 'Chosen' : 'Choose') + '</button></div>').join('') + '</div>';
  const res = mngAsiWith(base, k, L, f);
  if (a.mode === 'feat' && res && res.feat) h += mngDetails('feat:' + res.feat.key, '<b>' + esc(res.feat.name) + '</b>', md(res.feat.text || '')) + res.choices.html;
  if (res) {
    const hp = (mod(res.ch.abilities[2]) - mod(c.abilities[2])) * c.classes.reduce((n, x) => n + x.level, 0);
    h += '<div class="small" style="margin-top:6px"><b>Scores:</b> ' + KEYS.map((x, i) => res.ch.abilities[i] !== c.abilities[i] ? ABIL[i] + ' ' + c.abilities[i] + ' → ' + res.ch.abilities[i] : '').filter(Boolean).join(', ') +
      (hp ? ' · max HP ' + sign(hp) : '') + '</div>';
  }
  return h + '<div class="row" style="margin-top:8px"><span class="grow"></span><button onclick="mng.asi = null; render()">Cancel</button><button class="primary"' + (res ? '' : ' disabled') +
    ' onclick="mngAsiApply()">Change</button></div></div>';
}
function mngAsiApply() {
  const c = sheet.character, a = mng.asi, k = c.classes[a.ci], data = dataClass(k.name, c.edition);
  const f = mngAsiLevels(data, k).find(x => x.level === a.L), res = f && mngAsiWith(mngAsiWithout(c, k, a.L).ch, k, a.L, f);
  if (!res) return;
  mng.asi = null;
  mngApply('level ' + a.L + ' ' + (res.feat ? 'feat ' + res.feat.name : asiText(res.d)), ch => {
    const hp = (mod(res.ch.abilities[2]) - mod(ch.abilities[2])) * ch.classes.reduce((n, x) => n + x.level, 0);
    Object.assign(ch, JSON.parse(editedPart(res.ch)));
    ch.maxHp = Math.max(1, ch.maxHp + hp);
  });
}
// The class card's list of its ASI levels.
function mngAsiRows(c, k, ci, data) {
  const levels = mngAsiLevels(data, k);
  if (!levels.length) return '';
  let h = '<div class="mng-head">Ability score improvements and feats</div>';
  for (const f of levels) {
    const now = mngAsiNow(c, k, f.level);
    const unknown = mngAsiUnknown(now);
    const what = unknown ? 'not recorded' : now.kind === 'feat' ? now.name + (now.d.some(x => x) ? ' (' + asiText(now.d) + ')' : '') : asiText(now.d) || f.name;
    // The sheet doesn't say what this level gave: the DM records it in their app first (#376).
    h += '<div class="row mng-pick"><span class="grow fit">Level ' + f.level + ': ' + esc(what) + '</span>' +
      (unknown ? '<button disabled title="Your DM records what it was in their app (Features tab); then you can change it here">Change</button>'
               : '<button onclick="mngAsiStart(' + ci + ', ' + f.level + ')">Change</button>') + '</div>';
    if (unknown) h += '<p class="muted small" style="margin:2px 0 6px">Your sheet doesn\'t say what you took at level ' + f.level + '. Ask your DM to record it in their app; then you can change it here.</p>';
    if (mng.asi && mng.asi.ci === ci && mng.asi.L === f.level) h += mngAsiPanel(c, k, ci, f);
  }
  return h;
}
