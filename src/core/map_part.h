#pragma once

// A map of a part of another one, drawn larger (#264): a district of a city. It's a copy made once, in pieces that can
// all be changed, and knows nothing of cities where it can help it: continents cut out of a world need the same (#536).

#include "core/world_map_file.h"

#include <string>
#include <vector>

namespace dnd {

struct PartBox {
    double x = 0, y = 0, w = 0, h = 0; // in pixels of the map it's a part of
    double midX() const { return x + w / 2; }
    double midY() const { return y + h / 2; }
};

// The box around an outline, with some room, inside the map.
PartBox boxAround(const MapPoints& points, const WorldPaint& map);
PartBox boxInside(PartBox box, const WorldPaint& map); // moved and cut so that it's on the map

inline constexpr double kLargestPartUnit = 8; // of a city, whose streets and canals still fit their widths then
// How many times larger the part is drawn when its longer side gets that many pixels.
double partTimes(const WorldPaint& map, const PartBox& box, int side);
std::pair<int, int> partPixels(const WorldPaint& map, const PartBox& box, int side);

// The part, with everything on it: land, terrain, paths, regions, buildings, stamps and labels. A building whose middle
// is off it has no name or number there, and the numbers start from 1 again in the same order.
WorldMapFile cutPart(const WorldMapFile& map, const PartBox& box, int side, std::uint32_t seed);

// The places that lead from a map to its parts, but for those whose note has a place already.
std::vector<MapPlace> partPlaces(const std::vector<MapPart>& parts, const std::vector<MapPlace>& others);

} // namespace dnd
