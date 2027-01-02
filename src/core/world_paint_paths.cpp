// Rivers, roads, borders, walls and regions, drawn with the painting.
#include "core/world_paint_paths.h"

#include "core/stamp_bridge.h"
#include "core/world_paint_piece.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace dnd::paint {

namespace {

constexpr int kAroundMarks = Piece::kMarkReach + 30;
constexpr float kPastBank = 16; // how far from a river its water is still measured

void put(Canvas& c, int x, int y, const Rgb& color, float a) {
    a = std::clamp(a, 0.0f, 1.0f);
    if (a <= 0) return;
    std::uint8_t* p =
        &c.px[(static_cast<std::size_t>(y) * static_cast<std::size_t>(c.w) + static_cast<std::size_t>(x)) * 4];
    const float to[3] = {color.r, color.g, color.b};
    for (std::size_t i = 0; i < 3; ++i) {
        const auto was = static_cast<float>(p[i]);
        p[i] = static_cast<std::uint8_t>(std::clamp(was + (to[i] - was) * a + 0.5f, 0.0f, 255.0f));
    }
}

// How much of a pixel is within a distance, from how far inside it is.
float inside(float by) { return std::clamp(by + 0.5f, 0.0f, 1.0f); }
float stroke(float dist, float half) { return inside(half - std::abs(dist)); }

float wrap(float v, float by) { return v - by * std::floor(v / by); }

bool stoneBridge(PathKind street) { return street == PathKind::MainRoad || street == PathKind::PavedStreet; }

float canalEdge(double townUnit) { return std::clamp(static_cast<float>(townUnit) * 2.4f, 3.0f, 9.0f); } // of stone

// Laid stones on a large wall (#263): `a` goes along it, `h` up. How much of a joint is there, and the stone's own
// tone.
struct Laid {
    float joint, tone;
};
Laid laid(std::uint32_t seed, float a, float h, float size) {
    const float wa = a + (noise(seed + 481, a / 15, h / 15) - 0.5f) * size * 0.7f,
                wh = h + (noise(seed + 482, a / 15, h / 15) - 0.5f) * size * 0.6f;
    const int row = floorOf(wh / size);
    const float wide = size * 1.9f, from = wa + unitOf(hashOf(seed + 483, row, 0)) * wide;
    const int col = floorOf(from / wide);
    const float ea = from - wide * static_cast<float>(col), eh = wh - size * static_cast<float>(row);
    const float edge = std::min({ea, wide - ea, eh, size - eh});
    return {std::clamp(1.1f - edge, 0.0f, 1.0f), 0.9f + 0.2f * unitOf(hashOf(seed + 484, col, row))};
}

} // namespace

PathArt::PathArt(const WorldPaint& m, const PaintRect& piece) : m_(m), r_(piece), ink_(m.look == PaintLook::Ink) {
    any_ = !m.paths.empty() || !m.regions.empty();
    if (!any_) return;
    for (const auto& p : m.paths) {
        Line l{&p, pathLine(p), 0};
        if (l.at.empty()) continue;
        l.whole = l.at.back().along;
        lines_.push_back(std::move(l));
    }
    if (m.townUnit > 0)
        for (Crossing c : crossings(m.paths)) {
            if (c.gate || c.off) continue;
            const bool paved = std::any_of(lines_.begin(), lines_.end(), [&](const Line& l) { // a square covers it
                bool in = false;
                if (isSquare(l.path->kind))
                    spans(l.at, floorOf(c.y), floorOf(c.y) + 1,
                          [&](int, float from, float to) { in |= c.x > from && c.x < to; });
                return in;
            });
            if (paved) continue;
            // Where it crosses at a slant, one side of it has farther to go.
            const float straight = pathHalf(m.paths[c.over], c.along, 1), sine = std::min(1.0f, straight / c.reach);
            c.reach += c.half * std::sqrt(1 - sine * sine) / sine +
                       (stoneBridge(c.kind) ? 3.0f : 1.5f) * static_cast<float>(m.townUnit);
            bridges_.push_back(c);
        }
    free_ = {r_.x - kAroundMarks, r_.y - kAroundMarks, r_.w + 2 * kAroundMarks, r_.h + 2 * kAroundMarks};
    clear_.assign(static_cast<std::size_t>(free_.w) * static_cast<std::size_t>(free_.h), 1000.0f);
    for (const Line& l : lines_) {
        const PathKind kind = l.path->kind;
        if (kind != PathKind::River && kind != PathKind::Canal && kind != PathKind::Wall && !isWay(kind) &&
            !isSquare(kind))
            continue;
        if (isSquare(kind))
            spans(l.at, free_.y, free_.y + free_.h, [&](int y, float from, float to) {
                for (int x = std::max(free_.x, floorOf(from)); x <= std::min(free_.x + free_.w - 1, floorOf(to)); ++x)
                    clear_[static_cast<std::size_t>(y - free_.y) * static_cast<std::size_t>(free_.w) +
                           static_cast<std::size_t>(x - free_.x)] = -1;
            });
        constexpr float kFar = 12;
        for (std::size_t i = 0; i + 1 < l.at.size(); ++i) {
            const PathSpot &a = l.at[i], &b = l.at[i + 1];
            const float half = pathHalf(*l.path, a.along, l.whole), far = half + kFar;
            const int x0 = std::max(free_.x, floorOf(std::min(a.x, b.x) - far)),
                      x1 = std::min(free_.x + free_.w - 1, floorOf(std::max(a.x, b.x) + far)),
                      y0 = std::max(free_.y, floorOf(std::min(a.y, b.y) - far)),
                      y1 = std::min(free_.y + free_.h - 1, floorOf(std::max(a.y, b.y) + far));
            for (int y = y0; y <= y1; ++y)
                for (int x = x0; x <= x1; ++x) {
                    float& at = clear_[static_cast<std::size_t>(y - free_.y) * static_cast<std::size_t>(free_.w) +
                                       static_cast<std::size_t>(x - free_.x)];
                    at = std::min(
                        at, std::hypot(static_cast<float>(x) + 0.5f - a.x, static_cast<float>(y) + 0.5f - a.y) - half);
                }
        }
    }
    for (const Line& l : lines_) {
        if (l.path->kind != PathKind::River) continue;
        const Field f = field(l, kPastBank);
        if (f.at.empty()) continue;
        if (water_.empty()) water_.assign(static_cast<std::size_t>(r_.w) * static_cast<std::size_t>(r_.h), Water{});
        for (int y = f.y; y < f.y + f.h; ++y)
            for (int x = f.x; x < f.x + f.w; ++x) {
                const Near& n = f.of(x, y);
                if (n.dist > 1e8f) continue;
                const float px = static_cast<float>(x) + 0.5f, py = static_cast<float>(y) + 0.5f;
                // Its banks waver, more where it's wide.
                const float in = n.half - n.dist +
                                 (fbm(m_.seed + 401, px / 13, py / 13) - 0.5f) * std::min(5.0f, 0.4f + n.half * 0.7f);
                Water& w = water_[static_cast<std::size_t>(y - r_.y) * static_cast<std::size_t>(r_.w) +
                                  static_cast<std::size_t>(x - r_.x)];
                const float close = std::max(0.0f, 5 - std::abs(in - w.in)); // two rivers run into each other
                const float both = std::max(in, w.in) + close * close / 20;
                if (in > w.in) w = {in, n.half, n.along, n.side, l.path->color};
                w.in = both;
            }
    }
}

const PathArt::Water& PathArt::waterAt(float x, float y) const {
    static const Water kNone;
    if (water_.empty()) return kNone;
    const int px = floorOf(x) - r_.x, py = floorOf(y) - r_.y;
    if (px < 0 || py < 0 || px >= r_.w || py >= r_.h) return kNone;
    return water_[static_cast<std::size_t>(py) * static_cast<std::size_t>(r_.w) + static_cast<std::size_t>(px)];
}

Rgb PathArt::river(float x, float y, const Water& w) const {
    // Long streaks that go with the water.
    const float flow = noise(m_.seed + 411, w.along / 26, w.side / 2.6f);
    if (ink_) {
        const Rgb wash = mix(parchment(m_.seed, x, y), rgb(0x8fb0ae), 0.6f);
        return mix(wash, rgb(kInk), ramp(0.74f, 0.9f, flow) * ramp(2.5f, 5, w.in) * 0.45f);
    }
    const float deep = ramp(0, 7, w.in);
    const Rgb own = rgb(w.color);
    const Rgb c =
        w.color ? mix(lit(mix(own, rgb(0xffffff), 0.12f), 1.08f), own, deep) : mix(rgb(0x5f9bb0), rgb(0x33708f), deep);
    return lit(c, 1 + (flow - 0.5f) * 0.26f * ramp(0.5f, 3, w.in));
}

bool PathArt::blocks(float x, float y, float wide, float tall) const {
    if (clear_.empty()) return false;
    for (const float side : {0.0f, -wide, wide})
        for (float up = 0; up <= tall; up += 6) {
            const int px = floorOf(x + side) - free_.x, py = floorOf(y - up) - free_.y;
            if (px < 0 || py < 0 || px >= free_.w || py >= free_.h) continue;
            if (clear_[static_cast<std::size_t>(py) * static_cast<std::size_t>(free_.w) +
                       static_cast<std::size_t>(px)] < 5.5f)
                return true;
        }
    return false;
}

PathArt::Field PathArt::field(const Line& l, float reach, int below, int before) const {
    const float most = static_cast<float>(std::max(l.path->width, l.path->widthEnd)) / 2 + reach;
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    for (const PathSpot& s : l.at) {
        x0 = std::min(x0, s.x), x1 = std::max(x1, s.x);
        y0 = std::min(y0, s.y), y1 = std::max(y1, s.y);
    }
    Field f;
    const int fx0 = std::max(r_.x - before, floorOf(x0 - most)), fx1 = std::min(r_.x + r_.w, floorOf(x1 + most) + 1),
              fy0 = std::max(r_.y - before, floorOf(y0 - most) - below),
              fy1 = std::min(r_.y + r_.h + below, floorOf(y1 + most) + 1);
    if (fx0 >= fx1 || fy0 >= fy1) return f;
    f.x = fx0, f.y = fy0, f.w = fx1 - fx0, f.h = fy1 - fy0;
    f.at.assign(static_cast<std::size_t>(f.w) * static_cast<std::size_t>(f.h), Near{});
    bool found = false;
    for (std::size_t i = 0; i + 1 < l.at.size(); ++i) {
        const PathSpot &a = l.at[i], &b = l.at[i + 1];
        const float ux = b.x - a.x, uy = b.y - a.y, len = std::hypot(ux, uy);
        if (len <= 0) continue;
        const int sx0 = std::max(f.x, floorOf(std::min(a.x, b.x) - most)),
                  sx1 = std::min(f.x + f.w - 1, floorOf(std::max(a.x, b.x) + most)),
                  sy0 = std::max(f.y, floorOf(std::min(a.y, b.y) - most)),
                  sy1 = std::min(f.y + f.h - 1, floorOf(std::max(a.y, b.y) + most));
        for (int y = sy0; y <= sy1; ++y)
            for (int x = sx0; x <= sx1; ++x) {
                const float dx = static_cast<float>(x) + 0.5f - a.x, dy = static_cast<float>(y) + 0.5f - a.y;
                const float t = std::clamp((dx * ux + dy * uy) / (len * len), 0.0f, 1.0f);
                const float ex = dx - ux * t, ey = dy - uy * t, dist = std::sqrt(ex * ex + ey * ey);
                Near& n = f.at[static_cast<std::size_t>(y - f.y) * static_cast<std::size_t>(f.w) +
                               static_cast<std::size_t>(x - f.x)];
                if (dist >= n.dist) continue;
                const float along = a.along + len * t;
                n = {dist, along, ux * dy - uy * dx >= 0 ? dist : -dist, pathHalf(*l.path, along, l.whole)};
                found = true;
            }
    }
    if (!found) f.at.clear();
    return f;
}

void PathArt::regions(Canvas& out, const std::function<float(float, float)>& shore) const {
    struct Realm {
        const MapRegion* region;
        std::vector<float> dist; // over 0 inside
    };
    std::vector<Realm> all;
    const auto W = static_cast<std::size_t>(r_.w);
    for (const MapRegion& g : m_.regions) {
        const std::vector<PathSpot> line = pathCurve(g.points, true);
        if (line.size() < 4) continue;
        const float reach = static_cast<float>(g.reach) + 2;
        Realm realm{&g, std::vector<float>(W * static_cast<std::size_t>(r_.h), reach * reach)};
        for (std::size_t i = 0; i + 1 < line.size(); ++i) {
            const PathSpot &a = line[i], &b = line[i + 1];
            const float ux = b.x - a.x, uy = b.y - a.y, len = std::max(1e-6f, ux * ux + uy * uy);
            const int x0 = std::max(r_.x, floorOf(std::min(a.x, b.x) - reach)),
                      x1 = std::min(r_.x + r_.w - 1, floorOf(std::max(a.x, b.x) + reach)),
                      y0 = std::max(r_.y, floorOf(std::min(a.y, b.y) - reach)),
                      y1 = std::min(r_.y + r_.h - 1, floorOf(std::max(a.y, b.y) + reach));
            for (int y = y0; y <= y1; ++y)
                for (int x = x0; x <= x1; ++x) {
                    const float dx = static_cast<float>(x) + 0.5f - a.x, dy = static_cast<float>(y) + 0.5f - a.y;
                    const float t = std::clamp((dx * ux + dy * uy) / len, 0.0f, 1.0f);
                    const float ex = dx - ux * t, ey = dy - uy * t;
                    float& d = realm.dist[static_cast<std::size_t>(y - r_.y) * W + static_cast<std::size_t>(x - r_.x)];
                    d = std::min(d, ex * ex + ey * ey);
                }
        }
        std::vector<float> cuts;
        for (int y = 0; y < r_.h; ++y) {
            const float py = static_cast<float>(r_.y + y) + 0.5f;
            cuts.clear();
            for (std::size_t i = 0; i + 1 < line.size(); ++i)
                if (const PathSpot &a = line[i], &b = line[i + 1]; (a.y <= py) != (b.y <= py))
                    cuts.push_back(a.x + (py - a.y) / (b.y - a.y) * (b.x - a.x));
            std::sort(cuts.begin(), cuts.end());
            std::size_t passed = 0;
            for (int x = 0; x < r_.w; ++x) {
                while (passed < cuts.size() && cuts[passed] <= static_cast<float>(r_.x + x) + 0.5f) ++passed;
                float& d = realm.dist[static_cast<std::size_t>(y) * W + static_cast<std::size_t>(x)];
                d = std::sqrt(d) * (passed % 2 ? 1.0f : -1.0f);
            }
        }
        all.push_back(std::move(realm));
    }
    if (all.empty()) return;
    for (int y = 0; y < r_.h; ++y)
        for (int x = 0; x < r_.w; ++x) {
            const float px = static_cast<float>(r_.x + x) + 0.5f, py = static_cast<float>(r_.y + y) + 0.5f;
            const std::size_t i = static_cast<std::size_t>(y) * W + static_cast<std::size_t>(x);
            float coast = 1e9f;
            bool measured = false;
            // The last one is on top: inside it, nothing of the ones before shows.
            for (std::size_t k = all.size(); k-- > 0;) {
                const float d = all[k].dist[i];
                const MapRegion& g = *all[k].region;
                if (d <= -2) continue;
                if (g.onLand && !measured) {
                    coast = shore(px, py);
                    measured = true;
                }
                const float land = g.onLand ? inside(coast) : 1;
                if (land <= 0) {
                    if (d > 1) break;
                    continue;
                }
                const Rgb color = rgb(g.color);
                if (d > 0) {
                    const float in = g.onLand ? std::min(d, coast) : d;
                    const float fade = std::max(0.0f, 1 - in / static_cast<float>(g.reach));
                    const float grain = 0.86f + 0.28f * fbm(m_.seed + 421, px / 9, py / 9);
                    // Over a river it's only a hint, and at its mouth nothing.
                    const float wet = 1 - inside(waterAt(px, py).in) * (1 - 0.35f * ramp(20, 60, coast));
                    put(out, x, y, color, fade * fade * static_cast<float>(g.strength) * grain * wet * land);
                }
                put(out, x, y, lit(color, 0.55f), stroke(d, 1.1f) * 0.85f * land);
                if (d > 1) break;
            }
        }
}

void PathArt::road(Canvas& out, const Line& l, const Field& f, bool edges) const {
    const PathKind kind = l.path->kind;
    const bool main = kind == PathKind::MainRoad;
    for (int y = f.y; y < f.y + f.h; ++y)
        for (int x = f.x; x < f.x + f.w; ++x) {
            const Near& n = f.of(x, y);
            if (n.dist > n.half + 5) continue;
            const float px = static_cast<float>(x) + 0.5f, py = static_cast<float>(y) + 0.5f;
            const float uneven = (noise(m_.seed + 431, px / 5, py / 5) - 0.5f) * (main ? 0.9f : 1.9f);
            const float in = n.half - n.dist + uneven;
            const int cx = x - r_.x, cy = y - r_.y;
            if (edges) {
                if (ink_) {
                    // A trade road has two lines; a cart road has one of them in dashes.
                    const bool gap = !main && n.side > 0 && wrap(n.along, 11) > 6.5f;
                    if (!gap) put(out, cx, cy, rgb(kInk), inside(in + 0.9f) * 0.92f);
                } else {
                    put(out, cx, cy, rgb(main ? 0x3d2f20 : 0x4a3620), inside(in + 1.1f) * (main ? 0.85f : 0.55f));
                }
                continue;
            }
            if (ink_) {
                put(out, cx, cy, mix(parchment(m_.seed, px, py), rgb(main ? 0xe9d3a0 : 0xdcc79b), 0.75f),
                    inside(in - 0.5f));
                continue;
            }
            const float grain = noise(m_.seed + 433, px / 2.2f, py / 2.2f) - 0.5f;
            Rgb c;
            if (main) { // pale paving, worn in the middle
                const Cells stone = cells(m_.seed + 435, px / 3.4f, py / 3.4f);
                const Rgb own = l.path->color ? rgb(l.path->color) : rgb(0xe0cda4),
                          side = l.path->color ? lit(own, 0.88f) : rgb(0xcdb68c);
                c = lit(mix(side, own, ramp(0, n.half, in)), 1 + (unitOf(stone.id) - 0.5f) * 0.16f);
                c = lit(c, 1 - 0.14f * (1 - ramp(0.02f, 0.2f, stone.edge)));
            } else { // two ruts in the dirt
                const float rut = std::abs(n.dist - n.half * 0.5f);
                const Rgb own = l.path->color ? rgb(l.path->color) : rgb(0xb08d5c),
                          worn = l.path->color ? lit(own, 0.78f) : rgb(0x8d6b41);
                c = lit(mix(own, worn, 1 - ramp(0.3f, 1.3f, rut)), 1 + grain * 0.2f);
            }
            put(out, cx, cy, c, inside(in));
        }
}

void PathArt::spans(const std::vector<PathSpot>& line, int top, int bottom,
                    const std::function<void(int, float, float)>& each) {
    std::vector<float> cuts;
    for (int y = top; y < bottom; ++y) {
        const float py = static_cast<float>(y) + 0.5f;
        cuts.clear();
        for (std::size_t i = 0; i + 1 < line.size(); ++i)
            if (const PathSpot &a = line[i], &b = line[i + 1]; (a.y <= py) != (b.y <= py))
                cuts.push_back(a.x + (py - a.y) / (b.y - a.y) * (b.x - a.x));
        std::sort(cuts.begin(), cuts.end());
        for (std::size_t i = 0; i + 1 < cuts.size(); i += 2) each(y, cuts[i], cuts[i + 1]);
    }
}

PathArt::Floor PathArt::floorOfKinds(std::initializer_list<PathKind> kinds) const {
    Floor f;
    const auto W = static_cast<std::size_t>(r_.w);
    for (const Line& l : lines_) {
        if (std::find(kinds.begin(), kinds.end(), l.path->kind) == kinds.end()) continue;
        const bool square = isSquare(l.path->kind);
        constexpr float kDeep = 60; // a square's middle needs no measuring
        const Field near = field(l, square ? kDeep : 14);
        std::vector<bool> within;
        if (square) {
            within.assign(W * static_cast<std::size_t>(r_.h), false);
            bool any = false;
            spans(l.at, r_.y, r_.y + r_.h, [&](int y, float from, float to) {
                for (int x = std::max(r_.x, static_cast<int>(std::ceil(from - 0.5f)));
                     x < std::min(r_.x + r_.w, static_cast<int>(std::ceil(to - 0.5f))); ++x) {
                    within[static_cast<std::size_t>(y - r_.y) * W + static_cast<std::size_t>(x - r_.x)] = true;
                    any = true;
                }
            });
            if (!any && near.at.empty()) continue;
        } else if (near.at.empty()) {
            continue;
        }
        if (f.in.empty()) {
            f.in.assign(W * static_cast<std::size_t>(r_.h), -99.0f);
            f.along = f.in;
            f.flags.assign(f.in.size(), false);
        }
        for (int y = r_.y; y < r_.y + r_.h; ++y)
            for (int x = r_.x; x < r_.x + r_.w; ++x) {
                const std::size_t i = static_cast<std::size_t>(y - r_.y) * W + static_cast<std::size_t>(x - r_.x);
                const bool measured = !near.at.empty() && x >= near.x && y >= near.y && x < near.x + near.w &&
                                      y < near.y + near.h && near.of(x, y).dist < 1e8f;
                float in, along = 0;
                bool past = false; // around its end: what it runs into has its far edge there, which stays straight
                if (measured) {
                    const Near& n = near.of(x, y);
                    along = n.along;
                    past = !square && (along <= 0 || along >= l.whole);
                    in = square ? (within[i] ? n.dist : -n.dist) : n.half - n.dist;
                } else if (square && within[i]) {
                    in = kDeep;
                } else {
                    continue;
                }
                const float close =
                    past ? 0 : std::max(0.0f, 16 - std::abs(in - f.in[i])); // rounds the corners between two
                const float both = std::max(in, f.in[i]) + close * close / 64;
                if (in > f.in[i]) f.along[i] = along;
                f.in[i] = both;
                if (l.path->kind == PathKind::FlagstoneSquare && in > 0) f.flags[i] = true;
            }
    }
    return f;
}

void PathArt::canals(Canvas& out, const Floor& f, const std::function<float(float, float)>& shore) const {
    if (f.in.empty()) return;
    const float edge = canalEdge(m_.townUnit);
    const Rgb line = rgb(ink_ ? kInk : 0x2c2a22);
    for (int y = 0; y < r_.h; ++y)
        for (int x = 0; x < r_.w; ++x) {
            const std::size_t i =
                static_cast<std::size_t>(y) * static_cast<std::size_t>(r_.w) + static_cast<std::size_t>(x);
            const float px = static_cast<float>(r_.x + x) + 0.5f, py = static_cast<float>(r_.y + y) + 0.5f;
            const float in = f.in[i] + (noise(m_.seed + 451, px / 6, py / 6) - 0.5f) * 1.2f;
            if (in < -2) continue;
            if (waterAt(px, py).in > 1.5f || shore(px, py) < -1.5f) continue; // open where it runs into other water
            put(out, x, y, line, inside(in + 1.2f) * 0.85f);
            const float wet = in - edge;
            Rgb c;
            if (wet < 0) {
                const bool joint = wrap(f.along[i], edge * 2.6f) < 1;
                const float tone = 0.94f + 0.12f * noise(m_.seed + 453, f.along[i] / (edge * 2.6f), 0);
                c = ink_ ? mix(rgb(0xf0e4c2), line, joint ? 0.35f : 0.0f) : lit(rgb(0xc9bb9f), joint ? 0.72f : tone);
            } else {
                const float flow =
                    noise(m_.seed + 455, px / 17, py / 5) * 0.6f + noise(m_.seed + 456, px / 6, py / 2.4f) * 0.4f;
                if (ink_) {
                    c = mix(parchment(m_.seed, px, py), rgb(0x8fb0ae), 0.6f);
                    c = mix(c, line, ramp(0.66f, 0.8f, flow) * ramp(3, 6, wet) * 0.4f);
                } else {
                    c = lit(mix(rgb(0x2f6a83), rgb(0x4b8ba3), ramp(0, 9, wet)), 1 + (flow - 0.5f) * 0.3f);
                }
            }
            if (m_.weather != Weather::Plain)
                c = wet < 0 ? weathered(m_, px, py, c, 0.85f)
                            : waterIn(m_, px, py, c, wet, static_cast<float>(m_.townUnit));
            c = mix(c, line, stroke(wet, 0.8f) * 0.8f);
            put(out, x, y, c, inside(in));
        }
}

bool PathArt::overWater(const Floor& canals, float x, float y) const {
    for (const Crossing& c : bridges_) {
        const float dx = x - c.x, dy = y - c.y;
        if (std::abs(dx * c.dx + dy * c.dy) > c.reach || std::abs(dy * c.dx - dx * c.dy) > c.half + 8) continue;
        if (waterAt(x, y).in > 0) return true;
        const std::size_t i = static_cast<std::size_t>(floorOf(y) - r_.y) * static_cast<std::size_t>(r_.w) +
                              static_cast<std::size_t>(floorOf(x) - r_.x);
        if (!canals.in.empty() && canals.in[i] > 0) return true;
    }
    return false;
}

void PathArt::bridge(Canvas& out, const Crossing& c) const {
    const auto unit = static_cast<float>(m_.townUnit);
    const float far = std::hypot(c.reach, c.half) + stamps::kBridgeRoom * unit;
    if (c.x + far < static_cast<float>(r_.x) || c.x - far > static_cast<float>(r_.x + r_.w) ||
        c.y + far < static_cast<float>(r_.y) || c.y - far > static_cast<float>(r_.y + r_.h))
        return;
    stamps::StreetBridge b;
    b.dx = c.dx, b.dy = c.dy, b.reach = c.reach / unit, b.half = c.half / unit;
    b.stone = stoneBridge(c.kind);
    b.above = m_.above, b.parchment = ink_, b.weather = m_.weather;
    const auto p = stamps::drawStreetBridge(b, unit);
    // On whole pixels, so that every piece of the map shows the same.
    const int left = floorOf(c.x + p.left * unit + 0.5f), top = floorOf(c.y + p.top * unit + 0.5f);
    for (int y = std::max(top, r_.y); y < std::min(top + p.h, r_.y + r_.h); ++y)
        for (int x = std::max(left, r_.x); x < std::min(left + p.w, r_.x + r_.w); ++x) {
            const std::uint8_t* q = &p.rgba[(static_cast<std::size_t>(y - top) * static_cast<std::size_t>(p.w) +
                                             static_cast<std::size_t>(x - left)) *
                                            4];
            if (q[3])
                put(out, x - r_.x, y - r_.y,
                    Rgb{static_cast<float>(q[0]), static_cast<float>(q[1]), static_cast<float>(q[2])},
                    static_cast<float>(q[3]) / 255);
        }
}

void PathArt::streets(Canvas& out, const Floor& canals) const {
    const Floor dirt = floorOfKinds({PathKind::DirtStreet}), alleys = floorOfKinds({PathKind::Alley}),
                paved = floorOfKinds({PathKind::PavedStreet, PathKind::CobbleSquare, PathKind::FlagstoneSquare});
    const float size = cobbleSize(m_.townUnit), curb = size * 0.62f;
    const Rgb line = rgb(ink_ ? kInk : 0x3a2f22);
    for (int y = 0; y < r_.h; ++y)
        for (int x = 0; x < r_.w; ++x) {
            const std::size_t i =
                static_cast<std::size_t>(y) * static_cast<std::size_t>(r_.w) + static_cast<std::size_t>(x);
            const float px = static_cast<float>(r_.x + x) + 0.5f, py = static_cast<float>(r_.y + y) + 0.5f;
            if (overWater(canals, px, py)) continue;   // a bridge goes there
            if (!dirt.in.empty() && dirt.in[i] > -6) { // its edges run out into the grass
                const float in = dirt.in[i] + (fbm(m_.seed + 461, px / 9, py / 9) - 0.5f) * 7;
                Rgb c = beatenEarth(ink_, m_.seed, px, py);
                if (m_.weather != Weather::Plain) c = weathered(m_, px, py, c, 0.62f - 0.3f * ramp(2, 14, in));
                put(out, x, y, c, ramp(-2.5f, 2, in));
                if (ink_) {
                    const bool gap = noise(m_.seed + 463, px / 10, py / 10) < 0.42f;
                    if (!gap) put(out, x, y, line, stroke(in, 0.7f) * 0.8f);
                } else {
                    put(out, x, y, rgb(0x5d4528), stroke(in - 0.5f, 1.6f) * 0.28f);
                }
            }
            if (!alleys.in.empty() && alleys.in[i] > -3) {
                const float in = alleys.in[i] + (noise(m_.seed + 465, px / 7, py / 7) - 0.5f) * 1.8f;
                put(out, x, y, line, inside(in + 0.9f) * (ink_ ? 0.7f : 0.5f));
                const float worn = fbm(m_.seed + 467, px / 11, py / 11);
                const Cells stone = cells(m_.seed + 469, px / (size * 1.5f), py / (size * 1.5f));
                const bool slab = unitOf(stone.id >> 5) > 0.72f && stone.edge > 0.16f;
                Rgb c = ink_ ? mix(parchment(m_.seed, px, py), rgb(0xcdb68a), 0.6f)
                             : lit(mix(rgb(0x93836a), rgb(0xa8987c), worn), slab ? 1.1f : 1.0f);
                if (ink_ && unitOf(stone.id >> 5) > 0.72f)
                    c = mix(c, line, stroke((stone.edge - 0.16f) * size, 0.5f) * 0.4f);
                if (m_.weather != Weather::Plain) c = weathered(m_, px, py, c, 0.55f);
                put(out, x, y, c, inside(in));
            }
            if (paved.in.empty() || paved.in[i] < -3) continue;
            const float in = paved.in[i] + (noise(m_.seed + 471, px / 9, py / 9) - 0.5f) * 1.4f;
            put(out, x, y, line, inside(in + 1.1f) * 0.85f);
            Rgb c;
            if (in < curb) {
                const float block = wrap(paved.along[i], size * 2.1f);
                c = ink_ ? rgb(0xf2e7c8)
                         : lit(rgb(0xcfc3aa), 0.95f + 0.1f * noise(m_.seed + 473, paved.along[i] / (size * 2.1f), 0));
                if (block < 0.9f) c = mix(c, line, 0.4f);
            } else {
                c = paved.flags[i] ? flagstones(ink_, m_.seed, px, py, size) : cobbles(ink_, m_.seed, px, py, size);
                if (!ink_) c = lit(c, 0.86f + 0.16f * ramp(curb, curb + size * 2, in)); // dirt gathers at its edges
            }
            c = mix(c, line, stroke(in - curb, 0.5f) * (ink_ ? 0.6f : 0.45f));
            if (m_.weather != Weather::Plain)
                c = weathered(m_, px, py, c, in < curb ? 0.9f : 0.7f - 0.42f * ramp(curb, curb + size * 4, in));
            put(out, x, y, c, inside(in));
        }
}

void PathArt::crossing(Canvas& out, const Crossing& c) const {
    const bool ford = c.kind == PathKind::Trail, stone = stoneBridge(c.kind);
    const float reach = std::max(6.0f, c.reach + (ford ? 1.0f : 5.0f)), half = c.half + (ford ? 7.0f : 2.6f);
    const float far = std::hypot(reach, half) + 6;
    const int x0 = std::max(r_.x, floorOf(c.x - far)), x1 = std::min(r_.x + r_.w - 1, floorOf(c.x + far)),
              y0 = std::max(r_.y, floorOf(c.y - far)), y1 = std::min(r_.y + r_.h - 1, floorOf(c.y + far));
    const float big = m_.townUnit > 0 && !ford ? std::max(1.0f, c.half / 9) : 1; // a city's bridges are drawn larger
    // How far inside a bridge that is a little wider at its ends.
    const auto in = [&](float a, float b) {
        const float flare = 2.2f * ramp(reach - 6, reach, std::abs(a));
        return std::min(reach - std::abs(a), half + flare - std::abs(b));
    };
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) {
            const float dx = static_cast<float>(x) + 0.5f - c.x, dy = static_cast<float>(y) + 0.5f - c.y;
            const float a = dx * c.dx + dy * c.dy, b = dy * c.dx - dx * c.dy;
            const int cx = x - r_.x, cy = y - r_.y;
            if (ford) { // stones to step on
                if (std::abs(a) > reach) continue;
                constexpr float kGap = 7.5f;
                if (const float wet = waterAt(dx + c.x, dy + c.y).in; wet > 0) // the water is shallow there
                    put(out, cx, cy, rgb(ink_ ? 0xd6dcc4 : 0xa9cfc9),
                        ramp(8, 4, std::abs(b)) * ramp(0, 1.5f, wet) * 0.6f);
                const float at = std::round(a / kGap) * kGap;
                const std::uint32_t h = hashOf(m_.seed + 441, static_cast<int>(at + c.x), static_cast<int>(c.y));
                const float ox = a - at, oy = b - (unitOf(h) - 0.5f) * 3;
                const float r = 2.7f + unitOf(h >> 8) * 0.8f - std::sqrt(ox * ox + oy * oy * 1.3f);
                put(out, cx, cy, ink_ ? rgb(kInk) : rgb(0x2b3a3c), inside(r + 1) * 0.85f);
                put(out, cx, cy, ink_ ? rgb(0xeadfbd) : lit(rgb(0xbdb7a6), 1 - 0.05f * (dx + dy) / 3), inside(r));
                continue;
            }
            const float d = in(a, b);
            if (!ink_ && d < 1) { // its shadow falls to the lower right
                const float sx = dx - 2.5f, sy = dy - 3.2f;
                put(out, cx, cy, rgb(0x16232a), inside(in(sx * c.dx + sy * c.dy, sy * c.dx - sx * c.dy)) * 0.42f);
            }
            put(out, cx, cy, rgb(ink_ ? kInk : 0x2e2319), inside(d + 1.1f) * 0.95f);
            const bool rail = half + 2.2f * ramp(reach - 6, reach, std::abs(a)) - std::abs(b) < 2 * big;
            const float gap = (stone ? 4.6f : 3.2f) * big,
                        joint =
                            std::abs(wrap(a + (big > 1 ? (noise(m_.seed + 485, a / 9, b / 9) - 0.5f) * 1.6f : 0), gap) -
                                     gap / 2);
            Rgb color;
            if (ink_)
                color = mix(rgb(0xeadcb4), rgb(kInk), !rail && joint < 0.55f ? 0.55f : 0.0f);
            else if (rail)
                color = lit(rgb(stone ? 0xd9d1bf : 0x7a5632), b * c.dx < 0 ? 1.06f : 0.86f);
            else
                color = lit(rgb(stone ? 0xb3a88f : 0xa77d4e), joint < 0.55f ? 0.72f : 1.0f);
            if (big > 1 && stone && !rail) color = cobbles(ink_, m_.seed, dx + c.x, dy + c.y, cobbleSize(m_.townUnit));
            if (big > 1 && !stone && !rail && !ink_)
                color = lit(color, 0.9f + 0.2f * unitOf(hashOf(m_.seed + 486, floorOf(a / gap), 0)));
            const float step = std::abs(half + 2.2f * ramp(reach - 6, reach, std::abs(a)) - std::abs(b) - 2 * big);
            color = mix(color, rgb(ink_ ? kInk : 0x3a2c1e), std::clamp(1 - step, 0.0f, 1.0f) * 0.6f);
            put(out, cx, cy, color, inside(d));
        }
}

// Trails, borders and sea routes: rounded dashes or dots.
void PathArt::dashes(Canvas& out, const Line& l) const {
    const PathKind kind = l.path->kind;
    const float half = static_cast<float>(l.path->width) / 2;
    float dash = 0, gap = half * 4.2f; // from one dot to the next
    if (kind == PathKind::DashedBorder) dash = half * 4.6f, gap = half * 9.4f;
    if (kind == PathKind::SeaRoute) dash = half * 5, gap = half * 11;
    const Field f = field(l, 4);
    if (f.at.empty()) return;
    const float whole = gap / 2 + std::floor(std::max(0.0f, l.whole - gap) / gap) * gap; // never half a dash at the end
    Rgb color = rgb(l.path->color), around = rgb(0x1f1812);
    float under = 0.6f;
    if (kind == PathKind::Trail) {
        color = ink_ ? rgb(kInk) : l.path->color ? rgb(l.path->color) : rgb(0xf0dfb4);
        around = ink_ ? rgb(0xeadcb4) : rgb(0x3a2a18);
        under = ink_ ? 0.45f : 0.8f;
    } else if (kind == PathKind::SeaRoute) {
        color = ink_ ? rgb(kInk) : color;
        around = rgb(0x173546);
        under = ink_ ? 0 : 0.45f;
    } else if (ink_) {
        color = mix(color, rgb(kInk), 0.22f);
        around = rgb(0xeadcb4);
        under = 0.6f;
    }
    for (int y = f.y; y < f.y + f.h; ++y)
        for (int x = f.x; x < f.x + f.w; ++x) {
            const Near& n = f.of(x, y);
            if (n.dist > half + 3) continue;
            // From the nearest dash's middle; past the ends the distance goes on around them.
            const float at = gap / 2 + std::round((n.along - gap / 2) / gap) * gap;
            const float past = std::max(0.0f, std::abs(n.along - std::clamp(at, gap / 2, whole)) - dash / 2);
            const float in = half - std::sqrt(n.dist * n.dist + past * past);
            put(out, x - r_.x, y - r_.y, around, inside(in + 1.2f) * under);
            put(out, x - r_.x, y - r_.y, color, inside(in) * (kind == PathKind::SeaRoute ? 0.85f : 1.0f));
        }
}

// Snow on top of a wall or a tower, thinner in a few places.
Rgb PathArt::snowed(Rgb c, float x, float y, float much) const {
    if (m_.weather != Weather::Winter) return c;
    const float size = std::max(3.0f, static_cast<float>(m_.townUnit) * 2.6f);
    const float lies = ramp(0.24f, 0.44f, fbm(m_.seed + 651, x / size, y / size));
    return mix(c, rgb(ink_ ? 0xf6f1e2 : 0xf1f5f8), lies * much * 0.92f);
}

// A wall seen a little from above, like the stamps: what a pixel shows is the nearest part of it, from its walk at the
// top down its face.
void PathArt::wall(Canvas& out, const Line& l, const std::vector<Crossing>& gates) const {
    const float half = static_cast<float>(l.path->width) / 2, tall = m_.above ? 0.0f : half * 3.6f;
    const int high = static_cast<int>(tall) + 2;
    const Field f = field(l, 3, high, 3);
    // How near the wall is at each pixel: where on the ground it stands, down the map. The towers need it.
    std::vector<float> front(static_cast<std::size_t>(r_.w) * static_cast<std::size_t>(r_.h), -1e9f);
    const bool town = m_.townUnit > 0;
    const float block = std::clamp(static_cast<float>(m_.townUnit) * 1.9f, 4.0f, 9.0f);
    if (!f.at.empty()) {
        const auto at = [&](int x, float y) -> const Near* {
            const int py = floorOf(y);
            return py < f.y || py >= f.y + f.h ? nullptr : &f.of(x, py);
        };
        const Rgb line = rgb(ink_ ? kInk : 0x2c241b);
        for (int y = std::max(r_.y, f.y - high); y < std::min(r_.y + r_.h, f.y + f.h); ++y)
            for (int x = std::max(r_.x, f.x); x < f.x + f.w; ++x) {
                const auto py = static_cast<float>(y);
                const int cx = x - r_.x, cy = y - r_.y;
                const Near* top = at(x, py + tall);
                const float onTop = top ? half - top->dist : -9;
                float face = -9, height = 0; // the foot nearest to the eye
                const Near* hit = nullptr;
                for (float z = tall; z >= 0; z -= 1) {
                    const Near* n = at(x, py + z);
                    if (!n || half - n->dist <= face) continue;
                    face = half - n->dist;
                    if (!hit || half - hit->dist < 0) hit = n, height = z;
                }
                if (face < -1.5f || !hit) continue;
                if (!ink_) // its shadow on the ground
                    if (const Near* g = at(x - 3 < f.x ? x : x - 3, py - 2); g && face < 0)
                        put(out, cx, cy, rgb(0x1d1a12), inside(half + 1 - g->dist) * 0.35f);
                put(out, cx, cy, line, inside(face + 1.1f) * 0.95f);
                if (face > -0.5f)
                    front[static_cast<std::size_t>(cy) * static_cast<std::size_t>(r_.w) +
                          static_cast<std::size_t>(cx)] = py + 0.5f + (onTop > -0.5f ? tall : height);
                if (onTop > -0.5f) {
                    // Battlements along both sides of the walk.
                    const float rim = town ? half * 0.4f : half * 0.55f, each = town ? half * 1.15f : half * 2.1f,
                                from_ = wrap(top->along, each);
                    const bool edge = onTop < rim, stands = from_ < (town ? each * 0.6f : half * 1.25f);
                    Rgb c = ink_ ? rgb(edge && !stands ? 0xcdb98c : 0xf0e4c2)
                                 : lit(rgb(edge ? (stands ? 0xddd5c3 : 0x8e8674) : 0xb5ac99),
                                       top->side < 0 ? 1.03f : 0.97f);
                    if (town) {
                        const Laid s = laid(m_.seed, top->along, top->side + 400, block);
                        if (!edge) c = mix(lit(c, ink_ ? 1.0f : s.tone), line, s.joint * (ink_ ? 0.22f : 0.3f));
                        c = snowed(c, static_cast<float>(x), py, edge && !stands ? 0.55f : 1.0f);
                        c = mix(c, line, std::clamp(1.2f - std::abs(onTop - rim), 0.0f, 1.0f) * 0.6f);
                        if (edge)
                            c = mix(c, line,
                                    std::clamp(1.1f - std::min(from_, std::abs(from_ - each * 0.6f)), 0.0f, 1.0f) *
                                        0.7f);
                        if (!ink_) c = lit(c, 0.9f + 0.2f * fbm(m_.seed + 487, static_cast<float>(x) / 14, py / 14));
                    }
                    c = mix(c, line, stroke(onTop, 0.6f) * 0.85f);
                    put(out, cx, cy, c, inside(face));
                } else {
                    const float course = half * 0.85f, row = std::floor(height / course);
                    const float brick = wrap(hit->along + (wrap(row, 2) < 1 ? 0 : half), half * 2);
                    const bool joint = wrap(height, course) < 1 || brick < 1;
                    const float shade = 0.72f + 0.2f * height / std::max(1.0f, tall);
                    Rgb c = ink_ ? mix(rgb(0xdfcda0), line, joint ? 0.3f : 0.04f)
                                 : lit(rgb(0xa39a88), shade * (joint ? 0.82f : 1.0f));
                    if (town) {
                        const Laid s = laid(m_.seed, hit->along, height, block);
                        const float grime = fbm(m_.seed + 487, static_cast<float>(x) / 14, py / 14);
                        c = ink_ ? mix(rgb(0xe3d2a6), line, 0.04f + s.joint * 0.32f)
                                 : mix(lit(rgb(0xb3a78f), shade * s.tone * (0.86f + 0.28f * grime)), line,
                                       s.joint * 0.42f);
                    }
                    if (top && onTop > -1.8f) c = mix(c, line, 0.55f);
                    // Where a road goes through, an arch with the dark behind it.
                    for (const Crossing& g : gates) {
                        const float wide = g.half + 2, side = std::abs(hit->along - g.along);
                        const float arch = tall * 0.45f + std::sqrt(std::max(0.0f, wide * wide - side * side)) * 0.7f;
                        if (side > wide + 1.4f || height > arch + 1.4f) continue;
                        const bool open = side < wide && height < arch;
                        c = open ? mix(rgb(ink_ ? 0x5a4632 : 0x1b1510), rgb(ink_ ? 0xd9c497 : 0x8a7350),
                                       ramp(arch * 0.55f, 0, height) * 0.8f)
                                 : mix(c, line, 0.8f);
                    }
                    put(out, cx, cy, c, inside(face));
                }
            }
    }
    // Towers at the ends and in even steps between; a gate has one on each side, instead of those too near.
    const float apart = half * 24, thick = half * 2;
    const int steps = std::max(1, static_cast<int>(std::lround(l.whole / apart)));
    const bool ring = std::hypot(l.at.front().x - l.at.back().x, l.at.front().y - l.at.back().y) < 1;
    const auto away = [&](float a, float b) { // along the wall
        const float d = std::abs(a - b);
        return ring ? std::min(d, l.whole - d) : d;
    };
    struct Tower {
        float along;
        bool gate;
        PathSpot at{};
    };
    std::vector<Tower> towers;
    for (int i = 0; i < steps + (ring ? 0 : 1); ++i) {
        const float want = l.whole * static_cast<float>(i) / static_cast<float>(steps);
        if (std::none_of(gates.begin(), gates.end(),
                         [&](const Crossing& g) { return away(g.along, want) < g.half + thick * 3.6f; }))
            towers.push_back({want, false});
    }
    for (const Crossing& g : gates)
        for (const float side : {-1.0f, 1.0f}) {
            const float want = g.along + side * (g.half + 2 + thick * 0.72f);
            const float at = ring ? wrap(want, l.whole) : std::clamp(want, 0.0f, l.whole);
            // Two gates beside each other share one.
            if (std::none_of(towers.begin(), towers.end(),
                             [&](const Tower& t) { return away(t.along, at) < thick * 1.5f; }))
                towers.push_back({at, true});
        }
    for (Tower& t : towers) {
        const auto near = [&](const PathSpot& s) { return std::abs(s.along - t.along); };
        t.at = *std::min_element(l.at.begin(), l.at.end(),
                                 [&](const PathSpot& a, const PathSpot& b) { return near(a) < near(b); });
    }
    std::stable_sort(towers.begin(), towers.end(), [](const Tower& a, const Tower& b) { return a.at.y < b.at.y; });
    for (const Tower& t : towers) {
        // Their feet stand out in front of the wall, on both sides of it.
        const float r = half * (t.gate ? 1.65f : 2);
        const float forward = m_.above ? 0 : std::max(0.0f, half * 1.4f - r * 0.55f);
        tower(out, front, t.at.x, t.at.y + forward, r, m_.above ? 0 : half * (t.gate ? 5.6f : 6.4f) + forward,
              static_cast<std::uint32_t>(t.along));
    }
}

void PathArt::tower(Canvas& out, const std::vector<float>& front, float x, float y, float r, float tall,
                    std::uint32_t salt) const {
    const float flat = m_.above ? 1.0f : 0.55f; // how round its top looks from here
    const float rim = r * 1.18f, crown = m_.above ? 0.0f : r * 0.75f, ry = m_.above ? rim : r * flat;
    const Rgb line = rgb(ink_ ? kInk : 0x2c241b);
    const int x0 = std::max(r_.x, floorOf(x - rim - 3)), x1 = std::min(r_.x + r_.w - 1, floorOf(x + rim + 4)),
              y0 = std::max(r_.y, floorOf(y - tall - rim - 3)), y1 = std::min(r_.y + r_.h - 1, floorOf(y + ry + 3));
    // An upright cylinder's outline: straight sides, round at both ends.
    const auto body = [&](float dx, float dy, float wide, float low, float high) {
        const float over = std::sqrt(std::max(0.0f, 1 - dx * dx / (wide * wide))) * wide * flat;
        return std::min({wide - std::abs(dx), over - low - dy, dy + high + over});
    };
    for (int py = y0; py <= y1; ++py)
        for (int px = x0; px <= x1; ++px) {
            const float dx = static_cast<float>(px) + 0.5f - x, dy = static_cast<float>(py) + 0.5f - y;
            const int cx = px - r_.x, cy = py - r_.y;
            const float low = body(dx, dy, r, 0, tall - crown), up = body(dx, dy, rim, tall - crown, tall);
            const float in = std::max(low, up);
            // The wall runs into its side: what's nearer hides the tower, down to the ground.
            const float wide = up >= low ? rim : r;
            const float own = std::min(static_cast<float>(py) + 0.5f + tall,
                                       y + std::sqrt(std::max(0.0f, 1 - dx * dx / (wide * wide))) * wide * flat);
            if (const float ahead = front[static_cast<std::size_t>(cy) * static_cast<std::size_t>(r_.w) +
                                          static_cast<std::size_t>(cx)] -
                                    own;
                !m_.above && ahead > 0) {
                const float solid = inside(in);
                put(out, cx, cy, line, solid * ramp(r * 0.8f, 0, ahead) * 0.28f); // its shade on the wall
                put(out, cx, cy, line, solid * std::clamp(1.7f - ahead, 0.0f, 1.0f) * 0.8f);
                continue;
            }
            put(out, cx, cy, line, inside(in + 1.1f) * 0.95f);
            if (in < -0.5f) continue;
            const float round = 0.62f + 0.42f * std::sqrt(std::max(0.0f, 1 - std::pow(dx / r + 0.35f, 2.0f) * 0.6f));
            Rgb c;
            const float tx = dx / rim, ty = (dy + tall) / (rim * flat), lid = 1 - std::sqrt(tx * tx + ty * ty);
            if (up > -0.5f && lid > 0) { // the platform, with battlements around it
                const float turn = std::atan2(ty, tx) / 6.28318f * 8 + unitOf(salt * 7919u);
                const bool edge = lid < 0.3f, block = wrap(turn, 1) < 0.58f;
                c = ink_ ? rgb(edge && !block ? 0xcdb98c : 0xf0e4c2)
                         : rgb(edge ? (block ? 0xe2dac8 : 0x8e8674) : 0xaaa18e);
                c = mix(c, line, stroke(lid * rim * flat, 0.7f) * 0.8f);
                if (!edge) c = mix(c, line, std::clamp(1 - (lid - 0.3f) * rim * flat, 0.0f, 1.0f) * 0.5f);
                if (m_.townUnit > 0) {
                    const float size = std::clamp(static_cast<float>(m_.townUnit) * 1.9f, 4.0f, 9.0f);
                    const Laid s = laid(m_.seed + salt % 97, dx + 300, (dy + tall) / flat + 300, size);
                    if (!edge) c = mix(lit(c, ink_ ? 1.0f : s.tone), line, s.joint * (ink_ ? 0.22f : 0.3f));
                    c = snowed(c, static_cast<float>(px), static_cast<float>(py), edge && !block ? 0.55f : 1.0f);
                    const float at = wrap(turn, 1), apart = 6.28318f / 8 * rim * (1 - lid);
                    if (edge)
                        c = mix(c, line,
                                std::clamp(1.1f - std::min({at, 1 - at, std::abs(at - 0.58f)}) * apart, 0.0f, 1.0f) *
                                    0.7f);
                    if (!ink_)
                        c = lit(c, 0.9f + 0.2f * fbm(m_.seed + 487, static_cast<float>(px) / 14,
                                                     static_cast<float>(py) / 14));
                }
            } else {
                const bool head = up > -0.5f;
                c = ink_ ? mix(rgb(0xe6d6ab), rgb(kInk), ramp(0.1f, 0.95f, dx / r) * 0.3f)
                         : lit(rgb(head ? 0xc9c0ad : 0xb0a795), round);
                const float rows = wrap(dy + 100, 4.2f);
                if (m_.townUnit > 0) {
                    const float size = std::clamp(static_cast<float>(m_.townUnit) * 1.9f, 4.0f, 9.0f),
                                turned = dx / rim;
                    const Laid s = laid(m_.seed + salt % 97, std::asin(std::clamp(turned, -1.0f, 1.0f)) * rim + 300,
                                        400 - dy + flat * rim * std::sqrt(std::max(0.0f, 1 - turned * turned)), size);
                    const float grime = fbm(m_.seed + 487, static_cast<float>(px) / 14, static_cast<float>(py) / 14);
                    c = mix(ink_ ? c : lit(c, s.tone * (0.88f + 0.24f * grime)), line, s.joint * (ink_ ? 0.28f : 0.4f));
                    if (!head && std::abs(dx + r * 0.1f) < size * 0.28f && std::abs(dy + tall * 0.2f) < size) c = line;
                } else {
                    if (!head && rows < 1) c = mix(c, line, 0.22f);
                    if (!head && std::abs(dx + r * 0.1f) < 0.9f && std::abs(dy + tall * 0.2f) < 2.6f) c = line;
                }
                if (!head && low > up) c = mix(c, line, std::clamp(1 - std::abs(up + 1), 0.0f, 1.0f) * 0.7f);
            }
            put(out, cx, cy, c, inside(in));
        }
}

void PathArt::draw(Canvas& out, const std::function<float(float, float)>& shore) const {
    if (!any_) return;
    regions(out, shore);
    const Floor water = floorOfKinds({PathKind::Canal});
    canals(out, water, shore);
    // All edges before all of the roads, so that roads run into each other.
    std::vector<std::pair<const Line*, Field>> roads;
    for (const PathKind kind : {PathKind::DirtRoad, PathKind::MainRoad})
        for (const Line& l : lines_)
            if (l.path->kind == kind)
                if (Field f = field(l, 5); !f.at.empty()) roads.emplace_back(&l, std::move(f));
    const auto dashed = [&](PathKind kind) {
        for (const Line& l : lines_)
            if (l.path->kind == kind) dashes(out, l);
    };
    dashed(PathKind::Trail);
    for (const bool edges : {true, false})
        for (const auto& [l, f] : roads) road(out, *l, f, edges);
    streets(out, water);
    const auto all = crossings(m_.paths);
    for (const Crossing& c : all)
        if (!c.gate && !c.off && m_.townUnit <= 0) crossing(out, c);
    for (const Crossing& c : bridges_) bridge(out, c);
    dashed(PathKind::SeaRoute);
    dashed(PathKind::DashedBorder);
    dashed(PathKind::DottedBorder);
    for (const Line& l : lines_)
        if (l.path->kind == PathKind::Wall) {
            std::vector<Crossing> gates;
            for (const Crossing& c : all)
                if (c.gate && !c.off && &m_.paths[c.over] == l.path) gates.push_back(c);
            wall(out, l, gates);
        }
}

} // namespace dnd::paint
