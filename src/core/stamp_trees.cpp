// Trees as pen drawings (#553): crowns made of clumps of leaves, pointed autumn trees, pines and cacti. Stamped close
// together they make the dense woods of an illustrated map.

#include "core/stamp_drawn.h"
#include "core/stamp_ranges.h"
#include "core/world_paint_piece.h"

#include <algorithm>
#include <cmath>

namespace dnd::stamps {

namespace {

constexpr std::uint32_t kBark = 0x7a5636;

float grain(int salt, float x, float y) { return paint::fbm(static_cast<std::uint32_t>(salt) + 77, x, y); }

// How a crown's edge is broken: how many bumps, how deep, and whether each has leaves of its own.
struct Edge {
    int bumps = 9;
    float deep = 0.16f;
    bool leaves = false;
};

Path crownPath(const Drawn& d, Spot c, float rx, float ry, Edge e, int salt) {
    Path out;
    const int each = e.leaves ? 9 : 6;
    for (int i = 0; i < e.bumps; ++i) {
        const auto start = [&](int k) {
            return (static_cast<float>(k) + 0.55f * (d.chance(salt + k % e.bumps) - 0.5f)) /
                   static_cast<float>(e.bumps);
        };
        const float a = start(i), b = i + 1 == e.bumps ? 1 + start(0) : start(i + 1);
        const float big = 0.75f + 0.5f * d.chance(salt + 50 + i);
        for (int s = 0; s < each; ++s) {
            const float t = static_cast<float>(s) / static_cast<float>(each), turn = 2 * kPi * (a + (b - a) * t);
            float r = 1 - e.deep + e.deep * 1.5f * big * std::sqrt(std::max(0.0f, std::sin(kPi * t)));
            if (e.leaves) r += (s % 2 ? 0.055f : -0.04f) + 0.05f * (d.chance(salt + 100 + i * each + s) - 0.5f);
            out.push_back({c.x + rx * r * std::cos(turn), c.y + ry * r * std::sin(turn)});
        }
    }
    return out;
}

Path closed(Path p) {
    p.push_back(p.front());
    return p;
}

// A clump of leaves, lit from above on the left.
void clump(Drawn& d, Spot c, float rx, float ry, Edge e, const PenColors& p, int salt, float pen) {
    const Path around = crownPath(d, c, rx, ry, e, salt);
    d.fill(around, [&](float x, float y) {
        const float u = (x - c.x) / rx, v = (y - c.y) / ry;
        const float cloud = grain(salt, x / (rx * 0.42f), y / (ry * 0.42f)) - 0.5f;
        const float leaf = paint::noise(static_cast<std::uint32_t>(salt) + 5, x / 1.5f, y / 1.2f) - 0.5f;
        const float light = 0.5f - 0.52f * v - 0.16f * u + 0.95f * cloud + (e.leaves ? 0.5f : 0.18f) * leaf;
        Tone t = mix(mix(p.dark, p.main, ease(-0.1f, 0.5f, light)), p.pale, 0.8f * ease(0.55f, 1.15f, light));
        return Ink{t, 1};
    });
    d.line(closed(around), pen, p.line, 1, 1, 0.95f);
    for (int i = 0; i < 4; ++i) { // the edges of smaller clumps within it
        const float x = c.x + rx * (-0.6f + 1.1f * d.chance(salt + 300 + i)),
                    y = c.y + ry * (-0.35f + 0.85f * d.chance(salt + 310 + i));
        const float w = rx * (0.16f + 0.14f * d.chance(salt + 320 + i));
        d.line(curve({{x - w, y + w * 0.3f},
                      {x - w * 0.4f, y - w * 0.35f},
                      {x + w * 0.1f, y},
                      {x + w * 0.6f, y - w * 0.3f},
                      {x + w, y + w * 0.35f}},
                     3),
               pen * 0.6f, mix(p.dark, p.line, 0.5f), 0.2f, 0.2f, 0.7f);
    }
}

// A limb that gets thinner from `from` to `to` (half widths), lit on its left.
void limb(Drawn& d, const Path& way, float from, float to, const PenColors& p, int salt, float pen,
          bool round = false) {
    Path left, right;
    const std::size_t n = way.size();
    for (std::size_t i = 0; i < n; ++i) {
        const Spot a = way[i ? i - 1 : 0], b = way[std::min(i + 1, n - 1)];
        const float dx = b.x - a.x, dy = b.y - a.y, l = std::max(0.01f, std::hypot(dx, dy));
        const float t = static_cast<float>(i) / static_cast<float>(n - 1);
        const float w = (from + (to - from) * t) * (round ? 1.0f : 0.9f + 0.25f * d.chance(salt + static_cast<int>(i)));
        left.push_back({way[i].x + dy / l * w, way[i].y - dx / l * w});
        right.push_back({way[i].x - dy / l * w, way[i].y + dx / l * w});
    }
    if (left.front().x > right.front().x) left.swap(right); // whichever way it runs, its light side is the left
    Path all = left;
    if (round) { // a round end
        const Spot a = way[n - 2], b = way[n - 1];
        const float turn = std::atan2(left.back().y - b.y, left.back().x - b.x),
                    way_ = std::atan2(b.y - a.y, b.x - a.x);
        const float side = std::sin(way_ - turn) > 0 ? 1.0f : -1.0f;
        for (int i = 1; i < 8; ++i) {
            const float q = turn + side * kPi * static_cast<float>(i) / 8;
            all.push_back({b.x + to * std::cos(q), b.y + to * std::sin(q)});
        }
    }
    const Path edge = all;
    all.insert(all.end(), right.rbegin(), right.rend());
    d.fill(all, [&](float x, float y) {
        const Near l = nearest(left, x, y), r = nearest(right, x, y);
        const float across = l.far / std::max(0.01f, l.far + r.far) + 0.5f * (grain(salt, x / 2.2f, y / 5) - 0.5f);
        return Ink{mix(mix(p.pale, p.main, ease(0, 0.4f, across)), p.dark, ease(0.45f, 1, across)), 1};
    });
    Path outline = edge;
    outline.insert(outline.end(), right.rbegin(), right.rend());
    if (round || to < 2) {
        d.line(outline, pen, p.line, 0.8f, 0.8f, 0.95f);
    } else { // a thick one goes on in other limbs: no line across its end
        d.line(left, pen, p.line, 0.8f, 0.2f, 0.95f);
        d.line(right, pen, p.line, 0.8f, 0.2f, 0.95f);
    }
}

void shadeUnder(Drawn& d, Spot c, float rx, float ry, Tone tone, float strong) {
    Path oval = circle({0, 0}, 1, 32);
    for (Spot& s : oval) s = {c.x + s.x * rx, c.y + s.y * ry};
    d.fill(oval, [=](float x, float y) {
        return Ink{tone, strong * (1 - ease(0.2f, 1, std::hypot((x - c.x) / rx, (y - c.y) / ry)))};
    });
}

// A tree of a few clumps on thin trunks; `size` is half its width.
void clumpTree(Drawn& d, float x, float foot, float size, Edge e, const PenColors& p, int salt) {
    const PenColors bark = penColors(kBark, 0xc9a27a);
    const float top = foot - size * 1.75f;
    shadeUnder(d, {x + size * 0.15f, foot - size * 0.05f}, size * 0.95f, size * 0.26f, p.line, 0.6f);
    for (int i = 0; i < 3; ++i) {
        const float off = (static_cast<float>(i) - 1) * size * 0.3f;
        limb(d,
             curve({{x + off * 0.7f, foot - size * (i == 1 ? 0 : 0.07f)},
                    {x + off * 0.8f, foot - size * 0.35f},
                    {x + off * 1.5f, foot - size * 0.8f}},
                   3),
             size * (i == 1 ? 0.085f : 0.055f), size * 0.05f, bark, salt + 900 + i * 20, 0.5f);
    }
    // From the back to the front: the top ones first.
    struct At {
        float x, y, rx, ry;
    };
    const std::vector<At> clumps = {{0.05f, 0.3f, 0.56f, 0.36f},   {-0.46f, 0.58f, 0.5f, 0.33f},
                                    {0.5f, 0.6f, 0.48f, 0.33f},    {0.02f, 0.82f, 0.56f, 0.34f},
                                    {-0.56f, 0.98f, 0.38f, 0.24f}, {0.58f, 1.0f, 0.38f, 0.23f}};
    for (std::size_t i = 0; i < clumps.size(); ++i) {
        const int k = salt + static_cast<int>(i) * 400;
        const At& c = clumps[i];
        clump(d,
              {x + size * (c.x + 0.14f * (d.chance(k) - 0.5f)), top + size * (c.y + 0.1f * (d.chance(k + 1) - 0.5f))},
              size * c.rx * (0.9f + 0.2f * d.chance(k + 2)), size * c.ry * (0.9f + 0.25f * d.chance(k + 3)), e, p,
              k + 10, 0.75f);
    }
}

// The same three pictures for every kind of tree with clumps: one, a pair, and a thicket.
Model::Picture clumpTrees(float scale, bool parchment, std::uint32_t color, int variant, Edge e, std::uint32_t light,
                          std::uint32_t seed) {
    static constexpr std::array<Spot, 4> kSizes = {{{54, 52}, {54, 52}, {82, 58}, {112, 78}}};
    const Spot size = kSizes[static_cast<std::size_t>(std::clamp(variant, 0, 3))];
    Drawn d(size.x, size.y, scale, seed + static_cast<std::uint32_t>(variant) * 31);
    PenColors p = penColors(color, light);
    p.line = mix(p.line, toneOf(0x2b2410), 0.4f);
    if (variant < 2) {
        clumpTree(d, 27, 48, variant ? 21.0f : 23.0f, e, p, 1 + variant * 5000);
    } else if (variant == 2) {
        clumpTree(d, 54, 46, 21, e, p, 1);
        clumpTree(d, 27, 54, 22, e, p, 5000);
    } else {
        clumpTree(d, 42, 46, 20, e, p, 1);
        clumpTree(d, 75, 48, 21, e, p, 5000);
        clumpTree(d, 25, 61, 20, e, p, 10000);
        clumpTree(d, 58, 64, 22, e, p, 15000);
        clumpTree(d, 89, 72, 19, e, p, 20000);
        clumpTree(d, 38, 74, 18, e, p, 25000);
    }
    return d.finish(parchment, color);
}

// A tree like a flame: round below, pointed above.
void flame(Drawn& d, float x, float foot, float half, float high, const PenColors& p, int salt) {
    const PenColors bark = penColors(kBark, 0xc9a27a);
    shadeUnder(d, {x + half * 0.3f, foot}, half * 1.15f, half * 0.35f, p.line, 0.6f);
    limb(d, {{x, foot}, {x + 0.1f, foot - high * 0.1f}, {x, foot - high * 0.2f}}, half * 0.14f, half * 0.12f, bark,
         salt, 0.5f);
    const float low = foot - high * 0.1f, tall = high * 0.9f, tip = x + half * 0.22f * (d.chance(salt + 1) - 0.5f);
    Path around;
    constexpr int kSteps = 13;
    for (const float side : {-1.0f, 1.0f})
        for (int i = 0; i <= kSteps; ++i) {
            const float t =
                side < 0 ? static_cast<float>(i) / kSteps : 1 - static_cast<float>(i) / kSteps; // 0 foot .. 1 tip
            const float w = half * std::pow(std::sin(kPi * std::pow(t * 0.985f + 0.015f, 0.56f)), 0.85f) *
                            (0.93f + 0.16f * d.chance(salt + 10 + i + (side > 0 ? 50 : 0)));
            around.push_back({x + (tip - x) * t + side * (t > 0.999f ? 0 : w),
                              low - tall * t + 0.25f * half * (1 - t) * (i % 2 ? 0.12f : 0)});
        }
    d.fill(around, [&](float u, float v) {
        const float a = (u - x) / half, up = (low - v) / tall,
                    cloud = grain(salt, u / (half * 0.55f), v / (half * 0.8f)) - 0.5f;
        const float light = 0.55f - 0.48f * a + 0.35f * (up - 0.45f) + 0.9f * cloud;
        return Ink{mix(mix(p.dark, p.main, ease(-0.05f, 0.5f, light)), p.pale, 0.75f * ease(0.6f, 1.15f, light)), 1};
    });
    for (int i = 0; i < 5; ++i) { // folds
        const float t = 0.12f + 0.15f * static_cast<float>(i) + 0.07f * d.chance(salt + 200 + i),
                    s = d.chance(salt + 210 + i) - 0.35f;
        const float u = x + half * s * 0.9f * (1 - t * 0.75f), v = low - tall * t;
        d.line(curve({{u - half * 0.16f, v + half * 0.1f}, {u, v - half * 0.06f}, {u + half * 0.06f, v - half * 0.34f}},
                     3),
               0.5f, p.line, 0.2f, 0.3f, 0.75f);
    }
    d.line(closed(around), 0.85f, p.line, 1, 1, 0.95f);
}

// A pine whose branches hang: tiers of them, the lower ones behind.
void pine(Drawn& d, float x, float foot, float half, float high, const PenColors& p, int salt) {
    const PenColors bark = penColors(kBark, 0xc9a27a);
    shadeUnder(d, {x + half * 0.25f, foot}, half * 1.2f, half * 0.33f, p.line, 0.6f);
    limb(d, {{x, foot}, {x, foot - high * 0.07f}, {x, foot - high * 0.16f}}, half * 0.12f, half * 0.1f, bark, salt,
         0.5f);
    constexpr int kTiers = 7;
    const float low = foot - high * 0.07f, tall = high * 0.93f;
    for (int i = 0; i < kTiers; ++i) {
        const float t = static_cast<float>(i) / kTiers,
                    wide = half * (1 - 0.86f * t) * (0.9f + 0.2f * d.chance(salt + i));
        const float bottom = low - tall * t * 0.86f, top = std::max(low - tall, bottom - tall * 0.33f);
        const int teeth = std::max(3, 7 - i / 2);
        Path tier = {{x, top}, {x - wide * 0.35f, bottom - (bottom - top) * 0.45f}};
        for (int s = 0; s <= teeth; ++s) {
            const float u = 2 * static_cast<float>(s) / static_cast<float>(teeth) - 1,
                        droop = (1 - u * u) * wide * 0.2f;
            const float jag = wide * (0.1f + 0.16f * d.chance(salt + 40 + i * 12 + s));
            tier.push_back({x + u * wide, bottom + droop - wide * 0.06f + jag * 0.5f});
            if (s < teeth)
                tier.push_back(
                    {x + (u + 0.8f / static_cast<float>(teeth)) * wide, bottom + droop - wide * 0.1f - jag * 0.9f});
        }
        tier.push_back({x + wide * 0.35f, bottom - (bottom - top) * 0.45f});
        d.fill(tier, [&](float u, float v) {
            const float a = (u - x) / std::max(0.5f, wide), q = (v - top) / (bottom - top);
            const float strand =
                paint::noise(static_cast<std::uint32_t>(salt + i), (u - x) / (0.9f + 0.9f * q), v / 5) - 0.5f;
            const float light = 0.15f + 0.6f * q - 0.38f * a + 0.9f * strand;
            return Ink{mix(mix(p.dark, p.main, ease(0, 0.5f, light)), p.pale, 0.6f * ease(0.6f, 1.1f, light)), 1};
        });
        d.line(Path(tier.begin() + 1, tier.end()), 0.55f, p.line, 0.4f, 0.4f, 0.85f);
    }
    d.line({{x - half * 0.06f, low - tall * 0.93f}, {x, low - tall * 1.0f}, {x + half * 0.06f, low - tall * 0.93f}},
           0.7f, p.line, 0.6f, 0.6f);
}

void cactus(Drawn& d, float x, float foot, float high, const PenColors& p, int arms, int salt) {
    const float w = high * 0.095f;
    shadeUnder(d, {x + w * 1.4f, foot}, w * 3.4f, w * 0.9f, p.line, 0.5f);
    const auto ribs = [&](const Path& way, float wide) {
        for (const float off : {-0.35f, 0.3f}) {
            Path rib = way;
            for (std::size_t i = 0; i < rib.size(); ++i) {
                const Spot a = way[i ? i - 1 : 0], b = way[std::min(i + 1, way.size() - 1)];
                const float l = std::max(0.01f, std::hypot(b.x - a.x, b.y - a.y));
                rib[i].x -= (b.y - a.y) / l * wide * off, rib[i].y += (b.x - a.x) / l * wide * off;
            }
            d.line(rib, 0.45f, p.line, 0.3f, 0.3f, 0.7f);
        }
    };
    for (int i = 0; i < arms; ++i) {
        const float side = (i + salt) % 2 ? 1.0f : -1.0f,
                    at = foot - high * (0.3f + 0.13f * static_cast<float>(i) + 0.06f * d.chance(salt + i));
        const float out = high * 0.24f, up = high * (0.24f + 0.14f * d.chance(salt + 9 + i));
        const Path way = curve({{x, at},
                                {x + side * out * 0.7f, at - high * 0.01f},
                                {x + side * out, at - high * 0.1f},
                                {x + side * out, at - up}},
                               5);
        limb(d, way, w * 0.72f, w * 0.66f, p, salt + 30 + i, 0.75f, true);
        ribs(way, w * 0.7f);
    }
    const Path body = curve({{x, foot}, {x + w * 0.15f, foot - high * 0.5f}, {x, foot - high + w}}, 6);
    limb(d, body, w * 0.95f, w, p, salt + 60, 0.8f, true);
    ribs(body, w);
}

} // namespace

Model::Picture billowTrees(float scale, bool parchment, std::uint32_t color, int variant) {
    return clumpTrees(scale, parchment, color, variant, {7, 0.17f, false}, 0xd6e08a, 9100);
}

Model::Picture leafyTrees(float scale, bool parchment, std::uint32_t color, int variant) {
    return clumpTrees(scale, parchment, color, variant, {9, 0.2f, true}, 0xdcf0b4, 9300);
}

Model::Picture flameTrees(float scale, bool parchment, std::uint32_t color, int variant) {
    // One color gives the whole wood: some trees are redder than it, some more golden.
    const auto shade = [&](int n) {
        static constexpr std::array<std::uint32_t, 3> kTurn = {0xa82a22, 0xe0a828, 0xc87820};
        PenColors p = penColors(color, 0xffdf9a);
        if (n % 4) {
            const Tone t = mix(toneOf(color), toneOf(kTurn[static_cast<std::size_t>(n % 4 - 1)]), 0.55f);
            p = {mix(t, toneOf(0xffdf9a), 0.6f), t, lit(t, 0.6f), p.line};
        } else {
            p.pale = mix(p.main, toneOf(0xffdf9a), 0.6f);
        }
        return p;
    };
    Drawn d(variant < 2    ? 32.0f
            : variant == 2 ? 60.0f
                           : 104.0f,
            variant < 2    ? 54.0f
            : variant == 2 ? 62.0f
                           : 84.0f,
            scale, 9500 + static_cast<std::uint32_t>(variant) * 37);
    if (variant == 0) {
        flame(d, 15.5f, 50, 11.5f, 45, shade(0), 1);
    } else if (variant == 1) {
        flame(d, 15.5f, 50, 12.5f, 40, shade(2), 1);
    } else if (variant == 2) {
        flame(d, 32, 48, 10.5f, 43, shade(1), 1);
        flame(d, 17, 55, 11, 42, shade(2), 400);
        flame(d, 44, 58, 11, 40, shade(0), 800);
    } else {
        const std::array<Spot, 12> at = {{{34, 46},
                                          {56, 44},
                                          {76, 48},
                                          {22, 56},
                                          {45, 57},
                                          {66, 58},
                                          {88, 60},
                                          {14, 68},
                                          {34, 70},
                                          {55, 72},
                                          {76, 73},
                                          {44, 81}}};
        for (std::size_t i = 0; i < at.size(); ++i) {
            const int k = static_cast<int>(i) * 400 + 1;
            flame(d, at[i].x, at[i].y, 9.5f + 1.5f * d.chance(k), 35 + 8 * d.chance(k + 1),
                  shade(static_cast<int>(i * 7 % 5 + i)), k + 2);
        }
    }
    return d.finish(parchment, color);
}

Model::Picture darkPines(float scale, bool parchment, std::uint32_t color, int variant) {
    Drawn d(variant < 2    ? 36.0f
            : variant == 2 ? 62.0f
                           : 104.0f,
            variant < 2    ? 60.0f
            : variant == 2 ? 66.0f
                           : 88.0f,
            scale, 9700 + static_cast<std::uint32_t>(variant) * 41);
    PenColors p = penColors(color, 0xc6cf7c);
    p.line = mix(p.line, toneOf(0x1a1c0c), 0.5f);
    if (variant == 0) {
        pine(d, 17, 55, 13.5f, 51, p, 1);
    } else if (variant == 1) {
        pine(d, 17, 55, 11, 44, p, 300);
    } else if (variant == 2) {
        pine(d, 33, 50, 12, 46, p, 1);
        pine(d, 17, 58, 12.5f, 45, p, 300);
        pine(d, 45, 61, 12, 42, p, 600);
    } else {
        const std::array<Spot, 10> at = {
            {{32, 50}, {54, 48}, {76, 52}, {20, 62}, {43, 62}, {65, 64}, {87, 66}, {31, 76}, {54, 79}, {76, 78}}};
        for (std::size_t i = 0; i < at.size(); ++i) {
            const int k = static_cast<int>(i) * 400 + 1;
            pine(d, at[i].x, at[i].y, 11.5f + 2 * d.chance(k), 42 + 7 * d.chance(k + 1), p, k + 2);
        }
    }
    return d.finish(parchment, color);
}

Model::Picture mossTrees(float scale, bool parchment, std::uint32_t color, int variant) {
    Drawn d(variant == 2 ? 92.0f : 62.0f, 68, scale, 9900 + static_cast<std::uint32_t>(variant) * 43);
    const PenColors p = penColors(color, 0xe0d27c), bark = penColors(0x5d4a36, 0xb89a74);
    const auto tree = [&](float x, float foot, float size, int salt) {
        shadeUnder(d, {x + size * 0.1f, foot}, size * 0.95f, size * 0.24f, p.line, 0.6f);
        for (int i = 0; i < 5; ++i) { // roots that stand out of the water
            const float side = static_cast<float>(i) - 2;
            limb(d,
                 curve({{x + side * size * 0.03f, foot - size * 0.55f},
                        {x + side * size * 0.1f, foot - size * 0.25f},
                        {x + side * size * 0.2f, foot - std::abs(side) * size * 0.03f}},
                       3),
                 size * 0.075f, size * 0.025f, bark, salt + 700 + i * 20, 0.5f);
        }
        limb(d,
             curve({{x, foot - size * 0.45f},
                    {x - size * 0.05f, foot - size * 0.75f},
                    {x + size * 0.05f, foot - size * 1.1f}},
                   4),
             size * 0.1f, size * 0.08f, bark, salt + 800, 0.6f);
        const auto moss = [&](float cx, float cy, float rx, int k) {
            for (int i = 0; i < 9; ++i) {
                const float u = -0.85f + 1.7f * (static_cast<float>(i) + 0.6f * d.chance(k + i)) / 9,
                            l = size * (0.22f + 0.36f * d.chance(k + 20 + i));
                const Path strand = curve({{cx + u * rx, cy},
                                           {cx + u * rx + 0.5f, cy + l * 0.5f},
                                           {cx + u * rx + size * 0.05f * (d.chance(k + 40 + i) - 0.5f), cy + l}},
                                          3);
                d.line(strand, size * 0.085f, mix(p.main, p.dark, 0.35f + 0.4f * d.chance(k + 60 + i)), 1, 0.15f,
                       0.95f);
                d.line(strand, 0.4f, p.line, 0.5f, 0.1f, 0.75f);
            }
        };
        struct At {
            float x, y, rx, ry;
        };
        const std::array<At, 5> all = {{{0.05f, -1.45f, 0.5f, 0.28f},
                                        {-0.48f, -1.22f, 0.44f, 0.25f},
                                        {0.52f, -1.18f, 0.44f, 0.25f},
                                        {-0.02f, -1.02f, 0.46f, 0.23f},
                                        {-0.62f, -0.92f, 0.3f, 0.17f}}};
        for (std::size_t i = 0; i < all.size(); ++i) {
            const int k = salt + static_cast<int>(i) * 400;
            const Spot c{x + size * all[i].x, foot + size * all[i].y};
            if (i) moss(c.x, c.y + size * all[i].ry * 0.5f, size * all[i].rx, k + 350);
            clump(d, c, size * all[i].rx, size * all[i].ry, {8, 0.2f, true}, p, k, 0.75f);
        }
    };
    if (variant < 2) {
        tree(31, 62, variant ? 27.0f : 29.0f, 1 + variant * 3000);
    } else {
        tree(61, 56, 24, 1);
        tree(30, 63, 27, 3000);
    }
    return d.finish(parchment, color);
}

Model::Picture flatTrees(float scale, bool parchment, std::uint32_t color, int variant) {
    Drawn d(variant == 2 ? 104.0f : 74.0f, 50, scale, 10100 + static_cast<std::uint32_t>(variant) * 47);
    const PenColors p = penColors(color, 0xf0d98c), bark = penColors(0x6e4f33, 0xc7a27c);
    const auto tree = [&](float x, float foot, float size, int salt) {
        const auto s = [&](float u, float v) { return Spot{x + u * size, foot + v * size}; };
        shadeUnder(d, s(0.15f, 0), size * 0.8f, size * 0.13f, p.line, 0.5f);
        clump(d, s(0.2f, -1.06f), size * 0.62f, size * 0.15f, {9, 0.24f, true}, p, salt, 0.7f); // the layer behind
        limb(d, curve({s(0, 0.02f), s(-0.05f, -0.3f), s(0.04f, -0.55f)}, 4), size * 0.07f, size * 0.05f, bark,
             salt + 800, 0.6f);
        limb(d, curve({s(0.02f, -0.48f), s(-0.2f, -0.68f), s(-0.5f, -0.84f)}, 4), size * 0.045f, size * 0.02f, bark,
             salt + 820, 0.5f);
        limb(d, curve({s(0.03f, -0.52f), s(0.2f, -0.68f), s(0.48f, -0.78f)}, 4), size * 0.045f, size * 0.02f, bark,
             salt + 840, 0.5f);
        limb(d, curve({s(0.03f, -0.52f), s(0.03f, -0.75f), s(0.12f, -1.0f)}, 4), size * 0.04f, size * 0.02f, bark,
             salt + 860, 0.5f);
        clump(d, s(-0.48f, -0.88f), size * 0.5f, size * 0.12f, {9, 0.24f, true}, p, salt + 400, 0.7f);
        clump(d, s(0.52f, -0.8f), size * 0.44f, size * 0.11f, {8, 0.24f, true}, p, salt + 1200, 0.7f);
    };
    if (variant < 2) {
        tree(36, 45, variant ? 30.0f : 33.0f, 1 + variant * 3000);
    } else {
        tree(72, 38, 27, 1);
        tree(34, 46, 31, 3000);
    }
    return d.finish(parchment, color);
}

Model::Picture cacti(float scale, bool parchment, std::uint32_t color, int variant) {
    Drawn d(variant == 2 ? 62.0f : 40.0f, 54, scale, 10300 + static_cast<std::uint32_t>(variant) * 53);
    const PenColors p = penColors(color, 0xd9e6a0);
    if (variant == 0) {
        cactus(d, 19, 49, 44, p, 2, 1);
    } else if (variant == 1) {
        cactus(d, 19, 49, 38, p, 3, 2);
    } else {
        cactus(d, 42, 44, 32, p, 2, 4);
        cactus(d, 20, 50, 44, p, 2, 7);
        cactus(d, 53, 50, 13, p, 0, 11);
    }
    return d.finish(parchment, color);
}

Model::Picture ancientTree(float scale, bool parchment, std::uint32_t color, int variant) {
    Drawn d(150, 124, scale, 10500 + static_cast<std::uint32_t>(variant) * 59);
    const PenColors p = penColors(color, 0xe2dd9a), bark = penColors(0x80573c, 0xd0a486);
    const Tone rim = mix(p.line, toneOf(0x2c2610), 0.5f);
    const float x = variant ? 70.0f : 77.0f;
    shadeUnder(d, {x + 6, 113}, 62, 12, rim, 0.55f);
    const Spot c{variant ? 72.0f : 75.0f, variant ? 51.0f : 46.0f};
    const float rx = variant ? 54.0f : 69.0f, ry = variant ? 47.0f : 38.0f;
    Path around = crownPath(d, c, rx, ry, {variant ? 47 : 53, 0.05f, false}, 1 + variant * 300);
    for (std::size_t i = 0; i < around.size(); ++i) { // boughs that reach out further than others, and ragged leaves
        const float a = std::atan2((around[i].y - c.y) / ry, (around[i].x - c.x) / rx);
        const float bough =
            paint::noise(static_cast<std::uint32_t>(variant) + 31, 4 + 2.2f * std::cos(a), 4 + 2.2f * std::sin(a)) -
            0.55f;
        const float k = 1 + 0.26f * bough + 0.045f * (d.chance(2000 + static_cast<int>(i)) - 0.5f);
        around[i] = {c.x + (around[i].x - c.x) * k, c.y + (around[i].y - c.y) * k};
    }
    const std::uint32_t seed = variant ? 410 : 400;
    d.fill(around, [&](float u, float v) {
        const float a = (u - c.x) / rx, b = (v - c.y) / ry, out = nearest(around, u, v).far;
        const float leaf = paint::noise(seed, u / 1.5f, v / 1.3f), cloud = paint::fbm(seed + 1, u / 13, v / 9) - 0.5f;
        const float spots = paint::fbm(seed + 2, u / 4, v / 3.2f) - 0.5f;
        const float light = 0.5f - 0.42f * b - 0.15f * a + 1.1f * cloud + 0.7f * spots + 0.3f * (leaf - 0.5f);
        Tone t = mix(mix(p.dark, p.main, ease(-0.1f, 0.45f, light)), p.pale, 0.85f * ease(0.5f, 1.15f, light));
        // Leaves in the shade all around its edge, deeper below.
        const float deep = 1.9f + 3.4f * ease(0, 0.9f, b) + 7.5f * (leaf - 0.38f);
        return Ink{mix(rim, t, ease(deep - 0.5f, deep + 0.5f, out)), 1};
    });
    const float in = variant ? 0.8f : 1.0f;
    const auto s = [&](float u, float v) { return Spot{x + u * (v < 72 ? in : 1.0f), v}; };
    // Branches first, then the trunk over where they start, then its roots.
    const float turn = variant ? -1.0f : 1.0f;
    const auto branch = [&](const Path& way, float from, float to, int k) {
        limb(d, curve(way, 5), from, to, bark, k, 0.9f);
    };
    branch({s(turn * 3, 78), s(turn * 16, 62), s(turn * 34, 55), s(turn * 46, 46)}, 4.6f, 0.7f, 600);
    branch({s(turn * 24, 59), s(turn * 30, 48), s(turn * 31, 38)}, 2.1f, 0.5f, 620);
    branch({s(turn * -2, 78), s(turn * -12, 64), s(turn * -32, 58), s(turn * -48, 50)}, 4.8f, 0.7f, 640);
    branch({s(turn * -22, 61), s(turn * -28, 51), s(turn * -25, 42)}, 2, 0.5f, 660);
    branch({s(turn * 1, 76), s(turn * 3, 58), s(turn * -5, 44), s(turn * -4, 32)}, 4.4f, 0.7f, 680);
    branch({s(turn * 1, 56), s(turn * 9, 46), s(turn * 13, 36)}, 2, 0.5f, 700);
    branch({s(0, 100), s(turn * 1.5f, 88), s(0, 74)}, 9, 6.6f, 720);
    for (const float u : {-1.0f, 1.0f, -0.55f, 0.6f, 0.05f}) {
        const int k = 740 + static_cast<int>(u * 100) * 3 + 400;
        branch({s(u * 5, 92), s(u * 11, 103), s(u * 20, 108 + 5 * (1 - std::abs(u))),
                s(u * 33, 110 + 8 * (1 - std::abs(u)))},
               4.2f, 0.6f, k);
    }
    for (int i = 0; i < 7; ++i) { // the bark's lines, which hide where its parts meet
        const float u = -6 + 2.1f * static_cast<float>(i) + d.chance(800 + i), high = 72 + 9 * d.chance(810 + i);
        d.line(curve({s(u * 1.25f, 105 - 2 * d.chance(820 + i)), s(u * 0.85f + 0.8f, 92), s(u * 0.75f, high)}, 4), 0.8f,
               bark.line, 0.3f, 0.2f, 0.85f);
    }
    for (int i = 0; i < (variant ? 16 : 20); ++i) { // leaves in front of the branches
        const float a = 2 * kPi * d.chance(900 + i), r = 0.25f + 0.6f * std::sqrt(d.chance(930 + i));
        const Spot at{c.x + rx * r * std::cos(a), c.y + ry * (r * std::sin(a) * 0.85f - 0.05f)};
        if (at.y > 66 && std::abs(at.x - x) < 16) continue;
        const float w = 3 + 3.5f * d.chance(960 + i);
        d.fill(crownPath(d, at, w, w * 0.65f, {7, 0.3f, false}, 1000 + i * 40), [&](float u, float v) {
            const float leaf = paint::noise(seed + 3, u / 1.4f, v / 1.2f);
            return Ink{mix(p.main, leaf > 0.42f ? p.pale : p.dark, std::abs(leaf - 0.42f) * 1.5f), 1};
        });
    }
    d.fade([&](float u, float v) { return 1 - ease(112, 121, v + 4 * (grain(3, u / 6, v / 6) - 0.5f)); });
    return d.finish(parchment, color);
}

} // namespace dnd::stamps
