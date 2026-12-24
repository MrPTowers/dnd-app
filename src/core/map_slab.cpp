#include "core/map_slab.h"

#include "core/map_furniture.h"
#include "core/own_background.h" // base64Encode
#include "core/pdf.h"            // zlibCompress

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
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
        {"mast", {{"mast", 0, 0, 0, 0}, {"mast_top", 0, 0, 0, 2}}},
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
    };
    static const std::vector<PropPiece> kNone;
    const auto it = kPieces.find(kind);
    return it == kPieces.end() ? kNone : it->second;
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
    Builder(const GeneratedMap& map, int partW, int partH) : m_(map), style_(styleFor(map)), pw_(partW), ph_(partH) {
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
        placeProps();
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
            if (s.y > 0) continue; // the floor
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
        const bool across = ax != bx;             // side by side
        if (inB) return {bx, by, across ? 3 : 0}; // looks back left or up at a
        return {ax, ay, across ? 1 : 2};          // looks right or down at b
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
        switch (m_.tile(x, y)) {
        case kFloor: return style_.floor;
        case kWater: return "water";
        case kGround: return "grass";
        case kPath: return "path";
        case kWood: return m_.options.type == MapType::Ship ? "ship" : "tavern";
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
                    place(partAt(static_cast<int>(cx), static_cast<int>(cy)), "tent", cx, cy, kFloorTop, tentTurn(r));
                }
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
            pieces.erase(std::remove_if(pieces.begin() + static_cast<std::ptrdiff_t>(first), pieces.end(),
                                        [&](const SlabPlacement& p) {
                                            const Box b = boxOf(p, moved);
                                            const auto near = wallsNear(b);
                                            return std::any_of(near.begin(), near.end(), [&](const Box& w) {
                                                return std::min({w.x1 - b.x0, b.x1 - w.x0, w.y1 - b.y0, b.y1 - w.y0}) >
                                                       0.1;
                                            });
                                        }),
                         pieces.end());
        return {dx, dy};
    }

    void placeProps() {
        for (const auto& p : m_.props) {
            const double cx = p.x + p.w / 2, cy = p.y + p.h / 2;
            if (std::any_of(tents_.begin(), tents_.end(), [&](const GenRoom* r) {
                    return cx > r->x && cx < r->x + r->w && cy > r->y && cy < r->y + r->h;
                }))
                continue; // under the tent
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
        dressWalls();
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
            for (int i = 0; i < 4; ++i) {
                const auto& at = (round ? kRound : kPlaces)[static_cast<std::size_t>(i)];
                if (dice(i) < 75) put(pick(kitchen ? kCooking : kMeal, i + 10), at[0], at[1], top, i);
            }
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
    std::vector<MapSlabPart> parts_;
    std::set<Unit> walls_, doors_;
    std::set<std::pair<int, int>> bedsides_;
    std::set<std::pair<int, int>> footing_, holes_;                 // floor under walls; none over the stairs up
    std::map<std::pair<int, int>, std::pair<double, double>> feet_; // squares at the foot of beds that moved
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
