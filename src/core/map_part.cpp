#include "core/map_part.h"

#include "core/map_names.h"
#include "core/text.h"

#include <algorithm>
#include <cmath>
#include <tuple>

namespace dnd {

namespace {

struct Cut {
    PartBox box;
    double k = 1;
    std::pair<double, double> at(double x, double y) const { return {(x - box.x) * k, (y - box.y) * k}; }
    bool has(double x, double y) const { return x >= box.x && y >= box.y && x < box.x + box.w && y < box.y + box.h; }
    bool touches(double x0, double y0, double x1, double y1) const {
        return x0 < box.x + box.w && x1 > box.x && y0 < box.y + box.h && y1 > box.y;
    }
    void move(MapPoints& points) const {
        for (auto& p : points) p = at(p.first, p.second);
    }
};

// Smooth between the cells, so that a coast has no steps when it's drawn larger.
std::vector<std::uint8_t> largerLayer(const std::vector<std::uint8_t>& from, const WorldPaint& map,
                                      const WorldPaint& part, const Cut& cut) {
    std::vector<std::uint8_t> out(static_cast<std::size_t>(part.cols) * static_cast<std::size_t>(part.rows));
    const auto value = [&](int c, int r) {
        c = std::clamp(c, 0, map.cols - 1), r = std::clamp(r, 0, map.rows - 1);
        return static_cast<double>(
            from[static_cast<std::size_t>(r) * static_cast<std::size_t>(map.cols) + static_cast<std::size_t>(c)]);
    };
    std::size_t i = 0;
    for (int r = 0; r < part.rows; ++r)
        for (int c = 0; c < part.cols; ++c, ++i) {
            const double x = (cut.box.x + (c + 0.5) * kPaintCell / cut.k) / kPaintCell - 0.5,
                         y = (cut.box.y + (r + 0.5) * kPaintCell / cut.k) / kPaintCell - 0.5;
            const double fx = std::floor(x), fy = std::floor(y), u = x - fx, v = y - fy;
            const int cx = static_cast<int>(fx), cy = static_cast<int>(fy);
            const double top = value(cx, cy) * (1 - u) + value(cx + 1, cy) * u,
                         low = value(cx, cy + 1) * (1 - u) + value(cx + 1, cy + 1) * u;
            out[i] = static_cast<std::uint8_t>(std::lround(top * (1 - v) + low * v));
        }
    return out;
}

// A closed outline that goes far past the part is cut off a good way outside it: its corners there would be too far
// away for the file.
constexpr double kFar = 9000, kBeyond = 2500;
void nearOutline(MapPoints& points, bool straight, int width, int height) {
    const auto far = [&](const auto& p) {
        return p.first < -kFar || p.second < -kFar || p.first > width + kFar || p.second > height + kFar;
    };
    if (std::none_of(points.begin(), points.end(), far)) return;
    MapPoints line = points;
    if (!straight) {
        line.clear();
        for (const PathSpot& s : pathCurve(points, true))
            line.emplace_back(static_cast<double>(s.x), static_cast<double>(s.y));
    }
    // Side by side: what's inside of it stays.
    const auto side = [&](const auto& depth) {
        MapPoints kept;
        for (std::size_t i = 0; i < line.size(); ++i) {
            const auto &a = line[i], &b = line[(i + 1) % line.size()];
            const double da = depth(a), db = depth(b);
            if (da >= 0) kept.push_back(a);
            if ((da >= 0) != (db >= 0)) {
                const double t = da / (da - db);
                kept.emplace_back(a.first + (b.first - a.first) * t, a.second + (b.second - a.second) * t);
            }
        }
        line = std::move(kept);
    };
    side([](const auto& p) { return p.first + kBeyond; });
    side([](const auto& p) { return p.second + kBeyond; });
    side([&](const auto& p) { return width + kBeyond - p.first; });
    side([&](const auto& p) { return height + kBeyond - p.second; });
    points = straight || line.size() < 4 ? line : fewerPoints(line, 1.5);
}

bool outlineTouches(const std::vector<PathSpot>& line, const MapPoints& points, const Cut& cut) {
    if (std::any_of(line.begin(), line.end(),
                    [&](const PathSpot& s) { return cut.has(static_cast<double>(s.x), static_cast<double>(s.y)); }))
        return true;
    for (std::size_t i = 0; i + 1 < line.size(); ++i) { // a square's long sides have no spots between
        const double x0 = static_cast<double>(line[i].x), y0 = static_cast<double>(line[i].y),
                     x1 = static_cast<double>(line[i + 1].x), y1 = static_cast<double>(line[i + 1].y);
        const int steps = static_cast<int>(std::hypot(x1 - x0, y1 - y0) / 8);
        for (int s = 1; s < steps; ++s)
            if (cut.has(x0 + (x1 - x0) * s / steps, y0 + (y1 - y0) * s / steps)) return true;
    }
    return insideRegion(points, cut.box.midX(), cut.box.midY());
}

// The points a path has on the part, with those beside it that shape its curve there. False when it isn't on it.
bool cutPath(MapPath& p, const Cut& cut) {
    if (p.points.size() < 2) return false;
    if (isSquare(p.kind)) {
        if (!outlineTouches(pathLine(p), p.points, cut)) return false;
    } else {
        const double wide = std::max(p.width, p.widthEnd);
        std::size_t first = p.points.size(), last = 0;
        for (std::size_t i = 0; i + 1 < p.points.size(); ++i) {
            const auto &a = p.points[i], &b = p.points[i + 1];
            const double room = std::hypot(b.first - a.first, b.second - a.second) * 0.35 + wide + 4;
            if (!cut.touches(std::min(a.first, b.first) - room, std::min(a.second, b.second) - room,
                             std::max(a.first, b.first) + room, std::max(a.second, b.second) + room))
                continue;
            first = std::min(first, i), last = i + 1;
        }
        if (first >= last) return false;
        first = first > 0 ? first - 1 : 0;
        last = std::min(last + 1, p.points.size() - 1);
        if (first > 0 || last + 1 < p.points.size()) {
            const auto line = pathCurve(p.points);
            const float whole = line.empty() ? 0 : line.back().along;
            const auto wideAt = [&](std::size_t i) {
                const float along = nearPath(p.points, false, p.points[i].first, p.points[i].second).along;
                return static_cast<double>(pathHalf(p, along, whole)) * 2;
            };
            const double from = wideAt(first), to = wideAt(last);
            if (p.kind == PathKind::River) p.width = from, p.widthEnd = to;
            p.points = MapPoints(p.points.begin() + static_cast<std::ptrdiff_t>(first),
                                 p.points.begin() + static_cast<std::ptrdiff_t>(last) + 1);
        }
    }
    const auto off = [&](const auto& at) { return !cut.has(at.first, at.second); };
    p.plain.erase(std::remove_if(p.plain.begin(), p.plain.end(), off), p.plain.end());
    p.gates.erase(std::remove_if(p.gates.begin(), p.gates.end(), off), p.gates.end());
    p.dark.erase(std::remove_if(p.dark.begin(), p.dark.end(), off), p.dark.end());
    cut.move(p.points), cut.move(p.plain), cut.move(p.gates), cut.move(p.dark);
    p.width = std::clamp(p.width * cut.k, kThinnestPath, kWidestPath);
    p.widthEnd = std::clamp(p.widthEnd * cut.k, kThinnestPath, kWidestPath);
    return true;
}

// The list goes in the corner where it hides the least; the upper right one when it's all the same.
void freeCorner(MapStamp& list, const std::vector<MapStamp>& all, const WorldPaint& m) {
    const double room = std::min(m.width, m.height) * 0.03, w = list.wide / 2 * list.size + room,
                 h = list.tall / 2 * list.size + room;
    std::size_t least = all.size() + 1;
    std::pair<double, double> best;
    for (const auto& [x, y] : {std::pair{m.width - w, h}, {w, h}, {m.width - w, m.height - h}, {w, m.height - h}}) {
        const StampBox box{x - w, y - h, x + w, y + h};
        const auto over = static_cast<std::size_t>(
            std::count_if(all.begin(), all.end(), [&](const MapStamp& s) { return solidBox(s).touches(box); }));
        if (over < least) least = over, best = {x, y};
    }
    std::tie(list.x, list.y) = best;
}

} // namespace

PartBox boxInside(PartBox box, const WorldPaint& map) {
    box.w = std::clamp(box.w, 1.0, static_cast<double>(map.width));
    box.h = std::clamp(box.h, 1.0, static_cast<double>(map.height));
    box.x = std::clamp(box.x, 0.0, map.width - box.w);
    box.y = std::clamp(box.y, 0.0, map.height - box.h);
    return box;
}

PartBox boxAround(const MapPoints& points, const WorldPaint& map) {
    double x0 = map.width, y0 = map.height, x1 = 0, y1 = 0;
    for (const PathSpot& s : pathCurve(points, true)) {
        x0 = std::min(x0, static_cast<double>(s.x)), x1 = std::max(x1, static_cast<double>(s.x));
        y0 = std::min(y0, static_cast<double>(s.y)), y1 = std::max(y1, static_cast<double>(s.y));
    }
    const double room = std::max(x1 - x0, y1 - y0) * 0.05;
    x0 = std::max(0.0, x0 - room), y0 = std::max(0.0, y0 - room);
    x1 = std::min<double>(map.width, x1 + room), y1 = std::min<double>(map.height, y1 + room);
    return boxInside({x0, y0, x1 - x0, y1 - y0}, map);
}

double partTimes(const WorldPaint& map, const PartBox& box, int side) {
    const double k = side / std::max(1.0, std::max(box.w, box.h));
    return map.townUnit > 0 ? std::min(k, std::max(1.0, kLargestPartUnit / map.townUnit)) : k;
}

std::pair<int, int> partPixels(const WorldPaint& map, const PartBox& box, int side) {
    const double k = partTimes(map, box, side);
    const auto whole = [&](double v) { return std::max(64, static_cast<int>(std::lround(v * k / 16)) * 16); };
    return {whole(box.w), whole(box.h)};
}

WorldMapFile cutPart(const WorldMapFile& map, const PartBox& box, int side, std::uint32_t seed) {
    const Cut cut{box, partTimes(map.paint, box, side)};
    const WorldPaint& from = map.paint;
    const auto [wide, tall] = partPixels(from, box, side);
    WorldMapFile out;
    out.scale = map.scale;
    out.scale.unitsPerPixel /= cut.k;
    out.noteIds = map.noteIds;
    out.border = map.border;
    out.lights = map.lights;

    WorldPaint& m = out.paint = newWorldPaint(wide, tall, seed);
    m.look = from.look, m.coast = from.coast, m.rough = from.rough, m.blend = from.blend;
    m.above = from.above;
    if (from.townUnit > 0) m.townUnit = std::clamp(from.townUnit * cut.k, kLeastTownUnit, kMostTownUnit);
    m.land = largerLayer(from.land, from, m, cut);
    for (int layer = 0; layer <= kSheerLayer; ++layer) {
        if (paintLayer(from, layer).empty()) continue;
        auto cover = largerLayer(paintLayer(from, layer), from, m, cut);
        if (std::any_of(cover.begin(), cover.end(), [](std::uint8_t v) { return v > 0; }))
            paintLayer(m, layer) = std::move(cover);
    }
    for (MapPath p : from.paths)
        if (cutPath(p, cut)) {
            if (isSquare(p.kind)) nearOutline(p.points, true, wide, tall);
            m.paths.push_back(std::move(p));
        }
    for (MapRegion g : from.regions) {
        if (g.points.size() < 3 || !outlineTouches(pathCurve(g.points, true), g.points, cut)) continue;
        cut.move(g.points);
        nearOutline(g.points, false, wide, tall);
        g.reach = std::clamp(g.reach * cut.k, kLeastGlow, kMostGlow);
        m.regions.push_back(std::move(g));
    }

    const MapStamp* list = nullptr;
    for (const MapStamp& was : map.stamps) {
        if (isNumberList(was)) {
            list = &was;
            continue;
        }
        const StampBox around = solidBox(was);
        const bool inside = cut.has(around.midX(), around.midY());
        // Half a scale bar or a title's scroll at the edge would be of no use.
        const bool piece = was.building() || (was.text.empty() && was.id != "scalebar" && was.id != "compass");
        if (!inside && (!piece || !cut.touches(around.x0, around.y0, around.x1, around.y1))) continue;
        MapStamp s = was;
        std::tie(s.x, s.y) = cut.at(s.x, s.y);
        s.size = std::clamp(s.size * cut.k, kSmallestStamp, kLargestStamp);
        if (!inside) {
            s.name.clear(), s.note.clear(), s.city.clear(), s.battles.clear();
            s.showName = s.hidden = false;
            s.number = 0;
        }
        out.stamps.push_back(std::move(s));
    }
    tidyNumbers(out.stamps, m);
    if (list && !numbered(out.stamps).empty()) {
        MapStamp own = newNumberList(out.stamps, m);
        own.variant = list->variant, own.color = list->color, own.layer = list->layer;
        // About as large for the picture as the city's is, and not over it all.
        const double as = std::max(wide, tall) / static_cast<double>(std::max(from.width, from.height));
        own.size = std::clamp(list->size * as * 1.5, kSmallestStamp, own.size);
        freeCorner(own, out.stamps, m);
        out.stamps.push_back(std::move(own));
        tidyNumbers(out.stamps, m);
    }
    for (MapLabel l : map.labels) {
        if (!cut.has(l.x, l.y)) continue;
        std::tie(l.x, l.y) = cut.at(l.x, l.y);
        l.size = std::clamp(l.size * cut.k, kSmallestLabel, kLargestLabel);
        out.labels.push_back(std::move(l));
    }
    return out;
}

std::vector<MapPlace> partPlaces(const std::vector<MapPart>& parts, const std::vector<MapPlace>& others) {
    std::vector<MapPlace> out;
    for (const MapPart& part : parts) {
        const auto same = [&](const MapPlace& p) { return !part.note.empty() && p.note == part.note; };
        if (std::any_of(others.begin(), others.end(), same)) continue; // its note opens the map
        MapPlace p;
        const std::string file = part.map.substr(part.map.rfind('/') + 1);
        p.name = file.substr(0, file.rfind('.'));
        p.at = {part.x + part.w / 2, part.y + part.h / 2};
        p.note = part.note;
        p.city = part.map;
        out.push_back(std::move(p));
    }
    return out;
}

} // namespace dnd
