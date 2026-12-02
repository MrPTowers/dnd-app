// Initiative tab: sends TaleSpire's initiative list to the app while the app follows it, and
// shows the app's view of each creature (HP, defeated, unmatched minis to pick a monster for).
'use strict';

const initiative = { lastSent: 0, lastQueue: '', following: false, owners: {}, picking: '', query: '' };

async function isPlayerMini(id) {
  if (id in initiative.owners) return initiative.owners[id];
  let pc = false;
  try {
    const [info] = await TS.creatures.getMoreInfo([id]);
    for (const owner of (info && info.ownerIds) || []) {
      if (!(await TS.players.isMe(owner))) { pc = true; break; }
    }
  } catch (e) { /* unknown: treat as a monster */ }
  initiative.owners[id] = pc;
  return pc;
}

async function sendQueue(queue, force) {
  if (!initiative.following || !window.TS) return;
  if (!queue) {
    try { queue = await TS.initiative.getQueue(); } catch (e) { return; }
  }
  const items = [];
  for (const item of queue.items || []) {
    if (item.kind && item.kind !== 'creature') continue;
    items.push({ id: item.id, name: item.name, pc: await isPlayerMini(item.id) });
  }
  const text = JSON.stringify({ items, active: queue.activeItemIndex });
  if (!force && text === initiative.lastQueue && Date.now() - initiative.lastSent < 5000) return;
  if (await sendToApp({ type: 'initiative', items, active: queue.activeItemIndex })) {
    initiative.lastQueue = text;
    initiative.lastSent = Date.now();
  }
}

// TaleSpire calls this (named in the manifest) when the initiative list or turn changes.
function onInitiativeEvent(event) {
  if (event && event.kind === 'initiativeUpdated' && event.payload) sendQueue(event.payload.queue, true);
}

function esc(text) {
  return String(text).replace(/[&<>"']/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c]));
}

function renderInitiative(state) {
  const box = document.getElementById('initiative');
  const enc = state.encounter || { follow: false, entries: [] };
  if (!enc.follow) {
    box.innerHTML = '<p>Turn on <b>Follow TaleSpire</b> on the app\'s Encounter page. The app then takes the ' +
                    'initiative order and turns from TaleSpire and keeps HP, conditions and the rest.</p>';
    return;
  }
  let html = '<p class="muted">' + (enc.round > 0 ? 'Round ' + enc.round + '. ' : '') +
             'The app follows this board\'s initiative.</p>';
  for (const e of enc.entries) {
    const hp = !e.hpTracked ? '' : '<span class="hp' + (e.hp * 2 <= e.maxHp ? ' low' : '') + '">' + e.hp +
               (e.tempHp ? '+' + e.tempHp : '') + ' / ' + e.maxHp + '</span>';
    html += '<div class="row' + (e.active ? ' active' : '') + (e.defeated ? ' defeated' : '') + '">' +
            '<span class="name">' + esc(e.name) + (e.defeated ? ' (defeated)' : '') + '</span>' + hp +
            (e.needsMonster ? '<button class="small" data-pick="' + esc(e.taleSpireId) + '">Pick monster</button>' : '') +
            '</div>';
    if (e.needsMonster && initiative.picking === e.taleSpireId) {
      html += '<input id="pickSearch" placeholder="Search monsters" value="' + esc(initiative.query) + '">' +
              '<div class="results">';
      const search = state.monsterSearch || { results: [] };
      if (search.query === initiative.query)
        for (const r of search.results)
          html += '<button class="small" data-monster="' + esc(r.key) + '">' + esc(r.name) + ' (CR ' + esc(r.cr) +
                  ', ' + esc(r.source) + ')</button>';
      html += '</div>';
    }
  }
  if (!enc.entries.length) html += '<p>No creatures in TaleSpire\'s initiative list yet.</p>';
  const focused = document.activeElement && document.activeElement.id === 'pickSearch';
  box.innerHTML = html;
  const input = document.getElementById('pickSearch');
  if (input) {
    if (focused) { input.focus(); input.setSelectionRange(input.value.length, input.value.length); }
    input.addEventListener('input', () => {
      initiative.query = input.value;
      sendToApp({ type: 'searchMonsters', query: input.value });
    });
  }
}

document.addEventListener('click', event => {
  const pick = event.target.closest('[data-pick]');
  if (pick) {
    initiative.picking = initiative.picking === pick.dataset.pick ? '' : pick.dataset.pick;
    if (toolbox.state) renderInitiative(toolbox.state);
    return;
  }
  const monster = event.target.closest('[data-monster]');
  if (monster && initiative.picking) {
    sendToApp({ type: 'pickMonster', id: initiative.picking, monster: monster.dataset.monster });
    initiative.picking = '';
    initiative.query = '';
  }
});

onAppState(state => {
  const follow = !!(state.encounter && state.encounter.follow);
  const turnedOn = follow && !initiative.following;
  initiative.following = follow;
  if (turnedOn) sendQueue(null, true);
  else if (follow) sendQueue(null, false); // resync every few seconds (e.g. after the app restarts)
  renderInitiative(state);
});
