#pragma once

// Paths and regions on a world map (#262): rivers, roads, borders, sea routes, walls and realms, each kept as a few
// points with a smooth curve through them. world_paint_paths.cpp draws them with the painting.

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace dnd {

// The place in the list isn't saved, the key is.
enum class PathKind { River, MainRoad, DirtRoad, Trail, DashedBorder, DottedBorder, SeaRoute, Wall };
inline constexpr int kPathKinds = 8;
struct PathKindInfo {
    const char* key; // in the file
    const char* name;
    double width;    // to begin with, in map pixels
    double widthEnd; // rivers widen toward their mouth
    std::uint32_t color;
};
const PathKindInfo& pathKind(PathKind kind);

using MapPoints = std::vector<std::pair<double, double>>;

struct MapPath {
    PathKind kind = PathKind::River;
    MapPoints points; // a river's from its source
    double width = 3, widthEnd = 16;
    std::uint32_t color = 0; // borders and sea routes
    MapPoints plain;         // crossings without their bridge or ford
    bool operator==(const MapPath& o) const;
};
MapPath newPath(PathKind kind);

struct MapRegion {
    MapPoints points; // closed
    std::uint32_t color = 0xa03c32;
    double strength = 0.75; // of the glow at the edge, 0 to 1
    double reach = 46;      // how far it goes inwards, in map pixels
    bool onLand = true;     // it stops at the coast and follows it
    std::string name, note;
    bool operator==(const MapRegion& o) const;
};

struct PathSpot {
    float x = 0, y = 0;
    float along = 0; // from the start, in map pixels
};
// The curve, in short straight steps. It goes through every point and never makes loops between near ones.
std::vector<PathSpot> pathCurve(const MapPoints& points, bool closed = false);
// Half the width of a path at a place along it.
float pathHalf(const MapPath& p, float along, float whole);

// Where a road or trail goes over a river.
struct Crossing {
    float x = 0, y = 0;
    float dx = 1, dy = 0; // the road's direction
    float reach = 0;      // from its middle to the banks, along the road
    float half = 0;       // the road's
    PathKind road = PathKind::MainRoad;
};
std::vector<Crossing> crossings(const std::vector<MapPath>& paths);

} // namespace dnd
