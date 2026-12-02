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
    CHECK(text.find("| 1 | [[Oakvale]] | Waypoint 2 | 25.0 |") != std::string::npos); // 50 px * 0.5
    CHECK(text.find("**Total:** 55.2 miles") != std::string::npos);
    CHECK(text.find("**Stops:** [[Oakvale]], [[Ravenmoor]]") != std::string::npos);
    const auto found = dnd::findRouteBlock(text);
    CHECK(found && found->points.size() == 3);
    CHECK(!dnd::parseRouteBlock("name: x\nmap: m.png\n")); // no points
    CHECK(!dnd::findRouteBlock("no block here"));
}

TEST(map_route_places_and_markers) {
    dnd::MapPlaces m;
    m.map = "Maps/Sagar.png";
    m.places = {{"Ravenmoor", {512, 300}, "Ravenmoor"}, {"Old Mill", {20.5, 40}, ""}};
    const auto back = dnd::parseMapBlock(dnd::serializeMapBlock(m));
    CHECK(back && back->map == m.map && back->places.size() == 2);
    CHECK(back->places[0].note == "Ravenmoor" && back->places[1].at.x == 20.5 && back->places[1].note.empty());
    const std::string text = dnd::mapNoteText(m);
    CHECK(text.find("- [[Ravenmoor]]") != std::string::npos && text.find("- Old Mill") != std::string::npos);
    CHECK(dnd::findMapBlock(text) && dnd::findMapBlock(text)->places.size() == 2);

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
