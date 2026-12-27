// A district cut out of a city map (#264).

#include "core/map_names.h"
#include "core/map_part.h"
#include "test_framework.h"

#include <algorithm>
#include <cmath>

using namespace dnd;

namespace {

bool near(double a, double b, double by = 1e-6) { return std::abs(a - b) <= by; }

MapStamp house(double x, double y, const std::string& name = "", int number = 0) {
    MapStamp s;
    s.id = "cityinn";
    s.x = x, s.y = y;
    s.size = 2;
    s.wide = s.tall = 60;
    s.name = name;
    s.number = number;
    return s;
}

// 1600 x 1200, the part is its middle: 400 to 1200 and 300 to 900, twice as large.
const PartBox kBox{400, 300, 800, 600};
WorldMapFile city() {
    WorldMapFile f;
    f.name = "Port";
    f.town = "Port";
    f.townFeet = 3000;
    f.image = "Maps/Port.png";
    f.scale = {2, "ft"};
    f.paint = newWorldPaint(1600, 1200, 5);
    f.paint.townUnit = 2;
    f.paint.above = true;
    f.paint.rough = 0.25;
    std::fill(f.paint.land.begin(), f.paint.land.end(), std::uint8_t{255});
    return f;
}

} // namespace

TEST(map_part_size_and_scale) {
    const WorldMapFile f = city();
    CHECK(near(partTimes(f.paint, kBox, 1600), 2));
    CHECK(near(partTimes(f.paint, {0, 0, 100, 50}, 1600), 4)); // no larger than houses may be
    const WorldMapFile d = cutPart(f, kBox, 1600, 9);
    CHECK(d.paint.width == 1600 && d.paint.height == 1200 && d.paint.seed == 9);
    CHECK(near(d.scale.unitsPerPixel, 1) && d.scale.unit == "ft" && near(d.paint.townUnit, 4));
    CHECK(d.paint.above && near(d.paint.rough, 0.25));
    CHECK(d.image.empty() && d.town.empty() && d.townFeet <= 0 && d.parts.empty());
}

TEST(map_part_ground) {
    WorldMapFile f = city();
    paintLand(f.paint, 400, 600, 200, true); // a bay at the part's left edge
    PaintBrush brush;
    brush.radius = 80;
    paintGround(f.paint, 1000, 600, Ground::Forest, brush);
    paintGround(f.paint, 100, 100, Ground::Rock, brush); // not on the part
    const WorldPaint d = cutPart(f, kBox, 1600, 9).paint;
    for (int x = 20; x < 1600; x += 60)
        for (int y = 20; y < 1200; y += 60) {
            const auto cell = [](const WorldPaint& m, double px, double py) {
                return m.land[static_cast<std::size_t>(py / kPaintCell) * static_cast<std::size_t>(m.cols) +
                              static_cast<std::size_t>(px / kPaintCell)];
            };
            const int was = cell(f.paint, 400 + x / 2.0, 300 + y / 2.0), now = cell(d, x, y);
            if (was == 0 || was == 255) CHECK(std::abs(was - now) < 130);
        }
    CHECK(groundAt(d, 1200, 600) == Ground::Forest);
    CHECK(!f.paint.covers[static_cast<std::size_t>(Ground::Rock)].empty());
    CHECK(d.covers[static_cast<std::size_t>(Ground::Rock)].empty());
}

TEST(map_part_paths) {
    WorldMapFile f = city();
    MapPath street = newPath(PathKind::PavedStreet);
    street.width = street.widthEnd = 12;
    street.points = {{0, 600},   {100, 610},  {200, 600},  {300, 590}, {600, 600},
                     {900, 620}, {1300, 600}, {1400, 600}, {1500, 600}};
    MapPath away = street;
    away.points = {{10, 10}, {300, 40}, {600, 20}};
    MapPath river = newPath(PathKind::River);
    river.width = 4, river.widthEnd = 20;
    river.points = {{800, 0}, {800, 100}, {800, 200}, {800, 600}, {800, 1000}, {800, 1100}, {800, 1200}};
    river.plain = {{800, 605}, {800, 100}};
    MapPath square = newPath(PathKind::CobbleSquare);
    square.points = {{100, 100}, {1500, 100}, {1500, 1100}, {100, 1100}}; // all around the part
    f.paint.paths = {street, away, river, square};
    const auto now = cutPart(f, kBox, 1600, 9).paint.paths;
    CHECK(now.size() == 3);
    CHECK(near(now[0].width, 24) && now[0].points.size() == 6);
    CHECK(near(now[0].points[2].first, 400) && near(now[0].points[2].second, 600));
    // The same line on the part.
    for (const PathSpot& s : pathCurve(street.points))
        if (s.x > 400 && s.x < 1200) {
            const auto spot = nearPath(now[0].points, false, (static_cast<double>(s.x) - 400) * 2,
                                       (static_cast<double>(s.y) - 300) * 2);
            CHECK(spot.dist < 1.5);
        }
    CHECK(now[1].points.size() == 5 && now[1].width > 8 && now[1].widthEnd < 40 && now[1].width < now[1].widthEnd);
    CHECK(now[1].plain.size() == 1 && near(now[1].plain[0].second, 610));
    CHECK(now[2].kind == PathKind::CobbleSquare && now[2].points.size() == 4);
}

TEST(map_part_regions) {
    WorldMapFile f = city();
    MapRegion in, off;
    in.name = "Docks", in.note = "The Docks";
    in.points = {{500, 400}, {900, 380}, {950, 700}, {520, 720}};
    off.points = {{10, 10}, {200, 20}, {180, 200}};
    f.paint.regions = {in, off};
    const PartBox around = boxAround(in.points, f.paint);
    CHECK(around.x < 500 && around.y < 380 && around.x + around.w > 950 && around.y + around.h > 720 && around.w < 560);
    const auto now = cutPart(f, around, 2000, 9).paint.regions;
    CHECK(now.size() == 1 && now[0].note == "The Docks" && now[0].points.size() == 4);

    // One that goes far past the part.
    f.paint = newWorldPaint(8000, 8000, 1);
    f.paint.townUnit = 0.5;
    f.paint.regions = {in};
    f.paint.regions[0].points = {{100, 100}, {7900, 100}, {7900, 7900}, {4000, 4000}, {100, 7900}};
    const auto cut = cutPart(f, {3900, 3700, 200, 200}, 3200, 9).paint;
    CHECK(cut.regions.size() == 1);
    for (const auto& [x, y] : cut.regions[0].points)
        CHECK(x > -4000 && y > -4000 && x < cut.width + 4000 && y < cut.height + 4000);
    CHECK(insideRegion(cut.regions[0].points, 1600, 400));
}

TEST(map_part_buildings) {
    WorldMapFile f = city();
    f.stamps = {house(100, 100, "Far", 1),  house(500, 500, "Mill", 4), house(700, 500, "Inn", 2),
                house(395, 600, "Edge", 3), house(900, 500, "Den", 5),  house(1000, 800)};
    f.stamps[1].note = "Old Mill", f.stamps[1].battles = {"a.json"};
    f.stamps[3].note = "Edge", f.stamps[3].battles = {"b.json"};
    f.stamps[4].hidden = true;
    f.stamps.push_back(newNumberList(f.stamps, f.paint));
    f.stamps.back().variant = 1;
    f.labels = {newLabel("town"), newLabel("town")};
    f.labels[0].x = 800, f.labels[0].y = 600, f.labels[0].size = 30;
    f.labels[1].x = 200, f.labels[1].y = 600;
    const WorldMapFile d = cutPart(f, kBox, 1600, 9);
    CHECK(d.stamps.size() == 6);
    CHECK(near(d.stamps[0].x, 200) && near(d.stamps[0].y, 400) && near(d.stamps[0].size, 4));
    CHECK(d.stamps[0].name == "Mill" && d.stamps[0].number == 2 && d.stamps[0].battles.size() == 1);
    CHECK(d.stamps[1].name == "Inn" && d.stamps[1].number == 1); // in the city's order
    CHECK(d.stamps[2].name.empty() && d.stamps[2].note.empty() && d.stamps[2].number == 0 &&
          d.stamps[2].battles.empty()); // only half of it is there
    CHECK(d.stamps[3].hidden && d.stamps[3].number == 3 && anyHidden(d.stamps));
    CHECK(isNumberList(d.stamps[5]) && d.stamps[5].variant == 1 && d.stamps[5].x < d.paint.width);
    CHECK(d.labels.size() == 1 && near(d.labels[0].x, 800) && near(d.labels[0].size, 60));
}

TEST(map_part_file_and_places) {
    WorldMapFile f = city();
    f.parts = {{400, 300, 800, 600, "Maps/Docks.worldmap", "The Docks"},
               {0, 0, 100, 50, "Maps/Old Quarter.worldmap", ""}};
    f.partOf = "Maps/Realm.worldmap";
    f.noteIds["The Docks"] = "k7m2p9qx";
    const auto back = parseWorldMap(serializeWorldMap(f), true);
    CHECK(back && back->partOf == f.partOf && back->parts.size() == 2);
    CHECK(near(back->parts[0].w, 800) && back->parts[0].map == f.parts[0].map && back->parts[0].note == "The Docks");
    const auto all = partPlaces(f.parts, {});
    CHECK(all.size() == 2 && all[0].name == "Docks" && near(all[0].at.x, 800) && all[0].city == f.parts[0].map);
    CHECK(all[1].name == "Old Quarter" && all[1].note.empty());
    MapPlace docks;
    docks.name = "Docks", docks.note = "The Docks";
    CHECK(partPlaces(f.parts, {docks}).size() == 1);
}
