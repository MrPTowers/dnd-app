#include "core/map_layers.h"
#include "core/world_map_file.h"
#include "test_framework.h"

using dnd::MapLayer;

TEST(map_layers_free) { // #546
    dnd::LayerView v;
    dnd::MapStamp s;
    s.layer = 12;
    CHECK(v.free(s) && v.free(MapLayer::Land) && !v.hidden.any());
    v.locked.flip(12);
    CHECK(!v.free(s) && v.shows(s));
    s.layer = 13;
    CHECK(v.free(s));
    v.hidden.flip(MapLayer::Stamps);
    CHECK(!v.free(s) && !v.shows(s) && v.free(MapLayer::Labels) && !v.hidesPaint());
    v.hidden.flip(MapLayer::Stamps);
    CHECK(v.shows(s));
    v.hidden.flip(MapLayer::Terrain);
    CHECK(v.hidesPaint() && !v.free(MapLayer::Terrain));
}

TEST(map_layers_shown_paint) {
    auto m = dnd::newWorldPaint(320, 240, 3);
    dnd::paintLand(m, 160, 120, 80);
    dnd::paintGround(m, 160, 120, dnd::Ground::Forest, {});
    m.paths.push_back(dnd::newPath(dnd::PathKind::River));
    dnd::LayerView v;
    CHECK(dnd::shownPaint(m, v).covers == m.covers && dnd::shownPaint(m, v).paths.size() == 1);
    v.hidden.flip(MapLayer::Terrain);
    v.hidden.flip(MapLayer::Paths);
    const auto some = dnd::shownPaint(m, v);
    CHECK(some.land == m.land && some.paths.empty());
    CHECK(some.covers[static_cast<std::size_t>(dnd::Ground::Forest)].empty());
    v.hidden.flip(MapLayer::Land);
    CHECK(dnd::groundAt(dnd::shownPaint(m, v), 160, 120) == dnd::Ground::OpenSea);
}

TEST(map_layers_in_file) {
    dnd::WorldMapFile f;
    f.paint = dnd::newWorldPaint(320, 240, 3);
    const std::string plain = dnd::serializeWorldMap(f);
    CHECK(plain.find("\"view\"") == std::string::npos);
    f.view.hidden.flip(MapLayer::Labels);
    f.view.locked.flip(MapLayer::Land);
    f.view.locked.flip(10);
    const auto r = dnd::parseWorldMap(dnd::serializeWorldMap(f));
    CHECK(r && r->view.hidden == f.view.hidden && r->view.locked == f.view.locked);
    CHECK(dnd::parseWorldMap(plain) && !dnd::parseWorldMap(plain)->view.locked.any());
}

TEST(map_layers_numbers) {
    std::vector<dnd::MapStamp> all(3);
    all[0].layer = 4;
    const auto n = dnd::stampNumbers(all);
    CHECK(n[4] == 1 && n[10] == 2 && n[0] == 0 && n[20] == 0);
}
