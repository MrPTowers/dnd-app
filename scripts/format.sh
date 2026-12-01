#!/usr/bin/env bash
# Formats (or with --check, verifies) every C++ file in src/ and tests/ with clang-format 18.
# Install the pinned version with: pip install clang-format==18.1.8
set -euo pipefail
cd "$(dirname "$0")/.."
CLANG_FORMAT="${CLANG_FORMAT:-clang-format}"
# Tracked files plus new ones not yet added (but not ignored ones).
mapfile -t files < <(git ls-files --cached --others --exclude-standard 'src/*.cpp' 'src/*.h' 'tests/*.cpp' 'tests/*.h')
if [[ "${1:-}" == "--check" ]]; then
    "$CLANG_FORMAT" --dry-run --Werror "${files[@]}"
    echo "Formatting OK (${#files[@]} files)"
else
    "$CLANG_FORMAT" -i "${files[@]}"
    echo "Formatted ${#files[@]} files"
fi
