#!/usr/bin/env bash
# Downloads the 5etools data files used by the app into assets/5etools/data (gitignored).
# 5etools data is not part of this repository; review the 5etools project's terms before use.
#
# Usage: scripts/fetch_5etools.sh [base_url]
set -euo pipefail

BASE_URL="${1:-https://raw.githubusercontent.com/5etools-mirror-3/5etools-src/main/data}"
DEST="$(cd "$(dirname "$0")/.." && pwd)/assets/5etools/data"

mkdir -p "$DEST/spells" "$DEST/bestiary" "$DEST/class" "$DEST/generated"

fetch() {
    echo "Downloading $1"
    curl -fsSL "$BASE_URL/$1" -o "$DEST/$1"
}

fetch loot.json
fetch items.json
fetch items-base.json
fetch magicvariants.json
fetch spells/index.json
fetch spells/sources.json

# Every spell file listed in spells/index.json ("SRC": "spells-src.json").
grep -o '"spells-[^"]*\.json"' "$DEST/spells/index.json" | tr -d '"' | while read -r file; do
    fetch "spells/$file"
done

# Monsters: bestiary/index.json lists every bestiary-*.json file.
fetch bestiary/index.json
grep -o '"bestiary-[^"]*\.json"' "$DEST/bestiary/index.json" | tr -d '"' | while read -r file; do
    fetch "bestiary/$file"
done

# Reference browser: rules, conditions and character options.
for f in conditionsdiseases.json actions.json variantrules.json races.json feats.json optionalfeatures.json \
    backgrounds.json \
    books.json adventures.json; do
    fetch "$f"
done
fetch generated/bookref-quick.json
fetch generated/bookref-dmscreen.json
fetch generated/gendata-tables.json
fetch class/index.json
grep -o '"class-[^"]*\.json"' "$DEST/class/index.json" | tr -d '"' | while read -r file; do
    fetch "class/$file"
done

echo "Done. Data saved to $DEST"
