#include "test_framework.h"

#include "core/map_generator.h"
#include "core/sight.h"

#include <queue>
#include <set>

namespace {
// Every floor cell reached from the first room's middle, walking through doors (shut or not) and openings.
std::size_t reachable(const dnd::GeneratedMap& m) {
    std::vector<dnd::SightSegment> walls;
    for (const auto& w : m.walls) walls.push_back({w.x1, w.y1, w.x2, w.y2});
    const auto& r = m.rooms[0];
    std::set<std::pair<int, int>> seen{{r.x, r.y}};
    std::queue<std::pair<int, int>> q;
    q.push({r.x, r.y});
    while (!q.empty()) {
        const auto [x, y] = q.front();
        q.pop();
        for (const auto& [dx, dy] : {std::pair<int, int>{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
            const int nx = x + dx, ny = y + dy;
            if (m.tile(nx, ny) != dnd::kFloor || seen.count({nx, ny})) continue;
            if (dnd::lineBlocked(walls, x + 0.5, y + 0.5, nx + 0.5, ny + 0.5)) continue;
            seen.insert({nx, ny});
            q.push({nx, ny});
        }
    }
    return seen.size();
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
            // Every floor cell can be reached from room 1 (the way in), so no room is sealed off.
            std::size_t floor = 0;
            for (const auto t : m.tiles) floor += t == dnd::kFloor;
            CHECK(reachable(m) == floor);
            // Room 1 is the way in, at the bottom; each room's cells carry its number.
            for (std::size_t i = 0; i < m.rooms.size(); ++i)
                CHECK(m.regionAt(m.rooms[i].x, m.rooms[i].y) == static_cast<int>(i) + 1);
            // Doors sit on a room's side, between floor cells.
            for (const auto& d : m.doors) CHECK(std::abs(d.x2 - d.x1) + std::abs(d.y2 - d.y1) == 1.0);
        }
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
