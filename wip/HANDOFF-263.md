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

## City maps in the editor, step 1 (approved: "Layout is right")

- New map: World / City. A city starts as grass, needs a scale (ft or m; 1000 / 2000 / 3000 ft wide by size) and is
  seen from a corner or from straight above, which can't change later. Saved in the file's head as `city` {unit, view}.
- `isCity(State)` = `paint.townUnit > 0`. Widths of new streets come from `townWidth(kind, townUnit)`.
- Streets tool (`Tool::Streets`, only on city maps) shares the code of Paths: paved, dirt, alley, two squares, canal.
  Paths on a city map keeps river, wall, trail, borders and districts (regions). Terrain has a group "City ground".
- Terrains on a map seen from straight above: the user wants **all redrawn from above** (treetops, and hills and mountains
  with shading), not left out.

## City maps in the editor, step 2: the Buildings tool (approved: "Layout is right")

- `Tool::Buildings`, only on city maps: `map_maker_buildings.cpp` (mouse, keys, ghosts) and
  `map_maker_building_panel.cpp`. The placing itself is pure code with tests: `src/core/town_rows.*`.
- A building is a `MapStamp` whose (x, y) is where it stands and whose `turn` is on the ground, not on the picture.
  `measureBuilding` finds the picture's middle and size. Buildings don't flip. World stamps draw exactly as before.
- Rows: along a drawn street, square or canal (click a side or drag a part), or along a line (X switches the side), or
  both sides. Seen at a corner, houses on the near side keep back so they don't cover the street.
- Blocks: `BlockFill` Edge, Rows, Loose. Neighborhoods: Poor, Common, Rich, Market, Harbor, with ticks and a gap.
- R turns a single building by 15 degrees or gives another mix; [ and ] change the size; Esc goes back.
- Basin and lock snap to a drawn canal and take its width (`snapToCanal`); Alt stops that.
- Next: names and notes on buildings, districts as places, the number key, opening a city from the world map, hiding
  from players.

## Names, numbers and the list: the user's answers (2026-12-26)

- **On the map:** each building has a checkbox that writes its name by it, and another toggle for its number.
- **Numbers** go in the order they're ticked; the list can be dragged into another order; they close up when one goes.
  **Hidden buildings always go last**, so players see no gap and numbers mean the same on both pictures.
- **Look:** a small parchment disc with an ink edge and a dark number.
- **List box on the picture:** a parchment panel with an ink frame, or plain text; title, size and columns can be changed.
- **Players:** publishing writes two pictures, the DM's with everything and one without the hidden names and numbers. The
  second only if something is hidden.
- **Clicking** in the list (editor and World page) goes to the building and marks it; a small button opens its note.

## City maps in the editor, step 3: names and numbers (layout approved)

- `src/core/map_names.*` (tested): names, numbers, the list box and what players get. The box is a stamp with the id
  `numberlist` that's drawn over everything; it grows away from the map's corner it's nearest to (`listCorner`).
  `tidyNumbers` runs at the end of every change.
- `src/ui/map_maker_names.cpp`: the options of the chosen building (name, note, name on the map, number, hidden) and the
  Buildings tool's fourth tab, List. A copied building has no name, note or number.
- Publishing: `<name> (players).png` beside the picture once something is hidden, and from then on always. In the
  `dnd-map` block: `players:`, and a place's fourth field (`3 hidden`). The note's "Numbered buildings" list is written
  again each time, and only its own lines (`setNumberedList`).
- Handouts of a map's note leave out the block and lines marked "(hidden from players)" (`playerSafeText`).
- World page, Maps: the list beside the map; Show players uses the players' picture.
- Screenshots: `--show "worldmap:<name>:buildings+list"`.

## City maps in the editor, step 4: a city from the world map (layout approved)

The user's answers (2026-12-26): a click on a town with a city map opens a small menu (city map, note, show players the
city map); a back button named after the map one came from, at the same spot and zoom, also when the city is picked from
the list; in the map maker a town's label or stamp picks, opens or makes its city map; the town is set in the New map
window, the city's settings and a marker on the World page.

- `WorldMapFile::town` and `town:` in the `dnd-map` block: the note a city map belongs to.
- Picked by hand: `MapPlace::city` (a place's fifth field), `MapLabel::city`, `MapStamp::city`. It's the city's picture,
  or its `.worldmap` while it isn't published. A Leaflet marker's is the property `city-map` in the town's note.
- `mergeLabelPlaces` keeps what was picked on the World page unless the label itself says another since.
- Town stamps of a world map can have a note now, and become places (`stampPlaces`), unless a label has the same note.
- `src/ui/map_maker_city.cpp`; on the World page `findMap`, `cityByNote`, `drawBack`, `drawTownMenu`.

## Terrain from straight above (all approved, with the volcanic lands and the stamps)

- `src/core/world_paint_above.cpp` (treetops, hills, mountains, `aboveInk`) and `world_paint_above_things.cpp` (stones, heaps,
  volcanoes, dunes, tufts, caps, pen versions), used only when `WorldPaint::above` is set; world maps and corner views stay the
  same to the pixel.
- Each side-on shape hands over to its from-above one at its top (`if (m_.above) return ...`), so every terrain follows, in both looks.
- Hills and mountains are drawn together by `Piece::heights`: at each place the highest one shows.
- Nothing may reach farther than `kMarkReach` from its middle, or tiles show seams (lava did).
- The terrain tool's samples and every stamp that is a model follow the map's view too; flat drawings (compass, monsters) don't.
- The user found Volcanic really bad: **"Replace it with ashen. Volcanoes are stamps."** On every map, so `Ground::Ashen` has
  its place in the list and files that say "volcanic" open as Ashen. Their choices: mid gray ash with drifts and dark rocks
  (no burnt trees or glowing cracks), and four more: lava field, molten lava (for lakes and streams), burnt forest, sulfur
  springs, all listed where Volcanic was. Glow muted; on parchment only a red-orange tint. All in `world_paint_ash.cpp`.

## Done: everything is built and approved, and the last checks are through

- Tried with a real mouse, all fine: a row along part of a street, X on a drawn row, the turn handle, the basin and the lock on
  a canal, numbers, list box and publishing on a map from above (the players' picture leaves out what's hidden), a building's
  note button and "Show players the city map" on the World page, a city map made from a label, one picked by hand, and
  a district with a note, which becomes a place.
- Found and fixed: the Player View's caption said "<map> (players)", which gave away that there's another picture
  (`dnd::pictureTitle`).
- Left for the release, after 1.1.0 and the epics before this one: changelog, version, one commit, `docs/dm-guide.md`, and
  taking `wip/` out.
