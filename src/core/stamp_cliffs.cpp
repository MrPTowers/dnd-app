// Cliffs, the edge of a drop, a low lip of rock and a cave as colored pen drawings (#548).

#include "core/stamp_drawn.h"
#include "core/stamp_ranges.h"
#include "core/world_paint_piece.h"

#include <algorithm>
#include <cmath>

namespace dnd::stamps {

namespace {
struct Cell {
    float f1, f2, cx, cy;
    int id;
};
Cell cellAt(std::uint32_t seed, float x, float y) {
    Cell c{9, 9, 0, 0, 0};
    const int ix = paint::floorOf(x), iy = paint::floorOf(y);
    for (int j = -1; j <= 1; ++j)
        for (int i = -1; i <= 1; ++i) {
            const int X = ix + i, Y = iy + j;
            const float px = X + .12f + .76f * paint::unitOf(paint::hashOf(seed, X, Y)),
                        py = Y + .12f + .76f * paint::unitOf(paint::hashOf(seed + 1, X, Y));
            const float e = std::hypot(x - px, y - py);
            if (e < c.f1) {
                c.f2 = c.f1;
                c.f1 = e;
                c.cx = px;
                c.cy = py;
                c.id = static_cast<int>(paint::hashOf(seed + 2, X, Y) & 0xffff);
            } else
                c.f2 = std::min(c.f2, e);
        }
    return c;
}
} // namespace

// A wall of cracked blocks, with grass on its ledges.
Model::Picture rockWall(float scale, bool parchment, std::uint32_t color, int v, std::uint32_t ground) {
    const std::uint32_t sd = static_cast<std::uint32_t>(7100 + v * 61);
    Drawn d(150, 80, scale, sd);
    const Tone m = toneOf(color), pale = mix(m, toneOf(0xc9c2b2), .50f), dark = lit(m, .50f),
               ink = mix(lit(m, .25f), toneOf(0x15110e), .3f),
               moss = ground ? lit(toneOf(ground), 1.15f) : toneOf(0x9c8636),
               moss2 = ground ? lit(toneOf(ground), .74f) : toneOf(0x6a5c24);
    auto crag = [&](float x, std::uint32_t q, float a) {
        return a * (paint::noise(sd + q, x / 9, 1) - .5f) + a * .55f * (paint::noise(sd + q + 1, x / 3.2f, 1) - .5f);
    };
    auto top = [&](float x) { return 17 + 4 * std::sin(x / 21 + v * 1.7f) + crag(x, 5, 12); };
    auto foot = [&](float x) { return 64 + 3 * std::sin(x / 25 + v) + crag(x, 8, 13); };
    Path all;
    for (int i = 0; i <= 150; ++i) {
        const float x = 2 + 146 * i / 150.f;
        all.push_back({x, top(x)});
    }
    for (int i = 150; i >= 0; --i) {
        const float x = 2 + 146 * i / 150.f;
        all.push_back({x, foot(x) + 8});
    }
    d.fill(all, [&](float x, float y) {
        const float wx = x + 5 * (paint::noise(sd + 20, x / 6, y / 6) - .5f) +
                         1.6f * (paint::noise(sd + 21, x / 1.8f, y / 1.8f) - .5f),
                    wy = y + 4 * (paint::noise(sd + 22, x / 6, y / 6) - .5f) +
                         1.6f * (paint::noise(sd + 23, x / 1.8f, y / 1.8f) - .5f);
        const float t = (y - top(x)) / (foot(x) - top(x));
        const Cell a = cellAt(sd + 30, wx / (13 + 5 * std::sin(x / 31 + v)), wy / 10 + .2f * std::sin(x / 17)),
                   b = cellAt(sd + 40, wx / 5.5f, wy / 6.5f);
        const float tilt = paint::unitOf(paint::hashOf(77, a.id, 1)), turn = paint::unitOf(paint::hashOf(78, a.id, 2)),
                    t2 = paint::unitOf(paint::hashOf(79, b.id, 3));
        // each block is a face of its own: brighter to its upper left, in the shade to its lower right
        const float lx = wx / 13 - a.cx, ly = wy / 10 + .2f * std::sin(x / 17) - a.cy;
        float l = .58f + .5f * (tilt - .5f) - (.45f + .5f * turn) * lx - 1.05f * ly + .34f * (t2 - .5f) - .22f * t +
                  .35f * (paint::fbm(sd + 50, x / 3, y / 3) - .5f);
        if (d.speck(x, y, 2) < .12f) l += .15f;
        if (d.speck(x, y, 4) < .14f) l -= .2f;
        Tone o = l < .45f ? mix(dark, m, ease(-.25f, .45f, l)) : mix(m, pale, ease(.45f, 1.1f, l));
        const float crack = 1 - ease(.03f, .11f, (a.f2 - a.f1) * (.8f + .6f * paint::noise(sd + 60, x / 5, y / 5))),
                    fine = (1 - ease(.02f, .11f, b.f2 - b.f1)) * ease(.5f, .66f, paint::noise(sd + 61, x / 6, y / 6));
        // grass where a ledge is: on top of a block
        const float ledge =
            ease(.08f, .34f, -ly) * ease(.36f, .48f, paint::noise(sd + 70, x / 8, y / 3.5f)) * ease(.16f, .3f, t);
        o = mix(o, mix(moss2, moss, paint::noise(sd + 71, x / 1.4f, y / 1.4f)), .95f * ledge);
        o = mix(o, ink, std::max(crack, .7f * fine));
        const float rim = 1 - ease(.6f, 1.7f, y - top(x));
        o = mix(o, ink, rim);
        const float ends = ease(1, 13, x + 5 * paint::noise(sd + 80, y / 4, 1)) *
                           (1 - ease(137, 149, x - 5 * paint::noise(sd + 81, y / 4, 1)));
        return Ink{o, ends * (1 - ease(.88f, 1.06f, t + .22f * (paint::noise(sd + 82, x / 3, y / 5) - .5f)))};
    });
    for (int i = 0; i < 16; ++i) {
        const float x = 10 + 130 * d.chance(400 + i), y = top(x) + 1, h = 2.5f + 3.5f * d.chance(430 + i);
        d.line({{x, y}, {x + sway(d, 460 + i, 2), y - h * .5f}, {x + sway(d, 460 + i, 4), y - h}}, .9f, ink, 1, .1f);
    }
    return d.finish(parchment, color);
}

// The edge of a drop seen from above: a broken line with cracks running down from it.
Model::Picture cliffEdge(float scale, bool parchment, std::uint32_t color, int v) {
    Drawn d(150, 34, scale, static_cast<std::uint32_t>(8100 + v * 29));
    const Tone ink = mix(lit(toneOf(color), .34f), toneOf(0x15110e), .3f);
    Path p;
    for (int i = 0; i <= 34; ++i)
        p.push_back({3 + 144 * i / 34.f, 13 + 5 * std::sin(i * .34f + v * 2) + sway(d, i + 1, 2.6f)});
    d.line(p, 2.0f, ink, .3f, .3f);
    for (int i = 1; i < 34; ++i)
        if (d.chance(100 + i) < .55f) {
            const Spot a = p[i];
            const float h = 4 + 9 * d.chance(140 + i);
            d.line({a, {a.x + sway(d, 180 + i, 2.5f), a.y + h * .5f}, {a.x + sway(d, 220 + i, 4), a.y + h}}, 1.2f, ink,
                   1, .1f, .85f);
        }
    return d.finish(parchment, color);
}

Model::Picture rockLip(float scale, bool parchment, std::uint32_t color, int v) {
    Drawn d(150, 30, scale, static_cast<std::uint32_t>(8600 + v * 31));
    const Tone m = toneOf(color), pale = mix(m, toneOf(0xcac4b8), .5f), ink = mix(lit(m, .26f), toneOf(0x15110e), .4f);
    auto mid = [&](float x) { return 15 + 3 * std::sin(x / 24 + v * 2) + 3 * (paint::noise(60 + v, x / 6, 1) - .5f); };
    for (int r = 0; r < 2; ++r) {
        float x = 3 + 3 * d.chance(r);
        int q = 0;
        while (x < 143) {
            const int z = r * 200 + ++q * 5;
            const float w = 4 + 7 * d.chance(z), h = 6 + 6 * d.chance(z + 1), y = mid(x + w / 2) + r * 4.5f - 2;
            const Path o{{x, y + h * .1f},
                         {x + w * .3f, y - h * .45f + sway(d, z + 2, 1)},
                         {x + w * .7f, y - h * .38f + sway(d, z + 3, 1)},
                         {x + w, y - h * .05f},
                         {x + w * .85f, y + h * .45f},
                         {x + w * .4f, y + h * .55f},
                         {x + w * .05f, y + h * .4f}};
            const float own = d.chance(z + 4);
            d.fill(o, [&](float X, float Y) {
                float l = .5f - (Y - y) / h * .9f - (X - x - w / 2) / w * .5f + .4f * (own - .5f) +
                          .4f * (paint::noise(70, X / 1.6f, Y / 1.6f) - .5f);
                return Ink{l < .45f ? mix(lit(m, .5f), m, ease(-.1f, .45f, l)) : mix(m, pale, ease(.45f, 1, l)), 1};
            });
            Path c = o;
            c.push_back(o[0]);
            d.line(c, 1.0f, ink, 1, .7f);
            x += w * .9f;
        }
    }
    return d.finish(parchment, color);
}

// A tunnel mouth: folds of stone running down the slope to a hole.
Model::Picture caveMouth(float scale, bool parchment, std::uint32_t color, int) {
    Drawn d(110, 92, scale, 909);
    const Tone m = toneOf(color), pale = mix(m, toneOf(0xd8cfc8), .45f), dark = lit(m, .55f),
               ink = mix(lit(m, .26f), toneOf(0x17100c), .4f), ochre = toneOf(0xa08048);
    const float hx = 64, hy = 52;
    const Path body = shaky({{8, 26},
                             {14, 12},
                             {34, 6},
                             {52, 8},
                             {76, 16},
                             {94, 34},
                             {101, 56},
                             {92, 74},
                             {74, 86},
                             {52, 84},
                             {36, 74},
                             {20, 54},
                             {8, 26}},
                            5, d, 40, .5f);
    d.fill(body, [&](float x, float y) {
        const float dx = (x - hx) / 38, dy = (y - hy) / 34, r = std::hypot(dx, dy), a = std::atan2(dy, dx);
        const float fold = std::sin(r * 8.5f + 1.2f * std::sin(a * 2) + 1.5f * paint::noise(7, x / 11, y / 11)),
                    st = paint::fbm(8, a * 5, r * 3), cl = paint::fbm(9, x / 8, y / 8);
        float l = .44f + .34f * fold - .34f * dy - .26f * dx + .6f * (st - .5f) + .3f * (cl - .5f);
        if (d.speck(x, y, 1) > .88f) l -= .15f;
        Tone t = l < .45f ? mix(dark, m, ease(-.1f, .45f, l)) : mix(m, pale, ease(.45f, 1, l));
        t = mix(t, ochre, .55f * ease(.56f, .72f, cl));
        const Near e = nearest(body, x, y);
        return Ink{t, ease(0, 11, e.far + 4 * (cl - .5f))};
    });
    const Path hole{{51, 47}, {53, 37}, {58, 33}, {61, 27}, {69, 26}, {74, 31}, {79, 35}, {80, 44}, {84, 52},
                    {80, 61}, {77, 69}, {69, 71}, {62, 74}, {56, 68}, {54, 60}, {50, 56}, {51, 47}};
    d.fill(hole, [&](float x, float y) {
        const float st = paint::fbm(12, (x + y * .5f) / 4, (y - x * .3f) / 9);
        const float l = .15f + .55f * ease(54, 82, x) * ease(30, 66, y) + .55f * (st - .5f) + .25f * ease(60, 74, y);
        return Ink{mix(toneOf(0x1a120d), mix(dark, m, .35f), std::clamp(l, 0.f, 1.f)), 1};
    });
    for (const Path& l : {Path{{56, 44}, {60, 37}, {67, 34}, {74, 40}, {76, 50}},
                          Path{{58, 50}, {62, 43}, {67, 42}, {71, 48}, {71, 57}, {66, 63}},
                          Path{{56, 61}, {61, 67}, {68, 65}, {75, 58}}, Path{{61, 27}, {63, 36}},
                          Path{{80, 44}, {73, 47}}, Path{{77, 69}, {72, 61}}, Path{{56, 68}, {61, 61}}})
        d.line(l, 1.3f, ink, .6f, .2f, .9f);
    d.line(hole, 2.0f, ink, 1, .8f);
    for (const Path& l :
         {Path{{12, 30}, {20, 20}, {36, 14}, {48, 15}}, Path{{22, 46}, {28, 32}, {42, 21}, {58, 20}, {74, 24}},
          Path{{33, 62}, {38, 46}, {44, 34}, {54, 25}}, Path{{66, 12}, {82, 22}, {95, 34}, {106, 42}},
          Path{{43, 70}, {45, 58}, {48, 50}}, Path{{52, 78}, {64, 83}, {78, 78}}, Path{{84, 72}, {91, 62}, {93, 52}}})
        d.line(shaky(l, 4, d, static_cast<int>(l[0].x) * 31, .6f), 2.1f, ink, .35f, .1f, .95f);
    return d.finish(parchment, color);
}

} // namespace dnd::stamps
