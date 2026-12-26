#pragma once

// How wide a city map is: as the town's place on the world map says (#264). A town's stamp there is far larger than the
// town, so it counts next to the other towns' stamps, and the kind of town gives the width it changes.

#include "core/shop.h"
#include "core/world_map_file.h"

#include <string>
#include <vector>

namespace dnd {

struct TownStamp {
    std::string note; // "" for none
    double wide = 0;  // of its picture, in map pixels; 0 when only its name is on the map
};
// The towns of a world map, for a head-only one too. The note of a name by a stamp without one counts for that stamp.
std::vector<TownStamp> townStamps(const WorldMapFile& map);
bool isTownStamp(const std::string& id); // a village, a castle: anything people live in

// How much larger than usual for the map a town is drawn: from half to one and a half times the middle one of the
// others. 1 without a stamp, or when it's the only town.
double townShare(const std::vector<TownStamp>& towns, const std::string& note);
// The longer side of its city map in feet.
double cityFeet(Settlement kind, double share);

} // namespace dnd
