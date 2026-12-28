# Building DnD Toolbox

C++17 with [Dear ImGui](https://github.com/ocornut/imgui) (GLFW + OpenGL 3, docking branch). The player pages are
plain HTML, CSS and JavaScript compiled into the app; the cloud pages run as a Cloudflare Worker.

## Linux

Requirements: CMake 3.15 or later, a C++17 compiler, GLFW 3.3+ and the OpenGL development headers
(Debian/Ubuntu: `sudo apt install cmake g++ libglfw3-dev libgl-dev`).

```bash
git clone --recurse-submodules git@github.com:MrPTowers/dnd-app.git
cd dnd-app
cmake -S . -B build
cmake --build build -j4
./build/DND-App
```

In an existing clone without ImGui, run `git submodule update --init`.

`-j4` builds four files at a time. A bare `-j` (no number) starts them all at once and can run out of memory: the
build then stops with "Terminated". With 16 GB or more, `-j8` is fine.

Pass `-DDND_BUILD_APP=OFF` to build only the core library and tests (no GLFW or OpenGL needed).

## Windows (cross-built from WSL or Linux)

Install the MinGW-w64 cross-compiler once (`sudo apt install mingw-w64`), then:

```bash
cmake -S . -B build-win -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/mingw-w64.cmake -DCMAKE_BUILD_TYPE=Release -DDND_BUILD_TESTS=OFF
cmake --build build-win -j4
./build-win/DND-App.exe
```

This makes a self-contained `DND-App.exe` with `assets/` copied next to it (GLFW is built from source). It uses the
native Windows frame, so Snap and drag-to-edge work, and on Windows 11 the title bar and border take the theme's
colors. From WSL the `.exe` can be launched directly. The Linux build under WSLg uses WSLg's own (white) frame; an
app-drawn themed title bar is in Settings → Window frame, but WSLg shifts mouse input for frameless windows that
aren't maximized, so the native `.exe` is the better way to get the themed frame.

## Tests and checks

```bash
ctest --test-dir build --output-on-failure
```

runs the C++ unit tests (`tests/test_*.cpp`, one file per module in `src/core/`) and, when Node is installed, the
Cloudflare Worker's tests and the TaleSpire player Symbiote's link tests.

- Code style is enforced in CI: `scripts/format.sh` applies clang-format and `scripts/tidy.sh` runs clang-tidy (both
  pinned to 18.1.8: `pip install clang-format==18.1.8 clang-tidy==18.1.8`).
- `scripts/check_overflow.sh <vault copy> <campaign>` renders every page at two window sizes and lists anything that
  runs past its container. `SEED=<folder>` seeds the settings folder (for example a fight in the tracker).
- `scripts/check_player_page.sh <characters folder>` does the same for the player page (build the
  `player_page_preview` target first).

## Screenshots and a demo vault

`scripts/make_demo_vault.py <out folder>` makes a small invented vault (a world, a campaign, a party of four, notes,
music, silent ambience files) for screenshots like the ones in these docs. The app takes a screenshot and exits with
`--screenshot`:

```bash
scripts/make_demo_vault.py /tmp/demo
./build/DND-App --vault /tmp/demo --campaign "Brine Reaches/Campaigns/The Drowned Bell" \
    --page encounter --seed-config /tmp/demo/.seed --size 1280x860 --frames 90 --screenshot encounter.png
```

`scripts/make_screenshots.sh <5etools data folder>` takes all the pictures in `docs/screenshots` again.

Other developer flags: `--page <id>`, `--demo` (sample results in the tools), `--show <overlay>`
(`history`, `palette`, `shortcuts`, `ref:<link>`...), `--theme dark|parchment|contrast`, `--size WxH`,
`--now-playing <track>`, `--ambience <sound or preset>`. `src/main.cpp` lists them all. Screenshot mode uses a
temporary settings folder.

## 5etools data for development

The rules data isn't in the repository. Download it in the app (Settings → 5etools data), or into
`assets/5etools/data` (gitignored) with:

```bash
scripts/fetch_5etools.sh
```

## Releases

Pushing a tag such as `v0.56.0` runs `.github/workflows/release.yml`, which builds a Windows setup (Inno Setup, from
`packaging/windows/dnd-toolbox.iss`, on a Windows runner), a Windows portable zip and a Linux AppImage, and attaches
them to a GitHub Release with the TaleSpire player Symbiote zip. Running the workflow by hand builds the same
packages as artifacts without publishing anything. `cmake --install` makes the same layouts locally.

## Layout

- `src/core/`: pure logic (rules, data, the vault, sharing); no GUI code; unit tested.
- `src/ui/`: the ImGui pages and widgets. Design tokens are in `src/ui/theme.h`.
- `assets/player_page/`: the player page; `assets/cloud/worker.mjs`: the Cloudflare Worker.
- `tests/`: unit tests, the Worker's and the Symbiote's tests, and fixtures.
- `CLAUDE.md` has the project's working rules (one commit per issue, the changelog, content fitting).
