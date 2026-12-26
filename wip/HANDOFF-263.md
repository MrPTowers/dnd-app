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
- **Open spaces is drawn** (`stamp_city_open.cpp`), waiting for the user's word: 9 kinds, 21 drawings. No horses or riders:
  creatures are left for later.
- Next: the tools and their layout, starting with questions about them.
- Thin posts and rails drown in their own ink: use boards and solid shapes.
