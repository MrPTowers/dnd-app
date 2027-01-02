// Fog, sharp rocks in the sea, icebergs and a pale whirlpool (#556).

#include "core/stamp_drawn.h"
#include "core/stamp_ranges.h"
#include "core/stamp_sea.h"
#include "core/world_paint_piece.h"

#include <algorithm>
#include <cmath>

namespace dnd::stamps {

Model::Picture fogBank(float scale, bool parchment, std::uint32_t color, int variant) {
    struct Puff {
        float x, y, rx, ry;
    };
    static const std::vector<std::vector<Puff>> kBanks = {
        {{50, 42, 44, 24}, {88, 34, 46, 26}, {116, 48, 34, 20}},
        {{40, 36, 34, 22}, {62, 46, 46, 20}},
        {{44, 30, 40, 16}, {96, 36, 52, 15}, {142, 30, 34, 14}},
        {{52, 58, 46, 32}, {80, 38, 42, 30}, {100, 66, 44, 28}},
    };
    static constexpr std::array<Spot, 4> kSizes = {{{156, 80}, {116, 74}, {184, 62}, {150, 104}}};
    const auto pick = static_cast<std::size_t>(std::clamp(variant, 0, 3));
    const auto seed = static_cast<std::uint32_t>(1201 + variant * 10);
    const Tone fog = toneOf(color), base = parchment ? mix(toneOf(0xf3e8cd), fog, 0.25f) : fog;
    return flat(kSizes[pick].x, kSizes[pick].y, scale, [&, pick, seed](float x, float y, Tone& c) {
        const float wx = x + 16 * (paint::fbm(seed, x / 30, y / 22) - 0.5f),
                    wy = y + 12 * (paint::fbm(seed + 1, x / 30, y / 22) - 0.5f);
        float thick = 0;
        for (const Puff& p : kBanks[pick])
            thick =
                1 - (1 - thick) * (1 - 0.8f * (1 - ease(0.1f, 1, std::hypot((wx - p.x) / p.rx, (wy - p.y) / p.ry))));
        const float drift = paint::fbm(seed + 2, x / 26, y / 12), fine = paint::fbm(seed + 3, x / 9, y / 5);
        const float solid = thick * (0.45f + 0.75f * ease(0.25f, 0.7f, drift)) * (0.85f + 0.3f * (fine - 0.5f));
        c = lit(mix(base, toneOf(0xffffff), 0.35f * ease(0.45f, 0.75f, drift)), 0.94f + 0.12f * fine);
        // It ends softly before the picture does.
        const float edge = std::min({x, y, kSizes[pick].x - x, kSizes[pick].y - y});
        return std::min(parchment ? 0.8f : 0.74f, solid) * ease(0, 9, edge);
    });
}

Model::Picture seaRocks(float scale, bool parchment, std::uint32_t color, int variant) {
    static constexpr std::array<Spot, 4> kSizes = {{{124, 86}, {112, 62}, {58, 58}, {140, 96}}};
    const Spot size = kSizes[static_cast<std::size_t>(std::clamp(variant, 0, 3))];
    Drawn d(size.x, size.y, scale, 1300 + static_cast<std::uint32_t>(variant) * 29);
    PenColors p = penColors(color, 0xc3c6c8);
    p.pale = mix(p.pale, p.main, 0.35f);
    const Tone deep = toneOf(0x14232c), foam = toneOf(0xcfe2e4);
    const auto shard = [&](float peak, float foot, float high, float left, float right, float lean,
                           int salt) { // slabs that all lean one way
        mount(d, {peak, foot, high, left, right, lean, 5, 1.7f, 0.93f, 1.05f, 1.15f}, p, salt);
        const float from = peak - left - 2, to = peak + right + 3;
        for (int i = 0; i < 3; ++i) { // the water breaks at its foot
            const float a = from + (to - from) * (0.28f * static_cast<float>(i) + 0.1f * d.chance(salt + i)),
                        b = std::min(to + 3, a + (to - from) * (0.25f + 0.2f * d.chance(salt + 9 + i)));
            const float y = foot + high * 0.055f + 1.6f * d.chance(salt + 20 + i);
            d.line(curve({{a, y}, {(a + b) / 2, y + 1.3f}, {b, y - 0.4f}}, 5), 1.1f, foam, 0.2f, 0.2f, 0.75f);
            d.line(curve({{a + 1, y + 1.6f}, {(a + b) / 2, y + 2.8f}, {b + 2, y + 1.1f}}, 5), 0.65f, deep, 0.2f, 0.2f,
                   0.8f);
        }
    };
    switch (variant) {
    case 0: // three slabs leaning right
        shard(94, 62, 38, 30, 14, -0.1f, 1);
        shard(66, 66, 58, 36, 18, -0.05f, 3000);
        shard(44, 76, 34, 30, 22, 0.0f, 6000);
        break;
    case 1: // a long back, like a whale's
        shard(36, 48, 40, 18, 62, 0.35f, 1);
        shard(22, 53, 22, 14, 30, 0.3f, 3000);
        break;
    case 2: // one alone
        shard(24, 48, 42, 16, 26, 0.15f, 1);
        break;
    default: // a whole reef
        shard(58, 48, 42, 26, 22, 0.05f, 1);
        shard(104, 56, 46, 20, 28, 0.25f, 3000);
        shard(30, 66, 40, 20, 24, 0.1f, 6000);
        shard(76, 74, 42, 30, 26, 0.1f, 9000);
        shard(114, 84, 22, 20, 18, 0.1f, 12000);
    }
    return d.finish(parchment, color);
}

Model::Picture iceberg(float scale, bool parchment, std::uint32_t color, int variant) {
    struct Face {
        Path around;
        float light; // 1 faces the sun, 0 away from it
    };
    struct Berg {
        Spot size;
        Path under; // what shows of it through the water
        std::vector<Face> faces;
    };
    static const std::vector<Berg> kBergs = {
        // a tall one with two peaks
        {{100, 92},
         {{8, 64}, {92, 62}, {84, 74}, {66, 84}, {46, 88}, {26, 80}, {14, 72}},
         {{{{62, 30}, {72, 20}, {78, 40}, {70, 66}, {56, 66}}, 0.7f},
          {{{72, 20}, {84, 38}, {92, 62}, {70, 66}, {78, 40}}, 0.12f},
          {{{38, 5}, {28, 24}, {22, 44}, {34, 68}, {42, 40}}, 1},
          {{{38, 5}, {50, 22}, {62, 46}, {58, 67}, {34, 68}, {42, 40}}, 0.3f},
          {{{22, 44}, {12, 50}, {7, 64}, {18, 67}, {34, 68}}, 0.75f}}},
        // a flat one, as broken off a shelf of ice
        {{120, 66},
         {{7, 40}, {112, 40}, {104, 52}, {80, 61}, {44, 62}, {18, 54}},
         {{{{10, 20}, {34, 11}, {76, 9}, {108, 17}, {92, 25}, {58, 27}, {28, 26}}, 1},
          {{{10, 20}, {28, 26}, {30, 46}, {8, 41}}, 0.72f},
          {{{28, 26}, {58, 27}, {60, 48}, {30, 46}}, 0.5f},
          {{{58, 27}, {92, 25}, {94, 46}, {60, 48}}, 0.3f},
          {{{92, 25}, {108, 17}, {113, 39}, {94, 46}}, 0.08f}}},
        // a small one
        {{58, 52},
         {{6, 34}, {52, 34}, {44, 44}, {28, 48}, {13, 42}},
         {{{{26, 5}, {15, 18}, {6, 34}, {22, 38}, {29, 20}}, 0.95f},
          {{{26, 5}, {40, 16}, {52, 34}, {38, 38}, {22, 38}, {29, 20}}, 0.25f}}},
    };
    const auto pick = static_cast<std::size_t>(std::clamp(variant, 0, 2));
    const Berg& berg = kBergs[pick];
    const auto seed = static_cast<std::uint32_t>(1400 + variant * 10);
    Drawn d(berg.size.x, berg.size.y, scale, seed);
    const Tone ice = toneOf(color), white = toneOf(0xfafeff), shade = mix(lit(ice, 0.66f), toneOf(0x3f6f92), 0.35f),
               ink = mix(toneOf(0x17303f), ice, 0.1f);
    const float bottom = berg.size.y;
    d.fill(curve(berg.under, 4), [&](float x, float y) {
        return Ink{mix(ice, toneOf(0x4fa3b0), 0.45f),
                   (0.62f + 0.2f * paint::fbm(seed + 1, x / 9, y / 6)) * (1 - ease(bottom * 0.72f, bottom * 0.97f, y))};
    });
    int n = 0;
    for (const Face& f : berg.faces) {
        const int s = ++n * 40;
        // Edges of broken ice are never quite straight.
        Path around;
        for (std::size_t i = 0; i < f.around.size(); ++i) {
            const Spot a = f.around[i], b = f.around[(i + 1) % f.around.size()];
            for (int k = 0; k < 5; ++k) {
                const float t = static_cast<float>(k) / 5, x = a.x + (b.x - a.x) * t, y = a.y + (b.y - a.y) * t;
                // By place, so that faces that share an edge bend it the same way.
                around.push_back({x + 2.2f * (paint::noise(seed + 2, x / 4, y / 4) - 0.5f),
                                  y + 2.2f * (paint::noise(seed + 3, x / 4, y / 4) - 0.5f)});
            }
        }
        d.fill(around, [&](float x, float y) {
            const float streak = paint::fbm(seed + 4 + static_cast<std::uint32_t>(n), x / 3.5f, y / 13) - 0.5f;
            const float light = f.light + 0.7f * streak;
            return Ink{mix(mix(shade, ice, ease(-0.1f, 0.5f, light)), white, 0.85f * ease(0.45f, 1, light)), 1};
        });
        for (int i = 0; i < 4; ++i) { // cracks down the face
            const Spot a = spotAlong(around, (static_cast<float>(i) + d.chance(s + i)) / 4);
            const float len = 5 + 8 * d.chance(s + 10 + i);
            Path crack;
            for (int k = 0; k <= 4; ++k)
                crack.push_back({a.x + 1.8f * (d.chance(s + 20 + i * 5 + k) - 0.5f) +
                                     (d.chance(s + i) - 0.5f) * 0.4f * static_cast<float>(k),
                                 a.y + len * static_cast<float>(k) / 4});
            bool inside = true; // only those that stay on this face
            for (std::size_t k = 1; k < crack.size(); ++k) {
                bool in = false;
                for (std::size_t q = 0; q < around.size(); ++q) {
                    const Spot u = around[q], v = around[(q + 1) % around.size()];
                    if ((u.y <= crack[k].y) != (v.y <= crack[k].y) &&
                        crack[k].x < u.x + (v.x - u.x) * (crack[k].y - u.y) / (v.y - u.y))
                        in = !in;
                }
                inside = inside && in;
            }
            if (inside) d.line(crack, 0.55f, ink, 1, 0.1f, 0.6f);
        }
        around.push_back(around.front());
        d.line(around, 1, ink, 1, 1, 0.9f);
    }
    const Tone foam = toneOf(0xe6f4f5);
    for (int i = 0; i < 6; ++i) { // the water around it
        const float a = berg.size.x * (0.05f + 0.14f * static_cast<float>(i)),
                    b = a + berg.size.x * (0.13f + 0.08f * d.chance(i + 900));
        const float low = berg.under.front().y +
                          berg.size.y * 0.07f * (1 + 0.5f * std::sin(kPi * (a + b) / 2 / berg.size.x)) +
                          1.5f * d.chance(i + 920);
        d.line(curve({{a, low}, {(a + b) / 2, low + 1.5f}, {b, low - 0.2f}}, 6), 1.1f, foam, 0.2f, 0.2f, 0.85f);
    }
    return d.finish(parchment, color);
}

Model::Picture paleWhirlpool(float scale, bool parchment, std::uint32_t color, int variant) {
    Drawn d(124, 78, scale, 1500 + static_cast<std::uint32_t>(variant));
    const Tone pale = parchment ? toneOf(0xf3e8cd) : mix(toneOf(color), toneOf(0xffffff), 0.3f),
               ink = mix(toneOf(0x1c2b34), toneOf(color), 0.1f);
    const float spin = variant ? -1.0f : 1.0f;
    const Spot c{62, 39};
    Path oval;
    for (int i = 0; i < 60; ++i)
        oval.push_back({c.x + 59 * std::cos(2 * kPi * static_cast<float>(i) / 60),
                        c.y + 37 * std::sin(2 * kPi * static_cast<float>(i) / 60)});
    d.fill(oval, [&](float x, float y) {
        const float u = (x - c.x) / 58, v = (y - c.y) / 36, r = std::hypot(u, v),
                    a = std::atan2(v, u) + spin * 2.4f * std::log(r + 0.04f);
        const float arms = 0.5f + 0.5f * std::sin(a * 5),
                    cloud = paint::fbm(1501, std::cos(a) * 3 + 5, std::sin(a) * 3 + r * 4);
        const float solid = (1 - ease(0.35f, 1, r + 0.16f * (cloud - 0.5f))) * (0.55f + 0.25f * arms + 0.2f * cloud);
        return Ink{mix(pale, ink, 0.75f * (1 - ease(0.02f, 0.13f, r))), solid};
    });
    for (int i = 0; i < 22; ++i) { // the water's lines, broken toward the outside
        const float turn = 2 * kPi * (static_cast<float>(i) + 0.5f * d.chance(i)) / 22,
                    from = i % 3 == 0 ? 0.03f : 0.16f + 0.3f * d.chance(i + 30), to = 0.62f + 0.38f * d.chance(i + 60);
        Path line;
        float gap = 0;
        for (int s = 0; s <= 46; ++s) {
            const float r = from + (to - from) * static_cast<float>(s) / 46,
                        a = turn - spin * 1.75f * std::log(r + 0.05f);
            const Spot at{c.x + 58 * r * std::cos(a), c.y + 36 * r * std::sin(a) + 3 * (1 - ease(0, 0.4f, r))};
            const bool broken = r > 0.5f && d.chance(i * 50 + s / 4 + 200) < 0.34f;
            if (!broken) line.push_back(at);
            if ((broken || s == 46) && line.size() > 1) {
                d.line(line, 0.95f - 0.35f * r, ink, gap > 0 ? 0.3f : 0.6f, 0.25f, 0.9f);
                ++gap;
            }
            if (broken) line.clear();
        }
    }
    return d.finish(parchment, color);
}

} // namespace dnd::stamps
