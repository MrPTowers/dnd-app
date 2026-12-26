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
- Samples first.
