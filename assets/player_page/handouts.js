// Player page: handouts and shared Reference collections.
// Revealed handouts: the player's own (everyone's plus the ones for their characters), else everyone's.
let openHandout = '', handoutQuery = '', seenHandouts = null, handoutShown = null;
function myHandouts() {
  const out = [], ids = new Set();
  const lists = mine().length ? mine().map(m => m.sheet.handouts || []) : [view && view.handouts || []];
  for (const l of lists) for (const x of l) if (!ids.has(x.id)) { ids.add(x.id); out.push(x); }
  return out.sort((a, b) => (b.revealed || '').localeCompare(a.revealed || ''));
}
function seen() {
  if (seenHandouts === null) { try { seenHandouts = new Set(JSON.parse(localStorage.getItem('seenHandouts') || 'null') || []); } catch (e) { seenHandouts = new Set(); } }
  return seenHandouts;
}
function markSeen(id) { seen().add(id); try { localStorage.setItem('seenHandouts', JSON.stringify([...seen()])); } catch (e) {} }
function unseenHandouts() {
  const list = myHandouts();
  if (seenHandouts === null && list.length && localStorage.getItem('seenHandouts') === null) list.forEach(x => markSeen(x.id)); // first visit: nothing is new
  return list.filter(x => !seen().has(x.id)).length;
}
// Show now: the DM bumped a handout's "shown"; open it (not for the ones already there when the page opened).
function checkShowNow() {
  const list = myHandouts(), top = list.reduce((m, x) => Math.max(m, x.shown || 0), 0);
  if (handoutShown === null) { handoutShown = top; return; }
  if (top <= handoutShown) return;
  handoutShown = top;
  const x = list.find(y => (y.shown || 0) === top);
  if (!x) return;
  openHandout = x.id; markSeen(x.id); shown = '#handouts';
  if (navigator.vibrate) navigator.vibrate(80);
}
function toggleHandout(id) { openHandout = openHandout === id ? '' : id; markSeen(id); render(); }
function filterHandouts(text) { handoutQuery = text; document.getElementById('handoutList').innerHTML = handoutList(); }
function handoutList() {
  const q = handoutQuery.trim().toLowerCase();
  const list = myHandouts().filter(x => !q || x.title.toLowerCase().includes(q) || (x.text || '').toLowerCase().includes(q));
  if (!list.length) return '<p class="muted">' + (q ? 'No handout matches.' : 'Nothing revealed yet. Handouts the DM reveals show up here.') + '</p>';
  return list.map(x => {
    const open = openHandout === x.id, isNew = !seen().has(x.id);
    let h = '<div class="card"><div class="row" style="cursor:pointer" onclick=\'toggleHandout(' + esc(JSON.stringify(x.id)) + ')\'><span class="grow"><b>' + (x.picture ? '🖼 ' : '📜 ') + esc(x.title) + '</b>' +
      (isNew ? ' <span class="chip">New</span>' : '') + '</span><span class="muted small">' + esc(x.revealed || '') + '</span></div>';
    if (open) h += x.picture ? '<img class="handout" src="handout-' + esc(x.id) + '" alt="" onerror="this.outerHTML=\'<p class=&quot;muted&quot;>An image handout: see it at the table.</p>\'">'
                             : '<div>' + md(x.text || '') + '</div>';
    return h + '</div>';
  }).join('');
}
// Reference collections the DM shared (a shop's stock, loot...): everyone's, plus the ones for the player's characters.
let openCollection = '', openEntry = '';
function myCollections() {
  const out = [], ids = new Set();
  const lists = [view && view.collections || []].concat(mine().map(m => m.sheet.collections || []));
  for (const l of lists) for (const x of l) if (!ids.has(x.id)) { ids.add(x.id); out.push(x); }
  return out;
}
function toggleCollection(id) { openCollection = openCollection === id ? '' : id; openEntry = ''; render(); }
function toggleEntry(key) { openEntry = openEntry === key ? '' : key; render(); }
function collectionsPage() {
  const list = myCollections();
  let h = '<h2>Collections</h2>';
  if (!list.length) return h + '<p class="muted">Nothing shared right now. Lists the DM shares (a shop\'s stock, loot, rules) show up here.</p>';
  for (const c of list) {
    const open = openCollection === c.id;
    h += '<div class="card"><div class="row" style="cursor:pointer" onclick=\'toggleCollection(' + esc(JSON.stringify(c.id)) + ')\'><b class="grow fit">' + esc(c.name) + '</b>' +
      '<span class="muted small">' + c.entries.length + (c.entries.length === 1 ? ' entry' : ' entries') + '</span></div>';
    if (open) {
      if (!c.entries.length) h += '<p class="muted">Empty for now.</p>';
      c.entries.forEach((e, i) => {
        const key = c.id + '|' + i, on = openEntry === key;
        h += '<div class="item"><div class="row" style="cursor:pointer" onclick=\'toggleEntry(' + esc(JSON.stringify(key)) + ')\'><span class="grow fit">' + esc(e.n) + '</span>' +
          '<span class="muted small fit">' + esc(e.k + (e.s ? ' · ' + e.s : '')) + '</span></div>' +
          (on ? '<div>' + (e.t ? md(e.t) : '<p class="muted">No details available.</p>') + '</div>' : '') + '</div>';
      });
    }
    h += '</div>';
  }
  return h;
}
function handoutsPage() {
  return '<h2>Handouts</h2><input id="handoutQ" placeholder="Search the handouts" value="' + esc(handoutQuery) + '" oninput="filterHandouts(this.value)" style="width:100%;margin-bottom:8px">' +
    '<div id="handoutList">' + handoutList() + '</div>';
}
