// Moving water and weather among the stamps (#261): whirlpools and storms, drawn flat.

#include "core/stamp_creature.h"
#include "core/stamp_sea.h"
#include "core/world_paint_piece.h"

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace dnd::stamps {

namespace {

constexpr float kPi = 3.14159265f;
constexpr int kFine = 2;

struct Tone {
    float r, g, b;
};
Tone toneOf(std::uint32_t c) {
    return {static_cast<float>(c >> 16 & 255) / 255, static_cast<float>(c >> 8 & 255) / 255,
            static_cast<float>(c & 255) / 255};
}
Tone mix(Tone a, Tone b, float t) { return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t}; }
Tone lit(Tone a, float f) { return {std::min(1.0f, a.r * f), std::min(1.0f, a.g * f), std::min(1.0f, a.b * f)}; }
float ease(float a, float b, float x) {
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

// Paints each spot of a picture w by h units; `at` gives its color and how solid it is.
template <typename F>
Model::Picture flat(float w, float h, float scale, F at) {
    Model::Picture out;
    out.w = std::max(1, static_cast<int>(w * scale)), out.h = std::max(1, static_cast<int>(h * scale));
    out.rgba.reserve(static_cast<std::size_t>(out.w) * static_cast<std::size_t>(out.h) * 4);
    for (int y = 0; y < out.h; ++y)
        for (int x = 0; x < out.w; ++x) {
            Tone sum{0, 0, 0};
            float solid = 0;
            for (int s = 0; s < kFine * kFine; ++s) {
                Tone c{0, 0, 0};
                const float a =
                    std::clamp(at((static_cast<float>(x) + (static_cast<float>(s % kFine) + 0.5f) / kFine) / scale,
                                  (static_cast<float>(y) + (static_cast<float>(s >> 1) + 0.5f) / kFine) / scale, c),
                               0.0f, 1.0f);
                sum = {sum.r + c.r * a, sum.g + c.g * a, sum.b + c.b * a};
                solid += a;
            }
            const float f = solid > 0 ? 1 / solid : 0;
            for (const float c : {sum.r * f, sum.g * f, sum.b * f, solid / (kFine * kFine)})
                out.rgba.push_back(static_cast<std::uint8_t>(std::lround(std::clamp(c, 0.0f, 1.0f) * 255)));
        }
    return out;
}

// A storm seen from above: arms of cloud turning around a clear eye.
Model::Picture cyclone(float scale, bool parchment, std::uint32_t color) {
    const auto height = [](float x, float y) { // of the cloud, 0 where there is none
        const float r = std::hypot(x, y) + 0.01f, turn = 1.9f * std::log(r / 10 + 0.35f), c = std::cos(turn),
                    s = std::sin(turn);
        const float u = x * c + y * s, v = y * c - x * s; // wound back: arms become spokes
        const float a = std::atan2(v, u),
                    arm = 0.5f + 0.5f * std::cos(a * 3 + (paint::fbm(713, u / 14, v / 14) - 0.5f) * 3);
        const float puff = paint::fbm(711, u / 6, v / 6), small = paint::fbm(712, x / 2.6f, y / 2.6f);
        const float rim = 1 - ease(24, 50, r + (paint::fbm(714, x / 8, y / 8) - 0.5f) * 14),
                    eye = ease(4.2f, 9, r + (small - 0.5f) * 3);
        const float inner = 1 - ease(12, 26, r);
        return (0.36f + 0.64f * std::max(arm, inner)) * eye * rim * (0.62f + 0.55f * puff + 0.28f * small);
    };
    const Tone cloud = toneOf(color), ink = toneOf(parchment ? 0x5a3620 : 0x20242c);
    return flat(108, 76, scale, [=](float ux, float uy, Tone& c) {
        const float x = ux - 54, y = (uy - 38) / 0.68f, h = height(x, y);
        const float dx = height(x + 0.7f, y) - height(x - 0.7f, y), dy = height(x, y + 0.7f) - height(x, y - 0.7f);
        const float light = 0.62f + 2.6f * (dx * 0.55f + dy * 0.8f) + 0.42f * (h - 0.4f);
        const float a = ease(0.27f, 0.33f, h),
                    edge = a * (1 - ease(0.33f, 0.37f, h)) * (0.4f + 0.6f * paint::noise(720, ux / 3, uy / 3));
        if (parchment) {
            c = mix(toneOf(0x9a7a55), toneOf(0xeedcb2), std::clamp(light, 0.0f, 1.0f));
            c = mix(c, lit(cloud, 0.6f + light * 0.7f), 0.24f);
        } else {
            c = mix(lit(cloud, 0.52f), toneOf(0xdfe3e2), std::clamp(light * 0.86f - 0.1f, 0.0f, 1.0f));
        }
        c = lit(c, 0.94f + 0.12f * paint::fbm(721, ux / 1.2f, uy / 1.2f));
        c = mix(c, ink, std::max(edge * 0.85f, 0.5f * ease(0.55f, 0.8f, -light + 0.75f)));
        // Its shade on the water.
        const float shade = 0.34f * ease(0.26f, 0.5f, height(x - 2.6f, y - 3.4f));
        if (a < 1) c = mix(ink, c, a / std::max(0.01f, a + shade * (1 - a)));
        return a + shade * (1 - a);
    });
}

// A towering cloud: puffs heaped up, the lower ones in front, dark underneath.
Model::Picture thunderhead(float scale, bool parchment, std::uint32_t color) {
    struct Puff {
        float x, y, r;
    };
    std::vector<Puff> puffs = {{58, 20, 11},   {47, 26, 9},  {70, 26, 10}, {39, 32, 8},   {80, 34, 8}, {58, 33, 13},
                               {27, 41, 8},    {90, 42, 7},  {43, 40, 10}, {72, 40, 11},  {17, 47, 6}, {101, 47, 5},
                               {33, 47, 8.5f}, {58, 45, 11}, {86, 47, 8},  {24, 51, 6},   {46, 50, 8}, {72, 50, 8.5f},
                               {95, 51, 5},    {59, 53, 7},  {36, 54, 5},  {83, 54, 5.5f}};
    const std::size_t great = puffs.size();
    for (std::size_t i = 0; i < great; ++i) // small ones around the great ones' upper edges
        for (int j = 0; j < 5; ++j) {
            const auto u = [&](int salt) {
                return paint::unitOf(paint::hashOf(750, static_cast<int>(i) * 5 + j, salt));
            };
            const float a = -kPi * (0.02f + 0.96f * u(1)), q = puffs[i].r * (0.72f + 0.2f * u(2));
            puffs.push_back(
                {puffs[i].x + q * std::cos(a), puffs[i].y + q * std::sin(a), puffs[i].r * (0.24f + 0.22f * u(3))});
        }
    struct Spot {
        float in = -1, z = 0, nx = 0, ny = 0;
        std::size_t puff = 0;
    };
    const auto look = [puffs, great](float x, float y) {
        const float wx = x + (paint::fbm(751, x / 3.2f, y / 3.2f) - 0.5f) * 3.6f +
                         (paint::noise(752, x, y) - 0.5f) * 0.5f,
                    wy = y + (paint::fbm(753, x / 3.2f, y / 3.2f) - 0.5f) * 3.6f;
        Spot best;
        best.z = -1e9f;
        for (std::size_t i = 0; i < puffs.size(); ++i) {
            const Puff& p = puffs[i];
            const float dx = (wx - p.x) / p.r, dy = (wy - p.y) / p.r, d = dx * dx + dy * dy;
            if (d >= 1 || wy > 56.5f) continue; // flat underneath
            const std::size_t of = i < great ? i : (i - great) / 5;
            const float up = std::sqrt(1 - d),
                        z = static_cast<float>(of) * 1.2f + up * p.r * 0.5f + (i < great ? 0.0f : 1.5f);
            if (z > best.z) best = {1 - std::sqrt(d), z, dx, dy, i};
        }
        return best;
    };
    const Tone cloud = toneOf(color), ink = toneOf(parchment ? 0x5a3620 : 0x1d2129);
    return flat(112, 96, scale, [=](float x, float y, Tone& c) {
        if (y > 62) return 0.0f;
        const Spot s = look(x, y);
        if (s.in < 0) return 0.0f;
        const float base = ease(36, 58, y + s.ny * 3); // the lower, the darker
        float v = 0.60f - 0.34f * s.nx - 0.46f * s.ny - 0.46f * base;
        v += (paint::fbm(754, x / 4, y / 4) - 0.5f) * 0.34f + (paint::fbm(755, x / 1.1f, y / 1.1f) - 0.5f) * 0.14f;
        v = std::clamp(v, 0.0f, 1.0f);
        if (parchment)
            c = mix(mix(toneOf(0x94724e), toneOf(0xeedcb2), v), lit(cloud, 0.6f + v * 0.8f), 0.24f);
        else
            c = v < 0.5f ? mix(lit(cloud, 0.42f), cloud, v * 2) : mix(cloud, toneOf(0xdcdfdc), v * 2 - 1);
        // Ink where one puff stands before another, and around it all.
        float pen = 0;
        const float wide = 0.34f * (0.5f + paint::noise(756, x / 3, y / 3));
        for (const auto& [dx, dy] :
             {std::pair{wide, 0.0f}, std::pair{-wide, 0.0f}, std::pair{0.0f, wide}, std::pair{0.0f, -wide}}) {
            const Spot o = look(x + dx, y + dy);
            if (o.in < 0)
                pen = 1;
            else if (o.puff != s.puff && o.z - s.z > 1.3f)
                pen = std::max(pen, 0.62f * ease(0.3f, 0.5f, paint::noise(757, x / 4, y / 4)));
        }
        c = mix(c, ink, pen * 0.9f);
        return 1.0f;
    });
}

} // namespace

void over(Model::Picture& under, const Model::Picture& top, int left, int up) {
    for (int y = std::max(0, -up); y < top.h && y + up < under.h; ++y)
        for (int x = std::max(0, -left); x < top.w && x + left < under.w; ++x) {
            const std::uint8_t* s = &top.rgba[(static_cast<std::size_t>(y) * static_cast<std::size_t>(top.w) +
                                               static_cast<std::size_t>(x)) *
                                              4];
            std::uint8_t* d = &under.rgba[(static_cast<std::size_t>(y + up) * static_cast<std::size_t>(under.w) +
                                           static_cast<std::size_t>(x + left)) *
                                          4];
            const float a = static_cast<float>(s[3]) / 255, b = static_cast<float>(d[3]) / 255 * (1 - a), whole = a + b;
            if (whole <= 0) continue;
            for (int c = 0; c < 3; ++c)
                d[c] = static_cast<std::uint8_t>(
                    std::lround((static_cast<float>(s[c]) * a + static_cast<float>(d[c]) * b) / whole));
            d[3] = static_cast<std::uint8_t>(std::lround(whole * 255));
        }
}

Model::Picture whirlpool(float scale, bool parchment, std::uint32_t color, int) {
    const Tone sea = toneOf(color), ink = toneOf(parchment ? 0x5a3620 : 0x12263a),
               foam = toneOf(parchment ? 0xf1e2bb : 0xeaf4f1);
    return flat(108, 72, scale, [=](float ux, float uy, Tone& c) {
        const float wx = (paint::fbm(701, ux / 7, uy / 7) - 0.5f) * 3, x = ux - 54 + wx,
                    sink = 1 - ease(0, 34, std::hypot(ux - 54, (uy - 32) / 0.62f));
        const float y = (uy - 32 - 5 * sink) / 0.62f + wx; // its middle lies deeper
        const float r = std::hypot(x, y) + 0.01f, a = std::atan2(y, x), q = a - 2.5f * std::log(r / 48 + 0.03f);
        const float px = std::cos(q), py = std::sin(q);
        const float drift = (paint::fbm(702, px * 2.2f + r / 26, py * 2.2f) - 0.5f) * 2.6f;
        const float arms = std::sin(q * 4 + drift), fine = std::sin(q * 13 + drift * 3 + r * 0.05f),
                    thin = std::sin(q * 27 - drift * 4);
        const float depth = 1 - ease(3, 40, r), hole = 1 - ease(3.5f, 9, r);
        // The far wall of the funnel is dark, the near one catches the light.
        const float slope = std::sin(a - 0.5f) * depth * (1 - hole);
        const float value = 1.04f - 0.46f * depth + 0.30f * slope + 0.10f * arms + 0.05f * fine +
                            0.10f * (paint::fbm(703, ux / 1.4f, uy / 1.4f) - 0.5f);
        c = parchment ? mix(mix(toneOf(0x8d6c49), toneOf(0xe6d2a4), std::clamp(value, 0.0f, 1.0f)),
                            lit(sea, 0.5f + value * 0.7f), 0.24f)
                      : lit(sea, value);
        c = mix(c, ink, 0.86f * hole);
        const float broken = ease(0.34f, 0.62f, paint::fbm(704, px * 3 + r / 9, py * 3));
        const float crest = ease(0.80f, 0.93f, arms) * (0.35f + 0.65f * broken),
                    strand = ease(0.86f, 0.97f, fine) * broken * 0.75f,
                    hair = ease(0.9f, 1, thin) * (1 - broken) * 0.4f;
        const float white = std::max({crest, strand, hair}) * (1 - hole) * ease(5, 12, r);
        // Ink along the inner side of each arm.
        const float pen = std::max(ease(0.52f, 0.62f, arms) * (1 - ease(0.70f, 0.80f, arms)) * 0.75f,
                                   ease(0.95f, 1, -fine) * 0.4f * broken) *
                          ease(4, 10, r) * (0.4f + 0.6f * paint::noise(705, ux / 3, uy / 3));
        c = mix(mix(c, ink, pen), foam, white * (parchment ? 0.8f : 0.92f));
        const float edge = 1 - ease(33, 49, r + 5 * (paint::fbm(706, px * 3, py * 3) - 0.5f) - 4 * arms);
        const float solid = edge * (parchment ? 0.85f : 0.95f);
        return std::max(solid, std::max(white * 0.9f, parchment ? pen * 0.8f : 0.0f) * (1 - ease(40, 52, r)));
    });
}

Model::Picture storm(float scale, bool parchment, std::uint32_t color, int variant) {
    if (variant) return cyclone(scale, parchment, color);
    Creature c(112, 96, scale, parchment, 31);
    const Hide rain{0x7fa3b5, false, 0, 1, 0, 0}, bolt{0xffd95a, false, 0, 1.3f, 0.9f, 0};
    // Rain first, then the bolts, then the cloud over them.
    for (int i = 0; i < 46; ++i) {
        const auto r = [&](int salt) { return paint::unitOf(paint::hashOf(740, i, salt)); };
        const float x = 20 + 72 * (static_cast<float>(i) + r(1)) / 46, y = 50 + 12 * r(2),
                    len = 14 + 16 * r(3) * (1 - std::fabs(x - 56) / 60);
        const Limb l{{x, y, 0.1f}, {x - len * 0.14f, y + len * 0.5f, 0.22f}, {x - len * 0.28f, y + len, 0.06f}};
        if (parchment)
            c.ink(l, rain, 0.55f);
        else
            c.flesh({l}, 0, rain);
    }
    const auto lightning = [&](float x, float y, float k, const std::vector<std::pair<float, float>>& bends, float r) {
        std::vector<Limb> parts;
        for (std::size_t i = 0; i + 1 < bends.size(); ++i) {
            const float a = r * (1 - 0.8f * static_cast<float>(i) / static_cast<float>(bends.size() - 1)),
                        b = r * (1 - 0.8f * static_cast<float>(i + 1) / static_cast<float>(bends.size() - 1));
            parts.push_back(
                {{x + k * bends[i].first, y + k * bends[i].second, a},
                 {x + k * bends[i + 1].first, y + k * bends[i + 1].second, i + 2 == bends.size() ? 0.05f : b}});
        }
        c.flesh(parts, 0, bolt);
    };
    lightning(64, 48, 1, {{0, 0}, {-6, 14}, {1, 13}, {-6, 27}, {0, 26}, {-10, 45}}, 1.5f);
    lightning(65, 61, 1, {{0, 0}, {6, 6}, {5, 9}, {11, 18}}, 0.8f);
    lightning(36, 50, 0.8f, {{0, 0}, {-5, 12}, {0, 11}, {-7, 28}}, 1.2f);
    Model::Picture out = c.finish();
    over(out, thunderhead(scale, parchment, color), 0, 0);
    return out;
}

} // namespace dnd::stamps
