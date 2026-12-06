// Player page: Manage character (#352), like D&D Beyond's manage view. Sections across the top (Class for now);
// every change applies at once: a snapshot first ("Before <change>"), then one edit, which the DM sees under
// Player changes and can undo. Level up is one action inside it (builder.js, levelUpForm).
let mng = null; // {name, data:{lu, b}, sec, open:Set}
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
  const c = JSON.parse(JSON.stringify(sheet.character));
  if (change(c) === false) return;
  const e = JSON.parse(editedPart(c));
  for (const k of Object.keys(e.skills)) if (!e.skills[k]) delete e.skills[k];
  Object.assign(sheet.character, JSON.parse(editedPart(c)));
  render();
  await send({op:'snapshot', label:('Before ' + label).slice(0, 80)});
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
      const keep = new Set(((sub && sub.spells) || []).map(low));
      const spells = new Set((old.spells || []).map(low));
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
    '<button class="primary" onclick="mngLevelUp(' + ci + ')">Level up</button></div>';
  if (!data) return h + '<p class="muted small">Your DM\'s app has no 5etools data for ' + esc(k.name) + ': change it with Edit sheet.</p></div>';
  // The subclass: chosen from its level on (or already there), changeable.
  if (data.subclasses.length && (k.level >= data.subclassLevel || k.subclass)) {
    h += '<div class="mng-head">Subclass</div><select class="mng-sub" onchange="mngSetSubclass(' + ci + ', this.value)">' + (sub ? '' : '<option value="">' + (k.subclass ? esc(k.subclass) + ' (not in the DM\'s data)' : 'Choose...') + '</option>') +
      data.subclasses.map(x => '<option value="' + esc(x.name + '|' + x.source) + '"' + (sub === x ? ' selected' : '') + '>' + esc(x.name) + ' (' + esc(x.source) + ')</option>').join('') + '</select>';
    if (sub) h += mngDetails('sub:' + ci, '<span class="muted small">' + esc(sub.name) + ' features up to level ' + k.level + '</span>',
      sub.features.filter(f => f.level <= k.level && !f.optional).map(f => '<p><b>' + esc(f.name) + '</b> <span class="muted">level ' + f.level + '</span></p>' + md(f.text || '')).join('') || '<p class="muted">None yet.</p>');
  } else if (data.subclasses.length) h += '<p class="muted small">Subclass at level ' + data.subclassLevel + '.</p>';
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
  let h = '<div class="editbar row"><h1 class="grow fit">Manage ' + esc(c.name) + '</h1><button onclick="mng = null; render(); window.scrollTo(0, 0)">Done</button></div>' +
    '<div class="tabs">' + [['class', 'Class']].map(([id, label]) => '<button class="' + (mng.sec === id ? 'on' : '') + '" onclick="mng.sec = \'' + id + '\'; render()">' + label + '</button>').join('') + '</div>';
  if (!mng.data) return h + '<p class="muted">Loading the options from your DM\'s app...</p>';
  h += '<p class="muted small">Changes apply at once, with a snapshot first so you (or your DM) can undo them.</p>';
  if (!mng.data.lu.classes.length) h += '<p class="muted small">Your DM\'s app has no 5etools class data, so only Level up works here.</p>';
  c.classes.forEach((k, i) => { h += mngClassCard(c, k, i); });
  return h + '<div class="row" style="margin-top:12px"><button onclick="mngLevelUp(-1)">' + (c.classes.length ? 'Add a class (multiclass)' : 'Choose a class') + '</button></div>';
}
