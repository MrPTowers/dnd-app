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
- **Order:** terrain, regions, rivers, roads, borders, stamps, labels. No layer slider.
- **Names and notes:** regions only. Paths have none.
- **Travel:** ground under a road counts as road; a route along a river counts as water.
- **Approval:** samples of every style in both looks first, then the tool and its layout.

## State
- Drawing is built: `src/core/map_paths.*` (the data, the curve, where roads cross rivers) and
  `src/core/world_paint_paths.*` (drawing). Paths and regions are in `WorldPaint`, so they're drawn with the painting:
  trees and hills keep off rivers and roads, and rivers run into the sea.
- Samples shown to the user; waiting for the verdict, and for an answer on gates where a road goes through a wall.
- Not built yet: the tool and its panel, the `.worldmap` file, undo, `LivePaint` (its thread's copy needs the paths),
  snapping, travel, a region's name label.
