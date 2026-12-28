#include "core/city_lights.h"

#include "core/stamp_city_lights.h"
#include "core/town_rows.h"

#include <algorithm>
#include <cmath>
#include <optional>

namespace dnd {

namespace {

constexpr double kApart = 40, kInside = 1, kInSquare = 5, kClear = 1.5; // in units of 1.5 feet
constexpr double kNearHouse = 60;                                       // a house belongs to a street this near

struct Shape { // a path's line, worked out once
    const MapPath* path;
    std::vector<PathSpot> line;
    StampBox box;
};
std::vector<Shape> shapesOf(const WorldPaint& map) {
    std::vector<Shape> out;
    for (const MapPath& p : map.paths) {
        Shape s{&p, pathLine(p), {1e9, 1e9, -1e9, -1e9}};
        for (const PathSpot& at : s.line) {
            const auto x = static_cast<double>(at.x), y = static_cast<double>(at.y);
            s.box = {std::min(s.box.x0, x), std::min(s.box.y0, y), std::max(s.box.x1, x), std::max(s.box.y1, y)};
        }
        out.push_back(std::move(s));
    }
    return out;
}

// From its side, 0 or less on it; `far` when it's at least that far away.
double beside(const Shape& s, double x, double y, double far) {
    const bool square = isSquare(s.path->kind);
    const double half = square ? 0 : std::max(s.path->width, s.path->widthEnd) / 2, room = half + far;
    if (x < s.box.x0 - room || y < s.box.y0 - room || x > s.box.x1 + room || y > s.box.y1 + room) return far;
    double least = 1e18;
    bool in = false;
    for (std::size_t i = 0; i + 1 < s.line.size(); ++i) {
        const auto ax = static_cast<double>(s.line[i].x), ay = static_cast<double>(s.line[i].y),
                   bx = static_cast<double>(s.line[i + 1].x), by = static_cast<double>(s.line[i + 1].y);
        const double dx = bx - ax, dy = by - ay, l = dx * dx + dy * dy;
        const double t = l > 0 ? std::clamp(((x - ax) * dx + (y - ay) * dy) / l, 0.0, 1.0) : 0;
        const double ox = x - ax - dx * t, oy = y - ay - dy * t;
        least = std::min(least, ox * ox + oy * oy);
        if ((ay <= y) != (by <= y) && x < ax + (y - ay) / (by - ay) * dx) in = !in;
    }
    if (square && in) return 0;
    return std::min(far, std::sqrt(least) - half);
}

struct House {
    std::vector<std::pair<double, double>> ground;
    StampBox box;
    bool has(double x, double y, double room) const {
        if (x < box.x0 - room || y < box.y0 - room || x > box.x1 + room || y > box.y1 + room) return false;
        bool in = false;
        for (std::size_t i = 0, j = ground.size() - 1; i < ground.size(); j = i++) {
            const auto &a = ground[i], &b = ground[j];
            if ((a.second <= y) != (b.second <= y) &&
                x < a.first + (y - a.second) / (b.second - a.second) * (b.first - a.first))
                in = !in;
            const double dx = b.first - a.first, dy = b.second - a.second, l = dx * dx + dy * dy;
            const double t = l > 0 ? std::clamp(((x - a.first) * dx + (y - a.second) * dy) / l, 0.0, 1.0) : 0;
            if (std::hypot(x - a.first - dx * t, y - a.second - dy * t) < room) return true;
        }
        return in;
    }
};
std::vector<House> housesOf(const WorldPaint& map, const std::vector<MapStamp>& stamps) {
    std::vector<House> out;
    for (const MapStamp& s : stamps) {
        if (!s.building()) continue;
        House h{groundOf(s, map.above), {1e9, 1e9, -1e9, -1e9}};
        if (h.ground.empty()) continue;
        for (const auto& [x, y] : h.ground)
            h.box = {std::min(h.box.x0, x), std::min(h.box.y0, y), std::max(h.box.x1, x), std::max(h.box.y1, y)};
        out.push_back(std::move(h));
    }
    return out;
}

const LightChoice& choiceOf(const MapPath& p, const CityLights& all) { return p.lights ? *p.lights : all.streets; }

bool hasDoors(const LightChoice& c) {
    return std::find(c.kinds.begin(), c.kinds.end(), kDoorLanterns) != c.kinds.end();
}

struct Spot {
    double x, y, otherX, otherY; // and across the street, where it goes when it can't stand here
};

std::vector<Spot> spotsAlong(const Shape& s, double unit) {
    std::vector<Spot> out;
    if (s.line.size() < 2) return out;
    const double whole = static_cast<double>(s.line.back().along),
                 off = std::max(0.0, s.path->width / 2 - kInside * unit);
    const int n = std::max(1, static_cast<int>(std::lround(whole / (kApart * unit))));
    if (whole < kApart * unit * 0.4) return out;
    std::size_t i = 1;
    for (int k = 0; k < n; ++k) {
        const double along = (k + 0.5) * whole / n;
        while (i + 1 < s.line.size() && static_cast<double>(s.line[i].along) < along) ++i;
        const PathSpot &a = s.line[i - 1], &b = s.line[i];
        const auto ax = static_cast<double>(a.x), ay = static_cast<double>(a.y);
        const double dx = static_cast<double>(b.x) - ax, dy = static_cast<double>(b.y) - ay, l = std::hypot(dx, dy);
        if (l <= 0) continue;
        const double t = std::clamp((along - static_cast<double>(a.along)) / l, 0.0, 1.0), side = k % 2 ? off : -off;
        const double x = ax + dx * t, y = ay + dy * t, ox = -dy / l * side, oy = dx / l * side;
        out.push_back({x + ox, y + oy, x - ox, y - oy});
    }
    return out;
}

// At the corners of a square and between them, a little way in.
std::vector<Spot> spotsAround(const MapPath& p, double unit) {
    std::vector<Spot> out;
    const std::size_t n = p.points.size();
    if (n < 3) return out;
    double area = 0;
    for (std::size_t i = 0; i < n; ++i) {
        const auto &a = p.points[i], &b = p.points[(i + 1) % n];
        area += a.first * b.second - b.first * a.second;
    }
    const double in = (area > 0 ? 1 : -1) * kInSquare * unit;
    const auto inward = [&](std::size_t i) { // of the side that begins there
        const auto &a = p.points[i % n], &b = p.points[(i + 1) % n];
        const double dx = b.first - a.first, dy = b.second - a.second, l = std::max(1e-9, std::hypot(dx, dy));
        return std::pair{-dy / l * in, dx / l * in};
    };
    const auto add = [&](double x, double y) {
        for (const Spot& s : out) // an outline drawn by hand has corners close together
            if (std::hypot(s.x - x, s.y - y) < kApart * unit * 0.5) return;
        out.push_back({x, y, x, y});
    };
    for (std::size_t i = 0; i < n; ++i) {
        const auto [ax, ay] = inward(i + n - 1);
        const auto [bx, by] = inward(i);
        const double same = 1 + (ax * bx + ay * by) / (in * in); // the middle line, both sides equally far
        const double k = 1 / std::max(0.5, same);
        add(p.points[i].first + (ax + bx) * k, p.points[i].second + (ay + by) * k);
    }
    for (std::size_t i = 0; i < n; ++i) {
        const auto &a = p.points[i], &b = p.points[(i + 1) % n];
        const auto [ox, oy] = inward(i);
        const int parts =
            static_cast<int>(std::lround(std::hypot(b.first - a.first, b.second - a.second) / (kApart * unit)));
        for (int k = 1; k < parts; ++k)
            add(a.first + (b.first - a.first) * k / parts + ox, a.second + (b.second - a.second) * k / parts + oy);
    }
    return out;
}

} // namespace

bool isLight(const std::string& id) {
    const auto& all = stamps::cityLights();
    return std::any_of(all.begin(), all.end(), [&](const stamps::Stamp& s) { return id == s.id; });
}

bool isMagicLight(const std::string& id) {
    return id == "cityglobe" || id == "citycrystals" || id == "cityrunes" || id == "cityflame";
}

bool takesLights(const MapPath& p) {
    return p.kind == PathKind::PavedStreet || p.kind == PathKind::DirtStreet || isSquare(p.kind) ||
           (p.lights && isWay(p.kind));
}

std::vector<StreetLight> streetLights(const WorldPaint& map, const std::vector<MapStamp>& stamps,
                                      const CityLights& lights) {
    std::vector<StreetLight> out;
    const double unit = map.townUnit;
    const auto lit = [&](const MapPath& p) {
        const auto& kinds = choiceOf(p, lights).kinds;
        return takesLights(p) && std::any_of(kinds.begin(), kinds.end(), isLight);
    };
    if (unit <= 0 || std::none_of(map.paths.begin(), map.paths.end(), lit)) return out;
    const std::vector<Shape> shapes = shapesOf(map);
    const std::vector<House> houses = housesOf(map, stamps);
    const auto free = [&](double x, double y, std::size_t self) {
        if (x < 0 || y < 0 || x > map.width || y > map.height || groundInfo(groundAt(map, x, y)).sea) return false;
        const bool square = isSquare(map.paths[self].kind);
        for (std::size_t i = 0; i < shapes.size(); ++i) {
            const PathKind kind = shapes[i].path->kind;
            const bool other = isWay(kind) || isSquare(kind),
                       blocks = other || kind == PathKind::Canal || kind == PathKind::River || kind == PathKind::Wall;
            // Two squares that overlap light up one after the other.
            if (i == self || !blocks || (square && isSquare(kind) && i > self)) continue;
            const double room = (other ? 0 : kClear) * unit;
            if (beside(shapes[i], x, y, room + unit) < room + (other ? 1e-6 : 0)) return false;
        }
        return std::none_of(houses.begin(), houses.end(),
                            [&](const House& h) { return h.has(x, y, kClear * unit * 0.7); });
    };
    for (std::size_t i = 0; i < shapes.size(); ++i) {
        const MapPath& p = map.paths[i];
        if (!lit(p)) continue;
        const LightChoice& choice = choiceOf(p, lights);
        std::vector<const stamps::Stamp*> kinds;
        for (const std::string& id : choice.kinds)
            if (isLight(id)) kinds.push_back(findStamp(id));
        const auto spots = isSquare(p.kind) ? spotsAround(p, unit) : spotsAlong(shapes[i], unit);
        std::vector<StreetLight> mine;
        for (std::size_t k = 0; k < spots.size(); ++k) {
            const Spot& at = spots[k];
            const stamps::Stamp& kind = *kinds[k % kinds.size()];
            StreetLight l;
            l.path = i;
            l.stamp.id = kind.id;
            l.stamp.variant = static_cast<int>(k) % kind.variants;
            l.stamp.color = choice.color && isMagicLight(kind.id) ? *choice.color : kind.color;
            l.stamp.size = std::clamp(unit, kSmallestStamp, kLargestStamp);
            l.stamp.x = at.x, l.stamp.y = at.y;
            if (!free(at.x, at.y, i)) {
                if (!free(at.otherX, at.otherY, i)) continue;
                l.stamp.x = at.otherX, l.stamp.y = at.otherY;
            }
            measureBuilding(l.stamp, map.above);
            mine.push_back(std::move(l));
        }
        for (const auto& [x, y] : p.dark) { // each takes away the one that's nearest
            const auto far = [&, &x = x, &y = y](const StreetLight& l) {
                return std::hypot(l.stamp.x - x, l.stamp.y - y);
            };
            const auto it = std::min_element(mine.begin(), mine.end(),
                                             [&](const auto& a, const auto& b) { return far(a) < far(b); });
            if (it != mine.end() && far(*it) < kApart * unit * 0.5) mine.erase(it);
        }
        std::move(mine.begin(), mine.end(), std::back_inserter(out));
    }
    return out;
}

std::vector<std::uint32_t> houseLanterns(const WorldPaint& map, const std::vector<MapStamp>& stamps,
                                         const CityLights& lights) {
    std::vector<std::uint32_t> out(stamps.size(), 0);
    const auto doors = [&](const MapPath& p) { return p.lights && hasDoors(*p.lights); };
    if (map.townUnit <= 0 || (!hasDoors(lights.streets) && std::none_of(map.paths.begin(), map.paths.end(), doors)))
        return out;
    const std::vector<Shape> shapes = shapesOf(map);
    for (std::size_t i = 0; i < stamps.size(); ++i) {
        const MapStamp& s = stamps[i];
        if (!s.building() || isLight(s.id)) continue;
        double least = kNearHouse * map.townUnit;
        const LightChoice* choice = &lights.streets;
        for (const Shape& shape : shapes) {
            if (!isWay(shape.path->kind) && !isSquare(shape.path->kind)) continue;
            if (const double d = beside(shape, s.x, s.y, least); d < least)
                least = d, choice = &choiceOf(*shape.path, lights);
        }
        if (hasDoors(*choice)) out[i] = stamps::kFireLight;
    }
    return out;
}

std::vector<MapStamp> withLights(const WorldPaint& map, const std::vector<MapStamp>& stamps, const CityLights& lights) {
    std::vector<MapStamp> out = stamps;
    const auto lanterns = houseLanterns(map, stamps, lights);
    for (std::size_t i = 0; i < out.size(); ++i) out[i].lantern = lanterns[i];
    for (StreetLight& l : streetLights(map, stamps, lights)) out.push_back(std::move(l.stamp));
    return out;
}

} // namespace dnd
