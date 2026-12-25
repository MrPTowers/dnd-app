# The map maker (#260): where it stands

The terrain art and the editor are done, and the layout is approved. Not merged: 1.1.0 (#511) goes out first.

## Where things are
- `src/core/world_paint*`: the painted map and how it's drawn. `world_paint_live` redraws what changed on a thread.
- `src/core/world_map_file`: the `.worldmap` file, sizes, travel terrain from the painted ground, PNG.
- `src/ui/map_maker_*`: start screen and dialogs (page), canvas, tools and options (panel), files (store).
- The map's scale is the `scale:` line of the `dnd-map` block in its note; the route window reads it.
- Screenshots: `--page maps --show "worldmap:<name>[:terrain|outline|guide|settings][+full]"`, or `worldmap:new`.

## Not tested yet
- The two file windows (choosing a guide picture, Save as a PNG): they need a desktop with file dialogs.
- How smooth painting is on a real graphics card, above all on a Large map.

## To finish, once 1.1.0 is out
1. Rebase on `main`; build, tests, clang-tidy, clang-format, `scripts/check_overflow.sh`.
2. Next version in `CMakeLists.txt`, and the CHANGELOG entry `(#260)`.
3. Delete this file. `wip/stamps/` holds old drawings for the stamps (#261): move it to that branch first.
4. One commit, `what changed (X.Y.Z)` with `Closes #260`.
