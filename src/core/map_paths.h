#pragma once

// Paths and regions on a world map (#262): rivers, roads, borders, sea routes, walls and realms, each kept as a few
// points with a smooth curve through them. world_paint_paths.cpp draws them with the painting.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace dnd {

// The place in the list isn't saved, the key is.
enum class PathKind {
    River,
    MainRoad,
    DirtRoad,
    Trail,
    DashedBorder,
    DottedBorder,
    SeaRoute,
    Wall,
    PavedStreet,
    DirtStreet,
    Alley,
    Canal,
    CobbleSquare,
    FlagstoneSquare // on city maps (#263)
};
inline constexpr int kPathKinds = 14, kWorldPathKinds = 8;
struct PathKindInfo {
    const char* key; // in the file
    const char* name;
    double width;    // to begin with, in map pixels
    double widthEnd; // rivers widen toward their mouth
    std::uint32_t color;
};
const PathKindInfo& pathKind(PathKind kind);
inline bool isSquare(PathKind k) { return k == PathKind::CobbleSquare || k == PathKind::FlagstoneSquare; }
// What people walk on: a bridge or a gate appears where it goes over water or through a wall.
bool isWay(PathKind k);
inline constexpr double kThinnestPath = 1, kWidestPath = 160;
inline constexpr double kLeastGlow = 8, kMostGlow = 78; // how far a region's color goes in

using MapPoints = std::vector<std::pair<double, double>>;

// The lights along a street, around a square or on the whole map (#264, city_lights.h).
struct LightChoice {
    std::vector<std::string> kinds;     // by their stamps' ids; they take turns
    std::optional<std::uint32_t> color; // of the magical ones; each kind's own without it
    bool operator==(const LightChoice& o) const { return kinds == o.kinds && color == o.color; }
};

struct MapPath {
    PathKind kind = PathKind::River;
    MapPoints points; // a river's from its source
    double width = 3, widthEnd = 16;
    std::uint32_t color = 0;           // of borders and sea routes; of rivers and roads 0 is the usual one
    MapPoints plain;                   // crossings without their bridge, ford or gate
    MapPoints gates;                   // of a wall, where no road needs to go through
    std::optional<LightChoice> lights; // of a street or a square; the whole map's without it (#264)
    MapPoints dark;                    // where one of its lights was taken away
    bool operator==(const MapPath& o) const;
};
MapPath newPath(PathKind kind);
// The color that rivers and a world map's roads have when none is chosen; 0 for the other kinds.
std::uint32_t usualPathColor(PathKind kind);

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
// A path's line: its curve, or a square's straight sides all the way around.
std::vector<PathSpot> pathLine(const MapPath& p);
// Half the width of a path at a place along it.
float pathHalf(const MapPath& p, float along, float whole);

// Where a road or trail goes over a river (a bridge or a ford) or through a wall (a gate).
struct Crossing {
    float x = 0, y = 0;
    float dx = 1, dy = 0; // the road's direction
    float reach = 0;      // from its middle to the banks, along the road
    float half = 0;       // the road's
    float along = 0;      // of the river or wall
    PathKind kind = PathKind::MainRoad;
    std::size_t road = 0, over = 0; // in the list
    bool gate = false;
    bool own = false; // a gate that was put there by hand; it has no road
    bool off = false; // it was switched off
};
std::vector<Crossing> crossings(const std::vector<MapPath>& paths);
void switchCrossing(std::vector<MapPath>& paths, const Crossing& c); // takes a gate put there by hand away
// After paths moved: crossings that were switched off stay so where they are now, and gates on their wall.
void followCrossings(std::vector<MapPath>& paths);

// A line drawn by hand as few points, whose curve stays within about `off` pixels of it.
MapPoints fewerPoints(const MapPoints& drawn, double off);
struct NearPath {
    double x = 0, y = 0, dist = 1e9;
    float along = 0;
    std::size_t after = 0; // the point before it, for adding one
};
NearPath nearPath(const MapPoints& points, bool closed, double x, double y);
NearPath nearPath(const MapPath& p, double x, double y); // on its line; a square's edge
// How far a place is from a path's side; 0 or less on it, and anywhere in a square.
double besidePath(const MapPath& p, double x, double y);
// How wide a street, a canal or a wall is on a city map where 1.5 feet are `townUnit` pixels (#263).
double townWidth(PathKind kind, double townUnit);
bool insideRegion(const MapPoints& points, double x, double y);
std::pair<double, double> regionMiddle(const MapPoints& points); // the place farthest from its edge

} // namespace dnd
