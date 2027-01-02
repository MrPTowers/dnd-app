#include "core/world_map_file.h"
#include "core/world_paint.h"
#include "test_framework.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

using dnd::Ground;

namespace {

dnd::WorldPaint island() {
    auto m = dnd::newWorldPaint(640, 480, 9);
    dnd::paintLand(m, 320, 240, 170);
    dnd::PaintBrush b;
    b.radius = 70;
    dnd::paintGround(m, 260, 230, Ground::Forest, b);
    dnd::paintGround(m, 380, 260, Ground::Rock, b);
    return m;
}

std::vector<std::uint8_t> crop(const std::vector<std::uint8_t>& px, int width, const dnd::PaintRect& r) {
    std::vector<std::uint8_t> out;
    for (int y = r.y; y < r.y + r.h; ++y) {
        const auto from = px.begin() + (static_cast<std::ptrdiff_t>(y) * width + r.x) * 4;
        out.insert(out.end(), from, from + static_cast<std::ptrdiff_t>(r.w) * 4);
    }
    return out;
}

std::uint8_t landAt(const dnd::WorldPaint& m, int x, int y) {
    return m.land[static_cast<std::size_t>(y / dnd::kPaintCell) * static_cast<std::size_t>(m.cols) +
                  static_cast<std::size_t>(x / dnd::kPaintCell)];
}

} // namespace

TEST(world_paint_land_and_sea) {
    auto m = dnd::newWorldPaint(401, 303, 1);
    CHECK(m.cols == 101 && m.rows == 76);
    CHECK(dnd::newWorldPaint(1, 99999, 1).width == 64 && dnd::newWorldPaint(1, 99999, 1).height == 8192);
    CHECK(landAt(m, 200, 150) == 0);
    const auto r = dnd::paintLand(m, 200, 150, 60);
    CHECK(landAt(m, 200, 150) >= 128 && landAt(m, 245, 150) >= 128 && landAt(m, 270, 150) < 128);
    CHECK(r.x == 0 && r.w > 200 && r.x + r.w <= 401 && r.y + r.h <= 303);
    dnd::paintLand(m, 200, 150, 20, true);
    CHECK(landAt(m, 200, 150) < 128 && landAt(m, 240, 150) >= 128);
    // Off the map nothing happens.
    CHECK(dnd::paintLand(m, -500, -500, 40).empty());
}

TEST(world_paint_outline_fills) {
    auto m = dnd::newWorldPaint(400, 400, 1);
    // An L: the notch stays sea.
    const std::vector<std::pair<double, double>> outline = {{100, 100}, {200, 100}, {200, 200},
                                                            {300, 200}, {300, 300}, {100, 300}};
    CHECK(!dnd::fillLand(m, outline).empty());
    CHECK(landAt(m, 150, 150) == 255 && landAt(m, 250, 250) == 255);
    CHECK(landAt(m, 250, 150) == 0 && landAt(m, 50, 200) == 0 && landAt(m, 350, 250) == 0);
    CHECK(dnd::fillLand(m, {{1, 1}, {2, 2}}).empty());
    // One partly off the map.
    dnd::fillLand(m, {{-900, -900}, {900, -900}, {900, 60}, {-900, 60}});
    CHECK(landAt(m, 0, 0) == 255 && landAt(m, 399, 40) == 255 && landAt(m, 399, 80) == 0);
}

TEST(world_paint_any_piece_matches_the_whole) {
    for (const auto look : {dnd::PaintLook::Painted, dnd::PaintLook::Ink})
        for (const auto coast : {dnd::CoastStyle::Ripples, dnd::CoastStyle::Lines}) {
            auto m = island();
            m.look = look;
            m.coast = coast;
            m.blend = 1;
            dnd::PaintBrush b;
            dnd::paintGround(m, 300, 330, Ground::Farmland, b);
            dnd::paintGround(m, 210, 180, Ground::MixedWoods, b);
            dnd::paintGround(m, 420, 180, Ground::PineForest, b);
            dnd::paintGround(m, 400, 340, Ground::Jungle, b);
            const auto whole = dnd::drawWorldPaint(m, {0, 0, m.width, m.height}, 1);
            CHECK(whole == dnd::drawWorldPaint(m, {0, 0, m.width, m.height}, 5));
            for (const dnd::PaintRect r : {dnd::PaintRect{0, 0, 128, 128}, {203, 171, 150, 97}, {511, 350, 129, 130}})
                CHECK(dnd::drawWorldPaint(m, r) == crop(whole, m.width, r));
        }
}

TEST(world_paint_blends_terrains) {
    // Two terrains laid side by side with a hard edge. The colors around the border, averaged down the map.
    auto m = dnd::newWorldPaint(640, 640, 6);
    std::fill(m.land.begin(), m.land.end(), static_cast<std::uint8_t>(255));
    for (const Ground g : {Ground::Desert, Ground::Snow}) {
        auto& cover = m.covers[static_cast<std::size_t>(g)];
        cover.assign(m.land.size(), 0);
        for (int y = 0; y < m.rows; ++y)
            for (int x = 0; x < m.cols; ++x)
                if ((x < m.cols / 2) == (g == Ground::Desert))
                    cover[static_cast<std::size_t>(y) * static_cast<std::size_t>(m.cols) +
                          static_cast<std::size_t>(x)] = 255;
    }
    // The largest change of blue between two strips 10 pixels wide, as a part of the change from end to end.
    const auto step = [&](double blend) {
        m.blend = blend;
        const auto px = dnd::drawWorldPaint(m, {0, 0, m.width, m.height});
        std::vector<double> blue(64, 0);
        for (std::size_t y = 0; y < 640; ++y)
            for (std::size_t x = 0; x < 640; ++x) blue[x / 10] += px[(y * 640 + x) * 4 + 2] / 6400.0;
        double most = 0;
        for (std::size_t i = 10; i < 54; ++i) most = std::max(most, blue[i] - blue[i - 1]);
        CHECK(blue[60] - blue[3] > 60); // each is itself away from the border
        return most / (blue[60] - blue[3]);
    };
    const double sharp = step(0), usual = step(0.75), wide = step(1);
    CHECK(usual < sharp * 0.8);
    CHECK(wide <= usual);
    CHECK(wide < 0.2);
}

TEST(world_paint_small_dabs_still_show) {
    // With the usual blending, a small dab isn't lost in what's around it.
    auto m = dnd::newWorldPaint(400, 400, 8);
    std::fill(m.land.begin(), m.land.end(), static_cast<std::uint8_t>(255));
    const auto blue = [&] {
        const auto px = dnd::drawWorldPaint(m, {190, 190, 20, 20});
        double sum = 0;
        for (std::size_t i = 2; i < px.size(); i += 4) sum += px[i] / 400.0;
        return sum;
    };
    const double grass = blue();
    dnd::PaintBrush b;
    b.softness = 0.5;
    b.radius = 300;
    auto all = m;
    dnd::paintGround(all, 200, 200, Ground::Snow, b);
    b.radius = 45;
    dnd::paintGround(m, 200, 200, Ground::Snow, b);
    const double dab = blue();
    m = all;
    CHECK(dab - grass > 0.6 * (blue() - grass));
}

TEST(world_paint_redraws_all_that_changed) {
    // Drawing only what a dab returns gives the same picture as drawing it all.
    auto m = dnd::newWorldPaint(1400, 1000, 4);
    m.rough = 1;
    m.blend = 1;
    dnd::paintLand(m, 700, 500, 330);
    const auto check = [&](const auto& change) {
        const auto before = dnd::drawWorldPaint(m, {0, 0, m.width, m.height});
        const dnd::PaintRect r = change();
        const auto after = dnd::drawWorldPaint(m, {0, 0, m.width, m.height});
        CHECK(before != after);
        std::size_t outside = 0;
        for (int y = 0; y < m.height; ++y)
            for (int x = 0; x < m.width; ++x) {
                if (x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h) continue;
                const std::size_t i =
                    (static_cast<std::size_t>(y) * static_cast<std::size_t>(m.width) + static_cast<std::size_t>(x)) * 4;
                outside += before[i] != after[i] || before[i + 1] != after[i + 1] || before[i + 2] != after[i + 2];
            }
        CHECK(outside == 0);
    };
    dnd::PaintBrush b;
    check([&] { return dnd::paintGround(m, 700, 500, Ground::Forest, b); });
    check([&] { return dnd::paintLand(m, 1000, 500, 60); });
    check([&] { return dnd::paintLand(m, 420, 420, 50, true); });
}

TEST(world_paint_ground_covers_and_varies) {
    auto m = island();
    const auto at = [&](Ground g, int x, int y) {
        const auto& c = m.covers[static_cast<std::size_t>(g)];
        return c.empty() ? 0
                         : static_cast<int>(c[static_cast<std::size_t>(y / 4) * static_cast<std::size_t>(m.cols) +
                                              static_cast<std::size_t>(x / 4)]);
    };
    CHECK(at(Ground::Forest, 260, 230) > 200);
    dnd::PaintBrush b;
    b.softness = 0;
    dnd::paintGround(m, 260, 230, Ground::Desert, b); // over it
    CHECK(at(Ground::Desert, 260, 230) == 255 && at(Ground::Forest, 260, 230) == 0);
    dnd::paintGround(m, 260, 230, Ground::Grass, b); // and back to bare grass
    CHECK(at(Ground::Desert, 260, 230) == 0);
    // Varied: mostly what was picked, with something else in it, and the same every time.
    auto v = dnd::newWorldPaint(1200, 1200, 3);
    b.radius = 590;
    b.vary = true;
    dnd::paintGround(v, 600, 600, Ground::Forest, b);
    auto again = dnd::newWorldPaint(1200, 1200, 3);
    dnd::paintGround(again, 600, 600, Ground::Forest, b);
    CHECK(v.covers == again.covers);
    std::size_t forest = 0, inside = 0;
    for (int y = 0; y < v.rows; ++y)
        for (int x = 0; x < v.cols; ++x) {
            const double dx = x - 150, dy = y - 150;
            if (dx * dx + dy * dy > 140 * 140) continue;
            ++inside;
            forest +=
                v.covers[static_cast<std::size_t>(Ground::Forest)]
                        [static_cast<std::size_t>(y) * static_cast<std::size_t>(v.cols) + static_cast<std::size_t>(x)] >
                128;
        }
    CHECK(forest > inside / 2 && forest < inside * 9 / 10);
}

TEST(world_paint_woods_stand_apart) {
    // The three woods look different in both looks, and each terrain has a name and a key of its own.
    for (const auto look : {dnd::PaintLook::Painted, dnd::PaintLook::Ink}) {
        std::vector<std::vector<std::uint8_t>> drawn;
        for (const Ground g : {Ground::Forest, Ground::PineForest, Ground::MixedWoods}) {
            auto m = dnd::newWorldPaint(256, 256, 2);
            m.look = look;
            std::fill(m.land.begin(), m.land.end(), static_cast<std::uint8_t>(255));
            dnd::PaintBrush b;
            b.radius = 400;
            dnd::paintGround(m, 128, 128, g, b);
            drawn.push_back(dnd::drawWorldPaint(m, {0, 0, 256, 256}));
        }
        CHECK(drawn[0] != drawn[1] && drawn[1] != drawn[2] && drawn[0] != drawn[2]);
    }
    for (int a = 0; a < dnd::kGroundCount; ++a)
        for (int b = 0; b < a; ++b) {
            const auto &x = dnd::groundInfo(static_cast<Ground>(a)), &y = dnd::groundInfo(static_cast<Ground>(b));
            CHECK(std::string(x.key) != y.key && std::string(x.name) != y.name);
        }
    // A terrain that moves changes how everybody's maps look.
    const std::vector<std::string> order = {"grass",
                                            "forest",
                                            "jungle",
                                            "savanna",
                                            "farmland",
                                            "swamp",
                                            "hills",
                                            "rock",
                                            "desert",
                                            "badlands",
                                            "tundra",
                                            "snow",
                                            "ice",
                                            "ashen",
                                            "wasteland",
                                            "pine-forest",
                                            "mixed-woods",
                                            "snowy-mountains",
                                            "snowy-forest",
                                            "autumn-forest",
                                            "flower-meadow",
                                            "beach",
                                            "mangrove",
                                            "salt-flats",
                                            "steppe",
                                            "enchanted-forest",
                                            "dead-forest",
                                            "giant-mushrooms",
                                            "crystal-fields",
                                            "open-sea",
                                            "shallows",
                                            "deep-ocean",
                                            "coral-reef",
                                            "kelp-forest",
                                            "rocky-shoals",
                                            "pack-ice",
                                            "cursed-sea",
                                            "glowing-sea",
                                            "boiling-sea",
                                            "cobbles",
                                            "beaten-earth",
                                            "gardens",
                                            "lava-field",
                                            "molten-lava",
                                            "burnt-forest",
                                            "sulfur-springs",
                                            "olive-grass",
                                            "dark-moss",
                                            "jungle-floor",
                                            "pale-sand",
                                            "copper-sand",
                                            "dry-ochre",
                                            "black-rock",
                                            "gray-sea"};
    CHECK(order.size() == dnd::kGroundCount);
    for (std::size_t i = 0; i < order.size(); ++i) CHECK(dnd::groundInfo(static_cast<Ground>(i)).key == order[i]);
}

TEST(world_paint_sea_and_land_terrains_keep_apart) {
    auto m = dnd::newWorldPaint(800, 400, 5);
    dnd::paintLand(m, 200, 200, 190);
    const auto draw = [&](int x) { return dnd::drawWorldPaint(m, {x, 150, 100, 100}); };
    const auto land = draw(150), sea = draw(600);
    dnd::PaintBrush b;
    b.radius = 90;
    dnd::paintGround(m, 200, 200, Ground::DeepOcean, b); // each on the other's place: nothing shows
    dnd::paintGround(m, 650, 200, Ground::Desert, b);
    CHECK(draw(150) == land && draw(600) == sea);
    dnd::paintGround(m, 200, 200, Ground::Desert, b); // on its own: it does, and the other stays below it
    dnd::paintGround(m, 650, 200, Ground::DeepOcean, b);
    CHECK(draw(150) != land && draw(600) != sea);
    const auto at = [&](Ground g, std::size_t x) {
        return m.covers[static_cast<std::size_t>(g)][50 * static_cast<std::size_t>(m.cols) + x / 4];
    };
    CHECK(at(Ground::DeepOcean, 200) > 200 && at(Ground::Desert, 650) > 200);
    b.softness = 0;
    dnd::paintGround(m, 650, 200, Ground::OpenSea, b); // clears it
    CHECK(draw(600) == sea && at(Ground::Desert, 650) > 200);
    // A varied brush stays on its side, and every terrain knows which that is.
    b.vary = true;
    for (int g = 0; g < dnd::kGroundCount; ++g) {
        auto v = dnd::newWorldPaint(400, 400, 3);
        b.radius = 250;
        dnd::paintGround(v, 200, 200, static_cast<Ground>(g), b);
        for (int o = 0; o < dnd::kGroundCount; ++o)
            if (!v.covers[static_cast<std::size_t>(o)].empty())
                CHECK(dnd::groundInfo(static_cast<Ground>(o)).sea == dnd::groundInfo(static_cast<Ground>(g)).sea);
    }
}

TEST(world_paint_every_terrain_matches_in_pieces) {
    // All the terrains at once, drawn whole and in pieces.
    for (const auto look : {dnd::PaintLook::Painted, dnd::PaintLook::Ink}) {
        auto m = dnd::newWorldPaint(1200, 1120, 11);
        m.look = look;
        for (int i = 0; i <= 12; ++i) dnd::paintLand(m, 100 * i, 280, 300);
        dnd::PaintBrush b;
        b.radius = 85;
        int land = 0, sea = 0;
        for (int g = 0; g < dnd::kGroundCount; ++g) {
            const bool wet = dnd::groundInfo(static_cast<Ground>(g)).sea;
            const int n = wet ? sea++ : land++;
            dnd::paintGround(m, 80 + n % 9 * 130, (wet ? 720 : 80) + n / 9 * (wet ? 130 : 105), static_cast<Ground>(g),
                             b);
        }
        const auto whole = dnd::drawWorldPaint(m, {0, 0, m.width, m.height});
        for (int y = 0; y < m.height; y += 293)
            for (int x = 0; x < m.width; x += 311) {
                const dnd::PaintRect r{x, y, std::min(311, m.width - x), std::min(293, m.height - y)};
                CHECK(dnd::drawWorldPaint(m, r) == crop(whole, m.width, r));
            }
    }
}

TEST(world_paint_undo) {
    auto m = island();
    const auto land = m.land;
    const auto covers = m.covers;
    dnd::PaintUndo undo;
    CHECK(!undo.canUndo() && undo.undo(m).empty());
    undo.begin(m);
    CHECK(!undo.end(m)); // nothing changed: no step
    undo.begin(m);
    dnd::PaintBrush b;
    dnd::paintLand(m, 100, 100, 40);
    dnd::paintGround(m, 320, 240, Ground::Swamp, b); // a layer that wasn't there
    CHECK(undo.end(m) && undo.canUndo() && undo.bytes() > 0);
    const auto land2 = m.land;
    const auto covers2 = m.covers;
    CHECK(!undo.undo(m).empty());
    CHECK(m.land == land && undo.canRedo() && !undo.canUndo());
    for (std::size_t g = 0; g < covers.size(); ++g)
        CHECK(m.covers[g] == covers[g] || m.covers[g] == std::vector<std::uint8_t>(m.land.size(), 0));
    undo.redo(m);
    CHECK(m.land == land2 && m.covers == covers2);
    undo.undo(m);
    undo.begin(m);
    dnd::paintLand(m, 500, 400, 30);
    CHECK(undo.end(m) && !undo.canRedo()); // a new stroke ends the redo
}

TEST(world_paint_see_through_terrain) {
    auto m = dnd::newWorldPaint(640, 480, 9);
    m.land.assign(m.land.size(), 255);
    const auto cover = [&](Ground g) {
        const auto& c = m.covers[static_cast<std::size_t>(g)];
        return c.empty() ? 0 : static_cast<int>(c[60u * static_cast<std::size_t>(m.cols) + 80u]);
    };
    dnd::PaintBrush b;
    b.radius = 2000;
    b.softness = 0;
    dnd::paintGround(m, 320, 240, Ground::Badlands, b);
    CHECK(cover(Ground::Badlands) == 255 && m.sheer.empty());
    const auto solid = dnd::drawWorldPaint(m, {280, 200, 64, 64});
    // However often, never over its opacity, and what's below keeps the rest.
    dnd::PaintUndo undo;
    undo.begin(m);
    b.opacity = 0.4;
    b.strength = 0.3;
    for (int i = 0; i < 30; ++i) dnd::paintGround(m, 320, 240, Ground::Desert, b);
    CHECK(undo.end(m) && !m.sheer.empty());
    CHECK(cover(Ground::Desert) == 102 && std::abs(cover(Ground::Badlands) - 153) <= 1);
    CHECK(m.sheer[60u * static_cast<std::size_t>(m.cols) + 80u] > 250);
    CHECK(dnd::drawWorldPaint(m, {280, 200, 64, 64}) != solid);
    // Another one over both: they keep their shares. Plain ground lies over them too.
    b.opacity = 0.5;
    b.strength = 1;
    dnd::paintGround(m, 320, 240, Ground::Tundra, b);
    CHECK(cover(Ground::Tundra) == 128 && std::abs(cover(Ground::Desert) - 51) <= 1);
    b.opacity = 0.2;
    dnd::paintGround(m, 320, 240, Ground::Grass, b);
    const int left = cover(Ground::Tundra) + cover(Ground::Desert) + cover(Ground::Badlands);
    CHECK(std::abs(left - 204) <= 2);
    // A piece is the same as that part of the whole, and the file keeps it.
    dnd::WorldMapFile file;
    file.paint = m;
    const auto back = dnd::parseWorldMap(dnd::serializeWorldMap(file));
    CHECK(back && back->paint.sheer == m.sheer);
    CHECK(crop(dnd::drawWorldPaint(m, {0, 0, 640, 480}), 640, {280, 200, 64, 64}) ==
          dnd::drawWorldPaint(m, {280, 200, 64, 64}));
    // Full opacity covers it all again.
    b.opacity = 1;
    dnd::paintGround(m, 320, 240, Ground::Badlands, b);
    CHECK(cover(Ground::Badlands) == 255 && cover(Ground::Tundra) == 0);
    CHECK(dnd::drawWorldPaint(m, {280, 200, 64, 64}) == solid);
    // Sea terrain leaves the land's ground alone.
    b.opacity = 0.4;
    const auto sheer = m.sheer;
    dnd::paintGround(m, 320, 240, Ground::Shallows, b);
    CHECK(m.sheer == sheer && cover(Ground::Badlands) == 255);
}
