// Ships as pen drawings (#556): a small striped sail, a ghost ship, and wrecks stuck on rocks.

#include "core/stamp_drawn.h"
#include "core/stamp_sea.h"
#include "core/world_paint_piece.h"

#include <algorithm>
#include <cmath>

namespace dnd::stamps {

namespace {

struct Ship { // the pen and what it draws on
    Drawn& d;
    PenColors wood;
    float pen;
    int salt = 0;

    // A hull between its upper edge and its keel, both from left to right, with planks along it. A ragged end is broken
    // off.
    void hull(const Path& upper, const Path& keel, bool raggedLeft, bool raggedRight) {
        const int s = salt += 300;
        const Path top = curve(upper, 6), low = curve(keel, 6);
        Path around = top;
        const auto tear = [&](Spot a, Spot b, int k) {
            for (int i = 1; i < 8; ++i) {
                const float t = static_cast<float>(i) / 8,
                            out = (i % 2 ? 1.0f : -0.6f) * (1.4f + 2.6f * d.chance(s + k + i));
                around.push_back({a.x + (b.x - a.x) * t + out, a.y + (b.y - a.y) * t});
            }
        };
        if (raggedRight) tear(top.back(), low.back(), 0);
        around.insert(around.end(), low.rbegin(), low.rend());
        if (raggedLeft) tear(low.front(), top.front(), 20);
        d.fill(around, [&](float x, float y) {
            const Near a = nearest(top, x, y), b = nearest(low, x, y);
            const float k = a.far / std::max(0.01f, a.far + b.far), plank = std::floor(k * 5);
            const float grain =
                paint::fbm(static_cast<std::uint32_t>(s) + static_cast<std::uint32_t>(plank), a.along * 16, k * 9) -
                0.5f;
            const float light = 0.75f - 0.75f * k + 0.9f * grain +
                                0.18f * (paint::unitOf(paint::hashOf(77, s, static_cast<int>(plank))) - 0.5f);
            Tone t =
                mix(mix(wood.dark, wood.main, ease(-0.1f, 0.4f, light)), wood.pale, 0.55f * ease(0.5f, 1.1f, light));
            return Ink{mix(t, toneOf(0x4d5a3a), 0.35f * ease(0.7f, 1, k)), 1}; // weed near the water
        });
        for (int i = 1; i < 5; ++i) {
            Path seam;
            for (int q = 0; q <= 16; ++q) {
                const float t = 0.02f + 0.96f * static_cast<float>(q) / 16, k = static_cast<float>(i) / 5;
                const Spot a = spotAlong(top, t), b = spotAlong(low, t);
                seam.push_back({a.x + (b.x - a.x) * k, a.y + (b.y - a.y) * k});
            }
            d.line(seam, pen * 0.55f, wood.line, 0.5f, 0.3f, 0.75f);
        }
        around.push_back(around.front());
        d.line(around, pen, wood.line, 1, 1, 0.95f);
        Path rail = top; // the rail
        for (Spot& q : rail) q.y += 1.6f;
        d.line(rail, pen * 0.8f, wood.line, 0.8f, 0.8f, 0.85f);
    }
    void beam(Spot a, Spot b, float w0, float w1, bool broken = true) {
        const int s = salt += 40;
        const float dx = b.x - a.x, dy = b.y - a.y, l = std::hypot(dx, dy), nx = -dy / l, ny = dx / l;
        Path around = {{a.x + nx * w0, a.y + ny * w0}, {b.x + nx * w1, b.y + ny * w1}};
        if (broken) around.push_back({b.x + dx / l * 2.2f * d.chance(s), b.y + dy / l * 2.2f * d.chance(s)});
        around.push_back({b.x - nx * w1, b.y - ny * w1}), around.push_back({a.x - nx * w0, a.y - ny * w0});
        d.fill(around, [&](float x, float y) {
            const float across =
                ((x - a.x) * nx + (y - a.y) * ny) * (nx < 0 || (nx == 0 && ny < 0) ? -1.0f : 1.0f) / w0;
            return Ink{mix(mix(wood.pale, wood.main, ease(-1, 0, across)), wood.dark, ease(0, 1.1f, across)), 1};
        });
        around.push_back(around.front());
        d.line(around, pen * 0.85f, wood.line, 1, 1, 0.95f);
    }
    void rope(Spot a, Spot b, float sag) {
        d.line(curve({a, {(a.x + b.x) / 2, (a.y + b.y) / 2 + sag}, b}, 10), pen * 0.6f, wood.line, 0.9f, 0.9f, 0.85f);
    }
    void hole(const Path& around) { // dark inside
        d.fill(around, mix(toneOf(0x17100c), wood.dark, 0.15f));
        Path edge = around;
        edge.push_back(around.front());
        d.line(edge, pen * 0.8f, wood.line, 1, 1, 0.95f);
    }
    void rock(Spot c, float r) { // pale, cut in flat faces
        const int s = salt += 50;
        const PenColors p = penColors(0xa7a89c, 0xf2f0e4);
        Path around;
        for (int i = 0; i < 7; ++i) {
            const float a = 2 * kPi * (static_cast<float>(i) + 0.45f * (d.chance(s + i) - 0.5f)) / 7 - 0.3f,
                        q = r * (0.85f + 0.3f * d.chance(s + 10 + i));
            around.push_back({c.x + q * std::cos(a), std::min(c.y + r * 0.62f, c.y + q * 1.05f * std::sin(a))});
        }
        const Spot ridge{c.x + r * 0.15f, c.y - r * 0.25f};
        for (std::size_t i = 0; i < around.size(); ++i) {
            const Spot a = around[i], b = around[(i + 1) % around.size()];
            const float side = ((a.x + b.x) / 2 - c.x + (a.y + b.y) / 2 - c.y) / r;
            const Tone t = mix(mix(p.pale, p.main, ease(-1.2f, 0.2f, side)), p.dark, ease(0.1f, 1.5f, side));
            d.fill({a, b, ridge}, [&](float x, float y) {
                return Ink{lit(t, 0.9f + 0.2f * paint::fbm(static_cast<std::uint32_t>(s), x / 2, y / 2)), 1};
            });
            if (i % 2 == 0) d.line({a, ridge}, pen * 0.6f, p.line, 0.9f, 0.4f, 0.8f);
        }
        around.push_back(around.front());
        d.line(around, pen, p.line, 1, 1, 0.95f);
    }
    void water(float from, float to, float y, float deep = 1) { // lines on it, around what stands there
        const int s = salt += 60;
        const Tone dark = toneOf(0x14232c), foam = toneOf(0xcfe2e4);
        for (int i = 0; i < 7; ++i) {
            const float a = from + (to - from) * (static_cast<float>(i) / 7 + 0.06f * (d.chance(s + i) - 0.5f)),
                        b = a + (to - from) * (0.14f + 0.1f * d.chance(s + 10 + i)),
                        v = y + deep * 3.2f * (d.chance(s + 20 + i) - 0.3f);
            d.line(curve({{a, v}, {(a * 2 + b) / 3, v + 1.1f}, {(a + b * 2) / 3, v - 0.2f}, {b, v + 0.6f}}, 5),
                   pen * (i % 3 ? 0.9f : 1.1f), i % 3 ? dark : foam, 0.2f, 0.2f, 0.85f);
        }
    }
    // A sail between its corners, filled by the wind toward the left; `stripe` 0 is plain, `torn` how ragged its foot
    // is.
    void sail(Spot tl, Spot tr, Spot br, Spot bl, float belly, const PenColors& cloth, Tone stripe, int stripes,
              float torn) {
        const int s = salt += 80;
        const Path left = curve({tl, {(tl.x + bl.x) / 2 - belly, (tl.y + bl.y) / 2}, bl}, 8),
                   right = curve({tr, {(tr.x + br.x) / 2 - belly, (tr.y + br.y) / 2}, br}, 8);
        Path foot;
        for (int i = 0; i <= 14; ++i) {
            const float t = static_cast<float>(i) / 14;
            foot.push_back({bl.x + (br.x - bl.x) * t,
                            bl.y + (br.y - bl.y) * t - std::sin(kPi * t) * belly * 0.4f -
                                (i > 0 && i < 14 ? torn * (i % 2 ? 0.25f : 1.0f) * d.chance(s + i) : 0)});
        }
        Path around = left;
        around.insert(around.end(), foot.begin(), foot.end());
        around.insert(around.end(), right.rbegin(), right.rend());
        d.fill(around, [&](float x, float y) {
            const Near a = nearest(left, x, y), b = nearest(right, x, y);
            const float u = a.far / std::max(0.01f, a.far + b.far), v = a.along;
            const float fold = paint::fbm(static_cast<std::uint32_t>(s), u * 5, v * 2) - 0.5f,
                        light = 0.95f - 0.75f * u + 0.8f * fold - 0.2f * v;
            Tone t = mix(mix(cloth.dark, cloth.main, ease(-0.2f, 0.35f, light)), cloth.pale, ease(0.3f, 0.95f, light));
            if (stripes && static_cast<int>(u * static_cast<float>(stripes)) % 2 == 0)
                t = lit(stripe, 0.65f + 0.5f * std::clamp(light, 0.0f, 1.0f));
            return Ink{t, 1};
        });
        for (int i = 0; i < 3; ++i) {
            const float u = 0.25f + 0.25f * static_cast<float>(i);
            const Spot a = spotAlong(left, 0.04f), b = spotAlong(right, 0.04f), c = spotAlong(left, 0.5f),
                       e = spotAlong(right, 0.5f);
            d.line(curve({{a.x + (b.x - a.x) * u, a.y + (b.y - a.y) * u},
                          {c.x + (e.x - c.x) * (u - 0.05f), (a.y + c.y) / 2},
                          {c.x + (e.x - c.x) * u, c.y}},
                         5),
                   pen * 0.45f, cloth.line, 0.8f, 0.1f, 0.6f);
        }
        around.push_back(around.front());
        d.line(around, pen * 0.9f, cloth.line, 1, 1, 0.95f);
    }
    void jib(Spot top, Spot low, Spot back, const PenColors& cloth) { // three corners
        const Path edge = curve({top, {(top.x + low.x) / 2 - 1.5f, (top.y + low.y) / 2 + 1}, low}, 8),
                   foot = curve({low, {(low.x + back.x) / 2, (low.y + back.y) / 2 - 2}, back}, 6),
                   lee = curve({back, {(back.x + top.x) / 2 - 2.5f, (back.y + top.y) / 2}, top}, 8);
        Path around = edge;
        around.insert(around.end(), foot.begin(), foot.end()), around.insert(around.end(), lee.begin(), lee.end());
        d.fill(around, [&](float x, float y) {
            const float u = nearest(edge, x, y).far / std::max(1.0f, std::hypot(back.x - low.x, back.y - low.y) * 0.6f);
            return Ink{mix(cloth.pale, cloth.main, ease(0.1f, 1, u + 0.3f * (paint::fbm(91, x / 5, y / 7) - 0.5f))), 1};
        });
        around.push_back(around.front());
        d.line(around, pen * 0.9f, cloth.line, 1, 1, 0.95f);
    }
};

} // namespace

Model::Picture stripedBoat(float scale, bool parchment, std::uint32_t color, int variant) {
    Drawn d(64, 66, scale, 1600 + static_cast<std::uint32_t>(variant));
    Ship s{d, penColors(0x7d4a30, 0xd9a97c), 1.0f};
    PenColors cloth = penColors(0xe2cfb4, 0xfffaf0);
    cloth.line = toneOf(0x4a2a20);
    const Tone stripe = toneOf(color);
    if (variant == 0) { // a square sail
        s.rope({31, 7}, {9, 46}, 0), s.rope({31, 7}, {56, 37}, 0);
        s.beam({32, 50}, {30.5f, 5}, 1.1f, 0.8f, false);
        s.sail({17, 10}, {39, 12}, {43, 36}, {20, 39}, 3, cloth, stripe, 7, 0);
        s.beam({14, 9}, {42, 12.3f}, 0.9f, 0.9f, false);
    } else { // a slanted one
        s.rope({46, 2}, {57, 36}, 1);
        s.beam({32, 50}, {32, 14}, 1.1f, 0.8f, false);
        s.sail({19, 33}, {44, 4}, {52, 35}, {22, 41}, 2, cloth, stripe, 7, 0);
        s.beam({16, 36}, {46, 2}, 0.9f, 0.7f, false);
    }
    s.hull({{7, 44}, {18, 49}, {34, 49.5f}, {48, 44}, {57, 35}}, {{9, 48}, {17, 57}, {33, 60}, {48, 57}, {57, 41}},
           false, false);
    for (int i = 0; i < 4; ++i) { // shields along it
        const Spot c{19.0f + 7.5f * static_cast<float>(i), 51.5f - (i == 3 ? 2.2f : 0.0f)};
        d.fill(circle(c, 2.3f, 14), i % 2 ? toneOf(0xd9bf93) : stripe);
        Path ring = circle(c, 2.3f, 14);
        ring.push_back(ring.front());
        d.line(ring, 0.6f, s.wood.line, 1, 1, 0.9f);
    }
    s.water(4, 54, 60);
    return d.finish(parchment, color);
}

Model::Picture ghostShip(float scale, bool parchment, std::uint32_t color, int variant) {
    Drawn d(106, 92, scale, 1700 + static_cast<std::uint32_t>(variant));
    PenColors cloth = penColors(color, 0xe4f2e8), wood = penColors(color, 0xa9c8ae);
    wood = {lit(wood.main, 0.9f), lit(wood.main, 0.62f), lit(wood.main, 0.36f),
            mix(toneOf(0x16281f), toneOf(color), 0.12f)};
    cloth.line = wood.line;
    Ship s{d, wood, 0.95f};
    const float torn = variant ? 11.0f : 5.0f;
    s.beam({16, 62}, {2, 66}, 1.2f, 0.7f, false);
    s.beam({36, 64}, {35, 15}, 1.5f, 1, false);
    if (variant)
        s.beam({68, 58}, {70, 29}, 1.6f, 1.2f);
    else
        s.beam({68, 58}, {68, 5}, 1.6f, 1, false);
    s.jib({34, 18}, {4, 65}, {25, 58}, cloth);
    if (!variant) s.jib({35, 32}, {15, 63}, {31, 59}, cloth);
    s.sail({27, 17}, {43, 15}, {45, 30}, {25, 32}, 3, cloth, {}, 0, torn * 0.6f);
    s.sail({24, 34}, {46, 32}, {49, 53}, {24, 55}, 4, cloth, {}, 0, torn);
    if (variant) {
        s.beam({58, 34}, {80, 25}, 0.9f, 0.7f); // the yard hangs, and what is left of its sail
        s.sail({59, 35}, {78, 27}, {80, 42}, {62, 50}, 2, cloth, {}, 0, 13);
        s.rope({35, 16}, {70, 30}, 7);
    } else {
        s.sail({60, 8}, {75, 6}, {78, 21}, {58, 23}, 3, cloth, {}, 0, torn * 0.6f);
        s.sail({57, 25}, {79, 23}, {83, 46}, {57, 48}, 4, cloth, {}, 0, torn);
        s.rope({35, 15}, {68, 6}, 5), s.rope({68, 6}, {92, 46}, 2);
    }
    s.hull({{14, 60}, {30, 65}, {56, 63}, {76, 55}, {94, 46}}, {{17, 64}, {28, 77}, {54, 81}, {78, 77}, {93, 54}},
           false, false);
    for (int i = 0; i < 5; ++i) { // lights in its ports
        const Spot c{38.0f + 9 * static_cast<float>(i), 70.5f - 1.0f * static_cast<float>(i * i) * 0.3f};
        d.fill({{c.x - 1.3f, c.y - 1}, {c.x + 1.3f, c.y - 1.4f}, {c.x + 1.3f, c.y + 1}, {c.x - 1.3f, c.y + 1.4f}},
               mix(cloth.pale, toneOf(0xf4ffd8), 0.6f));
    }
    // You can see through it, most of all where it meets the water.
    d.fade([&](float x, float y) {
        return 0.9f - 0.62f * ease(64, 83, y + 7 * (paint::fbm(1701, x / 9, y / 4) - 0.5f)) -
               0.12f * paint::fbm(1702, x / 14, y / 14);
    });
    const Tone mist = cloth.pale;
    for (int i = 0; i < 9; ++i) {
        const float a = 8 + 9 * static_cast<float>(i) + 6 * d.chance(i + 700), b = a + 14 + 12 * d.chance(i + 720),
                    y = 79 + 9 * d.chance(i + 740);
        d.line(curve({{a, y}, {(a + b) / 2, y - 1.6f}, {b, y + 0.6f}}, 6), 1.5f, mist, 0.1f, 0.1f, 0.4f);
    }
    return d.finish(parchment, color);
}

Model::Picture wreckOnRocks(float scale, bool parchment, std::uint32_t color, int variant) {
    static constexpr std::array<Spot, 4> kSizes = {{{110, 94}, {108, 76}, {108, 70}, {100, 72}}};
    const Spot size = kSizes[static_cast<std::size_t>(std::clamp(variant, 0, 3))];
    Drawn d(size.x, size.y, scale, 1800 + static_cast<std::uint32_t>(variant) * 7);
    Ship s{d, penColors(color, 0xd3ab86), 1.1f};
    if (variant == 0) { // heeled over, its high stern to the left
        s.rope({25, 7}, {13, 36}, 1), s.rope({25, 7}, {20, 34}, 1);
        s.hull({{9, 37}, {28, 42}, {36, 53}, {56, 60}, {78, 64}, {95, 66}},
               {{8, 58}, {20, 69}, {42, 78}, {66, 82}, {84, 77}, {96, 68}}, false, false);
        s.hull({{9, 34}, {16, 32}, {27, 36}, {31, 43}}, {{10, 47}, {17, 51}, {26, 54}, {32, 54}}, false,
               false); // the castle on it
        for (int i = 0; i < 3; ++i)
            s.hole({{13.0f + 5 * static_cast<float>(i), 41.0f + 1.5f * static_cast<float>(i)},
                    {16.0f + 5 * static_cast<float>(i), 42.0f + 1.5f * static_cast<float>(i)},
                    {16.0f + 5 * static_cast<float>(i), 46.0f + 1.5f * static_cast<float>(i)},
                    {13.0f + 5 * static_cast<float>(i), 45.0f + 1.5f * static_cast<float>(i)}});
        s.hole({{47, 65},
                {53, 63},
                {58, 66},
                {66, 65},
                {74, 69},
                {80, 68},
                {76, 74},
                {70, 73},
                {64, 77},
                {58, 72},
                {52, 73}});
        s.beam({47, 64}, {24, 4}, 2, 1.4f);
        s.beam({64, 66}, {93, 48}, 1.5f, 1), s.beam({88, 69}, {106, 64}, 1.4f, 1);
        s.rope({26, 8}, {91, 49}, 15), s.rope({29, 16}, {80, 56}, 13);
        s.rock({21, 72}, 8), s.rock({60, 83}, 7.5f), s.rock({69, 85}, 4.5f);
        s.water(6, 40, 77), s.water(34, 92, 86, 2);
    } else if (variant == 1) { // broken in two, its masts crossed
        s.beam({60, 62}, {42, 9}, 1.7f, 1.3f), s.beam({37, 60}, {57, 14}, 1.7f, 1.2f);
        s.beam({17, 32}, {7, 5}, 1.6f, 1.1f);
        s.hull({{11, 25}, {20, 37}, {33, 46}, {43, 54}}, {{15, 42}, {20, 54}, {28, 63}, {42, 64}}, false, true);
        s.hull({{66, 41}, {80, 36}, {95, 29}}, {{64, 64}, {80, 65}, {94, 60}}, true, false);
        s.hull({{70, 32}, {84, 27}, {97, 22}}, {{69, 42}, {84, 38}, {98, 32}}, false, false);
        for (const float x : {78.0f, 87.0f})
            s.hole({{x - 2, 34 - (x - 78) * 0.35f},
                    {x + 2, 32.6f - (x - 78) * 0.35f},
                    {x + 2, 36.4f - (x - 78) * 0.35f},
                    {x - 2, 37.8f - (x - 78) * 0.35f}});
        s.beam({22, 55}, {44, 29}, 1.5f, 1);
        s.rock({19, 62}, 7.5f), s.rock({46, 64}, 5.5f), s.rock({56, 62}, 7);
        s.water(3, 96, 67);
    } else if (variant == 2) { // long and low, only ribs in its middle
        s.beam({33, 38}, {20, 10}, 1.6f, 1.2f), s.beam({68, 32}, {55, 13}, 1.6f, 1.2f),
            s.beam({77, 29}, {81, 6}, 1.6f, 1.2f);
        for (const float y : {41.0f, 48.0f}) s.beam({44, y}, {64, y - 1}, 0.9f, 0.9f);
        for (const float x : {48.0f, 53.0f, 58.0f})
            s.beam({x, 58}, {x - 0.5f, 35 + 4 * d.chance(static_cast<int>(x))}, 1, 0.9f);
        s.hull({{14, 40}, {28, 38}, {46, 34}}, {{16, 52}, {28, 58}, {47, 59}}, false, true);
        s.hull({{62, 33}, {78, 27}, {97, 30}}, {{60, 59}, {78, 59}, {94, 48}}, true, false);
        s.beam({18, 43}, {3, 37}, 1.3f, 0.9f);
        for (const float x : {73.0f, 82.0f})
            s.hole({{x - 1.8f, 36}, {x + 1.8f, 35.6f}, {x + 1.8f, 39}, {x - 1.8f, 39.4f}});
        s.rock({29, 56}, 7.5f), s.rock({80, 56}, 7);
        s.water(6, 98, 61);
    } else { // its bow rears up, the rest is gone
        s.beam({24, 24}, {5, 6}, 1.6f, 1.1f);
        s.hull({{14, 20}, {28, 27}, {44, 30}, {58, 34}}, {{20, 44}, {26, 56}, {38, 61}, {52, 61}}, false, true);
        for (int i = 0; i < 4; ++i)
            d.fill(circle({24.0f + 7 * static_cast<float>(i), 32.5f + 1.4f * static_cast<float>(i)}, 1.5f, 10),
                   toneOf(0x1d140f));
        s.hull({{60, 27}, {64, 36}, {70, 44}}, {{58, 60}, {64, 62}, {72, 61}}, true, true);
        s.beam({68, 48}, {88, 43}, 1.4f, 1.3f), s.beam({88, 42.4f}, {95, 56}, 1.4f, 1);
        s.rock({21, 55}, 9), s.rock({42, 60}, 6.5f), s.rock({71, 60}, 7);
        s.water(4, 90, 64);
    }
    return d.finish(parchment, color);
}

} // namespace dnd::stamps
