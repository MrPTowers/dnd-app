#include "test_framework.h"

#include "core/map_slab.h"
#include "core/own_background.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <set>
#include <string>
#include <vector>

namespace {
std::string hex(const std::string& data) {
    static const char* const kHex = "0123456789abcdef";
    std::string out;
    for (const char c : data) {
        out += kHex[static_cast<std::uint8_t>(c) >> 4];
        out += kHex[static_cast<std::uint8_t>(c) & 15];
    }
    return out;
}

const dnd::SlabAsset& asset(const dnd::SlabPlacement& p) {
    return dnd::slabAssets()[static_cast<std::size_t>(p.asset)];
}

int countOf(const dnd::MapSlab& slab, const std::string& start) {
    int n = 0;
    for (const auto& part : slab.parts)
        for (const auto& p : part.pieces) n += std::string(asset(p).key).rfind(start, 0) == 0;
    return n;
}

// A 4x3 room at (2, 2) on rock, 8 squares a side.
dnd::GeneratedMap oneRoom(dnd::MapType type) {
    dnd::GeneratedMap m;
    m.options.type = type;
    m.width = m.height = 8;
    m.tiles.assign(64, dnd::kRock);
    m.region.assign(64, -1);
    dnd::addGeneratedRoom(m, 2, 2, 4, 3);
    m.props.clear();
    dnd::rebuildWalls(m);
    return m;
}
} // namespace

TEST(map_slab_format) {
    // TaleSpire's own copy of one double door, turned half round (from the issue's samples).
    const int door = dnd::slabAsset("dungeon_door2");
    CHECK(door >= 0);
    CHECK((hex(dnd::slabBytes({{door, 5, 0.5, 7, 12}}))) ==
          (std::string("cefaced10200010000002faa63e917ec41489887721c9d37161d0100000000000000000000030000")));
    // Two pieces: moved so the lowest corner is at 0, in hundredths of a square.
    const std::string two = dnd::slabBytes({{door, 1, 0, 1, 0}, {door, 2.5, 0.5, 4, 6}});
    CHECK((two.size()) == (std::size_t{10 + 20 + 16 + 2}));
    std::uint64_t v = 0;
    for (int i = 0; i < 8; ++i)
        v |= static_cast<std::uint64_t>(static_cast<std::uint8_t>(two[38 + static_cast<std::size_t>(i)])) << (8 * i);
    CHECK((v & 0x3FFFF) == (std::uint64_t{150}));
    CHECK((v >> 18 & 0x3FFFF) == (std::uint64_t{50}));
    CHECK((v >> 36 & 0x3FFFF) == (std::uint64_t{300}));
    CHECK((v >> 54) == (std::uint64_t{6}));
    std::size_t packed = 0;
    const std::string code = dnd::slabCode({{door, 0, 0, 0, 0}}, &packed);
    CHECK(code.rfind("H4sIAAAAAAAACj", 0) == 0);
    CHECK((dnd::base64Decode(code)->size()) == (packed));
}

TEST(map_slab_room) {
    const auto slab = dnd::buildMapSlab(oneRoom(dnd::MapType::Dungeon));
    CHECK((slab.parts.size()) == (std::size_t{1}));
    double floor = 0, wall = 0;
    for (const auto& p : slab.parts[0].pieces) {
        const std::string key = asset(p).key;
        const bool turned = p.rot % 12 == 6;
        const double w = turned ? asset(p).sz : asset(p).sx, d = turned ? asset(p).sx : asset(p).sz;
        if (key.find("_floor") != std::string::npos) {
            floor += w * d;
            CHECK((p.y) == (0.0));
            continue;
        }
        if (key == "wall_torch") { // on the room's side of the wall, its back to it
            CHECK(p.y > 1.5 && p.x >= 1.99 && p.x + w <= 6.01 && p.z >= 2.99 && p.z + d <= 6.01);
            CHECK(p.x < 2.01 || p.x + w > 5.99 || p.z < 3.01 || p.z + d > 5.99);
            continue;
        }
        CHECK((p.y) == (0.5));
        // Outside the room: x 2 to 6, and z 3 to 6 (rows 2 to 4 of 8, from the bottom).
        CHECK(p.x + w <= 2.02 || p.x >= 5.98 || p.z + d <= 3.02 || p.z >= 5.98);
        if (key.find("_wall") != std::string::npos) wall += std::max(w, d);
    }
    CHECK(floor > 29.9 && floor < 30.1);             // the room and the ring of squares its walls stand on
    CHECK(wall > 13.9 && wall < 14.1);               // its sides
    CHECK((countOf(slab, "dungeon_filler")) == (4)); // its corners
    // A cave's walls fill the squares around it, corners too.
    CHECK((countOf(dnd::buildMapSlab(oneRoom(dnd::MapType::Cave)), "cave_block")) == (18));
}

TEST(map_slab_walls_lie_along_their_side) {
    // Every wall and door of a building outdoors, whichever way TaleSpire keeps the piece, is thin across its side.
    dnd::GeneratedMap m = oneRoom(dnd::MapType::Tavern);
    for (auto& t : m.tiles)
        if (t == dnd::kRock) t = dnd::kGround;
    for (auto& r : m.region)
        if (r < 0) r = 0;
    int windows = 0;
    for (m.options.seed = 1; m.options.seed <= 30; ++m.options.seed) {
        const auto slab = dnd::buildMapSlab(m);
        CHECK(countOf(slab, "tavern_filler") == 4);
        for (const auto& p : slab.parts[0].pieces) {
            const std::string key = asset(p).key;
            if (key.find("_wall") == std::string::npos) continue;
            windows += key == "tavern_wall2_alt";
            const bool turned = p.rot % 12 == 6;
            const double w = turned ? asset(p).sz : asset(p).sx, d = turned ? asset(p).sx : asset(p).sz;
            const bool side = p.x + w <= 2.02 || p.x >= 5.98; // left or right of the room
            CHECK(side ? w < 0.6 : d < 0.6);
        }
    }
    CHECK(windows > 0);
}

TEST(map_slab_doors_and_furniture) {
    dnd::GeneratedMap m = oneRoom(dnd::MapType::Dungeon);
    m.doors.push_back({3, 2, 4, 2});
    dnd::MapDoor secret{2, 3, 2, 4};
    secret.secret = true;
    m.doors.push_back(secret);
    dnd::placeGeneratedProp(m, "bookshelf", 3, 3, 0);
    dnd::placeGeneratedProp(m, "bathtub", 3, 4, 0);
    dnd::rebuildWalls(m);
    const auto slab = dnd::buildMapSlab(m);
    CHECK((countOf(slab, "dungeon_door")) == (1));
    CHECK((countOf(slab, "bookshelf")) == (2));
    CHECK((slab.skipped.size()) == (std::size_t{1}));
    CHECK((slab.skipped[0]) == (std::string("Bathtub")));
    CHECK((slab.secrets.size()) == (std::size_t{1}));
    CHECK((slab.secrets[0]) == (std::string("Between the rock and room 1 (3 across, 4 down)")));
}

TEST(map_slab_drawn_secret_door_is_wall) {
    // A door drawn with the Walls tool cuts its wall; ticked Secret, the slab still has the wall there.
    dnd::GeneratedMap m = oneRoom(dnd::MapType::Dungeon);
    const auto wallOf = [](const dnd::GeneratedMap& map) {
        double wall = 0;
        const auto slab = dnd::buildMapSlab(map);
        for (const auto& p : slab.parts[0].pieces)
            if (std::string(asset(p).key).find("_wall") != std::string::npos)
                wall += std::max(asset(p).sx, asset(p).sz);
        return wall;
    };
    const double before = wallOf(m);
    dnd::BattleMap b;
    b.walls = m.walls;
    CHECK(dnd::cutWallsUnder(b, 3, 2, 4, 2));
    dnd::MapDoor door{3, 2, 4, 2};
    door.secret = true;
    b.doors.push_back(door);
    dnd::applyWallEdits(m, b.walls, b.doors);
    CHECK(std::abs(wallOf(m) - before) < 0.1);
    CHECK((dnd::buildMapSlab(m).secrets.size()) == (std::size_t{1}));
}

TEST(map_slab_shelves_in_corners_stay) {
    // Shelves and racks in a corner lose at most the half in the wall beside them, never both (temple seed 1 had
    // one): each bookshelf drawn has a piece where it stands.
    for (const auto type : {dnd::MapType::Tavern, dnd::MapType::Temple, dnd::MapType::Castle})
        for (unsigned seed = 1; seed <= 8; ++seed) {
            dnd::GenOptions o;
            o.type = type;
            o.seed = seed;
            const auto m = dnd::generateMap(o);
            if (m.variant.find("two-floor") != std::string::npos) continue;
            const auto slab = dnd::buildMapSlab(m);
            for (const auto& prop : m.props) {
                if (prop.kind != "bookshelf") continue;
                const double cx = prop.x + prop.w / 2, cz = m.height - prop.y - prop.h / 2;
                bool built = false; // a piece within its box, or just off it when a wall pushed it
                for (const auto& part : slab.parts)
                    for (const auto& p : part.pieces) {
                        if (std::string(asset(p).key).rfind("bookshelf", 0) != 0) continue;
                        const bool turned = p.rot % 12 == 6;
                        const double x = p.x + (turned ? asset(p).sz : asset(p).sx) / 2;
                        const double z = p.z + (turned ? asset(p).sx : asset(p).sz) / 2;
                        built = built || (std::abs(x - cx) < prop.w / 2 + 0.3 && std::abs(z - cz) < prop.h / 2 + 0.3);
                    }
                CHECK(built);
            }
        }
}

TEST(map_slab_furniture_faces_the_room) {
    // A bookshelf against the top wall: a half turn, as TaleSpire's own faces up the map, and close to the wall.
    dnd::GeneratedMap m = oneRoom(dnd::MapType::Dungeon);
    dnd::placeGeneratedProp(m, "bookshelf", 3, 2, 0);
    const auto slab = dnd::buildMapSlab(m);
    int seen = 0;
    for (const auto& p : slab.parts[0].pieces)
        if (std::string(asset(p).key).rfind("bookshelf", 0) == 0) {
            ++seen;
            CHECK(p.rot == 12);
            CHECK(p.z + asset(p).sz > 5.9 && p.z + asset(p).sz <= 6.0); // the room's top is 6 up from the bottom
        }
    CHECK(seen == 2);
    // Two rooms that touch: the wall stands in the second, and its furniture keeps clear of it.
    m = oneRoom(dnd::MapType::Tavern);
    m.width = 12;
    m.tiles.assign(96, dnd::kGround);
    m.region.assign(96, 0);
    m.rooms.clear();
    for (int n = 1; n <= 2; ++n) {
        dnd::GenRoom r;
        r.x = n * 4 - 2;
        r.y = 2;
        r.w = 4;
        r.h = 3;
        m.rooms.push_back(r);
        for (int y = 2; y < 5; ++y)
            for (int x = r.x; x < r.x + 4; ++x) {
                m.tiles[static_cast<std::size_t>(y) * 12 + static_cast<std::size_t>(x)] = dnd::kWood;
                m.region[static_cast<std::size_t>(y) * 12 + static_cast<std::size_t>(x)] = n;
            }
    }
    CHECK(dnd::placeGeneratedProp(m, "wardrobe", 6, 2, 3) >= 0); // its back to the wall they share
    const auto shared = dnd::buildMapSlab(m);
    for (const auto& p : shared.parts[0].pieces)
        if (std::string(asset(p).key) == "wardrobe") CHECK(p.x >= 6.49);
}

TEST(map_slab_props_are_placed_by_their_pivot) {
    // A bed is 0.91 x 1.87: its position is the middle of its base, not a corner (the second paste test).
    const int floor = dnd::slabAsset("tavern_floor2"), bed = dnd::slabAsset("bed");
    const auto& b = dnd::slabAssets()[static_cast<std::size_t>(bed)];
    CHECK(b.prop && !dnd::slabAssets()[static_cast<std::size_t>(floor)].prop);
    for (const int rot : {0, 6, 12, 18}) {
        const double w = rot % 12 ? b.sz : b.sx, d = rot % 12 ? b.sx : b.sz;
        const std::string data = dnd::slabBytes({{floor, 0, 0, 0, 0}, {bed, 5 - w / 2, 0.5, 5 - d / 2, rot}});
        bool seen = false;
        for (std::size_t at = 10 + 2 * 20; at + 8 <= data.size(); at += 8) {
            std::uint64_t v = 0;
            for (std::size_t i = 0; i < 8; ++i)
                v |= static_cast<std::uint64_t>(static_cast<std::uint8_t>(data[at + i])) << (8 * i);
            const double x = static_cast<double>(v & 0x3FFFF) / 100, z = static_cast<double>(v >> 36 & 0x3FFFF) / 100;
            seen = seen || (std::abs(x - 5) < 0.1 && std::abs(z - 5) < 0.1);
        }
        CHECK(seen);
    }
}

TEST(map_slab_upstairs_on_top) {
    dnd::GenOptions o;
    o.type = dnd::MapType::Tavern;
    o.width = o.height = 35;
    o.rooms = 12;
    dnd::GeneratedMap m;
    for (o.seed = 1; m.variant != "two-floor inn"; ++o.seed) m = dnd::generateMap(o);
    const auto slab = dnd::buildMapSlab(m);
    const auto& hall = m.rooms[0];
    int beds = 0;
    for (const auto& p : slab.parts[0].pieces) {
        const std::string key = asset(p).key;
        if (key != "bed" && key != "bunk" && key != "doublebed") continue;
        ++beds;
        CHECK(p.y > 2.9 && p.y < 3.1); // on the storey above, inside the building's walls
        CHECK(p.x > hall.x - 0.1 && p.x < hall.x + hall.w);
    }
    CHECK(beds >= 4);
    CHECK(countOf(slab, "grass") > 0 && countOf(slab, "candle") > 0);
}

TEST(map_slab_castle_battlements) {
    dnd::GenOptions o;
    o.type = dnd::MapType::Castle;
    o.seed = 4;
    const auto m = dnd::generateMap(o);
    const auto slab = dnd::buildMapSlab(m);
    int walk = 0, roof = 0, crenels = 0;
    for (const auto& part : slab.parts)
        for (const auto& p : part.pieces) {
            const std::string key = asset(p).key;
            walk += key == "castle_floor1" && p.y == 2.5;
            roof += key == "castle_floor1" && p.y == 5.0;
            crenels += key.rfind("crenel", 0) == 0;
            if (key.rfind("crenel", 0) == 0) CHECK(p.y == 3.0 || p.y == 5.5);
        }
    CHECK(walk > 100);
    CHECK(roof == 4 * 49); // four towers, with their walls
    CHECK(crenels > 60);
}

TEST(map_slab_bar_has_no_gaps) {
    // The counter piece is short along its x, so a row along the map's x is turned a quarter.
    dnd::GeneratedMap m = oneRoom(dnd::MapType::Tavern);
    m.props.push_back({"bar", 2, 3.15, 3, 0.7, false});
    const auto slab = dnd::buildMapSlab(m);
    int counters = 0;
    for (const auto& p : slab.parts[0].pieces)
        if (std::string(asset(p).key) == "bar") {
            ++counters;
            CHECK(p.rot % 12 == 6);
        }
    CHECK(counters == 3);
}

TEST(map_slab_kitchens_stables_and_smithies_are_filled) {
    dnd::GenOptions o;
    o.width = o.height = 35;
    o.rooms = 12;
    o.type = dnd::MapType::Tavern;
    o.seed = 13; // a roadside inn, with a stable
    auto map = dnd::generateMap(o);
    auto slab = dnd::buildMapSlab(map);
    CHECK(countOf(slab, "counter") >= 1);
    CHECK(countOf(slab, "rack_pots") >= 1);
    CHECK(countOf(slab, "pig_roast") >= 1);
    CHECK(countOf(slab, "fence") >= 1);
    CHECK(countOf(slab, "hay") >= 2);
    CHECK(countOf(slab, "bucket") >= 2);
    CHECK(slab.skipped.empty()); // the stalls' buckets stand in for the trough
    o.type = dnd::MapType::Castle;
    o.seed = 4;
    slab = dnd::buildMapSlab(dnd::generateMap(o));
    for (const char* key : {"counter", "fence", "haystack", "coal", "bellows", "weapon_table", "painting"})
        CHECK(countOf(slab, key) >= 1);
}

TEST(map_slab_dressing_stands_clear) {
    // What the slab adds to rooms is never inside something else, nor in the square inside a door.
    static const std::set<std::string> kAdded = {
        "counter",   "rack_pots",    "rack_jars",   "rack_empty",    "apples",        "baskets",      "crate_food",
        "sacks_big", "ash_bucket",   "fire_tools",  "bellows",       "haystack",      "coal",         "weapon_table",
        "globe",     "armchair",     "crate_stack", "barrels",       "candle_tall",   "sword_shield", "mirror",
        "pedestal",  "marble_lamp",  "gold_chest",  "iron_maiden",   "stocks",        "skulls",       "bones_wide",
        "treasure",  "treasure_big", "boots",       "marble_banner", "painting_king", "straw_bed",    "wall_cuffs"};
    for (const auto type : {dnd::MapType::Tavern, dnd::MapType::Temple, dnd::MapType::Castle, dnd::MapType::Dungeon,
                            dnd::MapType::Sewer, dnd::MapType::Cave})
        for (std::uint32_t seed = 1; seed <= 6; ++seed) {
            dnd::GenOptions o;
            o.type = type;
            o.seed = seed;
            o.width = o.height = 35;
            o.rooms = 12;
            const auto map = dnd::generateMap(o);
            const auto slab = dnd::buildMapSlab(map);
            CHECK(slab.parts.size() == 1);
            struct Solid {
                double x0, y0, z0, x1, y1, z1;
                bool added, door;
            };
            std::vector<Solid> solids;
            for (const auto& p : slab.parts[0].pieces) {
                const auto& a = asset(p);
                const std::string key = a.key;
                if (key.find("floor") != std::string::npos || key == "dais" || key == "rail" || key == "puddle")
                    continue;
                const bool turned = p.rot % 12 == 6;
                solids.push_back({p.x, p.y, p.z, p.x + (turned ? a.sz : a.sx), p.y + a.sy, p.z + (turned ? a.sx : a.sz),
                                  kAdded.count(key) > 0, key.find("_door") != std::string::npos});
            }
            int added = 0, inside = 0, blocking = 0;
            for (const auto& a : solids) {
                if (!a.added) continue;
                ++added;
                for (const auto& b : solids) {
                    if (&a == &b) continue;
                    const double x = std::min(a.x1, b.x1) - std::max(a.x0, b.x0);
                    const double y = std::min(a.y1, b.y1) - std::max(a.y0, b.y0);
                    const double z = std::min(a.z1, b.z1) - std::max(a.z0, b.z0);
                    inside += x > 0.03 && y > 0.03 && z > 0.03;
                    // Within half a square of a door's face.
                    const bool flat = b.x1 - b.x0 > b.z1 - b.z0;
                    blocking += b.door && y > 0.03 && x > (flat ? 0.03 : -0.45) && z > (flat ? -0.45 : 0.03);
                }
            }
            CHECK(added > (type == dnd::MapType::Cave ? 0 : 5)); // some caves are mostly bare stone
            CHECK(inside == 0);
            CHECK(blocking == 0);
        }
}

TEST(map_slab_ships_mines_and_woods) {
    dnd::GenOptions o;
    o.width = o.height = 35;
    o.rooms = 12;
    o.type = dnd::MapType::Ship;
    int ships = 0, camps = 0, mines = 0;
    for (o.seed = 1; o.seed <= 8; ++o.seed) {
        const auto m = dnd::generateMap(o);
        const auto slab = dnd::buildMapSlab(m);
        if (m.variant == "camp") {
            ++camps;
            CHECK(countOf(slab, "tent") >= 3);
            CHECK(countOf(slab, "ship_floor") == 0); // the tents stand on the grass
            continue;
        }
        ++ships;
        CHECK(countOf(slab, "hull_") >= 20 && countOf(slab, "hull_bow") == 2 && countOf(slab, "hull_stern") == 2);
        CHECK(countOf(slab, "mast_tip") == 2 && countOf(slab, "lookout") == 1);
        CHECK(countOf(slab, "sail") >= 20 && countOf(slab, "jib") >= 10 && countOf(slab, "shroud") >= 8);
        CHECK(countOf(slab, "figurehead") == 1 && countOf(slab, "bowsprit") == 2 && countOf(slab, "helm") == 1);
        CHECK(countOf(slab, "ship_stair") == (dnd::shipPlan(m)->quay ? 8 : 6));
        CHECK(countOf(slab, "cannon") >= 3);
    }
    CHECK(ships > 0 && camps > 0);
    o.type = dnd::MapType::Sewer;
    for (o.seed = 1; o.seed <= 8; ++o.seed) {
        const auto m = dnd::generateMap(o);
        if (m.variant != "mine") continue;
        ++mines;
        // A length for every one drawn, the straight ones along the way they're drawn.
        int flat = 0, up = 0, bends = 0;
        for (const auto& p : m.props) {
            flat += p.kind == "rail" && p.w > p.h;
            up += p.kind == "rail" && p.h > p.w;
            bends += p.kind == "railbend";
        }
        int slabFlat = 0, slabUp = 0, slabBends = 0;
        const auto slab = dnd::buildMapSlab(m);
        for (const auto& p : slab.parts[0].pieces) {
            const std::string key = asset(p).key;
            slabFlat += key == "rail" && p.rot % 12 == 6;
            slabUp += key == "rail" && p.rot % 12 == 0;
            slabBends += key == "railbend";
        }
        CHECK(flat == slabFlat && up == slabUp && bends == slabBends);
    }
    CHECK(mines > 0);
    o.type = dnd::MapType::Forest;
    o.seed = 2;
    const auto slab = dnd::buildMapSlab(dnd::generateMap(o));
    CHECK(countOf(slab, "pine_top") > 5 && countOf(slab, "tree") > 5);
}

TEST(map_slab_ship_decks) {
    for (const int side : {20, 35, 50})
        for (std::uint32_t seed = 1; seed <= 12; ++seed) {
            dnd::GenOptions o;
            o.type = dnd::MapType::Ship;
            o.seed = seed;
            o.width = o.height = side;
            const auto m = dnd::generateMap(o);
            const auto plan = dnd::shipPlan(m);
            if (!plan) continue;
            const auto slab = dnd::buildMapSlab(m);
            CHECK(slab.parts.size() == 1);
            const double deck = plan->masts == 1 ? 2.25 : 4.75;
            std::set<std::pair<int, int>> main, raised; // squares with a deck under them
            for (const auto& p : slab.parts[0].pieces) {
                const auto& a = asset(p);
                const std::string key = a.key;
                // All over the map's own squares.
                const bool turned = p.rot % 12 == 6;
                const double w = turned ? a.sz : a.sx, d = turned ? a.sx : a.sz;
                CHECK(p.y >= -0.01 && p.x >= -0.01 && p.z >= -0.01 && p.x + w <= side + 0.01 && p.z + d <= side + 0.01);
                if (key == "helm") CHECK(p.y > deck + 2.4 && p.y < deck + 2.6); // on the stern deck
                if (key == "cannon") CHECK(p.y > deck && p.y < deck + 1);
                if (key.rfind("ship_floor", 0) != 0 && key.rfind("rail_", 0) != 0 && key.rfind("bow_", 0) != 0)
                    continue;
                auto& on = p.y > deck + 2 ? raised : main;
                for (int x = static_cast<int>(std::lround(p.x)); x < p.x + w - 0.01; ++x)
                    for (int z = static_cast<int>(std::lround(p.z)); z < p.z + d - 0.01; ++z)
                        on.insert({x, side - 1 - z});
            }
            for (int y = 0; y < side; ++y)
                for (int x = 0; x < side; ++x) {
                    if (plan->deck(x, y)) CHECK(main.count({x, y}));
                    if (plan->sternDeck(x, y) || plan->foredeck(x, y))
                        CHECK(raised.count({x, y + plan->y - plan->inset}));
                }
        }
}

TEST(map_slab_every_type_fits) {
    for (int t = 0; t < dnd::kMapTypeCount; ++t)
        for (std::uint32_t seed = 1; seed <= 4; ++seed) {
            dnd::GenOptions o;
            o.type = static_cast<dnd::MapType>(t);
            o.seed = seed;
            o.width = o.height = 50;
            o.rooms = 20;
            const auto map = dnd::generateMap(o);
            const auto slab = dnd::buildMapSlab(map);
            CHECK(!slab.parts.empty());
            for (const auto& p : slab.parts) CHECK(dnd::base64Decode(p.code)->size() <= dnd::kSlabMaxBytes);
            const auto small = dnd::buildMapSlab(map, 4000);
            CHECK(small.parts.size() >= slab.parts.size());
            std::size_t pieces = 0;
            for (const auto& p : small.parts) {
                CHECK(dnd::base64Decode(p.code)->size() <= 4000);
                pieces += p.pieces.size();
            }
            CHECK(pieces > 100);
            const auto entry = dnd::mapSlabEntry(small, "Big", o.type);
            CHECK(entry.parts.size() == (small.parts.size() > 1 ? small.parts.size() : 0));
            CHECK((slab.parts[0].code) == (dnd::buildMapSlab(map).parts[0].code)); // the same map, the same slab
        }
}
