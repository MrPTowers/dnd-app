#include "test_framework.h"

#include "core/map_generator.h"
#include "core/sight.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <queue>
#include <set>

namespace {
// The cells reached from (sx, sy), walking through doors (shut or not) and openings, never through walls or props
// that block.
std::set<std::pair<int, int>> reached(const dnd::GeneratedMap& m, int sx, int sy) {
    std::vector<dnd::SightSegment> walls;
    for (const auto& w : m.walls) walls.push_back({w.x1, w.y1, w.x2, w.y2});
    std::set<std::pair<int, int>> seen{{sx, sy}};
    std::queue<std::pair<int, int>> q;
    q.push({sx, sy});
    while (!q.empty()) {
        const auto [x, y] = q.front();
        q.pop();
        for (const auto& [dx, dy] : {std::pair<int, int>{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
            const int nx = x + dx, ny = y + dy;
            if (m.tile(nx, ny) == dnd::kRock || seen.count({nx, ny})) continue;
            if (dnd::lineBlocked(walls, x + 0.5, y + 0.5, nx + 0.5, ny + 0.5)) continue;
            seen.insert({nx, ny});
            q.push({nx, ny});
        }
    }
    return seen;
}

std::pair<int, int> labelCell(const dnd::GenRoom& r) {
    return {static_cast<int>(std::floor(r.labelX)), static_cast<int>(std::floor(r.labelY))};
}
} // namespace

TEST(map_generator_dungeon) {
    for (const auto& size : dnd::kMapSizes)
        for (std::uint32_t seed : {1u, 7u, 12345u, 99999u}) {
            dnd::GenOptions o;
            o.seed = seed;
            o.width = size.width;
            o.height = size.height;
            o.rooms = size.rooms;
            const dnd::GeneratedMap m = dnd::generateMap(o);
            CHECK(m.width == size.width && m.height == size.height);
            CHECK(!m.rooms.empty() && static_cast<int>(m.rooms.size()) <= size.rooms);
            CHECK(static_cast<int>(m.rooms.size()) >= size.rooms / 2); // most of the rooms asked for fit
            CHECK(!m.walls.empty() && !m.doors.empty());
            // Every open cell not under a piece walled for sight can be reached from room 1 (the way in): no room is
            // sealed off.
            const auto [sx, sy] = labelCell(m.rooms[0]);
            const auto all = reached(m, sx, sy);
            std::size_t open = 0;
            for (int y = 0; y < m.height; ++y)
                for (int x = 0; x < m.width; ++x) {
                    const bool under = std::any_of(m.props.begin(), m.props.end(), [&](const dnd::GenProp& p) {
                        return p.sight && x + 0.5 > p.x && x + 0.5 < p.x + p.w && y + 0.5 > p.y && y + 0.5 < p.y + p.h;
                    });
                    open += m.tile(x, y) != dnd::kRock && !under;
                }
            CHECK(all.size() == open);
            // Each room's cells carry its number.
            for (std::size_t i = 0; i < m.rooms.size(); ++i)
                CHECK(m.regionAt(m.rooms[i].x + m.rooms[i].w / 2, m.rooms[i].y) == static_cast<int>(i) + 1);
            for (const auto& d : m.doors) CHECK(std::abs(d.x2 - d.x1) + std::abs(d.y2 - d.y1) == 1.0);
        }
}

TEST(map_generator_every_type) {
    for (int t = 0; t < dnd::kMapTypeCount; ++t)
        for (const auto& size : dnd::kMapSizes)
            for (std::uint32_t seed : {3u, 58u, 777u, 4242u, 31337u, 900001u}) {
                dnd::GenOptions o;
                o.type = static_cast<dnd::MapType>(t);
                o.seed = seed;
                o.width = size.width;
                o.height = size.height;
                o.rooms = size.rooms;
                const dnd::GeneratedMap m = dnd::generateMap(o);
                const std::string what =
                    std::string(dnd::mapTypeKey(o.type)) + " " + size.name + " " + std::to_string(seed);
                CHECK(!m.rooms.empty() && !m.walls.empty());
                if (m.rooms.empty()) continue;
                // Every room's number sits on an open cell reached from room 1.
                const auto [sx, sy] = labelCell(m.rooms[0]);
                CHECK(m.tile(sx, sy) != dnd::kRock);
                auto all = reached(m, sx, sy);
                for (const auto& r : m.rooms) // up the stairs
                    if (r.name == "Upstairs hallway") all.merge(reached(m, labelCell(r).first, labelCell(r).second));
                for (std::size_t i = 0; i < m.rooms.size(); ++i) {
                    const bool ok = all.count(labelCell(m.rooms[i])) > 0;
                    if (!ok) std::printf("  unreached room %zu in %s\n", i + 1, what.c_str());
                    CHECK(ok);
                }
                // The way in reaches the bottom edge (or the deck reaches its pier).
                bool edge = false;
                for (int x = 0; x < m.width; ++x) edge |= all.count({x, m.height - 1}) > 0;
                if (!edge) std::printf("  no way in for %s\n", what.c_str());
                CHECK(edge);
                // The same again from its saved form.
                const auto back = dnd::generatedMapFromJson(dnd::generatedMapJson(m));
                CHECK(back && dnd::generatedMapJson(*back) == dnd::generatedMapJson(m) &&
                      back->walls.size() == m.walls.size());
            }
}

TEST(map_generator_taverns) {
    std::set<std::string> variants, kinds;
    for (const int side : {10, 14, 20, 35, 50, 100})
        for (std::uint32_t seed = 1; seed <= 20; ++seed) {
            dnd::GenOptions o;
            o.type = dnd::MapType::Tavern;
            o.seed = seed;
            o.width = o.height = side;
            o.rooms = side < 20 ? 3 : side < 35 ? 6 : side < 50 ? 12 : 20;
            const auto m = dnd::generateMap(o);
            variants.insert(m.variant);
            const auto count = [&](const char* kind) {
                return std::count_if(m.props.begin(), m.props.end(), [&](const auto& p) { return p.kind == kind; });
            };
            // The common room is the biggest by far, with its bar.
            CHECK(m.rooms[0].name == "Common room" && count("bar") >= 1);
            kinds.insert(m.kind);
            for (std::size_t i = 1; i < m.rooms.size(); ++i) {
                const auto& r = m.rooms[i];
                CHECK(r.x >= 0 && r.y >= 0 && r.x + r.w <= m.width && r.y + r.h < m.height);
                CHECK(r.w * r.h * 5 <= m.rooms[0].w * m.rooms[0].h * 4);
                for (std::size_t k = 0; k < i; ++k) { // none overlap
                    const auto& q = m.rooms[k];
                    CHECK(r.x >= q.x + q.w || q.x >= r.x + r.w || r.y >= q.y + q.h || q.y >= r.y + r.h);
                }
            }
            CHECK(count("stairs") == (m.variant == "two-floor inn" ? 2 : 0));
        }
    CHECK((variants == std::set<std::string>{"inn", "taproom", "two-floor inn"}));
    CHECK((kinds == std::set<std::string>{"", "dive", "fine", "lively", "roadside"}));
}

TEST(map_generator_furniture_in_groups) {
    // Every table for guests has its chairs, and an inn's stairs are over each other (#530).
    for (std::uint32_t seed = 1; seed <= 20; ++seed) {
        dnd::GenOptions o;
        o.type = dnd::MapType::Tavern;
        o.seed = seed;
        o.width = o.height = 35;
        o.rooms = 12;
        const auto m = dnd::generateMap(o);
        const auto& hall = m.rooms[0];
        int tables = 0;
        std::vector<const dnd::GenProp*> stairs;
        for (const auto& t : m.props) {
            if (t.kind == "stairs") stairs.push_back(&t);
            const bool inHall = t.x >= hall.x && t.x < hall.x + hall.w && t.y >= hall.y && t.y < hall.y + hall.h;
            // Beds stand with their heads to a wall.
            if (t.kind == "bed" || t.kind == "doublebed") CHECK(t.rot == 0 || t.rot == 2);
            if (t.kind == "roundtable" && inHall) ++tables;
            if (t.kind != "table" || !inHall) continue;
            ++tables;
            const auto chairs = std::count_if(m.props.begin(), m.props.end(), [&](const auto& c) {
                return (c.kind == "chair" || c.kind == "stool" || c.kind == "bench") && c.x < t.x + t.w + 0.2 &&
                       c.x + c.w > t.x - 0.2 && c.y < t.y + t.h + 0.2 && c.y + c.h > t.y - 0.2;
            });
            CHECK(chairs >= (m.kind == "dive" ? 3 : m.kind == "roadside" ? 2 : 4));
        }
        CHECK(tables >= 2);
        if (stairs.size() == 2)
            CHECK(std::abs(stairs[1]->x - stairs[0]->x - hall.w - 2) < 0.01 && stairs[0]->y == stairs[1]->y);
    }
    // A temple's altar stands on its dais with a statue behind it, seen down the aisle, pews facing it.
    dnd::GenOptions o;
    o.type = dnd::MapType::Temple;
    for (o.seed = 1; o.seed <= 20; ++o.seed) {
        o.width = o.height = 35;
        const auto m = dnd::generateMap(o);
        const auto find = [&](const char* kind) {
            return std::find_if(m.props.begin(), m.props.end(), [&](const auto& p) { return p.kind == kind; });
        };
        const auto dais = find("dais");
        CHECK(dais != m.props.end());
        if (dais == m.props.end()) continue;
        const auto onIt = [&](const char* kind) {
            return std::any_of(m.props.begin(), m.props.end(), [&](const auto& p) {
                return p.kind == kind && p.x >= dais->x && p.x + p.w <= dais->x + dais->w && p.y >= dais->y &&
                       p.y + p.h <= dais->y + dais->h;
            });
        };
        CHECK(onIt("altar") && onIt("statue"));
        const double middle = dais->x + dais->w / 2;
        double lean = 0;
        int pews = 0;
        for (const auto& p : m.props)
            if (p.kind == "pew" && std::abs(p.x + p.w / 2 - middle) < 4) {
                ++pews;
                lean += p.x + p.w / 2 - middle; // as many on each side
                CHECK(p.rot == 2);
            }
        CHECK(pews >= 8 && std::abs(lean) < 0.01);
    }
}

TEST(map_generator_castle_great_hall) {
    dnd::GenOptions o;
    o.type = dnd::MapType::Castle;
    for (o.seed = 1; o.seed <= 20; ++o.seed) {
        const auto m = dnd::generateMap(o);
        const auto named = [&](const char* name) {
            return std::count_if(m.rooms.begin(), m.rooms.end(), [&](const auto& r) { return r.name == name; });
        };
        for (const char* name :
             {"Great hall", "Gatehouse", "Kitchen", "Lord's chamber", "Castle chapel", "Stables", "Smithy"})
            CHECK(named(name) == 1);
        const auto count = [&](const char* kind) {
            return std::count_if(m.props.begin(), m.props.end(), [&](const auto& p) { return p.kind == kind; });
        };
        CHECK(count("throne") == 1 && count("target") >= 3 && count("well") == 1 && count("doublebed") == 1);
        CHECK(count("stairs") == 2 && count("table") >= 4);
    }
}

TEST(map_generator_mine_track_is_joined_up) {
    static constexpr int kStep[4][2] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
    int mines = 0;
    for (std::uint32_t seed = 1; seed <= 20; ++seed) {
        dnd::GenOptions o;
        o.type = dnd::MapType::Sewer;
        o.seed = seed;
        const auto m = dnd::generateMap(o);
        if (m.variant != "mine") continue;
        ++mines;
        std::map<std::pair<int, int>, int> sides; // which sides of its square the track reaches
        for (const auto& p : m.props) {
            const std::pair<int, int> cell{static_cast<int>(p.x), static_cast<int>(p.y)};
            if (p.kind == "railbend") sides[cell] |= p.rot == 0 ? 3 : p.rot == 1 ? 6 : p.rot == 2 ? 12 : 9;
            if (p.kind != "rail") continue;
            CHECK(m.tile(cell.first, cell.second) != dnd::kRock);
            if (p.h > p.w) sides[cell] |= (p.y == cell.second ? 1 : 0) | (p.y + p.h == cell.second + 1 ? 4 : 0);
            if (p.w > p.h) sides[cell] |= (p.x == cell.first ? 8 : 0) | (p.x + p.w == cell.first + 1 ? 2 : 0);
        }
        CHECK(sides.size() > 20);
        // One line, from the way in at the bottom edge to its ends.
        const auto start =
            std::find_if(sides.begin(), sides.end(), [&](const auto& s) { return s.first.second == m.height - 1; });
        CHECK(start != sides.end());
        if (start == sides.end()) continue;
        std::set<std::pair<int, int>> seen{start->first};
        std::vector<std::pair<int, int>> todo{start->first};
        while (!todo.empty()) {
            const auto [x, y] = todo.back();
            todo.pop_back();
            for (int d = 0; d < 4; ++d) {
                const std::pair<int, int> next{x + kStep[d][0], y + kStep[d][1]};
                const auto it = sides.find(next);
                if (!(sides[{x, y}] >> d & 1) || it == sides.end() || !(it->second >> ((d + 2) % 4) & 1)) continue;
                if (seen.insert(next).second) todo.push_back(next);
            }
        }
        CHECK(seen.size() == sides.size());
    }
    CHECK(mines >= 5);
}

TEST(map_generator_ships_camps_and_woods) {
    const auto count = [](const dnd::GeneratedMap& m, const char* kind) {
        return std::count_if(m.props.begin(), m.props.end(), [&](const auto& p) { return p.kind == kind; });
    };
    int streams = 0;
    for (std::uint32_t seed = 1; seed <= 12; ++seed) {
        dnd::GenOptions o;
        o.type = dnd::MapType::Ship;
        o.seed = seed;
        const auto m = dnd::generateMap(o);
        if (m.variant == "ship") {
            CHECK(count(m, "helm") == 1 && count(m, "mast") == 2 && count(m, "cannon") >= 3 && count(m, "hatch") == 1);
            CHECK(count(m, "stairs") == 2); // up to the stern deck, on both sides
        } else {
            CHECK(count(m, "fire") == 1 && count(m, "stump") >= 3 && count(m, "wagon") >= 1);
        }
        o.type = dnd::MapType::Forest;
        const auto woods = dnd::generateMap(o);
        bool across = true; // a stream reaches both sides, with planks where a path crosses it
        for (const int x : {0, woods.width - 1}) {
            bool water = false;
            for (int y = 0; y < woods.height; ++y) water |= woods.tile(x, y) == dnd::kWater;
            across = across && water;
        }
        streams += across;
        for (const auto& p : woods.props)
            if (p.kind == "tree" || p.kind == "boulder")
                CHECK(woods.tile(static_cast<int>(p.x), static_cast<int>(p.y)) == dnd::kGround);
    }
    CHECK(streams >= 3);
}

TEST(map_generator_ship_sizes) {
    int quays = 0, seas = 0;
    for (const auto& [side, masts] : {std::pair<int, int>{20, 1}, {35, 2}, {50, 3}})
        for (std::uint32_t seed = 1; seed <= 20; ++seed) {
            dnd::GenOptions o;
            o.type = dnd::MapType::Ship;
            o.seed = seed;
            o.width = o.height = side;
            const auto m = dnd::generateMap(o);
            const auto plan = dnd::shipPlan(m);
            CHECK(plan.has_value() == (m.variant == "ship"));
            if (!plan) continue;
            (plan->quay ? quays : seas) += 1;
            CHECK(plan->masts == masts);
            CHECK(std::count_if(m.props.begin(), m.props.end(), [](const auto& p) { return p.kind == "mast"; }) ==
                  masts);
            CHECK((std::count(m.tiles.begin(), m.tiles.end(), static_cast<std::uint8_t>(dnd::kFloor)) > 0) ==
                  plan->quay);
            CHECK(plan->inset >= 0 && plan->inset + plan->beam < plan->y); // the raised decks clear of the ship
            for (const auto& p : m.props) CHECK(p.x >= 0 && p.y >= 0 && p.x + p.w <= m.width && p.y + p.h <= m.height);
            // The same ship once it's saved, and none on a map from before it had a plan.
            const auto back = dnd::generatedMapFromJson(dnd::generatedMapJson(m));
            CHECK(back && dnd::shipPlan(*back) && dnd::shipPlan(*back)->length == plan->length);
            auto old = m;
            old.kind.clear();
            CHECK(!dnd::shipPlan(old));
        }
    CHECK(quays > seas && seas > 0);
}

TEST(map_generator_same_seed_same_map) {
    dnd::GenOptions o;
    o.seed = 4242;
    const auto a = dnd::generateMap(o), b = dnd::generateMap(o);
    CHECK(dnd::generatedMapJson(a) == dnd::generatedMapJson(b));
    o.seed = 4243;
    CHECK(dnd::generatedMapJson(dnd::generateMap(o)) != dnd::generatedMapJson(a));
    // Sizes are clamped.
    o.width = 2;
    o.height = 500;
    o.rooms = 0;
    const auto c = dnd::generateMap(o);
    CHECK(c.width == dnd::kMapMinSide && c.height == dnd::kMapMaxSide && !c.rooms.empty());
}

TEST(map_generator_json_round_trip) {
    dnd::GenOptions o;
    o.seed = 31;
    dnd::GeneratedMap m = dnd::generateMap(o);
    m.rooms[0].name = "Gatehouse";
    m.rooms[0].key = "Two goblins play dice.";
    const std::string text = dnd::generatedMapJson(m);
    const auto back = dnd::generatedMapFromJson(text);
    CHECK(back.has_value());
    CHECK(dnd::generatedMapJson(*back) == text);
    CHECK(back->walls.size() == m.walls.size() && back->rooms[0].key == "Two goblins play dice.");
    CHECK(!dnd::generatedMapFromJson("{}") && !dnd::generatedMapFromJson("{\"cells\":[\"##\",\"#\"]}"));
    // Kept in the battle map file.
    dnd::BattleMap map;
    map.image = "x.png";
    map.generated = text;
    const auto saved = dnd::battleMapFromJson(dnd::battleMapToJson(map));
    CHECK(saved && dnd::generatedMapFromJson(saved->generated) &&
          saved->generated.find("Gatehouse") != std::string::npos);
}

TEST(map_generator_picture) {
    dnd::GenOptions o;
    o.width = o.height = 12;
    o.rooms = 2;
    const auto m = dnd::generateMap(o);
    const auto px = dnd::renderGeneratedMap(m, 20);
    CHECK(px.size() == static_cast<std::size_t>(12 * 20 * 12 * 20 * 4));
    const std::string png = dnd::encodePng(px, 240, 240);
    CHECK(png.size() > 100 && png.compare(1, 3, "PNG") == 0);
    CHECK(dnd::encodePng(px, 0, 0).empty());
}

TEST(map_generator_editing) {
    dnd::GenOptions o;
    o.seed = 58;
    o.width = o.height = 35;
    dnd::GeneratedMap m = dnd::generateMap(o);
    const std::size_t rooms = m.rooms.size();
    // Add a room on rock; not over another.
    int x = -1, y = -1;
    for (int yy = 1; yy + 4 < m.height && x < 0; ++yy)
        for (int xx = 1; xx + 4 < m.width && x < 0; ++xx) {
            bool rock = true;
            for (int dy = 0; dy < 4; ++dy)
                for (int dx = 0; dx < 4; ++dx) rock &= m.tile(xx + dx, yy + dy) == dnd::kRock;
            if (rock) x = xx, y = yy;
        }
    CHECK(x >= 0);
    const int added = dnd::addGeneratedRoom(m, x, y, 4, 4);
    CHECK(added == static_cast<int>(rooms) + 1 && m.rooms.size() == rooms + 1);
    CHECK(dnd::generatedRoomAt(m, x + 1, y + 1) == added && dnd::addGeneratedRoom(m, x, y, 4, 4) == 0);
    // Walls all round it.
    std::size_t around = 0;
    for (const auto& w : m.walls)
        if ((w.x1 == x || w.x1 == x + 4 || w.y1 == y || w.y1 == y + 4) && w.x1 >= x && w.x2 <= x + 4 && w.y1 >= y &&
            w.y2 <= y + 4)
            ++around;
    CHECK(around == 4);
    // Move it a square right (when there's rock), then delete it.
    if (m.tile(x + 4, y) == dnd::kRock && m.tile(x + 4, y + 3) == dnd::kRock && m.tile(x + 5, y + 1) == dnd::kRock) {
        CHECK(dnd::moveGeneratedRoom(m, added, 1, 0));
        CHECK(m.tile(x, y) == dnd::kRock && dnd::generatedRoomAt(m, x + 4, y) == added && m.rooms.back().x == x + 1);
    }
    CHECK(!dnd::moveGeneratedRoom(m, added, -1000, 0));
    // Delete room 2: room 3 becomes 2, and the doors on room 2's sides go.
    const auto third = m.rooms[2];
    CHECK(dnd::deleteGeneratedRoom(m, 2));
    CHECK(m.rooms.size() == rooms && m.rooms[1].x == third.x && dnd::generatedRoomAt(m, third.x, third.y) == 2);
    CHECK(!dnd::deleteGeneratedRoom(m, 999));
    // A reroll changes what's in a room, not the room.
    const auto before = m.rooms[0];
    CHECK(dnd::rerollGeneratedRoom(m, 1, 99) && m.rooms[0].x == before.x && m.rooms[0].w == before.w);
    // Wall edits: taking a generated wall away opens it; a hand-drawn wall stays; doors follow the list.
    const dnd::MapWall gone = m.walls[0];
    std::vector<dnd::MapWall> walls(m.walls.begin() + 1, m.walls.end());
    walls.push_back({0.5, 0.5, 2.5, 0.5});
    std::vector<dnd::MapDoor> doors = m.doors;
    doors.pop_back();
    const std::size_t doorCount = doors.size();
    dnd::applyWallEdits(m, walls, doors);
    CHECK(m.doors.size() == doorCount && m.extraWalls.size() == 1);
    CHECK(std::none_of(m.walls.begin(), m.walls.end(), [&](const dnd::MapWall& w) {
        return w.x1 == gone.x1 && w.y1 == gone.y1 && w.x2 == gone.x2 && w.y2 == gone.y2;
    }));
    const auto back = dnd::generatedMapFromJson(dnd::generatedMapJson(m));
    CHECK(back && back->extraWalls.size() == 1 && back->walls.size() == m.walls.size());
}
