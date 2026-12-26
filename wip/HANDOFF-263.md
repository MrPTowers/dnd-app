# City maps by hand (#263): decisions and state

Branch `wip/263-city-maps`, on top of `wip/528-new-world`. Released after it.

## Decided (2026-12-26)
- **Nothing is generated.** The user doesn't want random maps, but wants to make them by hand. World and region maps
  already work that way, so #263 is the tools for city maps. The issue on GitHub still says "random generation".
- **New map:** a World / City choice. A city starts as empty land (grass), and its scale is in feet or meters.
- **Look:** both, chosen for each new city map: like the stamps (from above at a corner), or straight from above (new).
- **Tools:** paved streets, alleys and squares, with cobble, dirt and garden ground to paint; rows of houses along a
  drawn line, turned to face it; filling an outlined block with houses at a chosen density. The app only spaces houses
  out along what the user draws.
- **Filled houses** are single stamps at once, not a live row. Undo takes the whole row or block back.
- **Links:** districts are the regions of #262; a building can have a name and a note and becomes a place; a town on a
  world map can open its city map; numbered buildings with a list beside the map.
- **Buildings, all four groups, each in both looks with a few variations:**
  - Homes and trade: townhouses, cottages, manor, shop, inn, smithy, market stalls, warehouse, guildhall, mill
  - Faith and rule: temple, shrine, graveyard, town hall, keep, barracks, prison, library or school
  - Harbor and walls: docks, shipyard, crane, lighthouse, gatehouses, towers, bridges, canal pieces
  - Open spaces: fountain, statue, well, gardens, farm plots, arena, wagons, street trees
- **Approval, as before:** a few samples first, then each group as it's finished, then the tools and their layout.

## The tools: the user's answers (2026-12-26)
- **Size:** buildings follow the map's scale (a house is about 30 ft wide); each can still be resized. No map-wide slider.
- **Two new tools on city maps:** Streets (streets, alleys, squares, canals) and Buildings (single ones, rows, blocks).
  World-only things such as sea routes stay out of the way.
- **Streets:** paved with a stone edge, dirt with soft edges, narrow alleys, and squares (a closed outline). They flow
  together where they meet.
- **Rows:** along a street that's drawn (click a side, or drag along a part of it), or along a line drawn for it (a key
  switches the side); a checkbox lines both sides at once.
- **House mix:** ready-made neighborhoods to start from, with buildings to tick or untick in each.
- **Blocks:** three ways: around the edge with yards in the middle, packed in rows with alleys, loosely spread with gardens.
- **Obstacles:** fill anyway. Nothing is left out where a street, wall or water is; the user deletes what's in the way.
- **Canals:** drawn as a line with stone edges; the basin and the lock snap onto it as pieces.
- **Number key:** only for buildings the user picks (a checkbox, off at first). The list shows beside the map in the app, on the
  finished picture as a box to place, and in the map's note with links.
- **City from the world map:** by the town's note (a city map belongs to a note), or picked by hand.
- **Players:** a checkbox on each named building hides its name and number from them.

## State
- **Samples approved** ("Styles are right"), both looks. The buildings are `city()` in `src/core/stamp_city.*`, with parts
  they share in `stamp_city_parts.*`; not in the editor yet. One model gives both looks: `Finish::above` looks straight down, and
  `Finish::turn` turns the model before it's drawn, so a house faces any street in either look. A building's front is +y.
  `Picture::left` and `top` say where the model's (0, 0, 0) is. Stamps from before draw exactly the same.
- In the corner look a direction on the picture isn't one on the ground: undo the squash first (`onPicture` goes the other
  way), and a house's width along a street depends on the street's direction.
- **Homes and trade approved** ("they're right"): `stamp_city_trade.cpp`, 10 buildings, 24 drawings.
- **Faith and rule approved** ("they're right"): `stamp_city_rule.cpp`, 9 buildings, 16 drawings.
- **Harbor and walls approved** ("They're right"): `stamp_city_harbor.cpp`, 9 kinds, 21 drawings. What stands at
  the water has it at its front; bridges and canals run from back to front. Canal pieces join: each fills a square of 44
  units and its ends are cut off there (`Finish::square`), so the tools should let them snap together.
- **Open spaces approved** ("They're right"): `stamp_city_open.cpp`, 9 kinds, 21 drawings. No horses or riders:
  creatures are left for later.
- Next: the tools and their layout, starting with questions about them.
- Thin posts and rails drown in their own ink: use boards and solid shapes.

## The streets' art (built, waiting for the user's word)

- `PathKind` has six more at the end: `PavedStreet`, `DirtStreet`, `Alley`, `Canal`, `CobbleSquare`,
  `FlagstoneSquare`. The world map's Paths tool offers only the first `kWorldPathKinds`.
- Squares are closed and straight-sided; `pathLine()` gives every kind's line (use it, not `pathCurve`).
- Paved streets and squares are one floor (`PathArt::floorOfKinds`), so they open into each other; dirt lies under
  alleys, alleys under paving. Canals merge the same way. Bridges and gates come by `crossings()` (`isWay`).
- `WorldPaint::townUnit` (pixels per 1.5 ft, 0 on a world map) sets the size of stones and turns on the walls' masonry;
  `above` draws walls and towers from straight above. Neither is saved in the file yet.
- Grounds at the end of `Ground`: `Cobbles`, `BeatenEarth`, `Gardens` (whole beds only), in `world_paint_town.cpp`.
  Not yet in the terrain panel's groups.
- Still to decide: terrains with side-on pictures (trees, hills) on a map seen from above.
- The user found the first bridges (flat slabs) not good. Now a city map's bridges are solid models like the stamps
  (`stamp_bridge.cpp`): a humped stone arch for paved streets, planks with rails for dirt streets, a plain footbridge
  for alleys. World maps keep their flat ones. The street isn't drawn on the water under a bridge (`overWater`).
- The user found that towers looked as if they stood on the wall. `wall()` now notes how near it is at each pixel
  (`front`), and `tower()` is hidden by what's nearer, so walls run out of a tower's side. Gate towers are a little
  larger and stand out in front. World maps get this too.

## City maps in the editor, step 1 (built, layout not approved yet)

- New map: World / City. A city starts as grass, needs a scale (ft or m; 1000 / 2000 / 3000 ft wide by size) and is
  seen from a corner or from straight above, which can't change later. Saved in the file's head as `city` {unit, view}.
- `isCity(State)` = `paint.townUnit > 0`. Widths of new streets come from `townWidth(kind, townUnit)`.
- Streets tool (`Tool::Streets`, only on city maps) shares the code of Paths: paved, dirt, alley, two squares, canal.
  Paths on a city map keeps river, wall, trail, borders and districts (regions). Terrain has a group "City ground".
- Next: the Buildings tool (single, rows, blocks, neighborhoods, canal pieces that snap), then names and notes,
  the number key, opening a city from the world map, hiding from players.
- Open question: terrains drawn from the side (trees, hills) on a map seen from straight above.
