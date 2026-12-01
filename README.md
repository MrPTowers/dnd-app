# DnD App

A desktop toolbox for Dungeon Masters built with C++17 and [Dear ImGui](https://github.com/ocornut/imgui) (GLFW + OpenGL 3, docking branch).

## Tools

Open any tool from the **Tools** menu; each one is a dockable window.

- **DC Randomizer** – rolls a difficulty class around the base for Easy … Impossible.
- **Ability Score Generator** – six scores with a bounded total, or 4d6 drop lowest.
- **Spell Randomizer** – edit a spell list in the app (or import it from 5etools) and pick prepared spells at random.
- **Name Generator** – names by ancestry and gender, or invented from syllables.
- **Encounter Tracker** – initiative order, turns and rounds, HP and conditions.
- **Loot Generator** – individual treasure and hoards from the DMG tables (requires 5etools data; coins only without it).

## Building

Requirements: CMake ≥ 3.15, a C++17 compiler, GLFW 3.3+ and OpenGL development headers
(on Debian/Ubuntu: `sudo apt install cmake g++ libglfw3-dev libgl-dev`).

```bash
cmake -S . -B build
cmake --build build -j
./build/DND-App
```

Run the unit tests with:

```bash
ctest --test-dir build --output-on-failure
```

Pass `-DDND_BUILD_APP=OFF` to build only the core library and tests (no GLFW/OpenGL needed).

## 5etools data

The loot generator and the spell list import use JSON data from [5etools](https://5e.tools).
This data is **not** included in the repository. To download the files the app needs into
`assets/5etools/data` (gitignored), run:

```bash
scripts/fetch_5etools.sh
```

Or point the app at the `data/` folder of an existing 5etools copy from **Tools → 5etools Data**
(the path is saved to `assets/config/app.conf` as `fivetools_data_dir`).

## Layout

- `src/core/` – pure logic (randomizers, data loading); no GUI code, unit tested.
- `src/ui/` – ImGui windows, one per tool.
- `assets/` – configuration (`config/app.conf`) and data files.
- `tests/` – unit tests for `src/core`.
