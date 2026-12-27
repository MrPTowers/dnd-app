# Picking up #511 (TaleSpire slabs, 1.1.0)

State on 2026-12-24. This branch, `wip/511-talespire-slabs`, is `main` at 1.0.5 plus the finished but unreleased slab
export. The `wip/` folder is only for the handover and must not reach `main`.

## Where it stands

- Done and on `main`: 1.0.1 (#529), 1.0.2 (#530), 1.0.3 (#531), 1.0.4 (#532), 1.0.5 (#533).
- Done here: the slab export, its tests, the DM guide section and the changelog section "1.1.0 - unreleased".
- **Waiting on:** the sixth paste test in TaleSpire. The newest changes have only been checked with `wip/view.py`.
- **Reviewed after the handover:** secret doors drawn with the Walls tool left a gap, and shelves in corners could vanish.
  Both are fixed, with tests, and codes 10 and 12 were made again: paste the files as they are now, not older copies.
  A library entry is tied to its campaign and map, updating keeps what the user wrote, and a taken name gets a number.
- Found and left, all rare: furniture on the border between two parts is squashed; a room added to a camp gets no walls;
  Small castles place a few roof tiles twice; a journey stop copies only part 1 of a split slab.
- After 1.1.0: check in before starting #260. Then #405, #261, #227, #262, #528, #263, #228, #264, #230, #265.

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

Fourth test (2026-12-27): the inns' rooms and bar and the temple were approved. Kitchens, stables and the smithy were too
bare. The user sent TaleSpire's piece index, asked for fuller ones, then for every other map type too, the temple
included. All of it is only in the slab; the drawn maps stay as they are.

Fifth test: copy a whole file from `wip/codes/` and paste it into a TaleSpire board. All are size 35 with 12 rooms.

| File | Map | Seed |
|---|---|---|
| `10-lively-inn.txt`, `11-roadside-inn.txt` | tavern | 6, 13 |
| `12-castle.txt`, `13-temple.txt`, `14-dungeon.txt`, `15-cave.txt` | castle, temple, dungeon, cave | 4, 3, 7, 3 |
| `16-sewer.txt`, `17-mine.txt` | sewer | 1, 2 |
| `18-ship.txt`, `19-camp.txt` | ship | 1, 2 |
| `20-forest.txt` | forest | 2 |

Fifth test: fuller rooms were welcome; the user then left it to us to decide how the maps and slabs could be better.
Done since: joined-up mine track, a ship at a quay (railings, sails, helm, guns), forest streams, ponds and standing
stones, the camp's fire circle, inn yards, cut-corner dungeon rooms, litter and torches in passages, mixed trees.

Sixth test: the codes above, made again (the dungeon is seed 7 now). Turns that could only be guessed from the piece
index: the track's bends (`railbend`), the cannons (should point out to sea), the ship's wheel, the bowsprit and the
rowing boat.

Result of the sixth test so far: the ship is still the weakest slab. Decided:
- Rebuild the ship before 1.1.0: a tall curved hull above the water, a raised stern with stairs up to it, full masts
  with stacked sails, rigging. Three sizes by map size (one mast, two masts, a three-mast galleon), and some maps show
  the ship at sea instead of at a quay. The drawn maps change to match.
- How the hull pieces fit is to be read from example slab codes the user will send. Read them only for how pieces fit
  and turn, copy no design, and keep the codes out of the repo.
- Wanted from a hand-built colosseum: raised levels, patterned floors, roofs and awnings. Decided: none of them in
  1.1.0; all wait for the next version. The arena map type is its own issue after 1.1.0.
- Seen there: a patterned walkway leading through plainer paving, a border in a second floor round the pit, dirt that
  frays into the grass, ground rising in low ledges, wide steps with planters on both sides, cloth over stalls, a
  fountain as the middle of the market, and cover of different heights in the pit.

How the ship pieces turn, read from two small two-masted ships (bow at low z, stern at high z):
- Deck edges (`Ship floor 2x1 edge`) and railings (`Ship fence side`, `end`): on the low-x side turned 90, on the
  high-x side 270. The low-x side takes the `starboard` ends, the high-x side the `port` ones.
- Curved stern floors and the stern's corner walls: turned 180, `R` on the low-x side, `L` on the high-x side. The
  raised stern deck is 2 above the main deck, with cabin walls and a door under its front edge.
- Bowsprit base and top: turned 180 to point at low z, the top 2 further out and 1.4 higher.
- Masts: base, then `mid` pieces every 2 up, then `top`. Triangular sails: `Sail Small` in rows 2 up, in one line at a
  slant to the keel, the `diagonal` pieces along the sloping edge.
- Small hulls: `boat small v1` front, mid and back overlapped in rows under the deck, each row higher and wider.
- The ship is rebuilt (`ShipPlan` in map_generator, `raiseShip`/`buildShip`/`buildBoat` in map_slab): three sizes, quay
  or at sea. Turns are written as if the bow pointed up z; `fit()` turns it all a quarter. Seventh paste test sent.
- Big hull, bow at high z: bow L low x and R high x, both turned 180; stern L low x and R high x, both 180, rudder 0;
  side panels 90 on low x, 270 on high x. Curved rails and floors: bow L low / R high turned 180, stern R low / L high
  turned 0. Curved walls 270 (mirrored one on low x). Stairs turned 0 climb towards low z.

A bigger castle with more floors comes after 1.1.0 as its own issue.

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

`wip/check.sh` should list one problem out of 48 maps: a mine cart touching a dungeon wall filler. All tests, clang-tidy on the
files changed here and `scripts/check_overflow.sh` passed on 2026-12-24.

CI runs by itself only on `main`. For this branch: `gh workflow run ci.yml --ref wip/511-talespire-slabs`. The run at the
handover (51637778810) was green everywhere. The one for 1.0.4 on `main` (51636534885) was green except macOS, which never
got a machine. The 1.0.1 run failed on Windows (MSVC) while configuring; 1.0.2 was green and the cause was never confirmed.

## Releasing 1.1.0, once the paste test is approved

1. On `main`: `git merge --squash wip/511-talespire-slabs`, then `git rm -rfq --cached wip && rm -r wip`.
2. Date the "1.1.0 - unreleased" changelog section. `CMakeLists.txt` already says 1.1.0.
3. Format, run every test and check, commit `Release 1.1.0: <name>` with `Closes #511`, and push.
4. When every CI job is green, push the annotated tag `v1.1.0`. Then delete this branch.
