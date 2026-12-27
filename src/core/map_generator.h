#pragma once

// The battle map generator (#505): a seeded map kept as data (tiles, rooms, doors), so it can be edited and drawn
// again, with walls and doors for line of sight. The same seed and options make the same map on every computer.

#include "core/battle_map.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace dnd {

enum class MapType { Dungeon, Cave, Tavern, Forest, Temple, Castle, Sewer, Ship };
inline constexpr int kMapTypeCount = 8;
const char* mapTypeName(MapType type); // "Dungeon", "Tavern / house"...
const char* mapTypeKey(MapType type);  // "dungeon", "tavern"... (saved)
std::optional<MapType> mapTypeFromKey(const std::string& key);

struct MapSizePreset {
    const char* name;
    int width, height, rooms;
};
inline constexpr MapSizePreset kMapSizes[] = {{"Small", 20, 20, 6}, {"Medium", 35, 35, 12}, {"Large", 50, 50, 20}};
inline constexpr int kMapMinSide = 10, kMapMaxSide = 100, kMapMaxRooms = 60;

struct GenOptions {
    MapType type = MapType::Dungeon;
    std::uint32_t seed = 1;
    int width = 35, height = 35, rooms = 12; // squares; clamped by generateMap
    int density = 1;                         // furniture (#518): 0 sparse, 1 furnished, 2 cluttered
};

// What a cell is: rock is solid; the rest can be walked (water is shallow enough to wade, #506).
enum GenTile : std::uint8_t { kRock = 0, kFloor = 1, kWater = 2, kGround = 3, kWood = 4, kPath = 5 };

// Something standing on the map (#506): a tree, a pillar, a table... Its effects in play (#519): `blocks` stops
// movement (a player can't put their token on it), `sight` stops line of sight (its box gets walls), `difficult` is
// difficult terrain (hatched on the DM's map). New pieces take their kind's defaults (furnitureKind; older kinds:
// sight as blocks, rubble difficult).
struct GenProp {
    std::string kind; // tree, bush, pillar, altar, statue, table, bed, bar, hearth, barrel, crate, rubble, rail,
                      // wagon, mast, hatch, fire, tent, well, boulder
    double x = 0, y = 0, w = 1, h = 1; // its box, in squares (already turned)
    bool blocks = false;
    int rot = 0; // quarter turns clockwise (#517), for the catalog's pieces
    bool sight = false, difficult = false;
};

// A type's default light (#506): 2 dark (dungeon, cave, sewer, mine), 1 dim (temple), 0 daylight.
int generatedAmbient(MapType type);

struct GenRoom {
    int x = 0, y = 0, w = 0, h = 0; // its box, in squares
    double labelX = 0, labelY = 0;  // where its number goes
    std::string name;               // "" = just the number
    std::string key;                // what's in it (#509): a short note, editable
    // Its monsters (#509): bestiary keys ("Goblin|XMM") and how many, for Add to encounter.
    std::vector<std::pair<std::string, int>> monsters;
};

// A cell edge, in squares from the map's corner: (x, y) to (x + 1, y) or (x, y + 1).
struct GenEdge {
    int x1 = 0, y1 = 0, x2 = 0, y2 = 0;
    bool operator==(const GenEdge& o) const { return x1 == o.x1 && y1 == o.y1 && x2 == o.x2 && y2 == o.y2; }
};

struct GeneratedMap {
    GenOptions options;
    int width = 0, height = 0;
    std::vector<std::uint8_t> tiles; // GenTile, row by row
    std::vector<int> region;         // per cell: a room's number (1...), 0 a corridor, -1 rock
    std::vector<GenRoom> rooms;      // room n is rooms[n - 1], numbered from the way in
    std::vector<MapDoor> doors;      // on cell edges
    std::vector<GenEdge> openings;   // ways through with no door (archways)
    std::vector<MapWall> walls;      // worked out by rebuildWalls
    std::vector<GenProp> props;      // #506
    std::vector<MapLight> lights;    // braziers, hearths, campfires (#506)
    std::vector<MapWall> extraWalls; // drawn by hand on it (#508), kept through edits
    std::string variant;             // "sewer" or "mine", "ship" or "camp"; "" for the other types
    std::string kind;                // a tavern's (#531): "dive", "fine", "roadside", "lively" or "" (plain); a ship's
                                     // (#511): "boat", "ship" or "galleon", with " at sea" when there's no quay
    std::string look = "ink";        // how it's drawn (#507)

    std::uint8_t tile(int x, int y) const {
        return x < 0 || y < 0 || x >= width || y >= height
                   ? static_cast<std::uint8_t>(kRock)
                   : tiles[static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)];
    }
    int regionAt(int x, int y) const {
        return x < 0 || y < 0 || x >= width || y >= height
                   ? -1
                   : region[static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
                            static_cast<std::size_t>(x)];
    }
};

// A ship's parts (#511), in squares; its bow is on the right. The raised decks over the cabins are drawn above the
// ship, as an inn's upstairs is drawn beside it.
struct ShipPlan {
    int masts = 1;                          // a boat, a ship or a galleon
    int x = 0, y = 0, length = 0, beam = 0; // the main deck, end to end with what's under the raised ones
    int aft = 0, fore = 0;                  // how much of it is under the stern deck and the foredeck
    int gallery = 0;                        // how far the stern windows stand out behind it
    int inset = 0;                          // the raised decks' top row
    bool quay = false;
    int plank = 0; // the gangplank's column
    // Whether a square is deck: the main one, the stern deck or the foredeck where they're drawn.
    bool deck(int sx, int sy) const;
    bool sternDeck(int sx, int sy) const;
    bool foredeck(int sx, int sy) const;
    // Whether a point is on the ship as drawn, with its curved bow, or on a raised deck.
    bool covers(double px, double py) const;
};
// Nothing for other maps, and for ships from before they had one.
std::optional<ShipPlan> shipPlan(const GeneratedMap& map);

// A new map from the options: the type's layout, rooms numbered from the way in, walls worked out.
GeneratedMap generateMap(const GenOptions& options);
// The walls: every edge between rock and the rest, and between a room and anything else, but for doors and openings,
// joined into long lines; then the sides of props that block.
void rebuildWalls(GeneratedMap& map);

// Editing (#508). Rooms are numbered 1...; a change keeps the walls worked out.
// A new room on rock (its box must be on the map and clear of other rooms and corridors); its number, or 0.
int addGeneratedRoom(GeneratedMap& map, int x, int y, int w, int h);
// Takes a room away (back to rock) with its doors and things; the rooms after it move down a number.
bool deleteGeneratedRoom(GeneratedMap& map, int number);
// Moves a room by (dx, dy) onto rock, its things and lights along; its doors and openings stay behind (gone).
bool moveGeneratedRoom(GeneratedMap& map, int number, int dx, int dy);
// New things in a room (furniture, pillars, a brazier) from `seed`; its name and key stay.
bool rerollGeneratedRoom(GeneratedMap& map, int number, std::uint32_t seed);
// The Walls tool's doors and walls on a generated map: doors on cell edges become its doors; a generated wall that
// was taken away becomes an opening; walls drawn by hand are kept as extra walls.
void applyWallEdits(GeneratedMap& map, const std::vector<MapWall>& walls, const std::vector<MapDoor>& doors);
// The room whose cells include (x, y), or 0.
int generatedRoomAt(const GeneratedMap& map, int x, int y);
// Sets a piece's sight and difficult to its kind's defaults (blocks stays as placed).
void setDefaultEffects(GenProp& prop);
// Whether square (x, y) is under a piece that blocks movement.
bool generatedCellBlocked(const GeneratedMap& map, int x, int y);

// Furniture by hand (#520), in squares; each rebuilds the walls. The piece under a point (the last drawn), or -1.
int generatedPropAt(const GeneratedMap& map, double x, double y);
// A catalog piece with its top-left square at (x, y), turned `rot` quarter turns, with its kind's effects: its index,
// or -1 where it doesn't fit (every square open ground, inside the map).
int placeGeneratedProp(GeneratedMap& map, const std::string& kind, int x, int y, int rot);
// Moves piece `i` by whole squares / turns it a quarter clockwise about its top-left; false (unchanged) where it
// wouldn't fit.
bool moveGeneratedProp(GeneratedMap& map, int i, int dx, int dy);
bool turnGeneratedProp(GeneratedMap& map, int i);
bool deleteGeneratedProp(GeneratedMap& map, int i);

std::string generatedMapJson(const GeneratedMap& map);
std::optional<GeneratedMap> generatedMapFromJson(const std::string& text);

// The picture, RGBA, `px` pixels a square (doors are left as gaps with posts: the app and pages draw them, open or
// shut; secret doors are drawn as wall).
std::vector<std::uint8_t> renderGeneratedMap(const GeneratedMap& map, int px);
// A PNG file's bytes from RGBA pixels ("" when it can't be made).
std::string encodePng(const std::vector<std::uint8_t>& rgba, int width, int height);

} // namespace dnd
