#include "core/map_stamps.h"
#include "core/stamp_city.h"
#include "core/stamp_pictures.h"
#include "core/world_map_file.h"
#include "test_framework.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <string>
#include <vector>

using namespace dnd;

namespace {

MapStamp stamp(const std::string& id, double x, double y, double size = 1) {
    MapStamp s;
    s.id = id;
    s.x = x;
    s.y = y;
    s.size = size;
    if (const auto* kind = findStamp(id)) s.color = kind->color;
    return s;
}
bool close(double a, double b) { return std::fabs(a - b) < 1e-6; }

} // namespace

TEST(every_stamp_is_in_one_group) {
    std::multiset<std::string> ids;
    for (const auto& g : stampGroups())
        for (const auto* s : g.all) ids.insert(s->id);
    std::size_t known = 0;
    for (const auto* list :
         {&stamps::places(), &stamps::seaThings(), &stamps::nature(), &stamps::decoration(), &stamps::pieces()})
        for (const auto& s : *list) {
            ++known;
            CHECK(ids.count(s.id) == 1);
            CHECK(findStamp(s.id) == &s);
        }
    CHECK(ids.size() == known);
    CHECK(findStamp("nothing") == nullptr);
    ids.clear();
    for (const auto& g : buildingGroups())
        for (const auto* s : g.all) ids.insert(s->id);
    CHECK(ids.size() == stamps::city().size());
    for (const auto& s : stamps::city()) CHECK(ids.count(s.id) == 1 && stamp(s.id, 0, 0).building());
    CHECK(!stamp("city", 0, 0).building()); // the one for world maps
}

TEST(buildings_turn_on_the_ground_where_they_stand) {
    for (const bool above : {false, true}) {
        MapStamp s = stamp("citymanor", 100, 50, 2);
        measureBuilding(s, above);
        const MapStamp was = s;
        const auto [u, v] = toDrawing(s, 100, 50);
        const auto [x, y] = toMap(s, u, v);
        CHECK(close(x, 100) && close(y, 50));
        CHECK(solidBox(s).x0 > stampBox(s).x0 && solidBox(s).x1 > solidBox(s).x0);
        turnStamp(s, 1, 100, 50, !above);
        CHECK(close(s.x, 100) && close(s.y, 50) && s.wide != was.wide); // another picture, on the same place
        turnStamp(s, -1, 100, 50, !above);
        CHECK(std::fabs(s.wide - was.wide) < 1e-6);
        MapStamp far = stamp("citywell", 200, 50);
        turnStamp(far, 3.14159265358979, 100, 50, !above); // half around is straight across in both views
        CHECK(close(far.x, 0) && close(far.y, 50));
        const auto a = stampKey(was, PaintLook::Painted, above, {}, 2), b = stampKey(s, PaintLook::Ink, above, {}, 2);
        CHECK(a.above == above && a.text() != b.text());
    }
    CHECK(turnStep(0) == 0 && turnStep(-3.14159265358979 / 2) == 90 && turnStep(6.28) == 0);
}

TEST(stamps_stand_in_order) {
    std::vector<MapStamp> all = {stamp("firtree", 50, 300), stamp("firtree", 50, 100), stamp("firtree", 50, 200),
                                 stamp("banner", 50, 10), stamp("cliff", 50, 900)};
    all[3].layer = 12;
    all[4].layer = 8;
    CHECK((stampOrder(all) == std::vector<std::size_t>{4, 1, 2, 0, 3}));
    // A town in the middle of an open crater is in front of it, whichever came first; a tree behind it stays behind.
    const std::vector<MapStamp> crater = {stamp("domedtown", 200, 200), stamp("opencrater", 200, 200),
                                          stamp("firtree", 200, 60)};
    CHECK((stampOrder(crater) == std::vector<std::size_t>{2, 1, 0}));
    // Fog lies over what is in front of it, but not over a higher layer.
    std::vector<MapStamp> fog = {stamp("fogbank", 200, 100), stamp("searocks", 200, 300), stamp("ghostship", 200, 50)};
    CHECK((stampOrder(fog) == std::vector<std::size_t>{2, 1, 0}));
    fog[2].layer = 12;
    CHECK((stampOrder(fog) == std::vector<std::size_t>{1, 0, 2}));
}

TEST(a_stamp_goes_past_what_it_touches) {
    std::vector<MapStamp> all = {stamp("firtree", 50, 50), stamp("banner", 60, 60), stamp("cliff", 40, 40),
                                 stamp("cliff", 900, 900)};
    all[1].layer = 13, all[2].layer = 7, all[3].layer = 19;
    CHECK(layerPast(all, {0}, true) == 14 && layerPast(all, {0}, false) == 6);
    CHECK(layerPast(all, {3}, true) == 19 && layerPast(all, {1}, true) == 13);
}

TEST(a_place_on_the_map_goes_into_the_drawing_and_back) {
    MapStamp s = stamp("ship", 400, 300, 2.5);
    s.wide = 80, s.tall = 120;
    for (const bool flip : {false, true})
        for (const double turn : {0.0, 0.7, -2.0}) {
            s.flip = flip;
            s.turn = turn;
            const auto [x, y] = toMap(s, 10, 30);
            const auto [u, v] = toDrawing(s, x, y);
            CHECK(close(u, 10) && close(v, 30));
            const auto [mx, my] = toMap(s, 40, 60);
            CHECK(close(mx, 400) && close(my, 300));
        }
    s.turn = 0;
    const StampBox b = stampBox(s);
    CHECK(close(b.x0, 300) && close(b.x1, 500) && close(b.y0, 150) && close(b.y1, 450));
}

TEST(stamps_change_as_a_group) {
    MapStamp s = stamp("ship", 100, 0);
    growStamp(s, 2, 50, 0);
    CHECK(close(s.x, 150) && close(s.size, 2));
    turnStamp(s, 3.14159265358979 / 2, 50, 0);
    CHECK(close(s.x, 50) && close(s.y, 100));
    MapStamp f = stamp("ship", 100, 0);
    f.turn = 0.3;
    const auto before = toMap(f, 10, 20);
    flipStamp(f, 60);
    const auto after = toMap(f, 10, 20);
    CHECK(close(before.first - 60, 60 - after.first) && close(before.second, after.second)); // a mirror picture
}

TEST(scattered_stamps_keep_their_distance_and_their_ground) {
    auto map = newWorldPaint(1200, 800, 3);
    paintLand(map, 350, 400, 250);
    std::vector<std::vector<MapStamp>> mix(2);
    for (int v = 0; v < 3; ++v)
        for (std::size_t k = 0; k < 2; ++k) {
            mix[k].push_back(stamp(k ? "firtree" : "roundtree", 0, 0, 0.6));
            mix[k].back().variant = v;
        }
    ScatterBrush brush;
    brush.radius = 300;
    std::uint32_t seed = 1;
    std::vector<MapStamp> all;
    for (int i = 0; i < 40; ++i) {
        const auto more = scatterStamps(map, all, mix, brush, 450, 400, seed);
        all.insert(all.end(), more.begin(), more.end());
    }
    CHECK(all.size() > 40);
    std::set<std::string> kinds;
    std::set<int> variants;
    double nearest = 1e9;
    for (std::size_t i = 0; i < all.size(); ++i) {
        kinds.insert(all[i].id);
        variants.insert(all[i].variant);
        CHECK(!groundInfo(groundAt(map, all[i].x, all[i].foot())).sea);
        CHECK(std::hypot(all[i].x - 450, all[i].foot() - 400) <= 300.001);
        for (std::size_t j = 0; j < i; ++j)
            nearest = std::min(nearest, std::hypot(all[i].x - all[j].x, all[i].foot() - all[j].foot()));
    }
    CHECK(kinds.size() == 2);
    CHECK(variants.size() == 3);
    CHECK(nearest > 15);
    // Ships, on the other hand, stay on the sea.
    for (const auto& s : scatterStamps(map, {}, {{stamp("ship", 0, 0, 0.4)}}, brush, 600, 400, seed))
        CHECK(groundInfo(groundAt(map, s.x, s.foot())).sea);
}

TEST(mountains_and_trees_count_for_travel) {
    auto map = newWorldPaint(1200, 800, 3);
    paintLand(map, 400, 400, 300);
    WorldMapFile file;
    file.paint = map;
    file.stamps = {stamp("rangepeak", 300, 400), stamp("treetops", 500, 400), stamp("piecehouse", 400, 250),
                   stamp("rangepeak", 1000, 100)};
    const TerrainGrid grid = travelTerrainGrid(file, 16);
    CHECK(grid.at(300, 420) == Terrain::Mountains);
    CHECK(grid.at(500, 420) == Terrain::Forest);
    CHECK(grid.at(400, 270) == Terrain::Open);
    CHECK(grid.at(1000, 120) == Terrain::Sea);
}

TEST(undo_goes_through_painting_and_stamps_in_turn) {
    auto map = newWorldPaint(640, 480, 3);
    std::vector<MapStamp> all;
    std::vector<MapLabel> labels;
    MapUndo undo;
    const auto place = [&](double x) {
        const auto before = all;
        all.push_back(stamp("firtree", x, 100));
        undo.stamps(before);
    };
    place(10);
    undo.begin(map);
    paintLand(map, 200, 200, 80);
    CHECK(undo.end(map));
    place(20);
    CHECK(all.size() == 2);
    CHECK(undo.undo(map, all, labels).empty() && all.size() == 1);
    CHECK(!undo.undo(map, all, labels).empty() && all.size() == 1);
    CHECK(groundInfo(groundAt(map, 200, 200)).sea);
    undo.undo(map, all, labels);
    CHECK(all.empty() && !undo.canUndo());
    undo.redo(map, all, labels);
    undo.redo(map, all, labels);
    CHECK(all.size() == 1 && !groundInfo(groundAt(map, 200, 200)).sea);
    place(30); // nothing left to redo
    CHECK(!undo.canRedo() && all.size() == 2);
}

TEST(stamps_and_border_are_in_the_file) {
    WorldMapFile f;
    f.paint = newWorldPaint(640, 480, 3);
    MapStamp a = stamp("ship", 100.25, 50.5, 1.5);
    a.variant = 1, a.turn = 0.5, a.flip = true, a.color = 0x123456, a.layer = 14, a.wide = 88.5, a.tall = 91;
    MapStamp b = stamp("own:My \"tower\".png", 20, 30);
    b.ownColors = true;
    f.stamps = {a, b};
    f.border = {2, 0xabcdef};
    const auto r = parseWorldMap(serializeWorldMap(f));
    CHECK(r.has_value());
    if (!r) return;
    CHECK(r->stamps == f.stamps);
    CHECK(r->border.style == 2 && r->border.color == 0xabcdef);
}

TEST(stamps_are_laid_on_the_picture) {
    // A picture half red, half see-through.
    std::vector<std::uint8_t> px(40 * 20 * 4, 0);
    for (std::size_t y = 0; y < 20; ++y)
        for (std::size_t x = 0; x < 20; ++x) px[(y * 40 + x) * 4] = 255, px[(y * 40 + x) * 4 + 3] = 255;
    const StampPicture p = stampPicture(px, 40, 20, 1);
    CHECK(p.level.size() == 6);
    CHECK(p.level[0][(5 * 40 + 21) * 4] == 255); // the color goes on where nothing shows
    std::vector<std::uint8_t> map(100 * 100 * 4, 255);
    MapStamp s = stamp("ship", 50, 50);
    const auto green = [&](int x, int y) { return map[static_cast<std::size_t>(y * 100 + x) * 4 + 1]; };
    placeStamp(map, {0, 0, 100, 100}, 1, s, p);
    CHECK(green(40, 50) == 0 && green(60, 50) == 255 && green(40, 30) == 255);
    std::fill(map.begin(), map.end(), std::uint8_t{255});
    s.flip = true;
    placeStamp(map, {0, 0, 100, 100}, 0.5, s, p); // on a picture half the map's size
    CHECK(green(20, 25) == 255 && green(30, 25) == 0);
}

TEST(stamp_pictures_are_drawn_once_and_on_threads) {
    StampPictures pictures(2);
    const auto key = stampKey(stamp("firtree", 0, 0), PaintLook::Painted, false, {}, 0.9);
    CHECK(key.scale == 1);
    CHECK(stampKey(stamp("firtree", 0, 0), PaintLook::Painted, false, {}, 3).scale == 4);
    CHECK(stampKey(stamp("firtree", 0, 0), PaintLook::Painted, true, {}, 1).above);  // seen from above as the map is
    CHECK(!stampKey(stamp("compass", 0, 0), PaintLook::Painted, true, {}, 1).above); // a drawing
    CHECK(pictures.ready(key) == nullptr);
    const auto p = pictures.get(key);
    CHECK(p && p->w > 20);
    CHECK(pictures.get(key) == p);
    CHECK(pictures.ready(key) == p);
    CHECK(pictures.waiting() == 0);
    CHECK(pictures.get(stampKey(stamp("nothing", 0, 0), PaintLook::Ink, false, {}, 1))->w == 0);
    CHECK(pictures.get(stampKey(stamp("own:none.png", 0, 0), PaintLook::Ink, false, {}, 1))->w == 0);
    // The scale bar follows the map's scale: 120 pixels are 60 miles here, and 40 of them are 4 x 10... or 60 are 3
    // x 20.
    const auto bar = stampKey(stamp("scalebar", 0, 0), PaintLook::Painted, false, {0.5, "mi"}, 1);
    CHECK(bar.parts == 3 && std::fabs(bar.length - 120) < 0.01f);
    pictures.trim(0);
    CHECK(pictures.ready(key) == nullptr);
}

TEST(a_whole_map_with_stamps_and_border) {
    WorldMapFile f;
    f.paint = newWorldPaint(640, 480, 3);
    f.stamps = {stamp("ship", 320, 240)};
    f.border.style = 1;
    StampPictures pictures(2);
    const auto plain = drawWorldPaint(f.paint, {0, 0, 640, 480});
    auto done = plain;
    drawOverPaint(done, 640, 480, 1, f.paint, f.stamps, {}, f.border, f.scale, pictures);
    const auto differs = [&](int x, int y) {
        const std::size_t i = static_cast<std::size_t>(y * 640 + x) * 4;
        return !std::equal(&plain[i], &plain[i + 4], &done[i]);
    };
    CHECK(differs(320, 260) && differs(320, 3) && differs(3, 240) && differs(636, 240) && differs(320, 477));
    CHECK(!differs(320, 60) && !differs(100, 240));
}

TEST(stamp_opacity_and_shadow_in_file) { // #547
    WorldMapFile f;
    f.paint = newWorldPaint(320, 240, 3);
    f.stamps = {stamp("mountain", 20, 30)};
    const std::string plain = serializeWorldMap(f);
    CHECK(plain.find("opacity") == std::string::npos && plain.find("shadow") == std::string::npos);
    for (const auto shadow : {MapStamp::Shadow::None, MapStamp::Shadow::Soft, MapStamp::Shadow::Long}) {
        f.stamps[0].shadow = shadow;
        f.stamps[0].opacity = 0.35;
        const auto r = parseWorldMap(serializeWorldMap(f));
        CHECK(r && r->stamps == f.stamps);
    }
}

TEST(stamp_opacity_lets_the_map_through) {
    const StampPicture p = stampPicture(std::vector<std::uint8_t>(20 * 20 * 4, 255), 20, 20, 1);
    std::vector<std::uint8_t> map(100 * 100 * 4, 0);
    MapStamp s = stamp("ship", 50, 50);
    s.opacity = 0.5;
    placeStamp(map, {0, 0, 100, 100}, 1, s, p);
    const int seen = map[(50 * 100 + 50) * 4];
    CHECK(seen > 120 && seen < 136);
}

TEST(stamp_shadows) {
    StampPictures pictures(1);
    MapStamp s = stamp("mountain", 200, 200);
    const auto usual = stampKey(s, PaintLook::Painted, false, {}, 1);
    CHECK(!usual.bare && !shadowKey(s, PaintLook::Painted, false, {}, 1));
    s.shadow = MapStamp::Shadow::None;
    const auto none = stampKey(s, PaintLook::Painted, false, {}, 1);
    CHECK(none.bare && none.text() != usual.text() && !shadowKey(s, PaintLook::Painted, false, {}, 1));
    const auto covered = [](const StampPicture& p) {
        long sum = 0;
        for (std::size_t i = 3; i < p.level[0].size(); i += 4) sum += p.level[0][i];
        return sum;
    };
    const auto a = pictures.get(usual), b = pictures.get(none);
    CHECK(a->w == b->w && a->h == b->h && covered(*b) < covered(*a));

    // A long one falls to the right of the stamp, a soft one stays around it.
    const auto darkened = [&](MapStamp::Shadow shadow, int x, int y) {
        s.shadow = shadow;
        std::vector<std::uint8_t> map(400 * 400 * 4, 255);
        placeShadow(map, {0, 0, 400, 400}, 1, s, *pictures.get(*shadowKey(s, PaintLook::Painted, false, {}, 1)), false);
        return map[static_cast<std::size_t>(y * 400 + x) * 4] < 200;
    };
    CHECK(darkened(MapStamp::Shadow::Soft, 200, 205) && !darkened(MapStamp::Shadow::Soft, 270, 205));
    bool right = false, left = false;
    for (int y = 150; y < 260; ++y)
        right = right || darkened(MapStamp::Shadow::Long, 262, y),
        left = left || darkened(MapStamp::Shadow::Long, 138, y);
    CHECK(right && !left);
}

TEST(stamp_shadows_at_night) {
    StampPictures pictures(1);
    const auto night = [&](MapStamp::Shadow shadow) {
        WorldPaint m = newWorldPaint(320, 240, 3);
        m.townUnit = 1;
        MapStamp s = stamp("cityinn", 150, 130);
        s.shadow = shadow;
        measureBuilding(s, false);
        std::vector<std::uint8_t> map(320 * 240 * 4, 200);
        drawOverPaint(map, 320, 240, 1, m, {s}, {}, {}, {}, pictures, {Weather::Plain, true, 1});
        return map;
    };
    CHECK(night(MapStamp::Shadow::Long) != night(MapStamp::Shadow::None));
}

// Mountains show the ground they stand on (#548).
TEST(stamps_show_their_ground) {
    WorldPaint land = newWorldPaint(400, 400, 1);
    CHECK(landColor(land, 200, 200) == 0); // sea
    std::fill(land.land.begin(), land.land.end(), std::uint8_t{255});
    const std::uint32_t grass = landColor(land, 200, 200);
    CHECK((grass >> 8 & 255) > (grass & 255)); // greener than blue
    CHECK(landColor(land, -5, 200) == 0);
    auto& sand = land.covers[static_cast<std::size_t>(Ground::Desert)];
    sand.assign(land.land.size(), 255);
    const std::uint32_t sandy = landColor(land, 200, 200);
    CHECK((sandy >> 16) > (grass >> 16));

    const MapStamp peak = stamp("tawnypeak", 200, 200), tree = stamp("firtree", 200, 200);
    const auto key = [&](const MapStamp& s, PaintLook look, const WorldPaint* on) {
        return stampKey(s, look, false, {}, 1, on);
    };
    CHECK(key(peak, PaintLook::Painted, nullptr).ground == 0);
    CHECK(key(peak, PaintLook::Painted, &land).ground != 0);
    CHECK(key(tree, PaintLook::Painted, &land).ground == 0); // shows none
    CHECK(key(peak, PaintLook::Ink, &land).ground == 0);
    const auto onSand = key(peak, PaintLook::Painted, &land);
    sand.clear();
    const auto onGrass = key(peak, PaintLook::Painted, &land);
    CHECK(onSand.text() != onGrass.text());
    StampPictures pictures(1);
    CHECK(pictures.get(onSand)->level != pictures.get(onGrass)->level);
}
