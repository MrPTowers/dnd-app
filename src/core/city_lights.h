#pragma once

// Which street lights stand where on a city map (#264). One choice holds for the whole map, a street or a square can
// have its own, and single lights can be placed by hand: those are stamps like the buildings.

#include "core/map_stamps.h"

#include <cstdint>
#include <string>
#include <vector>

namespace dnd {

struct CityLights {
    LightChoice streets;           // of every street and square without its own; none until something's picked
    double windows = kMostWindows; // the share of them that's lit at night
    static constexpr double kNoWindows = 0, kFewWindows = 0.3, kMostWindows = 0.72, kAllWindows = 1;
    bool operator==(const CityLights& o) const { return streets == o.streets && windows == o.windows; }
};

// What a choice can hold besides the ids of stamps::cityLights(): lanterns at the doors of the houses there.
inline constexpr const char* kDoorLanterns = "doors";
bool isLight(const std::string& id);      // one that stands on the ground
bool isMagicLight(const std::string& id); // its light can have any color
// Whether a path gets lights: alleys only with their own choice.
bool takesLights(const MapPath& p);

struct StreetLight {
    MapStamp stamp;
    std::size_t path = 0; // whose it is, in the painting's list
};
// Those that stand by themselves along streets and around squares, clear of buildings, water and other streets.
std::vector<StreetLight> streetLights(const WorldPaint& map, const std::vector<MapStamp>& stamps,
                                      const CityLights& lights);
// The light at the doors of each of `stamps`, 0 for none.
std::vector<std::uint32_t> houseLanterns(const WorldPaint& map, const std::vector<MapStamp>& stamps,
                                         const CityLights& lights);
// Everything as it's drawn: `stamps` in their order, the houses with lanterns where they have some, then the street
// lights.
std::vector<MapStamp> withLights(const WorldPaint& map, const std::vector<MapStamp>& stamps, const CityLights& lights);

} // namespace dnd
