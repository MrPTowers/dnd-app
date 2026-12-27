#include "core/map_generator.h"

#include "core/map_canvas.h"
#include "core/map_furniture.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <map>
#include <queue>
#include <set>

namespace dnd {

using json = nlohmann::json;

namespace {

struct TypeInfo {
    MapType type;
    const char* name;
    const char* key;
};
const TypeInfo kTypes[kMapTypeCount] = {
    {MapType::Dungeon, "Dungeon", "dungeon"},      {MapType::Cave, "Cave", "cave"},
    {MapType::Tavern, "Tavern / house", "tavern"}, {MapType::Forest, "Forest", "forest"},
    {MapType::Temple, "Temple / crypt", "temple"}, {MapType::Castle, "Castle / keep", "castle"},
    {MapType::Sewer, "Sewer / mine", "sewer"},     {MapType::Ship, "Ship / road camp", "ship"},
};

// The same numbers from the same seed everywhere (std's distributions differ between compilers): splitmix64.
struct Rng {
    std::uint64_t state;
    explicit Rng(std::uint32_t seed) : state(0x9E3779B97F4A7C15ull ^ (static_cast<std::uint64_t>(seed) << 17) ^ seed) {}
    std::uint32_t next() {
        state += 0x9E3779B97F4A7C15ull;
        std::uint64_t z = state;
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return static_cast<std::uint32_t>((z ^ (z >> 31)) >> 32);
    }
    int range(int lo, int hi) { // lo..hi, both in
        if (hi <= lo) return lo;
        return lo + static_cast<int>(next() % static_cast<std::uint32_t>(hi - lo + 1));
    }
    double unit() { return next() / 4294967296.0; }
    bool chance(double p) { return unit() < p; }
};

// Smooth noise from the seed (0..1), for tree cover and ragged cave walls.
double hashNoise(std::uint32_t seed, int x, int y) {
    std::uint32_t h =
        seed * 374761393u + static_cast<std::uint32_t>(x) * 668265263u + static_cast<std::uint32_t>(y) * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return ((h ^ (h >> 16)) & 0xffffff) / 16777216.0;
}
double valueNoise(std::uint32_t seed, double x, double y) {
    const int ix = static_cast<int>(std::floor(x)), iy = static_cast<int>(std::floor(y));
    const double fx = x - ix, fy = y - iy;
    const double sx = fx * fx * (3 - 2 * fx), sy = fy * fy * (3 - 2 * fy);
    const double a = hashNoise(seed, ix, iy), b = hashNoise(seed, ix + 1, iy), c = hashNoise(seed, ix, iy + 1),
                 d = hashNoise(seed, ix + 1, iy + 1);
    return (a + (b - a) * sx) + ((c + (d - c) * sx) - (a + (b - a) * sx)) * sy;
}

std::size_t at(const GeneratedMap& m, int x, int y) {
    return static_cast<std::size_t>(y) * static_cast<std::size_t>(m.width) + static_cast<std::size_t>(x);
}
bool inside(const GeneratedMap& m, int x, int y) { return x >= 0 && y >= 0 && x < m.width && y < m.height; }
bool walkable(const GeneratedMap& m, int x, int y) { return m.tile(x, y) != kRock; }

void setCell(GeneratedMap& m, int x, int y, std::uint8_t tile, int region) {
    if (!inside(m, x, y)) return;
    m.tiles[at(m, x, y)] = tile;
    m.region[at(m, x, y)] = tile == kRock ? -1 : region;
}
void carve(GeneratedMap& m, int x, int y, int region) { setCell(m, x, y, kFloor, region); }
void fill(GeneratedMap& m, std::uint8_t tile, int region) {
    for (int y = 0; y < m.height; ++y)
        for (int x = 0; x < m.width; ++x) setCell(m, x, y, tile, region);
}
void fillBox(GeneratedMap& m, int x0, int y0, int w, int h, std::uint8_t tile, int region) {
    for (int y = y0; y < y0 + h; ++y)
        for (int x = x0; x < x0 + w; ++x) setCell(m, x, y, tile, region);
}

// The edge between two cells side by side.
GenEdge edgeBetween(int ax, int ay, int bx, int by) {
    if (ax != bx) { // side by side: a vertical edge
        const int x = std::max(ax, bx);
        return {x, ay, x, ay + 1};
    }
    const int y = std::max(ay, by);
    return {ax, y, ax + 1, y};
}

struct Way {
    GenEdge edge;
    bool loop = false; // on an extra connection: may be a secret door
};

std::pair<int, int> centre(const GenRoom& r) { return {r.x + r.w / 2, r.y + r.h / 2}; }

bool boxesClear(const GenRoom& r, const std::vector<GenRoom>& rooms, int gap) {
    return std::none_of(rooms.begin(), rooms.end(), [&](const GenRoom& o) {
        return r.x < o.x + o.w + gap && o.x < r.x + r.w + gap && r.y < o.y + o.h + gap && o.y < r.y + r.h + gap;
    });
}

// Rooms dropped at random in the area (x0, y0)-(x1, y1), `gap` squares apart from each other and from `others`.
std::vector<GenRoom> placeRooms(Rng& rng, int count, int minSide, int maxSide, int gap, int x0, int y0, int x1, int y1,
                                const std::vector<GenRoom>& others = {},
                                const std::function<bool(const GenRoom&)>& fits = nullptr) {
    std::vector<GenRoom> rooms;
    for (int attempt = 0; attempt < count * 80 && static_cast<int>(rooms.size()) < count; ++attempt) {
        GenRoom r;
        r.w = rng.range(minSide, maxSide);
        r.h = rng.range(minSide, maxSide);
        if (x0 + r.w > x1 || y0 + r.h > y1) continue;
        r.x = rng.range(x0, x1 - r.w);
        r.y = rng.range(y0, y1 - r.h);
        if (boxesClear(r, rooms, gap) && boxesClear(r, others, gap) && (!fits || fits(r))) rooms.push_back(r);
    }
    return rooms;
}

using Links = std::vector<std::pair<std::size_t, std::size_t>>;

// Joins the rooms: a tree over their middles (every room reached), then a few loops. The tree comes first.
Links linkRooms(Rng& rng, const std::vector<GenRoom>& rooms, double loopChance, std::size_t* treeSize = nullptr) {
    const std::size_t n = rooms.size();
    Links edges;
    const auto dist = [&](std::size_t a, std::size_t b) {
        const auto [ax, ay] = centre(rooms[a]);
        const auto [bx, by] = centre(rooms[b]);
        return std::hypot(ax - bx, ay - by);
    };
    std::vector<bool> in(n, false);
    if (n) in[0] = true;
    for (std::size_t added = 1; added < n; ++added) {
        double best = 1e18;
        std::size_t from = 0, to = 0;
        for (std::size_t a = 0; a < n; ++a)
            if (in[a])
                for (std::size_t b = 0; b < n; ++b)
                    if (!in[b] && dist(a, b) < best) {
                        best = dist(a, b);
                        from = a;
                        to = b;
                    }
        in[to] = true;
        edges.emplace_back(from, to);
    }
    if (treeSize) *treeSize = edges.size();
    for (std::size_t a = 0; a < n && n > 3; ++a) {
        if (!rng.chance(loopChance)) continue;
        double best = 1e18;
        std::size_t to = a;
        for (std::size_t b = 0; b < n; ++b) {
            if (b == a) continue;
            const bool joined = std::any_of(edges.begin(), edges.end(), [&](const auto& e) {
                return (e.first == a && e.second == b) || (e.first == b && e.second == a);
            });
            if (!joined && dist(a, b) < best) {
                best = dist(a, b);
                to = b;
            }
        }
        if (to != a) edges.emplace_back(a, to);
    }
    return edges;
}

// Numbers 1... breadth first from `entrance` along the links (then any left over), top to bottom, left to right
// among neighbours.
std::vector<int> numberRooms(const std::vector<GenRoom>& rooms, const Links& edges, std::size_t entrance) {
    const std::size_t n = rooms.size();
    std::vector<std::vector<std::size_t>> links(n);
    for (const auto& [a, b] : edges) {
        links[a].push_back(b);
        links[b].push_back(a);
    }
    std::vector<int> number(n, 0);
    int next = 1;
    const auto walk = [&](std::size_t start) {
        std::queue<std::size_t> queue;
        queue.push(start);
        number[start] = next++;
        while (!queue.empty()) {
            const std::size_t a = queue.front();
            queue.pop();
            std::vector<std::size_t> around = links[a];
            std::sort(around.begin(), around.end(), [&](std::size_t p, std::size_t q) {
                return std::make_pair(rooms[p].y, rooms[p].x) < std::make_pair(rooms[q].y, rooms[q].x);
            });
            for (const std::size_t b : around)
                if (!number[b]) {
                    number[b] = next++;
                    queue.push(b);
                }
        }
    };
    if (n) walk(entrance);
    for (std::size_t i = 0; i < n; ++i)
        if (!number[i]) walk(i);
    return number;
}

std::size_t bottomMost(const std::vector<GenRoom>& rooms) {
    std::size_t best = 0;
    for (std::size_t i = 1; i < rooms.size(); ++i)
        if (rooms[i].y + rooms[i].h > rooms[best].y + rooms[best].h) best = i;
    return best;
}

// Puts the rooms in the map in their numbered order; `tag`: their cells carry their number (walls round them),
// else they're only labels on open ground (caves, forests, decks).
void commitRooms(GeneratedMap& m, const std::vector<GenRoom>& rooms, const std::vector<int>& number, bool tag,
                 std::uint8_t tile, bool carveBoxes = true) {
    m.rooms.assign(rooms.size(), GenRoom{});
    for (std::size_t i = 0; i < rooms.size(); ++i) {
        GenRoom r = rooms[i];
        if (r.labelX == 0 && r.labelY == 0) {
            r.labelX = r.x + r.w / 2.0;
            r.labelY = r.y + r.h / 2.0;
        }
        m.rooms[static_cast<std::size_t>(number[i] - 1)] = r;
        if (carveBoxes) fillBox(m, r.x, r.y, r.w, r.h, tile, tag ? number[i] : 0);
    }
}

// A corridor from cell a to cell b: an L (which way first by chance) or, `winding`, a wandering walk that heads
// there; `wide` adds a second lane. Records the edges where it goes in or out of a tagged room.
void corridor(GeneratedMap& m, Rng& rng, int ax, int ay, int bx, int by, bool loop, std::vector<Way>& ways,
              std::uint8_t tile = kFloor, bool winding = false, bool wide = false) {
    std::vector<std::pair<int, int>> path{{ax, ay}};
    int x = ax, y = ay;
    if (winding) {
        for (int guard = 0; (x != bx || y != by) && guard < 4 * (m.width + m.height); ++guard) {
            const bool towards = rng.chance(0.7);
            const bool horizontal = x != bx && (y == by || rng.chance(0.5));
            if (towards) {
                if (horizontal)
                    x += bx > x ? 1 : -1;
                else
                    y += by > y ? 1 : -1;
            } else {
                const int step = rng.chance(0.5) ? 1 : -1;
                if (horizontal)
                    y = std::clamp(y + step, 1, m.height - 2);
                else
                    x = std::clamp(x + step, 1, m.width - 2);
            }
            path.emplace_back(x, y);
        }
        while (x != bx) {
            x += bx > x ? 1 : -1;
            path.emplace_back(x, y);
        }
        while (y != by) {
            y += by > y ? 1 : -1;
            path.emplace_back(x, y);
        }
    } else {
        const bool horizontalFirst = rng.chance(0.5);
        const auto stepX = [&] {
            while (x != bx) {
                x += bx > x ? 1 : -1;
                path.emplace_back(x, y);
            }
        };
        const auto stepY = [&] {
            while (y != by) {
                y += by > y ? 1 : -1;
                path.emplace_back(x, y);
            }
        };
        if (horizontalFirst) {
            stepX();
            stepY();
        } else {
            stepY();
            stepX();
        }
    }
    for (std::size_t i = 0; i < path.size(); ++i) {
        const auto [px, py] = path[i];
        if (m.tile(px, py) == kRock && inside(m, px, py)) setCell(m, px, py, tile, 0);
        if (wide && m.tile(px + 1, py + 1) == kRock && px + 1 < m.width - 1 && py + 1 < m.height - 1)
            setCell(m, px + 1, py + 1, tile, 0), setCell(m, px + 1, py, tile, 0), setCell(m, px, py + 1, tile, 0);
        if (i == 0) continue;
        const auto [qx, qy] = path[i - 1];
        const int ra = m.regionAt(qx, qy), rb = m.regionAt(px, py);
        if (ra != rb && (ra > 0 || rb > 0)) ways.push_back({edgeBetween(qx, qy, px, py), loop});
    }
}

// Doors (or open archways) where the corridors meet rooms.
void placeDoors(GeneratedMap& m, Rng& rng, const std::vector<Way>& ways, double openChance, double lockChance,
                double secretChance) {
    std::vector<GenEdge> seen;
    for (const auto& w : ways) {
        if (std::find(seen.begin(), seen.end(), w.edge) != seen.end()) continue;
        seen.push_back(w.edge);
        if (rng.chance(openChance)) {
            m.openings.push_back(w.edge);
            continue;
        }
        MapDoor d;
        d.x1 = w.edge.x1;
        d.y1 = w.edge.y1;
        d.x2 = w.edge.x2;
        d.y2 = w.edge.y2;
        d.secret = w.loop && rng.chance(secretChance);
        d.locked = !d.secret && rng.chance(lockChance);
        m.doors.push_back(d);
    }
}

// A door in the middle of the side two rooms share (they touch); false when they don't.
bool doorBetween(GeneratedMap& m, const GenRoom& a, const GenRoom& b, bool locked = false) {
    GenEdge e;
    if (a.x + a.w == b.x || b.x + b.w == a.x) {
        const int lo = std::max(a.y, b.y), hi = std::min(a.y + a.h, b.y + b.h);
        if (hi - lo < 1) return false;
        const int x = a.x + a.w == b.x ? b.x : a.x, row = (lo + hi - 1) / 2;
        e = {x, row, x, row + 1};
    } else if (a.y + a.h == b.y || b.y + b.h == a.y) {
        const int lo = std::max(a.x, b.x), hi = std::min(a.x + a.w, b.x + b.w);
        if (hi - lo < 1) return false;
        const int y = a.y + a.h == b.y ? b.y : a.y, col = (lo + hi - 1) / 2;
        e = {col, y, col + 1, y};
    } else {
        return false;
    }
    MapDoor d;
    d.x1 = e.x1;
    d.y1 = e.y1;
    d.x2 = e.x2;
    d.y2 = e.y2;
    d.locked = locked;
    m.doors.push_back(d);
    return true;
}

// A door on an edge of `room`'s side facing (dx, dy), at the middle, to the cell outside.
void doorOut(GeneratedMap& m, const GenRoom& r, int dx, int dy, bool opening = false) {
    GenEdge e;
    if (dy > 0)
        e = {r.x + r.w / 2, r.y + r.h, r.x + r.w / 2 + 1, r.y + r.h};
    else if (dy < 0)
        e = {r.x + r.w / 2, r.y, r.x + r.w / 2 + 1, r.y};
    else if (dx > 0)
        e = {r.x + r.w, r.y + r.h / 2, r.x + r.w, r.y + r.h / 2 + 1};
    else
        e = {r.x, r.y + r.h / 2, r.x, r.y + r.h / 2 + 1};
    if (opening) {
        m.openings.push_back(e);
        return;
    }
    MapDoor d;
    d.x1 = e.x1;
    d.y1 = e.y1;
    d.x2 = e.x2;
    d.y2 = e.y2;
    m.doors.push_back(d);
}

// Splits a box into about `count` rooms (binary space partition), each at least 3 squares a side; they touch.
std::vector<GenRoom> splitBox(Rng& rng, const GenRoom& box, int count) {
    std::vector<GenRoom> parts{box};
    for (int guard = 0; static_cast<int>(parts.size()) < count && guard < count * 10; ++guard) {
        std::size_t big = 0;
        for (std::size_t i = 1; i < parts.size(); ++i)
            if (parts[i].w * parts[i].h > parts[big].w * parts[big].h) big = i;
        GenRoom r = parts[big];
        const bool vertical = r.w > r.h || (r.w == r.h && rng.chance(0.5));
        const int len = vertical ? r.w : r.h;
        if (len < 6) break;
        const int cut = rng.range(3, len - 3);
        GenRoom a = r, b = r;
        if (vertical) {
            a.w = cut;
            b.x = r.x + cut;
            b.w = r.w - cut;
        } else {
            a.h = cut;
            b.y = r.y + cut;
            b.h = r.h - cut;
        }
        parts[big] = a;
        parts.push_back(b);
    }
    return parts;
}

// Which boxes touch along a side (at least a square of it).
Links touching(const std::vector<GenRoom>& rooms) {
    Links out;
    for (std::size_t a = 0; a < rooms.size(); ++a)
        for (std::size_t b = a + 1; b < rooms.size(); ++b) {
            const GenRoom &p = rooms[a], &q = rooms[b];
            const bool side =
                (p.x + p.w == q.x || q.x + q.w == p.x) && std::min(p.y + p.h, q.y + q.h) - std::max(p.y, q.y) >= 1;
            const bool top =
                (p.y + p.h == q.y || q.y + q.h == p.y) && std::min(p.x + p.w, q.x + q.w) - std::max(p.x, q.x) >= 1;
            if (side || top) out.emplace_back(a, b);
        }
    return out;
}

// Doors through a group of touching rooms: a tree over them (all reached) and some extra.
Links doorsThrough(GeneratedMap& m, Rng& rng, const std::vector<GenRoom>& rooms, double extra, double lockChance) {
    const Links touch = touching(rooms);
    std::vector<int> group(rooms.size());
    for (std::size_t i = 0; i < group.size(); ++i) group[i] = static_cast<int>(i);
    const std::function<int(int)> find = [&](int i) {
        return group[static_cast<std::size_t>(i)] == i
                   ? i
                   : group[static_cast<std::size_t>(i)] = find(group[static_cast<std::size_t>(i)]);
    };
    Links used;
    for (const auto& [a, b] : touch) {
        const int ga = find(static_cast<int>(a)), gb = find(static_cast<int>(b));
        const bool tree = ga != gb;
        if (!tree && !rng.chance(extra)) continue;
        if (tree) group[static_cast<std::size_t>(ga)] = gb;
        if (doorBetween(m, rooms[a], rooms[b], rng.chance(lockChance))) used.emplace_back(a, b);
    }
    return used;
}

bool cellFree(const GeneratedMap& m, int x, int y) {
    if (!walkable(m, x, y)) return false;
    for (const auto& r : m.rooms) // the room's number, and room on either side of it
        if (std::abs(static_cast<int>(std::floor(r.labelX)) - x) <= 1 && static_cast<int>(std::floor(r.labelY)) == y)
            return false;
    for (const auto& p : m.props) // things may stand on a rug, a carpet or a dais
        if (p.kind != "rug" && p.kind != "carpet" && (p.kind != "dais" || m.options.type == MapType::Tavern) &&
            x + 1 > p.x && p.x + p.w > x && y + 1 > p.y && p.y + p.h > y)
            return false;
    // Not in a doorway's cells.
    for (const auto& d : m.doors) {
        const double mx = (d.x1 + d.x2) / 2, my = (d.y1 + d.y2) / 2;
        if (std::abs(mx - (x + 0.5)) < 1.1 && std::abs(my - (y + 0.5)) < 1.1) return false;
    }
    for (const auto& o : m.openings) {
        const double mx = (o.x1 + o.x2) / 2.0, my = (o.y1 + o.y2) / 2.0;
        if (std::abs(mx - (x + 0.5)) < 1.1 && std::abs(my - (y + 0.5)) < 1.1) return false;
    }
    return true;
}

// A prop in a cell, shrunk by `inset`; blocking ones only where they can't close a way (every side but one open).
bool addProp(GeneratedMap& m, const std::string& kind, int x, int y, bool blocks, double inset = 0.15, int w = 1,
             int h = 1) {
    for (int yy = y; yy < y + h; ++yy)
        for (int xx = x; xx < x + w; ++xx)
            if (!cellFree(m, xx, yy)) return false;
    if (blocks) // keep corridors open: all 8 cells around must be walkable and in the same region
        for (int yy = y - 1; yy <= y + h; ++yy)
            for (int xx = x - 1; xx <= x + w; ++xx)
                if (!walkable(m, xx, yy) || m.regionAt(xx, yy) != m.regionAt(x, y)) return false;
    m.props.push_back({kind, x + inset, y + inset, w - 2 * inset, h - 2 * inset, blocks});
    setDefaultEffects(m.props.back());
    return true;
}

void addLight(GeneratedMap& m, double x, double y, const char* kind, int bright, int dim) {
    MapLight l;
    l.x = x;
    l.y = y;
    l.kind = kind;
    l.bright = bright;
    l.dim = dim;
    m.lights.push_back(l);
}

// A straight way out from (x, y) down to the map's bottom edge: past what's open already, then through rock or
// ground until it meets something open or the edge.
void wayOutDown(GeneratedMap& m, int x, int y, std::uint8_t tile) {
    bool out = false;
    for (int yy = y; yy < m.height; ++yy) {
        const bool carvable = m.tile(x, yy) == kRock || m.tile(x, yy) == kGround;
        if (!out && !carvable) continue;
        if (!carvable) break;
        out = true;
        setCell(m, x, yy, tile, 0);
    }
}

// Turns to rock every open cell not reached from (sx, sy) (before doors and walls: open cells touching count).
void keepReached(GeneratedMap& m, int sx, int sy) {
    std::vector<bool> reached(m.tiles.size(), false);
    std::queue<std::pair<int, int>> q;
    if (walkable(m, sx, sy) && inside(m, sx, sy)) {
        reached[at(m, sx, sy)] = true;
        q.emplace(sx, sy);
    }
    while (!q.empty()) {
        const auto [x, y] = q.front();
        q.pop();
        for (const auto& [dx, dy] : {std::pair<int, int>{1, 0}, {-1, 0}, {0, 1}, {0, -1}})
            if (inside(m, x + dx, y + dy) && walkable(m, x + dx, y + dy) && !reached[at(m, x + dx, y + dy)]) {
                reached[at(m, x + dx, y + dy)] = true;
                q.emplace(x + dx, y + dy);
            }
    }
    for (int y = 0; y < m.height; ++y)
        for (int x = 0; x < m.width; ++x)
            if (!reached[at(m, x, y)]) setCell(m, x, y, kRock, -1);
}

// Rooms with a few things in them: barrels, crates, rubble, and pillars in big rooms.
void furnishRooms(GeneratedMap& m, Rng& rng, double pillars) {
    for (const auto& r : m.rooms) {
        if (r.w >= 6 && r.h >= 6 && rng.chance(pillars))
            for (const auto& [px, py] : {std::pair<int, int>{r.x + 1, r.y + 1},
                                         {r.x + r.w - 2, r.y + 1},
                                         {r.x + 1, r.y + r.h - 2},
                                         {r.x + r.w - 2, r.y + r.h - 2}})
                addProp(m, "pillar", px, py, true, 0.2);
    }
}

// Room roles (#518) -------------------------------------------------------------------------------------------------
// A role furnishes a room: pieces against its walls (their backs to the wall), in its middle, or anywhere, with
// doorways and a way through kept clear.

enum class Spot { Wall, Center, Any };
struct Piece {
    const char* kind;
    Spot spot;
    int min, max; // how many, furnished; sparse halves it, cluttered half again
};
struct Role {
    const char* name;
    std::vector<Piece> pieces;
};

const std::vector<Role>& rolesFor(const GeneratedMap& m) {
    static const std::vector<Role> kDungeon = {
        {"Guard post",
         {{"stooltable", Spot::Center, 1, 1}, {"weaponrack", Spot::Wall, 0, 1}, {"keg", Spot::Any, 0, 1}}},
        {"Armory",
         {{"weaponrack", Spot::Wall, 2, 3},
          {"armorstand", Spot::Wall, 1, 2},
          {"chest", Spot::Any, 0, 1},
          {"target", Spot::Any, 0, 1}}},
        {"Barracks", {{"bunk", Spot::Wall, 2, 5}, {"chest", Spot::Any, 1, 3}, {"stooltable", Spot::Center, 0, 1}}},
        {"Library",
         {{"bookshelf", Spot::Wall, 3, 6},
          {"deskset", Spot::Center, 1, 1},
          {"lectern", Spot::Any, 0, 1},
          {"bookpile", Spot::Any, 1, 2},
          {"candelabra", Spot::Any, 0, 1}}},
        {"Throne room", {{"throneset", Spot::Wall, 1, 1}, {"rug", Spot::Center, 1, 1}, {"statue", Spot::Wall, 2, 2}}},
        {"Prison",
         {{"bars", Spot::Wall, 2, 4},
          {"shackles", Spot::Wall, 1, 3},
          {"hay", Spot::Any, 1, 1},
          {"bonepile", Spot::Any, 0, 1}}},
        {"Torture chamber",
         {{"torturerack", Spot::Center, 1, 1},
          {"shackles", Spot::Wall, 1, 2},
          {"cage", Spot::Any, 0, 1},
          {"cauldron", Spot::Any, 0, 1}}},
        {"Treasury", {{"chest", Spot::Any, 3, 5}, {"sacks", Spot::Any, 1, 2}, {"candelabra", Spot::Any, 0, 1}}},
        {"Kitchen",
         {{"oven", Spot::Wall, 1, 1},
          {"cauldron", Spot::Any, 1, 1},
          {"table", Spot::Center, 1, 1},
          {"shelf", Spot::Wall, 1, 2},
          {"sacks", Spot::Any, 1, 2},
          {"keg", Spot::Any, 0, 2}}},
        {"Storeroom",
         {{"crate", Spot::Any, 2, 4},
          {"barrel", Spot::Any, 2, 3},
          {"sacks", Spot::Any, 1, 3},
          {"shelf", Spot::Wall, 0, 2}}},
        {"Forge",
         {{"forge", Spot::Wall, 1, 1},
          {"anvil", Spot::Center, 1, 1},
          {"workbench", Spot::Wall, 0, 1},
          {"keg", Spot::Any, 0, 1}}},
    };
    static const std::vector<Role> kTemple = {
        {"Shrine", {{"altarset", Spot::Wall, 1, 1}, {"pews", Spot::Center, 1, 1}, {"font", Spot::Any, 0, 1}}},
        {"Ossuary", {{"coffin", Spot::Wall, 2, 3}, {"bonepile", Spot::Any, 2, 4}, {"candelabra", Spot::Any, 0, 1}}},
        {"Vestry",
         {{"wardrobe", Spot::Wall, 1, 2},
          {"deskset", Spot::Wall, 1, 1},
          {"chest", Spot::Any, 1, 1},
          {"shelf", Spot::Wall, 0, 1}}},
        {"Scriptorium",
         {{"deskset", Spot::Center, 1, 2},
          {"bookshelf", Spot::Wall, 2, 3},
          {"lectern", Spot::Any, 0, 1},
          {"bookpile", Spot::Any, 1, 1}}},
        {"Priest's cell",
         {{"bedset", Spot::Wall, 1, 1},
          {"deskset", Spot::Wall, 1, 1},
          {"bookshelf", Spot::Wall, 0, 1},
          {"candelabra", Spot::Any, 1, 1}}},
        {"Ritual chamber",
         {{"ritualcircle", Spot::Center, 1, 1}, {"candelabra", Spot::Any, 2, 2}, {"bonepile", Spot::Any, 0, 1}}},
        {"Tomb", {{"sarcophagus", Spot::Center, 1, 1}, {"coffin", Spot::Wall, 1, 3}, {"candelabra", Spot::Any, 2, 2}}},
    };
    static const std::vector<Role> kTavern = {
        {"Common room", {{"tables", Spot::Center, 3, 5}, {"bench", Spot::Wall, 1, 2}, {"keg", Spot::Wall, 1, 2}}},
        {"Kitchen",
         {{"oven", Spot::Wall, 1, 1},
          {"cauldron", Spot::Any, 1, 1},
          {"table", Spot::Center, 1, 1},
          {"shelf", Spot::Wall, 1, 2},
          {"sacks", Spot::Any, 1, 2}}},
        {"Cellar",
         {{"keg", Spot::Wall, 2, 4},
          {"barrel", Spot::Any, 1, 3},
          {"crate", Spot::Any, 1, 2},
          {"sacks", Spot::Any, 1, 1}}},
        {"Storeroom",
         {{"keg", Spot::Wall, 2, 3},
          {"barrel", Spot::Any, 1, 2},
          {"crate", Spot::Any, 1, 3},
          {"sacks", Spot::Any, 1, 2}}},
        {"Bedroom",
         {{"rug", Spot::Center, 0, 1},
          {"bedset", Spot::Wall, 1, 2},
          {"wardrobe", Spot::Wall, 0, 1},
          {"chair", Spot::Any, 0, 1}}},
        {"Bathhouse", {{"bathtub", Spot::Wall, 1, 2}, {"bench", Spot::Wall, 0, 1}, {"puddle", Spot::Any, 0, 1}}},
        {"Stables", {{"hay", Spot::Any, 2, 4}, {"trough", Spot::Wall, 1, 2}}},
        {"Private dining",
         {{"rug", Spot::Center, 0, 1}, {"dining", Spot::Center, 1, 1}, {"candelabra", Spot::Any, 2, 2}}},
    };
    static const std::vector<Role> kCave = {
        {"Lair", {{"bonepile", Spot::Any, 2, 4}, {"nest", Spot::Center, 0, 1}, {"chest", Spot::Any, 0, 1}}},
        {"Nest", {{"nest", Spot::Center, 1, 2}, {"bonepile", Spot::Any, 1, 2}, {"webs", Spot::Any, 0, 2}}},
        {"Mushroom grove", {{"mushrooms", Spot::Any, 3, 6}, {"puddle", Spot::Any, 0, 2}}},
        {"Campsite", {{"bedroll", Spot::Any, 2, 3}, {"logs", Spot::Any, 0, 1}, {"sacks", Spot::Any, 1, 1}}},
        {"Crystal cavern", {{"crystals", Spot::Any, 2, 5}, {"stalagmite", Spot::Any, 1, 2}}},
        {"Den", {{"stalagmite", Spot::Any, 2, 3}, {"webs", Spot::Any, 1, 2}, {"puddle", Spot::Any, 0, 1}}},
    };
    static const std::vector<Role> kShip = {
        {"Cabin", {{"hammock", Spot::Wall, 1, 2}, {"chest", Spot::Any, 1, 1}, {"deskset", Spot::Center, 0, 1}}},
        {"Captain's cabin",
         {{"doublebed", Spot::Wall, 1, 1},
          {"deskset", Spot::Center, 1, 1},
          {"bookshelf", Spot::Wall, 1, 2},
          {"chest", Spot::Any, 1, 1},
          {"wardrobe", Spot::Wall, 0, 1}}},
        {"Galley",
         {{"oven", Spot::Wall, 1, 1},
          {"table", Spot::Center, 1, 1},
          {"keg", Spot::Any, 1, 2},
          {"sacks", Spot::Any, 1, 1}}},
        {"Hold",
         {{"cargo", Spot::Any, 1, 3},
          {"keg", Spot::Any, 2, 3},
          {"sacks", Spot::Any, 1, 2},
          {"ropecoil", Spot::Any, 1, 1}}},
        {"Gun deck", {{"cannon", Spot::Wall, 2, 4}, {"ropecoil", Spot::Any, 1, 1}, {"keg", Spot::Any, 0, 1}}},
    };
    static const std::vector<Role> kCamp = {
        {"Tent", {{"bedroll", Spot::Any, 1, 2}, {"chest", Spot::Any, 0, 1}, {"sacks", Spot::Any, 0, 1}}},
    };
    static const std::vector<Role> kSewer = {
        {"Junction", {{"puddle", Spot::Any, 2, 3}, {"bonepile", Spot::Any, 0, 1}}},
        {"Smugglers' cache",
         {{"crate", Spot::Any, 2, 3},
          {"barrel", Spot::Any, 1, 2},
          {"chest", Spot::Any, 1, 1},
          {"sacks", Spot::Any, 1, 2}}},
        {"Rat nest", {{"nest", Spot::Center, 1, 1}, {"bonepile", Spot::Any, 1, 2}, {"puddle", Spot::Any, 0, 1}}},
    };
    static const std::vector<Role> kMine = {
        {"Ore store", {{"minecart", Spot::Any, 1, 2}, {"sacks", Spot::Any, 1, 2}, {"crate", Spot::Any, 1, 2}}},
        {"Tool store", {{"workbench", Spot::Wall, 1, 1}, {"shelf", Spot::Wall, 1, 1}, {"ropecoil", Spot::Any, 1, 1}}},
        {"Forge", {{"forge", Spot::Wall, 1, 1}, {"anvil", Spot::Center, 1, 1}, {"keg", Spot::Any, 0, 1}}},
        {"Bunkroom", {{"bunk", Spot::Wall, 2, 4}, {"chest", Spot::Any, 1, 1}}},
    };
    static const std::vector<Role> kCastle = [] { // a dungeon's, and the rooms of a household (#532)
        std::vector<Role> all = kDungeon;
        all.push_back({"Castle chapel", {{"altarset", Spot::Wall, 1, 1}, {"pews", Spot::Center, 1, 1}}});
        all.push_back({"Lord's chamber", {{"rug", Spot::Center, 1, 1}}}); // laid out by dressBedroom
        all.push_back(
            {"Stables", {{"trough", Spot::Wall, 1, 1}, {"hay", Spot::Any, 3, 4}, {"barrel", Spot::Any, 0, 1}}});
        all.push_back({"Smithy",
                       {{"forge", Spot::Wall, 1, 1},
                        {"anvil", Spot::Center, 1, 1},
                        {"workbench", Spot::Wall, 1, 1},
                        {"keg", Spot::Any, 1, 1}}});
        return all;
    }();
    switch (m.options.type) {
    case MapType::Castle: return kCastle;
    case MapType::Cave: return kCave;
    case MapType::Tavern: {
        // The common room, and a few more, by the tavern's kind (#531).
        static const std::map<std::string, std::vector<Role>> kKinds = [] {
            std::map<std::string, std::vector<Role>> kinds;
            const auto add = [&](const std::string& kind, const std::vector<Role>& own) {
                std::vector<Role> all = own;
                for (const auto& r : kTavern)
                    if (std::none_of(own.begin(), own.end(),
                                     [&](const Role& o) { return std::string(o.name) == r.name; }))
                        all.push_back(r);
                kinds[kind] = all;
            };
            add("dive", {{"Common room",
                          {{"stooltables", Spot::Center, 3, 5},
                           {"keg", Spot::Any, 2, 3},
                           {"barrel", Spot::Any, 1, 2},
                           {"crate", Spot::Any, 1, 1}}},
                         {"Back room",
                          {{"roundtable", Spot::Center, 1, 1},
                           {"chest", Spot::Any, 1, 2},
                           {"crate", Spot::Any, 2, 3},
                           {"sacks", Spot::Any, 1, 1}}}});
            add("fine",
                {{"Common room",
                  {{"roundtables", Spot::Center, 4, 6}, {"statue", Spot::Wall, 2, 2}, {"candelabra", Spot::Any, 2, 2}}},
                 {"Private dining",
                  {{"rug", Spot::Center, 1, 1}, {"dining", Spot::Center, 1, 1}, {"candelabra", Spot::Any, 2, 2}}}});
            add("roadside",
                {{"Common room",
                  {{"longtables", Spot::Center, 2, 4}, {"bench", Spot::Wall, 1, 2}, {"keg", Spot::Wall, 1, 2}}},
                 {"Stables", {{"trough", Spot::Wall, 1, 1}, {"hay", Spot::Any, 3, 4}, {"barrel", Spot::Any, 1, 1}}}});
            add("lively", {{"Common room", {{"tables", Spot::Center, 3, 5}, {"keg", Spot::Wall, 1, 2}}}});
            return kinds;
        }();
        const auto it = kKinds.find(m.kind);
        return it == kKinds.end() ? kTavern : it->second;
    }
    case MapType::Temple: return kTemple;
    case MapType::Sewer: return m.variant == "mine" ? kMine : kSewer;
    case MapType::Ship: return m.variant == "camp" ? kCamp : kShip;
    case MapType::Forest: {
        static const std::vector<Role> none;
        return none;
    }
    default: return kDungeon;
    }
}

// A room a generator already named keeps its name; some names furnish like a role.
const Role* roleNamed(const std::vector<Role>& roles, const std::string& name) {
    static const std::map<std::string, std::string> kAlias = {{"Crypt", "Tomb"}, {"Gatehouse", "Guard post"}};
    const auto alias = kAlias.find(name);
    const std::string want = alias == kAlias.end() ? name : alias->second;
    for (const auto& r : roles)
        if (want == r.name) return &r;
    return nullptr;
}

// The cells of room `number`: its region, or (caves, whose rooms are boxes over open ground) the open cells of its box.
bool inRoom(const GeneratedMap& m, int number, int x, int y) {
    const int region = m.regionAt(x, y);
    if (region == number) return true;
    if (region != 0 || !walkable(m, x, y)) return false;
    const GenRoom& r = m.rooms[static_cast<std::size_t>(number - 1)];
    return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h &&
           m.regionAt(static_cast<int>(r.labelX), static_cast<int>(r.labelY)) == 0;
}

// Whether one can step from cell a to its neighbour b, as rebuildWalls will build the walls: through a door or an
// opening, within one region, or between two cells of no room (open cave ground, corridors).
bool canStep(const GeneratedMap& m, int ax, int ay, int bx, int by) {
    if (!walkable(m, ax, ay) || !walkable(m, bx, by)) return false;
    const int ra = m.regionAt(ax, ay), rb = m.regionAt(bx, by);
    if (ra == rb || (ra <= 0 && rb <= 0)) return true;
    const GenEdge e = edgeBetween(ax, ay, bx, by);
    const auto covers = [&](double x1, double y1, double x2, double y2) {
        if (e.y1 == e.y2) return y1 == y2 && y1 == e.y1 && std::min(x1, x2) <= e.x1 && std::max(x1, x2) >= e.x2;
        return x1 == x2 && x1 == e.x1 && std::min(y1, y2) <= e.y1 && std::max(y1, y2) >= e.y2;
    };
    for (const auto& d : m.doors)
        if (covers(d.x1, d.y1, d.x2, d.y2)) return true;
    for (const auto& o : m.openings)
        if (covers(o.x1, o.y1, o.x2, o.y2)) return true;
    return false;
}

struct Cells {
    int x, y, w, h;
    bool has(int cx, int cy) const { return cx >= x && cx < x + w && cy >= y && cy < y + h; }
};
const std::pair<int, int> kSides[] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};

// The room's cells one can step out of it from.
std::vector<std::pair<int, int>> waysIn(const GeneratedMap& m, int number) {
    const GenRoom& r = m.rooms[static_cast<std::size_t>(number - 1)];
    std::vector<std::pair<int, int>> out;
    for (int y = r.y - 1; y <= r.y + r.h; ++y)
        for (int x = r.x - 1; x <= r.x + r.w; ++x)
            if (inRoom(m, number, x, y) && std::any_of(std::begin(kSides), std::end(kSides), [&](const auto& d) {
                    return !inRoom(m, number, x + d.first, y + d.second) && canStep(m, x, y, x + d.first, y + d.second);
                }))
                out.emplace_back(x, y);
    return out;
}

bool blockedBy(const GeneratedMap& m, const std::vector<Cells>& boxes, int x, int y) {
    return generatedCellBlocked(m, x, y) ||
           std::any_of(boxes.begin(), boxes.end(), [&](const Cells& b) { return b.has(x, y); });
}

// Whether every free cell of the room can still be walked to from its doorways once `boxes` are blocked.
bool staysOpen(const GeneratedMap& m, int number, const std::vector<Cells>& boxes) {
    const GenRoom& r = m.rooms[static_cast<std::size_t>(number - 1)];
    const auto ways = waysIn(m, number);
    for (const auto& [x, y] : ways) // never on a way in
        if (std::any_of(boxes.begin(), boxes.end(), [&, wx = x, wy = y](const Cells& b) { return b.has(wx, wy); }))
            return false;
    std::vector<std::pair<int, int>> open;
    for (int y = r.y - 1; y <= r.y + r.h; ++y)
        for (int x = r.x - 1; x <= r.x + r.w; ++x)
            if (inRoom(m, number, x, y) && walkable(m, x, y) && !blockedBy(m, boxes, x, y)) open.emplace_back(x, y);
    if (open.empty()) return false;
    std::pair<int, int> start = open.front();
    for (const auto& w : ways)
        if (!blockedBy(m, boxes, w.first, w.second)) start = w;
    std::set<std::pair<int, int>> seen{start};
    std::vector<std::pair<int, int>> todo{start};
    while (!todo.empty()) {
        const auto [x, y] = todo.back();
        todo.pop_back();
        for (const auto& [dx, dy] : kSides) {
            const std::pair<int, int> n{x + dx, y + dy};
            if (inRoom(m, number, n.first, n.second) && walkable(m, n.first, n.second) &&
                !blockedBy(m, boxes, n.first, n.second) && seen.insert(n).second)
                todo.push_back(n);
        }
    }
    return seen.size() == open.size();
}

// The room's aisles (#530): the way from its first doorway to each other one, with few bends, kept clear of furniture.
std::set<std::pair<int, int>> aislesOf(const GeneratedMap& m, int number) {
    const auto ways = waysIn(m, number);
    std::set<std::pair<int, int>> out(ways.begin(), ways.end());
    if (ways.size() < 2) return out;
    using Cell = std::pair<int, int>;
    std::map<Cell, Cell> from;
    // Breadth first, going straight on first, so ways share a trunk and turn once.
    std::queue<Cell> q;
    q.push(ways.back()); // the bottom one: a building's front door
    from[ways.back()] = ways.back();
    while (!q.empty()) {
        const Cell c = q.front();
        q.pop();
        const Cell before = from[c];
        std::vector<Cell> next{{c.first + c.first - before.first, c.second + c.second - before.second}};
        for (const auto& [dx, dy] : {Cell{0, -1}, Cell{0, 1}, Cell{-1, 0}, Cell{1, 0}})
            next.emplace_back(c.first + dx, c.second + dy);
        for (const Cell& n : next)
            if (n != c && inRoom(m, number, n.first, n.second) && !blockedBy(m, {}, n.first, n.second) &&
                from.emplace(n, c).second)
                q.push(n);
    }
    for (Cell c : ways)
        for (; from.count(c) && from[c] != c; c = from[c]) out.insert(c);
    return out;
}

// A group of furniture (#530) in its own frame: rot 0, its back at the top.
struct Part {
    const char* kind;
    int x, y, rot;
};
struct Group {
    int w, h;
    std::vector<Part> parts;
};
const Group* groupNamed(const std::string& name) {
    static const std::map<std::string, Group> kGroups = {
        {"dining",
         {2, 3, {{"table", 0, 1, 0}, {"chair", 0, 0, 0}, {"chair", 1, 0, 0}, {"chair", 0, 2, 2}, {"chair", 1, 2, 2}}}},
        {"stooltable", {2, 3, {{"table", 0, 1, 0}, {"stool", 0, 0, 0}, {"stool", 1, 0, 0}, {"stool", 0, 2, 2}}}},
        {"longtable",
         {4,
          3,
          {{"table", 0, 1, 0},
           {"table", 2, 1, 0},
           {"bench", 0, 0, 0},
           {"bench", 2, 0, 0},
           {"bench", 0, 2, 2},
           {"bench", 2, 2, 2}}}},
        {"deskset", {2, 2, {{"desk", 0, 0, 0}, {"chair", 0, 1, 2}}}},
        {"bedset", {1, 3, {{"bed", 0, 0, 0}, {"chest", 0, 2, 0}}}},
        {"throneset", {3, 1, {{"candelabra", 0, 0, 0}, {"throne", 1, 0, 0}, {"candelabra", 2, 0, 0}}}},
        {"altarset", {3, 1, {{"candelabra", 0, 0, 0}, {"altar", 1, 0, 0}, {"candelabra", 2, 0, 0}}}},
    };
    const auto it = kGroups.find(name);
    return it == kGroups.end() ? nullptr : &it->second;
}

struct Placed {
    Cells box;
    int rot;
};
// A piece's size in squares: the catalog's, or an older kind's.
std::pair<int, int> pieceSize(const std::string& kind) {
    if (const FurnitureKind* k = furnitureKind(kind)) return {k->w, k->h};
    return kind == "sarcophagus" ? std::pair<int, int>{1, 2} : std::pair<int, int>{1, 1};
}
struct Laid {
    std::string kind;
    Cells box;
    int rot;
    bool blocks;
};

// The pieces of a kind or group with its box at (x, y), turned.
std::vector<Laid> layOut(const std::string& name, const Placed& at) {
    const Group* g = groupNamed(name);
    const auto [ow, oh] = pieceSize(name);
    const Group single{ow, oh, {{name.c_str(), 0, 0, 0}}};
    if (!g) g = &single;
    std::vector<Laid> out;
    for (const auto& p : g->parts) {
        const FurnitureKind* k = furnitureKind(p.kind);
        const auto [kw, kh] = pieceSize(p.kind);
        const int pw = p.rot % 2 ? kh : kw, ph = p.rot % 2 ? kw : kh;
        Cells c{p.x, p.y, pw, ph};
        switch (at.rot & 3) { // the group's frame, turned clockwise
        case 1: c = {g->h - p.y - ph, p.x, ph, pw}; break;
        case 2: c = {g->w - p.x - pw, g->h - p.y - ph, pw, ph}; break;
        case 3: c = {p.y, g->w - p.x - pw, ph, pw}; break;
        default: break;
        }
        c.x += at.box.x;
        c.y += at.box.y;
        out.push_back({p.kind, c, (p.rot + at.rot) & 3, k ? k->blocksMove : std::string(p.kind) != "rubble"});
    }
    return out;
}

bool boxFits(const GeneratedMap& m, int number, const Cells& b, const std::set<std::pair<int, int>>& aisles,
             bool flat) {
    for (int y = b.y; y < b.y + b.h; ++y)
        for (int x = b.x; x < b.x + b.w; ++x)
            if (!inRoom(m, number, x, y) || m.tile(x, y) == kWater ||
                (!flat && (aisles.count({x, y}) || !cellFree(m, x, y))) || (flat && !walkable(m, x, y)))
                return false;
    return true;
}

// Puts a kind or group down if the room can still be walked.
bool layDown(GeneratedMap& m, int number, const std::string& name, const Placed& at) {
    const auto pieces = layOut(name, at);
    std::vector<Cells> blocked;
    for (const auto& p : pieces)
        if (p.blocks) blocked.push_back(p.box);
    if (!blocked.empty() && !staysOpen(m, number, blocked)) return false;
    for (const auto& p : pieces) {
        const double inset = furnitureKind(p.kind) ? 0.04 : 0.15;
        m.props.push_back(
            {p.kind, p.box.x + inset, p.box.y + inset, p.box.w - 2 * inset, p.box.h - 2 * inset, p.blocks, p.rot});
        setDefaultEffects(m.props.back());
    }
    return true;
}

// Rooms people laid out: things stand in order. Caves, camps and the wild keep theirs scattered.
bool tidyMap(const GeneratedMap& m) {
    return m.options.type != MapType::Cave && m.options.type != MapType::Forest && m.variant != "camp";
}

// Tables in even rows (#530): the grid of places that holds the most, evenly set in the room; `count` of them are
// taken.
// `what`: "tables" (with chairs, now and then a round one), "roundtables", "longtables" or "stooltables".
void placeTables(GeneratedMap& m, Rng& rng, int number, const std::string& what, int count,
                 const std::set<std::pair<int, int>>& aisles) {
    const std::string kind = what == "tables" ? "dining" : what.substr(0, what.size() - 1);
    const Group* g = groupNamed(kind);
    const int gw = g ? g->w : 2, gh = g ? g->h : 2;
    // Room to dance before a stage.
    const auto stage = std::find_if(m.props.begin(), m.props.end(), [](const GenProp& p) { return p.kind == "dais"; });
    const double floorFrom = stage == m.props.end() ? 1e9 : stage->x - 4;
    const GenRoom& r = m.rooms[static_cast<std::size_t>(number - 1)];
    std::vector<Placed> best;
    double bestScore = -1e9;
    for (int rot = 0; rot < 2; ++rot) {
        const int w = rot ? gh : gw, h = rot ? gw : gh;
        for (int oy = 0; oy <= h; ++oy)
            for (int ox = 0; ox <= w; ++ox) {
                std::vector<Placed> spots;
                double lean = 0; // how far the grid sits from the room's middle
                for (int y = r.y + oy; y + h <= r.y + r.h; y += h + 1)
                    for (int x = r.x + ox; x + w <= r.x + r.w; x += w + 1)
                        if (x + w <= floorFrom && boxFits(m, number, {x, y, w, h}, aisles, false)) {
                            spots.push_back({{x, y, w, h}, rot});
                            lean += x + w / 2.0 - r.x - r.w / 2.0;
                        }
                const double score = static_cast<double>(spots.size()) - std::abs(lean) * 0.02;
                if (!spots.empty() && score > bestScore) {
                    bestScore = score;
                    best = spots;
                }
            }
    }
    for (int i = 0; i < count && !best.empty(); ++i) {
        const auto k = static_cast<std::size_t>(rng.range(0, static_cast<int>(best.size()) - 1));
        Placed p = best[k];
        best.erase(best.begin() + static_cast<std::ptrdiff_t>(k));
        if (what == "tables" && i % 3 == 2)
            layDown(m, number, "roundtable", {{p.box.x, p.box.y, 2, 2}, 0});
        else
            layDown(m, number, kind, p);
    }
}

// Rows of pews before the room's altar, facing it.
void placePews(GeneratedMap& m, int number, const std::set<std::pair<int, int>>& aisles) {
    const GenRoom& r = m.rooms[static_cast<std::size_t>(number - 1)];
    const auto altar = std::find_if(m.props.rbegin(), m.props.rend(), [&](const GenProp& p) {
        return p.kind == "altar" && inRoom(m, number, static_cast<int>(p.x), static_cast<int>(p.y));
    });
    if (altar == m.props.rend()) return;
    const int ax = static_cast<int>(altar->x), ay = static_cast<int>(altar->y), rot = altar->rot;
    const int dx = rot == 1 ? -1 : rot == 3 ? 1 : 0, dy = rot == 0 ? 1 : rot == 2 ? -1 : 0; // the way it faces
    for (int d = 2; d < std::max(r.w, r.h); d += 2) {
        const Cells box = dy ? Cells{ax - 1, ay + dy * d, 3, 1} : Cells{ax + dx * d, ay - 1, 1, 3};
        if (boxFits(m, number, box, aisles, false)) layDown(m, number, "pew", {box, (rot + 2) & 3});
    }
}

// Puts one piece or group in the room: against a wall (its back to it), in the middle, or anywhere free. In tidy rooms
// the best spot wins: the same things side by side, stores together, loose things by a wall, the middle for the rest.
bool placePiece(GeneratedMap& m, Rng& rng, int number, const Piece& piece,
                const std::set<std::pair<int, int>>& aisles) {
    const std::string name = piece.kind;
    const Group* g = groupNamed(name);
    const int kw = g ? g->w : pieceSize(name).first, kh = g ? g->h : pieceSize(name).second;
    const GenRoom& r = m.rooms[static_cast<std::size_t>(number - 1)];
    const bool tidy = tidyMap(m), flat = name == "rug";
    static const std::set<std::string> kStores = {"crate", "barrel", "keg", "sacks", "ropecoil", "cargo", "hay"};
    static const std::set<std::string> kPairs = {"candelabra", "statue"};
    struct Choice {
        Placed at;
        double score;
    };
    std::vector<Choice> spots;
    // A wall behind (x, y) seen from the room cell (fx, fy): outside the room and no way through.
    const auto wallAt = [&](int x, int y, int fx, int fy) {
        return !inRoom(m, number, x, y) && !canStep(m, fx, fy, x, y);
    };
    for (int y = r.y; y < r.y + r.h; ++y)
        for (int x = r.x; x < r.x + r.w; ++x)
            for (int rot = 0; rot < 4; ++rot) {
                const int w = rot % 2 ? kh : kw, h = rot % 2 ? kw : kh;
                if (!boxFits(m, number, {x, y, w, h}, aisles, flat)) continue;
                // Its back: rot 0 the top, 1 the right, 2 the bottom, 3 the left.
                bool backToWall = true;
                for (int i = 0; i < (rot % 2 ? h : w); ++i) {
                    const int bx = rot == 1 ? x + w : rot == 3 ? x - 1 : x + i;
                    const int by = rot == 0 ? y - 1 : rot == 2 ? y + h : y + i;
                    const int fx = rot == 1 ? x + w - 1 : rot == 3 ? x : x + i;
                    const int fy = rot == 0 ? y : rot == 2 ? y + h - 1 : y + i;
                    backToWall &= wallAt(bx, by, fx, fy);
                }
                int walls = 0; // sides by a wall
                for (int side = 0; side < 4; ++side) {
                    const auto [sx, sy] = kSides[side];
                    walls += !inRoom(m, number,
                                     sx > 0   ? x + w
                                     : sx < 0 ? x - 1
                                              : x,
                                     sy > 0   ? y + h
                                     : sy < 0 ? y - 1
                                              : y);
                }
                bool nearWall = walls > 0;
                for (int yy = y - 1; yy <= y + h; ++yy)
                    for (int xx = x - 1; xx <= x + w; ++xx) nearWall |= !inRoom(m, number, xx, yy);
                if (piece.spot == Spot::Wall && !backToWall) continue;
                // A table with its seats has room around it already.
                if (piece.spot == Spot::Center && !g && nearWall) continue;
                double score = rng.range(0, 99) / 100.0;
                if (tidy) {
                    if (piece.spot == Spot::Center)
                        // A table with its seats has room around it already, but stands off the walls where it can.
                        score -= (g ? 1.5 * walls : 0.0) +
                                 2 * std::hypot(x + w / 2.0 - r.x - r.w / 2.0, y + h / 2.0 - r.y - r.h / 2.0);
                    else
                        score += std::min(walls, 2) * (piece.spot == Spot::Wall ? 0.4 : 2.0) + (backToWall ? 0.5 : 0);
                    double beside = 0;
                    for (const auto& p : m.props) {
                        const double gapX = std::max(p.x - (x + w), x - (p.x + p.w)),
                                     gapY = std::max(p.y - (y + h), y - (p.y + p.h));
                        if (std::max(gapX, gapY) > 0.3 || (gapX > -0.1 && gapY > -0.1)) continue; // sharing a side only
                        if (kStores.count(name) && (kStores.count(p.kind) || p.kind == "shelf"))
                            beside = std::max(beside, 2.0);
                        else if (piece.spot == Spot::Wall && !g && p.kind == name && p.rot == rot)
                            beside = std::max(beside, 1.5);
                    }
                    score += beside;
                    if (name == "throneset" || name == "altarset") { // mid-wall, far from the door
                        const double cx = x + w / 2.0, cy = y + h / 2.0;
                        score -= 2 * std::abs(rot % 2 ? cy - r.y - r.h / 2.0 : cx - r.x - r.w / 2.0);
                        for (const auto& [ax, ay] : aisles)
                            score += std::hypot(ax + 0.5 - cx, ay + 0.5 - cy) / 4 / static_cast<double>(aisles.size());
                    }
                }
                spots.push_back({{{x, y, w, h}, rot}, score});
            }
    std::sort(spots.begin(), spots.end(), [](const Choice& a, const Choice& b) { return a.score > b.score; });
    for (const Choice& c : spots) {
        if (!layDown(m, number, name, c.at)) continue;
        if (tidy && kPairs.count(name) && piece.max >= 2) { // its match across the room
            Placed other = c.at;
            const bool across = c.at.rot % 2 == 0 || piece.spot != Spot::Wall;
            if (across)
                other.box.x = 2 * r.x + r.w - c.at.box.x - c.at.box.w;
            else
                other.box.y = 2 * r.y + r.h - c.at.box.y - c.at.box.h;
            if (boxFits(m, number, other.box, aisles, false)) layDown(m, number, name, other);
        }
        return true;
    }
    return false;
}

// A temple's own rooms (#530): pews facing a raised altar, with a carpet up to it. False for any other room.
bool dressTempleRoom(GeneratedMap& m, int number) {
    if (m.options.type != MapType::Temple) return false;
    const GenRoom r = m.rooms[static_cast<std::size_t>(number - 1)];
    const int cx = r.x + r.w / 2;
    const auto flat = [&](const char* kind, int x, int y, int w, int h) {
        m.props.push_back({kind, x + 0.04, y + 0.04, w - 0.08, h - 0.08, false, 0});
    };
    const auto put = [&](const char* kind, int x, int y, int rot = 0) {
        const FurnitureKind* k = furnitureKind(kind);
        const Cells box{x, y, k ? k->w : 1, k ? k->h : 1};
        return boxFits(m, number, box, {}, false) && layDown(m, number, kind, {box, rot});
    };
    if (r.name == "Nave") {
        flat("carpet", cx, r.y, 1, r.h);
        if (r.w < 7) return true;
        for (int y = r.y + 2; y < r.y + r.h - 2; y += 2) {
            const Cells left{cx - 4, y, 3, 1}, right{cx + 2, y, 3, 1};
            if (m.options.density <= 0 && (y - r.y) % 4 == 0) continue;
            if (!boxFits(m, number, left, {}, false) || !boxFits(m, number, right, {}, false)) continue;
            layDown(m, number, "pew", {left, 2});
            layDown(m, number, "pew", {right, 2});
        }
        return true;
    }
    if (r.name == "Sanctum") {
        const int deep = r.h >= 4 ? 3 : 2, half = r.w >= 9 ? 3 : 2;
        flat("dais", cx - half, r.y, half * 2 + 1, deep);
        flat("carpet", cx, r.y + deep, 1, r.h - deep);
        put("statue", cx, r.y);
        m.props.push_back({"altar", cx - 0.9, r.y + (deep >= 3 ? 1.35 : 1.1), 2.8, 0.8, true, 0});
        setDefaultEffects(m.props.back());
        m.props.back().sight = false;
        for (const int side : {-1, 1}) {
            put("candelabra", cx + side * 2, r.y + 1);
            if (r.w >= 9 && put("brazier", cx + side * 4, r.y + 1)) {
                m.props.back().blocks = m.props.back().sight = false;
                addLight(m, cx + side * 4 + 0.5, r.y + 1.5, "Brazier", 10, 10);
            }
            if (r.w >= 11) put("statue", cx + side * (r.w / 2), r.y);
        }
        return true;
    }
    if (r.name == "Narthex") {
        flat("carpet", cx, r.y, 1, r.h);
        for (const int side : {-1, 1}) put("font", cx + side * 2, r.y + r.h / 2);
        for (const int side : {-1, 1}) put("statue", cx + side * (r.w / 2), r.y);
        return true;
    }
    return false;
}

// A bedroom (#531): one of a few layouts, the headboards on the wall across from its door.
void dressBedroom(GeneratedMap& m, Rng& rng, int number, bool lordly, const std::set<std::pair<int, int>>& aisles) {
    const GenRoom r = m.rooms[static_cast<std::size_t>(number - 1)];
    const auto ways = waysIn(m, number);
    bool top = true, left = true; // the headboards' wall, and the side away from the door
    if (!ways.empty()) {
        const auto [dx, dy] = ways.front();
        top = dy >= r.y + r.h / 2;
        left = dx >= r.x + r.w / 2;
    }
    // (u, v): across from the far side, and down from the headboards' wall.
    const auto put = [&](const char* kind, int u, int v, int turn = 0) {
        auto [w, h] = pieceSize(kind);
        if (turn % 2) std::swap(w, h);
        if (u < 0 || v < 0 || u + w > r.w || v + h > r.h) return false;
        const Cells box{left ? r.x + u : r.x + r.w - u - w, top ? r.y + v : r.y + r.h - v - h, w, h};
        if (!boxFits(m, number, box, {}, std::string(kind) == "rug")) return false;
        return layDown(m, number, kind, {box, ((top ? 0 : 2) + turn) & 3});
    };
    const int roll = rng.range(0, 99);
    const bool wide = r.w >= 4 && r.h >= 4;
    enum class Kind { Single, Twin, Double, Bunks } kind = Kind::Single;
    if (lordly || m.kind == "fine")
        kind = Kind::Double;
    else if (m.kind == "roadside")
        kind = roll < 55 ? Kind::Bunks : Kind::Twin;
    else if (m.kind == "dive")
        kind = roll < 60 ? Kind::Single : Kind::Bunks;
    else
        kind = roll < 40 ? Kind::Single : roll < 70 ? Kind::Twin : roll < 90 ? Kind::Double : Kind::Bunks;
    if (kind == Kind::Double && !wide) kind = Kind::Single;
    switch (kind) {
    case Kind::Single:
        put("bed", 0, 0);
        put("chest", 0, 2);
        if (r.w >= 4 && r.h >= 4 && put("desk", r.w - 2, 0)) put("chair", r.w - 2, 1, 2);
        break;
    case Kind::Twin:
        put("bed", 0, 0);
        put("bed", 2, 0);
        put("chest", 0, 2);
        put("chest", 2, 2);
        break;
    case Kind::Double: {
        const int u = (r.w - 2) / 2;
        put("rug", std::max(0, u - (r.w % 2 ? 1 : 0)), 1, r.w % 2 ? 1 : 0); // half under the bed
        put("doublebed", u, 0);
        put("chest", 0, r.h - 1);
        placePiece(m, rng, number, {"wardrobe", Spot::Wall, 1, 1}, aisles);
        if (lordly) placePiece(m, rng, number, {"deskset", Spot::Wall, 1, 1}, aisles);
        break;
    }
    case Kind::Bunks:
        for (int u = 0; u < r.w; u += 2) put("bunk", u, 0);
        for (int u = 1; u < r.w; u += 2) put("chest", u, 0);
        break;
    }
}

// A castle's great hall (#532): the throne on a dais, a carpet down to the doors, and long tables on both sides.
bool dressGreatHall(GeneratedMap& m, int number) {
    const GenRoom r = m.rooms[static_cast<std::size_t>(number - 1)];
    if (m.options.type != MapType::Castle || r.name != "Great hall") return false;
    const int cx = r.x + r.w / 2;
    const auto put = [&](const char* kind, int x, int y, int rot, int w = 1, int h = 1) {
        const Cells box{x, y, w, h};
        return boxFits(m, number, box, {}, false) && layDown(m, number, kind, {box, rot});
    };
    m.props.push_back({"dais", cx - 1.96, r.y + 0.04, 4.92, 1.92, false, 0});
    m.props.push_back({"carpet", cx + 0.04, r.y + 2.04, 0.92, r.h - 2.08, false, 0});
    put("throne", cx, r.y, 0);
    for (const int side : {-1, 1}) {
        put("candelabra", cx + side * 2, r.y, 0);
        put("statue", cx + side * (r.w / 2), r.y, 0);
        // Tables end to end, as many as fit, a way left open along the wall and the carpet.
        const int x = side < 0 ? cx - 3 : cx + 1;
        for (int y = r.y + 3; y + 4 <= r.y + r.h; y += 4)
            if (!put("longtable", x, y, 1, 3, 4) && !put("dining", x, y, 1, 3, 2)) put("dining", x, y + 1, 1, 3, 2);
        put("candelabra", cx + side * (r.w / 2), r.y + r.h - 1, 0);
    }
    return true;
}

// Furnishes room `number` by a role: its own name's when it has one, else one of the map type's.
void furnishRoom(GeneratedMap& m, Rng& rng, int number, std::vector<const Role*>& unused) {
    const auto& roles = rolesFor(m);
    if (roles.empty()) return;
    if (dressTempleRoom(m, number) || dressGreatHall(m, number)) return;
    GenRoom& r = m.rooms[static_cast<std::size_t>(number - 1)];
    // A generator's plain names ("Keep", "Tower") take a role and its name; its own special rooms
    // ("Narthex", "Campfire") stay as they are.
    static const std::set<std::string> kPlain = {"Keep", "Tower", "Hall", "Room"};
    if (kPlain.count(r.name)) r.name.clear();
    const Role* role = r.name.empty() ? nullptr : roleNamed(roles, r.name);
    if (!r.name.empty() && !role) return;
    if (!role) {
        if (unused.empty())
            for (const auto& x : roles) unused.push_back(&x);
        // The way in is a guard post where the type has one; otherwise any role left.
        std::size_t pick = static_cast<std::size_t>(rng.range(0, static_cast<int>(unused.size()) - 1));
        if (number == 1 && std::string(unused[0]->name) == "Guard post") pick = 0;
        role = unused[pick];
        unused.erase(unused.begin() + static_cast<std::ptrdiff_t>(pick));
        r.name = role->name;
    }
    const double size = std::clamp(r.w * r.h / 30.0, 0.6, 2.0); // bigger rooms hold more
    const double scale = (m.options.density <= 0 ? 0.5 : m.options.density >= 2 ? 1.6 : 1.0) * size;
    // Its number gives way to the furniture, then takes the nearest clear squares.
    const double labelX = r.labelX, labelY = r.labelY;
    const bool tidy = tidyMap(m) && m.regionAt(static_cast<int>(labelX), static_cast<int>(labelY)) == number;
    if (tidy) r.labelX = r.labelY = -9;
    const auto aisles = tidyMap(m) ? aislesOf(m, number) : std::set<std::pair<int, int>>{};
    const bool lordly = r.name == "Lord's chamber";
    const bool bedroom = lordly || (r.name == "Bedroom" && m.options.type == MapType::Tavern);
    if (bedroom) dressBedroom(m, rng, number, lordly, aisles);
    for (const auto& piece : role->pieces) {
        if (bedroom) break;
        if (std::string(piece.kind) == "pews") {
            placePews(m, number, aisles);
            continue;
        }
        const int lo = static_cast<int>(std::round(piece.min * scale)),
                  hi = static_cast<int>(std::round(piece.max * scale));
        int count = rng.range(piece.min > 0 ? std::max(1, lo) : lo, std::max(lo, hi));
        const bool pair = tidyMap(m) && piece.max >= 2 &&
                          (std::string(piece.kind) == "candelabra" || std::string(piece.kind) == "statue");
        if (pair) count = std::min(count, 1); // placed with its match
        const std::string what = piece.kind;
        if (what == "tables" || what == "roundtables" || what == "longtables" || what == "stooltables") {
            placeTables(m, rng, number, what, count, aisles);
            continue;
        }
        for (int i = 0; i < count; ++i) {
            if (placePiece(m, rng, number, piece, aisles)) continue;
            // No room for the whole group: the main thing alone.
            const Group* g = groupNamed(piece.kind);
            const char* alone = !g                                       ? nullptr
                                : std::string(piece.kind) == "altarset"  ? "altar"
                                : std::string(piece.kind) == "throneset" ? "throne"
                                                                         : g->parts.front().kind;
            if (!alone || !placePiece(m, rng, number, {alone, piece.spot, 1, 1}, aisles)) break;
        }
    }
    if (!tidy) return;
    double best = 1e18;
    std::pair<double, double> to{labelX, labelY};
    for (int y = r.y; y < r.y + r.h; ++y)
        for (int x = r.x; x < r.x + r.w; ++x) {
            if (!inRoom(m, number, x, y) || generatedCellBlocked(m, x, y)) continue;
            // Clear squares first, then any that can be stood on.
            const double d = std::hypot(x + 0.5 - labelX, y + 0.5 - labelY) + (cellFree(m, x, y) ? 0 : 100);
            if (d < best) {
                best = d;
                to = {x + 0.5, y + 0.5};
            }
        }
    r.labelX = to.first;
    r.labelY = to.second;
}

void furnishByRole(GeneratedMap& m, Rng& rng) {
    std::vector<const Role*> unused;
    for (int n = 1; n <= static_cast<int>(m.rooms.size()); ++n) furnishRoom(m, rng, n, unused);
}

// What lies about in passages (#511): now and then something along a wall, never in the way.
void litter(GeneratedMap& m, const std::vector<const char*>& kinds, double chance) {
    for (int y = 1; y < m.height - 1; ++y)
        for (int x = 1; x < m.width - 1; ++x) {
            if (m.tile(x, y) != kFloor || m.regionAt(x, y) > 0 || hashNoise(m.options.seed + 41, x, y) >= chance)
                continue;
            const bool byRock = m.tile(x - 1, y) == kRock || m.tile(x + 1, y) == kRock || m.tile(x, y - 1) == kRock ||
                                m.tile(x, y + 1) == kRock;
            const auto pick = static_cast<std::size_t>(hashNoise(m.options.seed + 43, x, y) * kinds.size());
            bool byRoom = false; // a wall between them stands in the passage
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx) byRoom |= m.regionAt(x + dx, y + dy) > 0;
            if (byRock && !byRoom) addProp(m, kinds[std::min(pick, kinds.size() - 1)], x, y, false, 0.1);
        }
}

// Some rooms lose their corners, so they aren't all plain boxes (#511).
void cutCorners(GeneratedMap& m, Rng& rng, double chance) {
    const auto used = [&](int x, int y) { // by a way through, or something standing there
        const auto near = [&](double x1, double y1, double x2, double y2) {
            return std::abs((x1 + x2) / 2 - x - 0.5) < 0.6 && std::abs((y1 + y2) / 2 - y - 0.5) < 0.6;
        };
        return std::any_of(m.doors.begin(), m.doors.end(),
                           [&](const MapDoor& d) { return near(d.x1, d.y1, d.x2, d.y2); }) ||
               std::any_of(m.openings.begin(), m.openings.end(),
                           [&](const GenEdge& o) { return near(o.x1, o.y1, o.x2, o.y2); }) ||
               std::any_of(m.props.begin(), m.props.end(), [&](const GenProp& p) {
                   return x + 1 > p.x && p.x + p.w > x && y + 1 > p.y && p.y + p.h > y;
               });
    };
    for (const auto& r : m.rooms) {
        const int side = std::min(r.w, r.h);
        if (side < 5 || !rng.chance(chance)) continue;
        const int n = side >= 8 ? 2 : 1;
        for (const int sx : {0, 1})
            for (const int sy : {0, 1}) {
                std::vector<std::pair<int, int>> cells;
                for (int dy = 0; dy < n; ++dy)
                    for (int dx = 0; dx + dy < n; ++dx)
                        cells.emplace_back(sx ? r.x + r.w - 1 - dx : r.x + dx, sy ? r.y + r.h - 1 - dy : r.y + dy);
                if (std::any_of(cells.begin(), cells.end(), [&](const auto& c) { return used(c.first, c.second); }))
                    continue;
                for (const auto& [x, y] : cells) setCell(m, x, y, kRock, -1);
            }
    }
}

// Dungeon --------------------------------------------------------------------------------------------------------

void generateDungeon(GeneratedMap& m, Rng& rng) {
    const int target = m.options.rooms;
    const int maxSide =
        std::clamp(static_cast<int>(std::sqrt(m.width * m.height / std::max(1.0, target * 1.0)) * 0.8), 4, 12);
    std::vector<GenRoom> rooms = placeRooms(rng, target, 3, maxSide, 2, 1, 1, m.width - 1, m.height - 1);
    if (rooms.empty()) rooms.push_back({1, 1, std::max(1, m.width - 2), std::max(1, m.height - 2), 0, 0, "", "", {}});
    std::size_t tree = 0;
    const Links edges = linkRooms(rng, rooms, 0.25, &tree);
    const std::vector<int> number = numberRooms(rooms, edges, bottomMost(rooms));
    commitRooms(m, rooms, number, true, kFloor);
    std::vector<Way> ways;
    for (std::size_t e = 0; e < edges.size(); ++e) {
        const auto [ax, ay] = centre(rooms[edges[e].first]);
        const auto [bx, by] = centre(rooms[edges[e].second]);
        corridor(m, rng, ax, ay, bx, by, e >= tree, ways);
    }
    placeDoors(m, rng, ways, 0.2, 0.15, 0.35);
    // The way in: from the first room out through the bottom.
    const GenRoom& first = m.rooms[0];
    const int gx = first.x + first.w / 2;
    if (m.tile(gx, first.y + first.h) == kRock) {
        m.openings.push_back(edgeBetween(gx, first.y + first.h - 1, gx, first.y + first.h));
        wayOutDown(m, gx, first.y + first.h, kFloor);
    }
    furnishRooms(m, rng, 0.5);
    cutCorners(m, rng, 0.65);
    litter(m, {"rubble", "webs", "rubble", "bonepile"}, 0.05);
    for (const auto& r : m.rooms) // a brazier now and then
        if (rng.chance(0.2) && addProp(m, "brazier", r.x, r.y, false, 0.25))
            addLight(m, r.x + 0.5, r.y + 0.5, "Brazier", 10, 10);
}

// Temple / crypt: a nave with pillars, chapels on both sides, a sanctum with the altar, crypts beyond -----------

void generateTemple(GeneratedMap& m, Rng& rng) {
    const int naveW = m.width >= 23 ? 11 : m.width >= 17 ? 7 : 5; // pews on both sides of the aisle
    const int naveL = std::clamp(static_cast<int>(m.height * 0.55), 6, m.height - 12);
    const int nx = m.width / 2 - naveW / 2, ny = m.height - 4 - naveL;
    std::vector<GenRoom> rooms;
    rooms.push_back({nx - 1, ny + naveL, naveW + 2, 3, 0, 0, "Narthex", "", {}}); // the way in
    rooms.push_back({nx, ny, naveW, naveL, 0, 0, "Nave", "", {}});
    const int sw = std::min(naveW + 2, m.width - 4);
    rooms.push_back({m.width / 2 - sw / 2, std::max(1, ny - 5), sw, std::min(5, ny - 1), 0, 0, "Sanctum", "", {}});
    Links edges{{0, 1}, {1, 2}};
    // Chapels, in pairs down the nave's sides.
    const int ch = 4, cw = std::min(4, nx - 2);
    for (int y = ny + 1; cw >= 3 && y + ch <= ny + naveL - 1 && static_cast<int>(rooms.size()) + 2 <= m.options.rooms;
         y += ch + 1) {
        rooms.push_back({nx - cw, y, cw, ch, 0, 0, "Chapel", "", {}});
        edges.emplace_back(1, rooms.size() - 1);
        rooms.push_back({nx + naveW, y, cw, ch, 0, 0, "Chapel", "", {}});
        edges.emplace_back(1, rooms.size() - 1);
    }
    // Crypts: the rest, around it, joined by corridors from the nearest room.
    const int left = m.options.rooms - static_cast<int>(rooms.size());
    std::vector<GenRoom> crypts =
        left > 0 ? placeRooms(rng, left, 3, 6, 2, 1, 1, m.width - 1, m.height - 1, rooms) : std::vector<GenRoom>{};
    const std::size_t base = rooms.size();
    for (const auto& c : crypts) rooms.push_back(c);
    std::vector<int> number = numberRooms(rooms, edges, 0);
    // Crypts are numbered after the temple, nearest first along the corridors added below.
    std::vector<std::pair<std::size_t, std::size_t>> cryptLinks;
    for (std::size_t i = base; i < rooms.size(); ++i) {
        double best = 1e18;
        std::size_t to = 0;
        for (std::size_t j = 0; j < i; ++j) {
            const auto [ax, ay] = centre(rooms[i]);
            const auto [bx, by] = centre(rooms[j]);
            const double d = std::hypot(ax - bx, ay - by);
            if (d < best && (j < 2 || j >= 3)) { // not through the sanctum's back wall
                best = d;
                to = j;
            }
        }
        cryptLinks.emplace_back(to, i);
        edges.emplace_back(to, i);
    }
    number = numberRooms(rooms, edges, 0);
    commitRooms(m, rooms, number, true, kFloor);
    for (std::size_t i = 0; i < base; ++i)
        for (std::size_t j = i + 1; j < base; ++j) {
            if (std::none_of(edges.begin(), edges.end(), [&](const auto& e) {
                    return (e.first == i && e.second == j) || (e.first == j && e.second == i);
                }))
                continue;
            if (i == 1 && j == 2) { // a wide arch, so the altar is seen from the pews
                const int cx = rooms[2].x + rooms[2].w / 2;
                for (int x = cx - 1; x <= cx + 1; ++x) m.openings.push_back({x, rooms[1].y, x + 1, rooms[1].y});
            } else {
                doorBetween(m, rooms[i], rooms[j]);
            }
        }
    std::vector<Way> ways;
    for (const auto& [a, b] : cryptLinks) {
        const auto [ax, ay] = centre(rooms[a]);
        const auto [bx, by] = centre(rooms[b]);
        corridor(m, rng, ax, ay, bx, by, false, ways);
    }
    placeDoors(m, rng, ways, 0.1, 0.25, 0.0);
    // Secret doors: one crypt hides behind a wall.
    if (!m.doors.empty() && crypts.size() > 1) m.doors.back().secret = true;
    // The way in, pillars down the nave, the altar and its braziers, statues in the chapels.
    const GenRoom& narthex = rooms[0];
    m.openings.push_back(
        {narthex.x + narthex.w / 2, narthex.y + narthex.h, narthex.x + narthex.w / 2 + 1, narthex.y + narthex.h});
    wayOutDown(m, narthex.x + narthex.w / 2, narthex.y + narthex.h, kPath);
    if (naveW >= 11)
        for (int y = ny + 1; y < ny + naveL - 1; y += 2) {
            addProp(m, "pillar", nx + 1, y, true, 0.2);
            addProp(m, "pillar", nx + naveW - 2, y, true, 0.2);
        }
    // The chapels and the priests' rooms, then the crypts further out, each with a purpose (#530).
    std::vector<std::string> sides = {"Shrine", "Vestry", "Scriptorium", "Priest's cell"},
                             burial = {"Tomb", "Ossuary", "Ritual chamber"};
    for (auto* list : {&sides, &burial})
        for (std::size_t i = list->size(); i > 1; --i)
            std::swap((*list)[i - 1], (*list)[static_cast<std::size_t>(rng.range(0, static_cast<int>(i) - 1))]);
    for (std::size_t i = 3; i < rooms.size(); ++i)
        m.rooms[static_cast<std::size_t>(number[i] - 1)].name =
            i < base ? sides[(i - 3) % sides.size()] : burial[(i - base) % burial.size()];
}

// Castle / keep: a curtain wall with towers, a gatehouse, a courtyard and a keep -----------------------------------

void generateCastle(GeneratedMap& m, Rng& rng) {
    fill(m, kGround, 0);
    const int g = 3; // ground outside the walls
    const int x0 = g, y0 = g, x1 = m.width - 1 - g, y1 = m.height - 1 - g;
    const int thick = m.width >= 30 && m.height >= 30 ? 2 : 1; // walls wide enough to walk on (#532)
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x)
            if (std::min({x - x0, x1 - x, y - y0, y1 - y}) < thick) setCell(m, x, y, kRock, -1);
    std::vector<GenRoom> rooms;
    const auto box = [](int x, int y, int w, int h, const char* name) {
        return GenRoom{x, y, w, h, 0, 0, name, "", {}};
    };
    const int gw = 5, mid = m.width / 2;
    rooms.push_back(box(mid - gw / 2, y1 - 2, gw, 4, "Gatehouse"));
    std::vector<const char*> towers = {"Guard post", "Armory", "Storeroom", "Barracks"};
    const auto shuffle = [&](std::vector<const char*>& list) {
        for (std::size_t i = list.size(); i > 1; --i)
            std::swap(list[i - 1], list[static_cast<std::size_t>(rng.range(0, static_cast<int>(i) - 1))]);
    };
    shuffle(towers);
    for (const auto& [cx, cy] : {std::pair<int, int>{x0, y0}, {x1, y0}, {x0, y1}, {x1, y1}})
        rooms.push_back(box(cx - 2, cy - 2, 5, 5, towers[rooms.size() - 1]));
    // The keep: the great hall in the middle, the household's rooms down both sides (#532). A castle too small for
    // that has a keep split into rooms.
    const int wide = x1 - x0 + 1, deep = y1 - y0 + 1;
    const int hallW = wide >= 34 ? 11 : 9, sideW = std::clamp((wide - 6 - hallW) / 2, 0, 7);
    const int kh = std::clamp(deep * 2 / 5, 0, 18);
    const bool grand = sideW >= 4 && kh >= 9;
    const int kw = grand ? hallW + 2 * sideW : std::max(6, (x1 - x0) * 3 / 5);
    const GenRoom keep =
        box(mid - kw / 2, y0 + 4, kw, grand ? kh : std::min(std::max(5, (y1 - y0) * 2 / 5), y1 - y0 - 10), "");
    const std::size_t hallBase = rooms.size();
    std::vector<GenRoom> halls;
    if (grand) {
        halls.push_back(box(keep.x + sideW, keep.y, hallW, kh, "Great hall"));
        // The ones no keep is without first; which side, and which others, by the seed.
        std::vector<const char*> first = {"Kitchen", "Lord's chamber", "Castle chapel", "Armory"},
                                 more = {"Library", "Barracks", "Treasury", "Storeroom", "Guard post"};
        shuffle(first);
        shuffle(more);
        first.insert(first.end(), more.begin(), more.end());
        const int each = std::clamp((m.options.rooms - 7) / 2, 2, std::min(kh / 4, 4));
        for (int i = 0; i < each * 2; ++i) {
            const int row = i / 2, top = kh * row / each, bottom = kh * (row + 1) / each;
            halls.push_back(box(i % 2 ? keep.x + sideW + hallW : keep.x, keep.y + top, sideW, bottom - top,
                                first[static_cast<std::size_t>(i)]));
        }
    } else if (keep.h >= 3) {
        halls = splitBox(rng, keep, std::max(1, m.options.rooms - 5));
        for (auto& h : halls) h.name = "Keep";
    }
    rooms.insert(rooms.end(), halls.begin(), halls.end());
    // In the courtyard: the stables and the smithy, facing the way from the gate.
    const int yard = keep.y + keep.h + 2, yardH = y1 - 2 - yard;
    const bool sheds = grand && yardH >= 8;
    const std::size_t shed = rooms.size();
    if (sheds) {
        rooms.push_back(box(x0 + 3, yard, 6, 4, "Stables"));
        rooms.push_back(box(x1 - 8, yard, 6, 4, "Smithy"));
    }
    // Numbering: the gatehouse, then the towers and the keep's hall nearest the courtyard, then on through the keep.
    std::size_t hall = hallBase;
    for (std::size_t i = hallBase; !grand && i < shed; ++i)
        if (rooms[i].y + rooms[i].h > rooms[hall].y + rooms[hall].h ||
            (rooms[i].y + rooms[i].h == rooms[hall].y + rooms[hall].h &&
             std::abs(centre(rooms[i]).first - mid) < std::abs(centre(rooms[hall]).first - mid)))
            hall = i;
    Links edges{{0, 1}, {0, 2}, {0, 3}, {0, 4}};
    if (!halls.empty()) edges.emplace_back(0, hall);
    for (std::size_t i = shed; i < rooms.size(); ++i) edges.emplace_back(0, i);
    if (grand)
        for (std::size_t i = 1; i < halls.size(); ++i) edges.emplace_back(hallBase, hallBase + i);
    else
        for (const auto& [a, b] : touching(halls)) edges.emplace_back(hallBase + a, hallBase + b);
    commitRooms(m, rooms, numberRooms(rooms, edges, 0), true, kFloor);
    // Doors: the gate (out and in), each tower to the courtyard, the keep's front door, through the keep.
    const GenRoom& gate = rooms[0];
    doorOut(m, gate, 0, 1);
    m.doors.back().locked = false;
    doorOut(m, gate, 0, -1);
    for (std::size_t t = 1; t <= 4; ++t) { // into the courtyard, beside the curtain wall
        const GenRoom& r = rooms[t];
        const int col = r.x + 2 + (r.x < m.width / 2 ? thick : -thick);
        MapDoor d;
        d.x1 = col;
        d.x2 = col + 1;
        d.y1 = d.y2 = r.y < m.height / 2 ? r.y + r.h : r.y;
        m.doors.push_back(d);
    }
    if (!halls.empty()) {
        doorOut(m, rooms[hall], 0, 1);
        if (grand) {
            m.doors.back().locked = false;
            for (std::size_t i = 1; i < halls.size(); ++i) doorBetween(m, halls[0], halls[i], rng.chance(0.15));
        } else {
            doorsThrough(m, rng, halls, 0.3, 0.2);
        }
    }
    const int bottom = keep.y + keep.h; // the courtyard's top
    if (sheds) {
        for (const auto& [i, x] :
             {std::pair<std::size_t, int>{shed, rooms[shed].x + rooms[shed].w}, {shed + 1, rooms[shed + 1].x}})
            for (int y = rooms[i].y + 1; y < rooms[i].y + 3; ++y) m.openings.push_back({x, y, x, y + 1});
        // Paved from the gate to the keep, and across to the sheds.
        for (int y = bottom; y < gate.y; ++y)
            for (int x = mid - 1; x <= mid + 1; ++x) setCell(m, x, y, kPath, 0);
        for (int x = rooms[shed].x + rooms[shed].w; x < rooms[shed + 1].x; ++x) setCell(m, x, yard + 1, kPath, 0);
        // The well by the way, and the training ground: targets in a row before the wall, and what's shot at them.
        addProp(m, "well", mid + 4, yard + 5, true, 0.1, 2, 2);
        const int field = yard + 6;
        for (int i = 0; i < 3; ++i) addProp(m, "target", x0 + 6 + i * 2, field, false, 0.04);
        if (cellFree(m, mid - 3, field - 1) && cellFree(m, mid - 3, field))
            m.props.push_back({"weaponrack", mid - 2.96, field - 0.96, 0.92, 1.92, true, 1});
        addProp(m, "hay", x0 + 3, yard + 4, false, 0.04);
        addProp(m, "wagon", x0 + 5, yard + 4, false, 0.1, 2, 1);
        addProp(m, "crate", x1 - 4, yard + 4, false);
        addProp(m, "barrel", x1 - 5, yard + 4, false);
        // Up to the wall walk, by the gate.
        if (thick > 1)
            for (const int side : {-1, 1}) {
                const int x = side < 0 ? gate.x - 4 : gate.x + gate.w + 2;
                if (cellFree(m, x, y1 - thick) && cellFree(m, x + 1, y1 - thick))
                    m.props.push_back({"stairs", x + 0.04, y1 - thick + 0.04, 1.92, 0.92, false, side < 0 ? 1 : 3});
            }
    } else {
        addProp(m, "well", mid - 1, (bottom + y1) / 2, true, 0.1, 2, 2);
        for (int i = 0; i < 4; ++i)
            addProp(m, rng.chance(0.5) ? "crate" : "barrel", rng.range(x0 + 3, x1 - 3), rng.range(bottom + 1, y1 - 3),
                    false);
    }
    addLight(m, gate.x - 0.5, gate.y + gate.h + 0.5, "Brazier", 10, 10);
    addLight(m, gate.x + gate.w + 0.5, gate.y + gate.h + 0.5, "Brazier", 10, 10);
    // Trees outside.
    for (int y = 0; y < m.height; ++y)
        for (int x = 0; x < m.width; ++x)
            if ((x < x0 - 1 || x > x1 + 1 || y < y0 - 1 || y > y1 + 1) && hashNoise(m.options.seed, x, y) < 0.08 &&
                std::abs(x - m.width / 2) > 2)
                addProp(m, "tree", x, y, true, 0.1);
}

// Tavern / house: a building split into rooms, a common room with the bar, ground outside --------------------------

// A tavern is one of three (#529): an inn (a big common room, the bar with the kitchen and cellar behind it, bedrooms
// along a hallway), a taproom (hardly more than the common room), or a two-floor inn (the bedrooms upstairs, drawn
// beside it, with stairs in both).
void generateTavern(GeneratedMap& m, Rng& rng) {
    fill(m, kGround, 0);
    const int wide = m.width - 2, high = m.height - 3; // room round the building, and for the path below
    const int asked = m.options.rooms;
    const int back = high >= 10 ? 4 : 3; // the kitchen's row
    int ch = std::min(asked >= 10 ? 9 : 7, high - back), cw = std::clamp(8 + asked / 2, 8, std::min(16, wide));
    int pairs = std::clamp((asked - 3) / 2, 1, asked >= 15 ? 4 : 3); // bedrooms on each side of the hallway
    const bool innFits = ch >= 7 && wide >= 8 + 3, floorsFit = ch >= 5 && wide >= 8 * 2 + 2;
    const int pick = rng.range(0, 2);
    m.variant = pick == 0 && innFits ? "inn" : pick == 1 && floorsFit ? "two-floor inn" : "taproom";
    // Its kind (#531), of those the layout and the space allow.
    std::vector<const char*> kinds = {"", "fine"};
    if (m.variant == "taproom") {
        kinds.push_back("dive");
        kinds.push_back("dive");
    } else {
        kinds.push_back("roadside");
        kinds.push_back("roadside");
    }
    if (m.variant != "inn" && cw >= 10 && ch >= 7) {
        kinds.push_back("lively");
        kinds.push_back("lively");
    }
    m.kind = kinds[static_cast<std::size_t>(rng.range(0, static_cast<int>(kinds.size()) - 1))];
    if (m.kind == "dive") cw = std::max(8, cw - 4);
    int bw = cw;
    if (m.variant == "inn") {
        pairs = std::min(pairs, (wide - 8) / 3);
        cw = std::min(cw, wide - pairs * 3);
        bw = cw + pairs * 3;
    } else if (m.variant == "two-floor inn") {
        cw = std::min(cw, (wide - 2) / 2);
        bw = cw * 2 + 2;
    }
    // A roadside inn's stable stands beside it, across a yard.
    const int stable = m.kind == "roadside" && bw + 8 <= wide && back + ch >= 8 ? 8 : 0;
    const GenRoom building{
        (m.width - bw - stable) / 2 + stable, (m.height - back - ch) / 2, bw, back + ch, 0, 0, "", "", {}};
    const auto box = [](int x, int y, int w, int h, const char* name) {
        return GenRoom{x, y, w, h, 0, 0, name, "", {}};
    };
    const int x0 = building.x, y0 = building.y + back; // the common room's corner
    std::vector<GenRoom> rooms = {box(x0, y0, cw, ch, "Common room")};
    // Behind the bar: the kitchen, then the cellar and, in a wide one, a room for private dining.
    const int kitchen = (cw + 1) / 2, dining = cw >= (m.kind == "fine" ? 11 : 14) && m.variant != "taproom" ? 4 : 0;
    rooms.push_back(box(x0, building.y, kitchen, back, "Kitchen"));
    rooms.push_back(box(x0 + kitchen, building.y, cw - kitchen - dining, back,
                        m.kind == "dive"         ? "Back room"
                        : m.variant == "taproom" ? "Storeroom"
                                                 : "Cellar"));
    if (dining) rooms.push_back(box(x0 + cw - dining, building.y, dining, back, "Private dining"));
    const std::size_t downstairs = rooms.size(); // the rooms opening on the common room
    const bool upstairs = m.variant == "two-floor inn";
    if (m.variant != "taproom") { // the hallway, with bedrooms on both sides
        const int hx = x0 + cw + (upstairs ? 2 : 0), hy = upstairs ? building.y : y0;
        const int hw = upstairs ? cw : pairs * 3, hh = upstairs ? building.h : ch;
        const int hall = upstairs ? 2 : 1; // two squares wide past the stairs
        const int top = upstairs ? std::max((hh - hall) / 2, back) : (hh - hall) / 2, bottom = hh - hall - top;
        const int each = upstairs ? std::max(2, cw / 4) : pairs;
        rooms.push_back(box(hx, hy + top, hw, hall, upstairs ? "Upstairs hallway" : "Hallway"));
        for (int i = 0; i < each; ++i) {
            const int x = hx + hw * i / each, w = hx + hw * (i + 1) / each - x;
            rooms.push_back(box(x, hy, w, top, "Bedroom"));
            rooms.push_back(box(x, hy + top + hall, w, bottom, "Bedroom"));
        }
    }
    const std::size_t indoors = rooms.size();
    if (stable) rooms.push_back(box(building.x - 8, building.y + building.h - 5, 5, 5, "Stables"));
    std::vector<int> number(rooms.size());
    for (std::size_t i = 0; i < rooms.size(); ++i) number[i] = static_cast<int>(i) + 1;
    commitRooms(m, rooms, number, true, kWood);
    m.rooms[0].labelY = m.rooms[0].y + m.rooms[0].h - 0.5; // its number by the front door, clear of the tables
    const GenRoom main = m.rooms[0];
    doorOut(m, main, 0, 1);
    wayOutDown(m, main.x + main.w / 2, main.y + main.h, kPath);
    for (std::size_t i = 1; i < downstairs; ++i) doorBetween(m, main, m.rooms[i]);
    if (m.variant != "taproom") {
        const GenRoom hall = m.rooms[downstairs];
        if (!upstairs) doorBetween(m, main, hall);
        for (std::size_t i = downstairs + 1; i < indoors; ++i) { // each at its room's far end, past the stairs
            const GenRoom& r = m.rooms[i];
            const int y = r.y < hall.y ? hall.y : hall.y + hall.h;
            MapDoor d;
            d.x1 = r.x + r.w - 1;
            d.x2 = r.x + r.w;
            d.y1 = d.y2 = y;
            d.locked = rng.chance(0.2);
            m.doors.push_back(d);
        }
        if (upstairs) // the same squares on both floors: up to the right, to the hallway's far end
            for (const GenRoom* r : {&main, &hall})
                m.props.push_back({"stairs", r->x + r->w - 2.96, hall.y + 1.04, 1.92, 0.92, false, 1});
    }
    if (stable) { // open to the yard, with a path to the inn's own and things about
        const GenRoom& st = m.rooms.back();
        for (int x = st.x + 1; x < st.x + 4; ++x) m.openings.push_back({x, st.y + st.h, x + 1, st.y + st.h});
        const int road = std::min(m.height - 1, st.y + st.h + 1);
        for (int x = st.x + 2; x < main.x + main.w / 2; ++x)
            if (m.tile(x, road) == kGround) setCell(m, x, road, kPath, 0);
        if (m.tile(st.x + 2, road - 1) == kGround) setCell(m, st.x + 2, road - 1, kPath, 0);
        m.props.push_back({"wagon", st.x + 0.1, road + 1.1, 1.8, 0.8, false});
        addProp(m, "barrel", st.x + 4, road + 1, false);
    }
    // A stage for the bard (#531), with benches before it.
    if (m.kind == "lively") {
        const int sx = main.x + main.w - 2, sy = main.y + main.h - 5;
        m.props.push_back({"dais", sx + 0.04, sy + 0.04, 1.92, 3.92, false});
        m.props.push_back({"stool", sx + 0.54, sy + 1.54, 0.92, 0.92, false, 1});
        m.props.push_back({"candelabra", sx + 1.04, sy + 0.04, 0.92, 0.92, false});
        m.props.push_back({"candelabra", sx + 1.04, sy + 3.04, 0.92, 0.92, false});
        for (const int y : {sy, sy + 2})
            if (cellFree(m, sx - 2, y) && cellFree(m, sx - 2, y + 1))
                m.props.push_back({"bench", sx - 1.96, y + 0.04, 0.92, 1.92, true, 3});
    }
    // The bar, with room behind it for the keeper and the kitchen door: straight to the wall, or turning a corner to it
    // (#531). Stools stand along it, shelves and kegs behind it, and the hearth across the room.
    const bool turns = rng.chance(0.5) && main.w >= 9;
    const int behind = main.h >= 9 ? 2 : 1;
    const int bar = m.kind == "lively" && !upstairs ? main.w - 3 : std::max(3, kitchen);
    m.props.push_back({"bar", main.x + 0.0, main.y + behind + 0.15, bar + 0.0, 0.7, false});
    if (turns) m.props.push_back({"bar", main.x + bar - 0.85, main.y + 0.0, 0.7, behind + 0.0, false});
    const int inside = bar - (turns ? 1 : 0);
    for (int x = main.x; x + 1 < main.x + inside; ++x)
        if (cellFree(m, x, main.y) && cellFree(m, x + 1, main.y)) {
            m.props.push_back({"shelf", x + 0.04, main.y + 0.04, 1.92, 0.92, true});
            ++x;
        }
    if (behind > 1) addProp(m, "keg", main.x, main.y + 1, false, 0.04);
    if (main.h >= 5)
        for (int x = main.x; x < main.x + bar; x += 2) addProp(m, "stool", x, main.y + behind + 1, false, 0.04);
    const int hearth = main.h * 2 / 3; // its square down the wall
    if (addProp(m, "hearth", main.x, main.y + hearth, false, 0.1)) {
        m.props.back().rot = 3; // its back to the wall
        addLight(m, main.x + 0.5, main.y + hearth + 0.5, "Brazier", 10, 10);
        for (int y = main.y + hearth; y < main.y + std::min(main.h, hearth + 2); ++y) // two seats facing the fire
            if (addProp(m, "chair", main.x + 2, y, false, 0.04)) m.props.back().rot = 1;
    }
    // The yard before the door (#511): a bench under the wall, firewood with a block to chop it on, a well, a cart.
    const int front = main.y + main.h, door = main.x + main.w / 2;
    if (addProp(m, "bench", door - 3, front, false, 0.04, 2, 1)) m.props.back().rot = 0;
    addProp(m, "barrel", door + 2, front, false);
    addProp(m, "logs", main.x, front, false, 0.05, 2, 1);
    addProp(m, "stump", main.x + 1, front + 2, false, 0.1);
    if (m.height - front >= 5) addProp(m, "well", door + 4, front + 2, true, 0.05);
    if (!stable && m.height - front >= 5) addProp(m, "wagon", door - 5, front + 3, true, 0.1, 2, 1);
    // Trees around it.
    for (int y = 0; y < m.height; ++y)
        for (int x = 0; x < m.width; ++x)
            if ((x < building.x - 2 - stable || x > building.x + building.w + 1 || y < building.y - 2 ||
                 y > building.y + building.h + 1) &&
                m.tile(x, y) == kGround && hashNoise(m.options.seed, x, y) < 0.06)
                addProp(m, "tree", x, y, true, 0.1);
}

// Forest: clearings joined by paths, trees thick between ------------------------------------------------------------

std::vector<GenRoom> clearings(GeneratedMap& m, Rng& rng, int minR, int maxR, int margin) {
    std::vector<GenRoom> out;
    for (int attempt = 0; attempt < m.options.rooms * 80 && static_cast<int>(out.size()) < m.options.rooms; ++attempt) {
        const int r = rng.range(minR, maxR);
        GenRoom c{rng.range(margin, m.width - margin - 2 * r - 1),
                  rng.range(margin, m.height - margin - 2 * r - 1),
                  2 * r + 1,
                  2 * r + 1,
                  0,
                  0,
                  "",
                  "",
                  {}};
        if (c.x < margin || c.y < margin) continue;
        if (boxesClear(c, out, 2)) out.push_back(c);
    }
    if (out.empty()) out.push_back({m.width / 2 - 2, m.height / 2 - 2, 5, 5, 0, 0, "", "", {}});
    return out;
}

// Inside a clearing's round edge (ragged by noise).
bool inBlob(const GeneratedMap& m, const GenRoom& c, int x, int y, double rough) {
    const double cx = c.x + c.w / 2.0, cy = c.y + c.h / 2.0, r = c.w / 2.0;
    const double d = std::hypot(x + 0.5 - cx, y + 0.5 - cy);
    return d <= r * (1 - rough + 2 * rough * valueNoise(m.options.seed, x * 0.45, y * 0.45));
}

// Takes back the ends of paths that lead nowhere.
void trimPaths(GeneratedMap& m) {
    for (bool more = true; more;) {
        more = false;
        for (int y = 0; y < m.height - 1; ++y)
            for (int x = 0; x < m.width; ++x) {
                if (m.tile(x, y) != kPath) continue;
                const int on = (m.tile(x - 1, y) == kPath) + (m.tile(x + 1, y) == kPath) + (m.tile(x, y - 1) == kPath) +
                               (m.tile(x, y + 1) == kPath);
                const bool inside = std::any_of(m.rooms.begin(), m.rooms.end(), [&](const GenRoom& c) {
                    return std::hypot(x + 0.5 - c.labelX, y + 0.5 - c.labelY) < 1.2;
                });
                if (on > 1 || inside) continue;
                setCell(m, x, y, kGround, 0);
                more = true;
            }
    }
}

// A stream from side to side, two squares wide, with planks where a path crosses it: where it meets the fewest.
void stream(GeneratedMap& m, Rng& rng) {
    const auto rowAt = [&](int base, std::uint32_t salt, int x) {
        const double bend = valueNoise(m.options.seed + salt, x * 0.11, 0.5) - 0.5;
        return std::clamp(base + static_cast<int>(std::lround(bend * 10)), 1, m.height - 4);
    };
    int best = 1 << 30, base = 0;
    std::uint32_t salt = 0;
    for (std::uint32_t k = 0; k < 14; ++k) {
        const int b = rng.range(m.height / 5, m.height * 4 / 5);
        int cost = 0;
        for (int x = 0; x < m.width; ++x)
            for (int y = rowAt(b, 21 + k, x); y < rowAt(b, 21 + k, x) + 2; ++y) {
                cost += m.tile(x, y) == kPath;
                for (const auto& c : m.rooms) cost += 5 * (std::hypot(x + 0.5 - c.labelX, y + 0.5 - c.labelY) < 2.5);
            }
        if (cost < best) best = cost, base = b, salt = 21 + k;
    }
    for (int x = 0; x < m.width; ++x)
        for (int y = rowAt(base, salt, x); y < rowAt(base, salt, x) + 2; ++y)
            setCell(m, x, y, m.tile(x, y) == kPath ? kWood : kWater, 0);
}

void generateForest(GeneratedMap& m, Rng& rng) {
    fill(m, kGround, 0);
    std::vector<GenRoom> rooms = clearings(m, rng, 2, 4, 1);
    const Links edges = linkRooms(rng, rooms, 0.15);
    const std::vector<int> number = numberRooms(rooms, edges, bottomMost(rooms));
    commitRooms(m, rooms, number, false, kGround, false);
    std::vector<Way> ways;
    for (const auto& [a, b] : edges) {
        const auto [ax, ay] = centre(rooms[a]);
        const auto [bx, by] = centre(rooms[b]);
        // A path: carve over ground, then mark it.
        std::vector<Way> none;
        for (int y = 0; y < m.height; ++y)
            for (int x = 0; x < m.width; ++x)
                if (m.tile(x, y) == kGround) m.tiles[at(m, x, y)] = kRock; // walk only where nothing is yet
        corridor(m, rng, ax, ay, bx, by, false, none, kPath, true);
        for (int y = 0; y < m.height; ++y)
            for (int x = 0; x < m.width; ++x)
                if (m.tile(x, y) == kRock) m.tiles[at(m, x, y)] = kGround, m.region[at(m, x, y)] = 0;
    }
    (void)ways;
    const GenRoom& first = m.rooms[0];
    for (int y = first.y + first.h / 2; y < m.height; ++y)
        if (m.tile(first.x + first.w / 2, y) == kGround) setCell(m, first.x + first.w / 2, y, kPath, 0);
    trimPaths(m);
    if (m.height >= 20 && rng.chance(0.5)) stream(m, rng);
    // A pond in some clearings.
    std::vector<bool> taken(m.rooms.size(), false);
    for (std::size_t i = 0; i < m.rooms.size(); ++i) {
        const GenRoom& c = m.rooms[i];
        if (c.w < 7 || !rng.chance(0.4)) continue;
        taken[i] = true;
        const GenRoom pond{c.x - 1, c.y - 1, c.w - 2, c.w - 2, 0, 0, "", "", {}};
        for (int y = pond.y; y < pond.y + pond.h; ++y)
            for (int x = pond.x; x < pond.x + pond.w; ++x)
                if (m.tile(x, y) == kGround && inBlob(m, pond, x, y, 0.12) &&
                    std::hypot(x + 0.5 - c.labelX, y + 0.5 - c.labelY) > 1.2)
                    setCell(m, x, y, kWater, 0);
    }
    // Trees: thick where the noise says, never in a clearing or on a path.
    const auto inClearing = [&](int x, int y) {
        return std::any_of(m.rooms.begin(), m.rooms.end(), [&](const GenRoom& c) { return inBlob(m, c, x, y, 0.25); });
    };
    for (int y = 0; y < m.height; ++y)
        for (int x = 0; x < m.width; ++x) {
            if (m.tile(x, y) != kGround || inClearing(x, y)) continue;
            const double density = 0.16 + 0.5 * valueNoise(m.options.seed + 7, x * 0.18, y * 0.18);
            if (hashNoise(m.options.seed, x, y) >= density) continue;
            bool byPath = false;
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx)
                    byPath |= m.tile(x + dx, y + dy) != kGround && inside(m, x + dx, y + dy);
            if (byPath) continue;
            if (rng.chance(0.8))
                m.props.push_back({"tree", x + 0.12, y + 0.12, 0.76, 0.76, true});
            else
                m.props.push_back({"bush", x + 0.15, y + 0.15, 0.7, 0.7, false});
        }
    const auto offPath = [&](const char* kind, int x, int y, bool blocks, double inset, int w = 1) {
        for (int dx = 0; dx < w; ++dx)
            if (m.tile(x + dx, y) != kGround) return false;
        return addProp(m, kind, x, y, blocks, inset, w);
    };
    for (const auto& c : m.rooms)
        if (rng.chance(0.3)) offPath("boulder", c.x + 1, c.y + c.h - 2, true, 0.15);
    // A campfire in one clearing, with seats round it.
    if (m.rooms.size() > 1) {
        const auto camp = static_cast<std::size_t>(rng.range(1, static_cast<int>(m.rooms.size()) - 1));
        const GenRoom& c = m.rooms[camp];
        const int fx = c.x + c.w / 2 + 1, fy = c.y + c.h / 2; // the fire's square
        if (addProp(m, "fire", fx, fy, false, 0.2)) {
            taken[camp] = true;
            addLight(m, fx + 0.5, fy + 0.5, "Campfire", 20, 20);
            for (const auto& [dx, dy] : {std::pair<int, int>{0, -2}, {2, 0}, {0, 2}})
                offPath("stump", fx + dx, fy + dy, true, 0.1);
            offPath("logs", fx + 1, fy - 2, true, 0.05, 2);
        }
    }
    // Standing stones in another.
    for (std::size_t i = 1; i < m.rooms.size(); ++i) {
        const GenRoom& c = m.rooms[i];
        if (taken[i] || c.w < 7 || !rng.chance(0.5)) continue;
        const double r = c.w / 2.0 - 0.9;
        for (int k = 0; k < 8; ++k)
            offPath("boulder", static_cast<int>(std::floor(c.x + c.w / 2.0 + std::cos(k * 0.7854 + 0.39) * r)),
                    static_cast<int>(std::floor(c.y + c.h / 2.0 + std::sin(k * 0.7854 + 0.39) * r)), true, 0.15);
        break;
    }
    // Felled trees under the others.
    for (int y = 1; y < m.height - 1; ++y)
        for (int x = 1; x < m.width - 2; ++x)
            if (hashNoise(m.options.seed + 13, x, y) < 0.012) offPath("stump", x, y, false, 0.1);
}

// Cave: ragged chambers joined by winding tunnels, pools and rubble -------------------------------------------------

void generateCave(GeneratedMap& m, Rng& rng) {
    std::vector<GenRoom> rooms = clearings(m, rng, 2, 5, 2);
    const Links edges = linkRooms(rng, rooms, 0.25);
    const std::vector<int> number = numberRooms(rooms, edges, bottomMost(rooms));
    commitRooms(m, rooms, number, false, kFloor, false);
    for (const auto& c : rooms)
        for (int y = c.y - 1; y <= c.y + c.h; ++y)
            for (int x = c.x - 1; x <= c.x + c.w; ++x)
                if (x > 0 && y > 0 && x < m.width - 1 && y < m.height - 1 && inBlob(m, c, x, y, 0.3)) carve(m, x, y, 0);
    std::vector<Way> none;
    for (const auto& [a, b] : edges) {
        const auto [ax, ay] = centre(rooms[a]);
        const auto [bx, by] = centre(rooms[b]);
        corridor(m, rng, ax, ay, bx, by, false, none, kFloor, true, rng.chance(0.5));
    }
    // Smooth it: rock with open cells all round opens; lone floor cells close.
    for (int pass = 0; pass < 2; ++pass) {
        std::vector<std::uint8_t> next = m.tiles;
        for (int y = 1; y < m.height - 1; ++y)
            for (int x = 1; x < m.width - 1; ++x) {
                int open = 0;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx) open += (dx || dy) && walkable(m, x + dx, y + dy);
                if (!walkable(m, x, y) && open >= 6) next[at(m, x, y)] = kFloor;
            }
        for (int y = 1; y < m.height - 1; ++y)
            for (int x = 1; x < m.width - 1; ++x)
                if (next[at(m, x, y)] == kFloor && m.tiles[at(m, x, y)] == kRock) carve(m, x, y, 0);
    }
    // The way in, from the first chamber down.
    const GenRoom& first = m.rooms[0];
    wayOutDown(m, first.x + first.w / 2, first.y + first.h / 2, kFloor);
    // Keep only what's reached from the first chamber.
    keepReached(m, static_cast<int>(first.labelX), static_cast<int>(first.labelY));
    // Pools, rubble and the odd column of rock.
    for (std::size_t i = 1; i < m.rooms.size(); ++i) {
        const GenRoom& c = m.rooms[i];
        if (rng.chance(0.35)) {
            const GenRoom pool{c.x + c.w / 2, c.y, std::max(2, c.w / 2), std::max(2, c.h / 2), 0, 0, "", "", {}};
            for (int y = pool.y; y < pool.y + pool.h; ++y)
                for (int x = pool.x; x < pool.x + pool.w; ++x)
                    if (m.tile(x, y) == kFloor && inBlob(m, pool, x, y, 0.2) &&
                        !(x == static_cast<int>(c.labelX) && y == static_cast<int>(c.labelY)))
                        setCell(m, x, y, kWater, 0);
        }
        for (int k = 0; k < 2; ++k)
            addProp(m, "rubble", rng.range(c.x, c.x + c.w - 1), rng.range(c.y, c.y + c.h - 1), false);
        if (c.w >= 9 && rng.chance(0.5)) addProp(m, "boulder", c.x + 2, c.y + 2, true, 0.15);
        for (int k = 0; k < c.w / 3; ++k)
            if (rng.chance(0.6))
                addProp(m, "stalagmite", rng.range(c.x, c.x + c.w - 1), rng.range(c.y, c.y + c.h - 1), true, 0.1);
    }
    litter(m, {"rubble", "mushrooms", "rubble", "webs"}, 0.04);
}

// Sewer / mine ------------------------------------------------------------------------------------------------------

void generateSewer(GeneratedMap& m, Rng& rng) {
    // Tunnels on a lattice: a walkway each side of a water channel.
    const int step = m.width >= 30 ? 10 : 7;
    std::vector<int> xs, ys;
    for (int x = 3; x < m.width - 3; x += step) xs.push_back(x);
    for (int y = 3; y < m.height - 3; y += step) ys.push_back(y);
    if (xs.size() < 2) xs = {3, m.width - 4};
    if (ys.size() < 2) ys = {3, m.height - 4};
    const auto tunnel = [&](int ax, int ay, int bx, int by) {
        for (int x = std::min(ax, bx) - 1; x <= std::max(ax, bx) + 1; ++x)
            for (int y = std::min(ay, by) - 1; y <= std::max(ay, by) + 1; ++y) {
                const bool channel = ax == bx ? x == ax : y == ay;
                if (m.tile(x, y) != kWater) setCell(m, x, y, channel ? kWater : kFloor, 0);
            }
    };
    for (std::size_t j = 0; j < ys.size(); ++j)
        for (std::size_t i = 0; i + 1 < xs.size(); ++i)
            if (j == 0 || j + 1 == ys.size() || rng.chance(0.7)) tunnel(xs[i], ys[j], xs[i + 1], ys[j]);
    for (std::size_t i = 0; i < xs.size(); ++i)
        for (std::size_t j = 0; j + 1 < ys.size(); ++j)
            if (i == 0 || rng.chance(0.6)) tunnel(xs[i], ys[j], xs[i], ys[j + 1]);
    // The outfall: the middle tunnel runs out the bottom.
    const int out = xs[xs.size() / 2];
    tunnel(out, ys.back(), out, m.height - 1);
    keepReached(m, out - 1, m.height - 1);
    // Planks over the channel, halfway along a tunnel.
    const auto planks = [&](int x, int y, bool flat) {
        const bool banks = flat ? m.tile(x, y - 1) == kFloor && m.tile(x, y + 1) == kFloor
                                : m.tile(x - 1, y) == kFloor && m.tile(x + 1, y) == kFloor;
        if (m.tile(x, y) == kWater && banks && rng.chance(0.85)) setCell(m, x, y, kWood, 0);
    };
    for (const int y : ys)
        for (std::size_t i = 0; i + 1 < xs.size(); ++i) planks((xs[i] + xs[i + 1]) / 2, y, true);
    for (const int x : xs)
        for (std::size_t j = 0; j + 1 < ys.size(); ++j) planks(x, (ys[j] + ys[j + 1]) / 2, false);
    // Maintenance rooms between the tunnels, each with a short corridor and a door.
    std::vector<GenRoom> rooms =
        placeRooms(rng, m.options.rooms, 3, 5, 1, 1, 1, m.width - 1, m.height - 1, {}, [&](const GenRoom& r) {
            for (int y = r.y - 1; y <= r.y + r.h; ++y)
                for (int x = r.x - 1; x <= r.x + r.w; ++x)
                    if (walkable(m, x, y)) return false;
            return true;
        });
    if (rooms.empty()) rooms.push_back({1, 1, 3, 3, 0, 0, "", "", {}});
    // Each room's nearest tunnel cell.
    std::vector<std::pair<int, int>> target(rooms.size());
    for (std::size_t i = 0; i < rooms.size(); ++i) {
        const auto [cx, cy] = centre(rooms[i]);
        double best = 1e18;
        for (int y = 0; y < m.height; ++y)
            for (int x = 0; x < m.width; ++x)
                if (m.tile(x, y) == kFloor && m.regionAt(x, y) == 0 && std::hypot(x - cx, y - cy) < best) {
                    best = std::hypot(x - cx, y - cy);
                    target[i] = {x, y};
                }
    }
    std::size_t entrance = 0;
    for (std::size_t i = 1; i < rooms.size(); ++i)
        if (std::hypot(centre(rooms[i]).first - out, centre(rooms[i]).second - m.height) <
            std::hypot(centre(rooms[entrance]).first - out, centre(rooms[entrance]).second - m.height))
            entrance = i;
    const std::vector<int> number = numberRooms(rooms, linkRooms(rng, rooms, 0.0), entrance);
    commitRooms(m, rooms, number, true, kFloor);
    std::vector<Way> ways;
    for (std::size_t i = 0; i < rooms.size(); ++i) {
        const auto [cx, cy] = centre(rooms[i]);
        corridor(m, rng, cx, cy, target[i].first, target[i].second, false, ways);
    }
    placeDoors(m, rng, ways, 0.0, 0.3, 0.0);
    for (std::size_t i = 0; i < m.rooms.size(); ++i) {
        const GenRoom& r = m.rooms[i];
        addProp(m, rng.chance(0.5) ? "crate" : "barrel", r.x, r.y, false);
    }
    litter(m, {"rubble", "webs", "puddle", "bonepile", "barrel"}, 0.05);
    // Grates over the channel now and then.
    for (int k = 0; k < 6; ++k) {
        const int x = rng.range(1, m.width - 2), y = rng.range(1, m.height - 2);
        if (m.tile(x, y) == kWater) m.props.push_back({"grate", x + 0.1, y + 0.1, 0.8, 0.8, false});
    }
}

// Track from the way in to about half of a mine's rooms (#511), in one piece: each new line runs to the track that's
// there already, with few bends. Straight lengths are "rail", bends "railbend" (unturned, it joins up and right).
void layRails(GeneratedMap& m, Rng& rng) {
    static constexpr int kStep[4][2] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
    std::vector<int> joins(m.tiles.size(), 0); // a bit for each side the track leaves by
    std::vector<bool> on(m.tiles.size(), false);
    const GenRoom& first = m.rooms[0];
    const int gx = first.x + first.w / 2;
    int gy = first.y + first.h - 1;
    while (gy + 1 < m.height && walkable(m, gx, gy + 1)) ++gy;
    on[at(m, gx, gy)] = true;
    std::vector<std::pair<int, int>> carts;
    for (std::size_t i = m.rooms.size() > 1 ? 1 : 0; i < m.rooms.size(); i += 2) {
        const GenRoom& r = m.rooms[i];
        const int sx = r.x + r.w / 2, sy = r.y + r.h / 2;
        if (on[at(m, sx, sy)]) continue;
        // The cheapest way there; bends and going along a wall cost more. A state is a square and the way it's faced.
        const std::size_t n = m.tiles.size() * 4;
        std::vector<int> cost(n, 1 << 30), from(n, -1);
        using Item = std::pair<int, int>;
        std::priority_queue<Item, std::vector<Item>, std::greater<>> todo;
        for (int d = 0; d < 4; ++d) {
            const std::size_t s = at(m, sx, sy) * 4 + static_cast<std::size_t>(d);
            cost[s] = 0;
            todo.emplace(0, static_cast<int>(s));
        }
        int end = -1;
        while (!todo.empty() && end < 0) {
            const auto [c, state] = todo.top();
            todo.pop();
            if (c > cost[static_cast<std::size_t>(state)]) continue;
            const int cell = state / 4, facing = state % 4, x = cell % m.width, y = cell / m.width;
            if (on[static_cast<std::size_t>(cell)]) {
                end = state;
                break;
            }
            for (int d = 0; d < 4; ++d) {
                const int nx = x + kStep[d][0], ny = y + kStep[d][1];
                if (d == (facing + 2) % 4 || !inside(m, nx, ny) || !walkable(m, nx, ny)) continue;
                int walls = 0;
                for (const auto& s : kStep) walls += !walkable(m, nx + s[0], ny + s[1]);
                const int next = c + 10 + (d == facing ? 0 : 25) + walls * 2;
                const std::size_t to = at(m, nx, ny) * 4 + static_cast<std::size_t>(d);
                if (next >= cost[to]) continue;
                cost[to] = next;
                from[to] = state;
                todo.emplace(next, static_cast<int>(to));
            }
        }
        int cart = 0;
        for (int s = end; s >= 0 && from[static_cast<std::size_t>(s)] >= 0; s = from[static_cast<std::size_t>(s)]) {
            const int d = s % 4, before = from[static_cast<std::size_t>(s)] / 4;
            joins[static_cast<std::size_t>(s / 4)] |= 1 << ((d + 2) % 4);
            joins[static_cast<std::size_t>(before)] |= 1 << d;
            on[static_cast<std::size_t>(s / 4)] = on[static_cast<std::size_t>(before)] = true;
            // A cart stands a little way from the line's end.
            if (before == static_cast<int>(at(m, sx, sy))) cart = s / 4;
        }
        if (cart && rng.chance(0.5)) carts.emplace_back(cart % m.width, cart / m.width);
    }
    joins[at(m, gx, gy)] |= 4; // on out of the mine
    for (int y = 0; y < m.height; ++y)
        for (int x = 0; x < m.width; ++x) {
            const int j = joins[at(m, x, y)];
            if (!j || !on[at(m, x, y)]) continue;
            const bool up = j & 1, right = j & 2, down = j & 4, left = j & 8;
            if ((up != down) && (left != right)) {
                m.props.push_back({"railbend", x + 0.0, y + 0.0, 1, 1, false, up ? (right ? 0 : 3) : (right ? 1 : 2)});
                continue;
            }
            if (up || down) { // a branch off a line across stops at its middle
                const bool half = up != down && (left || right);
                m.props.push_back({"rail", x + 0.35, y + (half && down ? 0.5 : 0.0), 0.3, half ? 0.5 : 1.0, false});
            }
            if (left || right) {
                const bool half = left != right && (up || down);
                m.props.push_back({"rail", x + (half && right ? 0.5 : 0.0), y + 0.35, half ? 0.5 : 1.0, 0.3, false});
            }
        }
    for (const auto& [x, y] : carts) m.props.push_back({"minecart", x + 0.04, y + 0.04, 0.92, 0.92, true});
}

void generateMine(GeneratedMap& m, Rng& rng) {
    std::vector<GenRoom> rooms = placeRooms(rng, m.options.rooms, 4, 8, 2, 1, 1, m.width - 1, m.height - 1);
    if (rooms.empty()) rooms.push_back({1, 1, std::max(3, m.width - 2), std::max(3, m.height - 2), 0, 0, "", "", {}});
    const Links edges = linkRooms(rng, rooms, 0.15);
    const std::vector<int> number = numberRooms(rooms, edges, bottomMost(rooms));
    commitRooms(m, rooms, number, false, kFloor);
    std::vector<Way> none;
    for (const auto& [a, b] : edges) {
        const auto [ax, ay] = centre(rooms[a]);
        const auto [bx, by] = centre(rooms[b]);
        corridor(m, rng, ax, ay, bx, by, false, none, kFloor, true, true);
    }
    const GenRoom& first = m.rooms[0];
    wayOutDown(m, first.x + first.w / 2, first.y + first.h, kFloor);
    layRails(m, rng);
    litter(m, {"rubble", "rubble", "webs"}, 0.04);
    for (const auto& r : m.rooms) {
        if (r.w >= 6 && r.h >= 6) addProp(m, "pillar", r.x + r.w / 2, r.y + 1, true, 0.25);
        if (rng.chance(0.3)) {
            addProp(m, "brazier", r.x, r.y, false, 0.25);
            addLight(m, r.x + 0.5, r.y + 0.5, "Lantern", 30, 30);
        }
    }
}

// Ship / road camp --------------------------------------------------------------------------------------------------

// The biggest ship that fits (#511): a one-mast boat, a two-mast ship with cabins under a raised stern, or a galleon
// with a forecastle too; at a quay, or out at sea.
void generateShip(GeneratedMap& m, Rng& rng) {
    fill(m, kWater, 0);
    m.kind = m.width >= 44 && m.height >= 30 ? "galleon" : m.width >= 27 && m.height >= 25 ? "ship" : "boat";
    if (rng.chance(0.3)) m.kind += " at sea";
    const ShipPlan s = *shipPlan(m);
    for (int y = 0; y < m.height; ++y)
        for (int x = 0; x < m.width; ++x)
            if (s.deck(x, y) || s.sternDeck(x, y) || s.foredeck(x, y)) setCell(m, x, y, kWood, 0);
    // The quay below it, stone from side to side with a gangplank up to the deck, then the shore and the way in.
    const int bottom = s.y + s.beam, quay = bottom + (s.masts > 1 ? 2 : 1), shore = std::min(quay + 6, m.height);
    if (s.quay) {
        for (int y = bottom; y < quay; ++y) setCell(m, s.plank, y, kWood, 0);
        fillBox(m, 0, quay, m.width, shore - quay, kFloor, 0);
        fillBox(m, 0, shore, m.width, m.height - shore, kGround, 0);
        for (int y = shore; y < m.height; ++y)
            for (int x = s.plank - 1; x <= s.plank + 1; ++x) setCell(m, x, y, kPath, 0);
    }
    const int half = s.beam / 2, cy = s.y + half, bow = s.x + s.length;
    std::vector<GenRoom> rooms;
    const auto room = [&](int x, int y, int w, int h, const char* name) {
        rooms.push_back({x, y, w, h, 0, 0, name, "", {}});
    };
    const auto door = [&](int x, int y) {
        MapDoor d;
        d.x1 = d.x2 = x;
        d.y1 = y;
        d.y2 = y + 1;
        m.doors.push_back(d);
    };
    room(s.x + s.aft, s.y, s.length - s.aft - s.fore, s.beam, "Main deck");
    const int cabinEnd = s.x + s.aft;
    if (s.masts == 1 && s.aft) {
        room(s.x, s.y, s.aft, s.beam, "Cabin");
        door(cabinEnd, cy);
    } else if (s.masts > 1) {
        const int back = s.masts > 2 ? 5 : 0; // the captain's, right across the stern
        room(s.x + back, s.y, s.aft - back, half, "Cabin");
        room(s.x + back, cy, s.aft - back, half, back || rng.chance(0.5) ? "Cabin" : "Galley");
        door(cabinEnd, cy - 2);
        door(cabinEnd, cy + 1);
        if (back) {
            room(s.x, s.y, back, s.beam, "Captain's cabin");
            door(s.x + back, rng.chance(0.5) ? cy - 2 : cy + 1);
            room(bow - s.fore, s.y, s.fore, s.beam, "Galley");
            door(bow - s.fore, cy - 1);
        }
    }
    const std::size_t cabins = rooms.size();
    if (s.aft) room(s.x - s.gallery, s.inset, s.aft + s.gallery, s.beam, "Stern deck");
    if (s.fore) room(bow - s.fore, s.inset, s.fore + 1, s.beam, "Foredeck");
    Links edges;
    for (std::size_t i = 1; i < rooms.size(); ++i) edges.emplace_back(0, i);
    const std::vector<int> number = numberRooms(rooms, edges, 0);
    m.rooms.assign(rooms.size(), GenRoom{});
    for (std::size_t i = 0; i < rooms.size(); ++i) {
        GenRoom r = rooms[i];
        r.labelX = r.x + (r.name == "Stern deck" ? r.w * 0.3 : r.w / 2.0); // off the helm
        r.labelY = r.y + (i == 0 ? r.h - 1.5 : r.h / 2.0);                 // off the middle, where the masts stand
        m.rooms[static_cast<std::size_t>(number[i] - 1)] = r;
        if (i == 0 || i >= cabins) continue;
        for (int y = r.y; y < r.y + r.h; ++y)
            for (int x = r.x; x < r.x + r.w; ++x)
                if (s.deck(x, y)) setCell(m, x, y, kWood, number[i]);
    }
    const auto put = [&](const char* kind, int x, int y, int w, int h, int rot) {
        const FurnitureKind* k = furnitureKind(kind);
        if (!addProp(m, kind, x, y, false, 0.04, w, h)) return;
        m.props.back().blocks = k && k->blocksMove;
        m.props.back().rot = rot;
    };
    // Up to the raised decks, along both sides of the ship; the helm on the stern one.
    for (const int y : {s.y + 1, s.y + s.beam - 2}) {
        if (s.masts == 1 && y != s.y + 1) continue;
        if (s.aft) m.props.push_back({"stairs", cabinEnd + 0.04, y + 0.04, 2.92, 0.92, false, 3});
        if (s.fore) m.props.push_back({"stairs", bow - s.fore - 2.96, y + 0.04, 2.92, 0.92, false, 1});
    }
    if (s.aft) m.props.push_back({"helm", cabinEnd - 1.96, s.inset + half - 0.96, 0.92, 1.92, true, 1});
    // Masts down the middle, on the line between two rows; the hatch and the cargo between them, and guns by the rails.
    const int from = cabinEnd + (s.aft ? 3 : 1), to = bow - (s.fore ? s.fore + 3 : s.masts > 1 ? 4 : 3);
    const auto mast = [&](int x) { m.props.push_back({"mast", x + 0.12, cy - 0.38, 0.76, 0.76, true}); };
    if (s.masts == 1) {
        mast((from + to) / 2);
    } else {
        mast(from);
        mast(to - 1);
        if (s.masts > 2) mast((from + to) / 2);
        const int next = s.masts > 2 ? (from + to) / 2 : to - 1; // from the first mast to the next one
        put("hatch", (from + next + 1) / 2 - 1, cy - 1, 2, 2, 0);
        if (s.masts > 2) put("cargo", (next + to) / 2 - 1, cy - 1, 2, 2, 0);
        for (int x = from + 1; x < to; x += 3) {
            put("cannon", x, s.y, 1, 2, 0);
            if (!s.quay || std::abs(x - s.plank) > 1) put("cannon", x, s.y + s.beam - 2, 1, 2, 2);
        }
    }
    for (int k = 0; k < (s.masts == 1 ? 3 : 5); ++k)
        addProp(m, k % 2 ? "barrel" : "ropecoil", rng.range(from, std::max(from, to)),
                rng.range(s.y + 1, s.y + s.beam - 2), false);
    // On the foredeck and what's waiting on the quay.
    if (s.fore) addProp(m, "ropecoil", bow - 2, s.inset + half - 1, false);
    if (s.quay) {
        if (s.masts > 1) // moored by the bow
            m.props.push_back({"rowboat", std::min(bow + 2.5, m.width - 2.0), quay - 4.15, 1.9, 4, false});
        const int deep = shore - quay;
        for (int k = 0; k < m.width / 5; ++k) {
            const int x = rng.range(1, m.width - 4), y = rng.range(quay + 1, std::max(quay + 1, shore - 3));
            if (std::abs(x - s.plank) < 3 || deep < 4) continue;
            if (k % 3 == 0)
                put("cargo", x, y, 2, 2, 0);
            else
                addProp(m, k % 3 == 1 ? "crate" : "barrel", x, y, false);
        }
        if (deep >= 5) addProp(m, "wagon", std::min(s.plank + 4, m.width - 4), shore - 2, true, 0.1, 2, 1);
        for (int y = shore + 1; y < m.height; ++y)
            for (int x = 0; x < m.width; ++x)
                if (std::abs(x - s.plank) > 2 && hashNoise(m.options.seed, x, y) < 0.1)
                    addProp(m, "tree", x, y, true, 0.1);
    }
    addLight(m, cabinEnd + 0.5, cy, "Lantern", 30, 30);
    if (s.masts > 1) addLight(m, bow - s.fore - 1.5, cy, "Lantern", 30, 30);
}

void generateCamp(GeneratedMap& m, Rng& rng) {
    fill(m, kGround, 0);
    // A road across the bottom third, and the way in.
    const int road = m.height * 2 / 3;
    for (int x = 0; x < m.width; ++x)
        for (int y = road; y < road + 3; ++y) setCell(m, x, y, kPath, 0);
    const int cx = m.width / 2, cy = road / 2 + 1;
    for (int y = cy; y < road; ++y) setCell(m, cx, y, kPath, 0);
    // The fire in the middle, tents around it with their flaps facing it.
    std::vector<GenRoom> rooms;
    rooms.push_back({cx - 2, cy - 2, 5, 5, 0, 0, "Campfire", "", {}});
    const int tents = std::clamp(m.options.rooms - 1, 1, 12);
    const double ring = std::min(m.width, road) * 0.32;
    for (int i = 0; i < tents * 6 && static_cast<int>(rooms.size()) <= tents; ++i) {
        const double a = rng.unit() * 2 * 3.14159265358979;
        const int w = rng.range(3, 4), h = rng.range(3, 4);
        GenRoom t{static_cast<int>(cx + std::cos(a) * ring * (0.8 + 0.5 * rng.unit())) - w / 2,
                  static_cast<int>(cy + std::sin(a) * ring * (0.8 + 0.5 * rng.unit())) - h / 2,
                  w,
                  h,
                  0,
                  0,
                  "Tent",
                  "",
                  {}};
        if (t.x < 1 || t.y < 1 || t.x + t.w > m.width - 1 || t.y + t.h > road - 1) continue;
        if (boxesClear(t, rooms, 2)) rooms.push_back(t);
    }
    Links edges;
    for (std::size_t i = 1; i < rooms.size(); ++i) edges.emplace_back(0, i);
    const std::vector<int> number = numberRooms(rooms, edges, 0);
    m.rooms.assign(rooms.size(), GenRoom{});
    for (std::size_t i = 0; i < rooms.size(); ++i) {
        GenRoom r = rooms[i];
        r.labelX = r.x + r.w / 2.0;
        r.labelY = r.y + r.h / 2.0;
        m.rooms[static_cast<std::size_t>(number[i] - 1)] = r;
        if (i > 0) {
            fillBox(m, r.x, r.y, r.w, r.h, kFloor, number[i]);
            const auto [tx, ty] = centre(r);
            const int dx = cx - tx, dy = cy - ty;
            if (std::abs(dx) > std::abs(dy))
                doorOut(m, r, dx > 0 ? 1 : -1, 0, true);
            else
                doorOut(m, r, 0, dy > 0 ? 1 : -1, true);
        }
    }
    if (addProp(m, "fire", cx, cy - 1, false, 0.15)) addLight(m, cx + 0.5, cy - 0.5, "Campfire", 20, 20);
    // Seats round it, a pot and firewood; wagons by the road with hay for the horses, a corner to train in, and trees
    // closing in towards the edges (#511).
    for (const auto& [dx, dy] : {std::pair<int, int>{-2, -1}, {2, -1}, {-1, -3}, {1, -3}, {-2, 1}, {2, 1}})
        addProp(m, "stump", cx + dx, cy + dy, false, 0.1);
    addProp(m, "cauldron", cx + 1, cy - 1, false, 0.1);
    addProp(m, "logs", cx + 3, cy - 2, false, 0.05, 2, 1);
    int wagons = 0;
    for (int k = 0; k < 40 && wagons < 3; ++k) {
        const int x = rng.range(2, m.width - 6), y = road - 2 + (rng.chance(0.3) ? 6 : 0);
        if (std::abs(x + 1 - cx) < 3 || !addProp(m, "wagon", x, y, true, 0.1, 2, 1)) continue;
        ++wagons;
        addProp(m, "hay", x + 3, y, false, 0.1);
        if (rng.chance(0.5)) addProp(m, "barrel", x - 1, y, false);
    }
    for (int k = 0, sets = 0; k < 30 && !sets; ++k) {
        const int x = rng.range(1, m.width - 4), y = rng.range(road + 4, std::max(road + 4, m.height - 3));
        if (!addProp(m, "target", x, y, false, 0.05)) continue;
        ++sets;
        addProp(m, "target", x + 2, y, false, 0.05);
        addProp(m, "armorstand", x + 3, y, false, 0.05);
    }
    for (int k = 0; k < 5; ++k)
        addProp(m, k % 2 ? "crate" : "barrel", rng.range(cx - 6, cx + 6), rng.range(cy - 6, cy + 6), false);
    for (int y = 0; y < m.height; ++y)
        for (int x = 0; x < m.width; ++x) {
            const int edge = std::min({x, y, m.width - 1 - x, m.height - 1 - y});
            const bool byRoad = y >= road - 1 && y <= road + 3;
            if (m.tile(x, y) == kGround && !byRoad && std::hypot(x - cx, y - cy) > ring + 4 &&
                hashNoise(m.options.seed, x, y) < (edge < 2   ? 0.3
                                                   : edge < 4 ? 0.14
                                                              : 0.05))
                addProp(m, "tree", x, y, true, 0.1);
        }
}

} // namespace

std::optional<ShipPlan> shipPlan(const GeneratedMap& m) {
    if (m.options.type != MapType::Ship || m.variant != "ship") return std::nullopt;
    ShipPlan s;
    const std::string size = m.kind.substr(0, m.kind.find(' '));
    if (size != "boat" && size != "ship" && size != "galleon") return std::nullopt;
    s.quay = size == m.kind;
    s.masts = size == "boat" ? 1 : size == "ship" ? 2 : 3;
    s.beam = 2 + (s.masts == 1 ? 2 : s.masts == 2 ? 6 : 8);
    s.gallery = s.masts > 1 ? 2 : 0;
    const int ahead = s.masts == 1 ? 3 : 8; // its figurehead and bowsprit
    const int behind = s.masts == 1 ? 2 : 3;
    s.length = std::clamp(m.width - behind - ahead, 5, s.masts == 1 ? 15 : s.masts == 2 ? 28 : 42) / 2 * 2;
    s.x = behind + std::max(0, (m.width - behind - ahead - s.length) / 2);
    const int plank = s.masts > 1 ? 2 : 1, below = s.quay ? plank + 5 : 1;
    if (s.masts > 1 || (s.length >= 10 && m.height >= 2 * s.beam + 2 + below))
        s.aft = s.masts == 1 ? 4 : 3 + 2 * s.masts;
    if (s.masts > 2) s.fore = 8;
    const int tall = s.beam + (s.aft ? s.beam + 1 : 0); // with the raised decks above it
    const int spare = std::max(0, m.height - tall - below);
    s.inset = std::min(1 + spare / (s.quay ? 4 : 2), std::max(0, m.height - tall));
    s.y = s.inset + tall - s.beam;
    s.plank = s.x + s.aft + (s.length - s.aft - s.fore) / 2 + (s.masts == 1 ? 1 : 0);
    return s;
}

namespace {
// How far a round bow reaches along each row, from its middle out; `k` is the column in its last four.
bool bowSquare(const ShipPlan& s, int k, int row) {
    if (row < 0 || row >= s.beam) return false;
    if (s.masts == 1) return k < 2 || (row > 0 && row < s.beam - 1);
    static constexpr std::array<int, 4> kReach = {4, 4, 3, 2};
    const int out = row < 4 ? 3 - row : row - (s.beam - 4);
    return out < 0 || k < kReach[static_cast<std::size_t>(out)];
}
// The same as a curve: `along` past where it starts, `across` from the middle line.
bool bowCurve(const ShipPlan& s, double along, double across) {
    const double half = s.beam / 2.0;
    across = std::abs(across);
    if (along <= 0) return across <= half;
    if (s.masts == 1) return along <= 5 && across <= half * (1 - std::pow(along / 5, 2.2));
    const double out = std::max(0.0, across - (half - 4));
    return along * along + out * out <= 16;
}
} // namespace

bool ShipPlan::deck(int sx, int sy) const {
    const int along = sx - x, row = sy - y;
    if (along < 0 || along >= length || row < 0 || row >= beam) return false;
    return along < length - 4 || bowSquare(*this, along - (length - 4), row);
}
bool ShipPlan::sternDeck(int sx, int sy) const {
    return aft > 0 && sx >= x - gallery && sx < x + aft && sy >= inset && sy < inset + beam;
}
bool ShipPlan::foredeck(int sx, int sy) const { // a square longer than what's under it
    const int along = sx - (x + length - fore), row = sy - inset;
    if (fore == 0 || along < 0 || along > fore || row < 0 || row >= beam) return false;
    return along < fore - 3 || bowSquare(*this, along - (fore - 3), row);
}
bool ShipPlan::covers(double px, double py) const {
    const double along = px - x, half = beam / 2.0, across = py - y - half;
    const auto stern = [&](double off) { // the windows stand out a little narrower
        return along >= -gallery && (along >= 0 ? std::abs(off) <= half : std::abs(off) <= half + 0.3 * along);
    };
    if (along <= length - 4 && stern(across)) return true;
    if (along > length - 4 && bowCurve(*this, along - (length - 4), across)) return true;
    if (masts > 1 && along > length - 1 && along < length + 6) { // the figurehead's beak
        const double t = (along - length + 1) / 7;
        if (std::abs(across) <= 1.9 * (1 - t) + 0.12) return true;
    }
    if (aft == 0) return false;
    const double above = py - inset - half;
    if (along <= aft && stern(above)) return true;
    const double ahead = along - (length - fore);
    return fore > 0 && ahead >= 0 && bowCurve(*this, ahead - (fore - 3), above);
}

const char* mapTypeName(MapType type) { return kTypes[static_cast<int>(type)].name; }
const char* mapTypeKey(MapType type) { return kTypes[static_cast<int>(type)].key; }
std::optional<MapType> mapTypeFromKey(const std::string& key) {
    for (const auto& t : kTypes)
        if (key == t.key) return t.type;
    return std::nullopt;
}

int generatedAmbient(MapType type) {
    switch (type) {
    case MapType::Dungeon:
    case MapType::Cave:
    case MapType::Sewer: return 2;
    case MapType::Temple: return 1;
    default: return 0;
    }
}

GeneratedMap generateMap(const GenOptions& options) {
    GeneratedMap m;
    m.options = options;
    m.options.width = std::clamp(options.width, kMapMinSide, kMapMaxSide);
    m.options.height = std::clamp(options.height, kMapMinSide, kMapMaxSide);
    m.options.rooms = std::clamp(options.rooms, 1, kMapMaxRooms);
    m.width = m.options.width;
    m.height = m.options.height;
    m.tiles.assign(static_cast<std::size_t>(m.width) * static_cast<std::size_t>(m.height), kRock);
    m.region.assign(m.tiles.size(), -1);
    Rng rng(options.seed);
    switch (m.options.type) {
    case MapType::Dungeon: generateDungeon(m, rng); break;
    case MapType::Cave: generateCave(m, rng); break;
    case MapType::Tavern: generateTavern(m, rng); break;
    case MapType::Forest: generateForest(m, rng); break;
    case MapType::Temple: generateTemple(m, rng); break;
    case MapType::Castle: generateCastle(m, rng); break;
    case MapType::Sewer:
        m.variant = rng.chance(0.5) ? "sewer" : "mine";
        if (m.variant == "sewer")
            generateSewer(m, rng);
        else
            generateMine(m, rng);
        break;
    case MapType::Ship:
        m.variant = rng.chance(0.5) ? "ship" : "camp";
        if (m.variant == "ship")
            generateShip(m, rng);
        else
            generateCamp(m, rng);
        break;
    }
    for (auto& p : m.props) setDefaultEffects(p); // the pieces the layouts placed themselves (trees, the bar...)
    Rng furnish(m.options.seed ^ 0x51u);          // furniture by room role (#518), apart from the layout's numbers
    furnishByRole(m, furnish);
    if (const auto ship = shipPlan(m)) // nothing past the round bow
        m.props.erase(std::remove_if(m.props.begin(), m.props.end(),
                                     [&](const GenProp& p) {
                                         if (p.x < ship->x + ship->length - 4 || p.y < ship->y ||
                                             p.y + p.h > ship->y + ship->beam || p.x > ship->x + ship->length)
                                             return false;
                                         return !ship->covers(p.x + p.w, p.y) || !ship->covers(p.x + p.w, p.y + p.h);
                                     }),
                      m.props.end());
    rebuildWalls(m);
    return m;
}

void rebuildWalls(GeneratedMap& m) {
    std::set<std::array<int, 4>> through; // doors and openings
    // Doors and openings, a square of edge at a time (a door may span more than one).
    const auto addThrough = [&](double x1, double y1, double x2, double y2) {
        if (x1 != std::floor(x1) || y1 != std::floor(y1) || x2 != std::floor(x2) || y2 != std::floor(y2)) return;
        if (y1 == y2)
            for (int x = static_cast<int>(std::min(x1, x2)); x < static_cast<int>(std::max(x1, x2)); ++x)
                through.insert({x, static_cast<int>(y1), x + 1, static_cast<int>(y1)});
        else if (x1 == x2)
            for (int y = static_cast<int>(std::min(y1, y2)); y < static_cast<int>(std::max(y1, y2)); ++y)
                through.insert({static_cast<int>(x1), y, static_cast<int>(x1), y + 1});
    };
    for (const auto& d : m.doors) addThrough(d.x1, d.y1, d.x2, d.y2);
    for (const auto& o : m.openings) addThrough(o.x1, o.y1, o.x2, o.y2);
    const auto blocked = [&](int ax, int ay, int bx, int by) {
        const bool fa = walkable(m, ax, ay), fb = walkable(m, bx, by);
        if (!fa && !fb) return false;
        if ((!fa && !inside(m, ax, ay)) || (!fb && !inside(m, bx, by))) {
            // the map's edge: a wall only where it closes a room
            if (m.regionAt(fa ? ax : bx, fa ? ay : by) <= 0) return false;
        }
        const GenEdge e = edgeBetween(ax, ay, bx, by);
        if (through.count({e.x1, e.y1, e.x2, e.y2})) return false;
        if (fa != fb) return true;
        const int ra = m.regionAt(ax, ay), rb = m.regionAt(bx, by);
        return ra != rb && (ra > 0 || rb > 0); // a room's side, unless it's the same room
    };
    m.walls.clear();
    // Horizontal edges (between rows y - 1 and y), joined along each row.
    for (int y = 0; y <= m.height; ++y)
        for (int x = 0; x < m.width;) {
            if (!blocked(x, y - 1, x, y)) {
                ++x;
                continue;
            }
            int end = x;
            while (end < m.width && blocked(end, y - 1, end, y)) ++end;
            m.walls.push_back(
                {static_cast<double>(x), static_cast<double>(y), static_cast<double>(end), static_cast<double>(y)});
            x = end;
        }
    // Vertical edges (between columns x - 1 and x).
    for (int x = 0; x <= m.width; ++x)
        for (int y = 0; y < m.height;) {
            if (!blocked(x - 1, y, x, y)) {
                ++y;
                continue;
            }
            int end = y;
            while (end < m.height && blocked(x - 1, end, x, end)) ++end;
            m.walls.push_back(
                {static_cast<double>(x), static_cast<double>(y), static_cast<double>(x), static_cast<double>(end)});
            y = end;
        }
    // Props that block sight (#519): their box's four sides.
    for (const auto& p : m.props)
        if (p.sight) {
            m.walls.push_back({p.x, p.y, p.x + p.w, p.y});
            m.walls.push_back({p.x + p.w, p.y, p.x + p.w, p.y + p.h});
            m.walls.push_back({p.x, p.y + p.h, p.x + p.w, p.y + p.h});
            m.walls.push_back({p.x, p.y, p.x, p.y + p.h});
        }
    for (const auto& w : m.extraWalls) m.walls.push_back(w);
}

void setDefaultEffects(GenProp& p) {
    if (const FurnitureKind* k = furnitureKind(p.kind)) {
        p.sight = k->blocksSight;
        p.difficult = k->difficult;
    } else {
        p.sight = p.blocks;
        p.difficult = p.kind == "rubble";
    }
}

bool generatedCellBlocked(const GeneratedMap& m, int x, int y) {
    return std::any_of(m.props.begin(), m.props.end(), [&](const GenProp& p) {
        return p.blocks && x + 0.5 > p.x && x + 0.5 < p.x + p.w && y + 0.5 > p.y && y + 0.5 < p.y + p.h;
    });
}

namespace {
// Whether a box (in squares) lies on open ground inside the map.
bool boxOpen(const GeneratedMap& m, double x, double y, double w, double h) {
    for (int yy = static_cast<int>(std::floor(y + 0.01)); yy < std::ceil(y + h - 0.01); ++yy)
        for (int xx = static_cast<int>(std::floor(x + 0.01)); xx < std::ceil(x + w - 0.01); ++xx)
            if (!inside(m, xx, yy) || !walkable(m, xx, yy)) return false;
    return true;
}
} // namespace

int generatedPropAt(const GeneratedMap& m, double x, double y) {
    for (int i = static_cast<int>(m.props.size()) - 1; i >= 0; --i) {
        const GenProp& p = m.props[static_cast<std::size_t>(i)];
        if (x >= p.x && x <= p.x + p.w && y >= p.y && y <= p.y + p.h) return i;
    }
    return -1;
}

int placeGeneratedProp(GeneratedMap& m, const std::string& kind, int x, int y, int rot) {
    const FurnitureKind* k = furnitureKind(kind);
    if (!k) return -1;
    rot &= 3;
    const int w = rot % 2 ? k->h : k->w, h = rot % 2 ? k->w : k->h;
    if (!boxOpen(m, x, y, w, h)) return -1;
    constexpr double kInset = 0.04;
    m.props.push_back({kind, x + kInset, y + kInset, w - 2 * kInset, h - 2 * kInset, k->blocksMove, rot});
    setDefaultEffects(m.props.back());
    rebuildWalls(m);
    return static_cast<int>(m.props.size()) - 1;
}

bool moveGeneratedProp(GeneratedMap& m, int i, int dx, int dy) {
    if (i < 0 || i >= static_cast<int>(m.props.size())) return false;
    GenProp& p = m.props[static_cast<std::size_t>(i)];
    if ((dx == 0 && dy == 0) || !boxOpen(m, p.x + dx, p.y + dy, p.w, p.h)) return false;
    p.x += dx;
    p.y += dy;
    rebuildWalls(m);
    return true;
}

bool turnGeneratedProp(GeneratedMap& m, int i) {
    if (i < 0 || i >= static_cast<int>(m.props.size())) return false;
    GenProp& p = m.props[static_cast<std::size_t>(i)];
    // About the top-left square: the box's inset kept, its sides swapped.
    const double inset = p.x - std::floor(p.x);
    const double w = p.h + 2 * inset, h = p.w + 2 * inset;
    if (!boxOpen(m, std::floor(p.x), std::floor(p.y), w, h)) return false;
    std::swap(p.w, p.h);
    p.rot = (p.rot + 1) & 3;
    rebuildWalls(m);
    return true;
}

bool deleteGeneratedProp(GeneratedMap& m, int i) {
    if (i < 0 || i >= static_cast<int>(m.props.size())) return false;
    m.props.erase(m.props.begin() + i);
    rebuildWalls(m);
    return true;
}

// Editing (#508) ---------------------------------------------------------------------------------------------------

int generatedRoomAt(const GeneratedMap& m, int x, int y) {
    const int r = m.regionAt(x, y);
    return r > 0 && r <= static_cast<int>(m.rooms.size()) ? r : 0;
}

namespace {
bool inBox(double x, double y, const GenRoom& r) { return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h; }
// Whether an edge (door or opening) lies on the side of room `number`'s cells.
bool onRoomSide(const GeneratedMap& m, int number, double x1, double y1, double x2, double y2) {
    const double mx = (x1 + x2) / 2, my = (y1 + y2) / 2;
    const bool vertical = x1 == x2;
    const int ax = static_cast<int>(std::floor(vertical ? mx - 0.5 : mx)),
              ay = static_cast<int>(std::floor(vertical ? my : my - 0.5));
    const int bx = static_cast<int>(std::floor(vertical ? mx + 0.5 : mx)),
              by = static_cast<int>(std::floor(vertical ? my : my + 0.5));
    return m.regionAt(ax, ay) == number || m.regionAt(bx, by) == number;
}
// Rooms on open ground: what's left when one goes is ground, not rock.
bool outdoorMap(const GeneratedMap& m) {
    return m.options.type == MapType::Tavern || m.options.type == MapType::Castle ||
           m.options.type == MapType::Forest || m.variant == "camp";
}
void dropRoomEdges(GeneratedMap& m, int number) {
    m.doors.erase(std::remove_if(m.doors.begin(), m.doors.end(),
                                 [&](const MapDoor& d) { return onRoomSide(m, number, d.x1, d.y1, d.x2, d.y2); }),
                  m.doors.end());
    m.openings.erase(std::remove_if(m.openings.begin(), m.openings.end(),
                                    [&](const GenEdge& o) { return onRoomSide(m, number, o.x1, o.y1, o.x2, o.y2); }),
                     m.openings.end());
}
} // namespace

int addGeneratedRoom(GeneratedMap& m, int x, int y, int w, int h) {
    if (w < 1 || h < 1 || x < 0 || y < 0 || x + w > m.width || y + h > m.height ||
        static_cast<int>(m.rooms.size()) >= kMapMaxRooms)
        return 0;
    for (int yy = y; yy < y + h; ++yy)
        for (int xx = x; xx < x + w; ++xx)
            if (walkable(m, xx, yy) && m.tile(xx, yy) != kGround) return 0;
    const int number = static_cast<int>(m.rooms.size()) + 1;
    const std::uint8_t tile = m.options.type == MapType::Tavern || m.options.type == MapType::Ship ? kWood : kFloor;
    fillBox(m, x, y, w, h, tile, number);
    GenRoom r{x, y, w, h, x + w / 2.0, y + h / 2.0, "", "", {}};
    m.rooms.push_back(r);
    rebuildWalls(m);
    return number;
}

bool deleteGeneratedRoom(GeneratedMap& m, int number) {
    if (number < 1 || number > static_cast<int>(m.rooms.size())) return false;
    const GenRoom r = m.rooms[static_cast<std::size_t>(number - 1)];
    dropRoomEdges(m, number);
    const bool outdoor = outdoorMap(m);
    for (int y = 0; y < m.height; ++y)
        for (int x = 0; x < m.width; ++x) {
            const int reg = m.regionAt(x, y);
            if (reg == number)
                setCell(m, x, y, outdoor ? kGround : kRock, 0);
            else if (reg > number)
                m.region[at(m, x, y)] = reg - 1;
        }
    m.props.erase(std::remove_if(m.props.begin(), m.props.end(),
                                 [&](const GenProp& p) { return inBox(p.x + p.w / 2, p.y + p.h / 2, r); }),
                  m.props.end());
    m.lights.erase(
        std::remove_if(m.lights.begin(), m.lights.end(), [&](const MapLight& l) { return inBox(l.x, l.y, r); }),
        m.lights.end());
    m.rooms.erase(m.rooms.begin() + number - 1);
    rebuildWalls(m);
    return true;
}

bool moveGeneratedRoom(GeneratedMap& m, int number, int dx, int dy) {
    if (number < 1 || number > static_cast<int>(m.rooms.size()) || (!dx && !dy)) return false;
    GenRoom& r = m.rooms[static_cast<std::size_t>(number - 1)];
    std::vector<std::pair<int, int>> cells;
    for (int y = 0; y < m.height; ++y)
        for (int x = 0; x < m.width; ++x)
            if (m.regionAt(x, y) == number) cells.emplace_back(x, y);
    for (const auto& [x, y] : cells) {
        const int nx = x + dx, ny = y + dy;
        if (!inside(m, nx, ny)) return false;
        if (m.regionAt(nx, ny) != number && walkable(m, nx, ny) && m.tile(nx, ny) != kGround) return false;
    }
    dropRoomEdges(m, number);
    const std::uint8_t tile = m.tile(cells.empty() ? r.x : cells[0].first, cells.empty() ? r.y : cells[0].second);
    for (const auto& [x, y] : cells) setCell(m, x, y, outdoorMap(m) ? kGround : kRock, 0);
    for (const auto& [x, y] : cells) setCell(m, x + dx, y + dy, tile, number);
    for (auto& p : m.props)
        if (inBox(p.x + p.w / 2, p.y + p.h / 2, r)) {
            p.x += dx;
            p.y += dy;
        }
    for (auto& l : m.lights)
        if (inBox(l.x, l.y, r)) {
            l.x += dx;
            l.y += dy;
        }
    r.x += dx;
    r.y += dy;
    r.labelX += dx;
    r.labelY += dy;
    rebuildWalls(m);
    return true;
}

bool rerollGeneratedRoom(GeneratedMap& m, int number, std::uint32_t seed) {
    if (number < 1 || number > static_cast<int>(m.rooms.size())) return false;
    const GenRoom r = m.rooms[static_cast<std::size_t>(number - 1)];
    m.props.erase(std::remove_if(m.props.begin(), m.props.end(),
                                 [&](const GenProp& p) { return inBox(p.x + p.w / 2, p.y + p.h / 2, r); }),
                  m.props.end());
    m.lights.erase(
        std::remove_if(m.lights.begin(), m.lights.end(), [&](const MapLight& l) { return inBox(l.x, l.y, r); }),
        m.lights.end());
    Rng rng(seed);
    const std::vector<GenRoom> all = std::exchange(m.rooms, {r});
    furnishRooms(m, rng, 0.6);
    if (rng.chance(0.3) && addProp(m, "brazier", r.x, r.y, false, 0.25))
        addLight(m, r.x + 0.5, r.y + 0.5, "Brazier", 10, 10);
    m.rooms = all;
    // A new role (#518), other than the one it had, unless the room is one of the generator's own.
    GenRoom& room = m.rooms[static_cast<std::size_t>(number - 1)];
    const auto& roles = rolesFor(m);
    const Role* old = roleNamed(roles, room.name);
    std::vector<const Role*> unused;
    if (old || room.name.empty()) {
        room.name.clear();
        for (const auto& role : roles)
            if (&role != old) unused.push_back(&role);
    }
    furnishRoom(m, rng, number, unused);
    rebuildWalls(m);
    return true;
}

void applyWallEdits(GeneratedMap& m, const std::vector<MapWall>& walls, const std::vector<MapDoor>& doors) {
    const auto key = [](const MapWall& w) {
        const auto r = [](double v) { return static_cast<long long>(std::llround(v * 1000)); };
        return std::array<long long, 4>{r(std::min(w.x1, w.x2)), r(std::min(w.y1, w.y2)), r(std::max(w.x1, w.x2)),
                                        r(std::max(w.y1, w.y2))};
    };
    std::set<std::array<long long, 4>> before, now;
    for (const auto& w : m.walls) before.insert(key(w));
    for (const auto& w : walls) now.insert(key(w));
    // A generated wall taken away: an opening along it (a square at a time, on the grid).
    for (const auto& w : m.walls) {
        if (now.count(key(w)) || w.x1 != std::floor(w.x1) || w.y1 != std::floor(w.y1) || w.x2 != std::floor(w.x2) ||
            w.y2 != std::floor(w.y2))
            continue;
        if (std::any_of(m.extraWalls.begin(), m.extraWalls.end(), [&](const MapWall& e) { return key(e) == key(w); }))
            continue;
        if (w.y1 == w.y2)
            for (int x = static_cast<int>(std::min(w.x1, w.x2)); x < static_cast<int>(std::max(w.x1, w.x2)); ++x)
                m.openings.push_back({x, static_cast<int>(w.y1), x + 1, static_cast<int>(w.y1)});
        else
            for (int y = static_cast<int>(std::min(w.y1, w.y2)); y < static_cast<int>(std::max(w.y1, w.y2)); ++y)
                m.openings.push_back({static_cast<int>(w.x1), y, static_cast<int>(w.x1), y + 1});
    }
    // Walls drawn by hand: the ones that weren't there.
    std::vector<MapWall> extra;
    for (const auto& w : walls)
        if (!before.count(key(w)) ||
            std::any_of(m.extraWalls.begin(), m.extraWalls.end(), [&](const MapWall& e) { return key(e) == key(w); }))
            extra.push_back(w);
    m.extraWalls = extra;
    m.doors.clear();
    for (MapDoor d : doors) {
        d.open = false;
        m.doors.push_back(d);
    }
    rebuildWalls(m);
}

namespace {
// A cell's region as one character: '#' none (rock), '+' a corridor or open ground, rooms 1-61 as 1-9, A-Z, a-z;
// and its tile: '#' rock, '.' floor, '~' water, ',' ground, '=' wood, ':' path.
const char kRoomChars[] = "123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
const char kTileChars[] = "#.~,=:";
char cellChar(const GeneratedMap& m, int x, int y) {
    if (m.tile(x, y) == kRock) return '#';
    const int r = m.regionAt(x, y);
    return r > 0 && r <= 61 ? kRoomChars[r - 1] : '+';
}
} // namespace

std::string generatedMapJson(const GeneratedMap& m) {
    json cells = json::array(), tiles = json::array(), rooms = json::array(), doors = json::array(),
         openings = json::array(), props = json::array(), lights = json::array();
    for (int y = 0; y < m.height; ++y) {
        std::string row, kinds;
        for (int x = 0; x < m.width; ++x) {
            row += cellChar(m, x, y);
            kinds += kTileChars[std::min<int>(m.tile(x, y), 5)];
        }
        cells.push_back(row);
        tiles.push_back(kinds);
    }
    for (const auto& r : m.rooms)
        rooms.push_back({{"box", {r.x, r.y, r.w, r.h}},
                         {"label", {r.labelX, r.labelY}},
                         {"name", r.name},
                         {"key", r.key},
                         {"monsters", r.monsters}});
    for (const auto& d : m.doors)
        doors.push_back({{"line", {d.x1, d.y1, d.x2, d.y2}}, {"locked", d.locked}, {"secret", d.secret}});
    for (const auto& o : m.openings) openings.push_back({o.x1, o.y1, o.x2, o.y2});
    json extra = json::array();
    for (const auto& w : m.extraWalls) extra.push_back({w.x1, w.y1, w.x2, w.y2});
    for (const auto& p : m.props)
        props.push_back({{"kind", p.kind},
                         {"box", {p.x, p.y, p.w, p.h}},
                         {"blocks", p.blocks},
                         {"rot", p.rot},
                         {"sight", p.sight},
                         {"difficult", p.difficult}});
    for (const auto& l : m.lights)
        lights.push_back({{"x", l.x}, {"y", l.y}, {"kind", l.kind}, {"bright", l.bright}, {"dim", l.dim}});
    return json{{"type", mapTypeKey(m.options.type)},
                {"seed", m.options.seed},
                {"rooms", m.options.rooms},
                {"density", m.options.density},
                {"variant", m.variant},
                {"kind", m.kind},
                {"look", m.look},
                {"cells", cells},
                {"tiles", tiles},
                {"roomList", rooms},
                {"doors", doors},
                {"openings", openings},
                {"props", props},
                {"lights", lights},
                {"extraWalls", extra}}
        .dump();
}

std::optional<GeneratedMap> generatedMapFromJson(const std::string& text) {
    const json j = json::parse(text, nullptr, false);
    if (!j.is_object() || !j.contains("cells") || !j["cells"].is_array() || j["cells"].empty()) return std::nullopt;
    GeneratedMap m;
    m.options.type = mapTypeFromKey(j.value("type", std::string())).value_or(MapType::Dungeon);
    m.options.seed = j.value("seed", 1u);
    m.options.rooms = j.value("rooms", 1);
    m.options.density = std::clamp(j.value("density", 1), 0, 2);
    m.variant = j.value("variant", std::string());
    m.kind = j.value("kind", std::string());
    m.look = j.value("look", std::string("ink"));
    m.height = static_cast<int>(j["cells"].size());
    m.width = j["cells"][0].is_string() ? static_cast<int>(j["cells"][0].get<std::string>().size()) : 0;
    if (m.width <= 0 || m.width > 1000 || m.height > 1000) return std::nullopt;
    m.options.width = m.width;
    m.options.height = m.height;
    m.tiles.assign(static_cast<std::size_t>(m.width) * static_cast<std::size_t>(m.height), kRock);
    m.region.assign(m.tiles.size(), -1);
    const std::string chars = kRoomChars, tileChars = kTileChars;
    const json tiles = j.value("tiles", json::array());
    for (int y = 0; y < m.height; ++y) {
        const json& row = j["cells"][static_cast<std::size_t>(y)];
        if (!row.is_string() || static_cast<int>(row.get<std::string>().size()) != m.width) return std::nullopt;
        const std::string s = row.get<std::string>();
        const std::string kinds =
            static_cast<std::size_t>(y) < tiles.size() && tiles[static_cast<std::size_t>(y)].is_string()
                ? tiles[static_cast<std::size_t>(y)].get<std::string>()
                : std::string();
        for (int x = 0; x < m.width; ++x) {
            const char c = s[static_cast<std::size_t>(x)];
            if (c == '#') continue;
            const auto room = chars.find(c);
            const auto kind = static_cast<std::size_t>(x) < kinds.size()
                                  ? tileChars.find(kinds[static_cast<std::size_t>(x)])
                                  : std::string::npos;
            const std::uint8_t tile = kind == std::string::npos || kind == 0 ? static_cast<std::uint8_t>(kFloor)
                                                                             : static_cast<std::uint8_t>(kind);
            setCell(m, x, y, tile, c == '+' || room == std::string::npos ? 0 : static_cast<int>(room) + 1);
        }
    }
    const auto num = [](const json& v, std::size_t i) {
        return v.is_array() && v.size() > i && v[i].is_number() ? v[i].get<double>() : 0.0;
    };
    for (const auto& r : j.value("roomList", json::array())) {
        if (!r.is_object()) continue;
        GenRoom room;
        const json box = r.value("box", json::array()), label = r.value("label", json::array());
        room.x = static_cast<int>(num(box, 0));
        room.y = static_cast<int>(num(box, 1));
        room.w = static_cast<int>(num(box, 2));
        room.h = static_cast<int>(num(box, 3));
        room.labelX = num(label, 0);
        room.labelY = num(label, 1);
        room.name = r.value("name", std::string());
        room.key = r.value("key", std::string());
        for (const auto& mon : r.value("monsters", json::array()))
            if (mon.is_array() && mon.size() == 2 && mon[0].is_string() && mon[1].is_number_integer())
                room.monsters.emplace_back(mon[0].get<std::string>(), std::clamp(mon[1].get<int>(), 1, 50));
        m.rooms.push_back(room);
    }
    for (const auto& d : j.value("doors", json::array())) {
        if (!d.is_object()) continue;
        const json line = d.value("line", json::array());
        MapDoor door;
        door.x1 = num(line, 0);
        door.y1 = num(line, 1);
        door.x2 = num(line, 2);
        door.y2 = num(line, 3);
        door.locked = d.value("locked", false);
        door.secret = d.value("secret", false);
        m.doors.push_back(door);
    }
    for (const auto& o : j.value("openings", json::array()))
        m.openings.push_back({static_cast<int>(num(o, 0)), static_cast<int>(num(o, 1)), static_cast<int>(num(o, 2)),
                              static_cast<int>(num(o, 3))});
    for (const auto& p : j.value("props", json::array())) {
        if (!p.is_object()) continue;
        const json box = p.value("box", json::array());
        m.props.push_back({p.value("kind", std::string()), num(box, 0), num(box, 1), num(box, 2), num(box, 3),
                           p.value("blocks", false), std::clamp(p.value("rot", 0), 0, 3)});
        GenProp& prop = m.props.back();
        setDefaultEffects(prop); // maps from before #519: the kind's defaults (sight only where it blocked)
        if (!furnitureKind(prop.kind) || !prop.blocks) prop.sight = prop.sight && prop.blocks;
        prop.sight = p.value("sight", prop.sight);
        prop.difficult = p.value("difficult", prop.difficult);
    }
    for (const auto& w : j.value("extraWalls", json::array()))
        if (w.is_array() && w.size() == 4) m.extraWalls.push_back({num(w, 0), num(w, 1), num(w, 2), num(w, 3)});
    for (const auto& l : j.value("lights", json::array())) {
        if (!l.is_object()) continue;
        MapLight light;
        light.x = l.value("x", 0.0);
        light.y = l.value("y", 0.0);
        light.kind = l.value("kind", std::string("Light"));
        light.bright = std::clamp(l.value("bright", 10), 0, 1000);
        light.dim = std::clamp(l.value("dim", 10), 0, 1000);
        m.lights.push_back(light);
    }
    rebuildWalls(m);
    return m;
}

namespace {
// Drawing the picture (#507): two looks from the same data. Colors are 0xRRGGBB.
// The unit wall edges round each cell (top, right, bottom, left), not counting props' sides.
struct CellWalls {
    std::vector<std::uint8_t> bits;
    int w = 0;
    bool has(int x, int y, int side) const {
        if (x < 0 || y < 0 || x >= w) return false;
        const std::size_t i = static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x);
        return i < bits.size() && (bits[i] >> side & 1);
    }
};
CellWalls cellWalls(const GeneratedMap& m) {
    CellWalls out;
    out.w = m.width;
    out.bits.assign(static_cast<std::size_t>(m.width) * static_cast<std::size_t>(m.height), 0);
    const auto mark = [&](int x, int y, int side) {
        if (inside(m, x, y)) out.bits[at(m, x, y)] |= static_cast<std::uint8_t>(1 << side);
    };
    std::vector<MapWall> all = m.walls;
    for (const auto& d : m.doors)
        if (d.secret) all.push_back({d.x1, d.y1, d.x2, d.y2});
    for (const auto& wl : all) {
        const bool grid = wl.x1 == std::floor(wl.x1) && wl.y1 == std::floor(wl.y1) && wl.x2 == std::floor(wl.x2) &&
                          wl.y2 == std::floor(wl.y2);
        if (!grid) continue; // a prop's side
        if (wl.y1 == wl.y2) {
            const int y = static_cast<int>(wl.y1);
            for (int x = static_cast<int>(std::min(wl.x1, wl.x2)); x < static_cast<int>(std::max(wl.x1, wl.x2)); ++x) {
                mark(x, y, 0);     // the top of the cell below
                mark(x, y - 1, 2); // the bottom of the cell above
            }
        } else {
            const int x = static_cast<int>(wl.x1);
            for (int y = static_cast<int>(std::min(wl.y1, wl.y2)); y < static_cast<int>(std::max(wl.y1, wl.y2)); ++y) {
                mark(x, y, 3);
                mark(x - 1, y, 1);
            }
        }
    }
    return out;
}

void drawTiles(Canvas& c, const GeneratedMap& m, int px, bool ink) {
    const std::uint32_t seed = m.options.seed;
    const std::optional<ShipPlan> ship = shipPlan(m);
    for (int y = 0; y < c.h; ++y)
        for (int x = 0; x < c.w; ++x) {
            const int cx = x / px, cy = y / px;
            const double fx = static_cast<double>(x) / px, fy = static_cast<double>(y) / px;
            std::uint8_t tile = m.tile(cx, cy);
            if (ship && (tile == kWater || (tile == kWood && (cy < ship->y + ship->beam)))) // its curves
                tile = ship->covers(fx, fy) ? kWood : kWater;
            const double grain =
                valueNoise(seed, fx * 1.7, fy * 1.7) * 0.6 + valueNoise(seed + 9, fx * 7, fy * 7) * 0.4;
            std::uint32_t col = 0;
            if (ink) {
                const std::uint32_t paper = shade(0xf2e8d0, 0.95 + 0.07 * grain);
                col = paper;
                if (tile == kWater) {
                    col = shade(0xd5e1e3, 0.97 + 0.05 * grain);
                    const double wave = std::sin((fx * 6 + std::sin(fy * 3.1) * 0.8) * 3.14159) * std::sin(fy * 12.566);
                    if (wave > 0.93) col = 0x5b7884;
                } else if (tile == kGround || tile == kPath) {
                    if (tile == kPath) col = shade(paper, 0.88);                                        // a light wash
                    if (hashNoise(seed, x / 3, y / 3) < (tile == kPath ? 0.02 : 0.012)) col = 0x6d6253; // stipple
                } else if (tile == kWood) {
                    const double plank = std::fmod(fy * 4, 1.0);
                    if (plank < 0.04) col = 0x8d7b62;
                }
            } else {
                switch (tile) {
                case kRock: col = shade(0x3b352f, 0.8 + 0.4 * grain); break;
                case kFloor: { // flagstones: four to a square, each its own shade
                    const int sx = static_cast<int>(fx * 2), sy = static_cast<int>(fy * 2);
                    const double stone = hashNoise(seed + 1, sx, sy);
                    col = shade(0xb3a993, 0.85 + 0.2 * stone + 0.12 * grain);
                    const double jx = std::fmod(fx * 2, 1.0), jy = std::fmod(fy * 2, 1.0);
                    if (jx < 0.035 || jy < 0.035) col = shade(col, 0.72);
                    break;
                }
                case kWater: {
                    col = shade(0x3f6f8c, 0.85 + 0.3 * grain);
                    if (valueNoise(seed + 5, fx * 5, fy * 9) > 0.86) col = 0x8fb7cc;
                    break;
                }
                case kGround: col = shade(0x6d8a45, 0.8 + 0.35 * grain); break;
                case kWood: {
                    const int plank = static_cast<int>(fy * 4);
                    const double board =
                        hashNoise(seed + 2, static_cast<int>(fx + hashNoise(seed, plank, 0) * 3), plank);
                    col = shade(0x9a6c40, 0.85 + 0.2 * board + 0.1 * grain);
                    if (std::fmod(fy * 4, 1.0) < 0.06) col = shade(col, 0.6);
                    break;
                }
                case kPath: col = shade(0xa98e66, 0.85 + 0.3 * grain); break;
                default: col = 0x777777;
                }
            }
            c.set(x, y, col);
        }
}

// Ink: hatching on the rock along open cells, fading out a square away.
void drawHatching(Canvas& c, const GeneratedMap& m, int px) {
    const double spacing = std::max(3.0, px / 9.0);
    for (int cy = 0; cy < m.height; ++cy)
        for (int cx = 0; cx < m.width; ++cx) {
            if (walkable(m, cx, cy)) continue;
            bool near = false;
            for (int dy = -1; dy <= 1 && !near; ++dy)
                for (int dx = -1; dx <= 1; ++dx) near |= inside(m, cx + dx, cy + dy) && walkable(m, cx + dx, cy + dy);
            if (!near) continue;
            const double angle = (hashNoise(m.options.seed + 4, cx, cy) < 0.5 ? 0.785 : -0.785) +
                                 (hashNoise(m.options.seed + 6, cx, cy) - 0.5) * 0.6;
            const double ca = std::cos(angle), sa = std::sin(angle);
            for (int y = cy * px; y < (cy + 1) * px; ++y)
                for (int x = cx * px; x < (cx + 1) * px; ++x) {
                    // How far to the nearest open cell, in squares.
                    double d = 2;
                    for (int dy = -1; dy <= 1; ++dy)
                        for (int dx = -1; dx <= 1; ++dx) {
                            if (!inside(m, cx + dx, cy + dy) || !walkable(m, cx + dx, cy + dy)) continue;
                            const double ox =
                                std::max({0.0, (cx + dx) * px - (x + 0.5), (x + 0.5) - (cx + dx + 1) * px});
                            const double oy =
                                std::max({0.0, (cy + dy) * px - (y + 0.5), (y + 0.5) - (cy + dy + 1) * px});
                            d = std::min(d, std::hypot(ox, oy) / px);
                        }
                    if (d > 0.9) continue;
                    const double u = std::fmod(std::abs(x * ca + y * sa), spacing);
                    if (u < 1.2) c.blend(x, y, 0x2a241d, (1 - d / 0.9) * 0.85);
                }
        }
}

// Painted: a soft shadow along the walls, on the open side.
void drawWallShadows(Canvas& c, const GeneratedMap& m, const CellWalls& walls, int px) {
    const double reach = px * 0.3;
    for (int cy = 0; cy < m.height; ++cy)
        for (int cx = 0; cx < m.width; ++cx) {
            if (!walkable(m, cx, cy)) continue;
            const bool top = walls.has(cx, cy, 0), right = walls.has(cx, cy, 1), bottom = walls.has(cx, cy, 2),
                       left = walls.has(cx, cy, 3);
            if (!top && !right && !bottom && !left) continue;
            for (int y = cy * px; y < (cy + 1) * px; ++y)
                for (int x = cx * px; x < (cx + 1) * px; ++x) {
                    double d = reach;
                    if (top) d = std::min(d, y - cy * px + 0.5);
                    if (bottom) d = std::min(d, (cy + 1) * px - y - 0.5);
                    if (left) d = std::min(d, x - cx * px + 0.5);
                    if (right) d = std::min(d, (cx + 1) * px - x - 0.5);
                    if (d < reach) c.blend(x, y, 0x000000, 0.35 * (1 - d / reach));
                }
        }
}

void drawGrid(Canvas& c, const GeneratedMap& m, int px, bool ink) {
    const std::uint32_t col = ink ? 0x3a3128 : 0x000000;
    const double a = ink ? 0.22 : 0.16;
    for (int y = 0; y < m.height; ++y)
        for (int x = 0; x < m.width; ++x)
            if (walkable(m, x, y)) {
                c.rect(x * px, y * px, (x + 1) * px, y * px + 1, col, a);
                c.rect(x * px, y * px + 1, x * px + 1, (y + 1) * px, col, a);
            }
}

void drawProps(Canvas& c, const GeneratedMap& m, int px, bool ink) {
    const std::uint32_t pen = 0x1c1712;
    const double lw = std::max(1.5, px * 0.035);
    for (std::size_t i = 0; i < m.props.size(); ++i) {
        const GenProp& p = m.props[i];
        const double x0 = p.x * px, y0 = p.y * px, x1 = (p.x + p.w) * px, y1 = (p.y + p.h) * px;
        // The catalog's pieces (#517), drawn in detail; the older kinds below.
        if (drawFurniture(c, p.kind, x0, y0, x1 - x0, y1 - y0, p.rot, ink,
                          m.options.seed * 31u + static_cast<std::uint32_t>(i)))
            continue;
        const double cx = (x0 + x1) / 2, cy = (y0 + y1) / 2, r = std::min(x1 - x0, y1 - y0) / 2;
        if (!ink) c.disc(cx + r * 0.15, cy + r * 0.2, r * (p.kind == "tree" ? 1.2 : 1.0), 0x000000, 0.25); // shadow
        if (p.kind == "tree") {
            if (ink) {
                // A crown of bumps round the edge.
                for (int k = 0; k < 9; ++k) {
                    const double a = k * 0.698;
                    c.disc(cx + std::cos(a) * r * 0.8, cy + std::sin(a) * r * 0.8, r * 0.38, pen, 1, lw);
                }
                c.disc(cx, cy, r * 0.85, 0xf2e8d0);
                c.disc(cx, cy, r * 0.12, pen);
            } else {
                c.disc(cx, cy, r * 1.15, 0x2c4422);
                c.disc(cx - r * 0.15, cy - r * 0.15, r * 0.85, 0x3f5e2f);
                c.disc(cx - r * 0.35, cy - r * 0.35, r * 0.4, 0x587a40);
            }
        } else if (p.kind == "bush") {
            if (ink)
                c.disc(cx, cy, r * 0.7, pen, 1, lw);
            else
                c.disc(cx, cy, r * 0.8, 0x4f6e38);
        } else if (p.kind == "pillar" || p.kind == "mast" || p.kind == "boulder") {
            if (ink) {
                c.disc(cx, cy, r, p.kind == "pillar" ? pen : 0xf2e8d0);
                c.disc(cx, cy, r, pen, 1, lw);
                if (p.kind == "pillar") c.disc(cx, cy, r * 0.45, 0xf2e8d0);
            } else {
                const std::uint32_t base = p.kind == "mast" ? 0x6e4a2a : 0x8f897e;
                c.disc(cx, cy, r, shade(base, 0.7));
                c.disc(cx - r * 0.1, cy - r * 0.1, r * 0.8, base);
            }
        } else if (p.kind == "fire" || p.kind == "brazier" || p.kind == "hearth") {
            if (ink) {
                c.disc(cx, cy, r, pen, 1, lw);
                for (int k = 0; k < 5; ++k) c.rect(cx - lw / 2, cy - r * 0.6, cx + lw / 2, cy + r * 0.2, pen);
            } else {
                c.disc(cx, cy, r * 1.6, 0xffb347, 0.18);
                c.disc(cx, cy, r, 0x3a2a1c);
                c.disc(cx, cy, r * 0.65, 0xe0782e);
                c.disc(cx, cy, r * 0.32, 0xfbe08a);
            }
        } else if (p.kind == "rubble") {
            for (int k = 0; k < 6; ++k) {
                const double rx = x0 + (x1 - x0) * hashNoise(k + 1, static_cast<int>(x0), static_cast<int>(y0));
                const double ry = y0 + (y1 - y0) * hashNoise(k + 7, static_cast<int>(y0), static_cast<int>(x0));
                if (ink)
                    c.disc(rx, ry, r * 0.16, pen, 1, lw * 0.7);
                else
                    c.disc(rx, ry, r * 0.2, shade(0x8a8276, 0.8 + 0.4 * hashNoise(k, 3, 3)));
            }
        } else if (p.kind == "rail") {
            const std::uint32_t col = ink ? pen : 0x4a4038;
            if (p.h > p.w) { // up and down the map
                c.rect(x0, y0, x0 + lw, y1, col);
                c.rect(x1 - lw, y0, x1, y1, col);
                for (double t = y0 + px * 0.15; t < y1; t += px * 0.33)
                    c.rect(x0 - lw, t, x1 + lw, t + lw * 1.5, ink ? pen : 0x6b5034);
                continue;
            }
            c.rect(x0, y0, x1, y0 + lw, col);
            c.rect(x0, y1 - lw, x1, y1, col);
            for (double t = x0 + px * 0.15; t < x1; t += px * 0.33)
                c.rect(t, y0 - lw, t + lw * 1.5, y1 + lw, ink ? pen : 0x6b5034);
        } else if (p.kind == "railbend") { // round the corner between the two sides it joins
            const double ox = p.rot == 0 || p.rot == 1 ? x1 : x0, oy = p.rot == 0 || p.rot == 3 ? y0 : y1;
            const double sx = ox == x1 ? -1 : 1, sy = oy == y0 ? 1 : -1;
            const auto dots = [&](double a, double from, double to, double size, std::uint32_t col) {
                for (double d = from; d <= to; d += 0.02)
                    c.disc(ox + sx * std::cos(a) * d * px, oy + sy * std::sin(a) * d * px, size, col);
            };
            for (const double a : {0.26, 0.78, 1.31}) dots(a, 0.29, 0.71, lw * 0.75, ink ? pen : 0x6b5034);
            for (double a = 0; a <= 1.571; a += 0.03) {
                dots(a, 0.36, 0.36, lw * 0.6, ink ? pen : 0x4a4038);
                dots(a, 0.64, 0.64, lw * 0.6, ink ? pen : 0x4a4038);
            }
        } else if (p.kind == "well") {
            c.disc(cx, cy, r, ink ? pen : 0x6d655a);
            c.disc(cx, cy, r * 0.7, ink ? 0xd5e1e3 : 0x2c4b5c);
        } else if (p.kind == "grate") {
            for (double gx = x0; gx < x1; gx += px / 5.0) c.rect(gx, y0, gx + lw, y1, ink ? pen : 0x2e2a26);
            c.frame(x0, y0, x1, y1, lw, ink ? pen : 0x2e2a26);
        } else {
            static const std::map<std::string, std::uint32_t> kColor = {
                {"altar", 0xd8d0c0}, {"statue", 0xa29c92}, {"table", 0x8a5f35},      {"bed", 0x8a4b3a},
                {"bar", 0x6b4325},   {"barrel", 0x7a5232}, {"crate", 0xa07848},      {"wagon", 0x6e4a2a},
                {"hatch", 0x5e4128}, {"cart", 0x6a5a48},   {"sarcophagus", 0xbab19f}};
            const auto it = kColor.find(p.kind);
            const std::uint32_t col = it == kColor.end() ? 0x8a7a66 : it->second;
            if (p.kind == "barrel") {
                if (ink)
                    c.disc(cx, cy, r, pen, 1, lw);
                else {
                    c.disc(cx, cy, r, shade(col, 0.7));
                    c.disc(cx, cy, r * 0.8, col);
                }
                continue;
            }
            if (ink) {
                c.frame(x0, y0, x1, y1, lw, pen);
                if (p.kind == "crate" || p.kind == "hatch") // a cross on boxes and hatches
                    for (double t = 0; t <= 1; t += 0.01) {
                        c.rect(x0 + (x1 - x0) * t - lw / 2, y0 + (y1 - y0) * t - lw / 2, x0 + (x1 - x0) * t + lw / 2,
                               y0 + (y1 - y0) * t + lw / 2, pen);
                    }
                if (p.kind == "bed") c.rect(x0, y0, x1, y0 + (y1 - y0) * 0.25, pen, 0.35);
            } else {
                c.rect(x0, y0, x1, y1, shade(col, 0.65));
                c.rect(x0 + lw, y0 + lw, x1 - lw, y1 - lw, col);
                if (p.kind == "bed") c.rect(x0 + lw, y0 + lw, x1 - lw, y0 + (y1 - y0) * 0.28, 0xe8e0d0);
            }
        }
    }
}

// A ship's side and the quay's edge: a line between them and the water (#511).
void drawShores(Canvas& c, const GeneratedMap& m, int px, bool ink) {
    if (m.options.type != MapType::Ship || m.variant != "ship") return;
    const std::optional<ShipPlan> ship = shipPlan(m);
    if (ship) {
        const double t = std::max(1.5, px * 0.11) / px;
        const std::uint32_t side = ink ? 0x1c1712 : 0x4a3018;
        const auto line = [&](double x0, double y0, double x1, double y1) {
            c.rect(x0 * px, y0 * px, x1 * px, y1 * px, side);
        };
        const double middle = ship->y + ship->beam / 2.0, bow = ship->x + ship->length;
        if (ship->masts > 1)
            line(bow, middle - t * 0.6, bow + 7.4, middle + t * 0.6); // the bowsprit
        else
            line(bow, middle - t * 0.6, bow + 2.6, middle + t * 0.6);
        for (int y = 0; y < c.h; ++y)
            for (int x = 0; x < c.w; ++x) {
                const double fx = (x + 0.5) / px, fy = (y + 0.5) / px;
                if (fy > ship->y + ship->beam || !ship->covers(fx, fy)) continue;
                bool edge = false;
                for (const auto& [dx, dy] : {std::pair<double, double>{t, 0}, {-t, 0}, {0, t}, {0, -t}})
                    edge = edge || !ship->covers(fx + dx, fy + dy);
                if (edge) c.set(x, y, side);
            }
        // The panes of the stern windows.
        if (ship->gallery)
            for (int y = 2; y < ship->beam; y += 2)
                line(ship->x - ship->gallery, ship->y + y - t / 3, ship->x, ship->y + y + t / 3);
    }
    for (int y = 0; y < m.height; ++y)
        for (int x = 0; x < m.width; ++x) {
            const std::uint8_t tile = m.tile(x, y);
            if (tile != kWood && tile != kFloor) continue;
            if (ship && tile == kWood && y < ship->y + ship->beam) continue;
            const double t = std::max(1.0, px * (tile == kWood ? 0.06 : 0.03));
            const std::uint32_t col = ink ? 0x1c1712 : tile == kWood ? 0x4a3018 : 0x5a5348;
            const auto water = [&](int wx, int wy) { return inside(m, wx, wy) && m.tile(wx, wy) == kWater; };
            const double x0 = x * px, y0 = y * px, x1 = x0 + px, y1 = y0 + px;
            if (water(x, y - 1)) c.rect(x0 - t, y0 - t, x1 + t, y0 + t, col);
            if (water(x, y + 1)) c.rect(x0 - t, y1 - t, x1 + t, y1 + t, col);
            if (water(x - 1, y)) c.rect(x0 - t, y0 - t, x0 + t, y1 + t, col);
            if (water(x + 1, y)) c.rect(x1 - t, y0 - t, x1 + t, y1 + t, col);
        }
}

void drawWalls(Canvas& c, const GeneratedMap& m, int px, bool ink) {
    const double t = std::max(2.0, px * (ink ? 0.07 : 0.09));
    const auto line = [&](double x1, double y1, double x2, double y2, double half, std::uint32_t col) {
        c.rect(std::min(x1, x2) * px - half, std::min(y1, y2) * px - half, std::max(x1, x2) * px + half,
               std::max(y1, y2) * px + half, col);
    };
    std::vector<MapWall> all = m.extraWalls;
    for (const auto& wl : m.walls)
        if (wl.x1 == std::floor(wl.x1) && wl.y1 == std::floor(wl.y1) && wl.x2 == std::floor(wl.x2) &&
            wl.y2 == std::floor(wl.y2))
            all.push_back(wl); // not props' sides: they're drawn as themselves
    for (const auto& d : m.doors)
        if (d.secret) all.push_back({d.x1, d.y1, d.x2, d.y2}); // looks like wall to players
    if (const auto ship = shipPlan(m)) {                       // the round bow's side is drawn as a curve
        const double round = ship->x + ship->length - 4;
        for (auto& wl : all) {
            const bool flat = wl.y1 == wl.y2 && (wl.y1 == ship->y || wl.y1 == ship->y + ship->beam);
            if (flat && std::max(wl.x1, wl.x2) > round) {
                wl.x1 = std::min(wl.x1, round);
                wl.x2 = std::min(wl.x2, round);
            }
        }
        all.erase(std::remove_if(all.begin(), all.end(),
                                 [&](const MapWall& wl) {
                                     return std::min(wl.x1, wl.x2) >= round && std::min(wl.y1, wl.y2) >= ship->y &&
                                            std::max(wl.y1, wl.y2) <= ship->y + ship->beam;
                                 }),
                  all.end());
    }
    for (const auto& wl : all) line(wl.x1, wl.y1, wl.x2, wl.y2, t, ink ? 0x16120e : 0x2b2724);
    if (!ink)
        for (const auto& wl : all) line(wl.x1, wl.y1, wl.x2, wl.y2, t * 0.4, 0x6a645c);
    // Door posts: a block at each end of a doorway.
    for (const auto& d : m.doors) {
        if (d.secret) continue;
        for (const auto& [x, y] : {std::pair<double, double>{d.x1, d.y1}, {d.x2, d.y2}})
            c.rect(x * px - t * 1.3, y * px - t * 1.3, x * px + t * 1.3, y * px + t * 1.3, ink ? 0x16120e : 0x2b2724);
    }
}
} // namespace

std::vector<std::uint8_t> renderGeneratedMap(const GeneratedMap& m, int px) {
    px = std::clamp(px, 8, 200);
    const bool ink = m.look != "painted";
    Canvas c(m.width * px, m.height * px);
    drawTiles(c, m, px, ink);
    if (ink)
        drawHatching(c, m, px);
    else
        drawWallShadows(c, m, cellWalls(m), px);
    drawGrid(c, m, px, ink);
    drawShores(c, m, px, ink);
    drawProps(c, m, px, ink);
    drawWalls(c, m, px, ink);
    return c.px;
}

} // namespace dnd
