// Player page: the table (dice tray, journey map and battle map, quests, initiative, the campaign page, the
// shared feed and its 3D dice).
const DICE = [4, 6, 8, 10, 12, 20, 100];
let tray = {}, trayMod = 0;
function trayFormula() {
  let f = DICE.filter(d => tray[d]).map(d => tray[d] + 'd' + d).join('+');
  if (trayMod) f += f ? sign(trayMod) : String(trayMod);
  return f;
}
function addDie(d) { tray[d] = (tray[d] || 0) + 1; render(); }
function dice(c) {
  let h = '<div class="row"><span class="seg">' +
    ['Normal', 'Advantage', 'Disadvantage'].map((m, i) => '<button class="' + (mode === i ? 'on' : '') + '" onclick="setMode(' + i + ')">' + m + '</button>').join('') +
    '</span></div><p class="muted small" style="margin-top:4px">For d20 rolls from the sheet: checks, saves and attacks.</p>' +
    '<label class="small"><input type="checkbox" ' + (taleSpire ? 'checked' : '') + ' onchange="setTaleSpire(this.checked)"> ' + (inSymbiote ? 'Roll in the dice tray' : 'Roll in TaleSpire') + '</label> ' +
    '<label class="small" title="A chime and a vibration when your turn comes"><input type="checkbox" ' + (turnSound ? 'checked' : '') + ' onchange="setTurnSound(this.checked)"> Your-turn chime</label>' +
    '<div class="row small"><label><input type="checkbox" ' + (dice3d ? 'checked' : '') + ' onchange="dice3d = this.checked; try { localStorage.setItem(\'dice3d\', this.checked ? \'1\' : \'0\'); } catch (e) {}"> 3D dice</label>' +
    '<label title="Your dice color, for everyone at the table">Color <input type="color" value="' + esc(c.diceColor || '#b8862b') + '" onchange="send({op:\'diceColor\', color:this.value})" style="min-height:0;width:2.4em;padding:0"></label></div>';
  h += '<p class="muted small">Tap dice to build a roll, or type a formula (2d6+3, 4d6kh3, 2d20kl1).</p><div class="row">' +
    DICE.map(d => '<button class="die" onclick="addDie(' + d + ')">d' + d + (tray[d] ? ' <b>×' + tray[d] + '</b>' : '') + '</button>').join('') + '</div>';
  h += '<div class="row" style="margin-top:8px"><span class="muted">Modifier</span><button onclick="trayMod--;render()">−</button><span>' + sign(trayMod) +
       '</span><button onclick="trayMod++;render()">+</button><button onclick="tray={};trayMod=0;render()">Clear</button></div>';
  h += '<div class="row" style="margin-top:8px"><input id="formula" class="grow" placeholder="Formula" value="' + esc(trayFormula()) +
       '" onkeydown="if (event.key === \'Enter\') rollFormula()"><button class="primary" onclick="rollFormula()">Roll</button>' +
       '<button onclick="saveRoll()" title="Keep this roll on your sheet">Save</button></div><div id="error" class="small"></div>';
  h += '<h2>Saved rolls</h2>';
  if (!c.customRolls.length) h += '<p class="muted small">Build or type a roll and press Save to keep it here.</p>';
  c.customRolls.forEach((r, i) => {
    h += '<div class="row card"><span class="grow">' + esc(r.name) + ' <span class="muted small">' + esc(r.formula) + '</span></span>' +
         '<button class="primary" onclick=\'roll(' + esc(JSON.stringify(r.formula)) + ', ' + esc(JSON.stringify(r.name)) + ')\'>Roll</button>' +
         '<button class="link muted" title="Remove" onclick=\'if (confirm("Remove " + ' + esc(JSON.stringify(r.name)) + ' + "?")) send({op:"removeRoll", index:' + i + '})\'>×</button></div>';
  });
  h += '<h2>Your latest rolls</h2>';
  h += sheet.rolls.length ? sheet.rolls.map(x => '<div class="small">' + esc(x) + '</div>').join('') : '<p class="muted small">None yet.</p>';
  return h;
}
function rollFormula() {
  const f = document.getElementById('formula').value.trim();
  if (!f) return;
  roll(f, f);
  tray = {}; trayMod = 0;
  document.getElementById('formula').blur();
}
function saveRoll() {
  const f = document.getElementById('formula').value.trim();
  if (!f) { showError('Build or type a roll first.'); return; }
  const name = prompt('Name this roll', f);
  if (name !== null) send({op:'addRoll', name:name.trim() || f, formula:f});
}
// The journey map zooms (wheel, pinch, + / -) and moves (drag); it keeps that across updates.
let mapZ = 1, mapX = 0, mapY = 0, mapUrl = '';
const mapPointers = new Map();
function mapStyle() { return 'transform:translate(' + mapX + 'px,' + mapY + 'px) scale(' + mapZ + ');--z:' + mapZ; }
function mapApply() {
  const w = document.getElementById('jwrap'), m = document.getElementById('jmap');
  if (!w || !m) return;
  mapZ = Math.min(8, Math.max(1, mapZ));
  mapX = Math.min(0, Math.max(w.clientWidth * (1 - mapZ), mapX));
  mapY = Math.min(0, Math.max(w.clientHeight * (1 - mapZ), mapY));
  m.setAttribute('style', mapStyle());
}
function mapZoomAt(x, y, next) { // x, y: from the map area's corner
  next = Math.min(8, Math.max(1, next));
  mapX = x - (x - mapX) * next / mapZ; mapY = y - (y - mapY) * next / mapZ; mapZ = next;
  mapApply();
}
function mapZoomBy(f) { const w = document.getElementById('jwrap'); if (w) mapZoomAt(w.clientWidth / 2, w.clientHeight / 2, mapZ * f); }
function mapFit() { mapZ = 1; mapX = 0; mapY = 0; mapApply(); }
function mapLocal(e) { const r = document.getElementById('jwrap').getBoundingClientRect(); return {x: e.clientX - r.left, y: e.clientY - r.top}; }
document.addEventListener('wheel', e => {
  if (!e.target.closest || !e.target.closest('#jwrap')) return;
  e.preventDefault();
  const p = mapLocal(e);
  mapZoomAt(p.x, p.y, mapZ * Math.pow(1.2, -Math.sign(e.deltaY)));
}, {passive: false});
document.addEventListener('pointerdown', e => {
  if (!e.target.closest || !e.target.closest('#jwrap')) return;
  e.preventDefault();
  const door = e.target.closest('.door.near'); // a door next to your token (#504): open or close it
  if (door) { mapDoor(+door.dataset.x, +door.dataset.y); return; }
  const tok = e.target.closest('.tok.mine');
  if (tok && !mapPointers.size) tokDrag = {id: e.pointerId, name: tok.dataset.name, el: tok, x: +tok.dataset.x, y: +tok.dataset.y};
  mapPointers.set(e.pointerId, mapLocal(e));
});
document.addEventListener('pointermove', e => {
  if (!mapPointers.has(e.pointerId) || !document.getElementById('jwrap')) return;
  if (tokDrag && tokDrag.id === e.pointerId) {
    const p = boardPoint(e);
    if (p) tokDrag.el.setAttribute('transform', 'translate(' + (p.x - tokDrag.x) + ' ' + (p.y - tokDrag.y) + ')');
    return;
  }
  const before = [...mapPointers.values()], was = mapPointers.get(e.pointerId), now = mapLocal(e);
  mapPointers.set(e.pointerId, now);
  if (before.length === 1) { mapX += now.x - was.x; mapY += now.y - was.y; mapApply(); return; }
  const other = before.find(p => p !== was); // pinch: zoom around the middle, follow it
  const d0 = Math.hypot(was.x - other.x, was.y - other.y), d1 = Math.hypot(now.x - other.x, now.y - other.y);
  const mid0 = {x: (was.x + other.x) / 2, y: (was.y + other.y) / 2}, mid1 = {x: (now.x + other.x) / 2, y: (now.y + other.y) / 2};
  mapX += mid1.x - mid0.x; mapY += mid1.y - mid0.y;
  if (d0 > 0) mapZoomAt(mid1.x, mid1.y, mapZ * d1 / d0); else mapApply();
});
const mapUp = e => {
  mapPointers.delete(e.pointerId);
  if (tokDrag && tokDrag.id === e.pointerId) { const d = tokDrag; tokDrag = null; dropToken(d, e.type === 'pointerup' ? boardPoint(e) : null); }
};
document.addEventListener('pointerup', mapUp);
document.addEventListener('pointercancel', mapUp);
document.addEventListener('dblclick', e => { if (e.target.closest && e.target.closest('#jwrap')) mapFit(); });

// The battle map (Player View): the picture (or a plain board over the internet), the grid, solid fog and the
// tokens players may see. A player drags their own character's token; the DM's app moves it.
let tokDrag = null;
function boardPoint(e) {
  const svg = document.getElementById('board'), ctm = svg && svg.getScreenCTM();
  if (!ctm) return null;
  const p = new DOMPoint(e.clientX, e.clientY).matrixTransform(ctm.inverse());
  return {x: p.x, y: p.y};
}
function boardCell(m, p) { return {col: Math.floor((p.x - m.offsetX) / m.cell), row: Math.floor((p.y - m.offsetY) / m.cell)}; }
function dropToken(d, p) {
  const m = view && view.battleMap, t = m && m.tokens.find(x => x.name === d.name);
  if (!t || !p) { render(); return; }
  const {col, row} = boardCell(m, p), off = p.x < 0 || p.y < 0 || p.x >= m.width || p.y >= m.height;
  if (off || (m.fog && !m.revealed.some(c => c[0] === col && c[1] === row))) {
    render();
    if (!off) showError('That square is hidden');
    return;
  }
  if (col === t.col && row === t.row) { render(); return; }
  t.col = col; t.row = row; // shown right away; the DM's app confirms it
  render();
  const keep = own;
  own = true;
  send({op:'moveToken', col, row});
  own = keep;
}
// Line of sight (#504): your own token's view when the map has it on (sent with your sheet), else the party's.
function mapSightFor(m) {
  if (!m.sight) return null;
  const own = mine().map(x => x.sheet.mapSight).find(s => s && s.map === m.name);
  return own || m.sight;
}
function segDist(px, py, d) {
  const dx = d[2] - d[0], dy = d[3] - d[1], l = dx * dx + dy * dy;
  const k = l ? Math.max(0, Math.min(1, ((px - d[0]) * dx + (py - d[1]) * dy) / l)) : 0;
  return Math.hypot(px - d[0] - k * dx, py - d[1] - k * dy);
}
function mapDoor(x, y) {
  const keep = own;
  own = true;
  send({op:'door', x, y});
  own = keep;
}
function tokenLabel(n) {
  const num = /\d+$/.exec(n);
  return n.charAt(0) + (num ? num[0] : n.length > 1 ? n.charAt(1) : '');
}
function battleMap(m) {
  const key = 'bm:' + m.name + '|' + m.url;
  if (key !== mapUrl) { mapUrl = key; mapZ = 1; mapX = 0; mapY = 0; }
  const W = m.width, H = m.height, c = Math.max(4, m.cell), names = mine().map(x => x.sheet.character.name);
  let g = m.url ? '<image href="' + esc(m.url) + '" width="' + W + '" height="' + H + '"/>' : '<rect width="' + W + '" height="' + H + '" class="plain"/>';
  let lines = '';
  for (let x = m.offsetX; x <= W; x += c) lines += 'M' + x + ' 0V' + H;
  for (let y = m.offsetY; y <= H; y += c) lines += 'M0 ' + y + 'H' + W;
  g += '<path d="' + lines + '" class="grid"/>';
  const sight = mapSightFor(m), P = (gx, gy) => (m.offsetX + gx * c) + ' ' + (m.offsetY + gy * c);
  if (sight) { // explored but out of sight darker, darkvision grey, dim light shaded, the unknown solid
    const known = new Set(m.revealed.map(p => p[0] + ',' + p[1]));
    const c0 = Math.floor(-m.offsetX / c), r0 = Math.floor(-m.offsetY / c), c1 = Math.floor((W - 1 - m.offsetX) / c), r1 = Math.floor((H - 1 - m.offsetY) / c);
    const paths = {fogc: '', fogd: '', fogdv: '', fogdim: ''};
    for (let col = c0; col <= c1; col++)
      for (let row = r0; row <= r1; row++) {
        const inside = col >= sight.c0 && col < sight.c0 + sight.cols && row >= sight.r0;
        const seen = inside ? sight.seen.charAt((row - sight.r0) * sight.cols + col - sight.c0) || '0' : '0';
        const cls = seen === '0' ? (known.has(col + ',' + row) ? 'fogd' : 'fogc') : seen === '1' ? 'fogdv' : seen === '2' ? 'fogdim' : '';
        if (!cls) continue;
        const x = Math.max(0, m.offsetX + col * c), y = Math.max(0, m.offsetY + row * c);
        paths[cls] += 'M' + x + ' ' + y + 'H' + Math.min(W, m.offsetX + (col + 1) * c) + 'V' + Math.min(H, m.offsetY + (row + 1) * c) + 'H' + x + 'Z';
      }
    for (const k in paths) if (paths[k]) g += '<path d="' + paths[k] + '" class="' + k + '"/>';
    for (const w of m.walls || []) g += '<path d="M' + P(w[0], w[1]) + 'L' + P(w[2], w[3]) + '" class="wall"/>';
  } else if (m.fog) {
    const open = new Set(m.revealed.map(p => p[0] + ',' + p[1]));
    const c0 = Math.floor(-m.offsetX / c), r0 = Math.floor(-m.offsetY / c), c1 = Math.floor((W - 1 - m.offsetX) / c), r1 = Math.floor((H - 1 - m.offsetY) / c);
    let fog = '';
    for (let col = c0; col <= c1; col++)
      for (let row = r0; row <= r1; row++) {
        if (open.has(col + ',' + row)) continue;
        const x = Math.max(0, m.offsetX + col * c), y = Math.max(0, m.offsetY + row * c);
        fog += 'M' + x + ' ' + y + 'H' + Math.min(W, m.offsetX + (col + 1) * c) + 'V' + Math.min(H, m.offsetY + (row + 1) * c) + 'H' + x + 'Z';
      }
    if (fog) g += '<path d="' + fog + '" class="fogc"/>';
  }
  const ring = ['var(--ok)', 'color-mix(in srgb, var(--ok), var(--warn))', 'var(--warn)', 'var(--bad)', 'var(--muted)'];
  const mineTok = m.tokens.find(t => t.player && names.includes(t.name));
  for (const d of m.doors || []) { // open or shut, never secret ones (#504, #505)
    const near = mineTok && segDist(mineTok.col + .5, mineTok.row + .5, d) <= 1.01, mx = (d[0] + d[2]) / 2, my = (d[1] + d[3]) / 2;
    g += '<g class="door' + (d[4] ? ' open' : '') + (near ? ' near' : '') + '" data-x="' + mx + '" data-y="' + my + '"><title>' +
      (near ? (d[4] ? 'Close the door' : 'Open the door') : 'A door: stand next to it to open or close it') + '</title>' +
      '<path d="M' + P(d[0], d[1]) + 'L' + P(d[2], d[3]) + '" class="hit"/>' +
      (d[4] ? '<circle cx="' + (m.offsetX + d[0] * c) + '" cy="' + (m.offsetY + d[1] * c) + '" r="' + c * .08 + '"/><circle cx="' + (m.offsetX + d[2] * c) + '" cy="' + (m.offsetY + d[3] * c) + '" r="' + c * .08 + '"/>'
            : '<path d="M' + P(d[0], d[1]) + 'L' + P(d[2], d[3]) + '" class="leaf" stroke-width="' + c * .16 + '"/><path d="M' + P(d[0], d[1]) + 'L' + P(d[2], d[3]) + '" class="core" stroke-width="' + c * .06 + '"/>') + '</g>';
  }
  const others = sight && sight.tokens ? sight.tokens : [];
  for (const t of m.tokens.concat(others)) {
    if (t.color) { // a free token (#515): an octagon in its color over its size, not in initiative
      const n = t.size || 1, fx = m.offsetX + (t.col + n / 2) * c, fy = m.offsetY + (t.row + n / 2) * c, fr = c * n * .45;
      const pts = [];
      for (let i = 0; i < 8; i++) pts.push((fx + fr * Math.cos((i + .5) * Math.PI / 4)).toFixed(1) + ',' + (fy + fr * Math.sin((i + .5) * Math.PI / 4)).toFixed(1));
      g += '<g class="tok"><title>' + esc(t.name) + '</title><polygon points="' + pts.join(' ') + '" fill="' + (/^#[0-9a-f]{6}$/i.test(t.color) ? t.color : '#c0392b') +
        '" stroke="#141414" stroke-width="' + (fr * .08) + '"/><text x="' + fx + '" y="' + fy + '" font-size="' + (fr * .8) + '" text-anchor="middle" dominant-baseline="central">' + esc(t.name.slice(0, 1)) + '</text></g>';
      continue;
    }
    const x = m.offsetX + (t.col + .5) * c, y = m.offsetY + (t.row + .5) * c, r = c * .42, own = t.player && names.includes(t.name);
    g += '<g class="tok' + (own ? ' mine' : '') + '" data-name="' + esc(t.name) + '" data-x="' + x + '" data-y="' + y + '"' + (t.down ? ' opacity=".4"' : '') + '>' +
      '<title>' + esc(t.name + (t.health ? ': ' + t.health : '') + (own ? ' (drag to move)' : '')) + '</title>' +
      // Players round, the rest rounded squares, the downed crossed out: not by color alone (#409).
      (t.player ? '<circle cx="' + x + '" cy="' + y + '" r="' + r + '"' : '<rect x="' + (x - r) + '" y="' + (y - r) + '" width="' + 2 * r + '" height="' + 2 * r + '" rx="' + r * .3 + '"') +
      ' fill="' + (t.player ? '#4080e6' : '#bf3333') + '" stroke="' + (t.current ? 'var(--accent)' : t.health ? ring[t.level] || ring[0] : '#141414') + '" stroke-width="' + (r * (t.current ? .2 : .13)) + '"/>' +
      (t.down ? '<path d="M' + (x - r * .6) + ' ' + (y - r * .6) + 'L' + (x + r * .6) + ' ' + (y + r * .6) + 'M' + (x - r * .6) + ' ' + (y + r * .6) + 'L' + (x + r * .6) + ' ' + (y - r * .6) + '" stroke="#e6e6e6" stroke-width="' + r * .12 + '"/>' : '') +
      '<text x="' + x + '" y="' + y + '" font-size="' + (r * .85) + '" text-anchor="middle" dominant-baseline="central">' + esc(tokenLabel(t.name)) + '</text></g>';
  }
  return '<h2>' + esc(m.name || 'Battle map') + '</h2><div class="jwrap bwrap" id="jwrap" style="max-width:' + W + 'px"><div class="jmap" id="jmap" style="' + mapStyle() + '">' +
    '<svg id="board" class="board" viewBox="0 0 ' + W + ' ' + H + '">' + g + '</svg></div></div>' +
    '<div class="jtools"><button onclick="mapZoomBy(1.5)" title="Zoom in">+</button><button onclick="mapZoomBy(1/1.5)" title="Zoom out">&minus;</button><button onclick="mapFit()">Fit</button></div>' +
    (m.tokens.some(t => t.player && names.includes(t.name)) ? '<p class="muted small">Drag your token to move it.' + (m.doors && m.doors.length ? ' Tap a door next to it to open or close it.' : '') + '</p><div id="error" class="small"></div>' : '');
}

function table() {
  if (!view) return '<p class="muted">Nothing shared right now.</p>';
  let h = '';
  if (view.handout && view.handout.text) h += '<h2>' + esc(view.handout.title) + '</h2><div class="pre card">' + esc(view.handout.text) + '</div>';
  else if (view.handout) h += '<h2>' + esc(view.handout.title) + '</h2>' + (view.handout.url ? '<img class="handout" src="' + esc(view.handout.url) + '" alt="">' : '<p class="muted">An image handout: see it at the table.</p>');
  else if (view.journey && !view.journey.url) h += '<h2>' + esc(view.journey.title) + '</h2><p class="muted">The journey map: see it at the table.</p>';
  else if (view.journey) {
    const j = view.journey, pts = j.path.map(p => p[0] + ',' + p[1]).join(' ');
    if (j.url !== mapUrl) { mapUrl = j.url; mapZ = 1; mapX = 0; mapY = 0; }
    h += '<h2>' + esc(j.title) + '</h2><div class="jwrap" id="jwrap"><div class="jmap" id="jmap" style="' + mapStyle() + '"><img class="handout" src="' + esc(j.url) + '" alt=""><svg viewBox="0 0 1 1" preserveAspectRatio="none">' +
         '<polyline points="' + pts + '" fill="none" stroke="#000" stroke-width="7" vector-effect="non-scaling-stroke"/>' +
         '<polyline points="' + pts + '" fill="none" stroke="#6cbf6a" stroke-width="4" vector-effect="non-scaling-stroke"/></svg>' +
         '<div class="party" style="left:' + (j.party[0] * 100) + '%;top:' + (j.party[1] * 100) + '%"></div></div></div>' +
         '<div class="jtools"><button onclick="mapZoomBy(1.5)" title="Zoom in">+</button><button onclick="mapZoomBy(1/1.5)" title="Zoom out">&minus;</button><button onclick="mapFit()">Fit</button></div>';
  }
  else if (view.battleMap && view.battleMap.width > 0) h += battleMap(view.battleMap);
  if (view.combat) {
    h += '<h2>Initiative · round ' + view.round + '</h2><div class="big">' + (view.current ? esc(view.current) + '\'s turn' : 'Another creature\'s turn') + '</div>' +
         (view.upNext ? '<div class="muted small">Up next: ' + esc(view.upNext) + '</div>' : '') + '<div class="order">';
    for (const e of view.entries)
      h += '<div class="card row' + (e.current ? ' current' : '') + '" style="' + (e.down ? 'opacity:.55' : '') + '"><span class="grow">' + (e.player && portraits[e.name] ? '<img class="portrait face" alt="" src="' + esc(portraits[e.name]) + '"> ' : '') + esc(e.name) + '</span>' +
           (e.health ? '<span class="muted">' + esc(e.health) + '</span>' : '') + (e.player && e.down && e.deathSaves ? deathSaves(e.deathSaves[0], e.deathSaves[1]) : '') + e.conditions.map(x => '<span class="chip"' + (condText[x] ? ' title="' + esc(condText[x]) + '"' : '') + '>' + esc(x) + '</span>').join('') + '</div>';
    h += '</div>';
  }
  if (!h) h = '<p class="muted">No combat or handout right now.</p>';
  return h + questBoard() + '<h2>Party rolls</h2><div id="feedList">' + feedList() + '</div>';
}
// The party's quest board: the quests the DM shows, with notes players add.
let questOpen = '', questDone = false;
function questBoard() {
  const all = view && view.quests || [];
  if (!all.length) return '';
  const done = all.filter(q => q.status === 'done' || q.status === 'failed'), list = questDone ? all : all.filter(q => !done.includes(q));
  let h = '<h2>Quest board</h2>';
  for (const q of list) {
    const open = questOpen === q.title, key = esc(JSON.stringify(q.title));
    h += '<div class="card"><div class="row" style="cursor:pointer" onclick=\'questOpen = questOpen === ' + key + ' ? "" : ' + key + '; render()\'><span class="grow"><b>' + esc(q.title) + '</b></span><span class="chip">' + esc(q.status) + '</span></div>';
    if (open) {
      h += q.text ? '<div>' + md(q.text) + '</div>' : '<p class="muted small">No details yet.</p>';
      if (mine().length) h += '<div class="row"><input id="questNote" class="grow" placeholder="Add a note for the party"><button onclick=\'addQuestNote(' + key + ')\'>Add</button></div>';
    }
    h += '</div>';
  }
  if (!list.length) h += '<p class="muted">No open quests.</p>';
  if (done.length) h += '<button onclick="questDone = !questDone; render()">' + (questDone ? 'Hide finished quests' : 'Show finished quests (' + done.length + ')') + '</button>';
  return h;
}
function addQuestNote(title) {
  const el = document.getElementById('questNote'), text = el ? el.value.trim() : '';
  if (!text) return;
  el.value = '';
  document.activeElement.blur();
  const keep = own;
  own = mine().length > 0; // the Table tab isn't a sheet, but the page is the player's own link
  send({op:'questNote', quest:title, text});
  own = keep;
}
function topTabs() {
  const table = view && (view.combat || view.handout || view.journey || view.battleMap);
  const fresh = unseenHandouts(), any = myHandouts().length;
  const camp = view && view.campaign && view.campaign.name;
  return '<div class="shown top"><button class="' + (!shown ? 'on' : '') + '" onclick="setTop(\'\')">Table' + (table ? ' •' : '') + '</button>' +
    (camp ? '<button class="' + (shown === '#campaign' ? 'on' : '') + '" onclick="setTop(\'#campaign\')">Campaign</button>' : '') +
    (any ? '<button class="' + (shown === '#handouts' ? 'on' : '') + '" onclick="setTop(\'#handouts\')">Handouts' + (fresh ? ' (' + fresh + ' new)' : '') + '</button>' : '') +
    (myWhispers() ? '<button class="' + (shown === '#whispers' ? 'on' : '') + '" onclick="setTop(\'#whispers\')">Whispers' + (unreadWhispers() && shown !== '#whispers' ? ' (' + unreadWhispers() + ' new)' : '') + '</button>' : '') +
    (myCollections().length ? '<button class="' + (shown === '#collections' ? 'on' : '') + '" onclick="setTop(\'#collections\')">Collections</button>' : '') +
    party.map(m => m.sheet.character.name).map(n => '<button class="' + (shown === n ? 'on' : '') + '" onclick=\'setTop(' + esc(JSON.stringify(n)) + ')\'>' + esc(n) + '</button>').join('') + installButton() +
    guideLink() + '<button class="aa' + (aaOpen ? ' on' : '') + '" title="Theme, text size and display" aria-label="Theme, text size and display" aria-expanded="' + aaOpen + '" onclick="aaOpen = !aaOpen; render()">Aa</button></div>' +
    aaPanel() + gameDateLine();
}
// The display menu (#407): text size in four steps, saved on this device. Reduced motion and the colorblind palette
// join it (#408, #410).
const textSizes = [['Small', 0.9], ['Normal', 1], ['Large', 1.15], ['Extra large', 1.3]];
let aaOpen = false, textSize = 1, calmSetting = null, colorblind = false; // calmSetting: '1' / '0' once chosen here
try {
  const t = parseInt(localStorage.getItem('textSize'), 10); if (t >= 0 && t < textSizes.length) textSize = t;
  calmSetting = localStorage.getItem('reduceMotion'); colorblind = localStorage.getItem('colorblind') === '1';
} catch (e) {}
function setColorblind(on) { colorblind = on; try { localStorage.setItem('colorblind', on ? '1' : '0'); } catch (e) {} applyDisplay(); render(); }
// Reduced motion (#408): no transitions, sliding panels or rolling 3D dice. Follows the system until chosen here.
function reduceMotion() {
  if (calmSetting === '1' || calmSetting === '0') return calmSetting === '1';
  return !!(window.matchMedia && matchMedia('(prefers-reduced-motion: reduce)').matches);
}
function setReduceMotion(on) { calmSetting = on ? '1' : '0'; try { localStorage.setItem('reduceMotion', calmSetting); } catch (e) {} applyDisplay(); render(); }
function applyDisplay() {
  document.documentElement.style.setProperty('--text-scale', textSizes[textSize][1]);
  document.documentElement.classList.toggle('calm', reduceMotion());
  document.documentElement.classList.toggle('cb', colorblind);
}
try { matchMedia('(prefers-reduced-motion: reduce)').addEventListener('change', () => { applyDisplay(); }); } catch (e) {}
applyDisplay();
// The display menu also closes with Escape or a click outside it (#499: opened from the sheet's ◐, it couldn't be).
document.addEventListener('keydown', e => { if (e.key === 'Escape' && aaOpen) { aaOpen = false; render(); } });
document.addEventListener('pointerdown', e => {
  if (aaOpen && !e.target.closest('.aapanel, button.aa, .themebtn')) { aaOpen = false; render(); }
});
function setTextSize(i) { textSize = i; try { localStorage.setItem('textSize', String(i)); } catch (e) {} applyDisplay(); render(); }
function aaPanel() {
  if (!aaOpen) return '';
  return '<div class="card aapanel"><button class="link muted aaclose" title="Close" aria-label="Close" onclick="aaOpen = false; render()">×</button>' + (THEMES.length ? '<div class="muted small">Theme</div>' + themeSwatches() : '') +
    '<div class="row"><span class="muted small">Text size</span><span class="seg">' +
    textSizes.map((t, i) => '<button class="' + (i === textSize ? 'on' : '') + '" style="font-size:' + t[1] + 'em" onclick="setTextSize(' + i + ')">' + t[0] + '</button>').join('') +
    '</span></div>' +
    '<label class="row"><input type="checkbox"' + (reduceMotion() ? ' checked' : '') + ' onchange="setReduceMotion(this.checked)"> Reduce motion' +
    '<span class="muted small">no rolling dice, sliding panels or fades' + (calmSetting === null ? ' (following your device)' : '') + '</span></label>' +
    '<label class="row"><input type="checkbox"' + (colorblind ? ' checked' : '') + ' onchange="setColorblind(this.checked)"> Colorblind-safe colors' +
    '<span class="muted small">blue, yellow and vermillion instead of green, amber and red</span></label></div>';
}
// Today's in-game date (#403): the date alone, as the DM's calendar has it.
function gameDateLine() {
  const d = view && typeof view.gameDate === 'string' && view.gameDate.trim();
  return d ? '<div class="gamedate fit">\u{1F4C5} ' + esc(d) + '</div>' : '';
}
// Combat on every tab: "Your turn" on the player's own turn; before combat, their initiative.
function mine() { return party.filter(m => m.own); }
// The your-turn alert (#389): a short chime and a phone vibration when your turn comes. On by default; muted per
// device. Browsers only play sound after a tap on the page, so the first tap unlocks it.
let turnSound = true, lastTurnKey = null, audioCtx = null;
try { turnSound = localStorage.getItem('turnSound') !== '0'; } catch (e) {}
function setTurnSound(on) { turnSound = on; try { localStorage.setItem('turnSound', on ? '1' : '0'); } catch (e) {} render(); }
function unlockAudio() {
  try { if (!audioCtx) audioCtx = new (window.AudioContext || window.webkitAudioContext)(); if (audioCtx.state === 'suspended') audioCtx.resume(); } catch (e) {}
}
document.addEventListener('pointerdown', unlockAudio, { once: true });
function chime() {
  try { if (navigator.vibrate) navigator.vibrate([180, 90, 180]); } catch (e) {}
  if (!audioCtx || audioCtx.state !== 'running') return;
  const t = audioCtx.currentTime;
  [[784, 0], [1047, 0.16]].forEach(([f, at]) => { // two rising notes
    const o = audioCtx.createOscillator(), g = audioCtx.createGain();
    o.type = 'sine'; o.frequency.value = f;
    g.gain.setValueAtTime(0.0001, t + at); g.gain.exponentialRampToValueAtTime(0.25, t + at + 0.02); g.gain.exponentialRampToValueAtTime(0.0001, t + at + 0.45);
    o.connect(g).connect(audioCtx.destination); o.start(t + at); o.stop(t + at + 0.5);
  });
}
// Chimes when the turn becomes one of yours (not when the page opens on it).
function turnAlert(names) {
  const key = view && view.combat && view.current && names.includes(view.current) ? (view.round || 0) + '|' + view.current : '';
  if (lastTurnKey !== null && key && key !== lastTurnKey && turnSound) chime();
  lastTurnKey = key;
}
function soundButton() {
  return '<button class="link" title="' + (turnSound ? 'Mute the your-turn chime' : 'Turn the your-turn chime on') + '" onclick="setTurnSound(' + !turnSound + ')">' + (turnSound ? '🔔' : '🔕') + '</button>';
}
// The concentration save notice (#390): after a hit while concentrating, the DC to keep it. Only a notice; the player
// rolls however they like. It stays until dismissed or concentration ends; a new hit replaces the DC.
function concentrationBanner() {
  return mine().map(m => m.sheet.character).filter(c => c.concentrationSaveDc > 0 && c.concentration).map(c =>
    '<div class="card yourturn row conc"><span class="grow">' + (mine().length > 1 ? esc(c.name) + ': ' : '') +
    'Make a <b>DC ' + c.concentrationSaveDc + ' Constitution save</b> to keep concentrating on ' + esc(c.concentration) + '</span>' +
    '<button class="link" title="Dismiss" onclick="send({op:\'dismissConcentrationSave\'})">×</button></div>').join('');
}
function turnBanner() { return concentrationBanner() + combatBanner(); }
function combatBanner() {
  if (!view || !view.entries) return '';
  const names = mine().map(m => m.sheet.character.name);
  turnAlert(names);
  if (view.combat) return view.current && names.includes(view.current) ? '<div class="card yourturn row"><span class="grow">⚔ Your turn, ' + esc(view.current) + '!</span>' + soundButton() + '</div>' : '';
  return mine().filter(m => view.entries.some(e => e.player && e.name === m.sheet.character.name)).map(m => {
    const c = m.sheet.character, i = names.indexOf(c.name);
    return '<div class="card row">⚔ <span class="grow">Combat is about to start: <b>' + esc(c.name) + '</b>, your initiative</span>' +
      '<input type="number" id="ini' + i + '" style="width:5em" placeholder="' + sign(derive(c).initiative) + '">' +
      '<button onclick="setInitiative(' + i + ')">Set</button><button onclick="rollInitiative(' + i + ')" title="Roll ' + sign(derive(c).initiative) + '">Roll</button>' + soundButton() + '</div>';
  }).join('');
}
function setInitiative(i) {
  const v = parseInt(document.getElementById('ini' + i).value, 10);
  if (!isNaN(v)) { document.activeElement.blur(); send({op:'initiative', value:v}); }
}
function rollInitiative(i) {
  const c = mine()[i].sheet.character, keep = sheet;
  sheet = mine()[i].sheet; // d20() reads the sheet for 2024 exhaustion
  roll(d20(derive(c).initiative), 'Initiative');
  sheet = keep;
}
// The campaign page for players: what the DM wrote (description, schedule, house rules, links) and the party.
function campaignPage() {
  const k = view.campaign;
  let h = '<h1 style="margin-top:0">' + esc(k.name) + '</h1>';
  if (k.description) h += '<div>' + md(k.description) + '</div>';
  if (k.schedule) h += '<h2>Schedule</h2><div>' + md(k.schedule) + '</div>';
  if (k.rules) h += '<h2>House rules</h2><div>' + md(k.rules) + '</div>';
  if (k.links) h += '<h2>Links</h2><div>' + md(k.links) + '</div>';
  h += '<h2>The party</h2>';
  for (const m of party) {
    const c = m.sheet.character, d = derive(c);
    h += '<div class="item"><button class="nm" style="font-weight:600" onclick=\'setTop(' + esc(JSON.stringify(c.name)) + ')\'>' + esc(c.name) + '</button> <span class="muted small">' +
      esc(['Level ' + d.level + ' ' + d.classLine, c.species, c.player ? 'played by ' + c.player : ''].filter(Boolean).join(' · ')) + '</span></div>';
  }
  if (!party.length) h += '<p class="muted">No characters yet.</p>';
  // The party's numbers over the campaign (the DM's app counts them as you play).
  const st = (view && view.stats) || [];
  if (st.length) {
    h += '<h2>Party stats</h2><table><tr><th>Character</th><th>Nat 20</th><th>Nat 1</th><th>Damage</th><th>Biggest hit</th><th>Kills</th><th>Gold</th></tr>' +
      st.map(x => '<tr><td>' + esc(x.name) + '</td><td>' + x.nat20 + '</td><td>' + x.nat1 + '</td><td>' + x.damage + '</td><td>' + x.biggestHit + '</td><td>' + x.kills + '</td><td>' + x.gold + ' gp</td></tr>').join('') +
      '</table>';
  }
  return h;
}
function setTop(name) { shown = name; try { localStorage.setItem('shown', name); } catch (e) {} render(); window.scrollTo(0, 0); }
function feedLine(x) { return (x.who ? x.who + ': ' : '') + x.text; }
// The footer: the party's latest rolls (yours included), newest first.
// A natural 20 or 1 on a d20 ("1d20 [20]", "2d20kh1 [20, (5)]"; dropped dice are in () or ~ ~): 20, 1 or 0.
function natural(text) {
  const m = /\b\d*d20(?:k[hl]1)?\s*\[([^\]]*)\]/.exec(text || '');
  if (!m) return 0;
  const kept = m[1].split(',').map(x => x.trim()).filter(x => /^\d/.test(x)).map(x => parseInt(x, 10));
  return kept.length === 1 && (kept[0] === 20 || kept[0] === 1) ? kept[0] : 0;
}
// The newest roll flashes gold (20) or red (1) for a moment; your own also buzzes the phone.
let flashKey = '', flashUntil = 0, flashNat = 0;
function checkFlash() {
  if (!feed.length) return;
  const key = feed[0].time + '|' + feedLine(feed[0]);
  if (key === flashKey) return;
  const first = flashKey === '';
  flashKey = key;
  if (!first) throwDice(feed[0]);
  const nat = natural(feed[0].text);
  if (!nat || first) return; // not on the rolls already there when the page opens
  flashNat = nat;
  flashUntil = Date.now() + 2500;
  setTimeout(renderFeed, 2600);
  const me = sheet && own ? sheet.character.name : '';
  if (me && feedLine(feed[0]).indexOf(me) === 0 && navigator.vibrate) navigator.vibrate(nat === 20 ? [60, 40, 60] : 200);
}
// 3D dice: each new roll in the feed tumbles across the screen as polyhedra in the roller's dice color, then
// shows the numbers. The shapes are the convex hulls of their corner points.
let dice3d = true;
try { dice3d = localStorage.getItem('dice3d') !== '0'; } catch (e) {}
const PHI = (1 + Math.sqrt(5)) / 2, DIE_SHAPES = {};
function dieCorners(sides) {
  const v = [], s = [-1, 1];
  if (sides === 4) return [[1, 1, 1], [1, -1, -1], [-1, 1, -1], [-1, -1, 1]];
  if (sides === 6) { for (const a of s) for (const b of s) for (const c of s) v.push([a, b, c]); return v; }
  if (sides === 8) return [[1.3, 0, 0], [-1.3, 0, 0], [0, 1.3, 0], [0, -1.3, 0], [0, 0, 1.3], [0, 0, -1.3]];
  if (sides === 12) {
    for (const a of s) for (const b of s) for (const c of s) v.push([a, b, c]);
    for (const a of s) for (const b of s) v.push([0, a / PHI, b * PHI], [a / PHI, b * PHI, 0], [a * PHI, 0, b / PHI]);
    return v.map(p => p.map(x => x * 0.75));
  }
  if (sides === 20) { for (const a of s) for (const b of s) v.push([0, a, b * PHI], [a, b * PHI, 0], [a * PHI, 0, b]); return v.map(p => p.map(x => x * 0.72)); }
  // d10 (and d100): a pentagonal trapezohedron.
  v.push([0, 1.3, 0], [0, -1.3, 0]);
  for (let k = 0; k < 10; k++) v.push([Math.cos(k * Math.PI / 5) * 1.1, k % 2 ? -0.13 : 0.13, Math.sin(k * Math.PI / 5) * 1.1]);
  return v;
}
function dieShape(sides) {
  const key = [4, 6, 8, 12, 20].includes(sides) ? sides : 10;
  if (DIE_SHAPES[key]) return DIE_SHAPES[key];
  const v = dieCorners(key), faces = [], seen = new Set();
  const sub = (a, b) => [a[0] - b[0], a[1] - b[1], a[2] - b[2]], dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
  const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
  for (let i = 0; i < v.length; i++) for (let j = i + 1; j < v.length; j++) for (let k = j + 1; k < v.length; k++) {
    let n = cross(sub(v[j], v[i]), sub(v[k], v[i]));
    const len = Math.hypot(...n);
    if (len < 1e-6) continue;
    n = n.map(x => x / len);
    const d = dot(n, v[i]);
    let above = 0, below = 0;
    for (const p of v) { const e = dot(n, p) - d; if (e > 0.03) above++; else if (e < -0.03) below++; }
    if (above && below) continue;
    if (above) { n = n.map(x => -x); }
    const on = v.map((p, idx) => [p, idx]).filter(([p]) => Math.abs(dot(n, p) - dot(n, v[i])) <= 0.03).map(([, idx]) => idx);
    const id = on.slice().sort((a, b) => a - b).join(',');
    if (seen.has(id)) continue;
    seen.add(id);
    const c = on.reduce((m, idx) => [m[0] + v[idx][0] / on.length, m[1] + v[idx][1] / on.length, m[2] + v[idx][2] / on.length], [0, 0, 0]);
    const u = sub(v[on[0]], c), w = cross(n, u);
    on.sort((a, b) => Math.atan2(dot(sub(v[a], c), w), dot(sub(v[a], c), u)) - Math.atan2(dot(sub(v[b], c), w), dot(sub(v[b], c), u)));
    faces.push({idx:on, n});
  }
  return DIE_SHAPES[key] = {v, faces};
}
// The dice in a roll's text ("2d20kh1 [17, (4)] + 1d6 [3]"): [{sides, value, dropped}].
function rollDice(text) {
  const out = [], re = /\d*d(\d+)\S*\s*\[([^\]]*)\]/g;
  let m;
  while ((m = re.exec(text || '')) && out.length < 8)
    for (const v of m[2].split(',').map(x => x.trim()).filter(Boolean)) {
      if (out.length >= 8) break;
      out.push({sides:+m[1], value:v.replace(/[()~]/g, ''), dropped:/^[(~]/.test(v)});
    }
  return out;
}
let diceAnim = null;
function throwDice(x) {
  if (!dice3d || reduceMotion()) return;
  const list = rollDice(x.text);
  if (!list.length) return;
  const who = rollParts(x).who, m = party.find(p => p.sheet.character.name === who);
  const color = x.who === 'DM' ? '#777777' : (m && m.sheet.character.diceColor) || '#b8862b';
  let cv = document.getElementById('dice3d');
  if (!cv) {
    cv = document.createElement('canvas');
    cv.id = 'dice3d';
    cv.style.cssText = 'position:fixed;left:0;right:0;bottom:5.5em;margin:auto;width:min(96vw,560px);height:150px;pointer-events:none;z-index:6';
    document.body.appendChild(cv);
  }
  const dpr = window.devicePixelRatio || 1;
  cv.width = cv.clientWidth * dpr; cv.height = cv.clientHeight * dpr;
  diceAnim = {start:performance.now(), color, dice:list.map((d, i) => ({...d, ax:Math.random() * 6, ay:Math.random() * 6, vx:8 + Math.random() * 6, vy:6 + Math.random() * 6, i}))};
  requestAnimationFrame(drawDice);
}
function shade(hex, f) {
  const n = parseInt(hex.slice(1), 16), c = [n >> 16, (n >> 8) & 255, n & 255].map(x => Math.max(0, Math.min(255, Math.round(x * f))));
  return 'rgb(' + c.join(',') + ')';
}
function drawDice(now) {
  const a = diceAnim, cv = document.getElementById('dice3d');
  if (!a || !cv) return;
  const t = (now - a.start) / 1000, ctx = cv.getContext('2d'), W = cv.width, H = cv.height, n = a.dice.length;
  ctx.clearRect(0, 0, W, H);
  if (t > 2.6) { cv.remove(); diceAnim = null; return; }
  ctx.globalAlpha = t > 2.2 ? Math.max(0, (2.6 - t) / 0.4) : 1;
  const roll = Math.min(1, t / 1.1), ease = 1 - Math.pow(1 - roll, 3), size = Math.min(H * 0.32, W / (n * 2.6));
  for (const d of a.dice) {
    const cx = W / 2 + (d.i - (n - 1) / 2) * size * 2.5 - (1 - ease) * W * 0.35, cy = H / 2 + Math.sin(ease * Math.PI * 2) * (1 - ease) * H * 0.25;
    const rx = d.ax + d.vx * ease, ry = d.ay + d.vy * ease, sx = Math.sin(rx), cxr = Math.cos(rx), sy = Math.sin(ry), cyr = Math.cos(ry);
    const rot = p => { const y = p[1] * cxr - p[2] * sx, z = p[1] * sx + p[2] * cxr; return [p[0] * cyr + z * sy, y, -p[0] * sy + z * cyr]; };
    const shape = dieShape(d.sides), pts = shape.v.map(rot);
    const faces = shape.faces.map(f => ({f, n:rot(f.n), z:f.idx.reduce((s, k) => s + pts[k][2], 0) / f.idx.length})).filter(o => o.n[2] > 0).sort((p, q) => p.z - q.z);
    for (const o of faces) {
      ctx.beginPath();
      o.f.idx.forEach((k, j) => { const X = cx + pts[k][0] * size, Y = cy - pts[k][1] * size; if (j) ctx.lineTo(X, Y); else ctx.moveTo(X, Y); });
      ctx.closePath();
      ctx.fillStyle = shade(a.color, (d.dropped ? 0.45 : 0.55) + 0.6 * Math.max(0, o.n[2] * 0.8 + o.n[1] * 0.3));
      ctx.fill();
      ctx.strokeStyle = shade(a.color, 0.35);
      ctx.lineWidth = Math.max(1, size / 30);
      ctx.stroke();
    }
    if (roll >= 1) { // settled: the number
      ctx.font = 'bold ' + Math.round(size * 0.8) + 'px Georgia, serif';
      ctx.textAlign = 'center'; ctx.textBaseline = 'middle';
      ctx.lineWidth = Math.max(2, size / 10); ctx.strokeStyle = 'rgba(0,0,0,.75)';
      ctx.strokeText(d.value, cx, cy); ctx.fillStyle = d.dropped ? '#bbb' : '#fff'; ctx.fillText(d.value, cx, cy);
    }
  }
  ctx.globalAlpha = 1;
  requestAnimationFrame(drawDice);
}
function renderFeed() {
  let r = '';
  checkFlash();
  const flash = Date.now() < flashUntil ? (flashNat === 20 ? ' nat20' : ' nat1') : '';
  const natMark = flash ? (flashNat === 20 ? '★ Natural 20! ' : '☠ Natural 1. ') : ''; // not by color alone (#409)
  if (feed.length) r = '<div class="last' + flash + '">' + natMark + esc(feedLine(feed[0])) + ' <span class="muted small">' + esc(feed[0].time) + '</span></div>' +
    feed.slice(1, 3).map(x => '<div class="muted small">' + esc(feedLine(x)) + '</div>').join('');
  else r = '<span class="muted small">' + (party.some(m => m.own) ? 'Tap a score, save, skill or attack on your sheet to roll. The whole party sees the rolls.' : 'The party\'s rolls show here.') + '</span>';
  // Hidden on this device (#500): the bar stays away, new rolls included; only the DM's-app-closed notice shows.
  if (!rollBar) r = '';
  else r = '<button class="link muted barclose" title="Hide this bar on this device (the Rolls panel keeps every roll)" aria-label="Hide the roll bar" onclick="event.stopPropagation(); setRollBar(false)">×</button>' + r;
  if (!appOnline) r = '<div class="small" style="color:var(--warn)">The DM\'s app is closed: your changes are saved and reach the DM when it opens.</div>' + r;
  document.body.classList.toggle('nobar', !rollBar && appOnline);
  document.getElementById('rolls').innerHTML = r;
  const list = document.getElementById('feedList');
  if (list) list.innerHTML = feedList();
  const side = document.getElementById('feedSide');
  if (side) side.innerHTML = (rollBar ? '' : '<p class="small"><button class="link" onclick="setRollBar(true)">Show the roll bar</button> <span class="muted">(hidden on this device)</span></p>') + feedSideHtml();
}
let rollBar = true;
try { rollBar = localStorage.getItem('rollBar') !== '0'; } catch (e) {}
function setRollBar(on) {
  rollBar = on;
  try { localStorage.setItem('rollBar', on ? '1' : '0'); } catch (e) {}
  renderFeed();
  fitSheet();
}
// The roll feed sidebar, like D&D Beyond's game log: filter by player and kind; tap a roll for its dice.
let feedWho = '', feedKind = '', feedOpenKey = '';
function rollParts(x) {
  const t = x.text || '', m = /^(.*?): (.*)$/.exec(t);
  const who = x.who === 'DM' ? 'DM' : m ? m[1] : '';
  const rest = x.who === 'DM' ? t : m ? m[2] : t;
  const at = rest.search(/(^|: )[^:]*\[[^\]]*\][^:]*=\s*-?\d+\s*$/);
  const label = at > 0 ? rest.slice(0, at) : '';
  const roll = at > 0 ? rest.slice(at).replace(/^: /, '') : rest;
  return {who, label, roll};
}
function rollKindOf(label) { // core rollKind
  const l = label.toLowerCase();
  if (/damage|\(critical\)|sneak attack/.test(l)) return 'damage';
  if (/attack|to hit/.test(l)) return 'attack';
  if (/save|saving throw/.test(l)) return 'save';
  if (/check|initiative/.test(l) || SKILLS.some(([n]) => l.indexOf(n.toLowerCase()) === 0) ||
      ['strength', 'dexterity', 'constitution', 'intelligence', 'wisdom', 'charisma'].some(a => l.indexOf(a) === 0)) return 'check';
  return 'other';
}
// "2d20kh1 [17, (4)] + 5 = 22": each die (dropped ones struck through), the modifiers and the total.
function rollDetails(roll) {
  let h = '<div class="dets">';
  const re = /(\d*d\d+\S*)\s*\[([^\]]*)\]/g;
  let m;
  while ((m = re.exec(roll))) {
    const sides = (/d(\d+)/.exec(m[1]) || [])[1];
    h += '<div><span class="muted">' + esc(m[1]) + '</span> ' + m[2].split(',').map(v => v.trim()).filter(Boolean).map(v => {
      const dropped = /^[(~]/.test(v), n = parseInt(v.replace(/[()~]/g, ''), 10);
      const cls = dropped ? ' drop' : sides === '20' && n === 20 ? ' crit' : sides === '20' && n === 1 ? ' fail' : '';
      return '<span class="die' + cls + '" title="' + (dropped ? 'dropped' : 'd' + sides) + '">' + esc(v.replace(/[()~]/g, '')) + '</span>';
    }).join('') + '</div>';
  }
  const mods = roll.replace(re, '').replace(/=\s*-?\d+\s*$/, '').match(/[+-]\s*\d+(?!\s*d)/g);
  if (mods) h += '<div><span class="muted">Modifiers</span> ' + esc(mods.map(x => x.replace(/\s+/g, '')).join(' ')) + '</div>';
  const total = /=\s*(-?\d+)\s*$/.exec(roll);
  if (total) h += '<div><span class="muted">Total</span> <b>' + total[1] + '</b></div>';
  return h + '</div>';
}
function feedSideHtml() {
  if (!feed.length) return '<p class="muted small">No rolls yet.</p>';
  const parts = feed.map(x => Object.assign(rollParts(x), {x}));
  const people = [...new Set(parts.map(p => p.who).filter(Boolean))];
  let h = '<div class="row small" style="margin-bottom:6px"><select onchange="feedWho = this.value; renderFeed()"><option value="">Everyone</option>' +
    people.map(n => '<option' + (feedWho === n ? ' selected' : '') + '>' + esc(n) + '</option>').join('') + '</select>' +
    '<select onchange="feedKind = this.value; renderFeed()">' + [['', 'All rolls'], ['attack', 'Attacks'], ['damage', 'Damage'], ['save', 'Saves'], ['check', 'Checks'], ['other', 'Other']]
      .map(([k, n]) => '<option value="' + k + '"' + (feedKind === k ? ' selected' : '') + '>' + n + '</option>').join('') + '</select></div>';
  const shownList = parts.filter(p => (!feedWho || p.who === feedWho) && (!feedKind || rollKindOf(p.label) === feedKind));
  if (!shownList.length) return h + '<p class="muted small">No rolls match.</p>';
  for (const p of shownList) {
    const key = p.x.time + '|' + p.x.text, open = key === feedOpenKey;
    h += '<div class="entry small" style="cursor:pointer" onclick=\'feedOpenKey = feedOpenKey === ' + esc(JSON.stringify(key)) + ' ? "" : ' + esc(JSON.stringify(key)) + '; renderFeed()\'>' +
      '<span class="muted">' + esc(p.x.time) + (p.who ? ' · ' + esc(p.who) : '') + '</span><div class="r">' + (p.label ? '<b>' + esc(p.label) + '</b> ' : '') + esc(p.roll) + '</div>' +
      (open ? rollDetails(p.roll) : '') + '</div>';
  }
  return h;
}
function toggleFeed(on) {
  document.body.classList.toggle('feedopen', on);
  try { localStorage.setItem('feedOpen', on ? '1' : '0'); } catch (e) {}
}
// The dice roller: a sidebar on the left (your own sheet only), like the feed on the right.
function toggleDice(on) {
  document.body.classList.toggle('diceopen', on);
  try { localStorage.setItem('diceOpen', on ? '1' : '0'); } catch (e) {}
}
function renderDice() {
  const el = document.getElementById('diceSide');
  document.body.classList.toggle('canroll', !!(sheet && own && !lvl && !editing));
  if (!el || !sheet || !own) return;
  const a = document.activeElement;
  if (a && a.id === 'formula') return; // typing a formula
  el.innerHTML = dice(sheet.character);
}
document.addEventListener('click', e => { // a tap beside a slide-in closes it
  if (window.innerWidth >= 1200 || !e.target.closest) return;
  if (document.body.classList.contains('feedopen') && !e.target.closest('#feed, #rolls, #feedBtn')) toggleFeed(false);
  if (document.body.classList.contains('diceopen') && !e.target.closest('#dice, #diceBtn')) toggleDice(false);
});
(function () {
  let stored = null, dice = null;
  try { stored = localStorage.getItem('feedOpen'); dice = localStorage.getItem('diceOpen'); } catch (e) {}
  if (stored === '1' || (stored === null && window.innerWidth >= 1200)) document.body.classList.add('feedopen');
  if (dice === '1' || (dice === null && window.innerWidth >= 1200)) document.body.classList.add('diceopen');
})();
function feedList() {
  if (!feed.length) return '<p class="muted small">No rolls yet.</p>';
  return feed.map(x => '<div class="row small"><span class="muted">' + esc(x.time) + '</span><span class="grow">' + esc(feedLine(x)) + '</span></div>').join('');
}
