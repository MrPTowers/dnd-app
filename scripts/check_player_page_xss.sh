#!/bin/bash
# Script-injection check over the player page (#462): copies the characters with HTML and script added to every text
# field, then opens every tab of each one's own page in headless Edge (WSL), clicking every button. Prints any field
# that became markup or ran. Build first (player_page_preview).
# Usage: scripts/check_player_page_xss.sh <characters folder of a vault copy>
set -u
src=$1 work=$(mktemp -d)
edge="/mnt/c/Program Files (x86)/Microsoft/Edge/Application/msedge.exe"
mkdir -p "$work/chars"
python3 - "$src" "$work/chars" <<'PY'
import json, sys, os, glob
src, out = sys.argv[1], sys.argv[2]
n = 0
def mut(v, key=''):
    global n
    if isinstance(v, dict): return {k: mut(x, k) for k, x in v.items()}
    if isinstance(v, list): return [mut(x, key) for x in v]
    if isinstance(v, str) and key != 'format':
        n += 1; k = 'f%d' % n
        return v + "');window.__xj=(window.__xj||'')+' " + k + "';//\"'><i data-xss=" + k + "></i>"
    return v
for f in glob.glob(os.path.join(src, '*.json')):
    j = json.load(open(f))
    if isinstance(j, dict) and j.get('name'): json.dump(mut(j), open(os.path.join(out, os.path.basename(f)), 'w'))
PY
win=$(wslpath -w "$work" | sed 's|\\|/|g')
problems=0
for file in "$work"/chars/*.json; do
    who=$(python3 -c "import json,sys;print(json.load(open(sys.argv[1]))['name'])" "$file")
    ./build/player_page_preview "$work/chars" "$work/page.html" "$who" tools/player_page_preview/xss_check.js </dev/null || continue
    query=$(python3 -c "import urllib.parse,sys;print(urllib.parse.quote(sys.argv[1]))" "$who")
    for tab in actions spells inventory features background notes companions; do
        report=$(timeout 120 "$edge" --headless --disable-gpu --virtual-time-budget=400000 --window-size=900,1600 \
            --dump-dom "file:///$win/page.html?shown=$query&only=$tab" 2>/dev/null </dev/null |
            python3 -c "import sys,re,html;m=re.findall(r'<pre id=\"xss-report\"[^>]*>([^<]*)</pre>',sys.stdin.read(),re.S);t=html.unescape(m[-1]) if m else 'no report';print('\n'.join(t.split('\n')[1:]).strip() if ' stage=DONE ' in t else 'did not finish')")
        if [ -n "$report" ]; then
            echo "== ${who%%\'*}, $tab"
            echo "$report"
            problems=$((problems + 1))
        fi
    done
done
rm -rf "$work"
echo "$problems tab(s) with problems"
[ "$problems" -eq 0 ]
