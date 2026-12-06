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
};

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
    // Reveals (or hides) the cells within `radius` cells of (col, row); true when something changed.
    bool brush(int col, int row, int radius, bool reveal);

    // The cell under an image point, and a cell's top-left corner in image pixels.
    std::pair<int, int> cellAt(double x, double y) const;
    std::pair<double, double> cellOrigin(int col, int row) const;
    MapToken* token(const std::string& name);
};

std::string battleMapToJson(const BattleMap& map);
std::optional<BattleMap> battleMapFromJson(const std::string& json);

// Distance in feet between two cells (5 ft cells): every diagonal counts 5 ft, or with
// `alternateDiagonals` every second diagonal counts 10 ft.
int gridDistanceFeet(int col1, int row1, int col2, int row2, bool alternateDiagonals);

// The cell size from a drag across `cells` cells (the larger of the two directions), at least 4 px.
double cellFromDrag(double dx, double dy, int cells);

// A Universal VTT map (.dd2vtt from Dungeondraft, .uvtt): its picture and where its grid lies (#335). Walls,
// doors and lights are left for when the battle map has dynamic lighting.
struct UniversalVttMap {
    std::string image;     // the picture's bytes
    std::string extension; // "png", "webp" or "jpg", from the bytes
    double cell = 0;       // pixels per grid cell
    double offsetX = 0, offsetY = 0;
    int cols = 0, rows = 0;
};
bool isUniversalVttFile(const std::string& path); // by extension: .dd2vtt, .uvtt, .df2vtt
std::optional<UniversalVttMap> parseUniversalVtt(const std::string& json, std::string* error = nullptr);
// Reads a Universal VTT file, writes its picture to `imagesDir`/<name>.<extension> and returns the map with the
// grid set (no tokens yet).
std::optional<BattleMap> importUniversalVtt(const std::string& file, const std::string& imagesDir,
                                            const std::string& name, std::string* error = nullptr);

} // namespace dnd
