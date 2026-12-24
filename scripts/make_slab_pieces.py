#!/usr/bin/env python3
"""Writes src/core/map_slab_pieces.inc (#511): the TaleSpire tiles and props generated maps are built from, with their
IDs and sizes read from an installed TaleSpire's own index. Fails on a name that's missing, deprecated or ambiguous.

  python3 scripts/make_slab_pieces.py "<TaleSpire folder>" [--check]
"""
import glob
import json
import os
import sys

# key: (folder, name in TaleSpire)
PIECES = {
    # Floors: <set>_floor1 (1x1) and <set>_floor2 (2x2), with an "_alt" now and then.
    "dungeon_floor1": ("Dungeon Cellar", "Dungeon Floor - Small"),
    "dungeon_floor2": ("Dungeon Cellar", "Dungeon Floor 02"),
    "dungeon_floor2_alt": ("Dungeon Cellar", "Dungeon Floor - Cracked"),
    "cave_floor1": ("Cavern", "Cave Floor - Rock 2"),
    "cave_floor1_alt": ("Cavern", "Cave Floor - Rock 03"),
    "cave_floor2": ("Cavern", "Cave Floor - Rock 01"),
    "sewer_floor1": ("Sewers", "Sewer Floor 01"),
    "sewer_floor2": ("Sewers", "Sewer Floor 03"),
    "sewer_floor2_alt": ("Sewers", "Sewer Floor Grate"),
    "tavern_floor1": ("Tavern", "Tavern Floor 01"),
    "tavern_floor1_alt": ("Tavern", "Tavern Floor 02"),
    "tavern_floor2": ("Tavern", "Tavern Floor 03"),
    "castle_floor1": ("Castle Fortified", "castle floor 1x1"),
    "castle_decor_floor1": ("Castle Fortified", "castle floor 1x1 decor A"),
    "temple_floor1": ("Marble Palace", "Palace Marble floor extra 1x1"),
    "temple_trim_floor1": ("Marble Palace", "Palace Marble floor 03"),
    "temple_floor2": ("Marble Palace", "Palace Marble floor extra 2x2"),
    "ship_floor1": ("Ship", "Ship floor 1x1"),
    "ship_floor2": ("Ship", "Ship floor 2x2"),
    "grass_floor1": ("Nature", "Grass 1x1"),
    "grass_floor2": ("Nature", "Grass - Lush"),
    "grass_floor2_alt": ("Nature", "Grass - Sparse"),
    "path_floor1": ("Nature", "gravel_1x1_01"),
    "water_floor1": ("TempWater", "tempWater1x1"),
    "water_floor2": ("TempWater", "tempWater2x2"),
    # Walls: 1 and 2 squares long, half a square thick; caves and sewers fill whole squares.
    "dungeon_wall1": ("Dungeon Cellar", "Dungeon Wall 01"),
    "dungeon_wall2": ("Dungeon Cellar", "Dungeon Wall 02"),
    "dungeon_wall2_alt": ("Dungeon Cellar", "Dungeon Wall - Ruined With Ruits"),
    "dungeon_filler": ("Dungeon Cellar", "Dungeon Wall Corner Filler"),
    "tavern_wall1": ("Tavern", "Tavern Wall - Small 01"),
    "tavern_wall2": ("Tavern", "Tavern Wall 01"),
    "tavern_wall2_alt": ("Tavern", "Wall Only With Window"),
    "tavern_filler": ("Tavern", "Tavern Inner Corner 2"),
    "castle_wall1": ("Castle Fortified", "castle wall 1x1 base"),
    "castle_wall2": ("Castle Fortified", "castle wall 2x2 base"),
    "castle_wall2_alt": ("Castle Fortified", "castle wall 2x2 base w shield"),
    "castle_filler": ("Castle Fortified", "castle wall filler_base"),
    "temple_wall1": ("Marble Palace", "Palace Marble wall base 03"),
    "temple_wall2": ("Marble Palace", "Palace Marble wall base 01"),
    "temple_wall2_alt": ("Marble Palace", "Palace Marble wall window base"),
    "temple_filler": ("Marble Palace", "Palace Marble wall filler"),
    "ship_wall1": ("Ship", "Ship wall basic 1x1"),
    "ship_wall2": ("Ship", "Ship wall basic 2x2"),
    "ship_filler": ("Ship", "Ship wall basic filler"),
    "cave_block": ("Cavern", "Cave Wall 01"),
    "cave_block_alt": ("Cavern", "Cave Wall 02"),
    "sewer_block": ("Sewers", "Sewer Wall - Small"),
    "crenel_top1": ("CastleRuins", "Castle Ruins Crenellation - Small"),
    "crenel_top2": ("CastleRuins", "Castle Ruins Crenellation - Large"),
    # Doors, 1 and 2 squares wide.
    "dungeon_door1": ("Doors", "Door - Dungeon"),
    "dungeon_door2": ("Doors", "Doors - Dungeon Double"),
    "tavern_door1": ("Doors", "Door -Peasant"),
    "tavern_door2": ("Doors", "Door -Peasant double"),
    "castle_door1": ("Doors", "castle door 2x2 single"),
    "castle_door2": ("Doors", "castle door 2x2 double"),
    "temple_door1": ("Doors", "Door - Fancy"),
    "temple_door2": ("Doors", "Door - Fancy double"),
    "ship_door1": ("Doors", "ship door"),
    "ship_door2": ("Doors", "ship door double"),
    # Furniture and things.
    "table": ("Furniture", "table wood 01"),
    "roundtable": ("Furniture", "table wood round 01"),
    "chair": ("Furniture", "chair wood 01"),
    "stool": ("Furniture", "stool wood 02"),
    "bench": ("Furniture", "Bench -Shabby"),
    "desk": ("Furniture", "desk_study_01"),
    "bookshelf": ("Furniture", "Bookshelf 01"),
    "bookshelf_b": ("Furniture", "Bookshelf 02"),
    "bookpile": ("Misc. Interior", "Book Pile 01"),
    "plinth": ("Misc. Interior", "plinth stone"),
    "openbook": ("Misc. Interior", "book open"),
    "wardrobe": ("Furniture", "Dresser 01"),
    "bed": ("Furniture", "Red Bed"),
    "doublebed": ("Furniture", "Bed Double Moorgoth"),
    "bunk": ("Furniture", "Bed foldable 01"),
    "bedroll": ("Camping", "Bed floor 01"),
    "hammock": ("Furniture", "bed sling"),
    "rug": ("Misc. Interior", "rug_03"),
    "chest": ("Traps & Treasure", "Leather Chest"),
    "throne": ("Furniture", "Stone Throne"),
    "candelabra": ("Lights", "Candleabra Triple"),
    "fireplace": ("Misc. Interior", "Fireplace on Moorgoth"),
    "cauldron": ("Containers", "Cauldron"),
    "shelf": ("Crafting", "Alchemy, shelf 01"),
    "shelf_b": ("Crafting", "Alchemy, shelf 02"),
    "keg": ("Containers", "Dark Barrel 01"),
    "sack_a": ("Containers", "sack_01"),
    "sack_b": ("Containers", "sack_03"),
    "workbench": ("Crafting", "Workbench"),
    "anvil": ("Crafting", "Anvil"),
    "forge": ("Crafting", "Forge"),
    "hay": ("Misc. Exterior", "Straw stacks 01"),
    "weaponrack": ("Crafting", "Weapon Rack"),
    "armorstand": ("Crafting", "Armor Rack"),
    "bars": ("Dungeon Cellar", "Prison Cage wall"),
    "shackles": ("Grim", "Prison floor cuff 01"),
    "torturerack": ("Grim", "Table Torture 01"),
    "cage": ("Grim", "Cage Torture 01"),
    "target": ("Misc. Exterior", "target_arrow_01"),
    "coffin": ("Containers", "Basic Coffin"),
    "bonepile": ("Grim", "Bone Pile 01"),
    "font": ("Misc. Exterior", "fountain gargoyle 01"),
    "mushrooms": ("Nature", "Mushroom Patch (Forest) 01"),
    "nest": ("Nature", "Nest (Large)"),
    "stalagmite": ("Nature", "Stalagmite_02"),
    "crystals": ("Nature", "Crystal 02"),
    "webs": ("Grim", "Spiderweb03"),
    "logs": ("Misc. Interior", "Log Pile"),
    "stump": ("Nature", "Stackable Pine Stump"),
    "cannon": ("Ship", "ship cannon static"),
    "bigcrate": ("Containers", "Dark Crate Large 01"),
    "bigcrate_b": ("Containers", "Dark Crate Large 02"),
    "softcargo": ("Containers", "cargo soft"),
    "minecart": ("Cavern", "Cavern Rails - Cart (Coal)"),
    "ropecoil": ("Ship", "rope pile spare"),
    "tree": ("Nature", "Tree 01"),
    "bush": ("Nature", "Bush - Medium"),
    "pillar": ("Dungeon Cellar", "Dungeon Pillar"),
    "pillar_castle": ("Misc. Interior", "castle pillar"),
    "pillar_temple": ("Marble Palace", "Palace Marble pillar base"),
    "altar": ("Misc. Interior", "Palace Marble Rim square base"),
    "statue": ("Misc. Exterior", "Knight Statue"),
    "bar": ("Tavern", "Bar Counter"),
    "brazier": ("Lights", "Brazier"),
    "barrel": ("Containers", "Barrel"),
    "crate": ("Containers", "Crate - Large"),
    "rubble": ("Misc. Exterior", "Castle Ruins Rockpile"),
    "campfire": ("Camping", "Campfire"),
    "well": ("Misc. Exterior", "Well 01"),
    "boulder": ("Nature", "Boulder - Large"),
    "wagon": ("Misc. Exterior", "Wooden Cart"),
    "mast": ("Ship", "Ship Mast base"),
    "mast_top": ("Ship", "Ship Mast mid"),
    "hatch": ("Doors", "Wood Hatch - Square floor"),
    "grate": ("Doors", "Metal Bar Hatch - Square floor"),
    "sarcophagus": ("Containers", "Sarcophagus"),
    "rail": ("Cavern", "Cavern Rails 01"),
    "tent": ("Camping", "Tent 01"),
    "stair": ("Tavern", "Tavern Stair"),
    "stair_block": ("Tavern", "Tavern Stairs Block"),
    # Small details (#511): on tables, walls and altars.
    "candle": ("Lights", "Candle"),
    "plate": ("Food & Drink", "Plate"),
    "beer": ("Food & Drink", "glass of beer 01"),
    "wine": ("Food & Drink", "glass of wine 01"),
    "stew": ("Food & Drink", "Soup, Mushroom"),
    "bread": ("Food & Drink", "Bread loaf, round"),
    "cheese": ("Food & Drink", "Cheese"),
    "pie": ("Food & Drink", "Fruit Pie"),
    "pitcher": ("Food & Drink", "Pitcher"),
    "jug": ("Food & Drink", "jug 03"),
    "bottle_a": ("Food & Drink", "jug brown"),
    "bottle_b": ("Food & Drink", "jug green"),
    "garlic": ("Food & Drink", "garlic basket"),
    "sidetable": ("Furniture", "round_side_table_01"),
    "wall_torch": ("Lights", "Torch wall wood stone on"),
    "wall_lantern": ("Lights", "Lantern on hook 01"),
    "wall_lamp": ("Lights", "Palace Marble lamp wall"),
    "banner_a": ("Misc. Interior", "banner_01"),
    "banner_b": ("Misc. Interior", "banner_01b"),
    "statue_big": ("Misc. Exterior", "statue_lg_hooded_01"),
    "carpet_wide": ("Misc. Interior", "rug_04"),
    "carpet": ("Misc. Interior", "rug_03a"),
    "dais": ("Castle Fortified", "castle floor 1x1 purple"),
}


def main():
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    args = [a for a in sys.argv[1:] if a != "--check"]
    if len(args) != 1:
        sys.exit(__doc__)
    found = {}
    for path in glob.glob(os.path.join(glob.escape(args[0]), "Taleweaver", "*", "index.json")):
        with open(path, encoding="utf-8-sig") as f:
            index = json.load(f)
        for kind in ("Tiles", "Props"):
            for x in index[kind] or []:
                if not x["IsDeprecated"]:
                    found.setdefault((x["Folder"], x["Name"].strip()), []).append((kind == "Props", x))
    out = ["// Generated by scripts/make_slab_pieces.py from TaleSpire's index: don't edit.",
           "// key, ID, size (x, y up, z) in squares, whether it's a prop, the middle of its base from its pivot"]
    bad = []
    for key, where in PIECES.items():
        hits = found.get((where[0], where[1].strip()), [])
        if len(hits) != 1:
            bad.append(f"{key}: {where} matches {len(hits)} pieces")
            continue
        prop, x = hits[0]
        e = x["ColliderBoundsBound"]["m_Extent"]
        c = x["ColliderBoundsBound"]["m_Center"]
        size = ", ".join(f"{2 * e[a]:.3f}" for a in "xyz")
        # A tile is placed by its lowest corner, a prop by its pivot: how far that is from the middle of its base.
        off = (c["x"], c["y"] - e["y"], c["z"]) if prop else (0, 0, 0)
        pivot = ", ".join(f"{round(v, 3) + 0.0:.3f}" for v in off)
        out.append(f'{{"{key}", "{x["Id"]}", {size}, {str(prop).lower()}, {pivot}}}, // {where[1].strip()}')
    if bad:
        sys.exit("\n".join(bad))
    text = "\n".join(out) + "\n"
    target = os.path.join(root, "src", "core", "map_slab_pieces.inc")
    if "--check" in sys.argv:
        with open(target, encoding="utf-8") as f:
            sys.exit(0 if f.read() == text else "map_slab_pieces.inc doesn't match this TaleSpire")
    with open(target, "w", encoding="utf-8") as f:
        f.write(text)
    print(f"{len(PIECES)} pieces")


main()
