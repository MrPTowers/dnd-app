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
    dnd::SavedRoute route{"Coast", "Maps/M.png", "", {{0, 0}, {24, 0}, {36, 0}}, {}, {}};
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
