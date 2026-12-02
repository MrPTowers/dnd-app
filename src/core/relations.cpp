#include "core/relations.h"

#include "core/text.h"
#include "core/vault.h"

#include <algorithm>
#include <cmath>
#include <sstream>

namespace dnd {

std::vector<Relation> parseRelations(const std::string& markdown) {
    std::vector<Relation> out;
    std::istringstream in(markdown);
    int sectionLevel = 0; // > 0 while inside the Relationships section
    bool fence = false;
    for (std::string line; std::getline(in, line);) {
        const std::string t = trim(line);
        if (t.rfind("```", 0) == 0) fence = !fence;
        if (fence) continue;
        if (!t.empty() && t[0] == '#') {
            const int level = static_cast<int>(t.find_first_not_of('#'));
            const std::string title = toLower(trim(t.substr(static_cast<std::size_t>(std::max(level, 0)))));
            if (sectionLevel > 0 && level <= sectionLevel) sectionLevel = 0;
            if (title.rfind("relationship", 0) == 0 || title == "relations") sectionLevel = level;
            continue;
        }
        if (sectionLevel == 0) continue;
        std::string item = t;
        if (item.rfind("- ", 0) == 0 || item.rfind("* ", 0) == 0) item = trim(item.substr(2));
        const auto colon = item.find(':');
        const auto link = item.find("[[");
        if (colon == std::string::npos || link == std::string::npos || colon > link) continue;
        std::string type = trim(item.substr(0, colon));
        type.erase(std::remove(type.begin(), type.end(), '*'), type.end());
        if (type.empty()) continue;
        for (const auto& l : parseWikiLinks(item.substr(colon + 1)))
            if (!l.embed && !l.target.empty()) out.push_back({type, l.target});
    }
    return out;
}

std::vector<std::pair<float, float>> layoutGraph(int nodes, const std::vector<GraphEdge>& edges, int iterations) {
    std::vector<std::pair<float, float>> pos(static_cast<std::size_t>(std::max(nodes, 0)));
    if (nodes <= 0) return pos;
    // Start on a spiral so the result doesn't depend on a random seed.
    for (int i = 0; i < nodes; ++i) {
        const double r = 0.45 * std::sqrt((i + 0.5) / nodes), angle = i * 2.399963; // golden angle
        pos[static_cast<std::size_t>(i)] = {static_cast<float>(0.5 + r * std::cos(angle)),
                                            static_cast<float>(0.5 + r * std::sin(angle))};
    }
    if (nodes == 1) return {{0.5f, 0.5f}};
    const double k = std::sqrt(1.0 / nodes); // ideal distance
    std::vector<double> dx(pos.size()), dy(pos.size());
    double temperature = 0.1;
    for (int it = 0; it < iterations; ++it) {
        std::fill(dx.begin(), dx.end(), 0.0);
        std::fill(dy.begin(), dy.end(), 0.0);
        for (std::size_t i = 0; i < pos.size(); ++i)
            for (std::size_t j = i + 1; j < pos.size(); ++j) {
                double ex = pos[i].first - pos[j].first, ey = pos[i].second - pos[j].second;
                double d2 = ex * ex + ey * ey;
                if (d2 < 1e-9) {
                    ex = 1e-3 * std::cos(static_cast<double>(i + j));
                    ey = 1e-3 * std::sin(static_cast<double>(i + j));
                    d2 = ex * ex + ey * ey;
                }
                const double f = k * k / d2; // repulsion k^2/d, along the unit vector (e/d)
                dx[i] += ex * f, dy[i] += ey * f, dx[j] -= ex * f, dy[j] -= ey * f;
            }
        for (const auto& e : edges) {
            if (e.a == e.b || e.a < 0 || e.b < 0 || e.a >= nodes || e.b >= nodes) continue;
            const auto a = static_cast<std::size_t>(e.a), b = static_cast<std::size_t>(e.b);
            const double ex = pos[a].first - pos[b].first, ey = pos[a].second - pos[b].second;
            const double d = std::sqrt(ex * ex + ey * ey) + 1e-9;
            const double f = d / k; // attraction d^2/k, along e/d
            dx[a] -= ex * f, dy[a] -= ey * f, dx[b] += ex * f, dy[b] += ey * f;
        }
        for (std::size_t i = 0; i < pos.size(); ++i) {
            // Gentle pull to the centre keeps separate clusters on screen.
            dx[i] += (0.5 - pos[i].first) * 0.05 * nodes;
            dy[i] += (0.5 - pos[i].second) * 0.05 * nodes;
            const double len = std::sqrt(dx[i] * dx[i] + dy[i] * dy[i]) + 1e-9;
            const double step = std::min(len, temperature);
            pos[i].first += static_cast<float>(dx[i] / len * step);
            pos[i].second += static_cast<float>(dy[i] / len * step);
        }
        temperature = std::max(0.002, temperature * 0.985);
    }
    // Normalise into [0, 1] keeping the aspect ratio.
    float minX = pos[0].first, maxX = minX, minY = pos[0].second, maxY = minY;
    for (const auto& [x, y] : pos) {
        minX = std::min(minX, x), maxX = std::max(maxX, x), minY = std::min(minY, y), maxY = std::max(maxY, y);
    }
    const float span = std::max({maxX - minX, maxY - minY, 1e-6f});
    for (auto& [x, y] : pos) {
        x = (x - minX) / span + (1.0f - (maxX - minX) / span) * 0.5f;
        y = (y - minY) / span + (1.0f - (maxY - minY) / span) * 0.5f;
    }
    return pos;
}

} // namespace dnd
