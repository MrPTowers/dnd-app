#!/usr/bin/env bash
# Builds the slabs of 48 maps (six types, eight seeds) and lists pieces in walls or off the board.
# Needs a build in build/ and Pillow for python3 (or PYTHON=<venv>/bin/python). Usage: wip/check.sh
set -euo pipefail
cd "$(dirname "$0")/.."
export OUT=build/slabs PYTHON="${PYTHON:-python3}"
mkdir -p "$OUT"
g++ -std=c++17 -O1 -Isrc wip/dump.cpp build/libdnd_core.a -lpthread -o "$OUT/dump"
for t in tavern temple castle dungeon sewer ship; do for n in 1 2 3 4 5 6 7 8; do echo "$t $n"; done; done |
    xargs -P4 -L1 bash -c '"$OUT/dump" $0 $1 35 12 "$OUT/$0-$1.map.png" >"$OUT/$0-$1.raw" 2>/dev/null &&
        "$PYTHON" wip/view.py "$OUT/$0-$1.raw" 0 9 "$OUT/$0-$1.png" 0 0 35 35 >"$OUT/$0-$1.txt"'
echo "$(cat "$OUT"/*.txt | grep -c pieces) maps"
grep -E 'IN WALL|OFF' "$OUT"/*.txt || echo "no problems"
