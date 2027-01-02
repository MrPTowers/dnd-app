#include "core/world_map_file.h"
#include "core/world_paint_live.h"
#include "test_framework.h"

#include <algorithm>
#include <chrono>
#include <thread>

using dnd::Ground;
using dnd::Terrain;

namespace {
dnd::WorldPaint island() {
    auto m = dnd::newWorldPaint(800, 560, 9);
    dnd::paintLand(m, 380, 280, 200);
    dnd::PaintBrush b;
    b.radius = 90;
    dnd::paintGround(m, 300, 260, Ground::Forest, b);
    dnd::paintGround(m, 720, 80, Ground::KelpForest, b);
    return m;
}
} // namespace

TEST(world_map_file_keeps_every_coast) {
    for (const auto coast :
         {dnd::CoastStyle::Glow, dnd::CoastStyle::Ripples, dnd::CoastStyle::Plain, dnd::CoastStyle::Lines}) {
        dnd::WorldMapFile f;
        f.paint = island();
        f.paint.coast = coast;
        const auto r = dnd::parseWorldMap(dnd::serializeWorldMap(f));
        CHECK(r && r->paint.coast == coast);
    }
}

// A map with something this version doesn't know is never saved over (#561).
TEST(world_map_file_from_a_newer_version) {
    dnd::WorldMapFile f;
    f.paint = island();
    dnd::MapStamp s;
    s.id = "citytemple";
    f.stamps = {s};
    f.paint.paths = {dnd::newPath(dnd::PathKind::River)};
    f.paint.paths[0].points = {{10, 10}, {90, 90}};
    const std::string bytes = dnd::serializeWorldMap(f);
    const auto with = [&](const std::string& from, const std::string& to) {
        std::string changed = bytes;
        const auto at = changed.find(from);
        CHECK(at != std::string::npos);
        return dnd::parseWorldMap(changed.replace(at, from.size(), to));
    };
    const std::string first = "DND-WORLDMAP " + std::to_string(dnd::kWorldMapVersion) + "\n";
    CHECK(bytes.rfind(first, 0) == 0);
    const auto same = dnd::parseWorldMap(bytes), old = with(first, "DND-WORLDMAP 1\n");
    CHECK(same && !same->newer && old && !old->newer && old->stamps.size() == 1);
    const auto later = with(first, "DND-WORLDMAP 12\n");
    CHECK(later && later->newer && later->paint.land == f.paint.land);
    const auto stamp = with("citytemple", "cityairship"), ground = with("\"forest\"", "\"candyforest\""),
               path = with("\"river\"", "\"zipline\"");
    CHECK(stamp && stamp->newer && ground && ground->newer && path && path->newer);
    s.id = std::string(dnd::kOwnStamp) + "ship.png"; // the user's own picture
    f.stamps = {s};
    const auto own = dnd::parseWorldMap(dnd::serializeWorldMap(f));
    CHECK(own && !own->newer);
    // All that this version can place is its own: a map with any of it can be changed.
    f.stamps.clear();
    const auto add = [&](const std::string& id) {
        s.id = id;
        f.stamps.push_back(s);
    };
    for (const auto* groups : {&dnd::stampGroups(), &dnd::buildingGroups()})
        for (const auto& group : *groups)
            for (const auto* kind : group.all) add(kind->id);
    for (const auto* kind : dnd::lightKinds()) add(kind->id);
    add(dnd::kNumberList);
    CHECK(f.stamps.size() > 100);
    for (const auto& one : f.stamps) {
        dnd::WorldMapFile g;
        g.paint = dnd::newWorldPaint(64, 64, 1);
        g.stamps = {one};
        const auto r = dnd::parseWorldMap(dnd::serializeWorldMap(g));
        CHECK(r && !r->newer);
    }
    f.stamps.clear();
    f.paint.paths.clear();
    for (int k = 0; k < dnd::kPathKinds; ++k) f.paint.paths.push_back(dnd::newPath(static_cast<dnd::PathKind>(k)));
    for (int g = 0; g < dnd::kGroundCount; ++g)
        f.paint.covers[static_cast<std::size_t>(g)].assign(f.paint.land.size(), 9);
    f.paint.sheer.assign(f.paint.land.size(), 9);
    const auto all = dnd::parseWorldMap(dnd::serializeWorldMap(f));
    CHECK(all && !all->newer && all->paint.paths.size() == static_cast<std::size_t>(dnd::kPathKinds));
    int version = 0;
    CHECK(dnd::worldMapHeadAt("DND-WORLDMAP 12\n{}", &version) == 16 && version == 12);
    for (const char* bad : {"", "DND-WORLDMAP", "DND-WORLDMAP \n{}", "DND-WORLDMAP 0\n{}", "DND-WORLDMAP x\n{}", "PNG"})
        CHECK(dnd::worldMapHeadAt(bad) == 0);
}

TEST(world_map_file_round_trip) {
    dnd::WorldMapFile f;
    f.name = "Sagar \"North\"";
    f.paint = island();
    f.paint.look = dnd::PaintLook::Ink;
    f.paint.coast = dnd::CoastStyle::Ripples;
    f.paint.rough = 0.25;
    f.paint.blend = 0.5;
    f.scale = {0.125, "km"};
    f.guide = {"sketch.jpg", -10, 20.5, 600, 0.7, false};
    f.image = "World/Maps/Sagar.png";
    f.note = "World/Maps/Sagar.md";
    f.filled = dnd::travelTerrainGrid(f.paint, 80);
    f.preview = {2, 1, {1, 2, 3, 4, 5, 6}};
    const std::string bytes = dnd::serializeWorldMap(f);
    const auto r = dnd::parseWorldMap(bytes);
    CHECK(r.has_value());
    if (!r) return;
    CHECK(r->name == f.name && r->image == f.image && r->note == f.note && r->paint.seed == 9);
    CHECK(r->paint.width == 800 && r->paint.height == 560 && r->paint.look == dnd::PaintLook::Ink);
    CHECK(r->paint.coast == dnd::CoastStyle::Ripples && r->paint.rough == 0.25 && r->paint.blend == 0.5);
    CHECK(r->scale.unitsPerPixel == 0.125 && r->scale.unit == "km");
    CHECK(r->guide.image == "sketch.jpg" && r->guide.x == -10 && r->guide.y == 20.5 && r->guide.w == 600);
    CHECK(r->guide.opacity == 0.7 && !r->guide.visible);
    CHECK(r->filled.cell == 80 && r->filled.rows == f.filled.rows && r->preview.rgb == f.preview.rgb);
    CHECK(r->paint.land == f.paint.land);
    const dnd::PaintRect all{0, 0, 800, 560};
    CHECK(dnd::drawWorldPaint(r->paint, all) == dnd::drawWorldPaint(f.paint, all));
    const auto head = dnd::parseWorldMap(bytes, true);
    CHECK(head && head->name == f.name && head->paint.width == 800 && head->paint.land.empty());
    CHECK(head && head->preview.width == 2 && head->preview.rgb == f.preview.rgb);
    // Damaged files are refused, wherever they are cut.
    for (const std::size_t n : {std::size_t{0}, std::size_t{8}, std::size_t{60}, bytes.size() / 2, bytes.size() - 1})
        CHECK(!dnd::parseWorldMap(bytes.substr(0, n)));
    CHECK(!dnd::parseWorldMap("DND-WORLDMAP 1\n{\"width\":\"x\"}\n"));
}

TEST(world_map_sizes) {
    for (const auto size : {dnd::MapSize::Small, dnd::MapSize::Medium, dnd::MapSize::Large})
        for (const auto shape : {dnd::MapShape::Wide, dnd::MapShape::Square, dnd::MapShape::Tall}) {
            const auto [w, h] = dnd::worldMapPixels(size, shape);
            CHECK(w % 16 == 0 && h % 16 == 0 && w <= 8192 && h <= 8192);
            if (shape == dnd::MapShape::Wide) CHECK(w * 2 == h * 3);
            if (shape == dnd::MapShape::Tall) CHECK(w * 3 == h * 2);
            if (shape == dnd::MapShape::Square) CHECK(w == h);
        }
}

TEST(world_map_travel_terrain) {
    const auto m = island();
    const auto grid = dnd::travelTerrainGrid(m, 40);
    CHECK(grid.at(300, 260) == Terrain::Forest && grid.at(500, 300) == Terrain::Open);
    CHECK(grid.at(20, 20) == Terrain::Sea && grid.at(720, 80) == Terrain::Sea && grid.at(790, 550) == Terrain::Sea);
    // Published again: what stood from the last time changes, what was painted by hand stays.
    CHECK(dnd::mergeTravelTerrain({}, {}, grid).rows == grid.rows);
    auto now = grid;
    now.paint(500, 300, 0, Terrain::Road);
    auto changed = m;
    dnd::PaintBrush b;
    b.radius = 90;
    b.softness = 0;
    dnd::paintGround(changed, 460, 300, Ground::Swamp, b);
    const auto merged = dnd::mergeTravelTerrain(now, grid, dnd::travelTerrainGrid(changed, 40));
    CHECK(merged.at(500, 300) == Terrain::Road && merged.at(460, 300) == Terrain::Swamp);
    CHECK(merged.at(300, 260) == Terrain::Forest);
}

TEST(world_paint_ground_at) {
    const auto m = island();
    CHECK(dnd::groundAt(m, 300, 260) == Ground::Forest && dnd::groundAt(m, 500, 300) == Ground::Grass);
    CHECK(dnd::groundAt(m, 720, 80) == Ground::KelpForest && dnd::groundAt(m, -5, 9999) == Ground::OpenSea);
    CHECK(dnd::groundSample(Ground::Hills, dnd::PaintLook::Painted, 60, 40).size() == 60 * 40 * 4);
    for (const auto look : {dnd::PaintLook::Painted, dnd::PaintLook::Ink}) // and as seen from above
        CHECK(dnd::groundSample(Ground::Ashen, look, 120, 90, true) != dnd::groundSample(Ground::Ashen, look, 120, 90));
}

TEST(world_map_scale_in_note) {
    dnd::MapPlaces p;
    p.map = "Maps/Sagar.png";
    CHECK(dnd::serializeMapBlock(p).find("scale") == std::string::npos);
    p.scale = {0.1234567, "km"};
    const auto r = dnd::findMapBlock(dnd::mapNoteText(p));
    CHECK(r && r->scale.unit == "km" && std::abs(r->scale.unitsPerPixel - 0.1234567) < 1e-9);
}

TEST(world_paint_live_draws_what_changed) {
    auto m = island();
    dnd::LivePaint live(m);
    std::vector<std::uint8_t> shown(static_cast<std::size_t>(m.width) * static_cast<std::size_t>(m.height) * 4);
    const auto settle = [&] {
        int tiles = 0;
        const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(30);
        for (bool last = false; !last && std::chrono::steady_clock::now() < until;) {
            last = live.waiting() == 0;
            for (const auto& t : live.take()) {
                ++tiles;
                for (int y = 0; y < t.rect.h; ++y)
                    std::copy_n(t.level[0].begin() + static_cast<std::ptrdiff_t>(y) * t.rect.w * 4, t.rect.w * 4,
                                shown.begin() + (static_cast<std::ptrdiff_t>(t.rect.y + y) * m.width + t.rect.x) * 4);
                for (std::size_t l = 0; l < t.level.size(); ++l)
                    CHECK(t.level[l].size() ==
                          static_cast<std::size_t>(t.rect.w >> l) * static_cast<std::size_t>(t.rect.h >> l) * 4);
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        return tiles;
    };
    const dnd::PaintRect all{0, 0, m.width, m.height};
    CHECK(settle() == 12 && shown == dnd::drawWorldPaint(m, all));
    dnd::PaintBrush b;
    b.radius = 20;
    live.changed(m, dnd::paintGround(m, 380, 380, Ground::Ashen, b)); // a new layer, in a few tiles only
    live.changed(m, dnd::paintLand(m, 380, 480, 30));
    CHECK(settle() < 12 && shown == dnd::drawWorldPaint(m, all));
    m.look = dnd::PaintLook::Ink;
    live.restyle(m);
    CHECK(settle() >= 12 && shown == dnd::drawWorldPaint(m, all));
}

TEST(world_map_file_opens_volcanic_as_ashen) {
    dnd::WorldMapFile map;
    map.paint = dnd::newWorldPaint(400, 300, 1);
    dnd::paintLand(map.paint, 200, 150, 140);
    dnd::PaintBrush b;
    b.radius = 80;
    dnd::paintGround(map.paint, 200, 150, Ground::Ashen, b);
    std::string bytes = dnd::serializeWorldMap(map);
    const auto at = bytes.find("\"ashen\"");
    CHECK(at != std::string::npos);
    bytes.replace(at, 7, "\"volcanic\"");
    const auto back = dnd::parseWorldMap(bytes);
    CHECK(back && back->paint.covers == map.paint.covers && dnd::groundAt(back->paint, 200, 150) == Ground::Ashen);
}

TEST(world_map_file_keeps_a_city) {
    dnd::WorldMapFile map;
    map.paint = dnd::newWorldPaint(400, 300, 1);
    map.scale = {0.5, "ft"};
    map.paint.townUnit = dnd::townUnit(map.scale);
    map.paint.above = true;
    CHECK(std::abs(map.paint.townUnit - 3) < 1e-6);
    CHECK(std::abs(dnd::townUnit({0.3048 * 0.5, "m"}) - 3) < 0.001);
    CHECK(dnd::townUnit({}) == 0);
    dnd::MapPath square = dnd::newPath(dnd::PathKind::CobbleSquare);
    square.points = {{10, 10}, {60, 10}, {60, 60}};
    map.paint.paths = {square};
    const auto back = dnd::parseWorldMap(dnd::serializeWorldMap(map));
    CHECK(back && back->paint.above && back->paint.townUnit == map.paint.townUnit);
    CHECK(back && back->paint.paths == map.paint.paths);
    map.paint.townUnit = 0; // a world map
    const auto world = dnd::parseWorldMap(dnd::serializeWorldMap(map));
    CHECK(world && world->paint.townUnit == 0 && !world->paint.above);
}
