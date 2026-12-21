#include "core/battle_map.h"

#include "core/own_background.h" // base64Encode
#include "core/storage.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>

namespace dnd {

using json = nlohmann::json;

std::pair<int, int> BattleMap::cellAt(double x, double y) const {
    const double c = std::max(1.0, cell);
    return {static_cast<int>(std::floor((x - offsetX) / c)), static_cast<int>(std::floor((y - offsetY) / c))};
}

std::pair<double, double> BattleMap::cellOrigin(int col, int row) const {
    return {offsetX + col * cell, offsetY + row * cell};
}

const MapLightKind kMapLightKinds[] = {{"Torch", 20, 20},   {"Lantern", 30, 30},  {"Candle", 5, 5},
                                       {"Brazier", 10, 10}, {"Campfire", 20, 20}, {"Window", 15, 15}};
const int kMapLightKindCount = static_cast<int>(sizeof(kMapLightKinds) / sizeof(kMapLightKinds[0]));

std::pair<double, double> BattleMap::toGrid(double px, double py) const {
    const double c = std::max(1.0, cell);
    return {(px - offsetX) / c, (py - offsetY) / c};
}

double distanceToSegment(double px, double py, double x1, double y1, double x2, double y2) {
    const double dx = x2 - x1, dy = y2 - y1, len2 = dx * dx + dy * dy;
    const double t = len2 > 0 ? std::clamp(((px - x1) * dx + (py - y1) * dy) / len2, 0.0, 1.0) : 0.0;
    return std::hypot(px - (x1 + t * dx), py - (y1 + t * dy));
}

namespace {
template <class List, class Distance>
int nearest(const List& list, double tolerance, Distance distance) {
    int best = -1;
    double bestDistance = tolerance;
    for (std::size_t i = 0; i < list.size(); ++i)
        if (const double d = distance(list[i]); d <= bestDistance) {
            best = static_cast<int>(i);
            bestDistance = d;
        }
    return best;
}
} // namespace

int wallAt(const BattleMap& map, double gx, double gy, double tolerance) {
    return nearest(map.walls, tolerance,
                   [&](const MapWall& w) { return distanceToSegment(gx, gy, w.x1, w.y1, w.x2, w.y2); });
}
int doorAt(const BattleMap& map, double gx, double gy, double tolerance) {
    return nearest(map.doors, tolerance,
                   [&](const MapDoor& d) { return distanceToSegment(gx, gy, d.x1, d.y1, d.x2, d.y2); });
}
int lightAt(const BattleMap& map, double gx, double gy, double tolerance) {
    return nearest(map.lights, tolerance, [&](const MapLight& l) { return std::hypot(gx - l.x, gy - l.y); });
}

bool cutWallsUnder(BattleMap& map, double x1, double y1, double x2, double y2) {
    bool cut = false;
    std::vector<MapWall> out;
    for (const auto& w : map.walls) {
        const double dx = w.x2 - w.x1, dy = w.y2 - w.y1, len2 = dx * dx + dy * dy, len = std::sqrt(len2);
        // On the wall's line: both door ends within a hair of it.
        const auto off = [&](double px, double py) { return std::abs((px - w.x1) * dy - (py - w.y1) * dx) / len; };
        if (len2 <= 0 || off(x1, y1) > 0.02 || off(x2, y2) > 0.02) {
            out.push_back(w);
            continue;
        }
        const auto along = [&](double px, double py) { return ((px - w.x1) * dx + (py - w.y1) * dy) / len2; };
        const double a = along(x1, y1), b = along(x2, y2);
        const double lo = std::max(0.0, std::min(a, b)), hi = std::min(1.0, std::max(a, b));
        if ((hi - lo) * len < 0.02) {
            out.push_back(w);
            continue;
        }
        cut = true;
        if (lo * len > 0.02) out.push_back({w.x1, w.y1, w.x1 + dx * lo, w.y1 + dy * lo});
        if ((1 - hi) * len > 0.02) out.push_back({w.x1 + dx * hi, w.y1 + dy * hi, w.x2, w.y2});
    }
    map.walls = std::move(out);
    return cut;
}

std::pair<double, double> snapToGrid(double gx, double gy, bool half) {
    const double step = half ? 0.5 : 1.0;
    return {std::round(gx / step) * step, std::round(gy / step) * step};
}

MapToken* BattleMap::token(const std::string& tokenName) {
    for (auto& t : tokens)
        if (t.name == tokenName) return &t;
    return nullptr;
}

bool BattleMap::brush(int col, int row, int radius, bool reveal) {
    bool changed = false;
    radius = std::clamp(radius, 0, 20);
    for (int dc = -radius; dc <= radius; ++dc)
        for (int dr = -radius; dr <= radius; ++dr) {
            if (dc * dc + dr * dr > radius * radius + radius) continue; // a round brush
            const std::pair<int, int> cellPos{col + dc, row + dr};
            changed |= reveal ? revealed.insert(cellPos).second : revealed.erase(cellPos) > 0;
        }
    return changed;
}

std::string battleMapToJson(const BattleMap& map) {
    json revealedCells = json::array();
    for (const auto& [c, r] : map.revealed) revealedCells.push_back({c, r});
    json tokens = json::array();
    for (const auto& t : map.tokens) {
        json token{{"name", t.name}, {"col", t.col}, {"row", t.row}};
        if (!t.light.empty()) token["light"] = {t.light, t.lightBright, t.lightDim};
        if (t.free)
            token["free"] = {{"color", t.free->color},
                             {"picture", t.free->picture},
                             {"size", t.free->size},
                             {"hidden", t.free->hidden}};
        tokens.push_back(token);
    }
    json exploredCells = json::array();
    for (const auto& [col, row] : map.explored) exploredCells.push_back({col, row});
    json walls = json::array(), doors = json::array(), lights = json::array();
    for (const auto& w : map.walls) walls.push_back({w.x1, w.y1, w.x2, w.y2});
    for (const auto& d : map.doors)
        doors.push_back(
            {{"line", {d.x1, d.y1, d.x2, d.y2}}, {"open", d.open}, {"locked", d.locked}, {"secret", d.secret}});
    for (const auto& l : map.lights)
        lights.push_back(
            {{"x", l.x}, {"y", l.y}, {"kind", l.kind}, {"bright", l.bright}, {"dim", l.dim}, {"on", l.on}});
    json out = json{{"version", 1},
                    {"sight", map.sight},
                    {"ambient", map.ambient},
                    {"walls", walls},
                    {"doors", doors},
                    {"lights", lights},
                    {"name", map.name},
                    {"image", map.image},
                    {"cell", map.cell},
                    {"offsetX", map.offsetX},
                    {"offsetY", map.offsetY},
                    {"alternateDiagonals", map.alternateDiagonals},
                    {"tokens", tokens},
                    {"fog", map.fog},
                    {"revealed", revealedCells},
                    {"explored", exploredCells}};
    if (!map.generated.empty())
        if (json g = json::parse(map.generated, nullptr, false); g.is_object()) out["generated"] = std::move(g);
    return out.dump(2);
}

std::optional<BattleMap> battleMapFromJson(const std::string& text) {
    const json j = json::parse(text, nullptr, false);
    if (!j.is_object() || !j.contains("image") || !j["image"].is_string()) return std::nullopt;
    BattleMap m;
    m.name = j.value("name", std::string());
    m.image = j["image"].get<std::string>();
    m.cell = std::clamp(j.value("cell", 50.0), 4.0, 2000.0);
    m.offsetX = j.value("offsetX", 0.0);
    m.offsetY = j.value("offsetY", 0.0);
    m.alternateDiagonals = j.value("alternateDiagonals", false);
    if (j.contains("tokens") && j["tokens"].is_array())
        for (const auto& t : j["tokens"])
            if (t.is_object() && t.contains("name") && t["name"].is_string()) {
                MapToken token{t["name"].get<std::string>(), t.value("col", 0), t.value("row", 0), "", 0, 0, {}};
                const json light = t.value("light", json());
                if (light.is_array() && light.size() == 3 && light[0].is_string() && light[1].is_number_integer() &&
                    light[2].is_number_integer()) {
                    token.light = light[0].get<std::string>();
                    token.lightBright = std::clamp(light[1].get<int>(), 0, 1000);
                    token.lightDim = std::clamp(light[2].get<int>(), 0, 1000);
                }
                if (const json f = t.value("free", json()); f.is_object()) {
                    MapToken::Free free;
                    free.color = f.value("color", free.color);
                    if (free.color.size() != 7 || free.color[0] != '#') free.color = MapToken::Free{}.color;
                    free.picture = f.value("picture", std::string());
                    free.size = std::clamp(f.value("size", 1), 1, 4);
                    free.hidden = f.value("hidden", false);
                    token.free = free;
                }
                m.tokens.push_back(token);
            }
    m.fog = j.value("fog", false);
    m.sight = j.value("sight", false);
    if (j.contains("generated") && j["generated"].is_object()) m.generated = j["generated"].dump();
    m.ambient = std::clamp(j.value("ambient", 0), 0, 2);
    if (j.contains("revealed") && j["revealed"].is_array())
        for (const auto& c : j["revealed"])
            if (c.is_array() && c.size() == 2 && c[0].is_number_integer() && c[1].is_number_integer())
                m.revealed.insert({c[0].get<int>(), c[1].get<int>()});
    if (j.contains("explored") && j["explored"].is_array())
        for (const auto& c : j["explored"])
            if (c.is_array() && c.size() == 2 && c[0].is_number_integer() && c[1].is_number_integer())
                m.explored.insert({c[0].get<int>(), c[1].get<int>()});
    // Walls, doors and lights (#501): four numbers for a line.
    const auto line = [](const json& v, double& x1, double& y1, double& x2, double& y2) {
        if (!v.is_array() || v.size() != 4) return false;
        for (const auto& n : v)
            if (!n.is_number()) return false;
        x1 = v[0].get<double>(), y1 = v[1].get<double>(), x2 = v[2].get<double>(), y2 = v[3].get<double>();
        return true;
    };
    for (const auto& w : j.value("walls", json::array()))
        if (MapWall wall; line(w, wall.x1, wall.y1, wall.x2, wall.y2)) m.walls.push_back(wall);
    for (const auto& d : j.value("doors", json::array()))
        if (MapDoor door; d.is_object() && line(d.value("line", json()), door.x1, door.y1, door.x2, door.y2)) {
            door.open = d.value("open", false);
            door.locked = d.value("locked", false);
            door.secret = d.value("secret", false);
            m.doors.push_back(door);
        }
    for (const auto& l : j.value("lights", json::array()))
        if (l.is_object() && l.contains("x") && l["x"].is_number() && l.contains("y") && l["y"].is_number()) {
            MapLight light;
            light.x = l["x"].get<double>();
            light.y = l["y"].get<double>();
            light.kind = l.value("kind", std::string());
            light.bright = std::clamp(l.value("bright", 20), 0, 1000);
            light.dim = std::clamp(l.value("dim", 20), 0, 1000);
            light.on = l.value("on", true);
            m.lights.push_back(light);
        }
    return m;
}

int gridDistanceFeet(int col1, int row1, int col2, int row2, bool alternateDiagonals) {
    const int dx = std::abs(col2 - col1), dy = std::abs(row2 - row1);
    const int diagonals = std::min(dx, dy), straight = std::max(dx, dy) - diagonals;
    if (!alternateDiagonals) return (diagonals + straight) * 5;
    return straight * 5 + (diagonals / 2) * 15 + (diagonals % 2) * 5; // 5, 10, 5, 10...
}

double cellFromDrag(double dx, double dy, int cells) {
    return std::max(4.0, std::max(std::abs(dx), std::abs(dy)) / std::max(1, cells));
}

namespace {
// Base64 (whitespace skipped, an optional "data:...;base64," prefix); nullopt on anything else.
std::optional<std::string> decodeBase64(const std::string& text) {
    std::size_t start = 0;
    if (text.compare(0, 5, "data:") == 0) {
        const auto comma = text.find(',');
        if (comma == std::string::npos) return std::nullopt;
        start = comma + 1;
    }
    std::string out;
    out.reserve((text.size() - start) / 4 * 3);
    unsigned value = 0;
    int bits = 0;
    for (std::size_t i = start; i < text.size(); ++i) {
        const char ch = text[i];
        int v;
        if (ch >= 'A' && ch <= 'Z')
            v = ch - 'A';
        else if (ch >= 'a' && ch <= 'z')
            v = ch - 'a' + 26;
        else if (ch >= '0' && ch <= '9')
            v = ch - '0' + 52;
        else if (ch == '+' || ch == '-')
            v = 62;
        else if (ch == '/' || ch == '_')
            v = 63;
        else if (ch == '=')
            break;
        else if (ch == ' ' || ch == '\n' || ch == '\r' || ch == '\t')
            continue;
        else
            return std::nullopt;
        value = (value << 6) | static_cast<unsigned>(v);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out += static_cast<char>((value >> bits) & 0xFF);
        }
    }
    return out;
}

std::string imageExtension(const std::string& bytes) {
    if (bytes.compare(0, 4, "\x89PNG") == 0) return "png";
    if (bytes.size() >= 12 && bytes.compare(0, 4, "RIFF") == 0 && bytes.compare(8, 4, "WEBP") == 0) return "webp";
    if (bytes.compare(0, 3, "\xFF\xD8\xFF") == 0) return "jpg";
    return "";
}

double number(const json& j, const char* key, double fallback) {
    return j.is_object() && j.contains(key) && j[key].is_number() ? j[key].get<double>() : fallback;
}
} // namespace

bool isUniversalVttFile(const std::string& path) {
    std::string ext = std::filesystem::u8path(path).extension().u8string();
    for (auto& ch : ext) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return ext == ".dd2vtt" || ext == ".uvtt" || ext == ".df2vtt";
}

std::optional<UniversalVttMap> parseUniversalVtt(const std::string& text, std::string* error) {
    const auto fail = [error](const std::string& why) -> std::optional<UniversalVttMap> {
        if (error) *error = why;
        return std::nullopt;
    };
    const json j = json::parse(text, nullptr, false);
    if (!j.is_object() || !j.contains("resolution") || !j["resolution"].is_object())
        return fail("it isn't a Universal VTT map (no grid resolution)");
    if (!j.contains("image") || !j["image"].is_string() || j["image"].get_ref<const std::string&>().empty())
        return fail("the file has no map picture");
    const json& res = j["resolution"];
    UniversalVttMap map;
    map.cell = number(res, "pixels_per_grid", 0);
    if (!(map.cell >= 4)) return fail("the grid size (pixels_per_grid) is missing");
    const json origin = res.value("map_origin", json::object()), size = res.value("map_size", json::object());
    map.cols = static_cast<int>(std::lround(number(size, "x", 0)));
    map.rows = static_cast<int>(std::lround(number(size, "y", 0)));
    // The origin is the picture's top-left corner in grid units: grid lines fall where x / cell + origin is whole.
    const auto offset = [&map](double o) {
        double v = std::fmod(-o * map.cell, map.cell);
        if (v < 0) v += map.cell;
        return v >= map.cell - 1e-6 || v < 1e-9 ? 0.0 : v; // no -0 either
    };
    map.offsetX = offset(number(origin, "x", 0));
    map.offsetY = offset(number(origin, "y", 0));
    auto bytes = decodeBase64(j["image"].get<std::string>());
    if (!bytes || bytes->empty()) return fail("the map picture can't be read");
    map.extension = imageExtension(*bytes);
    if (map.extension.empty()) return fail("the map picture isn't a PNG, WebP or JPEG");
    map.image = std::move(*bytes);
    // Walls, doors and lights (#502). The file's points are in grid units from its origin; the battle map's squares
    // start at the first grid line inside the picture: g = point - origin - offset / cell.
    const double ox = number(origin, "x", 0), oy = number(origin, "y", 0);
    const double sx = -ox - map.offsetX / map.cell, sy = -oy - map.offsetY / map.cell;
    const auto point = [&](const json& p, double& x, double& y) {
        if (!p.is_object() || !p.contains("x") || !p.contains("y") || !p["x"].is_number() || !p["y"].is_number())
            return false;
        x = p["x"].get<double>() + sx;
        y = p["y"].get<double>() + sy;
        return true;
    };
    for (const char* key : {"line_of_sight", "objects_line_of_sight"})
        for (const auto& line : j.value(key, json::array())) {
            if (!line.is_array()) continue;
            double px = 0, py = 0;
            bool have = false;
            for (const auto& p : line) {
                double x = 0, y = 0;
                if (!point(p, x, y)) continue;
                if (have && (x != px || y != py)) map.walls.push_back({px, py, x, y});
                px = x, py = y, have = true;
            }
        }
    for (const auto& portal : j.value("portals", json::array())) {
        const json bounds = portal.is_object() ? portal.value("bounds", json::array()) : json::array();
        MapDoor door;
        if (bounds.is_array() && bounds.size() == 2 && point(bounds[0], door.x1, door.y1) &&
            point(bounds[1], door.x2, door.y2)) {
            door.open = !portal.value("closed", true);
            map.doors.push_back(door);
        }
    }
    for (const auto& l : j.value("lights", json::array())) {
        MapLight light;
        if (!l.is_object() || !point(l.value("position", json()), light.x, light.y)) continue;
        // Its range in squares: half bright, half dim (5 ft squares).
        const int feet = static_cast<int>(std::lround(number(l, "range", 4) * 5));
        light.kind = "Light";
        light.bright = std::max(0, feet / 2);
        light.dim = std::max(0, feet - light.bright);
        map.lights.push_back(light);
    }
    return map;
}

std::string universalVttJson(const BattleMap& map, int width, int height, const std::string& imageBytes) {
    const double c = std::max(1.0, map.cell);
    // With the origin at -offset / cell, the file's grid units are the battle map's squares.
    const auto pt = [](double x, double y) { return json{{"x", x}, {"y", y}}; };
    json walls = json::array(), portals = json::array(), lights = json::array();
    for (const auto& w : map.walls) walls.push_back(json::array({pt(w.x1, w.y1), pt(w.x2, w.y2)}));
    for (const auto& d : map.doors)
        portals.push_back({{"position", pt((d.x1 + d.x2) / 2, (d.y1 + d.y2) / 2)},
                           {"bounds", json::array({pt(d.x1, d.y1), pt(d.x2, d.y2)})},
                           {"rotation", std::atan2(d.y2 - d.y1, d.x2 - d.x1)},
                           {"closed", !d.open},
                           {"freestanding", false}});
    for (const auto& l : map.lights)
        if (l.on)
            lights.push_back({{"position", pt(l.x, l.y)},
                              {"range", (l.bright + l.dim) / 5.0},
                              {"intensity", 1.0},
                              {"color", "ffffeccd"},
                              {"shadows", true}});
    return json{{"format", 0.3},
                {"resolution",
                 {{"map_origin", pt(-map.offsetX / c, -map.offsetY / c)},
                  {"map_size", pt(width / c, height / c)},
                  {"pixels_per_grid", c}}},
                {"line_of_sight", walls},
                {"objects_line_of_sight", json::array()},
                {"portals", portals},
                {"environment", {{"baked_lighting", false}, {"ambient_light", "ffffffff"}}},
                {"lights", lights},
                {"image", base64Encode(imageBytes)}}
        .dump();
}

std::optional<BattleMap> importUniversalVtt(const std::string& file, const std::string& imagesDir,
                                            const std::string& name, std::string* error) {
    const auto text = readFile(file);
    if (!text) {
        if (error) *error = "the file can't be read";
        return std::nullopt;
    }
    auto vtt = parseUniversalVtt(*text, error);
    if (!vtt) return std::nullopt;
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::u8path(imagesDir), ec);
    const std::string image =
        (std::filesystem::u8path(imagesDir) / std::filesystem::u8path(name + "." + vtt->extension)).u8string();
    if (!writeFileAtomic(image, vtt->image, error)) return std::nullopt;
    BattleMap map;
    map.name = name;
    map.image = image;
    map.cell = vtt->cell;
    map.offsetX = vtt->offsetX;
    map.offsetY = vtt->offsetY;
    map.walls = std::move(vtt->walls);
    map.doors = std::move(vtt->doors);
    map.lights = std::move(vtt->lights);
    return map;
}

} // namespace dnd
