// Fog, sharp rocks in the sea, icebergs and a pale whirlpool (#556).

#include "core/stamp_drawn.h"
#include "core/stamp_ranges.h"
#include "core/stamp_sea.h"
#include "core/world_paint_piece.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace dnd::stamps {

// A soft bank of fog, never with a hard end.
Model::Picture fogBank(float scale, bool parchment, std::uint32_t color, int v) {
    const Tone fog = toneOf(color), base = parchment ? mix(toneOf(0xf3e8cd), fog, 0.25f) : fog;
    const auto seed = static_cast<std::uint32_t>(3100 + v * 17);
    return flat(170, 90, scale, [=](float x, float y, Tone& c) {
        const float u = (x - 85) / 78, w = (y - 45) / 38;
        const float drift = paint::fbm(seed, x / 34, y / 24), fine = paint::fbm(seed + 1, x / 12, y / 9);
        c = mix(base, toneOf(0xffffff), ease(0.35f, 0.75f, drift) * 0.3f);
        const float far = std::hypot(u, w) + 0.95f * (drift - 0.5f) + 0.2f * (fine - 0.5f);
        return 0.78f * (1 - ease(0.25f, 1, far)) * (1 - ease(0.86f, 1, std::max(std::abs(u), std::abs(w)))) *
               (0.7f + 0.5f * drift);
    });
}

namespace {
// A slab of rock that leans, streaked along its length.
void slab(Drawn& d, float x, float foot, float w, float h, float lean, const PenColors& p, int z, float peak = 0.2f) {
    const auto P = [&](float u, float v) {
        return Spot{x + u * w + lean * v * h +
                        sway(d, z + static_cast<int>(u * 50) + static_cast<int>(v * 91) + 60, .018f * w),
                    foot - v * h + sway(d, z + static_cast<int>(u * 70) + static_cast<int>(v * 37) + 160, .02f * h)};
    };
    // Every one has shoulders of its own, at `t` of the way from its foot to the peak.
    const auto shoulder = [&](float from, float t, float v, int n) {
        return P(from + (peak - from) * (t + sway(d, z + 200 + n, .06f)), v + sway(d, z + 210 + n, .10f));
    };
    const float notch = d.chance(z + 230) < .45f ? .16f : 0; // some have a second, lower peak
    const Spot tip = P(peak, 1.06f);
    const Path back = shaky({P(-.5f, 0), shoulder(-.5f, .15f, .25f, 1), shoulder(-.5f, .38f, .47f, 2),
                             shoulder(-.5f, .58f, .70f, 3), shoulder(-.5f, .82f, .87f, 4), tip},
                            3, d, z + 300, .018f * h),
               front = shaky({tip, shoulder(.5f, .76f, .80f - notch, 5), shoulder(.5f, .52f, .58f + notch, 6),
                              shoulder(.5f, .30f, .40f, 7), P(.44f, .18f), P(.50f, 0)},
                             3, d, z + 400, .018f * h),
               base = shaky({P(.50f, 0), P(.30f, -.07f), P(.06f, -.03f), P(-.18f, -.08f), P(-.36f, -.01f), P(-.5f, 0)},
                            3, d, z + 500, .01f * h);
    Path all = back;
    all.insert(all.end(), front.begin(), front.end());
    all.insert(all.end(), base.begin(), base.end());
    std::vector<Path> cut;
    cut.reserve(3);
    const float ends[3] = {-.26f, .02f, .27f};
    for (int i = 0; i < 3; ++i) {
        const Spot top = i == 0 ? spotAlong(back, .84f) : i == 1 ? tip : spotAlong(front, .2f);
        const float end = ends[i] + sway(d, z + 240 + i, .07f), start = peak + .14f * static_cast<float>(i - 1);
        cut.push_back(
            shaky({top, P(start + (end - start) * .35f, .62f), P(start + (end - start) * .72f, .30f), P(end, -.02f)}, 3,
                  d, z + 600 + i * 40, .022f * h));
    }
    const float ang = std::atan2(h * .95f, w * .62f + lean * h), ca = std::cos(ang), sa = std::sin(ang);
    d.fill(all, [&](float X, float Y) {
        int f = 0;
        for (int i = 0; i < 3; ++i) {
            const Near n = nearest(cut[i], X, Y);
            const Spot q = spotAlong(cut[i], n.along);
            if (X > q.x) f = i + 1;
        }
        const float along = X * ca - Y * sa, cross = X * sa + Y * ca;
        const float st = paint::fbm(static_cast<std::uint32_t>(z) + 7, along / (.28f * h), cross / (.035f * h)),
                    big = paint::fbm(static_cast<std::uint32_t>(z) + 8, along / (.5f * h), cross / (.16f * h));
        static const float own[4] = {.62f, .40f, .70f, .22f};
        const float u = (foot - Y) / h;
        float l = own[f] + .9f * (st - .5f) + .8f * (big - .5f) + .12f * (u - .5f);
        if (d.speck(X, Y, 2) > .9f) l += .15f;
        Tone t = l < .42f ? mix(p.dark, p.main, ease(-.05f, .42f, l)) : mix(p.main, p.pale, ease(.42f, .95f, l));
        return Ink{t, 1};
    });
    const float W = std::max(1.f, .022f * h + .3f);
    for (int i = 0; i < 3; ++i) d.line(cut[i], W * .8f, p.line, 1, .3f, .9f);
    for (int i = 0; i < 7; ++i) {
        const float u = -.38f + .8f * d.chance(z + 700 + i), v = .05f + .35f * d.chance(z + 710 + i),
                    len = .12f + .2f * d.chance(z + 720 + i);
        const Spot a = P(u * (1 - v * .6f), v);
        d.line({a,
                {a.x + ca * len * h * .5f, a.y - sa * len * h * .5f},
                {a.x + ca * len * h + sway(d, z + 730 + i, 1), a.y - sa * len * h}},
               W * .5f, p.line, .3f, .1f, .7f);
    }
    d.line(back, W * 1.25f, p.line, .7f, 1);
    d.line(front, W * 1.25f, p.line, 1, .6f);
    d.line(base, W * .8f, p.line, .5f, .5f, .8f);
    for (int i = 0; i < 4; ++i) {
        const float a = x - w * .56f + w * 1.1f * d.chance(z + 800 + i),
                    y = foot + h * (.06f + .10f * d.chance(z + 810 + i));
        d.line({{a, y}, {a + w * .06f, y + .5f}, {a + w * .12f, y - .2f}}, .8f, toneOf(0x1a2c34), .2f, .2f, .6f);
    }
}
} // namespace

Model::Picture seaRocks(float scale, bool parchment, std::uint32_t color, int v) {
    static constexpr std::array<Spot, 8> kSizes = {
        {{124, 92}, {124, 70}, {58, 64}, {140, 104}, {116, 74}, {96, 104}, {132, 62}, {126, 96}}};
    const Spot size = kSizes[static_cast<std::size_t>(std::clamp(v, 0, 7))];
    Drawn d(size.x, size.y, scale, static_cast<std::uint32_t>(1300 + v * 29));
    const Tone m = toneOf(color);
    const PenColors p{mix(m, toneOf(0xb4b6b4), .55f), m, lit(m, .42f), toneOf(0x15181b)};
    switch (v) {
    case 0: // three, leaning together
        slab(d, 44, 58, 52, 46, .30f, p, 1);
        slab(d, 84, 66, 58, 54, .28f, p, 3000, .1f);
        slab(d, 40, 82, 60, 38, .35f, p, 6000, .3f);
        break;
    case 1: slab(d, 62, 56, 110, 44, .05f, p, 1, .22f); break; // a long back
    case 2: slab(d, 28, 56, 40, 44, .25f, p, 1); break;        // one alone
    case 3:                                                    // a reef
        slab(d, 84, 52, 56, 42, .30f, p, 1, .05f);
        slab(d, 42, 62, 60, 48, .32f, p, 3000);
        slab(d, 106, 78, 50, 46, .22f, p, 6000, .3f);
        slab(d, 66, 94, 70, 42, .35f, p, 9000, .15f);
        break;
    case 4: // a whale's back with its calves
        slab(d, 48, 50, 84, 40, -.10f, p, 1, -.25f);
        slab(d, 92, 60, 38, 26, .2f, p, 3000, -.1f);
        slab(d, 62, 66, 30, 15, .1f, p, 6000, .3f);
        break;
    case 5: // teeth, close together
        slab(d, 36, 56, 34, 50, -.18f, p, 1, -.1f);
        slab(d, 62, 62, 36, 58, .10f, p, 3000, .1f);
        slab(d, 30, 82, 42, 44, -.25f, p, 6000, -.2f);
        slab(d, 62, 94, 50, 36, .25f, p, 9000, .25f);
        break;
    case 6: // low ones, half under
        slab(d, 32, 34, 46, 22, .4f, p, 1, .3f);
        slab(d, 92, 38, 60, 27, -.3f, p, 3000, -.3f);
        slab(d, 54, 54, 62, 20, .3f, p, 6000, 0);
        break;
    default: // one that split in two
        slab(d, 40, 62, 62, 54, -.22f, p, 1, .22f);
        slab(d, 90, 68, 56, 50, .30f, p, 3000, -.28f);
        slab(d, 64, 88, 48, 24, .1f, p, 6000, -.05f);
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
