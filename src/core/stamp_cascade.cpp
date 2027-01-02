// A wide waterfall as a pen drawing (#553): sheets of water that bend over an edge and end in foam.

#include "core/stamp_drawn.h"
#include "core/stamp_ranges.h"
#include "core/world_paint_piece.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace dnd::stamps {

namespace {

// Water from `left` to `right` at the top, `low` at the bottom; `slant` is how far its foot stands to the side.
void sheet(Drawn& d, float left, float right, float top, float low, float slant, const PenColors& p, int salt) {
    const float wide = right - left;
    const auto edge = [&](float u) {
        return top + 1.7f * std::sin(u * 9 + static_cast<float>(salt)) +
               1.5f * (d.chance(salt + static_cast<int>(u * 12)) - 0.5f);
    };
    const auto at = [&](float u, float t) { // u across, t down; it leans outward as it bends over
        const float y = edge(u) + (low - top) * t;
        return Spot{left + wide * (u + (u - 0.5f) * 0.09f * t) + slant * t, y};
    };
    Path around;
    for (int i = 0; i <= 14; ++i) around.push_back(at(static_cast<float>(i) / 14, 0));
    for (int i = 1; i <= 8; ++i) around.push_back(at(1, static_cast<float>(i) / 8));
    for (int i = 14; i >= 0; --i) around.push_back(at(static_cast<float>(i) / 14, 1));
    for (int i = 7; i >= 1; --i) around.push_back(at(0, static_cast<float>(i) / 8));
    const Tone foam = mix(toneOf(0xffffff), p.pale, 0.25f);
    d.fill(around, [&](float x, float y) {
        const float t = std::clamp((y - top) / (low - top), 0.0f, 1.0f);
        const float u = ((x - slant * t - left) / wide + 0.045f * t) / (1 + 0.09f * t);
        const float band = paint::fbm(static_cast<std::uint32_t>(salt), u * wide / 7, t * 0.9f),
                    thin = paint::noise(static_cast<std::uint32_t>(salt) + 1, u * wide / 1.1f, t * 2.4f);
        const float light = 0.5f + 1.9f * (band - 0.5f) + 0.6f * (thin - 0.5f) - 0.15f * t;
        Tone tone = mix(mix(p.dark, p.main, ease(0.1f, 0.5f, light)), p.pale, ease(0.5f, 0.95f, light));
        tone = mix(tone, foam, 0.85f * ease(0.16f, 0.02f, t) * ease(0.3f, 0.6f, thin)); // where it breaks over the edge
        tone = mix(tone, foam, 0.7f * ease(0.8f, 1, t + 0.25f * (thin - 0.5f)));
        return Ink{tone, 1};
    });
    const int folds = std::max(4, static_cast<int>(wide / 4));
    for (int i = 0; i < folds; ++i) { // the folds of the falling water
        const float u = (static_cast<float>(i) + 0.15f + 0.7f * d.chance(salt + 50 + i)) / static_cast<float>(folds),
                    a = 0.02f + 0.3f * d.chance(salt + 80 + i) * static_cast<float>(i % 2),
                    b = std::min(0.97f, a + 0.3f + 0.6f * d.chance(salt + 110 + i));
        Path way;
        for (int s = 0; s <= 6; ++s)
            way.push_back(
                at(u + 0.006f * (d.chance(salt + 200 + i * 7 + s) - 0.5f), a + (b - a) * static_cast<float>(s) / 6));
        d.line(way, i % 3 == 0 ? 1.1f : 0.7f, p.line, 0.5f, 0.1f, 0.85f);
        for (Spot& s : way) s.x += 1.1f;
        d.line(way, 0.8f, foam, 0.3f, 0.1f, 0.8f);
    }
    Path lip;
    for (int i = 0; i <= 20; ++i) lip.push_back(at(static_cast<float>(i) / 20, 0));
    d.line(lip, 1, p.line, 0.8f, 0.8f, 0.95f);
    for (const float u : {0.0f, 1.0f}) {
        Path way;
        for (int i = 0; i <= 8; ++i) way.push_back(at(u, static_cast<float>(i) / 8));
        d.line(way, 1, p.line, 1, 0.3f, 0.95f);
    }
}

// Foam where the water lands: heaps of it, with dark lines under them and drops above.
void spray(Drawn& d, float left, float right, float y, const PenColors& p, int salt) {
    const Tone foam = mix(toneOf(0xffffff), p.pale, 0.12f), under = mix(p.pale, p.main, 0.35f);
    const int heaps = static_cast<int>((right - left) / 5);
    for (int row = 0; row < 2; ++row)
        for (int i = 0; i <= heaps; ++i) {
            const int k = salt + row * 100 + i;
            const float x = left + (right - left) * (static_cast<float>(i) + 0.6f * (d.chance(k) - 0.5f)) /
                                       static_cast<float>(heaps);
            const float r = (row ? 3.4f : 4.2f) * (0.75f + 0.5f * d.chance(k + 30)),
                        cy = y + (row ? 3.6f : 0.0f) + 2 * (d.chance(k + 60) - 0.5f);
            Path heap;
            for (int s = 0; s < 18; ++s) {
                const float a = 2 * kPi * static_cast<float>(s) / 18, q = r * (0.9f + 0.28f * d.chance(k * 19 + s));
                heap.push_back({x + 1.35f * q * std::cos(a), cy + 0.7f * q * std::sin(a)});
            }
            d.fill(heap, [&](float, float v) { return Ink{mix(foam, under, ease(0, 1, (v - cy) / (r * 0.7f))), 1}; });
            d.line(curve({{x - r, cy + r * 0.3f},
                          {x - r * 0.3f, cy + r * 0.62f},
                          {x + r * 0.5f, cy + r * 0.5f},
                          {x + r * 1.1f, cy + r * 0.1f}},
                         4),
                   0.7f, p.line, 0.2f, 0.2f, 0.75f);
        }
    for (int i = 0; i < heaps * 2; ++i) {
        const Spot at{left + (right - left) * d.chance(salt + 300 + i),
                      y - 3 - 9 * d.chance(salt + 340 + i) * d.chance(salt + 380 + i)};
        d.fill(circle(at, 0.35f + 0.45f * d.chance(salt + 420 + i), 8), foam);
    }
    for (int i = 0; i < 5; ++i) { // rings on the water in front
        const float x = left + (right - left) * (0.1f + 0.75f * d.chance(salt + 460 + i)),
                    v = y + 7.5f + 3.5f * d.chance(salt + 470 + i), w = 4 + 4 * d.chance(salt + 480 + i);
        d.line(curve({{x - w, v}, {x, v + 1}, {x + w, v}}, 4), 0.6f, i % 2 ? foam : p.line, 0.1f, 0.1f, 0.7f);
    }
}

// A torrent between four corners, its edge tilted and its foot to one side, as it looks down a mountain's flank.
struct Fall {
    Spot topLeft, topRight, lowRight, lowLeft;
};
void torrent(Drawn& d, const Fall& q, const PenColors& p, int salt) {
    const float wide = std::hypot(q.topRight.x - q.topLeft.x, q.topRight.y - q.topLeft.y);
    const auto at = [&](float u, float t) {
        const float bump = 0.035f * wide * std::sin(u * 7.3f + static_cast<float>(salt)) * (1 - t) +
                           0.05f * wide * std::pow(std::abs(2 * u - 1), 3.0f) * (1 - t);
        const float bow = 0.06f * wide * std::sin(t * kPi) * (u - 0.35f);
        return Spot{(q.topLeft.x + (q.topRight.x - q.topLeft.x) * u) * (1 - t) +
                        (q.lowLeft.x + (q.lowRight.x - q.lowLeft.x) * u) * t + bow,
                    (q.topLeft.y + (q.topRight.y - q.topLeft.y) * u) * (1 - t) +
                        (q.lowLeft.y + (q.lowRight.y - q.lowLeft.y) * u) * t + bump};
    };
    const Tone foam = mix(toneOf(0xffffff), p.pale, 0.3f);
    // Strips of water from left to right, each lit on its left: the gaps between them are deep.
    const int strips = std::max(3, static_cast<int>(wide / 8.5f));
    std::vector<float> cut{0};
    for (int i = 1; i < strips; ++i)
        cut.push_back((static_cast<float>(i) + 0.55f * (d.chance(salt + i) - 0.5f)) / static_cast<float>(strips));
    cut.push_back(1);
    for (int i = 0; i < strips; ++i) {
        const float a = cut[static_cast<std::size_t>(i)], b = cut[static_cast<std::size_t>(i) + 1],
                    own = d.chance(salt + 40 + i);
        Path left, right;
        for (int s = 0; s <= 14; ++s) {
            const float t = static_cast<float>(s) / 14,
                        sway_ = 0.011f * std::sin(t * 5 + static_cast<float>(salt + i) * 1.7f);
            left.push_back(at(i == 0 ? a : a + sway_, t));
            right.push_back(
                at(i == strips - 1 ? b : b + 0.011f * std::sin(t * 5 + static_cast<float>(salt + i + 1) * 1.7f), t));
        }
        Path around = left;
        around.insert(around.end(), right.rbegin(), right.rend());
        const int k = salt + 100 + i * 10;
        d.fill(around, [&](float x, float y) {
            const Near l = nearest(left, x, y), r = nearest(right, x, y);
            const float side = l.far / std::max(0.01f, l.far + r.far), t = (l.along + r.along) / 2;
            const float thread = paint::noise(static_cast<std::uint32_t>(k), side * 6, t * 2.2f) - 0.5f,
                        broad = paint::fbm(static_cast<std::uint32_t>(k) + 1, side * 2.2f, t * 1.6f) - 0.5f;
            float light = 0.62f - 0.75f * side + 0.3f * (own - 0.5f) + 0.8f * thread + 0.7f * broad;
            light += 0.35f * ease(0.02f, 0.10f, t) * (1 - ease(0.12f, 0.3f, t)); // it shines where it bends over
            Tone c = light < 0.42f ? mix(p.dark, p.main, ease(-0.15f, 0.42f, light))
                                   : mix(p.main, p.pale, 0.9f * ease(0.42f, 1.05f, light));
            if (d.speck(x, y, 3) < 0.06f * (0.3f + t)) c = mix(c, foam, 0.7f);
            return Ink{mix(c, foam, 0.75f * ease(0.88f, 1, t + 0.3f * thread)), 1};
        });
        if (i > 0) d.line(left, 1.5f, p.line, 0.9f, 0.25f, 0.9f);
        for (int n = 0; n < 2; ++n) { // finer folds
            const float u = a + (b - a) * (0.25f + 0.5f * d.chance(k + n)), from = 0.05f + 0.35f * d.chance(k + 2 + n),
                        to = std::min(0.95f, from + 0.3f + 0.4f * d.chance(k + 4 + n));
            Path fold;
            for (int s = 0; s <= 6; ++s) fold.push_back(at(u, from + (to - from) * static_cast<float>(s) / 6));
            d.line(fold, 0.8f, n ? p.line : foam, 0.2f, 0.1f, 0.7f);
        }
    }
    Path lip, l, r;
    for (int i = 0; i <= 24; ++i) lip.push_back(at(static_cast<float>(i) / 24, 0));
    for (int i = 0; i <= 10; ++i)
        l.push_back(at(0, static_cast<float>(i) / 10)), r.push_back(at(1, static_cast<float>(i) / 10));
    d.line(lip, 1.5f, p.line, 1, 1), d.line(l, 1.4f, p.line, 1, 0.3f), d.line(r, 1.6f, p.line, 1, 0.3f);
    // Foam along its foot: soft heaps that thin out over the water below.
    const float ux = q.lowRight.x - q.lowLeft.x, uy = q.lowRight.y - q.lowLeft.y, high = std::max(5.0f, 0.12f * wide);
    const auto seed = static_cast<std::uint32_t>(salt) + 9;
    const auto foot = [&](float u, float v) { return Spot{q.lowLeft.x + ux * u, q.lowLeft.y + uy * u + v}; };
    d.fill({foot(-0.14f, -high), foot(1.14f, -high), foot(1.14f, 1.5f * high), foot(-0.14f, 1.5f * high)},
           [&](float x, float y) {
               const float u = (x - q.lowLeft.x) / ux, v = (y - q.lowLeft.y - uy * u) / high;
               const float n = paint::fbm(seed, x / 4.5f, y / 3) - 0.5f,
                           fine = paint::noise(seed + 1, x / 1.3f, y) - 0.5f;
               const float above = ease(-0.55f, 0.05f, v + 1.3f * n), below = 1 - ease(0.35f, 1.25f, v + 1.5f * n);
               const float ends = ease(-0.13f, 0.0f, u + 0.1f * n) * (1 - ease(1, 1.13f, u + 0.1f * n));
               const Tone c = mix(foam, p.main, 0.55f * ease(0.05f, 0.3f, n + 0.3f * v) + 0.2f * fine);
               return Ink{c, 0.95f * std::min({above, below, ends})};
           });
    for (int i = 0; i < 8; ++i) {
        const Spot c = foot(0.06f + 0.12f * static_cast<float>(i) + 0.05f * d.chance(salt + 380 + i),
                            high * (-0.05f + 0.6f * d.chance(salt + 390 + i)));
        const float w = wide * (0.03f + 0.03f * d.chance(salt + 400 + i));
        d.line(curve({{c.x - w, c.y - w * 0.2f}, {c.x, c.y + w * 0.45f}, {c.x + w, c.y + uy / ux * w}}, 4), 0.9f,
               p.line, 0.2f, 0.2f, 0.6f);
    }
}

void boulder(Drawn& d, Spot c, float r, const PenColors& p, int salt) {
    Path around;
    for (int i = 0; i < 9; ++i) {
        const float a = 2 * kPi * (static_cast<float>(i) + 0.4f * d.chance(salt + i)) / 9,
                    q = r * (0.85f + 0.3f * d.chance(salt + 20 + i));
        around.push_back({c.x + q * 1.15f * std::cos(a), c.y + q * 0.85f * std::sin(a)});
    }
    d.fill(around, [&](float x, float y) {
        const float turn = ((x - c.x) * 0.6f + (y - c.y)) / r +
                           0.8f * (paint::fbm(static_cast<std::uint32_t>(salt), x / 3, y / 3) - 0.5f);
        return Ink{mix(mix(p.pale, p.main, ease(-0.8f, 0, turn)), p.dark, ease(0, 0.9f, turn)), 1};
    });
    around.push_back(around.front());
    d.line(around, 0.85f, p.line, 1, 1, 0.95f);
    d.line({{c.x - r * 0.2f, c.y - r * 0.6f}, {c.x + r * 0.05f, c.y - r * 0.1f}, {c.x - r * 0.1f, c.y + r * 0.4f}},
           0.6f, p.line, 0.6f, 0.1f, 0.8f);
}

} // namespace

Model::Picture cascade(float scale, bool parchment, std::uint32_t color, int variant) {
    static constexpr std::array<Spot, 4> kSizes = {{{94, 112}, {116, 84}, {88, 104}, {48, 80}}};
    const Spot size = kSizes[static_cast<std::size_t>(std::clamp(variant, 0, 3))];
    Drawn d(size.x, size.y, scale, 10900 + static_cast<std::uint32_t>(variant) * 61);
    PenColors p = penColors(color, 0xc4dfe0);
    p.line = mix(toneOf(0x0e2430), p.dark, 0.3f);
    const PenColors rock = penColors(0x857a6c, 0xe6dccb);
    if (variant == 0) { // down a mountain's flank, its edge tilted
        torrent(d, {{18, 9}, {86, 25}, {71, 94}, {13, 74}}, p, 1);
        boulder(d, {40, 15}, 2.8f, rock, 1), boulder(d, {75, 23}, 2.4f, rock, 40);
    } else if (variant == 3) { // a narrow one
        torrent(d, {{12, 8}, {38, 14}, {34, 66}, {9, 58}}, p, 1);
    } else if (variant == 1) { // between rocks
        mount(d, {18, 72, 62, 14, 22, 0.1f, 4, 1.8f, 0.9f}, rock, 1);
        mount(d, {98, 72, 58, 24, 14, 0.1f, 4, 1.8f, 0.9f}, rock, 3000);
        sheet(d, 28, 88, 18, 66, 0, p, 1);
        boulder(d, {28, 19}, 5, rock, 1), boulder(d, {88, 20}, 5.5f, rock, 40), boulder(d, {55, 17}, 3.4f, rock, 80);
        boulder(d, {22, 69}, 5.5f, rock, 120), boulder(d, {95, 70}, 6, rock, 160);
        spray(d, 25, 91, 69, p, 1);
    } else { // in two steps
        sheet(d, 30, 60, 9, 48, 0, p, 1);
        boulder(d, {28, 11}, 4, rock, 1), boulder(d, {62, 11}, 4.4f, rock, 40);
        sheet(d, 18, 70, 50, 87, 0, p, 300);
        boulder(d, {16, 51}, 5, rock, 80), boulder(d, {73, 51}, 5.4f, rock, 120), boulder(d, {25, 48}, 3.5f, rock, 160),
            boulder(d, {65, 48}, 3.4f, rock, 200);
        spray(d, 29, 61, 48, p, 1);
        spray(d, 14, 74, 89, p, 700);
    }
    return d.finish(parchment, color);
}

} // namespace dnd::stamps
