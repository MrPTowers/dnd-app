#include "core/map_route.h"
#include "core/travel_legs.h"
#include "test_framework.h"

#include <cmath>

TEST(travel_legs_speeds_and_hours) {
    const dnd::TravelSpeeds speeds;
    const dnd::RouteLeg road{dnd::Terrain::Road, dnd::TravelMode::Foot};
    const dnd::RouteLeg forest{dnd::Terrain::Forest, dnd::TravelMode::Foot};
    const dnd::RouteLeg sea{dnd::Terrain::Sea, dnd::TravelMode::Ship};
    const dnd::RouteLeg portal{dnd::Terrain::Open, dnd::TravelMode::Portal};
    CHECK(std::abs(dnd::legHours(24, road, speeds) - 8.0) < 1e-9);
    CHECK(std::abs(dnd::legHours(12, forest, speeds) - 8.0) < 1e-9); // difficult halves speed
    CHECK(std::abs(dnd::legHours(24, road, speeds, 4.0 / 3.0) - 6.0) < 1e-9);
    CHECK(std::abs(dnd::legHours(10, sea, speeds, 4.0 / 3.0) - 5.0) < 1e-9); // pace doesn't change ships
    CHECK(dnd::legHours(100, portal, speeds) == 0.0);
    CHECK(dnd::isDifficult(dnd::Terrain::Mountains));
    CHECK(!dnd::isDifficult(dnd::Terrain::Trail));
}

TEST(travel_legs_serialize) {
    const auto legs = dnd::parseLegs("road foot; forest mounted;  sea ship ; bogus");
    CHECK(legs.size() == 4);
    CHECK((legs[1] == dnd::RouteLeg{dnd::Terrain::Forest, dnd::TravelMode::Mounted}));
    CHECK((legs[3] == dnd::RouteLeg{dnd::Terrain::Open, dnd::TravelMode::Foot}));
    CHECK(dnd::serializeLegs({legs[0], legs[2]}) == "road foot; sea ship");

    auto speeds = dnd::parseTravelSpeeds("ship=3 flying=6.5 foot=-1 nonsense");
    CHECK(speeds.of(dnd::TravelMode::Ship) == 3.0);
    CHECK(speeds.of(dnd::TravelMode::Flying) == 6.5);
    CHECK(speeds.of(dnd::TravelMode::Foot) == 3.0);
    CHECK(dnd::parseTravelSpeeds(dnd::serializeTravelSpeeds(speeds)).of(dnd::TravelMode::Flying) == 6.5);
}

TEST(travel_legs_in_route_block) {
    dnd::SavedRoute route;
    route.name = "Coast";
    route.map = "Maps/M.png";
    route.points = {{0, 0}, {24, 0}, {36, 0}};
    route.legs = {{dnd::Terrain::Road, dnd::TravelMode::Foot}, {dnd::Terrain::Forest, dnd::TravelMode::Foot}};
    const auto back = dnd::parseRouteBlock(dnd::serializeRouteBlock(route));
    CHECK(back.has_value());
    CHECK(back->legs.size() == 2);
    CHECK(back->legs[1].terrain == dnd::Terrain::Forest);
    const std::string note = dnd::routeNoteText(route, dnd::MapScale{1.0, "mi"});
    CHECK(note.find("| 2 | Waypoint 2 | End | Forest | On foot | 12.0 | 8.0 |") != std::string::npos);
    CHECK(note.find("16.0 hours at a normal pace") != std::string::npos);
    // A legs line that doesn't match the points is dropped.
    CHECK(dnd::parseRouteBlock("map: M.png\npoints: 0,0; 1,1\nlegs: road foot; sea ship\n")->legs.empty());
}

TEST(travel_legs_journey_plan) {
    const dnd::TravelSpeeds speeds;
    const std::vector<dnd::RouteLeg> legs = {{dnd::Terrain::Road, dnd::TravelMode::Foot},
                                             {dnd::Terrain::Forest, dnd::TravelMode::Foot},
                                             {dnd::Terrain::Sea, dnd::TravelMode::Ship}};
    dnd::JourneyOptions options;
    auto r = dnd::planJourney({24, 12, 48}, legs, speeds, options);
    CHECK(std::abs(r.hours - 40.0) < 1e-9); // 8 + 8 + 24
    CHECK(r.wholeDays == 5);
    CHECK((r.arrivalDay == std::vector<int>{1, 1, 2, 5}));
    CHECK(r.navigation.size() == 2); // forest 15, sea 10 (no check on the road)
    CHECK(r.navigation[0].second == 15);
    CHECK(r.forcedMarchDcs.empty());

    options.shipsAllDay = true;
    options.hoursPerDay = 10;
    options.pace = dnd::JourneyPace::Fast;
    r = dnd::planJourney({24, 12, 48}, legs, speeds, options);
    // 6 h + 6 h on land (fast) = 1.2 days, then 24 h at sea = 1 day.
    CHECK(std::abs(r.days - 2.2) < 1e-9);
    CHECK(r.wholeDays == 3);
    CHECK((r.forcedMarchDcs == std::vector<int>{11, 12}));
    CHECK(r.paceEffect.find("-5") != std::string::npos);
    CHECK(dnd::planJourney({}, {}, speeds, {}).wholeDays == 0);
}

TEST(travel_legs_terrain_grid) {
    dnd::TerrainGrid grid;
    grid.cell = 10;
    grid.paint(25, 5, 0, dnd::Terrain::Forest); // cell (2, 0)
    grid.paint(55, 55, 1, dnd::Terrain::Hills); // cells around (5, 5)
    CHECK(grid.at(29, 9) == dnd::Terrain::Forest);
    CHECK(!grid.at(15, 5).has_value());
    CHECK(grid.at(45, 55) == dnd::Terrain::Hills);
    CHECK(grid.rows[0] == "..F");
    grid.paint(25, 5, 0, std::nullopt);
    CHECK(grid.rows[0].empty());
    CHECK(!grid.empty());

    // A leg through forest cells, then a little open ground.
    dnd::TerrainGrid strip;
    strip.cell = 10;
    for (int x = 0; x < 80; x += 10) strip.paint(x, 5, 0, dnd::Terrain::Forest);
    strip.paint(85, 5, 0, dnd::Terrain::Open);
    CHECK(dnd::dominantTerrain(strip, 0, 5, 95, 5) == dnd::Terrain::Forest);
    CHECK(!dnd::dominantTerrain(strip, 0, 50, 95, 50).has_value());

    dnd::MapPlaces places{"Maps/M.png", {}, strip};
    const auto back = dnd::parseMapBlock(dnd::serializeMapBlock(places));
    CHECK(back.has_value());
    CHECK(back->terrain.cell == 10);
    CHECK(back->terrain.at(15, 5) == dnd::Terrain::Forest);
    CHECK(back->terrain.at(85, 5) == dnd::Terrain::Open);
}

TEST(travel_legs_journey_position) {
    const dnd::TravelSpeeds speeds;
    const std::vector<dnd::RouteLeg> legs = {{dnd::Terrain::Road, dnd::TravelMode::Foot},
                                             {dnd::Terrain::Forest, dnd::TravelMode::Foot},
                                             {dnd::Terrain::Open, dnd::TravelMode::Portal}};
    const std::vector<double> miles = {24, 12, 500};
    const dnd::JourneyOptions options;
    auto pos = dnd::journeyPosition(miles, legs, speeds, options, 0.5);
    CHECK(pos.leg == 0);
    CHECK(std::abs(pos.t - 0.5) < 1e-9);
    CHECK(std::abs(pos.miles - 12.0) < 1e-9);
    pos = dnd::journeyPosition(miles, legs, speeds, options, 1.5); // halfway through the forest
    CHECK(pos.leg == 1);
    CHECK(std::abs(pos.miles - 30.0) < 1e-9);
    pos = dnd::journeyPosition(miles, legs, speeds, options, 2.0); // the portal takes no time
    CHECK(pos.arrived);
    CHECK(pos.leg == 3);
    CHECK(std::abs(pos.miles - 536.0) < 1e-9);
}

TEST(travel_legs_journey_saved_in_route) {
    dnd::SavedRoute route;
    route.name = "Coast";
    route.map = "Maps/M.png";
    route.points = {{0, 0}, {24, 0}};
    route.journey = true;
    route.journeyDay = 3;
    route.journeyMiles = 54.5;
    route.journeyOptions.pace = dnd::JourneyPace::Fast;
    route.journeyOptions.hoursPerDay = 10;
    route.journeyLog = {"Day 1: Set out", "Day 2: encounter check d20 = 4"};
    const auto back = dnd::parseRouteBlock(dnd::serializeRouteBlock(route));
    CHECK(back.has_value());
    CHECK(back->journey);
    CHECK(back->journeyDay == 3);
    CHECK(std::abs(back->journeyMiles - 54.5) < 1e-9);
    CHECK(back->journeyOptions.pace == dnd::JourneyPace::Fast);
    CHECK(back->journeyOptions.hoursPerDay == 10.0);
    CHECK(back->journeyLog.size() == 2);
    CHECK(dnd::routeNoteText(route, {}).find("## Journey") != std::string::npos);
    CHECK(!dnd::parseRouteBlock("map: M.png\npoints: 0,0; 1,1\n")->journey);
}

TEST(travel_legs_miles_and_days) {
    const dnd::TravelSpeeds speeds;
    const std::vector<dnd::RouteLeg> legs = {{dnd::Terrain::Road, dnd::TravelMode::Foot},
                                             {dnd::Terrain::Forest, dnd::TravelMode::Foot}};
    const std::vector<double> miles = {24, 12};
    dnd::JourneyOptions options;
    CHECK(std::abs(dnd::milesToDays(miles, legs, speeds, options, 30) - 1.5) < 1e-9);
    auto pos = dnd::positionAtMiles(miles, 30);
    CHECK(pos.leg == 1);
    CHECK(std::abs(pos.t - 0.5) < 1e-9);
    CHECK(dnd::positionAtMiles(miles, 40).arrived);
    // A faster pace covers the same miles in fewer days.
    options.pace = dnd::JourneyPace::Fast;
    CHECK(std::abs(dnd::milesToDays(miles, legs, speeds, options, 24) - 0.75) < 1e-9);
}

TEST(terrain_grid_resample) {
    dnd::TerrainGrid grid;
    grid.cell = 20;
    grid.paint(30, 10, 0, dnd::Terrain::Forest); // cell (1, 0): pixels 20-40, 0-20
    grid.resample(5);                            // finer: 4x4 cells per old cell
    CHECK(grid.cell == 5 && grid.rows.size() == 4);
    CHECK(grid.at(21, 1) == dnd::Terrain::Forest && grid.at(39, 19) == dnd::Terrain::Forest);
    CHECK(!grid.at(19, 1) && !grid.at(41, 1));
    grid.resample(40); // coarser: the cell (0, 0) centre at 20, 20 is outside the painted 20-40 x 0-20
    CHECK(grid.cell == 40 && grid.empty());
    dnd::TerrainGrid blank;
    blank.resample(4);
    CHECK(blank.cell == 4 && blank.empty());
}

TEST(terrain_grid_paint_circle) {
    dnd::TerrainGrid grid;
    grid.cell = 10;
    grid.paintCircle(55, 55, 2, dnd::Terrain::Hills); // smaller than a cell: just the cell under it
    CHECK(grid.at(55, 55) == dnd::Terrain::Hills && !grid.at(45, 55) && !grid.at(65, 55));
    grid.paintCircle(55, 55, 10, dnd::Terrain::Forest); // centres 10 px away: the 4 neighbours too
    CHECK(grid.at(45, 55) == dnd::Terrain::Forest && grid.at(55, 65) == dnd::Terrain::Forest);
    CHECK(!grid.at(45, 45)); // the diagonal centre is 14 px away
    grid.paintCircle(55, 55, 30, std::nullopt);
    CHECK(grid.empty());
}
