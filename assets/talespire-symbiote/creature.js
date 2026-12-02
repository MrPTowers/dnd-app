// Creature tab: the selected mini (else whoever's turn it is) with the app's stat block, HP,
// conditions, concentration and death saves; attacks roll TaleSpire dice. Also the "defeated"
// banners shown on every tab.
'use strict';

const creature = { dismissed: {}, known: {}, lastId: null, draft: { amount: '', type: '' } };
const DAMAGE_TYPES = ['', 'acid', 'bludgeoning', 'cold', 'fire', 'force', 'lightning', 'necrotic', 'piercing',
                      'poison', 'psychic', 'radiant', 'slashing', 'thunder'];

// TaleSpire calls this (named in the manifest) when the GM selects minis.
function onCreatureSelectionChange(event) {
  if (!event || event.kind !== 'creatureSelection') return;
  const list = (event.payload && event.payload.creatures) || [];
  sendToApp({ type: 'select', id: list.length ? list[0].id : '' });
}

async function rollInTaleSpire(name, roll) {
  if (!window.TS || !roll) return;
  try {
    await TS.dice.putDiceInTray([{ name, roll: roll.replace(/\s+/g, '') }], false);
  } catch (e) {
    console.warn('Could not roll', roll, e);
  }
}

function segmentsHtml(segments, who) {
  return segments.map(s => {
    const text = esc(s.t);
    if (s.roll) return '<span class="rollable" data-roll="' + esc(s.roll) + '" data-name="' + esc(who) + '">' + text +
                       '</span>';
    return s.b ? '<b>' + text + '</b>' : text;
  }).join('');
}

function mod(score) { const m = Math.floor((score - 10) / 2); return (m >= 0 ? '+' : '') + m; }

function statblockHtml(c) {
  const m = c.monster;
  if (!m) return c.pc ? '' : '<p class="muted">No stat block: this creature has no monster in the app.</p>';
  let h = '<p class="muted">' + esc(m.sizeType) + ', CR ' + esc(m.challenge) + ' (' + esc(m.source) + ')</p>';
  h += '<div class="line"><b>Armor Class</b> ' + m.ac + (m.armorNote ? ' (' + esc(m.armorNote) + ')' : '') + '</div>';
  h += '<div class="line"><b>Speed</b> ' + esc(m.speed) + '</div>';
  h += '<div class="stats">' + ['STR', 'DEX', 'CON', 'INT', 'WIS', 'CHA'].map((n, i) =>
         '<div><strong>' + n + '</strong>' + m.stats[i] + ' (' + mod(m.stats[i]) + ')</div>').join('') + '</div>';
  for (const [label, value] of [['Saves', m.saves], ['Skills', m.skills], ['Resistances', m.resist],
                                ['Immunities', m.immune], ['Vulnerabilities', m.vulnerable],
                                ['Condition immunities', m.conditionImmune], ['Senses', m.senses],
                                ['Languages', m.languages]])
    if (value) h += '<div class="line"><b>' + label + '</b> ' + esc(value) + '</div>';
  if (m.attacks.length) {
    h += '<h3>Attacks</h3>';
    for (const a of m.attacks) {
      const both = a.hit + (a.damage ? '/' + a.damage : '');
      const label = c.name + ': ' + a.name;
      h += '<div class="attack"><button class="small main" data-roll="' + esc(both) + '" data-name="' + esc(label) +
           '">' + esc(a.name) + '  <span class="muted">' + esc(both) + '</span></button>' +
           '<button class="small" data-roll="' + esc(a.hit) + '" data-name="' + esc(label + ' (hit)') + '">Hit</button>' +
           (a.damage ? '<button class="small" data-roll="' + esc(a.damage) + '" data-name="' +
                       esc(label + ' (damage)') + '">Dmg</button>' : '') + '</div>';
    }
  }
  for (const section of m.sections) {
    h += '<h3>' + esc(section.title) + '</h3>';
    for (const f of section.features)
      h += '<div class="line"><b>' + esc(f.name) + '.</b> ' +
           f.text.map(p => segmentsHtml(p, c.name + ': ' + f.name)).join('<br>') + '</div>';
  }
  return h;
}

function trackerHtml(c, names) {
  let h = '<div class="box">';
  if (c.hpTracked) {
    h += '<div><b>HP</b> ' + c.hp + (c.tempHp ? ' (+' + c.tempHp + ' temp)' : '') + ' / ' + c.maxHp +
         ' &nbsp; <b>AC</b> ' + c.ac + (c.defeated ? ' &nbsp; <span class="error">Defeated</span>' : '') + '</div>';
    h += '<div class="controls"><input type="number" min="0" id="amount" placeholder="Amount" value="' +
         esc(creature.draft.amount) + '"><select id="dtype">' +
         DAMAGE_TYPES.map(t => '<option value="' + t + '"' + (t === creature.draft.type ? ' selected' : '') + '>' +
                          (t || 'untyped') + '</option>').join('') + '</select>' +
         '<button class="small" data-act="damage">Damage</button><button class="small" data-act="heal">Heal</button>' +
         '<button class="small" data-act="tempHp">Temp HP</button></div>';
  } else {
    h += c.needsMonster ? '<p class="warn">No monster yet: pick one in the Initiative tab.</p>'
                        : '<p class="muted">HP is tracked in TaleSpire (not in your party).</p>';
  }
  h += '<div class="chips">' + names.map((n, i) => '<button class="chip' + (c.conditions.includes(i) ? ' on' : '') +
                                         '" data-cond="' + i + '">' + esc(n) + '</button>').join('') + '</div>';
  h += '<div class="controls"><label style="margin:0"><input type="checkbox" id="conc" style="width:auto"' +
       (c.concentrating ? ' checked' : '') + '> Concentrating</label>' +
       (c.concentrating ? '<span class="muted">' + esc(c.concentrationNote || '') + '</span>' : '') + '</div>';
  if (c.concentrationDc)
    h += '<div class="controls warn">Concentration check: DC ' + c.concentrationDc +
         ' <button class="small" data-act="kept">Kept</button><button class="small" data-act="lost">Lost</button></div>';
  if (c.dying) {
    h += '<div class="controls"><b>Death saves</b> Successes ' +
         [1, 2, 3].map(n => '<button class="chip' + (c.deathSuccesses >= n ? ' on' : '') + '" data-save="s' + n + '">' +
                       n + '</button>').join('') +
         ' Failures ' +
         [1, 2, 3].map(n => '<button class="chip' + (c.deathFailures >= n ? ' on' : '') + '" data-save="f' + n + '">' +
                       n + '</button>').join('') + '</div>';
  }
  return h + '</div>';
}

function renderCreature(state) {
  const box = document.getElementById('creature');
  const c = state.creature;
  if (!c) {
    box.innerHTML = '<p>Select a mini in TaleSpire, or start combat in the app, to see it here.</p>';
    return;
  }
  if (c.id !== creature.lastId) { creature.lastId = c.id; creature.draft = { amount: '', type: '' }; }
  const editing = document.activeElement && ['amount', 'dtype'].includes(document.activeElement.id);
  if (editing) return; // don't wipe what's being typed; the next update after it redraws
  box.innerHTML = '<h2>' + esc(c.name) + '</h2><p class="muted">' +
                  (c.selected ? 'Selected in TaleSpire' : 'Current turn') + '</p>' +
                  trackerHtml(c, state.conditionNames || []) + statblockHtml(c);
}

function renderBanners(state) {
  const entries = (state.encounter && state.encounter.entries) || [];
  let h = '';
  for (const e of entries) {
    const was = creature.known[e.id];
    creature.known[e.id] = e.defeated;
    if (!e.defeated) { delete creature.dismissed[e.id]; continue; }
    if (was === false) creature.dismissed[e.id] = false; // just went down: show it
    if (creature.dismissed[e.id] === false)
      h += '<div class="banner"><span>' + esc(e.name) + ' is down: remove or mark its mini in TaleSpire.</span>' +
           '<button class="small" data-dismiss="' + e.id + '">Dismiss</button></div>';
  }
  document.getElementById('banners').innerHTML = h;
}

document.addEventListener('click', event => {
  const roll = event.target.closest('[data-roll]');
  if (roll) { rollInTaleSpire(roll.dataset.name, roll.dataset.roll); return; }
  const dismiss = event.target.closest('[data-dismiss]');
  if (dismiss) { creature.dismissed[dismiss.dataset.dismiss] = true; event.target.closest('.banner').remove(); return; }
  const c = toolbox.state && toolbox.state.creature;
  if (!c) return;
  const cond = event.target.closest('[data-cond]');
  if (cond) {
    const i = Number(cond.dataset.cond);
    sendToApp({ type: 'condition', id: c.id, index: i, on: !c.conditions.includes(i) });
    cond.classList.toggle('on');
    return;
  }
  const save = event.target.closest('[data-save]');
  if (save) {
    const kind = save.dataset.save[0], n = Number(save.dataset.save.slice(1));
    let s = c.deathSuccesses, f = c.deathFailures;
    if (kind === 's') s = s >= n ? n - 1 : n; else f = f >= n ? n - 1 : n;
    sendToApp({ type: 'deathSaves', id: c.id, successes: s, failures: f });
    return;
  }
  const act = event.target.closest('[data-act]');
  if (!act) return;
  if (act.dataset.act === 'kept' || act.dataset.act === 'lost') {
    sendToApp({ type: 'concentrationCheck', id: c.id, passed: act.dataset.act === 'kept' });
    return;
  }
  const amount = Number(document.getElementById('amount').value);
  if (!(amount > 0)) return;
  sendToApp({ type: act.dataset.act, id: c.id, amount, damageType: document.getElementById('dtype').value });
  creature.draft.amount = '';
  document.getElementById('amount').value = '';
});

document.addEventListener('change', event => {
  const c = toolbox.state && toolbox.state.creature;
  if (!c) return;
  if (event.target.id === 'conc') sendToApp({ type: 'concentration', id: c.id, on: event.target.checked });
  if (event.target.id === 'dtype') creature.draft.type = event.target.value;
});
document.addEventListener('input', event => {
  if (event.target.id === 'amount') creature.draft.amount = event.target.value;
});
document.addEventListener('keydown', event => {
  if (event.target.id === 'amount' && event.key === 'Enter') document.querySelector('[data-act="damage"]').click();
});

onAppState(state => {
  renderCreature(state);
  renderBanners(state);
});
