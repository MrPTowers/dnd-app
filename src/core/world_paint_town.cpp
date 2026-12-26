// The ground of city maps (#263): cobblestones, beaten earth and gardens, and the stones of streets and squares.
#include "core/world_paint_art.h"

#include <cmath>

namespace dnd::paint {

float cobbleSize(double townUnit) {
    return townUnit > 0 ? std::clamp(static_cast<float>(townUnit) * 1.7f, 3.4f, 8.0f) : 5.4f;
}

Rgb cobbles(bool ink, std::uint32_t seed, float x, float y, float size) {
    const float wx = x + (noise(seed + 501, x / 40, y / 40) - 0.5f) * 9,
                wy = y + (noise(seed + 502, x / 40, y / 40) - 0.5f) * 9;
    const Cells stone = cells(seed + 503, wx / size, wy / size);
    const float joint = 1 - ramp(0.04f, 0.26f, stone.edge), worn = fbm(seed + 504, x / 60, y / 60);
    if (ink) {
        // Only here and there: all of the joints would be too much on a parchment map.
        const float shown = ramp(0.47f, 0.6f, fbm(seed + 505, x / 30, y / 30));
        return mix(mix(parchment(seed, x, y), rgb(0xe6d3a6), 0.75f), rgb(kInk), joint * (0.1f + 0.42f * shown));
    }
    Rgb c = mix(rgb(0xa09480), rgb(0xbfb199), ramp(0.3f, 0.7f, worn));
    c = lit(c, 0.9f + 0.22f * unitOf(stone.id));
    if (unitOf(stone.id >> 7) > 0.8f) c = mix(c, rgb(0xa88a6e), 0.45f);
    return mix(c, rgb(0x5d5140), joint * 0.62f);
}

Rgb flagstones(bool ink, std::uint32_t seed, float x, float y, float size) {
    const float high = size * 2.5f, wx = x + (noise(seed + 511, x / 34, y / 34) - 0.5f) * 3,
                wy = y + (noise(seed + 512, x / 34, y / 34) - 0.5f) * 3;
    const int row = floorOf(wy / high);
    const float wide = high * (1.25f + 0.5f * unitOf(hashOf(seed + 513, row, 0))),
                along = wx + unitOf(hashOf(seed + 514, row, 0)) * wide;
    const int col = floorOf(along / wide);
    const std::uint32_t h = hashOf(seed + 515, col, row);
    const float ex = std::min(along - wide * static_cast<float>(col), wide * static_cast<float>(col + 1) - along),
                ey = std::min(wy - high * static_cast<float>(row), high * static_cast<float>(row + 1) - wy);
    const float joint = std::clamp(1.3f - std::min(ex, ey), 0.0f, 1.0f);
    if (ink) return mix(mix(parchment(seed, x, y), rgb(0xecdcb4), 0.75f), rgb(kInk), joint * 0.38f);
    Rgb c = lit(mix(rgb(0xb9ad95), rgb(0xd0c4aa), fbm(seed + 516, x / 45, y / 45)), 0.92f + 0.15f * unitOf(h));
    c = lit(c, 1 + (noise(seed + 517, x / 2.4f, y / 2.4f) - 0.5f) * 0.1f);
    return mix(c, rgb(0x6d604c), joint * 0.7f);
}

Rgb beatenEarth(bool ink, std::uint32_t seed, float x, float y) {
    const float broad = fbm(seed + 521, x / 38, y / 38), fine = noise(seed + 522, x / 2.2f, y / 2.2f) - 0.5f;
    const Cells pebble = cells(seed + 523, x / 9, y / 9);
    const bool stone = unitOf(pebble.id) > 0.86f && pebble.edge > 0.42f;
    if (ink) {
        const Rgb c = mix(parchment(seed, x, y), rgb(0xd9c08c), 0.6f);
        return stone ? mix(c, rgb(kInk), 0.4f) : c;
    }
    const Rgb c = lit(mix(rgb(0x94744c), rgb(0xb4946a), ramp(0.3f, 0.7f, broad)), 1 + fine * 0.16f);
    return stone ? mix(c, rgb(0xcbb890), 0.7f) : c;
}

namespace {

// Beds of plants in rows, with narrow paths between them.
float rim(float d) { return std::clamp(1.1f - std::abs(d), 0.0f, 1.0f) * 0.6f; } // the line around a bed

struct Bed {
    float edge;           // how far inside its bed, in pixels
    float row, plant;     // how far from a row's middle, and from a plant's
    float x, y;           // its middle
    std::uint32_t h, one; // of the bed, of the plant
};
Bed bedAt(std::uint32_t seed, float x, float y) {
    constexpr float kWide = 46, kHigh = 34;
    const float wx = x + (noise(seed + 531, x / 30, y / 30) - 0.5f) * 5,
                wy = y + (noise(seed + 532, x / 30, y / 30) - 0.5f) * 5;
    const int row = floorOf(wy / kHigh);
    const float shift = unitOf(hashOf(seed + 533, row, 1)) * kWide;
    const int col = floorOf((wx + shift) / kWide);
    Bed b{};
    b.h = hashOf(seed + 534, col, row);
    const float u = wx + shift - kWide * static_cast<float>(col), v = wy - kHigh * static_cast<float>(row);
    b.edge = std::min({u, kWide - u, v, kHigh - v}) - 2.6f;
    b.x = x + kWide / 2 - u, b.y = y + kHigh / 2 - v;
    const bool up = b.h & 1;
    const float a = up ? v : u, c = up ? u : v; // along a row, and across
    constexpr float kRow = 6.4f, kPlant = 5.4f;
    const int r = floorOf(c / kRow), k = floorOf(a / kPlant);
    b.row = std::abs(c - (static_cast<float>(r) + 0.5f) * kRow);
    b.one = hashOf(b.h, k, r);
    b.plant = std::hypot(a - (static_cast<float>(k) + 0.5f) * kPlant, b.row);
    return b;
}

Rgb cobblesGround(const Spot& s) { return cobbles(false, s.seed, s.x, s.y, 5.4f); }
Rgb earthGround(const Spot& s) { return beatenEarth(false, s.seed, s.x, s.y); }
Rgb gardensGround(const Spot& s) {
    const Bed b = bedAt(s.seed, s.x, s.y);
    if (b.edge < 0) return s.base(0x8d9a55, 0xa3a863, 0.14f);
    if (b.h % 5 == 0) return mix(s.base(0x6f8f45, 0x82a050, 0.2f), rgb(0x4d6331), rim(b.edge)); // a lawn
    static constexpr std::uint32_t kPlants[] = {0x6f8f3a, 0x86a046, 0x55752f, 0x9aa04a};
    static constexpr std::uint32_t kFlowers[] = {0xc4503c, 0xe0bb45, 0xd9cfe0, 0x8f62a0};
    Rgb c = lit(mix(rgb(0x6f5236), rgb(0x86643f), ramp(1, 3, b.row)), 1 + s.fine * 0.16f);
    const float round = 2.5f + 0.7f * unitOf(b.one) - b.plant;
    Rgb plant = rgb(kPlants[(b.h >> 4) % 4]);
    if ((b.h >> 9) % 3 == 0 && b.plant < 1.4f) plant = rgb(kFlowers[(b.h >> 12) % 4]);
    c = mix(c, rgb(0x3f3422), std::clamp(round + 1.4f, 0.0f, 1.0f) * 0.4f);
    c = mix(c, lit(plant, 0.9f + 0.2f * unitOf(b.one >> 8)), std::clamp(round + 0.5f, 0.0f, 1.0f));
    return mix(c, rgb(0x4a3a24), rim(b.edge));
}

// A bed is there whole or not at all.
float gardensBorder(const Piece& p, float amount, float, float x, float y) {
    if (amount >= 0.99f) return 3;
    const Bed b = bedAt(p.m_.seed, x, y);
    return p.amountAt(Ground::Gardens, b.x, b.y) > 0.5f ? 3.0f : 0.0f;
}

float cobblesTexture(std::uint32_t seed, float x, float y) {
    const Cells stone = cells(seed + 503, x / 5.4f, y / 5.4f);
    return (1 - ramp(0.04f, 0.26f, stone.edge)) * (0.12f + 0.45f * ramp(0.47f, 0.6f, fbm(seed + 505, x / 30, y / 30)));
}
float earthTexture(std::uint32_t seed, float x, float y) {
    const Cells pebble = cells(seed + 523, x / 9, y / 9);
    return unitOf(pebble.id) > 0.8f && pebble.edge > 0.42f ? 0.26f : 0;
}
float gardensTexture(std::uint32_t seed, float x, float y) {
    const Bed b = bedAt(seed, x, y);
    const float edge = rim(b.edge) * 1.4f;
    if (b.edge < 0 || b.h % 5 == 0) return edge;
    return std::max(edge, std::clamp(1.2f - std::abs(1.9f - b.plant), 0.0f, 1.0f) * 0.34f);
}

} // namespace

const Art kCobbles = [] {
    Art a;
    a.ground = cobblesGround;
    a.tint = 0xe6d3a6;
    a.texture = cobblesTexture;
    return a;
}();
const Art kBeatenEarth = [] {
    Art a;
    a.ground = earthGround;
    a.tint = 0xd9c08c;
    a.texture = earthTexture;
    return a;
}();
const Art kGardens = [] {
    Art a;
    a.ground = gardensGround;
    a.border = gardensBorder;
    a.tint = 0xbcbd86;
    a.texture = gardensTexture;
    return a;
}();

} // namespace dnd::paint
