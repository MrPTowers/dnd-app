// A city map's width from its town on the world map (#264).

#include "core/city_scale.h"
#include "test_framework.h"

#include <cmath>

using namespace dnd;

namespace {

bool near(double a, double b) { return std::abs(a - b) < 1e-9; }

MapStamp place(const std::string& id, double size, const std::string& note = "") {
    MapStamp s;
    s.id = id;
    s.size = size;
    s.wide = 100;
    s.note = note;
    return s;
}

} // namespace

TEST(city_scale_next_to_the_other_towns) {
    const std::vector<TownStamp> towns = {{"Harrow", 120}, {"", 100},    {"Elm", 90},
                                          {"", 110},       {"Big", 400}, {"Low", 10}},
                                 alone = {{"Harrow", 120}};
    CHECK(near(townShare(towns, "harrow"), 1.2)); // the others: 10, 90, 100, 110, 400
    CHECK(near(townShare(towns, "Big"), 1.5) && near(townShare(towns, "Low"), 0.5));
    CHECK(near(townShare(towns, "Nowhere"), 1) && near(townShare(towns, ""), 1));
    CHECK(near(townShare(alone, "Harrow"), 1) && near(townShare({}, "Harrow"), 1));
}

TEST(city_scale_feet) {
    CHECK(near(cityFeet(Settlement::Village, 1), 1500) && near(cityFeet(Settlement::Town, 1), 3000));
    CHECK(near(cityFeet(Settlement::City, 1.5), 9000) && near(cityFeet(Settlement::Metropolis, 0.5), 5000));
    CHECK(near(cityFeet(Settlement::Town, 1.111), 3300));
}

TEST(city_scale_towns_in_a_map_file) {
    WorldMapFile f;
    f.paint = newWorldPaint(256, 256, 1);
    f.stamps = {place("village", 0.5), place("mountain", 2), place("mine", 1, "Deep Mine"), place("city", 1, "Harrow")};
    const auto head = parseWorldMap(serializeWorldMap(f), true); // as the list of maps reads it
    CHECK(head.has_value());
    const auto towns = townStamps(*head);
    CHECK(towns.size() == 3 && towns[2].note == "Harrow" && near(towns[2].wide, f.stamps[3].wide));

    // A name by a stamp, and one far from any.
    f.stamps[0].x = 100, f.stamps[0].y = 100;
    f.labels.resize(3);
    f.labels[0].x = 105, f.labels[0].y = 130, f.labels[0].note = "Elm";
    f.labels[1].x = 250, f.labels[1].y = 250, f.labels[1].note = "Far";
    f.labels[2].x = 90, f.labels[2].y = 90; // no place
    const auto named = townStamps(*parseWorldMap(serializeWorldMap(f), true));
    CHECK(named.size() == 4 && named[0].note == "Elm" && named[0].wide > 0);
    CHECK(named[3].note == "Far" && named[3].wide <= 0 && near(townShare(named, "Far"), 1));

    f.townFeet = 4500;
    f.paint.townUnit = 3;
    const auto back = parseWorldMap(serializeWorldMap(f));
    CHECK(back && near(back->townFeet, 4500) && townStamps(*back).empty()); // a city map has no towns
}
