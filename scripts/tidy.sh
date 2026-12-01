#!/usr/bin/env bash
# Runs clang-tidy (pinned: pip install clang-tidy==18.1.8) over src/ using build/compile_commands.json.
# Usage: scripts/tidy.sh [build-dir]   (configure first with -DCMAKE_EXPORT_COMPILE_COMMANDS=ON)
set -euo pipefail
cd "$(dirname "$0")/.."
BUILD="${1:-build}"
CLANG_TIDY="${CLANG_TIDY:-clang-tidy}"
mapfile -t files < <(git ls-files 'src/*.cpp')
"$CLANG_TIDY" -p "$BUILD" --quiet "${files[@]}"
