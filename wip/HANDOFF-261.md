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
- The first pen and its four samples are gone (last in 816546a).

## The second style (replaces the pen above)

The first four samples were turned down, the painted ones above all: flat shapes with even black outlines looked like
cartoons. The user's examples are seen from above at a corner, in worn earthy colors, brushy, with uneven brown lines,
shade between buildings and much small detail.

- `src/core/stamp_model.{h,cpp}`: a stamp is a small solid model; `Model::draw` paints and inks it in either look
  (parchment is sepia with a wash of the main color). `src/core/stamp_models.cpp` holds the stamps.
- New samples: town, castle, mountain, ship, dragon. Then lightened ("too shadowy") and the dragon rebuilt.
- Drawing one at 600 pixels takes about half a second, so draw each once and keep the picture.
- Verdict: town, castle, mountain and ship are fine. The dragon wasn't, twice: the user's examples of creatures are
  side-on illustrations with one flowing body, soft shade and thin lines in the animal's own color.
- So creatures are drawn differently: `src/core/stamp_creature.{h,cpp}` (limbs melted together, wing skins, ink lines)
  and `src/core/stamp_creatures.cpp` (the dragon). Waiting for the user's verdict on it.
- They asked for one like the winged dragon in the examples' core set: `dragonAbove`, seen from above. The side-on one is
  kept as a second design unless they say otherwise.
- Verdict: keep both dragons.
- Places are drawn: 12 stamps, 27 drawings, in `src/core/stamp_places.cpp`; parts they share in `stamp_parts.{h,cpp}`; the
  list the editor will read is `places()` in `src/core/stamps.h`. Approved.
- The user then left ALL creatures for a later issue, to polish them much more: both dragons, sea serpent, kraken, giant,
  griffon. Their drawings and code so far are on the branch `wip/creature-stamps`; nothing of them stays here.
- Sea is drawn: 8 stamps, 18 drawings (`stamp_ships.cpp`, `stamp_sea.cpp`, `stamp_waters.cpp`, `stamp_storms.cpp`).
- What is left to draw: Nature, then decoration only (compass roses, banner, scroll, scale bar, map border).
- Sea is approved, storms last. `storm` has five drawings in `stamp_storms.cpp`: thundercloud, coiled, slim, low and wide,
  from above. Nature is next.
- Nature has a first draft: 9 stamps, 22 drawings (`stamp_heights.cpp`, `stamp_nature.cpp`). The user's word on it: "some of these
  are becoming too detailed. Remember that there need to be stamps that are modular to make larger things as well". Their answers:
  "It's ok to keep the completed showpieces except for the waterfalls but there should be simpler versions as well"; pieces for
  mountain ranges, cliffs and waterfalls, forests, towns and harbours; pieces join by overlapping, no snapping.
- Drawn since: the waterfall showpieces are out (8 finished stamps, 20 drawings left in Nature). New group `pieces()`: 17 simple
  stamps, 51 drawings (`stamp_pieces.cpp`, `stamp_town_pieces.cpp`), with `Finish.detail` 0.4 for fewer surface lines. Tried out
  by building a range, a forest, cliffs with falls, a walled town and a harbor from them. Waiting for the verdict.
- Verdict on the pieces: the small volcano is out (the detailed one is enough), a bit more texture on range peaks and foothills
  (done), "the rest is mostly fine". Decoration is next.
- "The original volcano still needed work. The lava doesn't look great": redrawn as smooth streams spilling from the pool through gaps in the
  rim (`drawStream` in `stamp_heights.cpp`). Waiting for the verdict.
- "Lava needs more work": now painted into the rock as heat (`Model::glow`), no outlines. Of four samples the user kept three
  ("All 3 versions are nice"): thin streams, glowing cracks, one river; each on both volcanoes, so 6 variants. The mountains'
  texture is approved. Decoration is next.
- Decoration drawn (`stamp_decoration.cpp`, on the flat `Sheet` in `stamp_sheet.h`): compass rose 2, title banner 3, scroll 3, scale bar
  2 (`scaleBarFor` finds round numbers for the map's scale; its numbers come with the labels), map border 3 (`mapBorder`, can be drawn
  in parts for large maps). Approved: every stamp is drawn. The stamp tool is built; see below.

## The stamp tool: the user's answers
- One tool for both: with a stamp chosen, clicks place it; Esc lets go of it, and then clicks select placed ones.
- Layers: a number from 1 to 20, new stamps get the slider's (10 at first); within a layer the lower one on the map is in front.
- Several at once: drag a box or Shift+click; every change works on all of them.
- Scatter: a mix ticked in the list. A checkbox, on at first, keeps it to land or to the sea.
- Own PNGs: sepia on an ink map, with a checkbox to keep their own colors.
- Travel: the ground under mountain and tree stamps counts as mountains and forest.
- The border is a choice in Map settings (none or one of three, a color); the scale bar is placed like a stamp.

## The stamp tool: built
- `src/core/map_stamps.*` (order, hit math, scatter, travel, undo), `src/core/stamp_pictures.*` (drawing on threads,
  laying on the finished picture, the border), `src/ui/map_maker_stamps.cpp` (on the map) and
  `src/ui/map_maker_stamp_panel.cpp` (list and options). Saved in the `.worldmap` head as `stamps` and `border`.
- Screenshots: `--show "worldmap:<name>:stamps[+place|+scatter|+chosen][+full]"`.
- The user approved the stamp tool's layout ("Layout is right").

## Labels: the user's answers
- Curving: straight at first; drag a handle in the middle to bend it into an arc, the ends to stretch and turn it.
- Ready-made styles (Region, City, Town, Sea, River, Mountains, Title); any single label can still be changed.
- Readable by an outline with sliders for its width and color; zero switches it off. No shadow.
- An optional link to a note: when publishing, linked labels become places on the map (route window, World page).
- All twelve fonts of the sample sheet (Cinzel, Cinzel Decorative, IM Fell small capitals and italic, Metamorphous,
  Uncial Antiqua, MedievalSharp, Almendra bold, Pirata One, Fondamento, Macondo, Trade Winds; Google Fonts, OFL).
- Styles start as an old atlas: IM Fell small capitals (regions, cities, mountains), IM Fell italic (seas, rivers),
  Cinzel Decorative (title). Labels always stand on top of every stamp; only the border covers them.
- Banners and scrolls have text of their own: it fits and curves with them, and moves, turns and resizes with them.

## Labels: built
- `src/core/map_labels.*` (fonts, layout on an arc, text on banners and scrolls, scale bar numbers, linked places),
  `src/ui/map_maker_labels.cpp` (on the map) and `src/ui/map_maker_label_panel.cpp`. Letters are white pictures from
  `StampPictures` (`letter:<font>:<code>`, the variant is the outline), colored when they're laid down.
- A town's or city's linked label puts its place on the nearest town stamp beside it, else on the label itself. `placed`
  in the file remembers what labels made in the note, so the user's own places are never touched.
- Screenshots: `--show "worldmap:<name>:labels[+label][+full]"`.
- Approved ("Labels are right"). #261 is fully built and waits for 1.1.0 and #260, as in HANDOFF-260.md (the changelog, the
  version).
- `wip/stamps/` (old drawings to copy from) is deleted; its last version is in commit 537aa1c.
