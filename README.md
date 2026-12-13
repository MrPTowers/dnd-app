# DnD App

A desktop toolbox for Dungeon Masters built with C++17 and [Dear ImGui](https://github.com/ocornut/imgui) (GLFW + OpenGL 3, docking branch), paired with player web pages served on the LAN and through a Cloudflare Worker.

## Screenshots

| Character Sheet | Encounter Tracker |
| :---: | :---: |
| ![Character sheet](docs/screenshots/characters.png) | ![Encounter tracker](docs/screenshots/encounter.png) |

| Reference Browser | Quick Tools — Dice Roller |
| :---: | :---: |
| ![Reference browser](docs/screenshots/reference.png) | ![Dice roller](docs/screenshots/dice.png) |

## Download

From the [latest release](https://github.com/MrPTowers/dnd-app/releases/latest):
- **Windows:** `DnD-Toolbox-<version>-windows-setup.exe` installs for your user (no admin) with a Start menu entry
  and an optional desktop shortcut; uninstall from Windows' Installed apps. Or take the
  `windows-portable.zip`, unzip it anywhere and run `DND-App.exe`. Windows may warn about an unknown publisher the first
  time (the builds aren't code-signed): **More info → Run anyway**.
- **Linux:** the `x86_64.AppImage` (make it executable and run it).

Either way the app keeps itself up to date (see [Updates](#updates)).

## Tools

Pick a page from the sidebar (`Ctrl+1`–`Ctrl+9`), press **Ctrl+K** for the command palette, or **F1** for all keyboard shortcuts. Tools can be popped out into their own windows, or docked side by side in **Workspace** mode (`Ctrl+Shift+W`).

### Play
- **Home** – dashboard with tonight's session note, session timer, active scene, party status, and quick actions.
- **Campaign** – connect your Obsidian vault, manage the party roster (with D&D Beyond import), saved encounters, and loot log.
- **Characters** – full character sheets (HP, AC, saves, senses, actions, spells, inventory, features, companions, Wild Shape, PDF export) and private player links.
- **Session** – tonight's session prep, step-by-step scenes runner, player handouts, quest log, and session recap builder.

### World
- **Notes** – Obsidian vault browser and editor with `[[wikilinks]]`, callouts, tables, images, Fantasy Statblocks, and backlinks.
- **World** – random encounter, weather, wild magic, trinket, name, and plot hook generators; in-game calendar and clock; travel pace and route-on-map planner; downtime tracking.
- **Tables** – roll on vault tables, 5etools tables, and custom weighted/d100 tables.

### Tools
- **Reference** – searchable 5etools browser for spells, items, monsters, conditions, rules, classes, feats, species, backgrounds, books, and printable card/reference collections (2014 & 2024 rules).
- **Homebrew** – create and edit custom monsters, items, spells, feats, classes, subclasses, species, backgrounds, and magic item variants.
- **Encounter** – initiative order, turns and rounds, HP, death saves, condition durations, concentration checks, difficulty calculator (2014/2024), combat log, tactical battle map, and TaleSpire Symbiote sync.
- **Quick Tools** – grouped as tabs (or individual dockable windows in Workspace mode):
  - **Dice Roller** – formulas (`kh`/`kl`, advantage, rerolls, exploding), statistics, saved macros, and note tables.
  - **DC Randomizer** – difficulty class rolls around Easy through Impossible.
  - **Ability Scores** – 4d6 drop lowest, bounded random, point buy, and standard array.
  - **Spells** – manage spell lists and prepare spells at random.
  - **Names** – fantasy names by race/gender or syllable generator.
  - **NPCs** – quick NPCs with personality, motivations, optional stat blocks, and one-click vault notes.
  - **Loot** – DMG & XDMG treasure tables or gp-budget splits with magic item weights, presets, and receipts.
  - **Shops** – merchant stock by settlement size with prices, haggling, and shopkeepers.
  - **Slabs** – searchable TaleSpire slab library for copying builds straight into TaleSpire.
  - **Music** – soundboard over your vault's `Music` note by mood, with shuffle and a Frequently used (pinned + most played) section.
  - **NPC graph** – interactive relationship map built from vault links and NPC `Relationships` sections.

## Building

Requirements: CMake ≥ 3.15, a C++17 compiler, GLFW 3.3+ and OpenGL development headers
(on Debian/Ubuntu: `sudo apt install cmake g++ libglfw3-dev libgl-dev`).

```bash
git clone --recurse-submodules git@github.com:MrPTowers/dnd-app.git
cd dnd-app
cmake -S . -B build
cmake --build build -j4
./build/DND-App
```

(In an existing clone without ImGui, run `git submodule update --init`.)

`-j4` builds four files at a time. A bare `-j` (no number) starts them all at once and can run out of memory: the
build then stops with "Terminated". With 16 GB or more, `-j8` is fine.

### Native Windows build (from WSL or Linux)

Install the MinGW-w64 cross-compiler once (`sudo apt install mingw-w64`), then:

```bash
cmake -S . -B build-win -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/mingw-w64.cmake -DCMAKE_BUILD_TYPE=Release -DDND_BUILD_TESTS=OFF
cmake --build build-win -j4
./build-win/DND-App.exe
```

This produces a self-contained `DND-App.exe` with `assets/` copied next to it (GLFW is built from source). It uses the
native Windows frame, so Snap and drag-to-edge work, and on Windows 11 the title bar and border take the theme's
colours. From WSL the `.exe` can be launched directly. The Linux build running under WSLg uses WSLg's own (white) frame;
an app-drawn themed title bar is available in Settings > Window frame, but WSLg shifts mouse input for frameless
windows that aren't maximized, so the native `.exe` is the better way to get the themed frame.

Run the unit tests with:

```bash
ctest --test-dir build --output-on-failure
```

Developer flags: `--page <id>` (home, dc, abilities, spells, names, encounter, loot, settings, workspace, gallery),
`--demo` (sample results), `--show history|palette|shortcuts`, `--theme dark|parchment|contrast` and
`--size WxH`, `--screenshot out.png [--frames N]` (renders, saves a PNG and exits, using a temporary settings folder).

### Releases

Pushing a tag such as `v0.1.0` runs `.github/workflows/release.yml`, which builds a Windows setup (Inno Setup, from
`packaging/windows/dnd-toolbox.iss`, on a Windows runner), a Windows portable zip (unzip and run `DND-App.exe`) and a
Linux AppImage and attaches them to a GitHub Release.
Running the workflow manually builds the same packages as downloadable artifacts without publishing anything.
`cmake --install` produces the same layouts locally.

Code style is enforced in CI: `scripts/format.sh` applies clang-format and `scripts/tidy.sh` runs clang-tidy
(both pinned to 18.1.8: `pip install clang-format==18.1.8 clang-tidy==18.1.8`).

Pass `-DDND_BUILD_APP=OFF` to build only the core library and tests (no GLFW/OpenGL needed).

## 5etools data

Monsters, spells, items, loot, the Reference and the random tables use JSON data from
[5etools](https://5e.tools). It is **not** included in the repository or the releases.
Download it in the app from **Settings → 5etools data** (about 26 MB from the 5etools mirror on
GitHub, saved in the per-user settings folder). The app checks for changes once a week and
downloads only the files that changed. Downloads use the system `curl` (included with
Windows 10 and later, macOS and most Linux systems).

For development you can also download the files into `assets/5etools/data` (gitignored):

```bash
scripts/fetch_5etools.sh
```

Or point the app at the `data/` folder of an existing 5etools copy in **Settings → 5etools data**.
With the folder left on automatic, the in-app download is used when there is one.

### Homebrew

**Settings → Homebrew** browses the public [5etools homebrew repository](https://github.com/TheGiddyLimit/homebrew)
and downloads files into the settings folder. Homebrew monsters, spells, items, races, classes,
feats and backgrounds are used across the tools and marked with a flask. Fantasy Statblocks
notes in your vault count as homebrew monsters.

## Characters

The party is a list of characters, saved in the campaign as `DnD Toolbox/Characters/<Name>.json`.
**Import from D&D Beyond** on the Campaign page brings a character over from its link (set it to
Public in D&D Beyond first) or from a saved JSON file. The import happens once; after that the app's
copy is the character. A character's PC note gets its key numbers as properties and a
"Sheet (DnD Toolbox)" section; nothing else in the note changes.

The **Characters** page shows each character's sheet: hit points with damage and healing, AC and
the other key numbers, ability scores, saves and skills (click any of them to roll), and tabs for
actions, spells, inventory, features and notes. Rolls go to the roll history. Spells show their
5etools text and **Cast** spends a slot. Short and long rests restore what they should. The pencil
makes everything editable, and changes save by themselves. The character's rolls (yours and the
player's) are listed in the **Rolls** panel beside the sheet; the dice button in the header hides it.
The portrait comes from the D&D Beyond import (downloaded once into `Characters/portraits/`), or pick
an image with **Portrait...** while editing.

Each character can have a **player link** (the link icon on the sheet): a private page with that
character's sheet, for the player's phone or laptop. It works while the app shares the Player View
on the network, and through the internet link. Players roll from it (the results show on their page,
in your roll history and in the combat log, or in TaleSpire if they tick "Roll in TaleSpire"), and the Dice tab has a dice tray, formulas and saved rolls. The party's rolls are in a sidebar on the right (tap the roll bar at the bottom on a phone). Every page shows the party's rolls as they happen, with yours as "DM" unless you make them GM rolls (or turn that off in Settings). They
can also change HP, conditions, slots, features with uses, hit dice, inventory, money and notes, and
see spell details, the initiative order and your handouts. "Reset the link" turns off the old link.

The player page is one page with tabs: **Table** (initiative, handouts, the journey map and the
party's rolls) and one tab per character. A player link opens on that player's own character, the
only sheet they can change; everyone else's sheet is read-only and leaves out notes, inventory and
money. The shared Player View link shows the same page with every sheet read-only.

**Edit sheet** on a player's own page opens their whole sheet for editing: classes and levels,
ability scores and saves, skills, AC, max HP, speed, spell slots, proficiencies, features with uses,
attacks, spells and features. Each saved edit shows on the sheet in the app under **Player changes**,
with what changed and an **Undo** button.

**Level up** walks a player through a new level: pick the class (or a new one to multiclass) and
the subclass when it's time, then hit points (roll, which the party sees in the roll feed; take
the average; or type an amount), the new class and subclass features, suggested spell slots and new
spells from the class's list. The features and spells come from your 5etools data, which the app
sends with the pages, so it also works in the cloud while your app is closed.

**Player pages anywhere** (Settings): like D&D Beyond, players open and edit their sheets any time,
even while your app is closed. Paste a Cloudflare API token once (a free account; the "Edit
Cloudflare Workers" template) and the app sets up a small Worker on your own account. Player links
then stay the same and work from anywhere. While the app is open, edits come in live; while it's
closed, the Worker applies them and rolls the dice, and the app takes them in the next time you
open the campaign. Image handouts and the journey map stay on the network page.

Players who play in TaleSpire can use the **DnD Toolbox Player** Symbiote (the
`DnD-Toolbox-Player-Symbiote` zip on the release page; no app needed). They put it in TaleSpire's
Symbiotes folder and paste their player link once. Their page then opens inside TaleSpire, and its
rolls land straight in TaleSpire's dice tray as that player. Settings > TaleSpire Symbiote has the
download link.

**Party overview** at the top of the Characters list shows every character on one card: HP, AC,
conditions, death saves, initiative, speed, passive Perception, Investigation and Insight,
inspiration and languages. **Pop out** keeps it in its own window, and **Add party to encounter**
puts the party in the tracker. Once there, hit points, temporary HP, death saves and conditions stay
in step: damage in the tracker shows on the sheet and the player's page, and the other way round.

## Player View

The TV icon in the top bar opens the **Player View**: a window for a TV or second monitor (or
fullscreen on a chosen monitor) with the initiative order, whose turn it is and health
descriptors instead of hit points. Show a handout by right-clicking an image in a note or
picking an image file. **Share on this network** serves the same view as a read-only web page,
with a tab for each character's sheet,
(with a random code in its address and a QR code) to phones and laptops on the same Wi-Fi; it
is off until you switch it on. For players at home, **Also share over the internet** opens a
free Cloudflare quick tunnel (no account needed) and gives a public link with the same code to
copy into Discord. The first time, the app asks before downloading Cloudflare's `cloudflared`
tool into its settings folder; the link stops working as soon as you stop sharing.

## Updates

Release builds look for a new version on GitHub once a day (switch it off, or check now, in
Settings > About). When one is out, **Update available** shows in the status bar; click it to
read the changes and **Download and install**. The installed copy, the Windows portable folder or the AppImage is
replaced in place (an installed copy lives in your user folder, so no admin prompt), and the new version starts when
you restart the app. Windows' Installed apps list shows the new version too.

## Layout

- `src/core/` – pure logic (randomizers, data loading); no GUI code, unit tested.
- `src/ui/` – ImGui windows, one per tool.
- `assets/` – configuration (`config/app.conf`) and data files.
- `tests/` – unit tests for `src/core`.

## Third-party assets

- Fonts: [Inter](https://rsms.me/inter/) (regular, bold, italic, bold italic) and [Cinzel](https://fonts.google.com/specimen/Cinzel) (SIL Open Font License),
  [Font Awesome Free](https://fontawesome.com) solid icons (SIL OFL); licences in `assets/fonts/licenses/`.
- `external/IconFontCppHeaders` (zlib), `external/stb/stb_image.h`, `stb_image_write.h` and `stb_vorbis.c` (public domain / MIT),
  `external/miniaudio` ([miniaudio](https://miniaud.io) 0.11.21, public domain / MIT-0) for the ambience mixer,
  `external/portable-file-dialogs` (WTFPL), `external/qrcodegen` (Nayuki QR Code generator, MIT), and
  [libwebp](https://chromium.googlesource.com/webm/libwebp) (BSD 3-clause, fetched at build time) for WebP pictures.

User settings and the window layout are stored in `~/.config/dnd-app/` (Linux), `%APPDATA%\dnd-app\` (Windows)
or `~/Library/Application Support/dnd-app/` (macOS). `assets/config/app.conf` only provides defaults.
