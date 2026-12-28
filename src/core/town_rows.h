#pragma once

// Rows and blocks of buildings on a city map (#263): the buildings a user chose, spaced out along a line or in an
// outline that they drew. Everything is worked out on the ground, so both views of a city come out the same.

#include "core/map_paths.h"
#include "core/map_stamps.h"

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace dnd {

// A way on the picture as one on the ground, and back. Seen at a corner the ground is turned and squashed.
std::pair<double, double> toGround(double dx, double dy, bool above);
std::pair<double, double> toPicture(double gx, double gy, bool above);
double facing(double dx, double dy, bool above); // the turn with which a building looks that way on the picture

struct TownView {
    double unit = 3; // map pixels for one unit of the buildings
    bool above = false;
};

struct HouseMix {
    std::vector<std::pair<std::string, double>> kinds; // and how often each comes up
    double gap = 0;                                    // between neighbors, in units
};

// What a new neighborhood is made of.
struct Neighborhood {
    const char* name;
    double gap; // in units (1.5 feet)
    std::vector<std::pair<std::string, double>> kinds;
};
const std::vector<Neighborhood>& neighborhoods();
const std::vector<std::pair<std::string, double>>& rowKinds(); // all that can stand in a row, and how often they do

// The front of a row beside a street, a square or a canal, from one place along its line to another. `side`: 1 for the
// right of its direction, -1 for the left; streetSide() knows which one is outside a square.
// Seen at a corner, houses on the near side keep back, or they'd stand in front of the whole street.
MapPoints rowBeside(const MapPath& street, int side, double from, double to, const TownView& view);
struct StreetSide {
    std::size_t path = 0;
    int side = 1;
    double along = 0, from = 0, to = 0; // the place, and the ends of what a click fills: of a square one edge
};
std::optional<StreetSide> streetSide(const std::vector<MapPath>& paths, double x, double y, double reach);

// Buildings along a line, their fronts on it. They stand to its right (side 1) or left, and look across it.
std::vector<MapStamp> houseRow(const MapPoints& front, int side, const HouseMix& mix, const TownView& view,
                               std::uint32_t seed);

enum class BlockFill { Edge, Rows, Loose };
std::vector<MapStamp> houseBlock(const MapPoints& outline, BlockFill fill, const HouseMix& mix, const TownView& view,
                                 std::uint32_t seed);

// The corners of the ground a building stands on, on the map.
std::vector<std::pair<double, double>> groundOf(const MapStamp& building, bool above);

// Where a piece of canal goes when it's held near a drawn one: on its line, along it and as wide. Basins go to its
// ends.
bool snapToCanal(MapStamp& piece, const std::vector<MapPath>& paths, bool above, double reach);

} // namespace dnd
