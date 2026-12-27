#include "core/map_slab.h"

#include "core/map_furniture.h"
#include "core/own_background.h" // base64Encode
#include "core/pdf.h"            // zlibCompress

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <tuple>
#include <utility>

namespace dnd {

namespace {

constexpr double kFloorTop = 0.5; // floor tiles are half a square high; everything stands on them

void put(std::string& out, std::uint64_t value, int bytes) { // little-endian
    for (int i = 0; i < bytes; ++i) out += static_cast<char>((value >> (8 * i)) & 0xFF);
}

// The ID as .NET keeps it: the first three groups little-endian, the rest as written.
void putGuid(std::string& out, const std::string& id) {
    std::array<std::uint8_t, 16> b{};
    std::size_t n = 0;
    int high = -1;
    for (const char c : id) {
        const int v = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
        if (v < 0) continue;
        if (high < 0)
            high = v;
        else if (n < b.size()) {
            b[n++] = static_cast<std::uint8_t>(high * 16 + v);
            high = -1;
        }
    }
    static constexpr std::array<std::size_t, 16> kOrder = {3, 2, 1, 0, 5, 4, 7, 6, 8, 9, 10, 11, 12, 13, 14, 15};
    for (const std::size_t i : kOrder) out += static_cast<char>(b[i]);
}

std::uint32_t crc32(const std::string& data) {
    std::uint32_t crc = 0xFFFFFFFFu;
    for (const char c : data) {
        crc ^= static_cast<std::uint8_t>(c);
        for (int i = 0; i < 8; ++i) crc = (crc >> 1) ^ (crc & 1u ? 0xEDB88320u : 0u);
    }
    return ~crc;
}

// A steady "random" number for a square, 0-99.
int roll(std::uint32_t seed, int x, int y) {
    std::uint32_t h =
        seed * 2654435761u ^ static_cast<std::uint32_t>(x) * 374761393u ^ static_cast<std::uint32_t>(y) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return static_cast<int>((h ^ (h >> 16)) % 100u);
}

struct PropPiece {
    const char* asset;
    double dx, dy; // from the middle of its box, in squares, unturned
    int turn;      // quarter turns clockwise, so its back is at the top (most of TaleSpire's pieces face up the map)
    double up;     // above the floor
};

// The TaleSpire pieces for a kind of furniture; empty when nothing's like it.
const std::vector<PropPiece>& propPieces(const std::string& kind) {
    static const std::map<std::string, std::vector<PropPiece>> kPieces = {
        {"table", {{"table", 0, 0, 0, 0}}},
        {"roundtable", {{"roundtable", 0, 0, 0, 0}}},
        {"chair", {{"chair", 0, 0, 2, 0}}},
        {"stool", {{"stool", 0, 0, 0, 0}}},
        {"bench", {{"bench", 0, 0, 2, 0}}},
        {"desk", {{"desk", 0, 0, 2, 0}}},
        {"bookshelf", {{"bookshelf", -0.5, -0.26, 2, 0}, {"bookshelf_b", 0.5, -0.26, 2, 0}}},
        {"bookpile", {{"bookpile", 0, 0, 0, 0}}},
        {"lectern", {{"plinth", 0, 0, 2, 0}, {"openbook", 0, 0, 2, 1.1}}},
        {"wardrobe", {{"wardrobe", 0, -0.14, 2, 0}}},
        {"bed", {{"bed", 0, 0, 2, 0}}},
        {"doublebed", {{"doublebed", 0, 0, 2, 0}}},
        {"bunk", {{"bunk", 0, 0, 2, 0}}},
        {"bedroll", {{"bedroll", 0, 0, 2, 0}}},
        {"hammock", {{"hammock", 0, 0, 1, 0}}},
        {"rug", {{"rug", -0.5, 0, 0, 0}, {"rug", 0.5, 0, 0, 0}}},
        {"chest", {{"chest", 0, 0, 2, 0}}},
        {"throne", {{"throne", 0, 0, 2, 0}}},
        {"candelabra", {{"candelabra", 0, 0, 0, 0}}},
        {"stairs", {{"stair", 0, 0.5, 2, 0}, {"stair_block", 0, -0.5, 2, 0}, {"stair", 0, -0.5, 2, 1}}},
        {"oven", {{"fireplace", 0, 0, 2, 0}}},
        {"cauldron", {{"cauldron", 0, 0, 0, 0}}},
        {"shelf", {{"shelf", -0.5, -0.26, 2, 0}, {"shelf_b", 0.5, -0.26, 2, 0}}},
        {"keg", {{"keg", 0, 0, 0, 0}}},
        {"sacks", {{"sack_a", -0.2, 0, 0, 0}, {"sack_b", 0.2, 0, 0, 0}}},
        {"workbench", {{"workbench", 0, 0, 2, 0}}},
        {"anvil", {{"anvil", 0, 0, 0, 0}}},
        {"forge", {{"forge", 0, -0.13, 2, 0}}},
        {"hay", {{"hay", 0, 0, 0, 0}}},
        {"weaponrack", {{"weaponrack", -0.5, -0.25, 2, 0}, {"weaponrack", 0.5, -0.25, 2, 0}}},
        {"armorstand", {{"armorstand", 0, 0, 2, 0}}},
        {"bars", {{"bars", 0, 0, 1, 0}}},
        {"shackles", {{"shackles", 0, 0, 0, 0}}},
        {"torturerack", {{"torturerack", 0, 0, 1, 0}}},
        {"cage", {{"cage", 0, 0, 0, 0}}},
        {"target", {{"target", 0, 0, 2, 0}}},
        {"pew", {{"bench", -0.7, 0, 2, 0}, {"bench", 0.7, 0, 2, 0}}},
        {"coffin", {{"coffin", 0, 0, 0, 0}}},
        {"bonepile", {{"bonepile", 0, 0, 0, 0}}},
        {"font", {{"font", 0, 0, 2, 0}}},
        {"mushrooms", {{"mushrooms", 0, 0, 0, 0}}},
        {"nest", {{"nest", 0, 0, 0, 0}}},
        {"stalagmite", {{"stalagmite", 0, 0, 0, 0}}},
        {"crystals", {{"crystals", 0, 0, 0, 0}}},
        {"webs", {{"webs", 0, 0, 0, 0}}},
        {"logs", {{"logs", -0.45, 0, 0, 0}, {"logs", 0.45, 0, 0, 0}}},
        {"stump", {{"stump", 0, 0, 0, 0}}},
        {"cannon", {{"cannon", 0, 0, 0, 0}}},
        {"cargo",
         {{"bigcrate", -0.5, -0.5, 0, 0},
          {"bigcrate_b", 0.5, -0.5, 0, 0},
          {"softcargo", 0.5, 0.5, 0, 0},
          {"barrel", -0.5, 0.5, 0, 0}}},
        {"minecart", {{"minecart", 0, 0, 0, 0}}},
        {"ropecoil", {{"ropecoil", 0, 0, 0, 0}}},
        // The layouts' own things.
        {"tree", {{"tree", 0, 0, 0, 0}}},
        {"bush", {{"bush", 0, 0, 0, 0}}},
        {"pillar", {{"pillar", 0, 0, 0, 0}}},
        {"statue", {{"statue", 0, 0, 2, 0}}},
        {"hearth", {{"fireplace", 0, 0, 2, 0}}},
        {"brazier", {{"brazier", 0, 0, 0, 0}}},
        {"barrel", {{"barrel", 0, 0, 0, 0}}},
        {"crate", {{"crate", 0, 0, 0, 0}}},
        {"rubble", {{"rubble", 0, 0, 0, 0}}},
        {"fire", {{"campfire", 0, 0, 0, 0}}},
        {"tent", {{"tent", 0, 0, 0, 0}}},
        {"well", {{"well", 0, 0, 0, 0}}},
        {"boulder", {{"boulder", 0, 0, 0, 0}}},
        {"wagon", {{"wagon", 0, 0, 1, 0}}},
        {"mast", {{"mast", 0, 0, 0, 0}, {"mast_top", 0, 0, 0, 2}, {"mast_tip", 0, 0, 0, 4}}},
        {"helm", {{"helm", 0, 0, 0, 0}}},
        {"rowboat", {{"boat_front", 0, -1, 0, 0}, {"boat_back", 0, 1, 0, 0}}},
        {"hatch", {{"hatch", 0, 0, 0, 0}}},
        {"grate", {{"grate", 0, 0, 0, 0}}},
        {"sarcophagus", {{"sarcophagus", 0, 0, 0, 0}}},
        {"ritualcircle", // a ring of candles
         {{"candle", 0, -1.2, 0, 0},
          {"candle", 1.14, -0.37, 0, 0},
          {"candle", 0.7, 0.97, 0, 0},
          {"candle", -0.7, 0.97, 0, 0},
          {"candle", -1.14, -0.37, 0, 0},
          {"openbook", 0, 0, 2, 0}}},
        {"rail", {{"rail", 0, 0, 0, 0}}},
        {"railbend", {{"railbend", 0, 0, 0, 0}}},
        {"puddle", {{"puddle", 0, 0, 0, 0}}},
    };
    static const std::vector<PropPiece> kNone;
    const auto it = kPieces.find(kind);
    return it == kPieces.end() ? kNone : it->second;
}

// What else a kind of room gets in the slab (#511): a few of `hung` on its walls, `floor` along them and `loose`
// anywhere on the floor.
struct RoomDressing {
    std::vector<const char*> hung, floor, loose;
};
const RoomDressing* roomDressing(const std::string& name) {
    static const std::vector<const char*> kPictures = {"painting_sunset", "painting_farm", "painting_camp",
                                                       "mirror_wall"};
    static const RoomDressing kStore = {
        {"rack_empty", "rack_jars"},
        {"crate_stack", "barrels", "sacks_big", "crate_food", "baskets", "crate_small", "bottles", "broom", "barrel"},
        {}};
    static const RoomDressing kGuard = {
        {"sword_shield", "rack_empty"}, {"armorstand", "crate_small", "bucket", "sack_a", "arrows"}, {}};
    static const std::map<std::string, RoomDressing> kRooms = {
        // Taverns.
        {"Common room",
         {{"painting_farm", "sword_shield", "painting_soldier", "painting_sunset"},
          {"barrels", "logs", "crate_stack", "bottles", "broom"},
          {}}},
        {"Bedroom", {kPictures, {"boots", "mirror", "backpack", "bucket", "sack_a", "fabric", "armchair"}, {}}},
        {"Private dining", {{"painting_lord", "painting_sunset", "painting_farm"}, {"candle_tall", "pedestal"}, {}}},
        {"Hallway", {kPictures, {"mop"}, {}}},
        {"Upstairs hallway", {kPictures, {"mop"}, {}}},
        {"Back room", {{"rack_empty", "painting_camp"}, {"crate_stack", "barrels", "bottles", "crate_small"}, {}}},
        {"Bathhouse", {{"mirror_wall"}, {"bucket", "fabric", "mop", "bucket", "mirror"}, {}}},
        {"Cellar", kStore},
        {"Storeroom", kStore},
        // Dungeons and castles.
        {"Guard post", kGuard},
        {"Gatehouse", kGuard},
        {"Armory",
         {{"sword_shield", "sword_shield", "rack_empty"},
          {"weapon_table", "arrows", "crate_small", "armorstand", "arrows"},
          {}}},
        {"Barracks",
         {{"sword_shield", "rack_empty", "painting_soldier"},
          {"boots", "armorstand", "bucket", "backpack", "boots", "sack_a"},
          {}}},
        {"Library",
         {{"painting_lord", "painting_sunset"}, {"armchair", "globe", "bookpile_b", "candle_tall", "bookpile_c"}, {}}},
        {"Throne room", {{"painting_king", "painting_queen", "sword_shield"}, {"candle_tall", "candle_tall"}, {}}},
        {"Great hall", {{"painting_king", "painting_queen", "painting_soldier"}, {"barrels", "candle_tall"}, {}}},
        {"Lord's chamber",
         {{"painting_lord", "mirror_wall", "painting_sunset"}, {"armchair", "globe", "fabric", "bookpile_b"}, {}}},
        {"Castle chapel", {{"painting_sunset"}, {"candle_tall", "pedestal", "candle_tall"}, {}}},
        {"Prison",
         {{"wall_cuffs", "wall_cuffs"}, {"skeleton_seated", "straw_bed", "bucket"}, {"skeleton", "bonepile"}}},
        {"Torture chamber",
         {{"wall_cuffs", "wall_cuffs"}, {"iron_maiden", "spiked_stool", "bucket"}, {"stocks", "skulls"}}},
        {"Treasury",
         {{"painting_king", "sword_shield"},
          {"gold_chest", "treasure_big", "crate_small", "gold_chest"},
          {"treasure"}}},
        // Temples.
        {"Narthex", {{"marble_banner", "marble_emblem"}, {"marble_lamp", "marble_lamp", "pedestal"}, {}}},
        {"Nave", {{"marble_banner", "marble_emblem", "marble_banner", "marble_emblem_b"}, {}, {}}},
        {"Sanctum", {{"marble_banner", "marble_emblem_b"}, {"marble_lamp", "marble_lamp"}, {}}},
        {"Shrine", {{"marble_emblem"}, {"candle_tall", "pedestal", "candle_tall"}, {}}},
        {"Vestry", {{"mirror_wall", "marble_emblem"}, {"mirror", "fabric", "baskets", "candle_tall"}, {}}},
        {"Scriptorium", {{"rack_empty", "marble_emblem"}, {"globe", "bookpile_b", "bookpile_c", "candle_tall"}, {}}},
        {"Priest's cell", {{"mirror_wall"}, {"boots", "bookpile_b", "bucket"}, {}}},
        {"Ossuary", {{}, {"bones_wide", "skulls", "skeleton_seated", "skulls"}, {"skeleton", "webs"}}},
        {"Tomb", {{}, {"statue_old", "candle_tall", "skulls", "candle_tall"}, {"webs"}}},
        {"Ritual chamber", {{}, {"orb", "skulls", "candle_tall", "candle_tall"}, {"skulls"}}},
        // Sewers and mines.
        {"Junction", {{"pipe", "pipe"}, {"barrel_broken", "crate_small", "bucket"}, {"skeleton", "puddle"}}},
        {"Rat nest", {{"pipe"}, {"barrel_broken", "skulls", "webs_b"}, {"skeleton", "webs", "bonepile"}}},
        {"Smugglers' cache",
         {{"pipe", "rack_empty"},
          {"crate_stack", "barrels", "softcargo", "gold_chest", "crate_small", "arrows"},
          {"lantern"}}},
        {"Bunkroom", {{}, {"boots", "bucket", "backpack", "crate_small"}, {"lantern", "boots"}}},
        {"Ore store", {{}, {"coal", "crate_stack", "crate_small"}, {"coal_pick", "coal", "pickaxe", "lantern"}}},
        {"Tool store", {{}, {"crate_stack", "shovel", "bucket"}, {"pickaxe", "lantern", "ropecoil", "logs"}}},
        // Caves.
        {"Campsite", {{}, {"backpack", "supplies"}, {"backpack", "supplies", "straw_bed", "lantern", "logs"}}},
        {"Crystal cavern", {{}, {"crystal_big"}, {"crystal_big", "crystal_mini", "crystal_mid", "crystal_mini"}}},
        {"Den", {{}, {"animal_skull"}, {"animal_bone", "animal_skull", "rock_small", "animal_bone"}}},
        {"Lair", {{}, {"treasure_big", "bones_wide"}, {"treasure", "animal_bone", "skulls", "skeleton", "gold_chest"}}},
        {"Mushroom grove",
         {{}, {"mushrooms_wide"}, {"mushrooms_b", "mushroom_big", "mushrooms_wide", "fern", "mushroom_big"}}},
        {"Nest", {{}, {"webs_b"}, {"animal_skull", "webs", "skulls", "animal_bone", "webs_b"}}},
        // Ships and camps.
        {"Cabin", {{"painting_camp", "rack_empty"}, {"boots", "globe", "sack_a", "bucket"}, {}}},
        {"Galley", {{"rack_pots", "rack_jars"}, {"crate_food", "baskets", "bucket"}, {}}},
        {"Main deck",
         {{},
          {},
          {"cannonballs", "barrels", "ropecoil", "mop", "ship_lantern", "crate_small", "cannonballs", "bucket"}}},
        {"Campfire", {{}, {}, {"backpack", "supplies", "sack_a", "bucket", "backpack"}}},
    };
    const auto it = kRooms.find(name);
    return it == kRooms.end() ? nullptr : &it->second;
}

struct Style {
    std::string floor, wall, door; // the pieces' sets
    std::string block;             // walls that fill whole squares ("" = thin ones)
};

Style styleFor(const GeneratedMap& m) {
    switch (m.options.type) {
    case MapType::Cave: return {"cave", "dungeon", "dungeon", "cave_block"};
    case MapType::Tavern:
    case MapType::Forest: return {"tavern", "tavern", "tavern", ""};
    case MapType::Temple: return {"temple", "temple", "temple", ""};
    case MapType::Castle: return {"castle", "castle", "castle", ""};
    case MapType::Sewer:
        return m.variant == "mine" ? Style{"cave", "dungeon", "dungeon", "cave_block"}
                                   : Style{"sewer", "dungeon", "dungeon", "sewer_block"};
    case MapType::Ship: return {"ship", "ship", "ship", ""};
    case MapType::Dungeon: break;
    }
    return {"dungeon", "dungeon", "dungeon", ""};
}

// Which way a wall or door looks, from the square it stands in: up, right, down or left on the map.
constexpr std::array<std::array<int, 2>, 4> kSides = {{{0, -1}, {1, 0}, {0, 1}, {-1, 0}}};

// A unit of wall or door: it stands in square (x, y), along the side that looks at `side`.
struct Unit {
    int x, y, side;
    bool operator<(const Unit& o) const { return std::tie(side, y, x) < std::tie(o.side, o.y, o.x); }
};

class Builder {
public:
    Builder(const GeneratedMap& map, int partW, int partH)
        : m_(map), style_(styleFor(map)), pw_(partW), ph_(partH), ship_(shipPlan(map)) {
        for (const auto& r : m_.rooms)
            if (m_.variant == "two-floor inn" && r.name == "Upstairs hallway" && r.x - r.w - 2 >= 0) {
                int top = r.y, bottom = r.y + r.h;
                for (const auto& b : m_.rooms)
                    if (b.x >= r.x && b.x + b.w <= r.x + r.w) {
                        top = std::min(top, b.y);
                        bottom = std::max(bottom, b.y + b.h);
                    }
                up_ = {r.x - 1, top - 1, r.x + r.w + 1, bottom + 1, r.w + 2};
            }
        columns_ = (m_.width + pw_ - 1) / pw_;
        rows_ = (m_.height + ph_ - 1) / ph_;
        parts_.resize(static_cast<std::size_t>(columns_) * static_cast<std::size_t>(rows_));
        for (std::size_t i = 0; i < parts_.size(); ++i) {
            MapSlabPart& p = parts_[i];
            p.column = static_cast<int>(i) % columns_;
            p.row = static_cast<int>(i) / columns_;
            p.x = p.column * pw_;
            p.y = p.row * ph_;
            p.w = std::min(pw_, m_.width - p.x);
            p.h = std::min(ph_, m_.height - p.y);
        }
    }

    MapSlab build() {
        findWalls();
        placeFloors();
        placeWalls();
        placeBattlements();
        placeRigging();
        placeProps();
        if (ship_) raiseShip();
        MapSlab out;
        out.columns = columns_;
        out.rows = rows_;
        for (auto& p : parts_) {
            if (p.pieces.empty()) continue;
            trim(p);
            out.parts.push_back(std::move(p));
        }
        for (const auto& [name, count] : skipped_)
            out.skipped.push_back(count > 1 ? name + " x" + std::to_string(count) : name);
        out.secrets = secrets_;
        return out;
    }

private:
    bool open(int x, int y) const { return m_.tile(x, y) != kRock; }
    // Two-floor inns: the squares drawn beside the ground floor that TaleSpire gets on top of it.
    struct Upstairs {
        int x0 = 0, y0 = 0, x1 = 0, y1 = 0, left = 0; // its box with its walls, and how far left it moves
        bool has(double x, double y) const { return x >= x0 && x < x1 && y >= y0 && y < y1; }
    };
    static constexpr double kStorey = 2.5; // a floor and the walls on it
    const GenRoom* roomAt(double x, double y) const {
        const int n = m_.regionAt(static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)));
        return n > 0 && n <= static_cast<int>(m_.rooms.size()) ? &m_.rooms[static_cast<std::size_t>(n - 1)] : nullptr;
    }

    // Walls can stand one square outside the map: those belong to the nearest part.
    std::size_t partAt(int x, int y) const {
        if (up_.has(x, y)) x -= up_.left;
        const int c = std::clamp(x, 0, m_.width - 1) / pw_, r = std::clamp(y, 0, m_.height - 1) / ph_;
        return static_cast<std::size_t>(r) * static_cast<std::size_t>(columns_) + static_cast<std::size_t>(c);
    }

    // The part's own squares, and its things (a tree's branches) kept over them, so it lines up with the grid and with
    // the parts beside it when pasted.
    void trim(MapSlabPart& p) const {
        double x0 = 1e9, z0 = 1e9, x1 = -1e9, z1 = -1e9;
        const auto size = [](const SlabPlacement& s) {
            const SlabAsset& a = slabAssets()[static_cast<std::size_t>(s.asset)];
            return s.rot % 12 == 6 ? std::pair<double, double>{a.sz, a.sx} : std::pair<double, double>{a.sx, a.sz};
        };
        for (const auto& s : p.pieces) {
            if (s.y > floorLevel_) continue; // the floor
            const auto [w, d] = size(s);
            x0 = std::min(x0, s.x);
            z0 = std::min(z0, s.z);
            x1 = std::max(x1, s.x + w);
            z1 = std::max(z1, s.z + d);
        }
        if (x1 < x0) return;
        for (auto& s : p.pieces) {
            const auto [w, d] = size(s);
            s.x = std::max(x0, std::min(s.x, x1 - w));
            s.z = std::max(z0, std::min(s.z, z1 - d));
        }
        p.x = static_cast<int>(std::lround(x0));
        p.y = static_cast<int>(std::lround(m_.height - z1));
        p.w = static_cast<int>(std::lround(x1 - x0));
        p.h = static_cast<int>(std::lround(z1 - z0));
    }

    // A piece with its middle at (cx, cy) on the map, turned `quarters` clockwise.
    void place(std::size_t part, const std::string& key, double cx, double cy, double up, int quarters) {
        const int i = slabAsset(key);
        if (i < 0) return;
        const SlabAsset& a = slabAssets()[static_cast<std::size_t>(i)];
        const int q = ((quarters % 4) + 4) % 4;
        if (up_.has(cx, cy)) {
            cx -= up_.left;
            up += kStorey;
        }
        const double w = q % 2 ? a.sz : a.sx, d = q % 2 ? a.sx : a.sz;
        parts_[part].pieces.push_back({i, cx - w / 2, up, m_.height - cy - d / 2, q * 6});
    }

    // `key`, or its variation now and then.
    std::string vary(const std::string& key, int x, int y, int percent) const {
        return roll(m_.options.seed, x, y) < percent && slabAsset(key + "_alt") >= 0 ? key + "_alt" : key;
    }

    // Where the wall between (ax, ay) and (bx, by) stands, so a room's own squares stay whole: in rock, else in a
    // corridor, else in the room with the higher number.
    Unit unitBetween(int ax, int ay, int bx, int by) const {
        bool inB = true;
        if (!open(ax, ay))
            inB = false;
        else if (open(bx, by)) {
            const int ra = m_.regionAt(ax, ay), rb = m_.regionAt(bx, by);
            inB = ra > 0 && (rb <= 0 || rb > ra);
        }
        const bool across = ax != bx;                // side by side
        if (ship_ && open(ax, ay) && open(bx, by)) { // a ship's sides stand on its deck, not in the sea
            const bool a = ship_->deck(ax, ay), b = ship_->deck(bx, by);
            if (a != b) return b ? Unit{bx, by, across ? 3 : 0} : Unit{ax, ay, across ? 1 : 2};
            const bool inA = roomAt(ax, ay), inB = roomAt(bx, by); // and a cabin's front in the cabin, off the stairs
            if (a && inA != inB) return inB ? Unit{bx, by, across ? 3 : 0} : Unit{ax, ay, across ? 1 : 2};
        }
        if (inB) return {bx, by, across ? 3 : 0}; // looks back left or up at a
        return {ax, ay, across ? 1 : 2};          // looks right or down at b
    }

    // A wall that's a ship's own side, looking out over the sea.
    bool shipSide(const Unit& u) const {
        const auto& to = kSides[static_cast<std::size_t>(u.side)];
        return ship_ && ship_->deck(u.x, u.y) && !ship_->deck(u.x + to[0], u.y + to[1]);
    }

    std::string placeName(int x, int y) const {
        const int region = m_.regionAt(x, y);
        if (region > 0) return "room " + std::to_string(region);
        return open(x, y) ? "a passage" : "the rock";
    }

    void findWalls() {
        GeneratedMap plain = m_; // secret doors are wall; things that block sight aren't
        plain.props.clear();
        plain.doors.clear();
        for (const auto& d : m_.doors)
            if (!d.secret) plain.doors.push_back(d);
        rebuildWalls(plain);
        for (const auto& w : plain.walls) addUnits(w.x1, w.y1, w.x2, w.y2, walls_);
        if (ship_) // the stern's windows and the round bow have their own
            for (auto it = walls_.begin(); it != walls_.end();) {
                const auto& to = kSides[static_cast<std::size_t>(it->side)];
                const bool out = shipSide(*it);
                it = out && ((it->side == 3 && ship_->gallery) || it->x >= ship_->x + ship_->length - 4) &&
                             (it->x + to[0] < ship_->x || it->x >= ship_->x + ship_->length - 4)
                         ? walls_.erase(it)
                         : std::next(it);
            }
        for (const auto& d : m_.doors) {
            std::set<Unit> units;
            addUnits(d.x1, d.y1, d.x2, d.y2, units);
            if (!d.secret) {
                for (const auto& u : units) walls_.erase(u);
                doors_.insert(units.begin(), units.end());
                continue;
            }
            walls_.insert(units.begin(), units.end()); // one drawn with the Walls tool cut its wall
            const int x = static_cast<int>(std::floor(std::min(d.x1, d.x2)));
            const int y = static_cast<int>(std::floor(std::min(d.y1, d.y2)));
            const bool flat = d.y1 == d.y2;
            secrets_.push_back("Between " + placeName(flat ? x : x - 1, flat ? y - 1 : y) + " and " + placeName(x, y) +
                               " (" + std::to_string(x + 1) + " across, " + std::to_string(y + 1) + " down)");
        }
    }

    // The squares of edge along a straight line on the grid (walls drawn at an angle have no piece).
    void addUnits(double x1, double y1, double x2, double y2, std::set<Unit>& out) {
        const int ax = static_cast<int>(std::lround(std::min(x1, x2))),
                  bx = static_cast<int>(std::lround(std::max(x1, x2)));
        const int ay = static_cast<int>(std::lround(std::min(y1, y2))),
                  by = static_cast<int>(std::lround(std::max(y1, y2)));
        if (std::abs(y1 - y2) < 0.01)
            for (int x = ax; x < bx; ++x) out.insert(unitBetween(x, ay - 1, x, ay));
        else if (std::abs(x1 - x2) < 0.01)
            for (int y = ay; y < by; ++y) out.insert(unitBetween(ax - 1, y, ax, y));
        else
            ++skipped_["Slanted wall"];
    }

    // The set a square's floor comes from; "" for rock with nothing on it. Rock under a wall gets floor too, so walls
    // stand on something and every part ends on a whole square.
    std::string floorAt(int x, int y) const {
        if (up_.has(x, y) && !roomAt(x, y)) return footing_.count({x, y}) ? "tavern" : "";
        if (holes_.count({x, y})) return "";
        if (ship_ && m_.tile(x, y) == kWood && y < ship_->y + ship_->beam + 2)
            return "water"; // it's built over the sea
        // Rooms get a floor that suits them (#511).
        if (const GenRoom* r = roomAt(x, y); r && m_.tile(x, y) == kFloor) {
            const std::string& name = r->name;
            if (m_.options.type == MapType::Temple) { // darker stone off the marble halls, a trim along the nave
                if (name == "Nave") return x == r->x || x == r->x + r->w - 1 ? "temple_trim" : "temple";
                return name == "Sanctum" || name == "Narthex" ? "temple" : "dungeon";
            }
            if (m_.options.type == MapType::Castle) {
                static const std::set<std::string> kWooden = {"Lord's chamber", "Library", "Barracks", "Stables"},
                                                   kStone = {"Kitchen", "Armory",     "Storeroom", "Treasury",
                                                             "Smithy",  "Guard post", "Gatehouse", "Forge"};
                if (kWooden.count(name)) return "tavern";
                if (kStone.count(name)) return "dungeon";
                return name == "Great hall" && (x + y) % 2 ? "castle_decor" : "castle";
            }
        }
        if (m_.options.type == MapType::Ship && m_.tile(x, y) == kFloor) // tents on the grass, a quay of stone
            return m_.variant == "camp" ? "grass" : "dungeon";
        switch (m_.tile(x, y)) {
        case kFloor: return style_.floor;
        case kWater: return "water";
        case kGround: return "grass";
        case kPath: return "path";
        case kWood: return m_.options.type == MapType::Tavern ? "tavern" : "ship"; // planks
        default: return footing_.count({x, y}) ? style_.floor : "";
        }
    }

    void placeFloors() {
        for (const auto& set : {walls_, doors_})
            for (const auto& u : set)
                if (!open(u.x, u.y) || up_.has(u.x, u.y)) footing_.insert({u.x, u.y});
        for (const auto& p : m_.props)
            if (p.kind == "stairs" && up_.has(p.x, p.y))
                for (int y = static_cast<int>(p.y); y < p.y + p.h; ++y)
                    for (int x = static_cast<int>(p.x); x < p.x + p.w; ++x) holes_.insert({x, y});
        // The square across an inside corner, for the post there.
        for (int y = -1; y <= m_.height; ++y)
            for (int x = -1; x <= m_.width; ++x)
                for (const int sx : {-1, 1})
                    for (const int sy : {-1, 1})
                        if (walls_.count({x + sx, y, sy < 0 ? 0 : 2}) && walls_.count({x, y + sy, sx < 0 ? 3 : 1}) &&
                            !walls_.count({x, y, sy < 0 ? 0 : 2}) && !walls_.count({x, y, sx < 0 ? 3 : 1})) {
                            if (!open(x, y) || up_.has(x, y)) footing_.insert({x, y});
                            posts_.push_back({x, y, sx, sy});
                        }
        std::set<std::pair<int, int>> done;
        for (int y = -1; y <= m_.height; ++y)
            for (int x = -1; x <= m_.width; ++x) {
                const std::string set = floorAt(x, y);
                if (set.empty() || done.count({x, y})) continue;
                const std::size_t part = partAt(x, y);
                bool big = slabAsset(set + "_floor2") >= 0;
                for (const auto& [dx, dy] : {std::pair<int, int>{1, 0}, {0, 1}, {1, 1}})
                    big = big && floorAt(x + dx, y + dy) == set && up_.has(x + dx, y + dy) == up_.has(x, y) &&
                          partAt(x + dx, y + dy) == part && !done.count({x + dx, y + dy});
                if (big) {
                    for (const auto& [dx, dy] : {std::pair<int, int>{1, 0}, {0, 1}, {1, 1}})
                        done.insert({x + dx, y + dy});
                    place(part, vary(set + "_floor2", x, y, 12), x + 1, y + 1, 0, 0);
                } else {
                    place(part, vary(set + "_floor1", x, y, open(x, y) ? 12 : 0), x + 0.5, y + 0.5, 0, 0);
                }
            }
        // The ground where the upstairs is drawn.
        const Upstairs up = std::exchange(up_, {});
        for (int y = up.y0; y < up.y1; ++y)
            for (int x = up.x0; x < up.x1; ++x)
                if (x >= 0 && y >= 0 && x < m_.width && y < m_.height)
                    place(partAt(x, y), "grass_floor1", x + 0.5, y + 0.5, 0, 0);
        up_ = up;
    }

    // A run of wall or door in one square's line: pairs become one wide piece.
    void placeRun(const std::set<Unit>& units, const std::string& set, const char* what, int percent,
                  double up = kFloorTop) {
        std::set<Unit> done;
        for (const auto& u : units) {
            if (done.count(u)) continue;
            const bool flat = u.side % 2 == 0;
            Unit next = u;
            (flat ? next.x : next.y) += 1;
            const std::size_t part = partAt(u.x, u.y);
            const bool wide = units.count(next) && !done.count(next) && partAt(next.x, next.y) == part;
            if (wide) done.insert(next);
            // Its middle: a quarter of a square in from the side it looks at.
            double cx = u.x + 0.5 + kSides[static_cast<std::size_t>(u.side)][0] * 0.25;
            double cy = u.y + 0.5 + kSides[static_cast<std::size_t>(u.side)][1] * 0.25;
            if (wide) (flat ? cx : cy) += 0.5;
            const std::string key = vary(set + "_" + what + (wide ? "2" : "1"), u.x, u.y, percent);
            place(part, key, cx, cy, up, u.side + alongTurn(key));
        }
    }
    // Pieces kept the other way round in TaleSpire (long along z) start with a quarter turn.
    static int alongTurn(const std::string& key) {
        const int i = slabAsset(key);
        if (i < 0) return 0;
        const SlabAsset& a = slabAssets()[static_cast<std::size_t>(i)];
        return a.sz > a.sx ? 1 : 0;
    }

    void placeWalls() {
        std::set<Unit> thin;
        std::map<std::pair<int, int>, int> blocks; // square -> the side it looks at
        for (const auto& u : walls_) {
            if (style_.block.empty() || open(u.x, u.y))
                thin.insert(u);
            else
                blocks.emplace(std::pair<int, int>{u.x, u.y}, u.side);
        }
        for (auto it = thin.begin(); ship_ && it != thin.end();) { // half a wall where it meets the ship's side
            const bool top = it->side % 2 && walls_.count({it->x, it->y, 0}) && shipSide({it->x, it->y, 0});
            const bool low = it->side % 2 && walls_.count({it->x, it->y, 2}) && shipSide({it->x, it->y, 2});
            if (shipSide(*it) || !(top || low)) {
                ++it;
                continue;
            }
            place(partAt(it->x, it->y), "ship_filler", it->x + (it->side == 1 ? 0.75 : 0.25),
                  it->y + (top ? 0.75 : 0.25), kFloorTop, 0);
            it = thin.erase(it);
        }
        for (auto it = thin.begin(); it != thin.end();) { // cabins have windows out to sea
            if (!shipSide(*it)) {
                ++it;
                continue;
            }
            const auto& to = kSides[static_cast<std::size_t>(it->side)];
            place(partAt(it->x, it->y), (it->x + it->y) % 2 ? "cabin_window" : "cabin_side", it->x + 0.5 + to[0] * 0.25,
                  it->y + 0.5 + to[1] * 0.25, kFloorTop, it->side);
            it = thin.erase(it);
        }
        // Camp tents are props, not walls.
        const bool camp = m_.options.type == MapType::Ship && m_.variant == "camp";
        if (!camp) placeRun(thin, style_.wall, "wall", 10);
        placeRun(doors_, style_.door, "door", 0);
        for (const auto& [square, side] : blocks)
            place(partAt(square.first, square.second), vary(style_.block, square.first, square.second, 40),
                  square.first + 0.5, square.second + 0.5, kFloorTop, side);
        for (const auto& [x, y, sx, sy] : posts_) {
            if (camp) break;
            if (!style_.block.empty() && !open(x, y)) {
                if (blocks.emplace(std::pair<int, int>{x, y}, sy < 0 ? 0 : 2).second)
                    place(partAt(x, y), style_.block, x + 0.5, y + 0.5, kFloorTop, sy < 0 ? 0 : 2);
            } else {
                place(partAt(x, y), style_.wall + "_filler", x + 0.5 + sx * 0.25, y + 0.5 + sy * 0.25, kFloorTop, 0);
            }
        }
        if (camp)
            for (const auto& r : m_.rooms)
                if (r.name == "Tent") {
                    tents_.push_back(&r);
                    const double cx = r.x + r.w / 2.0, cy = r.y + r.h / 2.0;
                    place(partAt(static_cast<int>(cx), static_cast<int>(cy)), tentLike(r), cx, cy, kFloorTop,
                          tentTurn(r));
                }
    }

    // A ship's bulwarks along its hull, sails on its masts and the bowsprit ahead of it. Maps from before the
    // stone quay have a pier as wide as a deck, so they get none.
    void placeRigging() {
        if (ship_ || m_.options.type != MapType::Ship || m_.variant != "ship" ||
            std::count(m_.tiles.begin(), m_.tiles.end(), static_cast<std::uint8_t>(kFloor)) == 0)
            return;
        const auto water = [&](int x, int y) { return m_.tile(x, y) == kWater; };
        std::set<Unit> hull; // each stands in the water, against the ship's side
        int bow = 0, bowY = 0;
        for (int y = 0; y < m_.height; ++y)
            for (int x = 0; x < m_.width; ++x) {
                if (m_.tile(x, y) != kWood || (water(x - 1, y) && water(x + 1, y))) continue; // not the gangplank
                if (x > bow) bow = x, bowY = y;
                for (int side = 0; side < 4; ++side) {
                    const auto& to = kSides[static_cast<std::size_t>(side)];
                    if (water(x + to[0], y + to[1])) hull.insert({x + to[0], y + to[1], (side + 2) % 4});
                }
            }
        placeRun(hull, "bulwark", "side", 0);
        int last = bowY;
        while (m_.tile(bow, last + 1) == kWood) ++last;
        place(partAt(bow, bowY), "bowsprit", bow + 1.6, (bowY + last + 1) / 2.0, kFloorTop, 1);
        for (const auto& p : m_.props) {
            if (p.kind != "mast") continue;
            const double x = p.x + p.w / 2, y = p.y + p.h / 2;
            for (const double off : {-1.0, 1.0})
                place(partAt(static_cast<int>(x), static_cast<int>(y)), "sail", x + 0.75, y + off, kFloorTop + 2.2, 1);
        }
    }

    // On the ship (#511): `across` its deck from the top of the map, `along` it from the stern, `degrees` as if its
    // bow pointed up TaleSpire's z. A tile by its lowest corner, a prop by its pivot.
    void fit(const char* key, double across, double along, double up, int degrees) {
        const int i = slabAsset(key);
        if (i < 0) return;
        const SlabAsset& a = slabAssets()[static_cast<std::size_t>(i)];
        const int rot = ((degrees / 15 + 6) % 24 + 24) % 24, q = rot / 6;
        const double w = q % 2 ? a.sz : a.sx, d = q % 2 ? a.sx : a.sz; // on the map
        double x = ship_->x + along, z = m_.height - ship_->y - across;
        if (a.prop) {
            double ox = a.ox, oz = a.oz;
            for (int k = 0; k < q; ++k) ox = std::exchange(oz, -ox);
            x += ox - w / 2;
            z += oz - d / 2;
            up += a.oy;
        } else {
            z -= d;
        }
        parts_[partAt(static_cast<int>(std::floor(x + w / 2)), static_cast<int>(std::floor(m_.height - z - d / 2)))]
            .pieces.push_back({i, x, up, z, rot});
    }
    // Planks over a box of the ship.
    void planks(int across0, int along0, int across1, int along1, double up) {
        for (int z = along0; z < along1; z += 2)
            for (int x = across0; x < across1; x += 2) {
                if (x + 1 < across1 && z + 1 < along1) {
                    fit("ship_floor2", x, z, up, 0);
                    continue;
                }
                for (int dz = 0; dz < std::min(2, along1 - z); ++dz)
                    for (int dx = 0; dx < std::min(2, across1 - x); ++dx) fit("ship_floor1", x + dx, z + dz, up, 0);
            }
    }
    // Rails and the edge of the deck under them along both sides, open at the gangplank.
    void rails(int along0, int along1, double up, int gap = -1) {
        const int beam = ship_->beam;
        for (const bool far : {false, true})
            for (int z = along0; z < along1;) {
                if (far && z == gap) {
                    fit("ship_floor1", beam - 1, z++, up, 0);
                    continue;
                }
                const bool wide = z + 1 < along1 && !(far && z + 1 == gap);
                fit(wide ? "rail_edge2" : "rail_edge1", far ? beam - 1 : 0, z, up, far ? 270 : 90);
                z += wide ? 2 : 1;
            }
    }
    // A deck's rounded end from `along` on, with its rail: the bow, or the stern the other way round.
    void roundEnd(int along, double up, bool bow) {
        const int beam = ship_->beam, turn = bow ? 180 : 0;
        const char *low = bow ? "bow_floor_l" : "bow_floor_r", *high = bow ? "bow_floor_r" : "bow_floor_l";
        fit(low, 0, along, up - 0.02, turn);
        fit(high, beam - 4, along, up - 0.02, turn);
        fit(bow ? "bow_rail_l" : "bow_rail_r", 0, along, up, turn);
        fit(bow ? "bow_rail_r" : "bow_rail_l", beam - 4, along, up, turn);
        if (beam <= 8) return;
        planks(4, bow ? along : along + 1, 6, bow ? along + 3 : along + 4, up);
        fit("bow_rail_mid", 4, bow ? along + 3 : along, up, turn);
    }

    // Everything on a ship's map at its height (#511): the hull stands in the sea, the quay and the shore above that,
    // the decks on the hull, and the raised ones, drawn beside it, on top of the cabins.
    void raiseShip() {
        const ShipPlan& s = *ship_;
        const bool boat = s.masts == 1;
        const double sea = boat ? 0.5 : 1, quay = sea + 1.5, deck = boat ? 2.25 : 4.75, upper = deck + kStorey;
        const int bottom = s.y + s.beam, land = s.quay ? bottom + (boat ? 1 : 2) : m_.height;
        std::vector<SlabPlacement> all;
        for (auto& part : parts_) {
            all.insert(all.end(), part.pieces.begin(), part.pieces.end());
            part.pieces.clear();
        }
        for (auto& p : all) {
            const Box b = boxOf(p, 0);
            const double cx = (b.x0 + b.x1) / 2, cy = (b.y0 + b.y1) / 2;
            const int x = static_cast<int>(std::floor(cx)), y = static_cast<int>(std::floor(cy));
            if (p.y <= 0) {
                p.y = y >= land ? quay : sea;
            } else if (s.sternDeck(x, y) || s.foredeck(x, y)) {
                p.z -= s.y - s.inset;
                p.y += upper;
            } else if (s.covers(cx, cy) || s.deck(x, y)) {
                p.y += deck;
            } else {
                p.y += y >= land ? quay : sea;
            }
            const Box now = boxOf(p, 0);
            parts_[partAt(x, static_cast<int>(std::floor((now.y0 + now.y1) / 2)))].pieces.push_back(p);
        }
        // Something at the bottom of every part, so they all stand at the same height, and the sides of the sea.
        for (const auto& p : parts_) place(partAt(p.x, p.y), "water_floor1", p.x + 0.5, p.y + 0.5, 0, 0);
        std::set<Unit> stone;
        for (int y = 0; y < m_.height; ++y)
            for (int x = 0; x < m_.width; ++x) {
                const bool edge = x == 0 || y == 0 || x == m_.width - 1 || y == m_.height - 1;
                if (edge && y < land)
                    for (double up = 0; up < sea; up += 0.5)
                        place(partAt(x, y), "water_floor1", x + 0.5, y + 0.5, up, 0);
                if (y < land) continue;
                if ((edge || y == land) && !boat) place(partAt(x, y), "dungeon_floor1", x + 0.5, y + 0.5, 0, 0);
                if (y == land) stone.insert({x, y, 0});
                if (y == m_.height - 1) stone.insert({x, y, 2});
                if (x == 0) stone.insert({x, y, 3});
                if (x == m_.width - 1) stone.insert({x, y, 1});
            }
        placeRun(stone, "dungeon", "wall", 0, quay - 2);
        floorLevel_ = quay;
        if (boat)
            buildBoat(deck, upper);
        else
            buildShip(deck, upper);
        for (const auto& p : m_.props) { // up to the raised decks, a step a square
            if (p.kind != "stairs" || p.y > bottom) continue;
            const bool ahead = p.rot % 4 == 1;
            for (int k = 0; k < 3; ++k)
                fit("ship_stair", std::floor(p.y) - s.y, std::floor(p.x) - s.x + (ahead ? k : 2 - k), deck + k,
                    ahead ? 180 : 0);
        }
        for (const auto& p : m_.props)
            if (p.kind == "helm" && p.y < s.y)
                fit("helm", std::floor(p.y) - s.inset, std::floor(p.x) - s.x, upper + 0.02, 180);
        if (!s.quay) return;
        // The gangplank: steps up from the quay, on posts.
        const int along = s.plank - s.x;
        if (boat) {
            fit("ship_floor1", s.beam, along, deck - 0.1, 0);
            return;
        }
        for (int k = 0; k < 2; ++k) {
            fit("ship_stair", s.beam + k, along, deck - 0.75 - k, 90);
            for (const double side : {0.15, 0.85}) fit("pole", s.beam + k + 0.5, along + side, deck - 2.75 - k, 0);
        }
    }

    void buildShip(double deck, double upper) {
        const ShipPlan& s = *ship_;
        const int beam = s.beam, bow = s.length - 4;
        const double middle = beam / 2.0;
        fit("hull_stern_l", 0, 0, 0, 180);
        fit("hull_stern_r", beam - 4, 0, 0, 180);
        fit("hull_rudder", static_cast<int>(middle) - 1, 0, 0, 0);
        for (int z = 4, k = 0; z < bow; ++k) { // gun ports between plain planking
            const bool port = k % 2 == 1, wide = !port && z + 1 < bow;
            const char* key = port ? "hull_port" : wide ? "hull_side2" : "hull_side1";
            fit(key, 0, z, 0, 90);
            fit(key, beam - 4, z, 0, 270);
            z += wide ? 2 : 1;
        }
        for (int z = 4; beam > 8 && z < bow; z += 2) fit("hull_keel", 4, z, 0, 0);
        fit("hull_bow_l", 0, bow, 0, 180);
        fit("hull_bow_r", beam - 4, bow, 0, 180);
        if (beam > 8) fit("hull_beak", 4, bow, 0, 180);
        for (const double side : {-0.15, beam + 0.15}) fit("anchor", side, bow - 1.5, deck - 1.6, 90);

        // The main deck, and the cabins' floor and stern windows.
        planks(0, 0, beam, s.aft, deck);
        planks(1, s.aft, beam - 1, bow - (s.fore ? s.fore - 4 : 0), deck);
        rails(s.aft, bow - (s.fore ? s.fore - 4 : 0), deck, s.quay ? s.plank - s.x : -1);
        fit("stern_window_l", 0, -2, deck, 0);
        fit("stern_window_r", beam - 2, -2, deck, 0);
        for (int x = 2; x < beam - 2; x += 2) fit("stern_window", x, -2, deck, 0);
        const double high = s.fore ? upper : deck; // the bow's own deck
        if (s.fore) {
            planks(0, bow + 4 - s.fore, beam, bow, deck);
            fit("bow_floor_l", 0, bow, deck, 180);
            fit("bow_floor_r", beam - 4, bow, deck, 180);
            planks(4, bow, 6, bow + 4, deck);
            fit("bow_wall_l", 0, bow, deck + kFloorTop, 270);
            fit("bow_wall_r", beam - 4, bow, deck + kFloorTop, 270);
            fit("bow_wall_mid", 4, bow + 3, deck + kFloorTop, 180);
            const int start = bow + 4 - s.fore;
            planks(1, start, beam - 1, bow + 1, upper);
            rails(start, bow + 1, upper);
            roundEnd(bow + 1, upper, true);
            for (int x = 2; x < beam - 2; x += 2) fit("bulwark_side2", x, start, upper + kFloorTop, 0);
        } else {
            roundEnd(bow, deck, true);
        }
        // The stern deck, over the windows too.
        roundEnd(-3, upper, false);
        planks(1, 1, beam - 1, s.aft, upper);
        rails(1, s.aft, upper);
        for (int x = 2; x < beam - 2; x += 2) fit("bulwark_side2", x, s.aft - 0.5, upper + kFloorTop, 180);
        fit("ship_lantern", middle, -2.2, upper + kFloorTop, 0);
        fit("figurehead", middle - 3, s.length, high - 1.25, 0);
        fit("bowsprit", middle, s.length + 0.9, high + 1.35, 0);
        fit("bowsprit_tip", middle, s.length + 4.1, high + 3.6, 0);

        std::vector<double> masts;
        for (const auto& p : m_.props)
            if (p.kind == "mast" && p.y > s.y) masts.push_back(p.x + p.w / 2 - s.x);
        std::sort(masts.begin(), masts.end());
        const double floor = deck + kFloorTop;
        for (std::size_t i = 0; i < masts.size(); ++i) {
            const bool main = masts.size() < 2 ? i == 0 : masts.size() == 2 ? i == 0 : i == 1;
            const int rows = (s.masts > 2 ? 3 : 2) + (main ? 1 : 0), widest = main ? 5 : 4;
            const double z = masts[i], first = floor + 4.75;
            const int joints = static_cast<int>(std::ceil((first - floor + rows * 3.91 - 2) / 2));
            fit("mast", middle, z, floor, 0);
            for (int k = 0; k < joints; ++k) fit("mast_top", middle, z, floor + 2 * (k + 1), 0);
            const double top = floor + 2 * (joints + 1);
            fit("mast_tip", middle, z, top, 0);
            for (int r = 0; r < rows; ++r) { // each a little narrower than the one below, on its own yard
                const int across = widest - r;
                const double up = first + r * 3.91;
                for (int k = 0; k < across; ++k) {
                    const double x = middle + 2 * k - across + 1;
                    fit("sail", x, z + 0.7, up, 0);
                    fit("yard", x, z + 0.45, up + 3.75, 0);
                }
                fit("sail_end", middle + across + 0.5, z + 0.7, up, 0);
                fit("sail_end_b", middle - across - 0.5, z + 0.7, up, 0);
            }
            if (main) fit("lookout", middle, z, top - 1.6, 0);
            // Rope ladders in from both rails, then up the mast.
            const int steps = beam / 2 - 1;
            for (int k = 0; k < steps; ++k) {
                fit("shroud", 0.15 + k, z - 0.2, floor + 0.9 + 2 * k, 90);
                fit("shroud", beam - 0.15 - k, z - 0.2, floor + 0.9 + 2 * k, 270);
            }
            for (double up = floor + 0.9 + 2 * steps; up < top - 2.6; up += 2)
                fit("mast_ladder", middle, z - 0.5, up, 180);
        }
        if (!masts.empty()) jib(masts.back() + 2.2, s.length + 4, high + 4.4, s.masts > 2 ? 7 : 6);
    }

    // A three-cornered sail along the keel from `along0` to a slanting edge that starts at `along1`.
    void jib(double along0, double along1, double up, int rows) {
        const double middle = ship_->beam / 2.0;
        along0 = std::max(along0, along1 - rows - 1); // to a point at the top
        for (int r = 0; r < rows; ++r) {
            const double end = along1 - r - 1;
            if (end < along0) break;
            fit("jib_edge1", middle, end + 0.5, up + 2 * r, 270);
            double z = end;
            for (; z - 2 >= along0; z -= 2) fit("jib2", middle, z - 1, up + 2 * r, 90);
            if (z - 1 >= along0) fit("jib1", middle, z - 0.5, up + 2 * r, 90);
        }
    }

    // A boat's hull is rowing boats side by side, wider with each row.
    void buildBoat(double deck, double upper) {
        const ShipPlan& s = *ship_;
        const double middle = s.beam / 2.0, tip = s.length - 0.9;
        const auto row = [&](double off, double up, double front, double last) {
            fit("boat_back", middle + off, 1, up, 0);
            for (double z = 3; z < last; z += 2) fit("boat_mid", middle + off, z, up, 0);
            fit("boat_mid", middle + off, last, up, 0);
            if (front > 0) fit("boat_front", middle + off, front, up, 0);
        };
        row(0, 0, tip - 0.6, tip - 2.6);
        for (const int side : {-1, 1}) {
            row(side * 0.4, 0.35, tip - 1.2, tip - 3.2);
            row(side * 0.86, 0.93, 0, tip - 5.1);
            fit("boat_mid", middle + side * 0.65, tip - 3.4, 0.92, side > 0 ? 345 : 15);
            fit("boat_mid", middle + side * 0.31, tip - 2.2, 0.91, side > 0 ? 345 : 15);
        }
        fit("boat_front", middle, tip, 0.9, 0);
        const int end = s.length - 2;
        planks(0, 0, 4, s.aft, deck);
        planks(1, s.aft, 3, s.length - 1, deck);
        rails(s.aft ? s.aft : 1, end - 1, deck, s.quay ? s.plank - s.x : -1);
        const auto corner = [&](int across, int along, double up, int turn) {
            fit("rail_corner", across, along, up, turn);
        };
        corner(0, end - 1, deck, 90);
        corner(3, end - 1, deck, 180);
        corner(1, end + 1, deck, 90);
        corner(2, end + 1, deck, 180);
        const double low = s.aft ? upper : deck; // the stern's own deck
        corner(0, 0, low, 0);
        corner(3, 0, low, 270);
        fit("bow_rail_mid", 1, 0, low, 0);
        if (s.aft) {
            planks(1, 1, 3, s.aft, upper);
            rails(1, s.aft, upper);
            fit("bulwark_side1", 2, s.aft - 0.5, upper + kFloorTop, 180);
        }
        const double floor = deck + kFloorTop, boom = floor + (s.aft ? 3.2 : 2.2);
        for (const auto& p : m_.props) {
            if (p.kind != "mast" || p.y < s.y) continue;
            const double z = p.x + p.w / 2 - s.x;
            const int wide = std::clamp(static_cast<int>(z / 2), 1, 3), rows = wide + 1;
            for (double up = floor; up < boom + 2 * rows + 0.5; up += 2) fit("pole", middle, z, up, 0);
            for (int k = 0; k < wide; ++k) fit("yard", middle, z - 1.2 - 2 * k, boom - 0.1, 90);
            for (int r = 0; r < rows; ++r)
                for (int k = 0; k + r < rows && k < wide; ++k)
                    fit(k + r == rows - 1 ? "jib_edge2" : "jib2", middle, z - 1.2 - 2 * k, boom + 2 * r, 90);
            jib(z + 0.4, s.length + 1, floor + 1.6, 4);
            fit("yard", middle, s.length + 0.6, floor + 0.5, 90);
        }
        fit("anchor", -0.1, end - 2.5, deck - 0.9, 90);
    }

    // A castle's upper parts (#511): a walk along the top of its walls and its gatehouse, a storey more on its towers,
    // and battlements round them all.
    void placeBattlements() {
        if (m_.options.type != MapType::Castle) return;
        constexpr double kWalk = kStorey, kWalkTop = kStorey + kFloorTop, kRoof = 2 * kStorey;
        const auto rock = [&](int x, int y) {
            return x >= 0 && y >= 0 && x < m_.width && y < m_.height && m_.tile(x, y) == kRock;
        };
        const auto pave = [&](int x, int y, double up) {
            place(partAt(x, y), "castle_floor1", x + 0.5, y + 0.5, up, 0);
        };
        // The ground outside, walked to from the map's corner.
        std::set<std::pair<int, int>> outside{{-1, -1}};
        std::vector<std::pair<int, int>> todo{{-1, -1}};
        while (!todo.empty()) {
            const auto [x, y] = todo.back();
            todo.pop_back();
            for (const auto& side : kSides) {
                const int nx = x + side[0], ny = y + side[1];
                if (nx < -1 || ny < -1 || nx > m_.width || ny > m_.height || rock(nx, ny) || roomAt(nx, ny)) continue;
                if (outside.emplace(nx, ny).second) todo.emplace_back(nx, ny);
            }
        }
        std::set<Unit> edge, roofEdge, upper;
        std::set<std::pair<int, int>> tops;
        for (int y = 0; y < m_.height; ++y)
            for (int x = 0; x < m_.width; ++x) {
                if (!rock(x, y)) continue;
                pave(x, y, kWalk);
                for (int side = 0; side < 4; ++side)
                    if (outside.count({x + kSides[static_cast<std::size_t>(side)][0],
                                       y + kSides[static_cast<std::size_t>(side)][1]}))
                        edge.insert({x, y, side});
            }
        for (const auto& r : m_.rooms) {
            bool inWall = false; // the towers and the gatehouse: rooms the curtain wall meets
            for (int y = r.y; y < r.y + r.h; ++y) inWall = inWall || rock(r.x - 1, y) || rock(r.x + r.w, y);
            for (int x = r.x; x < r.x + r.w; ++x) inWall = inWall || rock(x, r.y - 1) || rock(x, r.y + r.h);
            if (!inWall) continue;
            const bool tall = r.name != "Gatehouse";
            const int x0 = r.x - 1, y0 = r.y - 1, x1 = r.x + r.w, y1 = r.y + r.h;
            for (int y = y0; y <= y1; ++y)
                for (int x = x0; x <= x1; ++x) {
                    tops.insert({x, y});
                    if (!rock(x, y)) pave(x, y, kWalk);
                    if (tall) pave(x, y, kRoof);
                    for (int side = 0; side < 4; ++side) {
                        const int nx = x + kSides[static_cast<std::size_t>(side)][0],
                                  ny = y + kSides[static_cast<std::size_t>(side)][1];
                        if (nx >= x0 && nx <= x1 && ny >= y0 && ny <= y1) continue;
                        if (tall)
                            roofEdge.insert({x, y, side});
                        else if (!rock(x, y) && !rock(nx, ny))
                            edge.insert({x, y, side});
                    }
                }
            if (!tall) continue;
            // The upper chamber's walls, open where the wall walk comes in.
            for (const auto* set : {&walls_, &doors_})
                for (const auto& u : *set) {
                    const auto& to = kSides[static_cast<std::size_t>(u.side)];
                    if (roomAt(u.x + to[0], u.y + to[1]) == &r && !rock(u.x, u.y)) upper.insert(u);
                }
            for (const double x : {x0 + 0.75, x1 + 0.25})
                for (const double y : {y0 + 0.75, y1 + 0.25})
                    place(partAt(static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y))), "castle_filler", x,
                          y, kWalkTop, 0);
        }
        for (auto it = edge.begin(); it != edge.end();) // none across a tower's or the gatehouse's own top
            it = rock(it->x, it->y) && tops.count({it->x, it->y}) ? edge.erase(it) : std::next(it);
        placeRun(upper, "castle", "wall", 0, kWalkTop);
        placeRun(edge, "crenel", "top", 0, kWalkTop);
        placeRun(roofEdge, "crenel", "top", 0, kRoof + kFloorTop);
    }

    static const char* tentLike(const GenRoom& r) {
        static constexpr std::array<const char*, 3> kTents = {"tent", "tent_b", "tent_c"};
        return kTents[static_cast<std::size_t>(r.x * 7 + r.y) % kTents.size()];
    }

    // A tent's flap: the side its way in is on.
    int tentTurn(const GenRoom& r) const {
        for (const auto& o : m_.openings) {
            if (o.y1 == o.y2 && o.x1 >= r.x && o.x2 <= r.x + r.w) {
                if (o.y1 == r.y) return 0;
                if (o.y1 == r.y + r.h) return 2;
            }
            if (o.x1 == o.x2 && o.y1 >= r.y && o.y2 <= r.y + r.h) {
                if (o.x1 == r.x) return 3;
                if (o.x1 == r.x + r.w) return 1;
            }
        }
        return 0;
    }

    // What of a square the wall standing in it takes, on the map: the half towards the side it looks at, or all of it.
    struct Box {
        double x0, y0, x1, y1;
    };
    std::vector<Box> wallsNear(const Box& b) const {
        std::vector<Box> out;
        for (int y = static_cast<int>(std::floor(b.y0)); y < b.y1; ++y)
            for (int x = static_cast<int>(std::floor(b.x0)); x < b.x1; ++x)
                for (int side = 0; side < 4; ++side) {
                    if (!walls_.count({x, y, side})) continue;
                    Box w{x + 0.0, y + 0.0, x + 1.0, y + 1.0};
                    if (style_.block.empty() || open(x, y)) {
                        if (side == 0) w.y1 -= 0.5;
                        if (side == 1) w.x0 += 0.5;
                        if (side == 2) w.y0 += 0.5;
                        if (side == 3) w.x1 -= 0.5;
                    }
                    out.push_back(w);
                }
        return out;
    }
    // A piece's box on the map as drawn (`moved`: how far left it stands from there, upstairs).
    Box boxOf(const SlabPlacement& p, int moved) const {
        const SlabAsset& a = slabAssets()[static_cast<std::size_t>(p.asset)];
        const bool turned = p.rot % 12 == 6;
        const double w = turned ? a.sz : a.sx, d = turned ? a.sx : a.sz;
        return {p.x + moved, m_.height - p.z - d, p.x + moved + w, m_.height - p.z};
    }

    // Moves the pieces from `first` on (one piece of furniture) out of the walls: between two rooms that touch, the
    // wall takes half a square of one of them. A row of shelves only moves off the wall behind it (`rot`, its turn);
    // a shelf that ends up in the wall beside it is left out. Returns how far it all moved.
    std::pair<double, double> clearWalls(std::vector<SlabPlacement>& pieces, std::size_t first, int moved, bool row,
                                         int rot) const {
        std::array<double, 4> push{}; // away from a wall above, right, below, left
        for (std::size_t i = first; i < pieces.size(); ++i) {
            const Box b = boxOf(pieces[i], moved);
            for (const Box& w : wallsNear(b)) {
                const double left = w.x1 - b.x0, right = b.x1 - w.x0, up = w.y1 - b.y0, down = b.y1 - w.y0;
                if (std::min({left, right, up, down}) < 0.02) continue;
                if (row && (w.x1 - w.x0 < w.y1 - w.y0) != (rot % 2 != 0)) continue; // the wall beside a row
                const bool flat = row ? rot % 2 != 0 : std::min(left, right) < std::min(up, down); // moves sideways
                if (flat && left < right) push[3] = std::max(push[3], left);
                if (flat && left >= right) push[1] = std::max(push[1], right);
                if (!flat && up < down) push[0] = std::max(push[0], up);
                if (!flat && up >= down) push[2] = std::max(push[2], down);
            }
        }
        // Not when it's hemmed in, or so big that it'd leave its place.
        const auto shift = [](double up, double down) {
            return up > 0 && down > 0 ? 0 : std::min(up, 0.75) - std::min(down, 0.75);
        };
        const double dx = shift(push[3], push[1]), dy = shift(push[0], push[2]);
        for (std::size_t i = first; i < pieces.size(); ++i) {
            pieces[i].x += dx;
            pieces[i].z -= dy;
        }
        if (row)
            pieces.erase(
                std::remove_if(pieces.begin() + static_cast<std::ptrdiff_t>(first), pieces.end(),
                               [&](const SlabPlacement& p) {
                                   const Box b = boxOf(p, moved);
                                   const bool inPost = std::any_of(posts_.begin(), posts_.end(), [&](const Post& o) {
                                       const double px = o.x + 0.5 + o.sx * 0.25, py = o.y + 0.5 + o.sy * 0.25;
                                       return px + 0.15 > b.x0 && px - 0.15 < b.x1 && py + 0.15 > b.y0 &&
                                              py - 0.15 < b.y1;
                                   });
                                   if (inPost) return true;
                                   const auto near = wallsNear(b);
                                   return std::any_of(near.begin(), near.end(), [&](const Box& w) {
                                       return std::min({w.x1 - b.x0, b.x1 - w.x0, w.y1 - b.y0, b.y1 - w.y0}) > 0.1;
                                   });
                               }),
                pieces.end());
        return {dx, dy};
    }

    void placeProps() {
        for (const auto& r : m_.rooms)
            if (r.name == "Stables" && !up_.has(r.x, r.y)) placeStalls(r);
        for (const auto& p : m_.props) {
            double cx = p.x + p.w / 2, cy = p.y + p.h / 2;
            if (p.kind == "rail") cx = std::floor(cx) + 0.5, cy = std::floor(cy) + 0.5; // a branch is half a square
            if (p.kind == "tree" || p.kind == "bush") {
                plant(p.kind == "tree", cx, cy);
                continue;
            }
            if ((p.kind == "hay" || p.kind == "trough" || p.kind == "barrel") && stalled_.count(roomAt(cx, cy)))
                continue; // the stalls have their own
            if (std::any_of(tents_.begin(), tents_.end(), [&](const GenRoom* r) {
                    return cx > r->x && cx < r->x + r->w && cy > r->y && cy < r->y + r->h;
                }))
                continue; // under the tent
            if (ship_ && cy < ship_->y + ship_->beam && (p.kind == "mast" || p.kind == "helm" || p.kind == "stairs"))
                continue; // built with the ship
            const std::size_t part = partAt(static_cast<int>(cx), static_cast<int>(cy));
            if (holes_.count({static_cast<int>(p.x), static_cast<int>(p.y)})) continue; // the way down
            if (p.kind == "dais") {
                for (int y = static_cast<int>(p.y); y < p.y + p.h; ++y)
                    for (int x = static_cast<int>(p.x); x < p.x + p.w; ++x)
                        place(partAt(x, y), m_.options.type == MapType::Tavern ? "tavern_floor1" : "dais", x + 0.5,
                              y + 0.5, kFloorTop, 0);
                continue;
            }
            // Up a temple's nave and on to its altar: a wide one, its lengths overlapping a little.
            if (const GenRoom* r = roomAt(cx, cy);
                p.kind == "carpet" && r && r->w >= 7 && p.h > p.w && (r->name == "Nave" || r->name == "Sanctum")) {
                if (r->name == "Sanctum") continue;
                double top = p.y;
                for (const auto& q : m_.props)
                    if (q.kind == "carpet" && std::abs(q.x - p.x) < 0.01 && q.y < top && q.y + q.h > p.y - 0.2)
                        top = q.y;
                const double bottom = p.y + p.h - 0.5; // clear of the wall there
                runner("carpet_wide", cx, (top + bottom) / 2, bottom - top, false);
                continue;
            }
            if (p.kind == "carpet") {
                runner("carpet", cx, cy, std::max(p.w, p.h), p.w > p.h);
                continue;
            }
            const double ground = groundAt(cx, cy);
            if (p.kind == "bar" || p.kind == "altar") { // as long as its box: a counter, or marble blocks two high
                const bool flat = p.w >= p.h;
                const int n = std::max(1, static_cast<int>(std::lround(flat ? p.w : p.h)));
                const std::size_t before = parts_[part].pieces.size();
                for (int i = 0; i < n; ++i) {
                    const double along = i + 0.5 - n / 2.0;
                    const double x = cx + (flat ? along : 0), y = cy + (flat ? 0 : along);
                    // A counter is a little short along its x: turned so the row has no gaps.
                    place(part, p.kind, x, y, ground, p.kind == "bar" ? (flat ? 1 : 0) : flat ? 0 : 1);
                    if (p.kind == "altar") place(part, p.kind, x, y, ground + sizeOf("altar").sy, flat ? 0 : 1);
                }
                dress(part, p, cx, cy, flat ? 0 : 1, ground);
                if (p.kind == "altar") clearWalls(parts_[part].pieces, before, 0, false, 0);
                continue;
            }
            const auto& pieces = propPieces(p.kind);
            if (pieces.empty()) {
                const FurnitureKind* k = furnitureKind(p.kind);
                ++skipped_[k ? k->name : p.kind];
                continue;
            }
            // Long things the layouts place without a turn (a sarcophagus) follow their box.
            int rot = p.rot;
            const int first = slabAsset(pieces[0].asset);
            if (!furnitureKind(p.kind) && first >= 0 && p.w != p.h) {
                const SlabAsset& a = slabAssets()[static_cast<std::size_t>(first)];
                const bool turned = pieces[0].turn % 2 != 0;
                if (((a.sx > a.sz) != turned) != (p.w > p.h)) ++rot;
            }
            const std::size_t before = parts_[part].pieces.size();
            for (const auto& piece : pieces) {
                double dx = piece.dx, dy = piece.dy;
                for (int q = 0; q < ((rot % 4) + 4) % 4; ++q) { // clockwise on the map
                    const double t = dx;
                    dx = -dy;
                    dy = t;
                }
                std::string key = piece.asset;
                if (key == "pillar" && slabAsset("pillar_" + style_.wall) >= 0) key = "pillar_" + style_.wall;
                // The one behind a sanctum's altar towers over it.
                if (key == "statue" && ground > kFloorTop) key = "statue_big";
                place(part, key, cx + dx, cy + dy, ground + piece.up, rot + piece.turn);
            }
            dress(part, p, cx, cy, rot, ground);
            // A chest stays at the foot of its bed when the bed moves off a wall.
            if (const auto bed = feet_.find({static_cast<int>(cx), static_cast<int>(cy)});
                p.kind == "chest" && bed != feet_.end())
                nudge(part, before, bed->second);
            const bool row = p.kind == "bookshelf" || p.kind == "shelf" || p.kind == "weaponrack";
            const auto moved = clearWalls(parts_[part].pieces, before, up_.has(cx, cy) ? up_.left : 0, row, rot);
            if (p.kind == "bed" || p.kind == "bunk") {
                const auto& back = kSides[static_cast<std::size_t>(rot & 3)];
                feet_[{static_cast<int>(std::floor(cx - back[0] * 1.5)),
                       static_cast<int>(std::floor(cy - back[1] * 1.5))}] = moved;
            }
            if (p.kind == "bed" || p.kind == "doublebed") bedside(p, rot, moved);
        }
        fillRooms();
        dressWalls();
        dressRooms();
        scatterGround();
    }

    // A tree or a bush: pines in stands of their own, a bare one now and then, each turned its own way.
    void plant(bool tree, double cx, double cy) {
        const int x = static_cast<int>(cx), y = static_cast<int>(cy);
        const std::size_t part = partAt(x, y), before = parts_[part].pieces.size();
        const int kind = roll(m_.options.seed + 67, x, y), turn = roll(m_.options.seed + 71, x, y) % 4;
        if (!tree) {
            place(part, kind < 40 ? "bush" : kind < 70 ? "bush_b" : "bush_c", cx, cy, kFloorTop, turn);
            return;
        }
        const bool pines = roll(m_.options.seed + 73, x / 6, y / 6) < 45;
        if (kind < 7) {
            place(part, "tree_dead", cx, cy, kFloorTop, turn);
        } else if (pines != (kind >= 88)) {
            place(part, "pine_trunk", cx, cy, kFloorTop, turn);
            place(part, "pine_top", cx, cy, kFloorTop + 1.2, turn);
        } else {
            place(part, "tree", cx, cy, kFloorTop, turn);
        }
        clearWalls(parts_[part].pieces, before, 0, false, 0);
    }

    static const SlabAsset& sizeOf(const char* key) {
        return slabAssets()[static_cast<std::size_t>(std::max(0, slabAsset(key)))];
    }
    // Lengths of rug end to end along a line `length` long, overlapping a little.
    void runner(const char* key, double cx, double cy, double length, bool flat) {
        const SlabAsset& a = sizeOf(key);
        const double one = std::min(length, std::max(a.sx, a.sz));
        const int n = std::max(1, static_cast<int>(std::ceil(length / one - 0.05)));
        for (int i = 0; i < n; ++i) {
            const double along = n == 1 ? 0 : (one - length) / 2 + i * (length - one) / (n - 1);
            const double x = cx + (flat ? along : 0), y = cy + (flat ? 0 : along);
            place(partAt(static_cast<int>(x), static_cast<int>(y)), key, x, y, kFloorTop + 0.02 * (i % 2),
                  (flat ? 1 : 0) + (a.sx > a.sz ? 1 : 0));
        }
    }
    // What things stand on: the floor, or a dais.
    double groundAt(double x, double y) const {
        for (const auto& p : m_.props)
            if (p.kind == "dais" && x > p.x && x < p.x + p.w && y > p.y && y < p.y + p.h)
                return kFloorTop + sizeOf("dais").sy;
        return kFloorTop;
    }

    // Small things on tables, bars and altars (#511), different on each but the same every time.
    void dress(std::size_t part, const GenProp& p, double cx, double cy, int rot, double ground) {
        const auto put = [&](const std::string& key, double dx, double dy, double up, int turn) {
            for (int q = 0; q < ((rot % 4) + 4) % 4; ++q) {
                const double t = dx;
                dx = -dy;
                dy = t;
            }
            place(part, key, cx + dx, cy + dy, ground + up, rot + turn);
        };
        const int px = static_cast<int>(p.x), py = static_cast<int>(p.y);
        const auto dice = [&](int n) { return roll(m_.options.seed + 977u * static_cast<std::uint32_t>(n), px, py); };
        const auto pick = [&](const std::vector<const char*>& from, int n) {
            return std::string(from[static_cast<std::size_t>(dice(n)) % from.size()]);
        };
        static const std::vector<const char*> kMeal = {"plate", "stew", "beer", "wine", "bread", "beer", "cheese"};
        static const std::vector<const char*> kCooking = {"garlic", "bread", "cheese", "pie", "jug"};
        static const std::vector<const char*> kBar = {"bottle_a", "beer",   "bottle_b", "jug",
                                                      "pitcher",  "candle", "wine"};
        const GenRoom* room = roomAt(cx, cy);
        if (p.kind == "table" || p.kind == "roundtable") {
            const bool round = p.kind == "roundtable",
                       kitchen = room && (room->name == "Kitchen" || room->name == "Galley");
            const double top = sizeOf(round ? "roundtable" : "table").sy;
            static constexpr std::array<std::array<double, 2>, 4> kPlaces = {
                {{-0.5, -0.24}, {0.5, -0.24}, {-0.5, 0.24}, {0.5, 0.24}}};
            static constexpr std::array<std::array<double, 2>, 4> kRound = {
                {{-0.42, 0}, {0.42, 0}, {0, -0.42}, {0, 0.42}}};
            const bool roast = kitchen && !round; // on one end, with a knife by the bread on the other
            if (roast) {
                put("pig_roast", -0.5, 0, top, 0);
                put("knife", 0.12, 0.1, top, 0);
            }
            static const std::set<std::string> kOffDuty = {"Guard post", "Gatehouse", "Barracks", "Back room"};
            const bool game = room && kOffDuty.count(room->name) && dice(7) < 70; // cards on one end
            if (game) put(dice(8) % 2 ? "cards" : "board_game", round ? 0 : -0.45, 0, top, 0);
            for (int i = 0; i < 4; ++i) {
                if ((roast || (game && !round)) && i % 2 == 0) continue;
                const auto& at = (round ? kRound : kPlaces)[static_cast<std::size_t>(i)];
                if (dice(i) < 75) put(pick(kitchen ? kCooking : kMeal, i + 10), at[0], at[1], top, i);
            }
            if (roast)
                put("bread_long", 0.05, -0.25, top, 0);
            else if (!game || !round)
                put(dice(5) < 65 ? "candle" : "pitcher", 0, 0, top, 0);
            if (round) // the seats its drawing shows
                for (const double sx : {-0.75, 0.75})
                    for (const double sy : {-0.75, 0.75}) put("stool", sx, sy, 0, 0);
        } else if (p.kind == "bar") {
            const int n = static_cast<int>(std::lround(std::max(p.w, p.h)));
            for (int i = 0; i < n; ++i)
                if (dice(i) < 85)
                    put(pick(kBar, i + 20), i + 0.5 - n / 2.0, dice(i + 40) % 2 ? 0.15 : -0.15, sizeOf("bar").sy, 0);
        } else if (p.kind == "altar") {
            const double top = 2 * sizeOf("altar").sy, end = std::max(p.w, p.h) > 1.5 ? 1.1 : 0.34;
            put("openbook", 0, 0, top, 2);
            for (const double x : {-end, end}) put("candle", x, 0, top, 0);
        }
    }

    // A small table with a candle by a bed's head, where that square is free.
    void nudge(std::size_t part, std::size_t first, std::pair<double, double> by) {
        auto& pieces = parts_[part].pieces;
        for (std::size_t i = first; i < pieces.size(); ++i) {
            pieces[i].x += by.first;
            pieces[i].z -= by.second;
        }
    }
    void bedside(const GenProp& p, int rot, std::pair<double, double> moved) {
        const int x0 = static_cast<int>(p.x), y0 = static_cast<int>(p.y);
        const int x1 = static_cast<int>(p.x + p.w), y1 = static_cast<int>(p.y + p.h); // its last squares
        const int hx = rot % 4 == 1 ? x1 : x0, hy = rot % 4 == 2 ? y1 : y0;
        const GenRoom* room = roomAt(hx + 0.5, hy + 0.5);
        for (const bool after : {false, true}) {
            const int x = rot % 2 ? hx : after ? x1 + 1 : x0 - 1, y = rot % 2 ? (after ? y1 + 1 : y0 - 1) : hy;
            if (!room || roomAt(x + 0.5, y + 0.5) != room || bedsides_.count({x, y})) continue;
            const bool taken =
                std::any_of(m_.props.begin(), m_.props.end(),
                            [&](const GenProp& q) {
                                return q.kind != "rug" && x + 1 > q.x && q.x + q.w > x && y + 1 > q.y && q.y + q.h > y;
                            }) ||
                std::any_of(doors_.begin(), doors_.end(),
                            [&](const Unit& d) { return std::abs(d.x - x) + std::abs(d.y - y) <= 1; });
            if (taken) continue;
            bedsides_.insert({x, y});
            const std::size_t part = partAt(x, y);
            const std::size_t before = parts_[part].pieces.size();
            place(part, "sidetable", x + 0.5, y + 0.5, kFloorTop, 0);
            place(part, "candle", x + 0.5, y + 0.5, kFloorTop + sizeOf("sidetable").sy, 0);
            nudge(part, before, moved);
            clearWalls(parts_[part].pieces, before, up_.has(x, y) ? up_.left : 0, false, 0);
            if (p.kind == "bed") return;
        }
    }

    // Kitchens, stables and smithies get more than their drawing shows (#511), only in the slab: against the walls'
    // own faces, clear of the ways in, and never cutting a part of the room off.
    struct Taken {
        Box box;
        double low, high; // above the floor
    };
    struct Fill {
        const GenRoom* room;
        bool loose; // a cave's room: the open floor in its box
        std::vector<Taken> taken;
        std::vector<std::pair<int, int>> ways; // the squares inside its doors and openings
        int salt = 0;
    };
    struct Spot {
        double x, y; // its middle
        int look;    // away from the wall
    };
    static bool meet(const Box& a, const Box& b) {
        return std::min(a.x1, b.x1) - std::max(a.x0, b.x0) > 0.01 && std::min(a.y1, b.y1) - std::max(a.y0, b.y0) > 0.01;
    }
    // How far the wall on a square's `side` stands into it; less than 0 when there's none.
    double wallInset(int x, int y, int side) const {
        const Unit u = side == 0   ? unitBetween(x, y - 1, x, y)
                       : side == 1 ? unitBetween(x, y, x + 1, y)
                       : side == 2 ? unitBetween(x, y, x, y + 1)
                                   : unitBetween(x - 1, y, x, y);
        if (!walls_.count(u)) return -1;
        if (shipSide(u)) return 0.5;
        return u.x == x && u.y == y ? 0.5 : 0;
    }
    // A room's own square. Caves, mines and camps don't mark theirs: there it's the open floor in its box.
    bool ownSquare(const Fill& f, int x, int y) const {
        const GenRoom& r = *f.room;
        if (!f.loose) return roomAt(x, y) == &r;
        return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h && !roomAt(x, y) &&
               (m_.tile(x, y) == kFloor || m_.tile(x, y) == kGround || m_.tile(x, y) == kWood);
    }
    bool within(const Fill& f, const Box& b) const {
        for (int y = static_cast<int>(std::floor(b.y0 + 0.01)); y < b.y1 - 0.01; ++y)
            for (int x = static_cast<int>(std::floor(b.x0 + 0.01)); x < b.x1 - 0.01; ++x)
                if (!ownSquare(f, x, y)) return false;
        return true;
    }
    Fill startFill(const GenRoom& r) const {
        Fill f{&r, true, {}, {}, 0};
        for (int y = r.y; y < r.y + r.h; ++y)
            for (int x = r.x; x < r.x + r.w; ++x) f.loose = f.loose && roomAt(x, y) != &r;
        const Box all{r.x + 0.0, r.y + 0.0, r.x + r.w + 0.0, r.y + r.h + 0.0};
        const bool upper = up_.has(r.x, r.y); // drawn beside the ground floor, standing on it
        for (const auto& part : parts_)
            for (const auto& p : part.pieces) {
                const double low = p.y - kFloorTop - (upper ? kStorey : 0);
                const double high = low + slabAssets()[static_cast<std::size_t>(p.asset)].sy;
                const Box b = boxOf(p, upper ? up_.left : 0);
                if (high > 0.02 && (!upper || low > -0.6) && meet(b, all)) f.taken.push_back({b, low, high});
            }
        for (int y = r.y; y < r.y + r.h; ++y)
            for (int x = r.x; x < r.x + r.w; ++x)
                for (int side = 0; side < 4; ++side) {
                    const auto& to = kSides[static_cast<std::size_t>(side)];
                    if (ownSquare(f, x, y) && !ownSquare(f, x + to[0], y + to[1]) && wallInset(x, y, side) < 0)
                        f.ways.emplace_back(x, y);
                }
        // Up or down some stairs.
        for (const auto& p : m_.props)
            if (p.kind == "stairs" && meet({p.x - 1, p.y - 1, p.x + p.w + 1, p.y + p.h + 1}, all))
                for (int y = static_cast<int>(p.y) - 1; y < p.y + p.h + 1; ++y)
                    for (int x = static_cast<int>(p.x) - 1; x < p.x + p.w + 1; ++x)
                        if (ownSquare(f, x, y)) f.ways.emplace_back(x, y);
        return f;
    }
    // The squares one can stand in, and those of them reached from the way in.
    std::set<std::pair<int, int>> openSquares(const Fill& f) const {
        std::set<std::pair<int, int>> out;
        const GenRoom& r = *f.room;
        for (int y = r.y; y < r.y + r.h; ++y)
            for (int x = r.x; x < r.x + r.w; ++x) {
                if (!ownSquare(f, x, y)) continue;
                double full = 0;
                for (const auto& t : f.taken)
                    if (t.low < 0.6 && t.high > 0.25)
                        full += std::max(0.0, std::min(t.box.x1, x + 1.0) - std::max(t.box.x0, x + 0.0)) *
                                std::max(0.0, std::min(t.box.y1, y + 1.0) - std::max(t.box.y0, y + 0.0));
                if (full <= 0.55) out.insert({x, y});
            }
        return out;
    }
    static std::set<std::pair<int, int>> reached(const Fill& f, const std::set<std::pair<int, int>>& open) {
        std::set<std::pair<int, int>> out;
        std::vector<std::pair<int, int>> next;
        const auto visit = [&](std::pair<int, int> at) {
            if (open.count(at) && out.insert(at).second) next.push_back(at);
        };
        if (!f.ways.empty())
            visit(f.ways.front());
        else if (!open.empty())
            visit(*open.begin());
        while (!next.empty()) {
            const auto [x, y] = next.back();
            next.pop_back();
            for (const auto& to : kSides) visit({x + to[0], y + to[1]});
        }
        return out;
    }
    bool fits(Fill& f, const Box& b, double low, double high) const {
        if (!within(f, b)) return false;
        for (const auto& t : f.taken)
            if (low < t.high - 0.01 && high > t.low + 0.01 && meet(b, t.box)) return false;
        for (const auto& [x, y] : f.ways)
            if (!f.loose && meet(b, {x + 0.0, y + 0.0, x + 1.0, y + 1.0})) return false;
        if (low > 0.6 || (f.loose && high < 0.25)) return true;
        const auto before = reached(f, openSquares(f));
        f.taken.push_back({b, low, high});
        const auto open = openSquares(f);
        const auto after = reached(f, open);
        f.taken.pop_back();
        return std::all_of(before.begin(), before.end(),
                           [&](const auto& at) { return !open.count(at) || after.count(at); });
    }
    int fillDice(Fill& f) const {
        return roll(m_.options.seed + 7919u * static_cast<std::uint32_t>(++f.salt), f.room->x, f.room->y);
    }

    // The best place along a wall for something `w` wide and `d` deep, `low` above the floor.
    template <class Score>
    std::optional<Spot> against(Fill& f, double w, double d, double low, double high, const Score& score) const {
        struct Try {
            double points;
            Spot spot;
            Box box;
        };
        std::vector<Try> tries;
        const GenRoom& r = *f.room;
        for (int side = 0; side < 4; ++side) {
            const bool flat = side % 2 == 0;
            const int along0 = flat ? r.x : r.y, along1 = along0 + (flat ? r.w : r.h);
            const int line0 = flat ? r.y : r.x, line1 = line0 + (flat ? r.h : r.w);
            for (int line = line0; line < line1; ++line)
                for (double t = along0; t + w < along1 + 0.01; t += 0.125) {
                    double face = -1;
                    bool wall = true;
                    for (int k = static_cast<int>(std::floor(t + 0.01)); wall && k < t + w - 0.01; ++k) {
                        const int x = flat ? k : line, y = flat ? line : k;
                        const double inset = ownSquare(f, x, y) ? wallInset(x, y, side) : -1;
                        wall = inset >= 0 && (face < 0 || face == inset);
                        face = inset;
                    }
                    if (!wall || face < 0) continue;
                    const double from = side == 0 || side == 3 ? line + face : line + 1 - face - d;
                    const Box b = flat ? Box{t, from, t + w, from + d} : Box{from, t, from + d, t + w};
                    const Spot s{(b.x0 + b.x1) / 2, (b.y0 + b.y1) / 2, (side + 2) % 4};
                    tries.push_back({score(s), s, b});
                }
        }
        std::stable_sort(tries.begin(), tries.end(), [](const Try& a, const Try& b) { return a.points > b.points; });
        for (const auto& t : tries)
            if (fits(f, t.box, low, high)) {
                f.taken.push_back({t.box, low, high});
                filled_.push_back({t.box, low, high});
                return t.spot;
            }
        return std::nullopt;
    }
    // A piece `along` the wall from the spot's middle and `in` from it.
    void placeAt(const Spot& s, const std::string& key, double along, double in, double up, int turn = 0) {
        const auto& a = kSides[static_cast<std::size_t>((s.look + 1) % 4)];
        const auto& i = kSides[static_cast<std::size_t>(s.look)];
        const double x = s.x + a[0] * along + i[0] * in, y = s.y + a[1] * along + i[1] * in;
        place(partAt(static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y))), key, x, y, kFloorTop + up,
              s.look + turn);
    }
    // One piece against a wall, or hanging on it; `turn` for those that lean on it with their side.
    template <class Score>
    bool stand(Fill& f, const char* key, const Score& score, double low = 0, int turn = 0) {
        const SlabAsset& a = sizeOf(key);
        const auto s = against(f, (turn % 2 ? a.sz : a.sx) + 0.04, turn % 2 ? a.sx : a.sz, low, low + a.sy, score);
        if (s) placeAt(*s, key, 0, 0, low, turn);
        return s.has_value();
    }
    // Loose on the floor, close to something.
    bool beside(Fill& f, const char* key, double x, double y) {
        const SlabAsset& a = sizeOf(key);
        const int first = fillDice(f) % 8;
        for (double by = 0.5; by < 1.4; by += 0.15)
            for (int n = 0; n < 8; ++n) {
                const double angle = (first + n) * 3.14159265358979 / 4;
                const double cx = x + by * std::cos(angle), cy = y + by * std::sin(angle);
                const Box b{cx - a.sx / 2, cy - a.sz / 2, cx + a.sx / 2, cy + a.sz / 2};
                if (!wallsNear(b).empty() || !fits(f, b, 0, a.sy)) continue;
                f.taken.push_back({b, 0, a.sy});
                place(partAt(static_cast<int>(cx), static_cast<int>(cy)), key, cx, cy, kFloorTop, 0);
                return true;
            }
        return false;
    }
    int openPercent(const Fill& f) const {
        int all = 0;
        for (int y = f.room->y; y < f.room->y + f.room->h; ++y)
            for (int x = f.room->x; x < f.room->x + f.room->w; ++x) all += ownSquare(f, x, y);
        return all ? static_cast<int>(openSquares(f).size()) * 100 / all : 0;
    }
    // One piece anywhere on the floor, turned any way.
    bool scatter(Fill& f, const char* key) {
        const SlabAsset& a = sizeOf(key);
        const GenRoom& r = *f.room;
        for (int n = 0; n < 24; ++n) {
            const int turn = fillDice(f) % 4;
            const double w = turn % 2 ? a.sz : a.sx, d = turn % 2 ? a.sx : a.sz;
            if (w > r.w || d > r.h) continue;
            const double x = r.x + w / 2 + (r.w - w) * fillDice(f) / 99.0;
            const double y = r.y + d / 2 + (r.h - d) * fillDice(f) / 99.0;
            const Box b{x - w / 2, y - d / 2, x + w / 2, y + d / 2};
            if (!wallsNear(b).empty() || !fits(f, b, 0, a.sy)) continue;
            f.taken.push_back({b, 0, a.sy});
            place(partAt(static_cast<int>(x), static_cast<int>(y)), key, x, y, kFloorTop, turn);
            return true;
        }
        return false;
    }
    // Things for the floor along the walls, in the corners first, until the room is comfortably full.
    void clutter(Fill& f, const std::vector<const char*>& keys, int keep = 40) {
        const GenRoom& r = *f.room;
        for (const char* key : keys) {
            if (openPercent(f) < keep) return;
            const int corner = fillDice(f) % 4;
            const double x = corner % 2 ? r.x + r.w : r.x, y = corner / 2 ? r.y + r.h : r.y;
            stand(f, key, [&](const Spot& s) { return -std::hypot(s.x - x, s.y - y); });
        }
    }
    const GenProp* findProp(const GenRoom& r, const std::set<std::string>& kinds) const {
        for (const auto& p : m_.props)
            if (kinds.count(p.kind) && roomAt(p.x + p.w / 2, p.y + p.h / 2) == &r) return &p;
        return nullptr;
    }

    void fillKitchen(const GenRoom& r) {
        Fill f = startFill(r);
        const GenProp* oven = findProp(r, {"oven", "hearth"});
        const double ox = oven ? oven->x + oven->w / 2 : r.x + r.w / 2.0;
        const double oy = oven ? oven->y + oven->h / 2 : r.y + r.h / 2.0;
        const auto close = [&](const Spot& s) { return -std::hypot(s.x - ox, s.y - oy); };
        const auto away = [&](const Spot& s) { return std::hypot(s.x - ox, s.y - oy); };
        if (oven) { // what tends the fire
            stand(f, "fire_tools", close, 0.6);
            stand(f, "logs", close);
        }
        // A counter under racks of pots, with what's being cooked.
        static const std::vector<const char*> kPrep = {"carrots", "eggs",  "spice_a", "greens", "garlic",
                                                       "cheese",  "bread", "spice_b", "pie",    "jug"};
        const SlabAsset& top = sizeOf("counter");
        for (int n = r.w * r.h >= 12 ? 3 : 2; n > 0; --n) {
            const auto s = against(f, n + 0.12, top.sz, 0, 2, away);
            if (!s) continue;
            const int first = fillDice(f), roast = n > 1 ? n - 1 : -1; // not under the pots
            for (int i = 0; i < n; ++i) {
                const double along = i - (n - 1) / 2.0;
                placeAt(*s, "counter", along, 0, 0);
                if (i == roast) {
                    placeAt(*s, "pig_roast", along + 0.05, 0, top.sy, 1);
                    continue;
                }
                for (const int k : {0, 1})
                    placeAt(*s, kPrep[static_cast<std::size_t>(first + i * 2 + k) % kPrep.size()],
                            along + k * 0.5 - 0.25, 0, top.sy);
            }
            const auto hang = [&](const char* key, double along, double up) {
                placeAt(*s, key, along, (sizeOf(key).sz - top.sz) / 2, up);
            };
            hang("rack_pots", n > 2 ? -0.85 : n > 1 ? -0.5 : 0, 1.08);
            if (n > 2) hang("rack_jars", 0.75, 1.3);
            break;
        }
        clutter(f, {"sacks_big", "crate_food", "apples", "baskets", "bucket", "pumpkin", "broom"});
        if (oven) stand(f, "ash_bucket", close);
        stand(f, "rack_jars", away, 1.3);
    }

    void fillSmithy(const GenRoom& r) {
        Fill f = startFill(r);
        const GenProp* forge = findProp(r, {"forge"});
        const GenProp* anvil = findProp(r, {"anvil"});
        const double fx = forge ? forge->x + forge->w / 2 : r.x + r.w / 2.0;
        const double fy = forge ? forge->y + forge->h / 2 : r.y + r.h / 2.0;
        const auto close = [&](const Spot& s) { return -std::hypot(s.x - fx, s.y - fy); };
        const auto away = [&](const Spot& s) { return std::hypot(s.x - fx, s.y - fy); };
        stand(f, "bellows", close, 0.5);
        stand(f, "fire_tools", close, 0.6);
        stand(f, "coal", close);
        if (anvil) beside(f, "bucket", anvil->x + anvil->w / 2, anvil->y + anvil->h / 2); // to quench in
        // What's finished, on show.
        stand(f, "weapon_table", away);
        stand(f, "sword_shield", away, 1.05);
        // A counter with the tools under an empty rack.
        const SlabAsset& top = sizeOf("counter");
        if (const auto s = against(f, 1.12, top.sz, 0, 2, close)) {
            placeAt(*s, "counter", 0, 0, 0);
            placeAt(*s, "hammer", -0.22, 0.05, top.sy);
            placeAt(*s, fillDice(f) % 2 ? "sword_flat" : "knife", 0.2, -0.05, top.sy, 1);
            placeAt(*s, "rack_empty", 0, (sizeOf("rack_empty").sz - top.sz) / 2, 1.08);
        }
        clutter(f, {"armorstand", "crate_small", "logs", "ash_bucket", "crate_small"});
        if (openPercent(f) >= 40) stand(f, "wheel", away, 0, 1);
    }

    // Stalls along a stable's longest clear wall, with straw and a bucket in each. They take the place of its drawn
    // hay, troughs and barrels; false when there's no room for them.
    bool placeStalls(const GenRoom& r) {
        static const std::set<std::string> kReplaced = {"hay", "trough", "barrel"};
        const Fill f = startFill(r);
        constexpr double kDeep = 2.0; // as long as a fence
        struct Run {
            int side = 0, line = 0, from = 0, length = 0;
            double face = 0;
        } best;
        for (int side = 0; side < 4; ++side) {
            const bool flat = side % 2 == 0, low = side == 0 || side == 3;
            const int along0 = flat ? r.x : r.y, along1 = along0 + (flat ? r.w : r.h);
            const int line = low ? (flat ? r.y : r.x) : (flat ? r.y + r.h : r.x + r.w) - 1;
            Run run;
            for (int k = along0; k < along1; ++k) {
                const double face = wallInset(flat ? k : line, flat ? line : k, side);
                const double from = low ? line + face : line + 1 - face - kDeep;
                const Box b =
                    flat ? Box{k + 0.0, from, k + 1.0, from + kDeep} : Box{from, k + 0.0, from + kDeep, k + 1.0};
                const double aisle = low ? from + kDeep : from - 1;
                const Box next =
                    flat ? Box{k + 0.0, aisle, k + 1.0, aisle + 1} : Box{aisle, k + 0.0, aisle + 1, k + 1.0};
                bool good = face >= 0 && within(f, b) && within(f, next);
                for (const auto& [x, y] : f.ways) good = good && !meet(b, {x + 0.0, y + 0.0, x + 1.0, y + 1.0});
                for (const auto& p : m_.props)
                    good = good && (kReplaced.count(p.kind) || !meet(b, {p.x, p.y, p.x + p.w, p.y + p.h}));
                if (!good || (run.length > 0 && face != run.face)) run = {};
                if (!good) continue;
                if (run.length == 0) run = {side, line, k, 0, face};
                if (++run.length > best.length) best = run;
            }
        }
        if (best.length < 3) return false;
        const bool flat = best.side % 2 == 0, low = best.side == 0 || best.side == 3;
        // Fenced at an end that isn't the room's own wall.
        const auto edge = [&](int k, int side) { return wallInset(flat ? k : best.line, flat ? best.line : k, side); };
        const double before = edge(best.from, flat ? 3 : 0), after = edge(best.from + best.length - 1, flat ? 1 : 2);
        const double a0 = best.from + (before < 0 ? 0.09 : before);
        const double a1 = best.from + best.length - (after < 0 ? 0.09 : after);
        const int n = std::max(2, static_cast<int>((a1 - a0) / 1.9)), look = (best.side + 2) % 4;
        const double each = (a1 - a0) / n, wall = low ? best.line + best.face : best.line + 1 - best.face;
        const auto put = [&](const char* key, double along, double in, int turn) {
            const double across = low ? wall + in : wall - in;
            const double x = flat ? along : across, y = flat ? across : along;
            place(partAt(static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y))), key, x, y, kFloorTop,
                  look + turn);
        };
        for (int i = 0; i <= n; ++i)
            if ((i > 0 && i < n) || (i == 0 && before < 0) || (i == n && after < 0))
                put("fence", a0 + i * each, kDeep / 2, 1);
        for (int i = 0; i < n; ++i) {
            const double from = a0 + i * each;
            const int dice = roll(m_.options.seed + 31u * static_cast<std::uint32_t>(i), r.x, r.y);
            put("hay", from + each / 2, 0.36, 0);
            if (dice % 2) put("hay", from + each / 2 + 0.1, 1.05, 2);
            put("bucket", from + 0.4, kDeep - 0.45, 0);
            if (each > 1.85) put("railing", from + 0.62, kDeep - 0.09, 0); // the rest is its way in
        }
        stalled_.insert(&r);
        return true;
    }

    void fillStable(const GenRoom& r) {
        Fill f = startFill(r);
        const auto any = [&](const Spot& s) {
            return static_cast<double>(roll(m_.options.seed, static_cast<int>(s.x * 8), static_cast<int>(s.y * 8)));
        };
        clutter(f, {"haystack", "barrel", "sack_a", "shovel", "broom", "baskets"});
        if (openPercent(f) >= 40) stand(f, "wheel", any, 0, 1);
        stand(f, "rack_empty", any, 1.05);
    }

    // The rooms that have their own layout, before the lights.
    void fillRooms() {
        for (const auto& r : m_.rooms) {
            if (up_.has(r.x, r.y)) continue;
            if (r.name == "Kitchen") fillKitchen(r);
            if (r.name == "Smithy" || r.name == "Forge") fillSmithy(r);
            if (r.name == "Stables") fillStable(r);
        }
    }

    // What suits every other room, round what's there.
    void dressRooms() {
        for (const auto& r : m_.rooms) {
            const RoomDressing* d = roomDressing(r.name);
            if (!d || (r.name == "Bedroom" && r.w * r.h < 9)) continue;
            Fill f = startFill(r);
            const int area = r.w * r.h;
            const auto some = [&](const std::vector<const char*>& from, int most) { // starting at a different one
                std::vector<const char*> out;
                if (from.empty()) return out;
                const int first =
                    r.name == "Library" || r.name == "Treasury" ? 0 : fillDice(f) * static_cast<int>(from.size()) / 100;
                for (int i = 0; i < std::min(most, static_cast<int>(from.size())); ++i)
                    out.push_back(from[static_cast<std::size_t>(first + i) % from.size()]);
                return out;
            };
            for (const char* key : some(d->hung, std::clamp(area / 12, 1, 4))) {
                const double x = r.x + r.w * fillDice(f) / 99.0, y = r.y + r.h * fillDice(f) / 99.0;
                const double low = std::max(0.0, std::min(1.0, 1.95 - sizeOf(key).sy));
                stand(f, key, [&](const Spot& s) { return -std::hypot(s.x - x, s.y - y); }, low);
            }
            clutter(f, some(d->floor, r.name == "Bedroom" ? 2 : std::clamp(area / 5, 2, 8)), 55);
            for (const char* key : some(d->loose, std::clamp(area / 9, r.name == "Campfire" ? 5 : 1, 7)))
                if (openPercent(f) >= 60) scatter(f, key);
        }
    }

    // Undergrowth and stones on open ground and in caves, clear of everything else.
    void scatterGround() {
        static const std::vector<const char*> kGreen = {"fern",  "fern_big", "berry_bush", "mushrooms_b", "rock_small",
                                                        "stump", "fern",     "roots",      "rock_moss",   "roses"},
                                              kCave = {"rock_small", "pebbles", "rock_moss", "mushroom_big", "pebbles"};
        const bool wild = m_.options.type == MapType::Forest || m_.variant == "camp";
        std::vector<Taken> taken;
        for (const auto& part : parts_)
            for (const auto& p : part.pieces) {
                const double low = p.y - kFloorTop;
                if (low < 1.5 && low + slabAssets()[static_cast<std::size_t>(p.asset)].sy > 0.02)
                    taken.push_back({boxOf(p, 0), low, 9});
            }
        for (int y = 1; y + 1 < m_.height; ++y)
            for (int x = 1; x + 1 < m_.width; ++x) {
                const char tile = static_cast<char>(m_.tile(x, y));
                const bool cave = m_.options.type == MapType::Cave && tile == static_cast<char>(kFloor);
                if (up_.has(x, y) || (!cave && tile != static_cast<char>(kGround))) continue;
                if (roll(m_.options.seed + 53, x, y) >= (cave || wild ? 7 : 4)) continue;
                const auto& from = cave ? kCave : kGreen;
                const char* key = from[static_cast<std::size_t>(roll(m_.options.seed + 59, x, y)) % from.size()];
                const SlabAsset& a = sizeOf(key);
                const int turn = roll(m_.options.seed + 61, x, y) % 4;
                const double w = turn % 2 ? a.sz : a.sx, d = turn % 2 ? a.sx : a.sz;
                const double cx = x + 0.5, cy = y + 0.5;
                const Box b{cx - w / 2, cy - d / 2, cx + w / 2, cy + d / 2};
                bool clear = wallsNear({b.x0 - 0.3, b.y0 - 0.3, b.x1 + 0.3, b.y1 + 0.3}).empty();
                for (int sy = static_cast<int>(std::floor(b.y0)); clear && sy < b.y1; ++sy)
                    for (int sx = static_cast<int>(std::floor(b.x0)); clear && sx < b.x1; ++sx)
                        clear = m_.tile(sx, sy) == m_.tile(x, y) && !up_.has(sx, sy);
                for (const auto& t : taken) clear = clear && !meet(b, t.box);
                if (!clear) continue;
                taken.push_back({b, 0, 9});
                place(partAt(x, y), key, cx, cy, kFloorTop, turn);
            }
    }

    // Lights along the walls of rooms, spread out, and banners between them in the grand ones.
    void dressWalls() {
        const MapType type = m_.options.type;
        const char* light = type == MapType::Tavern   ? "wall_lantern"
                            : type == MapType::Temple ? "wall_lamp"
                            : type == MapType::Dungeon || type == MapType::Castle || type == MapType::Sewer
                                ? "wall_torch"
                                : nullptr;
        if (!light || m_.variant == "mine") return;
        static const std::set<std::string> kTall = {"bookshelf",  "wardrobe", "shelf",  "forge",  "oven",  "statue",
                                                    "weaponrack", "stairs",   "throne", "pillar", "hearth"};
        static const std::set<std::string> kGrand = {"Nave", "Sanctum", "Throne room", "Great hall"};
        std::map<const GenRoom*, std::vector<std::pair<int, int>>> lit, hung;
        for (const bool banners : {false, true})
            for (const auto& u : walls_) {
                const auto& out = kSides[static_cast<std::size_t>(u.side)];
                const int x = u.x + out[0], y = u.y + out[1]; // the square the wall looks at
                const GenRoom* room = roomAt(x, y);
                // Passages too, further apart, where they'd be dark.
                const bool passage = !room && !banners && m_.tile(x, y) == kFloor && type != MapType::Temple;
                if (passage) {
                    auto& mine = lit[nullptr];
                    const bool near = std::any_of(mine.begin(), mine.end(), [x = x, y = y](const auto& o) {
                        return std::abs(o.first - x) + std::abs(o.second - y) < 8;
                    });
                    const Box spot{x + 0.0, y + 0.0, x + 1.0, y + 1.0};
                    bool narrow = std::any_of(posts_.begin(), posts_.end(), // a wall takes half of the square itself
                                              [x = x, y = y](const Post& o) { return o.x == x && o.y == y; });
                    for (int side = 0; side < 4; ++side) narrow = narrow || walls_.count({x, y, side});
                    if (near || narrow || std::any_of(doors_.begin(), doors_.end(), [&](const Unit& d) {
                            return meet(spot, {d.x - 0.1, d.y - 0.1, d.x + 1.1, d.y + 1.1});
                        }))
                        continue;
                    const double deep = sizeOf(light).sz / 2;
                    place(partAt(x, y), light, x + 0.5 - out[0] * (0.5 - deep), y + 0.5 - out[1] * (0.5 - deep),
                          kFloorTop + 1.1, u.side);
                    mine.emplace_back(x, y);
                    continue;
                }
                if (!room ||
                    (banners && !kGrand.count(room->name) && !(m_.kind == "fine" && room->name == "Common room")))
                    continue;
                auto& mine = (banners ? hung : lit)[room];
                const auto far = [&](const std::vector<std::pair<int, int>>& from, int by) {
                    return std::all_of(from.begin(), from.end(), [&, x = x, y = y](const auto& o) {
                        return std::abs(o.first - x) + std::abs(o.second - y) >= by;
                    });
                };
                const int most = m_.kind == "dive" ? 1 : std::clamp(room->w * room->h / 16, 1, 10);
                if (static_cast<int>(mine.size()) >= most || !far(mine, 5) || (banners && !far(lit[room], 2))) continue;
                // Mid-room rather than in the corner, and not behind something tall.
                const bool flat = u.side % 2 == 0;
                const int along = flat ? x - room->x : y - room->y, length = flat ? room->w : room->h;
                if (length > 2 && (along == 0 || along == length - 1)) continue;
                if (std::any_of(m_.props.begin(), m_.props.end(), [&, x = x, y = y](const GenProp& p) {
                        const double by = p.kind == "statue" ? 0.9 : 0; // the big one fills the squares beside it
                        return kTall.count(p.kind) && x + 1 + by > p.x && p.x + p.w + by > x && y + 1 > p.y &&
                               p.y + p.h > y;
                    }))
                    continue;
                const Box here{x + 0.2, y + 0.2, x + 0.8, y + 0.8};
                const Box spot{std::min(here.x0, here.x0 - out[0] * 0.2), std::min(here.y0, here.y0 - out[1] * 0.2),
                               std::max(here.x1, here.x1 - out[0] * 0.2), std::max(here.y1, here.y1 - out[1] * 0.2)};
                if (std::any_of(filled_.begin(), filled_.end(),
                                [&](const Taken& t) { return t.high > 1.1 && meet(t.box, spot); }))
                    continue;
                const std::string key = banners ? (mine.size() % 2 ? "banner_b" : "banner_a") : light;
                const double deep = sizeOf(key.c_str()).sz / 2; // its back on the wall's face
                place(partAt(x, y), key, x + 0.5 - out[0] * (0.5 - deep), y + 0.5 - out[1] * (0.5 - deep),
                      kFloorTop + (banners ? 0.55 : 1.1), u.side);
                mine.emplace_back(x, y);
            }
    }

    struct Post {
        int x, y, sx, sy; // the square, and towards which corner of it
    };
    const GeneratedMap& m_;
    Style style_;
    int pw_, ph_, columns_ = 0, rows_ = 0;
    std::optional<ShipPlan> ship_;
    double floorLevel_ = 0; // the highest piece that counts as ground
    std::vector<MapSlabPart> parts_;
    std::set<Unit> walls_, doors_;
    std::set<std::pair<int, int>> bedsides_;
    std::set<std::pair<int, int>> footing_, holes_;                 // floor under walls; none over the stairs up
    std::map<std::pair<int, int>, std::pair<double, double>> feet_; // squares at the foot of beds that moved
    std::set<const GenRoom*> stalled_;                              // stables with stalls
    mutable std::vector<Taken> filled_;                             // what fillRooms put along the walls
    Upstairs up_;
    std::vector<Post> posts_;
    std::vector<const GenRoom*> tents_;
    std::map<std::string, int> skipped_;
    std::vector<std::string> secrets_;
};

} // namespace

const std::vector<SlabAsset>& slabAssets() {
    static const std::vector<SlabAsset> kAssets = {
#include "core/map_slab_pieces.inc"
    };
    return kAssets;
}

int slabAsset(const std::string& key) {
    static const std::map<std::string, int> kIndex = [] {
        std::map<std::string, int> index;
        for (const auto& a : slabAssets()) index.emplace(a.key, static_cast<int>(index.size()));
        return index;
    }();
    const auto it = kIndex.find(key);
    return it == kIndex.end() ? -1 : it->second;
}

std::string slabBytes(const std::vector<SlabPlacement>& pieces) {
    struct Spot {
        double x, y, z;
        int rot;
    };
    std::map<int, std::vector<Spot>> byAsset;
    double lowX = 1e9, lowY = 1e9, lowZ = 1e9;
    for (const auto& p : pieces) {
        const SlabAsset& a = slabAssets()[static_cast<std::size_t>(p.asset)];
        Spot s{p.x, p.y, p.z, p.rot};
        if (a.prop) { // its pivot: from the middle of its base, the offset turned with it
            const int q = (p.rot / 6) % 4;
            double ox = a.ox, oz = a.oz;
            for (int i = 0; i < q; ++i) { // clockwise from above
                const double t = ox;
                ox = oz;
                oz = -t;
            }
            s.x += (q % 2 ? a.sz : a.sx) / 2 - ox;
            s.z += (q % 2 ? a.sx : a.sz) / 2 - oz;
            s.y -= a.oy;
        }
        byAsset[p.asset].push_back(s);
        lowX = std::min(lowX, s.x);
        lowY = std::min(lowY, s.y);
        lowZ = std::min(lowZ, s.z);
    }
    std::string out;
    put(out, 0xD1CEFACEu, 4);
    put(out, 2, 2); // the format's version
    put(out, byAsset.size(), 2);
    put(out, 0, 2); // creatures: none
    for (const auto& [asset, placed] : byAsset) {
        putGuid(out, slabAssets()[static_cast<std::size_t>(asset)].id);
        put(out, placed.size(), 2);
        put(out, 0, 2);
    }
    const auto scaled = [](double v) {
        return static_cast<std::uint64_t>(std::clamp(std::lround(v * 100), 0L, 0x3FFFFL));
    };
    for (const auto& [asset, placed] : byAsset)
        for (const Spot& p : placed)
            put(out,
                scaled(p.x - lowX) | scaled(p.y - lowY) << 18 | scaled(p.z - lowZ) << 36 |
                    static_cast<std::uint64_t>(p.rot % 24) << 54,
                8);
    put(out, 0, 2); // as TaleSpire's own slabs end
    return out;
}

std::string slabCode(const std::vector<SlabPlacement>& pieces, std::size_t* packed) {
    const std::string data = slabBytes(pieces);
    const std::string z = zlibCompress(data);
    if (z.size() < 6) return "";
    std::string gz("\x1f\x8b\x08\0\0\0\0\0\0\x0a", 10);
    gz += z.substr(2, z.size() - 6); // the deflate data, without zlib's header and checksum
    put(gz, crc32(data), 4);
    put(gz, data.size(), 4);
    if (packed) *packed = gz.size();
    return base64Encode(gz);
}

MapSlab buildMapSlab(const GeneratedMap& map, std::size_t limit) {
    if (map.width <= 0 || map.height <= 0) return {};
    // The fewest parts that fit, as square as they come; even sizes, so the 2x2 tiles pair up.
    const auto side = [](int length, int n) { return std::max(2, ((length + n - 1) / n + 1) / 2 * 2); };
    for (int longer = 1, shorter = 1;;) {
        const int columns = map.width >= map.height ? longer : shorter;
        const int rows = map.width >= map.height ? shorter : longer;
        const int w = side(map.width, columns), h = side(map.height, rows);
        MapSlab slab = Builder(map, w, h).build();
        bool fits = true;
        for (auto& p : slab.parts) {
            std::size_t packed = 0;
            p.code = slabCode(p.pieces, &packed);
            fits = fits && packed <= limit;
            if (!fits) break;
        }
        if (fits || (w == 2 && h == 2)) return slab;
        if (longer > shorter)
            ++shorter;
        else
            ++longer;
    }
}

Slab mapSlabEntry(const MapSlab& slab, const std::string& mapName, MapType type) {
    Slab out;
    out.name = mapName + " slab";
    out.tags = {"battle-map", mapTypeKey(type)};
    out.description = "Built from the battle map " + mapName + ".";
    out.skipped = slab.skipped;
    out.secrets = slab.secrets;
    if (slab.parts.empty()) return out;
    out.code = slab.parts[0].code;
    if (slab.parts.size() < 2) return out;
    const MapSlabPart& first = slab.parts[0];
    for (const auto& p : slab.parts) {
        std::string where;
        const auto add = [&](int by, const char* more, const char* less) {
            if (by == 0) return;
            if (!where.empty()) where += " and ";
            where += std::to_string(std::abs(by));
            where += by > 0 ? more : less;
        };
        add(p.x - first.x, " right", " left");
        add(p.y - first.y, " down", " up");
        std::string text = std::to_string(p.w) + " x " + std::to_string(p.h) + " squares, ";
        if (&p == &first)
            text += "place it first";
        else
            text.append("its top left corner ").append(where).append(" of part 1's");
        out.parts.push_back({text, p.code});
    }
    return out;
}

} // namespace dnd
