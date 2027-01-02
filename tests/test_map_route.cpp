#include "test_framework.h"

#include "core/map_route.h"

#include <cmath>
#include <sstream>

namespace {
bool near(double a, double b) { return std::fabs(a - b) < 1e-6; }
} // namespace

TEST(map_route_length_and_scale) {
    CHECK(near(dnd::routePixels({}), 0));
    CHECK(near(dnd::routePixels({{0, 0}, {3, 4}, {3, 10}}), 11));
    const auto scale = dnd::calibrateScale({0, 0}, {0, 200}, 50, "mi");
    CHECK(scale.valid() && near(scale.unitsPerPixel, 0.25));
    CHECK(near(scale.miles(400), 100));
    const auto km = dnd::calibrateScale({10, 10}, {110, 10}, 10, "km");
    CHECK(near(km.miles(100), 6.21371));
    CHECK(!dnd::calibrateScale({1, 1}, {1, 1}, 5, "mi").valid());
    CHECK(near(dnd::milesPerUnit("Leagues"), 3) && near(dnd::milesPerUnit("feet") * 5280, 1));
    CHECK(near(dnd::milesPerUnit("hexes"), 1)); // unknown: miles
}

TEST(map_route_leaflet_blocks) {
    const std::string note = "# Sagar\n\n```leaflet\nid: sagar-map\nimage: [[Maps/Sagar.png|The world]]\n"
                             "scale: 0.5\nunit: km\n```\n\nText\n```leaflet\nid: no-image\nlat: 1\n```\n"
                             "```leaflet\nimage: ![[Coast.jpg]]\n```\n";
    const auto maps = dnd::findLeafletMaps(note);
    CHECK(maps.size() == 2);
    if (maps.size() != 2) return;
    CHECK(maps[0].id == "sagar-map" && maps[0].image == "Maps/Sagar.png");
    CHECK(near(maps[0].scale, 0.5) && maps[0].unit == "km");
    CHECK(maps[1].image == "Coast.jpg" && maps[1].scale == 0 && maps[1].unit.empty());
}

TEST(map_route_saved_scales_round_trip) {
    std::map<std::string, dnd::MapScale> scales;
    scales["Maps/Sagar.png"] = dnd::calibrateScale({0, 0}, {300, 400}, 25, "leagues");
    scales["/abs/coast map.jpg"] = {0.125, "mi"};
    std::istringstream in(dnd::serializeMapScales(scales) + "garbage line\n\tbad\t1\n");
    const auto back = dnd::parseMapScales(in);
    CHECK(back.size() == 2);
    CHECK(near(back.at("Maps/Sagar.png").unitsPerPixel, 0.05) && back.at("Maps/Sagar.png").unit == "leagues");
    CHECK(near(back.at("/abs/coast map.jpg").unitsPerPixel, 0.125));
}

TEST(map_route_hit_testing) {
    const std::vector<dnd::MapPoint> route = {{0, 0}, {100, 0}, {100, 100}};
    CHECK(dnd::nearestPoint(route, {98, 3}, 5) == 1);
    CHECK(dnd::nearestPoint(route, {50, 50}, 5) == -1);
    dnd::MapPoint on;
    CHECK(dnd::nearestLeg(route, {40, 3}, 5, &on) == 0 && on.x == 40 && on.y == 0);
    CHECK(dnd::nearestLeg(route, {104, 60}, 5, &on) == 1 && on.x == 100 && on.y == 60);
    CHECK(dnd::nearestLeg(route, {50, 50}, 5) == -1);
    CHECK(dnd::nearestLeg({{1, 1}}, {1, 1}, 5) == -1); // no legs
}

TEST(map_route_saved_route_note) {
    dnd::SavedRoute r;
    r.name = "Pass to Ravenmoor";
    r.map = "Maps/Sagar.png";
    r.color = "#d4a24c";
    r.points = {{0, 0}, {30, 40}, {30, 100.5}};
    r.stops = {"Oakvale", "", "Ravenmoor"};
    const auto back = dnd::parseRouteBlock(dnd::serializeRouteBlock(r));
    CHECK(back && back->name == r.name && back->map == r.map && back->color == r.color);
    CHECK(back->points.size() == 3 && back->points[2].y == 100.5 && back->stops[2] == "Ravenmoor");
    const std::string text = dnd::routeNoteText(r, {0.5, "mi"});
    CHECK(text.find("  - route") != std::string::npos && text.find("map: \"[[Maps/Sagar.png]]\"") != std::string::npos);
    CHECK(text.find("![[Maps/Sagar.png]]") != std::string::npos);
    CHECK(text.find("| 1 | Oakvale | Waypoint 2 | 25.0 |") != std::string::npos); // 50 px * 0.5
    CHECK(text.find("**Total:** 55.2 miles") != std::string::npos);
    CHECK(text.find("**Stops:** Oakvale, Ravenmoor") != std::string::npos);
    const auto found = dnd::findRouteBlock(text);
    CHECK(found && found->points.size() == 3);
    CHECK(!dnd::parseRouteBlock("name: x\nmap: m.png\n")); // no points
    CHECK(!dnd::findRouteBlock("no block here"));
}

TEST(map_note_has_a_name_of_its_own) { // not the town's, whose note is "Harbor" (#560)
    CHECK(dnd::mapNoteName("Maps/Harbor.png") == "Map - Harbor");
    CHECK(dnd::mapNoteName("St. Mary's.jpg") == "Map - St. Mary's");
    CHECK(dnd::mapNoteName("Maps/Harbor #2.png") == "Map - Harbor 2");
}

TEST(map_route_places_and_markers) {
    dnd::MapPlaces m;
    m.map = "Maps/Sagar.png";
    m.places = {{"Ravenmoor", {512, 300}, "Ravenmoor"}, {"Old Mill", {20.5, 40}, ""}};
    const auto back = dnd::parseMapBlock(dnd::serializeMapBlock(m));
    CHECK(back && back->map == m.map && back->places.size() == 2);
    CHECK(back->places[0].note == "Ravenmoor" && back->places[1].at.x == 20.5 && back->places[1].note.empty());
    const std::string text = dnd::mapNoteText(m);
    CHECK(text.find("- Ravenmoor") != std::string::npos && text.find("- Old Mill") != std::string::npos);
    CHECK(dnd::findMapBlock(text) && dnd::findMapBlock(text)->places.size() == 2);
    CHECK(!back->hideNames && dnd::serializeMapBlock(m).find("names:") == std::string::npos);
    m.hideNames = true; // #484: the map has its names printed on it
    CHECK(dnd::parseMapBlock(dnd::serializeMapBlock(m))->hideNames);

    const auto leaflet = dnd::parseLeafletBlock("image: [[Sagar.png]]\nmarker: default, 100, 50, [[Ravenmoor]]\n"
                                                "marker: city, 0, 0\n");
    CHECK(leaflet && leaflet->markers.size() == 2 && leaflet->markers[0].link == "Ravenmoor");
    // Default bounds: [[0, 0], [height, width]], latitude up from the bottom.
    const auto px = dnd::leafletMarkerPixel(*leaflet, leaflet->markers[0], 400, 200);
    CHECK(px.x == 50 && px.y == 100);
    const auto corner = dnd::leafletMarkerPixel(*leaflet, leaflet->markers[1], 400, 200);
    CHECK(corner.x == 0 && corner.y == 200);
    const auto bounded = dnd::parseLeafletBlock("image: [[a.png]]\nbounds: [[0, 0], [100, 100]]\nmarker: x, 50, 25\n");
    CHECK(bounded && bounded->hasBounds);
    const auto mid = dnd::leafletMarkerPixel(*bounded, bounded->markers[0], 400, 200);
    CHECK(mid.x == 100 && mid.y == 100);
}

TEST(map_route_edit_leaflet_markers) {
    const std::string note = "# Map\n```leaflet\nid: m\nimage: [[Sagar.png]]\nmarker: default, 100, 50, [[Ravenmoor]]\n"
                             "bounds: [[0, 0], [1000, 2000]]\n```\nText after\n";
    const auto map = dnd::findLeafletMaps(note).at(0);
    // Round trip: pixel -> marker -> pixel.
    const auto m = dnd::leafletMarkerAt(map, {400, 250}, 2000, 1000);
    const auto back = dnd::leafletMarkerPixel(map, m, 2000, 1000);
    CHECK(std::abs(back.x - 400) < 1e-6 && std::abs(back.y - 250) < 1e-6);
    CHECK(m.lat == 750 && m.lng == 400);
    dnd::LeafletMap::Marker named = m;
    named.link = "Annabar";
    const std::string edited = dnd::setLeafletMarkers(note, "Sagar.png", {map.markers[0], named});
    CHECK(edited == "# Map\n```leaflet\nid: m\nimage: [[Sagar.png]]\nmarker: default, 100, 50, [[Ravenmoor]]\n"
                    "marker: default, 750, 400, [[Annabar]]\nbounds: [[0, 0], [1000, 2000]]\n```\nText after\n");
    const std::string none = dnd::setLeafletMarkers(note, "Sagar.png", {});
    CHECK(none.find("marker:") == std::string::npos && none.find("bounds:") != std::string::npos);
    CHECK(dnd::setLeafletMarkers(note, "Other.png", {}) == note);
    CHECK(dnd::leafletMarkerLine({"default", 12.5, 3, ""}) == "marker: default, 12.5, 3");
}

TEST(map_route_set_map_block) {
    const std::string note = "# My map\nMy own words.\n```dnd-map\nmap: Maps/S.png\nplace: A | 1.0,2.0\n```\nMore.\n";
    auto places = dnd::findMapBlock(note);
    CHECK(places.has_value());
    if (!places) return;
    places->places.push_back({"B", {5, 6}, "Bree"});
    const std::string out = dnd::setMapBlock(note, *places);
    CHECK(out ==
          "# My map\nMy own words.\n```dnd-map\nmap: Maps/S.png\nplace: A | 1.0,2.0\nplace: B | 5.0,6.0 | Bree\n```\n"
          "More.\n");
    CHECK(dnd::setMapBlock("no block\n", *places) == "no block\n");
}

TEST(map_route_in_a_town) {
    const dnd::MapScale feet{0.5, "ft"}, meters{0.2, "m"};
    CHECK(dnd::isTownScale(feet) && dnd::isTownScale(meters));
    CHECK(!dnd::isTownScale({0.5, "mi"}) && !dnd::isTownScale({0.5, "km"}) && !dnd::isTownScale({0, "ft"}));
    CHECK(dnd::townDistance(feet, 1704) == "850 ft");
    CHECK(dnd::townDistance(feet, 84) == "40 ft");
    CHECK(dnd::townDistance(feet, 24800) == "12,400 ft");
    CHECK(dnd::townDistance(meters, 1291) == "260 m");
    CHECK(dnd::townDistance(meters, 62) == "12 m");
    CHECK(std::abs(dnd::walkMinutes(900 / 5280.0) - 3) < 1e-9);
    CHECK(std::abs(dnd::walkMinutes(900 / 5280.0, dnd::JourneyPace::Slow) - 4.5) < 1e-9);
    CHECK(dnd::walkTime(0.3) == "under a minute");
    CHECK(dnd::walkTime(2.8) == "about 3 min");
    CHECK(dnd::walkTime(59.7) == "about 1 h");
    CHECK(dnd::walkTime(70) == "about 1 h 10 min");

    dnd::SavedRoute r;
    r.name = "To the docks";
    r.map = "Maps/Port.png";
    r.points = {{0, 0}, {1800, 0}, {1800, 600}};
    r.legs = {{}, {}};
    const std::string text = dnd::routeNoteText(r, feet);
    CHECK(text.find("| Leg | From | To | Distance | On foot |\n| --- | --- | --- | --- | --- |\n") !=
          std::string::npos);
    CHECK(text.find("| 1 | Start | Waypoint 2 | 900 ft | about 3 min |") != std::string::npos);
    CHECK(text.find("**Total:** 1,200 ft, about 4 min on foot at a normal pace") != std::string::npos);
    CHECK(text.find("iles") == std::string::npos);
    CHECK(dnd::findRouteBlock(text)->points.size() == 3);
}
