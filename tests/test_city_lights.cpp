// Street lights of a city map, and the looks it's published in (#264).

#include "core/city_lights.h"
#include "core/link_text.h"
#include "core/map_part.h"
#include "core/map_route.h"
#include "core/stamp_city_lights.h"
#include "core/stamp_pictures.h"
#include "core/world_map_file.h"
#include "test_framework.h"

#include <algorithm>
#include <cmath>
#include <filesystem>

using namespace dnd;

namespace {

MapPath path(PathKind kind, const std::vector<std::pair<double, double>>& points, double unit) {
    MapPath p = newPath(kind);
    p.width = p.widthEnd = townWidth(kind, unit);
    for (const auto& [x, y] : points) p.points.emplace_back(x, y);
    return p;
}

// A street from left to right through the middle, and an alley under it.
WorldMapFile city() {
    WorldMapFile f;
    f.name = "Port";
    f.paint = newWorldPaint(1200, 800, 5);
    f.paint.townUnit = 3;
    std::fill(f.paint.land.begin(), f.paint.land.end(), std::uint8_t{255});
    f.paint.paths = {path(PathKind::PavedStreet, {{100, 400}, {600, 400}, {1100, 400}}, 3),
                     path(PathKind::Alley, {{100, 650}, {600, 650}, {1100, 650}}, 3)};
    return f;
}

MapStamp house(double x, double y) {
    MapStamp m;
    m.id = "citytownhouse";
    m.x = x, m.y = y;
    m.size = 3;
    measureBuilding(m, false);
    return m;
}

std::size_t of(const std::vector<StreetLight>& all, std::size_t path) {
    return static_cast<std::size_t>(
        std::count_if(all.begin(), all.end(), [&](const StreetLight& l) { return l.path == path; }));
}

} // namespace

TEST(city_lights_none_until_picked) {
    const WorldMapFile f = city();
    CHECK(streetLights(f.paint, f.stamps, f.lights).empty());
    CHECK(withLights(f.paint, {house(300, 340)}, f.lights).size() == 1);
}

TEST(city_lights_along_streets) {
    WorldMapFile f = city();
    f.lights.streets.kinds = {"citylamp", "cityglobe"};
    const auto all = streetLights(f.paint, {}, f.lights);
    CHECK(all.size() > 4 && of(all, 1) == 0); // alleys only with their own
    std::size_t lamps = 0;
    for (const auto& l : all) lamps += l.stamp.id == "citylamp";
    CHECK(lamps > 0 && lamps < all.size());                                        // they take turns
    CHECK(streetLights(f.paint, {}, f.lights).front().stamp == all.front().stamp); // the same every time
    // A street's own choice.
    f.paint.paths[1].lights = LightChoice{{"cityflame"}, 0xff0000u};
    f.paint.paths[0].lights = LightChoice{};
    const auto own = streetLights(f.paint, {}, f.lights);
    CHECK(of(own, 0) == 0 && of(own, 1) > 4);
    CHECK(own.front().stamp.id == "cityflame" && own.front().stamp.color == 0xff0000u);
}

TEST(city_lights_taken_away) {
    WorldMapFile f = city();
    f.lights.streets.kinds = {"citytorch"};
    const auto all = streetLights(f.paint, {}, f.lights);
    f.paint.paths[0].dark.emplace_back(all[2].stamp.x, all[2].stamp.y);
    const auto left = streetLights(f.paint, {}, f.lights);
    CHECK(left.size() + 1 == all.size());
    CHECK(std::none_of(left.begin(), left.end(), [&](const auto& l) { return l.stamp == all[2].stamp; }));
}

TEST(city_lights_at_doors) {
    WorldMapFile f = city();
    f.lights.streets.kinds = {kDoorLanterns};
    f.stamps = {house(300, 340), house(600, 60)};
    const auto lanterns = houseLanterns(f.paint, f.stamps, f.lights);
    CHECK(lanterns.size() == 2 && lanterns[0] != 0);
    CHECK(streetLights(f.paint, f.stamps, f.lights).empty()); // nothing on the ground
    f.paint.paths[0].lights = LightChoice{};                  // this street has none
    CHECK(houseLanterns(f.paint, f.stamps, f.lights)[0] == 0);
}

TEST(city_lights_box_is_right_way_round) { // they have less room around them than buildings
    for (const auto* kind : lightKinds()) {
        MapStamp m;
        m.id = kind->id;
        measureBuilding(m, false);
        const StampBox b = solidBox(m);
        CHECK(b.x1 > b.x0 && b.y1 > b.y0);
    }
}

TEST(city_lights_and_looks_in_the_file) {
    WorldMapFile f = city();
    CHECK(serializeWorldMap(f).find("lights") == std::string::npos); // as before
    f.lights.streets = {{"citylamp", "doors"}, 0x00ff00u};
    f.lights.windows = CityLights::kFewWindows;
    f.looks = {{"night", "Maps/Port (night).png", "Maps/Port (night, players).png"}, {"rain", "", ""}};
    f.paint.paths[0].lights = LightChoice{};
    f.paint.paths[1].lights = LightChoice{{"cityrunes"}, std::nullopt};
    f.paint.paths[1].dark = {{120, 640}};
    f.stamps = {house(300, 340)};
    f.stamps[0].windows = MapStamp::Windows::Dark;
    const auto back = parseWorldMap(serializeWorldMap(f));
    CHECK(back.has_value());
    if (!back) return;
    CHECK(back->lights == f.lights && back->paint.paths == f.paint.paths);
    CHECK(back->stamps[0].windows == MapStamp::Windows::Dark);
    CHECK(back->looks.size() == 2 && back->looks[0].players == f.looks[0].players && back->looks[1].look == "rain");
}

TEST(city_looks_in_the_note) {
    MapPlaces p;
    p.map = "Maps/Port.png";
    p.players = "Maps/Port (players).png";
    p.looks = {{"night", "Maps/Port (night).png", ""}, {"winter-night", "Maps/Port (winter night).png", "Maps/P.png"}};
    const std::string block = serializeMapBlock(p);
    const auto back = parseMapBlock(block + "look: summer | Maps/x.png\n"); // unknown: a newer version's
    CHECK(back && back->looks.size() == 2);
    if (!back) return;
    CHECK(back->looks[0].image == p.looks[0].image && back->looks[0].players.empty());
    CHECK(back->looks[1].players == "Maps/P.png");
    const std::string moved = editNoteLinks("```dnd-map\n" + block + "```\n", [](const FileLink& l) {
        return l.target == "Maps/Port (night).png" ? std::string("City/Night.png") : l.target;
    });
    CHECK(moved.find("look: night | City/Night.png\n") != std::string::npos);
}

TEST(players_never_get_the_dms_picture) {
    const LookPicture bare{"night", "night.png", ""}, both{"night", "night.png", "night-p.png"};
    CHECK(playersPicture("day.png", "", nullptr) == "day.png");
    CHECK(playersPicture("day.png", "", &bare) == "night.png"); // nothing is hidden
    CHECK(playersPicture("day.png", "day-p.png", nullptr) == "day-p.png");
    CHECK(playersPicture("day.png", "day-p.png", &both) == "night-p.png");
    CHECK(playersPicture("day.png", "day-p.png", &bare) == "day-p.png"); // the plain one of theirs instead
}

TEST(city_part_keeps_lights) {
    WorldMapFile f = city();
    f.lights.streets.kinds = {"citybasket"};
    f.paint.paths[0].lights = LightChoice{{"citylamp"}, std::nullopt};
    f.paint.paths[0].dark = {{500, 390}, {150, 390}};
    const WorldMapFile d = cutPart(f, {400, 200, 400, 300}, 800, 9);
    CHECK(d.lights == f.lights && !d.paint.paths.empty());
    if (d.paint.paths.empty()) return;
    CHECK(d.paint.paths[0].lights == f.paint.paths[0].lights);
    CHECK(d.paint.paths[0].dark.size() == 1);
    CHECK(std::abs(d.paint.paths[0].dark[0].first - 200) < 1e-6 &&
          std::abs(d.paint.paths[0].dark[0].second - 380) < 1e-6);
}

TEST(city_look_changes_the_picture) {
    WorldMapFile f = city();
    f.paint = newWorldPaint(300, 200, 5);
    f.paint.townUnit = 3;
    f.stamps = {house(150, 100)};
    StampPictures pictures(1);
    const auto drawn = [&](const MapDress& dress) {
        std::vector<std::uint8_t> px(300 * 200 * 4, 200);
        drawOverPaint(px, 300, 200, 1, f.paint, f.stamps, {}, {}, {}, pictures, dress);
        long sum = 0;
        for (std::size_t i = 0; i < px.size(); i += 4) sum += px[i];
        return sum / (300 * 200);
    };
    CHECK(drawn({Weather::Plain, true, 0.72}) + 40 < drawn({})); // dark by night
}

TEST(undo_of_a_light_moved_by_hand) { // its street and the stamps change together
    WorldPaint map = city().paint;
    std::vector<MapStamp> stamps;
    std::vector<MapLabel> labels;
    MapUndo undo;
    undo.together(stamps, map.paths, map.regions);
    const auto before = map.paths;
    map.paths[0].dark.emplace_back(5, 5);
    stamps.push_back(house(9, 9));
    undo.undo(map, stamps, labels);
    CHECK(stamps.empty() && map.paths == before);
    undo.redo(map, stamps, labels);
    CHECK(stamps.size() == 1 && map.paths[0].dark.size() == 1);
}
