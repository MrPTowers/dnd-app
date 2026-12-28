#include "core/stamp_bridge.h"

#include "core/stamp_city_parts.h"
#include "core/stamp_flat.h"

#include <algorithm>
#include <cmath>

namespace dnd::stamps {

namespace {

// Places a bridge by where it is on the picture: `a` along the street, `b` across it. So it always fits its street,
// from a corner too, where the ground is seen squashed.
struct Spots {
    float dx, dy;
    bool above;
    V operator()(float a, float b, float z) const {
        const float x = a * dx - b * dy, y = a * dy + b * dx;
        if (above) return {x, y, z};
        constexpr float kTurn = 0.70710678f, kFlat = 0.5736f; // as the stamps are seen
        return {(x + y / kFlat) * kTurn, (y / kFlat - x) * kTurn, z};
    }
};

// A square post around a place, with a flat cap.
void endPost(Model& m, const Spots& at, float a, float b, float r, float h, Paint p) {
    m.part();
    for (int pass = 0; pass < 2; ++pass) {
        const float w = pass ? r * 1.25f : r, z0 = pass ? h : 0, z1 = pass ? h + 1 : h;
        const V c[4] = {at(a - w, b - w, 0), at(a + w, b - w, 0), at(a + w, b + w, 0), at(a - w, b + w, 0)};
        const V low{0, 0, z0}, high{0, 0, z1};
        m.face({c[0] + high, c[1] + high, c[2] + high, c[3] + high}, p);
        for (int i = 0; i < 4; ++i) {
            const V &u = c[i], &v = c[(i + 1) % 4];
            m.face({u + low, v + low, v + high, u + high}, p);
        }
    }
}

// A strip along the bridge between two edges, each given by how far across and how high it is at a place.
template <class From, class To>
void strip(Model& m, const Spots& at, float reach, float b0, const From& z0, float b1, const To& z1, Paint p,
           float open = 1) {
    constexpr int kSteps = 24;
    std::vector<Line> rows(2);
    for (int i = 0; i <= kSteps; ++i) {
        const float a = reach * open * (2 * static_cast<float>(i) / kSteps - 1);
        rows[0].push_back(at(a, b0, z0(a)));
        rows[1].push_back(at(a, b1, z1(a)));
    }
    m.sheet(rows, p);
}

void stoneBridge(Model& m, const Spots& at, float reach, float half) {
    constexpr Paint kSide{Stuff::Stone, 0xb9ac96}, kTop{Stuff::Stone, 0xd0c5b0}, kRoad{Stuff::Stone, 0xa3957d},
        kUnder{Stuff::Dark, 0x3d3a34};
    constexpr float kThick = 1.7f, kHigh = 2.2f, kOpen = 0.62f;
    const float rise = std::clamp(reach * 0.44f, 4.0f, 7.5f);
    const auto road = [&](float a) { return rise * (1 - a * a / (reach * reach)); };
    const auto rail = [&](float a) { return road(a) + kHigh; };
    const auto under = [&](float a) {
        const float t = a / (reach * kOpen);
        return std::fabs(t) < 1 ? std::min((rise - 1.5f) * std::sqrt(1 - t * t), road(a) - 1) : 0.0f;
    };
    m.part();
    strip(m, at, reach, -half, road, half, road, kRoad);
    strip(m, at, reach, -half - kThick, under, half + kThick, under, kUnder, kOpen);
    for (const float s : {-1.0f, 1.0f}) {
        const float in = s * half, out = s * (half + kThick);
        m.part();
        strip(m, at, reach, out, under, out, rail, kSide);
        strip(m, at, reach, in, road, in, rail, kSide);
        m.part();
        strip(m, at, reach, out, rail, in, rail, kTop);
        for (const float e : {-1.0f, 1.0f}) endPost(m, at, e * reach, s * (half + kThick / 2), 1.3f, 3.2f, kTop);
    }
}

void woodBridge(Model& m, const Spots& at, float reach, float half) {
    constexpr Paint kRail{Stuff::Plain, 0x9a7449}, kPile{Stuff::Plain, 0x7a5836};
    const bool narrow = half < 4;
    const float rise = std::clamp(reach * 0.16f, 1.4f, 2.6f);
    const auto road = [&](float a) { return 0.8f + rise * (1 - a * a / (reach * reach)); };
    const int planks = std::max(5, static_cast<int>(std::lround(2 * reach / 2.7f)));
    const float step = 2 * reach / static_cast<float>(planks);
    if (!narrow) // what it stands on
        for (const float s : {-1.0f, 1.0f})
            for (const float a : {-reach * 0.3f, reach * 0.3f}) endPost(m, at, a, s * (half - 0.2f), 0.8f, 1.6f, kPile);
    m.part();
    for (int i = 0; i < planks; ++i) {
        const float a = -reach + step * static_cast<float>(i), b = a + step;
        const float over = 0.5f * m.chance(60 + i);
        static constexpr std::uint32_t kTones[] = {0xb08a5c, 0xa27c50, 0xba9566};
        const Paint p{Stuff::Plain, kTones[static_cast<int>(m.chance(90 + i) * 2.99f)]};
        const float l = -half - over, r = half + over;
        m.face({at(a, l, road(a)), at(b, l, road(b)), at(b, r, road(b)), at(a, r, road(a))}, p);
        for (const float side : {l, r})
            m.face(
                {at(a, side, road(a) - 1.1f), at(b, side, road(b) - 1.1f), at(b, side, road(b)), at(a, side, road(a))},
                kPile);
        if (i > 0) m.ink({at(a, l, road(a) + 0.1f), at(a, r, road(a) + 0.1f)}, 0.5f, 0);
    }
    for (const float s : {-1.0f, 1.0f}) {
        const float in = s * (half - 0.1f), out = s * (half + (narrow ? 0.8f : 1.0f));
        const auto low = [&](float a) { return road(a) + (narrow ? 0.0f : 1.2f); };
        const auto high = [&](float a) { return road(a) + (narrow ? 0.9f : 2.5f); };
        m.part();
        strip(m, at, reach, out, low, out, high, kRail);
        strip(m, at, reach, in, low, in, high, kRail);
        strip(m, at, reach, in, high, out, high, kRail);
        if (narrow) continue;
        for (const float e : {-1.0f, 0.0f, 1.0f})
            endPost(m, at, e * reach * 0.97f, s * (half + 0.45f), 0.85f, road(e * reach) + 2.6f, kRail);
    }
}

} // namespace

Model::Picture drawStreetBridge(const StreetBridge& b, float scale) {
    Model m(41);
    const Spots at{b.dx, b.dy, b.above};
    if (b.stone)
        stoneBridge(m, at, b.reach, b.half);
    else
        woodBridge(m, at, b.reach, b.half);
    Model::Finish f;
    f.parchment = b.parchment;
    f.ground = 0.6f;
    f.above = b.above;
    f.weather = b.weather;
    return m.draw(scale, f);
}

} // namespace dnd::stamps
