# Picking up #511 (TaleSpire slabs, 1.1.0) and what comes after

State on 2026-12-27. This branch, `wip/511-talespire-slabs`, is `main` at 1.0.5 plus the finished but unreleased slab
export. The `wip/` folder is only for the handover and must not reach `main`.

## Where it stands

- Done here: the slab export, better generated maps, the rebuilt ship, their tests, the DM guide section and the
  changelog section "1.1.0 - unreleased".
- **Waiting on the user:** the seventh paste test in TaleSpire (below). 1.1.0 isn't released before they say it's good.
- Nothing else is planned for 1.1.0. No colosseum ideas go into it.
- Found and left, all rare: furniture on the border between two parts is squashed; a room added to a camp gets no walls;
  Small castles place a few roof tiles twice; a journey stop copies only part 1 of a split slab.

## Set up a computer

```bash
git clone --recurse-submodules -b wip/511-talespire-slabs https://github.com/MrPTowers/dnd-app.git
cd dnd-app
cmake -S . -B build
cmake --build build -j4
ctest --test-dir build --output-on-failure
```

`docs/building.md` has the packages and the Windows build. Optional: `scripts/fetch_5etools.sh` for the 5etools data,
and `scripts/make_demo_vault.py <folder>` for an invented vault to test with. For the checks:
`pip install clang-format==18.1.8 clang-tidy==18.1.8 pillow`. Pushing needs `gh auth login` or an SSH key.

TaleSpire is needed only for the paste test and for `scripts/make_slab_pieces.py`, whose output is already committed.

## The paste test

Seventh test: copy a whole file from `wip/codes/` and paste it into a TaleSpire board.

| File | Map | Seed | Size |
|---|---|---|---|
| `1-boat.txt`, `2-ship.txt` | ship | 1, 1 | 20, 35 |
| `3-galleon.txt`, `4-galleon-at-sea.txt` | ship | 3, 11 | 50 |
| `10-lively-inn.txt`, `11-roadside-inn.txt` | tavern | 6, 13 | 35 |
| `12-castle.txt`, `13-temple.txt`, `14-dungeon.txt`, `15-cave.txt` | castle, temple, dungeon, cave | 4, 3, 7, 3 | 35 |
| `16-sewer.txt`, `17-mine.txt` | sewer | 1, 2 | 35 |
| `19-camp.txt`, `20-forest.txt` | ship, forest | 2, 2 | 35 |

All with 12 rooms. To look at in the ships: gaps or wrongly turned pieces at the curved bow and stern and in the rails,
the slanted sail edges, which way the stairs climb, and the boat's hull (overlapped rowing boats, the least certain).
In the others, turns that could only be guessed: the mine track's bends (`railbend`), cannons (should point out to sea).

So far: the inns' rooms and bar and the temple were approved in the fourth test, fuller rooms were welcome in the fifth.
Of the sixth, only the ship got a verdict (too weak, so it was rebuilt). In the seventh (2026-12-27) the user pasted the
boat, the two-mast ship and a galleon and asked for no fixes: more decoration on ships goes in an issue of its own, not in
1.1.0. The other ten maps still need a verdict.

## The ships

`ShipPlan` in map_generator lays them out by map size: a boat, a two-mast ship, a galleon, at a quay or at sea. The
raised decks are drawn above the ship. In map_slab, `raiseShip` lifts everything to its height and `buildShip` or
`buildBoat` adds the hull, decks and masts, written as if the bow pointed up z; `fit()` turns it all a quarter. Ship maps
from before this have no plan and keep the old, flat slab. Example codes were read only for how pieces fit; no design is
copied, and those codes stay out of the repo.

How the ship pieces turn, read from two small two-masted ships (bow at low z, stern at high z):
- Deck edges (`Ship floor 2x1 edge`) and railings (`Ship fence side`, `end`): on the low-x side turned 90, on the
  high-x side 270. The low-x side takes the `starboard` ends, the high-x side the `port` ones.
- Curved stern floors and the stern's corner walls: turned 180, `R` on the low-x side, `L` on the high-x side. The
  raised stern deck is 2 above the main deck, with cabin walls and a door under its front edge.
- Bowsprit base and top: turned 180 to point at low z, the top 2 further out and 1.4 higher.
- Masts: base, then `mid` pieces every 2 up, then `top`. Triangular sails: `Sail Small` in rows 2 up, in one line at a
  slant to the keel, the `diagonal` pieces along the sloping edge.
- Small hulls: `boat small v1` front, mid and back overlapped in rows under the deck, each row higher and wider.
- Big hull, bow at high z: bow L low x and R high x, both turned 180; stern L low x and R high x, both 180, rudder 0;
  side panels 90 on low x, 270 on high x. Curved rails and floors: bow L low / R high turned 180, stern R low / L high
  turned 0. Curved walls 270 (mirrored one on low x). Stairs turned 0 climb towards low z.

## Decisions for #511

- Walls stand on the rock side, outside the rooms. One library entry per map, however many parts it takes.
- Furniture TaleSpire has nothing like, and secret doors, are left out and listed.
- Some variety in the tiles; the same map always gives the same slab.
- Small details (food, candles, books) are in the slab only. A two-floor inn's upstairs is built on top.
- Castles: thick walls to walk on, battlements, taller towers.

## Things learned about slabs

- Tiles are placed by the lowest corner of their turned box, props by their pivot.
- Turns are 15 degree steps; 6 is a quarter turn clockwise from above. At 0 a front faces up the map; most furniture
  with a front needs `turn` 2.
- The bar counter is a little short along x at turn 0, so a row along x needs a quarter turn or it shows gaps.
- A storey is 2.5 high: half a square of floor, then 2 of wall. A code may hold at most 30,720 bytes.

## Checks

After a build in `build/`, with Pillow for python3 (or `PYTHON=<venv>/bin/python`):

- `wip/check.sh`: 48 maps, pieces in walls or off the board. It should say "no problems".
- `python3 wip/overlap.py build/slabs`: pieces inside each other, after `check.sh`. Tree tops, sails and hull seams are fine.
- `wip/sheet.sh out.png "ship 1 20" "ship 3 50"`: drawn maps side by side.
- `python3 wip/side.py wip/codes/2-ship.txt out.png`: a slab from two sides and above.
- `wip/fuzz.cpp`: one map type (0 to 7) in many sizes; compile the map files with `-fsanitize=address,undefined`.

On 2026-12-27 all tests, clang-format, clang-tidy, the overflow check and the fuzz runs passed.
CI runs by itself only on `main`. For this branch: `gh workflow run ci.yml --ref wip/511-talespire-slabs`. Jobs that say
they never got a macOS runner aren't a fault in the code. Run 52187994016 is the ship rebuild.

## Releasing 1.1.0, once the paste test is approved

1. On `main`: `git merge --squash wip/511-talespire-slabs`, then `git rm -rfq --cached wip && rm -r wip`.
2. Date the "1.1.0 - unreleased" changelog section. `CMakeLists.txt` already says 1.1.0.
3. Format, run every test and check, commit `Release 1.1.0: <name>` with `Closes #511`, and push.
4. When every CI job is green, push the annotated tag `v1.1.0`. Then delete this branch.

## After 1.1.0

Built and waiting to be finished (changelog, version, one commit an issue, docs, screenshots, no `wip/`), in this order:
#260, #405, #261, #227, #262, #528, #263, #535, #228, #264. Each has a `wip/HANDOFF-*` or `wip/PLAN-*` file.

- `wip/264-city-extras` holds #260, #261, #262, #528, #263, #535, #228 and #264. `wip/PLANNED.md` there has #536.
- `wip/405-campaign-export` and `wip/227-backups` (made on top of 405) aren't merged into it. The export must then use the
  new link list and keep the notes' IDs.
- `wip/creature-stamps` is kept for later. #230 (Spanish) is parked.
- Then #265 or #536; the user hasn't chosen. Questions first, as always.

New issues wanted, all after 1.1.0:
- **Bigger castle:** a second floor on the keep, a dungeon below, rooms in the towers, bigger grounds.
- **Raised levels, patterned floors, roofs and awnings** for generated maps and slabs.
- **Arena map type**, after the one above.

Ideas for the last two, from a hand-built colosseum:
- Seen there: a patterned walkway leading through plainer paving, a border in a second floor round the pit, dirt that
  frays into the grass, ground rising in low ledges, wide steps with planters on both sides, cloth over stalls, a
  fountain as the middle of the market, and cover of different heights in the pit.
