#!/bin/bash
# Takes the pictures in docs/screenshots again (the README, the help pages and the help site): made-up data from
# scripts/make_demo_vault.py, never a real vault. Run it when a page in them changes. Build first (with
# player_page_preview).
# Usage: [CHROME=<Chrome or Edge>] scripts/make_screenshots.sh <5etools data folder> [out dir]
set -eu
rules=$(realpath "$1") out=$(realpath "${2:-docs/screenshots}")
chrome=${CHROME:-$(command -v google-chrome || command -v chromium || true)}
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
scripts/make_demo_vault.py "$work/vault" >/dev/null
campaign="Brine Reaches/Campaigns/The Drowned Bell"
seed="$work/seed"
cp -r "$work/vault/.seed" "$work/fight"
mkdir "$seed"
echo "fivetools_data_dir=$rules" >"$seed/settings.conf"
cp "$seed/settings.conf" "$work/fight/"
shot() { # name page size [more options]
    local name=$1 page=$2 size=$3
    shift 3
    ./build/DND-App --vault "$work/vault" --campaign "$campaign" --page "$page" --size "$size" --keep-settings \
        --seed-config "$seed" --frames 420 --screenshot "$out/$name.png" "$@"
}
shot home home 1280x800
shot characters characters 1280x800
shot session session 1280x800
shot reference reference 1280x800 --show "ref:creature:Bandit Captain|MM"
shot music music 1280x800 --ambience "Stormy harbor" --now-playing "Fog Bell"
seed="$work/fight"
shot encounter encounter 1280x960
echo "localStorage.setItem('shown', 'Sefi Moonwater')" >"$work/open.js"
./build/player_page_preview "$work/vault/$campaign/DnD Toolbox/Characters" "$work/page.html" "Sefi Moonwater" \
    "$work/open.js" "$rules"
"$chrome" --headless --no-sandbox --disable-gpu --hide-scrollbars --force-dark-mode --blink-settings=preferredColorScheme=0 \
    --virtual-time-budget=3000 --window-size=500,960 --screenshot="$out/player-page.png" \
    "file://$work/page.html" 2>/dev/null
echo "Pictures in $out: look at each one"
