# City maps: the extra round (#264)

Branch `wip/264-city-extras`, on top of `wip/228-first-run`. Released after it. Streets, buildings and districts, which the
issue asks for, were built under #263. This is what city maps still miss, picked by the user on 2026-12-26.

## Decided
**Walking times**
- A route on a city map shows feet (or meters, the map's unit) and minutes, with slow, normal and fast. Travel days, ships
  and forced marches are hidden there. World maps stay the same.

**A building's battle map**
- A building can have a saved battle map. Its menu on the World page has "Open the battle map" (Maps page) and "Send to
  encounter".
- Only the DM sees it: in the menu and the building list, nothing on a picture, a handout or the players' page.

**District maps**
- A new, larger map of a part of a city map: drag a box, or pick a drawn district and the box fits around it; its edges can
  be moved.
- Everything comes along as pieces that can still be changed, drawn sharper: ground, streets, walls, canals, buildings, names
  and notes.
- It's a copy made once, with a way back: the two open from each other, and a change on one doesn't touch the other.
- Numbers start from 1 again, in the city's order.
- What was hidden from players stays hidden.
- **Scales follow the map before it** (the user, 2026-12-26): "A city should have a scale comparable to what it has on the
  continent map. Same with a continent in the world map, etc." A district map takes its scale from the part of the city.
  Decided for cities: the note's kind gives the width (village 1,500 ft, town 3,000, city 6,000, capital 10,000), and the
  stamp next to that map's other towns changes it by up to half. Only a suggestion when the map is made. When the town
  changes later, the city map offers to follow, in proportion, also for a typed width. The world map's miles don't count.

**Looks**
- Night, winter, autumn and rain; winter, autumn and rain at night too. Seven pictures at most, each with a tick when
  publishing.
- The map itself stays as it is. The World page and Show players switch between the pictures.
- City maps only (district maps are city maps), in both styles. On parchment: ink and wash versions.
- Night: lit windows and lamps. Winter: snow on roofs and ground, ice on canals. Autumn: colored trees and leaves.
  Rain: wet streets, puddles, gray light.

## Steps, each shown to the user
1. Walking times.
2. A building's battle map.
3. District maps.
4. Samples of the looks, both styles, from a corner and from above. Approved before the rest is drawn.
5. The looks for every ground, street, building and stamp; the ticks in Publish and the switch on the World page.
6. Checks: overflow, real mouse, time and memory of publishing a Large map with all looks, help page, older files open.

## Watch
- With hidden places every look needs a second picture for the players, so up to 16 files. The look is part of the file name,
  and no players' picture may fall back to the DM's.
- A picture that's no longer ticked: ask before its file is removed from the vault.
- #536 (continents) needs the same cutting out and scaling up: keep it in `src/core`, not only for cities.

## Progress
- **1, built:** any map whose scale is in ft or m counts as a town (`isTownScale`): `townDistance`, `walkMinutes`, `walkTime` in
  `core/map_route`. 200/300/400 ft a minute, times what the user changed the walking speed to. Hidden there: the Terrain
  tool, Legs, Start journey, "Use ... for travel". A saved route's note has Distance and On foot, at a normal pace.
- **2, built:** `core/building_maps` and `battles` on `MapStamp` and `MapPlace`: one battle map file for each campaign. In the
  note's place line they come after the city map. Picked in the map maker (chosen building) or on the World page (Edit map,
  the marker); both files are kept the same without publishing (`battlesToNote`, `KeepBattleMapsInMapFile`). A building with
  only a battle map becomes a hidden place when the map is published. Renaming a battle map follows (`FollowBattleMapRename`).
  Copies of a building don't keep it; district maps (step 3) must.
- **2b, built:** `core/city_scale`, `townFeet` in the map file (what the world map said when the scale was set), `townSize`,
  `tickCityScale` and `drawScaleOffer` in `map_maker_city.cpp`. A map from before notes it when it's first opened. A new city
  map went to the world maps' folder instead of the cities' (`createMap`): fixed.
- **3, built:** `core/map_part` (`cutPart`, for #536 too), `partOf` and `parts` in the map file, the tool in
  `map_maker_parts.cpp`. The city's published note gets the new map's place at once (`partsToNote`); a map renamed in the
  list is followed by the maps and notes that lead to it (`followMap`). A part has no offer to follow its town's scale.
  The numbers on the World page's city maps are now as large as the picture's own when that's larger (`numberDisc`).
- **4, samples approved:** `Weather` in `core/map_weather` (`weatherOver`: rain and the night over the
  finished picture without its names; the light is a layer of its own), `Finish::weather` and `Finish::lights` for stamps,
  `WorldPaint::weather` with `seasonGround` and `world_paint_weather.cpp` for the ground. Nothing in the app uses it yet.
  Left for step 5: snow on city walls and towers, on steep spires, the other terrains (gardens and fields leave a few
  green edges in winter); snow the user painted loses its trees in winter; where lamps stand, and only at night; names and
  numbers readable at night; the sizes of leaves, puddles and rain by the map's scale; own stamps and flat drawings; tests.
- **4b, street lights (the user's answers), approved:** `core/stamp_city_lights`: lamps, torches,
  fire baskets, floating lights, crystals, rune stones, everburning flames, and lanterns at doors. Decided: none until
  picked, so existing maps don't change; also by day, unlit; chosen for the map, per street or square (several kinds take
  turns along a street) and single ones placed, moved or removed by hand; any color for the magical ones, for the map, a
  street or a single light; windows lit none/a few/most/all for the map, and a building can be dark or fully lit.
  The light is now in color, in two layers (`Finish::Light`). Left for step 5: choosing and placing all of this.
- **5, built and approved:** `core/city_lights` (where the automatic lights stand, lanterns at doors, `withLights`), the Lights
  tool in `map_maker_lights.cpp`, `LightChoice` and `dark` on `MapPath`, `windows` on `MapStamp`, `lights` and `looks` in the
  map file, `look:` lines in the note's block (`cityLooks`, `playersPicture`). Publish asks for the looks
  (`drawLooksDialog`); only looks drawn just now go into the note, so an older picture never shows what's hidden since.
- **6, done:** no overflow (pages, help, the Lights tool, the Publish window; 820 px at 150% too), real mouse, older map files
  read and written without a loss. A Large map in all looks with players' pictures (16 files): 194 s on 4 cores and about
  2.2 GB; a Small one in two extra looks under 30 s. Help: `world-maps.md`, `world.md`.
- **Finishing, after 1.1.0:** changelog, version, one commit, screenshots, this file away.
