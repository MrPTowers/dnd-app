// A wide waterfall as a pen drawing (#553): sheets of water that bend over an edge and end in foam.

#include "core/stamp_drawn.h"
#include "core/stamp_ranges.h"
#include "core/world_paint_piece.h"

#include <algorithm>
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
    Drawn d(variant == 1 ? 116.0f : 88.0f, variant == 2 ? 104.0f : 84.0f, scale,
            10900 + static_cast<std::uint32_t>(variant) * 61);
    PenColors p = penColors(color, 0xe6f8fa);
    p.line = mix(toneOf(0x0e2430), p.dark, 0.3f);
    const PenColors rock = penColors(0x857a6c, 0xe6dccb);
    if (variant == 0) { // a wide one, leaning
        sheet(d, 20, 74, 10, 67, -6, p, 1);
        boulder(d, {37, 11}, 3.4f, rock, 1);
        boulder(d, {75, 13}, 4, rock, 40);
        boulder(d, {17, 12}, 3.6f, rock, 80);
        spray(d, 10, 74, 69, p, 1);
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
