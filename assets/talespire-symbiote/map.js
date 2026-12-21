// Map tab (#510): the generated map open in the app's battle map, as a reference while building it in TaleSpire,
// with its room numbers and the room key. Only the DM's Symbiote has it.
'use strict';

const mapTab = { shown: '' };

function renderMapRef(state) {
  const el = document.getElementById('mapRef');
  const ref = state && state.mapRef;
  if (!ref) {
    mapTab.shown = '';
    el.innerHTML = '<p class="muted">Open a generated map in the app\'s battle map (Generate...) to see it here, ' +
      'numbered, with its room key.</p>';
    return;
  }
  const stamp = ref.v + JSON.stringify(ref.rooms);
  if (stamp === mapTab.shown) return;
  mapTab.shown = stamp;
  const src = base(toolbox.port) + 'map?v=' + encodeURIComponent(ref.v);
  let html = '<h2 class="fit" title="' + esc(ref.name) + '">' + esc(ref.name) + '</h2>' +
    '<p class="muted">' + ref.w + ' \u00d7 ' + ref.h + ' squares</p>' +
    '<div class="mapref"><img alt="" src="' + esc(src) + '">';
  for (const r of ref.rooms)
    html += '<span class="roomno" style="left:' + (r.x * 100).toFixed(2) + '%;top:' + (r.y * 100).toFixed(2) +
      '%">' + r.n + '</span>';
  html += '</div><ol class="roomkey">';
  for (const r of ref.rooms)
    html += '<li value="' + r.n + '">' + (r.name ? '<b>' + esc(r.name) + '.</b> ' : '') +
      (r.key ? esc(r.key) : '<span class="muted">(empty)</span>') + '</li>';
  el.innerHTML = html + '</ol>';
}

onAppState(renderMapRef);
