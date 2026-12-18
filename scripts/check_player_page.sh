#!/bin/bash
# Overflow check over the player page (tools/player_page_preview): each character's own page, every tab, at
# two widths and a desktop window (1440x900, the one-screen layout), rendered by headless Edge (WSL). Prints what doesn't fit. Build first (player_page_preview).
# Usage: scripts/check_player_page.sh <characters folder of a vault copy> [out dir]
set -u
chars=$1 out=${2:-$(mktemp -d)}
edge="/mnt/c/Program Files (x86)/Microsoft/Edge/Application/msedge.exe"
mkdir -p "$out"
win=$(wslpath -w "$out")
base="file:$(echo "$win" | sed 's|\\|/|g')"
problems=0
for file in "$chars"/*.json; do
    who=$(python3 -c "import json,sys;print(json.load(open(sys.argv[1])).get('name',''))" "$file")
    [ -z "$who" ] && continue
    page="${who// /_}.html"
    # With the 5etools data (scripts/fetch_5etools.sh), the spells get their details and upcast rows (#495).
    ./build/player_page_preview "$chars" "$out/$page" "$who" tools/player_page_preview/overflow_check.js \
        $([ -d assets/5etools/data ] && echo assets/5etools/data) || continue
    query=$(python3 -c "import urllib.parse,sys;print(urllib.parse.quote(sys.argv[1]))" "$who")
    for tab in actions spells inventory features background notes collections; do
        # Two scrolling widths, then a desktop window where the sheet fits the screen (#494).
        for size in 600,1600 900,1600 1440,900; do
            width=${size%,*}
            # "collections": the Collections tab (a shared Reference collection), opened on its first entry.
            url="$base/$page?shown=$query&tab=$tab"
            [ "$tab" = collections ] && url="$base/$page?shown=%23collections&open=c1"
            report=$(timeout 60 "$edge" --headless --disable-gpu --virtual-time-budget=4000 --window-size=$size \
                --dump-dom "$url" 2>/dev/null |
                python3 -c "import sys,re,html;m=re.findall(r'<pre id=\"overflow-report\"[^>]*>([^<]*)</pre>',sys.stdin.read(),re.S);print(html.unescape(m[-1]) if m else 'no report')")
            if [ "$report" != "OK" ]; then
                echo "== $who, $tab, ${width}px"
                echo "$report"
                problems=$((problems + 1))
            fi
        done
    done
done
echo "$problems page(s) with problems"
[ "$problems" -eq 0 ]
