// Ruins as colored pen drawings (#548): many small broken walls and towers, close to the ground's own color.

#include "core/stamp_drawn.h"
#include "core/stamp_ranges.h"
#include "core/world_paint_piece.h"

#include <algorithm>
#include <cmath>

namespace dnd::stamps {

namespace {

struct Stone {
    Tone pale, main, dark, line, moss;
    float green = 0; // how much moss there is
    float pen = 0.8f;
};

// A broken block with its front `w` wide and a narrow side in the shade; the top is jagged.
void block(Drawn& d, float x, float foot, float w, float h, const Stone& s, int salt, float lean = 0) {
    const float side = w * (0.34f + 0.2f * d.chance(salt)), top = foot - h;
    const auto at = [&](float u, float v) { return Spot{u + lean * (foot - v) / h * w, v}; };
    const float a = h * 0.22f * d.chance(salt + 1), b = h * 0.28f * d.chance(salt + 2),
                c = h * 0.2f * d.chance(salt + 3);
    const Path front{at(x, foot),
                     at(x, top + a),
                     at(x + w * 0.22f, top + a * 0.3f),
                     at(x + w * 0.4f, top + b),
                     at(x + w * 0.62f, top + b * 0.7f),
                     at(x + w * 0.74f, top),
                     at(x + w, top + c),
                     at(x + w, foot + w * 0.08f)},
        flank{at(x + w, foot + w * 0.08f), at(x + w, top + c), at(x + w + side * 0.55f, top + c - w * 0.12f + b * 0.4f),
              at(x + w + side, top + b * 0.8f), at(x + w + side, foot - w * 0.14f)};
    const float own = d.chance(salt + 4);
    const auto stone = [&](bool shade) {
        return [&, shade](float u, float v) {
            const float t = (v - top) / h, n = paint::fbm(static_cast<std::uint32_t>(salt), u / 2.2f, v / 2.6f);
            const float course = std::abs(std::fmod(std::abs(v - foot) / 2.6f, 1.0f) - 0.5f); // its rows of stones
            float light = (shade ? 0.22f : 0.72f) + 0.5f * (own - 0.5f) + 0.9f * (n - 0.5f) - 0.3f * t;
            if (course > 0.43f) light -= 0.22f;
            Tone c2 = light < 0.45f ? mix(s.dark, s.main, ease(-0.1f, 0.45f, light))
                                    : mix(s.main, s.pale, ease(0.45f, 1, light));
            const float moss = paint::fbm(static_cast<std::uint32_t>(salt) + 3, u / 5, v / 7) - 0.5f +
                               0.25f * (paint::noise(static_cast<std::uint32_t>(salt) + 4, u / 1.2f, v / 2) - 0.5f);
            const float grown = ease(0.18f, -0.12f, t - 0.38f - 0.9f * moss);
            c2 = mix(c2, light < 0.45f ? lit(s.moss, 0.7f) : s.moss, 0.8f * s.green * grown);
            return Ink{d.weathered(c2, 0, light, u, v), 1 - ease(0.92f, 1.06f, t + 0.2f * (n - 0.5f))};
        };
    };
    d.fill(flank, stone(true));
    d.fill(front, stone(false));
    d.line({front[0], front[1], front[2], front[3], front[4], front[5], front[6]}, s.pen, s.line, 0.3f, 0.9f);
    d.line({front[6], flank[2], flank[3], flank[4]}, s.pen, s.line, 0.9f, 0.2f);
    d.line({front[6], front[7]}, s.pen * 0.8f, s.line, 0.9f, 0.1f, 0.85f);
    d.cap({front[1], front[2], front[3], front[4], front[5], front[6], flank[2], flank[3]},
          std::min(3.0f, s.pen + w * 0.1f));
    if (w > 3.4f && d.chance(salt + 5) < 0.6f) { // a window or a crack
        const float u = x + w * (0.3f + 0.3f * d.chance(salt + 6)), v = top + h * (0.4f + 0.15f * d.chance(salt + 7));
        d.line({at(u, v), at(u + 0.1f, v + h * 0.16f)}, std::min(1.6f, w * 0.2f), s.line, 1, 0.8f, 0.9f);
    }
}

void rubble(Drawn& d, float x, float y, float r, const Stone& s, int salt) {
    for (int i = 0; i < 4; ++i) {
        const float u = x + sway(d, salt + i, r), v = y + sway(d, salt + 10 + i, r * 0.45f),
                    q = r * (0.22f + 0.22f * d.chance(salt + 20 + i));
        const Path bit{{u - q, v},
                       {u - q * 0.4f, v - q * 0.9f},
                       {u + q * 0.5f, v - q * 0.7f},
                       {u + q, v + q * 0.2f},
                       {u, v + q * 0.6f}};
        d.fill(bit, [&](float a, float b) {
            return Ink{d.weathered(a < u ? s.pale : s.dark, 0.55f, a < u ? 0.9f : 0.2f, a, b), 1};
        });
        Path line = bit;
        line.push_back(bit.front());
        d.line(line, s.pen * 0.8f, s.line, 1, 0.8f, 0.85f);
    }
}

// Broken walls and towers strewn over heaps, drawn from the back to the front.
struct Heap {
    float x, y, rx, ry;
    int many;
    float tall;
};
void strew(Drawn& d, const std::vector<Heap>& heaps, const Stone& s, int salt) {
    struct Bit {
        float x, y, w, h;
        int k;
    };
    std::vector<Bit> bits;
    int n = salt;
    for (const Heap& q : heaps)
        for (int i = 0; i < q.many; ++i) {
            n += 31;
            const float a = 2 * kPi * d.chance(n), r = std::sqrt(d.chance(n + 1));
            const float mid = 1 - 0.55f * r; // the tallest stand in the middle
            bits.push_back({q.x + q.rx * r * std::cos(a), q.y + q.ry * r * std::sin(a), 2.6f + 3.4f * d.chance(n + 2),
                            q.tall * mid * (0.45f + 0.75f * d.chance(n + 3)), n});
        }
    std::sort(bits.begin(), bits.end(), [](const Bit& a, const Bit& b) { return a.y < b.y; });
    for (const Bit& b : bits) {
        if (d.chance(b.k + 9) < 0.25f) rubble(d, b.x, b.y + 1, 4.5f, s, b.k + 11);
        block(d, b.x, b.y, b.w, b.h, s, b.k + 12, sway(d, b.k + 8, 0.12f));
    }
}

Stone stoneOf(std::uint32_t color, float green) {
    const Tone m = toneOf(color);
    return {mix(m, toneOf(0xe6dcc8), 0.42f),
            m,
            lit(m, 0.56f),
            mix(lit(m, 0.42f), toneOf(0x201812), 0.2f),
            toneOf(0x4e5c34),
            green,
            0.8f};
}

} // namespace

Model::Picture lostCity(float scale, bool parchment, std::uint32_t color, int variant, const Dress& dress) {
    Drawn d(118, 78, scale, 12600 + static_cast<std::uint32_t>(variant) * 37, dress);
    const Stone s = stoneOf(color, 0);
    switch (variant) {
    case 0: // a wide field of it
        strew(d,
              {{38, 38, 24, 9, 17, 20},
               {84, 34, 22, 9, 15, 22},
               {60, 56, 16, 9, 12, 15},
               {18, 46, 9, 5, 5, 10},
               {92, 56, 10, 5, 5, 11}},
              s, 1);
        break;
    case 1: // three that stand apart
        strew(d, {{70, 26, 14, 6, 10, 13}, {34, 48, 17, 8, 13, 15}, {86, 60, 15, 7, 11, 13}}, s, 1);
        break;
    default: // a walled one, with what fell off around it
        d.fill({{0, 0}, {118, 0}, {118, 78}, {0, 78}}, [&](float x, float y) { // trodden ground, its edge a low bank
            const float r = std::hypot((x - 59) / 46, (y - 42) / 27) + 0.14f * (paint::fbm(77, x / 9, y / 7) - 0.5f);
            const float bank = ease(0.8f, 0.9f, r) * (1 - ease(0.92f, 1.02f, r));
            return Ink{d.weathered(s.line, d.winter() ? 0.5f : 0, 0.7f, x, y),
                       std::max(0.22f * (1 - ease(0.7f, 1, r)), 0.5f * bank)};
        });
        strew(d, {{59, 20, 38, 3, 20, 9}}, s, 2000); // what stands of its wall
        strew(d, {{58, 46, 25, 11, 24, 21}, {17, 70, 9, 3, 6, 8}, {94, 72, 12, 3, 7, 9}, {34, 9, 9, 2, 4, 6}}, s, 1);
    }
    return d.finish(parchment, color);
}

// A keep that lost its roofs, one tower still high.
Model::Picture brokenKeep(float scale, bool parchment, std::uint32_t color, int variant, const Dress& dress) {
    Drawn d(64, 62, scale, 12900 + static_cast<std::uint32_t>(variant) * 37, dress);
    Stone s = stoneOf(color, 0.15f);
    s.pen = 1.1f;
    const float way = variant ? -1.0f : 1.0f;
    const auto x = [&](float u, float w) { return way > 0 ? u : 60 - u - w; };
    block(d, x(33, 11), 38, 11, 31, s, 1);
    block(d, x(13, 9), 40, 9, 20, s, 40);
    block(d, x(20, 17), 46, 17, 19, s, 80);
    block(d, x(8, 8), 50, 8, 15, s, 120);
    block(d, x(38, 11), 51, 11, 17, s, 160);
    block(d, x(18, 10), 55, 10, 12, s, 200);
    block(d, x(31, 8), 56, 8, 9, s, 240);
    for (int i = 0; i < 5; ++i)
        rubble(d, 8 + 11 * static_cast<float>(i), 56 + 2 * d.chance(300 + i), 4, s, 320 + i * 40);
    return d.finish(parchment, color);
}

Model::Picture jungleRuins(float scale, bool parchment, std::uint32_t color, int variant, const Dress& dress) {
    Drawn d(112, 96, scale, 13200 + static_cast<std::uint32_t>(variant) * 37, dress);
    Stone s = stoneOf(color, 0.9f);
    s.pen = 1.2f;
    s.moss = toneOf(0x3f5a38);
    switch (variant) {
    case 0: // great pillars, overgrown
        block(d, 40, 62, 22, 52, s, 1);
        block(d, 66, 66, 18, 42, s, 40);
        block(d, 10, 72, 19, 42, s, 80);
        block(d, 84, 74, 14, 36, s, 120);
        block(d, 34, 78, 16, 28, s, 160);
        block(d, 58, 84, 20, 34, s, 200);
        block(d, 22, 88, 11, 15, s, 240);
        block(d, 84, 88, 12, 12, s, 280);
        break;
    case 1: // a hall that slid down on one side
        block(d, 30, 50, 46, 36, s, 1, 0.16f);
        block(d, 20, 66, 40, 26, s, 40, 0.18f);
        block(d, 62, 72, 26, 30, s, 80, 0.1f);
        block(d, 12, 86, 34, 20, s, 120, 0.15f);
        block(d, 50, 90, 24, 15, s, 160, 0.1f);
        break;
    default: // what's left of a tower
        block(d, 44, 74, 24, 58, s, 1, 0.04f);
        block(d, 34, 82, 14, 24, s, 40);
        block(d, 64, 86, 15, 18, s, 80);
    }
    for (int i = 0; i < 6; ++i)
        rubble(d, 18 + 15 * static_cast<float>(i), 89 + 3 * d.chance(600 + i), 5, s, 620 + i * 40);
    return d.finish(parchment, color);
}

} // namespace dnd::stamps
