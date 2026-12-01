# Roadmap

Future features, grouped into epics. Priorities: **P1** next, **P2** soon, **P3** later. `scripts/kanban/sync_issues.py` turns this into GitHub issues on the Project board.


## Closing out the original board
- Issues #1–#23 are all covered by the 8 local branches. They close **automatically** when those branches are merged into `main`, because each commit carries a `Closes #N` line.
- Rename the duplicate titles so the board is easier to read: #10/#11/#12 → "Spell / DC / Ability: Python → C++", and #20/#21/#22 → "Spell / DC / Ability: graphical results".
- New epics below are tagged **P1** (next), **P2** (soon) or **P3** (later). Sub-items become sub-issues.

## Epics
**E1. UI overhaul (P1)**: the six phases in [ui-overhaul.md](ui-overhaul.md), one issue per phase with that section as its checklist.

**E2. Persistence & campaigns (P1)**
- Autosave of app state that isn't campaign data (history, favourites, current encounter) in the per-user data dir.
- **Vault-backed campaigns**: choose the Obsidian vault in Settings and link a campaign to a vault folder
  (e.g. `Sagar/Campaigns/The Halting Problem`). Party roster, saved encounters and loot log live in
  `<Campaign>/DnD Toolbox/` as markdown notes with YAML frontmatter, so Obsidian Sync carries them.
- Crash-safe writes (temp file + rename), a version field with migration, and detection of files changed outside the app.

**E12. Obsidian vault integration (P1, right after E2)**
- **Vault reader and index**: markdown, frontmatter, tags and `[[wikilinks]]`; search; reload on external changes.
- **Notes browser**: folder tree, type filters, rendered markdown (callouts, tables, images, links), backlinks.
- **Two-way editing**: edit notes in the app with safe saves and conflict prompts; Obsidian edits show up live.
- **Use notes in tools**: combatants linked to NPC/PC notes, Fantasy Statblocks monsters in the encounter
  tracker, PC notes in the party roster, item notes in loot.
- **Write results to the vault**: generated NPCs (from the vault's NPC template), monsters as Fantasy Statblocks,
  loot and encounter summaries.
- **Session notes**: create the next `Session notes/YYYY-MM-DD.md` (date, group, session number, Previous/Next),
  append toolbox results to today's note, show recent recaps.
- **Improved templates** (P2): the vault's templates plus queryable frontmatter fields; opt-in, never overwrites.

**E3. Dice roller (P1)**
- A general expression roller reusing `dnd::rollDice` (`src/core/dice.h`), extended with `kh`/`kl` (keep highest or lowest), advantage and disadvantage, rerolls and exploding dice.
- Per-die breakdown display, saved macros ("Fireball 8d6"), and output to the roll history.

**E4. Encounter tracker v2 (P1)**
- **Monster import** from the 5etools bestiary (`bestiary/*.json`): search, add with average or rolled HP, AC and initiative bonus filled in automatically.
- **Encounter difficulty calculator**: party levels and XP budget (2014 and 2024 rules), with live Easy / Medium / Hard / Deadly feedback.
- Death saves for PCs, condition **durations** (in rounds) that expire automatically, concentration tracking with a CON save prompt on damage, legendary actions and resistances, and lair actions on initiative 20.
- Combat log and end-of-combat summary (XP earned, rounds), plus saved encounter templates.

**E5. Reference browser (P2)**
- Searchable **spell, item, monster and condition viewers** that render 5etools `entries` (headers, lists, tables, `{@tag}` links) into ImGui.
- Monster **stat block** view, spell cards and a rules quick-reference (conditions, actions in combat, cover, travel pace).
- A source filter (PHB/2014 vs XPHB/2024, select books).

**E6. Character & NPC tools (P2)**
- Point buy (27-point) and standard array next to the random methods.
- **NPC generator**: name + ancestry + occupation + personality traits + motivation + quirk, with an optional quick stat block (from 5etools "NPC" monsters).
- Spell slot tracker per character, and a party roster (AC, passive Perception, HP) shared with the encounter tracker.

**E7. Loot v2 (P2)**
- 2024 XDMG tables (`randomByLevel`, arcana / armaments / implements / relics, `fromMatching`).
- Magic **variant resolution** from `magicvariants.json` ("+1 Weapon" → "+1 Longsword"), and item descriptions in tooltips.
- **Shop / merchant inventory generator** by settlement size, and a party loot log with value split per player.

**E8. Random tables & world building (P2)**
- **Custom tables**: load your own d100 / weighted tables from simple text or JSON, with a "roll on table" page.
- Built-in generators: random encounters by biome and level, weather, wild magic surge, tavern/shop/settlement names, plot hooks, trinkets.
- Travel calculator (pace, distance, forced march) and a session timer / in-game calendar.

**E9. Data management (P2)**
- **In-app 5etools download/update** (an HTTP client such as cpp-httplib, or by running `scripts/fetch_5etools.sh`) with a progress bar.
- Homebrew JSON support (5etools homebrew format), and a choice between 2014 and 2024 rules applied across tools.

**E10. Player-facing display (P3)**
- A second **"Player View" window** for a TV or second monitor: initiative order, with monster HP hidden or shown as descriptors (bloodied), and the current turn.
- Later: share over LAN via a small local web page.

**E11. Engineering & releases (P1 for CI, P2 for the rest)**
- **GitHub Actions CI**: Linux and Windows builds plus `ctest` on every PR.
- `clang-format` and `clang-tidy` configs, with a format check in CI.
- **Native Windows build** (MinGW cross-compile from WSL, MSVC on Windows) with the native frame, Snap, and a
  title bar coloured from the theme; later macOS.
- **Packaging**: Windows portable zip and installer, Linux AppImage, attached to a GitHub Release when a version tag is pushed.
- Logging to a file in the user data dir, plus a crash-safe error dialog.
- Turn `external/imgui` into a real submodule (it's a gitlink today with no `.gitmodules`) or vendor it properly.

## Settings decided for the build-out
- Order: E11 -> E2 -> E12 -> E3 -> E4 -> E6 -> E7 -> E5 -> E8 -> E9 -> E10; one commit per issue on `main`
  (`Closes #N`), pushed immediately; check-in after each epic.
- Rules: a global 2014/2024 toggle, defaulting to 2014.
- Player view: second monitor/TV window, players' devices over LAN, and a clean window for screen sharing.
