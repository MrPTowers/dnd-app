// Gray crags and grassy mounds as colored pen drawings (#548). A crag is bare rock on its left, split by cracks, and
// long spurs on its right that show the land it stands on.

#include "core/stamp_drawn.h"
#include "core/stamp_ranges.h"
#include "core/world_paint_piece.h"

#include <algorithm>
#include <cmath>

namespace dnd::stamps {

namespace {

struct Scarp {
    float x, foot, high, left, right;
    float lean = 0.1f; // where its ridge comes down, of its height
    int ribs = 5;      // of bare rock
    int spurs = 5;     // on the other side
    float rock = 0.3f; // how far down that one is bare too
    float blunt = 0;   // how wide its top is, of its height
};
struct ScarpColors {
    Tone pale, main, dark, line, ground;
};

float acrossAt(const Path& p, float y) { // of a line that only goes down
    if (y <= p.front().y) return p.front().x;
    for (std::size_t i = 1; i < p.size(); ++i)
        if (y <= p[i].y) {
            const float f = (y - p[i - 1].y) / std::max(1e-3f, p[i].y - p[i - 1].y);
            return p[i - 1].x + (p[i].x - p[i - 1].x) * f;
        }
    return p.back().x;
}

void scarp(Drawn& d, const Scarp& m, const ScarpColors& c, int salt, bool leans = false) {
    const float H = m.high, top = m.foot - H;
    const auto seed = static_cast<std::uint32_t>(salt);
    const auto own = [&](int n) { return d.chance(salt + 200 + n); };
    const float half = m.blunt * H * 0.5f;
    // Slopes in the sun have more color than the flat land.
    const float gray = (c.ground.r + c.ground.g + c.ground.b) / 3;
    const auto vivid = [&](float q) { return std::max(0.0f, gray + (q - gray) * 1.28f); };
    const Tone rich{vivid(c.ground.r), vivid(c.ground.g), vivid(c.ground.b)};
    // Its edges go down in a few long steps, steep and then flatter.
    const auto edge = [&](float from, float reach, int n) {
        Path p{{from, top}};
        const int steps = H > 40 ? 5 : 4;
        float wide = 0, v = 0;
        for (int i = 1; i < steps; ++i) {
            v = (static_cast<float>(i) + 0.5f * (d.chance(n + i) - 0.5f)) / static_cast<float>(steps);
            wide = std::max(wide + 0.05f, v * (1 + (i % 2 ? 0.20f : -0.10f) * (0.3f + d.chance(n + 10 + i))));
            p.push_back({from + reach * wide * 0.5f + reach * v * 0.38f, top + H * (v - 0.03f)});
            p.push_back({from + reach * wide, top + H * v});
        }
        p.push_back({from + reach, m.foot});
        return p;
    };
    const Path left = edge(m.x - half, half - m.left, salt + 1), right = edge(m.x + half, m.right - half, salt + 50);
    Path ridge{{m.x + half * 0.4f, top}};
    for (int i = 1; i <= 6; ++i) {
        const float v = static_cast<float>(i) / 6;
        ridge.push_back(
            {m.x + half * 0.4f + (m.lean * v + (i % 2 ? 0.035f : -0.025f) * (0.4f + 1.2f * own(150 + i))) * H,
             top + H * v});
    }
    Path all = left;
    std::reverse(all.begin(), all.end());
    all.insert(all.end(), right.begin(), right.end());
    const float low = leans ? 0.52f : 0.84f; // one that leans on another melts into it
    d.fill(all, [&](float x, float y) {
        const float v = (y - top) / H, g = acrossAt(ridge, y);
        const float cloud = paint::fbm(seed + 1, x / (H * 0.16f), y / (H * 0.16f)) - 0.5f,
                    fine = paint::noise(seed + 2, (x - m.x) / (H * 0.02f), y / (H * 0.07f)) - 0.5f,
                    down = std::max(0.12f, v) * H;
        Ink o;
        if (x < g) { // wide facets that spread out from the top
            const float a = std::clamp((g - x) / (down * m.left / H), 0.0f, 1.0f);
            const float p = a * static_cast<float>(m.ribs) * 0.5f + own(1) + 0.5f * cloud, f = p - std::floor(p);
            const int rib = static_cast<int>(std::floor(p)) + 8;
            const float light = 0.70f + 0.25f * (own(rib) - 0.5f) + 0.25f * f - 0.75f * (1 - ease(0.06f, 0.34f, f)) +
                                0.35f * cloud + 0.2f * fine;
            o.tone = light < 0.45f ? mix(c.dark, c.main, ease(-0.15f, 0.45f, light))
                                   : mix(c.main, c.pale, ease(0.45f, 0.95f, light));
            const float bare = ease(0.66f, 0.74f, v + 0.6f * cloud + 0.3f * (own(rib + 20) - 0.5f));
            o.tone = mix(o.tone, lit(c.ground, 0.84f + 0.42f * light), 0.92f * bare);
        } else {
            const float b = std::clamp((x - g) / (down * m.right / H), 0.0f, 1.0f);
            const float p = b * static_cast<float>(m.spurs) * 0.5f + own(2) + 0.5f * cloud, f = p - std::floor(p);
            const int spur = static_cast<int>(std::floor(p)) + 8;
            const float light = 0.32f + 0.6f * ease(0.3f, 0.9f, f) * (0.5f + own(spur + 40)) -
                                0.25f * (1 - ease(0, 0.25f, b)) + 0.4f * cloud + 0.2f * fine;
            const Tone stone = mix(c.dark, mix(c.main, c.pale, 0.3f), ease(0.1f, 0.9f, light)),
                       land = lit(rich, 0.56f + 0.92f * ease(0, 1, light));
            o.tone = mix(
                stone, land,
                ease(m.rock - 0.06f, m.rock + 0.04f, v + 0.55f * cloud + 0.3f * (own(spur + 60) - 0.5f) + 0.2f * b));
        }
        o.solid = 1 - ease(low, 1.0f, v + 0.26f * cloud);
        return o;
    });
    const float pen = std::clamp(H * 0.02f, 0.8f, 1.5f);
    // Cracks start somewhere down the face and split once.
    const auto crack = [&](float side, float at, float v0, float v1, int n) {
        const float reach = side < 0 ? m.left : m.right;
        const auto spot = [&](float v, float a) {
            return Spot{acrossAt(ridge, top + v * H) + side * a * reach * v + sway(d, n++, 0.012f) * H, top + v * H};
        };
        const float mid = (v0 + v1) / 2;
        d.line({spot(v0, at), spot((v0 + mid) / 2, at + 0.02f), spot(mid, at + 0.01f), spot((v1 + mid) / 2, at + 0.05f),
                spot(v1, at + 0.06f)},
               pen * 0.85f, c.line, 0.7f, 0.05f, 0.9f);
        if (v1 - v0 > 0.3f)
            d.line({spot(mid, at + 0.01f), spot((v1 + mid) / 2, at - 0.06f), spot(v1 * 0.96f, at - 0.13f)}, pen * 0.65f,
                   c.line, 0.6f, 0.05f, 0.85f);
    };
    const float most = leans ? 0.6f : 0.92f;
    for (int i = 0; i < m.ribs / 2; ++i) {
        const float v0 = 0.14f + 0.36f * own(80 + i);
        crack(-1, (static_cast<float>(i) + 0.35f + 0.4f * own(90 + i)) / (static_cast<float>(m.ribs) * 0.5f), v0,
              std::min(most, v0 + 0.2f + 0.35f * own(100 + i)), salt + 400 + i * 20);
    }
    for (int i = 0; i < (m.spurs + 1) / 2; ++i) {
        const float v0 = 0.16f + 0.36f * own(120 + i);
        crack(1, (static_cast<float>(i) + 0.3f + 0.4f * own(130 + i)) / (static_cast<float>(m.spurs) * 0.5f + 0.5f), v0,
              std::min(most, v0 + 0.25f + 0.35f * own(140 + i)), salt + 700 + i * 20);
    }
    const auto part = [&](const Path& p, float to) {
        Path out;
        for (const Spot& q : p)
            if (q.y <= top + to * H) out.push_back(q);
        if (out.size() < 2) out = {p[0], p[1]};
        return out;
    };
    d.line(part(ridge, leans ? 0.5f : 0.55f + 0.3f * own(7)), pen, c.line, 1, 0.1f, 0.95f);
    d.line(part(left, leans ? 0.62f : 0.97f), pen * 1.25f, c.line, 1, 0.15f);
    d.line(part(right, leans ? 0.7f : 0.97f), pen * 1.3f, c.line, 1, 0.15f);
    if (half > 0)
        d.line(
            {left.front(), {m.x - 0.3f * half, top + 0.05f * H}, {m.x + 0.4f * half, top - 0.01f * H}, right.front()},
            pen * 1.25f, c.line, 1, 1);
    if (leans) return;
    // Smaller ones stand against it, on both sides of its ridge.
    const int many = H > 70 ? 4 : H > 44 ? 3 : H > 30 ? 2 : 1;
    for (int i = 0; i < many; ++i) {
        const bool onRock = i % 2 == (own(30) < 0.5f ? 0 : 1);
        const float v = 0.34f + 0.30f * static_cast<float>(i) / static_cast<float>(many) + 0.1f * own(31 + i),
                    y = top + v * H, tall = H * (0.24f + 0.14f * own(41 + i)),
                    at = (onRock ? -0.62f : 0.58f) * (0.55f + 0.7f * own(51 + i));
        scarp(d,
              {acrossAt(ridge, y) + at * v * (onRock ? m.left : m.right), y + tall, tall,
               tall * (0.5f + 0.3f * own(61 + i)), tall * (0.9f + 0.6f * own(71 + i)), 0.12f, 2, 3,
               onRock ? 0.5f : 0.02f},
              c, salt + 1000 + i * 400, true);
    }
}

} // namespace

Model::Picture cragPeaks(float scale, bool parchment, std::uint32_t color, int v, std::uint32_t ground) {
    struct Range {
        float wide, tall;
        std::vector<Scarp> all; // the farthest first
    };
    static const std::vector<Range> kRanges = {
        // A broad massif
        {176,
         100,
         {{112, 78, 54, 30, 60, .2f, 3, 5, .25f},
          {78, 86, 80, 52, 82, .14f, 7, 6, .36f},
          {40, 92, 42, 30, 50, .25f, 4, 4, .25f},
          {112, 95, 34, 30, 58, .15f, 3, 5, .1f}}},
        // A range that climbs to the right
        {196,
         118,
         {{136, 64, 56, 30, 54, .25f, 4, 5, .2f},
          {112, 76, 50, 30, 70, .3f, 3, 6, .08f},
          {84, 88, 58, 32, 76, .25f, 4, 7, .2f},
          {56, 101, 50, 28, 76, .3f, 3, 6, .08f},
          {32, 110, 40, 26, 56, .2f, 4, 5, .25f}}},
        // Two summits side by side
        {160,
         98,
         {{92, 84, 62, 34, 62, .16f, 4, 6, .42f},
          {54, 88, 76, 46, 60, 0, 7, 5, .42f},
          {78, 94, 34, 26, 66, .15f, 3, 6, .05f}}},
        // One horn with a long back
        {164, 92, {{50, 85, 78, 40, 108, .35f, 5, 9, .14f}, {28, 88, 34, 24, 44, .2f, 3, 4, .2f}}},
        // Foothills, hardly any rock on them
        {168,
         50,
         {{112, 35, 25, 22, 50, .3f, 3, 5, .03f},
          {62, 40, 31, 26, 62, .3f, 3, 6, .03f},
          {30, 45, 22, 22, 50, .3f, 2, 5, 0},
          {92, 47, 20, 22, 54, .3f, 2, 5, 0}}},
        // A range that climbs to the left
        {180,
         112,
         {{48, 62, 56, 42, 54, .1f, 6, 5, .42f},
          {76, 74, 46, 32, 62, .2f, 3, 6, .15f},
          {104, 89, 60, 42, 66, .15f, 5, 6, .28f},
          {74, 99, 36, 34, 60, .2f, 3, 6, .08f},
          {134, 105, 38, 32, 44, .15f, 3, 4, .15f}}},
        // A blunt one with a shoulder
        {164,
         90,
         {{104, 76, 46, 30, 56, .2f, 3, 6, .2f, .1f},
          {68, 82, 68, 52, 68, .05f, 9, 5, .5f, .14f},
          {36, 87, 34, 32, 44, .15f, 4, 4, .25f}}},
        // A comb of teeth
        {184,
         82,
         {{146, 56, 34, 20, 36, .15f, 2, 4, .3f},
          {122, 62, 46, 24, 50, .2f, 3, 4, .25f},
          {100, 67, 38, 22, 48, .25f, 2, 4, .12f},
          {78, 70, 56, 30, 58, .18f, 4, 5, .32f},
          {52, 74, 42, 24, 52, .22f, 3, 4, .12f},
          {30, 77, 46, 28, 46, .12f, 4, 4, .3f}}},
    };
    const auto n = static_cast<std::size_t>(std::clamp(v, 0, static_cast<int>(kRanges.size()) - 1));
    const Range& r = kRanges[n];
    Drawn d(r.wide, r.tall, scale, static_cast<std::uint32_t>(5200 + n * 41));
    const Tone m = toneOf(color), under = toneOf(ground ? ground : 0x8c6c2c);
    const ScarpColors c{mix(m, toneOf(0xf4eef0), 0.68f), lit(m, 1.18f), lit(m, 0.66f),
                        mix(lit(m, 0.26f), toneOf(0x1c1414), 0.5f), under};
    int salt = 1;
    for (const Scarp& s : r.all) scarp(d, s, c, salt), salt += 3000;
    return d.finish(parchment, color);
}

Model::Picture mounds(float scale, bool parchment, std::uint32_t color, int v) {
    struct Hump {
        float x, foot, high, left, right;
    };
    static const std::vector<std::vector<Hump>> kAll = {
        {{48, 38, 24, 36, 46}},
        {{70, 30, 20, 28, 34}, {38, 40, 24, 32, 44}},
        {{60, 24, 17, 26, 30}, {30, 34, 20, 24, 32}, {78, 40, 22, 34, 32}}};
    const auto n = static_cast<std::size_t>(std::clamp(v, 0, 2));
    Drawn d(112, 46, scale, static_cast<std::uint32_t>(5900 + n * 37));
    const PenColors c = penColors(color, 0xf4e6a0);
    int salt = 1;
    for (const Hump& h : kAll[n]) {
        Path top;
        for (int i = 0; i <= 24; ++i) {
            const float t = static_cast<float>(i) / 24, x = h.x - h.left + (h.left + h.right) * t,
                        u = x < h.x ? (h.x - x) / h.left : (x - h.x) / h.right;
            top.push_back({x, h.foot - h.high * (0.5f + 0.5f * std::cos(kPi * std::min(1.0f, u))) *
                                           (1 + sway(d, salt + i, 0.03f))});
        }
        Path all = top;
        all.push_back({h.x + h.right * 0.6f, h.foot + 3}), all.push_back({h.x - h.left * 0.6f, h.foot + 3});
        const auto seed = static_cast<std::uint32_t>(salt);
        d.fill(all, [&](float x, float y) {
            const float u = (x - h.x) / (x < h.x ? h.left : h.right), cloud = paint::fbm(seed, x / 5, y / 4) - 0.5f,
                        hair = paint::noise(seed + 1, (x - 0.5f * y * (u < 0 ? -1.0f : 1.0f)) / 0.9f, y / 5) - 0.5f;
            const float l = 0.62f - 0.6f * u + 0.5f * cloud + 0.4f * hair;
            return Ink{l < 0.45f ? mix(c.dark, c.main, ease(-0.3f, 0.45f, l))
                                 : mix(c.main, c.pale, 0.9f * ease(0.45f, 1.1f, l)),
                       (1 - ease(h.foot - h.high * 0.34f, h.foot + 1, y + 3 * cloud)) *
                           (1 - ease(0.72f, 1, std::abs(u)))};
        });
        for (int i = 0; i < 15; ++i) { // grass combed down its sides
            const int k = salt + 100 + i * 4;
            const float u = -0.75f + 1.5f * d.chance(k), x = h.x + u * (u < 0 ? h.left : h.right),
                        y = h.foot - h.high * (0.5f + 0.5f * std::cos(kPi * u)) * (0.92f - 0.5f * d.chance(k + 1)),
                        len = h.high * (0.15f + 0.2f * d.chance(k + 2));
            d.line({{x, y}, {x + u * len * 0.9f, y + len * 0.55f}, {x + u * len * 2, y + len}}, 0.7f,
                   u > 0 ? c.line : c.dark, 0.5f, 0.1f, 0.75f);
        }
        d.line(top, 1.0f, c.line, 0.05f, 0.05f, 0.8f);
        salt += 500;
    }
    return d.finish(parchment, color);
}

} // namespace dnd::stamps
