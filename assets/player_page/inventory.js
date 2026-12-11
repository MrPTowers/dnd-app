// Player page: the Inventory tab (critical hits and ammunition, items, attunement, carried weight, money).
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
// An item's charges as pips (a count past 12), with when they come back: tap one to spend it or get it back.
function itemCharges(it, i) {
  if (!(it.charges > 0)) return '';
  const used = it.chargesUsed || 0, reset = {short:'short rest', long:'long rest', dawn:'at dawn'}[it.chargesReset] || '';
  let h = '<span class="row small" style="display:inline-flex;gap:4px;flex-wrap:wrap"><span class="muted">Charges</span> ';
  if (it.charges <= 12)
    for (let k = 0; k < it.charges; k++)
      h += '<button class="pip' + (k < used ? '' : ' on') + '" title="' + (k < used ? 'used' : 'available') +
           '" onclick="send({op:\'item\', index:' + i + ', chargesUsed:' + (k < used ? k : k + 1) + '})"></button>';
  else
    h += '<button onclick="send({op:\'item\', index:' + i + ', chargesUsed:' + Math.min(it.charges, used + 1) + '})">−</button> ' +
         (it.charges - used) + '/' + it.charges + ' <button onclick="send({op:\'item\', index:' + i + ', chargesUsed:' + Math.max(0, used - 1) + '})">+</button>';
  return h + (reset ? ' <span class="muted">' + reset + '</span>' : '') + '</span>';
}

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
         (itemLine(it) ? '<br><span class="muted small">' + esc(itemLine(it)) + '</span>' : '') + (it.charges > 0 ? '<br>' + itemCharges(it, i) : '') + fx + moveSel(it, i) + '</td><td style="white-space:nowrap">' +
         '<button onclick="send({op:\'item\', index:' + i + ', quantity:' + Math.max(0, it.quantity - 1) + '})">−</button> ' + it.quantity +
         ' <button onclick="send({op:\'item\', index:' + i + ', quantity:' + (it.quantity + 1) + '})">+</button></td>' +
         (c.trackAmmo && it.spent > 1 ? ' <button title="' + it.spent + ' used since the last recovery" onclick="send({op:\'recoverAmmo\', index:' + i + '})">Recover ' + Math.floor(it.spent / 2) + '</button>' : '') + '</td>' +
         '<td><input type="checkbox" ' + (it.equipped ? 'checked' : '') + ' onchange="send({op:\'item\', index:' + i + ', equipped:this.checked})"></td>' +
         '<td style="white-space:nowrap">' + giveSelect(i) +
         '<button class="link muted" title="Remove" onclick=\'if (confirm("Remove " + ' + esc(JSON.stringify(it.name)) + ' + "?")) send({op:"removeItem", index:' + i + '})\'>×</button></td></tr>';
  });
  h += '</table>';
  }
  h += '<div class="row" style="margin-top:8px"><input id="newItem" class="grow" placeholder="Add an item"><button onclick="addItem()">Add</button></div>';
  h += '<label class="muted small"><input type="checkbox" ' + (c.trackAmmo ? 'checked' : '') + ' onchange="send({op:\'trackAmmo\', on:this.checked})"> Track ammunition (attack rolls use arrows, bolts and bullets)</label>';
  return h + partyInventory();
}

// ---- The party stash (#384), like D&D Beyond's Party Inventory: under your own items, the party purse with Take /
// Put, and the shared items with Take. Its weight counts against no one. Nobody attunes to an item in the stash:
// take it first.
// How many of a stack: all of one, else asked (all by default).
function howMany(it, verb) {
  if (it.quantity <= 1) return 1;
  const v = prompt(verb + ' how many ' + it.name + '? (1 to ' + it.quantity + ')', String(it.quantity));
  if (v === null) return 0;
  const n = Math.floor(+v);
  return n >= 1 && n <= it.quantity ? n : 0;
}
function stashPut(i) {
  const it = sheet.character.items[i]; if (!it) return;
  const n = howMany(it, 'Put'); if (n) send({op:'stashPut', index:i, name:it.name, quantity:n});
}
// Give an item to the party stash or straight to another party member (#387): it moves at once.
function giveSelect(i) {
  const others = party.map(p => p.sheet && p.sheet.character && p.sheet.character.name).filter(n => n && n !== sheet.character.name);
  if (!sheet.stash && !others.length) return '';
  return '<select class="small give" title="Give to the party stash or another character" onchange="giveTo(' + i + ', this.value); this.value = \'\'">' +
    '<option value="">Give…</option>' + (sheet.stash ? '<option value="\u0000stash">Party stash</option>' : '') +
    others.map(n => '<option value="' + esc(n) + '">' + esc(n) + '</option>').join('') + '</select> ';
}
function giveTo(i, to) {
  if (!to) return;
  if (to === '\u0000stash') return stashPut(i);
  const it = sheet.character.items[i]; if (!it) return;
  const n = howMany(it, 'Give ' + to); if (n) send({op:'giveItem', index:i, name:it.name, quantity:n, to});
}
function stashTake(i) {
  const it = (sheet.stash.items || [])[i]; if (!it) return;
  const n = howMany(it, 'Take'); if (n) send({op:'stashTake', index:i, name:it.name, quantity:n});
}
function stashCoins(sign) {
  const n = Math.floor(+document.getElementById('stashAmt').value || 0), k = +document.getElementById('stashCoin').value;
  if (n > 0) send({op:'stashCoins', coin:k, amount:sign * n});
}
// Who in the party could attune to a stash item (#386): those who meet its requirement, with free slots.
function attunersLine(it) {
  if (!Array.isArray(it.attuners)) return '';
  if (!it.attuners.length) return '<br><span class="small" style="color:var(--warn)">No one in the party meets the requirement</span>';
  return '<br><span class="small">Could attune: ' + it.attuners.map(a => esc(a.name) + ' <span class="muted">(' + (a.free ? a.free + ' free' : 'no free slot') + ')</span>').join(', ') + '</span>';
}
function partyInventory() {
  const st = sheet.stash;
  if (!st) return '';
  const names = ['CP','SP','EP','GP','PP'];
  const purse = names.map((n, i) => st.coins[i] ? st.coins[i] + ' ' + n.toLowerCase() : '').filter(Boolean).reverse().join(', ');
  let h = '<h2 style="margin-top:18px">Party Inventory <span class="muted small">' + (+st.weight || 0).toFixed(1).replace(/\.0$/, '') + ' lb, counts against no one</span></h2>';
  h += '<p class="small"><b>Party purse:</b> ' + (purse || '<span class="muted">empty</span>') + '</p>' +
       '<div class="row small"><input id="stashAmt" type="number" min="1" value="1" style="width:5em" inputmode="numeric"><select id="stashCoin">' +
       names.map((n, i) => '<option value="' + i + '"' + (i === 3 ? ' selected' : '') + '>' + n + '</option>').join('') + '</select>' +
       '<button onclick="stashCoins(-1)" title="From the party purse to you">Take</button><button onclick="stashCoins(1)" title="From you to the party purse (breaks larger coins when needed)">Put</button></div>';
  const items = st.items || [];
  if (!items.length) return h + '<p class="muted small">No items. Put one in with Give… on your items.</p>';
  h += '<table><tr><th>Item</th><th>Qty</th><th>Weight</th><th></th></tr>';
  items.forEach((it, i) => {
    const line = [it.type, it.rarity].filter(Boolean).join(', ');
    h += '<tr><td><button class="nm" onclick=\'showDetails("item", ' + esc(JSON.stringify(it.name)) + ')\'>' + esc(it.name) + '</button>' +
         (line ? '<br><span class="muted small">' + esc(line) + '</span>' : '') +
         (it.needsAttunement ? '<br><span class="muted small" title="Nobody attunes to an item in the party stash">Requires attunement' + (it.attunementNote ? ' ' + esc(it.attunementNote) : '') + ': take it first</span>' + attunersLine(it) : '') +
         '</td><td>' + it.quantity + '</td><td>' + (it.weight ? (it.weight * it.quantity).toFixed(1).replace(/\.0$/, '') + ' lb' : '-') + '</td>' +
         '<td><button onclick="stashTake(' + i + ')">Take</button></td></tr>';
  });
  return h + '</table>';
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
