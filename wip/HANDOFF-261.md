# Stamps and labels (#261): decisions and state

Branch `wip/261-stamps`, on top of `wip/260-map-maker`.

## Decided
- Stamps first, approved, then labels (curved, fantasy fonts; details still to ask).
- Every stamp in both looks; it switches with the map's look. 2-3 variations where repeats would show.
- Stamps stay separate: click one later to move, resize, turn, flip, recolor or delete it.
- Placing: the stamp follows the mouse, each click places one, Esc or another tool stops.
- A scatter brush: random size and variation, each its own stamp.
- Recoloring changes the main color only (roofs, sails, scales).
- Overlap: the lower one on the map stands in front by itself, plus a layer slider as in Inkarnate.
- Own PNGs: one Stamps folder in the vault, for all worlds.
- Art approval: four samples (town, sailing ship, mountain, dragon), then each group as it's finished.

## The first 40
- Places: village, town, city, castle, tower, port, temple, ruins, cave entrance, camp, mine, standing stones
- Sea: sailing ship, warship, rowing boat, shipwreck, whirlpool, storm, lighthouse, sea serpent, kraken, drowned town
- Nature: single mountain, great peak, volcano, hill, great tree, small group of trees, rocks, waterfall, crater
- Creatures and decoration: dragon, giant, griffon, compass rose (2), title banner, scroll, scale bar (uses the map's
  scale), map border (fits the map's edge)

## State
- `src/core/stamp_pen`: the pen, one drawing for both looks. `src/core/stamp_art`: the four samples.
