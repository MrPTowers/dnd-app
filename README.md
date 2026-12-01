# DnD App

A desktop toolbox for Dungeon Masters built with C++17 and [Dear ImGui](https://github.com/ocornut/imgui) (GLFW + OpenGL 3, docking branch).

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

## Layout

- `src/core/` – pure logic (randomizers, data loading); no GUI code, unit tested.
- `src/ui/` – ImGui windows, one per tool.
- `assets/` – configuration (`config/app.conf`) and data files.
- `tests/` – unit tests for `src/core`.
