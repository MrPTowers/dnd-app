// Broad trees as colored pen drawings (#548): tufts of leaves in the light over a dark heart.

#include "core/stamp_drawn.h"
#include "core/stamp_ranges.h"
#include "core/world_paint_piece.h"

#include <algorithm>
#include <cmath>

namespace dnd::stamps {

namespace {
struct WoodColors {
    Tone pale, main, dark, line;
};
struct Lobe {
    float x, y, r;
};
void clump(Drawn& d, float cx, float cy, float w, const WoodColors& c, int salt, bool trunk) {
    const float h = w * .86f;
    if (trunk) {
        const Tone bark = toneOf(0x36281a);
        for (int i = 0; i < 2; ++i) {
            const float x = cx + (i ? .15f : -.11f) * w + sway(d, salt + 900 + i, .05f * w);
            d.line({{x, cy + h * .15f},
                    {x + sway(d, salt + 910 + i, .04f * w), cy + h * .45f},
                    {x + (i ? .03f : -.03f) * w, cy + h * .84f}},
                   w * .085f, bark, 1, 1.25f);
        }
        for (int i = 0; i < 5; ++i) {
            const float x = cx + w * (-.36f + .18f * i) + sway(d, salt + 920 + i, .05f * w);
            d.line({{x, cy + h * .25f},
                    {x + sway(d, salt + 930 + i, .03f * w), cy + h * (.5f + .2f * d.chance(salt + 940 + i))}},
                   w * .022f, c.dark, 1, .3f);
        }
    }
    // tufts: a ring of them around the crown's top, two or three on its front
    std::vector<Lobe> l;
    const float ring[9][3] = {{-.04f, -.40f, .19f}, {-.25f, -.22f, .17f}, {.22f, -.26f, .17f},
                              {-.36f, .05f, .13f},  {.37f, .02f, .14f},   {-.08f, -.06f, .17f},
                              {.16f, .02f, .16f},   {-.20f, .22f, .14f},  {.06f, .28f, .13f}};
    int z = 0;
    for (const auto& q : ring) {
        ++z;
        l.push_back({cx + (q[0] + sway(d, salt + z, .045f)) * w, cy + (q[1] + sway(d, salt + 40 + z, .05f)) * h,
                     w * (q[2] + sway(d, salt + 80 + z, .02f))});
    }
    l.push_back({cx + .30f * w + sway(d, salt + 30, .03f * w), cy + .27f * h, w * .10f});
    // ragged: leaves of a few pixels push the edge in and out
    auto rag = [&](float x, float y) {
        const float a = w * .055f, b = w * .028f;
        return .62f * (paint::noise(static_cast<std::uint32_t>(salt) + 3, x / a, y / a) - .5f) +
               .34f * (paint::noise(static_cast<std::uint32_t>(salt) + 4, x / b, y / b) - .5f);
    };
    auto edge = [&](const Lobe& q, float x, float y, float more) {
        const float dx = x - q.x, dy = (y - q.y) * 1.25f;
        return std::hypot(dx, dy) / (q.r * more);
    };
    const float pad = w * .74f;
    const Path box{{cx - pad, cy - pad}, {cx + pad, cy - pad}, {cx + pad, cy + pad}, {cx - pad, cy + pad}};
    d.fill(box, [&](float x, float y) {
        float e = 9;
        for (const auto& q : l) e = std::min(e, edge(q, x, y, 1.36f));
        e += .42f * rag(x, y);
        return Ink{c.line, 1 - ease(.97f, 1.04f, e)};
    });
    d.fill(box, [&](float x, float y) {
        float e = 9;
        for (const auto& q : l) e = std::min(e, edge(q, x, y, 1.20f));
        e += .42f * rag(x, y);
        const float low = ease(cy - h * .35f, cy + h * .45f, y);
        return Ink{mix(c.dark, c.line, .15f + .6f * low), 1 - ease(.96f, 1.03f, e)};
    });
    for (size_t i = 0; i < l.size(); ++i) {
        const Lobe q = l[i];
        const float own = d.chance(salt + 120 + static_cast<int>(i));
        const float b = q.r * 1.6f;
        d.fill({{q.x - b, q.y - b}, {q.x + b, q.y - b}, {q.x + b, q.y + b}, {q.x - b, q.y + b}}, [&](float x, float y) {
            const float n = rag(x, y), e = edge(q, x, y, 1.08f) + .95f * n;
            if (e > 1.1f) return Ink{c.main, 0};
            const float dx = (x - q.x) / q.r, dy = (y - q.y) / q.r;
            const float light = .40f - .36f * dx - .85f * dy - .9f * n + .25f * (own - .5f) - .45f * (q.y - cy) / h;
            Ink o;
            o.tone = light < .45f ? mix(c.dark, c.main, ease(-.25f, .45f, light))
                                  : mix(c.main, c.pale, ease(.45f, 1.1f, light));
            o.solid = (1 - ease(.93f, 1.03f, e)) * (1 - ease(.02f, .65f, dy + .25f * dx + 1.2f * n));
            return o;
        });
    }
}

// One tree four times over, then three together and a thicket.
Model::Picture trees(float scale, bool parchment, std::uint32_t color, int v, std::uint32_t light, std::uint32_t seed) {
    const Tone main = toneOf(color);
    const WoodColors c{mix(main, toneOf(light), 0.36f), main, lit(main, 0.61f),
                       mix(lit(main, 0.36f), toneOf(0x1c1610), 0.3f)};
    if (v < 4) {
        Drawn d(64, 62, scale, seed + static_cast<std::uint32_t>(v) * 29);
        clump(d, 32, 27, static_cast<float>(46 + 4 * (v % 2)), c, 100 + v * 50, true);
        return d.finish(parchment, color);
    }
    struct At {
        float x, y, w;
    };
    static const std::vector<At> kThree = {{62, 27, 46}, {32, 38, 46}, {70, 52, 48}};
    static const std::vector<At> kMany = {{46, 30, 46},  {86, 27, 48}, {118, 38, 44}, {30, 50, 46}, {66, 48, 50},
                                          {102, 58, 48}, {48, 72, 48}, {86, 76, 48},  {122, 74, 42}};
    Drawn d(v == 4 ? 104 : 152, v == 4 ? 88 : 114, scale, seed + static_cast<std::uint32_t>(v) * 29);
    int salt = 0;
    for (const At& t : v == 4 ? kThree : kMany) clump(d, t.x, t.y, t.w, c, 1000 * ++salt, true);
    return d.finish(parchment, color);
}
} // namespace

Model::Picture leafyTrees(float scale, bool parchment, std::uint32_t color, int variant) {
    return trees(scale, parchment, color, variant, 0xc8f0a0, 6500);
}

Model::Picture billowTrees(float scale, bool parchment, std::uint32_t color, int variant) {
    return trees(scale, parchment, color, variant, 0xd8dc60, 6900);
}

namespace {
// Shaped like an egg, its leaves in small scales: bright at the upper left, a thick dark edge around it.
void egg(Drawn& d, float cx, float foot, float w, float h, const WoodColors& c, int salt) {
    const float cy = foot - h * 0.52f, tilt = sway(d, salt, 0.05f);
    const auto seed = static_cast<std::uint32_t>(salt);
    d.line({{cx, foot - h * 0.1f}, {cx + 0.3f, foot + h * 0.06f}}, w * 0.16f, c.line, 1, 1);
    const auto around = [&](float more) {
        Path p;
        for (int i = 0; i <= 44; ++i) {
            const float a = 2 * kPi * static_cast<float>(i) / 44, up = -std::sin(a),
                        bump = 1 + 0.055f * std::sin(a * 9 + d.chance(salt + 1) * 6) +
                               0.05f * (d.chance(salt + 10 + i % 44) - 0.5f);
            const float slim = up > 0 ? 1 - 0.30f * up * up : 1.0f; // pointed above, round below
            p.push_back({cx + tilt * h * up + 0.5f * w * slim * std::cos(a) * bump + more * std::cos(a),
                         cy - 0.5f * h * up * bump + more * std::sin(a)});
        }
        return p;
    };
    d.fill(around(w * 0.055f + 0.5f), c.line);
    d.fill(around(0), [&](float x, float y) {
        const float u = (x - cx) / (0.5f * w), v = (y - cy) / (0.5f * h);
        const float leaf = paint::noise(seed + 1, x / (w * 0.085f), y / (w * 0.10f)) - 0.5f,
                    tuft = paint::noise(seed + 2, x / (w * 0.2f), y / (w * 0.2f)) - 0.5f;
        const float l =
            0.50f - 0.42f * u - 0.30f * v + 0.55f * leaf + 0.62f * tuft - 0.5f * ease(0.6f, 1, std::hypot(u, v));
        return Ink{l < 0.45f ? mix(c.dark, c.main, ease(-0.1f, 0.45f, l)) : mix(c.main, c.pale, ease(0.45f, 1.05f, l)),
                   1};
    });
    for (int i = 0; i < 7; ++i) { // a few loose leaves in ink
        const int k = salt + 60 + i * 3;
        const float x = cx + w * (-0.2f + 0.5f * d.chance(k)), y = cy + h * (-0.3f + 0.65f * d.chance(k + 1)),
                    q = w * 0.07f;
        d.line({{x - q, y}, {x - q * 0.2f, y + q * 0.8f}, {x + q, y + q * 0.1f}}, std::max(0.5f, w * 0.032f), c.line,
               0.4f, 0.2f, 0.8f);
    }
}
} // namespace

Model::Picture ovalTrees(float scale, bool parchment, std::uint32_t color, int variant) {
    struct At {
        float x, foot, w;
    };
    struct Group {
        float wide, tall;
        std::vector<At> all;
    };
    static const std::vector<Group> kGroups = {
        {30, 42, {{15, 37, 21}}},
        {66, 58, {{34, 38, 20}, {17, 46, 21}, {49, 50, 22}}},
        {102, 72, {{28, 38, 20}, {50, 36, 21}, {72, 42, 20}, {16, 52, 21}, {40, 55, 22}, {86, 57, 21}, {62, 64, 23}}},
        {138,
         86,
         {{44, 38, 20},
          {64, 35, 21},
          {86, 39, 21},
          {28, 48, 21},
          {106, 48, 20},
          {54, 53, 21},
          {77, 56, 22},
          {16, 62, 20},
          {122, 62, 20},
          {38, 67, 22},
          {98, 66, 22},
          {62, 76, 23},
          {82, 79, 21}}},
        {112,
         56,
         {{70, 37, 20}, {92, 36, 19}, {48, 41, 21}, {28, 45, 20}, {80, 47, 20}, {14, 50, 18}, {60, 51, 21}}}, // a row
    };
    const auto n = static_cast<std::size_t>(std::clamp(variant, 0, 4));
    const Tone main = toneOf(color);
    const WoodColors c{mix(main, toneOf(0xdcd488), 0.42f), main, lit(main, 0.58f),
                       mix(lit(main, 0.34f), toneOf(0x1c1a0e), 0.35f)};
    Drawn d(kGroups[n].wide, kGroups[n].tall, scale, static_cast<std::uint32_t>(7300 + n * 31));
    int salt = 1;
    for (const At& t : kGroups[n].all)
        egg(d, t.x, t.foot, t.w, t.w * (1.45f + sway(d, salt, 0.15f)), c, salt), salt += 300;
    return d.finish(parchment, color);
}

// Low trees of warm wetlands: a few flat cushions of leaves, with roots and moss that hang down to the ground.
Model::Picture mossTrees(float scale, bool parchment, std::uint32_t color, int variant) {
    struct At {
        float x, foot, w;
    };
    static const std::vector<std::vector<At>> kGroups = {
        {{32, 53, 50}},
        {{58, 48, 46}, {32, 62, 50}},
        {{70, 44, 44}, {34, 54, 48}, {66, 74, 50}},
        {{42, 42, 44}, {88, 48, 46}, {28, 66, 44}, {64, 74, 50}, {98, 82, 44}}};
    static constexpr float kSize[4][2] = {{64, 60}, {90, 70}, {104, 82}, {126, 90}};
    const auto n = static_cast<std::size_t>(std::clamp(variant, 0, 3));
    Drawn d(kSize[n][0], kSize[n][1], scale, static_cast<std::uint32_t>(7600 + n * 31));
    const Tone main = toneOf(color);
    const WoodColors c{mix(main, toneOf(0xdcd050), 0.5f), main, lit(main, 0.55f),
                       mix(lit(main, 0.28f), toneOf(0x14120a), 0.4f)};
    const Tone bark = toneOf(0x4a3424);
    int salt = 1;
    for (const At& t : kGroups[n]) {
        const float w = t.w, top = t.foot - w * 0.84f;
        for (int i = 0; i < 4; ++i) { // the trunk, on its roots
            const float s = -1.5f + static_cast<float>(i);
            d.line({{t.x + s * 0.6f, top + w * 0.4f},
                    {t.x + s * 1.1f, t.foot - w * 0.16f},
                    {t.x + s * w * 0.085f, t.foot}},
                   w * 0.062f, i % 2 ? bark : c.line, 1, 0.4f);
        }
        for (int i = 0; i < 34; ++i) { // what hangs from its branches
            const int k = salt + 500 + i * 3;
            const float x = t.x + w * (-0.56f + 1.12f * d.chance(k)), y = top + w * (0.30f + 0.16f * d.chance(k + 1)),
                        len = w * (0.10f + 0.34f * d.chance(k + 2));
            d.line({{x, y}, {x + sway(d, k, 0.5f), y + len * 0.5f}, {x + sway(d, k + 1, 0.9f), y + len}}, 0.85f, c.line,
                   0.8f, 0.1f, 0.8f);
        }
        struct Pad {
            float x, y, r;
        };
        static constexpr Pad kPads[7] = {{-.30f, .30f, .20f}, {.30f, .28f, .21f},  {-.05f, .10f, .22f},
                                         {.20f, .12f, .17f},  {-.24f, .16f, .17f}, {.02f, .32f, .21f},
                                         {.44f, .34f, .12f}};
        const auto seed = static_cast<std::uint32_t>(salt);
        for (const bool edge : {true, false}) {
            int z = 0;
            for (const Pad& q : kPads) {
                ++z;
                const float x0 = t.x + w * (q.x + sway(d, salt + z, .04f)),
                            y0 = top + w * (q.y + sway(d, salt + 20 + z, .03f)),
                            r = w * q.r * (edge ? 1.0f : 0.94f) + (edge ? 1.0f : 0.0f), b = r * 1.35f;
                d.fill({{x0 - b, y0 - b}, {x0 + b, y0 - b}, {x0 + b, y0 + b}, {x0 - b, y0 + b}}, [&](float x, float y) {
                    const float dx = (x - x0) / r, dy = (y - y0) / (r * 0.66f),
                                rag = paint::noise(seed + 3, x / (w * .035f), y / (w * .035f)) - .5f,
                                tuft = paint::noise(seed + 4, x / (w * .09f), y / (w * .08f)) - .5f;
                    const float e = std::hypot(dx, dy) + 0.42f * rag + 0.25f * tuft;
                    if (edge) return Ink{c.line, 1 - ease(.98f, 1.06f, e)};
                    const float l = .46f - .22f * dx - .52f * dy + .5f * rag + .6f * tuft;
                    return Ink{l < .45f ? mix(c.dark, c.main, ease(-.2f, .45f, l))
                                        : mix(c.main, c.pale, ease(.45f, 1.05f, l)),
                               1 - ease(.92f, 1.0f, e)};
                });
                if (!edge)
                    d.line({{x0 - r * .7f, y0 + r * .42f}, {x0, y0 + r * .66f}, {x0 + r * .75f, y0 + r * .36f}}, .9f,
                           c.line, .2f, .2f, .8f);
            }
        }
        salt += 1000;
    }
    return d.finish(parchment, color);
}

// Acacias: a forked trunk under a few thin plates of leaves.
Model::Picture flatTrees(float scale, bool parchment, std::uint32_t color, int variant) {
    struct At {
        float x, foot, w;
    };
    static const std::vector<std::vector<At>> kGroups = {
        {{34, 40, 56}}, {{74, 34, 48}, {34, 48, 56}}, {{58, 32, 46}, {102, 38, 50}, {34, 52, 54}, {84, 64, 56}}};
    static constexpr float kSize[3][2] = {{70, 46}, {104, 54}, {134, 70}};
    const auto n = static_cast<std::size_t>(std::clamp(variant, 0, 2));
    Drawn d(kSize[n][0], kSize[n][1], scale, static_cast<std::uint32_t>(7800 + n * 31));
    const Tone main = toneOf(color);
    const WoodColors c{mix(main, toneOf(0xe6c860), 0.45f), main, lit(main, 0.58f),
                       mix(lit(main, 0.3f), toneOf(0x18120a), 0.4f)};
    int salt = 1;
    for (const At& t : kGroups[n]) {
        const float w = t.w, h = w * 0.62f;
        const auto limb = [&](const Path& p, float wide) {
            d.line(p, wide + 1.6f, c.line, 1, 0.7f);
            d.line(p, wide, lit(main, 0.72f), 1, 0.6f);
        };
        const float lean = sway(d, salt, 0.05f) * w;
        const Spot fork{t.x + lean, t.foot - h * 0.42f};
        limb({fork, {t.x - w * 0.14f, t.foot - h * 0.62f}, {t.x - w * 0.27f, t.foot - h * 0.76f}}, w * 0.03f);
        limb({fork, {t.x + w * 0.12f, t.foot - h * 0.60f}, {t.x + w * 0.28f, t.foot - h * 0.72f}}, w * 0.03f);
        limb({{t.x, t.foot}, {t.x + lean * 0.4f, t.foot - h * 0.2f}, fork, {t.x + w * 0.02f, t.foot - h * 0.8f}},
             w * 0.055f);
        d.line({{t.x - w * 0.09f, t.foot + 1}, {t.x, t.foot - 0.5f}, {t.x + w * 0.1f, t.foot + 1}}, 1, c.line, 0.2f,
               0.2f);
        struct Plate {
            float x, y, r;
        };
        static constexpr Plate kPlates[4] = {
            {.02f, -.96f, .30f}, {-.28f, -.80f, .24f}, {.30f, -.76f, .22f}, {.03f, -.72f, .20f}};
        int z = 0;
        for (const Plate& q : kPlates) {
            ++z;
            const float x0 = t.x + w * (q.x + sway(d, salt + z, .05f)),
                        y0 = t.foot + h * (q.y + sway(d, salt + 10 + z, .04f)), r = w * q.r;
            Path p;
            for (int i = 0; i <= 30; ++i) { // flat below, a few humps above
                const float a = kPi * static_cast<float>(i) / 30, u = std::cos(a);
                p.push_back(
                    {x0 + r * u, y0 - r * 0.42f * std::pow(std::max(0.0f, std::sin(a)), 0.7f) *
                                          (0.86f + 0.22f * std::abs(std::sin(a * 3.4f + d.chance(salt + z) * 3)))});
            }
            for (int i = 1; i < 10; ++i)
                p.push_back(
                    {x0 - r + 2 * r * static_cast<float>(i) / 10, y0 + r * 0.10f * d.chance(salt + 30 + z * 10 + i)});
            const auto seed = static_cast<std::uint32_t>(salt + z);
            d.fill(p, [&](float x, float y) {
                const float leaf = paint::noise(seed, x / (w * .03f), y / (w * .025f)) - .5f,
                            l = .42f - .2f * (x - x0) / r - 1.5f * (y - y0 + r * .2f) / r + .6f * leaf;
                return Ink{
                    l < .45f ? mix(c.dark, c.main, ease(-.2f, .45f, l)) : mix(c.main, c.pale, ease(.45f, 1.05f, l)), 1};
            });
            p.push_back(p[0]), p.push_back(p[1]);
            d.line(p, 1.25f, c.line, 1, 1);
        }
        salt += 200;
    }
    return d.finish(parchment, color);
}

// Tufts of reeds and low scrub.
Model::Picture reeds(float scale, bool parchment, std::uint32_t color, int variant) {
    Drawn d(74, 42, scale, static_cast<std::uint32_t>(8000 + variant * 31));
    const Tone main = toneOf(color), pale = mix(main, toneOf(0xc8cc8c), 0.4f), line = lit(main, 0.42f);
    const int tufts = 5 + variant * 2;
    for (int t = 0; t < tufts; ++t) {
        const int k = 1 + t * 200;
        const float x = 10 + 54 * (static_cast<float>(t) + 0.5f) / static_cast<float>(tufts) + sway(d, k, 4),
                    foot = 26 + 13 * d.chance(k + 1), h = 13 + 11 * d.chance(k + 2);
        for (int i = 0; i < 17; ++i) {
            const float u = -1 + 2 * d.chance(k + 10 + i),
                        tall = h * (1 - 0.45f * std::abs(u)) * (0.6f + 0.5f * d.chance(k + 40 + i)),
                        low = foot + 1.5f * d.chance(k + 70 + i);
            d.line({{x + u * 2.6f, low},
                    {x + u * 4.2f, low - tall * 0.55f},
                    {x + u * 7.5f + sway(d, k + 100 + i, 1), low - tall}},
                   1.15f,
                   i % 3 == 0   ? pale
                   : i % 3 == 1 ? main
                                : line,
                   0.9f, 0.1f, 0.9f);
        }
    }
    return d.finish(parchment, color);
}

} // namespace dnd::stamps
