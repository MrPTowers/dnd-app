// Ships and boats among the stamps (#261).

#include "core/stamp_parts.h"
#include "core/stamp_sea.h"
#include "core/world_paint_piece.h"

#include <algorithm>
#include <cmath>
#include <functional>

namespace dnd::stamps {

namespace {

constexpr float kPi = 3.14159265f;
constexpr int kLong = 30;

struct Hull {
    float len = 68, beam = 10.5f, low = 11, rise = 9, aft = 3.5f, full = 0.62f;
};
using Pose = std::function<V(V)>; // how a ship lies: a wreck leans

const Paint kPlanks{Stuff::Wood, 0x96663e}, kTrim{Stuff::Wood, 0xa87a44}, kSpar{Stuff::Wood, 0x5d4029};

float part(int j, int n) { return static_cast<float>(j) / static_cast<float>(n); }
V upright(V a) { return a; }
V mirrored(V a, float side) { return {a.x, a.y * side, a.z}; }

// A spot on the hull: t 0 stern .. 1 bow (along +x); s 0 rail .. 1 keel.
V rib(const Hull& h, float t, float s) {
    const float beam = h.beam * std::pow(std::max(0.0f, std::sin(kPi * (0.24f + 0.76f * t))), h.full);
    const float rail = h.low + h.rise * std::pow(std::fabs(t - 0.52f) / 0.5f, 2.0f) + (t < 0.24f ? h.aft : 0);
    const float x = -h.len / 2 + h.len * t + (1 - s) * (t - 0.4f) * 9 * h.len / 68;
    return {x, beam * std::sqrt(std::max(0.0f, 1 - s * s * 0.72f)), rail * (1 - s) - 1.5f * s};
}

struct Guns {
    float s, from, step;
    int count;
};
// The hull from t `a` to `b`; torn off there unless they are its ends.
void hull(Model& m, const Hull& h, Paint planks, const std::vector<Guns>& guns, float deckAt,
          const Pose& pose = upright, float a = 0, float b = 1) {
    const auto t = [&](int j, int i) {
        float at = a + (b - a) * part(j, kLong);
        const float jag = 0.05f * (paint::unitOf(paint::hashOf(77, i, 1)) - 0.3f);
        if (a > 0 && j == 0) at += jag;
        if (b < 1 && j == kLong) at -= jag;
        return at;
    };
    for (const float side : {1.0f, -1.0f}) {
        m.part();
        std::vector<Line> rows;
        for (int i = 0; i <= 8; ++i) {
            Line row;
            for (int j = 0; j <= kLong; ++j) row.push_back(pose(mirrored(rib(h, t(j, i), part(i, 8)), side)));
            rows.push_back(row);
        }
        m.sheet(rows, planks);
        m.part();
        Line rail, wale;
        for (int j = 0; j <= kLong; ++j) {
            rail.push_back(pose(mirrored(rib(h, t(j, 0), 0), side)));
            const V w = rib(h, t(j, 3), 0.42f);
            wale.push_back(pose({w.x, (w.y + 0.2f) * side, w.z}));
        }
        m.tube(rail, {0.9f}, kTrim);
        m.tube(wale, {0.55f}, kTrim);
        for (const Guns& g : guns)
            for (int j = 0; j < g.count; ++j) {
                m.part();
                const V c = rib(h, g.from + g.step * static_cast<float>(j), g.s);
                const float y = (c.y + 0.35f) * side;
                m.face({pose({c.x - 0.9f, y, c.z + 0.8f}), pose({c.x + 0.9f, y, c.z + 0.8f}),
                        pose({c.x + 0.9f, y, c.z - 0.8f}), pose({c.x - 0.9f, y, c.z - 0.8f})},
                       kDark);
            }
    }
    m.part();
    std::vector<Line> deck(2);
    for (int j = 0; j <= kLong; ++j) {
        const V c = rib(h, t(j, 1), deckAt);
        deck[0].push_back(pose(c));
        deck[1].push_back(pose(mirrored(c, -1)));
    }
    m.sheet(deck, {Stuff::Wood, 0x9b7548});
    if (a > 0) return;
    m.part();
    Line end;
    for (int i = 0; i <= 6; ++i) end.push_back(pose(rib(h, 0, part(i, 6))));
    for (int i = 6; i >= 0; --i) end.push_back(pose(mirrored(rib(h, 0, part(i, 6)), -1)));
    m.face(end, planks);
}

struct Sail {
    float top, foot;
};
// A mast with square sails set across the ship, filled towards the bow. `rags`: how torn they are.
void mast(Model& m, float x, float tall, const std::vector<Sail>& sails, float width, Paint canvas,
          const Pose& pose = upright, float rags = 0, float narrower = 0.76f) {
    m.part();
    m.tube({pose({x, 0, 6}), pose({x, 0, tall})}, {1.1f, 0.6f}, kSpar);
    float w = width;
    for (const auto& [top, foot] : sails) {
        const float half = w / 2;
        m.part();
        m.tube({pose({x + 1.4f, -half - 1.6f, top}), pose({x + 1.4f, half + 1.6f, top})}, {0.5f, 0.8f, 0.5f}, kSpar);
        m.part();
        std::vector<Line> rows;
        for (int i = 0; i <= 10; ++i) {
            const float t = part(i, 10);
            Line row;
            for (int j = 0; j <= 14; ++j) {
                const float s = static_cast<float>(j) / 7 - 1,
                            belly = std::sin(kPi * std::min(1.0f, t * 0.86f + 0.06f)) * (1 - s * s * 0.55f);
                const float left = 1 - rags * (0.2f + 0.8f * paint::noise(91, static_cast<float>(j) * 0.7f,
                                                                          top)); // what the wind left of it
                row.push_back(pose({x + 2 + belly * w * 0.24f, s * half * (1 + 0.14f * t),
                                    top - (top - foot) * left * (t - 0.09f * (1 - s * s) * t)}));
            }
            rows.push_back(row);
        }
        m.sheet(rows, canvas);
        for (int j = 1; j < 5; ++j) { // seams
            Line seam;
            for (const Line& r : rows) seam.push_back(r[static_cast<std::size_t>(j * 14 / 5)] + V{0.2f, 0, 0});
            m.ink(seam, 0.28f, 0);
        }
        w *= narrower;
    }
}

void jib(Model& m, V top, V tack, V clew, Paint canvas) {
    m.part();
    std::vector<Line> rows;
    for (int i = 0; i <= 8; ++i) {
        const float t = part(i, 8);
        const V a = top + (tack - top) * t, b = top + (clew - top) * t;
        Line row;
        for (int j = 0; j <= 8; ++j) {
            const float s = part(j, 8);
            V q = a + (b - a) * s;
            q.y -= std::sin(kPi * s) * t * 3.4f;
            row.push_back(q);
        }
        rows.push_back(row);
    }
    m.sheet(rows, canvas);
}

void shrouds(Model& m, float x, float top, float beam, float foot) {
    for (const float d : {-3.0f, 0.0f, 3.0f}) m.ink({{x, 0, top}, {x + d - 3, -beam, foot}}, 0.35f, 0);
}

// Water breaking along the hull.
void wake(Model& m, const Hull& h, float strength = 1) {
    for (int k = 0; k < 3; ++k)
        for (const float side : {1.0f, -1.0f}) {
            Line foam;
            const int count = side > 0 && h.low < 7 ? 5 : 20; // the far side of a low boat: only by its bow
            for (int j = 0; j <= count; ++j) {
                const float t = part(j, 20);
                V a = rib(h, 0.03f + 0.99f * (1 - t), 0.86f);
                a.y = side * (a.y - 0.2f + (1.6f + 1.6f * t) * static_cast<float>(k) +
                              std::sin(t * 19 + static_cast<float>(k)) * 0.7f);
                a.x += 3 - 5 * static_cast<float>(k) * t;
                a.z = 0;
                foam.push_back(a);
            }
            m.ink(foam, (k == 0 ? 2.4f : 0.9f) * strength, 0.75f, k == 0 ? kFoam : kRipple);
        }
}

// An oar from the rail out into the water, with its ring of ripples.
void oar(Model& m, V rail, float side, float reach, float back, float thick = 0.42f) {
    const V in{rail.x + back * 0.35f, rail.y - side * 2.5f, rail.z + 1.6f},
        out{rail.x - back, rail.y + side * reach, -0.6f};
    m.part();
    m.tube({in, out}, {thick}, kTrim);
    const V d = out - in;
    m.part();
    m.tube({in + d * 0.82f, out}, {thick * 1.2f, thick * 2.6f, thick * 2}, kTrim, 0.4f);
    m.ink({out + V{-1.6f, side * 0.3f, 0.6f}, out + V{0, side * 1.1f, 0.6f}, out + V{1.8f, side * 0.4f, 0.6f}}, 0.7f,
          0.4f, kFoam);
}

// Turned around its length, its bow raised, then moved.
Pose lying(float roll, float pitch, V by) {
    return [=](V a) {
        const V r{a.x, a.y * std::cos(roll) - a.z * std::sin(roll), a.y * std::sin(roll) + a.z * std::cos(roll)};
        return V{r.x * std::cos(pitch) - r.z * std::sin(pitch), r.y, r.x * std::sin(pitch) + r.z * std::cos(pitch)} +
               by;
    };
}

void ribs(Model& m, const Hull& h, const Pose& pose, float from, float to, int n) { // bare timbers of a broken hull
    for (int i = 0; i < n; ++i)
        for (const float side : {1.0f, -1.0f}) {
            const float t = from + (to - from) * part(i, std::max(1, n - 1)),
                        up = 0.1f + 0.35f * m.chance(i + (side > 0 ? 40 : 60));
            Line l;
            for (int j = 0; j <= 8; ++j) l.push_back(pose(mirrored(rib(h, t, up + (1 - up) * part(j, 8)), side)));
            m.part();
            m.tube(l, {0.5f, 0.9f}, kWood);
        }
}

} // namespace

void ripples(Model& m, V c, float wide, float deep, int rings) {
    for (int i = 0; i < rings; ++i) {
        const float k = 1 + 0.17f * static_cast<float>(i);
        for (int piece = 0; piece < 3; ++piece) {
            const float from = -0.75f + 1.05f * static_cast<float>(piece) +
                               0.4f * m.chance(piece + i * 9 + static_cast<int>(c.x)),
                        len = 0.95f - 0.16f * static_cast<float>(i);
            Line l;
            for (int j = 0; j <= 12; ++j) {
                const float a = from + len * part(j, 12), w = 1 + 0.03f * std::sin(a * 9 + static_cast<float>(i));
                l.push_back({c.x + wide * k * w * std::cos(a), c.y + deep * k * w * std::sin(a), c.z});
            }
            m.ink(l, i == 0 ? 1.3f : 0.7f, 0.6f, i == 0 ? kFoam : kRipple);
        }
    }
}

void sailingShip(Model& m, std::uint32_t color, int variant) {
    m.at({0, 0, 0}, kPi / 2);
    const Paint canvas = mainOf(Stuff::Cloth, color), red{Stuff::Cloth, 0xa83a2c};
    if (variant == 0) {
        const Hull h;
        hull(m, h, kPlanks, {{0.24f, 0.26f, 0.1f, 6}}, 0.16f);
        mast(m, -14, 58, {{39, 20}, {53, 40.5f}}, 27, canvas);
        mast(m, 9, 66, {{45, 18}, {61, 46.5f}}, 31, canvas);
        m.part();
        m.tube({{33, 0, 18}, {53, 0, 28}}, {1.0f, 0.5f}, kSpar);
        for (const float k : {0.0f, 1.0f})
            jib(m, {14 + 3 * k, 0, 50 - 14 * k}, {51 - 10 * k, 0, 27.5f - 4 * k}, {26 + 3 * k, -8, 20.5f}, canvas);
        m.ink({{9, 0, 64}, {53, 0, 28}}, 0.4f, 0);
        m.ink({{-14, 0, 57}, {-33, 0, 24}}, 0.4f, 0);
        m.ink({{9, 0, 64}, {-14, 0, 50}}, 0.35f, 0);
        for (const float x : {-14.0f, 9.0f}) shrouds(m, x, 42, 9.6f, 13);
        wake(m, h);
        m.at({0, 0, 0});
        flag(m, {0, -14, 57}, 5.5f, red);
        flag(m, {0, 9, 65}, 5.5f, red);
        return;
    }
    // A round-bellied trader with one great sail.
    const Hull h{52, 11, 11, 8, 0, 0.5f};
    hull(m, h, kPlanks, {}, 0.2f);
    m.part(); // the little castle at its stern
    m.box({-29, -8, 17}, {13, 16, 4}, kPlanks);
    m.teeth({-29, -8, 17}, {13, 16, 4}, 2, 1.8f, kTrim);
    mast(m, 1, 58, {{49, 17}}, 34, canvas);
    m.part(); // the lookout
    m.drum({1, 0, 51.5f}, 2, 2.8f, 3.4f, kTrim, 12);
    m.part();
    m.tube({{25, 0, 17}, {37, 0, 24}}, {0.9f, 0.5f}, kSpar);
    m.ink({{1, 0, 56}, {37, 0, 24}}, 0.4f, 0);
    m.ink({{1, 0, 56}, {-27, 0, 21}}, 0.4f, 0);
    shrouds(m, 1, 47, 10.5f, 12);
    wake(m, h);
    m.at({0, 0, 0});
    crates(m, -3.5f, 9, 9.6f, 5);
    flag(m, {0, 1, 57}, 6, red);
}

void warship(Model& m, std::uint32_t color, int variant) {
    m.at({0, 0, 0}, kPi / 2);
    const Paint canvas = mainOf(Stuff::Cloth, color), pale{Stuff::Cloth, 0xe2d3ac}, dark{Stuff::Wood, 0x7a4c2e},
                gold{Stuff::Plain, 0xd3a545};
    if (variant == 0) { // a galleon with two rows of guns
        const Hull h{80, 12.5f, 14.5f, 11, 7, 0.56f};
        hull(m, h, dark, {{0.24f, 0.13f, 0.085f, 9}, {0.52f, 0.2f, 0.085f, 7}}, 0.14f);
        for (const float side : {1.0f, -1.0f}) { // a gilded line below the rail
            Line l;
            for (int j = 0; j <= kLong; ++j) {
                const V a = rib(h, part(j, kLong), 0.12f);
                l.push_back({a.x, (a.y + 0.25f) * side, a.z});
            }
            m.part();
            m.tube(l, {0.45f}, gold);
        }
        m.part();
        m.box({-42, -7.5f, 30}, {9, 15, 4.5f}, dark);
        m.teeth({-42, -7.5f, 30}, {9, 15, 4.5f}, 1.8f, 1.4f, kTrim);
        mast(m, -25, 64, {{49, 34}, {60, 50.5f}}, 23, canvas);
        mast(m, -3, 79, {{52, 24}, {68, 53.5f}, {76, 69}}, 35, canvas);
        mast(m, 20, 70, {{49, 24}, {63, 50.5f}}, 30, canvas);
        m.part();
        m.tube({{39, 0, 22}, {60, 0, 34}}, {1.2f, 0.6f}, kSpar);
        jib(m, {24, 0, 54}, {58, 0, 33}, {36, -8, 27}, pale);
        m.part(); // the figurehead
        m.tube(bend({{42, 0, 20}, {47, 0, 21}, {49, 0, 25}}), {1.4f, 1.1f, 0.5f}, gold);
        m.ink({{20, 0, 69}, {60, 0, 34}}, 0.4f, 0);
        m.ink({{-3, 0, 77}, {20, 0, 64}}, 0.35f, 0);
        m.ink({{-25, 0, 63}, {-3, 0, 55}}, 0.35f, 0);
        m.ink({{-25, 0, 63}, {-41, 0, 34}}, 0.4f, 0);
        for (const float x : {-3.0f, 20.0f}) shrouds(m, x, 48, 11.4f, 16);
        wake(m, h, 1.1f);
        m.at({0, 0, 0});
        flag(m, {0, -25, 63}, 6, canvas);
        flag(m, {0, -3, 78}, 7, canvas);
        flag(m, {0, 20, 69}, 6, canvas);
        return;
    }
    // A war galley: rows of oars, shields along the rail and a ram.
    const Hull h{88, 8, 7.5f, 5, 2, 0.45f};
    hull(m, h, dark, {}, 0.2f);
    m.part();
    m.tube({{40, 0, 0.6f}, {54, 0, 2.2f}}, {1.8f, 0.3f}, gold);
    m.part(); // the stern curls up over it
    m.tube(bend({{-44, 0, 10}, {-50, 0, 17}, {-49, 0, 25}, {-43, 0, 26}}), {1.8f, 1.4f, 0.6f}, kTrim);
    for (int i = 0; i < 12; ++i)
        for (const float side : {1.0f, -1.0f}) {
            const V a = rib(h, 0.2f + 0.052f * static_cast<float>(i), 0.12f);
            oar(m, {a.x, a.y * side, a.z}, side, 12.5f, 3.4f);
            m.part();
            Line disc;
            for (int j = 0; j < 12; ++j) {
                const float w = 2 * kPi * part(j, 12);
                disc.push_back({a.x + 2.1f + 1.8f * std::cos(w), (a.y + 0.9f) * side, a.z + 0.6f + 1.8f * std::sin(w)});
            }
            m.face(disc, i % 2 ? canvas : pale);
        }
    mast(m, 4, 52, {{46, 17}}, 34, canvas);
    // Pale bands down the sail.
    m.part();
    m.box({-37, -5.5f, 13}, {10, 11, 0.8f}, kTrim);
    m.part();
    std::vector<Line> awning;
    for (int i = 0; i <= 8; ++i) {
        const float a = kPi * part(i, 8);
        awning.push_back(
            {{-38, -6 * std::cos(a), 13 + 7 * std::sin(a)}, {-26, -6 * std::cos(a), 13 + 7 * std::sin(a)}});
    }
    m.sheet(awning, canvas);
    m.ink({{4, 0, 50}, {42, 0, 14}}, 0.4f, 0);
    m.ink({{4, 0, 50}, {-40, 0, 14}}, 0.4f, 0);
    wake(m, h, 0.8f);
    m.at({0, 0, 0});
    flag(m, {0, 4, 51}, 6, canvas);
}

void rowingBoat(Model& m, std::uint32_t color, int variant) {
    m.at({0, 0, 0}, kPi / 2);
    const Paint planks = mainOf(Stuff::Wood, color);
    const Hull h = variant ? Hull{58, 7.5f, 6.4f, 4.5f, 0, 0.5f} : Hull{40, 8, 6.5f, 4, 0, 0.5f};
    hull(m, h, planks, {}, 0.72f);
    const int benches = variant ? 4 : 2;
    for (int i = 0; i < benches; ++i) {
        const float t = variant ? 0.24f + 0.17f * static_cast<float>(i) : 0.3f + 0.27f * static_cast<float>(i);
        const V a = rib(h, t, 0.3f);
        m.part();
        m.box({a.x - 1.5f, -a.y, a.z - 0.4f}, {3, 2 * a.y, 0.8f}, kTrim);
        for (const float side : {1.0f, -1.0f}) {
            const V r = rib(h, t + 0.05f, 0);
            oar(m, {r.x, r.y * side, r.z}, side, variant ? 13.0f : 14.0f, variant ? 5.0f : 6.0f, 0.7f);
        }
    }
    if (variant) { // a lantern on a pole at the bow
        const V a = rib(h, 0.97f, 0);
        m.part();
        m.tube(bend({{a.x - 2, 0, a.z - 2}, {a.x - 1, 0, a.z + 9}, {a.x + 3, 0, a.z + 10}}), {0.5f}, kSpar);
        m.part();
        m.ball({a.x + 3.4f, 0, a.z + 8}, {1.3f, 1.3f, 1.7f}, {Stuff::Plain, 0xf0c050});
    } else { // a coil of rope and a net
        m.part();
        m.ball({-14, 0, 3.4f}, {2.8f, 2.6f, 1.6f}, {Stuff::Thatch, 0xb59a5c}, 0.3f);
    }
    wake(m, h, 0.7f);
    m.at({0, 0, 0});
}

void shipwreck(Model& m, std::uint32_t color, int variant) {
    m.at({0, 0, 0}, kPi / 2);
    const Paint planks = mainOf(Stuff::Wood, color), rag{Stuff::Cloth, 0xb9ab8a};
    const Hull h;
    if (variant == 0) { // broken in two on the rocks
        const Pose fore = lying(-0.42f, 0.20f, {5, 0, 1}), aft = lying(-0.22f, 0.07f, {-13, -4, 1});
        hull(m, h, planks, {{0.24f, 0.56f, 0.1f, 3}}, 0.16f, fore, 0.52f, 1);
        ribs(m, h, fore, 0.38f, 0.5f, 3);
        mast(m, 12, 44, {{34, 14}}, 26, rag, fore, 0.8f);
        m.part();
        m.tube({fore({33, 0, 18}), fore({48, 0, 26})}, {1.0f, 0.6f}, kSpar);
        hull(m, h, planks, {{0.24f, 0.12f, 0.1f, 2}}, 0.16f, aft, 0, 0.34f);
        ribs(m, h, aft, 0.37f, 0.48f, 3);
        m.part(); // the other mast, fallen into the water
        m.tube({{-16, 6, 9}, {2, 31, -1}}, {1.1f, 0.7f}, kSpar);
        m.part();
        m.tube({{-7, 25, 1}, {-1, 12, 6}}, {0.6f}, kSpar);
        m.at({0, 0, 0});
        const V rocks[] = {{-12, 14, 0}, {-15, 24, 0}, {13, -2, 0}, {-8, -8, 0},
                           {14, 8, 0},   {10, -14, 0}, {-17, 4, 0}, {17, 22, 0}};
        for (int i = 0; i < 8; ++i) boulder(m, rocks[i] - V{0, 0, 1.5f}, 4.6f + 3 * m.chance(i + 5), i + 300);
        ripples(m, {1, 22, 0}, 12, 20, 2);
        ripples(m, {2, -31, 0}, 13, 15, 2);
        ripples(m, rocks[1], 8, 8, 2);
        for (int i = 0; i < 5; ++i) { // planks adrift
            const float a = 0.6f + 1.1f * static_cast<float>(i);
            m.at({24 * std::cos(a) + 4, 32 * std::sin(a), 0}, a * 2.3f);
            m.part();
            m.box({-4, -0.8f, -0.2f}, {8, 1.6f, 0.7f}, kPlanks);
        }
        m.at({0, 0, 0});
        return;
    }
    // Going down by the stern: the bow and a mast still stand out of the water.
    const Pose down = lying(0.22f, 0.62f, {-4, 0, -9});
    hull(m, h, planks, {{0.24f, 0.36f, 0.1f, 5}}, 0.16f, down);
    mast(m, 9, 60, {{45, 18}}, 29, rag, down, 0.7f);
    mast(m, -14, 46, {}, 0, rag, down);
    m.part();
    m.tube({down({33, 0, 18}), down({52, 0, 27})}, {1.0f, 0.5f}, kSpar);
    m.ink({down({9, 0, 59}), down({52, 0, 27})}, 0.4f, 0);
    ripples(m, {-4, 0, 0}, 25, 14, 3);
    m.at({0, 0, 0});
    for (int i = 0; i < 6; ++i) { // what floats away
        const float a = 0.2f + 0.95f * static_cast<float>(i);
        const V p{27 * std::cos(a), 27 * std::sin(a), 0};
        m.at(p, a * 2.3f);
        m.part();
        if (i % 3 == 1) {
            m.tube({{-1.7f, 0, 0.6f}, {1.7f, 0, 0.6f}}, {1.2f, 1.6f, 1.2f}, kWood);
        } else
            m.box({-3.6f, -0.9f, -0.2f}, {7.2f, 1.8f, 0.7f}, kPlanks);
    }
    m.at({0, 0, 0});
}

} // namespace dnd::stamps
