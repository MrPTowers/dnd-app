#!/usr/bin/env bash
# Runs clang-tidy (pinned: pip install clang-tidy==18.1.8) over src/ using build/compile_commands.json.
# Usage: scripts/tidy.sh [build-dir]   (configure first with -DCMAKE_EXPORT_COMPILE_COMMANDS=ON)
# Files are checked in parallel, one per core (JOBS=<n> to change it): one at a time took over CI's 25 minutes.
set -euo pipefail
cd "$(dirname "$0")/.."
BUILD="${1:-build}"
CLANG_TIDY="${CLANG_TIDY:-clang-tidy}"
JOBS="${JOBS:-$(nproc 2>/dev/null || echo 4)}"
git ls-files 'src/*.cpp' | xargs -P "$JOBS" -n 1 "$CLANG_TIDY" -p "$BUILD" --quiet
