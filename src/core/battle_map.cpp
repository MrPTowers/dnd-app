#include "core/battle_map.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>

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

} // namespace dnd
