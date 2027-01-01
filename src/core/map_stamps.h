#pragma once

// Stamps placed on a world map (#261): what the file keeps of each, their order, finding the one under the mouse,
// scattering many at once, and undo together with the painting.

#include "core/map_route.h"
#include "core/stamps.h"
#include "core/world_paint.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace dnd {

inline constexpr int kLowestLayer = 1, kHighestLayer = 20, kUsualLayer = 10;
inline constexpr double kSmallestStamp = 0.15, kLargestStamp = 12;
inline constexpr double kFaintestStamp = 0.05;
inline constexpr const char* kOwnStamp = "own:"; // then the file's name in the vault's Stamps folder

struct MapStamp {
    std::string id;
    int variant = 0;
    double x = 0, y = 0; // its middle, in map pixels; of a building on a city map, where it stands
    double size = 1;     // map pixels for one unit of its drawing (most are about 100 units wide)
    double turn = 0;     // radians, clockwise; a building is turned on the ground, not its picture
    bool flip = false;   // left and right change places, before it's turned
    std::uint32_t color = 0;
    int layer = kUsualLayer;
    bool ownColors = false;        // a picture of the user's that isn't turned sepia on an ink map
    double wide = 100, tall = 100; // of its drawing, in units
    double midX = 0, midY = 0;     // from (x, y) to the middle of its drawing, in units: 0 but for buildings (#263)
    std::string text, font;        // on a banner or a scroll (map_labels.h)
    std::optional<std::uint32_t> textColor;
    // Of a building of a city map (map_names.h).
    std::string name, note;
    bool showName = false;            // written by it
    int number = 0;                   // from 1; 0 for none
    bool hidden = false;              // players don't see its name and number
    int columns = 1;                  // of a list of the numbers
    std::vector<std::string> battles; // its battle maps, one for each campaign (building_maps.h)
    enum class Windows { AsMap, Dark, Lit } windows = Windows::AsMap; // at night (#264)
    double opacity = 1;                                               // of it and its shadow (#547)
    // Usual: the shade a model has at its foot; drawings and the user's pictures have none.
    enum class Shadow { Usual, None, Soft, Long } shadow = Shadow::Usual;
    std::uint32_t lantern = 0; // not saved: the light at its doors, 0 for none (city_lights.h)
    std::string city;          // of a town on a world map: its city map, picked by hand (MapPlace::city)

    bool own() const { return id.rfind(kOwnStamp, 0) == 0; }
    // A building for city maps, a solid model that's turned to face its street (stamp_city.h). "city" is a world stamp.
    bool building() const { return id.size() > 4 && id.rfind("city", 0) == 0; }
    double foot() const { return building() ? y : y + tall / 2 * size; }
    bool operator==(const MapStamp& o) const;
};

// The drawing with this id, or nullptr.
const stamps::Stamp* findStamp(const std::string& id);
struct StampGroup {
    const char* name;
    std::vector<const stamps::Stamp*> all;
};
const std::vector<StampGroup>& stampGroups();          // as the list shows them
const std::vector<StampGroup>& buildingGroups();       // of city maps (#263)
const std::vector<const stamps::Stamp*>& lightKinds(); // street lights (#264)
int usualLayer(const std::string& id);                 // what lies flat goes under what stands
// Buildings are drawn anew for every direction they face, in so many steps around.
inline constexpr int kTurnSteps = 120;
int turnStep(double turn);
void measureBuilding(MapStamp& s, bool above); // its drawing's size and middle, for how it's turned
// As large as a picture of it came out, rounded to pixels. `corner`: its top left from where a building stands, when
// the picture isn't the usual one.
using PictureCorner = std::optional<std::pair<double, double>>;
void fitPicture(MapStamp& s, double wide, double tall, const PictureCorner& corner = {});
enum class StampHome { Land, Sea, Anywhere };
StampHome stampHome(const std::string& id);

// From the back to the front: by layer, then the lower one on the map in front.
std::vector<std::size_t> stampOrder(const std::vector<MapStamp>& all);

// A place on the map as a place in the stamp's drawing (0 to `wide`, 0 to `tall`), and back.
std::pair<double, double> toDrawing(const MapStamp& s, double x, double y);
std::pair<double, double> toMap(const MapStamp& s, double u, double v);

// Where a shadow of its own falls (#547): the corners of its picture on the map, from the top left around. That picture
// has `room` units around the stamp's, which `s` is as large as. The light is the one the models are drawn in.
std::array<std::pair<double, double>, 4> shadowCorners(const MapStamp& s, double room, bool above);

struct StampBox {
    double x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    bool touches(const StampBox& o) const { return x0 < o.x1 && o.x0 < x1 && y0 < o.y1 && o.y0 < y1; }
    double midX() const { return (x0 + x1) / 2; }
    double midY() const { return (y0 + y1) / 2; }
};
StampBox stampBox(const MapStamp& s);    // around it, turned as it is
double shadeRoom(const std::string& id); // how much a building's picture has around it for its shade, in its own units
StampBox solidBox(const MapStamp& s);    // the same without the room for a building's shade
StampBox solidBox(const std::vector<MapStamp>& all, const std::vector<std::size_t>& which);

// The layer just over (or under) everything the chosen ones touch.
int layerPast(const std::vector<MapStamp>& all, const std::vector<std::size_t>& which, bool over);

// Resized or turned around a place, as a group. `corner`: on the ground of a city map seen at a corner.
void growStamp(MapStamp& s, double by, double aroundX, double aroundY);
void turnStamp(MapStamp& s, double by, double aroundX, double aroundY, bool corner = false);
void flipStamp(MapStamp& s, double aroundX); // left and right change places

struct ScatterBrush {
    double radius = 160;    // in map pixels
    double spacing = 0.6;   // from one to the next, in their own widths
    double sizeVary = 0.25; // up to this much larger or smaller
    bool flips = true;
    bool keepHome = true; // land stamps on land, sea stamps on the sea
};
// One dab: new stamps like those in `mix` (for each kind, its variants), clear of the ones of the same kinds that are
// there. `seed` moves on.
std::vector<MapStamp> scatterStamps(const WorldPaint& map, const std::vector<MapStamp>& there,
                                    const std::vector<std::vector<MapStamp>>& mix, const ScatterBrush& brush, double x,
                                    double y, std::uint32_t& seed);

// The ground under mountains, hills and trees, for the route window. Never the sea.
void stampTravelTerrain(TerrainGrid& grid, const std::vector<MapStamp>& all);
// Under roads it's road, along rivers water (#262).
void pathTravelTerrain(TerrainGrid& grid, const std::vector<MapPath>& paths);

struct MapBorder {
    int style = -1; // none, or one of stamps::kBorders
    std::uint32_t color = 0x4a3426;
};
std::uint32_t borderColor(int style); // to begin with

struct MapLabel;
// Undo for the painting, its paths, the stamps and the labels, in the order they were done.
class MapUndo {
public:
    MapUndo();
    ~MapUndo();
    MapUndo(MapUndo&&) noexcept;
    MapUndo& operator=(MapUndo&&) noexcept;
    void begin(const WorldPaint& map) { paint_.begin(map); }
    bool end(const WorldPaint& map);
    void stamps(std::vector<MapStamp> before); // they were changed
    void labels(std::vector<MapLabel> before);
    void paths(std::vector<MapPath> before, std::vector<MapRegion> regions); // those in the painting (#262)
    void together(std::vector<MapStamp> stamps, std::vector<MapPath> paths, std::vector<MapRegion> regions); // one step
    PaintRect undo(WorldPaint& map, std::vector<MapStamp>& all, std::vector<MapLabel>& labels);
    PaintRect redo(WorldPaint& map, std::vector<MapStamp>& all, std::vector<MapLabel>& labels);
    bool canUndo() const { return !done_.empty(); }
    bool canRedo() const { return !undone_.empty(); }
    static constexpr std::size_t kMaxStamps = 500000; // kept in all the steps together

private:
    struct Step;
    void add(Step step);
    PaintRect go(WorldPaint& map, std::vector<MapStamp>& all, std::vector<MapLabel>& labels, bool back);
    PaintUndo paint_;
    std::vector<Step> done_, undone_; // a vector may hold a type that is defined later, a deque may not
};

} // namespace dnd
