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

Path closed(Path p) {
    p.push_back(p.front());
    return p;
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
        const float light = 0.50f - 0.55f * a + 0.55f * (up - 0.45f) + 1.0f * cloud;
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
    d.line(closed(around), 1.7f, p.line, 1, 1);
}

// A pine whose branches hang: tiers of them, the lower ones behind.
void pine(Drawn& d, float x, float foot, float half, float high, const PenColors& p, int salt) {
    const PenColors bark = penColors(kBark, 0xc9a27a);
    shadeUnder(d, {x + half * 0.25f, foot}, half * 1.2f, half * 0.33f, p.line, 0.6f);
    limb(d, {{x, foot}, {x, foot - high * 0.07f}, {x, foot - high * 0.16f}}, half * 0.12f, half * 0.1f, bark, salt,
         0.5f);
    constexpr int kTiers = 5;
    const float low = foot - high * 0.07f, tall = high * 0.93f;
    for (int i = 0; i < kTiers; ++i) {
        const float t = static_cast<float>(i) / kTiers,
                    wide = half * (1 - 0.86f * t) * (0.9f + 0.2f * d.chance(salt + i));
        const float bottom = low - tall * t * 0.86f, top = std::max(low - tall, bottom - tall * 0.33f);
        const int teeth = std::max(2, 5 - i / 2);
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
            const float light = 0.62f - 0.62f * q - 0.42f * a + 0.9f * strand;
            return Ink{mix(mix(p.dark, p.main, ease(0, 0.5f, light)), p.pale, 0.6f * ease(0.6f, 1.1f, light)), 1};
        });
        d.line(Path(tier.begin() + 1, tier.end()), 1.05f, p.line, 0.6f, 0.6f, 0.95f);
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

Model::Picture flameTrees(float scale, bool parchment, std::uint32_t color, int variant) {
    // One color gives the whole wood: some trees are redder than it, some more golden.
    const auto shade = [&](int n) {
        static constexpr std::array<std::uint32_t, 3> kTurn = {0x7c2420, 0xa87e1e, 0x6a2018};
        PenColors p = penColors(color, 0xffdf9a);
        if (n % 4) {
            const Tone t = mix(toneOf(color), toneOf(kTurn[static_cast<std::size_t>(n % 4 - 1)]), 0.72f);
            p = {mix(t, toneOf(0xf0c888), 0.42f), t, lit(t, 0.58f), p.line};
        } else {
            p.pale = mix(p.main, toneOf(0xf0c888), 0.42f);
        }
        p.line = mix(lit(p.main, 0.38f), toneOf(0x1e0e08), 0.35f);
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

} // namespace dnd::stamps
