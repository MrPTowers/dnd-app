# UI overhaul plan

Approved plan for turning the stock ImGui windows into a polished desktop app. Tracked on the Project board as epic **E1. UI overhaul**.


## 1. Visual foundation (theme, type, icons)
- **Theme module** `src/ui/theme.{h,cpp}`: one place that sets every `ImGuiStyle` color and size, built from named color tokens (background, surface, surface-raised, accent, text, text-muted, success, warning, danger). This replaces `StyleColorsDark()` in `src/main.cpp`.
  - **Style direction.** Chosen: a *dark fantasy* theme (deep charcoal-brown surfaces, parchment text, a muted gold accent, crimson for danger) plus a lighter *parchment* theme. Both can be switched at runtime from Settings.
  - Larger rounding (6 px windows, 4 px frames), more padding, spacing on a 4 px grid, and thinner borders.
- **Fonts** in `assets/fonts/` (all SIL OFL, so they can be redistributed), loaded through ImGui 1.92's dynamic font atlas:
  - UI text: **Inter** (or the Roboto already in `external/imgui/misc/fonts`).
  - Headings and big results: **Cinzel**, a serif with a D&D feel, used for window titles, big DC and ability numbers, and loot headers.
  - Icons: **Font Awesome 6 Free (Solid)** merged into the UI font, with `IconsFontAwesome6.h` from IconFontCppHeaders (zlib licence) providing the icon names. This gives icons for dice, shield, scroll, skull, coins, gear and so on.
  - Fonts get a global scale setting (90–150 %) that works on top of the existing DPI scaling.
- **App identity**: a window icon (`glfwSetWindowIcon` with a PNG in `assets/icons/`, decoded with `stb_image`), "DnD Toolbox" in the title bar, and a minimum window size (`glfwSetWindowSizeLimits`).

## 2. App shell and navigation
- **Navigation model.** Chosen: a **sidebar with one tool in focus, plus an optional workspace mode.**
  - A fixed **left sidebar** (`src/ui/shell.cpp`) with an icon and label per tool: Home, Dice/DC, Abilities, Spells, Names, Encounter, Loot, plus Settings at the bottom. It can collapse to icons only.
  - The **main content area** shows the selected tool as a full-height page with no window chrome. This replaces the overlapping floating windows.
  - A **"Pop out" button** on each tool page opens that tool as a dockable window, so a DM can keep the Encounter tracker and Loot side by side. A **"Workspace" toggle** turns the main area into a dockspace with a preset layout (Encounter centre, Dice right, Notes bottom) built with `ImGui::DockBuilder*` on first run and kept in the ini file.
- **Top bar**: page title, breadcrumb or context (e.g. "Round 3 – Goblin 2's turn" while combat is running), and the global **Roll history** and **Settings** buttons.
- **Status bar** (bottom, one line): whether 5etools data is loaded (green or grey dot with counts), whether the session is saved, and the app version.
- **Ini file and layout storage** move out of the working directory into a per-user config dir (`$XDG_CONFIG_HOME/dnd-app/` or `%APPDATA%\dnd-app\`), which also fixes `imgui.ini` showing up in the repo. Settings gets a "Reset layout" action.
- **Window state persistence**: window size, position and maximized state are restored on launch.
- Multi-viewport (pop-out OS windows) stays on, but becomes a Settings option.

## 3. Shared widget library (`src/ui/widgets.{h,cpp}`)
Reusable building blocks, so every tool looks consistent:
- `PageHeader(icon, title, subtitle)`
- `Card` / `EndCard`: a rounded, padded panel with an optional header row and actions, built on a `BeginChild` with a border and custom background.
- `BigResult(label, value)`: a large Cinzel number with a short **count-up animation** when it changes (a ~250 ms tween; it can be turned off in Settings).
- `SegmentedControl(options, &index)`: a button group that replaces radio buttons (difficulty, method, individual vs hoard, CR tier).
- `Chip(text, color, closable)`: for conditions, rarities, spell schools and history entries.
- `IconButton(icon, tooltip)`: always shows a tooltip on hover.
- `StatTile(label, value, sublabel)`: for the ability scores.
- `HpBar(hp, max)` with inline −5 / −1 / +1 / +5 buttons.
- `SearchBox(&query)` + `FilterableList`: a list with filtering and keyboard navigation.
- `EmptyState(icon, message, actionLabel)`: shown when there are no results yet.
- **Toasts** (`src/ui/toast.{h,cpp}`): small notifications in the bottom-right corner that fade out ("Saved 11 spells", "Copied to clipboard", errors in red). They replace the inline grey status strings in the spell, 5etools and loot windows.
- **Confirm dialog**: a modal for destructive actions (Clear encounter, Replace spell list, Clear history).
- `CopyButton(text)`: an icon button with a "Copied!" toast.

## 4. Tool-by-tool redesign
**Home / Dashboard**
- A grid of tool cards (icon, name, one-line description) with quick actions: "Roll Moderate DC", "Roll stats", "Generate 5 names", "Resume encounter".
- A "Recent rolls" card fed by the global history, and a 5etools data status card with a "Set up" button when the data is missing.

**DC Randomizer**
- Six difficulty **cards** in a 3×2 grid showing the name, base DC and a colour from green to red. Clicking a card rolls immediately, and the selected card stays highlighted.
- A `BigResult` "DC 14" with a ±deviation note ("Moderate, −1").
- History becomes a horizontal row of chips, with hotkeys **1–6** to roll each difficulty.

**Ability Score Generator**
- A segmented control for the method (Bounded, 4d6 drop lowest). Bounded mode shows a min/max **range slider**.
- Six `StatTile`s with the score in large text, the modifier below, and a reroll icon on each tile.
- **Drag and drop**: rolled scores show as a pool of six chips that can be dragged onto the STR…CHA tiles, so assigning stats is direct. There's also an "Auto-assign (sorted)" button.
- Total and average are shown in a footer, with a coloured "above / below standard array" indicator.

**Spell Randomizer**
- A **two-pane layout**. The left pane is the known spell list with a search box, a count and row hover actions (remove). The right pane holds the prepared-spells result card.
- "Add spell" field with **autocomplete** from 5etools spell names when the data is loaded.
- "Import from 5etools" becomes a **modal**. It has class, level-range and school filters, a **preview table** (name, level, school, source) with checkboxes for each spell, and "Add selected" / "Replace list" buttons.
- Spell list files: a dropdown of `.txt` lists in `assets/data/spell-lists/` (one per character), with New, Rename and Delete. This replaces the raw path text field.
- The prepared result shows level and school chips for each spell when 5etools data is available.

**Name Generator**
- Ancestry as a row of chips, gender as a segmented control, and a count stepper.
- Results shown as **cards in a grid**, each with copy and **favourite (star)** buttons. A favourites panel is saved to the user config dir. "Copy all" copies the whole batch.

**Encounter Tracker**
- A **turn banner** at the top showing the round, the active combatant in large text and Prev / Next buttons, with keyboard shortcuts **Space / Shift+Space**.
- Combatants become **row cards** instead of a dense table: initiative badge, name, PC/NPC icon, AC shield badge, HP bar with quick ±buttons and a direct-entry popup, condition **chips** with icons that can be removed with an ×, and a "⋯" menu (duplicate, edit, remove).
- The active row has an accent border and auto-scrolls into view. Defeated monsters are greyed out with a skull icon and can collapse into a "Defeated (3)" group.
- Rows can be **reordered by drag and drop** to resolve initiative ties by hand.
- The add form becomes a compact **inline bar** (Name, Init mod, HP, AC, Qty, PC toggle, Add), with Enter to submit.
- "Clear all" and "End combat" ask for confirmation.

**Loot Generator**
- Individual vs hoard as a segmented control, and CR tier as segmented chips.
- The result is laid out like a **treasure receipt card**:
  - Coins as icon tiles (pp/gp/ep/sp/cp in their metal colours).
  - Gems and art objects as collapsible groups.
  - Magic items as rows with a **rarity chip** in the rarity colours and a tooltip showing the item's type and value from items.json.
  - Total value in the footer.
- Actions: Re-roll, Copy as text, and **Send to notes / history**.

**Settings** (replaces the "5etools Data" window)
- Sections: Appearance (theme, font scale, animations, pop-out windows), Data (5etools folder with a **native folder picker** via the single-header `portable-file-dialogs`, a status table and Reload), and Layout (reset layout, reset settings).
- Settings are stored in the user config dir rather than `assets/config/app.conf` (which stays as defaults). This also fixes the tracked config file changing whenever the app is used.

## 5. Cross-cutting UX
- **Global roll history panel** (a slide-out drawer on the right). Every tool pushes its results there with a time stamp and the tool's icon, and you can copy an entry or roll it again.
- **Command palette** (Ctrl+K): a fuzzy search over actions ("roll hard dc", "new encounter", "generate elf names", "open settings").
- **Keyboard shortcuts** (Ctrl+1…7 switches tools, plus the per-tool keys listed above), shown in tooltips and a Help → Shortcuts sheet.
- **Tooltips everywhere**, with a short delay.
- **Accessibility**: a high-contrast theme option, a font-scale slider, and full keyboard navigation (ImGui nav is already enabled).
- **Undo** for the last destructive action (removing a combatant or spell, clearing a list), shown as an "Undo" button in the toast.

## 6. Code structure changes
- `src/ui/application.cpp` becomes the **shell** (sidebar, top bar, status bar, routing). Each tool exposes `DrawPage(ToolContext&)` instead of `Render*Window(bool*, Rng&)`, so the same function can draw either the page or a popped-out window.
- `ToolContext` bundles `Rng&`, the `FiveToolsStore&` (`src/ui/fivetools_store.h`), the history, toasts and settings. This replaces the function-local statics.
- New: `src/ui/theme.*`, `src/ui/fonts.*`, `src/ui/widgets.*`, `src/ui/toast.*`, `src/ui/shell.*`, `src/ui/settings.*`, `src/ui/history.*`, and `src/core/user_paths.*` (per-user config dir; pure logic, unit tested).
- Third-party additions, all header-only or small and permissively licensed: `IconsFontAwesome6.h`, `portable-file-dialogs.h`, `stb_image.h` (for the icon), and font files.
- Core logic in `src/core/` stays unchanged, except for the new user-paths and settings serialisation, which get tests.

## 7. Delivery (one branch per phase, stacked like before)
1. `ui/foundation`: theme, fonts, icons, app icon, user config dir.
2. `ui/shell`: sidebar, pages, top bar, status bar, workspace and pop-out, `ToolContext` refactor.
3. `ui/widgets`: widget library, toasts, confirm dialog.
4. `ui/tools-1`: Home, DC, Abilities, Names redesign.
5. `ui/tools-2`: Spells, Encounter, Loot redesign.
6. `ui/settings-ux`: Settings page, history drawer, command palette, shortcuts, undo.

**Verification per phase:** a clean build with `-Wall -Wextra -Wpedantic`, `ctest` passing, and an app smoke run with every page and pop-out open (ImGui asserts catch ID and Begin/End mistakes). For visual review I'll add a hidden `--screenshot <file>` flag that renders one frame of each page to PNG with `glReadPixels` and `stb_image_write`, and check those images myself.
