#include "core/battle_map.h"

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
    for (const auto& t : map.tokens) tokens.push_back({{"name", t.name}, {"col", t.col}, {"row", t.row}});
    return json{{"version", 1},
                {"name", map.name},
                {"image", map.image},
                {"cell", map.cell},
                {"offsetX", map.offsetX},
                {"offsetY", map.offsetY},
                {"alternateDiagonals", map.alternateDiagonals},
                {"tokens", tokens},
                {"fog", map.fog},
                {"revealed", revealedCells}}
        .dump(2);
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
            if (t.is_object() && t.contains("name") && t["name"].is_string())
                m.tokens.push_back({t["name"].get<std::string>(), t.value("col", 0), t.value("row", 0)});
    m.fog = j.value("fog", false);
    if (j.contains("revealed") && j["revealed"].is_array())
        for (const auto& c : j["revealed"])
            if (c.is_array() && c.size() == 2 && c[0].is_number_integer() && c[1].is_number_integer())
                m.revealed.insert({c[0].get<int>(), c[1].get<int>()});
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
    return map;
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
    return map;
}

} // namespace dnd
