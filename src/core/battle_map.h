#pragma once

// A tactical battle map: any image with a grid aligned over it (5 ft cells), tokens for the encounter's
// combatants and measuring. Saved with the campaign as "DnD Toolbox/Battle maps/<name>.json".

#include <optional>
#include <set>
#include <string>
#include <vector>

namespace dnd {

struct MapToken {
    std::string name; // the combatant's name ("Goblin 2")
    int col = 0, row = 0;
    // A light it carries (#503): "Torch", "Lantern"..., or "" for none; its bright and dim radii in feet.
    std::string light;
    int lightBright = 0, lightDim = 0;
    // A free token (#515): not in initiative (an NPC, a statue, a marker), placed on the Maps or Encounter page.
    struct Free {
        std::string color = "#c0392b"; // its circle, "#rrggbb"
        std::string picture;           // an image from the vault drawn in it, "" for the color and initial
        int size = 1;                  // squares a side: 1 Medium, 2 Large, 3 Huge, 4 Gargantuan
        bool hidden = false;           // hidden from players until shown
    };
    std::optional<Free> free; // set for a free token
};

// Walls, doors and lights (#501), in grid squares from the grid's origin (the corner at offsetX, offsetY): a wall
// along the top of the first square is (0,0)-(1,0). The same units as Universal VTT files, so they stay put whatever
// the picture's size.
struct MapWall {
    double x1 = 0, y1 = 0, x2 = 0, y2 = 0;
};
struct MapDoor {
    double x1 = 0, y1 = 0, x2 = 0, y2 = 0;
    bool open = false;
    bool locked = false; // players can't open it (#504)
    bool secret = false; // looks like wall to players until revealed (secret false)
};
struct MapLight {
    double x = 0, y = 0; // its center, in squares
    std::string kind;    // "Torch", "Lantern"... (kMapLightKinds), or the user's own
    int bright = 20;     // radius of bright light, in feet
    int dim = 20;        // dim light beyond it, in feet
    bool on = true;
};
// The light kinds the Walls tool offers, with their bright and dim radii in feet (PHB).
struct MapLightKind {
    const char* name;
    int bright, dim;
};
extern const MapLightKind kMapLightKinds[];
extern const int kMapLightKindCount;

struct BattleMap {
    std::string name;
    std::string image;  // absolute path of the picture
    double cell = 50;   // a cell's size in image pixels
    double offsetX = 0; // where the grid starts, in image pixels (0 <= offset < cell)
    double offsetY = 0;
    bool alternateDiagonals = false; // the optional 5/10/5 rule instead of every diagonal 5 ft
    std::vector<MapToken> tokens;
    // Fog of war: while on, only the revealed cells show to players.
    bool fog = false;
    std::set<std::pair<int, int>> revealed;
    bool visible(int col, int row) const { return !fog || revealed.count({col, row}) > 0; }
    std::vector<MapWall> walls; // #501
    std::vector<MapDoor> doors;
    std::vector<MapLight> lights;
    // Line of sight (#503): with it on, players see only what their tokens can see; the light everywhere else.
    bool sight = false;
    int ambient = 0; // 0 bright (daylight), 1 dim, 2 dark
    // What the party has seen (#504): it stays on players' maps, darker when out of sight.
    std::set<std::pair<int, int>> explored;
    // A generated map's data (#505, core/map_generator.h, as JSON): "" for a picture brought in.
    std::string generated;
    // Whether players know a cell: with line of sight, explored or revealed by the DM; else not under the fog.
    bool known(int col, int row) const {
        return sight ? explored.count({col, row}) > 0 || revealed.count({col, row}) > 0 : visible(col, row);
    }
    // Reveals (or hides) the cells within `radius` cells of (col, row); true when something changed.
    bool brush(int col, int row, int radius, bool reveal);

    // The cell under an image point, and a cell's top-left corner in image pixels.
    std::pair<int, int> cellAt(double x, double y) const;
    std::pair<double, double> cellOrigin(int col, int row) const;
    MapToken* token(const std::string& name);
    // Grid squares <-> image pixels (for walls, doors and lights).
    std::pair<double, double> toPixels(double gx, double gy) const {
        return {offsetX + gx * cell, offsetY + gy * cell};
    }
    std::pair<double, double> toGrid(double px, double py) const;
};

// Distance from a point to a segment (any units).
double distanceToSegment(double px, double py, double x1, double y1, double x2, double y2);
// What's under a point (in squares) within `tolerance` squares: the nearest wall, door or light's index, or -1.
int wallAt(const BattleMap& map, double gx, double gy, double tolerance);
int doorAt(const BattleMap& map, double gx, double gy, double tolerance);
int lightAt(const BattleMap& map, double gx, double gy, double tolerance);
// A door laid along a wall cuts that part out of it (so the wall doesn't block sight when the door is open).
// True when a wall was cut.
bool cutWallsUnder(BattleMap& map, double x1, double y1, double x2, double y2);
// A point snapped to the nearest grid corner, or to the nearest half square with `half`.
std::pair<double, double> snapToGrid(double gx, double gy, bool half = false);

std::string battleMapToJson(const BattleMap& map);
std::optional<BattleMap> battleMapFromJson(const std::string& json);

// Distance in feet between two cells (5 ft cells): every diagonal counts 5 ft, or with
// `alternateDiagonals` every second diagonal counts 10 ft.
int gridDistanceFeet(int col1, int row1, int col2, int row2, bool alternateDiagonals);

// The cell size from a drag across `cells` cells (the larger of the two directions), at least 4 px.
double cellFromDrag(double dx, double dy, int cells);

// A Universal VTT map (.dd2vtt from Dungeondraft and Ink and Torch, .uvtt): its picture, where its grid lies (#335),
// and its walls, doors and lights (#502), in the battle map's grid squares.
struct UniversalVttMap {
    std::string image;     // the picture's bytes
    std::string extension; // "png", "webp" or "jpg", from the bytes
    double cell = 0;       // pixels per grid cell
    double offsetX = 0, offsetY = 0;
    int cols = 0, rows = 0;
    std::vector<MapWall> walls; // line_of_sight and objects_line_of_sight, a wall per segment
    std::vector<MapDoor> doors; // portals
    std::vector<MapLight> lights;
};
bool isUniversalVttFile(const std::string& path); // by extension: .dd2vtt, .uvtt, .df2vtt
std::optional<UniversalVttMap> parseUniversalVtt(const std::string& json, std::string* error = nullptr);
// A battle map as a Universal VTT file (format 0.3, as Dungeondraft writes it): the picture (`imageBytes`, a PNG, WebP
// or JPEG of `width` x `height` pixels), the grid, walls, doors and lights (#502). A secret door goes out as a plain
// closed door: other VTTs have no secret doors in the format.
std::string universalVttJson(const BattleMap& map, int width, int height, const std::string& imageBytes);
// Reads a Universal VTT file, writes its picture to `imagesDir`/<name>.<extension> and returns the map with the
// grid set (no tokens yet).
std::optional<BattleMap> importUniversalVtt(const std::string& file, const std::string& imagesDir,
                                            const std::string& name, std::string* error = nullptr);

} // namespace dnd
