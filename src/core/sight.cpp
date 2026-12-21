#include "core/sight.h"

#include <algorithm>
#include <cmath>
#include <regex>

namespace dnd {

std::vector<SightSegment> sightBlockers(const BattleMap& map) {
    std::vector<SightSegment> out;
    out.reserve(map.walls.size() + map.doors.size());
    for (const auto& w : map.walls) out.push_back({w.x1, w.y1, w.x2, w.y2});
    for (const auto& d : map.doors)
        if (!d.open || d.secret) out.push_back({d.x1, d.y1, d.x2, d.y2});
    return out;
}

namespace {
// Whether segments p1-p2 and q1-q2 cross (touching at an end counts only when it's a proper crossing).
bool crosses(double p1x, double p1y, double p2x, double p2y, const SightSegment& q) {
    const double rx = p2x - p1x, ry = p2y - p1y, sx = q.x2 - q.x1, sy = q.y2 - q.y1;
    const double denom = rx * sy - ry * sx;
    if (std::abs(denom) < 1e-12) return false; // parallel: a wall along the line of sight doesn't hide what's beside
    const double qpx = q.x1 - p1x, qpy = q.y1 - p1y;
    const double t = (qpx * sy - qpy * sx) / denom, u = (qpx * ry - qpy * rx) / denom;
    const double e = 1e-9;
    return t > e && t < 1 - e && u >= -e && u <= 1 + e;
}
} // namespace

bool lineBlocked(const std::vector<SightSegment>& blockers, double x1, double y1, double x2, double y2) {
    const double minX = std::min(x1, x2), maxX = std::max(x1, x2), minY = std::min(y1, y2), maxY = std::max(y1, y2);
    for (const auto& b : blockers) {
        if (std::max(b.x1, b.x2) < minX || std::min(b.x1, b.x2) > maxX || std::max(b.y1, b.y2) < minY ||
            std::min(b.y1, b.y2) > maxY)
            continue;
        if (crosses(x1, y1, x2, y2, b)) return true;
    }
    return false;
}

namespace {
// Whether a square can be seen from a point: its middle, or one of four points just inside its corners, in a clear
// line (so the squares along a wall show, as on a VTT).
bool squareInSight(const std::vector<SightSegment>& blockers, double x, double y, int col, int row) {
    const double cx = col + 0.5, cy = row + 0.5;
    if (!lineBlocked(blockers, x, y, cx, cy)) return true;
    static const double kIn = 0.12;
    for (const auto& [dx, dy] :
         {std::pair<double, double>{kIn, kIn}, {1 - kIn, kIn}, {kIn, 1 - kIn}, {1 - kIn, 1 - kIn}})
        if (!lineBlocked(blockers, x, y, col + dx, row + dy)) return true;
    return false;
}
} // namespace

SightGrid computeSight(const BattleMap& map, int c0, int r0, int c1, int r1, const std::vector<SightViewer>& viewers,
                       const std::vector<SightLight>& carried) {
    SightGrid g;
    g.c0 = c0;
    g.r0 = r0;
    g.cols = std::max(0, c1 - c0 + 1);
    g.rows = std::max(0, r1 - r0 + 1);
    const std::size_t n = static_cast<std::size_t>(g.cols) * static_cast<std::size_t>(g.rows);
    const std::uint8_t ambient = map.ambient == 0 ? kBright : map.ambient == 1 ? kDim : kDark;
    g.light.assign(n, ambient);
    g.seen.assign(n, kUnseen);
    const auto blockers = sightBlockers(map);
    const auto index = [&](int col, int row) {
        return static_cast<std::size_t>(row - r0) * static_cast<std::size_t>(g.cols) +
               static_cast<std::size_t>(col - c0);
    };
    // Light: each source up to its dim radius, in its own line of sight.
    std::vector<SightLight> lights = carried;
    for (const auto& l : map.lights)
        if (l.on) lights.push_back({l.x, l.y, l.bright, l.dim});
    if (ambient != kBright)
        for (const auto& l : lights) {
            const double bright = l.bright / 5.0, reach = (l.bright + l.dim) / 5.0;
            const int lc0 = std::max(c0, static_cast<int>(std::floor(l.x - reach))),
                      lc1 = std::min(c1, static_cast<int>(std::floor(l.x + reach)));
            const int lr0 = std::max(r0, static_cast<int>(std::floor(l.y - reach))),
                      lr1 = std::min(r1, static_cast<int>(std::floor(l.y + reach)));
            for (int row = lr0; row <= lr1; ++row)
                for (int col = lc0; col <= lc1; ++col) {
                    const double d = std::hypot(col + 0.5 - l.x, row + 0.5 - l.y);
                    if (d > reach + 1e-9) continue;
                    const std::uint8_t level = d <= bright + 1e-9 ? kBright : kDim;
                    auto& cellLight = g.light[index(col, row)];
                    if (level <= cellLight) continue;
                    if (squareInSight(blockers, l.x, l.y, col, row)) cellLight = level;
                }
        }
    // Sight.
    for (const auto& v : viewers) {
        const double dark = v.darkvision / 5.0;
        for (int row = r0; row <= r1; ++row)
            for (int col = c0; col <= c1; ++col) {
                auto& seen = g.seen[index(col, row)];
                if (seen == kSeenBright) continue;
                const std::uint8_t light = g.light[index(col, row)];
                const double d = std::hypot(col + 0.5 - v.x, row + 0.5 - v.y);
                const bool inDark = d <= dark + 1e-9; // within darkvision: dark looks dim, dim looks bright
                std::uint8_t level = light == kBright ? kSeenBright
                                     : light == kDim  ? (inDark ? kSeenBright : kSeenDim)
                                                      : (inDark ? kSeenDarkvision : kUnseen);
                const bool own = static_cast<int>(std::floor(v.x)) == col && static_cast<int>(std::floor(v.y)) == row;
                if (own) level = std::max<std::uint8_t>(level, kSeenDarkvision);
                if (level <= seen) continue;
                if (own || squareInSight(blockers, v.x, v.y, col, row)) seen = level;
            }
    }
    return g;
}

bool addExplored(BattleMap& map, const SightGrid& g) {
    bool changed = false;
    for (int row = g.r0; row < g.r0 + g.rows; ++row)
        for (int col = g.c0; col < g.c0 + g.cols; ++col)
            if (g.seenAt(col, row) != kUnseen) changed |= map.explored.insert({col, row}).second;
    return changed;
}

std::string seenDigits(const SightGrid& g) {
    std::string out;
    out.reserve(g.seen.size());
    for (const std::uint8_t v : g.seen) out += static_cast<char>('0' + v);
    return out;
}

int darkvisionFeet(const std::string& senses) {
    static const std::regex re(R"((darkvision|truesight|blindsight)\s*(\d+))", std::regex::icase);
    int best = 0;
    for (auto it = std::sregex_iterator(senses.begin(), senses.end(), re); it != std::sregex_iterator(); ++it)
        best = std::max(best, std::stoi((*it)[2].str()));
    return best;
}

} // namespace dnd
