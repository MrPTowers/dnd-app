#include "core/map_paths.h"
#include "core/world_paint.h"
#include "test_framework.h"

#include <algorithm>
#include <cmath>

using namespace dnd;

TEST(a_path_curves_through_every_point) {
    const MapPoints points = {{10, 10}, {100, 30}, {110, 35}, {60, 200}};
    for (const bool closed : {false, true}) {
        const auto line = pathCurve(points, closed);
        for (const auto& p : points)
            CHECK(std::any_of(line.begin(), line.end(),
                              [&](const PathSpot& s) { return std::hypot(s.x - p.first, s.y - p.second) < 0.01; }));
        const auto& end = closed ? points.front() : points.back();
        CHECK(std::hypot(line.back().x - end.first, line.back().y - end.second) < 0.01);
        for (std::size_t i = 1; i < line.size(); ++i) CHECK(line[i].along >= line[i - 1].along);
    }
    CHECK(pathCurve({}).empty());
    CHECK(pathCurve({{5, 5}, {5, 5}}).empty()); // a point clicked twice is one point
}

TEST(a_river_widens_and_a_road_does_not) {
    const MapPath river = newPath(PathKind::River), road = newPath(PathKind::MainRoad);
    CHECK(pathHalf(river, 0, 100) == 1.5f);
    CHECK(pathHalf(river, 100, 100) == 8.0f);
    CHECK(pathHalf(road, 0, 100) == pathHalf(road, 100, 100));
}

TEST(roads_cross_rivers_once_each) {
    MapPath river = newPath(PathKind::River), road = newPath(PathKind::MainRoad), wall = newPath(PathKind::Wall);
    river.points = {{200, 0}, {200, 400}};
    road.points = {{0, 200}, {400, 200}};
    wall.points = {{0, 300}, {400, 300}};
    const auto found = crossings({river, road, wall});
    CHECK(found.size() == 1);
    CHECK(std::abs(found[0].x - 200) < 0.1f && std::abs(found[0].y - 200) < 0.1f);
    CHECK(std::abs(found[0].dx) > 0.99f);
    road.plain = {{202, 199}};
    CHECK(crossings({river, road}).empty());
}

TEST(paths_and_regions_show_and_pieces_fit) {
    WorldPaint m = newWorldPaint(400, 400, 5);
    m.land.assign(m.land.size(), 255);
    const auto bare = drawWorldPaint(m, {0, 0, 400, 400});
    const auto at = [](const std::vector<std::uint8_t>& px, int x, int y, int c) {
        return static_cast<int>(px[static_cast<std::size_t>((y * 400 + x) * 4 + c)]);
    };
    for (int k = 0; k < kPathKinds; ++k) {
        MapPath p = newPath(static_cast<PathKind>(k));
        p.points = {{20, 40.0 + 40 * k}, {200, 60.0 + 40 * k}, {380, 40.0 + 40 * k}};
        m.paths.push_back(p);
    }
    MapRegion g;
    g.points = {{30, 30}, {370, 30}, {370, 370}, {30, 370}};
    g.color = 0xff0000;
    m.regions.push_back(g);
    for (const PaintLook look : {PaintLook::Painted, PaintLook::Ink}) {
        m.look = look;
        const auto whole = drawWorldPaint(m, {0, 0, 400, 400});
        const PaintRect r{90, 110, 131, 150};
        const auto part = drawWorldPaint(m, r, 1);
        bool same = true;
        for (int y = 0; y < r.h; ++y)
            for (int x = 0; x < r.w; ++x)
                for (int c = 0; c < 3; ++c)
                    same =
                        same && part[static_cast<std::size_t>((y * r.w + x) * 4 + c)] == at(whole, r.x + x, r.y + y, c);
        CHECK(same);
        if (look == PaintLook::Painted) {
            CHECK(at(whole, 200, 60, 2) > at(bare, 200, 60, 2) + 40);   // the river is blue
            CHECK(at(whole, 200, 100, 0) > at(bare, 200, 100, 0) + 40); // the road is pale
        }
    }
}

TEST(a_region_kept_to_land_leaves_the_sea_alone) {
    WorldPaint m = newWorldPaint(300, 300, 5); // all sea
    const auto bare = drawWorldPaint(m, {0, 0, 300, 300});
    MapRegion g;
    g.points = {{30, 30}, {270, 30}, {270, 270}, {30, 270}};
    m.regions = {g};
    CHECK(drawWorldPaint(m, {0, 0, 300, 300}) == bare);
    m.regions[0].onLand = false;
    CHECK(drawWorldPaint(m, {0, 0, 300, 300}) != bare);
}
