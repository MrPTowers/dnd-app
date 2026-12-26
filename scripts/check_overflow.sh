#!/bin/bash
# Overflow check over every page of the app (src/ui/overflow_check.h): renders each page at a wide and a
# narrow size with --screenshot and prints what doesn't fit its container. Use a copy of the vault.
# Usage: scripts/check_overflow.sh <vault copy> <campaign path in the vault> [out dir]
# ZOOM=0.8 or ZOOM=1.5 checks at that zoom (#406); the sizes are the window's, so a zoomed check is a smaller screen.
# SEED=<folder> seeds the settings folder (--seed-config), e.g. the demo vault's .seed with a fight in the tracker
# (#479): an empty tracker hides the combatant rows.
# ONLY=pages, ONLY=setup or ONLY=help checks only the app's pages, the setup, or the help pages in the panel beside
# Home (#228).
set -u
vault=$1 campaign=$2 out=${3:-$(mktemp -d)}
mkdir -p "$out"
ids=$(grep -oE '^\s*\{"[a-z_]+", ICON_' src/ui/application.cpp | grep -oE '"[a-z_]+"' | tr -d '"')
# JOBS windows at a time (default 4): opening twenty at once can hang WSLg's display (#312). A page that takes over
# two minutes is reported as stuck.
jobs=${JOBS:-4}
for size in ${SIZES:-1400x900 1100x760 820x600}; do
    [ "${ONLY:-pages}" = pages ] || break
    for id in $ids settings; do
        while [ "$(jobs -rp | wc -l)" -ge "$jobs" ]; do wait -n; done
        (timeout 120 ./build/DND-App --vault "$vault" --campaign "$campaign" --page "$id" --size "$size" --frames 90 \
            ${ZOOM:+--zoom $ZOOM} ${SEED:+--seed-config "$SEED"} --screenshot "$out/${id}_$size.png" >"$out/${id}_$size.txt" 2>&1 ||
            echo "  stuck or failed (exit $?)" >>"$out/${id}_$size.txt") &
    done
    wait
done
for size in 1400x900 1100x760 820x600; do
    [ "${ONLY:-setup}" = setup ] || break
    for show in setup:1 setup:2 setup:3 setup:4 setup-cloud:{1,2,3,4,5} tour tour:{1..8} new-vault new-world; do
        while [ "$(jobs -rp | wc -l)" -ge "$jobs" ]; do wait -n; done
        (timeout 120 ./build/DND-App --vault "$vault" --campaign "$campaign" --show "$show" --size "$size" --frames 90 \
            ${ZOOM:+--zoom $ZOOM} --screenshot "$out/${show/:/}_$size.png" >"$out/${show/:/}_$size.txt" 2>&1 ||
            echo "  stuck or failed (exit $?)" >>"$out/${show/:/}_$size.txt") &
    done
    wait
done
for file in docs/help/*.md; do
    [ "${ONLY:-help}" = help ] || break
    while [ "$(jobs -rp | wc -l)" -ge "$jobs" ]; do wait -n; done
    id=$(basename "$file" .md)
    (timeout 120 ./build/DND-App --vault "$vault" --campaign "$campaign" --page home --show "help:$id" --size 1100x760 \
        --frames 90 ${ZOOM:+--zoom $ZOOM} ${SEED:+--seed-config "$SEED"} --screenshot "$out/help_$id.png" \
        >"$out/help_$id.txt" 2>&1 || echo "  stuck or failed (exit $?)" >>"$out/help_$id.txt") &
done
wait
problems=0
for f in "$out"/*.txt; do
    if grep -q "^  " "$f"; then
        echo "== $(basename "$f" .txt)"
        grep "^  " "$f"
        problems=$((problems + $(grep -c "^  " "$f")))
    fi
done
echo "$problems problem(s); screenshots in $out"
[ "$problems" -eq 0 ]
