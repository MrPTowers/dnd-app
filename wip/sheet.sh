#!/usr/bin/env bash
# Drawn maps side by side. Usage: wip/sheet.sh <out.png> "type seed [size [rooms]]" ...
set -euo pipefail
out=$(realpath -m "$1"); shift
cd "$(dirname "$0")/.."
O=build/sheet; rm -rf "$O"; mkdir -p "$O"
g++ -std=c++17 -O1 -Isrc wip/dump.cpp build/libdnd_core.a -lpthread -o "$O/dump"
i=10
for a in "$@"; do
    read -r t n size rooms <<<"$a"
    "$O/dump" "$t" "$n" "${size:-35}" "${rooms:-12}" "$O/$i.png" >/dev/null 2>&1 &
    i=$((i + 1))
done
wait
"${PYTHON:-python3}" - "$out" "$O" <<'P'
from PIL import Image
import glob, math, sys
f = sorted(glob.glob(sys.argv[2] + "/*.png")); n = 3; q = 640
o = Image.new("RGB", (n * q, math.ceil(len(f) / n) * q))
for i, k in enumerate(f):
    o.paste(Image.open(k).convert("RGB").resize((q - 4, q - 4), Image.LANCZOS), (i % n * q, i // n * q))
o.save(sys.argv[1])
P
