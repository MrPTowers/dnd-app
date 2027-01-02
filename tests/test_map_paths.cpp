#include "core/map_paths.h"
#include "core/world_map_file.h"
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
    CHECK(!found[0].gate && !found[0].off);
    CHECK(std::abs(found[0].x - 200) < 0.1f && std::abs(found[0].y - 200) < 0.1f);
    CHECK(std::abs(found[0].dx) > 0.99f);
    road.plain = {{202, 199}};
    CHECK(crossings({river, road})[0].off);
    // Moved along, it stays switched off.
    std::vector<MapPath> all = {river, road};
    all[1].points = {{0, 280}, {400, 280}};
    followCrossings(all);
    CHECK(crossings(all)[0].off);
    switchCrossing(all, crossings(all)[0]);
    CHECK(all[1].plain.empty() && !crossings(all)[0].off);
}

TEST(walls_have_gates_at_roads_and_where_they_are_put) {
    MapPath wall = newPath(PathKind::Wall), road = newPath(PathKind::DirtRoad);
    wall.points = {{0, 100}, {400, 100}};
    road.points = {{100, 0}, {100, 200}};
    std::vector<MapPath> all = {wall, road};
    CHECK(crossings(all).size() == 1);
    CHECK(crossings(all)[0].gate && !crossings(all)[0].own);
    all[0].gates = {{300, 102}, {101, 100}}; // the second is where the road's gate is already
    auto found = crossings(all);
    CHECK(found.size() == 2);
    CHECK(found[1].own && std::abs(found[1].x - 300) < 0.1f && std::abs(found[1].y - 100) < 0.1f);
    CHECK(std::abs(found[1].along - 300) < 1);
    all[0].points = {{0, 140}, {400, 140}}; // the wall moves, and its gates go along
    followCrossings(all);
    CHECK(all[0].gates[0] == std::pair(300.0, 140.0));
    switchCrossing(all, crossings(all)[1]);
    CHECK(all[0].gates.size() == 1);
    all.pop_back(); // without any road
    CHECK(crossings(all).size() == 1 && crossings(all)[0].own);
}

TEST(a_line_drawn_by_hand_keeps_few_points) {
    MapPoints drawn;
    for (int i = 0; i <= 300; ++i) drawn.emplace_back(i, 60 * std::sin(i / 40.0) + (i % 2));
    const MapPoints few = fewerPoints(drawn, 3);
    CHECK(few.size() > 4 && few.size() < 25);
    CHECK(few.front() == drawn.front() && few.back() == drawn.back());
    for (const auto& p : drawn) CHECK(nearPath(few, false, p.first, p.second).dist < 9);
}

TEST(the_nearest_place_on_a_path_tells_where_a_point_goes) {
    const MapPoints points = {{0, 0}, {100, 0}, {200, 0}, {200, 100}};
    CHECK(nearPath(points, false, 50, 10).after == 0);
    CHECK(nearPath(points, false, 150, 10).after == 1);
    CHECK(nearPath(points, false, 210, 60).after == 2);
    CHECK(nearPath(points, true, 90, 80).after == 3);
}

TEST(a_region_has_its_middle_inside) {
    const MapPoints hook = {{0, 0}, {300, 0}, {300, 60}, {60, 60}, {60, 300}, {0, 300}};
    const auto [x, y] = regionMiddle(hook);
    CHECK(insideRegion(hook, x, y));
    CHECK(!insideRegion(hook, 200, 200));
}

TEST(a_river_finds_the_sea_and_travel_knows_the_paths) {
    WorldPaint m = newWorldPaint(600, 400, 3);
    for (std::size_t i = 0; i < m.land.size(); ++i) m.land[i] = static_cast<int>(i) % m.cols < 75 ? 255 : 0; // to x=300
    const auto sea = seaNear(m, 280, 200, 80);
    CHECK(sea && sea->first > 280 && sea->first < 350);
    CHECK(!seaNear(m, 100, 200, 60));
    CHECK(seaNear(m, 500, 200, 60) == std::pair(500.0, 200.0));
    WorldMapFile f;
    f.paint = m;
    MapPath river = newPath(PathKind::River), road = newPath(PathKind::MainRoad);
    river.points = {{150, 0}, {150, 400}};
    road.points = {{0, 200}, {500, 200}};
    f.paint.paths = {road, river};
    const TerrainGrid grid = travelTerrainGrid(f, 16);
    CHECK(grid.at(150, 100) == Terrain::River);
    CHECK(grid.at(150, 200) == Terrain::Road); // over the bridge
    CHECK(grid.at(50, 200) == Terrain::Road);
    CHECK(grid.at(50, 100) == Terrain::Open);
    CHECK(grid.at(450, 200) == Terrain::Sea);
}

TEST(paths_and_regions_are_saved_and_undone) {
    WorldMapFile f;
    f.paint = newWorldPaint(400, 400, 5);
    MapPath wall = newPath(PathKind::Wall), river = newPath(PathKind::River), border = newPath(PathKind::DottedBorder);
    wall.points = {{10, 10}, {300, 20}};
    wall.gates = {{100, 15}};
    river.points = {{5, 5}, {80.5, 90}, {200, 300}};
    river.widthEnd = 22;
    border.points = river.points;
    border.color = 0x112233;
    border.plain = {{1, 2}};
    f.paint.paths = {wall, river, border};
    MapRegion g;
    g.points = {{0, 0}, {100, 0}, {100, 100}};
    g.name = "The Reach";
    g.note = "Reach";
    g.onLand = false;
    f.paint.regions = {g};
    const auto back = parseWorldMap(serializeWorldMap(f));
    CHECK(back && back->paint.paths == f.paint.paths && back->paint.regions == f.paint.regions);
    CHECK(regionPlaces(f.paint.regions, {}).size() == 1);
    MapLabel l = newLabel("region");
    l.note = "Reach";
    CHECK(regionPlaces(f.paint.regions, {l}).empty());

    MapUndo undo;
    std::vector<MapStamp> stamps;
    std::vector<MapLabel> labels;
    const WorldPaint was = f.paint;
    f.paint.paths.pop_back();
    f.paint.regions.clear();
    undo.paths(was.paths, was.regions);
    CHECK(!pathsRedraw(f.paint, was.paths, was.regions).empty());
    undo.undo(f.paint, stamps, labels);
    CHECK(f.paint.paths == was.paths && f.paint.regions == was.regions);
    CHECK(pathsRedraw(f.paint, was.paths, was.regions).empty());
    undo.redo(f.paint, stamps, labels);
    CHECK(f.paint.paths.size() == 2 && f.paint.regions.empty());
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
        if (p.kind == PathKind::Wall) p.gates = {{200, 60.0 + 40 * k}};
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

TEST(a_square_runs_straight_from_corner_to_corner) {
    MapPath p = newPath(PathKind::CobbleSquare);
    p.points = {{0, 0}, {100, 0}};
    CHECK(pathLine(p).empty());
    p.points.push_back({100, 80});
    p.points.push_back({0, 80});
    const auto line = pathLine(p);
    CHECK(line.front().x == line.back().x && line.front().y == line.back().y); // all the way around
    CHECK(std::abs(line.back().along - 360) < 0.1f);
    for (const PathSpot& s : line) CHECK(s.x < 0.01f || s.x > 99.99f || s.y < 0.01f || s.y > 79.99f);
}

TEST(streets_get_bridges_over_canals_and_gates_in_walls) {
    MapPath street = newPath(PathKind::PavedStreet), canal = newPath(PathKind::Canal), wall = newPath(PathKind::Wall),
            square = newPath(PathKind::FlagstoneSquare);
    street.points = {{0, 200}, {200, 200}, {400, 200}};
    canal.points = {{100, 0}, {100, 200}, {100, 400}};
    wall.points = {{300, 0}, {300, 200}, {300, 400}};
    square.points = {{50, 50}, {350, 50}, {350, 350}, {50, 350}}; // over everything, and changes nothing
    CHECK(crossings({street, canal, wall, square}).size() == 2);
}

TEST(a_piece_of_a_city_map_matches_the_whole) {
    WorldPaint m = newWorldPaint(420, 420, 5);
    std::fill(m.land.begin(), m.land.end(), std::uint8_t{255});
    m.townUnit = 3;
    PaintBrush b;
    b.radius = 60;
    paintGround(m, 330, 90, Ground::Gardens, b);
    paintGround(m, 90, 330, Ground::Cobbles, b);
    paintGround(m, 330, 330, Ground::BeatenEarth, b);
    const auto add = [&](PathKind kind, MapPoints points) {
        MapPath p = newPath(kind);
        p.points = std::move(points);
        m.paths.push_back(std::move(p));
    };
    add(PathKind::Canal, {{250, 0}, {230, 200}, {260, 420}});
    add(PathKind::PavedStreet, {{0, 200}, {200, 190}, {420, 220}});
    add(PathKind::DirtStreet, {{150, 200}, {170, 420}});
    add(PathKind::Alley, {{200, 300}, {420, 290}});
    add(PathKind::FlagstoneSquare, {{120, 120}, {200, 120}, {200, 260}, {120, 260}});
    add(PathKind::Wall, {{60, 0}, {70, 420}});
    for (int look = 0; look < 4; ++look) {
        m.look = look & 1 ? PaintLook::Ink : PaintLook::Painted;
        m.above = look & 2;
        const auto whole = drawWorldPaint(m, {0, 0, 420, 420});
        for (const PaintRect r : {PaintRect{63, 97, 200, 170}, PaintRect{251, 45, 160, 330}}) {
            const auto part = drawWorldPaint(m, r, 1);
            bool same = true;
            for (int y = 0; y < r.h; ++y)
                for (int x = 0; x < r.w; ++x)
                    for (int c = 0; c < 3; ++c)
                        same = same && part[static_cast<std::size_t>((y * r.w + x) * 4 + c)] ==
                                           whole[static_cast<std::size_t>(((r.y + y) * 420 + r.x + x) * 4 + c)];
            CHECK(same);
        }
    }
}

TEST(a_square_is_chosen_anywhere_in_it_and_streets_by_their_side) {
    MapPath p = newPath(PathKind::FlagstoneSquare);
    p.points = {{0, 0}, {100, 0}, {100, 80}, {0, 80}};
    CHECK(besidePath(p, 50, 40) <= 0 && std::abs(besidePath(p, 50, 95) - 15) < 0.01);
    const NearPath edge = nearPath(p, 97, 40);
    CHECK(std::abs(edge.x - 100) < 0.01 && std::abs(edge.dist - 3) < 0.01);
    MapPath s = newPath(PathKind::Alley);
    s.width = s.widthEnd = 20;
    s.points = {{0, 0}, {100, 0}};
    CHECK(std::abs(besidePath(s, 50, 25) - 15) < 0.01 && besidePath(s, 50, 5) < 0);
}

TEST(streets_are_as_wide_as_the_city_map_needs) {
    CHECK(std::abs(townWidth(PathKind::PavedStreet, 3) - 44) < 0.01); // 22 ft
    CHECK(townWidth(PathKind::Alley, 3) < townWidth(PathKind::DirtStreet, 3));
    CHECK(townWidth(PathKind::River, 12) == kWidestPath);
}

TEST(rivers_and_roads_take_a_color) {
    WorldPaint m = newWorldPaint(240, 240, 3);
    std::fill(m.land.begin(), m.land.end(), static_cast<std::uint8_t>(255));
    for (const PathKind kind : {PathKind::River, PathKind::MainRoad, PathKind::DirtRoad, PathKind::Trail}) {
        MapPath p = newPath(kind);
        CHECK(p.color == 0 && usualPathColor(kind) != 0);
        p.points = {{20, 120}, {220, 120}};
        p.width = p.widthEnd = 20;
        const auto red = [&](std::uint32_t color) { // how much redder than blue the map is
            p.color = color;
            m.paths = {p};
            const auto px = drawWorldPaint(m, {0, 0, 240, 240});
            double sum = 0;
            for (std::size_t i = 0; i < px.size(); i += 4) sum += px[i] - px[i + 2];
            return sum;
        };
        CHECK(red(0xc02020) > red(0) && red(0) > red(0x2020c0));
    }
    CHECK(usualPathColor(PathKind::Wall) == 0);
}
