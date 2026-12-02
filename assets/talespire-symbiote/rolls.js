// Rolls tab: every roll on the board that TaleSpire reports goes to the app (its roll history,
// and the combat log during combat); rolls taken back out of the tray are removed again.
'use strict';

const rolls = { names: {}, recent: [], queue: [] };

async function rollerName(clientId) {
  if (rolls.names[clientId]) return rolls.names[clientId];
  try {
    for (const client of await TS.clients.getClientsInThisBoard())
      rolls.names[client.id] = client.player && client.player.name ? client.player.name : '';
    if (await TS.clients.isMe(clientId)) rolls.names[clientId] = (rolls.names[clientId] || 'GM') + ' (you)';
  } catch (e) { /* unknown roller */ }
  return rolls.names[clientId] || '';
}

// "d20(14)+5" from TaleSpire's result tree.
function detail(node) {
  if (!node) return '';
  if (node.operands) return node.operands.map(detail).join(node.operator || '+');
  if (node.results) return node.kind + '(' + node.results.join(',') + ')';
  if ('value' in node) return String(node.value);
  return '';
}

async function describe(payload) {
  const groups = [];
  for (const g of payload.resultsGroups || []) {
    let total = 0;
    try { total = await TS.dice.evaluateDiceResultsGroup(g); } catch (e) { /* leave 0 */ }
    groups.push({ name: g.name || '', total, detail: detail(g.result) });
  }
  return { type: 'roll', rollId: payload.rollId, who: await rollerName(payload.clientId),
           gmOnly: !!payload.gmOnly, groups };
}

// TaleSpire calls this (named in the manifest) for every roll on the board.
async function onRollResults(event) {
  if (!event || !event.payload) return;
  if (event.kind === 'rollResults') {
    const roll = await describe(event.payload);
    rolls.recent.unshift(roll);
    rolls.recent.length = Math.min(rolls.recent.length, 30);
    if (!(await sendToApp(roll))) rolls.queue.push(roll); // sent once the app is back
    renderRolls();
  } else if (event.kind === 'rollRemoved') {
    rolls.recent = rolls.recent.filter(r => r.rollId !== event.payload.rollId);
    rolls.queue = rolls.queue.filter(r => r.rollId !== event.payload.rollId);
    sendToApp({ type: 'rollRemoved', rollId: event.payload.rollId });
    renderRolls();
  }
}

function renderRolls() {
  const box = document.getElementById('rolls');
  let h = '<p class="muted">Rolls on this board go to the app\'s roll history, and to the combat log during ' +
          'combat. Hidden rolls stay in the history only.</p>';
  if (rolls.queue.length) h += '<p class="warn">' + rolls.queue.length + ' waiting for the app to reconnect.</p>';
  for (const r of rolls.recent)
    h += '<div class="row"><span class="name">' + esc(r.who || 'Someone') + (r.gmOnly ? ' (hidden)' : '') + '</span>' +
         '<span>' + r.groups.map(g => esc((g.name ? g.name + ': ' : '') + g.total)).join('; ') + '</span></div>';
  if (!rolls.recent.length) h += '<p>No rolls yet this session.</p>';
  box.innerHTML = h;
}

onAppState(async () => {
  while (rolls.queue.length && await sendToApp(rolls.queue[0])) rolls.queue.shift();
});
window.addEventListener('load', renderRolls);
