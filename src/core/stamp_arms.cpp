// An octopus and giant tentacles (#554).

#include "core/stamp_beast_parts.h"

#include <algorithm>
#include <cmath>

namespace dnd::stamps {

std::uint32_t blendColor(std::uint32_t a, std::uint32_t b, float t, float light) {
    std::uint32_t out = 0;
    for (const int s : {16, 8, 0}) {
        const auto x = static_cast<float>(a >> s & 255), y = static_cast<float>(b >> s & 255);
        out |= static_cast<std::uint32_t>(std::clamp((x + (y - x) * t) * light, 0.0f, 255.0f)) << s;
    }
    return out;
}

void surface(Creature& c, bool parchment, float x, float y, float r) {
    c.sink({x, y, r * 1.35f});
    const Hide foam{0xcfe6e6, false, 0, 1.1f, 0, 0}, dark{0x1f3a44, false, 0, 1, 0, 0, 0, 0, 1, 0x1f3a44};
    for (int i = 0; i < 4; ++i) {
        const float w = r * (1.18f + 0.3f * static_cast<float>(i)),
                    from = i == 0 ? -0.2f : 0.2f + 0.75f * static_cast<float>(i - 1), len = i == 0 ? 3.5f : 1.1f;
        Limb l;
        for (int j = 0; j <= 14; ++j) {
            const float t = static_cast<float>(j) / 14, a = from + len * t;
            l.push_back({x + w * std::cos(a), y + 0.5f + w * 0.3f * std::sin(a) + 0.2f * std::sin(t * 21),
                         (i == 0 ? 0.42f : 0.3f) * std::sin(3.14159f * (0.06f + 0.88f * t))});
        }
        if (!parchment && i % 2 == 0) c.flesh({l}, 0, foam);
        for (Dab& q : l) q.y += parchment || i % 2 ? 0.0f : 0.75f;
        c.ink(l, dark, i == 0 ? 0.7f : 0.55f);
    }
}

void suckers(Creature& c, const Limb& limb, float side, float from, float to, const Hide& cup, const Hide& pit) {
    const Limb s = smooth(limb, 8);
    float total = 0, gone = 0;
    for (std::size_t i = 1; i < s.size(); ++i) total += std::hypot(s[i].x - s[i - 1].x, s[i].y - s[i - 1].y);
    float next = from * total;
    for (std::size_t i = 1; i + 1 < s.size(); ++i) {
        const float dx = s[i + 1].x - s[i - 1].x, dy = s[i + 1].y - s[i - 1].y, n = std::hypot(dx, dy) + 1e-4f,
                    r = s[i].r, tx = dx / n, ty = dy / n;
        gone += std::hypot(s[i].x - s[i - 1].x, s[i].y - s[i - 1].y);
        if (gone < next) continue;
        if (gone > to * total) break;
        const float q = r * 0.27f;
        if (q < 0.24f) break;
        next = gone + q * 3.1f;
        const float x = s[i].x - ty * side * r * 0.62f, y = s[i].y + tx * side * r * 0.62f, e = q * 0.55f; // long ovals
        c.flesh({{{x - tx * e, y - ty * e, q}, {x + tx * e, y + ty * e, q}}}, 0, cup);
        c.flesh(
            {{{x - tx * e * 0.8f, y - ty * e * 0.8f, q * 0.48f}, {x + tx * e * 0.8f, y + ty * e * 0.8f, q * 0.48f}}}, 0,
            pit);
    }
}

void shadowBelow(Model::Picture& p, float sea, float slant, bool parchment) {
    const std::vector<std::uint8_t> from = p.rgba;
    const auto at = [&](int x, int y) { return static_cast<std::size_t>(y * p.w + x) * 4; };
    for (int y = static_cast<int>(sea); y < p.h; ++y)
        for (int x = 0; x < p.w; ++x) {
            const float deep = (static_cast<float>(y) - sea) / 0.5f;
            float cover = 0;
            for (int j = -1; j <= 1; ++j) // a soft edge
                for (int i = -1; i <= 1; ++i) {
                    const int sx = x + i - static_cast<int>(deep * slant), sy = static_cast<int>(sea - deep) + j;
                    if (sx >= 0 && sy >= 0 && sx < p.w && sy < p.h)
                        cover += static_cast<float>(from[at(sx, sy) + 3]) / 255 / 9;
                }
            std::uint8_t* q = &p.rgba[at(x, y)];
            const float above = static_cast<float>(q[3]) / 255, a = cover * (parchment ? 0.16f : 0.34f) * (1 - above),
                        all = above + a;
            if (a <= 0.002f) continue;
            const float tone[3] = {parchment ? 92.0f : 18.0f, parchment ? 60.0f : 38.0f, parchment ? 34.0f : 46.0f};
            for (int i = 0; i < 3; ++i)
                q[i] = static_cast<std::uint8_t>((static_cast<float>(q[i]) * above + tone[i] * a) / all);
            q[3] = static_cast<std::uint8_t>(all * 255);
        }
}

Model::Picture octopus(float scale, bool parchment, std::uint32_t color, int variant) {
    Creature c(134, 120, scale, parchment, 61);
    const bool turned = variant == 1;
    const auto flip = [&](Limb l) {
        if (turned)
            for (Dab& d : l) d.x = 134 - d.x;
        return l;
    };
    const std::uint32_t tips = blendColor(color, 0x6fb3ad, 0.82f);
    const auto arm = [&](const Limb& way, float side, float dim, const std::vector<Dab>& roots) {
        const Limb l = flip(way);
        Hide h{color, true, 0, dim, 1.25f, 0.15f, tips, 0.22f, 0.85f};
        c.flesh({l}, 0, h, roots.empty() ? roots : flip(roots));
        suckers(c, l, turned ? -side : side, 0.3f, 0.95f, {blendColor(tips, 0xdff0e6, 0.45f), true, 0, dim, 0.7f, 0},
                {blendColor(color, 0x2a1830, 0.3f), true, 0, dim, 0, 0});
    };
    if (variant == 0) {
        arm({{64, 50, 6}, {50, 43, 5}, {36, 31, 4}, {23, 20, 3}, {11, 24, 2.1f}, {8, 36, 1.3f}, {12, 45, 0.3f}}, -1,
            0.92f, {});
        arm({{74, 46, 6}, {93, 35, 5}, {104, 19, 4.1f}, {115, 10, 3}, {125, 17, 2}, {121, 28, 1.3f}, {112, 26, 0.3f}},
            1, 0.92f, {});
        arm({{76, 54, 6}, {95, 54, 5}, {109, 45, 4}, {121, 46, 3}, {126, 57, 2}, {120, 66, 1.3f}, {112, 62, 0.3f}}, 1,
            0.94f, {});
    } else {
        arm({{62, 50, 6}, {44, 46, 5}, {30, 34, 4}, {14, 32, 3}, {7, 43, 2.1f}, {14, 53, 1.3f}, {21, 48, 0.3f}}, -1,
            0.92f, {});
        arm({{70, 48, 6}, {84, 30, 5}, {102, 24, 4.1f}, {112, 12, 3}, {104, 5, 2}, {96, 10, 1.3f}, {99, 15, 0.3f}}, -1,
            0.92f, {});
        arm({{76, 54, 6}, {96, 52, 5}, {112, 56, 4}, {126, 48, 3}, {125, 36, 2}, {117, 34, 1.3f}, {115, 40, 0.3f}}, -1,
            0.94f, {});
    }
    const Hide hide{color, true, 0, 1.03f, 1.3f, 0.2f}, fold{color, true, 0, 1, 1, 0};
    c.flesh({flip({{86, 27, 12.5f}, {81, 34, 14}, {74, 44, 10}, {68, 54, 10}, {66, 62, 9}})}, 2, hide);
    const std::vector<Dab> root = {{66, 58, 9.5f}};
    arm({{58, 58, 6},
         {42, 59, 5.3f},
         {25, 56, 4.5f},
         {11, 63, 3.5f},
         {8, 77, 2.5f},
         {18, 84, 1.7f},
         {26, 78, 0.9f},
         {21, 74, 0.3f}},
        -1, 1, root);
    arm({{76, 58, 6}, {95, 67, 5}, {113, 73, 4}, {126, 84, 2.9f}, {123, 97, 1.9f}, {114, 99, 1.1f}, {112, 93, 0.3f}}, 1,
        1, root);
    arm({{61, 62, 6},
         {49, 75, 5.2f},
         {34, 84, 4.4f},
         {23, 96, 3.4f},
         {31, 109, 2.4f},
         {44, 109, 1.6f},
         {47, 100, 0.8f},
         {41, 97, 0.3f}},
        -1, 1.02f, root);
    arm({{73, 62, 6},
         {86, 75, 5.2f},
         {101, 84, 4.3f},
         {107, 98, 3.3f},
         {98, 110, 2.3f},
         {89, 105, 1.5f},
         {93, 98, 0.3f}},
        1, 1.02f, root);
    if (variant == 0)
        arm({{67, 64, 6},
             {66, 80, 5.2f},
             {57, 92, 4.2f},
             {60, 105, 3.2f},
             {72, 111, 2.3f},
             {82, 106, 1.4f},
             {79, 99, 0.3f}},
            -1, 1.04f, root);
    else
        arm({{67, 64, 6},
             {70, 80, 5.2f},
             {64, 94, 4.2f},
             {70, 108, 3.2f},
             {58, 114, 2.3f},
             {50, 110, 1.4f},
             {54, 105, 0.3f}},
            1, 1.04f, root);
    // Heavy brows, and the eyes under them.
    for (const float s : {-1.0f, 1.0f}) {
        const float ex = 66 + 6.4f * s, ey = 56.5f - 1.2f * s;
        c.flesh({flip({{ex - 0.9f, ey, 1.9f}, {ex + 0.9f, ey, 1.9f}})}, 0, {0xe7c65a, false, 0, 1.1f, 1.1f, 0});
        c.flesh({flip({{ex - 1, ey + 0.2f, 0.6f}, {ex + 1, ey + 0.2f, 0.6f}})}, 0, {0x1c1014, false, 0, 0.6f, 0, 0});
        c.flesh({flip({{ex - 2.6f * s, ey - 0.6f, 0.9f},
                       {ex + 0.4f * s, ey - 2.3f, 1.7f},
                       {ex + 3.6f * s, ey - 1.4f, 0.9f}})},
                0, fold);
    }
    for (int i = 0; i < 4; ++i) { // folds of the sack
        const float y = 25 + 5.5f * static_cast<float>(i);
        c.ink(flip({{78 - 1.5f * static_cast<float>(i), y, 0.05f},
                    {83 - 1.8f * static_cast<float>(i), y + 2.2f, 0.3f},
                    {89 - 2.2f * static_cast<float>(i), y + 1, 0.05f}}),
              fold, 0.6f);
        c.flesh({flip({{90 - 2.5f * static_cast<float>(i), 19 + 5.0f * static_cast<float>(i),
                        1.1f - 0.15f * static_cast<float>(i)},
                       {91 - 2.5f * static_cast<float>(i), 19.4f + 5.0f * static_cast<float>(i), 0.9f}})},
                0, {blendColor(color, 0xe0b8c8, 0.3f), true, 0, 1.05f, 0.5f, 0});
    }
    return c.finish();
}

Model::Picture tentacles(float scale, bool parchment, std::uint32_t color, int variant) {
    const Hide hide{color, true, 0, 1, 1.5f, 0.9f, blendColor(color, 0x2a1216, 0.45f), 0.55f, 1},
        cup{blendColor(color, 0xf0c8a8, 0.7f), true, 0, 1.06f, 0.9f, 0},
        pit{blendColor(color, 0x30100e, 0.55f), true, 0, 0.85f, 0.4f, 0};
    const auto rings = [&](Creature& c, const Limb& l) { // wrinkles around it
        const Limb s = smooth(l, 8);
        for (std::size_t i = 3; i + 6 < s.size(); i += 2) {
            const float dx = s[i + 1].x - s[i - 1].x, dy = s[i + 1].y - s[i - 1].y, n = std::hypot(dx, dy) + 1e-4f,
                        r = s[i].r, ox = -dy / n, oy = dx / n;
            if (r < 1) break;
            const float a = -0.9f + 0.25f * static_cast<float>(i % 3), b = a + 0.9f;
            c.ink({{s[i].x + ox * r * a, s[i].y + oy * r * a, 0.03f},
                   {s[i].x + ox * r * (a + b) / 2 + dx / n * r * 0.14f,
                    s[i].y + oy * r * (a + b) / 2 + dy / n * r * 0.14f, 0.2f},
                   {s[i].x + ox * r * b, s[i].y + oy * r * b, 0.03f}},
                  hide, 0.55f);
        }
    };
    const auto one = [&](Creature& c, const Limb& l, float side, float from) {
        c.flesh({l}, 0, hide);
        rings(c, l);
        suckers(c, l, side, from, 0.93f, cup, pit);
    };
    if (variant == 0) { // stretched out on the water, as long as a ship
        Creature c(128, 104, scale, parchment, 71);
        one(c,
            {{19, 20, 11},
             {22, 34, 13},
             {31, 54, 12.8f},
             {47, 72, 11.5f},
             {69, 82, 9.6f},
             {91, 78, 7.6f},
             {106, 64, 5.9f},
             {110, 46, 4.5f},
             {103, 31, 3.3f},
             {88, 24, 2.3f},
             {74, 20, 1.4f},
             {66, 11, 0.3f}},
            -1, 0.03f);
        return c.finish();
    }
    if (variant == 1) { // risen, about to strike
        Creature c(92, 120, scale, parchment, 73);
        one(c,
            {{44, 118, 12},
             {42, 98, 11.5f},
             {50, 78, 10},
             {62, 60, 8.3f},
             {62, 40, 6.6f},
             {48, 25, 5},
             {31, 24, 3.7f},
             {22, 36, 2.6f},
             {29, 46, 1.6f},
             {36, 40, 0.3f}},
            -1, 0.14f);
        surface(c, parchment, 43, 101, 11.8f);
        return c.finish();
    }
    Creature c(124, 92, scale, parchment, 75); // several at once
    one(c,
        {{56, 76, 6}, {58, 58, 5.5f}, {52, 42, 4.6f}, {57, 26, 3.6f}, {68, 18, 2.5f}, {76, 24, 1.5f}, {72, 31, 0.3f}},
        1, 0.3f);
    surface(c, parchment, 57, 64, 5.8f);
    one(c, {{97, 84, 6.5f}, {97, 64, 6}, {104, 46, 5}, {100, 28, 3.9f}, {88, 21, 2.7f}, {80, 30, 1.6f}, {86, 36, 0.3f}},
        -1, 0.3f);
    surface(c, parchment, 97, 72, 6.2f);
    one(c,
        {{24, 92, 7.5f},
         {23, 72, 7},
         {31, 54, 5.9f},
         {30, 36, 4.6f},
         {19, 24, 3.3f},
         {9, 30, 2.1f},
         {13, 39, 1.2f},
         {18, 35, 0.3f}},
        -1, 0.3f);
    surface(c, parchment, 23.4f, 79, 7.2f);
    return c.finish();
}

} // namespace dnd::stamps
