# DnD Toolbox

C++17 desktop app (ImGui + GLFW + OpenGL) for running D&D campaigns from an Obsidian vault, plus player
pages served on the LAN and through a Cloudflare Worker. Work happens directly on `main`.

## Layout
- `src/core/`: pure logic, unit tested (`tests/test_*.cpp`, one file per module). Add new modules to both
  lists in `CMakeLists.txt` (`dnd_core` sources and the `dnd_tests` sources).
- `src/ui/`: ImGui pages. Cross-page helpers are declared in `src/ui/tools.h`.
- `assets/player_page/`: the player page (`index.html`, `style.css`, and the scripts `app.js` (state, polling, render),
  `sheet.js`, `spells.js`, `inventory.js`, `handouts.js`, `table.js`, `builder.js`), compiled in by
  `cmake/embed_player_page.cmake` (index.html includes the CSS and the scripts, joined in that order, at its marker
  lines; a new script goes in that list and in the CMakeLists `DEPENDS`). Its server side and the
  player actions (`applyPlayerAction`, mirrored by the worker's `applyAction`) are in `src/core/player_sheet.cpp`.
- `src/ui/characters_page.cpp` and `src/ui/characters_*.cpp`: the Characters page, one file per tab or panel;
  shared state and helpers in `src/ui/characters_page_internal.h` (namespace `MyApp::chars`).
- `assets/cloud/worker.mjs`: Cloudflare Worker (tests: `tests/cloud/worker_test.mjs`). Bump its `VERSION`
  (with a note in the comment) whenever the file changes. Player action rules (worker `applyAction` = core
  `applyPlayerAction`): add a case to `tests/fixtures/player_actions.json`, which both test suites run.

## Commands
- Build: `cmake --build build -j8` (after adding files: `cmake -S . -B build` first)
- Tests: `./build/dnd_tests`, `node tests/cloud/worker_test.mjs` and `node tests/talespire/symbiote_test.mjs`
  (the player Symbiote's link parser against every player link format)
- Format: `CLANG_FORMAT=<scratchpad>/venv/bin/clang-format scripts/format.sh` (clang-format 18; run before
  every commit)
- Page JS syntax check: `for f in assets/player_page/*.js; do node --check $f; done`
- Screenshot: `./build/DND-App --vault <test vault> --campaign "Campaigns/Test Run" --page <id> --size WxH
  --frames 60 --screenshot out.png` (`--seed-config <dir>` copies e.g. a `session.json` with an encounter
  into the throwaway settings folder). Keep sizes small, crop to what changed, one or two per issue.
- HTML to PNG: headless Edge,
  `"/mnt/c/Program Files (x86)/Microsoft/Edge/Application/msedge.exe" --headless --disable-gpu
  --screenshot=<windows path> --window-size=W,H file:///<windows path>`

## Rules
- Never write to the real Obsidian vault (`/mnt/c/Users/User/LORE DOCS/DND/DND`); reading is fine. Test with
  a copy in the scratchpad.
- One commit per issue. Message: what changed, then `(X.Y.Z)`, a blank line, and `Closes #N`. No
  Co-Authored-By line.
- Each issue: patch bump on `CMakeLists.txt` line 2, plus a `CHANGELOG.md` entry (user-facing prose, with
  the choices made and `(#N)`). Push right away.
- Each finished epic: minor bump, commit `Release X.Y.0: <name>`, annotated tag `vX.Y.0` (pushed), and close
  the epic with a comment listing its sub-issues.
- Commit gate: `ctest --test-dir build | grep -q "100% tests passed"` (runs dnd_tests and both node tests).
- `CharacterItem` aggregate inits must list every field (or -Wmissing-field-initializers warns); end them with
  `std::nullopt, "", "", "", "", "", "", "", 0, false}`.
- Never commit D&D Beyond JSON exports. Never print or ask for the Cloudflare token.
- Unplanned details: follow D&D Beyond as the model and note the choice in the changelog.

## Content fitting
Nothing may run past its container (#313). D&D Beyond is the model.
- One-line text in a fixed space (labels, names, table cells, buttons, chips) ends in "..." with the full text
  on hover: `ui::FitText`/`FitTextColored`, `ui::FitSelectable`, `ui::FitButton`, `ui::DrawFittedText` (draw
  lists); `ui::FramedButton` fits by itself. Prose (hints, explanations) wraps: `ui::WrapText`, never a long
  `ImGui::TextColored` literal.
- Rows of buttons or tiles: `ui::FlowSameLine(nextWidth)` between items (wraps to a new line), never a bare
  `SameLine` that assumes room. Right-aligned groups: `ui::BeginRightAligned`/`EndRightAligned` (measures
  itself; never keep a hand count of buttons). Tab bars: `ui::TabNamesFit` + `ui::TabItem` (icons only with
  tooltips when the names don't fit).
- Player page: class `fit` (ellipsis; `fitTitles()` adds the tooltip); prose wraps between words; table column
  widths must leave room for every column.
- Check before committing UI changes: `scripts/check_overflow.sh <vault copy> <campaign>` (every page at two
  sizes; `--screenshot` prints the same report for one page, `DND_OVERFLOW_DEBUG=1` adds rectangles) and
  `scripts/check_player_page.sh <characters folder>` (needs `cmake --build build --target player_page_preview`).
  Text cut exactly between two glyphs, or text not drawn at all past an edge, can slip through: still look.

## Workflow
- Ask clarifying questions (AskUserQuestion) before building whenever a request or design choice could go more
  than one way, including bug reports and small requests. Record the answers in the GitHub issue body. When the
  user is away, comment the question on the issue, label it `question`, and move on to other work.
- Stop and check in with the user after every finished epic (release, tag, epic closed); don't start the next one.
- New requests that aren't one-line fixes get a GitHub issue (decisions in its body) before the work starts.
- Stop at about 95% of the 5-hour plan usage: commit and push finished work, note next steps, then wait.
- Screenshots: only of the app or a page (`--screenshot`, headless Edge), never of the whole desktop.
