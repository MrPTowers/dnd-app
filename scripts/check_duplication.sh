#!/usr/bin/env bash
# Finds copy-pasted code (jscpd) in the C++ sources, the player page and the worker, and prints a short summary:
# the duplicated share per language and the largest clones. Exits 1 when the total share is over the threshold.
# Not a commit gate: run it now and then (#317) to see whether copies are creeping back.
#
#   scripts/check_duplication.sh [threshold percent, default 2] [--all]   (--all lists every clone)
#
# Needs Node (npx downloads jscpd 3.5, the last version that runs on Node 20, on first use).
set -euo pipefail
cd "$(dirname "$0")/.."
threshold="${1:-2}"
all="${2:-}"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT
npx --yes jscpd@3.5.10 --min-tokens 40 --min-lines 5 --max-lines 100000 --max-size 5mb --silent \
    --reporters json --output "$out" --formats-exts "javascript:js,mjs;cpp:cpp,h;css:css" \
    src assets/player_page assets/cloud/worker.mjs >/dev/null 2>&1 || true
report="$out/jscpd-report.json"
[ -f "$report" ] || { echo "jscpd didn't write a report"; exit 2; }
node - "$report" "$threshold" "$all" <<'JS'
const [report, threshold, all] = process.argv.slice(2);
const r = JSON.parse(require('fs').readFileSync(report, 'utf8'));
const t = r.statistics.total;
console.log(`Duplicated: ${t.percentage}% (${t.duplicatedLines} of ${t.lines} lines, ${t.clones} clones)`);
for (const [f, s] of Object.entries(r.statistics.formats))
  console.log(`  ${f}: ${s.total.percentage}% (${s.total.duplicatedLines} lines, ${s.total.clones} clones)`);
const d = r.duplicates.sort((a, b) => b.lines - a.lines);
console.log(all ? 'Every clone:' : 'Largest clones:');
for (const x of all ? d : d.slice(0, 15)) {
  const a = x.firstFile, b = x.secondFile;
  console.log(`  ${String(x.lines).padStart(3)} lines  ${a.name}:${a.start}  ~  ${b.name}:${b.start}`);
}
if (t.percentage > Number(threshold)) {
  console.log(`Over the ${threshold}% threshold.`);
  process.exit(1);
}
console.log(`Within the ${threshold}% threshold.`);
JS
