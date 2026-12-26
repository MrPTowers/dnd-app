# Paths and regions (#262): decisions and state

Branch `wip/262-paths`, on top of `wip/261-stamps`. Released after it (order: 1.1.0, #260, #405, #261, #227, #262).

## Decided
- **Drawing:** click points with a smooth curve through them, or hold and draw freely (turned into a curve). Points can be
  dragged, added and deleted later.
- **Kinds:** rivers; main road, dirt road, dotted trail; dashed and dotted borders in any color; sea routes; city walls.
- **Rivers:** their ends snap onto rivers and coasts and blend in (Alt: no snapping). They widen from source to mouth, with
  a slider for both widths.
- **Crossings:** a road gets a small bridge over a river by itself, a trail a ford; each can be switched off.
- **Regions:** a rough closed outline; the shading can be kept to land, so it follows the coast. Look: a glowing inner edge
  only (no plain wash, no hatching). Neighbors stay separate; the later one is on top.
- **Gates:** a road through a wall gets one by itself, which can be switched off; a wall also takes gates put there by hand,
  with or without a road.
- **Order:** terrain, regions, rivers, roads, borders, stamps, labels. No layer slider.
- **Names and notes:** regions only. Paths have none.
- **Travel:** ground under a road counts as road; a route along a river counts as water.
- **Approval:** samples of every style in both looks first, then the tool and its layout.

## State
- The styles are approved ("styles are great"). The tool is built; its layout waits for the user's word.
- `src/core/map_paths.*` (the data, the curve, crossings and gates, few points from a drawn line),
  `src/core/world_paint_paths.*` (drawing), `src/ui/map_maker_paths.cpp` (on the map),
  `src/ui/map_maker_path_panel.cpp` (list and options). Paths and regions are in `WorldPaint`; `MapUndo::paths` undoes them,
  `LivePaint::repath` redraws them, and the `.worldmap` head has them as `paths` and `regions`.
- Added without asking, to tell the user: a thin dark line along a region's outline on land; roads' ends join other roads
  like rivers do (Alt: not); a region with a name and a note becomes a place when it's published.
- Screenshots: `--show "worldmap:<name>:paths[+draw|+path<number>|+region][+full]"`.

## To finish, once #260 and #261 are out
As in HANDOFF-260.md: rebase, the checks, the version and changelog `(#262)`, delete this file, one commit with `Closes #262`.
