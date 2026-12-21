#include "core/map_generator.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>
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

std::size_t at(const GeneratedMap& m, int x, int y) { return static_cast<std::size_t>(y * m.width + x); }

void carve(GeneratedMap& m, int x, int y, int region) {
    if (x < 0 || y < 0 || x >= m.width || y >= m.height) return;
    m.tiles[at(m, x, y)] = kFloor;
    m.region[at(m, x, y)] = region;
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

// A corridor from cell a to cell b (an L, which way first by chance); the edges where it goes in or out of a room.
void corridor(GeneratedMap& m, Rng& rng, int ax, int ay, int bx, int by, bool loop, std::vector<Way>& ways) {
    std::vector<std::pair<int, int>> path{{ax, ay}};
    const bool horizontalFirst = rng.chance(0.5);
    int x = ax, y = ay;
    const auto stepX = [&] {
        while (x != bx) {
            x += bx > x ? 1 : -1;
            path.push_back({x, y});
        }
    };
    const auto stepY = [&] {
        while (y != by) {
            y += by > y ? 1 : -1;
            path.push_back({x, y});
        }
    };
    if (horizontalFirst) {
        stepX();
        stepY();
    } else {
        stepY();
        stepX();
    }
    for (std::size_t i = 0; i < path.size(); ++i) {
        const auto [px, py] = path[i];
        if (m.tile(px, py) == kRock) carve(m, px, py, 0);
        if (i == 0) continue;
        const auto [qx, qy] = path[i - 1];
        const int ra = m.regionAt(qx, qy), rb = m.regionAt(px, py);
        if (ra != rb && (ra > 0 || rb > 0)) ways.push_back({edgeBetween(qx, qy, px, py), loop});
    }
}

void generateDungeon(GeneratedMap& m, Rng& rng) {
    const int target = m.options.rooms;
    const int maxSide =
        std::clamp(static_cast<int>(std::sqrt(m.width * m.height / std::max(1.0, target * 1.0)) * 0.8), 4, 12);
    std::vector<GenRoom> rooms;
    for (int attempt = 0; attempt < target * 80 && static_cast<int>(rooms.size()) < target; ++attempt) {
        GenRoom r;
        r.w = rng.range(3, maxSide);
        r.h = rng.range(3, maxSide);
        if (r.w + 2 > m.width || r.h + 2 > m.height) continue;
        r.x = rng.range(1, m.width - r.w - 1);
        r.y = rng.range(1, m.height - r.h - 1);
        const bool clear = std::none_of(rooms.begin(), rooms.end(), [&](const GenRoom& o) {
            return r.x < o.x + o.w + 2 && o.x < r.x + r.w + 2 && r.y < o.y + o.h + 2 && o.y < r.y + r.h + 2;
        });
        if (clear) rooms.push_back(r);
    }
    if (rooms.empty()) { // a tiny map: one room in the middle
        GenRoom r;
        r.w = std::max(1, m.width - 2);
        r.h = std::max(1, m.height - 2);
        r.x = 1;
        r.y = 1;
        rooms.push_back(r);
    }
    // The way in: the room nearest the bottom edge. Rooms are numbered outward from it, along the corridors.
    const auto centre = [](const GenRoom& r) { return std::make_pair(r.x + r.w / 2, r.y + r.h / 2); };
    const std::size_t n = rooms.size();
    std::vector<std::vector<std::size_t>> links(n);
    std::vector<std::pair<std::size_t, std::size_t>> edges;
    {
        // Prim's tree over the room middles, so every room is reached.
        std::vector<bool> in(n, false);
        in[0] = true;
        for (std::size_t added = 1; added < n; ++added) {
            double best = 1e18;
            std::size_t from = 0, to = 0;
            for (std::size_t a = 0; a < n; ++a)
                if (in[a])
                    for (std::size_t b = 0; b < n; ++b)
                        if (!in[b]) {
                            const auto [ax, ay] = centre(rooms[a]);
                            const auto [bx, by] = centre(rooms[b]);
                            const double d = std::hypot(ax - bx, ay - by);
                            if (d < best) {
                                best = d;
                                from = a;
                                to = b;
                            }
                        }
            in[to] = true;
            edges.push_back({from, to});
        }
    }
    const std::size_t treeEdges = edges.size();
    // A few loops: each room may join its nearest room it isn't joined to.
    for (std::size_t a = 0; a < n && n > 3; ++a) {
        if (!rng.chance(0.25)) continue;
        double best = 1e18;
        std::size_t to = a;
        for (std::size_t b = 0; b < n; ++b) {
            if (b == a) continue;
            const bool joined = std::any_of(edges.begin(), edges.end(), [&](const auto& e) {
                return (e.first == a && e.second == b) || (e.first == b && e.second == a);
            });
            if (joined) continue;
            const auto [ax, ay] = centre(rooms[a]);
            const auto [bx, by] = centre(rooms[b]);
            const double d = std::hypot(ax - bx, ay - by);
            if (d < best) {
                best = d;
                to = b;
            }
        }
        if (to != a) edges.push_back({a, to});
    }
    for (const auto& [a, b] : edges) {
        links[a].push_back(b);
        links[b].push_back(a);
    }
    // Number them: breadth first from the way in.
    std::size_t entrance = 0;
    for (std::size_t i = 1; i < n; ++i)
        if (rooms[i].y + rooms[i].h > rooms[entrance].y + rooms[entrance].h) entrance = i;
    std::vector<int> number(n, 0);
    std::queue<std::size_t> queue;
    queue.push(entrance);
    number[entrance] = 1;
    int next = 2;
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
    m.rooms.assign(n, GenRoom{});
    for (std::size_t i = 0; i < n; ++i) {
        GenRoom r = rooms[i];
        r.labelX = r.x + r.w / 2.0;
        r.labelY = r.y + r.h / 2.0;
        m.rooms[static_cast<std::size_t>(number[i] - 1)] = r;
        for (int y = r.y; y < r.y + r.h; ++y)
            for (int x = r.x; x < r.x + r.w; ++x) carve(m, x, y, number[i]);
    }
    // Corridors, in order, and the doors where they meet rooms.
    std::vector<Way> ways;
    for (std::size_t e = 0; e < edges.size(); ++e) {
        const auto [a, b] = edges[e];
        const auto [ax, ay] = centre(rooms[a]);
        const auto [bx, by] = centre(rooms[b]);
        corridor(m, rng, ax, ay, bx, by, e >= treeEdges, ways);
    }
    std::vector<GenEdge> seen;
    for (const auto& w : ways) {
        if (std::find(seen.begin(), seen.end(), w.edge) != seen.end()) continue;
        seen.push_back(w.edge);
        if (rng.chance(0.2)) {
            m.openings.push_back(w.edge);
            continue;
        }
        MapDoor d;
        d.x1 = w.edge.x1;
        d.y1 = w.edge.y1;
        d.x2 = w.edge.x2;
        d.y2 = w.edge.y2;
        d.secret = w.loop && rng.chance(0.35);
        d.locked = !d.secret && rng.chance(0.15);
        m.doors.push_back(d);
    }
    // The way in: an opening from the first room out through the bottom, when the room touches nothing below.
    const GenRoom& first = m.rooms[0];
    const int gx = first.x + first.w / 2;
    for (int y = first.y + first.h; y < m.height; ++y) {
        if (m.tile(gx, y) != kRock) break;
        carve(m, gx, y, 0);
        if (y == first.y + first.h) m.openings.push_back(edgeBetween(gx, y - 1, gx, y));
    }
}

} // namespace

const char* mapTypeName(MapType type) { return kTypes[static_cast<int>(type)].name; }
const char* mapTypeKey(MapType type) { return kTypes[static_cast<int>(type)].key; }
std::optional<MapType> mapTypeFromKey(const std::string& key) {
    for (const auto& t : kTypes)
        if (key == t.key) return t.type;
    return std::nullopt;
}

GeneratedMap generateMap(const GenOptions& options) {
    GeneratedMap m;
    m.options = options;
    m.options.width = std::clamp(options.width, kMapMinSide, kMapMaxSide);
    m.options.height = std::clamp(options.height, kMapMinSide, kMapMaxSide);
    m.options.rooms = std::clamp(options.rooms, 1, kMapMaxRooms);
    m.width = m.options.width;
    m.height = m.options.height;
    m.tiles.assign(static_cast<std::size_t>(m.width * m.height), kRock);
    m.region.assign(m.tiles.size(), -1);
    Rng rng(options.seed);
    switch (m.options.type) {
    default: generateDungeon(m, rng); break;
    }
    rebuildWalls(m);
    return m;
}

void rebuildWalls(GeneratedMap& m) {
    std::set<std::array<int, 4>> through; // doors and openings
    for (const auto& d : m.doors)
        through.insert(
            {static_cast<int>(d.x1), static_cast<int>(d.y1), static_cast<int>(d.x2), static_cast<int>(d.y2)});
    for (const auto& o : m.openings) through.insert({o.x1, o.y1, o.x2, o.y2});
    const auto blocked = [&](int ax, int ay, int bx, int by) {
        const bool fa = m.tile(ax, ay) == kFloor, fb = m.tile(bx, by) == kFloor;
        if (!fa && !fb) return false;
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
}

namespace {
// A cell as one character: '#' rock, '+' corridor, and rooms 1-61 as 1-9, A-Z, a-z.
const char kRoomChars[] = "123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
char cellChar(const GeneratedMap& m, int x, int y) {
    if (m.tile(x, y) == kRock) return '#';
    const int r = m.regionAt(x, y);
    return r > 0 && r <= 61 ? kRoomChars[r - 1] : '+';
}
} // namespace

std::string generatedMapJson(const GeneratedMap& m) {
    json cells = json::array(), rooms = json::array(), doors = json::array(), openings = json::array();
    for (int y = 0; y < m.height; ++y) {
        std::string row;
        for (int x = 0; x < m.width; ++x) row += cellChar(m, x, y);
        cells.push_back(row);
    }
    for (const auto& r : m.rooms)
        rooms.push_back(
            {{"box", {r.x, r.y, r.w, r.h}}, {"label", {r.labelX, r.labelY}}, {"name", r.name}, {"key", r.key}});
    for (const auto& d : m.doors)
        doors.push_back({{"line", {d.x1, d.y1, d.x2, d.y2}}, {"locked", d.locked}, {"secret", d.secret}});
    for (const auto& o : m.openings) openings.push_back({o.x1, o.y1, o.x2, o.y2});
    return json{{"type", mapTypeKey(m.options.type)},
                {"seed", m.options.seed},
                {"rooms", m.options.rooms},
                {"look", m.look},
                {"cells", cells},
                {"roomList", rooms},
                {"doors", doors},
                {"openings", openings}}
        .dump();
}

std::optional<GeneratedMap> generatedMapFromJson(const std::string& text) {
    const json j = json::parse(text, nullptr, false);
    if (!j.is_object() || !j.contains("cells") || !j["cells"].is_array() || j["cells"].empty()) return std::nullopt;
    GeneratedMap m;
    m.options.type = mapTypeFromKey(j.value("type", std::string())).value_or(MapType::Dungeon);
    m.options.seed = j.value("seed", 1u);
    m.options.rooms = j.value("rooms", 1);
    m.look = j.value("look", std::string("ink"));
    m.height = static_cast<int>(j["cells"].size());
    m.width = j["cells"][0].is_string() ? static_cast<int>(j["cells"][0].get<std::string>().size()) : 0;
    if (m.width <= 0 || m.width > 1000 || m.height > 1000) return std::nullopt;
    m.options.width = m.width;
    m.options.height = m.height;
    m.tiles.assign(static_cast<std::size_t>(m.width * m.height), kRock);
    m.region.assign(m.tiles.size(), -1);
    const std::string chars = kRoomChars;
    for (int y = 0; y < m.height; ++y) {
        const json& row = j["cells"][static_cast<std::size_t>(y)];
        if (!row.is_string() || static_cast<int>(row.get<std::string>().size()) != m.width) return std::nullopt;
        const std::string s = row.get<std::string>();
        for (int x = 0; x < m.width; ++x) {
            const char c = s[static_cast<std::size_t>(x)];
            if (c == '#') continue;
            const auto room = chars.find(c);
            carve(m, x, y, c == '+' || room == std::string::npos ? 0 : static_cast<int>(room) + 1);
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
    rebuildWalls(m);
    return m;
}

namespace {
struct Canvas {
    int w, h;
    std::vector<std::uint8_t> px;
    Canvas(int width, int height) : w(width), h(height), px(static_cast<std::size_t>(width) * height * 4, 255) {}
    void blend(int x, int y, std::uint32_t rgb, double a) {
        if (x < 0 || y < 0 || x >= w || y >= h || a <= 0) return;
        std::uint8_t* p = &px[(static_cast<std::size_t>(y) * w + x) * 4];
        const double k = std::min(1.0, a);
        p[0] = static_cast<std::uint8_t>(p[0] + (((rgb >> 16) & 255) - p[0]) * k);
        p[1] = static_cast<std::uint8_t>(p[1] + (((rgb >> 8) & 255) - p[1]) * k);
        p[2] = static_cast<std::uint8_t>(p[2] + ((rgb & 255) - p[2]) * k);
        p[3] = 255;
    }
    void rect(double x0, double y0, double x1, double y1, std::uint32_t rgb, double a = 1) {
        const int ix0 = std::max(0, static_cast<int>(std::floor(x0))),
                  iy0 = std::max(0, static_cast<int>(std::floor(y0)));
        const int ix1 = std::min(w, static_cast<int>(std::ceil(x1))),
                  iy1 = std::min(h, static_cast<int>(std::ceil(y1)));
        for (int y = iy0; y < iy1; ++y)
            for (int x = ix0; x < ix1; ++x) blend(x, y, rgb, a);
    }
};
} // namespace

std::vector<std::uint8_t> renderGeneratedMap(const GeneratedMap& m, int px) {
    px = std::clamp(px, 8, 200);
    Canvas c(m.width * px, m.height * px);
    const std::uint32_t rock = 0x2b2620, floor = 0xe3d6b8, ink = 0x1c1712;
    c.rect(0, 0, c.w, c.h, rock);
    for (int y = 0; y < m.height; ++y)
        for (int x = 0; x < m.width; ++x)
            if (m.tile(x, y) == kFloor) c.rect(x * px, y * px, (x + 1) * px, (y + 1) * px, floor);
    // The grid on the floor.
    for (int y = 0; y < m.height; ++y)
        for (int x = 0; x < m.width; ++x)
            if (m.tile(x, y) == kFloor) {
                c.rect(x * px, y * px, (x + 1) * px, y * px + 1, ink, 0.18);
                c.rect(x * px, y * px + 1, x * px + 1, (y + 1) * px, ink, 0.18);
            }
    const double t = std::max(2.0, px * 0.09);
    const auto line = [&](double x1, double y1, double x2, double y2, double half) {
        c.rect(std::min(x1, x2) * px - half, std::min(y1, y2) * px - half, std::max(x1, x2) * px + half,
               std::max(y1, y2) * px + half, ink);
    };
    for (const auto& wl : m.walls) line(wl.x1, wl.y1, wl.x2, wl.y2, t);
    for (const auto& d : m.doors)
        if (d.secret) line(d.x1, d.y1, d.x2, d.y2, t); // looks like wall to players
    return c.px;
}

} // namespace dnd
