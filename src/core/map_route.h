#pragma once

// Measuring a travel route on a map image: route length in image pixels, the map's scale
// (set by clicking two points a known distance apart, or from a Leaflet block), unit
// conversion to miles, and the saved scale of each map.

#include "core/link_text.h"
#include "core/map_weather.h"
#include "core/travel_legs.h"

#include <functional>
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

// A map in feet or meters, such as a city map: people walk there, so distances and times are short ones (#264).
bool isTownScale(const MapScale& scale);
// "850 ft" or "260 m", rounded to what a map can tell. For a town scale.
std::string townDistance(const MapScale& scale, double pixels);
// Minutes on foot: 200, 300 or 400 feet a minute (slow, normal, fast), faster or slower when the walking speed was
// changed.
double walkMinutes(double miles, JourneyPace pace = JourneyPace::Normal, const TravelSpeeds& speeds = {});
std::string walkTime(double minutes); // "under a minute", "about 3 min", "about 1 h 10 min"

// The scale from two points that are `distance` units apart. Invalid if the points coincide.
MapScale calibrateScale(const MapPoint& a, const MapPoint& b, double distance, const std::string& unit);

// A ```leaflet block with an image map: `image: [[World Map.png]]`, `scale: 0.5`, `unit: mi`.
struct LeafletMap {
    std::string id;    // `id:` (may be empty)
    std::string image; // link target or path ("World Map.png")
    double scale = 0;  // units per pixel; 0 = not given
    std::string unit;  // "" = not given
    // `marker: type, lat, long, [[Note]]` lines, and `bounds: [[lat0, long0], [lat1, long1]]`.
    struct Marker {
        std::string type;
        double lat = 0, lng = 0;
        std::string link; // note link target ("" = none)
    };
    std::vector<Marker> markers;
    bool hasBounds = false;
    double bounds[4] = {0, 0, 0, 0}; // lat0, long0, lat1, long1
};
// Image pixel of a marker. Image maps put latitude 0 at the bottom edge and increase upwards;
// without `bounds` the plugin's default is [[0, 0], [image height, image width]].
MapPoint leafletMarkerPixel(const LeafletMap& map, const LeafletMap::Marker& marker, double imageW, double imageH);
std::optional<LeafletMap> parseLeafletBlock(const std::string& code);
// Every leaflet block with an image in a note's markdown.
std::vector<LeafletMap> findLeafletMaps(const std::string& markdown);
// The marker (latitude and longitude) at an image pixel: the reverse of leafletMarkerPixel (#448).
LeafletMap::Marker leafletMarkerAt(const LeafletMap& map, MapPoint pixel, double imageW, double imageH);
// "marker: default, 120.5, 300, [[Ravenmoor]]"
std::string leafletMarkerLine(const LeafletMap::Marker& marker);
// The note with the marker lines of the leaflet block showing `image` replaced by `markers` (#448): the new lines go
// where the first marker line was, else at the end of the block. Other lines and blocks are kept as written.
// Unchanged when the note has no such block.
std::string setLeafletMarkers(const std::string& markdown, const std::string& image,
                              const std::vector<LeafletMap::Marker>& markers);

// A route saved in a vault note, inside a ```dnd-route block:
//   name: Pass to Ravenmoor
//   map: Maps/Sagar.png
//   color: #d4a24c
//   points: 100,100; 500,150.5; 700,500
//   stops: ; Ravenmoor;        (a place name per point, "" = none; optional)
//   legs: road foot; forest mounted   (terrain and travel mode per leg; optional)
struct SavedRoute {
    std::string name;
    std::string map;   // vault-relative image path
    std::string color; // "#rrggbb", "" = default
    std::vector<MapPoint> points;
    std::vector<std::string> stops; // empty, or one per point
    std::vector<RouteLeg> legs;     // empty, or one per leg (points - 1)
    // A journey in progress along the route (Journey mode):
    //   journey: day=3 miles=54.5 pace=normal hours=8 ships=0
    //   journey-log: Day 1: Set out from Oakvale
    bool journey = false;
    int journeyDay = 1;
    double journeyMiles = 0; // distance covered so far
    JourneyOptions journeyOptions;
    std::vector<std::string> journeyLog;
};
std::string serializeRouteBlock(const SavedRoute& route);
std::optional<SavedRoute> parseRouteBlock(const std::string& code);
// The first ```dnd-route block in a note's markdown.
std::optional<SavedRoute> findRouteBlock(const std::string& markdown);
// The whole note: frontmatter (tags, map link), title, the map embedded, a table of legs (terrain,
// travel mode, and miles and hours when the scale is known; on a town scale only the distance and minutes on foot),
// the places it stops at by name, and the route block.
std::string routeNoteText(const SavedRoute& route, const MapScale& scale, const TravelSpeeds& speeds = {});
// A route's note after the stops in its block were renamed: the table and the list of stops call them by their new
// names too. `was`: the note before that.
std::string renameRouteStops(const std::string& was, const std::string& now);

// Named places marked on a map, kept in one note per map inside a ```dnd-map block:
//   map: Maps/Sagar.png
//   place: Ravenmoor | 512.0,300.0 | Ravenmoor      (name | x,y | linked note, optional)
//   place: The Anchor | 90.0,40.0 | | 3 hidden      (its number, and that players don't see it; optional)
//   place: Saltmere | 70.0,80.0 | | | Maps/Saltmere.png   (its own city map, when it's picked by hand; optional)
//   place: Mill | 9.0,8.0 | | | | W/Campaigns/C/DnD Toolbox/Battle maps/Mill.json   (its battle maps, optional)
//   players: Maps/Sagar (players).png                (the picture without what's hidden, optional)
//   town: Port Saltmere                              (the note of the town a city map is of, optional)
//   id: k7m2q9x4 | Ravenmoor                         (the ID of a note named above, optional)
//   scale: 0.25 mi                                   (distance a pixel covers, optional)
//   terrain-cell: 32                                 (painted terrain grid, optional)
//   terrain: 4 ..FFFMM                               (row index, then a code per cell)
struct MapPlace {
    std::string name;
    MapPoint at;
    std::string note;    // wiki link target ("" = none)
    int number = 0;      // of a building of a city map (#263), 0 for none
    bool hidden = false; // players' pictures and handouts leave it out
    std::string city =
        {}; // the city map to open (#263): its picture, or its .worldmap while it has none; "" by the note
    std::vector<std::string> battles = {}; // its battle maps, one for each campaign (building_maps.h, #264)
};
// A picture of the same city map in another look (#264): "winter-night". cityLooks() has them all.
struct LookPicture {
    std::string look, image; // vault-relative
    std::string players;     // the one to show to players, "" for the same
};
struct CityLook {
    const char *key, *name, *file; // in files, in lists, and at the end of a picture's name
    Weather weather;
    bool night;
};
const std::vector<CityLook>& cityLooks();
const CityLook* cityLook(const std::string& key); // nullptr for one that isn't known
// What players may see of a map shown in a look (nullptr: the plain one). When something is hidden from them it's never
// the DM's picture: without one of theirs in that look it's their plain one.
std::string playersPicture(const std::string& image, const std::string& players, const LookPicture* look);

struct MapPlaces {
    std::string map; // vault-relative image path
    std::vector<MapPlace> places;
    TerrainGrid terrain;
    bool hideNames = false;   // the map has names printed on it: dots only, the name on hover (#484). "names: hidden"
    MapScale scale = {};      // of a map made in the app (#260)
    std::string players = {}; // the picture to show to players, "" for the same (#263)
    std::string town = {};    // whose city map it is: the title of a note
    NoteIds noteIds = {};     // of the notes above, to find them by when they're renamed
    std::vector<LookPicture> looks = {}; // in the order of cityLooks()
};
std::string serializeMapBlock(const MapPlaces& places);
std::optional<MapPlaces> parseMapBlock(const std::string& code);
std::optional<MapPlaces> findMapBlock(const std::string& markdown);
// The note with its ```dnd-map block's content replaced (#448); everything else kept. Unchanged without a block.
std::string setMapBlock(const std::string& markdown, const MapPlaces& places);
// Its numbered buildings as a list under a heading (#263). In a note there is already, only the list's own lines
// change; anything else written there stays.
inline constexpr const char* kNumbersHeading = "Numbered buildings";
inline constexpr const char* kPlacesHeading = "Places";
// A list of the app's under a "## " heading: its own lines (`ours`) are replaced by `fresh`, anything else under the
// heading stays. Without the heading it's added, before the map's block; it goes when nothing is left under it.
std::string setNoteList(const std::string& markdown, const std::string& name, const std::vector<std::string>& fresh,
                        const std::function<bool(const std::string&)>& ours);
std::string setNumberedList(const std::string& markdown, const std::vector<MapPlace>& places);
inline constexpr const char* kHiddenMark = "(hidden from players)"; // ends its line; playerSafeText leaves it out
// The map's note brought up to date: its block and its two lists. What the user wrote in it stays, also under the
// lists' headings. In a note that isn't the app's own the places are only listed when it has the heading.
std::string updateMapNote(const std::string& markdown, const MapPlaces& places);
// A town's city map, picked by hand on a Leaflet marker (#263): a property of the town's note, since the leaflet block
// has no room for it. The picture's path, "" for none.
std::string pickedCityMap(const std::string& townNote);
std::string setPickedCityMap(const std::string& townNote, const std::string& picture);
// The map note: frontmatter (tags), the map embedded, a list of its places and the block.
std::string mapNoteText(const MapPlaces& places);
// What a map's new note is called, without .md: "Map - Harbor", so it never takes the name of the town's own (#560).
std::string mapNoteName(const std::string& picture);

// Saved scales, one map per line: "<image path>\t<units per pixel>\t<unit>".
std::map<std::string, MapScale> parseMapScales(std::istream& in);
std::string serializeMapScales(const std::map<std::string, MapScale>& scales);

} // namespace dnd
