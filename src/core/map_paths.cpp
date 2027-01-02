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
        {"paved-street", "Paved street", 40, 40, 0},
        {"dirt-street", "Dirt street", 32, 32, 0},
        {"alley", "Alley", 14, 14, 0},
        {"canal", "Canal", 44, 44, 0},
        {"cobble-square", "Cobbled square", 1, 1, 0},
        {"flagstone-square", "Flagstone square", 1, 1, 0},
    }};
    return kKinds[static_cast<std::size_t>(kind)];
}

bool isWay(PathKind k) {
    return k == PathKind::MainRoad || k == PathKind::DirtRoad || k == PathKind::Trail || k == PathKind::PavedStreet ||
           k == PathKind::DirtStreet || k == PathKind::Alley;
}

bool MapPath::operator==(const MapPath& o) const {
    return std::tie(kind, points, width, widthEnd, color, plain, gates, lights, dark) ==
           std::tie(o.kind, o.points, o.width, o.widthEnd, o.color, o.plain, o.gates, o.lights, o.dark);
}

bool MapRegion::operator==(const MapRegion& o) const {
    return std::tie(points, color, strength, reach, onLand, name, note) ==
           std::tie(o.points, o.color, o.strength, o.reach, o.onLand, o.name, o.note);
}

std::uint32_t usualPathColor(PathKind kind) {
    switch (kind) {
    case PathKind::River: return 0x33708f;
    case PathKind::MainRoad: return 0xe0cda4;
    case PathKind::DirtRoad: return 0xb08d5c;
    case PathKind::Trail: return 0xf0dfb4;
    default: return 0;
    }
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

std::vector<PathSpot> pathLine(const MapPath& p) {
    if (!isSquare(p.kind)) return pathCurve(p.points);
    std::vector<PathSpot> out;
    if (p.points.size() < 3) return out;
    for (std::size_t i = 0; i < p.points.size(); ++i) {
        const auto &a = p.points[i], &b = p.points[(i + 1) % p.points.size()];
        const double len = std::hypot(b.first - a.first, b.second - a.second);
        const int steps = std::max(1, static_cast<int>(std::ceil(len / 24)));
        const float from = out.empty() ? 0 : out.back().along;
        for (int k = out.empty() ? 0 : 1; k <= steps; ++k) {
            const double t = static_cast<double>(k) / steps;
            out.push_back({static_cast<float>(a.first + (b.first - a.first) * t),
                           static_cast<float>(a.second + (b.second - a.second) * t),
                           from + static_cast<float>(len * t)});
        }
    }
    return out;
}

float pathHalf(const MapPath& p, float along, float whole) {
    const float t = whole > 0 ? std::clamp(along / whole, 0.0f, 1.0f) : 0;
    const auto from = static_cast<float>(p.width), to = static_cast<float>(p.widthEnd);
    return (p.kind == PathKind::River ? from + (to - from) * t : from) / 2;
}

std::vector<Crossing> crossings(const std::vector<MapPath>& paths) {
    constexpr std::size_t kStretch = 24; // steps that are looked at together first
    struct Box {
        float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
        void add(const PathSpot& s) {
            x0 = std::min(x0, s.x), x1 = std::max(x1, s.x);
            y0 = std::min(y0, s.y), y1 = std::max(y1, s.y);
        }
        bool touches(const Box& o) const { return x0 <= o.x1 && o.x0 <= x1 && y0 <= o.y1 && o.y0 <= y1; }
    };
    struct Line {
        std::size_t path;
        std::vector<PathSpot> at;
        Box all;
        std::vector<Box> stretch;
    };
    std::vector<Line> under, roads;
    for (std::size_t i = 0; i < paths.size(); ++i) {
        const PathKind kind = paths[i].kind;
        const bool road = isWay(kind);
        if (!road && kind != PathKind::River && kind != PathKind::Canal && kind != PathKind::Wall) continue;
        Line l{i, pathCurve(paths[i].points), {}, {}};
        for (std::size_t k = 0; k + 1 < l.at.size(); ++k) {
            if (k % kStretch == 0) l.stretch.emplace_back();
            l.stretch.back().add(l.at[k]);
            l.stretch.back().add(l.at[k + 1]);
            l.all.add(l.at[k]);
            l.all.add(l.at[k + 1]);
        }
        (road ? roads : under).push_back(std::move(l));
    }
    std::vector<Crossing> out;
    const auto cross = [&](const Line& road, std::size_t i, const Line& other, std::size_t j) {
        const PathSpot &a = road.at[i], &b = road.at[i + 1], &c = other.at[j], &d = other.at[j + 1];
        const float ux = b.x - a.x, uy = b.y - a.y, vx = d.x - c.x, vy = d.y - c.y;
        const float turn = ux * vy - uy * vx;
        if (std::abs(turn) < 1e-6f) return;
        const float t = ((c.x - a.x) * vy - (c.y - a.y) * vx) / turn, u = ((c.x - a.x) * uy - (c.y - a.y) * ux) / turn;
        if (t < 0 || t >= 1 || u < 0 || u >= 1) return;
        const MapPath &way = paths[road.path], &over = paths[other.path];
        const float ul = std::hypot(ux, uy), vl = std::hypot(vx, vy);
        Crossing k;
        k.x = a.x + ux * t;
        k.y = a.y + uy * t;
        k.dx = ux / ul;
        k.dy = uy / ul;
        k.half = pathHalf(way, 0, 1);
        k.kind = way.kind;
        k.road = road.path;
        k.over = other.path;
        k.gate = over.kind == PathKind::Wall;
        k.along = c.along + vl * u;
        // Longer where the road crosses at a slant.
        k.reach = pathHalf(over, k.along, other.at.back().along) / std::max(0.45f, std::abs(turn) / (ul * vl));
        const auto close = [&](float x, float y) { return std::hypot(x - k.x, y - k.y) < k.reach + 8; };
        if (std::any_of(out.begin(), out.end(), [&](const Crossing& o) { return o.gate == k.gate && close(o.x, o.y); }))
            return;
        k.off = std::any_of(way.plain.begin(), way.plain.end(), [&](const auto& o) {
            return close(static_cast<float>(o.first), static_cast<float>(o.second));
        });
        out.push_back(k);
    };
    for (const Line& road : roads)
        for (const Line& other : under) {
            if (!road.all.touches(other.all)) continue;
            for (std::size_t s = 0; s < road.stretch.size(); ++s)
                for (std::size_t r = 0; r < other.stretch.size(); ++r) {
                    if (!road.stretch[s].touches(other.stretch[r])) continue;
                    for (std::size_t i = s * kStretch; i < std::min((s + 1) * kStretch, road.at.size() - 1); ++i)
                        for (std::size_t j = r * kStretch; j < std::min((r + 1) * kStretch, other.at.size() - 1); ++j)
                            cross(road, i, other, j);
                }
        }
    for (const Line& wall : under) {
        const MapPath& p = paths[wall.path];
        if (p.kind != PathKind::Wall || wall.at.size() < 2) continue;
        for (const auto& g : p.gates) {
            const NearPath at = nearPath(p.points, false, g.first, g.second);
            Crossing k;
            k.x = static_cast<float>(at.x);
            k.y = static_cast<float>(at.y);
            k.along = at.along;
            const auto next = std::find_if(wall.at.begin() + 1, wall.at.end() - 1,
                                           [&](const PathSpot& s) { return s.along >= at.along; });
            const float vx = next->x - (next - 1)->x, vy = next->y - (next - 1)->y,
                        vl = std::max(1e-6f, std::hypot(vx, vy));
            k.dx = -vy / vl;
            k.dy = vx / vl;
            k.reach = pathHalf(p, 0, 1);
            k.half = std::max(4.5f, k.reach * 1.1f);
            k.road = k.over = wall.path;
            k.gate = k.own = true;
            // A road's own gate is there already.
            if (std::none_of(out.begin(), out.end(), [&](const Crossing& o) {
                    return o.gate && !o.off && o.over == k.over &&
                           std::hypot(o.x - k.x, o.y - k.y) < k.half * 2 + k.reach * 4;
                }))
                out.push_back(k);
        }
    }
    return out;
}

void switchCrossing(std::vector<MapPath>& paths, const Crossing& c) {
    MapPoints& plain = c.own ? paths[c.over].gates : paths[c.road].plain;
    const auto here = [&](const auto& p) {
        return std::hypot(p.first - static_cast<double>(c.x), p.second - static_cast<double>(c.y)) <
               static_cast<double>(c.reach) + 8;
    };
    if (c.off || c.own)
        plain.erase(std::remove_if(plain.begin(), plain.end(), here), plain.end());
    else
        plain.emplace_back(c.x, c.y);
}

void followCrossings(std::vector<MapPath>& paths) {
    for (MapPath& p : paths)
        for (auto& g : p.gates)
            if (const NearPath at = nearPath(p.points, false, g.first, g.second); at.dist < 1e8) g = {at.x, at.y};
    if (std::all_of(paths.begin(), paths.end(), [](const MapPath& p) { return p.plain.empty(); })) return;
    const auto all = crossings(paths);
    for (std::size_t i = 0; i < paths.size(); ++i)
        for (auto& p : paths[i].plain) {
            const Crossing* best = nullptr;
            double least = 150;
            for (const Crossing& c : all) {
                const double d = std::hypot(p.first - static_cast<double>(c.x), p.second - static_cast<double>(c.y));
                if (c.road == i && !c.own && d < least) best = &c, least = d;
            }
            if (best) p = {best->x, best->y};
        }
}

MapPoints fewerPoints(const MapPoints& drawn, double off) {
    if (drawn.size() < 3) return drawn;
    // A shaky hand: each place becomes the middle of those around it.
    MapPoints p = drawn;
    for (int pass = 0; pass < 2; ++pass) {
        const MapPoints was = p;
        for (std::size_t i = 1; i + 1 < p.size(); ++i)
            p[i] = {(was[i - 1].first + was[i].first * 2 + was[i + 1].first) / 4,
                    (was[i - 1].second + was[i].second * 2 + was[i + 1].second) / 4};
    }
    // Ramer, Douglas and Peucker: only the points that matter for its shape.
    std::vector<bool> keep(p.size(), false);
    keep.front() = keep.back() = true;
    std::vector<std::pair<std::size_t, std::size_t>> todo = {{0, p.size() - 1}};
    while (!todo.empty()) {
        const auto [from, to] = todo.back();
        todo.pop_back();
        const double ux = p[to].first - p[from].first, uy = p[to].second - p[from].second, len = ux * ux + uy * uy;
        std::size_t at = 0;
        double most = off;
        for (std::size_t i = from + 1; i < to; ++i) {
            const double dx = p[i].first - p[from].first, dy = p[i].second - p[from].second;
            const double t = len > 0 ? std::clamp((dx * ux + dy * uy) / len, 0.0, 1.0) : 0;
            const double d = std::hypot(dx - ux * t, dy - uy * t);
            if (d > most) most = d, at = i;
        }
        if (!at) continue;
        keep[at] = true;
        todo.emplace_back(from, at);
        todo.emplace_back(at, to);
    }
    MapPoints out;
    for (std::size_t i = 0; i < p.size(); ++i)
        if (keep[i]) out.push_back(p[i]);
    return out;
}

static NearPath nearLine(const std::vector<PathSpot>& line, const MapPoints& points, double x, double y) {
    NearPath out;
    std::size_t passed = 0; // points of the path that the curve has gone through
    for (std::size_t i = 0; i + 1 < line.size(); ++i) {
        const PathSpot &a = line[i], &b = line[i + 1];
        while (passed < points.size() && std::hypot(points[passed].first - static_cast<double>(a.x),
                                                    points[passed].second - static_cast<double>(a.y)) < 0.02)
            ++passed;
        const double ux = static_cast<double>(b.x - a.x), uy = static_cast<double>(b.y - a.y);
        const double dx = x - static_cast<double>(a.x), dy = y - static_cast<double>(a.y);
        const double t = std::clamp((dx * ux + dy * uy) / std::max(1e-9, ux * ux + uy * uy), 0.0, 1.0);
        const double d = std::hypot(dx - ux * t, dy - uy * t);
        if (d >= out.dist) continue;
        out = {static_cast<double>(a.x) + ux * t, static_cast<double>(a.y) + uy * t, d,
               a.along + static_cast<float>(t * std::hypot(ux, uy)), passed > 0 ? passed - 1 : 0};
    }
    return out;
}

NearPath nearPath(const MapPoints& points, bool closed, double x, double y) {
    return nearLine(pathCurve(points, closed), points, x, y);
}

NearPath nearPath(const MapPath& p, double x, double y) { return nearLine(pathLine(p), p.points, x, y); }

double besidePath(const MapPath& p, double x, double y) {
    const double dist = nearPath(p, x, y).dist;
    if (!isSquare(p.kind)) return dist - std::max(p.width, p.widthEnd) / 2;
    bool in = false;
    for (std::size_t i = 0; i < p.points.size(); ++i) {
        const auto &a = p.points[i], &b = p.points[(i + 1) % p.points.size()];
        if ((a.second <= y) != (b.second <= y) &&
            x < a.first + (y - a.second) / (b.second - a.second) * (b.first - a.first))
            in = !in;
    }
    return in ? 0 : dist;
}

double townWidth(PathKind kind, double townUnit) {
    double feet = 4;
    switch (kind) {
    case PathKind::PavedStreet: feet = 22; break;
    case PathKind::DirtStreet: feet = 16; break;
    case PathKind::Alley: feet = 7; break;
    case PathKind::Canal: feet = 24; break;
    case PathKind::River: feet = 60; break;
    case PathKind::Wall: feet = 12; break;
    default: break;
    }
    return std::clamp(feet / 1.5 * townUnit, kThinnestPath, kWidestPath);
}

bool insideRegion(const MapPoints& points, double x, double y) {
    const auto line = pathCurve(points, true);
    bool in = false;
    for (std::size_t i = 0; i + 1 < line.size(); ++i) {
        const auto ax = static_cast<double>(line[i].x), ay = static_cast<double>(line[i].y),
                   bx = static_cast<double>(line[i + 1].x), by = static_cast<double>(line[i + 1].y);
        if ((ay <= y) != (by <= y) && x < ax + (y - ay) / (by - ay) * (bx - ax)) in = !in;
    }
    return in;
}

std::pair<double, double> regionMiddle(const MapPoints& points) {
    if (points.empty()) return {};
    double x0 = 1e9, y0 = 1e9, x1 = -1e9, y1 = -1e9;
    for (const auto& p : points) {
        x0 = std::min(x0, p.first), x1 = std::max(x1, p.first);
        y0 = std::min(y0, p.second), y1 = std::max(y1, p.second);
    }
    constexpr int kTries = 20;
    std::pair<double, double> best{(x0 + x1) / 2, (y0 + y1) / 2};
    double most = 0;
    for (int j = 0; j < kTries; ++j)
        for (int i = 0; i < kTries; ++i) {
            const double x = x0 + (x1 - x0) * (i + 0.5) / kTries, y = y0 + (y1 - y0) * (j + 0.5) / kTries;
            if (!insideRegion(points, x, y)) continue;
            if (const double d = nearPath(points, true, x, y).dist; d > most) most = d, best = {x, y};
        }
    return best;
}

} // namespace dnd
