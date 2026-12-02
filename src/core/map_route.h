#pragma once

// Measuring a travel route on a map image: route length in image pixels, the map's scale
// (set by clicking two points a known distance apart, or from a Leaflet block), unit
// conversion to miles, and the saved scale of each map.

#include <istream>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace dnd {

struct MapPoint {
    double x = 0, y = 0; // image pixels
};

// Total length of the polyline through `points`, in pixels.
double routePixels(const std::vector<MapPoint>& points);

// Index of the point nearest to `at` within `radius` pixels, or -1.
int nearestPoint(const std::vector<MapPoint>& points, const MapPoint& at, double radius);
// Index i of the leg (points[i] -> points[i + 1]) nearest to `at` within `radius` pixels, or -1.
// `onLeg` receives the closest spot on that leg.
int nearestLeg(const std::vector<MapPoint>& points, const MapPoint& at, double radius, MapPoint* onLeg = nullptr);

// Miles in one `unit` ("mi", "miles", "km", "ft", "feet", "m", "league", "leagues"; case-insensitive).
// Unknown units count as miles.
double milesPerUnit(const std::string& unit);

struct MapScale {
    double unitsPerPixel = 0; // distance (in `unit`) covered by one image pixel
    std::string unit = "mi";
    bool valid() const { return unitsPerPixel > 0; }
    double miles(double pixels) const { return pixels * unitsPerPixel * milesPerUnit(unit); }
};

// The scale from two points that are `distance` units apart. Invalid if the points coincide.
MapScale calibrateScale(const MapPoint& a, const MapPoint& b, double distance, const std::string& unit);

// A ```leaflet block with an image map: `image: [[World Map.png]]`, `scale: 0.5`, `unit: mi`.
struct LeafletMap {
    std::string id;    // `id:` (may be empty)
    std::string image; // link target or path ("World Map.png")
    double scale = 0;  // units per pixel; 0 = not given
    std::string unit;  // "" = not given
};
std::optional<LeafletMap> parseLeafletBlock(const std::string& code);
// Every leaflet block with an image in a note's markdown.
std::vector<LeafletMap> findLeafletMaps(const std::string& markdown);

// A route saved in a vault note, inside a ```dnd-route block:
//   name: Pass to Ravenmoor
//   map: Maps/Sagar.png
//   color: #d4a24c
//   points: 100,100; 500,150.5; 700,500
//   stops: ; Ravenmoor;        (a place name per point, "" = none; optional)
struct SavedRoute {
    std::string name;
    std::string map;   // vault-relative image path
    std::string color; // "#rrggbb", "" = default
    std::vector<MapPoint> points;
    std::vector<std::string> stops; // empty, or one per point
};
std::string serializeRouteBlock(const SavedRoute& route);
std::optional<SavedRoute> parseRouteBlock(const std::string& code);
// The first ```dnd-route block in a note's markdown.
std::optional<SavedRoute> findRouteBlock(const std::string& markdown);
// The whole note: frontmatter (tags, map link), title, the map embedded, a table of legs (miles
// when the scale is known), links to the places it stops at, and the route block.
std::string routeNoteText(const SavedRoute& route, const MapScale& scale);

// Saved scales, one map per line: "<image path>\t<units per pixel>\t<unit>".
std::map<std::string, MapScale> parseMapScales(std::istream& in);
std::string serializeMapScales(const std::map<std::string, MapScale>& scales);

} // namespace dnd
