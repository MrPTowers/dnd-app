#include "core/map_paths.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <tuple>

namespace dnd {

const PathKindInfo& pathKind(PathKind kind) {
    static constexpr std::array<PathKindInfo, kPathKinds> kKinds = {{
        {"river", "River", 3, 16, 0},
        {"main-road", "Main road", 9, 9, 0},
        {"dirt-road", "Dirt road", 6, 6, 0},
        {"trail", "Trail", 3.6, 3.6, 0},
        {"dashed-border", "Dashed border", 4.5, 4.5, 0xa03c32},
        {"dotted-border", "Dotted border", 5.5, 5.5, 0xa03c32},
        {"sea-route", "Sea route", 3, 3, 0xf3e7c4},
        {"wall", "City wall", 8, 8, 0},
    }};
    return kKinds[static_cast<std::size_t>(kind)];
}

bool MapPath::operator==(const MapPath& o) const {
    return std::tie(kind, points, width, widthEnd, color, plain) ==
           std::tie(o.kind, o.points, o.width, o.widthEnd, o.color, o.plain);
}

bool MapRegion::operator==(const MapRegion& o) const {
    return std::tie(points, color, strength, reach, onLand, name, note) ==
           std::tie(o.points, o.color, o.strength, o.reach, o.onLand, o.name, o.note);
}

MapPath newPath(PathKind kind) {
    const PathKindInfo& info = pathKind(kind);
    MapPath p;
    p.kind = kind;
    p.width = info.width;
    p.widthEnd = info.widthEnd;
    p.color = info.color;
    return p;
}

std::vector<PathSpot> pathCurve(const MapPoints& given, bool closed) {
    constexpr double kStep = 3;
    MapPoints p;
    for (const auto& at : given)
        if (p.empty() || std::hypot(at.first - p.back().first, at.second - p.back().second) > 0.01) p.push_back(at);
    if (closed && p.size() > 1 && std::hypot(p[0].first - p.back().first, p[0].second - p.back().second) <= 0.01)
        p.pop_back();
    std::vector<PathSpot> out;
    if (p.size() < 2) return out;
    closed = closed && p.size() > 2;
    const auto n = static_cast<std::ptrdiff_t>(p.size());
    // Past the ends of an open one lies a mirrored point.
    const auto at = [&](std::ptrdiff_t i) -> std::pair<double, double> {
        if (closed) return p[static_cast<std::size_t>((i % n + n) % n)];
        if (i < 0) return {2 * p[0].first - p[1].first, 2 * p[0].second - p[1].second};
        const auto& last = p[static_cast<std::size_t>(n - 1)];
        const auto& before = p[static_cast<std::size_t>(n - 2)];
        if (i >= n) return {2 * last.first - before.first, 2 * last.second - before.second};
        return p[static_cast<std::size_t>(i)];
    };
    const auto add = [&](double x, double y) {
        PathSpot s{static_cast<float>(x), static_cast<float>(y), 0};
        if (!out.empty()) s.along = out.back().along + std::hypot(s.x - out.back().x, s.y - out.back().y);
        out.push_back(s);
    };
    for (std::ptrdiff_t i = 0; i < (closed ? n : n - 1); ++i) {
        const auto a = at(i - 1), b = at(i), c = at(i + 1), d = at(i + 2);
        // A Catmull-Rom curve whose steps go with the square root of the distances.
        const auto gap = [](const std::pair<double, double>& u, const std::pair<double, double>& v) {
            return std::max(0.1, std::sqrt(std::hypot(v.first - u.first, v.second - u.second)));
        };
        const double t1 = gap(a, b), t2 = t1 + gap(b, c), t3 = t2 + gap(c, d);
        const auto one = [&](double pa, double pb, double pc, double pd, double t) {
            const double a1 = (pa * (t1 - t) + pb * t) / t1, a2 = (pb * (t2 - t) + pc * (t - t1)) / (t2 - t1),
                         a3 = (pc * (t3 - t) + pd * (t - t2)) / (t3 - t2);
            const double b1 = (a1 * (t2 - t) + a2 * t) / t2, b2 = (a2 * (t3 - t) + a3 * (t - t1)) / (t3 - t1);
            return (b1 * (t2 - t) + b2 * (t - t1)) / (t2 - t1);
        };
        const int steps =
            std::max(1, static_cast<int>(std::ceil(std::hypot(c.first - b.first, c.second - b.second) / kStep)));
        for (int k = 0; k < steps; ++k) {
            const double t = t1 + (t2 - t1) * k / steps;
            add(one(a.first, b.first, c.first, d.first, t), one(a.second, b.second, c.second, d.second, t));
        }
    }
    const auto end = at(closed ? 0 : n - 1);
    add(end.first, end.second);
    return out;
}

float pathHalf(const MapPath& p, float along, float whole) {
    const float t = whole > 0 ? std::clamp(along / whole, 0.0f, 1.0f) : 0;
    const auto from = static_cast<float>(p.width), to = static_cast<float>(p.widthEnd);
    return (p.kind == PathKind::River ? from + (to - from) * t : from) / 2;
}

std::vector<Crossing> crossings(const std::vector<MapPath>& paths) {
    struct Line {
        const MapPath* path;
        std::vector<PathSpot> at;
        float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    };
    std::vector<Line> rivers, roads;
    for (const auto& p : paths) {
        const bool river = p.kind == PathKind::River;
        if (!river && p.kind != PathKind::MainRoad && p.kind != PathKind::DirtRoad && p.kind != PathKind::Trail)
            continue;
        Line l{&p, pathCurve(p.points)};
        for (const auto& s : l.at) {
            l.x0 = std::min(l.x0, s.x), l.x1 = std::max(l.x1, s.x);
            l.y0 = std::min(l.y0, s.y), l.y1 = std::max(l.y1, s.y);
        }
        (river ? rivers : roads).push_back(std::move(l));
    }
    std::vector<Crossing> out;
    for (const Line& road : roads)
        for (const Line& river : rivers) {
            if (road.x0 > river.x1 || river.x0 > road.x1 || road.y0 > river.y1 || river.y0 > road.y1) continue;
            for (std::size_t i = 0; i + 1 < road.at.size(); ++i)
                for (std::size_t j = 0; j + 1 < river.at.size(); ++j) {
                    const PathSpot &a = road.at[i], &b = road.at[i + 1], &c = river.at[j], &d = river.at[j + 1];
                    const float ux = b.x - a.x, uy = b.y - a.y, vx = d.x - c.x, vy = d.y - c.y;
                    const float cross = ux * vy - uy * vx;
                    if (std::abs(cross) < 1e-6f) continue;
                    const float t = ((c.x - a.x) * vy - (c.y - a.y) * vx) / cross,
                                u = ((c.x - a.x) * uy - (c.y - a.y) * ux) / cross;
                    if (t < 0 || t >= 1 || u < 0 || u >= 1) continue;
                    const float ul = std::hypot(ux, uy), vl = std::hypot(vx, vy);
                    Crossing k;
                    k.x = a.x + ux * t;
                    k.y = a.y + uy * t;
                    k.dx = ux / ul;
                    k.dy = uy / ul;
                    k.half = pathHalf(*road.path, 0, 1);
                    k.road = road.path->kind;
                    const float wide = pathHalf(*river.path, c.along + vl * u, river.at.back().along);
                    // Longer where the road crosses at a slant.
                    k.reach = wide / std::max(0.45f, std::abs(cross) / (ul * vl));
                    const auto close = [&](float x, float y) { return std::hypot(x - k.x, y - k.y) < k.reach + 8; };
                    if (std::any_of(out.begin(), out.end(), [&](const Crossing& o) { return close(o.x, o.y); }))
                        continue;
                    if (std::any_of(road.path->plain.begin(), road.path->plain.end(), [&](const auto& o) {
                            return close(static_cast<float>(o.first), static_cast<float>(o.second));
                        }))
                        continue;
                    out.push_back(k);
                }
        }
    return out;
}

} // namespace dnd
