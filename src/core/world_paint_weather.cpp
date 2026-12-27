// The ground of a city map in the other looks (#264): snow, fallen leaves and puddles, and ice on the water.
#include "core/world_paint_piece.h"

#include <cmath>

namespace dnd::paint {

namespace {

// Leaves, puddles and ice are as large as the city's scale says; 1 for the scale they were first drawn at.
float sizeOf(const WorldPaint& m) { return std::clamp(static_cast<float>(m.townUnit) / 3.1f, 0.55f, 4.0f); }

Rgb snowOn(bool ink, std::uint32_t seed, float x, float y, Rgb c, float lies, float s) {
    const float patch = fbm(seed + 601, x / 26 / s, y / 26 / s) * 0.7f + noise(seed + 604, x / 6 / s, y / 6 / s) * 0.3f;
    const float cover = ramp(0.62f - lies * 0.5f, 0.78f - lies * 0.5f, patch);
    // The same snow as on open ground, so that no border shows between them.
    const float wash = fbm(seed + 606, x / 70, y / 70);
    const Rgb white =
        ink ? mix(mix(rgb(0xdfe3da), rgb(0xfaf6e9), ramp(0.3f, 0.62f, wash)), parchment(seed, x, y), 0.12f)
            : paintedGround(Ground::Snow, seed, x, y, 1);
    // Where it's thin, what's under it is pale and cold.
    const Rgb thin = mix(c, ink ? rgb(0xe9e4d3) : rgb(0xb7c0ca), 0.34f);
    return mix(thin, white, cover * 0.95f);
}

Rgb leavesOn(bool ink, std::uint32_t seed, float x, float y, Rgb c, float lies) {
    static constexpr std::uint32_t kPainted[] = {0xb5562a, 0xcf9330, 0xa33f28, 0xd9b545, 0x8a5a2c},
                                   kInked[] = {0xb86a3c, 0xc99a4c, 0xa8573a, 0xcfae62, 0x96683e};
    const float many = ramp(0.38f, 0.75f, fbm(seed + 611, x / 60, y / 60));
    for (int layer = 0; layer < 2; ++layer) {
        const float size = layer ? 5.2f : 7.0f;
        const auto salt = seed + 613 + static_cast<std::uint32_t>(layer) * 7;
        const int cx = floorOf(x / size), cy = floorOf(y / size);
        const std::uint32_t h = hashOf(salt, cx, cy);
        if (unitOf(h) > (0.06f + (ink ? 0.3f : 0.5f) * many) * lies) continue;
        const float px = x - (static_cast<float>(cx) + 0.3f + 0.4f * unitOf(h >> 5)) * size,
                    py = y - (static_cast<float>(cy) + 0.3f + 0.4f * unitOf(h >> 11)) * size;
        const float turn = unitOf(h >> 3) * 6.283f, u = px * std::cos(turn) + py * std::sin(turn),
                    v = py * std::cos(turn) - px * std::sin(turn);
        const float in = 1 - std::hypot(u / 2.1f, v / 1.25f);
        if (in < -0.4f) continue;
        const Rgb leaf = lit(rgb((ink ? kInked : kPainted)[(h >> 8) % 5]), 0.92f + 0.2f * unitOf(h >> 13));
        c = mix(c, lit(c, 0.7f), ramp(-0.4f, 0.1f, in) * 0.6f);
        c = mix(c, leaf, ramp(-0.1f, 0.25f, in));
    }
    return c;
}

Rgb puddlesOn(bool ink, std::uint32_t seed, float x, float y, Rgb c, float lies) {
    const float deep = fbm(seed + 621, x / 24, y / 15) - (0.76f - lies * 0.24f); // over 0 in a puddle
    c = lit(c, 0.9f);
    if (deep < -0.03f) return c;
    const float sky = noise(seed + 624, x / 30, y / 9);
    const Rgb water = ink ? mix(rgb(0xb3bdb6), rgb(0xd9dccd), sky) : mix(rgb(0x7f929e), rgb(0xc9d6dc), sky);
    c = mix(c, lit(c, 0.7f), ramp(-0.03f, 0, deep));
    return mix(c, water, ramp(0, 0.022f, deep) * 0.85f);
}

// The rings of drops falling into water: how much of one shows.
float rings(std::uint32_t seed, float x, float y) {
    constexpr float kSize = 15;
    const int cx = floorOf(x / kSize), cy = floorOf(y / kSize);
    const std::uint32_t h = hashOf(seed + 631, cx, cy);
    if (unitOf(h) > 0.55f) return 0;
    const float r = 2 + 4 * unitOf(h >> 6), d = std::hypot(x - (static_cast<float>(cx) + 0.5f) * kSize,
                                                           (y - (static_cast<float>(cy) + 0.5f) * kSize) * 1.5f);
    return std::clamp(1.1f - std::abs(d - r), 0.0f, 1.0f);
}

} // namespace

Rgb weathered(const WorldPaint& m, float x, float y, Rgb c, float lies) {
    const bool ink = m.look == PaintLook::Ink;
    const float s = sizeOf(m);
    switch (m.weather) {
    case Weather::Winter: return snowOn(ink, m.seed, x, y, c, lies, s);
    case Weather::Autumn: return leavesOn(ink, m.seed, x / s, y / s, c, lies);
    case Weather::Rain: return puddlesOn(ink, m.seed, x / s, y / s, c, lies);
    default: return c;
    }
}

Rgb waterIn(const WorldPaint& m, float x, float y, Rgb c, float in, float unit) {
    const bool ink = m.look == PaintLook::Ink;
    if (m.weather == Weather::Plain) return c;
    const float s = sizeOf(m);
    x /= s, y /= s, in /= s, unit /= s;
    if (m.weather == Weather::Autumn) return leavesOn(ink, m.seed, x, y, c, 0.45f);
    if (m.weather == Weather::Rain) {
        const float ring = rings(m.seed, x, y);
        c = mix(c, rgb(ink ? 0xb9c2ba : 0x7d95a2), 0.35f);
        return ink ? mix(c, rgb(kInk), ring * 0.4f) : mix(c, rgb(0xdfeaee), ring * 0.6f);
    }
    if (m.weather != Weather::Winter) return c;
    // Ice, thicker toward the bank, with cracks and some snow blown over it.
    const float size = std::max(10.0f, unit * 13);
    const float wx = x + (noise(m.seed + 641, x / 9, y / 9) - 0.5f) * 6,
                wy = y + (noise(m.seed + 642, x / 9, y / 9) - 0.5f) * 6;
    const Cells floe = cells(m.seed + 643, wx / size, wy / size);
    const float broad = fbm(m.seed + 645, x / 40, y / 12);
    Rgb ice =
        ink ? mix(rgb(0xc3cfca), rgb(0xe3e4d6), broad) : mix(rgb(0x9fc3d3), rgb(0xd3e5ec), ramp(0.25f, 0.75f, broad));
    const float crack = 1 - ramp(0.0f, 0.035f, floe.edge);
    ice = mix(ice, ink ? rgb(kInk) : rgb(0x5f8fa8), crack * (ink ? 0.4f : 0.65f));
    const float snow = ramp(0.6f, 0.72f, fbm(m.seed + 647, x / 30, y / 30) + 0.16f * (1 - ramp(0, 12, in)));
    return mix(ice, ink ? rgb(0xf6f1e2) : rgb(0xf4f8fa), snow * 0.9f);
}

WorldPaint seasonGround(const WorldPaint& map) {
    WorldPaint out = map;
    const auto at = [&](Ground g) -> std::vector<std::uint8_t>& { return out.covers[static_cast<std::size_t>(g)]; };
    const auto turn = [&](std::initializer_list<Ground> from, Ground to) {
        for (const Ground g : from) {
            if (at(g).empty() || g == to) continue;
            if (at(to).empty()) at(to).assign(out.land.size(), 0);
            for (std::size_t i = 0; i < out.land.size(); ++i)
                at(to)[i] = static_cast<std::uint8_t>(std::min(255, at(to)[i] + at(g)[i]));
            at(g).clear();
        }
    };
    if (map.weather == Weather::Autumn) turn({Ground::Forest, Ground::MixedWoods}, Ground::AutumnForest);
    if (map.weather != Weather::Winter) return out;
    turn({Ground::Forest, Ground::MixedWoods, Ground::PineForest, Ground::AutumnForest}, Ground::SnowyForest);
    turn({Ground::Rock}, Ground::SnowyMountains);
    turn({Ground::FlowerMeadow, Ground::Steppe, Ground::Savanna, Ground::Tundra}, Ground::Snow);
    // Grass has no layer of its own: it's what the others leave.
    std::vector<int> left(out.land.size(), 255);
    for (int g = 0; g < kGroundCount; ++g)
        if (const auto& cover = out.covers[static_cast<std::size_t>(g)];
            !cover.empty() && !groundInfo(static_cast<Ground>(g)).sea && g != static_cast<int>(Ground::Snow))
            for (std::size_t i = 0; i < cover.size(); ++i) left[i] -= cover[i];
    at(Ground::Snow).resize(out.land.size());
    for (std::size_t i = 0; i < left.size(); ++i) at(Ground::Snow)[i] = static_cast<std::uint8_t>(std::max(0, left[i]));
    return out;
}

} // namespace dnd::paint
