#pragma once

// The map maker's own file (#260): everything needed to go on painting a world map, in "<name>.worldmap" beside the
// published picture and note. A line of JSON, then a small preview and the painted data, both compressed.

#include "core/city_lights.h"
#include "core/map_labels.h"
#include "core/map_layers.h"
#include "core/map_names.h"
#include "core/map_route.h"
#include "core/map_stamps.h"
#include "core/world_paint.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace dnd {

inline constexpr const char* kWorldMapExtension = ".worldmap";
// The file's own version, in its first line. Raise it whenever maps get something that a build without it would leave
// out: that build then shows the map and never saves over it (#561). 2: thin terrains, line coasts and glowing labels.
inline constexpr int kWorldMapVersion = 2;
// Where the JSON of a map file starts, after the line with its version. 0 when it isn't one.
std::size_t worldMapHeadAt(const std::string& bytes, int* version = nullptr);

// A picture to trace over. It never shows in the finished map.
struct MapGuide {
    std::string image;          // file name beside the map ("" = none)
    double x = 0, y = 0, w = 0; // its corner and width in map pixels; its own shape gives the height
    double opacity = 0.4;
    bool visible = true;
};

struct MapPreview { // RGB
    int width = 0, height = 0;
    std::vector<std::uint8_t> rgb;
};

// A larger map of a part of this one (map_part.h): where it is, its file and its note.
struct MapPart {
    double x = 0, y = 0, w = 0, h = 0;
    std::string map, note;
};

struct WorldMapFile {
    std::string name;
    MapScale scale; // invalid until it's given
    MapGuide guide;
    std::string image, note;        // vault-relative, once published
    std::string playersImage;       // the picture without what's hidden from players (#263); "" as long as nothing is
    CityLights lights;              // of a city map (#264)
    std::vector<LookPicture> looks; // that it's published in besides the plain one, with their pictures
    std::string town;               // of a city map: the note of its town
    double townFeet = 0; // how wide the world map said it is when its scale was set (city_scale.h); 0: not known
    std::string partOf;  // the file of the map it's a part of, "" for none (#264)
    std::vector<MapPart> parts;
    NoteIds noteIds;    // of the notes its labels, stamps and regions link to, by the name they have there
    TerrainGrid filled; // the travel terrain the last publish filled in, to tell it from what was painted by hand
    MapPreview preview;
    WorldPaint paint;
    std::vector<MapStamp> stamps; // (#261)
    MapBorder border;
    LayerView view; // what's hidden or locked in the editor (#546)
    std::vector<MapLabel> labels;
    std::vector<MapPlace> placed; // what the linked labels made in the note when it was last published
    bool newer = false; // made by a newer version, with things this one doesn't know: saving it would lose them (#561)
};

// The names of the notes it links to, each once.
std::vector<std::string> linkedNotes(const WorldMapFile& map);

std::string serializeWorldMap(const WorldMapFile& map);
// nullopt for anything damaged or cut short. With `headOnly`, `paint` has its size and settings but no data, and only
// the towns' stamps and the labels with a note are there: quick, for a list of maps.
std::optional<WorldMapFile> parseWorldMap(const std::string& bytes, bool headOnly = false);

// The sizes a new map can have.
enum class MapSize { Small, Medium, Large };
enum class MapShape { Wide, Square, Tall };
std::pair<int, int> worldMapPixels(MapSize size, MapShape shape);

// A city map (#263): how many pixels 1.5 feet are, the unit its buildings are drawn in. 0 without a scale.
double townUnit(const MapScale& scale);

// The travel terrain a painted ground counts as.
Terrain travelTerrain(Ground ground);
// The travel terrain of the whole map, on cells `cell` pixels wide.
TerrainGrid travelTerrainGrid(const WorldPaint& map, int cell);
TerrainGrid travelTerrainGrid(const WorldMapFile& map, int cell); // with what stands on it
// `fresh` laid into a map's grid: where nothing is painted, or what stands there is what the last publish put there
// (`filled`). What was painted by hand stays.
TerrainGrid mergeTravelTerrain(const TerrainGrid& now, const TerrainGrid& filled, const TerrainGrid& fresh);

// A PNG file of RGBA pixels, without the alpha.
std::string encodeMapPng(const std::vector<std::uint8_t>& rgba, int width, int height);
stamps::Model::Picture decodePng(const std::string& bytes); // RGBA; 0 x 0 when it can't be read

} // namespace dnd
